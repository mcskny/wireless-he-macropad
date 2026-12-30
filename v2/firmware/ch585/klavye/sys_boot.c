#include "sys_boot.h"
#include "board_pins.h"
#include "board_config.h"
#include "layer_leds.h"
#include "CH58x_common.h"

/* SysTick -> 32-bit yukari sayac (CH585 core_riscv.h SysTick_Config MODE=0: Upcount).
 * HCLK kaynakli (STCLK=1), 1 ms periyotla kesme uretir. */
static volatile uint32_t s_ms_ticks = 0u;
static uint32_t s_ticks_per_ms = 62400u;

#if defined(RF_8K) && (RF_8K != 0)
/* RF_8K=1: HAL/RTC.c SYS_GetClock1Value() SysTick->CNT'yi serbest 32-bit sayac olarak okur;
 * 1 ms otomatik sifirlama (CMP/STRE) 8 kHz RF zamanlayicisini bozar. Bu yuzden SysTick
 * kesmesiz serbest kosar; ms/us sayaci SysTick->CNTL farkindan turetilir (SysTick_Handler yok). */
static volatile uint32_t s_last_cnt = 0u;
static volatile uint32_t s_rem_ticks = 0u;
static volatile bool     s_systick_frozen = false;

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
    uint32_t cur;
    uint32_t delta;
    uint32_t ms;

    if (s_systick_frozen) {
        return;
    }

    cur   = SysTick->CNTL;
    delta = (uint32_t)(cur - s_last_cnt);
    s_last_cnt = cur;
    delta += s_rem_ticks;
    ms = delta / s_ticks_per_ms;
    s_rem_ticks = delta - (ms * s_ticks_per_ms);
    s_ms_ticks += ms;
}

void sys_boot_systick_pause(void)
{
    uint32_t irq_state = 0u;
    SYS_DisableAllIrq(&irq_state);
    systick_poll_update_locked();
    s_systick_frozen = true;
    SYS_RecoverIrq(irq_state);
}

