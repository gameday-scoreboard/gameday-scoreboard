// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Weather page's sky look: the whole screen is the sky as it is outside,
// with the weather moving in it and a strip of ground along the bottom.
// The sun and drifting clouds by day, the moon and twinkling stars at night;
// a deck of cloud, fog banks, rain, snow or a storm with lightning for the
// rest, each by day and after dark. It draws no text: the page puts its
// labels over the sky with wx_sky_outline() round each letter, and the line
// of facts on the ground from wx_sky_ground_top() down.
//
// It draws into the F1 page's frame (racing_page.h: F1Frame), as the Flights
// page's looks do, and reads the screen size from it: 64x64, 128x64, 256x64
// or 128x128. Every pixel is drawn on every call, from the weather, day or
// night, and the time; nothing is kept between frames and nothing is
// allocated.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cmath>
#include <cstdint>

#include "racing_page.h"
#include "weather.h"

// Built for size, as flights.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// The page's text over the sky: the temperature and the words in white, feels
// like in amber, the line of facts on the ground in light grey.
constexpr uint32_t kWxsWhite = 0xFFFFFF, kWxsFeel = 0xFFBE5A, kWxsLight = 0xC8C8C8;

// Rows of ground under the sky: one line of facts on a 64 tall screen, the
// hour columns and the line on the 128x128 square.
inline int wx_sky_ground_rows(const F1Frame &f) { return f.h >= 128 ? 38 : 11; }

// The first row where the ground is dark all the way across, under the hills
// and the ground's lit top edge. Text on the ground starts here or below.
inline int wx_sky_ground_top(const F1Frame &f) { return f.h - wx_sky_ground_rows(f) + 3; }

enum class WxsKind : uint8_t { CLEAR, PART, CLOUDY, FOG, RAIN, STORM, SNOW };

struct WxsSky {
  uint8_t n;          // gradient stops, top to the horizon
  uint8_t at[4];      // where each stop is, in hundredths of the sky's height
  uint32_t c[4];      // its colour
  uint32_t outline;   // round the page's text
  uint8_t lit;        // how lit the ground is, in 255ths
  uint32_t top, low;  // the clouds' tops and undersides
};

// [kind][night]. The day skies and every outline are the mockup's (the
// Weather page's sky look, sheet 4); the night skies other than clear are
// darker, bluer versions of the day's.
constexpr WxsSky kWxsSkies[7][2] = {
    {{4, {0, 55, 85, 100}, {0x083096, 0x1E69CD, 0x5FA5E1, 0xBECDBE}, 0x041642, 255, 0, 0},
     {3, {0, 60, 100}, {0x020312, 0x060A2C, 0x161A4E}, 0x000008, 77, 0, 0}},
    {{4, {0, 55, 85, 100}, {0x083096, 0x1E69CD, 0x5FA5E1, 0xBECDBE}, 0x041642, 255, 0xFFFFFF, 0x8296B9},
     {3, {0, 60, 100}, {0x020312, 0x060A2C, 0x161A4E}, 0x000008, 77, 0x545C78, 0x222842}},
    {{3, {0, 60, 100}, {0x2C384E, 0x4A5870, 0x78828E}, 0x0A0E18, 179, 0xC4CCD8, 0x5C6880},
     {3, {0, 60, 100}, {0x0A0C16, 0x141828, 0x262A3A}, 0x000006, 64, 0x464C5C, 0x1E2230}},
    {{3, {0, 60, 100}, {0x30363E, 0x4E545A, 0x707476}, 0x0C0E12, 153, 0, 0},
     {3, {0, 60, 100}, {0x0E1014, 0x1A1C20, 0x2C2E32}, 0x020204, 64, 0, 0}},
    {{3, {0, 60, 100}, {0x10182C, 0x22304C, 0x425268}, 0x040710, 128, 0x707C94, 0x2C364E},
     {3, {0, 60, 100}, {0x040610, 0x0C1222, 0x1C2436}, 0x000006, 56, 0x343A4C, 0x141828}},
    {{3, {0, 60, 100}, {0x0E0A20, 0x221A3E, 0x46385C}, 0x04020C, 102, 0x5C527A, 0x221A3A},
     {3, {0, 60, 100}, {0x060410, 0x120C24, 0x281E3A}, 0x000006, 56, 0x362E4C, 0x120E22}},
    {{3, {0, 60, 100}, {0x1A243E, 0x344466, 0x60708E}, 0x060A18, 255, 0xACB8D0, 0x546284},
     {3, {0, 60, 100}, {0x080C1C, 0x141C34, 0x2E3854}, 0x00020A, 140, 0x5A647C, 0x283046}},
};

