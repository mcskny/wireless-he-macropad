#include "rgb_sk6812.h"
#include "pwr_rails.h"
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

typedef enum {
    EVT_PWR_TPS_EN = 1,
    EVT_PWR_NEO_LOW,
    EVT_RGB_INIT_LOW,
    EVT_RGB_STOP_LOW,
    EVT_RGB_DELAY_US,
    EVT_RGB_START_DMA
} evt_kind_t;

typedef struct {
    evt_kind_t kind;
    uint32_t   val;
    unsigned   seq;
} evt_t;

#define MAX_EVTS 256u

static struct {
    bool     vbus;
    bool     chg_stat_low;
    bool     tps_en;
    bool     dma_busy;
    bool     fail_dma;
    unsigned dma_calls;
    size_t   last_dma_count;
    uint32_t last_dma_words[RGB_DMA_WORDS];
    rgb_timing_t last_timing;
    uint32_t last_delay_us;
    uint32_t now_us;
    uint32_t last_end_us;
    bool     use_clock;
    uint32_t gap_at_start[8];
    unsigned gap_n;
    unsigned delay_calls;
    evt_t    log[MAX_EVTS];
    unsigned log_len;
    unsigned seq_counter;
} g_mock;

static void reset_mock(bool vbus, bool chg_stat_low)
{
    memset(&g_mock, 0, sizeof(g_mock));
    g_mock.vbus         = vbus;
    g_mock.chg_stat_low = chg_stat_low;
}

static void clear_log(void)
{
    g_mock.log_len = 0u;
}

static void record_evt(evt_kind_t kind, uint32_t val)
{
    unsigned s = g_mock.seq_counter++;
    if (g_mock.log_len < MAX_EVTS) {
        g_mock.log[g_mock.log_len].kind = kind;
        g_mock.log[g_mock.log_len].val  = val;
        g_mock.log[g_mock.log_len].seq  = s;
        g_mock.log_len++;
    }
}

static int find_first_evt(evt_kind_t kind, uint32_t val)
{
    unsigned i;
    for (i = 0u; i < g_mock.log_len; i++) {
        if (g_mock.log[i].kind == kind && g_mock.log[i].val == val) {
            return (int)g_mock.log[i].seq;
        }
    }
    return -1;
}

static int find_last_evt(evt_kind_t kind, uint32_t val)
{
    int i;
    for (i = (int)g_mock.log_len - 1; i >= 0; i--) {
        if (g_mock.log[i].kind == kind && g_mock.log[i].val == val) {
            return (int)g_mock.log[i].seq;
        }
    }
    return -1;
}

/* Mock pwr_rails HAL */
static void mock_pwr_analog(bool high) { (void)high; }
static void mock_pwr_dig(bool low) { (void)low; }
static void mock_pwr_chg_dis(bool high) { (void)high; }
static bool mock_pwr_vbus(void) { return g_mock.vbus; }
static bool mock_pwr_chg_stat(void) { return g_mock.chg_stat_low; }
static void mock_pwr_delay_us(uint32_t us) { (void)us; }

static void mock_pwr_tps(bool high)
{
    g_mock.tps_en = high;
    record_evt(EVT_PWR_TPS_EN, high ? 1u : 0u);
}

static void mock_pwr_neo_low(void)
{
    record_evt(EVT_PWR_NEO_LOW, 0u);
}

static const pwr_rails_hal_t g_pwr_hal = {
    .write_analog_en    = mock_pwr_analog,
    .write_dig_en_n     = mock_pwr_dig,
    .write_tps_en       = mock_pwr_tps,
    .write_neopixel_low = mock_pwr_neo_low,
    .write_chg_disable  = mock_pwr_chg_dis,
    .read_vbus_sense    = mock_pwr_vbus,
    .read_chg_stat_low  = mock_pwr_chg_stat,
    .delay_us           = mock_pwr_delay_us
};

/* Mock RGB HAL */
static void mock_rgb_init_low(void)
{
    g_mock.dma_busy = false;
    record_evt(EVT_RGB_INIT_LOW, 0u);
}

static bool mock_rgb_start_dma(const uint32_t *words, size_t count, rgb_timing_t timing)
{
    if (g_mock.fail_dma || !words || count > RGB_DMA_WORDS) {
        return false;
    }
    if (g_mock.use_clock && g_mock.gap_n < 8u) {
        g_mock.gap_at_start[g_mock.gap_n++] = g_mock.now_us - g_mock.last_end_us;
    }
    memcpy(g_mock.last_dma_words, words, count * sizeof(uint32_t));
    g_mock.last_dma_count = count;
    g_mock.last_timing    = timing;
    g_mock.dma_calls++;
    record_evt(EVT_RGB_START_DMA, (uint32_t)count);
    return true;
}

static bool mock_rgb_is_busy(void)
{
    return g_mock.dma_busy;
}

static void mock_rgb_stop_low(void)
{
    g_mock.dma_busy = false;
    record_evt(EVT_RGB_STOP_LOW, 0u);
}

static void mock_rgb_delay_us(uint32_t us)
{
    g_mock.delay_calls++;
    g_mock.last_delay_us = us;
    g_mock.now_us += us; /* sanal saat: bekleme zamani ilerletir */
    record_evt(EVT_RGB_DELAY_US, us);
}

static uint32_t mock_rgb_now_us(void) { return g_mock.now_us; }
static uint32_t mock_rgb_last_end_us(void) { return g_mock.last_end_us; }

static const rgb_sk6812_hal_t g_rgb_hal = {
    .init_pin_low       = mock_rgb_init_low,
    .start_dma          = mock_rgb_start_dma,
    .is_busy            = mock_rgb_is_busy,
    .stop_and_force_low = mock_rgb_stop_low,
    .delay_us           = mock_rgb_delay_us
};

