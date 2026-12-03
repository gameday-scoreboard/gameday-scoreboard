// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The shots behind a golfer's score on one hole, for the hole cam.
//
// ESPN sends each golfer's strokes on a hole, not where the ball went. So
// the shots here are planned to fit the real count and claim nothing more:
// as many shots as strokes, each stopping where the drawing shows fairway
// or green (the fringe, short of a par 3's green; a bunker for a shot past
// regulation), the last one in the cup. The same hole, strokes and seed
// always give the same shots, so a replay looks the same on every panel.
//
// A ShotHole is one hole in hole space (golf_hole_gen.h: u 0 to 1 left to
// right, v 0 to 1 top to bottom, tee on the left, green on the right), made
// from a generated hole (gen_hole) or turned out of a packed real course
// (golf_holes.h), for a drawing area of a given size in pixels.
//
// Fixed arrays only, no heap. Planning reads the drawing pixel by pixel
// where a ball might stop, so it runs once when a replay starts, not per
// frame. A ShotHole is about 630 bytes and a ShotPlan about 300.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>

#include "golf_hole_gen.h"
#include "golf_holes.h"

namespace golf {

// Packed course space (0..1 of the course box, the box aspect_milli / 1000
// times as wide as tall) to hole space: the tee to green line turned to run
// left to right, scaled to fit the area without stretching.
struct HoleXf {
  float aspect = 1;      // course box, width over height
  float tx = 0, ty = 0;  // tee, in course units with x scaled by aspect
  float ax = 1, ay = 0;  // unit vector, tee to the end of the line
  float inv_len = 1;     // 1 / tee to end distance
  float a_min = 0;
  float k = 1;
  float mid = 0;
  float inv_2half = 1;

  GenPoint map(uint8_t px, uint8_t py) const {
    const float x = unpack(px) * aspect, y = unpack(py);
    const float dx = x - tx, dy = y - ty;
    const float a = (dx * ax + dy * ay) * inv_len;
    const float c = (-dx * ay + dy * ax) * inv_len;
    return {0.07f + (a - a_min) * k, 0.5f + (c - mid) * inv_2half};
  }
};

struct ShotHole {
  static constexpr int kMaxPath = 8;
  static constexpr int kMaxBunkers = 8;
  static constexpr int kMaxWater = GenHole::kMaxWater;
  static constexpr int kMaxTrees = 30;

