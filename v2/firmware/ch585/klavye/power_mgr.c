#include "power_mgr.h"
#include <string.h>

static void apply_scan_rate(power_mgr_t *pm, uint32_t target_hz)
{
    if (!pm || target_hz == 0u) {
        return;
    }
    if (pm->current_scan_hz != target_hz) {
        pm->current_scan_hz = target_hz;
        if (pm->hal.set_scan_rate_hz) {
            pm->hal.set_scan_rate_hz(target_hz, pm->hal.ctx);
        }
    }
}

pm_config_t power_mgr_default_config(void)
{
    pm_config_t cfg;
    cfg.idle_timeout_ms           = PM_DEFAULT_IDLE_TIMEOUT_MS;
    cfg.deep_sleep_timeout_ms     = PM_DEFAULT_DEEP_TIMEOUT_MS;
    cfg.rtc_wake_ms               = PM_RTC_WAKE_DEFAULT_MS;
    cfg.active_scan_hz            = PM_DEFAULT_ACTIVE_SCAN_HZ;
    cfg.idle_scan_hz              = PM_DEFAULT_IDLE_SCAN_HZ;
    cfg.rtc_poll_every_n          = 0u;
    cfg.enable_light_sleep        = true;
    cfg.enable_deep_sleep         = true;
    cfg.keep_sleeping_on_wdog_rtc = true;
    cfg.has_wakeup_gpio           = true;
    return cfg;
}

uint32_t power_mgr_clamp_rtc_wake_ms(uint32_t req_ms)
{
    if (req_ms == 0u) {
        return PM_RTC_WAKE_DEFAULT_MS;
    }
    if (req_ms < PM_RTC_WAKE_MIN_MS) {
        return PM_RTC_WAKE_MIN_MS;
    }
    if (req_ms > PM_RTC_WAKE_MAX_MS) {
        return PM_RTC_WAKE_MAX_MS;
    }
    return req_ms;
}

void power_mgr_init(power_mgr_t *pm, const pm_config_t *cfg, const pm_hal_t *hal, uint32_t now_ms)
{
    if (!pm) {
        return;
    }

    memset(pm, 0, sizeof(*pm));
    if (cfg) {
        pm->cfg = *cfg;
    } else {
        pm->cfg = power_mgr_default_config();
    }

    /* IWDG ~2.0 s guvenlik siniri: RTC uyanma araligi asla 1000 ms'yi gecemez */
    pm->cfg.rtc_wake_ms = power_mgr_clamp_rtc_wake_ms(pm->cfg.rtc_wake_ms);

    /* Derin uyku zaman asimi bosta kalma zaman asimindan kucuk olamaz */
    if (pm->cfg.deep_sleep_timeout_ms < pm->cfg.idle_timeout_ms) {
        pm->cfg.deep_sleep_timeout_ms = pm->cfg.idle_timeout_ms;
    }

    /* KTM'siz kart (PB0 uyandirmiyor): RTC'nin tek uyanma yolu oldugu icin
     * yalniz-IWDG modunda kalinamaz -> en az her RTC'de bir tarama zorlanir. */
    if (!pm->cfg.has_wakeup_gpio && pm->cfg.rtc_poll_every_n == 0u) {
        pm->cfg.rtc_poll_every_n = 1u;
    }

    if (hal) {
        pm->hal = *hal;
    }

    pm->mode             = PM_ACTIVE;
    pm->inhibit_mask     = 0u;
    pm->last_activity_ms = now_ms;
    pm->current_scan_hz  = pm->cfg.active_scan_hz;
    pm->last_wake_reason = PM_WAKE_NONE;
    pm->initialized      = true;
}

void power_mgr_note_activity(power_mgr_t *pm, uint32_t now_ms)
{
    if (!pm || !pm->initialized) {
        return;
    }

    pm->last_activity_ms = now_ms;
    pm->poll_pending     = false;
    if (pm->mode != PM_ACTIVE) {
        pm->mode = PM_ACTIVE;
        apply_scan_rate(pm, pm->cfg.active_scan_hz);
    }
}

