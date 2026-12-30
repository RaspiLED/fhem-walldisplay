// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Setting up a resistive touch: three crosses on the first start, then the display knows direction and limits by itself.
// Again with start(true), see the key of the board. Kept in flash of its own, also when the settings are erased.
// Whoever does not tap for a minute gets the values from the board file and is asked again after the next start.
#include <algorithm>
#include <cstdlib>
#include <nvs.h>
#include "esphome/components/touchscreen/touchscreen.h"
#include "rooms.h"
#include "touch_math.h"

namespace touch_setup {

static const char *const LOG = "touch_setup", *const SPACE = "wdtouch";
static const uint32_t GIVE_UP_MS = 60000, SETTLE_MS = 80;
static esphome::touchscreen::Touchscreen *screen_;
static lv_obj_t *page, *cross, *hint;
static Point points[3];
static Result before;   // values of the board file or the last saved ones
static int step = -1, count = 0, sum_x = 0, sum_y = 0;
static uint32_t since = 0, pressed = 0;

static void use(const Result &r) {
  screen_->set_swap_xy(r.swap); screen_->set_mirror_x(r.mirror_x); screen_->set_mirror_y(r.mirror_y);
  screen_->set_calibration(r.x_min, r.x_max, r.y_min, r.y_max);
  ESP_LOGI(LOG, "swap_xy %d, mirror_x %d, mirror_y %d, x %d to %d, y %d to %d", r.swap, r.mirror_x, r.mirror_y, r.x_min, r.x_max, r.y_min, r.y_max);
}
static bool load(Result &r) {
  nvs_handle_t h; size_t n = sizeof(r);
  if (nvs_open(SPACE, NVS_READONLY, &h) != ESP_OK) return false;
  bool ok = nvs_get_blob(h, "v1", &r, &n) == ESP_OK && n == sizeof(r);
  nvs_close(h); return ok;
}
static void save(const Result &r) {
  nvs_handle_t h;
  if (nvs_open(SPACE, NVS_READWRITE, &h) != ESP_OK) return;
  if (nvs_set_blob(h, "v1", &r, sizeof(r)) != ESP_OK || nvs_commit(h) != ESP_OK) ESP_LOGE(LOG, "Not saved");
  nvs_close(h);
}

static int width() { return lv_display_get_horizontal_resolution(nullptr); }
static int height() { return lv_display_get_vertical_resolution(nullptr); }

static void ask(int n) {
  step = n; count = sum_x = sum_y = 0; pressed = 0; since = esphome::millis();
  lv_obj_set_pos(cross, (n == 1 ? width() - 1 - EDGE : EDGE) - 20, (n == 2 ? height() - 1 - EDGE : EDGE) - 20);
  lv_label_set_text_fmt(hint, "Touch einrichten\nKreuz antippen\n\nTouch setup\nTap the cross\n\n%d / 3", n + 1);
}
static void close() { lv_obj_delete(page); page = nullptr; step = -1; }

static void start(esphome::touchscreen::Touchscreen *t, const Result &board, bool again) {
  screen_ = t;
  if (page) return;
  before = board;
  if (load(before) && !again) { use(before); return; }
  screen_->set_swap_xy(false);   // the driver must not exchange the raw values now
  page = rooms::box(lv_layer_sys(), 0, 0, lv_pct(100), lv_pct(100));   // above everything, also above the setup page
  lv_obj_set_style_bg_color(page, lv_color_white(), 0); lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
  lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
  hint = rooms::label_at(page, nullptr, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_text_color(hint, lv_color_black(), 0); lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
  cross = rooms::box(page, 0, 0, 41, 41);
  for (bool across : {true, false}) {
    lv_obj_t *l = rooms::box(cross, across ? 0 : 19, across ? 19 : 0, across ? 41 : 3, across ? 3 : 41);
    lv_obj_set_style_bg_color(l, lv_color_hex(0xD02020), 0); lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
  }
  ask(0);
}

// One reading while calibrating, pressed or not
static void sample(bool down, int x, int y) {
  uint32_t now = esphome::millis();
  if (down) {
    if (!pressed) pressed = now | 1;
    if (now - pressed >= SETTLE_MS && count < 1000) { sum_x += x; sum_y += y; count++; }
    return;
  }
  if (!pressed) return;
  pressed = 0;
  if (count < 3) { count = sum_x = sum_y = 0; return; }   // too short
  points[step] = {sum_x / count, sum_y / count};
  ESP_LOGI(LOG, "Cross %d: raw %d, %d", step + 1, points[step].x, points[step].y);
  if (step < 2) { ask(step + 1); return; }
  Result r;
  if (!solve(points, width(), height(), r)) { ESP_LOGW(LOG, "The three touches do not fit, once more"); ask(0); return; }
  use(r); save(r); close();
}

static void loop() {
  if (!page) return;
  if (esphome::millis() - since > GIVE_UP_MS) { ESP_LOGW(LOG, "No touch, keeping the values from before"); use(before); close(); return; }
  static uint32_t last = 0;
  if (esphome::millis() - last < 20) return;
  last = esphome::millis();
  auto t = screen_->get_touch();
  if (t.has_value()) sample(true, t->x_raw, t->y_raw); else sample(false, 0, 0);
}

}  // namespace touch_setup
