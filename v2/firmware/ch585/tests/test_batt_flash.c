#include "batt_policy.h"
#include "flash_cfg.h"
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

/* =========================================================================
 * Bolum 1: batt_policy birim testleri
 * ========================================================================= */

static void test_batt_ocv_table_and_bounds(void)
{
    /* Gecersiz aralik (<2500 mV veya >4400 mV) -> 255 bilinmiyor */
    CHECK(batt_mv_to_percent(0u) == BATT_PERCENT_UNKNOWN);
    CHECK(batt_mv_to_percent(2499u) == BATT_PERCENT_UNKNOWN);
    CHECK(batt_mv_to_percent(4401u) == BATT_PERCENT_UNKNOWN);
    CHECK(batt_mv_to_percent(6000u) == BATT_PERCENT_UNKNOWN);

    /* Tablo kirilim noktalari */
    CHECK(batt_mv_to_percent(2500u) == 0u);
    CHECK(batt_mv_to_percent(3000u) == 0u);
    CHECK(batt_mv_to_percent(3300u) == 5u);
    CHECK(batt_mv_to_percent(3500u) == 15u);
    CHECK(batt_mv_to_percent(3650u) == 35u);
    CHECK(batt_mv_to_percent(3750u) == 55u);
    CHECK(batt_mv_to_percent(3850u) == 75u);
    CHECK(batt_mv_to_percent(4000u) == 90u);
    CHECK(batt_mv_to_percent(4150u) == 98u);
    CHECK(batt_mv_to_percent(4200u) == 100u);
    CHECK(batt_mv_to_percent(4400u) == 100u);

    /* Ara degerler ve monotonluk */
    {
        uint16_t mv;
        uint8_t prev = 0u;
        CHECK(batt_mv_to_percent(3700u) == 45u);
        CHECK(batt_mv_to_percent(3800u) == 65u);
        for (mv = 2500u; mv <= 4400u; mv++) {
            uint8_t p = batt_mv_to_percent(mv);
            CHECK(p <= 100u);
            CHECK(p >= prev);
            prev = p;
        }
    }
}

static void test_batt_iir_and_spike_protection(void)
{
    batt_policy_t bp;
    unsigned i;

    batt_policy_init(&bp);
    CHECK(!bp.batt_present);
    CHECK(bp.percent == BATT_PERCENT_UNKNOWN);
    CHECK(!bp.rgb_allowed);
    CHECK(!bp.chg_en_pin_high);

    /* Ilk gecersiz okuma (pilsiz USB) -> batt_present=false */
    batt_policy_step(&bp, 0u, true, false);
    CHECK(!bp.batt_present);
    CHECK(bp.percent == BATT_PERCENT_UNKNOWN);
    CHECK(!bp.rgb_allowed);
    CHECK(!bp.low_battery_warn);
    CHECK(!bp.critical_shutdown);

    /* Ilk gecerli okuma (3800 mV) dogrudan filtreyi baslatir */
    batt_policy_step(&bp, 3800u, false, false);
    CHECK(bp.initialized);
    CHECK(bp.batt_present);
    CHECK(bp.filtered_mv == 3800u);
    CHECK(bp.percent == 65u);
    CHECK(bp.rgb_allowed);

    /* Tek seferlik asiri dusuk spike (0 mV) pil varligini dusurmemeli */
    batt_policy_step(&bp, 0u, false, false);
    CHECK(bp.batt_present);
    CHECK(bp.filtered_mv == 3800u);

    /* Tek seferlik yuksek spike (5000 mV) pil varligini dusurmemeli */
    batt_policy_step(&bp, 5000u, false, false);
    CHECK(bp.batt_present);
    CHECK(bp.filtered_mv == 3800u);

    /* Gecerli aralikta tek seferlik ani dusus (2800 mV): slew clamp + IIR 1/8 korumasi */
    batt_policy_step(&bp, 2800u, false, false);
    CHECK(bp.filtered_mv >= 3775u && bp.filtered_mv <= 3785u);
    CHECK(bp.rgb_allowed); /* Hala guvenle acik */

    /* 3800 mV'ye geri donup oturma */
    for (i = 0u; i < 40u; i++) {
        batt_policy_step(&bp, 3800u, false, false);
    }
    CHECK(bp.filtered_mv >= 3798u && bp.filtered_mv <= 3800u);

    /* 3 ardisik gecersiz okuma -> pil yok tespiti */
    batt_policy_step(&bp, 1000u, true, false);
    CHECK(bp.batt_present);
    batt_policy_step(&bp, 1000u, true, false);
    CHECK(bp.batt_present);
    batt_policy_step(&bp, 1000u, true, false);
    CHECK(!bp.batt_present);
    CHECK(bp.percent == BATT_PERCENT_UNKNOWN);
    CHECK(!bp.rgb_allowed);
}

static void feed_steady_mv(batt_policy_t *bp, uint16_t mv, bool vbus, bool chg_stat, unsigned n)
{
    unsigned i;
    for (i = 0u; i < n; i++) {
        batt_policy_step(bp, mv, vbus, chg_stat);
    }
}

