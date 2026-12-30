#include "layer_leds.h"
#include "board_pins.h"   /* BOARD_REV + PIN_PB_LED_* */

/* ------------------------------------------------------------------------- */
/* Saf charlieplex tablosu (her BOARD_REV'de derlenir; host testlenebilir)      */
/* ------------------------------------------------------------------------- */

#define CPX_P18 0x1u
#define CPX_P19 0x2u
#define CPX_P20 0x4u

static const uint8_t k_cpx_dir[LAYER_LEDS_COUNT] = {
    (CPX_P18 | CPX_P19),   /* LED0 */
    (CPX_P18 | CPX_P19),   /* LED1 */
    (CPX_P19 | CPX_P20),   /* LED2 */
    (CPX_P19 | CPX_P20),   /* LED3 */
};
static const uint8_t k_cpx_val[LAYER_LEDS_COUNT] = {
    CPX_P18,               /* LED0: PB18=H, PB19=L */
    CPX_P19,               /* LED1: PB19=H, PB18=L */
    CPX_P19,               /* LED2: PB19=H, PB20=L */
    CPX_P20,               /* LED3: PB20=H, PB19=L */
};

bool layer_leds_cpx_pin_state(uint8_t led_idx, uint8_t *out_dir_mask3, uint8_t *out_val_mask3)
{
    if (led_idx >= LAYER_LEDS_COUNT) {
        if (out_dir_mask3) {
            *out_dir_mask3 = 0u;
        }
        if (out_val_mask3) {
            *out_val_mask3 = 0u;
        }
        return false;
    }
    if (out_dir_mask3) {
        *out_dir_mask3 = k_cpx_dir[led_idx];
    }
    if (out_val_mask3) {
        *out_val_mask3 = k_cpx_val[led_idx];
    }
    return true;
}

bool layer_leds_cpx_next(uint8_t mask4, uint8_t *io_idx)
{
    uint8_t start;
    uint8_t k;

    if (!io_idx) {
        return false;
    }
    mask4 &= 0x0Fu;
    if (mask4 == 0u) {
        return false;
    }
    start = (*io_idx >= LAYER_LEDS_COUNT) ? (uint8_t)(LAYER_LEDS_COUNT - 1u) : *io_idx;
    for (k = 1u; k <= LAYER_LEDS_COUNT; k++) {
        uint8_t cand = (uint8_t)((start + k) % LAYER_LEDS_COUNT);
        if (mask4 & (1u << cand)) {
            *io_idx = cand;
            return true;
        }
    }
    return false;
}

/* ------------------------------------------------------------------------- */
/* Durum                                                                       */
/* ------------------------------------------------------------------------- */

static uint8_t s_mask4   = 0u;
static uint8_t s_scan    = 0u;   /* son surulen LED (charlieplex) */
static uint8_t s_out_dir = 0u;
static uint8_t s_out_val = 0u;

uint8_t layer_leds_get_mask(void)
{
    return s_mask4;
}

void layer_leds_get_cpx_output(uint8_t *out_dir_mask3, uint8_t *out_val_mask3)
{
    if (out_dir_mask3) {
        *out_dir_mask3 = s_out_dir;
    }
    if (out_val_mask3) {
        *out_val_mask3 = s_out_val;
    }
}

#if BOARD_REV >= 22
/* PB21 = MUX_SEL: charlieplex maskesi PB21'i iceremez (derleme zamani guvenlik) */
typedef char layer_leds_cpx_must_not_touch_pb21[((PIN_PB_LEDS_CPX_MASK & PIN_PB_MUX_SEL) == 0u) ? 1 : -1];
#endif

#ifndef HOST_TEST
#include "CH58x_common.h"

#if BOARD_REV >= 22

/* mask3 (bit0=PB18, bit1=PB19, bit2=PB20) -> PB pin maskesi; PB21'e asla uzanmaz */
static uint32_t cpx_to_pins(uint8_t mask3)
{
    uint32_t m = 0u;
    if (mask3 & CPX_P18) {
        m |= PIN_PB_LED_D8;
    }
    if (mask3 & CPX_P19) {
        m |= PIN_PB_LED_D9;
    }
    if (mask3 & CPX_P20) {
        m |= PIN_PB_LED_D10;
    }
    return m & PIN_PB_LEDS_CPX_MASK;
}

