// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Weather page's posters look: one reading at a time, as big as the
// panel allows, with a moving picture of it behind. The weather now is one of
// the posters on a 64x64, 128x64 or 128x128 panel, and the readings keep the
// temperature small in a corner. From 192 wide the weather now stays up on
// the left and the readings take turns in the 128x64 beside it. A reading the
// weather source hasn't given, or one not worth a turn (no UV at night), has
// no poster. What matters now (a storm coming, high UV, deep snow) goes first
// and comes back after every two others.
//
// It draws everything, text too, into the F1 page's frame (racing_page.h:
// F1Frame), since the posters slide. Nothing is allocated while drawing: the
// caller gives it the one buffer it needs (wxp_buffer_bytes), once.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "pixel_font.h"
#include "racing_page.h"
#include "weather.h"
#include "weather_sky.h"

// Built for size, as weather_sky.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr uint32_t kWxpTurnMs = 5000;   // a poster's turn
constexpr uint32_t kWxpSlideMs = 500;   // the change to the next one
constexpr uint32_t kWxpAwayMs = 2000;   // not drawn this long: the page was away, so the round starts over

// The readings, in the order they take turns.
enum class WxpKind : uint8_t { STORM, UV, GUST, RAIN, SNOW, HEAT, MOON, PRESSURE, DEW, VISIBILITY, CLOUDS };
constexpr uint8_t kWxpKinds = 11;
constexpr uint8_t kWxpNow = 255;  // the weather now, in a round

// What the posters draw. The temperatures are whole degrees as shown; the
// readings are in US units, which the pictures work in, and are turned into
// metric as they are written.
struct WxpData {
  bool metric{false};
  bool night{false};
  bool feels_known{false};
  uint8_t code{0};  // WMO weather code now
  uint8_t hour{0};  // the panel's, 0 to 23
  uint8_t storm_hour{0};
  uint16_t have{0};  // a bit for each WxpKind the source gave
  int16_t temp{0}, feels{0}, hi{0}, lo{0}, dew{0};
  float uv{0};
  float gust{0};        // mph
  float storm{0};       // percent, the chance of rain in a storm's hours: what is urgent, never shown
  float rain{0};        // inches, today
  float snow{0};        // inches an hour
  float depth{0};       // inches
  float heat{0};        // wet bulb globe temperature in the shade, C
  float moon{0};        // 0 new, 0.5 full
  float pressure{0};    // inches of mercury, at sea level
  float trend{0};       // the same, over the last 3 hours
  bool trend_known{false};
  float dew_f{0};
  float visibility{0};  // miles
  float clouds{0};      // percent
  char words[20]{};

  void set(WxpKind k) { this->have |= (uint16_t) (1u << (int) k); }
  bool has(WxpKind k) const { return (this->have >> (int) k & 1) != 0; }
};

// ---- Whose turn it is --------------------------------------------------------

// Half a step of the forecast's whole numbers (WxMore): 15 mph is kept as
// 24.1 km/h, which is 14.98 mph.
constexpr float kWxpGustStep = 0.05f / 1.609344f, kWxpRainStep = 0.005f / 25.4f, kWxpDepthStep = 0.5f / 25.4f;

// How fast it is snowing, an hour, in the unit it is written in.
inline float wxp_snow_rate(const WxpData &d) { return d.metric ? d.snow * 2.54f : d.snow; }

// Snow by the sky's code, for a source without the rate.
inline bool wxp_snows(uint8_t code) { return code / 10 == 7 || code == 85 || code == 86; }

// A reading the source gave that is worth a turn now.
inline bool wxp_worth(const WxpData &d, WxpKind k) {
  if (!d.has(k))
    return false;
  switch (k) {
    case WxpKind::UV:
      return d.uv >= 0.5f && !d.night && d.code < kWxWetCode;
    case WxpKind::RAIN:
      return d.rain >= 0.01f - kWxpRainStep && d.snow <= 0 && !wxp_snows(d.code);
    case WxpKind::SNOW:
      return d.depth > 0.2f || (d.snow > 0 && (d.depth > 0 || wxp_snow_rate(d) >= 0.05f));
    case WxpKind::HEAT:
      return d.heat >= 28;
    case WxpKind::MOON:
      return d.night;
    case WxpKind::GUST:
      return d.gust >= 15 - kWxpGustStep;
    default:
      return true;
  }
}

// One that matters now: it goes first and comes back sooner.
inline bool wxp_urgent(const WxpData &d, WxpKind k) {
  switch (k) {
    case WxpKind::STORM:
      return d.storm >= 40;
    case WxpKind::GUST:
      return d.gust >= 40 - kWxpGustStep;
    case WxpKind::UV:
      return d.uv >= 7.5f;
    case WxpKind::SNOW:
      return d.snow > 0.3f || d.depth >= 3 - kWxpDepthStep;
    case WxpKind::HEAT:
      return d.heat >= 30;
    case WxpKind::VISIBILITY:
      return d.visibility <= 0.5f;
    case WxpKind::MOON:
      return d.night;
    default:
      return false;
  }
}

constexpr uint8_t kWxpRoundMax = 1 + kWxpKinds + kWxpKinds / 2;
struct WxpRound {
  uint8_t at[kWxpRoundMax]{};  // a WxpKind, or kWxpNow
  uint8_t n{0};
};

// The round: the weather now when it takes a turn, what matters, then the
// rest with one that matters after every two.
inline WxpRound wxp_round(const WxpData &d, bool now) {
  WxpRound r;
  uint8_t urgent[kWxpKinds], rest[kWxpKinds], nu = 0, nr = 0;
  for (uint8_t k = 0; k < kWxpKinds; k++)
    if (wxp_worth(d, (WxpKind) k))
      (wxp_urgent(d, (WxpKind) k) ? urgent[nu++] : rest[nr++]) = k;
  if (now)
    r.at[r.n++] = kWxpNow;
  for (uint8_t i = 0; i < nu; i++)
    r.at[r.n++] = urgent[i];
  uint8_t again = 0;
  for (uint8_t i = 0; i < nr; i++) {
    r.at[r.n++] = rest[i];
    if (i % 2 == 1 && i + 1 < nr && nu > 0)
      r.at[r.n++] = urgent[again++ % nu];
  }
  return r;
}

// ---- Pixels ------------------------------------------------------------------

constexpr uint32_t kWxpNoEdge = 0xFF000000;

inline float wxp_cl(float x, float a = 0, float b = 1) { return x < a ? a : x > b ? b : x; }
inline float wxp_ease(float t) {
  t = wxp_cl(t);
  return t * t * (3 - 2 * t);
}

// sinf to about a thousandth, a few times faster: the pictures take a sine or
// more for every pixel.
inline float wxp_sin(float x) {
  x *= 0.15915494f;
  x -= (float) wxs_round(x);
  const float y = 8.0f * x - 16.0f * x * (x < 0 ? -x : x);
  return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}
inline float wxp_cos(float x) { return wxp_sin(x + 1.5707963f); }
inline float wxp_far(float x, float y) { return sqrtf(x * x + y * y); }

// k in 256ths. The three channels at once, since wxs_mix's floats for each
// would be most of a frame here.
inline uint32_t wxp_mix256(uint32_t a, uint32_t b, uint32_t k) {
  const uint32_t rb = ((a & 0xFF00FF) * (256 - k) + (b & 0xFF00FF) * k + 0x800080) >> 8 & 0xFF00FF;
  const uint32_t g = ((a & 0x00FF00) * (256 - k) + (b & 0x00FF00) * k + 0x008000) >> 8 & 0x00FF00;
  return rb | g;
}
inline uint32_t wxp_mix(uint32_t a, uint32_t b, float k) {
  return wxp_mix256(a, b, (uint32_t) (wxp_cl(k) * 256.0f + 0.5f));
}

inline void wxp_px(F1Frame &f, int x, int y, uint32_t rgb, float a = 1) {
  if (x < 0 || y < 0 || x >= f.w || y >= f.h || a <= 0.004f)
    return;
  uint16_t &p = f.px[y * f.stride + x];
  p = f1_565(a >= 0.996f ? rgb : wxp_mix256(wxs_888(p), rgb, (uint32_t) (a * 256.0f)));
}

inline void wxp_grad(F1Frame &f, int y0, int y1, uint32_t a, uint32_t b) {
  for (int y = y0; y <= y1; y++)
    f1_rect(f, 0, y, f.w - 1, y, wxp_mix(a, b, y1 > y0 ? (float) (y - y0) / (y1 - y0) : 0));
}

// A smooth edged disc.
inline void wxp_disc(F1Frame &f, float cx, float cy, float r, uint32_t rgb, float a = 1) {
  const int x0 = std::max(0, (int) (cx - r - 1)), x1 = std::min(f.w - 1, (int) (cx + r + 1));
  const int y0 = std::max(0, (int) (cy - r - 1)), y1 = std::min(f.h - 1, (int) (cy + r + 1));
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      wxp_px(f, x, y, rgb, a * wxp_cl(r + 0.5f - wxp_far(x - cx, y - cy)));
}

// A line w wide with round ends.
inline void wxp_seg(F1Frame &f, float x0, float y0, float x1, float y1, float w, uint32_t rgb, float a = 1) {
  const float r = w / 2, dx = x1 - x0, dy = y1 - y0, len = dx * dx + dy * dy, per = len > 0 ? 1 / len : 0;
  const int i0 = std::max(0, (int) (std::min(x0, x1) - r - 1)), i1 = std::min(f.w - 1, (int) (std::max(x0, x1) + r + 1));
  const int j0 = std::max(0, (int) (std::min(y0, y1) - r - 1)), j1 = std::min(f.h - 1, (int) (std::max(y0, y1) + r + 1));
  for (int y = j0; y <= j1; y++)
    for (int x = i0; x <= i1; x++) {
      const float t = wxp_cl(((x - x0) * dx + (y - y0) * dy) * per);
      wxp_px(f, x, y, rgb, a * wxp_cl(r + 0.5f - wxp_far(x - x0 - t * dx, y - y0 - t * dy)));
    }
}

