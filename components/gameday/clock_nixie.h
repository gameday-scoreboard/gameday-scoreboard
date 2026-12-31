// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Clock's Nixie look: each digit a glowing wire in a glass tube, as in the
// numeral tubes clocks and instruments had before LEDs. The digits that are off
// aren't drawn: they made the time harder to read. A digit fades into the next
// one. On the hour every tube runs through its digits, which is how those
// clocks kept the digits that are seldom lit from wearing out. A 128x128
// screen has the wooden case they stood on too.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "clock_ink.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

struct ClkNixieLay {
  int n;        // tubes: 4, or 6 with the seconds
  int tw, th;   // a tube, its base included
  int x0, y0;   // the first tube
  int gap;      // the colon's room between pairs
  int base;     // the base's height
};

inline ClkNixieLay clk_nixie_lay(const ClkFrame &f, bool wx) {
  // Shorter tubes over a line of text
  if (wx && f.w == 128 && f.h < 128)
    return {4, 29, 54, 1, 0, 10, 4};
  if (wx && f.w == 192)
    return {6, 28, 54, 1, 0, 11, 4};
  if (f.w < 128)
    return {4, 15, 54, 0, 0, 4, 4};
  if (f.h >= 128)
    return {4, 29, 76, 1, 5, 10, 6};  // on a case, below
  if (f.w < 192)
    return {4, 29, 64, 1, 0, 10, 6};
  if (f.w < 256)
    return {6, 28, 64, 1, 0, 11, 6};
  return {6, 29, 64, 2, 0, 12, 6};
}
inline int clk_nixie_x(const ClkNixieLay &l, int i) {
  return l.x0 + i * l.tw + (i / 2) * l.gap;
}

// The wooden case the tubes stand on where the screen is square, with the
// date on a dark plate let into its front.
inline void clk_nixie_case(ClkFrame &f, int y0) {
  for (int y = y0; y < f.h; y++)
    for (int x = 0; x < f.w; x++) {
      const float in = clk_cover(clk_box_d((float) x, (float) y, 0, (float) y0, (float) (f.w - 1), (float) (f.h - 1), 3));
      const int j = y - y0;
      // The grain: long waves along the wood, and a top edge that takes the tubes' light
      const float grain = sinf((float) y * 1.15f + 2.2f * sinf((float) x * 0.045f + (float) y * 0.13f));
      const float v = (j < 2 ? 1.75f : 1.0f - 0.45f * (float) j / (float) (f.h - y0)) * (1 + 0.16f * grain);
      uint32_t c = clk_rgb(74 * v, 34 * v, 13 * v);
      const float plate = clk_box_d((float) x, (float) y, 14, (float) (y0 + 5), (float) (f.w - 15), (float) (f.h - 5), 2);
      c = clk_mix_rgb(c, 0x8A5A20, clk_cover(plate));
      c = clk_mix_rgb(c, 0x0A0503, clk_cover(plate + 1));
      clk_over(f, x, y, c, in);
    }
}

// An empty tube: dark glass with light along its edges and a streak down
// the left, and its base.
inline void clk_nixie_tube(ClkFrame &f, const ClkNixieLay &l, int x0, int y0) {
  const int w = l.tw - 1, glass = l.th - l.base;
  const float r = (float) w * 0.42f;
  for (int y = 0; y < glass; y++)
    for (int x = 0; x < w; x++) {
      const float d = clk_box_d((float) x, (float) y, 0, 0, (float) (w - 1), (float) (glass + 20), r);
      const float in = clk_cover(d);
      if (in <= 0)
        continue;
      const float u = (float) x / (float) (w - 1), edge = clk_clamp(1 + d / 2.4f, 0, 1);
      float v = 9 + 62 * edge * edge * (u < 0.5f ? 1.0f : 0.72f);
      if (y < glass / 3)
        v += 26 * edge * (1 - (float) y / (float) (glass / 3));
      clk_over(f, x0 + x, y0 + y, clk_rgb(v * 0.98f, v * 0.86f, v * 0.92f), in);
    }
  // The base, and the ring where the glass goes in
  for (int y = glass; y < l.th; y++)
    for (int x = 0; x < w; x++) {
      const float u = ((float) x + 0.5f) / (float) w * 2 - 1, round = sqrtf(1 - u * u * 0.94f);
      const bool ring = y == glass;
      const float v = (ring ? 118.0f : 58.0f - 5.0f * (float) (y - glass)) * round;
      clk_px(f, x0 + x, y0 + y, clk_rgb(v, v * 0.74f, v * 0.5f));
    }
}

