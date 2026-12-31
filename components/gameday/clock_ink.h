// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What the Clock page's looks (clock_looks.h) are drawn with: smooth edged
// shapes, and digits of any size. A digit is a few strokes (kClkDigits), so
// one small table makes the nixie's thin wires, the flip cards' numbers and
// the big plain ones at every screen size, with no font for each. For a size
// in use each digit is kept as a picture of how far every pixel is
// from its stroke (ClkDigits, in PSRAM), which gives an edge, an outline and
// a glow alike.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "pixel_font.h"
#include "psram.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// The picture a look draws, RGB565, `stride` pixels from one row to the next.
struct ClkFrame {
  int w{128}, h{64};
  uint16_t *px{nullptr};
  int stride{128};
};

inline float clk_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float clk_mix(float a, float b, float t) { return a + (b - a) * t; }

inline uint32_t clk_rgb(float r, float g, float b) {
  return ((uint32_t) clk_clamp(r, 0, 255) << 16) | ((uint32_t) clk_clamp(g, 0, 255) << 8) |
         (uint32_t) clk_clamp(b, 0, 255);
}
// a toward b, t from 0 to 1
inline uint32_t clk_mix_rgb(uint32_t a, uint32_t b, float t) {
  t = clk_clamp(t, 0, 1);
  return clk_rgb(clk_mix((float) (a >> 16 & 0xFF), (float) (b >> 16 & 0xFF), t),
                 clk_mix((float) (a >> 8 & 0xFF), (float) (b >> 8 & 0xFF), t),
                 clk_mix((float) (a & 0xFF), (float) (b & 0xFF), t));
}

