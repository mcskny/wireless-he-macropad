#include "usb_hid_desc.h"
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

static void test_device_and_qualifier(void)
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
        CHECK(ptr[4] == 0x00u);                  /* bDeviceClass */
        CHECK(ptr[5] == 0x00u);                  /* bDeviceSubClass */
        CHECK(ptr[6] == 0x00u);                  /* bDeviceProtocol */
        CHECK(ptr[7] == USB_HID_EP0_MAX_PACKET); /* 64 */
        CHECK(read_u16_le(ptr + 8) == USB_HID_VID);
        CHECK(read_u16_le(ptr + 10) == USB_HID_PID_KEYBOARD);
        CHECK(read_u16_le(ptr + 12) == USB_HID_BCD_DEVICE);
        CHECK(ptr[14] == USB_STR_IDX_MANU);
        CHECK(ptr[15] == USB_STR_IDX_PROD);
        CHECK(ptr[16] == USB_STR_IDX_SERIAL);
        CHECK(ptr[17] == 0x01u);                 /* bNumConfigurations */

        ptr = NULL;
        len = 0u;
        CHECK(usb_hid_desc_lookup(USB_DT_DEVICE_QUALIFIER, 0u, 0u, high_speed, &ptr, &len));
        CHECK(ptr != NULL);
        CHECK(len == 10u);
        CHECK(ptr[0] == 10u);
        CHECK(ptr[1] == USB_DT_DEVICE_QUALIFIER);
        CHECK(read_u16_le(ptr + 2) == 0x0200u);
        CHECK(ptr[4] == 0x00u);
        CHECK(ptr[5] == 0x00u);
        CHECK(ptr[6] == 0x00u);
        CHECK(ptr[7] == USB_HID_EP0_MAX_PACKET);
        CHECK(ptr[8] == 0x01u);                  /* bNumConfigurations */
        CHECK(ptr[9] == 0x00u);                  /* bReserved */
    }
}

static void walk_and_verify_config(bool high_speed)
{
    const uint8_t *cfg = NULL;
    uint16_t cfg_len = 0u;
    uint16_t off = 0u;

    const uint16_t expected_rdesc_len[USB_HID_NUM_INTERFACES] = {
        (uint16_t)sizeof(proto_hid_keyboard_descriptor),
        (uint16_t)sizeof(proto_hid_consumer_descriptor),
        (uint16_t)sizeof(proto_hid_gamepad_descriptor),
        (uint16_t)sizeof(proto_hid_vendor_descriptor)
    };
    const uint8_t expected_if_str[USB_HID_NUM_INTERFACES] = {
        USB_STR_IDX_IF_KBD,
        USB_STR_IDX_IF_CON,
        USB_STR_IDX_IF_GP,
        USB_STR_IDX_IF_VEN
    };
    const uint16_t expected_hid_off[USB_HID_NUM_INTERFACES] = {
        USB_HID_DESC_OFF_KEYBOARD,
        USB_HID_DESC_OFF_CONSUMER,
        USB_HID_DESC_OFF_GAMEPAD,
        USB_HID_DESC_OFF_VENDOR
    };
    const uint8_t expected_ep_addr[5] = {
        0x81u, 0x82u, 0x83u, 0x84u, 0x04u
    };
    const uint16_t expected_ep_mps[5] = {
        16u, 2u, 8u, 64u, 64u
    };

    unsigned seen_if = 0u;
    unsigned seen_hid = 0u;
    unsigned seen_ep = 0u;
    int cur_if = -1;

    CHECK(usb_hid_desc_lookup(USB_DT_CONFIG, 0u, 0u, high_speed, &cfg, &cfg_len));
    CHECK(cfg != NULL);
    CHECK(cfg_len == USB_HID_CONFIG_TOTAL_LEN);
    CHECK(cfg_len == 116u);

    /* Ilk blok: Configuration Descriptor (9 B) */
    CHECK(cfg[0] == 9u);
    CHECK(cfg[1] == USB_DT_CONFIG);
    CHECK(read_u16_le(cfg + 2) == 116u);
    CHECK(cfg[4] == 4u);    /* bNumInterfaces */
    CHECK(cfg[5] == 1u);    /* bConfigurationValue */
    CHECK(cfg[6] == 0u);    /* iConfiguration */
    CHECK(cfg[7] == 0xA0u); /* bmAttributes */
    CHECK(cfg[8] == 0xFAu); /* bMaxPower = 500 mA */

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
            uint8_t if_num = cfg[off + 2u];
            uint8_t num_eps = cfg[off + 4u];

            CHECK(blen == 9u);
            CHECK(if_num == seen_if);
            CHECK(cfg[off + 3u] == 0u);     /* bAlternateSetting */
            CHECK(num_eps == ((if_num == 3u) ? 2u : 1u));
            CHECK(cfg[off + 5u] == 0x03u);  /* HID class */
            CHECK(cfg[off + 6u] == 0x00u);  /* Boot degil: SubClass=0 */
            CHECK(cfg[off + 7u] == 0x00u);  /* Protocol=0 */
            CHECK(cfg[off + 8u] == expected_if_str[if_num]);

            cur_if = (int)if_num;
            seen_if++;
        } else if (btype == USB_DT_HID) {
            const uint8_t *hid_lookup = NULL;
            uint16_t hid_len = 0u;

            CHECK(blen == 9u);
            CHECK(cur_if >= 0 && (unsigned)cur_if == seen_hid);
            CHECK(off == expected_hid_off[seen_hid]);
            CHECK(read_u16_le(cfg + off + 2u) == 0x0111u); /* bcdHID = 1.11 */
            CHECK(cfg[off + 4u] == 0x00u);                 /* bCountryCode */
            CHECK(cfg[off + 5u] == 0x01u);                 /* bNumDescriptors */
            CHECK(cfg[off + 6u] == USB_DT_HID_REPORT);
            CHECK(read_u16_le(cfg + off + 7u) == expected_rdesc_len[seen_hid]);

            /* USB_DT_HID sorgusunun Config icindeki ilgili 9 baytla birebir eslesmesi */
            CHECK(usb_hid_desc_lookup(USB_DT_HID, 0u, (uint16_t)seen_hid, high_speed,
                                      &hid_lookup, &hid_len));
            CHECK(hid_len == 9u);
            CHECK(memcmp(hid_lookup, cfg + off, 9u) == 0);

            seen_hid++;
        } else if (btype == USB_DT_ENDPOINT) {
            CHECK(blen == 7u);
            CHECK(seen_ep < 5u);
            if (seen_ep < 5u) {
                CHECK(cfg[off + 2u] == expected_ep_addr[seen_ep]);
                CHECK(cfg[off + 3u] == 0x03u); /* Interrupt */
                CHECK(read_u16_le(cfg + off + 4u) == expected_ep_mps[seen_ep]);
                CHECK(cfg[off + 6u] == 1u);    /* bInterval = 1 */
            }
            seen_ep++;
        } else {
            CHECK(0 && "Beklenmeyen alt tanimlayici tipi");
        }

        off = (uint16_t)(off + blen);
    }

    CHECK(off == cfg_len);
    CHECK(seen_if == 4u);
    CHECK(seen_hid == 4u);
    CHECK(seen_ep == 5u);
}

