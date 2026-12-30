#include "dongle_boot.h"
#include "dongle_pins.h"
#include "dongle_config.h"

#ifndef HOST_TEST
#include "CH58x_common.h"

/* SysTick -> 32-bit yukari sayac, HCLK kaynakli, 1 ms periyot. */
static volatile uint32_t s_ms_ticks = 0u;
static uint32_t s_ticks_per_ms = 62400u;

#if defined(RF_8K) && (RF_8K != 0)
/* RF_8K=1: HAL/RTC.c SYS_GetClock1Value() SysTick->CNT'yi serbest 32-bit sayac olarak okur;
 * 1 ms otomatik sifirlama (CMP/STRE) 8 kHz RF zamanlayicisini bozar. Bu yuzden SysTick
 * kesmesiz serbest kosar; ms/us sayaci SysTick->CNTL farkindan turetilir (SysTick_Handler yok). */
static volatile uint32_t s_last_cnt = 0u;
static volatile uint32_t s_rem_ticks = 0u;

static void systick_free_run_cfg(void)
{
    SysTick->CTLR = 0u;
    SysTick->SR   = 0u;
    SysTick->CMP  = 0xFFFFFFFFu;
    SysTick->CTLR = SysTick_CTLR_STE | SysTick_CTLR_STCLK; /* STIE=0, STRE=0 */
}

/* Cagiran kesmeleri kapatmis olmali (veya tek baglamda calismali). */
__HIGH_CODE
static void systick_poll_update_locked(void)
{
    uint32_t cur   = SysTick->CNTL;
    uint32_t delta = (uint32_t)(cur - s_last_cnt);
    uint32_t ms;

    s_last_cnt = cur;
    delta += s_rem_ticks;
    ms = delta / s_ticks_per_ms;
    s_rem_ticks = delta - (ms * s_ticks_per_ms);
    s_ms_ticks += ms;
}

void dongle_boot_systick_resync(void)
{
    uint32_t irq_state = 0u;
    SYS_DisableAllIrq(&irq_state);
    systick_free_run_cfg();
    s_last_cnt = SysTick->CNTL;
    SYS_RecoverIrq(irq_state);
}
#else
__INTERRUPT
__HIGH_CODE
void SysTick_Handler(void)
{
    SysTick->SR = 0u;
    s_ms_ticks++;
}

void dongle_boot_systick_resync(void)
{
}
#endif

static void init_lsi_32k(void)
{
    /* Dongle PCB'de 32.768 kHz LSE kristali yoktur! LSE kesinlikle kapali kalir,
     * PA10/PA11 asla LSE yapilmaz; yalnizca dahili 32 kHz LSI secilir. */
    LClk32K_Cfg(Clk32K_LSE, DISABLE);
    LClk32K_Cfg(Clk32K_LSI, ENABLE);
    LClk32K_Select(Clk32K_LSI);
}

static void init_gpio_safe_defaults(void)
{
    /* USB FS (PB10/PB11) kesinlikle kapali; USB HS (PB12/PB13) usb_hs_hid_init()'e kadar kapali */
    GPIOAGPPCfg(DISABLE, RB_PIN_USB_EN | RB_UDP_PU_EN | RB_PIN_USB2_EN);

    /* Port A: tum pinler (PA10/PA11 dahil) dongle'da bos -> pull-down ile sabitle */
    GPIOA_ModeCfg(DONGLE_PA_UNUSED_MASK, GPIO_ModeIN_PD);

    /* Port B: D20 LED (PB8) once LOW cekilip cikis yapilir; bos pinler pull-down */
    GPIOB_ResetBits(DONGLE_PIN_PB_LED);
    GPIOB_ModeCfg(DONGLE_PIN_PB_LED, GPIO_ModeOut_PP_5mA);
    GPIOB_ModeCfg(DONGLE_PB_UNUSED_MASK, GPIO_ModeIN_PD);

    /* PB12/PB13 (USB HS), PB14/PB15 (SWD), PB22 (BOOT), PB23 (RST) korunur */
}

static void wait_iwdg_pvu(void)
{
    uint32_t guard = 200u;
    while (IWDG_PVU_Get() && guard > 0u) {
        mDelayuS(10);
        guard--;
    }
}

static bool init_iwdg(void)
{
#if DONGLE_IWDG_ENABLE
    if (IWDG_Enable(DONGLE_IWDG_PRESCALER, DONGLE_IWDG_RELOAD) != 0u) {
        return false;
    }
    wait_iwdg_pvu();
    if (IWDG_FollowCoreStop(ENABLE) != 0u) {
        IWDG_Feed();
        return false;
    }
    wait_iwdg_pvu();
    IWDG_Feed();
    return true;
#else
    return false;
#endif
}

