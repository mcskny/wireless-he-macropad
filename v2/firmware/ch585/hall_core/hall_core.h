#ifndef HALL_CORE_H
#define HALL_CORE_H
#include <stdint.h>
#include <stdbool.h>
#define HALL_KEYS 12
#define HALL_LAYERS 4
#define HALL_RECORD_SIZE 16
#define HALL_PROFILE_SIZE (HALL_KEYS * HALL_LAYERS * HALL_RECORD_SIZE)
#define HALL_NKRO_BYTES 13
#define HALL_AXES 4

typedef struct {
 uint16_t released, pressed, position, high, low;
 uint32_t reciprocal;
 uint16_t point, release, point2, release2, rt_press, rt_release, rt_min, rt_max;
 uint8_t usage, modifiers, usage2, modifiers2, axis;
 bool configured, active, active2, rapid;
} hall_key;
typedef struct {
 hall_key key[HALL_KEYS];
 uint8_t socd_a, socd_b;
 int8_t socd_last;
 bool socd_enabled;
 uint32_t last_us;
} hall_core;
typedef struct { uint8_t modifiers, nkro[HALL_NKRO_BYTES], axes[HALL_AXES]; uint16_t consumer; } hall_report;
/* Loading is transactional. An all-zero layer is valid. */
bool hall_core_load_layer(hall_core *s, const uint8_t *profile, unsigned layer);
bool hall_core_validate_profile(const uint8_t *profile);
void hall_core_update(hall_core *s, const uint16_t adc[HALL_KEYS], uint32_t now_us);
void hall_core_report(const hall_core *s, hall_report *out);
/* Add an external keyboard usage, e.g. a layer or encoder button. */
void hall_report_add_usage(hall_report *out, uint8_t usage, uint8_t modifiers);
#endif
