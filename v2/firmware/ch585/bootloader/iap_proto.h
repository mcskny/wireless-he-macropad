#ifndef MACROPAD_IAP_PROTO_H
#define MACROPAD_IAP_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * CH585M 8 KB USBHS IAP Bootloader Protokolu, Imaj Basligi ve DataFlash Durum Makinesi.
 *
 * Bellek Haritasi (Code Flash: 448 KB = 0x00000000 .. 0x0006FFFF):
 *   - 0x00000000 .. 0x00001FFF (8 KB)   : Bootloader (korunur; IAP yazamaz/silemez)
 *   - 0x00002000 .. 0x0006FFFF (440 KB) : Uygulama (APP) alani
 *       - 0x00002000 .. 0x0000203F (64 B): iap_img_hdr_t
 *       - 0x00002040 ..                 : _start (APP giris noktasi)
 *
 * DataFlash Haritasi (ofset 0x0000 .. 0x7FFF, 32 KB):
 *   - 0x0000 .. 0x1FFF : flash_cfg Slot A/B (DOKUNMA)
 *   - 0x2000 .. 0x5FFF : Gelecek profil alani (DOKUNMA)
 *   - 0x6000 .. 0x6FFF : IAP yonetim bolgesi (4 KB)
 *       - 0x6000 : IAP_STATE_DF_OFFSET (Slot A durum sayfasi, 256 B)
 *       - 0x6100 : IAP_REQ_DF_OFFSET   (enter_iap_req sayfasi, 256 B)
 *       - 0x6200 : IAP_STATE_B_DF_OFFSET (Slot B durum sayfasi, 256 B)
 *   - 0x7000 .. 0x7FFF : BLE_SNV rezerve (KESINLIKLE DOKUNMA)
 */

#define IAP_BOOT_BASE           0x00000000u
#define IAP_BOOT_SIZE           0x00002000u /* 8 KB */
#define IAP_APP_BASE            0x00002000u
#define IAP_APP_END             0x00070000u /* 448 KB sonu -> 440 KB APP */
#define IAP_APP_MAX_SIZE        (IAP_APP_END - IAP_APP_BASE)

#define IAP_FLASH_SECTOR_SIZE   4096u
#define IAP_FLASH_PAGE_SIZE     256u

#define IAP_DF_BASE             0x6000u
#define IAP_DF_END              0x7000u
#define IAP_STATE_DF_OFFSET     0x6000u
#define IAP_REQ_DF_OFFSET       0x6100u
#define IAP_STATE_B_DF_OFFSET   0x6200u

#define IAP_REQ_MAGIC           0x49415031u /* "IAP1" */
#define IAP_STATE_MAGIC         0x49415032u /* "IAP2" */
#define IAP_IMG_MAGIC           0x474D4950u /* "PIMG" */

#define IAP_IMG_HDR_SIZE        64u
#define IAP_APP_ENTRY_OFFSET    IAP_IMG_HDR_SIZE

#define IAP_BOARD_UNKNOWN       0u
#define IAP_BOARD_KEYBOARD      1u
#define IAP_BOARD_DONGLE        2u

#define IAP_DF_STATE_VALID      0xA5A5A5A5u
#define IAP_DF_STATE_UPDATING   0x5A5A5A5Au
#define IAP_DF_SEQ_INVALID      0xFFFFFFFFu

/* 64 B Vendor HID IAP paketi (0x16 istek / 0x96 yanit zarfi) */
#define IAP_HID_PKT_SIZE        64u
#define IAP_HID_MAGIC           0x57u /* 'W' */
#define IAP_HID_VERSION         0x01u
#define IAP_HID_CMD_REQ         0x16u
#define IAP_HID_CMD_RSP         0x96u

