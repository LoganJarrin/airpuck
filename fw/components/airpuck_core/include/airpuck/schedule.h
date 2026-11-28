/* Decides what a wake-up has to do. Pure logic so the duty cycle can be tested on a PC. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t cycle_seconds;        /* wake period on battery (CO2 + T/RH every cycle) */
    uint16_t usb_cycle_seconds;    /* wake period on USB power. Kept equal to cycle_seconds: the CO2
                                      sensor's self-calibration counts measurements, and the board's
                                      own heat should not depend on how the device is powered */
    uint8_t pm_every;              /* run the PM sensor every N cycles on battery */
    uint8_t usb_pm_every;          /* ... on USB power */
    uint8_t report_every;          /* Wi-Fi report every N cycles on battery */
    uint8_t full_refresh_every;    /* full e-paper refresh every N cycles (others are partial) */
    uint16_t low_battery_mv;       /* below this: PM sensor and Wi-Fi are skipped */
    uint16_t critical_battery_mv;  /* below this: show "charge me" once and sleep until USB */
} schedule_config_t;

typedef struct {
    bool measure_pm;
    bool report_wifi;
    bool full_refresh;
    bool shutdown;                 /* battery critical: stop cycling */
    uint32_t sleep_seconds;
} schedule_plan_t;

typedef enum {
    WAKE_TIMER = 0,
    WAKE_BUTTON,
    WAKE_USB,
    WAKE_COLD_BOOT,
} wake_reason_t;

schedule_config_t schedule_default_config(void);

/* Sets the measurement interval (limited to 60..3600 s) for battery and USB together. */
void schedule_set_interval(schedule_config_t *cfg, uint32_t seconds);

schedule_plan_t schedule_plan(const schedule_config_t *cfg, uint32_t cycle, wake_reason_t reason,
                              bool usb_power, uint16_t battery_mv, bool wifi_configured);

#ifdef __cplusplus
}
#endif
