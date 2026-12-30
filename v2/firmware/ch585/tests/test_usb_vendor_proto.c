#include "usb_vendor_proto.h"
#include "key_pipeline.h"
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
    uint8_t pkts[16][USB_VENDOR_PKT_SIZE];
    size_t  count;
    size_t  abort_after; /* SIZE_MAX ise iptal yok */
} chunk_capture_t;

static bool capture_emit_cb(const uint8_t pkt[USB_VENDOR_PKT_SIZE], void *ctx)
{
    chunk_capture_t *cap = (chunk_capture_t *)ctx;
    if (cap->count >= cap->abort_after) {
        return false;
    }
    if (cap->count < 16u) {
        memcpy(cap->pkts[cap->count], pkt, USB_VENDOR_PKT_SIZE);
    }
    cap->count++;
    return true;
}

static void test_telem_bin_roundtrip_and_errors(void)
{
    usb_vendor_telem_bin_t in;
    usb_vendor_telem_bin_t out;
    uint8_t pkt[USB_VENDOR_PKT_SIZE];
    unsigned i;

    memset(&in, 0, sizeof(in));
    in.seq = 0xA7u;
    in.time_ms = 0x12345678u;
    in.vana_mv = 3305u;
    in.vbat_mv = 4185u;
    in.active_mask = 0x0A53u;
    in.flags = USB_VFLAG_CHARGING | USB_VFLAG_VBUS_PRESENT |
               USB_VFLAG_USB_HIGH_SPEED | USB_VFLAG_STREAM_BIN;
    in.active_layer = 2u;
    for (i = 0u; i < HALL_KEYS; i++) {
        in.adc[i] = (uint16_t)(1800u + i * 111u);
        in.pos[i] = (uint8_t)(i * 21u);
    }

    memset(pkt, 0xCC, sizeof(pkt));
    CHECK(usb_vendor_encode_telem_bin(&in, pkt));
    CHECK(pkt[0] == USB_VENDOR_MAGIC);
    CHECK(pkt[1] == USB_VENDOR_VERSION);
    CHECK(pkt[2] == USB_VMSG_TELEMETRY_BIN);
    CHECK(pkt[3] == in.seq);

    /* Ayrilmis baytlar (52..63) daima 0 olmali */
    for (i = 52u; i < USB_VENDOR_PKT_SIZE; i++) {
        CHECK(pkt[i] == 0u);
    }

    memset(&out, 0x55, sizeof(out));
    CHECK(usb_vendor_decode_telem_bin(pkt, &out));
    CHECK(out.seq == in.seq);
    CHECK(out.time_ms == in.time_ms);
    CHECK(out.vana_mv == in.vana_mv);
    CHECK(out.vbat_mv == in.vbat_mv);
    CHECK(out.active_mask == in.active_mask);
    CHECK(out.flags == in.flags);
    CHECK(out.active_layer == in.active_layer);
    for (i = 0u; i < HALL_KEYS; i++) {
        CHECK(out.adc[i] == in.adc[i]);
        CHECK(out.pos[i] == in.pos[i]);
    }

    /* Bozuk magic / version / type reddi */
    pkt[0] = 0x00u;
    CHECK(!usb_vendor_decode_telem_bin(pkt, &out));
    pkt[0] = USB_VENDOR_MAGIC;

    pkt[1] = 0x02u;
    CHECK(!usb_vendor_decode_telem_bin(pkt, &out));
    pkt[1] = USB_VENDOR_VERSION;

    pkt[2] = USB_VMSG_TELEMETRY_TEXT;
    CHECK(!usb_vendor_decode_telem_bin(pkt, &out));

    /* NULL kontrolleri */
    CHECK(!usb_vendor_encode_telem_bin(NULL, pkt));
    CHECK(!usb_vendor_encode_telem_bin(&in, NULL));
    CHECK(!usb_vendor_decode_telem_bin(NULL, &out));
    CHECK(!usb_vendor_decode_telem_bin(pkt, NULL));
}

