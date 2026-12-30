#ifndef DONGLE_CONFIG_H
#define DONGLE_CONFIG_H

/*
 * Macropad v2 USB Dongle — Derleme Zamani Yapilandirma (Adim 17 & 18)
 */

/* Sistem saati: X10 32 MHz HSE + PLL -> 62.4 MHz (RF + USB HS uyumlu) */
#ifndef DONGLE_SYSCLK_SEL
#define DONGLE_SYSCLK_SEL               CLK_SOURCE_HSE_PLL_62_4MHz
#endif

/* X10: CJ13-320001210A20 (32 MHz, 12 pF yuk; baslangic degeri — dogrulanmadi) */
#ifndef DONGLE_HSE_CAP
#define DONGLE_HSE_CAP                  HSECap_18p
#endif

/* Dahili DC-DC (L10 = 10 uH VSW <-> +1V3 mevcut) */
#ifndef DONGLE_DCDC_ENABLE
#define DONGLE_DCDC_ENABLE              1
#endif

/* Bagimsiz bekci (IWDG): 32 kHz LSI / 64 = 500 Hz; RLR=1000 -> ~2.0 sn */
#ifndef DONGLE_IWDG_ENABLE
#define DONGLE_IWDG_ENABLE              1
#endif
#define DONGLE_IWDG_PRESCALER           IWDG_PR_64
#define DONGLE_IWDG_RELOAD              1000u

/* USB HS acilista dogrudan baslatilir (J10 USB-C uzerinden surekli beslenir) */
#ifndef DONGLE_USB_HS_ENABLE
#define DONGLE_USB_HS_ENABLE            1
#endif
#ifndef DONGLE_USB_ALWAYS_ON
#define DONGLE_USB_ALWAYS_ON            1
#endif

/* Dongle donanim kimligi (Studio GET_INFO yanitinda hw_rev = 0xD2) */
#ifndef DONGLE_HW_REV_CODE
#define DONGLE_HW_REV_CODE              0xD2u
#endif

/* Dongle hedef rapor/tarama hizi (8 kHz RF + USB HS hazir) */
#ifndef DONGLE_SCAN_HZ
#define DONGLE_SCAN_HZ                  8000u
#endif

/* Dongle varsayilan Vendor telemetri akisi: RF köprüsü kurulana kadar kapali */
#ifndef DONGLE_USB_VENDOR_STREAM_DEFAULT
#define DONGLE_USB_VENDOR_STREAM_DEFAULT 0x00u /* USB_VSTREAM_OFF */
#endif
#ifndef DONGLE_TELEMETRY_PERIOD_MS
#define DONGLE_TELEMETRY_PERIOD_MS      100u
#endif

/* Ileriki entegrasyon kancalari (Adim 19/20 rf_dongle ve Adim 21 studio_bridge) */
#ifndef DONGLE_RF_ENABLE
#define DONGLE_RF_ENABLE                0
#endif
#ifndef DONGLE_STUDIO_BRIDGE_ENABLE
#define DONGLE_STUDIO_BRIDGE_ENABLE     0
#endif

#endif /* DONGLE_CONFIG_H */
