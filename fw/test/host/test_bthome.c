#include "airpuck/bthome.h"
#include "check.h"

void test_bthome(void)
{
    airpuck_readings_t r = {
        .co2_valid = true, .climate_valid = true, .pm_valid = true,
        .co2_ppm = 842, .temperature_c = 23.45f, .humidity_rh = 45.5f, .pm2_5 = 12.4f,
        .battery_percent = 87,
    };
    uint8_t data[BTHOME_MAX_SERVICE_DATA];
    /* device info, then objects in ascending id order: battery, temperature, humidity, pm2.5, co2 */
    const uint8_t expect[] = {0x40, 0x01, 87, 0x02, 0x29, 0x09, 0x03, 0xC6, 0x11,
                              0x0D, 0x0C, 0x00, 0x12, 0x4A, 0x03};
    CHECK_EQ(bthome_encode(&r, data), sizeof(expect));
    CHECK_BYTES(data, expect, sizeof(expect));

    /* negative temperatures are two's complement, little endian: -5.25 C = -525 = 0xFDF3 */
    r.temperature_c = -5.25f;
    bthome_encode(&r, data);
    CHECK_EQ(data[4], 0xF3);
    CHECK_EQ(data[5], 0xFD);

    /* invalid measurements are left out; odd values are clamped */
    airpuck_readings_t partial = {.co2_valid = true, .co2_ppm = 400, .battery_percent = 250};
    const uint8_t expect_partial[] = {0x40, 0x01, 100, 0x12, 0x90, 0x01};
    CHECK_EQ(bthome_encode(&partial, data), sizeof(expect_partial));
    CHECK_BYTES(data, expect_partial, sizeof(expect_partial));
    airpuck_readings_t extreme = {.pm_valid = true, .pm2_5 = 1e9f};
    CHECK_EQ(bthome_encode(&extreme, data), 6);
    CHECK_EQ(data[4], 0xFF);
    CHECK_EQ(data[5], 0xFF);
    extreme.pm2_5 = -3.0f;
    bthome_encode(&extreme, data);
    CHECK_EQ(data[4], 0x00);

    /* complete advertisement: exactly the 31-byte legacy limit with the 7-letter name */
    r.temperature_c = 23.45f;
    uint8_t adv[31];
    size_t len = bthome_build_adv(&r, "AirPuck", adv, sizeof(adv));
    CHECK_EQ(len, 31);
    const uint8_t head[] = {0x02, 0x01, 0x06, 18, 0x16, 0xD2, 0xFC, 0x40};
    CHECK_BYTES(adv, head, sizeof(head));
    CHECK_EQ(adv[22], 8);
    CHECK_EQ(adv[23], 0x09);
    CHECK_BYTES(&adv[24], "AirPuck", 7);
    CHECK_EQ(bthome_build_adv(&r, "AirPuck-Kitchen", adv, sizeof(adv)), 0);   /* does not fit */
    CHECK_EQ(bthome_build_adv(&r, "AirPuck", adv, 20), 0);                   /* buffer too small */
}
