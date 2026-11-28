#include "airpuck/sensirion.h"
#include "check.h"

void test_calibration(void)
{
    /* set_ambient_pressure takes hPa (Pa / 100) and accepts 700..1200 */
    CHECK_EQ(scd4x_pressure_param(101325.0f), 1013);
    CHECK_EQ(scd4x_pressure_param(96852.0f), 969);
    CHECK_EQ(scd4x_pressure_param(84000.0f), 840);               /* about 1500 m */
    CHECK_EQ(scd4x_pressure_param(50000.0f), 700);
    CHECK_EQ(scd4x_pressure_param(130000.0f), 1200);
    CHECK_EQ(scd4x_pressure_param(NAN), 1013);                   /* no reading: the sensor's default */

    /* forced recalibration answer: 0xFFFF = failed, otherwise correction + 0x8000 */
    int16_t correction = 99;
    CHECK(scd4x_frc_correction(0x8000, &correction));
    CHECK_EQ(correction, 0);
    CHECK(scd4x_frc_correction(0x7FE9, &correction));
    CHECK_EQ(correction, -23);
    CHECK(scd4x_frc_correction(0x8017, &correction));
    CHECK_EQ(correction, 23);
    CHECK(!scd4x_frc_correction(0xFFFF, &correction));

    /* the fresh-air reference must be a believable outdoor level */
    CHECK_EQ(scd4x_fresh_air_ppm(425), 425);
    CHECK_EQ(scd4x_fresh_air_ppm(0), SCD4X_FRESH_AIR_DEFAULT_PPM);
    CHECK_EQ(scd4x_fresh_air_ppm(900), SCD4X_FRESH_AIR_DEFAULT_PPM);
    CHECK_EQ(SCD4X_CMD_SET_ASC_TARGET, 0x243A);

    /* the outdoor calibration only runs on air that could be outdoor air: a long press in an
     * occupied room must not drag the sensor down to the reference */
    CHECK(scd4x_frc_plausible(440, 425));
    CHECK(scd4x_frc_plausible(560, 425));     /* a sensor 135 ppm high is what calibration is for */
    CHECK(scd4x_frc_plausible(330, 425));
    CHECK(!scd4x_frc_plausible(1200, 425));
    CHECK(!scd4x_frc_plausible(700, 425));
    CHECK(!scd4x_frc_plausible(250, 425));
    CHECK(!scd4x_frc_plausible(0, 425));
}
