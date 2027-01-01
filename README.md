# fhem-walldisplay

[Deutsch](README.de.md)

[![Latest firmware](https://img.shields.io/github/v/release/RaspiLED/fhem-walldisplay?label=firmware)](https://github.com/RaspiLED/fhem-walldisplay/releases/latest)

A small touch display for the wall that shows and controls the rooms of a [FHEM](https://fhem.de/) home. It has two parts:

- **`98_WallDisplay.pm`**, a FHEM module. Rooms and devices are chosen with attributes, nothing has to be programmed. `98_LampRoutine.pm` adds a sleep light and a wake-up light.
- **Firmware** for the display, for the ESP32 and ESP8266, based on [ESPHome](https://esphome.io/). It knows nothing about the house. Rooms, names and states arrive over MQTT, so a new lamp never needs a new firmware.

![Pages of the display with the example house](docs/images/pages-en.png)

*An invented house on the smallest display, 172 x 320, from the emulator. At the bottom right the list of rooms without floors. This is how it looks on larger ones: [240 x 320](docs/images/size-240x320-en.png), [320 x 480](docs/images/size-320x480-en.png).*

## Download

**[Download the ready-made firmware](https://github.com/RaspiLED/fhem-walldisplay/releases/latest)**, at the bottom under "Assets". The link always leads to the latest version. Every board in the [list](#supported-hardware) except the Pico has a file of its own:

| File | What for |
|---|---|
| `walldisplay-<version>-<board>-factory.bin` | **the right file to install over USB**, with the name of your board, the first time and for new versions |
| `walldisplay-usb-setup.html` | page for Chrome or Edge to enter Wi-Fi and FHEM over USB (not needed for setup with a phone) |
| `walldisplay-<version>-<board>-ota.bin` | only for updates over Wi-Fi, FHEM fetches it by itself |
| `SHA256SUMS`, `licenses.zip` | checksums and licenses |

Next step: [install the firmware](docs/en/guide.md#3-install-the-firmware). The source code of the firmware is in the folder [`firmware`](firmware), the module for FHEM in the folder [`FHEM`](FHEM).

## What it can do

- Home page with clock, date, weather, outdoor temperature and a QR code for the guest Wi-Fi
- The house at a glance: lights on, shutters open, garage door closed. On the home page without guest Wi-Fi, otherwise on its own page next to it
- Supported boards from 1.47 to 3.5 inch, the pages adapt to the size of the display
- Also for the ESP8266, in a [slim version](#esp8266) with pages of its own
- Rooms, with or without floors, with lights (on/off, dimmable, white tone, colors), switches, shutters and air conditioners
- Lamps with white tone or colors have a page with keys for fixed colors and sliders for every color. The colors come from FHEM, a long press saves a new one, see the [guide](docs/en/guide.md#colored-lamps)
- Switches that must not go off by accident, for example a 3D printer: off only with a long press
- A read-only page for doors, gates, motion and power
- Darkens or switches its light off after a while if you like, the first touch only wakes it
- Four themes to choose from, light or dark, and every colour can be changed from FHEM
- New firmware with one command from FHEM: `set Panel ota` fetches it from GitHub and sends it to the display over Wi-Fi, see the [guide](docs/en/guide.md#good-to-know)
- Setup with a phone or over USB, without building the firmware
- FHEM alone decides what is switched. Only devices with `displayRoom` are allowed, and `neverControl` also blocks gates for good
- A self test: the display presses all its keys itself and FHEM checks every command, without switching anything

## Supported hardware

| Board | Display | State |
|---|---|---|
| [Waveshare ESP32-C6-Touch-LCD-1.47](hardware/waveshare-esp32-c6-touch-lcd-1.47.md) | 172 x 320, touch | in daily use |
| [AZ-Touch with ESP32](hardware/az-touch-esp32.md) | 240 x 320, touch | runs for one tester, reports welcome |
| [ESP32 TFT Combiner](hardware/esp32-tft-combiner.md) | 320 x 480, touch | not tested on a real board yet, testers welcome |
| [WT32-SC01 Plus](hardware/wt32-sc01-plus.md) | 320 x 480, touch | runs for one tester, reports are welcome |
| [LOLIN TFT-2.4 with an ESP32-S3](hardware/lolin-tft-2.4-esp32-s3.md) | 240 x 320, touch | not tested on a real board yet. Plug in a LOLIN S3 mini or wire up another ESP32-S3 board |
| [LOLIN TFT-2.4 with a D1 mini (ESP8266)](hardware/lolin-tft-2.4-d1-mini.md) | 240 x 320, touch | slim version, setup only over USB, tested on a real board |
| [AZ-Touch with a D1 mini (ESP8266)](hardware/az-touch-d1-mini.md) | 240 x 320, touch | slim version, not tested on a real board yet, testers welcome |
| [ESP32-S3 without display](firmware/boards/esp32-s3-no-display.yaml) | none, no touch | only for testing Wi-Fi, MQTT and updates. Any ESP32-S3 with at least 4 MB flash |
| [Pico-ResTouch-LCD-3.5 with a Raspberry Pi Pico W](hardware/pico-restouch-lcd-3.5.md) | 320 x 480, touch | not tested on a real board yet, build it yourself, no setup page |

Another board needs one more file in [`firmware/boards`](firmware/boards), see the [guide](docs/en/guide.md#another-board).

## ESP8266

![Pages of the slim version](docs/images/esp8266-240x320-de.png)

*All pages with an invented house, drawn on a computer (German texts).*

![List of rooms](docs/images/esp8266-rooms.png) ![Lamp off](docs/images/esp8266-lamp-off.png) ![Lamp on](docs/images/esp8266-lamp-on.png)

*A test room, captured on a real D1 mini (German texts): list of rooms, lamp off and on.*

The ESP8266 has too little memory for the normal interface. So the slim version draws simpler pages of its own, but speaks to the same FHEM module: attributes, rooms and `set Panel ota` are the same.

- **Included:** the house at a glance with clock and weather, rooms and floors, lights with white tone and colors, switches, shutters, climate, read-only page, status, updates over Wi-Fi
- **Not included:** guest Wi-Fi with QR code, setup with a phone (only over USB), swiping, self test

Files and wiring are on the pages of the boards: [D1 mini with LOLIN TFT-2.4](hardware/lolin-tft-2.4-d1-mini.md) and [AZ-Touch with a D1 mini](hardware/az-touch-d1-mini.md).

## Getting started

1. Install the module in FHEM:
   ```
   update all https://raw.githubusercontent.com/RaspiLED/fhem-walldisplay/main/controls_fhem-walldisplay.txt
   ```
2. Install the [ready-made firmware](https://github.com/RaspiLED/fhem-walldisplay/releases/latest) over USB and enter Wi-Fi and FHEM: [with a phone](docs/en/guide.md#way-a-with-a-phone) (scan the QR code on the display) or [over USB](docs/en/guide.md#way-b-over-usb) (in the browser or a terminal).
3. Create the rooms with `rooms` on the panel and give your devices the attribute `displayRoom`, see [the shortest configuration](docs/en/guide.md#the-shortest-configuration).

Every step is explained in the [guide](docs/en/guide.md). To try it without real devices, use the [example house](examples/fhem-example.cfg).

## Folders

| Folder | Content |
|---|---|
| `FHEM/` | the module, documented in English and German (`help WallDisplay`) |
| `firmware/` | ESPHome configuration: shared part, one file per board, example files for your own data |
| `hardware/` | boards, pins, notes |
| `examples/` | invented house for FHEM |
| `docs/` | guide in English and German, [MQTT protocol](docs/en/protocol.md) |
| `tools/` | setup over USB in a terminal (`usb_setup.py`), screenshots and build helpers |

## Privacy

Your own data belongs in `firmware/secrets.yaml` and `firmware/<name>-house.yaml`. Git ignores both. A firmware file you built yourself contains your passwords, so please never share it. The ready-made files in the releases are built by GitHub directly from this source and contain no credentials.

## License

- FHEM module: GNU GPL version 2 or later ([text](LICENSES/GPL-2.0.txt))
- Firmware: GNU GPL version 3 or later ([text](LICENSES/GPL-3.0.txt)), because the C++ part of ESPHome uses this license
- FHEM logo (`firmware/images/fhem-logo.svg`): GNU GPL version 2 ([text](LICENSES/GPL-2.0.txt)), Copyright Rudolf Koenig and the FHEM project, slightly adapted from the [FHEM source](https://svn.fhem.de/)
- Touch driver `axs5106l` and the start sequence of the display: MIT, from [Jogyjo](https://github.com/Jogyjo/esphome-waveshare-esp32-c6-touch-lcd-1.47) ([text](LICENSES/MIT-Jogyjo.txt)), based on [Monitor-Buddy](https://github.com/IdefixRC/Monitor-Buddy) by IdefixRC ([text](LICENSES/MIT-Monitor-Buddy.txt))
- The ready-made firmware contains more free software and fonts, their licenses are in `licenses.zip` of every release
- Everything else: GNU GPL version 2 or later
- Port to the WT32-SC01 Plus and the Pico-ResTouch: JoWiemann from the FHEM forum. For the Pico and the ESP8266 ESPHome also loads the library [PubSubClient](https://github.com/knolleary/pubsubclient) (MIT, Nick O'Leary)

Without any warranty. Not an official part of FHEM, ESPHome or Waveshare. Idea, test and operation: RaspiLED, written with the help of Claude (AI).
