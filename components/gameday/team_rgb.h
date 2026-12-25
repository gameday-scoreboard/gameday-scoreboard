// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A team's color looked up by its ESPN id, for a team known only from a
// schedule, which carries no colors. Pure, so the host tests compile it.
#pragma once

#include <cstddef>
#include <cstdint>

#include "team_colors.h"

namespace espn {

// ESPN's primary color for a team in teams.h, white if it has none.
inline uint32_t team_rgb(League league, uint32_t espn_id) {
  for (size_t i = 0; i < kTeamColorCount; i++)
    if (kTeamColors[i].league == league && kTeamColors[i].espn_id == espn_id)
      return kTeamColors[i].rgb;
  return 0xFFFFFF;
}

}  // namespace espn
