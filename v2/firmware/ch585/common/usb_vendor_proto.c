#include "usb_vendor_proto.h"
#include <string.h>

/* 16 B baslik + 12*2 B ADC + 12 B POS = 52 B <= 64 B */
typedef char check_telem_bin_fits[(16u + (HALL_KEYS * 3u) <= USB_VENDOR_PKT_SIZE) ? 1 : -1];

static void put_u16_le(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put_u32_le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint16_t get_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

bool usb_vendor_encode_telem_bin(const usb_vendor_telem_bin_t *in,
                                 uint8_t out[USB_VENDOR_PKT_SIZE])
{
    unsigned i;

    if (!in || !out) {
        return false;
    }

    memset(out, 0, USB_VENDOR_PKT_SIZE);
    out[0] = USB_VENDOR_MAGIC;
    out[1] = USB_VENDOR_VERSION;
    out[2] = USB_VMSG_TELEMETRY_BIN;
    out[3] = in->seq;

    put_u32_le(out + 4,  in->time_ms);
    put_u16_le(out + 8,  in->vana_mv);
    put_u16_le(out + 10, in->vbat_mv);
    put_u16_le(out + 12, in->active_mask);
    out[14] = in->flags;
    out[15] = in->active_layer;

    for (i = 0u; i < HALL_KEYS; i++) {
        put_u16_le(out + 16u + (i * 2u), in->adc[i]);
    }
    memcpy(out + 40u, in->pos, HALL_KEYS);

    return true;
}

bool usb_vendor_decode_telem_bin(const uint8_t in[USB_VENDOR_PKT_SIZE],
                                 usb_vendor_telem_bin_t *out)
{
    unsigned i;

    if (!in || !out) {
        return false;
    }
    if (in[0] != USB_VENDOR_MAGIC ||
        in[1] != USB_VENDOR_VERSION ||
        in[2] != USB_VMSG_TELEMETRY_BIN) {
        return false;
    }

    out->seq          = in[3];
    out->time_ms      = get_u32_le(in + 4);
    out->vana_mv      = get_u16_le(in + 8);
    out->vbat_mv      = get_u16_le(in + 10);
    out->active_mask  = get_u16_le(in + 12);
    out->flags        = in[14];
    out->active_layer = in[15];

    for (i = 0u; i < HALL_KEYS; i++) {
        out->adc[i] = get_u16_le(in + 16u + (i * 2u));
    }
    memcpy(out->pos, in + 40u, HALL_KEYS);

    return true;
}

size_t usb_vendor_emit_text_chunks(const char *text,
                                   size_t text_len,
                                   uint8_t seq,
                                   bool (*emit)(const uint8_t pkt[USB_VENDOR_PKT_SIZE], void *ctx),
                                   void *ctx)
{
    size_t offset = 0u;
    size_t chunks = 0u;
    uint8_t idx = 0u;

    if (!text || text_len == 0u || !emit || text_len > (256u * USB_VENDOR_TEXT_CHUNK_MAX)) {
        return 0u;
    }

    while (offset < text_len) {
        uint8_t pkt[USB_VENDOR_PKT_SIZE];
        size_t rem = text_len - offset;
        size_t take = (rem > USB_VENDOR_TEXT_CHUNK_MAX) ? USB_VENDOR_TEXT_CHUNK_MAX : rem;
        bool is_last = (offset + take >= text_len);

        memset(pkt, 0, sizeof(pkt));
        pkt[0] = USB_VENDOR_MAGIC;
        pkt[1] = USB_VENDOR_VERSION;
        pkt[2] = USB_VMSG_TELEMETRY_TEXT;
        pkt[3] = seq;
        pkt[4] = idx;
        pkt[5] = (uint8_t)(take | (is_last ? USB_VENDOR_TEXT_FLAG_EOF : 0u));
        memcpy(pkt + 6u, text + offset, take);

        if (!emit(pkt, ctx)) {
            break;
        }
        offset += take;
        chunks++;
        idx++;
        if (idx == 0u && !is_last) {
            break; /* 256 parca (~14.8 KB) ustu sinir korumasi */
        }
    }

    return chunks;
}

void usb_vendor_text_rx_reset(usb_vendor_text_rx_t *rx)
{
    if (rx) {
        memset(rx, 0, sizeof(*rx));
    }
}

bool usb_vendor_text_rx_feed(usb_vendor_text_rx_t *rx,
                             const uint8_t pkt[USB_VENDOR_PKT_SIZE],
                             char *out_buf,
                             size_t out_cap,
                             size_t *out_len)
{
    uint8_t seq;
    uint8_t idx;
    uint8_t len;
    bool eof;

    if (!rx || !pkt || !out_buf || out_cap == 0u || !out_len) {
        return false;
    }
    if (pkt[0] != USB_VENDOR_MAGIC ||
        pkt[1] != USB_VENDOR_VERSION ||
        pkt[2] != USB_VMSG_TELEMETRY_TEXT) {
        return false;
    }

    seq = pkt[3];
    idx = pkt[4];
    len = (uint8_t)(pkt[5] & USB_VENDOR_TEXT_LEN_MASK);
    eof = (pkt[5] & USB_VENDOR_TEXT_FLAG_EOF) != 0u;

    if (len > USB_VENDOR_TEXT_CHUNK_MAX) {
        usb_vendor_text_rx_reset(rx);
        return false;
    }

    if (idx == 0u) {
        rx->seq            = seq;
        rx->expected_chunk = 0u;
        rx->active         = true;
        rx->len            = 0u;
    } else if (!rx->active || seq != rx->seq || idx != rx->expected_chunk) {
        usb_vendor_text_rx_reset(rx);
        return false;
    }

    if (rx->len >= out_cap || (size_t)len >= (out_cap - rx->len)) {
        usb_vendor_text_rx_reset(rx);
        return false;
    }

    if (len > 0u) {
        memcpy(out_buf + rx->len, pkt + 6u, len);
        rx->len += len;
    }
    rx->expected_chunk++;

    if (eof) {
        out_buf[rx->len] = '\0';
        *out_len = rx->len;
        usb_vendor_text_rx_reset(rx);
        return true;
    }

    return false;
}

static void make_error(uint8_t rsp[USB_VENDOR_PKT_SIZE], uint8_t tag, uint8_t orig_cmd, uint8_t err)
{
    memset(rsp, 0, USB_VENDOR_PKT_SIZE);
    rsp[0] = USB_VENDOR_MAGIC;
    rsp[1] = USB_VENDOR_VERSION;
    rsp[2] = USB_VMSG_RSP_ERROR;
    rsp[3] = tag;
    rsp[4] = orig_cmd;
    rsp[5] = err;
}

bool usb_vendor_handle_command(usb_vendor_state_t *st,
                               const usb_vendor_callbacks_t *cb,
                               const uint8_t req[USB_VENDOR_PKT_SIZE],
                               uint8_t rsp[USB_VENDOR_PKT_SIZE])
{
    uint8_t cmd;
    uint8_t tag;

    if (!st || !req || !rsp || req == rsp) {
        return false;
    }

    tag = req[3];
    cmd = req[2];

    if (req[0] != USB_VENDOR_MAGIC || req[1] != USB_VENDOR_VERSION) {
        make_error(rsp, tag, cmd, USB_VERR_BAD_HEADER);
        return true;
    }

    memset(rsp, 0, USB_VENDOR_PKT_SIZE);
    rsp[0] = USB_VENDOR_MAGIC;
    rsp[1] = USB_VENDOR_VERSION;
    rsp[3] = tag;

    switch (cmd) {
        case USB_VMSG_CMD_PING:
            rsp[2] = USB_VMSG_RSP_PONG;
            rsp[4] = USB_VERR_OK;
            rsp[5] = st->high_speed ? 1u : 0u;
            rsp[6] = st->active_layer;
            rsp[7] = st->stream_mask;
            /* 4 baytlik echo token (req[4..7] -> rsp[8..11]) */
            memcpy(rsp + 8u, req + 4u, 4u);
            put_u16_le(rsp + 12u, st->scan_hz);
            return true;

        case USB_VMSG_CMD_STREAM_CFG: {
            uint8_t mode = req[4];
            uint16_t period = get_u16_le(req + 5u);

            if ((mode & (uint8_t)~USB_VSTREAM_BOTH) != 0u) {
                make_error(rsp, tag, cmd, USB_VERR_BAD_ARG);
                return true;
            }
            if (period != 0u) {
                if (period > 5000u) {
                    make_error(rsp, tag, cmd, USB_VERR_BAD_ARG);
                    return true;
                }
                st->period_ms = period;
            }
            st->stream_mask = mode;

            rsp[2] = USB_VMSG_RSP_STREAM_CFG;
            rsp[4] = USB_VERR_OK;
            rsp[5] = st->stream_mask;
            put_u16_le(rsp + 6u, st->period_ms);
            return true;
        }

        case USB_VMSG_CMD_GET_INFO:
            rsp[2]  = USB_VMSG_RSP_INFO;
            rsp[4]  = USB_VERR_OK;
            rsp[5]  = st->chip_id;
            rsp[6]  = st->hw_rev;
            rsp[7]  = HALL_KEYS;
            rsp[8]  = HALL_LAYERS;
            rsp[9]  = st->active_layer;
            rsp[10] = st->high_speed ? 1u : 0u;
            rsp[11] = st->stream_mask;
            put_u32_le(rsp + 12u, st->sysclk_hz);
            put_u16_le(rsp + 16u, st->scan_hz);
            put_u16_le(rsp + 18u, st->period_ms);
            return true;

        case USB_VMSG_CMD_SET_LAYER: {
            uint8_t layer = req[4];
            if (layer >= HALL_LAYERS) {
                make_error(rsp, tag, cmd, USB_VERR_BAD_ARG);
                return true;
            }
            if (cb && cb->on_set_layer) {
                if (!cb->on_set_layer(layer, cb->ctx)) {
                    make_error(rsp, tag, cmd, USB_VERR_BAD_ARG);
                    return true;
                }
            }
            st->active_layer = layer;
            rsp[2] = USB_VMSG_RSP_SET_LAYER;
            rsp[4] = USB_VERR_OK;
            rsp[5] = st->active_layer;
            return true;
        }

        case USB_VMSG_CMD_READ_PROFILE: {
            uint16_t offset = get_u16_le(req + 4u);
            uint8_t req_len = req[6];
            uint8_t chunk_len = 0u;
            uint16_t total_len = 0u;
            uint8_t chunk_buf[48];

            if (!cb || !cb->on_read_profile) {
                make_error(rsp, tag, cmd, USB_VERR_UNSUPPORTED);
                return true;
            }
            if (req_len == 0u || req_len > 48u) {
                make_error(rsp, tag, cmd, USB_VERR_BAD_ARG);
                return true;
            }
            if (!cb->on_read_profile(offset, req_len, chunk_buf, &chunk_len, &total_len, cb->ctx) ||
                chunk_len == 0u || chunk_len > req_len || chunk_len > 48u) {
                make_error(rsp, tag, cmd, USB_VERR_BAD_ARG);
                return true;
            }

            rsp[2] = USB_VMSG_RSP_READ_PROFILE;
            rsp[4] = USB_VERR_OK;
            put_u16_le(rsp + 5u, total_len);
            put_u16_le(rsp + 7u, offset);
            rsp[9] = chunk_len;
            memcpy(rsp + 10u, chunk_buf, chunk_len);
            return true;
        }

        case USB_VMSG_CMD_SET_RGB_FRAME:
            if (req[4] > 1u) {
                make_error(rsp, tag, cmd, USB_VERR_BAD_ARG);
                return true;
            }
            if (!cb || !cb->on_rgb_frame) {
                make_error(rsp, tag, cmd, USB_VERR_UNSUPPORTED);
                return true;
            }
            cb->on_rgb_frame(req[4] != 0u, req + 5, cb->ctx);
            rsp[2] = USB_VMSG_RSP_SET_RGB_FRAME;
            rsp[4] = USB_VERR_OK;
            rsp[5] = req[4];
            return true;

        case USB_VMSG_CMD_PROTO_CTRL: {
            /* req[4] = gomulu proto_control uzunlugu (5..59), req[5..] = proto_control cercevesi */
            uint8_t flen = req[4];
            uint8_t ptype = 0u;
            uint16_t tx_id = 0u;
            uint8_t pdata[54];
            uint8_t plen = 0u;
            uint8_t status = USB_VERR_OK;
            uint8_t app_result[1];
            size_t written = 0u;

            if (flen < PROTO_CONTROL_HEADER_SIZE || flen > (USB_VENDOR_PKT_SIZE - 5u)) {
                make_error(rsp, tag, cmd, USB_VERR_BAD_ARG);
                return true;
            }
            if (!proto_control_decode(req + 5u, flen, &ptype, &tx_id,
                                      pdata, sizeof(pdata), &plen)) {
                make_error(rsp, tag, cmd, USB_VERR_BAD_ARG);
                return true;
            }

            if (cb && cb->on_proto_ctrl) {
                if (!cb->on_proto_ctrl(ptype, tx_id, pdata, plen, &status, cb->ctx)) {
                    if (status == USB_VERR_OK) {
                        status = USB_VERR_UNSUPPORTED;
                    }
                }
            } else {
                status = USB_VERR_UNSUPPORTED;
            }

            app_result[0] = status;
            rsp[2] = USB_VMSG_RSP_PROTO_CTRL;
            rsp[4] = status;
            if (proto_control_encode(rsp + 6u, USB_VENDOR_PKT_SIZE - 6u, &written,
                                     5u, tx_id, app_result, 1u)) {
                rsp[5] = (uint8_t)written;
            }
            return true;
        }

        default:
            make_error(rsp, tag, cmd, USB_VERR_UNKNOWN_CMD);
            return true;
    }
}
