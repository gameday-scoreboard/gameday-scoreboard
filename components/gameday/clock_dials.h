// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Clock's two analog looks. Wall clock: a cream dial with black hands
// and a red second hand, beside a page of a wall calendar. Night dial: a
// black dial whose marks and hands glow green, with little light in all, for
// a dark room. The second hand steps once a second and settles, as a quartz
// clock's does.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "clock_ink.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

struct ClkDial {
  float cx, cy, r;
};
inline ClkDial clk_dial(const ClkFrame &f) {
  const float r = (float) f.h / 2 - 0.5f;
  // On a strip the dial sits at the left, its date beside it
  const float cx = f.w < 192 ? r : f.w < 256 ? r + 14 : r + 24;
  return {cx, r, r};
}

inline void clk_polar(const ClkDial &d, float turn, float at, float &x, float &y) {
  const float a = turn * 6.2831853f;
  x = d.cx + sinf(a) * at * d.r;
  y = d.cy - cosf(a) * at * d.r;
}
inline void clk_hand(ClkFrame &f, const ClkDial &d, float turn, float from, float to, float ra, float rb, uint32_t rgb,
                     float a = 1, float off = 0) {
  float x0, y0, x1, y1;
  clk_polar(d, turn, from, x0, y0);
  clk_polar(d, turn, to, x1, y1);
  clk_line(f, x0 + off, y0 + off, x1 + off, y1 + off, ra, rb, rgb, a);
}

// The second hand's place: it leaves for the next mark as the second turns,
// goes a little past it and settles.
constexpr uint32_t kClkTickMs = 200;
inline float clk_second_turn(const ClkNow &t) {
  const float p = clk_clamp((float) (t.ms - t.sec_ms) / (float) kClkTickMs, 0, 1), q = p - 1;
  const float step = 1 + 2.7f * q * q * q + 1.7f * q * q;
  return ((float) t.second - 1 + step) / 60.0f;
}
inline float clk_minute_turn(const ClkNow &t) { return ((float) t.minute + (float) t.second / 60.0f) / 60.0f; }
inline float clk_hour_turn(const ClkNow &t) { return ((float) (t.hour % 12) + (float) t.minute / 60.0f) / 12.0f; }

// The wall clock's marks. The small dial has its numbers at 12, 3, 6 and 9
// in place of marks.
inline void clk_marks(ClkFrame &f, const ClkDial &d, float out, uint32_t rgb, uint32_t dim) {
  const bool big = d.r > 40;
  for (int m = 0; m < 60; m++) {
    if (!big && m % 15 == 0)
      continue;
    const float turn = (float) m / 60.0f;
    if (m % 5 == 0) {
      const bool quarter = m % 15 == 0;
      clk_hand(f, d, turn, out - (big ? (quarter ? 0.12f : 0.09f) : 0.12f), out, big ? 1.5f : 0.75f, big ? 1.5f : 0.75f, rgb);
    } else if (big) {
      clk_hand(f, d, turn, out - 0.02f, out, 0.6f, 0.6f, dim);
    }
  }
}

// The date in the corners a round dial leaves on a square screen, where no
// hand covers it
inline void clk_corners(ClkFrame &f, const ClkNow &t, uint32_t rgb, uint32_t soft) {
  char s[8];
  snprintf(s, sizeof(s), "%.3s", clk_day(t.wday));
  clk_text(f, 1, 1, s, rgb, ClkFont::F12);
  if (t.wx)
    clk_temp(f, f.w - 1 - clk_temp_w(t.temp, ClkFont::F12), 1, t.temp, rgb, ClkFont::F12);
  else
    clk_text(f, f.w - 13, 1, t.ampm(), soft, ClkFont::F12);
  clk_text(f, 1, f.h - 13, clk_month(t.month), rgb, ClkFont::F12);
  snprintf(s, sizeof(s), "%d", t.mday);
  clk_text(f, f.w - 1 - clk_text_w(s, ClkFont::F12), f.h - 13, s, rgb, ClkFont::F12);
}

