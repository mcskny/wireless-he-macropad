#ifndef KLAVYE_RGB_SK6812_H
#define KLAVYE_RGB_SK6812_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "pwr_rails.h"

/*
 * Adim 11: 12x SK6812MINI (WS2812B uyumlu GRB 24-bit) RGB surucusu.
 *
 * Donanim:
 *  - Veri pini : PB10 (PIN_PB_NEOPIXEL), TMR1 remap (RB_PIN_TMR1) + tekil DMA.
 *  - USB FS    : PB10/PB11 kesinlikle kapali kalir (RB_PIN_USB_EN asla acilmaz).
 *  - LSE koruma: PA10/PA11 (X1 32.768 kHz) korunur; RB_PIN_TMR1 daima TMR1 cikisi
 *                kapaliyken acilir/kapatilir, PA10'a asla cikis verilmez.
 *  - 5V besleme: U33 TPS61023 (PB17 TPS_EN) uzerinden pwr_rails_set_boost_5v() ile
 *                yonetilir. Kapatma sirasi degismezi:
 *                  1) DMA bekle/iptal + TMR1 kapat
 *                  2) PB10 = LOW zorla + RB_PIN_TMR1 kapat
 *                  3) pwr_rails_set_boost_5v(pwr, false, ...) -> PB17 TPS_EN = LOW
 *
 * Tasinabilirlik:
 *  - Efekt motoru, GRB DMA kodlayici, parlaklik/sarj politikasi ve guc guvenligi
 *    saf C99'dur; host birim testlerinde (HOST_TEST) birebir dogrulanir.
 */

#define RGB_LED_COUNT                       12u
#define RGB_BITS_PER_LED                    24u
#define RGB_RESET_WORDS                     80u   /* 80 * 1.25 us = 100 us LOW (>= 80 us latch; FIFO'daki ~8 sozcuk dusulse bile ~90 us) */
#define RGB_DMA_WORDS                       ((RGB_LED_COUNT * RGB_BITS_PER_LED) + RGB_RESET_WORDS) /* 368 (1472 B) */

/* Iki kare arasi en az bu kadar kesintisiz LOW (us); sim/src/ws2812.rs kilit esigi 80 us */
#define RGB_LATCH_GAP_US                    85u

/* RGB acma/kesme pil esikleri (mV): tek yerde histerezis; batt_policy.h BATT_RGB_ON/OFF_MV ile ayni */
#define RGB_VBAT_ON_MV_DEFAULT              3200u
#define RGB_VBAT_OFF_MV_DEFAULT             3100u
#define RGB_LAYER_COUNT                     4u

#define RGB_SYSCLK_DEFAULT_HZ               62400000u
#define RGB_BITRATE_HZ                      800000u

/* TPS61023 5V cikis oturma beklemesi (us) — kart uzerinde osiloskopla dogrulanmadi */
#define RGB_BOOST_SETTLE_US_DEFAULT         500u

/* Varsayilan yenileme periyodu (~30 Hz) */
#define RGB_FRAME_PERIOD_MS_DEFAULT         33u

/* SK6812MINI tahmini akim sabitleri — kart uzerinde olculmedi (dogrulanmadi) */
#define RGB_EST_QUIESCENT_MA_PER_LED        1u    /* dogrulanmadi: 5V acikken ~1 mA/LED bosta akim */
#define RGB_EST_CHANNEL_MAX_MA              12u   /* dogrulanmadi: kanal basi tam parlaklik ~12 mA (beyaz ~36 mA/LED) */
#define RGB_EST_BOOST_EFF_PCT               85u   /* dogrulanmadi: TPS61023 yaklasik verim %85 */

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} rgb_color_t;

typedef struct {
    uint32_t period; /* TMR1 CNT_END (62.4 MHz'de 78 -> 1250 ns) */
    uint32_t t0h;    /* '0' biti yuksek suresi (62.4 MHz'de 22 -> ~352 ns) */
    uint32_t t1h;    /* '1' biti yuksek suresi (62.4 MHz'de 37 -> ~593 ns) */
} rgb_timing_t;

