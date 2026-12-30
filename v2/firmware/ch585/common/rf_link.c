#include "rf_link.h"
#include <string.h>

/* 8 kHz RF ISR'indan cagrilir: Flash erisimi olmasin diye SRAM (.highcode). Host'ta bos. */
#if !defined(HOST_TEST)
#define RF_LINK_HIGH_CODE __attribute__((section(".highcode")))
#else
#define RF_LINK_HIGH_CODE
#endif

size_t rf_link_dma_pack(uint8_t *buf, size_t cap, uint8_t dev_id, bool control,
                        const uint8_t *payload, size_t len)
{
    size_t prefix = control && len == PROTO_FAST_SIZE ? 1u : 0u;
    size_t total = 4u + prefix + len;
    if (!buf || !payload || dev_id > 6u || !len || len > RF_LINK_CTRL_MAX_FRAME ||
        (!control && len != PROTO_FAST_SIZE) || total > cap) {
        return 0u;
    }
    buf[0] = dev_id;
    buf[1] = (uint8_t)(total - 2u);
    buf[2] = 0u;
    buf[3] = 0u;
    if (prefix) {
        buf[4] = 0u;
    }
    memcpy(buf + 4u + prefix, payload, len);
    return total;
}

RF_LINK_HIGH_CODE
bool rf_link_dma_unpack(const uint8_t *buf, size_t received, const uint8_t **payload,
                        uint8_t *len, bool *control)
{
    if (!buf || !payload || !len || !control || received <= 4u ||
        received > 4u + RF_LINK_CTRL_MAX_FRAME || received != 2u + buf[1]) {
        return false;
    }
    *payload = buf + 4u;
    *len = (uint8_t)(received - 4u);
    *control = *len != PROTO_FAST_SIZE;
    if (*len == PROTO_FAST_SIZE + 1u && buf[4] == 0u) {
        ++*payload;
        --*len;
    }
    return true;
}

static int8_t clamp_axis_i8(int8_t v)
{
    return (v == (int8_t)-128) ? (int8_t)-127 : v;
}

static int16_t sat_add_i16(int16_t a, int16_t b)
{
    int32_t s = (int32_t)a + (int32_t)b;
    if (s > 32767) {
        return 32767;
    }
    if (s < -32768) {
        return -32768;
    }
    return (int16_t)s;
}

static uint16_t next_nonzero_tx_id(rf_link_tx_t *tx)
{
    uint16_t id = tx->next_tx_id;
    if (id == 0u) {
        id = 1u;
    }
    tx->next_tx_id = (uint16_t)(id + 1u);
    if (tx->next_tx_id == 0u) {
        tx->next_tx_id = 1u;
    }
    return id;
}

static uint32_t ctrl_backoff_ms(const rf_link_tx_t *tx, uint8_t attempt)
{
    uint8_t shift = (attempt > 0u) ? (uint8_t)(attempt - 1u) : 0u;
    if (shift > 6u) {
        shift = 6u;
    }
    return ((uint32_t)tx->ctrl_base_backoff_ms) << shift;
}

static void ctrl_queue_pop_head(rf_link_tx_t *tx)
{
    if (tx->ctrl_count == 0u) {
        return;
    }
    if (tx->enc_awaiting_ack && tx->ctrl_q[tx->ctrl_head].transaction_id == tx->enc_pending_tx_id) {
        tx->enc_awaiting_ack = false;
        tx->enc_pending_tx_id = 0u;
    }
    memset(&tx->ctrl_q[tx->ctrl_head], 0, sizeof(tx->ctrl_q[0]));
    tx->ctrl_head = (uint8_t)((tx->ctrl_head + 1u) % RF_LINK_CTRL_TX_QUEUE_CAP);
    tx->ctrl_count--;
}

/* ============================================================================
 * TX Tarafi
 * ============================================================================ */

