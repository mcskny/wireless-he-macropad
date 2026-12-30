#ifndef MACROPAD_HID_NKRO_H
#define MACROPAD_HID_NKRO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hall_core.h"
#include "hid_descriptors.h"

/*
 * hall_core -> protocol HID rapor donusturucu (Adim 2 eksigi).
 *
 * hall_report.nkro[13] icinde bit 0 = HID usage 0x04 ('a') iken,
 * proto_hid_keyboard_descriptor (16 bayt) su duzendedir:
 *   bayt 0     : modifiers (0xE0..0xE7, 8 bit)
 *   bayt 1..15 : usage 0x00..0x77 bit haritasi (120 bit; bit 0 = 0x00)
 * Dolayisiyla nkro bitleri tam 4 bit sola kaydirilir; usage 0x00..0x03 sifir kalir.
 */

/* 16 baytlik protokol klavye NKRO raporunu uretir. */
bool hid_nkro_pack_keyboard(const hall_report *in, uint8_t out[PROTO_HID_KEYBOARD_SIZE]);

/* 2 baytlik Consumer Control raporunu uretir (little-endian). */
bool hid_nkro_pack_consumer(const hall_report *in, uint8_t out[PROTO_HID_CONSUMER_SIZE]);

/*
 * 8 baytlik Gamepad raporunu uretir:
 *   bayt 0..5 : X, Y, Z, Rx, Ry, Rz (int8_t, -127..127)
 *   bayt 6..7 : 16 buton maskesi (little-endian)
 * hall_report.axes[0..3] (0..255) -> X, Y, Z, Rz olarak 0..127 olceklenir; Rx=0, Ry=0.
 */
bool hid_nkro_pack_gamepad(const hall_report *in, uint16_t buttons,
                           uint8_t out[PROTO_HID_GAMEPAD_SIZE]);

/* Klavye raporunda tek bir HID usage bitini (0x04..0x77 veya 0xE0..0xE7) sorgular. */
bool hid_nkro_keyboard_has_usage(const uint8_t report[PROTO_HID_KEYBOARD_SIZE], uint8_t usage);

/* Klavye raporundaki aktif tus (usage 0x04..0x77) sayisini dondurur. */
unsigned hid_nkro_keyboard_count(const uint8_t report[PROTO_HID_KEYBOARD_SIZE]);

#endif /* MACROPAD_HID_NKRO_H */
