#include "airpuck/readings.h"

#include <stddef.h>

air_level_t air_level_co2(uint16_t co2_ppm)
{
    if (co2_ppm < 800) {
        return AIR_GOOD;
    }
    if (co2_ppm < 1200) {
        return AIR_FAIR;
    }
    return co2_ppm < 2000 ? AIR_POOR : AIR_BAD;
}

air_level_t air_level_pm25(float pm2_5)
{
    if (pm2_5 <= 12.0f) {
        return AIR_GOOD;
    }
    if (pm2_5 <= 35.0f) {
        return AIR_FAIR;
    }
    return pm2_5 <= 55.0f ? AIR_POOR : AIR_BAD;
}

air_level_t air_level_overall(const airpuck_readings_t *r)
{
    air_level_t level = AIR_GOOD;
    if (r->co2_valid && air_level_co2(r->co2_ppm) > level) {
        level = air_level_co2(r->co2_ppm);
    }
    if (r->pm_valid && air_level_pm25(r->pm2_5) > level) {
        level = air_level_pm25(r->pm2_5);
    }
    return level;
}

const char *air_level_name(air_level_t level)
{
    static const char *const names[] = {"GOOD", "FAIR", "POOR", "BAD"};
    return names[level <= AIR_BAD ? level : AIR_BAD];
}

uint8_t battery_percent_from_mv(uint16_t millivolts)
{
    /* Resting voltage of a 4.2 V Li-polymer cell; the load here is under 1 mA on average. */
    static const struct {
        uint16_t mv;
        uint8_t percent;
    } curve[] = {
        {3300, 0},  {3450, 5},  {3600, 10}, {3680, 20}, {3720, 30}, {3760, 40},
        {3800, 50}, {3850, 60}, {3920, 70}, {4000, 80}, {4100, 90}, {4180, 100},
    };
    const size_t n = sizeof(curve) / sizeof(curve[0]);
    if (millivolts <= curve[0].mv) {
        return 0;
    }
    for (size_t i = 1; i < n; i++) {
        if (millivolts <= curve[i].mv) {
            uint32_t span = curve[i].mv - curve[i - 1].mv;
            uint32_t rise = curve[i].percent - curve[i - 1].percent;
            return (uint8_t)(curve[i - 1].percent + (millivolts - curve[i - 1].mv) * rise / span);
        }
    }
    return 100;
}
