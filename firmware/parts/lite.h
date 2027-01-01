// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Slim version of the room pages for chips without enough memory for LVGL (ESP8266). Speaks the same protocol as parts/rooms.h,
// see docs/en/protocol.md. There are no widgets: page() goes through everything on the screen, once to draw it and once to
// find the key under a finger. Names lie in one common text, so a plan needs only a few kilobytes.
#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "esphome/components/display/display.h"
#include "esphome/components/json/json_util.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "texts.h"
#include "themes.h"
#include "lamp.h"

namespace lite {
using namespace rooms;   // only the texts and colors
using esphome::Color;
using esphome::display::BaseFont;
using esphome::display::Display;
using esphome::display::TextAlign;

static const char *const LOG = "lite";
static const char *const FIRMWARE = "0.17.0";   // the same as in rooms.h
static const char *board = "";
static const int VERSION = 3, MAX_FLOORS = 10, MAX_ROOMS = 24, MAX_PER_ROOM = 16, MAX_ELEMENTS = 128, MAX_BYTES = 2048, MIN_BLOCK = 2500;
static const uint32_t PENDING_MS = 30000, COLLECT_MS = 1200, ALIVE_MS = 150000, HOLD_MS = 600;
static const int W = 240, H = 320;

enum Type : uint8_t { LIGHT, SWITCH, GUARDED, SHUTTER, SHUTTER_EST, CLIMATE, CONTACT, MOTION, POWER, N_TYPES };
static const char *const TYPE_NAMES[] = {"light", "switch", "guarded_switch", "shutter", "shutter_estimated", "climate", "contact", "motion", "power"};
static const char *const MODES[] = {"auto", "cool", "heat", "dry", "fan"};

// ---------- Plan and states ----------
typedef uint16_t Ref;   // place in the pool
// All texts of the plan in blocks that are never copied again. Growing one large text would need both sizes at the same time
struct Pool {
  static const int BLOCK = 512, MOST = 128;
  std::vector<std::unique_ptr<char[]>> blocks; int used = BLOCK;
  const char *get(Ref r) const { return blocks[r / BLOCK].get() + r % BLOCK; }
  Ref keep(const std::string &s) {   // at most 100 bytes, checked when reading
    int n = s.size() + 1;
    if (used + n > BLOCK) { blocks.emplace_back(new char[BLOCK]); used = 0; }
    Ref r = (blocks.size() - 1) * BLOCK + used;
    memcpy(blocks.back().get() + used, s.c_str(), n); used += n;
    return r;
  }
};
struct Element {
  Ref name, field, device;
  uint8_t room, type; int8_t climate = -1; bool lamp = false;
  int8_t colored = -1;   // place in plan.lamps
  int8_t on = -1;        // -1 unknown, 0 off/closed, 1 on/open, 2 offline, 3 moving
  int8_t pct = -1;
  char move = '?';       // shutters: 'X' offline, 'o' opening, 'c' closing, '-' standing
  float value = NAN;     // room temperature or watts
  int32_t max_age = 0; uint32_t ts = 0;
};
struct Climate {   // temperatures in tenths. want_: chosen here but not confirmed yet
  int16_t min = 180, max = 300, step = 5, target = -1, want_target = -1;
  int8_t mode = -1, fan = -1, want_on = -1, want_mode = -1, want_fan = -1;
  bool unsent = false; uint32_t since = 0;
  std::vector<uint8_t> modes; std::vector<Ref> fans;
  void forget() { want_target = want_on = want_mode = want_fan = -1; unsent = false; }
  bool wanted() const { return want_target >= 0 || want_on >= 0 || want_mode >= 0 || want_fan >= 0; }
};
struct Lamp {   // can do white (max > 0), colors or both. Without colors of its own it uses those of the plan
  int16_t min = 0, max = 0, ct = -1; bool color = false; int8_t effect = -1; int32_t rgb = -1;   // ct, rgb and effect: what shines now, -1 unknown
  std::vector<uint16_t> whites; std::vector<uint32_t> colors; std::vector<Ref> effects;
  int16_t sleep = 0, left = -1; bool wake = false; int8_t wake_on = 0; char wake_at[12] = "";   // routines: minutes of the sleep light (0 = none), minutes left, wake-up light
  bool has(int mode) const { return mode == WHITE_MODE ? max > 0 : mode == COLOR_MODE ? color : mode == EFFECT_MODE ? !effects.empty() : sleep > 0; }
  bool symbols() const { return !effects.empty() || sleep; }
};
struct Floor { Ref id, name; };
struct Room { Ref id, name; int8_t floor; bool here; };
struct Plan {
  std::string rev; Pool pool; int8_t monitor = -1; int dim_after = 0, dim_to = 0; bool complete = false;
  std::vector<Floor> floors; std::vector<Room> rooms; std::deque<Element> elements; std::vector<Climate> climates;
  std::vector<Lamp> lamps; std::vector<uint32_t> colors; bool sliders = false;
};
static Plan plan;
static const char *str(Ref r) { return plan.pool.get(r); }
static Ref keep(const std::string &s) { return plan.pool.keep(s); }

static std::string home_name, prefix, problem, weather, ip;
static float outdoor = NAN;
static bool got_state = false, wifi_ok = false, info_due = false, dirty = true;
static int rssi = 0;
static uint32_t last_alive = 0, incoming_since = 0;
static int attempts = 0;
static int64_t now_ts = 0;
static int now_hour, now_minute, now_weekday, now_day, now_month;
static std::function<bool(const std::string &, const std::string &)> publish;   // topic and text
static std::function<bool()> mqtt_connected;
static std::function<void(int)> backlight;   // percent, -1 = as before
static std::function<uint32_t()> memory = []() { return 1000000u; };   // largest free block
static bool can_dim = true;   // false: the backlight is not connected to a pin and always on
static std::function<void()> calibrate;      // sets up the touch again

static bool is_shutter(int t) { return t == SHUTTER || t == SHUTTER_EST; }
static bool is_readonly(int t) { return t >= CONTACT; }
static bool stale(const Element &x) { return x.max_age > 0 && now_ts > 0 && x.ts > 0 && now_ts - x.ts > x.max_age; }
static void request(const char *what) { publish(prefix + "/hello", what); }

// ---------- Commands: always a JSON list, here with one entry ----------
static void send(const Element &x, const std::string &fields) {
  publish(prefix + "/command", std::string("[{\"device\":\"") + str(x.device) + "\"," + fields + "}]");
}
static void send_set(const Element &x, const char *v) { send(x, std::string("\"set\":\"") + v + "\""); }
static void send_pct(const Element &x, int p) { send(x, "\"pct\":" + std::to_string(p)); }
static void send_collected(const Element &x) {
  Climate &c = plan.climates[x.climate]; std::string f;
  auto add = [&f](const std::string &s) { f += (f.empty() ? "" : ",") + s; };
  if (c.want_mode >= 0) add(std::string("\"mode\":\"") + MODES[c.want_mode] + "\"");
  if (c.want_target >= 0) add("\"target\":" + std::to_string(c.want_target / 10) + "." + std::to_string(c.want_target % 10));
  if (c.want_fan >= 0) add(std::string("\"fan\":\"") + str(c.fans[c.want_fan]) + "\"");
  c.unsent = false; c.since = esphome::millis();
  if (!f.empty()) send(x, f);
}

// ---------- What is on the screen ----------
enum Tab { HOME, ROOMS, WATCH, STATUS };
enum Action : uint8_t { A_NONE, A_TAB, A_FLOOR, A_ROOM, A_BACK, A_PAGE, A_LAMP, A_LAMP_MODE, A_VIEW, A_MORE, A_NO, A_UP, A_MIDDLE, A_DOWN, A_WIDE, A_MINUS, A_PLUS, A_MODE, A_FAN, A_POWER, A_COLOR, A_WHITE, A_EFFECT, A_ROUTINE, A_YES, A_SLIDE };
static int tab = HOME, floor_ = -1, room = -1, page_nr = 0;   // floor_ -1: list of floors, room -1: list of rooms
// Page of a lamp with colors. e: the element, sliding: the slider under the finger
enum { S_BRIGHT, S_HUE, S_SAT, S_TONE };
struct LampPage { int e = -1, mode = COLOR_MODE, hue = 30, sat = 100, kelvin = 2700, bright = 50, sliding = -1, slot = -1, page = 0; bool sliders = false; uint32_t until = 0; std::string save, again; Grip grip; };
static LampPage shown;
static uint32_t lamp_color(const Lamp &l) { return l.ct > 0 ? of_white(l.ct) : l.rgb >= 0 ? (uint32_t) l.rgb : l.color || l.max || !l.effects.empty() ? NO_COLOR : of_white(2700); }   // the last: a lamp that only knows brightness
static const std::vector<uint32_t> &lamp_colors(const Lamp &l) { return l.colors.empty() ? plan.colors : l.colors; }
struct Fonts { BaseFont *text, *title, *clock, *big, *weather, *symbols, *keys; };
static Fonts fonts;

using namespace themes;   // the roles of the colours
static const int NAV = 280, TOP = 40, ROW = 60, LAMP_ROW = 80;   // key bar at the bottom, first line below the title, height of an element

struct Finger { int x, y; };
// it: draw. finger: find the key below it
struct Pass {
  Display *it; const Finger *finger;
  Action action = A_NONE; int arg = 0; const Finger *pressed = nullptr;

