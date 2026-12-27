// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Two or four games on one screen (firmware/pages/games.yaml), drawn into the
// page's canvas from what each spot says (games_view.h).
//
// Hot seat: the game to watch gets the big area, with its logos, its score
// and its field under floodlights in the two teams' colors, and the others
// get a row each. When another game scores, the two trade places in one
// sweep. On 256x64 and 128x64 the big game is on the left and the rows on the
// right (two games on 128x64: the row underneath), on 128x128 the rows are
// underneath. On those two bigger screens two games are both big.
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

namespace detail {

// Dimmed on a final: the side with fewer points, or the one that lost on
// penalties, whose goals are level (or more, in a second leg).
inline bool games_lost(const Spot &g, int i) {
  if (g.state != TileState::FINAL)
    return false;
  return g.pens >= 0 ? g.pens != i : g.side[i].score < g.side[1 - i].score;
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
  if (c.w >= 120) {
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
    return;
  }
  const int logo = c.h >= 60 ? 36 : 22;
  games_text(c, c.w / 2, c.h >= 60 ? 6 : 1, g.word, kGamesWhite, GamesFont::F8, big);
  games_logo(c, 2, c.h - logo - (c.h >= 60 ? 4 : 0), s, logo);
  if (c.h >= 60)
    games_number(c, 57, c.h - 34, s.score, {13, 24, 3, 3, 2}, kGamesGold);
  else
    games_number(c, 43, c.h - 19, s.score, {11, 17, 3, 3, 2}, kGamesGold);
}

// ---- Hot seat --------------------------------------------------------------

inline void games_hero(GamesCanvas c, const Spot &g, uint32_t t) {
  const GamesColors col = games_colors(g, 215);
  const int m = c.w / 2;
  const bool wide = c.w >= 120, low = c.h < 50;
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
  games_ground(c, ground, c.h - 1, g, col, t, wide ? 14 : 8);

  const int logo = low ? 38 : wide ? 50 : 32, off = low ? 2 : wide ? 8 : 7, ly = low ? -3 : wide ? -4 : 2;
  // The score, or when it starts in place of one, which letters without a logo
  // keep clear of: in the small place they go under the clock.
  const GamesNum num = low ? GamesNum{10, 18, 4, 3, 1} : wide ? GamesNum{11, 23, 4, 3, 1} : GamesNum{8, 18, 3, 3, 1};
  const int at[2] = {m - (wide ? 14 : 11), m + (wide ? 15 : 12)};
  const GamesFont start = wide ? GamesFont::F16 : GamesFont::F12;
  const int start_w = games_text_w(g.clock, start) + 6;
  for (int i = 0; i < 2; i++) {
    const GamesSpan keep = g.state == TileState::PRE ? GamesSpan{m - start_w / 2, m - start_w / 2 + start_w - 1}
                                                     : games_number_span(at[i], g.side[i].score, num);
    games_logo(c, i == 0 ? -off : c.w - logo + off, ly, g.side[i], logo, games_lost(g, i) ? 130 : 256, keep,
               wide ? -1 : 32);
  }
  const GamesFont small = GamesFont::F8;
  if (g.state == TileState::PRE) {
    // When it starts, in place of a score
    const int y = low ? 11 : 13;
    c.fill(m - start_w / 2, 2, start_w, y + (wide ? 15 : 11), 0);
    games_text(c, m, 3, g.when, kGamesSoft, small, GAMES_BOLD);
    games_text(c, m, y, g.clock, kGamesWhite, start);
    return;
  }
  for (int i = 0; i < 2; i++)
    games_number(c, at[i], 2, g.side[i].score, num, games_score_rgb(g, i, t));
  char s[20];
  snprintf(s, sizeof(s), "%s%s%s", g.when, g.when[0] != '\0' && g.clock[0] != '\0' ? " " : "", g.clock);
  if (g.state == TileState::FINAL)
    snprintf(s, sizeof(s), "%s%s%s", g.clock, g.when[0] != '\0' ? "/" : "", g.when);
  const uint8_t style = wide ? GAMES_BOLD : GAMES_PLAIN;
  int w = games_text_w(s, small, style) + 6, y = num.h + (low ? 3 : 4);
  c.fill(m - w / 2, y, w, 9, 0);
  games_text(c, m, y + 1, s, kGamesWhite, small, style);
  if (!low && g.state == TileState::LIVE) {
    if (g.poss >= 0 && g.sport != Sport::FOOTBALL)  // football's ball is on the field
      games_arrow(c, m + (g.poss == 0 ? -1 : 1) * (w / 2 + 3), y + 4, g.poss == 0 ? -1 : 1, 4, kGamesGold);
    if (g.note[0] != '\0' && (wide || g.outs >= 0)) {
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

// The same row in half the width: a line a side, its letters on its color,
// its score, and the quarter beside the one without the ball.
inline void games_row_narrow(GamesCanvas &c, const Spot &g, uint32_t t) {
  const GamesColors col = games_colors(g, 190);
  const GamesFont small = GamesFont::F8;
  for (int i = 0; i < 2; i++) {
    const int y = i * 10;
    const uint32_t back = games_dim(col.side[i], games_lost(g, i) ? 90 : 230);
    c.fill(0, y, 18, 9 + i, back);
    const bool ink = games_dark_ink(back);
    char abbr[4];  // three letters fit
    snprintf(abbr, sizeof(abbr), "%.3s", g.side[i].abbr);
    games_text(c, 9, y + 1, abbr, ink ? 0 : kGamesWhite, small, ink ? GAMES_PLAIN : GAMES_SHADOW);
    if (g.state == TileState::PRE)
      continue;
    char s[8];
    snprintf(s, sizeof(s), "%d", g.side[i].score);
    games_text_r(c, 31, y + 1, s, games_score_rgb(g, i, t), small, strlen(s) > 2 ? GAMES_PLAIN : GAMES_BOLD);
  }
  char s[4];  // three letters fit
  if (g.state == TileState::PRE) {
    games_text(c, 34, 1, g.when, kGamesSoft, small);
    games_text(c, 34, g.when[0] != '\0' ? 11 : 6, g.clock, kGamesWhite, small);
  } else if (g.state == TileState::FINAL) {
    const bool over = strcmp(g.clock, "FINAL") == 0;
    snprintf(s, sizeof(s), "%.3s", over ? "F" : g.clock);  // or one that stopped: "PPD", "CAN", "SUS"
    games_text(c, 41, 6, s, kGamesSoft, small, over ? GAMES_BOLD : GAMES_PLAIN);
  } else {
    const char *word = g.when[0] != '\0' ? g.when : g.clock[0] == 'H' ? "HT" : g.clock;
    snprintf(s, sizeof(s), "%.3s", word);
    if (char *mark = strchr(s, '\''))
      *mark = '\0';  // a soccer minute
    // A T is a column wider than the other letters: "BOT" and "4OT" start one
    // further left, or it runs off the row.
    const bool wide_end = strlen(s) == 3 && s[2] == 'T';
    games_text(c, wide_end ? 40 : 41, g.poss == 0 ? 11 : 1, s, kGamesSoft, small);
    if (g.poss >= 0)
      games_arrow(c, 39, g.poss * 10 + 4, 1, 4, g.threat ? kGamesNear : kGamesGold);
  }
}

inline void games_row(GamesCanvas c, const Spot &g, uint32_t t) {
  c.fill(0, 0, c.w, c.h, 0);
  GamesCanvas u = c.tile(0, 0, c.w, c.h - 1);
  const bool wide = c.w >= 100;
  if (g.hit < 0 || g.word[0] == '\0' || g.hit_ms >= kGamesRowShowMs) {
    if (wide)
      games_row_wide(c, g, t);
    else
      games_row_narrow(c, g, t);
    return;
  }
  // The scoring side takes its row
  const SpotSide &s = g.side[g.hit];
  games_flood(u, g, games_lift(s.rgb, s.alt, 235), 350, 0);
  if (g.hit_ms <= 300)
    return;
  const uint8_t big = GAMES_BOLD | GAMES_SHADOW;
  if (wide) {
    games_logo(u, g.hit == 0 ? 0 : c.w - 24, -2, s, 24);
    games_text(u, c.w / 2 + (g.hit == 0 ? 11 : -11), 4, g.word, kGamesWhite, GamesFont::F12, big);
  } else {
    games_text(u, 24, 1, s.abbr, kGamesWhite, GamesFont::F8, big);
    games_text(u, 24, 10, g.word[0] == 'T' ? "TD!" : strcmp(g.word, "FIELD GOAL") == 0 ? "FG!" : g.word, kGamesGold,
               GamesFont::F8, big);
  }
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
  } else if (c.w >= 256 || (c.h == 64 && rows > 1)) {
    const int x = c.w >= 256 ? 129 : 80;
    games_hero(c.tile(0, 0, x == 129 ? 127 : 79, 64), spot(0), in.t);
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