  uint8_t number = 0;
  uint8_t par = 0;
  uint16_t yards = 0;
  // The drawing area the hole is planned and painted for, in pixels.
  uint8_t area_w = 128;
  uint8_t area_h = 56;
  std::array<GenPoint, kMaxPath> path{};  // tee first, the end of the line last
  uint8_t path_len = 0;
  GenEllipse green{};
  GenPoint cup{};
  // Bunkers as ellipses (a real bunker's box), and a spot inside each where
  // a ball can sit.
  std::array<GenEllipse, kMaxBunkers> bunkers{};
  std::array<GenPoint, kMaxBunkers> bunker_spot{};
  uint8_t bunker_count = 0;
  std::array<GenEllipse, kMaxWater> water{};  // generated holes only
  uint8_t water_count = 0;
  bool island = false;
  float fw_from = 2;  // fairway, as in GenHole; none when fw_from > fw_to
  float fw_to = 1;
  float fw_width = 0;
  std::array<GenPoint, kMaxTrees> trees{};
  uint8_t tree_count = 0;
  // A real hole: its course, the hole's entry, and the turn into hole space.
  // The outlines are drawn from the course's points through `xf`.
  const PackedCourse *course = nullptr;
  const PackedHole *packed = nullptr;
  HoleXf xf{};
};

namespace shot_detail {

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float dist(GenPoint a, GenPoint b) { return std::sqrt((a.u - b.u) * (a.u - b.u) + (a.v - b.v) * (a.v - b.v)); }
// Where p is in an ellipse, squared: 1 on its edge.
inline float ell(GenPoint p, const GenEllipse &e) {
  const float du = (p.u - e.cu) / e.ru, dv = (p.v - e.cv) / e.rv;
  return du * du + dv * dv;
}

// Distance from p to the segment ab, and how far along it the nearest point is.
inline float seg_dist(GenPoint p, GenPoint a, GenPoint b, float *along) {
  const float du = b.u - a.u, dv = b.v - a.v;
  const float l2 = du * du + dv * dv;
  float t = 0;
  if (l2 > 0) t = clampf(((p.u - a.u) * du + (p.v - a.v) * dv) / l2, 0.0f, 1.0f);
  if (along) *along = t;
  const float x = a.u + t * du - p.u, y = a.v + t * dv - p.v;
  return std::sqrt(x * x + y * y);
}

inline const PackedShape &shape(const ShotHole &h, int ref) {
  return h.course->shapes[h.course->refs[h.packed->ref_first + ref]];
}

inline GenPoint shape_point(const ShotHole &h, const PackedShape &s, int i) {
  const PackedPoint &p = h.course->points[s.first + i];
  return h.xf.map(p.x, p.y);
}

// Even-odd point in polygon over a packed outline, in hole space.
inline bool in_outline(const ShotHole &h, const PackedShape &s, GenPoint p) {
  bool in = false;
  for (int i = 0, j = s.count - 1; i < s.count; j = i++) {
    const GenPoint a = shape_point(h, s, i), b = shape_point(h, s, j);
    if ((a.v > p.v) != (b.v > p.v) && p.u < (b.u - a.u) * (p.v - a.v) / (b.v - a.v) + a.u) in = !in;
  }
  return in;
}

}  // namespace shot_detail

// A point `s` (0 tee, 1 end) of the way along the center line, by length.
inline GenPoint hole_point_at(const ShotHole &h, float s) {
  using shot_detail::dist;
  float total = 0;
  for (int i = 1; i < h.path_len; i++) total += dist(h.path[i - 1], h.path[i]);
  float d = shot_detail::clampf(s, 0.0f, 1.0f) * total;
  for (int i = 1; i < h.path_len; i++) {
    const float l = dist(h.path[i - 1], h.path[i]);
    if (d <= l) {
      const float k = l > 0 ? d / l : 0;
      return {shot_detail::lerpf(h.path[i - 1].u, h.path[i].u, k), shot_detail::lerpf(h.path[i - 1].v, h.path[i].v, k)};
    }
    d -= l;
  }
  return h.path[h.path_len - 1];
}

// The unit direction of the center line at `s`.
inline GenPoint hole_tangent_at(const ShotHole &h, float s) {
  const GenPoint a = hole_point_at(h, s - 0.02f), b = hole_point_at(h, s + 0.02f);
  const float l = shot_detail::dist(a, b);
  if (l <= 0) return {1, 0};
  return {(b.u - a.u) / l, (b.v - a.v) / l};
}

// How far the pixel (x, y) of a w x h drawing is from the hole's center
// line, in pixels, and how far along the line (0 to 1) the nearest point
// is. paint_hole and the planner both measure the fairway with this.
inline float hole_px_line(const ShotHole &h, int w, int ht, float x, float y, float *along) {
  float px[ShotHole::kMaxPath], py[ShotHole::kMaxPath], len[ShotHole::kMaxPath];
  float total = 0;
  for (int i = 0; i < h.path_len; i++) {
    px[i] = h.path[i].u * (w - 1);
    py[i] = h.path[i].v * (ht - 1);
    len[i] = i ? std::sqrt((px[i] - px[i - 1]) * (px[i] - px[i - 1]) + (py[i] - py[i - 1]) * (py[i] - py[i - 1])) : 0;
    total += len[i];
  }
  if (total <= 0) total = 1;
  float best = 1e9f, best_along = 0, acc = 0;
  for (int i = 1; i < h.path_len; i++) {
    float t = 0;
    const float d = shot_detail::seg_dist({x, y}, {px[i - 1], py[i - 1]}, {px[i], py[i]}, &t);
    if (d < best) {
      best = d;
      best_along = (acc + t * len[i]) / total;
    }
    acc += len[i];
  }
  if (along) *along = best_along;
  return best;
}

inline bool hole_has_fairway(const ShotHole &h) { return h.fw_from <= h.fw_to; }

// Where the pixel (x, y) of a w x h drawing is in an ellipse, squared, its
// radii grown by `pad` pixels: 1 on the edge, as paint_hole draws it.
inline float hole_px_ell(int w, int ht, float x, float y, const GenEllipse &e, float pad) {
  const float cx = e.cu * (w - 1), cy = e.cv * (ht - 1);
  const float rx = e.ru * w + pad, ry = e.rv * ht + pad;
  const float dx = (x - cx) / rx, dy = (y - cy) / ry;
  return dx * dx + dy * dy;
}

// The pixel a point of hole space lands on in the hole's drawing area.
inline int hole_px_x(const ShotHole &h, GenPoint p) { return static_cast<int>(std::lround(p.u * (h.area_w - 1))); }
inline int hole_px_y(const ShotHole &h, GenPoint p) { return static_cast<int>(std::lround(p.v * (h.area_h - 1))); }

// --------------------------------------------------------------- pixels
//
// What the hole cam paints at a pixel, worked out the way it paints it, so
// the planner can put a ball where the drawing shows fairway or green.

enum class Lie : uint8_t { ROUGH, FAIRWAY, FRINGE, GREEN, SAND, WATER, TEE, TREE };

namespace shot_detail {

inline int iround(float v) { return static_cast<int>(std::lround(v)); }

// True when the line from (x0, y0) to (x1, y1), drawn as the painter
// draws it (Bresenham, ends included), covers (x, y).
inline bool px_on_line(int x0, int y0, int x1, int y1, int x, int y) {
  if ((x < x0 && x < x1) || (x > x0 && x > x1) || (y < y0 && y < y1) || (y > y0 && y > y1)) return false;
  const int dx = x1 > x0 ? x1 - x0 : x0 - x1;
  const int dy = y1 > y0 ? y0 - y1 : y1 - y0;
  const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    if (x0 == x && y0 == y) return true;
    if (x0 == x1 && y0 == y1) return false;
    const int e2 = 2 * err;
    if (e2 >= dy) err += dy, x0 += sx;
    if (e2 <= dx) err += dx, y0 += sy;
  }
}

constexpr int kMaxOutline = 16;

// A packed outline in a drawing's pixels; `to_px` turns hole space into
// pixels (u as x, v as y). Returns how many points.
template <typename ToPx>
inline int outline_px(const ShotHole &h, const PackedShape &s, ToPx to_px, float *xs, float *ys) {
  const int n = s.count < kMaxOutline ? s.count : kMaxOutline;
  for (int i = 0; i < n; i++) {
    const GenPoint q = to_px(shape_point(h, s, i));
    xs[i] = q.u;
    ys[i] = q.v;
  }
  return n;
}

// True when pixel (x, y) is inside the outline by even-odd at its center.
inline bool px_in_polygon(const float *xs, const float *ys, int n, int x, int y) {
  bool in = false;
  for (int i = 0, j = n - 1; i < n; j = i++)
    if ((ys[i] > y) != (ys[j] > y) && x < (xs[j] - xs[i]) * (y - ys[i]) / (ys[j] - ys[i]) + xs[i]) in = !in;
  return in;
}

// True when the painter covers pixel (x, y) with an outline already turned
// into pixels by outline_px: its inside and its edges, or a stream's 2 px
// line. A painter turns each outline once and calls this for every pixel.
inline bool px_in_outline(const float *xs, const float *ys, int n, ShapeKind kind, int x, int y) {
  float x_lo = 1e9f, x_hi = -1e9f, y_lo = 1e9f, y_hi = -1e9f;
  for (int i = 0; i < n; i++) {
    x_lo = xs[i] < x_lo ? xs[i] : x_lo;
    x_hi = xs[i] > x_hi ? xs[i] : x_hi;
    y_lo = ys[i] < y_lo ? ys[i] : y_lo;
    y_hi = ys[i] > y_hi ? ys[i] : y_hi;
  }
  if (x < x_lo - 2 || x > x_hi + 2 || y < y_lo - 2 || y > y_hi + 3) return false;
  if (kind == ShapeKind::STREAM) {
    for (int i = 1; i < n; i++) {
      const int ax = iround(xs[i - 1]), ay = iround(ys[i - 1]), bx = iround(xs[i]), by = iround(ys[i]);
      if (px_on_line(ax, ay, bx, by, x, y) || px_on_line(ax, ay + 1, bx, by + 1, x, y)) return true;
    }
    return false;
  }
  if (px_in_polygon(xs, ys, n, x, y)) return true;
  for (int i = 0, j = n - 1; i < n; j = i++)
    if (px_on_line(iround(xs[j]), iround(ys[j]), iround(xs[i]), iround(ys[i]), x, y)) return true;
  return false;
}

// The same for outline s, turned into pixels by `to_px` first.
template <typename ToPx>
inline bool px_in_shape(const ShotHole &h, const PackedShape &s, ToPx to_px, int x, int y) {
  float xs[kMaxOutline], ys[kMaxOutline];
  const int n = outline_px(h, s, to_px, xs, ys);
  return px_in_outline(xs, ys, n, s.kind, x, y);
}

}  // namespace shot_detail

