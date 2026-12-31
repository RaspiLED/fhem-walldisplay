# Pico-ResTouch-LCD-3.5 with a Raspberry Pi Pico W

![Pages with an example house (emulator)](../docs/images/size-320x480-en.png)

[Deutsch](pico-restouch-lcd-3.5.de.md)

**Not tested on a real board yet.** The firmware compiles for the Pico W, reports are welcome. The port is by JoWiemann from the FHEM forum.

Display by Waveshare that a Raspberry Pi Pico W is plugged into. A Pico without the W has no Wi-Fi and does not work.

| Part | Details |
|---|---|
| Display | 3.5 inch, 320 x 480, ILI9488 over SPI. Texts and keys are 1.5 times as large |
| Touch | XPT2046, resistive, on the same SPI |

| Function | GPIO |
|---|---|
| SPI clock / MOSI / MISO | 10 / 11 / 12 |
| Display CS / DC / reset | 9 / 8 / 15 |
| Backlight | 13 |
| Touch CS / interrupt | 16 / 17 |

**Missing compared with the ESP32**

- There is no setup page. Wi-Fi and FHEM are fixed in the firmware, so you have to build it yourself.
- No self test and no screenshots.
- Rooms and devices are not stored, after a restart they come from FHEM again.
- The touch cannot be set up on the display. If it misses, change the values of `calibration` in the board file.

**Build it**

```bash
cd firmware
cp example-pico.yaml pico-house.yaml
cp secrets.example.yaml secrets.yaml
esphome run pico-house.yaml
```
Before that, enter the address of FHEM in `pico-house.yaml`, and Wi-Fi, MQTT and an OTA password of your own in `secrets.yaml`. For a Pico 2 W enter `rpipico2w` in the board file, this has not been built yet.
