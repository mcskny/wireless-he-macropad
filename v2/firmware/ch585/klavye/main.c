#include "board_config.h"
#include "board_pins.h"
#include "sys_boot.h"
#include "pwr_rails.h"
#include "adc_scan.h"
#include "key_pipeline.h"
#include "serial_log.h"
#include "usb_hs_hid.h"
#include "usb_vendor_proto.h"
#include "sr165.h"
#include "encoder.h"
#include "layer_leds.h"
#include "power_mgr.h"
#include "batt_policy.h"
#include "flash_cfg.h"
#include "rgb_sk6812.h"
#include "transport_mgr.h"
#include "studio_ctrl.h"
#include "wireless_ux.h"
#if BOARD_BLE_ENABLE
#include "ble_hid.h"
#endif
#if BOARD_RF_ENABLE
#include "rf_kbd.h"
#endif
#include "CH58x_common.h"
#include <string.h>

/*
 * Macropad v2 Klavye Firmware — 1. ve 2. Dalga (Adim 4..7 + Adim 14)
 *
 *  - Adim 4: 32 MHz HSE-PLL (62.4 MHz) + 32.768 kHz LSE (X1) + dahili DC-DC +
 *            Rev 2.1/KTM1301TA guvenli GPIO + IWDG.
 *  - Adim 5: DIG_VCC surekli acik (PB4=LOW), LP5907 (PB16=HIGH) kontrollu acilis,
 *            TPS61023 (PB17) kapali/guvenlikli, CHG_EN (PB7) VBUS=0 korumali.
 *  - Adim 6: 12 analog Hall + VANA_SENSE + VBAT_SENSE donanim tarama + DMA + PGA -6 dB.
 *  - Adim 7: hall_core + HID NKRO (16 B) donusumu + seri porttan canli ADC & tus telemetrisi.
 *  - Adim 14: USB 2.0 HS/FS bilesik HID (NKRO klavye + Consumer + Gamepad + Vendor/Raw HID)
 *             ve Vendor kanalindan seri telemetri kopyasi + Studio komut zemini.
 */

/* Vendor TX kuyrugunda Studio komut yanitlari icin ayrilan en az bos yuva sayisi */
#define VENDOR_TX_CMD_RESERVE   2u

static pwr_rails_t        g_pwr;
static key_pipeline_t     g_keys;
static usb_vendor_state_t g_vstate;
static batt_policy_t      g_batt;
static flash_cfg_t        g_flash_cfg;
static flash_cfg_data_t   g_cfg_data;
static rgb_sk6812_t       g_rgb;
static power_mgr_t        g_pm;
volatile uint8_t          g_pm_mode = 0u;
volatile uint8_t          g_active_ble_slot = 0u;
volatile uint8_t          g_active_profile_bank = 0u;
static power_mgr_ch585_ctx_t g_pm_hw_ctx;
static pm_hal_t           g_pm_hw_hal;
static transport_mgr_t    g_tm;
static studio_ctrl_t      g_studio_ctrl;
static wireless_ux_t      g_wux;
static uint16_t           g_wux_suppress_mask = 0u;
static bool               g_wux_cfg_dirty = false;
static encoder_t          g_enc;
static btn_debounce_t     g_btn_enc;
static btn_debounce_t     g_btn_layer;
static char               g_line_buf[256];
static bool               g_rgb_sleeping = false;
static bool               g_iap_reboot_pending = false;
static uint32_t           g_iap_reboot_req_ms = 0u;

static uint8_t g_prev_usb_kbd[PROTO_HID_KEYBOARD_SIZE];
static uint8_t g_prev_usb_con[PROTO_HID_CONSUMER_SIZE];
static uint8_t g_prev_usb_gp[PROTO_HID_GAMEPAD_SIZE];
static uint8_t g_cur_con[PROTO_HID_CONSUMER_SIZE];
static uint8_t g_vendor_seq = 0u;
static int16_t g_enc_pending = 0;
static uint16_t g_con_pulse_usage = 0u;
static bool g_con_pulse_active = false;

#if BOARD_BLE_ENABLE
static uint8_t  g_prev_ble_kbd[PROTO_HID_KEYBOARD_SIZE];
static uint8_t  g_prev_ble_con[PROTO_HID_CONSUMER_SIZE];
static uint8_t  g_prev_ble_gp[PROTO_HID_GAMEPAD_SIZE];
static bool     g_ble_force_sync = true;
static bool     g_ble_was_connected = false;
static uint32_t g_ble_cccd_epoch = 0u;
#endif

#if BOARD_RF_ENABLE
static rf_pair_bond_t g_rf_saved_bond;
static bool           g_rf_has_saved_bond = false;
static bool           g_rf_stack_inited = false;
static bool           g_rf_bond_save_pending = false;
static uint32_t       g_rf_last_slot_us = 0u;
#endif

static uint8_t resolve_profile_bank(transport_active_t carrier, uint8_t ble_slot)
{
    if (carrier == TRANSPORT_ACTIVE_BLE &&
        ble_slot >= 1u &&
        ble_slot < FLASH_CFG_PROFILE_BANKS) {
        return ble_slot;
    }
    return 0u; /* USB + 2.4 GHz + BLE Cihaz 1 ortak bank */
}

static void sync_hw_to_bank(uint8_t bank)
{
    flash_cfg_bank_t *b;

    if (bank >= FLASH_CFG_PROFILE_BANKS) {
        return;
    }
    b = &g_cfg_data.banks[bank];
    b->valid          = 1u;
    b->active_layer   = g_keys.active_layer;
    b->rgb_mode       = (uint8_t)g_rgb.engine.mode;
    b->rgb_brightness = g_rgb.engine.brightness;
    b->rgb_r          = g_rgb.engine.static_color.r;
    b->rgb_g          = g_rgb.engine.static_color.g;
    b->rgb_b          = g_rgb.engine.static_color.b;
    b->rgb_flags      = g_rgb.engine.effect_flags;
    b->rgb_speed      = g_rgb.engine.speed_pct;
    b->pad            = 0u;

    g_cfg_data.active_layer   = b->active_layer;
    g_cfg_data.rgb_mode       = b->rgb_mode;
    g_cfg_data.rgb_brightness = b->rgb_brightness;
    g_cfg_data.rgb_r          = b->rgb_r;
    g_cfg_data.rgb_g          = b->rgb_g;
    g_cfg_data.rgb_b          = b->rgb_b;
}

static void apply_active_layer_nosave(uint8_t layer)
{
    if (key_pipeline_set_layer(&g_keys, layer)) {
        g_vstate.active_layer = g_keys.active_layer;
        layer_leds_set_active_layer(g_keys.active_layer);
        rgb_sk6812_set_layer(&g_rgb, g_keys.active_layer);
    }
}

static void apply_active_layer(uint8_t layer)
{
    uint8_t prev = g_keys.active_layer;
    apply_active_layer_nosave(layer);
    if (g_keys.active_layer != prev) {
        sync_hw_to_bank(g_active_profile_bank);
        g_wux_cfg_dirty = true;
    }
}

static void load_bank_to_hw(uint8_t bank)
{
    const flash_cfg_bank_t *b;
    rgb_color_t sc;

    if (bank >= FLASH_CFG_PROFILE_BANKS) {
        return;
    }
    b = &g_cfg_data.banks[bank];
    if (b->valid != 0u && b->rgb_mode <= (uint8_t)RGB_MODE_STARLIGHT) {
        uint8_t speed = (b->rgb_speed <= 100u) ? b->rgb_speed : 100u;
        uint16_t decay_ms;

        if (b->active_layer < HALL_LAYERS) {
            apply_active_layer_nosave(b->active_layer);
        }
        sc.r = b->rgb_r;
        sc.g = b->rgb_g;
        sc.b = b->rgb_b;
        rgb_sk6812_set_mode(&g_rgb, (rgb_mode_t)b->rgb_mode);
        rgb_sk6812_set_brightness(&g_rgb, b->rgb_brightness);
        rgb_sk6812_set_static_color(&g_rgb, sc);
        rgb_sk6812_set_effect_flags(&g_rgb, b->rgb_flags);
        if (speed >= 1u) {
            rgb_sk6812_set_speed(&g_rgb, speed);
            decay_ms = (uint16_t)(((uint32_t)rgb_speed_to_period_ms(speed) * 45u) / 100u);
        } else {
            rgb_sk6812_set_speed(&g_rgb, 0u);
            rgb_sk6812_set_breath_period(&g_rgb, 3000u);
            decay_ms = 400u;
        }
        if (decay_ms < 120u) {
            decay_ms = 120u;
        }
        rgb_sk6812_set_reactive_colors(&g_rgb, (rgb_color_t){ 0u, 0u, 0u }, sc, decay_ms);
        rgb_sk6812_set_layer(&g_rgb, g_keys.active_layer);
        rgb_sk6812_set_power(&g_rgb, b->rgb_mode != (uint8_t)RGB_MODE_OFF);

        g_cfg_data.active_layer   = g_keys.active_layer;
        g_cfg_data.rgb_mode       = b->rgb_mode;
        g_cfg_data.rgb_brightness = b->rgb_brightness;
        g_cfg_data.rgb_r          = b->rgb_r;
        g_cfg_data.rgb_g          = b->rgb_g;
        g_cfg_data.rgb_b          = b->rgb_b;
    } else {
        apply_active_layer_nosave(0u);
        sc.r = 255u;
        sc.g = 255u;
        sc.b = 255u;
        rgb_sk6812_set_mode(&g_rgb, RGB_MODE_LAYER_COLOR);
        rgb_sk6812_set_brightness(&g_rgb, 128u);
        rgb_sk6812_set_static_color(&g_rgb, sc);
        rgb_sk6812_set_effect_flags(&g_rgb, 0u);
        rgb_sk6812_set_speed(&g_rgb, 0u);
        rgb_sk6812_set_breath_period(&g_rgb, 3000u);
        rgb_sk6812_set_reactive_colors(&g_rgb, (rgb_color_t){ 8u, 12u, 24u }, sc, 400u);
        rgb_sk6812_set_layer(&g_rgb, g_keys.active_layer);
        rgb_sk6812_set_power(&g_rgb, true);

        g_cfg_data.active_layer   = g_keys.active_layer;
        g_cfg_data.rgb_mode       = (uint8_t)RGB_MODE_LAYER_COLOR;
        g_cfg_data.rgb_brightness = 128u;
        g_cfg_data.rgb_r          = 255u;
        g_cfg_data.rgb_g          = 255u;
        g_cfg_data.rgb_b          = 255u;
    }
}

