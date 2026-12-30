#include "key_pipeline.h"
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

static void fill_adc(uint16_t adc[HALL_KEYS], uint16_t val)
{
    unsigned i;
    for (i = 0u; i < HALL_KEYS; i++) {
        adc[i] = val;
    }
}

static void test_init_and_hysteresis(void)
{
    key_pipeline_t kp;
    uint16_t adc[HALL_KEYS];

    CHECK(!key_pipeline_init_default(NULL, 2000u, 800, 50u, 10u, 0u));
    CHECK(!key_pipeline_init_default(&kp, 2000u, 800, 50u, 10u, 7u)); /* ema_shift > 6 */
    CHECK(key_pipeline_init_default(&kp, 2000u, 800, 50u, 10u, 0u));
    CHECK(kp.active_layer == 0u);
    CHECK(kp.active_mask == 0u);

    /* Dinlenme durumu (0%) */
    fill_adc(adc, 2000u);
    CHECK(!key_pipeline_step(&kp, adc, 1000u));
    CHECK(kp.active_mask == 0u);
    CHECK(hid_nkro_keyboard_count(kp.hid_keyboard) == 0u);

    /* Tetikleme esiginin hemen alti: 2000 + 800 * 0.4875 = 2390 (< 50%) */
    adc[0] = 2390u;
    CHECK(!key_pipeline_step(&kp, adc, 2000u));
    CHECK(kp.active_mask == 0u);

    /* Tetikleme: 2400 = tam %50 -> basili */
    adc[0] = 2400u;
    CHECK(key_pipeline_step(&kp, adc, 3000u));
    CHECK(kp.active_mask == 0x0001u);
    CHECK(hid_nkro_keyboard_has_usage(kp.hid_keyboard, 0x04u)); /* 'a' */
    CHECK(hid_nkro_keyboard_count(kp.hid_keyboard) == 1u);

    /* Histerezis bolgesi: %40..%50 arasi (2350 = %43.75) -> basili kalmali */
    adc[0] = 2350u;
    CHECK(!key_pipeline_step(&kp, adc, 4000u));
    CHECK(kp.active_mask == 0x0001u);
    CHECK(hid_nkro_keyboard_has_usage(kp.hid_keyboard, 0x04u));

    /* Birakma esiginin alti (< %40 -> 2310 = %38.75) -> birakilmali */
    adc[0] = 2310u;
    CHECK(key_pipeline_step(&kp, adc, 5000u));
    CHECK(kp.active_mask == 0u);
    CHECK(!hid_nkro_keyboard_has_usage(kp.hid_keyboard, 0x04u));
    CHECK(hid_nkro_keyboard_count(kp.hid_keyboard) == 0u);
}

static void test_nkro_all_12_keys(void)
{
    key_pipeline_t kp;
    uint16_t adc[HALL_KEYS];
    unsigned i;

    CHECK(key_pipeline_init_default(&kp, 2000u, 800, 50u, 10u, 0u));

    /* Tum 12 tusu bas: usage 0x04..0x0F ('a'..'l') */
    fill_adc(adc, 2800u);
    CHECK(key_pipeline_step(&kp, adc, 1000u));
    CHECK(kp.active_mask == 0x0FFFu);
    CHECK(hid_nkro_keyboard_count(kp.hid_keyboard) == 12u);

    for (i = 0u; i < HALL_KEYS; i++) {
        CHECK(hid_nkro_keyboard_has_usage(kp.hid_keyboard, (uint8_t)(0x04u + i)));
    }
    /* usage 0x04..0x07 -> out[1] ust 4 bit (0xF0); usage 0x08..0x0F -> out[2] = 0xFF */
    CHECK(kp.hid_keyboard[0] == 0u);
    CHECK(kp.hid_keyboard[1] == 0xF0u);
    CHECK(kp.hid_keyboard[2] == 0xFFu);
    for (i = 3u; i < PROTO_HID_KEYBOARD_SIZE; i++) {
        CHECK(kp.hid_keyboard[i] == 0u);
    }

    /* Tek tus birakma kontrolu (tus 5 = 'f' = 0x09) */
    adc[5] = 2000u;
    CHECK(key_pipeline_step(&kp, adc, 2000u));
    CHECK(kp.active_mask == (0x0FFFu & (uint16_t)(~(1u << 5))));
    CHECK(!hid_nkro_keyboard_has_usage(kp.hid_keyboard, 0x09u));
    CHECK(hid_nkro_keyboard_count(kp.hid_keyboard) == 11u);
}

