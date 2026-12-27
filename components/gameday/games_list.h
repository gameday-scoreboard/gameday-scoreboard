// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Two or four games on one screen in Favorite teams: which of the days read
// for the ticker (score_strip.h) could take a place. Pure, no ESPHome
// includes, so the host tests compile it directly.
#pragma once

#include <cstdint>

#include "games_feed.h"
#include "live_scan.h"
#include "score_strip.h"

namespace espn {

// Every game of the leagues in `followed` (scan_league_bit), handed to add
// with its interest. The days of a league no longer followed stay in the
// list, in case it is back soon, but nothing reads them again. A game's `on`
// is the ticker's own: false for all while its other scores are off.
template<typename Add> void games_from_days(const StripList &days, uint16_t followed, Add add) {
  for (const StripGame &g : days) {
    if ((followed & scan_league_bit(g.league)) == 0)
      continue;
    GamesCand c;
    c.t.event = g.event;
    c.t.state = g.state == StripState::LIVE    ? TileState::LIVE
                : g.state == StripState::LATER ? TileState::PRE
                                               : TileState::FINAL;
    c.t.start = g.kickoff;
    c.league = g.league;
    c.away_id = g.away_id;
    c.home_id = g.home_id;
    add(c, g.interest);
  }
}

}  // namespace espn