  void text(int x, int y, BaseFont *f, Role c, const std::string &t, TextAlign a = TextAlign::TOP_LEFT) { if (it) it->print(x, y, f, Color(color(c)), a, t.c_str()); }
  static bool inside(const Finger *p, int x, int y, int w, int h) { return p && p->x >= x && p->x < x + w && p->y >= y && p->y < y + h; }
  void key(int x, int y, int w, int h, Role paper, BaseFont *f, const std::string &t, Action a, int n, Role ink = KEY_TEXT) {
    if (inside(finger, x, y, w, h)) { action = a; arg = n; }
    if (!it) return;
    if (inside(pressed, x, y, w, h)) { paper = TEXT; ink = BACKGROUND; }
    it->filled_rectangle(x, y, w, h, Color(color(paper)));
    it->print(x + w / 2, y + h / 2, f, Color(color(ink)), TextAlign::CENTER, t.c_str());
  }
  // In the color of a lamp, never in one of the display itself
  void lamp_key(int x, int y, int w, int h, uint32_t c, BaseFont *f, const std::string &t, Action a, int n) {
    bool down = inside(pressed, x, y, w, h);
    key(x, y, w, h, KEY, f, "", a, n);
    if (!it || down) return;
    it->filled_rectangle(x, y, w, h, Color(c));
    it->print(x + w / 2, y + h / 2, f, Color(0), TextAlign::CENTER, t.c_str());
  }
  int width(const std::string &t, BaseFont *f) { int x, y, w, h; it->get_text_bounds(0, 0, t.c_str(), f, TextAlign::TOP_LEFT, &x, &y, &w, &h); return w; }
  // If it is too wide, the name is shortened, never the state
  std::string fit(std::string name, const std::string &state, int room_for) {
    if (!it || width(name + state, fonts.text) <= room_for) return name + state;
    do { while (!name.empty() && (name.back() & 0xC0) == 0x80) name.pop_back(); if (!name.empty()) name.pop_back(); }
    while (!name.empty() && width(name + "…" + state, fonts.text) > room_for);
    return name + "…" + state;
  }
};

static std::string state_text(const Element &x) {
  if (x.type == POWER) return std::isnan(x.value) ? "?" : number(x.value, x.value < 100 ? 1 : 0) + " W";
  if (is_shutter(x.type)) {
    if (x.move == 'X') return text(T_OFFLINE);
    if (x.move == 'o') return text(T_OPENING);
    if (x.move == 'c') return text(T_CLOSING);
    return x.pct < 0 ? "?" : (x.type == SHUTTER_EST ? text(T_ABOUT) : "") + percent(x.pct);
  }
  if (x.on < 0) return is_readonly(x.type) ? text(T_UNKNOWN) : "?";
  if (x.on == 2) return text(T_OFFLINE);
  if (x.on == 3) return text(T_MOVING);
  if (x.type == CONTACT) return text(x.on ? T_OPEN : T_CLOSED);
  if (x.type == MOTION) return text(x.on ? T_MOTION : T_STILL);
  if (x.type == LIGHT && x.on && x.pct > 0) return percent(x.pct);
  return text(x.on ? T_ON : T_OFF);
}

static const char *icon_of(const std::string &w) {
  static const char *const I[][2] = {{"sunny", "\uE81A"}, {"clear_night", "\uF159"}, {"partly_cloudy", "\uF172"}, {"cloudy", "\uE2BD"},
                                     {"rain", "\uF176"}, {"snow", "\uE2CD"}, {"thunderstorm", "\uEBDB"}, {"fog", "\uE818"}};
  for (auto &i : I) if (w == i[0]) return i[1];
  return "";
}

// "Haus auf einen Blick", the same counting as in rooms.h
static void page_home(Pass &p) {
  if (!p.it) return;   // nothing to press here
  char b[8] = "--:--";
  if (now_ts > 0) snprintf(b, sizeof(b), "%02d:%02d", now_hour, now_minute);
  p.text(W / 2, 4, fonts.clock, TEXT, b, TextAlign::TOP_CENTER);
  p.text(W / 2, 64, fonts.text, TEXT, now_ts > 0 ? date(now_weekday, now_day, now_month) : text(T_WAIT_TIME), TextAlign::TOP_CENTER);
  int y = 92;
  const char *icon = icon_of(weather);
  if (*icon || !std::isnan(outdoor)) {
    if (*icon) p.text(68, y + 21, fonts.weather, TEXT, icon, TextAlign::CENTER);
    if (!std::isnan(outdoor)) p.text(*icon ? 146 : W / 2, y + 21, fonts.big, TEXT, number(outdoor, 1) + "°", TextAlign::CENTER);
    y += 48;
  }
  if (!got_state) { p.text(W / 2, 200, fonts.text, DIM, std::string(text(T_WAIT_FOR)) + " " + home_name, TextAlign::CENTER); return; }
  enum { LAMPS, DEVICES, SHUTTERS, CLIMATES, GROUPS };
  static const char *const ICON[GROUPS] = {"\uE0F0", "\uE63C", "\uEC12", "\uE1FF"};
  static const Text NONE_T[GROUPS] = {T_LIGHTS_OFF, T_DEVICES_OFF, T_SHUTTERS_CLOSED, T_CLIMATE_OFF}, ONE_T[GROUPS] = {T_LIGHT_ON, T_DEVICE_ON, T_SHUTTER_OPEN, T_CLIMATE_ON},
                    MANY_T[GROUPS] = {T_LIGHTS_ON, T_DEVICES_ON, T_SHUTTERS_OPEN, T_CLIMATES_ON}, NAME_T[GROUPS] = {T_LIGHTS_N, T_DEVICES_N, T_SHUTTERS_N, T_CLIMATE};
  uint8_t total[GROUPS] = {}, on[GROUPS] = {}, unknown[GROUPS] = {};
  for (auto &x : plan.elements) {
    if (is_readonly(x.type)) continue;
    int g = is_shutter(x.type) ? SHUTTERS : x.type == CLIMATE ? CLIMATES : x.lamp ? LAMPS : DEVICES;
    total[g]++;
    int s = g != SHUTTERS ? x.on : x.move == 'X' ? -1 : x.on >= 0 ? x.on : x.pct >= 0 ? x.pct > 0 : -1;
    if (s < 0) unknown[g]++; else if (s == 1) on[g]++;
  }
  auto line = [&](const char *i, bool active, Role c, const std::string &t) {
    if (y > NAV - 24) return;
    p.text(10, y, fonts.symbols, active ? ACCENT : DIM, i); p.text(42, y + 1, fonts.text, c, t); y += 26;
  };
  for (int g = 0; g < GROUPS; g++) {
    if (!total[g]) continue;
    bool open = !on[g] && unknown[g];
    line(ICON[g], on[g] > 0, open ? DIM : TEXT,
         open ? std::string(text(NAME_T[g])) + " ?" : on[g] > 1 ? std::to_string(on[g]) + " " + text(MANY_T[g]) : text(on[g] ? ONE_T[g] : NONE_T[g]));
  }
  // Doors and gates, open ones first, then power
  for (int turn = 0; turn < 3; turn++) for (auto &x : plan.elements) {
    if (x.type != CONTACT && x.type != POWER) continue;
    bool open = x.type == CONTACT && (x.on == 1 || x.on == 3), old = stale(x) || (x.type == CONTACT ? x.on < 0 || x.on == 2 : std::isnan(x.value));
    if ((x.type == POWER ? 2 : open ? 0 : 1) != turn || y > NAV - 24) continue;
    line(x.type == POWER ? "\uEA0B" : "\uEFFC", open && !old, old ? DIM : open ? ACCENT : TEXT, p.fit(str(x.name), " " + state_text(x), W - 50));
  }
}

static void title(Pass &p, const std::string &t, bool back, int pages) {
  p.text(W / 2, 20, fonts.title, TEXT, t, TextAlign::CENTER);
  if (back) p.key(0, 0, 44, 36, BACKGROUND, fonts.keys, "\uE5C4", A_BACK, 0, TEXT);
  if (pages > 1) p.key(W - 44, 0, 44, 36, BACKGROUND, fonts.keys, "\uE5D3", A_PAGE, pages, TEXT);
}

static void page_list(Pass &p) {
  static const int PER_PAGE = 5;
  bool floors = floor_ < 0 && !plan.floors.empty();
  int n = 0, first = page_nr * PER_PAGE;
  auto entry = [&](const char *t, Action a, int i) {
    if (n >= first && n < first + PER_PAGE) p.key(8, TOP + (n - first) * 47, W - 16, 42, KEY, fonts.text, t, a, i);
    n++;
  };
  if (!plan.complete) {}
  else if (floors) for (int f = 0; f < (int) plan.floors.size(); f++) entry(str(plan.floors[f].name), A_FLOOR, f);
  else for (int r = 0; r < (int) plan.rooms.size(); r++) if (plan.rooms[r].floor == std::max(0, floor_)) entry(str(plan.rooms[r].name), A_ROOM, r);
  title(p, plan.complete ? floor_ >= 0 ? str(plan.floors[floor_].name) : text(floors ? T_FLOORS : T_ROOMS) : std::string(text(T_WAIT_FOR)) + " " + home_name,
        floor_ >= 0, (n + PER_PAGE - 1) / PER_PAGE);
}

static void page_climate(Pass &p, int e, int y) {
  const Element &x = plan.elements[e]; const Climate &c = plan.climates[x.climate];
  bool known = x.on == 0 || x.on == 1;
  int on = c.want_on >= 0 ? c.want_on : x.on, mode = c.want_mode >= 0 ? c.want_mode : c.mode, fan = c.want_fan >= 0 ? c.want_fan : c.fan, target = c.want_target >= 0 ? c.want_target : c.target;
  auto wait = [](int v) { return v >= 0 ? " …" : ""; };
  p.key(8, y, W - 16, 40, on == 1 ? ON : KEY, fonts.text, p.fit(str(x.name), std::string(": ") + (on < 0 ? "?" : on == 2 ? text(T_OFFLINE) : text(on ? T_ON : T_OFF)) + wait(c.want_on), W - 30), A_POWER, e, on == 1 ? ON_TEXT : KEY_TEXT);
  p.text(W / 2, y + 45, fonts.text, DIM, std::string(text(T_ROOM_TEMP)) + ": " + (known && !std::isnan(x.value) ? number(x.value, 1) + " °C" : "?"), TextAlign::TOP_CENTER);
  p.key(8, y + 68, 64, 48, KEY, fonts.keys, "\uE15B", A_MINUS, e);
  p.text(W / 2, y + 92, fonts.big, TEXT, known && target >= 0 ? number(target / 10.0f, 1) + "°" : "?", TextAlign::CENTER);
  p.key(W - 72, y + 68, 64, 48, KEY, fonts.keys, "\uE145", A_PLUS, e);
  static const Text MODE_T[] = {T_AUTO, T_COOL, T_HEAT, T_DRY, T_FAN_ONLY};
  p.key(8, y + 122, W - 16, 40, KEY, fonts.text, std::string(text(T_MODE)) + ": " + (known && mode >= 0 ? text(MODE_T[mode]) : "?") + wait(c.want_mode), A_MODE, e);
  const char *f = known && fan >= 0 ? str(c.fans[fan]) : "?";
  p.key(8, y + 168, W - 16, 40, KEY, fonts.text, std::string(text(T_FAN)) + ": " + (!strcmp(f, "auto") ? text(T_FAN_AUTO) : f) + wait(c.want_fan), A_FAN, e);
}

static void page_room(Pass &p, int r, bool back) {
  // A climate device has a page of its own, otherwise four elements fit on one, seven of the read-only ones
  int y = TOP, nr = 0, used = 0;
  for (int e = 0; e < (int) plan.elements.size(); e++) {
    const Element &x = plan.elements[e];
    if (x.room != r) continue;
    int h = x.type == CLIMATE ? NAV - TOP : is_readonly(x.type) ? 34 : x.colored >= 0 ? LAMP_ROW : ROW;
    if (used && y + h > NAV) { nr++; y = TOP; }
    used++;
    int top = y; y += h;
    if (nr != page_nr) continue;
    if (x.type == CLIMATE) { page_climate(p, e, top); continue; }
    if (is_readonly(x.type)) {
      Role c = stale(x) || (x.type == POWER ? std::isnan(x.value) : x.on < 0 || x.on == 2) ? DIM : x.type != POWER && x.on ? ACCENT : TEXT;
      if (!p.it) continue;
      std::string s = state_text(x); int w = p.width(s, fonts.text);
      p.text(8, top + 6, fonts.text, DIM, p.fit(str(x.name), "", W - 26 - w)); p.text(W - 8 - w, top + 6, fonts.text, c, s);
      continue;
    }
    bool on = !is_shutter(x.type) && x.on == 1;
    std::string t = p.fit(str(x.name), ": " + state_text(x), W - 20);
    if (x.type == SWITCH || x.type == GUARDED) { p.key(8, top + 6, W - 16, 48, on ? ON : KEY, fonts.text, t, A_WIDE, e, on ? ON_TEXT : KEY_TEXT); continue; }
    if (x.colored >= 0) {   // the name is a key, it opens the page of the lamp
      p.key(8, top, W - 16, 32, KEY, fonts.text, "", A_LAMP, e);
      p.text(16, top + 16, fonts.text, KEY_TEXT, p.fit(str(x.name), ": " + state_text(x), W - 64), TextAlign::CENTER_LEFT);
      if (p.it) p.it->filled_rectangle(W - 38, top + 5, 24, 22, Color(lamp_color(plan.lamps[x.colored])));
      top += 16;
    } else p.text(8, top, fonts.text, TEXT, t);
    p.key(8, top + 20, 70, 36, KEY, fonts.keys, "\uE316", A_UP, e);
    p.key(85, top + 20, 70, 36, on ? LAMP : KEY, fonts.keys, is_shutter(x.type) ? "\uE047" : "\uE8AC", A_MIDDLE, e, on ? LAMP_TEXT : KEY_TEXT);
    p.key(162, top + 20, 70, 36, KEY, fonts.keys, "\uE313", A_DOWN, e);
  }
  title(p, r == plan.monitor ? text(T_MONITOR) : str(plan.rooms[r].name), back, nr + 1);
}

// A slider keeps the place where the finger left it until the lamp follows
static void follow_lamp() {
  if (shown.e < 0 || shown.sliding >= 0 || shown.until) return;
  const Element &x = plan.elements[shown.e]; const Lamp &l = plan.lamps[x.colored];
  if (x.pct >= 0) shown.bright = x.pct;
  if (l.ct > 0 && l.max) shown.kelvin = std::clamp(l.ct, l.min, l.max);
  if (l.rgb >= 0) to_hue(l.rgb, shown.hue, shown.sat);
}
static void page_lamp(Pass &p) {
  const int e = shown.e, X = 8, WIDE = W - 16, SPACE = 4, KEY_W = (WIDE - 2 * SPACE) / 3, AREA = TOP + 76, LEFT = NAV - 2 - AREA;
  const Element &x = plan.elements[e]; const Lamp &l = plan.lamps[x.colored];
  bool color = shown.mode == COLOR_MODE, effects = shown.mode == EFFECT_MODE, routines = shown.mode == ROUTINE_MODE, sliders = shown.sliders && !effects && !routines, on = x.on == 1;   // an effect has no sliders
  title(p, p.fit(str(x.name), ": " + state_text(x), W - 100), true, 1);
  if (shown.slot >= 0) {
    p.text(W / 2, TOP + 16, fonts.text, TEXT, text(T_SAVE_HERE), TextAlign::TOP_CENTER);
    if (p.it) p.it->filled_rectangle(X, TOP + 50, WIDE, 70, Color(lamp_color(l)));
    p.key(X, TOP + 134, (WIDE - SPACE) / 2, 48, themes::NAV, fonts.text, text(T_YES), A_YES, 0, NAV_TEXT);
    p.key(X + (WIDE + SPACE) / 2, TOP + 134, (WIDE - SPACE) / 2, 48, KEY, fonts.text, text(T_NO), A_NO, 0);
    return;
  }
  int modes = 0; for (int m = 0; m < N_MODES; m++) modes += l.has(m);
  const int tabs = WIDE - 46 - SPACE, each = (tabs - (modes - 1) * SPACE) / std::max(modes, 1);
  int at = X;
  for (int m = 0; m < N_MODES; m++) if (l.has(m)) {
    p.key(at, TOP, each, 32, m == shown.mode ? themes::NAV : KEY, !l.symbols() ? fonts.text : fonts.symbols, !l.symbols() ? text(m == WHITE_MODE ? T_WHITE : T_COLOR) : MODE_ICON[m], A_LAMP_MODE, m, m == shown.mode ? NAV_TEXT : KEY_TEXT);
    at += each + SPACE;
  }
  if (!effects && !routines) p.key(W - 8 - 46, TOP, 46, 32, KEY, fonts.symbols, shown.sliders ? "\uE5C3" : "\uE429", A_VIEW, 0);
  p.key(sliders ? X : X + KEY_W + SPACE, TOP + 36, sliders ? WIDE : KEY_W, 36, on ? LAMP : KEY, fonts.keys, "\uE8AC", A_MIDDLE, e, on ? LAMP_TEXT : KEY_TEXT);
  if (!sliders) {
    p.key(X, TOP + 36, KEY_W, 36, KEY, fonts.keys, "\uE316", A_UP, e);
    p.key(X + 2 * (KEY_W + SPACE), TOP + 36, KEY_W, 36, KEY, fonts.keys, "\uE313", A_DOWN, e);
    bool marked = false;
    auto frame = [&](bool yes, int x, int y, int w, int h) {   // around the color that shines
      if (yes && !marked && p.it) for (int i = 0; i < 3; i++) p.it->rectangle(x + i, y + i, w - 2 * i, h - 2 * i, Color(themes::color(TEXT)));
      marked = marked || yes;
    };
    if (color) {
      auto &c = lamp_colors(l); int rows = (c.size() + 2) / 3, h = rows ? std::min((LEFT - (rows - 1) * SPACE) / rows, 70) : 0;
      for (int i = 0; i < (int) c.size(); i++) {
        int kx = X + i % 3 * (KEY_W + SPACE), ky = AREA + i / 3 * (h + SPACE);
        p.lamp_key(kx, ky, KEY_W, h, c[i], fonts.text, "", A_COLOR, i); frame(l.rgb >= 0 && same_color(l.rgb, c[i]), kx, ky, KEY_W, h);
      }
    } else if (routines) {
      for (int i = 0; i < 1 + l.wake; i++) {
        bool lit = i ? l.wake_on > 0 : l.left >= 0; int ky = AREA + i * (56 + SPACE);
        p.key(X, ky, WIDE, 56, lit ? LAMP : KEY, fonts.text, "", A_ROUTINE, i);
        if (!p.it) continue;
        Role ink = Pass::inside(p.pressed, X, ky, WIDE, 56) ? BACKGROUND : lit ? LAMP_TEXT : on || i ? KEY_TEXT : DIM;
        p.text(W / 2, ky + 17, fonts.text, ink, text(i ? T_WAKE : T_SLEEP), TextAlign::CENTER);
        p.text(W / 2, ky + 39, fonts.text, ink, i ? wake_text(l.wake_at, l.wake_on) : sleep_text(l.sleep, l.left), TextAlign::CENTER);
      }
    } else if (effects) {
      const int n = l.effects.size(), FITS = (LEFT + SPACE) / (34 + SPACE), rows = effect_rows(n, FITS), h = std::min((LEFT - (std::min(n, FITS) - 1) * SPACE) / std::min(n, FITS), 50);
      if (shown.page < 0) shown.page = std::max<int>(l.effect, 0) / rows;   // the page with the running effect
      if (shown.page * rows >= n) shown.page = 0;
      for (int i = shown.page * rows; i < std::min(n, (shown.page + 1) * rows); i++) {
        int ky = AREA + i % rows * (h + SPACE);
        p.key(X, ky, WIDE, h, KEY, fonts.text, p.it ? p.fit(str(l.effects[i]), "", WIDE - 12) : "", A_EFFECT, i); frame(l.effect == i, X, ky, WIDE, h);
      }
      if (rows < n) p.key(X, AREA + rows * (h + SPACE), WIDE, h, themes::NAV, fonts.text, text(T_MORE), A_MORE, 0, NAV_TEXT);
    } else {
      int n = l.whites.size(), h = n ? std::min((LEFT - (n - 1) * SPACE) / n, 50) : 0;
      for (int i = 0; i < n; i++) {
        int ky = AREA + i * (h + SPACE);
        p.lamp_key(X, ky, WIDE, h, of_white(l.whites[i]), fonts.text, std::to_string(l.whites[i]) + " K", A_WHITE, i); frame(same_white(l.ct, l.whites[i]), X, ky, WIDE, h);
      }
    }
    return;
  }
  int y = AREA;
  auto slider = [&](int nr, Text name, const std::string &value, float place) {
    const int top = y + 20, h = 30, STEP = 4;
    y += LEFT / 3;
    if (Pass::inside(p.finger, 0, top - 20, W, LEFT / 3)) {   // the whole row, also the name
      p.action = A_SLIDE; p.arg = nr;
    }
    if (!p.it) return;
    p.text(X, top - 20, fonts.text, DIM, text(name)); p.text(X + WIDE, top - 20, fonts.text, TEXT, value, TextAlign::TOP_RIGHT);
    int knob = lroundf(place * (WIDE - 8));
    if (nr == S_BRIGHT) { p.it->filled_rectangle(X, top, WIDE, h, Color(themes::color(KEY))); p.it->filled_rectangle(X, top, knob + 4, h, Color(themes::color(LAMP))); }
    else for (int i = 0; i < WIDE; i += STEP) {
      float f = (float) i / (WIDE - STEP);
      p.it->filled_rectangle(X + i, top, STEP, h, Color(nr == S_HUE ? from_hue(lroundf(f * 359), 100) : nr == S_SAT ? from_hue(shown.hue, lroundf(f * 100)) : of_white(white_at(f, l.min, l.max))));
    }
    p.it->rectangle(X + knob - 1, top - 1, 10, h + 2, Color(0)); p.it->rectangle(X + knob, top, 8, h, Color(0xFFFFFF)); p.it->rectangle(X + knob + 1, top + 1, 6, h - 2, Color(0xFFFFFF));
  };
  slider(S_BRIGHT, T_BRIGHTNESS, percent(shown.bright), shown.bright / 100.0f);
  if (!color) { slider(S_TONE, T_TONE, std::to_string(shown.kelvin) + " K", white_place(shown.kelvin, l.min, l.max)); return; }
  slider(S_HUE, T_HUE, std::to_string(shown.hue) + "°", shown.hue / 359.0f);
  slider(S_SAT, T_SATURATION, percent(shown.sat), shown.sat / 100.0f);
}

static void page_status(Pass &p) {
  title(p, "Status", false, 1);
  int y = TOP + 6;
  auto line = [&](const std::string &name, bool ok, const std::string &t) { p.text(8, y, fonts.text, ok ? GOOD : BAD, name + ": " + t); y += 28; };
  bool m = mqtt_connected(), home = m && last_alive && esphome::millis() - last_alive < ALIVE_MS;
  line("IP", wifi_ok, wifi_ok ? ip : "-");
  line(text(T_WIFI), wifi_ok, wifi_ok ? std::to_string(rssi) + " dBm" : text(T_DISCONNECTED));
  line("MQTT", m, text(m ? T_CONNECTED : T_DISCONNECTED));
  line(home_name, home, text(home ? T_CONNECTED : T_NO_ANSWER));
  line("Version", true, std::string(FIRMWARE) + " (ESP8266)");
  if (!problem.empty()) line(text(T_REJECTED), false, problem);
  else line(text(T_PLAN), plan.complete, plan.complete ? std::to_string(plan.rooms.size() - (plan.monitor >= 0)) + " " + text(T_ROOMS_N) : text(T_NONE));
}

// With a single room the list of rooms would only be in the way
static int only_room() { return plan.rooms.size() - (plan.monitor >= 0) == 1 ? 0 : -1; }   // the monitor comes last

static void page(Pass &p) {
  if (tab == HOME) page_home(p);
  else if (tab == STATUS) page_status(p);
  else if (tab == WATCH && plan.complete && plan.monitor >= 0) page_room(p, plan.monitor, false);
  else if (tab == ROOMS && plan.complete && shown.e >= 0) page_lamp(p);
  else if (tab == ROOMS && plan.complete && (room >= 0 || only_room() >= 0)) page_room(p, room >= 0 ? room : only_room(), only_room() < 0);
  else page_list(p);
  static const char *const ICON[] = {"\uE88A", "\uE241", "\uE8F4", "\uE88E"};   // home, list, eye, info
  bool watch = plan.complete && plan.monitor >= 0;
  int n = watch ? 4 : 3, i = 0;
  for (int t = HOME; t <= STATUS; t++) if (t != WATCH || watch) { p.key(i * W / n, NAV + 2, W / n - 1, H - NAV - 2, t == tab ? themes::NAV : BACKGROUND, fonts.keys, ICON[t], A_TAB, t, t == tab ? NAV_TEXT : TEXT); i++; }
}

// ---------- Touch ----------
static Finger down_at; static bool down = false, held = false;
static uint32_t down_since = 0, held_for = 0, last_touch = 0; static bool dimmed = false, only_wakes = false;

static bool lamp_ready() { return shown.e >= 0 && (plan.elements[shown.e].on == 0 || plan.elements[shown.e].on == 1); }   // unknown or offline: switch nothing
static void open_lamp(int e) {
  const Lamp &l = plan.lamps[plan.elements[e].colored];
  shown.e = e; shown.sliding = shown.slot = -1; shown.until = 0;
  shown.mode = l.has(EFFECT_MODE) && (l.effect >= 0 || (!l.color && !l.max)) ? EFFECT_MODE : !l.color && !l.max ? ROUTINE_MODE : !l.color || (l.max && l.ct > 0) ? WHITE_MODE : COLOR_MODE;
  shown.page = -1;
  follow_lamp();
}
static void slide(int x) {   // nothing is sent yet
  const Lamp &l = plan.lamps[plan.elements[shown.e].colored];
  float f = std::clamp((x - 12) / (float) (W - 24), 0.0f, 1.0f);
  if (shown.sliding == S_BRIGHT) shown.bright = percent_at(f);
  if (shown.sliding == S_HUE) shown.hue = hue_at(f);
  if (shown.sliding == S_SAT) shown.sat = f < 0.025f ? 0 : percent_at(f);
  if (shown.sliding == S_TONE) shown.kelvin = white_at(f, l.min, l.max);
}
static void slid() {
  const Element &x = plan.elements[shown.e]; int s = shown.sliding;
  shown.sliding = -1; shown.until = (esphome::millis() + SETTLE_MS) | 1;
  if (s == S_BRIGHT) send_pct(x, shown.bright);
  else send(x, s == S_TONE ? white_command(shown.kelvin) : color_command(from_hue(shown.hue, shown.sat)));
}
static void act_lamp(Action a, int i, bool hold) {
  if (!lamp_ready()) return;
  const Element &x = plan.elements[shown.e]; const Lamp &l = plan.lamps[x.colored]; bool white = a == A_WHITE;
  if (a == A_YES) { if (!hold) { if (shown.slot >= 0) send(x, shown.save); shown.slot = -1; } return; }
  if (a == A_EFFECT) { if (!hold && i < (int) l.effects.size()) { shown.until = 0; send(x, effect_command(i)); } return; }
  if (a == A_ROUTINE) {   // a lamp that is off cannot get darker
    if (!hold && i) send(x, routine_command("wake", !l.wake_on));
    else if (!hold && (l.left >= 0 || x.on == 1)) send(x, routine_command("sleep", l.left < 0));
    return;
  }
  if (a == A_SLIDE || i >= (int) (white ? l.whites.size() : lamp_colors(l).size())) return;
  uint32_t c = white ? 0 : lamp_colors(l)[i];
  if (!hold) { shown.until = 0; send(x, white ? white_command(l.whites[i]) : color_command(c)); return; }
  // Long press: put what shines now on this key
  if (white ? l.ct <= 0 || l.ct == l.whites[i] : l.rgb < 0 || (uint32_t) l.rgb == c) return;
  shown.slot = i;
  shown.save = "\"save\":" + std::to_string(i) + "," + (white ? white_command(std::clamp(l.ct, l.min, l.max)) : color_command(l.rgb));
}

static void act(Action a, int n, bool hold) {
  if (a == A_NONE) return;
  if (a < A_UP) {
    if (hold) return;
    if (a == A_TAB) { tab = n; floor_ = room = shown.e = -1; page_nr = 0; }
    if (a == A_LAMP) open_lamp(n);
    if (a == A_LAMP_MODE) shown.mode = n;
    if (a == A_VIEW) shown.sliders = !shown.sliders;
    if (a == A_MORE) shown.page++;   // behind the last one the first comes again
    if (a == A_NO) shown.slot = -1;
    if (a == A_FLOOR) {   // a floor with one room opens it directly
      int hit = -1, count = 0;
      for (int r = 0; r < (int) plan.rooms.size(); r++) if (plan.rooms[r].floor == n) { hit = r; count++; }
      page_nr = 0;
      if (count == 1) room = hit; else floor_ = n;
    }
    if (a == A_ROOM) { room = n; page_nr = 0; }
    if (a == A_BACK && shown.e >= 0) { if (shown.slot >= 0) shown.slot = -1; else shown.e = -1; }
    else if (a == A_BACK) { page_nr = 0; if (room >= 0) room = -1; else floor_ = -1; }
    if (a == A_PAGE) page_nr = (page_nr + 1) % n;
    return;
  }
  if (a >= A_COLOR) { act_lamp(a, n, hold); return; }
  if (n >= (int) plan.elements.size()) return;
  Element &x = plan.elements[n];
  if (is_readonly(x.type)) return;
  if (is_shutter(x.type)) { if (!hold) send_set(x, a == A_UP ? "open" : a == A_MIDDLE ? "stop" : "close"); return; }
  if (x.on != 0 && x.on != 1) return;   // unknown or offline: switch nothing
  if (a == A_WIDE) {
    if (x.type == GUARDED ? (hold ? x.on == 1 : x.on == 0) : !hold) send_set(x, x.on ? "off" : "on");
    return;
  }
  if (hold) return;
  if (a == A_MIDDLE) send_set(x, x.on ? "off" : "on");
  if (a == A_UP) { if (!x.on) send_set(x, "on"); else send_pct(x, x.pct < 0 ? 100 : std::min(100, (x.pct / 20 + 1) * 20)); }
  if (a == A_DOWN && x.on && (x.pct < 0 || x.pct > 5)) send_pct(x, x.pct < 0 ? 50 : std::max(5, (x.pct - 1) / 20 * 20));
  if (a < A_MINUS || x.climate < 0) return;
  Climate &c = plan.climates[x.climate];
  if (a == A_POWER) {
    if (c.want_on >= 0) return;
    c.want_on = !x.on; c.since = esphome::millis(); send_set(x, c.want_on ? "on" : "off"); return;
  }
  if (a == A_MINUS || a == A_PLUS) {
    int t = c.want_target >= 0 ? c.want_target : c.target;
    if (t < 0) return;
    c.want_target = std::clamp<int>(t + (a == A_MINUS ? -c.step : c.step), c.min, c.max);
  }
  if (a == A_MODE) {
    if (c.modes.empty()) return;
    int now = c.want_mode >= 0 ? c.want_mode : c.mode, i = 0;
    for (int j = 0; j < (int) c.modes.size(); j++) if (c.modes[j] == now) i = (j + 1) % c.modes.size();
    c.want_mode = c.modes[i];
  }
  if (a == A_FAN) { if (c.fans.empty()) return; c.want_fan = ((c.want_fan >= 0 ? c.want_fan : c.fan) + 1) % c.fans.size(); }
  c.unsent = true; c.since = esphome::millis();
}

// Only these keys do something else on a long press, all others work when they are let go, no matter how long it took
static bool has_hold(Action a, int n) {
  return a == A_COLOR || a == A_WHITE || (a == A_WIDE && n < (int) plan.elements.size() && plan.elements[n].type == GUARDED);
}
static void press(bool hold) {
  Pass p{nullptr, &down_at}; page(p);
  act(p.action, p.arg, hold);
  dirty = true;
}
static void touched(int x, int y) {
  last_touch = esphome::millis();
  if (down) {
    static uint32_t drawn = 0;
    if (shown.sliding >= 0) { slide(shown.grip.move(x, 8)); if (last_touch - drawn >= 120) { drawn = last_touch; dirty = true; } }
    return;
  }
  down = true; held = false; held_for = 0; down_at = {x, y}; down_since = last_touch;
  only_wakes = dimmed;   // the first touch on a dark display switches nothing
  if (dimmed) { dimmed = false; backlight(-1); }
  else {
    dirty = true;
    Pass p{nullptr, &down_at}; page(p);
    if (p.action == A_SLIDE && lamp_ready()) { shown.sliding = p.arg; slide(shown.grip.start(x)); }
  }
}
static void released() {
  if (!down) return;
  down = false;
  if (shown.sliding >= 0) { slid(); dirty = true; return; }
  if (!held && !only_wakes) press(false);
  dirty = true;
}

// ---------- Reading the plan ----------
static bool good(const std::string &s, size_t max, const char *more, bool upper) {
  if (s.empty() || s.size() > max) return false;
  for (char c : s) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (upper && c >= 'A' && c <= 'Z') || strchr(more, c))) return false;
  return true;
}
static bool read_name(JsonVariant v, std::string &n) {   // only the language of the plan is kept
  if (v.is<const char *>()) n = v.as<const char *>();
  else { n = v[lang == DE ? "de" : "en"] | ""; if (n.empty()) n = v[lang == DE ? "en" : "de"] | ""; }
  int count = 0;
  for (char c : n) { if ((unsigned char) c < 0x20) return false; if ((c & 0xC0) != 0x80) count++; }
  return count >= 1 && count <= 20;
}
static void drop_plan(const std::string &why) {
  if (!why.empty()) ESP_LOGW(LOG, "Plan rejected: %s", why.c_str());
  plan = Plan(); problem = why; incoming_since = 0; got_state = false; floor_ = room = shown.e = shown.sliding = shown.slot = -1; page_nr = 0; dirty = true;
}

