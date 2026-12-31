// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The setup page exists only on the ESP32. On the Raspberry Pi Pico W all settings are built in.
namespace portal {
static const bool active = false;
static void start() {}
static void enter() {}
}  // namespace portal
