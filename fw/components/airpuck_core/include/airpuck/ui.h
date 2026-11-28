/* Screen layouts for the 200x200 e-paper panel (pure drawing, no hardware access). */
#pragma once

#include "airpuck/fb.h"
#include "airpuck/readings.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool wifi_ok;                  /* last Wi-Fi report succeeded */
    bool ble_on;                   /* BLE broadcasts are enabled */
    bool setup_mode;               /* waiting for provisioning over BLE */
} ui_status_t;

/* Main screen: CO2 large, PM2.5 / temperature / humidity below, status bar on top. */
void ui_render_main(fb_t *fb, const airpuck_readings_t *r, const ui_status_t *status);

/* Full-screen notice (setup instructions, low battery, sensor fault). */
void ui_render_message(fb_t *fb, const char *title, const char *line1, const char *line2,
                       const char *line3);

#ifdef __cplusplus
}
#endif
