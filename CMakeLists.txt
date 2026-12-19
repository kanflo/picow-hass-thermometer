# CMakeLists.txt - Build for the Pico Scroll Home Assistant thermometer
#
# Written in 2026 by Johan Kanflo
#
# To the extent possible under law, the author(s) have dedicated all copyright
# and related and neighboring rights to this software to the public domain
# worldwide. This software is distributed without any warranty.
#
# You should have received a copy of the CC0 Public Domain Dedication along
# with this software. If not, see
# <http://creativecommons.org/publicdomain/zero/1.0/>.
#
# SPDX-License-Identifier: CC0-1.0

cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico_w CACHE STRING "Board type")

include(pico_sdk_import.cmake)

project(pico_scroll_temp C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

# ---- Configuration ----
# Set these in secrets.cmake (copy secrets.cmake.example; it is git-ignored)
# or with -D on the cmake command line. Values in secrets.cmake win.
set(WIFI_SSID          ""                      CACHE STRING "WiFi SSID")
set(WIFI_PASSWORD      ""                      CACHE STRING "WiFi password")
set(HASS_HOST          "homeassistant.local"   CACHE STRING "Home Assistant host name or IP address")
set(HASS_PORT          8123                    CACHE STRING "Home Assistant port")
set(HASS_TOKEN         ""                      CACHE STRING "Home Assistant long-lived access token")
set(HASS_ENTITY        ""                      CACHE STRING "Entity ID of the temperature sensor")
set(HASS_ENTITY2       ""                      CACHE STRING "Optional second sensor, toggled with the top left button")
set(HASS_POLL_INTERVAL 60                      CACHE STRING "Seconds between fetches")
set(SCROLL_BRIGHTNESS  64                      CACHE STRING "LED brightness at power-up, 4..255")

include(${CMAKE_CURRENT_LIST_DIR}/secrets.cmake OPTIONAL)

if(WIFI_SSID STREQUAL "" OR HASS_TOKEN STREQUAL "" OR HASS_ENTITY STREQUAL "")
    message(FATAL_ERROR "Set WIFI_SSID, HASS_TOKEN and HASS_ENTITY in secrets.cmake (see secrets.cmake.example)")
endif()
if(NOT HASS_ENTITY MATCHES "^[a-z0-9_]+\\.[a-z0-9_]+$")
    message(FATAL_ERROR "HASS_ENTITY must be just the entity ID, e.g. sensor.outdoor_temperature, not a URL (it is \"${HASS_ENTITY}\")")
endif()
if(NOT HASS_ENTITY2 STREQUAL "" AND NOT HASS_ENTITY2 MATCHES "^[a-z0-9_]+\\.[a-z0-9_]+$")
    message(FATAL_ERROR "HASS_ENTITY2 must be just the entity ID, e.g. sensor.indoor_temperature, not a URL (it is \"${HASS_ENTITY2}\")")
endif()
if(NOT SCROLL_BRIGHTNESS MATCHES "^[0-9]+$" OR SCROLL_BRIGHTNESS LESS 4 OR SCROLL_BRIGHTNESS GREATER 255)
    message(FATAL_ERROR "SCROLL_BRIGHTNESS must be 4..255 (it is \"${SCROLL_BRIGHTNESS}\")")
endif()
if(HASS_HOST MATCHES "[/: ]")
    message(FATAL_ERROR "HASS_HOST must be just a host name or IP address, without http:// or :port (it is \"${HASS_HOST}\")")
endif()

configure_file(src/config.h.in ${CMAKE_CURRENT_BINARY_DIR}/config.h @ONLY)

add_executable(pico_scroll_temp
    src/main.c
    src/scroll.c
    src/temp_display.c
    src/hass.c
    src/settings.c
)

target_include_directories(pico_scroll_temp PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src      # lwipopts.h
    ${CMAKE_CURRENT_BINARY_DIR}        # config.h
)

target_link_libraries(pico_scroll_temp
    pico_stdlib
    hardware_i2c
    hardware_flash
    pico_flash
    pico_cyw43_arch_lwip_poll
)

pico_enable_stdio_usb(pico_scroll_temp 1)
pico_enable_stdio_uart(pico_scroll_temp 0)

pico_add_extra_outputs(pico_scroll_temp)

set_source_files_properties(src/main.c src/scroll.c src/temp_display.c src/hass.c src/settings.c
    PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
