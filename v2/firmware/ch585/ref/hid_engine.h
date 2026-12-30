#pragma once
#include <stdbool.h>
#include <stdint.h>
#define WHE_HID_KEYS 12
#define WHE_HID_TIMEOUT_US 150000
#define WHE_HID_NKRO_MIN_USAGE 0x04u
#define WHE_HID_NKRO_MAX_USAGE 0x65u
#define WHE_HID_NKRO_USAGE_COUNT (WHE_HID_NKRO_MAX_USAGE - WHE_HID_NKRO_MIN_USAGE + 1u)
#define WHE_HID_NKRO_BYTES ((WHE_HID_NKRO_USAGE_COUNT + 7u) / 8u)
#define WHE_HID_NKRO_REPORT_LEN (1u + WHE_HID_NKRO_BYTES)

/* Report ID keyboard descriptor: 8 modifier bits (0xE0..0xE7),
   98 key bitmap bits (0x04..0x65), 6 constant padding bits = 14 bytes payload. */
#define WHE_HID_REPORT_DESC_NKRO_KEYBOARD(report_id) \
    0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, (report_id), \
    0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, \
    0x05, 0x07, 0x19, 0x04, 0x29, 0x65, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x62, 0x81, 0x02, \
    0x75, 0x06, 0x95, 0x01, 0x81, 0x03, 0xc0

typedef struct { uint16_t released,pressed; uint8_t usage,modifiers,point,hysteresis,usage2,modifiers2,point2; bool configured,active,active2; bool rapid; uint8_t rapid_press,rapid_release,rapid_min,rapid_max; float highest,lowest; } whe_hid_key_t;
typedef struct { whe_hid_key_t keys[WHE_HID_KEYS]; bool enabled; int64_t last_valid_us; bool has_sample; bool socd_enabled; uint8_t socd_a,socd_b; int8_t socd_last; } whe_hid_engine_t;
typedef struct { uint8_t modifier, keys[6], nkro[WHE_HID_NKRO_BYTES]; uint16_t consumer; } whe_hid_report_t;
void whe_hid_reset(whe_hid_engine_t *e);
bool whe_hid_set(whe_hid_engine_t *e,unsigned channel,unsigned released,unsigned pressed,unsigned usage,unsigned point,unsigned hysteresis);
bool whe_hid_set_full(whe_hid_engine_t *e,unsigned channel,unsigned released,unsigned pressed,unsigned usage,unsigned modifiers,unsigned point,unsigned hysteresis,unsigned usage2,unsigned modifiers2,unsigned point2);
bool whe_hid_enable(whe_hid_engine_t *e,bool on);
void whe_hid_sample(whe_hid_engine_t *e,const uint16_t values[WHE_HID_KEYS],int64_t now_us);
whe_hid_report_t whe_hid_report(whe_hid_engine_t *e,int64_t now_us,bool host_ready);
bool whe_hid_nkro_pressed(const whe_hid_report_t *r,unsigned usage);
void whe_hid_encode_nkro_keyboard(uint8_t modifier,const uint8_t nkro[WHE_HID_NKRO_BYTES],uint8_t out[WHE_HID_NKRO_REPORT_LEN]);
void whe_hid_encode_legacy_keys_to_nkro(uint8_t modifier,const uint8_t keys[6],uint8_t out[WHE_HID_NKRO_REPORT_LEN]);
