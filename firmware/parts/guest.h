// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Guest Wi-Fi for the home page. The list comes from secrets.yaml:
//   ""                                          no guest Wi-Fi, the QR code is hidden
//   "*=password"                                always the same password
//   "2027-01=password1;2027-02=password2;"      one password per month, changed on the first of the month
// A password must not contain a semicolon.
#include <cstring>
#include <ctime>
#include <string>
#include "texts.h"

namespace guest {

enum State { NONE, WAIT, EXPIRED, VALID };
struct Access {
  State state = NONE;
  std::string password, until;
  std::string key() const { return std::to_string(state) + password; }
  std::string problem() const { return state == WAIT ? rooms::text(rooms::T_WAIT_TIME) : state == EXPIRED ? rooms::text(rooms::T_EXPIRED) : ""; }
};

// unix_time is 0 while the clock is not set. change_minutes = when the new password starts on the first, minutes after midnight
static Access find(const std::string &list, time_t unix_time, int change_minutes) {
  Access a;
  if (list.empty()) return a;
  if (list.rfind("*=", 0) == 0) { a.state = VALID; a.password = list.substr(2, list.find(';') - 2); return a; }
  if (!unix_time) { a.state = WAIT; return a; }
  time_t shifted = unix_time - change_minutes * 60;
  struct tm t; localtime_r(&shifted, &t);
  int year = t.tm_year + 1900, month = t.tm_mon + 1;
  char k[16]; snprintf(k, sizeof(k), "%04d-%02d=", year, month);
  size_t p = list.rfind(k, 0) == 0 ? 0 : list.find(std::string(";") + k);
  if (p == std::string::npos) { a.state = EXPIRED; return a; }
  p += (p ? 1 : 0) + 8;
  a.state = VALID; a.password = list.substr(p, list.find(';', p) - p);
  a.until = std::string(rooms::text(rooms::T_GUEST)) + "\n" + rooms::text(rooms::T_VALID_UNTIL) + " " +
            rooms::short_date(month == 12 ? year + 1 : year, month == 12 ? 1 : month + 1, 1);
  return a;
}

static Access now;
static std::string shown = "-";   // what the home page shows at the moment
static bool changed = false;
static void update(const std::string &list, time_t t, int change_minutes) {
  now = find(list, t, change_minutes);
  changed = now.key() != shown; shown = now.key();
}

static std::string qr_text(const std::string &ssid, const std::string &password) {
  auto escape = [](const std::string &s) { std::string o; for (char c : s) { if (strchr("\\;,:\"", c)) o += '\\'; o += c; } return o; };
  return "WIFI:T:WPA;S:" + escape(ssid) + ";P:" + escape(password) + ";;";
}

}  // namespace guest