static void test_config_and_other_speed(void)
{
    const uint8_t *cfg_hs = NULL;
    const uint8_t *cfg_fs = NULL;
    const uint8_t *osc_when_hs = NULL;
    const uint8_t *osc_when_fs = NULL;
    uint16_t len_hs = 0u;
    uint16_t len_fs = 0u;
    uint16_t len_osc_hs = 0u;
    uint16_t len_osc_fs = 0u;

    walk_and_verify_config(true);
    walk_and_verify_config(false);

    CHECK(usb_hid_desc_lookup(USB_DT_CONFIG, 0u, 0u, true, &cfg_hs, &len_hs));
    CHECK(usb_hid_desc_lookup(USB_DT_CONFIG, 0u, 0u, false, &cfg_fs, &len_fs));
    CHECK(usb_hid_desc_lookup(USB_DT_OTHER_SPEED_CONFIG, 0u, 0u, true, &osc_when_hs, &len_osc_hs));
    CHECK(usb_hid_desc_lookup(USB_DT_OTHER_SPEED_CONFIG, 0u, 0u, false, &osc_when_fs, &len_osc_fs));

    CHECK(len_hs == 116u && len_fs == 116u);
    CHECK(len_osc_hs == 116u && len_osc_fs == 116u);

    /* HS modundayken OTHER_SPEED FS config govdesiyle eslesir (byte 1 = 0x07) */
    CHECK(osc_when_hs[0] == 9u);
    CHECK(osc_when_hs[1] == 0x07u);
    CHECK(memcmp(osc_when_hs + 2u, cfg_fs + 2u, 114u) == 0);

    /* FS modundayken OTHER_SPEED HS config govdesiyle eslesir (byte 1 = 0x07) */
    CHECK(osc_when_fs[0] == 9u);
    CHECK(osc_when_fs[1] == 0x07u);
    CHECK(memcmp(osc_when_fs + 2u, cfg_hs + 2u, 114u) == 0);
}