typedef enum {
    RGB_MODE_OFF = 0,
    RGB_MODE_STATIC,
    RGB_MODE_BREATHING,
    RGB_MODE_LAYER_COLOR,
    RGB_MODE_REACTIVE,
    RGB_MODE_WAVE,
    RGB_MODE_RAINBOW,
    RGB_MODE_SWEEP,
    RGB_MODE_SNAKE,
    RGB_MODE_STARLIGHT
} rgb_mode_t;

#define RGB_EFFECT_FLAG_COLORFUL   (1u << 0)
#define RGB_EFFECT_FLAG_SWEEP_TURN (1u << 1)

typedef struct {
    rgb_mode_t  mode;
    bool        power_enable;
    uint8_t     brightness;                 /* Kullanici parlakligi 0..255 */
    uint8_t     max_brightness_charging;    /* Sarj sirasinda tavan (varsayilan 64) */
    uint8_t     active_layer;               /* 0..3 */
    uint8_t     effect_flags;               /* RGB_EFFECT_FLAG_* */
    uint8_t     speed_pct;                  /* 0=varsayilan, 1..100 Studio hiz yuzdesi */
    uint16_t    breath_period_ms;           /* Nefes dongu suresi (ms) */
    uint16_t    reactive_decay_ms;          /* Tus birakilinca sonme suresi (ms) */
    rgb_color_t static_color;
    rgb_color_t layer_colors[RGB_LAYER_COUNT];
    rgb_color_t reactive_base;
    rgb_color_t reactive_hit;
    uint16_t    reactive_rem_ms[RGB_LED_COUNT];
    uint16_t    reactive_hue[RGB_LED_COUNT];
    uint16_t    prev_key_mask;
    uint32_t    reactive_hit_seq;
    uint32_t    last_render_ms;
    bool        last_render_valid;
    rgb_color_t frame[RGB_LED_COUNT];
} rgb_engine_t;

typedef struct {
    void (*init_pin_low)(void);
    bool (*start_dma)(const uint32_t *words, size_t count, rgb_timing_t timing);
    bool (*is_busy)(void);
    void (*stop_and_force_low)(void);
    void (*delay_us)(uint32_t us);
    /* Opsiyonel (NULL olabilir): kareler arasi >= RGB_LATCH_GAP_US LOW garantisi icin.
     * now_us: monoton mikrosaniye sayaci (32-bit sarar); last_end_us: son aktarimin (veya
     * zorla durdurmanin) bitis zamani — TMR1 kesmesinde kaydedilir. */
    uint32_t (*now_us)(void);
    uint32_t (*last_end_us)(void);
} rgb_sk6812_hal_t;

typedef struct {
    rgb_engine_t     engine;
    rgb_color_t      host_frame[RGB_LED_COUNT];
    bool             host_frame_active;
    bool             host_frame_lit;
    rgb_color_t      status_overlay[RGB_LED_COUNT];
    bool             status_overlay_active;
    bool             status_overlay_lit;
    bool             status_overlay_dirty;
    rgb_timing_t     timing;
    rgb_sk6812_hal_t hal;
    pwr_rails_t     *pwr;
    uint16_t         min_vbat_mv;      /* ACMA esigi (varsayilan 3200 mV) */
    uint16_t         min_vbat_off_mv;  /* KESME esigi (varsayilan 3100 mV); boost_active iken gecerli */
    bool             use_battery_override;     /* true ise battery_allowed_override kullanilir */
    bool             battery_allowed_override; /* batt_policy.rgb_allowed (histerezis tek yerde) */
    uint32_t         boost_settle_us;
    uint32_t         frame_period_ms;
    uint32_t         last_tx_ms;
    uint8_t          last_eff_brightness;
    bool             has_tx;
    bool             boost_active;
    bool             dirty;
    uint32_t         frames_sent;
    uint32_t         frames_skipped_busy;
    uint32_t         latch_waits;      /* latch boslugu icin beklenen kare sayisi */
    uint32_t         dma_words[RGB_DMA_WORDS]; /* 4-bayt hizali DMA cikis tamponu */
} rgb_sk6812_t;