// Moving things, in pixels a second, and the lightning's and the sun's beat.
constexpr uint32_t kWxsCloudPx = 3, kWxsDeckPx = 2, kWxsFogPx = 5, kWxsSnowPx[2] = {8, 16},
                   kWxsRainPx[3] = {50, 58, 66};
constexpr uint32_t kWxsBeatMs = 8000;   // the sun's glow breathes, the storm flashes twice
constexpr uint32_t kWxsStarMs = 4000;   // a star's twinkle, a snowflake's sway
constexpr uint32_t kWxsFlash[2][2] = {{3000, 3400}, {3720, 4120}};  // within each beat

inline WxsKind wx_sky_kind(WxIcon icon) {
  switch (icon) {
    case WxIcon::SUN:
    case WxIcon::MOON:
      return WxsKind::CLEAR;
    case WxIcon::PART:
      return WxsKind::PART;
    case WxIcon::FOG:
      return WxsKind::FOG;
    case WxIcon::RAIN:
      return WxsKind::RAIN;
    case WxIcon::STORM:
      return WxsKind::STORM;
    case WxIcon::SNOW:
      return WxsKind::SNOW;
    default:
      return WxsKind::CLOUDY;
  }
}

inline const WxsSky &wx_sky_of(WxIcon icon, bool night) {
  return kWxsSkies[(int) wx_sky_kind(icon)][night || icon == WxIcon::MOON ? 1 : 0];
}

// The dark edge the page draws round each letter over this sky. Every one is
// 10 to 1 or better against the feels like amber (the host tests check it).
inline uint32_t wx_sky_outline(WxIcon icon, bool night) { return wx_sky_of(icon, night).outline; }

// ---- Pixels ----------------------------------------------------------------

inline uint32_t wxs_888(uint16_t c) {
  const uint32_t r = c >> 11 & 31, g = c >> 5 & 63, b = c & 31;
  return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}
inline uint32_t wxs_get(const F1Frame &f, int x, int y) {
  return wxs_888(f.px[y * (f.stride > 0 ? f.stride : f.w) + x]);
}

// Rounds half away from zero, as lroundf does, without its library call: the
// sky rounds a few times for every pixel, and on a Waveshare panel this took
// a 128x64 clear sky from 12.5 to 9.6 ms a frame.
inline int wxs_round(float x) { return (int) (x >= 0 ? x + 0.5f : x - 0.5f); }

inline uint32_t wxs_mix(uint32_t a, uint32_t b, float k) {
  k = k < 0 ? 0 : k > 1 ? 1 : k;
  uint32_t out = 0;
  for (int s = 16; s >= 0; s -= 8) {
    const float p = (float) (a >> s & 0xFF), q = (float) (b >> s & 0xFF);
    out |= (uint32_t) wxs_round(p + (q - p) * k) << s;
  }
  return out;
}

inline bool wxs_in(const F1Frame &f, int x, int y) { return f.px != nullptr && x >= 0 && y >= 0 && x < f.w && y < f.h; }

inline void wxs_blend(F1Frame &f, int x, int y, uint32_t rgb, float k) {
  if (wxs_in(f, x, y))
    f1_px(f, x, y, wxs_mix(wxs_get(f, x, y), rgb, k));
}

