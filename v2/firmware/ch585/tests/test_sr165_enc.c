#include "sr165.h"
#include "encoder.h"
#include "layer_leds.h"
#include "board_pins.h"

#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

/* ------------------------------------------------------------------------- */
/* 74HC165 modeli: emulator board.rs ShiftReg165 ile ayni davranis              */
/*   latch LOW  -> shift_reg = input_bits (seviye duyarli)                      */
/*   latch HIGH + CLK yukselen kenar -> shift_reg = (shift_reg << 1) | 1        */
/*   QH = shift_reg bit 15                                                      */
/* ------------------------------------------------------------------------- */
static struct {
    uint16_t input_bits;
    uint16_t shift_reg;
    bool     latch;
    bool     clk;
    unsigned clk_pulses;
    unsigned latch_low_count;
    unsigned delay_calls;
} g_sr;

static void sr_model_reset(uint16_t input_bits)
{
    memset(&g_sr, 0, sizeof(g_sr));
    g_sr.input_bits = input_bits;
    g_sr.shift_reg  = 0xFFFFu;
    g_sr.latch      = true;
    g_sr.clk        = false;
}

static void m_write_latch(bool high)
{
    if (!high && g_sr.latch) {
        g_sr.latch_low_count++;
    }
    g_sr.latch = high;
    if (!high) {
        g_sr.shift_reg = g_sr.input_bits;
    }
}

static void m_write_clk(bool high)
{
    if (!g_sr.clk && high && g_sr.latch) {
        g_sr.shift_reg = (uint16_t)((g_sr.shift_reg << 1) | 1u);
        g_sr.clk_pulses++;
    }
    g_sr.clk = high;
}

static bool m_read_data(void)
{
    return (g_sr.shift_reg & 0x8000u) != 0u;
}

static void m_delay(uint32_t us)
{
    (void)us;
    g_sr.delay_calls++;
}

static const sr165_hal_t k_model_hal = { m_write_latch, m_write_clk, m_read_data, m_delay };

/* Fiziksel girisleri (aktif-dusuk) olusturur: pressed_mask bit0..11 = DIG_KEY_i basili */
static uint16_t make_inputs(uint16_t dig_pressed_mask, bool enc_btn, bool layer_btn)
{
    uint16_t in = 0xFFFFu;
    unsigned i;

    for (i = 0; i < 8u; i++) {                 /* U29.A..H = DIG_KEY_0..7 -> bit 8..15 */
        if (dig_pressed_mask & (1u << i)) {
            in = (uint16_t)(in & ~(1u << (8u + i)));
        }
    }
    for (i = 0; i < 4u; i++) {                 /* U30.A..D = DIG_KEY_8..11 -> bit 0..3 */
        if (dig_pressed_mask & (1u << (8u + i))) {
            in = (uint16_t)(in & ~(1u << i));
        }
    }
    if (enc_btn) {
        in = (uint16_t)(in & ~(1u << 4));      /* U30.E */
    }
    if (layer_btn) {
        in = (uint16_t)(in & ~(1u << 5));      /* U30.F */
    }
    in = (uint16_t)(in & ~((1u << 6) | (1u << 7)));  /* U30.G/H = GND */
    return in;
}

static void test_decode_basic(void)
{
    sr165_state_t s;

    /* Hicbir sey basili degil: GND girisleri 0, digerleri 1 -> 0xFF3F? bit 7..6 = 0 */
    sr165_decode(0xFF3Fu, &s);
    CHECK(s.dig_keys_mask == 0u);
    CHECK(!s.enc_btn);
    CHECK(!s.layer_btn);
    CHECK(s.raw16 == 0xFF3Fu);

    /* NULL guvenligi */
    sr165_decode(0u, NULL);
}