static void check_text_roundtrip(const char *src, size_t src_len, uint8_t seq)
{
    chunk_capture_t cap;
    usb_vendor_text_rx_t rx;
    char reassembled[512];
    size_t out_len = 0u;
    size_t expected_chunks = (src_len + USB_VENDOR_TEXT_CHUNK_MAX - 1u) / USB_VENDOR_TEXT_CHUNK_MAX;
    size_t emitted;
    size_t i;

    memset(&cap, 0, sizeof(cap));
    cap.abort_after = (size_t)-1;
    emitted = usb_vendor_emit_text_chunks(src, src_len, seq, capture_emit_cb, &cap);
    CHECK(emitted == expected_chunks);
    CHECK(cap.count == expected_chunks);

    usb_vendor_text_rx_reset(&rx);
    memset(reassembled, 0x5A, sizeof(reassembled));

    for (i = 0u; i < cap.count; i++) {
        const uint8_t *p = cap.pkts[i];
        uint8_t plen = (uint8_t)(p[5] & USB_VENDOR_TEXT_LEN_MASK);
        bool eof = (p[5] & USB_VENDOR_TEXT_FLAG_EOF) != 0u;
        bool done;
        size_t b;

        CHECK(p[0] == USB_VENDOR_MAGIC);
        CHECK(p[1] == USB_VENDOR_VERSION);
        CHECK(p[2] == USB_VMSG_TELEMETRY_TEXT);
        CHECK(p[3] == seq);
        CHECK(p[4] == (uint8_t)i);
        CHECK(eof == (i + 1u == cap.count));
        if (i + 1u < cap.count) {
            CHECK(plen == USB_VENDOR_TEXT_CHUNK_MAX);
        } else {
            CHECK(plen > 0u && plen <= USB_VENDOR_TEXT_CHUNK_MAX);
        }
        for (b = 6u + plen; b < USB_VENDOR_PKT_SIZE; b++) {
            CHECK(p[b] == 0u);
        }

        done = usb_vendor_text_rx_feed(&rx, p, reassembled, sizeof(reassembled), &out_len);
        CHECK(done == (i + 1u == cap.count));
    }

    CHECK(out_len == src_len);
    CHECK(reassembled[src_len] == '\0');
    CHECK(memcmp(reassembled, src, src_len) == 0);
}

static void test_text_telemetry_chunks_and_boundaries(void)
{
    key_pipeline_t kp;
    adc_scan_frame_t frame;
    uint16_t adc[HALL_KEYS];
    char line[256];
    size_t line_len;
    unsigned i;

    CHECK(key_pipeline_init_default(&kp, 2000u, 800, 50u, 10u, 0u));
    for (i = 0u; i < HALL_KEYS; i++) {
        adc[i] = 2000u;
        frame.key_raw[i] = (uint16_t)(2000u + i * 3u);
    }
    adc[1] = 2800u;
    adc[7] = 2450u;
    frame.key_raw[1] = 2800u;
    frame.key_raw[7] = 2450u;
    frame.vana_mv = 3310u;
    frame.vbat_mv = 4120u;

    CHECK(key_pipeline_step(&kp, adc, 9000u));
    line_len = key_pipeline_format_telemetry(&kp, &frame, 987654u, true, false, line, sizeof(line));
    CHECK(line_len > 100u);
    CHECK(line_len == strlen(line));

    /* Gercek seri telemetri satiriyla gidis-donus (3 parca olmali) */
    check_text_roundtrip(line, line_len, 0x33u);

    /* 58 B sinir testleri: 1, 57, 58, 59, 116, 117 bayt */
    {
        char pattern[120];
        for (i = 0u; i < sizeof(pattern); i++) {
            pattern[i] = (char)('A' + (i % 26u));
        }
        check_text_roundtrip(pattern, 1u, 1u);
        check_text_roundtrip(pattern, 57u, 2u);
        check_text_roundtrip(pattern, 58u, 3u);
        check_text_roundtrip(pattern, 59u, 4u);
        check_text_roundtrip(pattern, 116u, 5u);
        check_text_roundtrip(pattern, 117u, 6u);
    }
}