static void test_batt_hysteresis_and_safety(void)
{
    batt_policy_t bp;

    /* 1. RGB boost histerezisi: >=3200 mV acilir, <3100 mV kesilir */
    batt_policy_init(&bp);
    batt_policy_step(&bp, 3150u, false, false);
    CHECK(!bp.rgb_allowed); /* 3150'de henuz 3200'e ulasilmadi */

    feed_steady_mv(&bp, 3220u, false, false, 30u);
    CHECK(bp.rgb_allowed);

    /* 3150'ye inince acik kalmaya devam etmeli (histerezis bandi) */
    feed_steady_mv(&bp, 3150u, false, false, 40u);
    CHECK(bp.rgb_allowed);

    /* 3090'a inince kesilmeli */
    feed_steady_mv(&bp, 3090u, false, false, 40u);
    CHECK(!bp.rgb_allowed);

    /* 3150'ye cikinca hala kapali kalmali (3200'e cikana kadar) */
    feed_steady_mv(&bp, 3150u, false, false, 40u);
    CHECK(!bp.rgb_allowed);

    /* 2. Dusuk pil uyarisi histerezisi: <3300 set, >=3400 temizlenir */
    batt_policy_init(&bp);
    batt_policy_step(&bp, 3350u, false, false);
    CHECK(!bp.low_battery_warn);

    feed_steady_mv(&bp, 3280u, false, false, 40u);
    CHECK(bp.low_battery_warn);

    feed_steady_mv(&bp, 3350u, false, false, 40u);
    CHECK(bp.low_battery_warn); /* 3400'e cikmadan temizlenmez */

    feed_steady_mv(&bp, 3420u, false, false, 40u);
    CHECK(!bp.low_battery_warn);

    /* 3. Kritik dusuk uyarisi: yalniz VBUS=0 iken <3050 mV */
    batt_policy_init(&bp);
    batt_policy_step(&bp, 3020u, true, true); /* VBUS=1 iken critical_shutdown=false */
    CHECK(!bp.critical_shutdown);
    CHECK(bp.charging);
    CHECK(bp.rgb_brightness_cap == BOARD_RGB_MAX_BRIGHTNESS_CHARGING);

    batt_policy_step(&bp, 3020u, false, false); /* VBUS=0 olunca kritik uyari */
    CHECK(bp.critical_shutdown);
    CHECK(!bp.charging);
    CHECK(bp.rgb_brightness_cap == 255u);

    /* VBUS geri gelince hemen temizlenir */
    batt_policy_step(&bp, 3020u, true, false);
    CHECK(!bp.critical_shutdown);

    /* 4. PB7 CHG_EN guvenlik kurali: VBUS=0 iken ASLA HIGH olmaz */
    batt_policy_set_charge_allowed(&bp, false);
    batt_policy_step(&bp, 3700u, true, false);
    CHECK(bp.chg_en_pin_high); /* VBUS=1 ve sarj kapali istendi -> HIGH */

    batt_policy_step(&bp, 3700u, false, false);
    CHECK(!bp.chg_en_pin_high); /* VBUS=0 -> ASLA HIGH degil */

    batt_policy_set_charge_allowed(&bp, true);
    batt_policy_step(&bp, 3700u, true, true);
    CHECK(!bp.chg_en_pin_high);
}

static void test_batt_rev22_ichg(void)
{
    batt_policy_t bp;
    bool a = false, b = false;

    batt_ichg_to_pins(BATT_ICHG_400MA, &a, &b);
    CHECK(!a && !b);
    batt_ichg_to_pins(BATT_ICHG_750MA, &a, &b);
    CHECK(a && !b);
    batt_ichg_to_pins(BATT_ICHG_1150MA, &a, &b);
    CHECK(!a && b);
    batt_ichg_to_pins(BATT_ICHG_1500MA, &a, &b);
    CHECK(a && b);

    CHECK(batt_ichg_level_to_ma(BATT_ICHG_400MA)  == 400u);
    CHECK(batt_ichg_level_to_ma(BATT_ICHG_750MA)  == 750u);
    CHECK(batt_ichg_level_to_ma(BATT_ICHG_1150MA) == 1150u);
    CHECK(batt_ichg_level_to_ma(BATT_ICHG_1500MA) == 1500u);

    batt_policy_init(&bp);
#if BOARD_REV >= 22
    CHECK(batt_policy_set_ichg(&bp, BATT_ICHG_1500MA));
    CHECK(bp.ichg_level == BATT_ICHG_1500MA);
#else
    CHECK(!batt_policy_set_ichg(&bp, BATT_ICHG_1500MA));
    CHECK(bp.ichg_level == BATT_ICHG_750MA);
#endif
}

/* =========================================================================
 * Bolum 2: flash_cfg RAM mock + CRC-32 + A/B ping-pong + bozulma testleri
 * ========================================================================= */

