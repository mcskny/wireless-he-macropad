#include "studio_ctrl.h"
#include "rf_link.h"
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

#define MOCK_FLASH_SIZE 0x6000u

typedef struct {
    uint8_t  mem[MOCK_FLASH_SIZE];
    unsigned erase_count;
    unsigned write_count;
    bool     fail_write;
} mock_flash_t;

typedef struct {
    unsigned layer_calls;
    uint8_t  last_layer;
    unsigned light_calls;
    uint8_t  last_light_mode;
    uint8_t  last_light_brightness;
    rgb_color_t last_light_color;
    uint8_t  last_light_flags;
    uint8_t  last_light_speed;
    bool     update_bank_on_light;
    unsigned recal_calls;
    bool     recal_ret;
    unsigned iap_calls;
    bool     iap_ret;
    unsigned save_hook_calls;
    bool     save_hook_ret;
} mock_hooks_ctx_t;

static int mock_flash_read(uint32_t offset, void *buf, uint32_t len, void *ctx)
{
    mock_flash_t *mf = (mock_flash_t *)ctx;
    if (!mf || !buf || offset + len > MOCK_FLASH_SIZE) {
        return -1;
    }
    memcpy(buf, mf->mem + offset, len);
    return 0;
}

static int mock_flash_erase(uint32_t offset, uint32_t len, void *ctx)
{
    mock_flash_t *mf = (mock_flash_t *)ctx;
    if (!mf || offset + len > MOCK_FLASH_SIZE) {
        return -1;
    }
    memset(mf->mem + offset, 0xFF, len);
    mf->erase_count++;
    return 0;
}

static int mock_flash_write(uint32_t offset, const void *buf, uint32_t len, void *ctx)
{
    mock_flash_t *mf = (mock_flash_t *)ctx;
    if (!mf || !buf || offset + len > MOCK_FLASH_SIZE || mf->fail_write) {
        return -1;
    }
    memcpy(mf->mem + offset, buf, len);
    mf->write_count++;
    return 0;
}

static void hook_on_layer(uint8_t layer, void *ctx)
{
    mock_hooks_ctx_t *h = (mock_hooks_ctx_t *)ctx;
    h->layer_calls++;
    h->last_layer = layer;
}

static bool hook_on_recal(void *ctx)
{
    mock_hooks_ctx_t *h = (mock_hooks_ctx_t *)ctx;
    h->recal_calls++;
    return h->recal_ret;
}

static bool hook_on_iap(void *ctx)
{
    mock_hooks_ctx_t *h = (mock_hooks_ctx_t *)ctx;
    h->iap_calls++;
    return h->iap_ret;
}

static bool hook_on_save(flash_cfg_t *cfg, const flash_cfg_data_t *data, void *ctx)
{
    mock_hooks_ctx_t *h = (mock_hooks_ctx_t *)ctx;
    h->save_hook_calls++;
    if (!h->save_hook_ret) {
        return false;
    }
    return flash_cfg_save(cfg, data);
}

typedef struct {
    mock_flash_t      mflash;
    flash_cfg_t       fcfg;
    flash_cfg_data_t  cfg_data;
    key_pipeline_t    keys;
    pwr_rails_t       pwr;
    rgb_sk6812_t      rgb;
    transport_mgr_t   tm;
    mock_hooks_ctx_t  hctx;
    studio_ctrl_t     sc;
} test_env_t;

static void hook_on_light(uint8_t mode,
                          uint8_t brightness,
                          rgb_color_t color,
                          uint8_t effect_flags,
                          uint8_t speed,
                          void *ctx)
{
    test_env_t *e = (test_env_t *)ctx;
    e->hctx.light_calls++;
    e->hctx.last_light_mode       = mode;
    e->hctx.last_light_brightness = brightness;
    e->hctx.last_light_color      = color;
    e->hctx.last_light_flags      = effect_flags;
    e->hctx.last_light_speed      = speed;
    if (e->hctx.update_bank_on_light) {
        e->cfg_data.banks[1].valid          = 1u;
        e->cfg_data.banks[1].rgb_mode       = mode;
        e->cfg_data.banks[1].rgb_brightness = brightness;
        e->cfg_data.banks[1].rgb_r          = color.r;
        e->cfg_data.banks[1].rgb_g          = color.g;
        e->cfg_data.banks[1].rgb_b          = color.b;
        e->cfg_data.banks[1].rgb_flags      = effect_flags;
        e->cfg_data.banks[1].rgb_speed      = speed;
    }
}

