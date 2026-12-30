#ifndef KLAVYE_WIRELESS_UX_H
#define KLAVYE_WIRELESS_UX_H

#include <stdbool.h>
#include <stdint.h>
#include "rgb_sk6812.h"
#include "transport_mgr.h"

/*
 * v1 kablosuz kullanim deneyimi (examples/c6_s3_sensor_bridge portu):
 *   1. LAYER + K0 (sol ust, MX3): 2.4 GHz <-> BLE tasima gecisi + 800 ms yesil/mavi sutun dalgasi
 *   2. LAYER + K9/K10/K11 (alt satir): BLE Easy Switch 3 cihaz yuvasi + 900 ms sutun nefesi
 *   3. LAYER >= 3 sn (BLE kipinde): eslestirme penceresi + 1200 ms tum LED mavi-camgobegi nefes
 *   4. Bagli degil uyarisi: bosta sonuk, yeni tus basiminda 600 ms cift nabiz (2.4G kirmizi / BLE kehribar)
 *   5. Aydinlatma bosta sonme zamanlayicisi (0=kapali, 1=1 dk, 2=5 dk, 3=10 dk, 4=30 dk)
 */

#define WUX_MODE_KEY                0u
#define WUX_BLE_SLOT_COUNT          3u
#define WUX_KEY_COUNT               12u

#define WUX_PAIR_HOLD_MS            3000u
#define WUX_PAIR_ANIM_MS            1200u
#define WUX_SLOT_ANIM_MS            900u
#define WUX_TRANSITION_MIN_MS       800u
#define WUX_RELEASE_SETTLE_MS       300u
#define WUX_RECEIVER_WARN_MS        600u
#define WUX_WARN_PHASE_MS           150u
#define WUX_WARN_MAX_PENDING        8u

typedef struct {
    transport_mode_t mode;
    uint8_t          ble_slot;
    uint8_t          idle_code;
    uint8_t          active_layer;

    bool             layer_down;
    uint8_t          pre_chord_layer;
    bool             chord_used;
    bool             consume_mode_key;
    uint8_t          slot_consumed_mask;
    uint8_t          prev_slot_keys_mask;

    /* BLE 3 sn eslestirme penceresi tetikleyici */
    uint32_t         pairing_down_ms;
    bool             pairing_cancelled;
    bool             pairing_fired;
    uint32_t         pairing_anim_start_ms;
    bool             pairing_anim_active;

    /* BLE slot onay animasyonu */
    uint32_t         slot_anim_start_ms;
    bool             slot_anim_active;
    uint8_t          slot_anim_index;

    /* 2.4G <-> BLE gecis animasyonu ve bekleme durumu */
    bool             switch_pending;
    transport_mode_t switch_target;
    uint32_t         switch_req_ms;
    uint32_t         released_since_ms;
    bool             last_wireless_ble;

    /* USB tak-cikar gecis animasyonu (takilinca mor, cikarinca son kablosuz renk) */
    bool             usb_primed;
    bool             usb_present_prev;
    bool             usb_anim_active;
    uint32_t         usb_anim_start_ms;
    uint8_t          usb_anim_kind; /* 0=RF24G(yesil), 1=BLE(mavi), 2=USB(mor) */

    /* Baglanti yok uyarisi */
    bool             warn_active;
    uint8_t          warn_pending;
    uint32_t         warn_start_ms;

    /* Aydinlatma bosta sonme */
    bool             idle_primed;
    uint32_t         last_activity_ms;

    uint16_t         prev_keys_mask;
} wireless_ux_t;

typedef struct {
    uint32_t           now_ms;
    bool               layer_btn_held;
    uint16_t           keys_mask;
    transport_mode_t   mode;
    transport_active_t active_carrier;
    bool               wireless_connected;
    uint8_t            active_layer;
    bool               enc_activity;
    bool               usb_present;
    bool               wireless_pref_ble;
} wireless_ux_in_t;

typedef struct {
    bool             layer_advance;
    bool             revert_layer;
    uint8_t          reverted_layer;
    bool             commit_transport;
    transport_mode_t target_mode;
    bool             switch_to_usb_auto;
    bool             select_ble_slot;
    uint8_t          ble_slot;
    bool             start_ble_pairing;
    bool             request_ble_reconnect;
    uint16_t         suppress_key_mask;
    bool             overlay_active;
    rgb_color_t      overlay_leds[RGB_LED_COUNT];
} wireless_ux_out_t;

void wireless_ux_init(wireless_ux_t *w,
                      transport_mode_t mode,
                      uint8_t ble_slot,
                      uint8_t idle_code,
                      uint8_t active_layer,
                      uint32_t now_ms);

void wireless_ux_set_idle_code(wireless_ux_t *w, uint8_t idle_code);
void wireless_ux_set_mode(wireless_ux_t *w, transport_mode_t mode);

void wireless_ux_step(wireless_ux_t *w,
                      const wireless_ux_in_t *in,
                      wireless_ux_out_t *out);

#endif /* KLAVYE_WIRELESS_UX_H */
