// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <cstdint>

// The screen shapes the firmware drives, counted in 64x64 modules (a 128x64
// panel is two of them): one, two side by side, four side by side, or two
// rows of two. No ESPHome includes, so the host tests build it too.
namespace panel_shape {

struct Shape {
  uint8_t cols;
  uint8_t rows;
};

constexpr Shape kShapes[] = {{1, 1}, {2, 1}, {4, 1}, {2, 2}};

// A shape from the list that also fits the build's limits.
inline bool shape_ok(int cols, int rows, int max_cols, int max_rows) {
  if (cols > max_cols || rows > max_rows)
    return false;
  for (const Shape &s : kShapes) {
    if (s.cols == cols && s.rows == rows)
      return true;
  }
  return false;
}

}  // namespace panel_shape
