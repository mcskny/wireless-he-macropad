#ifndef DONGLE_PINS_H
#define DONGLE_PINS_H

#include <stdint.h>

/*
 * Macropad v2 USB Dongle (U40 = CH585M QFN-48) Pin Haritasi
 *
 * Kaynak: v2/hardware/kicad_v2/macropad.kicad_pcb ve dongle.kicad_sch
 *
 * KRITIK DONANIM NOTLARI:
 *  - USB HS (PB12=U2D-, PB13=U2D+): J10 USB-C -> U41 (USBLC6-2SC6) -> U40.
 *  - USB FS (PB10/PB11): KESINLIKLE KAPALI kalmali (RB_PIN_USB_EN | RB_UDP_PU_EN = 0).
 *  - 32.768 kHz LSE YOK: Dongle PCB'de harici 32 kHz kristal yoktur!
 *    PA10/PA11 bostur; ASLA Clk32K_LSE secilmez ve PA10/PA11 LSE yapilmaz!
 *  - UART ISP YEDEGI YOK: PA8/PA9 test pedine cikmaz. CFG_RESET_EN kesinlikle
 *    acilmaz, PB14/PB15 (RVSWD) asla GPIO yapilmaz, uyku moduna girilmez.
 *  - Durum LED'i D20: PB8 -> R83 (1 kOhm) -> D20 anot (1 = YANIK, 0 = SONUK).
 */

/* --- Port A: Tum PA0..PA15 pinleri dongle'da bostur (PA10/PA11 dahil) --- */
#define DONGLE_PA_UNUSED_MASK   0xFFFFu

/* --- Port B: Kullanilan ve korunan pinler --- */
#define DONGLE_PIN_PB_LED       (1u << 8)   /* PB8:  R83 (1 kOhm) -> D20 (1=YANIK) */
#define DONGLE_PIN_PB_USBFS_DM  (1u << 10)  /* PB10: Bos (USB FS UD- kapali) */
#define DONGLE_PIN_PB_USBFS_DP  (1u << 11)  /* PB11: Bos (USB FS UD+ kapali) */
#define DONGLE_PIN_PB_USBHS_DM  (1u << 12)  /* PB12: U2D- (USB 2.0 HS D-) */
#define DONGLE_PIN_PB_USBHS_DP  (1u << 13)  /* PB13: U2D+ (USB 2.0 HS D+) */
#define DONGLE_PIN_PB_SWD_TIO   (1u << 14)  /* PB14: TP3 RVSWD veri — DOKUNMA */
#define DONGLE_PIN_PB_SWD_TCK   (1u << 15)  /* PB15: TP4 RVSWD saat — DOKUNMA */
#define DONGLE_PIN_PB_BOOT      (1u << 22)  /* PB22: TP6 BOOT — DOKUNMA */
#define DONGLE_PIN_PB_RST       (1u << 23)  /* PB23: TP5 RST + C85 — DOKUNMA */

/* Port B bos pinleri (PB0..7, PB9, PB10..11, PB16..21): yuzmemesi icin PD */
#define DONGLE_PB_UNUSED_MASK   (0x00FFu | (1u << 9) | \
                                 DONGLE_PIN_PB_USBFS_DM | DONGLE_PIN_PB_USBFS_DP | \
                                 (0x3Fu << 16))

#endif /* DONGLE_PINS_H */
