#include "pwr_rails.h"
#include "board_pins.h"
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

typedef enum {
    EVT_ANALOG_EN = 1,
    EVT_DIG_EN_N,
    EVT_TPS_EN,
    EVT_NEOPIXEL_LOW,
    EVT_CHG_DISABLE,
    EVT_DELAY_US
} mock_evt_kind_t;

typedef struct {
    mock_evt_kind_t kind;
    uint32_t        val;
    unsigned        seq;
} mock_evt_t;

#define MAX_EVENTS 128u

static struct {
    bool vbus_present;
    bool chg_stat_low;
    bool analog_en;
    bool dig_en_n_low;
    unsigned dig_en_n_calls;
    bool tps_en;
    bool chg_disable;
    unsigned delay_calls;
    uint32_t last_delay_us;
    mock_evt_t log[MAX_EVENTS];
    unsigned log_len;
    unsigned seq_counter;
} g_mock;

static void reset_mock(bool vbus, bool chg_stat_low)
{
    memset(&g_mock, 0, sizeof(g_mock));
    g_mock.vbus_present = vbus;
    g_mock.chg_stat_low = chg_stat_low;
}

static void clear_log(void)
{
    g_mock.log_len = 0u;
}

static void record_evt(mock_evt_kind_t kind, uint32_t val)
{
    unsigned s = g_mock.seq_counter++;
    if (g_mock.log_len < MAX_EVENTS) {
        g_mock.log[g_mock.log_len].kind = kind;
        g_mock.log[g_mock.log_len].val  = val;
        g_mock.log[g_mock.log_len].seq  = s;
        g_mock.log_len++;
    }
}

static int find_last_evt(mock_evt_kind_t kind, uint32_t val)
{
    int i;
    for (i = (int)g_mock.log_len - 1; i >= 0; i--) {
        if (g_mock.log[i].kind == kind && g_mock.log[i].val == val) {
            return (int)g_mock.log[i].seq;
        }
    }
    return -1;
}

static void mock_write_analog_en(bool high)
{
    g_mock.analog_en = high;
    record_evt(EVT_ANALOG_EN, high ? 1u : 0u);
}

static void mock_write_dig_en_n(bool low)
{
    g_mock.dig_en_n_low = low;
    g_mock.dig_en_n_calls++;
    record_evt(EVT_DIG_EN_N, low ? 1u : 0u);
}

static void mock_write_tps_en(bool high)
{
    g_mock.tps_en = high;
    record_evt(EVT_TPS_EN, high ? 1u : 0u);
}

static void mock_write_neopixel_low(void)
{
    record_evt(EVT_NEOPIXEL_LOW, 0u);
}

static void mock_write_chg_disable(bool high)
{
    g_mock.chg_disable = high;
    record_evt(EVT_CHG_DISABLE, high ? 1u : 0u);
}

static bool mock_read_vbus_sense(void)
{
    return g_mock.vbus_present;
}

static bool mock_read_chg_stat_low(void)
{
    return g_mock.chg_stat_low;
}

static void mock_delay_us(uint32_t us)
{
    g_mock.delay_calls++;
    g_mock.last_delay_us = us;
    record_evt(EVT_DELAY_US, us);
}

static const pwr_rails_hal_t g_hal = {
    .write_analog_en    = mock_write_analog_en,
    .write_dig_en_n     = mock_write_dig_en_n,
    .write_tps_en       = mock_write_tps_en,
    .write_neopixel_low = mock_write_neopixel_low,
    .write_chg_disable  = mock_write_chg_disable,
    .read_vbus_sense    = mock_read_vbus_sense,
    .read_chg_stat_low  = mock_read_chg_stat_low,
    .delay_us           = mock_delay_us
};

