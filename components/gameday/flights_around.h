// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// All around you: the planes where you would look for them, under the sky as
// it is now. The view turns round the horizon, slowly where there are planes
// and quickly where there are none, so one plane in an empty sky keeps most
// of the turn. The sun, dusk and the stars are where they really are; the
// horizon has buildings where the area map has traffic lights that way, and
// hills and trees where it has none. The shapes are made up.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "area_map.h"
#include "flights_draw.h"
#include "flights_sun.h"

namespace espn {
namespace flt {

constexpr float kArTurnSecs = 22;  // once round the horizon
constexpr float kArFast = 40;      // degrees a second with no plane in the middle
constexpr int64_t kArClockSet = 1600000000;  // a clock before this (2020) isn't set yet

// The stars of magnitude 3.0 and brighter, from the Yale Bright Star Catalogue
// (5th edition, epoch 2000): right ascension in 65536ths of a turn,
// declination in hundredths of a degree, magnitude in tenths above -1.5.
struct ArStar { uint16_t ra; int16_t dec; uint8_t mag; };
constexpr ArStar kArStars[] = {
    {18439, -1672, 0}, {17474, -5270, 8}, {38942, 1918, 15}, {40031, -6084, 15}, {50833, 3878, 15},
    {14413, 4600, 16}, {14315, -820, 16}, {20903, 522, 19}, {4447, -5724, 20}, {16164, 741, 20},
    {38403, -6037, 21}, {54194, 887, 23}, {12557, 1651, 24}, {45029, -2643, 25}, {36645, -1116, 25},
    {21177, 2803, 26}, {62698, -2962, 27}, {34940, -5969, 28}, {56499, 4528, 28}, {33979, -6310, 28},
    {40032, -6084, 28}, {27688, 1197, 28}, {19052, -2897, 30}, {34186, -5711, 31}, {47951, -3710, 31},
    {14797, 635, 31}, {14850, 2861, 32}, {25177, -6972, 32}, {15301, -120, 32}, {33979, -6310, 32},
    {60449, -4696, 32}, {35227, 5596, 33}, {22279, -4734, 33}, {9299, 4986, 33}, {30207, 6175, 33},
    {19497, -2639, 33}, {50252, -3438, 34}, {22870, -5951, 34}, {37662, 4931, 34}, {48120, -4300, 34},
    {16363, 4495, 34}, {45905, -6903, 34}, {18100, 1640, 34}, {55781, -5674, 34}, {23880, -5471, 35},
    {17417, -1796, 35}, {20689, 3189, 35}, {25831, -866, 35}, {5788, 2346, 35}, {43668, 2592, 35},
    {6909, 8926, 35}, {51667, -2630, 35}, {1984, -1799, 35}, {15508, -194, 36}, {382, 2909, 36}, {3174, 3562, 36},
    {15827, -967, 36}, {38533, -3637, 36}, {40537, 7416, 36}, {48011, 1256, 36}, {62017, -4688, 36},
    {8564, 4096, 36}, {32270, 1457, 36}, {34657, -4896, 37}, {55625, 4026, 37}, {24940, -4343, 37},
    {1844, 5654, 37}, {15110, -30, 37}, {42539, 2671, 37}, {48998, 5149, 37}, {22008, -4000, 38},
    {25354, -5928, 38}, {5639, 4233, 38}, {418, 5915, 38}, {36588, 5493, 38}, {45974, -3429, 38},
    {37314, -5347, 38}, {40138, -4739, 38}, {39845, -4216, 38}, {43706, -2262, 38}, {30121, 5638, 39},
    {1196, -4231, 39}, {59355, 988, 39}, {48355, -3903, 39}, {62977, 2808, 39}, {46894, -1572, 39},
    {32487, 5369, 39}, {58190, 6259, 39}, {20211, -2930, 40}, {56716, 3397, 40}, {2581, 6072, 40},
    {63022, 1521, 40}, {25582, -5501, 40}, {8296, 409, 40}, {38026, -4729, 40}, {30679, 2052, 41},
    {45382, -1057, 41}, {15143, -1782, 41}, {33487, -1754, 41}, {33148, -5072, 41}, {52002, -2988, 41},
    {28216, 1984, 41}, {41734, -938, 41}, {16371, 3721, 41}, {43938, -1981, 41}, {5217, 2081, 41},
    {15458, -3407, 41}, {34333, -2340, 42}, {42975, 643, 42}, {3906, 6024, 42}, {37987, 1840, 42},
    {40893, -4313, 42}, {13516, 3317, 42}, {29435, -4942, 42}, {34460, -6914, 42}, {47821, -3730, 42},
    {19895, -3710, 42}, {40277, 2707, 42}, {50108, -2983, 42}, {53988, 1061, 42}, {44344, -369, 42},
    {44783, 6151, 42}, {36436, -3671, 42}, {40545, -1604, 42}, {29262, -6439, 43}, {15266, -591, 43},
    {45066, 2149, 43}, {48400, 457, 43}, {42559, -4117, 43}, {14011, -509, 43}, {47806, 5230, 43},
    {1172, -7725, 43}, {33457, -5875, 43}, {22189, -2430, 43}, {45570, 3160, 43}, {50425, -2542, 43},
    {45324, -2822, 43}, {602, 1518, 43}, {35598, 1096, 43}, {14939, -2076, 43}, {10656, 3188, 44},
    {43470, -6343, 44}, {47573, -5553, 44}, {5405, -6157, 44}, {60917, -6026, 44}, {10353, 2410, 44},
    {53930, 4513, 44}, {59485, -1613, 44}, {17429, 2251, 44}, {20689, 3189, 44}, {10825, 4001, 44},
    {41821, -6868, 44}, {43638, -2611, 44}, {44655, -2559, 44}, {52327, -2102, 44}, {20350, 829, 44},
    {35318, 3832, 44}, {58780, -557, 44}, {8410, 5351, 44}, {18657, -5061, 44}, {62032, 3022, 44},
    {10833, -1351, 44}, {34127, -1652, 44}, {47870, -4988, 44}, {60338, -32, 45}, {18383, 2513, 45},
    {26663, 2377, 45}, {13743, 4382, 45}, {49416, -3042, 45}, {52129, 1386, 45}, {5896, 3499, 45},
    {15367, 2114, 45}, {33229, -2262, 45}, {36360, -2317, 45},
};

// How each screen is laid out: degrees across it, the horizon's row, the row
// for straight up, and how big the planes are. 128x128 has its words in the
// four corners, over the scene.
struct ArFit { float view; int hz, top; float grow; };
inline ArFit ar_fit(const F1Frame &f) {
  if (f.w < 128) return {110, 36, 7, 0.8f};
  if (f.h >= 128) return {150, 108, 23, 1.3f};
  return {f.w >= 256 ? 290.0f : f.w >= 192 ? 230.0f : 170.0f, 46, 7, 1};
}

// ---- Which way the view faces ----------------------------------------------

// What is round the home: how built up it is in each direction, 36 of them
// from north, and how big a place it is, 0 a village to 1 a city.
struct ArPlace {
  float town[36]{}, big{0};
  AreaId id; uint32_t sum{0}; float lat{NAN}, lon{NAN};  // what it was worked out from
};
struct ArView { float mid{0}; uint32_t ms{0}; bool on{false}; ArPlace place; };

inline float ar_apart(float a, float b) { return fabsf(fl_wrap360(a - b + 180) - 180); }
// 1 with a plane in the middle of the view, 0 with none within 24 degrees
inline float ar_near(const Sky &sky, float az) {
  float d = 180;
  for (int i = 0; i < sky.n; i++) d = std::min(d, ar_apart(sky.p[i].brg_deg, az));
  return std::min(1.0f, std::max(0.0f, (24 - d) / 12));
}
// The speed past planes that makes a whole turn last kArTurnSecs.
inline float ar_slow(const Sky &sky) {
  float busy = 0;
  for (int a = 0; a < 360; a += 5) busy += 5 * ar_near(sky, a);
  return busy / (kArTurnSecs - (360 - busy) / kArFast);
}
// Starts a little before the card's plane, and again after a break.
inline void ar_turn(ArView &v, const FlScene &s, uint32_t ms) {
  if (!v.on || ms < v.ms || ms - v.ms > 2000) {
    v.mid = fl_wrap360(s.sky->p[s.card].brg_deg - 10); v.on = true;
  } else {
    const float k = ar_near(*s.sky, v.mid), slow = ar_slow(*s.sky);
    v.mid = fl_wrap360(v.mid + (kArFast + (slow - kArFast) * k) * (ms - v.ms) / 1000.0f);
  }
  v.ms = ms;
}

// ---- The sky ------------------------------------------------------------------

inline float ar_step(float a, float b, float x) { const float t = std::min(1.0f, std::max(0.0f, (x - a) / (b - a))); return t * t * (3 - 2 * t); }
// By the sun's height in degrees: how far into day, how strong the light along
// the horizon is, and how many of the stars are out.
struct ArLight { float day, glow, stars; };
inline ArLight ar_light(float sun_up) {
  return {ar_step(-9, 4, sun_up), ar_step(-15, -4, sun_up) * (1 - ar_step(1, 12, sun_up)), 1 - ar_step(-13, -6, sun_up)};
}
// Works out the place from the map's traffic lights, once for each map and
// home. The map has them closer together where there are few, so they are
// counted by the 2.5 km square: a square with any is built up.
inline void ar_look_round(ArPlace &p, const FlScene &s) {
  const AreaMap *m = s.map != nullptr && s.map->ok() && std::isfinite(s.home_lat) && std::isfinite(s.home_lon) ? s.map : nullptr;
  const AreaId id = m ? m->id() : AreaId{}; const uint32_t sum = m ? m->sum() : 0;
  if (id == p.id && sum == p.sum && (m == nullptr || (p.lat == s.home_lat && p.lon == s.home_lon))) return;
  p = ArPlace{}; p.id = id; p.sum = sum; p.lat = s.home_lat; p.lon = s.home_lon;
  if (m == nullptr) return;
  constexpr int kOut = 10; constexpr float kKm = 2.5f;  // squares each way, and their side
  bool on[2 * kOut + 1][2 * kOut + 1] = {};
  const float e = m->east(s.home_lon), n = m->north(s.home_lat);
  m->each(AreaKind::LIGHT, AreaForm::POINTS, [&](const AreaShape &q) {
    for (int i = 0; i < q.n; i++) {
      const int x = lroundf((q.e(i) - e) / kKm), y = lroundf((q.no(i) - n) / kKm);
      if (abs(x) <= kOut && abs(y) <= kOut) on[y + kOut][x + kOut] = true;
    }
  });
  int count = 0;
  for (int y = -kOut; y <= kOut; y++) for (int x = -kOut; x <= kOut; x++) {
    if (!on[y + kOut][x + kOut]) continue;
    count++;
    // The nearer, the more it counts and the wider it is
    const float km = kKm * hypotf(x, y), az = fl_wrap360(atan2f(x, y) / kFlRadPerDeg), wide = std::max(6.0f, 1.3f * atan2f(1.5f, km) / kFlRadPerDeg);
    for (int k = 0; k < 36; k++) p.town[k] += std::max(0.0f, 1 - ar_apart(k * 10, az) / wide) / (1 + km * km / 49);
  }
  p.big = std::min(1.0f, std::max(0.0f, (count - 20) / 60.0f));
}
inline float ar_built(const ArPlace &p, float az) {
  const float a = fl_wrap360(az) / 10; const int k = (int) a; return p.town[k % 36] + (p.town[(k + 1) % 36] - p.town[k % 36]) * (a - k);
}

// The hills' height in pixels at a direction, and the trees on them.
inline int ar_hill(float az) {
  const float a = fl_rad(az); const uint32_t h = hash((int) (az * 1.25f), 9);
  return (int) lroundf(2.6f + 1.2f * sinf(3 * a + 1) + 0.9f * sinf(7 * a + 2)) + (h % 5 == 0 ? 2 : h % 3 == 0 ? 1 : 0);
}
// The horizon, one column of pixels at a time: how tall it is, which building
// it is in (0 to 7, for its shade; kArHill for hills), whether windows run up
// it, and whether it is a mast. Buildings thin out toward the country, and are
// tallest where a city is densest.
constexpr uint8_t kArHill = 8;
struct ArTown { uint8_t up, shade; bool panes, mast; };
inline ArTown ar_town(const ArPlace &p, int cell, float ppd, bool large) {
  const int wide = large ? 9 : 6, n = cell / wide, at = cell % wide; const uint32_t h = hash(n, 9) >> 8;
  const float built = ar_built(p, (n + 0.5f) * wide / ppd), some = (built - 0.35f) / 0.4f;
  if (some <= 0 || (h >> 16) % 8 >= some * 8) return {(uint8_t) ar_hill(cell / ppd), kArHill, false, false};
  const float c = std::min(1.0f, std::max(0.0f, (built - 0.7f) / 0.9f)), mid = 0.25f + p.big * (0.2f + 0.55f * c);
  const int low = 2 + h % 3, tall = low + (int) (mid * (3 + (h >> 4) % 7)), room = 1 + (h >> 8) % 2;  // the gap beside it
  if (at >= wide - room) return {(uint8_t) (large ? 3 : 2), 0, false, false};
  const int up = large ? tall * 8 / 5 : tall; const bool mast = tall >= 9 && at == (wide - room) / 2;
  return {(uint8_t) (up + (mast ? (large ? 5 : 3) : 0)), (uint8_t) ((h >> 12) % 8), up >= 4 && at % 2 == 1 && at < wide - room - 1, mast};
}

// The horizon's column at the left edge of the screen. Whole pixels, so the
// buildings keep their shape while the view turns.
inline int ar_left(float mid, float ppd, int mx) { return (int) floorf(mid * ppd) - mx + (int) lroundf(360 * ppd); }

// side() of flights_draw.h in whole numbers, a few times as fast: this look has
// every plane in the sky on a wide screen at once.
inline void ar_side(F1Frame &f, float cx, float cy, uint8_t kind, uint32_t rgb, float len, bool flip) {
  const uint8_t *L = kFtSideL + kind * 64 * 32, *A = kFtSideA + kind * 64 * 32; const float inv = 62 / len;
  const int rx = (int) (33 / inv) + 1, ry = (int) (17 * 1.3f / inv) + 1, st = f.stride > 0 ? f.stride : f.w;
  const int32_t du = (int32_t) (inv * 16384) * (flip ? -1 : 1), dv = (int32_t) (inv / 1.3f * 16384);  // a quarter of a pixel, in 65536ths
  for (int y = std::max(0, (int) cy - ry); y <= std::min(f.h - 1, (int) cy + ry); y++)
    for (int x = std::max(0, (int) cx - rx); x <= std::min(f.w - 1, (int) cx + rx); x++) {
      const int32_t u0 = (int32_t) (((x - cx - 0.375f) * inv * (flip ? -1 : 1) + 32) * 65536), v0 = (int32_t) (((y - cy - 0.375f) * inv / 1.3f + 16) * 65536);
      int a = 0, l = 0; int32_t v = v0;
      for (int q = 0; q < 4; q++, v += dv) {
        if ((uint32_t) v >= 32u << 16) continue;
        const int row = (v >> 16) * 64; int32_t u = u0;
        for (int c = 0; c < 4; c++, u += du) if ((uint32_t) u < 64u << 16) { const int i = row + (u >> 16); a += A[i]; l += L[i] * A[i]; }
      }
      if (a < 500) continue;
      const int lum = l / a, k = std::min(256, a * 256 / 2914);  // 2914: 4080 / 1.4, so an edge is a little fuller
      uint16_t &px = f.px[y * st + x]; const int was[3] = {px >> 8 & 0xF8, px >> 3 & 0xFC, px << 3 & 0xF8}; uint32_t out = 0;
      for (int c = 0; c < 3; c++) {
        const int t = rgb >> (16 - 8 * c) & 255, to = lum <= 128 ? t * lum / 128 : t + (255 - t) * (lum - 128) / 127;
        out = out << 8 | (uint32_t) (was[c] + (to - was[c]) * k / 256);
      }
      px = f1_565(out);
    }
}

// The horizon's columns for a frame, too much for the loop task's stack, and
// the view, carried from frame to frame. Main loop only, made once in PSRAM.
constexpr int kArWide = 256;
struct ArColumns { ArTown town[kArWide]; uint16_t glow[kArWide]; ArView view; };
inline ArColumns &ar_columns() {
  static ArColumns *c = nullptr;
  if (c == nullptr) c = new (psram_alloc(sizeof(ArColumns))) ArColumns;
  return *c;
}

inline void around_at(F1Frame &f, const FlScene &s, const ArView &v) {
  if (f.w > kArWide) return;
  const ArFit fit = ar_fit(f); const int hz = fit.hz, mx = f.w / 2, st = f.stride > 0 ? f.stride : f.w; const float ppd = f.w / fit.view;
  const float lat = s.home_lat, lon = s.home_lon;
  const bool clock = s.utc > kArClockSet && std::isfinite(lat) && std::isfinite(lon); const FlSun sun = clock ? fl_sun(lat, lon, s.utc) : FlSun{-90, 0};
  const ArLight li = ar_light(sun.up_deg);
  auto X = [&](float az) { return mx + (fl_wrap360(az - v.mid + 180) - 180) * ppd; };
  // Square root, so the planes low down still separate
  auto Y = [&](float up) { return hz - 5 - sqrtf(std::min(90.0f, std::max(0.0f, up)) / 90) * (hz - 5 - fit.top); };

  f.nt = 0;
  ArColumns &cols = ar_columns(); ArTown *const town = cols.town; uint16_t *const glow = cols.glow; int green = 0;
  const int round = lroundf(360 * ppd), left = ar_left(v.mid, ppd, mx);
  for (int x = 0; x < f.w; x++) {
    const float az = fl_wrap360(v.mid + (x - mx) / ppd), c = std::max(0.0f, cosf(fl_rad(az - sun.az_deg)));
    glow[x] = (uint16_t) (li.glow * (0.15f + 0.85f * c * c) * 256); town[x] = ar_town(v.place, (left + x) % round, ppd, f.h >= 128); green += town[x].shade == kArHill;
  }
  const uint16_t land = f1_565(mix(0x04060C, mix(0x141B28, 0x0E2A12, (float) green / f.w), li.day)), lit = f1_565(mix(0xD09440, 0x4C6486, li.day)), dim = f1_565(mix(0x0A0E1A, 0x3A4C68, li.day)), lamp = f1_565(mix(0xC82818, 0x5A2A30, li.day));
  uint16_t wall[9]; wall[kArHill] = f1_565(mix(0x05070E, 0x0E2A12, li.day)); for (int i = 0; i < 8; i++) wall[i] = f1_565(mix(0x05070E + 0x010102 * (i % 3), i % 3 == 0 ? 0x1E283A : i % 3 == 1 ? 0x26334A : 0x2E3C54, li.day));
  for (int y = 0; y < f.h; y++) {
    uint16_t *row = f.px + y * st;
    if (y > hz) { std::fill(row, row + f.w, f.h >= 128 ? land : (uint16_t) 0); continue; }
    const float k = (float) y / hz;
    const int r = 4 + 14 * k + li.day * (6 + 42 * k), g = 7 + 20 * k + li.day * (28 + 66 * k), b = 26 + 44 * k + li.day * (66 + 46 * k);
    const int gr = (int) (190 * k * k * k), gg = gr * 62 / 190, gb = gr * 34 / 190; const uint16_t plain = f1_565(r << 16 | g << 8 | b);
    for (int x = 0; x < f.w; x++) {
      const int w = glow[x];
      if (y > hz - town[x].up) {
        const ArTown &t = town[x]; const int up = hz - y;
        if (t.mast && up == t.up - 1) row[x] = lamp;
        else if (t.panes && !t.mast && up % 2 == 1 && up < t.up - 1) row[x] = hash((left + x) % round, up) >> 8 & 1 ? lit : dim;
        else row[x] = wall[t.shade];
      }
      else if (w * gr < 256) row[x] = plain;
      else row[x] = f1_565((uint32_t) std::min(255, r + (gr * w >> 8)) << 16 | (uint32_t) std::min(255, g + (gg * w >> 8)) << 8 | (uint32_t) std::max(0, b - (gb * w >> 8)));
    }
  }
  auto sky_px = [&](int x, int y, uint32_t rgb, float k) { if (x >= 0 && x < f.w && y >= 0 && y <= hz - town[x].up) blend(f, x, y, rgb, k); };
  if (clock && li.stars > 0) {
    const double days = s.utc / 86400.0 - 10957.5;  // since noon, January 1, 2000
    const float lst = (float) fmod(280.46062 + 360.98564737 * days + lon, 360.0), sl = sinf(fl_rad(lat)), cl = cosf(fl_rad(lat));
    for (const ArStar &a : kArStars) {
      const float d = fl_rad(a.dec / 100.0f), h = fl_rad(lst - a.ra * (360.0f / 65536)), sd = sinf(d), cd = cosf(d), ch = cosf(h);
      const float up = sd * sl + cd * cl * ch; if (up < 0.02f) continue;
      const int x = lroundf(X(atan2f(-cd * sinf(h), sd * cl - cd * sl * ch) / kFlRadPerDeg)); if (x < 0 || x >= f.w) continue;
      const int y = lroundf(hz - 5 - sqrtf(asinf(std::min(1.0f, up)) / 1.5708f) * (hz - 6));
      const float k = std::max(0.3f, 1 - a.mag / 60.0f) * li.stars * std::min(1.0f, up * 5);
      sky_px(x, y, 0xF0F4FF, k);
      if (a.mag < 20) for (int q = 0; q < 4; q++) sky_px(x + (q == 0) - (q == 1), y + (q == 2) - (q == 3), 0xC8D8FF, k * 0.28f);
    }
  }
  if (clock && sun.up_deg > -2) {
    const float sx = X(sun.az_deg), sy = Y(sun.up_deg) + (sun.up_deg < 0 ? -sun.up_deg * 2 : 0), R = 3.2f * fit.grow;
    for (int y = (int) (sy - R * 3); y <= sy + R * 3; y++) for (int x = (int) (sx - R * 3); x <= sx + R * 3; x++) {
      const float d = hypotf(x - sx, y - sy); if (d > R * 3) continue;
      const float halo = 1 - d / (R * 3); sky_px(x, y, d <= R ? 0xFFF0B0 : 0xFFC860, d <= R ? 1 : halo * halo * 0.7f);
    }
  }
  for (int b = 0; b < 360; b += 15) if (b % 90) for (int y = hz + 2; y <= hz + (b % 45 ? 2 : 4); y++) f1_px(f, lroundf(X(b)), y, 0x5A6478);

  // The planes, the far ones first and the card's last
  const Sky &sky = *s.sky; int best = s.card; float close = 1e9f;
  auto off = [&](int i) { return ar_apart(sky.p[i].brg_deg, v.mid) - (i == s.card ? 12 : 0); };
  for (int i = 0; i < sky.n; i++) if (off(i) < close) close = off(i), best = i;
  for (int i = sky.n - 1; i >= -1; i--) {
    const int k = i < 0 ? s.card : i; if (i == s.card) continue;
    const Plane &p = sky.p[k]; const uint8_t kd = kind_of(p); const float x = X(p.brg_deg), y = Y(plane_elev_deg(p));
    const float gone = std::min(1.0f, p.dist_km / std::max(1.0f, s.radius_km));
    const float len = (k == s.card ? 29 : 21 - 7 * gone) * fit.grow * (kd == AIRLINER ? 1.0f : 0.85f);
    if (x < -len || x > f.w + len) continue;
    const float sd = !std::isfinite(p.track) || sinf(fl_rad(p.track - p.brg_deg)) >= 0 ? 1 : -1;
    for (int q = 1; q < 12; q++) blend(f, lroundf(x - sd * (q + len / 2)), lroundf(y), 0xFFFFFF, 0.30f * (1 - q / 12.0f));
    ar_side(f, x, y, kd, rgb_of(s, k), len, sd < 0);
    if (kd == HELI) rotor(f, x + sd * len * 0.18f, y - len * 0.17f, len * 0.42f, 0.4f, s.ms);
    if (s.ms % 1100 < 90) blend(f, lroundf(x), lroundf(y) + 1, 0xFFFFFF, 1);
  }
  static const char *const kPt[4] = {"N", "E", "S", "W"};
  for (int i = 0; i < 4; i++) { const int x = lroundf(X(i * 90.0f)) - 2; if (x > -5 && x < f.w) f1_text(f, x, hz + 1, kPt[i], 0x78BEFF); }

  // Names in the sky: the plane the words are about, and others with room
  if (f.w >= 128) {
    int box[4][3], n = 0; const int most = f.w / 64;
    const int over = f.h < 128 ? (s.quiet ? 8 : 0) : s.quiet ? 22 : 13;  // below the words at the top
    uint16_t done = 0;
    for (int t = 0; t < sky.n && n < most; t++) {
      int i = t == 0 ? best : -1; float d = 1e9f;
      if (i < 0) for (int q = 0; q < sky.n; q++) if (!(done >> q & 1) && off(q) < d) d = off(q), i = q;
      done |= 1 << i;
      const Plane &p = sky.p[i]; const float x = X(p.brg_deg), y = Y(plane_elev_deg(p)); if (x < 4 || x > f.w - 4) continue;
      const char *w = plane_label(p); const int ww = f1_text_w(w, F1Font::F8), up = (int) ((i == s.card ? 16 : 13) * fit.grow);
      const int tx = std::min(f.w - 1 - ww, std::max(1, (int) lroundf(x) - ww / 2)), ty = y - up >= over ? lroundf(y) - up : lroundf(y) + (int) (6 * fit.grow);
      bool room = true; for (int q = 0; q < n; q++) room = room && (tx > box[q][0] + box[q][1] + 3 || box[q][0] > tx + ww + 3 || abs(ty - box[q][2]) > 8);
      if (t > 0) for (int q = 0; q < sky.n; q++) {  // nor over another plane
        const float cx = X(sky.p[q].brg_deg), cy = Y(plane_elev_deg(sky.p[q])), half = (q == s.card ? 15 : 9) * fit.grow;
        if (q != i) room = room && (tx > cx + half || tx + ww < cx - half || ty > cy + half / 3 || ty + 8 < cy - half / 2);
      }
      if (!room) continue;
      f1_text(f, tx, ty, w, name_rgb(s, i)); box[n][0] = tx, box[n][1] = ww, box[n++][2] = ty;
    }
  }

  // The words: where to look for it, even while the view is elsewhere
  const Plane &p = sky.p[best]; const int up = lroundf(std::max(0.0f, plane_elev_deg(p))); char t[32], alt[32], rt[16] = "";
  const char *w8 = compass8(p.brg_deg);
  if (p.ground) snprintf(t, sizeof t, "On the ground, %s", w8);
  else if (up >= 70) strcpy(t, "Look straight up");
  else snprintf(t, sizeof t, f.w < 128 ? "Look %s, %d\xC2\xB0" : "Look %s, %d\xC2\xB0 up", w8, up);
  if (s.quiet) {  // nothing within the owner's distance: how far off this one is matters more than its height
    dist_text(alt, sizeof alt, p.dist_km, s.metric);
    snprintf(rt, sizeof rt, "%s", s.radius);
    char q[26]; snprintf(q, sizeof q, f.w < 128 ? "Quiet sky" : "Quiet sky, out %s", rt); f1_text(f, 1, f.h >= 128 ? 13 : 0, q, f.h >= 128 ? kFlLight : kFlGrey);
    rt[0] = 0;
  } else alt_text(alt, sizeof alt, p, s.metric);
  if (best == s.card && s.route != nullptr) snprintf(rt, sizeof rt, "%s > %s", s.route->from, s.route->to);
  if (f.w < 128) {
    f1_text(f, 1, 46, plane_label(p), name_rgb(s, best)); vr(f, 56, 48, p);
    if (p.ground) snprintf(t, sizeof t, "On ground %s", w8); else if (up >= 70) strcpy(t, "Straight up");
    const bool look = s.look_ms / 3000 % 2 == 0; f1_text(f, 1, 55, look ? t : alt, look ? kFlCyan : kFlWhite);
    return;
  }
  flr_tight(alt);
  if (f.h >= 128) {
    f1_text(f, 1, 0, plane_label(p), name_rgb(s, best), F1Font::F12);
    f1_text(f, 128, 0, rt[0] ? rt : p.type, kFlWhite, F1Font::F12, F1Align::RIGHT);
  } else if (f.w >= 192) {
    f1_text(f, 84, 56, rt[0] ? rt : p.type, kFlLight);
    if (f.w >= 256 && rt[0]) f1_text(f, 140, 56, p.type, kFlGrey);
  }
  const int y = f.h - 8; f1_text(f, 1, y, t, kFlCyan);
  f1_text(f, f.w, y, alt, kFlWhite, F1Font::F8, F1Align::RIGHT); if (!s.quiet) vr(f, f.w - f1_text_w(alt, F1Font::F8) - 9, y + 2, p);
}

inline void around(F1Frame &f, const FlScene &s) {
  ArView &v = ar_columns().view;  // the turn's speed depends on the planes
  ar_turn(v, s, s.look_ms);
  ar_look_round(v.place, s);
  around_at(f, s, v);
}

}  // namespace flt
}  // namespace espn