static void test_decode_each_key(void)
{
    unsigned k;

    for (k = 0; k < 12u; k++) {
        sr165_state_t s;
        uint16_t raw = make_inputs((uint16_t)(1u << k), false, false);
        sr165_decode(raw, &s);
        CHECK(s.dig_keys_mask == (uint16_t)(1u << k));
        CHECK(!s.enc_btn && !s.layer_btn);
    }

    /* Dogrudan bit pozisyonlari: U29.A (DIG_KEY_0) = bit 8, U29.H (DIG_KEY_7) = bit 15 */
    {
        sr165_state_t s;
        sr165_decode((uint16_t)(0xFF3Fu & ~(1u << 8)), &s);
        CHECK(s.dig_keys_mask == 0x001u);
        sr165_decode((uint16_t)(0xFF3Fu & ~(1u << 9)), &s);
        CHECK(s.dig_keys_mask == 0x002u);    /* DIG_KEY_1 (MX2) */
        sr165_decode((uint16_t)(0xFF3Fu & ~(1u << 15)), &s);
        CHECK(s.dig_keys_mask == 0x080u);
        sr165_decode((uint16_t)(0xFF3Fu & ~(1u << 0)), &s);
        CHECK(s.dig_keys_mask == 0x100u);    /* U30.A = DIG_KEY_8 */
        sr165_decode((uint16_t)(0xFF3Fu & ~(1u << 3)), &s);
        CHECK(s.dig_keys_mask == 0x800u);    /* U30.D = DIG_KEY_11 */
    }
}

static void test_decode_buttons_and_all(void)
{
    sr165_state_t s;

    sr165_decode((uint16_t)(0xFF3Fu & ~(1u << 4)), &s);
    CHECK(s.enc_btn && !s.layer_btn && s.dig_keys_mask == 0u);

    sr165_decode((uint16_t)(0xFF3Fu & ~(1u << 5)), &s);
    CHECK(!s.enc_btn && s.layer_btn && s.dig_keys_mask == 0u);

    sr165_decode(make_inputs(0x0FFFu, true, true), &s);
    CHECK(s.dig_keys_mask == 0x0FFFu && s.enc_btn && s.layer_btn);

    /* GND girisleri (bit 7..6) sonucu etkilememeli (1 olsa bile tus yok) */
    sr165_decode(0xFFFFu, &s);
    CHECK(s.dig_keys_mask == 0u && !s.enc_btn && !s.layer_btn);

    /* Cok tus: tus 0 + tus 11 + tus 5 */
    sr165_decode(make_inputs((1u << 0) | (1u << 11) | (1u << 5), false, false), &s);
    CHECK(s.dig_keys_mask == ((1u << 0) | (1u << 11) | (1u << 5)));
}

static void test_read_sequence(void)
{
    uint16_t patterns[4];
    unsigned p;

    patterns[0] = 0xFF3Fu;
    patterns[1] = 0x0000u;
    patterns[2] = 0xA5C3u;
    patterns[3] = make_inputs((1u << 1) | (1u << 9), true, false);

    for (p = 0; p < 4u; p++) {
        uint16_t raw;
        sr_model_reset(patterns[p]);
        raw = sr165_read_raw16(&k_model_hal);
        CHECK(raw == patterns[p]);
        CHECK(g_sr.clk_pulses == 16u);
        CHECK(g_sr.latch_low_count == 1u);
        CHECK(g_sr.latch == true);   /* bosta HIGH */
        CHECK(g_sr.clk == false);    /* bosta LOW */
        CHECK(g_sr.delay_calls > 0u);
    }

    /* Ilk okunan bit (U29.H = bit 15) tek basina 0 ve tek basina 1 siniri */
    {
        sr_model_reset(0x7FFFu);
        CHECK(sr165_read_raw16(&k_model_hal) == 0x7FFFu);
        sr_model_reset(0x8000u);
        CHECK(sr165_read_raw16(&k_model_hal) == 0x8000u);
    }

    /* Uctan uca: model girisleri -> okuma -> cozum */
    {
        sr165_state_t s;
        sr_model_reset(make_inputs((1u << 3) | (1u << 10), false, true));
        sr165_decode(sr165_read_raw16(&k_model_hal), &s);
        CHECK(s.dig_keys_mask == ((1u << 3) | (1u << 10)));
        CHECK(s.layer_btn && !s.enc_btn);
    }

    /* Eksik HAL guvenli: hicbir tus basili degil gibi doner */
    CHECK(sr165_read_raw16(NULL) == 0xFFFFu);
    {
        sr165_hal_t bad = { 0, 0, 0, 0 };
        CHECK(sr165_read_raw16(&bad) == 0xFFFFu);
    }

    /* delay_us NULL olabilir */
    {
        sr165_hal_t nodelay = { m_write_latch, m_write_clk, m_read_data, 0 };
        sr_model_reset(0x1234u);
        CHECK(sr165_read_raw16(&nodelay) == 0x1234u);
    }
}

