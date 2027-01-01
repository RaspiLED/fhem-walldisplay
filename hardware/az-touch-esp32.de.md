# AZ-Touch mit ESP32

![Seiten mit einem Beispielhaus (Emulator)](../docs/images/size-240x320-de.png)

[English](az-touch-esp32.md) · [Seite des Herstellers](https://www.hwhardsoft.de/deutsch/projekte/arduitouch-esp/)

**Läuft bei einem Tester.** Mit der Testversion 0.9.0 stimmen Bild und Farben auf einem „AZ-Touch MOD Version 01-03“. Andere Platinen sind noch nicht getestet, Rückmeldungen sind willkommen.

Wandgehäuse von AZ-Delivery, früher ArduiTouch, mit eingestecktem ESP32 DevKitC. Für dasselbe Gehäuse mit ESP8266 gibt es eine [eigene, schlanke Fassung](az-touch-d1-mini.de.md).

| Teil | Angaben |
|---|---|
| Chip | ESP32, 4 MB Flash, WLAN 2,4 GHz. PSRAM ist nicht nötig |
| Display | 2,4 oder 2,8 Zoll, 240 x 320, ILI9341 über SPI. Die Seiten füllen das Display |
| Touch | XPT2046, druckempfindlich, am selben SPI |

| Funktion | GPIO |
|---|---|
| SPI Takt / MOSI / MISO | 18 / 23 / 19 |
| Display CS / DC / Reset | 5 / 4 / 22 |
| Beleuchtung (invertiert) | 15 |
| Touch CS | 14 |
| Touch Interrupt (nutzt die Firmware nicht) | 2 bei älteren Platinen, 27 bei der MOD-Version |
| Summer (unbenutzt, bleibt aus) | 21 |
| BOOT-Taste auf dem DevKitC (blättert weiter, 5 Sekunden halten öffnet die Einrichtung) | 0 |

**Hinweise**

- Die Firmware über den USB-Anschluss des DevKitC aufspielen.
- Beim ersten Start die drei Kreuze antippen, damit ist der Touch eingerichtet. Ohne Tipp geht es nach einer Minute mit Vorgabewerten weiter, und das Display fragt beim nächsten Start wieder. Zum Wiederholen BOOT mindestens 13 Sekunden halten und loslassen.