static void test_init_and_ktm_invariant(void)
{
    pwr_rails_t p;
    int seq_neo, seq_tps;

    reset_mock(false, false);
    pwr_rails_init(&p, &g_hal);

    CHECK(p.dig_vcc_on == true);
#if BOARD_REV >= 22
    CHECK(g_mock.dig_en_n_calls == 0u);   /* Rev 2.2: PB4 = ICHG_A, surulmez */
#else
    CHECK(g_mock.dig_en_n_low == true);   /* PB4 LOW -> DIG_VCC ACIK */
#endif
    CHECK(p.analog_on == false);
    CHECK(g_mock.analog_en == false);
    CHECK(p.boost_5v_on == false);
    CHECK(g_mock.tps_en == false);
    CHECK(p.chg_en_pin_high == false);
    CHECK(g_mock.chg_disable == false);   /* PB7 LOW/Hi-Z */

    seq_neo = find_last_evt(EVT_NEOPIXEL_LOW, 0u);
    seq_tps = find_last_evt(EVT_TPS_EN, 0u);
    CHECK(seq_neo >= 0 && seq_tps >= 0 && seq_neo < seq_tps);

    /* KTM1301TA degismezi: analog/boost ac-kapa ve poll_safety boyunca DIG_VCC acik kalir */
    pwr_rails_set_analog(&p, true, 100u);
    pwr_rails_set_analog(&p, false, 0u);
    CHECK(pwr_rails_set_boost_5v(&p, true, 3800u, 3200u));
    CHECK(pwr_rails_set_boost_5v(&p, false, 3800u, 3200u));
    pwr_rails_poll_safety(&p, 3800u, 3200u);
    CHECK(p.dig_vcc_on == true);
#if BOARD_REV >= 22
    CHECK(g_mock.dig_en_n_calls == 0u);
#else
    CHECK(g_mock.dig_en_n_low == true);
#endif

    /* Herhangi bir bozulmada poll_safety DIG_VCC'yi yeniden LOW (acik) zorlamali */
    p.dig_vcc_on = false;
    g_mock.dig_en_n_low = false;
    pwr_rails_poll_safety(&p, 3800u, 3200u);
    CHECK(p.dig_vcc_on == true);
#if BOARD_REV >= 22
    CHECK(g_mock.dig_en_n_calls == 0u);   /* mantiksal dig_vcc_on korunur, PB4'e yazilmaz */
    CHECK(g_mock.dig_en_n_low == false);
#else
    CHECK(g_mock.dig_en_n_low == true);
#endif
}

static void test_chg_en_rev21_invariant(void)
{
    pwr_rails_t p;

    /* VBUS=0 iken sarj kapatma istegi PB7'yi ASLA HIGH yapmamali */
    reset_mock(false, false);
    pwr_rails_init(&p, &g_hal);
    clear_log();

    pwr_rails_set_charge_enable(&p, false);
    CHECK(p.charge_inhibited == true);
    CHECK(p.chg_en_pin_high == false);
    CHECK(g_mock.chg_disable == false);
    CHECK(find_last_evt(EVT_CHG_DISABLE, 1u) == -1);

    /* VBUS=1 olunca poll_safety PB7'yi HIGH yapmali */
    g_mock.vbus_present = true;
    clear_log();
    pwr_rails_poll_safety(&p, 3800u, 3200u);
    CHECK(p.chg_en_pin_high == true);
    CHECK(g_mock.chg_disable == true);
    CHECK(find_last_evt(EVT_CHG_DISABLE, 1u) >= 0);

    /* VBUS tekrar 0'a dusunce poll_safety ANINDA PB7'yi birakmali (LOW/Hi-Z) */
    g_mock.vbus_present = false;
    clear_log();
    pwr_rails_poll_safety(&p, 3800u, 3200u);
    CHECK(p.chg_en_pin_high == false);
    CHECK(g_mock.chg_disable == false);
    CHECK(find_last_evt(EVT_CHG_DISABLE, 0u) >= 0);

    /* VBUS=1 iken sarj tekrar etkinlestirilince PB7 LOW/Hi-Z olmali */
    g_mock.vbus_present = true;
    pwr_rails_poll_safety(&p, 3800u, 3200u);
    CHECK(g_mock.chg_disable == true);
    pwr_rails_set_charge_enable(&p, true);
    CHECK(p.charge_inhibited == false);
    CHECK(p.chg_en_pin_high == false);
    CHECK(g_mock.chg_disable == false);
}

