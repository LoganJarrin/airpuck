#include "airpuck/schedule.h"
#include "check.h"

void test_schedule(void)
{
    schedule_config_t cfg = schedule_default_config();
    schedule_plan_t p;

    /* ordinary battery cycle: CO2/climate only, partial refresh, 5 minute sleep */
    p = schedule_plan(&cfg, 1, WAKE_TIMER, false, 3900, true);
    CHECK(!p.measure_pm && !p.report_wifi && !p.full_refresh && !p.shutdown);
    CHECK_EQ(p.sleep_seconds, 300);

    /* every third cycle runs the PM sensor and reports over Wi-Fi */
    p = schedule_plan(&cfg, 3, WAKE_TIMER, false, 3900, true);
    CHECK(p.measure_pm && p.report_wifi && !p.full_refresh);
    p = schedule_plan(&cfg, 3, WAKE_TIMER, false, 3900, false);
    CHECK(p.measure_pm && !p.report_wifi);            /* no Wi-Fi credentials stored */

    /* hourly full refresh clears ghosting */
    p = schedule_plan(&cfg, 12, WAKE_TIMER, false, 3900, true);
    CHECK(p.full_refresh && p.measure_pm);

    /* a button press or first boot does everything now */
    p = schedule_plan(&cfg, 1, WAKE_BUTTON, false, 3900, true);
    CHECK(p.measure_pm && p.report_wifi && p.full_refresh);
    p = schedule_plan(&cfg, 0, WAKE_COLD_BOOT, false, 0, false);
    CHECK(p.measure_pm && p.full_refresh && !p.shutdown);   /* 0 mV = not measured yet */

    /* low battery: keep CO2 and the display, drop the two big consumers */
    p = schedule_plan(&cfg, 3, WAKE_TIMER, false, 3450, true);
    CHECK(!p.measure_pm && !p.report_wifi && !p.shutdown);
    p = schedule_plan(&cfg, 3, WAKE_BUTTON, false, 3450, true);
    CHECK(!p.measure_pm && !p.report_wifi && p.full_refresh);

    /* critical battery: one last screen, then stop */
    p = schedule_plan(&cfg, 5, WAKE_TIMER, false, 3250, true);
    CHECK(p.shutdown && p.full_refresh && !p.measure_pm && !p.report_wifi);

    /* on USB the battery voltage does not matter and every cycle is reported, but the cadence stays
     * the same: the CO2 sensor's self-calibration timing and the board's own heat must not depend on
     * how the device is powered */
    p = schedule_plan(&cfg, 3, WAKE_TIMER, true, 3250, true);
    CHECK(!p.shutdown && p.measure_pm && p.report_wifi);
    CHECK_EQ(p.sleep_seconds, 300);
    CHECK_EQ(cfg.usb_cycle_seconds, cfg.cycle_seconds);
    p = schedule_plan(&cfg, 4, WAKE_TIMER, true, 4100, true);
    CHECK(!p.measure_pm && p.report_wifi);
    p = schedule_plan(&cfg, 5, WAKE_USB, false, 3900, true);
    CHECK(p.full_refresh);                             /* show the charging state at once */

    /* changing the interval moves the battery and USB cadence together, within 60..3600 s */
    schedule_config_t custom = schedule_default_config();
    schedule_set_interval(&custom, 600);
    CHECK_EQ(custom.cycle_seconds, 600);
    CHECK_EQ(custom.usb_cycle_seconds, 600);
    CHECK_EQ(schedule_plan(&custom, 1, WAKE_TIMER, true, 4000, true).sleep_seconds, 600);
    schedule_set_interval(&custom, 10);
    CHECK_EQ(custom.cycle_seconds, 60);
    CHECK_EQ(custom.usb_cycle_seconds, 60);
    schedule_set_interval(&custom, 99999);
    CHECK_EQ(custom.cycle_seconds, 3600);

    /* an interval of 0 disables that activity */
    cfg.pm_every = 0;
    cfg.full_refresh_every = 0;
    p = schedule_plan(&cfg, 6, WAKE_TIMER, false, 3900, true);
    CHECK(!p.measure_pm && !p.full_refresh);
}
