#ifndef KLAVYE_RF_KBD_H
#define KLAVYE_RF_KBD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "rf_link.h"
#include "rf_pairing.h"

/*
 * Adim 12 & 20: CH585M Klavye 2.4 GHz RF Adaptoru (wchrf.h RFRole_FastInit + RFBound_Start8kDevice).
 *
 *  - BOARD_RF_ENABLE=1 ve BLE=1 iken gercek wchrf.h DMA halka + RFBound_Start8kDevice kullanir.
 *  - BOARD_RF_ENABLE=0 veya HOST_TEST iken ayni API ile protokol + eslestirme motorunu
 *    temiz sekilde calistirir (radyo cikisi stub/loopback).
 *  - ONEMLI: wchrf.h airtime/turnaround/ACK ve gercek RF_8K zamanlama degerleri kart
 *    olmadan olculemez (dogrulanmadi).
 */

/* Yalnizca adaptor icinde kullanilan paket sinifi. */
#define RF_KBD_PKT_KIND_FAST        0x00u
#define RF_KBD_PKT_KIND_CTRL        0xC3u

typedef struct {
    uint32_t tx_dma_submitted;
    uint32_t tx_dma_busy_drops;
    uint32_t tx_irq_finish;
    uint32_t rx_irq_packets;
    uint32_t rx_crc_errors;
    uint32_t rx_rbu_events;
    uint32_t rx_timeouts;
    int8_t   last_rssi;
    bool     radio_active;
} rf_kbd_radio_stats_t;

/*
 * Klavye 2.4 GHz RF alt sistemini ilklendirir.
 *  - saved_bond != NULL ve gecerliyse kayitli dongle'a otomatik yeniden baglanmaya hazirlanir.
 *  - init_ble_stack == true ve BOARD_RF_ENABLE=1 ise CH58x_BLEInit() + HAL_Init() cagirir
 *    (BLE yigini baska modulce zaten baslatildiysa false gecilmelidir).
 */
bool rf_kbd_init(const rf_pair_bond_t *saved_bond, bool init_ble_stack);

/* RF alici/vericiyi guvenle durdurur ve radyoyu kapatir. */
void rf_kbd_deinit(void);

/* 30 s (veya timeout_ms) eslestirme yayini (PAIR_ADVERTISING) baslatir. */
bool rf_kbd_start_pairing(uint32_t now_ms, uint32_t timeout_ms);

/* Acik eslestirme penceresini durdurur. */
void rf_kbd_stop_pairing(void);

/* Kalici bag kaydini siler ve radyoyu eslestirme bekler duruma alir. */
void rf_kbd_clear_bond(void);

/* Anlik tus, eksen, 12 tus derinligi ve pil durumunu TX motoruna aktarir. */
void rf_kbd_update_state(uint16_t keys_mask,
                         const int8_t axes[HALL_AXES],
                         const uint8_t key_pos[PROTO_TELEMETRY_SIZE],
                         uint8_t batt_pct,
                         uint8_t batt_flags,
                         uint16_t vbat_mv);

/* Enkoder deltasini TX motoruna biriktirir. */
void rf_kbd_set_encoder_reliable(bool enabled);
void rf_kbd_add_encoder_delta(int16_t delta);

/* Dongle'a kontrol cercevesi (<= 246 B yuk) kuyruklar. */
bool rf_kbd_send_ctrl(uint8_t type,
                      const uint8_t *data,
                      uint8_t data_len,
                      uint16_t *out_tx_id);

/* Dongle'dan gelen kontrol cerceveleri icin uygulama geri cagrisini kaydeder. */
void rf_kbd_set_ctrl_rx_cb(rf_link_ctrl_rx_cb_t cb, void *ctx);

/*
 * Bir 2.4 GHz gonderim firsatini isletir:
 *  - Bagli degilse false doner.
 *  - Rezerve kontrol dilimindeyse ve bekleyen kontrol cercevesi varsa onu gonderip
 *    rf_link_tx_skip_slot() ile seq'yu ilerletir.
 *  - Aksi halde 7 baytlik hizli paketi olusturup DMA TX halkasina yazar.
 */
void rf_kbd_skip_slots(uint32_t missed);
bool rf_kbd_tx_slot_tick(uint32_t now_ms);

/*
 * Ana dongu yoklamasi:
 *  - BOARD_RF_ENABLE=1 iken TMOS_SystemProcess() cagirir.
 *  - ISR'dan gelen bag/kopma ve kontrol RX olaylarini isler.
 *  - Eslestirme penceresi zaman asimini denetler.
 */
void rf_kbd_poll(uint32_t now_ms);

/* Durum ve tanilama sorgulari */
bool rf_kbd_has_pending_events(void);
bool rf_kbd_is_connected(void);
rf_pair_state_t rf_kbd_get_pair_state(void);
bool rf_kbd_get_bond(rf_pair_bond_t *out_bond);
bool rf_kbd_consume_bond_dirty(void);
const rf_link_tx_t *rf_kbd_get_tx(void);
void rf_kbd_get_stats(rf_kbd_radio_stats_t *out_stats);

#endif /* KLAVYE_RF_KBD_H */
