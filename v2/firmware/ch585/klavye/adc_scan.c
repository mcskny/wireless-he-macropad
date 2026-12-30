#include "adc_scan.h"
#include "board_pins.h"
#include <string.h>

#ifndef HOST_TEST
#include "board_config.h"
#include "sys_boot.h"
#include "CH58x_common.h"
#define ADC_SCAN_HIGH_CODE __HIGH_CODE
#else
#define ADC_SCAN_HIGH_CODE
#endif

static const uint8_t s_key_adc_ch[ADC_SCAN_KEY_COUNT] = BOARD_KEY_ADC_CHANNELS_INIT;

ADC_SCAN_HIGH_CODE
void adc_oversample_init(adc_oversample_t *os, uint8_t oversample)
{
    if (!os) {
        return;
    }
    os->oversample = (oversample >= 1u) ? oversample : 1u;
    adc_oversample_reset(os);
}

ADC_SCAN_HIGH_CODE
void adc_oversample_reset(adc_oversample_t *os)
{
    unsigned i;

    if (!os) {
        return;
    }
    for (i = 0u; i < ADC_SCAN_TOTAL_CH; i++) {
        os->acc[i] = 0u;
    }
    os->count = 0u;
}

ADC_SCAN_HIGH_CODE
bool adc_oversample_push(adc_oversample_t *os,
                         const uint16_t sample[],
                         uint8_t ch_count,
                         uint16_t out[])
{
    uint8_t os_n;
    uint8_t half;
    uint8_t i;

    if (!os || !sample || !out || ch_count == 0u || ch_count > ADC_SCAN_TOTAL_CH) {
        return false;
    }

    os_n = (os->oversample >= 1u) ? os->oversample : 1u;
    if (os_n == 1u) {
        for (i = 0u; i < ch_count; i++) {
            out[i] = (uint16_t)(sample[i] & 0x0FFFu);
        }
        os->count = 0u;
        return true;
    }

    for (i = 0u; i < ch_count; i++) {
        os->acc[i] += (uint32_t)(sample[i] & 0x0FFFu);
    }
    os->count++;
    if (os->count < os_n) {
        return false;
    }

    half = (uint8_t)(os_n >> 1);
    if (os_n == 2u) {
        for (i = 0u; i < ch_count; i++) {
            out[i]   = (uint16_t)((os->acc[i] + 1u) >> 1);
            os->acc[i] = 0u;
        }
    } else {
        for (i = 0u; i < ch_count; i++) {
            out[i]   = (uint16_t)((os->acc[i] + (uint32_t)half) / (uint32_t)os_n);
            os->acc[i] = 0u;
        }
    }
    os->count = 0u;
    return true;
}

uint8_t adc_math_key_to_channel(unsigned key_idx)
{
    if (key_idx >= ADC_SCAN_KEY_COUNT) {
        return 0xFFu;
    }
    return s_key_adc_ch[key_idx];
}

uint16_t adc_math_apply_rough_calib(uint16_t raw12, int16_t rough_offset)
{
    int32_t val = (int32_t)(raw12 & 0x0FFFu) + (int32_t)rough_offset;
    if (val < 0) {
        return 0u;
    }
    if (val > 4095) {
        return 4095u;
    }
    return (uint16_t)val;
}

uint16_t adc_math_pga_m6db_to_mv(uint16_t adc_cal)
{
    int32_t mv = (((int32_t)adc_cal * BOARD_ADC_VREF_MV) + 512) / 1024 - BOARD_ADC_VREF_MV;
    if (mv < 0) {
        return 0u;
    }
    return (uint16_t)mv;
}

uint16_t adc_math_vana_mv(uint16_t vana_adc_cal)
{
    uint32_t vpin_mv = (uint32_t)adc_math_pga_m6db_to_mv(vana_adc_cal);
    return (uint16_t)((vpin_mv * BOARD_VANA_DIV_NUM) / BOARD_VANA_DIV_DEN);
}

uint16_t adc_math_vbat_mv(uint16_t vbat_adc_cal)
{
    uint32_t vpin_mv = (uint32_t)adc_math_pga_m6db_to_mv(vbat_adc_cal);
    return (uint16_t)((vpin_mv * BOARD_VBAT_DIV_NUM + (BOARD_VBAT_DIV_DEN / 2u)) / BOARD_VBAT_DIV_DEN);
}