static rgb_sk6812_hal_t g_rgb_hal_clk = {
    .init_pin_low       = mock_rgb_init_low,
    .start_dma          = mock_rgb_start_dma,
    .is_busy            = mock_rgb_is_busy,
    .stop_and_force_low = mock_rgb_stop_low,
    .delay_us           = mock_rgb_delay_us,
    .now_us             = mock_rgb_now_us,
    .last_end_us        = mock_rgb_last_end_us
};

/* Yardimci: DMA sozcuklerini WS2812/SK6812 GRB sirasindan geri cozer */
static void decode_dma_words(const uint32_t words[RGB_DMA_WORDS],
                             uint32_t t0h,
                             uint32_t t1h,
                             rgb_color_t out[RGB_LED_COUNT])
{
    unsigned i;
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        uint8_t grb[3] = { 0u, 0u, 0u };
        unsigned byte_idx;
        for (byte_idx = 0u; byte_idx < 3u; byte_idx++) {
            unsigned bit;
            uint8_t v = 0u;
            for (bit = 0u; bit < 8u; bit++) {
                uint32_t w = words[i * 24u + byte_idx * 8u + bit];
                CHECK(w == t0h || w == t1h);
                v = (uint8_t)((v << 1) | ((w == t1h) ? 1u : 0u));
            }
            grb[byte_idx] = v;
        }
        out[i].g = grb[0];
        out[i].r = grb[1];
        out[i].b = grb[2];
    }
    for (i = RGB_LED_COUNT * 24u; i < RGB_DMA_WORDS; i++) {
        CHECK(words[i] == 0u);
    }
}

static void test_timing_calculation(void)
{
    rgb_timing_t t62 = rgb_calc_timing(62400000u);
    rgb_timing_t t78 = rgb_calc_timing(78000000u);
    rgb_timing_t t0  = rgb_calc_timing(0u);

    /* 62.4 MHz: tam olarak period=78 (1250 ns), t0h=22 (~353 ns), t1h=37 (~593 ns) */
    CHECK(t62.period == 78u);
    CHECK(t62.t0h == 22u);
    CHECK(t62.t1h == 37u);

    /* 78 MHz: period=98 (~1256 ns), t0h=27 (~346 ns), t1h=47 (~603 ns) */
    CHECK(t78.period == 98u);
    CHECK(t78.t0h == 27u);
    CHECK(t78.t1h == 47u);

    /* Gecersiz/sifir saatte guvenli 62.4 MHz varsayilani */
    CHECK(t0.period == 78u && t0.t0h == 22u && t0.t1h == 37u);

    /* sim/src/ws2812.rs penceresi (ns, 62.4 MHz; 1 sayac = 1e9/62.4e6 ns):
     * esik 450 ns, T0H/T1H 150..750, T1L 350..900, T0L 650..1200 */
    {
        uint64_t ns_per_1000 = 1000000000000ULL / 62400000ULL; /* 16025 = 16.025 ns * 1000 */
        uint64_t t0h_ns = (t62.t0h * ns_per_1000) / 1000u;
        uint64_t t1h_ns = (t62.t1h * ns_per_1000) / 1000u;
        uint64_t t0l_ns = ((t62.period - t62.t0h) * ns_per_1000) / 1000u;
        uint64_t t1l_ns = ((t62.period - t62.t1h) * ns_per_1000) / 1000u;
        CHECK(t0h_ns >= 150u && t0h_ns < 450u);      /* '0' olarak okunur */
        CHECK(t1h_ns >= 450u && t1h_ns <= 750u);     /* '1' olarak okunur */
        CHECK(t0l_ns >= 650u && t0l_ns <= 1200u);
        CHECK(t1l_ns >= 350u && t1l_ns <= 900u);
        CHECK(t1h_ns >= 580u && t1h_ns <= 620u);     /* SK6812 T1H ~600 ns */
        /* Reset kuyrugu: 80 sozcuk * 1250 ns = 100 us; FIFO (8 sozcuk) dusulse 90 us >= 80 us */
        CHECK((RGB_RESET_WORDS * (uint64_t)t62.period * ns_per_1000) / 1000u >= 80000u + 8u * 1250u);
    }
}

