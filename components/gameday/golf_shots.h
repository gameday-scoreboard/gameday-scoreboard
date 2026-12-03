// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The shots behind a golfer's score on one hole, for the hole cam.
//
// ESPN sends each golfer's strokes on a hole, not where the ball went. So
// the shots here are planned to fit the real count and claim nothing more:
// as many shots as strokes, each ending on the fairway or the green (a shot
// past regulation may find a bunker), the last one in the cup. The same
// hole, strokes and seed always give the same shots, so a replay looks the
// same on every panel.
//
// A ShotHole is one hole in hole space (golf_hole_gen.h: u 0 to 1 left to
// right, v 0 to 1 top to bottom, tee on the left, green on the right), made
// from a generated hole (gen_hole) or turned out of a packed real course
// (golf_holes.h), for a drawing area of a given width over height.
//
// Fixed arrays only: no heap, safe to call from draw code. A ShotHole is
// about 650 bytes and a ShotPlan about 300; the page keeps one of each.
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
  float aspect = 128.0f / 56.0f;  // the drawing area's width over height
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

// How far p is from the center line, in units of the drawing's height (as
// the fairway's width is), and how far along the line (0 to 1) the nearest
// point is. Measured as the drawing measures it.
inline float hole_line_dist(const ShotHole &h, GenPoint p, float *along) {
  const float aspect = h.aspect;
  float total = 0;
  for (int i = 1; i < h.path_len; i++) {
    const float du = (h.path[i].u - h.path[i - 1].u) * aspect, dv = h.path[i].v - h.path[i - 1].v;
    total += std::sqrt(du * du + dv * dv);
  }
  float best = 1e9f, best_along = 0, acc = 0;
  const GenPoint q{p.u * aspect, p.v};
  for (int i = 1; i < h.path_len; i++) {
    const GenPoint a{h.path[i - 1].u * aspect, h.path[i - 1].v}, b{h.path[i].u * aspect, h.path[i].v};
    float t = 0;
    const float d = shot_detail::seg_dist(q, a, b, &t);
    const float l = shot_detail::dist(a, b);
    if (d < best) {
      best = d;
      best_along = total > 0 ? (acc + t * l) / total : 0;
    }
    acc += l;
  }
  if (along) *along = best_along;
  return best;
}

inline bool hole_has_fairway(const ShotHole &h) { return h.fw_from <= h.fw_to; }

// True when p is on the fairway, away from its edges.
inline bool on_fairway(const ShotHole &h, GenPoint p) {
  if (!hole_has_fairway(h)) return false;
  float along = 0;
  const float d = hole_line_dist(h, p, &along);
  return d < h.fw_width * 0.7f && along >= h.fw_from + 0.02f && along <= h.fw_to - 0.02f;
}

// True when p, or anything within (mu, mv) of it, is somewhere a planned
// ball shouldn't stop on its way to the cup: water, a stream, a bunker, a
// tee, or under a tree. A wasted shot's bunker is picked on purpose.
inline bool hole_hazard(const ShotHole &h, GenPoint p, float mu = 0.02f, float mv = 0.035f) {
  using shot_detail::ell;
  const GenPoint probes[5] = {p, {p.u - mu, p.v}, {p.u + mu, p.v}, {p.u, p.v - mv}, {p.u, p.v + mv}};
  for (const GenPoint &q : probes) {
    for (int i = 0; i < h.water_count; i++)
      if (ell(q, h.water[i]) <= 1.0f) return true;
    if (h.island && ell(q, h.green) > 1.3f * 1.3f) return true;
    if (!h.course)
      for (int i = 0; i < h.bunker_count; i++)
        if (ell(q, h.bunkers[i]) <= 1.0f) return true;
    for (int i = 0; i < h.tree_count; i++)
      if (std::fabs(q.u - h.trees[i].u) < 0.02f && std::fabs(q.v - h.trees[i].v) < 0.05f) return true;
    if (h.course && h.packed) {
      for (int r = 0; r < h.packed->ref_count; r++) {
        const PackedShape &s = shot_detail::shape(h, r);
        if (s.kind == ShapeKind::WATER || s.kind == ShapeKind::BUNKER || s.kind == ShapeKind::TEE) {
          if (shot_detail::in_outline(h, s, q)) return true;
        } else if (s.kind == ShapeKind::STREAM) {
          for (int i = 1; i < s.count; i++)
            if (shot_detail::seg_dist(q, shot_detail::shape_point(h, s, i - 1), shot_detail::shape_point(h, s, i), nullptr) <
                0.03f)
              return true;
        }
      }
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
    bool keep = hole_line_dist(h, t, nullptr) > h.fw_width + 0.08f && ell(t, h.green) > 2.2f * 2.2f;
    for (int b = 0; keep && b < h.bunker_count; b++) {
      const GenEllipse &e = h.bunkers[b];
      if (ell(t, GenEllipse{e.cu, e.cv, e.ru + 0.03f, e.rv + 0.06f}) <= 1.0f) keep = false;
    }
    if (keep) h.trees[n++] = t;
  }
  h.tree_count = n;
}

}  // namespace shot_detail

