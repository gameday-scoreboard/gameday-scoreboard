// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The night schedule: between two times the owner sets, the panel runs at
// its own night brightness or switches its light off. A dimmed night goes to
// the normal brightness for a live game of the owner's team or one of their
// favorites, or a race, golf round or bout they follow, until it ends; a
// screen-off night stays dark whatever is on. The owner can skip the rest of
// either (a remote press, a team pick, Power on). Off out of the box. Pure,
// with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace espn {

// Minutes after local midnight
static const uint16_t kNightStartDefault = 23 * 60;
static const uint16_t kNightEndDefault = 7 * 60;
// Out of 255, like the Brightness setting
static const uint8_t kNightLevelDefault = 16;
static const uint16_t kMinutesPerDay = 24 * 60;

// Kept in flash. Its size is fixed: a blob that changes size fails to load
// and resets every setting in it, so later settings take the spare bytes.
struct NightPrefs {
  uint8_t on;           // 1 = the schedule runs
  uint16_t start;       // minutes after midnight
  uint16_t end;         // minutes after midnight, may be before start (past midnight)
  uint8_t screen_off;   // 1 = dark at night, 0 = at level
  uint8_t level;        // 1 to 255
  uint8_t spare[3];
} __attribute__((packed));
static_assert(sizeof(NightPrefs) == 10,
              "NightPrefs is saved: a new size needs a new preference key or a migration, not a new number");

inline NightPrefs night_defaults() {
  NightPrefs p{};
  p.start = kNightStartDefault;
  p.end = kNightEndDefault;
  p.level = kNightLevelDefault;
  return p;
}

// A blob from flash that can't be right (a later firmware's, or damage)
// goes back to the defaults field by field.
inline void night_sanitize(NightPrefs &p) {
  const NightPrefs d = night_defaults();
  if (p.start >= kMinutesPerDay)
    p.start = d.start;
  if (p.end >= kMinutesPerDay)
    p.end = d.end;
  if (p.level == 0)
    p.level = d.level;
  p.on = p.on ? 1 : 0;
  p.screen_off = p.screen_off ? 1 : 0;
}

// "23:00" or "7:05" -> minutes after midnight, -1 for anything else
inline int night_parse_time(const std::string &v) {
  size_t colon = v.find(':');
  if (colon == std::string::npos || colon == 0 || colon > 2 || v.size() != colon + 3)
    return -1;
  int h = 0, m = 0;
  for (size_t i = 0; i < v.size(); i++) {
    if (i == colon)
      continue;
    if (v[i] < '0' || v[i] > '9')
      return -1;
    if (i < colon)
      h = h * 10 + (v[i] - '0');
    else
      m = m * 10 + (v[i] - '0');
  }
  if (h > 23 || m > 59)
    return -1;
  return h * 60 + m;
}

// Minutes after midnight -> "07:00", the form the page's time fields use
inline std::string night_time_text(uint16_t minutes) {
  char buf[8];
  snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned) (minutes / 60 % 24), (unsigned) (minutes % 60));
  return buf;
}

// Minutes after midnight -> "7:00 AM", for the log
inline std::string night_clock12(uint16_t minutes) {
  const unsigned h = minutes / 60 % 24;
  char buf[12];
  snprintf(buf, sizeof(buf), "%u:%02u %s", h % 12 == 0 ? 12 : h % 12, (unsigned) (minutes % 60), h < 12 ? "AM" : "PM");
  return buf;
}

// True when the minute is inside [start, end), across midnight when end is
// earlier than start. The same start and end is an empty window.
inline bool night_window(uint16_t start, uint16_t end, int minute) {
  if (start == end)
    return false;
  if (start < end)
    return minute >= start && minute < end;
  return minute >= start || minute < end;
}

// A change that would leave the same start and end, a schedule that is on
// and never runs, keeps the hours it had. The device page refuses it; an
// app, a script or a restored backup can still send it. True when it kept them.
inline bool night_keep_hours(NightPrefs &next, const NightPrefs &now) {
  if (next.start != next.end)
    return false;
  next.start = now.start;
  next.end = now.end;
  return true;
}

// What the schedule is doing right now
enum class Night : uint8_t {
  DAY = 0,   // off, outside its hours, or no clock yet
  DIM,       // at the night brightness
  DARK,      // screen off
  GAME,      // its hours, at the normal brightness: a dimmed night with a game, race, round or bout of the owner's, or Keep score up (wake.h)
  SKIPPED,   // its hours, but the owner turned it off for the rest of this night
};