void rf_link_tx_init(rf_link_tx_t *tx)
{
    if (!tx) {
        return;
    }
    memset(tx, 0, sizeof(*tx));
    tx->input.batt_pct     = RF_LINK_BATT_PCT_UNKNOWN;
    tx->next_tx_id         = 1u;
    tx->ctrl_max_retries   = RF_LINK_CTRL_MAX_RETRIES;
    tx->ctrl_base_backoff_ms = RF_LINK_CTRL_BASE_BACKOFF_MS;
    tx->ctrl_slot_period   = RF_LINK_CTRL_DEFAULT_PERIOD;
}

void rf_link_tx_config_ctrl(rf_link_tx_t *tx,
                            uint8_t max_retries,
                            uint16_t base_backoff_ms,
                            uint16_t ctrl_slot_period,
                            rf_link_ctrl_done_cb_t done_cb,
                            void *done_ctx)
{
    if (!tx) {
        return;
    }
    if (max_retries > 0u) {
        tx->ctrl_max_retries = max_retries;
    }
    if (base_backoff_ms > 0u) {
        tx->ctrl_base_backoff_ms = base_backoff_ms;
    }
    tx->ctrl_slot_period = ctrl_slot_period;
    tx->ctrl_done_cb     = done_cb;
    tx->ctrl_done_ctx    = done_ctx;
}

void rf_link_tx_set_keys(rf_link_tx_t *tx, uint16_t keys_mask)
{
    if (!tx) {
        return;
    }
    tx->input.keys = (uint16_t)(keys_mask & PROTO_KEY_MASK);
}

void rf_link_tx_set_axes(rf_link_tx_t *tx, const int8_t axes[HALL_AXES])
{
    unsigned i;
    if (!tx || !axes) {
        return;
    }
    for (i = 0u; i < HALL_AXES; i++) {
        tx->input.axes[i] = clamp_axis_i8(axes[i]);
    }
}

void rf_link_tx_set_positions(rf_link_tx_t *tx, const uint8_t pos[PROTO_TELEMETRY_SIZE])
{
    if (!tx || !pos) {
        return;
    }
    memcpy(tx->input.key_pos, pos, PROTO_TELEMETRY_SIZE);
}

void rf_link_tx_set_battery(rf_link_tx_t *tx, uint8_t pct, uint8_t flags, uint16_t vbat_mv)
{
    if (!tx) {
        return;
    }
    if (pct > 100u && pct != RF_LINK_BATT_PCT_UNKNOWN) {
        pct = 100u;
    }
    tx->input.batt_pct   = pct;
    tx->input.batt_flags = (uint8_t)(flags & RF_LINK_BATT_FLAG_MASK);
    tx->input.vbat_mv    = vbat_mv;
}

void rf_link_tx_set_encoder_reliable(rf_link_tx_t *tx, bool reliable)
{
    if (!tx) {
        return;
    }
    tx->enc_reliable_mode = reliable;
    /* Daha once kuyruklanmis islem kendi ID'siyle tamamlanir. */
}

void rf_link_tx_add_encoder_delta(rf_link_tx_t *tx, int16_t delta)
{
    if (!tx || delta == 0) {
        return;
    }
    tx->enc_delta = sat_add_i16(tx->enc_delta, delta);
}

void rf_link_tx_ack_encoder(rf_link_tx_t *tx, uint16_t tx_id)
{
    if (tx && tx->enc_awaiting_ack && tx_id == tx->enc_pending_tx_id) {
        (void)rf_link_tx_ctrl_on_ack(tx, tx_id, RF_CTRL_STATUS_OK);
    }
}

static void enqueue_encoder(rf_link_tx_t *tx)
{
    if (tx->enc_reliable_mode && tx->enc_delta && !tx->enc_awaiting_ack) {
        uint16_t raw = (uint16_t)tx->enc_delta;
        uint8_t data[3] = { RF_CTRL_OP_ENCODER_DELTA, (uint8_t)raw, (uint8_t)(raw >> 8) };
        if (rf_link_tx_ctrl_enqueue(tx, RF_CTRL_TYPE_STUDIO_CMD, data, sizeof(data),
                                    &tx->enc_pending_tx_id)) {
            tx->enc_awaiting_ack = true;
            tx->enc_delta = 0;
        }
    }
}

