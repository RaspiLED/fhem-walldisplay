# WT32-SC01 Plus

![Pages with an example house (emulator)](../docs/images/size-320x480.png)

[Deutsch](wt32-sc01-plus.de.md)

**Not tested on a real board yet.** The firmware compiles, reports are welcome. The board file is by JoWiemann from the FHEM forum.

Ready-made module by Wireless-Tag with display, touch and ESP32-S3.

| Part | Details |
|---|---|
| Chip | ESP32-S3, 16 MB flash, 2 MB PSRAM, Wi-Fi 2.4 GHz |
| Display | 3.5 inch, 320 x 480, ST7796UI, 8 bit parallel. Texts and keys are 1.5 times as large |
| Touch | FT6336U, capacitive, I2C |

| Function | GPIO |
|---|---|
| Display data D0 to D7 | 9, 46, 3, 8, 18, 17, 16, 15 |
| Display write clock / data-command / reset | 47 / 0 / 4 |
| Backlight | 45 |
| Touch SDA / SCL / interrupt | 6 / 5 / 7 |

**Notes**

- There is no ready-made file yet. This builds it, afterwards continue with the [guide](../docs/en/guide.md):
  ```bash
  cd firmware
  esphome -s board wt32-sc01-plus run download.yaml
  ```
- There is no key for the setup, because GPIO0 belongs to the display here. It opens by itself on the first start, later the values are changed [over USB](../docs/en/guide.md#way-b-over-usb).
