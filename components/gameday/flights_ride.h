// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Ride along: behind the real plane, over the real roads and runways.
#pragma once

#include "flights_draw.h"
#include "flights_ride_planes.h"
#include "flights_town.h"

namespace espn {
namespace flt {

struct Eye { float e, n, alt, fe, fn; };
constexpr float kFocal = 165.0f; constexpr int kHy = 15;
inline bool look_at(const Eye &v, float e, float n, float &x, float &y, float &d) {
  const float de = e - v.e, dn = n - v.n;
  d = de * v.fe + dn * v.fn;
  if (d < 0.08f) return false;
  x = 64 + (de * v.fn - dn * v.fe) * kFocal / d; y = kHy + v.alt * kFocal / d;
  return x > -40 && x < 168 && y < 64;
}
inline void ride(F1Frame &f, const FlScene &s) {
  Lit &l = *lit(f); const Plane &p = s.sky->p[s.card];
  const float trk = std::isfinite(p.track) ? p.track : 0;
  const float ft = p.alt_ft == kAltUnknown ? 3000 : std::max(60.0f, (float) p.alt_ft - p.home_ft);
  const Eye v = {east(p.lon), north(p.lat), ft * 0.0003048f + 0.01f, sinf(fl_rad(trk)), cosf(fl_rad(trk))};
  fill(l, 0x05070B);
  for (int y = 0; y <= kHy; y++) {
    const float k = (float) y / kHy, k2 = k * k;
    const uint32_t c = (uint32_t) (6 + 70 * k2 * k) << 16 | (uint32_t) (8 + 34 * k2) << 8 | (uint32_t) (30 + 44 * k);
    for (int x = 0; x < FW; x++) put(l, x, y, c);
  }
  for (int i = 0; i < 40; i++) {  // stars hold still while the plane turns
    const uint32_t h = hash(i, 7); const float az = fl_wrap360((float) (h % 3600) / 10.0f - trk + 180) - 180;
    if (fabsf(az) < 24) { const int b = 60 + (h >> 12) % 110, y = (h >> 20) % 12; add(l, 64 + az * 2.88f, y, b * 0x10101); }
  }
  float x, y, d;
  // City lights out of a hash, coarser farther out, so there are always about as many
  float reach = 0.25f; while (reach < v.alt * 3.0f) reach *= 2;
  for (int band = 0; band < 4; band++, reach *= 2) {
    const float cell = reach / 9;
    float e0 = 1e9f, e1 = -1e9f, n0 = 1e9f, n1 = -1e9f;
    for (int q = 0; q < 4; q++) {
      const float dd = q & 1 ? reach * 2 : reach, r = (q & 2 ? 0.42f : -0.42f) * dd;
      const float e = v.e + v.fe * dd + v.fn * r, n = v.n + v.fn * dd - v.fe * r;
      e0 = std::min(e0, e); e1 = std::max(e1, e); n0 = std::min(n0, n); n1 = std::max(n1, n);
    }
    for (int i = (int) floorf(e0 / cell); i <= (int) (e1 / cell) + 1; i++)
      for (int j = (int) floorf(n0 / cell); j <= (int) (n1 / cell) + 1; j++) {
        const uint32_t h = hash(i, j, band + 1);
        if ((h & 3) == 0) continue;
        if (!look_at(v, (i + (h >> 4 & 63) / 64.0f) * cell, (j + (h >> 10 & 63) / 64.0f) * cell, x, y, d) || d < reach || d >= reach * 2) continue;
        static const uint32_t kHue[3] = {0xFFAA50, 0xFFD296, 0xB4C8FF};
        add(l, x, y, kHue[(h >> 16) % 3], (0.18f + (h >> 20 & 31) / 62.0f) * (band == 3 ? 0.6f : 0.9f));
      }
  }
  // The real highways
  float pe = 0, pn = 0; bool on = false;
  for (size_t i = 0; i < sizeof(kFtRoads) / 4; i++) {
    if (kFtRoads[2 * i] == -32768) { on = false; continue; }
    const float e = kFtRoads[2 * i] / 100.0f, n = kFtRoads[2 * i + 1] / 100.0f;
    if (on) {
      // Clip to in front, then step along what is left in screen pixels
      float ax = pe, an = pn, bx = e, bn = n;
      float da = (ax - v.e) * v.fe + (an - v.n) * v.fn, db = (bx - v.e) * v.fe + (bn - v.n) * v.fn;
      const float nd = std::max(0.1f, v.alt * kFocal / 50);
      if ((da > nd || db > nd) && (da < 40 || db < 40)) {
        if (da < nd) { const float t = (nd - da) / (db - da); ax += (bx - ax) * t; an += (bn - an) * t; }
        if (db < nd) { const float t = (nd - db) / (da - db); bx += (ax - bx) * t; bn += (an - bn) * t; }
        float x0, y0, d0, x1, y1, d1;
        const bool a = look_at(v, ax, an, x0, y0, d0), b = look_at(v, bx, bn, x1, y1, d1);
        if (a || b) {
          const int m = std::min(200, std::max(1, (int) (std::max(fabsf(x1 - x0), fabsf(y1 - y0)))));
          for (int q = 0; q < m; q++) {
            // Even steps on the screen are even steps in 1/d
            const float t = (float) q / m, w = d0 + (d1 - d0) == 0 ? 1 : d0 / (d1 + (d0 - d1) * t) * t;
            const float gx = ax + (bx - ax) * w, gn = an + (bn - an) * w;
            if (look_at(v, gx, gn, x, y, d)) add(l, x, y, 0xC87022, std::min(0.75f, 0.25f + 2.2f * v.alt / d));
          }
        }
      }
    }
    pe = e; pn = n; on = true;
  }
  for (size_t r = 0; r + 3 < sizeof(kFtRunways) / 4; r += 4) {
    float ae = kFtRunways[r], an = kFtRunways[r + 1], be = kFtRunways[r + 2], bn = kFtRunways[r + 3];
    if ((be - ae) * v.fe + (bn - an) * v.fn < 0) { std::swap(ae, be); std::swap(an, bn); }
    const float len = hypotf(be - ae, bn - an), ux = (be - ae) / len, un = (bn - an) / len, w = 0.03f;
    if (!look_at(v, be, bn, x, y, d) && !look_at(v, ae, an, x, y, d) && d < 0) continue;
    for (float q = 0; q < len; q += 0.06f) {
      for (int k = -1; k <= 1; k += 2)
        if (look_at(v, ae + ux * q - un * w * k, an + un * q + ux * w * k, x, y, d)) add(l, x, y, 0xFFF0C8, std::min(0.75f, 0.16f + 1.5f / powf(d, 1.5f)));
      if (look_at(v, ae + ux * q, an + un * q, x, y, d) && d < 2.5f) add(l, x, y, 0x969696, 0.7f);
    }
    if (ux * v.fe + un * v.fn < 0.94f) continue;  // only the runways it points at get their approach lights
    for (int q = -3; q <= 3; q++)
      if (look_at(v, ae - un * w * q / 3, an + ux * w * q / 3, x, y, d)) add(l, x, y, 0x28FF5A, 0.9f);
    for (int q = 1; q < 13; q++)
      if (look_at(v, ae - ux * q * 0.06f, an - un * q * 0.06f, x, y, d)) add(l, x, y, 0xFFFFFF, 12 - q == (int) (s.ms / 80 % 13) ? 1.0f : 0.35f);
  }
  // The plane: a solid model lit by the moon and the city (testlooks/chase.py), 72x40, five banks
  const uint8_t kind = kind_of(p); const float sway = sinf(s.ms / 2600.0f), bob = sinf(s.ms / 1700.0f);
  const int pose = 2 + (int) lroundf(sway * 1.2f), ox = 64 - 36, oy = 15 + (int) lroundf(bob * 0.8f);
  const uint16_t *C = kFtChase + (kind * 5 + pose) * 2880; const uint8_t *AA = kFtChaseA + (kind * 5 + pose) * 2880;
  int tip[2] = {-1, -1};
  for (int j = 0; j < 40; j++) for (int i = 0; i < 72; i++) {
    const int al = AA[j * 72 + i], Y = oy + j; if (al == 0 || Y > 54) continue;
    uint8_t *c = l.c[Y * FW + ox + i]; const uint16_t v5 = C[j * 72 + i]; const int rgb[3] = {v5 >> 8 & 0xF8, v5 >> 3 & 0xFC, v5 << 3 & 0xF8};
    for (int k = 0; k < 3; k++) c[k] = (uint8_t) ((c[k] * (255 - al) + rgb[k] * al) / 255);
  }
  for (int i = 0; i < 36 && tip[0] < 0; i++) for (int j = 39; j >= 0; j--) if (AA[j * 72 + i] > 120) { tip[0] = j * 72 + i; break; }
  for (int i = 71; i > 36 && tip[1] < 0; i--) for (int j = 39; j >= 0; j--) if (AA[j * 72 + i] > 120) { tip[1] = j * 72 + i; break; }
  if (kind != HELI) for (int k = 0; k < 2; k++) if (tip[k] >= 0) {
    const int x = ox + tip[k] % 72, y = oy + tip[k] / 72; put(l, x, y, k ? 0x1EFF3C : 0xFF1E1E);
    if (s.ms % 1100 < 90) for (int q = 0; q < 5; q++) add(l, x + (q == 1) - (q == 2), y + (q == 3) - (q == 4), 0xFFFFFF, 0.9f);
  }
  if (kind == HELI) for (int k = 0; k < 4; k++) {  // the blades, and the blur they leave
    const float a = s.ms * 0.012f + k * 0.7854f; for (int i = -26; i <= 26; i++) add(l, 64 + cosf(a) * i, oy + 14 + sinf(a) * i * 0.38f, 0xBECDE6, k & 1 ? 0.35f : 0.85f);
  }
  if (s.ms % 1300 > 1180) add(l, 64, oy + (kind == HELI ? 12 : 24), 0xFF3C3C);
  show(f, l); f.nt = 0; bar(f, s);
}

}  // namespace flt
}  // namespace espn
