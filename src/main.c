/*
 * main.c - Pico W + Pimoroni Pico Scroll Pack Home Assistant thermometer
 *
 * Connects to WiFi, reads the state of HASS_ENTITY (and HASS_ENTITY2, if
 * set) from the Home Assistant REST API every HASS_POLL_INTERVAL seconds and
 * shows one of the temperatures,
 * rounded to an integer, in the largest font that fits the 17x7 display
 * (sub-zero values that round to 0 are shown with one decimal, e.g. -0.3).
 * The display is dimmed while Home Assistant can't be reached so a stale
 * value is visible as such.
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

#include <stdio.h>

#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "lwip/dns.h"
#include "lwip/ip_addr.h"

#include "config.h"
#include "hass.h"
#include "scroll.h"
#include "settings.h"
#include "temp_display.h"

#define WIFI_CONNECT_TIMEOUT_MS  30000
#define HTTP_TIMEOUT_MS          10000
#define DNS_TIMEOUT_MS           10000
#define RETRY_DELAY_MS           10000
#define POLL_INTERVAL_MS         ((HASS_POLL_INTERVAL) * 1000u)

/* Brightness buttons: step per press, and auto-repeat while held */
#define BRIGHTNESS_STEP          10
/* Below 4 only some of the LEDs light up */
#define BRIGHTNESS_MIN           4
#define BRIGHTNESS_MAX           255
#define BUTTON_REPEAT_DELAY_MS   400
#define BUTTON_REPEAT_MS         150

/* Save brightness and flip this long after the last change */
#define SETTINGS_SAVE_DELAY_MS   5000

/* ---- Sensors and display ---- */

typedef struct {
    const char *entity;
    bool have_temp;     /* A value has been received */
    float temp;
    bool ok;            /* The last fetch succeeded */
} sensor_t;

static sensor_t sensors[] = { { .entity = HASS_ENTITY }, { .entity = HASS_ENTITY2 } };
static const int sensor_count = sizeof(HASS_ENTITY2) > 1 ? 2 : 1;
static int shown;       /* Index of the sensor on the display */

static bool display_dirty = true;
static uint8_t brightness = SCROLL_BRIGHTNESS;

static bool settings_dirty;
static absolute_time_t settings_save_at;

static void settings_changed(void)
{
    settings_dirty = true;
    settings_save_at = make_timeout_time_ms(SETTINGS_SAVE_DELAY_MS);
}

static void settings_poll(void)
{
    if (!settings_dirty || !time_reached(settings_save_at))
        return;
    settings_t st = { .brightness = brightness, .flipped = scroll_flipped() };
    settings_save(&st);
    settings_dirty = false;
}

static void display_update(void)
{
    const sensor_t *s = &sensors[shown];

    /* Dimmed while offline, so a stale value is visible as such */
    uint8_t b = s->ok ? brightness : brightness / 6;
    if (b < BRIGHTNESS_MIN)
        b = BRIGHTNESS_MIN;
    if (s->have_temp)
        temp_display_show(s->temp, b);
    else
        temp_display_show_none(b);
    display_dirty = false;
}

static void sensor_set_ok(sensor_t *s, bool ok)
{
    if (ok != s->ok) {
        s->ok = ok;
        display_dirty = true;
    }
}

/* ---- Buttons ---- */

/*
 * As seen by the viewer, whichever way up the display is:
 *   top right      brighter (hold to repeat)
 *   bottom right   dimmer (hold to repeat)
 *   top left       switch between HASS_ENTITY and HASS_ENTITY2
 *   bottom left    rotate the display 180 degrees
 * Called every 10 ms or so from the wait loops, which also redraw the display.
 */
static void buttons_poll(void)
{
    static int held;                    /* Brightness: +1, -1, or 0 for none */
    static absolute_time_t next_repeat;
    static bool wait_release;

    bool tl = scroll_button_pressed(SCROLL_BUTTON_TOP_LEFT);
    bool bl = scroll_button_pressed(SCROLL_BUTTON_BOTTOM_LEFT);
    bool tr = scroll_button_pressed(SCROLL_BUTTON_TOP_RIGHT);
    bool br = scroll_button_pressed(SCROLL_BUTTON_BOTTOM_RIGHT);

    /*
     * After a toggle, ignore everything until all buttons are released. A
     * flip moves the held button to the other corner, where it would
     * otherwise count as a new press.
     */
    if (wait_release) {
        if (!tl && !bl && !tr && !br)
            wait_release = false;
        return;
    }

    if (tl) {
        if (sensor_count > 1) {
            shown = (shown + 1) % sensor_count;
            printf("Showing %s\n", sensors[shown].entity);
            display_dirty = true;
        }
        wait_release = true;
        held = 0;
        return;
    }
    if (bl) {
        scroll_set_flipped(!scroll_flipped());
        printf("Display %s\n", scroll_flipped() ? "flipped" : "normal");
        display_dirty = true;
        settings_changed();
        wait_release = true;
        held = 0;
        return;
    }

    int dir = tr ? 1 : br ? -1 : 0;
    if (dir != held) {
        held = dir;
        if (!dir)
            return;
        next_repeat = make_timeout_time_ms(BUTTON_REPEAT_DELAY_MS);
    } else if (!dir || !time_reached(next_repeat)) {
        return;
    } else {
        next_repeat = make_timeout_time_ms(BUTTON_REPEAT_MS);
    }

    int b = brightness + dir * BRIGHTNESS_STEP;
    if (b < BRIGHTNESS_MIN)
        b = BRIGHTNESS_MIN;
    if (b > BRIGHTNESS_MAX)
        b = BRIGHTNESS_MAX;
    if (b != brightness) {
        brightness = (uint8_t)b;
        printf("Brightness %d\n", brightness);
        display_dirty = true;
        settings_changed();
    }
}

