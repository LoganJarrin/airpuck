/* Over-the-air update from an HTTPS URL, accepted only if the downloaded image's SHA-256 matches the
 * one in the offer. The new image boots in a pending state and rolls back on its own unless it
 * completes a measurement cycle (see app_main.c). */
#pragma once

#include "airpuck/command.h"
#include <stdbool.h>

#include "esp_err.h"

esp_err_t ota_apply(const ota_offer_t *offer);

/* Called once a cycle has completed: confirms a freshly installed image so it is kept. */
void ota_confirm_running_image(void);

/* True while a freshly installed image has not confirmed itself yet; no new update is started then. */
bool ota_running_image_pending(void);
