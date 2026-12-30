#ifndef KLAVYE_ENCODER_H
#define KLAVYE_ENCODER_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Adim 10: Kuadratur enkoder (PB1 = ENC_A, PB2 = ENC_B) + ENC_BTN / LAYER_BTN debounce.
 *
 * ab kodlamasi: ab = (A << 1) | B.   CW (+1) Gray dizisi: 11 -> 01 -> 00 -> 10 -> 11.
 * Gecersiz sicramalar (00<->11, 01<->10) ve ayni durum 0 sayilir (yoksayilir).
 * Not: A/B hatlari RC filtreli (J3.2/J3.3); en az ~1 kHz yoklama onerilir.
 */

#ifndef BOARD_BTN_DEBOUNCE_MS
#define BOARD_BTN_DEBOUNCE_MS     20u   /* board_config.h'ye eklenmedikce varsayilan */
#endif
#ifndef BOARD_BTN_LONG_PRESS_MS
#define BOARD_BTN_LONG_PRESS_MS   800u
#endif
#ifndef BOARD_ENC_STEPS_PER_DETENT
#define BOARD_ENC_STEPS_PER_DETENT 4u   /* doğrulanmadı: J3 enkoder modeline gore 1/2/4 */
#endif

/* --- Kuadratur cozucu --- */
typedef struct {
    uint8_t prev_ab;           /* son gecerli A/B durumu (0..3) */
    uint8_t steps_per_detent;  /* 1..4 */
    int8_t  sub_steps;         /* detent icinde biriken ceyrek-adim (|x| < steps_per_detent) */
    int16_t delta;             /* henuz tuketilmemis detent sayisi (doygunluk korumali) */
    uint32_t invalid_count;    /* gecersiz sicrama sayaci (teshis) */
} encoder_t;

/* Saf gecis tablosu: +1 (CW), -1 (CCW), 0 (degisim yok / gecersiz). prev_ab, cur_ab: 0..3 */
int8_t encoder_step_ab(uint8_t prev_ab, uint8_t cur_ab);

/* steps_per_detent 1..4 disindaysa 4'e (varsayilan) sabitlenir; initial_ab baslangic durumu. */
void encoder_init(encoder_t *e, uint8_t steps_per_detent, uint8_t initial_ab);

/* steps_per_detent'i degistirir (1..4 disi yoksayilir); biriken ceyrek-adimlari sifirlar. */
void encoder_set_steps_per_detent(encoder_t *e, uint8_t steps_per_detent);

/* Yeni ab ornegini isler (her yoklamada cagir). */
void encoder_update(encoder_t *e, uint8_t cur_ab);

/* Biriken detent farkini (CW pozitif) dondurur ve sifirlar. */
int16_t encoder_consume_delta(encoder_t *e);

/* --- Buton debounce --- */
typedef struct {
    uint32_t debounce_ms;
    uint32_t long_ms;
    uint32_t change_ms;     /* ham durumun son degistigi an */
    uint32_t press_ms;      /* kararli basma ani */
    bool     raw;           /* son ham ornek */
    bool     stable;        /* debounce edilmis durum (true = basili) */
    bool     long_fired;    /* bu basista uzun basma bildirildi mi */
    /* Her update'te yeniden hesaplanan tek-seferlik olaylar: */
    bool     just_pressed;
    bool     just_released;
    bool     long_press;
    /* Kalici durum: */
    bool     held;          /* debounce edilmis basili durum (== stable) */
} btn_debounce_t;

/* debounce_ms/long_ms 0 ise varsayilan (20 / 800 ms) kullanilir. Baslangic durumu: serbest. */
void btn_debounce_init(btn_debounce_t *b, uint32_t debounce_ms, uint32_t long_ms);

/* pressed_raw: ham fiziksel durum (true = basili); now_ms: 32-bit sarilabilir ms sayaci. */
void btn_debounce_update(btn_debounce_t *b, bool pressed_raw, uint32_t now_ms);

#ifndef HOST_TEST
/* PB1/PB2 giris + dahili pull-up (harici PU varligi doğrulanmadı). */
void encoder_gpio_init(void);

/* PB1/PB2'yi okuyup ab = (A<<1)|B dondurur. */
uint8_t encoder_read_ab_hw(void);
#endif

#endif /* KLAVYE_ENCODER_H */
