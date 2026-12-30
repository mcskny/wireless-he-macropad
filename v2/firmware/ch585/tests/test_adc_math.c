#include "adc_scan.h"
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

static void test_key_channel_mapping(void)
{
    static const uint8_t expected[ADC_SCAN_KEY_COUNT] = {
        1u, 0u, 10u, 9u, 8u, 7u, 6u, 5u, 3u, 2u, 11u, 12u
    };
    unsigned i;

    CHECK(adc_math_key_to_channel(0u) == 1u); /* Key 0 (MX3/U15) = A1 */
    CHECK(adc_math_key_to_channel(1u) == 0u); /* Key 1 (MX2/U16) = A0 */

    for (i = 0u; i < ADC_SCAN_KEY_COUNT; i++) {
        CHECK(adc_math_key_to_channel(i) == expected[i]);
    }

    CHECK(adc_math_key_to_channel(12u) == 0xFFu);
    CHECK(adc_math_key_to_channel(255u) == 0xFFu);
}

static void test_rough_calib_clamping(void)
{
    /* Alt tasma (wraparound YOK!) */
    CHECK(adc_math_apply_rough_calib(5u, -50) == 0u);
    CHECK(adc_math_apply_rough_calib(0u, -1) == 0u);
    CHECK(adc_math_apply_rough_calib(50u, -50) == 0u);
    CHECK(adc_math_apply_rough_calib(51u, -50) == 1u);

    /* Ust tasma */
    CHECK(adc_math_apply_rough_calib(4090u, 50) == 4095u);
    CHECK(adc_math_apply_rough_calib(4045u, 50) == 4095u);
    CHECK(adc_math_apply_rough_calib(4044u, 50) == 4094u);

    /* Ust 4 bit maskeleme */
    CHECK(adc_math_apply_rough_calib(0xF123u, 0) == 0x0123u);
    CHECK(adc_math_apply_rough_calib(0xF123u, 10) == (0x0123u + 10u));
    CHECK(adc_math_apply_rough_calib(0xF005u, -50) == 0u);
    CHECK(adc_math_apply_rough_calib(0xFFFFu, 0) == 4095u);
}

static void test_voltage_conversions(void)
{
    uint16_t mv_4095;

    /* PGA -6 dB mV donusumu */
    CHECK(adc_math_pga_m6db_to_mv(1024u) == 0u);
    CHECK(adc_math_pga_m6db_to_mv(0u) == 0u);
    CHECK(adc_math_pga_m6db_to_mv(512u) == 0u);
    CHECK(adc_math_pga_m6db_to_mv(2633u) == 1650u);

    mv_4095 = adc_math_pga_m6db_to_mv(4095u);
    CHECK(mv_4095 >= 3148u && mv_4095 <= 3150u);
    CHECK(mv_4095 == 3149u);

    /* VANA_SENSE (R52=100k, R53=100k) */
    CHECK(adc_math_vana_mv(2633u) == 3300u);
    CHECK(adc_math_vana_mv(1024u) == 0u);

    /* VBAT_SENSE (R47=1M, R48=470k) */
    CHECK(adc_math_vbat_mv(2334u) == 4200u);
    CHECK(adc_math_vbat_mv(2178u) == 3700u);
    CHECK(adc_math_vbat_mv(1024u) == 0u);
}

static void test_build_frame(void)
{
    uint16_t dma[ADC_SCAN_TOTAL_CH];
    adc_scan_frame_t frame;
    unsigned i;

    for (i = 0u; i < ADC_SCAN_KEY_COUNT; i++) {
        dma[i] = (uint16_t)(1000u + i * 100u);
    }
    dma[0] = 0xF005u; /* Ust 4 bit maskelenince 5 -> ofs=-10 ile 0'a sikismali */
    dma[11] = 4090u;  /* ofs=-10 ile 4080 */
    dma[ADC_SCAN_IDX_VANA] = 2643u; /* -10 ile 2633 -> 3300 mV */
    dma[ADC_SCAN_IDX_VBAT] = 2344u; /* -10 ile 2334 -> 4200 mV */

    memset(&frame, 0xAA, sizeof(frame));
    adc_math_build_frame(dma, -10, true, 42u, 123456u, &frame);

    CHECK(frame.key_raw[0] == 0u);
    CHECK(frame.key_raw[1] == 1090u);
    CHECK(frame.key_raw[11] == 4080u);
    CHECK(frame.vana_raw == 2633u);
    CHECK(frame.vana_mv == 3300u);
    CHECK(frame.vbat_raw == 2334u);
    CHECK(frame.vbat_mv == 4200u);
    CHECK(frame.seq == 42u);
    CHECK(frame.timestamp_us == 123456u);

    /* vbat_valid = false durumu (UART1 modunda PA9 atlanir) */
    memset(&frame, 0xAA, sizeof(frame));
    adc_math_build_frame(dma, -10, false, 43u, 200000u, &frame);
    CHECK(frame.vana_raw == 2633u);
    CHECK(frame.vana_mv == 3300u);
    CHECK(frame.vbat_raw == 0u);
    CHECK(frame.vbat_mv == 0u);
    CHECK(frame.seq == 43u);
    CHECK(frame.timestamp_us == 200000u);

    /* NULL guvenligi */
    adc_math_build_frame(NULL, 0, true, 1u, 1u, &frame);
    adc_math_build_frame(dma, 0, true, 1u, 1u, NULL);
}

