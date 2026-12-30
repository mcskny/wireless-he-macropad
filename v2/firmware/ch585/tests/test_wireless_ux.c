#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "wireless_ux.h"

static bool any_led_lit(const rgb_color_t leds[RGB_LED_COUNT])
{
    unsigned i;
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        if (leds[i].r != 0u || leds[i].g != 0u || leds[i].b != 0u) {
            return true;
        }
    }
    return false;
}

int main(void)
{
    wireless_ux_t w;
    wireless_ux_in_t in;
    wireless_ux_out_t out;
    uint8_t layer = 0u;
    uint32_t t = 1000u;
    unsigned i;

    /* 1. Kisa LAYER basimi: basiliyken katman degismez, birakinca ilerler */
    wireless_ux_init(&w, TRANSPORT_MODE_RF24G, 0u, 0u, layer, t);
    memset(&in, 0, sizeof(in));
    in.now_ms = t;
    in.layer_btn_held = true;
    in.mode = TRANSPORT_MODE_RF24G;
    in.active_carrier = TRANSPORT_ACTIVE_RF24G;
    in.wireless_connected = true;
    in.active_layer = layer;
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance && !out.revert_layer && !out.commit_transport);

    t += 40u;
    in.now_ms = t;
    in.layer_btn_held = false;
    in.active_layer = layer;
    wireless_ux_step(&w, &in, &out);
    assert(out.layer_advance && !out.revert_layer && !out.commit_transport);
    layer = (uint8_t)((layer + 1u) % 4u);

    /* 2. LAYER + K0: 2.4G -> BLE gecisi, katman degismez, K0 gizlenir, 800 ms mavi dalga */
    t += 50u;
    in.now_ms = t;
    in.layer_btn_held = true;
    in.active_layer = layer; /* 1 */
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance);

    t += 30u;
    in.now_ms = t;
    in.keys_mask = (1u << WUX_MODE_KEY);
    in.active_layer = layer;
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance && !out.revert_layer);
    assert((out.suppress_key_mask & (1u << WUX_MODE_KEY)) != 0u);
    assert(out.overlay_active);
    assert(!out.commit_transport);

    /* Animasyon sirasinda yalniz mavi kanal yanmali (target BLE), LAYER birakinca katman degismemeli */
    t += 150u;
    in.now_ms = t;
    in.keys_mask = 0u;
    in.layer_btn_held = false;
    in.active_layer = layer;
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance && !out.revert_layer);
    assert(out.overlay_active);
    assert(any_led_lit(out.overlay_leds));
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        assert(out.overlay_leds[i].r == 0u && out.overlay_leds[i].g == 0u);
    }

    /* >= 800 ms gecmeden gecis onaylanmamali */
    t += 500u;
    in.now_ms = t;
    wireless_ux_step(&w, &in, &out);
    assert(!out.commit_transport);

    /* >= 800 ms ve >= 300 ms serbest -> BLE'ye gecis onaylanir */
    t += 350u;
    in.now_ms = t;
    wireless_ux_step(&w, &in, &out);
    assert(out.commit_transport && out.target_mode == TRANSPORT_MODE_BLE);

    /* 3. BLE kipinde LAYER + K10 (orta alt, slot 1) -> Easy Switch + 900 ms sutun 1 nefesi */
    in.mode = TRANSPORT_MODE_BLE;
    in.active_carrier = TRANSPORT_ACTIVE_BLE;
    t += 50u;
    in.now_ms = t;
    in.layer_btn_held = true;
    in.active_layer = layer;
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance);

    t += 20u;
    in.now_ms = t;
    in.keys_mask = (1u << 10u);
    in.active_layer = layer;
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance && !out.revert_layer && out.select_ble_slot && out.ble_slot == 1u);
    assert((out.suppress_key_mask & (1u << 10u)) != 0u);

    t += 200u;
    in.now_ms = t;
    in.keys_mask = 0u;
    in.layer_btn_held = false;
    in.active_layer = layer;
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance && !out.revert_layer);
    assert(out.overlay_active);
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        if ((i % 3u) == 1u) {
            assert(out.overlay_leds[i].b > 0u);
        } else {
            assert(out.overlay_leds[i].b == 0u && out.overlay_leds[i].r == 0u && out.overlay_leds[i].g == 0u);
        }
    }

    /* 4. BLE kipinde 3 sn LAYER basili tutma -> eslestirme penceresi + 1200 ms mavi-camgobegi */
    t += 1000u;
    in.now_ms = t;
    in.layer_btn_held = true;
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance);

    t += WUX_PAIR_HOLD_MS;
    in.now_ms = t;
    in.active_layer = layer;
    wireless_ux_step(&w, &in, &out);
    assert(out.start_ble_pairing && !out.layer_advance && !out.revert_layer);

    t += 200u;
    in.now_ms = t;
    in.layer_btn_held = false;
    in.active_layer = layer;
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance && !out.revert_layer);
    assert(out.overlay_active);
    assert(out.overlay_leds[0].b > 0u && out.overlay_leds[11].b > 0u);

    /* 5. BLE -> RF gecisinde yesil tarama dalgasi */
    t += 1500u;
    in.now_ms = t;
    in.layer_btn_held = true;
    in.wireless_connected = true;
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance);
    t += 20u;
    in.now_ms = t;
    in.keys_mask = (1u << WUX_MODE_KEY);
    in.active_layer = layer;
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance && !out.revert_layer);
    t += 150u;
    in.now_ms = t;
    in.keys_mask = 0u;
    in.layer_btn_held = false;
    in.active_layer = layer;
    wireless_ux_step(&w, &in, &out);
    assert(!out.layer_advance && !out.revert_layer);
    assert(any_led_lit(out.overlay_leds));
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        assert(out.overlay_leds[i].r == 0u && out.overlay_leds[i].b == 0u);
    }
    t += 800u;
    in.now_ms = t;
    wireless_ux_step(&w, &in, &out);
    assert(out.commit_transport && out.target_mode == TRANSPORT_MODE_RF24G);

    /* 6. Bagli degil uyarisi (2.4G kirmizi, BLE kehribar + reconnect) ve bosta karanlik */
    in.mode = TRANSPORT_MODE_RF24G;
    in.active_carrier = TRANSPORT_ACTIVE_RF24G;
    in.wireless_connected = false;
    t += 50u;
    in.now_ms = t;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_active && !any_led_lit(out.overlay_leds));

    t += 20u;
    in.now_ms = t;
    in.keys_mask = (1u << 4u);
    wireless_ux_step(&w, &in, &out);
    t += 80u;
    in.now_ms = t;
    in.keys_mask = 0u;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_leds[0].r > 0u && out.overlay_leds[0].g == 0u && out.overlay_leds[0].b == 0u);

    in.mode = TRANSPORT_MODE_BLE;
    in.active_carrier = TRANSPORT_ACTIVE_BLE;
    t += 700u;
    in.now_ms = t;
    in.keys_mask = (1u << 4u);
    wireless_ux_step(&w, &in, &out);
    assert(out.request_ble_reconnect);
    t += 80u;
    in.now_ms = t;
    in.keys_mask = 0u;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_leds[0].r > 0u && out.overlay_leds[0].g > 0u && out.overlay_leds[0].b == 0u);

    /* 7. Aydinlatma bosta sonme (1 dk = 60000 ms) */
    wireless_ux_init(&w, TRANSPORT_MODE_USB, 0u, 1u, 0u, 0u);
    in.mode = TRANSPORT_MODE_USB;
    in.active_carrier = TRANSPORT_ACTIVE_USB;
    in.wireless_connected = false;
    in.now_ms = 59999u;
    wireless_ux_step(&w, &in, &out);
    assert(!out.overlay_active);
    in.now_ms = 60000u;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_active && !any_led_lit(out.overlay_leds));

    /* 8. USB tak-cikar gecis animasyonlari:
     *    - Ilk acilis usb_present=true iken animasyon baslatmaz
     *    - Cikarinca son kablosuz renk (2.4G yesil / BLE mavi)
     *    - Takinca mor dalga + BLE/RF zorunlu kipinden AUTO (USB)'ye donus */
    wireless_ux_init(&w, TRANSPORT_MODE_AUTO, 0u, 0u, 0u, 0u);
    memset(&in, 0, sizeof(in));
    in.now_ms = 100u;
    in.mode = TRANSPORT_MODE_AUTO;
    in.active_carrier = TRANSPORT_ACTIVE_USB;
    in.usb_present = true;
    in.wireless_pref_ble = false;
    wireless_ux_step(&w, &in, &out);
    assert(!out.overlay_active && !out.switch_to_usb_auto);

    /* USB cikarildi -> 2.4G yesil tarama dalgasi (800 ms) */
    in.now_ms = 200u;
    in.usb_present = false;
    in.active_carrier = TRANSPORT_ACTIVE_RF24G;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_active && out.suppress_key_mask == 0u);

    in.now_ms = 350u;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_active && any_led_lit(out.overlay_leds));
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        assert(out.overlay_leds[i].r == 0u && out.overlay_leds[i].b == 0u);
    }

    in.now_ms = 1000u;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_active && !any_led_lit(out.overlay_leds)); /* dalga bitince bagli degil bosta sonuk devreye girer */

    /* USB takildi -> mor tarama dalgasi (800 ms, tus bastirmaz) */
    in.now_ms = 1100u;
    in.usb_present = true;
    in.active_carrier = TRANSPORT_ACTIVE_USB;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_active && out.suppress_key_mask == 0u && !out.switch_to_usb_auto);

    in.now_ms = 1250u;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_active && any_led_lit(out.overlay_leds));
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        assert(out.overlay_leds[i].g == 0u);
        if (out.overlay_leds[i].b > 0u) {
            assert(out.overlay_leds[i].r > 0u);
        }
    }

    in.now_ms = 1900u;
    wireless_ux_step(&w, &in, &out);
    assert(!out.overlay_active);

    /* Son kablosuz secim BLE iken cikarinca mavi dalga, tekrar takinca mor + switch_to_usb_auto */
    in.now_ms = 2000u;
    in.mode = TRANSPORT_MODE_BLE;
    in.wireless_pref_ble = true;
    wireless_ux_step(&w, &in, &out);
    assert(!out.overlay_active);

    in.now_ms = 2100u;
    in.usb_present = false;
    in.active_carrier = TRANSPORT_ACTIVE_BLE;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_active);

    in.now_ms = 2250u;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_active && any_led_lit(out.overlay_leds));
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        assert(out.overlay_leds[i].r == 0u && out.overlay_leds[i].g == 0u);
    }

    in.now_ms = 3000u;
    in.usb_present = true;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_active && out.switch_to_usb_auto);

    in.now_ms = 3150u;
    in.mode = TRANSPORT_MODE_AUTO;
    in.active_carrier = TRANSPORT_ACTIVE_USB;
    wireless_ux_step(&w, &in, &out);
    assert(out.overlay_active && any_led_lit(out.overlay_leds));
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        assert(out.overlay_leds[i].g == 0u);
        if (out.overlay_leds[i].b > 0u) {
            assert(out.overlay_leds[i].r > 0u);
        }
    }

    /* 9. USB takiliyken LAYER+K0, LAYER+K10 ve 3 sn LAYER eslestirme engellenir; LAYER katman gecisi surer */
    wireless_ux_init(&w, TRANSPORT_MODE_AUTO, 0u, 0u, 0u, 4000u);
    memset(&in, 0, sizeof(in));
    in.now_ms = 4000u;
    in.mode = TRANSPORT_MODE_AUTO;
    in.active_carrier = TRANSPORT_ACTIVE_USB;
    in.usb_present = true;
    in.wireless_pref_ble = true;
    wireless_ux_step(&w, &in, &out);

    in.now_ms = 4100u;
    in.layer_btn_held = true;
    wireless_ux_step(&w, &in, &out);
    assert(out.suppress_key_mask == 0u);

    in.now_ms = 4150u;
    in.keys_mask = (1u << WUX_MODE_KEY) | (1u << 10u);
    wireless_ux_step(&w, &in, &out);
    assert(!out.commit_transport && !out.select_ble_slot && !out.overlay_active);
    assert(out.suppress_key_mask == 0u);

    in.now_ms = 4150u + WUX_PAIR_HOLD_MS + 100u;
    in.keys_mask = 0u;
    wireless_ux_step(&w, &in, &out);
    assert(!out.start_ble_pairing && !out.overlay_active);

    in.now_ms += 20u;
    in.layer_btn_held = false;
    wireless_ux_step(&w, &in, &out);
    assert(out.layer_advance && !out.commit_transport);

    printf("test_wireless_ux: ALL PASSED\n");
    return 0;
}
