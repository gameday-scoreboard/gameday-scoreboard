// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Clock's Flip look: the hour and the minute on cards cut across the
// middle, whose top half falls to show the next number, as on the split flap
// clocks of the 1970s. With room for them the seconds have a card too.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "clock_ink.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

struct ClkFlipLay {
  int n;       // cards: 2, or 3 with the seconds
  int w, h;    // a card
  int x0, y0, gap;
  int dw;      // a digit's box
  float r;     // half a stroke
};
inline ClkFlipLay clk_flip_lay(const ClkFrame &f) {
  if (f.w < 128)
    return {2, 31, 46, 0, 0, 2, 15, 1.6f};
  if (f.h >= 128)
    return {2, 62, 80, 0, 0, 4, 29, 3.6f};
  if (f.w < 192)
    return {2, 62, 50, 0, 0, 4, 28, 3.0f};
  if (f.w < 256)
    return {3, 62, 50, 0, 0, 3, 28, 3.0f};
  return {3, 64, 64, 0, 0, 3, 29, 3.2f};
}

// A pixel of the card showing v, i across and j down it
inline uint32_t clk_flip_px(const ClkKeep &k, const ClkFlipLay &l, int v, bool pad, int i, int j) {
  const ClkDigits &g = k.digits;
  const int half = l.h / 2;
  // Each half is a little lighter at its top, where the light falls
  const float shade = j < half ? 58 - 24 * (float) j / (float) half : 46 - 22 * (float) (j - half) / (float) half;
  uint32_t c = clk_rgb(shade, shade, shade * 1.08f);
  const int y = j - (l.h - g.h) / 2;
  if (y < 0 || y >= g.h)
    return c;
  const bool two = pad || v >= 10;
  const int x = two ? i - (l.w - 2 * l.dw) / 2 : i - (l.w - l.dw) / 2;
  if (x < 0 || x >= (two ? 2 : 1) * l.dw)
    return c;
  const int digit = two && x < l.dw ? v / 10 : v % 10, gx = two ? x % l.dw : x;
  if (gx >= g.w)
    return c;
  const float d = (float) g.at(digit)[y * g.w + gx] / 16.0f;
  return clk_mix_rgb(c, j < half ? 0xF2ECDC : 0xDCD6C6, clk_cover(d - l.r));
}

constexpr uint32_t kClkFlipMs = 450;

// The card at x0, on its way between two numbers; p is 1 when it is there.
inline void clk_flip_card(ClkFrame &f, const ClkKeep &k, const ClkFlipLay &l, int x0, int from, int to, bool pad,
                          float p) {
  const int half = l.h / 2;
  p = p * p * (1.6f - 0.6f * p);  // it starts slowly and drops
  const bool falling = p < 1, top = p < 0.5f;
  const float open = fabsf(cosf(p * 3.14159265f));
  for (int j = 0; j < l.h; j++)
    for (int i = 0; i < l.w; i++) {
      const float in = clk_cover(clk_box_d((float) i, (float) j, 0, 0, (float) (l.w - 1), (float) (l.h - 1),
                                           l.w < 40 ? 2.5f : 4));
      if (in <= 0)
        continue;
      uint32_t c;
      if (!falling) {
        c = clk_flip_px(k, l, to, pad, i, j);
      } else {
        // What the flap leaves in view: the next number above the hinge,
        // the last one below it, in the flap's shadow
        c = j < half ? clk_flip_px(k, l, to, pad, i, j) : clk_flip_px(k, l, from, pad, i, j);
        const float off = j < half ? (float) (half - 1 - j) : (float) (j - half);
        if (top == (j < half) && open > 0.02f && off / open < (float) half) {
          const int src = (int) (off / open);
          c = top ? clk_flip_px(k, l, from, pad, i, half - 1 - src) : clk_flip_px(k, l, to, pad, i, half + src);
          c = clk_mix_rgb(c, top ? 0x000000 : 0xFFFFFF, top ? 0.55f * (1 - open) : 0.16f * (1 - open));
        } else if (j < half) {
          c = clk_mix_rgb(c, 0, 0.55f * (top ? open : 0));
        } else {
          c = clk_mix_rgb(c, 0, 0.5f * (top ? 1 - open : 1.0f));
        }
      }
      if (j == half - 1)
        c = 0x000000;  // the cut
      if (j >= half - 3 && j <= half + 1 && (i < 2 || i >= l.w - 2))
        c = 0x6A6A70;  // the hinge pins
      clk_px(f, x0 + i, l.y0 + j, in >= 1 ? c : clk_mix_rgb(0, c, in));
    }
}

