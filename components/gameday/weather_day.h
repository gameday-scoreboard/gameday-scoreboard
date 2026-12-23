// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Weather page's day ahead look: the next kWxDayHours hours as a line
// across the screen, colored by how warm each hour is, over a fill that
// fades to black, with a white mark at now and a dot running along the line
// to the last hour. The page puts the weather now above it, the big
// picture's drawing (weather_big.h) small in the top right corner, and the
// hours and their temperatures as labels under and over the line.
//
// It draws into the F1 page's frame (racing_page.h: F1Frame), as the other
// looks do, and reads the screen size from it: 64x64, 128x64, 256x64 or
// 128x128. Nothing is kept between frames and nothing is allocated.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>

#include "racing_page.h"
#include "weather.h"
#include "weather_big.h"
#include "weather_sky.h"

// Built for size, as weather_sky.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// The hours the line covers after now: now and kWxDayHours points after it.
constexpr int kWxDayHours = 12;
// The dot runs from now to the line's end in this long, then starts again.
constexpr uint32_t kWxdRunMs = 8000;
// A day that hardly changes draws nearly flat: the line's height spans at
// least this many tenths of a degree F.
constexpr int kWxdMinSpan10 = 100;
constexpr uint32_t kWxdLabel = 0x909090;

// The colors by degrees F, from the mockup (the Weather page's day ahead
// look, sheet 1): violet in the deep cold, blue at freezing, green in the
// 50s, gold in the 60s, orange in the 80s, red in the 90s.
struct WxdHeat {
  int16_t deg;
  uint32_t rgb;
};
constexpr WxdHeat kWxdHeat[] = {{0, 0x5A3CDC},  {32, 0x286EFF}, {45, 0x00BEDC}, {55, 0x32CD5A},
                                {65, 0xF5CD28}, {80, 0xFF7D14}, {95, 0xEB2323}, {120, 0xBE0046}};
constexpr int kWxdHeats = (int) (sizeof(kWxdHeat) / sizeof(kWxdHeat[0]));

inline uint32_t wx_day_heat(int t10) {
  if (t10 <= kWxdHeat[0].deg * 10)
    return kWxdHeat[0].rgb;
  for (int i = 1; i < kWxdHeats; i++)
    if (t10 <= kWxdHeat[i].deg * 10) {
      const int a = kWxdHeat[i - 1].deg * 10, b = kWxdHeat[i].deg * 10;
      return wxs_mix(kWxdHeat[i - 1].rgb, kWxdHeat[i].rgb, (float) (t10 - a) / (float) (b - a));
    }
  return kWxdHeat[kWxdHeats - 1].rgb;
}

// Where the line goes: from row top (the warmest hour) down to bot - 8 (the
// coldest), the fill down to bot, and the hours under it from bot + 2.
struct WxdArea {
  int top, bot;
};
inline WxdArea wx_day_area(const F1Frame &f) { return f.h >= 128 ? WxdArea{70, 114} : WxdArea{30, 54}; }

// The small picture's box, in the top right corner.
inline WxbBox wx_day_box(const F1Frame &f) {
  if (f.h >= 128)
    return {84, 0, 42};
  if (f.w <= 64)
    return {43, 0, 19};
  return {f.w - 28, 0, 27};
}

// The line from the hours: t10[0] is now, t10[i] the hour i after it, in
// tenths of a degree F, kWxNoFact for an hour the read hasn't. Hours missing
// between two the read has are bridged; the line ends at the last one it has.
struct WxdLine {
  const int16_t *t10{nullptr};
  int last{-1};  // the last hour the line reaches; under 1, no line
  int lo{0}, hi{0};
  int w{0};
  WxdArea a{30, 54};
};

