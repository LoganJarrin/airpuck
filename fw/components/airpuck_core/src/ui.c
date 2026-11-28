#include "airpuck/ui.h"

#include <stdio.h>

#define MARGIN 8
#define STATUS_Y 3
#define CO2_LABEL_Y 24
#define CO2_VALUE_Y 25
#define LEVEL_Y 103
#define DIVIDER_Y 122
#define COLUMN_W 66
#define COL_LABEL_Y 127
#define COL_VALUE_Y 141
#define COL_UNIT_Y 178

static void draw_battery(fb_t *fb, int x, int y, uint8_t percent)
{
    const int w = 24, h = 12;
    fb_rect(fb, x, y, w, h);
    fb_fill_rect(fb, x + w, y + 3, 2, h - 6, true);             /* terminal nub */
    int fill = (w - 4) * (percent > 100 ? 100 : percent) / 100;
    fb_fill_rect(fb, x + 2, y + 2, fill, h - 4, true);
}

static void draw_status_bar(fb_t *fb, const airpuck_readings_t *r, const ui_status_t *status)
{
    char text[16];
    draw_battery(fb, MARGIN, STATUS_Y + 2, r->battery_percent);
    if (r->charging) {
        snprintf(text, sizeof(text), "+%u%%", r->battery_percent);
    } else if (r->usb_power) {
        snprintf(text, sizeof(text), "USB");
    } else {
        snprintf(text, sizeof(text), "%u%%", r->battery_percent);
    }
    fb_text(fb, &font_small, MARGIN + 31, STATUS_Y, text);
    int right = FB_WIDTH - MARGIN;
    if (status->setup_mode) {
        fb_text_right(fb, &font_small, right, STATUS_Y, "SETUP");
        return;
    }
    if (status->wifi_ok) {
        right = FB_WIDTH - MARGIN - fb_text_width(&font_small, "WiFi");
        fb_text(fb, &font_small, right, STATUS_Y, "WiFi");
        right -= 8;
    }
    if (status->ble_on) {
        fb_text_right(fb, &font_small, right, STATUS_Y, "BLE");
    }
}

static void draw_level_bar(fb_t *fb, const airpuck_readings_t *r)
{
    const int seg_w = 26, seg_h = 13, gap = 4;
    bool known = r->co2_valid || r->pm_valid;
    air_level_t level = air_level_overall(r);
    for (int i = 0; i < 4; i++) {
        int x = MARGIN + i * (seg_w + gap);
        fb_rect(fb, x, LEVEL_Y, seg_w, seg_h);
        if (known && i <= (int)level) {
            fb_fill_rect(fb, x + 2, LEVEL_Y + 2, seg_w - 4, seg_h - 4, true);
        }
    }
    fb_text_right(fb, &font_small, FB_WIDTH - MARGIN, LEVEL_Y - 2, known ? air_level_name(level) : "WAIT");
}

static void draw_column(fb_t *fb, int index, const char *label, const char *value, const char *unit)
{
    int centre = index * COLUMN_W + COLUMN_W / 2 + 1;
    fb_text_centered(fb, &font_small, centre, COL_LABEL_Y, label);
    fb_text_centered(fb, &font_medium, centre, COL_VALUE_Y, value);
    fb_text_centered(fb, &font_small, centre, COL_UNIT_Y, unit);
}

void ui_render_main(fb_t *fb, const airpuck_readings_t *r, const ui_status_t *status)
{
    char text[16];
    fb_clear(fb);
    draw_status_bar(fb, r, status);
    fb_hline(fb, 0, 20, FB_WIDTH);

    fb_text(fb, &font_small, MARGIN, CO2_LABEL_Y, "CO2");
    fb_text_right(fb, &font_small, FB_WIDTH - MARGIN, CO2_LABEL_Y, "ppm");
    if (r->co2_valid) {
        snprintf(text, sizeof(text), "%u", r->co2_ppm);
    } else {
        snprintf(text, sizeof(text), "---");
    }
    fb_text_centered(fb, &font_big, FB_WIDTH / 2, CO2_VALUE_Y, text);
    draw_level_bar(fb, r);

    fb_hline(fb, 0, DIVIDER_Y, FB_WIDTH);
    fb_vline(fb, COLUMN_W, DIVIDER_Y, FB_HEIGHT - DIVIDER_Y);
    fb_vline(fb, 2 * COLUMN_W + 1, DIVIDER_Y, FB_HEIGHT - DIVIDER_Y);

    if (r->pm_valid) {
        snprintf(text, sizeof(text), r->pm2_5 < 9.95f ? "%.1f" : "%.0f", (double)r->pm2_5);
    } else {
        snprintf(text, sizeof(text), "--");
    }
    draw_column(fb, 0, "PM2.5", text, "ug/m3");
    if (r->climate_valid) {
        snprintf(text, sizeof(text), "%.1f", (double)r->temperature_c);
    } else {
        snprintf(text, sizeof(text), "--");
    }
    draw_column(fb, 1, "TEMP", text, "deg C");
    if (r->climate_valid) {
        snprintf(text, sizeof(text), "%.0f", (double)r->humidity_rh);
    } else {
        snprintf(text, sizeof(text), "--");
    }
    draw_column(fb, 2, "RH", text, "%");
}

void ui_render_message(fb_t *fb, const char *title, const char *line1, const char *line2,
                       const char *line3)
{
    fb_clear(fb);
    fb_fill_rect(fb, 0, 0, FB_WIDTH, 30, true);
    /* title in white on the black band: draw black text on a scratch row, then invert it */
    int width = fb_text_width(&font_small, title);
    int x0 = (FB_WIDTH - width) / 2;
    fb_fill_rect(fb, x0 - 4, 5, width + 8, 20, false);
    fb_text(fb, &font_small, x0, 6, title);
    const char *lines[] = {line1, line2, line3};
    for (int i = 0; i < 3; i++) {
        if (lines[i]) {
            fb_text_centered(fb, &font_small, FB_WIDTH / 2, 70 + i * 30, lines[i]);
        }
    }
    fb_rect(fb, 0, 0, FB_WIDTH, FB_HEIGHT);
}
