// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// Paints the golf course map (golf_coursemap.h) into an RGB565 buffer. The
// holes are painted once into a buffer the caller owns (PSRAM on the panel,
// a plain array in the host tests); each frame the page copies that buffer
// and paints the golfers' dots on top. Text (the header, the top five) is
// not painted here: the page draws it with the panel's fonts. Pure, no
// ESPHome or LVGL includes, no allocation; the biggest thing on the stack
// is one GenHole while the made-up tiles are painted.
//
// Drawn as in the design mockup: render_mini for a tile (dark ground,
// fairway, hazards, green, a tee pixel and a red pin, no trees), and the
// real map's ground, fairway lines, water, sand, tees and greens.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "golf_coursemap.h"
#include "golf_hole_gen.h"
#include "golf_holes.h"

namespace golf {

// Colours from the design mockup.
constexpr uint32_t kMapTileGround = 0x041606;   // (4, 22, 6)
constexpr uint32_t kMapCourseGround = 0x041A08;  // (4, 26, 8)
constexpr uint32_t kMapFairway = 0x1C701C;      // (28, 112, 28)
constexpr uint32_t kMapGreen = 0x3CC440;        // (60, 196, 64), tiles
constexpr uint32_t kMapGreen2 = 0x42D046;       // (66, 208, 70), real map
constexpr uint32_t kMapTee = 0x30AA36;          // (48, 170, 54)
constexpr uint32_t kMapSand = 0xBA9A50;         // (186, 154, 80)
constexpr uint32_t kMapWater = 0x1038B0;        // (16, 56, 176)
constexpr uint32_t kMapStream = 0x3268E2;       // (50, 104, 226)
constexpr uint32_t kMapFlag = 0xF01E1E;         // (240, 30, 30)
constexpr uint32_t kMapGold = 0xFFB000;         // (255, 176, 0), the leader
constexpr uint32_t kMapDot = 0xF0F0F0;          // (240, 240, 240), everyone else
constexpr uint32_t kMapBlinkOff = 0xE1E1E1;     // (225, 225, 225), a followed dot's other half

inline uint16_t map_565(uint32_t rgb) {
  return static_cast<uint16_t>(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}

// A w x h RGB565 buffer, `stride` pixels a row (0 means w). A write outside
// it is dropped and counted in `dropped`, which the tests read to show a
// drawing fits its frame.
struct MapCanvas {
  uint16_t *px{nullptr};
  int w{0}, h{0}, stride{0};
  uint32_t dropped{0};
  void put(int x, int y, uint32_t rgb) {
    if (px == nullptr || x < 0 || y < 0 || x >= w || y >= h) {
      dropped++;
      return;
    }
    px[y * (stride ? stride : w) + x] = map_565(rgb);
  }
  void fill(uint32_t rgb) {
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) put(x, y, rgb);
  }
};

// A rectangle of the canvas that drawing is kept inside: shapes reaching past
// a tile or the map box are cut at its edge rather than painted over the
// neighbour. These cuts are not counted as dropped.
struct MapClip {
  int x0, y0, x1, y1;  // inclusive
  bool has(int x, int y) const { return x >= x0 && y >= y0 && x <= x1 && y <= y1; }
};

namespace map_detail {

constexpr int kMaxPts = 16;  // the longest packed outline is 16 points, a stream 10
constexpr int kMaxLine = 8;  // the longest packed center line is 8

struct Poly {
  std::array<MapPt, kMaxPts> p{};
  int n = 0;
};

inline float dist_seg(float x, float y, MapPt a, MapPt b, float *t_out) {
  float dx = b.x - a.x, dy = b.y - a.y;
  float l2 = dx * dx + dy * dy;
  float t = l2 > 0 ? ((x - a.x) * dx + (y - a.y) * dy) / l2 : 0;
  t = t < 0 ? 0 : (t > 1 ? 1 : t);
  if (t_out) *t_out = t;
  return std::hypot(x - (a.x + t * dx), y - (a.y + t * dy));
}

// Even-odd: is (x, y) inside the closed outline?
inline bool inside(const Poly &q, float x, float y) {
  bool in = false;
  for (int i = 0, j = q.n - 1; i < q.n; j = i++) {
    const MapPt &a = q.p[i], &b = q.p[j];
    if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) in = !in;
  }
  return in;
}

// A straight line between two points, ends included (Bresenham), each pixel
// handed to plot(x, y).
template<typename F> inline void line(int x0, int y0, int x1, int y1, F plot) {
  int dx = x1 > x0 ? x1 - x0 : x0 - x1;
  int dy = y1 > y0 ? y0 - y1 : y1 - y0;  // negative
  int sx = x0 < x1 ? 1 : -1;
  int sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    plot(x0, y0);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x0 += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y0 += sy;
    }
  }
}

