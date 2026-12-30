#include <stdio.h>
#include <string.h>
#include "transport_mgr.h"

/* Host birim testi: transport_mgr (Adim 13) */

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (cond) {                                                           \
            g_pass++;                                                         \
        } else {                                                              \
            g_fail++;                                                         \
            fprintf(stderr, "HATA [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
        }                                                                     \
    } while (0)

typedef enum {
    EV_FLUSH_USB = 1,
    EV_FLUSH_RF24G,
    EV_FLUSH_BLE,
    EV_USB_START,
    EV_USB_STOP,
    EV_RF24G_START,
    EV_RF24G_STOP,
    EV_BLE_START,
    EV_BLE_STOP,
    EV_RADIO_STOP,
    EV_RADIO_SW_BLE,
    EV_RADIO_SW_RF_FAST
} mock_ev_t;

#define MOCK_LOG_CAP 64u

typedef struct {
    mock_ev_t log[MOCK_LOG_CAP];
    unsigned  len;
    bool      fail_ble_start;
    bool      fail_rf_start;
    unsigned  ble_start_calls;
    unsigned  rf_start_calls;
} mock_hal_t;

static void mock_reset(mock_hal_t *m)
{
    memset(m, 0, sizeof(*m));
}

static void mock_push(mock_hal_t *m, mock_ev_t ev)
{
    if (m->len < MOCK_LOG_CAP) {
        m->log[m->len++] = ev;
    }
}

static void cb_flush_release(transport_active_t carrier, void *ctx)
{
    mock_hal_t *m = (mock_hal_t *)ctx;
    if (carrier == TRANSPORT_ACTIVE_USB) {
        mock_push(m, EV_FLUSH_USB);
    } else if (carrier == TRANSPORT_ACTIVE_RF24G) {
        mock_push(m, EV_FLUSH_RF24G);
    } else if (carrier == TRANSPORT_ACTIVE_BLE) {
        mock_push(m, EV_FLUSH_BLE);
    }
}

static bool cb_usb_start(void *ctx)
{
    mock_push((mock_hal_t *)ctx, EV_USB_START);
    return true;
}

static void cb_usb_stop(void *ctx)    { mock_push((mock_hal_t *)ctx, EV_USB_STOP); }

static bool cb_rf24g_start(void *ctx)
{
    mock_hal_t *m = (mock_hal_t *)ctx;
    m->rf_start_calls++;
    mock_push(m, EV_RF24G_START);
    return !m->fail_rf_start;
}

static void cb_rf24g_stop(void *ctx)  { mock_push((mock_hal_t *)ctx, EV_RF24G_STOP); }

static bool cb_ble_start(void *ctx)
{
    mock_hal_t *m = (mock_hal_t *)ctx;
    m->ble_start_calls++;
    mock_push(m, EV_BLE_START);
    return !m->fail_ble_start;
}

static void cb_ble_stop(void *ctx)    { mock_push((mock_hal_t *)ctx, EV_BLE_STOP); }

static bool cb_radio_stop(void *ctx)
{
    mock_push((mock_hal_t *)ctx, EV_RADIO_STOP);
    return true;
}

static bool cb_radio_switch(transport_radio_mode_t mode, void *ctx)
{
    if (mode == TRANSPORT_RADIO_MODE_BLE) {
        mock_push((mock_hal_t *)ctx, EV_RADIO_SW_BLE);
    } else if (mode == TRANSPORT_RADIO_MODE_RF_FAST) {
        mock_push((mock_hal_t *)ctx, EV_RADIO_SW_RF_FAST);
    }
    return true;
}

static transport_mgr_hal_t make_hal(mock_hal_t *m)
{
    transport_mgr_hal_t h;
    h.flush_release     = cb_flush_release;
    h.usb_start         = cb_usb_start;
    h.usb_stop          = cb_usb_stop;
    h.rf24g_start       = cb_rf24g_start;
    h.rf24g_stop        = cb_rf24g_stop;
    h.ble_start         = cb_ble_start;
    h.ble_stop          = cb_ble_stop;
    h.radio_stop        = cb_radio_stop;
    h.radio_switch_mode = cb_radio_switch;
    h.ctx               = m;
    return h;
}

