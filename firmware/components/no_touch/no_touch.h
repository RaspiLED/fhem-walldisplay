// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "esphome/components/touchscreen/touchscreen.h"

namespace esphome::no_touch {

class NoTouch : public touchscreen::Touchscreen {
 public:
  void setup() override {}

 protected:
  void update_touches() override {}
};

}  // namespace esphome::no_touch