struct WxpPoint {
  float x, y;
};
// A filled shape, four samples a pixel.
inline void wxp_poly(F1Frame &f, const WxpPoint *p, int n, uint32_t rgb, float a = 1) {
  float xa = 1e9f, xb = -1e9f, ya = 1e9f, yb = -1e9f;
  for (int i = 0; i < n; i++) {
    xa = std::min(xa, p[i].x);
    xb = std::max(xb, p[i].x);
    ya = std::min(ya, p[i].y);
    yb = std::max(yb, p[i].y);
  }
  for (int y = std::max(0, (int) ya); y <= yb && y < f.h; y++)
    for (int x = std::max(0, (int) xa - 1); x <= xb + 1 && x < f.w; x++) {
      int in = 0;
      for (int s = 0; s < 4; s++) {
        const float sx = x + (s % 2 ? 0.25f : -0.25f), sy = y + (s / 2 ? 0.25f : -0.25f);
        bool odd = false;
        for (int i = 0, j = n - 1; i < n; j = i++)
          if ((p[i].y > sy) != (p[j].y > sy) && sx < (p[j].x - p[i].x) * (sy - p[i].y) / (p[j].y - p[i].y) + p[i].x)
            odd = !odd;
        in += odd;
      }
      if (in > 0)
        wxp_px(f, x, y, rgb, a * in / 4.0f);
    }
}

// ---- Text ----------------------------------------------------------------------

// The degree sign is a ring, written "`".
constexpr char kWxpDegree = '`';

// Spleen 12x24's digits and minus sign, for a 128x128 panel's corner
// temperature: a row's 12 pixels are the low bits, the leftmost highest. Only
// rows 4 to 18 of the 24, since the rest are blank in all of them.
inline constexpr uint16_t kWxpBig[11][15] = {
    {0x1F8, 0x30C, 0x606, 0x606, 0x60E, 0x61E, 0x636, 0x666, 0x6C6, 0x786, 0x706, 0x606, 0x606, 0x30C, 0x1F8},
    {0x0E0, 0x1E0, 0x360, 0x260, 0x060, 0x060, 0x060, 0x060, 0x060, 0x060, 0x060, 0x060, 0x060, 0x060, 0x3FC},
    {0x1F8, 0x30C, 0x606, 0x006, 0x006, 0x006, 0x00C, 0x018, 0x030, 0x060, 0x0C0, 0x180, 0x300, 0x606, 0x7FE},
    {0x1F8, 0x30C, 0x606, 0x006, 0x006, 0x00C, 0x0F8, 0x00C, 0x006, 0x006, 0x006, 0x006, 0x606, 0x30C, 0x1F8},
    {0x600, 0x600, 0x600, 0x618, 0x618, 0x618, 0x618, 0x618, 0x618, 0x618, 0x7FE, 0x018, 0x018, 0x018, 0x018},
    {0x7FE, 0x606, 0x600, 0x600, 0x600, 0x600, 0x7F8, 0x00C, 0x006, 0x006, 0x006, 0x006, 0x606, 0x30C, 0x1F8},
    {0x1FC, 0x306, 0x600, 0x600, 0x600, 0x600, 0x7F8, 0x60C, 0x606, 0x606, 0x606, 0x606, 0x606, 0x30C, 0x1F8},
    {0x7FE, 0x606, 0x006, 0x006, 0x006, 0x00C, 0x018, 0x030, 0x060, 0x0C0, 0x0C0, 0x0C0, 0x0C0, 0x0C0, 0x0C0},
    {0x1F8, 0x30C, 0x606, 0x606, 0x606, 0x30C, 0x1F8, 0x30C, 0x606, 0x606, 0x606, 0x606, 0x606, 0x30C, 0x1F8},
    {0x1F8, 0x30C, 0x606, 0x606, 0x606, 0x606, 0x606, 0x306, 0x1FE, 0x006, 0x006, 0x006, 0x006, 0x60C, 0x3F8},
    {0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x3FC, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000}};

// The letters are the panel's Spleen fonts by height: 8, 12 and 16, and 24 has
// kWxpBig's alone.
inline int wxp_cell(int h) { return h == 8 ? 5 : h == 12 ? 6 : h == 16 ? 8 : 12; }
inline int wxp_text_w(const char *s, int h) { return (int) strlen(s) * wxp_cell(h); }

inline bool wxp_glyph(int h, char c, int x, int y) {
  if (c == kWxpDegree) {
    static constexpr uint8_t kRing[2][4] = {{0x40, 0xA0, 0x40, 0x00}, {0x60, 0x90, 0x90, 0x60}};
    return y >= 1 && y < 5 && (kRing[h == 8 ? 0 : 1][y - 1] << x & 0x80) != 0;
  }
  if (h == 24) {
    const int g = c == '-' ? 10 : c - '0';
    return g >= 0 && g <= 10 && y >= 4 && y < 19 && (kWxpBig[g][y - 4] << x & 0x800) != 0;
  }
  if (c < kPixelFontFirst || c > kPixelFontLast)
    return false;
  const int g = c - kPixelFontFirst;
  const uint8_t row = h == 8 ? kSpleen5x8[g][y] : h == 12 ? kSpleen6x12[g][y] : kSpleen8x16[g][y];
  return (row << x & 0x80) != 0;
}

inline void wxp_text(F1Frame &f, int x, int y, const char *s, int h, uint32_t rgb, uint32_t edge = kWxpNoEdge) {
  const int w = wxp_cell(h);
  for (int pass = edge == kWxpNoEdge ? 1 : 0; pass < 2; pass++)
    for (int i = 0; s[i] != '\0'; i++)
      for (int v = 0; v < h; v++)
        for (int u = 0; u < w; u++) {
          if (!wxp_glyph(h, s[i], u, v))
            continue;
          const int px = x + i * w + u, py = y + v;
          if (pass == 1)
            f1_px(f, px, py, rgb);
          else
            f1_rect(f, px - 1, py - 1, px + 1, py + 1, edge);
        }
}
inline void wxp_text_c(F1Frame &f, float cx, int y, const char *s, int h, uint32_t rgb, uint32_t edge = kWxpNoEdge) {
  wxp_text(f, (int) floorf(cx - (wxp_text_w(s, h) - 1) / 2.0f + 0.5f), y, s, h, rgb, edge);
}

// ---- The big numbers -------------------------------------------------------------

// Drawn from strokes, so they come at any height with smooth edges. A line is
// from (a, b) to (c, d); an arc has its center (a, b), radius c, and runs from
// d to e degrees, clockwise from 3 o'clock. In parts of the number's height.
struct WxpStroke {
  bool arc;
  float a, b, c, d, e;
};
struct WxpDigit {
  uint8_t n;
  float w;  // how wide it is
  WxpStroke s[4];
};

inline const WxpDigit *wxp_digit(char c) {
  static constexpr WxpDigit kDigits[14] = {
      {4, 0.6f, {{true, 0.3f, 0.3f, 0.3f, 180, 360}, {true, 0.3f, 0.7f, 0.3f, 0, 180},
                 {false, 0, 0.3f, 0, 0.7f, 0}, {false, 0.6f, 0.3f, 0.6f, 0.7f, 0}}},
      {2, 0.3f, {{false, 0.26f, 0, 0.26f, 1, 0}, {false, 0.26f, 0, 0.02f, 0.2f, 0}}},
      {3, 0.6f, {{true, 0.3f, 0.3f, 0.3f, 180, 398}, {false, 0.536f, 0.485f, 0.02f, 1, 0}, {false, 0.02f, 1, 0.6f, 1, 0}}},
      {2, 0.6f, {{true, 0.29f, 0.245f, 0.245f, 205, 450}, {true, 0.29f, 0.725f, 0.275f, 270, 520}}},
      {3, 0.6f, {{false, 0.42f, 0, 0, 0.7f, 0}, {false, 0, 0.7f, 0.62f, 0.7f, 0}, {false, 0.46f, 0.42f, 0.46f, 1, 0}}},
      {3, 0.6f, {{false, 0.54f, 0, 0.08f, 0, 0}, {false, 0.08f, 0, 0.05f, 0.47f, 0}, {true, 0.28f, 0.69f, 0.31f, 222, 510}}},
      {2, 0.6f, {{true, 0.3f, 0.7f, 0.3f, 0, 360}, {false, 0.03f, 0.57f, 0.4f, 0, 0}}},
      {2, 0.6f, {{false, 0, 0, 0.6f, 0, 0}, {false, 0.6f, 0, 0.2f, 1, 0}}},
      {2, 0.6f, {{true, 0.3f, 0.235f, 0.235f, 0, 360}, {true, 0.3f, 0.725f, 0.275f, 0, 360}}},
      {2, 0.6f, {{true, 0.3f, 0.3f, 0.3f, 0, 360}, {false, 0.57f, 0.43f, 0.2f, 1, 0}}},
      {1, 0.44f, {{false, 0.04f, 0.56f, 0.4f, 0.56f, 0}}},
      {1, 0.1f, {{false, 0.04f, 0.99f, 0.05f, 0.99f, 0}}},
      {3, 0.76f, {{true, 0.14f, 0.2f, 0.13f, 0, 360}, {true, 0.62f, 0.8f, 0.13f, 0, 360}, {false, 0.62f, 0.04f, 0.14f, 0.96f, 0}}},
      {1, 0.3f, {{true, 0.13f, 0.13f, 0.13f, 0, 360}}}};
  if (c >= '0' && c <= '9')
    return &kDigits[c - '0'];
  return c == '-' ? &kDigits[10] : c == '.' ? &kDigits[11] : c == '%' ? &kDigits[12] : c == kWxpDegree ? &kDigits[13] : nullptr;
}

// Strokes w wide on a number h tall, and the room between two digits.
inline float wxp_stroke_w(float h) { return h * 0.15f; }
inline float wxp_digit_gap(float h) { return wxp_stroke_w(h) + std::max(1.5f, h * 0.07f); }