// ---- Wall clock ------------------------------------------------------------

// A page of a wall calendar: the month on red, the day of the month, and the
// day of the week under it.
inline void clk_calendar(ClkFrame &f, ClkKeep &k, const ClkNow &t, int x0, int y0, int w, int h) {
  const bool big = h > 60;
  const int head = big ? 19 : 14, foot = big || h < 50 ? 0 : 13;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const float in = clk_cover(clk_box_d((float) x, (float) y, 0, 0, (float) (w - 1), (float) (h - 1), 3));
      const float v = 1 - 0.18f * (float) y / (float) h;
      const uint32_t paper = clk_rgb(196 * v, 190 * v, 172 * v);
      clk_over(f, x0 + x, y0 + y, y < head ? 0xB81C1C : paper, in);
    }
  char s[12];
  const int cx = x0 + w / 2;
  clk_text_mid(f, cx, y0 + (big ? 2 : 1), clk_month(t.month), 0xFFFFFF, big ? ClkFont::F16 : ClkFont::F12);
  const int d1 = t.mday / 10, d2 = t.mday % 10, dw = k.small.w;
  const int y = y0 + head + (h - head - foot - k.small.h) / 2 + (big ? 0 : 1);
  if (d1 > 0) {
    clk_digit(f, k.small, d1, cx - dw, y, big ? 2.4f : 1.5f, 0x141414);
    clk_digit(f, k.small, d2, cx + 1, y, big ? 2.4f : 1.5f, 0x141414);
  } else {
    clk_digit(f, k.small, d2, cx - dw / 2, y, big ? 2.4f : 1.5f, 0x141414);
  }
  if (foot > 0) {
    snprintf(s, sizeof(s), "%.3s", clk_day(t.wday));
    clk_text_mid(f, cx, y0 + h - foot, s, 0x5A1010, ClkFont::F12);
  }
}

// 12, 6 and 9 on the small dial, and 3 where no date takes its place
inline void clk_wall_numbers(ClkFrame &f, const ClkDial &d, bool three) {
  const int c = (int) (d.cx + 0.5f);
  clk_text(f, c - 6, 5, "12", 0x101010, ClkFont::F12);
  clk_text(f, c - 3, f.h - 17, "6", 0x101010, ClkFont::F12);
  clk_text(f, c - 26, f.h / 2 - 6, "9", 0x101010, ClkFont::F12);
  if (three)
    clk_text(f, c + 20, f.h / 2 - 6, "3", 0x101010, ClkFont::F12);
}