void power_mgr_set_inhibit(power_mgr_t *pm, uint32_t mask, bool enable)
{
    if (!pm || !pm->initialized) {
        return;
    }

    if (enable) {
        pm->inhibit_mask |= mask;
        if ((mask & PM_INHIBIT_KEY_PRESSED) != 0u) {
            pm->poll_pending = false;
        }
        if ((mask & PM_INHIBIT_KEY_PRESSED) != 0u && pm->mode != PM_ACTIVE) {
            pm->mode = PM_ACTIVE;
            apply_scan_rate(pm, pm->cfg.active_scan_hz);
        } else if ((mask & PM_INHIBIT_HIGH_RATE_SCAN) != 0u) {
            apply_scan_rate(pm, pm->cfg.active_scan_hz);
        }
    } else {
        pm->inhibit_mask &= ~mask;
    }
}

uint32_t power_mgr_get_inhibit(const power_mgr_t *pm)
{
    if (!pm || !pm->initialized) {
        return 0u;
    }
    return pm->inhibit_mask;
}

pm_mode_t power_mgr_get_mode(const power_mgr_t *pm)
{
    if (!pm || !pm->initialized) {
        return PM_ACTIVE;
    }
    return pm->mode;
}

pm_wake_reason_t power_mgr_get_last_wake_reason(const power_mgr_t *pm)
{
    if (!pm || !pm->initialized) {
        return PM_WAKE_NONE;
    }
    return pm->last_wake_reason;
}

bool power_mgr_tmos_can_sleep(const power_mgr_t *pm)
{
    if (!pm || !pm->initialized) {
        return false;
    }
    if (!pm->cfg.enable_deep_sleep) {
        return false;
    }
    if (pm->inhibit_mask != 0u) {
        return false;
    }
    /* Aktif kullanim penceresinde (idle_timeout_ms dolmadan) TMOS derin uykuya girmemeli.
     * RTC_POLL tarama cercevesi (poll_pending) gercek aktivite degildir -> uyunabilir. */
    return (pm->mode != PM_ACTIVE) || pm->poll_pending;
}

