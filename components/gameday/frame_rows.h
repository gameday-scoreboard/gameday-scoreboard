// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// Which rows of a page's canvas changed since its last frame. The golf and
// F1 pages paint their whole canvas several times a second; marking all of
// it for LVGL made LVGL send the whole screen to the panel each time, about
// 13 ms at 128 x 64 and twice that on a 256 x 64 or 128 x 128 screen, even
// when nothing on it moved. With this the page marks only the band of rows
// that changed, and nothing on a frame that is the same as the last.
//
// Each row keeps a 32-bit hash of its pixels, so no copy of the picture is
// kept. A row whose pixels differ by one 32-bit word (two pixels side by
// side) always hashes differently: each step of the hash is one to one in
// both the running value and the word. Two or more changed words in a row
// could give the same hash, about one change in four billion; that row
// then shows its old pixels until it changes again.
//
// Host tested (tests/test_frame_rows.cpp): no ESPHome or LVGL here.
#pragma once

#include <cstddef>
#include <cstdint>

namespace espn {

// The most rows a screen has: two rows of two 64 x 64 modules.
constexpr int kFrameRowsMax = 128;

// A page's row hashes, kept with the page's other PSRAM state.
struct FrameRows {
  uint32_t hash[kFrameRowsMax]{};
  bool primed{false};  // false: every row counts as changed on the next frame
};

// The rows that changed, first and last; none when y0 > y1.
struct FrameBand {
  int y0{0};
  int y1{-1};
  bool any() const { return y0 <= y1; }
};

// FNV-1a over the row two pixels at a time, read as 16-bit loads so a row
// that starts on an odd pixel can't fault.
inline uint32_t frame_row_hash(const uint16_t *row, int w) {
  uint32_t h = 2166136261u;
  int x = 0;
  for (; x + 1 < w; x += 2)
    h = (h ^ ((uint32_t) row[x] | ((uint32_t) row[x + 1] << 16))) * 16777619u;
  if (x < w)
    h = (h ^ (uint32_t) row[x]) * 16777619u;
  return h;
}

// Hashes each row of the w x h picture at px (stride pixels from one row to
// the next; 0 means w), keeps the hashes in f and returns the band of rows
// whose hash changed. The first frame after f is made or reset counts every
// row. Rows past kFrameRowsMax always count as changed.
inline FrameBand frame_rows_changed(FrameRows &f, const uint16_t *px, int stride, int w, int h) {
  FrameBand b;
  if (px == nullptr || w <= 0 || h <= 0)
    return b;
  if (stride <= 0)
    stride = w;
  b.y0 = h;
  for (int y = 0; y < h; y++) {
    if (y >= kFrameRowsMax) {
      if (b.y0 > y)
        b.y0 = y;
      b.y1 = h - 1;
      break;
    }
    const uint32_t v = frame_row_hash(px + (size_t) y * (size_t) stride, w);
    if (f.primed && v == f.hash[y])
      continue;
    f.hash[y] = v;
    if (b.y0 > y)
      b.y0 = y;
    b.y1 = y;
  }
  f.primed = true;
  if (b.y1 < 0)
    b.y0 = 0;
  return b;
}

// A page whose changes sit apart (a plane in the sky and the bar along the
// bottom on Flights) sends each as a band of its own, not one band from the
// first to the last.
constexpr int kFrameBands = 4;  // the most bands a frame sends
constexpr int kFrameJoin = 4;   // changed rows fewer than this apart share a band

// As frame_rows_changed, but puts the rows that changed in out as up to
// kFrameBands bands, top to bottom: changed rows with fewer than kFrameJoin
// unchanged rows between them share a band, and past kFrameBands the last
// band reaches down to the last changed row. Returns how many bands, 0 when
// no row changed.
inline int frame_rows_bands(FrameRows &f, const uint16_t *px, int stride, int w, int h, FrameBand *out) {
  if (px == nullptr || w <= 0 || h <= 0)
    return 0;
  if (stride <= 0)
    stride = w;
  int n = 0;
  for (int y = 0; y < h; y++) {
    if (y < kFrameRowsMax) {
      const uint32_t v = frame_row_hash(px + (size_t) y * (size_t) stride, w);
      if (f.primed && v == f.hash[y])
        continue;
      f.hash[y] = v;
    }
    if (n > 0 && (y - out[n - 1].y1 <= kFrameJoin || n == kFrameBands)) {
      out[n - 1].y1 = y;
    } else {
      out[n].y0 = out[n].y1 = y;
      n++;
    }
  }
  f.primed = true;
  return n;
}

// The next frame counts every row (the canvas got a new picture buffer).
inline void frame_rows_reset(FrameRows &f) { f.primed = false; }

}  // namespace espn
