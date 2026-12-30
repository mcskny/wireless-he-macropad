#include "dongle_config.h"
#include "dongle_pins.h"
#include "dongle_boot.h"
#include "usb_hs_hid.h"
#include "usb_vendor_proto.h"
#include "CH58x_common.h"
#include <string.h>

#if DONGLE_RF_ENABLE
#include "rf_dongle.h"
#include "flash_cfg.h"
#include "packet.h"
#endif

#if DONGLE_STUDIO_BRIDGE_ENABLE
#include "studio_bridge.h"
#include "packet.h"
#endif

/*
 * Macropad v2 USB Dongle Firmware — Adim 17 & 18
 *
 *  - Adim 17: DC-DC (L10), 32 MHz HSE-PLL (62.4 MHz), dahili 32 kHz LSI (LSE yok),
 *             guvenli GPIO, SysTick 1 ms, IWDG (~2 s), D20 (PB8) durum LED'i.
 *  - Adim 18: USB 2.0 HS 4 arayuzlu bilesik HID (PID = 0xFE11, "Macropad v2 Dongle"):
 *             EP1 NKRO Klavye (16 B), EP2 Consumer (2 B), EP3 Gamepad (8 B),
 *             EP4 Vendor/Raw HID (64 B IN+OUT: PING, GET_INFO hw_rev=0xD2,
 *             SET_LAYER, PROTO_CTRL).
 */

static usb_vendor_state_t g_vstate;

__INTERRUPT
__HIGH_CODE
void TMR0_IRQHandler(void)
{
    if (TMR0_GetITFlag(TMR0_3_IT_CYC_END)) {
        TMR0_ClearITFlag(TMR0_3_IT_CYC_END);
    }
}

#if DONGLE_RF_ENABLE
static flash_cfg_t      g_dongle_flash_cfg;
static flash_cfg_data_t g_dongle_cfg_data;
static rf_pair_bond_t   g_dongle_saved_bond;
static bool             g_dongle_has_saved_bond = false;
static bool             g_dongle_bond_save_pending = false;
#if DONGLE_STUDIO_BRIDGE_ENABLE
static uint32_t         g_dongle_last_telem_seq = 0u;
#endif
#endif

#if DONGLE_STUDIO_BRIDGE_ENABLE
static studio_bridge_t  g_bridge;
#if DONGLE_RF_ENABLE
typedef struct {
    bool     active;
    uint16_t bridge_tx_id;
    uint16_t rf_tx_id;
    uint32_t created_ms;
} dongle_txid_map_t;

static dongle_txid_map_t g_txid_map[STUDIO_BRIDGE_MAX_PENDING_CTRL];
static bool              g_prev_rf_link_up = false;
#endif

static bool bridge_usb_send(const uint8_t pkt[USB_VENDOR_PKT_SIZE], void *ctx)
{
    (void)ctx;
    return usb_hs_hid_send_vendor(pkt);
}

static unsigned bridge_usb_tx_free(void *ctx)
{
    (void)ctx;
    return usb_hs_hid_vendor_tx_free();
}

static bool bridge_rf_send_ctrl(const uint8_t *frame, size_t frame_len, void *ctx)
{
    (void)ctx;
#if DONGLE_RF_ENABLE
    uint8_t type = 0u;
    uint16_t bridge_tx_id = 0u;
    uint8_t payload[PROTO_CONTROL_MAX_DATA];
    uint8_t payload_len = 0u;
    uint16_t rf_tx_id = 0u;
    unsigned i;

    if (!proto_control_decode(frame, frame_len, &type, &bridge_tx_id,
                              payload, sizeof(payload), &payload_len)) {
        return false;
    }

    for (i = 0u; i < STUDIO_BRIDGE_MAX_PENDING_CTRL; i++) {
        if (!g_txid_map[i].active) {
            if (!rf_dongle_send_ctrl(type, payload, payload_len, &rf_tx_id)) {
                return false;
            }
            g_txid_map[i].active       = true;
            g_txid_map[i].bridge_tx_id = bridge_tx_id;
            g_txid_map[i].rf_tx_id     = rf_tx_id;
            g_txid_map[i].created_ms   = dongle_time_ms();
            return true;
        }
    }
    return false;
#else
    (void)frame;
    (void)frame_len;
    return false;
#endif
}

