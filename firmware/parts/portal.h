// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Setup without building the firmware: the display opens its own Wi-Fi with a new random password and shows both as
// a QR code. The page at http://192.168.4.1 takes Wi-Fi, MQTT and the other settings. Only reachable in this mode,
// never over the home network. It starts if nothing is set up yet, if the first connection fails after saving,
// or when enter() is called (long press of the key on the board).
#include <esp_event.h>
#include <esp_http_server.h>
#include <esp_mac.h>
#include <esp_netif.h>
#include <esp_random.h>
#include <esp_wifi.h>
#include <lwip/sockets.h>
#include <nvs.h>
#include "esphome/components/esphome/ota/ota_esphome.h"
#include "esphome/components/mqtt/mqtt_client.h"
#include "esphome/components/time/posix_tz.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/application.h"
#include "rooms.h"
#include "settings.h"
#include "page.h"

namespace portal {

static const char *const LOG = "portal", *const SPACE = "wdsetup";
static const uint32_t GIVE_UP_MS = 120000, CLOSE_MS = 10 * 60000;
static bool active = false, fresh = false;
static volatile bool ready = false, drawn = false;
static volatile uint32_t restart_at = 0, last_use = 0;
static std::string ap_ssid, ap_password, networks = "[]";
static lv_obj_t *screen, *hint;

// ---------- Flash memory ----------
static bool flag(const char *name) {
  nvs_handle_t h; uint8_t x = 0;
  if (nvs_open(SPACE, NVS_READONLY, &h) != ESP_OK) return false;
  nvs_get_u8(h, name, &x); nvs_close(h); return x;
}
static bool set_flag(const char *name, bool on) {
  nvs_handle_t h;
  if (nvs_open(SPACE, NVS_READWRITE, &h) != ESP_OK) return false;
  bool ok = nvs_set_u8(h, name, on) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h); return ok;
}
static void load() {
  if (!flag("saved")) return;
  nvs_handle_t h;
  if (nvs_open(SPACE, NVS_READONLY, &h) != ESP_OK) return;
  for (int i = 0; i < settings::COUNT; i++) {
    size_t n = 0;
    if (nvs_get_str(h, settings::FIELDS[i].name, nullptr, &n) != ESP_OK || !n) continue;
    std::string s(n, 0);
    if (nvs_get_str(h, settings::FIELDS[i].name, &s[0], &n) == ESP_OK) { s.resize(n - 1); settings::v[i] = s; }
  }
  nvs_close(h);
}
static bool save(const std::string *n) {
  nvs_handle_t h;
  if (nvs_open(SPACE, NVS_READWRITE, &h) != ESP_OK) return false;
  bool ok = true;
  for (int i = 0; i < settings::COUNT; i++) ok = ok && nvs_set_str(h, settings::FIELDS[i].name, n[i].c_str()) == ESP_OK;
  ok = ok && nvs_set_u8(h, "fresh", 1) == ESP_OK && nvs_set_u8(h, "saved", 1) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h); return ok;
}
static bool erase() {
  nvs_handle_t h;
  if (nvs_open(SPACE, NVS_READWRITE, &h) != ESP_OK) return false;
  bool ok = nvs_erase_all(h) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h); return ok;
}

// ---------- Normal start ----------
static std::string random_text(int n) {
  static const char ABC[] = "abcdefghjkmnpqrstuvwxyz23456789";   // nothing that looks alike
  std::string s;
  while ((int) s.size() < n) { uint32_t r = esp_random() & 31; if (r < sizeof(ABC) - 1) s += ABC[r]; }
  return s;
}