inline int rnd(float v) { return static_cast<int>(std::lround(v)); }

// An outline filled and edged, as the mockup's ImageDraw.polygon does: the
// edge keeps a shape smaller than a pixel on the screen. plot(x, y) gets
// every pixel; it does its own clipping.
template<typename F> inline void polygon(const Poly &q, int x0, int y0, int x1, int y1, F plot) {
  if (q.n == 0) return;
  float minx = q.p[0].x, maxx = minx, miny = q.p[0].y, maxy = miny;
  for (int i = 1; i < q.n; i++) {
    minx = std::fmin(minx, q.p[i].x);
    maxx = std::fmax(maxx, q.p[i].x);
    miny = std::fmin(miny, q.p[i].y);
    maxy = std::fmax(maxy, q.p[i].y);
  }
  int ax = static_cast<int>(std::floor(minx)), bx = static_cast<int>(std::ceil(maxx));
  int ay = static_cast<int>(std::floor(miny)), by = static_cast<int>(std::ceil(maxy));
  ax = ax < x0 ? x0 : ax;
  ay = ay < y0 ? y0 : ay;
  bx = bx > x1 ? x1 : bx;
  by = by > y1 ? y1 : by;
  for (int y = ay; y <= by; y++)
    for (int x = ax; x <= bx; x++)
      if (inside(q, x, y)) plot(x, y);
  for (int i = 0, j = q.n - 1; i < q.n; j = i++)
    line(rnd(q.p[j].x), rnd(q.p[j].y), rnd(q.p[i].x), rnd(q.p[i].y), plot);
}

// Where scripts/build_golf_holes.py cut a stream at the edge of the course's
// box, the stream runs on along that edge; such a stretch is the cut, not
// water, and is left out.
inline bool along_edge(PackedPoint a, PackedPoint b) {
  return (a.x == 0 && b.x == 0) || (a.x == 255 && b.x == 255) || (a.y == 0 && b.y == 0) || (a.y == 255 && b.y == 255);
}

// An open line (a stream) through the points q, made from the packed points
// src, without the stretches along the box's edge.
template<typename F> inline void polyline(const Poly &q, const PackedPoint *src, F plot) {
  for (int i = 1; i < q.n; i++) {
    if (along_edge(src[i - 1], src[i])) continue;
    line(rnd(q.p[i - 1].x), rnd(q.p[i - 1].y), rnd(q.p[i].x), rnd(q.p[i].y), plot);
  }
}

inline uint32_t shape_colour(ShapeKind k, bool tile) {
  switch (k) {
    case ShapeKind::GREEN:
      return tile ? kMapGreen : kMapGreen2;
    case ShapeKind::TEE:
      return kMapTee;
    case ShapeKind::BUNKER:
      return kMapSand;
    case ShapeKind::WATER:
      return kMapWater;
    case ShapeKind::STREAM:
      return tile ? kMapWater : kMapStream;
  }
  return kMapWater;
}

// Painted bottom to top, as the mockup layers them.
constexpr ShapeKind kLayers[] = {ShapeKind::WATER, ShapeKind::STREAM, ShapeKind::BUNKER, ShapeKind::TEE,
                                 ShapeKind::GREEN};

// A tile is drawn as the mockup does: a hole lying on its side, sw wide
// and sh tall (tee left, green right), turned a quarter left so the tee is at
// the bottom. Source pixel (sx, sy) lands on tile pixel (sy, sw - 1 - sx).
struct TileFrame {
  MapCanvas *c;
  int ox, oy;
  int sw, sh;  // the hole on its side: sw = tile height, sh = tile width
  void put(int sx, int sy, uint32_t rgb) const {
    if (sx < 0 || sy < 0 || sx >= sw || sy >= sh) return;
    c->put(ox + sy, oy + sw - 1 - sx, rgb);
  }
};

}  // namespace map_detail