static void test_oversample_2x_rounding_and_reset(void)
{
    adc_oversample_t os;
    uint16_t s1[ADC_SCAN_TOTAL_CH];
    uint16_t s2[ADC_SCAN_TOTAL_CH];
    uint16_t out[ADC_SCAN_TOTAL_CH];
    unsigned i;

    /* 1. 2x asiri ornekleme: cift ve tek toplamlarin yuvarlanmasi + 12-bit maskeleme */
    adc_oversample_init(&os, 2u);
    CHECK(os.oversample == 2u);
    CHECK(os.count == 0u);

    for (i = 0u; i < ADC_SCAN_TOTAL_CH; i++) {
        s1[i] = 2000u;
        s2[i] = 2000u;
    }
    s1[0] = 1000u; s2[0] = 2000u; /* (1000 + 2000 + 1) / 2 = 1500 */
    s1[1] = 1000u; s2[1] = 1001u; /* (1000 + 1001 + 1) / 2 = 1001 (yukari yuvarlama) */
    s1[2] = 0u;    s2[2] = 1u;    /* (0 + 1 + 1) / 2 = 1 */
    s1[3] = 4094u; s2[3] = 4095u; /* (4094 + 4095 + 1) / 2 = 4095 */
    s1[4] = 4095u; s2[4] = 4095u; /* 4095 */
    s1[5] = 0xF005u; s2[5] = 0x0007u; /* (5 + 7 + 1) / 2 = 6 */

    memset(out, 0xAA, sizeof(out));
    CHECK(adc_oversample_push(&os, s1, ADC_SCAN_TOTAL_CH, out) == false);
    CHECK(os.count == 1u);
    CHECK(adc_oversample_push(&os, s2, ADC_SCAN_TOTAL_CH, out) == true);
    CHECK(os.count == 0u);
    CHECK(out[0] == 1500u);
    CHECK(out[1] == 1001u);
    CHECK(out[2] == 1u);
    CHECK(out[3] == 4095u);
    CHECK(out[4] == 4095u);
    CHECK(out[5] == 6u);
    CHECK(out[13] == 2000u);

    /* 2. Onceki pencereden kalinti olmamali */
    for (i = 0u; i < ADC_SCAN_TOTAL_CH; i++) {
        s1[i] = 500u;
        s2[i] = 502u;
    }
    CHECK(adc_oversample_push(&os, s1, ADC_SCAN_TOTAL_CH, out) == false);
    CHECK(adc_oversample_push(&os, s2, ADC_SCAN_TOTAL_CH, out) == true);
    for (i = 0u; i < ADC_SCAN_TOTAL_CH; i++) {
        CHECK(out[i] == 501u);
    }

    /* 3. Yarida reset: ilk ornek atilmali, oversample degeri korunmali */
    for (i = 0u; i < ADC_SCAN_TOTAL_CH; i++) {
        s1[i] = 3500u;
    }
    CHECK(adc_oversample_push(&os, s1, ADC_SCAN_TOTAL_CH, out) == false);
    CHECK(os.count == 1u);
    adc_oversample_reset(&os);
    CHECK(os.count == 0u);
    CHECK(os.oversample == 2u);

    for (i = 0u; i < ADC_SCAN_TOTAL_CH; i++) {
        s1[i] = 1200u;
        s2[i] = 1200u;
    }
    CHECK(adc_oversample_push(&os, s1, ADC_SCAN_TOTAL_CH, out) == false);
    CHECK(adc_oversample_push(&os, s2, ADC_SCAN_TOTAL_CH, out) == true);
    CHECK(out[0] == 1200u);

    /* 4. oversample=0 -> 1'e sabitlenir ve hemen cikti verir */
    adc_oversample_init(&os, 0u);
    CHECK(os.oversample == 1u);
    s1[0] = 0xF123u;
    CHECK(adc_oversample_push(&os, s1, 13u, out) == true);
    CHECK(out[0] == 0x0123u);

    /* 5. Genellestirilmis oversample=4 */
    adc_oversample_init(&os, 4u);
    s1[0] = 100u;
    CHECK(adc_oversample_push(&os, s1, 1u, out) == false);
    s1[0] = 101u;
    CHECK(adc_oversample_push(&os, s1, 1u, out) == false);
    s1[0] = 101u;
    CHECK(adc_oversample_push(&os, s1, 1u, out) == false);
    s1[0] = 101u; /* (403 + 2) / 4 = 101 */
    CHECK(adc_oversample_push(&os, s1, 1u, out) == true);
    CHECK(out[0] == 101u);

    /* 6. NULL / gecersiz kanal sayisi guvenligi */
    adc_oversample_init(NULL, 2u);
    adc_oversample_reset(NULL);
    CHECK(adc_oversample_push(NULL, s1, 1u, out) == false);
    CHECK(adc_oversample_push(&os, NULL, 1u, out) == false);
    CHECK(adc_oversample_push(&os, s1, 1u, NULL) == false);
    CHECK(adc_oversample_push(&os, s1, 0u, out) == false);
    CHECK(adc_oversample_push(&os, s1, ADC_SCAN_TOTAL_CH + 1u, out) == false);
}

int main(void)
{
    test_key_channel_mapping();
    test_rough_calib_clamping();
    test_voltage_conversions();
    test_build_frame();
    test_oversample_2x_rounding_and_reset();

    if (g_failures != 0) {
        fprintf(stderr, "test_adc_math: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_adc_math: ALL PASSED\n");
    return 0;
}
