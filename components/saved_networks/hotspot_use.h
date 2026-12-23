// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// Whether a phone is using the hotspot, so the panel's own tries at its saved
// networks wait. A scan or a join takes the radio off the hotspot's channel,
// and a phone that misses that drops off in the middle of fixing the
// password.
//
// Plain C++ with no ESPHome in it, so tests/test_saved_networks.cpp builds it
// on a PC.

#include <atomic>
#include <cstdint>

namespace wifi_list {

// From joining the hotspot to opening the page.
static constexpr uint32_t USE_JOINED_MS = 60000;
// From the page's last request, for reading it and typing a password.
static constexpr uint32_t USE_PAGE_MS = 180000;
// The most a phone gets from joining, or from its last Save. A phone that
// remembers the hotspot can join it from a pocket and keep asking for pages.
static constexpr uint32_t USE_MAX_MS = 600000;

// The event task counts the phones, the HTTP task notes the pages and the
// main loop reads both. Each field is atomic and stands alone.
struct HotspotUse {
  std::atomic<uint8_t> phones{0};
  std::atomic<bool> paged{false};
  std::atomic<uint32_t> since_ms{0};  // the last phone to join, or the last Save
  std::atomic<uint32_t> page_ms{0};   // the last request, when paged

  void set_phones(uint8_t n, uint32_t now) {
    if (n > this->phones)
      this->since_ms = now;
    if (n == 0)
      this->paged = false;
    this->phones = n;
  }
  void page(uint32_t now) {
    this->page_ms = now;
    this->paged = true;
  }
  void saved(uint32_t now) {
    this->since_ms = now;
    this->page(now);
  }
  bool active(uint32_t now) const {
    if (this->phones == 0)
      return false;
    const uint32_t since = now - this->since_ms;
    return since < USE_JOINED_MS || (this->paged && now - this->page_ms < USE_PAGE_MS && since < USE_MAX_MS);
  }
};

}  // namespace wifi_list
