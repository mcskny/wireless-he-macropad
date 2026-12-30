#ifndef KLAVYE_POWER_MGR_H
#define KLAVYE_POWER_MGR_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Adim 9: CH585 Uyku ve Dusuk Guc Yonetimi (Saf C99 durum makinesi + CH585 HAL).
 *
 * Modlar:
 *   PM_ACTIVE      : Tam tarama hizi (1..8 kHz veya 16 kHz ADC), USB/RF/BLE aktif olabilir.
 *   PM_IDLE_SCAN   : Kisa bosta kalma (idle_timeout_ms) -> dusuk frekansli tarama /
 *                    LowPower_Idle() hazirligi (LP5907 acik kalir).
 *   PM_LIGHT_SLEEP : LowPower_Idle() (CPU WFI bekler, cevre birimleri calisir).
 *   PM_DEEP_SLEEP  : LowPower_Sleep() (RAM32K + RAM96K + EXTEND korunur, LP5907 kapali,
 *                    ADC/TMR0 kapali, DIG_VCC [PB4=LOW] ACIK KALIR, PB0 WAKEUP +
 *                    periyodik RTC [<= 1000 ms, IWDG besleme] ile uyanir).
 *
 * Zorunlu donanim degismezleri (Rev 2.1 + KTM1301TA):
 *   1. DIG_VCC (PB4=LOW) KESINLIKLE acik kalir (KTM1301TA PB0'i uyandirir).
 *   2. Derin uyku girisinde TPS_EN=0 ve PB10=LOW guvenceye alinir.
 *   3. CHG_EN (PB7) VBUS=0 iken asla HIGH yapilmaz; uyku suresince sarj kisiti gecici
 *      kaldirilir (PB7 Hi-Z, pwr_rails uzerinden), cikista eski politika geri yuklenir.
 *   Rev 2.2 (BOARD_REV >= 22): PB4 (ICHG_A) ve PB21 (MUX_SEL) bu modulce DOKUNULMAZ.
 *   4. PA10/PA11 (X1 32.768 kHz LSE) ve PB14/PB15 (SWD) asla degistirilmez.
 *   5. IWDG ~2.0 s (RLR=1000 @ 500 Hz) oldugu icin RTC uyanma araligi en fazla
 *      PM_RTC_WAKE_MAX_MS (1000 ms) ile sinirlanir.
 */

/* --- Guc modlari --- */
typedef enum {
    PM_ACTIVE = 0,
    PM_IDLE_SCAN,
    PM_LIGHT_SLEEP,
    PM_DEEP_SLEEP
} pm_mode_t;

/* --- Derin uyku uyanma nedenleri --- */
typedef enum {
    PM_WAKE_NONE = 0,
    PM_WAKE_GPIO,           /* PB0 (WAKEUP) dusen kenar / LOW (KTM1301TA tus basimi) */
    PM_WAKE_RTC_WATCHDOG,   /* Periyodik RTC yalniz IWDG besleme icin uyandirdi (PB0 HIGH) */
    PM_WAKE_RTC_POLL,       /* Periyodik RTC tarama/kontrol (or. 1. kart KTM'siz senaryo) */
    PM_WAKE_OTHER           /* Baska bir kesme uyandirdi */
} pm_wake_reason_t;

/* --- Bastirma (Inhibit) bayraklari --- */
#define PM_INHIBIT_USB_ACTIVE       (1u << 0) /* USB takili/yapilandirilmis -> derin uyku & LP5907 kapama YASAK */
#define PM_INHIBIT_HIGH_RATE_SCAN   (1u << 1) /* >2 kHz / 16 kHz tarama -> derin uyku YASAK (yalniz IDLE/ACTIVE) */
#define PM_INHIBIT_KEY_PRESSED      (1u << 2) /* Fiziksel/dijital tus basili -> PM_ACTIVE kalinmali */
#define PM_INHIBIT_RGB_ON           (1u << 3) /* 5V RGB efekti acik -> derin uyku YASAK */
#define PM_INHIBIT_RF_PAIRING       (1u << 4) /* RF/BLE eslestirme penceresi acik -> derin uyku YASAK */
#define PM_INHIBIT_BLE_BUSY         (1u << 5) /* BLE aktif transfer/yayin mesgul -> derin uyku YASAK */

#define PM_INHIBIT_ALL_MASK         (PM_INHIBIT_USB_ACTIVE |     \
                                     PM_INHIBIT_HIGH_RATE_SCAN | \
                                     PM_INHIBIT_KEY_PRESSED |    \
                                     PM_INHIBIT_RGB_ON |         \
                                     PM_INHIBIT_RF_PAIRING |     \
                                     PM_INHIBIT_BLE_BUSY)

