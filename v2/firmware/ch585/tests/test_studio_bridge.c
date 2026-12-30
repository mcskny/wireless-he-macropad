#include "studio_bridge.h"
#include "dongle_config.h"
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

typedef struct {
    uint8_t  usb_pkts[16][USB_VENDOR_PKT_SIZE];
    size_t   usb_count;
    unsigned usb_tx_free;
    bool     usb_full; /* true: EP4 IN dolu, send_usb_vendor false doner */

    uint8_t  rf_frames[8][251];
    size_t   rf_lens[8];
    size_t   rf_count;
    bool     rf_send_ok;

    bool     pair_start_ok;
    bool     pair_cancel_ok;
    bool     pair_clear_ok;
    uint32_t last_pair_timeout_ms;
    unsigned pair_start_calls;
    unsigned pair_cancel_calls;
    unsigned pair_clear_calls;
} mock_transport_t;

static bool mock_send_usb(const uint8_t pkt[USB_VENDOR_PKT_SIZE], void *ctx)
{
    mock_transport_t *m = (mock_transport_t *)ctx;
    if (m->usb_full) {
        return false;
    }
    if (m->usb_count < 16u) {
        memcpy(m->usb_pkts[m->usb_count], pkt, USB_VENDOR_PKT_SIZE);
    }
    m->usb_count++;
    return true;
}

static unsigned mock_usb_tx_free(void *ctx)
{
    const mock_transport_t *m = (const mock_transport_t *)ctx;
    return m->usb_tx_free;
}

static bool mock_send_rf_ctrl(const uint8_t *frame, size_t len, void *ctx)
{
    mock_transport_t *m = (mock_transport_t *)ctx;
    if (!m->rf_send_ok) {
        return false;
    }
    if (m->rf_count < 8u && len <= sizeof(m->rf_frames[0])) {
        memcpy(m->rf_frames[m->rf_count], frame, len);
        m->rf_lens[m->rf_count] = len;
    }
    m->rf_count++;
    return true;
}

static bool mock_pair_start(uint32_t timeout_ms, void *ctx)
{
    mock_transport_t *m = (mock_transport_t *)ctx;
    m->pair_start_calls++;
    m->last_pair_timeout_ms = timeout_ms;
    return m->pair_start_ok;
}

static bool mock_pair_cancel(void *ctx)
{
    mock_transport_t *m = (mock_transport_t *)ctx;
    m->pair_cancel_calls++;
    return m->pair_cancel_ok;
}

static bool mock_pair_clear(void *ctx)
{
    mock_transport_t *m = (mock_transport_t *)ctx;
    m->pair_clear_calls++;
    return m->pair_clear_ok;
}

static void setup_fixture(studio_bridge_t *b,
                          usb_vendor_state_t *vs,
                          mock_transport_t *m)
{
    studio_bridge_ops_t ops;

    memset(vs, 0, sizeof(*vs));
    vs->stream_mask = USB_VSTREAM_OFF;
    vs->period_ms = 50u;
    vs->active_layer = 0u;
    vs->chip_id = 0x85u;
    vs->hw_rev = DONGLE_HW_REV_CODE; /* 0xD2 */
    vs->sysclk_hz = 62400000u;
    vs->scan_hz = DONGLE_SCAN_HZ;
    vs->high_speed = true;

    memset(m, 0, sizeof(*m));
    m->usb_tx_free = 8u;
    m->rf_send_ok = true;
    m->pair_start_ok = true;
    m->pair_cancel_ok = true;
    m->pair_clear_ok = true;

    memset(&ops, 0, sizeof(ops));
    ops.send_usb_vendor = mock_send_usb;
    ops.usb_vendor_tx_free = mock_usb_tx_free;
    ops.send_rf_ctrl = mock_send_rf_ctrl;
    ops.rf_pair_start = mock_pair_start;
    ops.rf_pair_cancel = mock_pair_cancel;
    ops.rf_pair_clear_bond = mock_pair_clear;
    ops.ctx = m;

    CHECK(studio_bridge_init(b, vs, &ops));
}

static void make_usb_req(uint8_t req[USB_VENDOR_PKT_SIZE], uint8_t cmd, uint8_t tag)
{
    memset(req, 0, USB_VENDOR_PKT_SIZE);
    req[0] = USB_VENDOR_MAGIC;
    req[1] = USB_VENDOR_VERSION;
    req[2] = cmd;
    req[3] = tag;
}

