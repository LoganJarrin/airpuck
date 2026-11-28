/* Sensirion I2C helpers: CRC-8 and the SCD41 / SHT4x wire formats (no bus access here). */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCD4X_I2C_ADDR 0x62
#define SHT4X_I2C_ADDR 0x44

/* SCD4x commands (datasheet v1.7, section 3) */
#define SCD4X_CMD_READ_MEASUREMENT         0xEC05
#define SCD4X_CMD_STOP_PERIODIC            0x3F86 /* 500 ms */
#define SCD4X_CMD_GET_DATA_READY           0xE4B8
#define SCD4X_CMD_MEASURE_SINGLE_SHOT      0x219D /* 5000 ms */
#define SCD4X_CMD_SET_TEMPERATURE_OFFSET   0x241D
#define SCD4X_CMD_SET_SENSOR_ALTITUDE      0x2427
#define SCD4X_CMD_SET_AMBIENT_PRESSURE     0xE000
#define SCD4X_CMD_SET_ASC_ENABLED          0x2416
#define SCD4X_CMD_SET_ASC_INITIAL_PERIOD   0x2445
#define SCD4X_CMD_SET_ASC_STANDARD_PERIOD  0x244E
#define SCD4X_CMD_SET_ASC_TARGET           0x243A
#define SCD4X_CMD_PERSIST_SETTINGS         0x3615 /* 800 ms */
#define SCD4X_CMD_GET_SERIAL_NUMBER        0x3682
#define SCD4X_CMD_FORCED_RECALIBRATION     0x362F /* 400 ms */
#define SCD4X_CMD_REINIT                   0x3646 /* 30 ms */
#define SCD4X_CMD_POWER_DOWN               0x36E0
#define SCD4X_CMD_WAKE_UP                  0x36F6 /* 30 ms */

/* SHT4x commands */
#define SHT4X_CMD_MEASURE_HIGH_PRECISION   0xFD   /* 8.3 ms */
#define SHT4X_CMD_SOFT_RESET               0x94
#define SHT4X_CMD_READ_SERIAL              0x89

typedef struct {
    uint16_t co2_ppm;
    float temperature_c;
    float humidity_rh;
} scd4x_reading_t;

typedef struct {
    float temperature_c;
    float humidity_rh;
} sht4x_reading_t;

/* CRC-8, polynomial 0x31, init 0xFF (all Sensirion I2C sensors). */
uint8_t sensirion_crc8(const uint8_t *data, size_t len);

/* Writes a 2-byte command; returns the number of bytes written (2). */
size_t scd4x_encode_command(uint16_t command, uint8_t out[2]);

/* Writes command + 16-bit argument + CRC; returns the number of bytes written (5). */
size_t scd4x_encode_command_arg(uint16_t command, uint16_t argument, uint8_t out[5]);

/* Decodes one CRC-protected word (3 bytes). Returns false on CRC mismatch. */
bool sensirion_decode_word(const uint8_t in[3], uint16_t *word);

/* Decodes the 9-byte read_measurement response. Returns false on CRC mismatch. */
bool scd4x_decode_measurement(const uint8_t in[9], scd4x_reading_t *out);

/* True when the data-ready status word signals a fresh measurement. */
bool scd4x_data_ready(uint16_t status_word);

/* ASC period register value for a target period in hours at a given single-shot interval.
 * The sensor assumes one single shot every 5 minutes and wants multiples of 4 "hours". */
uint16_t scd4x_asc_period_param(uint32_t target_hours, uint32_t interval_seconds);

/* Argument for set_ambient_pressure (hPa) from a pressure in pascal, limited to the 700..1200 hPa
 * the sensor accepts; a missing reading (NAN) gives the sensor's default of 1013. */
uint16_t scd4x_pressure_param(float pascal);

/* Decodes the forced-recalibration answer. Returns false if the sensor reported a failure;
 * otherwise *correction_ppm is how far the calibration moved. */
bool scd4x_frc_correction(uint16_t word, int16_t *correction_ppm);

/* Outdoor CO2 level used as the fresh-air reference for self-calibration and for forced
 * recalibration. The sensor's built-in assumption is 400 ppm, which the atmosphere passed years ago. */
#define SCD4X_FRESH_AIR_DEFAULT_PPM 425
uint16_t scd4x_fresh_air_ppm(uint16_t configured_ppm);

/* True when a reading taken for the outdoor calibration could be outdoor air for this reference:
 * up to 100 ppm below or 150 ppm above it, which covers an uncalibrated sensor but not a room. */
bool scd4x_frc_plausible(uint16_t measured_ppm, uint16_t reference_ppm);

/* Decodes the 6-byte SHT4x measurement response. Returns false on CRC mismatch. */
bool sht4x_decode_measurement(const uint8_t in[6], sht4x_reading_t *out);

#ifdef __cplusplus
}
#endif
