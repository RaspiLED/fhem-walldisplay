# Anleitung

[English](../en/guide.md)

Geprüft mit FHEM (Featurelevel 6.5), Perl 5.34 und ESPHome 2026.12.2.

## 1. Was man braucht

- FHEM mit einem `MQTT2_SERVER`, den das Display im WLAN erreicht. Liegt das Display in einem eigenen Netz für Geräte, muss die Firewall diese eine Verbindung zu FHEM erlauben.
- Ein [unterstütztes Board](../../README.de.md#unterstützte-hardware) und ein USB-Kabel mit Datenleitungen
- Einen Rechner mit Chrome oder Edge. Nur wer die Firmware selbst baut, braucht Python und [ESPHome](https://esphome.io/guides/installing_esphome)

## 2. FHEM vorbereiten

Module installieren:
```
update all https://raw.githubusercontent.com/RaspiLED/fhem-walldisplay/main/controls_fhem-walldisplay.txt
reload 98_WallDisplay.pm
reload 98_LampRoutine.pm
```
Mit `update add` und derselben Adresse kommen sie künftig bei jedem `update` mit.

Falls es noch keinen MQTT-Server gibt:
```
define MQTT2_FHEM_Server MQTT2_SERVER 1883 global
define allowed_MQTT allowed MQTT2_FHEM_Server
set allowed_MQTT basicAuth wall_display <Passwort>
```
Wer MQTT ohne Passwort nutzt, lässt die beiden Zeilen mit `allowed_MQTT` weg und am Display Benutzer und Passwort leer. Dann kann aber jeder im Netz mitlesen und schalten.

Zu jedem Display gehören zwei Geräte: Das `MQTT2_DEVICE` ist der Briefträger und überträgt nur Nachrichten über den vorhandenen MQTT-Server. `WallDisplay` ist das Gehirn: Es kennt Räume und Geräte, prüft jeden Tastendruck und schaltet. Im Alltag reicht das `WallDisplay`-Gerät.

Beide anlegen. Der Name nach `MQTT2_DEVICE` ist die `mqtt_client_id` der Firmware:
```
define Display_MQTT MQTT2_DEVICE wall_display
attr Display_MQTT readingList wall-display/command:.* command\
  wall-display/hello:.* hello\
  wall-display/status:.* status\
  wall-display/test_report:.* test_report\
  wall-display/info:.* { json2nameValue($EVENT, "info_", $JSONMAP) }
define Panel WallDisplay Display_MQTT
```
Hat autocreate schon ein Gerät mit dieser Kennung angelegt, kann man es behalten und nur die `readingList` anpassen.

## 3. Firmware aufspielen

### Fertige Firmware (empfohlen)

1. Bei den [Releases](https://github.com/RaspiLED/fhem-walldisplay/releases/latest) die Datei `walldisplay-…-factory.bin` für das eigene Board laden. Seit Version 0.11.0 gibt es sie für jedes Board außer dem Pico.
2. Das Board per USB anschließen und in Chrome oder Edge [web.esphome.io](https://web.esphome.io) öffnen: **Connect**, den Anschluss wählen, **Install** und die Datei auswählen. Oder mit [esptool](https://docs.espressif.com/projects/esptool/) aufspielen:
   ```bash
   esptool --chip esp32c6 write-flash 0x0 walldisplay-…-factory.bin
   ```
   Bei AZ-Touch und TFT Combiner heißt es `--chip esp32`, beim WT32-SC01 Plus, beim LOLIN TFT-2.4 mit ESP32-S3 und beim ESP32-S3 ohne Display `--chip esp32s3`, beim D1 mini `--chip esp8266`.
3. Das Display zeigt jetzt die Einrichtung. WLAN und FHEM lassen sich auf zwei Wegen eintragen, beide speichern dasselbe:

| Weg | Gut für | Man braucht |
|---|---|---|
| [A: mit dem Handy](#weg-a-mit-dem-handy) | die meisten, auch wenn das Display schon an der Wand hängt | ein Handy neben dem Display |
| [B: über USB](#weg-b-über-usb) | ohne Handy oder aus der Ferne per SSH | einen Rechner, an dem das Display steckt |

Eingetragen werden WLAN (2,4 GHz), die Adresse von FHEM, der Port des MQTT2_SERVER (vorgegeben ist 1883) sowie MQTT-Benutzer und Passwort.

### Weg A: mit dem Handy

Nicht für den ESP8266, dort geht es nur über USB (Weg B).

1. Das Display öffnet ein eigenes WLAN und zeigt dafür einen QR-Code, den Namen und ein zufälliges Passwort. Den QR-Code mit dem Handy scannen.
2. Meist öffnet sich die Einrichtungsseite von selbst, sonst im Browser `http://192.168.4.1` eingeben. Meldet das Handy „kein Internet“, trotzdem verbunden bleiben.
3. WLAN und FHEM eintragen und speichern. Das Display startet neu und verbindet sich.

![Einrichtungsseite am Display](../images/setup.png)

**Später etwas ändern:** Die BOOT-Taste am Board 5 Sekunden halten und loslassen, dann öffnet sich die Einrichtung wieder. Das WT32-SC01 Plus hat keine Taste dafür, dort geht es über USB.

### Weg B: über USB

Das geht jederzeit, auch ohne BOOT-Taste. Beim Verbinden startet das Display neu. Der USB-Anschluss kann immer nur von einem Programm benutzt werden, web.esphome.io also vorher schließen.

**Im Browser (Chrome oder Edge am Rechner)**

1. Beim Release die Datei `walldisplay-usb-setup.html` laden und mit Chrome oder Edge öffnen. Sie arbeitet ohne Internet, die Eingaben gehen nur über das Kabel zum Display.
2. Auf „Mit dem Display verbinden“ klicken und den Anschluss wählen.
3. Dieselben Felder wie auf dem Handy ausfüllen und speichern. Die Seite meldet danach, ob WLAN und FHEM verbunden sind.

**Im Terminal (auch per SSH)**

[`tools/usb_setup.py`](../../tools/usb_setup.py) braucht Python und pyserial (`pip install pyserial`, bei ESPHome und esptool schon dabei):

```bash
python3 tools/usb_setup.py            # fragt WLAN und FHEM ab
python3 tools/usb_setup.py --all      # fragt alles ab, auch Gäste-WLAN, Zeitzone und MQTT-Kennung
python3 tools/usb_setup.py --file F   # nimmt Werte aus einer Datei, je Zeile name=wert, praktisch für viele Gäste-Passwörter
python3 tools/usb_setup.py --ota-password   # setzt nur das Passwort für Updates über WLAN
python3 tools/usb_setup.py --status   # zeigt, ob WLAN und FHEM verbunden sind
python3 tools/usb_setup.py --erase    # löscht alle Einstellungen
```

Passwörter erscheinen beim Tippen nicht. Bei `--file` stehen sie im Klartext in der Datei: danach löschen und nie ins Repository legen. Stecken mehrere Boards am Rechner, wählt `--port` das richtige aus. Unter Linux muss der Benutzer den Anschluss öffnen dürfen, meist über die Gruppe `dialout`.

### Gut zu wissen

**Gespeicherte Werte:** Beide Wege zeigen gespeicherte Passwörter nicht an, leere Felder lassen sie unverändert. Auf beiden Wegen lässt sich auch alles löschen, zum Beispiel vor dem Weitergeben.

**WLAN nicht erreicht:** Klappt nach dem Speichern zwei Minuten lang keine Verbindung, öffnet das Display die Einrichtung von selbst wieder. Beim ESP8266 zeigt dann die Statusseite „WLAN: getrennt“, neu eintragen geht über USB.

**MQTT-Kennung geändert:** Zeigt FHEM das Display danach als `offline`, obwohl die Räume erscheinen, das Display einmal neu starten. Die alte Verbindung hat sich dann erst nach der neuen abgemeldet.

**Neue Version:** Die neue `factory`-Datei genauso über USB aufspielen, die Einstellungen bleiben erhalten (die Option zum Löschen dabei nicht wählen). Bei esptool darf nicht `erase-flash` benutzt werden.

**Updates über WLAN:** Dafür braucht das Display einmal ein Passwort, die übrigen Einstellungen bleiben. Im Browser steht das Feld unter „Mehr“, im Terminal geht es so:
```bash
python3 tools/usb_setup.py --ota-password          # eigenes Passwort eintippen
python3 tools/usb_setup.py --ota-password random   # zufälliges, steht danach in ~/.config/fhem-walldisplay/ota-<MQTT-Kennung>
python3 tools/usb_setup.py --ota-password off      # Updates über WLAN wieder ausschalten
```
Danach holt FHEM (Modul 1.4.0) die neueste Version von GitHub und bringt sie ohne Kabel aufs Display:
```
set Panel otaPassword <dasselbe Passwort>
set Panel ota
```
Firmware vor 0.11.0 nennt ihr Board nicht, beim ersten Mal gehört es deshalb dazu, zum Beispiel `set Panel ota waveshare-esp32-c6-touch-lcd-1.47`. Die Readings `ota` und `otaInfo` zeigen den Fortschritt. Das passiert nur auf Befehl. Für den Pico geht es nicht, weil es für ihn keine fertige Datei gibt.

Ohne FHEM geht es mit ESPHome und der `ota`-Datei aus dem Release. `--status` zeigt die Adresse:
```bash
ESPHOME_OTA_PASSWORD="$(cat ~/.config/fhem-walldisplay/ota-wall_display)" \
  esphome upload --device 192.168.1.50 --file walldisplay-…-ota.bin
```
Der Name der Datei endet mit der MQTT-Kennung des Displays, hier `wall_display`. Das Werkzeug nennt ihn beim Speichern.

Danach das Display etwa 90 Sekunden in Ruhe lassen, auch `usb_setup.py` startet es neu. Startet es vorher neu, kehrt es zur alten Version zurück.

**Mehrere Displays:** Jedes braucht eine eigene MQTT-Kennung und einen eigenen Anfang der Topics. Beides steht auf der Seite unter „Mehr“ und im Terminal bei `--all`.

**Sicherheit:** Die Einrichtungsseite gibt es nur im eigenen WLAN des Displays, nie im Heimnetz. Über USB kann jeder die Einstellungen ändern, der an das Board herankommt. Die Zugangsdaten liegen unverschlüsselt im Speicher des Boards. Wer das Board in der Hand hat, kann sie auslesen.

**Neu starten:** `set Panel reboot` startet das Display neu, `set TYPE=WallDisplay reboot` alle auf einmal. Das Reading `reboot` zeigt nach etwa 15 Sekunden `ok`. Im Haus wird dabei nichts geschaltet. Braucht Firmware 0.15.0 und Modul 1.7.0.

### Selbst bauen

```bash
git clone https://github.com/RaspiLED/fhem-walldisplay.git
cd fhem-walldisplay/firmware
cp example-house.yaml my-house.yaml
cp secrets.example.yaml secrets.yaml
```
In `my-house.yaml` die Adresse von FHEM eintragen, in `secrets.yaml` WLAN, MQTT und eigene Passwörter. Dann das Board per USB anschließen:
```bash
esphome run my-house.yaml
```
Spätere Versionen gehen über WLAN. Danach das Display etwa 90 Sekunden in Ruhe lassen: Wird es vorher neu gestartet, kehrt es zur alten Version zurück. Bei manchen Boards startet schon das Öffnen des USB-Anschlusses das Board neu.

Auch eine selbst gebaute Firmware hat die Einrichtungsseite. Was dort gespeichert ist, gilt vor den eingebauten Werten, bis man dort alles löscht.

**Themes:** In `themes.yaml` steht eine Zeile je Theme. Mit `#` davor kommt es nicht auf das Display, `dark` ist immer dabei. Für ein eigenes Theme eine Datei aus `themes/` kopieren, Namen und Farben ändern und in `themes.yaml` eintragen. Farben, die darin fehlen, sind die von `dark`. Achtung: `set Panel ota` spielt die fertige Firmware auf, eigene Themes sind danach weg.

**Gäste-WLAN:** `guest_wifi_passwords` ist leer (kein QR-Code), `"*=Passwort"` (immer gleich) oder eine Liste mit einem Passwort je Monat: `"2027-01=Passwort1;2027-02=Passwort2;"`. Wer am Display steht, kann das Passwort lesen.

## 4. Räume und Geräte

### Die kürzeste Konfiguration

Nötig sind nur `rooms` und je Gerät ein `displayRoom`. Zum Kopieren, mit eigenen Räumen und Geräten:
```
attr Panel rooms kueche Küche\
wohnen Wohnzimmer
attr MeineLampe displayRoom kueche
attr MeineLampe displayName Decke
get Panel check
```
Im Eingabefeld von FHEMWEB statt `\` einfach neue Zeilen verwenden. `get Panel check` nennt alle Fehler. Räume ohne Etagen brauchen Firmware 0.10.0 und Modul 1.3.0.

### Aufbau der Attribute

| Attribut am Panel | Aufbau, eine Zeile je Eintrag | Beispiel |
|---|---|---|
| `rooms` ohne Etagen | `<id> <Name>` | `kueche Küche` |
| `rooms` mit Etagen | `<id> <id der Etage> <Name>` | `kueche eg Küche` |
| `floors`, freiwillig | `<id> <Name>` | `eg Erdgeschoss` |
| `dim`, freiwillig | `<Sekunden> [<Prozent>]` | `60 10` |
| `theme`, freiwillig | `<Name>` | `light` |
| `themeColors`, freiwillig | `<Name>=#RRGGBB …` | `lamp=#FF8800` |
| `colors`, freiwillig | bis zu 9 Farben und 4 Weißtöne | `FF0000 FF7000 2700K` |
| `lampControl`, freiwillig | `keys` oder `sliders` | `sliders` |
| `fade`, freiwillig | Zeit zum Überblenden der Lampen in Sekunden | `1` |

| Attribut am Gerät | Aufbau | Beispiel |
|---|---|---|
| `displayRoom` | `<id des Raums>` | `kueche` |
| `displayName`, freiwillig | `<Name>`, sonst gilt der `alias` | `Decke` |
| `displayOptions`, freiwillig | `<Option>=<Wert> …` | `guarded=1` |

- Die **id** denkt man sich selbst aus: a-z, 0-9 und `_`, höchstens 12 Zeichen. Sie verbindet Etage, Raum und Gerät und wird nicht angezeigt.
- Der **Name** steht am Display, höchstens 20 Zeichen, Leerzeichen sind erlaubt.
- **Zwei Sprachen** gehen bei jedem Namen mit `|`, zuerst Deutsch: `kueche Küche|Kitchen`. `attr Panel language en` schaltet um.

### Mit Etagen

```
attr Panel floors eg Erdgeschoss\
og Obergeschoss
attr Panel rooms kueche eg Küche\
schlafen og Schlafzimmer
```
Wer `floors` später ergänzt oder löscht, muss auch die Zeilen in `rooms` anpassen.

### Dimmen und Ausschalten

`attr Panel dim 60` macht das Display dunkler, wenn es 60 Sekunden lang niemand berührt hat, `attr Panel dim 300 0` schaltet das Licht nach 5 Minuten ganz aus. Die erste Berührung weckt es nur und schaltet nichts. Ohne das Attribut bleibt es immer hell. Braucht Firmware 0.10.0 und Modul 1.3.0.

Beim [LOLIN TFT-2.4 mit D1 mini](../../hardware/lolin-tft-2.4-d1-mini.de.md) geht das erst mit einer Lötbrücke. Das Reading `dimmable` zeigt, ob sie da ist. Bei `no` lehnt FHEM das Attribut ab und nennt den Grund.

### Aussehen

`attr Panel theme light` wählt das Aussehen: `dark` (Vorgabe), `light` für helle Räume, `night` warm und dunkel fürs Schlafzimmer, `navy` weiß auf dunkelblau. Jedes Display hat sein eigenes Attribut. Das Display wechselt sofort, ohne Neustart.

![Die vier Themes am Beispielhaus: dark und light oben, night und navy unten](../images/themes.png)

Einzelne Farben ändert `themeColors`, ohne neue Firmware:
```
attr Panel themeColors lamp=#FF8800 background=#101010
```

| Name | Farbe für |
|---|---|
| `background`, `text` | Hintergrund und Text |
| `dim` | unwichtigere Texte, veraltete Werte |
| `key`, `key_text` | Tasten |
| `lamp`, `lamp_text` | Taste einer Lampe, die an ist |
| `on`, `on_text` | andere Geräte, die an sind |
| `nav`, `nav_text` | Tasten zu anderen Seiten |
| `accent` | offene Türen, Symbole für alles, was an ist |
| `good`, `bad` | Statusseite |

Der QR-Code für das Gäste-WLAN bleibt immer schwarz auf weiß, damit Handys ihn lesen können. Der ESP8266 zeigt nur 256 Farben, dort weicht manche Farbe sichtbar ab. Braucht Firmware 0.14.0 und Modul 1.6.0.

### Geräte

Die Art wird erkannt bei Hue, Zigbee2MQTT, WLED, Tasmota, TP-Link HS110, Nanoleaf, Somfy, WF-RAC und allen Geräten, deren `setList` on/off, pct oder open/close enthält. Prüfen:
```
get Panel check
```
Beispiele für Besonderheiten:

| Wunsch | Attribut |
|---|---|
| Mehrere Lampen als eine | `attr Lamp1 displayOptions members=Lamp1,Lamp2` |
| Ein Relais einer Tasmota-Steckdosenleiste | `attr Strip displayOptions channel=POWER2` |
| Aus nur mit langem Druck | `attr Printer displayOptions guarded=1` |
| Schalter auf der Startseite als Lampe zählen | `attr Socket3 displayOptions light=1` |
| Lampe hängt an einer schaltbaren Steckdose | `attr Lamp displayOptions power=Socket powerDelay=20` |
| Tür nur anzeigen | `attr Door displayMonitor contact name="Haustür\|Front door" maxAge=90000` |
| Tor nur anzeigen | `attr Gate displayMonitor gate closed=Close open=Open` |

**Wichtig:** Das Display hängt ohne Sperre an der Wand. Tore und Türen sollten nie schaltbar sein:
```
attr Panel neverControl MyGate|MyDoorOpener
```
Wetter und Außentemperatur sind freiwillig: `weatherDevice` (DWD_OpenData) und `outdoorTemp`. Alle Attribute und Readings erklärt `help WallDisplay de`.

Grenzen: 10 Etagen, 24 Räume, 16 Elemente je Raum, 128 insgesamt.

### Farbige Lampen

Lampen, die ihren Weißton oder ihre Farbe ändern können, bekommen eine eigene Seite. Sie öffnet sich mit einem Tipp auf den Namen der Lampe im Raum. Oben wählt man **Weiß** oder **Farbe**, die Taste daneben wechselt zwischen **Tasten** für feste Farben und **Schiebern** für jede beliebige Farbe. Auf einen Schieber kann man tippen oder ihn ziehen, auch auf der Zeile mit dem Namen. Helligkeit und Sättigung gehen in Schritten von 5 %, der Farbton in Schritten von 10°. Ein Schieber schaltet beim Loslassen.

![Seite einer Lampe mit Tasten und Schiebern](../images/lamp-de.png)

Was eine Lampe von Hue, Zigbee2MQTT, WLED, Tasmota oder Nanoleaf kann, wird erkannt. Bei WLED muss der Befehl `apiraw` im `setList` stehen, bei Tasmota `pct`, `rgb` und `CT`, so wie in den Vorlagen von FHEM. WLED mischt Weißtöne aus Rot, Grün und Blau, sie weichen deshalb von einer weißen Lampe ab. Ein `dummy` oder ein anderes Gerät braucht im `setList` Befehle wie `ct:colorpicker,CT,154,1,500` und `rgb:colorpicker,RGB`. `get Panel check` zeigt das Ergebnis, zum Beispiel „white 2200-6500 K, color“.

Die Vorlagen von FHEM für Zigbee2MQTT lassen `color_mode` weg. Dann schätzt das Modul aus Farbton und Sättigung, ob eine Lampe Weiß oder Farbe zeigt, und eine blasse Farbe kann als Weiß erscheinen. Genau wird es, wenn man `color_mode:0` aus dem `jsonMap` der Lampe entfernt.

Die Farben der Tasten kommen aus FHEM und gelten für alle Lampen, bis zu 9 Farben als `RRGGBB` und bis zu 4 Weißtöne in Kelvin:
```
attr Panel colors FF0000 FF7000 FFD800 00C800 0028FF 2700K 4000K
attr Panel lampControl sliders
```
Mit `lampControl sliders` beginnt die Seite mit Schiebern. Ohne `colors` gibt es neun gängige Farben, und die Weißtöne verteilen sich auf den Bereich der Lampe.

**Farbe am Display speichern:** Die Farbe mit den Schiebern einstellen, zurück zu den Tasten, eine Taste lange drücken und „Hier speichern?“ mit Ja beantworten. FHEM ändert das Attribut `colors`, auch bei anderen Displays mit derselben Liste. Damit es einen Neustart von FHEM übersteht, „Save config“ anklicken.

| Wunsch | Attribut |
|---|---|
| Effekte eines Nanoleaf auswählen | `attr Nanoleaf displayOptions effects="Xmas tree,Warm White"` |
| Eigene Farben für eine Lampe | `attr Sofa displayOptions colors=FF0000,00FF00,2700K` |
| Anderer Bereich für den Weißton | `attr Sofa displayOptions white=2700-5000` |
| Effekte für WLED auswählen | `attr Regal displayOptions effects="Rainbow,Pacifica,Fire 2012"` |
| Diese Lampe ohne Überblenden | `attr Sofa displayOptions fade=0` |
| Farbe oder Weißton ausblenden | `attr Sofa displayOptions color=0 white=0` |

**Weiches Überblenden:** Lampen wechseln in 1 Sekunde, `attr Panel fade 2` ändert das, `fade 0` schaltet es ab. Hue und Nanoleaf bekommen die Zeit mit dem Befehl, das Nanoleaf nur für die Helligkeit. WLED überblendet von selbst und bekommt sie nur, wenn `fade` gesetzt ist. Bei zwei Arten stellt man es einmal in der Lampe ein, es gilt dann auch für andere Schalter:

- Tasmota: in der Konsole `Fade 1` und `Speed 2`, das ist eine Sekunde
- Zigbee2MQTT: in den Einstellungen der Lampe `transition` auf 1

**Farbwechsel und andere Effekte:** Sie stehen mit Namen auf derselben Seite wie die Effekte eines Nanoleaf.

- Tasmota: Farbkreis und Zufallsfarben
- WLED: zwölf gängige, mit `displayOptions effects` jeder andere aus der Liste von WLED, mit dem Namen aus WLED. Farbe, Weißton und Effekt gelten immer für alle ausgewählten Segmente, eigene Farben einzelner Segmente gehen dabei verloren
- Hue: Farbkreis und was die Lampe der Bridge meldet, zum Beispiel Kerze
- Zigbee2MQTT: wenn im `setList` ein Befehl wie `effect:colorloop,candle,stop_hue_effect` steht

Braucht Firmware 0.16.0 und Modul 1.9.0. Tasmota und Hue sind noch nicht mit einer echten Lampe getestet.

**Einschlaflicht und Aufwachlicht:** Dafür gibt es das kleine Modul `98_LampRoutine.pm`. Es geht mit jeder dimmbaren Lampe und auch ohne Display.

```
define Nachttisch_Ablauf LampRoutine Nachttisch
attr Nachttisch_Ablauf wakeTime 06:30 08:30
```

Auf der Seite der Lampe steht dann ein Reiter mit einem Mond und zwei Tasten:

- **Einschlafen** dimmt die Lampe über 30 Minuten bis aus. Zeigt sie Weiß, wird es dabei wärmer. Beim nächsten Einschalten bekommt sie ihre alte Helligkeit zurück.
- **Aufwachen** zeigt die nächste Weckzeit und schaltet das Aufwachlicht an oder aus. Es beginnt 30 Minuten vorher mit 1 % und endet hell. Läuft es gerade, beendet ein Tipp nur diesen Morgen.

Die erste Zeit in `wakeTime` gilt für Wochentage, die zweite fürs Wochenende und die Feiertage aus `global holiday2we`, `-` heißt keine. Ohne `wakeTime` gibt es nur die Taste zum Einschlafen. Wer die Lampe selbst schaltet, dimmt oder umfärbt, beendet den Ablauf. Dauer, Helligkeit und Weißton stellt man mit `sleepMinutes`, `wakeMinutes`, `wakePct` und `wakeWhite` ein. Zum Ausprobieren: `set Nachttisch_Ablauf wake now 2` dauert zwei Minuten.

Braucht Firmware 0.17.0 und Modul 1.10.0.

**Effekte eines Nanoleaf:** Ein Nanoleaf (Modul `31_Aurora.pm`) zeigt wie jede Lampe Weiß und Farbe und dazu die Effekte, die auf ihm gespeichert sind. Hat eine Lampe Effekte, stehen oben Symbole: Glühbirne für Weiß, Palette für Farbe, Sterne für Effekte. Ein Tipp auf einen Namen startet den Effekt, **Mehr** blättert weiter, der laufende Effekt ist umrahmt. Bis zu 12 Effekte passen, mit `displayOptions effects` sucht man sie aus. Andere Lampen bekommen Effekte über `setList`, zum Beispiel `effect:Candle#Light,Sunset`, `#` steht dort für ein Leerzeichen. Effektnamen mit Zeichen wie `;` oder `:` fehlen, weil FHEM sie im Befehl anders versteht. Ohne das Modul `98_AuroraEvents.pm` erfährt FHEM erst nach bis zu fünf Minuten, wenn der Effekt woanders gewechselt wurde. Braucht Firmware 0.16.0 und Modul 1.8.0.

Für alles andere auf dieser Seite reichen Firmware 0.13.0 und Modul 1.5.0. Das Display am ESP8266 hat nur 256 Farben, deshalb sehen die Schieber dort streifig aus. Die Lampe bekommt trotzdem die genaue Farbe.

### Haus auf einen Blick

Ohne Gäste-WLAN zeigt die Startseite eine Übersicht aus den Geräten, die das Display ohnehin kennt: wie viele Lichter, andere Geräte und Klimageräte an sind, wie viele Rollläden offen sind (auch teilweise), danach Türen, Tore und Verbrauch aus `displayMonitor`. Fehlen Wetter und Außentemperatur, ist die Uhr größer. Es wird nur angezeigt, schalten kann man dort nichts.

Mit Gäste-WLAN steht auf der Startseite der QR-Code. Die Übersicht hat dann eine eigene Seite „Haus“ gleich rechts daneben, ab Firmware 0.14.1. Der ESP8266 zeigt kein Gäste-WLAN, dort bleibt sie immer auf der Startseite.

Platz ist für sieben Zeilen, auf der eigenen Seite für zehn. Gibt es mehr, stehen offene Türen und Tore vorn. Ein Schalter zählt als Lampe, wenn in seinem Namen „Licht“, „Lampe“ oder „Leuchte“ vorkommt, sonst als Gerät. `displayOptions light=1` oder `light=0` ändert das. Dafür braucht es Firmware 0.8.0 und Modul 1.2.0.

## 5. Selbsttest

```
set Panel selftest
get Panel selftest
```
Das Display öffnet jeden Raum, drückt jede Taste und meldet die Befehle. FHEM vergleicht sie, geschaltet wird **nichts**. Das dauert etwa eine Minute.

`set Panel selftest <Gerät>` schaltet ein Licht oder einen Schalter **wirklich** um und zurück. `set Panel press <Gerät> <Taste>` drückt eine einzelne Taste **wirklich**.

Bildschirmfotos mit `tools/display_test.py` gehen nur, wenn auf der Einrichtungsseite oder in `secrets.yaml` ein Testpasswort steht.

Mit `remote_test: "false"` in `my-house.yaml` fehlt der Testzugang ganz. Dann geht auch der Selbsttest nicht.

## 6. Wenn etwas nicht geht

| Anzeige | Ursache |
|---|---|
| „Warte auf FHEM“ | FHEM hat nichts gesendet: `get Panel check` ansehen, dann `set Panel update` |
| Zustände bleiben „?“ | keine Verbindung zu FHEM, die letzte Seite zeigt WLAN und MQTT |
| „rooms without floors need firmware 0.10.0“ bei `get Panel check` | neue Firmware aufspielen oder `floors` anlegen |
| Display wird dunkel | Attribut `dim`, zum Ausschalten `deleteattr Panel dim` |
| „theme … is not in the firmware of the display“ bei `get Panel check` | Das Display enthält dieses Theme nicht und zeigt `dark`. Das Reading `themes` nennt die vorhandenen |
| „offline“ | FHEM erreicht das Gerät selbst nicht |
| `set Panel ota` endet mit „failed“ | Den Grund nennt das Reading `otaInfo`. Die alte Firmware läuft weiter, solange das Display die neue nicht vollständig geprüft hat |
| „Unknown module WallDisplay“ | `reload 98_WallDisplay.pm` fehlt |
| Selbsttest: Das Display antwortet nicht | Zeile `test_report` in der `readingList` fehlt oder `remote_test` ist aus |

Geräte aus einer Datei, die mit `include` gelesen wurde, schreibt FHEM beim Speichern nicht in die `fhem.cfg`. Das Demohaus gehört deshalb in ein Test-FHEM. `delete room=WallDisplay_Example` entfernt es wieder.

## Anderes Board

1. Eine Datei in `firmware/boards` kopieren und Chip, Anschlüsse, Display (id `lcd`), Touch (id `touch`) und Beleuchtung (Lampe mit der id `backlight` und `gamma_correct: 1`) anpassen. Eine Taste sollte das Skript `enter_setup` aufrufen, sonst öffnet sich die Einrichtung nur beim ersten Start. Bei `substitutions` steht unter `board` der Name der Datei, damit `set Panel ota` die passende Firmware findet.
2. In `my-house.yaml` diese Datei bei `board:` eintragen.
3. Die Seiten passen sich der Größe des Displays selbst an. Die Board-Datei braucht nur `zoom` für Schrift und Tasten: der kleinere Wert aus Breite / 172 und Höhe / 320, in Schritten von 0,1, zum Beispiel 1,5 für 320 x 480. Displays kleiner als 172 x 320 werden nicht unterstützt.

Über Dateien für weitere Boards freue ich mich, bitte mit einem Foto und ohne eigene Zugangsdaten.