// A number from 0 to 1 that is the same for the same i every frame: where a
// star, a raindrop or a flake is.
inline uint32_t wxs_hash(uint32_t i) {
  i ^= i >> 16;
  i *= 0x7FEB352Du;
  i ^= i >> 15;
  i *= 0x846CA68Bu;
  i ^= i >> 16;
  return i;
}
inline float wxs_unit(uint32_t i) { return (float) (wxs_hash(i) >> 8) * (1.0f / 16777216.0f); }

// How far something moving at px a second has gone round a loop of `span`
// pixels, from 0 up to span. Whole pixels and milliseconds first, so it
// stays smooth however long the page has been up.
inline float wxs_along(uint32_t ms, uint32_t px, int span) {
  if (span <= 0 || px == 0)
    return 0;
  const uint64_t loop = (uint64_t) span * 1000u;
  return (float) ((uint64_t) ms * px % loop) / 1000.0f;
}

inline float wxs_wave(uint32_t ms, uint32_t period, float phase) {
  return sinf(6.2831853f * ((float) (ms % period) / (float) period + phase));
}

inline uint32_t wxs_ramp(const WxsSky &s, float k) {
  for (int i = 1; i < s.n; i++) {
    const float k1 = s.at[i] / 100.0f;
    if (k <= k1) {
      const float k0 = s.at[i - 1] / 100.0f;
      return wxs_mix(s.c[i - 1], s.c[i], (k - k0) / (k1 - k0));
    }
  }
  return s.c[s.n - 1];
}

// ---- What is in the sky ----------------------------------------------------

struct WxsLight {
  int x, y, r;  // the sun or the moon
  float k;      // clouds and the bolt grow with the screen
};

inline WxsLight wxs_light(const F1Frame &f) {
  if (f.h >= 128)
    return {100, 18, 14, 1.3f};
  if (f.w <= 64)
    return {50, 12, 8, 0.75f};
  return {f.w >= 256 ? 104 : 107, 15, 10, 1.0f};
}

// Blends one color at one strength over pixel after pixel. The sky is one
// color along a row, so a pixel the same as the last blended one takes its
// answer instead of the float math again.
struct WxsBlend {
  uint32_t rgb;
  float k;
  uint16_t from{0}, to{0};
  bool any{false};
  WxsBlend(uint32_t rgb, float k) : rgb(rgb), k(k) {}
  void operator()(uint16_t &px) {
    if (!this->any || px != this->from) {
      this->any = true;
      this->from = px;
      this->to = f1_565(wxs_mix(wxs_888(px), this->rgb, this->k));
    }
    px = this->to;
  }
};

// A soft light round the sun or the moon, out to r1. The same in all four
// quarters, so each distance and its strength are worked out once for the
// (up to) four pixels that far out.
inline void wxs_glow(F1Frame &f, int cx, int cy, int r0, int r1, uint32_t rgb, float strength) {
  const int stride = f.stride > 0 ? f.stride : f.w;
  for (int dy = 0; dy <= r1; dy++) {
    uint16_t *row[2] = {cy - dy >= 0 && cy - dy < f.h ? f.px + (cy - dy) * stride : nullptr,
                        dy > 0 && cy + dy >= 0 && cy + dy < f.h ? f.px + (cy + dy) * stride : nullptr};
    if (row[0] == nullptr && row[1] == nullptr)
      continue;
    for (int dx = 0; dx <= r1 && dx * dx + dy * dy <= r1 * r1; dx++) {
      const int xl = cx - dx, xr = cx + dx;
      const bool l = xl >= 0 && xl < f.w, r = dx > 0 && xr >= 0 && xr < f.w;
      if (!l && !r)
        continue;
      const float q = sqrtf((float) (dx * dx + dy * dy));
      const float d = 1.0f - (q > r0 ? q - r0 : 0) / (float) (r1 - r0);
      WxsBlend blend(rgb, strength * d * d);
      for (uint16_t *p : row) {
        if (p != nullptr && l)
          blend(p[xl]);
        if (p != nullptr && r)
          blend(p[xr]);
      }
    }
  }
}