inline void clk_wall_back(ClkFrame &f, ClkKeep &k, const ClkNow &t, const ClkDial &d) {
  clk_clear(f);
  const bool big = d.r > 40;
  const float rim = big ? 4.5f : 2.6f;
  for (int y = 0; y < f.h; y++)
    for (int x = (int) (d.cx - d.r); x <= (int) (d.cx + d.r + 1); x++) {
      const float dx = (float) x - d.cx, dy = (float) y - d.cy, at = sqrtf(dx * dx + dy * dy);
      const float in = clk_cover(at - d.r);
      if (in <= 0)
        continue;
      // The dial, a shade darker toward its edge, and a steel rim lit from
      // the top left
      const float v = 1 - 0.16f * (at / d.r) * (at / d.r) - 0.10f * (dx + dy) / (2 * d.r);
      uint32_t c = clk_rgb(206 * v, 198 * v, 176 * v);
      const float lit = 0.5f - 0.5f * (dx + dy) / (at * 1.4142f + 0.01f), turn = (at - (d.r - rim)) / rim;
      const float bevel = turn < 0.45f ? 1 - lit : lit;  // the inner side of the rim faces the other way
      c = clk_mix_rgb(c, clk_rgb(26 + 150 * bevel, 28 + 154 * bevel, 34 + 164 * bevel), clk_cover(d.r - rim - at));
      clk_over(f, x, y, c, in);
    }
  clk_marks(f, d, big ? 0.90f : 0.87f, 0x101010, 0x505050);
  char s[24];
  if (big) {
    // All twelve numbers inside the marks
    for (int n = 1; n <= 12; n++) {
      float x, y;
      clk_polar(d, (float) n / 12.0f, 0.65f, x, y);
      snprintf(s, sizeof(s), n == 10 ? "1O" : "%d", n);  // the font's 0 has a slash
      clk_text(f, (int) lroundf(x - (float) clk_text_w(s, ClkFont::F16) / 2 + 0.5f), (int) lroundf(y - 7.5f), s, 0x101010, ClkFont::F16);
    }
    clk_corners(f, t, 0xC8C0A8, 0x9A9484);
    return;
  }
  if (f.w < 128) {
    clk_wall_numbers(f, d, false);
    // The day of the month in a window at three o'clock
    snprintf(s, sizeof(s), "%d", t.mday);
    const int w = clk_text_w(s, ClkFont::F8) + 1, x1 = (int) (d.cx + d.r * 0.70f);
    clk_rect(f, x1 - w, (int) d.cy - 4, x1, (int) d.cy + 5, 0x202020);
    clk_text(f, x1 - w + 1, (int) d.cy - 3, s, 0xFFFFFF, ClkFont::F8);
    if (t.wx)
      clk_wx_mid(f, (int) (d.cx + 0.5f), (int) d.cy + 6, t, 0x101010, ClkFont::F8, 0x404040);  // on the dial, under the hands
    return;
  }
  clk_wall_numbers(f, d, true);
  const int x0 = (int) (d.cx + d.r) + 1;
  if (f.w < 192) {
    clk_calendar(f, k, t, x0 + 10, 2, 44, t.wx ? 47 : 60);
    if (t.wx) {
      char d[4];
      snprintf(d, sizeof(d), "%.3s", clk_day(t.wday));
      clk_wx_line(f, x0 + 32, 51, d, t, 0xD8D0B8, ClkFont::F12, 0);
    }
    return;
  }
  const int cx = x0 + 14;
  clk_calendar(f, k, t, cx, 2, 44, 60);
  if (f.w >= 256)
    clk_text(f, cx + 56, 14, clk_day(t.wday), 0xD8D0B8, ClkFont::F16);
  // AM or PM, and the weather under it or after it
  const int y = f.w >= 256 ? 34 : t.wx ? 14 : 24;
  clk_text(f, cx + 56, y, t.ampm(), 0x9A9484, ClkFont::F16);
  if (t.wx)
    clk_wx(f, cx + 56 + (f.w < 256 ? 0 : 24), f.w < 256 ? 34 : y, t, 0xD8D0B8, ClkFont::F16, 0);
}

// Hands with the shadow they throw on the dial, then the hands
inline void clk_wall_hands(ClkFrame &f, const ClkDial &d, const ClkNow &t) {
  const bool big = d.r > 40;
  const float hr = clk_hour_turn(t), mn = clk_minute_turn(t), sc = clk_second_turn(t);
  const float hw = big ? 3.4f : 1.95f, mw = big ? 2.5f : 1.4f, sw = big ? 1.0f : 0.62f, off = big ? 2.2f : 1.3f;
  for (int pass = 0; pass < 2; pass++) {
    const float a = pass == 0 ? 0.30f : 1, o = pass == 0 ? off : 0;
    clk_hand(f, d, hr, -0.13f, 0.50f, hw, hw * 0.72f, 0x0C0C0C, a, o);
    clk_hand(f, d, mn, -0.13f, 0.78f, mw, mw * 0.72f, 0x0C0C0C, a, o);
  }
  clk_hand(f, d, sc, -0.24f, 0.84f, sw, sw, 0xDC0C0C);
  clk_disc(f, d.cx, d.cy, big ? 4.0f : 2.3f, 0xDC0C0C);
}

