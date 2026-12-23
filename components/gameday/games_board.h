// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Two or four games on one screen (firmware/pages/games.yaml), drawn into the
// page's canvas from what each spot says (games_view.h).
//
// Hot seat: the game to watch gets the big area, with its logos, its score
// and its field under floodlights in the two teams' colors, and the others
// get a row each. When another game scores, the two trade places in one
// sweep. On 256x64 the big game is on the left and the rows on the right, on
// 128x128 and 128x64 they are underneath. On the two bigger screens two games
// are both big.
//
// More than two games on 128x64 are a line each, whatever the look: a quarter
// of that screen was too small for logos and a field.
//
// Pure, with no ESPHome includes, so the host tests draw frames
// (tests/test_games_board.cpp).
#pragma once

#include <array>

#include "games_ground.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// How long a score has its spot to itself, a row's a little less, and how
// long the new score then blinks gold.
constexpr uint32_t kGamesShowMs = 3600, kGamesRowShowMs = 2600, kGamesBlinkMs = 9000;
// The sweep when two games trade places
constexpr uint32_t kGamesSweepMs = 450;

struct GamesIn {
  const Spot *spot{nullptr};  // kTilesMax of them
  uint8_t n{0};               // spots on the screen
  // Which spot each place on the screen shows, the big one first, and which
  // it showed before the last trade.
  std::array<uint8_t, kTilesMax> order{0, 1, 2, 3};
  std::array<uint8_t, kTilesMax> was{0, 1, 2, 3};
  uint32_t traded_ms{UINT32_MAX};  // since that trade
  uint32_t t{0};                   // for what blinks and moves
};

// Two games are drawn the same size, so neither needs the big place.
inline bool games_both_big(int w, int h) { return w >= 256 || h >= 128; }

// These many games get a line each, in every look.
inline bool games_as_lines(int w, int h, int n) { return n > 2 && !games_both_big(w, h); }

