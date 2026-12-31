// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// MQTT for the Raspberry Pi Pico W with the library PubSubClient, because ESPHome has no MQTT for this chip.
// Offers the few functions of ESPHome's client that parts/rooms.h uses. By JoWiemann from the FHEM forum.
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include <WiFiClient.h>
#include <PubSubClient.h>
#ifdef millis
#undef millis
#endif
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace pico_mqtt {

using Callback = std::function<void(const std::string &, const std::string &)>;

class Client {
 public:
  void configure(const std::string &broker, int port, const std::string &user, const std::string &password, const std::string &client_id, const std::string &prefix) {
    active_ = this;
    broker_ = broker; port_ = port; user_ = user; password_ = password; client_id_ = client_id; prefix_ = prefix; status_ = prefix + "/status";
    client_.setClient(net_);
    client_.setBufferSize(2560);   // messages have at most 2048 bytes
    client_.setKeepAlive(30);
    client_.setSocketTimeout(3);   // the display stands still while it connects
    client_.setCallback(&Client::received);
  }
  void set_callbacks(std::function<void()> on_connect, std::function<void()> on_disconnect) { on_connect_ = std::move(on_connect); on_disconnect_ = std::move(on_disconnect); }

  const std::string &get_topic_prefix() const { return prefix_; }
  bool is_connected() { return client_.connected(); }

  void subscribe(const std::string &pattern, Callback cb) {
    subs_.push_back({pattern, std::move(cb)});
    if (client_.connected()) client_.subscribe(pattern.c_str());
  }
  bool publish(const std::string &topic, const std::string &payload) { return client_.connected() && client_.publish(topic.c_str(), payload.c_str()); }

  void loop(bool wifi) {
    if (was_connected_ && !(wifi && client_.connected())) {
      was_connected_ = false;
      if (on_disconnect_) on_disconnect_();
    }
    if (!wifi || broker_.empty()) return;
    if (client_.connected()) { client_.loop(); return; }
    uint32_t now = esphome::millis();
    if (last_try_ && now - last_try_ < 10000) return;
    last_try_ = now | 1;
    client_.setServer(broker_.c_str(), port_);
    const char *user = user_.empty() ? nullptr : user_.c_str(), *password = user_.empty() ? nullptr : password_.c_str();
    if (!client_.connect(client_id_.c_str(), user, password, status_.c_str(), 0, true, "offline")) {
      ESP_LOGW("pico_mqtt", "Not connected, error %d", client_.state());
      return;
    }
    ESP_LOGI("pico_mqtt", "Connected");
    client_.publish(status_.c_str(), "online", true);
    for (auto &s : subs_) client_.subscribe(s.first.c_str());
    was_connected_ = true;
    if (on_connect_) on_connect_();
  }

 private:
  static void received(char *topic, uint8_t *payload, unsigned int length) {
    if (!active_) return;
    std::string t(topic), p((const char *) payload, length);   // copies, answers use the same buffer
    for (auto &s : active_->subs_) if (matches(s.first, t)) s.second(t, p);
  }
  // Exact topic, or "+" as the last level
  static bool matches(const std::string &pattern, const std::string &topic) {
    if (pattern.size() < 2 || pattern.compare(pattern.size() - 2, 2, "/+") != 0) return pattern == topic;
    size_t n = pattern.size() - 1;
    return topic.compare(0, n, pattern, 0, n) == 0 && topic.find('/', n) == std::string::npos;
  }

  static inline Client *active_ = nullptr;
  WiFiClient net_;
  PubSubClient client_;
  std::string broker_, user_, password_, client_id_, prefix_, status_;
  int port_ = 1883;
  uint32_t last_try_ = 0;
  bool was_connected_ = false;
  std::vector<std::pair<std::string, Callback>> subs_;
  std::function<void()> on_connect_, on_disconnect_;
};

static Client instance;

}  // namespace pico_mqtt
