// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Colours of the pages, for parts/rooms.h (LVGL) and parts/lite.h (ESP8266). Every colour is named after its job.
// dark is always there. Further themes are files in themes/, and themes.yaml says which of them get into the firmware.
// FHEM chooses a theme and can change single colours, see docs/en/protocol.md. Not coloured by a theme: the QR code of the
// guest Wi-Fi (phones read it best in black on white), the setup pages, the red test frame and the colours of lamps.
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "esphome/core/log.h"
#include "esphome/components/json/json_util.h"

namespace themes {

// A theme only has to name what differs from these values, which are the theme dark
struct Theme {
  const char *name = "dark";
  uint32_t background = 0x000000, text = 0xFFFFFF;
  uint32_t dim = 0x909090;                                    // less important texts, old values
#ifdef USE_ESP8266
  uint32_t key = 0x48484F;                                    // only 256 colours there, 0x333333 would become olive
#else
  uint32_t key = 0x333333;
#endif
  uint32_t key_text = 0xFFFFFF;
  uint32_t lamp = 0xFFC04D, lamp_text = 0x000000;             // key of a lamp that is on
  uint32_t on = 0x1B7F3A, on_text = 0xFFFFFF;                 // key of another device that is on
  uint32_t nav = 0x1E3A5F, nav_text = 0xFFFFFF;               // to another page
  uint32_t accent = 0xFFC04D;                                 // open doors, symbols of what is on
  uint32_t good = 0x5BD37A, bad = 0xFF7060;                   // status page
};
typedef uint32_t Theme::*Role;
static constexpr Role BACKGROUND = &Theme::background, TEXT = &Theme::text, DIM = &Theme::dim, KEY = &Theme::key, KEY_TEXT = &Theme::key_text,
                      LAMP = &Theme::lamp, LAMP_TEXT = &Theme::lamp_text, ON = &Theme::on, ON_TEXT = &Theme::on_text, NAV = &Theme::nav,
                      NAV_TEXT = &Theme::nav_text, ACCENT = &Theme::accent, GOOD = &Theme::good, BAD = &Theme::bad;
struct RoleName { const char *name; Role role; };
static constexpr RoleName ROLES[] = {{"background", BACKGROUND}, {"text", TEXT}, {"dim", DIM}, {"key", KEY}, {"key_text", KEY_TEXT}, {"lamp", LAMP},
                                     {"lamp_text", LAMP_TEXT}, {"on", ON}, {"on_text", ON_TEXT}, {"nav", NAV}, {"nav_text", NAV_TEXT}, {"accent", ACCENT},
                                     {"good", GOOD}, {"bad", BAD}};

static const Theme DARK;
static std::vector<const Theme *> list{&DARK};
static Theme now;
static void add(const Theme &t) { list.push_back(&t); }       // t must stay in memory: static const
static uint32_t color(Role r) { return now.*r; }

static std::string names() {
  std::string s;
  for (auto *t : list) s += (s.empty() ? "" : ",") + std::string(t->name);
  return s;
}

// {"name":"light","colors":{"lamp":"#FF8800"}}. An unknown theme becomes dark, wrong colours are left out. False: no JSON, nothing changed
static bool read(const std::string &text) {
  JsonDocument doc = esphome::json::parse_json(text);
  JsonObject x = doc.as<JsonObject>();
  if (x.isNull()) return false;
  const char *name = x["name"] | "dark";
  now = DARK;
  bool found = false;
  for (auto *t : list) if (!strcmp(t->name, name)) { now = *t; found = true; }
  if (!found) ESP_LOGW("themes", "Theme %s is not in this firmware", name);
  for (JsonPair p : x["colors"].as<JsonObject>()) {
    const char *v = p.value() | "";
    if (v[0] != '#' || strlen(v) != 7 || strspn(v + 1, "0123456789abcdefABCDEF") != 6) continue;
    for (auto &r : ROLES) if (!strcmp(r.name, p.key().c_str())) now.*r.role = strtoul(v + 1, nullptr, 16);
  }
  return true;
}

}  // namespace themes