inline void wxs_sun(F1Frame &f, const WxsLight &l) {
  static constexpr WxsSky kCore = {3, {0, 55, 100}, {0xFFFABE, 0xFFE15A, 0xFFAA14}, 0, 0, 0, 0};
  for (int y = l.y - l.r; y <= l.y + l.r; y++)
    for (int x = l.x - l.r; x <= l.x + l.r; x++) {
      const float q = sqrtf((float) ((x - l.x) * (x - l.x) + (y - l.y) * (y - l.y)));
      if (q <= l.r + 0.3f)
        f1_px(f, x, y, wxs_ramp(kCore, q / l.r));
    }
}

// A crescent: the disc less a disc up and to its right.
inline void wxs_moon(F1Frame &f, const WxsLight &l) {
  const float r = (float) l.r, bx = l.x + r * 0.55f, by = l.y - r * 0.3f;
  for (int y = l.y - l.r; y <= l.y + l.r; y++)
    for (int x = l.x - l.r; x <= l.x + l.r; x++) {
      const float d = sqrtf((float) ((x - l.x) * (x - l.x) + (y - l.y) * (y - l.y)));
      const float e = sqrtf((x - bx) * (x - bx) + (y - by) * (y - by));
      if (d <= r + 0.3f && e > r * 0.86f)
        f1_px(f, x, y, wxs_mix(0xFFFADC, 0xCDC8AA, (y - l.y + r) / (2 * r)));
    }
}

// The moon as it is tonight, r across: phase 0 is new and 0.5 full, with its
// seas and a faint dark side.
inline void wxs_phase_moon(F1Frame &f, float cx, float cy, float r, float phase) {
  static constexpr float kSeas[7][4] = {{-0.35f, -0.35f, 0.3f, 0.30f}, {0.12f, -0.42f, 0.22f, 0.26f},
                                        {0.38f, -0.18f, 0.2f, 0.24f},  {-0.45f, 0.08f, 0.28f, 0.26f},
                                        {-0.1f, 0.1f, 0.2f, 0.16f},    {0.52f, 0.1f, 0.13f, 0.2f},
                                        {-0.2f, 0.52f, 0.14f, 0.12f}};
  const float sun_x = sinf(phase * 6.2831853f), sun_z = -cosf(phase * 6.2831853f);
  for (int y = (int) (cy - r - 1); y <= cy + r + 1; y++)
    for (int x = (int) (cx - r - 1); x <= cx + r + 1; x++) {
      const float u = (x - cx) / r, v = (y - cy) / r, q = u * u + v * v, d = sqrtf(q);
      const float k = (1 - d) * r + 0.5f;
      if (k <= 0 || !wxs_in(f, x, y))
        continue;
      const float lit = (u * sun_x + (q < 1 ? sqrtf(1 - q) : 0) * sun_z) * 3.2f + 0.15f;
      uint32_t c = 0x1A1E34;
      if (lit > 0) {
        uint32_t day = wxs_mix(0xFFFBE6, 0xD6CDB0, d * 0.9f - 0.1f);
        for (const auto &s : kSeas) {
          // A square root is slow here, so only for a pixel in this one
          const float far = (u - s[0]) * (u - s[0]) + (v - s[1]) * (v - s[1]);
          if (far >= 1.5625f * s[2] * s[2])
            continue;
          const float e = sqrtf(far) / s[2];
          if (e < 1.25f)
            day = wxs_mix(day, 0x8E8A86, (e < 0.25f ? 1 : 1.25f - e) * s[3] * 3);
        }
        c = wxs_mix(c, day, lit);
      }
      wxs_blend(f, x, y, c, k);
    }
}

inline void wxs_stars(F1Frame &f, int floor, uint32_t ms) {
  const int n = f.w * f.h / 170, rows = floor - 8;
  for (int i = 0; i < n && rows > 0; i++) {
    const int x = (int) (wxs_hash(i * 3u + 1u) % (uint32_t) f.w), y = (int) (wxs_hash(i * 3u + 2u) % (uint32_t) rows);
    const float k = 0.45f + 0.4f * wxs_wave(ms, kWxsStarMs, wxs_unit(i * 3u + 3u));
    f1_px(f, x, y, wxs_mix(0x0A0C32, 0xEBF0FF, k));
  }
}