// There is only room for one plan, so a new one replaces the old one at once
static std::string read_overview(const std::string &t) {
  JsonDocument doc = esphome::json::parse_json(t); JsonObject x = doc.as<JsonObject>();
  if (x.isNull()) return "JSON";
  if ((x["v"] | 0) != VERSION) return "version";
  std::string rev = x["rev"] | "", l = x["lang"] | "", n;
  if (rev.empty() || rev.size() > 16) return "rev";
  if (l != "de" && l != "en") return "lang";
  if (plan.complete && rev == plan.rev) return "";
  shown.again = shown.e >= 0 ? str(plan.elements[shown.e].device) : "";   // saving a color brings a new plan, then the page of the lamp opens again
  int mode = shown.mode; bool sliders = shown.sliders;
  drop_plan(""); plan.rev = rev; lang = l == "de" ? DE : EN;
  JsonArray floors = x["floors"].as<JsonArray>(), list = x["rooms"].as<JsonArray>();
  if (floors.size() > MAX_FLOORS || list.size() > MAX_ROOMS) return "too many";
  plan.floors.reserve(floors.size()); plan.rooms.reserve(list.size() + 1);
  for (JsonObject o : floors) {
    std::string id = o["id"] | "";
    if (!good(id, 12, "_", false) || !read_name(o["name"], n)) return "floor";
    Ref a = keep(id); plan.floors.push_back({a, keep(n)});
  }
  for (JsonVariant v : x["colors"].as<JsonArray>()) {
    int32_t c = parse_color(v | "");
    if (c < 0 || plan.colors.size() >= MAX_COLORS) return "colors";
    plan.colors.push_back(c);
  }
  shown.sliders = shown.again.empty() ? std::string(x["control"] | "") == "sliders" : sliders; shown.mode = mode;
  JsonObject d = x["dim"].as<JsonObject>();
  if (!d.isNull()) {
    plan.dim_after = d["after"] | 0; plan.dim_to = d["to"] | 0;
    if (plan.dim_after < 0 || plan.dim_after > 86400 || plan.dim_to < 0 || plan.dim_to > 100) return "dim";
    if (plan.dim_after) plan.dim_after = std::max(plan.dim_after, 5);
  }
  for (JsonObject o : list) {
    std::string id = o["id"] | "", f = o["floor"] | ""; int8_t fl = plan.floors.empty() && f.empty() ? 0 : -1;
    for (int i = 0; i < (int) plan.floors.size(); i++) if (f == str(plan.floors[i].id)) fl = i;
    for (auto &r : plan.rooms) if (id == str(r.id)) return "room twice";
    if (!good(id, 12, "_", false) || id == "monitor" || id == "weather" || !read_name(o["name"], n) || fl < 0) return "room";
    Ref a = keep(id); plan.rooms.push_back({a, keep(n), fl, false});
  }
  if (plan.rooms.empty()) return "no rooms";
  if (x["monitor"] | false) { plan.monitor = plan.rooms.size(); Ref a = keep("monitor"); plan.rooms.push_back({a, a, -1, false}); }
  incoming_since = esphome::millis() | 1;
  return "";
}