static void test_ema_smoothing(void)
{
    key_pipeline_t kp;
    uint16_t adc[HALL_KEYS];

    /* ema_shift = 2 (alfa = 1/4) */
    CHECK(key_pipeline_init_default(&kp, 2000u, 800, 50u, 10u, 2u));

    /* Ilk ornek EMA'yi dogrudan baslatir (prime) */
    fill_adc(adc, 2000u);
    CHECK(!key_pipeline_step(&kp, adc, 1000u));
    CHECK(kp.ema_primed);
    CHECK(kp.filtered_adc[0] == 2000u);

    /* Ani 2800 sicramasi:
     * Adim 1: filtered = (8000 - 2000 + 2800 + 2) >> 2 = 2200 (25% < 50% -> tetiklenmez)
     * Adim 2: filtered = (8800 - 2200 + 2800 + 2) >> 2 = 2350 (43.75% < 50% -> tetiklenmez)
     * Adim 3: filtered = (9400 - 2350 + 2800 + 2) >> 2 = 2463 (57.8% >= 50% -> tetiklenir!) */
    fill_adc(adc, 2800u);
    CHECK(!key_pipeline_step(&kp, adc, 2000u));
    CHECK(kp.filtered_adc[0] == 2200u);
    CHECK(kp.active_mask == 0u);

    CHECK(!key_pipeline_step(&kp, adc, 3000u));
    CHECK(kp.filtered_adc[0] == 2350u);
    CHECK(kp.active_mask == 0u);

    CHECK(key_pipeline_step(&kp, adc, 4000u));
    CHECK(kp.filtered_adc[0] == 2463u);
    CHECK(kp.active_mask == 0x0FFFu);

    /* Asagi yonlu yakinsama: 2800 -> 2000 sifir +1 LSB sapma ile tam 2000'e inmeli */
    {
        unsigned step;
        fill_adc(adc, 2000u);
        for (step = 0u; step < 32u; step++) {
            (void)key_pipeline_step(&kp, adc, 5000u + step * 1000u);
        }
        CHECK(kp.filtered_adc[0] == 2000u);
        CHECK(kp.active_mask == 0u);
    }
}

static void test_calibrate_rest_and_edge(void)
{
    key_pipeline_t kp;
    uint16_t rest[HALL_KEYS];
    uint16_t adc[HALL_KEYS];
    unsigned i;

    CHECK(key_pipeline_init_default(&kp, 2000u, 800, 50u, 10u, 0u));

    /* Normal kalibrasyon + 4080 yakininda ters delta korumasi */
    for (i = 0u; i < HALL_KEYS; i++) {
        rest[i] = 1900u;
    }
    rest[0] = 4080u; /* 4080 + 50 -> 4095, delta=15 < 30 -> ters delta: 4080 - 50 = 4030 */
    rest[1] = 10u;   /* 10 - 50 testini ayri yapacagiz; burada 10 + 50 = 60 */

    CHECK(key_pipeline_calibrate_rest(&kp, rest, 50));
    CHECK(kp.core.key[0].released == 4080u);
    CHECK(kp.core.key[0].pressed  == 4030u);
    CHECK(kp.core.key[2].released == 1900u);
    CHECK(kp.core.key[2].pressed  == 1950u);

    /* Tus 0 ters delta ile 4030'a basinca aktif olmali */
    for (i = 0u; i < HALL_KEYS; i++) {
        adc[i] = rest[i];
    }
    adc[0] = 4030u;
    CHECK(key_pipeline_step(&kp, adc, 1000u));
    CHECK(kp.active_mask == 0x0001u);

    /* Negatif press_delta ile alt uc sinir (10) korumasi */
    rest[0] = 10u;
    CHECK(key_pipeline_calibrate_rest(&kp, rest, -50));
    CHECK(kp.core.key[0].released == 10u);
    CHECK(kp.core.key[0].pressed  == 60u);
}

