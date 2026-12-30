#ifndef MACROPAD_RF_LINK_H
#define MACROPAD_RF_LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "packet.h"
#include "hid_descriptors.h"

#include "hall_core.h"

/*
 * Adim 12 & 19: 2.4 GHz Klavye <-> Dongle baglanti ve zamanlama motoru (Saf C99).
 *
 * protocol/packet.h ve protocol/SPEC.md uzerine kuruludur:
 *  - 8 yuvali hizli yukari yon zamanlayicisi (7 B/paket, seq 0..255 monoton):
 *      seq & 7 == 0, 4, 7 : joystick (X, Y, Z, Rz; int8_t -127..127, -128 yok)
 *      seq & 7 == 1, 2, 3 : slot 1 oncesi dondurulmus 12 tus derinligi (3 x 4 B)
 *      seq & 7 == 5       : pil % (0..100 / 255), bayraklar (bit0=chg, bit1=usb), 2 B LE vbat_mv
 *      seq & 7 == 6       : enkoder delta (int16_t LE, son 2 B 0); onayli/onaysiz mod
 *  - Kontrol kanali TX kuyrugu (<= 251 B): transaction_id, seyrek rezerve dilim,
 *    sinirli tekrar (varsayilan 5) + ustel geri cekilme.
 *  - Alici: seq fark kurali (0 tekrar, 1..127 ileri, 128..255 eski; >127 firsat
 *    sessizliginde yeniden eszamanlama), proto_telemetry_feed(), fail-safe kopma
 *    zaman asimi (varsayilan 100 ms -> all-zero), 8 slotluk kontrol transaction_id
 *    tekillestirme onbellegi.
 *  - Hafif dongle HID esleyici: ham keys + axes + enc_delta -> 16 B kbd / 2 B con / 8 B gp.
 */

/* Protokol ve varsayilan zamanlama sabitleri */
#define RF_LINK_DEFAULT_TIMEOUT_MS      100u
#define RF_LINK_DEFAULT_RESYNC_GAP_MS   16u   /* >127 x 125 us = ~16 ms sessizlik */
#define RF_LINK_CTRL_MAX_FRAME          (PROTO_CONTROL_HEADER_SIZE + PROTO_CONTROL_MAX_DATA) /* 251 */
#define RF_LINK_CTRL_TX_QUEUE_CAP       4u
#define RF_LINK_CTRL_MAX_RETRIES        5u
#define RF_LINK_CTRL_BASE_BACKOFF_MS    20u
#define RF_LINK_CTRL_DEDUP_SLOTS        8u
#define RF_LINK_CTRL_DEFAULT_PERIOD     64u   /* Her 64 firsatta 1 rezerve kontrol dilimi */

/* Hizli paket tus alani bitleri (SPEC.md) */
#define RF_LINK_KEY_MASK_PHYS           0x0FFFu /* Bit 0..11: 12 fiziksel tus */
#define RF_LINK_KEY_BIT_LAYER           (1u << 12)
#define RF_LINK_KEY_BIT_ENC_BTN         (1u << 13)

/* Pil / durum bayraklari (slot 5, byte 1) */
#define RF_LINK_BATT_FLAG_CHARGING      (1u << 0)
#define RF_LINK_BATT_FLAG_USB_PRESENT   (1u << 1)
#define RF_LINK_BATT_FLAG_MASK          0x03u
#define RF_LINK_BATT_PCT_UNKNOWN        255u

/* SPEC.md kontrol cerceve turleri (1..5) */
#define RF_CTRL_TYPE_LIGHT_PROFILE      1u
#define RF_CTRL_TYPE_ACTIVE_LAYER       2u
#define RF_CTRL_TYPE_STUDIO_CMD         3u
#define RF_CTRL_TYPE_PROFILE_CHUNK      4u
#define RF_CTRL_TYPE_APP_RESULT         5u
#define RF_CTRL_OP_ENCODER_DELTA        0xE1u /* tur 3, int16 LE */

/* Uygulama sonucu durum kodlari (type 5 icindeki 1 bayt durum) */
#define RF_CTRL_STATUS_OK               0x00u
#define RF_CTRL_STATUS_BAD_ARG          0x01u
#define RF_CTRL_STATUS_UNSUPPORTED      0x02u
#define RF_CTRL_STATUS_BUSY             0x03u
#define RF_CTRL_STATUS_TIMEOUT          0x04u

