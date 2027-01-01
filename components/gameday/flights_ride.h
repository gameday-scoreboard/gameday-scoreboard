// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Ride along: behind the real plane, over the real roads, water and runways
// (area_map.h), under the sun where it really is. Made up: the fields, the
// small lights between towns, the stars, and the clouds under a high plane.
#pragma once

#include "area_map.h"
#include "flights_draw.h"
#include "flights_ride_planes.h"
#include "flights_sun.h"

namespace espn {
namespace flt {

// ---- The camera ----------------------------------------------------------------

// Where the scene is on each screen: its size, the horizon's row, the camera's
// focal length in pixels, and how big the plane is and where.
struct RideLay {
  int16_t w, h, hy;
  float focal, scale;
  int16_t py;  // the middle of the plane's picture
};
inline RideLay ride_lay(int w, int h) {
  if (w < 128) return {64, 46, 12, 105, 0.50f, 27};
  if (h > 64) return {128, 128, 40, 200, 0.98f, 74};
  if (w == 128) return {128, 55, 15, 165, 0.66f, 34};
  if (w < 256) return {118, 64, 17, 165, 0.74f, 40};
  return {160, 64, 17, 180, 0.80f, 40};
}

struct RideEye {
  float e, n, alt, fe, fn;  // km on the map, km up, and the way it faces
  RideLay at;
  float cx;
  // A place on the ground: how far ahead and how far to the right.
  void turn(float pe, float pn, float &d, float &r) const {
    const float de = pe - this->e, dn = pn - this->n;
    d = de * this->fe + dn * this->fn;
    r = de * this->fn - dn * this->fe;
  }
  float x(float d, float r) const { return this->cx + r * this->at.focal / d; }
  float y(float d) const { return this->at.hy + this->alt * this->at.focal / d; }
  // What is nearer than this is under the screen's last row
  float near_km() const { return this->alt * this->at.focal / (float) (this->at.h - this->at.hy + 3); }
  bool see(float pe, float pn, float &px, float &py, float &d) const {
    float r;
    this->turn(pe, pn, d, r);
    if (d < this->near_km()) return false;
    px = this->x(d, r), py = this->y(d);
    return px >= 0 && px < this->at.w && py < this->at.h;
  }
};

// ---- The light -----------------------------------------------------------------

struct RideLight {
  float day;   // 1 by day, 0 at night
  float warm;  // 1 with the sun on the horizon
  float up, side;  // the sun: degrees up, and degrees to the right of where the plane faces
};
inline float ride_ease(float v, float lo, float hi) {
  const float t = std::min(1.0f, std::max(0.0f, (v - lo) / (hi - lo)));
  return t * t * (3 - 2 * t);
}
// With no time in utc the sun follows the hour alone, up from 7 to 18.
inline RideLight ride_light(const Plane &p, float track, int64_t utc, int8_t hour) {
  FlSun s{-40, 180};
  if (utc > 0)
    s = fl_sun(p.lat, p.lon, utc);
  else if (hour >= 0)
    s = {40 * sinf((hour - 6.5f) * 3.14159f / 12), fl_wrap360(90 + (hour - 6.5f) * 15)};
  RideLight l;
  l.day = ride_ease(s.up_deg, -7, 5);
  l.warm = 1 - std::min(1.0f, fabsf(s.up_deg + 0.5f) / 8);
  l.up = s.up_deg;
  l.side = fl_wrap360(s.az_deg - track + 180) - 180;
  return l;
}

inline void ride_mix(Lit &l, int x, int y, uint32_t rgb, float k) {
  if (x < 0 || y < 0 || x >= l.w || y >= l.h) return;
  uint8_t *p = l.c[y * l.w + x];
  const int a = (int) (std::min(1.0f, k) * 256);
  for (int i = 0; i < 3; i++) p[i] = (uint8_t) (p[i] + (((int) (rgb >> (16 - 8 * i) & 255) - p[i]) * a >> 8));
}

struct RideSky {
  uint32_t top, low;  // straight ahead, away from the sun's glow
};
inline RideSky ride_sky(const RideLight &t) {
  RideSky s{mix(0x060818, 0x0C3C90, t.day), mix(0x34203E, 0x5E9CD0, t.day)};
  s.top = mix(s.top, 0x1C1C5C, t.warm * 0.6f), s.low = mix(s.low, 0x8A4A66, t.warm * 0.8f);
  return s;
}

inline void ride_draw_sky(Lit &l, const RideEye &v, const RideLight &t, const RideSky &s, float track) {
  const RideLay &a = v.at;
  const float deg_px = 1 / (a.focal * kFlRadPerDeg);
  // How much of the glow round the sun each column has, of 256
  uint8_t glow[160];
  for (int x = 0; x < a.w; x++) {
    const float near_sun = t.warm > 0 ? std::max(0.0f, cosf(fl_rad((x - v.cx) * deg_px - t.side))) : 0;
    glow[x] = (uint8_t) (t.warm * near_sun * near_sun * 230);
  }
  for (int y = 0; y <= a.hy; y++) {
    const float k = (float) y / a.hy;
    const int kk = (int) (k * k * 256);
    const uint32_t c = mix(s.top, s.low, k * k);
    const int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    uint8_t *p = l.c[y * l.w];
    for (int x = 0; x < a.w; x++, p += 3) {
      const int m = glow[x] * kk >> 8;
      p[0] = (uint8_t) (r + ((0xF0 - r) * m >> 8)), p[1] = (uint8_t) (g + ((0x80 - g) * m >> 8)), p[2] = (uint8_t) (b + ((0x28 - b) * m >> 8));
    }
  }
  if (t.day < 0.4f)
    for (int i = 0; i < 90; i++) {  // stars hold still while the plane turns
      const uint32_t h = hash(i, 7);
      const float az = fl_wrap360((float) (h % 3600) / 10.0f - track + 180) - 180;
      if (fabsf(az) < 45)
        add(l, v.cx + az / deg_px, (float) ((h >> 20) % (unsigned) (a.hy - 2)), (60 + (h >> 12) % 110) * 0x10101u,
            1 - t.day * 2.5f);
    }
  // The sun itself, when it is ahead and this low
  const float sx = v.cx + t.side / deg_px, sy = a.hy - t.up / deg_px, r = a.focal / 45;
  if (fabsf(t.side) < 40 && t.up > -2 && sy > -r)
    for (int y = std::max(0, (int) (sy - 3 * r)); y < a.hy; y++)
      for (int x = (int) (sx - 3 * r); x <= (int) (sx + 3 * r) && x < a.w; x++) {
        const float q = hypotf(x - sx, y - sy) / r;
        if (x >= 0 && q < 3) ride_mix(l, x, y, q < 1 ? 0xFFF4C8 : 0xFFC060, q < 1 ? 1 : 0.5f * (3 - q) / 2);
      }
}

// ---- The ground ----------------------------------------------------------------

inline float ride_haze(float d) { return 1 - 1 / (1 + d * d / 500); }

// Fields: squares of land, bigger ones farther off so none is smaller than a
// few pixels.
inline void ride_draw_land(Lit &l, const RideEye &v, const RideLight &t, uint32_t air) {
  static const uint32_t kField[8] = {0x2E5220, 0x3C6428, 0x466830, 0x5A6430, 0x6A5C34, 0x34582A, 0x4C5E2C, 0x2A4A20};
  const RideLay &a = v.at;
  uint32_t shade[8];
  for (int y = a.hy + 1; y < a.h; y++) {
    const float d = v.alt * a.focal / (float) (y - a.hy), across = d / a.focal, deep = d * d / (v.alt * a.focal);
    const float haze = ride_haze(d);
    float cell = 0.4f;
    while (cell < 2.5f * std::max(across, deep * 0.6f) && cell < 200) cell *= 2;
    for (int i = 0; i < 8; i++) {
      uint32_t c = mix(kField[i], 0x446028, haze * 0.7f);
      c = mix(0x04060A, mix(c, 0xA05A30, t.warm * 0.35f), 0.03f + 0.97f * t.day);
      c = mix(c, air, haze * (0.15f + 0.6f * std::max(t.day, t.warm)));
      shade[i] = c & 0xFEFFFE;  // the odd bits in red and blue mark water, below
    }
    // In 1/65536ths of a field
    const float inv = 65536 / cell, se = v.fn * across * inv, sn = -v.fe * across * inv;
    const int32_t step_e = (int32_t) se, step_n = (int32_t) sn;
    int32_t e = (int32_t) ((v.e + v.fe * d) * inv - v.cx * se), n = (int32_t) ((v.n + v.fn * d) * inv - v.cx * sn);
    uint8_t *p = l.c[y * l.w];
    int was_e = INT32_MIN, was_n = 0;
    uint32_t c = 0;
    for (int x = 0; x < a.w; x++, p += 3, e += step_e, n += step_n) {
      const int ie = e >> 16, in = n >> 16;
      if (ie != was_e || in != was_n) c = shade[hash(ie, in, 3) >> 5 & 7], was_e = ie, was_n = in;
      p[0] = c >> 16, p[1] = c >> 8, p[2] = c;
    }
  }
}

// Water: each shore flips the odd blue bit where it crosses a row, and a sweep
// along the row fills between them, so nothing here needs memory of its own.
// A water pixel keeps its odd red bit, for the lights to stay off it.
inline void ride_draw_water(Lit &l, const RideEye &v, const RideLight &t, uint32_t air, const AreaMap &m) {
  const RideLay &a = v.at;
  const float nd = v.near_km();
  m.each(AreaKind::WATER, AreaForm::AREA, [&](const AreaShape &s) {
    float d0 = 0, r0 = 0;
    for (int i = -1; i < (int) s.n; i++) {
      const int k = i < 0 ? s.n - 1 : i;
      float d1, r1;
      v.turn(s.e(k), s.no(k), d1, r1);
      float da = d0, ra = r0, db = d1, rb = r1;
      d0 = d1, r0 = r1;
      if (i < 0 || (da < nd && db < nd)) continue;
      if (da < nd) ra += (rb - ra) * (nd - da) / (db - da), da = nd;
      if (db < nd) rb += (ra - rb) * (nd - db) / (da - db), db = nd;
      const float xa = v.x(da, ra), ya = v.y(da), xb = v.x(db, rb), yb = v.y(db);
      const int from = std::max(a.hy + 1, (int) ceilf(std::min(ya, yb))), to = std::min((int) a.h, (int) ceilf(std::max(ya, yb)));
      if (from >= to) continue;
      const float slope = (xb - xa) / (yb - ya);
      for (int y = from; y < to; y++) {
        const float x = ceilf(xa + ((float) y - ya) * slope);
        if (x < a.w) l.c[y * l.w + (x > 0 ? (int) x : 0)][2] ^= 1;
      }
    }
  });
  for (int y = a.hy + 1; y < a.h; y++) {
    const float haze = ride_haze(v.alt * a.focal / (float) (y - a.hy));
    uint32_t c = mix(0x02040C, 0x1C5090, t.day);
    c = mix(mix(c, 0xC06A40, t.warm * 0.45f), air, haze * (0.2f + 0.6f * std::max(t.day, t.warm)));
    uint8_t *p = l.c[y * l.w], in = 0;
    for (int x = 0; x < a.w; x++, p += 3) {
      in ^= p[2] & 1;
      p[2] &= 0xFE;
      if (in) p[0] = (uint8_t) (c >> 16 | 1), p[1] = (uint8_t) (c >> 8), p[2] = (uint8_t) (c & 0xFE);
    }
  }
}
inline bool ride_wet(const Lit &l, float x, float y) {
  const int ix = (int) lroundf(x), iy = (int) lroundf(y);
  return ix < 0 || iy < 0 || ix >= l.w || iy >= l.h || (l.c[iy * l.w + ix][0] & 1);
}

// Small lights out of a hash, coarser farther out, so there are always about
// as many. With a map most are round its traffic lights, where the towns are.
inline void ride_draw_lights(Lit &l, const RideEye &v, float night, const AreaMap *m) {
  static const uint32_t kHue[3] = {0xFFAA50, 0xFFD296, 0xB4C8FF};
  float x, y, d, reach = v.near_km();
  const float half = 0.5f * v.at.w / v.at.focal;
  for (int band = 0; band < 4; band++, reach *= 2) {
    float cell = 0.03f;
    while (cell < reach * half / 5) cell *= 2;  // the same places every frame, whatever the height
    float e0 = 1e9f, e1 = -1e9f, n0 = 1e9f, n1 = -1e9f;
    for (int q = 0; q < 4; q++) {
      const float dd = q & 1 ? reach * 2 : reach, r = (q & 2 ? half : -half) * dd;
      const float e = v.e + v.fe * dd + v.fn * r, n = v.n + v.fn * dd - v.fe * r;
      e0 = std::min(e0, e), e1 = std::max(e1, e), n0 = std::min(n0, n), n1 = std::max(n1, n);
    }
    const uint32_t keep = m != nullptr ? 90 : 190;  // of 256
    for (int i = (int) floorf(e0 / cell); i <= (int) floorf(e1 / cell); i++)
      for (int j = (int) floorf(n0 / cell); j <= (int) floorf(n1 / cell); j++) {
        const uint32_t h = hash(i, j, 1);
        if ((h & 255) >= keep) continue;
        if (!v.see((i + (h >> 8 & 63) / 64.0f) * cell, (j + (h >> 14 & 63) / 64.0f) * cell, x, y, d) || d < reach ||
            d >= reach * 2 || ride_wet(l, x, y))
          continue;
        add(l, x, y, kHue[(h >> 20) % 3], night * (0.15f + (h >> 22 & 31) / 62.0f) * (band == 3 ? 0.6f : 0.9f));
      }
  }
  if (m == nullptr) return;
  m->each(AreaKind::LIGHT, AreaForm::POINTS, [&](const AreaShape &s) {
    for (int i = 0; i < s.n; i++) {
      const float e = s.e(i), n = s.no(i);
      float r;
      v.turn(e, n, d, r);
      if (d < v.near_km() - 1 || d > 60 || fabsf(r) > d * half + 1.5f) continue;
      const int many = d < 12 ? 6 * s.rank : 3 * s.rank;
      for (int q = 0; q < many; q++) {
        const uint32_t h = hash(i, q, 40 + s.rank);
        if (v.see(e + ((int) (h & 255) - 128) / 110.0f, n + ((int) (h >> 8 & 255) - 128) / 110.0f, x, y, d) && !ride_wet(l, x, y))
          add(l, x, y, kHue[(h >> 16) % 3], night * (0.2f + (h >> 20 & 31) / 60.0f));
      }
    }
  });
}

// A line on the ground: lit by night, painted by day.
struct RideInk {
  uint32_t day, night;
  float day_k, night_k;
};
inline void ride_line(Lit &l, const RideEye &v, float day, float d0, float r0, float d1, float r1, const RideInk &ink) {
  const float nd = v.near_km();
  if (d0 < nd && d1 < nd) return;
  if (d0 < nd) r0 += (r1 - r0) * (nd - d0) / (d1 - d0), d0 = nd;
  if (d1 < nd) r1 += (r0 - r1) * (nd - d1) / (d0 - d1), d1 = nd;
  float x0 = v.x(d0, r0), y0 = v.y(d0), x1 = v.x(d1, r1), y1 = v.y(d1);
  if (!area_clip(x0, y0, x1, y1, (float) v.at.w - 0.01f, (float) v.at.h - 0.01f)) return;
  const int steps = (int) std::max(fabsf(x1 - x0), fabsf(y1 - y0));
  const float hf = v.alt * v.at.focal;
  for (int k = 0; k <= steps; k++) {
    // The next piece of a road draws the pixel they share
    if (k == steps && steps > 0) break;
    const float f = steps == 0 ? 0 : (float) k / (float) steps, y = y0 + (y1 - y0) * f;
    const int x = (int) (x0 + (x1 - x0) * f), iy = (int) y;
    if (iy <= v.at.hy) continue;
    const float d = hf / std::max(0.5f, y - v.at.hy), near_k = std::min(1.0f, 0.3f + 2.2f * v.alt / d);
    if (day > 0.02f) ride_mix(l, x, iy, ink.day, day * ink.day_k * near_k * (1 - 0.7f * ride_haze(d)));
    if (day < 0.98f) add(l, (float) x, (float) iy, ink.night, (1 - day) * ink.night_k * near_k);
  }
}
inline void ride_draw_lines(Lit &l, const RideEye &v, float day, const AreaMap &m, AreaKind kind) {
  static const RideInk kRoad[3] = {
      {0xB8B0A4, 0xD87C28, 0.85f, 0.75f}, {0xA8A498, 0xC87022, 0.7f, 0.55f}, {0x949488, 0xA86428, 0.5f, 0.3f}};
  static const RideInk kRiver{0x2C64A0, 0x060A18, 0.9f, 0.2f};
  static const float kFar[3] = {60, 40, 22};
  m.each(kind, AreaForm::LINE, [&](const AreaShape &s) {
    const int rank = s.rank < 1 ? 0 : s.rank > 3 ? 2 : s.rank - 1;
    const float far = std::max(kFar[rank], kind == AreaKind::RIVER ? 40 : v.near_km() * (4 - rank));
    float d0 = 0, r0 = 0, d1, r1;
    for (int i = 0; i < s.n; i++, d0 = d1, r0 = r1) {
      v.turn(s.e(i), s.no(i), d1, r1);
      if (i > 0 && (d0 < far || d1 < far)) ride_line(l, v, day, d0, r0, d1, r1, kind == AreaKind::RIVER ? kRiver : kRoad[rank]);
    }
  });
}

inline void ride_draw_runways(Lit &l, const RideEye &v, float day, const AreaMap &m, uint32_t ms) {
  const float night = 1 - day;
  m.each(AreaKind::RUNWAY, AreaForm::LINE, [&](const AreaShape &s) {
    if (s.n < 2) return;
    float ae = s.e(0), an = s.no(0), be = s.e(1), bn = s.no(1), x, y, d;
    if ((be - ae) * v.fe + (bn - an) * v.fn < 0) std::swap(ae, be), std::swap(an, bn);
    const float len = hypotf(be - ae, bn - an);
    float da, ra, db, rb;
    v.turn(ae, an, da, ra), v.turn(be, bn, db, rb);
    if (len < 0.1f || std::max(da, db) < v.near_km() || std::min(da, db) > 30) return;
    const float ue = (be - ae) / len, un = (bn - an) / len, w = 0.03f;
    // The strip by day, from edge to edge, with its middle line up close
    for (int k = -2; k <= 2; k++) {
      const float oe = un * w * k / 2, on = -ue * w * k / 2;
      float d0, r0, d1, r1;
      v.turn(ae + oe, an + on, d0, r0), v.turn(be + oe, bn + on, d1, r1);
      if (day > 0.02f) ride_line(l, v, 1, d0, r0, d1, r1, {k == 0 && da < 4 ? 0xF0F0F0u : 0x8C9098u, 0, day, 0});
      if (night > 0.02f && (k == -2 || k == 2)) ride_line(l, v, 0, d0, r0, d1, r1, {0, 0xFFF0C8, 0, night * 0.7f});
    }
    if (night < 0.02f || ue * v.fe + un * v.fn < 0.94f) return;  // approach lights only for the ones it points at
    for (int q = -3; q <= 3; q++)
      if (v.see(ae + un * w * q / 3, an - ue * w * q / 3, x, y, d)) add(l, x, y, 0x28FF5A, night * 0.9f);
    for (int q = 1; q < 13; q++)
      if (v.see(ae - ue * q * 0.06f, an - un * q * 0.06f, x, y, d))
        add(l, x, y, 0xFFFFFF, night * (12 - q == (int) (ms / 80 % 13) ? 1.0f : 0.35f));
  });
}

// Thin clouds 900 m under a plane that is high up, where the ground is too far
// off to be seen moving.
// Smooth noise, 0 to 255. It keeps the square it is in, so a row of near
// neighbors asks for few new corners. Places are in 1/65536ths of a square.
struct RideNoise {
  uint32_t z;
  int i{INT32_MIN}, j{0}, a{0}, b{0}, c{0}, d{0};
  int at(int32_t e, int32_t n) {
    const int ie = e >> 16, in = n >> 16;
    if (ie != this->i || in != this->j) {
      this->i = ie, this->j = in;
      this->a = hash(ie, in, this->z) & 255, this->b = hash(ie + 1, in, this->z) & 255;
      this->c = hash(ie, in + 1, this->z) & 255, this->d = hash(ie + 1, in + 1, this->z) & 255;
    }
    int u = e >> 8 & 255, w = n >> 8 & 255;
    u = u * u * (768 - 2 * u) >> 16, w = w * w * (768 - 2 * w) >> 16;
    const int top = this->a * 256 + (this->b - this->a) * u, low = this->c * 256 + (this->d - this->c) * u;
    return (top * 256 + (low - top) * w) >> 16;
  }
};
inline void ride_draw_clouds(Lit &l, const RideEye &v, const RideLight &t, float much) {
  const RideLay &a = v.at;
  const uint32_t c = mix(mix(0x262C40, 0xD8E0EC, t.day), 0xE89878, t.warm * 0.7f);
  const int rgb[3] = {(int) (c >> 16 & 255), (int) (c >> 8 & 255), (int) (c & 255)};
  uint8_t ease[52];  // how solid a cloud is from its edge, 133 of 255, in
  for (int i = 0; i < 52; i++) ease[i] = (uint8_t) (ride_ease((float) i, 0, 51) * 255);
  RideNoise big{11}, small{12};
  for (int y = a.hy + 1; y < a.h; y++) {
    const float d = 0.9f * a.focal / (float) (y - a.hy), across = d / a.focal;
    if (d > 45) continue;
    const int fade = (int) (much * 0.75f * (1 - d / 45) * 256);
    const float e = v.e + v.fe * d - v.cx * v.fn * across, n = v.n + v.fn * d + v.cx * v.fe * across;
    constexpr float kBig = 0.28f * 65536, kSmall = 1.3f * 65536;
    int32_t be = (int32_t) (e * kBig), bn = (int32_t) (n * kBig), se = (int32_t) (e * kSmall), sn = (int32_t) (n * kSmall);
    const int32_t dbe = (int32_t) (v.fn * across * kBig), dbn = (int32_t) (-v.fe * across * kBig);
    const int32_t dse = (int32_t) (v.fn * across * kSmall), dsn = (int32_t) (-v.fe * across * kSmall);
    uint8_t *p = l.c[y * l.w];
    for (int x = 0; x < a.w; x++, p += 3, be += dbe, bn += dbn, se += dse, sn += dsn) {
      int q = big.at(be, bn);
      if (q < 115) continue;
      q = (q * 179 + small.at(se, sn) * 77) >> 8;
      if (q <= 133) continue;
      const int k = fade * ease[std::min(51, q - 133)] >> 8;
      for (int i = 0; i < 3; i++) p[i] = (uint8_t) (p[i] + ((rgb[i] - p[i]) * k >> 8));
    }
  }
}

// ---- The plane -----------------------------------------------------------------

enum : uint8_t { RIDE_JET, RIDE_REAR, RIDE_PROPS, RIDE_LIGHT, RIDE_HELI };
inline uint8_t ride_kind(const Plane &p) {
  // Engines on the tail: the small regional jets, the MD-80s, business jets
  static const char *const kRear[] = {"CRJ", "E13", "E14", "E45X", "MD8", "MD9", "B71", "GL", "C25", "C50", "C51", "C52", "C55",
                                      "C56", "C65", "C68", "C75", "LJ", "CL3", "CL6", "E50P", "E55P", "E54", "E35", "H25", "F2TH", "F900",
                                      "FA", "GA", "HDJT", "PC24", "BE40", "PRM1", "SF50", "EA50", "ASTR", "WW24"};
  static const char *const kProps[] = {"DH8", "AT4", "AT7", "BE9", "BE2", "BE3", "B350", "B190", "BE10", "C30J", "C130", "SF34", "SW", "D328",
                                       "JS", "PAY", "C44", "E120", "E110", "P180", "DHC6", "BE5", "BE76", "PA31", "PA34", "PA44", "DA42", "DA62", "C31", "C40", "C42", "C41"};
  static const char *const kSingle[] = {"BE33", "BE35", "BE36", "BE23", "BE24", "C72", "C77", "C82"};
  for (auto *k : kSingle) if (!strncmp(p.type, k, strlen(k))) return RIDE_LIGHT;
  for (auto *k : kProps) if (!strncmp(p.type, k, strlen(k))) return RIDE_PROPS;
  for (auto *k : kRear) if (!strncmp(p.type, k, strlen(k))) return RIDE_REAR;
  const uint8_t k = kind_of(p);
  return k == HELI ? RIDE_HELI : k == SMALL ? RIDE_LIGHT : RIDE_JET;
}
// The tail in its airline's color; gold for one not listed.
inline uint32_t ride_tail(const Plane &p) {
  struct Tail { char who[4]; uint32_t rgb; };
  static const Tail kTail[] = {
      {"AAL", 0xD01C30}, {"ENY", 0xD01C30}, {"PDT", 0xD01C30}, {"JIA", 0xD01C30}, {"DAL", 0xC81430}, {"EDV", 0xC81430},
      {"UAL", 0x1C50C8}, {"SWA", 0x2C48C8}, {"JBU", 0x1870D8}, {"ASA", 0x08749C}, {"NKS", 0xF0DC00}, {"FFT", 0x20A050},
      {"HAL", 0x8C3CC0}, {"AAY", 0xF08010}, {"FDX", 0x6430B0}, {"UPS", 0x8C5820}, {"ACA", 0xD82020}, {"WJA", 0x00A0A8},
      {"BAW", 0xC82030}, {"DLH", 0x1C3C90}, {"KLM", 0x20A0E0}, {"VIR", 0xD81030}, {"QFA", 0xE01010}, {"AMX", 0x2050A0}};
  for (const Tail &t : kTail) if (!strncmp(p.call, t.who, 3) && p.call[3] >= '0' && p.call[3] <= '9') return t.rgb;
  return kFlGold;
}

// See-through, for blades going round: rx and ry are half its size.
inline void ride_disc(Lit &l, const RideLay &a, float cx, float cy, float rx, float ry, uint32_t rgb, float k) {
  for (int y = (int) (cy - ry); y <= (int) (cy + ry) && y < a.h; y++)
    for (int x = (int) (cx - rx); x <= (int) (cx + rx) && x < a.w; x++) {
      const float u = (x - cx) / rx, w = (y - cy) / ry, q = u * u + w * w;
      if (q <= 1) ride_mix(l, x, y, rgb, k * (0.6f + 0.4f * q));
    }
}

inline void ride_draw_plane(Lit &l, const RideEye &v, const RideLight &t, const Plane &p, uint32_t ms) {
  const RideLay &a = v.at;
  const uint8_t kind = ride_kind(p);
  const uint8_t *L = kRideL + kind * kRideW * kRideH, *A = kRideA + kind * kRideW * kRideH, *T = kRideT + kind * kRideW * kRideH;
  const float bank = sinf(ms / 2600.0f) * 0.075f, c = cosf(bank), s = sinf(bank);
  const float cx = v.cx, cy = a.py + sinf(ms / 1700.0f) * a.scale;
  const bool flip = t.side > 0 && t.day > 0.1f;  // the models are lit from the left
  const uint32_t sun = mix(mix(0xC4CCE4, 0xFFFFFF, t.day), 0xFFC890, t.warm * 0.7f);
  uint32_t lit_body[4] = {0, sun >> 16, sun >> 8 & 255, sun & 255}, tail = ride_tail(p);
  // A spot of the picture on the screen, from the picture's middle
  auto X = [&](float u, float w) { return cx + (u * c - w * s) * a.scale; };
  auto Y = [&](float u, float w) { return cy + (u * s + w * c) * a.scale; };
  const uint32_t blade = mix(0x50586C, 0xD8DCE4, t.day);
  if (kind == RIDE_PROPS)  // in front of the wing, so before the plane
    for (int k = -1; k <= 1; k += 2) ride_disc(l, a, X(13.5f * k, -9), Y(13.5f * k, -9), 8 * a.scale, 7.6f * a.scale, blade, 0.35f);
  if (kind == RIDE_LIGHT) ride_disc(l, a, X(0, -8), Y(0, -8), 9 * a.scale, 8.4f * a.scale, blade, 0.35f);

  // The picture, turned and made smaller, in 1/65536ths: nine spots a pixel,
  // or four where it is close to its own size
  const float inv = 1 / a.scale;
  const int32_t du = (int32_t) (c * inv * 65536), dw = (int32_t) (s * inv * 65536);
  const int hw = (int) (kRideW * 0.5f * a.scale) + 2, hh = (int) (kRideH * 0.5f * a.scale) + 4;
  const int x0 = std::max(0, (int) cx - hw), x1 = std::min(a.w - 1, (int) cx + hw);
  const int across = a.scale > 0.9f ? 2 : 3, spots = across * across;
  int32_t spot_u[9], spot_w[9];
  for (int q = 0; q < spots; q++) {
    const float i = (q % across + 0.5f) / across - 0.5f, j = (q / across + 0.5f) / across - 0.5f;
    spot_u[q] = (int32_t) (du * i + dw * j), spot_w[q] = (int32_t) (du * j - dw * i);
  }
  int tip_x[2] = {-1, -1}, tip_y[2] = {0, 0};
  for (int y = std::max(0, (int) cy - hh); y <= (int) cy + hh && y < a.h; y++) {
    const float ry = (y - cy) * inv, rx = (x0 - cx) * inv;
    int32_t u = (int32_t) ((rx * c + ry * s + kRideW * 0.5f) * 65536), w = (int32_t) ((-rx * s + ry * c + kRideH * 0.5f) * 65536);
    for (int x = x0; x <= x1; x++, u += du, w -= dw) {
      int al = 0, lum = 0, tin = 0;
      for (int q = 0; q < spots; q++) {
        int pu = (u + spot_u[q]) >> 16;
        const int pw = (w + spot_w[q]) >> 16;
        if (pu < 0 || pw < 0 || pu >= kRideW || pw >= kRideH) continue;
        if (flip) pu = kRideW - 1 - pu;
        const int at = pw * kRideW + pu, one = A[at];
        if (one == 0) continue;
        al += one, lum += L[at] * one, tin += T[at] * one;
      }
      if (al < 20 * spots) continue;
      lum /= al, tin /= al;
      const int cover = std::min(256, al * 256 / (255 * spots) * 5 / 4);
      uint8_t *o = l.c[y * l.w + x];
      for (int k = 0; k < 3; k++) {
        const int own = 255 + ((int) (tail >> (16 - 8 * k) & 255) - 255) * tin / 255;
        const int want = own * lum / 255 * (int) lit_body[k + 1] / 255;
        o[k] = (uint8_t) (o[k] + ((want - o[k]) * cover >> 8));
      }
      if (cover > 110) {
        if (tip_x[0] < 0 || x < tip_x[0]) tip_x[0] = x, tip_y[0] = y;
        if (x > tip_x[1]) tip_x[1] = x, tip_y[1] = y;
      }
    }
  }
  if (kind == RIDE_HELI) {
    const float hx = X(0, -9.4f), hy = Y(0, -9.4f), rx = 41 * a.scale, ry = 18 * a.scale;
    ride_disc(l, a, hx, hy, rx, ry, blade, 0.22f);
    for (int k = 0; k < 4; k++) {  // each blade and the blur it leaves
      const float g = ms * 0.012f + k * 0.7854f;
      const int n = (int) (rx * 1.2f);
      for (int i = -n; i <= n; i++)
        ride_mix(l, (int) lroundf(hx + cosf(g) * rx * i / n), (int) lroundf(hy + sinf(g) * ry * i / n), blade, k & 1 ? 0.25f : 0.7f);
    }
  } else if (tip_x[0] >= 0) {
    const bool flash = ms % 1100 < 90;
    for (int k = 0; k < 2; k++) {  // red on the left wing, green on the right
      put(l, tip_x[k], tip_y[k], k ? 0x1EFF3C : 0xFF1E1E);
      if (flash)
        for (int q = 0; q < 5; q++) add(l, tip_x[k] + (q == 1) - (q == 2), tip_y[k] + (q == 3) - (q == 4), 0xFFFFFF, 0.9f);
    }
  }
  if (ms % 1300 > 1180) add(l, lroundf(X(0, kind == RIDE_HELI ? -8 : -4)), lroundf(Y(0, kind == RIDE_HELI ? -8 : -4)), 0xFF3C3C);
}

// The square screen's last rows, darker so the words read over a bright cloud
inline void ride_shade(Lit &l) {
  for (int y = l.h - 26; y < l.h; y++) {
    const int k = 256 - std::min(150, (y - (l.h - 27)) * 17);
    uint8_t *p = l.c[y * l.w];
    for (int i = 0; i < l.w * 3; i++) p[i] = (uint8_t) (p[i] * k >> 8);
  }
}

// ---- The words -----------------------------------------------------------------

constexpr uint32_t kRideLineMs = 3000;  // each detail's turn on the 64x64's last line

inline void ride_words(F1Frame &f, const FlScene &s, const RideLay &a) {
  FlrWords w = flr_words(s, f.w == 256);
  const Plane &p = s.sky->p[s.card];
  const uint32_t name = p.emergency ? kFlRed : kFlGold;
  const bool square = f.h > 64;
  if (s.quiet && !square) {  // a plane from farther out than the owner looks: say so in the sky, and how far
    f1_text(f, 2, 1, "Quiet sky", kFlLight);
    char far[16];
    dist_text(far, sizeof(far), p.dist_km, s.metric);
    if (a.w > 64) f1_text(f, a.w - 1, 1, far, kFlWhite, F1Font::F8, F1Align::RIGHT);
  }
  if (f.w == 64) {
    f1_text(f, 1, 47, w.label, name);
    if (1 + f1_text_w(w.label, F1Font::F8) < 55) vr(f, 56, 49, p);
    const char *turn[4];
    int n = 0;
    for (const char *t : {&w.sub[0], &w.alt[0], &w.speed[0], &w.type[0]})
      if (t[0] != '\0') turn[n++] = t;
    if (n > 0) flr_small_text(f, 1, 56, turn[s.ms / kRideLineMs % n], kFlWhite);
  } else if (square) {  // in the corners, with the scene behind
    const F1Font big = flr_fit(w.label, 62, F1Font::F12);
    if (s.quiet) snprintf(w.type, sizeof(w.type), "Quiet sky");
    if (f1_text_w(w.type, F1Font::F8) > 62) plane_type_name(w.type, sizeof(w.type), p.type, false);
    f1_text(f, 1, 0, w.label, name, big);
    f1_text(f, 127, 0, w.sub, kFlWhite, flr_fit(w.sub, 122 - f1_text_w(w.label, big), F1Font::F12), F1Align::RIGHT);
    flr_small_text(f, 1, 12, w.type, kFlLight);
    flr_tight(w.alt);
    vr(f, 1, 121, p), f1_text(f, 11, 119, w.alt, kFlWhite);
    f1_text(f, 127, 110, w.speed, kFlLight, F1Font::F8, F1Align::RIGHT);
    f1_text(f, 127, 119, w.where, w.last_rgb, F1Font::F8, F1Align::RIGHT);
  } else if (f.w == 128) {
    flr_tight(w.sub), flr_tight(w.alt);
    const int alt = 128 - f1_text_w(w.alt, F1Font::F8), end = 42 + f1_text_w(w.sub, F1Font::F8);
    f1_text(f, 1, 56, w.label, name);
    f1_text(f, 128, 56, w.alt, kFlWhite, F1Font::F8, F1Align::RIGHT);
    if (end < alt) flr_small_text(f, 42, 56, w.sub, kFlWhite);
    if (end < alt - 9) vr(f, alt - 9, 58, p);
  } else {
    const int x = a.w + 6, room = f.w - x;
    f1_rect(f, a.w + 1, 1, a.w + 2, 62, tone(p));
    f1_text(f, x, 0, w.label, name, flr_fit(w.label, room, F1Font::F16));
    f1_text(f, x, 16, w.sub, kFlWhite, flr_fit(w.sub, room, f.w == 256 ? F1Font::F16 : F1Font::F12));
    if (f1_text_w(w.type, F1Font::F8) > room) plane_type_name(w.type, sizeof(w.type), p.type, false);
    flr_small_text(f, x, 33, w.type, kFlLight);
    if (f.w == 256 && x + 14 + f1_text_w(w.alt, F1Font::F8) + f1_text_w(w.speed, F1Font::F8) > f.w) flr_tight(w.alt);
    vr(f, x, 45, p), f1_text(f, x + 10, 43, w.alt, kFlWhite);
    if (f.w == 256) f1_text(f, f.w - 1, 43, w.speed, kFlLight, F1Font::F8, F1Align::RIGHT);
    if (w.overhead && f1_text_w(w.where, F1Font::F8) > room) snprintf(w.where, sizeof(w.where), "Over in %ds", w.secs);
    f1_text(f, x, 54, w.where, w.last_rgb);
  }
}

// ---- The look ------------------------------------------------------------------

inline void ride(F1Frame &f, const FlScene &s) {
  Lit &l = *lit(f);
  const Plane &p = s.sky->p[s.card];
  const float track = std::isfinite(p.track) ? p.track : 0;
  const float ft = p.alt_ft == kAltUnknown ? 3000 : std::max(60.0f, (float) p.alt_ft - p.home_ft);
  const AreaMap *map = s.map != nullptr && s.map->ok() ? s.map : nullptr;
  RideEye v;
  v.at = ride_lay(f.w, f.h);
  v.cx = v.at.w * 0.5f;
  // Kilometers from the map's center, or with no map from the nearest whole degree
  const float lat0 = roundf(p.lat);
  v.e = map != nullptr ? map->east(p.lon) : (p.lon - roundf(p.lon)) * kAreaKmPerDeg * cosf(fl_rad(lat0));
  v.n = map != nullptr ? map->north(p.lat) : (p.lat - lat0) * kAreaKmPerDeg;
  v.alt = ft * 0.0003048f + 0.01f, v.fe = sinf(fl_rad(track)), v.fn = cosf(fl_rad(track));
  const RideLight t = ride_light(p, track, s.utc, s.hour);
  const RideSky sky = ride_sky(t);
  fill(l, 0);
  ride_draw_sky(l, v, t, sky, track);
  ride_draw_land(l, v, t, sky.low);
  if (map != nullptr) ride_draw_water(l, v, t, sky.low, *map);
  if (t.day < 0.95f) ride_draw_lights(l, v, 1 - t.day, map);
  if (map != nullptr) {
    ride_draw_lines(l, v, t.day, *map, AreaKind::RIVER);
    ride_draw_lines(l, v, t.day, *map, AreaKind::ROAD);
    ride_draw_runways(l, v, t.day, *map, s.ms);
  }
  if (ft > 16000) ride_draw_clouds(l, v, t, ride_ease(ft, 16000, 21000));
  ride_draw_plane(l, v, t, p, s.ms);
  if (f.h > 64) ride_shade(l);
  // Stars and lights are added past the scene's edge: the words' side is black
  if (v.at.w < l.w)
    for (int y = 0; y < l.h; y++) memset(l.c[y * l.w + v.at.w], 0, (size_t) (l.w - v.at.w) * 3);
  show(f, l);
  f.nt = 0;
  ride_words(f, s, v.at);
}

}  // namespace flt
}  // namespace espn
