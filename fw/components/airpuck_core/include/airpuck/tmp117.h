/* TI TMP117 digital thermometer (+-0.1 C), used as the board-temperature reference at the root of
 * the isolation arm. Register values only; no bus access here. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TMP117_I2C_ADDR             0x48   /* ADD0 tied to ground */
#define TMP117_REG_TEMPERATURE      0x00
#define TMP117_REG_CONFIG           0x01
#define TMP117_REG_DEVICE_ID        0x0F
/* One conversion with 8 averages (124 ms), then the part returns to shutdown (250 nA). */
#define TMP117_CONFIG_ONE_SHOT_AVG8 0x0C20
#define TMP117_CONVERSION_MS        130

float tmp117_temperature_c(uint16_t raw);          /* 7.8125 mC per count, two's complement */
bool tmp117_data_ready(uint16_t config);
bool tmp117_is_device(uint16_t device_id);

#ifdef __cplusplus
}
#endif
