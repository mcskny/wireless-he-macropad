#include "usb_hid_desc.h"
#include "dongle_boot.h"
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

static uint16_t read_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static void test_dongle_device_descriptor(void)
{
    const uint8_t *ptr = NULL;
    uint16_t len = 0u;
    int hs;

    for (hs = 0; hs <= 1; hs++) {
        bool high_speed = (hs != 0);

        ptr = NULL;
        len = 0u;
        CHECK(usb_hid_desc_lookup(USB_DT_DEVICE, 0u, 0u, high_speed, &ptr, &len));
        CHECK(ptr != NULL);
        CHECK(len == 18u);
        CHECK(ptr[0] == 18u);
        CHECK(ptr[1] == USB_DT_DEVICE);
        CHECK(read_u16_le(ptr + 2) == 0x0200u);  /* bcdUSB = 2.00 */
        CHECK(ptr[7] == USB_HID_EP0_MAX_PACKET); /* 64 */
        CHECK(read_u16_le(ptr + 8) == 0x1A86u);  /* VID */
        CHECK(read_u16_le(ptr + 10) == 0xFE11u); /* PID == USB_HID_PID_DONGLE */
        CHECK(ptr[15] == USB_STR_IDX_PROD);
        CHECK(ptr[17] == 0x01u);

        ptr = NULL;
        len = 0u;
        CHECK(usb_hid_desc_lookup(USB_DT_DEVICE_QUALIFIER, 0u, 0u, high_speed, &ptr, &len));
        CHECK(ptr != NULL);
        CHECK(len == 10u);
        CHECK(ptr[1] == USB_DT_DEVICE_QUALIFIER);
    }
}

static void test_dongle_product_string(void)
{
    const char expected[] = "Macropad v2 Dongle";
    const size_t expected_chars = sizeof(expected) - 1u;
    const uint8_t *ptr = NULL;
    uint16_t len = 0u;
    size_t i;

    CHECK(usb_hid_desc_lookup(USB_DT_STRING, USB_STR_IDX_PROD, 0u, true, &ptr, &len));
    CHECK(ptr != NULL);
    CHECK(len == (uint16_t)(2u + expected_chars * 2u));
    CHECK(ptr[0] == len);
    CHECK(ptr[1] == USB_DT_STRING);

    for (i = 0u; i < expected_chars; i++) {
        CHECK(ptr[2u + (i * 2u)] == (uint8_t)expected[i]);
        CHECK(ptr[3u + (i * 2u)] == 0x00u);
    }
}

static void verify_dongle_config(bool high_speed)
{
    const uint8_t *cfg = NULL;
    uint16_t cfg_len = 0u;
    uint16_t off = 0u;
    unsigned seen_if = 0u;
    unsigned seen_hid = 0u;
    unsigned seen_ep = 0u;
    const uint8_t expected_ep_addr[5] = { 0x81u, 0x82u, 0x83u, 0x84u, 0x04u };
    const uint16_t expected_ep_mps[5] = { 16u, 2u, 8u, 64u, 64u };

    CHECK(usb_hid_desc_lookup(USB_DT_CONFIG, 0u, 0u, high_speed, &cfg, &cfg_len));
    CHECK(cfg != NULL);
    CHECK(cfg_len == 116u);
    CHECK(cfg[0] == 9u);
    CHECK(cfg[1] == USB_DT_CONFIG);
    CHECK(read_u16_le(cfg + 2) == 116u);
    CHECK(cfg[4] == 4u); /* 4 HID arayuzu */

    off = cfg[0];
    while (off < cfg_len) {
        uint8_t blen = cfg[off];
        uint8_t btype = cfg[off + 1u];

        CHECK(blen >= 2u);
        CHECK((uint16_t)(off + blen) <= cfg_len);
        if (blen < 2u || (uint16_t)(off + blen) > cfg_len) {
            break;
        }

        if (btype == USB_DT_INTERFACE) {
            CHECK(blen == 9u);
            CHECK(cfg[off + 2u] == seen_if);
            CHECK(cfg[off + 5u] == 0x03u); /* HID */
            CHECK(cfg[off + 6u] == 0x00u); /* Boot degil */
            CHECK(cfg[off + 7u] == 0x00u);
            seen_if++;
        } else if (btype == USB_DT_HID) {
            CHECK(blen == 9u);
            seen_hid++;
        } else if (btype == USB_DT_ENDPOINT) {
            CHECK(blen == 7u);
            CHECK(seen_ep < 5u);
            if (seen_ep < 5u) {
                CHECK(cfg[off + 2u] == expected_ep_addr[seen_ep]);
                CHECK(cfg[off + 3u] == 0x03u); /* Interrupt */
                CHECK(read_u16_le(cfg + off + 4u) == expected_ep_mps[seen_ep]);
                CHECK(cfg[off + 6u] == 1u);    /* bInterval == 1 */
            }
            seen_ep++;
        } else {
            CHECK(0 && "Beklenmeyen alt tanimlayici");
        }

        off = (uint16_t)(off + blen);
    }

    CHECK(off == cfg_len);
    CHECK(seen_if == 4u);
    CHECK(seen_hid == 4u);
    CHECK(seen_ep == 5u);
}

