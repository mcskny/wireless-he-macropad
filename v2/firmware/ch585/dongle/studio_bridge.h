#ifndef DONGLE_STUDIO_BRIDGE_H
#define DONGLE_STUDIO_BRIDGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "dongle_boot.h"
#include "hall_core.h"
#include "packet.h"
#include "usb_vendor_proto.h"

/*
 * Macropad v2 Dongle — Web Studio Vendor HID <-> 2.4 GHz RF Koprusu (Adim 21).
 *
 * Saf C99 katmanidir:
 *  - Host -> Dongle EP4 OUT (64 B):
 *      * Yerel dongle komutlari: PING (0x10), STREAM_CFG (0x11), GET_INFO (0x12),
 *        RF_CTRL (0x15: durum, eslestirme baslat/iptal/sil).
 *      * Klavye kontrol yonlendirmesi: CMD_SET_LAYER (0x13) ve CMD_PROTO_CTRL
 *        (0x14, tur 1..4) -> proto_control_encode() ile RF kontrol kuyruguna.
 *  - Klavye -> Dongle RF Kontrol Yaniti (tur 5):
 *      * Bekleyen transaction_id ile eslestirilir, 64 B RSP_PROTO_CTRL (0x94)
 *        veya RSP_SET_LAYER (0x93) / RSP_ERROR (0xFF) olarak EP4 IN'e verilir.
 *  - Klavye -> Dongle RF Hizli Telemetri:
 *      * Tamamlanmis 12 tus pos[12] + active_mask + pil/USB/sarj bilgisini
 *        Studio stream_mask & period_ms ayarlarina gore 0x01 (BIN) ve/veya
 *        0x02 (TEXT parcali) olarak EP4 IN kuyruguna kodlar.
 */

#define STUDIO_BRIDGE_PROTO_REV             0x01u
#define STUDIO_BRIDGE_MAX_PENDING_CTRL      4u
#define STUDIO_BRIDGE_DEFAULT_CTRL_TO_MS    1000u
#define STUDIO_BRIDGE_DEFAULT_PAIR_TO_MS    30000u
#define STUDIO_BRIDGE_TX_CMD_RESERVE        2u

/* Dongle'a ozel yeni Vendor komutu (usb_vendor_proto 0x10..0x1F / 0x90..0x9F araligi) */
#define STUDIO_VMSG_CMD_RF_CTRL             0x15u
#define STUDIO_VMSG_RSP_RF_CTRL             0x95u

/* STUDIO_VMSG_CMD_RF_CTRL alt komutlari (req[4]) */
#define STUDIO_RF_SUBCMD_GET_STATUS         0x00u
#define STUDIO_RF_SUBCMD_PAIR_START         0x01u
#define STUDIO_RF_SUBCMD_PAIR_CANCEL        0x02u
#define STUDIO_RF_SUBCMD_PAIR_CLEAR         0x03u

/* Kopruye ozel ek hata kodlari (USB_VERR_* 0x00..0x04 devami) */
#define STUDIO_VERR_RF_OFFLINE              0x05u
#define STUDIO_VERR_BUSY                    0x06u
#define STUDIO_VERR_TIMEOUT                 0x07u

/* SPEC.md kontrol cerceve turleri */
#define STUDIO_PCTRL_LIGHT_PROFILE          1u
#define STUDIO_PCTRL_ACTIVE_LAYER           2u
#define STUDIO_PCTRL_STUDIO_CMD             3u
#define STUDIO_PCTRL_PROFILE_CHUNK          4u
#define STUDIO_PCTRL_APP_RESULT             5u

/* PING / GET_INFO / RF_CTRL yanitlarindaki RF durum bayraklari */
#define STUDIO_RF_FLAG_LINK_UP              (1u << 0)
#define STUDIO_RF_FLAG_BOUND                (1u << 1)
#define STUDIO_RF_FLAG_KBD_USB_PRESENT      (1u << 2)
#define STUDIO_RF_FLAG_KBD_CHARGING         (1u << 3)
#define STUDIO_RF_FLAG_PAIRING              (1u << 4)

typedef enum {
    STUDIO_PAIR_IDLE = 0,
    STUDIO_PAIR_PAIRING,
    STUDIO_PAIR_BOUND,
    STUDIO_PAIR_LOST
} studio_pair_state_t;

