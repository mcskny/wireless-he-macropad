#ifndef KLAVYE_STUDIO_CTRL_H
#define KLAVYE_STUDIO_CTRL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hall_core.h"
#include "key_pipeline.h"
#include "rgb_sk6812.h"
#include "flash_cfg.h"
#include "transport_mgr.h"
#include "usb_vendor_proto.h"

/*
 * Studio Control handler (SPEC.md kontrol cerceve turleri 1..4).
 * USB Vendor CMD_PROTO_CTRL (0x14) ve 2.4 GHz RF kontrol RX yolu tarafindan
 * ortak kullanilir. Tamamen tasinabilir C99'dur (HOST_TEST + CH585M).
 */

/* SPEC.md kontrol cerceve turleri */
#define STUDIO_CTRL_TYPE_LIGHT_PROFILE   1u
#define STUDIO_CTRL_TYPE_ACTIVE_LAYER    2u
#define STUDIO_CTRL_TYPE_STUDIO_OP       3u
#define STUDIO_CTRL_TYPE_PROFILE_CHUNK   4u

/* Tur 3 (Studio op) alt komutlari */
#define STUDIO_OP_SAVE                   0x01u
#define STUDIO_OP_SET_TRANSPORT          0x02u
#define STUDIO_OP_RECALIBRATE_REST       0x03u
#define STUDIO_OP_SET_VBAT_CAL           0x04u
#define STUDIO_OP_FACTORY_RESET          0x05u
#define STUDIO_OP_ENTER_IAP              0x06u

/* Parcali profil yazma tamponu boyutlari (768 B profil + 4 B LE CRC-32) */
#define STUDIO_CTRL_PROFILE_CRC_SIZE     4u
#define STUDIO_CTRL_STAGING_SIZE         (HALL_PROFILE_SIZE + STUDIO_CTRL_PROFILE_CRC_SIZE)
#define STUDIO_CTRL_RX_MASK_BYTES        ((STUDIO_CTRL_STAGING_SIZE + 7u) / 8u)

/* VBAT kalibrasyon ofset sinirlari (mV) */
#define STUDIO_CTRL_VBAT_CAL_MIN_MV      (-500)
#define STUDIO_CTRL_VBAT_CAL_MAX_MV      500

/* Kayit/islem hatasi durum kodu (USB_VERR_* ile uyumlu, != USB_VERR_OK) */
#define STUDIO_CTRL_ERR                  0x05u

/* Islem tekillestirme (deduplication) onbellegi yuva sayisi */
#define STUDIO_CTRL_DEDUP_SLOTS          8u

typedef struct {
    bool     valid;
    uint16_t tx_id;
    uint8_t  type;
    uint8_t  status;
} studio_ctrl_dedup_t;

typedef struct {
    void (*on_layer_changed)(uint8_t layer, void *ctx);
    void (*on_light_changed)(uint8_t mode,
                             uint8_t brightness,
                             rgb_color_t color,
                             uint8_t effect_flags,
                             uint8_t speed,
                             void *ctx);
    bool (*on_recalibrate_rest)(void *ctx);
    bool (*on_enter_iap)(void *ctx);
    bool (*on_save_flash)(flash_cfg_t *cfg, const flash_cfg_data_t *data, void *ctx);
    void *ctx;
} studio_ctrl_hooks_t;

typedef struct {
    key_pipeline_t   *keys;
    rgb_sk6812_t     *rgb;
    flash_cfg_t      *flash_cfg;
    flash_cfg_data_t *cfg_data;
    transport_mgr_t  *tm;

    /* Fabrika sifirlamasi icin varsayilan bring-up profil parametreleri */
    uint16_t          rest_adc;
    int16_t           press_delta;
    uint8_t           act_pct;
    uint8_t           hyst_pct;
    uint8_t           ema_shift;

    studio_ctrl_hooks_t hooks;

    /* Parcali 772 B Hall profil yazma tamponu (768 B + 4 B LE IEEE 802.3 CRC-32) */
    uint8_t           staging[STUDIO_CTRL_STAGING_SIZE];
    uint8_t           rx_mask[STUDIO_CTRL_RX_MASK_BYTES];
    uint16_t          staging_total_len;
    uint8_t           staging_profile_id;
    bool              staging_active;

    /* Islem tekillestirme (deduplication) onbellegi */
    studio_ctrl_dedup_t dedup[STUDIO_CTRL_DEDUP_SLOTS];
    uint8_t             dedup_next;
} studio_ctrl_t;

/* Studio kontrol yoneticisini baslatir. */
bool studio_ctrl_init(studio_ctrl_t *sc,
                      key_pipeline_t *keys,
                      rgb_sk6812_t *rgb,
                      flash_cfg_t *flash_cfg,
                      flash_cfg_data_t *cfg_data,
                      transport_mgr_t *tm,
                      uint16_t rest_adc,
                      int16_t press_delta,
                      uint8_t act_pct,
                      uint8_t hyst_pct,
                      uint8_t ema_shift,
                      const studio_ctrl_hooks_t *hooks);

/*
 * Gelen Studio kontrol cercevesini isler (tur 1..4).
 * out_status NULL degilse USB_VERR_* / STUDIO_CTRL_ERR durum kodunu yazar.
 * Donus: *out_status == USB_VERR_OK ise true, aksi halde false.
 */
bool studio_ctrl_handle(studio_ctrl_t *sc,
                        uint8_t type,
                        uint16_t tx_id,
                        const uint8_t *data,
                        uint8_t len,
                        uint8_t *out_status);

/* usb_vendor_callbacks_t.on_proto_ctrl uyumlu yardimci (ctx = studio_ctrl_t *). */
bool studio_ctrl_on_usb(uint8_t type,
                        uint16_t tx_id,
                        const uint8_t *data,
                        uint8_t len,
                        uint8_t *out_status,
                        void *ctx);

/* rf_link_ctrl_rx_cb_t / rf_on_ctrl_rx uyumlu yardimci (ctx = studio_ctrl_t *). */
uint8_t studio_ctrl_on_rf(uint8_t type,
                          uint16_t tx_id,
                          const uint8_t *data,
                          uint8_t len,
                          void *ctx);

#endif /* KLAVYE_STUDIO_CTRL_H */
