# LOLIN TFT-2.4 mit ESP32-S3

![Seiten mit einem Beispielhaus (Emulator)](../docs/images/size-240x320-de.png)

[English](lolin-tft-2.4-esp32-s3.md) · [Seite des Herstellers](https://www.wemos.cc/en/latest/d1_mini_shield/tft_2_4.html)

**Noch nicht auf einem echten Display getestet.** Rückmeldungen sind willkommen.

Das TFT-2.4 Touch Shield ist für den D1 mini gemacht. Dessen ESP8266 hat für diese Firmware zu wenig Speicher, deshalb kommt ein ESP32-S3 an seine Stelle. Für beide Wege gilt dieselbe Firmware-Datei `lolin-tft-2.4-esp32-s3`.

| Teil | Angaben |
|---|---|
| Chip | ESP32-S3, mindestens 4 MB Flash, WLAN 2,4 GHz. PSRAM ist nicht nötig |
| Display | 2,4 Zoll, 240 x 320, ILI9341 über SPI. Die Seiten füllen das Display |
| Touch | XPT2046, druckempfindlich, am selben SPI |

## Weg 1: LOLIN S3 mini aufstecken

Der S3 mini passt anstelle des D1 mini auf das Shield, es ist nichts zu verdrahten. Nur die äußeren beiden Reihen mit je 8 Pins werden gebraucht. Auf die Beschriftung achten: 3V3 auf 3V3 und GND auf GND.

Die Beleuchtung ist so immer an. Zum Dimmen auf der Rückseite des Displays die Lötbrücke von TFT_LED nach D4 schließen. Dann darf TFT_RST nicht auch auf D4 liegen, ab Werk liegt es auf RST.

## Weg 2: Ein anderes ESP32-S3-Board verdrahten

![Verdrahtungsplan](../docs/images/lolin-tft-2.4-wiring-de.png)

Der D1 mini muss abgezogen sein. Das Display nur mit 3,3 V versorgen.

## Belegung

| Lochreihe am Display | Platz am D1 mini | GPIO am ESP32-S3 |
|---|---|---|
| GND | GND | GND |
| LED | nicht verbunden, D4 per Lötbrücke | 16 |
| 3V3 | 3V3 | 3V3 |
| TS_IQR, TS_BUSY | | nicht verbinden |
| TS_CS | D3 | 18 |
| MISO | D6 | 13 |
| MOSI | D7 | 11 |
| SCK | D5 | 12 |
| TFT_CS | D0 | 4 |
| TFT_DC | D8 | 10 |
| TFT_RST | RST | kein GPIO, an RST (auch EN genannt) |

Die Zuordnung der Plätze zu den GPIOs des S3 mini stammt von [LOLIN](https://www.wemos.cc/en/latest/d1_mini_shield/tft_0_85.html).

**Hinweise**

- Die Firmware erst aufspielen, wenn das Display angeschlossen ist. Mit offenen Leitungen kann der Touch Berührungen melden, die es nicht gibt.
- Beim ersten Start die drei Kreuze antippen, damit ist der Touch eingerichtet. Ohne Tipp geht es nach einer Minute mit Vorgabewerten weiter, und das Display fragt beim nächsten Start wieder. Zum Wiederholen die BOOT-Taste (beim S3 mini „0“) mindestens 13 Sekunden halten und loslassen.
- Die Taste blättert weiter, 5 Sekunden halten öffnet die Einrichtung.