typedef struct {
    bool                link_up;
    bool                bound;
    studio_pair_state_t pair_state;
    uint8_t             kbd_battery_pct;  /* 0..100 veya 255 bilinmiyor */
    uint8_t             kbd_active_layer; /* 0..3 veya 0xFF bilinmiyor */
    uint16_t            kbd_vbat_mv;      /* 0 bilinmiyor */
    bool                kbd_charging;
    bool                kbd_usb_present;
    uint16_t            rx_loss_count;
    uint32_t            rx_packets;
    uint8_t             peer_addr[6];
} studio_bridge_rf_status_t;

typedef struct {
    bool     valid;
    uint16_t active_mask;
    uint16_t vana_mv;                     /* RF uzerinden yoksa 0 */
    uint16_t vbat_mv;
    uint8_t  battery_pct;                 /* 0..100 veya 255 bilinmiyor */
    bool     charging;
    bool     usb_present;
    uint16_t adc[HALL_KEYS];              /* RF uzerinden yoksa 0 */
    uint8_t  pos[HALL_KEYS];              /* 0..255 tus derinligi */
} studio_bridge_rf_telem_t;

typedef struct {
    /* Dongle EP4 IN kuyruguna 64 B paket koyar (or. usb_hs_hid_send_vendor). */
    bool (*send_usb_vendor)(const uint8_t pkt[USB_VENDOR_PKT_SIZE], void *ctx);

    /* EP4 IN kuyrugundaki bos yuva sayisi (NULL ise sinirsiz kabul edilir). */
    unsigned (*usb_vendor_tx_free)(void *ctx);

    /* proto_control_encode() ile kodlanmis RF kontrol cercevesini (5..251 B) iletir. */
    bool (*send_rf_ctrl)(const uint8_t *frame, size_t frame_len, void *ctx);

    /* Opsiyonel RF eslestirme kontrol kancalari. */
    bool (*rf_pair_start)(uint32_t timeout_ms, void *ctx);
    bool (*rf_pair_cancel)(void *ctx);
    bool (*rf_pair_clear_bond)(void *ctx);

    void *ctx;
} studio_bridge_ops_t;

typedef struct {
    bool     active;
    uint8_t  usb_tag;
    uint8_t  orig_cmd;
    uint8_t  ptype;
    uint8_t  requested_layer;
    uint16_t tx_id;
    uint32_t created_ms;
    /* EP4 IN doluyken hazirlanan yanit burada bekler; poll() yeniden dener. */
    bool     rsp_pending;
    uint8_t  rsp_pkt[USB_VENDOR_PKT_SIZE];
} studio_bridge_pending_t;

typedef struct {
    usb_vendor_state_t        *vstate;
    studio_bridge_ops_t        ops;
    studio_bridge_rf_status_t  rf;
    studio_bridge_rf_telem_t   latest_telem;
    proto_telemetry_rx         telem_rx;
    studio_bridge_pending_t    pending_ctrl[STUDIO_BRIDGE_MAX_PENDING_CTRL];
    uint32_t                   ctrl_timeout_ms;
    uint32_t                   last_telem_ms;
    uint32_t                   last_rx_ms;
    uint32_t                   rf_rx_timeout_ms; /* 0 = kapali (geriye uyumlu) */
    uint32_t                   usb_tx_drops;     /* EP4 IN dolu oldugu icin gonderilemeyen paket sayisi */
    bool                       rx_seen;          /* last_rx_ms gecerli (en az bir RF paketi alindi) */
    uint16_t                   next_tx_id;
    uint8_t                    telem_seq;
    bool                       telem_dirty;
    bool                       telem_sent_once;
} studio_bridge_t;

/* Kopru durumunu sifirlar ve USB vendor durumu + tasima kancalariyla baslatir. */
bool studio_bridge_init(studio_bridge_t *b,
                        usb_vendor_state_t *vstate,
                        const studio_bridge_ops_t *ops);

/* Kontrol zaman asimi (ms) ayarlar (0 verilirse varsayilan 1000 ms). */
void studio_bridge_set_ctrl_timeout(studio_bridge_t *b, uint32_t timeout_ms);

/*
 * RF alim zaman asimi (ms). 0 = kapali. > 0 iken link_up ve son RF paketinden
 * beri bu sure gecmisse poll() studio_bridge_on_rf_disconnect() cagirir.
 */
void studio_bridge_set_rx_timeout(studio_bridge_t *b, uint32_t timeout_ms);

/* EP4 IN dolu oldugu icin (yanit bekletilmeden) dusurulen/ertelenen paket sayaci. */
uint32_t studio_bridge_tx_drop_count(const studio_bridge_t *b);