/* Varsayilan Consumer HID kullanim kodlari (enkoder icin) */
#define RF_HID_CONSUMER_VOL_UP          0x00E9u
#define RF_HID_CONSUMER_VOL_DOWN        0x00EAu
#define RF_HID_CONSUMER_MUTE            0x00E2u

/* ============================================================================
 * TX Tarafi (Klavye -> Dongle hizli paket + cift yonlu kontrol TX kuyrugu)
 * ============================================================================ */

typedef void (*rf_link_ctrl_done_cb_t)(uint16_t transaction_id, uint8_t status, void *ctx);

typedef struct {
    uint16_t keys;
    int8_t   axes[HALL_AXES];                 /* X, Y, Z, Rz (-127..127) */
    uint8_t  key_pos[PROTO_TELEMETRY_SIZE];   /* 0..255 tus derinligi */
    uint8_t  batt_pct;                        /* 0..100 veya 255 */
    uint8_t  batt_flags;                      /* RF_LINK_BATT_FLAG_* */
    uint16_t vbat_mv;                         /* 0 = bilinmiyor */
} rf_link_tx_state_t;

typedef struct {
    bool     in_use;
    uint8_t  type;
    uint16_t transaction_id;
    uint8_t  frame[RF_LINK_CTRL_MAX_FRAME];
    uint8_t  frame_len;
    uint8_t  attempts;
    uint32_t last_sent_ms;
} rf_link_ctrl_tx_entry_t;

typedef struct {
    uint8_t                 seq;
    rf_link_tx_state_t      input;
    uint8_t                 telem_snapshot[PROTO_TELEMETRY_SIZE];
    bool                    telem_snapshot_valid;

    /* Enkoder delta takibi */
    int16_t                 enc_delta;
    bool                    enc_reliable_mode;
    uint16_t                enc_pending_tx_id;
    bool                    enc_awaiting_ack;

    /* Kontrol kanali TX kuyrugu */
    rf_link_ctrl_tx_entry_t ctrl_q[RF_LINK_CTRL_TX_QUEUE_CAP];
    uint8_t                 ctrl_head;
    uint8_t                 ctrl_count;
    uint16_t                next_tx_id;
    uint8_t                 ctrl_max_retries;
    uint16_t                ctrl_base_backoff_ms;
    uint16_t                ctrl_slot_period;
    rf_link_ctrl_done_cb_t  ctrl_done_cb;
    void                   *ctrl_done_ctx;

    /* Istatistikler */
    uint32_t                fast_tx_count;
    uint32_t                skipped_slots;
    uint32_t                ctrl_tx_frames;
    uint32_t                ctrl_acked;
    uint32_t                ctrl_timeouts;
} rf_link_tx_t;

/* WCH 8k DMA bicimi. Bayt 1, iki SDK rezerv baytini da sayar.
 * Yedi baytlik kontrol cercevesi, hizli paketten ayrilmak icin 0 oneki alir. */
size_t rf_link_dma_pack(uint8_t *buf, size_t cap, uint8_t dev_id, bool control,
                        const uint8_t *payload, size_t len);
bool rf_link_dma_unpack(const uint8_t *buf, size_t received, const uint8_t **payload,
                        uint8_t *len, bool *control);

/* TX motorunu varsayilanlarla ilklendirir. */
void rf_link_tx_init(rf_link_tx_t *tx);

/* Kontrol kanali parametrelerini ve sonuc geri cagrisini ayarlar (0 -> varsayilan korunur). */
void rf_link_tx_config_ctrl(rf_link_tx_t *tx,
                            uint8_t max_retries,
                            uint16_t base_backoff_ms,
                            uint16_t ctrl_slot_period,
                            rf_link_ctrl_done_cb_t done_cb,
                            void *done_ctx);

/* Anlik tus, eksen, derinlik ve pil durumunu gunceller. */
void rf_link_tx_set_keys(rf_link_tx_t *tx, uint16_t keys_mask);
void rf_link_tx_set_axes(rf_link_tx_t *tx, const int8_t axes[HALL_AXES]);
void rf_link_tx_set_positions(rf_link_tx_t *tx, const uint8_t pos[PROTO_TELEMETRY_SIZE]);
void rf_link_tx_set_battery(rf_link_tx_t *tx, uint8_t pct, uint8_t flags, uint16_t vbat_mv);