// Hole space to the hole drawing's pixels, as a GenPoint (u is x, v is y).
inline GenPoint hole_to_px(const ShotHole &h, GenPoint p) { return {p.u * (h.area_w - 1), p.v * (h.area_h - 1)}; }

// What the hole's drawing (paint_hole, area_w x area_h) shows at (x, y).
inline Lie hole_px_lie(const ShotHole &h, int x, int y) {
  const int w = h.area_w, ht = h.area_h;
  const float fx = static_cast<float>(x), fy = static_cast<float>(y);
  Lie c = Lie::ROUGH;
  float along = 0;
  const float d = hole_px_line(h, w, ht, fx, fy, &along);
  if (d < h.fw_width * ht && h.fw_from <= along && along <= h.fw_to) c = Lie::FAIRWAY;
  if (h.island && hole_px_ell(w, ht, fx, fy, h.green, 2.5f) > 1 && along > 0.12f) c = Lie::WATER;
  for (int i = 0; i < h.water_count; i++)
    if (hole_px_ell(w, ht, fx, fy, h.water[i], 0) <= 1) c = Lie::WATER;
  if (h.course == nullptr)
    for (int i = 0; i < h.bunker_count; i++)
      if (hole_px_ell(w, ht, fx, fy, h.bunkers[i], 0) <= 1) c = Lie::SAND;
  const float g = hole_px_ell(w, ht, fx, fy, h.green, 0);
  if (g <= 1.0f)
    c = Lie::GREEN;
  else if (g <= 1.35f && c != Lie::SAND && c != Lie::WATER)
    c = Lie::FRINGE;
  if (h.course && h.packed) {
    static constexpr ShapeKind kOrder[5] = {ShapeKind::WATER, ShapeKind::STREAM, ShapeKind::BUNKER, ShapeKind::TEE,
                                            ShapeKind::GREEN};
    static constexpr Lie kLie[5] = {Lie::WATER, Lie::WATER, Lie::SAND, Lie::TEE, Lie::GREEN};
    auto to_px = [&h](GenPoint q) { return hole_to_px(h, q); };
    for (int o = 0; o < 5; o++)
      for (int r = 0; r < h.packed->ref_count; r++) {
        const PackedShape &s = shot_detail::shape(h, r);
        if (s.kind == kOrder[o] && shot_detail::px_in_shape(h, s, to_px, x, y)) c = kLie[o];
      }
  }
  for (int i = 0; i < h.tree_count; i++) {
    const int tx = static_cast<int>(h.trees[i].u * (w - 1)), ty = static_cast<int>(h.trees[i].v * (ht - 1));
    if (x >= tx - 1 && x <= tx + 1 && y >= ty - 1 && y <= ty + 1) c = Lie::TREE;
  }
  const int tx = shot_detail::iround(h.path[0].u * (w - 1)), ty = shot_detail::iround(h.path[0].v * (ht - 1));
  if (x >= tx - 1 && x <= tx + 2 && y >= ty - 2 && y <= ty + 2) c = Lie::TEE;
  return c;
}

// The green close-up's pixels, relative to the drawing area's top left: the
// cup 68% across and half way down, the green half the area wide either
// side. Not held inside the area.
inline GenPoint green_to_px(const ShotHole &h, GenPoint p) {
  const float su = 0.5f * h.area_w / h.green.ru, sv = 0.46f * h.area_h / h.green.rv;
  return {0.68f * h.area_w + (p.u - h.cup.u) * su, 0.5f * h.area_h + (p.v - h.cup.v) * sv};
}