namespace detail {

inline bool games_lost(const Spot &g, int i) {
  return g.state == TileState::FINAL && g.side[i].score < g.side[1 - i].score;
}
inline uint32_t games_score_rgb(const Spot &g, int i, uint32_t t) {
  if (games_lost(g, i))
    return kGamesGrey;
  return g.hit == i && g.hit_ms < kGamesBlinkMs && games_blink(t, 250) ? kGamesGold : kGamesWhite;
}

// The scoring side's color, in slanted stripes that drift, sweeping in from
// its own edge and out again after `out_ms` (0: it stays).
inline void games_flood(GamesCanvas &c, const Spot &g, uint32_t rgb, int in_ms, int out_ms) {
  const int ms = (int) g.hit_ms, reach = c.w + c.h;
  const int in = ms * reach / in_ms, out = out_ms != 0 && ms > out_ms ? (ms - out_ms) * reach / in_ms : 0;
  for (int y = 0; y < c.h; y++)
    for (int x = 0; x < c.w; x++) {
      const int d = (g.hit == 0 ? x : c.w - 1 - x) + (c.h - y) / 2;
      if (d >= in || d < out)
        continue;
      const bool edge = in - d < 4 || (out > 0 && d - out < 4);
      c.put(x, y, edge ? kGamesWhite : games_dim(rgb, (x + y + ms / 25) / 7 % 2 != 0 ? 256 : 205));
    }
}

// The scoring side takes a whole tile: its logo, the word and the new score.
inline void games_takeover(GamesCanvas &c, const Spot &g) {
  if (g.hit < 0 || g.word[0] == '\0' || g.hit_ms > kGamesShowMs)
    return;
  const SpotSide &s = g.side[g.hit];
  const bool left = g.hit == 0;
  games_flood(c, g, games_lift(s.rgb, s.alt, 235), 420, 3000);
  if (g.hit_ms < 350 || g.hit_ms > 3100)
    return;
  const uint8_t big = GAMES_BOLD | GAMES_SHADOW;
  const bool tall = c.h >= 60;
  const int logo = tall ? 56 : c.h >= 40 ? 40 : 32, off = tall ? 2 : 0;
  games_logo(c, left ? -off : c.w - logo + off, (c.h - logo) / 2, s, logo);
  const int cx = left ? (c.w + logo) / 2 : (c.w - logo) / 2;
  if (tall) {
    games_text(c, cx, 10, g.word, kGamesWhite, strlen(g.word) > 8 ? GamesFont::F12 : GamesFont::F16, big);
    games_number(c, cx, 28, s.score, {16, 26, 4, 4, 2}, kGamesGold);
  } else {
    const int top = (c.h - 28) / 2;
    games_text(c, cx, top, g.word, kGamesWhite, GamesFont::F12, big);
    games_number(c, cx, top + 13, s.score, {9, 14, 3, 2, 2}, kGamesGold);
  }
}

// ---- Hot seat --------------------------------------------------------------

inline void games_hero(GamesCanvas c, const Spot &g, uint32_t t) {
  const GamesColors col = games_colors(g, 215);
  const int m = c.w / 2;
  const bool low = c.h < 50;
  const int ground = c.h - (low ? 12 : 22);
  // Floodlit sky in the two colors, the crowd, and the field
  for (int y = 0; y < ground; y++)
    for (int x = 0; x < c.w; x++) {
      const int i = x < m ? 0 : 1, from = x < m ? m - x : x - m;
      int k = (40 + 170 * from / m) * (ground - y / 2) / ground;
      if (((x < m ? x : c.w - 1 - x) * 3 + y * 2) % 46 < 9)
        k += 26;  // a beam
      c.put(x, y, games_dim(col.side[i], games_lost(g, i) ? k / 2 : k));
    }
  games_crowd(c, ground - 4, ground + 1, col, t);
  games_ground(c, ground, c.h - 1, g, col, t, 14);

  const int logo = low ? 38 : 50, off = low ? 2 : 8, ly = low ? -3 : -4;
  games_logo(c, -off, ly, g.side[0], logo, games_lost(g, 0) ? 130 : 256);
  games_logo(c, c.w - logo + off, ly, g.side[1], logo, games_lost(g, 1) ? 130 : 256);
  const GamesFont small = GamesFont::F8;
  if (g.state == TileState::PRE) {
    // When it starts, in place of a score
    const GamesFont f = GamesFont::F16;
    const int w = games_text_w(g.clock, f) + 6, y = low ? 11 : 13;
    c.fill(m - w / 2, 2, w, y + 15, 0);
    games_text(c, m, 3, g.when, kGamesSoft, small, GAMES_BOLD);
    games_text(c, m, y, g.clock, kGamesWhite, f);
    return;
  }
  const GamesNum num = low ? GamesNum{10, 18, 4, 3, 1} : GamesNum{11, 23, 4, 3, 1};
  games_number(c, m - 14, 2, g.side[0].score, num, games_score_rgb(g, 0, t));
  games_number(c, m + 15, 2, g.side[1].score, num, games_score_rgb(g, 1, t));
  char s[20];
  snprintf(s, sizeof(s), "%s%s%s", g.when, g.when[0] != '\0' && g.clock[0] != '\0' ? " " : "", g.clock);
  if (g.state == TileState::FINAL)
    snprintf(s, sizeof(s), "%s%s%s", g.clock, g.when[0] != '\0' ? "/" : "", g.when);
  int w = games_text_w(s, small, GAMES_BOLD) + 6, y = num.h + (low ? 3 : 4);
  c.fill(m - w / 2, y, w, 9, 0);
  games_text(c, m, y + 1, s, kGamesWhite, small, GAMES_BOLD);
  if (!low && g.state == TileState::LIVE) {
    if (g.poss >= 0 && g.sport != Sport::FOOTBALL)  // football's ball is on the field
      games_arrow(c, m + (g.poss == 0 ? -1 : 1) * (w / 2 + 3), y + 4, g.poss == 0 ? -1 : 1, 4, kGamesGold);
    if (g.note[0] != '\0') {
      w = games_text_w(g.note, small) + 6;
      c.fill(m - w / 2, y + 9, w, 8, g.threat ? kGamesRed : 0x181818);
      games_text(c, m, y + 9, g.note, g.threat ? kGamesWhite : kGamesGold, small);
    }
  }
  games_takeover(c, g);
}

// A row 21 tall, its last line black: the two sides' colors running in from
// the ends to the clock in the middle.
inline void games_row_wide(GamesCanvas &c, const Spot &g, uint32_t t) {
  const GamesColors col = games_colors(g, 190);
  const int m = c.w / 2, half = 17, h = c.h - 1;
  const uint8_t over = GAMES_SHADOW;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < c.w; x++) {
      const int i = x < m ? 0 : 1, d = x < m ? m - x : x - m, lean = x - m - (h / 2 - y) / 3;
      const int lit = games_lost(g, i) ? 80 : g.state == TileState::PRE ? 170 : 256;
      if (lean > half || lean < -half)
        c.put(x, y, games_dim(col.side[i], (256 - (d - half) * 170 / (m - half)) * lit / 256));
    }
  games_logo(c, -2, -3, g.side[0], 26, games_lost(g, 0) ? 110 : 256);
  games_logo(c, c.w - 24, -3, g.side[1], 26, games_lost(g, 1) ? 110 : 256);
  const GamesFont small = GamesFont::F8;
  if (g.state == TileState::PRE) {
    if (g.side[0].pic.px != nullptr)
      games_text(c, 34, 4, g.side[0].abbr, kGamesWhite, GamesFont::F12, over);
    if (g.side[1].pic.px != nullptr)
      games_text(c, c.w - 34, 4, g.side[1].abbr, kGamesWhite, GamesFont::F12, over);
  } else {
    games_number(c, 35, 3, g.side[0].score, {8, 14, 3, 2, 2}, games_score_rgb(g, 0, t));
    games_number(c, c.w - 35, 3, g.side[1].score, {8, 14, 3, 2, 2}, games_score_rgb(g, 1, t));
  }
  if (g.state == TileState::FINAL) {
    games_text(c, m, g.when[0] != '\0' ? 1 : 6, g.clock, kGamesWhite, small);
    games_text(c, m, 10, g.when, kGamesSoft, small);
  } else {
    const uint8_t style = g.state == TileState::LIVE ? GAMES_BOLD : GAMES_PLAIN;
    games_text(c, m, 1, g.when, kGamesSoft, small, style);
    games_text(c, m, g.when[0] != '\0' ? 10 : 6, g.clock, kGamesWhite, small);
    // Who has the ball or is at bat, beside the quarter where there's room:
    // red in the red zone, or with a runner in scoring position
    const int at = games_text_w(g.when, small, style) / 2 + 3;
    if (g.state == TileState::LIVE && g.poss >= 0 && g.when[0] != '\0' && at + 4 <= half)
      games_arrow(c, m + (g.poss == 0 ? -at : at), 5, g.poss == 0 ? -1 : 1, 4, g.threat ? kGamesNear : kGamesGold);
  }
}

