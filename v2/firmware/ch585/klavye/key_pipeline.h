#ifndef KLAVYE_KEY_PIPELINE_H
#define KLAVYE_KEY_PIPELINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hall_core.h"
#include "hid_nkro.h"
#include "adc_scan.h"

/*
 * Adim 7: Tus isleme boru hatti (ADC -> [istege bagli EMA] -> hall_core -> HID NKRO raporu).
 * Tamamen tasinabilir C99'dur; hem CH585 hem host birim testlerinde ayni kod calisir.
 */

typedef struct {
    hall_core core;
    uint8_t   profile[HALL_PROFILE_SIZE];
    uint8_t   active_layer;
    uint8_t   ema_shift;                      /* 0=ham, 1=1/2, 2=1/4, 3=1/8 */
    bool      ema_primed;
    uint32_t  ema_acc[HALL_KEYS];             /* Q-fixed EMA biriktirici */
    uint16_t  filtered_adc[HALL_KEYS];
    hall_report report;
    uint8_t   hid_keyboard[PROTO_HID_KEYBOARD_SIZE];
    uint8_t   hid_consumer[PROTO_HID_CONSUMER_SIZE];
    uint8_t   hid_gamepad[PROTO_HID_GAMEPAD_SIZE];
    uint16_t  active_mask;                    /* Bit 0..11: fiziksel tus aktif durumu */
    uint16_t  phys_rest[HALL_KEYS];
    uint16_t  phys_pressed[HALL_KEYS];
    uint16_t  phys_mask;                      /* Bit 0..11: katmandan bagimsiz fiziksel tus durumu */
    bool      report_changed;                 /* Son adimda HID raporu degisti mi */
} key_pipeline_t;

/*
 * Varsayilan bring-up profilini olusturur ve katman 0'i yukler:
 *   Katman 0: Tus 0..11 -> HID usage 0x04..0x0F ('a'..'l'),
 *             released = rest_adc, pressed = clamp(rest_adc + press_delta, 0, 4095),
 *             act = act_pct, hyst = hyst_pct.
 */
bool key_pipeline_init_default(key_pipeline_t *kp,
                               uint16_t rest_adc,
                               int16_t press_delta,
                               uint8_t act_pct,
                               uint8_t hyst_pct,
                               uint8_t ema_shift);

/* Ozel 768 baytlik profili dogrular ve belirtilen katmani yukler. */
bool key_pipeline_load_profile(key_pipeline_t *kp,
                               const uint8_t profile[HALL_PROFILE_SIZE],
                               unsigned layer);

/* Aktif katmani degistirir (0..3). */
bool key_pipeline_set_layer(key_pipeline_t *kp, unsigned layer);

/*
 * Acilista tuslar serbestken okunan ham ADC degerlerinden her tusun
 * dinlenme tabanini (released) gunceller ve pressed = clamp(rest + press_delta).
 * Basariliysa aktif katmani yeniden yukler.
 */
bool key_pipeline_calibrate_rest(key_pipeline_t *kp,
                                 const uint16_t rest_adc[HALL_KEYS],
                                 int16_t press_delta);

/*
 * 12 kanallik kalibreli ADC ornegini isler:
 *   ADC -> (opsiyonel EMA) -> hall_core_update -> hall_core_report -> hid_nkro_pack_*
 * Donus: HID klavye, consumer veya gamepad raporunda degisiklik olduysa true.
 */
bool key_pipeline_step(key_pipeline_t *kp,
                       const uint16_t adc[HALL_KEYS],
                       uint32_t now_us);

/*
 * Seri port telemetri satiri uretir (float/printf yok, minimal yigin).
 * Bicim:
 *   T=<ms> VANA=<mv> VBAT=<mv> USB=<0|1> CHG=<0|1> MASK=<4hex> ADC=<k0>,...,<k11> POS=<p0>,...,<p11>\r\n
 * Donus: yazilan bayt sayisi (sonlandirici '\0' haric).
 */
size_t key_pipeline_format_telemetry(const key_pipeline_t *kp,
                                     const adc_scan_frame_t *frame,
                                     uint32_t time_ms,
                                     bool vbus_present,
                                     bool charging,
                                     char *buf,
                                     size_t buf_cap);

#endif /* KLAVYE_KEY_PIPELINE_H */
