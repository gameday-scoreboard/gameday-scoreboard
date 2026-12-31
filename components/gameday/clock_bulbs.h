// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Clock's Old scoreboard look: the time in light bulbs on a painted
// board, as ballparks and gyms had. A bulb that goes out cools for a moment
// before it is gone: one that is off isn't drawn, which keeps the time easy to
// read. The row of small bulbs along the bottom, or round the edge of a 128x128
// screen, lights one more each second.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "clock_ink.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

struct ClkBulbLay {
  bool stacked;
  int pitch;   // pixels from one bulb to the next
  int down;    // and from one row to the next
  int x0, y0;  // the first bulb of the first digit
  int step;    // bulbs from one digit to the next
  int gap;     // and more for the colon
};
constexpr int kClkBulbW = 6, kClkBulbH = 10;  // a digit, in bulbs

inline ClkBulbLay clk_bulb_lay(const ClkFrame &f) {
  if (f.w < 128)
    return {true, 3, 3, 2, 1, 7, 0};
  if (f.h >= 128)
    return {false, 4, 5, 8, 38, 7, 1};
  if (f.w < 192)
    return {false, 4, 4, 3, 5, 7, 3};
  if (f.w < 256)
    return {false, 5, 5, 4, 5, 7, 2};
  return {false, 5, 5, 8, 5, 7, 5};
}

// Each digit's rows of bulbs, the left one in bit 5
inline constexpr uint8_t kClkBulbs[10][kClkBulbH] = {
    {0x1E, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x1E},  // 0
    {0x0C, 0x1C, 0x3C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x3F},  // 1
    {0x1E, 0x33, 0x03, 0x03, 0x06, 0x0C, 0x18, 0x30, 0x30, 0x3F},  // 2
    {0x1E, 0x33, 0x03, 0x03, 0x1E, 0x03, 0x03, 0x03, 0x33, 0x1E},  // 3
    {0x06, 0x0E, 0x1E, 0x36, 0x36, 0x36, 0x3F, 0x06, 0x06, 0x06},  // 4
    {0x3F, 0x30, 0x30, 0x3E, 0x03, 0x03, 0x03, 0x03, 0x33, 0x1E},  // 5
    {0x1E, 0x33, 0x30, 0x30, 0x3E, 0x33, 0x33, 0x33, 0x33, 0x1E},  // 6
    {0x3F, 0x03, 0x03, 0x06, 0x06, 0x0C, 0x0C, 0x18, 0x18, 0x18},  // 7
    {0x1E, 0x33, 0x33, 0x33, 0x1E, 0x33, 0x33, 0x33, 0x33, 0x1E},  // 8
    {0x1E, 0x33, 0x33, 0x33, 0x33, 0x1F, 0x03, 0x03, 0x33, 0x1E},  // 9
};
inline bool clk_bulb_on(int digit, int x, int y) {
  return digit >= 0 && (kClkBulbs[digit][y] & (0x20 >> x)) != 0;
}

constexpr uint32_t kClkBoard = 0x06180E, kClkPaint = 0xC8BE9C;

// One bulb, its light a from 0 (off, the bare board) to 1
inline void clk_bulb(ClkFrame &f, int x0, int y0, int pitch, float a) {
  const float c = (float) (pitch - 2) / 2, r = (float) (pitch - 1) / 2;
  for (int y = 0; y < pitch - 1; y++)
    for (int x = 0; x < pitch - 1; x++) {
      const float dx = (float) x - c, dy = (float) y - c, d = sqrtf(dx * dx + dy * dy);
      // Two pixels across there is no edge to round
      const float in = pitch < 4 ? 1 : clk_cover(d - r + 0.1f), hot = pitch < 4 ? 0.75f : clk_clamp(1 - d / (r + 0.6f), 0, 1);
      // Cooler glass is redder
      const uint32_t on = clk_rgb(255 * a, (150 + 80 * hot) * a * (0.45f + 0.55f * a), (30 + 120 * hot) * a * a);
      clk_px(f, x0 + x, y0 + y, clk_mix_rgb(kClkBoard, on, in * clk_clamp(a * 1.6f, 0, 1)));
    }
}

constexpr uint32_t kClkCoolMs = 350;