static void test_tps_en_safety_and_order(void)
{
    pwr_rails_t p;
    int seq_neo, seq_tps;

    reset_mock(true, false);
    pwr_rails_init(&p, &g_hal);
    clear_log();

    /* vbat < 3200 mV iken reddedilir */
    CHECK(!pwr_rails_set_boost_5v(&p, true, 3199u, 3200u));
    CHECK(!pwr_rails_set_boost_5v(&p, true, 0u, 3200u));
    CHECK(p.boost_5v_on == false);
    CHECK(g_mock.tps_en == false);
    CHECK(find_last_evt(EVT_TPS_EN, 1u) == -1);

    /* vbat >= 3200 mV iken acilir */
    CHECK(pwr_rails_set_boost_5v(&p, true, 3200u, 3200u));
    CHECK(p.boost_5v_on == true);
    CHECK(g_mock.tps_en == true);

    /* Kapatirken ONCE write_neopixel_low, SONRA write_tps_en(false) */
    clear_log();
    CHECK(pwr_rails_set_boost_5v(&p, false, 3800u, 3200u));
    CHECK(p.boost_5v_on == false);
    CHECK(g_mock.tps_en == false);
    seq_neo = find_last_evt(EVT_NEOPIXEL_LOW, 0u);
    seq_tps = find_last_evt(EVT_TPS_EN, 0u);
    CHECK(seq_neo >= 0 && seq_tps >= 0 && seq_neo < seq_tps);

    /* Pil esik ustundeyken poll_safety 5V boost'u acik tutar */
    CHECK(pwr_rails_set_boost_5v(&p, true, 3700u, 3200u));
    clear_log();
    pwr_rails_poll_safety(&p, 3200u, 3200u);
    CHECK(p.boost_5v_on == true);
    CHECK(g_mock.tps_en == true);

    /* Pil 3200 mV altina dusunce poll_safety PB10 -> TPS sirasiyla kapatir */
    clear_log();
    pwr_rails_poll_safety(&p, 3199u, 3200u);
    CHECK(p.boost_5v_on == false);
    CHECK(g_mock.tps_en == false);
    seq_neo = find_last_evt(EVT_NEOPIXEL_LOW, 0u);
    seq_tps = find_last_evt(EVT_TPS_EN, 0u);
    CHECK(seq_neo >= 0 && seq_tps >= 0 && seq_neo < seq_tps);
}

static void test_analog_and_chg_stat(void)
{
    pwr_rails_t p;

    reset_mock(false, false);
    pwr_rails_init(&p, &g_hal);

    /* Acilista settle_us beklenir */
    pwr_rails_set_analog(&p, true, 250u);
    CHECK(p.analog_on == true);
    CHECK(g_mock.analog_en == true);
    CHECK(g_mock.delay_calls == 1u);
    CHECK(g_mock.last_delay_us == 250u);

    /* Zaten acikken tekrar acilinca gereksiz bekleme yapilmaz */
    pwr_rails_set_analog(&p, true, 250u);
    CHECK(p.analog_on == true);
    CHECK(g_mock.delay_calls == 1u);

    /* Kapatinca bekleme yapilmaz; tekrar acilinca beklenir */
    pwr_rails_set_analog(&p, false, 250u);
    CHECK(p.analog_on == false);
    CHECK(g_mock.analog_en == false);
    CHECK(g_mock.delay_calls == 1u);

    pwr_rails_set_analog(&p, true, 500u);
    CHECK(g_mock.delay_calls == 2u);
    CHECK(g_mock.last_delay_us == 500u);

    /* CHG_STAT: yalniz VBUS==1 ve CHG_STAT_LOW==1 iken is_charging() == true */
    g_mock.vbus_present = false;
    g_mock.chg_stat_low = false;
    CHECK(!pwr_rails_vbus_present(&p));
    CHECK(!pwr_rails_is_charging(&p));

    g_mock.vbus_present = false;
    g_mock.chg_stat_low = true;
    CHECK(!pwr_rails_vbus_present(&p));
    CHECK(!pwr_rails_is_charging(&p));

    g_mock.vbus_present = true;
    g_mock.chg_stat_low = false;
    CHECK(pwr_rails_vbus_present(&p));
    CHECK(!pwr_rails_is_charging(&p));

    g_mock.vbus_present = true;
    g_mock.chg_stat_low = true;
    CHECK(pwr_rails_vbus_present(&p));
    CHECK(pwr_rails_is_charging(&p));

    /* NULL kontrolleri */
    pwr_rails_init(NULL, &g_hal);
    pwr_rails_init(&p, NULL);
    pwr_rails_set_analog(NULL, true, 10u);
    CHECK(!pwr_rails_set_boost_5v(NULL, true, 4000u, 3200u));
    pwr_rails_set_charge_enable(NULL, false);
    pwr_rails_poll_safety(NULL, 4000u, 3200u);
    CHECK(!pwr_rails_vbus_present(NULL));
    CHECK(!pwr_rails_is_charging(NULL));
}

int main(void)
{
    test_init_and_ktm_invariant();
    test_chg_en_rev21_invariant();
    test_tps_en_safety_and_order();
    test_analog_and_chg_stat();

    if (g_failures != 0) {
        fprintf(stderr, "test_pwr_rails: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_pwr_rails: ALL PASSED\n");
    return 0;
}
