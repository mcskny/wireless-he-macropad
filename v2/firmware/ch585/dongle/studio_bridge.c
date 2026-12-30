#include "studio_bridge.h"
#include <string.h>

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

static uint8_t build_rf_flags(const studio_bridge_rf_status_t *rf)
{
    uint8_t flags = 0u;
    if (rf->link_up) {
        flags |= STUDIO_RF_FLAG_LINK_UP;
    }
    if (rf->bound) {
        flags |= STUDIO_RF_FLAG_BOUND;
    }
    if (rf->kbd_usb_present) {
        flags |= STUDIO_RF_FLAG_KBD_USB_PRESENT;
    }
    if (rf->kbd_charging) {
        flags |= STUDIO_RF_FLAG_KBD_CHARGING;
    }
    if (rf->pair_state == STUDIO_PAIR_PAIRING) {
        flags |= STUDIO_RF_FLAG_PAIRING;
    }
    return flags;
}

static bool emit_usb_pkt(const studio_bridge_t *b, const uint8_t pkt[USB_VENDOR_PKT_SIZE])
{
    if (!b || !b->ops.send_usb_vendor) {
        return false;
    }
    return b->ops.send_usb_vendor(pkt, b->ops.ctx);
}

static void init_vendor_rsp(uint8_t rsp[USB_VENDOR_PKT_SIZE], uint8_t msg_type, uint8_t tag)
{
    memset(rsp, 0, USB_VENDOR_PKT_SIZE);
    rsp[0] = USB_VENDOR_MAGIC;
    rsp[1] = USB_VENDOR_VERSION;
    rsp[2] = msg_type;
    rsp[3] = tag;
}

/* Klavye RF durum kodu (RF_CTRL_STATUS_*) -> USB/koprü hata kodu. */
static uint8_t rf_status_to_usb_err(uint8_t rf_status)
{
    switch (rf_status) {
        case 0u: return USB_VERR_OK;          /* RF_CTRL_STATUS_OK */
        case 1u: return USB_VERR_BAD_ARG;     /* RF_CTRL_STATUS_BAD_ARG */
        case 2u: return USB_VERR_UNSUPPORTED; /* RF_CTRL_STATUS_UNSUPPORTED */
        case 3u: return STUDIO_VERR_BUSY;     /* RF_CTRL_STATUS_BUSY */
        case 4u: return STUDIO_VERR_TIMEOUT;  /* RF_CTRL_STATUS_TIMEOUT */
        default: return USB_VERR_BAD_ARG;
    }
}

/* EP4 IN'e gonderir; basarisizsa dusen paket sayacini arttirir. */
static bool emit_counted(studio_bridge_t *b, const uint8_t pkt[USB_VENDOR_PKT_SIZE])
{
    bool ok = emit_usb_pkt(b, pkt);
    if (!ok && b) {
        b->usb_tx_drops++;
    }
    return ok;
}

static void build_error_rsp(uint8_t rsp[USB_VENDOR_PKT_SIZE], uint8_t tag, uint8_t orig_cmd, uint8_t err)
{
    init_vendor_rsp(rsp, USB_VMSG_RSP_ERROR, tag);
    rsp[4] = orig_cmd;
    rsp[5] = err;
}

static bool send_error_rsp(studio_bridge_t *b, uint8_t tag, uint8_t orig_cmd, uint8_t err)
{
    uint8_t rsp[USB_VENDOR_PKT_SIZE];
    build_error_rsp(rsp, tag, orig_cmd, err);
    return emit_counted(b, rsp);
}

static void build_proto_ctrl_rsp(uint8_t rsp[USB_VENDOR_PKT_SIZE],
                                 uint8_t tag,
                                 uint8_t status,
                                 uint16_t tx_id,
                                 const uint8_t *result_data,
                                 uint8_t result_len)
{
    uint8_t fallback[1];
    const uint8_t *payload = result_data;
    uint8_t payload_len = result_len;
    size_t written = 0u;
    size_t max_payload = (USB_VENDOR_PKT_SIZE - 6u) - PROTO_CONTROL_HEADER_SIZE;

    init_vendor_rsp(rsp, USB_VMSG_RSP_PROTO_CTRL, tag);
    rsp[4] = status;

    if (!payload || payload_len == 0u) {
        fallback[0] = status;
        payload = fallback;
        payload_len = 1u;
    } else if ((size_t)payload_len > max_payload) {
        payload_len = (uint8_t)max_payload;
    }

    if (proto_control_encode(rsp + 6u, USB_VENDOR_PKT_SIZE - 6u, &written,
                             STUDIO_PCTRL_APP_RESULT, tx_id, payload, payload_len)) {
        rsp[5] = (uint8_t)written;
    }
}

