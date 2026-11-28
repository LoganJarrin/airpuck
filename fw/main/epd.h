/* SSD1681 driver for the Good Display GDEY0154D67 (1.54", 200x200, black/white). */
#pragma once

#include <stdbool.h>

#include "airpuck/fb.h"
#include "esp_err.h"

esp_err_t epd_init(void);

/* Shows `fb`. A full refresh flashes the panel (about 2 s) and clears ghosting; a partial
 * refresh (about 0.5 s) needs `previous`, the frame currently on the glass. The panel is put
 * back into deep sleep afterwards, where it draws about 1 uA. */
esp_err_t epd_show(const fb_t *fb, const fb_t *previous, bool full_refresh);

/* Keeps the panel control lines at their idle levels through MCU deep sleep. */
void epd_hold_pins(void);