static bool read_lamp(JsonObject o, Lamp &l) {
  l.sleep = std::clamp(o["sleep"] | 0, 0, 999); l.wake = l.sleep && (o["wake"] | false);
  l.color = o["color"] | false;
  for (JsonVariant v : o["colors"].as<JsonArray>()) {
    int32_t c = parse_color(v | "");
    if (c < 0 || l.colors.size() >= MAX_COLORS) return false;
    l.colors.push_back(c);
  }
  for (JsonVariant v : o["effects"].as<JsonArray>()) {
    std::string n = v | "";
    if (n.empty() || n.size() > 80 || l.effects.size() >= MAX_EFFECTS) return false;
    l.effects.push_back(keep(n));
  }
  if (o["ct"].isNull()) return true;
  int min = o["ct"][0] | 0, max = o["ct"][1] | 0;
  if (min < 1000 || max > 10000 || min >= max) return false;
  l.min = min; l.max = max;
  for (JsonVariant v : o["whites"].as<JsonArray>()) {
    int k = v | 0;
    if (k < min || k > max || l.whites.size() >= MAX_WHITES) return false;
    l.whites.push_back(k);
  }
  return true;
}

static std::string read_room(int r, const std::string &t) {
  JsonDocument doc = esphome::json::parse_json(t); JsonObject x = doc.as<JsonObject>();
  if (x.isNull()) return "JSON";
  if ((x["v"] | 0) != VERSION) return "version";
  if (plan.rev != (x["rev"] | "")) return "";   // belongs to another plan
  JsonArray list = x["elements"].as<JsonArray>();
  if (list.size() > MAX_PER_ROOM || plan.elements.size() + list.size() > MAX_ELEMENTS) return "too many";
  for (JsonObject o : list) {
    std::string type = o["type"] | "", field = o["field"] | "", device = o["device"] | "", n; Element e{};
    int k = 0;
    while (k < N_TYPES && type != TYPE_NAMES[k]) k++;
    if (k == N_TYPES) { ESP_LOGW(LOG, "Unknown type"); continue; }
    e.type = k; e.room = r;
    if (is_readonly(k) != (r == plan.monitor)) return "wrong place";
    if (!good(field, 16, "_", false) || !read_name(o["name"], n) || (!is_readonly(k) && !good(device, 40, "_.-", true))) return "element";
    e.name = keep(n); e.field = keep(field); e.device = is_readonly(k) ? 0 : keep(device);
    e.max_age = std::max(0, o["max_age"] | 0); e.lamp = k == LIGHT || (o["lamp"] | false);
    if (k == LIGHT) {
      Lamp l;
      if (!read_lamp(o, l)) return "lamp";
      if (l.color || l.max || !l.effects.empty() || l.sleep) { e.colored = plan.lamps.size(); plan.lamps.push_back(l); }
    }
    if (k == CLIMATE) {
      Climate c;
      auto tenths = [&](const char *f, int otherwise) { return (int16_t) lroundf((o[f] | otherwise / 10.0f) * 10); };
      c.min = tenths("min", 180); c.max = tenths("max", 300); c.step = tenths("step", 5);
      if (c.min < 0 || c.max > 500 || c.min >= c.max || c.step < 1 || c.step > 50) return "climate";
      for (int m = 0; m < 5; m++) {
        bool there = o["modes"].isNull();
        for (JsonVariant v : o["modes"].as<JsonArray>()) there = there || !strcmp(v | "", MODES[m]);
        if (there) c.modes.push_back(m);
      }
      if (o["fans"].isNull()) for (const char *f : {"auto", "1", "2", "3", "4"}) c.fans.push_back(keep(f));
      else for (JsonVariant v : o["fans"].as<JsonArray>()) { std::string f = v | ""; if (!good(f, 12, "_", true) || c.fans.size() >= 10) return "fans"; c.fans.push_back(keep(f)); }
      e.climate = plan.climates.size(); plan.climates.push_back(c);
    }
    plan.elements.push_back(e);
  }
  plan.rooms[r].here = true;
  return "";
}

