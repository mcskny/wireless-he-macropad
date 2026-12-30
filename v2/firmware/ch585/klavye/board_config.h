#ifndef KLAVYE_BOARD_CONFIG_H
#define KLAVYE_BOARD_CONFIG_H

/*
 * Macropad v2 Klavye — Derleme Zamani Yapilandirma (Dalga 1-2: Adim 4-7, 14)
 */

/* Sistem saati: CH585 SDK varsayilani 62.4 MHz HSE-PLL (BLE + USBHS uyumlu).
 * Ileride 78 MHz denenmek istenirse CLK_SOURCE_HSE_PLL_78MHz / 78000000 secilebilir. */
#ifndef BOARD_SYSCLK_SEL
#define BOARD_SYSCLK_SEL            CLK_SOURCE_HSE_PLL_62_4MHz
#endif

#ifndef BOARD_HSE_CAP
#define BOARD_HSE_CAP               HSECap_18p
#endif

#ifndef BOARD_LSE_CAP
#define BOARD_LSE_CAP               LSECap_12p
#endif

/* Dahili DC-DC (L4 = 10 uH mevcut) */
#ifndef BOARD_DCDC_ENABLE
#define BOARD_DCDC_ENABLE           1
#endif

/* Bagimsiz bekci (IWDG): 32 kHz / 64 = 500 Hz; RLR=1000 -> ~2.0 sn zaman asimi */
#ifndef BOARD_IWDG_ENABLE
#define BOARD_IWDG_ENABLE           1
#endif
#define BOARD_IWDG_PRESCALER        IWDG_PR_64
#define BOARD_IWDG_RELOAD           1000u

/*
 * Seri cikti (telemetri / bring-up log) secimi:
 *   0 = Kapali
 *   1 = UART1 (PA9 TXD1 — yalnizca C56/U26 DNP erken bring-up icin; VBAT ADC13 devre disi kalir)
 *   2 = UART2 remap (PB23 TXD2_ = J4 pin 5 RST, CFG_RESET_EN=0 iken hicbir pinle cakismaz) [VARSAYILAN]
 */
#ifndef BOARD_UART_PORT
#define BOARD_UART_PORT             2
#endif

#ifndef BOARD_UART_BAUD
#define BOARD_UART_BAUD             115200u
#endif

/* ADC tarama cikis hizi (Hz) ve 2x asiri ornekleme:
 * 16 kHz ham ADC taramasi (62.5 us) -> 2 ornek ortalamasi -> 8 kHz cikis. */
#ifndef BOARD_ADC_SCAN_HZ
#define BOARD_ADC_SCAN_HZ           8000u
#endif

#ifndef BOARD_ADC_OVERSAMPLE
#define BOARD_ADC_OVERSAMPLE        2u
#endif

/* ADC saat bolucu (HSE=32MHz iken): SampleFreq_4_or_2 = 4 MHz (dusuk gurultu, 14 kanal = 70 us)
 *                                   SampleFreq_8_or_4 = 8 MHz (hizli, 14 kanal = 35 us) */
#ifndef BOARD_ADC_CLK_DIV
#define BOARD_ADC_CLK_DIV           SampleFreq_8_or_4
#endif

/* Seri porttan telemetri yazdirma araligi (ms) */
#ifndef BOARD_TELEMETRY_PERIOD_MS
#define BOARD_TELEMETRY_PERIOD_MS   100u
#endif

/* Guc rayi guvenlik esikleri */
#define PWR_ANALOG_SETTLE_US        2000u   /* LP5907 + 2.3 uF + DRV5055A4 oturma (dogrulanmadi, muhafazakar) */
#define PWR_VBAT_BOOST_MIN_MV       3200u   /* 5V TPS61023 boost izni icin asgari pil gerilimi */

/* EMA gurultu filtresi kaydirma miktari (0 = filtre yok / ham, 2 = 1/4 agirlik) */
#ifndef BOARD_ADC_EMA_SHIFT
#define BOARD_ADC_EMA_SHIFT         0u
#endif

