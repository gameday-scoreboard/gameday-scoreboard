// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Clock's Team jersey look: the back of a jersey in the favorite team's
// color, the day of the week where the player's name goes and the time as its
// number. A new digit is pressed on from the top down, light runs over the
// numbers every fifteen seconds, and the stripe along the hem fills through
// each minute.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "clock_ink.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

struct ClkTeamLay {
  int dw, dh;   // a digit's box
  int x0, y0;   // the first digit
  int gap;      // the colon's room
  float r, edge;  // half a stroke, and the twill's border round it
  int name, date;  // the rows of the two lines of text
  ClkFont name_font, date_font;
};
inline ClkTeamLay clk_team_size(const ClkFrame &f) {
  if (f.w < 128)
    return {14, 38, 1, 12, 5, 1.5f, 1.0f, 2, 52, ClkFont::F8, ClkFont::F8};
  if (f.h >= 128)
    return {28, 62, 3, 36, 10, 3.7f, 1.7f, 16, 104, ClkFont::F16, ClkFont::F12};
  const int dw = f.w < 192 ? 27 : f.w < 256 ? 36 : 44, gap = f.w < 192 ? 10 : 14;
  return {dw, 39, (f.w - 4 * dw - gap) / 2, 13, gap, f.w < 192 ? 3.1f : 3.6f, 1.4f, 1, 53, ClkFont::F12, ClkFont::F8};
}
// Before ten the three digits left sit in the middle
inline int clk_team_x(const ClkTeamLay &l, const ClkNow &t, int i) {
  return l.x0 + i * l.dw + (i / 2) * l.gap - (t.hour12() < 10 ? l.dw / 2 : 0);
}

// Block numbers, as on a jersey: strokes that run level, upright or at 45
// degrees between the points below. Across: l r the sides, a b a corner's cut
// inside them, m the middle. Down: t b the ends, m the middle, u v w x a cut
// from one of those, d the end of the 7's slant.
inline constexpr const char *kClkBlock[10] = {
    "atbtrurxbbablxluat", "aumtmb/abbb", "luatbtrurvbmamlwlbrb", "luatbtrurvbmmm/bmrwrxbbablx",
    "ltlmrm/rtrb", "rtltlmbmrwrxbbablx", "rubtatlulxabbbrxrwbmlm", "ltrtrvmdmb",
    "atbtrurvbmamlvluat/amlwlxabbbrxrwbm", "lxabbbrxrubtatlulvamrm",
};
inline void clk_block_make(ClkDigits &g, int w, int h, float pad) {
  psram_free(g.d);
  g.w = w;
  g.h = h;
  g.px = g.py = pad;
  g.d = (uint8_t *) psram_alloc((size_t) (10 * w * h));
  memset(g.d, 255, (size_t) (10 * w * h));
  const float x0 = pad, x1 = (float) (w - 1) - pad, y0 = pad, y1 = (float) (h - 1) - pad;
  const float xm = (x0 + x1) / 2, ym = (y0 + y1) / 2, across = (x1 - x0) * 0.30f, tall = (y1 - y0) * 0.17f;
  const float cut = across < tall ? across : tall, reach = pad + 1;
  auto at = [&](const char *p, float &x, float &y) {
    switch (p[0]) {
      case 'l': x = x0; break;
      case 'r': x = x1; break;
      case 'a': x = x0 + cut; break;
      case 'b': x = x1 - cut; break;
      default: x = xm;
    }
    switch (p[1]) {
      case 't': y = y0; break;
      case 'b': y = y1; break;
      case 'u': y = y0 + cut; break;
      case 'v': y = ym - cut; break;
      case 'w': y = ym + cut; break;
      case 'x': y = y1 - cut; break;
      case 'd': y = ym - cut + (x1 - xm); break;
      default: y = ym;
    }
  };
  for (int digit = 0; digit < 10; digit++) {
    uint8_t *out = g.d + (size_t) digit * (size_t) (w * h);
    const char *s = kClkBlock[digit];
    for (; s[2] != '\0'; s += 2) {
      if (s[2] == '/') {
        s++;
        continue;
      }
      float ax, ay, bx, by;
      at(s, ax, ay);
      at(s + 2, bx, by);
      const float vx = bx - ax, vy = by - ay, per = 1 / (vx * vx + vy * vy);
      // Only the pixels a stroke or its border can reach; the rest stay far
      const int i0 = (int) clk_clamp((ax < bx ? ax : bx) - reach, 0, (float) (w - 1));
      const int i1 = (int) clk_clamp((ax > bx ? ax : bx) + reach + 1, 0, (float) (w - 1));
      const int j0 = (int) clk_clamp((ay < by ? ay : by) - reach, 0, (float) (h - 1));
      const int j1 = (int) clk_clamp((ay > by ? ay : by) + reach + 1, 0, (float) (h - 1));
      for (int y = j0; y <= j1; y++)
        for (int x = i0; x <= i1; x++) {
          const float wx = (float) x - ax, wy = (float) y - ay, u = clk_clamp((wx * vx + wy * vy) * per, 0, 1);
          // How far, by an eight sided ruler, so the corners stay cut
          const float dx = fabsf(wx - vx * u), dy = fabsf(wy - vy * u);
          const float side = dx > dy ? dx : dy, slant = (dx + dy) * 0.7071f, d = (side > slant ? side : slant) * 16;
          uint8_t &o = out[y * w + x];
          if (d < o)
            o = (uint8_t) d;
        }
    }
  }
}