static void test_wakeup_flag(void)
{
    CHECK(!sr165_wakeup_consume());
    sr165_wakeup_notify();
    CHECK(sr165_wakeup_consume());
    CHECK(!sr165_wakeup_consume());
    sr165_wakeup_notify();
    sr165_wakeup_notify();
    CHECK(sr165_wakeup_consume());
    CHECK(!sr165_wakeup_consume());
}

/* ------------------------------------------------------------------------- */
/* Enkoder                                                                     */
/* ------------------------------------------------------------------------- */

static const uint8_t k_cw_seq[4]  = { 3u, 1u, 0u, 2u };  /* 11 -> 01 -> 00 -> 10 */

static void test_encoder_table(void)
{
    unsigned i;
    unsigned prev, cur;

    for (i = 0; i < 4u; i++) {
        uint8_t a = k_cw_seq[i];
        uint8_t b = k_cw_seq[(i + 1u) % 4u];
        CHECK(encoder_step_ab(a, b) == +1);
        CHECK(encoder_step_ab(b, a) == -1);
    }
    for (prev = 0; prev < 4u; prev++) {
        for (cur = 0; cur < 4u; cur++) {
            int8_t t = encoder_step_ab((uint8_t)prev, (uint8_t)cur);
            if (prev == cur) {
                CHECK(t == 0);
            }
            if ((prev ^ cur) == 3u) {         /* 00<->11, 01<->10 */
                CHECK(t == 0);
            }
        }
    }
}

static void feed_cycle(encoder_t *e, int dir, unsigned cycles)
{
    unsigned c;
    unsigned i;
    /* e->prev_ab baslangicta 3 (11) varsayilir */
    for (c = 0; c < cycles; c++) {
        for (i = 1; i <= 4u; i++) {
            uint8_t idx = (dir > 0) ? (uint8_t)(i % 4u) : (uint8_t)((4u - i) % 4u);
            encoder_update(e, k_cw_seq[idx]);
        }
    }
}

static void test_encoder_detents(void)
{
    encoder_t e;

    encoder_init(&e, 4u, 3u);
    CHECK(e.steps_per_detent == 4u);
    feed_cycle(&e, +1, 1);
    CHECK(encoder_consume_delta(&e) == 1);
    CHECK(encoder_consume_delta(&e) == 0);

    feed_cycle(&e, +1, 3);
    CHECK(encoder_consume_delta(&e) == 3);

    feed_cycle(&e, -1, 2);
    CHECK(encoder_consume_delta(&e) == -2);

    /* Yarim detent: 2 adim ileri -> detent yok, sonra 2 adim daha -> 1 */
    encoder_init(&e, 4u, 3u);
    encoder_update(&e, 1u);
    encoder_update(&e, 0u);
    CHECK(encoder_consume_delta(&e) == 0);
    encoder_update(&e, 2u);
    encoder_update(&e, 3u);
    CHECK(encoder_consume_delta(&e) == 1);

    /* Geri donus (titreme): bir adim ileri bir adim geri -> net 0 */
    encoder_init(&e, 4u, 3u);
    encoder_update(&e, 1u);
    encoder_update(&e, 3u);
    encoder_update(&e, 1u);
    encoder_update(&e, 3u);
    CHECK(encoder_consume_delta(&e) == 0);
    feed_cycle(&e, +1, 1);
    CHECK(encoder_consume_delta(&e) == 1);
}

