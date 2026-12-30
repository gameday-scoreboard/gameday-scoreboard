// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's looks, and the one call that draws whichever is picked.
#pragma once

#include "flights_around.h"
#include "flights_board.h"
#include "flights_globe.h"
#include "flights_night.h"
#include "flights_radar.h"
#include "flights_rare.h"
#include "flights_ride.h"
#include "flights_scope.h"
#include "flights_sky.h"
#include "flights_tilt.h"
#include "flights_trip.h"

namespace espn {

// Taking turns, how long each look stays up: two crossings of the sky's
// plane, six turns of the radar's sweep.
constexpr uint32_t kFlLookTurnMs = 24000;
// The looks that take turns, in order. The globe needs the plane's route.
constexpr FlLook kFlTurns[] = {FlLook::SCOPE, FlLook::NEAREST, FlLook::TILT, FlLook::RIDE,
                               FlLook::NIGHT, FlLook::AROUND, FlLook::GLOBE};
constexpr uint8_t kFlTurnCount = sizeof(kFlTurns) / sizeof(kFlTurns[0]);

// The look for now: the owner's pick (kFlLookPicks, flights.h), or the one
// whose turn it is. ms is since the page came up, as FlScene's is.
inline FlLook fl_look_now(uint8_t pick, uint32_t ms, bool route) {
  if (pick >= 1 && pick < kFlLookPicks)
    return (FlLook) (pick - 1);
  return kFlTurns[(ms / kFlLookTurnMs) % (route ? kFlTurnCount : kFlTurnCount - 1)];
}

// Looks that move all the time, drawn more often than five times a second.
inline bool fl_look_moves(FlLook look) {
  return look == FlLook::RIDE || look == FlLook::NIGHT || look == FlLook::GLOBE || look == FlLook::AROUND;
}

// A look still drawn for one 128x64 screen only shows the first radar on the
// other sizes. Take a look out of here once it covers them.
inline bool fl_look_fits(FlLook look, const F1Frame &f) {
  switch (look) {
    case FlLook::SCOPE:
    case FlLook::NEAREST:
    case FlLook::RIDE:
    case FlLook::NIGHT:
    case FlLook::GLOBE:
    case FlLook::AROUND:
      return f.w == 128 && f.h == 64;
    default:
      return true;
  }
}

inline void fl_draw_look(FlLook look, F1Frame &f, const FlScene &s) {
  if (s.sky == nullptr || s.card >= s.sky->n)
    return;
  if (s.rare != FlRare::NONE) {
    fl_rare(f, s);  // a rare plane's banner takes the place of any look
    return;
  }
  if (!fl_look_fits(look, f) || (fl_look_moves(look) && flt::lit(f) == nullptr))
    look = FlLook::RADAR;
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
    case FlLook::SCOPE:
      flt::tidy(f, s);
      break;
    case FlLook::NEAREST:
      flt::list(f, s);
      break;
    case FlLook::TILT:
      flt::tilted(f, s);
      break;
    case FlLook::RIDE:
      flt::ride(f, s);
      break;
    case FlLook::NIGHT:
      flt::night(f, s);
      break;
    case FlLook::GLOBE:
      flt::globe(f, s, s.look_ms);
      break;
    case FlLook::AROUND:
      flt::around(f, s, s.look_ms % 22000);
      break;
  }
}

// The page's one call: the look for now, told how long it has been up.
inline FlLook fl_draw_turn(uint8_t pick, F1Frame &f, FlScene &s) {
  const FlLook look = fl_look_now(pick, s.ms, s.route != nullptr);
  s.look_ms = pick >= 1 && pick < kFlLookPicks ? s.ms : s.ms % kFlLookTurnMs;
  fl_draw_look(look, f, s);
  return look;
}

}  // namespace espn
