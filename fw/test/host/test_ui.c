#include "airpuck/ui.h"
#include "check.h"

static int black_pixels(const fb_t *fb, int x, int y, int w, int h)
{
    int count = 0;
    for (int row = y; row < y + h; row++) {
        for (int col = x; col < x + w; col++) {
            count += fb_is_black(fb, col, row);
        }
    }
    return count;
}

/* Writes the framebuffer as a binary PBM so the layout can be looked at on a PC. */
static void dump(const fb_t *fb, const char *path)
{
    FILE *file = fopen(path, "wb");
    if (!file) {
        return;
    }
    fprintf(file, "P4\n%d %d\n", FB_WIDTH, FB_HEIGHT);
    for (int i = 0; i < FB_BYTES; i++) {
        fputc(~fb->px[i] & 0xFF, file);            /* PBM: 1 = black */
    }
    fclose(file);
}

void test_ui(void)
{
    static fb_t fb;

    /* framebuffer primitives */
    fb_clear(&fb);
    CHECK_EQ(black_pixels(&fb, 0, 0, FB_WIDTH, FB_HEIGHT), 0);
    fb_set(&fb, 0, 0, true);
    fb_set(&fb, 199, 199, true);
    fb_set(&fb, 200, 5, true);                     /* out of range: ignored */
    fb_set(&fb, -1, 5, true);
    CHECK(fb_is_black(&fb, 0, 0) && fb_is_black(&fb, 199, 199));
    CHECK(!fb_is_black(&fb, 200, 5) && !fb_is_black(&fb, 5, -1));
    CHECK_EQ(fb.px[0], 0x7F);                      /* MSB = leftmost pixel, 0 = black */
    fb_set(&fb, 0, 0, false);
    CHECK_EQ(fb.px[0], 0xFF);
    fb_clear(&fb);
    fb_rect(&fb, 10, 10, 20, 10);
    CHECK_EQ(black_pixels(&fb, 0, 0, FB_WIDTH, FB_HEIGHT), 2 * 20 + 2 * 8);

    /* rotation: the pixel at (10, 0) travels round the four edges */
    static fb_t turned;
    fb_clear(&fb);
    fb_set(&fb, 10, 0, true);
    fb_rotate(&fb, &turned, 0);
    CHECK(fb_is_black(&turned, 10, 0));
    fb_rotate(&fb, &turned, 90);
    CHECK(fb_is_black(&turned, 199, 10));
    fb_rotate(&fb, &turned, 180);
    CHECK(fb_is_black(&turned, 189, 199));
    fb_rotate(&fb, &turned, 270);
    CHECK(fb_is_black(&turned, 0, 189));
    CHECK_EQ(black_pixels(&turned, 0, 0, FB_WIDTH, FB_HEIGHT), 1);
    fb_rotate(&fb, &turned, 45);                   /* unsupported angle: plain copy */
    CHECK(fb_is_black(&turned, 10, 0));

    /* text metrics: digits are fixed-advance enough that width grows with length */
    CHECK(fb_text_width(&font_big, "888") > fb_text_width(&font_big, "88"));
    CHECK(fb_text_width(&font_big, "5000") <= FB_WIDTH - 8);     /* worst-case CO2 fits */
    CHECK_EQ(fb_text_width(&font_small, ""), 0);
    CHECK(fb_text_width(&font_medium, "A") > 0);                 /* not in font: gap, no crash */
    fb_clear(&fb);
    int end = fb_text(&fb, &font_small, 5, 5, "Hi");
    CHECK_EQ(end, 5 + fb_text_width(&font_small, "Hi"));
    CHECK(black_pixels(&fb, 0, 0, 60, 30) > 20);
    fb_clear(&fb);
    fb_text_right(&fb, &font_small, 190, 5, "ppm");
    CHECK_EQ(black_pixels(&fb, 190, 0, 10, 30), 0);              /* nothing right of the anchor */
    CHECK(black_pixels(&fb, 150, 0, 40, 30) > 20);

    /* main screen with everything valid */
    airpuck_readings_t r = {
        .co2_valid = true, .climate_valid = true, .pm_valid = true,
        .co2_ppm = 842, .temperature_c = 23.4f, .humidity_rh = 45.2f, .pm2_5 = 7.3f,
        .battery_mv = 3920, .battery_percent = 70,
    };
    ui_status_t status = {.wifi_ok = true, .ble_on = true};
    ui_render_main(&fb, &r, &status);
    dump(&fb, "build/screen_main.pbm");
    CHECK(fb_is_black(&fb, 100, 122));                           /* divider */
    CHECK(black_pixels(&fb, 20, 35, 160, 55) > 1200);            /* big CO2 digits */
    CHECK(black_pixels(&fb, 0, 124, 66, 76) > 150);              /* PM column has content */
    CHECK(black_pixels(&fb, 8, 103, 56, 13) > 300);              /* two level segments filled (FAIR) */
    CHECK(black_pixels(&fb, 70, 105, 22, 9) == 0);               /* third segment empty inside */
    int filled = black_pixels(&fb, 10, 7, 20, 8);                /* battery fill ~70 % */
    CHECK(filled > 90 && filled < 130);

    /* invalid values show dashes instead of stale numbers */
    airpuck_readings_t none = {.battery_percent = 5, .usb_power = true, .charging = true};
    ui_status_t setup = {.setup_mode = true};
    ui_render_main(&fb, &none, &setup);
    dump(&fb, "build/screen_empty.pbm");
    CHECK(black_pixels(&fb, 20, 35, 160, 55) < 500);
    CHECK(black_pixels(&fb, 140, 0, 60, 19) > 40);               /* "SETUP" in the status bar */
    CHECK(black_pixels(&fb, 10, 105, 22, 9) == 0);               /* no level shown before the first reading */

    /* high readings: 4-digit CO2, 3-digit PM, BAD level */
    airpuck_readings_t high = r;
    high.co2_ppm = 2150;
    high.pm2_5 = 148.0f;
    high.temperature_c = -12.3f;
    high.usb_power = true;
    ui_render_main(&fb, &high, &status);
    dump(&fb, "build/screen_high.pbm");
    CHECK(black_pixels(&fb, 100, 105, 22, 9) == 22 * 9);          /* fourth segment filled */

    ui_render_message(&fb, "SETUP", "Open the ESP BLE Prov app", "and pick AirPuck-1A2B", "PIN 12345678");
    dump(&fb, "build/screen_setup.pbm");
    CHECK(fb_is_black(&fb, 2, 2) && fb_is_black(&fb, 0, 199));
    CHECK(black_pixels(&fb, 10, 60, 180, 100) > 300);
    ui_render_message(&fb, "LOW BATTERY", "Connect USB-C to charge", NULL, NULL);
    CHECK(black_pixels(&fb, 10, 95, 180, 80) == 0);              /* absent lines draw nothing */

    /* every line the firmware shows on a message screen fits inside the border (centred, no wrap) */
    static const char *const message_lines[] = {
        "BATTERY EMPTY", "Connect USB-C to charge",
        "WI-FI SETUP", "Connect USB and run", "tools/provision.py", "USB: provision.py",
        "BLE: AirPuck-ABCDEF", "PIN 99999999", "UPDATING", "Do not unplug USB",
        "CO2 CALIBRATION", "Outdoors or by a window", "Takes 5 minutes", "Reference 600 ppm",
        "CO2 CALIBRATED", "Corrected by -32768 ppm",
        "NOT OUTDOOR AIR", "Read 65535 ppm", "Go outdoors or open a", "window wide, retry",
        "CALIBRATION FAILED", "Hold the button 10 s", "to try again",
    };
    for (size_t i = 0; i < sizeof(message_lines) / sizeof(message_lines[0]); i++) {
        int width = fb_text_width(&font_small, message_lines[i]);
        if (width > FB_WIDTH - 8) {
            printf("  too wide (%d px): %s\n", width, message_lines[i]);
        }
        CHECK(width <= FB_WIDTH - 8);
    }
}
