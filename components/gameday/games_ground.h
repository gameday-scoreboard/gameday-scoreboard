// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What a game is played on, seen from the stands, for two or four games on
// one screen: the football field with the ball on it, the diamond with its
// runners, a court, a rink, a pitch or a lacrosse field.
//
// Pure, as games_canvas.h is (tests/test_games_board.cpp).
#pragma once

#include "games_canvas.h"

// Built for size, as games_board.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

namespace detail {

inline bool games_blink(uint32_t t, uint32_t every) { return (t / every) % 2 == 0; }

// A triangle pointing left (dir -1) or right, n pixels long
inline void games_arrow(GamesCanvas &c, int x, int y, int dir, int n, uint32_t rgb) {
  for (int i = 0; i < n; i++)
    for (int j = -(n - 1 - i); j <= n - 1 - i; j++)
      c.put(x + dir * i, y + j, rgb);
}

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
      if ((h >> 8) % 400 == t / 250 % 400)
        v = kGamesWhite;
      c.put(x, y, v);
    }
}

// A football, 7x5 around its middle
inline void games_ball(GamesCanvas &c, int x, int y) {
  static const uint8_t kBall[5] = {0x38, 0x7C, 0xFE, 0x7C, 0x38};
  for (int r = 0; r < 5; r++)
    for (int k = 0; k < 7; k++)
      if (kBall[r] & (0x80 >> k))
        c.put(x - 3 + k, y - 2 + r, r == 2 && k >= 2 && k <= 4 ? 0xFFFFFF : 0xC8641E);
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
        v = games_mix(v, 0xFF1010, games_blink(t, 500) ? 150 : 90);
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
                (int) (t / 250 % 4) == k ? kGamesWhite : games_mix(col.side[g.poss], 0xFFFFFF, 90));
  games_ball(c, bx, my);
  for (int x = bx - 5; x <= bx + 5; x++)  // its shadow
    c.put(x, my + 3, games_dim(c.get(x, my + 3), 110));
}

// The other sports' ground, rows y0 to y1. Along it runs 0 to 1000, across it
// 0 at the far side to 1000 at the near one.
struct GamesGround {
  GamesCanvas &c;
  int y0, y1, inset;
  bool on;  // lit while the game is on

  int n() const { return this->y1 - this->y0 > 0 ? this->y1 - this->y0 : 1; }
  int edge(int y) const { return this->inset * (this->y1 - y) / this->n(); }
  int x(int along, int y) const { return this->edge(y) + along * (this->c.w - 1 - 2 * this->edge(y)) / 1000; }
  int y(int across) const { return this->y0 + across * this->n() / 1000; }

  // Paints every pixel: rgb(along, across, x, y)
  template<class F> void paint(F rgb) const {
    for (int row = this->y0; row <= this->y1; row++) {
      const int in = this->edge(row), lit = (170 + 86 * (row - this->y0) / this->n()) * (this->on ? 256 : 110) / 256;
      for (int px = in; px < this->c.w - in; px++)
        this->c.put(px, row,
                    games_dim(rgb((px - in) * 1000 / (this->c.w - 1 - 2 * in), (row - this->y0) * 1000 / this->n(), px, row),
                              lit));
    }
  }
  void dot(int px, int py, uint32_t rgb) const { this->c.put(px, py, this->on ? rgb : games_dim(rgb, 110)); }
  // A line across the ground, from one side to the other
  void across(int along, uint32_t rgb, int from = 0, int to = 1000) const {
    for (int row = this->y(from); row <= this->y(to); row++)
      this->dot(this->x(along, row), row, rgb);
  }
  void along(int across, uint32_t rgb, int from, int to) const {
    const int row = this->y(across);
    for (int px = this->x(from, row); px <= this->x(to, row); px++)
      this->dot(px, row, rgb);
  }
  // A circle around the middle, flat on the ground
  void circle(uint32_t rgb) const {
    const int cx = this->c.w / 2, cy = (this->y0 + this->y1) / 2, ry = this->n() / 3 > 2 ? this->n() / 3 : 2, rx = ry * 2;
    for (int dx = -rx; dx <= rx; dx++) {
      int dy = 0;
      while ((dy + 1) * (dy + 1) * rx * rx + dx * dx * ry * ry <= rx * rx * ry * ry)
        dy++;
      this->dot(cx + dx, cy - dy, rgb);
      this->dot(cx + dx, cy + dy, rgb);
    }
  }
};

