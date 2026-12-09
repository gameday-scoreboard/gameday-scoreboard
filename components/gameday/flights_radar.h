// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's radar look: a scope around home with every plane where it is.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "flights_scene.h"

namespace espn {

inline void fl_radar(F1Frame &f, const FlScene &s) {
  fl_frame_clear(f);
  f1_text(f, 0, 0, plane_label(s.sky->p[s.card]), kFlWhite, F1Font::F8);
}

}  // namespace espn