/* --- Saf C99 zamanlama, parlaklik, kodlama ve efekt katmani --- */

/* Sistem saatine gore 800 kHz SK6812/WS2812 TMR1 sayac degerlerini hesaplar.
 * Hedef: T0H ~352 ns, T1H ~600 ns (SK6812 T1H tipik 600 ns; 800 ns degil).
 * 62.4 MHz'de tam olarak period=78, t0h=22 (~353 ns), t1h=37 (~593 ns) uretir. */
rgb_timing_t rgb_calc_timing(uint32_t sysclk_hz);

/* Sarj sirasinda parlaklik tavanini uygular (0 verilirse sarjda RGB kapanir). */
uint8_t rgb_effective_brightness(uint8_t user_brightness,
                                 bool charging,
                                 uint8_t max_charging_brightness);

/* 12 LED'i GRB (MSB once) sirasiyla 368 adet 32-bit PWM duty sozcugune kodlar.
 * Parlaklik olcekleme: (val * brightness + 127) / 255; sona RGB_RESET_WORDS (80) adet 0 reset sozcugu eklenir.
 * Basariliysa RGB_DMA_WORDS (368), tampon kucukse veya arguman gecersizse 0 doner. */
size_t rgb_encode_dma_words(const rgb_color_t leds[RGB_LED_COUNT],
                            uint8_t brightness,
                            uint32_t t0h,
                            uint32_t t1h,
                            uint32_t *out_words,
                            size_t max_words);

/* Efekt motorunu guvenli varsayilanlarla baslatir (power_enable=false, RGB_MODE_OFF). */
void rgb_engine_init(rgb_engine_t *eng);

void rgb_engine_set_mode(rgb_engine_t *eng, rgb_mode_t mode);
void rgb_engine_set_power(rgb_engine_t *eng, bool enable);
void rgb_engine_set_brightness(rgb_engine_t *eng, uint8_t brightness);
void rgb_engine_set_max_charging_brightness(rgb_engine_t *eng, uint8_t max_brightness);
void rgb_engine_set_static_color(rgb_engine_t *eng, rgb_color_t color);
void rgb_engine_set_layer(rgb_engine_t *eng, uint8_t layer);
void rgb_engine_set_layer_color(rgb_engine_t *eng, uint8_t layer, rgb_color_t color);
void rgb_engine_set_breath_period(rgb_engine_t *eng, uint16_t period_ms);
uint16_t rgb_speed_to_period_ms(uint8_t speed_pct);
void rgb_engine_set_effect_flags(rgb_engine_t *eng, uint8_t flags);
void rgb_engine_set_speed(rgb_engine_t *eng, uint8_t speed_pct);
void rgb_engine_set_reactive_colors(rgb_engine_t *eng,
                                    rgb_color_t base,
                                    rgb_color_t hit,
                                    uint16_t decay_ms);

/* Guncel zaman (ms) ve 12 tusluk basili maskesine (bit 0..11) gore eng->frame'i uretir. */
void rgb_engine_render(rgb_engine_t *eng, uint32_t now_ms, uint16_t key_mask);

/* 5V rayi uzerindeki yaklasik akimi (mA) tahmin eder — dogrulanmadi (kart olcumu gerekli). */
uint16_t rgb_estimate_current_ma(const rgb_color_t leds[RGB_LED_COUNT],
                                 uint8_t effective_brightness,
                                 bool boost_on);

/* TPS61023 girisindeki (pil tarafi) yaklasik akimi (mA) tahmin eder — dogrulanmadi. */
uint16_t rgb_estimate_vbat_current_ma(uint16_t rail_5v_ma, uint16_t vbat_mv);

/* --- Donanim + TPS61023 guc politikasi surucu katmani --- */

