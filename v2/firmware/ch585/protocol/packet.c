#include "packet.h"
#include <string.h>

proto_slot_type proto_slot_for_seq(uint8_t seq) {
    static const proto_slot_type slots[8] = { PROTO_JOYSTICK, PROTO_TELEMETRY_0,
        PROTO_TELEMETRY_1, PROTO_TELEMETRY_2, PROTO_JOYSTICK, PROTO_STATUS,
        PROTO_ENCODER, PROTO_JOYSTICK };
    return slots[seq & 7u];
}
bool proto_fast_encode(uint8_t *out, size_t len, const proto_fast *p) {
    if (!out || !p || len != PROTO_FAST_SIZE || (p->keys & ~PROTO_KEY_MASK)) return false;
    out[0] = p->seq; out[1] = (uint8_t)p->keys; out[2] = (uint8_t)(p->keys >> 8);
    memcpy(out + 3, p->slot, 4); return true;
}
bool proto_fast_decode(proto_fast *p, const uint8_t *in, size_t len) {
    uint16_t keys;
    if (!p || !in || len != PROTO_FAST_SIZE) return false;
    keys = (uint16_t)((uint16_t)in[1] | ((uint16_t)in[2] << 8));
    if (keys & ~PROTO_KEY_MASK) return false;
    p->seq = in[0]; p->keys = keys; memcpy(p->slot, in + 3, 4); return true;
}
void proto_telemetry_reset(proto_telemetry_rx *rx) { if (rx) memset(rx, 0, sizeof(*rx)); }
bool proto_telemetry_feed(proto_telemetry_rx *rx, const proto_fast *p, uint8_t out[12]) {
    proto_slot_type type;
    if (!rx || !p || !out) return false;
    type = proto_slot_for_seq(p->seq);
    if (type == PROTO_TELEMETRY_0) {
        memcpy(rx->data, p->slot, 4); rx->next_seq = (uint8_t)(p->seq + 1u); rx->stage = 1; return false;
    }
    if (rx->stage && p->seq == rx->next_seq &&
        ((rx->stage == 1 && type == PROTO_TELEMETRY_1) ||
         (rx->stage == 2 && type == PROTO_TELEMETRY_2))) {
        memcpy(rx->data + 4u * rx->stage, p->slot, 4);
        if (++rx->stage == 3) { memcpy(out, rx->data, 12); rx->stage = 0; return true; }
        rx->next_seq = (uint8_t)(p->seq + 1u); return false;
    }
    rx->stage = 0; return false;
}

bool proto_control_encode(uint8_t *out, size_t capacity, size_t *written,
                          uint8_t type, uint16_t id, const uint8_t *data, uint8_t n) {
    if (!out || !written || !type || type > 5 || n > PROTO_CONTROL_MAX_DATA ||
        capacity < PROTO_CONTROL_HEADER_SIZE + (size_t)n || (n && !data)) return false;
    out[0]=1; out[1]=type; out[2]=(uint8_t)id; out[3]=(uint8_t)(id >> 8); out[4]=n;
    if (n) memcpy(out+5, data, n);
    *written=PROTO_CONTROL_HEADER_SIZE+(size_t)n; return true;
}
bool proto_control_decode(const uint8_t *in, size_t len, uint8_t *type,
                          uint16_t *id, uint8_t *data, size_t capacity, uint8_t *n) {
    uint8_t count;
    if (!in || !type || !id || !n || len < PROTO_CONTROL_HEADER_SIZE ||
        in[0] != 1 || !in[1] || in[1] > 5) return false;
    count=in[4];
    if (count > PROTO_CONTROL_MAX_DATA || len != PROTO_CONTROL_HEADER_SIZE+(size_t)count ||
        capacity < count || (count && !data)) return false;
    *type=in[1]; *id=(uint16_t)((uint16_t)in[2] | ((uint16_t)in[3] << 8)); *n=count;
    if (count) memcpy(data, in+5, count);
    return true;
}
