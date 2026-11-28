/* BTHome v2 (unencrypted) service-data encoder: https://bthome.io/format/ */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "airpuck/readings.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BTHOME_UUID16 0xFCD2
#define BTHOME_MAX_SERVICE_DATA 18

/* Writes the service data that follows the 16-bit UUID (device-info byte, then objects in
 * ascending object-id order). Only valid measurements are included. Returns the length. */
size_t bthome_encode(const airpuck_readings_t *r, uint8_t out[BTHOME_MAX_SERVICE_DATA]);

/* Second packet for what does not fit into the first: pressure and dew point. Returns 0 when
 * neither is valid. Receivers merge the two packets. */
size_t bthome_encode_extra(const airpuck_readings_t *r, uint8_t out[BTHOME_MAX_SERVICE_DATA]);
size_t bthome_build_adv_extra(const airpuck_readings_t *r, const char *name, uint8_t *out, size_t cap);

/* Builds a complete legacy advertising payload: flags, BTHome service data, short name.
 * Returns the payload length (<= 31), or 0 if it does not fit in `cap`. */
size_t bthome_build_adv(const airpuck_readings_t *r, const char *name, uint8_t *out, size_t cap);

#ifdef __cplusplus
}
#endif