inline float wxp_number_w(const char *s, float h) {
  float t = 0;
  for (int i = 0; s[i] != '\0'; i++) {
    const WxpDigit *g = wxp_digit(s[i]);
    t += (g != nullptr ? g->w : 0) * (h - wxp_stroke_w(h)) + (i > 0 ? wxp_digit_gap(h) : 0);
  }
  return t + wxp_stroke_w(h);
}

// A number as drawn: how much of each pixel its strokes cover, and its dark
// edge. Working that out takes far longer than putting it on the frame, so
// each is kept while it's up.
constexpr int kWxpInkPad = 3;  // the edge's reach past the number's box
struct WxpInk {
  char s[8]{};
  float h{0}, fy{0};
  int16_t w{0}, rows{0};
  uint32_t used{0};
  uint8_t *fill{nullptr}, *edge{nullptr};
};

struct WxpKeep {
  // Set once by wxp_begin.
  uint16_t *old{nullptr};  // the poster sliding out
  WxpInk ink[2];
  int16_t ink_w{0}, ink_h{0};
  // The turns.
  bool up{false};
  bool slid{false};        // `old` holds a poster to slide out
  uint8_t showing{kWxpNow};
  uint8_t place{0};        // where in the round
  uint8_t turns{0};
  uint32_t since{0}, last{0}, draws{0};
};

// The part of a w x h screen the turns are in: all of it, or the 128 on the
// right of a wide one.
inline int wxp_turn_w(int w) { return w >= 192 ? 128 : w; }
inline int wxp_ink_w(int w) { return wxp_turn_w(w) + 2 * kWxpInkPad; }
inline int wxp_ink_h(int h) { return (h >= 128 ? 56 : 38) + 2 * kWxpInkPad; }
inline size_t wxp_buffer_bytes(int w, int h) {
  return (size_t) wxp_turn_w(w) * h * 2 + (size_t) 4 * wxp_ink_w(w) * wxp_ink_h(h);
}
// buf: wxp_buffer_bytes(w, h) of memory, kept as long as `k`.
inline void wxp_begin(WxpKeep &k, void *buf, int w, int h) {
  k = WxpKeep{};
  k.old = (uint16_t *) buf;
  k.ink_w = (int16_t) wxp_ink_w(w);
  k.ink_h = (int16_t) wxp_ink_h(h);
  uint8_t *p = (uint8_t *) buf + (size_t) wxp_turn_w(w) * h * 2;
  for (WxpInk &i : k.ink) {
    i.fill = p;
    i.edge = p + k.ink_w * k.ink_h;
    p += 2 * k.ink_w * k.ink_h;
  }
}

// How far (x, y) is from a digit's strokes.
inline float wxp_reach(const WxpDigit &g, const float (*ends)[4], float x, float y) {
  float best = 1e9f;
  for (int i = 0; i < g.n; i++) {
    const WxpStroke &p = g.s[i];
    float d;
    if (!p.arc) {
      const float dx = p.c - p.a, dy = p.d - p.b;
      const float t = wxp_cl(((x - p.a) * dx + (y - p.b) * dy) / (dx * dx + dy * dy));
      d = wxp_far(x - p.a - t * dx, y - p.b - t * dy);
    } else {
      // Past an end when it is outside the angle between the two
      const float px = x - p.a, py = y - p.b, *e = ends[i], span = p.e - p.d;
      const bool past0 = e[0] * py - e[1] * px < 0, past1 = px * e[3] - py * e[2] < 0;
      const bool in = span >= 360 || (span <= 180 ? !past0 && !past1 : !(past0 && past1));
      if (in)
        d = fabsf(wxp_far(px, py) - p.c);
      else
        d = std::min(wxp_far(px - p.c * e[0], py - p.c * e[1]), wxp_far(px - p.c * e[2], py - p.c * e[3]));
    }
    best = std::min(best, d);
  }
  return best;
}

inline const WxpInk &wxp_ink(WxpKeep &k, const char *s, float h, float fy) {
  k.draws++;
  WxpInk *t = &k.ink[0];
  for (WxpInk &i : k.ink) {
    if (i.h == h && i.fy == fy && strcmp(i.s, s) == 0) {
      i.used = k.draws;
      return i;
    }
    if (i.used < t->used)
      t = &i;
  }
  t->used = k.draws;
  t->h = h;
  t->fy = fy;
  snprintf(t->s, sizeof(t->s), "%s", s);
  t->w = k.ink_w;
  t->rows = (int16_t) std::min((int) k.ink_h, (int) h + 2 + 2 * kWxpInkPad);
  memset(t->fill, 0, (size_t) k.ink_w * k.ink_h);
  memset(t->edge, 0, (size_t) k.ink_w * k.ink_h);
  const float w = wxp_stroke_w(h), tall = h - w, r = w / 2, y0 = kWxpInkPad + fy + r;
  float x0 = kWxpInkPad + r;
  for (const char *c = t->s; *c != '\0'; c++) {
    const WxpDigit *g = wxp_digit(*c);
    if (g == nullptr)
      continue;
    float ends[4][4];
    for (int i = 0; i < g->n; i++) {
      const float a = g->s[i].d * 0.017453293f, b = g->s[i].e * 0.017453293f;
      ends[i][0] = cosf(a);
      ends[i][1] = sinf(a);
      ends[i][2] = cosf(b);
      ends[i][3] = sinf(b);
    }
    // The degree ring's line is thinner than the digits'
    const bool ring = *c == kWxpDegree;
    const float rf = ring ? std::min(r, 1.1f + h * 0.012f) : r, re = ring ? std::min(r + 1.3f, 2.4f + h * 0.012f) : r + 1.3f;
    const int i0 = std::max(0, (int) (x0 - r - 2.3f)), i1 = std::min(t->w - 1, (int) (x0 + g->w * tall + r + 2.3f));
    for (int j = std::max(0, (int) (y0 - r - 2.3f)); j < t->rows && j <= y0 + tall + r + 2.3f; j++)
      for (int i = i0; i <= i1; i++) {
        const float d = wxp_reach(*g, ends, (i - x0) / tall, (j - y0) / tall) * tall;
        uint8_t &a = t->fill[j * t->w + i], &b = t->edge[j * t->w + i];
        a = std::max(a, (uint8_t) (wxp_cl(rf + 0.5f - d) * 255));
        b = std::max(b, (uint8_t) (wxp_cl(re + 0.5f - d) * 255));
      }
    x0 += g->w * tall + wxp_digit_gap(h);
  }
  return *t;
}

// A number h tall with its top left at (x, y), from c0 at the top to c1 at
// the foot. Where it ends.
inline float wxp_number(F1Frame &f, WxpKeep &k, int x, float y, const char *s, float h, uint32_t c0, uint32_t c1,
                        uint32_t edge) {
  const int yi = (int) y;
  const WxpInk &t = wxp_ink(k, s, h, y - yi);
  for (int j = 0; j < t.rows; j++) {
    const int py = yi + j - kWxpInkPad;
    if (py < 0 || py >= f.h)
      continue;
    const uint32_t c = wxp_mix(c0, c1, (py - y) / h);
    for (int i = 0; i < t.w; i++) {
      const int px = x + i - kWxpInkPad;
      const uint32_t e = t.edge[j * t.w + i], a = t.fill[j * t.w + i];
      if (px < 0 || px >= f.w || e == 0)
        continue;
      uint16_t &p = f.px[py * f.stride + px];
      const uint32_t under = e == 255 ? edge : wxp_mix256(wxs_888(p), edge, e);
      p = f1_565(a == 255 ? c : wxp_mix256(under, c, a));
    }
  }
  return x + wxp_number_w(s, h);
}

// ---- What moves in the pictures ----------------------------------------------------

// A poster being drawn: 128x64 is the wide one, and 64x64 and 128x128 share
// the square one, at z 1 or 2.
struct WxpArt {
  F1Frame &f;
  WxpKeep &keep;
  const WxpData &d;
  bool big, wide;
  int z;
  int corner{0};  // how wide the temperature in the corner is, 0 for none
  WxpArt(F1Frame &f, WxpKeep &keep, const WxpData &d)
      : f(f), keep(keep), d(d), big(f.h >= 128), wide(f.w >= 128 && f.h < 128), z(f.h >= 128 ? 2 : 1) {}
  // The wide poster's place or size, or the square one's.
  float at(float w, float s) const { return this->wide ? w : s * this->z; }
};

// weather_sky.h's cloud, at any width: its own stops at kWxsCloudMax.
inline void wxp_cloud(F1Frame &f, int x, int y, int w, uint32_t top, uint32_t low) {
  if (w <= kWxsCloudMax) {
    wxs_cloud(f, x, y, w, top, low, 1);
    return;
  }
  static constexpr float kPuffs[5][3] = {
      {0.18f, 0.68f, 0.17f}, {0.38f, 0.46f, 0.24f}, {0.62f, 0.40f, 0.21f}, {0.82f, 0.66f, 0.17f}, {0.5f, 0.66f, 0.2f}};
  uint16_t shade[11];
  for (int i = 0; i <= 10; i++)
    shade[i] = f1_565(wxp_mix(top, low, i / 10.0f));
  const int base = y + wxs_round(w * 0.62f);
  for (int i = std::max(0, x - 1); i <= std::min(f.w - 1, x + w + 1); i++) {
    float e = 1e9f;
    for (const auto &p : kPuffs) {
      const float q = (i - (x + p[0] * w)) / (p[2] * w);
      if (q >= -1 && q <= 1)
        e = std::min(e, y + p[1] * w * 0.75f - p[2] * w * sqrtf(1 - q * q));
    }
    if (e > 1e8f)
      continue;
    const int side = std::min(i - x, x + w - i), end = std::min(f.h - 1, base - (side < 2 ? 2 - side : 0));
    for (int j = std::max(0, wxs_round(e)); j <= end; j++) {
      const float k = 0.55f * (j - e) / (w * 0.3f) + 0.45f * (j - y) / (float) (base - y) - 0.2f;
      f.px[j * f.stride + i] = shade[(int) (wxp_cl(k) * 10 + 0.5f)];
    }
  }
}

