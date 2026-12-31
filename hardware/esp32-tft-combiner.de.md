# ESP32 TFT Combiner

![Seiten mit einem Beispielhaus (Emulator)](../docs/images/size-320x480-de.png)

[English](esp32-tft-combiner.md) · [Projektseite](https://github.com/DustinWatts/ESP32_TFT_Combiner)

**Noch nicht auf einem echten Gerät getestet.** Die Firmware startet in einem Emulator, der weder Display noch Touch noch WLAN kennt. Rückmeldungen sind willkommen.

Platine von Dustin Watts für einen ESP32 DevKitC mit 38 Pins und ein 3,5-Zoll-Display, bekannt vom FreeTouchDeck. Die neuere Version für den ESP32-S3 geht mit dieser Firmware nicht.

| Teil | Angaben |
|---|---|
| Chip | ESP32, 4 MB Flash, WLAN 2,4 GHz. PSRAM ist nicht nötig |
| Display | 3,5 Zoll, 320 x 480, ILI9488 über SPI. Die Seiten füllen das Display, Schrift und Tasten sind 1,5-mal so groß |
| Touch | XPT2046, druckempfindlich, am selben SPI |

| Funktion | GPIO |
|---|---|
| SPI Takt / MOSI / MISO | 18 / 23 / 19 |
| Display CS / DC / Reset | 15 / 2 / 4 |
| Beleuchtung | 32 |
| Touch CS | 21 |
| BOOT-Taste auf dem DevKitC (blättert weiter, 5 Sekunden halten öffnet die Einrichtung) | 0 |

Die Anschlüsse stammen von der [openHASP-Seite](https://www.openhasp.com/0.6.3/devices/freetouchdeck/) zum FreeTouchDeck.

**Hinweise**

- Die Firmware über den USB-Anschluss des DevKitC aufspielen.
- Beim ersten Start die drei Kreuze antippen, damit ist der Touch eingerichtet. Ohne Tipp geht es nach einer Minute mit Vorgabewerten weiter, und das Display fragt beim nächsten Start wieder. Zum Wiederholen BOOT mindestens 13 Sekunden halten und loslassen.