static void test_encoder_steps_config(void)
{
    encoder_t e;

    encoder_init(&e, 1u, 3u);
    feed_cycle(&e, +1, 1);
    CHECK(encoder_consume_delta(&e) == 4);

    encoder_init(&e, 2u, 3u);
    feed_cycle(&e, -1, 1);
    CHECK(encoder_consume_delta(&e) == -2);

    /* Gecersiz adim sayisi -> 4'e sabitlenir; set ile gecersiz deger yoksayilir */
    encoder_init(&e, 0u, 3u);
    CHECK(e.steps_per_detent == 4u);
    encoder_init(&e, 9u, 3u);
    CHECK(e.steps_per_detent == 4u);
    encoder_set_steps_per_detent(&e, 2u);
    CHECK(e.steps_per_detent == 2u);
    encoder_set_steps_per_detent(&e, 0u);
    CHECK(e.steps_per_detent == 2u);
    encoder_set_steps_per_detent(&e, 5u);
    CHECK(e.steps_per_detent == 2u);

    /* Farkli baslangic fazlari (0, 1, 2) ve set_steps_per_detent'in sub_steps sifirlamasi */
    encoder_init(&e, 4u, 0u);   /* 00 -> 10 -> 11 -> 01 -> 00 */
    encoder_update(&e, 2u);
    encoder_update(&e, 3u);
    CHECK(e.sub_steps == 2);
    encoder_set_steps_per_detent(&e, 2u);
    CHECK(e.sub_steps == 0);
    encoder_update(&e, 1u);
    encoder_update(&e, 0u);
    CHECK(encoder_consume_delta(&e) == 1);
}

static void test_encoder_invalid_and_saturation(void)
{
    encoder_t e;
    unsigned i;

    /* 11 -> 00 gecersiz sicrama: sayilmaz, ama yeni durumdan senkron devam */
    encoder_init(&e, 4u, 3u);
    encoder_update(&e, 0u);
    CHECK(e.invalid_count == 1u);
    CHECK(encoder_consume_delta(&e) == 0);
    CHECK(e.sub_steps == 0);
    encoder_update(&e, 3u);     /* 00 -> 11 gecersiz */
    CHECK(e.invalid_count == 2u);
    CHECK(encoder_consume_delta(&e) == 0);

    /* Ayni durum tekrari etkisiz */
    encoder_update(&e, 3u);
    CHECK(e.invalid_count == 2u);

    /* 3 gecerli kenar + 1 capraz sicrama + 1 gecerli kenar -> 0 centik
     * (sicrama kismi birikimi sifirlar; 4 adim/detent) */
    encoder_init(&e, 4u, 3u);
    encoder_update(&e, 1u);     /* 11 -> 01 (+1) */
    encoder_update(&e, 0u);     /* 01 -> 00 (+1) */
    encoder_update(&e, 2u);     /* 00 -> 10 (+1) */
    CHECK(e.sub_steps == 3);
    encoder_update(&e, 1u);     /* 10 -> 01 capraz sicrama */
    CHECK(e.invalid_count == 1u);
    CHECK(e.sub_steps == 0);
    encoder_update(&e, 0u);     /* 01 -> 00 (+1) */
    CHECK(encoder_consume_delta(&e) == 0);
    CHECK(e.sub_steps == 1);

    /* Doygunluk: 1 adim/detent, cok fazla CW -> INT16_MAX'te kalir */
    encoder_init(&e, 1u, 3u);
    for (i = 0; i < 70000u; i++) {
        encoder_update(&e, k_cw_seq[(i + 1u) % 4u]);
    }
    CHECK(e.delta == INT16_MAX);
    CHECK(encoder_consume_delta(&e) == INT16_MAX);

    encoder_init(&e, 1u, 3u);
    for (i = 0; i < 70000u; i++) {
        encoder_update(&e, k_cw_seq[(4u - ((i + 1u) % 4u)) % 4u]);
    }
    CHECK(e.delta == INT16_MIN);

    /* NULL guvenligi */
    encoder_update(NULL, 1u);
    CHECK(encoder_consume_delta(NULL) == 0);
}

/* ------------------------------------------------------------------------- */
/* Buton debounce                                                              */
/* ------------------------------------------------------------------------- */

