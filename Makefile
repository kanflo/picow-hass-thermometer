# Makefile - Shortcuts for building and flashing with CMake and Ninja
#
#   make              Configure (first time) and build build/pico_scroll_temp.uf2
#   make flash        Build, then load onto a connected Pico W with picotool
#   make monitor      Show the Pico's debug output (USB serial) with screen
#   make clean        Remove the build directory
#   make secrets.cmake  Create secrets.cmake from the example, to fill in
#
# Override the paths on the command line or in the environment, e.g.
#   make PICO_SDK_PATH=~/src/pico-sdk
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

BUILD ?= build
UF2   := $(BUILD)/pico_scroll_temp.uf2

PICO_SDK_PATH ?= $(HOME)/git/pico-sdk
export PICO_SDK_PATH

# Use arm-none-eabi-gcc from PATH, else the newest toolchain unpacked in ~/opt:
# an xPack one (https://xpack-dev-tools.github.io/arm-none-eabi-gcc-xpack/),
# else one from Arm
ifeq ($(PICO_TOOLCHAIN_PATH),)
ifeq ($(shell command -v arm-none-eabi-gcc),)
PICO_TOOLCHAIN_PATH := $(lastword $(sort $(wildcard $(HOME)/opt/xpack-arm-none-eabi-gcc-*)))
ifeq ($(PICO_TOOLCHAIN_PATH),)
PICO_TOOLCHAIN_PATH := $(lastword $(sort $(wildcard $(HOME)/opt/arm-gnu-toolchain-*-arm-none-eabi)))
endif
endif
endif
ifneq ($(PICO_TOOLCHAIN_PATH),)
export PICO_TOOLCHAIN_PATH
endif

# picotool from PATH, else the one the SDK builds in the build directory
PICOTOOL ?= $(or $(shell command -v picotool),$(BUILD)/_deps/picotool/picotool)

# Serial port for "make monitor": the first Pico-looking one, unless given
PORT ?=

.PHONY: all flash monitor clean

all: $(BUILD)/build.ninja
	ninja -C $(BUILD)

# Ninja re-runs CMake by itself when CMakeLists.txt or secrets.cmake change.
# This rule only covers the first configure, and secrets.cmake appearing later.
$(BUILD)/build.ninja: $(wildcard secrets.cmake)
	cmake -S . -B $(BUILD) -G Ninja

flash: all
	$(PICOTOOL) load -f -x $(UF2)

monitor:
	@port="$(PORT)"; \
	[ -n "$$port" ] || port=$$(ls /dev/cu.usbmodem* /dev/ttyACM* 2>/dev/null | head -n 1); \
	if [ -z "$$port" ]; then \
		echo "No Pico serial port found. Is it plugged in and running this firmware?"; \
		exit 1; \
	fi; \
	echo "Opening $$port. Quit with Ctrl-A K Y."; \
	sleep 1; \
	exec screen "$$port" 115200

clean:
	rm -rf $(BUILD)

secrets.cmake:
	cp secrets.cmake.example $@
	@echo "Now edit $@ and fill in your WiFi and Home Assistant settings"
