#ifndef KLAVYE_BLE_HID_H
#define KLAVYE_BLE_HID_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hid_descriptors.h"

/*
 * Adim 13: CH585M BLE HID + TMOS Adaptoru
 *
 * - BOARD_BLE_ENABLE == 0 (veya HOST_TEST) iken hafif/sifir uyarili stub olarak derlenir.
 * - BOARD_BLE_ENABLE == 1 iken libCH58xBLE.a + BLE/HAL uzerinde:
 *     * Report ID 1: 16 B NKRO Klavye (IN) + 1 B LED (OUT) + 8 B Boot Klavye uyumu
 *     * Report ID 2: 2 B Consumer Control (IN)
 *     * Report ID 3: 8 B Gamepad (IN)
 *     * Battery Service (0x180F, Report Ref ID 4) + Device Information Service (0x180A)
 * - Emulator Guvenligi:
 *     ble_hid_init() yalniz yazilim durumunu ilklendirir; CH58x_BLEInit() ve
 *     TMOS_SystemProcess() yalniz ble_hid_start() cagrildiginda (BLE tasiyicisi
 *     aktifken) calisir. USB modunda BLE/RF MMIO erisimi ve bloklama yoktur.
 * - SysTick ve IWDG/LSI Korumasi:
 *     BLE/HAL/MCU.c (CH58x_BLEInit) SysTick'i kapatip reload degerini degistirir;
 *     BLE/HAL/RTC.c (HAL_TimeInit, CLK_OSC32K=0) LSI'yi kapatir. ble_hid_start()
 *     SysTick'i korur/geri yukler ve IWDG icin LSI'yi acik tutar.
 */

#define BLE_HID_RPT_ID_KEYBOARD     1u
#define BLE_HID_RPT_ID_CONSUMER     2u
#define BLE_HID_RPT_ID_GAMEPAD      3u
#define BLE_HID_RPT_ID_BATTERY      4u

#define BLE_HID_BOOT_KBD_SIZE       8u

#define BLE_HID_CH_KBD              (1u << 0)
#define BLE_HID_CH_CONSUMER         (1u << 1)
#define BLE_HID_CH_GAMEPAD          (1u << 2)
#define BLE_HID_SLOT_COUNT          3u
#define BLE_HID_PAIRING_WINDOW_MS   60000u

/* v2 BLE Studio Control GATT servisi ve cerceve sabitleri */
#define BLE_STUDIO_PROTO_VERSION    0x01u
#define BLE_STUDIO_HEADER_SIZE      5u    /* [ver, type, tx_id_lo, tx_id_hi, data_len] */
#define BLE_STUDIO_MAX_DATA_LEN     246u  /* Toplam en fazla 251 B (SPEC.md ile uyumlu) */
#define BLE_STUDIO_ACK_SIZE         4u    /* [ver=0x01, tx_id_lo, tx_id_hi, status] */

/* RF_CTRL_STATUS_* ile uyumlu durum kodlari */
#define BLE_STUDIO_STATUS_OK          0x00u
#define BLE_STUDIO_STATUS_BAD_ARG     0x01u
#define BLE_STUDIO_STATUS_UNSUPPORTED 0x02u
#define BLE_STUDIO_STATUS_BUSY        0x03u

typedef uint8_t (*ble_studio_ctrl_cb_t)(uint8_t type, uint16_t tx_id,
                                        const uint8_t *data, uint8_t len,
                                        void *ctx);

typedef enum {
    BLE_HID_STATE_OFF         = 0,
    BLE_HID_STATE_IDLE        = 1,
    BLE_HID_STATE_ADVERTISING = 2,
    BLE_HID_STATE_CONNECTED   = 3,
    BLE_HID_STATE_SUSPENDED   = 4
} ble_hid_state_t;

typedef struct {
    uint8_t kbd[PROTO_HID_KEYBOARD_SIZE];
    uint8_t consumer[PROTO_HID_CONSUMER_SIZE];
    uint8_t gamepad[PROTO_HID_GAMEPAD_SIZE];
    bool    send_kbd;
    bool    send_consumer;
    bool    send_gamepad;
} ble_hid_reports_t;

/* Yazilim durumunu sifirlar (donanim / BLE yigini baslatmaz; USB emulator testlerine zararsiz). */
void ble_hid_init(void);

/* Ortak BLE/RF yiginini (CH58x_BLEInit + HAL_Init) SysTick/LSI korumasiyla bir kez
 * baslatir. 2,4G (rf_kbd) de ayni yigini kullandigindan main.c bunu bir kez cagirip
 * rf_kbd_init(..., init_ble_stack=false) demelidir. LSE (X1) secili degilse (sys_boot
 * LSI'ya dustu) false doner ve hicbir sey yapmaz. BOARD_BLE_ENABLE=0'da false. */