inline void games_row(GamesCanvas c, const Spot &g, uint32_t t) {
  c.fill(0, 0, c.w, c.h, 0);
  GamesCanvas u = c.tile(0, 0, c.w, c.h - 1);
  if (g.hit < 0 || g.word[0] == '\0' || g.hit_ms >= kGamesRowShowMs) {
    games_row_wide(c, g, t);
    return;
  }
  // The scoring side takes its row
  const SpotSide &s = g.side[g.hit];
  games_flood(u, g, games_lift(s.rgb, s.alt, 235), 350, 0);
  if (g.hit_ms <= 300)
    return;
  const uint8_t big = GAMES_BOLD | GAMES_SHADOW;
  games_logo(u, g.hit == 0 ? 0 : c.w - 24, -2, s, 24);
  games_text(u, c.w / 2 + (g.hit == 0 ? 11 : -11), 4, g.word, kGamesWhite, GamesFont::F12, big);
}

// A line 15 tall: each side's letters on its color at its end, the scores
// inside them, and the quarter over the clock in the middle, with who has the
// ball or is at bat beside it.
inline void games_line_one(GamesCanvas c, const Spot &g, uint32_t t) {
  const GamesColors col = games_colors(g, 205);
  const int m = c.w / 2, block = 27, at[2] = {38, c.w - 39};
  const GamesFont small = GamesFont::F8;
  const bool live = g.state == TileState::LIVE;
  if (g.hit >= 0 && g.word[0] != '\0' && g.hit_ms < kGamesRowShowMs) {
    // The scoring side takes its line
    const SpotSide &s = g.side[g.hit];
    games_flood(c, g, games_lift(s.rgb, s.alt, 235), 350, 0);
    if (g.hit_ms <= 300)
      return;
    char said[20];
    snprintf(said, sizeof(said), "%.4s %s", s.abbr, g.word);
    games_text(c, m, 2, said, kGamesWhite, GamesFont::F12, GAMES_BOLD | GAMES_SHADOW);
    return;
  }
  for (int i = 0; i < 2; i++) {
    const uint32_t back = games_dim(col.side[i], games_lost(g, i) ? 120 : 256);
    char abbr[5];  // four letters fit
    snprintf(abbr, sizeof(abbr), "%.4s", g.side[i].abbr);
    c.fill(i == 0 ? 0 : c.w - block, 0, block, c.h, back);
    games_text(c, i == 0 ? block / 2 : c.w - 1 - block / 2, 2, abbr, games_dark_ink(back) ? 0 : kGamesWhite, GamesFont::F12);
    if (g.state != TileState::PRE)
      games_number(c, at[i], 1, g.side[i].score, {8, 13, 2, 2, 0}, games_score_rgb(g, i, t), false);
  }
  char clock[sizeof(g.clock)];
  snprintf(clock, sizeof(clock), "%s", g.clock);
  if (char *more = strchr(clock, '+'))  // "90'+12'" is too wide
    more[1] = '\0';
  const uint32_t lit = live && g.threat ? kGamesNear : live ? kGamesGold : kGamesSoft;
  if (g.state == TileState::FINAL) {
    games_text(c, m, g.when[0] != '\0' ? 0 : 4, clock, kGamesSoft, small);
    games_text(c, m, 8, g.when, kGamesSoft, small);
    return;
  }
  games_text(c, m, 0, g.when, lit, small);
  games_text(c, m, g.when[0] != '\0' ? 8 : 4, clock, kGamesWhite, small);
  if (live && g.poss >= 0) {
    const int off = games_text_w(g.when[0] != '\0' ? g.when : clock, small) / 2 + 3;
    games_arrow(c, m + (g.poss == 0 ? -off : off), g.when[0] != '\0' ? 3 : 7, g.poss == 0 ? -1 : 1, 4, lit);
  }
}

