/*
 * scroll.c - Driver for the Pimoroni Pico Scroll Pack
 *
 * Drives the 17x7 LED matrix through the IS31FL3731 LED controller on I2C0
 * (SDA GP4, SCL GP5). Keeps a frame buffer that is sent with scroll_show().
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

#include <string.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "scroll.h"

#define SCROLL_I2C      i2c0
#define SCROLL_SDA_PIN  4
#define SCROLL_SCL_PIN  5
#define IS31_ADDR       0x74

/* IS31FL3731 registers */
#define REG_BANK        0xFD
#define BANK_FUNCTION   0x0B
#define REG_MODE        0x00
#define REG_FRAME       0x01
#define REG_AUDIOSYNC   0x06
#define REG_SHUTDOWN    0x0A
#define OFFSET_ENABLE   0x00
#define OFFSET_PWM      0x24

#define FB_SIZE         144

/* Button GPIOs */
#define BUTTON_A        12
#define BUTTON_B        13
#define BUTTON_X        14
#define BUTTON_Y        15

static bool flipped;

static uint8_t fb[FB_SIZE];

static void write_regs(uint8_t reg, const uint8_t *data, size_t len)
{
    uint8_t buf[1 + FB_SIZE];
    buf[0] = reg;
    memcpy(&buf[1], data, len);
    i2c_write_blocking(SCROLL_I2C, IS31_ADDR, buf, len + 1, false);
}

static void write_reg(uint8_t reg, uint8_t val)
{
    write_regs(reg, &val, 1);
}

void scroll_init(void)
{
    i2c_init(SCROLL_I2C, 400 * 1000);
    gpio_set_function(SCROLL_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(SCROLL_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(SCROLL_SDA_PIN);
    gpio_pull_up(SCROLL_SCL_PIN);

    /* Buttons connect to ground */
    for (int pin = BUTTON_A; pin <= BUTTON_Y; pin++) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_IN);
        gpio_pull_up(pin);
    }

    write_reg(REG_BANK, BANK_FUNCTION);
    write_reg(REG_MODE, 0x00);       /* picture mode */
    write_reg(REG_AUDIOSYNC, 0x00);
    write_reg(REG_SHUTDOWN, 0x01);   /* normal operation */
    write_reg(REG_FRAME, 0x00);      /* display frame 0 */

    write_reg(REG_BANK, 0x00);       /* frame 0 */
    static const uint8_t enable[18] = {
        0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f,
        0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x00,
    };
    write_regs(OFFSET_ENABLE, enable, sizeof(enable));

    scroll_clear();
    scroll_show();
}

void scroll_clear(void)
{
    memset(fb, 0, sizeof(fb));
}

/* Pixel mapping taken from Pimoroni's pico_scroll driver. */
void scroll_set_pixel(int x, int y, uint8_t brightness)
{
    if (x < 0 || x >= SCROLL_WIDTH || y < 0 || y >= SCROLL_HEIGHT)
        return;
    if (flipped) {
        x = SCROLL_WIDTH - 1 - x;
        y = SCROLL_HEIGHT - 1 - y;
    }

    int o;
    if (x > 8)
        o = (x - 9) * 16 + 8 + y;
    else
        o = (8 - x) * 16 + (SCROLL_HEIGHT - 1 - y);

    fb[o] = brightness;
}

void scroll_show(void)
{
    write_regs(OFFSET_PWM, fb, sizeof(fb));
}

void scroll_set_flipped(bool f)
{
    flipped = f;
}

bool scroll_flipped(void)
{
    return flipped;
}

bool scroll_button_pressed(scroll_button_t button)
{
    /* GPIO for each position: normal, then rotated 180 degrees */
    static const uint8_t pins[2][4] = {
        { BUTTON_A, BUTTON_B, BUTTON_X, BUTTON_Y },
        { BUTTON_Y, BUTTON_X, BUTTON_B, BUTTON_A },
    };
    return !gpio_get(pins[flipped][button]);   /* Buttons connect to ground */
}
