#include "batt_policy.h"
#include <stddef.h>
#include <string.h>

typedef struct {
    uint16_t mv;
    uint8_t  pct;
} ocv_point_t;

/*
 * Tek hucre Li-ion 18650 parcali dogrusal OCV -> yuzde tablosu.
 * NOT: Yuksuz OCV yaklasimidir (dogrulanmadi).
 */
static const ocv_point_t s_ocv_table[] = {
    { 3000u,   0u },
    { 3300u,   5u },
    { 3500u,  15u },
    { 3650u,  35u },
    { 3750u,  55u },
    { 3850u,  75u },
    { 4000u,  90u },
    { 4150u,  98u },
    { 4200u, 100u }
};

uint8_t batt_mv_to_percent(uint16_t mv)
{
    size_t i;
    size_t n = sizeof(s_ocv_table) / sizeof(s_ocv_table[0]);

    if (mv < BATT_VALID_MIN_MV || mv > BATT_VALID_MAX_MV) {
        return BATT_PERCENT_UNKNOWN;
    }
    if (mv <= s_ocv_table[0].mv) {
        return s_ocv_table[0].pct;
    }
    if (mv >= s_ocv_table[n - 1u].mv) {
        return s_ocv_table[n - 1u].pct;
    }

    for (i = 0u; i + 1u < n; i++) {
        uint16_t mv0 = s_ocv_table[i].mv;
        uint16_t mv1 = s_ocv_table[i + 1u].mv;
        if (mv >= mv0 && mv <= mv1) {
            uint32_t p0   = s_ocv_table[i].pct;
            uint32_t p1   = s_ocv_table[i + 1u].pct;
            uint32_t span = (uint32_t)(mv1 - mv0);
            uint32_t num  = (uint32_t)(mv - mv0) * (p1 - p0) + (span / 2u);
            return (uint8_t)(p0 + (num / span));
        }
    }

    return BATT_PERCENT_UNKNOWN;
}

static void update_chg_pin_state(batt_policy_t *bp)
{
    /* Rev 2.1 zorunlu guvenlik kurali: VBUS yokken PB7 CHG_EN ASLA HIGH surulmez. */
    bp->chg_en_pin_high = (!bp->charge_allowed && bp->vbus_present);
}

void batt_policy_init(batt_policy_t *bp)
{
    if (!bp) {
        return;
    }
    memset(bp, 0, sizeof(*bp));
    bp->charge_allowed     = true;
    bp->percent            = BATT_PERCENT_UNKNOWN;
    bp->rgb_brightness_cap = 255u;
    bp->ichg_level         = BATT_ICHG_750MA;
}

void batt_policy_set_charge_allowed(batt_policy_t *bp, bool allowed)
{
    if (!bp) {
        return;
    }
    bp->charge_allowed = allowed;
    update_chg_pin_state(bp);
}

static uint16_t clamp_step_mv(uint16_t prev_mv, uint16_t raw_mv)
{
    int32_t diff = (int32_t)raw_mv - (int32_t)prev_mv;

    if (diff > (int32_t)BATT_MAX_STEP_MV) {
        return (uint16_t)(prev_mv + BATT_MAX_STEP_MV);
    }
    if (diff < -(int32_t)BATT_MAX_STEP_MV) {
        return (uint16_t)(prev_mv - BATT_MAX_STEP_MV);
    }
    return raw_mv;
}

