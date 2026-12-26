// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Holding the panel's button. firmware/pages/boot.yaml times the hold from the
// press every 100 ms (boot_hold_tick) and does what letting go asks for
// (power_button on_release). Nothing is erased while the button is down: the
// hold picks what happens, the screen says what that is, and letting go does
// it, so the owner reads the screen first and can still back out.
//
//   1.5 s  the address, as a short press shows it
//   5 s    Keep holding to / reset Wi-Fi / in 5s, the bar filling
//   10 s   Let go to / reset Wi-Fi / Hold 10s more / to erase all
//   20 s   Let go to / erase all / Hold 10s more / to cancel
//   30 s   Let go to / cancel
//
// Letting go at 10 to 20 s resets Wi-Fi, at 20 to 30 s erases all. Any other
// time it resets nothing. A panel the night schedule has dark, or one switched
// off with a click, lights at 1.5 s, or the countdown would run where nobody
// can read it. Pure, with no ESPHome includes, so the host tests compile it.
#pragma once

#include <cstdint>

namespace espn {

static const uint32_t kHoldAddressMs = 1500;
static const uint32_t kHoldWarnMs = 5000;
static const uint32_t kHoldWifiMs = 10000;
static const uint32_t kHoldEraseMs = 20000;
static const uint32_t kHoldCancelMs = 30000;

enum HoldStage : int {
  HOLD_NONE = 0,       // up, or down under 1.5 s
  HOLD_ADDRESS = 1,    // the address
  HOLD_WARN = 2,       // counting down to the Wi-Fi reset
  HOLD_WIFI = 3,       // letting go resets Wi-Fi
  HOLD_ERASE = 4,      // letting go erases all
  HOLD_CANCEL = 5,     // letting go cancels
  HOLD_RESETTING = 6,  // a reset is on its way, until the restart
};

// The stage a hold of held_ms has reached, from 5 s on. Under 5 s it is the
// address or nothing, which BootHold::tick works out from the stage before.
inline int hold_countdown_stage(uint32_t held_ms) {
  return held_ms >= kHoldCancelMs ? HOLD_CANCEL
         : held_ms >= kHoldEraseMs ? HOLD_ERASE
         : held_ms >= kHoldWifiMs  ? HOLD_WIFI
                                   : HOLD_WARN;
}

// Whole seconds left in a countdown stage, so the screen reads 10 to 1. 0 in
// the last stage, which has no end.
inline unsigned hold_seconds_left(int stage, uint32_t held_ms) {
  if (stage == HOLD_CANCEL)
    return 0;
  const uint32_t end = stage == HOLD_WARN ? kHoldWifiMs : stage == HOLD_WIFI ? kHoldEraseMs : kHoldCancelMs;
  return held_ms >= end ? 0 : (unsigned) ((end - held_ms + 999) / 1000);
}

// What letting go does.
enum class HoldRelease {
  IGNORED,     // a reset is already on its way
  NOTHING,     // a short press: the address stays up for its 20 s
  BACK_OUT,    // out of the warning, back to the address screen
  RESET_WIFI,  // forget the saved networks and restart
  ERASE_ALL,   // the factory reset
};

// What one 100 ms tick asks the screen for.
struct HoldTick {
  bool address = false;     // show the address (the hold reached 1.5 s)
  bool turn_on = false;     // switch the display on: a click had it off
  bool night_lift = false;  // lift the night schedule's dark screen (gd_guard)
  bool countdown = false;   // the countdown takes the screen (the hold reached 5 s)
  bool new_stage = false;   // stage changed this tick: log it
};

// The hold's state, one global in firmware/pages/boot.yaml (boot_hold).
struct BootHold {
  uint32_t press_ms = 0;   // millis() at the press, 0 while the button is up
  int stage = HOLD_NONE;
  bool night_lit = false;  // the hold lit a screen the night schedule had dark

  // The countdown has the screen: nothing else paints the overlay.
  bool counting() const { return this->stage >= HOLD_WARN; }

  // The button went down at now_ms.
  void press(uint32_t now_ms) {
    if (this->stage == HOLD_RESETTING)
      return;
    this->press_ms = now_ms == 0 ? 1 : now_ms;
    this->stage = HOLD_NONE;
  }

  // Every 100 ms. night_dark: the night schedule has the screen off right now;
  // display_on: the Display light is on. Both are read only at 1.5 s.
  HoldTick tick(uint32_t now_ms, bool night_dark, bool display_on) {
    HoldTick t;
    if (this->press_ms == 0 || this->stage == HOLD_RESETTING)
      return t;
    const uint32_t held = now_ms - this->press_ms;
    if (held < kHoldWarnMs) {
      if (held >= kHoldAddressMs && this->stage < HOLD_ADDRESS) {
        this->stage = HOLD_ADDRESS;
        t.address = true;
        t.turn_on = !display_on;
        if (night_dark) {
          this->night_lit = true;
          t.night_lift = true;
        }
      }
      return t;
    }
    const int s = hold_countdown_stage(held);
    t.countdown = this->stage < HOLD_WARN;
    t.new_stage = s != this->stage;
    this->stage = s;
    return t;
  }

  // The button came up.
  HoldRelease release() {
    const int s = this->stage;
    this->press_ms = 0;
    if (s == HOLD_RESETTING)
      return HoldRelease::IGNORED;
    if (s == HOLD_WIFI || s == HOLD_ERASE) {
      this->stage = HOLD_RESETTING;
      return s == HOLD_WIFI ? HoldRelease::RESET_WIFI : HoldRelease::ERASE_ALL;
    }
    this->stage = HOLD_NONE;
    return s == HOLD_WARN || s == HOLD_CANCEL ? HoldRelease::BACK_OUT : HoldRelease::NOTHING;
  }

  // The address screen ended (boot_show_address). True when the hold had lit
  // a dark night screen and it goes dark again now. A countdown keeps it lit:
  // letting go starts the address screen again.
  bool address_done() {
    if (!this->night_lit || this->counting())
      return false;
    this->night_lit = false;
    return true;
  }

  // A long press during QC is QC's: the hold never starts.
  void forget_press() { this->press_ms = 0; }
};

// Whether the night schedule has its say on the screen's brightness. QC, the
// FCC screen, a held button and setup after "Reset Wi-Fi" light the panel at
// night (gd_guard, display_out, gd_dark_check).
inline bool night_rule_on(bool qc, bool regulatory, const BootHold &hold, bool in_setup) {
  return !qc && !regulatory && !hold.night_lit && !in_setup;
}

// Whether Keep score leaves the screen to something else: what
// night_rule_on() lists, the button's countdown, and the address screen
// (address_up: boot_show_address runs for its 20 seconds), which goes behind
// the game once the button is up. A Wi-Fi drop on its own isn't one, so a
// game goes on through it.
inline bool keep_steps_aside(bool qc, bool regulatory, const BootHold &hold, bool address_up, bool in_setup) {
  return !night_rule_on(qc, regulatory, hold, in_setup) || hold.counting() || address_up;
}

}  // namespace espn
