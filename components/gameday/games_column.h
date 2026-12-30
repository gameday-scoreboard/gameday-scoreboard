// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The third module of three in a row (192x64) while two or four games are up:
// the 128x64 picture stays on the left, and this column has what the one game
// board has there (gd_more_draw in firmware/pages/gameday-live.yaml), the next
// two games or the time and date.
//
// Pure, as games_board.h is (tests/test_games_board.cpp).
#pragma once

#include "games_canvas.h"
#include "other_scores.h"

// Built for size, as games_board.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr int kGamesColumnW = 64;
constexpr size_t kGamesColumnRows = 2;  // three lines each: away, home, status

// Only three in a row: the wider and taller screens use all of theirs.
inline bool games_column(int w, int h) { return w == 128 + kGamesColumnW && h == 64; }

namespace detail {

// Text in the font's own cells, as the one game board's labels set it
inline void games_cells(GamesCanvas &c, int x, int y, const char *s, uint32_t rgb, GamesFont f) {
  const int cell = f == GamesFont::F8 ? 5 : f == GamesFont::F12 ? 6 : 8;
  for (; *s != '\0'; s++, x += cell)
    games_letter(c, *s == ':' ? x + 1 : x, y, *s, rgb, f, false);  // games_letter pulls a colon in by one
}

}  // namespace detail

// c is the column alone. clock null: the time isn't known yet.
inline void games_column_draw(GamesCanvas c, const OtherView &v, const OtherClock *clock) {
  constexpr int kLeft = 3;  // the games' colors run to the column's edge
  c.fill(0, 0, c.w, c.h, 0);
  if (v.n == 0) {
    if (clock == nullptr)
      return;
    const int tw = (int) strlen(clock->time) * 8, x = (c.w - (tw + 4 + 16)) / 2;
    detail::games_cells(c, x, 9, clock->time, 0xFFFFFF, GamesFont::F16);
    detail::games_cells(c, x + tw + 4, 9, clock->ampm, 0xC0C0C0, GamesFont::F16);
    // The day, and the date under it (other_clock's narrow form)
    const char *from = clock->date;
    for (int y = 31; from != nullptr; y += 12) {
      const char *end = strchr(from, '\n');
      char line[sizeof(clock->date)];
      snprintf(line, sizeof(line), "%.*s", end != nullptr ? (int) (end - from) : (int) strlen(from), from);
      detail::games_cells(c, (c.w - (int) strlen(line) * 6) / 2, y, line, 0xA0A0A0, GamesFont::F12);
      from = end != nullptr ? end + 1 : nullptr;
    }
    return;
  }
  for (size_t i = 0; i < v.n && i < kGamesColumnRows; i++) {
    const OtherRow &r = v.rows[i];
    const int y = 2 + 32 * (int) i;
    detail::games_cells(c, kLeft, y, r.away, r.away_rgb, GamesFont::F8);
    detail::games_cells(c, kLeft, y + 10, r.home, r.home_rgb, GamesFont::F8);
    detail::games_cells(c, kLeft, y + 20, r.status, r.status_rgb, GamesFont::F8);
  }
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