pm_mode_t power_mgr_step(power_mgr_t *pm, uint32_t now_ms)
{
    uint32_t idle_ms;
    bool     poll_resleep;

    if (!pm || !pm->initialized) {
        return PM_ACTIVE;
    }

    /* 1. Fiziksel/dijital tus basiliyken daima PM_ACTIVE kal ve bosta sayacini sifirla */
    if ((pm->inhibit_mask & PM_INHIBIT_KEY_PRESSED) != 0u) {
        pm->last_activity_ms = now_ms;
        pm->poll_pending     = false;
        if (pm->mode != PM_ACTIVE) {
            pm->mode = PM_ACTIVE;
            apply_scan_rate(pm, pm->cfg.active_scan_hz);
        }
        return PM_ACTIVE;
    }

    /* 1b. RTC_POLL sonrasi tek tarama cercevesi verildi ve aktivite/tus yok:
     *     bosta zaman asimini beklemeden dogrudan tekrar derin uykuya don. */
    poll_resleep = pm->poll_pending;
    pm->poll_pending = false;

    idle_ms = (uint32_t)(now_ms - pm->last_activity_ms);

    /* 2. Bosta kalma esigine ulasilmadi -> PM_ACTIVE */
    if (!poll_resleep && idle_ms < pm->cfg.idle_timeout_ms) {
        if (pm->mode != PM_ACTIVE) {
            pm->mode = PM_ACTIVE;
            apply_scan_rate(pm, pm->cfg.active_scan_hz);
        }
        return PM_ACTIVE;
    }

    /* 3. Derin uyku esigi dolduysa VE hicbir bastirma biti set degilse -> PM_DEEP_SLEEP */
    if (pm->cfg.enable_deep_sleep &&
        pm->inhibit_mask == 0u &&
        (poll_resleep || idle_ms >= pm->cfg.deep_sleep_timeout_ms) &&
        pm->hal.enter_deep_sleep != NULL) {
        uint32_t elapsed_ms = 0u;
        pm_wake_reason_t reason;

        pm->mode = PM_DEEP_SLEEP;
        reason = pm->hal.enter_deep_sleep(pm->cfg.rtc_wake_ms,
                                          pm->cfg.keep_sleeping_on_wdog_rtc,
                                          pm->cfg.rtc_poll_every_n,
                                          &elapsed_ms,
                                          pm->hal.ctx);
        pm->deep_sleep_count++;
        pm->deep_sleep_total_ms += elapsed_ms;
        pm->last_wake_reason = reason;

        if (reason == PM_WAKE_RTC_WATCHDOG) {
            /* Yalniz IWDG besleme icin uyandi: bosta sayacini sifirlama, derin uyku durumunda kal */
            if (pm->hal.feed_watchdog) {
                pm->hal.feed_watchdog(pm->hal.ctx);
            }
            return PM_DEEP_SLEEP;
        }

        if (reason == PM_WAKE_RTC_POLL) {
            /* Periyodik tarama: last_activity_ms SIFIRLANMAZ. Yalniz 1 tarama cercevesi
             * icin PM_ACTIVE doner; tus/aktivite yoksa sonraki adim yeniden uyutur. */
            pm->mode         = PM_ACTIVE;
            pm->poll_pending = true;
            if (pm->cfg.active_scan_hz > 0u) {
                pm->current_scan_hz = pm->cfg.active_scan_hz;
                if (pm->hal.set_scan_rate_hz) {
                    pm->hal.set_scan_rate_hz(pm->cfg.active_scan_hz, pm->hal.ctx);
                }
            }
            return PM_ACTIVE;
        }

        /* Gercek uyanma (PB0, periyodik tarama veya baska kesme): PM_ACTIVE'e don.
         * NOT: last_activity_ms = now_ms olarak kaydedilir (now_ms + elapsed_ms DEGIL!),
         * cunku SysTick derin uykuda durdugu icin cagiranin bir sonraki now_ms degeri
         * uykuya giris anina yakin olabilir; aksi halde unsigned tasma olurdu. */
        pm->mode             = PM_ACTIVE;
        pm->last_activity_ms = now_ms;
        if (pm->cfg.active_scan_hz > 0u) {
            pm->current_scan_hz = pm->cfg.active_scan_hz;
            if (pm->hal.set_scan_rate_hz) {
                pm->hal.set_scan_rate_hz(pm->cfg.active_scan_hz, pm->hal.ctx);
            }
        }
        return PM_ACTIVE;
    }

    /* 4. Bosta kalma (PM_IDLE_SCAN / PM_LIGHT_SLEEP):
     *    HIGH_RATE_SCAN bastirmasi aciksa tarama hizi dusurulmez; yalniz CPU WFI yapilabilir. */
    if ((pm->inhibit_mask & PM_INHIBIT_HIGH_RATE_SCAN) == 0u) {
        apply_scan_rate(pm, pm->cfg.idle_scan_hz);
    } else {
        apply_scan_rate(pm, pm->cfg.active_scan_hz);
    }

    pm->mode = PM_IDLE_SCAN;
    if (pm->cfg.enable_light_sleep && pm->hal.enter_light_sleep != NULL) {
        pm->mode = PM_LIGHT_SLEEP;
        pm->hal.enter_light_sleep(pm->hal.ctx);
        pm->light_sleep_count++;
        return PM_LIGHT_SLEEP;
    }

    return PM_IDLE_SCAN;
}

/* ========================================================================= */
/* CH585 Donanim Surucusu (HOST_TEST disinda derlenir)                       */
/* ========================================================================= */
#ifndef HOST_TEST
#include "board_config.h"
#include "board_pins.h"
#include "sys_boot.h"
#include "adc_scan.h"
#include "sr165.h"
#include "layer_leds.h"
#include "CH58x_common.h"

static volatile uint8_t s_rtc_wake_flag  = 0u;
static volatile uint8_t s_gpio_wake_flag = 0u;

#if defined(BOARD_HAS_BLE_HAL_RTC)
/* BLE=1: RTC_IRQHandler BLE/HAL/RTC.c icinde tanimli ve yalniz RTCTigFlag'i kurar.
 * Tip SDK ile ayni olmali (HAL/include/RTC.h: volatile uint32_t). */
