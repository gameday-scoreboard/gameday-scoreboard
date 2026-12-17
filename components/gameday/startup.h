// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Startup helpers: the fallback team info a boot can start from, and how long
// the boot screen waits for the first scoreboard. Pure, with no ESPHome
// includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>

#include "espn_parse.h"

namespace espn {

// The "Switch every" setting, in minutes. A saved value outside the range is
// treated as corrupt at boot and replaced with the default.
static const int kRotateMinMinutes = 1;
static const int kRotateMaxMinutes = 30;
static const int kRotateDefaultMinutes = 1;

inline bool rotate_minutes_valid(int minutes) {
  return minutes >= kRotateMinMinutes && minutes <= kRotateMaxMinutes;
}

inline int clamp_rotate_minutes(int minutes) {
  if (minutes < kRotateMinMinutes)
    return kRotateMinMinutes;
  if (minutes > kRotateMaxMinutes)
    return kRotateMaxMinutes;
  return minutes;
}

// Under a minute, Switch every takes one of these steps, in seconds. They are
// saved apart from the minutes (a byte of their own), so the minutes stay a
// valid 1 and firmware from before reads a 1 minute switch.
static const uint8_t kRotateSecondSteps[] = {5, 10, 15, 30, 45};

inline bool rotate_seconds_valid(int seconds) {
  for (uint8_t s : kRotateSecondSteps)
    if (seconds == s)
      return true;
  return false;
}

// The switch in seconds from what is saved: the seconds when they are one of
// the steps, else the minutes.
inline int rotate_switch_s(int minutes, int seconds) {
  if (rotate_seconds_valid(seconds))
    return seconds;
  return clamp_rotate_minutes(minutes) * 60;
}

// The saved seconds at startup: they stand only while the saved minutes
// are still the 1 they were saved beside. Firmware without the seconds
// changes only the minutes, so other minutes mean the owner picked a time
// there since, and that time rules. 0 is none.
inline int rotate_saved_seconds(int seconds, int minutes) {
  return rotate_seconds_valid(seconds) && minutes == kRotateMinMinutes ? seconds : 0;
}

// A requested switch in seconds onto the nearest step: 5 to 45 s under a
// minute, then whole minutes from 1 to 30, the way minus and plus step.
inline int snap_rotate_seconds(int seconds) {
  if (seconds >= 60) {
    int minutes = seconds / 60 + (seconds % 60 >= 30 ? 1 : 0);
    return clamp_rotate_minutes(minutes) * 60;
  }
  int best = kRotateSecondSteps[0];
  for (uint8_t s : kRotateSecondSteps) {
    int d = seconds > s ? seconds - s : s - seconds;
    int bd = seconds > best ? seconds - best : best - seconds;
    if (d <= bd)
      best = s;
  }
  // Between 45 s and a minute, a minute is the closer step.
  if (seconds > 45 && 60 - seconds <= seconds - 45)
    return 60;
  return best;
}

// The team endpoint's answer for the fallback team (favorite #1), kept in
// flash so a boot can go straight to the scoreboard instead of reading the
// team endpoint (about 23 KB) first. Only what the scoreboard request needs.
struct TeamCache {
  uint8_t league;
  uint32_t team_id;
  char event_id[16];
  int64_t kickoff_epoch;
  uint32_t group;
  int64_t saved_epoch;
} __attribute__((packed));
static_assert(sizeof(TeamCache) == 41,
              "TeamCache is saved: a new size needs a new preference key or a migration, not a new number");

// Older than this, the team endpoint is read again first.
static const int64_t TEAM_CACHE_MAX_AGE = 24 * 3600;
// A cached game that kicked off longer ago than this is over: read again.
static const int64_t TEAM_CACHE_GAME_OVER = 4 * 3600;

// Fills `out` from the schedule just read for this team. False when the read
// had nothing to say (no schedule, or no clock yet). A cup game, one with no
// kickoff time yet, no next game at all, or an event id too long for the
// record saves a blank record, which never loads: the record has no room
// for them, and an older game must not load in their place.
inline bool team_cache_save(const Schedule &s, League league, uint32_t team_id, int64_t now_epoch,
                            TeamCache &out) {
  if (!s.valid || now_epoch <= 0)
    return false;
  if (s.comp_slug != nullptr || s.time_tbd || s.event_id.empty() || s.event_id.size() >= sizeof(out.event_id)) {
    out = TeamCache{};
    return true;
  }
  out = TeamCache{};
  out.league = (uint8_t) league;
  out.team_id = team_id;
  memcpy(out.event_id, s.event_id.c_str(), s.event_id.size());
  out.kickoff_epoch = s.kickoff_epoch;
  out.group = s.group;
  out.saved_epoch = now_epoch;
  return true;
}

// The cached schedule, only while it can still be right: the same team,
// saved in the last day, and a game that has not been over for hours.
inline bool team_cache_load(const TeamCache &c, League league, uint32_t team_id, int64_t now_epoch,
                            Schedule &out) {
  char id[sizeof(c.event_id) + 1];
  memcpy(id, c.event_id, sizeof(c.event_id));
  id[sizeof(c.event_id)] = '\0';
  if (c.league != (uint8_t) league || c.team_id != team_id || id[0] == '\0')
    return false;
  int64_t age = now_epoch - c.saved_epoch;
  if (age < 0 || age > TEAM_CACHE_MAX_AGE)
    return false;
  if (c.kickoff_epoch < now_epoch - TEAM_CACHE_GAME_OVER)
    return false;
  out = Schedule{};
  out.valid = true;
  out.event_id = id;
  out.kickoff_epoch = c.kickoff_epoch;
  out.group = c.group;
  adopt_league(out, league);
  return true;
}

// Live games: the game the board followed, kept in flash so a restart in the
// middle of it goes back to it instead of to the first live game a scan
// reads. Saved when the board starts following a game, blank when nothing
// is live.
struct LiveCache {
  uint8_t league;
  char event_id[16];
  uint32_t group;
  uint32_t away_id;     // the side the board names first (live_away_id_)
  int64_t saved_epoch;  // when the board started following it
} __attribute__((packed));
static_assert(sizeof(LiveCache) == 33,
              "LiveCache is saved: a new size needs a new preference key or a migration, not a new number");

// Started longer ago than this, a followed game is over.
static const int64_t LIVE_CACHE_MAX_AGE = 4 * 3600;

// The record for the game just followed; a blank one for an id too long
// for it, so an older game can't load in its place.
inline LiveCache live_cache_save(const Schedule &s, uint32_t away_id, int64_t now_epoch) {
  LiveCache out{};
  if (!s.valid || now_epoch <= 0 || s.event_id.empty() || s.event_id.size() >= sizeof(out.event_id))
    return out;
  out.league = s.league;
  memcpy(out.event_id, s.event_id.c_str(), s.event_id.size());
  out.group = s.group;
  out.away_id = away_id;
  out.saved_epoch = now_epoch;
  return out;
}

// The saved game, while it can still be on: followed within the last four
// hours. The first read of it says whether it is.
inline bool live_cache_load(const LiveCache &c, int64_t now_epoch, Schedule &out, uint32_t &away_id) {
  char id[sizeof(c.event_id) + 1];
  memcpy(id, c.event_id, sizeof(c.event_id));
  id[sizeof(c.event_id)] = '\0';
  if (id[0] == '\0' || now_epoch <= 0)
    return false;
  const int64_t age = now_epoch - c.saved_epoch;
  if (age < 0 || age > LIVE_CACHE_MAX_AGE)
    return false;
  out = Schedule{};
  out.valid = true;
  out.event_id = id;
  out.group = c.group;
  out.kickoff_epoch = c.saved_epoch;
  adopt_league(out, (League) c.league);
  away_id = c.away_id;
  return true;
}

// Once something asks the boot screen to hide, it stays up until the first
// real scoreboard is ready, and never longer than this after that ask. Then
// it hides over whatever the board has.
static const uint32_t BOOT_HOLD_CAP_MS = 10 * 1000;

// How long the boot screen's joined moment (firmware/pages/boot.yaml,
// boot_joined_show) holds after the panel joins a network it was just
// given, before the invitation, the address or the board.
static const uint32_t BOOT_JOINED_MS = 4 * 1000;

// since_ms is millis() when the hold started; 0 means no hold is running.
// Unsigned subtraction keeps the age right across the millis() wrap.
inline bool boot_hold(bool board_ready, uint32_t since_ms, uint32_t now_ms) {
  return !board_ready && since_ms != 0 && (uint32_t) (now_ms - since_ms) < BOOT_HOLD_CAP_MS;
}

// The boot screen's turns (boot_qr_cycle in firmware/pages/boot.yaml): a
// state's own text for 5 s, the QR for 8 s, then an extra 5 s turn when the
// state has one (the hotspot), and for setup after "Reset Wi-Fi" a last 5 s
// saying that unplugging the panel goes back to its saved networks, round and
// round. The owner says whose run it is (1 invited, 2 Wi-Fi lost, 3 setup, 4
// setup after "Reset Wi-Fi", 5 sign-in, 6 the boot button, 0 none). A new
// owner, or the same one gaining or losing its extra turn, starts again at
// the text, so a run never opens partway through. Owner 0 stops the turns.
enum BootQrOwner : int {
  QR_NONE = 0,
  QR_INVITED = 1,
  QR_LOST = 2,
  QR_SETUP = 3,
  QR_SETUP_RESET = 4,
  QR_SIGN_IN = 5,
  QR_BUTTON = 6,
};

// The turns: 0 the state's text, 1 the QR, 2 the extra turn, 3 unplug.
class BootQrTurns {
 public:
  static constexpr uint32_t TEXT_MS = 5000, QR_MS = 8000, EXTRA_MS = 5000, UNPLUG_MS = 5000;