bool rf_link_tx_build_fast(rf_link_tx_t *tx, uint8_t out[PROTO_FAST_SIZE])
{
    proto_fast pkt;
    proto_slot_type st;
    bool ok;

    if (!tx || !out) {
        return false;
    }

    memset(&pkt, 0, sizeof(pkt));
    pkt.seq  = tx->seq;
    pkt.keys = (uint16_t)(tx->input.keys & PROTO_KEY_MASK);
    st       = proto_slot_for_seq(pkt.seq);

    switch (st) {
        case PROTO_JOYSTICK:
            pkt.slot[0] = (uint8_t)clamp_axis_i8(tx->input.axes[0]);
            pkt.slot[1] = (uint8_t)clamp_axis_i8(tx->input.axes[1]);
            pkt.slot[2] = (uint8_t)clamp_axis_i8(tx->input.axes[2]);
            pkt.slot[3] = (uint8_t)clamp_axis_i8(tx->input.axes[3]);
            break;

        case PROTO_TELEMETRY_0:
            /* SPEC.md: 1. parcadan once 12 deger tek anlik goruntu olarak dondurulur */
            memcpy(tx->telem_snapshot, tx->input.key_pos, PROTO_TELEMETRY_SIZE);
            tx->telem_snapshot_valid = true;
            memcpy(pkt.slot, tx->telem_snapshot + 0u, 4u);
            break;

        case PROTO_TELEMETRY_1:
            if (!tx->telem_snapshot_valid) {
                memcpy(tx->telem_snapshot, tx->input.key_pos, PROTO_TELEMETRY_SIZE);
                tx->telem_snapshot_valid = true;
            }
            memcpy(pkt.slot, tx->telem_snapshot + 4u, 4u);
            break;

        case PROTO_TELEMETRY_2:
            if (!tx->telem_snapshot_valid) {
                memcpy(tx->telem_snapshot, tx->input.key_pos, PROTO_TELEMETRY_SIZE);
                tx->telem_snapshot_valid = true;
            }
            memcpy(pkt.slot, tx->telem_snapshot + 8u, 4u);
            break;

        case PROTO_STATUS:
            pkt.slot[0] = tx->input.batt_pct;
            pkt.slot[1] = (uint8_t)(tx->input.batt_flags & RF_LINK_BATT_FLAG_MASK);
            pkt.slot[2] = (uint8_t)(tx->input.vbat_mv & 0xFFu);
            pkt.slot[3] = (uint8_t)((tx->input.vbat_mv >> 8) & 0xFFu);
            break;

        case PROTO_ENCODER: {
            uint16_t raw_delta = tx->enc_reliable_mode ? 0u : (uint16_t)tx->enc_delta;
            pkt.slot[0] = (uint8_t)(raw_delta & 0xFFu);
            pkt.slot[1] = (uint8_t)((raw_delta >> 8) & 0xFFu);
            pkt.slot[2] = 0u;
            pkt.slot[3] = 0u;
            if (!tx->enc_reliable_mode) {
                tx->enc_delta = 0;
            }
            break;
        }

        default:
            return false;
    }

    ok = proto_fast_encode(out, PROTO_FAST_SIZE, &pkt);
    if (ok) {
        tx->seq = (uint8_t)(tx->seq + 1u);
        tx->fast_tx_count++;
    }
    return ok;
}

void rf_link_tx_skip_slot(rf_link_tx_t *tx)
{
    if (!tx) {
        return;
    }
    tx->seq = (uint8_t)(tx->seq + 1u);
    tx->skipped_slots++;
}

bool rf_link_tx_is_ctrl_slot(const rf_link_tx_t *tx)
{
    if (!tx || tx->ctrl_slot_period == 0u) {
        return false;
    }
    return (tx->fast_tx_count + tx->skipped_slots) % tx->ctrl_slot_period == 0u;
}