/* Varsayilan bring-up profili (DRV5055A4 @ 3.3V, PGA -6 dB: dinlenme ~1.65V -> ~2633) */
#define BOARD_DEFAULT_REST_ADC      2633u
#define BOARD_DEFAULT_PRESS_DELTA   900     /* +900 sayim (~0.92V artis); miknatis kutbuna gore isaret degisebilir */
#define BOARD_DEFAULT_ACT_PCT       50u
#define BOARD_DEFAULT_HYST_PCT      5u

/* --- Adim 14: USB HS kablolu bilesik HID --- */
#ifndef BOARD_USB_HS_ENABLE
#define BOARD_USB_HS_ENABLE         1
#endif

/* 0 = VBUS_SENSE (PB9) varligina gore otomatik ac/kapat (pilde ~15-20 mA tasarruf).
 * 1 = VBUS_SENSE'ten bagimsiz acilista hemen USBHS'yi baslat (erken bring-up yedegi). */
#ifndef BOARD_USB_ALWAYS_ON
#define BOARD_USB_ALWAYS_ON         0
#endif

/* Varsayilan Vendor HID telemetri modu (USB_VSTREAM_TEXT = seri telemetri satirinin birebir kopyasi).
 * Host/Studio CMD_STREAM_CFG ile BIN (0x01), TEXT (0x02), BOTH (0x03) veya OFF (0x00) secebilir. */
#ifndef BOARD_USB_VENDOR_STREAM_DEFAULT
#define BOARD_USB_VENDOR_STREAM_DEFAULT 0x02u /* USB_VSTREAM_TEXT */
#endif

/* 1 = USB yapilandirildiginda bloklayici 115200 baud UART telemetrisini duraklat
 *     (13 ms UART bloklamasi 1-8 kHz USB HID yolunu bogmasin; telemetri Vendor HID'den akar).
 * 0 = USB aktifken dahi UART2 telemetrisini periyodik olarak surdur (erken bring-up icin). */
#ifndef BOARD_SERIAL_PAUSE_ON_USB
#define BOARD_SERIAL_PAUSE_ON_USB   1
#endif

/* VBUS hot-plug kararlik suresi (ms): mekanik tak-cikar sicramasinda USB PHY'yi korur */
#ifndef BOARD_USB_VBUS_DEBOUNCE_MS
#define BOARD_USB_VBUS_DEBOUNCE_MS  30u
#endif

/* Donanim revizyonu secimi (21 = Rev 2.1 varsayilan, 22 = Rev 2.2) */
#ifndef BOARD_REV
#define BOARD_REV                   21
#endif

/* Donanim revizyonu kimligi (Studio GET_INFO yaniti: 0x21 = Rev 2.1, 0x22 = Rev 2.2) */
#ifndef BOARD_HW_REV_CODE
#if BOARD_REV >= 22
#define BOARD_HW_REV_CODE           0x22u
#else
#define BOARD_HW_REV_CODE           0x21u
#endif
#endif

/* --- Adim 8 & 10: 74HC165 buton debounce ve kuadratur enkoder --- */
#ifndef BOARD_BTN_DEBOUNCE_MS
#define BOARD_BTN_DEBOUNCE_MS       20u
#endif
#ifndef BOARD_BTN_LONG_PRESS_MS
#define BOARD_BTN_LONG_PRESS_MS     800u
#endif
#ifndef BOARD_ENC_STEPS_PER_DETENT
#define BOARD_ENC_STEPS_PER_DETENT  4u
#endif

/* --- Adim 9, 11, 15, 16: Uyku, RGB ve Pil/Flaş varsayilanlari --- */
#ifndef BOARD_SLEEP_IDLE_MS
#define BOARD_SLEEP_IDLE_MS         2000u
#endif
#ifndef BOARD_SLEEP_DEEP_MS
#define BOARD_SLEEP_DEEP_MS         5000u
#endif
#ifndef BOARD_RGB_MAX_BRIGHTNESS_CHARGING
#define BOARD_RGB_MAX_BRIGHTNESS_CHARGING 64u
#endif
#ifndef BOARD_RF_ENABLE
#define BOARD_RF_ENABLE             0
#endif
#ifndef BOARD_BLE_ENABLE
#define BOARD_BLE_ENABLE            0
#endif

#endif /* KLAVYE_BOARD_CONFIG_H */