static void test_auto_vbus_priority_and_unplug(void)
{
    mock_hal_t mock;
    transport_mgr_t tm;
    transport_mgr_config_t cfg;
    transport_mgr_hal_t hal;
    transport_inputs_t in;
    transport_step_result_t r;

    mock_reset(&mock);
    transport_mgr_default_config(&cfg);
    hal = make_hal(&mock);

    CHECK(transport_mgr_init(&tm, &cfg, &hal, 0u), "init basarili olmali");
    CHECK(transport_mgr_get_active(&tm) == TRANSPORT_ACTIVE_NONE, "baslangicta aktif NONE");

    /* Acilista VBUS=1 -> dogrudan USB secilmeli, eski tasiyici olmadigi icin flush yok */
    memset(&in, 0, sizeof(in));
    in.now_ms       = 10u;
    in.vbus_present = true;
    in.battery_pct  = 85u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_USB, "AUTO + VBUS=1 -> USB");
    CHECK(r.switched == true, "ilk gecis isaretlenmeli");
    CHECK(r.flush_release_prev == false, "NONE->USB gecisinde flush gerekmez");
    CHECK(r.suppress_reports == false, "soguk acilista tus basili degilse rapor acik");
    CHECK(mock.len == 1u && mock.log[0] == EV_USB_START, "yalniz usb_start cagrilmali");

    /* Kisa VBUS sicramasi (20 ms < 30 ms debounce) gecis tetiklememeli */
    mock_reset(&mock);
    in.now_ms       = 20u;
    in.vbus_present = false;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_USB && !r.switched, "debounce oncesi USB korunmali");
    in.now_ms       = 40u;
    in.vbus_present = false;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_USB && !r.switched, "20 ms gecikme henuz 30 ms olmadi");

    /* 30 ms tamamlaninca USB -> RF24G gecisi: once FLUSH_USB, USB_STOP, RADIO_SW_RF_FAST, RF24G_START */
    in.now_ms       = 50u;
    in.vbus_present = false;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_RF24G, "VBUS kesilince varsayilan RF24G secilmeli");
    CHECK(r.prev_active == TRANSPORT_ACTIVE_USB, "onceki tasiyici USB");
    CHECK(r.switched == true, "USB->RF24G gecis bayragi");
    CHECK(r.flush_release_prev == true, "USB'ye bos rapor sinyali uretilmeli");
    CHECK(r.suppress_reports == true, "gecis sonrasinda 50 ms guard raporlari bastirmali");
    CHECK(mock.len == 4u &&
          mock.log[0] == EV_FLUSH_USB &&
          mock.log[1] == EV_USB_STOP &&
          mock.log[2] == EV_RADIO_SW_RF_FAST &&
          mock.log[3] == EV_RF24G_START,
          "USB->RF24G sira: flush -> usb_stop -> radio_switch(RF_FAST) -> rf24g_start");

    /* 50 ms koruma penceresi bitince raporlar yeniden acilmali */
    in.now_ms = 99u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.suppress_reports == true, "49 ms'de guard devam etmeli");
    in.now_ms = 100u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.suppress_reports == false, "50 ms dolunca raporlar acilmali");

    /* VBUS geri takilinca (30 ms debounce ile) RF24G -> USB gecisi */
    mock_reset(&mock);
    in.now_ms       = 200u;
    in.vbus_present = true;
    (void)transport_mgr_step(&tm, &in);
    in.now_ms       = 230u;
    in.vbus_present = true;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_USB, "VBUS geri gelince USB oncelikli");
    CHECK(r.flush_release_prev == true, "RF24G'ye bos rapor sinyali uretilmeli");
    CHECK(mock.len == 4u &&
          mock.log[0] == EV_FLUSH_RF24G &&
          mock.log[1] == EV_RF24G_STOP &&
          mock.log[2] == EV_RADIO_STOP &&
          mock.log[3] == EV_USB_START,
          "RF24G->USB sira: flush -> rf24g_stop -> radio_stop -> usb_start");
}

