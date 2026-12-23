// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// Why a panel with a saved network can't get back on it, for the Bluetooth
// advert (components/improv_ble), so the app can say which case it is before
// it connects:
// - NOT_SEEN: the last scan showed none of the saved networks. The router is
//   off or the panel is out of its range, and the panel rejoins by itself.
// - JOIN_FAILS: a saved network is in range and joining it fails, again and
//   again. Most often its password changed.
// - UNKNOWN: nothing has said which yet.
//
// Facts come from two places. Every scan reports whether a saved network was
// in it (components/saved_networks), and the Wi-Fi driver's disconnect event
// says why a join failed (improv_ble, on the event task). Both feed
// lost_step() in the order they happened. The state is one byte, so improv_ble
// keeps it in a std::atomic and either task can step it.
//
// One failed join is not enough for JOIN_FAILS: a router that is starting up
// can drop a handshake once. It takes JOIN_FAILS_NEEDED in a row, with no
// scan between them that lost every saved network. A failed join only ever
// follows a scan that showed the network, so a scan that shows it keeps the
// count, and a scan without it starts the count again. A network that hides
// its name could be the saved one: a scan that shows one and no saved name
// keeps a count already started (a failed join proved a saved network in
// range) and otherwise reads as not seen, so a neighbor's hidden network
// doesn't hide a router that is off.
//
// Plain C++ with no ESPHome in it, so tests/test_networks.cpp builds it on a PC.

#include <cstdint>