static void hw_apply_cpx(uint8_t dir, uint8_t val)
{
    uint32_t out_pins = cpx_to_pins(dir);
    uint32_t hi_pins  = cpx_to_pins((uint8_t)(val & dir));
    uint32_t lo_pins  = out_pins & ~hi_pins;

    /* Gecis aninda hayalet yanma (ghosting) olmasin diye once 3 CPX pinini Hi-Z yap,
     * sonra seviyeleri kur ve aktif pinleri cikis yap. PB21'e ASLA dokunulmaz. */
    GPIOB_ModeCfg(PIN_PB_LEDS_CPX_MASK, GPIO_ModeIN_Floating);
    if (hi_pins) {
        GPIOB_SetBits(hi_pins);
    }
    if (lo_pins) {
        GPIOB_ResetBits(lo_pins);
    }
    if (out_pins) {
        GPIOB_ModeCfg(out_pins, GPIO_ModeOut_PP_5mA);
    }
}

#else /* Rev 2.1: dogrudan 4 pin */

static void hw_apply_direct(uint8_t mask4)
{
    uint32_t set_bits = ((uint32_t)(mask4 & 0x0Fu)) << 18;
    uint32_t clr_bits = ((uint32_t)((~mask4) & 0x0Fu)) << 18;

    if (set_bits) {
        GPIOB_SetBits(set_bits);
    }
    if (clr_bits) {
        GPIOB_ResetBits(clr_bits);
    }
}

#endif /* BOARD_REV */
#endif /* HOST_TEST */

/* ------------------------------------------------------------------------- */
/* Genel API                                                                   */
/* ------------------------------------------------------------------------- */

#if BOARD_REV >= 22

/* Mevcut maskeye gore pin durumunu hesaplar ve (donanimda) uygular */
static void cpx_refresh(bool advance)
{
    uint8_t m = (uint8_t)(s_mask4 & 0x0Fu);
    uint8_t dir = 0u;
    uint8_t val = 0u;
    uint8_t idx = s_scan;

    if (m == 0u) {
        /* hepsi Hi-Z */
    } else if ((m & (uint8_t)(m - 1u)) == 0u) {
        /* tek LED: coklama gerekmez, sabit surulur */
        uint8_t k;
        for (k = 0u; k < LAYER_LEDS_COUNT; k++) {
            if (m & (1u << k)) {
                idx = k;
            }
        }
        s_scan = idx;
        (void)layer_leds_cpx_pin_state(idx, &dir, &val);
    } else if (advance) {
        if (layer_leds_cpx_next(m, &idx)) {
            s_scan = idx;
            (void)layer_leds_cpx_pin_state(idx, &dir, &val);
        }
    } else {
        /* set_mask: mevcut tarama LED'i hala yaniksa onu koru, degilse bir sonrakine gec */
        if (!(m & (1u << idx))) {
            (void)layer_leds_cpx_next(m, &idx);
            s_scan = idx;
        }
        (void)layer_leds_cpx_pin_state(s_scan, &dir, &val);
    }

    s_out_dir = dir;
    s_out_val = val;
#ifndef HOST_TEST
    hw_apply_cpx(dir, val);
#endif
}

#endif /* BOARD_REV >= 22 */

void layer_leds_init(void)
{
    s_mask4 = 0u;
    s_scan = 0u;
    s_out_dir = 0u;
    s_out_val = 0u;
#ifndef HOST_TEST
#if BOARD_REV >= 22
    hw_apply_cpx(0u, 0u);   /* PB18..PB20 Hi-Z; PB21 (MUX_SEL) dokunulmaz */
#else
    GPIOB_ResetBits(PIN_PB_LEDS_MASK);
    GPIOB_ModeCfg(PIN_PB_LEDS_MASK, GPIO_ModeOut_PP_5mA);
#endif
#endif
}

void layer_leds_set_mask(uint8_t mask4)
{
    s_mask4 = (uint8_t)(mask4 & 0x0Fu);
#if BOARD_REV >= 22
    cpx_refresh(false);
#else
#ifndef HOST_TEST
    hw_apply_direct(s_mask4);
#endif
#endif
}

void layer_leds_set_active_layer(uint8_t layer)
{
    layer_leds_set_mask((layer < LAYER_LEDS_COUNT) ? (uint8_t)(1u << layer) : 0u);
}

void layer_leds_tick(void)
{
#if BOARD_REV >= 22
    cpx_refresh(true);
#endif
}
