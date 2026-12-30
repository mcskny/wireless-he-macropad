#include "encoder.h"

/*
 * Gecis tablosu, indeks = (prev_ab << 2) | cur_ab.
 * CW : 3->1, 1->0, 0->2, 2->3  (11 -> 01 -> 00 -> 10 -> 11)  => +1
 * CCW: 3->2, 2->0, 0->1, 1->3                                => -1
 */
static const int8_t k_trans[16] = {
    /* prev=0 (00) */  0, -1, +1,  0,   /* cur 00,01,10,11 */
    /* prev=1 (01) */ +1,  0,  0, -1,
    /* prev=2 (10) */ -1,  0,  0, +1,
    /* prev=3 (11) */  0, +1, -1,  0,
};

int8_t encoder_step_ab(uint8_t prev_ab, uint8_t cur_ab)
{
    return k_trans[((prev_ab & 3u) << 2) | (cur_ab & 3u)];
}

static uint8_t clamp_spd(uint8_t s)
{
    return (s >= 1u && s <= 4u) ? s : 4u;
}

void encoder_init(encoder_t *e, uint8_t steps_per_detent, uint8_t initial_ab)
{
    if (!e) {
        return;
    }
    e->prev_ab          = (uint8_t)(initial_ab & 3u);
    e->steps_per_detent = clamp_spd(steps_per_detent);
    e->sub_steps        = 0;
    e->delta            = 0;
    e->invalid_count    = 0u;
}

void encoder_set_steps_per_detent(encoder_t *e, uint8_t steps_per_detent)
{
    if (!e || steps_per_detent < 1u || steps_per_detent > 4u) {
        return;
    }
    e->steps_per_detent = steps_per_detent;
    e->sub_steps        = 0;
}

static void add_delta_sat(encoder_t *e, int8_t d)
{
    if (d > 0) {
        if (e->delta < INT16_MAX) {
            e->delta++;
        }
    } else if (d < 0) {
        if (e->delta > INT16_MIN) {
            e->delta--;
        }
    }
}

void encoder_update(encoder_t *e, uint8_t cur_ab)
{
    uint8_t cur;
    int8_t step;

    if (!e) {
        return;
    }
    cur = (uint8_t)(cur_ab & 3u);
    if (cur == e->prev_ab) {
        return;
    }

    step = encoder_step_ab(e->prev_ab, cur);
    e->prev_ab = cur;   /* gecersiz sicramada da yeni durumdan devam et (yeniden senkron) */

    if (step == 0) {
        e->invalid_count++;
        e->sub_steps = 0;   /* gecersiz sicrama: kismi centik birikimini at */
        return;
    }

    e->sub_steps = (int8_t)(e->sub_steps + step);
    if (e->sub_steps >= (int8_t)e->steps_per_detent) {
        e->sub_steps = (int8_t)(e->sub_steps - (int8_t)e->steps_per_detent);
        add_delta_sat(e, +1);
    } else if (e->sub_steps <= -(int8_t)e->steps_per_detent) {
        e->sub_steps = (int8_t)(e->sub_steps + (int8_t)e->steps_per_detent);
        add_delta_sat(e, -1);
    }
}

int16_t encoder_consume_delta(encoder_t *e)
{
    int16_t d;

    if (!e) {
        return 0;
    }
    d = e->delta;
    e->delta = 0;
    return d;
}

/* ------------------------------------------------------------------------- */

void btn_debounce_init(btn_debounce_t *b, uint32_t debounce_ms, uint32_t long_ms)
{
    if (!b) {
        return;
    }
    b->debounce_ms   = debounce_ms ? debounce_ms : BOARD_BTN_DEBOUNCE_MS;
    b->long_ms       = long_ms ? long_ms : BOARD_BTN_LONG_PRESS_MS;
    b->change_ms     = 0u;
    b->press_ms      = 0u;
    b->raw           = false;
    b->stable        = false;
    b->long_fired    = false;
    b->just_pressed  = false;
    b->just_released = false;
    b->long_press    = false;
    b->held          = false;
}

void btn_debounce_update(btn_debounce_t *b, bool pressed_raw, uint32_t now_ms)
{
    if (!b) {
        return;
    }

    b->just_pressed  = false;
    b->just_released = false;
    b->long_press    = false;

    if (pressed_raw != b->raw) {
        b->raw       = pressed_raw;
        b->change_ms = now_ms;
    }

    /* Ham durum debounce suresi boyunca degismediyse kararli duruma al (32-bit sarma guvenli) */
    if (b->raw != b->stable && (uint32_t)(now_ms - b->change_ms) >= b->debounce_ms) {
        b->stable = b->raw;
        b->held   = b->stable;
        if (b->stable) {
            b->just_pressed = true;
            b->press_ms     = now_ms;
            b->long_fired   = false;
        } else {
            b->just_released = true;
            b->long_fired    = false;
        }
    }

    if (b->stable && !b->long_fired && (uint32_t)(now_ms - b->press_ms) >= b->long_ms) {
        b->long_fired = true;
        b->long_press = true;
    }
}

#ifndef HOST_TEST

#include "board_pins.h"
#include "CH58x_common.h"

void encoder_gpio_init(void)
{
    /* RC filtreli A/B; dahili PU (harici PU yoksa gerekli; varligi doğrulanmadı) */
    GPIOB_ModeCfg(PIN_PB_ENC_A | PIN_PB_ENC_B, GPIO_ModeIN_PU);
}

uint8_t encoder_read_ab_hw(void)
{
    uint32_t pins = R32_PB_PIN;   /* tek atomik okuma: A/B ayni ornekten */
    uint8_t a = ((pins & PIN_PB_ENC_A) != 0u) ? 1u : 0u;
    uint8_t b = ((pins & PIN_PB_ENC_B) != 0u) ? 1u : 0u;
    return (uint8_t)((a << 1) | b);
}

#endif /* HOST_TEST */
