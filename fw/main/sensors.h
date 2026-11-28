/* Bus-level drivers for the sensors. Protocol encoding and maths live in airpuck_core. */
#pragma once

#include <stdbool.h>

#include "airpuck/dps368.h"
#include "airpuck/sensirion.h"
#include "airpuck/sps30.h"
#include "airpuck/tmp117.h"
#include "esp_err.h"

esp_err_t sensors_i2c_init(void);

/* One-time SCD41 setup after power-up: idle state, self-calibration periods matched to the interval
 * and its fresh-air reference set to `fresh_air_ppm` (the sensor's built-in 400 ppm is out of date). */
esp_err_t scd41_configure(uint32_t interval_seconds, uint16_t fresh_air_ppm);
esp_err_t scd41_start_single_shot(void);          /* result is ready 5 s later */
esp_err_t scd41_read(scd4x_reading_t *out);
/* Current air pressure for the CO2 sensor's pressure compensation (hPa, 700..1200). */
esp_err_t scd41_set_ambient_pressure(uint16_t hpa);
/* Forced recalibration against a known CO2 level. The caller must have run at least three single
 * shots one minute apart in that air. *correction_ppm is how far the calibration moved. */
esp_err_t scd41_forced_recalibration(uint16_t reference_ppm, int16_t *correction_ppm);

esp_err_t sht40_measure(sht4x_reading_t *out);     /* SHT45 at the tip of the arm; blocks ~10 ms */

/* DPS368 barometer: one temperature and one pressure measurement, ~40 ms. */
esp_err_t dps368_measure(float *pressure_pa, float *temperature_c);

/* TMP117 at the root of the arm: start a one-shot conversion, read it TMP117_CONVERSION_MS later. */
esp_err_t tmp117_start(void);
esp_err_t tmp117_read(float *temperature_c);

/* PM sensor on the switched 5 V rail. power_on waits for the sensor to boot. */
esp_err_t sps30_power_on(void);
esp_err_t sps30_start(void);
esp_err_t sps30_read(sps30_reading_t *out);         /* ESP_ERR_NOT_FOUND: no new sample yet */
esp_err_t sps30_clean_fan(void);                    /* 10 s blow-out, measurement must be running */
void sps30_power_off(void);                         /* stops the fan and removes the 5 V rail */