static void test_manual_rf_ble_radio_switch_order(void)
{
    mock_hal_t mock;
    transport_mgr_t tm;
    transport_mgr_config_t cfg;
    transport_mgr_hal_t hal;
    transport_inputs_t in;
    transport_step_result_t r;

    mock_reset(&mock);
    transport_mgr_default_config(&cfg);
    cfg.initial_mode     = TRANSPORT_MODE_RF24G;
    cfg.vbus_debounce_ms = 0u;
    hal = make_hal(&mock);
    transport_mgr_init(&tm, &cfg, &hal, 0u);

    /* VBUS=1 olsa bile zorunlu RF24G secili kalmali */
    memset(&in, 0, sizeof(in));
    in.now_ms       = 10u;
    in.vbus_present = true;
    in.battery_pct  = 90u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_RF24G, "TRANSPORT_MODE_RF24G VBUS=1'de dahi RF24G");

    /* RF24G -> BLE gecisi: FLUSH_RF24G -> RF24G_STOP -> RADIO_STOP -> RADIO_SW_BLE -> BLE_START */
    mock_reset(&mock);
    transport_mgr_set_mode(&tm, TRANSPORT_MODE_BLE);
    in.now_ms = 100u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_BLE, "RF24G -> BLE aktif olmali");
    CHECK(r.flush_release_prev == true, "RF24G release flush");
    CHECK(mock.len == 5u &&
          mock.log[0] == EV_FLUSH_RF24G &&
          mock.log[1] == EV_RF24G_STOP &&
          mock.log[2] == EV_RADIO_STOP &&
          mock.log[3] == EV_RADIO_SW_BLE &&
          mock.log[4] == EV_BLE_START,
          "RF24G->BLE zorunlu sira: flush -> rf24g_stop -> RFRole_Stop -> RFRole_SwitchMode(BLE) -> ble_start");

    /* BLE -> RF24G gecisi: FLUSH_BLE -> BLE_STOP -> RADIO_STOP -> RADIO_SW_RF_FAST -> RF24G_START */
    mock_reset(&mock);
    transport_mgr_set_mode(&tm, TRANSPORT_MODE_RF24G);
    in.now_ms = 200u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_RF24G, "BLE -> RF24G aktif olmali");
    CHECK(r.flush_release_prev == true, "BLE release flush");
    CHECK(mock.len == 5u &&
          mock.log[0] == EV_FLUSH_BLE &&
          mock.log[1] == EV_BLE_STOP &&
          mock.log[2] == EV_RADIO_STOP &&
          mock.log[3] == EV_RADIO_SW_RF_FAST &&
          mock.log[4] == EV_RF24G_START,
          "BLE->RF24G zorunlu sira: flush -> ble_stop -> RFRole_Stop -> RFRole_SwitchMode(RF_FAST) -> rf24g_start");

    /* Kablosuz tercihi BLE yapip AUTO'ya donunce VBUS=0 iken BLE secilmeli */
    mock_reset(&mock);
    transport_mgr_set_wireless_pref(&tm, TRANSPORT_WIRELESS_BLE);
    transport_mgr_set_mode(&tm, TRANSPORT_MODE_AUTO);
    in.now_ms       = 300u;
    in.vbus_present = false;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_BLE, "AUTO + VBUS=0 + pref=BLE -> BLE");
}

static void test_ghost_key_held_across_switch(void)
{
    mock_hal_t mock;
    transport_mgr_t tm;
    transport_mgr_config_t cfg;
    transport_mgr_hal_t hal;
    transport_inputs_t in;
    transport_step_result_t r;

    mock_reset(&mock);
    transport_mgr_default_config(&cfg);
    cfg.vbus_debounce_ms = 0u;
    cfg.switch_guard_ms  = 50u;
    hal = make_hal(&mock);
    transport_mgr_init(&tm, &cfg, &hal, 0u);

    memset(&in, 0, sizeof(in));
    in.now_ms         = 10u;
    in.vbus_present   = true;
    in.battery_pct    = 80u;
    in.keys_held_mask = 0u;
    (void)transport_mgr_step(&tm, &in);
    CHECK(transport_mgr_reports_allowed(&tm) == true, "USB'de raporlar acik");

    /* Kullanici tus 0+3 basili tutarken (or. mod degistirme kisayolu) BLE'ye geciyor */
    transport_mgr_set_mode(&tm, TRANSPORT_MODE_BLE);
    in.now_ms         = 100u;
    in.keys_held_mask = 0x0009u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_BLE, "BLE'ye gecildi");
    CHECK(r.flush_release_prev == true, "eski USB'ye release raporu yollandi");
    CHECK(r.suppress_reports == true, "basili tus varken yeni tasiyicida bastirma aktif");

    /* 50 ms koruma suresi gecse bile tus hala basiliysa ghost-key bastirmasi surmeli */
    in.now_ms         = 200u;
    in.keys_held_mask = 0x0009u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.suppress_reports == true, "tus birakilana kadar ghost-key bastirmasi surmeli");

    /* Tum tuslar serbest kalinca raporlar acilmali */
    in.now_ms         = 210u;
    in.keys_held_mask = 0u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.suppress_reports == false, "tum tuslar birakilinca yeni tasiyici raporlari acilmali");
}

