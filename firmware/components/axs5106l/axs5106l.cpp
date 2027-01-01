// SPDX-License-Identifier: MIT, Copyright (c) 2026 Jogyjo, protocol from Monitor-Buddy, Copyright (c) 2026 IdefixRC
#include "axs5106l.h"
#include "esphome/core/log.h"

namespace esphome {
namespace axs5106l {

static const char *const TAG = "axs5106l";
static const uint8_t REG_TOUCH_DATA = 0x01;
static const size_t FRAME_LEN = 14;

void AXS5106LTouchscreen::setup() {
  if (this->reset_pin_ != nullptr) {
    this->reset_pin_->setup();
    this->reset_pin_->digital_write(false);
    delay(20);
    this->reset_pin_->digital_write(true);
    delay(120);
  }
  if (this->x_raw_max_ == this->x_raw_min_)
    this->x_raw_max_ = this->display_->get_native_width();
  if (this->y_raw_max_ == this->y_raw_min_)
    this->y_raw_max_ = this->display_->get_native_height();

  uint8_t reg = REG_TOUCH_DATA;
  if (this->write(&reg, 1) != i2c::ERROR_OK) {
    ESP_LOGE(TAG, "No response at 0x%02X", this->address_);
    this->mark_failed();
  }
}

void AXS5106LTouchscreen::update_touches() {
  // One empty or failed reading is not yet a lifted finger, otherwise a drag would break off and a short tap could be over before LVGL sees it
  if (this->read_point_()) {
    this->empty_ = 0;
  } else if (!this->touches_.empty() && ++this->empty_ < 2) {
    this->skip_update_ = true;
  }
}

bool AXS5106LTouchscreen::read_point_() {
  uint8_t reg = REG_TOUCH_DATA;
  uint8_t buf[FRAME_LEN];
  if (this->write(&reg, 1) != i2c::ERROR_OK)
    return false;
  delayMicroseconds(300);
  if (this->read(buf, FRAME_LEN) != i2c::ERROR_OK)
    return false;

  uint8_t points = buf[1];
  if (points == 0 || points > 2)
    return false;

  uint16_t x = ((uint16_t) (buf[2] & 0x0F) << 8) | buf[3];
  uint16_t y = ((uint16_t) (buf[4] & 0x0F) << 8) | buf[5];
  if ((x == 0x0FFF && y == 0x0FFF) || x > 4090 || y > 4090)
    return false;

  this->add_raw_touch_position_(0, x, y);
  return true;
}

void AXS5106LTouchscreen::dump_config() {
  ESP_LOGCONFIG(TAG, "AXS5106L Touchscreen:");
  LOG_I2C_DEVICE(this);
  LOG_PIN("  Reset Pin: ", this->reset_pin_);
  ESP_LOGCONFIG(TAG, "  Raw range: x %d..%d, y %d..%d", this->x_raw_min_, this->x_raw_max_,
                this->y_raw_min_, this->y_raw_max_);
}

}  // namespace axs5106l
}  // namespace esphome
