// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Which rows of a picture changed since the frame before, so a page that
// draws its whole picture every frame sends the screen only those rows
// (screen_picture_send in screen_picture.h, for pages/weather.yaml and
// pages/flights.yaml). No copy of the last frame is kept, only a checksum a
// row, 8 bytes. Pure, with no ESPHome includes, so the host tests compile it
// directly.
#pragma once

#include <cstdint>

namespace espn {

// Rows y0 to y1 of the picture, both in.
struct RowBand {
  int16_t y0, y1;
};
constexpr int kRowBands = 4;  // the most bands a frame sends
constexpr int kRowJoin = 4;   // changed rows fewer than this apart go in one band

// A row's checksum: two 32 bit sums of different kinds (MurmurHash3's mixing
// and FNV-1a) over its pixels two at a time, so a changed row reads as the
// same only about once in 2^64.
inline uint64_t row_sum(const uint16_t *row, int w) {
  uint32_t a = 0x9747B28Cu, b = 0x811C9DC5u;
  auto add = [&](uint32_t k) {
    b = (b ^ k) * 0x01000193u;
    k *= 0xCC9E2D51u;
    k = (k << 15) | (k >> 17);
    k *= 0x1B873593u;
    a ^= k;
    a = (a << 13) | (a >> 19);
    a = a * 5 + 0xE6546B64u;
  };
  int x = 0;
  for (; x + 1 < w; x += 2)
    add((uint32_t) row[x] | ((uint32_t) row[x + 1] << 16));
  if (x < w)
    add(row[x]);
  a ^= (uint32_t) w;
  a ^= a >> 16;
  a *= 0x85EBCA6Bu;
  a ^= a >> 13;
  a *= 0xC2B2AE35u;
  a ^= a >> 16;
  return ((uint64_t) a << 32) | b;
}

// Compares each of the picture's h rows (stride pixels apart) with its sum
// in sums[] from the frame before, keeps the new sum there, and puts the
// rows that changed in out, top to bottom, as at most kRowBands bands:
// changed rows with fewer than kRowJoin unchanged rows between them share a
// band, and past kRowBands the last band reaches down to the last changed
// row. Returns how many bands, 0 when no row changed.
inline int changed_rows(const uint16_t *px, int stride, int w, int h, uint64_t *sums, RowBand *out) {
  int n = 0;
  for (int y = 0; y < h; y++) {
    const uint64_t s = row_sum(px + (long) y * stride, w);
    if (s == sums[y])
      continue;
    sums[y] = s;
    if (n > 0 && (y - out[n - 1].y1 <= kRowJoin || n == kRowBands)) {
      out[n - 1].y1 = (int16_t) y;
    } else {
      out[n].y0 = out[n].y1 = (int16_t) y;
      n++;
    }
  }
  return n;
}

}  // namespace espn
