// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Settings of this one display. The built-in values come from the YAML files. Once something was saved on the
// setup page (parts/portal.h), the saved values in the flash memory count instead.
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

namespace settings {

enum Key { SSID, WIFI_PW, HOST, PORT, USER, MQTT_PW, CLIENT, PREFIX, HOME, TZ, SOURCE, LANGUAGE,
           GUEST_SSID, GUEST_PW, GUEST_MIN, OTA_PW, TEST_PW, COUNT };
struct Field { const char *name; bool secret; int max; };
static const Field FIELDS[COUNT] = {
    {"ssid", false, 32}, {"wifi_pw", true, 64}, {"host", false, 100}, {"port", false, 5}, {"user", false, 64}, {"mqtt_pw", true, 100},
    {"client", false, 32}, {"prefix", false, 48}, {"home", false, 16}, {"tz", false, 60}, {"source", false, 60}, {"lang", false, 2},
    {"guest_ssid", false, 32}, {"guest_pw", true, 1200}, {"guest_min", false, 4}, {"ota_pw", true, 64}, {"test_pw", true, 64}};

static std::string v[COUNT];
static std::string test_key;   // password for the test access, random if none was set
static bool configured() { return !v[SSID].empty() && !v[HOST].empty(); }

// "a=1&b=x%20y" -> {a: "1", b: "x y"}
static std::map<std::string, std::string> parse_form(const std::string &body) {
  auto decode = [](const std::string &s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
      if (s[i] == '+') o += ' ';
      else if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char) s[i + 1]) && isxdigit((unsigned char) s[i + 2])) {
        o += (char) strtol(s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2;
      } else o += s[i];
    }
    return o;
  };
  std::map<std::string, std::string> m;
  for (size_t at = 0; at < body.size();) {
    size_t end = std::min(body.find('&', at), body.size()), eq = body.find('=', at);
    if (eq < end) m[decode(body.substr(at, eq - at))] = decode(body.substr(eq + 1, end - eq - 1));
    at = end + 1;
  }
  return m;
}

static bool only(const std::string &s, const char *more) {
  for (char c : s) if (!isalnum((unsigned char) c) && !strchr(more, c)) return false;
  return true;
}
static bool in_range(const std::string &s, int lo, int hi) {
  if (s.empty() || s.size() > 5) return false;
  for (char c : s) if (!isdigit((unsigned char) c)) return false;
  int n = atoi(s.c_str()); return n >= lo && n <= hi;
}

// Name of the first wrong field or "" if everything fits
static std::string check(const std::string *n) {
  for (int i = 0; i < COUNT; i++) {
    if ((int) n[i].size() > FIELDS[i].max) return FIELDS[i].name;
    for (char c : n[i]) if ((unsigned char) c < 32 || c == 127) return FIELDS[i].name;
  }
  if (n[SSID].empty()) return "ssid";
  if (!n[WIFI_PW].empty() && n[WIFI_PW].size() < 8) return "wifi_pw";
  if (n[HOST].empty() || !only(n[HOST], ".-:")) return "host";
  if (!in_range(n[PORT], 1, 65535)) return "port";
  if (n[CLIENT].empty() || !only(n[CLIENT], "_-")) return "client";
  if (n[PREFIX].empty() || !only(n[PREFIX], "_-/") || n[PREFIX].front() == '/' || n[PREFIX].back() == '/') return "prefix";
  if (n[LANGUAGE] != "de" && n[LANGUAGE] != "en") return "lang";
  if (!in_range(n[GUEST_MIN], 0, 1439)) return "guest_min";
  if (!n[GUEST_PW].empty() && n[GUEST_SSID].empty()) return "guest_ssid";
  if (!n[GUEST_PW].empty() && n[GUEST_PW].find('=') == std::string::npos) return "guest_pw";
  if (!n[OTA_PW].empty() && n[OTA_PW].size() < 8) return "ota_pw";
  if (!n[TEST_PW].empty() && n[TEST_PW].size() < 16) return "test_pw";
  return "";
}

// Takes a form over into n. An empty secret keeps the old one, <name>_del=1 removes it.
static void merge(const std::string &body, std::string *n) {
  auto m = parse_form(body);
  for (int i = 0; i < COUNT; i++) {
    auto it = m.find(FIELDS[i].name);
    if (it != m.end() && !(FIELDS[i].secret && it->second.empty())) n[i] = it->second;
    if (FIELDS[i].secret && m.count(std::string(FIELDS[i].name) + "_del")) n[i].clear();
  }
  // a single guest password without a month is meant for every month
  if (!n[GUEST_PW].empty() && n[GUEST_PW].rfind("*=", 0) != 0 && !(n[GUEST_PW].size() > 8 && n[GUEST_PW][4] == '-' && n[GUEST_PW][7] == '='))
    n[GUEST_PW] = "*=" + n[GUEST_PW];
}

static std::string json_text(const std::string &s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((unsigned char) c < 32) o += ' ';
    else o += c;
  }
  return o + "\"";
}
// For the setup page: secrets are never sent, only whether there is one
static std::string json() {
  std::string o = "{";
  for (int i = 0; i < COUNT; i++) o += std::string(i ? "," : "") + "\"" + FIELDS[i].name + "\":" + (FIELDS[i].secret ? (v[i].empty() ? "false" : "true") : json_text(v[i]));
  return o + "}";
}

// Time zone in POSIX form, e.g. CET-1CEST,M3.5.0,M10.5.0/3. Offsets in seconds, positive = west of Greenwich.
struct Rule { int month = 0, week = 0, day = 0, seconds = 7200; };
struct Zone { int std_offset = 0, dst_offset = 0; bool dst = false; Rule start, end; };
static bool parse_zone(const std::string &s, Zone &z) {
  const char *p = s.c_str();
  auto name = [&]() {
    const char *b = p;
    if (*p == '<') { while (*p && *p != '>') p++; if (*p != '>') return false; p++; return true; }
    while (isalpha((unsigned char) *p)) p++;
    return p - b >= 3;
  };
  auto time = [&](int &out) {
    int sign = 1, part[3] = {0, 0, 0};
    if (*p == '+' || *p == '-') sign = *p++ == '-' ? -1 : 1;
    if (!isdigit((unsigned char) *p)) return false;
    for (int i = 0; i < 3; i++) { part[i] = (int) strtol(p, (char **) &p, 10); if (*p != ':' || i == 2) break; p++; }
    out = sign * (part[0] * 3600 + part[1] * 60 + part[2]); return true;
  };
  auto rule = [&](Rule &r) {
    if (*p++ != ',') return false;
    if (*p++ != 'M') return false;
    r.month = (int) strtol(p, (char **) &p, 10); if (*p++ != '.') return false;
    r.week = (int) strtol(p, (char **) &p, 10); if (*p++ != '.') return false;
    r.day = (int) strtol(p, (char **) &p, 10);
    if (*p == '/') { p++; if (!time(r.seconds)) return false; }
    return r.month >= 1 && r.month <= 12 && r.week >= 1 && r.week <= 5 && r.day >= 0 && r.day <= 6;
  };
  z = Zone();
  if (!name() || !time(z.std_offset)) return false;
  if (!*p) return true;
  if (!name()) return false;
  z.dst = true; z.dst_offset = z.std_offset - 3600;
  if (*p != ',' && !time(z.dst_offset)) return false;
  return rule(z.start) && rule(z.end) && !*p;
}

}  // namespace settings