/* Enkoder deltasini doygunluklu biriktirir ve onayli/onaysiz modu ayarlar. */
void rf_link_tx_set_encoder_reliable(rf_link_tx_t *tx, bool reliable);
void rf_link_tx_add_encoder_delta(rf_link_tx_t *tx, int16_t delta);
void rf_link_tx_ack_encoder(rf_link_tx_t *tx, uint16_t tx_id);

/*
 * Siradaki 7 baytlik hizli paketi olusturur ve tx->seq'yu 1 artirir.
 * slot 1 (PROTO_TELEMETRY_0) oncesinde input.key_pos anlik goruntusunu dondurur.
 */
bool rf_link_tx_build_fast(rf_link_tx_t *tx, uint8_t out[PROTO_FAST_SIZE]);

/*
 * Hizli paket firsati atlandiginda (orn. rezerve kontrol dilimi veya radyo mesgul)
 * SPEC.md geregi seq sayacini yine de 1 artirir.
 */
void rf_link_tx_skip_slot(rf_link_tx_t *tx);

/* Mevcut seq degerinin rezerve kontrol dilimine denk gelip gelmedigini doner. */
bool rf_link_tx_is_ctrl_slot(const rf_link_tx_t *tx);

/* Kontrol cercevesini TX kuyruguna ekler ve atanan transaction_id'yi doner. */
bool rf_link_tx_ctrl_enqueue(rf_link_tx_t *tx,
                             uint8_t type,
                             const uint8_t *data,
                             uint8_t data_len,
                             uint16_t *out_tx_id);

/*
 * Kuyruk basindaki kontrol cercevesi gonderilmeye/tekrarlanmaya hazirsa out_buf'a kopyalar.
 * Maksimum tekrar + bekleme asildiysa zaman asimi isleyip kuyruktan cikarir ve false doner.
 */
bool rf_link_tx_ctrl_poll(rf_link_tx_t *tx,
                          uint32_t now_ms,
                          uint8_t *out_buf,
                          size_t out_cap,
                          size_t *out_len);

/* Karsi uctan gelen uygulama sonucunu (ACK) isler. */
bool rf_link_tx_ctrl_on_ack(rf_link_tx_t *tx, uint16_t transaction_id, uint8_t status);

/* Oturum kapanirken kuyruktaki islemleri TIMEOUT ile tamamlar. */
void rf_link_tx_cancel_pending(rf_link_tx_t *tx);

/* Kuyrukta bekleyen kontrol cercevesi sayisi. */
unsigned rf_link_tx_ctrl_pending(const rf_link_tx_t *tx);

/* ============================================================================
 * RX Tarafi (Dongle hizli paket alicisi + kopma guvenligi + kontrol tekillestirme)
 * ============================================================================ */

/*
 * Kontrol RX uygulama kancasi:
 *  - Yeni (tekrar olmayan) kontrol cercevesi alindiginda cagirilir.
 *  - Donus: uygulama durum kodu (RF_CTRL_STATUS_*).
 */
typedef uint8_t (*rf_link_ctrl_rx_cb_t)(uint8_t type,
                                        uint16_t transaction_id,
                                        const uint8_t *data,
                                        uint8_t data_len,
                                        void *ctx);

typedef struct {
    bool     valid;
    uint16_t transaction_id;
    uint8_t  status;
} rf_link_ctrl_dedup_t;

typedef struct {
    bool               link_alive;
    bool               synced;
    uint8_t            last_seq;
    uint32_t           last_rx_ms;
    uint32_t           link_timeout_ms;
    uint32_t           resync_gap_ms;

    /* Cozulmus guncel durum (kopmada hepsi sifirlanir) */
    uint16_t           keys;
    int8_t             axes[HALL_AXES];
    uint8_t            telemetry[PROTO_TELEMETRY_SIZE];
    bool               telemetry_valid;
    uint32_t           telemetry_seq;
    proto_telemetry_rx telem_rx;

    uint8_t            batt_pct;
    uint8_t            batt_flags;
    uint16_t           vbat_mv;
    bool               status_valid;

    int16_t            enc_last_delta;
    int32_t            enc_delta_accum;

    /* Kontrol RX tekillestirme onbellegi (8 slotluk halka) */
    rf_link_ctrl_dedup_t dedup[RF_LINK_CTRL_DEDUP_SLOTS];
    uint8_t              dedup_next;

    /* Istatistikler */
    uint32_t           rx_accepted;
    uint32_t           rx_lost;
    uint32_t           rx_duplicates;
    uint32_t           rx_out_of_order;
    uint32_t           rx_decode_errors;
    uint32_t           resync_count;
    uint32_t           timeout_count;
    uint32_t           ctrl_rx_applied;
    uint32_t           ctrl_rx_duplicates;
} rf_link_rx_t;