#define SIM_FLASH_TOTAL_SIZE    0x8000u /* 32 KB: 0x0000..0x7FFF */
#define SIM_BLE_SNV_OFFSET      0x7000u
#define SIM_IAP_OFFSET          0x6000u

typedef struct {
    uint8_t  mem[SIM_FLASH_TOTAL_SIZE];
    unsigned read_calls;
    unsigned erase_calls;
    unsigned write_calls;
    int      irq_depth;
    unsigned irq_lock_calls;
    unsigned irq_unlock_calls;
    bool     fail_next_erase;
    bool     fail_next_write;
    bool     corrupt_next_write;
    bool     range_violation;
    int      fail_read_slot;      /* -1: yok; 0/1: o slot ofsetindeki okumalar basarisiz */
    unsigned fail_read_count;     /* kalan basarisiz okuma sayisi (gecici hata) */
    uint32_t partial_write_len;   /* >0: yalniz bu kadar bayt yazilir, sonra hata (guc kesintisi) */
    uint32_t last_erase_offset;
} sim_flash_t;

static sim_flash_t g_sim;

static void sim_reset(void)
{
    memset(&g_sim, 0, sizeof(g_sim));
    memset(g_sim.mem, 0xFF, sizeof(g_sim.mem));
    g_sim.fail_read_slot = -1;
    /* IAP ve BLE_SNV alanlarina sentinel desen koy (dokunulmadigini dogrulamak icin) */
    memset(g_sim.mem + SIM_IAP_OFFSET, 0xA5, 0x1000u);
    memset(g_sim.mem + SIM_BLE_SNV_OFFSET, 0x5Au, 0x1000u);
}

static int sim_read(uint32_t offset, void *buf, uint32_t len, void *ctx)
{
    sim_flash_t *s = (sim_flash_t *)ctx;
    s->read_calls++;
    if (offset > FLASH_CFG_SAFE_LIMIT || len > (FLASH_CFG_SAFE_LIMIT - offset)) {
        s->range_violation = true;
        return -1;
    }
    if (s->fail_read_slot >= 0 && s->fail_read_count > 0u &&
        offset == (s->fail_read_slot ? FLASH_CFG_SLOT_B_OFFSET : FLASH_CFG_SLOT_A_OFFSET)) {
        s->fail_read_count--;
        return -1;
    }
    memcpy(buf, s->mem + offset, len);
    return 0;
}

static int sim_erase(uint32_t offset, uint32_t len, void *ctx)
{
    sim_flash_t *s = (sim_flash_t *)ctx;
    s->erase_calls++;
    if (offset > FLASH_CFG_SAFE_LIMIT || len > (FLASH_CFG_SAFE_LIMIT - offset)) {
        s->range_violation = true;
        return -1;
    }
    s->last_erase_offset = offset;
    if (s->fail_next_erase) {
        s->fail_next_erase = false;
        return -1;
    }
    memset(s->mem + offset, 0xFF, len);
    return 0;
}

static int sim_write(uint32_t offset, const void *buf, uint32_t len, void *ctx)
{
    sim_flash_t *s = (sim_flash_t *)ctx;
    s->write_calls++;
    if (offset > FLASH_CFG_SAFE_LIMIT || len > (FLASH_CFG_SAFE_LIMIT - offset)) {
        s->range_violation = true;
        return -1;
    }
    if (s->fail_next_write) {
        s->fail_next_write = false;
        return -1;
    }
    if (s->partial_write_len > 0u && s->partial_write_len < len) {
        uint32_t n = s->partial_write_len, i;
        const uint8_t *src = (const uint8_t *)buf;
        s->partial_write_len = 0u;
        for (i = 0u; i < n; i++) {
            s->mem[offset + i] &= src[i];
        }
        return -1; /* guc kesildi: kayit yarim kaldi */
    }
    /* Gercek NOR flash davranisi: yalniz 1 -> 0 bitleri temizlenebilir */
    {
        const uint8_t *src = (const uint8_t *)buf;
        uint32_t i;
        for (i = 0u; i < len; i++) {
            s->mem[offset + i] &= src[i];
        }
        if (s->corrupt_next_write && len > 16u) {
            s->corrupt_next_write = false;
            s->mem[offset + 16u] ^= 0x01u;
        }
    }
    return 0;
}

static uint32_t sim_irq_lock(void *ctx)
{
    sim_flash_t *s = (sim_flash_t *)ctx;
    s->irq_lock_calls++;
    s->irq_depth++;
    return 0xCAFE0001u;
}

static void sim_irq_unlock(uint32_t key, void *ctx)
{
    sim_flash_t *s = (sim_flash_t *)ctx;
    CHECK(key == 0xCAFE0001u);
    s->irq_unlock_calls++;
    s->irq_depth--;
}

static flash_cfg_hal_t make_sim_hal(void)
{
    flash_cfg_hal_t hal;
    hal.read       = sim_read;
    hal.erase      = sim_erase;
    hal.write      = sim_write;
    hal.irq_lock   = sim_irq_lock;
    hal.irq_unlock = sim_irq_unlock;
    hal.ctx        = &g_sim;
    return hal;
}