static void test_battery_critical_and_vbus_recovery(void)
{
    mock_hal_t mock;
    transport_mgr_t tm;
    transport_mgr_config_t cfg;
    transport_mgr_hal_t hal;
    transport_inputs_t in;
    transport_step_result_t r;

    mock_reset(&mock);
    transport_mgr_default_config(&cfg);
    cfg.initial_mode          = TRANSPORT_MODE_AUTO;
    cfg.initial_wireless_pref = TRANSPORT_WIRELESS_BLE;
    cfg.vbus_debounce_ms      = 0u;
    hal = make_hal(&mock);
    transport_mgr_init(&tm, &cfg, &hal, 0u);

    /* Pilde BLE aktif */
    memset(&in, 0, sizeof(in));
    in.now_ms        = 10u;
    in.vbus_present  = false;
    in.batt_critical = false;
    in.battery_pct   = 42u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_BLE, "pilde BLE aktif");
    CHECK(r.battery_changed == true, "ilk pil yuzdesi bildirimi");

    /* Pil degismediginde battery_changed false */
    in.now_ms = 20u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.battery_changed == false, "ayni pil yuzdesinde tekrar bildirim yok");

    /* Pil %41'e dusunce battery_changed true */
    in.now_ms      = 30u;
    in.battery_pct = 41u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.battery_changed == true, "pil yuzdesi degisince bildirim uretilmeli");

    /* Kritik pil (<3050 mV, VBUS=0) -> BLE flush + durdur + radio_stop -> NONE */
    mock_reset(&mock);
    in.now_ms        = 100u;
    in.batt_critical = true;
    in.battery_pct   = 1u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_NONE, "kritik pilde radyo kapatilmali");
    CHECK(r.flush_release_prev == true, "kapanmadan once BLE release flush");
    CHECK(r.suppress_reports == true, "NONE durumunda rapor bastirilir");
    CHECK(mock.len == 3u &&
          mock.log[0] == EV_FLUSH_BLE &&
          mock.log[1] == EV_BLE_STOP &&
          mock.log[2] == EV_RADIO_STOP,
          "kritik pilde BLE -> flush -> ble_stop -> radio_stop");

    /* USB takilinca kritik pil bayragi olsa bile VBUS=1 ile USB devreye girmeli */
    mock_reset(&mock);
    in.now_ms        = 200u;
    in.vbus_present  = true;
    in.batt_critical = false;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_USB, "VBUS takilinca USB devreye girmeli");
    CHECK(mock.len == 1u && mock.log[0] == EV_USB_START, "NONE->USB yalniz usb_start");
}

static void test_usb_forced_and_flash_mapping(void)
{
    mock_hal_t mock;
    transport_mgr_t tm;
    transport_mgr_config_t cfg;
    transport_mgr_hal_t hal;
    transport_inputs_t in;
    transport_step_result_t r;

    mock_reset(&mock);
    transport_mgr_default_config(&cfg);
    cfg.initial_mode     = TRANSPORT_MODE_USB;
    cfg.vbus_debounce_ms = 0u;
    hal = make_hal(&mock);
    transport_mgr_init(&tm, &cfg, &hal, 0u);

    memset(&in, 0, sizeof(in));
    in.now_ms       = 10u;
    in.vbus_present = false;
    in.battery_pct  = TRANSPORT_BATTERY_UNKNOWN;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_NONE, "TRANSPORT_MODE_USB + VBUS=0 -> NONE (radyo acilmaz)");
    CHECK(mock.len == 0u, "radyo veya USB baslatilmamali");

    CHECK(transport_mgr_from_flash_mode(0u) == TRANSPORT_MODE_AUTO, "flash 0 -> AUTO");
    CHECK(transport_mgr_from_flash_mode(1u) == TRANSPORT_MODE_RF24G, "flash 1 -> RF24G");
    CHECK(transport_mgr_from_flash_mode(2u) == TRANSPORT_MODE_BLE, "flash 2 -> BLE");
    CHECK(transport_mgr_from_flash_mode(99u) == TRANSPORT_MODE_AUTO, "gecersiz flash -> AUTO");
    CHECK(transport_mgr_to_flash_mode(TRANSPORT_MODE_AUTO) == 0u, "AUTO -> flash 0");
    CHECK(transport_mgr_to_flash_mode(TRANSPORT_MODE_RF24G) == 1u, "RF24G -> flash 1");
    CHECK(transport_mgr_to_flash_mode(TRANSPORT_MODE_BLE) == 2u, "BLE -> flash 2");
}

