// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Where things go on the golf course map, in panel pixels. Two maps:
//
// - Tiles: all 18 holes as small upright tiles, front nine on top and back
//   nine below, tee at the bottom of a tile and green at the top. Works on
//   any course, from golf_hole_gen.h's made-up holes or golf_holes.h's real
//   ones.
// - The real map: a course from golf_holes.h (OpenStreetMap) seen from
//   above, fitted to the frame, with the top five beside it on a 128 wide
//   panel (that text is the page's).
//
// Every golfer is a dot on the hole they're on. Which hole is real (ESPN's
// thru); how far along it they are is an estimate (hole_frac_estimate), since
// ESPN doesn't say where the ball is.
//
// The top kMapHeader rows are left to the page's header text. Pure, no
// ESPHome or LVGL includes, no allocation.
#pragma once

#include <cmath>
#include <cstdint>

#include "golf_holes.h"

namespace golf {

constexpr int kMapHeader = 8;
constexpr int kMapHoles = 18;
// At most this many dots on one tile: the leader and followed golfers first,
// then the rest in leaderboard order.
constexpr int kTileSlots = 3;
// On a 128 wide panel the real map leaves at least this much to its right
// for the top five.
constexpr int kMapSideMin = 48;

struct MapPx {
  int16_t x;
  int16_t y;
};

// ------------------------------------------------------------------ tiles

// Nine cells across, two rows. A cell is tile_w x tile_h; the hole drawn in it
// is one pixel smaller each way, so neighbours keep a dark gap. 128x64: 14x28
// cells from x = 1; 64x64: 7x28 from x = 0.
struct TileLayout {
  int16_t x0;
  int16_t y0;
  int16_t tile_w;
  int16_t tile_h;
  int16_t per_row = 9;
};

// Two rows of nine under the header; on a 256 x 64 screen all 18 in one
// row, under a row of hole numbers (kMapNumbers tall) the page writes.
constexpr int kMapNumbers = 10;
inline TileLayout tile_layout(int w, int h) {
  TileLayout l;
  if (w >= 256 && h < 128) {
    l.per_row = kMapHoles;
    l.tile_w = static_cast<int16_t>(w / kMapHoles);
    l.y0 = kMapHeader + kMapNumbers;
    l.tile_h = static_cast<int16_t>(h - l.y0);
    l.x0 = static_cast<int16_t>((w - l.tile_w * kMapHoles) / 2);
    return l;
  }
  l.tile_w = static_cast<int16_t>(w / 9);
  l.tile_h = static_cast<int16_t>((h - kMapHeader) / 2);
  l.x0 = static_cast<int16_t>((w - l.tile_w * 9) / 2);
  l.y0 = kMapHeader;
  return l;
}

// Hole 1 to 18 to its tile, 0 to 17; -1 for anything else.
inline int tile_index(int hole) { return (hole >= 1 && hole <= kMapHoles) ? hole - 1 : -1; }

// The top left of a tile.
inline MapPx tile_origin(const TileLayout &l, int index) {
  return {static_cast<int16_t>(l.x0 + (index % l.per_row) * l.tile_w),
          static_cast<int16_t>(l.y0 + (index / l.per_row) * l.tile_h)};
}

inline float map_clamp01(float f) { return (f >= 0.0f) ? (f <= 1.0f ? f : 1.0f) : 0.0f; }  // NaN gives 0

// The top left of a golfer's dot on a tile: `frac` 0 at the tee (bottom) to
// 1 at the green (top), `slot` 0 to kTileSlots - 1 side by side. {-1, -1}
// for a hole outside 1 to 18. The mockup's spacing.
inline MapPx tile_dot(const TileLayout &l, int hole, float frac, int slot) {
  int i = tile_index(hole);
  if (i < 0) return {-1, -1};
  MapPx o = tile_origin(l, i);
  int room = l.tile_w - 2 > 2 ? l.tile_w - 2 : 2;
  int x = o.x + 1 + (slot * 2) % room + (l.tile_w > 8 ? 1 : 0);
  int y = o.y + l.tile_h - 3 - static_cast<int>(map_clamp01(frac) * (l.tile_h - 5));
  return {static_cast<int16_t>(x), static_cast<int16_t>(y)};
}

// --------------------------------------------------------------- real map

// Where the course goes: x, y, w, h in panel pixels.
struct MapBox {
  int16_t x;
  int16_t y;
  int16_t w;
  int16_t h;
};

// The course fitted below the header without stretching it. On a 128 wide
// panel it sits on the left at full height unless that would leave less than
// kMapSideMin for the top five; then it is narrowed and centered up and down.
// Narrower panels have no room for the list: the course takes the full width.
// A 128 x 128 screen puts the course across the whole width over two lines
// of kMapFooter for the leader and your golfer, centered across.
constexpr int kMapFooter = 26;
inline MapBox course_box(int w, int h, uint16_t aspect_milli) {
  const float a = (aspect_milli ? aspect_milli : 1000) / 1000.0f;
  if (h >= 128) {
    const int ah = h - kMapHeader - kMapFooter;
    int cw = w, ch = static_cast<int>(std::lround(w / a));
    if (ch > ah) {
      ch = ah;
      cw = static_cast<int>(std::lround(ah * a));
    }
    cw = cw < 1 ? 1 : cw > w ? w : cw;
    ch = ch < 1 ? 1 : ch;
    return {static_cast<int16_t>((w - cw) / 2), static_cast<int16_t>(kMapHeader + (ah - ch) / 2),
            static_cast<int16_t>(cw), static_cast<int16_t>(ch)};
  }
  const int ah = h - kMapHeader;
  int cw, ch;
  if (w >= 128) {
    cw = static_cast<int>(std::lround(ah * a));
    ch = ah;
    if (cw > w - kMapSideMin) {
      cw = w - kMapSideMin;
      ch = static_cast<int>(std::lround(cw / a));
    }
  } else {
    cw = w;
    ch = static_cast<int>(std::lround(w / a));
  }
  if (ch > ah) {
    ch = ah;
    cw = static_cast<int>(std::lround(ah * a));
  }
  if (cw > w) cw = w;
  if (cw < 1) cw = 1;
  if (ch < 1) ch = 1;
  const int x = w >= 128 ? 0 : (w - cw) / 2;
  return {static_cast<int16_t>(x), static_cast<int16_t>(kMapHeader + (ah - ch) / 2), static_cast<int16_t>(cw),
          static_cast<int16_t>(ch)};
}

// A packed point in panel pixels: 0 lands on the box's first pixel, 255 on
// its last, so nothing on the course falls outside the box.
struct MapPt {
  float x;
  float y;
};

inline MapPt map_point(const MapBox &b, PackedPoint p) {
  return {b.x + unpack(p.x) * (b.w - 1), b.y + unpack(p.y) * (b.h - 1)};
}

inline const PackedHole *course_hole(const PackedCourse &c, int number) {
  for (int i = 0; i < c.hole_count; i++)
    if (c.holes[i].number == number) return &c.holes[i];
  return nullptr;
}

// The point `frac` of the way along a hole's center line, measured in panel
// pixels: 0 is the tee, 1 the green.
inline MapPt along_line(const MapBox &b, const PackedCourse &c, const PackedHole &h, float frac) {
  const PackedPoint *pts = c.points + h.line_first;
  MapPt first = map_point(b, pts[0]);
  if (h.line_count < 2) return first;
  float total = 0;
  for (int i = 1; i < h.line_count; i++) {
    MapPt p = map_point(b, pts[i - 1]), q = map_point(b, pts[i]);
    total += std::hypot(q.x - p.x, q.y - p.y);
  }
  float d = map_clamp01(frac) * total;
  for (int i = 1; i < h.line_count; i++) {
    MapPt p = map_point(b, pts[i - 1]), q = map_point(b, pts[i]);
    float len = std::hypot(q.x - p.x, q.y - p.y);
    if (d <= len) {
      float k = len > 0 ? d / len : 0;
      return {p.x + (q.x - p.x) * k, p.y + (q.y - p.y) * k};
    }
    d -= len;
  }
  return map_point(b, pts[h.line_count - 1]);
}

// A golfer's dot on the real map: on the hole's line `frac` of the way, then
// one pixel right or left for the second and third golfer on the same hole
// (slot 1, 2, then round again). Kept far enough inside the box for a 2x2 dot.
// {-1, -1} when the course has no such hole.
inline MapPx course_dot(const MapBox &b, const PackedCourse &c, int hole, float frac, int slot) {
  const PackedHole *h = course_hole(c, hole);
  if (h == nullptr) return {-1, -1};
  static constexpr int8_t kNudge[3] = {0, 1, -1};
  MapPt p = along_line(b, c, *h, frac);
  int x = static_cast<int>(std::lround(p.x)) + kNudge[(slot < 0 ? 0 : slot) % 3];
  int y = static_cast<int>(std::lround(p.y));
  const int xmax = b.x + b.w - 2, ymax = b.y + b.h - 2;
  x = x < b.x ? b.x : (x > xmax ? xmax : x);
  y = y < b.y ? b.y : (y > ymax ? ymax : y);
  return {static_cast<int16_t>(x), static_cast<int16_t>(y)};
}

// ---------------------------------------------------------- golfers, time

// The hole a golfer is on from ESPN's thru (holes finished this round) and
// the hole they started on (10 on a split tee). 0 means no dot: not teed off
// yet, or done for the day.
inline int hole_from_thru(int thru, bool started, int start_hole = 1) {
  if (!started || thru < 0 || thru >= kMapHoles) return 0;
  if (start_hole < 1 || start_hole > kMapHoles) start_hole = 1;
  return (start_hole - 1 + thru) % kMapHoles + 1;
}

// How far along their hole a golfer probably is, 0 to 0.95, from the time
// since their thru last changed: a par 3 takes about 10 minutes, a par 4 14
// and a par 5 18. It stops short of the green until thru moves on, so a dot
// never sits on the pin of a hole that isn't finished. A guess, and it is
// shown as one: ESPN says which hole, not where on it.
inline float hole_frac_estimate(uint32_t ms_on_hole, int par) {
  const uint32_t minutes = par <= 3 ? 10 : (par >= 5 ? 18 : 14);
  float f = static_cast<float>(ms_on_hole) / static_cast<float>(minutes * 60000u);
  return f < 0.95f ? f : 0.95f;
}

// Followed golfers blink between their colour and white, three changes a
// second as in the mockup: on for 333 ms, off for 333 ms.
inline bool blink_on(uint32_t ms) { return (static_cast<uint64_t>(ms) * 3 / 1000) % 2 == 0; }

}  // namespace golf
