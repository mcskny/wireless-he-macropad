#include "hid_nkro.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

static void test_keyboard_all_usages(void)
{
    uint8_t u;
    for (u = 0x04u; u <= 0x65u; u++) {
        hall_report in;
        uint8_t out[PROTO_HID_KEYBOARD_SIZE];
        unsigned bit = (unsigned)(u - 4u);
        unsigned expected_byte = 1u + (u >> 3);
        uint8_t expected_mask = (uint8_t)(1u << (u & 7u));
        unsigned b;

        memset(&in, 0, sizeof(in));
        memset(out, 0xAA, sizeof(out));
        in.nkro[bit >> 3] = (uint8_t)(1u << (bit & 7u));

        CHECK(hid_nkro_pack_keyboard(&in, out));
        CHECK(out[0] == 0u);
        CHECK((out[1] & 0x0Fu) == 0u); /* usage 0x00..0x03 daima 0 */
        CHECK(out[14] == 0u);
        CHECK(out[15] == 0u);

        for (b = 1u; b < PROTO_HID_KEYBOARD_SIZE; b++) {
            if (b == expected_byte) {
                CHECK(out[b] == expected_mask);
            } else {
                CHECK(out[b] == 0u);
            }
        }

        CHECK(hid_nkro_keyboard_has_usage(out, u));
        CHECK(!hid_nkro_keyboard_has_usage(out, 0x00u));
        CHECK(!hid_nkro_keyboard_has_usage(out, 0x03u));
        CHECK(hid_nkro_keyboard_count(out) == 1u);
    }

    /* Sinir ve maskeleme kontrolu:
     * usage 0x04 -> out[1] bit 4 (0x10)
     * usage 0x65 -> out[13] bit 5 (0x20)
     * in.nkro[12] icindeki tanimsiz ust bitler (0xC0) maskelenmeli, out[14..15] == 0. */
    {
        hall_report in;
        uint8_t out[PROTO_HID_KEYBOARD_SIZE];
        memset(&in, 0, sizeof(in));
        in.nkro[0] = 0x01u;
        in.nkro[12] = 0xFFu;
        CHECK(hid_nkro_pack_keyboard(&in, out));
        CHECK(out[1] == 0x10u);
        CHECK(out[13] == 0x30u);
        CHECK(out[14] == 0u);
        CHECK(out[15] == 0u);
    }

    /* Tum 98 tus (0x04..0x65) ayni anda basili */
    {
        hall_report in;
        uint8_t out[PROTO_HID_KEYBOARD_SIZE];
        unsigned i;
        memset(&in, 0, sizeof(in));
        for (i = 0u; i < HALL_NKRO_BYTES; i++) {
            in.nkro[i] = 0xFFu;
        }
        CHECK(hid_nkro_pack_keyboard(&in, out));
        CHECK(out[1] == 0xF0u);
        for (i = 2u; i <= 12u; i++) {
            CHECK(out[i] == 0xFFu);
        }
        CHECK(out[13] == 0x3Fu);
        CHECK(out[14] == 0u);
        CHECK(out[15] == 0u);
        CHECK(hid_nkro_keyboard_count(out) == (0x65u - 0x04u + 1u));
    }
}

static void test_modifiers_and_queries(void)
{
    unsigned bit;
    for (bit = 0u; bit < 8u; bit++) {
        hall_report in;
        uint8_t out[PROTO_HID_KEYBOARD_SIZE];
        unsigned j;
        memset(&in, 0, sizeof(in));
        in.modifiers = (uint8_t)(1u << bit);
        CHECK(hid_nkro_pack_keyboard(&in, out));
        CHECK(out[0] == (uint8_t)(1u << bit));
        CHECK(hid_nkro_keyboard_count(out) == 0u);

        for (j = 0u; j < 8u; j++) {
            bool expect = (j == bit);
            CHECK(hid_nkro_keyboard_has_usage(out, (uint8_t)(0xE0u + j)) == expect);
        }
        CHECK(!hid_nkro_keyboard_has_usage(out, 0xDFu));
        CHECK(!hid_nkro_keyboard_has_usage(out, 0xE8u));
        CHECK(!hid_nkro_keyboard_has_usage(out, 0x78u));
    }
}

static void test_consumer_and_gamepad(void)
{
    hall_report in;
    uint8_t con[PROTO_HID_CONSUMER_SIZE];
    uint8_t gp[PROTO_HID_GAMEPAD_SIZE];

    memset(&in, 0, sizeof(in));
    in.consumer = 0x03CDu;
    CHECK(hid_nkro_pack_consumer(&in, con));
    CHECK(con[0] == 0xCDu);
    CHECK(con[1] == 0x03u);

    in.consumer = 0x0000u;
    CHECK(hid_nkro_pack_consumer(&in, con));
    CHECK(con[0] == 0x00u && con[1] == 0x00u);

    in.axes[0] = 0u;
    in.axes[1] = 1u;
    in.axes[2] = 128u;
    in.axes[3] = 255u;
    memset(gp, 0x55, sizeof(gp));
    CHECK(hid_nkro_pack_gamepad(&in, 0xA53Cu, gp));
    CHECK(gp[0] == 0u);
    CHECK(gp[1] == 0u);
    CHECK(gp[2] == 64u);
    CHECK(gp[3] == 0u);   /* Rx */
    CHECK(gp[4] == 0u);   /* Ry */
    CHECK(gp[5] == 127u); /* Rz */
    CHECK(gp[6] == 0x3Cu);
    CHECK(gp[7] == 0xA5u);

    in.axes[0] = 2u;
    in.axes[1] = 127u;
    in.axes[2] = 254u;
    in.axes[3] = 200u;
    CHECK(hid_nkro_pack_gamepad(&in, 0xFFFFu, gp));
    CHECK(gp[0] == 1u);
    CHECK(gp[1] == 63u);
    CHECK(gp[2] == 127u);
    CHECK(gp[5] == 100u);
    CHECK(gp[6] == 0xFFu);
    CHECK(gp[7] == 0xFFu);
}

static void test_null_pointers(void)
{
    hall_report in;
    uint8_t kbd[PROTO_HID_KEYBOARD_SIZE];
    uint8_t con[PROTO_HID_CONSUMER_SIZE];
    uint8_t gp[PROTO_HID_GAMEPAD_SIZE];

    memset(&in, 0, sizeof(in));
    CHECK(!hid_nkro_pack_keyboard(NULL, kbd));
    CHECK(!hid_nkro_pack_keyboard(&in, NULL));
    CHECK(!hid_nkro_pack_consumer(NULL, con));
    CHECK(!hid_nkro_pack_consumer(&in, NULL));
    CHECK(!hid_nkro_pack_gamepad(NULL, 0u, gp));
    CHECK(!hid_nkro_pack_gamepad(&in, 0u, NULL));
    CHECK(!hid_nkro_keyboard_has_usage(NULL, 0x04u));
    CHECK(hid_nkro_keyboard_count(NULL) == 0u);
}

int main(void)
{
    test_keyboard_all_usages();
    test_modifiers_and_queries();
    test_consumer_and_gamepad();
    test_null_pointers();

    if (g_failures != 0) {
        fprintf(stderr, "test_hid_nkro: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_hid_nkro: ALL PASSED\n");
    return 0;
}
