#ifndef MACROPAD_RF_PAIRING_H
#define MACROPAD_RF_PAIRING_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Adim 20: 2.4 GHz Klavye <-> Dongle eslestirme durum makinesi (Saf C99).
 *
 * WCH wchrf.h RFBound_* katmanindan bagimsizdir; hem klavyede (device) hem
 * dongle'da (host) hem de host birim testlerinde ayni mantik calisir.
 */

#define RF_PAIR_ADDR_LEN            6u
#define RF_PAIR_DEV_ID_MAX          6u   /* wchrf.h: 0..6 gecerli bagli cihaz ID'si */
#define RF_PAIR_DEV_ID_INVALID      7u   /* wchrf.h: RF_ROLE_ID_INVALD / RF_ROLE_BOUND_ID */
#define RF_PAIR_DEFAULT_TIMEOUT_MS  30000u
#define RF_PAIR_DEFAULT_CH_MAP      0x1FFFFFFFu /* 29/37 veri kanali baslangic maskesi (dogrulanmadi) */

typedef enum {
    RF_PAIR_ROLE_DEVICE = 0, /* Klavye: eslestirmede PAIR_ADVERTISING */
    RF_PAIR_ROLE_HOST        /* Dongle: eslestirmede PAIR_SCANNING */
} rf_pair_role_t;

typedef enum {
    PAIR_IDLE = 0,
    PAIR_SCANNING,
    PAIR_ADVERTISING,
    PAIR_BOUND,
    PAIR_LOST
} rf_pair_state_t;

/* Kalici bag kaydi (flash_cfg_data_t ile eslenebilir) */
typedef struct {
    bool     valid;
    uint8_t  peer_addr[RF_PAIR_ADDR_LEN];
    uint8_t  own_addr[RF_PAIR_ADDR_LEN];
    uint8_t  dev_id;       /* 0..6 gecerli, 7 gecersiz */
    uint32_t channel_map;
    uint32_t paired_epoch;
} rf_pair_bond_t;

typedef struct {
    rf_pair_role_t  role;
    rf_pair_state_t state;
    rf_pair_bond_t  bond;
    uint32_t        window_start_ms;
    uint32_t        window_timeout_ms;
    uint32_t        last_event_ms;
    uint32_t        pair_success_count;
    uint32_t        pair_timeout_count;
    uint32_t        lost_count;
    bool            bond_dirty; /* Kalici flash'a yazilmasi gereken degisiklik var */
} rf_pairing_t;

/*
 * Eslestirme durum makinesini ilklendirir.
 * saved_bond != NULL ve gecerliyse (valid && dev_id <= 6 && peer_addr != 0)
 * bag kaydi yuklenir (durum PAIR_IDLE baslar, rf_pairing_has_bond() true doner).
 */
void rf_pairing_init(rf_pairing_t *p,
                     rf_pair_role_t role,
                     const uint8_t own_addr[RF_PAIR_ADDR_LEN],
                     const rf_pair_bond_t *saved_bond);

/*
 * Eslestirme penceresini baslatir:
 *  - RF_PAIR_ROLE_DEVICE -> PAIR_ADVERTISING
 *  - RF_PAIR_ROLE_HOST   -> PAIR_SCANNING
 * timeout_ms == 0 ise RF_PAIR_DEFAULT_TIMEOUT_MS (30 s) kullanilir.
 */
bool rf_pairing_start(rf_pairing_t *p, uint32_t now_ms, uint32_t timeout_ms);

/* Acik eslestirme penceresini durdurur (varsa bag korunur). */
void rf_pairing_stop(rf_pairing_t *p);

/*
 * Radyo katmanindan (RFBound_* callback) gelen bag/kopma olayini isler:
 *  - success == true  : dev_id <= 6 ve peer_addr != 0 ise PAIR_BOUND'a gecer,
 *                       bag kaydini gunceller, paired_epoch++ ve bond_dirty = true yapar.
 *  - success == false : PAIR_BOUND iken PAIR_LOST'a gecer (bag kaydi korunur).
 * Donus: durum degistiyse true.
 */
bool rf_pairing_on_bound_event(rf_pairing_t *p,
                               bool success,
                               uint8_t dev_id,
                               const uint8_t peer_addr[RF_PAIR_ADDR_LEN],
                               uint32_t channel_map,
                               uint32_t now_ms);

/*
 * Periyodik adim: PAIR_SCANNING / PAIR_ADVERTISING zaman asimini denetler.
 * Pencere dolduysa eski bag varsa PAIR_LOST, yoksa PAIR_IDLE'a doner ve true verir.
 */
bool rf_pairing_step(rf_pairing_t *p, uint32_t now_ms);

/* Kalici bag kaydini siler, PAIR_IDLE durumuna doner ve bond_dirty = true yapar. */
void rf_pairing_clear_bond(rf_pairing_t *p);

/* Yardimci sorgular */
bool rf_pairing_has_bond(const rf_pairing_t *p);
bool rf_pairing_is_active_window(const rf_pairing_t *p);
bool rf_pairing_consume_bond_dirty(rf_pairing_t *p);

#endif /* MACROPAD_RF_PAIRING_H */
