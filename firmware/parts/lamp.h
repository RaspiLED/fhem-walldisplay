// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Colors of lamps, without any drawing. Used by both versions of the pages, rooms.h (LVGL) and lite.h (ESP8266).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace rooms {

static const uint32_t NO_COLOR = 0x555555;   // the lamp has not reported its color

static const int MAX_COLORS = 9, MAX_WHITES = 4, MAX_EFFECTS = 12;
enum LampMode { WHITE_MODE, COLOR_MODE, EFFECT_MODE, ROUTINE_MODE, N_MODES };
// With effects or routines there are up to four modes, their names would be too wide. Then they are symbols: bulb, palette, stars, moon
static const char *const MODE_ICON[N_MODES] = {"\uE0F0", "\uE40A", "\uE65F", "\uF159"};
// Long lists turn pages, the last row says so
static int effect_rows(int n, int fit) { return n <= fit ? n : std::max(1, fit - 1); }
static const uint32_t SETTLE_MS = 3000;   // so long a slider stays where the finger left it, until the lamp reports

// Hue 0..359, saturation 0..100, always full brightness, because brightness has a slider of its own
static uint32_t from_hue(int h, int s) {
  auto part = [&](int n) {
    float k = fmodf(n + h / 60.0f, 6);
    return (uint32_t) lroundf(255 * (1 - s / 100.0f * std::max(0.0f, std::min({k, 4 - k, 1.0f}))));
  };
  return part(5) << 16 | part(3) << 8 | part(1);
}
static void to_hue(uint32_t c, int &h, int &s) {   // grey keeps the hue it had
  int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255, top = std::max({r, g, b}), d = top - std::min({r, g, b});
  s = top ? (int) lroundf(d * 100.0f / top) : 0;
  if (!d) return;
  float x = top == r ? (float) (g - b) / d : top == g ? 2 + (float) (b - r) / d : 4 + (float) (r - g) / d;
  h = ((int) lroundf(x * 60) + 360) % 360;
}

static uint32_t mix(uint32_t a, uint32_t b, float p) {
  uint32_t c = 0;
  for (int i = 16; i >= 0; i -= 8) { int x = a >> i & 255, y = b >> i & 255; c |= (uint32_t) lroundf(x + (y - x) * p) << i; }
  return c;
}
// How a white looks on the screen, stronger than in reality so that the keys can be told apart
static uint32_t of_white(int kelvin) {
  static const struct { int kelvin; uint32_t color; } P[] = {{2000, 0xFF9030}, {2800, 0xFFB870}, {3900, 0xFFDCB8}, {5000, 0xFFF4E8}, {6500, 0xD0E4FF}};
  if (kelvin <= P[0].kelvin) return P[0].color;
  for (int i = 1; i < 5; i++) if (kelvin <= P[i].kelvin) return mix(P[i - 1].color, P[i].color, (float) (kelvin - P[i - 1].kelvin) / (P[i].kelvin - P[i - 1].kelvin));
  return P[4].color;
}
// Place on the slider 0..1. Even steps for the eye are steps in 1/kelvin
static float white_place(int kelvin, int min, int max) { return std::clamp((1.0f / min - 1.0f / std::max(kelvin, 1)) / (1.0f / min - 1.0f / max), 0.0f, 1.0f); }
static int white_at(float p, int min, int max) { return std::clamp((int) lroundf(1 / (1.0f / min - p * (1.0f / min - 1.0f / max)) / 50) * 50, min, max); }

static std::string hex(uint32_t c) { char b[8]; snprintf(b, sizeof(b), "%06X", (unsigned) (c & 0xFFFFFF)); return b; }
static int32_t parse_color(const char *s) {   // -1 = not a color
  if (!s) return -1;
  for (int i = 0; i < 6; i++) if (!isxdigit((unsigned char) s[i])) return -1;
  return s[6] ? -1 : (int32_t) strtol(s, nullptr, 16);
}
// The state is always the color at full brightness, a key may be darker, e.g. 00C800
static uint32_t brightest(uint32_t c) {
  int top = std::max({c >> 16 & 255, c >> 8 & 255, c & 255});
  auto part = [&](int i) { return (uint32_t) ((c >> i & 255) * 255 + top / 2) / top << i; };
  return top ? part(16) | part(8) | part(0) : 0;
}
static bool same_color(uint32_t a, uint32_t b) {
  a = brightest(a); b = brightest(b);
  for (int i = 16; i >= 0; i -= 8) if (std::abs((int) (a >> i & 255) - (int) (b >> i & 255)) > 12) return false;
  return true;
}
static bool same_white(int a, int b) { return a > 0 && b > 0 && std::abs(1e6f / a - 1e6f / b) < 5; }

// The finger on a slider. A tap sets the value where the finger landed: what it moves by while it rolls off the glass does not count.
// Values go in steps, a finger on a small display cannot hit single percents
struct Grip {
  int from = 0; bool moving = false;
  int start(int x) { from = x; moving = false; return x; }
  int move(int x, int slack) { moving = moving || std::abs(x - from) > slack; return moving ? x : from; }
};
static int percent_at(float p) { return std::max(1, (int) lroundf(p * 20) * 5); }
static int hue_at(float p) { return std::min(359, (int) lroundf(p * 36) * 10); }   // 359, not 360: the knob stays at the right end

// Commands of a lamp, the inner part of the message
static std::string color_command(uint32_t c) { return "\"rgb\":\"" + hex(c) + "\""; }
static std::string effect_command(int i) { return "\"effect\":" + std::to_string(i); }   // the place in the list of the plan
static std::string routine_command(const char *what, bool on) { return std::string("\"") + what + "\":\"" + (on ? "on" : "off") + "\""; }
static std::string white_command(int kelvin) { return "\"ct\":" + std::to_string(kelvin); }

}  // namespace rooms
