// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Weather page's big picture look: one large drawing of the weather on
// black, at the top left (top middle on the 128x128 square), with the room
// beside and under it left for the page's text and the same line of facts
// along the bottom as the sky look's. The sun with its rays turning, the moon
// among twinkling stars, the sun or the moon behind a cloud, two clouds, a
// cloud over drifting fog, rain or snow falling from a cloud, and a storm
// cloud with a bolt that flashes on the sky look's beat.
//
// It draws into the F1 page's frame (racing_page.h: F1Frame), as the sky
// look does, and reads the screen size from it: 64x64, 128x64, 256x64 or
// 128x128. Every pixel is drawn on every call, from the weather, day or
// night, and the time; nothing is kept between frames and nothing is
// allocated. It draws no text: the page puts its labels beside the picture
// and its line from wx_big_line_top() down.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#include "racing_page.h"
#include "weather.h"
#include "weather_sky.h"

// Built for size, as weather_sky.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// Where the picture goes: an s by s box from (x, y). Nothing is drawn outside
// it but the tips of the sun's rays and the moon's glow, which reach at most
// kWxbSpill pixels past its sides and top. In a box this small (the day
// ahead's 19 on 64x64), the rays' tips reach a row below it too, so text
// under a small box starts two rows down (host test test_day).
struct WxbBox {
  int x, y, s;
};
constexpr int kWxbSpill = 2;

// The line of facts: the bottom 9 rows of every size, as on the sky look
// (Spleen 5x8 from f.h - 9).
inline int wx_big_line_top(const F1Frame &f) { return f.h - 9; }

// The mockup's boxes (the Weather page's big picture look, sheets 1 and 2),
// made smaller where its picture ran into the line of facts: each ends a row
// or more above it. A 256x64 strip is a 128x64 page with the six hour
// columns on its right half, as on the sky look. The square's is 52 rather
// than the mockup's 76, so its temperature and words fit above the bottom
// 35 rows, the hour columns and the line.
inline WxbBox wx_big_box(const F1Frame &f) {
  if (f.h >= 128)
    return {38, 0, 52};
  if (f.w <= 64)
    return {0, 0, 34};
  return {1, 0, 54};
}

// Moving things: the clouds bob a pixel up and down (some clouds' sways side
// to side, as the mockup's does), the sun's rays go round
// once a minute, flakes and drops fall in pixels a second of a 64 pixel box
// (faster in a bigger one), the fog sways.
constexpr uint32_t kWxbBobMs = 6000, kWxbRayMs = 64000, kWxbSwayMs = 7000;
constexpr float kWxbRainPx = 40, kWxbSnowPx = 9;

// The clouds' tops and undersides. Some clouds is the mockup's; the rest are
// greyer, darker the worse the weather, so each reads on its own.
constexpr uint32_t kWxbPartTop = 0xFFFFFF, kWxbPartLow = 0x5C76A5;
constexpr uint32_t kWxbGreyTop = 0xD8DEE8, kWxbGreyLow = 0x5C6880;
constexpr uint32_t kWxbBackTop = 0x8C96A8, kWxbBackLow = 0x3A4256;
constexpr uint32_t kWxbRainTop = 0xA8B4C8, kWxbRainLow = 0x3C4862;
constexpr uint32_t kWxbStormTop = 0x7C7496, kWxbStormLow = 0x2A2440;
constexpr uint32_t kWxbSnowTop = 0xF0F4FF, kWxbSnowLow = 0x8494B8;
constexpr uint32_t kWxbDrop = 0x78B2FF, kWxbFlake = 0xECF2FF, kWxbMist = 0xA8ACB2;

inline int wxb_bob(uint32_t ms, int s, float phase) {
  return wxs_round((s >= 48 ? 1.2f : 0.9f) * wxs_wave(ms, kWxbBobMs, phase));
}

