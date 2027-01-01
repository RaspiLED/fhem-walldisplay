// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Settings, setup over the USB cable and setup of the touch for the slim version on the ESP8266, see lite.h.
// The same commands and answers as parts/usb.h, so docs/setup/index.html and tools/usb_setup.py work with it.
// Also over USB: "memory", "tap <x> <y>" and "shot", see tools/usb_screenshot.py
// Everything lies in two sectors of the flash memory between the firmware and the place for updates, the second one is a copy.
#include <ESP8266WiFi.h>
#include <coredecls.h>
#include "esphome/components/esphome/ota/ota_esphome.h"
#include "esphome/components/time/posix_tz.h"
#include "esphome/components/touchscreen/touchscreen.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/application.h"
#include "lite.h"
#include "pico_mqtt.h"
#include "settings.h"
#include "touch_math.h"

namespace lite_setup {

static const char *const LOG = "setup";
static const uint32_t PLACE = 0x200000, SECTOR = 4096, MAGIC = 0x31504457;
using esphome::Color;
using esphome::display::Display;
static uint32_t restart_at = 0;
static touch_setup::Result touch;
static bool touch_known = false;
static esphome::touchscreen::Touchscreen *screen_;

// ---------- Flash memory: magic, length, checksum, then touch and all settings, each ending with a zero ----------
struct Head { uint32_t magic, size, crc; };
static bool load() {
  for (uint32_t at : {PLACE, PLACE + SECTOR}) {
    Head h;
    if (!ESP.flashRead(at, (uint32_t *) &h, sizeof(h)) || h.magic != MAGIC || h.size > SECTOR - sizeof(h) || h.size < sizeof(touch) + 1) continue;
    std::vector<uint32_t> b((h.size + 3) / 4);
    if (!ESP.flashRead(at + sizeof(h), b.data(), b.size() * 4) || crc32(b.data(), h.size) != h.crc) continue;
    const char *p = (const char *) b.data(), *end = p + h.size;
    touch_known = *p++; memcpy(&touch, p, sizeof(touch)); p += sizeof(touch);
    for (int i = 0; i < settings::COUNT && p < end; i++) { std::string s(p, strnlen(p, end - p)); p += s.size() + 1; settings::v[i] = s; }
    return true;
  }
  return false;
}
static bool save(const std::string *n) {
  std::string t(1, touch_known); t.append((const char *) &touch, sizeof(touch));
  for (int i = 0; i < settings::COUNT; i++) { t += n[i]; t += '\0'; }
  Head h{MAGIC, (uint32_t) t.size(), crc32(t.data(), t.size())};
  if (t.size() > SECTOR - sizeof(h)) return false;
  std::vector<uint32_t> b((sizeof(h) + t.size() + 3) / 4);
  memcpy(b.data(), &h, sizeof(h)); memcpy((char *) b.data() + sizeof(h), t.data(), t.size());
  bool ok = true;
  for (uint32_t at : {PLACE, PLACE + SECTOR}) ok = ESP.flashEraseSector(at / SECTOR) && ESP.flashWrite(at, b.data(), b.size() * 4) && ok;
  return ok;
}

static std::string random_text(int n) {
  static const char ABC[] = "abcdefghjkmnpqrstuvwxyz23456789";
  std::string s;
  while ((int) s.size() < n) { uint32_t r = esphome::random_uint32() & 31; if (r < sizeof(ABC) - 1) s += ABC[r]; }
  return s;
}

// ---------- Start ----------
// Is the backlight connected to this pin? The shield pulls its TFT_LED up to 3.3 V with 10 kOhm. So the pin is discharged and let go:
// with the solder bridge it is high again after about 1 us, an open pin stays low much longer. Pin -1: nothing to check, always connected
static bool backlight_connected(int pin) {
  if (pin < 0) return true;
  int high = 0;
  for (int i = 0; i < 8; i++) {
    noInterrupts();
    digitalWrite(pin, LOW); pinMode(pin, OUTPUT); delayMicroseconds(20);
    pinMode(pin, INPUT); delayMicroseconds(20);
    high += digitalRead(pin);
    interrupts();
  }
  pinMode(pin, OUTPUT); digitalWrite(pin, HIGH);
  ESP_LOGI(LOG, "Backlight: %d of 8 high, %s", high, high == 8 ? "connected" : "not connected, always on");
  return high == 8;
}

static void apply(esphome::ESPHomeOTAComponent *ota) {
  using namespace settings;
  load();
  Serial.flush(); Serial.end(); Serial.setRxBufferSize(1024); Serial.begin(115200);   // ESPHome opens it only for sending
  auto &m = pico_mqtt::instance;
  m.configure(v[HOST], atoi(v[PORT].c_str()), v[USER], v[MQTT_PW], v[CLIENT], v[PREFIX]);
  m.set_callbacks([]() { lite::connected(); }, []() { lite::disconnected(); });
  for (const char *s : {"/plan", "/plan/+", "/state/+", "/alive", "/theme", "/reboot"}) m.subscribe(v[PREFIX] + s, [](const std::string &topic, const std::string &t) { lite::on_message(topic, t); });
  lite::prefix = v[PREFIX]; lite::home_name = v[HOME]; lite::lang = v[LANGUAGE] == "en" ? lite::EN : lite::DE;
  lite::publish = [](const std::string &topic, const std::string &t) { return pico_mqtt::instance.publish(topic, t); };
  lite::mqtt_connected = []() { return pico_mqtt::instance.is_connected(); };
  lite::memory = []() { return ESP.getMaxFreeBlockSize(); };
  // Without a password of its own nobody can install anything over Wi-Fi
  ota->set_auth_password(v[OTA_PW].empty() ? random_text(32) : v[OTA_PW]);
  Zone z;
  if (!v[TZ].empty() && parse_zone(v[TZ], z)) {
    using namespace esphome::time;
    ParsedTimezone t{};
    t.std_offset_seconds = z.std_offset; t.dst_offset_seconds = z.dst_offset;
    auto rule = [](const Rule &r) { DSTRule d{}; d.type = DSTRuleType::MONTH_WEEK_DAY; d.month = r.month; d.week = r.week; d.day_of_week = r.day; d.time_seconds = r.seconds; return d; };
    if (z.dst) { t.dst_start = rule(z.start); t.dst_end = rule(z.end); }
    set_global_tz(t);
  }
}
static void start_wifi() {
  if (!settings::configured()) return;
  esphome::wifi::WiFiAP sta;
  sta.set_ssid(settings::v[settings::SSID]); sta.set_password(settings::v[settings::WIFI_PW]);
  esphome::wifi::global_wifi_component->set_sta(sta);
  esphome::wifi::global_wifi_component->enable();
}

// ---------- Setup of the touch: three crosses, see touch_math.h ----------
static int step = -1, count = 0, sum_x = 0, sum_y = 0;
static uint32_t asked = 0;
static void use(const touch_setup::Result &r) {
  screen_->set_swap_xy(r.swap); screen_->set_mirror_x(r.mirror_x); screen_->set_mirror_y(r.mirror_y);
  screen_->set_calibration(r.x_min, r.x_max, r.y_min, r.y_max);
}
static void ask(int n) { step = n; count = sum_x = sum_y = 0; asked = esphome::millis(); lite::dirty = true; }
// While a line comes in over USB nothing may take long, or characters get lost
static bool receiving = false;
static void start_touch(esphome::touchscreen::Touchscreen *t, bool again) {
  screen_ = t;
  if (touch_known && !again) { use(touch); return; }
  screen_->set_swap_xy(false);   // raw values
  ask(0);
}
static void sample(bool pressed, int x, int y) {
  static touch_setup::Point points[3];
  if (pressed) { if (count < 1000) { sum_x += x; sum_y += y; count++; } return; }
  if (count < 3) { count = sum_x = sum_y = 0; return; }
  points[step] = {sum_x / count, sum_y / count};
  ESP_LOGI(LOG, "Cross %d: raw %d, %d", step + 1, points[step].x, points[step].y);
  if (step < 2) { ask(step + 1); return; }
  if (!touch_setup::solve(points, lite::W, lite::H, touch)) { ESP_LOGW(LOG, "The three touches do not fit, once more"); ask(0); return; }
  touch_known = true; use(touch); step = -1; lite::dirty = true;
  ESP_LOGI(LOG, "swap_xy %d, mirror_x %d, mirror_y %d, x %d to %d, y %d to %d", touch.swap, touch.mirror_x, touch.mirror_y, touch.x_min, touch.x_max, touch.y_min, touch.y_max);
  if (!save(settings::v)) ESP_LOGE(LOG, "Not saved");
}

// ---------- USB ----------
static void answer(const std::string &t) { std::string s = "\n@@SETUP " + t + "\n"; Serial.write((const uint8_t *) s.data(), s.size()); }
static std::string values() {
  auto yes = [](bool b) { return b ? "true" : "false"; };
  bool wifi = lite::wifi_ok;
  return std::string("{\"version\":\"") + lite::FIRMWARE + "\",\"ready\":true,\"setup\":" + yes(!settings::configured()) + ",\"wifi\":" + yes(wifi) +
         ",\"ip\":\"" + (wifi ? lite::ip : "") + "\",\"mqtt\":" + yes(lite::mqtt_connected()) + ",\"values\":" + settings::json() + ",\"networks\":[]}";
}
static std::string submit(bool erase, const std::string &body) {
  if (restart_at) return "restarting";
  std::string n[settings::COUNT];
  if (erase) {
    if (!ESP.flashEraseSector(PLACE / SECTOR) || !ESP.flashEraseSector(PLACE / SECTOR + 1)) return "flash";
  } else {
    for (int i = 0; i < settings::COUNT; i++) n[i] = settings::v[i];
    settings::merge(body, n);
    std::string bad = settings::check(n);
    if (!bad.empty()) return bad;
    if (!save(n)) return "flash";
  }
  restart_at = (esphome::millis() + 2500) | 1;
  return "ok";
}
static void draw(esphome::display::Display &it);
// Picture of the screen over USB: draws it once more in strips of eight lines, RGB332 like on the display, and sends them as base64
struct Picture : public Display {
  uint8_t line[lite::W * 8]; int top = 0;
  void draw_pixel_at(int x, int y, Color c) override { if (x >= 0 && x < lite::W && y >= top && y < top + 8) line[(y - top) * lite::W + x] = (c.r & 0xE0) | (c.g & 0xE0) >> 3 | c.b >> 6; }
  esphome::display::DisplayType get_display_type() override { return esphome::display::DISPLAY_TYPE_COLOR; }
  int get_width() override { return lite::W; }
  int get_height() override { return lite::H; }
  void update() override {}
 protected:
  int get_width_internal() override { return lite::W; }
  int get_height_internal() override { return lite::H; }
};
static void shot() {
  auto *p = new (std::nothrow) Picture();
  if (!p) { answer("memory"); return; }
  answer("shot 240 320");
  for (p->top = 0; p->top < lite::H; p->top += 8) {
    memset(p->line, 0, sizeof(p->line)); draw(*p);
    for (int i = 0; i < 8; i++) { std::string t = esphome::base64_encode(p->line + i * lite::W, lite::W) + "\n"; Serial.write((const uint8_t *) t.data(), t.size()); }
    esphome::App.feed_wdt(); yield();
  }
  delete p;
}
static void command(const std::string &line) {
  if (line == "setup values") answer(values());
  else if (line == "setup erase") answer(submit(true, ""));
  else if (line.rfind("setup save ", 0) == 0) {
    size_t gap = line.find(' ', 11);
    if (gap == std::string::npos || (size_t) atoi(line.c_str() + 11) != line.size() - gap - 1) answer("length");
    else answer(submit(false, line.substr(gap + 1)));
  } else if (line == "shot") shot();
  else if (line.rfind("tap ", 0) == 0) {   // like a finger
    int x, y;
    if (sscanf(line.c_str() + 4, "%d %d", &x, &y) == 2 && step < 0) { lite::touched(x, y); lite::released(); answer("ok"); }
  } else if (line == "memory") {
    char b[80]; snprintf(b, sizeof(b), "free %u, largest %u, fragments %u %%", ESP.getFreeHeap(), ESP.getMaxFreeBlockSize(), ESP.getHeapFragmentation()); answer(b);
  }
}

static void loop() {
  static std::string line; static bool too_long = false;
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') { if (line.size() < 4000) line += (char) c; else too_long = true; continue; }
    if (!too_long && !line.empty()) command(line);
    std::fill(line.begin(), line.end(), 0);   // may hold passwords
    line.clear(); line.shrink_to_fit(); too_long = false;
  }
  receiving = !line.empty();
  if (receiving) return;
  if (step >= 0 && esphome::millis() - asked > 60000) { step = -1; if (touch_known) use(touch); lite::dirty = true; }   // nobody there: the values from before
  if (restart_at && (int32_t) (esphome::millis() - restart_at) >= 0) esphome::App.safe_reboot();
  pico_mqtt::instance.loop(esphome::wifi::global_wifi_component->is_connected());
  lite::loop();
}

