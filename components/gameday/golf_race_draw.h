// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// Paints the golf leaderboard's three parts (golf_race.h) into an RGB565
// buffer: the race (mowed lanes, the pin, each golfer's country flag, ball
// and rolling trail), how they got here (the climbing lines) and the movers
// (arrows, the leader's gold bar). The page hands it its LVGL canvas buffer;
// the host tests hand it a plain array. Text (places, names, totals, the
// header) is not painted here: the page draws it with the panel's fonts on
// top. Pure, no ESPHome or LVGL includes, no allocation.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "golf_flags.h"
#include "golf_race.h"

namespace golf {

// Colours from the design mockup. The lanes are at 70% of the mockup's
// fairway and green so the ball and text stand out.
constexpr uint32_t kRaceFairway = 0x134E13;   // (28, 112, 28) at 70%
constexpr uint32_t kRaceFairway2 = 0x175916;  // (34, 128, 32) at 70%
constexpr uint32_t kRaceGreen = 0x2A892C;     // (60, 196, 64) at 70%
constexpr uint32_t kRaceGreen2 = 0x2E9131;    // (66, 208, 70) at 70%
constexpr uint32_t kRaceBall = 0xFFFFFF;
constexpr uint32_t kRacePole = 0xC8C8C8;
constexpr uint32_t kRaceFlag = 0xF01E1E;

inline uint16_t race_565(uint32_t rgb) {
  return static_cast<uint16_t>(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}

// A w x h RGB565 buffer, `stride` pixels a row (0 means w). Writes outside
// it are dropped.
struct RaceCanvas {
  uint16_t *px{nullptr};
  int w{0}, h{0}, stride{0};
  void put(int x, int y, uint32_t rgb) {
    if (px == nullptr || x < 0 || y < 0 || x >= w || y >= h) return;
    px[y * (stride ? stride : w) + x] = race_565(rgb);
  }
};

// Floor division and modulo, as the mockup's Python does them, so the mowed
// stripes keep scrolling the same way past x = 0.
inline int race_floordiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
inline int race_mod(int a, int b) { return a - race_floordiv(a, b) * b; }

// The lanes, stripes scrolling 4 px a second, and the green within 4 px
// either side of the cup.
inline void draw_race_lanes(RaceCanvas &c, const RaceLayout &l, float t) {
  int shift = static_cast<int>(t * 4.0f);
  for (int i = 0; i < kRaceLanes; i++) {
    int y = kLaneTop + i * kLaneH;
    for (int x = l.track_x; x < l.cup_x + 6; x++) {
      int band = race_mod(race_floordiv(x - shift, 5), 2);
      uint32_t col = ((band + i) % 2) ? kRaceFairway : kRaceFairway2;
      int d = x - l.cup_x;
      if (d >= -4 && d <= 4) col = (i % 2) ? kRaceGreen : kRaceGreen2;
      for (int yy = y; yy <= y + kLaneH - 2; yy++) c.put(x, yy, col);
    }
  }
}

// A 7x5 country flag with its top left at (x, y); nullptr is the grey box.
inline void draw_race_flag(RaceCanvas &c, int x, int y, const Flag *f) {
  for (int fy = 0; fy < kFlagH; fy++)
    for (int fx = 0; fx < kFlagW; fx++) {
      const FlagRgb &p = kFlagPalette[flag_pixel(f, fx, fy)];
      c.put(x + fx, y + fy, (uint32_t(p.r) << 16) | (uint32_t(p.g) << 8) | p.b);
    }
}

// One frame of the race at t seconds: lanes, the flag on the leader's lane,
// then every visible golfer's country flag and ball. flags[i] is row i's
// country (from find_flag), or nullptr for the grey box; flags itself may be
// nullptr. Returns how many rows were laid out.
inline size_t draw_race(RaceCanvas &c, const RaceRow *rows, const Flag *const *flags, size_t count, float t) {
  RaceLayout l = race_layout(c.w);
  bool wide = c.w >= 128;
  draw_race_lanes(c, l, t);

  std::array<LaneFrame, kRaceRows> f{};
  size_t n = race_frame(rows, count, l, t, f);
  for (size_t i = 0; i < n; i++) {
    const LaneFrame &lf = f[i];
    if (!lf.visible) continue;
    int y = lf.y;
    draw_race_flag(c, wide ? 17 : 0, y + 1, flags ? flags[i] : nullptr);
    int x = static_cast<int>(std::floor(lf.ball_x));
    if (lf.rolling) {
      // The trail: four dots 2 px apart behind the ball, fading.
      static constexpr uint32_t kTrail[4] = {0x666666, 0x4C4C4C, 0x333333, 0x191919};
      for (int j = 1; j <= 4; j++) c.put(x - j * 2, y + 4, kTrail[j - 1]);
    }
    if (x < l.track_x) {
      c.put(l.track_x, y + 4, kRaceBall);  // waiting at the start of the lane
    } else {
      for (int by = y + 3; by <= y + 4; by++)
        for (int bx = x; bx <= x + 1; bx++) c.put(bx, by, kRaceBall);
    }
  }

  // The pin in the top lane, its flag flapping six times a second.
  for (int y = kLaneTop; y <= kLaneTop + 6; y++) c.put(l.cup_x, y, kRacePole);
  int flap = static_cast<int>(t * 6.0f);
  for (int i = 0; i < 3; i++) {
    int yy = kLaneTop + (((i + flap) % 4) >= 2 ? 1 : 0);
    for (int y = yy; y <= yy + 2; y++) c.put(l.cup_x + 1 + i, y, kRaceFlag);
  }
  return n;
}

// A straight line between two points, ends included (Bresenham).
inline void draw_race_line(RaceCanvas &c, int x0, int y0, int x1, int y1, uint32_t rgb) {
  int dx = x1 > x0 ? x1 - x0 : x0 - x1;
  int dy = y1 > y0 ? y0 - y1 : y1 - y0;  // negative
  int sx = x0 < x1 ? 1 : -1;
  int sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    c.put(x0, y0, rgb);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x0 += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y0 += sy;
    }
  }
}