static bool send_proto_ctrl_rsp(studio_bridge_t *b,
                                uint8_t tag,
                                uint8_t status,
                                uint16_t tx_id,
                                const uint8_t *result_data,
                                uint8_t result_len)
{
    uint8_t rsp[USB_VENDOR_PKT_SIZE];
    build_proto_ctrl_rsp(rsp, tag, status, tx_id, result_data, result_len);
    return emit_counted(b, rsp);
}

/* Slot yanitini gonderir; EP4 doluysa slotu silmeden yaniti saklar (poll yeniden dener). */
static bool deliver_slot_rsp(studio_bridge_t *b,
                             studio_bridge_pending_t *slot,
                             const uint8_t pkt[USB_VENDOR_PKT_SIZE])
{
    if (emit_counted(b, pkt)) {
        slot->active = false;
        slot->rsp_pending = false;
        return true;
    }
    memcpy(slot->rsp_pkt, pkt, USB_VENDOR_PKT_SIZE);
    slot->rsp_pending = true;
    return false;
}

static void deliver_slot_error(studio_bridge_t *b, studio_bridge_pending_t *slot, uint8_t err)
{
    uint8_t pkt[USB_VENDOR_PKT_SIZE];
    if (slot->orig_cmd == USB_VMSG_CMD_SET_LAYER) {
        build_error_rsp(pkt, slot->usb_tag, USB_VMSG_CMD_SET_LAYER, err);
    } else {
        build_proto_ctrl_rsp(pkt, slot->usb_tag, err, slot->tx_id, NULL, 0u);
    }
    (void)deliver_slot_rsp(b, slot, pkt);
}

static void populate_rf_ctrl_rsp(const studio_bridge_t *b,
                                 uint8_t tag,
                                 uint8_t status,
                                 uint8_t subcmd,
                                 uint8_t rsp[USB_VENDOR_PKT_SIZE])
{
    init_vendor_rsp(rsp, STUDIO_VMSG_RSP_RF_CTRL, tag);
    rsp[4] = status;
    rsp[5] = subcmd;
    rsp[6] = (uint8_t)b->rf.pair_state;
    rsp[7] = build_rf_flags(&b->rf);
    rsp[8] = b->rf.kbd_battery_pct;
    rsp[9] = b->rf.kbd_active_layer;
    put_u16_le(rsp + 10u, b->rf.kbd_vbat_mv);
    put_u16_le(rsp + 12u, b->rf.rx_loss_count);
    put_u32_le(rsp + 14u, b->rf.rx_packets);
    memcpy(rsp + 18u, b->rf.peer_addr, sizeof(b->rf.peer_addr));
}

static studio_bridge_pending_t *alloc_pending_slot(studio_bridge_t *b)
{
    unsigned i;
    for (i = 0u; i < STUDIO_BRIDGE_MAX_PENDING_CTRL; i++) {
        if (!b->pending_ctrl[i].active) {
            return &b->pending_ctrl[i];
        }
    }
    return NULL;
}

static bool has_pending_tx_id(const studio_bridge_t *b, uint16_t tx_id)
{
    unsigned i;
    for (i = 0u; i < STUDIO_BRIDGE_MAX_PENDING_CTRL; i++) {
        if (b->pending_ctrl[i].active && b->pending_ctrl[i].tx_id == tx_id) {
            return true;
        }
    }
    return false;
}

static uint16_t alloc_unique_tx_id(studio_bridge_t *b)
{
    unsigned guard = STUDIO_BRIDGE_MAX_PENDING_CTRL + 2u;
    while (guard-- > 0u) {
        uint16_t cand = b->next_tx_id++;
        if (cand == 0u) {
            cand = b->next_tx_id++;
        }
        if (!has_pending_tx_id(b, cand)) {
            return cand;
        }
    }
    return b->next_tx_id++;
}

static studio_bridge_pending_t *find_pending_by_tx_id(studio_bridge_t *b, uint16_t tx_id)
{
    unsigned i;
    for (i = 0u; i < STUDIO_BRIDGE_MAX_PENDING_CTRL; i++) {
        if (b->pending_ctrl[i].active && !b->pending_ctrl[i].rsp_pending &&
            b->pending_ctrl[i].tx_id == tx_id) {
            return &b->pending_ctrl[i];
        }
    }
    return NULL;
}