static void test_grb_encoding_and_brightness(void)
{
    rgb_color_t leds[RGB_LED_COUNT];
    rgb_color_t decoded[RGB_LED_COUNT];
    uint32_t words[RGB_DMA_WORDS];
    size_t n;
    unsigned i;

    memset(leds, 0, sizeof(leds));
    leds[0] = (rgb_color_t){ 0x22u, 0x11u, 0x33u }; /* Emulator testine benzer GRB: 0x11, 0x22, 0x33 */
    leds[1] = (rgb_color_t){ 0xFFu, 0x00u, 0x80u };
    leds[11] = (rgb_color_t){ 0xAAu, 0x55u, 0xF0u };

    /* Tam parlaklik (255) -> kayipsiz GRB kodlama + 80 sifir reset sozcugu */
    n = rgb_encode_dma_words(leds, 255u, 22u, 37u, words, RGB_DMA_WORDS);
    CHECK(n == RGB_DMA_WORDS);
    CHECK(n == 368u);

    /* LED 0 ilk bayt G=0x11 (0001_0001) MSB once kontrol */
    CHECK(words[0] == 22u && words[1] == 22u && words[2] == 22u && words[3] == 37u);
    CHECK(words[4] == 22u && words[5] == 22u && words[6] == 22u && words[7] == 37u);
    /* LED 0 ikinci bayt R=0x22 (0010_0010) */
    CHECK(words[8] == 22u && words[9] == 22u && words[10] == 37u && words[11] == 22u);
    /* LED 0 ucuncu bayt B=0x33 (0011_0011) */
    CHECK(words[16] == 22u && words[17] == 22u && words[18] == 37u && words[19] == 37u);

    decode_dma_words(words, 22u, 37u, decoded);
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        CHECK(decoded[i].r == leds[i].r);
        CHECK(decoded[i].g == leds[i].g);
        CHECK(decoded[i].b == leds[i].b);
    }

    /* Parlaklik olcekleme: (val * 64 + 127) / 255 */
    n = rgb_encode_dma_words(leds, 64u, 22u, 37u, words, RGB_DMA_WORDS);
    CHECK(n == RGB_DMA_WORDS);
    decode_dma_words(words, 22u, 37u, decoded);
    CHECK(decoded[1].r == 64u);
    CHECK(decoded[1].g == 0u);
    CHECK(decoded[1].b == (uint8_t)((0x80u * 64u + 127u) / 255u));

    /* Parlaklik 0 -> tum bitler t0h, son 80 sozcuk 0 */
    n = rgb_encode_dma_words(leds, 0u, 22u, 37u, words, RGB_DMA_WORDS);
    CHECK(n == RGB_DMA_WORDS);
    for (i = 0u; i < RGB_LED_COUNT * 24u; i++) {
        CHECK(words[i] == 22u);
    }
    for (i = RGB_LED_COUNT * 24u; i < RGB_DMA_WORDS; i++) {
        CHECK(words[i] == 0u);
    }

    /* Tampon yetersiz veya NULL argumanlar */
    CHECK(rgb_encode_dma_words(leds, 255u, 22u, 37u, words, RGB_DMA_WORDS - 1u) == 0u);
    CHECK(rgb_encode_dma_words(NULL, 255u, 22u, 37u, words, RGB_DMA_WORDS) == 0u);
    CHECK(rgb_encode_dma_words(leds, 255u, 22u, 37u, NULL, RGB_DMA_WORDS) == 0u);

    /* Sarj parlaklik tavani */
    CHECK(rgb_effective_brightness(200u, false, 64u) == 200u);
    CHECK(rgb_effective_brightness(200u, true, 64u) == 64u);
    CHECK(rgb_effective_brightness(40u, true, 64u) == 40u);
    CHECK(rgb_effective_brightness(200u, true, 0u) == 0u);
}

static void test_effects_and_current_estimate(void)
{
    rgb_engine_t eng;
    uint16_t ma_off, ma_full, ma_dim, ma_bat;
    unsigned i;

    rgb_engine_init(&eng);

    /* OFF */
    rgb_engine_render(&eng, 0u, 0u);
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        CHECK(eng.frame[i].r == 0u && eng.frame[i].g == 0u && eng.frame[i].b == 0u);
    }

    /* STATIC */
    rgb_engine_set_static_color(&eng, (rgb_color_t){ 255u, 255u, 255u });
    rgb_engine_set_mode(&eng, RGB_MODE_STATIC);
    rgb_engine_render(&eng, 10u, 0u);
    CHECK(eng.frame[0].r == 255u && eng.frame[11].b == 255u);

    /* Akim tahmini (dogrulanmadi): 12 LED * (3*12 + 1) = 444 mA @ 5V, boost kapaliyken 0 mA */
    ma_off  = rgb_estimate_current_ma(eng.frame, 255u, false);
    ma_full = rgb_estimate_current_ma(eng.frame, 255u, true);
    ma_dim  = rgb_estimate_current_ma(eng.frame, 64u, true);
    ma_bat  = rgb_estimate_vbat_current_ma(ma_full, 3700u);
    CHECK(ma_off == 0u);
    CHECK(ma_full == 444u);
    CHECK(ma_dim > 12u && ma_dim < ma_full);
    CHECK(ma_bat > ma_full); /* 5V/3.7V / 0.85 > 1.5x */

    /* BREATHING: t=0 -> 0, t=period/2 -> zirve, t=period -> 0 */
    rgb_engine_set_breath_period(&eng, 2000u);
    rgb_engine_set_mode(&eng, RGB_MODE_BREATHING);
    rgb_engine_render(&eng, 0u, 0u);
    CHECK(eng.frame[0].r == 0u);
    rgb_engine_render(&eng, 500u, 0u);
    CHECK(eng.frame[0].r > 100u && eng.frame[0].r < 160u);
    rgb_engine_render(&eng, 1000u, 0u);
    CHECK(eng.frame[0].r == 255u);
    rgb_engine_render(&eng, 2000u, 0u);
    CHECK(eng.frame[0].r == 0u);

    /* LAYER_COLOR */
    rgb_engine_set_layer_color(&eng, 2u, (rgb_color_t){ 10u, 20u, 30u });
    rgb_engine_set_layer(&eng, 2u);
    rgb_engine_set_mode(&eng, RGB_MODE_LAYER_COLOR);
    rgb_engine_render(&eng, 2050u, 0u);
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        CHECK(eng.frame[i].r == 10u && eng.frame[i].g == 20u && eng.frame[i].b == 30u);
    }

    /* REACTIVE: tus 3 basili -> zirve; 200 ms sonra yari; 400 ms sonra taban */
    rgb_engine_set_reactive_colors(&eng,
                                   (rgb_color_t){ 0u, 0u, 0u },
                                   (rgb_color_t){ 200u, 100u, 50u },
                                   400u);
    rgb_engine_set_mode(&eng, RGB_MODE_REACTIVE);
    rgb_engine_render(&eng, 3000u, (uint16_t)(1u << 3));
    CHECK(eng.frame[3].r == 200u && eng.frame[3].g == 100u && eng.frame[3].b == 50u);
    CHECK(eng.frame[0].r == 0u);

    rgb_engine_render(&eng, 3200u, 0u);
    CHECK(eng.frame[3].r >= 98u && eng.frame[3].r <= 102u);

    rgb_engine_render(&eng, 3400u, 0u);
    CHECK(eng.frame[3].r == 0u && eng.frame[3].g == 0u && eng.frame[3].b == 0u);
}