// The same, held 2 px inside the area, where the ball is drawn.
inline GenPoint green_to_px_held(const ShotHole &h, GenPoint p) {
  const GenPoint q = green_to_px(h, p);
  return {shot_detail::clampf(q.u, 2.0f, h.area_w - 3.0f), shot_detail::clampf(q.v, 2.0f, h.area_h - 3.0f)};
}

// The green close-up's ground at (x, y) of the area before any bunker:
// green, fringe or rough.
inline Lie green_px_ground(const ShotHole &h, int x, int y) {
  const GenPoint gc = green_to_px(h, {h.green.cu, h.green.cv});
  const float rx = 0.5f * h.area_w, ry = 0.46f * h.area_h;
  const float dx = (x - gc.u) / rx, dy = (y - gc.v) / ry;
  const float e = dx * dx + dy * dy;
  return e <= 1 ? Lie::GREEN : (e <= 1.25f ? Lie::FRINGE : Lie::ROUGH);
}

// What the green close-up (paint_green) shows at (x, y) of the area: green,
// fringe or rough, and the bunkers beside the green (a real hole's
// outlines, or a generated hole's ellipses at 90%).
inline Lie green_px_lie(const ShotHole &h, int x, int y) {
  Lie c = green_px_ground(h, x, y);
  if (h.course && h.packed) {
    auto to_px = [&h](GenPoint q) { return green_to_px(h, q); };
    for (int r = 0; r < h.packed->ref_count; r++) {
      const PackedShape &s = shot_detail::shape(h, r);
      if (s.kind == ShapeKind::BUNKER && shot_detail::px_in_shape(h, s, to_px, x, y)) c = Lie::SAND;
    }
    return c;
  }
  const float su = 0.5f * h.area_w / h.green.ru, sv = 0.46f * h.area_h / h.green.rv;
  for (int i = 0; i < h.bunker_count; i++) {
    const GenEllipse &b = h.bunkers[i];
    if (std::fabs(b.cu - h.green.cu) >= 0.15f) continue;
    const GenPoint bc = green_to_px(h, {b.cu, b.cv});
    const float brx = b.ru * su * 0.9f, bry = b.rv * sv * 0.9f;
    if (brx <= 0 || bry <= 0) continue;
    const float bx = (x - bc.u) / brx, by = (y - bc.v) / bry;
    if (bx * bx + by * by <= 1) c = Lie::SAND;
  }
  return c;
}

// True when p's pixel and the four beside it are fairway in the drawing.
inline bool on_fairway(const ShotHole &h, GenPoint p) {
  if (!hole_has_fairway(h)) return false;
  const int x = hole_px_x(h, p), y = hole_px_y(h, p);
  return hole_px_lie(h, x, y) == Lie::FAIRWAY && hole_px_lie(h, x - 1, y) == Lie::FAIRWAY &&
         hole_px_lie(h, x + 1, y) == Lie::FAIRWAY && hole_px_lie(h, x, y - 1) == Lie::FAIRWAY &&
         hole_px_lie(h, x, y + 1) == Lie::FAIRWAY;
}

// True when p, or anything within (mu, mv) of it, is somewhere a planned
// ball shouldn't stop on its way to the cup: water, a stream, a bunker, a
// tee, or under a tree. A wasted shot's bunker is picked on purpose.
// Real outlines are painted water, stream, bunker, tee, then green, so on
// the hole's drawing a point on a green outline is clear whatever is under
// it; the green close-up paints its bunkers over the green, so for it pass
// `green_on_top` false. With no margin given it is two pixels of the
// drawing area.
inline bool hole_hazard(const ShotHole &h, GenPoint p, float mu = -1, float mv = -1, bool green_on_top = true) {
  using shot_detail::ell;
  if (mu < 0) mu = 2.0f / (h.area_w - 1);
  if (mv < 0) mv = 2.0f / (h.area_h - 1);
  // Distance to a segment with the margin as the unit, so under 1 is too close.
  auto near = [mu, mv](GenPoint q, GenPoint a, GenPoint b) {
    return shot_detail::seg_dist({q.u / mu, q.v / mv}, {a.u / mu, a.v / mv}, {b.u / mu, b.v / mv}, nullptr);
  };
  for (int i = 0; i < h.water_count; i++) {
    const GenEllipse &e = h.water[i];
    if (ell(p, GenEllipse{e.cu, e.cv, e.ru + mu, e.rv + mv}) <= 1.0f) return true;
  }
  if (h.island && ell(p, h.green) > 1.3f * 1.3f) return true;
  if (!h.course)
    for (int i = 0; i < h.bunker_count; i++) {
      const GenEllipse &e = h.bunkers[i];
      if (ell(p, GenEllipse{e.cu, e.cv, e.ru + mu, e.rv + mv}) <= 1.0f) return true;
    }
  for (int i = 0; i < h.tree_count; i++)
    if (std::fabs(p.u - h.trees[i].u) < 0.02f + mu && std::fabs(p.v - h.trees[i].v) < 0.05f + mv) return true;
  if (h.course == nullptr || h.packed == nullptr) return false;
  // Well inside a green outline (by the margin) is clear.
  for (int r = 0; r < h.packed->ref_count && green_on_top; r++) {
    const PackedShape &s = shot_detail::shape(h, r);
    if (s.kind != ShapeKind::GREEN || !shot_detail::in_outline(h, s, p)) continue;
    bool inside = true;
    for (int i = 0; i < s.count && inside; i++)
      if (near(p, shot_detail::shape_point(h, s, i), shot_detail::shape_point(h, s, (i + 1) % s.count)) < 1.0f) inside = false;
    if (inside) return false;
  }
  for (int r = 0; r < h.packed->ref_count; r++) {
    const PackedShape &s = shot_detail::shape(h, r);
    if (s.kind == ShapeKind::GREEN) continue;
    // Inside an outline, or near any edge of it (a thin one is all edge),
    // or near a stream.
    if (s.kind != ShapeKind::STREAM && shot_detail::in_outline(h, s, p)) return true;
    const int edges = s.kind == ShapeKind::STREAM ? s.count - 1 : s.count;
    for (int i = 0; i < edges; i++) {
      const GenPoint a = shot_detail::shape_point(h, s, i), b = shot_detail::shape_point(h, s, (i + 1) % s.count);
      if (near(p, a, b) < (s.kind == ShapeKind::STREAM ? 1.5f : 1.0f)) return true;
    }
  }
  return false;
}

