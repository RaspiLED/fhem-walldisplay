// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// All fixed texts of the display in German and English.
#include <cmath>
#include <cstdio>
#include <string>

namespace rooms {

enum Lang { DE = 0, EN = 1 };
#ifndef ROOMS_DEFAULT_LANG
#define ROOMS_DEFAULT_LANG DE
#endif
static int lang = ROOMS_DEFAULT_LANG;

enum Text {
  T_ON, T_OFF, T_OFFLINE, T_OPENING, T_CLOSING, T_ABOUT, T_OPEN, T_CLOSED, T_MOTION, T_STILL, T_MOVING, T_UNKNOWN,
  T_ROOMS, T_FLOORS, T_BACK, T_MORE, T_LIGHT, T_SHUTTERS, T_CLIMATE, T_MONITOR, T_NO_VALUES,
  T_ROOM_TEMP, T_MODE, T_FAN, T_AUTO, T_COOL, T_HEAT, T_DRY, T_FAN_ONLY, T_FAN_AUTO,
  T_WIFI, T_CONNECTED, T_DISCONNECTED, T_NO_ANSWER, T_PLAN, T_NONE, T_DEVICES, T_REJECTED,
  T_ROOMS_N, T_GUEST, T_WAIT_TIME, T_EXPIRED, T_VALID_UNTIL, T_WAIT_FOR,
  T_LIGHTS_N, T_LIGHTS_OFF, T_LIGHT_ON, T_LIGHTS_ON, T_DEVICES_N, T_DEVICES_OFF, T_DEVICE_ON, T_DEVICES_ON,
  T_SHUTTERS_N, T_SHUTTERS_CLOSED, T_SHUTTER_OPEN, T_SHUTTERS_OPEN, T_CLIMATE_OFF, T_CLIMATE_ON, T_CLIMATES_ON, T_HOUSE,
  T_WHITE, T_COLOR, T_BRIGHTNESS, T_TONE, T_HUE, T_SATURATION, T_SAVE_HERE, T_YES, T_NO,
  T_SLEEP, T_WAKE, T_COUNT
};

static const char *const TEXTS[T_COUNT][2] = {
    {"an", "on"}, {"aus", "off"}, {"offline", "offline"}, {"fährt auf", "opening"}, {"fährt zu", "closing"},
    {"ca. ", "approx. "}, {"offen", "open"}, {"zu", "closed"}, {"Bewegung", "motion"}, {"ruhig", "no motion"}, {"fährt", "moving"}, {"unbekannt", "unknown"},
    {"Räume", "Rooms"}, {"Etagen", "Floors"}, {"Zurück", "Back"}, {"Weiter", "More"}, {"Licht", "Lights"}, {"Rollladen", "Shutters"},
    {"Klima", "Climate"}, {"Überblick", "Overview"}, {"Keine Werte", "No values"},
    {"Raum", "Room"}, {"Modus", "Mode"}, {"Lüfter", "Fan"}, {"Auto", "Auto"}, {"Kühlen", "Cool"}, {"Heizen", "Heat"},
    {"Trocknen", "Dry"}, {"Lüften", "Fan"}, {"auto", "auto"},
    {"WLAN", "Wi-Fi"}, {"verbunden", "connected"}, {"getrennt", "disconnected"}, {"keine Antwort", "no answer"},
    {"Plan", "Plan"}, {"keiner", "none"}, {"Geräte", "devices"}, {"Plan abgelehnt", "Plan rejected"},
    {"Räume", "rooms"}, {"Gäste-WLAN", "Guest Wi-Fi"}, {"Warte auf Uhrzeit", "Waiting for time"}, {"Kalender abgelaufen", "Calendar expired"},
    {"gültig bis", "valid until"}, {"Warte auf", "Waiting for"},
    // Home page. The number stands in front of the texts for more than one
    {"Lichter", "Lights"}, {"Lichter aus", "Lights off"}, {"1 Licht an", "1 light on"}, {"Lichter an", "lights on"},
    {"Geräte", "Devices"}, {"Geräte aus", "Devices off"}, {"1 Gerät an", "1 device on"}, {"Geräte an", "devices on"},
    {"Rollläden", "Shutters"}, {"Rollläden zu", "Shutters closed"}, {"1 Rollladen offen", "1 shutter open"}, {"Rollläden offen", "shutters open"},
    {"Klima aus", "Climate off"}, {"Klima an", "Climate on"}, {"Klimageräte an", "AC units on"}, {"Haus", "House"},
    // Page of a lamp
    {"Weiß", "White"}, {"Farbe", "Color"}, {"Helligkeit", "Brightness"}, {"Weißton", "White tone"}, {"Farbton", "Hue"}, {"Sättigung", "Saturation"},
    {"Hier speichern?", "Save here?"}, {"Ja", "Yes"}, {"Nein", "No"}, {"Einschlafen", "Fall asleep"}, {"Aufwachen", "Wake up"},
};
static const char *const WEEKDAY[7][2] = {{"So", "Sun"}, {"Mo", "Mon"}, {"Di", "Tue"}, {"Mi", "Wed"}, {"Do", "Thu"}, {"Fr", "Fri"}, {"Sa", "Sat"}};
static const char *const MONTH[12][2] = {
    {"Januar", "January"}, {"Februar", "February"}, {"März", "March"}, {"April", "April"}, {"Mai", "May"}, {"Juni", "June"},
    {"Juli", "July"}, {"August", "August"}, {"September", "September"}, {"Oktober", "October"}, {"November", "November"}, {"Dezember", "December"}};

static const char *text(Text t) { return TEXTS[t][lang]; }

// 21.5 -> "21,5" or "21.5"
static std::string number(float v, int digits) {
  char b[24]; snprintf(b, sizeof(b), "%.*f", digits, v);
  std::string s = b;
  if (lang == DE) for (char &c : s) if (c == '.') c = ',';
  return s;
}
static std::string percent(int p) { return std::to_string(p) + (lang == DE ? " %" : "%"); }
// Second lines on the keys of the routines. left: minutes while it runs, otherwise -1. on: 0 off, 1 on, 2 running
static std::string sleep_text(int minutes, int left) {
  std::string m = std::to_string(left >= 0 ? left : minutes) + " min";
  return left >= 0 ? (lang == DE ? "noch " + m : m + " left") : (lang == DE ? "aus in " : "off in ") + m;
}
static std::string wake_text(const std::string &at, int on) {
  if (on == 2) return lang == DE ? "läuft" : "running";
  return on == 1 ? at : (at.empty() ? "" : at + ": ") + text(T_OFF);
}
// weekday 0 = Sunday, month 1..12
static std::string date(int weekday, int day, int month) {
  return std::string(WEEKDAY[weekday % 7][lang]) + ", " + std::to_string(day) + (lang == DE ? ". " : " ") + MONTH[(month + 11) % 12][lang];
}
static std::string short_date(int year, int month, int day) {
  char b[32]; snprintf(b, sizeof(b), lang == DE ? "%02d.%02d.%04d" : "%02d/%02d/%04d", day, month, year);
  return b;
}

}  // namespace rooms
