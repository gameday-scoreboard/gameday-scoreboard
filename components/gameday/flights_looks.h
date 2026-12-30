// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's looks, and the one call that draws whichever is picked.
#pragma once

#include "flights_around.h"
#include "flights_board.h"
#include "flights_empty.h"
#include "flights_globe.h"
#include "flights_night.h"
#include "flights_radar.h"
#include "flights_rare.h"
#include "flights_ride.h"
#include "flights_scope.h"
#include "flights_tilt.h"
#include "flights_trip.h"

namespace espn {

// Taking turns, how long each look stays up: two crossings of the sky's
// plane, six turns of the radar's sweep.
constexpr uint32_t kFlLookTurnMs = 24000;
// The order the picked looks take turns in.
constexpr FlLook kFlTurns[] = {FlLook::SCOPE, FlLook::TILT, FlLook::BOARD, FlLook::RIDE,
                               FlLook::NIGHT, FlLook::AROUND, FlLook::TRIP, FlLook::GLOBE};
static_assert(sizeof(kFlTurns) / sizeof(kFlTurns[0]) == kFlLooks, "every look needs its turn");
// Looks about the plane's route, which sit out their turn while it isn't known.
constexpr uint8_t kFlRouteLooks = fl_look_bit(FlLook::TRIP) | fl_look_bit(FlLook::GLOBE);

// The picked looks that take turns now: the route's need the plane's route and
// the night map the area map. With none left, the picks stay as they are.
inline uint8_t fl_looks_live(uint8_t looks, bool route, bool map) {
  if (looks == 0)
    looks = kFlAllLooks;
  uint8_t out = route ? 0 : kFlRouteLooks;
  if (!map)
    out |= fl_look_bit(FlLook::NIGHT);
  const uint8_t rest = (uint8_t) (looks & ~out);
  return rest == 0 ? looks : rest;
}

// The look whose turn it is. looks: the owner's picks (fl_looks_from). ms is
// since the page came up, as FlScene's is.
inline FlLook fl_look_now(uint8_t looks, uint32_t ms, bool route, bool map) {
  const uint8_t live = fl_looks_live(looks, route, map);
  uint8_t n = 0;
  for (FlLook l : kFlTurns)
    n += (live & fl_look_bit(l)) != 0;
  uint8_t turn = (uint8_t) ((ms / kFlLookTurnMs) % n);
  for (FlLook l : kFlTurns)
    if ((live & fl_look_bit(l)) != 0 && turn-- == 0)
      return l;
  return FlLook::SCOPE;
}

// Looks that move all the time, drawn more often than five times a second.
inline bool fl_look_moves(FlLook look) {
  return look == FlLook::RIDE || look == FlLook::NIGHT || look == FlLook::GLOBE || look == FlLook::AROUND;
}

// A look still drawn for one 128x64 screen only shows the first radar on the
// other sizes. Take a look out of here once it covers them.
inline bool fl_look_fits(FlLook look, const F1Frame &f) {
  switch (look) {
    case FlLook::GLOBE:
    case FlLook::AROUND:
      return f.w == 128 && f.h == 64;
    default:
      return true;
  }
}

// Looks that show the planes farther out themselves when the sky is quiet
// (FlScene::quiet). The others leave it to fl_quiet's radar. Add a look here
// once it says the sky is quiet.
inline bool fl_look_quiet(FlLook look) {
  return look == FlLook::SCOPE || look == FlLook::TILT || look == FlLook::RIDE;
}

inline void fl_draw_look(FlLook look, F1Frame &f, const FlScene &s) {
  if (s.sky == nullptr || s.card >= s.sky->n)
    return;
  if (s.rare != FlRare::NONE) {
    fl_rare(f, s);  // a rare plane's banner takes the place of any look
    return;
  }
  if (s.quiet && !(fl_look_quiet(look) && fl_look_fits(look, f))) {
    fl_quiet(f, s, s.radius);
    return;
  }
  if (!fl_look_fits(look, f) || (fl_look_moves(look) && flt::lit(f) == nullptr)) {
    fl_radar(f, s);
    return;
  }
  switch (look) {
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
      if (s.side == 0)
        flt::tidy(f, s);
      else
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
    case FlLook::COUNT:
      break;
  }
}

// The page's one call: the look for now, told how long it has been up.
inline FlLook fl_draw_turn(uint8_t looks, F1Frame &f, FlScene &s) {
  const bool route = s.route != nullptr, map = s.map != nullptr;
  const FlLook look = fl_look_now(looks, s.ms, route, map);
  // One look alone never starts over
  s.look_ms = fl_looks_live(looks, route, map) == fl_look_bit(look) ? s.ms : s.ms % kFlLookTurnMs;
  fl_draw_look(look, f, s);
  return look;
}

}  // namespace espn
