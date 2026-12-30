#include "pwr_rails.h"
#include "board_pins.h"   /* BOARD_REV (yalniz makro, host-guvenli) */
#include <string.h>

static void apply_chg_en_safe(pwr_rails_t *p)
{
    bool vbus = p->hal.read_vbus_sense ? p->hal.read_vbus_sense() : false;
    /* Rev 2.1 zorunlu kural: USB (VBUS) yokken CHG_EN (PB7) ASLA HIGH yapilmaz! */
    bool drive_high = (p->charge_inhibited && vbus);

    p->chg_en_pin_high = drive_high;
    if (p->hal.write_chg_disable) {
        p->hal.write_chg_disable(drive_high);
    }
}

void pwr_rails_init(pwr_rails_t *p, const pwr_rails_hal_t *hal)
{
    if (!p || !hal) {
        return;
    }

    memset(p, 0, sizeof(*p));
    p->hal = *hal;

    /* 1. Analog ve 5V boost baslangicta kapali (PB10 once LOW) */
    if (p->hal.write_neopixel_low) {
        p->hal.write_neopixel_low();
    }
    if (p->hal.write_tps_en) {
        p->hal.write_tps_en(false);
    }
    if (p->hal.write_analog_en) {
        p->hal.write_analog_en(false);
    }
    p->analog_on = false;
    p->boost_5v_on = false;

    /* 2. KTM1301TA push-pull & surekli: DIG_EN_N (PB4) daima LOW -> DIG_VCC SUREKLI ACIK */
#if BOARD_REV < 22
    if (p->hal.write_dig_en_n) {
        p->hal.write_dig_en_n(true);
    }
#endif /* Rev 2.2: PB4 = ICHG_A; Q6 donanimsal kalici acik, PB4'e dokunulmaz */
    p->dig_vcc_on = true;

    /* 3. Sarj varsayilan acik (PB7 Hi-Z/LOW) */
    p->charge_inhibited = false;
    apply_chg_en_safe(p);
}

void pwr_rails_set_analog(pwr_rails_t *p, bool enable, uint32_t settle_us)
{
    if (!p) {
        return;
    }

    if (enable) {
        bool was_on = p->analog_on;
        if (p->hal.write_analog_en) {
            p->hal.write_analog_en(true);
        }
        p->analog_on = true;
        if (!was_on && settle_us > 0u && p->hal.delay_us) {
            p->hal.delay_us(settle_us);
        }
    } else {
        if (p->hal.write_analog_en) {
            p->hal.write_analog_en(false);
        }
        p->analog_on = false;
    }
}

bool pwr_rails_set_boost_5v(pwr_rails_t *p, bool enable, uint16_t vbat_mv, uint16_t min_vbat_mv)
{
    if (!p) {
        return false;
    }

    if (enable) {
        /* Pilsiz USB'de veya zayif pilde TPS61023 acilmaz (U33 dogrudan batt+ uzerinde) */
        if (vbat_mv < min_vbat_mv) {
            return false;
        }
        if (p->hal.write_tps_en) {
            p->hal.write_tps_en(true);
        }
        p->boost_5v_on = true;
        return true;
    }

    /* Kapatirken ONCE Neopixel (PB10) LOW, SONRA TPS_EN LOW (U34 geri besleme onlemi) */
    if (p->hal.write_neopixel_low) {
        p->hal.write_neopixel_low();
    }
    if (p->hal.write_tps_en) {
        p->hal.write_tps_en(false);
    }
    p->boost_5v_on = false;
    return true;
}

void pwr_rails_set_charge_enable(pwr_rails_t *p, bool enable)
{
    if (!p) {
        return;
    }

    p->charge_inhibited = !enable;
    apply_chg_en_safe(p);
}

void pwr_rails_poll_safety(pwr_rails_t *p, uint16_t vbat_mv, uint16_t min_vbat_mv)
{
    if (!p) {
        return;
    }

    /* 1. VBUS kesildiyse PB7'yi aninda birak */
    apply_chg_en_safe(p);

    /* 2. Pil ciktiysa veya esik altina indiyse 5V boost'u guvenle kapat */
    if (p->boost_5v_on && vbat_mv < min_vbat_mv) {
        (void)pwr_rails_set_boost_5v(p, false, vbat_mv, min_vbat_mv);
    }

    /* 3. DIG_VCC (KTM1301TA) her zaman acik kalmali */
    if (!p->dig_vcc_on) {
#if BOARD_REV < 22
        if (p->hal.write_dig_en_n) {
            p->hal.write_dig_en_n(true);
        }
#endif
        p->dig_vcc_on = true;
    }
}