/* RTC uyanma araligi guvenlik sinirlari (IWDG ~2.0 s oldugu icin ust sinir 1000 ms) */
#define PM_RTC_WAKE_MIN_MS          50u
#define PM_RTC_WAKE_MAX_MS          1000u
#define PM_RTC_WAKE_DEFAULT_MS      1000u

/* Varsayilan zaman asimlari (board_config.h ile uyumlu) */
#define PM_DEFAULT_IDLE_TIMEOUT_MS  2000u
#define PM_DEFAULT_DEEP_TIMEOUT_MS  5000u
#define PM_DEFAULT_ACTIVE_SCAN_HZ   1000u
#define PM_DEFAULT_IDLE_SCAN_HZ     250u

typedef struct {
    uint32_t idle_timeout_ms;        /* PM_ACTIVE -> PM_IDLE_SCAN bekleme suresi (ms) */
    uint32_t deep_sleep_timeout_ms;  /* PM_DEEP_SLEEP bekleme suresi (ms, >= idle_timeout_ms) */
    uint32_t rtc_wake_ms;            /* Derin uykuda RTC uyanma periyodu (ms, [50..1000] kirpilir) */
    uint32_t active_scan_hz;         /* Aktif mod ADC tarama hizi (Hz, 0 = degistirme) */
    uint32_t idle_scan_hz;           /* IDLE_SCAN dusuk hiz (Hz, 0 = degistirme) */
    uint16_t rtc_poll_every_n;       /* 0: yalniz PB0 uyandirir (RTC=sadece IWDG); 1: her RTC'de tam uyan; N: her N. RTC'de tam uyan */
    bool     enable_light_sleep;     /* true: IDLE_SCAN icinde LowPower_Idle() cagir */
    bool     enable_deep_sleep;      /* true: PM_DEEP_SLEEP etkin */
    bool     keep_sleeping_on_wdog_rtc; /* true: RTC yalniz IWDG icin uyandirirsa LP5907 acmadan uykuya don */
    bool     has_wakeup_gpio;        /* true (varsayilan): PB0 WAKEUP (KTM1301TA) uyandirir.
                                      * false: KTM'siz kart -> rtc_poll_every_n en az 1'e zorlanir. */
} pm_config_t;

typedef struct {
    void *ctx;
    /* Tarama hizini degistirir (opsiyonel, NULL olabilir). */
    void (*set_scan_rate_hz)(uint32_t rate_hz, void *ctx);
    /* PM_LIGHT_SLEEP: LowPower_Idle() (CPU WFI). Opsiyonel. */
    void (*enter_light_sleep)(void *ctx);
    /* PM_DEEP_SLEEP: donanim derin uyku giris/cikis sekansi. Opsiyonel.
     * elapsed_ms_out: uykuda gecen tahmini sure (ms) yazilabilir (NULL olabilir). */
    pm_wake_reason_t (*enter_deep_sleep)(uint32_t rtc_wake_ms,
                                         bool stay_asleep_on_rtc_wdog,
                                         uint16_t rtc_poll_every_n,
                                         uint32_t *elapsed_ms_out,
                                         void *ctx);
    /* IWDG besleme geri cagrisi (opsiyonel). */
    void (*feed_watchdog)(void *ctx);
} pm_hal_t;

