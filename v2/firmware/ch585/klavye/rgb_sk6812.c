#include "rgb_sk6812.h"
#include "board_config.h"
#include <string.h>

#ifndef BOARD_RGB_MAX_BRIGHTNESS_CHARGING
#define BOARD_RGB_MAX_BRIGHTNESS_CHARGING   64u
#endif

#ifndef PWR_VBAT_BOOST_MIN_MV
#define PWR_VBAT_BOOST_MIN_MV               RGB_VBAT_ON_MV_DEFAULT
#endif

static uint8_t scale_u8(uint8_t val, uint8_t scale)
{
    return (uint8_t)(((uint32_t)val * (uint32_t)scale + 127u) / 255u);
}

static uint8_t lerp_u8(uint8_t a, uint8_t b, uint8_t t)
{
    int32_t diff = (int32_t)b - (int32_t)a;
    int32_t num  = diff * (int32_t)t;
    int32_t delta = (num >= 0) ? ((num + 127) / 255) : ((num - 127) / 255);
    int32_t out  = (int32_t)a + delta;
    if (out < 0) {
        return 0u;
    }
    if (out > 255) {
        return 255u;
    }
    return (uint8_t)out;
}

static uint8_t smoothstep_u8(uint8_t t)
{
    /* S(t) = 3*t^2 - 2*t^3 (t in 0..255), monoton ve yumusak nefes egrisi */
    uint32_t tu = (uint32_t)t;
    uint32_t num = tu * tu * (765u - (2u * tu)) + 32512u;
    uint32_t res = num / 65025u;
    return (res > 255u) ? 255u : (uint8_t)res;
}

static rgb_color_t hsv_to_rgb(uint16_t hue1536, uint8_t sat, uint8_t val)
{
    rgb_color_t out;
    uint16_t h = (uint16_t)(hue1536 % 1536u);
    uint8_t region = (uint8_t)(h >> 8);
    uint8_t rem = (uint8_t)(h & 0xFFu);
    uint8_t p;
    uint8_t q;
    uint8_t t;

    if (sat == 0u) {
        out.r = val;
        out.g = val;
        out.b = val;
        return out;
    }

    p = (uint8_t)(((uint32_t)val * (255u - (uint32_t)sat) + 127u) / 255u);
    q = (uint8_t)(((uint32_t)val * (255u - (((uint32_t)sat * (uint32_t)rem + 127u) / 255u)) + 127u) / 255u);
    t = (uint8_t)(((uint32_t)val * (255u - (((uint32_t)sat * (255u - (uint32_t)rem) + 127u) / 255u)) + 127u) / 255u);

    switch (region) {
    case 0u:
        out.r = val; out.g = t;   out.b = p;
        break;
    case 1u:
        out.r = q;   out.g = val; out.b = p;
        break;
    case 2u:
        out.r = p;   out.g = val; out.b = t;
        break;
    case 3u:
        out.r = p;   out.g = q;   out.b = val;
        break;
    case 4u:
        out.r = t;   out.g = p;   out.b = val;
        break;
    default:
        out.r = val; out.g = p;   out.b = q;
        break;
    }
    return out;
}

static uint32_t hash_u32(uint32_t x)
{
    x = (x ^ 61u) ^ (x >> 16);
    x = x + (x << 3);
    x = x ^ (x >> 4);
    x = x * 0x27D4EB2Du;
    x = x ^ (x >> 15);
    return x;
}

rgb_timing_t rgb_calc_timing(uint32_t sysclk_hz)
{
    rgb_timing_t t;
    uint64_t clk;

    if (sysclk_hz < 4000000u) {
        sysclk_hz = RGB_SYSCLK_DEFAULT_HZ;
    }
    clk = (uint64_t)sysclk_hz;

    /* 800 kHz bit periyodu (1250 ns), t0h ~352 ns, t1h ~600 ns.
     * 62.4 MHz'de: period=78 (1250 ns), t0h=22 (352.6 ns), t1h=37 (592.9 ns).
     * sim/src/ws2812.rs: esik 450 ns, T0H/T1H 150..750 ns, T1L 350..900 ns, T0L 650..1200 ns. */
    t.period = (uint32_t)((clk + (RGB_BITRATE_HZ / 2u)) / RGB_BITRATE_HZ);
    t.t0h    = (uint32_t)((clk * 352ULL + 500000000ULL) / 1000000000ULL);
    t.t1h    = (uint32_t)((clk * 600ULL + 500000000ULL) / 1000000000ULL);

    if (t.period < 4u) {
        t.period = 4u;
    }
    if (t.t0h < 1u) {
        t.t0h = 1u;
    }
    if (t.t1h <= t.t0h) {
        t.t1h = t.t0h + 1u;
    }
    if (t.t1h >= t.period) {
        t.t1h = t.period - 1u;
    }
    return t;
}

uint8_t rgb_effective_brightness(uint8_t user_brightness,
                                 bool charging,
                                 uint8_t max_charging_brightness)
{
    if (charging && user_brightness > max_charging_brightness) {
        return max_charging_brightness;
    }
    return user_brightness;
}

size_t rgb_encode_dma_words(const rgb_color_t leds[RGB_LED_COUNT],
                            uint8_t brightness,
                            uint32_t t0h,
                            uint32_t t1h,
                            uint32_t *out_words,
                            size_t max_words)
{
    size_t pos = 0u;
    unsigned i;

    if (!leds || !out_words || max_words < RGB_DMA_WORDS) {
        return 0u;
    }

    for (i = 0u; i < RGB_LED_COUNT; i++) {
        uint8_t grb[3];
        unsigned byte_idx;

        /* SK6812 / WS2812 tel sirasi: G, R, B (her bayt MSB once) */
        grb[0] = scale_u8(leds[i].g, brightness);
        grb[1] = scale_u8(leds[i].r, brightness);
        grb[2] = scale_u8(leds[i].b, brightness);

        for (byte_idx = 0u; byte_idx < 3u; byte_idx++) {
            uint8_t val = grb[byte_idx];
            uint8_t mask = 0x80u;
            while (mask != 0u) {
                out_words[pos++] = ((val & mask) != 0u) ? t1h : t0h;
                mask >>= 1;
            }
        }
    }

    /* Reset / latch icin RGB_RESET_WORDS adet 0 duty sozcugu (80 * 1.25 = 100 us) */
    for (i = 0u; i < RGB_RESET_WORDS; i++) {
        out_words[pos++] = 0u;
    }

    return pos;
}

