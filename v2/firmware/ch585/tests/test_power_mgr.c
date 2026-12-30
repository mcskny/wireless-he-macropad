#include "power_mgr.h"
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

typedef struct {
    uint32_t         last_scan_hz;
    unsigned         set_rate_calls;
    unsigned         light_sleep_calls;
    unsigned         deep_sleep_calls;
    unsigned         feed_wdog_calls;
    uint32_t         last_rtc_wake_ms;
    bool             last_stay_asleep_flag;
    uint16_t         last_poll_every_n;
    pm_wake_reason_t next_wake_reason;
    uint32_t         next_elapsed_ms;
} mock_pm_t;

static void mock_set_scan_rate(uint32_t rate_hz, void *ctx)
{
    mock_pm_t *m = (mock_pm_t *)ctx;
    m->last_scan_hz = rate_hz;
    m->set_rate_calls++;
}

static void mock_enter_light_sleep(void *ctx)
{
    mock_pm_t *m = (mock_pm_t *)ctx;
    m->light_sleep_calls++;
}

static pm_wake_reason_t mock_enter_deep_sleep(uint32_t rtc_wake_ms,
                                              bool stay_asleep_on_rtc_wdog,
                                              uint16_t rtc_poll_every_n,
                                              uint32_t *elapsed_ms_out,
                                              void *ctx)
{
    mock_pm_t *m = (mock_pm_t *)ctx;
    m->deep_sleep_calls++;
    m->last_rtc_wake_ms      = rtc_wake_ms;
    m->last_stay_asleep_flag = stay_asleep_on_rtc_wdog;
    m->last_poll_every_n     = rtc_poll_every_n;
    if (elapsed_ms_out) {
        *elapsed_ms_out = m->next_elapsed_ms;
    }
    return m->next_wake_reason;
}

static void mock_feed_watchdog(void *ctx)
{
    mock_pm_t *m = (mock_pm_t *)ctx;
    m->feed_wdog_calls++;
}

static pm_hal_t make_mock_hal(mock_pm_t *m)
{
    pm_hal_t hal;
    memset(m, 0, sizeof(*m));
    m->next_wake_reason = PM_WAKE_GPIO;
    m->next_elapsed_ms  = 1500u;

    hal.ctx               = m;
    hal.set_scan_rate_hz  = mock_set_scan_rate;
    hal.enter_light_sleep = mock_enter_light_sleep;
    hal.enter_deep_sleep  = mock_enter_deep_sleep;
    hal.feed_watchdog     = mock_feed_watchdog;
    return hal;
}

static void test_defaults_clamping_and_null_safety(void)
{
    pm_config_t cfg = power_mgr_default_config();
    power_mgr_t pm;
    mock_pm_t m;
    pm_hal_t hal = make_mock_hal(&m);

    CHECK(cfg.idle_timeout_ms == PM_DEFAULT_IDLE_TIMEOUT_MS);
    CHECK(cfg.deep_sleep_timeout_ms == PM_DEFAULT_DEEP_TIMEOUT_MS);
    CHECK(cfg.rtc_wake_ms <= PM_RTC_WAKE_MAX_MS);
    CHECK(cfg.enable_light_sleep == true);
    CHECK(cfg.enable_deep_sleep == true);
    CHECK(cfg.keep_sleeping_on_wdog_rtc == true);

    /* RTC IWDG guvenlik kirpmasi: daima [50..1000] ms */
    CHECK(power_mgr_clamp_rtc_wake_ms(0u) == 1000u);
    CHECK(power_mgr_clamp_rtc_wake_ms(10u) == 50u);
    CHECK(power_mgr_clamp_rtc_wake_ms(50u) == 50u);
    CHECK(power_mgr_clamp_rtc_wake_ms(500u) == 500u);
    CHECK(power_mgr_clamp_rtc_wake_ms(1000u) == 1000u);
    CHECK(power_mgr_clamp_rtc_wake_ms(1500u) == 1000u);
    CHECK(power_mgr_clamp_rtc_wake_ms(0xFFFFFFFFu) == 1000u);

    /* deep_sleep_timeout_ms < idle_timeout_ms verilirse idle'a hizalanir; rtc_wake_ms kirpilir */
    cfg.idle_timeout_ms       = 3000u;
    cfg.deep_sleep_timeout_ms = 1000u;
    cfg.rtc_wake_ms           = 5000u;
    power_mgr_init(&pm, &cfg, &hal, 100u);
    CHECK(pm.cfg.deep_sleep_timeout_ms == 3000u);
    CHECK(pm.cfg.rtc_wake_ms == 1000u);
    CHECK(power_mgr_get_mode(&pm) == PM_ACTIVE);
    CHECK(power_mgr_get_inhibit(&pm) == 0u);
    CHECK(power_mgr_get_last_wake_reason(&pm) == PM_WAKE_NONE);

    /* NULL guvenligi */
    power_mgr_init(NULL, &cfg, &hal, 0u);
    power_mgr_note_activity(NULL, 10u);
    power_mgr_set_inhibit(NULL, PM_INHIBIT_USB_ACTIVE, true);
    CHECK(power_mgr_get_inhibit(NULL) == 0u);
    CHECK(power_mgr_get_mode(NULL) == PM_ACTIVE);
    CHECK(power_mgr_get_last_wake_reason(NULL) == PM_WAKE_NONE);
    CHECK(power_mgr_step(NULL, 10000u) == PM_ACTIVE);
    CHECK(power_mgr_tmos_can_sleep(NULL) == false);
}

