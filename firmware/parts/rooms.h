// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Room pages for a wall display. Rooms and devices arrive as a plan over MQTT, see docs/en/protocol.md.
// Nothing in here belongs to a particular house.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include "esphome/core/defines.h"
#ifdef USE_ESP32
#include <nvs.h>
#endif
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/components/json/json_util.h"
#ifdef USE_MQTT
#include "esphome/components/mqtt/mqtt_client.h"
#else
#include "pico_mqtt.h"   // ESPHome has no MQTT for the Raspberry Pi Pico
#endif
#include "texts.h"

namespace rooms {

static const char *const LOG = "rooms";
static const int VERSION = 3;
static const char *const FIRMWARE = "0.12.0";
static std::string board;   // name of the board file, tells FHEM which file is the right one for an update
static const int MAX_FLOORS = 10, MAX_ROOMS = 24, MAX_PER_ROOM = 16, MAX_ELEMENTS = 128, MAX_BYTES = 2048;

enum Type { LIGHT, SWITCH, GUARDED, SHUTTER, SHUTTER_EST, CLIMATE, CONTACT, MOTION, POWER };
static const char *const TYPE_NAMES[] = {"light", "switch", "guarded_switch", "shutter", "shutter_estimated", "climate", "contact", "motion", "power"};
static const char *const MODES[] = {"auto", "cool", "heat", "dry", "fan"};
static const uint32_t PENDING_MS = 30000, COLLECT_MS = 1200, ALIVE_MS = 150000;

struct State {
  int8_t on = -1;        // -1 unknown, 0 off/closed, 1 on/open, 2 offline, 3 moving (contacts only). Shutters: only 0 and 1, at the end positions
  int16_t pct = -1;
  char move = '?';       // shutters: 'X' offline, 'o' opening, 'c' closing, '-' standing
  int8_t mode = -1, fan = -1;   // index into MODES and into Limits::fans
  int16_t target = -1;   // tenths of a degree
  float value = NAN;     // room temperature or watts
  int64_t ts = 0;
};
// Climate values chosen on the display but not yet confirmed
struct Pending {
  int8_t on = -1, mode = -1, fan = -1; int16_t target = -1;
  bool unsent = false; uint32_t since = 0;
  bool any() const { return on >= 0 || mode >= 0 || fan >= 0 || target >= 0; }
};
struct Name { std::string t[2]; const char *get() const { return t[lang].c_str(); } };
// What a climate device can do, comes with the plan. Temperatures in tenths.
struct Limits { int min = 180, max = 300, step = 5; std::vector<int> modes{0, 1, 2, 3, 4}; std::vector<std::string> fans{"auto", "1", "2", "3", "4"}; };
struct Element { int room; Type type; Name name; std::string field, device; int max_age; bool lamp; State st; Pending pe; Limits li; };
struct Floor { std::string id; Name name; };
struct Room { std::string id; Name name; int floor; std::string raw; bool here; };
struct Plan {
  std::string rev, raw; int start = 0, monitor = -1, lang = DE, dim_after = 0, dim_to = 0;   // dim: seconds without a touch (0 = never), percent
  std::vector<Floor> floors; std::vector<Room> rooms; std::vector<Element> elements;
};
static Plan plan, incoming;
static uint32_t incoming_since = 0; static int attempts = 0;

struct Slot { lv_obj_t *box, *label, *b[3], *s[3], *wide, *wide_t, *value; int e; };
// Sizes: the pages were drawn for 172 x 320 pixels. A larger display gives wider keys and more lines by itself.
// Texts, keys and gaps grow with zoom, which the board file sets, because the fonts are made when building. Not before the display exists.
static float zoom = 1;
static int px(int n) { return lroundf(n * zoom); }
static int width() { return lv_display_get_horizontal_resolution(nullptr); }
static int height() { return lv_display_get_vertical_resolution(nullptr); }
static int margin() { return px(13); }
static int content() { return width() - 2 * margin(); }   // width of keys and lines
static int gap() { return px(8); }
static int page_top() { return px(56); }
static int room_single() { return height() - page_top() - px(6); }    // height for the elements of a room
static int room_paged() { return height() - page_top() - px(58); }    // the same with the key at the bottom
static const int N_SLOTS = 12, N_LIST = 12, N_HOME = 12;              // at most, how many fit:
static int n_slots() { return std::clamp((room_single() + gap()) / (px(36) + gap()), 1, N_SLOTS); }
static int n_list() { return std::clamp((height() - px(53)) / px(43), 3, N_LIST); }
static int n_home() { return std::clamp((height() - px(138)) / px(26), 1, N_HOME); }
static const int BACK = -1, MORE = -2;
struct View { lv_obj_t *title, *foot, *foot_t; Slot slot[N_SLOTS]; int room = 0, page = 0; };
static View view, watch;   // room page and read-only page
struct ClimatePanel { lv_obj_t *box, *power, *power_t, *temp, *minus, *plus, *target, *mode, *mode_t, *fan, *fan_t; int e = -1; };
static ClimatePanel climate;
static lv_obj_t *list_title, *list_b[N_LIST], *list_t[N_LIST], *tiles_;
static int list_target[N_LIST], list_floor = -1, list_page = 0, tile = 0;
// Home page without guest Wi-Fi: one line per kind of device, below them doors, gates and power
struct HomeLine { lv_obj_t *icon, *label; };
struct HomePage { HomeLine line[N_HOME]; lv_obj_t *wait, *logo; };
static HomePage house;
static bool guest_on = false, guest_waits = false, got_state = false;   // got_state: at least one room has reported since the connection
struct StatusPage { lv_obj_t *title, *clock, *date, *icon, *temp, *source, *ip, *wifi, *mqtt, *home, *version, *plan; };

// Pages in order: home (clock, weather, guest QR code), list of rooms, read-only page, technical status.
// The room lies below the list, so it is only reached by choosing it there.
enum { HOME, LIST, ROOM, WATCH, STATUS, N_TILES };
static const uint8_t TILE_POS[N_TILES][2] = {{0, 0}, {1, 0}, {1, 1}, {2, 0}, {3, 0}};
static void show_tile(int k) { lv_tileview_set_tile_by_index(tiles_, TILE_POS[k][0], TILE_POS[k][1], LV_ANIM_OFF); }
static StatusPage status;
static std::string home_name, prefix, plan_problem, weather;
static float outdoor = NAN;
static uint32_t last_alive = 0;
static int64_t now_ts = 0;   // Unix time, 0 while the clock is not set
#ifdef USE_MQTT
using MqttClient = esphome::mqtt::MQTTClientComponent;
#else
using MqttClient = pico_mqtt::Client;
#endif
static MqttClient *mqtt_;
static std::function<void()> language_changed;

struct Fonts { const lv_font_t *title, *clock, *big, *icons, *small, *clock_large, *symbols, *keys; const lv_image_dsc_t *logo; const char *source = ""; };   // source: credit for the weather data

static Fonts fonts;
// Test mode, see remote_test.h: commands are only noted, never sent
static bool test_mode = false;
static std::vector<std::string> test_log;
// Debug access: set by remote_test.h if it is compiled in. Seconds left, 0 = off.
static std::function<void(bool, int)> on_debug;
static int debug_left = 0;
static std::function<void(const std::string &)> on_test;   // self test, see self_test.h
static std::string last_sent;
static bool info_due = false;
// Backlight in percent, -1 = as before dimming. Set in common.yaml
static std::function<void(int)> backlight;
static std::function<bool()> stay_awake;   // setup pages
static lv_obj_t *curtain;   // lies over everything while dimmed, so the first touch only wakes the display

static int n_elements() { return plan.elements.size(); }
static Element &el(int e) { return plan.elements[e]; }
static bool is_shutter(Type t) { return t == SHUTTER || t == SHUTTER_EST; }
static bool is_wide(Type t) { return t == SWITCH || t == GUARDED; }
static bool is_readonly(Type t) { return t >= CONTACT; }
static int kind(Type t) { return t == CLIMATE ? 1 : is_shutter(t) ? 2 : 0; }
static int height(Type t) { return px(t == CLIMATE ? 206 : is_readonly(t) ? 36 : is_wide(t) ? 42 : 72); }

static void visible(lv_obj_t *o, bool yes) {
  if (yes) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
static void set_text(lv_obj_t *o, const std::string &t) { lv_label_set_text(o, t.c_str()); }
static void set_color(lv_obj_t *o, uint32_t c) { lv_obj_set_style_text_color(o, lv_color_hex(c), 0); }
static void set_bg(lv_obj_t *o, uint32_t c) { lv_obj_set_style_bg_color(o, lv_color_hex(c), 0); }

// "Name: state". If it is too wide, the name is shortened, never the state.
static int text_width(const std::string &t) {
  lv_point_t p;
  lv_text_get_size(&p, t.c_str(), lv_obj_get_style_text_font(view.slot[0].label, LV_PART_MAIN), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return p.x;
}
static std::string fit(std::string name, const std::string &state, int width, const char *between = ": ") {
  if (text_width(name + between + state) <= width) return name + between + state;
  while (!name.empty() && text_width(name + "…" + between + state) > width) {
    while (!name.empty() && (name.back() & 0xC0) == 0x80) name.pop_back();
    if (!name.empty()) name.pop_back();
  }
  while (!name.empty() && name.back() == ' ') name.pop_back();
  return name + "…" + between + state;
}

// ---------- Commands: always a JSON list, here with one entry ----------
static void send(int e, const std::string &fields) {
  std::string t = "[{\"device\":\"" + el(e).device + "\"," + fields + "}]";
  if (test_mode) { if (test_log.size() < 50) test_log.push_back(t); return; }
  last_sent = t;
  mqtt_->publish(prefix + "/command", t);
}
static void send_set(int e, const char *v) { send(e, std::string("\"set\":\"") + v + "\""); }
static void send_pct(int e, int p) { send(e, "\"pct\":" + std::to_string(p)); }

// ---------- Pages ----------
// Distributes the elements of a room over pages. Climate and shutters start a page of their own.
static int layout(int room, int page, int *out, int *n, int *page_kind) {
  int total = 0, count = 0, first = -1; bool mixed = false;
  for (int e = 0; e < n_elements(); e++) {
    if (el(e).room != room) continue;
    total += (count ? gap() : 0) + height(el(e).type); count++;
    if (first < 0) first = kind(el(e).type); else if (kind(el(e).type) != first) mixed = true;
  }
  int limit = !mixed && total <= room_single() && count <= n_slots() && first != 1 ? room_single() : room_paged();
  int p = 0, h = 0, in_page = 0, before = -1; *n = 0; *page_kind = 0;
  for (int e = 0; e < n_elements(); e++) {
    if (el(e).room != room) continue;
    int he = height(el(e).type), k = kind(el(e).type);
    if (before >= 0 && (h + gap() + he > limit || k != before || in_page >= n_slots())) { p++; h = 0; in_page = 0; }
    h += (h ? gap() : 0) + he; before = k; in_page++;
    if (p == page && *n < n_slots()) { out[(*n)++] = e; *page_kind = k; }
  }
  return p + 1;
}

static std::string state_text(const Element &x) {
  const State &z = x.st; std::string t;
  if (is_shutter(x.type)) {
    if (z.move == 'X') return t + text(T_OFFLINE);
    if (z.move == 'o') return t + text(T_OPENING);
    if (z.move == 'c') return t + text(T_CLOSING);
    if (z.pct < 0) return t + "?";
    return t + (x.type == SHUTTER_EST ? text(T_ABOUT) : "") + percent(z.pct);
  }
  if (z.on < 0) return t + "?";
  if (z.on == 2) return t + text(T_OFFLINE);
  if (z.on == 0) return t + text(T_OFF);
  if (x.type == LIGHT && z.pct > 0) return t + percent(z.pct);
  return t + text(T_ON);
}

static std::string shown(const Element &x) { return fit(x.name.get(), state_text(x), content() - (is_wide(x.type) ? px(8) : 0)); }

static void paint_readonly(Slot &s, const Element &x) {
  std::string v = "?"; uint32_t c = 0xFFFFFF;
  if (x.type == POWER) {
    if (!std::isnan(x.st.value)) v = number(x.st.value, x.st.value < 100 ? 1 : 0) + " W";
  } else if (x.st.on == 2) {
    v = text(T_OFFLINE); c = 0x808080;
  } else if (x.st.on == 3) {
    v = text(T_MOVING); c = 0xFFC04D;
  } else if (x.st.on < 0) {
    v = text(T_UNKNOWN); c = 0x808080;
  } else {
    bool a = x.st.on == 1;
    v = text(x.type == CONTACT ? (a ? T_OPEN : T_CLOSED) : (a ? T_MOTION : T_STILL));
    if (a) c = 0xFFC04D;
  }
  if (x.max_age > 0 && now_ts > 0 && x.st.ts > 0 && now_ts - x.st.ts > x.max_age) c = 0x808080;
  set_text(s.label, x.name.get()); set_color(s.label, 0xA0A0A0);
  set_text(s.value, v); set_color(s.value, c);
}

static void paint_climate() {
  if (climate.e < 0) return;
  const Element &x = el(climate.e); const State &z = x.st; const Pending &p = x.pe;
  bool known = z.on == 0 || z.on == 1;
  int on = p.on >= 0 ? p.on : z.on, mode = p.mode >= 0 ? p.mode : z.mode, fan = p.fan >= 0 ? p.fan : z.fan;
  int target = p.target >= 0 ? p.target : z.target;
  auto wait = [](int v) { return v >= 0 ? " …" : ""; };
  set_text(climate.power_t, std::string(x.name.get()) + ": " + (on < 0 ? "?" : on == 2 ? text(T_OFFLINE) : on ? text(T_ON) : text(T_OFF)) + wait(p.on));
  set_bg(climate.power, on == 1 ? 0x1B7F3A : 0x333333);
  set_text(climate.temp, std::string(text(T_ROOM_TEMP)) + ": " + (known && !std::isnan(z.value) ? number(z.value, 1) + " °C" : "?"));
  set_text(climate.target, (known && target >= 0 ? number(target / 10.0f, 1) + "°" : std::string("?")) + (p.target >= 0 ? "…" : ""));
  static const Text MODE_T[] = {T_AUTO, T_COOL, T_HEAT, T_DRY, T_FAN_ONLY};
  set_text(climate.mode_t, std::string(text(T_MODE)) + ": " + (known && mode >= 0 ? text(MODE_T[mode]) : "?") + wait(p.mode));
  set_text(climate.fan_t, std::string(text(T_FAN)) + ": " + (!known || fan < 0 ? "?" : x.li.fans[fan] == "auto" ? text(T_FAN_AUTO) : x.li.fans[fan].c_str()) + wait(p.fan));
}

static void paint(Slot &s) {
  if (s.e < 0) return;
  const Element &x = el(s.e);
  if (is_readonly(x.type)) { paint_readonly(s, x); return; }
  bool on = !is_shutter(x.type) && x.st.on == 1;
  if (is_wide(x.type)) {
    set_text(s.wide_t, shown(x)); set_bg(s.wide, on ? 0x1B7F3A : 0x333333);
  } else {
    set_text(s.label, shown(x)); set_color(s.label, 0xFFFFFF);
    set_bg(s.b[1], on ? 0xFFC04D : 0x333333); set_color(s.s[1], on ? 0x000000 : 0xFFFFFF);
  }
}
static void repaint() {
  for (auto &s : view.slot) paint(s);
  for (auto &s : watch.slot) paint(s);
  paint_climate();
}

static std::string waiting() { return std::string(text(T_WAIT_FOR)) + " " + home_name; }   // no plan or no states yet

static void show(View &v) {
  bool main = &v == &view, empty = plan.rooms.empty() || (!main && plan.monitor < 0);
  if (main) climate.e = -1;
  int list[N_SLOTS], n = 0, k = 0, pages = 1;
  if (!empty) pages = layout(v.room, v.page, list, &n, &k);
  set_text(v.title, empty ? (main ? waiting() : text(T_NO_VALUES)) : main ? plan.rooms[v.room].name.get() : text(T_MONITOR));
  int y = page_top(); bool panel = false;
  for (int i = 0; i < n_slots(); i++) {
    Slot &s = v.slot[i];
    s.e = i < n ? list[i] : -1;
    if (s.e >= 0 && el(s.e).type == CLIMATE) { climate.e = s.e; panel = true; s.e = -1; }
    visible(s.box, s.e >= 0);
    if (s.e < 0) continue;
    Type t = el(s.e).type; int h = height(t);
    lv_obj_set_y(s.box, y); lv_obj_set_height(s.box, h); y += h + gap();
    visible(s.label, !is_wide(t)); visible(s.value, is_readonly(t));
    if (main) {
      visible(s.wide, is_wide(t));
      for (auto *b : s.b) visible(b, !is_wide(t) && !is_readonly(t));
      lv_label_set_text(s.s[1], is_shutter(t) ? LV_SYMBOL_STOP : LV_SYMBOL_POWER);
    }
    paint(s);
  }
  if (main) { visible(climate.box, panel); paint_climate(); }
  visible(v.foot, pages > 1);
  if (pages > 1) {
    int l2[N_SLOTS], n2, k2, next = (v.page + 1) % pages;
    layout(v.room, next, l2, &n2, &k2);
    Text t = next == 0 && k2 == 0 && main ? T_LIGHT : k2 == 1 && k != 1 ? T_CLIMATE : k2 == 2 && k != 2 ? T_SHUTTERS : T_MORE;
    set_text(v.foot_t, std::string(text(t)) + " " + (next == 0 ? LV_SYMBOL_UP : LV_SYMBOL_DOWN));
  }
}

static void open_room(int r) { view.room = r; view.page = 0; show(view); }

// Selection: floors first, then rooms. If not everything fits, "More" turns the page.
static void show_list() {
  std::vector<int> l;
  bool floors = list_floor < 0 && !plan.floors.empty();   // without floors the rooms come at once
  if (floors) for (int f = 0; f < (int) plan.floors.size(); f++) l.push_back(f);
  else for (int r = 0; r < (int) plan.rooms.size(); r++) if (plan.rooms[r].floor == std::max(0, list_floor)) l.push_back(r);
  int room_for = n_list() - (list_floor >= 0 ? 1 : 0), n = 0;
  bool more = (int) l.size() > room_for;
  if (more) room_for--;
  if (list_page * room_for >= (int) l.size()) list_page = 0;
  for (int i = list_page * room_for; i < (int) l.size() && i < (list_page + 1) * room_for; i++) {
    lv_label_set_text(list_t[n], floors ? plan.floors[l[i]].name.get() : plan.rooms[l[i]].name.get());
    list_target[n++] = l[i];
  }
  if (more) { lv_label_set_text(list_t[n], text(T_MORE)); list_target[n++] = MORE; }
  if (list_floor >= 0) { lv_label_set_text(list_t[n], text(T_BACK)); list_target[n++] = BACK; }
  int rooms = plan.rooms.size() - (plan.monitor >= 0 ? 1 : 0);   // one room on every floor: the list is a list of rooms
  lv_label_set_text(list_title, list_floor >= 0 ? plan.floors[list_floor].name.get() : text(rooms > (int) plan.floors.size() && floors ? T_FLOORS : T_ROOMS));
  for (int i = 0; i < n_list(); i++) visible(list_b[i], i < n);
}
static void choose_floor(int f) { list_floor = f; list_page = 0; show_list(); }

static void list_click(lv_event_t *ev) {
  int target = list_target[(int) (intptr_t) lv_event_get_user_data(ev)], hit = -1, count = 0;
  if (target == BACK) { choose_floor(-1); return; }
  if (target == MORE) { list_page++; show_list(); return; }
  if (list_floor < 0 && !plan.floors.empty()) {
    for (int r = 0; r < (int) plan.rooms.size(); r++) if (plan.rooms[r].floor == target) { hit = r; count++; }
    if (count != 1) { choose_floor(target); return; }
  } else {
    hit = target;
  }
  open_room(hit);
  show_tile(ROOM);
}

// user_data = slot * 4 + key (0 up, 1 middle, 2 down, 3 wide)
static void click(lv_event_t *ev) {
  int c = (int) (intptr_t) lv_event_get_user_data(ev), k = c % 4, e = view.slot[c / 4].e;
  bool hold = lv_event_get_code(ev) == LV_EVENT_LONG_PRESSED;
  if (e < 0) return;
  const State &z = el(e).st; Type t = el(e).type;
  if (is_readonly(t)) return;
  if (is_shutter(t)) { if (!hold) send_set(e, k == 0 ? "open" : k == 1 ? "stop" : "close"); return; }
  if (z.on != 0 && z.on != 1) return;   // unknown or offline: switch nothing
  if (k == 3) {
    if (t == GUARDED ? (hold ? z.on == 1 : z.on == 0) : !hold) send_set(e, z.on ? "off" : "on");
    return;
  }
  if (hold) return;
  if (k == 1) send_set(e, z.on ? "off" : "on");
  if (k == 0) {
    if (!z.on) send_set(e, "on");
    else send_pct(e, z.pct < 0 ? 100 : std::min(100, (z.pct / 20 + 1) * 20));
  }
  if (k == 2 && z.on && (z.pct < 0 || z.pct > 5))   // darker stops at 5 %
    send_pct(e, z.pct < 0 ? 50 : std::max(5, (z.pct - 1) / 20 * 20));
}

// Climate keys: 0 power, 1 minus, 2 plus, 3 mode, 4 fan. Everything but power is collected, see tick().
static void climate_click(lv_event_t *ev) {
  int k = (int) (intptr_t) lv_event_get_user_data(ev);
  if (climate.e < 0) return;
  Element &x = el(climate.e); const State &z = x.st; Pending &p = x.pe;
  if (z.on != 0 && z.on != 1) return;
  if (k == 0) {
    if (p.on >= 0) return;   // wait for the answer first
    p.on = z.on ? 0 : 1; p.since = esphome::millis();
    send_set(climate.e, p.on ? "on" : "off");
  } else {
    if (k <= 2) {
      int t = p.target >= 0 ? p.target : z.target;
      if (t < 0) return;
      p.target = std::clamp(t + (k == 1 ? -x.li.step : x.li.step), x.li.min, x.li.max);
    }
    if (k == 3) {
      if (x.li.modes.empty()) return;
      int now = p.mode >= 0 ? p.mode : z.mode, i = 0;
      for (int j = 0; j < (int) x.li.modes.size(); j++) if (x.li.modes[j] == now) i = (j + 1) % x.li.modes.size();
      p.mode = x.li.modes[i];
    }
    if (k == 4) {
      if (x.li.fans.empty()) return;
      p.fan = ((p.fan >= 0 ? p.fan : z.fan) + 1) % x.li.fans.size();
    }
    p.unsent = true; p.since = esphome::millis();
  }
  paint_climate();
}

static void send_collected(int e) {
  Pending &p = el(e).pe; std::string f;
  auto add = [&f](const std::string &s) { f += (f.empty() ? "" : ",") + s; };
  if (p.mode >= 0) add(std::string("\"mode\":\"") + MODES[p.mode] + "\"");
  if (p.target >= 0) add("\"target\":" + std::to_string(p.target / 10) + (p.target % 10 ? "." + std::to_string(p.target % 10) : std::string()));
  if (p.fan >= 0) add(std::string("\"fan\":\"") + el(e).li.fans[p.fan] + "\"");
  p.unsent = false; p.since = esphome::millis();
  if (!f.empty()) send(e, f);
}

static void foot_click(lv_event_t *ev) {
  View &v = lv_event_get_user_data(ev) ? watch : view;
  if (plan.rooms.empty()) return;
  int l[N_SLOTS], n, k;
  v.page = (v.page + 1) % layout(v.room, v.page, l, &n, &k);
  show(v);
}

// ---------- Status page ----------
static void line(lv_obj_t *o, const std::string &name, bool ok, const std::string &t) {
  set_text(o, name + ": " + t); set_color(o, ok ? 0x5BD37A : 0xFF7060);
}
static const char *icon_of(const std::string &w) {
  static const char *const I[][2] = {{"sunny", "\uE81A"}, {"clear_night", "\uF159"}, {"partly_cloudy", "\uF172"}, {"cloudy", "\uE2BD"},
                                     {"rain", "\uF176"}, {"snow", "\uE2CD"}, {"thunderstorm", "\uEBDB"}, {"fog", "\uE818"}};
  for (auto &i : I) if (w == i[0]) return i[1];
  return "";
}
// "Haus auf einen Blick": what is on or open, from the devices the display knows anyway. Nothing can be switched here.
struct HouseLine { const char *icon; std::string text; uint32_t color; bool active; int order; };
static bool stale(const Element &x) { return x.max_age > 0 && now_ts > 0 && x.st.ts > 0 && now_ts - x.st.ts > x.max_age; }

static std::vector<HouseLine> house_lines() {
  const int WIDTH = width() - px(38), lines = n_home();
  enum { LAMPS, DEVICES, SHUTTERS, CLIMATES, GROUPS };
  static const char *const ICON[GROUPS] = {"\uE0F0", "\uE63C", "\uEC12", "\uE1FF"};
  static const Text NONE_T[GROUPS] = {T_LIGHTS_OFF, T_DEVICES_OFF, T_SHUTTERS_CLOSED, T_CLIMATE_OFF},
                    ONE_T[GROUPS] = {T_LIGHT_ON, T_DEVICE_ON, T_SHUTTER_OPEN, T_CLIMATE_ON},
                    MANY_T[GROUPS] = {T_LIGHTS_ON, T_DEVICES_ON, T_SHUTTERS_OPEN, T_CLIMATES_ON},
                    NAME_T[GROUPS] = {T_LIGHTS_N, T_DEVICES_N, T_SHUTTERS_N, T_CLIMATE};
  int total[GROUPS] = {}, on[GROUPS] = {}, unknown[GROUPS] = {};
  std::vector<HouseLine> out, single;
  for (auto &x : plan.elements) {
    const State &z = x.st;
    if (x.type == MOTION) continue;
    if (x.type == CONTACT) {
      bool open = z.on == 1 || z.on == 3;
      std::string s = z.on < 0 ? "?" : text(z.on == 2 ? T_OFFLINE : z.on == 3 ? T_MOVING : z.on ? T_OPEN : T_CLOSED);
      bool old = z.on < 0 || z.on == 2 || stale(x);
      single.push_back({"\uEFFC", fit(x.name.get(), s, WIDTH, " "), old ? 0x808080u : open ? 0xFFC04Du : 0xFFFFFFu, open && !old, open ? 0 : old ? 1 : 2});
      continue;
    }
    if (x.type == POWER) {
      bool known = !std::isnan(z.value);
      single.push_back({"\uEA0B", fit(x.name.get(), known ? number(z.value, 0) + " W" : "?", WIDTH, " "), !known || stale(x) ? 0x808080u : 0xFFFFFFu, false, 3});
      continue;
    }
    int g = is_shutter(x.type) ? SHUTTERS : x.type == CLIMATE ? CLIMATES : x.lamp ? LAMPS : DEVICES;
    total[g]++;
    if (g == SHUTTERS) {   // partly open counts as open. An unreachable shutter may be open, a lamp without power is off
      int open = z.move == 'X' ? -1 : z.on >= 0 ? z.on : z.pct >= 0 ? z.pct > 0 : -1;
      if (open < 0) unknown[g]++; else on[g] += open;
    } else if (z.on < 0) unknown[g]++;
    else if (z.on == 1) on[g]++;
  }
  for (int g = 0; g < GROUPS; g++) {
    if (!total[g]) continue;
    bool open = !on[g] && unknown[g];   // nobody knows whether everything is off
    std::string t = open ? std::string(text(NAME_T[g])) + " ?" : on[g] > 1 ? std::to_string(on[g]) + " " + text(MANY_T[g]) : text(on[g] ? ONE_T[g] : NONE_T[g]);
    out.push_back({ICON[g], t, open ? 0x808080u : 0xFFFFFFu, on[g] > 0, 0});
  }
  // If not everything fits, open doors and gates come first
  if ((int) (out.size() + single.size()) > lines)
    std::stable_sort(single.begin(), single.end(), [](const HouseLine &a, const HouseLine &b) { return a.order < b.order; });
  for (auto &l : single) if ((int) out.size() < lines) out.push_back(l);
  return out;
}

static void paint_house() {
  // Without weather the clock gets its place. With guest Wi-Fi everything stays where it is.
  bool large = !guest_on && !*icon_of(weather) && std::isnan(outdoor);
  lv_obj_set_style_text_font(status.clock, large ? fonts.clock_large : fonts.clock, 0);
  lv_obj_align(status.clock, LV_ALIGN_TOP_MID, 0, px(large ? 40 : 5));
  lv_obj_align(status.date, LV_ALIGN_TOP_MID, 0, px(large ? 106 : 47));
  visible(status.source, !large);
  std::vector<HouseLine> l;
  if (!guest_on && got_state) l = house_lines();
  for (int i = 0; i < n_home(); i++) {
    bool used = i < (int) l.size();
    auto &h = house.line[i];
    visible(h.icon, used); visible(h.label, used);
    if (!used) continue;
    int y = px(large ? 138 : 130) + i * px(26);
    lv_obj_set_pos(h.icon, px(8), y); lv_obj_set_pos(h.label, px(34), y);
    lv_label_set_text(h.icon, l[i].icon); set_color(h.icon, l[i].active ? 0xFFC04D : 0x808080);
    set_text(h.label, l[i].text); set_color(h.label, l[i].color);
  }
  visible(house.wait, !guest_on && l.empty());
  visible(house.logo, guest_on ? guest_waits : l.empty());   // also in the place of the QR code until the time is known
  set_text(house.wait, got_state ? text(T_NO_VALUES) : waiting());
}
static void set_guest(bool on, bool waits) { guest_on = on; guest_waits = waits; paint_house(); }

static void paint_weather() {
  const char *i = icon_of(weather); bool icon = *i != 0;
  visible(status.icon, icon);
  if (icon) lv_label_set_text(status.icon, i);
  lv_obj_align(status.temp, LV_ALIGN_TOP_MID, icon ? px(30) : 0, px(68));
  set_text(status.temp, std::isnan(outdoor) ? "" : number(outdoor, 1) + "°");
  paint_house();
}
static void paint_plan_line() {
  if (!plan_problem.empty()) { line(status.plan, text(T_REJECTED), false, plan_problem); return; }
  int n = plan.rooms.size() - (plan.monitor >= 0 ? 1 : 0);
  line(status.plan, text(T_PLAN), !plan.rooms.empty(), plan.rooms.empty() ? text(T_NONE)
       : std::to_string(n) + " " + text(T_ROOMS_N));
}
static void paint_status(bool wifi, const std::string &ip, int rssi) {
  bool m = mqtt_->is_connected(), home = m && last_alive && esphome::millis() - last_alive < ALIVE_MS;
  lv_label_set_text(status.title, "Status");
  line(status.wifi, text(T_WIFI), wifi, wifi ? std::to_string(rssi) + " dBm" : text(T_DISCONNECTED));
  line(status.ip, "IP", wifi, wifi ? ip : "-");
  line(status.mqtt, "MQTT", m, text(m ? T_CONNECTED : T_DISCONNECTED));
  line(status.version, "Version", true, FIRMWARE);
  line(status.home, home_name, home, text(home ? T_CONNECTED : T_NO_ANSWER));
}

// ---------- Reading the plan ----------
static bool good_id(const std::string &s, size_t max) {
  if (s.empty() || s.size() > max) return false;
  for (char c : s) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
  return true;
}
static bool good_device(const std::string &s) {
  if (s.empty() || s.size() > 40) return false;
  for (char c : s) if (!isalnum((unsigned char) c) && c != '_' && c != '.' && c != '-') return false;
  return true;
}
static bool good_label(const std::string &s) {
  int n = 0;
  for (char c : s) { if ((unsigned char) c < 0x20) return false; if ((c & 0xC0) != 0x80) n++; }
  return n >= 1 && n <= 20;
}
static bool read_name(JsonVariant v, Name &n) {
  if (v.is<const char *>()) { n.t[0] = n.t[1] = v.as<const char *>(); }
  else {
    n.t[0] = v["de"] | ""; n.t[1] = v["en"] | "";
    if (n.t[0].empty()) n.t[0] = n.t[1];
    if (n.t[1].empty()) n.t[1] = n.t[0];
  }
  return good_label(n.t[0]) && good_label(n.t[1]);
}

// Both readers return "" or the reason for the rejection.
static std::string read_overview(const std::string &t, Plan &p) {
  if (t.size() > MAX_BYTES) return "size";
  JsonDocument doc = esphome::json::parse_json(t);
  JsonObject x = doc.as<JsonObject>();
  if (x.isNull()) return "JSON";
  if ((x["v"] | 0) != VERSION) return "version";
  p = Plan(); p.raw = t; p.rev = x["rev"] | "";
  if (p.rev.empty() || p.rev.size() > 16) return "rev";
  std::string l = x["lang"] | "";
  if (l != "de" && l != "en") return "lang";
  p.lang = l == "de" ? DE : EN;
  for (JsonObject o : x["floors"].as<JsonArray>()) {
    Floor f; f.id = o["id"] | "";
    if (!good_id(f.id, 12) || !read_name(o["name"], f.name) || (int) p.floors.size() >= MAX_FLOORS) return "floor";
    p.floors.push_back(f);
  }
  JsonObject d = x["dim"].as<JsonObject>();
  if (!d.isNull()) {
    p.dim_after = d["after"] | 0; p.dim_to = d["to"] | 0;
    if (p.dim_after < 0 || p.dim_after > 86400 || p.dim_to < 0 || p.dim_to > 100) return "dim";
    if (p.dim_after) p.dim_after = std::max(p.dim_after, 5);
  }
  std::string start = x["start"] | "";
  for (JsonObject o : x["rooms"].as<JsonArray>()) {
    Room r{o["id"] | "", Name(), -1, "", false};
    std::string f = o["floor"] | "";
    if (p.floors.empty() && f.empty()) r.floor = 0;   // a house without floors
    for (int i = 0; i < (int) p.floors.size(); i++) if (p.floors[i].id == f) r.floor = i;
    for (auto &a : p.rooms) if (a.id == r.id) return "room twice";
    if (!good_id(r.id, 12) || r.id == "monitor" || r.id == "weather" || !read_name(o["name"], r.name) || r.floor < 0 ||
        (int) p.rooms.size() >= MAX_ROOMS) return "room";
    if (r.id == start) p.start = p.rooms.size();
    p.rooms.push_back(r);
  }
  if (p.rooms.empty()) return "no rooms";
  if (x["monitor"] | false) {   // kept as a room without floor, so the selection never lists it
    p.monitor = p.rooms.size();
    p.rooms.push_back(Room{"monitor", Name{{"-", "-"}}, -1, "", false});
  }
  return "";
}

static int index_of(const char *const *names, int n, const std::string &s) {
  for (int i = 0; i < n; i++) if (s == names[i]) return i;
  return -1;
}
// Missing entries keep their defaults. Unknown modes are left out.
static bool read_limits(JsonObject o, Limits &l) {
  l.min = lroundf((o["min"] | 18.0f) * 10); l.max = lroundf((o["max"] | 30.0f) * 10); l.step = lroundf((o["step"] | 0.5f) * 10);
  if (l.min < 0 || l.max > 500 || l.min >= l.max || l.step < 1 || l.step > 50) return false;
  if (o["modes"].is<JsonArray>()) {
    l.modes.clear();
    for (JsonVariant v : o["modes"].as<JsonArray>()) { int m = index_of(MODES, 5, v | ""); if (m >= 0) l.modes.push_back(m); }
  }
  if (o["fans"].is<JsonArray>()) {
    l.fans.clear();
    for (JsonVariant v : o["fans"].as<JsonArray>()) {
      std::string s = v | "";
      if (!good_id(s, 8) || l.fans.size() >= 10) return false;
      l.fans.push_back(s);
    }
  }
  return true;
}

static std::string read_room(const std::string &t, Plan &p, int r) {
  if (t.size() > MAX_BYTES) return "size";
  JsonDocument doc = esphome::json::parse_json(t);
  JsonObject x = doc.as<JsonObject>();
  if (x.isNull()) return "JSON";
  if ((x["v"] | 0) != VERSION) return "version";
  if (p.rev != (x["rev"] | "")) return "rev";
  p.elements.erase(std::remove_if(p.elements.begin(), p.elements.end(), [r](const Element &e) { return e.room == r; }), p.elements.end());
  int n = 0;
  for (JsonObject o : x["elements"].as<JsonArray>()) {
    std::string a = o["type"] | ""; int type = -1;
    for (int i = 0; i <= POWER; i++) if (a == TYPE_NAMES[i]) type = i;
    if (type < 0 || (r == p.monitor && !is_readonly((Type) type))) { ESP_LOGW(LOG, "Element left out: type %s", a.c_str()); continue; }
    Element e; e.room = r; e.type = (Type) type; e.field = o["field"] | ""; e.device = o["device"] | ""; e.max_age = o["max_age"] | 0;
    e.lamp = e.type == LIGHT || (o["lamp"] | false);
    if (!read_name(o["name"], e.name) || !good_id(e.field, 16) || (!is_readonly(e.type) && !good_device(e.device))) return "element";
    if (e.type == CLIMATE && !read_limits(o, e.li)) return "climate";
    if (++n > MAX_PER_ROOM || (int) p.elements.size() >= MAX_ELEMENTS) return "too many";
    p.elements.push_back(e);
  }
  p.rooms[r].raw = t; p.rooms[r].here = true;
  return "";
}

static bool complete(const Plan &p) {
  for (auto &r : p.rooms) if (!r.here) return false;
  return !p.rooms.empty();
}

// ---------- Plan in flash: overview and room messages, one per line ----------
static std::string one_line(std::string s) { for (char &c : s) if (c == '\n' || c == '\r') c = ' '; return s; }

#ifdef USE_ESP32
static void save() {
  std::string t = one_line(plan.raw) + "\n";
  for (auto &r : plan.rooms) t += one_line(r.raw) + "\n";
  nvs_handle_t h;
  if (nvs_open("roomplan", NVS_READWRITE, &h) != ESP_OK) { ESP_LOGE(LOG, "Flash not available"); return; }
  bool ok = nvs_set_blob(h, "plan", t.data(), t.size()) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  if (ok) ESP_LOGI(LOG, "Plan stored, %u bytes", (unsigned) t.size()); else ESP_LOGE(LOG, "Plan not stored");
}
#else   // the Pico does not store the plan, it comes from home after every start
static void save() {}
#endif
// The raw text is only needed for save()
static void drop_raw() {
  std::string().swap(plan.raw);
  for (auto &r : plan.rooms) std::string().swap(r.raw);
}

static void activate(Plan &p) {
  std::string old = view.room < (int) plan.rooms.size() ? plan.rooms[view.room].id : "";
  // Keys must never point to elements of the old plan
  for (auto &s : view.slot) s.e = -1;
  for (auto &s : watch.slot) s.e = -1;
  climate.e = -1; got_state = false;
  plan = std::move(p); p = Plan(); plan_problem.clear();
  int target = plan.start;
  for (int r = 0; r < (int) plan.rooms.size(); r++) if (plan.rooms[r].id == old && r != plan.monitor) target = r;
  bool other = lang != plan.lang; lang = plan.lang;
  open_room(target); choose_floor(-1);
  watch.room = std::max(0, plan.monitor); watch.page = 0; show(watch);
  paint_plan_line(); paint_weather();
  if (other && language_changed) language_changed();
}

static void load() {
#ifdef USE_ESP32
  nvs_handle_t h; size_t n = 0; std::string t;
  if (nvs_open("roomplan", NVS_READONLY, &h) != ESP_OK) return;
  if (nvs_get_blob(h, "plan", nullptr, &n) == ESP_OK && n > 0 && n < 60000) {
    t.resize(n);
    if (nvs_get_blob(h, "plan", &t[0], &n) != ESP_OK) t.clear();
  }
  nvs_close(h);
  size_t a = 0; int row = -1; Plan p;
  while (a < t.size()) {
    size_t e = t.find('\n', a);
    if (e == std::string::npos) break;
    std::string s = t.substr(a, e - a); a = e + 1;
    std::string f = row < 0 ? read_overview(s, p) : row < (int) p.rooms.size() ? read_room(s, p, row) : "too much";
    if (!f.empty()) return;
    row++;
  }
  if (complete(p)) { activate(p); drop_raw(); }
#endif
}

// ---------- MQTT ----------
static void request(const char *what) { mqtt_->publish(prefix + "/hello", std::string(what)); }

static void reject(const std::string &why) {
  ESP_LOGW(LOG, "Plan rejected: %s", why.c_str());
  plan_problem = why; paint_plan_line();
  incoming = Plan(); incoming_since = 0;
}

static void on_overview(const std::string &t) {
  Plan p; std::string f = read_overview(t, p);
  if (!f.empty()) { reject(f); return; }
  if (p.rev == plan.rev) { incoming = Plan(); incoming_since = 0; attempts = 0; plan_problem.clear(); paint_plan_line(); return; }
  if (p.rev != incoming.rev) attempts = 0;
  incoming = std::move(p); incoming_since = esphome::millis() | 1;
}

static void on_room_plan(const std::string &id, const std::string &t) {
  if (!incoming_since) return;   // no new plan on its way
  for (int r = 0; r < (int) incoming.rooms.size(); r++) {
    if (incoming.rooms[r].id != id) continue;
    std::string f = read_room(t, incoming, r);
    if (f == "rev") return;   // belongs to another plan
    if (!f.empty()) { reject(id + ": " + f); return; }
    if (!complete(incoming)) return;
    incoming_since = 0; attempts = 0;
    std::stable_sort(incoming.elements.begin(), incoming.elements.end(), [](const Element &a, const Element &b) { return a.room < b.room; });
    activate(incoming); save(); drop_raw(); request("state");
    return;
  }
}

static void on_state(const std::string &id, const std::string &t) {
  JsonDocument doc = esphome::json::parse_json(t);
  JsonObject x = doc.as<JsonObject>();
  if (x.isNull()) return;
  if (id == "weather") {
    weather = x["weather"] | ""; outdoor = x["outdoor_temp"] | NAN;
    paint_weather();
    ESP_LOGI(LOG, "Weather: %s, %s", weather.c_str(), std::isnan(outdoor) ? "no temperature" : "temperature ok");
    return;
  }
  int r = -1, n = 0, open = 0;
  for (int i = 0; i < (int) plan.rooms.size(); i++) if (plan.rooms[i].id == id) r = i;
  if (r < 0) return;
  for (auto &e : plan.elements) {
    if (e.room != r) continue;
    State z; const std::string &f = e.field; std::string s = x[f] | "";
    if (is_shutter(e.type)) {
      z.pct = std::clamp(x[f + "_pct"] | -1, -1, 100);
      z.on = s == "open" ? 1 : s == "closed" ? 0 : -1;
      z.move = s == "offline" ? 'X' : s == "opening" ? 'o' : s == "closing" ? 'c' : '-';
    } else if (e.type == POWER) {
      z.value = x[f] | NAN;
    } else {
      z.on = s == "offline" ? 2 : e.type == CONTACT ? (s == "open" ? 1 : s == "closed" ? 0 : s == "moving" ? 3 : -1) : (s == "on" ? 1 : s == "off" ? 0 : -1);
      z.pct = std::clamp(x[f + "_pct"] | -1, -1, 100);
    }
    z.ts = x[f + "_ts"] | (int64_t) 0;
    if (e.type == CLIMATE) {
      z.mode = index_of(MODES, 5, x[f + "_mode"] | ""); std::string w = x[f + "_fan"] | "";
      for (int i = 0; i < (int) e.li.fans.size(); i++) if (e.li.fans[i] == w) z.fan = i;
      float g = x[f + "_target"] | NAN; z.target = g > 0 && g < 50 ? (int) lroundf(g * 10) : -1;
      z.value = x[f + "_temp"] | NAN;
      Pending &p = e.pe;
      if (z.on < 0 || z.on == 2) p = Pending();
      if (p.on == z.on) p.on = -1;
      if (!p.unsent) {
        if (p.mode == z.mode) p.mode = -1;
        if (p.fan == z.fan) p.fan = -1;
        if (p.target == z.target) p.target = -1;
      }
    }
    e.st = z; n++;
    if (e.type == POWER ? std::isnan(z.value) : is_shutter(e.type) ? z.pct < 0 && z.move == '-' : z.on < 0) open++;
  }
  got_state = true;
  if (r == view.room || r == plan.monitor) repaint();
  paint_house();
  ESP_LOGI(LOG, "State %s: %d elements, %d unknown", id.c_str(), n, open);
}

static void on_message(const std::string &topic, const std::string &t) {
  std::string rest = topic.substr(std::min(topic.size(), prefix.size() + 1));
  if (rest == "plan") on_overview(t);
  else if (rest.rfind("plan/", 0) == 0) on_room_plan(rest.substr(5), t);
  else if (rest.rfind("state/", 0) == 0) on_state(rest.substr(6), t);
  else if (rest == "debug") {
    JsonDocument doc = esphome::json::parse_json(t);
    JsonObject x = doc.as<JsonObject>();
    if (on_debug && !x.isNull() && x["on"].is<bool>()) on_debug(x["on"].as<bool>(), x["minutes"] | 15);
  }
  else if (rest == "test") { if (on_test) on_test(t); }
  else if (rest == "alive") {
    if (!last_alive) ESP_LOGI(LOG, "First sign of life from home");
    last_alive = esphome::millis() | 1;
  }
}

static void connected() { attempts = 0; info_due = true; request("all"); }

static void disconnected() {
  for (auto &e : plan.elements) { e.st = State(); e.pe = Pending(); }
  got_state = false; last_alive = 0; weather.clear(); outdoor = NAN;
  incoming = Plan(); incoming_since = 0;
  repaint(); paint_weather();
}

static void set_lang(int l) {
  lang = l;
  show(view); show(watch); show_list(); paint_plan_line(); paint_weather();
  if (language_changed) language_changed();
}

// Nothing chosen or shown during the test may survive it
static void end_test() {
  for (auto &e : plan.elements) { e.st = State(); e.pe = Pending(); }
  test_log.clear(); test_mode = got_state = false;
  weather.clear(); outdoor = NAN;
  set_lang(plan.lang);
  request("state");
}

// ---------- Dimming ----------
static void wake() {
  lv_display_trigger_activity(lv_display_get_default());
  if (!curtain) return;
  lv_obj_delete_async(curtain); curtain = nullptr;
  if (backlight) backlight(-1);
}
static void curtain_touched(lv_event_t *ev) {
  if (lv_event_get_code(ev) == LV_EVENT_PRESSED) { if (backlight) backlight(-1); }
  else wake();   // released: only the next touch reaches the keys
}
static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h);
static void check_dim() {
  bool awake = !plan.dim_after || test_mode || (stay_awake && stay_awake());
  if (awake) { if (curtain) wake(); return; }
  if (curtain || !backlight || lv_display_get_inactive_time(lv_display_get_default()) < (uint32_t) plan.dim_after * 1000) return;
  curtain = box(lv_layer_sys(), 0, 0, width(), height());
  lv_obj_add_flag(curtain, LV_OBJ_FLAG_CLICKABLE);
  for (auto e : {LV_EVENT_PRESSED, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST}) lv_obj_add_event_cb(curtain, curtain_touched, e, nullptr);
  backlight(plan.dim_to);
}

// Once per second. weekday 0 = Sunday, ts = 0 while the clock is not set.
static void tick(int64_t ts, int hour, int minute, int weekday, int day, int month, bool wifi, const std::string &ip, int rssi) {
  now_ts = ts;
  check_dim();
  char b[8] = "--:--";
  if (ts > 0) snprintf(b, sizeof(b), "%02d:%02d", hour, minute);
  lv_label_set_text(status.clock, b);
  set_text(status.date, ts > 0 ? date(weekday, day, month) : text(T_WAIT_TIME));
  paint_status(wifi, ip, rssi);
  uint32_t now = esphome::millis();
  for (int e = 0; e < n_elements(); e++) {
    Pending &p = el(e).pe;
    if (!p.any()) continue;
    if (p.unsent && now - p.since >= COLLECT_MS) send_collected(e);
    else if (!p.unsent && now - p.since >= PENDING_MS) { p = Pending(); paint_climate(); }
  }
  static int count = 0;
  if (debug_left > 0 && count % 60 == 0) info_due = true;
  if (info_due && !ip.empty() && mqtt_->is_connected()) {
    info_due = false;
    mqtt_->publish(prefix + "/info", "{\"ip\":\"" + ip + "\",\"version\":\"" + FIRMWARE + "\",\"board\":\"" + board + "\",\"debug\":" + (debug_left > 0 ? "true" : "false") +
                   ",\"minutes_left\":" + std::to_string((debug_left + 59) / 60) + "}");
  }
  if (++count % 30 == 0) { for (auto &s : watch.slot) paint(s); paint_house(); }   // values turn grey with age
  if (incoming_since && now - incoming_since >= 15000) {
    if (++attempts > 3) { reject("incomplete"); return; }
    incoming_since = now | 1;
    request("all");
  }
}

// ---------- Turning pages ----------
static void tile_changed(int k) {
  tile = k;
  if (plan.rooms.empty()) return;
  if (k != LIST && k != ROOM && list_floor >= 0) choose_floor(-1);
}
static void turn(int by) {
  if (curtain) { wake(); return; }   // the key of the board, too, only wakes the display
  lv_display_trigger_activity(lv_display_get_default());
  ESP_LOGI(LOG, "Turn by %d", by);
  int k = tile;
  if (tile == ROOM && by < 0) k = LIST;   // back to where the room was chosen
  else do k = (k + by + N_TILES) % N_TILES; while (k == ROOM || (k == WATCH && plan.monitor < 0));
  show_tile(k);
}

// ---------- Building the widgets once ----------
static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y); lv_obj_set_size(o, w, h);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}
static lv_obj_t *label(lv_obj_t *parent, const char *t, const lv_font_t *f) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, t); set_color(l, 0xFFFFFF);
  if (f) lv_obj_set_style_text_font(l, f, 0);
  return l;
}
static lv_obj_t *label_at(lv_obj_t *parent, const lv_font_t *f, lv_align_t align, int x, int y) {
  lv_obj_t *l = label(parent, "", f); lv_obj_align(l, align, x, y); return l;
}
static lv_obj_t *key(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, lv_event_cb_t cb, int nr, bool hold, const lv_font_t *f, const char *t, lv_obj_t **l) {
  lv_obj_t *b = lv_button_create(parent);
  lv_obj_set_pos(b, x, y); lv_obj_set_size(b, w, h);
  lv_obj_set_style_pad_all(b, 0, 0); set_bg(b, color);
  // Without this LVGL moves the focus to the next key when a pressed key is hidden, and scrolls to its page
  lv_group_remove_obj(b);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICK_FOCUSABLE); lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
  lv_obj_add_event_cb(b, cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) nr);
  if (hold) lv_obj_add_event_cb(b, cb, LV_EVENT_LONG_PRESSED, (void *) (intptr_t) nr);
  lv_obj_t *c = label(b, t, f); lv_obj_center(c);
  if (l) *l = c;
  return b;
}