inline void wxp_rainfall(F1Frame &f, uint32_t ms, int n, uint32_t rgb, float a, float slant, float speed, int len) {
  for (int i = 0; i < n; i++) {
    const float span = f.h + 8;
    const float y = fmodf(wxs_unit(i * 3 + 11) * span + ms * speed * (0.8f + 0.4f * wxs_unit(i * 3 + 12)) / 1000, span) - 6;
    const float x = wxs_unit(i * 3 + 13) * (f.w + 14) - y * slant;
    for (int j = 0; j < len; j++)
      wxp_px(f, (int) (x - j * slant), (int) y + j, rgb, a * (0.4f + 0.8f * j / len));
  }
}

inline void wxp_snowfall(F1Frame &f, uint32_t ms, int n, float wind) {
  for (int i = 0; i < n; i++) {
    const bool near = wxs_unit(i * 5 + 3) < 0.3f;
    const float y = fmodf(wxs_unit(i * 5 + 1) * (f.h + 4) + ms * (near ? 17 : 9) / 1000.0f, f.h + 4) - 2;
    const float x = fmodf(wxs_unit(i * 5 + 2) * f.w + ms * wind / 1000 * (near ? 1 : 0.6f) +
                              2 * wxp_sin(6.2831853f * ((ms % 4000) / 4000.0f + wxs_unit(i * 5 + 4))) + 10 * f.w,
                          f.w);
    wxp_px(f, (int) x, (int) y, near ? 0xF4F8FF : 0x8FA2C6);
    if (near) {
      wxp_px(f, (int) x + 1, (int) y, 0xF4F8FF, 0.7f);
      wxp_px(f, (int) x, (int) y + 1, 0xF4F8FF, 0.7f);
    }
  }
}

inline void wxp_stars(F1Frame &f, uint32_t ms, int n, uint32_t bg) {
  for (int i = 0; i < n; i++) {
    const float k = 0.4f + 0.4f * wxp_sin(6.2831853f * ((ms % kWxsStarMs) / (float) kWxsStarMs + wxs_unit(i * 3 + 3)));
    f1_px(f, (int) (wxs_unit(i * 3 + 1) * f.w), (int) (wxs_unit(i * 3 + 2) * f.h), wxp_mix(bg, 0xEBF0FF, k));
  }
}

inline void wxp_drop(F1Frame &f, float cx, float cy, float r, uint32_t rgb, uint32_t shine) {
  const WxpPoint p[3] = {{cx, cy - r * 2.1f}, {cx + r * 0.86f, cy - r * 0.5f}, {cx - r * 0.86f, cy - r * 0.5f}};
  wxp_poly(f, p, 3, rgb);
  wxp_disc(f, cx, cy, r, rgb);
  if (r >= 2)
    wxp_disc(f, cx - r * 0.35f, cy - r * 0.1f, r * 0.28f, shine);
}

inline void wxp_bolt(F1Frame &f, float x, float y, float s, uint32_t rgb, uint32_t edge) {
  static constexpr WxpPoint kBolt[7] = {{5, 0}, {1, 8.5f}, {4.2f, 8.5f}, {1, 17}, {9, 6}, {5.5f, 6}, {9, 0}};
  WxpPoint p[7];
  for (int i = 0; i < 7; i++)
    p[i] = {x + kBolt[i].x * s, y + kBolt[i].y * s};
  wxp_poly(f, p, 7, rgb);
  for (int i = 0, j = 6; i < 7 && s > 0.8f; j = i++)
    wxp_seg(f, p[j].x, p[j].y, p[i].x, p[i].y, 0.6f, edge, 0.8f);
}

inline uint32_t wxp_uv_rgb(float uv) {
  static constexpr uint32_t kUv[12] = {0x2FCB4E, 0x7BD63A, 0xC8DC28, 0xFFD21E, 0xFFB414, 0xFF9610,
                                       0xFF7410, 0xFF5214, 0xF53020, 0xE81E3C, 0xC828B4, 0x9A3CFF};
  const float k = wxp_cl(uv, 0, 11);
  const int i = (int) k;
  return i >= 11 ? kUv[11] : wxp_mix(kUv[i], kUv[i + 1], k - i);
}

// ---- What a poster says --------------------------------------------------------------

inline const char *wxp_uv_word(float uv) {
  const int v = wxs_round(uv);
  return v < 3 ? "LOW" : v < 6 ? "MEDIUM" : v < 8 ? "HIGH" : v < 11 ? "V HIGH" : "EXTREME";
}
inline const char *wxp_dew_word(float f) {
  return f < 55 ? "DRY" : f < 60 ? "PLEASANT" : f < 65 ? "STICKY" : f < 70 ? "MUGGY" : "OPPRESSIVE";
}
// Tomorrow.io's steps for heat stress, 0 none to 5 extreme.
inline int wxp_heat_level(float wbgt) {
  return wbgt < 22 ? 0 : wbgt < 25 ? 1 : wbgt < 28 ? 2 : wbgt < 30 ? 3 : wbgt < 32 ? 4 : 5;
}
inline const char *wxp_heat_word(float wbgt) {
  static const char *const kWords[6] = {"NONE", "MILD", "MODERATE", "HIGH", "VERY HIGH", "EXTREME"};
  return kWords[wxp_heat_level(wbgt)];
}
inline const char *wxp_moon_word(float p) {
  return p < 0.03f || p > 0.97f ? "NEW MOON"
         : p < 0.22f            ? "CRESCENT"
         : p < 0.28f            ? "HALF MOON"
         : p < 0.47f            ? "WAXING"
         : p < 0.53f            ? "FULL MOON"
         : p < 0.72f            ? "WANING"
         : p < 0.78f            ? "HALF MOON"
                                : "CRESCENT";
}
inline float wxp_moon_lit(float p) { return (1 - cosf(6.2831853f * p)) / 2; }
constexpr float kWxpSteady = 0.03f;  // inches of mercury in 3 hours
inline const char *wxp_trend_word(const WxpData &d) {
  return !d.trend_known ? "" : d.trend < -kWxpSteady ? "FALLING" : d.trend > kWxpSteady ? "RISING" : "STEADY";
}

// A poster's number, its unit after it, the two words under it and its color.
struct WxpSay {
  char num[8]{};
  const char *unit{""};
  char name[14]{}, word[14]{};
  uint32_t rgb{0xFFFFFF};
};

inline WxpSay wxp_say(const WxpData &d, WxpKind k, bool wide) {
  WxpSay s;
  const bool m = d.metric;
  const char *name = "", *word = "";
  auto num = [&s](const char *fmt, float v) { snprintf(s.num, sizeof(s.num), fmt, (double) v); };
  switch (k) {
    case WxpKind::UV:
      num("%.0f", wxs_round(d.uv));  // the word's rounding
      name = "UV";
      word = wxp_uv_word(d.uv);
      s.rgb = wxp_uv_rgb(d.uv);
      break;
    case WxpKind::GUST:
      num("%.0f", m ? d.gust * 1.609344f : d.gust);
      s.unit = m ? "KM/H" : "MPH";
      name = "GUSTS";
      s.rgb = 0x4FE3C8;
      break;
    case WxpKind::STORM:
      // When, and no percent: no source gives the chance of a storm itself
      snprintf(s.num, sizeof(s.num), "%d", d.storm_hour % 12 == 0 ? 12 : d.storm_hour % 12);
      s.unit = d.storm_hour < 12 ? "AM" : "PM";
      name = "STORMS";
      word = d.storm_hour == d.hour ? "NOW" : "";
      s.rgb = 0xFFD63A;
      break;
    case WxpKind::RAIN: {
      const float mm = d.rain * 25.4f;
      num(!m ? "%.2f" : mm < 9.95f ? "%.1f" : "%.0f", m ? mm : d.rain);
      name = m ? "MM" : "INCHES";
      word = "TODAY";
      s.rgb = 0x5AAEFF;
      break;
    }
    case WxpKind::SNOW: {
      const float deep = m ? d.depth * 2.54f : d.depth;
      // A dusting is 0.1, not 0
      num(deep > 0 && deep < 0.95f ? "%.1f" : "%.0f", deep > 0 ? std::max(deep, 0.1f) : 0);
      name = wide ? "DEEP" : m ? "CM DEEP" : "INCHES";
      s.unit = !wide ? "" : m ? "CM" : "IN";
      if (wxp_snow_rate(d) >= 0.05f)
        snprintf(s.word, sizeof(s.word), "%.1f/HOUR", (double) wxp_snow_rate(d));
      s.rgb = 0xDCEBFF;
      break;
    }
    case WxpKind::HEAT:
      snprintf(s.num, sizeof(s.num), "%d`", d.feels);
      name = wxp_heat_word(d.heat);
      word = "HEAT";
      s.rgb = wxp_heat_level(d.heat) >= 4 ? 0xFF4A2A : 0xFF8A28;
      break;
    case WxpKind::DEW:
      snprintf(s.num, sizeof(s.num), "%d`", d.dew);
      name = "DEW POINT";
      word = wxp_dew_word(d.dew_f);
      s.rgb = 0x5CE6A0;
      break;
    case WxpKind::VISIBILITY: {
      const float v = m ? d.visibility * 1.609344f : d.visibility;
      num(v < 1 ? "%.1f" : "%.0f", v);
      s.unit = m ? "KM" : "MI";
      name = "VISIBILITY";
      s.rgb = 0xB8A8FF;
      break;
    }
    case WxpKind::CLOUDS:
      num("%.0f%%", d.clouds);
      name = wide ? "CLOUD COVER" : "CLOUDS";
      s.rgb = 0xC8D6EA;
      break;
    case WxpKind::PRESSURE:
      num(m ? "%.0f" : "%.2f", m ? d.pressure * 33.8639f : d.pressure);
      name = wxp_trend_word(d);
      if (wide) {  // an arrow says the other two
        word = name[0] == 'S' ? name : "";
        name = "PRESSURE";
      }
      s.rgb = 0xFFB45A;
      break;
    case WxpKind::MOON:
      num("%.0f%%", wxp_moon_lit(d.moon) * 100);
      name = wxp_moon_word(d.moon);
      word = strstr(name, "MOON") == nullptr ? "MOON" : "";
      s.rgb = 0xFFF2C8;
      break;
  }
  snprintf(s.name, sizeof(s.name), "%s", name);
  if (s.word[0] == '\0')
    snprintf(s.word, sizeof(s.word), "%s", word);
  return s;
}