static bool handle_rf_ctrl_cmd(studio_bridge_t *b,
                               const uint8_t req[USB_VENDOR_PKT_SIZE],
                               uint8_t rsp[USB_VENDOR_PKT_SIZE])
{
    uint8_t tag = req[3];
    uint8_t subcmd = req[4];
    uint8_t status = USB_VERR_OK;

    switch (subcmd) {
        case STUDIO_RF_SUBCMD_GET_STATUS:
            break;

        case STUDIO_RF_SUBCMD_PAIR_START: {
            uint32_t to_ms = get_u16_le(req + 5u);
            if (to_ms == 0u) {
                to_ms = STUDIO_BRIDGE_DEFAULT_PAIR_TO_MS;
            }
            if (!b->ops.rf_pair_start) {
                status = USB_VERR_UNSUPPORTED;
            } else if (b->ops.rf_pair_start(to_ms, b->ops.ctx)) {
                b->rf.pair_state = STUDIO_PAIR_PAIRING;
            } else {
                status = STUDIO_VERR_BUSY;
            }
            break;
        }

        case STUDIO_RF_SUBCMD_PAIR_CANCEL:
            if (!b->ops.rf_pair_cancel) {
                status = USB_VERR_UNSUPPORTED;
            } else if (b->ops.rf_pair_cancel(b->ops.ctx)) {
                b->rf.pair_state = b->rf.bound ? STUDIO_PAIR_BOUND : STUDIO_PAIR_IDLE;
            } else {
                status = USB_VERR_BAD_ARG;
            }
            break;

        case STUDIO_RF_SUBCMD_PAIR_CLEAR:
            if (!b->ops.rf_pair_clear_bond) {
                status = USB_VERR_UNSUPPORTED;
            } else if (b->ops.rf_pair_clear_bond(b->ops.ctx)) {
                b->rf.bound = false;
                b->rf.link_up = false;
                b->rf.pair_state = STUDIO_PAIR_IDLE;
                memset(b->rf.peer_addr, 0, sizeof(b->rf.peer_addr));
                studio_bridge_on_rf_disconnect(b);
            } else {
                status = USB_VERR_BAD_ARG;
            }
            break;

        default:
            status = USB_VERR_BAD_ARG;
            break;
    }

    populate_rf_ctrl_rsp(b, tag, status, subcmd, rsp);
    return true;
}

static bool handle_set_layer_cmd(studio_bridge_t *b,
                                 const uint8_t req[USB_VENDOR_PKT_SIZE],
                                 uint32_t now_ms)
{
    uint8_t tag = req[3];
    uint8_t layer = req[4];
    uint8_t rf_frame[PROTO_CONTROL_HEADER_SIZE + 1u];
    size_t written = 0u;
    studio_bridge_pending_t *slot;
    uint16_t tx_id;

    if (layer >= HALL_LAYERS) {
        return send_error_rsp(b, tag, USB_VMSG_CMD_SET_LAYER, USB_VERR_BAD_ARG);
    }
    if (!b->rf.link_up) {
        return send_error_rsp(b, tag, USB_VMSG_CMD_SET_LAYER, STUDIO_VERR_RF_OFFLINE);
    }
    if (!b->ops.send_rf_ctrl) {
        return send_error_rsp(b, tag, USB_VMSG_CMD_SET_LAYER, USB_VERR_UNSUPPORTED);
    }

    slot = alloc_pending_slot(b);
    if (!slot) {
        return send_error_rsp(b, tag, USB_VMSG_CMD_SET_LAYER, STUDIO_VERR_BUSY);
    }

    tx_id = alloc_unique_tx_id(b);
    if (!proto_control_encode(rf_frame, sizeof(rf_frame), &written,
                              STUDIO_PCTRL_ACTIVE_LAYER, tx_id, &layer, 1u)) {
        return send_error_rsp(b, tag, USB_VMSG_CMD_SET_LAYER, USB_VERR_BAD_ARG);
    }

    if (!b->ops.send_rf_ctrl(rf_frame, written, b->ops.ctx)) {
        return send_error_rsp(b, tag, USB_VMSG_CMD_SET_LAYER, STUDIO_VERR_BUSY);
    }

    slot->active = true;
    slot->rsp_pending = false;
    slot->usb_tag = tag;
    slot->orig_cmd = USB_VMSG_CMD_SET_LAYER;
    slot->ptype = STUDIO_PCTRL_ACTIVE_LAYER;
    slot->requested_layer = layer;
    slot->tx_id = tx_id;
    slot->created_ms = now_ms;
    return true;
}