extern volatile uint32_t RTCTigFlag;
#define PM_RTC_FIRED() ((s_rtc_wake_flag != 0u) || (RTCTigFlag != 0u))
#define PM_RTC_FLAGS_CLEAR() do { s_rtc_wake_flag = 0u; RTCTigFlag = 0u; } while (0)
#else
#define PM_RTC_FIRED() (s_rtc_wake_flag != 0u)
#define PM_RTC_FLAGS_CLEAR() do { s_rtc_wake_flag = 0u; } while (0)
#endif

/* ISR'lardan (GPIOB_IRQHandler / RTC dagiticisi) cagrilir -> SRAM'de kosmali (flash bekleme yok). */
__HIGH_CODE
void power_mgr_on_rtc_irq(void)
{
    s_rtc_wake_flag = 1u;
}

__HIGH_CODE
void power_mgr_on_gpiob_wakeup_irq(void)
{
    s_gpio_wake_flag = 1u;
}

#if !defined(BOARD_HAS_BLE_HAL_RTC)
__INTERRUPT
__HIGH_CODE
void RTC_IRQHandler(void)
{
    R8_RTC_FLAG_CTRL = (uint8_t)(RB_RTC_TMR_CLR | RB_RTC_TRIG_CLR);
    s_rtc_wake_flag = 1u;
}
#endif

/*
 * NOT: klavye/main.c (veya sr165.c) GPIOB_IRQHandler tanimlar ve PB0 (WAKEUP) dusen
 * kenarinda sr165_wakeup_notify() + power_mgr_on_gpiob_wakeup_irq() cagirir. Cift tanim
 * hatasini onlemek icin burada yalniz -DPOWER_MGR_DEFINE_GPIOB_IRQ_HANDLER ile tanimlanir.
 */
#if defined(POWER_MGR_DEFINE_GPIOB_IRQ_HANDLER)
__INTERRUPT
__HIGH_CODE
void GPIOB_IRQHandler(void)
{
    if (GPIOB_ReadITFlagBit(PIN_PB_WAKEUP)) {
        GPIOB_ClearITFlagBit(PIN_PB_WAKEUP);
        s_gpio_wake_flag = 1u;
    }
}
#endif

static uint32_t hw_rtc_freq_hz(void)
{
    /* RB_CLK_OSC32K_XT=1 ise harici X1 32.768 kHz LSE; 0 ise dahili ~32.000 Hz LSI */
    return ((R8_CK32K_CONFIG & RB_CLK_OSC32K_XT) != 0u) ? 32768u : 32000u;
}

static uint32_t hw_ms_to_rtc_ticks(uint32_t ms)
{
    uint32_t hz = hw_rtc_freq_hz();
    uint32_t ticks = (uint32_t)(((uint64_t)ms * (uint64_t)hz) / 1000u);
    return (ticks < 16u) ? 16u : ticks;
}

static uint32_t hw_rtc_diff_ms(uint32_t start_cyc, uint32_t end_cyc)
{
    uint32_t diff;
    uint32_t hz = hw_rtc_freq_hz();

    if (end_cyc >= start_cyc) {
        diff = end_cyc - start_cyc;
    } else {
        diff = (RTC_MAX_COUNT - start_cyc) + end_cyc;
    }
    return (uint32_t)(((uint64_t)diff * 1000u) / (uint64_t)hz);
}

static void hw_flush_uart_before_sleep(void)
{
    uint32_t guard = 50000u;
#if (BOARD_UART_PORT == 2)
    while (((R8_UART2_LSR & RB_LSR_TX_ALL_EMP) == 0u) && guard > 0u) {
        guard--;
    }
#elif (BOARD_UART_PORT == 1)
    while (((R8_UART1_LSR & RB_LSR_TX_ALL_EMP) == 0u) && guard > 0u) {
        guard--;
    }
#else
    (void)guard;
#endif
}