static void test_mode_progression_and_wakeup(void)
{
    power_mgr_t pm;
    mock_pm_t m;
    pm_hal_t hal = make_mock_hal(&m);
    pm_config_t cfg = power_mgr_default_config();

    power_mgr_init(&pm, &cfg, &hal, 1000u);

    /* 0..1999 ms arasi: PM_ACTIVE */
    CHECK(power_mgr_step(&pm, 1000u) == PM_ACTIVE);
    CHECK(power_mgr_step(&pm, 2999u) == PM_ACTIVE);
    CHECK(m.light_sleep_calls == 0u);
    CHECK(m.deep_sleep_calls == 0u);
    CHECK(m.set_rate_calls == 0u);

    /* t=3000 (2000 ms bosta): PM_LIGHT_SLEEP + dusuk tarama hizi */
    CHECK(power_mgr_step(&pm, 3000u) == PM_LIGHT_SLEEP);
    CHECK(m.light_sleep_calls == 1u);
    CHECK(m.deep_sleep_calls == 0u);
    CHECK(m.last_scan_hz == PM_DEFAULT_IDLE_SCAN_HZ);
    CHECK(m.set_rate_calls == 1u);

    /* t=4500 (3500 ms bosta): tekrar hafif uyku, tarama hizi tekrar yazilmaz */
    CHECK(power_mgr_step(&pm, 4500u) == PM_LIGHT_SLEEP);
    CHECK(m.light_sleep_calls == 2u);
    CHECK(m.set_rate_calls == 1u);

    /* t=6000 (5000 ms bosta): PM_DEEP_SLEEP giris -> PB0 uyanma -> PM_ACTIVE */
    m.next_wake_reason = PM_WAKE_GPIO;
    m.next_elapsed_ms  = 4200u;
    CHECK(power_mgr_step(&pm, 6000u) == PM_ACTIVE);
    CHECK(m.deep_sleep_calls == 1u);
    CHECK(m.last_rtc_wake_ms == 1000u);
    CHECK(m.last_stay_asleep_flag == true);
    CHECK(m.last_scan_hz == PM_DEFAULT_ACTIVE_SCAN_HZ);
    CHECK(power_mgr_get_mode(&pm) == PM_ACTIVE);
    CHECK(power_mgr_get_last_wake_reason(&pm) == PM_WAKE_GPIO);
    CHECK(pm.deep_sleep_count == 1u);
    CHECK(pm.deep_sleep_total_ms == 4200u);

    /* Uyanma sonrasi SysTick donmus olsa dahi t=6001 hemen tekrar uykuya girmemeli! */
    CHECK(power_mgr_step(&pm, 6001u) == PM_ACTIVE);
    CHECK(m.deep_sleep_calls == 1u);
    CHECK(m.light_sleep_calls == 2u);

    /* enable_light_sleep=false iken PM_IDLE_SCAN kalmali, enter_light_sleep cagrilmamali */
    cfg.enable_light_sleep = false;
    power_mgr_init(&pm, &cfg, &hal, 0u);
    m.light_sleep_calls = 0u;
    CHECK(power_mgr_step(&pm, 2000u) == PM_IDLE_SCAN);
    CHECK(m.light_sleep_calls == 0u);
    CHECK(power_mgr_get_mode(&pm) == PM_IDLE_SCAN);
}