inline void clk_nixie_back(ClkFrame &f, const ClkNixieLay &l, const ClkNow &t) {
  clk_clear(f);
  // The tubes are all alike: one drawn, the rest copied from it
  const int x0 = clk_nixie_x(l, 0);
  clk_nixie_tube(f, l, x0, l.y0);
  for (int y = l.y0; y < l.y0 + l.th; y++)
    for (int i = 1; i < l.n; i++)
      memcpy(f.px + y * f.stride + clk_nixie_x(l, i), f.px + y * f.stride + x0, (size_t) (l.tw - 1) * 2);
  constexpr uint32_t kText = 0xE07018, kSoft = 0x9C4A10;
  char s[24];
  if (f.w < 128 && t.wx) {
    clk_wx_narrow(f, 56, t, kText, kText);
  } else if (f.w < 128) {
    clk_date(s, sizeof(s), t);
    clk_text(f, 1, 56, s, kText, ClkFont::F8);
    clk_text(f, 54, 56, t.ampm(), kSoft, ClkFont::F8);
  } else if (f.h >= 128) {
    const int y0 = l.y0 + l.th;
    clk_nixie_case(f, y0);
    clk_text_mid(f, 64, y0 + 7, clk_day(t.wday), kText, ClkFont::F16);
    snprintf(s, sizeof(s), "%s %d %s", clk_month(t.month), t.mday, t.ampm());
    if (t.wx) {
      clk_rect(f, 16, y0 + 7, f.w - 17, f.h - 7, 0x0A0503);
      clk_date(s, sizeof(s), t);
      clk_text_mid(f, 64, y0 + 7, s, kText, ClkFont::F16);
      clk_wx_line(f, 64, y0 + 24, t.ampm(), t, kText, ClkFont::F16, kText);
    } else {
      clk_text_mid(f, 64, y0 + 24, s, kText, ClkFont::F16);
    }
  } else if (t.wx && f.w < 256) {
    clk_date(s, sizeof(s), t, f.w >= 192);
    clk_text(f, 1, 56, s, kText, ClkFont::F8);
    clk_text(f, f.w - 10, 56, t.ampm(), kSoft, ClkFont::F8);
    clk_wx(f, f.w < 192 ? 70 : 120, 56, t, kText, ClkFont::F8, kText);
  } else if (f.w < 256) {
    // Between the hour and the minute, under the colon
    clk_text(f, clk_nixie_x(l, 1) + l.tw, 55, t.ampm(), kSoft, ClkFont::F8);
  } else {
    const int cx = 231;
    snprintf(s, sizeof(s), "%.3s", clk_day(t.wday));
    // Three lines beside the tubes, or four with the weather
    const int y = t.wx ? 0 : 2, dy = t.wx ? 16 : 22;
    clk_text_mid(f, cx, y, s, kText, ClkFont::F16);
    snprintf(s, sizeof(s), "%s %d", clk_month(t.month), t.mday);
    clk_text_mid(f, cx, y + dy, s, kText, ClkFont::F16);
    clk_text_mid(f, cx, y + 2 * dy, t.ampm(), kSoft, ClkFont::F16);
    if (t.wx)
      clk_wx_mid(f, cx, 48, t, kText, ClkFont::F16, kText);
  }
}

// The light of a wire, by how far a pixel is from its middle: near white in
// the wire, orange round it, a red haze that fills the glass.
inline void clk_nixie_lut(ClkKeep &k, float r) {
  for (int i = 0; i < 256; i++) {
    const float d = (float) i / 16.0f, core = clk_clamp(r + 0.55f - d, 0, 1);
    const float o = d > r ? d - r : 0, near = expf(-o / (r * 1.5f)), far = expf(-o / (r * 5.0f));
    k.lut[i] = clk_rgb(255 * core + 185 * near + 64 * far, 138 * core + 46 * near + 11 * far,
                       46 * core + 3 * near + 1.0f * far);
  }
}