/* PB0 uyanma kaniti: ISR bayragi, henuz servis edilmemis IF biti ya da seviye LOW.
 * Hem dongu basinda hem uyku oncesi son kontrolde hem de siniflandirmada AYNI
 * yardimci kullanilir (K-2: bayrak/seviye yarisi). */
static bool hw_pb0_wake_evidence(void)
{
    if (s_gpio_wake_flag != 0u) {
        return true;
    }
    if (GPIOB_ReadITFlagBit(PIN_PB_WAKEUP) != 0u) {
        return true;
    }
    return (GPIOB_ReadPortPin(PIN_PB_WAKEUP) == 0u);
}

static bool hw_vbus_high(void)
{
    return (GPIOB_ReadPortPin(PIN_PB_VBUS_SENSE) != 0u);
}

/*
 * pwr_rails olmadan (hw->pwr == NULL) 5V rayini guvenle kapatir. Sira KRITIK:
 * TMR1 IT/PWM/DMA durdur -> PB10=LOW (PP) -> RB_PIN_TMR1 remap kapat -> EN SON PB17=LOW.
 */
static void hw_fallback_boost_off(void)
{
    TMR1_ITCfg(DISABLE, TMR0_3_IT_DMA_END);
    TMR1_ClearITFlag(TMR0_3_IT_DMA_END);
    TMR1_PWMDisable();
    TMR1_Disable();
    TMR1_DMACfg(DISABLE, 0u, 0u, Mode_Single);
    GPIOB_ResetBits(PIN_PB_NEOPIXEL);
    GPIOB_ModeCfg(PIN_PB_NEOPIXEL, GPIO_ModeOut_PP_5mA);
    GPIOPinRemap(DISABLE, RB_PIN_TMR1);
    GPIOB_ResetBits(PIN_PB_TPS_EN);
}

/*
 * SRAM (__HIGH_CODE) icinde calisan gercek CH585 Sleep sarmalayicisi.
 * CH58x_pwr.c:449 uyarisi: LowPower_Sleep donusunde Flash koduna gecmeden once
 * SRAM icinde 300 us oturma suresi beklenmelidir.
 * PM/src/Main.c:84 & 179 uyarisi: LowPower_Sleep HSE surus akimini %150'ye cikarir;
 * uyandiktan sonra HSECFG_Current(HSE_RCur_100) ile nominal %100'e indirilir.
 */
__HIGH_CODE
static void hw_deep_sleep_ram_exec(void)
{
    LowPower_Sleep(RB_PWR_RAM32K | RB_PWR_RAM96K | RB_PWR_EXTEND);
    /* Flash + HSE oturma beklemesi (mDelayuS __HIGH_CODE oldugu icin SRAM'de kosar) */
    mDelayuS(300u);
    /* Sonraki olasi WFI cagrilarinin yanlislikla derin uyku olmamasi icin SLEEPDEEP temizle */
    PFIC->SCTLR &= ~(1u << 2);
    /* HSE bias akimini nominal %100'e indir (PM/src/Main.c:84) */
    HSECFG_Current(HSE_RCur_100);
}

static void hw_set_scan_rate_hz(uint32_t rate_hz, void *ctx)
{
    /* K-3: resume_scan_hz burada DEGISTIRILMEZ. Aksi halde IDLE_SCAN'e (idle_scan_hz)
     * dusuldugunde derin uykudan donus de dusuk hizda baslardi. */
    (void)ctx;
    if (rate_hz == 0u) {
        return;
    }
    adc_scan_stop();
    adc_scan_start(rate_hz);
}

static void hw_enter_light_sleep(void *ctx)
{
    (void)ctx;
    LowPower_Idle();
}

static void hw_feed_watchdog(void *ctx)
{
    (void)ctx;
    sys_watchdog_feed();
}