static void maybe_switch_profile_bank(transport_active_t carrier, uint8_t ble_slot)
{
    uint8_t next_bank = resolve_profile_bank(carrier, ble_slot);
    if (next_bank == g_active_profile_bank) {
        return;
    }
    rgb_sk6812_set_host_frame(&g_rgb, NULL);
    g_active_profile_bank = next_bank;
    load_bank_to_hw(next_bank);
}

static void compute_effective_hid(uint16_t suppress_mask,
                                  uint8_t out_kbd[PROTO_HID_KEYBOARD_SIZE],
                                  uint8_t out_con[PROTO_HID_CONSUMER_SIZE])
{
    if ((suppress_mask & g_keys.active_mask) == 0u) {
        memcpy(out_kbd, g_keys.hid_keyboard, PROTO_HID_KEYBOARD_SIZE);
        memcpy(out_con, g_cur_con, PROTO_HID_CONSUMER_SIZE);
        return;
    }

    if (suppress_mask == ((1u << HALL_KEYS) - 1u)) {
        memset(out_kbd, 0, PROTO_HID_KEYBOARD_SIZE);
        memset(out_con, 0, PROTO_HID_CONSUMER_SIZE);
        return;
    }

    {
        hall_report rep;
        unsigned i;

        memset(&rep, 0, sizeof(rep));
        for (i = 0u; i < HALL_KEYS; i++) {
            const hall_key *k = &g_keys.core.key[i];
            if (!k->configured || ((suppress_mask & (uint16_t)(1u << i)) != 0u)) {
                continue;
            }
            if (k->axis != 0u) {
                continue;
            }
            if (k->active) {
                hall_report_add_usage(&rep, k->usage, k->modifiers);
            }
            if (k->active2) {
                hall_report_add_usage(&rep, k->usage2, k->modifiers2);
            }
        }
        (void)hid_nkro_pack_keyboard(&rep, out_kbd);
        if (rep.consumer != 0u) {
            (void)hid_nkro_pack_consumer(&rep, out_con);
        } else if (g_con_pulse_usage != 0u) {
            out_con[0] = (uint8_t)(g_con_pulse_usage & 0xFFu);
            out_con[1] = (uint8_t)((g_con_pulse_usage >> 8) & 0xFFu);
        } else {
            memset(out_con, 0, PROTO_HID_CONSUMER_SIZE);
        }
    }
}

static void tm_flush_release(transport_active_t carrier, void *ctx)
{
    static const uint8_t z16[PROTO_HID_KEYBOARD_SIZE] = {0};
    static const uint8_t z2[PROTO_HID_CONSUMER_SIZE] = {0};
    static const uint8_t z8[PROTO_HID_GAMEPAD_SIZE] = {0};
    (void)ctx;

    if (carrier == TRANSPORT_ACTIVE_USB && usb_hs_hid_is_configured()) {
        (void)usb_hs_hid_send_keyboard(z16);
        (void)usb_hs_hid_send_consumer(z2);
        (void)usb_hs_hid_send_gamepad(z8);
        memset(g_prev_usb_kbd, 0, sizeof(g_prev_usb_kbd));
        memset(g_prev_usb_con, 0, sizeof(g_prev_usb_con));
        memset(g_prev_usb_gp, 0, sizeof(g_prev_usb_gp));
    }
#if BOARD_BLE_ENABLE
    else if (carrier == TRANSPORT_ACTIVE_BLE) {
        (void)ble_hid_send_release_all();
        memset(g_prev_ble_kbd, 0, sizeof(g_prev_ble_kbd));
        memset(g_prev_ble_con, 0, sizeof(g_prev_ble_con));
        memset(g_prev_ble_gp, 0, sizeof(g_prev_ble_gp));
    }
#endif
#if BOARD_RF_ENABLE
    else if (carrier == TRANSPORT_ACTIVE_RF24G) {
        static const int8_t z_axes[HALL_AXES] = {0};
        rf_kbd_update_state(0u, z_axes, NULL, RF_LINK_BATT_PCT_UNKNOWN, 0u, 0u);
        (void)rf_kbd_tx_slot_tick(sys_time_ms());
    }
#endif
}

#if BOARD_BLE_ENABLE
static bool tm_ble_start(void *ctx)
{
    bool ok;
    (void)ctx;
    ok = ble_hid_start();
    if (ok) {
        g_ble_force_sync = true;
    }
    return ok;
}

static void tm_ble_stop(void *ctx)
{
    (void)ctx;
    ble_hid_stop();
    g_ble_was_connected = false;
    g_ble_cccd_epoch    = 0u;
}

static bool tm_radio_stop(void *ctx)
{
    (void)ctx;
    return ble_hid_radio_stop();
}

static bool tm_radio_sw(transport_radio_mode_t mode, void *ctx)
{
    (void)ctx;
    return ble_hid_radio_switch_mode((uint8_t)mode);
}
#endif

#if BOARD_RF_ENABLE
static bool tm_rf24g_start(void *ctx)
{
    const rf_pair_bond_t *bond_ptr = g_rf_has_saved_bond ? &g_rf_saved_bond : NULL;
    bool init_stack = false;
    (void)ctx;

#if BOARD_BLE_ENABLE
    if (!ble_hid_stack_init()) {
        return false;
    }
    g_rf_stack_inited = true;
    (void)ble_hid_radio_switch_mode(TRANSPORT_RADIO_MODE_RF_FAST);
    init_stack = false;
#else
    init_stack = !g_rf_stack_inited;
#endif

    if (!rf_kbd_init(bond_ptr, init_stack)) {
        return false;
    }
    g_rf_stack_inited = true;
    g_rf_last_slot_us = sys_time_us();
    return true;
}

static void tm_rf24g_stop(void *ctx)
{
    (void)ctx;
    if (rf_kbd_get_bond(&g_rf_saved_bond)) {
        g_rf_has_saved_bond = true;
    }
    rf_kbd_deinit();
}

static uint8_t rf_on_ctrl_rx(uint8_t type, uint16_t tx_id, const uint8_t *data, uint8_t len, void *ctx)
{
    (void)ctx;
    return studio_ctrl_on_rf(type, tx_id, data, len, &g_studio_ctrl);
}
#endif

__INTERRUPT
__HIGH_CODE
void GPIOB_IRQHandler(void)
{
    if (GPIOB_ReadITFlagBit(PIN_PB_WAKEUP)) {
        sr165_wakeup_notify();
        power_mgr_on_gpiob_wakeup_irq();
        GPIOB_ClearITFlagBit(PIN_PB_WAKEUP);
    }
}

