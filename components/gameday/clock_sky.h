// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Clock's Ballpark sky look: the time over a stadium, under a sky that
// follows the day. The sun crosses from sunrise to sunset, the sky turns at
// both ends, the stars come out and the lights come on.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "clock_ink.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// How far through the day the sky is: 0 the middle of the night, 1 full day,
// in between at sunrise and sunset, when `low` (the warm light near the
// ground) is up too.
inline void clk_sky_light(const ClkNow &t, float &day, float &low) {
  const float m = (float) (t.hour * 60 + t.minute) + (float) t.second / 60.0f;
  const float up = m - (float) t.sunrise, down = (float) t.sunset - m;
  const float in = up < down ? up : down;  // minutes inside the day, under 0 at night
  day = clk_clamp((in + 35) / 80, 0, 1);
  day = day * day * (3 - 2 * day);
  low = clk_clamp(1 - fabsf(in - 2) / 55, 0, 1);
  low = low * low * (3 - 2 * low);
}

struct ClkSkyLay {
  int ground;    // the stadium's top edge in the middle
  int dw, dh;    // a digit's box
  int x0, y0;
  int colon;
  float r;
};
inline ClkSkyLay clk_sky_lay(const ClkFrame &f) {
  if (f.w < 128)
    return {47, 14, 27, 1, 5, 6, 1.4f};
  if (f.h >= 128)
    return {94, 28, 54, 2, 5, 12, 2.9f};
  if (f.w < 192)
    return {46, 24, 36, 10, 3, 12, 2.4f};
  if (f.w < 256)
    return {46, 26, 38, 37, 3, 14, 2.5f};
  return {46, 28, 38, 65, 3, 16, 2.6f};
}

// The stadium's roof line at column x: high at the sides, open in the middle
inline int clk_sky_roof(const ClkFrame &f, const ClkSkyLay &l, int x) {
  const float u = ((float) x + 0.5f) / (float) f.w * 2 - 1;
  const float rise = (float) (f.h >= 128 ? 9 : 5) * u * u;
  return l.ground - (int) (rise + 0.5f);
}