inline void draw_race_rect(RaceCanvas &c, int x0, int y0, int x1, int y1, uint32_t rgb) {
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) c.put(x, y, rgb);
}

// --------------------------------------------------------- how they got here

constexpr int kClimbGolfers = 5;
// The leader in gold, then four colours that read apart on the LEDs.
inline constexpr uint32_t kClimbColours[kClimbGolfers] = {0xFFB000, 0x78C8FF, 0xFF9696, 0xAAFFAA, 0xDCAAFF};
constexpr uint32_t kClimbGuide = 0x282828;

// A golfer's places after rounds 1, 2 and 3 (0 when unknown, drawn at 60th).
struct ClimbRow {
  uint8_t after[3];
};

// The climb chart s seconds into its part. rows[i] is the golfer in place
// i + 1 now, at most five. Each line grows across the three gaps between
// the columns over 1.4 s, one golfer 0.9 s after the other, with a dot at
// each round and a marker at "now" once the line is done. Lines are at 80%
// of the golfer's colour so the dots stand out. colours[i], when given, is
// row i's colour (a followed golfer's own); otherwise kClimbColours.
inline void draw_climb(RaceCanvas &c, const ClimbRow *rows, size_t count, float s,
                       const uint32_t *colours = nullptr) {
  std::array<int16_t, 4> cols = climb_cols(c.w);
  for (int x : cols)
    for (int y = kLaneTop; y < c.h; y += 2) c.put(x, y, kClimbGuide);
  size_t n = (rows == nullptr) ? 0 : (count > kClimbGolfers ? static_cast<size_t>(kClimbGolfers) : count);
  for (size_t i = 0; i < n; i++) {
    float ys[4];
    for (int r = 0; r < 3; r++) ys[r] = climb_y(rows[i].after[r]);
    ys[3] = climb_y(static_cast<int>(i) + 1);
    uint32_t col = colours != nullptr ? colours[i] : kClimbColours[i];
    uint32_t line = (((col >> 16 & 0xFF) * 4 / 5) << 16) | (((col >> 8 & 0xFF) * 4 / 5) << 8) | ((col & 0xFF) * 4 / 5);
    float k = clamp01((s - 0.4f - i * 0.9f) / 1.4f);
    float seg = k * 3.0f;
    for (int j = 0; j < 3; j++) {
      if (seg <= j) break;
      float q = seg - j < 1.0f ? seg - j : 1.0f;
      int x0 = cols[j];
      int y0 = static_cast<int>(std::lround(ys[j] + 3.0f));
      int x1 = static_cast<int>(std::lround(lerp(cols[j], cols[j + 1], q)));
      int y1 = static_cast<int>(std::lround(lerp(ys[j], ys[j + 1], q) + 3.0f));
      draw_race_line(c, x0, y0, x1, y1, line);
      draw_race_rect(c, x0 - 1, y0 - 1, x0 + 1, y0 + 1, col);
    }
    if (k >= 1.0f) {
      int y = static_cast<int>(std::lround(ys[3]));
      draw_race_rect(c, cols[3] - 1, y + 2, cols[3] + 1, y + 4, col);
    }
  }
}