static uint16_t read_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void test_ping_get_info_and_rf_pair(void)
{
    studio_bridge_t b;
    usb_vendor_state_t vs;
    mock_transport_t m;
    studio_bridge_rf_status_t rf;
    uint8_t req[USB_VENDOR_PKT_SIZE];
    const uint8_t peer[6] = { 0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0x66u };

    setup_fixture(&b, &vs, &m);

    memset(&rf, 0, sizeof(rf));
    rf.link_up = true;
    rf.bound = true;
    rf.pair_state = STUDIO_PAIR_BOUND;
    rf.kbd_battery_pct = 87u;
    rf.kbd_active_layer = 2u;
    rf.kbd_vbat_mv = 4085u;
    rf.kbd_charging = true;
    rf.kbd_usb_present = true;
    rf.rx_loss_count = 3u;
    rf.rx_packets = 123456u;
    memcpy(rf.peer_addr, peer, sizeof(peer));
    studio_bridge_set_rf_status(&b, &rf);

    CHECK(studio_bridge_get_conn_state(&b, false) == DONGLE_STATE_UNCONFIGURED);
    CHECK(studio_bridge_get_conn_state(&b, true) == DONGLE_STATE_CONNECTED);

    /* 1. CMD_PING */
    make_usb_req(req, USB_VMSG_CMD_PING, 0xA1u);
    req[4] = 0xCAu;
    req[5] = 0xFEu;
    req[6] = 0xBAu;
    req[7] = 0xBEu;
    CHECK(studio_bridge_handle_usb_out(&b, req, 100u));
    CHECK(m.usb_count == 1u);
    CHECK(m.usb_pkts[0][2] == USB_VMSG_RSP_PONG);
    CHECK(m.usb_pkts[0][3] == 0xA1u);
    CHECK(m.usb_pkts[0][4] == USB_VERR_OK);
    CHECK(m.usb_pkts[0][8] == 0xCAu && m.usb_pkts[0][11] == 0xBEu);
    CHECK(m.usb_pkts[0][14] == STUDIO_BRIDGE_PROTO_REV);
    CHECK((m.usb_pkts[0][15] & STUDIO_RF_FLAG_LINK_UP) != 0u);
    CHECK((m.usb_pkts[0][15] & STUDIO_RF_FLAG_KBD_CHARGING) != 0u);
    CHECK(m.usb_pkts[0][16] == (uint8_t)STUDIO_PAIR_BOUND);
    CHECK(m.usb_pkts[0][17] == 87u);
    CHECK(read_u16(m.usb_pkts[0] + 18u) == 4085u);

    /* 2. CMD_GET_INFO */
    make_usb_req(req, USB_VMSG_CMD_GET_INFO, 0xA2u);
    CHECK(studio_bridge_handle_usb_out(&b, req, 105u));
    CHECK(m.usb_count == 2u);
    CHECK(m.usb_pkts[1][2] == USB_VMSG_RSP_INFO);
    CHECK(m.usb_pkts[1][3] == 0xA2u);
    CHECK(m.usb_pkts[1][5] == 0x85u);
    CHECK(m.usb_pkts[1][6] == 0xD2u); /* Dongle hw_rev */
    CHECK(m.usb_pkts[1][7] == HALL_KEYS);
    CHECK(m.usb_pkts[1][8] == HALL_LAYERS);
    CHECK(read_u32(m.usb_pkts[1] + 12u) == 62400000u);
    CHECK(read_u16(m.usb_pkts[1] + 16u) == 8000u);
    CHECK(m.usb_pkts[1][20] == STUDIO_BRIDGE_PROTO_REV);
    CHECK((m.usb_pkts[1][21] & (STUDIO_RF_FLAG_LINK_UP | STUDIO_RF_FLAG_BOUND)) ==
          (STUDIO_RF_FLAG_LINK_UP | STUDIO_RF_FLAG_BOUND));
    CHECK(m.usb_pkts[1][22] == (uint8_t)STUDIO_PAIR_BOUND);
    CHECK(m.usb_pkts[1][23] == 87u);
    CHECK(m.usb_pkts[1][24] == 2u);
    CHECK(read_u16(m.usb_pkts[1] + 26u) == 4085u);
    CHECK(read_u16(m.usb_pkts[1] + 28u) == 3u);
    CHECK(read_u32(m.usb_pkts[1] + 30u) == 123456u);
    CHECK(memcmp(m.usb_pkts[1] + 34u, peer, 6u) == 0);

    /* 3. RF_PAIR_START / CANCEL / CLEAR */
    make_usb_req(req, STUDIO_VMSG_CMD_RF_CTRL, 0xB1u);
    req[4] = STUDIO_RF_SUBCMD_PAIR_START;
    req[5] = 0x88u; /* 5000 ms = 0x1388 */
    req[6] = 0x13u;
    CHECK(studio_bridge_handle_usb_out(&b, req, 110u));
    CHECK(m.pair_start_calls == 1u);
    CHECK(m.last_pair_timeout_ms == 5000u);
    CHECK(m.usb_pkts[2][2] == STUDIO_VMSG_RSP_RF_CTRL);
    CHECK(m.usb_pkts[2][4] == USB_VERR_OK);
    CHECK(m.usb_pkts[2][6] == (uint8_t)STUDIO_PAIR_PAIRING);
    CHECK(studio_bridge_get_conn_state(&b, true) == DONGLE_STATE_PAIRING);

    make_usb_req(req, STUDIO_VMSG_CMD_RF_CTRL, 0xB2u);
    req[4] = STUDIO_RF_SUBCMD_PAIR_CANCEL;
    CHECK(studio_bridge_handle_usb_out(&b, req, 120u));
    CHECK(m.pair_cancel_calls == 1u);
    CHECK(m.usb_pkts[3][4] == USB_VERR_OK);
    CHECK(m.usb_pkts[3][6] == (uint8_t)STUDIO_PAIR_BOUND);

    make_usb_req(req, STUDIO_VMSG_CMD_RF_CTRL, 0xB3u);
    req[4] = STUDIO_RF_SUBCMD_PAIR_CLEAR;
    CHECK(studio_bridge_handle_usb_out(&b, req, 130u));
    CHECK(m.pair_clear_calls == 1u);
    CHECK(m.usb_pkts[4][4] == USB_VERR_OK);
    CHECK(m.usb_pkts[4][6] == (uint8_t)STUDIO_PAIR_IDLE);
    CHECK(studio_bridge_get_conn_state(&b, true) == DONGLE_STATE_DISCONNECTED);
}