static void fill_sample_data(flash_cfg_data_t *d, uint8_t seed)
{
    size_t i;
    flash_cfg_data_init_defaults(d);
    for (i = 0u; i < sizeof(d->hall_profile); i++) {
        d->hall_profile[i] = (uint8_t)((seed + i * 7u) & 0xFFu);
    }
    d->active_layer       = (uint8_t)(seed & 3u);
    d->transport_mode     = (uint8_t)(seed % 3u);
    d->rgb_mode           = (uint8_t)(seed + 1u);
    d->rgb_brightness     = (uint8_t)(50u + seed);
    d->rgb_r              = (uint8_t)(10u + seed);
    d->rgb_g              = (uint8_t)(20u + seed);
    d->rgb_b              = (uint8_t)(30u + seed);
    d->rf_paired          = 1u;
    for (i = 0u; i < 6u; i++) {
        d->rf_peer_addr[i] = (uint8_t)(0xD0u + i + seed);
    }
    d->rf_dev_id          = (uint8_t)(seed + 3u);
    d->vbat_cal_offset_mv = (int16_t)((seed & 1u) ? -12 : 18);
}

static void test_flash_crc32_known_vector(void)
{
    const char vec[] = "123456789";
    CHECK(flash_cfg_crc32(vec, 9u) == 0xCBF43926u);
    CHECK(flash_cfg_crc32(vec, 0u) == 0x00000000u);
}

static void test_flash_ab_ping_pong_and_recovery(void)
{
    flash_cfg_hal_t hal = make_sim_hal();
    flash_cfg_t cfg;
    flash_cfg_data_t d1, d2, d3, loaded;
    unsigned i;

    sim_reset();
    CHECK(flash_cfg_init(&cfg, &hal));

    /* Bos flasta load false donmeli */
    CHECK(!flash_cfg_load(&cfg, &loaded));
    CHECK(!cfg.has_valid);
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_NONE);

    /* Ilk save -> Slot A, seq=1 */
    fill_sample_data(&d1, 1u);
    CHECK(flash_cfg_save(&cfg, &d1));
    CHECK(cfg.has_valid);
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A);
    CHECK(cfg.active_seq == 1u);
    CHECK(g_sim.irq_lock_calls == 1u && g_sim.irq_unlock_calls == 1u && g_sim.irq_depth == 0);

    /* Ikinci save -> Slot B, seq=2 */
    fill_sample_data(&d2, 2u);
    CHECK(flash_cfg_save(&cfg, &d2));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_B);
    CHECK(cfg.active_seq == 2u);

    /* Yeniden baslatma simule et: B daha yeni (seq=2) oldugu icin B yuklenmeli */
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_load(&cfg, &loaded));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_B);
    CHECK(cfg.active_seq == 2u);
    CHECK(memcmp(&loaded, &d2, sizeof(d2)) == 0);

    /* Ucuncu save -> Slot A, seq=3 */
    fill_sample_data(&d3, 3u);
    CHECK(flash_cfg_save(&cfg, &d3));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A);
    CHECK(cfg.active_seq == 3u);

    /* Aktif Slot A'yi (seq=3) boz -> yuklemede saglam Slot B (seq=2) secilmeli! */
    g_sim.mem[FLASH_CFG_SLOT_A_OFFSET + 64u] ^= 0x80u;
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_load(&cfg, &loaded));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_B);
    CHECK(cfg.active_seq == 2u);
    CHECK(memcmp(&loaded, &d2, sizeof(d2)) == 0);

    /* Slot B'yi de boz -> ikisi de bozuk, false donmeli */
    g_sim.mem[FLASH_CFG_SLOT_B_OFFSET + offsetof(flash_cfg_record_t, crc32)] ^= 0x01u;
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(!flash_cfg_load(&cfg, &loaded));
    CHECK(!cfg.has_valid);

    /* IAP (0x6000..0x6FFF) ve BLE_SNV (0x7000..0x7FFF) alanlarina hic dokunulmamali */
    CHECK(!g_sim.range_violation);
    for (i = 0u; i < 0x1000u; i++) {
        CHECK(g_sim.mem[SIM_IAP_OFFSET + i] == 0xA5u);
        CHECK(g_sim.mem[SIM_BLE_SNV_OFFSET + i] == 0x5Au);
    }
}

