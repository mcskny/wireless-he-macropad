#include "hid_nkro.h"
#include <string.h>

bool hid_nkro_pack_keyboard(const hall_report *in, uint8_t out[PROTO_HID_KEYBOARD_SIZE])
{
    unsigned i;

    if (!in || !out) {
        return false;
    }

    memset(out, 0, PROTO_HID_KEYBOARD_SIZE);
    out[0] = in->modifiers;

    /*
     * hall_report.nkro[i] bit k -> HID usage (i*8 + k + 4).
     * out[1 + byte] bit b       -> HID usage (byte*8 + b).
     *
     * i = 0..12 icin:
     *   alt 4 bit (k=0..3) -> out[1 + i]     ust 4 bit (bit 4..7)
     *   ust 4 bit (k=4..7) -> out[1 + i + 1] alt 4 bit (bit 0..3)
     * i = 12 icin out[13] ve out[14] yazilir (PROTO_HID_KEYBOARD_SIZE = 16 -> gecerli).
     * Usage 0x00..0x03 (out[1] bit 0..3) her zaman 0 kalir.
     */
    for (i = 0; i < HALL_NKRO_BYTES; i++) {
        uint8_t v = in->nkro[i];
        out[1u + i] |= (uint8_t)(v << 4);
        out[2u + i] |= (uint8_t)(v >> 4);
    }

    /* Usage 0x65 ustundeki tanimsiz hall_core bitlerini (varsa) maskele:
     * usage 0x65 = bayt 13 (1 + 12), bit 5 -> mask 0x3F.
     * bayt 14..15 (usage 0x68..0x77) hall_core tarafindan uretilmez, sifir kalir. */
    out[13] &= 0x3Fu;
    out[14] = 0u;
    out[15] = 0u;

    return true;
}

bool hid_nkro_pack_consumer(const hall_report *in, uint8_t out[PROTO_HID_CONSUMER_SIZE])
{
    if (!in || !out) {
        return false;
    }
    out[0] = (uint8_t)(in->consumer & 0xFFu);
    out[1] = (uint8_t)((in->consumer >> 8) & 0xFFu);
    return true;
}

bool hid_nkro_pack_gamepad(const hall_report *in, uint16_t buttons,
                           uint8_t out[PROTO_HID_GAMEPAD_SIZE])
{
    if (!in || !out) {
        return false;
    }

    /* 0..255 -> 0..127 (int8_t pozitif aralik; -128 ayrilmis) */
    out[0] = (uint8_t)(in->axes[0] >> 1); /* X  */
    out[1] = (uint8_t)(in->axes[1] >> 1); /* Y  */
    out[2] = (uint8_t)(in->axes[2] >> 1); /* Z  */
    out[3] = 0u;                          /* Rx */
    out[4] = 0u;                          /* Ry */
    out[5] = (uint8_t)(in->axes[3] >> 1); /* Rz */
    out[6] = (uint8_t)(buttons & 0xFFu);
    out[7] = (uint8_t)((buttons >> 8) & 0xFFu);

    return true;
}

bool hid_nkro_keyboard_has_usage(const uint8_t report[PROTO_HID_KEYBOARD_SIZE], uint8_t usage)
{
    if (!report) {
        return false;
    }
    if (usage >= 0xE0u && usage <= 0xE7u) {
        return ((report[0] >> (usage - 0xE0u)) & 1u) != 0u;
    }
    if (usage <= 0x77u) {
        return ((report[1u + (usage >> 3)] >> (usage & 7u)) & 1u) != 0u;
    }
    return false;
}

unsigned hid_nkro_keyboard_count(const uint8_t report[PROTO_HID_KEYBOARD_SIZE])
{
    unsigned i, count = 0;

    if (!report) {
        return 0u;
    }
    for (i = 1u; i < PROTO_HID_KEYBOARD_SIZE; i++) {
        uint8_t v = report[i];
        while (v) {
            v &= (uint8_t)(v - 1u);
            count++;
        }
    }
    return count;
}
