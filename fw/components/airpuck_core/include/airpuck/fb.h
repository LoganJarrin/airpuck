/* 1-bit framebuffer for the 200x200 e-paper panel, with bitmap-font text. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FB_WIDTH 200
#define FB_HEIGHT 200
#define FB_STRIDE (FB_WIDTH / 8)
#define FB_BYTES (FB_STRIDE * FB_HEIGHT)

/* Bit = 1 is white, as the panel's black/white RAM expects; MSB is the leftmost pixel. */
typedef struct {
    uint8_t px[FB_BYTES];
} fb_t;

typedef struct {
    uint16_t offset;               /* into the font bitmap */
    uint8_t width, height;
    int8_t dx, dy;                 /* glyph box position relative to the pen and the line top */
    uint8_t advance;
} fb_glyph_t;

typedef struct {
    uint8_t first, count;          /* contiguous character range */
    uint8_t line_height, ascent;
    const fb_glyph_t *glyphs;
    const uint8_t *bitmap;
} fb_font_t;

extern const fb_font_t font_small;   /* ASCII 0x20..0x7E, labels */
extern const fb_font_t font_medium;  /* '-' '.' '/' and digits */
extern const fb_font_t font_big;     /* '-' '.' '/' and digits */

void fb_clear(fb_t *fb);
void fb_set(fb_t *fb, int x, int y, bool black);
bool fb_is_black(const fb_t *fb, int x, int y);
void fb_fill_rect(fb_t *fb, int x, int y, int w, int h, bool black);
void fb_rect(fb_t *fb, int x, int y, int w, int h);
void fb_hline(fb_t *fb, int x, int y, int w);
void fb_vline(fb_t *fb, int x, int y, int h);

/* Copies `src` into `dst` turned clockwise by 0, 90, 180 or 270 degrees (other values: 0). */
void fb_rotate(const fb_t *src, fb_t *dst, int degrees);

/* Width of `text` in pixels (characters outside the font count as a space-sized gap). */
int fb_text_width(const fb_font_t *font, const char *text);

/* Draws `text` with its line top at y; returns the x position after the last glyph. */
int fb_text(fb_t *fb, const fb_font_t *font, int x, int y, const char *text);
int fb_text_right(fb_t *fb, const fb_font_t *font, int right_x, int y, const char *text);
int fb_text_centered(fb_t *fb, const fb_font_t *font, int centre_x, int y, const char *text);

#ifdef __cplusplus
}
#endif