inline WxdLine wx_day_line(const F1Frame &f, const int16_t *t10) {
  WxdLine l;
  l.t10 = t10;
  l.w = f.w;
  l.a = wx_day_area(f);
  if (t10 == nullptr || t10[0] == kWxNoFact)
    return l;
  l.lo = l.hi = t10[0];
  for (int i = 0; i <= kWxDayHours; i++) {
    if (t10[i] == kWxNoFact)
      continue;
    l.last = i;
    l.lo = t10[i] < l.lo ? t10[i] : l.lo;
    l.hi = t10[i] > l.hi ? t10[i] : l.hi;
  }
  if (l.hi - l.lo < kWxdMinSpan10) {
    const int mid = (l.hi + l.lo) / 2;
    l.lo = mid - kWxdMinSpan10 / 2;
    l.hi = l.lo + kWxdMinSpan10;
  }
  return l;
}

// The column x's temperature (tenths F) and the line's row there, eased
// between the hours as the mockup's smooth() is. False past the line's end.
inline bool wx_day_at(const WxdLine &l, int x, int &t10, int &y) {
  if (l.last < 1 || x < 0 || x >= l.w)
    return false;
  const float p = (float) x * kWxDayHours / (float) (l.w - 1);
  if (p > (float) l.last + 0.001f)
    return false;
  int i = (int) p;
  if (i >= l.last)
    i = l.last - 1;
  int a = i, b = i + 1;
  while (l.t10[a] == kWxNoFact)
    a--;  // t10[0] is always there
  while (l.t10[b] == kWxNoFact)
    b++;  // and t10[last]
  float k = (p - a) / (float) (b - a);
  k = k < 0 ? 0 : k > 1 ? 1 : k;
  k = k * k * (3 - 2 * k);
  const float v = l.t10[a] + (l.t10[b] - l.t10[a]) * k;
  t10 = wxs_round(v);
  const int rise = l.a.bot - 8 - l.a.top;
  y = wxs_round(l.a.bot - 8 - (v - l.lo) / (float) (l.hi - l.lo) * rise);
  return true;
}

// The highest the line comes (its smallest row) in columns x0 to x1; the
// area's bottom where it doesn't reach.
inline int wx_day_top_in(const WxdLine &l, int x0, int x1) {
  int top = l.a.bot, t, y;
  for (int x = x0; x <= x1; x++)
    if (wx_day_at(l, x, t, y) && y < top)
      top = y;
  return top;
}

// The column of hour i.
inline int wx_day_x(const F1Frame &f, int i) { return i * (f.w - 1) / kWxDayHours; }

// The line, its fill, the mark at now and the running dot, over what the
// frame has, `ms` after the page came up.
inline void wx_day(F1Frame &f, const WxdLine &l, uint32_t ms) {
  int prev = -1, t, y;
  int end = -1;
  for (int x = 0; x < f.w; x++) {
    if (!wx_day_at(l, x, t, y))
      break;
    end = x;
    const uint32_t c = wx_day_heat(t), dim = wxs_mix(0x000000, c, 0.62f);
    for (int j = y; j <= l.a.bot; j++)
      f1_px(f, x, j, wxs_mix(dim, 0x000000, (float) (j - y) / (float) (l.a.bot - y + 1) * 0.85f));
    const int y0 = prev < 0 ? y : (prev < y ? prev : y), y1 = prev < 0 ? y : (prev > y ? prev : y);
    for (int j = y0; j <= y1; j++)
      f1_px(f, x, j, c);
    f1_px(f, x, y + 1 <= l.a.bot ? y + 1 : y, c);
    prev = y;
  }
  if (end < 0)
    return;
  // Now: a white square at the line's start
  wx_day_at(l, 0, t, y);
  f1_rect(f, 0, y - 1, 2, y + 1, 0xFFFFFF);
  // The dot, from now to the line's end
  const int dx = (int) ((uint64_t) (ms % kWxdRunMs) * (uint32_t) (end + 1) / kWxdRunMs);
  if (wx_day_at(l, dx, t, y)) {
    f1_px(f, dx, y, 0xFFFFFF);
    f1_px(f, dx - 1, y, 0xFFFFFF);
    f1_px(f, dx + 1, y, 0xFFFFFF);
    f1_px(f, dx, y - 1, 0xFFFFFF);
    f1_px(f, dx, y + 1, 0xFFFFFF);
  }
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
