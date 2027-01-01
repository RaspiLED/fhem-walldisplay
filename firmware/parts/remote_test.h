// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Test access over the home network: screenshots in strips, calling pages, simulated taps.
// Only compiled in when remote_test is enabled, and even then the server runs only while debug is
// switched on: over MQTT (<p>/debug) or over the USB cable ("debug 15"). At most 60 minutes, off
// after every restart. Everything except /start and /info also needs the test mode. In test mode commands are only logged, never sent. It ends by itself.
// The guest page shows a password: the device itself refuses pictures and texts of it.
#include "rooms.h"
#include "self_test.h"
#include "settings.h"

namespace remote_test {
#ifndef USE_REMOTE_TEST
static void setup(lv_obj_t *) {}
static void loop() {}
#else
}  // namespace remote_test
#include <esp_http_server.h>
#include <esp_random.h>
#include <esp_heap_caps.h>
#include <freertos/semphr.h>
#include "esphome/components/hmac_sha256/hmac_sha256.h"
namespace remote_test {

static const char *const LOG = "remote_test";
static const uint32_t DURATION_MS = 5 * 60 * 1000;
static const int MAX_STRIP = 20;

struct Job { std::string path, query, body, out; int code = 200; bool binary = false; volatile bool pending = false; };
static Job job;
static SemaphoreHandle_t done;
static char nonce[33] = "";
static uint32_t nonce_at = 0;
static lv_obj_t *guest, *mark;
static lv_indev_t *finger;
static httpd_handle_t server;
static uint32_t debug_ends = 0;
static uint32_t ends = 0, tap_ms = 0, tap_until = 0;   // tap_ms: waits for LVGL to look at the finger, tap_until: it is down
static int tap_x = 0, tap_y = 0;

// ---------- Main loop side ----------
static bool guest_visible() {
  if (rooms::tile == rooms::HOME) return true;
  lv_area_t a; lv_obj_get_coords(guest, &a);
  return a.x2 >= 0 && a.x1 < rooms::width() && a.y2 >= 0 && a.y1 < rooms::height();
}

static void read_finger(lv_indev_t *, lv_indev_data_t *d) {
  d->point.x = tap_x; d->point.y = tap_y;
  // The time runs from the first look. While a page is drawn nobody looks, and a short tap would be over before it is seen
  if (tap_ms) { tap_until = (esphome::millis() + tap_ms) | 1; tap_ms = 0; }
  if (tap_until && (int32_t) (tap_until - esphome::millis()) <= 0) tap_until = 0;
  d->state = tap_until ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void need_finger() {
  if (finger) return;
  finger = lv_indev_create();
  lv_indev_set_type(finger, LV_INDEV_TYPE_POINTER); lv_indev_set_read_cb(finger, read_finger);
}
static void drop_finger() { tap_ms = tap_until = 0; if (finger) { lv_indev_delete(finger); finger = nullptr; } }

static void start() {
  ends = (esphome::millis() + DURATION_MS) | 1;
  if (rooms::test_mode) return;
  rooms::wake();
  rooms::test_log.clear(); rooms::test_mode = true;
  need_finger();
  // Visible mark: red frame and "TEST", lets touches through
  mark = rooms::box(lv_layer_top(), 0, 0, rooms::width(), rooms::height());
  lv_obj_set_style_border_width(mark, 2, 0); lv_obj_set_style_border_color(mark, lv_color_hex(0xFF3030), 0);
  lv_obj_t *l = rooms::label(mark, "TEST", rooms::fonts.small);
  lv_obj_set_style_bg_color(l, lv_color_hex(0xFF3030), 0); lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(l, 4, 0); lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 0);
  ESP_LOGW(LOG, "Test mode on, commands are not sent");
}

static void stop() {
  if (!rooms::test_mode) return;
  drop_finger(); ends = 0;
  if (mark) { rooms::forget(mark); lv_obj_delete(mark); mark = nullptr; }
  rooms::end_test();   // drops collected climate values before commands are sent again
  ESP_LOGW(LOG, "Test mode off");
}

static int arg(const char *name, int otherwise) {
  char v[16];
  return httpd_query_key_value(job.query.c_str(), name, v, sizeof(v)) == ESP_OK ? atoi(v) : otherwise;
}
static std::string arg_text(const char *name) {
  char v[24];
  return httpd_query_key_value(job.query.c_str(), name, v, sizeof(v)) == ESP_OK ? v : "";
}

// Lets LVGL draw one strip again and copies the pixels just before they go to the display.
static int strip_y, strip_h;
static void copy_pixels(lv_event_t *e) {
  auto *disp = (lv_display_t *) lv_event_get_target(e);
  auto *a = (const lv_area_t *) lv_event_get_param(e);
  lv_draw_buf_t *b = lv_display_get_buf_active(disp);
  if (!a || !b) return;
  uint32_t stride = b->header.stride;
  const int W = rooms::width();
  for (int y = std::max<int>(a->y1, strip_y); y <= std::min<int>(a->y2, strip_y + strip_h - 1); y++) {
    int x1 = std::max<int>(a->x1, 0), x2 = std::min<int>(a->x2, W - 1);
    if (x2 < x1) continue;
    memcpy(&job.out[((y - strip_y) * W + x1) * 2], b->data + (y - a->y1) * stride + (x1 - a->x1) * 2, (x2 - x1 + 1) * 2);
  }
}
static void shot() {
  const int W = rooms::width(), H = rooms::height();
  strip_y = arg("y", 0); strip_h = arg("h", MAX_STRIP);
  if (strip_y < 0 || strip_h < 1 || strip_h > MAX_STRIP || strip_y + strip_h > H) { job.code = 400; return; }
  lv_display_t *d = lv_display_get_default();
  lv_refr_now(d);   // everything still waiting first
  if (guest_visible()) { job.code = 403; job.out = "guest page"; return; }
  job.out.assign(W * strip_h * 2, 0); job.binary = true;
  lv_area_t a = {0, strip_y, W - 1, strip_y + strip_h - 1};
  lv_display_add_event_cb(d, copy_pixels, LV_EVENT_FLUSH_START, nullptr);
  lv_obj_invalidate_area(lv_screen_active(), &a);
  lv_refr_now(d);
  lv_display_remove_event_cb_with_user_data(d, copy_pixels, nullptr);
}

// Every visible text with its position, to find cut off texts
static void collect(lv_obj_t *o) {
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) || o == guest) return;
  if (lv_obj_check_type(o, &lv_label_class)) {
    lv_area_t a, p; lv_obj_get_coords(o, &a); lv_obj_get_coords(lv_obj_get_parent(o), &p);
    std::string t = lv_label_get_text(o);
    if (a.x2 >= 0 && a.x1 < rooms::width() && !t.empty()) {
      char b[64]; snprintf(b, sizeof(b), "%d %d %d %d | %d %d | ", (int) a.x1, (int) a.y1, (int) a.x2, (int) a.y2, (int) p.x1, (int) p.x2);
      job.out += b + t + "\n";
    }
  }
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) collect(lv_obj_get_child(o, i));
}