// A black team's jersey is very dark gray: black would leave the LEDs off.
// ClkNow::team holds this for those teams.
constexpr uint32_t kClkBlackCloth = 0x34343A;
// Black, or so near it that only a gray is left (Iowa, the Bruins). A dark
// navy or green has a color to show, so it isn't one.
inline bool clk_black_team(uint32_t rgb) {
  const uint32_t r = rgb >> 16 & 0xFF, g = rgb >> 8 & 0xFF, b = rgb & 0xFF;
  const uint32_t hi = r > g ? (r > b ? r : b) : (g > b ? g : b), lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
  return hi <= 0x38 && hi - lo <= 0x10;
}

// What a jersey is sewn from. A light cloth takes dark numbers.
struct ClkKit {
  uint32_t cloth, number, border;
};
inline ClkKit clk_kit(uint32_t team) {
  if (team == kClkBlackCloth)
    return {kClkBlackCloth, 0xFFFFFF, 0x808088};
  const uint32_t rgb = team != 0 ? team : 0x2F6FE0;
  const float lum = 0.30f * (float) (rgb >> 16 & 0xFF) + 0.59f * (float) (rgb >> 8 & 0xFF) + 0.11f * (float) (rgb & 0xFF);
  if (lum > 140)
    return {clk_mix_rgb(rgb, 0, 0.10f), 0x0A0A10, 0xFFFFFF};
  return {clk_mix_rgb(rgb, 0, 0.30f), 0xFFFFFF, clk_mix_rgb(rgb, 0, 0.86f)};
}

inline void clk_team_back(ClkFrame &f, const ClkTeamLay &l, const ClkNow &t, const ClkKit &c) {
  const bool big = f.h >= 128;
  const float cx = (float) (f.w - 1) / 2;
  for (int y = 0; y < f.h; y++)
    for (int x = 0; x < f.w; x++) {
      // Soft folds down the cloth, and the holes of the mesh
      const float fold = sinf((float) x * 0.075f + 1.3f * sinf((float) y * 0.035f + (float) x * 0.02f));
      float v = 0.86f + 0.17f * fold - 0.14f * (float) y / (float) f.h;
      if (y % 2 == 0 && (x + y) % 4 == 0)
        v *= 0.74f;
      uint32_t p = clk_mix_rgb(0, c.cloth, v);
      if (big) {
        // The collar
        const float dx = ((float) x - cx) / 30, dy = ((float) y + 3) / 15, ring = sqrtf(dx * dx + dy * dy);
        if (ring < 1.0f)
          p = ring < 0.72f ? 0x000000 : ring < 0.86f ? c.number : c.border;
      }
      clk_px(f, x, y, p);
    }
  // The hem: two stripes with the date over them
  char s[24];
  const int hem = big ? 118 : f.h - 3;
  if (big) {
    clk_rect(f, 0, hem, f.w - 1, hem + 1, c.number);
    clk_rect(f, 0, hem + 2, f.w - 1, hem + 2, c.border);
  }
  clk_text_mid(f, f.w / 2, l.name, clk_day(t.wday), c.number, l.name_font);
  snprintf(s, sizeof(s), "%s %d %s", clk_month(t.month), t.mday, t.ampm());
  clk_text_mid(f, f.w / 2, l.date, s, c.number, l.date_font);
}