static bool handle_proto_ctrl_cmd(studio_bridge_t *b,
                                  const uint8_t req[USB_VENDOR_PKT_SIZE],
                                  uint32_t now_ms)
{
    uint8_t tag = req[3];
    uint8_t flen = req[4];
    uint8_t ptype = 0u;
    uint16_t tx_id = 0u;
    uint8_t pdata[USB_VENDOR_PKT_SIZE - 5u];
    uint8_t plen = 0u;
    uint8_t rf_frame[USB_VENDOR_PKT_SIZE];
    size_t written = 0u;
    studio_bridge_pending_t *slot;

    if (flen < PROTO_CONTROL_HEADER_SIZE || flen > (USB_VENDOR_PKT_SIZE - 5u)) {
        return send_error_rsp(b, tag, USB_VMSG_CMD_PROTO_CTRL, USB_VERR_BAD_ARG);
    }
    if (!proto_control_decode(req + 5u, flen, &ptype, &tx_id,
                              pdata, sizeof(pdata), &plen)) {
        return send_error_rsp(b, tag, USB_VMSG_CMD_PROTO_CTRL, USB_VERR_BAD_ARG);
    }
    if (ptype < STUDIO_PCTRL_LIGHT_PROFILE || ptype > STUDIO_PCTRL_PROFILE_CHUNK) {
        return send_error_rsp(b, tag, USB_VMSG_CMD_PROTO_CTRL, USB_VERR_BAD_ARG);
    }
    if (ptype == STUDIO_PCTRL_ACTIVE_LAYER && (plen != 1u || pdata[0] >= HALL_LAYERS)) {
        return send_error_rsp(b, tag, USB_VMSG_CMD_PROTO_CTRL, USB_VERR_BAD_ARG);
    }

    if (!b->rf.link_up) {
        return send_proto_ctrl_rsp(b, tag, STUDIO_VERR_RF_OFFLINE, tx_id, NULL, 0u);
    }
    if (!b->ops.send_rf_ctrl) {
        return send_proto_ctrl_rsp(b, tag, USB_VERR_UNSUPPORTED, tx_id, NULL, 0u);
    }
    if (has_pending_tx_id(b, tx_id)) {
        return send_proto_ctrl_rsp(b, tag, STUDIO_VERR_BUSY, tx_id, NULL, 0u);
    }

    slot = alloc_pending_slot(b);
    if (!slot) {
        return send_proto_ctrl_rsp(b, tag, STUDIO_VERR_BUSY, tx_id, NULL, 0u);
    }

    if (!proto_control_encode(rf_frame, sizeof(rf_frame), &written,
                              ptype, tx_id, pdata, plen)) {
        return send_error_rsp(b, tag, USB_VMSG_CMD_PROTO_CTRL, USB_VERR_BAD_ARG);
    }
    if (!b->ops.send_rf_ctrl(rf_frame, written, b->ops.ctx)) {
        return send_proto_ctrl_rsp(b, tag, STUDIO_VERR_BUSY, tx_id, NULL, 0u);
    }

    slot->active = true;
    slot->rsp_pending = false;
    slot->usb_tag = tag;
    slot->orig_cmd = USB_VMSG_CMD_PROTO_CTRL;
    slot->ptype = ptype;
    slot->requested_layer = (ptype == STUDIO_PCTRL_ACTIVE_LAYER) ? pdata[0] : 0u;
    slot->tx_id = tx_id;
    slot->created_ms = now_ms;
    return true;
}

/* --- Printf'siz hafif ASCII telemetri bicimlendirici --- */
typedef struct {
    char  *buf;
    size_t cap;
    size_t pos;
} bridge_str_writer_t;

static void sw_putc(bridge_str_writer_t *w, char c)
{
    if (w->pos + 1u < w->cap) {
        w->buf[w->pos] = c;
        w->pos++;
    }
}

static void sw_puts(bridge_str_writer_t *w, const char *s)
{
    while (*s) {
        sw_putc(w, *s++);
    }
}