static void test_flash_save_failure_preserves_active(void)
{
    flash_cfg_hal_t hal = make_sim_hal();
    flash_cfg_t cfg;
    flash_cfg_data_t d1, d_bad, loaded;

    sim_reset();
    CHECK(flash_cfg_init(&cfg, &hal));

    fill_sample_data(&d1, 10u);
    CHECK(flash_cfg_save(&cfg, &d1));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A);
    CHECK(cfg.active_seq == 1u);

    /* 1. Silme hatasi -> mevcut Slot A bozulmaz */
    fill_sample_data(&d_bad, 20u);
    g_sim.fail_next_erase = true;
    CHECK(!flash_cfg_save(&cfg, &d_bad));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A);
    CHECK(cfg.active_seq == 1u);
    CHECK(g_sim.irq_depth == 0);

    /* 2. Yazma hatasi -> mevcut Slot A bozulmaz */
    g_sim.fail_next_write = true;
    CHECK(!flash_cfg_save(&cfg, &d_bad));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A);
    CHECK(cfg.active_seq == 1u);

    /* 3. Yazma sirasinda sessiz bit hatasi -> read-back verify yakalar, Slot A korunur */
    g_sim.corrupt_next_write = true;
    CHECK(!flash_cfg_save(&cfg, &d_bad));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A);
    CHECK(cfg.active_seq == 1u);

    /* Yeniden yuklemede d1 hala eksiksiz gelmeli */
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_load(&cfg, &loaded));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A);
    CHECK(memcmp(&loaded, &d1, sizeof(d1)) == 0);
}

static void test_flash_seq_wrap_and_null_guards(void)
{
    flash_cfg_hal_t hal = make_sim_hal();
    flash_cfg_t cfg;
    flash_cfg_data_t d1, d2, loaded;

    sim_reset();
    CHECK(flash_cfg_init(&cfg, &hal));

    /* seq = 0xFFFFFFFE yazilip sonraki kaydin 1'e sarmasi ve daha yeni secilmesi */
    fill_sample_data(&d1, 41u);
    CHECK(flash_cfg_save(&cfg, &d1));
    cfg.active_seq = 0xFFFFFFFEu; /* Sonraki save seq=1 (0xFFFFFFFF atlanarak) uretir */
    /* Slot A'ya dogrudan seq=0xFFFFFFFE koyup Slot B'ye save tetikleyelim */
    {
        flash_cfg_record_t rec_hi;
        memset(&rec_hi, 0, sizeof(rec_hi));
        rec_hi.magic       = FLASH_CFG_MAGIC;
        rec_hi.version     = FLASH_CFG_VERSION;
        rec_hi.payload_len = (uint16_t)sizeof(flash_cfg_data_t);
        rec_hi.seq         = 0xFFFFFFFEu;
        rec_hi.data        = d1;
        rec_hi.crc32       = flash_cfg_crc32(&rec_hi, offsetof(flash_cfg_record_t, crc32));
        (void)sim_erase(FLASH_CFG_SLOT_A_OFFSET, FLASH_CFG_SLOT_SIZE, &g_sim);
        (void)sim_write(FLASH_CFG_SLOT_A_OFFSET, &rec_hi, (uint32_t)sizeof(rec_hi), &g_sim);
    }

    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_load(&cfg, &loaded));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A);
    CHECK(cfg.active_seq == 0xFFFFFFFEu);

    fill_sample_data(&d2, 42u);
    CHECK(flash_cfg_save(&cfg, &d2));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_B);
    CHECK(cfg.active_seq == 1u); /* 0xFFFFFFFF atlandi! */

    /* Yeniden load'da 1, 0xFFFFFFFE'den daha yeni secilmeli */
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_load(&cfg, &loaded));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_B);
    CHECK(cfg.active_seq == 1u);
    CHECK(memcmp(&loaded, &d2, sizeof(d2)) == 0);

    /* NULL kontrolleri */
    CHECK(!flash_cfg_init(NULL, &hal));
    CHECK(!flash_cfg_init(&cfg, NULL));
    CHECK(!flash_cfg_load(NULL, &loaded));
    CHECK(!flash_cfg_load(&cfg, NULL));
    CHECK(!flash_cfg_save(NULL, &d1));
    CHECK(!flash_cfg_save(&cfg, NULL));
    CHECK(!flash_cfg_record_is_valid(NULL));
}

static void set_fail_read(int slot, unsigned count)
{
    g_sim.fail_read_slot = slot;
    g_sim.fail_read_count = count;
}

/* (a) Dolu flasta init -> dogrudan save: saglam A silinmeden B'ye yazilir. */
static void test_flash_save_after_init_on_populated_flash(void)
{
    flash_cfg_hal_t hal = make_sim_hal();
    flash_cfg_t cfg;
    flash_cfg_data_t d1, d2, loaded;
    uint8_t a_before[FLASH_CFG_SLOT_SIZE];

    sim_reset();
    CHECK(flash_cfg_init(&cfg, &hal));
    fill_sample_data(&d1, 61u);
    CHECK(flash_cfg_save(&cfg, &d1));
    CHECK(cfg.probed && cfg.active_slot == FLASH_CFG_SLOT_A && cfg.active_seq == 1u);
    memcpy(a_before, g_sim.mem + FLASH_CFG_SLOT_A_OFFSET, sizeof(a_before));

    /* Yeniden baslatma: load cagirmadan dogrudan save */
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(!cfg.probed);
    g_sim.erase_calls = 0u;
    fill_sample_data(&d2, 62u);
    CHECK(flash_cfg_save(&cfg, &d2));
    CHECK(g_sim.erase_calls == 1u);
    CHECK(g_sim.last_erase_offset == FLASH_CFG_SLOT_B_OFFSET);
    CHECK(memcmp(a_before, g_sim.mem + FLASH_CFG_SLOT_A_OFFSET, sizeof(a_before)) == 0);
    CHECK(cfg.probed && cfg.active_slot == FLASH_CFG_SLOT_B && cfg.active_seq == 2u);

    /* Bir kez daha yeniden baslat: B aktif -> sonraki save A'ya gider */
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_load(&cfg, &loaded));
    CHECK(cfg.probed && cfg.active_slot == FLASH_CFG_SLOT_B);
    CHECK(memcmp(&loaded, &d2, sizeof(d2)) == 0);
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_save(&cfg, &d1));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A && cfg.active_seq == 3u);
    CHECK(!g_sim.range_violation);
}

