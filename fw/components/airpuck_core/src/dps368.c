#include "airpuck/dps368.h"

#include <math.h>

const uint8_t dps368_temp_fix[DPS368_TEMP_FIX_LEN][2] = {
    {0x0E, 0xA5}, {0x0F, 0x96}, {0x62, 0x02}, {0x0E, 0x00}, {0x0F, 0x00},
};

static int32_t sign_extend(uint32_t value, unsigned bits)
{
    uint32_t sign = 1u << (bits - 1);
    return (int32_t)((value ^ sign) - sign);
}

int32_t dps368_raw24(const uint8_t bytes[3])
{
    return sign_extend(((uint32_t)bytes[0] << 16) | ((uint32_t)bytes[1] << 8) | bytes[2], 24);
}

void dps368_parse_coef(const uint8_t r[DPS368_COEF_LEN], dps368_coef_t *out)
{
    out->c0 = sign_extend(((uint32_t)r[0] << 4) | (r[1] >> 4), 12);
    out->c1 = sign_extend(((uint32_t)(r[1] & 0x0F) << 8) | r[2], 12);
    out->c00 = sign_extend(((uint32_t)r[3] << 12) | ((uint32_t)r[4] << 4) | (r[5] >> 4), 20);
    out->c10 = sign_extend(((uint32_t)(r[5] & 0x0F) << 16) | ((uint32_t)r[6] << 8) | r[7], 20);
    out->c01 = sign_extend(((uint32_t)r[8] << 8) | r[9], 16);
    out->c11 = sign_extend(((uint32_t)r[10] << 8) | r[11], 16);
    out->c20 = sign_extend(((uint32_t)r[12] << 8) | r[13], 16);
    out->c21 = sign_extend(((uint32_t)r[14] << 8) | r[15], 16);
    out->c30 = sign_extend(((uint32_t)r[16] << 8) | r[17], 16);
}

int32_t dps368_scale_factor(uint8_t oversampling_exp)
{
    static const int32_t factors[] = {524288, 1572864, 3670016, 7864320, 253952, 516096, 1040384, 2088960};
    return oversampling_exp < sizeof(factors) / sizeof(factors[0]) ? factors[oversampling_exp] : 0;
}

float dps368_temperature_c(const dps368_coef_t *c, int32_t raw_t, int32_t kt)
{
    return (float)c->c0 * 0.5f + (float)c->c1 * ((float)raw_t / (float)kt);
}

float dps368_pressure_pa(const dps368_coef_t *c, int32_t raw_p, int32_t raw_t, int32_t kp, int32_t kt)
{
    double p = (double)raw_p / kp, t = (double)raw_t / kt;
    double pa = c->c00 + p * (c->c10 + p * (c->c20 + p * c->c30)) + t * c->c01 + t * p * (c->c11 + p * c->c21);
    return (float)pa;
}

bool dps368_ready(uint8_t meas_cfg)
{
    return (meas_cfg & 0xC0) == 0xC0;
}

bool dps368_result_ready(uint8_t meas_cfg, uint8_t kind)
{
    return (meas_cfg & (kind == DPS368_MEAS_PRESSURE ? 0x10 : 0x20)) != 0;
}

uint8_t dps368_shift_bits(uint8_t pressure_exp, uint8_t temperature_exp)
{
    return (uint8_t)((pressure_exp > 3 ? 0x04 : 0x00) | (temperature_exp > 3 ? 0x08 : 0x00));
}

uint8_t dps368_tmp_cfg(uint8_t coef_srce, uint8_t temperature_exp)
{
    return (uint8_t)((coef_srce & 0x80) | (temperature_exp & 0x07));
}

bool dps368_plausible_pa(float pascal)
{
    return isfinite(pascal) && pascal >= 70000.0f && pascal <= 120000.0f;
}