// An arrow for a rising or falling reading.
inline void wxp_arrow(F1Frame &f, float x, float y, float s, bool up, uint32_t rgb, uint32_t edge) {
  const float d = up ? -1 : 1;
  for (int pass = 0; pass < 2; pass++) {
    const float w = pass == 0 ? 3.6f : 1.6f;
    const uint32_t c = pass == 0 ? edge : rgb;
    wxp_seg(f, x, y - d * s, x, y + d * s, w, c);
    wxp_seg(f, x, y + d * s, x - s * 0.7f, y + d * s * 0.25f, w, c);
    wxp_seg(f, x, y + d * s, x + s * 0.7f, y + d * s * 0.25f, w, c);
  }
}

// The number and its words over the picture.
inline void wxp_caption(WxpArt &a, WxpKind k, uint32_t edge) {
  F1Frame &f = a.f;
  const int z = a.z, small = 8 * z;
  WxpSay s = wxp_say(a.d, k, a.wide);
  // The words share their row with the temperature: a shorter one where the
  // usual one would reach it
  const int reach = a.wide ? 11 + wxp_text_w(s.name, 12) + wxp_text_w(s.word, 12) : 3 * z + wxp_text_w(s.word, small);
  if (reach + 3 + a.corner > f.w) {
    if (strcmp(s.word, "OPPRESSIVE") == 0)
      snprintf(s.word, sizeof(s.word), "SOUPY");
    else if (strcmp(s.word, "PLEASANT") == 0)
      snprintf(s.word, sizeof(s.word), "COMFY");
    else if (char *hour = strstr(s.word, "/HOUR"); hour != nullptr)
      strcpy(hour, "/HR");
  }
  const size_t digits = strlen(s.num);
  const bool pressure = k == WxpKind::PRESSURE, five = digits >= 5 || pressure;
  float h, room;
  if (a.wide) {
    h = pressure ? 25 : five ? 29 : 36;
    room = k == WxpKind::GUST || pressure ? 70 : k == WxpKind::RAIN || k == WxpKind::SNOW ? 80 : 90;
  } else {
    h = z * (five ? 17 : k == WxpKind::RAIN || digits >= 4 ? 19 : 26);
    room = 60 * z;
  }
  const int unit_h = a.wide ? 12 : small;
  const int unit_w = a.wide && s.unit[0] != '\0' ? wxp_text_w(s.unit, 12) + 3 : 0;
  while (wxp_number_w(s.num, h) + unit_w > room && h > 14)
    h -= 1;
  const int x = a.wide ? 5 : 3 * z;
  const float y = a.wide ? 5 + (36 - h) / 2 : (five ? 3 : 4) * z;
  const float x1 = wxp_number(f, a.keep, x, y, s.num, h, 0xFFFFFF, s.rgb, edge);
  if (s.unit[0] != '\0') {
    const int gap = a.wide ? 3 : 2 * z;
    if (a.wide || x1 + gap + wxp_text_w(s.unit, unit_h) <= f.w)
      wxp_text(f, (int) x1 + gap, (int) (y + h - (a.wide ? 11 : 7 * z)), s.unit, unit_h, 0xFFFFFF, edge);
    else
      snprintf(s.word, sizeof(s.word), "%s", s.unit);
  }
  const uint32_t accent = wxp_mix(s.rgb, 0xFFFFFF, 0.25f);
  if (pressure && a.d.trend_known && fabsf(a.d.trend) > kWxpSteady) {
    const bool up = a.d.trend > 0;
    if (a.wide)
      wxp_arrow(f, 60, 54, 4.5f, up, accent, edge);
    else
      wxp_arrow(f, 53.0f * z, 41.0f * z, 5.0f * z, up, accent, edge);
  }
  const int name_w = wxp_text_w(s.name, small), word_w = wxp_text_w(s.word, small);
  if (a.wide) {
    wxp_text(f, 5, 48, s.name, 12, 0xFFFFFF, edge);
    wxp_text(f, 11 + wxp_text_w(s.name, 12), 48, s.word, 12, accent, edge);
  } else if (pressure) {
    wxp_text_c(f, 32 * z, 23 * z, s.name, small, accent, edge);
  } else if ((s.word[0] == '\0' && 3 * z + name_w + 3 + a.corner <= f.w) ||
             (k != WxpKind::GUST && name_w + 5 * z + word_w <= 58 * z - a.corner)) {
    const int row = f.h - (k == WxpKind::UV ? 12 : 11) * z;
    wxp_text(f, 3 * z, row, s.name, small, 0xFFFFFF, edge);
    wxp_text(f, 8 * z + name_w, row, s.word, small, accent, edge);
  } else {
    const int up = k == WxpKind::UV ? 2 : 0;
    wxp_text(f, 3 * z, (44 - up - (a.corner > 0 ? 3 : 0)) * z, s.name, small, 0xFFFFFF, edge);
    wxp_text(f, 3 * z, (53 - up) * z, s.word, small, accent, edge);
  }
}

// ---- The posters ------------------------------------------------------------------------
// ms moves the picture; g goes from 0 to 1 in the first 0.9 s it is up, for
// what grows as it comes in; in is how many seconds it has been up.

inline void wxp_uv(WxpArt &a, uint32_t ms, float in, float g) {
  F1Frame &f = a.f;
  const int z = a.z;
  const float cx = a.at(100, 48), cy = a.at(24, 20), r = a.at(17, 12);
  // Rings of light going out from the sun: one color for each half pixel out
  constexpr int kRings = 320;
  uint16_t rings[kRings];
  const float wave = ms / 420.0f, far = 1 / a.at(62, 42), purple = 1 / (60.0f * z), fade = 1 / a.at(56, 36);
  for (int i = 0; i < kRings; i++) {
    const float d = i * 0.5f, out = d - r;
    uint32_t c = wxp_mix(0xFF9A1E, 0x1A0A3A, out * far);
    c = wxp_mix(c, 0x7A1EC8, wxp_cl(out * purple) * 0.55f);
    c = wxp_mix(c, 0xFFE27A, wxp_cl(wxp_sin(d * 0.42f / z - wave) - 0.55f) * wxp_cl(1 - out * fade) * 0.8f * g);
    rings[i] = f1_565(c);
  }
  for (int y = 0; y < f.h; y++)
    for (int x = 0; x < f.w; x++)
      f.px[y * f.stride + x] = rings[std::min(kRings - 1, (int) (wxp_far(x - cx, y - cy) * 2 + 0.5f))];
  for (int i = 0; i < 16; i++) {
    const float q = i * 0.39269908f + ms / 9000.0f, c = wxp_cos(q), s = wxp_sin(q);
    const float from = r + 3 * z, to = from + (i % 2 ? 5 : 9) * a.at(1.2f, 0.8f) * g;
    wxp_seg(f, cx + c * from, cy + s * from, cx + c * to, cy + s * to, a.big ? 2.8f : 1.6f, 0xFFE9A0);
  }
  wxp_disc(f, cx, cy, r, 0xFFF3B0);
  wxp_disc(f, cx, cy, r * 0.75f, 0xFFFCE8);
  // The scale along the foot, 1 to 11
  const int uv = wxs_round(a.d.uv), w = (int) a.at(7, 4), x0 = (int) a.at(5, 4), step = (int) a.at(8, 5);
  for (int i = 0; i < 11; i++)
    f1_rect(f, x0 + i * step, f.h - (a.wide ? 4 : 2 * z), x0 + i * step + w - 1, f.h - (a.wide ? 2 : 1),
            i < uv && i < in * 14 ? wxp_uv_rgb(i + 1) : 0x2A1840);
  wxp_caption(a, WxpKind::UV, 0x1C0630);
}

// The windsock, from its pole at (x, y): full 1 is straight out.
inline void wxp_sock(F1Frame &f, float x, float y, float len, float full, uint32_t ms, float r0) {
  const float an = (1 - full) * 1.25f, c = cosf(an), s = sinf(an), sway = ms / 1000.0f * 8;
  const int n = (int) (len * 1.5f);
  for (int i = 0; i <= n; i++) {
    const float t = (float) i / n, r = r0 * (1 - 0.52f * t);
    const float cx = x + len * t * c, cy = y + len * t * s + r0 * 0.75f * t * wxp_sin(sway - t * 5);
    const uint32_t rgb = (int) (t * 5) % 2 ? 0xF6F3EA : 0xFF6A1E;
    for (float q = -r; q <= r; q += 0.5f)
      wxp_px(f, wxs_round(cx - q * s), wxs_round(cy + q * c), wxp_mix(rgb, 0x401408, (q / r) * 0.5f + 0.1f));
  }
}