/* (b) Gecici okuma hatasi: save silme yapmaz, false doner; hata gecince basarir. */
static void test_flash_transient_read_error_defers_erase(void)
{
    flash_cfg_hal_t hal = make_sim_hal();
    flash_cfg_t cfg;
    flash_cfg_data_t d1, d2, loaded;
    uint8_t snap[2u * FLASH_CFG_SLOT_SIZE];

    sim_reset();
    CHECK(flash_cfg_init(&cfg, &hal));
    fill_sample_data(&d1, 71u);
    CHECK(flash_cfg_save(&cfg, &d1));
    memcpy(snap, g_sim.mem, sizeof(snap));

    /* B slotu okunamiyor, A saglam: load A'yi kullanir ama probed=false */
    CHECK(flash_cfg_init(&cfg, &hal));
    set_fail_read(1, 1u);
    CHECK(flash_cfg_load(&cfg, &loaded));
    CHECK(cfg.has_valid && cfg.active_slot == FLASH_CFG_SLOT_A);
    CHECK(!cfg.probed);
    CHECK(memcmp(&loaded, &d1, sizeof(d1)) == 0);

    /* Bu kez save sirasindaki kesif B'de hata alir -> silme/yazma yok */
    set_fail_read(1, 1u);
    g_sim.erase_calls = 0u;
    g_sim.write_calls = 0u;
    fill_sample_data(&d2, 72u);
    CHECK(!flash_cfg_save(&cfg, &d2));
    CHECK(g_sim.erase_calls == 0u && g_sim.write_calls == 0u);
    CHECK(memcmp(snap, g_sim.mem, sizeof(snap)) == 0);
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A && cfg.active_seq == 1u);
    CHECK(g_sim.irq_depth == 0);

    /* A okunamiyorsa (sagliga emin olunamaz) da silme yok */
    CHECK(flash_cfg_init(&cfg, &hal));
    set_fail_read(0, 1u);
    CHECK(!flash_cfg_save(&cfg, &d2));
    CHECK(g_sim.erase_calls == 0u);
    CHECK(memcmp(snap, g_sim.mem, sizeof(snap)) == 0);

    /* Hata gecti: ayni cfg ile tekrar save basarir ve A korunur */
    CHECK(flash_cfg_save(&cfg, &d2));
    CHECK(cfg.probed && cfg.active_slot == FLASH_CFG_SLOT_B && cfg.active_seq == 2u);
    CHECK(memcmp(snap, g_sim.mem, FLASH_CFG_SLOT_SIZE) == 0);

    CHECK(!g_sim.range_violation);
}

static int sim_read_always_fail(uint32_t offset, void *buf, uint32_t len, void *ctx)
{
    (void)offset; (void)buf; (void)len; (void)ctx;
    return -1;
}

static void test_flash_both_slots_io_error(void)
{
    flash_cfg_hal_t hal = make_sim_hal();
    flash_cfg_t cfg;
    flash_cfg_data_t d1, loaded;

    sim_reset();
    hal.read = sim_read_always_fail;
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(!flash_cfg_load(&cfg, &loaded));
    CHECK(!cfg.has_valid && !cfg.probed && cfg.active_slot == FLASH_CFG_SLOT_NONE);
    fill_sample_data(&d1, 5u);
    CHECK(!flash_cfg_save(&cfg, &d1));
    CHECK(g_sim.erase_calls == 0u && g_sim.write_calls == 0u);
    CHECK(!cfg.probed);
}

/* Bos/gecersiz slot ile G/Ç hatasi ayri: bos flaşta load false ama probed=true. */
static void test_flash_blank_vs_invalid_vs_io(void)
{
    flash_cfg_hal_t hal = make_sim_hal();
    flash_cfg_t cfg;
    flash_cfg_data_t d1, loaded;

    sim_reset();
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(!flash_cfg_load(&cfg, &loaded));
    CHECK(cfg.probed && !cfg.has_valid);

    fill_sample_data(&d1, 9u);
    CHECK(flash_cfg_save(&cfg, &d1));
    /* A bozuldu (gecersiz), B bos -> load false ama probed=true; save A'ya yazar */
    g_sim.mem[FLASH_CFG_SLOT_A_OFFSET + 20u] ^= 0x40u;
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(!flash_cfg_load(&cfg, &loaded));
    CHECK(cfg.probed && !cfg.has_valid);
    CHECK(flash_cfg_save(&cfg, &d1));
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A && cfg.active_seq == 1u);
}