static void build_view(View &v, lv_obj_t *parent, const Fonts &f, bool main) {
  const int w = content(), space = px(4), b = (w - 2 * space) / 3;
  v.title = label_at(parent, f.title, LV_ALIGN_TOP_MID, 0, px(14));
  for (auto &s : v.slot) { s = Slot(); s.e = -1; }
  for (int i = 0; i < n_slots(); i++) {
    Slot &s = v.slot[i];
    s.box = box(parent, margin(), page_top(), w, px(72));
    s.label = label(s.box, "", nullptr);
    s.value = label_at(s.box, nullptr, LV_ALIGN_TOP_LEFT, 0, px(18));
    if (!main) continue;
    static const char *const SYM[] = {LV_SYMBOL_UP, LV_SYMBOL_STOP, LV_SYMBOL_DOWN};
    for (int k = 0; k < 3; k++) s.b[k] = key(s.box, k * (w - b) / 2, px(22), b, px(50), 0x333333, click, i * 4 + k, false, f.keys, SYM[k], &s.s[k]);
    s.wide = key(s.box, 0, 0, w, px(42), 0x333333, click, i * 4 + 3, true, nullptr, "", &s.wide_t);
  }
  v.foot = key(parent, margin(), height() - px(48), w, px(42), 0x1E3A5F, foot_click, main ? 0 : 1, false, f.keys, "", &v.foot_t);
}

