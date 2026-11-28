#include "airpuck/tmp117.h"
#include "check.h"

void test_tmp117(void)
{
    /* datasheet examples: 7.8125 mC per count, two's complement */
    CHECK_NEAR(tmp117_temperature_c(0x0C80), 25.0, 1e-4);
    CHECK_NEAR(tmp117_temperature_c(0xF380), -25.0, 1e-4);
    CHECK_NEAR(tmp117_temperature_c(0x0000), 0.0, 1e-6);
    CHECK_NEAR(tmp117_temperature_c(0x0001), 0.0078125, 1e-7);
    CHECK_NEAR(tmp117_temperature_c(0x7FFF), 255.9921875, 1e-4);

    CHECK(tmp117_data_ready(0x2000));
    CHECK(!tmp117_data_ready(0x1FFF));
    /* one-shot conversion (MOD = 11), 8 averages (AVG = 01); the part shuts down afterwards */
    CHECK_EQ(TMP117_CONFIG_ONE_SHOT_AVG8, 0x0C20);
    CHECK(tmp117_is_device(0x0117));
    CHECK(tmp117_is_device(0x3117));                             /* revision bits vary */
    CHECK(!tmp117_is_device(0x0116));
    CHECK(!tmp117_is_device(0xFFFF));
}