void rgb_engine_init(rgb_engine_t *eng)
{
    if (!eng) {
        return;
    }

    memset(eng, 0, sizeof(*eng));
    eng->mode                    = RGB_MODE_OFF;
    eng->power_enable            = false;
    eng->brightness              = 128u;
    eng->max_brightness_charging = (uint8_t)BOARD_RGB_MAX_BRIGHTNESS_CHARGING;
    eng->active_layer            = 0u;
    eng->breath_period_ms        = 3000u;
    eng->reactive_decay_ms       = 400u;

    eng->static_color.r = 0u;
    eng->static_color.g = 180u;
    eng->static_color.b = 255u;

    /* 4 katman icin ayirt edilebilir varsayilan renkler */
    eng->layer_colors[0].r = 0u;   eng->layer_colors[0].g = 180u; eng->layer_colors[0].b = 255u; /* Camgobegi */
    eng->layer_colors[1].r = 0u;   eng->layer_colors[1].g = 220u; eng->layer_colors[1].b = 90u;  /* Yesil */
    eng->layer_colors[2].r = 255u; eng->layer_colors[2].g = 140u; eng->layer_colors[2].b = 0u;   /* Kehribar */
    eng->layer_colors[3].r = 220u; eng->layer_colors[3].g = 40u;  eng->layer_colors[3].b = 200u; /* Mor */

    eng->reactive_base.r = 8u;
    eng->reactive_base.g = 12u;
    eng->reactive_base.b = 24u;

    eng->reactive_hit.r = 255u;
    eng->reactive_hit.g = 255u;
    eng->reactive_hit.b = 255u;
}

void rgb_engine_set_mode(rgb_engine_t *eng, rgb_mode_t mode)
{
    if (!eng) {
        return;
    }
    eng->mode = mode;
}

void rgb_engine_set_power(rgb_engine_t *eng, bool enable)
{
    if (!eng) {
        return;
    }
    eng->power_enable = enable;
}

void rgb_engine_set_brightness(rgb_engine_t *eng, uint8_t brightness)
{
    if (!eng) {
        return;
    }
    eng->brightness = brightness;
}

void rgb_engine_set_max_charging_brightness(rgb_engine_t *eng, uint8_t max_brightness)
{
    if (!eng) {
        return;
    }
    eng->max_brightness_charging = max_brightness;
}

void rgb_engine_set_static_color(rgb_engine_t *eng, rgb_color_t color)
{
    if (!eng) {
        return;
    }
    eng->static_color = color;
}

void rgb_engine_set_layer(rgb_engine_t *eng, uint8_t layer)
{
    if (!eng || layer >= RGB_LAYER_COUNT) {
        return;
    }
    eng->active_layer = layer;
}

void rgb_engine_set_layer_color(rgb_engine_t *eng, uint8_t layer, rgb_color_t color)
{
    if (!eng || layer >= RGB_LAYER_COUNT) {
        return;
    }
    eng->layer_colors[layer] = color;
}

uint16_t rgb_speed_to_period_ms(uint8_t speed_pct)
{
    uint32_t ms;

    if (speed_pct == 0u) {
        return 3000u;
    }
    if (speed_pct > 100u) {
        speed_pct = 100u;
    }
    ms = 3000u - ((uint32_t)speed_pct * 25u);
    return (ms < 300u) ? 300u : (uint16_t)ms;
}

void rgb_engine_set_breath_period(rgb_engine_t *eng, uint16_t period_ms)
{
    if (!eng) {
        return;
    }
    if (period_ms < 200u) {
        period_ms = 200u;
    }
    eng->breath_period_ms = period_ms;
}

void rgb_engine_set_effect_flags(rgb_engine_t *eng, uint8_t flags)
{
    if (!eng) {
        return;
    }
    eng->effect_flags = (uint8_t)(flags & (RGB_EFFECT_FLAG_COLORFUL | RGB_EFFECT_FLAG_SWEEP_TURN));
}

void rgb_engine_set_speed(rgb_engine_t *eng, uint8_t speed_pct)
{
    if (!eng) {
        return;
    }
    if (speed_pct > 100u) {
        speed_pct = 100u;
    }
    eng->speed_pct = speed_pct;
    if (speed_pct >= 1u) {
        rgb_engine_set_breath_period(eng, rgb_speed_to_period_ms(speed_pct));
    }
}

void rgb_engine_set_reactive_colors(rgb_engine_t *eng,
                                    rgb_color_t base,
                                    rgb_color_t hit,
                                    uint16_t decay_ms)
{
    if (!eng) {
        return;
    }
    eng->reactive_base     = base;
    eng->reactive_hit      = hit;
    eng->reactive_decay_ms = (decay_ms < 20u) ? 20u : decay_ms;
}