void dongle_boot_init(dongle_boot_info_t *info)
{
    uint32_t sysclk;
    bool iwdg_ok;

    /* 1. Dahili DC-DC (L10 10 uH mevcut) */
#if DONGLE_DCDC_ENABLE
    PWR_DCDCCfg(ENABLE);
#endif

    /* 2. 32 MHz HSE (X10) + PLL -> 62.4 MHz */
    HSECFG_Capacitance(DONGLE_HSE_CAP);
    SetSysClock(DONGLE_SYSCLK_SEL);
    sysclk = GetSysClock();
    s_ticks_per_ms = (sysclk >= 1000u) ? (sysclk / 1000u) : 1000u;

    /* 3. Guvenli GPIO durumlari */
    init_gpio_safe_defaults();

    /* 4. 32 kHz LSI secimi (dongle'da harici LSE yok) */
    init_lsi_32k();

    /* 5. 1 ms SysTick */
    s_ms_ticks = 0u;
    #if defined(RF_8K) && (RF_8K != 0)
    s_rem_ticks = 0u;
    systick_free_run_cfg();
    s_last_cnt = SysTick->CNTL;
#else
    SysTick_Config(s_ticks_per_ms);
#endif

    /* 6. IWDG */
    iwdg_ok = init_iwdg();

    if (info) {
        info->chip_id      = SYS_GetChipID();
        info->reset_reason = (uint8_t)SYS_GetLastResetSta();
        info->sysclk_hz    = sysclk;
        info->lsi_active   = true;
        info->dcdc_enabled = (DONGLE_DCDC_ENABLE != 0);
        info->iwdg_enabled = iwdg_ok;
    }
}

void dongle_watchdog_feed(void)
{
#if DONGLE_IWDG_ENABLE
    IWDG_Feed();
#endif
}

__HIGH_CODE
uint32_t dongle_time_ms(void)
{
#if defined(RF_8K) && (RF_8K != 0)
    uint32_t irq_state = 0u;
    uint32_t ms;
    SYS_DisableAllIrq(&irq_state);
    systick_poll_update_locked();
    ms = s_ms_ticks;
    SYS_RecoverIrq(irq_state);
    return ms;
#else
    return s_ms_ticks;
#endif
}

__HIGH_CODE
uint32_t dongle_time_us(void)
{
#if defined(RF_8K) && (RF_8K != 0)
    uint32_t irq_state = 0u;
    uint32_t ms;
    uint32_t rem;
    SYS_DisableAllIrq(&irq_state);
    systick_poll_update_locked();
    ms  = s_ms_ticks;
    rem = s_rem_ticks;
    SYS_RecoverIrq(irq_state);
    /* rem < 78000 -> rem * 1000 < 7.8e7 (32-bit tasma yok) */
    return (ms * 1000u) + ((rem * 1000u) / s_ticks_per_ms);
#else
    uint32_t ms1, ms2, cnt, sr;
    uint32_t us_in_ms;

    do {
        ms1 = s_ms_ticks;
        cnt = SysTick->CNTL;
        sr  = SysTick->SR;
        ms2 = s_ms_ticks;
    } while (ms1 != ms2);

    if ((sr & SysTick_SR_CNTIF) != 0u && cnt < (s_ticks_per_ms >> 1)) {
        ms1++;
    }

    us_in_ms = (cnt * 1000u) / s_ticks_per_ms;
    if (us_in_ms >= 1000u) {
        us_in_ms = 999u;
    }

    return (ms1 * 1000u) + us_in_ms;
#endif
}

void dongle_led_set(bool on)
{
    if (on) {
        GPIOB_SetBits(DONGLE_PIN_PB_LED);
    } else {
        GPIOB_ResetBits(DONGLE_PIN_PB_LED);
    }
}
#endif /* HOST_TEST */

bool dongle_led_pattern_step(dongle_conn_state_t state, uint32_t now_ms)
{
    switch (state) {
        case DONGLE_STATE_UNCONFIGURED:
            /* 100 ms YANIK / 900 ms SONUK (1 Hz kisa darbe) */
            return (now_ms % 1000u) < 100u;

        case DONGLE_STATE_DISCONNECTED:
            /* 500 ms YANIK / 500 ms SONUK (1 Hz yavas yanip sonme) */
            return (now_ms % 1000u) < 500u;

        case DONGLE_STATE_PAIRING:
            /* 125 ms YANIK / 125 ms SONUK (4 Hz hizli yanip sonme) */
            return (now_ms % 250u) < 125u;

        case DONGLE_STATE_CONNECTED:
            /* Sabit YANIK */
            return true;

        default:
            return false;
    }
}