namespace shot_detail {

// Trees stay down the sides: none on the line of play, the green or a bunker.
inline void clear_trees(ShotHole &h) {
  uint8_t n = 0;
  for (int i = 0; i < h.tree_count; i++) {
    const GenPoint t = h.trees[i];
    const float d = hole_px_line(h, h.area_w, h.area_h, t.u * (h.area_w - 1), t.v * (h.area_h - 1), nullptr);
    bool keep = d > (h.fw_width + 0.08f) * h.area_h && ell(t, h.green) > 2.2f * 2.2f;
    for (int b = 0; keep && b < h.bunker_count; b++) {
      const GenEllipse &e = h.bunkers[b];
      if (ell(t, GenEllipse{e.cu, e.cv, e.ru + 0.03f, e.rv + 0.06f}) <= 1.0f) keep = false;
    }
    if (keep) h.trees[n++] = t;
  }
  h.tree_count = n;
}

}  // namespace shot_detail

// A generated hole as a ShotHole, for a drawing area of area_w x area_h.
inline ShotHole shot_hole(const GenHole &g, int area_w = 128, int area_h = 56) {
  ShotHole h;
  h.number = g.number;
  h.par = g.par >= 3 && g.par <= 6 ? g.par : g.shape_par;  // ESPN's par sets the putts
  h.yards = g.yards;
  h.area_w = static_cast<uint8_t>(area_w);
  h.area_h = static_cast<uint8_t>(area_h);
  h.path_len = g.path_len;
  for (int i = 0; i < g.path_len; i++) h.path[i] = g.path[i];
  h.green = g.green;
  h.cup = g.cup;
  h.bunker_count = g.bunker_count;
  for (int i = 0; i < g.bunker_count; i++) {
    h.bunkers[i] = g.bunkers[i];
    h.bunker_spot[i] = {g.bunkers[i].cu, g.bunkers[i].cv};
  }
  h.water_count = g.water_count;
  for (int i = 0; i < g.water_count; i++) h.water[i] = g.water[i];
  h.island = g.island;
  h.fw_from = g.fw_from;
  h.fw_to = g.fw_to;
  h.fw_width = g.fw_width;
  h.tree_count = g.tree_count;
  for (int i = 0; i < g.tree_count; i++) h.trees[i] = g.trees[i];
  shot_detail::clear_trees(h);
  return h;
}

