# AZ-Touch mit D1 mini (ESP8266)

[English](az-touch-d1-mini.md) · [Seite des Herstellers](https://www.hwhardsoft.de/deutsch/projekte/arduitouch-esp/)

**Noch nicht auf echtem Gerät getestet, Tester willkommen.** Die Anschlüsse stammen aus den Schaltplänen des Herstellers für „ArduiTouch ESP V01-03-00“ und „AZ-Touch MOD V01-03-01“.

Wandgehäuse von AZ-Delivery, früher ArduiTouch, mit eingestecktem D1 mini statt ESP32. Der ESP8266 bekommt die schlanke Fassung der Firmware. Was sie kann und was fehlt, steht beim [LOLIN TFT-2.4 mit D1 mini](lolin-tft-2.4-d1-mini.de.md), die Seiten sind dieselben. Mit einem ESP32 DevKitC im selben Gehäuse läuft die [volle Fassung](az-touch-esp32.de.md).

| Teil | Angaben |
|---|---|
| Chip | ESP8266 (D1 mini) mit 4 MB Flash, WLAN 2,4 GHz |
| Display | 2,4 oder 2,8 Zoll, 240 x 320, ILI9341 über SPI |
| Touch | XPT2046, druckempfindlich, am selben SPI |

| Funktion | D1 mini | GPIO |
|---|---|---|
| SPI Takt / MOSI / MISO | D5 / D7 / D6 | 14 / 13 / 12 |
| Display CS / DC | D1 / D2 | 5 / 4 |
| Display Reset | RST | |
| Beleuchtung (HIGH = an) | D8 | 15 |
| Touch CS | D3 | 0 |
| Touch Interrupt (nutzt die Firmware nicht) | D4 | 2 |
| Summer (unbenutzt, bleibt aus) | D0 | 16 |

**Hinweise**

- Auf der älteren Platine muss der Jumper JP1 offen bleiben, sonst startet der D1 mini nicht.
- Beim Einschalten kann der Summer kurz knacken.
- Bleibt das Display dunkel, ist die Beleuchtung vielleicht umgekehrt angeschlossen. Dann in [`az-touch-d1-mini.yaml`](../firmware/boards/az-touch-d1-mini.yaml) `inverted: true` ergänzen oder einfach melden.

**Aufspielen und einrichten**

1. Bei den [Releases](https://github.com/RaspiLED/fhem-walldisplay/releases/latest) die Datei `walldisplay-…-az-touch-d1-mini-factory.bin` laden und über den USB-Anschluss des D1 mini aufspielen:
   ```bash
   esptool --chip esp8266 --baud 115200 write-flash 0x0 walldisplay-…-az-touch-d1-mini-factory.bin
   ```
2. Auf dem Display die drei Kreuze antippen, damit ist der Touch eingerichtet. Zum Wiederholen irgendwo 10 Sekunden lang drücken.
3. WLAN und FHEM über USB eintragen, wie in der [Anleitung](../docs/de/anleitung.md#weg-b-über-usb) beschrieben.
