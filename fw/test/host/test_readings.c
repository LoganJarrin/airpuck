#include "airpuck/readings.h"
#include "check.h"

void test_readings(void)
{
    CHECK_EQ(air_level_co2(420), AIR_GOOD);
    CHECK_EQ(air_level_co2(799), AIR_GOOD);
    CHECK_EQ(air_level_co2(800), AIR_FAIR);
    CHECK_EQ(air_level_co2(1200), AIR_POOR);
    CHECK_EQ(air_level_co2(2000), AIR_BAD);
    CHECK_EQ(air_level_pm25(5.0f), AIR_GOOD);
    CHECK_EQ(air_level_pm25(12.1f), AIR_FAIR);
    CHECK_EQ(air_level_pm25(35.1f), AIR_POOR);
    CHECK_EQ(air_level_pm25(80.0f), AIR_BAD);

    airpuck_readings_t r = {.co2_valid = true, .co2_ppm = 900, .pm_valid = true, .pm2_5 = 60.0f};
    CHECK_EQ(air_level_overall(&r), AIR_BAD);
    r.pm_valid = false;                           /* stale PM value must not count */
    CHECK_EQ(air_level_overall(&r), AIR_FAIR);
    r.co2_valid = false;
    CHECK_EQ(air_level_overall(&r), AIR_GOOD);
    CHECK(strcmp(air_level_name(AIR_POOR), "POOR") == 0);
    CHECK(strcmp(air_level_name((air_level_t)9), "BAD") == 0);

    CHECK_EQ(battery_percent_from_mv(3000), 0);
    CHECK_EQ(battery_percent_from_mv(3300), 0);
    CHECK_EQ(battery_percent_from_mv(3800), 50);
    CHECK_EQ(battery_percent_from_mv(3825), 55);      /* interpolated */
    CHECK_EQ(battery_percent_from_mv(4180), 100);
    CHECK_EQ(battery_percent_from_mv(4400), 100);     /* on USB the rail sits above the cell */
    uint8_t last = 0;
    for (uint16_t mv = 3200; mv <= 4250; mv += 10) {  /* never goes backwards */
        uint8_t now = battery_percent_from_mv(mv);
        CHECK(now >= last);
        last = now;
    }
}