/* Kisa VBUS kopmasi (< debounce) tasiyici degistirmemeli; uzun kopma degistirmeli */
static void test_vbus_glitch_rejection(void)
{
    mock_hal_t mock;
    transport_mgr_t tm;
    transport_mgr_config_t cfg;
    transport_mgr_hal_t hal;
    transport_inputs_t in;
    transport_step_result_t r;
    uint32_t t;

    mock_reset(&mock);
    transport_mgr_default_config(&cfg); /* 30 ms debounce */
    hal = make_hal(&mock);
    transport_mgr_init(&tm, &cfg, &hal, 0u);

    memset(&in, 0, sizeof(in));
    in.now_ms       = 0u;
    in.vbus_present = true;
    in.battery_pct  = TRANSPORT_BATTERY_UNKNOWN;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_USB, "acilista VBUS=1 -> USB");

    /* 20 ms VBUS kopmasi (konnektor sarsintisi) */
    mock_reset(&mock);
    for (t = 1u; t <= 20u; t++) {
        in.now_ms       = t;
        in.vbus_present = false;
        r = transport_mgr_step(&tm, &in);
    }
    in.now_ms       = 21u;
    in.vbus_present = true;
    r = transport_mgr_step(&tm, &in);
    for (t = 22u; t <= 80u; t++) {
        in.now_ms = t;
        r = transport_mgr_step(&tm, &in);
    }
    CHECK(r.active == TRANSPORT_ACTIVE_USB && mock.len == 0u,
          "30 ms'den kisa VBUS kopmasi tasiyici degistirmemeli");

    /* Kalici kopma -> 30 ms sonra RF24G */
    for (t = 81u; t <= 111u; t++) {
        in.now_ms       = t;
        in.vbus_present = false;
        r = transport_mgr_step(&tm, &in);
        if (r.switched) {
            break;
        }
    }
    CHECK(r.switched && r.active == TRANSPORT_ACTIVE_RF24G, "kalici kopmada RF24G'ye gecis");
    CHECK(in.now_ms >= 111u, "gecis debounce suresi (30 ms) dolmadan olmamali");
}

/* AUTO modunda kablosuz tercih degisince (RF24G aktifken) guvenli BLE gecisi */
static void test_auto_pref_change_while_wireless(void)
{
    mock_hal_t mock;
    transport_mgr_t tm;
    transport_mgr_config_t cfg;
    transport_mgr_hal_t hal;
    transport_inputs_t in;
    transport_step_result_t r;

    mock_reset(&mock);
    transport_mgr_default_config(&cfg);
    cfg.vbus_debounce_ms = 0u;
    hal = make_hal(&mock);
    transport_mgr_init(&tm, &cfg, &hal, 0u);

    memset(&in, 0, sizeof(in));
    in.now_ms      = 5u;
    in.battery_pct = 70u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_RF24G, "AUTO + VBUS=0 + varsayilan pref -> RF24G");
    CHECK(mock.len == 2u && mock.log[0] == EV_RADIO_SW_RF_FAST && mock.log[1] == EV_RF24G_START,
          "soguk acilista RF: SwitchMode(RF_FAST) -> rf24g_start (onceki radyo yok, Stop gereksiz)");

    mock_reset(&mock);
    transport_mgr_set_wireless_pref(&tm, TRANSPORT_WIRELESS_BLE);
    CHECK(transport_mgr_get_mode(&tm) == TRANSPORT_MODE_AUTO, "pref degisimi modu degistirmez");
    in.now_ms = 50u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_BLE && r.flush_release_prev, "AUTO pref BLE -> BLE + flush");
    CHECK(mock.len == 5u &&
          mock.log[0] == EV_FLUSH_RF24G &&
          mock.log[1] == EV_RF24G_STOP &&
          mock.log[2] == EV_RADIO_STOP &&
          mock.log[3] == EV_RADIO_SW_BLE &&
          mock.log[4] == EV_BLE_START,
          "AUTO pref degisimi de zorunlu radyo sirasini izlemeli");
    CHECK(r.battery_changed == true, "yeni kablosuz oturumda pil yuzdesi yeniden bildirilir");
    CHECK(r.suppress_reports == true, "tasiyici gecisinde guard aktif");
}

/* BLE -> NONE (kritik pil) -> RF24G: radyo onceki BLE kipinde birakildi, once Stop */
static void test_none_to_radio_after_ble(void)
{
    mock_hal_t mock;
    transport_mgr_t tm;
    transport_mgr_config_t cfg;
    transport_mgr_hal_t hal;
    transport_inputs_t in;
    transport_step_result_t r;

    mock_reset(&mock);
    transport_mgr_default_config(&cfg);
    cfg.initial_mode          = TRANSPORT_MODE_AUTO;
    cfg.initial_wireless_pref = TRANSPORT_WIRELESS_BLE;
    cfg.vbus_debounce_ms      = 0u;
    hal = make_hal(&mock);
    transport_mgr_init(&tm, &cfg, &hal, 0u);

    memset(&in, 0, sizeof(in));
    in.now_ms      = 1u;
    in.battery_pct = 10u;
    (void)transport_mgr_step(&tm, &in);
    in.now_ms        = 2u;
    in.batt_critical = true;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_NONE, "kritik pil -> NONE");

    /* Pil toparlandi, kullanici RF24G'yi secti */
    mock_reset(&mock);
    in.batt_critical = false;
    transport_mgr_set_wireless_pref(&tm, TRANSPORT_WIRELESS_RF24G);
    in.now_ms = 500u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_RF24G, "NONE -> RF24G");
    CHECK(r.flush_release_prev == false, "NONE'dan cikista flush yok");
    CHECK(mock.len == 3u &&
          mock.log[0] == EV_RADIO_STOP &&
          mock.log[1] == EV_RADIO_SW_RF_FAST &&
          mock.log[2] == EV_RF24G_START,
          "radyo BLE kipinde birakildiysa NONE->RF24G'de once RFRole_Stop");
}

