// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// What a panel keeps in RTC memory over its own restart, the nightly
// update's among them: a skipped night, who switched the light off in the
// night hours, and the wake's state (wake.h), so a panel After the game
// turned off stays off and one woken for a game isn't woken again for it.
// Whether the panel was off at all is in the boot log (health.h). A
// power cut drops all of it (health.h, rtc_state_kept). gameday.cpp holds the
// two records. Pure, no ESPHome includes, so the host tests cover it.
//
// Main loop only: on_boot and setup() read the records, and the night's and
// the wake's steps, on the same task, write them.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "health.h"
#include "night.h"
#include "wake.h"

namespace espn {

// Each mark catches memory a cut left random.
struct NightRtc {
  uint32_t mark;
  // The panel's light inside the night hours: switched off by the schedule,
  // which switches it back on, or by somebody else. Either way a restart in
  // those hours leaves it off. Or on, switched on by somebody before the time
  // was known. Anything else in here is nothing.
  uint32_t light;
  int64_t until;
};
// Releases have written this layout with these marks. A change to either is a
// new mark, or the update to it forgets the night or misreads it.
static_assert(sizeof(NightRtc) == 16 && offsetof(NightRtc, light) == 4 && offsetof(NightRtc, until) == 8,
              "NightRtc changed: change its marks and this layout");
static const uint32_t kNightSkipMark = 0x4E534B31;
static const uint32_t kNightLightOurs = 0x4E4C5431;
static const uint32_t kNightLightTheirs = 0x4E4C5432;
static const uint32_t kNightLightTaken = 0x4E4C5433;

// Kept as bytes: WakeState has default member initializers, and a member with
// a constructor would be zeroed at every boot.
struct WakeRtc {
  uint32_t mark;
  uint8_t state[sizeof(WakeState)];
};
static_assert(std::is_trivially_copyable<WakeState>::value, "WakeState is copied to RTC memory as bytes");
// The mark stands for this layout. An update that changes WakeState changes
// the mark too, or the first boot after it reads the old bytes as the new
// layout. These catch a change of size and a member moved within it.
static_assert(sizeof(WakeState) == 24 && offsetof(WakeState, woke_for) == 0 && offsetof(WakeState, ended_at) == 8 &&
                  offsetof(WakeState, linger_s) == 16 && offsetof(WakeState, sport_woke) == 18 &&
                  offsetof(WakeState, was_live) == 20 && offsetof(WakeState, asleep) == 21 &&
                  offsetof(WakeState, held) == 22 && offsetof(WakeState, lit) == 23,
              "WakeState changed: change kWakeMark and this layout");
static const uint32_t kWakeMark = 0x57414B34;
// The layouts before WakeState had sport_woke (the upper bytes, always 0, of a
// longer linger_s), lit, and before that held, in the same 24 bytes: read as
// they are, with the missing ones off, so the update that adds them keeps a
// panel After the game turned off still off.
static const uint32_t kWakeMarkV3 = 0x57414B33;
static const uint32_t kWakeMarkV2 = 0x57414B32;
static const uint32_t kWakeMarkV1 = 0x57414B31;

// ESP-IDF never clears RTC_NOINIT memory, and a short power cut can leave a
// mark whole (health.h, rtc_state_kept). A start from power drops the
// records, so the panel comes on and a skipped night ends, as after any
// power cut. Runs from on_boot and from setup(); the second call finds
// nothing left to clear.
inline void rtc_after_start(NightRtc &n, WakeRtc &w, int reset_reason) {
  if (rtc_state_kept(reset_reason))
    return;
  n.mark = 0;
  n.light = 0;
  w.mark = 0;
}

inline void rtc_save_skip(NightRtc &n, int64_t until) {
  n.until = until;
  n.mark = until != 0 ? kNightSkipMark : 0;
}

// When the skipped night ends, 0 for none kept.
inline int64_t rtc_skip(const NightRtc &n) { return n.mark == kNightSkipMark ? n.until : 0; }

// Off in the night hours for any reason is off through a restart there.
// After the game's own sleep has its mark too. night_off: inside the hours
// with the light off.
inline void rtc_save_light(NightRtc &n, const NightLight &l, const NightBoot &b, bool night_off) {
  if (b.taken_ms != 0)
    n.light = kNightLightTaken;
  else if (l.off || b.kept == NightKept::OURS)
    n.light = kNightLightOurs;
  else if (night_off || b.kept == NightKept::THEIRS)
    n.light = kNightLightTheirs;
  else
    n.light = 0;
}

// still_dark: this start left the panel off as it was (boot_log_dark).
// Somebody else's off is then off like any other, with nothing to light if
// the hours ended meanwhile.
inline void rtc_load_light(const NightRtc &n, NightLight &l, NightBoot &b, bool still_dark) {
  l.off = n.light == kNightLightOurs;
  b.kept = l.off                                         ? NightKept::OURS
           : n.light == kNightLightTheirs && !still_dark ? NightKept::THEIRS
                                                         : NightKept::NONE;
  if (n.light == kNightLightTaken)
    b.taken_ms = 1;  // when is lost: counted from this start
}

inline void rtc_save_wake(WakeRtc &w, const WakeState &s) {
  memcpy(w.state, &s, sizeof(w.state));
  w.mark = kWakeMark;
}

// False, with s as it was, when nothing is kept.
inline bool rtc_load_wake(const WakeRtc &w, WakeState &s) {
  if (w.mark != kWakeMark && w.mark != kWakeMarkV3 && w.mark != kWakeMarkV2 && w.mark != kWakeMarkV1)
    return false;
  memcpy(&s, w.state, sizeof(s));
  if (w.mark == kWakeMarkV1)
    s.held = false;
  if (w.mark == kWakeMarkV1 || w.mark == kWakeMarkV2)
    s.lit = false;
  return true;
}

// Whether the panel starts with its light off, once rtc_after_start() ran.
// still_dark: it was off, for any reason, when it restarted itself
// (boot_log_dark). A crash or a watchdog lights it, but for a panel off in the
// night hours and one After the game turned off.
inline bool rtc_asleep(const NightRtc &n, const WakeRtc &w, bool still_dark) {
  if (still_dark || n.light == kNightLightOurs || n.light == kNightLightTheirs)
    return true;
  WakeState s;
  return rtc_load_wake(w, s) && s.asleep;
}

// The next start lights the panel: Reset Wi-Fi or a factory reset comes next.
// Turned on before the time was known is a lit panel, and stays the owner's
// for the rest of the night. So does a skipped night.
inline void rtc_forget_dark(NightRtc &n, WakeRtc &w) {
  if (n.light != kNightLightTaken)
    n.light = 0;
  w.mark = 0;
}

}  // namespace espn