// The sun's rays, as the mockup draws them: 16 round it, every other one
// shorter, each from gold at the sun to dark orange at its tip.
inline void wxb_rays(F1Frame &f, float cx, float cy, float r, float length, uint32_t ms) {
  const float turn = 6.2831853f * (float) (ms % kWxbRayMs) / (float) kWxbRayMs;
  for (int i = 0; i < 16; i++) {
    const float a = 6.2831853f * i / 16 + turn, ln = i % 2 == 0 ? length : length * 0.6f;
    const float c = cosf(a), sn = sinf(a);
    const int steps = (int) ln;
    for (int k = 0; k <= steps; k++)
      f1_px(f, wxs_round(cx + c * (r + 2 + k)), wxs_round(cy + sn * (r + 2 + k)),
            wxs_mix(0xFFC828, 0x964600, (float) k / (ln > 1 ? ln : 1)));
  }
}

// The sun with its rays, centred at (cx, cy).
inline void wxb_sun(F1Frame &f, int cx, int cy, int r, float length, uint32_t ms) {
  wxb_rays(f, (float) cx, (float) cy, (float) r, length, ms);
  wxs_sun(f, {cx, cy, r, 1.0f});
}

// The moon in its soft light, centred at (cx, cy).
inline void wxb_moon(F1Frame &f, int cx, int cy, int r) {
  wxs_glow(f, cx, cy, r, r + r / 2 + 2, 0x7882C8, 0.35f);
  wxs_moon(f, {cx, cy, r, 1.0f});
}

// Stars twinkling in the box, away from the moon.
inline void wxb_stars(F1Frame &f, const WxbBox &b, int mx, int my, int mr, uint32_t ms) {
  const int n = b.s * b.s / 90 + 3;
  for (int i = 0; i < n; i++) {
    const int x = b.x + 1 + (int) (wxs_hash(i * 3u + 501u) % (uint32_t) (b.s - 2));
    const int y = b.y + 1 + (int) (wxs_hash(i * 3u + 502u) % (uint32_t) (b.s - 2));
    if ((x - mx) * (x - mx) + (y - my) * (y - my) <= (mr + 3) * (mr + 3))
      continue;
    const float k = 0.5f + 0.45f * wxs_wave(ms, kWxsStarMs, wxs_unit(i * 3u + 503u));
    f1_px(f, x, y, wxs_mix(0x101438, 0xEBF0FF, k));
  }
}

// Falling streaks or flakes under a cloud, in the box's columns from x0 to
// x1, from row top down to the box's bottom.
// Each column has two streaks half the fall apart, so a column is never
// empty for long.
inline void wxb_rain(F1Frame &f, const WxbBox &b, int x0, int x1, int top, uint32_t ms, int n) {
  const int span = b.y + b.s - top, len = b.s >= 48 ? 4 : 3;
  if (span <= len || x1 <= x0 || n <= 0)
    return;
  const uint32_t px = (uint32_t) (kWxbRainPx * b.s / 64.0f);
  for (int i = 0; i < 2 * n; i++) {
    const int col = i % n;
    const int x = x0 + (x1 - x0) * col / n + (int) (wxs_hash(col * 2u + 601u) % 2u);
    const float p = wxs_unit(col * 2u + 602u) + (i < n ? 0 : 0.5f);
    const float y = fmodf(p * span + wxs_along(ms, px, span), (float) span);
    for (int j = 0; j < len; j++) {
      const int yy = top + (int) y + j;
      if (yy < b.y + b.s)
        f1_px(f, x - ((int) y + j) / 5, yy, wxs_mix(0x000000, kWxbDrop, 0.45f + 0.55f * (j + 1) / len));
    }
  }
}

inline void wxb_snow(F1Frame &f, const WxbBox &b, int x0, int x1, int top, uint32_t ms, int n) {
  const int span = b.y + b.s - top;
  if (span <= 2 || x1 <= x0)
    return;
  const uint32_t px = (uint32_t) (kWxbSnowPx * b.s / 64.0f) + 1;
  const bool big = b.s >= 48;
  for (int i = 0; i < n; i++) {
    const float p = wxs_unit(i * 2u + 702u);
    const int x = x0 + (x1 - x0) * i / n + wxs_round(1.5f * wxs_wave(ms, kWxsStarMs, p));
    const int y = top + (int) fmodf(p * span + wxs_along(ms, px, span), (float) span);
    // A flake is a plus on a bigger picture, a dot on a small one.
    f1_px(f, x, y, kWxbFlake);
    if (big && y + 1 < b.y + b.s && y - 1 >= top) {
      f1_px(f, x - 1, y, kWxbFlake);
      f1_px(f, x + 1, y, kWxbFlake);
      f1_px(f, x, y - 1, kWxbFlake);
      f1_px(f, x, y + 1, kWxbFlake);
    }
  }
}