inline uint32_t clk_flip(ClkFrame &f, ClkKeep &k, const ClkNow &t) {
  const ClkFlipLay l = clk_flip_lay(f);
  const int now[3] = {t.hour12(), t.minute, t.second}, day = t.day();
  const bool fresh = k.fresh;
  if (fresh)
    clk_digits_make(k.digits, l.dw - 1, l.h - (f.w < 128 ? 8 : f.h >= 128 ? 18 : 8), l.r + 0.8f, l.r + 0.8f);
  if (fresh || k.back_key != day) {
    // The words round the cards
    clk_clear(f);
    char s[24];
    clk_date(s, sizeof(s), t);
    constexpr uint32_t kText = 0xB4B0A6;
    if (f.w < 128 && t.wx) {
      clk_wx_narrow(f, 52, t, kText, 0);
    } else if (f.w < 128) {
      clk_text(f, 0, 52, s, kText, ClkFont::F8);
      clk_text(f, 54, 52, t.ampm(), kText, ClkFont::F8);
    } else if (f.h >= 128) {
      clk_text_mid(f, 64, 88, clk_day(t.wday), kText, ClkFont::F16);
      if (t.wx) {
        clk_rect(f, 0, 84, f.w - 1, f.h - 1, 0);
        snprintf(s, sizeof(s), "%.3s %s %d %s", clk_day(t.wday), clk_month(t.month), t.mday, t.ampm());
        clk_text_mid(f, 64, 87, s, kText, ClkFont::F16);
        clk_wx_big(f, 64, 108, t, kText);
      } else {
        snprintf(s, sizeof(s), "%s %d  %s", clk_month(t.month), t.mday, t.ampm());
        clk_text_mid(f, 64, 107, s, kText, ClkFont::F16);
      }
    } else if (f.w < 256) {
      clk_date(s, sizeof(s), t, f.w >= 192);
      clk_text(f, 2, 52, s, kText, ClkFont::F12);
      clk_text(f, f.w - 14, 52, t.ampm(), kText, ClkFont::F12);
      if (t.wx)
        clk_wx(f, f.w < 192 ? 75 : 120, 52, t, kText, ClkFont::F12, 0);
    } else {
      snprintf(s, sizeof(s), "%.3s", clk_day(t.wday));
      // Three lines beside the cards, or four with the weather
      const int y = t.wx ? 0 : 4, dy = t.wx ? 16 : 20;
      clk_text_mid(f, 228, y, s, kText, ClkFont::F16);
      snprintf(s, sizeof(s), "%s %d", clk_month(t.month), t.mday);
      clk_text_mid(f, 228, y + dy, s, kText, ClkFont::F16);
      clk_text_mid(f, 228, y + 2 * dy, t.ampm(), kText, ClkFont::F16);
      if (t.wx)
        clk_wx_mid(f, 228, 48, t, kText, ClkFont::F16, 0);
    }
    k.back_key = day;
    for (int i = 0; i < 3; i++) {
      if (fresh) {
        k.from[i] = k.to[i] = now[i];
        k.turned[i] = t.ms - 60000;
        k.settled[i] = true;  // the card below is its last step
      }
      if (i < l.n)
        clk_flip_card(f, k, l, l.x0 + i * (l.w + l.gap), k.to[i], k.to[i], i > 0, 1);
    }
  }
  bool moving = false;
  for (int i = 0; i < l.n; i++) {
    if (now[i] != k.to[i]) {
      k.from[i] = k.to[i];
      k.to[i] = now[i];
      k.turned[i] = t.sec_ms;
      k.settled[i] = false;
    }
    if (k.settled[i])
      continue;
    const float p = clk_turning(k, t, i, kClkFlipMs);
    clk_flip_card(f, k, l, l.x0 + i * (l.w + l.gap), k.from[i], k.to[i], i > 0, p);
    k.settled[i] = p >= 1;
    moving = moving || !k.settled[i];
  }
  return clk_next(moving, t);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