static void test_text_rx_errors_and_emit_abort(void)
{
    chunk_capture_t cap;
    usb_vendor_text_rx_t rx;
    char msg[140];
    char out_buf[256];
    char tiny_buf[64];
    size_t out_len = 999u;
    size_t emitted;
    unsigned i;

    for (i = 0u; i < sizeof(msg); i++) {
        msg[i] = (char)('0' + (i % 10u));
    }

    /* 140 B -> 3 parca (58 + 58 + 24) */
    memset(&cap, 0, sizeof(cap));
    cap.abort_after = (size_t)-1;
    emitted = usb_vendor_emit_text_chunks(msg, sizeof(msg), 7u, capture_emit_cb, &cap);
    CHECK(emitted == 3u);

    /* Parca kaybi: parca 0 sonrasinda parca 2 -> hata ve reset */
    usb_vendor_text_rx_reset(&rx);
    CHECK(!usb_vendor_text_rx_feed(&rx, cap.pkts[0], out_buf, sizeof(out_buf), &out_len));
    CHECK(rx.active);
    CHECK(!usb_vendor_text_rx_feed(&rx, cap.pkts[2], out_buf, sizeof(out_buf), &out_len));
    CHECK(!rx.active);
    CHECK(rx.len == 0u);

    /* Sira disi parca: parca 1 ile baslama -> hata ve reset */
    usb_vendor_text_rx_reset(&rx);
    CHECK(!usb_vendor_text_rx_feed(&rx, cap.pkts[1], out_buf, sizeof(out_buf), &out_len));
    CHECK(!rx.active);

    /* Degisen seq: parca 0 seq=7, parca 1 seq=8 -> hata ve reset */
    {
        uint8_t bad_seq_pkt[USB_VENDOR_PKT_SIZE];
        memcpy(bad_seq_pkt, cap.pkts[1], sizeof(bad_seq_pkt));
        bad_seq_pkt[3] = 8u;

        usb_vendor_text_rx_reset(&rx);
        CHECK(!usb_vendor_text_rx_feed(&rx, cap.pkts[0], out_buf, sizeof(out_buf), &out_len));
        CHECK(rx.active);
        CHECK(!usb_vendor_text_rx_feed(&rx, bad_seq_pkt, out_buf, sizeof(out_buf), &out_len));
        CHECK(!rx.active);
        CHECK(rx.len == 0u);
    }

    /* Gecersiz parca uzunlugu (> 58) -> hata ve reset */
    {
        uint8_t bad_len_pkt[USB_VENDOR_PKT_SIZE];
        memcpy(bad_len_pkt, cap.pkts[1], sizeof(bad_len_pkt));
        bad_len_pkt[5] = 59u;

        usb_vendor_text_rx_reset(&rx);
        CHECK(!usb_vendor_text_rx_feed(&rx, cap.pkts[0], out_buf, sizeof(out_buf), &out_len));
        CHECK(rx.active);
        CHECK(!usb_vendor_text_rx_feed(&rx, bad_len_pkt, out_buf, sizeof(out_buf), &out_len));
        CHECK(!rx.active);
    }

    /* Kucuk hedef tamponu (64 B tampona 58 + 58 sigmaz) -> temiz reset */
    usb_vendor_text_rx_reset(&rx);
    CHECK(!usb_vendor_text_rx_feed(&rx, cap.pkts[0], tiny_buf, sizeof(tiny_buf), &out_len));
    CHECK(rx.active);
    CHECK(!usb_vendor_text_rx_feed(&rx, cap.pkts[1], tiny_buf, sizeof(tiny_buf), &out_len));
    CHECK(!rx.active);
    CHECK(rx.len == 0u);

    /* Yarida kesilen emit (2. cagrida false donerse 1 parca sayilmali) */
    memset(&cap, 0, sizeof(cap));
    cap.abort_after = 1u;
    emitted = usb_vendor_emit_text_chunks(msg, sizeof(msg), 7u, capture_emit_cb, &cap);
    CHECK(emitted == 1u);
    CHECK(cap.count == 1u);

    /* Bos/NULL emit ve feed kontrolleri */
    CHECK(usb_vendor_emit_text_chunks(NULL, 10u, 0u, capture_emit_cb, &cap) == 0u);
    CHECK(usb_vendor_emit_text_chunks(msg, 0u, 0u, capture_emit_cb, &cap) == 0u);
    CHECK(usb_vendor_emit_text_chunks(msg, 10u, 0u, NULL, &cap) == 0u);
    CHECK(!usb_vendor_text_rx_feed(NULL, cap.pkts[0], out_buf, sizeof(out_buf), &out_len));
    CHECK(!usb_vendor_text_rx_feed(&rx, NULL, out_buf, sizeof(out_buf), &out_len));
    CHECK(!usb_vendor_text_rx_feed(&rx, cap.pkts[0], NULL, sizeof(out_buf), &out_len));
    CHECK(!usb_vendor_text_rx_feed(&rx, cap.pkts[0], out_buf, 0u, &out_len));
    CHECK(!usb_vendor_text_rx_feed(&rx, cap.pkts[0], out_buf, sizeof(out_buf), NULL));
}

