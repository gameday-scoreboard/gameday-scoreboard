// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The shape a racing series' tracks come in (race_tracks.h).
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>

#include "racing_page.h"

#if RACING_BOARDS()

namespace espn {

struct RaceTrack {
  const char *word;         // in the race's name on the board
  const uint8_t (*pt)[2];   // the outline, as F1Outline's
  uint8_t n;
  bool road;                // a road or street course, not an oval
};

}  // namespace espn

#endif  // RACING_BOARDS()