// Bands of fog under a cloud, swaying side to side, each faded at its ends.
inline void wxb_fog(F1Frame &f, const WxbBox &b, int top, uint32_t ms) {
  const int rows = b.s >= 48 ? 2 : 1, gap = b.s >= 48 ? 3 : 2, n = (b.y + b.s - top) / (rows + gap);
  for (int i = 0; i < n; i++) {
    const int y = top + i * (rows + gap);
    const float in = b.s * (i % 2 ? 0.16f : 0.06f), sway = b.s * 0.05f * wxs_wave(ms, kWxbSwayMs, i * 0.37f);
    const float a = b.x + in + sway, z = b.x + b.s - in * 0.6f + sway;
    for (int x = (int) a; x <= (int) z; x++) {
      const float q = (x - a) / (z - a), k = q < 0.15f ? q / 0.15f : q > 0.85f ? (1 - q) / 0.15f : 1;
      for (int j = 0; j < rows; j++)
        f1_px(f, x, y + j, wxs_mix(0x000000, kWxbMist, k < 0 ? 0 : k));
    }
  }
}

// The sky look's bolt (wxs_bolt) from (x, y), s times its 10 by 18: always
// there, gold, and white hot in a flash.
inline void wxb_bolt(F1Frame &f, int x, int y, float s, bool flash) {
  static constexpr int8_t kPts[7][2] = {{5, 0}, {1, 8}, {4, 8}, {0, 17}, {9, 6}, {5, 6}, {9, 0}};
  const uint32_t fill = flash ? 0xFFF0A0 : 0xE8A800, edge = flash ? 0xFFFFFF : 0xFFD028;
  int px[7], py[7];
  for (int i = 0; i < 7; i++) {
    px[i] = x + wxs_round(kPts[i][0] * s);
    py[i] = y + wxs_round(kPts[i][1] * s);
  }
  const int x1 = x + wxs_round(9 * s), y1 = y + wxs_round(17 * s);
  for (int j = y; j <= y1; j++)
    for (int i = x; i <= x1; i++) {
      bool in = false;  // even-odd, at the pixel's centre
      for (int a = 0, b = 6; a < 7; b = a++)
        if ((py[a] > j) != (py[b] > j) &&
            i < (float) (px[b] - px[a]) * (j - py[a]) / (float) (py[b] - py[a]) + px[a])
          in = !in;
      if (in)
        f1_px(f, i, j, fill);
    }
  for (int a = 0, b = 6; a < 7; b = a++)
    f1_line(f, px[b], py[b], px[a], py[a], edge);
}

// ---- The look --------------------------------------------------------------

// The frame black, its texts cleared.
inline void wxb_clear(F1Frame &f) {
  f.nt = 0;
  if (f.px == nullptr || f.w <= 0 || f.h <= 0)
    return;
  const int stride = f.stride > 0 ? f.stride : f.w;
  for (int y = 0; y < f.h; y++)
    memset(f.px + y * stride, 0, sizeof(uint16_t) * f.w);
}

// The picture for `icon` in the box `b`, over what the frame has, drawing
// nothing outside it but the spill (WxbBox): the big picture look's, and
// the day ahead look's small one in its corner (weather_day.h).
inline void wx_big_in(F1Frame &f, const WxbBox &b, WxIcon icon, bool night, uint32_t ms);

// The picture for `icon` (wx_icon(); MOON is a clear night), by day or
// `night`, on black over the whole frame, `ms` after the page came up. It
// clears the frame's texts: the page adds its own after it.
inline void wx_big(F1Frame &f, WxIcon icon, bool night, uint32_t ms) {
  wxb_clear(f);
  if (f.px == nullptr || f.w <= 0 || f.h <= 0)
    return;
  wx_big_in(f, wx_big_box(f), icon, night, ms);
}