static bool frame_equal(const rgb_color_t a[RGB_LED_COUNT], const rgb_color_t b[RGB_LED_COUNT])
{
    return memcmp(a, b, sizeof(rgb_color_t) * RGB_LED_COUNT) == 0;
}

static unsigned count_lit_leds(const rgb_color_t frame[RGB_LED_COUNT])
{
    unsigned n = 0u;
    unsigned i;
    for (i = 0u; i < RGB_LED_COUNT; i++) {
        if (frame[i].r != 0u || frame[i].g != 0u || frame[i].b != 0u) {
            n++;
        }
    }
    return n;
}

static void test_new_grid_effects(void)
{
    rgb_engine_t eng;
    rgb_color_t snap_a[RGB_LED_COUNT];
    rgb_color_t snap_b[RGB_LED_COUNT];
    pwr_rails_t pwr;
    rgb_sk6812_t drv;
    unsigned i;

    CHECK(RGB_MODE_WAVE == 5);
    CHECK(RGB_MODE_RAINBOW == 6);
    CHECK(RGB_MODE_SWEEP == 7);
    CHECK(RGB_MODE_SNAKE == 8);
    CHECK(RGB_MODE_STARLIGHT == 9);

    rgb_engine_init(&eng);
    rgb_engine_set_static_color(&eng, (rgb_color_t){ 240u, 120u, 60u });
    rgb_engine_set_breath_period(&eng, 1200u);

    /* 1. WAVE: deterministik, faz farkli ve periyodik */
    rgb_engine_set_mode(&eng, RGB_MODE_WAVE);
    rgb_engine_render(&eng, 0u, 0u);
    memcpy(snap_a, eng.frame, sizeof(snap_a));
    /* t=0'da sol ust (LED 0, phase=0 -> lvl=0) ile sag alt (LED 11) farkli olmali */
    CHECK(snap_a[0].r == 0u && snap_a[0].g == 0u && snap_a[0].b == 0u);
    CHECK(snap_a[2].r > 0u || snap_a[11].r > 0u);
    /* Ayni t icin birebir deterministik */
    rgb_engine_render(&eng, 300u, 0u);
    memcpy(snap_b, eng.frame, sizeof(snap_b));
    CHECK(!frame_equal(snap_a, snap_b));
    rgb_engine_render(&eng, 1200u, 0u);
    CHECK(frame_equal(snap_a, eng.frame));

    /* 2. RAINBOW: tum 12 LED parlak, uzamsal renk farki ve periyodik */
    rgb_engine_set_mode(&eng, RGB_MODE_RAINBOW);
    rgb_engine_render(&eng, 0u, 0u);
    memcpy(snap_a, eng.frame, sizeof(snap_a));
    CHECK(count_lit_leds(snap_a) == RGB_LED_COUNT);
    /* LED 0 (hue=0 -> kirmizi) vs LED 2 (col=2 -> yesilimsi) */
    CHECK(snap_a[0].r == 255u && snap_a[0].g == 0u && snap_a[0].b == 0u);
    CHECK(memcmp(&snap_a[0], &snap_a[2], sizeof(rgb_color_t)) != 0);
    rgb_engine_render(&eng, 400u, 0u);
    CHECK(!frame_equal(snap_a, eng.frame));
    rgb_engine_render(&eng, 1200u, 0u);
    CHECK(frame_equal(snap_a, eng.frame));

    /* 3. SWEEP: parlak darbe 3x4 (col=i%3, row=i/3 -> s=col*4+row) boyunca kayar */
    rgb_engine_set_mode(&eng, RGB_MODE_SWEEP);
    rgb_engine_render(&eng, 0u, 0u);
    memcpy(snap_a, eng.frame, sizeof(snap_a));
    CHECK(snap_a[0].r == 240u && snap_a[0].g == 120u && snap_a[0].b == 60u);
    CHECK(snap_a[2].r == 0u && snap_a[2].g == 0u && snap_a[2].b == 0u);
    rgb_engine_render(&eng, 800u, 0u); /* center = 8*256 -> s=8 = sag ust LED 2 parlak, LED 0 sonuk */
    memcpy(snap_b, eng.frame, sizeof(snap_b));
    CHECK(snap_b[2].r == 240u && snap_b[2].g == 120u && snap_b[2].b == 60u);
    CHECK(snap_b[0].r == 0u && snap_b[0].g == 0u && snap_b[0].b == 0u);
    rgb_engine_render(&eng, 1200u, 0u);
    CHECK(frame_equal(snap_a, eng.frame));

    /* 4. SNAKE: yilan kuyrugu (en fazla 4 LED) 3x4 serpentin sirayla ilerler */
    rgb_engine_set_effect_flags(&eng, RGB_EFFECT_FLAG_COLORFUL);
    rgb_engine_set_mode(&eng, RGB_MODE_SNAKE);
    rgb_engine_render(&eng, 0u, 0u);
    memcpy(snap_a, eng.frame, sizeof(snap_a));
    /* t=0: kafa path[0]=LED 0'da, kuyruk LED 5,8,11'e sarar; LED 4,6,7 sonuk */
    CHECK(count_lit_leds(snap_a) >= 1u && count_lit_leds(snap_a) <= 4u);
    CHECK(snap_a[0].r > 0u);
    CHECK(snap_a[4].r == 0u && snap_a[4].g == 0u && snap_a[4].b == 0u);
    CHECK(snap_a[7].r == 0u && snap_a[7].g == 0u && snap_a[7].b == 0u);
    /* t=400ms: head = 4*256 -> path[4]=LED 10 (3x4 serpentin ikinci sutun alt!) */
    rgb_engine_render(&eng, 400u, 0u);
    memcpy(snap_b, eng.frame, sizeof(snap_b));
    CHECK(count_lit_leds(snap_b) >= 1u && count_lit_leds(snap_b) <= 4u);
    CHECK(snap_b[10].r > 0u || snap_b[10].g > 0u || snap_b[10].b > 0u);
    rgb_engine_render(&eng, 0u, 0u);
    CHECK(frame_equal(snap_a, eng.frame));

    /* Sabit renkli yilan (colorful kapali) static_color kullanir */
    rgb_engine_set_effect_flags(&eng, 0u);
    rgb_engine_set_static_color(&eng, (rgb_color_t){ 0u, 200u, 0u });
    rgb_engine_render(&eng, 0u, 0u);
    CHECK(eng.frame[0].r == 0u && eng.frame[0].g == 200u && eng.frame[0].b == 0u);
    rgb_engine_set_static_color(&eng, (rgb_color_t){ 240u, 120u, 60u });

    /* 5. STARLIGHT: 3x4 dama gruplarindan her dongude 4 secili tus parildar */
    rgb_engine_set_mode(&eng, RGB_MODE_STARLIGHT);
    /* cycle_ms = 1200 / 3 = 400 ms; t=200 ms cycle 0 zirvesi, t=600 ms cycle 1 zirvesi */
    rgb_engine_render(&eng, 0u, 0u);
    CHECK(count_lit_leds(eng.frame) == 0u);
    rgb_engine_render(&eng, 200u, 0u);
    memcpy(snap_a, eng.frame, sizeof(snap_a));
    CHECK(count_lit_leds(snap_a) == 4u);
    /* Cycle 0 yalnizca cift-dama {0,2,4,6,8,10} yakmali */
    CHECK(snap_a[1].r == 0u && snap_a[1].g == 0u && snap_a[1].b == 0u);
    CHECK(snap_a[3].r == 0u && snap_a[3].g == 0u && snap_a[3].b == 0u);
    rgb_engine_render(&eng, 600u, 0u);
    memcpy(snap_b, eng.frame, sizeof(snap_b));
    CHECK(count_lit_leds(snap_b) == 4u);
    /* Cycle 1 tek-dama {1,3,5,7,9,11} yakmali */
    CHECK(snap_b[0].r == 0u && snap_b[0].g == 0u && snap_b[0].b == 0u);
    CHECK(snap_b[2].r == 0u && snap_b[2].g == 0u && snap_b[2].b == 0u);
    rgb_engine_render(&eng, 200u, 0u);
    CHECK(frame_equal(snap_a, eng.frame));

    /* Hiz donusumu ve colorful bayragi */
    CHECK(rgb_speed_to_period_ms(0u) == 3000u);
    CHECK(rgb_speed_to_period_ms(50u) == 1750u);
    CHECK(rgb_speed_to_period_ms(100u) == 500u);
    rgb_engine_set_speed(&eng, 50u);
    CHECK(eng.breath_period_ms == 1750u);

    rgb_engine_set_effect_flags(&eng, RGB_EFFECT_FLAG_COLORFUL);
    rgb_engine_set_mode(&eng, RGB_MODE_BREATHING);
    rgb_engine_render(&eng, 875u, 0u);
    CHECK(eng.frame[0].r != 240u || eng.frame[0].g != 120u || eng.frame[0].b != 60u);

    rgb_engine_set_mode(&eng, RGB_MODE_REACTIVE);
    rgb_engine_render(&eng, 1000u, 0u);
    rgb_engine_render(&eng, 1020u, (uint16_t)(1u << 2));
    CHECK(eng.frame[2].r > 0u || eng.frame[2].g > 0u || eng.frame[2].b > 0u);
    rgb_engine_set_effect_flags(&eng, 0u);
    rgb_engine_set_breath_period(&eng, 1200u);

    /* Surucu katmani: yeni kipler canli animasyon olarak frame_period_ms aralikla kare uretmeli */
    reset_mock(false, false);
    pwr_rails_init(&pwr, &g_pwr_hal);
    rgb_sk6812_init(&drv, &pwr, &g_rgb_hal, 62400000u);
    rgb_sk6812_set_power(&drv, true);
    for (i = (unsigned)RGB_MODE_WAVE; i <= (unsigned)RGB_MODE_STARLIGHT; i++) {
        unsigned before_calls;
        rgb_sk6812_set_mode(&drv, (rgb_mode_t)i);
        CHECK(rgb_sk6812_update(&drv, 100u + i * 100u, 0u, 3800u, false));
        before_calls = g_mock.dma_calls;
        CHECK(rgb_sk6812_update(&drv, 100u + i * 100u + 40u, 0u, 3800u, false));
        CHECK(g_mock.dma_calls == before_calls + 1u);
    }
}