void adc_math_build_frame(const uint16_t raw_dma[ADC_SCAN_TOTAL_CH],
                          int16_t rough_offset,
                          bool vbat_valid,
                          uint32_t seq,
                          uint32_t timestamp_us,
                          adc_scan_frame_t *out)
{
    unsigned i;

    if (!raw_dma || !out) {
        return;
    }

    for (i = 0u; i < ADC_SCAN_KEY_COUNT; i++) {
        out->key_raw[i] = adc_math_apply_rough_calib(raw_dma[i], rough_offset);
    }

    out->vana_raw = adc_math_apply_rough_calib(raw_dma[ADC_SCAN_IDX_VANA], rough_offset);
    out->vana_mv  = adc_math_vana_mv(out->vana_raw);

    if (vbat_valid) {
        out->vbat_raw = adc_math_apply_rough_calib(raw_dma[ADC_SCAN_IDX_VBAT], rough_offset);
        out->vbat_mv  = adc_math_vbat_mv(out->vbat_raw);
    } else {
        out->vbat_raw = 0u;
        out->vbat_mv  = 0u;
    }

    out->seq          = seq;
    out->timestamp_us = timestamp_us;
}

#ifndef HOST_TEST
#if (BOARD_UART_PORT == 1)
#define HW_SCAN_CH_COUNT    13u   /* PA9 TXD1 icin ayrildi; VBAT_SENSE (A13) atlanir */
#define HW_VBAT_VALID       false
#else
#define HW_SCAN_CH_COUNT    14u   /* 12 tus + VANA_SENSE (A4) + VBAT_SENSE (A13) */
#define HW_VBAT_VALID       true
#endif

/* Fiziksel 0..11 tus kanallari + A4 (VANA) + A13 (VBAT) */
static const uint8_t s_scan_seq[ADC_SCAN_TOTAL_CH] = {
    1u, 0u, 10u, 9u, 8u, 7u, 6u, 5u, 3u, 2u, 11u, 12u,
    ADC_CH_VANA_SENSE,
    ADC_CH_VBAT_SENSE
};

__attribute__((aligned(4))) static volatile uint16_t s_dma_buf[ADC_SCAN_TOTAL_CH];
static volatile uint16_t s_latest_dma[ADC_SCAN_TOTAL_CH];
static volatile uint32_t s_frame_seq = 0u;
static volatile uint32_t s_frame_ts_us = 0u;
static volatile uint32_t s_overruns = 0u;
static volatile uint8_t  s_frame_ready = 0u;
static volatile uint8_t  s_scan_busy = 0u;
static volatile uint8_t  s_scan_armed = 0u;

static adc_oversample_t s_os = { {0}, 0u, 1u };
static int16_t  s_rough_calib = 0;
static uint32_t s_scan_cfg2_base = 0u;

static uint8_t effective_oversample_for_rate(uint32_t rate_hz)
{
#if (BOARD_ADC_OVERSAMPLE > 1u)
    if (rate_hz <= 500u) {
        return 1u;
    }
    return (uint8_t)BOARD_ADC_OVERSAMPLE;
#else
    (void)rate_hz;
    return 1u;
#endif
}

__HIGH_CODE
static void arm_next_scan_isr(void)
{
    R8_ADC_DMA_IF   = (uint8_t)(RB_ADC_IF_DMA_END | RB_ADC_IF_END_ADC);
    R8_ADC_CHANNEL  = s_scan_seq[0];
    R32_ADC_DMA_BEG = (uint32_t)&s_dma_buf[0] & 0x1FFFFu;
    R32_ADC_DMA_END = (uint32_t)&s_dma_buf[HW_SCAN_CH_COUNT] & 0x1FFFFu;
    s_scan_busy     = 1u;
    /* RB_ADC_SAMPLE_TIME ve RB_ADC_PGA_GAIN2 bitlerini koruyarak baslat! */
    R8_ADC_CONVERT |= RB_ADC_START;
}