typedef struct {
    bool     allow_layer;
    uint8_t  last_layer;
    unsigned layer_calls;
    bool     proto_ok;
    uint8_t  proto_status;
    uint8_t  last_ptype;
    uint16_t last_tx_id;
    uint8_t  last_pdata[54];
    uint8_t  last_plen;
    unsigned proto_calls;
    uint8_t  profile_blob[HALL_PROFILE_SIZE + 4u];
    unsigned read_profile_calls;
} mock_cb_ctx_t;

static bool mock_on_set_layer(uint8_t layer, void *ctx)
{
    mock_cb_ctx_t *m = (mock_cb_ctx_t *)ctx;
    m->layer_calls++;
    m->last_layer = layer;
    return m->allow_layer;
}

static bool mock_on_proto_ctrl(uint8_t type, uint16_t tx_id,
                               const uint8_t *data, uint8_t len,
                               uint8_t *out_status, void *ctx)
{
    mock_cb_ctx_t *m = (mock_cb_ctx_t *)ctx;
    m->proto_calls++;
    m->last_ptype = type;
    m->last_tx_id = tx_id;
    m->last_plen = len;
    if (len > 0u && len <= sizeof(m->last_pdata)) {
        memcpy(m->last_pdata, data, len);
    }
    *out_status = m->proto_status;
    return m->proto_ok;
}

static void init_req(uint8_t req[USB_VENDOR_PKT_SIZE], uint8_t cmd, uint8_t tag)
{
    memset(req, 0, USB_VENDOR_PKT_SIZE);
    req[0] = USB_VENDOR_MAGIC;
    req[1] = USB_VENDOR_VERSION;
    req[2] = cmd;
    req[3] = tag;
}

static void mock_rgb_frame(bool enabled, const uint8_t *rgb, void *ctx)
{
    uint8_t *capture = ctx;
    capture[0] = enabled;
    memcpy(capture + 1, rgb, 36u);
}

static bool mock_on_read_profile(uint16_t offset, uint8_t req_len,
                                 uint8_t *out_buf, uint8_t *out_len,
                                 uint16_t *out_total_len, void *ctx)
{
    mock_cb_ctx_t *m = (mock_cb_ctx_t *)ctx;
    uint16_t total = (uint16_t)sizeof(m->profile_blob);
    uint16_t rem;
    uint8_t take;

    m->read_profile_calls++;
    if (offset >= total || req_len == 0u || req_len > 48u) {
        return false;
    }
    rem  = (uint16_t)(total - offset);
    take = (rem < (uint16_t)req_len) ? (uint8_t)rem : req_len;
    memcpy(out_buf, m->profile_blob + offset, take);
    *out_len       = take;
    *out_total_len = total;
    return true;
}