bool rf_link_tx_ctrl_enqueue(rf_link_tx_t *tx,
                             uint8_t type,
                             const uint8_t *data,
                             uint8_t data_len,
                             uint16_t *out_tx_id)
{
    uint8_t tail;
    rf_link_ctrl_tx_entry_t *e;
    size_t written = 0u;
    uint16_t id;

    if (!tx || type == RF_CTRL_TYPE_APP_RESULT || tx->ctrl_count >= RF_LINK_CTRL_TX_QUEUE_CAP) {
        return false;
    }

    id = next_nonzero_tx_id(tx);
    tail = (uint8_t)((tx->ctrl_head + tx->ctrl_count) % RF_LINK_CTRL_TX_QUEUE_CAP);
    e = &tx->ctrl_q[tail];
    memset(e, 0, sizeof(*e));

    if (!proto_control_encode(e->frame, sizeof(e->frame), &written, type, id, data, data_len)) {
        return false;
    }

    e->in_use         = true;
    e->type           = type;
    e->transaction_id = id;
    e->frame_len      = (uint8_t)written;
    e->attempts       = 0u;
    e->last_sent_ms   = 0u;
    tx->ctrl_count++;

    if (out_tx_id) {
        *out_tx_id = id;
    }
    return true;
}

bool rf_link_tx_ctrl_poll(rf_link_tx_t *tx,
                          uint32_t now_ms,
                          uint8_t *out_buf,
                          size_t out_cap,
                          size_t *out_len)
{
    rf_link_ctrl_tx_entry_t *e;

    if (!tx || !out_buf || !out_len) {
        return false;
    }
    enqueue_encoder(tx);
    if (tx->ctrl_count == 0u) {
        return false;
    }

    e = &tx->ctrl_q[tx->ctrl_head];
    if (!e->in_use) {
        return false;
    }

    if (e->attempts > 0u) {
        uint32_t wait_ms = ctrl_backoff_ms(tx, e->attempts);
        if ((uint32_t)(now_ms - e->last_sent_ms) < wait_ms) {
            return false;
        }
        /* Son denemenin bekleme suresi de dolduysa zaman asimi */
        if (e->attempts >= tx->ctrl_max_retries) {
            uint16_t failed_id = e->transaction_id;
            tx->ctrl_timeouts++;
            ctrl_queue_pop_head(tx);
            if (tx->ctrl_done_cb) {
                tx->ctrl_done_cb(failed_id, RF_CTRL_STATUS_TIMEOUT, tx->ctrl_done_ctx);
            }
            return false;
        }
    }

    if (out_cap < (size_t)e->frame_len) {
        return false;
    }

    memcpy(out_buf, e->frame, e->frame_len);
    *out_len        = e->frame_len;
    e->attempts++;
    e->last_sent_ms = now_ms;
    tx->ctrl_tx_frames++;
    return true;
}

bool rf_link_tx_ctrl_on_ack(rf_link_tx_t *tx, uint16_t transaction_id, uint8_t status)
{
    if (!tx) {
        return false;
    }

    if (tx->ctrl_count == 0u) {
        return false;
    }

    if (tx->ctrl_q[tx->ctrl_head].attempts > 0u &&
        tx->ctrl_q[tx->ctrl_head].transaction_id == transaction_id) {
        tx->ctrl_acked++;
        ctrl_queue_pop_head(tx);
        if (tx->ctrl_done_cb) {
            tx->ctrl_done_cb(transaction_id, status, tx->ctrl_done_ctx);
        }
        return true;
    }

    return false;
}

void rf_link_tx_cancel_pending(rf_link_tx_t *tx)
{
    if (!tx) {
        return;
    }
    tx->enc_delta = 0;
    unsigned count = tx->ctrl_count;
    while (count-- && tx->ctrl_count) {
        uint16_t id = tx->ctrl_q[tx->ctrl_head].transaction_id;
        ctrl_queue_pop_head(tx);
        tx->ctrl_timeouts++;
        if (tx->ctrl_done_cb) {
            tx->ctrl_done_cb(id, RF_CTRL_STATUS_TIMEOUT, tx->ctrl_done_ctx);
        }
    }
}

