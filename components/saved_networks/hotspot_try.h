// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// How the network typed on the hotspot page is doing, for that page to show
// (components/gameday/hotspot_page.h): joining, didn't join, or back on.
//
// Plain C++ with no ESPHome in it, so tests/test_saved_networks.cpp builds it
// on a PC.

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "network_list.h"

namespace wifi_list {

enum class TryState : uint8_t { NONE, JOINING, FAILED, BACK };

// How long "Couldn't join" stays on the form.
static constexpr uint32_t TRY_FAILED_MS = 120000;
// The page asks once a second, with gaps while a join moves the radio to the
// router's channel. Longer than this without a question means the phone left.
static constexpr uint32_t TRY_PAGE_MS = 30000;
// How long the hotspot stays up after a join for the page to hear about it,
// and how long after the page has heard, so the owner can read it.
static constexpr uint32_t HOTSPOT_HOLD_MS = 12000;
static constexpr uint32_t HOTSPOT_READ_MS = 8000;

// HotspotTry::pinned of a try left to any access point.
static constexpr uint8_t TRY_ANYWHERE = 0xFF;

struct HotspotTry {
  TryState state = TryState::NONE;
  uint8_t refused = 0;    // joins in a row the router refused over the password
  uint8_t pinned = 0;     // joins held to one access point (pin_hotspot_try())
  bool told = false;      // the page has heard about BACK
  uint32_t ended_ms = 0;  // when FAILED or BACK began
  uint32_t page_ms = 0;   // when the page last asked, 0 for never
  uint32_t typed = 0;     // slot_hash() of the network and password typed
  Network net{};          // the network typed, or for BACK the one joined

  // The same password again after it failed: the owner is sure of it, and the
  // access point it was held to can be the one that's wrong, like an extender
  // that still has the old password.
  void begin(const char *ssid, const char *password) {
    const uint32_t now_typed = slot_hash(ssid, password);
    const bool again = this->state == TryState::FAILED && this->typed == now_typed;
    *this = HotspotTry{};
    this->typed = now_typed;
    this->pinned = again ? TRY_ANYWHERE : 0;
    this->state = TryState::JOINING;
    copy_(this->net.ssid, ssid, SSID_SIZE);
    copy_(this->net.password, password, PASSWORD_SIZE);
  }
  // Whether that is what is being tried now.
  bool joining(const char *ssid, const char *password) const {
    return this->state == TryState::JOINING && this->typed == slot_hash(ssid, password);
  }
  void fail(uint32_t now) {
    if (this->state != TryState::JOINING)
      return;
    this->state = TryState::FAILED;
    this->ended_ms = now;
    this->net.password[0] = '\0';
  }
  // Any join ends the try. Only a page still waiting for one hears BACK.
  void joined(const char *ssid, uint32_t now) {
    if (!this->page_waiting(now)) {
      *this = HotspotTry{};
      return;
    }
    this->state = TryState::BACK;
    this->ended_ms = now;
    this->net = {};
    copy_(this->net.ssid, ssid, SSID_SIZE);
  }
  bool page_waiting(uint32_t now) const {
    return this->state == TryState::JOINING && this->page_ms != 0 && now - this->page_ms < TRY_PAGE_MS;
  }
  void expire(uint32_t now) {
    const uint32_t since = now - this->ended_ms;
    if ((this->state == TryState::FAILED && since >= TRY_FAILED_MS) ||
        (this->state == TryState::BACK && since >= HOTSPOT_HOLD_MS + HOTSPOT_READ_MS))
      *this = HotspotTry{};
  }

 protected:
  static void copy_(char *out, const char *in, size_t size) {
    strncpy(out, in, size - 1);
    out[size - 1] = '\0';
  }
};

}  // namespace wifi_list