inline uint32_t clk_bulbs(ClkFrame &f, ClkKeep &k, const ClkNow &t) {
  const ClkBulbLay l = clk_bulb_lay(f);
  const int key = t.day();
  const bool redo = k.fresh || k.back_key != key;
  clk_turn(k, t);
  if (redo) {
    k.back_key = key;
    clk_rect(f, 0, 0, f.w - 1, f.h - 1, kClkBoard);
    char s[24];
    if (l.stacked) {
      const ClkFont font = ClkFont::F8;
      const int x0 = l.x0 + 2 * l.step * l.pitch - l.pitch + 1, cx = x0 + (f.w - x0) / 2;
      clk_text_mid(f, cx, 3, t.ampm(), kClkPaint, font);
      snprintf(s, sizeof(s), "%.3s", clk_day(t.wday));
      clk_text_mid(f, cx, 35, s, kClkPaint, font);
      snprintf(s, sizeof(s), "%d", t.mday);
      clk_text_mid(f, cx, 45, s, kClkPaint, font);
      if (t.wx) {
        // Between AM or PM and the day, the icon over the temperature
        clk_wx_icon(f, cx - kClkWxW / 2, 13, t.icon, 1, 0);
        clk_temp(f, cx - clk_temp_w(t.temp, font) / 2, 23, t.temp, kClkPaint, font);
      }
    } else if (f.h >= 128) {
      // The day over the time and the date under it, ruled off in paint
      if (t.wx) {
        clk_date(s, sizeof(s), t);
        clk_text_mid(f, 64, 14, s, kClkPaint, ClkFont::F16);
      } else {
        clk_text_mid(f, 64, 14, clk_day(t.wday), kClkPaint, ClkFont::F16);
      }
      snprintf(s, sizeof(s), "%s %d  %s", clk_month(t.month), t.mday, t.ampm());
      if (t.wx)
        clk_wx_line(f, 64, 98, t.ampm(), t, kClkPaint, ClkFont::F16, 0);
      else
        clk_text_mid(f, 64, 98, s, kClkPaint, ClkFont::F16);
      clk_rect(f, 10, 32, f.w - 11, 32, 0x6A6650);
      clk_rect(f, 10, 93, f.w - 11, 93, 0x6A6650);
    } else if (f.w < 192) {
      clk_date(s, sizeof(s), t);
      clk_text(f, 4, 48, s, kClkPaint, ClkFont::F12);
      clk_text(f, f.w - 16, 48, t.ampm(), kClkPaint, ClkFont::F12);
      if (t.wx)
        clk_wx(f, 70, 48, t, kClkPaint, ClkFont::F12, 0);
    } else {
      const int x0 = l.x0 + (4 * l.step + l.gap) * l.pitch, cx = x0 + (f.w - x0) / 2 - 1;
      // Three lines beside the time, or four with the weather
      const int y = t.wx ? 0 : 4, dy = t.wx ? 15 : 0;
      clk_text_mid(f, cx, y, t.ampm(), kClkPaint, ClkFont::F16);
      snprintf(s, sizeof(s), "%.3s", clk_day(t.wday));
      clk_text_mid(f, cx, t.wx ? dy : 23, s, kClkPaint, ClkFont::F16);
      if (f.w < 256)
        snprintf(s, sizeof(s), "%d", t.mday);
      else
        snprintf(s, sizeof(s), "%s %d", clk_month(t.month), t.mday);
      clk_text_mid(f, cx, t.wx ? 2 * dy : 41, s, kClkPaint, ClkFont::F16);
      if (t.wx)
        clk_wx_mid(f, cx, 3 * dy, t, kClkPaint, ClkFont::F16, 0);
    }
    if (!l.stacked) {
      const int x = f.h >= 128 ? l.x0 + 2 * l.step * l.pitch - l.pitch / 2
                               : l.x0 + (2 * l.step + (l.gap - 1) / 2) * l.pitch - l.pitch / 2;
      for (const int row : {3, 6})
        clk_bulb(f, x, l.y0 + row * l.down, l.pitch, 1);
    }
  }
  bool moving = false;
  for (int i = 0; i < 4; i++) {
    if (k.settled[i] && !redo)
      continue;
    const float p = clk_turning(k, t, i, kClkCoolMs), warm = clk_clamp(p * 3, 0, 1), cool = (1 - p) * (1 - p);
    k.settled[i] = p >= 1;
    moving = moving || !k.settled[i];
    const int col = l.stacked ? i % 2 * l.step : i * l.step + (i / 2) * l.gap;
    const int x0 = l.x0 + col * l.pitch, y0 = l.y0 + (l.stacked ? i / 2 * (kClkBulbH * l.down + 1) : 0);
    for (int y = 0; y < kClkBulbH; y++)
      for (int x = 0; x < kClkBulbW; x++) {
        const bool was = clk_bulb_on(k.from[i], x, y), is = clk_bulb_on(k.to[i], x, y);
        clk_bulb(f, x0 + x * l.pitch, y0 + y * l.down, l.pitch, is ? (was ? 1 : warm) : was ? cool : 0);
      }
  }
  if (f.h >= 128) {
    // A bulb a second round the edge, clockwise from the top left
    for (int s = 0; s < 60; s++) {
      const int at = 3 + s % 15 * 8, side = s / 15;
      const int x = side == 0 ? at : side == 1 ? 123 : side == 2 ? 126 - at : 3;
      const int y = side == 0 ? 3 : side == 1 ? at : side == 2 ? 123 : 126 - at;
      clk_rect(f, x, y, x + 1, y + 1, s <= t.second ? 0xFFB040 : 0x2A2010);
    }
    return clk_next(moving, t);
  }
  // A bulb a second along the bottom
  const int sp = f.w / 61, w = sp > 2 ? 2 : 1, x1 = (f.w - 60 * sp + sp - w) / 2;
  for (int s = 0; s < 60; s++)
    clk_rect(f, x1 + s * sp, f.h - 1 - w, x1 + s * sp + w - 1, f.h - 2, s <= t.second ? 0xFFB040 : 0x20180C);
  return clk_next(moving, t);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