static void handle() {
  job.code = 200; job.out = "ok"; job.binary = false;
  const std::string &p = job.path;
  if (p == "/start") { start(); return; }
  if (p == "/info") {
    char b[256];
    snprintf(b, sizeof(b), "{\"test\":%s,\"left\":%d,\"tile\":%d,\"room\":%d,\"rooms\":%d,\"heap\":%u,\"heap_min\":%u,\"block\":%u,\"uptime\":%u,\"width\":%d,\"height\":%d}",
             rooms::test_mode ? "true" : "false", rooms::test_mode ? (int) (ends - esphome::millis()) / 1000 : 0, rooms::tile, rooms::view.room,
             (int) rooms::plan.rooms.size(), (unsigned) esp_get_free_heap_size(), (unsigned) esp_get_minimum_free_heap_size(),
             (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_8BIT), (unsigned) (esphome::millis() / 1000), rooms::width(), rooms::height());
    job.out = b; return;
  }
  if (!rooms::test_mode) { job.code = 409; job.out = "test mode is off"; return; }
  if (p == "/stop") stop();
  else if (p == "/shot") shot();
  else if (p == "/texts") {
    if (guest_visible()) { job.code = 403; job.out = "guest page"; return; }
    job.out.clear(); collect(lv_screen_active());
  }
  else if (p == "/go") {
    if (self_test::running()) { job.code = 409; job.out = "self test is running"; return; }
    int r = arg("room", -1), f = arg("floor", -2), t = arg("tile", -1), n = rooms::plan.rooms.size();
    if (r >= n || r == rooms::plan.monitor || f >= (int) rooms::plan.floors.size() || t >= rooms::N_TILES) { job.code = 400; return; }
    if (r >= 0) t = rooms::ROOM;
    if (f >= -1) t = rooms::LIST;
    if (t >= 0) rooms::show_tile(t);
    if (r >= 0) rooms::open_room(r);
    if (f >= -1) rooms::choose_floor(f);
  }
  else if (p == "/tap") {
    tap_x = std::clamp(arg("x", 0), 0, rooms::width() - 1); tap_y = std::clamp(arg("y", 0), 0, rooms::height() - 1);
    tap_ms = std::clamp(arg("ms", 100), 50, 2000);
  }
  else if (p == "/lang") {
    std::string l = arg_text("l");
    if (l != "de" && l != "en") { job.code = 400; return; }
    rooms::set_lang(l == "de" ? rooms::DE : rooms::EN);
  }
  else if (p == "/state") rooms::on_state(arg_text("id"), job.body);
  else if (p == "/log") {
    job.out.clear();
    for (auto &s : rooms::test_log) job.out += s + "\n";
    rooms::test_log.clear();
  }
  else { job.code = 404; job.out = "unknown"; }
}