// Before MQTT starts, because its topics depend on the settings
static void apply(esphome::mqtt::MQTTClientComponent *mqtt, esphome::ESPHomeOTAComponent *ota) {
  using namespace settings;
  load();
  mqtt->set_broker_address(v[HOST]); mqtt->set_broker_port(atoi(v[PORT].c_str()));
  mqtt->set_username(v[USER]); mqtt->set_password(v[MQTT_PW]);
  mqtt->set_client_id(v[CLIENT]); mqtt->set_topic_prefix(v[PREFIX]);
  std::string status = v[PREFIX] + "/status";
  mqtt->set_birth_message({status, "online", 0, true});
  mqtt->set_last_will({status, "offline", 0, true});
  mqtt->set_shutdown_message({status, "offline", 0, true});
  // Without a password of its own nobody can install anything over Wi-Fi
  ota->set_auth_password(v[OTA_PW].empty() ? random_text(32) : v[OTA_PW]);
  test_key = v[TEST_PW].empty() ? random_text(32) : v[TEST_PW];
  rooms::lang = v[LANGUAGE] == "en" ? rooms::EN : rooms::DE;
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

static void enter() { set_flag("setup", true); esphome::App.safe_reboot(); }

// Used by the web page and over USB (parts/usb.h). Returns "ok" or what is wrong, mostly the name of a field.
static std::string submit(const std::string &what, const std::string &body) {
  if (restart_at) return "restarting";
  if (what == "/erase") {
    if (!erase()) return "flash";
  } else if (what == "/save") {
    std::string n[settings::COUNT];
    for (int i = 0; i < settings::COUNT; i++) n[i] = settings::v[i];
    settings::merge(body, n);
    std::string bad = settings::check(n);
    if (!bad.empty()) return bad;
    if (!save(n)) return "flash";
  } else return "";
  restart_at = (esphome::millis() + 2500) | 1;
  return "ok";
}

// ---------- Web page, runs in the task of the web server ----------
static esp_err_t get(httpd_req_t *r) {
  last_use = esphome::millis();
  std::string u = r->uri;
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  if (u == "/") { httpd_resp_set_type(r, "text/html; charset=utf-8"); return httpd_resp_send(r, PAGE, sizeof(PAGE) - 1); }
  if (u == "/values") {
    std::string j = "{\"values\":" + settings::json() + ",\"networks\":" + networks + "}";
    httpd_resp_set_type(r, "application/json"); return httpd_resp_send(r, j.data(), j.size());
  }
  // Everything else leads to the page. Phones notice this and open it by themselves.
  httpd_resp_set_status(r, "302 Found"); httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
  return httpd_resp_send(r, "", 0);
}
static esp_err_t post(httpd_req_t *r) {
  last_use = esphome::millis();
  auto say = [&](const char *status, const char *t) { httpd_resp_set_status(r, status); httpd_resp_set_type(r, "text/plain"); return httpd_resp_sendstr(r, t); };
  if (r->content_len > 6000) return say("400 Bad Request", "size");
  std::string body(r->content_len, 0), u = r->uri;
  for (size_t at = 0; at < body.size();) {
    int n = httpd_req_recv(r, &body[at], body.size() - at);
    if (n <= 0) return ESP_FAIL;
    at += n;
  }
  std::string e = submit(u, body);
  return say(e == "ok" ? "200 OK" : e == "restarting" ? "409 Conflict" : e == "flash" ? "500 Internal Server Error" : e.empty() ? "404 Not Found" : "400 Bad Request", e.c_str());
}

// Answers every name with the address of the display, so that phones find the page
static void answer_names() {
  int s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(53); a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (s < 0 || ::bind(s, (sockaddr *) &a, sizeof(a)) < 0) { ESP_LOGE(LOG, "No DNS"); vTaskDelete(nullptr); return; }
  static uint8_t b[320];
  for (;;) {
    sockaddr_in from{}; socklen_t fl = sizeof(from);
    int n = recvfrom(s, b, 256, 0, (sockaddr *) &from, &fl);
    if (n < 17 || (b[2] & 0xF8) || b[4] || b[5] != 1) continue;   // only plain questions
    int p = 12;
    while (p < n && b[p] && b[p] < 64) p += b[p] + 1;
    if (p + 5 > n || b[p]) continue;
    bool ipv4 = b[p + 1] == 0 && b[p + 2] == 1;
    p += 5;
    b[2] = 0x84 | (b[2] & 1); b[3] = 0; memset(b + 6, 0, 6); b[7] = ipv4;
    if (ipv4) { static const uint8_t A[] = {0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 168, 4, 1}; memcpy(b + p, A, sizeof(A)); p += sizeof(A); }
    sendto(s, b, p, 0, (sockaddr *) &from, fl);
  }
}

static bool start_server() {
  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.stack_size = 8192; c.max_open_sockets = 4; c.lru_purge_enable = true; c.uri_match_fn = httpd_uri_match_wildcard;
  httpd_handle_t server;
  if (httpd_start(&server, &c) != ESP_OK) { ESP_LOGE(LOG, "Server not started"); return false; }
  static httpd_uri_t g, p;
  g.uri = p.uri = "/*"; g.handler = get; p.handler = post; g.method = HTTP_GET; p.method = HTTP_POST;
  httpd_register_uri_handler(server, &g); httpd_register_uri_handler(server, &p);
  return true;
}

static void scan_done(void *, esp_event_base_t, int32_t, void *) {
  uint16_t n = 20;
  static wifi_ap_record_t found[20];
  if (esp_wifi_scan_get_ap_records(&n, found) != ESP_OK) return;
  std::string j, seen = "\n";
  for (int i = 0; i < n; i++) {
    std::string s = (const char *) found[i].ssid;
    if (s.empty() || seen.find("\n" + s + "\n") != std::string::npos) continue;
    seen += s + "\n"; j += (j.empty() ? "" : ",") + settings::json_text(s);
  }
  networks = "[" + j + "]";
}

static void task(void *) {
  esp_netif_init(); esp_event_loop_create_default();   // harmless if already done
  esp_netif_t *ap = esp_netif_create_default_wifi_ap(); esp_netif_create_default_wifi_sta();
  wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  init.nvs_enable = 0;
  bool ok = esp_wifi_init(&init) == ESP_OK && esp_wifi_set_mode(WIFI_MODE_STA) == ESP_OK && esp_wifi_start() == ESP_OK;
  // Names for the list on the page. Read inside the event, because ESPHome takes the results from the driver right after it
  esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_SCAN_DONE, scan_done, nullptr);
  if (ok) esp_wifi_scan_start(nullptr, true);
  esp_event_handler_unregister(WIFI_EVENT, WIFI_EVENT_SCAN_DONE, scan_done);
  uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
  char name[24]; snprintf(name, sizeof(name), "WallDisplay-%02X%02X", mac[4], mac[5]);
  ap_ssid = name; ap_password = random_text(10);   // the radio is on, so the random numbers are good
  wifi_config_t c{};
  strcpy((char *) c.ap.ssid, name); strcpy((char *) c.ap.password, ap_password.c_str());
  c.ap.ssid_len = strlen(name); c.ap.channel = 6; c.ap.max_connection = 2; c.ap.authmode = WIFI_AUTH_WPA2_PSK;
  uint8_t offer = 2;   // hand out the display itself as name server
  esp_netif_dns_info_t dns{}; dns.ip.type = ESP_IPADDR_TYPE_V4; dns.ip.u_addr.ip4.addr = esp_ip4addr_aton("192.168.4.1");
  ok = ok && esp_wifi_set_mode(WIFI_MODE_APSTA) == ESP_OK && esp_wifi_set_config(WIFI_IF_AP, &c) == ESP_OK;
  esp_netif_dhcps_stop(ap);
  esp_netif_dhcps_option(ap, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offer, sizeof(offer));
  esp_netif_set_dns_info(ap, ESP_NETIF_DNS_MAIN, &dns);
  esp_netif_dhcps_start(ap);
  ok = ok && start_server();
  if (!ok) { ESP_LOGE(LOG, "Setup Wi-Fi not started"); restart_at = (esphome::millis() + 5000) | 1; vTaskDelete(nullptr); return; }
  ESP_LOGI(LOG, "Setup Wi-Fi %s is open, %u bytes free", name, (unsigned) esp_get_free_heap_size());
  last_use = esphome::millis(); ready = true;
  answer_names();
}