static void test_studio_commands(void)
{
    usb_vendor_state_t st;
    mock_cb_ctx_t mctx;
    usb_vendor_callbacks_t cb = {0};
    uint8_t req[USB_VENDOR_PKT_SIZE];
    uint8_t rsp[USB_VENDOR_PKT_SIZE];

    memset(&st, 0, sizeof(st));
    st.stream_mask = USB_VSTREAM_BIN;
    st.period_ms = 20u;
    st.active_layer = 1u;
    st.chip_id = 0x85u;
    st.hw_rev = 0x21u;
    st.sysclk_hz = 60000000u;
    st.scan_hz = 8000u;
    st.high_speed = true;

    memset(&mctx, 0, sizeof(mctx));
    mctx.allow_layer = true;
    mctx.proto_ok = true;
    mctx.proto_status = USB_VERR_OK;

    cb.on_set_layer = mock_on_set_layer;
    cb.on_proto_ctrl = mock_on_proto_ctrl;
    cb.ctx = &mctx;

    uint8_t captured[37] = {0};
    init_req(req, USB_VMSG_CMD_SET_RGB_FRAME, 0x42u);
    req[4] = 1u;
    for (size_t i = 5; i < 41; ++i) req[i] = (uint8_t)i;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_ERROR && rsp[5] == USB_VERR_UNSUPPORTED);
    cb.on_rgb_frame = mock_rgb_frame;
    cb.ctx = captured;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_SET_RGB_FRAME && rsp[3] == 0x42u);
    CHECK(rsp[4] == USB_VERR_OK && rsp[5] == 1u);
    CHECK(memcmp(captured, req + 4, sizeof(captured)) == 0);
    req[4] = 0u;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[5] == 0u && captured[0] == 0u);
    req[4] = 2u;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_ERROR && rsp[5] == USB_VERR_BAD_ARG);
    cb.ctx = &mctx;

    /* 1. CMD_PING */
    init_req(req, USB_VMSG_CMD_PING, 0x11u);
    req[4] = 0xDEu;
    req[5] = 0xADu;
    req[6] = 0xBEu;
    req[7] = 0xEFu;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[0] == USB_VENDOR_MAGIC && rsp[1] == USB_VENDOR_VERSION);
    CHECK(rsp[2] == USB_VMSG_RSP_PONG);
    CHECK(rsp[3] == 0x11u);
    CHECK(rsp[4] == USB_VERR_OK);
    CHECK(rsp[5] == 1u); /* high_speed */
    CHECK(rsp[6] == 1u); /* active_layer */
    CHECK(rsp[7] == USB_VSTREAM_BIN);
    CHECK(rsp[8] == 0xDEu && rsp[9] == 0xADu && rsp[10] == 0xBEu && rsp[11] == 0xEFu);
    CHECK(((uint16_t)rsp[12] | ((uint16_t)rsp[13] << 8)) == 8000u);

    /* 2. CMD_STREAM_CFG (gecerli + gecersiz mode/period) */
    init_req(req, USB_VMSG_CMD_STREAM_CFG, 0x22u);
    req[4] = USB_VSTREAM_BOTH;
    req[5] = 0xFAu; /* 250 ms = 0x00FA */
    req[6] = 0x00u;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_STREAM_CFG);
    CHECK(rsp[3] == 0x22u);
    CHECK(rsp[4] == USB_VERR_OK);
    CHECK(rsp[5] == USB_VSTREAM_BOTH);
    CHECK(((uint16_t)rsp[6] | ((uint16_t)rsp[7] << 8)) == 250u);
    CHECK(st.stream_mask == USB_VSTREAM_BOTH);
    CHECK(st.period_ms == 250u);

    /* period == 0 mevcut period_ms'yi korumali */
    init_req(req, USB_VMSG_CMD_STREAM_CFG, 0x23u);
    req[4] = USB_VSTREAM_TEXT;
    req[5] = 0u;
    req[6] = 0u;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_STREAM_CFG);
    CHECK(st.stream_mask == USB_VSTREAM_TEXT);
    CHECK(st.period_ms == 250u);

    /* Gecersiz mode */
    init_req(req, USB_VMSG_CMD_STREAM_CFG, 0x24u);
    req[4] = 0x04u;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_ERROR);
    CHECK(rsp[4] == USB_VMSG_CMD_STREAM_CFG);
    CHECK(rsp[5] == USB_VERR_BAD_ARG);
    CHECK(st.stream_mask == USB_VSTREAM_TEXT);

    /* Gecersiz period (> 5000 ms) */
    init_req(req, USB_VMSG_CMD_STREAM_CFG, 0x25u);
    req[4] = USB_VSTREAM_BIN;
    req[5] = (uint8_t)(5001u & 0xFFu);
    req[6] = (uint8_t)(5001u >> 8);
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_ERROR);
    CHECK(rsp[5] == USB_VERR_BAD_ARG);
    CHECK(st.stream_mask == USB_VSTREAM_TEXT);
    CHECK(st.period_ms == 250u);

    /* 3. CMD_GET_INFO */
    init_req(req, USB_VMSG_CMD_GET_INFO, 0x33u);
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_INFO);
    CHECK(rsp[3] == 0x33u);
    CHECK(rsp[4] == USB_VERR_OK);
    CHECK(rsp[5] == 0x85u);
    CHECK(rsp[6] == 0x21u);
    CHECK(rsp[7] == HALL_KEYS);
    CHECK(rsp[8] == HALL_LAYERS);
    CHECK(rsp[9] == st.active_layer);
    CHECK(rsp[10] == 1u);
    CHECK(rsp[11] == st.stream_mask);
    {
        uint32_t clk = (uint32_t)rsp[12] | ((uint32_t)rsp[13] << 8) |
                       ((uint32_t)rsp[14] << 16) | ((uint32_t)rsp[15] << 24);
        uint16_t shz = (uint16_t)rsp[16] | ((uint16_t)rsp[17] << 8);
        uint16_t pms = (uint16_t)rsp[18] | ((uint16_t)rsp[19] << 8);
        CHECK(clk == 60000000u);
        CHECK(shz == 8000u);
        CHECK(pms == 250u);
    }

    /* 4. CMD_SET_LAYER (kabul, red, gecersiz katman) */
    init_req(req, USB_VMSG_CMD_SET_LAYER, 0x44u);
    req[4] = 3u;
    mctx.allow_layer = true;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_SET_LAYER);
    CHECK(rsp[4] == USB_VERR_OK);
    CHECK(rsp[5] == 3u);
    CHECK(st.active_layer == 3u);
    CHECK(mctx.layer_calls == 1u && mctx.last_layer == 3u);

    mctx.allow_layer = false;
    req[4] = 0u;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_ERROR);
    CHECK(rsp[4] == USB_VMSG_CMD_SET_LAYER);
    CHECK(rsp[5] == USB_VERR_BAD_ARG);
    CHECK(st.active_layer == 3u);

    req[4] = HALL_LAYERS; /* gecersiz katman */
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_ERROR);
    CHECK(rsp[5] == USB_VERR_BAD_ARG);
    CHECK(st.active_layer == 3u);

    /* Callback olmadan CMD_SET_LAYER kabul edilmeli */
    req[4] = 2u;
    CHECK(usb_vendor_handle_command(&st, NULL, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_SET_LAYER);
    CHECK(st.active_layer == 2u);

    /* 5. CMD_PROTO_CTRL */
    {
        uint8_t payload[4] = { 0x10u, 0x20u, 0x30u, 0x40u };
        size_t written = 0u;
        uint8_t dec_type = 0u;
        uint16_t dec_tx = 0u;
        uint8_t dec_data[16];
        uint8_t dec_len = 0u;

        init_req(req, USB_VMSG_CMD_PROTO_CTRL, 0x55u);
        CHECK(proto_control_encode(req + 5u, USB_VENDOR_PKT_SIZE - 5u, &written,
                                   2u, 0xBEEFu, payload, sizeof(payload)));
        req[4] = (uint8_t)written;

        mctx.proto_ok = true;
        mctx.proto_status = USB_VERR_OK;
        CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
        CHECK(mctx.proto_calls == 1u);
        CHECK(mctx.last_ptype == 2u);
        CHECK(mctx.last_tx_id == 0xBEEFu);
        CHECK(mctx.last_plen == sizeof(payload));
        CHECK(memcmp(mctx.last_pdata, payload, sizeof(payload)) == 0);

        CHECK(rsp[2] == USB_VMSG_RSP_PROTO_CTRL);
        CHECK(rsp[3] == 0x55u);
        CHECK(rsp[4] == USB_VERR_OK);
        CHECK(rsp[5] >= PROTO_CONTROL_HEADER_SIZE + 1u);
        CHECK(proto_control_decode(rsp + 6u, rsp[5], &dec_type, &dec_tx,
                                   dec_data, sizeof(dec_data), &dec_len));
        CHECK(dec_type == 5u);
        CHECK(dec_tx == 0xBEEFu);
        CHECK(dec_len == 1u);
        CHECK(dec_data[0] == USB_VERR_OK);

        /* Callback NULL iken status = USB_VERR_UNSUPPORTED olmali */
        CHECK(usb_vendor_handle_command(&st, NULL, req, rsp));
        CHECK(rsp[2] == USB_VMSG_RSP_PROTO_CTRL);
        CHECK(rsp[4] == USB_VERR_UNSUPPORTED);
        CHECK(proto_control_decode(rsp + 6u, rsp[5], &dec_type, &dec_tx,
                                   dec_data, sizeof(dec_data), &dec_len));
        CHECK(dec_type == 5u && dec_tx == 0xBEEFu && dec_len == 1u);
        CHECK(dec_data[0] == USB_VERR_UNSUPPORTED);

        /* Gecersiz gomulu uzunluk */
        req[4] = 4u;
        CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
        CHECK(rsp[2] == USB_VMSG_RSP_ERROR);
        CHECK(rsp[5] == USB_VERR_BAD_ARG);
    }

    /* 6. Bozuk baslik -> USB_VERR_BAD_HEADER */
    init_req(req, USB_VMSG_CMD_PING, 0x66u);
    req[0] = 0x00u;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_ERROR);
    CHECK(rsp[3] == 0x66u);
    CHECK(rsp[4] == USB_VMSG_CMD_PING);
    CHECK(rsp[5] == USB_VERR_BAD_HEADER);

    init_req(req, USB_VMSG_CMD_GET_INFO, 0x67u);
    req[1] = 0x99u;
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_ERROR);
    CHECK(rsp[4] == USB_VMSG_CMD_GET_INFO);
    CHECK(rsp[5] == USB_VERR_BAD_HEADER);

    /* 7. Bilinmeyen komut -> USB_VERR_UNKNOWN_CMD */
    init_req(req, 0x7Eu, 0x77u);
    CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
    CHECK(rsp[2] == USB_VMSG_RSP_ERROR);
    CHECK(rsp[3] == 0x77u);
    CHECK(rsp[4] == 0x7Eu);
    CHECK(rsp[5] == USB_VERR_UNKNOWN_CMD);

    /* 8. NULL ve req==rsp (yerinde cagri) parametreleri */
    CHECK(!usb_vendor_handle_command(NULL, &cb, req, rsp));
    CHECK(!usb_vendor_handle_command(&st, &cb, NULL, rsp));
    CHECK(!usb_vendor_handle_command(&st, &cb, req, NULL));
    CHECK(!usb_vendor_handle_command(&st, &cb, req, req));

    /* 9. CMD_READ_PROFILE (0x15 -> 0x95) */
    {
        uint8_t read_back[HALL_PROFILE_SIZE + 4u];
        uint16_t off;
        uint8_t tag = 0x80u;
        size_t i;

        for (i = 0u; i < sizeof(mctx.profile_blob); i++) {
            mctx.profile_blob[i] = (uint8_t)((i * 37u + 0xA5u) & 0xFFu);
        }

        /* Callback yokken -> USB_VERR_UNSUPPORTED */
        init_req(req, USB_VMSG_CMD_READ_PROFILE, tag++);
        req[4] = 0u;
        req[5] = 0u;
        req[6] = 48u;
        CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
        CHECK(rsp[2] == USB_VMSG_RSP_ERROR && rsp[5] == USB_VERR_UNSUPPORTED);

        cb.on_read_profile = mock_on_read_profile;

        /* Gecersiz req_len (0 ve 49) -> USB_VERR_BAD_ARG */
        init_req(req, USB_VMSG_CMD_READ_PROFILE, tag++);
        req[4] = 0u; req[5] = 0u; req[6] = 0u;
        CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
        CHECK(rsp[2] == USB_VMSG_RSP_ERROR && rsp[5] == USB_VERR_BAD_ARG);

        init_req(req, USB_VMSG_CMD_READ_PROFILE, tag++);
        req[4] = 0u; req[5] = 0u; req[6] = 49u;
        CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
        CHECK(rsp[2] == USB_VMSG_RSP_ERROR && rsp[5] == USB_VERR_BAD_ARG);

        /* Sinir disi offset (772) -> USB_VERR_BAD_ARG */
        init_req(req, USB_VMSG_CMD_READ_PROFILE, tag++);
        req[4] = (uint8_t)(772u & 0xFFu);
        req[5] = (uint8_t)(772u >> 8);
        req[6] = 48u;
        CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
        CHECK(rsp[2] == USB_VMSG_RSP_ERROR && rsp[5] == USB_VERR_BAD_ARG);

        /* Tum 772 bayti 48 B parcalarla geri oku */
        memset(read_back, 0, sizeof(read_back));
        for (off = 0u; off < sizeof(read_back); off = (uint16_t)(off + 48u)) {
            uint16_t exp_total;
            uint16_t exp_off;
            uint8_t clen;
            uint16_t rem = (uint16_t)(sizeof(read_back) - off);
            uint8_t expected_len = (rem > 48u) ? 48u : (uint8_t)rem;

            init_req(req, USB_VMSG_CMD_READ_PROFILE, tag++);
            req[4] = (uint8_t)(off & 0xFFu);
            req[5] = (uint8_t)(off >> 8);
            req[6] = 48u;

            CHECK(usb_vendor_handle_command(&st, &cb, req, rsp));
            CHECK(rsp[2] == USB_VMSG_RSP_READ_PROFILE);
            CHECK(rsp[4] == USB_VERR_OK);
            exp_total = (uint16_t)rsp[5] | ((uint16_t)rsp[6] << 8);
            exp_off   = (uint16_t)rsp[7] | ((uint16_t)rsp[8] << 8);
            clen      = rsp[9];
            CHECK(exp_total == (uint16_t)sizeof(read_back));
            CHECK(exp_off == off);
            CHECK(clen == expected_len);
            memcpy(read_back + off, rsp + 10u, clen);
        }
        CHECK(memcmp(read_back, mctx.profile_blob, sizeof(read_back)) == 0);
    }
}

int main(void)
{
    test_telem_bin_roundtrip_and_errors();
    test_text_telemetry_chunks_and_boundaries();
    test_text_rx_errors_and_emit_abort();
    test_studio_commands();

    if (g_failures != 0) {
        fprintf(stderr, "test_usb_vendor_proto: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_usb_vendor_proto: ALL PASSED\n");
    return 0;
}