// clock_valid false (no time yet) never darkens the panel: a dark panel
// that can't say why looks broken. Screen off comes before a live game, also
// one that was on when the night began: only the owner lights it (skipped).
inline Night night_state(const NightPrefs &p, bool clock_valid, int minute, bool owner_live, bool skipped = false) {
  if (!p.on || !clock_valid || !night_window(p.start, p.end, minute))
    return Night::DAY;
  if (skipped)
    return Night::SKIPPED;
  if (p.screen_off)
    return Night::DARK;
  return owner_live ? Night::GAME : Night::DIM;
}

// True when the schedule has the panel dim or dark, the states an owner's
// press takes it out of. In GAME it is lit already.
inline bool night_holding(Night state) { return state == Night::DIM || state == Night::DARK; }

// When a night skipped at `now` (seconds, local minute `minute`) is over:
// the end of the hours it is in. Kept as a time, not a flag, so a restart
// inside the same night (the nightly update) still knows it was skipped
// and the next night can't.
//
// `offset` gives the panel's UTC offset, in seconds, at an epoch. Clocks
// that change before the end move it by the change: on the night they go
// back, a skip made before 2 AM has an hour more to run, so the panel stays
// lit until the real 7 AM instead of going dark from 6 to 7. An end inside
// the hour the clocks skip forward has no local time; the later of the two
// guesses is kept, and the hours check ends the skip when the clock passes
// the end. An end inside the hour the clocks go back over comes twice; the
// skip runs to the second, so the repeated hour stays lit too.
using NightUtcOffset = int32_t (*)(int64_t epoch);
inline int64_t night_skip_until(const NightPrefs &p, int64_t now, int minute, int second, NightUtcOffset offset) {
  const int left = (p.end - minute + kMinutesPerDay) % kMinutesPerDay;
  const int64_t naive = now - second + (int64_t) left * 60;
  const int32_t here = offset(now);
  const int64_t once = naive + here - offset(naive);
  const int64_t twice = naive + here - offset(once);
  int64_t end = once > twice ? once : twice;
  const int32_t back = offset(end) - offset(end + 2 * 3600);
  if (back > 0 && offset(end + back) == offset(end) - back)
    end += back;
  return end;
}

// The longest the clocks go back, in seconds.
static const int64_t kNightRepeatSecs = 3600;

// True when a skip that runs to `until` is over at `now` (local minute
// `minute`): the schedule is off, the end has come, or the clock is outside
// the hours. Two times outside them belong to the same night when the clocks
// go back, and the skip runs on through both: an hour or less before the end,
// between its first pass and its second, and the repeated hour itself, where
// the clock can read before a start it has already passed.
inline bool night_skip_over(const NightPrefs &p, int minute, int64_t now, int64_t until, NightUtcOffset offset) {
  if (!p.on || now >= until)
    return true;
  if (night_window(p.start, p.end, minute) || until - now <= kNightRepeatSecs)
    return false;
  return offset(now - kNightRepeatSecs) <= offset(now);
}

// The brightness the owner wants right now, before heat and power have their
// say (guard.h): the night level, 0 for screen off, or the day setting.
inline uint8_t night_brightness(uint8_t day, Night state, const NightPrefs &p) {
  switch (state) {
    case Night::DIM:
      return p.level;
    case Night::DARK:
      return 0;
    default:
      return day;
  }
}

// What the schedule does with the panel's light (the Display light, Panel on):
// a screen-off night switches it off, and the end of the night, a skip or a
// change to a dimmed night switches back on only what the schedule switched off.
// Before it goes off the panel says good night (night_screen.cpp).
static const uint32_t kNightByeMs = 8000;

struct NightLight {
  uint32_t bye_ms{0};  // when the goodnight screen went up, 0 while it isn't up
  bool off{false};     // the schedule switched the light off
};

enum class NightLightDo : uint8_t {
  NONE,
  BYE,  // put the goodnight screen up; the step after kNightByeMs is OFF
  OFF,
  ON,
};

// Keep score lights a dark panel for its game (keep_score_screen.cpp) and
// leaves it as it found it.
struct NightBorrow {
  bool skips{false};   // lighting it skips the rest of the night, taken back when the game ends
  bool theirs{false};  // somebody had it off, not the schedule: it goes back off first
};
inline NightBorrow night_borrow(const NightLight &l, Night state) { return {night_holding(state), !l.off}; }

