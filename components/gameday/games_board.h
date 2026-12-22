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

#include "games_canvas.h"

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

inline bool games_blink(uint32_t t, uint32_t every) { return (t / every) % 2 == 0; }
inline bool games_lost(const Spot &g, int i) {
  return g.state == TileState::FINAL && g.side[i].score < g.side[1 - i].score;
}
inline uint32_t games_score_rgb(const Spot &g, int i, uint32_t t) {
  if (games_lost(g, i))
    return kGamesGrey;
  return g.hit == i && g.hit_ms < kGamesBlinkMs && games_blink(t, 300) ? kGamesGold : kGamesWhite;
}

// A triangle pointing left (dir -1) or right, n pixels long
inline void games_arrow(GamesCanvas &c, int x, int y, int dir, int n, uint32_t rgb) {
  for (int i = 0; i < n; i++)
    for (int j = -(n - 1 - i); j <= n - 1 - i; j++)
      c.put(x + dir * i, y + j, rgb);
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

// ---- What the game is played on --------------------------------------------

// Rows y0 to y1 of a crowd in the two sides' colors, with a camera flash now
// and then
inline void games_crowd(GamesCanvas &c, int y0, int y1, const GamesColors &col, uint32_t t) {
  for (int y = y0; y <= y1; y++)
    for (int x = 0; x < c.w; x++) {
      uint32_t h = (uint32_t) x * 73856093u ^ (uint32_t) y * 19349663u;
      h = (h ^ h >> 13) * 0x5BD1E995u;
      h ^= h >> 15;
      const uint32_t r = h % 100, team = col.side[x + (y - y0) < c.w / 2 ? 0 : 1];
      uint32_t v = r < 34 ? games_dim(team, 90) : r < 44 ? 0x262626 : r < 60 ? games_dim(team, 40) : 0x05070C;
      if ((h >> 8) % 400 == t / 120 % 400)
        v = kGamesWhite;
      c.put(x, y, v);
    }
}

// A football field from the stands, rows y0 to y1, its far side `inset`
// pixels narrower at each end: end zones in the sides' colors, the red zone,
// the line to gain, and the ball with the way it is going.
inline void games_football(GamesCanvas &c, int y0, int y1, const Spot &g, const GamesColors &col, uint32_t t,
                           int inset) {
  const int n = y1 - y0 > 0 ? y1 - y0 : 1;
  const bool on = g.state == TileState::LIVE;
  // Tenths of a yard from the left goal line, 12 yards of end zone each side
  auto edge = [&](int y) { return inset * (y1 - y) / n; };
  auto at = [&](int yd10, int y) { return edge(y) + (yd10 + 120) * (c.w - 1 - 2 * edge(y)) / 1240; };
  for (int y = y0; y <= y1; y++) {
    const int in = edge(y), lit = (170 + 86 * (y - y0) / n) * (on ? 256 : 110) / 256;
    for (int x = in; x < c.w - in; x++) {
      const int yd = (x - in) * 1240 / (c.w - 1 - 2 * in) - 120;
      uint32_t v = yd < 0 ? col.side[0] : yd >= 1000 ? col.side[1] : yd / 100 % 2 != 0 ? 0x0F7A2A : 0x0A5A1E;
      v = games_dim(v, lit);
      if (g.threat && ((g.ball >= 80 && yd >= 800 && yd < 1000) || (g.ball >= 0 && g.ball <= 20 && yd >= 0 && yd < 200)))
        v = games_mix(v, 0xFF1010, games_blink(t, 420) ? 150 : 90);
      c.put(x, y, v);
    }
    for (int k = 0; k <= 10; k++) {
      const int x = at(k * 100, y);
      c.put(x, y, games_mix(c.get(x, y), 0xFFFFFF, k == 0 || k == 10 ? 256 : 110));
    }
  }
  c.fill(inset, y0, c.w - 2 * inset, 1, 0xC8C8C8);
  c.fill(0, y1, c.w, 1, on ? 0xE0E0E0 : 0x606060);
  if (!on || g.ball < 0 || g.poss < 0)
    return;
  const int my = (y0 + y1) / 2 + 1, dir = g.poss == 0 ? 1 : -1;
  if (g.first >= 0)
    for (int y = y0 + 1; y < y1; y++)
      c.put(at(g.first * 10, y), y, 0xFFE000);
  const int bx = at(g.ball * 10, my);
  for (int k = 1; k <= 3; k++)
    games_arrow(c, bx + dir * (4 + k * 5), my, dir, 3,
                (int) (t / 160 % 4) == k ? kGamesWhite : games_mix(col.side[g.poss], 0xFFFFFF, 90));
  static const uint8_t kBall[5] = {0x38, 0x7C, 0xFE, 0x7C, 0x38};
  for (int r = 0; r < 5; r++)
    for (int k = 0; k < 7; k++)
      if (kBall[r] & (0x80 >> k))
        c.put(bx - 3 + k, my - 2 + r, r == 2 && k >= 2 && k <= 4 ? 0xFFFFFF : 0xC8641E);
  for (int x = bx - 5; x <= bx + 5; x++)  // its shadow
    c.put(x, my + 3, games_dim(c.get(x, my + 3), 110));
}

// The other sports: a floor, lighter toward the front, that each side's color
// spills onto from its end
inline void games_floor(GamesCanvas &c, int y0, int y1, const GamesColors &col, int inset) {
  const int n = y1 - y0 > 0 ? y1 - y0 : 1;
  for (int y = y0; y <= y1; y++) {
    const int in = inset * (y1 - y) / n, m = c.w / 2;
    for (int x = in; x < c.w - in; x++) {
      const int from = x < m ? m - x : x - m;
      c.put(x, y, games_dim(games_mix(0x505050, col.side[x < m ? 0 : 1], 60 + 196 * from / m), 90 + 120 * (y - y0) / n));
    }
  }
  c.fill(inset, y0, c.w - 2 * inset, 1, 0xC8C8C8);
}

// ---- Hot seat --------------------------------------------------------------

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
  if (g.sport == Sport::FOOTBALL)
    games_football(c, ground, c.h - 1, g, col, t, wide ? 14 : 8);
  else
    games_floor(c, ground, c.h - 1, col, wide ? 14 : 8);

  const int logo = low ? 38 : wide ? 50 : 32, off = low ? 2 : wide ? 8 : 7, ly = low ? -3 : wide ? -4 : 2;
  games_logo(c, -off, ly, g.side[0], logo, games_lost(g, 0) ? 130 : 256);
  games_logo(c, c.w - logo + off, ly, g.side[1], logo, games_lost(g, 1) ? 130 : 256);
  const GamesFont small = GamesFont::F8;
  if (g.state == TileState::PRE) {
    // When it starts, in place of a score
    const GamesFont f = wide ? GamesFont::F16 : GamesFont::F12;
    const int w = games_text_w(g.clock, f) + 6, y = low ? 11 : 13;
    c.fill(m - w / 2, 2, w, y + (wide ? 15 : 11), 0);
    games_text(c, m, 3, g.when, kGamesSoft, small, GAMES_BOLD);
    games_text(c, m, y, g.clock, kGamesWhite, f);
    return;
  }
  const GamesNum num = low ? GamesNum{10, 18, 4, 3, 1} : wide ? GamesNum{11, 23, 4, 3, 1} : GamesNum{8, 18, 3, 3, 1};
  games_number(c, m - (wide ? 14 : 11), 2, g.side[0].score, num, games_score_rgb(g, 0, t));
  games_number(c, m + (wide ? 15 : 12), 2, g.side[1].score, num, games_score_rgb(g, 1, t));
  char s[20];
  snprintf(s, sizeof(s), "%s%s%s", g.when, g.when[0] != '\0' && g.clock[0] != '\0' ? " " : "", g.clock);
  if (g.state == TileState::FINAL)
    snprintf(s, sizeof(s), "%s%s%s", g.clock, g.when[0] != '\0' ? "/" : "", g.when);
  const uint8_t style = wide ? GAMES_BOLD : GAMES_PLAIN;
  int w = games_text_w(s, small, style) + 6, y = num.h + (low ? 3 : 4);
  c.fill(m - w / 2, y, w, 9, 0);
  games_text(c, m, y + 1, s, kGamesWhite, small, style);
  if (!low && g.state == TileState::LIVE) {
    if (g.outs >= 0) {
      games_bases(c, m, y + 11, g);
    } else if (g.note[0] != '\0' && wide) {
      w = games_text_w(g.note, small) + 6;
      c.fill(m - w / 2, y + 9, w, 8, g.threat ? kGamesRed : 0x181818);
      games_text(c, m, y + 9, g.note, g.threat ? kGamesWhite : kGamesGold, small);
    }
    if (g.poss >= 0 && g.sport != Sport::FOOTBALL)
      games_arrow(c, m + (g.poss == 0 ? -1 : 1) * (w / 2 + 3), y + 4, g.poss == 0 ? -1 : 1, 4, kGamesGold);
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
    games_text(c, m, 1, g.when, kGamesSoft, small, g.state == TileState::LIVE ? GAMES_BOLD : GAMES_PLAIN);
    games_text(c, m, g.when[0] != '\0' ? 10 : 6, g.clock, kGamesWhite, small);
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
  if (g.state == TileState::PRE) {
    games_text(c, 34, 1, g.when, kGamesSoft, small);
    games_text(c, 34, g.when[0] != '\0' ? 11 : 6, g.clock, kGamesWhite, small);
  } else if (g.state == TileState::FINAL) {
    games_text(c, 41, 6, g.clock[0] == 'F' ? "F" : g.clock, kGamesSoft, small, GAMES_BOLD);
  } else {
    const char *word = g.when[0] != '\0' ? g.when : g.clock[0] == 'H' ? "HT" : g.clock;
    char s[4];
    snprintf(s, sizeof(s), "%.3s", word);
    if (char *mark = strchr(s, '\''))
      *mark = '\0';  // a soccer minute
    games_text(c, 41, g.poss == 0 ? 11 : 1, s, kGamesSoft, small);
    if (g.poss >= 0)
      games_arrow(c, 39, g.poss * 10 + 4, 1, 4, kGamesGold);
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
