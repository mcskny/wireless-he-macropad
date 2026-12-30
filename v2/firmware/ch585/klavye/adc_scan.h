#ifndef KLAVYE_ADC_SCAN_H
#define KLAVYE_ADC_SCAN_H

#include <stdbool.h>
#include <stdint.h>
#include "hall_core.h"

/*
 * Adim 6: 12 Hall + VANA_SENSE + VBAT_SENSE donanim tarama (ADC Scan + DMA + TMR0)
 * ve tasinabilir kalibrasyon / gerilim donusum yardimcilari.
 *
 * ADC kazanci: PGA -6 dB (ADC_PGA_1_2, BUF acik), 12-bit (0..4095).
 * Kanal sirasi fiziksel 4x3 tus indeksine (0=MX3..11=MX10) gore dizilir;
 * indeks 12 = VANA_SENSE (A4), indeks 13 = VBAT_SENSE (A13).
 */

#define ADC_SCAN_KEY_COUNT      HALL_KEYS   /* 12 analog Hall tusu */
#define ADC_SCAN_IDX_VANA       12u
#define ADC_SCAN_IDX_VBAT       13u
#define ADC_SCAN_TOTAL_CH       14u

typedef struct {
    uint16_t key_raw[ADC_SCAN_KEY_COUNT]; /* Fiziksel 0..11 kalibreli 12-bit ADC (0..4095) */
    uint16_t vana_raw;                    /* A4 (PA14) kalibreli ADC */
    uint16_t vbat_raw;                    /* A13 (PA9) kalibreli ADC (UART1 modunda 0) */
    uint16_t vana_mv;                     /* VCC_ANALOG gerilimi (mV) */
    uint16_t vbat_mv;                     /* Pil gerilimi batt+ (mV) */
    uint32_t seq;                         /* Her tamamlanan taramada artan cerceve sayaci */
    uint32_t timestamp_us;                /* Tarama tamamlanma zamani (us) */
} adc_scan_frame_t;

/* --- Tasinabilir saf C hesaplama yardimcilari (host birim testleriyle dogrulanir) --- */

/* Fiziksel tus indeksine (0..11) karsilik gelen CH585 ADC kanal numarasini (0..13) dondurur. */
uint8_t adc_math_key_to_channel(unsigned key_idx);

/* 12-bit ham ADC ornegine ADC_DataCalib_Rough ofsetini uygular ve [0, 4095] araligina sikistirir. */
uint16_t adc_math_apply_rough_calib(uint16_t raw12, int16_t rough_offset);

/* PGA -6 dB (ADC_PGA_1_2) kalibreli 12-bit ADC degerini pin gerilimine (mV, >= 0) cevirir.
 * Formul: ((adc * 1050 + 512) / 1024) - 1050  (CH585DS1 Tablo 15-2, CH58x_adc.c). */
uint16_t adc_math_pga_m6db_to_mv(uint16_t adc_cal);

/* VANA_SENSE (R52=100k, R53=100k) kalibreli ADC -> VCC_ANALOG (mV). */
uint16_t adc_math_vana_mv(uint16_t vana_adc_cal);

/* VBAT_SENSE (R47=1M, R48=470k) kalibreli ADC -> batt+ (mV). */
uint16_t adc_math_vbat_mv(uint16_t vbat_adc_cal);

typedef struct {
    uint32_t acc[ADC_SCAN_TOTAL_CH];
    uint8_t  count;
    uint8_t  oversample; /* >= 1 */
} adc_oversample_t;

/* Asiri ornekleme (oversampling) durumunu ilklendirir (oversample < 1 ise 1'e sabitler). */
void adc_oversample_init(adc_oversample_t *os, uint8_t oversample);

/* Akumulatoru ve ornek sayacini sifirlar (oversample carpanini korur). */
void adc_oversample_reset(adc_oversample_t *os);

/* Bir ham 12-bit tarama ornegi ekler; oversample ornek doldugunda yuvarlanmis
 * ortalamayi out[0..ch_count-1] icine yazar, akumulatoru sifirlar ve true dondurur. */
bool adc_oversample_push(adc_oversample_t *os,
                         const uint16_t sample[],
                         uint8_t ch_count,
                         uint16_t out[]);

/* Ham 14 kanallik DMA tamponundan kalibreli adc_scan_frame_t uretir. */
void adc_math_build_frame(const uint16_t raw_dma[ADC_SCAN_TOTAL_CH],
                          int16_t rough_offset,
                          bool vbat_valid,
                          uint32_t seq,
                          uint32_t timestamp_us,
                          adc_scan_frame_t *out);

#ifndef HOST_TEST
/* --- CH585 donanim surucusu --- */

/* ADC'yi PGA -6 dB + BUF acik + 7*Tadc olarak baslatir, kaba ofset kalibrasyonu alir
 * ve 14 kanalli donanim tarama + DMA yapilandirmasini kurar.
 * Onkosul: VCC_ANALOG (PB16) acik ve oturmus olmalidir. */
int16_t adc_scan_init(void);

/* TMR0 periyodik tetikleyiciyi baslatir (rate_hz: or. 1000..8000 Hz). */
void adc_scan_start(uint32_t rate_hz);

/* Periyodik taramayi ve DMA kesmesini durdurur. */
void adc_scan_stop(void);

/* Yeni tarama cercevesi hazirsa atomik kopyalar ve true dondurur. */
bool adc_scan_fetch_latest(adc_scan_frame_t *out);
bool adc_scan_has_frame(void);

/* Son taramadan bu yana yeni cerceve beklenmeden tek bir anlik cerceve okur (bloklayici, zaman asimli). */
bool adc_scan_trigger_and_wait(adc_scan_frame_t *out, uint32_t timeout_us);

/* Kacirilan (onceki tarama bitmeden gelen) tetik sayisini dondurur (tani icin). */
uint32_t adc_scan_overrun_count(void);

/* Kalibrasyon ofsetini dondurur. */
int16_t adc_scan_get_rough_calib(void);
#endif /* !HOST_TEST */

#endif /* KLAVYE_ADC_SCAN_H */