// --------------------------------------------------------------- tiles

// One made-up hole (golf_hole_gen.h) in a tile_w x tile_h tile with its top
// left at (ox, oy): the mockup's render_mini, pixel for pixel.
inline void paint_tile_gen(MapCanvas &c, int ox, int oy, int tile_w, int tile_h, const GenHole &hole) {
  using namespace map_detail;
  TileFrame f{&c, ox, oy, tile_h, tile_w};
  const int sw = f.sw, sh = f.sh;
  if (sw < 2 || sh < 2 || hole.path_len < 1) return;
  std::array<MapPt, GenHole::kMaxPath> P{};
  std::array<float, GenHole::kMaxPath> seg{};
  float total = 0;
  for (int i = 0; i < hole.path_len; i++) P[i] = {hole.path[i].u * (sw - 1), hole.path[i].v * (sh - 1)};
  for (int i = 1; i < hole.path_len; i++) {
    seg[i] = std::hypot(P[i].x - P[i - 1].x, P[i].y - P[i - 1].y);
    total += seg[i];
  }
  const float fw = std::fmax(1.0f, hole.fw_width * sh * 0.8f);
  auto ell = [&](float x, float y, const GenEllipse &e, float grow) {
    float cx = e.cu * (sw - 1), cy = e.cv * (sh - 1);
    float rx = std::fmax(0.8f, e.ru * sw * grow), ry = std::fmax(0.8f, e.rv * sh * grow);
    float a = (x - cx) / rx, b = (y - cy) / ry;
    return a * a + b * b;
  };
  for (int y = 0; y < sh; y++)
    for (int x = 0; x < sw; x++) {
      float best = 1e9f, along = 0, acc = 0;
      for (int i = 1; i < hole.path_len; i++) {
        float t;
        float d = dist_seg(x, y, P[i - 1], P[i], &t);
        if (d < best) {
          best = d;
          along = total > 0 ? (acc + t * seg[i]) / total : 0;
        }
        acc += seg[i];
      }
      uint32_t col = kMapTileGround;
      if (best < fw && hole.fw_from <= along && along <= hole.fw_to) col = kMapFairway;
      if (hole.island && ell(x, y, hole.green, 2.2f) > 1 && along > 0.15f) col = kMapWater;
      for (int i = 0; i < hole.water_count; i++)
        if (ell(x, y, hole.water[i], 1.0f) <= 1) col = kMapWater;
      for (int i = 0; i < hole.bunker_count; i++)
        if (ell(x, y, hole.bunkers[i], 0.8f) <= 1) col = kMapSand;
      if (ell(x, y, hole.green, 1.25f) <= 1) col = kMapGreen;
      f.put(x, y, col);
    }
  f.put(static_cast<int>(P[0].x), static_cast<int>(P[0].y), kMapTee);
  int cx = rnd(hole.cup.u * (sw - 1)), cy = rnd(hole.cup.v * (sh - 1));
  f.put(cx < sw - 1 ? cx : sw - 1, cy < sh - 1 ? cy : sh - 1, kMapFlag);
}