void rgb_engine_render(rgb_engine_t *eng, uint32_t now_ms, uint16_t key_mask)
{
    uint32_t dt_ms = 0u;
    unsigned i;

    if (!eng) {
        return;
    }

    if (eng->last_render_valid) {
        dt_ms = (uint32_t)(now_ms - eng->last_render_ms);
    } else {
        eng->last_render_valid = true;
    }
    eng->last_render_ms = now_ms;

    switch (eng->mode) {
    case RGB_MODE_OFF:
        memset(eng->frame, 0, sizeof(eng->frame));
        memset(eng->reactive_rem_ms, 0, sizeof(eng->reactive_rem_ms));
        break;

    case RGB_MODE_STATIC:
        for (i = 0u; i < RGB_LED_COUNT; i++) {
            eng->frame[i] = eng->static_color;
        }
        break;

    case RGB_MODE_BREATHING: {
        uint32_t period = (eng->breath_period_ms >= 200u) ? (uint32_t)eng->breath_period_ms : 200u;
        uint32_t half   = period / 2u;
        uint32_t phase  = now_ms % period;
        uint32_t ramp   = (phase < half) ? phase : (period - phase);
        uint8_t  lin    = (uint8_t)((ramp * 255u + (half / 2u)) / half);
        uint8_t  lvl    = smoothstep_u8(lin);
        rgb_color_t base = ((eng->effect_flags & RGB_EFFECT_FLAG_COLORFUL) != 0u)
                               ? hsv_to_rgb((uint16_t)((((now_ms + half) / period) * 949u) % 1536u),
                                            204u, 255u)
                               : eng->static_color;
        rgb_color_t c;

        c.r = scale_u8(base.r, lvl);
        c.g = scale_u8(base.g, lvl);
        c.b = scale_u8(base.b, lvl);
        for (i = 0u; i < RGB_LED_COUNT; i++) {
            eng->frame[i] = c;
        }
        break;
    }

    case RGB_MODE_LAYER_COLOR: {
        rgb_color_t c = eng->layer_colors[eng->active_layer % RGB_LAYER_COUNT];
        for (i = 0u; i < RGB_LED_COUNT; i++) {
            eng->frame[i] = c;
        }
        break;
    }

    case RGB_MODE_REACTIVE: {
        uint16_t decay = (eng->reactive_decay_ms >= 20u) ? eng->reactive_decay_ms : 20u;
        for (i = 0u; i < RGB_LED_COUNT; i++) {
            uint16_t bit = (uint16_t)(1u << i);
            uint8_t lvl;
            rgb_color_t hit = eng->reactive_hit;

            if ((key_mask & bit) != 0u) {
                if ((eng->prev_key_mask & bit) == 0u) {
                    eng->reactive_hit_seq++;
                    eng->reactive_hue[i] = (uint16_t)((eng->reactive_hit_seq * 949u) % 1536u);
                }
                eng->reactive_rem_ms[i] = decay;
            } else if (dt_ms >= (uint32_t)eng->reactive_rem_ms[i]) {
                eng->reactive_rem_ms[i] = 0u;
            } else {
                eng->reactive_rem_ms[i] = (uint16_t)(eng->reactive_rem_ms[i] - (uint16_t)dt_ms);
            }

            if ((eng->effect_flags & RGB_EFFECT_FLAG_COLORFUL) != 0u) {
                hit = hsv_to_rgb(eng->reactive_hue[i], 204u, 255u);
            }
            lvl = (uint8_t)(((uint32_t)eng->reactive_rem_ms[i] * 255u + (uint32_t)(decay / 2u)) /
                            (uint32_t)decay);
            eng->frame[i].r = lerp_u8(eng->reactive_base.r, hit.r, lvl);
            eng->frame[i].g = lerp_u8(eng->reactive_base.g, hit.g, lvl);
            eng->frame[i].b = lerp_u8(eng->reactive_base.b, hit.b, lvl);
        }
        break;
    }

    case RGB_MODE_WAVE: {
        uint32_t period = (eng->breath_period_ms >= 200u) ? (uint32_t)eng->breath_period_ms : 200u;
        uint32_t half   = period / 2u;
        for (i = 0u; i < RGB_LED_COUNT; i++) {
            uint32_t col   = i % 3u;
            uint32_t row   = i / 3u;
            uint32_t s     = col * 4u + row;
            uint32_t t     = now_ms + (s * period) / 18u;
            uint32_t phase = t % period;
            uint32_t ramp  = (phase < half) ? phase : (period - phase);
            uint8_t  lin   = (uint8_t)((ramp * 255u + (half / 2u)) / half);
            uint8_t  lvl   = smoothstep_u8(lin);
            rgb_color_t base = ((eng->effect_flags & RGB_EFFECT_FLAG_COLORFUL) != 0u)
                                   ? hsv_to_rgb((uint16_t)(((t / period) * 949u) % 1536u),
                                                204u, 255u)
                                   : eng->static_color;
            eng->frame[i].r = scale_u8(base.r, lvl);
            eng->frame[i].g = scale_u8(base.g, lvl);
            eng->frame[i].b = scale_u8(base.b, lvl);
        }
        break;
    }

    case RGB_MODE_RAINBOW: {
        uint32_t period   = (eng->breath_period_ms >= 200u) ? (uint32_t)eng->breath_period_ms : 200u;
        uint32_t base_hue = ((now_ms % period) * 1536u) / period;
        for (i = 0u; i < RGB_LED_COUNT; i++) {
            uint32_t col = i % 3u;
            uint32_t row = i / 3u;
            uint32_t s   = col * 4u + row;
            uint16_t hue = (uint16_t)((base_hue + s * 128u) % 1536u);
            eng->frame[i] = hsv_to_rgb(hue, 255u, 255u);
        }
        break;
    }

    case RGB_MODE_SWEEP: {
        uint32_t period = (eng->breath_period_ms >= 200u) ? (uint32_t)eng->breath_period_ms : 200u;
        uint32_t span   = 12u * 256u;
        uint32_t rad    = 560u;
        uint32_t center = ((now_ms % period) * span) / period;
        for (i = 0u; i < RGB_LED_COUNT; i++) {
            uint32_t col     = i % 3u;
            uint32_t row     = i / 3u;
            uint32_t s       = col * 4u + row;
            uint32_t led_pos = s * 256u;
            uint32_t dist    = (center >= led_pos) ? (center - led_pos) : (led_pos - center);
            if (dist > (span / 2u)) {
                dist = span - dist;
            }
            if (dist < rad) {
                uint8_t lin = (uint8_t)(((rad - dist) * 255u + (rad / 2u)) / rad);
                uint8_t lvl = smoothstep_u8(lin);
                rgb_color_t base = eng->static_color;
                if ((eng->effect_flags & RGB_EFFECT_FLAG_COLORFUL) != 0u) {
                    if ((eng->effect_flags & RGB_EFFECT_FLAG_SWEEP_TURN) != 0u) {
                        base = hsv_to_rgb((uint16_t)(((now_ms / period) * 949u) % 1536u),
                                          204u, 255u);
                    } else {
                        base = hsv_to_rgb((uint16_t)((((now_ms % period) * 1536u) / period + s * 128u) % 1536u),
                                          204u, 255u);
                    }
                }
                eng->frame[i].r = scale_u8(base.r, lvl);
                eng->frame[i].g = scale_u8(base.g, lvl);
                eng->frame[i].b = scale_u8(base.b, lvl);
            } else {
                eng->frame[i].r = 0u;
                eng->frame[i].g = 0u;
                eng->frame[i].b = 0u;
            }
        }
        break;
    }

    case RGB_MODE_SNAKE: {
        static const uint8_t snake_order[RGB_LED_COUNT] = {
            0u, 3u, 6u, 9u, 10u, 7u, 4u, 1u, 2u, 5u, 8u, 11u
        };
        uint32_t period   = (eng->breath_period_ms >= 200u) ? (uint32_t)eng->breath_period_ms : 200u;
        uint32_t span     = RGB_LED_COUNT * 256u;
        uint32_t tail_len = 4u * 256u;
        uint32_t head     = ((now_ms % period) * span) / period;
        uint32_t cycle    = now_ms / period;
        uint32_t base_hue = (cycle * 949u) % 1536u;
        for (i = 0u; i < RGB_LED_COUNT; i++) {
            uint8_t  led     = snake_order[i];
            uint32_t led_pos = i * 256u;
            uint32_t dist    = (head >= led_pos) ? (head - led_pos) : (head + span - led_pos);
            if (dist < tail_len) {
                uint8_t lvl = (uint8_t)(((tail_len - dist) * 255u + (tail_len / 2u)) / tail_len);
                if ((eng->effect_flags & RGB_EFFECT_FLAG_COLORFUL) != 0u) {
                    uint16_t hue = (uint16_t)((base_hue + i * 64u) % 1536u);
                    eng->frame[led] = hsv_to_rgb(hue, 230u, lvl);
                } else {
                    eng->frame[led].r = scale_u8(eng->static_color.r, lvl);
                    eng->frame[led].g = scale_u8(eng->static_color.g, lvl);
                    eng->frame[led].b = scale_u8(eng->static_color.b, lvl);
                }
            } else {
                eng->frame[led].r = 0u;
                eng->frame[led].g = 0u;
                eng->frame[led].b = 0u;
            }
        }
        break;
    }

    case RGB_MODE_STARLIGHT: {
        static const uint8_t groups[2][6] = {
            { 0u, 2u, 4u, 6u, 8u, 10u },
            { 1u, 3u, 5u, 7u, 9u, 11u }
        };
        uint32_t period   = (eng->breath_period_ms >= 200u) ? (uint32_t)eng->breath_period_ms : 200u;
        uint32_t cycle_ms = period / 3u;
        uint32_t cycle;
        uint32_t phase;
        uint32_t ramp;
        uint8_t  lvl;
        uint32_t h;
        uint8_t  ex0;
        uint8_t  ex1;
        uint8_t  slot = 0u;
        const uint8_t *cand;

        if (cycle_ms < 80u) {
            cycle_ms = 80u;
        }
        cycle = now_ms / cycle_ms;
        phase = ((now_ms % cycle_ms) * 255u) / cycle_ms;
        ramp  = (phase < 128u) ? (phase * 2u) : ((255u - phase) * 2u);
        if (ramp > 255u) {
            ramp = 255u;
        }
        lvl  = smoothstep_u8((uint8_t)ramp);
        h    = hash_u32(cycle + 1u);
        ex0  = (uint8_t)(h % 6u);
        ex1  = (uint8_t)((ex0 + 1u + ((h >> 8) % 5u)) % 6u);
        cand = groups[cycle & 1u];

        memset(eng->frame, 0, sizeof(eng->frame));
        for (i = 0u; i < 6u; i++) {
            if (i != (unsigned)ex0 && i != (unsigned)ex1) {
                uint8_t  led = cand[i];
                uint16_t hue = (uint16_t)((cycle * 949u + (uint32_t)slot * 384u) % 1536u);
                eng->frame[led] = hsv_to_rgb(hue, 200u, lvl);
                slot++;
            }
        }
        break;
    }

    default:
        memset(eng->frame, 0, sizeof(eng->frame));
        break;
    }
    eng->prev_key_mask = key_mask;
}