static bool bridge_rf_pair_start(uint32_t timeout_ms, void *ctx)
{
    (void)ctx;
#if DONGLE_RF_ENABLE
    return rf_dongle_start_pairing(dongle_time_ms(), timeout_ms);
#else
    (void)timeout_ms;
    return false;
#endif
}

static bool bridge_rf_pair_cancel(void *ctx)
{
    (void)ctx;
#if DONGLE_RF_ENABLE
    rf_dongle_stop_pairing();
    return true;
#else
    return false;
#endif
}

static bool bridge_rf_pair_clear(void *ctx)
{
    (void)ctx;
#if DONGLE_RF_ENABLE
    rf_dongle_clear_bond();
    return true;
#else
    return false;
#endif
}

#if DONGLE_RF_ENABLE
static void on_rf_ctrl_done(uint16_t rf_tx_id, uint8_t status, void *ctx)
{
    unsigned i;
    (void)ctx;

    for (i = 0u; i < STUDIO_BRIDGE_MAX_PENDING_CTRL; i++) {
        if (g_txid_map[i].active && g_txid_map[i].rf_tx_id == rf_tx_id) {
            uint16_t bridge_tx_id = g_txid_map[i].bridge_tx_id;
            uint8_t prev_layer = g_vstate.active_layer;
            g_txid_map[i].active = false;
            (void)studio_bridge_on_rf_ctrl_result(&g_bridge, bridge_tx_id, &status, 1u);
            if (g_vstate.active_layer != prev_layer) {
                (void)rf_dongle_set_local_layer(g_vstate.active_layer);
            }
            return;
        }
    }
}
#endif
#endif /* DONGLE_STUDIO_BRIDGE_ENABLE */

static bool dongle_vendor_on_set_layer(uint8_t layer, void *ctx)
{
    (void)ctx;

    if (layer >= HALL_LAYERS) {
        return false;
    }

#if DONGLE_RF_ENABLE && !DONGLE_STUDIO_BRIDGE_ENABLE
    if (!rf_dongle_send_set_layer(layer)) {
        return false;
    }
#endif

    g_vstate.active_layer = layer;
    return true;
}

static bool dongle_vendor_on_proto_ctrl(uint8_t type, uint16_t tx_id,
                                        const uint8_t *data, uint8_t len,
                                        uint8_t *out_status, void *ctx)
{
    (void)tx_id;
    (void)ctx;

#if DONGLE_RF_ENABLE && !DONGLE_STUDIO_BRIDGE_ENABLE
    if (type == 2u && len == 1u && data != NULL && data[0] < HALL_LAYERS) {
        if (rf_dongle_send_set_layer(data[0])) {
            g_vstate.active_layer = data[0];
            *out_status = USB_VERR_OK;
            return true;
        }
        *out_status = USB_VERR_BAD_ARG;
        return false;
    }
#endif

    /* Yerel katman kontrolu (SPEC.md kontrol turu 2) — RF baglantisi yokken de test edilebilir */
    if (type == 2u && len == 1u && data != NULL) {
        if (data[0] < HALL_LAYERS) {
            g_vstate.active_layer = data[0];
            *out_status = USB_VERR_OK;
            return true;
        }
        *out_status = USB_VERR_BAD_ARG;
        return false;
    }

    *out_status = USB_VERR_UNSUPPORTED;
    return false;
}

static void process_usb_vendor_commands(void)
{
    uint8_t req[USB_VENDOR_PKT_SIZE];
    uint8_t rsp[USB_VENDOR_PKT_SIZE];
    usb_vendor_callbacks_t cb = {0};
    unsigned budget = 4u;

    cb.on_set_layer  = dongle_vendor_on_set_layer;
    cb.on_proto_ctrl = dongle_vendor_on_proto_ctrl;
    cb.ctx           = NULL;

    while (budget-- > 0u && usb_hs_hid_recv_vendor(req)) {
        g_vstate.high_speed = usb_hs_hid_is_high_speed();
#if DONGLE_STUDIO_BRIDGE_ENABLE
        if (studio_bridge_handle_usb_out(&g_bridge, req, dongle_time_ms())) {
            continue;
        }
#endif
        if (usb_vendor_handle_command(&g_vstate, &cb, req, rsp)) {
            (void)usb_hs_hid_send_vendor(rsp);
        }
    }
}