static esp_err_t request(httpd_req_t *r);
static void set_debug(bool on, int minutes);

static void loop() {
  uint32_t now = esphome::millis();
  if (job.pending) { handle(); job.pending = false; xSemaphoreGive(done); return; }
  if (rooms::test_mode && (int32_t) (now - ends) >= 0) stop();
  if (server && (int32_t) (now - debug_ends) >= 0) set_debug(false, 0);
  rooms::debug_left = server ? std::max(1, (int) (debug_ends - now) / 1000) : 0;
  self_test::loop();
}

// ---------- Web server side, its own task: never touches LVGL ----------
static void new_nonce() {
  static const char *const HEX = "0123456789abcdef";
  for (int i = 0; i < 32; i++) nonce[i] = HEX[esp_random() & 15];
  nonce[32] = 0; nonce_at = esphome::millis();
}
// X-Auth = HMAC-SHA256(password, nonce \n uri \n body). Each nonce is good for one request.
static bool allowed(httpd_req_t *r, const std::string &body) {
  char sent[65] = "", used[33];
  strcpy(used, nonce); nonce[0] = 0;
  if (!used[0] || esphome::millis() - nonce_at > 30000) return false;
  if (httpd_req_get_hdr_value_str(r, "X-Auth", sent, sizeof(sent)) != ESP_OK || strlen(sent) != 64) return false;
  std::string m = std::string(used) + "\n" + r->uri + "\n" + body;
  esphome::hmac_sha256::HmacSHA256 h;
  const std::string &key = settings::test_key;
  h.init(key.data(), key.size());
  h.add(m.data(), m.size()); h.calculate();
  char want[65]; h.get_hex(want);
  uint8_t diff = 0;
  for (int i = 0; i < 64; i++) diff |= want[i] ^ sent[i];
  return diff == 0;
}
static esp_err_t answer(httpd_req_t *r, const char *status, const char *data, size_t n) {
  httpd_resp_set_status(r, status);
  httpd_resp_set_hdr(r, "X-Nonce", nonce);
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_send(r, data, n);
}
static esp_err_t request(httpd_req_t *r) {
  std::string uri = r->uri, body;
  if (uri == "/nonce") { new_nonce(); return answer(r, "200 OK", "", 0); }
  if (r->content_len > rooms::MAX_BYTES) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "size");
  body.resize(r->content_len);
  for (size_t at = 0; at < body.size();) {
    int n = httpd_req_recv(r, &body[at], body.size() - at);
    if (n <= 0) return ESP_FAIL;
    at += n;
  }
  if (!allowed(r, body)) { vTaskDelay(pdMS_TO_TICKS(500)); new_nonce(); return answer(r, "401 Unauthorized", "", 0); }
  new_nonce();
  if (job.pending) return answer(r, "503 Service Unavailable", "", 0);
  xSemaphoreTake(done, 0);
  size_t q = uri.find('?');
  job.path = uri.substr(0, q); job.query = q == std::string::npos ? "" : uri.substr(q + 1); job.body = body;
  job.pending = true;
  if (xSemaphoreTake(done, pdMS_TO_TICKS(4000)) != pdTRUE) return answer(r, "504 Gateway Timeout", "", 0);
  httpd_resp_set_type(r, job.binary ? "application/octet-stream" : "text/plain; charset=utf-8");
  const char *st = job.code == 200 ? "200 OK" : job.code == 400 ? "400 Bad Request" : job.code == 403 ? "403 Forbidden" : job.code == 409 ? "409 Conflict" : "404 Not Found";
  esp_err_t e = answer(r, st, job.out.data(), job.out.size());
  std::string().swap(job.out);
  return e;
}

