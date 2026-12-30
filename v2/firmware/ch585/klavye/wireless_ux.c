#include "wireless_ux.h"
#include <string.h>

static const uint8_t s_slot_keys[WUX_BLE_SLOT_COUNT] = { 9u, 10u, 11u };
static const uint32_t s_idle_ms[5] = {
    0u, 60000u, 300000u, 600000u, 1800000u
};

static uint8_t smooth_pct_u32(uint32_t num, uint32_t den)
{
    uint32_t t;
    uint32_t s;
    if (den == 0u || num == 0u) {
        return 0u;
    }
    if (num >= den) {
        return 255u;
    }
    t = (num * 255u + (den / 2u)) / den;
    s = (t * t * (765u - (2u * t)) + 32512u) / 65025u;
    return (s > 255u) ? 255u : (uint8_t)s;
}

enum {
    WUX_SWEEP_RF24G = 0u,
    WUX_SWEEP_BLE   = 1u,
    WUX_SWEEP_USB   = 2u
};

static uint8_t scale255(uint8_t pct100)
{
    return (uint8_t)(((uint32_t)pct100 * 255u + 50u) / 100u);
}

static void render_column_sweep(rgb_color_t leds[RGB_LED_COUNT], uint32_t elapsed_ms, uint8_t kind)
{
    int32_t phase = (elapsed_ms < WUX_TRANSITION_MIN_MS)
                        ? ((int32_t)((elapsed_ms % 400u) * 400u / 400u) - 50)
                        : -999;
    unsigned i;

    for (i = 0u; i < RGB_LED_COUNT; i++) {
        int32_t col_pos = (int32_t)(i % 3u) * 100;
        int32_t dist    = col_pos - phase;
        uint8_t lvl     = 0u;
        if (dist < 0) {
            dist = -dist;
        }
        if (dist < 100) {
            lvl = scale255((uint8_t)(100 - dist));
        }
        if (kind == WUX_SWEEP_USB) {
            leds[i].r = (uint8_t)(((uint32_t)lvl * 75u + 50u) / 100u);
            leds[i].g = 0u;
            leds[i].b = lvl;
        } else if (kind == WUX_SWEEP_RF24G) {
            leds[i].r = 0u;
            leds[i].g = lvl;
            leds[i].b = 0u;
        } else {
            leds[i].r = 0u;
            leds[i].g = 0u;
            leds[i].b = lvl;
        }
    }
}

void wireless_ux_init(wireless_ux_t *w,
                      transport_mode_t mode,
                      uint8_t ble_slot,
                      uint8_t idle_code,
                      uint8_t active_layer,
                      uint32_t now_ms)
{
    if (!w) {
        return;
    }
    memset(w, 0, sizeof(*w));
    w->mode              = mode;
    w->last_wireless_ble = (mode == TRANSPORT_MODE_BLE);
    w->ble_slot          = (ble_slot < WUX_BLE_SLOT_COUNT) ? ble_slot : 0u;
    w->idle_code         = (idle_code <= 4u) ? idle_code : 0u;
    w->active_layer      = active_layer;
    w->idle_primed       = true;
    w->last_activity_ms  = now_ms;
}

void wireless_ux_set_idle_code(wireless_ux_t *w, uint8_t idle_code)
{
    if (w) {
        w->idle_code = (idle_code <= 4u) ? idle_code : 0u;
    }
}

void wireless_ux_set_mode(wireless_ux_t *w, transport_mode_t mode)
{
    if (w) {
        w->mode = mode;
        if (mode == TRANSPORT_MODE_BLE) {
            w->last_wireless_ble = true;
        } else if (mode == TRANSPORT_MODE_RF24G) {
            w->last_wireless_ble = false;
        }
    }
}