__INTERRUPT
__HIGH_CODE
void TMR0_IRQHandler(void)
{
    if (TMR0_GetITFlag(TMR0_3_IT_CYC_END)) {
        TMR0_ClearITFlag(TMR0_3_IT_CYC_END);
        if (s_scan_armed) {
            if (!s_scan_busy) {
                arm_next_scan_isr();
            } else {
                s_overruns++;
            }
        }
    }
}

__INTERRUPT
__HIGH_CODE
void ADC_IRQHandler(void)
{
    if (R8_ADC_INT_FLAG & RB_ADC_IF_EOC) {
        /* SDK Main.c:308-309 ile ayni: devam eden taramada RB_ADC_START=1 korunmali!
         * (Tarama bitiminde donanim RB_ADC_START'i kendisi 0 yapar.) */
        uint8_t conv = R8_ADC_CONVERT;
        R8_ADC_CONVERT = conv;
    }

    if (R32_ADC_SCAN_CFG2 & RB_ADC_IF_SCAN_END) {
        uint16_t snap[HW_SCAN_CH_COUNT];
        uint16_t avg[HW_SCAN_CH_COUNT];
        unsigned i;

        R32_ADC_SCAN_CFG2 = s_scan_cfg2_base | RB_ADC_IF_SCAN_END;
        R8_ADC_DMA_IF     = (uint8_t)(RB_ADC_IF_DMA_END | RB_ADC_IF_END_ADC);
        for (i = 0u; i < HW_SCAN_CH_COUNT; i++) {
            snap[i] = s_dma_buf[i];
        }
        if (adc_oversample_push(&s_os, snap, (uint8_t)HW_SCAN_CH_COUNT, avg)) {
            for (i = 0u; i < HW_SCAN_CH_COUNT; i++) {
                s_latest_dma[i] = avg[i];
            }
            s_frame_seq++;
            s_frame_ts_us = sys_time_us();
            s_frame_ready = 1u;
        }
        s_scan_busy = 0u;
    }
}

int16_t adc_scan_init(void)
{
    uint32_t cfg1;
    uint32_t cfg2;

    s_scan_armed  = 0u;
    s_scan_busy   = 0u;
    s_frame_ready = 0u;
    s_frame_seq   = 0u;
    s_overruns    = 0u;
    adc_oversample_init(&s_os, (uint8_t)BOARD_ADC_OVERSAMPLE);
    memset((void *)s_dma_buf, 0, sizeof(s_dma_buf));
    memset((void *)s_latest_dma, 0, sizeof(s_latest_dma));

    /* Derin uykudan donuste onceki taramanin DMA/SCAN ayarlari acik kalir; ADC_DataCalib_Rough()
     * sirasinda DMA s_dma_buf disina tasip .bss'i ezer (HardFault). Once temiz kapat. */
    R8_ADC_CTRL_DMA   = 0u;
    R32_ADC_SCAN_CFG2 = RB_ADC_IF_SCAN_END; /* RB_ADC_SCAN_SEL ve RB_ADC_IE_SCAN_END kapat, bayragi temizle */
    R8_ADC_DMA_IF     = (uint8_t)(RB_ADC_IF_DMA_END | RB_ADC_IF_END_ADC);

    /* 1. Tek-uclu PGA -6 dB (0..3.15V, DRV5055A4 @ 3.3V tam araligi) + giris tamponu acik */
    ADC_ExtSingleChSampInit(BOARD_ADC_CLK_DIV, ADC_PGA_1_2);

    /* 7*Tadc ornekleme suresi (kanal gecislerinde yuksek dogruluk ve dusuk crosstalk) */
    R8_ADC_CONVERT = (uint8_t)((R8_ADC_CONVERT & (uint8_t)(~RB_ADC_SAMPLE_TIME)) | RB_ADC_SAMPLE_TIME);

    /* 2. Kaba ofset kalibrasyonu (Scan ve DMA acilmadan ONCE yapilmali!) */
    s_rough_calib = ADC_DataCalib_Rough();

    /* Ilk donusumu at (datasheet 15.3.1 onerisi) ve bayat bayraklari temizle */
    ADC_ChannelCfg(s_scan_seq[0]);
    (void)ADC_ExcutSingleConver();
    ADC_ClearITFlag();
    R8_ADC_DMA_IF = (uint8_t)(RB_ADC_IF_DMA_END | RB_ADC_IF_END_ADC);

    /* 3. Donanim tarama kuyrugu (R32_ADC_SCAN_CFG1 / CFG2) */
    cfg1 = ((uint32_t)s_scan_seq[1] << 0)  |
           ((uint32_t)s_scan_seq[2] << 4)  |
           ((uint32_t)s_scan_seq[3] << 8)  |
           ((uint32_t)s_scan_seq[4] << 12) |
           ((uint32_t)s_scan_seq[5] << 16) |
           ((uint32_t)s_scan_seq[6] << 20) |
           ((uint32_t)s_scan_seq[7] << 24) |
           ((uint32_t)s_scan_seq[8] << 28);
    R32_ADC_SCAN_CFG1 = cfg1;

    cfg2 = ((uint32_t)s_scan_seq[9]  << 0)  |
           ((uint32_t)s_scan_seq[10] << 4)  |
           ((uint32_t)s_scan_seq[11] << 8)  |
           ((uint32_t)s_scan_seq[12] << 12) |
           ((uint32_t)s_scan_seq[13] << 16) |
           ((uint32_t)(HW_SCAN_CH_COUNT - 1u) << 24) |
           RB_ADC_SCAN_SEL |
           RB_ADC_IE_SCAN_END;
    s_scan_cfg2_base  = cfg2;
    R32_ADC_SCAN_CFG2 = cfg2 | RB_ADC_IF_SCAN_END;

    /* 4. DMA hazirligi (RB_SCAN_AUTO_TYPE=1: tek RB_ADC_START ile tum kuyruk art arda taranir) */
    R32_ADC_DMA_BEG = (uint32_t)&s_dma_buf[0] & 0x1FFFFu;
    R32_ADC_DMA_END = (uint32_t)&s_dma_buf[HW_SCAN_CH_COUNT] & 0x1FFFFu;
    R8_ADC_CTRL_DMA = (uint8_t)(RB_ADC_DMA_ENABLE | RB_SCAN_AUTO_TYPE);

    PFIC_ClearPendingIRQ(ADC_IRQn);
    PFIC_EnableIRQ(ADC_IRQn);
    return s_rough_calib;
}