inline void games_basketball(const GamesGround &f, const GamesColors &col) {
  f.paint([&](int along, int across, int x, int y) -> uint32_t {
    if (across > 250 && across < 750 && (along < 170 || along > 830))
      return col.side[along < 500 ? 0 : 1];
    return ((x / 5 + y) & 3) != 0 ? 0xA8642A : 0x90501E;
  });
  f.across(500, kGamesWhite);
  f.across(170, kGamesWhite, 250, 750);
  f.across(830, kGamesWhite, 250, 750);
  f.circle(kGamesWhite);
  const int y = f.y(500);
  for (int i = 0; i < 2; i++) {  // the rims
    const int x = f.x(i == 0 ? 50 : 950, y);
    f.c.fill(x - 1, y - 1, 3, 1, 0xFF6A00);
    f.c.fill(x - 1, y + 1, 3, 1, 0xFF6A00);
    f.dot(x - 2, y, 0xFF6A00);
    f.dot(x + 2, y, 0xFF6A00);
  }
}

inline void games_hockey(const GamesGround &f, const GamesColors &col) {
  f.paint([&](int along, int, int, int) -> uint32_t {
    return along < 70 ? games_mix(0xA8BCCC, col.side[0], 170) : along > 930 ? games_mix(0xA8BCCC, col.side[1], 170) : 0xA8BCCC;
  });
  f.circle(0x2050C0);
  f.across(500, 0xD01020);
  f.across(360, 0x2050C0);
  f.across(640, 0x2050C0);
  f.across(70, 0xD01020);
  f.across(930, 0xD01020);
}

inline void games_soccer(const GamesGround &f, const GamesColors &col) {
  f.paint([&](int along, int across, int, int) -> uint32_t {
    if ((along < 25 || along > 975) && across > 350 && across < 650)
      return col.side[along < 500 ? 0 : 1];  // the goals
    return along / 100 % 2 != 0 ? 0x148A34 : 0x0E6A26;
  });
  f.across(500, 0xE0E0E0);
  f.circle(0xE0E0E0);
  for (int i = 0; i < 2; i++) {
    const int in = i == 0 ? 150 : 850, out = i == 0 ? 0 : 1000;
    f.across(in, 0xE0E0E0, 200, 800);
    f.along(200, 0xE0E0E0, i == 0 ? out : in, i == 0 ? in : out);
    f.along(800, 0xE0E0E0, i == 0 ? out : in, i == 0 ? in : out);
  }
}

inline void games_volleyball(const GamesGround &f, const GamesColors &col) {
  f.paint([&](int along, int across, int, int) -> uint32_t {
    if (along < 140 || along > 860 || across < 130 || across > 880)
      return games_dim(col.side[along < 500 ? 0 : 1], 170);
    return along > 360 && along < 640 ? 0xC07830 : 0xA06020;
  });
  f.across(140, kGamesWhite, 130, 880);
  f.across(860, kGamesWhite, 130, 880);
  f.across(360, kGamesWhite, 130, 880);
  f.across(640, kGamesWhite, 130, 880);
  for (int row = f.y0 - 2; row <= f.y(880); row++) {  // the net
    f.dot(f.c.w / 2, row, row % 2 != 0 ? 0xFFFFFF : 0x909090);
    f.dot(f.c.w / 2 + 1, row, 0x303030);
  }
}

