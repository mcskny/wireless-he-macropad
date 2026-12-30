#ifndef DONGLE_BOOT_H
#define DONGLE_BOOT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t  chip_id;
    uint8_t  reset_reason;
    uint32_t sysclk_hz;
    bool     lsi_active;     /* true: 32 kHz LSI secildi (dongle'da LSE yok) */
    bool     dcdc_enabled;
    bool     iwdg_enabled;
} dongle_boot_info_t;

typedef enum {
    DONGLE_STATE_UNCONFIGURED = 0, /* USB henuz SET_CONFIGURATION almadi */
    DONGLE_STATE_DISCONNECTED,     /* USB hazir, 2.4 GHz klavye bagi yok */
    DONGLE_STATE_PAIRING,          /* 2.4 GHz eslestirme modunda */
    DONGLE_STATE_CONNECTED         /* USB hazir + klavye bagli */
} dongle_conn_state_t;

/*
 * Dongle acilis dizisi (Adim 17):
 *  1. Dahili DC-DC (L10 10 uH)
 *  2. 32 MHz HSE + PLL sistem saati (62.4 MHz)
 *  3. Guvenli GPIO (bos pinler PD, PB8 cikis LOW, SWD korunur, USB FS kapali)
 *  4. 32 kHz LSI secimi (dongle'da harici LSE kristali YOK)
 *  5. 1 ms SysTick zamanlayici
 *  6. Bagimsiz bekci (IWDG ~2 sn)
 */
void dongle_boot_init(dongle_boot_info_t *info);

/* Bekciyi besler (IWDG aciksa). */
void dongle_watchdog_feed(void);

/* Acilistan beri gecen sure (milisaniye). */
uint32_t dongle_time_ms(void);

/* Acilistan beri gecen sure (mikrosaniye, 32-bit sarilabilir). */
uint32_t dongle_time_us(void);

/* RF_8K=1: CH58x_BLEInit()/HAL_Init() sonrasi SysTick'i serbest 32-bit sayaca sabitler ve
 * ms/us muhasebesini senkronlar. RF_8K=0'da no-op. */
void dongle_boot_systick_resync(void);

/* Durum LED'i D20 (PB8): true = YANIK, false = SONUK. */
void dongle_led_set(bool on);

/*
 * Saf C99 LED durum deseni motoru (host birim testlerinde dogrudan test edilir):
 *  - DONGLE_STATE_UNCONFIGURED : 100 ms YANIK / 900 ms SONUK (kisa darbe)
 *  - DONGLE_STATE_DISCONNECTED : 500 ms YANIK / 500 ms SONUK (yavas yanip sonme)
 *  - DONGLE_STATE_PAIRING      : 125 ms YANIK / 125 ms SONUK (hizli yanip sonme)
 *  - DONGLE_STATE_CONNECTED    : sabit YANIK (true)
 */
bool dongle_led_pattern_step(dongle_conn_state_t state, uint32_t now_ms);

#endif /* DONGLE_BOOT_H */
