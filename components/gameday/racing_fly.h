// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Fly the track: the circuit seen from a camera car a little behind and
// above one driver, the followed one or the leader. The track is the same
// outline the map draws, laid flat and drawn in perspective; every car is
// where the map's estimate puts it (f1_target), so a gap on the timing
// screen is a gap on the road.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "racing_page.h"

namespace espn {

// The lap in the scene's own units, whatever the circuit: a second's gap is
// then about the same stretch of road at every Grand Prix.
constexpr float kFlyLap = 900.0f;
constexpr float kFlyHalf = 2.6f;    // half the road's width
constexpr float kFlyBack = 11.0f;   // the camera, behind its car along the lap
constexpr float kFlyAhead = 16.0f;  // where it looks, ahead of its car
constexpr float kFlyUp = 4.6f;      // and above the road
constexpr float kFlyChase = 30.0f;  // a chasing car this close behind gets the camera
constexpr float kFlyGlide = 0.15f;  // of the way to a car's new spot each frame
constexpr float kFlyNear = 1.0f;
constexpr float kFlyFar = 420.0f;
constexpr uint32_t kFlySky0 = 0x050A1E, kFlySky1 = 0x1C3668, kFlyGrass0 = 0x0E3A14, kFlyGrass1 = 0x124A1A,
                   kFlyRoad = 0x3A3A40, kFlyEdge = 0xDCDCDC;

namespace detail {

struct FlyCam {
  float x, y, fx, fy, rx, ry;  // where it is, the way it looks, and its right
  float focal, cx, hor;
};

// A spot on the ground in the picture. False behind the camera.
inline bool fly_project(const FlyCam &c, float wx, float wy, float &sx, float &sy, float &d) {
  const float dx = wx - c.x, dy = wy - c.y;
  d = dx * c.fx + dy * c.fy;
  if (d < kFlyNear)
    return false;
  sx = c.cx + c.focal * (dx * c.rx + dy * c.ry) / d;
  sy = c.hor + c.focal * kFlyUp / d;
  return true;
}

// A four-cornered patch of ground, corners in order around it.
inline void fly_quad(F1Frame &f, const float *x, const float *y, uint16_t ink, int top) {
  float lo = y[0], hi = y[0];
  for (int i = 1; i < 4; i++) {
    lo = y[i] < lo ? y[i] : lo;
    hi = y[i] > hi ? y[i] : hi;
  }
  int y0 = (int) std::ceil(lo - 0.5f), y1 = (int) std::floor(hi - 0.5f);
  y0 = y0 < top ? top : y0;
  y1 = y1 >= f.h ? f.h - 1 : y1;
  const int stride = f.stride > 0 ? f.stride : f.w;
  for (int py = y0; py <= y1; py++) {
    const float yc = py + 0.5f;
    float a = 1e9f, b = -1e9f;
    for (int i = 0; i < 4; i++) {
      const int j = (i + 1) & 3;
      const float ya = y[i], yb = y[j];
      if ((ya <= yc && yb > yc) || (yb <= yc && ya > yc)) {
        const float xx = x[i] + (x[j] - x[i]) * (yc - ya) / (yb - ya);
        a = xx < a ? xx : a;
        b = xx > b ? xx : b;
      }
    }
    if (a > b)
      continue;
    int x0 = (int) std::ceil(a - 0.5f), x1 = (int) std::floor(b - 0.5f);
    if (x1 < x0)
      x1 = x0 = (int) std::floor((a + b) / 2);  // a far stretch is still a pixel wide
    x0 = x0 < 0 ? 0 : x0;
    x1 = x1 >= f.w ? f.w - 1 : x1;
    uint16_t *row = f.px + py * stride;
    for (int px = x0; px <= x1; px++)
      row[px] = ink;
  }
}

// The lap's outline in the scene's units: the fit's points scaled so the
// lap is kFlyLap long.
struct FlyLap {
  const F1TrackFit &fit;
  float k;
  explicit FlyLap(const F1TrackFit &t) : fit(t), k(t.len > 0 ? kFlyLap / t.len : 1) {}
  void at(float frac, float &x, float &y) const {
    fit.atf(frac, x, y);
    x *= k;
    y *= k;
  }
};

// One pass over the lap's road, `half` wide each side of the line.
// `kerbs`: red and white blocks where the road bends, nothing on a straight.
inline void fly_road(F1Frame &f, const FlyCam &c, const FlyLap &lap, float half, uint32_t rgb, bool kerbs, int top) {
  const int steps = 450;  // two units of road each
  float px0 = 0, py0 = 0, lx0 = 0, ly0 = 0, rx0 = 0, ry0 = 0, nx0 = 0, ny0 = 0;
  float xa, ya;
  lap.at(0, xa, ya);
  for (int i = 0; i <= steps + 1; i++) {
    const float x = xa, y = ya;  // the point looked up as last step's next
    lap.at((float) (i + 1) / steps, xa, ya);
    float tx = xa - x, ty = ya - y;
    const float tl = std::sqrt(tx * tx + ty * ty);
    if (tl < 1e-4f)
      continue;
    tx /= tl;
    ty /= tl;
    const float nx = -ty, ny = tx;
    const float lx = x + nx * half, ly = y + ny * half, rx = x - nx * half, ry = y - ny * half;
    if (i > 0) {
      const bool bend = nx * nx0 + ny * ny0 < 0.9985f;
      const float mx = (x + px0) / 2 - c.x, my = (y + py0) / 2 - c.y;
      if ((!kerbs || bend) && mx * mx + my * my < kFlyFar * kFlyFar) {
        float qx[4], qy[4], d;
        if (fly_project(c, lx0, ly0, qx[0], qy[0], d) && fly_project(c, lx, ly, qx[1], qy[1], d) &&
            fly_project(c, rx, ry, qx[2], qy[2], d) && fly_project(c, rx0, ry0, qx[3], qy[3], d))
          fly_quad(f, qx, qy, f1_565(kerbs ? (i & 1 ? kF1Red : kF1White) : rgb), top);
      }
    }
    px0 = x, py0 = y, lx0 = lx, ly0 = ly, rx0 = rx, ry0 = ry, nx0 = nx, ny0 = ny;
  }
}

// A car's code over it, when it is clear of the screen's edge, the corner
// map (from `mapx` across, in the top rows) and every text already placed.
inline bool fly_tag(F1Frame &f, int cx, int y, const char *code, uint32_t rgb, int mapx) {
  const int w = f1_text_w(code, F1Font::F8), h = f1_cell_h(F1Font::F8), x = cx - w / 2;
  if (x < 0 || x + w > f.w || y < 0 || y + h > f.h || (x + w > mapx - 1 && y < 10 + f.w - mapx))
    return false;
  for (uint8_t i = 0; i < f.nt; i++) {
    const F1Text &t = f.t[i];
    if (x < t.x + f1_text_w(t.s, t.font) + 1 && t.x < x + w + 1 && y < t.y + f1_cell_h(t.font) && t.y < y + h)
      return false;
  }
  f1_text(f, cx, y, code, rgb, F1Font::F8, F1Align::CENTER);
  return true;
}

inline uint32_t fly_mix(uint32_t a, uint32_t b, float t) {
  t = t < 0 ? 0 : (t > 1 ? 1 : t);
  const auto ch = [&](int s) {
    const float u = (float) ((a >> s) & 0xFF), v = (float) ((b >> s) & 0xFF);
    return (uint32_t) (u + (v - u) * t);
  };
  return ch(16) << 16 | ch(8) << 8 | ch(0);
}

inline void f1_fly_scene(F1Frame &f, const F1PageIn &in, F1PageState &ps) {
  const F1Race &r = *in.race;
  const bool wide = f.w >= 128;
  // The corner map, and the lap's shape for the road
  const int mw = wide ? 26 : 18;
  const int mapx = f.w - mw - 1;
  ps.fit.fit(in.outline, mapx, 10, mw, mw);
  if (ps.fit.n < 3 || ps.fit.len <= 0 || f.px == nullptr)
    return;
  const FlyLap lap(ps.fit);
  // Where every car is on the lap (the track map's estimate)
  // and it keeps moving when the lap number is late: a road that stops looks hung
  const float lead = f1_lead(r, in.now_ms, true);
  // Each car glides to a new read's spot over a few frames, as the map's dots do
  f1_glides_sort(r, ps);
  // Back after another scene or a moment had the screen: nothing moved the
  // cars meanwhile, so they start where they are now, with no catching up
  const bool back_up = ps.fly_ms == 0 || in.now_ms - ps.fly_ms > 500;
  ps.fly_ms = in.now_ms != 0 ? in.now_ms : 1;
  float frac[kF1Cars];
  float behind = 0;
  for (uint8_t i = 0; i < r.n; i++) {
    const float target = f1_target(r, i, lead, behind);
    F1Glide &g = ps.car[i];
    if (g.id != r.car[i].id) {
      g = F1Glide{};
      g.id = r.car[i].id;
    }
    if (back_up)
      g.frac = -1;
    f1_glide_to(g, target, kFlyGlide);
    frac[i] = g.frac;
  }
  const int me = in.follow > 0 && in.follow < r.n && !r.car[in.follow].out ? in.follow : 0;
  // The camera car rides behind its driver, or behind the car chasing
  // them when that one is close, so a fight for the place is in the picture.
  // Only on gaps ESPN gave: a car with none is drawn a second back whatever
  // the truth. It takes the seat inside kFlyChase and gives it up a third
  // further out, and moves between the two over a second, not in a frame.
  float back = 0;
  bool near = false;
  if (me + 1 < r.n && !r.car[me + 1].out && f1_gap(r, (uint8_t) (me + 1)) >= 0 &&
      (me == 0 || f1_gap(r, (uint8_t) me) >= 0)) {
    back = frac[me] - frac[me + 1];
    back = (back - std::floor(back + 0.5f)) * kFlyLap;  // the short way round, over the line too
    near = back > 0 && back < kFlyChase * (ps.fly_chase ? 1.3f : 1.0f);
  }
  const float off = near ? back / kFlyLap : 0;
  if (back_up || ps.fly_id != r.car[me].id) {
    ps.fly_id = r.car[me].id;
    ps.fly_off = off;
  } else {
    ps.fly_off += (off - ps.fly_off) * kFlyGlide;
  }
  ps.fly_chase = near;
  const float seat = frac[me] - ps.fly_off;  // where on the lap the camera's car is
  FlyCam c;
  lap.at(seat - kFlyBack / kFlyLap, c.x, c.y);
  // It looks mostly at its car and a little up the road, so the car stays
  // in the picture round a hairpin and the corner still comes into view
  float hx = 0, hy = 0;
  // (from the chasing car's seat it looks at the followed car as well, so
  // the car in front stays in the picture through a tight corner)
  const float look[3][2] = {{seat, 0.4f}, {frac[me], 0.3f}, {seat + kFlyAhead / kFlyLap, 0.3f}};
  for (const auto &l : look) {
    float ax, ay;
    lap.at(l[0], ax, ay);
    const float dx = ax - c.x, dy = ay - c.y, dl = std::sqrt(dx * dx + dy * dy);
    if (dl > 1e-4f) {
      hx += dx / dl * l[1];
      hy += dy / dl * l[1];
    }
  }
  const float hl = std::sqrt(hx * hx + hy * hy);
  c.fx = hl > 1e-4f ? hx / hl : 1;
  c.fy = hl > 1e-4f ? hy / hl : 0;
  c.rx = -c.fy;
  c.ry = c.fx;
  c.focal = f.w >= 128 ? 70.0f : 44.0f;
  c.cx = f.w / 2.0f;
  c.hor = std::floor(f.h * 0.30f);
  const int hor = (int) c.hor;
  const int stride = f.stride > 0 ? f.stride : f.w;
  // The sky, then the grass in mown stripes so the ground is seen to move
  for (int y = 0; y < hor; y++) {
    const uint16_t ink = f1_565(fly_mix(kFlySky0, kFlySky1, (float) y / (float) (hor > 1 ? hor - 1 : 1)));
    for (int x = 0; x < f.w; x++)
      f.px[y * stride + x] = ink;
  }
  for (int y = hor; y < f.h; y++) {
    const float d = c.focal * kFlyUp / (float) (y - hor + 0.5f);
    const float fade = 1.0f - d / 260.0f;
    const uint16_t g0 = f1_565(fly_mix(0x06140A, kFlyGrass0, fade)), g1 = f1_565(fly_mix(0x06140A, kFlyGrass1, fade));
    const float gx = c.x + c.fx * d, gy = c.y + c.fy * d, per = d / c.focal;
    for (int x = 0; x < f.w; x++) {
      const float s = ((float) x + 0.5f - c.cx) * per;
      const int u = (int) std::floor((gx + c.rx * s) / 7.0f) + (int) std::floor((gy + c.ry * s) / 7.0f);
      f.px[y * stride + x] = (u & 1) ? g1 : g0;
    }
  }
  fly_road(f, c, lap, kFlyHalf + 0.9f, 0, true, hor);
  fly_road(f, c, lap, kFlyHalf + 0.35f, kFlyEdge, false, hor);
  fly_road(f, c, lap, kFlyHalf, kFlyRoad, false, hor);
  {
    // The line
    float x0, y0, x1, y1;
    lap.at(0, x0, y0);
    lap.at(1.2f / kFlyLap, x1, y1);
    float tx = x1 - x0, ty = y1 - y0;
    const float tl = std::sqrt(tx * tx + ty * ty);
    if (tl > 1e-4f) {
      const float nx = -ty / tl * kFlyHalf, ny = tx / tl * kFlyHalf;
      float qx[4], qy[4], d;
      if (fly_project(c, x0 + nx, y0 + ny, qx[0], qy[0], d) && fly_project(c, x1 + nx, y1 + ny, qx[1], qy[1], d) &&
          fly_project(c, x1 - nx, y1 - ny, qx[2], qy[2], d) && fly_project(c, x0 - nx, y0 - ny, qx[3], qy[3], d))
        fly_quad(f, qx, qy, f1_565(kF1White), hor);
    }
  }
  // The words: the lap and flag, and whose car this is
  char t[24];
  f1_lap_text(t, sizeof(t), r, in.session);
  f1_text(f, 1, 0, t, kF1White);
  const int left = f1_flag_box(f, 1 + f1_text_w(t, F1Font::F8) + 2, 0, r.flag);  // where the lap and flag end
  snprintf(t, sizeof(t), wide ? "P%u %s" : "%u %s", (unsigned) (me + 1), r.car[me].code);
  // One module has no room for the place beside a long lap or a flag's word
  if (f.w - 1 - f1_text_w(t, F1Font::F8) < left)
    snprintf(t, sizeof(t), "%s", r.car[me].code);
  f1_text(f, f.w - 1, 0, t, f1_on_black(r.car[me].rgb), F1Font::F8, F1Align::RIGHT);
  if (wide && me > 0) {
    char g[12];
    const int32_t gap = f1_gap(r, (uint8_t) me);
    const uint8_t down = f1_laps_down(r, (uint8_t) me);
    f1_gap_text(g, sizeof(g), gap);
    if (gap >= 0)
      snprintf(t, sizeof(t), "+%s", g);
    else
      snprintf(t, sizeof(t), "+%uL", (unsigned) down);  // lapped: as the track map says it
    if (gap >= 0 || down > 0)
      f1_text(f, 1, f.h - 8, t, kF1Grey);
  }
  // The cars, far ones first
  uint8_t order[kF1Cars];
  float dist[kF1Cars], sx[kF1Cars], sy[kF1Cars];
  uint8_t n = 0;
  for (uint8_t i = 0; i < r.n; i++) {
    if (r.car[i].out)
      continue;
    float x, y;
    lap.at(frac[i], x, y);
    // Side by side on the grid and when two are level, as the map's dots are
    if (i != me && std::fabs(frac[i] - frac[me] - std::floor(frac[i] - frac[me] + 0.5f)) * kFlyLap < 2.5f) {
      x += c.rx * 2.2f * (i & 1 ? 1 : -1);
      y += c.ry * 2.2f * (i & 1 ? 1 : -1);
    }
    if (!fly_project(c, x, y, sx[i], sy[i], dist[i]) || dist[i] > kFlyFar)
      continue;
    uint8_t k = n++;
    while (k > 0 && dist[order[k - 1]] < dist[i]) {
      order[k] = order[k - 1];
      k--;
    }
    order[k] = i;
  }
  for (uint8_t k = 0; k < n; k++) {
    const uint8_t i = order[k];
    const F1Car &car = r.car[i];
    const float px = c.focal / dist[i];  // pixels to a unit there
    const int hw = (int) std::lround(1.05f * px), hh = (int) std::lround(1.0f * px);
    const int bx = (int) std::lround(sx[i]), by = (int) std::lround(sy[i]);
    if (bx + hw < 0 || bx - hw >= f.w || by - hh >= f.h)
      continue;
    const uint32_t body = f1_on_black(car.rgb);
    if (hw < 1) {
      f1_px(f, bx, by - 1, body);
      continue;
    }
    f1_rect(f, bx - hw, by - hh, bx + hw, by - 1, body);
    if (hw >= 3) {
      const int tw = hw / 3 > 0 ? hw / 3 : 1, th = hh / 2 > 0 ? hh / 2 : 1;
      f1_rect(f, bx - hw, by - th, bx - hw + tw, by - 1, 0x101010);  // the rear tyres
      f1_rect(f, bx + hw - tw, by - th, bx + hw, by - 1, 0x101010);
      f1_rect(f, bx - hw, by - hh, bx + hw, by - hh, f1_dim(body, 150));  // the wing
      f1_px(f, bx, by - 1, kF1Red);                                       // the rain light
    }
  }
  // Their codes over them: the followed car's first, so a car beside it
  // can't take its room, then the nearest few big enough to tell apart
  uint8_t tags = 0;
  for (int k = n; k >= 0 && k + 4 >= n && tags < 4; k--) {
    uint8_t i = me;
    if (k < n) {
      i = order[k];
      if (i == me)
        continue;
    }
    bool shown = false;
    for (uint8_t j = 0; j < n; j++)
      shown = shown || order[j] == i;
    if (!shown)
      continue;
    const float px = c.focal / dist[i];
    const int hw = (int) std::lround(1.05f * px), hh = (int) std::lround(1.0f * px);
    if (hw >= 2 &&
        fly_tag(f, (int) std::lround(sx[i]), (int) std::lround(sy[i]) - hh - 9, r.car[i].code,
                i == me ? kF1White : kF1Grey, mapx))
      tags++;
  }
  // The corner map: the circuit, every car a dim dot, the camera's car lit
  for (uint8_t i = 1; i < ps.fit.n; i++)
    f1_line(f, ps.fit.rx[i - 1], ps.fit.ry[i - 1], ps.fit.rx[i], ps.fit.ry[i], 0x6E6E78);
  for (uint8_t i = 0; i < r.n; i++) {
    int mx, my;
    if (r.car[i].out || i == me)
      continue;
    ps.fit.at(frac[i], mx, my);
    f1_px(f, mx, my, f1_on_black(r.car[i].rgb));
  }
  int mx, my;
  ps.fit.at(frac[me], mx, my);
  f1_rect(f, mx - 1, my - 1, mx + 1, my + 1, kF1White);
  f1_caution(f, r);
}

}  // namespace detail
}  // namespace espn