// ---- Night dial ------------------------------------------------------------

constexpr uint32_t kClkLume = 0x6CF0A0, kClkLumeDim = 0x1E6E44;

// The middle of the room beside the dial
inline int clk_night_mid(const ClkFrame &f, const ClkDial &d) {
  const int x0 = (int) (d.cx + d.r) + 1;
  return x0 + (f.w - x0) / 2 + 1;
}

inline void clk_night_back(ClkFrame &f, const ClkNow &t, const ClkDial &d) {
  clk_clear(f);
  const bool big = d.r > 40;
  for (int y = 0; y < f.h; y++)
    for (int x = (int) (d.cx - d.r); x <= (int) (d.cx + d.r + 1); x++) {
      const float dx = (float) x - d.cx, dy = (float) y - d.cy, at = sqrtf(dx * dx + dy * dy);
      const float in = clk_cover(at - d.r), ring = clk_cover(d.r - (big ? 2.4f : 1.4f) - at);
      const float lit = 0.5f - 0.5f * (dx + dy) / (at * 1.4142f + 0.01f);
      const float v = 10 + 12 * (1 - at / d.r);
      clk_over(f, x, y, clk_mix_rgb(clk_rgb(v * 0.4f, v * 0.7f, v * 1.2f), clk_rgb(24 + 56 * lit, 28 + 62 * lit, 36 + 74 * lit), ring), in);
    }
  // Twelve is a pair of bars, three, six and nine bars, the rest dots
  for (int h = 0; h < 12; h++) {
    const float turn = (float) h / 12.0f, w = big ? 2.2f : 1.15f;
    if (h == 0) {
      const float half = (big ? 4.6f : 2.4f) / (6.2831853f * d.r * 0.78f);
      clk_hand(f, d, turn - half, 0.68f, 0.86f, w, w, kClkLume);
      clk_hand(f, d, turn + half, 0.68f, 0.86f, w, w, kClkLume);
    } else if (h % 3 == 0) {
      clk_hand(f, d, turn, 0.68f, 0.86f, w, w, kClkLume);
    } else {
      clk_hand(f, d, turn, 0.80f, 0.80f, big ? 3.6f : 1.75f, big ? 3.6f : 1.75f, kClkLume);
    }
  }
  if (big)
    for (int m = 0; m < 60; m++)
      if (m % 5 != 0)
        clk_hand(f, d, (float) m / 60.0f, 0.92f, 0.94f, 0.6f, 0.6f, kClkLumeDim);
  char s[24];
  if (f.w <= f.h) {
    if (big)
      clk_corners(f, t, 0x3AA06C, 0x3AA06C);
    else if (t.wx)
      clk_wx_mid(f, (int) (d.cx + 0.5f), (int) d.cy + 6, t, 0x3AA06C, ClkFont::F8, 0x3AA06C);
    return;
  }
  // The time in figures beside the dial, for a glance from bed
  const int mid = clk_night_mid(f, d);
  clk_date(s, sizeof(s), t);
  if (f.w < 192) {
    clk_text_mid(f, mid, 37, s, 0x3AA06C, ClkFont::F12);
    if (t.wx)
      clk_wx_line(f, mid, 51, t.ampm(), t, 0x3AA06C, ClkFont::F12, 0x3AA06C);
    else
      clk_text_mid(f, mid, 51, t.ampm(), kClkLumeDim, ClkFont::F12);
    return;
  }
  char line[32];
  snprintf(line, sizeof(line), "%s %s", s, t.ampm());
  if (!t.wx)
    clk_text_mid(f, mid, 47, line, 0x3AA06C, ClkFont::F16);
  else  // smaller words where both don't fit
    clk_wx_line(f, f.w < 256 ? mid - 3 : mid, f.w < 256 ? 49 : 47, line, t, 0x3AA06C,
                f.w < 256 ? ClkFont::F12 : ClkFont::F16, 0x3AA06C, f.w < 256 ? 3 : 0);
}