/* Tum HAL geri cagrilari NULL iken cokmeme; NULL argumanlar */
static void test_null_hal_and_args(void)
{
    transport_mgr_t tm;
    transport_inputs_t in;
    transport_step_result_t r;

    CHECK(transport_mgr_init(NULL, NULL, NULL, 0u) == false, "init(NULL) false");
    r = transport_mgr_step(NULL, NULL);
    CHECK(r.suppress_reports == true, "step(NULL) rapor bastirir");
    CHECK(transport_mgr_reports_allowed(NULL) == false, "reports_allowed(NULL) false");

    CHECK(transport_mgr_init(&tm, NULL, NULL, 0u) == true, "varsayilan cfg + bos HAL ile init");
    memset(&in, 0, sizeof(in));
    in.now_ms       = 1u;
    in.vbus_present = true;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_USB, "bos HAL ile de USB secilir");
    transport_mgr_set_mode(&tm, TRANSPORT_MODE_BLE);
    in.now_ms = 2u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_BLE && r.flush_release_prev, "bos HAL ile BLE gecisi");
}

static void test_start_carrier_failure_and_backoff(void)
{
    mock_hal_t mock;
    transport_mgr_t tm;
    transport_mgr_config_t cfg;
    transport_mgr_hal_t hal;
    transport_inputs_t in;
    transport_step_result_t r;

    mock_reset(&mock);
    mock.fail_ble_start = true;
    transport_mgr_default_config(&cfg);
    cfg.initial_mode     = TRANSPORT_MODE_BLE;
    cfg.vbus_debounce_ms = 0u;
    hal = make_hal(&mock);
    transport_mgr_init(&tm, &cfg, &hal, 0u);

    /* Ilk denemede ble_start false doner -> active NONE, rapor bastirilir */
    memset(&in, 0, sizeof(in));
    in.now_ms      = 10u;
    in.battery_pct = 80u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_NONE, "ble_start false -> active NONE");
    CHECK(transport_mgr_reports_allowed(&tm) == false, "baslatma basarisizsa rapor izni false");
    CHECK(r.suppress_reports == true, "baslatma basarisizsa rapor bastirilir");
    CHECK(r.switched == false, "NONE -> NONE gecis sayilmaz");
    CHECK(mock.ble_start_calls == 1u, "ilk adimda ble_start 1 kez cagrilmali");

    /* 500 ms sonra backoff icindeyken tekrar denenmemeli */
    in.now_ms = 510u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_NONE, "500 ms'de hala NONE");
    CHECK(r.suppress_reports == true, "500 ms'de rapor bastirma surmeli");
    CHECK(mock.ble_start_calls == 1u, "500 ms'de ble_start tekrar cagrilmamali");

    /* 999 ms dolmadan hala backoff */
    in.now_ms = 1009u;
    r = transport_mgr_step(&tm, &in);
    CHECK(mock.ble_start_calls == 1u, "999 ms'de ble_start tekrar cagrilmamali");

    /* 1000 ms dolunca yeniden denenip basarili olmali */
    mock.fail_ble_start = false;
    in.now_ms = 1010u;
    r = transport_mgr_step(&tm, &in);
    CHECK(mock.ble_start_calls == 2u, "1000 ms sonra ble_start yeniden denenmeli");
    CHECK(r.active == TRANSPORT_ACTIVE_BLE, "basarili yeniden denemede BLE aktif olmali");
    CHECK(r.switched == true, "NONE -> BLE gecisi isaretlenmeli");
    CHECK(transport_mgr_reports_allowed(&tm) == true, "BLE aktifken rapor izni true");
}

