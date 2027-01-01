# fhem-walldisplay

[English](README.md)

[![Neueste Firmware](https://img.shields.io/github/v/release/RaspiLED/fhem-walldisplay?label=Firmware)](https://github.com/RaspiLED/fhem-walldisplay/releases/latest)

Ein kleines Touch-Display für die Wand, das die Räume eines [FHEM](https://fhem.de/)-Hauses zeigt und steuert. Es besteht aus zwei Teilen:

- **`98_WallDisplay.pm`**, ein FHEM-Modul. Räume und Geräte werden über Attribute ausgewählt, programmieren muss man nichts. Dazu kommt `98_LampRoutine.pm` für Einschlaflicht und Aufwachlicht.
- **Firmware** für Displays mit ESP32 oder ESP8266 auf Basis von [ESPHome](https://esphome.io/). Sie weiß nichts über das Haus. Räume, Namen und Zustände kommen über MQTT, eine neue Lampe braucht also nie eine neue Firmware.

![Seiten des Displays mit dem Demohaus](docs/images/pages-de.png)

*Ein erfundenes Haus auf dem kleinsten Display, 172 x 320, aus dem Emulator. Rechts unten die Raumliste ohne Etagen. So sieht es auf größeren aus: [240 x 320](docs/images/size-240x320-de.png), [320 x 480](docs/images/size-320x480-de.png).*

## Download

**[Fertige Firmware herunterladen](https://github.com/RaspiLED/fhem-walldisplay/releases/latest)**, dort unten unter „Assets“. Der Link führt immer zur neuesten Version. Für jedes Board aus der [Liste](#unterstützte-hardware) außer dem Pico gibt es eine eigene Datei:

| Datei | Wofür |
|---|---|
| `walldisplay-<Version>-<Board>-factory.bin` | **die richtige Datei zum Aufspielen per USB**, mit dem Namen des eigenen Boards, beim ersten Mal und bei neuen Versionen |
| `walldisplay-usb-setup.html` | Seite für Chrome oder Edge, um WLAN und FHEM über USB einzutragen (nicht nötig bei Einrichtung mit dem Handy) |
| `walldisplay-<Version>-<Board>-ota.bin` | nur für Updates über WLAN, FHEM lädt sie selbst |
| `SHA256SUMS`, `licenses.zip` | Prüfsummen und Lizenzen |

So geht es weiter: [Firmware aufspielen](docs/de/anleitung.md#3-firmware-aufspielen). Der Quelltext der Firmware liegt im Ordner [`firmware`](firmware), das Modul für FHEM im Ordner [`FHEM`](FHEM).

## Was es kann

- Startseite mit Uhr, Datum, Wetter, Außentemperatur und QR-Code für das Gäste-WLAN
- Das Haus auf einen Blick: Lichter an, Rollläden offen, Garagentor zu. Ohne Gäste-WLAN auf der Startseite, sonst auf einer eigenen Seite daneben
- Unterstützte Boards von 1,47 bis 3,5 Zoll, die Seiten passen sich der Displaygröße an
- Auch für den ESP8266, in einer [schlanken Fassung](#esp8266) mit eigenen Seiten
- Räume, mit oder ohne Etagen, mit Licht (dimmbar), Schaltern, Rollläden und Klimaanlagen
- Schalter, die nicht aus Versehen ausgehen dürfen, zum Beispiel ein 3D-Drucker: aus nur mit langem Druck
- Eine reine Anzeigeseite für Türen, Tore, Bewegung und Leistung
- Dunkelt auf Wunsch nach einiger Zeit ab oder schaltet das Licht aus, die erste Berührung weckt es nur
- Vier Themes zur Wahl, hell oder dunkel, und jede Farbe einzeln aus FHEM änderbar
- Neue Firmware per Befehl aus FHEM: `set Panel ota` holt sie von GitHub und schickt sie über WLAN ans Display, siehe [Anleitung](docs/de/anleitung.md#gut-zu-wissen)
- Einrichtung mit dem Handy oder über USB, ohne die Firmware selbst zu bauen
- Allein FHEM entscheidet, was geschaltet wird. Erlaubt sind nur Geräte mit `displayRoom`, und `neverControl` sperrt zum Beispiel Tore dauerhaft
- Ein Selbsttest: Das Display drückt alle Tasten selbst, und FHEM prüft jeden Befehl, ohne etwas zu schalten

## Unterstützte Hardware

| Board | Display | Stand |
|---|---|---|
| [Waveshare ESP32-C6-Touch-LCD-1.47](hardware/waveshare-esp32-c6-touch-lcd-1.47.de.md) | 172 x 320, Touch | täglich in Betrieb |
| [AZ-Touch mit ESP32](hardware/az-touch-esp32.de.md) | 240 x 320, Touch | läuft bei einem Tester, Rückmeldungen willkommen |
| [ESP32 TFT Combiner](hardware/esp32-tft-combiner.de.md) | 320 x 480, Touch | noch nicht auf echtem Gerät getestet, Tester willkommen |
| [WT32-SC01 Plus](hardware/wt32-sc01-plus.de.md) | 320 x 480, Touch | läuft bei einem Tester, Rückmeldungen willkommen |
| [LOLIN TFT-2.4 mit ESP32-S3](hardware/lolin-tft-2.4-esp32-s3.de.md) | 240 x 320, Touch | noch nicht auf echtem Gerät getestet. LOLIN S3 mini aufstecken oder ein anderes ESP32-S3-Board verdrahten |
| [LOLIN TFT-2.4 mit D1 mini (ESP8266)](hardware/lolin-tft-2.4-d1-mini.de.md) | 240 x 320, Touch | schlanke Fassung, Einrichtung nur über USB, auf echtem Gerät getestet |
| [AZ-Touch mit D1 mini (ESP8266)](hardware/az-touch-d1-mini.de.md) | 240 x 320, Touch | schlanke Fassung, noch nicht auf echtem Gerät getestet, Tester willkommen |
| [ESP32-S3 ohne Display](firmware/boards/esp32-s3-no-display.yaml) | keins, kein Touch | nur zum Testen von WLAN, MQTT und Updates. Jeder ESP32-S3 mit mindestens 4 MB Flash |
| [Pico-ResTouch-LCD-3.5 mit Raspberry Pi Pico W](hardware/pico-restouch-lcd-3.5.de.md) | 320 x 480, Touch | noch nicht auf echtem Gerät getestet, selbst bauen, ohne Einrichtungsseite |

Ein anderes Board braucht eine weitere Datei in [`firmware/boards`](firmware/boards), siehe [Anleitung](docs/de/anleitung.md#anderes-board).

## ESP8266

![Seiten der schlanken Fassung](docs/images/esp8266-240x320-de.png)

*Alle Seiten mit einem erfundenen Haus, am Rechner gezeichnet.*

![Raumliste](docs/images/esp8266-rooms.png) ![Lampe aus](docs/images/esp8266-lamp-off.png) ![Lampe an](docs/images/esp8266-lamp-on.png)

*Ein Testraum, aufgenommen auf einem echten D1 mini: Raumliste, Lampe aus und an.*

Der ESP8266 hat für die normale Oberfläche zu wenig Speicher. Die schlanke Fassung zeichnet deshalb eigene, einfachere Seiten, spricht aber mit demselben FHEM-Modul: Attribute, Räume und `set Panel ota` sind gleich.

- **Dabei:** Haus auf einen Blick mit Uhr und Wetter, Räume und Etagen, Licht, Schalter, Rollläden, Klima, Anzeigeseite, Status, Updates über WLAN
- **Nicht dabei:** Gäste-WLAN mit QR-Code, Einrichtung mit dem Handy (nur über USB), Wischen, Selbsttest

Dateien und Anschlüsse stehen bei den Boards: [D1 mini mit LOLIN TFT-2.4](hardware/lolin-tft-2.4-d1-mini.de.md) und [AZ-Touch mit D1 mini](hardware/az-touch-d1-mini.de.md).

## Loslegen

1. Das Modul in FHEM installieren:
   ```
   update all https://raw.githubusercontent.com/RaspiLED/fhem-walldisplay/main/controls_fhem-walldisplay.txt
   ```
2. Die [fertige Firmware](https://github.com/RaspiLED/fhem-walldisplay/releases/latest) über USB aufspielen und WLAN und FHEM eintragen: [mit dem Handy](docs/de/anleitung.md#weg-a-mit-dem-handy) (QR-Code am Display scannen) oder [über USB](docs/de/anleitung.md#weg-b-über-usb) (im Browser oder Terminal).
3. Am Panel die Räume mit `rooms` anlegen und den eigenen Geräten das Attribut `displayRoom` geben, siehe [kürzeste Konfiguration](docs/de/anleitung.md#die-kürzeste-konfiguration).

Jeden Schritt erklärt die [Anleitung](docs/de/anleitung.md). Zum Ausprobieren ohne echte Geräte gibt es das [Demohaus](examples/fhem-example.cfg).

## Ordner

| Ordner | Inhalt |
|---|---|
| `FHEM/` | das Modul, Hilfe auf Deutsch und Englisch (`help WallDisplay de`) |
| `firmware/` | ESPHome-Konfiguration: gemeinsamer Teil, eine Datei je Board, Beispieldateien für die eigenen Daten |
| `hardware/` | Boards, Anschlüsse, Hinweise |
| `examples/` | erfundenes Haus für FHEM |
| `docs/` | Anleitung auf Deutsch und Englisch, [MQTT-Protokoll](docs/en/protocol.md) (nur Englisch) |
| `tools/` | Einrichtung über USB im Terminal (`usb_setup.py`), Bildschirmfotos und Helfer zum Bauen |

## Datenschutz

Die eigenen Daten gehören in `firmware/secrets.yaml` und `firmware/<name>-house.yaml`. Beide ignoriert Git. Eine selbst gebaute Firmware-Datei enthält die eigenen Passwörter, bitte nie weitergeben. Die fertigen Dateien bei den Releases baut GitHub direkt aus diesem Quelltext, sie enthalten keine Zugangsdaten.

## Lizenz

- FHEM-Modul: GNU GPL Version 2 oder später ([Text](LICENSES/GPL-2.0.txt))
- Firmware: GNU GPL Version 3 oder später ([Text](LICENSES/GPL-3.0.txt)), weil der C++-Teil von ESPHome diese Lizenz hat
- FHEM-Logo (`firmware/images/fhem-logo.svg`): GNU GPL Version 2 ([Text](LICENSES/GPL-2.0.txt)), Copyright Rudolf König und das FHEM-Projekt, leicht angepasst aus dem [Quelltext von FHEM](https://svn.fhem.de/)
- Touch-Treiber `axs5106l` und Startsequenz des Displays: MIT, von [Jogyjo](https://github.com/Jogyjo/esphome-waveshare-esp32-c6-touch-lcd-1.47) ([Text](LICENSES/MIT-Jogyjo.txt)), auf Grundlage von [Monitor-Buddy](https://github.com/IdefixRC/Monitor-Buddy) von IdefixRC ([Text](LICENSES/MIT-Monitor-Buddy.txt))
- Die fertige Firmware enthält weitere freie Software und Schriften, deren Lizenzen liegen bei jedem Release in `licenses.zip`
- Alles andere: GNU GPL Version 2 oder später
- Anpassung für WT32-SC01 Plus und Pico-ResTouch: JoWiemann aus dem FHEM-Forum. Beim Pico und beim ESP8266 lädt ESPHome die Bibliothek [PubSubClient](https://github.com/knolleary/pubsubclient) (MIT, Nick O’Leary) dazu

Ohne jede Gewährleistung. Kein offizieller Teil von FHEM, ESPHome oder Waveshare. Idee, Test und Betrieb: RaspiLED, entstanden mit Hilfe von Claude (KI).