void adc_scan_start(uint32_t rate_hz)
{
    uint32_t raw_rate_hz;
    uint32_t period_ticks;
    uint8_t  oversample;

    if (rate_hz == 0u) {
        rate_hz = 1000u;
    }
    oversample   = effective_oversample_for_rate(rate_hz);
    raw_rate_hz  = rate_hz * (uint32_t)oversample;
    period_ticks = GetSysClock() / raw_rate_hz;
    if (period_ticks < 64u) {
        period_ticks = 64u;
    }

    s_scan_armed = 0u;
    PFIC_DisableIRQ(TMR0_IRQn);
    PFIC_DisableIRQ(ADC_IRQn);
    if (s_scan_busy) {
        R8_ADC_CONVERT &= (uint8_t)(~RB_ADC_START);
        s_scan_busy = 0u;
    }
    adc_oversample_init(&s_os, oversample);

    R32_ADC_SCAN_CFG2 = s_scan_cfg2_base | RB_ADC_IF_SCAN_END;
    R8_ADC_DMA_IF     = (uint8_t)(RB_ADC_IF_DMA_END | RB_ADC_IF_END_ADC);
    R8_ADC_CTRL_DMA   = (uint8_t)(RB_ADC_DMA_ENABLE | RB_SCAN_AUTO_TYPE);

    PFIC_ClearPendingIRQ(ADC_IRQn);
    PFIC_EnableIRQ(ADC_IRQn);
    s_scan_armed = 1u;
    TMR0_TimerInit(period_ticks);
    TMR0_ClearITFlag(TMR0_3_IT_CYC_END);
    TMR0_ITCfg(ENABLE, TMR0_3_IT_CYC_END);
    PFIC_ClearPendingIRQ(TMR0_IRQn);
    PFIC_EnableIRQ(TMR0_IRQn);
}

