#ifndef KLAVYE_CONFIG_H
#define KLAVYE_CONFIG_H

/*
 * Macropad v2 Klavye - BLE / HAL yapilandirmasi (Adim 13)
 *
 * TEK KAYNAK KURALI (24.11 opus duzeltmesi):
 *   BLE/HAL/MCU.c, RTC.c, SLEEP.c kendi dizinlerindeki HAL.h -> "CONFIG.h"
 *   uzerinden SDK'nin BLE/HAL/include/CONFIG.h dosyasini gorur (GCC, tirnakli
 *   #include'da once ekleyen dosyanin dizinine bakar). Bu dosya yalniz klavye/
 *   altindaki ble_hid.c ve rf_kbd.c tarafindan gorulur. Onceki surumde burada
 *   farkli degerler (BLE_SNV_ADDR 0x7E00, BLE_SNV_NUM 2, BLE_BUFF_MAX_LEN 64,
 *   CENTRAL 0 ...) tanimliydi; bunlar MCU.c'ye HIC ulasmiyordu (CH58x_BLEInit
 *   SDK varsayilanlariyla calisiyordu) ve MEM_BUF boyutu gibi ortak sabitlerde
 *   sessiz uyumsuzluk riski vardi. Simdi SDK CONFIG.h dogrudan eklenir; tum
 *   ayar degisiklikleri yalniz Makefile -D bayraklariyla (her iki tarafa da
 *   ulasir) yapilmalidir. Asagidaki #error denetimleri zorunlu kurallari korur.
 *
 * Zorunlu kurallar:
 *   - CLK_OSC32K = 0      : Harici X1 32.768 kHz LSE (PA10/PA11).
 *   - DCDC_ENABLE = TRUE  : Dahili DC-DC (L4 10 uH).
 *   - HAL_SLEEP = FALSE   : Uyku power_mgr'de; TMOS idleCB ile LowPower_Sleep'e girmez.
 *   - TEM_SAMPLE = FALSE  : HAL_GetInterTempValue() ADC'yi yeniden yapilandirir;
 *                           adc_scan (ADC Scan + DMA + TMR0) ile cakisir.
 *   - HAL_KEY/HAL_LED = FALSE : SDK KEY.c/LED.c pinleri bizim kartta baska islevde.
 *   - BLE_SNV_ADDR        : DataFlash ofset 0x7000 (fiziksel 0x77000) — proje
 *                           haritasi (common/flash_cfg.h, IAP_TASARIM.md) ile ayni;
 *                           flash_cfg 0x0000..0x1FFF ve IAP 0x6000..0x6FFF ile cakismaz.
 */

#ifndef HOST_TEST

/* Bu dosyanin dizinine (klavye/) gore SDK CONFIG.h (koruma: __CONFIG_H) */
#include "../sdk/EVT/EXAM/BLE/HAL/include/CONFIG.h"

#if (CLK_OSC32K != 0)
#error "klavye: CLK_OSC32K=0 (harici X1 LSE) zorunlu"
#endif

#if (HAL_SLEEP != FALSE)
#error "klavye: HAL_SLEEP=FALSE zorunlu (uyku power_mgr'de)"
#endif

#if (TEM_SAMPLE != FALSE)
#error "klavye: TEM_SAMPLE=FALSE zorunlu (adc_scan ADC/TMR0 ile cakisir; Makefile BLE=1 -D bayragi eksik?)"
#endif

#if (DCDC_ENABLE != TRUE)
#error "klavye: DCDC_ENABLE=TRUE zorunlu"
#endif

#if (HAL_KEY != FALSE) || (HAL_LED != FALSE)
#error "klavye: SDK HAL_KEY/HAL_LED kapali olmali (pin cakismasi)"
#endif

#if (BLE_SNV == TRUE)
#if ((BLE_SNV_ADDR) != 0x7000)
#error "klavye: BLE_SNV_ADDR DataFlash 0x7000 (fiziksel 0x77000) olmali (flash_cfg/IAP haritasi)"
#endif
#if (((BLE_SNV_ADDR) + (BLE_SNV_BLOCK) * (BLE_SNV_NUM)) > 0x8000)
#error "klavye: BLE_SNV alani DataFlash sonunu (0x8000) asiyor"
#endif
#endif

#if (BLE_MEMHEAP_SIZE < (1024 * 6))
#error "klavye: BLE_MEMHEAP_SIZE en az 6 KB (MCU.c < 4 KB'de kilitlenir; SDK onerisi 6 KB)"
#endif

/* 16 B NKRO bildirimi + 3 B ATT basligi = 19 B <= ATT_MTU 23 -> LL 27 B yeter */
#if (BLE_BUFF_MAX_LEN < 27)
#error "klavye: BLE_BUFF_MAX_LEN >= 27 olmali"
#endif

#endif /* !HOST_TEST */

#endif /* KLAVYE_CONFIG_H */
