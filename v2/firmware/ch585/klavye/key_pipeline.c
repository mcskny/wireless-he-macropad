#include "key_pipeline.h"
#include <string.h>

static uint16_t clamp_adc12(int32_t v)
{
    if (v < 0) {
        return 0u;
    }
    if (v > 4095) {
        return 4095u;
    }
    return (uint16_t)v;
}

static void write_u16_le(uint8_t *dst, uint16_t v)
{
    dst[0] = (uint8_t)(v & 0xFFu);
    dst[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static uint16_t read_u16_le(const uint8_t *src)
{
    return (uint16_t)((uint16_t)src[0] | ((uint16_t)src[1] << 8));
}

static void compute_cal_pair(uint16_t rest_in, int16_t press_delta,
                             uint16_t *out_rest, uint16_t *out_pressed)
{
    uint16_t r = (rest_in > 4095u) ? 4095u : rest_in;
    uint16_t p = clamp_adc12((int32_t)r + (int32_t)press_delta);
    /* Eger uc noktada delta 30 altina sikistiysa ters yonde 30+ uzaklastir */
    if ((unsigned)(p > r ? (p - r) : (r - p)) < 30u) {
        p = clamp_adc12((int32_t)r - (int32_t)press_delta);
    }
    *out_rest    = r;
    *out_pressed = p;
}

bool key_pipeline_init_default(key_pipeline_t *kp,
                               uint16_t rest_adc,
                               int16_t press_delta,
                               uint8_t act_pct,
                               uint8_t hyst_pct,
                               uint8_t ema_shift)
{
    unsigned i;
    uint16_t pressed_adc;

    if (!kp || ema_shift > 6u) {
        return false;
    }

    memset(kp, 0, sizeof(*kp));
    kp->ema_shift = ema_shift;

    pressed_adc = clamp_adc12((int32_t)rest_adc + (int32_t)press_delta);
    for (i = 0u; i < HALL_KEYS; i++) {
        uint8_t *rec = kp->profile + (i * HALL_RECORD_SIZE);
        write_u16_le(rec + 0, rest_adc);
        write_u16_le(rec + 2, pressed_adc);
        rec[4] = (uint8_t)(0x04u + i); /* 'a'..'l' */
        rec[5] = 0u;
        rec[6] = act_pct;
        rec[7] = hyst_pct;
        kp->phys_rest[i]    = rest_adc;
        kp->phys_pressed[i] = pressed_adc;
    }

    kp->active_layer = 0u;
    return hall_core_load_layer(&kp->core, kp->profile, 0u);
}

bool key_pipeline_load_profile(key_pipeline_t *kp,
                               const uint8_t profile[HALL_PROFILE_SIZE],
                               unsigned layer)
{
    unsigned i, l;

    if (!kp || !profile || layer >= HALL_LAYERS) {
        return false;
    }
    if (!hall_core_validate_profile(profile)) {
        return false;
    }
    memcpy(kp->profile, profile, HALL_PROFILE_SIZE);
    for (i = 0u; i < HALL_KEYS; i++) {
        for (l = 0u; l < HALL_LAYERS; l++) {
            const uint8_t *rec = kp->profile + ((l * HALL_KEYS + i) * HALL_RECORD_SIZE);
            if (rec[4] != 0u) {
                kp->phys_rest[i]    = read_u16_le(rec + 0);
                kp->phys_pressed[i] = read_u16_le(rec + 2);
                break;
            }
        }
    }
    kp->active_layer = (uint8_t)layer;
    kp->ema_primed   = false;
    return hall_core_load_layer(&kp->core, kp->profile, layer);
}

bool key_pipeline_set_layer(key_pipeline_t *kp, unsigned layer)
{
    if (!kp || layer >= HALL_LAYERS) {
        return false;
    }
    if (!hall_core_load_layer(&kp->core, kp->profile, layer)) {
        return false;
    }
    kp->active_layer = (uint8_t)layer;
    return true;
}

bool key_pipeline_calibrate_rest(key_pipeline_t *kp,
                                 const uint16_t rest_adc[HALL_KEYS],
                                 int16_t press_delta)
{
    uint8_t tmp[HALL_PROFILE_SIZE];
    unsigned layer, i;

    if (!kp || !rest_adc) {
        return false;
    }

    memcpy(tmp, kp->profile, sizeof(tmp));

    for (layer = 0u; layer < HALL_LAYERS; layer++) {
        for (i = 0u; i < HALL_KEYS; i++) {
            uint8_t *rec = tmp + ((layer * HALL_KEYS + i) * HALL_RECORD_SIZE);
            uint16_t r;
            uint16_t p;

            if (rec[4] == 0u) {
                continue; /* Bos kayit korunur */
            }
            compute_cal_pair(rest_adc[i], press_delta, &r, &p);
            write_u16_le(rec + 0, r);
            write_u16_le(rec + 2, p);
        }
    }

    if (!hall_core_validate_profile(tmp)) {
        return false;
    }

    memcpy(kp->profile, tmp, sizeof(tmp));
    for (i = 0u; i < HALL_KEYS; i++) {
        compute_cal_pair(rest_adc[i], press_delta, &kp->phys_rest[i], &kp->phys_pressed[i]);
    }
    return hall_core_load_layer(&kp->core, kp->profile, kp->active_layer);
}

bool key_pipeline_step(key_pipeline_t *kp,
                       const uint16_t adc[HALL_KEYS],
                       uint32_t now_us)
{
    uint8_t prev_kbd[PROTO_HID_KEYBOARD_SIZE];
    uint8_t prev_con[PROTO_HID_CONSUMER_SIZE];
    uint8_t prev_gp[PROTO_HID_GAMEPAD_SIZE];
    uint16_t mask = 0u;
    uint16_t phys_mask = 0u;
    unsigned i;

    if (!kp || !adc) {
        return false;
    }

    if (kp->ema_shift == 0u) {
        for (i = 0u; i < HALL_KEYS; i++) {
            kp->filtered_adc[i] = (adc[i] > 4095u) ? 4095u : adc[i];
        }
    } else if (!kp->ema_primed) {
        for (i = 0u; i < HALL_KEYS; i++) {
            uint16_t v = (adc[i] > 4095u) ? 4095u : adc[i];
            kp->ema_acc[i] = ((uint32_t)v) << kp->ema_shift;
            kp->filtered_adc[i] = v;
        }
        kp->ema_primed = true;
    } else {
        uint32_t half = 1u << (kp->ema_shift - 1u);
        for (i = 0u; i < HALL_KEYS; i++) {
            uint32_t v    = (adc[i] > 4095u) ? 4095u : (uint32_t)adc[i];
            uint32_t prev = (kp->ema_acc[i] + half) >> kp->ema_shift;
            kp->ema_acc[i] = kp->ema_acc[i] - prev + v;
            kp->filtered_adc[i] = (uint16_t)((kp->ema_acc[i] + half) >> kp->ema_shift);
        }
    }

    memcpy(prev_kbd, kp->hid_keyboard, sizeof(prev_kbd));
    memcpy(prev_con, kp->hid_consumer, sizeof(prev_con));
    memcpy(prev_gp,  kp->hid_gamepad,  sizeof(prev_gp));

    hall_core_update(&kp->core, kp->filtered_adc, now_us);
    hall_core_report(&kp->core, &kp->report);

    (void)hid_nkro_pack_keyboard(&kp->report, kp->hid_keyboard);
    (void)hid_nkro_pack_consumer(&kp->report, kp->hid_consumer);
    (void)hid_nkro_pack_gamepad(&kp->report, 0u, kp->hid_gamepad);

    for (i = 0u; i < HALL_KEYS; i++) {
        if (kp->core.key[i].configured) {
            if (kp->core.key[i].active) {
                mask      |= (uint16_t)(1u << i);
                phys_mask |= (uint16_t)(1u << i);
            }
        } else {
            uint16_t rest    = kp->phys_rest[i];
            uint16_t pressed = kp->phys_pressed[i];
            uint16_t span    = (pressed > rest) ? (pressed - rest) : (rest - pressed);
            if (span >= 30u) {
                int32_t delta = (pressed > rest)
                                    ? ((int32_t)kp->filtered_adc[i] - (int32_t)rest)
                                    : ((int32_t)rest - (int32_t)kp->filtered_adc[i]);
                uint32_t pct = (delta <= 0)
                                   ? 0u
                                   : (((uint32_t)delta >= span)
                                          ? 100u
                                          : (((uint32_t)delta * 100u) / span));
                bool was_on = (kp->phys_mask & (uint16_t)(1u << i)) != 0u;
                bool now_on = was_on ? (pct >= 40u) : (pct >= 50u);
                if (now_on) {
                    phys_mask |= (uint16_t)(1u << i);
                }
            }
        }
    }
    kp->active_mask = mask;
    kp->phys_mask   = phys_mask;

    kp->report_changed =
        (memcmp(prev_kbd, kp->hid_keyboard, sizeof(prev_kbd)) != 0) ||
        (memcmp(prev_con, kp->hid_consumer, sizeof(prev_con)) != 0) ||
        (memcmp(prev_gp,  kp->hid_gamepad,  sizeof(prev_gp))  != 0);

    return kp->report_changed;
}

/* --- Hafif, printf'siz ASCII telemetri bicimlendirici --- */
typedef struct {
    char  *buf;
    size_t cap;
    size_t pos;
} str_writer_t;

static void sw_putc(str_writer_t *w, char c)
{
    if (w->pos + 1u < w->cap) {
        w->buf[w->pos] = c;
        w->pos++;
    }
}

static void sw_puts(str_writer_t *w, const char *s)
{
    while (*s) {
        sw_putc(w, *s++);
    }
}

static void sw_put_u32(str_writer_t *w, uint32_t v)
{
    char tmp[10];
    unsigned n = 0u;

    if (v == 0u) {
        sw_putc(w, '0');
        return;
    }
    while (v > 0u && n < sizeof(tmp)) {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (n > 0u) {
        sw_putc(w, tmp[--n]);
    }
}

static void sw_put_hex16(str_writer_t *w, uint16_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    sw_putc(w, hex[(v >> 12) & 0x0Fu]);
    sw_putc(w, hex[(v >> 8)  & 0x0Fu]);
    sw_putc(w, hex[(v >> 4)  & 0x0Fu]);
    sw_putc(w, hex[v         & 0x0Fu]);
}

size_t key_pipeline_format_telemetry(const key_pipeline_t *kp,
                                     const adc_scan_frame_t *frame,
                                     uint32_t time_ms,
                                     bool vbus_present,
                                     bool charging,
                                     char *buf,
                                     size_t buf_cap)
{
    str_writer_t w;
    unsigned i;

    if (!kp || !frame || !buf || buf_cap == 0u) {
        return 0u;
    }

    w.buf = buf;
    w.cap = buf_cap;
    w.pos = 0u;

    sw_puts(&w, "T=");
    sw_put_u32(&w, time_ms);
    sw_puts(&w, " VANA=");
    sw_put_u32(&w, frame->vana_mv);
    sw_puts(&w, " VBAT=");
    sw_put_u32(&w, frame->vbat_mv);
    sw_puts(&w, " USB=");
    sw_putc(&w, vbus_present ? '1' : '0');
    sw_puts(&w, " CHG=");
    sw_putc(&w, charging ? '1' : '0');
    sw_puts(&w, " MASK=");
    sw_put_hex16(&w, kp->active_mask);

    sw_puts(&w, " ADC=");
    for (i = 0u; i < HALL_KEYS; i++) {
        if (i > 0u) {
            sw_putc(&w, ',');
        }
        sw_put_u32(&w, frame->key_raw[i]);
    }

    sw_puts(&w, " POS=");
    for (i = 0u; i < HALL_KEYS; i++) {
        /* 0..65535 -> 0..100 yuzde (yaklasik) */
        uint32_t pct = ((uint32_t)kp->core.key[i].position * 100u + 32767u) / 65535u;
        if (i > 0u) {
            sw_putc(&w, ',');
        }
        sw_put_u32(&w, pct);
    }

    sw_puts(&w, "\r\n");
    w.buf[w.pos] = '\0';
    return w.pos;
}
