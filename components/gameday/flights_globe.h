// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The globe, turning along the plane's real route. A plane whose route isn't
// known gets the way it is headed: the globe turns to it, and dots run ahead.
#pragma once

#include <ctime>

#include "flights_draw.h"
#include "flights_land.h"
#include "flights_trip.h"

namespace espn {
namespace flt {

struct V3 { float x, y, z; };
inline V3 vec(float la, float lo) { la = fl_rad(la); lo = fl_rad(lo); return {cosf(la) * cosf(lo), cosf(la) * sinf(lo), sinf(la)}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 unit(V3 a) { const float k = 1 / sqrtf(std::max(1e-9f, dot(a, a))); return {a.x * k, a.y * k, a.z * k}; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
// Built for speed: the ball is thousands of these a frame.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("O2")
#endif
// One over the square root of x > 0, within a few millionths. The library's
// square root and division are slow on the panel's chip, and so is a plain
// memcpy, which its build makes a real call.
inline float quick_rsqrt(float x) {
  uint32_t i; __builtin_memcpy(&i, &x, 4); i = 0x5F375A86u - (i >> 1); float r; __builtin_memcpy(&r, &i, 4);
  r *= 1.5f - 0.5f * x * r * r; return r * (1.5f - 0.5f * x * r * r);
}
inline float quick_sqrt(float x) { return x > 1e-12f ? x * quick_rsqrt(x) : 0; }
inline float quick_atan2(float y, float x) {  // within a quarter of a degree, in degrees
  const float a = fabsf(x), b = fabsf(y), hi = std::max(a, b), k = hi > 1e-12f ? quick_rsqrt(hi) : 0, z = std::min(a, b) * k * k;
  float r = z * (45.0f + 15.64f * (1 - z)); if (b > a) r = 90 - r; if (x < 0) r = 180 - r; return y < 0 ? -r : r;
}
inline float quick_lat(float z) {  // asin without a division, within a hundredth of a degree
  const float a = std::min(1.0f, fabsf(z)), d = quick_sqrt(1 - a) * (89.99613f + a * (-12.15326f + a * (4.25484f - a * 1.07311f)));
  return z < 0 ? d - 90 : 90 - d;
}
// far: without the islands too small to see on a whole globe
inline bool is_land(V3 p, bool far = false) {
  const float la = quick_lat(p.z), lo = quick_atan2(p.y, p.x);
  const int r = std::min(359, std::max(0, (int) ((90 - la) * 2))), c = std::min(719, std::max(0, (int) ((lo + 180) * 2)));
  if (!(kFtLand[r * 90 + (c >> 3)] >> (7 - (c & 7)) & 1)) return false;
  return !far || !(kFtIslets[(r >> 2) * 23 + (c >> 5)] >> (7 - (c >> 2 & 7)) & 1);
}
// Where the globe goes on a screen: the box it is clipped to, from the top left,
// its middle, and its radius when the whole of it shows. A round one keeps to
// that circle close in too, so the corners stay free for the words.
struct GlobeBox { int w, h; float cx, cy, r; bool round; };
inline GlobeBox globe_box(int w, int h) {
  if (h >= 128) return {128, 128, 63.5f, 63.5f, 58, true};
  if (w <= 64) return {64, 46, 31.5f, 22.5f, 20, false};
  if (w >= 256) return {128, 64, 63.5f, 31.5f, 29, false};
  if (w >= 192) return {96, 64, 47.5f, 31.5f, 29, false};
  return {67, 64, 31, 31.5f, 29, false};
}
inline float lat_of(V3 a) { return asinf(std::min(1.0f, std::max(-1.0f, a.z))) / kFlRadPerDeg; }

struct GlobeView { V3 c, E, U; float R; };
inline GlobeView globe_view(V3 c, float R) { const V3 E = unit(cross({0, 0, 1}, c)); return {c, E, cross(c, E), R}; }

// The ball itself. Looking up what is at a pixel is the slow part, so every
// other pixel of every other row is looked up, and one between them only when
// those around it differ. One beside a coast or the globe's edge is looked up
// up to twice more to smooth it. An island of a pixel or two falls between
// lookups on one frame and not the next, so it would blink as the globe turns:
// small islands wait until the globe is close in, and land with fewer than three
// pixels of it together is sea.
enum : uint8_t { G_SPACE, G_AIR, G_SEA, G_LAND, G_ICE };
inline void globe_ball(Lit &l, const GlobeBox &b, const GlobeView &v, V3 sun) {
  const V3 sl = {dot(sun, v.E), dot(sun, v.U), dot(sun, v.c)};
  const float edge = b.round && v.R > b.r ? b.r * b.r / (v.R * v.R) : 1.0f, air = edge * 1.10f;
  const bool far = v.R < 64;  // a pixel is over 100 km
  auto what = [&](float X, float Y, float &Z) -> uint8_t {
    const float r2 = X * X + Y * Y; Z = 0;
    if (r2 > edge) return r2 < air ? G_AIR : G_SPACE;
    Z = quick_sqrt(1 - r2);
    const V3 g = {X * v.E.x + Y * v.U.x + Z * v.c.x, X * v.E.y + Y * v.U.y + Z * v.c.y, Y * v.U.z + Z * v.c.z};
    return !is_land(g, far) ? G_SEA : fabsf(g.z) > 0.927f ? G_ICE : G_LAND;
  };
  static const uint8_t kRgb[5][3] = {{0, 0, 0}, {14, 50, 110}, {10, 60, 170}, {50, 190, 70}, {200, 215, 230}};
  const float inv = 1 / v.R; const bool near = v.R > b.r * 1.1f;
  uint8_t rows[4][132]; float Z;  // what is at each pixel, from two left of the box, of the rows around this one
  int16_t suns[2][66];  // the sun on the ball, of 256, at every other pixel of the even rows on each side
  auto row = [&](int y) { return rows[(y + 4) & 3] + 2; };
  auto at = [&](int x, int y) { return what((x - b.cx) * inv, (b.cy - y) * inv, Z); };
  auto even = [&](int y) {
    uint8_t *r = row(y); r[-2] = at(-2, y); int16_t *sun = suns[y >> 1 & 1]; const float Y = (b.cy - y) * inv;
    for (int x = 0; x <= b.w + 1; x += 2) {  // past the box, as the one after its last is read
      r[x] = at(x, y);
      sun[x >> 1] = (int16_t) (std::min(1.0f, std::max(0.36f, ((x - b.cx) * inv * sl.x + Y * sl.y + Z * sl.z) * 3 + 0.35f)) * (0.45f + 0.55f * Z) * 256);
      r[x - 1] = r[x - 2] == r[x] ? r[x] : at(x - 1, y);
    }
  };
  auto odd = [&](int y) {  // the rows above and below it are in
    uint8_t *r = row(y); const uint8_t *up = row(y - 1), *dn = row(y + 1);
    for (int x = -1; x <= b.w; x += 2) {
      const uint8_t k = up[x];
      const bool same = k == up[x - 1] && k == up[x + 1] && k == dn[x - 1] && k == dn[x] && k == dn[x + 1];
      r[x] = same ? k : at(x, y); r[x + 1] = up[x + 1] == dn[x + 1] ? up[x + 1] : at(x + 1, y);
    }
  };
  even(-2); even(0); odd(-1);
  for (int y = 0; y < b.h; y++) {
    if (y % 2 == 0) even(y + 2), odd(y + 1);
    const uint8_t *up = row(y - 1), *me = row(y), *dn = row(y + 1);
    const float Y = (b.cy - y) * inv; uint8_t *out = l.c[y * l.w];
    const int16_t *s0 = suns[y >> 1 & 1], *s1 = y & 1 ? suns[(y + 1) >> 1 & 1] : s0;
    for (int x = 0; x < b.w; x++, out += 3) {
      uint8_t k = me[x]; const float X = (x - b.cx) * inv; int sum[3], day = 256, over = 8;
      bool plain = k == up[x] && k == dn[x] && k == me[x - 1] && k == me[x + 1];
      if (!plain && k >= G_SEA) {
        int land = 0, off = 0;
        for (const uint8_t *q : {up, me, dn}) for (int i = -1; i <= 1; i++) land += q[x + i] >= G_LAND, off += q[x + i] <= G_AIR;
        if (land < 3) k = G_SEA, plain = off == 0;
      }
      if (plain && k == G_SPACE) continue;
      if (!plain || k > G_AIR) day = (s0[x >> 1] + s0[(x + 1) >> 1] + s1[x >> 1] + s1[(x + 1) >> 1]) >> 2;
      if (plain) {
        for (int i = 0; i < 3; i++) sum[i] = kRgb[k][i] * day;
      } else {
        // The middle counts half and two opposite quarters the rest, picked to
        // reach into a corner. One with nothing else on its two sides is the
        // same as the middle.
        const bool slant = (me[x - 1] != k && up[x] != k) || (me[x + 1] != k && dn[x] != k);
        over = 10; for (int i = 0; i < 3; i++) sum[i] = kRgb[k][i] * (k <= G_AIR ? 256 : day) * 2;
        for (int side = -1; side <= 1; side += 2) {
          const int down = slant ? side : -side;
          const uint8_t k4 = me[x + side] == k && (down > 0 ? dn : up)[x] == k ? k : what(X + 0.3f * side * inv, Y - 0.3f * down * inv, Z);
          for (int i = 0; i < 3; i++) sum[i] += kRgb[k4][i] * (k4 <= G_AIR ? 256 : day);
        }
      }
      // Close in, the ball runs past the box: it fades out at the words
      const int fade = near ? std::min(6, std::min(b.w < l.w ? b.w - x : 6, b.h < l.h ? b.h - y : 6)) : 6;
      if (fade < 6) for (int &c : sum) c = c * fade / 6;
      if (sum[2] > 0) for (int i = 0; i < 3; i++) out[i] = (uint8_t) (sum[i] >> over);
    }
  }
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

// The words, the same five on every screen; an empty one is left out.
struct GlobeWords { char way[24], type[24], a[20], b[20], brief[16]; bool route; };
inline GlobeWords globe_words(const FlScene &s, const Route *r, float left_km) {
  GlobeWords w{}; const Plane &p = s.sky->p[s.card]; w.route = r != nullptr;
  plane_type_name(w.type, sizeof w.type, p.type, false);
  if (r != nullptr) {
    snprintf(w.way, sizeof w.way, "%s > %s", r->from, r->to);
    char n[16]; fl_grouped(n, sizeof n, lroundf(s.metric ? left_km : left_km / kKmPerMi));
    snprintf(w.a, sizeof w.a, "%s %s", n, s.metric ? "km" : "mi");
    // Low and far from where it lands, a jet's speed would make an hour's trip
    // read six (see fl_trip), so it says the speed
    if (p.alt_ft != kAltUnknown && p.alt_ft < kFlTripLowFt && std::isnan(fl_trip(*r, p).eta_s))
      speed_text(w.b, sizeof w.b, p.gs_kt, s.metric);
    else if (std::isfinite(p.gs_kt) && p.gs_kt > 60) {
      const int m = std::max(1, (int) lroundf(left_km / (p.gs_kt * kKmPerNm) * 60));
      if (m >= 6000) snprintf(w.b, sizeof w.b, "%dh left", m / 60); else if (m >= 60) snprintf(w.b, sizeof w.b, "%dh %dm left", m / 60, m % 60); else snprintf(w.b, sizeof w.b, "%d min left", m);
      if (m >= 60) snprintf(w.brief, sizeof w.brief, "%dh", (m + 30) / 60); else snprintf(w.brief, sizeof w.brief, "%dm", m);
    }
    return w;
  }
  if (p.ground) snprintf(w.way, sizeof w.way, "On ground");
  else if (std::isfinite(p.track)) snprintf(w.way, sizeof w.way, "Heading %s", compass8(p.track));
  else where_text(w.way, sizeof w.way, p, s.metric);
  if (!p.ground) alt_text(w.a, sizeof w.a, p, s.metric);
  speed_text(w.b, sizeof w.b, p.ground ? NAN : p.gs_kt, s.metric);
  return w;
}
// No plane near: the words say so, and how far off this one is.
inline void globe_quiet(GlobeWords &w, const FlScene &s) {
  const Plane &p = s.sky->p[s.card];
  snprintf(w.type, sizeof w.type, "Quiet sky"); where_text(w.a, sizeof w.a, p, s.metric);
  char d[16]; dist_text(d, sizeof d, p.dist_km, s.metric); flr_tight(d); snprintf(w.brief, sizeof w.brief, "%s", d);
}
inline void globe_text(F1Frame &f, const FlScene &s, const GlobeBox &b, GlobeWords &w) {
  const Plane &p = s.sky->p[s.card]; const char *label = plane_label(p); const uint32_t name = p.emergency ? kFlRed : kFlGold;
  const uint32_t last = w.route ? kFlCyan : kFlWhite;
  if (f.w == 64) {
    f1_text(f, 1, 47, label, name);
    if (w.brief[0] && 1 + f1_text_w(label, F1Font::F8) + 3 + f1_text_w(w.brief, F1Font::F8) <= 64) f1_text(f, 64, 47, w.brief, last, F1Font::F8, F1Align::RIGHT);
    else if (!w.route) vr(f, 57, 49, p);
    f1_text(f, 1, 56, w.way, kFlWhite);
  } else if (b.round) {
    // Two words to a corner: eight letters fit in the outer row, five in the inner
    auto corner = [&](bool right, bool low, const char *out, uint32_t c1, const char *in, uint32_t c2) {
      const F1Align a = right ? F1Align::RIGHT : F1Align::LEFT; const int x = right ? 128 : 0;
      f1_text(f, x, low ? 120 : 0, out, c1, F1Font::F8, a); f1_text(f, x, low ? 111 : 9, in, c2, F1Font::F8, a);
    };
    char way[24]; snprintf(way, sizeof way, "%s", w.way); if (w.route) flr_tight(way);  // "OKC>DFW"
    if (strlen(way) > 8 || !w.route) snprintf(way, sizeof way, "%s", w.way);  // too long: "KOKC >" over "KDFW", and "Heading" over "NW"
    char *cut = strrchr(way, ' '); if (cut != nullptr) *cut++ = 0;
    flr_tight(w.a); flr_tight(w.b); if (char *t = strstr(w.b, "left")) *t = 0;  // "43,000ft", "12h45m"
    char off[8] = ""; if (s.quiet) if (char *t = strstr(w.a, compass8(p.brg_deg))) snprintf(off, sizeof off, "%s", t), *t = 0;
    corner(false, false, label, name, p.type, kFlLight);
    corner(true, false, way, kFlWhite, cut != nullptr ? cut : "", kFlWhite);
    corner(false, true, w.a, kFlWhite, s.quiet ? "Quiet" : w.route ? "To go" : "", kFlGrey);
    corner(true, true, w.b, last, off, kFlWhite);
  } else {
    const int x = b.w + (f.w == 128 ? 2 : 6), room = f.w - x; const bool big = f.w > 128;
    f1_text(f, x, big ? 0 : 2, label, name, big ? F1Font::F16 : F1Font::F12);
    f1_text(f, x, 17, w.way, kFlWhite, flr_fit(w.way, room, f.w >= 256 ? F1Font::F16 : big ? F1Font::F12 : F1Font::F8));
    if (f1_text_w(w.type, F1Font::F8) > room) snprintf(w.type, sizeof w.type, "%s", p.type);
    int y = big ? 35 : 29; const int step = big ? 10 : 11;
    if (w.type[0]) flr_small_text(f, x, y, w.type, kFlGrey), y += step;
    if (w.a[0]) f1_text(f, x, y, w.a, kFlWhite), y += step;
    if (w.b[0]) f1_text(f, x, y, w.b, last);
  }
}

inline void globe(F1Frame &f, const FlScene &s, uint32_t in_ms) {
  Lit &l = *lit(f); const Plane &p = s.sky->p[s.card]; const GlobeBox b = globe_box(f.w, f.h); memset(l.c, 0, (size_t) l.w * l.h * 3);
  for (int i = 0; i < 40; i++) { const uint32_t h = hash(i, 3); add(l, h % b.w, (h >> 8) % b.h, (40 + (h >> 16) % 100) * 0x10101); }
  const Route *r = s.route != nullptr && std::isfinite(s.route->from_lat) && std::isfinite(s.route->from_lon) && std::isfinite(s.route->to_lat) && std::isfinite(s.route->to_lon) ? s.route : nullptr;
  const V3 at = vec(p.lat, p.lon), A = r ? vec(r->from_lat, r->from_lon) : at, B = r ? vec(r->to_lat, r->to_lon) : at;
  const float om = acosf(std::min(1.0f, std::max(-1.0f, dot(A, B)))), so = sinf(om);
  const float gone = r ? haversine_km(r->from_lat, r->from_lon, p.lat, p.lon) : 0, left = r ? haversine_km(p.lat, p.lon, r->to_lat, r->to_lon) : 0;
  const float prog = r ? gone / std::max(1.0f, gone + left) : 0;
  auto way = [&](float t) {
    if (so < 1e-4f) return A;
    const float a = sinf((1 - t) * om) / so, k = sinf(t * om) / so; return V3{a * A.x + k * B.x, a * A.y + k * B.y, a * A.z + k * B.z};
  };
  // Straight on from the plane, the way it is headed, d radians along
  const bool headed = r == nullptr && !p.ground && std::isfinite(p.track);
  const V3 east = unit(cross({0, 0, 1}, at)), north = cross(at, east); const float ts = headed ? sinf(fl_rad(p.track)) : 0, tc = headed ? cosf(fl_rad(p.track)) : 1;
  auto ahead = [&](float d) {
    const float a = cosf(d), k = sinf(d);
    return V3{a * at.x + k * (north.x * tc + east.x * ts), a * at.y + k * (north.y * tc + east.y * ts), a * at.z + k * (north.z * tc + east.z * ts)};
  };
  float e = std::min(1.0f, in_ms / (r ? 13000.0f : 8000.0f)); e = e * e * (3 - 2 * e);
  // Starts half a turn of the trip away and ends over the plane, closer in for a short trip
  V3 c = r ? unit(way(prog * e)) : at;
  if (om < 0.7f) c = vec(lat_of(c), quick_atan2(c.y, c.x) - (1 - e) * 100);
  if (r && om < 0.7f) { const V3 mid = unit(way(0.5f)); c = unit({c.x + (mid.x - c.x) * e, c.y + (mid.y - c.y) * e, c.z + (mid.z - c.z) * e}); }
  if (headed) { const V3 on = ahead(0.12f); c = unit({c.x + (on.x - c.x) * e, c.y + (on.y - c.y) * e, c.z + (on.z - c.z) * e}); }
  c = vec(lat_of(c) * (om < 0.7f ? 0.9f + 0.1f * e : 0.9f), atan2f(c.y, c.x) / kFlRadPerDeg);
  // In radii of the whole globe: a short trip as close as 2.6, a plane with no route 2
  const float in = r ? std::min(2.6f, std::max(1.0f, 1.45f / std::max(0.05f, om))) : 2.0f, R = b.r * (1 + (in - 1) * e * e);
  const GlobeView v = globe_view(c, R);
  V3 sun = c;  // until the clock is set, daylight wherever it looks
  if (s.utc > 0) {
    const time_t now = (time_t) s.utc; struct tm u; gmtime_r(&now, &u);
    sun = vec(-23.4f * cosf((u.tm_yday + 10) * 0.017202f), 180 - (u.tm_hour + u.tm_min / 60.0f) * 15);
  }
  globe_ball(l, b, v, sun);
  auto spot = [&](V3 q, float up, float &x, float &y) {
    const float a = dot(q, v.E) * up, k = dot(q, v.U) * up; x = b.cx + a * R; y = b.cy - k * R;
    return (dot(q, c) > 0 || a * a + k * k > 1) && x > -1 && y > -1 && x < b.w - 1 && y < b.h - 1;
  };
  const float arc = 0.13f * std::min(1.0f, om); auto up = [&](float t) { return 1 + arc * sinf(3.1416f * t); };
  float x, y;
  if (r) for (int i = 0; i <= 120; i++) {
    const float t = i / 120.0f;
    if (!spot(way(t), up(t), x, y)) continue;
    if (t <= prog * e) add(l, x, y, 0xFFB000, 0.9f); else if (i % 5 < 2) add(l, x, y, 0xAAAAAA, 0.7f);
  }
  if (headed) {
    const float px = 1 / R; const int n = (int) (0.55f * R), run = (int) (s.ms / 160 % 5);
    for (int i = 1; i <= n; i++) {
      if (i < n / 3 && spot(ahead(-i * px), 1, x, y)) add(l, x, y, 0xFFB000, 0.8f * (1 - i * 3.0f / n));
      if ((i + 5 - run) % 5 < 2 && spot(ahead(i * px), 1, x, y)) add(l, x, y, 0xFFFFFF, 0.9f * (1 - (float) i / n));
    }
  }
  const float t = prog * e; const bool seen = spot(r ? way(t) : at, r ? up(t) : 1, x, y);
  // On a trip a few pixels long the plane's picture would hide the line, so it stays a small cross
  const bool plane = r ? om * R > 16 : headed;
  if (seen && !plane) for (int q = 0; q < 5; q++) add(l, x + (q == 1) - (q == 2), y + (q == 3) - (q == 4), 0xFFFFFF);
  show(f, l); f.nt = 0;
  if (seen && plane) {
    float x2, y2; const float t1 = std::max(0.0f, t - 0.02f), t2 = std::min(1.0f, t1 + 0.04f); float x1 = x, y1 = y;
    if (r) spot(way(t1), up(t1), x1, y1), spot(way(t2), up(t2), x2, y2); else spot(ahead(0.03f), 1, x2, y2);
    Plane q = p; q.track = fl_wrap360(atan2f(x2 - x1, y1 - y2) / kFlRadPerDeg);
    icon(f, x, y, q, kFlGold, b.r >= 40 ? 12 : b.r > 20 ? 10 : 8, s.ms);
    if (b.w < f.w) f1_rect(f, b.w, 0, f.w - 1, f.h - 1, 0);
    if (b.h < f.h) f1_rect(f, 0, b.h, f.w - 1, f.h - 1, 0);
  }
  GlobeWords w = globe_words(s, r, left); if (s.quiet) globe_quiet(w, s); globe_text(f, s, b, w);
}

}  // namespace flt
}  // namespace espn