static pm_wake_reason_t pm_enter_deep_sleep_wrap(uint32_t rtc_wake_ms,
                                                 bool stay_asleep_on_rtc_wdog,
                                                 uint16_t rtc_poll_every_n,
                                                 uint32_t *elapsed_ms_out,
                                                 void *ctx)
{
    pm_wake_reason_t reason;
    transport_active_t pre_sleep_carrier = transport_mgr_get_active(&g_tm);

    /* Derin uyku oncesi RGB DMA/TMR1/PB10 ve TPS61023 5V boost guvenle kapatilir. */
    g_rgb_sleeping = true;
    rgb_sk6812_power_off(&g_rgb, g_pm_hw_ctx.last_vbat_mv);

#if BOARD_BLE_ENABLE
    if (pre_sleep_carrier == TRANSPORT_ACTIVE_BLE) {
        ble_hid_stop();
    }
#endif
#if BOARD_RF_ENABLE
    if (pre_sleep_carrier == TRANSPORT_ACTIVE_RF24G) {
        tm_rf24g_stop(NULL);
    }
#endif

    if (g_pm_hw_hal.enter_deep_sleep != NULL) {
        reason = g_pm_hw_hal.enter_deep_sleep(rtc_wake_ms,
                                              stay_asleep_on_rtc_wdog,
                                              rtc_poll_every_n,
                                              elapsed_ms_out,
                                              ctx);
    } else {
        reason = PM_WAKE_OTHER;
    }

    g_rgb_sleeping = false;

    if (reason != PM_WAKE_RTC_WATCHDOG) {
#if BOARD_BLE_ENABLE
        if (pre_sleep_carrier == TRANSPORT_ACTIVE_BLE) {
            if (!tm_ble_start(NULL)) {
                transport_mgr_notify_carrier_stopped(&g_tm);
            }
        }
#endif
#if BOARD_RF_ENABLE
        if (pre_sleep_carrier == TRANSPORT_ACTIVE_RF24G) {
            if (!tm_rf24g_start(NULL)) {
                transport_mgr_notify_carrier_stopped(&g_tm);
            }
        }
#endif
    } else {
        if (pre_sleep_carrier == TRANSPORT_ACTIVE_BLE ||
            pre_sleep_carrier == TRANSPORT_ACTIVE_RF24G) {
            transport_mgr_notify_carrier_stopped(&g_tm);
        }
    }

    (void)pre_sleep_carrier;
    return reason;
}

static void print_boot_banner(const sys_boot_info_t *boot, int16_t rough_calib)
{
    serial_log_puts("\r\n=== Macropad v2 CH585M Klavye (Dalga 3) ===\r\n");
    serial_log_puts("CHIP=0x");
    serial_log_put_hex8(boot->chip_id);
    serial_log_puts(" RST=");
    serial_log_put_u32(boot->reset_reason);
    serial_log_puts(" SYSCLK=");
    serial_log_put_u32(boot->sysclk_hz);
    serial_log_puts(" LSE=");
    serial_log_puts(boot->lse_ready ? "OK" : "FALLBACK_LSI");
    serial_log_puts(" DCDC=");
    serial_log_puts(boot->dcdc_enabled ? "ON" : "OFF");
    serial_log_puts(" IWDG=");
    serial_log_puts(boot->iwdg_enabled ? "ON" : "OFF");
    serial_log_puts(" ADC_CAL=");
    serial_log_put_i32(rough_calib);
    serial_log_puts("\r\n");
}

static bool vendor_emit_pkt_cb(const uint8_t pkt[USB_VENDOR_PKT_SIZE], void *ctx)
{
    (void)ctx;
    return usb_hs_hid_send_vendor(pkt);
}

static void vendor_on_rgb_frame(bool enabled, const uint8_t *rgb, void *ctx)
{
    (void)ctx;
    rgb_sk6812_set_host_frame(&g_rgb, enabled ? rgb : NULL);
}

static bool vendor_on_set_layer(uint8_t layer, void *ctx)
{
    key_pipeline_t *kp = (key_pipeline_t *)ctx;
    if (key_pipeline_set_layer(kp, layer)) {
        g_vstate.active_layer = kp->active_layer;
        layer_leds_set_active_layer(kp->active_layer);
        rgb_sk6812_set_layer(&g_rgb, kp->active_layer);
        sync_hw_to_bank(g_active_profile_bank);
        g_wux_cfg_dirty = true;
        return true;
    }
    return false;
}

static bool vendor_on_proto_ctrl(uint8_t type, uint16_t tx_id,
                                 const uint8_t *data, uint8_t len,
                                 uint8_t *out_status, void *ctx)
{
    (void)ctx;
    return studio_ctrl_on_usb(type, tx_id, data, len, out_status, &g_studio_ctrl);
}

static bool vendor_on_read_profile(uint16_t offset, uint8_t req_len,
                                   uint8_t *out_buf, uint8_t *out_len,
                                   uint16_t *out_total_len, void *ctx)
{
    const key_pipeline_t *kp = (const key_pipeline_t *)ctx;
    uint8_t blob[HALL_PROFILE_SIZE + 4u];
    uint32_t crc;
    uint16_t rem;
    uint8_t take;

    if (!kp || !out_buf || !out_len || !out_total_len) {
        return false;
    }
    if (offset >= (uint16_t)sizeof(blob) || req_len == 0u || req_len > 48u) {
        return false;
    }

    memcpy(blob, kp->profile, HALL_PROFILE_SIZE);
    crc = flash_cfg_crc32(kp->profile, HALL_PROFILE_SIZE);
    blob[HALL_PROFILE_SIZE + 0u] = (uint8_t)(crc & 0xFFu);
    blob[HALL_PROFILE_SIZE + 1u] = (uint8_t)((crc >> 8) & 0xFFu);
    blob[HALL_PROFILE_SIZE + 2u] = (uint8_t)((crc >> 16) & 0xFFu);
    blob[HALL_PROFILE_SIZE + 3u] = (uint8_t)((crc >> 24) & 0xFFu);

    rem  = (uint16_t)(sizeof(blob) - offset);
    take = (rem < (uint16_t)req_len) ? (uint8_t)rem : req_len;
    memcpy(out_buf, blob + offset, take);
    *out_len       = take;
    *out_total_len = (uint16_t)sizeof(blob);
    return true;
}

static void studio_on_layer_changed(uint8_t layer, void *ctx)
{
    (void)ctx;
    g_vstate.active_layer = layer;
    layer_leds_set_active_layer(layer);
    sync_hw_to_bank(g_active_profile_bank);
    g_wux_cfg_dirty = true;
}

static void studio_on_light_changed(uint8_t mode,
                                    uint8_t brightness,
                                    rgb_color_t color,
                                    uint8_t effect_flags,
                                    uint8_t speed,
                                    void *ctx)
{
    (void)ctx;
    if (g_active_profile_bank < FLASH_CFG_PROFILE_BANKS) {
        flash_cfg_bank_t *b = &g_cfg_data.banks[g_active_profile_bank];
        b->valid          = 1u;
        b->active_layer   = g_keys.active_layer;
        b->rgb_mode       = mode;
        b->rgb_brightness = brightness;
        b->rgb_r          = color.r;
        b->rgb_g          = color.g;
        b->rgb_b          = color.b;
        b->rgb_flags      = effect_flags;
        b->rgb_speed      = speed;
        b->pad            = 0u;
    }
}

static bool studio_on_recalibrate_rest(void *ctx)
{
    adc_scan_frame_t rf_frame;
    uint32_t sum[HALL_KEYS] = {0};
    uint16_t avg[HALL_KEYS];
    unsigned ok = 0u;
    unsigned i;
    (void)ctx;

    adc_scan_stop();
    for (i = 0u; i < 16u; i++) {
        if (adc_scan_trigger_and_wait(&rf_frame, 5000u)) {
            unsigned k;
            for (k = 0u; k < HALL_KEYS; k++) {
                sum[k] += rf_frame.key_raw[k];
            }
            ok++;
        }
        sys_watchdog_feed();
    }
    adc_scan_start(BOARD_ADC_SCAN_HZ);
    if (ok == 0u) {
        return false;
    }
    for (i = 0u; i < HALL_KEYS; i++) {
        avg[i] = (uint16_t)((sum[i] + (ok / 2u)) / ok);
    }
    if (!key_pipeline_calibrate_rest(&g_keys, avg, BOARD_DEFAULT_PRESS_DELTA)) {
        return false;
    }
    memcpy(g_cfg_data.hall_profile, g_keys.profile, HALL_PROFILE_SIZE);
    return true;
}

