# LOLIN TFT-2.4 mit D1 mini (ESP8266)

![Seiten mit einem Beispielhaus (am Rechner gezeichnet)](../docs/images/esp8266-240x320-de.png)

[English](lolin-tft-2.4-d1-mini.md) · [Seite des Herstellers](https://www.wemos.cc/en/latest/d1_mini_shield/tft_2_4.html)

**Auf dem echten Gerät getestet:** Bild, Touch, Schalten, Einrichtung über USB und Updates über WLAN.

![Raumliste](../docs/images/esp8266-rooms.png) ![Lampe aus](../docs/images/esp8266-lamp-off.png) ![Lampe an](../docs/images/esp8266-lamp-on.png)

*Ein Testraum, aufgenommen auf einem echten D1 mini: Raumliste, Lampe aus und an.*

Ein Haus mit 24 Räumen und 128 Geräten lief im Test, der Plan kam dabei über USB statt über MQTT. Ist ein Haus zu groß, lehnt das Display den Plan ab.

Der ESP8266 hat für die normale Firmware zu wenig Speicher. Für ihn gibt es deshalb eine schlanke Fassung mit eigenen Seiten. In FHEM ist alles gleich: dasselbe Modul, dieselben Attribute, derselbe Plan.

| Teil | Angaben |
|---|---|
| Chip | ESP8266 mit 4 MB Flash, WLAN 2,4 GHz |
| Display | 2,4 Zoll, 240 x 320, ILI9341 über SPI. Das Shield wird direkt auf den D1 mini gesteckt |
| Touch | XPT2046, druckempfindlich, am selben SPI |

| Funktion | D1 mini | GPIO |
|---|---|---|
| SPI Takt / MOSI / MISO | D5 / D7 / D6 | 14 / 13 / 12 |
| Display CS / DC | D0 / D8 | 16 / 15 |
| Display Reset | RST | |
| Touch CS | D3 | 0 |
| Beleuchtung | ab Werk nicht verbunden, D1 per Lötbrücke | 5 |

**Das kann sie**

Übersicht mit Uhr, Wetter und Haus auf einen Blick, Etagen und Räume, Licht, Schalter, Rollläden, Klima, die Seite „Überblick“ und den Status. Unten auf jeder Seite stehen die Tasten für die Seiten, „…“ oben rechts blättert weiter.

**Das fehlt gegenüber dem ESP32**

- Das Gäste-WLAN mit QR-Code, Wischen und Selbsttest.
- Eingerichtet wird nur über USB, nicht mit dem Handy.
- Räume und Geräte werden nicht gespeichert, nach einem Neustart kommen sie neu von FHEM.
- Dimmen (Attribut `dim`) geht nur, wenn auf der Rückseite des Displays TFT_LED mit D1 verbunden ist. Sonst bleibt das Licht an.

**Dimmen möglich machen**

Auf der Rückseite des Displays das Lötfeld TFT_LED mit D1 verbinden, nur mit D1, und das Display neu starten. Die Firmware prüft beim Start selbst, ob die Brücke da ist, und meldet es FHEM. Das Reading `dimmable` am Panel steht dann auf `yes`, und `attr Panel dim 60` wird angenommen.

Ohne Brücke steht dort `no`: FHEM lehnt `dim` ab, und das Display beachtet es nicht. Das gilt ab Firmware 0.14.2 und Modul 1.6.1. Mit älterer Firmware `dim` ohne Brücke nicht setzen: Das Licht bleibt an, aber die erste Berührung nach der Pause bewirkt nichts, weil sie das Display nur wecken soll.

**Aufspielen und einrichten**

1. Bei den [Releases](https://github.com/RaspiLED/fhem-walldisplay/releases/latest) die Datei `walldisplay-…-lolin-tft-2.4-d1-mini-factory.bin` laden und aufspielen:
   ```bash
   esptool --chip esp8266 --baud 115200 write-flash 0x0 walldisplay-…-lolin-tft-2.4-d1-mini-factory.bin
   ```
2. Auf dem Display die drei Kreuze antippen, damit ist der Touch eingerichtet. Zum Wiederholen irgendwo 10 Sekunden lang drücken.
3. WLAN und FHEM über USB eintragen, wie in der [Anleitung](../docs/de/anleitung.md#3-firmware-aufspielen) beschrieben: mit der Einrichtungsseite für USB oder `tools/usb_setup.py`.
