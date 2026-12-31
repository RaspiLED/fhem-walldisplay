# ESP32 TFT Combiner

![Pages with an example house (emulator)](../docs/images/size-320x480-en.png)

[Deutsch](esp32-tft-combiner.de.md) · [Project page](https://github.com/DustinWatts/ESP32_TFT_Combiner)

**Not tested on a real board yet.** The firmware starts in an emulator, which knows neither display, touch nor Wi-Fi. Reports are welcome.

Board by Dustin Watts for a 38-pin ESP32 DevKitC and a 3.5 inch display, known from the FreeTouchDeck. The newer version for the ESP32-S3 does not work with this firmware.

| Part | Details |
|---|---|
| Chip | ESP32, 4 MB flash, Wi-Fi 2.4 GHz. PSRAM is not needed |
| Display | 3.5 inch, 320 x 480, ILI9488 over SPI. The pages fill the display, texts and keys are 1.5 times as large |
| Touch | XPT2046, resistive, on the same SPI |

| Function | GPIO |
|---|---|
| SPI clock / MOSI / MISO | 18 / 23 / 19 |
| Display CS / DC / reset | 15 / 2 / 4 |
| Backlight | 32 |
| Touch CS | 21 |
| BOOT key on the DevKitC (turns the page, hold for 5 seconds to open the setup) | 0 |

The pins come from the [openHASP page](https://www.openhasp.com/0.6.3/devices/freetouchdeck/) for the FreeTouchDeck.

**Notes**

- Install the firmware over the USB port of the DevKitC.
- On the first start tap the three crosses, then the touch is set up. Without a tap for a minute the display goes on with default values and asks again after the next start. To repeat it, hold BOOT for at least 13 seconds and let go.
