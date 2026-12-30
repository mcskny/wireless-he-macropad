#ifndef MACROPAD_FLASH_CFG_H
#define MACROPAD_FLASH_CFG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hall_core.h"

/*
 * Adim 16: CH585 DataFlash A/B Ping-Pong kalici yapilandirma + CRC-32.
 *
 * CH585 DataFlash haritasi (EEPROM_READ/ERASE/WRITE ofsetleri 0x0000..0x7FFF, 32 KB):
 *   - 0x0000..0x0FFF (4096 B) : Slot A (FLASH_CFG_SLOT_A_OFFSET)
 *   - 0x1000..0x1FFF (4096 B) : Slot B (FLASH_CFG_SLOT_B_OFFSET)
 *   - 0x2000..0x5FFF          : Gelecek profil/makro genislemesi icin bos
 *   - 0x6000..0x6FFF          : IAP bootloader bayragi rezervi (DOKUNMA)
 *   - 0x7000..0x7FFF          : BLE_SNV alani (fiziksel 0x77000..0x77FFF; KESINLIKLE DOKUNMA!)
 *
 * Her okuma/silme/yazma islemi offset + len <= FLASH_CFG_SAFE_LIMIT (0x6000) sinir
 * denetiminden gecer.
 */

#define FLASH_CFG_SLOT_A_OFFSET     0x0000u
#define FLASH_CFG_SLOT_B_OFFSET     0x1000u
#define FLASH_CFG_SLOT_SIZE         4096u
#define FLASH_CFG_SAFE_LIMIT        0x6000u

#define FLASH_CFG_MAGIC             0x57484532u /* "WHE2" */
#define FLASH_CFG_VERSION           3u
#define FLASH_CFG_SEQ_INVALID       0xFFFFFFFFu

#define FLASH_CFG_SLOT_A            0u
#define FLASH_CFG_SLOT_B            1u
#define FLASH_CFG_SLOT_NONE         0xFFu

#define FLASH_CFG_TRANSPORT_AUTO    0u
#define FLASH_CFG_TRANSPORT_RF24    1u
#define FLASH_CFG_TRANSPORT_BLE     2u

#define FLASH_CFG_PROFILE_BANKS     3u /* 0=USB+2.4G+BLE1 ortak, 1=BLE2, 2=BLE3 */

typedef struct {
    uint8_t valid;          /* 1 = kaydedilmis ozel ayar var, 0 = varsayilan */
    uint8_t active_layer;   /* 0..3 */
    uint8_t rgb_mode;       /* rgb_mode_t (0..9) */
    uint8_t rgb_brightness; /* 0..255 */
    uint8_t rgb_r;
    uint8_t rgb_g;
    uint8_t rgb_b;
    uint8_t rgb_flags;      /* bit0=colorful, bit1=sweep_turn */
    uint8_t rgb_speed;      /* 0=varsayilan, 1..100 */
    uint8_t pad;
} flash_cfg_bank_t;

typedef struct {
    uint8_t  hall_profile[HALL_PROFILE_SIZE]; /* 768 B */
    uint8_t  active_layer;                    /* 0..3 */
    uint8_t  transport_mode;                  /* 0=auto/USB, 1=2.4G, 2=BLE */
    uint8_t  rgb_mode;
    uint8_t  rgb_brightness;
    uint8_t  rgb_r;
    uint8_t  rgb_g;
    uint8_t  rgb_b;
    uint8_t  rf_paired;
    uint8_t  rf_peer_addr[6];
    uint8_t  rf_dev_id;
    int16_t  vbat_cal_offset_mv;
    uint8_t  reserved[16];
    uint8_t          ble_slot;            /* 0..2 (BLE Easy Switch yuvasi) */
    uint8_t          lighting_idle_code;  /* 0..4 (aydinlatma bosta sonme) */
    uint8_t          pad_ext[2];
    flash_cfg_bank_t banks[FLASH_CFG_PROFILE_BANKS];
} flash_cfg_data_t;