void wireless_ux_step(wireless_ux_t *w,
                      const wireless_ux_in_t *in,
                      wireless_ux_out_t *out)
{
    uint16_t keys;
    uint16_t new_presses;
    bool layer_now;
    bool layer_rising;
    bool layer_falling;
    bool mode_key_now;
    bool mode_key_prev;
    bool is_ble_mode;
    bool disconnected;
    bool any_activity;
    uint8_t cur_layer;
    unsigned i;

    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (!w || !in) {
        return;
    }

    w->mode         = in->mode;
    if (in->mode == TRANSPORT_MODE_BLE || in->active_carrier == TRANSPORT_ACTIVE_BLE) {
        w->last_wireless_ble = true;
    } else if (in->mode == TRANSPORT_MODE_RF24G || in->active_carrier == TRANSPORT_ACTIVE_RF24G) {
        w->last_wireless_ble = false;
    } else if (in->mode == TRANSPORT_MODE_AUTO) {
        w->last_wireless_ble = in->wireless_pref_ble;
    }
    cur_layer       = in->active_layer;
    keys            = in->keys_mask & ((1u << WUX_KEY_COUNT) - 1u);
    new_presses     = (uint16_t)(keys & (uint16_t)~w->prev_keys_mask);
    layer_now       = in->layer_btn_held;
    layer_rising    = layer_now && !w->layer_down;
    layer_falling   = !layer_now && w->layer_down;
    mode_key_now    = (keys & (1u << WUX_MODE_KEY)) != 0u;
    mode_key_prev   = (w->prev_keys_mask & (1u << WUX_MODE_KEY)) != 0u;
    is_ble_mode     = (in->mode == TRANSPORT_MODE_BLE) ||
                      (in->active_carrier == TRANSPORT_ACTIVE_BLE);
    any_activity    = layer_now || (keys != 0u) || in->enc_activity;

    if (!w->idle_primed || any_activity || in->now_ms < w->last_activity_ms) {
        w->last_activity_ms = in->now_ms;
        w->idle_primed      = true;
    }

    /* USB tak-cikar gecis animasyonu (acilis durumu bastirilmaz; yalniz degisimde) */
    if (!w->usb_primed) {
        w->usb_primed       = true;
        w->usb_present_prev = in->usb_present;
    } else if (in->usb_present != w->usb_present_prev) {
        w->usb_present_prev  = in->usb_present;
        w->usb_anim_active   = true;
        w->usb_anim_start_ms = in->now_ms;
        w->last_activity_ms  = in->now_ms;
        if (in->usb_present) {
            w->usb_anim_kind       = WUX_SWEEP_USB;
            w->switch_pending      = false;
            w->pairing_anim_active = false;
            w->slot_anim_active    = false;
            if (in->mode == TRANSPORT_MODE_RF24G || in->mode == TRANSPORT_MODE_BLE) {
                out->switch_to_usb_auto = true;
            }
        } else {
            w->usb_anim_kind = w->last_wireless_ble ? WUX_SWEEP_BLE : WUX_SWEEP_RF24G;
        }
    }

    /* LAYER basiliyken katman degismez; yalnizca chord/eslestirme yapilmadan birakilirsa ilerler. */
    if (layer_rising) {
        w->chord_used        = false;
        w->pairing_down_ms   = in->now_ms;
        w->pairing_cancelled = false;
        w->pairing_fired     = false;
    }

    /* 1. BLE kipinde (USB takili degilken) LAYER 3 sn basili kalirsa eslestirme penceresi (1200 ms mavi nefes) */
    if (!in->usb_present && is_ble_mode && layer_now) {
        if (keys != 0u) {
            w->pairing_cancelled = true;
        }
        if (!w->pairing_cancelled && !w->pairing_fired &&
            (uint32_t)(in->now_ms - w->pairing_down_ms) >= WUX_PAIR_HOLD_MS) {
            w->pairing_fired         = true;
            w->pairing_anim_active   = true;
            w->pairing_anim_start_ms = in->now_ms;
            w->chord_used            = true;
            out->start_ble_pairing   = true;
        }
    }

    /* 2. BLE kipinde LAYER + alt satir (K9/K10/K11) -> 3 cihaz arasi Easy Switch */
    {
        uint8_t slot_held = 0u;
        uint8_t slot_rising;

        for (i = 0u; i < WUX_BLE_SLOT_COUNT; i++) {
            if ((keys & (1u << s_slot_keys[i])) != 0u) {
                slot_held |= (uint8_t)(1u << i);
            } else {
                w->slot_consumed_mask &= (uint8_t)~(1u << i);
            }
        }
        slot_rising = (uint8_t)(slot_held & (uint8_t)~w->prev_slot_keys_mask);
        if (!in->usb_present && is_ble_mode && layer_now && !w->chord_used && !w->switch_pending &&
            slot_rising != 0u && (slot_rising & (uint8_t)(slot_rising - 1u)) == 0u) {
            for (i = 0u; i < WUX_BLE_SLOT_COUNT; i++) {
                if (slot_rising == (uint8_t)(1u << i)) {
                    w->ble_slot          = (uint8_t)i;
                    w->slot_consumed_mask |= (uint8_t)(1u << i);
                    w->pairing_cancelled = true;
                    w->slot_anim_active  = true;
                    w->slot_anim_start_ms = in->now_ms;
                    w->slot_anim_index   = (uint8_t)i;
                    w->chord_used        = true;
                    out->select_ble_slot = true;
                    out->ble_slot        = (uint8_t)i;
                    break;
                }
            }
        }
        w->prev_slot_keys_mask = slot_held;
    }

    /* 3. USB takili degilken LAYER + K0 -> 2.4 GHz <-> BLE tasima gecisi (onceki tus basili degilse) */
    if (!in->usb_present && layer_now && mode_key_now && !mode_key_prev && !w->chord_used && !w->switch_pending) {
        w->consume_mode_key  = true;
        w->chord_used        = true;
        w->switch_pending    = true;
        w->switch_target     = is_ble_mode ? TRANSPORT_MODE_RF24G : TRANSPORT_MODE_BLE;
        w->switch_req_ms     = in->now_ms;
        w->released_since_ms = 0u;
    }
    if (!mode_key_now) {
        w->consume_mode_key = false;
    }

    /* Gecis beklemesi: tum tuslar ve LAYER >= 300 ms serbest + >= 800 ms animasyon sonrasi uygula */
    if (w->switch_pending) {
        if (layer_now || keys != 0u) {
            w->released_since_ms = 0u;
        } else if (w->released_since_ms == 0u) {
            w->released_since_ms = in->now_ms;
        }
        if (w->released_since_ms != 0u &&
            (uint32_t)(in->now_ms - w->released_since_ms) >= WUX_RELEASE_SETTLE_MS &&
            (uint32_t)(in->now_ms - w->switch_req_ms) >= WUX_TRANSITION_MIN_MS) {
            out->commit_transport = true;
            out->target_mode      = w->switch_target;
            w->mode               = w->switch_target;
            w->last_wireless_ble  = (w->switch_target == TRANSPORT_MODE_BLE);
            w->switch_pending     = false;
        }
    }

    if (layer_falling) {
        if (!w->chord_used && !w->switch_pending) {
            out->layer_advance = true;
            cur_layer = (uint8_t)((cur_layer + 1u) % 4u);
        }
        w->chord_used = false;
    } else if (!layer_now) {
        w->chord_used = false;
    }

    /* Chord tuslarini HID raporundan gizle */
    if (w->switch_pending) {
        out->suppress_key_mask = (1u << WUX_KEY_COUNT) - 1u;
    } else {
        if (w->consume_mode_key) {
            out->suppress_key_mask |= (uint16_t)(1u << WUX_MODE_KEY);
        }
        for (i = 0u; i < WUX_BLE_SLOT_COUNT; i++) {
            if ((w->slot_consumed_mask & (uint8_t)(1u << i)) != 0u) {
                out->suppress_key_mask |= (uint16_t)(1u << s_slot_keys[i]);
            }
        }
        if (layer_now && !in->usb_present) {
            out->suppress_key_mask |= (uint16_t)(1u << WUX_MODE_KEY);
            for (i = 0u; i < WUX_BLE_SLOT_COUNT; i++) {
                out->suppress_key_mask |= (uint16_t)(1u << s_slot_keys[i]);
            }
        }
    }

    /* 4. Bagli degil uyarisi ve BLE yeniden baglanma istegi */
    disconnected = ((in->active_carrier == TRANSPORT_ACTIVE_RF24G ||
                     in->active_carrier == TRANSPORT_ACTIVE_BLE) &&
                    !in->wireless_connected);
    if (in->active_carrier == TRANSPORT_ACTIVE_BLE && !in->wireless_connected &&
        (new_presses != 0u || layer_rising)) {
        out->request_ble_reconnect = true;
    }

    if (!disconnected) {
        w->warn_active  = false;
        w->warn_pending = 0u;
    } else {
        bool trigger_press = ((new_presses != 0u) && !layer_now) || layer_rising;
        if (trigger_press && w->warn_pending < WUX_WARN_MAX_PENDING) {
            w->warn_pending++;
        }
        if (w->warn_active &&
            (in->now_ms < w->warn_start_ms ||
             (uint32_t)(in->now_ms - w->warn_start_ms) >= WUX_RECEIVER_WARN_MS)) {
            w->warn_active = false;
        }
        if (!w->warn_active && w->warn_pending > 0u) {
            w->warn_pending--;
            w->warn_active   = true;
            w->warn_start_ms = in->now_ms;
        }
    }

    /* Animasyon sure sonlari */
    if (w->pairing_anim_active &&
        (uint32_t)(in->now_ms - w->pairing_anim_start_ms) >= WUX_PAIR_ANIM_MS) {
        w->pairing_anim_active = false;
    }
    if (w->slot_anim_active &&
        (uint32_t)(in->now_ms - w->slot_anim_start_ms) >= WUX_SLOT_ANIM_MS) {
        w->slot_anim_active = false;
    }
    if (w->usb_anim_active &&
        (uint32_t)(in->now_ms - w->usb_anim_start_ms) >= WUX_TRANSITION_MIN_MS) {
        w->usb_anim_active = false;
    }

    /* 5. LED durum katmanini oncelik sirasiyla olustur */
    /* Oncelik 5: Aydinlatma bosta sonme */
    if (w->idle_code > 0u && w->idle_code <= 4u &&
        (uint32_t)(in->now_ms - w->last_activity_ms) >= s_idle_ms[w->idle_code]) {
        out->overlay_active = true;
        memset(out->overlay_leds, 0, sizeof(out->overlay_leds));
    }

    /* Oncelik 4: Bagli degil (bosta karanlik, basinca 600 ms kirmizi / kehribar cift nabiz) */
    if (disconnected) {
        uint8_t lvl = 0u;
        out->overlay_active = true;
        if (w->warn_active) {
            uint32_t phase = (uint32_t)(in->now_ms - w->warn_start_ms) % (2u * WUX_WARN_PHASE_MS);
            if (phase < 240u) {
                uint32_t rise = (phase < 120u) ? phase : (240u - phase);
                lvl = smooth_pct_u32(rise, 120u);
            }
        }
        for (i = 0u; i < RGB_LED_COUNT; i++) {
            out->overlay_leds[i].r = lvl;
            out->overlay_leds[i].g = (in->active_carrier == TRANSPORT_ACTIVE_BLE)
                                         ? (uint8_t)((lvl * 38u) / 100u)
                                         : 0u;
            out->overlay_leds[i].b = 0u;
        }
    }

    /* Oncelik 3: BLE eslestirme penceresi (1200 ms mavi-camgobegi nefes) */
    if (w->pairing_anim_active) {
        uint32_t elapsed = in->now_ms - w->pairing_anim_start_ms;
        uint32_t phase   = elapsed % 600u;
        uint32_t ramp    = (phase < 300u) ? phase : (600u - phase);
        uint8_t  lvl     = scale255((uint8_t)((ramp * 100u) / 300u));
        out->overlay_active = true;
        for (i = 0u; i < RGB_LED_COUNT; i++) {
            out->overlay_leds[i].r = 0u;
            out->overlay_leds[i].g = (uint8_t)((lvl * 20u) / 100u);
            out->overlay_leds[i].b = lvl;
        }
    }

    /* Oncelik 2: BLE 3 cihaz slot secimi (900 ms secili sutun mavi-camgobegi nefes) */
    if (w->slot_anim_active) {
        uint32_t elapsed = in->now_ms - w->slot_anim_start_ms;
        uint32_t phase   = elapsed % 450u;
        uint32_t ramp    = (phase < 225u) ? phase : (450u - phase);
        uint8_t  lvl     = smooth_pct_u32(ramp, 225u);
        out->overlay_active = true;
        for (i = 0u; i < RGB_LED_COUNT; i++) {
            bool on_col = ((i % 3u) == (unsigned)w->slot_anim_index);
            out->overlay_leds[i].r = 0u;
            out->overlay_leds[i].g = on_col ? (uint8_t)((lvl * 20u) / 100u) : 0u;
            out->overlay_leds[i].b = on_col ? lvl : 0u;
        }
    }

    /* Oncelik 1b: USB tak-cikar gecis tarama dalgasi (800 ms, takilinca mor / cikarinca son kablosuz renk) */
    if (w->usb_anim_active) {
        out->overlay_active = true;
        render_column_sweep(out->overlay_leds,
                            in->now_ms - w->usb_anim_start_ms,
                            w->usb_anim_kind);
    }

    /* Oncelik 1 (en yuksek): 2.4G <-> BLE gecis tarama dalgasi (800 ms, sutun sutun yesil/mavi) */
    if (w->switch_pending) {
        out->overlay_active = true;
        render_column_sweep(out->overlay_leds,
                            in->now_ms - w->switch_req_ms,
                            (w->switch_target == TRANSPORT_MODE_RF24G)
                                ? WUX_SWEEP_RF24G
                                : WUX_SWEEP_BLE);
    }

    w->layer_down     = layer_now;
    w->prev_keys_mask = keys;
    w->active_layer   = cur_layer;
}