// ---------- States ----------
static void on_state(const std::string &id, const std::string &t) {
  JsonDocument doc = esphome::json::parse_json(t); JsonObject x = doc.as<JsonObject>();
  if (x.isNull()) return;
  dirty = true;
  if (id == "weather") { weather = x["weather"] | ""; outdoor = x["outdoor_temp"] | NAN; return; }
  if (!plan.complete) return;
  char f[32];
  for (auto &e : plan.elements) {
    if (id != str(plan.rooms[e.room].id)) continue;
    auto of = [&](const char *more) { snprintf(f, sizeof(f), "%s%s", str(e.field), more); return x[(const char *) f]; };
    std::string s = of("") | ""; int pct = of("_pct") | -1;
    e.pct = std::clamp(pct, -1, 100); e.ts = of("_ts") | 0u;
    if (is_shutter(e.type)) {
      e.on = s == "open" ? 1 : s == "closed" ? 0 : -1;
      e.move = s == "offline" ? 'X' : s == "opening" ? 'o' : s == "closing" ? 'c' : '-';
    } else if (e.type == POWER) e.value = of("") | NAN;
    else e.on = s == "offline" ? 2 : e.type == CONTACT ? (s == "open" ? 1 : s == "closed" ? 0 : s == "moving" ? 3 : -1) : (s == "on" ? 1 : s == "off" ? 0 : -1);
    if (e.colored >= 0) { Lamp &l = plan.lamps[e.colored]; l.ct = of("_ct") | -1; l.rgb = l.ct > 0 ? -1 : parse_color(of("_rgb") | ""); int n = of("_effect") | -1; l.effect = std::clamp(n, -1, MAX_EFFECTS);
      l.left = of("_sleep") | -1; l.wake_on = of("_wake_on") | 0; snprintf(l.wake_at, sizeof(l.wake_at), "%s", of("_wake") | ""); }
    if (e.climate >= 0) {
      Climate &c = plan.climates[e.climate]; c.mode = c.fan = -1;
      std::string m = of("_mode") | "", w = of("_fan") | "";
      for (int i = 0; i < 5; i++) if (m == MODES[i]) c.mode = i;
      for (int i = 0; i < (int) c.fans.size(); i++) if (w == str(c.fans[i])) c.fan = i;
      float g = of("_target") | NAN; c.target = g > 0 && g < 50 ? lroundf(g * 10) : -1;
      e.value = of("_temp") | NAN;
      if (e.on < 0 || e.on == 2) c.forget();
      if (c.want_on == e.on) c.want_on = -1;
      if (!c.unsent) { if (c.want_mode == c.mode) c.want_mode = -1; if (c.want_fan == c.fan) c.want_fan = -1; if (c.want_target == c.target) c.want_target = -1; }
    }
  }
  got_state = true;
  follow_lamp();
}