/* Surucuyu baslatir; PB10=LOW ve 5V boost KAPALI guvenli durumunu uygular. */
void rgb_sk6812_init(rgb_sk6812_t *drv,
                     pwr_rails_t *pwr,
                     const rgb_sk6812_hal_t *hal,
                     uint32_t sysclk_hz);

/* Pil esikleri: on_mv acma, off_mv kesme (off_mv <= on_mv olmali, aksi halde off=on). */
void rgb_sk6812_set_vbat_thresholds(rgb_sk6812_t *drv, uint16_t on_mv, uint16_t off_mv);

/* Harici politikanin (batt_policy.rgb_allowed) kararini kullan. Ilk cagri override'i acar.
 * Acil donanim siniri (min_vbat_off_mv) override'dan bagimsiz korunur. */
void rgb_sk6812_set_battery_allowed(rgb_sk6812_t *drv, bool allowed);

void rgb_sk6812_set_host_frame(rgb_sk6812_t *drv, const uint8_t *rgb);
void rgb_sk6812_set_status_overlay(rgb_sk6812_t *drv, bool active, const rgb_color_t leds[RGB_LED_COUNT]);
void rgb_sk6812_set_mode(rgb_sk6812_t *drv, rgb_mode_t mode);
void rgb_sk6812_set_power(rgb_sk6812_t *drv, bool enable);
void rgb_sk6812_set_brightness(rgb_sk6812_t *drv, uint8_t brightness);
void rgb_sk6812_set_max_charging_brightness(rgb_sk6812_t *drv, uint8_t max_brightness);
void rgb_sk6812_set_static_color(rgb_sk6812_t *drv, rgb_color_t color);
void rgb_sk6812_set_layer(rgb_sk6812_t *drv, uint8_t layer);
void rgb_sk6812_set_layer_color(rgb_sk6812_t *drv, uint8_t layer, rgb_color_t color);
void rgb_sk6812_set_breath_period(rgb_sk6812_t *drv, uint16_t period_ms);
void rgb_sk6812_set_effect_flags(rgb_sk6812_t *drv, uint8_t flags);
void rgb_sk6812_set_speed(rgb_sk6812_t *drv, uint8_t speed_pct);
void rgb_sk6812_set_reactive_colors(rgb_sk6812_t *drv,
                                    rgb_color_t base,
                                    rgb_color_t hit,
                                    uint16_t decay_ms);

/* Zorunlu kapatma sirasi: DMA durdur -> PB10=LOW -> pwr_rails_set_boost_5v(false). */
void rgb_sk6812_power_off(rgb_sk6812_t *drv, uint16_t vbat_mv);

/*
 * Ana dongu servis fonksiyonu:
 *  - Guc/pil/sarj politikasini uygular (histerezis: acik iken vbat < min_vbat_off_mv,
 *    kapali iken vbat < min_vbat_mv veya OFF -> guvenli kapatma).
 *  - TPS61023 yeni acildiysa oturma suresini (varsayilan 500 us, dogrulanmadi) bekler.
 *  - Efekt motorunu ilerletir ve DMA mesgul degilse yeni kareyi baslatir.
 * Donus: bu cagrida yeni bir DMA karesi baslatildiysa true.
 */
bool rgb_sk6812_update(rgb_sk6812_t *drv,
                       uint32_t now_ms,
                       uint16_t key_mask,
                       uint16_t vbat_mv,
                       bool charging);

bool rgb_sk6812_is_busy(const rgb_sk6812_t *drv);
bool rgb_sk6812_is_boost_active(const rgb_sk6812_t *drv);
uint16_t rgb_sk6812_current_estimate_ma(const rgb_sk6812_t *drv, bool charging);

#ifndef HOST_TEST
/* CH585M TMR1 + DMA + PB10 donanim HAL tablosunu dondurur. */
const rgb_sk6812_hal_t *rgb_sk6812_ch585_hal(void);
#endif

#endif /* KLAVYE_RGB_SK6812_H */