inline uint16_t clk_565(uint32_t rgb) {
  return (uint16_t) (((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}
inline uint32_t clk_888(uint16_t c) {
  const uint32_t r = c >> 11, g = c >> 5 & 0x3F, b = c & 0x1F;
  return ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

inline void clk_px(ClkFrame &f, int x, int y, uint32_t rgb) {
  if (x >= 0 && y >= 0 && x < f.w && y < f.h)
    f.px[y * f.stride + x] = clk_565(rgb);
}
// rgb over what is there, a from 0 to 1
inline void clk_over(ClkFrame &f, int x, int y, uint32_t rgb, float a) {
  if (a <= 0.004f || x < 0 || y < 0 || x >= f.w || y >= f.h)
    return;
  uint16_t &p = f.px[y * f.stride + x];
  p = a >= 0.996f ? clk_565(rgb) : clk_565(clk_mix_rgb(clk_888(p), rgb, a));
}
// Light added to what is there
inline void clk_add(ClkFrame &f, int x, int y, float r, float g, float b) {
  if (x < 0 || y < 0 || x >= f.w || y >= f.h)
    return;
  uint16_t &p = f.px[y * f.stride + x];
  const uint32_t c = clk_888(p);
  p = clk_565(clk_rgb((float) (c >> 16 & 0xFF) + r, (float) (c >> 8 & 0xFF) + g, (float) (c & 0xFF) + b));
}

inline void clk_rect(ClkFrame &f, int x0, int y0, int x1, int y1, uint32_t rgb) {
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      clk_px(f, x, y, rgb);
}
inline void clk_clear(ClkFrame &f) { clk_rect(f, 0, 0, f.w - 1, f.h - 1, 0); }

// How much of a pixel d from a shape's edge is inside it (d under 0 inside)
inline float clk_cover(float d) { return clk_clamp(0.5f - d, 0, 1); }

// How far px, py is from the line a to b, and how far along it, 0 to 1
inline float clk_seg(float px, float py, float ax, float ay, float bx, float by, float &along) {
  const float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
  const float l = vx * vx + vy * vy;
  const float t = l > 0 ? clk_clamp((wx * vx + wy * vy) / l, 0, 1) : 0;
  along = t;
  const float dx = wx - vx * t, dy = wy - vy * t;
  return sqrtf(dx * dx + dy * dy);
}

// A line with round ends, `ra` and `rb` its half widths at its two ends.
// Coordinates are pixel centers: 0, 0 is the middle of the first pixel.
inline void clk_line(ClkFrame &f, float ax, float ay, float bx, float by, float ra, float rb, uint32_t rgb,
                     float a = 1) {
  const float r = (ra > rb ? ra : rb) + 1;
  const int x0 = (int) floorf((ax < bx ? ax : bx) - r), x1 = (int) ceilf((ax > bx ? ax : bx) + r);
  const int y0 = (int) floorf((ay < by ? ay : by) - r), y1 = (int) ceilf((ay > by ? ay : by) + r);
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float t;
      const float d = clk_seg((float) x, (float) y, ax, ay, bx, by, t);
      clk_over(f, x, y, rgb, a * clk_cover(d - clk_mix(ra, rb, t)));
    }
}

inline void clk_disc(ClkFrame &f, float cx, float cy, float r, uint32_t rgb, float a = 1) {
  clk_line(f, cx, cy, cx, cy, r, r, rgb, a);
}

// How far x, y is outside a box with round corners (under 0 inside)
inline float clk_box_d(float x, float y, float x0, float y0, float x1, float y1, float r) {
  const float qx = fabsf(x - (x0 + x1) / 2) - (x1 - x0) / 2 + r, qy = fabsf(y - (y0 + y1) / 2) - (y1 - y0) / 2 + r;
  const float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
  const float in = qx > qy ? qx : qy;
  return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

// ---- Digits ----------------------------------------------------------------

// One stroke, in a box 60 wide and 100 tall. A line from a, b to c, d, or
// part of an ellipse: its middle a, b, its half width and height c, d, from
// `from` to `to` degrees (0 right, 90 down).
struct ClkStroke {
  uint8_t digit;
  int8_t line;  // 1 a line
  int16_t a, b, c, d, from, to;
};
inline constexpr ClkStroke kClkDigits[] = {
    {0, 0, 30, 30, 30, 30, 180, 360},  {0, 1, 60, 30, 60, 70, 0, 0},     {0, 0, 30, 70, 30, 30, 0, 180},
    {0, 1, 0, 70, 0, 30, 0, 0},        {1, 1, 14, 19, 36, 0, 0, 0},      {1, 1, 36, 0, 36, 100, 0, 0},
    {2, 0, 30, 29, 29, 29, 188, 390},  {2, 1, 55, 43, 1, 100, 0, 0},     {2, 1, 1, 100, 60, 100, 0, 0},
    {3, 0, 29, 25, 27, 25, 195, 450},  {3, 0, 29, 74, 30, 26, 270, 525}, {4, 1, 46, 100, 46, 0, 0, 0},
    {4, 1, 46, 0, 0, 70, 0, 0},        {4, 1, 0, 70, 60, 70, 0, 0},      {5, 1, 55, 0, 9, 0, 0, 0},
    {5, 1, 9, 0, 5, 46, 0, 0},         {5, 0, 29, 68, 31, 32, 222, 512}, {6, 0, 30, 69, 30, 31, 0, 360},
    {6, 0, 62, 69, 62, 69, 180, 254},  {7, 1, 0, 0, 60, 0, 0, 0},        {7, 1, 60, 0, 20, 100, 0, 0},
    {8, 0, 30, 25, 26, 25, 0, 360},    {8, 0, 30, 75, 30, 25, 0, 360},   {9, 0, 30, 31, 30, 31, 0, 360},
    {9, 0, -2, 31, 62, 69, 0, 74},
};

// The digits at one size. The strokes' middle fills the box less `px` at
// each side and `py` at the top and bottom; at() is how far a pixel is from
// it, in sixteenths.
struct ClkDigits {
  int w{0}, h{0};
  float px{0}, py{0};
  uint8_t *d{nullptr};

  const uint8_t *at(int digit) const { return this->d + (size_t) digit * (size_t) (this->w * this->h); }
};

// Makes the digits for a w x h box, unless they are that size already.
// The slow part of a look: called when one comes up, not while it runs.
inline void clk_digits_make(ClkDigits &g, int w, int h, float px, float py) {
  if (g.d != nullptr && g.w == w && g.h == h && g.px == px && g.py == py)
    return;
  psram_free(g.d);
  g.w = w;
  g.h = h;
  g.px = px;
  g.py = py;
  g.d = (uint8_t *) psram_alloc((size_t) (10 * w * h));
  const float sx = ((float) (w - 1) - 2 * px) / 60.0f, sy = ((float) (h - 1) - 2 * py) / 100.0f;
  // Square distances until the last stroke, so a pixel takes one square root
  // and not one for every piece.
  float *near = (float *) psram_alloc((size_t) (w * h) * sizeof(float));
  // A curve is drawn as short lines, longer ones where a digit is small
  const int arc = w > 30 ? 15 : 24;
  int digit = -1;
  auto finish = [&]() {
    uint8_t *out = g.d + (size_t) digit * (size_t) (w * h);
    for (int i = 0; i < w * h; i++) {
      const float d = sqrtf(near[i]) * 16.0f;
      out[i] = d < 255 ? (uint8_t) d : 255;
    }
  };
  for (const ClkStroke &s : kClkDigits) {
    if (s.digit != digit) {
      if (digit >= 0)
        finish();
      digit = s.digit;
      for (int i = 0; i < w * h; i++)
        near[i] = 1e6f;
    }
    const int steps = s.line ? 1 : (s.to - s.from + arc - 1) / arc;
    float ax = 0, ay = 0;
    for (int i = 0; i <= steps; i++) {
      float x, y;
      if (s.line) {
        x = i == 0 ? s.a : s.c;
        y = i == 0 ? s.b : s.d;
      } else {
        const float t = ((float) s.from + (float) (s.to - s.from) * (float) i / (float) steps) * 0.0174533f;
        x = (float) s.a + (float) s.c * cosf(t);
        y = (float) s.b + (float) s.d * sinf(t);
      }
      x = px + x * sx;
      y = py + y * sy;
      if (i > 0) {
        const float vx = x - ax, vy = y - ay, len = vx * vx + vy * vy, per = len > 0 ? 1 / len : 0;
        for (int j = 0; j < h; j++) {
          const float wy = (float) j - ay;
          float *o = near + j * w;
          for (int c = 0; c < w; c++) {
            const float wx = (float) c - ax, u = clk_clamp((wx * vx + wy * vy) * per, 0, 1);
            const float dx = wx - vx * u, dy = wy - vy * u, d = dx * dx + dy * dy;
            if (d < o[c])
              o[c] = d;
          }
        }
      }
      ax = x;
      ay = y;
    }
  }
  finish();
  psram_free(near);
}

// A digit in one color, its strokes r either side of their middle
inline void clk_digit(ClkFrame &f, const ClkDigits &g, int digit, int x, int y, float r, uint32_t rgb, float a = 1) {
  const uint8_t *d = g.at(digit);
  for (int j = 0; j < g.h; j++)
    for (int i = 0; i < g.w; i++)
      clk_over(f, x + i, y + j, rgb, a * clk_cover((float) d[j * g.w + i] / 16.0f - r));
}

// ---- Small text, in the panel's own fonts ----------------------------------

enum class ClkFont : uint8_t { F8, F12, F16 };
inline int clk_font_w(ClkFont t) { return t == ClkFont::F8 ? 5 : t == ClkFont::F12 ? 6 : 8; }
inline int clk_text_w(const char *s, ClkFont t) { return (int) strlen(s) * clk_font_w(t); }

inline void clk_text(ClkFrame &f, int x, int y, const char *s, uint32_t rgb, ClkFont t, float a = 1) {
  const int w = clk_font_w(t), h = t == ClkFont::F8 ? 8 : t == ClkFont::F12 ? 12 : 16;
  for (; *s != '\0'; s++, x += w) {
    if (*s < kPixelFontFirst || *s > kPixelFontLast)
      continue;
    const int i = *s - kPixelFontFirst;
    const uint8_t *rows = t == ClkFont::F8 ? kSpleen5x8[i] : t == ClkFont::F12 ? kSpleen6x12[i] : kSpleen8x16[i];
    for (int r = 0; r < h; r++)
      for (int c = 0; c < w; c++)
        if (rows[r] & (0x80 >> c))
          clk_over(f, x + c, y + r, rgb, a);
  }
}
inline void clk_text_mid(ClkFrame &f, int cx, int y, const char *s, uint32_t rgb, ClkFont t, float a = 1) {
  clk_text(f, cx - clk_text_w(s, t) / 2, y, s, rgb, t, a);
}

// ---- The time --------------------------------------------------------------

struct ClkNow {
  int hour{0}, minute{0}, second{0};
  uint32_t ms{0};      // since boot, for what moves
  uint32_t sec_ms{0};  // ms when this second began
  int wday{0}, month{1}, mday{1};  // 0 Sunday, 1 January
  int sunrise{390}, sunset{1110};  // minutes into the day
  bool date{true};                 // Digital's Show date (WakePrefs::clock_nodate == 0)
  // The weather beside the date, when the owner wants it (the Weather switch)
  // and there is a forecast new enough to show: whole degrees in the panel's
  // unit, and weather.h's WxIcon
  bool wx{false};
  int temp{0};
  uint8_t icon{0};

  int hour12() const { return this->hour % 12 == 0 ? 12 : this->hour % 12; }
  const char *ampm() const { return this->hour < 12 ? "AM" : "PM"; }
  // The forecast's sunrise and sunset for today, under 0 for none
  // (kWxNoSun). A far north summer's sun sets after midnight, so its day has
  // a sunrise alone: the sun stays up to the end of it. 6:30 and 6:30 for a
  // day with no sunrise.
  void sun(int rise, int set) {
    const bool up = rise >= 0 && (set < 0 || set > rise);
    this->sunrise = up ? rise : 390;
    this->sunset = !up ? 1110 : set < 0 ? 1440 : set;
  }
  // The date and AM or PM as one number, for a look to see that they changed
  int day() const { return ((this->month * 32 + this->mday) * 7 + this->wday) * 2 + (this->hour >= 12); }
  // The weather as one number, -1 for none
  int wx_key() const { return this->wx ? (this->temp + 1000) * 16 + this->icon : -1; }
};

inline const char *clk_day(int wday) {
  static const char *const kDays[] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};
  return kDays[(wday % 7 + 7) % 7];
}
inline const char *clk_month(int month) {
  static const char *const kMonths[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                        "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  return kMonths[((month - 1) % 12 + 12) % 12];
}
// "WED DEC 23", or "WEDNESDAY, DEC 23" with room for it
inline void clk_date(char *out, size_t n, const ClkNow &t, bool full = false) {
  if (full)
    snprintf(out, n, "%s, %s %d", clk_day(t.wday), clk_month(t.month), t.mday);
  else
    snprintf(out, n, "%.3s %s %d", clk_day(t.wday), clk_month(t.month), t.mday);
}

// ---- The weather beside the date -------------------------------------------

// A small picture for each WxIcon (weather.h), and a ninth for a partly
// cloudy night, 10 across and 8 down, one letter a color: y the sun, m the
// moon, w a cloud, g its shade, b rain, s snow, o lightning
inline constexpr const char *kClkWx[9][8] = {
    {"...www....", "..wwwww...", ".wwwwwwww.", "wwwwwwwwww", "wwwwwwwwww", ".gggggggg.", "..........", ".........."},
    {"....y.....", ".y..y..y..", "...yyy....", "..yyyyy...", "yyyyyyyyy.", "..yyyyy...", ".y.yyy.y..", "....y....."},
    {"...mmm....", "..mm......", ".mmm......", ".mmm......", ".mmmm...m.", "..mmmmmm..", "...mmmm...", ".........."},
    {"......y...", "...y.yyy.y", "....yyyyy.", "..wwwyyyy.", ".wwwwwyy.y", "wwwwwwww..", "wwwwwwww..", ".gggggg..."},
    {"..........", ".wwwwwww..", "..........", "wwwwwwwww.", "..........", "..gggggggg", "..........", ".ggggggg.."},
    {"...www....", ".wwwwwww..", "wwwwwwwwww", ".gggggggg.", "..........", ".b..b..b..", "b..b..b...", ".........."},
    {"...www....", ".wwwwwww..", "wwwwwwwwww", ".gggggggg.", "..........", ".s...s..s.", "...s...s..", ".s...s...."},
    {"...www....", ".wwwwwww..", "wwwwwwwwww", ".ggggoggg.", "....oo....", "...oooo...", "....oo....", "....o....."},
    {"......mmm.", ".....mm...", ".....mm...", "..wwwmm...", ".wwwwwmmm.", "wwwwwwww..", "wwwwwwww..", ".gggggg..."},
};
constexpr int kClkWxW = 10, kClkWxH = 8;
// weather.h's WxIcon by number, for the looks, which don't include it
// (gameday.cpp checks each against it)
constexpr uint8_t kClkWxCloud = 0, kClkWxSun = 1, kClkWxMoon = 2, kClkWxPart = 3, kClkWxFog = 4, kClkWxRain = 5,
                  kClkWxSnow = 6, kClkWxStorm = 7;
// Partly cloudy after dark, with the moon behind the cloud: the looks' own
constexpr uint8_t kClkWxPartNight = 8;
// ink: every part in one color, for a look with one of its own (0 for the
// weather's colors)
inline void clk_wx_icon(ClkFrame &f, int x0, int y0, uint8_t icon, int scale, uint32_t ink) {
  if (icon > kClkWxPartNight)
    return;
  for (int y = 0; y < kClkWxH * scale; y++)
    for (int x = 0; x < kClkWxW * scale; x++) {
      const char c = kClkWx[icon][y / scale][x / scale];
      if (c == '.')
        continue;
      uint32_t rgb = c == 'y' ? 0xFFC020 : c == 'm' ? 0xE6E4D4 : c == 'w' ? 0xD8DEE8 : c == 'g' ? 0x8A94A8
                     : c == 'b' ? 0x3C9CFF : c == 's' ? 0xFFFFFF : 0xFFE040;
      if (ink != 0)
        rgb = c == 'g' ? clk_mix_rgb(ink, 0, 0.45f)
                       : (c == 'y' && icon != kClkWxSun) || (c == 'm' && icon == kClkWxPartNight)
                             ? clk_mix_rgb(ink, 0, 0.55f)  // behind the cloud: dimmer, or the two are one shape
                             : ink;
      clk_px(f, x0 + x, y0 + y, rgb);
    }
}

// "71" and a small ring for the degrees, which the fonts don't have
inline int clk_temp_w(int temp, ClkFont t) {
  char s[8];
  snprintf(s, sizeof(s), "%d", temp);
  return clk_text_w(s, t) + (t == ClkFont::F16 ? 5 : 3);
}
inline void clk_temp(ClkFrame &f, int x, int y, int temp, uint32_t rgb, ClkFont t) {
  char s[8];
  snprintf(s, sizeof(s), "%d", temp);
  clk_text(f, x, y, s, rgb, t);
  x += clk_text_w(s, t);
  const int n = t == ClkFont::F16 ? 4 : 3, top = y + (t == ClkFont::F8 ? 0 : t == ClkFont::F12 ? 1 : 2);
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++)
      if ((i == 0 || j == 0 || i == n - 1 || j == n - 1) && !((i == 0 || i == n - 1) && (j == 0 || j == n - 1) && n > 3))
        clk_px(f, x + i, top + j, rgb);
}
// The icon and the temperature, x its left edge; answers how wide they are
inline int clk_wx_w(const ClkNow &t, ClkFont font) { return kClkWxW + 2 + clk_temp_w(t.temp, font); }
inline void clk_wx(ClkFrame &f, int x, int y, const ClkNow &t, uint32_t rgb, ClkFont font, uint32_t ink) {
  const int h = font == ClkFont::F8 ? 8 : font == ClkFont::F12 ? 12 : 16;
  clk_wx_icon(f, x, y + (h - kClkWxH) / 2, t.icon, 1, ink);
  clk_temp(f, x + kClkWxW + 2, y, t.temp, rgb, font);
}
// The two alone, in the middle of cx: for a column of words, or a dial
inline void clk_wx_mid(ClkFrame &f, int cx, int y, const ClkNow &t, uint32_t rgb, ClkFont font, uint32_t ink) {
  clk_wx(f, cx - clk_wx_w(t, font) / 2, y, t, rgb, font, ink);
}
// And with the icon twice the size, where a square screen has a line to spare
inline void clk_wx_big(ClkFrame &f, int cx, int y, const ClkNow &t, uint32_t rgb) {
  const int w = 2 * kClkWxW + 5 + clk_temp_w(t.temp, ClkFont::F16);
  clk_wx_icon(f, cx - w / 2, y, t.icon, 2, 0);
  clk_temp(f, cx - w / 2 + 2 * kClkWxW + 5, y, t.temp, rgb, ClkFont::F16);
}
// A line of text and the weather after it, in the middle of cx
inline void clk_wx_line(ClkFrame &f, int cx, int y, const char *s, const ClkNow &t, uint32_t rgb, ClkFont font,
                        uint32_t ink, int gap = 0) {
  if (gap == 0)
    gap = font == ClkFont::F16 ? 8 : 5;
  const int w = clk_text_w(s, font) + gap + clk_wx_w(t, font);
  clk_text(f, cx - w / 2, y, s, rgb, font);
  clk_wx(f, cx - w / 2 + clk_text_w(s, font) + gap, y, t, rgb, font, ink);
}

// Whether the looks have weather to show, and which: the switch on, a town
// the lookup found, and a forecast new enough to show. Without all three a
// look keeps its layout without weather. A clear sky's icon is the moon's
// before the sunrise the looks draw by (ClkNow::sun, set first) and from its
// sunset on.
inline void clk_weather(ClkNow &t, bool on, bool place, bool fresh, int temp, uint8_t day_icon, uint8_t night_icon) {
  t.wx = on && place && fresh;
  t.temp = temp;
  const int minute = t.hour * 60 + t.minute;
  const bool night = minute < t.sunrise || minute >= t.sunset;
  t.icon = night ? night_icon : day_icon;
  if (night && t.icon == kClkWxPart)
    t.icon = kClkWxPartNight;
}

// The 64 wide screen's line: "WED 23" and the weather, which takes AM or PM's
// room. -22 and 104 degrees fit too.
inline void clk_wx_narrow(ClkFrame &f, int y, const ClkNow &t, uint32_t rgb, uint32_t ink) {
  char s[12];
  snprintf(s, sizeof(s), "%.3s %d", clk_day(t.wday), t.mday);
  clk_wx_line(f, f.w / 2, y, s, t, rgb, ClkFont::F8, ink, 3);
}

// What a look keeps between frames, in PSRAM.
struct ClkKeep {
  uint8_t look{0};
  bool fresh{true};      // the look just came up: draw everything
  int from[6]{};         // the digits before the last change, -1 blank
  int to[6]{};           // and now
  uint32_t turned[6]{};  // when each changed
  // Whether the end of digit i's last change is on the screen. Until it is, the
  // digit is drawn on every frame, however late a frame comes.
  bool settled[6]{};
  ClkDigits digits{}, small{};
  uint16_t *back{nullptr};  // the parts that don't move, the screen's size
  int back_key{-1};  // what `back` was drawn for
  int wx_key{-1};    // the weather the look was drawn with (ClkNow::wx_key)
  int sunrise{-1}, sunset{-1};  // the sky's, when it was drawn
  uint32_t lut[256]{};  // a color for each distance (the nixie's light)
};

inline void clk_back_save(ClkFrame &f, ClkKeep &k) {
  if (k.back == nullptr)
    k.back = (uint16_t *) psram_alloc((size_t) (f.w * f.h) * 2);
  for (int y = 0; y < f.h; y++)
    memcpy(k.back + y * f.w, f.px + y * f.stride, (size_t) f.w * 2);
}
inline void clk_back_box(ClkFrame &f, const ClkKeep &k, int x0, int y0, int x1, int y1) {
  x0 = x0 < 0 ? 0 : x0;
  y0 = y0 < 0 ? 0 : y0;
  x1 = x1 >= f.w ? f.w - 1 : x1;
  y1 = y1 >= f.h ? f.h - 1 : y1;
  for (int y = y0; y <= y1 && x1 >= x0; y++)
    memcpy(f.px + y * f.stride + x0, k.back + y * f.w + x0, (size_t) (x1 - x0 + 1) * 2);
}

// The six digits HHMMSS, the hour's first blank (-1) before 10, and when
// each last changed.
inline void clk_turn(ClkKeep &k, const ClkNow &t) {
  const int h = t.hour12();
  const int now[6] = {h >= 10 ? h / 10 : -1, h % 10, t.minute / 10, t.minute % 10, t.second / 10, t.second % 10};
  for (int i = 0; i < 6; i++) {
    if (k.fresh) {
      k.from[i] = k.to[i] = now[i];
      k.turned[i] = t.ms - 60000;
      k.settled[i] = false;
    } else if (now[i] != k.to[i]) {
      k.from[i] = k.to[i];
      k.to[i] = now[i];
      k.turned[i] = t.sec_ms;
      k.settled[i] = false;
    }
  }
}
// How far digit i is through a change that takes `len` ms, 1 when done
inline float clk_turning(const ClkKeep &k, const ClkNow &t, int i, uint32_t len) {
  const uint32_t since = t.ms - k.turned[i];
  return since >= len ? 1.0f : (float) since / (float) len;
}

// How soon a look wants its next frame: at once while something moves, or
// when the second turns.
constexpr uint32_t kClkFrameMs = 50;
inline uint32_t clk_next(bool moving, const ClkNow &t) {
  if (moving)
    return kClkFrameMs;
  const uint32_t in = t.ms - t.sec_ms;
  return in < 1000 ? 1000 - in : kClkFrameMs;
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
