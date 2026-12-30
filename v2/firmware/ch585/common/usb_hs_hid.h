#ifndef KLAVYE_USB_HS_HID_H
#define KLAVYE_USB_HS_HID_H

#include <stdbool.h>
#include <stdint.h>
#include "hid_descriptors.h"

/*
 * Adim 14: CH585M USB 2.0 HS/FS Bilesik HID Aygit Surucusu (PB12=U2D-, PB13=U2D+).
 *
 * 4 bagimsiz HID arayuzu (Report ID yok):
 *   IF 0 (EP1 IN,  16 B): NKRO Klavye   (latest-wins, 8 kHz hazir)
 *   IF 1 (EP2 IN,   2 B): Consumer      (latest-wins)
 *   IF 2 (EP3 IN,   8 B): Gamepad       (latest-wins, 8 kHz hazir)
 *   IF 3 (EP4 IN/OUT, 64 B): Vendor/Raw HID (FIFO halka kuyrugu)
 *
 * Not: USB FS (PB10/PB11) ASLA acilmaz (PB10 Neopixel, PB11 bos/Rev 2.2 ICHG_B).
 */

typedef struct {
    bool     started;
    bool     configured;
    bool     high_speed;
    bool     suspended;
    bool     remote_wakeup_en;
    uint8_t  kbd_leds;
    uint32_t config_epoch;
    uint32_t bus_reset_count;
    uint32_t vendor_tx_dropped;
    uint32_t vendor_rx_dropped;
} usb_hs_hid_status_t;

/* USBHS PHY/PLL ve PB12/PB13 pinlerini acar, endpointleri kurar, USB2 IRQ'yu etkinlestirir. */
void usb_hs_hid_init(void);

/* USBHS cevre birimini, PB12/PB13 pinlerini ve PHY PLL'i guvenle kapatir (pilde tasarruf). */
void usb_hs_hid_deinit(void);

bool usb_hs_hid_is_started(void);
bool usb_hs_hid_is_configured(void);
bool usb_hs_hid_is_high_speed(void);
bool usb_hs_hid_is_suspended(void);
uint32_t usb_hs_hid_config_epoch(void);
uint8_t usb_hs_hid_get_kbd_leds(void);
void usb_hs_hid_get_status(usb_hs_hid_status_t *out);

/* Remote Wakeup izni varsa ve askidaysa hosta uyanma sinyali gonderir. */
bool usb_hs_hid_send_remote_wakeup(void);

/*
 * Rapor gonderimleri (non-blocking, 8 kHz uyumlu):
 *  - Keyboard / Consumer / Gamepad: latest-wins; EP mesgulse son durum saklanip
 *    ISR transfer bitiminde hemen sonraki 125 us mikrocercevede gonderilir.
 *  - Vendor: 64 B sirali FIFO kuyrugu; yer yoksa false doner (bloklamaz).
 */
bool usb_hs_hid_send_keyboard(const uint8_t report[PROTO_HID_KEYBOARD_SIZE]);
bool usb_hs_hid_send_consumer(const uint8_t report[PROTO_HID_CONSUMER_SIZE]);
bool usb_hs_hid_send_gamepad(const uint8_t report[PROTO_HID_GAMEPAD_SIZE]);
bool usb_hs_hid_send_vendor(const uint8_t pkt[PROTO_HID_VENDOR_SIZE]);

/* Vendor IN kuyrugundaki bos yuva sayisi (parcali metin gonderimi oncesi kontrol). */
unsigned usb_hs_hid_vendor_tx_free(void);

/* Vendor OUT (EP4 OUT veya EP0 SET_REPORT) kuyrugundan bir 64 B paket ceker. */
bool usb_hs_hid_recv_vendor(uint8_t out[PROTO_HID_VENDOR_SIZE]);

#endif /* KLAVYE_USB_HS_HID_H */
