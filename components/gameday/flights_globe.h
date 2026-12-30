// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The globe, turning along the plane's real route.
#pragma once

#include <ctime>

#include "flights_draw.h"
#include "flights_land.h"

namespace espn {
namespace flt {

struct V3 { float x, y, z; };
inline V3 vec(float la, float lo) { la = fl_rad(la); lo = fl_rad(lo); return {cosf(la) * cosf(lo), cosf(la) * sinf(lo), sinf(la)}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 unit(V3 a) { const float k = 1 / sqrtf(std::max(1e-9f, dot(a, a))); return {a.x * k, a.y * k, a.z * k}; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float quick_atan2(float y, float x) {  // within a quarter of a degree, in degrees
  const float a = fabsf(x), b = fabsf(y), hi = std::max(a, b), z = hi > 0 ? std::min(a, b) / hi : 0;
  float r = z * (45.0f + 15.64f * (1 - z)); if (b > a) r = 90 - r; if (x < 0) r = 180 - r; return y < 0 ? -r : r;
}
inline bool is_land(V3 p) {
  const float la = quick_atan2(p.z, sqrtf(p.x * p.x + p.y * p.y)), lo = quick_atan2(p.y, p.x);
  const int r = std::min(359, std::max(0, (int) ((90 - la) * 2))), c = std::min(719, std::max(0, (int) ((lo + 180) * 2)));
  return kFtLand[r * 90 + (c >> 3)] >> (7 - (c & 7)) & 1;
}
inline void globe(F1Frame &f, const FlScene &s, uint32_t in_ms) {
  Lit &l = *lit(f); const Plane &p = s.sky->p[s.card]; fill(l, 0);
  for (int i = 0; i < 40; i++) { const uint32_t h = hash(i, 3); add(l, h % 128, (h >> 8) % 64, (40 + (h >> 16) % 100) * 0x10101); }
  const Route *r = s.route != nullptr && std::isfinite(s.route->from_lat) && std::isfinite(s.route->to_lat) ? s.route : nullptr;
  const V3 at = vec(p.lat, p.lon), A = r ? vec(r->from_lat, r->from_lon) : at, B = r ? vec(r->to_lat, r->to_lon) : at;
  const float om = acosf(std::min(1.0f, std::max(-1.0f, dot(A, B))));
  const float gone = haversine_km(r ? r->from_lat : p.lat, r ? r->from_lon : p.lon, p.lat, p.lon), left = r ? haversine_km(p.lat, p.lon, r->to_lat, r->to_lon) : 0;
  const float prog = r ? gone / std::max(1.0f, gone + left) : 0;
  auto way = [&](float t) {
    const float so = sinf(om); if (so < 1e-4f) return A;
    const float a = sinf((1 - t) * om) / so, b = sinf(t * om) / so; return V3{a * A.x + b * B.x, a * A.y + b * B.y, a * A.z + b * B.z};
  };
  float e = std::min(1.0f, in_ms / 13000.0f); e = e * e * (3 - 2 * e);
  // Starts half a turn of the trip away and ends over the plane, closer in for a short trip
  V3 c = r ? unit(way(prog * e)) : at;
  if (om < 0.7f) { const float turn = (1 - e) * 100; c = vec(asinf(c.z) / kFlRadPerDeg, quick_atan2(c.y, c.x) - turn); }
  if (r && om < 0.7f) { const V3 mid = unit(way(0.5f)); c = unit({c.x + (mid.x - c.x) * e, c.y + (mid.y - c.y) * e, c.z + (mid.z - c.z) * e}); }
  c = vec(asinf(c.z) / kFlRadPerDeg * 0.9f + (om < 0.7f ? asinf(c.z) / kFlRadPerDeg * 0.1f * e : 0), atan2f(c.y, c.x) / kFlRadPerDeg);
  const float R = 29 + (r ? std::min(46.0f, std::max(0.0f, 42 / std::max(0.05f, om) - 29)) : 0) * e * e;
  const V3 E = unit(cross({0, 0, 1}, c)), U = cross(c, E);
  const time_t now = time(nullptr); struct tm u; gmtime_r(&now, &u);
  const V3 sun = vec(-23.4f * cosf((u.tm_yday + 10) * 0.017202f), 180 - (u.tm_hour + u.tm_min / 60.0f) * 15);
  const V3 sl = {dot(sun, E), dot(sun, U), dot(sun, c)};
  for (int y = 0; y < FH; y++) for (int x = 0; x < 67; x++) {
    float sum[3] = {0, 0, 0}; bool any = false;
    for (int q = 0; q < 4; q++) {
      const float X = (x + (q & 1 ? 0.25f : -0.25f) - 31) / R, Y = (31.5f - y + (q & 2 ? 0.25f : -0.25f)) / R, r2 = X * X + Y * Y;
      if (r2 > 1.0f) { if (r2 < 1.10f) { any = true; sum[0] += 14; sum[1] += 50; sum[2] += 110; } continue; }
      any = true; const float Z = sqrtf(1 - r2);
      const V3 g = {X * E.x + Y * U.x + Z * c.x, X * E.y + Y * U.y + Z * c.y, X * E.z + Y * U.z + Z * c.z};
      const float day = std::min(1.0f, std::max(0.16f, (X * sl.x + Y * sl.y + Z * sl.z) * 3 + 0.35f)) * (0.45f + 0.55f * Z);
      const bool L = is_land(g), ice = L && fabsf(g.z) > 0.927f;
      sum[0] += (ice ? 200 : L ? 50 : 10) * day; sum[1] += (ice ? 215 : L ? 190 : 60) * day; sum[2] += (ice ? 230 : L ? 70 : 170) * day;
    }
    if (any) put(l, x, y, (uint32_t) (sum[0] / 4) << 16 | (uint32_t) (sum[1] / 4) << 8 | (uint32_t) (sum[2] / 4));
  }
  float lx = 0, ly = 0; bool seen = false;
  auto spot = [&](V3 v, float up, float &x, float &y) {
    const float a = dot(v, E) * up, b = dot(v, U) * up; x = 31 + a * R; y = 31.5f - b * R; return dot(v, c) > 0 || a * a + b * b > 1;
  };
  if (r) for (int i = 0; i <= 120; i++) {
    const float t = i / 120.0f; float x, y;
    if (!spot(way(t), 1 + 0.13f * std::min(1.0f, om) * sinf(3.1416f * t), x, y) || x > 66) continue;
    if (t <= prog * e) add(l, x, y, 0xFFB000, 0.9f); else if (i % 5 < 2) add(l, x, y, 0xAAAAAA, 0.7f);
  }
  seen = spot(r ? way(prog * e) : at, 1 + (r ? 0.13f * std::min(1.0f, om) * sinf(3.1416f * prog * e) : 0), lx, ly);
  if (seen && lx < 65) for (int q = 0; q < 5; q++) add(l, lx + (q == 1) - (q == 2), ly + (q == 3) - (q == 4), 0xFFFFFF);
  show(f, l); f.nt = 0; f1_rect(f, 67, 2, 127, 61, 0);
  char t[32]; f1_text(f, 69, 3, plane_label(p), kFlGold, F1Font::F12);
  if (r) snprintf(t, sizeof t, "%s > %s", r->from, r->to); else strcpy(t, "No route");
  f1_text(f, 69, 18, t, kFlWhite); f1_text(f, 69, 29, p.type, kFlGrey);
  if (r) {
    const float mi = s.metric ? left : left / kKmPerMi; snprintf(t, sizeof t, "%ld %s", lroundf(mi), s.metric ? "km" : "mi"); f1_text(f, 69, 40, t, kFlWhite);
    if (std::isfinite(p.gs_kt) && p.gs_kt > 60) {
      const int m = (int) lroundf(left / (p.gs_kt * 1.852f) * 60);
      if (m >= 60) snprintf(t, sizeof t, "%dh %dm left", m / 60, m % 60); else snprintf(t, sizeof t, "%d min left", m);
      f1_text(f, 69, 51, t, kFlCyan);
    }
  } else f1_text(f, 69, 40, "on file", kFlGrey);
}

}  // namespace flt
}  // namespace espn
