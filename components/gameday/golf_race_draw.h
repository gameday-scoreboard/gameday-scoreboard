// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// Paints one frame of the golf race (golf_race.h) into an RGB565 buffer: the
// mowed lanes with the green at the end, the flag in the leader's lane, each
// golfer's country flag, ball and rolling trail. The page hands it its LVGL
// canvas buffer; the host tests hand it a plain array. Text (place, name,
// total, the header) is not painted here: the page draws it with the panel's
// fonts on top. Pure, no ESPHome or LVGL includes, no allocation.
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

}  // namespace golf