/* (c) Silme basarili, yazma yarida kesilir (sayfa siniri 256 B): sagliga dokunulmaz. */
static void test_flash_power_loss_mid_write_page_boundary(void)
{
    static const uint32_t cuts[] = { 1u, 255u, 256u, 257u };
    flash_cfg_hal_t hal = make_sim_hal();
    flash_cfg_t cfg;
    flash_cfg_data_t d1, d2, d3, loaded;
    uint8_t a_before[FLASH_CFG_SLOT_SIZE];
    unsigned i;

    for (i = 0u; i < sizeof(cuts) / sizeof(cuts[0]); i++) {
        sim_reset();
        CHECK(flash_cfg_init(&cfg, &hal));
        fill_sample_data(&d1, 81u);
        CHECK(flash_cfg_save(&cfg, &d1));
        memcpy(a_before, g_sim.mem + FLASH_CFG_SLOT_A_OFFSET, sizeof(a_before));

        fill_sample_data(&d2, 82u);
        g_sim.partial_write_len = cuts[i];
        CHECK(!flash_cfg_save(&cfg, &d2));
        CHECK(cfg.active_slot == FLASH_CFG_SLOT_A && cfg.active_seq == 1u && cfg.has_valid);
        CHECK(memcmp(a_before, g_sim.mem + FLASH_CFG_SLOT_A_OFFSET, sizeof(a_before)) == 0);
        CHECK(g_sim.irq_depth == 0);

        /* Yeniden baslatma: yarim B gecersiz, A secilir */
        CHECK(flash_cfg_init(&cfg, &hal));
        CHECK(flash_cfg_load(&cfg, &loaded));
        CHECK(cfg.active_slot == FLASH_CFG_SLOT_A && cfg.probed);
        CHECK(memcmp(&loaded, &d1, sizeof(d1)) == 0);

        /* Tekrar save: yarim B yeniden silinip yazilir */
        fill_sample_data(&d3, 83u);
        CHECK(flash_cfg_save(&cfg, &d3));
        CHECK(cfg.active_slot == FLASH_CFG_SLOT_B && cfg.active_seq == 2u);
        CHECK(flash_cfg_init(&cfg, &hal));
        CHECK(flash_cfg_load(&cfg, &loaded));
        CHECK(memcmp(&loaded, &d3, sizeof(d3)) == 0);
    }

    /* Erase basarili + write basarisiz (tam hata): saglam A ve durum korunur */
    sim_reset();
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_save(&cfg, &d1));
    g_sim.fail_next_write = true;
    CHECK(!flash_cfg_save(&cfg, &d2));
    CHECK(g_sim.erase_calls == 2u);
    CHECK(cfg.active_slot == FLASH_CFG_SLOT_A && cfg.active_seq == 1u);
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_load(&cfg, &loaded));
    CHECK(memcmp(&loaded, &d1, sizeof(d1)) == 0);
}

static int dummy_irq_ok;
static uint32_t half_irq_lock(void *ctx) { (void)ctx; return 0u; }
static void half_irq_unlock(uint32_t key, void *ctx) { (void)key; (void)ctx; dummy_irq_ok++; }

static void test_flash_irq_pair_validation(void)
{
    flash_cfg_hal_t hal = make_sim_hal();
    flash_cfg_t cfg;

    hal.irq_unlock = NULL;
    hal.irq_lock = half_irq_lock;
    CHECK(!flash_cfg_init(&cfg, &hal));
    hal.irq_lock = NULL;
    hal.irq_unlock = half_irq_unlock;
    CHECK(!flash_cfg_init(&cfg, &hal));
    hal.irq_unlock = NULL;
    CHECK(flash_cfg_init(&cfg, &hal)); /* ikisi de bos: gecerli */
    hal.irq_lock = half_irq_lock;
    hal.irq_unlock = half_irq_unlock;
    CHECK(flash_cfg_init(&cfg, &hal));
}

