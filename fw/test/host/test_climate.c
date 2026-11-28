#include "airpuck/climate.h"
#include "check.h"

void test_climate(void)
{
    /* saturation vapour pressure over water against published tables (hPa) */
    CHECK_NEAR(climate_saturation_hpa(0.0f), 6.11, 0.02);
    CHECK_NEAR(climate_saturation_hpa(20.0f), 23.39, 0.08);
    CHECK_NEAR(climate_saturation_hpa(25.0f), 31.69, 0.10);
    CHECK_NEAR(climate_saturation_hpa(40.0f), 73.85, 0.25);
    CHECK_NEAR(climate_saturation_hpa(-10.0f), 2.86, 0.02);

    /* the same air read by a warmer sensor looks drier; referring it back raises the figure */
    CHECK_NEAR(climate_rh_at(45.0f, 26.0f, 25.0f), 47.75, 0.1);
    CHECK_NEAR(climate_rh_at(50.0f, 25.0f, 25.0f), 50.0, 0.001);
    CHECK_NEAR(climate_rh_at(99.0f, 26.0f, 20.0f), 100.0, 0.001);     /* limited to saturation */
    CHECK_NEAR(climate_rh_at(-3.0f, 25.0f, 24.0f), 0.0, 0.001);

    CHECK_NEAR(climate_dew_point_c(25.0f, 50.0f), 13.86, 0.1);
    CHECK_NEAR(climate_dew_point_c(20.0f, 100.0f), 20.0, 0.01);
    CHECK(climate_dew_point_c(20.0f, 0.0f) < -40.0f);                  /* bone dry: finite, very low */
    CHECK_NEAR(climate_absolute_humidity_gm3(25.0f, 50.0f), 11.5, 0.1);

    /* heat flowing along the arm: tip 25.40 C, root 26.40 C, ratio 0.8 -> 0.80 C is removed */
    const climate_raw_t raw = {.tip_c = 25.40f, .tip_rh = 44.0f, .base_c = 26.40f};
    climate_ambient_t a = climate_ambient(&raw, 0.8f, 0.0f);
    CHECK_NEAR(a.correction_c, 0.80, 0.001);
    CHECK_NEAR(a.temperature_c, 24.60, 0.001);
    CHECK_NEAR(a.humidity_rh, climate_rh_at(44.0f, 25.40f, 24.60f), 0.001);
    CHECK(a.humidity_rh > 44.0f);
    /* the dew point is a property of the air, not of where it is read */
    CHECK_NEAR(a.dew_point_c, climate_dew_point_c(25.40f, 44.0f), 0.05);

    /* no gradient: the tip reading passes through; the user trim is subtracted */
    const climate_raw_t level = {.tip_c = 21.00f, .tip_rh = 50.0f, .base_c = 21.00f};
    a = climate_ambient(&level, 0.8f, 0.0f);
    CHECK_NEAR(a.temperature_c, 21.00, 0.001);
    CHECK_NEAR(a.humidity_rh, 50.0, 0.01);
    a = climate_ambient(&level, 0.8f, 0.15f);
    CHECK_NEAR(a.temperature_c, 20.85, 0.001);
    CHECK_NEAR(a.correction_c, 0.15, 0.001);

    /* board colder than the tip (brought in from the cold): the correction changes sign */
    const climate_raw_t cold = {.tip_c = 20.00f, .tip_rh = 40.0f, .base_c = 19.50f};
    a = climate_ambient(&cold, 0.8f, 0.0f);
    CHECK_NEAR(a.temperature_c, 20.40, 0.001);

    /* a wild gradient (sensor fault) cannot move the result by more than the limit */
    const climate_raw_t fault = {.tip_c = 22.00f, .tip_rh = 40.0f, .base_c = 60.00f};
    a = climate_ambient(&fault, 0.8f, 0.0f);
    CHECK_NEAR(a.correction_c, CLIMATE_MAX_CORRECTION_C, 0.001);
    CHECK_NEAR(a.temperature_c, 22.00 - CLIMATE_MAX_CORRECTION_C, 0.001);

    /* no reference reading: fall back to the tip sensor alone */
    const climate_raw_t alone = {.tip_c = 23.30f, .tip_rh = 55.0f, .base_c = NAN};
    a = climate_ambient(&alone, 0.8f, 0.0f);
    CHECK_NEAR(a.temperature_c, 23.30, 0.001);
    CHECK_NEAR(a.humidity_rh, 55.0, 0.01);
    CHECK_NEAR(a.correction_c, 0.0, 0.001);
}