static pm_wake_reason_t hw_enter_deep_sleep(uint32_t rtc_wake_ms,
                                            bool stay_asleep_on_rtc_wdog,
                                            uint16_t rtc_poll_every_n,
                                            uint32_t *elapsed_ms_out,
                                            void *ctx)
{
    power_mgr_ch585_ctx_t *hw = (power_mgr_ch585_ctx_t *)ctx;
    uint32_t wake_ms = power_mgr_clamp_rtc_wake_ms(rtc_wake_ms);
    uint32_t rtc_start;
    uint32_t saved_st_ctlr;
    uint32_t saved_rtc_trig;
    uint8_t  saved_rtc_trig_en;
    uint8_t  saved_led_mask;
    uint16_t saved_pb_int_en;
    uint16_t saved_pb_int_mode;
    uint16_t rtc_cycles = 0u;
    bool     saved_chg_inhibited = false;
    bool     vbus_at_entry;
    pm_wake_reason_t reason = PM_WAKE_OTHER;

    /* 0. Bekleyen UART cikisini bosalt */
    hw_flush_uart_before_sleep();

    /* 1. Zorunlu guvenlik: TMR1/DMA dur + remap kapali + PB10=LOW, EN SON TPS_EN (PB17)=LOW */
    if (hw && hw->pwr) {
        (void)pwr_rails_set_boost_5v(hw->pwr, false, hw->last_vbat_mv, PWR_VBAT_BOOST_MIN_MV);
    } else {
        hw_fallback_boost_off();
    }

    /* 1b. Sarj kisitini uyku suresince kaldir (PB7 Hi-Z): uykuda pwr_rails_poll_safety
     *     kosmadigi icin VBUS uykuda cekilirse PB7 HIGH kalip geri besleme yapmasin.
     *     pwr_rails VBUS yokken PB7'yi zaten asla HIGH surmez. */
    if (hw && hw->pwr) {
        saved_chg_inhibited = hw->pwr->charge_inhibited;
        pwr_rails_set_charge_enable(hw->pwr, true);
    } else {
        GPIOB_ResetBits(PIN_PB_CHG_EN);
        GPIOB_ModeCfg(PIN_PB_CHG_EN, GPIO_ModeIN_Floating);
    }
    vbus_at_entry = hw_vbus_high();

    /* 2. ADC / TMR0 durdur ve dahili ADC analog blogunu kapat */
    adc_scan_stop();
    R8_ADC_CFG &= (uint8_t)(~(RB_ADC_POWER_ON | RB_ADC_BUF_EN));

    /* 3. LP5907 (VCC_ANALOG, PB16=LOW) kapat */
    if (hw && hw->pwr) {
        pwr_rails_set_analog(hw->pwr, false, 0u);
    } else {
        GPIOB_ResetBits(PIN_PB_ANALOG_PWR_EN);
    }

    /* 4. Rev 2.1: DIG_VCC (PB4=LOW) KESINLIKLE ACIK KALIR (KTM1301TA PB0'i uyandirir!).
     *    Rev 2.2: PB4 = ICHG_A -> DOKUNULMAZ (DIG_VCC donanimda sabit acik).
     *    PA10/PA11 (X1 LSE) ve PB14/PB15 (SWD) ASLA degistirilmez. */
#if BOARD_REV < 22
    GPIOB_ResetBits(PIN_PB_DIG_EN_N);
#endif

    /* 5. Katman LED'lerini layer_leds uzerinden sondur (Rev 2.2'de PB21 MUX_SEL'e dokunmaz) */
    saved_led_mask = layer_leds_get_mask();
    layer_leds_set_mask(0u);

    /* 6. SysTick'i durdur ki bekleyen 1 ms kesmesi uykuyu aninda bozmasin */
    saved_st_ctlr = SysTick->CTLR;
    SysTick->CTLR = 0u;
    SysTick->SR   = 0u;
    PFIC_DisableIRQ(SysTick_IRQn);
    PFIC_ClearPendingIRQ(SysTick_IRQn);

    rtc_start = RTC_GetCycle32k();

    /* 6b. RTC tetik kaydini sakla (BLE=1: TMOS/HAL ayni tetik kaydini kullanabilir;
     *     RTC sayacina asla dokunulmaz, cikista tetik degeri ve TRIG_EN geri yuklenir). */
    saved_rtc_trig    = R32_RTC_TRIG;
    saved_rtc_trig_en = (uint8_t)(R8_RTC_MODE_CTRL & RB_RTC_TRIG_EN);

    /* 7. K-1: Uyku suresince YALNIZ PB0 (WAKEUP) GPIOB kesmesi acik; digerleri cikista geri gelir */
    saved_pb_int_en   = R16_PB_INT_EN;
    saved_pb_int_mode = R16_PB_INT_MODE;
    R16_PB_INT_EN = 0u;
    (void)sr165_wakeup_consume();
    GPIOB_ITModeCfg(PIN_PB_WAKEUP, GPIO_ITMode_FallEdge);
    GPIOB_ClearITFlagBit(PIN_PB_WAKEUP);
    R16_PB_INT_EN = (uint16_t)PIN_PB_WAKEUP;
    PFIC_ClearPendingIRQ(GPIO_B_IRQn);
    PFIC_EnableIRQ(GPIO_B_IRQn);

    PWR_PeriphWakeUpCfg(ENABLE, RB_SLP_GPIO_WAKE | RB_SLP_RTC_WAKE, Long_Delay);

    /* 8. Derin uyku + periyodik RTC/IWDG besleme dongusu */
    for (;;) {
        sys_watchdog_feed();
        s_gpio_wake_flag = 0u;
        PM_RTC_FLAGS_CLEAR();
        (void)sr165_wakeup_consume();

        /* Yarisi kapat: PB0 halihazirda LOW ise (tus basili) hic uyumadan uyan */
        if (hw_pb0_wake_evidence()) {
            reason = PM_WAKE_GPIO;
            break;
        }
        /* K-7: USB takildi/cekildi -> tam uyan (sarj/USB politikasi ana dongude) */
        if (hw_vbus_high() != vbus_at_entry) {
            reason = PM_WAKE_OTHER;
            break;
        }

        /* RTC tetikleyiciyi en fazla 1000 ms sonrasina kur (IWDG ~2.0 s) */
        RTC_ClearITFlag(RTC_TRIG_EVENT);
        PFIC_ClearPendingIRQ(RTC_IRQn);
        RTC_TRIGFunCfg(hw_ms_to_rtc_ticks(wake_ms));
        PFIC_EnableIRQ(RTC_IRQn);

        /* Son kontrol: bayrak temizlendikten sonra gelen kenar ISR'da islenmis olabilir;
         * o zaman WFI kesme beklemeden uyur ve uyanma 1 RTC periyodu gecikirdi. */
        if (hw_pb0_wake_evidence()) {
            reason = PM_WAKE_GPIO;
            break;
        }

        /* Gercek CH585 LowPower_Sleep (SRAM __HIGH_CODE icinde) */
        hw_deep_sleep_ram_exec();

        /* Uyanir uyanmaz IWDG'yi besle! */
        sys_watchdog_feed();

        RTC_ModeFunDisable(RTC_TRIG_MODE);
        RTC_ClearITFlag(RTC_TRIG_EVENT);
#if !defined(BOARD_HAS_BLE_HAL_RTC)
        PFIC_DisableIRQ(RTC_IRQn);
#endif

        /* Uyanma nedenini siniflandir (dongu basiyla ayni kanit kumesi) */
        if (sr165_wakeup_consume() || hw_pb0_wake_evidence()) {
            reason = PM_WAKE_GPIO;
            break;
        }

        if (hw_vbus_high() != vbus_at_entry) {
            reason = PM_WAKE_OTHER;
            break;
        }

        if (PM_RTC_FIRED()) {
            rtc_cycles++;
            if (rtc_poll_every_n > 0u && rtc_cycles >= rtc_poll_every_n) {
                reason = PM_WAKE_RTC_POLL;
                break;
            }
            if (!stay_asleep_on_rtc_wdog) {
                reason = PM_WAKE_RTC_WATCHDOG;
                break;
            }
            /* Yalniz IWDG beslemek icin uyandik ve PB0 hala HIGH:
             * LP5907'yi ve ADC/TMR0'i acmadan hemen tekrar uykuya don! */
            continue;
        }

        reason = PM_WAKE_OTHER;
        break;
    }

    /* 9. Uykuda gecen tahmini sureyi hesapla */
    if (elapsed_ms_out) {
        *elapsed_ms_out = hw_rtc_diff_ms(rtc_start, RTC_GetCycle32k());
    }

    /* 9b. Bizim kurdugumuz tetigi kapat, onceki tetik kaydini/TRIG_EN'i geri yukle.
     *     BLE=1: RTC_IRQn acik birakilir (TMOS/HAL'in kesmesi); RTCTigFlag bizim
     *     tetigimizden kalmasin diye temizlenir (HAL_SLEEP=TRUE'da RTC_SetTignTime zaten sifirlar). */
    RTC_ModeFunDisable(RTC_TRIG_MODE);
    RTC_ClearITFlag(RTC_TRIG_EVENT);
    PFIC_ClearPendingIRQ(RTC_IRQn);
    sys_safe_access_enable();
    R32_RTC_TRIG = saved_rtc_trig;
    if (saved_rtc_trig_en != 0u) {
        R8_RTC_MODE_CTRL |= RB_RTC_TRIG_EN;
    }
    sys_safe_access_disable();
#if defined(BOARD_HAS_BLE_HAL_RTC)
    RTCTigFlag = 0u;
#else
    PFIC_DisableIRQ(RTC_IRQn);
#endif

    /* 10. GPIOB kesme durumunu uykudan onceki haline dondur (sr165/encoder ile uyumlu) */
    R16_PB_INT_MODE = saved_pb_int_mode;
    GPIOB_ClearITFlagBit(PIN_PB_WAKEUP);
    R16_PB_INT_EN = saved_pb_int_en;
    PFIC_ClearPendingIRQ(GPIO_B_IRQn);
    PWR_PeriphWakeUpCfg(DISABLE, RB_SLP_GPIO_WAKE | RB_SLP_RTC_WAKE, Long_Delay);

    /* 11. Dahili DC-DC aciksa uykudan sonra devrede oldugunu dogrula */
#if BOARD_DCDC_ENABLE
    if ((R16_POWER_PLAN & RB_PWR_DCDC_EN) == 0u) {
        PWR_DCDCCfg(ENABLE);
    }
#endif

    /* 12. SysTick'i, katman LED'lerini ve sarj politikasini geri yukle */
    SysTick->SR   = 0u;
    SysTick->CTLR = saved_st_ctlr;
    PFIC_EnableIRQ(SysTick_IRQn);

    layer_leds_set_mask(saved_led_mask);

    if (hw && hw->pwr) {
        /* VBUS yoksa pwr_rails PB7'yi HIGH yapmaz; VBUS gelirse poll_safety uygular. */
        pwr_rails_set_charge_enable(hw->pwr, !saved_chg_inhibited);
    }

    /* 13. Yalniz gercek uyanmada (PB0, periyodik tarama, VBUS) LP5907 + ADC/TMR0 geri acilir */
    if (reason != PM_WAKE_RTC_WATCHDOG) {
        uint32_t scan_hz = (hw && hw->resume_scan_hz > 0u) ? hw->resume_scan_hz : BOARD_ADC_SCAN_HZ;

        if (hw && hw->pwr) {
            pwr_rails_set_analog(hw->pwr, true, PWR_ANALOG_SETTLE_US);
        } else {
            GPIOB_SetBits(PIN_PB_ANALOG_PWR_EN);
            mDelayuS(PWR_ANALOG_SETTLE_US);
        }

        (void)adc_scan_init();
        adc_scan_start(scan_hz);
    }

    return reason;
}

void power_mgr_ch585_get_hal(pm_hal_t *hal, power_mgr_ch585_ctx_t *hw_ctx)
{
    if (!hal) {
        return;
    }
    memset(hal, 0, sizeof(*hal));
    hal->ctx               = hw_ctx;
    hal->set_scan_rate_hz  = hw_set_scan_rate_hz;
    hal->enter_light_sleep = hw_enter_light_sleep;
    hal->enter_deep_sleep  = hw_enter_deep_sleep;
    hal->feed_watchdog     = hw_feed_watchdog;
}
#endif /* !HOST_TEST */
