// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Paints and draws a racing series' car (nascar_car_art.h, indycar_car_art.h)
// in a car's own colors, with its number on it.
//
// ESPN sends each car's number and make and no colors, so the colors most
// cars wore for most of the season are kept in a list for each series
// (nascar_paint.h, indycar_paint.h); a car not in it wears its maker's.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "race_art.h"

#if RACING_BOARDS()

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// A car's number as a list has it: the 06 is 106, since the 6 is another car.
constexpr int car_key(const char *num) {
  int n = 0;
  for (const char *c = num; *c >= '0' && *c <= '9'; c++)
    n = n * 10 + (*c - '0');
  return num[0] == '0' && num[1] != '\0' ? n + 100 : n;
}

inline CarPaint car_paint(const PaintRow *list, size_t len, const char *num, RaceMake make) {
  const int n = car_key(num);
  auto rgb = [](uint16_t c) {
    return (uint32_t) (c >> 11) * 255 / 31 << 16 | (uint32_t) (c >> 5 & 63) * 255 / 63 << 8 |
           (uint32_t) (c & 31) * 255 / 31;
  };
  for (size_t i = 0; i < len; i++)
    if (list[i].num == n)
      return {rgb(list[i].body), rgb(list[i].trim), rgb(list[i].ink)};
  switch (make) {
    case RaceMake::TOYOTA:
      return {0xD0102A, 0xF0F0F0, 0xFFFFFF};
    case RaceMake::CHEVROLET:
      return {0xE0A000, 0x18181C, 0x101010};
    case RaceMake::FORD:
      return {0x1450D8, 0xF0F0F0, 0xFFFFFF};
    case RaceMake::HONDA:
      return {0xD0102A, 0xF0F0F0, 0xFFFFFF};
    default:
      return {0x9098A0, 0x18181C, 0x101010};
  }
}

// A car's color in a small box or a dot: its trim where the body is too dark
// to see.
inline uint32_t car_dot_rgb(const CarPaint &p) {
  auto sum = [](uint32_t c) { return (c >> 16 & 0xFF) + (c >> 8 & 0xFF) + (c & 0xFF); };
  return sum(p.body) < 100 && sum(p.trim) > sum(p.body) ? p.trim : p.body;
}

// `to` over `from`, k of 16.
inline uint16_t car_mix(uint16_t from, uint16_t to, int k) {
  const int r = from >> 11, g = from >> 5 & 0x3F, b = from & 0x1F;
  return (uint16_t) ((r + ((to >> 11) - r) * k / 16) << 11 | (g + ((to >> 5 & 0x3F) - g) * k / 16) << 5 |
                     (b + ((to & 0x1F) - b) * k / 16));
}

inline void f1_mix(F1Frame &f, int x, int y, uint32_t rgb, int k) {
  if (f.px == nullptr || x < 0 || y < 0 || x >= f.w || y >= f.h)
    return;
  uint16_t &p = f.px[y * (f.stride > 0 ? f.stride : f.w) + x];
  p = car_mix(p, f1_565(rgb), k);
}

// The art's table in one car's colors, and in its number's.
struct PaintedCar {
  uint32_t key;       // the colors it was painted in, 0 for not yet
  const CarArt *art;  // and whose car
  uint16_t body[kCarEntries], ink[kCarEntries];
};

namespace detail {

// A color's channel in linear light, 0 to 1.
inline float car_linear(uint32_t c) {
  const float v = (float) c / 255;
  return v * v * (0.8f + 0.2f * v);
}

// One entry of the art's table in these colors, as the panel shows it.
inline uint16_t car_entry(const uint8_t *e, uint32_t body, uint32_t trim) {
  auto light = [](uint8_t v) { return (float) (v * v) * (6.0f / 65025); };
  float a[3];
  for (int c = 0; c < 3; c++)
    a[c] = 0.8f * (light(e[c]) + light(e[3]) * car_linear(body >> (16 - 8 * c) & 0xFF) +
                   light(e[4]) * car_linear(trim >> (16 - 8 * c) & 0xFF));
  // LEDs wash a color out, so away from its grey
  const float grey = 0.3f * a[0] + 0.5f * a[1] + 0.2f * a[2];
  uint32_t out = 0;
  for (int c = 0; c < 3; c++) {
    float v = grey + (a[c] - grey) * 1.45f;
    v = v > 0 ? std::sqrt(v / (1 + 0.18f * v)) : 0;
    v *= 1.17f - 0.17f * v;
    out = out << 8 | (uint32_t) (v < 1 ? v * 255 + 0.5f : 255);
  }
  return f1_565(out);
}

}  // namespace detail

inline uint32_t car_paint_key(const CarPaint &c) { return (c.body * 31 + c.trim) * 31 + c.ink + 1; }

inline void car_paint_table(PaintedCar &p, const CarArt &art, const CarPaint &c) {
  const uint32_t key = car_paint_key(c);
  if (p.key == key && p.art == &art)
    return;
  p.key = key;
  p.art = &art;
  for (int i = 0; i < art.entries; i++) {
    p.body[i] = detail::car_entry(art.table[i], c.body, c.trim);
    p.ink[i] = detail::car_entry(art.table[i], c.ink, c.ink);
  }
}

// The car with its top left at x, y. A number of three digits is left off.
inline void car_draw(F1Frame &f, const CarSprite &s, int x, int y, const PaintedCar &p, const char *num) {
  if (f.px == nullptr)
    return;
  const int n = (int) strlen(num), row_bytes = (s.dw + 1) / 2;
  const uint8_t *px = s.px;
  for (int r = 0; r < s.h; r++) {
    const int from = s.row[r][0], count = s.row[r][1], yy = y + r;
    if (yy < 0 || yy >= f.h) {
      px += count;
      continue;
    }
    uint16_t *line = f.px + yy * (f.stride > 0 ? f.stride : f.w);
    for (int i = 0; i < count; i++) {
      const int cx = from + i, xx = x + cx;
      const uint8_t e = *px++;
      if (e == 255 || xx < 0 || xx >= f.w)
        continue;
      uint16_t c = p.body[e];
      for (int k = 0; k < n && n <= 2; k++) {
        const int8_t *at = s.at[n == 1 ? 0 : 1 + k];
        const int dx = cx - at[0], dy = r - at[1];
        if (dx < 0 || dy < 0 || dx >= s.dw || dy >= s.dh || num[k] < '0' || num[k] > '9')
          continue;
        const uint8_t two = s.digit[((num[k] - '0') * s.dh + dy) * row_bytes + dx / 2];
        const int m = dx % 2 == 0 ? two >> 4 : two & 15;
        if (m > 0)
          c = car_mix(c, p.ink[e], m + 1);
      }
      const int a = (p.art->table[e][5] + 8) / 16;
      line[xx] = a >= 16 ? c : car_mix(line[xx], c, a);
    }
  }
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#endif  // RACING_BOARDS()