static bool studio_on_enter_iap(void *ctx)
{
    /* DataFlash 0x6000..0x6FFF (4 KB) icinde enter_iap_req (0x6100) sayfasini guvenle yazar. */
    static __attribute__((aligned(4))) uint8_t df_sec[4096];
    uint8_t req[16];
    uint32_t key = 0u;
    uint32_t crc;
    uint32_t p;
    bool io_ok = true;
    (void)ctx;

    req[0]  = 0x31u; req[1]  = 0x50u; req[2]  = 0x41u; req[3]  = 0x49u; /* 0x49415031 "IAP1" */
    req[4]  = 0x01u; req[5]  = 0x00u; req[6]  = 0x00u; req[7]  = 0x00u; /* IAP_BOARD_KEYBOARD */
    req[8]  = 0x00u; req[9]  = 0x00u; req[10] = 0x00u; req[11] = 0x00u; /* flags */
    crc = flash_cfg_crc32(req, 12u);
    req[12] = (uint8_t)(crc & 0xFFu);
    req[13] = (uint8_t)((crc >> 8) & 0xFFu);
    req[14] = (uint8_t)((crc >> 16) & 0xFFu);
    req[15] = (uint8_t)((crc >> 24) & 0xFFu);

    SYS_DisableAllIrq(&key);
    if (EEPROM_READ(0x6000u, df_sec, sizeof(df_sec)) != 0u) {
        io_ok = false;
    } else {
        memset(df_sec + 0x0100u, 0xFF, 256u);
        memcpy(df_sec + 0x0100u, req, sizeof(req));
        if (EEPROM_ERASE(0x6000u, (uint32_t)sizeof(df_sec)) != 0u) {
            io_ok = false;
        } else {
            for (p = 0u; p < (uint32_t)sizeof(df_sec); p += 256u) {
                uint32_t j;
                bool dirty = false;
                for (j = 0u; j < 256u; j++) {
                    if (df_sec[p + j] != 0xFFu) {
                        dirty = true;
                        break;
                    }
                }
                if (dirty && EEPROM_WRITE(0x6000u + p, df_sec + p, 256u) != 0u) {
                    io_ok = false;
                    break;
                }
            }
        }
    }
    SYS_RecoverIrq(key);

    if (io_ok) {
        g_iap_reboot_pending = true;
        g_iap_reboot_req_ms  = sys_time_ms();
    }
    return io_ok;
}

static void send_usb_vendor_telemetry(const adc_scan_frame_t *frame,
                                      uint32_t now_ms,
                                      bool vbus,
                                      bool chg,
                                      const char *ascii_line,
                                      size_t ascii_len)
{
    if (!usb_hs_hid_is_configured() || usb_hs_hid_is_suspended()) {
        return;
    }

    if ((g_vstate.stream_mask & USB_VSTREAM_TEXT) != 0u && ascii_line && ascii_len > 0u) {
        size_t need = (ascii_len + USB_VENDOR_TEXT_CHUNK_MAX - 1u) / USB_VENDOR_TEXT_CHUNK_MAX;
        if (usb_hs_hid_vendor_tx_free() >= (need + VENDOR_TX_CMD_RESERVE)) {
            (void)usb_vendor_emit_text_chunks(ascii_line, ascii_len, g_vendor_seq++,
                                              vendor_emit_pkt_cb, NULL);
        }
    }

    if ((g_vstate.stream_mask & USB_VSTREAM_BIN) != 0u &&
        usb_hs_hid_vendor_tx_free() >= (1u + VENDOR_TX_CMD_RESERVE)) {
        usb_vendor_telem_bin_t bin;
        uint8_t pkt[USB_VENDOR_PKT_SIZE];
        unsigned i;

        bin.seq          = g_vendor_seq++;
        bin.time_ms      = now_ms;
        bin.vana_mv      = frame->vana_mv;
        bin.vbat_mv      = frame->vbat_mv;
        bin.active_mask  = g_keys.active_mask;
        bin.active_layer = g_keys.active_layer;
        bin.flags        = (uint8_t)((chg ? USB_VFLAG_CHARGING : 0u) |
                                     (vbus ? USB_VFLAG_VBUS_PRESENT : 0u) |
                                     (usb_hs_hid_is_high_speed() ? USB_VFLAG_USB_HIGH_SPEED : 0u) |
                                     ((g_vstate.stream_mask & USB_VSTREAM_TEXT) ? USB_VFLAG_STREAM_TEXT : 0u) |
                                     ((g_vstate.stream_mask & USB_VSTREAM_BIN)  ? USB_VFLAG_STREAM_BIN  : 0u));
        for (i = 0u; i < HALL_KEYS; i++) {
            bin.adc[i] = frame->key_raw[i];
            bin.pos[i] = (uint8_t)(g_keys.core.key[i].position >> 8);
        }
        if (usb_vendor_encode_telem_bin(&bin, pkt)) {
            (void)usb_hs_hid_send_vendor(pkt);
        }
    }
}

static void process_usb_vendor_commands(void)
{
    uint8_t req[USB_VENDOR_PKT_SIZE];
    uint8_t rsp[USB_VENDOR_PKT_SIZE];
    usb_vendor_callbacks_t cb = {0};
    unsigned budget = 4u;

    cb.on_rgb_frame    = vendor_on_rgb_frame;
    cb.on_set_layer    = vendor_on_set_layer;
    cb.on_proto_ctrl   = vendor_on_proto_ctrl;
    cb.on_read_profile = vendor_on_read_profile;
    cb.ctx             = &g_keys;

    while (budget-- > 0u && usb_hs_hid_recv_vendor(req)) {
        g_vstate.high_speed   = usb_hs_hid_is_high_speed();
        g_vstate.active_layer = g_keys.active_layer;
        if (usb_vendor_handle_command(&g_vstate, &cb, req, rsp)) {
            (void)usb_hs_hid_send_vendor(rsp);
        }
    }
}

