// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// Which step of fixing a lost Wi-Fi network the panel is on, as one number.
// The panel works it out and the apps show the screen for it, so the panel's
// screen and the phone never disagree about where the fix is. The number goes
// out over Bluetooth (components/improv_ble): in the Improv advert, before a
// phone connects, and on a characteristic of its own while one is connected.
//
// A number never changes meaning or gets reused once an app knows it; a new
// step takes the next one.
//
// Also here: the names of the saved networks, which the app asks for once the
// owner has pressed the panel's button, so its Fix asks only for a password.
// Never a password, and never before the press.
//
// Plain C++ with no ESPHome in it, so tests/test_networks.cpp builds it on a PC.

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "lost_reason.h"

namespace wifi_list {

enum FixStep : uint8_t {
  FIX_NONE = 0,             // on Wi-Fi, or never set up
  FIX_LOST_NOT_SEEN = 1,    // lost; the saved network isn't in the scan, or why isn't known yet
  FIX_LOST_JOIN_FAILS = 2,  // lost; the saved network is in range and joining it fails
  FIX_PRESSED = 3,          // the button press was accepted, no phone yet
  FIX_PHONE = 4,            // a phone is connected, over Bluetooth or on the panel's own Wi-Fi
  FIX_JOINING = 5,          // trying a network: from the app, the hotspot page or a switch
  FIX_BACK_ON = 6,          // back on a network after an outage, for FIX_BACK_ON_MS
  FIX_DIDNT_JOIN = 7,       // a network handed to it didn't join, for FIX_DIDNT_JOIN_MS
};

// How long "back on" shows before the step goes to FIX_NONE.
static constexpr uint32_t FIX_BACK_ON_MS = 5000;
// How long "didn't join" shows after a failed join, the same 30 s the panel's
// own "can't join" line stays up (BOOT_CANT_JOIN_MS in components/gameday/startup.h).
static constexpr uint32_t FIX_DIDNT_JOIN_MS = 30000;

// What the panel knows, gathered by the caller (improv_ble's fix_facts_(), or a
// test). Times are millis(); 0 means none.
struct FixFacts {
  // A saved network to get back on. False on a new panel and in setup after
  // "Reset Wi-Fi": that is first setup, not a fix, so it is FIX_NONE.
  bool saved = false;
  bool on_wifi = false;
  // A network is being tried: the app's (Improv PROVISIONING), one typed on
  // the hotspot page, or a switch to a saved one.
  bool joining = false;
  // The button press was accepted for setup this outage and hasn't timed out.
  bool pressed = false;
  bool ble_link = false;        // a phone holds a Bluetooth link
  bool hotspot_client = false;  // a phone is on the panel's own Wi-Fi
  LostReason reason = LostReason::UNKNOWN;
  uint32_t now_ms = 0;
  // When the panel joined a network after an outage (fix_back_on() says
  // which joins count).
  uint32_t back_on_ms = 0;
  // When a network handed to the panel in this outage failed to join.
  uint32_t failed_ms = 0;
};

// FixFacts.joining: the app's network (Improv PROVISIONING), a network
// handed over and not saved yet (saved_networks waits 60 s on it), one typed
// by hand that the start-up screen sees joining (components/gameday/
// typed_join.h), or a switch to a saved one. A hand-typed join the screen
// has called failed (after 30 s) stops counting, though saved_networks still
// waits on it, so the step says "didn't join" when the screen does.
inline bool fix_joining(bool provisioning, bool unsaved, bool typed_joining, bool typed_failed, bool switching) {
  return provisioning || (unsaved && !typed_failed) || typed_joining || switching;
}

// What the panel keeps about a network handed over by hand (the hotspot page
// or USB): its try is saved_networks', and the start-up screen (TypedJoin)
// says when it joins and when it failed. Main loop only.
struct HandTyped {
  bool joining : 1;  // the screen shows it joining
  bool failed : 1;   // this try failed and its "didn't join" is marked, once a try
  // A try started while the screen still reported an earlier one's failure
  // (the same name and password saved again), which isn't this try's.
  bool stale : 1;
  // The same name and password again with the earlier try still going, like a
  // reload of the hotspot's Joining page: the screen goes on counting from
  // the first, so nothing it says is this try's.
  bool again : 1;
  // The last "didn't join" was a try's of this kind, so it names that network
  // and not the one the app's setup last failed on.
  bool named : 1;
  HandTyped() : joining(false), failed(false), stale(false), again(false), named(false) {}