// Guest Wi-Fi: white from below the weather to the bottom, the QR code as large as it fits with two lines below it
static void place_guest(lv_obj_t *paper, lv_obj_t *qr, lv_obj_t *ssid, lv_obj_t *password, lv_obj_t *until) {
  int size = std::min(width() - px(24), height() - px(172)), y = px(126);
  lv_obj_align(paper, LV_ALIGN_TOP_MID, 0, px(124)); lv_obj_set_size(paper, width(), height() - px(124));
  lv_qrcode_set_size(qr, size); lv_obj_align(qr, LV_ALIGN_TOP_MID, 0, y);
  lv_obj_align(ssid, LV_ALIGN_TOP_MID, 0, y + size); lv_obj_align(password, LV_ALIGN_TOP_MID, 0, y + size + px(21));
  lv_obj_align(until, LV_ALIGN_TOP_LEFT, px(10), px(262));
}

static void build(lv_obj_t *tiles, lv_obj_t *t_home, lv_obj_t *t_room, lv_obj_t *t_list, lv_obj_t *t_watch, lv_obj_t *t_status, const Fonts &f,
                  MqttClient *mqtt, const std::string &home, std::function<void()> on_language) {
  tiles_ = tiles; mqtt_ = mqtt; home_name = home; language_changed = on_language;
  prefix = mqtt->get_topic_prefix().c_str(); fonts = f;
  const int w = content(), b = w * 42 / 146;
  build_view(view, t_room, f, true); build_view(watch, t_watch, f, false);

  climate = ClimatePanel();
  climate.box = box(t_room, margin(), page_top(), w, px(206));
  climate.power = key(climate.box, 0, 0, w, px(42), 0x333333, climate_click, 0, false, nullptr, "", &climate.power_t);
  climate.temp = label_at(climate.box, nullptr, LV_ALIGN_TOP_MID, 0, px(48));
  climate.minus = key(climate.box, 0, px(72), b, px(46), 0x333333, climate_click, 1, false, f.keys, LV_SYMBOL_MINUS, nullptr);
  climate.plus = key(climate.box, w - b, px(72), b, px(46), 0x333333, climate_click, 2, false, f.keys, LV_SYMBOL_PLUS, nullptr);
  climate.target = label_at(climate.box, f.title, LV_ALIGN_TOP_MID, 0, px(85));
  climate.mode = key(climate.box, 0, px(124), w, px(38), 0x333333, climate_click, 3, false, nullptr, "", &climate.mode_t);
  climate.fan = key(climate.box, 0, px(168), w, px(38), 0x333333, climate_click, 4, false, nullptr, "", &climate.fan_t);

  list_title = label_at(t_list, f.title, LV_ALIGN_TOP_MID, 0, px(14));
  for (int i = 0; i < n_list(); i++)
    list_b[i] = key(t_list, margin(), px(58) + i * px(43), w, px(38), 0x333333, list_click, i, false, nullptr, "", &list_t[i]);

  status.title = label_at(t_status, f.title, LV_ALIGN_TOP_MID, 0, px(14));
  status.clock = label_at(t_home, f.clock, LV_ALIGN_TOP_MID, 0, px(5));
  status.date = label_at(t_home, nullptr, LV_ALIGN_TOP_MID, 0, px(47));
  status.icon = label_at(t_home, f.icons, LV_ALIGN_TOP_MID, px(-44), px(58));
  status.temp = label_at(t_home, f.big, LV_ALIGN_TOP_MID, 0, px(68));
  status.source = label_at(t_home, f.small, LV_ALIGN_TOP_MID, 0, px(110));
  set_text(status.source, f.source); set_color(status.source, 0xA0A0A0);
  for (int i = 0; i < n_home(); i++) { auto &h = house.line[i]; h.icon = label(t_home, "", f.symbols); h.label = label(t_home, "", nullptr); }
  house.logo = lv_image_create(t_home); lv_image_set_src(house.logo, f.logo); lv_obj_align(house.logo, LV_ALIGN_TOP_MID, 0, px(138));
  house.wait = label_at(t_home, nullptr, LV_ALIGN_TOP_MID, 0, px(274)); set_color(house.wait, 0xA0A0A0);
  lv_obj_t **rows[] = {&status.ip, &status.wifi, &status.mqtt, &status.home, &status.version, &status.plan};
  for (int i = 0; i < 6; i++) *rows[i] = label_at(t_status, nullptr, LV_ALIGN_TOP_LEFT, px(10), px(58) + i * px(26));
  lv_obj_set_width(status.plan, width() - px(16));

  show(view); show(watch); show_list(); paint_plan_line(); paint_weather();
  load();
  if (language_changed) language_changed();
  auto cb = [](const std::string &topic, const std::string &t) { on_message(topic, t); };
  for (const char *s : {"/plan", "/plan/+", "/state/+", "/alive", "/debug", "/test"}) mqtt->subscribe(prefix + s, cb);
}

}  // namespace rooms