int main(void)
{
    sys_boot_info_t boot;
    adc_scan_frame_t frame = {0};
    int16_t rough_calib;
    uint32_t last_telem_ms = 0u;
    uint32_t last_vtelem_ms = 0u;
    uint32_t last_input_ms = 0u;
    uint32_t vbus_change_ms = 0u;
    uint32_t suspend_enter_ms = 0u;
    uint32_t last_rwkup_ms = 0u;
    uint32_t synced_usb_epoch = 0u;
    bool vbus_stable;
    bool vbus_prev_raw;
    bool usb_was_suspended = false;

    /* Adim 4: Saat, DC-DC, guvenli GPIO, SysTick, IWDG */
    sys_boot_init(&boot);
    layer_leds_init();
    layer_leds_set_mask(0x01u); /* Acilis basladi */

    /* Seri telemetri cikisi (varsayilan UART2 remap -> PB23 / J4.5) */
    serial_log_init(BOARD_UART_BAUD);

    /* Adim 5: Guc raylari (DIG_VCC=ACIK, CHG_EN guvenli, 5V=KAPALI, analog=acilir) */
    pwr_rails_init(&g_pwr, pwr_rails_ch585_hal());
    pwr_rails_set_analog(&g_pwr, true, PWR_ANALOG_SETTLE_US);

    /* Adim 8 & 10: 74HC165 dijital tarama, PB0 WAKEUP ve enkoder */
    sr165_gpio_init();
    sr165_wakeup_init();
    encoder_gpio_init();
    encoder_init(&g_enc, BOARD_ENC_STEPS_PER_DETENT, encoder_read_ab_hw());
    btn_debounce_init(&g_btn_enc, BOARD_BTN_DEBOUNCE_MS, BOARD_BTN_LONG_PRESS_MS);
    btn_debounce_init(&g_btn_layer, BOARD_BTN_DEBOUNCE_MS, BOARD_BTN_LONG_PRESS_MS);

    /* Adim 6: 14 kanalli ADC tarama (PGA -6 dB, DMA, TMR0) */
    rough_calib = adc_scan_init();
    print_boot_banner(&boot, rough_calib);

    /* Adim 15 & 16: Pil politikasi ve DataFlash A/B yapilandirmasi */
    bool cfg_loaded = false;
    batt_policy_init(&g_batt);
    flash_cfg_init(&g_flash_cfg, flash_cfg_ch585_hal());
    {
        cfg_loaded = flash_cfg_load(&g_flash_cfg, &g_cfg_data);
        if (!cfg_loaded) {
            flash_cfg_data_init_defaults(&g_cfg_data);
        }
#if BOARD_REV >= 22
        batt_hw_apply_ichg(g_batt.ichg_level);
#endif

        /* Adim 7: Tus isleme boru hatti (varsayilan katman 0: a..l) */
        (void)key_pipeline_init_default(&g_keys,
                                        BOARD_DEFAULT_REST_ADC,
                                        BOARD_DEFAULT_PRESS_DELTA,
                                        BOARD_DEFAULT_ACT_PCT,
                                        BOARD_DEFAULT_HYST_PCT,
                                        BOARD_ADC_EMA_SHIFT);
        if (cfg_loaded && g_cfg_data.active_layer < HALL_LAYERS &&
            g_cfg_data.hall_profile[4] != 0u) {
            (void)key_pipeline_load_profile(&g_keys, g_cfg_data.hall_profile,
                                            g_cfg_data.active_layer);
        }
        layer_leds_set_active_layer(g_keys.active_layer);

        /* Adim 11: 12x SK6812 RGB surucusu */
        rgb_sk6812_init(&g_rgb, &g_pwr, rgb_sk6812_ch585_hal(), boot.sysclk_hz);
        rgb_sk6812_set_max_charging_brightness(&g_rgb, BOARD_RGB_MAX_BRIGHTNESS_CHARGING);
        if (cfg_loaded && g_cfg_data.rgb_mode <= (uint8_t)RGB_MODE_STARLIGHT) {
            rgb_color_t sc = { g_cfg_data.rgb_r, g_cfg_data.rgb_g, g_cfg_data.rgb_b };
            rgb_sk6812_set_mode(&g_rgb, (rgb_mode_t)g_cfg_data.rgb_mode);
            rgb_sk6812_set_brightness(&g_rgb, g_cfg_data.rgb_brightness);
            rgb_sk6812_set_static_color(&g_rgb, sc);
            rgb_sk6812_set_layer(&g_rgb, g_keys.active_layer);
            rgb_sk6812_set_power(&g_rgb, g_cfg_data.rgb_mode != (uint8_t)RGB_MODE_OFF);
        } else {
            rgb_sk6812_set_mode(&g_rgb, RGB_MODE_LAYER_COLOR);
            rgb_sk6812_set_brightness(&g_rgb, 128u);
            rgb_sk6812_set_layer(&g_rgb, g_keys.active_layer);
            rgb_sk6812_set_power(&g_rgb, true);
            g_cfg_data.rgb_mode       = (uint8_t)RGB_MODE_LAYER_COLOR;
            g_cfg_data.rgb_brightness = 128u;
        }
    }

    /* Vendor HID protokol durumu */
    memset(&g_vstate, 0, sizeof(g_vstate));
    g_vstate.stream_mask  = BOARD_USB_VENDOR_STREAM_DEFAULT;
    g_vstate.period_ms    = BOARD_TELEMETRY_PERIOD_MS;
    g_vstate.active_layer = g_keys.active_layer;
    g_vstate.chip_id      = boot.chip_id;
    g_vstate.hw_rev       = BOARD_HW_REV_CODE;
    g_vstate.sysclk_hz    = boot.sysclk_hz;
    g_vstate.scan_hz      = (uint16_t)BOARD_ADC_SCAN_HZ;

    /* Ilk 16 anlik taramanin ortalamasiyla dinlenme tabanini olc ve seri porta bas */
    {
        uint32_t rest_sum[HALL_KEYS] = {0};
        uint16_t rest_avg[HALL_KEYS];
        unsigned ok_cnt = 0u;
        unsigned s_idx;

        for (s_idx = 0u; s_idx < 16u; s_idx++) {
            if (adc_scan_trigger_and_wait(&frame, 5000u)) {
                unsigned k;
                for (k = 0u; k < HALL_KEYS; k++) {
                    rest_sum[k] += frame.key_raw[k];
                }
                ok_cnt++;
            }
            sys_watchdog_feed();
        }

        if (ok_cnt > 0u) {
            unsigned k;
            for (k = 0u; k < HALL_KEYS; k++) {
                rest_avg[k] = (uint16_t)((rest_sum[k] + (ok_cnt / 2u)) / ok_cnt);
            }
            (void)key_pipeline_calibrate_rest(&g_keys, rest_avg, BOARD_DEFAULT_PRESS_DELTA);
            serial_log_puts("REST_CAL N=");
            serial_log_put_u32(ok_cnt);
            serial_log_puts(" VANA=");
            serial_log_put_u32(frame.vana_mv);
            serial_log_puts("mV VBAT=");
            serial_log_put_u32(frame.vbat_mv);
            serial_log_puts("mV\r\n");
        } else {
            serial_log_puts("UYARI: ilk ADC taramasi zaman asimina ugradi\r\n");
        }
    }

    /* Adim 14: USB HS (acilista VBUS varsa veya BOARD_USB_ALWAYS_ON=1 ise baslat) */
    vbus_stable   = pwr_rails_vbus_present(&g_pwr);
    vbus_prev_raw = vbus_stable;
    vbus_change_ms = sys_time_ms();
#if BOARD_USB_HS_ENABLE
    if (BOARD_USB_ALWAYS_ON || vbus_stable) {
        usb_hs_hid_init();
    }
#endif

    /* Periyodik donanim taramasini baslat */
    adc_scan_start(BOARD_ADC_SCAN_HZ);
    layer_leds_set_active_layer(g_keys.active_layer);

    /* Adim 13 & 12: Tasima yoneticisi (USB / 2.4G RF / BLE HID) */
#if BOARD_RF_ENABLE
    if (g_cfg_data.rf_paired != 0u) {
        memset(&g_rf_saved_bond, 0, sizeof(g_rf_saved_bond));
        g_rf_saved_bond.valid  = true;
        g_rf_saved_bond.dev_id = g_cfg_data.rf_dev_id;
        memcpy(g_rf_saved_bond.peer_addr, g_cfg_data.rf_peer_addr, sizeof(g_rf_saved_bond.peer_addr));
        (void)flash_cfg_get_rf_bond_ext(&g_cfg_data,
                                        g_rf_saved_bond.own_addr,
                                        &g_rf_saved_bond.channel_map,
                                        &g_rf_saved_bond.paired_epoch);
        g_rf_has_saved_bond = true;
    }
    rf_kbd_set_ctrl_rx_cb(rf_on_ctrl_rx, NULL);
#endif
#if BOARD_BLE_ENABLE
    ble_hid_init();
#endif
    {
        transport_mgr_config_t tcfg;
        transport_mgr_hal_t    th;

        memset(&th, 0, sizeof(th));
        transport_mgr_default_config(&tcfg);
        tcfg.initial_mode = (BOARD_USB_ALWAYS_ON || vbus_stable)
                            ? TRANSPORT_MODE_AUTO
                            : transport_mgr_from_flash_mode(g_cfg_data.transport_mode);
        th.flush_release  = tm_flush_release;
#if BOARD_BLE_ENABLE
        th.ble_start         = tm_ble_start;
        th.ble_stop          = tm_ble_stop;
        th.radio_stop        = tm_radio_stop;
        th.radio_switch_mode = tm_radio_sw;
#endif
#if BOARD_RF_ENABLE
        th.rf24g_start       = tm_rf24g_start;
        th.rf24g_stop        = tm_rf24g_stop;
#endif
        transport_mgr_init(&g_tm, &tcfg, &th, sys_time_ms());
    }

    /* Studio ayar ve profil aktarim yoneticisi (USB EP4 + 2.4 GHz RF ortak) */
    {
        studio_ctrl_hooks_t shooks = {0};
        shooks.on_layer_changed    = studio_on_layer_changed;
        shooks.on_light_changed    = studio_on_light_changed;
        shooks.on_recalibrate_rest = studio_on_recalibrate_rest;
        shooks.on_enter_iap        = studio_on_enter_iap;
        (void)studio_ctrl_init(&g_studio_ctrl,
                               &g_keys,
                               &g_rgb,
                               &g_flash_cfg,
                               &g_cfg_data,
                               &g_tm,
                               BOARD_DEFAULT_REST_ADC,
                               BOARD_DEFAULT_PRESS_DELTA,
                               BOARD_DEFAULT_ACT_PCT,
                               BOARD_DEFAULT_HYST_PCT,
                               BOARD_ADC_EMA_SHIFT,
                               &shooks);
#if BOARD_BLE_ENABLE
        ble_hid_set_studio_cb(studio_ctrl_on_rf, &g_studio_ctrl);
#endif
        {
            uint8_t ble_slot = (g_cfg_data.ble_slot < WUX_BLE_SLOT_COUNT) ? g_cfg_data.ble_slot : 0u;
            uint8_t idle_code = (g_cfg_data.lighting_idle_code <= 4u) ? g_cfg_data.lighting_idle_code : 0u;
            g_active_ble_slot = ble_slot;
            g_active_profile_bank = resolve_profile_bank(transport_mgr_get_active(&g_tm), ble_slot);
            if (cfg_loaded &&
                (g_cfg_data.banks[g_active_profile_bank].valid != 0u ||
                 g_active_profile_bank != 0u)) {
                load_bank_to_hw(g_active_profile_bank);
            }
            wireless_ux_init(&g_wux,
                             transport_mgr_get_mode(&g_tm),
                             ble_slot,
                             idle_code,
                             g_keys.active_layer,
                             sys_time_ms());
#if BOARD_BLE_ENABLE
            (void)ble_hid_select_slot(ble_slot);
#endif
        }
    }

    /* Adim 9: Uyku ve dusuk guc yoneticisi */
    {
        pm_config_t pm_cfg = power_mgr_default_config();
        pm_hal_t    pm_hal;

        pm_cfg.idle_timeout_ms       = BOARD_SLEEP_IDLE_MS;
        pm_cfg.deep_sleep_timeout_ms = BOARD_SLEEP_DEEP_MS;
        pm_cfg.active_scan_hz        = BOARD_ADC_SCAN_HZ;
        pm_cfg.idle_scan_hz          = (BOARD_ADC_SCAN_HZ > PM_DEFAULT_IDLE_SCAN_HZ)
                                       ? PM_DEFAULT_IDLE_SCAN_HZ
                                       : BOARD_ADC_SCAN_HZ;

        g_pm_hw_ctx.pwr            = &g_pwr;
        g_pm_hw_ctx.resume_scan_hz = BOARD_ADC_SCAN_HZ;
        g_pm_hw_ctx.last_vbat_mv   = frame.vbat_mv;
        power_mgr_ch585_get_hal(&g_pm_hw_hal, &g_pm_hw_ctx);
        pm_hal                  = g_pm_hw_hal;
        pm_hal.enter_deep_sleep = pm_enter_deep_sleep_wrap;
        power_mgr_init(&g_pm, &pm_cfg, &pm_hal, sys_time_ms());
    }

    {
        uint16_t last_vbat_mv = frame.vbat_mv;
#if BOARD_RF_ENABLE
        bool prev_rf_connected = false;
#endif

        while (1) {
            uint32_t now_ms = sys_time_ms();
            bool vbus_raw = pwr_rails_vbus_present(&g_pwr);
            bool chg      = pwr_rails_is_charging(&g_pwr);
            bool usb_cfg  = false;
            bool usb_susp = false;
            bool any_activity = false;
            bool got_adc_frame = false;
            bool tick_1ms = (now_ms != last_input_ms);
            bool pm_fast_evt = false;
            bool kbd_changed = false;

            if (tick_1ms) {
                sys_watchdog_feed();
            }

            if (g_iap_reboot_pending && (uint32_t)(now_ms - g_iap_reboot_req_ms) >= 15u) {
                PFIC_SystemReset();
            }

            if (sr165_wakeup_consume()) {
                any_activity = true;
                pm_fast_evt  = true;
            }

            /* Adim 8 & 10: 1 ms aralikla 74HC165, butonlar, kuadratur enkoder ve katman LED'leri */
            if (tick_1ms) {
                sr165_state_t sr_st;
                int16_t enc_delta;

                last_input_ms = now_ms;
                sr165_decode(sr165_read_raw16_hw(), &sr_st);
                btn_debounce_update(&g_btn_enc, sr_st.enc_btn, now_ms);
                btn_debounce_update(&g_btn_layer, sr_st.layer_btn, now_ms);

                encoder_update(&g_enc, encoder_read_ab_hw());
                enc_delta = encoder_consume_delta(&g_enc);
                if (enc_delta != 0) {
                    int32_t next_p = (int32_t)g_enc_pending + (int32_t)enc_delta;
                    if (next_p > 32) {
                        next_p = 32;
                    } else if (next_p < -32) {
                        next_p = -32;
                    }
                    g_enc_pending = (int16_t)next_p;
                    any_activity = true;
#if BOARD_RF_ENABLE
                    if (transport_mgr_get_active(&g_tm) == TRANSPORT_ACTIVE_RF24G) {
                        rf_kbd_add_encoder_delta(enc_delta);
                    }
#endif
                }

                if (g_btn_enc.just_pressed || g_btn_enc.just_released || g_btn_enc.stable ||
                    g_btn_layer.just_pressed || g_btn_layer.just_released || g_btn_layer.stable) {
                    any_activity = true;
                }

                {
                    wireless_ux_in_t wux_in;
                    wireless_ux_out_t wux_out;
                    transport_active_t act_car = transport_mgr_get_active(&g_tm);
                    bool wireless_conn = false;

#if BOARD_RF_ENABLE
                    if (act_car == TRANSPORT_ACTIVE_RF24G) {
                        wireless_conn = rf_kbd_is_connected();
                    }
#endif
#if BOARD_BLE_ENABLE
                    if (act_car == TRANSPORT_ACTIVE_BLE) {
                        wireless_conn = ble_hid_is_connected();
                    }
#endif
                    wux_in.now_ms             = now_ms;
                    wux_in.layer_btn_held     = g_btn_layer.stable;
                    wux_in.keys_mask          = g_keys.phys_mask;
                    wux_in.mode               = transport_mgr_get_mode(&g_tm);
                    wux_in.active_carrier     = act_car;
                    wux_in.wireless_connected = wireless_conn;
                    wux_in.active_layer       = g_keys.active_layer;
                    wux_in.enc_activity       = (enc_delta != 0) || g_btn_enc.just_pressed;
                    wux_in.usb_present        = (BOARD_USB_ALWAYS_ON != 0) || vbus_stable;
                    wux_in.wireless_pref_ble  = (transport_mgr_get_wireless_pref(&g_tm) == TRANSPORT_WIRELESS_BLE);

                    wireless_ux_step(&g_wux, &wux_in, &wux_out);
                    g_wux_suppress_mask = wux_out.suppress_key_mask;

                    if (wux_out.layer_advance) {
                        apply_active_layer((uint8_t)((g_keys.active_layer + 1u) % HALL_LAYERS));
                    }
                    if (wux_out.revert_layer) {
                        apply_active_layer(wux_out.reverted_layer);
                    }
                    if (wux_out.commit_transport) {
                        transport_mgr_set_mode(&g_tm, wux_out.target_mode);
                        g_cfg_data.transport_mode = transport_mgr_to_flash_mode(wux_out.target_mode);
                        g_wux_cfg_dirty = true;
                    }
                    if (wux_out.switch_to_usb_auto) {
                        transport_mgr_set_mode(&g_tm, TRANSPORT_MODE_AUTO);
                        g_cfg_data.transport_mode = FLASH_CFG_TRANSPORT_AUTO;
                        g_wux_cfg_dirty = true;
                    }
                    if (wux_out.select_ble_slot) {
#if BOARD_BLE_ENABLE
                        (void)ble_hid_select_slot(wux_out.ble_slot);
#endif
                        g_active_ble_slot   = wux_out.ble_slot;
                        g_cfg_data.ble_slot = wux_out.ble_slot;
                        g_wux_cfg_dirty     = true;
                        maybe_switch_profile_bank(transport_mgr_get_active(&g_tm), g_active_ble_slot);
                    }
                    if (wux_out.start_ble_pairing) {
#if BOARD_BLE_ENABLE
                        (void)ble_hid_start_pairing(now_ms);
#endif
                    }
                    if (wux_out.request_ble_reconnect) {
#if BOARD_BLE_ENABLE
                        ble_hid_reconnect_request();
#endif
                    }
                    if (g_wux_cfg_dirty && flash_cfg_save(&g_flash_cfg, &g_cfg_data)) {
                        g_wux_cfg_dirty = false;
                    }
                    rgb_sk6812_set_status_overlay(&g_rgb,
                                                  wux_out.overlay_active,
                                                  wux_out.overlay_leds);
                }

                /* Enkoder ve buton icin tek-atislik Consumer darbesi (Vol+/Vol-/Mute) */
                if (g_con_pulse_active) {
                    g_con_pulse_active = false;
                    g_con_pulse_usage  = 0u;
                } else if (g_btn_enc.just_pressed) {
                    g_con_pulse_usage  = 0x00E2u; /* Mute */
                    g_con_pulse_active = true;
                } else if (g_enc_pending > 0) {
                    g_con_pulse_usage  = 0x00E9u; /* Volume Increment */
                    g_enc_pending--;
                    g_con_pulse_active = true;
                } else if (g_enc_pending < 0) {
                    g_con_pulse_usage  = 0x00EAu; /* Volume Decrement */
                    g_enc_pending++;
                    g_con_pulse_active = true;
                }

                layer_leds_tick();
            }

            /* VBUS kararlik filtresi (yalnizca USB hot-plug icin; PB7 guvenligi anlik ham VBUS kullanir) */
            if (tick_1ms || vbus_raw != vbus_prev_raw) {
                if (vbus_raw != vbus_prev_raw) {
                    vbus_prev_raw  = vbus_raw;
                    vbus_change_ms = now_ms;
                    any_activity   = true;
                    pm_fast_evt    = true;
                } else if (vbus_stable != vbus_raw &&
                           (uint32_t)(now_ms - vbus_change_ms) >= BOARD_USB_VBUS_DEBOUNCE_MS) {
                    vbus_stable  = vbus_raw;
                    any_activity = true;
                    pm_fast_evt  = true;
                }

                /* USB tak-cikar (hot-plug): pilde USBHS PHY PLL akimi harcanmaz */
#if BOARD_USB_HS_ENABLE
                if (BOARD_USB_ALWAYS_ON || vbus_stable) {
                    if (!usb_hs_hid_is_started()) {
                        usb_hs_hid_init();
                        synced_usb_epoch = 0u;
                    }
                } else if (usb_hs_hid_is_started()) {
                    usb_hs_hid_deinit();
                    synced_usb_epoch = 0u;
                }
#endif
            }

#if BOARD_USB_HS_ENABLE
            usb_cfg  = usb_hs_hid_is_configured();
            usb_susp = usb_hs_hid_is_suspended();
            if (usb_susp && !usb_was_suspended) {
                suspend_enter_ms = now_ms;
            }
            usb_was_suspended = usb_susp;

            if (usb_cfg) {
                process_usb_vendor_commands();
            } else {
                rgb_sk6812_set_host_frame(&g_rgb, NULL);
                synced_usb_epoch = 0u;
            }
#endif

            /* Adim 13: Tasima secici ve kablosuz yoklama */
            {
                if (tick_1ms || any_activity) {
                    transport_inputs_t tin;
                    transport_step_result_t tr;

                    now_ms             = sys_time_ms();
                    tin.now_ms         = now_ms;
                    tin.vbus_present   = (BOARD_USB_ALWAYS_ON != 0) || vbus_raw;
                    tin.batt_critical  = g_batt.initialized && g_batt.critical_shutdown;
                    tin.battery_pct    = g_batt.initialized ? g_batt.percent : TRANSPORT_BATTERY_UNKNOWN;
                    tin.keys_held_mask = g_keys.active_mask;

                    tr = transport_mgr_step(&g_tm, &tin);
                    if (tr.switched) {
                        synced_usb_epoch = 0u;
                        any_activity     = true;
                        pm_fast_evt      = true;
#if BOARD_BLE_ENABLE
                        g_ble_force_sync = true;
#endif
                        maybe_switch_profile_bank(tr.active, g_active_ble_slot);
                    }
#if BOARD_BLE_ENABLE
                    if (tr.battery_changed && tr.active == TRANSPORT_ACTIVE_BLE) {
                        (void)ble_hid_update_battery(tin.battery_pct);
                    }
                    ble_hid_poll();
#endif
                }
#if BOARD_RF_ENABLE
                if (transport_mgr_get_active(&g_tm) == TRANSPORT_ACTIVE_RF24G) {
                    uint32_t rf_ms  = sys_time_ms();
                    uint32_t now_us = sys_time_us();
                    uint32_t slots  = (uint32_t)(now_us - g_rf_last_slot_us) / 125u;
                    bool bond_evt   = false;

                    if (tick_1ms || rf_kbd_has_pending_events()) {
                        rf_kbd_poll(rf_ms);
                    }
                    if (slots > 0u) {
                        g_rf_last_slot_us += slots * 125u;
                        rf_kbd_skip_slots(slots - 1u);
                        if (transport_mgr_reports_allowed(&g_tm)) {
                            (void)rf_kbd_tx_slot_tick(rf_ms);
                        }
                    }
                    bond_evt = rf_kbd_consume_bond_dirty();
                    if (bond_evt) {
                        g_rf_bond_save_pending = true;
                    }
                    if (g_rf_bond_save_pending && (tick_1ms || bond_evt)) {
                        rf_pair_bond_t bnd;
                        if (rf_kbd_get_bond(&bnd)) {
                            g_rf_saved_bond        = bnd;
                            g_rf_has_saved_bond    = true;
                            g_cfg_data.rf_paired   = 1u;
                            g_cfg_data.rf_dev_id   = bnd.dev_id;
                            memcpy(g_cfg_data.rf_peer_addr, bnd.peer_addr, sizeof(g_cfg_data.rf_peer_addr));
                            (void)flash_cfg_set_rf_bond_ext(&g_cfg_data, bnd.own_addr,
                                                            bnd.channel_map, bnd.paired_epoch);
                        } else {
                            g_rf_has_saved_bond  = false;
                            g_cfg_data.rf_paired = 0u;
                            g_cfg_data.rf_dev_id = 0u;
                            memset(g_cfg_data.rf_peer_addr, 0, sizeof(g_cfg_data.rf_peer_addr));
                            (void)flash_cfg_set_rf_bond_ext(&g_cfg_data, NULL, 0u, 0u);
                        }
                        if (flash_cfg_save(&g_flash_cfg, &g_cfg_data)) {
                            g_rf_bond_save_pending = false;
                        }
                    }
                }
#endif
            }

            if (adc_scan_fetch_latest(&frame)) {
                bool changed = key_pipeline_step(&g_keys, frame.key_raw, frame.timestamp_us);
                bool serial_allowed = !(BOARD_SERIAL_PAUSE_ON_USB && usb_cfg);
                bool need_serial;
                bool need_vendor;
                size_t line_len = 0u;

                got_adc_frame = true;
                kbd_changed   = changed;
                if (changed || g_keys.active_mask != 0u) {
                    any_activity = true;
                }

                last_vbat_mv = frame.vbat_mv;
                if (tick_1ms || !g_batt.initialized) {
                    int32_t cal_mv = (int32_t)frame.vbat_mv + (int32_t)g_cfg_data.vbat_cal_offset_mv;
                    uint16_t vbat_cal = (cal_mv < 0) ? 0u : (uint16_t)cal_mv;
                    batt_policy_step(&g_batt, vbat_cal, vbus_raw, chg);
                    pwr_rails_set_charge_enable(&g_pwr, g_batt.charge_allowed);
                    rgb_sk6812_set_battery_allowed(&g_rgb, g_batt.rgb_allowed);
                }

                /* Consumer raporunu key_pipeline + enkoder/buton darbesi ile birlestir */
                if (g_keys.hid_consumer[0] != 0u || g_keys.hid_consumer[1] != 0u) {
                    memcpy(g_cur_con, g_keys.hid_consumer, PROTO_HID_CONSUMER_SIZE);
                } else {
                    g_cur_con[0] = (uint8_t)(g_con_pulse_usage & 0xFFu);
                    g_cur_con[1] = (uint8_t)((g_con_pulse_usage >> 8) & 0xFFu);
                }

                /* USB HID rapor yolu (8 kHz hazir: degisimde veya yeni oturumda aninda gonder) */
                {
                    uint8_t eff_kbd[PROTO_HID_KEYBOARD_SIZE];
                    uint8_t eff_con[PROTO_HID_CONSUMER_SIZE];
                    compute_effective_hid(g_wux_suppress_mask, eff_kbd, eff_con);
#if BOARD_USB_HS_ENABLE
                if (usb_cfg &&
                    transport_mgr_get_active(&g_tm) == TRANSPORT_ACTIVE_USB &&
                    transport_mgr_reports_allowed(&g_tm)) {
                    if (usb_susp) {
                        /* USB 2.0 §7.1.7.7: askiya girdikten >= 5 ms sonra ve 100 ms arayla remote wakeup */
                        if ((changed || g_con_pulse_usage != 0u) &&
                            ((g_keys.active_mask & (uint16_t)~g_wux_suppress_mask) != 0u || g_con_pulse_usage != 0u) &&
                            (uint32_t)(now_ms - suspend_enter_ms) >= 5u &&
                            (uint32_t)(now_ms - last_rwkup_ms) >= 100u) {
                            if (usb_hs_hid_send_remote_wakeup()) {
                                last_rwkup_ms = now_ms;
                            }
                        }
                    } else {
                        uint32_t cur_epoch = usb_hs_hid_config_epoch();
                        bool force_sync = (cur_epoch != 0u && synced_usb_epoch != cur_epoch);
                        bool ok_k = true, ok_c = true, ok_g = true;

                        if (force_sync || memcmp(g_prev_usb_kbd, eff_kbd, PROTO_HID_KEYBOARD_SIZE) != 0) {
                            ok_k = usb_hs_hid_send_keyboard(eff_kbd);
                            if (ok_k) {
                                memcpy(g_prev_usb_kbd, eff_kbd, PROTO_HID_KEYBOARD_SIZE);
                            }
                        }
                        if (force_sync || memcmp(g_prev_usb_con, eff_con, PROTO_HID_CONSUMER_SIZE) != 0) {
                            ok_c = usb_hs_hid_send_consumer(eff_con);
                            if (ok_c) {
                                memcpy(g_prev_usb_con, eff_con, PROTO_HID_CONSUMER_SIZE);
                            }
                        }
                        if (force_sync || memcmp(g_prev_usb_gp, g_keys.hid_gamepad, PROTO_HID_GAMEPAD_SIZE) != 0) {
                            ok_g = usb_hs_hid_send_gamepad(g_keys.hid_gamepad);
                            if (ok_g) {
                                memcpy(g_prev_usb_gp, g_keys.hid_gamepad, PROTO_HID_GAMEPAD_SIZE);
                            }
                        }
                        if (force_sync && ok_k && ok_c && ok_g) {
                            synced_usb_epoch = cur_epoch;
                        }
                    }
                }
#endif

                /* 2.4 GHz RF durum guncellemesi */
#if BOARD_RF_ENABLE
                if (transport_mgr_get_active(&g_tm) == TRANSPORT_ACTIVE_RF24G &&
                    transport_mgr_reports_allowed(&g_tm)) {
                    uint8_t pos[HALL_KEYS];
                    int8_t  axes[HALL_AXES];
                    uint16_t rf_keys = (uint16_t)(g_keys.active_mask & (uint16_t)~g_wux_suppress_mask) & RF_LINK_KEY_MASK_PHYS;
                    uint8_t k_idx;
                    uint8_t a_idx;
                    uint8_t batt_flags;
                    uint8_t batt_pct;

                    if (g_btn_layer.stable) {
                        rf_keys |= RF_LINK_KEY_BIT_LAYER;
                    }
                    if (g_btn_enc.stable) {
                        rf_keys |= RF_LINK_KEY_BIT_ENC_BTN;
                    }
                    for (k_idx = 0u; k_idx < HALL_KEYS; k_idx++) {
                        pos[k_idx] = (uint8_t)(((uint32_t)g_keys.core.key[k_idx].position * 255u + 32767u) / 65535u);
                    }
                    for (a_idx = 0u; a_idx < HALL_AXES; a_idx++) {
                        axes[a_idx] = (int8_t)(g_keys.report.axes[a_idx] >> 1);
                    }
                    batt_flags = (uint8_t)((chg ? RF_LINK_BATT_FLAG_CHARGING : 0u) |
                                           (vbus_raw ? RF_LINK_BATT_FLAG_USB_PRESENT : 0u));
                    batt_pct = g_batt.initialized ? g_batt.percent : RF_LINK_BATT_PCT_UNKNOWN;
                    rf_kbd_update_state(rf_keys, axes, pos, batt_pct, batt_flags, frame.vbat_mv);
                }
#endif

                /* BLE HID rapor yolu */
#if BOARD_BLE_ENABLE
                if (transport_mgr_get_active(&g_tm) == TRANSPORT_ACTIVE_BLE &&
                    transport_mgr_reports_allowed(&g_tm)) {
                    bool ble_conn = ble_hid_is_connected();
                    uint32_t cccd_ep = ble_hid_cccd_epoch();

                    if (ble_conn && (!g_ble_was_connected || cccd_ep != g_ble_cccd_epoch)) {
                        g_ble_force_sync = true;
                        memset(g_prev_ble_kbd, 0, sizeof(g_prev_ble_kbd));
                        memset(g_prev_ble_con, 0, sizeof(g_prev_ble_con));
                        memset(g_prev_ble_gp, 0, sizeof(g_prev_ble_gp));
                        g_ble_cccd_epoch = cccd_ep;
                    }
                    g_ble_was_connected = ble_conn;

                    if (ble_conn) {
                        ble_hid_reports_t br;
                        uint8_t sent;

                        memcpy(br.kbd, eff_kbd, PROTO_HID_KEYBOARD_SIZE);
                        memcpy(br.consumer, eff_con, PROTO_HID_CONSUMER_SIZE);
                        memcpy(br.gamepad, g_keys.hid_gamepad, PROTO_HID_GAMEPAD_SIZE);
                        br.send_kbd      = g_ble_force_sync || (memcmp(g_prev_ble_kbd, br.kbd, sizeof(br.kbd)) != 0);
                        br.send_consumer = g_ble_force_sync || (memcmp(g_prev_ble_con, br.consumer, sizeof(br.consumer)) != 0);
                        br.send_gamepad  = g_ble_force_sync || (memcmp(g_prev_ble_gp, br.gamepad, sizeof(br.gamepad)) != 0);
                        if (br.send_kbd || br.send_consumer || br.send_gamepad) {
                            sent = ble_hid_send_reports_ex(&br);
                            if (br.send_kbd && (sent & BLE_HID_CH_KBD) != 0u) {
                                memcpy(g_prev_ble_kbd, br.kbd, sizeof(br.kbd));
                            }
                            if (br.send_consumer && (sent & BLE_HID_CH_CONSUMER) != 0u) {
                                memcpy(g_prev_ble_con, br.consumer, sizeof(br.consumer));
                            }
                            if (br.send_gamepad && (sent & BLE_HID_CH_GAMEPAD) != 0u) {
                                memcpy(g_prev_ble_gp, br.gamepad, sizeof(br.gamepad));
                            }
                            if ((!br.send_kbd || (sent & BLE_HID_CH_KBD) != 0u) &&
                                (!br.send_consumer || (sent & BLE_HID_CH_CONSUMER) != 0u) &&
                                (!br.send_gamepad || (sent & BLE_HID_CH_GAMEPAD) != 0u)) {
                                g_ble_force_sync = false;
                            }
                            if (sent != 0u) {
                                ble_hid_poll();
                            }
                        }
                    }
                } else {
                    g_ble_was_connected = false;
                }
#endif
                }

                /* USB kapaliyken (veya PAUSE_ON_USB=0 iken) seri telemetri;
                 * USB acik + PAUSE_ON_USB=0 iken yalnizca periyodik yaz (13 ms bloklama HID'i bogmasin). */
                need_serial = serial_allowed &&
                              ((!usb_cfg && changed) ||
                               ((uint32_t)(now_ms - last_telem_ms) >= BOARD_TELEMETRY_PERIOD_MS));
                need_vendor = usb_cfg && !usb_susp &&
                              (g_vstate.stream_mask != USB_VSTREAM_OFF) &&
                              (changed || ((uint32_t)(now_ms - last_vtelem_ms) >= g_vstate.period_ms));

                if (need_serial || (need_vendor && (g_vstate.stream_mask & USB_VSTREAM_TEXT) != 0u)) {
                    line_len = key_pipeline_format_telemetry(
                        &g_keys,
                        &frame,
                        now_ms,
                        vbus_raw,
                        chg,
                        g_line_buf,
                        sizeof(g_line_buf));
                }

                if (need_serial) {
                    serial_log_write(g_line_buf, line_len);
                    last_telem_ms = now_ms;
                }

#if BOARD_USB_HS_ENABLE
                if (need_vendor) {
                    send_usb_vendor_telemetry(&frame, now_ms, vbus_raw, chg, g_line_buf, line_len);
                    last_vtelem_ms = now_ms;
                }
#endif
            }

            /* Adim 11, 5 & 9: RGB guncellemesi, guc rayi guvenligi ve uyku durum makinesi */
            {
#if BOARD_RF_ENABLE
                {
                    bool rf_conn_now = rf_kbd_is_connected();
                    if (prev_rf_connected && !rf_conn_now &&
                        transport_mgr_get_active(&g_tm) == TRANSPORT_ACTIVE_RF24G) {
                        any_activity = true;
                        pm_fast_evt  = true;
                    }
                    prev_rf_connected = rf_conn_now;
                }
#endif
                if (tick_1ms || pm_fast_evt || kbd_changed ||
                    (g_pm.poll_pending && got_adc_frame) ||
                    (any_activity && power_mgr_get_mode(&g_pm) != PM_ACTIVE)) {
                    uint16_t vbat_eff = g_batt.initialized ? g_batt.filtered_mv : last_vbat_mv;
                    if (!g_rgb_sleeping) {
                        (void)rgb_sk6812_update(&g_rgb, now_ms, g_keys.active_mask, vbat_eff, chg);
                    }
                    pwr_rails_poll_safety(&g_pwr, vbat_eff, BATT_RGB_OFF_MV);

                    g_pm_hw_ctx.last_vbat_mv = vbat_eff;
                    if (any_activity) {
                        power_mgr_note_activity(&g_pm, now_ms);
                    }
                    power_mgr_set_inhibit(&g_pm, PM_INHIBIT_USB_ACTIVE,
                                          (BOARD_USB_ALWAYS_ON != 0) || vbus_raw || vbus_stable || usb_hs_hid_is_started());
                    /* 8 kHz cikis / 16 kHz ham tarama aktifken de bosta kalinca PM_IDLE_SCAN (250 Hz)
                     * ve derin uykuya gecilebilmesi icin HIGH_RATE_SCAN kalici bastirilmaz. */
                    power_mgr_set_inhibit(&g_pm, PM_INHIBIT_HIGH_RATE_SCAN, false);
                    power_mgr_set_inhibit(&g_pm, PM_INHIBIT_KEY_PRESSED,
                                          (g_keys.active_mask != 0u || g_btn_enc.stable || g_btn_layer.stable));
                    power_mgr_set_inhibit(&g_pm, PM_INHIBIT_RGB_ON,
                                          rgb_sk6812_is_busy(&g_rgb) ||
                                          (g_rgb.status_overlay_active && g_rgb.status_overlay_lit));
#if BOARD_BLE_ENABLE
                    power_mgr_set_inhibit(&g_pm, PM_INHIBIT_BLE_BUSY,
                                          ble_hid_is_active());
#endif
#if BOARD_RF_ENABLE
                    power_mgr_set_inhibit(&g_pm, PM_INHIBIT_RF_PAIRING,
                                          (rf_kbd_get_pair_state() == PAIR_ADVERTISING) ||
                                          rf_kbd_is_connected());
#endif

                    if (!g_pm.poll_pending || got_adc_frame) {
                        (void)power_mgr_step(&g_pm, now_ms);
                    }
                }
                {
                    pm_mode_t cur_pm = power_mgr_get_mode(&g_pm);
                    g_pm_mode = (uint8_t)cur_pm;
                    if (cur_pm == PM_ACTIVE && !g_iap_reboot_pending) {
                        uint32_t irq_key = __risc_v_disable_irq();
                        if (!adc_scan_has_frame()
#if BOARD_RF_ENABLE
                            && !rf_kbd_has_pending_events()
#endif
                        ) {
                            PFIC->SCTLR &= ~(1u << 2);
                            __WFI();
                        }
                        (void)__risc_v_enable_irq(irq_key);
                    }
                }
            }
        }
    }
}
