#ifndef MACROPAD_USB_VENDOR_PROTO_H
#define MACROPAD_USB_VENDOR_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hall_core.h"
#include "hid_descriptors.h"
#include "packet.h"

/*
 * Vendor / Raw HID (64 bayt, IF 3 / EP4 IN+OUT) paket bicimi ve Studio zemini.
 *
 * Tum paketler tam 64 bayttir (little-endian, bos alanlar 0):
 *   byte 0 : magic    = 0x57 ('W')
 *   byte 1 : version  = 0x01
 *   byte 2 : msg_type (USB_VMSG_*)
 *   byte 3 : seq / tag
 *   byte 4..63 : yuk (60 bayt)
 *
 * Desteklenen akis/komutlar:
 *   - USB_VMSG_TELEMETRY_BIN  (0x01): tek 64 B pakette tum 12 tus ADC + POS + VANA/VBAT + mask
 *   - USB_VMSG_TELEMETRY_TEXT (0x02): seri telemetri satirinin 58 B parcali birebir ASCII kopyasi
 *   - USB_VMSG_CMD_PING       (0x10) -> RSP_PONG       (0x90)
 *   - USB_VMSG_CMD_STREAM_CFG (0x11) -> RSP_STREAM_CFG (0x91)
 *   - USB_VMSG_CMD_GET_INFO   (0x12) -> RSP_INFO       (0x92)
 *   - USB_VMSG_CMD_SET_LAYER  (0x13) -> RSP_SET_LAYER  (0x93)
 *   - USB_VMSG_CMD_PROTO_CTRL (0x14) -> RSP_PROTO_CTRL (0x94)  (protocol/packet.h koprusu)
 *   - USB_VMSG_CMD_READ_PROFILE (0x15) -> RSP_READ_PROFILE (0x95) (772 B Hall profil geri okuma)
 */

#define USB_VENDOR_PKT_SIZE             PROTO_HID_VENDOR_SIZE /* 64 */
#define USB_VENDOR_MAGIC                0x57u                 /* 'W' */
#define USB_VENDOR_VERSION              0x01u
#define USB_VENDOR_TEXT_CHUNK_MAX       58u                   /* 64 - 6 B baslik */
#define USB_VENDOR_TEXT_FLAG_EOF        0x80u
#define USB_VENDOR_TEXT_LEN_MASK        0x3Fu

/* Mesaj tipleri (Cihaz -> Host: 0x01..0x0F akis, 0x90..0x9F yanit; Host -> Cihaz: 0x10..0x1F) */
#define USB_VMSG_TELEMETRY_BIN          0x01u
#define USB_VMSG_TELEMETRY_TEXT         0x02u

#define USB_VMSG_CMD_PING               0x10u
#define USB_VMSG_CMD_STREAM_CFG         0x11u
#define USB_VMSG_CMD_GET_INFO           0x12u
#define USB_VMSG_CMD_SET_LAYER          0x13u
#define USB_VMSG_CMD_PROTO_CTRL         0x14u
#define USB_VMSG_CMD_READ_PROFILE       0x15u

/* req[4]: 1 = host RGB frame, 0 = firmware effects; req[5..40]: RGB triples. */
#define USB_VMSG_CMD_SET_RGB_FRAME      0x17u
#define USB_VMSG_RSP_SET_RGB_FRAME      0x97u

#define USB_VMSG_RSP_PONG               0x90u
#define USB_VMSG_RSP_STREAM_CFG         0x91u
#define USB_VMSG_RSP_INFO               0x92u
#define USB_VMSG_RSP_SET_LAYER          0x93u
#define USB_VMSG_RSP_PROTO_CTRL         0x94u
#define USB_VMSG_RSP_READ_PROFILE       0x95u
#define USB_VMSG_RSP_ERROR              0xFFu

/* Hata kodlari */
#define USB_VERR_OK                     0x00u
#define USB_VERR_BAD_HEADER             0x01u
#define USB_VERR_UNKNOWN_CMD            0x02u
#define USB_VERR_BAD_ARG                0x03u
#define USB_VERR_UNSUPPORTED            0x04u

/* Telemetri akis bayraklari (bit maskesi) */
#define USB_VSTREAM_OFF                 0x00u
#define USB_VSTREAM_BIN                 0x01u
#define USB_VSTREAM_TEXT                0x02u
#define USB_VSTREAM_BOTH                (USB_VSTREAM_BIN | USB_VSTREAM_TEXT)