static void test_all_inhibit_flags_block_deep_sleep(void)
{
    static const uint32_t k_flags[] = {
        PM_INHIBIT_USB_ACTIVE,
        PM_INHIBIT_HIGH_RATE_SCAN,
        PM_INHIBIT_KEY_PRESSED,
        PM_INHIBIT_RGB_ON,
        PM_INHIBIT_RF_PAIRING,
        PM_INHIBIT_BLE_BUSY
    };
    unsigned i;

    for (i = 0u; i < (sizeof(k_flags) / sizeof(k_flags[0])); i++) {
        power_mgr_t pm;
        mock_pm_t m;
        pm_hal_t hal = make_mock_hal(&m);
        pm_config_t cfg = power_mgr_default_config();

        cfg.active_scan_hz = 8000u;
        cfg.idle_scan_hz   = 250u;
        power_mgr_init(&pm, &cfg, &hal, 0u);
        power_mgr_set_inhibit(&pm, k_flags[i], true);

        /* Derin uyku zaman asimi (5000 ms) fazlasiyla gecse bile DEEP_SLEEP YASAK */
        {
            pm_mode_t mode = power_mgr_step(&pm, 20000u);
            CHECK(m.deep_sleep_calls == 0u);
            CHECK(mode != PM_DEEP_SLEEP);

            if (k_flags[i] == PM_INHIBIT_KEY_PRESSED) {
                CHECK(mode == PM_ACTIVE);
                CHECK(m.light_sleep_calls == 0u);
                CHECK(pm.current_scan_hz == 8000u);
            } else if (k_flags[i] == PM_INHIBIT_HIGH_RATE_SCAN) {
                /* Yuksek hizli taramada derin uyku yasak ve tarama hizi dusurulmez */
                CHECK(mode == PM_LIGHT_SLEEP);
                CHECK(pm.current_scan_hz == 8000u);
            } else {
                CHECK(mode == PM_LIGHT_SLEEP);
                CHECK(pm.current_scan_hz == 250u);
            }
        }

        /* Bastirma kaldirilinca derin uykuya gecebilmeli */
        power_mgr_set_inhibit(&pm, k_flags[i], false);
        if (k_flags[i] == PM_INHIBIT_KEY_PRESSED) {
            /* Tus basili iken last_activity_ms=20000'e cekildi; 25000'de uyur */
            CHECK(power_mgr_step(&pm, 21000u) == PM_ACTIVE);
            CHECK(m.deep_sleep_calls == 0u);
            CHECK(power_mgr_step(&pm, 25000u) == PM_ACTIVE);
            CHECK(m.deep_sleep_calls == 1u);
        } else {
            CHECK(power_mgr_step(&pm, 20001u) == PM_ACTIVE);
            CHECK(m.deep_sleep_calls == 1u);
        }
    }
}

static void test_high_rate_inhibit_restores_rate_from_idle(void)
{
    power_mgr_t pm;
    mock_pm_t m;
    pm_hal_t hal = make_mock_hal(&m);
    pm_config_t cfg = power_mgr_default_config();

    cfg.active_scan_hz     = 16000u;
    cfg.idle_scan_hz       = 250u;
    cfg.enable_light_sleep = false;
    power_mgr_init(&pm, &cfg, &hal, 0u);

    /* IDLE_SCAN'a gecince 250 Hz'ye duser */
    CHECK(power_mgr_step(&pm, 2500u) == PM_IDLE_SCAN);
    CHECK(m.last_scan_hz == 250u);

    /* HIGH_RATE_SCAN acilinca hemen 16000 Hz geri yuklenir ve deep sleep engellenir */
    power_mgr_set_inhibit(&pm, PM_INHIBIT_HIGH_RATE_SCAN, true);
    CHECK(m.last_scan_hz == 16000u);
    CHECK(power_mgr_step(&pm, 10000u) == PM_IDLE_SCAN);
    CHECK(m.deep_sleep_calls == 0u);
}