#if SPORT_LACROSSE()
// Turf with a goal standing in its crease well in from each end, as only
// lacrosse has it
inline void games_lacrosse(const GamesGround &f, const GamesColors &col) {
  f.paint([&](int along, int, int, int) -> uint32_t {
    if (along < 70 || along > 930)
      return games_dim(col.side[along < 500 ? 0 : 1], 170);
    return along / 125 % 2 != 0 ? 0x148A34 : 0x0E6A26;
  });
  f.across(500, 0xE0E0E0);
  const int mid = f.y(500), r = f.n() / 4 > 2 ? f.n() / 4 : 2;
  for (int side = 0; side < 2; side++) {
    const int x = f.x(side == 0 ? 190 : 810, mid);
    for (int dy = -r; dy <= r; dy++)
      for (int dx = -2 * r; dx <= 2 * r; dx++) {
        const int d = dx * dx + 4 * dy * dy;
        if (d <= 4 * r * r)
          f.dot(x + dx, mid + dy, d > 4 * (r - 1) * (r - 1) ? 0xE0E0E0 : col.side[side]);
      }
    f.c.fill(x - 1, mid - 1, 3, 3, f.on ? 0xFF6A00 : 0x7A3200);
  }
}
#endif

// The diamond from behind home plate: the wall in the two colors, the dirt,
// and the bases, gold with a runner on
inline void games_diamond(const GamesGround &f, const Spot &g, const GamesColors &col) {
  const int m = f.c.w / 2, mid = (f.y0 + f.y1) / 2, ry = f.n() / 2 + 1, rx = ry * 5 / 2;
  f.paint([&](int along, int across, int x, int y) -> uint32_t {
    const int dx = x < m ? m - x : x - m, dy = y < mid ? mid - y : y - mid;
    const int far = dx * ry + dy * rx;
    if (far <= rx * ry)
      return far <= rx * ry * 11 / 20 ? 0x148A34 : 0x9A5A28;
    if (across < 90)
      return col.side[along < 500 ? 0 : 1];
    return (along / 80 + across / 250) % 2 != 0 ? 0x148A34 : 0x107A2C;
  });
  static const int8_t kAt[4][2] = {{1, 0}, {0, -1}, {-1, 0}, {0, 1}};
  static const uint8_t kOn[4] = {Baseball::FIRST, Baseball::SECOND, Baseball::THIRD, 0};
  for (int b = 0; b < 4; b++) {
    const int x = m + kAt[b][0] * (rx - 4), y = mid + kAt[b][1] * (ry - 2);
    const bool on = f.on && (g.bases & kOn[b]) != 0;
    f.c.fill(x - 1, y - 1, 3, 2, on ? kGamesGold : f.on ? 0xE0E0E0 : 0x606060);
    if (on) {  // the runner stands on it
      f.c.fill(x - 1, y - 2, 3, 3, kGamesGold);
      f.c.put(x, y - 3, kGamesWhite);
    }
  }
}

// Rows y0 to y1: whatever the game is played on
inline void games_ground(GamesCanvas &c, int y0, int y1, const Spot &g, const GamesColors &col, uint32_t t, int inset) {
  if (g.sport == Sport::FOOTBALL) {
    games_football(c, y0, y1, g, col, t, inset);
    return;
  }
  const GamesGround f{c, y0, y1, inset, g.state == TileState::LIVE};
  switch (g.sport) {
    case Sport::BASEBALL:
      games_diamond(f, g, col);
      break;
    case Sport::HOCKEY:
      games_hockey(f, col);
      break;
    case Sport::SOCCER:
      games_soccer(f, col);
      break;
    case Sport::VOLLEYBALL:
      games_volleyball(f, col);
      break;
#if SPORT_LACROSSE()
    case Sport::LACROSSE:
      games_lacrosse(f, col);
      break;
#endif
    default:
      games_basketball(f, col);
      break;
  }
  f.along(0, 0xC8C8C8, 0, 1000);
}

}  // namespace detail

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