static dongle_conn_state_t query_conn_state(bool usb_configured)
{
#if DONGLE_STUDIO_BRIDGE_ENABLE
    return studio_bridge_get_conn_state(&g_bridge, usb_configured);
#elif DONGLE_RF_ENABLE
    if (!usb_configured) {
        return DONGLE_STATE_UNCONFIGURED;
    }
    return rf_dongle_get_conn_state();
#else
    if (!usb_configured) {
        return DONGLE_STATE_UNCONFIGURED;
    }
    return DONGLE_STATE_DISCONNECTED;
#endif
}

int main(void)
{
    dongle_boot_info_t boot;
#if DONGLE_RF_ENABLE
    bool k_pending = false;
    bool c_pending = false;
    bool g_pending = false;
    uint32_t synced_usb_epoch = 0u;
    uint32_t suspend_enter_ms = 0u;
    uint32_t last_rwkup_ms = 0u;
    bool usb_was_suspended = false;
#endif

    /* Adim 17: DC-DC, 62.4 MHz HSE-PLL, 32 kHz LSI, guvenli GPIO, SysTick, IWDG */
    dongle_boot_init(&boot);

    /* Vendor HID durumu (GET_INFO hw_rev = 0xD2) */
    memset(&g_vstate, 0, sizeof(g_vstate));
    g_vstate.stream_mask  = DONGLE_USB_VENDOR_STREAM_DEFAULT;
    g_vstate.period_ms    = DONGLE_TELEMETRY_PERIOD_MS;
    g_vstate.active_layer = 0u;
    g_vstate.chip_id      = boot.chip_id;
    g_vstate.hw_rev       = DONGLE_HW_REV_CODE;
    g_vstate.sysclk_hz    = boot.sysclk_hz;
    g_vstate.scan_hz      = DONGLE_SCAN_HZ;

    /* Adim 18: Dongle USB'den beslenir -> USB HS acilista dogrudan baslatilir */
#if DONGLE_USB_HS_ENABLE && DONGLE_USB_ALWAYS_ON
    usb_hs_hid_init();
#endif

#if DONGLE_RF_ENABLE
    flash_cfg_init(&g_dongle_flash_cfg, flash_cfg_ch585_hal());
    if (flash_cfg_load(&g_dongle_flash_cfg, &g_dongle_cfg_data) &&
        g_dongle_cfg_data.rf_paired != 0u) {
        memset(&g_dongle_saved_bond, 0, sizeof(g_dongle_saved_bond));
        g_dongle_saved_bond.valid  = true;
        g_dongle_saved_bond.dev_id = g_dongle_cfg_data.rf_dev_id;
        memcpy(g_dongle_saved_bond.peer_addr, g_dongle_cfg_data.rf_peer_addr,
               sizeof(g_dongle_saved_bond.peer_addr));
        (void)flash_cfg_get_rf_bond_ext(&g_dongle_cfg_data,
                                        g_dongle_saved_bond.own_addr,
                                        &g_dongle_saved_bond.channel_map,
                                        &g_dongle_saved_bond.paired_epoch);
        g_dongle_has_saved_bond = true;
    } else {
        flash_cfg_data_init_defaults(&g_dongle_cfg_data);
        g_dongle_has_saved_bond = false;
    }
    (void)rf_dongle_init(g_dongle_has_saved_bond ? &g_dongle_saved_bond : NULL, true);
#endif
#if DONGLE_STUDIO_BRIDGE_ENABLE
    {
        studio_bridge_ops_t ops;
        memset(&ops, 0, sizeof(ops));
        ops.send_usb_vendor    = bridge_usb_send;
        ops.usb_vendor_tx_free = bridge_usb_tx_free;
        ops.send_rf_ctrl       = bridge_rf_send_ctrl;
        ops.rf_pair_start      = bridge_rf_pair_start;
        ops.rf_pair_cancel     = bridge_rf_pair_cancel;
        ops.rf_pair_clear_bond = bridge_rf_pair_clear;
        (void)studio_bridge_init(&g_bridge, &g_vstate, &ops);
        studio_bridge_set_rx_timeout(&g_bridge, 500u);
#if DONGLE_RF_ENABLE
        memset(g_txid_map, 0, sizeof(g_txid_map));
        g_prev_rf_link_up = false;
        rf_dongle_set_ctrl_done_cb(on_rf_ctrl_done, NULL);
#endif
    }
#endif

    /* 1 ms bosta kalma uyandirmasi (USB/RF kesmeleri gelmediginde __WFI ile CPU yukunu dusur) */
    TMR0_TimerInit(GetSysClock() / 1000u);
    TMR0_ClearITFlag(TMR0_3_IT_CYC_END);
    TMR0_ITCfg(ENABLE, TMR0_3_IT_CYC_END);
    PFIC_ClearPendingIRQ(TMR0_IRQn);
    PFIC_EnableIRQ(TMR0_IRQn);

    while (1) {
        uint32_t now_ms = dongle_time_ms();
        bool usb_cfg    = usb_hs_hid_is_configured();
        bool usb_susp   = usb_hs_hid_is_suspended();
        dongle_conn_state_t conn_state;

        dongle_watchdog_feed();

        if (usb_cfg && !usb_susp) {
            process_usb_vendor_commands();
        }

#if DONGLE_RF_ENABLE
        {
            rf_dongle_hid_out_t hid = {0};
            uint32_t cur_epoch = usb_cfg ? usb_hs_hid_config_epoch() : 0u;
            bool force_sync = false;

            if (!usb_cfg) {
                synced_usb_epoch = 0u;
            } else {
                if (usb_susp && !usb_was_suspended) {
                    suspend_enter_ms = now_ms;
                } else if (!usb_susp && usb_was_suspended) {
                    force_sync = true;
                }
                if (cur_epoch != 0u && synced_usb_epoch != cur_epoch) {
                    force_sync = true;
                    synced_usb_epoch = cur_epoch;
                }
            }
            usb_was_suspended = usb_susp;

            rf_dongle_poll(now_ms, &hid);
            k_pending |= hid.kbd_changed || force_sync;
            c_pending |= hid.con_changed || force_sync;
            g_pending |= hid.gp_changed || force_sync;

            if (usb_cfg && usb_susp) {
                const rf_link_rx_t *rx = rf_dongle_get_rx();
                if ((hid.kbd_changed || hid.con_changed) &&
                    rx->keys != 0u &&
                    (uint32_t)(now_ms - suspend_enter_ms) >= 5u &&
                    (uint32_t)(now_ms - last_rwkup_ms) >= 100u) {
                    if (usb_hs_hid_send_remote_wakeup()) {
                        last_rwkup_ms = now_ms;
                    }
                }
            } else if (usb_cfg && !usb_susp) {
                if (k_pending && usb_hs_hid_send_keyboard(hid.kbd)) {
                    k_pending = false;
                }
                if (c_pending && usb_hs_hid_send_consumer(hid.con)) {
                    c_pending = false;
                }
                if (g_pending && usb_hs_hid_send_gamepad(hid.gp)) {
                    g_pending = false;
                }
            }

            if (rf_dongle_consume_bond_dirty()) {
                g_dongle_bond_save_pending = true;
            }
            if (g_dongle_bond_save_pending) {
                rf_pair_bond_t bnd;
                if (rf_dongle_get_bond(&bnd)) {
                    g_dongle_cfg_data.rf_paired = 1u;
                    g_dongle_cfg_data.rf_dev_id = bnd.dev_id;
                    memcpy(g_dongle_cfg_data.rf_peer_addr, bnd.peer_addr,
                           sizeof(g_dongle_cfg_data.rf_peer_addr));
                    (void)flash_cfg_set_rf_bond_ext(&g_dongle_cfg_data, bnd.own_addr,
                                                    bnd.channel_map, bnd.paired_epoch);
                } else {
                    g_dongle_cfg_data.rf_paired = 0u;
                    g_dongle_cfg_data.rf_dev_id = 0u;
                    memset(g_dongle_cfg_data.rf_peer_addr, 0,
                           sizeof(g_dongle_cfg_data.rf_peer_addr));
                    (void)flash_cfg_set_rf_bond_ext(&g_dongle_cfg_data, NULL, 0u, 0u);
                }
                if (flash_cfg_save(&g_dongle_flash_cfg, &g_dongle_cfg_data)) {
                    g_dongle_bond_save_pending = false;
                }
            }

#if DONGLE_STUDIO_BRIDGE_ENABLE
            {
                const rf_link_rx_t *rx = rf_dongle_get_rx();
                dongle_conn_state_t rf_st = rf_dongle_get_conn_state();
                rf_pair_bond_t bnd;
                bool has_bond = rf_dongle_get_bond(&bnd);
                studio_bridge_rf_status_t st;

                memset(&st, 0, sizeof(st));
                st.link_up          = rx->link_alive;
                st.bound            = has_bond;
                st.kbd_battery_pct  = rx->status_valid ? rx->batt_pct : 255u;
                st.kbd_active_layer = g_vstate.active_layer;
                st.kbd_vbat_mv      = rx->status_valid ? rx->vbat_mv : 0u;
                st.kbd_charging     = rx->status_valid && ((rx->batt_flags & RF_LINK_BATT_FLAG_CHARGING) != 0u);
                st.kbd_usb_present  = rx->status_valid && ((rx->batt_flags & RF_LINK_BATT_FLAG_USB_PRESENT) != 0u);
                st.rx_loss_count    = (rx->rx_lost > 0xFFFFu) ? 0xFFFFu : (uint16_t)rx->rx_lost;
                st.rx_packets       = rx->rx_accepted;
                if (has_bond) {
                    memcpy(st.peer_addr, bnd.peer_addr, sizeof(st.peer_addr));
                }
                if (rf_st == DONGLE_STATE_PAIRING) {
                    st.pair_state = STUDIO_PAIR_PAIRING;
                } else if (rf_st == DONGLE_STATE_CONNECTED) {
                    st.pair_state = STUDIO_PAIR_BOUND;
                } else if (has_bond) {
                    st.pair_state = STUDIO_PAIR_LOST;
                } else {
                    st.pair_state = STUDIO_PAIR_IDLE;
                }
                studio_bridge_set_rf_status(&g_bridge, &st);

                if (hid.link_lost_zero || (g_prev_rf_link_up && !st.link_up)) {
                    memset(g_txid_map, 0, sizeof(g_txid_map));
                    studio_bridge_on_rf_disconnect(&g_bridge);
                } else {
                    unsigned m_idx;
                    for (m_idx = 0u; m_idx < STUDIO_BRIDGE_MAX_PENDING_CTRL; m_idx++) {
                        if (g_txid_map[m_idx].active &&
                            (uint32_t)(now_ms - g_txid_map[m_idx].created_ms) >= STUDIO_BRIDGE_DEFAULT_CTRL_TO_MS) {
                            g_txid_map[m_idx].active = false;
                        }
                    }
                    if (rx->telemetry_valid && rx->telemetry_seq != g_dongle_last_telem_seq) {
                        studio_bridge_rf_telem_t snap;
                        memset(&snap, 0, sizeof(snap));
                        snap.valid       = true;
                        snap.active_mask = rx->keys;
                        snap.vbat_mv     = rx->vbat_mv;
                        snap.battery_pct = rx->batt_pct;
                        snap.charging    = (rx->batt_flags & RF_LINK_BATT_FLAG_CHARGING) != 0u;
                        snap.usb_present = (rx->batt_flags & RF_LINK_BATT_FLAG_USB_PRESENT) != 0u;
                        memcpy(snap.pos, rx->telemetry, HALL_KEYS);
                        g_dongle_last_telem_seq = rx->telemetry_seq;
                        (void)studio_bridge_on_rf_telemetry(&g_bridge, &snap, now_ms);
                    }
                }
                g_prev_rf_link_up = st.link_up;
            }
#endif
        }
#endif

#if DONGLE_STUDIO_BRIDGE_ENABLE
        if (usb_cfg && !usb_susp) {
            studio_bridge_poll(&g_bridge, now_ms);
        }
#endif

        conn_state = query_conn_state(usb_cfg);

        /* D20 durum LED'i (PB8): USB askida sonuk, diger durumlarda desen motoru */
        if (usb_susp) {
            dongle_led_set(false);
        } else {
            dongle_led_set(dongle_led_pattern_step(conn_state, now_ms));
        }

#if DONGLE_RF_ENABLE
        if (!k_pending && !c_pending && !g_pending && !rf_dongle_has_pending_events()) {
            PFIC->SCTLR &= ~(1u << 2);
            __WFI();
        }
#else
        PFIC->SCTLR &= ~(1u << 2);
        __WFI();
#endif
    }
}