static void test_format_telemetry(void)
{
    key_pipeline_t kp;
    adc_scan_frame_t frame;
    uint16_t adc[HALL_KEYS];
    char buf[256];
    char small_buf[24];
    size_t n;
    unsigned i;

    CHECK(key_pipeline_init_default(&kp, 2000u, 800, 50u, 10u, 0u));
    for (i = 0u; i < HALL_KEYS; i++) {
        adc[i] = 2000u;
        frame.key_raw[i] = (uint16_t)(2000u + i);
    }
    adc[0] = 2800u; /* %100 */
    adc[3] = 2400u; /* %50 */
    frame.key_raw[0] = 2800u;
    frame.key_raw[3] = 2400u;
    frame.vana_mv = 3300u;
    frame.vbat_mv = 4150u;

    CHECK(key_pipeline_step(&kp, adc, 5000u));
    CHECK(kp.active_mask == 0x0009u);

    n = key_pipeline_format_telemetry(&kp, &frame, 12345u, true, true, buf, sizeof(buf));
    CHECK(n == strlen(buf));
    CHECK(strcmp(buf,
        "T=12345 VANA=3300 VBAT=4150 USB=1 CHG=1 MASK=0009 "
        "ADC=2800,2001,2002,2400,2004,2005,2006,2007,2008,2009,2010,2011 "
        "POS=100,0,0,50,0,0,0,0,0,0,0,0\r\n") == 0);

    /* Kucuk tampon sinir guvenligi + kanarya bayt kontrolu */
    memset(small_buf, 0x5A, sizeof(small_buf));
    n = key_pipeline_format_telemetry(&kp, &frame, 12345u, false, false, small_buf, 16u);
    CHECK(n == 15u);
    CHECK(strlen(small_buf) == 15u);
    CHECK(small_buf[15] == '\0');
    for (i = 16u; i < sizeof(small_buf); i++) {
        CHECK((uint8_t)small_buf[i] == 0x5Au);
    }

    /* cap = 0 ve cap = 1 ile NULL kontrolleri */
    CHECK(key_pipeline_format_telemetry(&kp, &frame, 0u, false, false, small_buf, 0u) == 0u);
    small_buf[0] = 'X';
    CHECK(key_pipeline_format_telemetry(&kp, &frame, 0u, false, false, small_buf, 1u) == 0u);
    CHECK(small_buf[0] == '\0');
    CHECK(key_pipeline_format_telemetry(NULL, &frame, 0u, false, false, buf, sizeof(buf)) == 0u);
    CHECK(key_pipeline_format_telemetry(&kp, NULL, 0u, false, false, buf, sizeof(buf)) == 0u);
    CHECK(key_pipeline_format_telemetry(&kp, &frame, 0u, false, false, NULL, sizeof(buf)) == 0u);
}

static void test_unconfigured_layer_phys_mask(void)
{
    key_pipeline_t kp;
    uint16_t adc[HALL_KEYS];

    CHECK(key_pipeline_init_default(&kp, 2000u, 800, 50u, 10u, 0u));
    CHECK(key_pipeline_set_layer(&kp, 1u));

    fill_adc(adc, 2000u);
    CHECK(!key_pipeline_step(&kp, adc, 1000u));
    CHECK(kp.active_mask == 0u);
    CHECK(kp.phys_mask == 0u);

    /* Bos katmanda %50 uzeri basim phys_mask'i yakmali, active_mask ve HID bos kalmali */
    adc[0] = 2400u;
    CHECK(!key_pipeline_step(&kp, adc, 2000u));
    CHECK(kp.phys_mask == 0x0001u);
    CHECK(kp.active_mask == 0u);
    CHECK(hid_nkro_keyboard_count(kp.hid_keyboard) == 0u);

    /* Histerezis (%45 -> 2360) basili tutmali */
    adc[0] = 2360u;
    CHECK(!key_pipeline_step(&kp, adc, 3000u));
    CHECK(kp.phys_mask == 0x0001u);

    /* %40 alti (2310) birakmali */
    adc[0] = 2310u;
    CHECK(!key_pipeline_step(&kp, adc, 4000u));
    CHECK(kp.phys_mask == 0u);
    CHECK(kp.active_mask == 0u);
}

int main(void)
{
    test_init_and_hysteresis();
    test_nkro_all_12_keys();
    test_ema_smoothing();
    test_calibrate_rest_and_edge();
    test_format_telemetry();
    test_unconfigured_layer_phys_mask();

    if (g_failures != 0) {
        fprintf(stderr, "test_key_pipeline: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_key_pipeline: ALL PASSED\n");
    return 0;
}