// ---------------------------------------------------------------- movers

constexpr int kMoverRows = 5;
constexpr int kMoverRowH = 8;
constexpr uint32_t kMoverUp = 0x3CDC5A;    // (60, 220, 90)
constexpr uint32_t kMoverDown = 0xFF2828;  // (255, 40, 40)
constexpr uint32_t kMoverSame = 0x5A5A5A;  // (90, 90, 90)
constexpr uint32_t kLeaderBar = 0x322200;  // (50, 34, 0)
// The light sweeping the leader's bar: (110, 80, 10) at 100%, 75%, 50% and
// 25% from its middle out.
inline constexpr uint32_t kLeaderSweep[4] = {0x6E500A, 0x523C07, 0x372805, 0x1B1402};

// The arrow at (x, y) for a row whose top is y: a 5 px wide triangle,
// green pointing up (bobbing a pixel with the sine of 6 s), red pointing
// down, or a dim dash for no move. The number beside it is the page's text.
// The mockup's bob used int(), which truncates sin() to 0 almost always;
// rounding gives the bob the design asked for.
inline void draw_mover_arrow(RaceCanvas &c, int x, int y, int moved, float s) {
  if (moved == 0) {
    for (int xx = x; xx <= x + 4; xx++) c.put(xx, y + 4, kMoverSame);
    return;
  }
  bool up = moved > 0;
  int bob = up ? static_cast<int>(std::lround(std::sin(s * 6.0f))) : 0;
  for (int r = 0; r < 3; r++) {
    int yy = (up ? y + 2 + r : y + 6 - r) + bob;
    for (int xx = x + 2 - r; xx <= x + 2 + r; xx++) c.put(xx, yy, up ? kMoverUp : kMoverDown);
  }
}

// The movers table s seconds into its part: rows slide in from the right
// 0.12 s apart over 0.5 s, the leader's row (first) on a gold bar with a
// light sweeping across at 70 px a second, and each row's arrow. moved[i]
// is places moved since the round started for the golfer in row i, at most
// five rows.
inline void draw_movers(RaceCanvas &c, const int8_t *moved, size_t count, float s) {
  bool wide = c.w >= 128;
  size_t n = (moved == nullptr) ? 0 : (count > kMoverRows ? static_cast<size_t>(kMoverRows) : count);
  for (size_t i = 0; i < n; i++) {
    int y = kLaneTop + static_cast<int>(i) * kMoverRowH;
    float k = ease_out((s - i * 0.12f) / 0.5f);
    int dx = static_cast<int>((1.0f - k) * c.w);
    if (i == 0 && dx < c.w) {
      draw_race_rect(c, dx, y, c.w - 1, y + kMoverRowH - 1, kLeaderBar);
      int sx = static_cast<int>(std::fmod(s * 70.0f, static_cast<float>(c.w + 30)) - 15.0f);
      for (int d = -3; d <= 3; d++) {
        int xx = sx + d;
        if (xx < dx || xx >= c.w) continue;
        uint32_t col = kLeaderSweep[d < 0 ? -d : d];
        for (int yy = y; yy < y + kMoverRowH; yy++) c.put(xx, yy, col);
      }
    }
    draw_mover_arrow(c, (wide ? 70 : 37) + dx, y, moved[i], s);
  }
}

}  // namespace golf