static void test_boost_power_policy_and_shutdown_order(void)
{
    pwr_rails_t pwr;
    rgb_sk6812_t drv;
    rgb_color_t decoded[RGB_LED_COUNT];
    int seq_stop, seq_neo, seq_tps, seq_delay, seq_dma;

    reset_mock(false, false);
    pwr_rails_init(&pwr, &g_pwr_hal);
    rgb_sk6812_init(&drv, &pwr, &g_rgb_hal, 62400000u);

    CHECK(!rgb_sk6812_is_boost_active(&drv));
    CHECK(g_mock.tps_en == false);

    /* Guc acik + STATIC ama pil esik altinda (< 3200 mV) -> TPS61023 ACILMAZ */
    rgb_sk6812_set_power(&drv, true);
    rgb_sk6812_set_mode(&drv, RGB_MODE_STATIC);
    rgb_sk6812_set_brightness(&drv, 200u);
    rgb_sk6812_set_static_color(&drv, (rgb_color_t){ 255u, 0u, 0u });

    clear_log();
    CHECK(!rgb_sk6812_update(&drv, 10u, 0u, 3199u, false));
    CHECK(!rgb_sk6812_is_boost_active(&drv));
    CHECK(g_mock.tps_en == false);
    CHECK(g_mock.dma_calls == 0u);

    /* Pil >= 3200 mV -> TPS61023 acilir, 500 us oturma beklenir, sonra DMA karesi gonderilir */
    clear_log();
    CHECK(rgb_sk6812_update(&drv, 20u, 0u, 3700u, false));
    CHECK(rgb_sk6812_is_boost_active(&drv));
    CHECK(g_mock.tps_en == true);
    CHECK(g_mock.dma_calls == 1u);
    CHECK(g_mock.last_delay_us == RGB_BOOST_SETTLE_US_DEFAULT);
    seq_tps   = find_first_evt(EVT_PWR_TPS_EN, 1u);
    seq_delay = find_first_evt(EVT_RGB_DELAY_US, RGB_BOOST_SETTLE_US_DEFAULT);
    seq_dma   = find_first_evt(EVT_RGB_START_DMA, RGB_DMA_WORDS);
    CHECK(seq_tps >= 0 && seq_delay >= 0 && seq_dma >= 0);
    CHECK(seq_tps < seq_delay && seq_delay < seq_dma);

    decode_dma_words(g_mock.last_dma_words, 22u, 37u, decoded);
    CHECK(decoded[0].r == 200u && decoded[0].g == 0u && decoded[0].b == 0u);

    /* Sarj baslayinca parlaklik 64/255 tavanina sinirlanir */
    CHECK(rgb_sk6812_update(&drv, 30u, 0u, 3900u, true));
    CHECK(g_mock.dma_calls == 2u);
    decode_dma_words(g_mock.last_dma_words, 22u, 37u, decoded);
    CHECK(decoded[0].r == 64u);

    /* DMA mesgulken yeni kare atlanir (tampon bozulmaz) */
    g_mock.dma_busy = true;
    rgb_sk6812_set_static_color(&drv, (rgb_color_t){ 0u, 255u, 0u });
    CHECK(!rgb_sk6812_update(&drv, 40u, 0u, 3900u, false));
    CHECK(drv.frames_skipped_busy == 1u);
    CHECK(g_mock.dma_calls == 2u);

    /* Histerezis: boost aciksa 3100 mV hala yeterli (kesme esigi 3100) -> kapanmaz */
    (void)rgb_sk6812_update(&drv, 45u, 0u, 3100u, false); /* DMA mesgul: kare atlanir */
    CHECK(rgb_sk6812_is_boost_active(&drv));

    /* Zorunlu kapatma sirasi: DMA mesgulken pil 3099 mV'a duser (< 3100 kesme) ->
     * ONCE stop_and_force_low (TMR1 kapat + PB10=LOW), SONRA pwr_neo_low, SONRA TPS_EN=LOW */
    clear_log();
    CHECK(!rgb_sk6812_update(&drv, 50u, 0u, 3099u, false));
    CHECK(!rgb_sk6812_is_boost_active(&drv));
    CHECK(g_mock.tps_en == false);
    CHECK(g_mock.dma_busy == false);
    seq_stop = find_first_evt(EVT_RGB_STOP_LOW, 0u);
    seq_neo  = find_first_evt(EVT_PWR_NEO_LOW, 0u);
    seq_tps  = find_first_evt(EVT_PWR_TPS_EN, 0u);
    CHECK(seq_stop >= 0 && seq_neo >= 0 && seq_tps >= 0);
    CHECK(seq_stop < seq_neo && seq_neo < seq_tps);

    /* Sarjda tavan 0 politikasi -> sarj aktifken 5V boost guvenle kapanir */
    rgb_sk6812_set_max_charging_brightness(&drv, 0u);
    CHECK(rgb_sk6812_update(&drv, 100u, 0u, 3800u, false));
    CHECK(rgb_sk6812_is_boost_active(&drv));
    clear_log();
    CHECK(!rgb_sk6812_update(&drv, 110u, 0u, 3800u, true));
    CHECK(!rgb_sk6812_is_boost_active(&drv));
    CHECK(g_mock.tps_en == false);
    seq_stop = find_first_evt(EVT_RGB_STOP_LOW, 0u);
    seq_tps  = find_last_evt(EVT_PWR_TPS_EN, 0u);
    CHECK(seq_stop >= 0 && seq_tps >= 0 && seq_stop < seq_tps);
    CHECK(find_last_evt(EVT_PWR_TPS_EN, 1u) == -1);

    /* power_enable=false ve dogrudan rgb_sk6812_power_off kapatma sirasi */
    rgb_sk6812_set_max_charging_brightness(&drv, 64u);
    CHECK(rgb_sk6812_update(&drv, 150u, 0u, 3800u, false));
    CHECK(rgb_sk6812_is_boost_active(&drv));
    CHECK(rgb_sk6812_current_estimate_ma(&drv, false) > 0u);
    clear_log();
    rgb_sk6812_set_power(&drv, false);
    CHECK(!rgb_sk6812_update(&drv, 160u, 0u, 3800u, false));
    CHECK(!rgb_sk6812_is_boost_active(&drv));
    CHECK(rgb_sk6812_current_estimate_ma(&drv, false) == 0u);
    seq_stop = find_first_evt(EVT_RGB_STOP_LOW, 0u);
    seq_tps  = find_last_evt(EVT_PWR_TPS_EN, 0u);
    CHECK(seq_stop >= 0 && seq_tps >= 0 && seq_stop < seq_tps);

    /* NULL guvenlik kontrolleri */
    rgb_engine_init(NULL);
    rgb_engine_render(NULL, 0u, 0u);
    rgb_sk6812_init(NULL, &pwr, &g_rgb_hal, 62400000u);
    rgb_sk6812_power_off(NULL, 3800u);
    CHECK(!rgb_sk6812_update(NULL, 0u, 0u, 3800u, false));
    CHECK(!rgb_sk6812_is_busy(NULL));
    CHECK(!rgb_sk6812_is_boost_active(NULL));
    CHECK(rgb_sk6812_current_estimate_ma(NULL, false) == 0u);
}