// One digit on the cloth, a from 0 to 1 how far down it is pressed on, and
// `shine` the column the light is at
inline void clk_team_digit(ClkFrame &f, const ClkKeep &k, const ClkTeamLay &l, const ClkKit &c, int x0, int was, int is,
                           float a, float shine) {
  const ClkDigits &g = k.digits;
  const int down = a >= 1 ? g.h : (int) (a * (float) g.h);
  for (int y = 0; y < g.h; y++) {
    const int digit = y < down ? is : was;
    if (digit < 0)
      continue;
    const uint8_t *d = g.at(digit) + y * g.w;
    for (int x = 0; x < g.w; x++) {
      const float at = (float) d[x] / 16.0f;
      if (at > l.r + l.edge + 0.5f)
        continue;
      uint32_t rgb = c.number;
      // The stitches just inside the edge, where they can be seen
      if (l.r > 3.5f && fabsf(at - (l.r - 1.1f)) < 0.5f && (x + y) % 4 < 2)
        rgb = clk_mix_rgb(rgb, c.cloth, 0.45f);
      const float light = clk_clamp(1 - fabsf((float) (x0 + x) + (float) y * 0.5f - shine) / 7.0f, 0, 1);
      rgb = clk_mix_rgb(c.border, rgb, clk_cover(at - l.r));
      if (light > 0)
        rgb = clk_mix_rgb(rgb, at < l.r ? clk_mix_rgb(c.cloth, 0xFFFFFF, 0.45f) : 0xFFFFFF, light * 0.8f);
      if (a < 1 && y >= down - 2 && y < down)
        rgb = 0xFFFFFF;
      clk_over(f, x0 + x, l.y0 + y, rgb, clk_cover(at - l.r - l.edge));
    }
  }
}

constexpr uint32_t kClkPressMs = 420, kClkShineMs = 900;

inline uint32_t clk_team(ClkFrame &f, ClkKeep &k, const ClkNow &t) {
  const ClkTeamLay l = clk_team_size(f);
  const ClkKit c = clk_kit(t.team);
  const int key = (t.mday * 4 + (t.hour >= 12) * 2 + (t.hour12() < 10)) ^ (int) (t.team << 7);
  const bool redo = k.fresh || k.back_key != key;
  if (k.fresh)
    clk_block_make(k.digits, l.dw - 1, l.dh, l.r + l.edge);
  clk_turn(k, t);
  if (redo) {
    clk_team_back(f, l, t, c);
    const float cx = (float) clk_team_x(l, t, 2) - (float) l.gap / 2 - 1, r = l.r * 0.95f;
    for (const float at : {0.32f, 0.68f}) {
      const int cy = l.y0 + (int) ((float) l.dh * at), n = (int) (r + 0.5f);
      const int m = (int) (l.edge + 0.5f), x = (int) (cx + 0.5f);
      clk_rect(f, x - n - m, cy - n - m, x + n + m, cy + n + m, c.border);
      clk_rect(f, x - n, cy - n, x + n, cy + n, c.number);
    }
    clk_back_save(f, k);
    k.back_key = key;
  }
  // The light, from the left of the first digit to the right of the last
  const uint32_t into = (uint32_t) (t.second % 15) * 1000 + (t.ms - t.sec_ms);
  const bool shining = into >= 1000 && into < 1000 + kClkShineMs;
  const float shine = shining ? clk_mix(-10, (float) f.w + (float) l.dh / 2 + 10, (float) (into - 1000) / (float) kClkShineMs) : -1000;
  const bool settle = into >= 1000 && into < 1000 + kClkShineMs + 3 * kClkFrameMs;
  bool moving = settle;
  for (int i = 0; i < 4; i++) {
    const uint32_t since = t.ms - k.turned[i];
    if (!redo && !settle && since >= kClkPressMs + 3 * kClkFrameMs)
      continue;
    moving = moving || since < kClkPressMs + kClkFrameMs;
    const int x0 = clk_team_x(l, t, i);
    clk_back_box(f, k, x0, l.y0, x0 + l.dw - 2, l.y0 + l.dh - 1);
    clk_team_digit(f, k, l, c, x0, k.from[i], k.to[i], clk_turning(k, t, i, kClkPressMs), shine);
  }
  // The minute so far, on the hem
  const int bar = f.h >= 128 ? 3 : f.w < 128 ? 1 : 2, len = f.w * (t.second + 1) / 60, y1 = f.h - 1;
  clk_rect(f, 0, y1 - bar + 1, len - 1, y1, c.number);
  clk_rect(f, len, y1 - bar + 1, f.w - 1, y1, clk_mix_rgb(0, c.cloth, 0.35f));
  return clk_next(moving, t);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