/* RX motorunu ilklendirir (link_timeout_ms == 0 -> RF_LINK_DEFAULT_TIMEOUT_MS). */
void rf_link_rx_init(rf_link_rx_t *rx, uint32_t link_timeout_ms);

/* Tum anlik cikislari ve telemetri birlestiriciyi guvenli sifira (all-zero) ceker. */
void rf_link_rx_reset_state(rf_link_rx_t *rx);

/*
 * 7 baytlik ham hizli paketi besler.
 * Kabul edilirse true, tekrar/eski/bozuksa false doner.
 */
bool rf_link_rx_feed_fast(rf_link_rx_t *rx,
                          const uint8_t *raw,
                          size_t len,
                          uint32_t now_ms);

/*
 * Kopma zaman asimini denetler.
 * Baglanti yeni koptuysa tum cikislari sifirlar, proto_telemetry_reset() cagirir ve true doner.
 */
bool rf_link_rx_check_timeout(rf_link_rx_t *rx, uint32_t now_ms);

/* Birikmis enkoder deltasini okur ve sifirlar. */
int16_t rf_link_rx_consume_encoder_delta(rf_link_rx_t *rx);

/*
 * Gelen kontrol cercevesini isler (<= 251 B):
 *  - type == RF_CTRL_TYPE_APP_RESULT (5) ise *out_is_ack = true doner, yeni yanit uretmez.
 *  - Diger turlerde (1..4) dedup onbellegine bakar:
 *      tekrarsa cb cagrilmaz, ayni durum koduyla type=5 yanit uretir.
 *      yeniyse cb cagirir, sonucu onbellege yazar ve type=5 yanit uretir.
 *  - out_rsp != NULL ve yanit uretildiyse *out_rsp_len > 0 olur.
 */
bool rf_link_rx_feed_ctrl(rf_link_rx_t *rx,
                          const uint8_t *in,
                          size_t len,
                          rf_link_ctrl_rx_cb_t cb,
                          void *cb_ctx,
                          uint8_t *out_rsp,
                          size_t out_rsp_cap,
                          size_t *out_rsp_len,
                          bool *out_is_ack,
                          uint16_t *out_tx_id,
                          uint8_t *out_status);

/* ============================================================================
 * Hafif Dongle HID Esleyici (Ham klavye maskesi + eksen + enkoder -> HID)
 * ============================================================================ */

typedef struct {
    uint8_t  key_usage[HALL_LAYERS][HALL_KEYS];
    uint8_t  key_mod[HALL_LAYERS][HALL_KEYS];
    uint16_t enc_cw_consumer;
    uint16_t enc_ccw_consumer;
    uint16_t enc_btn_consumer;
    uint8_t  active_layer;
    bool     local_layer_cycle;
    bool     prev_layer_btn;
} rf_link_keymap_t;

/* Varsayilan eslemeyi yukler: katman 0 = 'a'..'l' (0x04..0x0F), enkoder = ses +/- ve sessiz. */
void rf_link_keymap_init_default(rf_link_keymap_t *km);

/* 768 baytlik hall_core profilinden tum katmanlarin usage/modifiers alanlarini yukler. */
bool rf_link_keymap_load_hall_profile(rf_link_keymap_t *km,
                                      const uint8_t profile[HALL_PROFILE_SIZE]);

/* Aktif katmani secer (0..HALL_LAYERS-1). */
bool rf_link_keymap_set_layer(rf_link_keymap_t *km, uint8_t layer);

/*
 * rf_link_rx_t durumundan 16 B klavye, 2 B consumer ve 8 B gamepad raporu uretir.
 * rx->link_alive == false iken tum raporlar guvenle all-zero doldurulur.
 * enc_delta > 0 ise CW, < 0 ise CCW consumer kodu uretir (veya 0 ise enc_btn).
 */
bool rf_link_map_to_hid(rf_link_keymap_t *km,
                        const rf_link_rx_t *rx,
                        int16_t enc_delta,
                        uint8_t kbd_out[PROTO_HID_KEYBOARD_SIZE],
                        uint8_t con_out[PROTO_HID_CONSUMER_SIZE],
                        uint8_t gp_out[PROTO_HID_GAMEPAD_SIZE]);

#endif /* MACROPAD_RF_LINK_H */
