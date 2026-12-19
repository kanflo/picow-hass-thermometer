/*
 * temp_display.h - Temperature rendering for the Pico Scroll Pack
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

/*
 * Show a temperature rounded to an integer in the largest font that fits.
 * Values between -0.5 and 0 (exclusive) are shown with one decimal, e.g. -0.3.
 */
void temp_display_show(float temperature, uint8_t brightness);

/* Show "--" (no value received yet). */
void temp_display_show_none(uint8_t brightness);