typedef struct {
    pm_config_t      cfg;
    pm_hal_t         hal;
    pm_mode_t        mode;
    uint32_t         inhibit_mask;
    uint32_t         last_activity_ms;
    uint32_t         current_scan_hz;
    uint32_t         light_sleep_count;
    uint32_t         deep_sleep_count;
    uint32_t         deep_sleep_total_ms;
    pm_wake_reason_t last_wake_reason;
    bool             poll_pending;   /* RTC_POLL uyanisi: 1 tarama cercevesi verildi; aktivite yoksa
                                      * sonraki power_mgr_step() dogrudan PM_DEEP_SLEEP'e doner. */
    bool             initialized;
} power_mgr_t;

/* --- Saf C99 durum makinesi API'si --- */

/* Varsayilan guvenli yapilandirma dondurur. */
pm_config_t power_mgr_default_config(void);

/* RTC uyanma periyodunu IWDG guvenlik araligina ([50..1000] ms) kirpar (0 -> 1000 ms). */
uint32_t power_mgr_clamp_rtc_wake_ms(uint32_t req_ms);

/* Guc yoneticisini baslatir (cfg==NULL ise varsayilan kullanilir; hal==NULL olabilir). */
void power_mgr_init(power_mgr_t *pm, const pm_config_t *cfg, const pm_hal_t *hal, uint32_t now_ms);

/* Kullanici/donanim aktivitesi bildirir; modu PM_ACTIVE'e ceker ve zaman asimini sifirlar. */
void power_mgr_note_activity(power_mgr_t *pm, uint32_t now_ms);

/* Bastirma bayraklarini (mask) ayarlar veya temizler. */
void power_mgr_set_inhibit(power_mgr_t *pm, uint32_t mask, bool enable);

/* Guncel bastirma maskesini dondurur. */
uint32_t power_mgr_get_inhibit(const power_mgr_t *pm);

/* Guncel guc modunu dondurur. */
pm_mode_t power_mgr_get_mode(const power_mgr_t *pm);

/* Son derin uyku uyanma nedenini dondurur. */
pm_wake_reason_t power_mgr_get_last_wake_reason(const power_mgr_t *pm);

/* Durum makinesini bir adim ilerletir; uygunsa enter_light_sleep / enter_deep_sleep cagirir. */
pm_mode_t power_mgr_step(power_mgr_t *pm, uint32_t now_ms);

/* TMOS (BLE=1, HAL_SLEEP=TRUE) icin uyku izni kancasi:
 * yalniz enable_deep_sleep==true, tum bastirma bitleri 0 ve mod PM_ACTIVE disindaysa true doner. */
bool power_mgr_tmos_can_sleep(const power_mgr_t *pm);

#ifndef HOST_TEST
#include "pwr_rails.h"

/* CH585 donanim HAL baglami */
typedef struct {
    pwr_rails_t *pwr;            /* Guc rayi yoneticisi (LP5907, TPS61023, PB10, DIG_VCC) */
    uint32_t     resume_scan_hz; /* Derin uykudan donuste kurulacak ADC hizi (0 -> BOARD_ADC_SCAN_HZ).
                                  * Cagiran cfg.active_scan_hz ile doldurur; hw_set_scan_rate_hz bunu
                                  * DEGISTIRMEZ (idle_scan_hz'e dusunce bozulmaz). */
    uint16_t     last_vbat_mv;   /* TPS guvenli kapatma cagrisina iletilen son pil olcumu */
} power_mgr_ch585_ctx_t;

/* CH585 donanim HAL tablosunu doldurur (hal->ctx = hw_ctx). */
void power_mgr_ch585_get_hal(pm_hal_t *hal, power_mgr_ch585_ctx_t *hw_ctx);

/* Merkezi ISR dagiticisi (BLE/HAL/RTC.c veya ozel GPIOB ISR) kullanilirsa cagrilacak kancalar. */
void power_mgr_on_rtc_irq(void);
void power_mgr_on_gpiob_wakeup_irq(void);
#endif /* !HOST_TEST */

#endif /* KLAVYE_POWER_MGR_H */
