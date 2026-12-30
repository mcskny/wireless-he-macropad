#ifndef KLAVYE_SYS_BOOT_H
#define KLAVYE_SYS_BOOT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t  chip_id;
    uint8_t  reset_reason;   /* SYS_ResetStaTypeDef */
    uint32_t sysclk_hz;
    bool     lse_ready;      /* true: harici X1 32.768 kHz secildi; false: LSI yedeginde */
    bool     dcdc_enabled;
    bool     iwdg_enabled;
} sys_boot_info_t;

/*
 * Adim 4: Acilis dizisi.
 *  1. Dahili DC-DC (L4 10 uH)
 *  2. 32 MHz HSE + PLL sistem saati
 *  3. 32.768 kHz LSE (X1) baslatma (zaman asimli guvenli gecis; asla UNIT_SYS_LSE kapatilmaz)
 *  4. Tum pinlerin Rev 2.1 + KTM1301TA guvenli ilk durumu (SWD ve X1 korunur, USB FS kapali)
 *  5. SysTick tabanli serbest kosan mikrosaniye / milisaniye sayaci
 *  6. Bagimsiz bekci (IWDG) baslatma
 */
void sys_boot_init(sys_boot_info_t *info);

/* Bekciyi besler (IWDG aciksa). */
void sys_watchdog_feed(void);

/* Acilistan beri gecen sure (mikrosaniye, 32-bit sarilabilir). */
uint32_t sys_time_us(void);

/* Acilistan beri gecen sure (milisaniye). */
uint32_t sys_time_ms(void);

/* Derin uyku (SysTick durdu) donusunde RTC farki kadar ms sayacini ileri alir. */
void sys_time_advance_ms(uint32_t delta_ms);

/* RF_8K=1: CH58x_BLEInit()/HAL_Init() sirasinda SysTick->CNTL sifirlanirken ISR'lardan gelen
 * sys_time_us()/sys_time_ms() cagrilarinin sayaci sarmasini onler. RF_8K=0'da no-op. */
void sys_boot_systick_pause(void);

/* RF_8K=1: CH58x_BLEInit()/HAL_Init() sonrasi SysTick'i serbest 32-bit sayaca sabitler ve
 * ms/us muhasebesini senkronlar. RF_8K=0'da no-op. */
void sys_boot_systick_resync(void);

/* Katman / durum LED'lerini (D8..D11 = PB18..PB21, bit 0..3) ayarlar. */
void sys_status_leds_set(uint8_t mask4);

/* Durum LED maskesinden belirtilen bitleri tersler. */
void sys_status_leds_toggle(uint8_t mask4);

#endif /* KLAVYE_SYS_BOOT_H */