static void test_battery_hysteresis(void)
{
    pwr_rails_t pwr;
    rgb_sk6812_t drv;
    static const uint16_t seq[]    = { 3250u, 3150u, 3050u, 3150u, 3250u };
    static const bool     expect[] = { true,  true,  false, false, true  };
    unsigned i;

    reset_mock(false, false);
    pwr_rails_init(&pwr, &g_pwr_hal);
    rgb_sk6812_init(&drv, &pwr, &g_rgb_hal, 62400000u);
    CHECK(drv.min_vbat_mv == 3200u && drv.min_vbat_off_mv == 3100u);
    rgb_sk6812_set_power(&drv, true);
    rgb_sk6812_set_mode(&drv, RGB_MODE_STATIC);

    for (i = 0u; i < sizeof(seq) / sizeof(seq[0]); i++) {
        (void)rgb_sk6812_update(&drv, 100u + i * 40u, 0u, seq[i], false);
        CHECK(rgb_sk6812_is_boost_active(&drv) == expect[i]);
        CHECK(g_mock.tps_en == expect[i]);
    }

    /* Kapaliyken 3199 acmaz; aciksa 3101 kapatmaz, 3099 kapatir */
    rgb_sk6812_power_off(&drv, 3250u);
    (void)rgb_sk6812_update(&drv, 1000u, 0u, 3199u, false);
    CHECK(!rgb_sk6812_is_boost_active(&drv));
    (void)rgb_sk6812_update(&drv, 1040u, 0u, 3200u, false);
    CHECK(rgb_sk6812_is_boost_active(&drv));
    (void)rgb_sk6812_update(&drv, 1080u, 0u, 3101u, false);
    CHECK(rgb_sk6812_is_boost_active(&drv));
    (void)rgb_sk6812_update(&drv, 1120u, 0u, 3099u, false);
    CHECK(!rgb_sk6812_is_boost_active(&drv));

    /* Ozel esikler; off > on verilirse off=on'a kirpilir */
    rgb_sk6812_set_vbat_thresholds(&drv, 3300u, 3000u);
    CHECK(drv.min_vbat_mv == 3300u && drv.min_vbat_off_mv == 3000u);
    rgb_sk6812_set_vbat_thresholds(&drv, 3300u, 3400u);
    CHECK(drv.min_vbat_off_mv == 3300u);
    rgb_sk6812_set_vbat_thresholds(NULL, 1u, 1u);

    /* Harici batt_policy.rgb_allowed override'i: izin yok -> acilmaz */
    rgb_sk6812_set_vbat_thresholds(&drv, 3200u, 3100u);
    rgb_sk6812_set_battery_allowed(&drv, false);
    CHECK(drv.use_battery_override);
    (void)rgb_sk6812_update(&drv, 1200u, 0u, 3900u, false);
    CHECK(!rgb_sk6812_is_boost_active(&drv));
    /* izin var -> acilir (3150 mV, batt_policy kararina uyar) */
    rgb_sk6812_set_battery_allowed(&drv, true);
    (void)rgb_sk6812_update(&drv, 1240u, 0u, 3150u, false);
    CHECK(rgb_sk6812_is_boost_active(&drv));
    /* izin kalkinca kapanir */
    rgb_sk6812_set_battery_allowed(&drv, false);
    (void)rgb_sk6812_update(&drv, 1280u, 0u, 3900u, false);
    CHECK(!rgb_sk6812_is_boost_active(&drv));
    /* izin var ama acil sinir (3100) altinda -> yine kapali */
    rgb_sk6812_set_battery_allowed(&drv, true);
    (void)rgb_sk6812_update(&drv, 1320u, 0u, 3050u, false);
    CHECK(!rgb_sk6812_is_boost_active(&drv));
    rgb_sk6812_set_battery_allowed(NULL, true);
}