/* 0x16 / 0x96 alt komut kodlari (pkt[4]) */
#define IAP_SUBCMD_INFO         0x01u
#define IAP_SUBCMD_ERASE        0x02u
#define IAP_SUBCMD_WRITE        0x03u
#define IAP_SUBCMD_VERIFY       0x04u
#define IAP_SUBCMD_COMMIT       0x05u
#define IAP_SUBCMD_REBOOT       0x06u
#define IAP_SUBCMD_ENTER        0x49u /* 'I' -> "IAP!" el sikismasiyla uyumlu */

/* WRITE komutu baslik boyutu: magic(1)+ver(1)+cmd(1)+seq(1)+subcmd(1)+addr(4)+len(1)+rsv(2) = 12 B */
#define IAP_WRITE_HDR_SIZE      12u
#define IAP_WRITE_MAX_CHUNK     (IAP_HID_PKT_SIZE - IAP_WRITE_HDR_SIZE) /* 52 B */

typedef enum {
    IAP_OK = 0x00u,
    IAP_ERR_BAD_HEADER = 0x01u,
    IAP_ERR_UNKNOWN_CMD = 0x02u,
    IAP_ERR_BAD_ARG = 0x03u,
    IAP_ERR_UNSUPPORTED = 0x04u,
    IAP_ERR_BOUNDS = 0x05u,
    IAP_ERR_ALIGN = 0x06u,
    IAP_ERR_STATE = 0x07u,
    IAP_ERR_BOARD_ID = 0x08u,
    IAP_ERR_CRC = 0x09u,
    IAP_ERR_HEADER = 0x0Au,
    IAP_ERR_IO = 0x0Bu
} iap_status_t;

typedef enum {
    IAP_SESS_IDLE = 0u,
    IAP_SESS_UPDATING = 1u,
    IAP_SESS_VERIFIED = 2u,
    IAP_SESS_COMMITTED = 3u
} iap_session_state_t;

typedef enum {
    IAP_REASON_BOOT_APP = 0u,
    IAP_REASON_BOOT_PIN = 1u,
    IAP_REASON_DF_REQ = 2u,
    IAP_REASON_NO_VALID_STATE = 3u,
    IAP_REASON_UPDATING = 4u,
    IAP_REASON_BOARD_MISMATCH = 5u,
    IAP_REASON_BAD_IMAGE = 6u,
    IAP_REASON_IO_ERROR = 7u
} iap_boot_reason_t;

/* 64 B Imaj Basligi (Code Flash 0x00002000 baslangici) */
typedef struct {
    uint32_t magic;        /* 0x00: IAP_IMG_MAGIC */
    uint32_t board_id;     /* 0x04: 1=Klavye, 2=Dongle */
    uint32_t fw_ver;       /* 0x08: major<<16 | minor<<8 | patch */
    uint32_t image_size;   /* 0x0C: baslik (64 B) dahil toplam boyut */
    uint32_t image_crc32;  /* 0x10: [64 .. image_size) IEEE 802.3 CRC-32 */
    uint32_t entry_offset; /* 0x14: basliktan giris ofseti (64 = 0x40) */
    uint8_t  reserved[36]; /* 0x18..0x3B */
    uint32_t header_crc32; /* 0x3C: ilk 60 baytin IEEE 802.3 CRC-32'si */
} iap_img_hdr_t;

/* DataFlash A/B imaj durum kaydi (0x6000 ve 0x6200) */
typedef struct {
    uint32_t magic;         /* IAP_STATE_MAGIC */
    uint32_t seq;           /* artan sayac */
    uint32_t board_id;      /* 1=Klavye, 2=Dongle */
    uint32_t fw_ver;
    uint32_t image_size;    /* baslik dahil toplam boyut */
    uint32_t image_crc32;   /* govde CRC-32 */
    uint32_t boot_fail_cnt;
    uint32_t state;         /* IAP_DF_STATE_VALID veya IAP_DF_STATE_UPDATING */
    uint32_t crc32;         /* ilk 32 baytin IEEE 802.3 CRC-32'si */
} iap_df_state_t;

