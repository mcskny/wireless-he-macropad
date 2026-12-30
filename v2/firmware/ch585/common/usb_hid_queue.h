#ifndef MACROPAD_USB_HID_QUEUE_H
#define MACROPAD_USB_HID_QUEUE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hid_descriptors.h"

/*
 * 8 kHz'e hazir HID rapor kuyruk motoru (tasinabilir saf C99; klavye + dongle ortak).
 *
 * - Klavye (16 B), Consumer (2 B), Gamepad (8 B): "latest-wins" (en guncel durum kazanir)
 *   tek derinlikli bekleyen tampon. Endpoint mesgulken yeni durum gelirse ustune yazilir;
 *   ISR transfer bitiminde bekleyen son durumu aninda sonraki 125 us mikrocerceveye surer.
 * - Vendor IN (64 B): sirali FIFO halka kuyrugu (parcali telemetri ve komut yanitlari icin).
 * - Vendor OUT (64 B): sirali FIFO halka kuyrugu (Studio komutlari icin, NAK akis kontrollu).
 *
 * Eszamanlilik kurali: tum fonksiyonlar cagiran tarafindan ilgili USB IRQ'su maskelenmis
 * kritik bolge icinde (veya ISR icinde) cagirilmalidir.
 */

#define USB_HID_VENDOR_TX_SLOTS         8u
#define USB_HID_VENDOR_RX_SLOTS         4u

typedef enum {
    USB_HID_CH_KEYBOARD = 0,
    USB_HID_CH_CONSUMER = 1,
    USB_HID_CH_GAMEPAD  = 2,
    USB_HID_CH_COUNT    = 3
} usb_hid_latest_ch_t;

typedef struct {
    /* Latest-wins kanallari (EP1/2/3 IN) */
    uint8_t  kbd_pending[PROTO_HID_KEYBOARD_SIZE];
    uint8_t  con_pending[PROTO_HID_CONSUMER_SIZE];
    uint8_t  gp_pending[PROTO_HID_GAMEPAD_SIZE];
    uint8_t  kbd_last[PROTO_HID_KEYBOARD_SIZE];
    uint8_t  con_last[PROTO_HID_CONSUMER_SIZE];
    uint8_t  gp_last[PROTO_HID_GAMEPAD_SIZE];
    uint8_t  pending_mask;  /* bit 0..2: bekleyen yeni rapor var */
    uint8_t  busy_mask;     /* bit 0..2: EP IN transferi suruyor */

    /* Vendor IN halka kuyrugu (EP4 IN) */
    uint8_t  ven_tx_buf[USB_HID_VENDOR_TX_SLOTS][PROTO_HID_VENDOR_SIZE];
    uint8_t  ven_tx_last[PROTO_HID_VENDOR_SIZE];
    uint8_t  ven_tx_head;
    uint8_t  ven_tx_tail;
    uint8_t  ven_tx_count;
    bool     ven_tx_busy;
    uint32_t ven_tx_dropped;

    /* Vendor OUT halka kuyrugu (EP4 OUT / SET_REPORT) */
    uint8_t  ven_rx_buf[USB_HID_VENDOR_RX_SLOTS][PROTO_HID_VENDOR_SIZE];
    uint8_t  ven_rx_head;
    uint8_t  ven_rx_tail;
    uint8_t  ven_rx_count;
    uint32_t ven_rx_dropped;
} usb_hid_queue_t;

void usb_hid_queue_reset(usb_hid_queue_t *q);

/*
 * Latest-wins kanalina yeni rapor gonderir.
 * Kanal bosta ise hemen *out_start = true doner ve out_dma tamponuna kopyalar
 * (kanal busy isaretlenir). Mesgul ise pending tamponuna yazar (*out_start = false).
 */
bool usb_hid_queue_submit_latest(usb_hid_queue_t *q,
                                 usb_hid_latest_ch_t ch,
                                 const uint8_t *report,
                                 uint16_t len,
                                 uint8_t *out_dma,
                                 bool *out_start);

/*
 * Latest-wins kanali TX tamamlandiginda (ISR) cagirilir.
 * Bekleyen yeni rapor varsa out_dma'ya kopyalar, busy=true korur ve true doner.
 * Bekleyen yoksa busy=false yapar ve false doner.
 */
bool usb_hid_queue_on_latest_done(usb_hid_queue_t *q,
                                  usb_hid_latest_ch_t ch,
                                  uint8_t *out_dma,
                                  uint16_t *out_len);

/* GET_REPORT icin son gonderilen/bekleyen raporu kopyalar. */
bool usb_hid_queue_get_last(const usb_hid_queue_t *q,
                            uint8_t iface,
                            uint8_t *out_buf,
                            uint16_t *out_len);

/* Vendor IN: bosta ise hemen out_dma'ya kopyalar (*out_start = true); degilse kuyruga atar. */
bool usb_hid_queue_vendor_tx_push(usb_hid_queue_t *q,
                                  const uint8_t pkt[PROTO_HID_VENDOR_SIZE],
                                  uint8_t *out_dma,
                                  bool *out_start);

/* Vendor IN TX tamamlandiginda (ISR) cagirilir; kuyrukta sonraki paket varsa true doner. */
bool usb_hid_queue_vendor_tx_done(usb_hid_queue_t *q,
                                  uint8_t *out_dma);

/* Vendor OUT (ISR): gelen paketi kuyruga alir (len < 64 ise sifirla doldurur). */
bool usb_hid_queue_vendor_rx_push(usb_hid_queue_t *q,
                                  const uint8_t *pkt,
                                  uint16_t len);

/* Vendor OUT (ana dongu): kuyruktan bir 64 B paket ceker. */
bool usb_hid_queue_vendor_rx_pop(usb_hid_queue_t *q,
                                 uint8_t out[PROTO_HID_VENDOR_SIZE]);

/* Vendor OUT kuyrugunda yer var mi (EP4 RX ACK/NAK akis kontrolu icin). */
bool usb_hid_queue_vendor_rx_has_space(const usb_hid_queue_t *q);

/* Vendor IN kuyrugundaki bos yuva sayisi. */
unsigned usb_hid_queue_vendor_tx_free(const usb_hid_queue_t *q);

#endif /* MACROPAD_USB_HID_QUEUE_H */