inline void wxp_gust(WxpArt &a, uint32_t ms, float g) {
  F1Frame &f = a.f;
  const int z = a.z;
  const float grow = a.big ? 1.6f : 1;
  wxp_grad(f, 0, f.h - 1, 0x06303E, 0x0E6A6E);
  for (int i = 0; i < (a.wide ? 13 : a.big ? 16 : 9); i++) {
    const float y = 3 + wxs_unit(i + 40) * (f.h - 14 * z), speed = (50 + 60 * wxs_unit(i + 60)) * z;
    const float len = (16 + 26 * wxs_unit(i + 80)) * z, span = f.w + 60 * z;
    const float x = fmodf(wxs_unit(i + 90) * span + ms * speed / 1000, span) - 30 * z;
    for (float t = 0; t < len; t++)
      wxp_px(f, (int) (x - t), wxs_round(y + 2.5f * z * wxp_sin((x - t) / (13 * z) + i)), 0x9FF5E6, 0.55f * (1 - t / len));
  }
  auto hill = [z](float x) { return (6 + 2 * wxp_sin(x / (15.0f * z) + 1)) * z; };
  for (int x = 0; x < f.w; x++)
    f1_rect(f, x, (int) (f.h - hill(x)), x, f.h - 1, 0x053026);
  for (int i = 0; i < f.w / 2; i++) {
    const float x = i * 2 + wxs_unit(i) * 2, top = f.h - hill(x), len = (3 + 4 * wxs_unit(i + 200)) * grow;
    const float bend = (2.5f + 2 * wxp_cl(a.d.gust / 50) + 1.2f * wxp_sin(ms / 160.0f - x / (9 * z))) * grow;
    wxp_seg(f, x, top + 1, x + bend, top - len + bend * 0.4f, a.big ? 1.0f : 0.8f,
            wxp_mix(0x0C5A40, 0x2FAE6A, wxs_unit(i + 300)));
  }
  // On a square one a light wind still holds the sock clear of the
  // temperature under it
  const float x = a.at(80, 33), y = a.at(17, 38), full = wxp_cl(a.d.gust / 36) * (0.4f + 0.6f * g);
  wxp_seg(f, x, y - 5 * z, x, f.h - 5 * z, a.at(2, 1.6f), 0xD8E4E8);
  wxp_sock(f, x + 1, y, a.at(43, 25), a.wide ? full : 0.74f + 0.26f * full, ms, a.at(7, 4.6f));
  for (int i = 0; i < 4; i++) {
    const float lx = fmodf(wxs_unit(i + 7) * 200 + ms * 0.075f, f.w + 40) - 20;
    const float ly = f.h * 0.35f + 28 * z * wxs_unit(i + 17) + 6 * z * wxp_sin(lx / (11 * z) + i * 2);
    wxp_disc(f, lx, ly, a.big ? 2 : 1.2f, i % 2 ? 0xF0A030 : 0xC8D850);
    f1_px(f, (int) lx + 1, (int) ly - 1, 0xFFE090);
  }
  wxp_caption(a, WxpKind::GUST, 0x02202A);
}

inline void wxp_storm(WxpArt &a, uint32_t ms) {
  F1Frame &f = a.f;
  const int z = a.z;
  const uint32_t beat = (ms + 1200) % 4200;
  const bool flash = beat < 260 || (beat > 420 && beat < 700);
  const float cx = a.at(92, 42);
  wxp_grad(f, 0, f.h - 1, flash ? 0x4A3C86 : 0x120C2A, flash ? 0x9A88D8 : 0x43305E);
  if (flash)
    wxs_glow(f, (int) cx, 24 * z, 4 * z, (int) a.at(60, 38), 0xD8CCFF, 0.6f);
  for (int i = 0; i < 3; i++)
    wxp_cloud(f, (int) (cx + (-62 + i * 34 + 3 * wxp_sin(ms / 2600.0f + i)) * z), (-16 + 3 * (i % 2)) * z, 54 * z,
              flash ? 0xB8ACE8 : 0x4C4270, flash ? 0x6A5CA8 : 0x1C1632);
  wxp_cloud(f, (int) (cx - a.at(34, 26)), -12 * z, (int) a.at(72, 48), flash ? 0xF0EAFF : 0x8478A8,
            flash ? 0x9484D0 : 0x241C40);
  wxp_rainfall(f, ms, f.w * f.h / (a.big ? 190 : 100), 0x8CA8F0, 0.7f, 0.22f, 95 * z, 4 * z);
  wxp_bolt(f, cx + a.at(11, -1), a.at(17, 19), 1.75f * z, flash ? 0xFFFBE0 : 0xFFC61E, flash ? 0xFFFFFF : 0xFFE88A);
  wxp_caption(a, WxpKind::STORM, 0x0C0620);
}

inline void wxp_rain(WxpArt &a, uint32_t ms, float g) {
  F1Frame &f = a.f;
  const int z = a.z;
  constexpr uint32_t kGlass = 0xD6E8FF;
  wxp_grad(f, 0, f.h - 1, 0x0A1A3C, 0x1E4478);
  wxp_rainfall(f, ms, f.w * f.h / (a.big ? 170 : 90), 0x7FB6FF, 0.65f, 0.15f, 70 * z, 4 * z);
  // The gauge: on a square one it stands between the number and the
  // temperature
  const int x0 = (int) a.at(90, 41), x1 = (int) a.at(118, 58), y0 = a.wide ? 6 : 28 * z, y1 = a.wide ? f.h - 5 : 47 * z;
  const float most = a.d.rain > 1 ? ceilf(a.d.rain) : a.d.rain > 0.5f ? 1 : 0.5f;
  const float level = y1 - 2 - (y1 - y0 - 6) * wxp_cl(a.d.rain / most) * g;
  f1_rect(f, x0, y0, x1, y1, 0x0C2348);
  for (int x = x0; x <= x1; x++) {
    const float s = level + 1.3f * wxp_sin(x / 3.5f + ms / 260.0f) + 0.7f * wxp_sin(x / 1.9f - ms / 340.0f);
    for (int y = std::max(y0, (int) s); y <= y1; y++)
      f1_px(f, x, y, wxp_mix(0x6CC4FF, 0x1660D0, (y - s) / 26));
    f1_px(f, x, std::max(y0, (int) s), 0xD8F2FF);
  }
  const int marks = a.wide || a.big ? 10 : 4;
  for (int i = 1; i < marks; i++) {
    const int y = y1 - 2 - (y1 - y0 - 6) * i / marks;
    f1_rect(f, x1 - (i == marks / 2 ? 9 : 5) * z, y, x1 - 1, y, 0xA8C4E8);
  }
  f1_rect(f, x0 - 1, y0 - 2, x0 - 1, y1, kGlass);
  f1_rect(f, x1 + 1, y0 - 2, x1 + 1, y1, kGlass);
  f1_rect(f, x0 - 1, y1 + 1, x1 + 1, y1 + 1, kGlass);
  f1_rect(f, x0 - 3, y0 - 3, x0 - 1, y0 - 3, kGlass);
  f1_rect(f, x1 + 1, y0 - 3, x1 + 3, y0 - 3, kGlass);
  f1_rect(f, x0 + 2, y0 + 3, x0 + 2, y1 - 6, 0x6A8CC0);
  const float t = fmodf(ms / 1100.0f, 1), c = (x0 + x1) / 2.0f;
  if (t < 0.93f) {
    wxp_drop(f, c - 1, -4 + t * t * (level + 4), a.big ? 3.4f : 2.3f, 0x9AD6FF, 0xFFFFFF);
  } else {
    wxp_seg(f, c - 5, level - 3, c - 3, level - 1, 1, 0xD8F2FF);
    wxp_seg(f, c + 4, level - 3, c + 2, level - 1, 1, 0xD8F2FF);
  }
  wxp_caption(a, WxpKind::RAIN, 0x04102A);
}

inline void wxp_snow(WxpArt &a, uint32_t ms, float g) {
  F1Frame &f = a.f;
  const int z = a.z;
  constexpr uint32_t kInk = 0x3A2400;
  const bool m = a.d.metric;
  wxp_grad(f, 0, f.h - 1, 0x1A2A50, 0x6C84B4);
  wxp_snowfall(f, ms, f.w * f.h / (a.big ? 110 : 70), a.d.gust * 0.8f);
  // The ruler is 12, 24 or 48 inches, or 30, 60 or 120 cm, with two numbers
  // up its side
  const float depth = m ? a.d.depth * 2.54f : a.d.depth;
  const int most = m ? (depth > 60 ? 120 : depth > 30 ? 60 : 30) : (depth > 24 ? 48 : depth > 12 ? 24 : 12);
  const int part = m ? 4 : 3, x0 = (int) a.at(105, 49), w = a.wide ? 17 : a.big ? 21 : 9, foot = f.h - 3 * z;
  const float top = a.at(5, 8), per = (foot - top) / most, level = foot - std::min(depth, (float) most) * per * g;
  f1_rect(f, x0, (int) top, x0 + w, f.h - 1, 0xFFC83A);
  f1_rect(f, x0, (int) top, x0, f.h - 1, 0xB07A10);
  for (int i = 0; i <= 12; i++) {
    const int y = (int) (foot - i * most / 12.0f * per), mark = i * most / 12;
    f1_rect(f, x0 + 1, y, x0 + (int) ((i % part ? 3 : 6) * (a.big ? 1.4f : 1)), y, kInk);
    if (i > 0 && i < 12 && i % part == 0 && !(!a.wide && !a.big)) {
      char s[8];
      snprintf(s, sizeof(s), "%d", mark);
      wxp_text(f, x0 + w - (mark < 10 ? 6 : 10), y - 4, s, 8, kInk);
    }
  }
  // The snow lying, drifted up against the ruler
  for (int x = 0; x < f.w; x++) {
    const float rise = wxp_cl((x - x0 + 26 * z) / (20.0f * z));
    const float s = (a.wide ? f.h - 1.5f : f.h - (float) z) - (f.h - 1 - level) * rise +
                    1.1f * z * wxp_sin(x / (7.0f * z)) * (1 - rise * 0.5f);
    for (int y = std::max(0, (int) s); y < f.h; y++)
      wxp_px(f, x, y, wxp_mix(0xFFFFFF, 0x8EA6D4, (y - s) / (16 * z)), y == (int) s ? 0.85f : 1);
  }
  wxp_caption(a, WxpKind::SNOW, 0x0C1836);
}