static void test_flash_rf_bond_ext_accessors(void)
{
    flash_cfg_data_t d, d2, loaded;
    flash_cfg_hal_t hal = make_sim_hal();
    flash_cfg_t cfg;
    uint8_t addr[6] = { 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6 };
    uint8_t out[6];
    uint32_t cm = 0u, ep = 0u;

    flash_cfg_data_init_defaults(&d);
    CHECK(flash_cfg_set_rf_bond_ext(&d, addr, 0x11223344u, 0xAABBCCDDu));
    /* Acik little-endian yerlesim */
    CHECK(memcmp(&d.reserved[0], addr, 6u) == 0);
    CHECK(d.reserved[6] == 0x44u && d.reserved[7] == 0x33u &&
          d.reserved[8] == 0x22u && d.reserved[9] == 0x11u);
    CHECK(d.reserved[10] == 0xDDu && d.reserved[11] == 0xCCu &&
          d.reserved[12] == 0xBBu && d.reserved[13] == 0xAAu);
    CHECK(d.reserved[14] == 0u && d.reserved[15] == 0u);
    CHECK(flash_cfg_get_rf_bond_ext(&d, out, &cm, &ep));
    CHECK(memcmp(out, addr, 6u) == 0 && cm == 0x11223344u && ep == 0xAABBCCDDu);

    /* NULL korumalari */
    CHECK(!flash_cfg_set_rf_bond_ext(NULL, addr, 1u, 2u));
    CHECK(!flash_cfg_get_rf_bond_ext(NULL, out, &cm, &ep));
    CHECK(flash_cfg_get_rf_bond_ext(&d, NULL, NULL, NULL));

    /* Flash'tan gidip gelince korunur */
    sim_reset();
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_save(&cfg, &d));
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_load(&cfg, &loaded));
    memset(&d2, 0, sizeof(d2));
    CHECK(flash_cfg_get_rf_bond_ext(&loaded, out, &cm, &ep));
    CHECK(memcmp(out, addr, 6u) == 0 && cm == 0x11223344u && ep == 0xAABBCCDDu);
}

static void test_flash_profile_banks_and_rf_bond_coexist(void)
{
    flash_cfg_data_t d, loaded;
    flash_cfg_hal_t hal = make_sim_hal();
    flash_cfg_t cfg;
    uint8_t addr[6] = { 0x10, 0x20, 0x30, 0x40, 0x50, 0x60 };
    uint8_t out[6];
    uint32_t cm = 0u, ep = 0u;

    flash_cfg_data_init_defaults(&d);
    CHECK(flash_cfg_set_rf_bond_ext(&d, addr, 0xCAFEBABEu, 42u));
    d.ble_slot           = 2u;
    d.lighting_idle_code = 3u;
    d.banks[0].valid          = 1u;
    d.banks[0].active_layer   = 1u;
    d.banks[0].rgb_mode       = 1u;
    d.banks[0].rgb_brightness = 200u;
    d.banks[0].rgb_r          = 0xFFu;
    d.banks[0].rgb_g          = 0x11u;
    d.banks[0].rgb_b          = 0x22u;
    d.banks[1].valid          = 1u;
    d.banks[1].active_layer   = 2u;
    d.banks[1].rgb_mode       = 2u;
    d.banks[1].rgb_brightness = 150u;
    d.banks[1].rgb_r          = 0x00u;
    d.banks[1].rgb_g          = 0xAAu;
    d.banks[1].rgb_b          = 0xBBu;
    d.banks[2].valid          = 1u;
    d.banks[2].active_layer   = 3u;
    d.banks[2].rgb_mode       = 4u;
    d.banks[2].rgb_brightness = 90u;
    d.banks[2].rgb_r          = 0x33u;
    d.banks[2].rgb_g          = 0x44u;
    d.banks[2].rgb_b          = 0x55u;

    sim_reset();
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_save(&cfg, &d));
    CHECK(flash_cfg_init(&cfg, &hal));
    CHECK(flash_cfg_load(&cfg, &loaded));

    CHECK(loaded.ble_slot == 2u);
    CHECK(loaded.lighting_idle_code == 3u);
    CHECK(flash_cfg_get_rf_bond_ext(&loaded, out, &cm, &ep));
    CHECK(memcmp(out, addr, 6u) == 0 && cm == 0xCAFEBABEu && ep == 42u);
    CHECK(loaded.banks[0].valid == 1u && loaded.banks[0].active_layer == 1u && loaded.banks[0].rgb_r == 0xFFu);
    CHECK(loaded.banks[1].valid == 1u && loaded.banks[1].active_layer == 2u && loaded.banks[1].rgb_g == 0xAAu);
    CHECK(loaded.banks[2].valid == 1u && loaded.banks[2].active_layer == 3u && loaded.banks[2].rgb_mode == 4u);
}

int main(void)
{
    test_batt_ocv_table_and_bounds();
    test_batt_iir_and_spike_protection();
    test_batt_hysteresis_and_safety();
    test_batt_rev22_ichg();

    test_flash_crc32_known_vector();
    test_flash_ab_ping_pong_and_recovery();
    test_flash_save_failure_preserves_active();
    test_flash_seq_wrap_and_null_guards();
    test_flash_save_after_init_on_populated_flash();
    test_flash_transient_read_error_defers_erase();
    test_flash_both_slots_io_error();
    test_flash_blank_vs_invalid_vs_io();
    test_flash_power_loss_mid_write_page_boundary();
    test_flash_irq_pair_validation();
    test_flash_rf_bond_ext_accessors();
    test_flash_profile_banks_and_rf_bond_coexist();

    if (g_failures != 0) {
        fprintf(stderr, "test_batt_flash: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_batt_flash: ALL PASSED\n");
    return 0;
}