static void test_proto_ctrl_and_set_layer_rf_roundtrip(void)
{
    studio_bridge_t b;
    usb_vendor_state_t vs;
    mock_transport_t m;
    studio_bridge_rf_status_t rf;
    uint8_t req[USB_VENDOR_PKT_SIZE];
    uint8_t rsp_rf[16];
    size_t written = 0u;
    uint8_t dec_type = 0u;
    uint16_t dec_tx = 0u;
    uint8_t dec_data[32];
    uint8_t dec_len = 0u;

    setup_fixture(&b, &vs, &m);

    /* RF bagli degilken CMD_PROTO_CTRL ve CMD_SET_LAYER reddedilmeli */
    make_usb_req(req, USB_VMSG_CMD_SET_LAYER, 0x10u);
    req[4] = 1u;
    CHECK(studio_bridge_handle_usb_out(&b, req, 10u));
    CHECK(m.usb_count == 1u);
    CHECK(m.usb_pkts[0][2] == USB_VMSG_RSP_ERROR);
    CHECK(m.usb_pkts[0][4] == USB_VMSG_CMD_SET_LAYER);
    CHECK(m.usb_pkts[0][5] == STUDIO_VERR_RF_OFFLINE);
    CHECK(m.rf_count == 0u);

    /* RF bagli hale getir */
    memset(&rf, 0, sizeof(rf));
    rf.link_up = true;
    rf.bound = true;
    rf.pair_state = STUDIO_PAIR_BOUND;
    rf.kbd_battery_pct = 95u;
    studio_bridge_set_rf_status(&b, &rf);

    /* 1. CMD_PROTO_CTRL (tur 1 isik profili: idx + 7 bayt) -> RF cercevesi */
    {
        const uint8_t light_payload[8] = { 0u, 2u, 255u, 128u, 64u, 80u, 50u, 0x04u };
        make_usb_req(req, USB_VMSG_CMD_PROTO_CTRL, 0x21u);
        CHECK(proto_control_encode(req + 5u, USB_VENDOR_PKT_SIZE - 5u, &written,
                                   STUDIO_PCTRL_LIGHT_PROFILE, 0x1234u,
                                   light_payload, sizeof(light_payload)));
        req[4] = (uint8_t)written;

        CHECK(studio_bridge_handle_usb_out(&b, req, 100u));
        /* Aninda USB yaniti verilmemeli; RF tur 5 yaniti beklenmeli */
        CHECK(m.usb_count == 1u);
        CHECK(m.rf_count == 1u);
        CHECK(studio_bridge_pending_count(&b) == 1u);

        CHECK(proto_control_decode(m.rf_frames[0], m.rf_lens[0], &dec_type, &dec_tx,
                                   dec_data, sizeof(dec_data), &dec_len));
        CHECK(dec_type == STUDIO_PCTRL_LIGHT_PROFILE);
        CHECK(dec_tx == 0x1234u);
        CHECK(dec_len == sizeof(light_payload));
        CHECK(memcmp(dec_data, light_payload, sizeof(light_payload)) == 0);

        /* Klavyeden tur 5 uygulama sonucu RF uzerinden donuyor */
        {
            const uint8_t app_res[2] = { USB_VERR_OK, 0xAAu };
            CHECK(proto_control_encode(rsp_rf, sizeof(rsp_rf), &written,
                                       STUDIO_PCTRL_APP_RESULT, 0x1234u,
                                       app_res, sizeof(app_res)));
            CHECK(studio_bridge_on_rf_ctrl_frame(&b, rsp_rf, written));
            CHECK(studio_bridge_pending_count(&b) == 0u);
            CHECK(m.usb_count == 2u);
            CHECK(m.usb_pkts[1][2] == USB_VMSG_RSP_PROTO_CTRL);
            CHECK(m.usb_pkts[1][3] == 0x21u);
            CHECK(m.usb_pkts[1][4] == USB_VERR_OK);
            CHECK(proto_control_decode(m.usb_pkts[1] + 6u, m.usb_pkts[1][5],
                                       &dec_type, &dec_tx,
                                       dec_data, sizeof(dec_data), &dec_len));
            CHECK(dec_type == STUDIO_PCTRL_APP_RESULT);
            CHECK(dec_tx == 0x1234u);
            CHECK(dec_len == 2u);
            CHECK(dec_data[0] == USB_VERR_OK && dec_data[1] == 0xAAu);

            /* Yinelenen tur 5 yaniti yoksayilmali */
            CHECK(!studio_bridge_on_rf_ctrl_frame(&b, rsp_rf, written));
            CHECK(m.usb_count == 2u);
        }
    }

    /* 2. CMD_SET_LAYER -> RF tur 2 cercevesi -> tur 5 ile RSP_SET_LAYER */
    make_usb_req(req, USB_VMSG_CMD_SET_LAYER, 0x33u);
    req[4] = 3u;
    CHECK(studio_bridge_handle_usb_out(&b, req, 200u));
    CHECK(m.rf_count == 2u);
    CHECK(studio_bridge_pending_count(&b) == 1u);

    CHECK(proto_control_decode(m.rf_frames[1], m.rf_lens[1], &dec_type, &dec_tx,
                               dec_data, sizeof(dec_data), &dec_len));
    CHECK(dec_type == STUDIO_PCTRL_ACTIVE_LAYER);
    CHECK(dec_len == 1u && dec_data[0] == 3u);

    {
        uint8_t ok = USB_VERR_OK;
        CHECK(proto_control_encode(rsp_rf, sizeof(rsp_rf), &written,
                                   STUDIO_PCTRL_APP_RESULT, dec_tx, &ok, 1u));
        CHECK(studio_bridge_on_rf_ctrl_frame(&b, rsp_rf, written));
        CHECK(m.usb_count == 3u);
        CHECK(m.usb_pkts[2][2] == USB_VMSG_RSP_SET_LAYER);
        CHECK(m.usb_pkts[2][3] == 0x33u);
        CHECK(m.usb_pkts[2][4] == USB_VERR_OK);
        CHECK(m.usb_pkts[2][5] == 3u);
        CHECK(vs.active_layer == 3u);
        CHECK(b.rf.kbd_active_layer == 3u);
    }

    /* 3. CMD_PROTO_CTRL tur 2 (aktif katman) ve tur 3 (Studio komutu) basarili gidis-donus */
    {
        const uint8_t layer_arg = 1u;
        const uint8_t studio_cmd[4] = { 0x07u, 0x01u, 0x02u, 0x03u };

        make_usb_req(req, USB_VMSG_CMD_PROTO_CTRL, 0x3Au);
        CHECK(proto_control_encode(req + 5u, USB_VENDOR_PKT_SIZE - 5u, &written,
                                   STUDIO_PCTRL_ACTIVE_LAYER, 0x2222u, &layer_arg, 1u));
        req[4] = (uint8_t)written;
        CHECK(studio_bridge_handle_usb_out(&b, req, 300u));

        make_usb_req(req, USB_VMSG_CMD_PROTO_CTRL, 0x3Bu);
        CHECK(proto_control_encode(req + 5u, USB_VENDOR_PKT_SIZE - 5u, &written,
                                   STUDIO_PCTRL_STUDIO_CMD, 0x3333u,
                                   studio_cmd, sizeof(studio_cmd)));
        req[4] = (uint8_t)written;
        CHECK(studio_bridge_handle_usb_out(&b, req, 305u));
        CHECK(studio_bridge_pending_count(&b) == 2u);

        /* Tur 3 yaniti once gelebilir (tx_id eslesmesi) */
        {
            const uint8_t res3[3] = { USB_VERR_OK, 0x55u, 0x66u };
            CHECK(proto_control_encode(rsp_rf, sizeof(rsp_rf), &written,
                                       STUDIO_PCTRL_APP_RESULT, 0x3333u, res3, sizeof(res3)));
            CHECK(studio_bridge_on_rf_ctrl_frame(&b, rsp_rf, written));
            CHECK(m.usb_pkts[3][2] == USB_VMSG_RSP_PROTO_CTRL);
            CHECK(m.usb_pkts[3][3] == 0x3Bu);
            CHECK(m.usb_pkts[3][4] == USB_VERR_OK);
        }
        {
            uint8_t ok = USB_VERR_OK;
            CHECK(studio_bridge_on_rf_ctrl_result(&b, 0x2222u, &ok, 1u));
            CHECK(m.usb_pkts[4][2] == USB_VMSG_RSP_PROTO_CTRL);
            CHECK(m.usb_pkts[4][3] == 0x3Au);
            CHECK(vs.active_layer == 1u);
            CHECK(b.rf.kbd_active_layer == 1u);
        }
        CHECK(studio_bridge_pending_count(&b) == 0u);
    }

    /* 4. Hosttan tur 5 (APP_RESULT) ve bozuk baslik reddi */
    {
        uint8_t bad_arg = USB_VERR_OK;
        make_usb_req(req, USB_VMSG_CMD_PROTO_CTRL, 0x3Cu);
        CHECK(proto_control_encode(req + 5u, USB_VENDOR_PKT_SIZE - 5u, &written,
                                   STUDIO_PCTRL_APP_RESULT, 0x4444u, &bad_arg, 1u));
        req[4] = (uint8_t)written;
        CHECK(studio_bridge_handle_usb_out(&b, req, 350u));
        CHECK(m.usb_pkts[5][2] == USB_VMSG_RSP_ERROR);
        CHECK(m.usb_pkts[5][5] == USB_VERR_BAD_ARG);

        make_usb_req(req, USB_VMSG_CMD_PING, 0x3Du);
        req[0] = 0x00u;
        CHECK(studio_bridge_handle_usb_out(&b, req, 355u));
        CHECK(m.usb_pkts[6][2] == USB_VMSG_RSP_ERROR);
        CHECK(m.usb_pkts[6][5] == USB_VERR_BAD_HEADER);
    }

    /* 5. CMD_PROTO_CTRL (tur 4 profil parcasi) zaman asimi testi */
    studio_bridge_set_ctrl_timeout(&b, 250u);
    {
        const uint8_t chunk_payload[6] = { 0u, 0x00u, 0x01u, 0x00u, 0x00u, 0x5Au };
        make_usb_req(req, USB_VMSG_CMD_PROTO_CTRL, 0x44u);
        CHECK(proto_control_encode(req + 5u, USB_VENDOR_PKT_SIZE - 5u, &written,
                                   STUDIO_PCTRL_PROFILE_CHUNK, 0x5555u,
                                   chunk_payload, sizeof(chunk_payload)));
        req[4] = (uint8_t)written;

        CHECK(studio_bridge_handle_usb_out(&b, req, 1000u));
        CHECK(studio_bridge_pending_count(&b) == 1u);
        studio_bridge_poll(&b, 1200u);
        CHECK(studio_bridge_pending_count(&b) == 1u);
        studio_bridge_poll(&b, 1250u);
        CHECK(studio_bridge_pending_count(&b) == 0u);
        CHECK(m.usb_count == 8u);
        CHECK(m.usb_pkts[7][2] == USB_VMSG_RSP_PROTO_CTRL);
        CHECK(m.usb_pkts[7][3] == 0x44u);
        CHECK(m.usb_pkts[7][4] == STUDIO_VERR_TIMEOUT);
    }
}