static void test_latch_gap_between_frames(void)
{
    pwr_rails_t pwr;
    rgb_sk6812_t drv;

    reset_mock(false, false);
    g_mock.use_clock = true;
    pwr_rails_init(&pwr, &g_pwr_hal);
    rgb_sk6812_init(&drv, &pwr, &g_rgb_hal_clk, 62400000u);
    rgb_sk6812_set_power(&drv, true);
    rgb_sk6812_set_mode(&drv, RGB_MODE_STATIC);
    rgb_sk6812_set_static_color(&drv, (rgb_color_t){ 255u, 0u, 0u });

    /* Kare 1 */
    g_mock.now_us = 10000u;
    CHECK(rgb_sk6812_update(&drv, 10u, 0u, 3700u, false));
    CHECK(g_mock.dma_calls == 1u);

    /* Kare 1 100 us once bitti (>= 85 us) -> bekleme yok */
    g_mock.last_end_us = g_mock.now_us - 100u;
    rgb_sk6812_set_static_color(&drv, (rgb_color_t){ 0u, 255u, 0u });
    CHECK(rgb_sk6812_update(&drv, 20u, 0u, 3700u, false));
    CHECK(drv.latch_waits == 0u);
    CHECK(g_mock.gap_at_start[1] >= RGB_LATCH_GAP_US);

    /* Kare 2 tam simdi bitti; hemen farkli kare 3 -> en az 85 us beklenmeli */
    g_mock.last_end_us = g_mock.now_us;
    rgb_sk6812_set_static_color(&drv, (rgb_color_t){ 0u, 0u, 255u });
    CHECK(rgb_sk6812_update(&drv, 30u, 0u, 3700u, false));
    CHECK(drv.latch_waits == 1u);
    CHECK(g_mock.gap_at_start[2] >= RGB_LATCH_GAP_US);

    /* Kare 3 30 us once bitti -> kalan 55 us beklenir, toplam bosluk tam 85 us */
    g_mock.last_end_us = g_mock.now_us - 30u;
    rgb_sk6812_set_static_color(&drv, (rgb_color_t){ 9u, 9u, 9u });
    CHECK(rgb_sk6812_update(&drv, 40u, 0u, 3700u, false));
    CHECK(g_mock.last_delay_us == RGB_LATCH_GAP_US - 30u);
    CHECK(g_mock.gap_at_start[3] == RGB_LATCH_GAP_US);

    /* Sarma (32-bit tasma) guvenli: now < last_end isaretsiz farkla hesaplanir */
    g_mock.last_end_us = 0xFFFFFFF0u;
    g_mock.now_us      = 0x00000010u; /* 32 us gecti */
    rgb_sk6812_set_static_color(&drv, (rgb_color_t){ 1u, 2u, 3u });
    CHECK(rgb_sk6812_update(&drv, 50u, 0u, 3700u, false));
    CHECK(g_mock.gap_at_start[4] >= RGB_LATCH_GAP_US);

    /* Aktarimlar arasi toplam LOW: kuyruk 100 us + 85 us >= 80 us (sim kilidi) */
    CHECK(RGB_RESET_WORDS * 1250u >= 80000u);
}