// A cloud is a few circles over a flat base, (x, y, r) in units of its width.
// x, y: the top left of its box, w wide; its base is 0.62 w down. Above
// `fade` (0 for none) it is solid and it thins out to nothing 16 rows lower,
// so a deck of them along the top has no hard underside.
// Wider than kWxsCloudMax, its right side would be cut off; the widest drawn
// is 55 (the second main cloud under a grey sky, 128x128).
constexpr int kWxsCloudMax = 61;
inline void wxs_cloud(F1Frame &f, int x, int y, int w, uint32_t top, uint32_t low, float opacity, int fade = 0) {
  static constexpr float kPuffs[5][3] = {
      {0.18f, 0.68f, 0.17f}, {0.38f, 0.46f, 0.24f}, {0.62f, 0.40f, 0.21f}, {0.82f, 0.66f, 0.17f}, {0.5f, 0.66f, 0.2f}};
  const int base = y + (int) wxs_round(w * 0.62f);
  // The cloud's shade comes in sevenths from top to low, so its colors are
  // mixed once here rather than for every pixel. On a Waveshare panel a
  // cloudy 256x64 frame took 47 ms on average with the mix in the loop.
  uint32_t shade[7];
  uint16_t shade565[7];
  for (int s = 0; s < 7; s++) {
    shade[s] = wxs_mix(top, low, s / 6.0f);
    shade565[s] = f1_565(shade[s]);
  }
  // Each column's top, then row by row: along a row the shade and the sky
  // under it repeat, so a blend is worked out again only when they change.
  constexpr int kCols = kWxsCloudMax + 3;  // it spills a column to the left and two to the right
  int16_t tops[kCols], ends[kCols];
  const int i0 = x - 1 < 0 ? 0 : x - 1, i1 = x + w + 1 >= f.w ? f.w - 1 : x + w + 1;
  int y0 = f.h;
  for (int i = i0; i <= i1 && i - i0 < kCols; i++) {
    float edge = 1e9f;
    for (const auto &p : kPuffs) {
      const float q = (i - (x + p[0] * w)) / (p[2] * w);
      if (q >= -1 && q <= 1) {
        const float t = y + p[1] * w * 0.75f - p[2] * w * sqrtf(1 - q * q);
        edge = t < edge ? t : edge;
      }
    }
    if (edge > 1e8f) {
      tops[i - i0] = INT16_MAX;
      ends[i - i0] = -1;
      continue;
    }
    const int side = (i - x) < (x + w - i) ? i - x : x + w - i;
    tops[i - i0] = (int16_t) wxs_round(edge);
    ends[i - i0] = (int16_t) (base - (side < 2 ? 2 - side : 0));  // the bottom corners are round
    y0 = tops[i - i0] < y0 ? tops[i - i0] : y0;
  }
  const int stride = f.stride > 0 ? f.stride : f.w;
  for (int j = y0 < 0 ? 0 : y0; j <= base && j < f.h; j++) {
    float a = opacity;
    if (fade > 0)
      a *= (fade - j) / 16.0f < 0 ? 0 : (fade - j) / 16.0f > 1 ? 1 : (fade - j) / 16.0f;
    if (a <= 0)
      break;  // it only thins out further down
    uint16_t *row = f.px + j * stride;
    uint16_t from = 0, to = 0;
    int last = -1;
    for (int i = i0; i <= i1 && i - i0 < kCols; i++) {
      const int e = tops[i - i0];
      if (j < e || j > ends[i - i0])
        continue;
      const float k = 0.55f * (j - e) / (w * 0.3f) + 0.45f * (j - y) / (float) (base - y) - 0.2f;
      const int s = wxs_round(k * 6), si = s < 0 ? 0 : s > 6 ? 6 : s;
      // Solid: the blend would give the shade itself, so it's written as is
      if (a >= 1) {
        row[i] = shade565[si];
        continue;
      }
      if (si != last || row[i] != from) {
        last = si;
        from = row[i];
        to = f1_565(wxs_mix(wxs_888(from), shade[si], a));
      }
      row[i] = to;
    }
  }
}