inline float clk_hash(int x, int y) {
  uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (float) ((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}

inline void clk_sky_back(ClkFrame &f, const ClkSkyLay &l, const ClkNow &t) {
  float day, low;
  clk_sky_light(t, day, low);
  const float s = f.h >= 128 ? 2 : 1;
  // The sky, dark blue to day blue, warm near the ground at both ends
  const uint32_t top = clk_mix_rgb(0x01030E, 0x0E4C9C, day), bottom = clk_mix_rgb(0x060C26, 0x4E9AD0, day);
  // Gray under a cover of cloud, darker with rain in it
  const bool rain = t.wx && (t.icon == kClkWxRain || t.icon == kClkWxStorm), snow = t.wx && t.icon == kClkWxSnow;
  const bool cover = rain || snow || (t.wx && (t.icon == kClkWxCloud || t.icon == kClkWxFog));
  if (cover)
    low *= 0.25f;
  for (int y = 0; y < f.h; y++) {
    const float v = clk_clamp((float) y / (float) l.ground, 0, 1);
    uint32_t c = clk_mix_rgb(top, bottom, v);
    if (cover) {
      const float g = clk_mix(14, rain ? 74 : 118, day) * (0.75f + 0.45f * v);
      c = clk_mix_rgb(c, clk_rgb(g * 0.88f, g * 0.96f, g * 1.12f), 0.88f);
    }
    c = clk_mix_rgb(c, 0x7A2A6A, low * 0.75f * clk_clamp(1 - fabsf(v - 0.45f) / 0.45f, 0, 1));
    c = clk_mix_rgb(c, 0xF07020, low * 0.9f * clk_clamp((v - 0.45f) / 0.55f, 0, 1));
    for (int x = 0; x < f.w; x++)
      clk_px(f, x, y, c);
  }
  // Stars
  if (day < 0.6f && !cover)
    for (int y = 0; y < l.ground - 4; y++)
      for (int x = 0; x < f.w; x++) {
        const float h = clk_hash(x, y);
        if (h > 0.988f)
          clk_over(f, x, y, 0xE8EEFF, (1 - day / 0.6f) * (0.25f + 60 * (h - 0.988f)));
      }
  // The sun from the left at sunrise to the right at sunset, the moon the
  // same way through the night
  const int m = t.hour * 60 + t.minute, len = t.sunset - t.sunrise;
  const bool sun = m >= t.sunrise - 12 && m <= t.sunset + 12;
  const float at = sun ? (float) (m - t.sunrise) / (float) len
                       : (float) ((m - t.sunset + 1440) % 1440) / (float) (1440 - len);
  const float cx = (0.06f + 0.88f * at) * (float) f.w, arc = sinf(clk_clamp(at, 0, 1) * 3.14159265f);
  const float cy = (float) l.ground - 2 * s - ((float) l.ground - 9 * s) * arc, r = (sun ? 5.0f : 4.0f) * s;
  if (cover) {
    // Neither shows through
  } else if (sun) {
    const uint32_t c = clk_mix_rgb(0xFFE27A, 0xFF8A2A, low);
    for (int y = 0; y < l.ground + 2; y++)
      for (int x = 0; x < f.w; x++) {
        const float dx = (float) x - cx, dy = (float) y - cy, d = sqrtf(dx * dx + dy * dy);
        clk_over(f, x, y, c, 0.55f * expf(-(d > r ? d - r : 0) / (5 * s)));
      }
    clk_disc(f, cx, cy, r, clk_mix_rgb(0xFFF6C8, 0xFFB850, low));
  } else {
    clk_disc(f, cx, cy, r + 3 * s, 0x8090C0, 0.14f);
    clk_disc(f, cx, cy, r, 0xE6E4D4);
    clk_disc(f, cx - 1.4f * s, cy - 1.0f * s, 0.9f * s, 0xB4B2A8);
    clk_disc(f, cx + 1.3f * s, cy + 1.2f * s, 1.1f * s, 0xBAB8AE);
  }
  // Clouds: heaps of round puffs, a shade darker underneath
  if (cover || (t.wx && (t.icon == kClkWxPart || t.icon == kClkWxPartNight))) {
    const int n = cover ? f.w / (int) (18 * s) + 2 : f.w / (int) (44 * s) + 1;
    const uint32_t lit = clk_mix_rgb(0x20283C, rain ? 0x7C8696 : 0xE4EAF2, day), under = clk_mix_rgb(0x141A2A, rain ? 0x505A6C : 0xA4B0C4, day);
    for (int pass = 0; pass < 2; pass++)
      for (int i = 0; i < n; i++) {
        const float x = ((float) i + clk_hash(i, 5)) * (float) f.w / (float) n;
        const float y = (cover ? 2 + 7 * clk_hash(i, 9) : (0.45f + 0.25f * clk_hash(i, 9)) * (float) l.ground / s) * s;
        for (int j = -2; j <= 2; j++)
          clk_disc(f, x + (float) j * 4.2f * s, y + (float) (j * j) * 0.8f * s + (pass == 0 ? 1.4f * s : 0),
                   (5.0f - 0.8f * (float) (j < 0 ? -j : j)) * s, pass == 0 ? under : lit, 0.92f);
      }
  }
}

// Rain, snow or a storm falling
inline bool clk_sky_falls(const ClkNow &t) { return t.wx && (t.icon == kClkWxRain || t.icon == kClkWxSnow || t.icon == kClkWxStorm); }
constexpr uint32_t kClkFallMs = 50;  // between two frames of it

// One pixel of it, in the sky only: behind the stands, and never on the
// digits' white, so the time stays clear
inline void clk_fall_px(ClkFrame &f, const ClkSkyLay &l, int x, int y, uint32_t rgb, float a) {
  if (x < 0 || y < 0 || x >= f.w || y >= clk_sky_roof(f, l, x))
    return;
  if ((f.px[y * f.stride + x] >> 11) < 28)
    clk_over(f, x, y, rgb, a);
}
// Each drop or flake has its own column, start and speed, and where it is
// comes from the clock alone, so a late frame moves it no slower.
inline void clk_sky_fall(ClkFrame &f, const ClkSkyLay &l, const ClkNow &t) {
  if (!clk_sky_falls(t))
    return;
  const int s = f.h >= 128 ? 2 : 1;
  const bool snow = t.icon == kClkWxSnow;
  const int n = f.w * f.h / (snow ? 90 : 75) / s;
  // Its sway comes round every 2.6 s
  const float sway0 = (float) (t.ms % 2600u) / 2600.0f * 6.2831853f;
  for (int i = 0; i < n; i++) {
    const float x = clk_hash(i, 21) * (float) (f.w + 12), at = clk_hash(i, 33) * (float) f.h;
    const float fall = snow ? 0.7f + 0.5f * clk_hash(i, 3) : 3.4f + 1.2f * clk_hash(i, 3);
    // How far it has fallen, in 256ths of a pixel, round and round the
    // screen's height: whole numbers, so it runs on for as long as millis() does
    const uint32_t speed = (uint32_t) (fall * (float) s * 256), span = (uint32_t) f.h * 256;
    const uint32_t fell = (uint32_t) ((uint64_t) t.ms * speed / kClkFallMs % span);
    const float to = at + (float) fell / 256.0f, y = to >= (float) f.h ? to - (float) f.h : to;
    if (snow) {
      const float sway = 1.6f * (float) s * sinf(sway0 + (float) i);
      for (int j = 0; j < s * s; j++)
        clk_fall_px(f, l, (int) (x + sway) + j % s, (int) y + j / s, 0xF4F8FF, 1);
    } else {
      for (int j = 0; j < 4 * s; j++)
        clk_fall_px(f, l, (int) (x - 0.35f * (float) j), (int) y + j, 0x9CC8FF, 0.25f + 0.45f * (float) j / (float) (4 * s));
    }
  }
}

// The stadium in front: its stands, its two light towers, and at night the
// light they throw
inline void clk_sky_park(ClkFrame &f, const ClkSkyLay &l, const ClkNow &t) {
  float day, low;
  clk_sky_light(t, day, low);
  const float s = f.h >= 128 ? 2 : 1, on = clk_clamp(1.4f - day * 1.8f, 0, 1);
  const int tower = f.w < 128 ? 5 : f.h >= 128 ? 12 : 10;
  const float bank = (f.w < 128 ? 3.0f : 5.0f) * s, lamp_y = (float) l.ground - (f.w < 128 ? 9.0f : f.h >= 128 ? 12.0f : 15.0f) * s;
  for (int side = 0; side < 2; side++) {
    const float cx = side == 0 ? (float) tower : (float) (f.w - 1 - tower);
    // The glow round the lamps
    if (on > 0)
      for (int y = 0; y < f.h; y++)
        for (int x = (int) (cx - 26 * s); x <= (int) (cx + 26 * s); x++) {
          const float dx = ((float) x - cx) / s, dy = ((float) y - lamp_y) / s, d = sqrtf(dx * dx * 0.55f + dy * dy);
          const float v = on * 130 * expf(-d / 5.0f);
          clk_add(f, x, y, v, v * 0.95f, v * 0.75f);
        }
    clk_line(f, cx, lamp_y, cx, (float) l.ground + 4, 0.55f * s, 0.8f * s, clk_mix_rgb(0x20242C, 0x4A5260, day));
    clk_rect(f, (int) (cx - bank) - (int) s, (int) lamp_y - 2 * (int) s, (int) (cx + bank) + (int) s,
             (int) lamp_y + 2 * (int) s, clk_mix_rgb(0x181C24, 0x3A4250, day));
    for (int row = 0; row < 2; row++)
      for (int i = 0; i * 2 * (int) s <= (int) (2 * bank); i++) {
        const int x = (int) (cx - bank) + i * 2 * (int) s, y = (int) lamp_y + (row * 2 - 1) * (int) s;
        clk_rect(f, x, y, x + (int) s - 1, y + (int) s - 1, clk_mix_rgb(0xB8C0CC, 0xFFFFF0, on));
      }
  }
  // The stands, rows of seats with a few people in them, and the grass
  const int grass = f.h - (int) (3 * s);
  for (int x = 0; x < f.w; x++) {
    const int roof = clk_sky_roof(f, l, x);
    for (int y = roof; y < f.h; y++) {
      if (y >= grass) {
        const bool stripe = (x / (int) (8 * s)) % 2 == 0;
        clk_px(f, x, y, clk_mix_rgb(stripe ? 0x0C3A14 : 0x092E10, stripe ? 0x1E8A2C : 0x187424, clk_clamp(day + on, 0, 1)));
        continue;
      }
      const int row = (y - roof) / (int) s;
      uint32_t c = row == 0 ? clk_mix_rgb(0x5A6274, 0xA8B0BC, day) : clk_mix_rgb(0x0C1220, 0x26324A, day);
      if (row > 1 && row % 2 == 0) {
        const float h = clk_hash(x / (int) s, row + 77);
        if (h > 0.62f)
          c = clk_mix_rgb(c, h > 0.9f ? 0xC04030 : h > 0.78f ? 0xC8B890 : 0x5070B0, 0.30f + 0.35f * (day > on ? day : on));
      }
      clk_px(f, x, y, c);
    }
  }
}

inline uint32_t clk_sky(ClkFrame &f, ClkKeep &k, const ClkNow &t) {
  const ClkSkyLay l = clk_sky_lay(f);
  const int key = t.day() * 1440 + t.hour * 60 + t.minute;
  if (k.fresh)
    clk_digits_make(k.digits, l.dw - 1, l.dh, l.r + 1.6f, l.r + 1.6f);
  // The forecast can land, or the time zone change, partway through a minute
  const bool falls = clk_sky_falls(t);
  if (!k.fresh && k.back_key == key && k.sunrise == t.sunrise && k.sunset == t.sunset) {
    if (!falls)
      return clk_next(false, t);
    // The picture without the rain, then the rain where it has got to
    clk_back_box(f, k, 0, 0, f.w - 1, f.h - 1);
    clk_sky_fall(f, l, t);
    return kClkFallMs;
  }
  k.back_key = key;
  k.sunrise = t.sunrise;
  k.sunset = t.sunset;
  clk_sky_back(f, l, t);
  clk_sky_park(f, l, t);
  const int h = t.hour12(), n = h >= 10 ? 4 : 3;
  const int digits[4] = {h / 10, h % 10, t.minute / 10, t.minute % 10};
  // Two passes: a dark edge that holds the digits off a bright sky, then
  // the digits
  for (int pass = 0; pass < 2; pass++) {
    int x = l.x0 + (4 - n) * l.dw / 2;
    const float r = pass == 0 ? l.r + 1.3f : l.r, a = pass == 0 ? 0.78f : 1;
    const uint32_t c = pass == 0 ? 0x040814 : 0xFFFFFF;
    for (int i = 4 - n; i < 4; i++) {
      clk_digit(f, k.digits, digits[i], x, l.y0, r, c, a);
      x += l.dw;
      if (i == 1) {
        for (const float at : {0.33f, 0.67f})
          clk_disc(f, (float) x + (float) l.colon / 2 - 1, (float) l.y0 + (float) l.dh * at, r, c, a);
        x += l.colon;
      }
    }
  }
  // The date along the stands, as the stadium's own sign
  char s[24];
  const bool big = f.h >= 128;
  char line[32];
  clk_date(s, sizeof(s), t, f.w >= 192);
  snprintf(line, sizeof(line), t.wx ? "%s %s" : "%s  %s", s, t.ampm());
  const ClkFont font = big ? ClkFont::F12 : ClkFont::F8;
  if (f.w < 128)  // no room for the day of the week, nor for AM or PM beside the temperature
    snprintf(line, sizeof(line), t.wx ? "%s" : "%s %s", s + 4, t.ampm());
  const int tx = clk_text_w(line, font), tw = tx + (t.wx ? 4 + clk_temp_w(t.temp, font) : 0), y = l.ground + (big ? 12 : 5);
  clk_rect(f, (f.w - tw) / 2 - 2, y - 1, (f.w + tw) / 2 + 1, y + (big ? 12 : 8), 0x05070C);
  const int x0 = f.w / 2 - tw / 2;
  clk_text(f, x0, y, line, 0xFFC040, font);
  if (t.wx)
    clk_temp(f, x0 + tx + 4, y, t.temp, 0xFFC040, font);
  if (falls) {
    clk_back_save(f, k);
    clk_sky_fall(f, l, t);
    return kClkFallMs;
  }
  return clk_next(false, t);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
