#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Sets up the wall display over the USB cable, in a terminal and without a browser (also over SSH).

  python3 usb_setup.py            ask for Wi-Fi and FHEM
  python3 usb_setup.py --all      ask for everything, also guest Wi-Fi, time zone and MQTT names
  python3 usb_setup.py --file F   take settings from a file, one name=value per line, e.g. guest_ssid=MyGuests
  python3 usb_setup.py --status   only show what is set up and whether it is connected
  python3 usb_setup.py --erase    erase all settings

Needs pyserial (pip install pyserial, already there with ESPHome or esptool) and firmware 0.7.0 or newer.
Passwords are never shown and never read from the command line."""
import argparse
import getpass
import json
import locale
import os
import sys
import time
import urllib.parse

import serial
from serial.tools import list_ports

try:
    import readline  # noqa: F401  lets the backspace key work in lines that wrap
except ImportError:
    pass

GERMAN = (os.environ.get("LC_ALL") or os.environ.get("LC_MESSAGES") or os.environ.get("LANG") or locale.getlocale()[0] or "").startswith("de")
MAIN = ("ssid", "wifi_pw", "host", "port", "user", "mqtt_pw")
MORE = (   # asked with --all, each group can be skipped
    ("MQTT-Kennung und Topics", "MQTT client id and topics", ("client", "prefix")),
    ("Sprache, Zeitzone und Namen", "Language, time zone and names", ("lang", "tz", "home", "source")),
    ("Gäste-WLAN", "Guest Wi-Fi", ("guest_ssid", "guest_pw", "guest_min")),
    ("Passwörter für Updates und Bildschirmfotos", "Passwords for updates and screenshots", ("ota_pw", "test_pw")),
)
FIELDS = {
    "ssid": ("WLAN-Name (2,4 GHz)", "Wi-Fi name (2.4 GHz)"), "wifi_pw": ("WLAN-Passwort", "Wi-Fi password"),
    "host": ("Adresse von FHEM", "Address of FHEM"), "port": ("MQTT-Port", "MQTT port"),
    "user": ("MQTT-Benutzer", "MQTT user"), "mqtt_pw": ("MQTT-Passwort", "MQTT password"),
    "lang": ("Sprache (de oder en)", "Language (de or en)"), "tz": ("Zeitzone in POSIX-Form", "Time zone in POSIX form"),
    "guest_ssid": ("Name des Gäste-WLANs", "Name of the guest Wi-Fi"), "guest_pw": ("Passwort des Gäste-WLANs", "Password of the guest Wi-Fi"),
    "guest_min": ("Monatswechsel, Minuten nach Mitternacht", "Change of month, minutes after midnight"),
    "client": ("MQTT-Kennung", "MQTT client id"), "prefix": ("Anfang der MQTT-Topics", "Start of the MQTT topics"),
    "home": ("Name der Hausautomatisierung", "Name of the home automation"), "source": ("Quelle der Wetterdaten", "Source of the weather data"),
    "ota_pw": ("Passwort für Updates über WLAN, ab 8 Zeichen", "Password for updates over Wi-Fi, from 8 characters"),
    "test_pw": ("Passwort für Bildschirmfotos, ab 16 Zeichen", "Password for screenshots, from 16 characters"),
}

saved = False


def t(de, en):
    return de if GERMAN else en


USB = (0x303A, 0x10C4, 0x1A86, 0x0403)   # Espressif itself, or the USB chip on the board: CP210x, CH340, FTDI


class Display:
    def __init__(self, port):
        self.wanted, self.port = port, None
        self.open()

    def open(self):
        end = time.time() + 10
        while True:
            names = [self.wanted] if self.wanted else [p.device for p in list_ports.comports() if p.vid in USB]
            if len(names) > 1:
                sys.exit(t("Mehrere Boards gefunden, bitte mit --port eines wählen: ", "Several boards found, choose one with --port: ") + ", ".join(names))
            try:
                if names:
                    p = serial.Serial()
                    p.port, p.baudrate, p.timeout, p.write_timeout, p.dtr, p.rts = names[0], 115200, 0.2, 5, False, False
                    p.open()
                    self.port = p
                    return
            except (OSError, serial.SerialException) as e:
                error = str(e)
            else:
                error = t("Kein Board am USB gefunden.", "No board found on USB.")
            if time.time() > end:
                sys.exit(error)
            time.sleep(0.5)

    def command(self, line, seconds):
        """Answer of the display or None"""
        try:
            data = ("\n" + line + "\n").encode()
            for i in range(0, len(data), 64):
                self.port.write(data[i:i + 64])
                time.sleep(0.025)
            buffer, end = b"", time.time() + seconds
            while time.time() < end:
                buffer += self.port.read(4096)
                for one in buffer.split(b"\n")[:-1]:
                    if one.startswith(b"@@SETUP "):
                        return one[8:].strip().decode("utf-8", "replace")
        except (OSError, serial.SerialException):   # restarted
            self.port.close()
            time.sleep(0.5)
            self.open()
        return None

    def values(self, seconds, good):
        end = time.time() + seconds
        while time.time() < end:
            try:
                j = json.loads(self.command("setup values", 2) or "")
                if good(j):
                    return j
            except ValueError:
                pass
            time.sleep(0.5)
        return None


def show(j):
    print(t("Firmware ", "Firmware ") + j["version"])
    if j["setup"]:
        print(t("Noch nicht eingerichtet, oder die Einrichtung ist offen.", "Not set up yet, or the setup is open."))
        return
    print((t("WLAN verbunden, Adresse ", "Wi-Fi connected, address ") + j["ip"]) if j["wifi"] else t("WLAN nicht verbunden", "Wi-Fi not connected"))
    server = f'{j["values"]["host"]}:{j["values"]["port"]}'
    print((t("MQTT verbunden mit FHEM, ", "MQTT connected to FHEM, ") if j["mqtt"] else t("MQTT nicht verbunden mit FHEM, ", "MQTT not connected to FHEM, ")) + server)
    print(t("MQTT-Kennung ", "MQTT client id ") + j["values"]["client"] + t(", Topics ", ", topics ") + j["values"]["prefix"] + "/...")


def ask(names, j, changes):
    if "ssid" in names and j["networks"]:
        print(t("Gefundene WLANs, Nummer oder Name eingeben:", "Networks found, enter number or name:"))
        for i, name in enumerate(j["networks"], 1):
            print(f"  {i}  {name}")
    for n in names:
        old, label = j["values"][n], FIELDS[n][0 if GERMAN else 1]
        if isinstance(old, bool):
            hint = t(" [gespeichert, leer = behalten, - = löschen]", " [saved, empty = keep, - = delete]") if old else t(" [leer = keins]", " [empty = none]")
            new = getpass.getpass(label + hint + ": ")
            if new == "-":
                changes.pop(n, None)
                changes[n + "_del"] = "1"
            elif new:
                changes.pop(n + "_del", None)
                changes[n] = new
        else:
            new = input(f"{label} [{changes.get(n, old)}]: ").strip()
            if n == "ssid" and new and j["networks"] and new not in j["networks"]:
                if new.isdigit() and 1 <= int(new) <= len(j["networks"]):
                    new = j["networks"][int(new) - 1]
                    print("  " + new)
                else:
                    print(t("  Dieses WLAN wurde nicht gefunden. Bitte die Schreibweise prüfen.", "  This network was not found. Please check the spelling."))
                    again = input(f"{label} [{new}]: ").strip()
                    new = j["networks"][int(again) - 1] if again.isdigit() and 1 <= int(again) <= len(j["networks"]) else again or new
            if new:
                changes[n] = "" if new == "-" else new


def read_file(name):
    given = {}
    with open(name, encoding="utf-8") as f:
        for line in f:
            key, sign, value = line.strip().partition("=")
            if not key or key.startswith("#"):
                continue
            if not sign or key not in FIELDS:
                sys.exit(t("Unbekannte Angabe in der Datei, erlaubt sind: ", "Unknown entry in the file, allowed are: ") + ", ".join(FIELDS))
            given[key] = value
    return given


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--port")
    a.add_argument("--all", action="store_true")
    a.add_argument("--file")
    a.add_argument("--status", action="store_true")
    a.add_argument("--erase", action="store_true")
    a = a.parse_args()
    given = read_file(a.file) if a.file else {}
    print(t("Verbinde, das Display startet dabei neu ...", "Connecting, this restarts the display ..."))
    d = Display(a.port)
    j = d.values(25, lambda j: j["ready"])
    if not j:
        sys.exit(t("Keine Antwort. Das Display braucht die Firmware ab 0.7.0.", "No answer. The display needs firmware 0.7.0 or newer."))
    if a.status:
        if not j["setup"]:
            j = d.values(25, lambda j: j["wifi"] and j["mqtt"]) or d.values(5, lambda j: True) or j
        show(j)
        return
    if a.erase:
        if input(t("Wirklich alle Einstellungen löschen? (ja/nein) ", "Really erase all settings? (yes/no) ")).strip() not in ("ja", "yes"):
            return
        ok = d.command("setup erase", 6) == "ok"
        sys.exit(0 if ok and not print(t("Gelöscht, das Display startet neu.", "Erased, the display restarts.")) else t("Löschen fehlgeschlagen.", "Erasing failed."))
    if given:
        print(t("Aus der Datei: ", "From the file: ") + ", ".join(FIELDS[n][0 if GERMAN else 1] for n in given))
    else:
        print(t("Leer lassen behält den Wert in Klammern, - löscht ihn.", "Leave empty to keep the value in brackets, - deletes it."))
    names, changes, groups = [] if given else list(MAIN), dict(given), MORE if a.all else ()
    while True:
        ask(names, j, changes)
        for de, en, fields in groups:
            if input(t(de, en) + t(" ändern? (Enter = nein, j = ja) ", ": change? (Enter = no, y = yes) ")).strip().lower()[:1] in ("j", "y"):
                ask(fields, j, changes)
        groups = ()
        now = {n: changes.get(n, j["values"][n]) for n in ("ssid", "host", "port", "user")}
        print(t("WLAN: {ssid}   FHEM: {host}   Port: {port}   Benutzer: {user}", "Wi-Fi: {ssid}   FHEM: {host}   Port: {port}   User: {user}").format(**now))
        if input(t("Speichern? (Enter = ja, n = noch einmal eingeben) ", "Save? (Enter = yes, n = enter again) ")).strip().lower().startswith("n"):
            names, groups = list(MAIN), MORE if a.all else ()
            continue
        form = urllib.parse.urlencode(changes)
        for _ in range(4):   # again if something got lost on the way
            r = d.command(f"setup save {len(form)} {form}", 3)
            if r not in (None, "length"):
                break
        if r in ("ok", "restarting"):
            break
        if r in FIELDS:
            print(t("Bitte prüfen: ", "Please check: ") + FIELDS[r][0 if GERMAN else 1])
            names = [r]
        else:
            sys.exit(t("Speichern fehlgeschlagen, bitte noch einmal versuchen: ", "Saving failed, please try again: ") + (r or t("keine Antwort", "no answer")))
    global saved
    saved = True
    print(t("Gespeichert, das Display startet neu und verbindet sich. Das dauert meist 10 Sekunden, bei falschem WLAN-Passwort gut 2 Minuten ...",
            "Saved, the display restarts and connects. This usually takes 10 seconds, with a wrong Wi-Fi password a bit over 2 minutes ..."))
    time.sleep(4)
    # The display opens the setup again if it does not reach the Wi-Fi within two minutes
    j = d.values(150, lambda j: j["setup"] or j["wifi"])
    if j and j["wifi"] and not j["mqtt"]:
        j = d.values(20, lambda j: j["mqtt"]) or j
    if not j:
        sys.exit(t("Keine Antwort nach dem Neustart, bitte am Display nachsehen.", "No answer after the restart, please look at the display."))
    if j["setup"]:
        sys.exit(t("WLAN nicht erreicht. Bitte Name und Passwort prüfen und das Programm neu starten.", "Wi-Fi not reached. Please check name and password and start again."))
    show(j)
    if not j["mqtt"]:
        sys.exit(t("Bitte Adresse, Port, Benutzer und Passwort von FHEM prüfen.", "Please check address, port, user and password of FHEM."))


if __name__ == "__main__":
    try:
        main()
    except (KeyboardInterrupt, EOFError):
        sys.exit("\n" + (t("Abgebrochen, die Eingaben sind aber schon gespeichert.", "Cancelled, but the settings are already saved.") if saved else t("Abgebrochen, nichts gespeichert.", "Cancelled, nothing saved.")))