// A generated hole as a ShotHole, for an area `area_aspect` times as wide as tall.
inline ShotHole shot_hole(const GenHole &g, float area_aspect = 128.0f / 56.0f) {
  ShotHole h;
  h.number = g.number;
  h.par = g.par >= 3 && g.par <= 6 ? g.par : g.shape_par;  // ESPN's par sets the putts
  h.yards = g.yards;
  h.aspect = area_aspect;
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
// the green on the right, fitted to an area `area_aspect` times as wide as
// tall (128x56 is 2.29, 64x48 is 1.33). The whole center line fits, doglegs
// too, and the drawing keeps its proportions.
inline ShotHole shot_hole(const PackedCourse &c, const PackedHole &ph, uint16_t yards, float area_aspect) {
  using shot_detail::clampf;
  ShotHole h;
  h.number = ph.number;
  h.par = ph.par;
  h.yards = yards;
  h.aspect = area_aspect;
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
      GenPoint spot{e.cu, e.cv};
      if (!shot_detail::in_outline(h, s, spot)) spot = mean;
      for (int i = 0; i < s.count && !shot_detail::in_outline(h, s, spot); i++) {
        const GenPoint q = shot_detail::shape_point(h, s, i);
        spot = {shot_detail::lerpf(mean.u, q.u, 0.5f), shot_detail::lerpf(mean.v, q.v, 0.5f)};
      }
      if (!shot_detail::in_outline(h, s, spot)) continue;  // too thin to hold a ball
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

// A spot on the green for a ball to stop: inside `f` of the green's radius
// and clear of the bunkers beside it, by a tenth of the green's size.
inline bool green_spot_ok(const ShotHole &h, GenPoint p, float f) {
  return shot_detail::ell(p, h.green) <= f * f && shot_fits(p) && !hole_hazard(h, p, h.green.ru * 0.1f, h.green.rv * 0.1f);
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
        for (int ring = 0; ring < 4 && !found; ring++)
          for (int j = 0; j < 8 && !found; j++) {
            const float a = a0 + j * 0.7853982f, f = far * (1 - ring * 0.22f);
            const GenPoint q{cup.u + std::cos(a) * h.green.ru * f, cup.v + std::sin(a) * h.green.rv * f};
            if (green_spot_ok(h, q, 0.85f)) end = q, found = true;
          }
      }
    } else if (!hole_has_fairway(h)) {
      // Short of a green with no fairway: on the fringe toward the tee.
      const float du = tee.u - h.green.cu, dv = tee.v - h.green.cv;
      const float l = std::sqrt(du * du + dv * dv);
      const float a0 = std::atan2(dv / h.green.rv, du / h.green.ru) + r.uniform(-0.5f, 0.5f);
      end = {h.green.cu + (l > 0 ? du / l : -1) * h.green.ru * 1.08f, h.green.cv + (l > 0 ? dv / l : 0) * h.green.rv * 1.08f};
      for (int j = 0; j < 9; j++) {
        const float a = a0 + ((j & 1) ? 1 : -1) * ((j + 1) / 2) * 0.35f;
        const GenPoint q{h.green.cu + std::cos(a) * h.green.ru * 1.08f, h.green.cv + std::sin(a) * h.green.rv * 1.08f};
        if (shot_fits(q) && !hole_hazard(h, q, 0.01f, 0.02f)) {
          end = q;
          break;
        }
      }
    } else {
      float s = (i + 1) / (full <= regulation ? static_cast<float>(full) : regulation + 0.4f);
      const float lo = (h.fw_from > 0.25f ? h.fw_from : 0.25f) + 0.03f, hi = (h.fw_to < 0.85f ? h.fw_to : 0.85f);
      s = clampf(s, lo, hi);
      const float off = r.uniform(-0.04f, 0.04f);
      // Step up and down the line, then down its middle, until it's clear.
      end = shot_fit(hole_point_at(h, s));
      bool found = false;
      for (int j = 0; j < 24 && !found; j++) {
        const float ss = clampf(s + ((j / 2) & 1 ? 1 : -1) * 0.03f * ((j / 2 + 1) / 2), lo, hi);
        const float o = (j & 1) ? 0.0f : off;
        const GenPoint p = hole_point_at(h, ss), tg = hole_tangent_at(h, ss);
        const GenPoint q = shot_fit({p.u - tg.v * o, p.v + tg.u * o});
        if (on_fairway(h, q) && !hole_hazard(h, q)) end = q, found = true;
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
      for (int tries = 0; tries < 4; tries++) {
        const float kk = k + (1 - k) * tries * 0.25f;
        const GenPoint q{shot_detail::lerpf(pos.u, cup.u, kk) + ju, shot_detail::lerpf(pos.v, cup.v, kk) + jv};
        if (green_spot_ok(h, q, 0.9f)) {
          end = q;
          break;
        }
        end = {shot_detail::lerpf(pos.u, cup.u, 0.95f), shot_detail::lerpf(pos.v, cup.v, 0.95f)};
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