void sys_boot_systick_resync(void)
{
    uint32_t irq_state = 0u;
    SYS_DisableAllIrq(&irq_state);
    systick_free_run_cfg();
    s_last_cnt = SysTick->CNTL;
    s_systick_frozen = false;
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

void sys_boot_systick_pause(void)
{
}

void sys_boot_systick_resync(void)
{
}
#endif

static bool init_lse_32k_safe(void)
{
    uint32_t wait_ms;
    uint8_t prev_pin;
    uint8_t edges = 0u;

    /* Datasheet 6.4.2 adim 1: PA10/PA11 yuzen giris + dijital giris kapali */
    GPIOA_ModeCfg(PIN_PA_LSE_MASK, GPIO_ModeIN_Floating);
    GPIOADigitalCfg(DISABLE, (uint16_t)PIN_PA_LSE_MASK);

    /* Datasheet 6.4.2 adim 3: X1 kalkisi icin once %200 akim, kararli olduktan sonra %100 */
    LSECFG_Current(LSE_RCur_200);
    LSECFG_Capacitance(BOARD_LSE_CAP);

    /* LSE'yi ac; LSI'yi (IWDG saati + yedek) acik tut (yalniz ~0.5 uA) */
    LClk32K_Cfg(Clk32K_LSI, ENABLE);
    LClk32K_Cfg(Clk32K_LSE, ENABLE);

    /* LSE'ye gec ve en fazla 1600 ms (datasheet TSULSE maks 1500 ms) icinde
     * RB_32K_CLK_PIN uzerinde salinim kenarlari gozle. */
    LClk32K_Select(Clk32K_LSE);
    prev_pin = (uint8_t)(R8_CK32K_CONFIG & RB_32K_CLK_PIN);

    for (wait_ms = 0u; wait_ms < 1600u; wait_ms++) {
        uint32_t sub;
        for (sub = 0u; sub < 20u; sub++) {
            uint8_t cur = (uint8_t)(R8_CK32K_CONFIG & RB_32K_CLK_PIN);
            if (cur != prev_pin) {
                prev_pin = cur;
                edges++;
                if (edges >= 32u) {
                    /* Kisa genlik kararlilasma beklemesi ardindan nominal %100 surus akimi */
                    mDelaymS(50);
                    LSECFG_Current(LSE_RCur_100);
                    return true;
                }
            }
            mDelayuS(50);
        }
    }

    /* X1 baslamadiysa (orn. lehim hatasi) kilitlenmemek icin LSI'ya don ve LSE'yi kapat */
    LClk32K_Select(Clk32K_LSI);
    LClk32K_Cfg(Clk32K_LSE, DISABLE);
    return false;
}

static void init_gpio_safe_defaults(void)
{
    /* USB FS (PB10/PB11) kesinlikle kapali kalmali; USB HS (PB12/PB13) simdilik kapali */
    GPIOAGPPCfg(DISABLE, RB_PIN_USB_EN | RB_UDP_PU_EN | RB_PIN_USB2_EN);

    /* --- Port A: 14 analog kanal (PA10/PA11 LSE HARIC) --- */
#if (BOARD_UART_PORT == 1)
    /* UART1 debug aktifse PA9 TXD1 icin ayrilir; PA9 analog kapatma maskesinden cikarilir */
    uint32_t pa_analog = PIN_PA_ALL_ANALOG_MASK & ~PIN_PA_VBAT_SENSE;
#else
    uint32_t pa_analog = PIN_PA_ALL_ANALOG_MASK;
#endif
    GPIOA_ModeCfg(pa_analog, GPIO_ModeIN_Floating);
    GPIOADigitalCfg(DISABLE, (uint16_t)pa_analog);

    /* --- Port B: Rev 2.1 + KTM1301TA guvenli ilk durum --- */
    /* 1. Once cikis mandallarini guvenli seviyeye cek (yon degisiminde darbe olmasin) */
#if BOARD_REV >= 22
    /* Rev 2.2: PB4/PB11 = ICHG_A/B LOW (400 mA), PB21 = MUX_SEL LOW (VANA_SENSE),
     * PB18..20 charlieplex Hi-Z; DIG_VCC donanimsal kalici acik */
    GPIOB_ResetBits(PIN_PB_ICHG_A | PIN_PB_ICHG_B | PIN_PB_MUX_SEL |
                    PIN_PB_SR_SCK |
                    PIN_PB_CHG_EN |
                    PIN_PB_NEOPIXEL |
                    PIN_PB_ANALOG_PWR_EN |
                    PIN_PB_TPS_EN |
                    PIN_PB_LEDS_CPX_MASK);
#else
    GPIOB_ResetBits(PIN_PB_DIG_EN_N |       /* PB4 = LOW  -> DIG_VCC (KTM1301TA) SUREKLI ACIK */
                    PIN_PB_SR_SCK |         /* PB6 = LOW  -> 74HC165 CLK bosta */
                    PIN_PB_CHG_EN |         /* PB7 = LOW  -> sarj varsayilan acik, VBUS=0 guvenli */
                    PIN_PB_NEOPIXEL |       /* PB10 = LOW -> U34 geri besleme yok */
                    PIN_PB_ANALOG_PWR_EN |  /* PB16 = LOW -> LP5907 baslangicta kapali */
                    PIN_PB_TPS_EN |         /* PB17 = LOW -> TPS61023 5V baslangicta kapali */
                    PIN_PB_LEDS_MASK);      /* PB18..21 = LOW -> D8..D11 sonuk */
#endif
    GPIOB_SetBits(PIN_PB_SR_LATCH);         /* PB5 = HIGH -> 74HC165 SH/~LD bosta */

    /* 2. Cikis yonleri (PB7 CHG_EN bilincli olarak floating giris birakilir: R66=100k PD) */
#if BOARD_REV >= 22
    GPIOB_ModeCfg(PIN_PB_ICHG_A |
                  PIN_PB_ICHG_B |
                  PIN_PB_MUX_SEL |
                  PIN_PB_SR_LATCH |
                  PIN_PB_SR_SCK |
                  PIN_PB_NEOPIXEL |
                  PIN_PB_ANALOG_PWR_EN |
                  PIN_PB_TPS_EN,
                  GPIO_ModeOut_PP_5mA);
    /* PB18..20 charlieplex: baslangicta Hi-Z (layer_leds_init yonetir) */
    GPIOB_ModeCfg(PIN_PB_LEDS_CPX_MASK, GPIO_ModeIN_Floating);
#else
    GPIOB_ModeCfg(PIN_PB_DIG_EN_N |
                  PIN_PB_SR_LATCH |
                  PIN_PB_SR_SCK |
                  PIN_PB_NEOPIXEL |
                  PIN_PB_ANALOG_PWR_EN |
                  PIN_PB_TPS_EN |
                  PIN_PB_LEDS_MASK,
                  GPIO_ModeOut_PP_5mA);
#endif

    /* 3. Giris yonleri */
    GPIOB_ModeCfg(PIN_PB_CHG_EN, GPIO_ModeIN_Floating);      /* R66=100k PD; VBUS=0 iken asla HIGH degil */
    GPIOB_ModeCfg(PIN_PB_CHG_STAT, GPIO_ModeIN_PU);          /* Zorunlu dahili pull-up */
    GPIOB_ModeCfg(PIN_PB_WAKEUP |
                  PIN_PB_ENC_A |
                  PIN_PB_ENC_B |
                  PIN_PB_SR_DATA |
                  PIN_PB_VBUS_SENSE,
                  GPIO_ModeIN_Floating);                     /* Dis pull-up/bolucu/surucu mevcut */
#if BOARD_REV < 22
    GPIOB_ModeCfg(PIN_PB_UNUSED_UD_P, GPIO_ModeIN_PD);       /* Bos pin yuzmesin */
#endif /* Rev 2.2: PB11 = ICHG_B (cikis) */

    /* PB12/PB13 (USB HS), PB14/PB15 (SWD), PB22 (BOOT), PB23 (RST/UART2) burada ellenmez */
}

static void wait_iwdg_pvu(void)
{
    /* IWDG 32 kHz LSI alaninda calisir; PVU=0 olana kadar (en fazla ~2 ms) bekle */
    uint32_t guard = 200u;
    while (IWDG_PVU_Get() && guard > 0u) {
        mDelayuS(10);
        guard--;
    }
}

static bool init_iwdg(void)
{
#if BOARD_IWDG_ENABLE
    if (IWDG_Enable(BOARD_IWDG_PRESCALER, BOARD_IWDG_RELOAD) != 0u) {
        return false;
    }
    wait_iwdg_pvu();
    /* Debug durdurmasinda bekci reset atmasin */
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

void sys_boot_init(sys_boot_info_t *info)
{
    uint32_t sysclk;
    bool lse_ok;
    bool iwdg_ok;

    /* 1. Dahili DC-DC (L4 10 uH mevcut) */
#if BOARD_DCDC_ENABLE
    PWR_DCDCCfg(ENABLE);
#endif

    /* 2. 32 MHz HSE + PLL sistem saati */
    HSECFG_Capacitance(BOARD_HSE_CAP);
    SetSysClock(BOARD_SYSCLK_SEL);
    sysclk = GetSysClock();
    s_ticks_per_ms = (sysclk >= 1000u) ? (sysclk / 1000u) : 1000u;

    /* 3. Guvenli GPIO durumlari (LSE pinleri korunarak) */
    init_gpio_safe_defaults();

    /* 4. 32.768 kHz LSE baslatma (guvenli zaman asimli) */
    lse_ok = init_lse_32k_safe();

    /* 5. 1 ms SysTick zamanlayici (HCLK kaynakli, yukari sayar: 0 .. s_ticks_per_ms-1) */
    s_ms_ticks = 0u;
    #if defined(RF_8K) && (RF_8K != 0)
    s_rem_ticks = 0u;
    s_systick_frozen = false;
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
        info->lse_ready    = lse_ok;
        info->dcdc_enabled = (BOARD_DCDC_ENABLE != 0);
        info->iwdg_enabled = iwdg_ok;
    }
}

void sys_watchdog_feed(void)
{
#if BOARD_IWDG_ENABLE
    IWDG_Feed();
#endif
}

__HIGH_CODE
uint32_t sys_time_ms(void)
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

void sys_time_advance_ms(uint32_t delta_ms)
{
    uint32_t irq_state = 0u;
    if (delta_ms == 0u) {
        return;
    }
    SYS_DisableAllIrq(&irq_state);
#if defined(RF_8K) && (RF_8K != 0)
    systick_poll_update_locked();
#endif
    s_ms_ticks += delta_ms;
#if defined(RF_8K) && (RF_8K != 0)
    s_last_cnt = SysTick->CNTL;
#endif
    SYS_RecoverIrq(irq_state);
}

__HIGH_CODE
uint32_t sys_time_us(void)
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

    /* Kesme sirasinda veya baska ISR (orn. ADC_IRQHandler) icindeyken
     * SysTick sarilmasini (CNTIF) tutarli yakala. */
    do {
        ms1 = s_ms_ticks;
        cnt = SysTick->CNTL;
        sr  = SysTick->SR;
        ms2 = s_ms_ticks;
    } while (ms1 != ms2);

    if ((sr & SysTick_SR_CNTIF) != 0u && cnt < (s_ticks_per_ms >> 1)) {
        ms1++;
    }

    /* 78 MHz'de dahi cnt < 78000 -> cnt * 1000 < 7.8e7 (32-bit tasma yok, tam [0..999]). */
    us_in_ms = (cnt * 1000u) / s_ticks_per_ms;
    if (us_in_ms >= 1000u) {
        us_in_ms = 999u;
    }

    return (ms1 * 1000u) + us_in_ms;
#endif
}

void sys_status_leds_set(uint8_t mask4)
{
#if BOARD_REV >= 22
    /* Rev 2.2: PB21 = MUX_SEL; yalniz charlieplex surucusu (PB18..20) */
    layer_leds_set_mask(mask4);
#else
    uint32_t set_bits = ((uint32_t)(mask4 & 0x0Fu)) << 18;
    uint32_t clr_bits = ((uint32_t)((~mask4) & 0x0Fu)) << 18;

    if (set_bits) {
        GPIOB_SetBits(set_bits);
    }
    if (clr_bits) {
        GPIOB_ResetBits(clr_bits);
    }
#endif
}

void sys_status_leds_toggle(uint8_t mask4)
{
#if BOARD_REV >= 22
    layer_leds_set_mask((uint8_t)(layer_leds_get_mask() ^ (mask4 & 0x0Fu)));
#else
    uint32_t bits = ((uint32_t)(mask4 & 0x0Fu)) << 18;
    if (bits) {
        GPIOB_InverseBits(bits);
    }
#endif
}