// Id of this start, also sent in info. <p>/reboot must name it: a retained or late message then cannot restart the display again and again
static const std::string &boot_id() {
  static std::string id;
  if (id.empty()) { char b[12]; snprintf(b, sizeof(b), "b%08x", (unsigned) esphome::random_uint32()); id = b; }
  return id;
}
static bool reboot_due = false;
static void on_reboot(const std::string &t) {
  if (t == boot_id()) { reboot_due = true; ESP_LOGW(LOG, "Restart from home"); }
  else info_due = true;   // home does not know this start yet, tell it
}

static void on_message(const std::string &topic, const std::string &t) {
  std::string rest = topic.substr(std::min(topic.size(), prefix.size() + 1)), bad;
  if (t.size() > MAX_BYTES) return;
  // A house that is too large is rejected, otherwise the chip would restart again and again
  if (rest.rfind("plan", 0) == 0 && memory() < MIN_BLOCK) { ESP_LOGE(LOG, "Only %u bytes left", (unsigned) memory()); drop_plan("memory"); return; }
  if (rest == "plan") {
    bad = read_overview(t);
  } else if (rest.rfind("plan/", 0) == 0) {
    if (!incoming_since) return;
    bool all = true;
    for (int r = 0; r < (int) plan.rooms.size() && bad.empty(); r++) {
      if (!plan.rooms[r].here && rest.compare(5, std::string::npos, str(plan.rooms[r].id)) == 0) bad = read_room(r, t);
      all = all && plan.rooms[r].here;
    }
    if (all && bad.empty()) {
      auto order = [](const Element &a, const Element &b) { return a.room < b.room; };
      if (!std::is_sorted(plan.elements.begin(), plan.elements.end(), order)) std::stable_sort(plan.elements.begin(), plan.elements.end(), order);
      plan.complete = true; incoming_since = 0; attempts = 0; dirty = true;
      ESP_LOGI(LOG, "Plan complete, %u elements, %u bytes of texts", (unsigned) plan.elements.size(), (unsigned) plan.pool.blocks.size() * Pool::BLOCK);
      for (int i = 0; !shown.again.empty() && i < (int) plan.elements.size(); i++) {
        const Element &e = plan.elements[i];
        if (e.colored < 0 || shown.again != str(e.device)) continue;
        int mode = shown.mode; const Lamp &l = plan.lamps[e.colored];
        tab = ROOMS; room = e.room; floor_ = plan.floors.empty() ? -1 : plan.rooms[room].floor; open_lamp(i);
        if (l.has(mode)) shown.mode = mode;
        break;
      }
      shown.again.clear();
      request("state");
    }
  } else if (rest.rfind("state/", 0) == 0) on_state(rest.substr(6), t);
  else if (rest == "theme") { if (t.size() <= 1000 && themes::read(t)) { dirty = true; info_due = true; } }
  else if (rest == "reboot") on_reboot(t);
  else if (rest == "alive") last_alive = esphome::millis() | 1;
  if (!bad.empty()) drop_plan(bad);
}