static void test_activity_resets_idle_and_restores_rate(void)
{
    power_mgr_t pm;
    mock_pm_t m;
    pm_hal_t hal = make_mock_hal(&m);
    pm_config_t cfg = power_mgr_default_config();

    power_mgr_init(&pm, &cfg, &hal, 0u);
    CHECK(power_mgr_step(&pm, 2500u) == PM_LIGHT_SLEEP);
    CHECK(m.last_scan_hz == PM_DEFAULT_IDLE_SCAN_HZ);

    /* Aktivite bildirimi: aninda PM_ACTIVE ve active_scan_hz */
    power_mgr_note_activity(&pm, 2600u);
    CHECK(power_mgr_get_mode(&pm) == PM_ACTIVE);
    CHECK(m.last_scan_hz == PM_DEFAULT_ACTIVE_SCAN_HZ);

    /* 1999 ms daha bosta kalabilir (2600 + 1999 = 4599) */
    CHECK(power_mgr_step(&pm, 4599u) == PM_ACTIVE);
    CHECK(power_mgr_step(&pm, 4600u) == PM_LIGHT_SLEEP);
}

static void test_rtc_watchdog_vs_poll_wake(void)
{
    power_mgr_t pm;
    mock_pm_t m;
    pm_hal_t hal = make_mock_hal(&m);
    pm_config_t cfg = power_mgr_default_config();

    cfg.keep_sleeping_on_wdog_rtc = false;
    cfg.rtc_poll_every_n          = 3u;
    power_mgr_init(&pm, &cfg, &hal, 0u);

    /* 1. RTC yalniz IWDG besleme icin uyandirdi -> feed_watchdog cagrilir, PM_DEEP_SLEEP kalir */
    m.next_wake_reason = PM_WAKE_RTC_WATCHDOG;
    m.next_elapsed_ms  = 1000u;
    CHECK(power_mgr_step(&pm, 5000u) == PM_DEEP_SLEEP);
    CHECK(m.deep_sleep_calls == 1u);
    CHECK(m.feed_wdog_calls == 1u);
    CHECK(m.last_poll_every_n == 3u);
    CHECK(m.last_stay_asleep_flag == false);
    CHECK(power_mgr_get_mode(&pm) == PM_DEEP_SLEEP);
    CHECK(power_mgr_get_last_wake_reason(&pm) == PM_WAKE_RTC_WATCHDOG);

    /* 2. Bosta sayaci sifirlanmadigi icin sonraki adimda hemen tekrar derin uykuya girer;
     *    bu kez RTC_POLL ile uyanir (1. kart KTM'siz senaryo) -> PM_ACTIVE + hiz geri yuklenir */
    m.next_wake_reason = PM_WAKE_RTC_POLL;
    m.next_elapsed_ms  = 1000u;
    CHECK(power_mgr_step(&pm, 5001u) == PM_ACTIVE);
    CHECK(m.deep_sleep_calls == 2u);
    CHECK(power_mgr_get_mode(&pm) == PM_ACTIVE);
    CHECK(power_mgr_get_last_wake_reason(&pm) == PM_WAKE_RTC_POLL);
    CHECK(pm.deep_sleep_total_ms == 2000u);
}