void adc_scan_stop(void)
{
    uint32_t wait_start;

    s_scan_armed = 0u;
    PFIC_DisableIRQ(TMR0_IRQn);
    TMR0_ITCfg(DISABLE, TMR0_3_IT_CYC_END);
    TMR0_Disable();
    TMR0_ClearITFlag(TMR0_3_IT_CYC_END);

    /* Devam eden tarama varsa bitmesini sinirli sure bekle (en fazla 1 ms) */
    wait_start = sys_time_us();
    while (s_scan_busy && (uint32_t)(sys_time_us() - wait_start) < 1000u) {
    }
    PFIC_DisableIRQ(ADC_IRQn);
    if (s_scan_busy) {
        R8_ADC_CONVERT &= (uint8_t)(~RB_ADC_START);
        s_scan_busy = 0u;
    }
    adc_oversample_reset(&s_os);
    R8_ADC_CTRL_DMA   = 0u;
    R32_ADC_SCAN_CFG2 = (R32_ADC_SCAN_CFG2 & ~(RB_ADC_SCAN_SEL | RB_ADC_IE_SCAN_END)) | RB_ADC_IF_SCAN_END;
    R8_ADC_DMA_IF     = (uint8_t)(RB_ADC_IF_DMA_END | RB_ADC_IF_END_ADC);
}

bool adc_scan_has_frame(void)
{
    return s_frame_ready != 0u;
}

bool adc_scan_fetch_latest(adc_scan_frame_t *out)
{
    uint16_t raw_copy[ADC_SCAN_TOTAL_CH];
    uint32_t seq;
    uint32_t ts;

    if (!out || !s_frame_ready) {
        return false;
    }

    PFIC_DisableIRQ(ADC_IRQn);
    memcpy(raw_copy, (const void *)s_latest_dma, sizeof(raw_copy));
    seq = s_frame_seq;
    ts  = s_frame_ts_us;
    s_frame_ready = 0u;
    PFIC_EnableIRQ(ADC_IRQn);

    adc_math_build_frame(raw_copy, s_rough_calib, HW_VBAT_VALID, seq, ts, out);
    return true;
}

bool adc_scan_trigger_and_wait(adc_scan_frame_t *out, uint32_t timeout_us)
{
    uint32_t start_us;
    uint32_t prev_seq;

    if (!out) {
        return false;
    }

    /* prev_seq okuma ve tarama baslatma arasinda ADC/TMR0 yarisini kapat */
    PFIC_DisableIRQ(TMR0_IRQn);
    PFIC_DisableIRQ(ADC_IRQn);
    prev_seq = s_frame_seq;
    adc_oversample_reset(&s_os);
    if (!s_scan_busy) {
        arm_next_scan_isr();
    }
    PFIC_EnableIRQ(ADC_IRQn);
    if (s_scan_armed) {
        PFIC_EnableIRQ(TMR0_IRQn);
    }

    start_us = sys_time_us();
    while (s_frame_seq == prev_seq) {
        if (!s_scan_armed && !s_scan_busy) {
            PFIC_DisableIRQ(ADC_IRQn);
            if (s_frame_seq == prev_seq && !s_scan_busy) {
                arm_next_scan_isr();
            }
            PFIC_EnableIRQ(ADC_IRQn);
        }
        if ((uint32_t)(sys_time_us() - start_us) >= timeout_us) {
            /* Zaman asiminda takili taramayi temizle ki sonraki taramalar kilitlenmesin */
            PFIC_DisableIRQ(ADC_IRQn);
            R8_ADC_CONVERT &= (uint8_t)(~RB_ADC_START);
            R32_ADC_SCAN_CFG2 = s_scan_cfg2_base | RB_ADC_IF_SCAN_END;
            R8_ADC_DMA_IF     = (uint8_t)(RB_ADC_IF_DMA_END | RB_ADC_IF_END_ADC);
            s_scan_busy       = 0u;
            adc_oversample_reset(&s_os);
            PFIC_EnableIRQ(ADC_IRQn);
            return false;
        }
    }

    return adc_scan_fetch_latest(out);
}

uint32_t adc_scan_overrun_count(void)
{
    return s_overruns;
}

int16_t adc_scan_get_rough_calib(void)
{
    return s_rough_calib;
}
#endif /* !HOST_TEST */