  void start(bool same_as_running) {
    this->failed = false;
    this->stale = true;
    this->again = same_as_running;
  }
  // saved_networks gave up on the try. True when its "didn't join" starts
  // now: the screen hadn't called it failed already.
  bool over() {
    const bool marks = !this->failed;
    this->failed = false;
    this->stale = false;
    this->again = false;
    this->named |= marks;
    return marks;
  }
  // What the screen says on each poll; failed_ms is its last failure, 0 for
  // none. True when "didn't join" starts at failed_ms. The same name and
  // password saved again leave the screen's answer as it was, so that try's
  // end is left to over().
  bool note(bool joining_now, uint32_t failed_ms) {
    this->joining = joining_now;
    if (joining_now) {
      this->failed = false;
      this->stale = this->again;
      return false;
    }
    if (failed_ms == 0 || this->failed || this->stale)
      return false;
    this->failed = true;
    this->named = true;
    return true;
  }
  // The app's setup failed. After its hand-back (app_handover.h, go_back()),
  // which can end a try from the hotspot page: the panel was joining the
  // app's network then.
  void app_failed() { this->named = false; }
  // On a network.
  void joined() {
    this->joining = false;
    this->failed = false;
    this->again = false;
  }
};

inline bool fix_within(uint32_t since_ms, uint32_t now_ms, uint32_t span_ms) {
  return since_ms != 0 && now_ms - since_ms < span_ms;
}

// The step, first match wins. A Bluetooth link before the press stays on the
// lost step, so the app says to press too; anyone on the hotspot had the
// password, which shows only after a press, so that counts as a phone.
inline uint8_t fix_step(const FixFacts &f) {
  if (f.on_wifi)
    return fix_within(f.back_on_ms, f.now_ms, FIX_BACK_ON_MS) ? FIX_BACK_ON : FIX_NONE;
  if (!f.saved)
    return FIX_NONE;
  if (f.joining)
    return FIX_JOINING;
  if (fix_within(f.failed_ms, f.now_ms, FIX_DIDNT_JOIN_MS))
    return FIX_DIDNT_JOIN;
  if (f.hotspot_client || (f.pressed && f.ble_link))
    return FIX_PHONE;
  if (f.pressed)
    return FIX_PRESSED;
  return f.reason == LostReason::JOIN_FAILS ? FIX_LOST_JOIN_FAILS : FIX_LOST_NOT_SEEN;
}

// Whether step 4 asks for the password (true) or for a network to pick. From
// the reason and not the last lost step on the screen, which a press or the
// wait after a power cut can hide. A join being tried starts the reason over,
// so an unknown one keeps the last answer. Starts over at false on a join.
inline bool fix_wants_password(bool last, LostReason reason) {
  return reason == LostReason::UNKNOWN ? last : reason == LostReason::JOIN_FAILS;
}

// A join counts as "back on" when the step just before it was not FIX_NONE:
// the panel had a saved network (not first setup) and had been off it, either
// after being on a network this boot or long enough for Bluetooth to come on.
// The first join after power-up, with the router there, is not back on.
inline bool fix_back_on(uint8_t step_before, bool was_off_after_on, bool bluetooth_was_up) {
  return step_before != FIX_NONE && (was_off_after_on || bluetooth_was_up);
}

// The byte that carries the step, in the advert (the Improv service data's
// first reserved byte) and on the step characteristic. Bit 7 says this
// firmware fills it, so the app can tell step 0 from older firmware that
// leaves the byte 0; bits 0 to 6 are the step.
static constexpr uint8_t FIX_STEP_PRESENT = 0x80;
inline uint8_t fix_step_byte(uint8_t step) { return (uint8_t) (FIX_STEP_PRESENT | (step & 0x7F)); }

// The saved names go to whoever asks only while the press is accepted on a
// panel that asks for it (Improv's AUTHORIZED). Before the press, and on a
// panel that never asks (new, or in setup after "Reset Wi-Fi"), nobody gets
// a name.
inline bool fix_names_readable(bool needs_button, bool authorized) { return needs_button && authorized; }

// The answer to the app's "which networks are saved" request, as an Improv
// RPC result: [command][length][name length][name]...[checksum], the
// checksum the low byte of the sum of every byte before it, the way Improv
// builds every result. The names in the order given: the network the panel
// is trying to get back on first (fix_names_lost_first()), as the app asks
// for that one's password. A name that doesn't fit is left out with every name after it; an
// empty list is the answer before the press. Returns the bytes written, or 0
// when out can't hold even an empty answer.
static constexpr uint8_t FIX_NAMES_COMMAND = 0xA0;
static constexpr size_t FIX_NAMES_MAX_PAYLOAD = 255;

// Moves lost to the front, the rest in their order. One not in names changes
// nothing.
inline void fix_names_lost_first(const char **names, size_t n, const char *lost) {
  for (size_t i = 0; i < n; i++) {
    if (strcmp(names[i], lost) != 0)
      continue;
    const char *const name = names[i];
    for (; i > 0; i--)
      names[i] = names[i - 1];
    names[0] = name;
    return;
  }
}

inline size_t fix_names_answer(uint8_t *out, size_t cap, const char *const *names, size_t n) {
  if (out == nullptr || cap < 3)
    return 0;
  size_t pos = 2;
  for (size_t i = 0; i < n; i++) {
    const size_t len = names[i] == nullptr ? 0 : strlen(names[i]);
    if (len == 0 || len > 255 || pos - 2 + 1 + len > FIX_NAMES_MAX_PAYLOAD || pos + 1 + len + 1 > cap)
      break;
    out[pos++] = (uint8_t) len;
    memcpy(out + pos, names[i], len);
    pos += len;
  }
  out[0] = FIX_NAMES_COMMAND;
  out[1] = (uint8_t) (pos - 2);
  uint8_t sum = 0;
  for (size_t i = 0; i < pos; i++)
    sum = (uint8_t) (sum + out[i]);
  out[pos++] = sum;
  return pos;
}

}  // namespace wifi_list
