// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The name of a sport row in Playing: playlists.h's, and lacrosse's.
#pragma once

#include "playlists.h"

namespace espn {

// row is 1 + its Sport, from 1 to kSportCount.
inline const char *sport_row_name(uint8_t row) {
#if SPORT_LACROSSE()
  if (row == 1 + (uint8_t) Sport::LACROSSE)
    return "All lacrosse";
#endif
  return kSportRowNames[row - 1];
}

}  // namespace espn
