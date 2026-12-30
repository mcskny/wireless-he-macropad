#ifndef KLAVYE_PWR_RAILS_H
#define KLAVYE_PWR_RAILS_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Adim 5: Guc raylari ve Rev 2.1 + KTM1301TA guvenlik katmani.
 *
 * Donanim HAL geri cagrilari uzerinden soyutlanmistir; boylece hem CH585'te
 * hem host birim testlerinde birebir ayni guvenlik kurallari dogrulanir.
 *
 * Zorunlu degismezler:
 *  1. DIG_EN_N (PB4): KTM1301TA push-pull ve surekli oldugu icin daima LOW
 *     tutulur (DIG_VCC hic kapatilmaz).
 *  2. CHG_EN (PB7): VBUS_SENSE (PB9) == 0 iken ASLA HIGH surulmez (Hi-Z / LOW).
 *  3. TPS_EN (PB17): Pil gerilimi yetersizse (< PWR_VBAT_BOOST_MIN_MV) acilmaz;
 *     kapatilirken ONCE Neopixel (PB10) LOW yapilir, SONRA TPS_EN LOW yapilir.
 *  4. ANALOG_PWR_EN (PB16): Aktif YUKSEK (U37 LP5907); acilista oturma suresi beklenir.
 *  5. CHG_STAT (PB8): Dahili pull-up acik; VBUS==1 ve PB8==0 iken sarj aktif.
 */

typedef struct {
    void (*write_analog_en)(bool high);   /* PB16: true=HIGH (ACIK), false=LOW (KAPALI) */
    void (*write_dig_en_n)(bool low);     /* PB4:  true=LOW (DIG_VCC ACIK), false=HIGH */
    void (*write_tps_en)(bool high);      /* PB17: true=HIGH (5V ACIK), false=LOW (KAPALI) */
    void (*write_neopixel_low)(void);     /* PB10 = LOW (5V kapatilmadan once zorunlu) */
    void (*write_chg_disable)(bool high); /* PB7:  true=HIGH (sarj KAPALI), false=Hi-Z/LOW (sarj ACIK) */
    bool (*read_vbus_sense)(void);        /* PB9:  true=USB 5V var */
    bool (*read_chg_stat_low)(void);      /* PB8:  true=CHG_STAT LOW (sarj oluyor) */
    void (*delay_us)(uint32_t us);        /* Oturma beklemesi */
} pwr_rails_hal_t;

typedef struct {
    pwr_rails_hal_t hal;
    bool analog_on;
    bool dig_vcc_on;
    bool boost_5v_on;
    bool charge_inhibited;                /* Kullanici/politika sarji kapatmak istiyor mu */
    bool chg_en_pin_high;                 /* PB7 gercekte HIGH suruluyor mu */
} pwr_rails_t;

/* Guc rayi yoneticisini verilen HAL ile baslatir; DIG_VCC acik, analog/5V kapali, CHG_EN guvenli. */
void pwr_rails_init(pwr_rails_t *p, const pwr_rails_hal_t *hal);

/* LP5907 (VCC_ANALOG) rayini acar/kapatir; acilista settle_us kadar bekler. */
void pwr_rails_set_analog(pwr_rails_t *p, bool enable, uint32_t settle_us);

/* TPS61023 (5V RGB boost) rayini acar/kapatir.
 * Acma istegi vbat_mv < min_vbat_mv ise reddedilir (false doner).
 * Kapatirken ONCE write_neopixel_low(), SONRA write_tps_en(false) cagirilir. */
bool pwr_rails_set_boost_5v(pwr_rails_t *p, bool enable, uint16_t vbat_mv, uint16_t min_vbat_mv);

/* BQ25300 sarj izni (enable=true: sarj acik; enable=false: sarji kapatma istegi).
 * VBUS yokken PB7 ASLA HIGH surulmez; VBUS geri gelirse poll_safety icinde uygulanir. */
void pwr_rails_set_charge_enable(pwr_rails_t *p, bool enable);

/* Periyodik guvenlik denetimi (ana donguden cagirilir):
 *  - VBUS kesildiyse PB7'yi aninda serbest birakir (geri besleme onlemi).
 *  - Pil cok dustuyse veya yoksa 5V boost'u guvenle kapatir.
 *  - DIG_VCC'nin acik kaldigini dogrular. */
void pwr_rails_poll_safety(pwr_rails_t *p, uint16_t vbat_mv, uint16_t min_vbat_mv);

bool pwr_rails_vbus_present(const pwr_rails_t *p);
bool pwr_rails_is_charging(const pwr_rails_t *p);

#ifndef HOST_TEST
/* CH585 donanim HAL tablosunu dondurur. */
const pwr_rails_hal_t *pwr_rails_ch585_hal(void);
#endif

#endif /* KLAVYE_PWR_RAILS_H */
