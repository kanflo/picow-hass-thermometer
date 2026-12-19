# Pico Scroll Home Assistant thermometer

Raspberry Pi Pico W +
[Pimoroni Pico Scroll Pack](https://shop.pimoroni.com/products/pico-scroll-pack)
(no affiliation), a 17x7 white LED matrix. Every 60 seconds
it reads the state of one or two sensors from the Home Assistant REST API
(`GET /api/states/<entity_id>` with a long-lived access token) and shows a
temperature rounded to a whole number.

- Uses the 7x7 digits from the MicroPython hass-thermometer project, laid
  out the same way: a minus sign plus two digits fill all 17 columns. A `°`
  sign is added when it fits (`21°`, `-5°`, `-27`).
- Values are rounded to whole degrees and clamped to -99..99.
- Below-zero values that would round to 0 (-0.05 to -0.49) are shown with
  one decimal, e.g. `-0.3`, in a regular 5x7 font so that it fits. There's
  no room for the `°` sign then. Values above -0.05 show as `0°`.
- Shows `--` until the first value arrives.
- Dims the display while the last fetch of the sensor shown failed (WiFi
  down, Home Assistant unreachable, or the sensor is `unavailable` or
  `unknown`), so you can tell the value is stale. It then retries every 10
  seconds until a fetch succeeds.

## Buttons

As seen from the front, whichever way up the display is:

| Button       | Action                                                     |
|--------------|------------------------------------------------------------|
| Top right    | Brighter. Hold to keep stepping.                           |
| Bottom right | Dimmer. Hold to keep stepping.                             |
| Top left     | Switch between `HASS_ENTITY` and `HASS_ENTITY2`            |
| Bottom left  | Rotate the display 180 degrees                             |

With the USB connector to the left, these are X, Y, A and B. Rotating the
display moves the functions with it, so the right-hand buttons still set the
brightness.

Brightness goes in steps of 10 between 4 and 255 (below 4 only some LEDs
light up). The buttons don't respond while the Pico is connecting to WiFi.

The brightness and whether the display is rotated are saved in the last 4 KB
of flash 5 seconds after the last change, so they survive power cycles and
reflashing. Until something has been saved, the display starts at
`SCROLL_BRIGHTNESS` (default 64) the right way up for a USB connector on the
left. It always starts on `HASS_ENTITY`.

## Build

Needs the Pico SDK (2.x), `arm-none-eabi-gcc`, CMake (3.13 or later) and Ninja.

The SDK doesn't name a minimum compiler version; the distro package is fine
(on Ubuntu: `sudo apt install gcc-arm-none-eabi libnewlib-arm-none-eabi
libstdc++-arm-none-eabi-newlib`). This project has been built with GNU Arm
Embedded Toolchain 10.3-2021.07 (GCC 10.3.1) and Arm GNU Toolchain 14.2.Rel1
(GCC 14.2.1).

If the compiler isn't on your `PATH`, point the SDK at it with
`export PICO_TOOLCHAIN_PATH=/path/to/arm-gnu-toolchain-...`. On Intel Macs,
Arm's prebuilt 13.x and 14.x toolchains expect Homebrew's `libzstd`
(`/usr/local/opt/zstd`): install it (`brew install zstd`) or the compiler
aborts with `Library not loaded: ... libzstd.1.dylib`.

Get the SDK and its submodules (the submodules include the CYW43 WiFi driver and lwIP):

```bash
git clone -b 2.1.1 https://github.com/raspberrypi/pico-sdk.git ~/git/pico-sdk
git -C ~/git/pico-sdk submodule update --init
```

Then put your settings in `secrets.cmake`:

```bash
make secrets.cmake
```

Edit `secrets.cmake` and set your WiFi SSID and password, the Home Assistant
host and port, a long-lived access token (in Home Assistant: your profile,
Security tab, Long-lived access tokens), and the entity ID of the sensor to
show, e.g. `sensor.outdoor_temperature`. Optionally set `HASS_ENTITY2` to a
second sensor to switch to with the top left button, and
`HASS_POLL_INTERVAL` (seconds, default 60) and `SCROLL_BRIGHTNESS` (4–255,
default 64).

`HASS_HOST` takes a hostname, an IP address or an mDNS name such as
`homeassistant.local`. The connection is plain HTTP; HTTPS isn't supported.

Then build:

```bash
make
```

The Makefile runs CMake (the first time) and Ninja. It uses the SDK in
`~/git/pico-sdk` and `arm-none-eabi-gcc` from your `PATH`, or else the newest
toolchain unpacked in `~/opt/arm-gnu-toolchain-*`. Override either with
`make PICO_SDK_PATH=... PICO_TOOLCHAIN_PATH=...`. `make clean` removes `build/`.

Without the Makefile:

```bash
export PICO_SDK_PATH=~/git/pico-sdk
cmake -S . -B build -G Ninja
ninja -C build
```

You can also pass any setting with `-D` on the cmake command line instead
(`-DHASS_ENTITY=sensor.outdoor_temperature`), but values in `secrets.cmake`
win.

### Keeping secrets out of git

`secrets.cmake` and `build/` are git-ignored. The settings end up in
`build/config.h` and are compiled into the firmware, so don't share
`build/pico_scroll_temp.uf2` (or `.elf`/`.bin`) either: anyone with it can
read your token and WiFi password. Only `secrets.cmake.example`, with
placeholder values, is committed.

## Flash

With the Pico W connected over USB:

```bash
make flash
```

This builds, then loads the firmware with `picotool` (from your `PATH`, or the
copy the SDK builds in `build/_deps`). It reboots a running Pico W into
BOOTSEL mode by itself; the first time, before this firmware is on the board,
hold BOOTSEL while you plug it in.

Or hold BOOTSEL while you plug in the Pico W, then copy
`build/pico_scroll_temp.uf2` to the drive.

## Logs

Debug output goes to USB serial. To see it:

```bash
make monitor
```

This opens the first `/dev/cu.usbmodem*` (macOS) or `/dev/ttyACM*` (Linux)
port with `screen`; pick another with `make monitor PORT=/dev/...`. Quit with
Ctrl-A K Y. On Linux your user needs to be in the `dialout` group. Output from
the first second or two after power-up is lost, before the port is opened.

## Test

Check the token and entity ID from your computer first:

```bash
curl -H "Authorization: Bearer $HASS_TOKEN" \
    http://homeassistant.local:8123/api/states/sensor.outdoor_temperature
```

The `"state"` in the reply is what the display shows. Debug output, including
HTTP errors such as 401 (wrong token) or 404 (no such entity), goes to USB serial.

## Case

The [STL](STL) folder has a 3D-printable case. Its front is closed: the LEDs
shine through the printed wall, which acts as a diffuser. It prints well in
white PLA.

| File | Size (mm) |
|------|-----------|
| [Pico Scroll Case.stl](STL/Pico%20Scroll%20Case.stl) | 70 × 34 × 18.4 |
| [Pico Scroll Case Backplate.stl](STL/Pico%20Scroll%20Case%20Backplate.stl) | 70 × 29 × 6.9 |

[Pico Scroll Case.3mf](STL/Pico%20Scroll%20Case.3mf) is a Bambu Studio
project with both parts on one plate, set up for a Bambu Lab P1S with a
0.4 mm nozzle: 0.16 mm layers, 15% infill and generic PLA.

The Pico W is powered by a stripped USB cable soldered directly to its pins
instead of plugged into its micro-USB socket. The back plate is designed for
this cable:

| Wire | Pico W pin |
|------|------------|
| +5V (usually red) | 40 (VBUS) |
| GND (usually black) | 38 (GND) |

Seen from the back of the Pico W with the USB connector at the top, pin 40
is the one directly to the left of the connector, and pin 38 is two pins
below it.

The cable's data wires aren't connected, so with the back plate on, the Pico
can't be flashed or show its log over that cable. VBUS is wired straight to
the micro-USB socket's 5V, so don't plug in a micro-USB cable while the
soldered cable is powered: the two supplies would be connected together.

## License

Written in 2026 by Johan Kanflo and released into the public domain under
[CC0 1.0 Universal](https://creativecommons.org/publicdomain/zero/1.0/).
See [LICENSE](LICENSE).

`pico_sdk_import.cmake` is copied from the Raspberry Pi Pico SDK and keeps
its BSD-3-Clause license.
