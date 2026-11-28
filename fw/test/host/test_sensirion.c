#include "airpuck/sensirion.h"
#include "check.h"

static void word(uint16_t value, uint8_t out[3])
{
    out[0] = (uint8_t)(value >> 8);
    out[1] = (uint8_t)value;
    out[2] = sensirion_crc8(out, 2);
}

void test_sensirion(void)
{
    /* CRC example from every Sensirion datasheet */
    const uint8_t beef[] = {0xBE, 0xEF};
    CHECK_EQ(sensirion_crc8(beef, 2), 0x92);

    /* SCD4x datasheet: set_temperature_offset 0x241D with 0x07E6 -> CRC 0x48 */
    uint8_t cmd[5];
    CHECK_EQ(scd4x_encode_command_arg(SCD4X_CMD_SET_TEMPERATURE_OFFSET, 0x07E6, cmd), 5);
    const uint8_t expect_cmd[] = {0x24, 0x1D, 0x07, 0xE6, 0x48};
    CHECK_BYTES(cmd, expect_cmd, 5);
    CHECK_EQ(scd4x_encode_command(SCD4X_CMD_MEASURE_SINGLE_SHOT, cmd), 2);
    CHECK_EQ(cmd[0], 0x21);
    CHECK_EQ(cmd[1], 0x9D);

    /* SCD4x datasheet read_measurement example: 500 ppm, 25 C, 37 % */
    const uint8_t rx[9] = {0x01, 0xF4, 0x33, 0x66, 0x67, 0xA2, 0x5E, 0xB9, 0x3C};
    scd4x_reading_t r;
    CHECK(scd4x_decode_measurement(rx, &r));
    CHECK_EQ(r.co2_ppm, 500);
    CHECK_NEAR(r.temperature_c, 25.0, 0.01);
    CHECK_NEAR(r.humidity_rh, 37.0, 0.01);

    uint8_t bad[9];
    memcpy(bad, rx, 9);
    bad[4] ^= 0x01;                               /* corrupt the temperature word */
    CHECK(!scd4x_decode_measurement(bad, &r));

    CHECK(!scd4x_data_ready(0x8000));
    CHECK(scd4x_data_ready(0x8006));

    /* ASC periods (Sensirion low-power note: 3360 shots -> 280, 960 shots -> 80) */
    CHECK_EQ(scd4x_asc_period_param(7 * 24, 180), 280);
    CHECK_EQ(scd4x_asc_period_param(2 * 24, 180), 80);
    CHECK_EQ(scd4x_asc_period_param(44, 300), 44);
    CHECK_EQ(scd4x_asc_period_param(44, 600), 20);    /* 22 rounded down to a multiple of 4 */
    CHECK_EQ(scd4x_asc_period_param(1, 3600), 4);     /* never below the minimum */
    CHECK_EQ(scd4x_asc_period_param(44, 0), 44);      /* zero interval falls back to 5 min */

    /* SHT4x: T = -45 + 175 * raw / 65535, RH = -6 + 125 * raw / 65535 */
    uint8_t sht[6];
    word(0x6666, &sht[0]);
    word(0x8000, &sht[3]);
    sht4x_reading_t s;
    CHECK(sht4x_decode_measurement(sht, &s));
    CHECK_NEAR(s.temperature_c, 25.0, 0.01);
    CHECK_NEAR(s.humidity_rh, 56.5, 0.01);
    word(0x0000, &sht[3]);
    CHECK(sht4x_decode_measurement(sht, &s));
    CHECK_NEAR(s.humidity_rh, 0.0, 1e-6);         /* clamped at 0 */
    word(0xFFFF, &sht[3]);
    CHECK(sht4x_decode_measurement(sht, &s));
    CHECK_NEAR(s.humidity_rh, 100.0, 1e-6);       /* clamped at 100 */
    sht[5] ^= 0xFF;
    CHECK(!sht4x_decode_measurement(sht, &s));
}