static void test_rf_3part_telemetry_to_vendor_bin_and_text(void)
{
    studio_bridge_t b;
    usb_vendor_state_t vs;
    mock_transport_t m;
    uint8_t req[USB_VENDOR_PKT_SIZE];
    proto_fast fp;
    usb_vendor_telem_bin_t bin_out;
    usb_vendor_text_rx_t text_rx;
    char text_buf[256];
    size_t text_len = 0u;
    bool text_done = false;
    unsigned i;

    setup_fixture(&b, &vs, &m);

    /* Stream yapilandir: BIN + TEXT, period = 100 ms */
    make_usb_req(req, USB_VMSG_CMD_STREAM_CFG, 0x51u);
    req[4] = USB_VSTREAM_BOTH;
    req[5] = 100u;
    req[6] = 0u;
    CHECK(studio_bridge_handle_usb_out(&b, req, 10u));
    CHECK(m.usb_count == 1u);
    CHECK(vs.stream_mask == USB_VSTREAM_BOTH);
    CHECK(vs.period_ms == 100u);

    /* Slot 5 (seq=5): pil %82, charging=1, usb=1, vbat=4120 mV */
    memset(&fp, 0, sizeof(fp));
    fp.seq = 5u;
    fp.keys = 0x0A05u; /* tus 0,2,9,11 */
    fp.slot[0] = 82u;
    fp.slot[1] = 0x03u; /* charging | usb */
    fp.slot[2] = (uint8_t)(4120u & 0xFFu);
    fp.slot[3] = (uint8_t)(4120u >> 8);
    CHECK(!studio_bridge_feed_rf_fast(&b, &fp, 20u));

    /* 3 parcali telemetri: seq 9 (slot 1), seq 10 (slot 2), seq 11 (slot 3) */
    fp.seq = 9u;
    fp.keys = 0x0203u;
    fp.slot[0] = 10u; fp.slot[1] = 20u; fp.slot[2] = 30u; fp.slot[3] = 40u;
    CHECK(!studio_bridge_feed_rf_fast(&b, &fp, 21u));

    fp.seq = 10u;
    fp.slot[0] = 50u; fp.slot[1] = 60u; fp.slot[2] = 70u; fp.slot[3] = 80u;
    CHECK(!studio_bridge_feed_rf_fast(&b, &fp, 22u));

    fp.seq = 11u;
    fp.slot[0] = 90u; fp.slot[1] = 100u; fp.slot[2] = 200u; fp.slot[3] = 255u;
    CHECK(studio_bridge_feed_rf_fast(&b, &fp, 23u));

    /* Ilk gonderim hemen poll(23) ile tetiklenmeli (TEXT parcalari + 1 BIN) */
    m.usb_count = 0u;
    studio_bridge_poll(&b, 23u);
    CHECK(m.usb_count >= 3u);

    /* Son paket USB_VMSG_TELEMETRY_BIN olmali, oncekiler TELEMETRY_TEXT parcalari */
    usb_vendor_text_rx_reset(&text_rx);
    for (i = 0u; i + 1u < m.usb_count; i++) {
        CHECK(m.usb_pkts[i][2] == USB_VMSG_TELEMETRY_TEXT);
        text_done = usb_vendor_text_rx_feed(&text_rx, m.usb_pkts[i],
                                            text_buf, sizeof(text_buf), &text_len);
        CHECK(text_done == (i + 2u == m.usb_count));
    }
    CHECK(text_done);
    CHECK(strstr(text_buf, "VBAT=4120") != NULL);
    CHECK(strstr(text_buf, "BAT=82") != NULL);
    CHECK(strstr(text_buf, "MASK=0203") != NULL);

    CHECK(usb_vendor_decode_telem_bin(m.usb_pkts[m.usb_count - 1u], &bin_out));
    CHECK(bin_out.time_ms == 23u);
    CHECK(bin_out.vbat_mv == 4120u);
    CHECK(bin_out.active_mask == 0x0203u);
    CHECK((bin_out.flags & USB_VFLAG_CHARGING) != 0u);
    CHECK((bin_out.flags & USB_VFLAG_VBUS_PRESENT) != 0u);
    CHECK((bin_out.flags & USB_VFLAG_USB_HIGH_SPEED) != 0u);
    CHECK(bin_out.pos[0] == 10u && bin_out.pos[5] == 60u &&
          bin_out.pos[10] == 200u && bin_out.pos[11] == 255u);

    /* period_ms=100 dolmadan yeni goruntu gonderilmemeli */
    m.usb_count = 0u;
    {
        studio_bridge_rf_telem_t snap;
        memset(&snap, 0, sizeof(snap));
        snap.active_mask = 0x0001u;
        snap.vbat_mv = 4110u;
        snap.battery_pct = 81u;
        snap.pos[0] = 250u;
        CHECK(studio_bridge_on_rf_telemetry(&b, &snap, 80u));
        studio_bridge_poll(&b, 80u);
        CHECK(m.usb_count == 0u);

        /* t=123 (>= 23 + 100) olunca gonderilmeli */
        studio_bridge_poll(&b, 123u);
        CHECK(m.usb_count >= 2u);
        CHECK(usb_vendor_decode_telem_bin(m.usb_pkts[m.usb_count - 1u], &bin_out));
        CHECK(bin_out.active_mask == 0x0001u);
        CHECK(bin_out.pos[0] == 250u);
        CHECK(bin_out.vbat_mv == 4110u);
    }

    /* Bozuk parca dizisi: araya giren paket birlestirmeyi iptal etmeli */
    fp.seq = 17u; /* slot 1 */
    CHECK(!studio_bridge_feed_rf_fast(&b, &fp, 130u));
    fp.seq = 19u; /* slot 3 (18 atladi) */
    CHECK(!studio_bridge_feed_rf_fast(&b, &fp, 131u));
}

