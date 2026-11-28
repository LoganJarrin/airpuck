/* The measurement record shared by the display, BLE and Wi-Fi reporters. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool co2_valid;
    bool climate_valid;
    bool pm_valid;
    bool pressure_valid;
    uint16_t co2_ppm;
    float temperature_c;           /* ambient, after the heat-flow correction */
    float humidity_rh;             /* referred to that temperature */
    float dew_point_c;
    float heat_correction_c;       /* what the correction removed from the raw sensor reading */
    float pressure_hpa;            /* station pressure (not reduced to sea level) */
    float pm1_0;
    float pm2_5;
    float pm10;
    uint16_t battery_mv;
    uint8_t battery_percent;
    bool usb_power;
    bool charging;
} airpuck_readings_t;

typedef enum {
    AIR_GOOD = 0,
    AIR_FAIR,
    AIR_POOR,
    AIR_BAD,
} air_level_t;

/* CO2: <800 good, <1200 fair, <2000 poor, else bad (ppm). */
air_level_t air_level_co2(uint16_t co2_ppm);

/* PM2.5 24 h bands: <=12 good, <=35 fair, <=55 poor, else bad (ug/m3). */
air_level_t air_level_pm25(float pm2_5);

/* Worst of the valid measurements. */
air_level_t air_level_overall(const airpuck_readings_t *r);

const char *air_level_name(air_level_t level);

/* Open-circuit Li-ion voltage (mV) to state of charge (0..100 %). */
uint8_t battery_percent_from_mv(uint16_t millivolts);

#ifdef __cplusplus
}
#endif