  int frame(uint32_t now_ms, int owner, bool extra) {
    int frame = 0;
    const int key = owner == QR_NONE ? 0 : owner * 2 + (extra ? 1 : 0);
    if (key == 0) {
      this->since_ms_ = 0;
    } else {
      if (key != this->key_ || this->since_ms_ == 0)
        this->since_ms_ = now_ms == 0 ? 1 : now_ms;
      const uint32_t extra_ms = extra ? EXTRA_MS : 0;
      const uint32_t period = TEXT_MS + QR_MS + extra_ms + (owner == QR_SETUP_RESET ? UNPLUG_MS : 0);
      const uint32_t t = (now_ms - this->since_ms_) % period;
      frame = t < TEXT_MS ? 0 : t < TEXT_MS + QR_MS ? 1 : t < TEXT_MS + QR_MS + extra_ms ? 2 : 3;
    }
    this->key_ = key;
    return frame;
  }

 private:
  uint32_t since_ms_{0};
  int key_{0};
};

// A network in the Wi-Fi component's memory that was typed on the hotspot
// page or sent over USB and that the panel hasn't joined yet: any network
// that turns up during setup, and in an outage one that isn't saved and that
// the panel wasn't on this boot. is_saved() is only asked when it matters,
// since it walks the saved list.
template <typename IsSaved>
inline bool boot_typed_network(bool have_creds, bool was_setup, bool any_saved, bool same_as_joined,
                               IsSaved is_saved) {
  if (!have_creds)
    return false;
  if (was_setup)
    return true;
  return any_saved && !same_as_joined && !is_saved();
}

}  // namespace espn