static void test_button_debounce(void)
{
    btn_debounce_t b;
    uint32_t t = 1000u;

    btn_debounce_init(&b, 0u, 0u);
    CHECK(b.debounce_ms == 20u);
    CHECK(b.long_ms == 800u);

    /* 20 ms'den kisa titreme -> olay yok */
    btn_debounce_update(&b, true, t);
    btn_debounce_update(&b, true, t + 10u);
    btn_debounce_update(&b, false, t + 15u);
    btn_debounce_update(&b, false, t + 50u);
    CHECK(!b.just_pressed && !b.held);

    /* Kararli basma: 20 ms sonra just_pressed (tek sefer) */
    t = 2000u;
    btn_debounce_update(&b, true, t);
    CHECK(!b.just_pressed);
    btn_debounce_update(&b, true, t + 19u);
    CHECK(!b.just_pressed && !b.held);
    btn_debounce_update(&b, true, t + 20u);
    CHECK(b.just_pressed && b.held && !b.just_released);
    btn_debounce_update(&b, true, t + 21u);
    CHECK(!b.just_pressed && b.held);

    /* Uzun basma: basma ani t+20; 800 ms sonra = t+820 tek sefer */
    btn_debounce_update(&b, true, t + 819u);
    CHECK(!b.long_press);
    btn_debounce_update(&b, true, t + 820u);
    CHECK(b.long_press);
    btn_debounce_update(&b, true, t + 900u);
    CHECK(!b.long_press && b.held);

    /* Birakma: debounce sonrasi just_released */
    btn_debounce_update(&b, false, t + 1000u);
    CHECK(b.held && !b.just_released);
    btn_debounce_update(&b, false, t + 1020u);
    CHECK(b.just_released && !b.held);
    btn_debounce_update(&b, false, t + 1021u);
    CHECK(!b.just_released && !b.held);

    /* Kisa basma uzun basma uretmez */
    t = 5000u;
    btn_debounce_update(&b, true, t);
    btn_debounce_update(&b, true, t + 20u);
    CHECK(b.just_pressed);
    btn_debounce_update(&b, false, t + 100u);
    btn_debounce_update(&b, false, t + 120u);
    CHECK(b.just_released && !b.long_press);
    btn_debounce_update(&b, false, t + 2000u);
    CHECK(!b.long_press);

    /* Ikinci uzun basma yeniden tetiklenir */
    t = 10000u;
    btn_debounce_update(&b, true, t);
    btn_debounce_update(&b, true, t + 20u);
    CHECK(b.just_pressed);
    btn_debounce_update(&b, true, t + 820u);
    CHECK(b.long_press);

    /* Basili iken 20 ms'den kisa birakma gurultusu: just_released uretmez, press_ms korunur */
    t = 20000u;
    btn_debounce_update(&b, false, t);
    btn_debounce_update(&b, false, t + 20u);
    CHECK(b.just_released && !b.held);
    btn_debounce_update(&b, true, t + 30u);
    btn_debounce_update(&b, true, t + 50u);
    CHECK(b.just_pressed && b.held);
    btn_debounce_update(&b, false, t + 100u);   /* kisa glitch */
    btn_debounce_update(&b, false, t + 115u);
    btn_debounce_update(&b, true, t + 116u);
    CHECK(!b.just_released && b.held);
    btn_debounce_update(&b, true, t + 850u);    /* t+50 + 800 */
    CHECK(b.long_press);

    /* NULL guvenligi */
    btn_debounce_update(NULL, true, 0u);
    btn_debounce_init(NULL, 1u, 1u);
}

static void test_button_wraparound(void)
{
    btn_debounce_t b;
    uint32_t t = 0xFFFFFFF0u;   /* 32-bit sarilmaya yakin */

    btn_debounce_init(&b, 20u, 800u);
    btn_debounce_update(&b, true, t);
    btn_debounce_update(&b, true, t + 10u);   /* sarilmadan */
    CHECK(!b.just_pressed);
    btn_debounce_update(&b, true, t + 20u);   /* 4 (sarilmis) */
    CHECK(b.just_pressed && b.held);
    btn_debounce_update(&b, true, t + 820u);
    CHECK(b.long_press);
}

/* ------------------------------------------------------------------------- */
/* Katman LED'leri                                                             */
/* ------------------------------------------------------------------------- */

