#include "airpuck/dps368.h"
#include "check.h"

void test_dps368(void)
{
    /* 24-bit two's complement results */
    const uint8_t top[] = {0x7F, 0xFF, 0xFF}, bottom[] = {0x80, 0x00, 0x00}, minus1[] = {0xFF, 0xFF, 0xFF};
    CHECK_EQ(dps368_raw24(top), 8388607);
    CHECK_EQ(dps368_raw24(bottom), -8388608);
    CHECK_EQ(dps368_raw24(minus1), -1);

    /* datasheet table 9: compensation scale factors by oversampling exponent */
    static const int32_t factors[] = {524288, 1572864, 3670016, 7864320, 253952, 516096, 1040384, 2088960};
    for (uint8_t i = 0; i < 8; i++) {
        CHECK_EQ(dps368_scale_factor(i), factors[i]);
    }
    CHECK_EQ(dps368_scale_factor(8), 0);

    /* datasheet table 18: coefficient layout. c0 = 210, c1 = -285, c00 = 81507, c10 = -67000,
     * c01 = -2520, c11 = 1250, c20 = -9200, c21 = 110, c30 = -1150 */
    const uint8_t raw[DPS368_COEF_LEN] = {0x0D, 0x2E, 0xE3, 0x13, 0xE6, 0x3E, 0xFA, 0x48, 0xF6, 0x28,
                                          0x04, 0xE2, 0xDC, 0x10, 0x00, 0x6E, 0xFB, 0x82};
    dps368_coef_t c;
    dps368_parse_coef(raw, &c);
    CHECK_EQ(c.c0, 210);
    CHECK_EQ(c.c1, -285);
    CHECK_EQ(c.c00, 81507);
    CHECK_EQ(c.c10, -67000);
    CHECK_EQ(c.c01, -2520);
    CHECK_EQ(c.c11, 1250);
    CHECK_EQ(c.c20, -9200);
    CHECK_EQ(c.c21, 110);
    CHECK_EQ(c.c30, -1150);

    /* datasheet section 4.9: temperature at single oversampling, pressure at 16x */
    const int32_t kt = dps368_scale_factor(0), kp = dps368_scale_factor(4);
    const int32_t raw_t = 157286, raw_p = -63488;                /* scaled: 0.3 and -0.25 */
    CHECK_NEAR(dps368_temperature_c(&c, raw_t, kt), 105.0 - 285.0 * 0.3, 0.01);
    const double ts = (double)raw_t / kt, ps = (double)raw_p / kp;
    const double expect = 81507.0 + ps * (-67000.0 + ps * (-9200.0 + ps * -1150.0)) + ts * -2520.0 +
                          ts * ps * (1250.0 + ps * 110.0);
    CHECK_NEAR(expect, 96852.3, 1.0);                            /* worked by hand: 968.5 hPa */
    CHECK_NEAR(dps368_pressure_pa(&c, raw_p, raw_t, kp, kt), expect, 0.5);

    /* status and configuration helpers */
    CHECK(dps368_ready(0xC0));
    CHECK(!dps368_ready(0x80));                                  /* coefficients ready, sensor not */
    CHECK(!dps368_ready(0x40));
    CHECK(dps368_result_ready(0x10, DPS368_MEAS_PRESSURE));
    CHECK(dps368_result_ready(0x20, DPS368_MEAS_TEMPERATURE));
    CHECK(!dps368_result_ready(0x20, DPS368_MEAS_PRESSURE));
    CHECK_EQ(dps368_shift_bits(4, 0), 0x04);                     /* pressure above 8x needs P_SHIFT */
    CHECK_EQ(dps368_shift_bits(3, 3), 0x00);
    CHECK_EQ(dps368_shift_bits(6, 5), 0x0C);
    CHECK_EQ(dps368_tmp_cfg(0x80, 0), 0x80);                     /* follow the coefficient source bit */
    CHECK_EQ(dps368_tmp_cfg(0x00, 2), 0x02);

    /* Infineon's driver writes this sequence to every DPS3xx after start-up to correct a fuse-bit
     * fault on some parts that gives a wrong temperature; it is harmless on parts without it */
    const uint8_t fix[][2] = {{0x0E, 0xA5}, {0x0F, 0x96}, {0x62, 0x02}, {0x0E, 0x00}, {0x0F, 0x00}};
    CHECK_EQ(DPS368_TEMP_FIX_LEN, 5);
    CHECK_BYTES(dps368_temp_fix, fix, sizeof(fix));

    /* only believable pressures are passed on to the CO2 sensor */
    CHECK(dps368_plausible_pa(101325.0f));
    CHECK(dps368_plausible_pa(70000.0f));
    CHECK(!dps368_plausible_pa(20000.0f));
    CHECK(!dps368_plausible_pa(130000.0f));
    CHECK(!dps368_plausible_pa(NAN));
}