// A real hole out of a packed course, turned so the tee is on the left and
// the green on the right, fitted to a drawing area of area_w x area_h
// (128x56 on two panels, 64x48 on one). The whole center line fits,
// doglegs too, and the drawing keeps its proportions.
inline ShotHole shot_hole(const PackedCourse &c, const PackedHole &ph, uint16_t yards, int area_w, int area_h) {
  using shot_detail::clampf;
  ShotHole h;
  h.number = ph.number;
  h.par = ph.par;
  h.yards = yards;
  h.area_w = static_cast<uint8_t>(area_w);
  h.area_h = static_cast<uint8_t>(area_h);
  const float area_aspect = static_cast<float>(area_w) / static_cast<float>(area_h);
  h.course = &c;
  h.packed = &ph;
  HoleXf &x = h.xf;
  x.aspect = c.aspect_milli / 1000.0f;
  const PackedPoint &p0 = c.points[ph.line_first];
  const PackedPoint &p1 = c.points[ph.line_first + ph.line_count - 1];
  x.tx = unpack(p0.x) * x.aspect;
  x.ty = unpack(p0.y);
  float dx = unpack(p1.x) * x.aspect - x.tx, dy = unpack(p1.y) - x.ty;
  float len = std::sqrt(dx * dx + dy * dy);
  if (len <= 0) len = 1e-3f, dx = len;
  x.ax = dx / len;
  x.ay = dy / len;
  x.inv_len = 1.0f / len;
  // Along and across the tee to green line, in units of its length.
  float a_lo = 0, a_hi = 1, c_lo = 1e9f, c_hi = -1e9f;
  for (int i = 0; i < ph.line_count; i++) {
    const PackedPoint &p = c.points[ph.line_first + i];
    const float ex = unpack(p.x) * x.aspect - x.tx, ey = unpack(p.y) - x.ty;
    const float a = (ex * x.ax + ey * x.ay) * x.inv_len;
    const float cc = (-ex * x.ay + ey * x.ax) * x.inv_len;
    a_lo = a < a_lo ? a : a_lo;
    a_hi = a > a_hi ? a : a_hi;
    c_lo = cc < c_lo ? cc : c_lo;
    c_hi = cc > c_hi ? cc : c_hi;
  }
  const float span = a_hi - a_lo;
  const float half0 = 0.5f / area_aspect / 0.84f * span;
  float half = (c_hi - c_lo) / 2 * 1.3f;
  if (half < half0) half = half0;
  x.a_min = a_lo;
  x.mid = (c_hi + c_lo) / 2;
  x.inv_2half = 1.0f / (2 * half);
  x.k = 0.84f / span * (half0 / half);

  // The center line, its middle points dropped if there are too many.
  const int n = ph.line_count;
  const int keep = n < ShotHole::kMaxPath ? n : ShotHole::kMaxPath;
  for (int i = 0; i < keep; i++) {
    const int src = keep > 1 ? (i * (n - 1)) / (keep - 1) : 0;
    const PackedPoint &p = c.points[ph.line_first + src];
    h.path[i] = x.map(p.x, p.y);
  }
  h.path_len = static_cast<uint8_t>(keep);

  // The green is the green outline nearest the end of the line; bunkers are
  // each bunker outline's box, with a spot inside the outline.
  const GenPoint end = h.path[h.path_len - 1];
  float best = 1e9f;
  for (int r = 0; r < ph.ref_count; r++) {
    const PackedShape &s = shot_detail::shape(h, r);
    if (s.kind != ShapeKind::GREEN && s.kind != ShapeKind::BUNKER) continue;
    float ulo = 1e9f, uhi = -1e9f, vlo = 1e9f, vhi = -1e9f, su = 0, sv = 0;
    for (int i = 0; i < s.count; i++) {
      const GenPoint q = shot_detail::shape_point(h, s, i);
      ulo = q.u < ulo ? q.u : ulo;
      uhi = q.u > uhi ? q.u : uhi;
      vlo = q.v < vlo ? q.v : vlo;
      vhi = q.v > vhi ? q.v : vhi;
      su += q.u;
      sv += q.v;
    }
    const GenEllipse e{(ulo + uhi) / 2, (vlo + vhi) / 2, (uhi - ulo) / 2, (vhi - vlo) / 2};
    if (s.kind == ShapeKind::GREEN) {
      const float d = shot_detail::dist(end, GenPoint{e.cu, e.cv});
      if (d < best) {
        best = d;
        h.green = e;
      }
    } else if (h.bunker_count < ShotHole::kMaxBunkers) {
      // The box's middle if it's in the outline, else the corners' average,
      // else part way from that toward each corner.
      const GenPoint mean{su / s.count, sv / s.count};
      auto holds = [&h, &s, area_w, area_h](GenPoint q) {
        // In the outline by a pixel and a half all round, and not under a tee.
        const float mu = 1.5f / (area_w - 1), mv = 1.5f / (area_h - 1);
        const GenPoint probes[5] = {q, {q.u - mu, q.v}, {q.u + mu, q.v}, {q.u, q.v - mv}, {q.u, q.v + mv}};
        for (const GenPoint &p : probes)
          if (!shot_detail::in_outline(h, s, p)) return false;
        for (int t = 0; t < h.packed->ref_count; t++) {
          const PackedShape &o = shot_detail::shape(h, t);
          if (o.kind == ShapeKind::TEE && shot_detail::in_outline(h, o, q)) return false;
        }
        return true;
      };
      GenPoint spot{e.cu, e.cv};
      if (!holds(spot)) spot = mean;
      for (int i = 0; i < s.count * 2 && !holds(spot); i++) {
        const GenPoint q = shot_detail::shape_point(h, s, i % s.count);
        const float f = i < s.count ? 0.3f : 0.55f;
        spot = {shot_detail::lerpf(mean.u, q.u, f), shot_detail::lerpf(mean.v, q.v, f)};
      }
      if (!holds(spot)) continue;  // too thin to hold a ball
      h.bunkers[h.bunker_count] = e;
      h.bunker_spot[h.bunker_count++] = spot;
    }
  }
  if (best > 1e8f) h.green = GenEllipse{end.u, end.v, 0.03f, 0.08f};  // no green outline: one at the end
  if (h.green.ru < 0.02f) h.green.ru = 0.02f;
  if (h.green.rv < 0.06f) h.green.rv = 0.06f;
  h.green.cu = clampf(h.green.cu, 0.05f, 0.95f);
  h.green.cv = clampf(h.green.cv, 0.08f, 0.92f);
  h.cup = {h.green.cu, h.green.cv};
  if (ph.par > 3) {
    h.fw_from = 0.2f;
    h.fw_to = 0.95f;
  }
  h.fw_width = 0.09f;
  GenRandom r(ph.number);
  for (int i = 0; i < ShotHole::kMaxTrees; i++) {
    const float u = r.unit();
    const float v = (r.next() & 1) ? r.uniform(0.0f, 0.1f) : r.uniform(0.9f, 1.0f);
    h.trees[h.tree_count++] = {u, v};
  }
  shot_detail::clear_trees(h);
  return h;
}

enum class ShotKind : uint8_t { TEE, DRIVE, APPROACH, CHIP, PUTT, CURL };

// One stroke: from where it was hit to where it stopped. A CURL is a putt
// that runs round the cup and stays out.
struct Shot {
  ShotKind kind = ShotKind::TEE;
  GenPoint from{};
  GenPoint to{};
  bool holed = false;
  bool wasted = false;  // a full shot past regulation, which may end in a bunker
};

struct ShotPlan {
  // More strokes than this aren't planned (count 0): the page shows the
  // score without the replay rather than fewer shots than were played.
  static constexpr int kMaxShots = 12;
  std::array<Shot, kMaxShots> shots{};
  uint8_t count = 0;
  uint8_t putts = 0;
};

inline bool is_putt(ShotKind k) { return k == ShotKind::PUTT || k == ShotKind::CURL; }