static void write_u16_le(uint8_t *dst, uint16_t v)
{
    dst[0] = (uint8_t)(v & 0xFFu);
    dst[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void write_u32_le(uint8_t *dst, uint32_t v)
{
    dst[0] = (uint8_t)(v & 0xFFu);
    dst[1] = (uint8_t)((v >> 8) & 0xFFu);
    dst[2] = (uint8_t)((v >> 16) & 0xFFu);
    dst[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void build_valid_profile(uint8_t out[HALL_PROFILE_SIZE], uint16_t rest_base)
{
    unsigned layer, k;
    memset(out, 0, HALL_PROFILE_SIZE);
    for (layer = 0u; layer < HALL_LAYERS; layer++) {
        for (k = 0u; k < HALL_KEYS; k++) {
            uint8_t *rec = out + ((layer * HALL_KEYS + k) * HALL_RECORD_SIZE);
            uint16_t rel = (uint16_t)(rest_base + layer * 10u + k);
            uint16_t prs = (uint16_t)(rel + 700u);
            write_u16_le(rec + 0u, rel);
            write_u16_le(rec + 2u, prs);
            rec[4] = (uint8_t)(0x04u + ((k + layer) % 24u));
            rec[5] = 0u;
            rec[6] = 45u;
            rec[7] = 8u;
        }
    }
}

static void env_init(test_env_t *e, bool use_save_hook)
{
    flash_cfg_hal_t fhal;
    transport_mgr_config_t tcfg;
    studio_ctrl_hooks_t hooks;
    uint8_t init_prof[HALL_PROFILE_SIZE];

    memset(e, 0, sizeof(*e));
    memset(e->mflash.mem, 0xFF, sizeof(e->mflash.mem));

    fhal.read       = mock_flash_read;
    fhal.erase      = mock_flash_erase;
    fhal.write      = mock_flash_write;
    fhal.irq_lock   = NULL;
    fhal.irq_unlock = NULL;
    fhal.ctx        = &e->mflash;
    CHECK(flash_cfg_init(&e->fcfg, &fhal));
    flash_cfg_data_init_defaults(&e->cfg_data);

    CHECK(key_pipeline_init_default(&e->keys, 2600u, 900, 50u, 5u, 0u));
    /* Katman 0..3 gecerli olsun ki layer gecis testleri calissin */
    build_valid_profile(init_prof, 2500u);
    CHECK(key_pipeline_load_profile(&e->keys, init_prof, 0u));
    memcpy(e->cfg_data.hall_profile, init_prof, HALL_PROFILE_SIZE);

    pwr_rails_init(&e->pwr, NULL);
    rgb_sk6812_init(&e->rgb, &e->pwr, NULL, RGB_SYSCLK_DEFAULT_HZ);

    transport_mgr_default_config(&tcfg);
    CHECK(transport_mgr_init(&e->tm, &tcfg, NULL, 100u));

    e->hctx.recal_ret     = true;
    e->hctx.iap_ret       = true;
    e->hctx.save_hook_ret = true;

    memset(&hooks, 0, sizeof(hooks));
    hooks.on_layer_changed    = hook_on_layer;
    hooks.on_recalibrate_rest = hook_on_recal;
    hooks.on_enter_iap        = hook_on_iap;
    hooks.on_save_flash       = use_save_hook ? hook_on_save : NULL;
    hooks.ctx                 = &e->hctx;

    CHECK(studio_ctrl_init(&e->sc,
                           &e->keys,
                           &e->rgb,
                           &e->fcfg,
                           &e->cfg_data,
                           &e->tm,
                           2633u,
                           900,
                           50u,
                           5u,
                           0u,
                           &hooks));
}

static void test_type1_rgb_profile(void)
{
    test_env_t e;
    uint8_t status = 0xFFu;
    uint8_t p1[7] = { (uint8_t)RGB_MODE_STATIC, 200u, 0x11u, 0x22u, 0x33u, 0u, 0u };
    uint8_t p2[7] = { (uint8_t)RGB_MODE_OFF, 0u, 0x44u, 0x55u, 0x66u, 1u, 0u };
    uint8_t bad_mode[7] = { (uint8_t)RGB_MODE_STARLIGHT + 1u, 100u, 1u, 2u, 3u, 0u, 0u };

    env_init(&e, false);

    /* Gecerli, flags=0 -> flash kaydi olmamali */
    CHECK(studio_ctrl_handle(&e.sc, 1u, 1u, p1, sizeof(p1), &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.rgb.engine.mode == RGB_MODE_STATIC);
    CHECK(e.rgb.engine.brightness == 200u);
    CHECK(e.rgb.engine.static_color.r == 0x11u);
    CHECK(e.rgb.engine.static_color.g == 0x22u);
    CHECK(e.rgb.engine.static_color.b == 0x33u);
    CHECK(e.rgb.engine.power_enable);
    CHECK(e.cfg_data.rgb_mode == (uint8_t)RGB_MODE_STATIC);
    CHECK(e.cfg_data.rgb_brightness == 200u);
    CHECK(e.cfg_data.rgb_r == 0x11u && e.cfg_data.rgb_g == 0x22u && e.cfg_data.rgb_b == 0x33u);
    CHECK(e.mflash.write_count == 0u);

    /* RGB_MODE_OFF + flags=1 -> power_enable=false ve flash save */
    CHECK(studio_ctrl_handle(&e.sc, 1u, 2u, p2, sizeof(p2), &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.rgb.engine.mode == RGB_MODE_OFF);
    CHECK(!e.rgb.engine.power_enable);
    CHECK(e.mflash.write_count == 1u);

    /* Gecersiz uzunluk ve gecersiz mod */
    CHECK(!studio_ctrl_handle(&e.sc, 1u, 3u, p1, 6u, &status));
    CHECK(status == USB_VERR_BAD_ARG);
    CHECK(!studio_ctrl_handle(&e.sc, 1u, 4u, bad_mode, sizeof(bad_mode), &status));
    CHECK(status == USB_VERR_BAD_ARG);
    CHECK(e.rgb.engine.mode == RGB_MODE_OFF);

    /* Flash yazma hatasinda STUDIO_CTRL_ERR */
    e.mflash.fail_write = true;
    p1[5] = 1u;
    CHECK(!studio_ctrl_handle(&e.sc, 1u, 5u, p1, sizeof(p1), &status));
    CHECK(status == STUDIO_CTRL_ERR);
}

static void test_type1_on_light_hook_runs_before_save(void)
{
    test_env_t e;
    uint8_t status = 0xFFu;
    uint8_t pkt[7] = { (uint8_t)RGB_MODE_BREATHING, 160u, 0x12u, 0x34u, 0x56u, 0x07u, 75u };
    uint8_t bad_speed[7] = { (uint8_t)RGB_MODE_BREATHING, 160u, 0x12u, 0x34u, 0x56u, 0x01u, 101u };
    flash_cfg_data_t reloaded;

    env_init(&e, false);
    e.hctx.update_bank_on_light = true;
    e.sc.hooks.on_light_changed = hook_on_light;
    e.sc.hooks.ctx              = &e;

    CHECK(studio_ctrl_handle(&e.sc, 1u, 77u, pkt, sizeof(pkt), &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.hctx.light_calls == 1u);
    CHECK(e.hctx.last_light_mode == (uint8_t)RGB_MODE_BREATHING);
    CHECK(e.hctx.last_light_brightness == 160u);
    CHECK(e.hctx.last_light_flags == 3u);
    CHECK(e.hctx.last_light_speed == 75u);
    CHECK(e.rgb.engine.effect_flags == 3u);
    CHECK(e.rgb.engine.speed_pct == 75u);
    CHECK(e.rgb.engine.breath_period_ms == 1125u);
    CHECK(e.rgb.engine.reactive_hit.r == 0x12u && e.rgb.engine.reactive_hit.g == 0x34u && e.rgb.engine.reactive_hit.b == 0x56u);
    CHECK(e.mflash.write_count == 1u);

    {
        flash_cfg_hal_t hal_copy = e.fcfg.hal;
        CHECK(flash_cfg_init(&e.fcfg, &hal_copy));
    }
    CHECK(flash_cfg_load(&e.fcfg, &reloaded));
    CHECK(reloaded.banks[1].valid == 1u);
    CHECK(reloaded.banks[1].rgb_mode == (uint8_t)RGB_MODE_BREATHING);
    CHECK(reloaded.banks[1].rgb_r == 0x12u && reloaded.banks[1].rgb_g == 0x34u && reloaded.banks[1].rgb_b == 0x56u);
    CHECK(reloaded.banks[1].rgb_flags == 3u);
    CHECK(reloaded.banks[1].rgb_speed == 75u);

    CHECK(!studio_ctrl_handle(&e.sc, 1u, 78u, bad_speed, sizeof(bad_speed), &status));
    CHECK(status == USB_VERR_BAD_ARG);
}

static void test_type2_active_layer(void)
{
    test_env_t e;
    uint8_t status = 0xFFu;
    uint8_t d1[1] = { 2u };
    uint8_t d2_nosave[2] = { 3u, 0u };
    uint8_t d2_save[2] = { 1u, 1u };
    uint8_t bad_layer[1] = { HALL_LAYERS };

    env_init(&e, false);

    CHECK(studio_ctrl_handle(&e.sc, 2u, 10u, d1, 1u, &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.keys.active_layer == 2u);
    CHECK(e.cfg_data.active_layer == 2u);
    CHECK(e.rgb.engine.active_layer == 2u);
    CHECK(e.hctx.layer_calls == 1u && e.hctx.last_layer == 2u);
    CHECK(e.mflash.write_count == 0u);

    CHECK(studio_ctrl_handle(&e.sc, 2u, 11u, d2_nosave, 2u, &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.keys.active_layer == 3u);
    CHECK(e.mflash.write_count == 0u);

    CHECK(studio_ctrl_handle(&e.sc, 2u, 12u, d2_save, 2u, &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.keys.active_layer == 1u);
    CHECK(e.mflash.write_count == 1u);

    CHECK(!studio_ctrl_handle(&e.sc, 2u, 13u, bad_layer, 1u, &status));
    CHECK(status == USB_VERR_BAD_ARG);
    CHECK(!studio_ctrl_handle(&e.sc, 2u, 14u, d2_save, 3u, &status));
    CHECK(status == USB_VERR_BAD_ARG);
    CHECK(e.hctx.layer_calls == 3u);

    /* Flash hatasinda STUDIO_CTRL_ERR */
    e.mflash.fail_write = true;
    CHECK(!studio_ctrl_handle(&e.sc, 2u, 15u, d2_save, 2u, &status));
    CHECK(status == STUDIO_CTRL_ERR);
}

static void test_type3_studio_ops(void)
{
    test_env_t e;
    uint8_t status = 0xFFu;
    flash_cfg_data_t reloaded;

    env_init(&e, true);

    /* 0x01 STUDIO_OP_SAVE */
    {
        uint8_t op[1] = { STUDIO_OP_SAVE };
        uint8_t custom_prof[HALL_PROFILE_SIZE];
        build_valid_profile(custom_prof, 2100u);
        CHECK(key_pipeline_load_profile(&e.keys, custom_prof, 2u));

        CHECK(studio_ctrl_handle(&e.sc, 3u, 20u, op, sizeof(op), &status));
        CHECK(status == USB_VERR_OK);
        CHECK(e.hctx.save_hook_calls == 1u);
        CHECK(e.mflash.write_count == 1u);
        CHECK(e.cfg_data.active_layer == 2u);
        CHECK(memcmp(e.cfg_data.hall_profile, custom_prof, HALL_PROFILE_SIZE) == 0);
        CHECK(flash_cfg_load(&e.fcfg, &reloaded));
        CHECK(reloaded.active_layer == 2u);
        CHECK(memcmp(reloaded.hall_profile, custom_prof, HALL_PROFILE_SIZE) == 0);

        /* Yanlis uzunluk */
        {
            uint8_t bad_len[2] = { STUDIO_OP_SAVE, 0u };
            CHECK(!studio_ctrl_handle(&e.sc, 3u, 21u, bad_len, 2u, &status));
            CHECK(status == USB_VERR_BAD_ARG);
        }
    }

    /* 0x02 STUDIO_OP_SET_TRANSPORT */
    {
        uint8_t t_rf[2]  = { STUDIO_OP_SET_TRANSPORT, FLASH_CFG_TRANSPORT_RF24 };
        uint8_t t_ble[3] = { STUDIO_OP_SET_TRANSPORT, FLASH_CFG_TRANSPORT_BLE, 1u };
        uint8_t t_bad[2] = { STUDIO_OP_SET_TRANSPORT, 3u };

        CHECK(studio_ctrl_handle(&e.sc, 3u, 22u, t_rf, sizeof(t_rf), &status));
        CHECK(status == USB_VERR_OK);
        CHECK(transport_mgr_get_mode(&e.tm) == TRANSPORT_MODE_RF24G);
        CHECK(e.cfg_data.transport_mode == FLASH_CFG_TRANSPORT_RF24);
        CHECK(e.mflash.write_count == 1u);

        CHECK(studio_ctrl_handle(&e.sc, 3u, 23u, t_ble, sizeof(t_ble), &status));
        CHECK(status == USB_VERR_OK);
        CHECK(transport_mgr_get_mode(&e.tm) == TRANSPORT_MODE_BLE);
        CHECK(e.cfg_data.transport_mode == FLASH_CFG_TRANSPORT_BLE);
        CHECK(e.mflash.write_count == 2u);

        CHECK(!studio_ctrl_handle(&e.sc, 3u, 24u, t_bad, sizeof(t_bad), &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(transport_mgr_get_mode(&e.tm) == TRANSPORT_MODE_BLE);
    }

    /* 0x03 STUDIO_OP_RECALIBRATE_REST */
    {
        uint8_t op[1] = { STUDIO_OP_RECALIBRATE_REST };
        e.hctx.recal_ret = true;
        CHECK(studio_ctrl_handle(&e.sc, 3u, 25u, op, sizeof(op), &status));
        CHECK(status == USB_VERR_OK);
        CHECK(e.hctx.recal_calls == 1u);

        e.hctx.recal_ret = false;
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 26u, op, sizeof(op), &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(e.hctx.recal_calls == 2u);

        e.sc.hooks.on_recalibrate_rest = NULL;
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 27u, op, sizeof(op), &status));
        CHECK(status == USB_VERR_UNSUPPORTED);
    }

    /* 0x04 STUDIO_OP_SET_VBAT_CAL */
    {
        /* -500 mV = 0xFE0C */
        uint8_t neg_ok[4] = { STUDIO_OP_SET_VBAT_CAL, 0x0Cu, 0xFEu, 1u };
        /* +500 mV = 0x01F4 */
        uint8_t pos_ok[3] = { STUDIO_OP_SET_VBAT_CAL, 0xF4u, 0x01u };
        /* -501 mV = 0xFE0B */
        uint8_t neg_bad[3] = { STUDIO_OP_SET_VBAT_CAL, 0x0Bu, 0xFEu };
        /* +501 mV = 0x01F5 */
        uint8_t pos_bad[3] = { STUDIO_OP_SET_VBAT_CAL, 0xF5u, 0x01u };

        CHECK(studio_ctrl_handle(&e.sc, 3u, 28u, neg_ok, sizeof(neg_ok), &status));
        CHECK(status == USB_VERR_OK);
        CHECK(e.cfg_data.vbat_cal_offset_mv == -500);
        CHECK(e.mflash.write_count == 3u);

        CHECK(studio_ctrl_handle(&e.sc, 3u, 29u, pos_ok, sizeof(pos_ok), &status));
        CHECK(status == USB_VERR_OK);
        CHECK(e.cfg_data.vbat_cal_offset_mv == 500);
        CHECK(e.mflash.write_count == 3u);

        CHECK(!studio_ctrl_handle(&e.sc, 3u, 30u, neg_bad, sizeof(neg_bad), &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 31u, pos_bad, sizeof(pos_bad), &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(e.cfg_data.vbat_cal_offset_mv == 500);
    }

    /* 0x05 STUDIO_OP_FACTORY_RESET */
    {
        uint8_t op[1] = { STUDIO_OP_FACTORY_RESET };
        unsigned prev_layer_calls = e.hctx.layer_calls;

        rgb_sk6812_set_mode(&e.rgb, RGB_MODE_OFF);
        rgb_sk6812_set_brightness(&e.rgb, 10u);
        rgb_sk6812_set_power(&e.rgb, false);

        CHECK(studio_ctrl_handle(&e.sc, 3u, 32u, op, sizeof(op), &status));
        CHECK(status == USB_VERR_OK);
        CHECK(e.cfg_data.active_layer == 0u);
        CHECK(e.cfg_data.vbat_cal_offset_mv == 0);
        CHECK(e.cfg_data.transport_mode == FLASH_CFG_TRANSPORT_AUTO);
        CHECK(e.keys.active_layer == 0u);
        CHECK(e.keys.core.key[0].released == 2633u);
        CHECK(e.keys.core.key[0].pressed == (uint16_t)(2633u + 900u));
        CHECK(e.rgb.engine.mode == RGB_MODE_LAYER_COLOR);
        CHECK(e.rgb.engine.brightness == 128u);
        CHECK(e.rgb.engine.power_enable);
        CHECK(e.rgb.engine.active_layer == 0u);
        CHECK(transport_mgr_get_mode(&e.tm) == TRANSPORT_MODE_AUTO);
        CHECK(e.hctx.layer_calls == prev_layer_calls + 1u);
        CHECK(e.hctx.last_layer == 0u);
        CHECK(e.mflash.write_count == 4u);
        CHECK(memcmp(e.cfg_data.hall_profile, e.keys.profile, HALL_PROFILE_SIZE) == 0);
        CHECK(flash_cfg_load(&e.fcfg, &reloaded));
        CHECK(memcmp(reloaded.hall_profile, e.keys.profile, HALL_PROFILE_SIZE) == 0);
    }

    /* 0x06 STUDIO_OP_ENTER_IAP */
    {
        uint8_t op[1] = { STUDIO_OP_ENTER_IAP };
        e.hctx.iap_ret = true;
        CHECK(studio_ctrl_handle(&e.sc, 3u, 33u, op, sizeof(op), &status));
        CHECK(status == USB_VERR_OK);
        CHECK(e.hctx.iap_calls == 1u);

        e.hctx.iap_ret = false;
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 34u, op, sizeof(op), &status));
        CHECK(status == STUDIO_CTRL_ERR);

        e.sc.hooks.on_enter_iap = NULL;
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 35u, op, sizeof(op), &status));
        CHECK(status == USB_VERR_UNSUPPORTED);
    }

    /* Bilinmeyen op, gecersiz alt komut uzunluklari ve bos veri */
    {
        uint8_t unk[1] = { 0x7Fu };
        uint8_t bad_tr1[1] = { STUDIO_OP_SET_TRANSPORT };
        uint8_t bad_tr4[4] = { STUDIO_OP_SET_TRANSPORT, 0u, 0u, 0u };
        uint8_t bad_recal[2] = { STUDIO_OP_RECALIBRATE_REST, 0u };
        uint8_t bad_vbat2[2] = { STUDIO_OP_SET_VBAT_CAL, 0u };
        uint8_t bad_vbat5[5] = { STUDIO_OP_SET_VBAT_CAL, 0u, 0u, 0u, 0u };
        uint8_t bad_rst[2] = { STUDIO_OP_FACTORY_RESET, 0u };
        uint8_t bad_iap[2] = { STUDIO_OP_ENTER_IAP, 0u };

        CHECK(!studio_ctrl_handle(&e.sc, 3u, 36u, unk, 1u, &status));
        CHECK(status == USB_VERR_UNSUPPORTED);
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 37u, unk, 0u, &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 38u, bad_tr1, sizeof(bad_tr1), &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 39u, bad_tr4, sizeof(bad_tr4), &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 40u, bad_recal, sizeof(bad_recal), &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 41u, bad_vbat2, sizeof(bad_vbat2), &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 42u, bad_vbat5, sizeof(bad_vbat5), &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 43u, bad_rst, sizeof(bad_rst), &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(!studio_ctrl_handle(&e.sc, 3u, 44u, bad_iap, sizeof(bad_iap), &status));
        CHECK(status == USB_VERR_BAD_ARG);
    }
}

static void send_chunk_checked(test_env_t *e,
                               uint16_t tx_id,
                               uint8_t profile_id,
                               uint16_t total_len,
                               uint16_t offset,
                               const uint8_t *payload,
                               uint8_t chunk_len,
                               bool expect_ok,
                               uint8_t expect_status)
{
    uint8_t buf[64];
    uint8_t status = 0xFFu;
    bool ok;

    CHECK((size_t)chunk_len + 5u <= sizeof(buf));
    buf[0] = profile_id;
    write_u16_le(buf + 1u, total_len);
    write_u16_le(buf + 3u, offset);
    if (chunk_len > 0u) {
        memcpy(buf + 5u, payload, chunk_len);
    }

    ok = studio_ctrl_handle(&e->sc, 4u, tx_id, buf, (uint8_t)(5u + chunk_len), &status);
    CHECK(ok == expect_ok);
    CHECK(status == expect_status);
}

static void test_type4_chunked_profile_and_errors(void)
{
    test_env_t e;
    uint8_t blob[STUDIO_CTRL_STAGING_SIZE];
    uint8_t orig_prof[HALL_PROFILE_SIZE];
    uint16_t tx = 100u;
    uint16_t off;
    flash_cfg_data_t loaded;

    env_init(&e, false);
    memcpy(orig_prof, e.keys.profile, HALL_PROFILE_SIZE);
    CHECK(key_pipeline_set_layer(&e.keys, 2u));

    /* 1. Sirali (in-order) gecerli 772 B profil yazimi */
    build_valid_profile(blob, 1900u);
    write_u32_le(blob + HALL_PROFILE_SIZE, flash_cfg_crc32(blob, HALL_PROFILE_SIZE));

    for (off = 0u; off < STUDIO_CTRL_STAGING_SIZE; off = (uint16_t)(off + 48u)) {
        uint16_t rem = (uint16_t)(STUDIO_CTRL_STAGING_SIZE - off);
        uint8_t clen = (rem > 48u) ? 48u : (uint8_t)rem;
        send_chunk_checked(&e, tx++, 1u, STUDIO_CTRL_STAGING_SIZE, off,
                           blob + off, clen, true, USB_VERR_OK);
        if ((uint16_t)(off + clen) < STUDIO_CTRL_STAGING_SIZE) {
            CHECK(e.sc.staging_active);
            CHECK(e.mflash.write_count == 0u);
        }
    }
    CHECK(!e.sc.staging_active);
    CHECK(e.mflash.write_count == 1u);
    CHECK(e.keys.active_layer == 2u);
    CHECK(memcmp(e.keys.profile, blob, HALL_PROFILE_SIZE) == 0);
    CHECK(memcmp(e.cfg_data.hall_profile, blob, HALL_PROFILE_SIZE) == 0);
    CHECK(flash_cfg_load(&e.fcfg, &loaded));
    CHECK(memcmp(loaded.hall_profile, blob, HALL_PROFILE_SIZE) == 0);

    /* Son parca tekrar geldiginde (dedup) flash'a tekrar yazmadan USB_VERR_OK donmeli */
    {
        uint16_t last_off = (uint16_t)((STUDIO_CTRL_STAGING_SIZE / 48u) * 48u);
        uint8_t last_len = (uint8_t)(STUDIO_CTRL_STAGING_SIZE - last_off);
        send_chunk_checked(&e, (uint16_t)(tx - 1u), 1u, STUDIO_CTRL_STAGING_SIZE,
                           last_off, blob + last_off, last_len, true, USB_VERR_OK);
        CHECK(e.mflash.write_count == 1u);
    }

    /* 2. Sira disi (out-of-order) 772 B profil yazimi (offset=0 ortada gelsin) */
    build_valid_profile(blob, 2222u);
    write_u32_le(blob + HALL_PROFILE_SIZE, flash_cfg_crc32(blob, HALL_PROFILE_SIZE));
    {
        /* 772 = 15 * 50 + 22 => 16 parca */
        uint16_t offs[16];
        uint8_t  lens[16];
        unsigned order[16] = { 5u, 15u, 2u, 0u, 10u, 1u, 14u, 7u, 3u, 12u, 8u, 4u, 11u, 6u, 13u, 9u };
        unsigned idx;
        for (idx = 0u; idx < 16u; idx++) {
            offs[idx] = (uint16_t)(idx * 50u);
            lens[idx] = (idx == 15u) ? 22u : 50u;
        }
        for (idx = 0u; idx < 16u; idx++) {
            unsigned p = order[idx];
            send_chunk_checked(&e, tx++, 2u, STUDIO_CTRL_STAGING_SIZE, offs[p],
                               blob + offs[p], lens[p], true, USB_VERR_OK);
            if (idx + 1u < 16u) {
                CHECK(e.sc.staging_active);
                CHECK(e.mflash.write_count == 1u);
            }
        }
        CHECK(!e.sc.staging_active);
        CHECK(e.mflash.write_count == 2u);
        CHECK(memcmp(e.keys.profile, blob, HALL_PROFILE_SIZE) == 0);
    }

    /* 3. Bozuk CRC-32 reddi */
    {
        uint8_t prev_prof[HALL_PROFILE_SIZE];
        memcpy(prev_prof, e.keys.profile, HALL_PROFILE_SIZE);

        build_valid_profile(blob, 2300u);
        write_u32_le(blob + HALL_PROFILE_SIZE,
                     flash_cfg_crc32(blob, HALL_PROFILE_SIZE) ^ 0x00000001u);

        for (off = 0u; off < STUDIO_CTRL_STAGING_SIZE; off = (uint16_t)(off + 48u)) {
            uint16_t rem = (uint16_t)(STUDIO_CTRL_STAGING_SIZE - off);
            uint8_t clen = (rem > 48u) ? 48u : (uint8_t)rem;
            bool is_last = ((uint16_t)(off + clen) == STUDIO_CTRL_STAGING_SIZE);
            send_chunk_checked(&e, tx++, 3u, STUDIO_CTRL_STAGING_SIZE, off,
                               blob + off, clen,
                               !is_last, is_last ? USB_VERR_BAD_ARG : USB_VERR_OK);
        }
        CHECK(!e.sc.staging_active);
        CHECK(e.mflash.write_count == 2u);
        CHECK(memcmp(e.keys.profile, prev_prof, HALL_PROFILE_SIZE) == 0);
    }

    /* 4. Gecerli CRC-32 ama gecersiz profil baytlari reddi */
    {
        uint8_t prev_prof[HALL_PROFILE_SIZE];
        memcpy(prev_prof, e.keys.profile, HALL_PROFILE_SIZE);

        build_valid_profile(blob, 2400u);
        blob[4] = 0x01u; /* Gecersiz HID kullanim kodu */
        write_u32_le(blob + HALL_PROFILE_SIZE, flash_cfg_crc32(blob, HALL_PROFILE_SIZE));

        for (off = 0u; off < STUDIO_CTRL_STAGING_SIZE; off = (uint16_t)(off + 48u)) {
            uint16_t rem = (uint16_t)(STUDIO_CTRL_STAGING_SIZE - off);
            uint8_t clen = (rem > 48u) ? 48u : (uint8_t)rem;
            bool is_last = ((uint16_t)(off + clen) == STUDIO_CTRL_STAGING_SIZE);
            send_chunk_checked(&e, tx++, 4u, STUDIO_CTRL_STAGING_SIZE, off,
                               blob + off, clen,
                               !is_last, is_last ? USB_VERR_BAD_ARG : USB_VERR_OK);
        }
        CHECK(!e.sc.staging_active);
        CHECK(e.mflash.write_count == 2u);
        CHECK(memcmp(e.keys.profile, prev_prof, HALL_PROFILE_SIZE) == 0);
    }

    /* 5. Sinir disi offset, yanlis total_len, 0 uzunluklu parca, kucuk cerceve (staging temizlenmeli) */
    {
        uint8_t dummy[16] = {0};
        uint8_t status = 0xFFu;

        send_chunk_checked(&e, tx++, 5u, STUDIO_CTRL_STAGING_SIZE, 0u, dummy, 16u,
                           true, USB_VERR_OK);
        CHECK(e.sc.staging_active);
        send_chunk_checked(&e, tx++, 5u, STUDIO_CTRL_STAGING_SIZE, 760u, dummy, 13u,
                           false, USB_VERR_BAD_ARG);
        CHECK(!e.sc.staging_active);
        CHECK(e.sc.rx_mask[0] == 0u);

        send_chunk_checked(&e, tx++, 5u, STUDIO_CTRL_STAGING_SIZE, 0u, dummy, 16u,
                           true, USB_VERR_OK);
        CHECK(e.sc.staging_active);
        send_chunk_checked(&e, tx++, 5u, STUDIO_CTRL_STAGING_SIZE, 800u, dummy, 1u,
                           false, USB_VERR_BAD_ARG);
        CHECK(!e.sc.staging_active);

        send_chunk_checked(&e, tx++, 5u, STUDIO_CTRL_STAGING_SIZE, 0u, dummy, 16u,
                           true, USB_VERR_OK);
        CHECK(e.sc.staging_active);
        send_chunk_checked(&e, tx++, 5u, 768u, 0u, dummy, 10u,
                           false, USB_VERR_BAD_ARG);
        CHECK(!e.sc.staging_active);

        send_chunk_checked(&e, tx++, 5u, STUDIO_CTRL_STAGING_SIZE, 0u, dummy, 16u,
                           true, USB_VERR_OK);
        CHECK(e.sc.staging_active);
        send_chunk_checked(&e, tx++, 5u, STUDIO_CTRL_STAGING_SIZE, 0u, dummy, 0u,
                           false, USB_VERR_BAD_ARG);
        CHECK(!e.sc.staging_active);

        send_chunk_checked(&e, tx++, 5u, STUDIO_CTRL_STAGING_SIZE, 0u, dummy, 16u,
                           true, USB_VERR_OK);
        CHECK(e.sc.staging_active);
        CHECK(!studio_ctrl_handle(&e.sc, 4u, tx++, dummy, 4u, &status));
        CHECK(status == USB_VERR_BAD_ARG);
        CHECK(!e.sc.staging_active);
    }

    /* 6. Yarim kalan aktarimin offset=0 ile yeniden baslatilmasi */
    {
        uint8_t bad_first[48];
        memset(bad_first, 0xAA, sizeof(bad_first));
        /* Yanlis veri ile offset=0 ve offset=48 gonder */
        send_chunk_checked(&e, tx++, 6u, STUDIO_CTRL_STAGING_SIZE, 0u, bad_first, 48u,
                           true, USB_VERR_OK);
        send_chunk_checked(&e, tx++, 6u, STUDIO_CTRL_STAGING_SIZE, 48u, bad_first, 48u,
                           true, USB_VERR_OK);
        CHECK(e.sc.staging_active);

        /* Ayni profile_id=6 icin offset=0'dan gecerli profili sifirdan baslat */
        build_valid_profile(blob, 2555u);
        write_u32_le(blob + HALL_PROFILE_SIZE, flash_cfg_crc32(blob, HALL_PROFILE_SIZE));
        for (off = 0u; off < STUDIO_CTRL_STAGING_SIZE; off = (uint16_t)(off + 48u)) {
            uint16_t rem = (uint16_t)(STUDIO_CTRL_STAGING_SIZE - off);
            uint8_t clen = (rem > 48u) ? 48u : (uint8_t)rem;
            send_chunk_checked(&e, tx++, 6u, STUDIO_CTRL_STAGING_SIZE, off,
                               blob + off, clen, true, USB_VERR_OK);
        }
        CHECK(!e.sc.staging_active);
        CHECK(e.mflash.write_count == 3u);
        CHECK(memcmp(e.keys.profile, blob, HALL_PROFILE_SIZE) == 0);
    }
    (void)orig_prof;
}

static void test_tx_dedup_and_wrappers(void)
{
    test_env_t e;
    uint8_t status = 0xFFu;
    uint8_t l1[2] = { 1u, 1u };
    uint8_t l2[2] = { 2u, 1u };
    uint8_t bad_l[1] = { 9u };

    env_init(&e, false);

    /* Ayni tx_id + ayni type: ikinci cagri katmani degistirmemeli, flash'a yazmamali */
    CHECK(studio_ctrl_handle(&e.sc, 2u, 0x1234u, l1, sizeof(l1), &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.keys.active_layer == 1u);
    CHECK(e.hctx.layer_calls == 1u);
    CHECK(e.mflash.write_count == 1u);

    /* Farkli payload gelse bile ayni (tx_id, type) onbellekten doner */
    CHECK(studio_ctrl_handle(&e.sc, 2u, 0x1234u, l2, sizeof(l2), &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.keys.active_layer == 1u);
    CHECK(e.hctx.layer_calls == 1u);
    CHECK(e.mflash.write_count == 1u);

    /* Araya baska tx_id girse bile onceki (tx_id, type) coklu-yuva onbelleginde korunur */
    CHECK(studio_ctrl_handle(&e.sc, 2u, 0x2222u, l2, sizeof(l2), &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.keys.active_layer == 2u);
    CHECK(e.hctx.layer_calls == 2u);
    CHECK(e.mflash.write_count == 2u);

    CHECK(studio_ctrl_handle(&e.sc, 2u, 0x1234u, l1, sizeof(l1), &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.keys.active_layer == 2u);
    CHECK(e.hctx.layer_calls == 2u);
    CHECK(e.mflash.write_count == 2u);

    /* Ayni tx_id ama FARKLI type -> yeni islem olarak calismali */
    {
        uint8_t recal[1] = { STUDIO_OP_RECALIBRATE_REST };
        CHECK(studio_ctrl_handle(&e.sc, 3u, 0x1234u, recal, 1u, &status));
        CHECK(status == USB_VERR_OK);
        CHECK(e.hctx.recal_calls == 1u);
    }

    /* Hatali islemin sonucu da onbellege alinmali */
    CHECK(!studio_ctrl_handle(&e.sc, 2u, 0x5555u, bad_l, 1u, &status));
    CHECK(status == USB_VERR_BAD_ARG);
    CHECK(!studio_ctrl_handle(&e.sc, 2u, 0x5555u, l1, sizeof(l1), &status));
    CHECK(status == USB_VERR_BAD_ARG);
    CHECK(e.keys.active_layer == 2u);
    CHECK(e.mflash.write_count == 2u);

    /* tx_id == 0 tekillestirilmez */
    CHECK(studio_ctrl_handle(&e.sc, 2u, 0u, l1, sizeof(l1), &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.keys.active_layer == 1u);
    CHECK(e.mflash.write_count == 3u);

    CHECK(studio_ctrl_handle(&e.sc, 2u, 0u, l2, sizeof(l2), &status));
    CHECK(status == USB_VERR_OK);
    CHECK(e.keys.active_layer == 2u);
    CHECK(e.mflash.write_count == 4u);

    /* USB & RF sarmalayici testleri */
    CHECK(studio_ctrl_on_usb(2u, 0x6001u, l2, 1u, &status, &e.sc));
    CHECK(status == USB_VERR_OK);
    CHECK(e.keys.active_layer == 2u);

    CHECK(studio_ctrl_on_rf(2u, 0x6002u, l1, 1u, &e.sc) == RF_CTRL_STATUS_OK);
    CHECK(e.keys.active_layer == 1u);
    CHECK(studio_ctrl_on_rf(2u, 0x6003u, bad_l, 1u, &e.sc) == RF_CTRL_STATUS_BAD_ARG);
    CHECK(studio_ctrl_on_rf(9u, 0x6004u, l1, 1u, &e.sc) == RF_CTRL_STATUS_UNSUPPORTED);

    /* Bilinmeyen tur ve NULL sc */
    CHECK(!studio_ctrl_handle(&e.sc, 5u, 0x6005u, l1, 1u, &status));
    CHECK(status == USB_VERR_UNSUPPORTED);
    CHECK(!studio_ctrl_handle(NULL, 2u, 1u, l1, 1u, &status));
    CHECK(status == USB_VERR_BAD_ARG);
}

int main(void)
{
    test_type1_rgb_profile();
    test_type1_on_light_hook_runs_before_save();
    test_type2_active_layer();
    test_type3_studio_ops();
    test_type4_chunked_profile_and_errors();
    test_tx_dedup_and_wrappers();

    if (g_failures != 0) {
        fprintf(stderr, "test_studio_ctrl: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_studio_ctrl: ALL PASSED\n");
    return 0;
}
