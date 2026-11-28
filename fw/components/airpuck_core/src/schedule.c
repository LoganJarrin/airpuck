#include "airpuck/schedule.h"

schedule_config_t schedule_default_config(void)
{
    schedule_config_t cfg = {
        .cycle_seconds = 300,
        .usb_cycle_seconds = 300,      /* same cadence as on battery: see schedule.h */
        .pm_every = 3,
        .usb_pm_every = 3,
        .report_every = 3,
        .full_refresh_every = 12,
        .low_battery_mv = 3500,
        .critical_battery_mv = 3300,
    };
    return cfg;
}

void schedule_set_interval(schedule_config_t *cfg, uint32_t seconds)
{
    uint16_t limited = (uint16_t)(seconds < 60 ? 60 : (seconds > 3600 ? 3600 : seconds));
    cfg->cycle_seconds = limited;
    cfg->usb_cycle_seconds = limited;
}

static bool due(uint32_t cycle, uint8_t every)
{
    return every != 0 && cycle % every == 0;
}

schedule_plan_t schedule_plan(const schedule_config_t *cfg, uint32_t cycle, wake_reason_t reason,
                              bool usb_power, uint16_t battery_mv, bool wifi_configured)
{
    schedule_plan_t plan = {0};
    plan.sleep_seconds = usb_power ? cfg->usb_cycle_seconds : cfg->cycle_seconds;
    if (!usb_power && battery_mv != 0 && battery_mv < cfg->critical_battery_mv) {
        plan.shutdown = true;
        plan.full_refresh = true;
        return plan;
    }
    bool user = reason == WAKE_BUTTON || reason == WAKE_COLD_BOOT;
    bool low = !usb_power && battery_mv != 0 && battery_mv < cfg->low_battery_mv;
    plan.measure_pm = !low && (user || due(cycle, usb_power ? cfg->usb_pm_every : cfg->pm_every));
    plan.report_wifi = wifi_configured && !low && (usb_power || user || due(cycle, cfg->report_every));
    plan.full_refresh = user || reason == WAKE_USB || due(cycle, cfg->full_refresh_every);
    return plan;
}