static void test_notify_carrier_stopped_immediate_retry(void)
{
    mock_hal_t mock;
    transport_mgr_t tm;
    transport_mgr_config_t cfg;
    transport_mgr_hal_t hal;
    transport_inputs_t in;
    transport_step_result_t r;

    mock_reset(&mock);
    transport_mgr_default_config(&cfg);
    cfg.initial_mode     = TRANSPORT_MODE_BLE;
    cfg.vbus_debounce_ms = 0u;
    hal = make_hal(&mock);
    transport_mgr_init(&tm, &cfg, &hal, 0u);

    memset(&in, 0, sizeof(in));
    in.now_ms      = 10u;
    in.battery_pct = 75u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_BLE && mock.ble_start_calls == 1u, "baslangicta BLE aktif");

    /* Disaridan tasiyici durdu bildirimi -> active NONE, hemen sonraki step backoff'suz baslatir */
    transport_mgr_notify_carrier_stopped(&tm);
    CHECK(transport_mgr_get_active(&tm) == TRANSPORT_ACTIVE_NONE, "notify_carrier_stopped -> active NONE");
    CHECK(transport_mgr_reports_allowed(&tm) == false, "NONE iken rapor izni false");

    in.now_ms = 11u;
    r = transport_mgr_step(&tm, &in);
    CHECK(mock.ble_start_calls == 2u, "notify_carrier_stopped sonrasi backoff beklemeden yeniden baslatmali");
    CHECK(r.active == TRANSPORT_ACTIVE_BLE && r.switched == true, "BLE yeniden aktif olmali");
    CHECK(r.flush_release_prev == false, "NONE'dan cikista flush olmamali");

    /* NULL ve baslatilmamis cagri guvenligi */
    transport_mgr_notify_carrier_stopped(NULL);
}

static void test_mode_or_pref_change_cancels_backoff(void)
{
    mock_hal_t mock;
    transport_mgr_t tm;
    transport_mgr_config_t cfg;
    transport_mgr_hal_t hal;
    transport_inputs_t in;
    transport_step_result_t r;

    mock_reset(&mock);
    mock.fail_ble_start = true;
    transport_mgr_default_config(&cfg);
    cfg.initial_mode          = TRANSPORT_MODE_AUTO;
    cfg.initial_wireless_pref = TRANSPORT_WIRELESS_BLE;
    cfg.vbus_debounce_ms      = 0u;
    hal = make_hal(&mock);
    transport_mgr_init(&tm, &cfg, &hal, 0u);

    memset(&in, 0, sizeof(in));
    in.now_ms       = 10u;
    in.vbus_present = false;
    in.battery_pct  = 60u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_NONE && mock.ble_start_calls == 1u, "BLE baslatma basarisiz");

    /* 100 ms icinde wireless_pref RF24G'ye degisince backoff beklemeden RF24G denenmeli */
    transport_mgr_set_wireless_pref(&tm, TRANSPORT_WIRELESS_RF24G);
    in.now_ms = 110u;
    r = transport_mgr_step(&tm, &in);
    CHECK(mock.rf_start_calls == 1u && r.active == TRANSPORT_ACTIVE_RF24G,
          "wireless_pref degisimi sonrasi RF24G beklemeden baslatilmali");

    /* Simdi wireless_pref'i tekrar BLE yap (halâ 1000 ms gecmedi, fail_ble_start=false) -> hemen dene */
    mock.fail_ble_start = false;
    transport_mgr_set_wireless_pref(&tm, TRANSPORT_WIRELESS_BLE);
    in.now_ms = 120u;
    r = transport_mgr_step(&tm, &in);
    CHECK(mock.ble_start_calls == 2u && r.active == TRANSPORT_ACTIVE_BLE,
          "wireless_pref degisimi backoff'u iptal etmeli");

    /* RF24G basarisiz olup ayni hedefe set_mode ile yeniden istekte de backoff iptal olmali */
    mock.fail_rf_start = true;
    transport_mgr_set_mode(&tm, TRANSPORT_MODE_RF24G);
    in.now_ms = 200u;
    r = transport_mgr_step(&tm, &in);
    CHECK(r.active == TRANSPORT_ACTIVE_NONE && r.switched == true && mock.rf_start_calls == 2u,
          "BLE -> RF24G basarisiz -> NONE gecisi switched=true");

    mock.fail_rf_start = false;
    transport_mgr_set_mode(&tm, TRANSPORT_MODE_RF24G);
    in.now_ms = 250u;
    r = transport_mgr_step(&tm, &in);
    CHECK(mock.rf_start_calls == 3u && r.active == TRANSPORT_ACTIVE_RF24G,
          "set_mode backoff'u iptal edip 50 ms icinde RF24G'yi yeniden baslatmali");
}

#ifdef TEST_WITH_BLE_HID
#include "ble_hid.h"

