/*
 * temp_display.c - Temperature rendering for the Pico Scroll Pack
 *
 * Bitmap fonts and layout code that draw a temperature centred on the 17x7
 * display.
 *
 * Written in 2026 by Johan Kanflo
 *
 * To the extent possible under law, the author(s) have dedicated all copyright
 * and related and neighboring rights to this software to the public domain
 * worldwide. This software is distributed without any warranty.
 *
 * You should have received a copy of the CC0 Public Domain Dedication along
 * with this software. If not, see
 * <http://creativecommons.org/publicdomain/zero/1.0/>.
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scroll.h"
#include "temp_display.h"

/*
 * Glyphs are 7 rows (full display height). Each row is a bitmask with the
 * leftmost column in bit (width - 1).
 */
typedef struct {
    uint8_t width;
    uint8_t rows[SCROLL_HEIGHT];
} glyph_t;

/*
 * 7x7 digits, minus and degree signs from the MicroPython hass-thermometer
 * project, drawn at the same positions as there.
 */
static const glyph_t digits[10] = {
    {7, {0x1C, 0x26, 0x63, 0x63, 0x63, 0x32, 0x1C}}, /* 0 */
    {7, {0x18, 0x38, 0x18, 0x18, 0x18, 0x18, 0x7E}}, /* 1 */
    {7, {0x3E, 0x63, 0x07, 0x1E, 0x3C, 0x70, 0x7F}}, /* 2 */
    {7, {0x3F, 0x06, 0x0C, 0x1E, 0x03, 0x63, 0x3E}}, /* 3 */
    {7, {0x0E, 0x1E, 0x36, 0x66, 0x7F, 0x06, 0x06}}, /* 4 */
    {7, {0x7E, 0x60, 0x7E, 0x03, 0x03, 0x63, 0x3E}}, /* 5 */
    {7, {0x1E, 0x30, 0x60, 0x7E, 0x63, 0x63, 0x3E}}, /* 6 */
    {7, {0x7F, 0x63, 0x06, 0x0C, 0x18, 0x18, 0x18}}, /* 7 */
    {7, {0x3C, 0x62, 0x72, 0x3C, 0x4F, 0x43, 0x3E}}, /* 8 */
    {7, {0x3E, 0x63, 0x63, 0x3F, 0x03, 0x06, 0x3C}}, /* 9 */
};

/*
 * Regular 5x7 digits, used only for small negative values shown with one
 * decimal ("-0.3"), which would not fit in the bold font.
 */
static const glyph_t small_digits[10] = {
    {5, {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}}, /* 0 */
    {5, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}}, /* 1 */
    {5, {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}}, /* 2 */
    {5, {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}}, /* 3 */
    {5, {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}}, /* 4 */
    {5, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}}, /* 5 */
    {5, {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}}, /* 6 */
    {5, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}}, /* 7 */
    {5, {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}}, /* 8 */
    {5, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}}, /* 9 */
};

static const glyph_t glyph_dot    = {1, {0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x1}};
static const glyph_t glyph_minus  = {3, {0x0, 0x0, 0x0, 0x7, 0x7, 0x0, 0x0}};
static const glyph_t glyph_degree = {2, {0x3, 0x3, 0x0, 0x0, 0x0, 0x0, 0x0}};

#define GLYPH_SPACING 1
#define MAX_GLYPHS    8

typedef struct {
    const glyph_t *g[MAX_GLYPHS];
    int count;
} text_t;

static void text_add(text_t *t, const glyph_t *g)
{
    if (t->count < MAX_GLYPHS)
        t->g[t->count++] = g;
}

static int text_width(const text_t *t)
{
    int w = 0;
    for (int i = 0; i < t->count; i++)
        w += t->g[i]->width + (i ? GLYPH_SPACING : 0);
    return w;
}

static void text_build(text_t *t, const char *str, const glyph_t *font)
{
    t->count = 0;
    for (const char *p = str; *p; p++) {
        if (*p == '-')
            text_add(t, &glyph_minus);
        else if (*p == '.')
            text_add(t, &glyph_dot);
        else
            text_add(t, &font[*p - '0']);
    }
}

static void glyph_draw(const glyph_t *g, int x, uint8_t brightness)
{
    for (int y = 0; y < SCROLL_HEIGHT; y++)
        for (int c = 0; c < g->width; c++)
            if (g->rows[y] & (1u << (g->width - 1 - c)))
                scroll_set_pixel(x + c, y, brightness);
}

static void text_draw(const text_t *t, uint8_t brightness)
{
    int x = (SCROLL_WIDTH - text_width(t)) / 2;

    scroll_clear();
    for (int i = 0; i < t->count; i++) {
        glyph_draw(t->g[i], x, brightness);
        x += t->g[i]->width + GLYPH_SPACING;
    }
    scroll_show();
}

void temp_display_show(float temperature, uint8_t brightness)
{
    char buf[24];
    text_t t;
    long rounded = lroundf(temperature);

    /*
     * Below zero but rounding to 0 (-0.49..-0.05): show one decimal so it is
     * still visible that it's freezing. "-0.3" fills all 17 columns with the
     * 5x7 font, so there is no room for a degree sign.
     */
    long tenths = lroundf(temperature * 10.0f);
    if (rounded == 0 && tenths < 0) {
        snprintf(buf, sizeof(buf), "-0.%ld", -tenths);
        text_build(&t, buf, small_digits);
        text_draw(&t, brightness);
        return;
    }

    if (rounded > 99)
        rounded = 99;
    if (rounded < -99)
        rounded = -99;

    /* Same layout as hass-thermometer's blit_int() */
    long n = labs(rounded);
    scroll_clear();
    if (rounded <= -10) {               /* No room for a degree sign */
        glyph_draw(&glyph_minus, 0, brightness);
        glyph_draw(&digits[n / 10], 3, brightness);
        glyph_draw(&digits[n % 10], 10, brightness);
    } else if (rounded < 0) {
        glyph_draw(&glyph_minus, 2, brightness);
        glyph_draw(&digits[n], 6, brightness);
        glyph_draw(&glyph_degree, 14, brightness);
    } else if (rounded >= 10) {
        glyph_draw(&digits[n / 10], 0, brightness);
        glyph_draw(&digits[n % 10], 8, brightness);
        glyph_draw(&glyph_degree, 15, brightness);
    } else {
        glyph_draw(&digits[n], 4, brightness);
        glyph_draw(&glyph_degree, 12, brightness);
    }
    scroll_show();
}

void temp_display_show_none(uint8_t brightness)
{
    text_t t = {0};
    text_add(&t, &glyph_minus);
    text_add(&t, &glyph_minus);
    text_draw(&t, brightness);
}
