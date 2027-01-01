// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Self test over MQTT, only while debug is on (see remote_test.h).
//   <p>/test {"id":"a1"}                                  press every key of every room, commands are only reported, never sent
//   <p>/test {"id":"a1","press":"<device>","key":"toggle"}  press one key for real, the command is sent as usual
// Answers go to <p>/test_report, one message per element. Whether a command is right is decided at home.
// The home page with the guest password is never opened or read here.
#include "rooms.h"

#ifdef USE_REMOTE_TEST
namespace self_test {
using namespace rooms;

struct Key { std::string name; lv_obj_t *o; bool hold; int mode = -1, nr = 0; };   // mode: the page of a lamp this key lies on, it only exists while that page is open
// Filled by remote_test.h. press: puts a simulated finger on the middle of a key
static std::function<void()> begin, end;
static std::function<void(lv_obj_t *, int)> press;
static std::function<bool()> lifted;   // the last press is over and its command is known

static std::string id, rev, keys_done, state_before, shown_before, only, only_key;
static bool real = false, busy = false;
static int e_, key_, phase, tries, turns, count;
static uint32_t started, last, pause_ms;

static bool running() { return !id.empty(); }

static std::string quoted(const std::string &t) {
  std::string o = "\"";
  for (char c : t) { if (c == '"' || c == '\\') o += '\\'; if ((unsigned char) c >= 32) o += c; }
  return o + "\"";
}
static std::string tenths(int v) { return std::string(v < 0 ? "-" : "") + std::to_string(std::abs(v) / 10) + "." + std::to_string(std::abs(v) % 10); }

// The state as the display knows it, in the words of the protocol
static std::string state_of(const Element &x) {
  const State &z = x.st;
  if (x.type == POWER) return std::isnan(z.value) ? "{}" : "{\"value\":" + tenths((int) lroundf(z.value * 10)) + "}";
  const char *s = z.on == 2 ? "offline" : z.on == 3 ? "moving" : z.on == 1 ? (x.type == CONTACT ? "open" : "on") : z.on == 0 ? (x.type == CONTACT ? "closed" : "off") : "";
  if (is_shutter(x.type)) s = z.move == 'X' ? "offline" : z.move == 'o' ? "opening" : z.move == 'c' ? "closing" : "";
  std::string t = std::string("{\"set\":\"") + s + "\"";
  if (x.type == LIGHT || is_shutter(x.type)) t += ",\"pct\":" + std::to_string(z.pct);
  if (z.ct > 0) t += ",\"ct\":" + std::to_string(z.ct);
  if (z.rgb >= 0) t += ",\"rgb\":" + quoted(hex(z.rgb));
  if (z.effect >= 0) t += ",\"effect\":" + std::to_string(z.effect);
  const Lamp &l = x.la();
  if (l.left >= 0) t += ",\"sleep\":" + std::to_string(l.left);
  if (l.wake) { if (!l.wake_at.empty()) t += ",\"wake\":" + quoted(l.wake_at); t += ",\"wake_on\":" + std::to_string(l.wake_on); }
  if (x.type == CLIMATE) {
    if (z.mode >= 0) t += std::string(",\"mode\":\"") + MODES[z.mode] + "\"";
    if (z.fan >= 0) t += ",\"fan\":" + quoted(x.li.fans[z.fan]);
    if (z.target >= 0) t += ",\"target\":" + tenths(z.target);
    if (!std::isnan(z.value)) t += ",\"temp\":" + tenths((int) lroundf(z.value * 10));
  }
  return t + "}";
}

static Slot *slot_of(int e) { for (auto &s : view.slot) if (s.e == e) return &s; return nullptr; }

static std::vector<Key> keys_of(int e) {
  Type t = el(e).type;
  if (t == CLIMATE) {
    if (climate.e != e) return {};
    return {{"power", climate.power, false}, {"minus", climate.minus, false}, {"plus", climate.plus, false}, {"mode", climate.mode, false}, {"fan", climate.fan, false}};
  }
  Slot *s = slot_of(e);
  if (!s || is_readonly(t)) return {};
  if (is_wide(t)) return {{"toggle", s->wide, false}, {"hold", s->wide, true}};
  std::vector<Key> l = {{"up", s->b[0], false}, {is_shutter(t) ? "stop" : "toggle", s->b[1], false}, {"down", s->b[2], false}};
  if (!is_lamp(el(e))) return l;
  for (int i = 0; i < (int) el(e).la().whites.size(); i++) l.push_back({"white" + std::to_string(i + 1), nullptr, false, WHITE_MODE, i});
  if (el(e).la().color) for (int i = 0; i < (int) lamp_colors(el(e)).size(); i++) l.push_back({"color" + std::to_string(i + 1), nullptr, false, COLOR_MODE, i});
  for (int i = 0; i < (int) el(e).la().effects.size(); i++) l.push_back({"effect" + std::to_string(i + 1), nullptr, false, EFFECT_MODE, i});
  if (el(e).la().sleep) l.push_back({"sleep", nullptr, false, ROUTINE_MODE, 0});
  if (el(e).la().wake) l.push_back({"wake", nullptr, false, ROUTINE_MODE, 1});
  return l;
}

// What really stands on the screen
static std::string shown_text(int e) {
  if (el(e).type == CLIMATE) return climate.e == e ? lv_label_get_text(climate.power_t) : "";
  Slot *s = slot_of(e);
  return s ? lv_label_get_text(is_wide(el(e).type) ? s->wide_t : is_lamp(el(e)) ? s->name_t : s->label) : "";
}

static void send_report(const std::string &fields) { mqtt_->publish(prefix + "/test_report", "{\"id\":\"" + id + "\"," + fields + "}"); }

static void finish(const std::string &problem = "") {
  send_report("\"done\":true,\"count\":" + std::to_string(count) + ",\"ms\":" + std::to_string(esphome::millis() - started) +
              (problem.empty() ? "" : ",\"error\":" + quoted(problem)));
  id.clear();
  if (busy && end) end();   // leaves a test somebody else started alone
  busy = false;
}

static void report(const std::string &problem = "") {
  const Element &x = el(e_);
  std::string t = "\"room\":" + quoted(plan.rooms[x.room].id) + ",\"field\":" + quoted(x.field) + ",\"state\":" + state_of(x);
  if (!is_readonly(x.type)) t += ",\"device\":" + quoted(x.device) + ",\"shown\":" + quoted(shown_text(e_)) + ",\"keys\":[" + keys_done + "]";
  if (!problem.empty()) t += ",\"error\":" + quoted(problem);
  send_report(t); count++;
}

static void next_element() { e_++; phase = 0; tries = turns = 0; }

static void on_test(const std::string &t) {
  JsonDocument doc = esphome::json::parse_json(t);
  JsonObject x = doc.as<JsonObject>();
  if (x.isNull() || running() || debug_left <= 0 || !begin || !press) return;
  std::string i = x["id"] | "";
  if (i.empty() || i.size() > 16) return;
  for (char c : i) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) return;
  id = i; rev = plan.rev; started = last = esphome::millis(); pause_ms = 300; count = 0;
  only = x["press"] | ""; only_key = x["key"] | ""; real = !only.empty();
  e_ = 0; phase = 0; tries = turns = 0;
  if (test_mode) { finish("test mode is already on"); return; }
  wake();
  busy = true;
  if (real) {
    while (e_ < n_elements() && (is_readonly(el(e_).type) || el(e_).device != only)) e_++;
    if (e_ >= n_elements()) { finish("unknown device"); return; }
    if (el(e_).type == GUARDED) { finish("guarded device"); return; }
  } else begin();
}

