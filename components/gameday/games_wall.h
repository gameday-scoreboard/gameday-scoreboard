// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Color wall, a look for two or four games on one screen (games_board.h has
// Hot seat, the first): every game the same size, its two sides' colors
// meeting at a slanted seam with the scores beside it. Color and big numbers
// read from across a room. A score's show plays in the game's own place.
//
// Pure, as games_board.h is (tests/test_games_board.cpp).
#pragma once

#include "games_board.h"

// Built for size, as games_board.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

namespace detail {

// The two halves of a tile, `h` rows of it: brightest at the seam, darker
// behind the logos, with a faint weave.
inline void games_halves(GamesCanvas &c, const Spot &g, const GamesColors &col, int h, int slant) {
  const int m = c.w / 2;
  for (int y = 0; y < h; y++) {
    const int seam = m + (h / 2 - y) * slant / 16;
    for (int x = 0; x < c.w; x++) {
      const int i = x < seam ? 0 : 1, d = i == 0 ? seam - x : x - seam;
      int k = 256 - d * 150 / m;
      if (((x + y) & 7) == 0)
        k = k * 226 / 256;
      const int lit = games_lost(g, i) ? 84 : g.state == TileState::PRE ? 180 : 256;
      c.put(x, y, games_dim(col.side[i], k * lit / 256));
    }
  }
}

// A field on its side, `h` rows from y0: end zones in the sides' colors, the
// red zone, the line to gain and the ball
inline void games_strip(GamesCanvas &c, int y0, int h, const Spot &g, const GamesColors &col, uint32_t t) {
  constexpr int kEnd = 8;
  const int w = c.w - 2 * kEnd;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < c.w; x++) {
      const int yd = (x - kEnd) * 100 / w;
      uint32_t v = x < kEnd ? col.side[0] : x >= c.w - kEnd ? col.side[1] : yd / 10 % 2 != 0 ? 0x0B5A1E : 0x0E6E26;
      if (g.threat && x >= kEnd && x < c.w - kEnd && ((g.ball >= 80 && yd >= 80) || (g.ball >= 0 && g.ball <= 20 && yd < 20)))
        v = games_blink(t, 500) ? 0x9C1414 : 0x6A1010;
      c.put(x, y0 + y, v);
    }
  if (g.ball < 0)
    return;
  auto at = [&](int yard) { return kEnd + yard * (w - 1) / 100; };
  if (g.first >= 0)
    c.fill(at(g.first), y0, 1, h, 0xFFE000);
  games_ball(c, at(g.ball), y0 + h / 2);
}

inline void games_wall_scores(GamesCanvas &c, const Spot &g, int left, int right, int y, GamesNum n, GamesNum wide,
                              uint32_t t) {
  games_number(c, left, y, g.side[0].score, g.side[0].score > 99 ? wide : n, games_score_rgb(g, 0, t));
  games_number(c, right, y, g.side[1].score, g.side[1].score > 99 ? wide : n, games_score_rgb(g, 1, t));
}

// The two sides' letters beside their logos: one with no logo has them in its
// place already
inline void games_wall_names(GamesCanvas &c, const Spot &g, int left, int right, int y, GamesFont f, uint8_t style) {
  if (g.side[0].pic.px != nullptr)
    games_text(c, left, y, g.side[0].abbr, kGamesWhite, f, style);
  if (g.side[1].pic.px != nullptr)
    games_text(c, right, y, g.side[1].abbr, kGamesWhite, f, style);
}

// "Q4 2:07", "FINAL/OT"
inline void games_line(char *out, size_t n, const Spot &g) {
  const bool both = g.when[0] != '\0' && g.clock[0] != '\0';
  if (g.state == TileState::FINAL)
    snprintf(out, n, "%s%s%s", g.clock, both ? "/" : "", g.when);
  else
    snprintf(out, n, "%s%s%s", g.when, both ? " " : "", g.clock);
}

// Three small bases, the ones with a runner gold, and the outs under them
inline void games_bases(GamesCanvas &c, int cx, int y, const Spot &g) {
  static const int8_t kAt[3][2] = {{5, 5}, {0, 0}, {-5, 5}};
  static const uint8_t kOn[3] = {Baseball::FIRST, Baseball::SECOND, Baseball::THIRD};
  c.fill(cx - 9, y - 1, 19, 15, 0);
  for (int b = 0; b < 3; b++)
    for (int r = -3; r <= 3; r++)
      for (int k = -3; k <= 3; k++) {
        const int d = (r < 0 ? -r : r) + (k < 0 ? -k : k);
        if (d <= 3)
          c.put(cx + kAt[b][0] + k, y + 3 + kAt[b][1] + r, (g.bases & kOn[b]) != 0 ? kGamesGold : d == 3 ? 0x909090 : 0);
      }
  for (int o = 0; o < 3; o++)
    c.fill(cx - 5 + o * 4, y + 12, 2, 2, o < g.outs ? kGamesRed : 0x383838);
}