static void test_tmos_can_sleep_hook(void)
{
    power_mgr_t pm;
    mock_pm_t m;
    pm_hal_t hal = make_mock_hal(&m);
    pm_config_t cfg = power_mgr_default_config();

    cfg.enable_light_sleep = false;
    power_mgr_init(&pm, &cfg, &hal, 0u);

    /* PM_ACTIVE iken TMOS derin uyku yapmamali */
    CHECK(power_mgr_tmos_can_sleep(&pm) == false);

    /* IDLE_SCAN durumuna gecince ve bastirma yokken TMOS uyuyabilir */
    CHECK(power_mgr_step(&pm, 2500u) == PM_IDLE_SCAN);
    CHECK(power_mgr_tmos_can_sleep(&pm) == true);

    /* Herhangi bir bastirma biti (BLE_BUSY, USB_ACTIVE, RGB_ON, vb.) TMOS uykusunu engeller */
    power_mgr_set_inhibit(&pm, PM_INHIBIT_BLE_BUSY, true);
    CHECK(power_mgr_tmos_can_sleep(&pm) == false);
    power_mgr_set_inhibit(&pm, PM_INHIBIT_BLE_BUSY, false);
    CHECK(power_mgr_tmos_can_sleep(&pm) == true);

    power_mgr_set_inhibit(&pm, PM_INHIBIT_USB_ACTIVE, true);
    CHECK(power_mgr_tmos_can_sleep(&pm) == false);
    power_mgr_set_inhibit(&pm, PM_INHIBIT_USB_ACTIVE, false);
    CHECK(power_mgr_tmos_can_sleep(&pm) == true);

    /* enable_deep_sleep=false ise TMOS uykusu da kapali */
    pm.cfg.enable_deep_sleep = false;
    CHECK(power_mgr_tmos_can_sleep(&pm) == false);
}

static void test_tick_wraparound(void)
{
    power_mgr_t pm;
    mock_pm_t m;
    pm_hal_t hal = make_mock_hal(&m);
    pm_config_t cfg = power_mgr_default_config();

    /* 0xFFFFF800u (~2048 ms kala 32-bit tasma) */
    uint32_t t0 = 0xFFFFF800u;
    power_mgr_init(&pm, &cfg, &hal, t0);

    CHECK(power_mgr_step(&pm, t0 + 1999u) == PM_ACTIVE);
    CHECK(power_mgr_step(&pm, t0 + 2000u) == PM_LIGHT_SLEEP); /* 0xFFFFFD30 -> degil, 0xFFFFF800 + 0x7D0 = 0xFFFFFFD0 */
    CHECK(power_mgr_step(&pm, t0 + 4999u) == PM_LIGHT_SLEEP); /* 32-bit sarildi! */
    CHECK(m.deep_sleep_calls == 0u);
    CHECK(power_mgr_step(&pm, t0 + 5000u) == PM_ACTIVE);      /* 32-bit sarilmis halde deep sleep */
    CHECK(m.deep_sleep_calls == 1u);
}