/* DataFlash enter_iap_req kaydi (0x6100) */
typedef struct {
    uint32_t magic;    /* IAP_REQ_MAGIC (0x49415031) */
    uint32_t board_id; /* 0=herhangi bir kart veya 1/2 */
    uint32_t flags;
    uint32_t crc32;    /* ilk 12 baytin IEEE 802.3 CRC-32'si */
} iap_req_t;

/* Donanim soyutlama arayuzu: tum fonksiyonlar basarida 0, hatada != 0 dondurur. */
typedef struct {
    int (*flash_read)(uint32_t addr, void *buf, uint32_t len, void *ctx);
    int (*flash_erase)(uint32_t addr, uint32_t len, void *ctx);
    int (*flash_write)(uint32_t addr, const void *buf, uint32_t len, void *ctx);
    int (*df_read)(uint32_t offset, void *buf, uint32_t len, void *ctx);
    int (*df_erase)(uint32_t offset, uint32_t len, void *ctx);
    int (*df_write)(uint32_t offset, const void *buf, uint32_t len, void *ctx);
    void *ctx;
} iap_hal_t;

typedef struct {
    bool              stay_in_iap;
    iap_boot_reason_t reason;
    uint32_t          entry_addr;
    bool              cleared_req;
    bool              has_df_state;
    iap_df_state_t    df_state;
} iap_boot_decision_t;

typedef struct {
    iap_hal_t           hal;
    uint32_t            board_id;
    iap_session_state_t state;
    uint8_t             active_slot; /* 0 = Slot A (0x6000), 1 = Slot B (0x6200), 0xFF = yok */
    uint32_t            active_seq;
    bool                has_active_state;
    iap_df_state_t      active_state;
    iap_img_hdr_t       verified_hdr;
    uint32_t            bytes_written;
    bool                reboot_requested;
    uint8_t             reboot_mode;
} iap_ctx_t;

/* IEEE 802.3 CRC-32 (polinom 0xEDB88320) */
uint32_t iap_crc32_init(void);
uint32_t iap_crc32_update(uint32_t crc, const void *data, size_t len);
uint32_t iap_crc32_finish(uint32_t crc);
uint32_t iap_crc32(const void *data, size_t len);

/* Tasma-guvenli adres/ofset sinir kontrolleri */
bool iap_app_range_valid(uint32_t addr, uint32_t len);
bool iap_df_range_valid(uint32_t offset, uint32_t len);

/* 64 B imaj basligini kurar ve serilestirir/cozer/dogrular */
void iap_img_hdr_encode(const iap_img_hdr_t *hdr, uint8_t out[IAP_IMG_HDR_SIZE]);
void iap_img_hdr_decode(const uint8_t in[IAP_IMG_HDR_SIZE], iap_img_hdr_t *out);
void iap_img_hdr_build(iap_img_hdr_t *hdr,
                       uint32_t board_id,
                       uint32_t fw_ver,
                       const uint8_t *payload,
                       uint32_t payload_len);
iap_status_t iap_img_hdr_validate(const iap_img_hdr_t *hdr, uint32_t expected_board_id);

/* DataFlash enter_iap_req (0x6100) yazma yardimcisi (APP / test kullanimi) */
bool iap_req_write(const iap_hal_t *hal, uint32_t board_id);

/* Acilis karari: PB22 / DataFlash 0x6100 istegi / A-B durum + imaj CRC-32 denetimi */
bool iap_boot_decide(const iap_hal_t *hal,
                     uint32_t self_board_id,
                     bool boot_pin_active,
                     iap_boot_decision_t *out);

/* IAP oturum yoneticisi */
bool iap_ctx_init(iap_ctx_t *ctx, const iap_hal_t *hal, uint32_t board_id);

/* 64 B Vendor HID (0x16) istegini isler ve 64 B (0x96) yanit uretir */
bool iap_proto_handle_packet(iap_ctx_t *ctx,
                             const uint8_t req[IAP_HID_PKT_SIZE],
                             uint8_t rsp[IAP_HID_PKT_SIZE]);

#endif /* MACROPAD_IAP_PROTO_H */