// One step, for what the schedule wants now. light_on: the Display light is
// on. say_bye false goes dark at once: a start inside the night hours.
inline NightLightDo night_light_step(NightLight &l, Night next, bool light_on, bool say_bye, uint32_t now_ms) {
  if (next != Night::DARK) {
    l.bye_ms = 0;
    const bool ours = l.off;
    l.off = false;
    return ours && !light_on ? NightLightDo::ON : NightLightDo::NONE;
  }
  if (!light_on) {
    // Off already: the schedule's doing (off stays set) or somebody else's,
    // whose light stays off in the morning.
    l.bye_ms = 0;
    return NightLightDo::NONE;
  }
  if (say_bye && l.bye_ms == 0) {
    l.bye_ms = now_ms == 0 ? 1 : now_ms;
    return NightLightDo::BYE;
  }
  if (say_bye && now_ms - l.bye_ms < kNightByeMs)
    return NightLightDo::NONE;
  l.bye_ms = 0;
  l.off = true;
  return NightLightDo::OFF;
}

// A start with the light already off for the night (RTC memory kept, but a
// brownout can lose the clock): without the time nobody can tell whether the
// night is over, so the light waits for it. Not past kNightClockWaitMs: a
// dark panel that never gets the time lights, as night_state has it.
static const uint32_t kNightClockWaitMs = 120000;
inline bool night_wait_clock(bool kept_off, bool clock_valid, bool in_setup, uint32_t up_ms) {
  return kept_off && !clock_valid && !in_setup && up_ms < kNightClockWaitMs;
}

// How the last run left the light in the night hours, kept until a look with
// the time known has used it, and what happened to the light before that.
enum class NightKept : uint8_t {
  NONE = 0,
  OURS,    // off, switched off by the schedule
  THEIRS,  // off, switched off by anybody else, before a crash or a dip in the power
};
struct NightBoot {
  NightKept kept{NightKept::NONE};
  bool moved{false};     // the light has changed since: the wait ran out and lit it, or somebody switched it off
  uint32_t taken_ms{0};  // when somebody switched it on, 0 for nobody
};

// One look at the kept light, before night_light_step, which handles the
// schedule's own (OURS) from there. next is DAY while the time isn't known.
// asleep: After the game switched the light off.
inline NightLightDo night_boot_step(NightBoot &b, Night next, bool clock_valid, bool in_setup, bool asleep) {
  const bool theirs = b.kept == NightKept::THEIRS;
  if (clock_valid || in_setup)
    b.kept = NightKept::NONE;
  if (in_setup)  // Reset Wi-Fi or a factory reset: setup needs the screen
    return theirs && !b.moved ? NightLightDo::ON : NightLightDo::NONE;
  if (clock_valid && next != Night::DAY)
    return theirs && b.moved ? NightLightDo::OFF : NightLightDo::NONE;
  // The hours are over, so it lights as after any other crash, or the
  // wait for the time is.
  const bool light = theirs && !b.moved && !asleep;
  b.moved = b.moved || b.kept != NightKept::NONE;
  return light ? NightLightDo::ON : NightLightDo::NONE;
}

// Somebody switched the light before the time was known, or picked something
// on a lit panel. On: the panel is theirs and what was kept is dropped. Off:
// it stays off like any light switched off by hand. ESPHome reports an off on
// a light that is off already too, which changes nothing.
inline void night_boot_hand(NightBoot &b, bool on, uint32_t now_ms) {
  if (on) {
    b.kept = NightKept::NONE;
    b.taken_ms = now_ms == 0 ? 1 : now_ms;
    return;
  }
  if (b.kept != NightKept::NONE && !b.moved)
    return;
  if (b.kept != NightKept::NONE || b.taken_ms != 0) {
    b.kept = NightKept::THEIRS;
    b.moved = true;
  }
  b.taken_ms = 0;
}

// The first look with the time known, at `now` (local minute `minute`), after
// somebody switched the light on ago_s seconds earlier: true when that was in
// this same night, which it then skips like any other turn on in the hours.
// The offsets (night_skip_until) count a clock change in between.
inline bool night_boot_skips(const NightPrefs &p, Night next, int minute, int64_t now, uint32_t ago_s,
                             NightUtcOffset offset) {
  const int64_t into = (int64_t) ((minute - p.start + kMinutesPerDay) % kMinutesPerDay) * 60 + now % 60;
  return night_holding(next) && (int64_t) ago_s + offset(now) - offset(now - ago_s) <= into;
}

// For the state document's night_now and the log
inline const char *night_word(Night state) {
  switch (state) {
    case Night::DIM:
      return "dim";
    case Night::DARK:
      return "off";
    case Night::GAME:
      return "game";
    case Night::SKIPPED:
      return "skipped";
    default:
      return "";
  }
}

}  // namespace espn
