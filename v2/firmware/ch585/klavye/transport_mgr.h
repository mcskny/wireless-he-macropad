#ifndef KLAVYE_TRANSPORT_MGR_H
#define KLAVYE_TRANSPORT_MGR_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Adim 13: Guvenli Tasima Modu Secici (USB HS <-> 2.4 GHz RF <-> BLE HID)
 *
 * Saf C99; donanim bagimliligi yoktur. CH585 firmware'i ve host birim testleri
 * ayni kodu calistirir.
 *
 * Guvenli Mod Degisimi Kurallari:
 *   1. Aktif tasiyici degistiginde eski tasiyiciya once bos rapor (tum tuslar
 *      serbest) gonderim sinyali verilir (`flush_release_prev` + `hal.flush_release`).
 *   2. 2.4G <-> BLE radyo gecisinde `radio_stop()` (RFRole_Stop) ardindan
 *      `radio_switch_mode(RFIP_MODE_BLE | RFIP_MODE_RF_FAST)` sirasi zorunludur.
 *   3. Gecis sonrasinda kisa oturma penceresi (`switch_guard_ms`) ve gecis aninda
 *      basili tus varsa tum tuslar birakilana kadar rapor bastirmasi uygulanir
 *      (ghost-key / takili tus korumasi).
 */

/* Kullanici / kalici kayit tasima modu secimi */
typedef enum {
    TRANSPORT_MODE_AUTO  = 0, /* VBUS varsa USB, yoksa kayitli kablosuz tercih (2.4G / BLE) */
    TRANSPORT_MODE_USB   = 1, /* Yalniz USB (VBUS yoksa NONE) */
    TRANSPORT_MODE_RF24G = 2, /* Zorunlu 2.4 GHz RF (VBUS sarj sirasinda dahi RF) */
    TRANSPORT_MODE_BLE   = 3  /* Zorunlu BLE HID (VBUS sarj sirasinda dahi BLE) */
} transport_mode_t;

/* AUTO modunda VBUS yokken kullanilacak kablosuz tercih */
typedef enum {
    TRANSPORT_WIRELESS_RF24G = 0,
    TRANSPORT_WIRELESS_BLE   = 1
} transport_wireless_pref_t;

/* O an aktif olan fiziksel tasiyici */
typedef enum {
    TRANSPORT_ACTIVE_NONE  = 0,
    TRANSPORT_ACTIVE_USB   = 1,
    TRANSPORT_ACTIVE_RF24G = 2,
    TRANSPORT_ACTIVE_BLE   = 3
} transport_active_t;

/* wchrf.h RFIP_MODE_* degerleriyle birebir uyumlu radyo kipi */
typedef enum {
    TRANSPORT_RADIO_MODE_BLE      = 0, /* RFIP_MODE_BLE */
    TRANSPORT_RADIO_MODE_RF_BASIC = 1, /* RFIP_MODE_RF_BASIC */
    TRANSPORT_RADIO_MODE_RF_FAST  = 2  /* RFIP_MODE_RF_FAST */
} transport_radio_mode_t;

/* Varsayilan zamanlama sabitleri */
#define TRANSPORT_DEFAULT_VBUS_DEBOUNCE_MS   30u
#define TRANSPORT_DEFAULT_SWITCH_GUARD_MS    50u
#define TRANSPORT_DEFAULT_START_RETRY_MS     1000u
#define TRANSPORT_BATTERY_UNKNOWN            255u

/* Yapilandirma */
typedef struct {
    transport_mode_t          initial_mode;
    transport_wireless_pref_t initial_wireless_pref;
    uint32_t                  vbus_debounce_ms; /* 0 = anlik */
    uint32_t                  switch_guard_ms;  /* Gecis sonrasi ghost-key koruma suresi (ms) */
} transport_mgr_config_t;

/* Alt suruculerle etkilesim HAL geri cagrilari (tum fonksiyonlar NULL olabilir) */
typedef struct {
    /* Eski tasiyici kapatilmadan hemen once tum tuslari serbest birakan bos rapor gonderir. */
    void (*flush_release)(transport_active_t carrier, void *ctx);

    bool (*usb_start)(void *ctx);
    void (*usb_stop)(void *ctx);

    bool (*rf24g_start)(void *ctx);
    void (*rf24g_stop)(void *ctx);

    bool (*ble_start)(void *ctx);
    void (*ble_stop)(void *ctx);

    /* wchrf.h RFRole_Stop() ve RFRole_SwitchMode() sarmalayicilari */
    bool (*radio_stop)(void *ctx);
    bool (*radio_switch_mode)(transport_radio_mode_t mode, void *ctx);

    void *ctx;
} transport_mgr_hal_t;