inline void wxp_heat(WxpArt &a, uint32_t ms) {
  F1Frame &f = a.f;
  const int z = a.z;
  const float cx = a.at(94, 44), cy = a.at(40, 34), r = a.at(25, 17);
  wxp_grad(f, 0, f.h - 1, 0x4A0818, 0xFF6A14);
  wxs_glow(f, (int) cx, (int) cy, (int) r, (int) (r * 2), 0xFFB040, 0.7f);
  // The sun low down, its lower half in bands that shimmer
  for (int y = std::max(0, (int) (cy - r)); y < f.h && y <= cy + r; y++) {
    const float dy = y - cy, half = sqrtf(std::max(0.0f, r * r - dy * dy));
    const float shimmer = 2.2f * z * wxp_cl((y - 24 * z) / (26.0f * z)) * wxp_sin(y / (2.1f * z) + ms / 170.0f);
    if (y > cy + 6 * z && (y + (int) (ms * z / 240)) % (6 * z) < z + dy / 10)
      continue;
    const uint32_t c = wxp_mix(0xFFF0A0, 0xFF5A1A, (dy + r) / (2 * r));
    for (int x = (int) (cx - half); x <= cx + half; x++)
      f1_px(f, (int) (x + shimmer), y, c);
  }
  for (int x = 0; x < f.w; x++) {
    const float s = f.h - (8 - 1.5f * wxp_sin(x / (19.0f * z) + 0.5f)) * z;
    for (int y = (int) s; y < f.h; y++)
      f1_px(f, x, y, wxp_mix(0x5A1410, 0x240408, (y - s) / (8 * z)));
  }
  wxp_caption(a, WxpKind::HEAT, 0x2A040A);
}

inline void wxp_dew(WxpArt &a, uint32_t ms, float in) {
  F1Frame &f = a.f;
  const int z = a.z;
  for (int y = 0; y < f.h; y++) {
    const uint32_t row = wxp_mix(0x0A3A30, 0x1C7A5A, (float) y / f.h);
    const float down = y / (23.0f * z), over = 1 / (17.0f * z);
    for (int x = 0; x < f.w; x++)
      f.px[y * f.stride + x] = f1_565(wxp_mix(row, 0x7CE8B0, 0.22f * wxp_cl(wxp_sin(x * over + down))));
  }
  for (int i = 0; i < (a.wide ? 34 : a.big ? 30 : 18); i++) {
    const float x = a.at(56, 24) + wxs_unit(i * 3 + 700) * (f.w - a.at(58, 26)), y = wxs_unit(i * 3 + 701) * f.h;
    const float u = wxs_unit(i * 3 + 702), swell = 0.5f + 0.5f * wxp_cl(in * 2 - wxs_unit(i));
    const float r = (1 + 2.6f * u * u) * swell * (a.big ? 1.6f : 1);
    wxp_disc(f, x + 0.5f, y + 0.6f, r, 0x06241C, 0.6f);
    wxp_disc(f, x, y, r, 0x9AF0C4, 0.85f);
    if (r > 1.4f) {
      wxp_disc(f, x + r * 0.25f, y + r * 0.3f, r * 0.6f, 0x3FBE8A);
      f1_px(f, (int) (x - r * 0.4f), (int) (y - r * 0.4f), 0xFFFFFF);
    }
  }
  // Drops running down, each leaving a clear track
  for (int i = 0; i < (a.wide || a.big ? 2 : 1); i++) {
    const float t = fmodf(ms / 5200.0f + i * 0.5f, 1), x = a.at(84, 46) + i * 26, y = -8 * z + (f.h + 20 * z) * wxp_ease(t);
    for (int j = 0; j < y && j < f.h; j++) {
      wxp_px(f, (int) x, j, 0x0A4A3A, 0.55f);
      wxp_px(f, (int) x + 1, j, 0xB0FFD8, 0.25f);
    }
    wxp_drop(f, x + 0.5f, y, a.at(4.2f, 3), 0xB4F8D4, 0xFFFFFF);
  }
  wxp_caption(a, WxpKind::DEW, 0x04241C);
}

inline void wxp_visibility(WxpArt &a, uint32_t ms) {
  F1Frame &f = a.f;
  const int z = a.z;
  constexpr int kRidges = 5;
  static constexpr uint32_t kRidge[kRidges] = {0xB88AA8, 0x8E6EA4, 0x644F92, 0x3E3474, 0x1C1A48};
  const float haze = wxp_cl(1 - a.d.visibility / 10);
  if (haze < 0.7f) {
    wxp_grad(f, 0, f.h - 1, 0x2C2A6A, 0xF0A884);
    wxp_disc(f, a.at(104, 52), a.at(20, 13), a.at(7, 5), 0xFFF0C8);
  } else {
    wxp_grad(f, 0, f.h - 1, 0x5A5E74, 0xB4B8C4);
  }
  // Ridges one behind the other, each paler the further off and the lower
  // down. Only the part of each that the next one leaves showing is drawn.
  constexpr int kDeep = 104;  // rows of the furthest ridge on a 128 tall screen
  uint16_t shade[kRidges][kDeep];
  for (int i = 0; i < kRidges; i++)
    for (int j = 0; j < kDeep; j++)
      shade[i][j] = f1_565(wxp_mix(kRidge[i], haze > 0.7f ? 0xAEB2C0 : 0xC8C4D0,
                                   wxp_cl(haze * (1.35f - i * 0.2f)) + wxp_cl(j / (34.0f * z)) * 0.25f));
  for (int x = 0; x < f.w; x++) {
    int end = f.h;
    for (int i = kRidges - 1; i >= 0; i--) {
      const float at = x / (float) z + i * 47 + ms * (0.0006f + 0.0012f * i);
      const float y = f.h * (0.42f + 0.115f * i) - z * (7 - i) * (wxp_sin(at / (15.0f - i)) * 0.6f +
                                                                  wxp_sin(at / 6.3f + i) * 0.35f + 0.5f * wxp_sin(at / 29));
      const int top = std::max(0, (int) y);
      for (int j = top; j < end; j++)
        f.px[j * f.stride + x] = shade[i][std::min(j - top, kDeep - 1)];
      end = std::min(end, top);
    }
  }
  for (int i = 0; i < 3; i++) {
    const float x = fmodf(ms * z / 130.0f + i * 9 * z, f.w + 30) - 15, y = (14 + i * 4 + wxp_sin(ms / 900.0f + i)) * z;
    const int up = (int) ((ms / 260 + i) % 2) * z;
    wxp_seg(f, x - 2 * z, y - up, x, y, 0.8f * z, 0x1C1A48);
    wxp_seg(f, x, y, x + 2 * z, y - up, 0.8f * z, 0x1C1A48);
  }
  wxp_caption(a, WxpKind::VISIBILITY, 0x181440);
}

inline void wxp_clouds(WxpArt &a, uint32_t ms) {
  F1Frame &f = a.f;
  const int z = a.z;
  const bool night = a.d.night;
  const float c = a.d.clouds / 100;
  wxp_grad(f, 0, f.h - 1, wxp_mix(night ? 0x060A2C : 0x0A46B4, 0x4A5870, c), wxp_mix(night ? 0x1A2050 : 0x8CC4F0, 0x8A94A4, c));
  if (night) {
    wxp_stars(f, ms, f.w * f.h / 256, 0x0A0C32);
  } else if (c < 0.7f) {
    wxs_glow(f, (int) a.at(104, 50), 14 * z, 6 * z, 30 * z, 0xFFF0B0, 0.8f);
    wxp_disc(f, a.at(104, 50), 14 * z, 8 * z, 0xFFF3B0);
  }
  const int n = c < 0.005f ? 0 : 1 + wxs_round(c * (a.wide ? 11 : a.big ? 9 : 7));
  for (int i = 0; i < n; i++) {
    const int w = (int) (((a.wide ? 32 : 22) + 24 * wxs_unit(i + 900)) * z);
    const float span = f.w + w + 10, from = wxs_unit(i * 2 + 901) * span + (n == 1 ? a.at(60, 22) : 0);
    const float x = fmodf(from + ms * (2 + 3 * wxs_unit(i + 950)) * z / 1000, span) - w;
    wxp_cloud(f, wxs_round(x), (int) (wxs_unit(i * 2 + 902) * (f.h - 34 * z)) + (n == 1 ? 14 : -4) * z, w,
              night ? 0x7C88A8 : 0xFFFFFF, night ? 0x2A3050 : 0x86A2CC);
  }
  wxp_caption(a, WxpKind::CLOUDS, night ? 0x04061C : 0x082A68);
}

inline void wxp_pressure(WxpArt &a, uint32_t ms, float in, float g) {
  F1Frame &f = a.f;
  const int z = a.z;
  const float cx = a.at(103, 21), cy = a.wide ? 24 : f.h - 3 * z, r = a.at(21, 19);
  wxp_grad(f, 0, f.h - 1, 0x3A1E0C, 0x180A04);
  wxp_disc(f, cx, cy, r + 2 * z, 0xC88A3A);
  wxp_disc(f, cx, cy, r + z, 0x7A4A18);
  wxp_disc(f, cx, cy, r - z, 0xF6EBD2);
  for (int i = 0; i <= 20; i++) {
    const float q = (-130 + 13 * i) * 0.017453293f, c = wxp_cos(q), s = wxp_sin(q);
    const float from = r - 3 * z, to = from - (i % 5 ? 2 : a.wide ? 5 : 4) * z;
    wxp_seg(f, cx + s * from, cy - c * from, cx + s * to, cy - c * to, (i % 5 ? 0.7f : 1.2f) * (a.big ? 1.6f : 1), 0x5A3410);
  }
  if (a.wide) {
    // Storms at the low end of the dial, the sun at the high end
    wxp_bolt(f, cx - 13.16f, cy, 8 / 17.0f, 0xFFD63A, 0);
    const uint32_t sun = 0xF92E24;
    wxp_disc(f, cx + 11, cy + 4, 1.75f, sun);
    for (int i = 0; i < 8; i++) {
      const float c = wxp_cos(i * 0.78539816f), s = wxp_sin(i * 0.78539816f);
      wxp_seg(f, cx + 11 + c * 2.73f, cy + 4 + s * 2.73f, cx + 11 + c * 3.675f, cy + 4 + s * 3.675f, 0.9f, sun);
    }
  }
  auto needle = [&](float p, float len, float w, uint32_t rgb) {
    const float q = (-130 + 260 * wxp_cl((p - 28.9f) / 2)) * 0.017453293f, c = wxp_cos(q), s = wxp_sin(q);
    wxp_seg(f, cx - s * 5 * z, cy + c * 5 * z, cx + s * len, cy - c * len, w * (a.big ? 1.7f : 1), rgb);
  };
  // Where it was 3 hours ago, then the needle, which swings to its place
  if (a.d.trend_known)
    needle(a.d.pressure - a.d.trend, r - 8 * z, 1, 0xC8A878);
  needle(a.d.pressure + (1 - g) * 0.8f * wxp_cos(in * 9) + 0.012f * wxp_sin(ms / 300.0f), r - 5 * z, 1.8f, 0xC81E1E);
  wxp_disc(f, cx, cy, 2.4f * z, 0x8A5A20);
  wxp_caption(a, WxpKind::PRESSURE, 0x140802);
}