static void test_host_frame(void)
{
    pwr_rails_t pwr;
    rgb_sk6812_t drv;
    rgb_color_t decoded[RGB_LED_COUNT];
    uint8_t rgb[3 * RGB_LED_COUNT];
    reset_mock(false, false);
    pwr_rails_init(&pwr, &g_pwr_hal);
    rgb_sk6812_init(&drv, &pwr, &g_rgb_hal, 62400000u);
    rgb_sk6812_set_power(&drv, true);
    rgb_sk6812_set_mode(&drv, RGB_MODE_STATIC);
    rgb_sk6812_set_brightness(&drv, 64u);
    rgb_sk6812_set_static_color(&drv, (rgb_color_t){0u, 0u, 255u});

    for (size_t i = 0; i < sizeof(rgb); ++i) rgb[i] = (uint8_t)(255u - i);
    rgb_sk6812_set_host_frame(&drv, rgb);
    CHECK(!rgb_sk6812_update(&drv, 10u, 0u, 3000u, false));
    CHECK(rgb_sk6812_update(&drv, 20u, 0u, 3800u, false));
    decode_dma_words(g_mock.last_dma_words, 22u, 37u, decoded);
    CHECK(memcmp(decoded, rgb, sizeof(rgb)) == 0);
    rgb_sk6812_set_host_frame(&drv, rgb);
    CHECK(!rgb_sk6812_update(&drv, 30u, 0u, 3800u, false));
    CHECK(rgb_sk6812_update(&drv, 40u, 0u, 3800u, true));
    decode_dma_words(g_mock.last_dma_words, 22u, 37u, decoded);
    CHECK(decoded[0].r == 64u);

    memset(rgb, 0, sizeof(rgb));
    rgb_sk6812_set_host_frame(&drv, rgb);
    CHECK(!rgb_sk6812_update(&drv, 50u, 0u, 3800u, false));
    CHECK(!rgb_sk6812_is_boost_active(&drv));
    rgb_sk6812_set_host_frame(&drv, NULL);
    CHECK(rgb_sk6812_update(&drv, 60u, 0u, 3800u, false));
    decode_dma_words(g_mock.last_dma_words, 22u, 37u, decoded);
    CHECK(decoded[0].r == 0u && decoded[0].g == 0u && decoded[0].b == 64u);
}

static void test_status_overlay_rate_limit(void)
{
    pwr_rails_t pwr;
    rgb_sk6812_t drv;
    rgb_color_t leds[RGB_LED_COUNT];
    uint32_t t;

    reset_mock(false, false);
    pwr_rails_init(&pwr, &g_pwr_hal);
    rgb_sk6812_init(&drv, &pwr, &g_rgb_hal, 62400000u);
    rgb_sk6812_set_power(&drv, true);
    rgb_sk6812_set_mode(&drv, RGB_MODE_LAYER_COLOR);
    rgb_sk6812_set_brightness(&drv, 64u);

    /* Ilk acilista frame_period_ms beklemeden hemen gonderir */
    memset(leds, 0, sizeof(leds));
    leds[0].g = 10u;
    rgb_sk6812_set_status_overlay(&drv, true, leds);
    CHECK(rgb_sk6812_update(&drv, 1000u, 0u, 3800u, false));
    CHECK(g_mock.dma_calls == 1u);

    /* 1 ms aralikla piksel degisse de frame_period_ms (33 ms) hizini asmaz: t=1033, 1066, 1099 -> +3 kare */
    for (t = 1001u; t <= 1100u; t++) {
        leds[0].g = (uint8_t)(10u + (t - 1000u));
        rgb_sk6812_set_status_overlay(&drv, true, leds);
        (void)rgb_sk6812_update(&drv, t, 0u, 3800u, false);
    }
    CHECK(g_mock.dma_calls == 4u);

    /* Overlay kapatildiginda beklemeden alttaki efekte doner */
    rgb_sk6812_set_status_overlay(&drv, false, NULL);
    CHECK(rgb_sk6812_update(&drv, 1101u, 0u, 3800u, false));
    CHECK(g_mock.dma_calls == 5u);
}

int main(void)
{
    test_timing_calculation();
    test_host_frame();
    test_status_overlay_rate_limit();
    test_grb_encoding_and_brightness();
    test_effects_and_current_estimate();
    test_new_grid_effects();
    test_boost_power_policy_and_shutdown_order();
    test_battery_hysteresis();
    test_latch_gap_between_frames();

    if (g_failures != 0) {
        fprintf(stderr, "test_rgb_sk6812: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_rgb_sk6812: ALL PASSED\n");
    return 0;
}
