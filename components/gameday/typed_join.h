// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// What the start-up screen says about a network typed on the hotspot page or
// sent over USB. Neither tells the screen how the join went: the app's
// Bluetooth setup (improv_ble) has a state for it, while these two only put
// the network in the Wi-Fi component's memory. So boot_refresh (pages/boot.yaml)
// shows this class that network twice a second, and gets back Joining, Can't
// join or neither.
//
// Pure, with no ESPHome includes, so the host tests compile it directly.

#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace espn {

class TypedJoin {
 public:
  enum class Show : uint8_t { NONE, JOINING, FAILED };

  // As long as the app's setup gives a network, and as long as its Can't
  // join stays up.
  static constexpr uint32_t JOIN_MS = 30000;
  static constexpr uint32_t FAILED_MS = 30000;

  // While the panel is off Wi-Fi. has_network: the Wi-Fi component has one in
  // memory. ssid and password: that network, with a blank name between its
  // scans. typed: it is one the panel was just given, not one it had.
  Show update(uint32_t now, bool has_network, const char *ssid, const char *password, bool typed) {
    if (!has_network || (ssid[0] != '\0' && !typed)) {
      // Taken out of memory (USB setup does that when it gives up), or the
      // saved networks are back.
      if (this->state_ == Show::JOINING)
        this->fail_(now);
      this->key_ = 0;
    } else if (ssid[0] != '\0') {
      const uint32_t key = key_of_(ssid, password);
      if (key != this->key_) {
        this->key_ = key;
        this->state_ = Show::JOINING;
        this->since_ = now;
        strncpy(this->ssid_, ssid, sizeof(this->ssid_) - 1);
      }
    }
    if (this->state_ == Show::JOINING && now - this->since_ >= JOIN_MS)
      this->fail_(now);
    else if (this->state_ == Show::FAILED && now - this->since_ >= FAILED_MS)
      this->state_ = Show::NONE;
    return this->state_;
  }

  // millis() when the last try failed while it still says so, else 0: the
  // fix's step 7 (components/saved_networks/fix_step.h).
  uint32_t failed_ms() const { return this->state_ == Show::FAILED ? (this->since_ == 0 ? 1 : this->since_) : 0; }

  // The last network typed, blank after clear().
  const char *ssid() const { return this->ssid_; }

  // The panel is on Wi-Fi, or the app has taken over the setup.
  void clear() { *this = TypedJoin{}; }

 protected:
  void fail_(uint32_t now) {
    this->state_ = Show::FAILED;
    this->since_ = now;
  }
  // FNV-1a over both, so the same name with another password is a new try.
  // Never 0, which means no network.
  static uint32_t key_of_(const char *ssid, const char *password) {
    uint32_t h = 2166136261u;
    for (const char *s : {ssid, password}) {
      for (; *s != '\0'; s++)
        h = (h ^ (uint8_t) *s) * 16777619u;
      h *= 16777619u;  // the end of the name counts, so "ab"+"c" isn't "a"+"bc"
    }
    return h == 0 ? 1 : h;
  }

  uint32_t key_{0};
  uint32_t since_{0};
  Show state_{Show::NONE};
  char ssid_[33]{};
};

}  // namespace espn
