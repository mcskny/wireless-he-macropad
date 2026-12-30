#ifndef MACROPAD_USB_HID_DESC_H
#define MACROPAD_USB_HID_DESC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hid_descriptors.h"

/*
 * Macropad v2 USB 2.0 HS/FS Bilesik HID Tanimlayicilari (Adim 14, ortak/tasinabilir).
 *
 * 4 bagimsiz HID arayuzu (Report ID yok — protocol/hid_descriptors.h + SPEC.md):
 *   IF 0 : NKRO Klavye (16 B)          -> EP1 IN  (0x81), wMaxPacketSize=16
 *   IF 1 : Consumer Control (2 B)      -> EP2 IN  (0x82), wMaxPacketSize=2
 *   IF 2 : Gamepad (8 B)               -> EP3 IN  (0x83), wMaxPacketSize=8
 *   IF 3 : Vendor / Raw HID (64 B)     -> EP4 IN  (0x84) + EP4 OUT (0x04), wMaxPacketSize=64
 *
 * HS modunda bInterval=1 (125 us = 8 kHz hazir); FS modunda bInterval=1 (1 ms = 1 kHz).
 * Boot klavye degildir (bInterfaceSubClass=0, bInterfaceProtocol=0).
 */

/* Gelistirme VID/PID (resmi USB-IF/pid.codes tahsisi henuz alinmadi — dogrulanmadi).
 * board_config.h veya derleme bayragi ile degistirilebilir. */
#ifndef USB_HID_VID
#define USB_HID_VID                     0x1A86u
#endif
#ifndef USB_HID_PID_KEYBOARD
#define USB_HID_PID_KEYBOARD            0xFE10u
#endif
#ifndef USB_HID_PID_DONGLE
#define USB_HID_PID_DONGLE              0xFE11u
#endif
#ifdef BOARD_IS_DONGLE
#define USB_HID_PID_ACTIVE              USB_HID_PID_DONGLE
#else
#define USB_HID_PID_ACTIVE              USB_HID_PID_KEYBOARD
#endif
#ifndef USB_HID_BCD_DEVICE
#define USB_HID_BCD_DEVICE              0x0200u /* v2.00 */
#endif

/* Arayuz numaralari */
#define USB_HID_IF_KEYBOARD             0u
#define USB_HID_IF_CONSUMER             1u
#define USB_HID_IF_GAMEPAD              2u
#define USB_HID_IF_VENDOR               3u
#define USB_HID_NUM_INTERFACES          4u

/* Endpoint numaralari ve adresleri (CH585 USBHS: EP0..EP7) */
#define USB_HID_EP_KBD_NUM              1u
#define USB_HID_EP_CON_NUM              2u
#define USB_HID_EP_GP_NUM               3u
#define USB_HID_EP_VEN_NUM              4u

#define USB_HID_EP_KBD_IN               0x81u
#define USB_HID_EP_CON_IN               0x82u
#define USB_HID_EP_GP_IN                0x83u
#define USB_HID_EP_VEN_IN               0x84u
#define USB_HID_EP_VEN_OUT              0x04u

/* Endpoint paket boyutlari */
#define USB_HID_EP0_MAX_PACKET          64u
#define USB_HID_EP_KBD_SIZE             PROTO_HID_KEYBOARD_SIZE /* 16 */
#define USB_HID_EP_CON_SIZE             PROTO_HID_CONSUMER_SIZE /* 2  */
#define USB_HID_EP_GP_SIZE              PROTO_HID_GAMEPAD_SIZE  /* 8  */
#define USB_HID_EP_VEN_SIZE             PROTO_HID_VENDOR_SIZE   /* 64 */

/* Polling araligi: HS'de 2^(1-1)*125 us = 125 us (8 kHz); FS'de 1 ms (1 kHz) */
#define USB_HID_HS_BINTERVAL            1u
#define USB_HID_FS_BINTERVAL            1u

/* Konfigurasyon tanimlayicisi toplam boyutu: 9 + 25 + 25 + 25 + 32 = 116 B */
#define USB_HID_CONFIG_TOTAL_LEN        116u

/* Konfigurasyon icindeki HID tanimlayicisi (9 B) ofsetleri */
#define USB_HID_DESC_OFF_KEYBOARD       18u
#define USB_HID_DESC_OFF_CONSUMER       43u
#define USB_HID_DESC_OFF_GAMEPAD        68u
#define USB_HID_DESC_OFF_VENDOR         93u
#define USB_HID_DESC_LEN                9u

/* USB bmAttributes: Bus Powered (bit 7) + Remote Wakeup (bit 5) */
#define USB_HID_CFG_ATTR_REMOTE_WAKEUP  0x20u
#define USB_HID_CFG_BM_ATTRIBUTES       (0x80u | USB_HID_CFG_ATTR_REMOTE_WAKEUP)
#define USB_HID_CFG_MAX_POWER_500MA     0xFAu   /* 250 * 2 mA = 500 mA */

/* String tanimlayici indeksleri */
#define USB_STR_IDX_LANG                0u
#define USB_STR_IDX_MANU                1u
#define USB_STR_IDX_PROD                2u
#define USB_STR_IDX_SERIAL              3u
#define USB_STR_IDX_IF_KBD              4u
#define USB_STR_IDX_IF_CON              5u
#define USB_STR_IDX_IF_GP               6u
#define USB_STR_IDX_IF_VEN              7u
#define USB_STR_COUNT                   8u

/* USB tanimlayici tipleri (standart + HID) */
#define USB_DT_DEVICE                   0x01u
#define USB_DT_CONFIG                   0x02u
#define USB_DT_STRING                   0x03u
#define USB_DT_INTERFACE                0x04u
#define USB_DT_ENDPOINT                 0x05u
#define USB_DT_DEVICE_QUALIFIER         0x06u
#define USB_DT_OTHER_SPEED_CONFIG       0x07u
#define USB_DT_HID                      0x21u
#define USB_DT_HID_REPORT               0x22u

/*
 * GET_DESCRIPTOR istegi icin uygun tanimlayici isaretcisini ve uzunlugunu dondurur.
 *
 * desc_type  : wValue ust bayti (USB_DT_*)
 * desc_index : wValue alt bayti (string indeksi vb.)
 * windex     : SETUP wIndex (HID/REPORT isteklerinde arayuz numarasi 0..3)
 * high_speed : true ise cihaz su an HS modunda, false ise FS modunda
 *
 * Donus: gecerli tanimlayici bulunduysa true, aksi halde false (EP0 STALL).
 */
bool usb_hid_desc_lookup(uint8_t desc_type,
                         uint8_t desc_index,
                         uint16_t windex,
                         bool high_speed,
                         const uint8_t **out_ptr,
                         uint16_t *out_len);

/* Report descriptor'a dogrudan erisim (arayuz 0..3). */
bool usb_hid_desc_get_report(uint8_t iface, const uint8_t **out_ptr, uint16_t *out_len);

/* Arayuz numarasi icin rapor boyutunu (bayt) dondurur; gecersizse 0. */
uint16_t usb_hid_desc_report_size(uint8_t iface);

#endif /* MACROPAD_USB_HID_DESC_H */