inline void games_lines(GamesCanvas &c, const GamesIn &in) {
  c.fill(0, 0, c.w, c.h, 0);
  const int top = (c.h - in.n * 16) / 2;
  for (int i = 0; i < in.n; i++)
    games_line_one(c.tile(0, top + i * 16, c.w, 15), in.spot[in.order[i]], in.t);
}

// The n places on the screen, the big one first
inline void games_hot_seat(GamesCanvas &c, const GamesIn &in, const std::array<uint8_t, kTilesMax> &order) {
  auto spot = [&](int place) -> const Spot & { return in.spot[order[place]]; };
  c.fill(0, 0, c.w, c.h, 0);
  if (in.n == 0)
    return;
  const int rows = in.n - 1;
  if (in.n <= 2 && games_both_big(c.w, c.h)) {
    const bool strip = c.w >= 256;
    games_hero(c.tile(0, 0, strip ? 127 : 128, strip ? 64 : 63), spot(0), in.t);
    if (in.n == 2)
      games_hero(strip ? c.tile(128, 0, 128, 64) : c.tile(0, 65, 128, 63), spot(1), in.t);
  } else if (c.w >= 256) {
    const int x = 129;
    games_hero(c.tile(0, 0, 127, 64), spot(0), in.t);
    for (int i = 0; i < rows; i++)
      games_row(c.tile(x, i * 21 + (rows < 3 ? 11 : i == 2 ? 1 : 0), c.w - x, 21), spot(i + 1), in.t);
  } else if (c.h >= 128) {
    games_hero(c.tile(0, 0, 128, 64), spot(0), in.t);
    for (int i = 0; i < rows; i++)
      games_row(c.tile(0, 65 + i * 21, 128, 21), spot(i + 1), in.t);
  } else {
    games_hero(c.tile(0, 0, 128, 42), spot(0), in.t);
    if (rows > 0)
      games_row(c.tile(0, 43, 128, 21), spot(1), in.t);
  }
}

}  // namespace detail

// One frame. While two games trade places the board as it was is painted
// first and the new one over it, as far as the sweep has come.
inline void games_board_draw(GamesCanvas &c, const GamesIn &in) {
  if (games_as_lines(c.w, c.h, in.n)) {
    detail::games_lines(c, in);
    return;
  }
  if (in.traded_ms >= kGamesSweepMs) {
    detail::games_hot_seat(c, in, in.order);
    return;
  }
  detail::games_hot_seat(c, in, in.was);
  // x - y runs from -h at the bottom left to w at the top right
  const int edge = (int) in.traded_ms * (c.w + c.h) / (int) kGamesSweepMs - c.h;
  GamesCanvas over = c;
  over.sweep = edge;
  detail::games_hot_seat(over, in, in.order);
  for (int y = 0; y < c.h; y++)
    for (int x = edge + y - 5; x < edge + y; x++)
      c.put(x, y, 0xFFFFFF);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