void batt_policy_step(batt_policy_t *bp,
                      uint16_t raw_vbat_mv,
                      bool vbus_present,
                      bool chg_stat_low)
{
    bool sample_valid;

    if (!bp) {
        return;
    }

    bp->raw_mv       = raw_vbat_mv;
    bp->vbus_present = vbus_present;

    sample_valid = (raw_vbat_mv >= BATT_VALID_MIN_MV && raw_vbat_mv <= BATT_VALID_MAX_MV);

    if (sample_valid) {
        bp->invalid_streak = 0u;
        if (!bp->initialized || !bp->batt_present) {
            bp->filtered_mv  = raw_vbat_mv;
            bp->filt_acc     = ((uint32_t)raw_vbat_mv) << BATT_IIR_SHIFT;
            bp->initialized  = true;
            bp->batt_present = true;
        } else {
            uint16_t clamped = clamp_step_mv(bp->filtered_mv, raw_vbat_mv);
            uint32_t half    = 1u << (BATT_IIR_SHIFT - 1u);
            uint32_t prev    = (bp->filt_acc + half) >> BATT_IIR_SHIFT;
            bp->filt_acc     = bp->filt_acc - prev + (uint32_t)clamped;
            bp->filtered_mv  = (uint16_t)((bp->filt_acc + half) >> BATT_IIR_SHIFT);
        }
    } else {
        if (!bp->initialized) {
            bp->batt_present = false;
            bp->filtered_mv  = 0u;
            bp->filt_acc     = 0u;
        } else if (bp->batt_present) {
            if (bp->invalid_streak < 255u) {
                bp->invalid_streak++;
            }
            if (bp->invalid_streak >= BATT_INVALID_CONFIRM_COUNT) {
                bp->batt_present = false;
                bp->initialized  = false;
                bp->filtered_mv  = 0u;
                bp->filt_acc     = 0u;
            }
        }
    }

    if (!bp->batt_present) {
        bp->percent           = BATT_PERCENT_UNKNOWN;
        bp->rgb_allowed       = false;
        bp->low_battery_warn  = false;
        bp->critical_shutdown = false;
    } else {
        bp->percent = batt_mv_to_percent(bp->filtered_mv);

        /* TPS61023 5V boost izni: >=3200 mV acilir, <3100 mV kesilir (100 mV histerezis) */
        if (!bp->rgb_allowed && bp->filtered_mv >= BATT_RGB_ON_MV) {
            bp->rgb_allowed = true;
        } else if (bp->rgb_allowed && bp->filtered_mv < BATT_RGB_OFF_MV) {
            bp->rgb_allowed = false;
        }

        /* Dusuk pil uyarisi: <3300 mV set, >=3400 mV temizlenir */
        if (bp->filtered_mv < BATT_LOW_WARN_SET_MV) {
            bp->low_battery_warn = true;
        } else if (bp->filtered_mv >= BATT_LOW_WARN_CLEAR_MV) {
            bp->low_battery_warn = false;
        }

        /* Kritik dusuk uyarisi: yalniz VBUS=0 iken <3050 mV set; VBUS=1 veya >=3150 mV temizlenir */
        if (vbus_present) {
            bp->critical_shutdown = false;
        } else if (bp->filtered_mv < BATT_CRITICAL_SET_MV) {
            bp->critical_shutdown = true;
        } else if (bp->filtered_mv >= BATT_CRITICAL_CLEAR_MV) {
            bp->critical_shutdown = false;
        }
    }

    bp->charging = (vbus_present && chg_stat_low);
    bp->rgb_brightness_cap = bp->charging
                             ? (uint8_t)BOARD_RGB_MAX_BRIGHTNESS_CHARGING
                             : 255u;
    update_chg_pin_state(bp);
}

void batt_ichg_to_pins(batt_ichg_level_t level, bool *ichg_a_high, bool *ichg_b_high)
{
    uint8_t code = (uint8_t)level;
    if (code > (uint8_t)BATT_ICHG_1500MA) {
        code = (uint8_t)BATT_ICHG_750MA;
    }
    if (ichg_a_high) {
        *ichg_a_high = ((code & 0x01u) != 0u);
    }
    if (ichg_b_high) {
        *ichg_b_high = ((code & 0x02u) != 0u);
    }
}

uint16_t batt_ichg_level_to_ma(batt_ichg_level_t level)
{
    switch (level) {
    case BATT_ICHG_400MA:  return 400u;
    case BATT_ICHG_750MA:  return 750u;
    case BATT_ICHG_1150MA: return 1150u;
    case BATT_ICHG_1500MA: return 1500u;
    default:               return 750u;
    }
}

bool batt_policy_set_ichg(batt_policy_t *bp, batt_ichg_level_t level)
{
    if (!bp) {
        return false;
    }
#if defined(BOARD_REV) && (BOARD_REV >= 22)
    if ((uint8_t)level > (uint8_t)BATT_ICHG_1500MA) {
        return false;
    }
    bp->ichg_level = level;
    return true;
#else
    /* Rev 2.1'de sarj akimi R29 ile donanimsal ~750 mA sabittir */
    (void)level;
    bp->ichg_level = BATT_ICHG_750MA;
    return false;
#endif
}

#if defined(BOARD_REV) && (BOARD_REV >= 22) && !defined(HOST_TEST)
#include "board_pins.h"
#include "CH58x_common.h"

void batt_hw_apply_ichg(batt_ichg_level_t level)
{
    bool a_high = false;
    bool b_high = false;

    batt_ichg_to_pins(level, &a_high, &b_high);

    if (a_high) {
        GPIOB_SetBits(PIN_PB_ICHG_A);
    } else {
        GPIOB_ResetBits(PIN_PB_ICHG_A);
    }
    if (b_high) {
        GPIOB_SetBits(PIN_PB_ICHG_B);
    } else {
        GPIOB_ResetBits(PIN_PB_ICHG_B);
    }
    GPIOB_ModeCfg(PIN_PB_ICHG_A | PIN_PB_ICHG_B, GPIO_ModeOut_PP_5mA);
}
#endif /* BOARD_REV >= 22 && !HOST_TEST */