// 128x64: one game a card
inline void games_wall_card(GamesCanvas &c, const Spot &g, const GamesColors &col, uint32_t t) {
  const uint8_t big = GAMES_BOLD | GAMES_SHADOW;
  const bool live = g.state == TileState::LIVE, field = live && g.sport == Sport::FOOTBALL && g.ball >= 0;
  const int h = c.h - (field ? 9 : 0), m = c.w / 2;
  games_halves(c, g, col, c.h, 6);
  const int at[2] = {46, 88};
  const GamesNum num{12, 25, 4, 4, 1}, narrow{8, 25, 3, 4, 1};
  for (int i = 0; i < 2; i++) {
    const int score = g.side[i].score;
    games_logo(c, i == 0 ? -13 : c.w - 41, 0, g.side[i], 54, games_lost(g, i) ? 120 : 256,
               g.state == TileState::PRE ? GamesSpan{} : games_number_span(at[i], score, score > 99 ? narrow : num));
  }
  for (int y = 0; y < h - 16; y++) {
    const int x = m + (c.h / 2 - y) * 6 / 16;
    c.fill(x - 1, y, 3, 1, 0);
    c.put(x, y, kGamesWhite);
  }
  // A black keystone up from the bottom edge, for the clock
  const int top = g.state == TileState::PRE ? h - 30 : h - 16, half = g.state == TileState::PRE ? 34 : 30;
  for (int y = top; y < h; y++) {
    const int w = half + (y - top) * 3 / 4;
    c.fill(m - w, y, 2 * w + 1, 1, 0);
  }
  if (g.state == TileState::PRE) {
    games_wall_names(c, g, 45, 86, 12, GamesFont::F16, big);
    games_text(c, m, top + 3, g.when, kGamesSoft, GamesFont::F12);
    games_text(c, m, top + 14, g.clock, kGamesWhite, GamesFont::F16);
    return;
  }
  if (live && g.outs >= 0)
    games_bases(c, m, h - 32, g);  // under the scores: from 10 on the left one reaches its box
  games_wall_scores(c, g, at[0], at[1], field ? 7 : 10, num, narrow, t);
  char s[20];
  games_line(s, sizeof(s), g);
  games_text(c, m, h - 14, s, kGamesWhite, GamesFont::F12, GAMES_BOLD);
  if (live && g.poss >= 0)
    games_arrow(c, g.poss == 0 ? 30 : c.w - 31, h - 7, g.poss == 0 ? -1 : 1, 5, kGamesGold);
  if (field) {
    c.fill(0, h, c.w, 1, 0);
    games_strip(c, h + 1, 8, g, col, t);
  }
}

// 128x32: a bar across
inline void games_wall_bar(GamesCanvas &c, const Spot &g, const GamesColors &col, uint32_t t) {
  const int m = c.w / 2, half = 14;
  const bool live = g.state == TileState::LIVE, hot = live && g.threat;
  const GamesFont small = GamesFont::F8;
  games_halves(c, g, col, c.h, 5);
  games_logo(c, -5, -1, g.side[0], 33, games_lost(g, 0) ? 120 : 256);
  games_logo(c, c.w - 28, -1, g.side[1], 33, games_lost(g, 1) ? 120 : 256);
  for (int y = 0; y < c.h; y++)  // the clock's black band leans with the seam
    c.fill(m + (c.h / 2 - y) / 4 - half, y, 2 * half + 1, 1, hot ? (games_blink(t, 500) ? 0xB01010 : 0x7A0A0A) : 0);
  if (g.state == TileState::PRE) {
    games_wall_names(c, g, 38, c.w - 38, 10, GamesFont::F12, GAMES_BOLD | GAMES_SHADOW);
    games_text(c, m + 1, g.when[0] != '\0' ? 7 : 12, g.when, kGamesSoft, small);
    games_text(c, m, g.when[0] != '\0' ? 16 : 12, g.clock, kGamesWhite, small);
    return;
  }
  games_wall_scores(c, g, 37, c.w - 37, 6, {10, 19, 3, 3, 1}, {7, 19, 3, 3, 1}, t);
  if (!live) {
    games_text(c, m, g.when[0] != '\0' ? 7 : 12, g.clock, kGamesWhite, small);
    games_text(c, m, 16, g.when, kGamesSoft, small);
    return;
  }
  const bool note = g.note[0] != '\0';
  games_text(c, m + 2, g.when[0] == '\0' ? 0 : note ? 2 : 7, g.when, hot ? kGamesWhite : kGamesSoft, small, GAMES_BOLD);
  games_text(c, m, g.when[0] == '\0' && !note ? 12 : note ? 12 : 17, g.clock, kGamesWhite, small);
  if (note) {
    char s[8];  // "3&GOAL" is too wide for the band
    snprintf(s, sizeof(s), "%s", g.note);
    if (char *goal = strstr(s, "GOAL"))
      goal[1] = '\0';
    if (games_text_w(s, small) <= 2 * half)
      games_text(c, m - 1, 22, s, hot ? kGamesWhite : kGamesGold, small);
  }
  if (g.poss >= 0)
    c.fill(g.poss == 0 ? 26 : c.w - 48, c.h - 4, 22, 2, kGamesGold);
}