inline void wxp_moon(WxpArt &a, uint32_t ms, float g) {
  F1Frame &f = a.f;
  const int z = a.z;
  const float r = a.at(25, 19), cx = a.at(100, 43), cy = a.at(33, 36) + (1 - g) * 40 * z;
  f1_rect(f, 0, 0, f.w - 1, f.h / 2 - 1, 0x03040F);
  wxp_grad(f, f.h / 2, f.h - 1, 0x03040F, 0x10153A);
  wxp_stars(f, ms, f.w * f.h / (a.big ? 200 : 130), 0x05061A);
  wxs_glow(f, (int) cx, wxs_round(cy), (int) r, (int) (r * 1.7f), 0x8C96D8, 0.3f * wxp_moon_lit(a.d.moon));
  wxs_phase_moon(f, cx, cy, r, a.d.moon);
  wxp_caption(a, WxpKind::MOON, 0x03040F);
}

// The weather now, on the sky look's sky, with the moon as it is tonight.
inline void wxp_now(WxpArt &a, uint32_t ms) {
  F1Frame &f = a.f;
  const WxpData &d = a.d;
  const WxIcon icon = wx_icon(d.code, d.night);
  wx_sky(f, icon, d.night, ms, d.has(WxpKind::MOON) ? d.moon : -1);
  const uint32_t edge = wx_sky_outline(icon, d.night);
  const int z = a.z;
  char t[8], feels[16] = "", s[48];
  snprintf(t, sizeof(t), "%d`", d.temp);
  if (d.feels_known)
    snprintf(feels, sizeof(feels), "Feels %d`", d.feels);
  wxp_number(f, a.keep, a.wide ? 5 : 3 * z, a.wide ? 4 : 3 * z, t, a.wide ? 36 : (strlen(t) > 3 ? 23 : 27) * z, 0xFFFFFF,
             0xFFE9B8, edge);
  if (a.wide) {
    wxp_text(f, 5, 40, d.words, 12, kWxsWhite, edge);
    const char *gap = feels[0] != '\0' ? "  " : "";
    snprintf(s, sizeof(s), "%s%sHi %d  Lo %d", feels, gap, d.hi, d.lo);
    if (strlen(s) > 25)
      snprintf(s, sizeof(s), "%s Hi %d Lo %d", feels, d.hi, d.lo);
    wxp_text_c(f, 64, 55, s, 8, 0xE0E0E0);
    return;
  }
  const int small = 8 * z;
  snprintf(s, sizeof(s), "Hi %d Lo %d", d.hi, d.lo);
  if (wxp_text_w(s, small) > f.w - 4)
    snprintf(s, sizeof(s), "H %d L %d", d.hi, d.lo);
  if (a.big) {
    wxp_text(f, 6, 62, d.words, strlen(d.words) > 15 ? 12 : 16, kWxsWhite, edge);
    wxp_text(f, 6, 80, feels, 16, kWxsFeel, edge);
    wxp_text_c(f, 64, 108, s, 16, 0xE0E0E0);
  } else {
    wxp_text(f, 3, 36, feels, 8, kWxsFeel, edge);
    wxp_text_c(f, 32, 55, s, 8, 0xE0E0E0);
  }
}

// A reading's poster, with the temperature in its corner where the weather
// now isn't always up.
inline void wxp_reading(WxpArt &a, WxpKind k, uint32_t ms, float in, bool corner) {
  char t[8];
  snprintf(t, sizeof(t), "%d`", a.d.temp);
  const bool long_t = strlen(t) > 3;
  const int h = (a.wide ? (long_t ? 12 : 16) : (long_t ? 8 : 12)) * a.z;
  a.corner = corner ? wxp_text_w(t, h) + 1 : 0;
  const float left = 1 - wxp_cl(in / 0.9f), g = 1 - left * left * left;  // fast, then settles
  switch (k) {
    case WxpKind::UV:
      wxp_uv(a, ms, in, g);
      break;
    case WxpKind::GUST:
      wxp_gust(a, ms, g);
      break;
    case WxpKind::STORM:
      wxp_storm(a, ms);
      break;
    case WxpKind::RAIN:
      wxp_rain(a, ms, g);
      break;
    case WxpKind::SNOW:
      wxp_snow(a, ms, g);
      break;
    case WxpKind::HEAT:
      wxp_heat(a, ms);
      break;
    case WxpKind::DEW:
      wxp_dew(a, ms, in);
      break;
    case WxpKind::VISIBILITY:
      wxp_visibility(a, ms);
      break;
    case WxpKind::CLOUDS:
      wxp_clouds(a, ms);
      break;
    case WxpKind::PRESSURE:
      wxp_pressure(a, ms, in, g);
      break;
    case WxpKind::MOON:
      wxp_moon(a, ms, g);
      break;
  }
  if (corner) {
    const int y = a.wide ? (h == 16 ? 47 : 49) : a.big ? (h == 24 ? 100 : 107) : h == 12 ? 50 : 53;
    wxp_text(a.f, a.f.w + 1 - a.corner - 1, y, t, h, kWxsWhite, 0x05060C);
  }
}

// ---- The page ------------------------------------------------------------------------------

// The part of `f` from column x on, w wide, as a frame of its own.
inline F1Frame wxp_part(const F1Frame &f, int x, int w) {
  F1Frame p;
  p.w = w;
  p.h = f.h;
  p.stride = f.stride;
  p.px = f.px + x;
  return p;
}

// Moves the turn on. `now`: the weather now is one of the round.
inline void wxp_turn(WxpKeep &k, const F1Frame &f, const WxpData &d, uint32_t ms, bool now) {
  const WxpRound r = wxp_round(d, now);
  // From the first when the page was away, or the reading on screen is gone
  if (!k.up || ms - k.last > kWxpAwayMs || (k.showing != kWxpNow && !wxp_worth(d, (WxpKind) k.showing))) {
    k.up = true;
    k.slid = false;
    k.place = 0;
    k.since = ms;
    k.showing = r.n > 0 ? r.at[0] : kWxpNow;
  } else if (ms - k.since >= kWxpTurnMs && r.n > 0) {
    k.place = (uint8_t) ((k.place + 1) % r.n);
    k.since = ms;
    k.turns++;
    const uint8_t next = r.at[k.place];
    k.slid = next != k.showing;
    if (k.slid) {
      // The last frame of the old one, to slide out
      for (int y = 0; y < f.h; y++)
        memcpy(k.old + y * f.w, f.px + y * f.stride, sizeof(uint16_t) * f.w);
    }
    k.showing = next;
  }
  k.last = ms;
}

// The new poster is in `f`: pushes it in from the right, over the old one
// going left at half its speed, with its edge lit.
inline void wxp_slide(F1Frame &f, const WxpKeep &k, uint32_t up_ms) {
  const int off = wxs_round(f.w * wxp_ease((float) up_ms / kWxpSlideMs));
  if (off >= f.w)
    return;
  for (int y = 0; y < f.h; y++) {
    uint16_t *row = f.px + y * f.stride;
    memmove(row + f.w - off, row, sizeof(uint16_t) * off);
    memcpy(row, k.old + y * f.w + off / 2, sizeof(uint16_t) * (f.w - off));
    wxp_px(f, f.w - off, y, 0xFFFFFF, 0.7f);
  }
}

// The look into the frame at `ms` (millis()). Every pixel but a sliding
// poster's is drawn from the data and the time; the old poster comes from the
// frame, so the caller keeps it between calls.
inline void wx_posters(F1Frame &frame, WxpKeep &k, const WxpData &d, uint32_t ms) {
  frame.nt = 0;
  if (frame.px == nullptr || k.old == nullptr || frame.w <= 0 || frame.h <= 0)
    return;
  if (frame.stride <= 0)
    frame.stride = frame.w;
  const int turn_w = wxp_turn_w(frame.w), left = frame.w - turn_w;
  F1Frame turn = wxp_part(frame, left, turn_w);
  wxp_turn(k, turn, d, ms, left == 0);
  // Counted from the turn's start, so it is as smooth after a month as at
  // first, and not the same every time a poster comes up
  const uint32_t up = ms - k.since, art = up + k.turns * 7919u;
  // On a wide screen the weather now has the right half only when no reading is
  // worth a turn: then it has it all
  const bool now_only = k.showing == kWxpNow;
  WxpArt a(now_only ? frame : turn, k, d);
  if (now_only)
    wxp_now(a, ms);
  else
    wxp_reading(a, (WxpKind) k.showing, art, up / 1000.0f, left == 0);
  if (k.slid && up < kWxpSlideMs)
    wxp_slide(turn, k, up);
  if (left > 0 && !now_only) {
    F1Frame now = wxp_part(frame, 0, left);
    WxpArt n(now, k, d);
    wxp_now(n, ms);
    for (int y = 0; y < frame.h; y++)
      f1_px(now, left - 1, y, 0x05060C);  // a dark line between the two
  }
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
