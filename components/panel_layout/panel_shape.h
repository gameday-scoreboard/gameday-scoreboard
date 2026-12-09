// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <cstddef>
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

// What a screen bigger than the card (two rows of two, or four in a row)
// shows: one big game, or the card with the other scores beside or under it.
constexpr uint8_t kBigGame = 0;    // one game across the whole screen
constexpr uint8_t kBigScores = 1;  // the card, with the other scores in the room left
constexpr uint8_t kBigCount = 2;

inline const char *big_word(uint8_t big) { return big == kBigScores ? "scores" : "game"; }

// -1 for a word this firmware doesn't have.
inline int big_parse(const char *word) {
  for (uint8_t b = 0; b < kBigCount; b++) {
    const char *w = big_word(b);
    size_t i = 0;
    while (w[i] != 0 && w[i] == word[i])
      i++;
    if (w[i] == 0 && word[i] == 0)
      return b;
  }
  return -1;
}

// A screen bigger than one 128x64 card: four modules in a row, or two rows.
inline bool bigger(int cols, int rows) { return rows >= 2 || cols >= 4; }

// One big game: the choice, on a screen with the room for it. Two rows have
// the logos over the scores, four modules in a row have a logo at each end.
inline bool big_game(int cols, int rows, uint8_t big) { return bigger(cols, rows) && big == kBigGame; }

}  // namespace panel_shape