uint16_t rgb_estimate_current_ma(const rgb_color_t leds[RGB_LED_COUNT],
                                 uint8_t effective_brightness,
                                 bool boost_on)
{
    uint32_t sum_channels = 0u;
    uint32_t active_ma;
    uint32_t quiescent_ma;
    unsigned i;

    if (!boost_on || !leds) {
        return 0u;
    }

    for (i = 0u; i < RGB_LED_COUNT; i++) {
        sum_channels += (uint32_t)scale_u8(leds[i].r, effective_brightness);
        sum_channels += (uint32_t)scale_u8(leds[i].g, effective_brightness);
        sum_channels += (uint32_t)scale_u8(leds[i].b, effective_brightness);
    }

    /* dogrulanmadi: kanal basi 12 mA + LED basi 1 mA bosta akim yaklasimi */
    active_ma    = (sum_channels * RGB_EST_CHANNEL_MAX_MA + 127u) / 255u;
    quiescent_ma = RGB_LED_COUNT * RGB_EST_QUIESCENT_MA_PER_LED;

    return (uint16_t)(active_ma + quiescent_ma);
}

uint16_t rgb_estimate_vbat_current_ma(uint16_t rail_5v_ma, uint16_t vbat_mv)
{
    uint32_t num;
    uint32_t den;

    if (rail_5v_ma == 0u || vbat_mv == 0u) {
        return 0u;
    }

    /* dogrulanmadi: I_bat = I_5V * (5000 / Vbat_mV) / 0.85 */
    num = (uint32_t)rail_5v_ma * 5000u * 100u;
    den = (uint32_t)vbat_mv * RGB_EST_BOOST_EFF_PCT;
    return (uint16_t)((num + (den / 2u)) / den);
}