inline void clk_nixie_light(ClkFrame &f, const ClkKeep &k, const ClkNixieLay &l, int x0, int y0, int digit, float a) {
  if (digit < 0 || a <= 0)
    return;
  const ClkDigits &g = k.digits;
  const uint8_t *d = g.at(digit);
  const int glass = l.th - l.base;
  for (int y = 0; y < glass; y++)
    for (int x = 0; x < g.w; x++) {
      if (clk_box_d((float) x, (float) y, 0, 0, (float) (g.w - 1), (float) (glass + 20), (float) g.w * 0.42f) > 0)
        continue;
      const uint32_t c = k.lut[d[y * g.w + x]];
      clk_add(f, x0 + x, y0 + y, a * (float) (c >> 16 & 0xFF), a * (float) (c >> 8 & 0xFF), a * (float) (c & 0xFF));
    }
  // On the base's ring, brightest in the middle
  for (int x = 1; x + 1 < g.w; x++) {
    const float u = (float) x / (float) (g.w - 1) * 2 - 1, v = a * (1 - u * u);
    clk_add(f, x0 + x, y0 + glass, 110 * v, 38 * v, 4 * v);
    clk_add(f, x0 + x, y0 + glass + 1, 50 * v, 16 * v, 2 * v);
  }
}

constexpr uint32_t kClkNixieFade = 260;   // one digit into the next
constexpr uint32_t kClkNixieRun = 1800;   // the run through the digits on the hour

inline uint32_t clk_nixie(ClkFrame &f, ClkKeep &k, const ClkNow &t) {
  const ClkNixieLay l = clk_nixie_lay(f, t.wx);
  const int glass = l.th - l.base, day = t.day();
  const bool fresh = k.fresh;
  if (fresh) {
    const float r = (float) l.tw * 0.036f;
    clk_digits_make(k.digits, l.tw - 1, glass, (float) l.tw * 0.24f, (float) glass * 0.13f);
    clk_nixie_lut(k, r < 0.62f ? 0.62f : r);
  }
  clk_turn(k, t);
  const bool redo = fresh || k.back_key != day;
  if (redo) {
    clk_nixie_back(f, l, t);
    clk_back_save(f, k);
    k.back_key = day;
  }
  // The hour's last digit changes only on the hour
  const uint32_t run = t.ms - k.turned[1];
  const bool running = run < kClkNixieRun;
  bool moving = running;
  for (int i = 0; i < l.n; i++) {
    const float p = clk_turning(k, t, i, kClkNixieFade);
    if (k.settled[i] && !running && !redo)
      continue;
    const int x0 = clk_nixie_x(l, i), y0 = l.y0;
    clk_back_box(f, k, x0, y0, x0 + l.tw - 2, y0 + l.th - 1);
    if (running && run + (uint32_t) (l.n - 1 - i) * 120 < kClkNixieRun) {
      clk_nixie_light(f, k, l, x0, y0, (int) ((run / 90 + (uint32_t) i * 3) % 10), 1);
    } else {
      if (p < 1)
        clk_nixie_light(f, k, l, x0, y0, k.from[i], 1 - p);
      clk_nixie_light(f, k, l, x0, y0, k.to[i], p);
    }
    k.settled[i] = p >= 1 && !running;
    moving = moving || !k.settled[i];
  }
  // The colon: two neon lamps that breathe once every two seconds
  const float in = clk_clamp((float) (t.ms - t.sec_ms) / 300.0f, 0, 1);
  const float a = t.second % 2 == 0 ? clk_mix(0.45f, 1, in) : clk_mix(1, 0.45f, in);
  moving = moving || in < 1;
  for (int c = 1; c < l.n / 2; c++) {
    const int x1 = clk_nixie_x(l, 2 * c), x0 = x1 - l.gap - 1;
    clk_back_box(f, k, x0, l.y0 + glass / 4, x1 - 1, l.y0 + glass - glass / 8 - 4);
    const float cx = (float) (x0 + x1 - 1) / 2, r = l.gap < 8 ? 0.7f : 1.5f;
    for (const float cy : {(float) l.y0 + (float) glass * 0.38f, (float) l.y0 + (float) glass * 0.62f})
      for (int y = (int) cy - 5; y <= (int) cy + 6; y++)
        for (int x = x0; x < x1; x++) {
          const float dx = (float) x - cx, dy = (float) y - cy, d = sqrtf(dx * dx + dy * dy);
          const float core = clk_cover(d - r), halo = expf(-(d > r ? d - r : 0) / 1.4f);
          clk_add(f, x, y, a * (255 * core + 120 * halo), a * (130 * core + 34 * halo), a * (40 * core + 3 * halo));
        }
  }
  return clk_next(moving, t);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
