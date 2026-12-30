#ifndef DONGLE_RF_DONGLE_H
#define DONGLE_RF_DONGLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "dongle_boot.h"
#include "rf_link.h"
#include "rf_pairing.h"

/*
 * Adim 19 & 20: CH585M USB Dongle 2.4 GHz RF Adaptoru (wchrf.h RFRole_FastInit + RFBound_Start8kHost).
 *
 *  - DONGLE_RF_ENABLE=1 (veya BOARD_RF_ENABLE=1) ve BLE=1 iken gercek wchrf.h DMA halka +
 *    RFBound_Start8kHost kullanir.
 *  - DONGLE_RF_ENABLE=0 veya HOST_TEST iken ayni API ile protokol alicisi, eslestirme
 *    durum makinesi ve HID esleyici (16 B kbd / 2 B con / 8 B gp) calisir.
 *  - ONEMLI: Dongle PCB'de harici 32.768 kHz LSE kristali yoktur (CLK_OSC32K=1, LSI).
 *    wchrf.h 8k zamanlama / saat kaymasi / menzil gercek donanimda dogrulanmadi.
 */

#define RF_DONGLE_PKT_KIND_FAST     0x00u
#define RF_DONGLE_PKT_KIND_CTRL     0xC3u

typedef struct {
    uint8_t kbd[PROTO_HID_KEYBOARD_SIZE];
    uint8_t con[PROTO_HID_CONSUMER_SIZE];
    uint8_t gp[PROTO_HID_GAMEPAD_SIZE];
    bool    kbd_changed;
    bool    con_changed;
    bool    gp_changed;
    bool    link_lost_zero; /* Kopma zaman asimi nedeniyle all-zero uretildi */
} rf_dongle_hid_out_t;

typedef struct {
    uint32_t rx_irq_packets;
    uint32_t rx_queue_drops;
    uint32_t rx_crc_errors;
    uint32_t rx_rbu_events;
    uint32_t rx_timeouts;
    uint32_t tx_dma_submitted;
    uint32_t tx_dma_busy_drops;
    int8_t   last_rssi;
    bool     radio_active;
} rf_dongle_radio_stats_t;

/*
 * Dongle 2.4 GHz RF alicisini ve varsayilan HID esleyiciyi (katman 0 = 'a'..'l') baslatir.
 *  - saved_bond != NULL ve gecerliyse kayitli klavyeyi dinlemeye baslar.
 *  - init_ble_stack == true ve DONGLE_RF_ENABLE=1 ise CH58x_BLEInit() + HAL_Init() cagirir.
 */
bool rf_dongle_init(const rf_pair_bond_t *saved_bond, bool init_ble_stack);

/* Dongle RX/bound ISR kuyrugunda islenmeyi bekleyen olay varsa true doner. */
bool rf_dongle_has_pending_events(void);

/* RF host modunu durdurur ve radyoyu kapatir. */
void rf_dongle_deinit(void);

/* 30 s (veya timeout_ms) eslestirme taramasini (PAIR_SCANNING) baslatir. */
bool rf_dongle_start_pairing(uint32_t now_ms, uint32_t timeout_ms);

/* Acik eslestirme taramasini iptal eder. */
void rf_dongle_stop_pairing(void);

/* Kalici bag kaydini siler. */
void rf_dongle_clear_bond(void);

/*
 * Ana dongu yoklamasi:
 *  - DONGLE_RF_ENABLE=1 iken TMOS_SystemProcess() cagirir.
 *  - ISR'dan gelen hizli/kontrol paketlerini ve bag/kopma olaylarini isler.
 *  - 100 ms kopma zaman asimini denetler (kopmada all-zero HID cikisi uretir).
 *  - Bekleyen kontrol TX cercevelerini gonderir.
 *  - out_hid != NULL ise guncel 16 B kbd / 2 B con / 8 B gp raporlarini ve degisim bayraklarini doldurur.
 */
void rf_dongle_poll(uint32_t now_ms, rf_dongle_hid_out_t *out_hid);

/* dongle/main.c LED durum motoru ile uyumlu baglanti durumu. */
dongle_conn_state_t rf_dongle_get_conn_state(void);

/* Katman degistirir (yerel HID esleyici + bagliysa klavyeye SPEC.md tur 2 kontrol komutu). */
bool rf_dongle_send_set_layer(uint8_t layer);

/* Yalniz dongle'in yerel keymap katmanini ayarlar (RF kontrol paketi gondermez). Studio
 * bridge uzerinden gelen katman degisimi onaylaninca keymap'i senkronlamak icin. */
bool rf_dongle_set_local_layer(uint8_t layer);

/* Klavyeye kontrol cercevesi (<= 246 B yuk) kuyruklar. */
bool rf_dongle_send_ctrl(uint8_t type,
                         const uint8_t *data,
                         uint8_t data_len,
                         uint16_t *out_tx_id);

/* 768 baytlik hall_core profilini dongle HID esleyicisine yukler. */
bool rf_dongle_load_profile(const uint8_t profile[HALL_PROFILE_SIZE]);

/* Gonderilen istegin uygulama cevabi veya zaman asimi (ana dongu). */
void rf_dongle_set_ctrl_done_cb(rf_link_ctrl_done_cb_t cb, void *ctx);

/* Klavyeden gelen kontrol cerceveleri icin uygulama kancasi. */
void rf_dongle_set_ctrl_rx_cb(rf_link_ctrl_rx_cb_t cb, void *ctx);

/* Test / loopback icin dogrudan paket besleme kancasi. */
bool rf_dongle_inject_rx_frame(const uint8_t *data, size_t len, bool is_ctrl, uint32_t now_ms);

/* Durum ve tanilama sorgulari */
const rf_link_rx_t *rf_dongle_get_rx(void);
const rf_link_keymap_t *rf_dongle_get_keymap(void);
bool rf_dongle_get_bond(rf_pair_bond_t *out_bond);
bool rf_dongle_consume_bond_dirty(void);
void rf_dongle_get_stats(rf_dongle_radio_stats_t *out_stats);

#endif /* DONGLE_RF_DONGLE_H */