// A cloud drifting left to right across the screen and round again, from x0.
inline void wxs_drift(F1Frame &f, uint32_t ms, uint32_t px, float x0, float y, int w, uint32_t top, uint32_t low,
                      float opacity) {
  const int span = f.w + w + 10;
  float x = fmodf(x0 + w + wxs_along(ms, px, span), (float) span);
  x = x < 0 ? x + span : x;
  wxs_cloud(f, (int) wxs_round(x) - w - 2, (int) wxs_round(y), w, top, low, opacity);
}

// The ground: rolling hills behind, a lit edge, then dark to the bottom. Snow
// lies on it in the snow.
inline void wxs_ground(F1Frame &f, int rows, uint8_t lit, bool snow) {
  const float l = lit / 255.0f;
  const uint32_t hills = snow ? 0x5C7096 : 0x0A3A30, edge = snow ? 0x96AACD : 0x105C22,
                 deep = snow ? 0x0E162C : 0x031408;
  // The hills behind and the ground from 3 rows under its edge down are one
  // color each, so they're mixed once rather than for every pixel.
  const uint16_t hills565 = f1_565(wxs_mix(0x000000, hills, l)), deep565 = f1_565(wxs_mix(0x000000, deep, l));
  const int stride = f.stride > 0 ? f.stride : f.w;
  for (int x = 0; x < f.w; x++) {
    const float back = f.h - rows - 3 - 2.5f * sinf(x / 13.0f) - 1.5f * sinf(x / 5.5f + 1);
    const float front = f.h - rows + 1.2f * sinf(x / 17.0f + 2);
    for (int y = back < 0 ? 0 : (int) back; y < f.h; y++) {
      const float d = (y - front) / 3;
      uint16_t &px = f.px[y * stride + x];
      if (y < front)
        px = hills565;
      else if (d >= 1)
        px = deep565;
      else
        px = f1_565(wxs_mix(0x000000, wxs_mix(edge, deep, d), l));
    }
  }
}

inline void wxs_fog(F1Frame &f, int floor, uint32_t ms, bool night) {
  const int n = f.h >= 128 ? 22 : 12;
  const uint32_t mist = night ? 0x60646A : 0xBABEC2;
  for (int i = 0; i < n; i++) {
    const int y = 2 + i * 5, lo = f.w / 3, ln = lo + (int) (wxs_hash(i * 2u + 101u) % (uint32_t) (f.w / 2 + 10 - lo));
    const int span = f.w + ln;
    const float go = wxs_along(ms, kWxsFogPx, span), p = wxs_unit(i * 2u + 102u) * span;
    float x0 = fmodf(i % 2 ? p + go : p - go + span, (float) span);
    x0 -= ln;
    const int a = x0 < 0 ? 0 : (int) wxs_round(x0), b = (int) wxs_round(x0 + ln);
    for (int x = a; x < b && x < f.w; x++) {
      const float q = sinf(3.14159265f * (x - x0) / ln);
      for (int j = 0; j < 3; j++)
        if (y + j < floor)
          wxs_blend(f, x, y + j, mist, 0.6f * q);
    }
  }
}

inline void wxs_rain(F1Frame &f, int floor, uint32_t ms, bool night) {
  const int n = f.w * f.h / 85, span = floor + 8;
  const uint32_t drop = night ? 0x5A8CDC : 0x78B2FF;
  for (int i = 0; i < n; i++) {
    const int x = (int) (wxs_hash(i * 3u + 201u) % (uint32_t) (f.w + 12));
    const uint32_t v = kWxsRainPx[wxs_hash(i * 3u + 202u) % 3];
    const float y = fmodf(wxs_unit(i * 3u + 203u) * span + wxs_along(ms, v, span), (float) span) - 4;
    for (int j = 0; j < 4; j++) {
      const int a = (int) wxs_round(x - y * 0.12f), b = (int) wxs_round(y + j);
      if (a >= 0 && a < f.w && b > 12 && b < floor)
        wxs_blend(f, a, b, drop, 0.45f + 0.15f * j);
    }
  }
}