/* RF baglanti ve eslestirme durumunu gunceller. */
void studio_bridge_set_rf_status(studio_bridge_t *b, const studio_bridge_rf_status_t *rf);

/*
 * Baglanti koptugunda telemetri birlestiricisini ve gecici tus durumunu temizler;
 * yaniti henuz hazir olmayan bekleyen kontrol slotlarini STUDIO_VERR_RF_OFFLINE ile kapatir
 * (EP4 IN doluysa yanit rsp_pending ile bekletilir).
 */
void studio_bridge_on_rf_disconnect(studio_bridge_t *b);

/*
 * Host (Web Studio) -> Dongle EP4 OUT (64 B) paketini isler.
 *  - Yerel komutlar (PING, GET_INFO, STREAM_CFG, RF_CTRL) aninda ops.send_usb_vendor ile yanitlanir.
 *  - Klavyeye giden CMD_SET_LAYER ve CMD_PROTO_CTRL (tur 1..4) proto_control_encode() ile
 *    ops.send_rf_ctrl uzerinden gonderilir ve klavye tur 5 yaniti beklenir.
 * Donus: paket gecerli sekilde ele alindiysa true (hata yaniti uretilse bile).
 * false = gecersiz paket VEYA yanit EP4 IN doluluktan gonderilemedi; ikisini ayirmak icin
 * studio_bridge_tx_drop_count() farkina bakin (kuyruk doluysa artar, gecersiz paketlerde artmaz).
 * Slot gerektiren kontrol yanitlari kuyruk dolu olsa bile kaybolmaz (rsp_pending).
 */
bool studio_bridge_handle_usb_out(studio_bridge_t *b,
                                  const uint8_t req[USB_VENDOR_PKT_SIZE],
                                  uint32_t now_ms);

/*
 * Klavyeden RF uzerinden gelen ham proto_control cercevesini (tur 5 = uygulama sonucu)
 * cozer, bekleyen transaction_id ile eslestirir ve 64 B USB yanitini EP4 IN'e gonderir.
 * RF durum kodlari (RF_CTRL_STATUS_*) USB hata kodlarina cevrilir. Donus true = eslesti
 * (EP4 doluysa yanit poll() ile teslim edilmek uzere saklanir).
 */
bool studio_bridge_on_rf_ctrl_frame(studio_bridge_t *b,
                                    const uint8_t *frame,
                                    size_t frame_len);

/* Cozulmus tur 5 uygulama sonucunu dogrudan isler (rf_link_rx callback uyumlu). */
bool studio_bridge_on_rf_ctrl_result(studio_bridge_t *b,
                                     uint16_t tx_id,
                                     const uint8_t *data,
                                     uint8_t len);

/*
 * rf_link_rx uzerinden tamamlanmis 12 tusluk telemetri anlik goruntusunu kaydeder.
 * Gercek EP4 IN gonderimi studio_bridge_poll() icinde period_ms hizina gore yapilir.
 */
bool studio_bridge_on_rf_telemetry(studio_bridge_t *b,
                                   const studio_bridge_rf_telem_t *snap,
                                   uint32_t now_ms);

/*
 * Ham 7 B RF hizli paketini (proto_fast) dogrudan besler:
 *  - slot 1..3 (proto_telemetry_feed) ile 12 tus pos[12] birlestirir
 *  - slot 5 (PROTO_STATUS) ile pil %, bayraklar ve vbat_mv gunceller
 *  - her pakette active_mask ve RX istatistigini yeniler.
 * Tam 12 tusluk yeni goruntu tamamlandiginda true doner.
 */
bool studio_bridge_feed_rf_fast(studio_bridge_t *b,
                                const proto_fast *pkt,
                                uint32_t now_ms);

/*
 * Periyodik kopru dongusu:
 *  - Bekleyen kontrol islemlerinin zaman asimini denetler.
 *  - stream_mask != OFF ve period_ms dolmussa latest_telem'i 0x01 (BIN) / 0x02 (TEXT)
 *    olarak EP4 IN'e yollar.
 */
void studio_bridge_poll(studio_bridge_t *b, uint32_t now_ms);

/* Dongle durum LED'i (D20) icin baglanti durumunu hesaplar. */
dongle_conn_state_t studio_bridge_get_conn_state(const studio_bridge_t *b, bool usb_configured);

/* Bekleyen RF kontrol islemi sayisini dondurur. */
unsigned studio_bridge_pending_count(const studio_bridge_t *b);

#endif /* DONGLE_STUDIO_BRIDGE_H */
