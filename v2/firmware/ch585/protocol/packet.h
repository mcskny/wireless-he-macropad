#ifndef MACROPAD_PACKET_H
#define MACROPAD_PACKET_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PROTO_FAST_SIZE 7u
#define PROTO_KEY_MASK 0x3fffu
#define PROTO_TELEMETRY_SIZE 12u
#define PROTO_CONTROL_MAX_DATA 246u
#define PROTO_CONTROL_HEADER_SIZE 5u

typedef enum { PROTO_JOYSTICK, PROTO_TELEMETRY_0, PROTO_TELEMETRY_1,
    PROTO_TELEMETRY_2, PROTO_STATUS, PROTO_ENCODER } proto_slot_type;
typedef struct { uint8_t seq; uint16_t keys; uint8_t slot[4]; } proto_fast;
typedef struct { uint8_t data[12]; uint8_t next_seq; uint8_t stage; } proto_telemetry_rx;

proto_slot_type proto_slot_for_seq(uint8_t seq);
bool proto_fast_encode(uint8_t *out, size_t len, const proto_fast *packet);
bool proto_fast_decode(proto_fast *packet, const uint8_t *in, size_t len);
/* Returns true only when a complete coherent 12-byte snapshot is produced. */
bool proto_telemetry_feed(proto_telemetry_rx *rx, const proto_fast *packet, uint8_t out[12]);
/* Control data is copied into caller-provided storage on decode. */
bool proto_control_encode(uint8_t *out, size_t capacity, size_t *written,
                          uint8_t type, uint16_t transaction_id,
                          const uint8_t *data, uint8_t data_len);
bool proto_control_decode(const uint8_t *in, size_t len, uint8_t *type,
                          uint16_t *transaction_id, uint8_t *data,
                          size_t data_capacity, uint8_t *data_len);
void proto_telemetry_reset(proto_telemetry_rx *rx);
#endif