// Where a landing point may go: inside the frame with room for the ball.
inline GenPoint shot_fit(GenPoint p) {
  return {shot_detail::clampf(p.u, 0.04f, 0.96f), shot_detail::clampf(p.v, 0.08f, 0.92f)};
}

inline bool shot_fits(GenPoint p) { return p.u >= 0.04f && p.u <= 0.96f && p.v >= 0.08f && p.v <= 0.92f; }

// The margins a search tries, widest first, the last none: in pixels on
// the hole, as a share of the green's size on the close-up, and in pixels
// on the hole for a ball on the green. With no margin the spot's own pixel
// still has to show the right lie.
constexpr float kShotPxMargins[3] = {2.0f, 1.0f, 0.0f};
constexpr float kShotGreenMargins[3] = {0.1f, 0.05f, 0.0f};
constexpr float kShotGreenPxMargins[3] = {1.0f, 0.5f, 0.0f};

// A spot on the green for a ball to stop: inside `f` of the green's radius,
// green on the hole's drawing and on the close-up, and clear of the
// bunkers by search margin `m`.
inline bool green_spot_ok(const ShotHole &h, GenPoint p, float f, int m = 0) {
  if (shot_detail::ell(p, h.green) > f * f || !shot_fits(p)) return false;
  if (hole_px_lie(h, hole_px_x(h, p), hole_px_y(h, p)) != Lie::GREEN) return false;
  const GenPoint c = green_to_px_held(h, p);
  const int cx = shot_detail::iround(c.u), cy = shot_detail::iround(c.v);
  if (green_px_lie(h, cx, cy) != Lie::GREEN) return false;
  if (kShotGreenPxMargins[m] <= 0) return true;
  // The ball is 2 px wide on the close-up: its neighbours are green too.
  if (green_px_lie(h, cx + 1, cy) != Lie::GREEN || green_px_lie(h, cx, cy + 1) != Lie::GREEN ||
      green_px_lie(h, cx - 1, cy) != Lie::GREEN || green_px_lie(h, cx, cy - 1) != Lie::GREEN)
    return false;
  const float px = kShotGreenPxMargins[m];
  if (hole_hazard(h, p, px / (h.area_w - 1), px / (h.area_h - 1))) return false;
  return !hole_hazard(h, p, h.green.ru * kShotGreenMargins[m], h.green.rv * kShotGreenMargins[m], false);
}

// A spot on the fringe, as the hole's drawing shows it, `px` pixels clear
// of hazards.
inline bool fringe_spot_ok(const ShotHole &h, GenPoint p, float px) {
  if (!shot_fits(p)) return false;
  if (hole_px_lie(h, hole_px_x(h, p), hole_px_y(h, p)) != Lie::FRINGE) return false;
  return px <= 0 || !hole_hazard(h, p, px / (h.area_w - 1), px / (h.area_h - 1));
}

