// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The hole cam: one golfer's hole replayed from the score, seen from above.
// The hole first, then for each full shot a swing (with the golfer in an
// inset), the flight with its shadow and trail, and the ball settling; for
// the putts a quick zoom into the green, a stroke and the roll; the drop
// into the cup; then the result.
//
// This file is the timing and the motion: which part of the replay plays at
// t seconds, where the ball is on the panel and how high, and the golfer's
// club angle. golf_holecam_draw.h paints it. Pure functions over fixed
// arrays: no heap, no ESPHome or LVGL.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>

#include "golf_shots.h"

namespace golf {

enum class CamSeg : uint8_t { INTRO, SWING, FLIGHT, SETTLE, ZOOM, STROKE, PUTT, CURL, DROP, RESULT };
enum class CamView : uint8_t { HOLE, ZOOM, GREEN };

// Seconds each part takes. A flight takes 0.6 s plus up to 1.6 s more for
// a shot the length of the hole.
constexpr float kCamIntro = 1.2f;
constexpr float kCamSwing = 0.9f;
constexpr float kCamSettle = 0.45f;
constexpr float kCamZoom = 0.5f;
constexpr float kCamStroke = 0.5f;
constexpr float kCamPutt = 1.5f;
constexpr float kCamCurl = 2.6f;
constexpr float kCamDrop = 0.8f;
constexpr float kCamResult = 2.8f;

// Where the hole is drawn on the panel: below an 8 px header, and on one
// panel above an 8 px footer too. The page writes the text in those.
struct CamArea {
  int x, y, w, h;
};

inline CamArea cam_area(int w, int h) { return w >= 128 ? CamArea{0, 8, w, h - 8} : CamArea{0, 8, w, h - 16}; }

struct CamSegment {
  float t0 = 0, t1 = 0;
  CamSeg kind = CamSeg::INTRO;
  int8_t shot = -1;  // into the plan; -1 for the intro and the result
};

struct CamTimeline {
  // The intro, the result, one zoom, and at most swing, flight, settle and
  // drop (or stroke, putt and drop) for each shot.
  static constexpr int kMaxSegments = 3 + ShotPlan::kMaxShots * 4;
  std::array<CamSegment, kMaxSegments> seg{};
  uint8_t count = 0;
  float duration = 0;
};

inline float cam_flight_time(const Shot &s) {
  const float d = shot_detail::dist(s.from, s.to);
  return 0.6f + 1.6f * (d < 1.0f ? d : 1.0f);
}

inline CamTimeline cam_timeline(const ShotPlan &plan) {
  CamTimeline tl;
  float t = 0;
  auto add = [&tl, &t](CamSeg k, int shot, float d) {
    CamSegment &s = tl.seg[tl.count++];
    s.t0 = t;
    s.t1 = t + d;
    s.kind = k;
    s.shot = static_cast<int8_t>(shot);
    t += d;
  };
  add(CamSeg::INTRO, -1, kCamIntro);
  bool on_green = false;
  for (int i = 0; i < plan.count; i++) {
    const Shot &s = plan.shots[i];
    if (is_putt(s.kind)) {
      if (!on_green) {
        add(CamSeg::ZOOM, i, kCamZoom);
        on_green = true;
      }
      add(CamSeg::STROKE, i, kCamStroke);
      if (s.kind == ShotKind::CURL)
        add(CamSeg::CURL, i, kCamCurl);
      else
        add(CamSeg::PUTT, i, kCamPutt);
    } else {
      add(CamSeg::SWING, i, kCamSwing);
      add(CamSeg::FLIGHT, i, cam_flight_time(s));
      add(CamSeg::SETTLE, i, kCamSettle);
    }
    if (s.holed) add(CamSeg::DROP, i, kCamDrop);
  }
  add(CamSeg::RESULT, -1, kCamResult);
  tl.duration = t;
  return tl;
}

// What plays at t: the part, its shot, how far through it (0 to 1) and the
// view. Past the end it stays on the result's last frame.
struct CamPhase {
  CamSeg kind = CamSeg::RESULT;
  int shot = -1;
  float k = 1;
  int index = 0;
  CamView view = CamView::HOLE;
};

inline CamPhase cam_phase(const CamTimeline &tl, float t) {
  CamPhase p;
  if (tl.count == 0) return p;
  int idx = tl.count - 1;
  float k = 1;
  for (int i = 0; i < tl.count; i++) {
    const CamSegment &s = tl.seg[i];
    if (t >= s.t0 && t < s.t1) {
      idx = i;
      k = (t - s.t0) / (s.t1 - s.t0);
      break;
    }
  }
  if (t < 0) idx = 0, k = 0;
  p.kind = tl.seg[idx].kind;
  p.shot = tl.seg[idx].shot;
  p.k = k;
  p.index = idx;
  for (int i = 0; i < tl.count; i++) {
    if (tl.seg[i].kind != CamSeg::ZOOM) continue;
    if (i == idx) p.view = CamView::ZOOM;
    else if (i < idx) p.view = CamView::GREEN;
  }
  // The result of a hole that ended on the green stays on the green.
  if (p.kind == CamSeg::RESULT && p.view == CamView::ZOOM) p.view = CamView::GREEN;
  if (p.shot < 0 && p.kind == CamSeg::RESULT && tl.count > 1) p.shot = tl.seg[tl.count - 2].shot;
  return p;
}

// How many shots have been played by t: flights and putts that have ended.
inline int cam_shots_done(const CamTimeline &tl, float t) {
  int n = 0;
  for (int i = 0; i < tl.count; i++) {
    const CamSeg k = tl.seg[i].kind;
    if ((k == CamSeg::FLIGHT || k == CamSeg::PUTT || k == CamSeg::CURL) && t >= tl.seg[i].t1) n++;
  }
  return n;
}

inline float cam_ease(float t) {
  t = shot_detail::clampf(t, 0.0f, 1.0f);
  return t * t * (3 - 2 * t);
}

inline float cam_ease_out(float t) {
  t = shot_detail::clampf(t, 0.0f, 1.0f);
  return 1 - (1 - t) * (1 - t);
}

// ------------------------------------------------------------- the swing

// Club angles in degrees on screen (y down): 0 points right, 90 straight
// down, 180 left, 215 up and behind. The backswing turns the angle up, the
// downswing and follow-through turn it down past 0 to over the shoulder.
// The hole cam's swing: the films keep the same four numbers
// (golf_sprites.h kAddress and on) with their own easing, so change both
// together. Both headers share one build unit on the panel, so the names
// differ.
constexpr float kSwingAddress = 78;
constexpr float kCamSwingTop = 215;
constexpr float kSwingFinish = -115;
constexpr float kSwingImpact = 0.62f;  // of the way through the swing

// The club's angle t (0 to 1) through a full swing or a putt.
inline float swing_angle(float t, bool putt) {
  if (putt) {
    if (t < 0.4f) return 90 + 16 * cam_ease(t / 0.4f);
    if (t < 0.62f) return 106 - 34 * ((t - 0.4f) / 0.22f);
    return 72;
  }
  if (t < 0.12f) return kSwingAddress;
  if (t < 0.5f) return kSwingAddress + (kCamSwingTop - kSwingAddress) * cam_ease((t - 0.12f) / 0.38f);
  if (t < kSwingImpact) return kCamSwingTop + (kSwingAddress - kCamSwingTop) * ((t - 0.5f) / (kSwingImpact - 0.5f));
  if (t < 0.82f) return kSwingAddress + (kSwingFinish - kSwingAddress) * cam_ease_out((t - kSwingImpact) / (0.82f - kSwingImpact));
  return kSwingFinish;
}

// ------------------------------------------------------------ projections

struct CamPx {
  float x = 0, y = 0;
};

// Hole space to the panel, over the whole hole.
inline CamPx cam_hole_px(const CamArea &a, GenPoint p) {
  return {a.x + p.u * (a.w - 1), a.y + p.v * (a.h - 1)};
}

// The green close-up: the cup 68% across and half way down, the green half
// the area wide either side.
// (green_to_px in golf_shots.h, placed on the area.)
inline CamPx cam_green_px_raw(const CamArea &a, const ShotHole &h, GenPoint p) {
  const GenPoint q = green_to_px(h, p);
  return {a.x + q.u, a.y + q.v};
}

// The same, with points off the area held 2 px inside it.
inline CamPx cam_green_px(const CamArea &a, const ShotHole &h, GenPoint p) {
  const GenPoint q = green_to_px_held(h, p);
  return {a.x + q.u, a.y + q.v};
}

// The cup's radius in the close-up, in pixels.
inline float cam_cup_radius(const CamArea &a) { return a.w >= 100 ? 2.0f : 1.5f; }

// --------------------------------------------------------------- the ball

struct CamBall {
  bool visible = false;
  CamView view = CamView::HOLE;
  float x = 0, y = 0;    // the ball on the panel, height included
  float gx = 0, gy = 0;  // the ground under it (the shadow)
  float height = 0;      // pixels above the ground
};

// The top of a flight, in pixels: 5 px for a tap up to 21 px for a shot
// the length of the hole, held low enough that the ball stays on the area.
inline float cam_flight_peak(const CamArea &a, const Shot &s) {
  const float d = shot_detail::dist(s.from, s.to);
  float peak = 5 + 16 * (d < 1.0f ? d : 1.0f);
  const CamPx pa = cam_hole_px(a, s.from), pb = cam_hole_px(a, s.to);
  const float room = (pa.y < pb.y ? pa.y : pb.y) - (a.y + 1);
  if (peak > room) peak = room > 0 ? room : 0;
  return peak;
}

// A putt's roll, eased to a stop and bent a little off the straight line.
inline GenPoint cam_putt_at(const Shot &s, float k) {
  const float e = cam_ease_out(k);
  const GenPoint a = s.from, b = s.to;
  const float mu = (a.u + b.u) / 2 + (b.v - a.v) * 0.12f;
  const float mv = (a.v + b.v) / 2 - (b.u - a.u) * 0.12f;
  return {(1 - e) * (1 - e) * a.u + 2 * (1 - e) * e * mu + e * e * b.u,
          (1 - e) * (1 - e) * a.v + 2 * (1 - e) * e * mv + e * e * b.v};
}

// A putt that curls: up to the rim, 230 degrees round it, and out to where
// it stops. In close-up pixels.
inline CamPx cam_curl_at(const CamArea &a, const ShotHole &h, const Shot &s, float k) {
  const CamPx from = cam_green_px(a, h, s.from), c = cam_green_px(a, h, h.cup), to = cam_green_px(a, h, s.to);
  const float rr = cam_cup_radius(a) + 1.5f;
  const float ang0 = std::atan2(from.y - c.y, from.x - c.x);
  const float turn = 230.0f * 3.14159265f / 180.0f;
  if (k < 0.5f) {
    const float e = cam_ease_out(k / 0.5f);
    const CamPx rim{c.x + std::cos(ang0) * rr, c.y + std::sin(ang0) * rr};
    return {shot_detail::lerpf(from.x, rim.x, e), shot_detail::lerpf(from.y, rim.y, e)};
  }
  if (k < 0.78f) {
    const float ang = ang0 + (k - 0.5f) / 0.28f * turn;
    return {c.x + std::cos(ang) * rr, c.y + std::sin(ang) * rr};
  }
  const float e = cam_ease_out((k - 0.78f) / 0.22f);
  const CamPx out{c.x + std::cos(ang0 + turn) * rr, c.y + std::sin(ang0 + turn) * rr};
  return {shot_detail::lerpf(out.x, to.x, e), shot_detail::lerpf(out.y, to.y, e)};
}

// The ball at t.
inline CamBall cam_ball(const ShotHole &h, const ShotPlan &plan, const CamTimeline &tl, const CamArea &a, float t) {
  CamBall b;
  const CamPhase p = cam_phase(tl, t);
  b.view = p.view;
  if (plan.count == 0) return b;
  auto at = [&](GenPoint q) {
    const CamPx px = b.view == CamView::HOLE ? cam_hole_px(a, q) : cam_green_px(a, h, q);
    b.gx = b.x = px.x;
    b.gy = b.y = px.y;
  };
  b.visible = true;
  switch (p.kind) {
    case CamSeg::INTRO:
      at(plan.shots[0].from);
      break;
    case CamSeg::RESULT:
      at(plan.shots[plan.count - 1].to);
      b.visible = b.view == CamView::HOLE;  // in the cup; the close-up shows the empty cup
      break;
    case CamSeg::SWING:
    case CamSeg::STROKE:
      at(plan.shots[p.shot].from);
      break;
    case CamSeg::ZOOM:
      at(plan.shots[p.shot].from);
      b.visible = false;  // the zoom is a picture of the hole
      break;
    case CamSeg::FLIGHT: {
      const Shot &s = plan.shots[p.shot];
      at({shot_detail::lerpf(s.from.u, s.to.u, p.k), shot_detail::lerpf(s.from.v, s.to.v, p.k)});
      b.height = 4 * cam_flight_peak(a, s) * p.k * (1 - p.k);
      b.y = b.gy - b.height;
      break;
    }
    case CamSeg::SETTLE: {
      at(plan.shots[p.shot].to);
      float hgt = 2.0f * std::fabs(std::sin(p.k * 6.2831853f)) * (1 - p.k);
      if (hgt > b.gy - a.y) hgt = b.gy - a.y;
      b.height = hgt;
      b.y = b.gy - hgt;
      break;
    }
    case CamSeg::PUTT:
      at(cam_putt_at(plan.shots[p.shot], p.k));
      break;
    case CamSeg::CURL: {
      const CamPx px = cam_curl_at(a, h, plan.shots[p.shot], p.k);
      b.gx = b.x = px.x;
      b.gy = b.y = px.y;
      break;
    }
    case CamSeg::DROP:
      at(plan.shots[p.shot].to);
      b.visible = false;  // gone into the cup
      break;
  }
  return b;
}

// Everything the hole cam needs for one golfer's hole, made once when the
// replay starts. About 1.5 KB: the page keeps it in PSRAM.
struct CamScene {
  ShotHole hole;
  ShotPlan plan;
  CamTimeline tl;
  CamArea area{0, 0, 0, 0};
  uint8_t strokes = 0;
};

inline CamScene cam_scene(const ShotHole &h, int strokes, uint32_t seed, int w, int ht) {
  CamScene s;
  s.hole = h;
  s.area = cam_area(w, ht);
  s.strokes = static_cast<uint8_t>(strokes > 0 && strokes < 255 ? strokes : 0);
  s.plan = plan_shots(s.hole, strokes, seed);
  s.tl = cam_timeline(s.plan);
  return s;
}

// A generated hole for a w x h panel.
inline CamScene cam_scene(const GenHole &g, int strokes, uint32_t seed, int w, int ht) {
  const CamArea a = cam_area(w, ht);
  return cam_scene(shot_hole(g, a.w, a.h), strokes, seed, w, ht);
}

// A packed real hole for a w x h panel, fitted to its drawing area.
inline CamScene cam_scene(const PackedCourse &c, const PackedHole &ph, uint16_t yards, int strokes, uint32_t seed, int w,
                          int ht) {
  const CamArea a = cam_area(w, ht);
  return cam_scene(shot_hole(c, ph, yards, a.w, a.h), strokes, seed, w, ht);
}

}  // namespace golf