namespace wifi_list {

enum class LostReason : uint8_t {
  UNKNOWN = 0,
  NOT_SEEN = 1,
  JOIN_FAILS = 2,
};

enum class LostEvent : uint8_t {
  SCAN_SEEN,      // a scan showed one of the saved networks
  SCAN_NOT_SEEN,  // a scan finished without any of them, or found nothing at all
  SCAN_ONLY_HIDDEN,  // without any of them, but with a network that hides its name
  JOIN_FAILED,    // a join failed for a reason join_failure() accepts
  START_OVER,     // on a network again, or the app's handover or a try of a
                  // network not saved yet began or ended: what came before
                  // is about other networks
};

static constexpr uint8_t JOIN_FAILS_NEEDED = 2;

// The state byte: the last scan in bits 0 and 1 (0 none since the panel was
// on a network, 1 without the saved networks, 2 with one), failed joins in a
// row in bits 2 and 3, counted up to JOIN_FAILS_NEEDED.
static constexpr uint8_t LOST_SCAN_MASK = 0x03;
static constexpr uint8_t LOST_SCAN_NOT_SEEN = 0x01;
static constexpr uint8_t LOST_SCAN_SEEN = 0x02;
static constexpr uint8_t LOST_FAILS_SHIFT = 2;

inline uint8_t lost_fails(uint8_t state) { return (state >> LOST_FAILS_SHIFT) & 0x03; }

inline uint8_t lost_step(uint8_t state, LostEvent e) {
  const uint8_t fails = lost_fails(state);
  switch (e) {
    case LostEvent::SCAN_SEEN:
      return (uint8_t) ((fails << LOST_FAILS_SHIFT) | LOST_SCAN_SEEN);
    case LostEvent::SCAN_NOT_SEEN:
      return LOST_SCAN_NOT_SEEN;
    case LostEvent::SCAN_ONLY_HIDDEN:
      return fails > 0 ? (uint8_t) ((fails << LOST_FAILS_SHIFT) | LOST_SCAN_SEEN) : LOST_SCAN_NOT_SEEN;
    case LostEvent::JOIN_FAILED: {
      const uint8_t more = fails < JOIN_FAILS_NEEDED ? fails + 1 : fails;
      return (uint8_t) ((more << LOST_FAILS_SHIFT) | LOST_SCAN_SEEN);
    }
    case LostEvent::START_OVER:
    default:
      return 0;
  }
}

inline LostReason lost_reason(uint8_t state) {
  if (lost_fails(state) >= JOIN_FAILS_NEEDED)
    return LostReason::JOIN_FAILS;
  if ((state & LOST_SCAN_MASK) == LOST_SCAN_NOT_SEEN)
    return LostReason::NOT_SEEN;
  return LostReason::UNKNOWN;
}

// ESP-IDF's disconnect reasons (esp_wifi_types_generic.h, ESP-IDF 5.5) that
// mean the panel reached its network and could not join it: a wrong password
// fails the handshake (15, 204, or 202 on WPA3), and a router changed to a
// security the panel can't use gives 210 or 211. Copied, so this builds
// without ESP-IDF; improv_ble_component.cpp checks each against ESP-IDF's
// own. Not in the list: the drop itself (200, beacon timeout), a network not
// found (201, ESPHome's try of a network its scan missed as a hidden one),
// one too weak to join (212), and the leaves ESPHome makes on purpose.
static constexpr uint8_t REASON_AUTH_EXPIRE = 2;
static constexpr uint8_t REASON_MIC_FAILURE = 14;
static constexpr uint8_t REASON_4WAY_HANDSHAKE_TIMEOUT = 15;
static constexpr uint8_t REASON_802_1X_AUTH_FAILED = 23;
static constexpr uint8_t REASON_AUTH_FAIL = 202;
static constexpr uint8_t REASON_ASSOC_FAIL = 203;
static constexpr uint8_t REASON_HANDSHAKE_TIMEOUT = 204;
static constexpr uint8_t REASON_CONNECTION_FAIL = 205;
static constexpr uint8_t REASON_NO_AP_W_COMPATIBLE_SECURITY = 210;
static constexpr uint8_t REASON_NO_AP_IN_AUTHMODE_THRESHOLD = 211;

inline bool join_failure(uint16_t reason) {
  switch (reason) {
    case REASON_AUTH_EXPIRE:
    case REASON_MIC_FAILURE:
    case REASON_4WAY_HANDSHAKE_TIMEOUT:
    case REASON_802_1X_AUTH_FAILED:
    case REASON_AUTH_FAIL:
    case REASON_ASSOC_FAIL:
    case REASON_HANDSHAKE_TIMEOUT:
    case REASON_CONNECTION_FAIL:
    case REASON_NO_AP_W_COMPATIBLE_SECURITY:
    case REASON_NO_AP_IN_AUTHMODE_THRESHOLD:
      return true;
    default:
      return false;
  }
}

// The ones a wrong password gives. The others can also be a weak signal or a
// router starting up.
inline bool password_failure(uint16_t reason) {
  return reason == REASON_MIC_FAILURE || reason == REASON_4WAY_HANDSHAKE_TIMEOUT || reason == REASON_AUTH_FAIL ||
         reason == REASON_HANDSHAKE_TIMEOUT;
}

// Which events count, given what else the panel is doing:
// - While the app hands the panel a network (improv_ble's 30 seconds), a
//   failed join is the app's network, not a saved one.
// - While a network that isn't saved yet is tried (the hotspot page's Save,
//   for a minute, or one saved there before a restart, the first minute
//   after it; components/saved_networks), a failed join is that network's.
//   A typo there is not a saved network's changed password.
// - For HANDOVER_QUIET_MS after either try ends, the failure of its last
//   join can still be on its way from the event task.
// - On a network, a scan says nothing about why it would be lost.
// improv_ble keeps each field in a std::atomic, read on whichever task the
// event arrives.
static constexpr uint32_t HANDOVER_QUIET_MS = 3000;

struct LostGate {
  bool handover = false;        // the app's network is being tried
  bool unsaved = false;         // a network not saved yet is being tried
  bool link_up = false;         // the station is connected to a network
  uint32_t quiet_until_ms = 0;  // 0, or when the quiet after a try ends
};

// The quiet is over: none set, its end reached, or an end further away than
// a quiet ever is. A deadline is set HANDOVER_QUIET_MS ahead (1 ms more where
// that sum comes to 0, which means none), so one well past that is one that
// passed long ago: about 24.9 days on, the signed difference alone reads it
// as ahead again, for half of each turn of millis(). Twice the quiet leaves
// room for a time read a moment before the deadline was set. Signed, so a
// quiet across millis() coming round still holds.
static constexpr int32_t QUIET_FURTHEST_MS = 2 * (int32_t) HANDOVER_QUIET_MS;

inline bool quiet_over(uint32_t quiet_until_ms, uint32_t now_ms) {
  if (quiet_until_ms == 0)
    return true;
  const int32_t left = (int32_t) (quiet_until_ms - now_ms);
  return left <= 0 || left > QUIET_FURTHEST_MS;
}

inline bool lost_counts(const LostGate &g, LostEvent e, uint32_t now_ms) {
  switch (e) {
    case LostEvent::JOIN_FAILED:
      if (g.handover || g.unsaved)
        return false;
      return quiet_over(g.quiet_until_ms, now_ms);
    case LostEvent::SCAN_SEEN:
    case LostEvent::SCAN_NOT_SEEN:
    case LostEvent::SCAN_ONLY_HIDDEN:
      return !g.link_up;
    case LostEvent::START_OVER:
    default:
      return true;
  }
}

// The Game Day flags byte of the Improv advert (the last byte of its service
// data, which Improv reserves). Bit 7: this firmware fills the byte, so the
// app can tell a clear bit from older firmware that leaves it 0. Bit 0: the
// panel has a saved network it is trying to reach. Bits 1 and 2: the
// LostReason, only with bit 0, else 0.
static constexpr uint8_t ADV_FLAGS_PRESENT = 0x80;
static constexpr uint8_t ADV_FLAG_SAVED_NETWORK = 0x01;
static constexpr uint8_t ADV_LOST_REASON_SHIFT = 1;
static constexpr uint8_t ADV_LOST_REASON_MASK = 0x06;

inline uint8_t advert_flags(bool saved_network, LostReason reason) {
  if (!saved_network)
    return ADV_FLAGS_PRESENT;
  return (uint8_t) (ADV_FLAGS_PRESENT | ADV_FLAG_SAVED_NETWORK |
                    (((uint8_t) reason << ADV_LOST_REASON_SHIFT) & ADV_LOST_REASON_MASK));
}

}  // namespace wifi_list
