# Waveshare ESP32-C6-Touch-LCD-1.47

![Pages with an example house (emulator)](../docs/images/pages-en.png)

[Deutsch](waveshare-esp32-c6-touch-lcd-1.47.de.md) · [Manufacturer's documentation](https://docs.waveshare.com/ESP32-C6-Touch-LCD-1.47)

Make sure to get the **Touch** version. The similar ESP32-C6-LCD-1.47 has no touch, another display chip and other pins.

| Part | Details |
|---|---|
| Chip | ESP32-C6, 8 MB flash, Wi-Fi 2.4 GHz |
| Display | 1.47 inch, 172 x 320, JD9853 over SPI |
| Touch | AXS5106L over I2C, address 0x63 |
| Power | USB-C |

| Function | GPIO |
|---|---|
| SPI clock / data | 1 / 2 |
| Display CS / DC / reset | 14 / 15 / 22 |
| Backlight | 23 |
| I2C SDA / SCL | 18 / 19 |
| Touch reset | 20 |
| BOOT key (turns the page, hold for 5 seconds to open the setup) | 9 |

Nothing has to be soldered.

**Notes**

- If the board does not appear on USB: use another cable (many only charge), then hold BOOT while plugging it in.
- Opening the USB port restarts the board.
- The display needs the wake-up command and 120 ms of rest before its start sequence. Otherwise it shows garbage after some starts.

There is no case yet. Photos and printable cases are welcome.
