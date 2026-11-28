#include "airpuck/climate.h"

#include <math.h>

#define MAGNUS_A 6.1094f                   /* hPa */
#define MAGNUS_B 17.625f
#define MAGNUS_C 243.04f                   /* degrees C */
#define MIN_RH 0.01f                       /* keeps the logarithm finite for bone-dry readings */

static float clampf(float value, float low, float high)
{
    return value < low ? low : (value > high ? high : value);
}

float climate_saturation_hpa(float temperature_c)
{
    return MAGNUS_A * expf(MAGNUS_B * temperature_c / (MAGNUS_C + temperature_c));
}

float climate_rh_at(float rh_percent, float measured_at_c, float wanted_at_c)
{
    float rh = rh_percent * climate_saturation_hpa(measured_at_c) / climate_saturation_hpa(wanted_at_c);
    return clampf(rh, 0.0f, 100.0f);
}

float climate_dew_point_c(float temperature_c, float rh_percent)
{
    float rh = clampf(rh_percent, MIN_RH, 100.0f);
    float gamma = logf(rh / 100.0f) + MAGNUS_B * temperature_c / (MAGNUS_C + temperature_c);
    return MAGNUS_C * gamma / (MAGNUS_B - gamma);
}

float climate_absolute_humidity_gm3(float temperature_c, float rh_percent)
{
    float vapour_hpa = clampf(rh_percent, 0.0f, 100.0f) / 100.0f * climate_saturation_hpa(temperature_c);
    return 216.7f * vapour_hpa / (273.15f + temperature_c);
}

climate_ambient_t climate_ambient(const climate_raw_t *raw, float k, float trim_c)
{
    float heat = 0.0f;
    if (isfinite(raw->base_c)) {
        heat = clampf(k * (raw->base_c - raw->tip_c), -CLIMATE_MAX_CORRECTION_C, CLIMATE_MAX_CORRECTION_C);
    }
    climate_ambient_t out;
    out.correction_c = heat + trim_c;
    out.temperature_c = raw->tip_c - out.correction_c;
    out.humidity_rh = climate_rh_at(raw->tip_rh, raw->tip_c, out.temperature_c);
    out.dew_point_c = climate_dew_point_c(out.temperature_c, out.humidity_rh);
    return out;
}
