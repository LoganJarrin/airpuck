#include "airpuck/fb.h"

#include <string.h>

void fb_clear(fb_t *fb)
{
    memset(fb->px, 0xFF, sizeof(fb->px));
}

void fb_set(fb_t *fb, int x, int y, bool black)
{
    if (x < 0 || y < 0 || x >= FB_WIDTH || y >= FB_HEIGHT) {
        return;
    }
    uint8_t mask = (uint8_t)(0x80u >> (x & 7));
    uint8_t *byte = &fb->px[y * FB_STRIDE + (x >> 3)];
    *byte = black ? (uint8_t)(*byte & ~mask) : (uint8_t)(*byte | mask);
}

bool fb_is_black(const fb_t *fb, int x, int y)
{
    if (x < 0 || y < 0 || x >= FB_WIDTH || y >= FB_HEIGHT) {
        return false;
    }
    return (fb->px[y * FB_STRIDE + (x >> 3)] & (0x80u >> (x & 7))) == 0;
}

void fb_fill_rect(fb_t *fb, int x, int y, int w, int h, bool black)
{
    for (int row = y; row < y + h; row++) {
        for (int col = x; col < x + w; col++) {
            fb_set(fb, col, row, black);
        }
    }
}

void fb_hline(fb_t *fb, int x, int y, int w)
{
    fb_fill_rect(fb, x, y, w, 1, true);
}

void fb_vline(fb_t *fb, int x, int y, int h)
{
    fb_fill_rect(fb, x, y, 1, h, true);
}

void fb_rect(fb_t *fb, int x, int y, int w, int h)
{
    fb_hline(fb, x, y, w);
    fb_hline(fb, x, y + h - 1, w);
    fb_vline(fb, x, y, h);
    fb_vline(fb, x + w - 1, y, h);
}

void fb_rotate(const fb_t *src, fb_t *dst, int degrees)
{
    if (degrees != 90 && degrees != 180 && degrees != 270) {
        memcpy(dst->px, src->px, sizeof(dst->px));
        return;
    }
    fb_clear(dst);
    for (int y = 0; y < FB_HEIGHT; y++) {
        for (int x = 0; x < FB_WIDTH; x++) {
            if (!fb_is_black(src, x, y)) {
                continue;
            }
            if (degrees == 90) {
                fb_set(dst, FB_WIDTH - 1 - y, x, true);
            } else if (degrees == 180) {
                fb_set(dst, FB_WIDTH - 1 - x, FB_HEIGHT - 1 - y, true);
            } else {
                fb_set(dst, y, FB_HEIGHT - 1 - x, true);
            }
        }
    }
}

static const fb_glyph_t *glyph_for(const fb_font_t *font, char ch)
{
    unsigned index = (unsigned char)ch - font->first;
    return index < font->count ? &font->glyphs[index] : NULL;
}

static int gap_width(const fb_font_t *font)
{
    return font->line_height / 4;
}

int fb_text_width(const fb_font_t *font, const char *text)
{
    int width = 0;
    for (; *text; text++) {
        const fb_glyph_t *g = glyph_for(font, *text);
        width += g ? g->advance : gap_width(font);
    }
    return width;
}

int fb_text(fb_t *fb, const fb_font_t *font, int x, int y, const char *text)
{
    for (; *text; text++) {
        const fb_glyph_t *g = glyph_for(font, *text);
        if (!g) {
            x += gap_width(font);
            continue;
        }
        int stride = (g->width + 7) / 8;
        const uint8_t *rows = &font->bitmap[g->offset];
        for (int row = 0; row < g->height; row++) {
            for (int col = 0; col < g->width; col++) {
                if (rows[row * stride + (col >> 3)] & (0x80u >> (col & 7))) {
                    fb_set(fb, x + g->dx + col, y + g->dy + row, true);
                }
            }
        }
        x += g->advance;
    }
    return x;
}

int fb_text_right(fb_t *fb, const fb_font_t *font, int right_x, int y, const char *text)
{
    return fb_text(fb, font, right_x - fb_text_width(font, text), y, text);
}

int fb_text_centered(fb_t *fb, const fb_font_t *font, int centre_x, int y, const char *text)
{
    return fb_text(fb, font, centre_x - fb_text_width(font, text) / 2, y, text);
}
