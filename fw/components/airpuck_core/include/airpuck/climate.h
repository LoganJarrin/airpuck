/* Humidity physics, and the heat-flow correction for the T/RH sensor on the isolation arm.
 *
 * The T/RH sensor sits at the free end of a slotted arm of bare board; a second, equally accurate
 * thermometer sits at the arm's root. Whatever warms the board (charging, the radio) makes heat
 * flow along the arm, and in steady state the tip then reads
 *
 *     tip = ambient + k x (root - tip),     k = (tip-to-air resistance) / (arm resistance)
 *
 * so the ambient temperature follows from the two readings without knowing what the heat source is. */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define CLIMATE_MAX_CORRECTION_C 4.0f      /* a larger correction means a fault, not physics */

typedef struct {
    float tip_c;                           /* T/RH sensor at the free end of the arm */
    float tip_rh;                          /* relative humidity it measured, valid at tip_c */
    float base_c;                          /* reference thermometer at the root; NAN if missing */
} climate_raw_t;

typedef struct {
    float temperature_c;                   /* ambient estimate */
    float humidity_rh;                     /* relative humidity referred to that temperature */
    float dew_point_c;
    float correction_c;                    /* total removed from the tip reading */
} climate_ambient_t;

/* Saturation vapour pressure over water, hPa (Magnus form, Alduchov-Eskridge coefficients). */
float climate_saturation_hpa(float temperature_c);

/* Relative humidity the same air has at another temperature (0..100 %). */
float climate_rh_at(float rh_percent, float measured_at_c, float wanted_at_c);

float climate_dew_point_c(float temperature_c, float rh_percent);
float climate_absolute_humidity_gm3(float temperature_c, float rh_percent);

/* Ambient temperature and humidity from the raw readings. `k` is the arm ratio above, `trim_c` a
 * fixed user offset that is subtracted as well. */
climate_ambient_t climate_ambient(const climate_raw_t *raw, float k, float trim_c);

#ifdef __cplusplus
}
#endif