/* --- Surucu + 5V TPS61023 guvenlik katmani --- */

static void delay_us_any(rgb_sk6812_t *drv, uint32_t us)
{
    if (us == 0u) {
        return;
    }
    if (drv->hal.delay_us) {
        drv->hal.delay_us(us);
    } else if (drv->pwr && drv->pwr->hal.delay_us) {
        drv->pwr->hal.delay_us(us);
    }
}

void rgb_sk6812_init(rgb_sk6812_t *drv,
                     pwr_rails_t *pwr,
                     const rgb_sk6812_hal_t *hal,
                     uint32_t sysclk_hz)
{
    if (!drv) {
        return;
    }

    memset(drv, 0, sizeof(*drv));
    rgb_engine_init(&drv->engine);
    drv->timing          = rgb_calc_timing(sysclk_hz);
    drv->pwr             = pwr;
    drv->min_vbat_mv     = PWR_VBAT_BOOST_MIN_MV;
    drv->min_vbat_off_mv = RGB_VBAT_OFF_MV_DEFAULT;
    drv->boost_settle_us = RGB_BOOST_SETTLE_US_DEFAULT;
    drv->frame_period_ms = RGB_FRAME_PERIOD_MS_DEFAULT;
    drv->dirty           = true;

    if (hal) {
        drv->hal = *hal;
    }

    /* Baslangicta TMR1 kapali, PB10=LOW, 5V TPS61023 kapali */
    if (drv->hal.init_pin_low) {
        drv->hal.init_pin_low();
    } else if (drv->hal.stop_and_force_low) {
        drv->hal.stop_and_force_low();
    }
    if (drv->pwr) {
        (void)pwr_rails_set_boost_5v(drv->pwr, false, 0u, drv->min_vbat_off_mv);
    }
    drv->boost_active = false;
}

void rgb_sk6812_set_vbat_thresholds(rgb_sk6812_t *drv, uint16_t on_mv, uint16_t off_mv)
{
    if (!drv) {
        return;
    }
    if (off_mv > on_mv) {
        off_mv = on_mv;
    }
    drv->min_vbat_mv     = on_mv;
    drv->min_vbat_off_mv = off_mv;
    drv->dirty           = true;
}

void rgb_sk6812_set_battery_allowed(rgb_sk6812_t *drv, bool allowed)
{
    if (!drv) {
        return;
    }
    drv->use_battery_override     = true;
    drv->battery_allowed_override = allowed;
}

/* Gecerli esik: boost aciksa kesme (off) esigi, kapaliysa acma (on) esigi. */
static uint16_t effective_vbat_threshold(const rgb_sk6812_t *drv)
{
    return drv->boost_active ? drv->min_vbat_off_mv : drv->min_vbat_mv;
}

static bool battery_ok(const rgb_sk6812_t *drv, uint16_t vbat_mv)
{
    /* Acil donanim siniri (off esigi) override'dan bagimsiz daima korunur. */
    if (vbat_mv < drv->min_vbat_off_mv) {
        return false;
    }
    if (drv->use_battery_override) {
        return drv->battery_allowed_override;
    }
    return vbat_mv >= effective_vbat_threshold(drv);
}

void rgb_sk6812_set_mode(rgb_sk6812_t *drv, rgb_mode_t mode)
{
    if (!drv) {
        return;
    }
    if (drv->engine.mode != mode) {
        rgb_engine_set_mode(&drv->engine, mode);
        drv->dirty = true;
    }
}

void rgb_sk6812_set_power(rgb_sk6812_t *drv, bool enable)
{
    if (!drv) {
        return;
    }
    if (drv->engine.power_enable != enable) {
        rgb_engine_set_power(&drv->engine, enable);
        drv->dirty = true;
    }
}

void rgb_sk6812_set_brightness(rgb_sk6812_t *drv, uint8_t brightness)
{
    if (!drv) {
        return;
    }
    if (drv->engine.brightness != brightness) {
        rgb_engine_set_brightness(&drv->engine, brightness);
        drv->dirty = true;
    }
}

void rgb_sk6812_set_max_charging_brightness(rgb_sk6812_t *drv, uint8_t max_brightness)
{
    if (!drv) {
        return;
    }
    if (drv->engine.max_brightness_charging != max_brightness) {
        rgb_engine_set_max_charging_brightness(&drv->engine, max_brightness);
        drv->dirty = true;
    }
}

void rgb_sk6812_set_static_color(rgb_sk6812_t *drv, rgb_color_t color)
{
    if (!drv) {
        return;
    }
    rgb_engine_set_static_color(&drv->engine, color);
    drv->dirty = true;
}

void rgb_sk6812_set_layer(rgb_sk6812_t *drv, uint8_t layer)
{
    if (!drv || layer >= RGB_LAYER_COUNT) {
        return;
    }
    if (drv->engine.active_layer != layer) {
        rgb_engine_set_layer(&drv->engine, layer);
        drv->dirty = true;
    }
}

