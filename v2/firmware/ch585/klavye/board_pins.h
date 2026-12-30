#ifndef KLAVYE_BOARD_PINS_H
#define KLAVYE_BOARD_PINS_H

#include <stdint.h>

/*
 * Macropad v2 Klavye Karti (U1 = CH585M QFN-48) — Rev 2.1 + KTM1301TA-ST3 Pin Haritasi
 *
 * Kaynak: v2/hardware/kicad_v2/macropad.kicad_pcb (Rev 2.1: PB4, PB7, Q6, R66, R67;
 *         KTM1301TA-ST3 dijital Hall, U15/U16 analog kanal sirasi)
 *
 * ONEMLI DONANIM NOTLARI:
 *  - U15 (MX3, sol-ust, DIG_KEY_0) -> ANA_KEY_1 -> PA5 / AIN1
 *  - U16 (MX2, orta-ust, DIG_KEY_1) -> ANA_KEY_0 -> PA4 / AIN0
 *  - Fiziksel satir-sirali (sol-ust -> sag-alt) tus indeksi 0..11 hem fiziksel
 *    4x3 izgara hem de DIG_KEY_0..11 ile birebir eslesir.
 *  - PA10/PA11 = X1 32.768 kHz LSE kristali (asla dijital GPIO yapma, UNIT_SYS_LSE kapatma!)
 *  - PB14/PB15 = RVSWD (TIO/TCK) — asla GPIO'ya cevirme!
 *  - PB10/PB11 = USB FS kapali kalmali (PB10 Neopixel, PB11 bos).
 *  - PB23 (RST, J4.5): CFG_RESET_EN=0 varsayilan oldugu icin bring-up'ta UART2_remap TXD2_ olarak kullanilabilir.
 */

/* --- Analog Giris (Port A) --- */
#define PIN_PA_ANA_KEY_0        (1u << 4)   /* PA4,  AIN0,  U16, MX2 (fiziksel tus 1) */
#define PIN_PA_ANA_KEY_1        (1u << 5)   /* PA5,  AIN1,  U15, MX3 (fiziksel tus 0) */
#define PIN_PA_ANA_KEY_2        (1u << 6)   /* PA6,  AIN10, U17, MX1 (fiziksel tus 2) */
#define PIN_PA_ANA_KEY_3        (1u << 0)   /* PA0,  AIN9,  U18, MX6 (fiziksel tus 3) */
#define PIN_PA_ANA_KEY_4        (1u << 1)   /* PA1,  AIN8,  U19, MX5 (fiziksel tus 4) */
#define PIN_PA_ANA_KEY_5        (1u << 2)   /* PA2,  AIN7,  U20, MX4 (fiziksel tus 5) */
#define PIN_PA_ANA_KEY_6        (1u << 3)   /* PA3,  AIN6,  U21, MX9 (fiziksel tus 6) */
#define PIN_PA_ANA_KEY_7        (1u << 15)  /* PA15, AIN5,  U22, MX8 (fiziksel tus 7) */
#define PIN_PA_ANA_KEY_8        (1u << 13)  /* PA13, AIN3,  U23, MX7 (fiziksel tus 8) */
#define PIN_PA_ANA_KEY_9        (1u << 12)  /* PA12, AIN2,  U24, MX12 (fiziksel tus 9) */
#define PIN_PA_ANA_KEY_10       (1u << 7)   /* PA7,  AIN11, U25, MX11 (fiziksel tus 10) */
#define PIN_PA_ANA_KEY_11       (1u << 8)   /* PA8,  AIN12, U26, MX10 (fiziksel tus 11; RXD1) */
#define PIN_PA_VANA_SENSE       (1u << 14)  /* PA14, AIN4,  R52/R53 100k/100k = VCC_ANALOG/2 */
#define PIN_PA_VBAT_SENSE       (1u << 9)   /* PA9,  AIN13, R47/R48 1M/470k; TXD1 */

#define PIN_PA_LSE_MASK         ((1u << 10) | (1u << 11)) /* PA10/PA11 = X1 32.768 kHz */

