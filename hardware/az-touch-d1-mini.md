# AZ-Touch with a D1 mini (ESP8266)

[Deutsch](az-touch-d1-mini.de.md) · [Manufacturer's page](https://www.hwhardsoft.de/english/projects/arduitouch-esp/)

**Not tested on a real board yet, testers welcome.** The pins come from the manufacturer's schematics for "ArduiTouch ESP V01-03-00" and "AZ-Touch MOD V01-03-01".

Wall housing from AZ-Delivery, formerly ArduiTouch, with a D1 mini plugged in instead of an ESP32. The ESP8266 gets the slim version of the firmware. What it can do and what is missing is described for the [LOLIN TFT-2.4 with a D1 mini](lolin-tft-2.4-d1-mini.md), the pages are the same. With an ESP32 DevKitC in the same housing the [full version](az-touch-esp32.md) runs.

| Part | Details |
|---|---|
| Chip | ESP8266 (D1 mini) with 4 MB flash, Wi-Fi 2.4 GHz |
| Display | 2.4 or 2.8 inch, 240 x 320, ILI9341 over SPI |
| Touch | XPT2046, resistive, on the same SPI |

| Function | D1 mini | GPIO |
|---|---|---|
| SPI clock / MOSI / MISO | D5 / D7 / D6 | 14 / 13 / 12 |
| Display CS / DC | D1 / D2 | 5 / 4 |
| Display reset | RST | |
| Backlight (HIGH = on) | D8 | 15 |
| Touch CS | D3 | 0 |
| Touch interrupt (not used by the firmware) | D4 | 2 |
| Buzzer (not used, kept off) | D0 | 16 |

**Notes**

- On the older board the jumper JP1 must stay open, otherwise the D1 mini does not start.
- The buzzer may click briefly when the power is switched on.
- If the display stays dark, the backlight may be connected the other way round. Then add `inverted: true` in [`az-touch-d1-mini.yaml`](../firmware/boards/az-touch-d1-mini.yaml), or simply report it.

**Install and set up**

1. Download `walldisplay-…-az-touch-d1-mini-factory.bin` from the [releases](https://github.com/RaspiLED/fhem-walldisplay/releases/latest) and install it over the USB port of the D1 mini:
   ```bash
   esptool --chip esp8266 --baud 115200 write-flash 0x0 walldisplay-…-az-touch-d1-mini-factory.bin
   ```
2. Tap the three crosses on the display, this sets up the touch. To repeat it, press anywhere for 10 seconds.
3. Enter Wi-Fi and FHEM over USB as described in the [guide](../docs/en/guide.md#way-b-over-usb).