/* Ikili telemetri durum bayraklari */
#define USB_VFLAG_CHARGING              (1u << 0)
#define USB_VFLAG_VBUS_PRESENT          (1u << 1)
#define USB_VFLAG_USB_HIGH_SPEED        (1u << 2)
#define USB_VFLAG_STREAM_TEXT           (1u << 3)
#define USB_VFLAG_STREAM_BIN            (1u << 4)

typedef struct {
    uint8_t  seq;
    uint32_t time_ms;
    uint16_t vana_mv;
    uint16_t vbat_mv;
    uint16_t active_mask;
    uint8_t  flags;
    uint8_t  active_layer;
    uint16_t adc[HALL_KEYS];
    uint8_t  pos[HALL_KEYS];    /* 0..255 tus derinligi */
} usb_vendor_telem_bin_t;

typedef struct {
    uint8_t  stream_mask;       /* USB_VSTREAM_* */
    uint16_t period_ms;         /* 1..5000 ms */
    uint8_t  active_layer;      /* 0..3 */
    uint8_t  chip_id;
    uint8_t  hw_rev;            /* 0x21 = Rev 2.1 */
    uint32_t sysclk_hz;
    uint16_t scan_hz;
    bool     high_speed;
} usb_vendor_state_t;

typedef struct {
    bool (*on_set_layer)(uint8_t layer, void *ctx);
    bool (*on_proto_ctrl)(uint8_t type, uint16_t tx_id,
                          const uint8_t *data, uint8_t len,
                          uint8_t *out_status, void *ctx);
    bool (*on_read_profile)(uint16_t offset, uint8_t req_len,
                            uint8_t *out_buf, uint8_t *out_len,
                            uint16_t *out_total_len, void *ctx);
    void *ctx;
    void (*on_rgb_frame)(bool enabled, const uint8_t *rgb, void *ctx);
} usb_vendor_callbacks_t;

/* 64 B ikili telemetri paketini kodlar. */
bool usb_vendor_encode_telem_bin(const usb_vendor_telem_bin_t *in,
                                 uint8_t out[USB_VENDOR_PKT_SIZE]);

/* 64 B ikili telemetri paketini cozer. */
bool usb_vendor_decode_telem_bin(const uint8_t in[USB_VENDOR_PKT_SIZE],
                                 usb_vendor_telem_bin_t *out);

/*
 * Seri telemetri ASCII satirini 64 B'lik parcali Vendor paketlerine boler.
 * Her parca icin emit(pkt64, ctx) cagirilir; emit false donerse hemen durur.
 * Donus: gonderilen parca sayisi (hata veya 0 uzunlukta 0).
 */
size_t usb_vendor_emit_text_chunks(const char *text,
                                   size_t text_len,
                                   uint8_t seq,
                                   bool (*emit)(const uint8_t pkt[USB_VENDOR_PKT_SIZE], void *ctx),
                                   void *ctx);

/* Parcali ASCII telemetri alicisi (host/Studio tarafi + test dogrulamasi). */
typedef struct {
    uint8_t seq;
    uint8_t expected_chunk;
    bool    active;
    size_t  len;
} usb_vendor_text_rx_t;

void usb_vendor_text_rx_reset(usb_vendor_text_rx_t *rx);

/*
 * Tek bir 64 B TELEMETRY_TEXT paketini birlestirir.
 * Son parca (EOF) alindiginda *out_len toplam uzunlugu yazar ve true doner.
 */
bool usb_vendor_text_rx_feed(usb_vendor_text_rx_t *rx,
                             const uint8_t pkt[USB_VENDOR_PKT_SIZE],
                             char *out_buf,
                             size_t out_cap,
                             size_t *out_len);

/*
 * Hosttan gelen 64 B Vendor OUT / SET_REPORT paketini isler ve 64 B yanit uretir.
 * Donus: yanit gonderilecekse true (gecerli veya hata yaniti).
 */
bool usb_vendor_handle_command(usb_vendor_state_t *st,
                               const usb_vendor_callbacks_t *cb,
                               const uint8_t req[USB_VENDOR_PKT_SIZE],
                               uint8_t rsp[USB_VENDOR_PKT_SIZE]);

#endif /* MACROPAD_USB_VENDOR_PROTO_H */