/* 12 analog tus pin maskesi */
#define PIN_PA_HALL_MASK        (PIN_PA_ANA_KEY_0 | PIN_PA_ANA_KEY_1 | PIN_PA_ANA_KEY_2 | \
                                 PIN_PA_ANA_KEY_3 | PIN_PA_ANA_KEY_4 | PIN_PA_ANA_KEY_5 | \
                                 PIN_PA_ANA_KEY_6 | PIN_PA_ANA_KEY_7 | PIN_PA_ANA_KEY_8 | \
                                 PIN_PA_ANA_KEY_9 | PIN_PA_ANA_KEY_10 | PIN_PA_ANA_KEY_11)

/* Tum 14 analog giris pini (PA10/PA11 LSE HARIC!) */
#define PIN_PA_ALL_ANALOG_MASK  (PIN_PA_HALL_MASK | PIN_PA_VANA_SENSE | PIN_PA_VBAT_SENSE)

/* --- ADC Kanal Numaralari (CH_EXTIN_0..13) --- */
#define ADC_CH_VANA_SENSE       4u   /* PA14 / AIN4  */
#define ADC_CH_VBAT_SENSE       13u  /* PA9  / AIN13 */

/*
 * Fiziksel 4x3 tus indeksinden (0=MX3 sol-ust .. 11=MX10 sag-alt)
 * CH585 ADC kanal numarasina (0..13) esleme:
 *   Tus 0  (MX3,  U15, DIG_KEY_0)  -> A1  (PA5)  <-- PCB'de U15=ANA_KEY_1!
 *   Tus 1  (MX2,  U16, DIG_KEY_1)  -> A0  (PA4)  <-- PCB'de U16=ANA_KEY_0!
 *   Tus 2  (MX1,  U17, DIG_KEY_2)  -> A10 (PA6)
 *   Tus 3  (MX6,  U18, DIG_KEY_3)  -> A9  (PA0)
 *   Tus 4  (MX5,  U19, DIG_KEY_4)  -> A8  (PA1)
 *   Tus 5  (MX4,  U20, DIG_KEY_5)  -> A7  (PA2)
 *   Tus 6  (MX9,  U21, DIG_KEY_6)  -> A6  (PA3)
 *   Tus 7  (MX8,  U22, DIG_KEY_7)  -> A5  (PA15)
 *   Tus 8  (MX7,  U23, DIG_KEY_8)  -> A3  (PA13)
 *   Tus 9  (MX12, U24, DIG_KEY_9)  -> A2  (PA12)
 *   Tus 10 (MX11, U25, DIG_KEY_10) -> A11 (PA7)
 *   Tus 11 (MX10, U26, DIG_KEY_11) -> A12 (PA8)
 */
#define BOARD_KEY_ADC_CHANNELS_INIT \
    { 1u, 0u, 10u, 9u, 8u, 7u, 6u, 5u, 3u, 2u, 11u, 12u }