static void test_rtc_poll_fast_resleep(void)
{
    power_mgr_t pm;
    mock_pm_t m;
    pm_hal_t hal = make_mock_hal(&m);
    pm_config_t cfg = power_mgr_default_config();

    cfg.rtc_poll_every_n = 1u;
    power_mgr_init(&pm, &cfg, &hal, 0u);

    /* 1. Derin uyku -> RTC_POLL ile uyanis: 1 tarama cercevesi icin PM_ACTIVE,
     *    last_activity_ms SIFIRLANMAZ, poll_pending kurulur, aktif hiz geri yuklenir */
    m.next_wake_reason = PM_WAKE_RTC_POLL;
    m.next_elapsed_ms  = 1000u;
    CHECK(power_mgr_step(&pm, 5000u) == PM_ACTIVE);
    CHECK(m.deep_sleep_calls == 1u);
    CHECK(pm.poll_pending == true);
    CHECK(pm.last_activity_ms == 0u);
    CHECK(power_mgr_get_mode(&pm) == PM_ACTIVE);
    CHECK(m.last_scan_hz == PM_DEFAULT_ACTIVE_SCAN_HZ);
    CHECK(power_mgr_tmos_can_sleep(&pm) == true);

    /* 2. Tus/aktivite yok -> sonraki adim dogrudan derin uykuya doner (light sleep yok) */
    CHECK(power_mgr_step(&pm, 5001u) == PM_ACTIVE);
    CHECK(m.deep_sleep_calls == 2u);
    CHECK(m.light_sleep_calls == 0u);
    CHECK(pm.poll_pending == true);

    /* 3. RTC_POLL'dan sonra tarama bir tus buldu -> note_activity: yeniden uyku YOK */
    power_mgr_note_activity(&pm, 5002u);
    CHECK(pm.poll_pending == false);
    CHECK(power_mgr_step(&pm, 5003u) == PM_ACTIVE);
    CHECK(m.deep_sleep_calls == 2u);
    CHECK(power_mgr_tmos_can_sleep(&pm) == false);

    /* 4. RTC_POLL -> KEY_PRESSED bastirmasi: PM_ACTIVE kalir, uyku yok, poll_pending temizlenir */
    CHECK(power_mgr_step(&pm, 5002u + 5000u) == PM_ACTIVE);
    CHECK(m.deep_sleep_calls == 3u);
    CHECK(pm.poll_pending == true);
    power_mgr_set_inhibit(&pm, PM_INHIBIT_KEY_PRESSED, true);
    CHECK(pm.poll_pending == false);
    CHECK(power_mgr_step(&pm, 10003u) == PM_ACTIVE);
    CHECK(m.deep_sleep_calls == 3u);
    CHECK(pm.last_activity_ms == 10003u);
    power_mgr_set_inhibit(&pm, PM_INHIBIT_KEY_PRESSED, false);

    /* 5. RTC_POLL -> bu arada USB takildi (USB_ACTIVE): derin uyku yok, bosta yoluna duser */
    CHECK(power_mgr_step(&pm, 10003u + 5000u) == PM_ACTIVE);
    CHECK(m.deep_sleep_calls == 4u);
    power_mgr_set_inhibit(&pm, PM_INHIBIT_USB_ACTIVE, true);
    CHECK(power_mgr_step(&pm, 15004u) == PM_LIGHT_SLEEP);
    CHECK(m.deep_sleep_calls == 4u);
    CHECK(pm.poll_pending == false);
    power_mgr_set_inhibit(&pm, PM_INHIBIT_USB_ACTIVE, false);

    /* 6. Gercek PB0 uyanisi poll_pending birakmaz ve bosta sayacini sifirlar */
    m.next_wake_reason = PM_WAKE_GPIO;
    CHECK(power_mgr_step(&pm, 15005u) == PM_ACTIVE);
    CHECK(m.deep_sleep_calls == 5u);
    CHECK(pm.poll_pending == false);
    CHECK(pm.last_activity_ms == 15005u);
    CHECK(power_mgr_step(&pm, 15006u) == PM_ACTIVE);
    CHECK(m.deep_sleep_calls == 5u);
}

static void test_has_wakeup_gpio_forces_rtc_poll(void)
{
    power_mgr_t pm;
    mock_pm_t m;
    pm_hal_t hal = make_mock_hal(&m);
    pm_config_t cfg = power_mgr_default_config();

    /* Varsayilan: PB0 uyandirir, RTC yalniz IWDG (n=0) */
    CHECK(cfg.has_wakeup_gpio == true);
    CHECK(cfg.rtc_poll_every_n == 0u);
    power_mgr_init(&pm, &cfg, &hal, 0u);
    CHECK(pm.cfg.rtc_poll_every_n == 0u);

    /* KTM'siz kart: n=0 verilse de en az 1'e zorlanir ve HAL'e 1 iletilir */
    cfg.has_wakeup_gpio  = false;
    cfg.rtc_poll_every_n = 0u;
    power_mgr_init(&pm, &cfg, &hal, 0u);
    CHECK(pm.cfg.rtc_poll_every_n == 1u);
    m.next_wake_reason = PM_WAKE_RTC_POLL;
    CHECK(power_mgr_step(&pm, 5000u) == PM_ACTIVE);
    CHECK(m.last_poll_every_n == 1u);
    CHECK(pm.poll_pending == true);

    /* Acikca verilen N korunur */
    cfg.rtc_poll_every_n = 4u;
    power_mgr_init(&pm, &cfg, &hal, 0u);
    CHECK(pm.cfg.rtc_poll_every_n == 4u);
}

int main(void)
{
    test_defaults_clamping_and_null_safety();
    test_mode_progression_and_wakeup();
    test_all_inhibit_flags_block_deep_sleep();
    test_high_rate_inhibit_restores_rate_from_idle();
    test_activity_resets_idle_and_restores_rate();
    test_rtc_watchdog_vs_poll_wake();
    test_tmos_can_sleep_hook();
    test_tick_wraparound();
    test_rtc_poll_fast_resleep();
    test_has_wakeup_gpio_forces_rtc_poll();

    if (g_failures != 0) {
        fprintf(stderr, "test_power_mgr: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_power_mgr: ALL PASSED\n");
    return 0;
}