inline void wxs_snow(F1Frame &f, int floor, uint32_t ms, bool night) {
  const int n = f.w * f.h / 95, span = floor + 4;
  const uint32_t near = night ? 0xC8D2EB : 0xECF2FF, far = night ? 0x6E7CA0 : 0x96A6C8;
  for (int i = 0; i < n; i++) {
    const int x = (int) (wxs_hash(i * 4u + 301u) % (uint32_t) f.w);
    const int v = (int) (wxs_hash(i * 4u + 302u) % 2);
    const bool big = wxs_unit(i * 4u + 304u) < 0.25f;
    const float p = wxs_unit(i * 4u + 303u);
    const int y = (int) wxs_round(fmodf(p * span + wxs_along(ms, kWxsSnowPx[v], span), (float) span));
    const int a = ((int) wxs_round(x + 2 * wxs_wave(ms, kWxsStarMs, p)) % f.w + f.w) % f.w;
    if (y >= floor)
      continue;
    f1_px(f, a, y, v ? near : far);
    if (big && a + 1 < f.w && y + 1 < floor) {
      f1_px(f, a + 1, y, near);
      f1_px(f, a, y + 1, near);
      f1_px(f, a + 1, y + 1, near);
    }
  }
}

// A lightning bolt from (x, y), s times the size of the 10 by 18 one.
inline void wxs_bolt(F1Frame &f, int x, int y, float s) {
  static constexpr int8_t kPts[7][2] = {{5, 0}, {1, 8}, {4, 8}, {0, 17}, {9, 6}, {5, 6}, {9, 0}};
  int px[7], py[7];
  for (int i = 0; i < 7; i++) {
    px[i] = x + (int) wxs_round(kPts[i][0] * s);
    py[i] = y + (int) wxs_round(kPts[i][1] * s);
  }
  const int x1 = x + (int) wxs_round(9 * s), y1 = y + (int) wxs_round(17 * s);
  for (int j = y; j <= y1; j++)
    for (int i = x; i <= x1; i++) {
      bool in = false;  // even-odd, at the pixel's centre
      for (int a = 0, b = 6; a < 7; b = a++)
        if ((py[a] > j) != (py[b] > j) &&
            i < (float) (px[b] - px[a]) * (j - py[a]) / (float) (py[b] - py[a]) + px[a])
          in = !in;
      if (in)
        f1_px(f, i, j, 0xFFE246);
    }
  for (int a = 0, b = 6; a < 7; b = a++)
    f1_line(f, px[b], py[b], px[a], py[a], 0xFFFAC8);
}

inline bool wx_sky_flash(WxIcon icon, uint32_t ms) {
  if (icon != WxIcon::STORM)
    return false;
  const uint32_t t = ms % kWxsBeatMs;
  return (t >= kWxsFlash[0][0] && t < kWxsFlash[0][1]) || (t >= kWxsFlash[1][0] && t < kWxsFlash[1][1]);
}

// ---- The look --------------------------------------------------------------