static void test_rf_status_mapping_and_error_paths(void)
{
    static const uint8_t rf_in[5]  = { 0u, 1u, 2u, 3u, 4u };
    static const uint8_t usb_out[5] = { USB_VERR_OK, USB_VERR_BAD_ARG, USB_VERR_UNSUPPORTED,
                                        STUDIO_VERR_BUSY, STUDIO_VERR_TIMEOUT };
    unsigned i;

    for (i = 0u; i < 6u; i++) {
        studio_bridge_t b; usb_vendor_state_t vs; mock_transport_t m;
        uint8_t req[USB_VENDOR_PKT_SIZE];
        uint8_t st = (i < 5u) ? rf_in[i] : 0x7Fu;       /* 0x7F bilinmeyen */
        uint8_t want = (i < 5u) ? usb_out[i] : USB_VERR_BAD_ARG;
        uint8_t frame[PROTO_CONTROL_HEADER_SIZE + 1u];
        size_t written = 0u;
        uint16_t tx;

        setup_fixture(&b, &vs, &m);
        b.rf.link_up = true;

        /* SET_LAYER yolu */
        make_usb_req(req, USB_VMSG_CMD_SET_LAYER, 0x70u);
        req[4] = 1u;
        CHECK(studio_bridge_handle_usb_out(&b, req, 10u));
        tx = b.pending_ctrl[0].tx_id;
        CHECK(studio_bridge_on_rf_ctrl_result(&b, tx, &st, 1u));
        if (want == USB_VERR_OK) {
            CHECK(m.usb_pkts[0][2] == USB_VMSG_RSP_SET_LAYER);
            CHECK(m.usb_pkts[0][4] == USB_VERR_OK);
        } else {
            CHECK(m.usb_pkts[0][2] == USB_VMSG_RSP_ERROR);
            CHECK(m.usb_pkts[0][5] == want);
        }

        /* PROTO_CTRL yolu: rsp[4] eslenir, gomulu ham yuk korunur */
        make_usb_req(req, USB_VMSG_CMD_PROTO_CTRL, 0x71u);
        CHECK(proto_control_encode(frame, sizeof(frame), &written,
                                   STUDIO_PCTRL_STUDIO_CMD, 0x0777u, &st, 1u));
        memcpy(req + 5u, frame, written);
        req[4] = (uint8_t)written;
        CHECK(studio_bridge_handle_usb_out(&b, req, 20u));
        CHECK(studio_bridge_on_rf_ctrl_result(&b, 0x0777u, &st, 1u));
        CHECK(m.usb_pkts[1][2] == USB_VMSG_RSP_PROTO_CTRL);
        CHECK(m.usb_pkts[1][4] == want);
        {
            uint8_t pt = 0u, pd[8], pl = 0u; uint16_t id = 0u;
            CHECK(proto_control_decode(m.usb_pkts[1] + 6u, m.usb_pkts[1][5], &pt, &id, pd, sizeof(pd), &pl));
            CHECK(pl == 1u && pd[0] == st); /* ham yuk degismez */
        }
        CHECK(studio_bridge_pending_count(&b) == 0u);
    }
}