typedef struct {
    uint32_t         magic;
    uint16_t         version;
    uint16_t         payload_len;
    uint32_t         seq;
    flash_cfg_data_t data;
    uint32_t         crc32; /* IEEE 802.3 (0xEDB88320): magic..data dahil son alan */
} flash_cfg_record_t;

typedef enum {
    FLASH_SLOT_VALID = 0,
    FLASH_SLOT_INVALID,
    FLASH_SLOT_IO_ERROR
} flash_slot_status_t;

/*
 * Donanim HAL arayuzu: read/erase/write basarida 0, hatada != 0 dondurur.
 * irq_lock/irq_unlock opsiyoneldir; ancak birlikte verilmeli veya birlikte
 * NULL birakilmalidir.
 */
typedef struct {
    int      (*read)(uint32_t offset, void *buf, uint32_t len, void *ctx);
    int      (*erase)(uint32_t offset, uint32_t len, void *ctx);
    int      (*write)(uint32_t offset, const void *buf, uint32_t len, void *ctx);
    uint32_t (*irq_lock)(void *ctx);
    void     (*irq_unlock)(uint32_t key, void *ctx);
    void      *ctx;
} flash_cfg_hal_t;

typedef struct {
    flash_cfg_hal_t hal;
    uint8_t         active_slot;  /* FLASH_CFG_SLOT_A, _B veya _NONE */
    uint32_t        active_seq;
    bool            has_valid;
    bool            probed;
} flash_cfg_t;

/* IEEE 802.3 CRC-32 (polinom 0xEDB88320). */
uint32_t flash_cfg_crc32(const void *data, size_t len);

/* flash_cfg_data_t yapisini temiz varsayilanlarla ilklendirir. */
void flash_cfg_data_init_defaults(flash_cfg_data_t *data);

/*
 * Kalici 2.4G RF bag uzantisi (reserved[0..13], dolgusuz acik little-endian):
 *   [0..5]   : own_addr[6]
 *   [6..9]   : channel_map (uint32_t LE)
 *   [10..13] : paired_epoch (uint32_t LE)
 */
bool flash_cfg_set_rf_bond_ext(flash_cfg_data_t *data,
                               const uint8_t own_addr[6],
                               uint32_t channel_map,
                               uint32_t paired_epoch);
bool flash_cfg_get_rf_bond_ext(const flash_cfg_data_t *data,
                               uint8_t out_own_addr[6],
                               uint32_t *out_channel_map,
                               uint32_t *out_paired_epoch);

/* Kalicilik yoneticisini verilen HAL ile baslatir (henuz flash okumaz). */
bool flash_cfg_init(flash_cfg_t *cfg, const flash_cfg_hal_t *hal);

/*
 * Slot A ve Slot B'yi okur; magic/version/payload_len/seq/crc32 dogrular.
 *  - Ikisi de gecerliyse seq'su buyuk olan secilir.
 *  - Biri bozuksa saglam olan secilir.
 *  - Ikisi de bozuk/bossa false doner (cagiran varsayilani yuklemelidir).
 */
bool flash_cfg_load(flash_cfg_t *cfg, flash_cfg_data_t *out_data);

/*
 * Veriyi aktif olmayan karsi slota yazar (seq = active_seq + 1):
 *   sil -> yaz -> geri okuyup memcmp + CRC-32 ile dogrula.
 * Basarisiz olursa mevcut saglam aktif slot ve durum korunur (false doner).
 */
bool flash_cfg_save(flash_cfg_t *cfg, const flash_cfg_data_t *data);

/* Kaydin yapisal alanlarini ve CRC-32'sini dogrular. */
bool flash_cfg_record_is_valid(const flash_cfg_record_t *rec);

#ifndef HOST_TEST
/* CH585 DataFlash (EEPROM_READ/ERASE/WRITE + SYS_DisableAllIrq/RecoverIrq) HAL tablosu. */
const flash_cfg_hal_t *flash_cfg_ch585_hal(void);
#endif

#endif /* MACROPAD_FLASH_CFG_H */
