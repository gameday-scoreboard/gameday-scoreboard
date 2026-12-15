// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's looks, and the one call that draws whichever is picked.
#pragma once

#include "flights_board.h"
#include "flights_radar.h"
#include "flights_rare.h"
#include "flights_sky.h"
#include "flights_trip.h"

namespace espn {

// Taking turns, how long each look stays up: two crossings of the sky's
// plane, six turns of the radar's sweep.
constexpr uint32_t kFlLookTurnMs = 24000;

// The look for now: the owner's pick (kFlLookPicks, flights.h), or the one
// whose turn it is. ms is since the page came up, as FlScene's is. The trip
// takes a turn only when the plane's route is known.
inline FlLook fl_look_now(uint8_t pick, uint32_t ms, bool route) {
  if (pick >= 1 && pick < kFlLookPicks)
    return (FlLook) (pick - 1);
  return (FlLook) ((ms / kFlLookTurnMs) % (route ? 4 : 3));
}

inline void fl_draw_look(FlLook look, F1Frame &f, const FlScene &s) {
  if (s.sky == nullptr || s.card >= s.sky->n)
    return;
  if (s.rare != FlRare::NONE) {
    fl_rare(f, s);  // a rare plane's banner takes the place of any look
    return;
  }
  switch (look) {
    case FlLook::RADAR:
      fl_radar(f, s);
      break;
    case FlLook::SKY:
      fl_sky(f, s);
      break;
    case FlLook::BOARD:
      fl_board(f, s);
      break;
    case FlLook::TRIP:
      // A plane whose route isn't known gets the board's card
      if (s.route != nullptr)
        fl_trip_look(f, s);
      else
        fl_board(f, s);
      break;
  }
}

}  // namespace espn
