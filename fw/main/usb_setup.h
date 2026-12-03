/* Wired setup over the USB cable (tools/provision.py): Wi-Fi, MQTT broker and TLS pre-shared key.
 * Only active in setup mode, which needs the USER button held, so a connected computer cannot
 * change the settings on its own. */
#pragma once

#include <stdint.h>

#include "esp_err.h"

/* Serves setup commands until DONE (returns ESP_OK) or `timeout_s` without one (ESP_ERR_TIMEOUT). */
esp_err_t usb_setup_run(uint32_t timeout_s);
