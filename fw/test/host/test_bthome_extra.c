#include "airpuck/bthome.h"
#include "check.h"

void test_bthome_extra(void)
{
    /* second packet: pressure (0x04, uint24, 0.01 hPa) and dew point (0x08, sint16, 0.01 C) */
    airpuck_readings_t r = {.climate_valid = true, .pressure_valid = true, .pressure_hpa = 1013.25f,
                            .dew_point_c = 13.86f, .battery_percent = 50};
    uint8_t data[BTHOME_MAX_SERVICE_DATA];
    const uint8_t expect[] = {0x40, 0x04, 0xCD, 0x8B, 0x01, 0x08, 0x6A, 0x05};
    CHECK_EQ(bthome_encode_extra(&r, data), sizeof(expect));
    CHECK_BYTES(data, expect, sizeof(expect));

    /* a negative dew point is two's complement: -2.50 C = -250 = 0xFF06 */
    r.dew_point_c = -2.5f;
    r.pressure_valid = false;
    const uint8_t expect_dew[] = {0x40, 0x08, 0x06, 0xFF};
    CHECK_EQ(bthome_encode_extra(&r, data), sizeof(expect_dew));
    CHECK_BYTES(data, expect_dew, sizeof(expect_dew));

    /* nothing valid: no second packet */
    const airpuck_readings_t none = {.co2_valid = true, .co2_ppm = 500};
    CHECK_EQ(bthome_encode_extra(&none, data), 0);
    uint8_t adv[31];
    CHECK_EQ(bthome_build_adv_extra(&none, "AirPuck", adv, sizeof(adv)), 0);

    r.pressure_valid = true;
    size_t len = bthome_build_adv_extra(&r, "AirPuck", adv, sizeof(adv));
    CHECK_EQ(len, 3 + 4 + 8 + 2 + 7);
    CHECK_EQ(adv[3], 3 + 8);
    CHECK_EQ(adv[7], 0x40);
    CHECK_EQ(adv[8], 0x04);
}