static void test_cpx_table(void)
{
    uint8_t dir = 0xFFu, val = 0xFFu;
    unsigned i;

    CHECK(layer_leds_cpx_pin_state(0u, &dir, &val) && dir == 0x3u && val == 0x1u);
    CHECK(layer_leds_cpx_pin_state(1u, &dir, &val) && dir == 0x3u && val == 0x2u);
    CHECK(layer_leds_cpx_pin_state(2u, &dir, &val) && dir == 0x6u && val == 0x2u);
    CHECK(layer_leds_cpx_pin_state(3u, &dir, &val) && dir == 0x6u && val == 0x4u);

    CHECK(!layer_leds_cpx_pin_state(4u, &dir, &val));
    CHECK(dir == 0u && val == 0u);
    CHECK(!layer_leds_cpx_pin_state(255u, NULL, NULL));

    /* Her LED: tam 1 HIGH + 1 LOW cikis + 1 Hi-Z; val yalniz dir icinde; yalniz 3 pin (bit 3+ yok) */
    for (i = 0; i < 4u; i++) {
        unsigned pop_dir, pop_val;
        layer_leds_cpx_pin_state((uint8_t)i, &dir, &val);
        pop_dir = (unsigned)((dir & 1u) + ((dir >> 1) & 1u) + ((dir >> 2) & 1u));
        pop_val = (unsigned)((val & 1u) + ((val >> 1) & 1u) + ((val >> 2) & 1u));
        CHECK(pop_dir == 2u);
        CHECK(pop_val == 1u);
        CHECK((val & (uint8_t)~dir) == 0u);
        CHECK((dir & 0xF8u) == 0u);
    }

    /* Tum 4 LED benzersiz (dir,val) cifti */
    for (i = 0; i < 4u; i++) {
        unsigned j;
        uint8_t d1, v1, d2, v2;
        layer_leds_cpx_pin_state((uint8_t)i, &d1, &v1);
        for (j = i + 1u; j < 4u; j++) {
            layer_leds_cpx_pin_state((uint8_t)j, &d2, &v2);
            CHECK(!(d1 == d2 && v1 == v2));
        }
    }
}

static void test_cpx_next(void)
{
    uint8_t idx = 0u;

    CHECK(!layer_leds_cpx_next(0u, &idx));
    CHECK(!layer_leds_cpx_next(0xFu, NULL));

    idx = 0u;
    CHECK(layer_leds_cpx_next(0x5u, &idx) && idx == 2u);   /* 0 ve 2 yanik */
    CHECK(layer_leds_cpx_next(0x5u, &idx) && idx == 0u);
    CHECK(layer_leds_cpx_next(0x5u, &idx) && idx == 2u);

    idx = 1u;
    CHECK(layer_leds_cpx_next(0x2u, &idx) && idx == 1u);   /* tek LED kendine doner */

    idx = 200u;                                             /* gecersiz baslangic */
    CHECK(layer_leds_cpx_next(0xFu, &idx) && idx == 0u);
    CHECK(layer_leds_cpx_next(0xFu, &idx) && idx == 1u);
    CHECK(layer_leds_cpx_next(0xFu, &idx) && idx == 2u);
    CHECK(layer_leds_cpx_next(0xFu, &idx) && idx == 3u);
    CHECK(layer_leds_cpx_next(0xFu, &idx) && idx == 0u);

    /* Ust bitler maskelenir */
    idx = 0u;
    CHECK(!layer_leds_cpx_next(0xF0u, &idx));
}