// One real hole (golf_holes.h) in a tile: turned so its tee is at the bottom
// and its green at the top, scaled without stretching to fit its center line,
// with the course's own outlines of the shapes it uses. Its fairway is the
// mockup's band along the center line (OpenStreetMap fairways aren't packed),
// and the pin is the end of the line.
inline void paint_tile_packed(MapCanvas &c, int ox, int oy, int tile_w, int tile_h, const PackedCourse &course,
                              const PackedHole &hole) {
  using namespace map_detail;
  TileFrame f{&c, ox, oy, tile_h, tile_w};
  const int sw = f.sw, sh = f.sh;
  if (sw < 2 || sh < 2 || hole.line_count < 1) return;
  const float aspect = (course.aspect_milli ? course.aspect_milli : 1000) / 1000.0f;
  // Course space with x and y in the same unit (the box is aspect wide, 1 tall).
  auto course_pt = [&](PackedPoint p) { return MapPt{unpack(p.x) * aspect, unpack(p.y)}; };
  const int nl = hole.line_count < kMaxLine ? hole.line_count : kMaxLine;
  const PackedPoint *lp = course.points + hole.line_first;
  MapPt tee = course_pt(lp[0]), end = course_pt(lp[nl - 1]);
  float dx = end.x - tee.x, dy = end.y - tee.y, len = std::hypot(dx, dy);
  if (len < 1e-4f) {
    dx = 1;
    dy = 0;
    len = 1e-4f;
  } else {
    dx /= len;
    dy /= len;
  }
  // a: along tee to green in hole lengths; c: across it.
  auto to_ac = [&](MapPt p) {
    float px = p.x - tee.x, py = p.y - tee.y;
    return MapPt{(px * dx + py * dy) / len, (-px * dy + py * dx) / len};
  };
  float amin = 0, amax = 1, cmin = 0, cmax = 0;
  for (int i = 0; i < nl; i++) {
    MapPt q = to_ac(course_pt(lp[i]));
    amin = std::fmin(amin, q.x);
    amax = std::fmax(amax, q.x);
    cmin = std::fmin(cmin, q.y);
    cmax = std::fmax(cmax, q.y);
  }
  // The line fills 84% of the length from 7% in, and its bends stay inside
  // the width with room to spare; whichever is tighter sets the scale.
  float half = std::fmax((cmax - cmin) * 0.5f * 1.3f, 1e-3f);
  float s = std::fmin((sw - 1) * 0.84f / (amax - amin), (sh - 1) * 0.5f / half);
  float cmid = (cmax + cmin) * 0.5f;
  auto to_src = [&](PackedPoint p) {
    MapPt q = to_ac(course_pt(p));
    return MapPt{(sw - 1) * 0.07f + (q.x - amin) * s, (sh - 1) * 0.5f + (q.y - cmid) * s};
  };

  Poly line_px;
  for (int i = 0; i < nl; i++) line_px.p[line_px.n++] = to_src(lp[i]);
  std::array<float, kMaxLine> seg{};
  float total = 0;
  for (int i = 1; i < nl; i++) {
    seg[i] = std::hypot(line_px.p[i].x - line_px.p[i - 1].x, line_px.p[i].y - line_px.p[i - 1].y);
    total += seg[i];
  }
  // The mockup's real holes: fairway 9% of the height, from 20% to 95% of
  // the way, and none on a par 3.
  const float fw = std::fmax(1.0f, 0.09f * sh * 0.8f);
  const bool fairway = hole.par > 3;
  for (int y = 0; y < sh; y++)
    for (int x = 0; x < sw; x++) {
      uint32_t col = kMapTileGround;
      if (fairway && nl >= 2) {
        float best = 1e9f, along = 0, acc = 0;
        for (int i = 1; i < nl; i++) {
          float t;
          float d = dist_seg(x, y, line_px.p[i - 1], line_px.p[i], &t);
          if (d < best) {
            best = d;
            along = total > 0 ? (acc + t * seg[i]) / total : 0;
          }
          acc += seg[i];
        }
        if (best < fw && along >= 0.2f && along <= 0.95f) col = kMapFairway;
      }
      f.put(x, y, col);
    }

  auto plot_kind = [&](uint32_t col) { return [&f, col](int x, int y) { f.put(x, y, col); }; };
  for (ShapeKind kind : kLayers) {
    for (int r = 0; r < hole.ref_count; r++) {
      const PackedShape &sh_ = course.shapes[course.refs[hole.ref_first + r]];
      if (sh_.kind != kind) continue;
      Poly q;
      const int n = sh_.count < kMaxPts ? sh_.count : kMaxPts;
      for (int i = 0; i < n; i++) q.p[q.n++] = to_src(course.points[sh_.first + i]);
      auto plot = plot_kind(shape_colour(kind, true));
      if (kind == ShapeKind::STREAM)
        polyline(q, course.points + sh_.first, plot);
      else
        polygon(q, 0, 0, sw - 1, sh - 1, plot);
    }
  }
  // A real green is often under two pixels across at this size; it gets at
  // least the made-up tiles' green, about 3 px along and 5 across, round the
  // pin so it reads as one.
  const MapPt pin = line_px.p[nl - 1];
  for (int y = rnd(pin.y) - 2; y <= rnd(pin.y) + 2; y++)
    for (int x = rnd(pin.x) - 1; x <= rnd(pin.x) + 1; x++) {
      float a = (x - pin.x) / 1.6f, b = (y - pin.y) / 2.2f;
      if (a * a + b * b <= 1.0f) f.put(x, y, kMapGreen);
    }
  f.put(static_cast<int>(line_px.p[0].x), static_cast<int>(line_px.p[0].y), kMapTee);
  f.put(rnd(pin.x), rnd(pin.y), kMapFlag);
}