/* ble_hid saf C yardimcilari + HOST_TEST stub davranisi */
static void test_ble_hid_host(void)
{
    uint8_t nkro[PROTO_HID_KEYBOARD_SIZE];
    uint8_t boot[BLE_HID_BOOT_KBD_SIZE];
    size_t map_len = 0u;
    const uint8_t *map;
    unsigned i;

    memset(nkro, 0, sizeof(nkro));
    nkro[0] = 0x02u;                          /* Left Shift */
    nkro[1 + (0x04u / 8u)] |= (uint8_t)(1u << (0x04u % 8u)); /* A */
    nkro[1 + (0x1Eu / 8u)] |= (uint8_t)(1u << (0x1Eu % 8u)); /* 1 */
    nkro[1 + (0x68u / 8u)] |= (uint8_t)(1u << (0x68u % 8u)); /* F13 */
    ble_hid_nkro_to_boot6(nkro, boot);
    CHECK(boot[0] == 0x02u && boot[1] == 0u, "boot: modifier + reserved");
    CHECK(boot[2] == 0x04u && boot[3] == 0x1Eu && boot[4] == 0x68u && boot[5] == 0u,
          "boot: artan usage sirasi A, 1, F13");

    /* 7 tus -> ErrorRollOver */
    memset(nkro, 0, sizeof(nkro));
    for (i = 0u; i < 7u; i++) {
        uint8_t u = (uint8_t)(0x04u + i);
        nkro[1 + (u / 8u)] |= (uint8_t)(1u << (u % 8u));
    }
    ble_hid_nkro_to_boot6(nkro, boot);
    CHECK(boot[2] == 0x01u && boot[7] == 0x01u, "7 tusta boot ErrorRollOver (0x01)");

    /* Usage 0x00..0x03 (NoEvent/ErrorRollOver/POSTFail/Undefined) atlanmali */
    memset(nkro, 0, sizeof(nkro));
    nkro[1] = 0x0Fu;
    ble_hid_nkro_to_boot6(nkro, boot);
    CHECK(boot[2] == 0u, "usage 0..3 boot raporuna yazilmaz");
    ble_hid_nkro_to_boot6(NULL, boot);
    CHECK(boot[0] == 0u && boot[7] == 0u, "NULL nkro -> sifir rapor");

    map = ble_hid_get_report_map(&map_len);
    CHECK(map != NULL && map_len > 0u && map_len <= 512u, "report map 1..512 B (GATT sinir)");
    CHECK(map[0] == 0x05u && map[map_len - 1u] == 0xC0u, "report map Usage Page ile baslar, End Collection ile biter");
    {
        unsigned ids = 0u;
        for (i = 0u; i + 1u < map_len; i++) {
            if (map[i] == 0x85u) {
                ids++;
                i++;
            }
        }
        CHECK(ids == 3u, "report map'te 3 Report ID (1/2/3)");
    }

    /* HOST_TEST stub: radyo/yigin baslatilmaz, raporlar gonderilmez */
    ble_hid_init();
    CHECK(ble_hid_start() == false, "stub: start false");
    CHECK(ble_hid_is_active() == false && ble_hid_is_connected() == false, "stub: pasif");
    CHECK(ble_hid_send_release_all() == false, "stub: release gonderilmez");
    {
        ble_hid_reports_t rpts;
        memset(&rpts, 0, sizeof(rpts));
        rpts.send_kbd = true;
        CHECK(ble_hid_send_reports_ex(&rpts) == 0u, "stub: send_reports_ex 0u");
        CHECK(ble_hid_send_reports(&rpts) == false, "stub: send_reports false");
        CHECK(ble_hid_cccd_epoch() == 0u, "stub: cccd_epoch 0u");
    }
    CHECK(ble_hid_update_battery(101u) == false && ble_hid_update_battery(55u) == true,
          "stub: pil sinir kontrolu");
    ble_hid_poll();
    ble_hid_stop();
    CHECK(ble_hid_get_state() == BLE_HID_STATE_OFF, "stub: OFF");
}
#endif

int main(void)
{
    test_auto_vbus_priority_and_unplug();
    test_manual_rf_ble_radio_switch_order();
    test_ghost_key_held_across_switch();
    test_battery_critical_and_vbus_recovery();
    test_usb_forced_and_flash_mapping();
    test_vbus_glitch_rejection();
    test_auto_pref_change_while_wireless();
    test_none_to_radio_after_ble();
    test_null_hal_and_args();
    test_start_carrier_failure_and_backoff();
    test_notify_carrier_stopped_immediate_retry();
    test_mode_or_pref_change_cancels_backoff();
#ifdef TEST_WITH_BLE_HID
    test_ble_hid_host();
#endif

    printf("test_transport_mgr: %d gecti, %d basarisiz\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
