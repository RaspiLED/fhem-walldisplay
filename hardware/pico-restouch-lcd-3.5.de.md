# Pico-ResTouch-LCD-3.5 mit Raspberry Pi Pico W

![Seiten mit einem Beispielhaus (Emulator)](../docs/images/size-320x480-de.png)

[English](pico-restouch-lcd-3.5.md)

**Noch nicht auf einem echten Gerät getestet.** Die Firmware lässt sich für den Pico W bauen, Rückmeldungen sind willkommen. Die Anpassung ist von JoWiemann aus dem FHEM-Forum.

Display von Waveshare, auf das ein Raspberry Pi Pico W gesteckt wird. Ein Pico ohne W hat kein WLAN und geht nicht.

| Teil | Angaben |
|---|---|
| Display | 3,5 Zoll, 320 x 480, ILI9488 über SPI. Schrift und Tasten sind 1,5-mal so groß |
| Touch | XPT2046, druckempfindlich, am selben SPI |

| Funktion | GPIO |
|---|---|
| SPI Takt / MOSI / MISO | 10 / 11 / 12 |
| Display CS / DC / Reset | 9 / 8 / 15 |
| Beleuchtung | 13 |
| Touch CS / Interrupt | 16 / 17 |

**Das fehlt gegenüber dem ESP32**

- Es gibt keine Einrichtungsseite. WLAN und FHEM stehen fest in der Firmware, sie muss deshalb selbst gebaut werden.
- Kein Selbsttest und keine Bildschirmfotos.
- Räume und Geräte werden nicht gespeichert, nach einem Neustart kommen sie neu von FHEM.
- Der Touch lässt sich nicht am Display einrichten. Trifft er daneben, die Werte bei `calibration` in der Board-Datei ändern.

**Bauen**

```bash
cd firmware
cp example-pico.yaml pico-house.yaml
cp secrets.example.yaml secrets.yaml
esphome run pico-house.yaml
```
Vorher in `pico-house.yaml` die Adresse von FHEM eintragen, in `secrets.yaml` WLAN, MQTT und ein eigenes OTA-Passwort. Für einen Pico 2 W in der Board-Datei `rpipico2w` eintragen, das ist noch nicht gebaut worden.
