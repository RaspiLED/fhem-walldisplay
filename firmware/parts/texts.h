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
  T_ROOMS, T_BACK, T_MORE, T_LIGHT, T_SHUTTERS, T_CLIMATE, T_WAIT_PLAN, T_MONITOR, T_NO_VALUES,
  T_ROOM_TEMP, T_MODE, T_FAN, T_AUTO, T_COOL, T_HEAT, T_DRY, T_FAN_ONLY, T_FAN_AUTO,
  T_WIFI, T_CONNECTED, T_DISCONNECTED, T_NO_ANSWER, T_PLAN, T_NONE, T_DEVICES, T_REJECTED,
  T_ROOMS_N, T_GUEST, T_WAIT_TIME, T_EXPIRED, T_VALID_UNTIL, T_COUNT
};

static const char *const TEXTS[T_COUNT][2] = {
    {"an", "on"}, {"aus", "off"}, {"offline", "offline"}, {"fährt auf", "opening"}, {"fährt zu", "closing"},
    {"ca. ", "approx. "}, {"offen", "open"}, {"zu", "closed"}, {"Bewegung", "motion"}, {"ruhig", "no motion"}, {"fährt", "moving"}, {"unbekannt", "unknown"},
    {"Räume", "Rooms"}, {"Zurück", "Back"}, {"Weiter", "More"}, {"Licht", "Lights"}, {"Rollladen", "Shutters"},
    {"Klima", "Climate"}, {"Warte auf Plan", "Waiting for plan"}, {"Überblick", "Overview"}, {"Keine Werte", "No values"},
    {"Raum", "Room"}, {"Modus", "Mode"}, {"Lüfter", "Fan"}, {"Auto", "Auto"}, {"Kühlen", "Cool"}, {"Heizen", "Heat"},
    {"Trocknen", "Dry"}, {"Lüften", "Fan"}, {"auto", "auto"},
    {"WLAN", "Wi-Fi"}, {"verbunden", "connected"}, {"getrennt", "disconnected"}, {"keine Antwort", "no answer"},
    {"Plan", "Plan"}, {"keiner", "none"}, {"Geräte", "devices"}, {"Plan abgelehnt", "Plan rejected"},
    {"Räume", "rooms"}, {"Gäste-WLAN", "Guest Wi-Fi"}, {"Warte auf Uhrzeit", "Waiting for time"}, {"Kalender abgelaufen", "Calendar expired"},
    {"gültig bis", "valid until"},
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
// weekday 0 = Sunday, month 1..12
static std::string date(int weekday, int day, int month) {
  return std::string(WEEKDAY[weekday % 7][lang]) + ", " + std::to_string(day) + (lang == DE ? ". " : " ") + MONTH[(month + 11) % 12][lang];
}
static std::string short_date(int year, int month, int day) {
  char b[32]; snprintf(b, sizeof(b), lang == DE ? "%02d.%02d.%04d" : "%02d/%02d/%04d", day, month, year);
  return b;
}

}  // namespace rooms