static void sw_put_u32(bridge_str_writer_t *w, uint32_t v)
{
    char tmp[10];
    unsigned n = 0u;

    if (v == 0u) {
        sw_putc(w, '0');
        return;
    }
    while (v > 0u && n < sizeof(tmp)) {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (n > 0u) {
        sw_putc(w, tmp[--n]);
    }
}

static void sw_put_hex16(bridge_str_writer_t *w, uint16_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    sw_putc(w, hex[(v >> 12) & 0x0Fu]);
    sw_putc(w, hex[(v >> 8)  & 0x0Fu]);
    sw_putc(w, hex[(v >> 4)  & 0x0Fu]);
    sw_putc(w, hex[v         & 0x0Fu]);
}

static size_t format_telem_text_line(const studio_bridge_rf_telem_t *t,
                                     uint32_t now_ms,
                                     char *buf,
                                     size_t cap)
{
    bridge_str_writer_t w;
    unsigned i;

    if (!t || !buf || cap == 0u) {
        return 0u;
    }

    w.buf = buf;
    w.cap = cap;
    w.pos = 0u;

    sw_puts(&w, "T=");
    sw_put_u32(&w, now_ms);
    sw_puts(&w, " VANA=");
    sw_put_u32(&w, t->vana_mv);
    sw_puts(&w, " VBAT=");
    sw_put_u32(&w, t->vbat_mv);
    sw_puts(&w, " BAT=");
    sw_put_u32(&w, t->battery_pct);
    sw_puts(&w, " USB=");
    sw_putc(&w, t->usb_present ? '1' : '0');
    sw_puts(&w, " CHG=");
    sw_putc(&w, t->charging ? '1' : '0');
    sw_puts(&w, " MASK=");
    sw_put_hex16(&w, t->active_mask);

    sw_puts(&w, " POS=");
    for (i = 0u; i < HALL_KEYS; i++) {
        uint32_t pct = ((uint32_t)t->pos[i] * 100u + 127u) / 255u;
        if (i > 0u) {
            sw_putc(&w, ',');
        }
        sw_put_u32(&w, pct);
    }

    sw_puts(&w, "\r\n");
    w.buf[w.pos] = '\0';
    return w.pos;
}

typedef struct {
    const studio_bridge_t *bridge;
} text_emit_ctx_t;

static bool bridge_text_emit_cb(const uint8_t pkt[USB_VENDOR_PKT_SIZE], void *ctx)
{
    const text_emit_ctx_t *ec = (const text_emit_ctx_t *)ctx;
    return emit_usb_pkt(ec->bridge, pkt);
}

bool studio_bridge_init(studio_bridge_t *b,
                        usb_vendor_state_t *vstate,
                        const studio_bridge_ops_t *ops)
{
    if (!b || !vstate || !ops || !ops->send_usb_vendor) {
        return false;
    }

    memset(b, 0, sizeof(*b));
    b->vstate = vstate;
    b->ops = *ops;
    b->rf.kbd_battery_pct = 255u;
    b->rf.kbd_active_layer = 0xFFu;
    b->latest_telem.battery_pct = 255u;
    b->ctrl_timeout_ms = STUDIO_BRIDGE_DEFAULT_CTRL_TO_MS;
    b->next_tx_id = 1u;
    proto_telemetry_reset(&b->telem_rx);
    return true;
}

void studio_bridge_set_ctrl_timeout(studio_bridge_t *b, uint32_t timeout_ms)
{
    if (!b) {
        return;
    }
    b->ctrl_timeout_ms = (timeout_ms == 0u) ? STUDIO_BRIDGE_DEFAULT_CTRL_TO_MS : timeout_ms;
}

void studio_bridge_set_rx_timeout(studio_bridge_t *b, uint32_t timeout_ms)
{
    if (b) {
        b->rf_rx_timeout_ms = timeout_ms;
    }
}

uint32_t studio_bridge_tx_drop_count(const studio_bridge_t *b)
{
    return b ? b->usb_tx_drops : 0u;
}

void studio_bridge_set_rf_status(studio_bridge_t *b, const studio_bridge_rf_status_t *rf)
{
    if (!b || !rf) {
        return;
    }
    b->rf = *rf;
    if (!b->rf.link_up) {
        proto_telemetry_reset(&b->telem_rx);
        b->rx_seen = false;
    }
}

void studio_bridge_on_rf_disconnect(studio_bridge_t *b)
{
    unsigned i;

    if (!b) {
        return;
    }
    b->rf.link_up = false;
    proto_telemetry_reset(&b->telem_rx);
    b->latest_telem.active_mask = 0u;
    memset(b->latest_telem.pos, 0, sizeof(b->latest_telem.pos));
    b->telem_dirty = false;
    b->rx_seen = false;

    /* Yaniti henuz hazir olmayan kontrol islemlerini hemen RF_OFFLINE ile kapat. */
    for (i = 0u; i < STUDIO_BRIDGE_MAX_PENDING_CTRL; i++) {
        studio_bridge_pending_t *slot = &b->pending_ctrl[i];
        if (slot->active && !slot->rsp_pending) {
            deliver_slot_error(b, slot, STUDIO_VERR_RF_OFFLINE);
        }
    }
}

bool studio_bridge_handle_usb_out(studio_bridge_t *b,
                                  const uint8_t req[USB_VENDOR_PKT_SIZE],
                                  uint32_t now_ms)
{
    uint8_t rsp[USB_VENDOR_PKT_SIZE];
    uint8_t cmd;
    uint8_t tag;

    if (!b || !b->vstate || !req) {
        return false;
    }

    tag = req[3];
    cmd = req[2];

    if (req[0] != USB_VENDOR_MAGIC || req[1] != USB_VENDOR_VERSION) {
        return send_error_rsp(b, tag, cmd, USB_VERR_BAD_HEADER);
    }

    switch (cmd) {
        case USB_VMSG_CMD_PING:
            if (!usb_vendor_handle_command(b->vstate, NULL, req, rsp)) {
                return false;
            }
            /* Dongle + RF durum ozeti (rsp[14..19], mevcut rsp[0..13] korunur) */
            rsp[14] = STUDIO_BRIDGE_PROTO_REV;
            rsp[15] = build_rf_flags(&b->rf);
            rsp[16] = (uint8_t)b->rf.pair_state;
            rsp[17] = b->rf.kbd_battery_pct;
            put_u16_le(rsp + 18u, b->rf.kbd_vbat_mv);
            return emit_counted(b, rsp);

        case USB_VMSG_CMD_GET_INFO:
            if (!usb_vendor_handle_command(b->vstate, NULL, req, rsp)) {
                return false;
            }
            /* Dongle + bagli klavye genisletmesi (rsp[20..39], mevcut rsp[0..19] korunur) */
            rsp[20] = STUDIO_BRIDGE_PROTO_REV;
            rsp[21] = build_rf_flags(&b->rf);
            rsp[22] = (uint8_t)b->rf.pair_state;
            rsp[23] = b->rf.kbd_battery_pct;
            rsp[24] = b->rf.kbd_active_layer;
            rsp[25] = (uint8_t)studio_bridge_pending_count(b);
            put_u16_le(rsp + 26u, b->rf.kbd_vbat_mv);
            put_u16_le(rsp + 28u, b->rf.rx_loss_count);
            put_u32_le(rsp + 30u, b->rf.rx_packets);
            memcpy(rsp + 34u, b->rf.peer_addr, sizeof(b->rf.peer_addr));
            return emit_counted(b, rsp);

        case USB_VMSG_CMD_STREAM_CFG:
            if (!usb_vendor_handle_command(b->vstate, NULL, req, rsp)) {
                return false;
            }
            if (rsp[2] == USB_VMSG_RSP_STREAM_CFG && b->vstate->stream_mask != USB_VSTREAM_OFF) {
                b->telem_sent_once = false;
            }
            return emit_counted(b, rsp);

        case USB_VMSG_CMD_SET_LAYER:
            return handle_set_layer_cmd(b, req, now_ms);

        case USB_VMSG_CMD_PROTO_CTRL:
            return handle_proto_ctrl_cmd(b, req, now_ms);

        case STUDIO_VMSG_CMD_RF_CTRL:
            if (handle_rf_ctrl_cmd(b, req, rsp)) {
                return emit_counted(b, rsp);
            }
            return false;

        default:
            if (!usb_vendor_handle_command(b->vstate, NULL, req, rsp)) {
                return false;
            }
            return emit_counted(b, rsp);
    }
}

bool studio_bridge_on_rf_ctrl_frame(studio_bridge_t *b,
                                    const uint8_t *frame,
                                    size_t frame_len)
{
    uint8_t ptype = 0u;
    uint16_t tx_id = 0u;
    uint8_t pdata[PROTO_CONTROL_MAX_DATA];
    uint8_t plen = 0u;

    if (!b || !frame) {
        return false;
    }
    if (!proto_control_decode(frame, frame_len, &ptype, &tx_id,
                              pdata, sizeof(pdata), &plen)) {
        return false;
    }
    if (ptype != STUDIO_PCTRL_APP_RESULT) {
        return false;
    }
    return studio_bridge_on_rf_ctrl_result(b, tx_id, pdata, plen);
}

bool studio_bridge_on_rf_ctrl_result(studio_bridge_t *b,
                                     uint16_t tx_id,
                                     const uint8_t *data,
                                     uint8_t len)
{
    studio_bridge_pending_t *slot;
    uint8_t status;
    uint8_t pkt[USB_VENDOR_PKT_SIZE];

    if (!b || !b->vstate) {
        return false;
    }

    slot = find_pending_by_tx_id(b, tx_id);
    if (!slot) {
        return false;
    }

    /* Klavye RF durum kodu -> USB hata kodu; ham yuk (data) oldugu gibi gomulur. */
    status = rf_status_to_usb_err((data && len >= 1u) ? data[0] : 0u);

    if (slot->orig_cmd == USB_VMSG_CMD_SET_LAYER) {
        if (status == USB_VERR_OK) {
            b->vstate->active_layer = slot->requested_layer;
            b->rf.kbd_active_layer = slot->requested_layer;
            init_vendor_rsp(pkt, USB_VMSG_RSP_SET_LAYER, slot->usb_tag);
            pkt[4] = USB_VERR_OK;
            pkt[5] = slot->requested_layer;
        } else {
            build_error_rsp(pkt, slot->usb_tag, USB_VMSG_CMD_SET_LAYER, status);
        }
    } else {
        if (slot->ptype == STUDIO_PCTRL_ACTIVE_LAYER && status == USB_VERR_OK) {
            b->vstate->active_layer = slot->requested_layer;
            b->rf.kbd_active_layer = slot->requested_layer;
        }
        build_proto_ctrl_rsp(pkt, slot->usb_tag, status, tx_id, data, len);
    }

    /* Gonderilemezse slot silinmez; poll() yeniden dener. Eslesme basarili -> true. */
    (void)deliver_slot_rsp(b, slot, pkt);
    return true;
}

bool studio_bridge_on_rf_telemetry(studio_bridge_t *b,
                                   const studio_bridge_rf_telem_t *snap,
                                   uint32_t now_ms)
{
    if (!b || !snap) {
        return false;
    }

    b->latest_telem = *snap;
    b->latest_telem.valid = true;
    b->rf.link_up = true;
    b->rf.kbd_battery_pct = snap->battery_pct;
    b->rf.kbd_vbat_mv = snap->vbat_mv;
    b->rf.kbd_charging = snap->charging;
    b->rf.kbd_usb_present = snap->usb_present;
    b->last_rx_ms = now_ms;
    b->rx_seen = true;
    b->telem_dirty = true;
    return true;
}

bool studio_bridge_feed_rf_fast(studio_bridge_t *b,
                                const proto_fast *pkt,
                                uint32_t now_ms)
{
    uint8_t assembled[PROTO_TELEMETRY_SIZE];
    proto_slot_type stype;

    if (!b || !pkt) {
        return false;
    }

    b->rf.link_up = true;
    b->rf.rx_packets++;
    b->last_rx_ms = now_ms;
    b->rx_seen = true;
    b->latest_telem.active_mask = (uint16_t)(pkt->keys & PROTO_KEY_MASK);

    stype = proto_slot_for_seq(pkt->seq);
    if (stype == PROTO_STATUS) {
        uint8_t bat_pct = pkt->slot[0];
        uint8_t flags = pkt->slot[1];
        uint16_t vbat_mv = get_u16_le(pkt->slot + 2u);

        b->rf.kbd_battery_pct = bat_pct;
        b->rf.kbd_charging = (flags & 0x01u) != 0u;
        b->rf.kbd_usb_present = (flags & 0x02u) != 0u;
        b->rf.kbd_vbat_mv = vbat_mv;

        b->latest_telem.battery_pct = bat_pct;
        b->latest_telem.charging = b->rf.kbd_charging;
        b->latest_telem.usb_present = b->rf.kbd_usb_present;
        b->latest_telem.vbat_mv = vbat_mv;
    }

    if (proto_telemetry_feed(&b->telem_rx, pkt, assembled)) {
        memcpy(b->latest_telem.pos, assembled, HALL_KEYS);
        b->latest_telem.valid = true;
        b->telem_dirty = true;
        return true;
    }

    return false;
}

void studio_bridge_poll(studio_bridge_t *b, uint32_t now_ms)
{
    unsigned i;
    uint32_t period_ms;
    bool due;

    if (!b || !b->vstate) {
        return;
    }

    /* 0. RF alim zaman asimi: link_up iken uzun suredir paket gelmediyse kopmus say */
    if (b->rf_rx_timeout_ms > 0u && b->rf.link_up && b->rx_seen &&
        (uint32_t)(now_ms - b->last_rx_ms) >= b->rf_rx_timeout_ms) {
        studio_bridge_on_rf_disconnect(b);
    }

    /* 1a. Daha once gonderilemeyen yanitlari yeniden dene */
    for (i = 0u; i < STUDIO_BRIDGE_MAX_PENDING_CTRL; i++) {
        studio_bridge_pending_t *slot = &b->pending_ctrl[i];
        if (slot->active && slot->rsp_pending) {
            if (emit_counted(b, slot->rsp_pkt)) {
                slot->active = false;
                slot->rsp_pending = false;
            }
        }
    }

    /* 1b. Bekleyen kontrol cercevelerinin zaman asimi denetimi (yaniti hazir olmayanlar) */
    for (i = 0u; i < STUDIO_BRIDGE_MAX_PENDING_CTRL; i++) {
        studio_bridge_pending_t *slot = &b->pending_ctrl[i];
        if (slot->active && !slot->rsp_pending &&
            (uint32_t)(now_ms - slot->created_ms) >= b->ctrl_timeout_ms) {
            deliver_slot_error(b, slot, STUDIO_VERR_TIMEOUT);
        }
    }

    /* 2. Telemetri akisi (stream_mask ve period_ms hizina gore) */
    if (b->vstate->stream_mask == USB_VSTREAM_OFF || !b->latest_telem.valid || !b->telem_dirty) {
        return;
    }

    period_ms = (b->vstate->period_ms == 0u) ? 1u : (uint32_t)b->vstate->period_ms;
    due = !b->telem_sent_once || ((uint32_t)(now_ms - b->last_telem_ms) >= period_ms);
    if (!due) {
        return;
    }

    if ((b->vstate->stream_mask & USB_VSTREAM_TEXT) != 0u) {
        char line_buf[200];
        size_t line_len = format_telem_text_line(&b->latest_telem, now_ms, line_buf, sizeof(line_buf));
        if (line_len > 0u) {
            size_t need = (line_len + USB_VENDOR_TEXT_CHUNK_MAX - 1u) / USB_VENDOR_TEXT_CHUNK_MAX;
            bool space_ok = !b->ops.usb_vendor_tx_free ||
                            (b->ops.usb_vendor_tx_free(b->ops.ctx) >= (need + STUDIO_BRIDGE_TX_CMD_RESERVE));
            if (space_ok) {
                text_emit_ctx_t ec;
                ec.bridge = b;
                (void)usb_vendor_emit_text_chunks(line_buf, line_len, b->telem_seq++,
                                                  bridge_text_emit_cb, &ec);
            }
        }
    }

    if ((b->vstate->stream_mask & USB_VSTREAM_BIN) != 0u) {
        bool space_ok = !b->ops.usb_vendor_tx_free ||
                        (b->ops.usb_vendor_tx_free(b->ops.ctx) >= (1u + STUDIO_BRIDGE_TX_CMD_RESERVE));
        if (space_ok) {
            usb_vendor_telem_bin_t bin;
            uint8_t pkt[USB_VENDOR_PKT_SIZE];
            unsigned k;

            memset(&bin, 0, sizeof(bin));
            bin.seq = b->telem_seq++;
            bin.time_ms = now_ms;
            bin.vana_mv = b->latest_telem.vana_mv;
            bin.vbat_mv = b->latest_telem.vbat_mv;
            bin.active_mask = b->latest_telem.active_mask;
            bin.active_layer = b->vstate->active_layer;
            bin.flags = (uint8_t)(
                (b->latest_telem.charging ? USB_VFLAG_CHARGING : 0u) |
                (b->latest_telem.usb_present ? USB_VFLAG_VBUS_PRESENT : 0u) |
                (b->vstate->high_speed ? USB_VFLAG_USB_HIGH_SPEED : 0u) |
                ((b->vstate->stream_mask & USB_VSTREAM_TEXT) ? USB_VFLAG_STREAM_TEXT : 0u) |
                ((b->vstate->stream_mask & USB_VSTREAM_BIN) ? USB_VFLAG_STREAM_BIN : 0u));

            for (k = 0u; k < HALL_KEYS; k++) {
                bin.adc[k] = b->latest_telem.adc[k];
                bin.pos[k] = b->latest_telem.pos[k];
            }

            if (usb_vendor_encode_telem_bin(&bin, pkt)) {
                (void)emit_usb_pkt(b, pkt);
            }
        }
    }

    b->last_telem_ms = now_ms;
    b->telem_sent_once = true;
    b->telem_dirty = false;
}

dongle_conn_state_t studio_bridge_get_conn_state(const studio_bridge_t *b, bool usb_configured)
{
    if (!usb_configured) {
        return DONGLE_STATE_UNCONFIGURED;
    }
    if (!b) {
        return DONGLE_STATE_DISCONNECTED;
    }
    if (b->rf.pair_state == STUDIO_PAIR_PAIRING) {
        return DONGLE_STATE_PAIRING;
    }
    if (b->rf.link_up) {
        return DONGLE_STATE_CONNECTED;
    }
    return DONGLE_STATE_DISCONNECTED;
}

unsigned studio_bridge_pending_count(const studio_bridge_t *b)
{
    unsigned i;
    unsigned cnt = 0u;

    if (!b) {
        return 0u;
    }
    for (i = 0u; i < STUDIO_BRIDGE_MAX_PENDING_CTRL; i++) {
        if (b->pending_ctrl[i].active) {
            cnt++;
        }
    }
    return cnt;
}
