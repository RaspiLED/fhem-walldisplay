# AZ-Touch with an ESP32

![Pages with an example house (emulator)](../docs/images/size-240x320-en.png)

[Deutsch](az-touch-esp32.de.md) · [Manufacturer's page](https://www.hwhardsoft.de/english/projects/arduitouch-esp/)

**Runs for one tester.** With the test version 0.9.0 picture and colours are right on an "AZ-Touch MOD Version 01-03". Other boards have not been tested yet, reports are welcome.

Wall housing from AZ-Delivery, formerly ArduiTouch, with an ESP32 DevKitC plugged in. For the same housing with an ESP8266 there is a [slim version of its own](az-touch-d1-mini.md).

| Part | Details |
|---|---|
| Chip | ESP32, 4 MB flash, Wi-Fi 2.4 GHz. PSRAM is not needed |
| Display | 2.4 or 2.8 inch, 240 x 320, ILI9341 over SPI. The pages fill the display |
| Touch | XPT2046, resistive, on the same SPI |

| Function | GPIO |
|---|---|
| SPI clock / MOSI / MISO | 18 / 23 / 19 |
| Display CS / DC / reset | 5 / 4 / 22 |
| Backlight (inverted) | 15 |
| Touch CS | 14 |
| Touch interrupt (not used by the firmware) | 2 on older boards, 27 on the MOD version |
| Buzzer (not used, kept off) | 21 |
| BOOT key on the DevKitC (turns the page, hold for 5 seconds to open the setup) | 0 |

**Notes**

- Install the firmware over the USB port of the DevKitC.
- On the first start tap the three crosses, then the touch is set up. Without a tap for a minute the display goes on with default values and asks again after the next start. To repeat it, hold BOOT for at least 13 seconds and let go.