unsigned rf_link_tx_ctrl_pending(const rf_link_tx_t *tx)
{
    return tx ? (unsigned)tx->ctrl_count +
                (tx->enc_reliable_mode && tx->enc_delta && !tx->enc_awaiting_ack) : 0u;
}

/* ============================================================================
 * RX Tarafi
 * ============================================================================ */

void rf_link_rx_reset_state(rf_link_rx_t *rx)
{
    if (!rx) {
        return;
    }
    rx->link_alive = false;
    rx->synced = false;
    rx->status_valid = false;
    rx->batt_pct = RF_LINK_BATT_PCT_UNKNOWN;
    rx->batt_flags = 0u;
    rx->vbat_mv = 0u;
    rx->keys            = 0u;
    memset(rx->axes, 0, sizeof(rx->axes));
    memset(rx->telemetry, 0, sizeof(rx->telemetry));
    rx->telemetry_valid = false;
    rx->enc_last_delta  = 0;
    rx->enc_delta_accum = 0;
    proto_telemetry_reset(&rx->telem_rx);
}

void rf_link_rx_init(rf_link_rx_t *rx, uint32_t link_timeout_ms)
{
    if (!rx) {
        return;
    }
    memset(rx, 0, sizeof(*rx));
    rx->link_timeout_ms = (link_timeout_ms > 0u) ? link_timeout_ms : RF_LINK_DEFAULT_TIMEOUT_MS;
    rx->resync_gap_ms   = RF_LINK_DEFAULT_RESYNC_GAP_MS;
    if (rx->resync_gap_ms > rx->link_timeout_ms) {
        rx->resync_gap_ms = rx->link_timeout_ms;
    }
    rx->batt_pct        = RF_LINK_BATT_PCT_UNKNOWN;
    proto_telemetry_reset(&rx->telem_rx);
}

bool rf_link_rx_feed_fast(rf_link_rx_t *rx,
                          const uint8_t *raw,
                          size_t len,
                          uint32_t now_ms)
{
    proto_fast pkt;
    proto_slot_type st;

    if (!rx || !raw) {
        return false;
    }

    if (!proto_fast_decode(&pkt, raw, len)) {
        proto_telemetry_reset(&rx->telem_rx);
        rx->rx_decode_errors++;
        return false;
    }

    st = proto_slot_for_seq(pkt.seq);
    if ((st == PROTO_JOYSTICK && memchr(pkt.slot, 0x80, sizeof(pkt.slot))) ||
        (st == PROTO_ENCODER && (pkt.slot[2] || pkt.slot[3])) ||
        (st == PROTO_STATUS && ((pkt.slot[0] > 100u && pkt.slot[0] != RF_LINK_BATT_PCT_UNKNOWN) ||
                                (pkt.slot[1] & ~RF_LINK_BATT_FLAG_MASK)))) {
        rx->rx_decode_errors++;
        proto_telemetry_reset(&rx->telem_rx);
        return false;
    }
    if (!rx->synced || (uint32_t)(now_ms - rx->last_rx_ms) >= rx->resync_gap_ms) {
        if (rx->synced) {
            rx->resync_count++;
        }
        if (rx->link_alive && (uint32_t)(now_ms - rx->last_rx_ms) >= rx->link_timeout_ms) {
            rf_link_rx_reset_state(rx);
            rx->timeout_count++;
        }
        proto_telemetry_reset(&rx->telem_rx);
    } else {
        uint8_t diff = (uint8_t)(pkt.seq - rx->last_seq);
        if (diff == 0u || diff >= 128u) {
            if (diff == 0u) {
                rx->rx_duplicates++;
            } else {
                rx->rx_out_of_order++;
            }
            proto_telemetry_reset(&rx->telem_rx);
            return false;
        }
        rx->rx_lost += (uint32_t)(diff - 1u);
    }
    rx->last_rx_ms = now_ms;
    rx->last_seq = pkt.seq;
    rx->synced = true;
    rx->link_alive = true;
    rx->rx_accepted++;
    rx->keys = pkt.keys;

    /* SPEC.md + packet.c: tutarli telemetri birlestirme icin her kabul edilen hizli paket verilir */
    if (proto_telemetry_feed(&rx->telem_rx, &pkt, rx->telemetry)) {
        rx->telemetry_valid = true;
        rx->telemetry_seq++;
    }

    switch (st) {
        case PROTO_JOYSTICK:
            rx->axes[0] = clamp_axis_i8((int8_t)pkt.slot[0]);
            rx->axes[1] = clamp_axis_i8((int8_t)pkt.slot[1]);
            rx->axes[2] = clamp_axis_i8((int8_t)pkt.slot[2]);
            rx->axes[3] = clamp_axis_i8((int8_t)pkt.slot[3]);
            break;

        case PROTO_STATUS:
            rx->batt_pct     = pkt.slot[0];
            rx->batt_flags   = (uint8_t)(pkt.slot[1] & RF_LINK_BATT_FLAG_MASK);
            rx->vbat_mv      = (uint16_t)((uint16_t)pkt.slot[2] | ((uint16_t)pkt.slot[3] << 8));
            rx->status_valid = true;
            break;

        case PROTO_ENCODER: {
            int16_t d = (int16_t)((uint16_t)pkt.slot[0] | ((uint16_t)pkt.slot[1] << 8));
            int32_t acc = rx->enc_delta_accum + (int32_t)d;
            if (acc > 32767) {
                acc = 32767;
            } else if (acc < -32768) {
                acc = -32768;
            }
            rx->enc_last_delta  = d;
            rx->enc_delta_accum = acc;
            break;
        }

        case PROTO_TELEMETRY_0:
        case PROTO_TELEMETRY_1:
        case PROTO_TELEMETRY_2:
        default:
            break;
    }

    return true;
}

