// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// One big game (panel_shape.h kBigGame) on a 256x64 or 128x128 screen has
// its team names at the two ends of the clock's row, so the 128x64 card's
// records have no place there. Before the start and after the end the clock
// row would stand empty in the middle of the board: it says the start
// ("7:20 PM", "Sat 7:20P") or how the game ended ("Final", "Final/OT"), in
// the forms the other scores list uses, ten characters at most, 60 px in the
// row's 6 px letters, which the 64 px between the names holds.
//
// No ESPHome includes, so the host tests compile it directly
// (tests/test_other_scores.cpp). Nothing here allocates.
#pragma once

#include <cstddef>
#include <ctime>

#include "espn_parse.h"
#include "other_scores.h"

namespace espn {

// Empty while the game is on (the clock has the row) or with no game.
// kick is the start in the panel's time zone; a game with no time yet is
// "TBD" or "Sat TBD".
inline void big_board_word(char *out, size_t n, const GameSnapshot &g, const struct tm &kick,
                           const struct tm &now) {
  if (n == 0)
    return;
  out[0] = '\0';
  if (!g.valid)
    return;
  if (g.state == GameState::PRE) {
    if (g.kickoff_epoch > 0)
      other_start_text(out, n, kick, now, g.time_tbd);
    return;
  }
  if (g.state == GameState::POST)
    other_live_status(out, n, g.short_detail.empty() ? "Final" : g.short_detail.c_str());
}

}  // namespace espn
