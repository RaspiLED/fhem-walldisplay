# Waveshare ESP32-C6-Touch-LCD-1.47

![Seiten mit einem Beispielhaus (Emulator)](../docs/images/pages-de.png)

[English](waveshare-esp32-c6-touch-lcd-1.47.md) · [Dokumentation des Herstellers](https://docs.waveshare.com/ESP32-C6-Touch-LCD-1.47)

Beim Kauf auf die **Touch**-Version achten. Das ähnliche ESP32-C6-LCD-1.47 hat keinen Touch, einen anderen Display-Chip und andere Anschlüsse.

| Teil | Angaben |
|---|---|
| Chip | ESP32-C6, 8 MB Flash, WLAN 2,4 GHz |
| Display | 1,47 Zoll, 172 x 320, JD9853 über SPI |
| Touch | AXS5106L über I2C, Adresse 0x63 |
| Strom | USB-C |

| Funktion | GPIO |
|---|---|
| SPI Takt / Daten | 1 / 2 |
| Display CS / DC / Reset | 14 / 15 / 22 |
| Beleuchtung | 23 |
| I2C SDA / SCL | 18 / 19 |
| Touch Reset | 20 |
| BOOT-Taste (blättert weiter, 5 Sekunden halten öffnet die Einrichtung) | 9 |

Gelötet werden muss nichts.

**Hinweise**

- Taucht das Board am USB nicht auf: anderes Kabel nehmen (viele laden nur), dann beim Einstecken BOOT gedrückt halten.
- Das Öffnen des USB-Anschlusses startet das Board neu.
- Das Display braucht vor seiner Startsequenz den Weckbefehl und 120 ms Ruhe. Sonst zeigt es nach manchen Starts nur Pixelsalat.

Ein Gehäuse gibt es noch nicht. Fotos und druckbare Gehäuse sind willkommen.