void rgb_sk6812_set_layer_color(rgb_sk6812_t *drv, uint8_t layer, rgb_color_t color)
{
    if (!drv || layer >= RGB_LAYER_COUNT) {
        return;
    }
    rgb_engine_set_layer_color(&drv->engine, layer, color);
    drv->dirty = true;
}

void rgb_sk6812_set_breath_period(rgb_sk6812_t *drv, uint16_t period_ms)
{
    if (!drv) {
        return;
    }
    rgb_engine_set_breath_period(&drv->engine, period_ms);
    drv->dirty = true;
}

void rgb_sk6812_set_effect_flags(rgb_sk6812_t *drv, uint8_t flags)
{
    if (!drv) {
        return;
    }
    rgb_engine_set_effect_flags(&drv->engine, flags);
    drv->dirty = true;
}

void rgb_sk6812_set_speed(rgb_sk6812_t *drv, uint8_t speed_pct)
{
    if (!drv) {
        return;
    }
    rgb_engine_set_speed(&drv->engine, speed_pct);
    drv->dirty = true;
}

void rgb_sk6812_set_reactive_colors(rgb_sk6812_t *drv,
                                    rgb_color_t base,
                                    rgb_color_t hit,
                                    uint16_t decay_ms)
{
    if (!drv) {
        return;
    }
    rgb_engine_set_reactive_colors(&drv->engine, base, hit, decay_ms);
    drv->dirty = true;
}

void rgb_sk6812_power_off(rgb_sk6812_t *drv, uint16_t vbat_mv)
{
    if (!drv) {
        return;
    }

    /* Zorunlu kapatma sirasi:
     *  1. Devam eden DMA'yi bekle/iptal et ve TMR1'i kapat
     *  2. PB10 = LOW zorla (RB_PIN_TMR1 kapali)
     *  3. pwr_rails_set_boost_5v(false) ile PB17 TPS_EN = LOW yap */
    if (drv->hal.stop_and_force_low) {
        drv->hal.stop_and_force_low();
    }
    if (drv->pwr) {
        (void)pwr_rails_set_boost_5v(drv->pwr, false, vbat_mv, drv->min_vbat_off_mv);
    }

    drv->boost_active         = false;
    drv->has_tx               = false;
    drv->status_overlay_dirty = false;
    drv->dirty                = true;
    memset(drv->engine.frame, 0, sizeof(drv->engine.frame));
    memset(drv->engine.reactive_rem_ms, 0, sizeof(drv->engine.reactive_rem_ms));
}

/* NULL returns control to the configured firmware effect. */
void rgb_sk6812_set_host_frame(rgb_sk6812_t *drv, const uint8_t *rgb)
{
    if (!drv) return;
    if (!rgb) {
        if (drv->host_frame_active) drv->dirty = true;
        drv->host_frame_active = false;
        return;
    }

    _Static_assert(sizeof(rgb_color_t) == 3 && RGB_LED_COUNT == 12, "USB RGB frame layout");
    if (drv->host_frame_active && !memcmp(drv->host_frame, rgb, sizeof(drv->host_frame))) return;
    memcpy(drv->host_frame, rgb, sizeof(drv->host_frame));
    drv->host_frame_active = true;
    drv->host_frame_lit = false;
    for (size_t i = 0; i < sizeof(drv->host_frame); ++i) {
        if (rgb[i]) {
            drv->host_frame_lit = true;
            break;
        }
    }
    drv->dirty = true;
}

void rgb_sk6812_set_status_overlay(rgb_sk6812_t *drv, bool active, const rgb_color_t leds[RGB_LED_COUNT])
{
    bool lit = false;
    unsigned i;

    if (!drv) {
        return;
    }
    if (!active || !leds) {
        if (drv->status_overlay_active) {
            drv->status_overlay_active = false;
            drv->status_overlay_lit    = false;
            drv->status_overlay_dirty  = false;
            drv->dirty                 = true;
        }
        return;
    }

    for (i = 0u; i < RGB_LED_COUNT; i++) {
        if (leds[i].r != 0u || leds[i].g != 0u || leds[i].b != 0u) {
            lit = true;
            break;
        }
    }
    if (!drv->status_overlay_active || drv->status_overlay_lit != lit) {
        memcpy(drv->status_overlay, leds, sizeof(drv->status_overlay));
        drv->status_overlay_active = true;
        drv->status_overlay_lit    = lit;
        drv->status_overlay_dirty  = false;
        drv->dirty                 = true;
    } else if (memcmp(drv->status_overlay, leds, sizeof(drv->status_overlay)) != 0) {
        memcpy(drv->status_overlay, leds, sizeof(drv->status_overlay));
        drv->status_overlay_dirty  = true;
    }
}