/* Her dongude transport_mgr_step()'e verilen sistem girdileri */
typedef struct {
    uint32_t now_ms;
    bool     vbus_present;   /* Ham veya on-filtreli VBUS varligi (PB9) */
    bool     batt_critical;  /* Kritik pil korumasi (VBUS=0 ve VBAT < 3050 mV -> radyoyu kapat) */
    uint8_t  battery_pct;    /* 0..100 veya 255 (TRANSPORT_BATTERY_UNKNOWN) */
    uint16_t keys_held_mask; /* O an basili fiziksel/mantiksal tus maskesi (ghost-key korumasi) */
} transport_inputs_t;

/* transport_mgr_step() ciktisi */
typedef struct {
    transport_active_t active;             /* Guncel aktif tasiyici */
    transport_active_t prev_active;        /* Gecis olduysa onceki tasiyici */
    bool               switched;           /* Bu adimda aktif tasiyici degisti */
    bool               flush_release_prev; /* Eski tasiyiciya bos rapor sinyali uretildi */
    bool               suppress_reports;   /* Ghost-key korumasi / NONE nedeniyle rapor bastir */
    bool               battery_changed;    /* Gecerli pil yuzdesi degisti (BLE BAS/RF guncelle) */
} transport_step_result_t;

/* Durum makinesi baglami */
typedef struct {
    transport_mgr_config_t    cfg;
    transport_mgr_hal_t       hal;
    transport_mode_t          mode;
    transport_wireless_pref_t wireless_pref;
    transport_active_t        active;
    bool                      initialized;

    /* VBUS kararlik filtresi */
    bool                      vbus_primed;
    bool                      vbus_raw_prev;
    bool                      vbus_stable;
    uint32_t                  vbus_change_ms;

    /* Radyo kipi izleme */
    bool                      radio_mode_valid;
    transport_radio_mode_t    radio_mode;

    /* Ghost-key / basili kalma korumasi */
    bool                      guard_active;
    bool                      wait_all_released;
    uint32_t                  switch_time_ms;

    /* Tasiyici baslatma yeniden deneme (backoff) izleme */
    bool                      start_retry_pending;
    transport_active_t        last_failed_target;
    uint32_t                  start_retry_ms;

    /* Pil yuzde izleme */
    uint8_t                   last_battery_pct;

    /* Tani sayaclari */
    uint32_t                  switch_count;
    uint32_t                  flush_count;
} transport_mgr_t;

/* Varsayilan yapilandirmayi doldurur (AUTO, RF24G tercih, 30 ms VBUS, 50 ms guard). */
void transport_mgr_default_config(transport_mgr_config_t *cfg);

/* Tasima yoneticisini baslatir (henuz donanim baslatmaz; ilk step() ile devreye girer). */
bool transport_mgr_init(transport_mgr_t *tm,
                        const transport_mgr_config_t *cfg,
                        const transport_mgr_hal_t *hal,
                        uint32_t now_ms);

/* Tasima modunu degistirir. RF24G veya BLE secilirse kablosuz tercihi de guncellenir. */
void transport_mgr_set_mode(transport_mgr_t *tm, transport_mode_t mode);

/* AUTO modunda VBUS yokken secilecek kablosuz tercihi degistirir. */
void transport_mgr_set_wireless_pref(transport_mgr_t *tm, transport_wireless_pref_t pref);

transport_mode_t transport_mgr_get_mode(const transport_mgr_t *tm);
transport_wireless_pref_t transport_mgr_get_wireless_pref(const transport_mgr_t *tm);
transport_active_t transport_mgr_get_active(const transport_mgr_t *tm);

/* Yeni tasiyiciya HID raporu gonderilmesinin guvenli olup olmadigini dondurur. */
bool transport_mgr_reports_allowed(const transport_mgr_t *tm);

/* Aktif tasiyici disaridan durduruldugunda durumu NONE'a ceker ve backoff'u temizler. */
void transport_mgr_notify_carrier_stopped(transport_mgr_t *tm);

/* Ana dongu adimi: VBUS filtresi, hedef tasiyici karari, guvenli gecis ve ghost-key korumasi. */
transport_step_result_t transport_mgr_step(transport_mgr_t *tm,
                                           const transport_inputs_t *in);

/* common/flash_cfg.h transport_mode (0=AUTO, 1=RF24, 2=BLE) donusum yardimcilari */
transport_mode_t transport_mgr_from_flash_mode(uint8_t flash_mode);
uint8_t transport_mgr_to_flash_mode(transport_mode_t mode);

#endif /* KLAVYE_TRANSPORT_MGR_H */