inline void clk_night_hands(ClkFrame &f, const ClkDial &d, const ClkNow &t) {
  const bool big = d.r > 40;
  const float hw = big ? 4.0f : 2.2f, mw = big ? 3.2f : 1.75f, core = big ? 1.4f : 0.8f;
  const struct {
    float turn, to, w;
  } hands[] = {{clk_hour_turn(t), 0.48f, hw}, {clk_minute_turn(t), 0.76f, mw}};
  for (const auto &h : hands) {
    clk_hand(f, d, h.turn, 0, h.to, h.w + 0.7f, h.w * 0.8f + 0.7f, 0x05080C);  // a dark edge, so the hands part
    clk_hand(f, d, h.turn, 0, h.to, h.w * 0.42f, h.w * 0.42f, 0x9AA4B0);
    clk_hand(f, d, h.turn, 0.18f, h.to, core + 0.35f, core + 0.35f, kClkLume);
  }
  const float sc = clk_second_turn(t);
  clk_hand(f, d, sc, -0.18f, 0.84f, big ? 0.9f : 0.6f, big ? 0.9f : 0.6f, 0xFF7A1A);
  clk_disc(f, d.cx, d.cy, big ? 3.6f : 2.0f, 0xFF7A1A);
}

// The figures beside the night dial, drawn with the minute
inline void clk_night_time(ClkFrame &f, const ClkKeep &k, const ClkNow &t, const ClkDial &d) {
  if (f.w <= f.h)
    return;
  const ClkDigits &g = k.small;
  const int h = t.hour12(), n = h >= 10 ? 4 : 3, colon = g.w / 2, tw = n * (g.w + 1) + colon;
  const int digits[4] = {h / 10, h % 10, t.minute / 10, t.minute % 10};
  const float r = g.h > 26 ? 2.0f : 1.15f;
  int x = clk_night_mid(f, d) - tw / 2;
  const int y = f.w < 192 ? 8 : 3;
  for (int i = 4 - n; i < 4; i++) {
    clk_digit(f, g, digits[i], x, y, r, 0x5CD690);
    x += g.w + 1;
    if (i == 1) {
      clk_disc(f, (float) x + (float) colon / 2 - 1, (float) y + (float) g.h * 0.33f, r, 0x5CD690);
      clk_disc(f, (float) x + (float) colon / 2 - 1, (float) y + (float) g.h * 0.68f, r, 0x5CD690);
      x += colon;
    }
  }
}

inline uint32_t clk_analog(ClkFrame &f, ClkKeep &k, const ClkNow &t, bool night) {
  const ClkDial d = clk_dial(f);
  const int key = night ? t.day() * 1440 + t.hour * 60 + t.minute : t.day();
  if (k.fresh) {
    if (night)
      clk_digits_make(k.small, f.w < 192 ? 13 : f.w < 256 ? 22 : 26, f.w < 192 ? 26 : 40, f.w < 192 ? 2 : 3, f.w < 192 ? 2 : 3);
    else
      clk_digits_make(k.small, f.h >= 128 ? 20 : 17, f.h >= 128 ? 36 : 27, 2, 2);
  }
  if (k.fresh || k.back_key != key) {
    if (night) {
      clk_night_back(f, t, d);
      clk_night_time(f, k, t, d);
    } else {
      clk_wall_back(f, k, t, d);
    }
    clk_back_save(f, k);
    k.back_key = key;
  } else {
    clk_back_box(f, k, (int) (d.cx - d.r), 0, (int) (d.cx + d.r + 1), f.h - 1);
  }
  if (night)
    clk_night_hands(f, d, t);
  else
    clk_wall_hands(f, d, t);
  return clk_next(t.ms - t.sec_ms < kClkTickMs, t);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