static void test_dongle_config_and_reports(void)
{
    uint8_t iface;

    verify_dongle_config(true);
    verify_dongle_config(false);

    for (iface = 0u; iface < USB_HID_NUM_INTERFACES; iface++) {
        const uint8_t *rptr = NULL;
        uint16_t rlen = 0u;
        CHECK(usb_hid_desc_lookup(USB_DT_HID_REPORT, 0u, iface, true, &rptr, &rlen));
        CHECK(rptr != NULL && rlen > 0u);
    }
}

static void test_dongle_led_patterns(void)
{
    /* UNCONFIGURED: 100 ms acik / 900 ms kapali */
    CHECK(dongle_led_pattern_step(DONGLE_STATE_UNCONFIGURED, 0u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_UNCONFIGURED, 99u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_UNCONFIGURED, 100u) == false);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_UNCONFIGURED, 500u) == false);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_UNCONFIGURED, 999u) == false);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_UNCONFIGURED, 1000u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_UNCONFIGURED, 1099u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_UNCONFIGURED, 1100u) == false);

    /* DISCONNECTED: 500 ms acik / 500 ms kapali */
    CHECK(dongle_led_pattern_step(DONGLE_STATE_DISCONNECTED, 0u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_DISCONNECTED, 499u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_DISCONNECTED, 500u) == false);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_DISCONNECTED, 999u) == false);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_DISCONNECTED, 1000u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_DISCONNECTED, 1499u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_DISCONNECTED, 1500u) == false);

    /* PAIRING: 125 ms acik / 125 ms kapali */
    CHECK(dongle_led_pattern_step(DONGLE_STATE_PAIRING, 0u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_PAIRING, 124u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_PAIRING, 125u) == false);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_PAIRING, 249u) == false);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_PAIRING, 250u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_PAIRING, 374u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_PAIRING, 375u) == false);

    /* CONNECTED: sabit YANIK */
    CHECK(dongle_led_pattern_step(DONGLE_STATE_CONNECTED, 0u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_CONNECTED, 125u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_CONNECTED, 500u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_CONNECTED, 999999u) == true);
    CHECK(dongle_led_pattern_step(DONGLE_STATE_CONNECTED, 0xFFFFFFFFu) == true);

    /* Gecersiz durum guvenli sekilde false donmeli */
    CHECK(dongle_led_pattern_step((dongle_conn_state_t)99, 0u) == false);
}

int main(void)
{
    test_dongle_device_descriptor();
    test_dongle_product_string();
    test_dongle_config_and_reports();
    test_dongle_led_patterns();

    if (g_failures != 0) {
        fprintf(stderr, "test_dongle_hid: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_dongle_hid: ALL PASSED\n");
    return 0;
}