// ---------- Main loop side ----------
static void draw() {
  screen = rooms::box(lv_layer_top(), 0, 0, lv_pct(100), lv_pct(100));
  lv_obj_set_style_bg_color(screen, lv_color_white(), 0); lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_top(screen, std::max(0, (rooms::height() - rooms::px(320)) / 2), 0);
  lv_obj_add_flag(screen, LV_OBJ_FLAG_CLICKABLE);   // nothing below reacts to touches
  auto line = [](int y, const lv_font_t *f, const std::string &t) {
    lv_obj_t *l = rooms::label_at(screen, f, LV_ALIGN_TOP_MID, 0, rooms::px(y));
    lv_obj_set_style_text_color(l, lv_color_black(), 0); lv_label_set_text(l, t.c_str()); return l;
  };
  line(6, rooms::fonts.title, "Einrichten · Setup");
  if (!ready) { hint = line(140, nullptr, "..."); return; }
  lv_obj_t *q = lv_qrcode_create(screen);
  lv_qrcode_set_size(q, rooms::px(148)); lv_qrcode_set_dark_color(q, lv_color_black()); lv_qrcode_set_light_color(q, lv_color_white());
  std::string t = "WIFI:T:WPA;S:" + ap_ssid + ";P:" + ap_password + ";;";
  lv_qrcode_update(q, t.data(), t.size()); lv_obj_align(q, LV_ALIGN_TOP_MID, 0, rooms::px(32));
  line(188, nullptr, "1. WLAN / Wi-Fi"); line(208, rooms::fonts.title, ap_ssid); line(228, rooms::fonts.title, ap_password);
  line(258, nullptr, "2. Browser"); line(278, rooms::fonts.title, "192.168.4.1");
  hint = line(300, nullptr, "");
}