// All 18 tiles of a course we have no shapes for, made up from par and yards
// (either may be nullptr: par 4, unknown yards). `seed` picks the course, one
// per event, so the same event always draws the same holes.
inline void paint_tiles_gen(MapCanvas &c, const TileLayout &l, const uint8_t *pars, const uint16_t *yards,
                            uint32_t seed) {
  for (int i = 0; i < kMapHoles; i++) {
    GenHole h = gen_hole(static_cast<uint8_t>(i + 1), pars ? pars[i] : 4, yards ? yards[i] : 0, seed);
    MapPx o = tile_origin(l, i);
    paint_tile_gen(c, o.x, o.y, l.tile_w - 1, l.tile_h - 1, h);
  }
}

// All the tiles of a real course.
inline void paint_tiles_packed(MapCanvas &c, const TileLayout &l, const PackedCourse &course) {
  for (int i = 0; i < course.hole_count; i++) {
    int t = tile_index(course.holes[i].number);
    if (t < 0) continue;
    MapPx o = tile_origin(l, t);
    paint_tile_packed(c, o.x, o.y, l.tile_w - 1, l.tile_h - 1, course, course.holes[i]);
  }
}

// ------------------------------------------------------------- real map

// The whole course in its box: dark ground, each hole's center line two
// pixels wide in fairway, then water, streams, sand, tees and greens.
inline void paint_course_map(MapCanvas &c, const MapBox &b, const PackedCourse &course) {
  using namespace map_detail;
  const MapClip clip{b.x, b.y, b.x + b.w - 1, b.y + b.h - 1};
  for (int y = clip.y0; y <= clip.y1; y++)
    for (int x = clip.x0; x <= clip.x1; x++) c.put(x, y, kMapCourseGround);
  auto plot_col = [&](uint32_t col) {
    return [&c, clip, col](int x, int y) {
      if (clip.has(x, y)) c.put(x, y, col);
    };
  };
  // Two pixels wide: each point and its neighbours right, below and diagonal,
  // the ones past the box's edge left off.
  auto fat = plot_col(kMapFairway);
  auto fat2 = [&fat](int x, int y) {
    fat(x, y);
    fat(x + 1, y);
    fat(x, y + 1);
    fat(x + 1, y + 1);
  };
  for (int i = 0; i < course.hole_count; i++) {
    const PackedHole &h = course.holes[i];
    for (int k = 1; k < h.line_count; k++) {
      MapPt p = map_point(b, course.points[h.line_first + k - 1]);
      MapPt q = map_point(b, course.points[h.line_first + k]);
      line(rnd(p.x), rnd(p.y), rnd(q.x), rnd(q.y), fat2);
    }
  }
  // Every shape once, whichever holes share it.
  size_t shape_count = 0;
  for (int i = 0; i < course.hole_count; i++) {
    size_t last = static_cast<size_t>(course.holes[i].ref_first) + course.holes[i].ref_count;
    for (size_t r = course.holes[i].ref_first; r < last; r++)
      if (course.refs[r] + 1u > shape_count) shape_count = course.refs[r] + 1u;
  }
  for (ShapeKind kind : kLayers) {
    auto plot = plot_col(shape_colour(kind, false));
    for (size_t s = 0; s < shape_count; s++) {
      const PackedShape &sh = course.shapes[s];
      if (sh.kind != kind) continue;
      Poly q;
      const int n = sh.count < kMaxPts ? sh.count : kMaxPts;
      for (int i = 0; i < n; i++) q.p[q.n++] = map_point(b, course.points[sh.first + i]);
      if (kind == ShapeKind::STREAM)
        polyline(q, course.points + sh.first, plot);
      else
        polygon(q, clip.x0, clip.y0, clip.x1, clip.y1, plot);
    }
  }
}

