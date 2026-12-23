// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Clock's Team colors look: the biggest digits the screen has room for,
// shaded in the favorite team's color, a new digit rolling up into place. A
// line along the bottom fills through each minute. A square screen has the
// hour over the minute, so the digits can be twice as wide.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "clock_ink.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

struct ClkTeamLay {
  bool stacked;  // the hour over the minute
  int dw, dh;    // a digit's box
  int x0, y0, gap;
  float r;       // half a stroke
};
inline ClkTeamLay clk_team_size(const ClkFrame &f) {
  if (f.w < 128)
    return {true, 25, 30, 0, 0, 1, 2.7f};
  if (f.h >= 128)
    return {true, 49, 60, 0, 0, 2, 5.4f};
  if (f.w < 192)
    return {false, 28, 47, 0, 0, 14, 3.2f};
  if (f.w < 256)
    return {false, 32, 59, 0, 0, 14, 3.8f};
  return {false, 40, 59, 0, 0, 18, 4.4f};
}
// Before ten the three digits left sit in the middle of their room
inline ClkTeamLay clk_team_lay(const ClkFrame &f, const ClkNow &t) {
  ClkTeamLay l = clk_team_size(f);
  if (!l.stacked && t.hour12() < 10)
    l.x0 -= l.dw / 2;
  return l;
}
inline void clk_team_at(const ClkTeamLay &l, int i, int &x, int &y) {
  if (l.stacked) {
    x = l.x0 + i % 2 * (l.dw + l.gap);
    y = l.y0 + i / 2 * (l.dh + (l.dh > 40 ? 4 : 2));
  } else {
    x = l.x0 + i * l.dw + (i / 2) * l.gap;
    y = l.y0;
  }
}

// The digit's color j rows down its box: near white at the top, the team's
// color from the middle on
inline uint32_t clk_team_shade(uint32_t rgb, int j, int h) {
  const float v = (float) j / (float) (h - 1);
  return v < 0.6f ? clk_mix_rgb(clk_mix_rgb(rgb, 0xFFFFFF, 0.72f), rgb, v / 0.6f)
                  : clk_mix_rgb(rgb, 0x000000, (v - 0.6f) * 0.55f);
}

constexpr uint32_t kClkRollMs = 320;

inline uint32_t clk_team(ClkFrame &f, ClkKeep &k, const ClkNow &t) {
  const ClkTeamLay l = clk_team_lay(f, t);
  const uint32_t rgb = t.team != 0 ? t.team : 0x4C9CFF;
  const int key = (t.mday * 4 + (t.hour >= 12) * 2 + (t.hour12() < 10)) ^ (int) (rgb << 7 & 0x3FFFFFFF);
  const bool redo = k.fresh || k.back_key != key;
  if (k.fresh)
    clk_digits_make(k.digits, l.dw - 1, l.dh, l.r + 0.6f, l.r + 0.3f);
  clk_turn(k, t);
  if (redo) {
    clk_clear(f);
    k.back_key = key;
    char s[24];
    constexpr uint32_t kText = 0xC8CCD2;
    if (l.stacked) {
      const bool big = f.h >= 128;
      const ClkFont font = big ? ClkFont::F16 : ClkFont::F8;
      const int cx = big ? 114 : 58;
      const uint32_t soft = 0x8C9098;
      clk_text_mid(f, cx, big ? 6 : 2, t.ampm(), kText, font);
      if (big) {
        snprintf(s, sizeof(s), "%.3s", clk_day(t.wday));
        clk_text_mid(f, cx, 68, s, soft, font);
        clk_text_mid(f, cx, 86, clk_month(t.month), soft, font);
      }
      snprintf(s, sizeof(s), "%d", t.mday);
      clk_text_mid(f, cx, big ? 104 : 53, s, kText, font);
    } else if (f.w < 192) {
      clk_date(s, sizeof(s), t);
      clk_text(f, 1, 49, s, kText, ClkFont::F12);
      clk_text(f, f.w - 13, 49, t.ampm(), kText, ClkFont::F12);
    } else {
      const int x0 = 4 * l.dw + l.gap, cx = x0 + (f.w - x0) / 2 + 1;
      snprintf(s, sizeof(s), "%.3s", clk_day(t.wday));
      clk_text_mid(f, cx, 1, t.ampm(), kText, ClkFont::F16);
      clk_text_mid(f, cx, 23, s, 0x8C9098, ClkFont::F16);
      if (f.w < 256)
        snprintf(s, sizeof(s), "%d/%d", t.month, t.mday);
      else
        snprintf(s, sizeof(s), "%s %d", clk_month(t.month), t.mday);
      clk_text_mid(f, cx, 42, s, kText, ClkFont::F16);
    }
    if (!l.stacked) {
      const float cx = (float) l.x0 + 2 * (float) l.dw + (float) l.gap / 2 - 1;
      const float r = l.r * 0.95f;
      for (const float at : {0.32f, 0.68f}) {
        const float cy = (float) l.y0 + (float) l.dh * at;
        clk_disc(f, cx, cy, r, clk_team_shade(rgb, (int) ((float) l.dh * at), l.dh));
      }
    }
  }
  bool moving = false;
  for (int i = 0; i < 4; i++) {
    const uint32_t since = t.ms - k.turned[i];
    if (!redo && since >= kClkRollMs + 3 * kClkFrameMs)
      continue;
    moving = moving || since < kClkRollMs + kClkFrameMs;
    float p = clk_turning(k, t, i, kClkRollMs);
    p = 1 - (1 - p) * (1 - p) * (1 - p);
    int x0, y0;
    clk_team_at(l, i, x0, y0);
    const ClkDigits &g = k.digits;
    const int up = (int) lroundf(p * (float) l.dh);
    for (int j = 0; j < l.dh; j++) {
      const uint32_t c = clk_team_shade(rgb, j, l.dh);
      const int src = j + up;  // the old digit above the new one, sliding up
      const int digit = src < l.dh ? k.from[i] : k.to[i], row = src < l.dh ? src : src - l.dh;
      const uint8_t *d = digit < 0 || row >= g.h ? nullptr : g.at(digit) + row * g.w;
      for (int x = 0; x < g.w; x++)
        clk_px(f, x0 + x, y0 + j, d == nullptr ? 0 : clk_mix_rgb(0, c, clk_cover((float) d[x] / 16.0f - l.r)));
    }
  }
  // The minute so far
  const int bar = f.h >= 128 ? 2 : 1, len = f.w * (t.second + 1) / 60;
  clk_rect(f, 0, f.h - bar, len - 1, f.h - 1, rgb);
  clk_rect(f, len, f.h - bar, f.w - 1, f.h - 1, clk_mix_rgb(0, rgb, 0.18f));
  return clk_next(moving, t);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