static void start() {
  bool wanted = flag("setup");
  if (wanted) set_flag("setup", false);
  fresh = flag("fresh");
  active = wanted || !settings::configured();
  if (!active) {
    esphome::wifi::WiFiAP sta;
    sta.set_ssid(settings::v[settings::SSID]); sta.set_password(settings::v[settings::WIFI_PW]);
    esphome::wifi::global_wifi_component->set_sta(sta);
    esphome::wifi::global_wifi_component->enable();
    esphome::mqtt::global_mqtt_client->enable();
    return;
  }
  draw();
  xTaskCreate(task, "portal", 6144, nullptr, 1, nullptr);
}

static void loop() {
  uint32_t now = esphome::millis();
  if (!active) {
    if (restart_at && (int32_t) (now - restart_at) >= 0) esphome::App.safe_reboot();   // saved over USB
    if (!fresh || restart_at) return;
    if (esphome::wifi::global_wifi_component->is_connected()) { fresh = false; set_flag("fresh", false); }
    else if (now > GIVE_UP_MS) { ESP_LOGW(LOG, "Wi-Fi not reached, back to setup"); enter(); }
    return;
  }
  if (ready && !drawn) { drawn = true; rooms::forget(screen); lv_obj_delete(screen); draw(); }
  if (restart_at) {
    static bool shown = false;
    if (!shown && ready) { shown = true; lv_label_set_text(hint, "OK ..."); }
    if ((int32_t) (now - restart_at) >= 0) esphome::App.safe_reboot();
  } else if (ready && settings::configured() && (int32_t) (now - last_use) > (int32_t) CLOSE_MS) esphome::App.safe_reboot();   // nobody there: back to normal
}

}  // namespace portal