bool rf_link_rx_check_timeout(rf_link_rx_t *rx, uint32_t now_ms)
{
    if (!rx || !rx->link_alive) {
        return false;
    }
    if ((uint32_t)(now_ms - rx->last_rx_ms) >= rx->link_timeout_ms) {
        rx->link_alive = false;
        rx->synced     = false;
        rx->timeout_count++;
        rf_link_rx_reset_state(rx);
        return true;
    }
    return false;
}

int16_t rf_link_rx_consume_encoder_delta(rf_link_rx_t *rx)
{
    int16_t d;
    if (!rx) {
        return 0;
    }
    d = (int16_t)rx->enc_delta_accum;
    rx->enc_delta_accum = 0;
    return d;
}

static bool dedup_lookup(const rf_link_rx_t *rx, uint16_t tx_id, uint8_t *out_status)
{
    unsigned i;
    for (i = 0u; i < RF_LINK_CTRL_DEDUP_SLOTS; i++) {
        if (rx->dedup[i].valid && rx->dedup[i].transaction_id == tx_id) {
            if (out_status) {
                *out_status = rx->dedup[i].status;
            }
            return true;
        }
    }
    return false;
}

static void dedup_store(rf_link_rx_t *rx, uint16_t tx_id, uint8_t status)
{
    rf_link_ctrl_dedup_t *slot = &rx->dedup[rx->dedup_next];
    slot->valid          = true;
    slot->transaction_id = tx_id;
    slot->status         = status;
    rx->dedup_next       = (uint8_t)((rx->dedup_next + 1u) % RF_LINK_CTRL_DEDUP_SLOTS);
}

