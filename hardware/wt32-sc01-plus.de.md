# WT32-SC01 Plus

![Seiten mit einem Beispielhaus (Emulator)](../docs/images/size-320x480.png)

[English](wt32-sc01-plus.md)

**Noch nicht auf einem echten Gerät getestet.** Die Firmware lässt sich bauen, Rückmeldungen sind willkommen. Die Board-Datei ist von JoWiemann aus dem FHEM-Forum.

Fertiges Modul von Wireless-Tag mit Display, Touch und ESP32-S3.

| Teil | Angaben |
|---|---|
| Chip | ESP32-S3, 16 MB Flash, 2 MB PSRAM, WLAN 2,4 GHz |
| Display | 3,5 Zoll, 320 x 480, ST7796UI, 8 Bit parallel. Schrift und Tasten sind 1,5-mal so groß |
| Touch | FT6336U, kapazitiv, I2C |

| Funktion | GPIO |
|---|---|
| Display Daten D0 bis D7 | 9, 46, 3, 8, 18, 17, 16, 15 |
| Display Schreibtakt / Daten-Befehl / Reset | 47 / 0 / 4 |
| Beleuchtung | 45 |
| Touch SDA / SCL / Interrupt | 6 / 5 / 7 |

**Hinweise**

- Eine fertige Datei gibt es noch nicht. So baut man sie selbst, danach geht es weiter wie in der [Anleitung](../docs/de/anleitung.md):
  ```bash
  cd firmware
  esphome -s board wt32-sc01-plus run download.yaml
  ```
- Eine Taste für die Einrichtung fehlt, denn GPIO0 gehört hier zum Display. Beim ersten Start öffnet sie sich von selbst, später ändert man die Werte [über USB](../docs/de/anleitung.md#weg-b-über-usb).