/* Keep the buttons and display responsive while waiting for the network */
static void ui_poll(void)
{
    buttons_poll();
    if (display_dirty)
        display_update();
    settings_poll();
}

/* ---- DNS ---- */

static volatile int dns_state; /* 0 = pending, 1 = ok, -1 = failed */
static ip_addr_t hass_ip;
static bool hass_ip_valid;

static void dns_found_cb(const char *name, const ip_addr_t *ipaddr, void *arg)
{
    (void)name; (void)arg;
    if (ipaddr) {
        hass_ip = *ipaddr;
        dns_state = 1;
    } else {
        dns_state = -1;
    }
}

/* HASS_HOST may be an IP address, a DNS name or an mDNS .local name. */
static bool resolve_hass(void)
{
    if (ipaddr_aton(HASS_HOST, &hass_ip))
        return true;

    dns_state = 0;
    cyw43_arch_lwip_begin();
    err_t err = dns_gethostbyname(HASS_HOST, &hass_ip, dns_found_cb, NULL);
    cyw43_arch_lwip_end();
    if (err == ERR_OK)
        return true;
    if (err != ERR_INPROGRESS)
        return false;

    absolute_time_t deadline = make_timeout_time_ms(DNS_TIMEOUT_MS);
    while (dns_state == 0 && !time_reached(deadline)) {
        cyw43_arch_poll();
        ui_poll();
        cyw43_arch_wait_for_work_until(make_timeout_time_ms(10));
    }
    return dns_state == 1;
}

/* ---- WiFi ---- */

static bool wifi_up(void)
{
    return cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
}

static bool wifi_connect(void)
{
    printf("Connecting to WiFi \"%s\"\n", WIFI_SSID);
    int err = cyw43_arch_wifi_connect_timeout_ms(WIFI_SSID, WIFI_PASSWORD,
                                                 CYW43_AUTH_WPA2_AES_PSK,
                                                 WIFI_CONNECT_TIMEOUT_MS);
    if (err) {
        printf("WiFi connect failed: %d\n", err);
        return false;
    }
    printf("WiFi connected, IP %s\n", ip4addr_ntoa(netif_ip4_addr(netif_default)));
    return true;
}

/* Wait while polling the network and keeping the display current. */
static void idle_ms(uint32_t ms)
{
    absolute_time_t deadline = make_timeout_time_ms(ms);
    while (!time_reached(deadline)) {
        cyw43_arch_poll();
        ui_poll();
        cyw43_arch_wait_for_work_until(make_timeout_time_ms(10));
    }
}

/* ---- Home Assistant ---- */

static bool fetch_sensor(sensor_t *s)
{
    float t;
    if (!hass_get_state(&hass_ip, HASS_HOST, HASS_PORT, HASS_TOKEN, s->entity,
                        &t, HTTP_TIMEOUT_MS, ui_poll))
        return false;

    printf("%s: %.1f\n", s->entity, (double)t);
    if (!s->have_temp || t != s->temp) {
        s->have_temp = true;
        s->temp = t;
        if (s == &sensors[shown])
            display_dirty = true;
    }
    return true;
}

/*
 * Fetch all sensors. Returns whether the one on the display was fetched, so
 * that a second sensor that's "unavailable" doesn't cause early retries.
 */
static bool fetch_temperatures(void)
{
    bool all_ok = true;

    if (!wifi_up() && !wifi_connect()) {
        all_ok = false;
    } else if (!hass_ip_valid && !resolve_hass()) {
        printf("Could not resolve %s\n", HASS_HOST);
        all_ok = false;
    } else {
        hass_ip_valid = true;
    }

    for (int i = 0; i < sensor_count; i++) {
        bool ok = all_ok && fetch_sensor(&sensors[i]);
        sensor_set_ok(&sensors[i], ok);
        if (!ok) {
            all_ok = false;
            hass_ip_valid = false;  /* Look the host up again next time */
        }
    }
    return sensors[shown].ok;
}

int main(void)
{
    stdio_init_all();

    scroll_init();

    settings_t st;
    if (settings_load(&st)) {
        if (st.brightness >= BRIGHTNESS_MIN)
            brightness = st.brightness;
        scroll_set_flipped(st.flipped);
    }
    display_update();
    printf("Brightness %d, display %s\n", brightness,
           scroll_flipped() ? "flipped" : "normal");

    if (cyw43_arch_init()) {
        printf("cyw43 init failed\n");
        for (;;)
            tight_loop_contents();
    }
    cyw43_arch_enable_sta_mode();

    /* Fetch on a fixed timer, retrying sooner while it fails. */
    absolute_time_t next_fetch = get_absolute_time();
    for (;;) {
        int64_t wait_us = absolute_time_diff_us(get_absolute_time(), next_fetch);
        if (wait_us > 0)
            idle_ms((uint32_t)(wait_us / 1000));

        if (fetch_temperatures()) {
            next_fetch = delayed_by_ms(next_fetch, POLL_INTERVAL_MS);
            if (time_reached(next_fetch))
                next_fetch = make_timeout_time_ms(POLL_INTERVAL_MS);
        } else {
            next_fetch = make_timeout_time_ms(RETRY_DELAY_MS);
        }
        if (display_dirty)
            display_update();
    }
}
