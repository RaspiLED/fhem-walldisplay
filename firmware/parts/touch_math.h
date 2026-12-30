// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Direction and limits of a touch from three touched points, without any hardware, see touch.h
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace touch_setup {

static const int EDGE = 30;   // distance of the crosses from the edges in pixels
struct Point { int x, y; };   // raw values
struct Result { bool swap, mirror_x, mirror_y; int16_t x_min, x_max, y_min, y_max; };

// Raw values at both ends of an axis from the values at the two crosses
static void ends(int a, int b, int size, bool &mirror, int16_t &low, int16_t &high) {
  int reach = (b - a) * EDGE / (size - 1 - 2 * EDGE), first = a - reach, last = b + reach;
  mirror = first > last;
  if (mirror) std::swap(first, last);
  low = first; high = last;
}
// p: top left, top right, bottom left
static bool solve(const Point *p, int w, int h, Result &r) {
  int ax = p[1].x - p[0].x, ay = p[1].y - p[0].y, bx = p[2].x - p[0].x, by = p[2].y - p[0].y;
  r.swap = std::abs(ay) > std::abs(ax);
  if (r.swap) { std::swap(ax, ay); std::swap(bx, by); }
  // Along each edge one value must change a lot and the other one hardly
  if (std::abs(ax) < 800 || std::abs(by) < 800 || std::abs(ay) * 4 > std::abs(by) || std::abs(bx) * 4 > std::abs(ax)) return false;
  int x0 = r.swap ? p[0].y : p[0].x, y0 = r.swap ? p[0].x : p[0].y;
  ends(x0, x0 + ax, w, r.mirror_x, r.x_min, r.x_max);
  ends(y0, y0 + by, h, r.mirror_y, r.y_min, r.y_max);
  return true;
}

}  // namespace touch_setup