static void connected() { attempts = 0; info_due = true; dirty = true; request("all"); }
static void disconnected() {
  for (auto &e : plan.elements) { e.on = e.pct = -1; e.move = '?'; e.value = NAN; e.ts = 0; }
  for (auto &l : plan.lamps) l.ct = l.rgb = l.effect = -1;
  shown.sliding = shown.slot = -1; shown.until = 0;
  for (auto &c : plan.climates) { c.forget(); c.mode = c.fan = c.target = -1; }
  got_state = false; last_alive = 0; weather.clear(); outdoor = NAN; dirty = true;
}

// Often
static void loop() {
  uint32_t now = esphome::millis();
  if (shown.until && (int32_t) (now - shown.until) >= 0) { shown.until = 0; follow_lamp(); dirty = true; }   // the lamp did not follow
  // While the page is drawn nobody looks at the finger. Such a gap counts little, otherwise a short tap would become a long press
  static uint32_t before = 0;
  uint32_t step = std::min<uint32_t>(now - before, 60); before = now;
  if (down && !held && !only_wakes && shown.sliding < 0 && (held_for += step) >= HOLD_MS) {
    Pass p{nullptr, &down_at}; page(p);
    if (has_hold(p.action, p.arg)) { held = true; press(true); } else held_for = 0;
  }
  if (down && shown.sliding < 0 && now - down_since >= 10000) { down = false; if (calibrate) calibrate(); }   // the touch setup gets the release
  for (auto &x : plan.elements) {
    if (x.climate < 0) continue;
    Climate &c = plan.climates[x.climate];
    if (c.unsent && now - c.since >= COLLECT_MS) send_collected(x);
    else if (!c.unsent && c.wanted() && now - c.since >= PENDING_MS) { c.forget(); dirty = true; }
  }
}
// Once per second. weekday 0 = Sunday, ts = 0 while the clock is not set
static void tick(int64_t ts, int hour, int minute, int weekday, int day, int month, bool wifi, const std::string &address, int signal) {
  if (reboot_due) esphome::App.safe_reboot();   // not in on_message, the MQTT client is still busy there
  if ((ts > 0) != (now_ts > 0) || minute != now_minute || wifi != wifi_ok || address != ip) dirty = true;
  static int count = 0;
  if (++count % 5 == 0 && tab == STATUS) dirty = true;
  now_ts = ts; now_hour = hour; now_minute = minute; now_weekday = weekday; now_day = day; now_month = month; wifi_ok = wifi; ip = address; rssi = signal;
  uint32_t now = esphome::millis();
  bool dims = plan.dim_after && can_dim;   // a display that stays bright must not use up a touch to wake up
  if (!dims && dimmed) { dimmed = false; backlight(-1); }
  if (dims && !dimmed && !down && now - last_touch >= (uint32_t) plan.dim_after * 1000) { dimmed = true; backlight(plan.dim_to); }
  if (info_due && !ip.empty() && mqtt_connected()) {
    info_due = false;
    publish(prefix + "/info", "{\"ip\":\"" + ip + "\",\"version\":\"" + FIRMWARE + "\",\"board\":\"" + board + "\",\"dimmable\":" + (can_dim ? "true" : "false") + ",\"debug\":false,\"minutes_left\":0,\"theme\":\"" + themes::now.name + "\",\"themes\":\"" + themes::names() + "\"" +
            ",\"boot\":\"" + boot_id() + "\",\"uptime\":" + std::to_string(esphome::millis() / 1000) + "}");
  }
  if (incoming_since && now - incoming_since >= 15000) {
    if (++attempts > 3) { drop_plan("incomplete"); return; }
    incoming_since = now | 1; request("all");
  }
}

static void draw(Display &it) {
  it.fill(Color(color(BACKGROUND)));
  Pass p{&it, nullptr};
  if (down && !only_wakes) p.pressed = &down_at;
  page(p);
}

}  // namespace lite
