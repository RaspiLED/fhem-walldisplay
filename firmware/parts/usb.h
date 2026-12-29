// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Commands over the USB cable, one per line. Works at any time, also without Wi-Fi:
//   setup values               settings (never the passwords, only whether there is one), networks and state
//   setup save <length> <form> same form and same checks as on the setup page, then restart
//   setup erase                erase all settings, then restart
//   debug <minutes>            test access on, 0 = off
// Answers to "setup" start with "@@SETUP ". Used by tools/usb_setup.py and docs/setup/index.html
#include <algorithm>
#include <driver/usb_serial_jtag.h>
#include "portal.h"
#ifdef USE_REMOTE_TEST
#include "remote_test.h"
#endif

namespace usb {

static void answer(const std::string &text) {
  std::string t = "\n@@SETUP " + text + "\n";
  for (size_t at = 0; at < t.size();) {
    int n = usb_serial_jtag_write_bytes(t.data() + at, std::min<size_t>(64, t.size() - at), pdMS_TO_TICKS(50));
    if (n <= 0) return;   // nobody is reading
    at += n;
  }
}

static std::string values() {
  auto *w = esphome::wifi::global_wifi_component;
  auto yes = [](bool b) { return b ? "true" : "false"; };
  bool wifi = !portal::active && w->is_connected();
  std::string ip;
  if (wifi) for (auto &a : w->get_ip_addresses()) if (a.is_set()) { char b[esphome::network::IP_ADDRESS_BUFFER_SIZE]; ip = a.str_to(b); break; }
  bool ready = !portal::active || portal::ready;
  return std::string("{\"version\":\"") + rooms::FIRMWARE + "\",\"ready\":" + yes(ready) + ",\"setup\":" + yes(portal::active) +
         ",\"wifi\":" + yes(wifi) + ",\"ip\":\"" + ip + "\",\"mqtt\":" + yes(!portal::active && esphome::mqtt::global_mqtt_client->is_connected()) +
         ",\"values\":" + settings::json() + ",\"networks\":" + (portal::active && ready ? portal::networks : "[]") + "}";
}

static void command(const std::string &line) {
  if (line == "setup values") answer(values());
  else if (line == "setup erase") answer(portal::submit("/erase", ""));
  else if (line.rfind("setup save ", 0) == 0) {
    size_t gap = line.find(' ', 11);
    // The length shows whether something got lost on the way
    if (gap == std::string::npos || (size_t) atoi(line.c_str() + 11) != line.size() - gap - 1) answer("length");
    else answer(portal::submit("/save", line.substr(gap + 1)));
  }
#ifdef USE_REMOTE_TEST
  else if (line.rfind("debug ", 0) == 0) { int m = atoi(line.c_str() + 6); remote_test::set_debug(m > 0, m); }
#endif
}

static void loop() {
  static std::string line;
  static bool too_long = false;
  uint8_t b[64];
  if (!usb_serial_jtag_is_driver_installed()) return;
  for (int n; (n = usb_serial_jtag_read_bytes(b, sizeof(b), 0)) > 0;) {
    for (int i = 0; i < n; i++) {
      if (b[i] != '\n' && b[i] != '\r') { if (line.size() < 6100) line += (char) b[i]; else too_long = true; continue; }
      if (!too_long && !line.empty()) command(line);
      std::fill(line.begin(), line.end(), 0);   // may hold passwords
      line.clear(); line.shrink_to_fit(); too_long = false;
    }
  }
}

}  // namespace usb