bool ble_hid_stack_init(void);

/* Ortak BLE/RF yigini baska bir modulce (orn. rf_kbd) zaten baslatildiysa
 * cift baslatmayi onlemek icin kullanilir. */
void ble_hid_set_stack_inited(bool inited);
bool ble_hid_is_stack_inited(void);

/* BLE HID yiginini (gerekiyorsa tembel olarak) baslatir, radyoyu BLE kipine alir ve yayini acar.
 * Yigin baslatilamazsa (LSE yok) false. Zaten aktifse true (no-op). */
bool ble_hid_start(void);

/* Bagliysa serbest birakma raporu yollar, baglantiyi keser (en fazla ~100 ms TMOS isleyerek
 * link kapanmasini bekler), yayini kapatir, RFRole_Stop() ile radyoyu durdurur. */
void ble_hid_stop(void);

/* Yalniz BLE aktifken TMOS_SystemProcess() calistirir; degilse hizli no-op doner. */
void ble_hid_poll(void);

/* Secili HID raporlarini (16 B NKRO, 2 B Consumer, 8 B Gamepad) GATT Notification ile yollar. */
bool ble_hid_send_reports(const ble_hid_reports_t *rpts);

/* Secili HID raporlarini yollar ve BLE_HID_CH_* bit maskesi dondurur.
 * CCCD kapali (BLE_NOTI_CCCD_OFF) olan kanallar hata sayilmaz, biti 1 kalir;
 * yalniz gercek gonderim/bellek/baglanti hatasinda ilgili bit 0 birakilir. */
uint8_t ble_hid_send_reports_ex(const ble_hid_reports_t *rpts);

/* CCCD yazma sayaci (baglanti/durdurmada 0, her basarili CCCD yaziminda >=1 artar). */
uint32_t ble_hid_cccd_epoch(void);

/* Tum tus/medya/gamepad durumlarini sifirlayan serbest birakma raporlarini yollar. */
bool ble_hid_send_release_all(void);

/* Battery Service (0x180F) pil yuzdesini (0..100) gunceller; degistiyse ve bagliysa bildirir. */
bool ble_hid_update_battery(uint8_t pct);

/* BLE_SNV uzerindeki tum eslesme kayitlarini (bond) siler. */
bool ble_hid_erase_bonds(void);

/* 3 cihaz arasi Easy Switch yuva secimi (0..2), 60 sn eslestirme penceresi ve yeniden baglanti */
bool    ble_hid_select_slot(uint8_t slot);
uint8_t ble_hid_get_slot(void);
bool    ble_hid_start_pairing(uint32_t now_ms);
bool    ble_hid_is_pairing(uint32_t now_ms);
void    ble_hid_reconnect_request(void);

ble_hid_state_t ble_hid_get_state(void);
bool            ble_hid_is_active(void);
bool            ble_hid_is_connected(void);
uint8_t         ble_hid_get_host_leds(void);

/* transport_mgr HAL baglantisi icin RFRole_Stop / RFRole_SwitchMode sarmalayicilari */
bool ble_hid_radio_stop(void);
bool ble_hid_radio_switch_mode(uint8_t rfip_mode);

/* Birlesik BLE HID Report Map (ID1=NKRO 16B+LED, ID2=Consumer 2B, ID3=Gamepad 8B) erisimi */
const uint8_t *ble_hid_get_report_map(size_t *out_len);

/* Saf C99 yardimci: 16 B NKRO klavye raporunu 8 B Boot Klavye (6KRO) bicimine cevirir. */
void ble_hid_nkro_to_boot6(const uint8_t nkro[PROTO_HID_KEYBOARD_SIZE],
                           uint8_t boot8[BLE_HID_BOOT_KBD_SIZE]);

/* BLE Studio Control geri cagri kaydi (ble_hid_init() ile sifirlanmaz). */
void ble_hid_set_studio_cb(ble_studio_ctrl_cb_t cb, void *ctx);

/* Tasinabilir cerceve isleyici (HOST_TEST'te de derlenir):
 * Giris: [ver=0x01, type, tx_id_lo, tx_id_hi, data_len, data...]
 * Callback'i cagirir ve 4 B ACK [0x01, tx_id_lo, tx_id_hi, status] uretir. */
bool ble_hid_handle_studio_frame(const uint8_t *in, size_t in_len,
                                 uint8_t out_ack[4]);

#endif /* KLAVYE_BLE_HID_H */