// ---------------------------------------------------------------- golfers

// One golfer for this frame, in leaderboard order.
struct MapGolfer {
  uint8_t hole;     // 1 to 18, the hole they're on (hole_from_thru); 0 draws nothing
  float frac;       // 0 (tee) to 1 (green), an estimate (hole_frac_estimate)
  uint32_t colour;  // 0xRRGGBB, a followed golfer's own colour
  bool followed;
  bool leader;
};

namespace map_detail {

inline bool priority(const MapGolfer &g) { return g.followed || g.leader; }

// Calls dot(golfer, slot) for every golfer with a hole: everyone else first,
// then the leader and followed golfers, so they are painted on top. Slots
// go to the leader and followed golfers first, then to the rest in
// leaderboard order. Two counts per hole on the stack, nothing per golfer.
template<typename F> inline void each_dot(const MapGolfer *g, size_t n, F dot) {
  if (g == nullptr) return;
  std::array<uint8_t, kMapHoles + 1> first{}, seen{};
  for (size_t i = 0; i < n; i++)
    if (tile_index(g[i].hole) >= 0 && priority(g[i]) && first[g[i].hole] < 255) first[g[i].hole]++;
  for (size_t i = 0; i < n; i++) {
    if (tile_index(g[i].hole) < 0 || priority(g[i])) continue;
    int slot = first[g[i].hole] + seen[g[i].hole];
    if (seen[g[i].hole] < 255) seen[g[i].hole]++;
    dot(g[i], slot);
  }
  seen.fill(0);
  for (size_t i = 0; i < n; i++) {
    if (tile_index(g[i].hole) < 0 || !priority(g[i])) continue;
    int slot = seen[g[i].hole];
    if (seen[g[i].hole] < 255) seen[g[i].hole]++;
    dot(g[i], slot);
  }
}

// A followed golfer blinks in their colour, the leader is gold, both 2x2;
// everyone else is a small white dot, w x 1.
inline void paint_dot(MapCanvas &c, MapPx p, const MapGolfer &g, int plain_w, uint32_t ms) {
  if (g.followed || g.leader) {
    uint32_t col = g.followed ? (blink_on(ms) ? g.colour : kMapBlinkOff) : kMapGold;
    for (int y = 0; y < 2; y++)
      for (int x = 0; x < 2; x++) c.put(p.x + x, p.y + y, col);
  } else {
    for (int x = 0; x < plain_w; x++) c.put(p.x + x, p.y, kMapDot);
  }
}

}  // namespace map_detail

// The golfers on the tiles, `ms` into the page (for the blink). At most
// kTileSlots dots a tile. Returns how many dots were painted.
inline size_t draw_tile_dots(MapCanvas &c, const TileLayout &l, const MapGolfer *golfers, size_t n, uint32_t ms) {
  size_t painted = 0;
  map_detail::each_dot(golfers, n, [&](const MapGolfer &g, int slot) {
    if (slot >= kTileSlots) return;
    map_detail::paint_dot(c, tile_dot(l, g.hole, g.frac, slot), g, 2, ms);
    painted++;
  });
  return painted;
}

// The golfers on the real map, then a red pin on every green. Returns how
// many dots were painted.
inline size_t draw_course_dots(MapCanvas &c, const MapBox &b, const PackedCourse &course, const MapGolfer *golfers,
                               size_t n, uint32_t ms) {
  size_t painted = 0;
  map_detail::each_dot(golfers, n, [&](const MapGolfer &g, int slot) {
    MapPx p = course_dot(b, course, g.hole, g.frac, slot);
    if (p.x < 0) return;
    map_detail::paint_dot(c, p, g, 1, ms);
    painted++;
  });
  for (int i = 0; i < course.hole_count; i++) {
    const PackedHole &h = course.holes[i];
    if (h.line_count == 0) continue;
    MapPt p = map_point(b, course.points[h.line_first + h.line_count - 1]);
    c.put(map_detail::rnd(p.x), map_detail::rnd(p.y), kMapFlag);
  }
  return painted;
}

}  // namespace golf
