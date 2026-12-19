/*
 * settings.h - Settings kept in flash across power cycles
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

typedef struct {
    uint8_t brightness;
    bool flipped;
} settings_t;

/* Read the saved settings. Returns false if none have been saved yet. */
bool settings_load(settings_t *s);

/* Save settings to flash. Takes a few milliseconds up to about 50 ms (when the
 * sector has to be erased), with interrupts disabled. */
bool settings_save(const settings_t *s);