bool rgb_sk6812_update(rgb_sk6812_t *drv,
                       uint32_t now_ms,
                       uint16_t key_mask,
                       uint16_t vbat_mv,
                       bool charging)
{
    uint8_t eff_bri;
    bool want_on;
    bool need_boost_on;
    bool is_animated;
    bool due;
    size_t word_count;

    if (!drv) {
        return false;
    }

    eff_bri = rgb_effective_brightness(
        (drv->status_overlay_active || drv->host_frame_active) ? 255u : drv->engine.brightness,
        charging,
        drv->engine.max_brightness_charging);

    want_on = (drv->status_overlay_active ? drv->status_overlay_lit :
               (drv->host_frame_active ? drv->host_frame_lit :
                drv->engine.power_enable && drv->engine.mode != RGB_MODE_OFF)) &&
              (eff_bri > 0u) &&
              battery_ok(drv, vbat_mv);

    if (!want_on) {
        bool hw_busy = (drv->hal.is_busy != NULL) && drv->hal.is_busy();
        bool pwr_on  = (drv->pwr != NULL) && drv->pwr->boost_5v_on;
        if (drv->boost_active || pwr_on || hw_busy) {
            rgb_sk6812_power_off(drv, vbat_mv);
        } else {
            memset(drv->engine.frame, 0, sizeof(drv->engine.frame));
        }
        return false;
    }

    /* 5V TPS61023 acma sirasi: PB10 LOW iken yalniz vbat >= min_vbat_mv ise acilir */
    need_boost_on = !drv->boost_active || (drv->pwr && !drv->pwr->boost_5v_on);
    if (need_boost_on) {
        if (drv->hal.stop_and_force_low) {
            drv->hal.stop_and_force_low();
        }
        if (drv->pwr) {
            if (!pwr_rails_set_boost_5v(drv->pwr, true, vbat_mv,
                                           drv->use_battery_override ? drv->min_vbat_off_mv
                                                                     : drv->min_vbat_mv)) {
                drv->boost_active = false;
                return false;
            }
        }
        delay_us_any(drv, drv->boost_settle_us);
        drv->boost_active = true;
        drv->dirty        = true;
    }

    /* Efekt motorunu her cagrida guncelle (kisa reactive tus basislari kacmasin) */
    if (drv->status_overlay_active) {
        memcpy(drv->engine.frame, drv->status_overlay, sizeof(drv->status_overlay));
    } else if (drv->host_frame_active) {
        memcpy(drv->engine.frame, drv->host_frame, sizeof(drv->host_frame));
    } else {
        rgb_engine_render(&drv->engine, now_ms, key_mask);
    }

    if (!drv->has_tx || eff_bri != drv->last_eff_brightness) {
        drv->dirty = true;
    }

    {
        bool overlay_due = drv->status_overlay_active &&
                           drv->status_overlay_dirty &&
                           (drv->frame_period_ms == 0u ||
                            (uint32_t)(now_ms - drv->last_tx_ms) >= drv->frame_period_ms);

        is_animated = !drv->status_overlay_active && !drv->host_frame_active &&
                      (drv->engine.mode == RGB_MODE_BREATHING ||
                       (drv->engine.mode >= RGB_MODE_REACTIVE &&
                        drv->engine.mode <= RGB_MODE_STARLIGHT));
        due = drv->dirty ||
              overlay_due ||
              (is_animated &&
               (drv->frame_period_ms == 0u ||
                (uint32_t)(now_ms - drv->last_tx_ms) >= drv->frame_period_ms));
    }

    if (!due) {
        return false;
    }

    if (drv->hal.is_busy && drv->hal.is_busy()) {
        drv->frames_skipped_busy++;
        return false;
    }

    /* Kareler arasi >= RGB_LATCH_GAP_US kesintisiz LOW: onceki aktarimin bitisinden itibaren */
    if (drv->has_tx && drv->hal.now_us && drv->hal.last_end_us) {
        uint32_t elapsed = (uint32_t)(drv->hal.now_us() - drv->hal.last_end_us());
        if (elapsed < RGB_LATCH_GAP_US) {
            delay_us_any(drv, RGB_LATCH_GAP_US - elapsed);
            drv->latch_waits++;
        }
    }

    word_count = rgb_encode_dma_words(drv->engine.frame,
                                      eff_bri,
                                      drv->timing.t0h,
                                      drv->timing.t1h,
                                      drv->dma_words,
                                      RGB_DMA_WORDS);
    if (word_count != RGB_DMA_WORDS) {
        return false;
    }

    if (drv->hal.start_dma) {
        if (!drv->hal.start_dma(drv->dma_words, word_count, drv->timing)) {
            return false;
        }
    }

    drv->last_tx_ms           = now_ms;
    drv->last_eff_brightness  = eff_bri;
    drv->has_tx               = true;
    drv->dirty                = false;
    drv->status_overlay_dirty = false;
    drv->frames_sent++;
    return true;
}

bool rgb_sk6812_is_busy(const rgb_sk6812_t *drv)
{
    if (!drv || !drv->hal.is_busy) {
        return false;
    }
    return drv->hal.is_busy();
}

bool rgb_sk6812_is_boost_active(const rgb_sk6812_t *drv)
{
    if (!drv) {
        return false;
    }
    return drv->boost_active;
}

uint16_t rgb_sk6812_current_estimate_ma(const rgb_sk6812_t *drv, bool charging)
{
    uint8_t eff_bri;

    if (!drv || !drv->boost_active) {
        return 0u;
    }

    eff_bri = rgb_effective_brightness(drv->host_frame_active ? 255u : drv->engine.brightness,
                                       charging,
                                       drv->engine.max_brightness_charging);
    return rgb_estimate_current_ma(drv->engine.frame, eff_bri, drv->boost_active);
}

#ifndef HOST_TEST
#include "board_pins.h"
#include "CH58x_common.h"

#include "sys_boot.h"

static volatile uint8_t  s_dma_busy   = 0u;
static volatile uint32_t s_last_end_us = 0u;

static void hw_force_pb10_low_safe(void)
{
    /* SIRA KRITIK: Once TMR1 cikisini kapat (PA10 LSE kristaline darbe gitmesin),
     * PB10'u LOW yap, sonra RB_PIN_TMR1 remap'i kapat. */
    TMR1_ITCfg(DISABLE, TMR0_3_IT_DMA_END);
    TMR1_ClearITFlag(TMR0_3_IT_DMA_END);
    TMR1_PWMDisable();
    TMR1_Disable();
    TMR1_DMACfg(DISABLE, 0u, 0u, Mode_Single);
    GPIOB_ResetBits(PIN_PB_NEOPIXEL);
    GPIOB_ModeCfg(PIN_PB_NEOPIXEL, GPIO_ModeOut_PP_5mA);
    GPIOPinRemap(DISABLE, RB_PIN_TMR1);
}