static void test_hid_reports(void)
{
    const uint8_t *expected_ptrs[USB_HID_NUM_INTERFACES] = {
        proto_hid_keyboard_descriptor,
        proto_hid_consumer_descriptor,
        proto_hid_gamepad_descriptor,
        proto_hid_vendor_descriptor
    };
    const uint16_t expected_lens[USB_HID_NUM_INTERFACES] = {
        (uint16_t)sizeof(proto_hid_keyboard_descriptor),
        (uint16_t)sizeof(proto_hid_consumer_descriptor),
        (uint16_t)sizeof(proto_hid_gamepad_descriptor),
        (uint16_t)sizeof(proto_hid_vendor_descriptor)
    };
    const uint16_t expected_report_sizes[USB_HID_NUM_INTERFACES] = {
        16u, 2u, 8u, 64u
    };
    uint8_t iface;

    for (iface = 0u; iface < USB_HID_NUM_INTERFACES; iface++) {
        const uint8_t *p1 = NULL;
        const uint8_t *p2 = NULL;
        uint16_t l1 = 0u;
        uint16_t l2 = 0u;

        CHECK(usb_hid_desc_lookup(USB_DT_HID_REPORT, 0u, iface, true, &p1, &l1));
        CHECK(usb_hid_desc_get_report(iface, &p2, &l2));
        CHECK(l1 == expected_lens[iface]);
        CHECK(l2 == expected_lens[iface]);
        CHECK(memcmp(p1, expected_ptrs[iface], expected_lens[iface]) == 0);
        CHECK(memcmp(p2, expected_ptrs[iface], expected_lens[iface]) == 0);
        CHECK(usb_hid_desc_report_size(iface) == expected_report_sizes[iface]);
    }
}

static void test_strings(void)
{
    uint8_t idx;

    for (idx = 0u; idx < USB_STR_COUNT; idx++) {
        const uint8_t *p = NULL;
        uint16_t len = 0u;

        CHECK(usb_hid_desc_lookup(USB_DT_STRING, idx, 0u, true, &p, &len));
        CHECK(p != NULL);
        CHECK(len == p[0]);
        CHECK(len >= 4u);
        CHECK((len % 2u) == 0u);
        CHECK(p[1] == USB_DT_STRING);

        if (idx == 0u) {
            CHECK(len == 4u);
            CHECK(read_u16_le(p + 2u) == 0x0409u);
        } else {
            uint16_t off;
            for (off = 2u; off < len; off += 2u) {
                CHECK(p[off] >= 0x20u && p[off] <= 0x7Eu);
                CHECK(p[off + 1u] == 0x00u);
            }
        }
    }
}

static void test_invalid_inputs(void)
{
    const uint8_t *ptr = NULL;
    uint16_t len = 0u;

    /* NULL cikis isaretcileri */
    CHECK(!usb_hid_desc_lookup(USB_DT_DEVICE, 0u, 0u, true, NULL, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_DEVICE, 0u, 0u, true, &ptr, NULL));
    CHECK(!usb_hid_desc_get_report(0u, NULL, &len));
    CHECK(!usb_hid_desc_get_report(0u, &ptr, NULL));

    /* Gecersiz tipler */
    CHECK(!usb_hid_desc_lookup(0x00u, 0u, 0u, true, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(0xFFu, 0u, 0u, false, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_INTERFACE, 0u, 0u, true, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_ENDPOINT, 0u, 0u, true, &ptr, &len));

    /* Gecersiz indeksler */
    CHECK(!usb_hid_desc_lookup(USB_DT_DEVICE, 1u, 0u, true, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_CONFIG, 1u, 0u, true, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_DEVICE_QUALIFIER, 1u, 0u, true, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_OTHER_SPEED_CONFIG, 1u, 0u, true, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_HID, 1u, 0u, true, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_HID_REPORT, 1u, 0u, true, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_STRING, USB_STR_COUNT, 0u, true, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_STRING, 255u, 0u, true, &ptr, &len));

    /* Gecersiz arayuz numaralari (windex >= 4) */
    CHECK(!usb_hid_desc_lookup(USB_DT_HID, 0u, 4u, true, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_HID, 0u, 0xFFFFu, false, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_HID_REPORT, 0u, 4u, true, &ptr, &len));
    CHECK(!usb_hid_desc_lookup(USB_DT_HID_REPORT, 0u, 10u, false, &ptr, &len));
    CHECK(!usb_hid_desc_get_report(4u, &ptr, &len));
    CHECK(!usb_hid_desc_get_report(255u, &ptr, &len));
    CHECK(usb_hid_desc_report_size(4u) == 0u);
    CHECK(usb_hid_desc_report_size(255u) == 0u);
}

int main(void)
{
    test_device_and_qualifier();
    test_config_and_other_speed();
    test_hid_reports();
    test_strings();
    test_invalid_inputs();

    if (g_failures != 0) {
        fprintf(stderr, "test_usb_hid_desc: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_usb_hid_desc: ALL PASSED\n");
    return 0;
}