static void draw(esphome::display::Display &it) {
  using namespace lite;
  if (step >= 0) {
    int x = step == 1 ? W - 1 - touch_setup::EDGE : touch_setup::EDGE, y = step == 2 ? H - 1 - touch_setup::EDGE : touch_setup::EDGE;
    it.filled_rectangle(0, 0, W, H, Color(0xFFFFFF));
    it.filled_rectangle(x - 20, y - 1, 41, 3, Color(0xD02020)); it.filled_rectangle(x - 1, y - 20, 3, 41, Color(0xD02020));
    const char *t[] = {"Touch einrichten", "Kreuz antippen", "", "Touch setup", "Tap the cross"};
    for (int i = 0; i < 5; i++) it.print(W / 2, 110 + i * 22, fonts.text, Color(0), TextAlign::TOP_CENTER, t[i]);
    return;
  }
  if (!settings::configured()) {
    it.print(W / 2, 30, fonts.title, Color(0xFFFFFF), TextAlign::TOP_CENTER, "Einrichten · Setup");
    const char *t[] = {"Per USB am Computer:", "Over USB, on a computer:", "", "github.com/RaspiLED/", "fhem-walldisplay"};
    for (int i = 0; i < 5; i++) it.print(W / 2, 90 + i * 24, fonts.text, Color(i > 2 ? 0xFFC04D : 0xFFFFFF), TextAlign::TOP_CENTER, t[i]);
    return;
  }
  lite::draw(it);
}

}  // namespace lite_setup
