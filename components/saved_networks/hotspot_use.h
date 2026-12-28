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

// From the button press that shows the hotspot's password, to join with it. A
// phone that joined during a scan was gone 4 s later, so none may be running.
static constexpr uint32_t USE_PRESS_MS = 120000;
// How far into an outage, or a start, the hotspot comes up once the button is
// pressed; with no press it waits ESPHome's 90 s. A press made as soon as the
// screen asks (10 s in) has it up by the time the join code shows, 20 s after
// the press (FIX_NO_PHONE_MS). Not under the 30 s a start gets to join
// (BOOT_GRACE_MS): until then a hotspot reads as first setup on the screen.
static constexpr uint32_t USE_HOTSPOT_MS = 30000;
// The screen asks for the press before the hotspot is up (USE_HOTSPOT_MS).
// A press this recent counts again from the hotspot's start. The
// same 3 minutes setup stays open for (authorized_duration in the YAML).
static constexpr uint32_t USE_EARLY_MS = 180000;
// From joining the hotspot to opening the page.
static constexpr uint32_t USE_JOINED_MS = 60000;
// From the page's last request, for reading it and typing a password.
static constexpr uint32_t USE_PAGE_MS = 180000;
// The most an outage's phones get, from the first to join, the last press or
// the last Save. A phone that remembers the hotspot can join it from a pocket,
// ask for pages, and drop and join again.
static constexpr uint32_t USE_MAX_MS = 600000;

// The event task counts the phones and notes the hotspot's start, the HTTP
// task notes the pages, and the main loop notes the press and reads it all. Each field is atomic and stands alone.
struct HotspotUse {
  std::atomic<uint8_t> phones{0};
  std::atomic<bool> paged{false};
  std::atomic<bool> pressed{false};
  std::atomic<bool> early{false};     // the hotspot hasn't started since the press
  std::atomic<bool> counting{false};  // max_ms is set for this outage
  std::atomic<uint32_t> since_ms{0};  // the last phone to join, or the last Save
  std::atomic<uint32_t> max_ms{0};    // where USE_MAX_MS counts from
  std::atomic<uint32_t> page_ms{0};   // the last request, when paged
  std::atomic<uint32_t> press_ms{0};  // the last press, when pressed

  void set_phones(uint8_t n, uint32_t now) {
    if (n > this->phones) {
      this->since_ms = now;
      if (!this->counting)
        this->count_(now);
    }
    if (n == 0)
      this->paged = false;
    this->phones = n;
  }
  void press(uint32_t now) {
    this->press_ms = now;
    this->early = true;
    this->pressed = true;
    this->count_(now);
  }
  void hotspot_up(uint32_t now) {
    if (this->pressed && this->early.exchange(false) && now - this->press_ms < USE_EARLY_MS)
      this->press_ms = now;
  }
  // Back on a network: the press was for the outage that ended.
  void online() {
    this->pressed = false;
    this->counting = false;
  }
  void page(uint32_t now) {
    this->page_ms = now;
    this->paged = true;
  }
  void saved(uint32_t now) {
    this->since_ms = now;
    this->count_(now);
    this->page(now);
  }
  bool active(uint32_t now) const {
    if (this->pressed && now - this->press_ms < USE_PRESS_MS)
      return true;
    if (this->phones == 0 || now - this->max_ms >= USE_MAX_MS)
      return false;
    return now - this->since_ms < USE_JOINED_MS || (this->paged && now - this->page_ms < USE_PAGE_MS);
  }

 protected:
  void count_(uint32_t now) {
    this->max_ms = now;
    this->counting = true;
  }
};

}  // namespace wifi_list
