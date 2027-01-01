# LOLIN TFT-2.4 with a D1 mini (ESP8266)

![Pages with an example house (drawn on a computer)](../docs/images/esp8266-240x320-de.png)

[Deutsch](lolin-tft-2.4-d1-mini.de.md) · [Manufacturer's page](https://www.wemos.cc/en/latest/d1_mini_shield/tft_2_4.html)

**Tested on the real board:** picture, touch, switching, setup over USB and updates over Wi-Fi.

![List of rooms](../docs/images/esp8266-rooms.png) ![Lamp off](../docs/images/esp8266-lamp-off.png) ![Lamp on](../docs/images/esp8266-lamp-on.png)

*A test room, captured on a real D1 mini (German texts): list of rooms, lamp off and on.*

A house with 24 rooms and 128 devices worked in a test, with the plan sent over USB instead of MQTT. If a house is too large, the display rejects the plan.

The ESP8266 has too little memory for the normal firmware. So there is a slim version for it with pages of its own. In FHEM everything is the same: same module, same attributes, same plan.

| Part | Details |
|---|---|
| Chip | ESP8266 with 4 MB flash, Wi-Fi 2.4 GHz |
| Display | 2.4 inch, 240 x 320, ILI9341 over SPI. The shield plugs directly onto the D1 mini |
| Touch | XPT2046, resistive, on the same SPI |

| Function | D1 mini | GPIO |
|---|---|---|
| SPI clock / MOSI / MISO | D5 / D7 / D6 | 14 / 13 / 12 |
| Display CS / DC | D0 / D8 | 16 / 15 |
| Display reset | RST | |
| Touch CS | D3 | 0 |
| Backlight | not connected from the factory, D1 with a solder bridge | 5 |

**What it can do**

Home page with clock, weather and the house at a glance, floors and rooms, lights, switches, shutters, climate, the read-only overview and the status. The keys for the pages are at the bottom of every page, "…" at the top right shows more.

**What is missing compared to the ESP32**

- Guest Wi-Fi with QR code, swiping and the self test.
- Setup only over USB, not with a phone.
- Rooms and devices are not stored, after a restart they come from FHEM again.
- Dimming (attribute `dim`) only works if TFT_LED is connected to D1 on the back of the display. Otherwise the light stays on.

**Make dimming possible**

Connect the solder pad TFT_LED on the back of the display to D1, only to D1, and restart the display. The firmware checks at every start whether the bridge is there and tells FHEM. The reading `dimmable` of the panel then is `yes`, and `attr Panel dim 60` is accepted.

Without the bridge it is `no`: FHEM refuses `dim`, and the display ignores it. This needs firmware 0.14.2 and module 1.6.1. With older firmware do not set `dim` without the bridge: the light stays on, but the first touch after the pause does nothing, because it is only meant to wake the display.

**Install and set up**

1. Download `walldisplay-…-lolin-tft-2.4-d1-mini-factory.bin` from the [releases](https://github.com/RaspiLED/fhem-walldisplay/releases/latest) and install it:
   ```bash
   esptool --chip esp8266 --baud 115200 write-flash 0x0 walldisplay-…-lolin-tft-2.4-d1-mini-factory.bin
   ```
2. Tap the three crosses on the display, this sets up the touch. To repeat it, press anywhere for 10 seconds.
3. Enter Wi-Fi and FHEM over USB as described in the [guide](../docs/en/guide.md#3-install-the-firmware): with the setup page for USB or `tools/usb_setup.py`.