// The shots for `strokes` on hole `h`, the same for the same seed. Putts
// follow the score against par: an eagle or better on a par 3 or 4 holes
// out from off the green, under par takes one putt, par or bogey two, and
// double bogey or worse two or three. Regulation shots spread along the
// fairway, stepping along it to keep off water, sand and trees; a wasted
// one goes into the bunker nearest where it would have landed. On a hole
// with no fairway (a par 3) a miss stops on the fringe short of the green.
// With two putts or more, `curl_percent` of the time the putt before the
// last runs round the cup and out.
inline ShotPlan plan_shots(const ShotHole &h, int strokes, uint32_t seed, int curl_percent = 30) {
  using shot_detail::clampf;
  using shot_detail::dist;
  ShotPlan plan;
  if (strokes < 1 || strokes > ShotPlan::kMaxShots || h.path_len < 2) return plan;
  GenRandom r(seed * 7u + h.number * 13u + static_cast<uint32_t>(strokes));
  const GenPoint tee = h.path[0];
  const GenPoint cup = h.cup;
  const int par = h.par;
  auto add = [&plan](ShotKind k, GenPoint a, GenPoint b, bool holed, bool wasted) {
    Shot &s = plan.shots[plan.count++];
    s.kind = k;
    s.from = a;
    s.to = b;
    s.holed = holed;
    s.wasted = wasted;
  };
  if (strokes == 1) {
    add(ShotKind::TEE, tee, cup, true, false);
    return plan;
  }
  int putts;
  if (strokes <= par - 2 && par <= 4) {
    putts = 0;
  } else if (strokes < par) {
    putts = 1;
  } else if (strokes >= par + 2) {
    putts = r.unit() < 0.6f ? 2 : 3;
  } else {
    putts = 2;
  }
  if (putts > strokes - 1) putts = strokes - 1;
  const int full = strokes - putts;
  const int regulation = par - 2 > 1 ? par - 2 : 1;
  const int wasted_at = full > regulation ? static_cast<int>(r.next() % static_cast<uint32_t>(full - 1)) : -1;
  GenPoint pos = tee;
  for (int i = 0; i < full; i++) {
    const bool last = i == full - 1;
    const bool wasted = i == wasted_at;
    GenPoint end;
    if (last) {
      if (putts == 0) {
        end = cup;
      } else {
        // On the green: near the cup for one putt, farther for more. Round
        // the cup and closer in until the spot is clear.
        const float far = putts == 1 ? 0.35f : 0.8f;
        const float a0 = r.uniform(0.0f, 6.2831853f);
        end = cup;
        bool found = false;
        for (int m = 0; m < 3 && !found; m++)
          for (int ring = 0; ring < 5 && !found; ring++)
            for (int j = 0; j < 8 && !found; j++) {
              const float a = a0 + j * 0.7853982f, f = far * (1 - ring * 0.18f);
              const GenPoint q{cup.u + std::cos(a) * h.green.ru * f, cup.v + std::sin(a) * h.green.rv * f};
              if (green_spot_ok(h, q, 0.85f, m)) end = q, found = true;
            }
      }
    } else if (!hole_has_fairway(h)) {
      // Short of a green with no fairway: on the fringe toward the tee, or
      // if there's no dry fringe (an island), the front of the green.
      const float a0 =
          std::atan2((tee.v - h.green.cv) / h.green.rv, (tee.u - h.green.cu) / h.green.ru) + r.uniform(-0.5f, 0.5f);
      end = cup;
      bool found = false;
      static constexpr float kFringe[3] = {1.08f, 1.04f, 1.12f};
      for (int m = 1; m < 3 && !found; m++)
        for (int j = 0; j < 9 && !found; j++) {
          const float a = a0 + ((j & 1) ? 1 : -1) * ((j + 1) / 2) * 0.35f;
          for (int f = 0; f < 3 && !found; f++) {
            const GenPoint q{h.green.cu + std::cos(a) * h.green.ru * kFringe[f],
                             h.green.cv + std::sin(a) * h.green.rv * kFringe[f]};
            if (fringe_spot_ok(h, q, kShotPxMargins[m])) end = q, found = true;
          }
        }
      for (int m = 0; m < 3 && !found; m++)
        for (int j = 0; j < 18 && !found; j++) {
          const float a = a0 + ((j & 1) ? 1 : -1) * ((j + 1) / 2) * 0.35f;
          const float f = j < 9 ? 0.7f : 0.45f;
          const GenPoint q{h.green.cu + std::cos(a) * h.green.ru * f, h.green.cv + std::sin(a) * h.green.rv * f};
          if (green_spot_ok(h, q, 0.85f, m)) end = q, found = true;
        }
    } else {
      float s = (i + 1) / (full <= regulation ? static_cast<float>(full) : regulation + 0.4f);
      const float lo = (h.fw_from > 0.25f ? h.fw_from : 0.25f) + 0.03f, hi = (h.fw_to < 0.85f ? h.fw_to : 0.85f);
      s = clampf(s, lo, hi);
      const float off = r.uniform(-0.04f, 0.04f);
      // Step up and down the line, off its middle and on it, until the spot
      // is fairway and clear; then again with a narrower margin.
      end = shot_fit(hole_point_at(h, s));
      bool found = false;
      const float offs[3] = {off, 0.0f, -off};
      for (int m = 0; m < 3 && !found; m++)
        for (int j = 0; j < 61 && !found; j++) {
          const float ss = s + ((j & 1) ? 1 : -1) * 0.02f * ((j + 1) / 2);
          if (ss < lo || ss > hi) continue;
          const GenPoint p = hole_point_at(h, ss), tg = hole_tangent_at(h, ss);
          for (int o = 0; o < 3 && !found; o++) {
            const GenPoint q = shot_fit({p.u - tg.v * offs[o], p.v + tg.u * offs[o]});
            if (on_fairway(h, q) && (kShotPxMargins[m] <= 0 || !hole_hazard(h, q, kShotPxMargins[m] / (h.area_w - 1),
                                                                                  kShotPxMargins[m] / (h.area_h - 1))))
              end = q, found = true;
          }
        }
    }
    if (wasted) {
      int nb = -1;
      for (int b = 0; b < h.bunker_count; b++) {
        if (!shot_fits(h.bunker_spot[b])) continue;
        if (nb < 0 || dist(h.bunker_spot[b], end) < dist(h.bunker_spot[nb], end)) nb = b;
      }
      if (nb >= 0) end = h.bunker_spot[nb];
    }
    end = shot_fit(end);
    ShotKind kind;
    if (i == 0) {
      kind = par == 3 ? ShotKind::TEE : ShotKind::DRIVE;
    } else if (dist(pos, {h.green.cu, h.green.cv}) < 0.16f) {
      kind = ShotKind::CHIP;
    } else {
      kind = ShotKind::APPROACH;
    }
    add(kind, pos, end, last && putts == 0, wasted);
    pos = end;
  }
  for (int j = 0; j < putts; j++) {
    const bool last = j == putts - 1;
    GenPoint end = cup;
    if (!last) {
      // Most of the way to the cup, a little off line.
      const float k = r.uniform(0.75f, 0.92f);
      const float ju = r.uniform(-0.006f, 0.006f), jv = r.uniform(-0.02f, 0.02f);
      end = {shot_detail::lerpf(pos.u, cup.u, 0.95f), shot_detail::lerpf(pos.v, cup.v, 0.95f)};
      bool found = false;
      for (int m = 0; m < 3 && !found; m++)
        for (int tries = 0; tries < 4 && !found; tries++) {
          const float kk = k + (1 - k) * tries * 0.25f;
          const GenPoint q{shot_detail::lerpf(pos.u, cup.u, kk) + ju, shot_detail::lerpf(pos.v, cup.v, kk) + jv};
          if (green_spot_ok(h, q, 0.9f, m)) end = q, found = true;
        }
    }
    add(ShotKind::PUTT, pos, end, last, false);
    pos = end;
  }
  plan.putts = static_cast<uint8_t>(putts);
  // Drawn last so the curl doesn't change any other shot.
  if (putts >= 2 && static_cast<int>(r.next() % 100u) < curl_percent) plan.shots[plan.count - 2].kind = ShotKind::CURL;
  return plan;
}

}  // namespace golf