static void loop() {
  if (!running() || esphome::millis() - last < pause_ms) return;
  last = esphome::millis(); pause_ms = 0;
  if (plan.rev != rev) { finish("plan changed"); return; }
  if (debug_left <= 0 || !mqtt_->is_connected() || (!real && !test_mode)) { finish("interrupted"); return; }
  if (!lifted()) return;
  if (e_ >= n_elements()) { finish(); return; }
  Element &x = el(e_);
  if (is_readonly(x.type)) { report(); next_element(); return; }

  if (phase == 0) {   // go to the right page, turning pages with the key at the bottom
    int l[N_SLOTS], n, k, want = -1;
    int pages = layout(x.room, 0, l, &n, &k);
    for (int p = 0; p < pages && want < 0; p++) { layout(x.room, p, l, &n, &k); for (int i = 0; i < n; i++) if (l[i] == e_) want = p; }
    if (tile != ROOM || view.room != x.room) { show_tile(ROOM); open_room(x.room); pause_ms = 200; return; }
    if (view.page != want) {
      if (++turns > pages + 2) { report("page not reached"); if (real) finish("page not reached"); else next_element(); return; }
      press(view.foot, 80); pause_ms = 200; return;
    }
    state_before = state_of(x); keys_done.clear(); key_ = 0; phase = 1;
  }
  if (phase == 1 && lamp.e >= 0) { close_lamp(); show(view); }   // the keys are counted in the room
  auto keys = keys_of(e_);
  if (real) while (key_ < (int) keys.size() && only_key != keys[key_].name) key_++;
  if (phase == 1) {
    if (key_ >= (int) keys.size()) {
      if (real) { finish(keys_done.empty() ? "unknown key" : ""); return; }
      if (state_of(x) != state_before && ++tries < 4) { phase = 0; return; }   // the state changed while pressing: once more
      report(); next_element(); return;
    }
    test_log.clear(); last_sent.clear();
    if (real) { state_before = state_of(x); shown_before = shown_text(e_); }
    if (keys[key_].mode >= 0) {   // these lie on the page of the lamp
      bool before = lamp.sliders; lamp.sliders = false; open_lamp(e_); lamp.mode = keys[key_].mode; show_lamp(); lamp.sliders = before;
      int nr = keys[key_].nr;
      if (lamp.mode == EFFECT_MODE) { lamp.page = nr / lamp.rows; paint_effects(); keys[key_].o = lamp.effect[nr % lamp.rows]; }
      else if (lamp.mode == ROUTINE_MODE) keys[key_].o = lamp.routine[nr];
      else keys[key_].o = (lamp.mode == WHITE_MODE ? lamp.white : lamp.color)[nr];
      lv_obj_update_layout(lamp.box);   // just built, without this it has no place yet
    }
    press(keys[key_].o, keys[key_].hold ? 600 : 80);
    pause_ms = keys[key_].hold ? 750 : 200; phase = 2; return;
  }
  // The key was pressed, collect what it did
  if (lamp.e >= 0) { close_lamp(); show(view); keys = keys_of(e_); }
  if (x.type == CLIMATE && !real) { if (x.pe.unsent) send_collected(e_); x.pe = Pending(); paint_climate(); }
  std::string c;
  if (real) { if (last_sent.size() > 2) c = last_sent.substr(1, last_sent.size() - 2); }
  else for (auto &s : test_log) c += (c.empty() ? "" : ",") + s.substr(1, s.size() - 2);
  test_log.clear();
  keys_done += std::string(keys_done.empty() ? "" : ",") + "{\"key\":\"" + keys[key_].name + "\",\"commands\":[" + c + "]}";
  phase = 1;
  if (real) {
    send_report("\"pressed\":" + quoted(x.device) + ",\"shown\":" + quoted(shown_before) + ",\"state\":" + state_before + ",\"keys\":[" + keys_done + "]");
    finish(); return;
  }
  key_++;
}
}  // namespace self_test
#endif
