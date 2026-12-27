// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A set of leagues in one number, bit v for League value v: Live games'
// picks, a playlist's sports, what a scan found live, the finals. One type
// and one shift for all of them, since 1u << 40 is 0 or worse without a
// warning. Pure, no ESPHome includes, so the host tests cover it.
#pragma once

#include <cstdint>

#include "leagues.h"

namespace espn {

using LeagueMask = uint64_t;
static_assert(kLeagueCount <= 64, "a LeagueMask holds a bit per League value below 64, and LeaguePrefs saves it so");

// League value v's bit, 0 for a value past the mask (a byte from flash or a request).
constexpr LeagueMask league_bit(uint8_t league) { return league < 64 ? (LeagueMask) 1 << league : 0; }
constexpr LeagueMask league_bit(League league) { return league_bit((uint8_t) league); }

// The leagues of mask this firmware has and has games for.
constexpr LeagueMask game_leagues(LeagueMask mask) {
  LeagueMask games = 0;
  for (const auto &l : kLeagues)
    if (!leaderboard_sport(l.sport))
      games |= league_bit(l.league);
  return mask & games;
}

// The leagues of mask this firmware has no row for: picked on firmware that
// has them. They stay saved while the owner changes the rest here.
constexpr LeagueMask missing_leagues(LeagueMask mask) {
  for (const auto &l : kLeagues)
    mask &= ~league_bit(l.league);
  return mask;
}

}  // namespace espn