static void test_ep4_full_retry_and_disconnect_and_rx_timeout(void)
{
    studio_bridge_t b; usb_vendor_state_t vs; mock_transport_t m;
    uint8_t req[USB_VENDOR_PKT_SIZE];
    uint8_t ok = 0u;
    uint16_t tx;

    /* A. EP4 doluyken gelen yanit kaybolmaz; TX acilinca poll() teslim eder */
    setup_fixture(&b, &vs, &m);
    b.rf.link_up = true;
    make_usb_req(req, USB_VMSG_CMD_SET_LAYER, 0x80u);
    req[4] = 2u;
    CHECK(studio_bridge_handle_usb_out(&b, req, 100u));
    tx = b.pending_ctrl[0].tx_id;
    m.usb_full = true;
    CHECK(studio_bridge_on_rf_ctrl_result(&b, tx, &ok, 1u));
    CHECK(m.usb_count == 0u);
    CHECK(studio_bridge_pending_count(&b) == 1u);   /* slot silinmedi */
    CHECK(b.pending_ctrl[0].rsp_pending);
    CHECK(studio_bridge_tx_drop_count(&b) == 1u);
    studio_bridge_poll(&b, 200u);                    /* hala dolu */
    CHECK(m.usb_count == 0u && studio_bridge_pending_count(&b) == 1u);
    /* zaman asimi bekleyen yanitin ustune yazmaz */
    studio_bridge_poll(&b, 100u + 5000u);
    CHECK(m.usb_count == 0u && b.pending_ctrl[0].rsp_pending);
    /* ayni tx_id ile tekrar gelen sonuc eslesmez */
    CHECK(!studio_bridge_on_rf_ctrl_result(&b, tx, &ok, 1u));
    m.usb_full = false;
    studio_bridge_poll(&b, 6000u);
    CHECK(m.usb_count == 1u);
    CHECK(m.usb_pkts[0][2] == USB_VMSG_RSP_SET_LAYER && m.usb_pkts[0][3] == 0x80u);
    CHECK(studio_bridge_pending_count(&b) == 0u);

    /* B. Zaman asimi yanitinin da EP4 dolu iken kaybolmamasi */
    setup_fixture(&b, &vs, &m);
    b.rf.link_up = true;
    make_usb_req(req, USB_VMSG_CMD_SET_LAYER, 0x81u);
    req[4] = 1u;
    CHECK(studio_bridge_handle_usb_out(&b, req, 0u));
    m.usb_full = true;
    studio_bridge_poll(&b, 1500u);
    CHECK(studio_bridge_pending_count(&b) == 1u && b.pending_ctrl[0].rsp_pending);
    m.usb_full = false;
    studio_bridge_poll(&b, 1501u);
    CHECK(m.usb_count == 1u && m.usb_pkts[0][2] == USB_VMSG_RSP_ERROR);
    CHECK(m.usb_pkts[0][5] == STUDIO_VERR_TIMEOUT && m.usb_pkts[0][3] == 0x81u);
    CHECK(studio_bridge_pending_count(&b) == 0u);

    /* C. Kopma bekleyen slotu hemen RF_OFFLINE ile kapatir (tam EP4'te bekletir) */
    setup_fixture(&b, &vs, &m);
    b.rf.link_up = true;
    make_usb_req(req, USB_VMSG_CMD_SET_LAYER, 0x82u);
    req[4] = 1u;
    CHECK(studio_bridge_handle_usb_out(&b, req, 0u));
    studio_bridge_on_rf_disconnect(&b);
    CHECK(m.usb_count == 1u && m.usb_pkts[0][2] == USB_VMSG_RSP_ERROR);
    CHECK(m.usb_pkts[0][5] == STUDIO_VERR_RF_OFFLINE && m.usb_pkts[0][3] == 0x82u);
    CHECK(studio_bridge_pending_count(&b) == 0u);

    setup_fixture(&b, &vs, &m);
    b.rf.link_up = true;
    make_usb_req(req, USB_VMSG_CMD_SET_LAYER, 0x83u);
    req[4] = 1u;
    CHECK(studio_bridge_handle_usb_out(&b, req, 0u));
    m.usb_full = true;
    studio_bridge_on_rf_disconnect(&b);
    CHECK(studio_bridge_pending_count(&b) == 1u && b.pending_ctrl[0].rsp_pending);
    m.usb_full = false;
    studio_bridge_poll(&b, 10u);
    CHECK(m.usb_count == 1u && m.usb_pkts[0][5] == STUDIO_VERR_RF_OFFLINE);
    CHECK(studio_bridge_pending_count(&b) == 0u);

    /* D. RF alim zaman asimi: varsayilan kapali, ayarliyken link dusurulur */
    setup_fixture(&b, &vs, &m);
    {
        studio_bridge_rf_telem_t snap;
        memset(&snap, 0, sizeof(snap));
        CHECK(studio_bridge_on_rf_telemetry(&b, &snap, 1000u));
        CHECK(b.rf.link_up);
        studio_bridge_poll(&b, 900000u);
        CHECK(b.rf.link_up);                         /* 0 = kapali */
        studio_bridge_set_rx_timeout(&b, 500u);
        studio_bridge_poll(&b, 900000u + 0u);
        CHECK(!b.rf.link_up);
    }

    /* E. Gecersiz paket: tx_drop artmaz; kuyruk dolu iken yerel komut: artar */
    setup_fixture(&b, &vs, &m);
    make_usb_req(req, USB_VMSG_CMD_PING, 0x90u);
    req[0] = 0u;
    CHECK(studio_bridge_handle_usb_out(&b, req, 0u));
    CHECK(studio_bridge_tx_drop_count(&b) == 0u);
    m.usb_full = true;
    make_usb_req(req, USB_VMSG_CMD_PING, 0x91u);
    CHECK(!studio_bridge_handle_usb_out(&b, req, 0u));
    CHECK(studio_bridge_tx_drop_count(&b) == 1u);
}

int main(void)
{
    test_ping_get_info_and_rf_pair();
    test_proto_ctrl_and_set_layer_rf_roundtrip();
    test_rf_3part_telemetry_to_vendor_bin_and_text();
    test_rf_status_mapping_and_error_paths();
    test_ep4_full_retry_and_disconnect_and_rx_timeout();

    if (g_failures != 0) {
        fprintf(stderr, "test_studio_bridge: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_studio_bridge: ALL PASSED\n");
    return 0;
}
