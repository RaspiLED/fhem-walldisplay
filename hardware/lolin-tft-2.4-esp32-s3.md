# LOLIN TFT-2.4 with an ESP32-S3

![Pages with an example house (emulator)](../docs/images/size-240x320-en.png)

[Deutsch](lolin-tft-2.4-esp32-s3.de.md) · [Manufacturer's page](https://www.wemos.cc/en/latest/d1_mini_shield/tft_2_4.html)

**Not tested on a real display yet.** Reports are welcome.

The TFT-2.4 Touch Shield is made for the D1 mini. Its ESP8266 has too little memory for this firmware, so an ESP32-S3 takes its place. Both ways use the same firmware file `lolin-tft-2.4-esp32-s3`.

| Part | Details |
|---|---|
| Chip | ESP32-S3, at least 4 MB flash, Wi-Fi 2.4 GHz. PSRAM is not needed |
| Display | 2.4 inch, 240 x 320, ILI9341 over SPI. The pages fill the display |
| Touch | XPT2046, resistive, on the same SPI |

## Way 1: plug in a LOLIN S3 mini

The S3 mini fits on the shield in place of the D1 mini, there is nothing to wire. Only the two outer rows of 8 pins are needed. Go by the printed names: 3V3 on 3V3 and GND on GND.

The backlight is always on this way. For dimming, close the solder bridge from TFT_LED to D4 on the back of the display. TFT_RST must not be on D4 then, by default it is on RST.

## Way 2: wire up another ESP32-S3 board

![Wiring](../docs/images/lolin-tft-2.4-wiring-en.png)

The D1 mini must be unplugged. Power the display with 3.3 V only.

## Pins

| Row of holes on the display | Place on the D1 mini | GPIO of the ESP32-S3 |
|---|---|---|
| GND | GND | GND |
| LED | not connected, D4 with a solder bridge | 16 |
| 3V3 | 3V3 | 3V3 |
| TS_IQR, TS_BUSY | | do not connect |
| TS_CS | D3 | 18 |
| MISO | D6 | 13 |
| MOSI | D7 | 11 |
| SCK | D5 | 12 |
| TFT_CS | D0 | 4 |
| TFT_DC | D8 | 10 |
| TFT_RST | RST | no GPIO, to RST (also called EN) |

Which place is which GPIO of the S3 mini comes from [LOLIN](https://www.wemos.cc/en/latest/d1_mini_shield/tft_0_85.html).

**Notes**

- Install the firmware only once the display is connected. With open wires the touch can report touches that do not exist.
- On the first start tap the three crosses, then the touch is set up. Without a tap for a minute the display goes on with default values and asks again after the next start. To repeat it, hold the BOOT key ("0" on the S3 mini) for at least 13 seconds and let go.
- The key turns the page, holding it for 5 seconds opens the setup.