bool rf_link_rx_feed_ctrl(rf_link_rx_t *rx,
                          const uint8_t *in,
                          size_t len,
                          rf_link_ctrl_rx_cb_t cb,
                          void *cb_ctx,
                          uint8_t *out_rsp,
                          size_t out_rsp_cap,
                          size_t *out_rsp_len,
                          bool *out_is_ack,
                          uint16_t *out_tx_id,
                          uint8_t *out_status)
{
    uint8_t type = 0u;
    uint16_t tx_id = 0u;
    uint8_t payload[PROTO_CONTROL_MAX_DATA];
    uint8_t payload_len = 0u;
    uint8_t status = RF_CTRL_STATUS_UNSUPPORTED;

    if (out_rsp_len) {
        *out_rsp_len = 0u;
    }
    if (out_is_ack) {
        *out_is_ack = false;
    }
    if (!rx || !in) {
        return false;
    }

    if (!proto_control_decode(in, len, &type, &tx_id, payload, sizeof(payload), &payload_len)) {
        rx->rx_decode_errors++;
        return false;
    }

    if (out_tx_id) {
        *out_tx_id = tx_id;
    }

    /* Uygulama sonucu (ACK) cercevesine tekrar ACK uretilmez */
    if (type == RF_CTRL_TYPE_APP_RESULT) {
        if (payload_len < 1u) {
            rx->rx_decode_errors++;
            return false;
        }
        status = payload[0];
        if (out_is_ack) {
            *out_is_ack = true;
        }
        if (out_status) {
            *out_status = status;
        }
        return true;
    }

    /* Ayni transaction_id daha once uygulandiysa tekrar uygulanmaz, ayni sonuc doner */
    if (dedup_lookup(rx, tx_id, &status)) {
        rx->ctrl_rx_duplicates++;
    } else {
        if (type == RF_CTRL_TYPE_STUDIO_CMD && payload_len == 3u &&
            payload[0] == RF_CTRL_OP_ENCODER_DELTA) {
            int16_t delta = (int16_t)((uint16_t)payload[1] | ((uint16_t)payload[2] << 8));
            rx->enc_last_delta = delta;
            rx->enc_delta_accum = sat_add_i16((int16_t)rx->enc_delta_accum, delta);
            status = RF_CTRL_STATUS_OK;
        } else if (cb) {
            status = cb(type, tx_id, payload, payload_len, cb_ctx);
        } else {
            status = RF_CTRL_STATUS_UNSUPPORTED;
        }
        dedup_store(rx, tx_id, status);
        rx->ctrl_rx_applied++;
    }

    if (out_status) {
        *out_status = status;
    }

    if (out_rsp && out_rsp_len) {
        if (!proto_control_encode(out_rsp, out_rsp_cap, out_rsp_len,
                                  RF_CTRL_TYPE_APP_RESULT, tx_id, &status, 1u)) {
            *out_rsp_len = 0u;
            return false;
        }
    }

    return true;
}

/* ============================================================================
 * Hafif Dongle HID Esleyici
 * ============================================================================ */

static void kbd_set_usage(uint8_t kbd[PROTO_HID_KEYBOARD_SIZE], uint8_t usage, uint8_t mod)
{
    kbd[0] |= mod;
    if (usage >= 0xE0u && usage <= 0xE7u) {
        kbd[0] |= (uint8_t)(1u << (usage - 0xE0u));
    } else if (usage >= 0x04u && usage <= 0x77u) {
        kbd[1u + (usage >> 3)] |= (uint8_t)(1u << (usage & 7u));
    }
}

void rf_link_keymap_init_default(rf_link_keymap_t *km)
{
    unsigned l, k;

    if (!km) {
        return;
    }
    memset(km, 0, sizeof(*km));

    /* Katman 0: 'a'..'l' (HID usage 0x04..0x0F) */
    for (k = 0u; k < HALL_KEYS; k++) {
        km->key_usage[0][k] = (uint8_t)(0x04u + k);
        km->key_mod[0][k]   = 0u;
    }
    /* Katman 1..3: varsayilan guvenli '1'..'0' / F1..F12 yedegi */
    for (l = 1u; l < HALL_LAYERS; l++) {
        for (k = 0u; k < HALL_KEYS; k++) {
            km->key_usage[l][k] = (uint8_t)(0x3Au + k); /* F1..F12 (0x3A..0x45) */
            km->key_mod[l][k]   = 0u;
        }
    }

    km->enc_cw_consumer   = RF_HID_CONSUMER_VOL_UP;
    km->enc_ccw_consumer  = RF_HID_CONSUMER_VOL_DOWN;
    km->enc_btn_consumer  = RF_HID_CONSUMER_MUTE;
    km->active_layer      = 0u;
    km->local_layer_cycle = true;
    km->prev_layer_btn    = false;
}