static void set_debug(bool on, int minutes) {
  if (on && minutes < 1) return;
  if (!on) {
    stop(); nonce[0] = 0;
    if (server) { httpd_stop(server); server = nullptr; ESP_LOGW(LOG, "Debug off"); }
  } else {
    debug_ends = esphome::millis() + std::min(minutes, 60) * 60000U;
    if (!server) {
      httpd_config_t c = HTTPD_DEFAULT_CONFIG();
      c.server_port = REMOTE_TEST_PORT; c.stack_size = 6144; c.max_open_sockets = 2; c.lru_purge_enable = true;
      c.recv_wait_timeout = 2; c.send_wait_timeout = 2; c.uri_match_fn = httpd_uri_match_wildcard;
      if (httpd_start(&server, &c) != ESP_OK) { server = nullptr; ESP_LOGE(LOG, "Server not started"); return; }
      static httpd_uri_t get, post;
      get.uri = post.uri = "/*"; get.handler = post.handler = request; get.method = HTTP_GET; post.method = HTTP_POST;
      httpd_register_uri_handler(server, &get); httpd_register_uri_handler(server, &post);
    }
    ESP_LOGW(LOG, "Debug on for %d minutes", std::min(minutes, 60));
  }
  rooms::debug_left = server ? (int) (debug_ends - esphome::millis()) / 1000 : 0;
  rooms::info_due = true;
}

static void setup(lv_obj_t *guest_tile) {
  guest = guest_tile; done = xSemaphoreCreateBinary();
  rooms::on_debug = set_debug;
  rooms::on_test = self_test::on_test;
  self_test::begin = start;
  self_test::end = []() { if (rooms::test_mode) stop(); else drop_finger(); rooms::show_tile(rooms::LIST); };
  self_test::press = [](lv_obj_t *o, int ms) {   // a hidden or covered key gets no touch, just like with a real finger
    need_finger();
    lv_area_t a; lv_obj_get_coords(o, &a);
    tap_x = std::clamp<int>((a.x1 + a.x2) / 2, 0, rooms::width() - 1); tap_y = std::clamp<int>((a.y1 + a.y2) / 2, 0, rooms::height() - 1);
    tap_ms = ms;
  };
  self_test::lifted = []() { return !tap_ms && !tap_until; };
}
#endif
}  // namespace remote_test