// The sky for `icon` (wx_icon(); MOON is a clear night), by day or `night`,
// over the whole frame, `ms` after the page came up. It clears the frame's
// texts: the page adds its own after it. The moon is the same crescent every
// night, or with a `phase` from 0 the moon as it is.
inline void wx_sky(F1Frame &f, WxIcon icon, bool night, uint32_t ms, float phase = -1) {
  f.nt = 0;
  if (f.px == nullptr || f.w <= 0 || f.h <= 0)
    return;
  const WxsKind kind = wx_sky_kind(icon);
  night = night || icon == WxIcon::MOON;
  const WxsSky &s = kWxsSkies[(int) kind][night ? 1 : 0];
  const int rows = wx_sky_ground_rows(f), floor = f.h - rows;
  const bool flash = wx_sky_flash(icon, ms);
  const WxsLight l = wxs_light(f);

  const int stride = f.stride > 0 ? f.stride : f.w;
  for (int y = 0; y < f.h; y++) {
    uint32_t c = wxs_ramp(s, (float) y / (float) floor);
    if (flash)
      c = wxs_mix(c, 0xBEB4EB, 0.35f);
    const uint16_t p = f1_565(c);
    uint16_t *row = f.px + y * stride;
    for (int x = 0; x < f.w; x++)
      row[x] = p;
  }
  if (night && (kind == WxsKind::CLEAR || kind == WxsKind::PART)) {
    wxs_stars(f, floor, ms);
    wxs_glow(f, l.x, l.y, l.r, l.r * 3, 0x7882C8, 0.4f);
    if (phase >= 0)
      wxs_phase_moon(f, (float) l.x, (float) l.y, (float) l.r + (f.w <= 64 ? 0 : 1), phase);
    else
      wxs_moon(f, l);
  } else if (kind == WxsKind::CLEAR || kind == WxsKind::PART) {
    wxs_glow(f, l.x, l.y, l.r, l.r * 3, 0xFFE196, 0.75f + 0.1f * wxs_wave(ms, kWxsBeatMs, 0));
    wxs_sun(f, l);
  }
  wxs_ground(f, rows, s.lit, kind == WxsKind::SNOW);

  const float k = l.k;
  if (kind == WxsKind::PART) {
    const uint32_t far_top = night ? 0x282E50 : 0xC8DAF2, far_low = night ? 0x141832 : 0x608CC8;
    wxs_drift(f, ms, kWxsDeckPx, l.x - 53.0f, 3, (int) wxs_round(22 * k), far_top, far_low, 0.8f);
    wxs_drift(f, ms, kWxsCloudPx, l.x - 18 * k, 16 * k, (int) wxs_round(37 * k), s.top, s.low, 1.0f);
  } else if (s.top != 0) {
    // A deck of paler cloud along the top, then the two main ones where the
    // sun would be.
    const uint32_t far_top = wxs_mix(s.top, s.c[1], 0.5f), far_low = wxs_mix(s.low, s.c[1], 0.5f);
    // A deck cloud is 46 wide, so each comes round at x = -64, wholly off the
    // left edge, rather than popping in part way across it.
    const int n = f.w / 32, span = (n + 2) * 32;
    const float go = wxs_along(ms, kWxsDeckPx, span);
    for (int i = 0; i <= n + 1; i++) {
      const int x = (int) wxs_round(fmodf(i * 32 + go, (float) span)) - 64;
      wxs_cloud(f, x, -7 + 4 * (i % 2), 46, far_top, far_low, 0.85f, 24);
    }
    wxs_drift(f, ms, kWxsCloudPx, l.x - 30 * k, 3, (int) wxs_round(36 * k), s.top, s.low, 1.0f);
    wxs_drift(f, ms, kWxsCloudPx, l.x - 12 * k, 7 * k, (int) wxs_round(42 * k), s.top, s.low, 1.0f);
  }
  if (kind == WxsKind::FOG)
    wxs_fog(f, floor, ms, night);
  if (kind == WxsKind::RAIN || kind == WxsKind::STORM)
    wxs_rain(f, floor, ms, night);
  // The bolt comes down out of the main clouds, clear of the page's text: on
  // a 64x64 panel feels like runs from x 2 to 56 at row 25, so its bolt
  // stays above that.
  if (flash)
    wxs_bolt(f, l.x + 2, f.w <= 64 ? 4 : (int) wxs_round(24 * k), f.h >= 128 ? 1.4f : f.w <= 64 ? 0.9f : 1.1f);
  if (kind == WxsKind::SNOW)
    wxs_snow(f, floor, ms, night);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