bool rf_link_keymap_load_hall_profile(rf_link_keymap_t *km,
                                      const uint8_t profile[HALL_PROFILE_SIZE])
{
    unsigned l, k;

    if (!km || !profile) {
        return false;
    }

    /* hall_core_load_layer: byte 4 = usage, 5 = modifiers, 11 bit 4 = eksen. */
    for (l = 0u; l < HALL_LAYERS; l++) {
        for (k = 0u; k < HALL_KEYS; k++) {
            const uint8_t *rec = profile + ((l * HALL_KEYS + k) * HALL_RECORD_SIZE);
            km->key_usage[l][k] = (rec[11] & 0x10u) ? 0u : rec[4];
            km->key_mod[l][k]   = km->key_usage[l][k] ? rec[5] : 0u;
        }
    }
    return true;
}

bool rf_link_keymap_set_layer(rf_link_keymap_t *km, uint8_t layer)
{
    if (!km || layer >= HALL_LAYERS) {
        return false;
    }
    km->active_layer = layer;
    return true;
}

bool rf_link_map_to_hid(rf_link_keymap_t *km,
                        const rf_link_rx_t *rx,
                        int16_t enc_delta,
                        uint8_t kbd_out[PROTO_HID_KEYBOARD_SIZE],
                        uint8_t con_out[PROTO_HID_CONSUMER_SIZE],
                        uint8_t gp_out[PROTO_HID_GAMEPAD_SIZE])
{
    uint16_t consumer = 0u;
    bool layer_btn;
    unsigned k;

    if (!km || !rx || !kbd_out || !con_out || !gp_out) {
        return false;
    }

    memset(kbd_out, 0, PROTO_HID_KEYBOARD_SIZE);
    memset(con_out, 0, PROTO_HID_CONSUMER_SIZE);
    memset(gp_out, 0, PROTO_HID_GAMEPAD_SIZE);

    if (!rx->link_alive) {
        km->prev_layer_btn = false;
        return true;
    }

    layer_btn = (rx->keys & RF_LINK_KEY_BIT_LAYER) != 0u;
    if (km->local_layer_cycle && layer_btn && !km->prev_layer_btn) {
        km->active_layer = (uint8_t)((km->active_layer + 1u) % HALL_LAYERS);
    }
    km->prev_layer_btn = layer_btn;

    /* 12 fiziksel tus -> 16 B NKRO klavye raporu */
    for (k = 0u; k < HALL_KEYS; k++) {
        if ((rx->keys & (1u << k)) != 0u) {
            kbd_set_usage(kbd_out,
                          km->key_usage[km->active_layer][k],
                          km->key_mod[km->active_layer][k]);
        }
    }

    /* Enkoder delta / dugme -> 2 B Consumer raporu */
    if (enc_delta > 0) {
        consumer = km->enc_cw_consumer;
    } else if (enc_delta < 0) {
        consumer = km->enc_ccw_consumer;
    } else if ((rx->keys & RF_LINK_KEY_BIT_ENC_BTN) != 0u) {
        consumer = km->enc_btn_consumer;
    }
    con_out[0] = (uint8_t)(consumer & 0xFFu);
    con_out[1] = (uint8_t)((consumer >> 8) & 0xFFu);

    /* 4 eksen (X, Y, Z, Rz) -> 8 B Gamepad raporu (Rx=0, Ry=0, buttons=0) */
    gp_out[0] = (uint8_t)clamp_axis_i8(rx->axes[0]);
    gp_out[1] = (uint8_t)clamp_axis_i8(rx->axes[1]);
    gp_out[2] = (uint8_t)clamp_axis_i8(rx->axes[2]);
    gp_out[3] = 0u;
    gp_out[4] = 0u;
    gp_out[5] = (uint8_t)clamp_axis_i8(rx->axes[3]);
    gp_out[6] = 0u;
    gp_out[7] = 0u;

    return true;
}
