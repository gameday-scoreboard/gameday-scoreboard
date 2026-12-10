// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's looks, and the one call that draws whichever is up.
#pragma once

#include "flights_radar.h"
#include "flights_sky.h"

namespace espn {

// How long each look stays up before the next has its turn: two crossings of
// the sky's plane, six turns of the radar's sweep.
constexpr uint32_t kFlLookTurnMs = 24000;

// The look whose turn it is. ms is since the page came up, as FlScene's is.
inline FlLook fl_look_now(uint32_t ms) { return (FlLook) ((ms / kFlLookTurnMs) % 2); }

inline void fl_draw_look(FlLook look, F1Frame &f, const FlScene &s) {
  if (s.sky == nullptr || s.card >= s.sky->n)
    return;
  switch (look) {
    case FlLook::RADAR:
      fl_radar(f, s);
      break;
    case FlLook::SKY:
      fl_sky(f, s);
      break;
  }
}

}  // namespace espn