static void test_layer_leds_state(void)
{
    uint8_t dir, val;

    layer_leds_init();
    CHECK(layer_leds_get_mask() == 0u);

    layer_leds_set_mask(0xFFu);
    CHECK(layer_leds_get_mask() == 0x0Fu);

    layer_leds_set_active_layer(2u);
    CHECK(layer_leds_get_mask() == 0x4u);
    layer_leds_set_active_layer(4u);
    CHECK(layer_leds_get_mask() == 0u);

#if BOARD_REV >= 22
    /* Rev 2.2: tek LED sabit surulur, PB21 hicbir zaman (bit 3) maskede yok */
    layer_leds_set_active_layer(3u);
    layer_leds_get_cpx_output(&dir, &val);
    CHECK(dir == 0x6u && val == 0x4u);
    layer_leds_tick();
    layer_leds_get_cpx_output(&dir, &val);
    CHECK(dir == 0x6u && val == 0x4u);

    /* Hepsi kapali -> hepsi Hi-Z */
    layer_leds_set_mask(0u);
    layer_leds_get_cpx_output(&dir, &val);
    CHECK(dir == 0u && val == 0u);

    /* Coklu maskeden baska ayrik maskeye geciste aktif LED aninda yeni gruba gecer */
    layer_leds_set_mask(0x3u);   /* LED0 veya LED1 */
    layer_leds_tick();
    layer_leds_set_mask(0xCu);   /* LED2 veya LED3 -> eski LED artik kapali */
    layer_leds_get_cpx_output(&dir, &val);
    CHECK(dir == 0x6u && (val == 0x2u || val == 0x4u));

    /* Maske 0b0101: tick LED0 / LED2 arasinda doner */
    layer_leds_set_mask(0x5u);
    {
        unsigned seen0 = 0, seen2 = 0, n;
        for (n = 0; n < 8u; n++) {
            layer_leds_tick();
            layer_leds_get_cpx_output(&dir, &val);
            if (dir == 0x3u && val == 0x1u) {
                seen0++;
            } else if (dir == 0x6u && val == 0x2u) {
                seen2++;
            } else {
                CHECK(0);
            }
            CHECK((dir & 0xF8u) == 0u);
        }
        CHECK(seen0 == 4u && seen2 == 4u);
    }

    /* 4 LED hepsi yanik: 4 tick'te hepsi gorulur */
    layer_leds_set_mask(0xFu);
    {
        unsigned seen_mask = 0u, n;
        for (n = 0; n < 4u; n++) {
            unsigned led;
            layer_leds_tick();
            layer_leds_get_cpx_output(&dir, &val);
            for (led = 0; led < 4u; led++) {
                uint8_t d, v;
                layer_leds_cpx_pin_state((uint8_t)led, &d, &v);
                if (d == dir && v == val) {
                    seen_mask |= 1u << led;
                }
            }
        }
        CHECK(seen_mask == 0xFu);
    }
#else
    /* Rev 2.1: charlieplex cikis kullanilmaz, tick bos islem */
    layer_leds_set_mask(0x9u);
    layer_leds_tick();
    layer_leds_get_cpx_output(&dir, &val);
    CHECK(dir == 0u && val == 0u);
    CHECK(layer_leds_get_mask() == 0x9u);
    (void)dir;
    (void)val;
#endif
}

static void test_pin_constants(void)
{
    /* sr165.h sozlesmesi ile board_pins.h uyumu */
    CHECK(PIN_PB_WAKEUP == (1u << 0));
    CHECK(PIN_PB_ENC_A == (1u << 1));
    CHECK(PIN_PB_ENC_B == (1u << 2));
    CHECK(PIN_PB_SR_DATA == (1u << 3));
    CHECK(PIN_PB_SR_LATCH == (1u << 5));
    CHECK(PIN_PB_SR_SCK == (1u << 6));
#if BOARD_REV >= 22
    CHECK((PIN_PB_LEDS_CPX_MASK & PIN_PB_MUX_SEL) == 0u);
#endif
}

int main(void)
{
    test_decode_basic();
    test_decode_each_key();
    test_decode_buttons_and_all();
    test_read_sequence();
    test_wakeup_flag();
    test_encoder_table();
    test_encoder_detents();
    test_encoder_steps_config();
    test_encoder_invalid_and_saturation();
    test_button_debounce();
    test_button_wraparound();
    test_cpx_table();
    test_cpx_next();
    test_layer_leds_state();
    test_pin_constants();

    if (g_failures) {
        fprintf(stderr, "test_sr165_enc: %d basarisiz\n", g_failures);
        return 1;
    }
    printf("test_sr165_enc: TUM TESTLER GECTI (BOARD_REV=%d)\n", BOARD_REV);
    return 0;
}