__INTERRUPT
__HIGH_CODE
void TMR1_IRQHandler(void)
{
    if (TMR1_GetITFlag(TMR0_3_IT_DMA_END)) {
        /* Tekil DMA bitiminde kesme yetkisini hemen kapat (SDK TMR/Main.c kurali) */
        TMR1_ITCfg(DISABLE, TMR0_3_IT_DMA_END);
        TMR1_ClearITFlag(TMR0_3_IT_DMA_END);
        TMR1_PWMDisable();
        TMR1_Disable();
        TMR1_DMACfg(DISABLE, 0u, 0u, Mode_Single);
        GPIOB_ResetBits(PIN_PB_NEOPIXEL);
        GPIOB_ModeCfg(PIN_PB_NEOPIXEL, GPIO_ModeOut_PP_5mA);
        GPIOPinRemap(DISABLE, RB_PIN_TMR1);
        s_last_end_us = sys_time_us(); /* latch boslugu bu andan baslar */
        s_dma_busy = 0u;
    }
}

static void hw_init_pin_low(void)
{
    /* USB FS (PB10/PB11) kesinlikle kapali; USB HS (RB_PIN_USB2_EN) dokunulmaz */
    GPIOAGPPCfg(DISABLE, RB_PIN_USB_EN | RB_UDP_PU_EN);
    PFIC_DisableIRQ(TMR1_IRQn);
    hw_force_pb10_low_safe();
    PFIC_ClearPendingIRQ(TMR1_IRQn);
    s_dma_busy = 0u;
}

static bool hw_is_busy(void)
{
    /* Tutarlilik: pwr_rails acil durdurmasi (hw_write_neopixel_low) TMR1'i durdurup
     * s_dma_busy'yi temizlemez; sayac durmussa mesgul bayragi takili kalmasin. */
    if (s_dma_busy != 0u && (R8_TMR1_CTRL_MOD & RB_TMR_COUNT_EN) == 0u) {
        s_last_end_us = sys_time_us();
        s_dma_busy = 0u;
    }
    return s_dma_busy != 0u;
}

static uint32_t hw_now_us(void)
{
    return sys_time_us();
}

static uint32_t hw_last_end_us(void)
{
    return s_last_end_us;
}

static void hw_stop_and_force_low(void)
{
    uint32_t guard = 60u; /* Tam kare 368 * 1.25 us = 460 us; en fazla ~600 us bekle */

    while (hw_is_busy() && guard > 0u) {
        mDelayuS(10u);
        guard--;
    }

    PFIC_DisableIRQ(TMR1_IRQn);
    hw_force_pb10_low_safe();
    PFIC_ClearPendingIRQ(TMR1_IRQn);
    s_last_end_us = sys_time_us();
    s_dma_busy = 0u;
}

static bool hw_start_dma(const uint32_t *words, size_t count, rgb_timing_t timing)
{
    uintptr_t beg_addr;
    uintptr_t end_addr;
    uint32_t  beg_off;
    uint32_t  end_off;

    if (!words || count == 0u || timing.period < 4u || hw_is_busy()) {
        return false;
    }
    if (((uintptr_t)words & 3u) != 0u) {
        return false;
    }

    beg_addr = (uintptr_t)words;
    end_addr = (uintptr_t)(words + count);
    beg_off  = (uint32_t)(beg_addr & 0x1FFFFu);
    end_off  = (uint32_t)(end_addr & 0x1FFFFu);
    if (end_addr <= beg_addr || end_off <= beg_off) {
        return false;
    }

    /* USB FS pinlerinin kapali oldugundan emin ol */
    GPIOAGPPCfg(DISABLE, RB_PIN_USB_EN | RB_UDP_PU_EN);

    PFIC_DisableIRQ(TMR1_IRQn);
    TMR1_ITCfg(DISABLE, TMR0_3_IT_DMA_END);
    TMR1_PWMDisable();
    TMR1_Disable();
    TMR1_DMACfg(DISABLE, 0u, 0u, Mode_Single);

    /* PB10 bosta LOW; TMR1 cikisi acilmadan ONCE RB_PIN_TMR1 etkinlestirilir (PA10 LSE korunur) */
    GPIOB_ResetBits(PIN_PB_NEOPIXEL);
    GPIOB_ModeCfg(PIN_PB_NEOPIXEL, GPIO_ModeOut_PP_5mA);
    GPIOPinRemap(ENABLE, RB_PIN_TMR1);

    /* CH58x_timer1.c TMR1_DMACfg() 32-bit adres alir ve & 0x1FFFF ile R32_TMR1_DMA_BEG/END yazar */
    TMR1_PWMInit(High_Level, PWM_Times_1);
    TMR1_PWMCycleCfg(timing.period);
    TMR1_ClearITFlag(TMR0_3_IT_DMA_END);
    TMR1_DMACfg(ENABLE, (uint32_t)beg_addr, (uint32_t)end_addr, Mode_Single);

    s_dma_busy = 1u;
    TMR1_ITCfg(ENABLE, TMR0_3_IT_DMA_END);
    PFIC_ClearPendingIRQ(TMR1_IRQn);
    PFIC_EnableIRQ(TMR1_IRQn);
    TMR1_PWMEnable();
    TMR1_Enable();
    return true;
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

static const rgb_sk6812_hal_t s_ch585_rgb_hal = {
    .init_pin_low       = hw_init_pin_low,
    .start_dma          = hw_start_dma,
    .is_busy            = hw_is_busy,
    .stop_and_force_low = hw_stop_and_force_low,
    .delay_us           = hw_delay_us,
    .now_us             = hw_now_us,
    .last_end_us        = hw_last_end_us
};

const rgb_sk6812_hal_t *rgb_sk6812_ch585_hal(void)
{
    return &s_ch585_rgb_hal;
}
#endif /* !HOST_TEST */