/* --- Port B Pinleri --- */
#define PIN_PB_WAKEUP           (1u << 0)   /* PB0:  D1-D6 ortak anot, R38=100k PU, dusen kenar uyanma */
#define PIN_PB_ENC_A            (1u << 1)   /* PB1:  J3.2, RC filtreli */
#define PIN_PB_ENC_B            (1u << 2)   /* PB2:  J3.3, RC filtreli */
#define PIN_PB_SR_DATA          (1u << 3)   /* PB3:  U29.9 QH (74HC165 bit-bang giris) */
#define PIN_PB_DIG_EN_N         (1u << 4)   /* PB4:  Q6 AO3401A Gate (R67=100k PU; LOW=DIG_VCC ACIK) */
#define PIN_PB_SR_LATCH         (1u << 5)   /* PB5:  U29/U30.1 SH/~LD */
#define PIN_PB_SR_SCK           (1u << 6)   /* PB6:  U29/U30.2 CLK (bit-bang) */
#define PIN_PB_CHG_EN           (1u << 7)   /* PB7:  Z1.6 BQ25300 EN (R66=100k PD; HIGH=sarj KAPALI) */
#define PIN_PB_CHG_STAT         (1u << 8)   /* PB8:  D12 <- Z1.3 STAT (dahili PU SART; LOW=sarj oluyor) */
#define PIN_PB_VBUS_SENSE       (1u << 9)   /* PB9:  R49/R50 100k/100k (USB varken ~2.5V = HIGH) */
#define PIN_PB_NEOPIXEL         (1u << 10)  /* PB10: U34.2 -> R37 -> NEO1..12 (TMR1 remap; USBFS KAPALI) */
#define PIN_PB_UNUSED_UD_P      (1u << 11)  /* PB11: Bos (USB FS UD+) */
#define PIN_PB_USBHS_DM         (1u << 12)  /* PB12: U2D- (USB 2.0 HS) */
#define PIN_PB_USBHS_DP         (1u << 13)  /* PB13: U2D+ (USB 2.0 HS) */
#define PIN_PB_SWD_TIO          (1u << 14)  /* PB14: RVSWD veri (J4.3) — DOKUNMA */
#define PIN_PB_SWD_TCK          (1u << 15)  /* PB15: RVSWD saat (J4.4) — DOKUNMA */
#define PIN_PB_ANALOG_PWR_EN    (1u << 16)  /* PB16: U37 LP5907 EN (R6=100k PD; HIGH=VCC_ANALOG ACIK) */
#define PIN_PB_TPS_EN           (1u << 17)  /* PB17: U33 TPS61023 EN (R30=100k PD; HIGH=5V ACIK) */
#define PIN_PB_LED_D8           (1u << 18)  /* PB18: Katman LED 0 (D8, 1=YANIK) */
#define PIN_PB_LED_D9           (1u << 19)  /* PB19: Katman LED 1 (D9, 1=YANIK) */
#define PIN_PB_LED_D10          (1u << 20)  /* PB20: Katman LED 2 (D10, 1=YANIK) */
#define PIN_PB_LED_D11          (1u << 21)  /* PB21: Katman LED 3 (D11, 1=YANIK) */
#define PIN_PB_BOOT             (1u << 22)  /* PB22: SW1 BOOT (RXD2_) */
#define PIN_PB_RST_UART2_TX     (1u << 23)  /* PB23: SW3/J4.5 RST (CFG_RESET_EN=0 iken TXD2_) */

#define PIN_PB_LEDS_MASK        (PIN_PB_LED_D8 | PIN_PB_LED_D9 | PIN_PB_LED_D10 | PIN_PB_LED_D11)

/* Rev 2.2 aday pin eslemeleri (BOARD_REV >= 22 ile secilir; varsayilan Rev 2.1 korunur) */
#ifndef BOARD_REV
#define BOARD_REV               21
#endif
#if BOARD_REV >= 22
#define PIN_PB_ICHG_A           (1u << 4)   /* PB4:  BQ25300 ICHG kademe biti A (DIG_VCC sabit acik) */
#define PIN_PB_ICHG_B           (1u << 11)  /* PB11: BQ25300 ICHG kademe biti B (USB FS kapali) */
#define PIN_PB_MUX_SEL          (1u << 21)  /* PB21: CC / VANA_SENSE analog anahtar secimi */
#define PIN_PB_LEDS_CPX_MASK    (PIN_PB_LED_D8 | PIN_PB_LED_D9 | PIN_PB_LED_D10) /* PB18..20 charlieplex */
#endif

/* --- Gerilim Bolucu Sabitleri (PCB dogrulamali) --- */
/* VANA_SENSE: R52=100k, R53=100k -> VANA = Vpin * 2 */
#define BOARD_VANA_DIV_NUM      2u
#define BOARD_VANA_DIV_DEN      1u

/* VBAT_SENSE: R47=1000k, R48=470k -> VBAT = Vpin * 1470 / 470 */
#define BOARD_VBAT_DIV_NUM      1470u
#define BOARD_VBAT_DIV_DEN      470u

/* CH585 VINTA referansi tipik 1050 mV (1.035..1.065 V, datasheet Tablo 22-2) */
#define BOARD_ADC_VREF_MV       1050

#endif /* KLAVYE_BOARD_PINS_H */
