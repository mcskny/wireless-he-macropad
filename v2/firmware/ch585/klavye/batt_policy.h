#ifndef KLAVYE_BATT_POLICY_H
#define KLAVYE_BATT_POLICY_H

#include <stdbool.h>
#include <stdint.h>
#include "board_config.h"

/*
 * Adim 15: Pil yuzde hesabi, gurultu filtresi ve histerezisli sarj/guc politikasi.
 *
 * Tamamen tasinabilir saf C99'dur (pwr_rails veya donanim surucusune link bagimliligi
 * yoktur). Hem CH585 firmware'i hem de host birim testleri ayni kodu calistirir.
 *
 * NOT (dogrulanmadi): OCV -> yuzde tablosu tek hucreli 18650 Li-ion icin yuksuz
 * OCV yaklasimidir; gercek hucre egrisi ve yuk altindaki gerilim dusumu (IR drop)
 * donanim testinde dogrulanacaktir.
 */

#define BATT_PERCENT_UNKNOWN        255u

#define BATT_VALID_MIN_MV           2500u   /* < 2500 mV: pil yok veya olcum hatasi */
#define BATT_VALID_MAX_MV           4400u   /* > 4400 mV: pil yok veya olcum hatasi */

#ifndef PWR_VBAT_BOOST_MIN_MV
#define PWR_VBAT_BOOST_MIN_MV       3200u
#endif

#ifndef BOARD_RGB_MAX_BRIGHTNESS_CHARGING
#define BOARD_RGB_MAX_BRIGHTNESS_CHARGING 64u
#endif

#define BATT_RGB_ON_MV              PWR_VBAT_BOOST_MIN_MV /* 3200 mV acma esigi */
#define BATT_RGB_OFF_MV             3100u                 /* 3100 mV kesme esigi (100 mV histerezis) */

#define BATT_LOW_WARN_SET_MV        3300u   /* < 3300 mV dusuk pil uyarisi ac */
#define BATT_LOW_WARN_CLEAR_MV      3400u   /* >= 3400 mV uyariyi temizle */

#define BATT_CRITICAL_SET_MV        3050u   /* < 3050 mV (yalniz VBUS=0 iken) kritik uyari */
#define BATT_CRITICAL_CLEAR_MV      3150u   /* >= 3150 mV veya VBUS=1 iken temizle */

#define BATT_IIR_SHIFT              3u      /* Basit IIR: alpha = 1/8 */
#define BATT_MAX_STEP_MV            150u    /* Adim basina ani sicrama siniri (mV) */
#define BATT_INVALID_CONFIRM_COUNT  3u      /* Pil yok/hatali tespiti icin ardisik gecersiz ornek */

/* Rev 2.2 kademeli sarj akimi secenekleri (Rev 2.1'de R29 ile ~750 mA sabittir). */
typedef enum {
    BATT_ICHG_400MA  = 0,
    BATT_ICHG_750MA  = 1,
    BATT_ICHG_1150MA = 2,
    BATT_ICHG_1500MA = 3
} batt_ichg_level_t;

typedef struct {
    bool              initialized;
    bool              batt_present;
    bool              vbus_present;
    bool              charging;
    bool              charge_allowed;      /* Ust katman/politika sarj izni (varsayilan true) */
    bool              chg_en_pin_high;     /* PB7 CHG_EN cikis karari: VBUS=0 iken ASLA true olmaz */
    bool              rgb_allowed;         /* TPS61023 5V boost izni */
    bool              low_battery_warn;    /* Dusuk pil uyarisi (<3300 mV / >=3400 mV) */
    bool              critical_shutdown;   /* Kritik dusuk uyarisi (<3050 mV ve VBUS=0) */
    uint8_t           percent;             /* 0..100 veya 255 (BATT_PERCENT_UNKNOWN) */
    uint8_t           rgb_brightness_cap;  /* charging ? 64 : 255 */
    uint8_t           invalid_streak;      /* Ardisik gecersiz VBAT ornegi sayaci */
    uint16_t          raw_mv;              /* Son ham VBAT olcumu (mV) */
    uint16_t          filtered_mv;         /* IIR filtrelenmis VBAT (mV) */
    uint32_t          filt_acc;            /* Q3 sabit nokta IIR biriktiricisi */
    batt_ichg_level_t ichg_level;          /* Rev 2.2 hedef kademesi (Rev 2.1'de 750 mA sabit) */
} batt_policy_t;

/* Tek hucreli Li-ion 18650 parcali dogrusal OCV -> yuzde donusumu (dogrulanmadi).
 * mv < 2500 veya mv > 4400 ise BATT_PERCENT_UNKNOWN (255) dondurur. */
uint8_t batt_mv_to_percent(uint16_t mv);

/* Politika durumunu guvenli varsayilanlarla baslatir (rgb_allowed=false, charge_allowed=true). */
void batt_policy_init(batt_policy_t *bp);

/* Ust katmandan sarj izni istegi (Rev 2.1'de VBUS yokken PB7 asla HIGH surulmez). */
void batt_policy_set_charge_allowed(batt_policy_t *bp, bool allowed);

/* Her ADC/pil orneginde politikayi gunceller:
 *  - Gecerli aralik [2500..4400] mV disindaki olcumleri filtreler; ardisik hatada batt_present=false.
 *  - Ani sicrama korumasi (+/-150 mV) + alpha=1/8 IIR uygular.
 *  - Histerezisli rgb_allowed, low_battery_warn, critical_shutdown bayraklarini gunceller.
 *  - charging -> rgb_brightness_cap (64/255) ve VBUS=0 -> chg_en_pin_high=false garantiler. */
void batt_policy_step(batt_policy_t *bp,
                      uint16_t raw_vbat_mv,
                      bool vbus_present,
                      bool chg_stat_low);

/* Rev 2.2 ICHG kademesini (PB4=ICHG_A, PB11=ICHG_B) mantiksal pin seviyelerine cevirir. */
void batt_ichg_to_pins(batt_ichg_level_t level, bool *ichg_a_high, bool *ichg_b_high);

/* ICHG kademesine karsilik gelen nominal sarj akimini (mA) dondurur. */
uint16_t batt_ichg_level_to_ma(batt_ichg_level_t level);

/* Hedef sarj akimi kademesini ayarlar.
 * BOARD_REV < 22 (Rev 2.1) iken donanim 750 mA sabit oldugundan false dondurur ve BATT_ICHG_750MA korur. */
bool batt_policy_set_ichg(batt_policy_t *bp, batt_ichg_level_t level);

#if defined(BOARD_REV) && (BOARD_REV >= 22) && !defined(HOST_TEST)
/* Rev 2.2 donaniminda PB4 (ICHG_A) ve PB11 (ICHG_B) pinlerini surer. */
void batt_hw_apply_ichg(batt_ichg_level_t level);
#endif

#endif /* KLAVYE_BATT_POLICY_H */
