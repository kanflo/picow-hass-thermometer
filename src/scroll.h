/*
 * scroll.h - Driver for the Pimoroni Pico Scroll Pack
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

#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Pimoroni Pico Scroll Pack: 17x7 single colour LEDs on an IS31FL3731. */

#define SCROLL_WIDTH  17
#define SCROLL_HEIGHT 7

void scroll_init(void);
void scroll_clear(void);
/* x: 0 = left, y: 0 = top, as seen by the viewer. */
void scroll_set_pixel(int x, int y, uint8_t brightness);
void scroll_show(void);

/* Rotate the display 180 degrees (USB connector to the right). Pixels and
 * button positions both follow; redraw after changing it. */
void scroll_set_flipped(bool flipped);
bool scroll_flipped(void);

/* The four buttons, by where they are as seen by the viewer. Without a flip,
 * top left is A, bottom left B, top right X and bottom right Y. */
typedef enum {
    SCROLL_BUTTON_TOP_LEFT,
    SCROLL_BUTTON_BOTTOM_LEFT,
    SCROLL_BUTTON_TOP_RIGHT,
    SCROLL_BUTTON_BOTTOM_RIGHT,
} scroll_button_t;

bool scroll_button_pressed(scroll_button_t button);
