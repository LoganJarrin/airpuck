/* Battery, charger status and the switched 5 V rail. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t power_init(void);

/* Battery voltage in millivolts (averaged, calibrated). */
uint16_t power_battery_mv(void);

bool power_usb_present(void);
bool power_charging(void);
bool power_button_pressed(void);

/* Switches the 5 V boost converter that feeds the PM sensor. */
void power_pm_rail(bool on);

/* Latches the control pins and enters deep sleep; wakes on timer, button or USB plug-in.
 * seconds = 0 sleeps until a button press or USB power. Does not return. */
void power_deep_sleep(uint32_t seconds, bool wake_on_usb) __attribute__((noreturn));