bool pwr_rails_vbus_present(const pwr_rails_t *p)
{
    if (!p || !p->hal.read_vbus_sense) {
        return false;
    }
    return p->hal.read_vbus_sense();
}

bool pwr_rails_is_charging(const pwr_rails_t *p)
{
    if (!p || !p->hal.read_vbus_sense || !p->hal.read_chg_stat_low) {
        return false;
    }
    return p->hal.read_vbus_sense() && p->hal.read_chg_stat_low();
}

#ifndef HOST_TEST
#include "board_pins.h"
#include "CH58x_common.h"

static void hw_write_analog_en(bool high)
{
    if (high) {
        GPIOB_SetBits(PIN_PB_ANALOG_PWR_EN);
    } else {
        GPIOB_ResetBits(PIN_PB_ANALOG_PWR_EN);
    }
}

static void hw_write_dig_en_n(bool low)
{
#if BOARD_REV >= 22
    /* Rev 2.2: PB4 = ICHG_A (batt_hw_apply_ichg sahibi); DIG_VCC donanimsal kalici acik */
    (void)low;
#else
    if (low) {
        GPIOB_ResetBits(PIN_PB_DIG_EN_N);
    } else {
        GPIOB_SetBits(PIN_PB_DIG_EN_N);
    }
#endif
}

static void hw_write_tps_en(bool high)
{
    if (high) {
        GPIOB_SetBits(PIN_PB_TPS_EN);
    } else {
        GPIOB_ResetBits(PIN_PB_TPS_EN);
    }
}

static void hw_write_neopixel_low(void)
{
    /* Aktif TMR1 PWM/DMA cikisini once durdur (PA10/PA11 LSE'ye dokunulmaz) */
    TMR1_ITCfg(DISABLE, TMR0_3_IT_DMA_END);
    TMR1_ClearITFlag(TMR0_3_IT_DMA_END);
    TMR1_PWMDisable();
    TMR1_Disable();
    TMR1_DMACfg(DISABLE, 0u, 0u, Mode_Single);
    GPIOB_ResetBits(PIN_PB_NEOPIXEL);
    GPIOB_ModeCfg(PIN_PB_NEOPIXEL, GPIO_ModeOut_PP_5mA);
    GPIOPinRemap(DISABLE, RB_PIN_TMR1);
}

static void hw_write_chg_disable(bool high)
{
    if (high) {
        GPIOB_SetBits(PIN_PB_CHG_EN);
        GPIOB_ModeCfg(PIN_PB_CHG_EN, GPIO_ModeOut_PP_5mA);
    } else {
        /* Yuksek-Z giris: harici R66=100k PD EN'i LOW tutar, geri besleme olmaz */
        GPIOB_ResetBits(PIN_PB_CHG_EN);
        GPIOB_ModeCfg(PIN_PB_CHG_EN, GPIO_ModeIN_Floating);
    }
}

static bool hw_read_vbus_sense(void)
{
    return GPIOB_ReadPortPin(PIN_PB_VBUS_SENSE) != 0u;
}

static bool hw_read_chg_stat_low(void)
{
    return GPIOB_ReadPortPin(PIN_PB_CHG_STAT) == 0u;
}

static void hw_delay_us(uint32_t us)
{
    while (us > 50000u) {
        mDelayuS(50000u);
        us -= 50000u;
    }
    if (us > 0u) {
        mDelayuS((uint16_t)us);
    }
}

static const pwr_rails_hal_t s_ch585_hal = {
    .write_analog_en   = hw_write_analog_en,
    .write_dig_en_n    = hw_write_dig_en_n,
    .write_tps_en      = hw_write_tps_en,
    .write_neopixel_low = hw_write_neopixel_low,
    .write_chg_disable = hw_write_chg_disable,
    .read_vbus_sense   = hw_read_vbus_sense,
    .read_chg_stat_low = hw_read_chg_stat_low,
    .delay_us          = hw_delay_us
};

const pwr_rails_hal_t *pwr_rails_ch585_hal(void)
{
    return &s_ch585_hal;
}
#endif /* !HOST_TEST */