// 64x32: a quarter of a 128x64 panel
inline void games_wall_quarter(GamesCanvas &c, const Spot &g, const GamesColors &col, uint32_t t) {
  const int m = c.w / 2, h = c.h - 9;
  const bool live = g.state == TileState::LIVE, hot = live && g.threat;
  const GamesFont small = GamesFont::F8;
  games_halves(c, g, col, h, 8);
  if (g.side[0].pic.px == nullptr || g.side[1].pic.px == nullptr) {
    // No room for letters beside a score: over it
    const bool pre = g.state == TileState::PRE;
    games_text(c, 15, pre ? 8 : 1, g.side[0].abbr, kGamesWhite, small, GAMES_SHADOW);
    games_text(c, c.w - 16, pre ? 8 : 1, g.side[1].abbr, kGamesWhite, small, GAMES_SHADOW);
    if (!pre)
      games_wall_scores(c, g, 15, c.w - 16, 10, {7, 11, 2, 2, 1}, {6, 11, 2, 2, 1}, t);
  } else if (g.state == TileState::PRE) {
    games_logo(c, -9, -1, g.side[0], 26);
    games_logo(c, c.w - 17, -1, g.side[1], 26);
    games_wall_names(c, g, 21, c.w - 21, 8, small, GAMES_SHADOW);
  } else {
    games_logo(c, -9, -1, g.side[0], 26, games_lost(g, 0) ? 120 : 256);
    games_logo(c, c.w - 17, -1, g.side[1], 26, games_lost(g, 1) ? 120 : 256);
    games_wall_scores(c, g, 21, c.w - 21, 4, {7, 15, 2, 2, 1}, {5, 13, 1, 2, 1}, t);
  }
  c.fill(0, h, c.w, 9, hot ? (games_blink(t, 500) ? 0xB01010 : 0x7A0A0A) : 0);
  char s[20];
  games_line(s, sizeof(s), g);
  games_text(c, m, h + 1, s, live ? kGamesWhite : kGamesSoft, small);
  if (live && g.poss >= 0)
    games_arrow(c, g.poss == 0 ? 5 : c.w - 6, h + 4, g.poss == 0 ? -1 : 1, 4, kGamesGold);
}

inline void games_wall_tile(GamesCanvas c, const Spot &g, uint32_t t) {
  const GamesColors col = games_colors(g, 205);
  if (c.w < 100)
    games_wall_quarter(c, g, col, t);
  else if (c.h < 50)
    games_wall_bar(c, g, col, t);
  else
    games_wall_card(c, g, col, t);
  games_takeover(c, g);
}

}  // namespace detail

// The screen split evenly, a black line between games: `paint` draws each.
template<class Paint> inline void games_grid(GamesCanvas &c, const GamesIn &in, Paint paint) {
  c.fill(0, 0, c.w, c.h, 0);
  // Side by side first on the 256x64 strip, one over the other elsewhere
  const int cols = c.w >= 256 || (in.n > 2 && c.h < 128) ? 2 : 1;
  const int rows = in.n > 2 ? 4 / cols : 2 / cols;
  const int w = c.w / cols, h = c.h / rows;
  for (int i = 0; i < in.n; i++) {
    const int x = i % cols, y = i / cols;
    paint(c.tile(x * w, y * h, w - (x + 1 < cols ? 1 : 0), h - (y + 1 < rows ? 1 : 0)), in.spot[in.order[i]], in.t);
  }
}

inline void games_wall_draw(GamesCanvas &c, const GamesIn &in) { games_grid(c, in, detail::games_wall_tile); }

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
