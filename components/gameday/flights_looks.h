// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's looks, and the one call that draws whichever is picked.
#pragma once

#include "flights_board.h"
#include "flights_radar.h"
#include "flights_sky.h"

namespace espn {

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
    case FlLook::BOARD:
      fl_board(f, s);
      break;
  }
}

}  // namespace espn