inline void wx_big_in(F1Frame &f, const WxbBox &b, WxIcon icon, bool night, uint32_t ms) {
  const int s = b.s;
  night = night || icon == WxIcon::MOON;
  auto at = [&](float k) { return wxs_round(k * s); };
  // The main cloud, where the mockup has it under the sun, and the one cloud
  // of the falling weather, higher up so it has room under it.
  const int cw = at(0.86f), cx = b.x + at(0.07f);
  switch (icon) {
    case WxIcon::SUN:
    case WxIcon::MOON:
      if (night) {
        const int mx = b.x + at(0.5f), my = b.y + at(0.48f), mr = at(0.27f);
        wxb_stars(f, b, mx, my, mr, ms);
        wxb_moon(f, mx, my, mr);
      } else {
        wxb_sun(f, b.x + at(0.5f), b.y + at(0.5f), at(0.24f), s * 0.15f, ms);
      }
      return;
    case WxIcon::PART: {
      // The mockup's: the sun up and to the right, a cloud swaying over it.
      const int sx = b.x + at(0.62f), sy = b.y + at(0.36f), sr = at(0.2f);
      if (night)
        wxb_moon(f, sx, sy, at(0.22f));
      else
        wxb_sun(f, sx, sy, sr, s * 0.12f, ms);
      wxs_cloud(f, b.x + wxb_bob(ms, s, 0), b.y + at(0.36f), cw, kWxbPartTop, kWxbPartLow, 1.0f);
      return;
    }
    case WxIcon::FOG: {
      const int y = b.y + at(0.04f) + wxb_bob(ms, s, 0);
      wxs_cloud(f, cx, y, cw, kWxbGreyTop, kWxbGreyLow, 1.0f);
      wxb_fog(f, b, b.y + at(0.62f), ms);
      return;
    }
    case WxIcon::RAIN:
    case WxIcon::STORM:
    case WxIcon::SNOW: {
      const bool storm = icon == WxIcon::STORM, snow = icon == WxIcon::SNOW;
      const int y = b.y + at(0.04f) + wxb_bob(ms, s, 0), base = b.y + at(0.04f) + wxs_round(cw * 0.62f);
      const uint32_t top = storm ? kWxbStormTop : snow ? kWxbSnowTop : kWxbRainTop;
      const uint32_t low = storm ? kWxbStormLow : snow ? kWxbSnowLow : kWxbRainLow;
      if (snow) {
        wxb_snow(f, b, cx + at(0.1f), cx + cw - at(0.06f), base + 2, ms, s >= 48 ? 8 : 5);
      } else {
        // The storm's rain is lighter, so the bolt stands out.
        const int n = storm ? (s >= 48 ? 5 : 3) : (s >= 48 ? 8 : 5);
        wxb_rain(f, b, cx + at(0.12f), cx + cw - at(0.02f), base + 1, ms, n);
      }
      // In a flash the storm cloud lights up from below.
      const bool flash = wx_sky_flash(icon, ms);
      wxs_cloud(f, cx, y, cw, flash ? 0xE6E0FF : top, flash ? 0x8C82C0 : low, 1.0f);
      if (storm) {
        const float k = s / 34.0f * 0.9f;
        wxb_bolt(f, b.x + at(0.4f), base - at(0.1f), k > 2.2f ? 2.2f : k, flash);
      }
      return;
    }
    default: {
      // Cloudy, and anything that isn't an icon: a darker cloud behind and
      // up to the right, the main one bobbing the other way in front.
      wxs_cloud(f, b.x + at(0.32f), b.y + at(0.12f) - wxb_bob(ms, s, 0), at(0.64f), kWxbBackTop, kWxbBackLow, 1.0f);
      wxs_cloud(f, b.x + at(0.02f), b.y + at(0.3f) + wxb_bob(ms, s, 0), cw, kWxbGreyTop, kWxbGreyLow, 1.0f);
      return;
    }
  }
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
