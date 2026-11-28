/* Infineon DPS368 barometric pressure sensor: register map and compensation maths
 * (datasheet v1.1, sections 4.9 and 8). No bus access here. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DPS368_I2C_ADDR        0x77        /* SDO open (internal pull-up) */
#define DPS368_I2C_ADDR_ALT    0x76        /* SDO pulled low */

#define DPS368_REG_PRS_B2      0x00        /* pressure result, 3 bytes */
#define DPS368_REG_TMP_B2      0x03        /* temperature result, 3 bytes */
#define DPS368_REG_PRS_CFG     0x06
#define DPS368_REG_TMP_CFG     0x07
#define DPS368_REG_MEAS_CFG    0x08
#define DPS368_REG_CFG         0x09
#define DPS368_REG_RESET       0x0C
#define DPS368_REG_PRODUCT_ID  0x0D
#define DPS368_REG_COEF        0x10
#define DPS368_REG_COEF_SRCE   0x28
#define DPS368_COEF_LEN        18
#define DPS368_PRODUCT_ID      0x10
#define DPS368_SOFT_RESET      0x09

#define DPS368_MEAS_PRESSURE    0x01       /* MEAS_CTRL: one pressure measurement */
#define DPS368_MEAS_TEMPERATURE 0x02       /* MEAS_CTRL: one temperature measurement */

/* Oversampling as an exponent: 0 = single ... 7 = 128 times. 16 times ("standard") gives
 * 0.5 Pa noise in 27.6 ms, far more than the CO2 compensation needs. */
#define DPS368_OSR_PRESSURE    4
#define DPS368_OSR_TEMPERATURE 0

typedef struct {
    int32_t c0, c1, c00, c10, c01, c11, c20, c21, c30;
} dps368_coef_t;

/* Register writes (address, value) that Infineon's driver applies to every DPS3xx after start-up to
 * correct a fuse-bit fault on some parts that gives a wrong temperature; harmless on the others. */
#define DPS368_TEMP_FIX_LEN 5
extern const uint8_t dps368_temp_fix[DPS368_TEMP_FIX_LEN][2];

int32_t dps368_raw24(const uint8_t bytes[3]);
void dps368_parse_coef(const uint8_t raw[DPS368_COEF_LEN], dps368_coef_t *out);

/* Compensation scale factor kP / kT for an oversampling exponent; 0 if out of range. */
int32_t dps368_scale_factor(uint8_t oversampling_exp);

float dps368_temperature_c(const dps368_coef_t *c, int32_t raw_t, int32_t kt);
float dps368_pressure_pa(const dps368_coef_t *c, int32_t raw_p, int32_t raw_t, int32_t kp, int32_t kt);

/* MEAS_CFG status: coefficients loaded and sensor initialised. */
bool dps368_ready(uint8_t meas_cfg);
/* MEAS_CFG status: the result of the given measurement kind is waiting. */
bool dps368_result_ready(uint8_t meas_cfg, uint8_t kind);
/* CFG_REG value: results above 8 times oversampling must be shifted. */
uint8_t dps368_shift_bits(uint8_t pressure_exp, uint8_t temperature_exp);
/* TMP_CFG value: use the temperature source the coefficients were made for. */
uint8_t dps368_tmp_cfg(uint8_t coef_srce, uint8_t temperature_exp);
/* True for pressures the CO2 sensor accepts (700..1200 hPa). */
bool dps368_plausible_pa(float pascal);

#ifdef __cplusplus
}
#endif
