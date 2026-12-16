// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's sky look: the view out of a window at the plane the look
// is about. It crosses the sky over a skyline the way it is really flying,
// higher up the higher it is, with a contrail behind it and up to three other
// planes far off. The sky follows the hour. The details are on black under
// the sky; the 256x64 strip is all sky, with the details over it above and
// below the rows the plane flies in.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "flights_scene.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr uint32_t kFlSkyCrossMs = 12000;  // the plane, from coming into view to coming round again
constexpr uint32_t kFlSkyFarMs = 60000;    // the same for a far-off one
constexpr uint32_t kFlSkyLineMs = 3000;    // each detail's turn on the 64x64's last line
constexpr float kFlSkyTopFt = 40000.0f;    // a plane this high flies along the top of the sky

// ---- The pictures --------------------------------------------------------------

// Side views, nose right, a letter a pixel: fl_sky_ink has the colours.
struct FlSkyArt {
  const char *const *row;
  uint8_t w, h;
  uint8_t trail;  // the row the contrail leaves from
};

static const char *const kFlSkyJet[] = {
    "RRRR...........................................",  //
    ".RRRR..........................................",  //
    "..RRRR.........................................",  //
    "..RRRRRW.......................................",  //
    "...RRRRWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW.........",  //
    ".WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW....",  //
    ".WWWWWWWWWWoWWoWWoWWoWWoWWoWWoWWoWWoWWoWWooWW..",  //
    ".WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW",  //
    ".WWWWWWWWWWWWWWWWWWGGGGGGGGGGWWWWWWWWWWWWWWWW..",  //
    ".....WWWWWWWWWWWWWGGGGGGGGGWWWWWWWWWWWWWWWWW...",  //
    ".................GGGGEEEEEE....................",  //
    "................GGGGGEEEEEE....................",  //
    "...............GGGGGGG.........................",  //
    "..............GGGGGGG..........................",  //
    ".............GGGGGG............................",
};
static const char *const kFlSkyProp[] = {
    "RR......................",  //
    ".RR.....GGGGGGGGGG......",  //
    ".RRR.....WooWooWo.....G.",  //
    ".RRRW....WooWooWoo....G.",  //
    "WWWWWWWWWWWWWWWWWWWWW.G.",  //
    ".WWWWWWWWWWWWWWWWWWWWWWW",  //
    ".....WWWWWWWWWWWWWWWW.G.",  //
    "............G.....G...G.",  //
    "...........EE....EE.....",
};
constexpr FlSkyArt kFlSkyJetArt{kFlSkyJet, 47, 15, 7};
constexpr FlSkyArt kFlSkyPropArt{kFlSkyProp, 24, 9, 5};

inline uint32_t fl_sky_ink(char c) {
  switch (c) {
    case 'R':  // the fin
      return 0xC81E28;
    case 'G':  // the wing, the propeller
      return 0xB0B0B4;
    case 'E':  // an engine, a wheel
      return kFlDim;
    case 'o':  // a window
      return 0x283C5A;
    default:
      return 0xEBEBF0;
  }
}

// ---- The sky -------------------------------------------------------------------

// The rows of each screen: how many are sky, where the light along the
// horizon starts, the first and last row the plane flies in, the tallest
// roof, and how long the contrail is.
struct FlSkyRows {
  uint8_t sky, glow, top, low, roof, trail;
};
constexpr FlSkyRows kFlSky64{36, 18, 1, 28, 6, 16};
constexpr FlSkyRows kFlSkyWide{36, 18, 1, 27, 7, 44};
constexpr FlSkyRows kFlSkySquare{84, 48, 2, 66, 16, 50};
constexpr FlSkyRows kFlSkyStrip{64, 51, 18, 42, 7, 100};  // text in rows 1 to 16 and 44 to 55

// A sky's colours at the top, where the light starts, and at the horizon.
struct FlSkyTint {
  uint32_t top, mid, low;
  bool stars;
};
constexpr FlSkyTint kFlSkyNight{0x040A28, 0x0A1C50, 0x0E286E, true};
constexpr FlSkyTint kFlSkyDay{0x041A5C, 0x0E3E8C, 0x3C82BE, false};
constexpr FlSkyTint kFlSkyWarm{0x080E3C, 0x3C2058, 0xE66E28, false};

// Warm in the hours the sun comes up or goes down in at some time of year
// over most of the US, so a short winter day and a long summer one are both
// near enough.
inline const FlSkyTint &fl_sky_tint(int8_t hour) {
  if (hour == 6 || hour == 7 || (hour >= 17 && hour <= 20))
    return kFlSkyWarm;
  return hour >= 8 && hour <= 16 ? kFlSkyDay : kFlSkyNight;
}

// a going to b, in 256ths of the way.
inline uint32_t fl_sky_mix(uint32_t a, uint32_t b, int k) {
  uint32_t out = 0;
  for (int sh = 0; sh <= 16; sh += 8) {
    const int u = a >> sh & 0xFF, v = b >> sh & 0xFF;
    out |= (uint32_t) (u + (v - u) * k / 256) << sh;
  }
  return out;
}

inline uint32_t fl_sky_at(const FlSkyTint &t, const FlSkyRows &r, int y) {
  if (y < r.glow)
    return fl_sky_mix(t.top, t.mid, y * 256 / r.glow);
  return fl_sky_mix(t.mid, t.low, (y - r.glow) * 256 / (r.sky - 1 - r.glow));
}

// Stars: x on a 256 wide screen, and y in 64ths of the rows the plane flies in.
constexpr uint8_t kFlSkyStars[][2] = {
    {10, 6},   {23, 40},  {37, 17},  {52, 52}, {60, 3},   {76, 30}, {89, 8},   {101, 47}, {113, 20}, {124, 2},
    {139, 36}, {150, 11}, {163, 55}, {177, 25}, {190, 5}, {203, 44}, {216, 15}, {229, 33}, {241, 50}, {250, 9}};
// The skyline from the left: each building's width and its height in 16ths of
// the tallest, over and over across the screen, a column of sky between them.
constexpr uint8_t kFlSkyRoofs[][2] = {{6, 6}, {7, 10}, {5, 5}, {7, 14}, {6, 8}, {8, 4},  {9, 0},
                                      {6, 7}, {5, 11}, {10, 0}, {6, 5}, {7, 9}, {5, 3}, {6, 12},
                                      {7, 7}, {6, 16}, {6, 9}, {8, 0},  {7, 6}};

inline void fl_sky_back(F1Frame &f, const FlSkyRows &r, const FlSkyTint &t) {
  for (int y = 0; y < r.sky; y++)
    f1_rect(f, 0, y, f.w - 1, y, fl_sky_at(t, r, y));
  if (t.stars)
    for (const auto &s : kFlSkyStars)
      f1_px(f, s[0], r.top + s[1] * (r.low - r.top) / 64, 0x9696AA);
  for (int x = 0, i = 0; x < f.w; i++) {
    const uint8_t *b = kFlSkyRoofs[i % (sizeof(kFlSkyRoofs) / sizeof(kFlSkyRoofs[0]))];
    f1_rect(f, x, r.sky - b[1] * r.roof / 16, x + b[0] - 1, r.sky - 1, 0x080A10);
    x += b[0] + 1;
  }
}

// ---- The planes ----------------------------------------------------------------

// Whether it flies right to left. Runways and airways often run due north
// and south, and a track that wanders a degree either side of that would turn
// the picture round at every read, so within 3 degrees it counts as eastward.
inline bool fl_sky_west(const Plane &p) {
  const float t = fl_wrap360(p.track);
  return t > 183.0f && t < 357.0f;
}

// The top row of a picture h tall: the bottom of the sky at sea level and on
// the ground, the top at kFlSkyTopFt, and halfway for an unknown height. By
// the square root, so the planes coming in to land don't all fly on one row.
inline int fl_sky_row(const Plane &p, const FlSkyRows &r, int h) {
  const int room = r.low - h + 1 - r.top;
  float up = 0.5f;
  if (p.ground || (p.alt_ft != kAltUnknown && p.alt_ft <= 0))
    up = 0;
  else if (p.alt_ft != kAltUnknown)
    up = p.alt_ft >= kFlSkyTopFt ? 1.0f : sqrtf(p.alt_ft / kFlSkyTopFt);
  return r.top + room - (int) lroundf(up * room);
}

// The plane, its top row y0, as far across as `ms` has it. All of it is in
// view at 0, so the page never comes up on an empty sky.
inline void fl_sky_plane(F1Frame &f, const FlSkyRows &r, const FlSkyTint &t, const FlSkyArt &art, int y0,
                         const Plane &p, uint32_t ms) {
  const int span = f.w + art.w + r.trail;  // until the contrail has left too
  const int tail = (int) (art.w + ms % kFlSkyCrossMs * span / kFlSkyCrossMs) % span - art.w;
  const bool west = fl_sky_west(p);
  // d: pixels in from the side it came from
  auto put = [&](int d, int y, uint32_t rgb) { f1_px(f, west ? f.w - 1 - d : d, y, rgb); };
  if (!p.ground)
    for (int i = 0; i < r.trail; i++)
      put(tail - 1 - i, y0 + art.trail, fl_sky_mix(fl_sky_at(t, r, y0 + art.trail), 0xC8D7FF, 224 - 224 * i / r.trail));
  for (int y = 0; y < art.h; y++)
    for (int x = 0; x < art.w; x++)
      if (art.row[y][x] != '.')
        put(tail + x, y0 + y, fl_sky_ink(art.row[y][x]));
}

// The nearest three of the others, six pixels long, drifting across the way
// they are flying. They keep to the rows above and below the plane's picture
// (y0, h tall): behind it, a piece sticking out looks like part of it.
inline void fl_sky_far(F1Frame &f, const FlSkyRows &r, const FlScene &s, int y0, int h) {
  constexpr uint8_t kStart[3] = {1, 6, 3}, kRow[3] = {0, 5, 3};  // in 7ths of the way, 6ths of the free rows
  const int over = y0 - 3 - r.top > 0 ? y0 - 3 - r.top : 0, under = r.low - y0 - h - 2 > 0 ? r.low - y0 - h - 2 : 0;
  const int span = f.w + 6;
  for (int i = 0, n = 0; i < s.sky->n && n < 3; i++) {
    if (i == s.card)
      continue;
    const int d = (int) (span * kStart[n] / 7 + s.ms % kFlSkyFarMs * span / kFlSkyFarMs) % span - 6;
    const int k = (over + under) * kRow[n] / 6, y = k < over ? r.top + 1 + k : y0 + h + 2 + k - over;
    const bool west = fl_sky_west(s.sky->p[i]);
    auto put = [&](int dx, int dy) { f1_px(f, west ? f.w - 1 - d - dx : d + dx, y + dy, 0xAABED2); };
    for (int x = 0; x < 6; x++)
      put(x, 0);
    put(0, -1);
    put(2, 1);
    n++;
  }
}

// ---- The details ---------------------------------------------------------------

struct FlSkyWords {
  const char *label, *airline;  // the airline "" when it isn't one we know
  uint32_t label_rgb;
  char line[12];  // the route, else the registration; "" when that is the label
  uint32_t line_rgb;
  char type[12], wide[24];  // "737-700", "Boeing 737-700"
  char alt[16], speed[16];
  char where[24];  // where to look, "Look up 16° N" or "16° N"; "" when it is about to pass overhead
  char brief[12];  // the same short, "16° N", for a line with no room for the words
  unsigned secs;   // until then
  bool over;
};

inline void fl_sky_tight(char *s) {
  char *out = s;
  for (; *s; s++)
    if (*s != ' ')
      *out++ = *s;
  *out = '\0';
}

inline void fl_sky_words(FlSkyWords &w, const FlScene &s, bool tight, bool words) {
  const Plane &p = s.sky->p[s.card];
  w = FlSkyWords{};
  w.label = plane_label(p);
  w.label_rgb = p.emergency ? kFlRed : kFlWhite;
  const char *airline = airline_short(p.call);
  w.airline = airline != nullptr ? airline : "";
  if (s.route != nullptr)
    snprintf(w.line, sizeof(w.line), "%.4s > %.4s", s.route->from, s.route->to);
  else if (strcmp(p.reg, w.label) != 0)
    snprintf(w.line, sizeof(w.line), "%s", p.reg);
  w.line_rgb = s.route != nullptr ? kFlGold : kFlGrey;
  plane_type_name(w.type, sizeof(w.type), p.type, false);
  plane_type_name(w.wide, sizeof(w.wide), p.type, true);
  alt_text(w.alt, sizeof(w.alt), p, s.metric);
  speed_text(w.speed, sizeof(w.speed), p.ground ? NAN : p.gs_kt, s.metric);
  if (tight) {
    fl_sky_tight(w.alt);
    fl_sky_tight(w.speed);
  }
  w.over = cpa_overhead(s.cpa);
  if (w.over)
    w.secs = (unsigned) lroundf(s.cpa.secs);
  else {
    look_text(w.where, sizeof(w.where), p, words);
    look_text(w.brief, sizeof(w.brief), p, false);
  }
}

// A text from x, if it ends by x1. Returns where the next one starts.
inline int fl_sky_left(F1Frame &f, int x, int x1, int y, const char *t, uint32_t rgb, F1Font font, int gap) {
  const int w = f1_text_w(t, font);
  if (w == 0 || x + w > x1)
    return x;
  f1_text(f, x, y, t, rgb, font);
  return x + w + gap;
}

// A text that ends at x1, if it starts at x0 or after.
inline bool fl_sky_right(F1Frame &f, int x0, int x1, int y, const char *t, uint32_t rgb, F1Font font) {
  if (x1 - f1_text_w(t, font) < x0)
    return false;
  f1_text(f, x1, y, t, rgb, font, F1Align::RIGHT);
  return true;
}

// The type, altitude and speed from x to x1, the type with its maker's name
// where all three fit with it.
inline void fl_sky_facts(F1Frame &f, const FlSkyWords &w, int x, int x1, int y, uint32_t rgb, int gap) {
  const int rest = f1_text_w(w.alt, F1Font::F8) + f1_text_w(w.speed, F1Font::F8) + 2 * gap;
  const bool wide = x + f1_text_w(w.wide, F1Font::F8) + rest <= x1;
  x = fl_sky_left(f, x, x1, y, wide ? w.wide : w.type, rgb, F1Font::F8, gap);
  x = fl_sky_left(f, x, x1, y, w.alt, rgb, F1Font::F8, gap);
  fl_sky_left(f, x, x1, y, w.speed, rgb, F1Font::F8, gap);
}

// Three rows from y, x0 to x1, filling from the left as the plane comes:
// empty kOverheadS out, full when it is overhead.
inline void fl_sky_bar(F1Frame &f, const FlScene &s, int x0, int x1, int y) {
  const int len = (int) ((x1 - x0 + 1) * (kOverheadS - s.cpa.secs) / kOverheadS);
  f1_rect(f, x0, y, x1, y + 2, 0x000000);
  f1_box(f, x0, y, x1, y + 2, kFlDim);
  f1_rect(f, x0, y, x0 + len - 1, y + 2, kFlCyan);
}

// 64x64: the label and the seconds, the route, then a line the rest take in
// turn. With no route or registration the first of the rest has its line.
inline void fl_sky_text64(F1Frame &f, const FlSkyWords &w, const FlScene &s) {
  const int y = w.over ? 36 : 37, step = w.over ? 8 : 9;  // the bar's rows are free without one
  const char *turn[5];
  int n = 0, at = 0;
  for (const char *t : {&w.where[0], w.airline, &w.type[0], &w.alt[0], &w.speed[0]})
    if (t[0] && f1_text_w(t, F1Font::F8) < f.w)
      turn[n++] = t;
  f1_text(f, 1, y, w.label, w.label_rgb);
  if (w.line[0])
    f1_text(f, 1, y + step, w.line, w.line_rgb);
  else if (n > 0)
    f1_text(f, 1, y + step, turn[at++], kFlLight);
  if (n > at)
    f1_text(f, 1, y + 2 * step, turn[at + s.ms / kFlSkyLineMs % (n - at)], kFlLight);
  if (!w.over)
    return;
  char t[12];
  snprintf(t, sizeof(t), "%us", w.secs);
  fl_sky_right(f, 1 + f1_text_w(w.label, F1Font::F8), f.w, y, t, kFlCyan, F1Font::F8);
  fl_sky_bar(f, s, 0, f.w - 1, 61);
}

inline void fl_sky_text_wide(F1Frame &f, const FlSkyWords &w, const FlScene &s) {
  char secs[12] = "";
  if (w.over)
    snprintf(secs, sizeof(secs), "%us", w.secs);
  const int x = fl_sky_left(f, 1, f.w, 36, w.label, w.label_rgb, F1Font::F12, 6);
  const int x1 = f.w - f1_text_w(secs, F1Font::F8) - 2;
  // A route of two four-letter codes beside a long label takes the small font
  if (x + f1_text_w(w.line, F1Font::F12) <= x1)
    f1_text(f, x, 36, w.line, w.line_rgb, F1Font::F12);
  else
    f1_text(f, x - 4, 39, w.line, w.line_rgb);
  fl_sky_facts(f, w, 1, f.w, w.over ? 50 : 48, kFlLight, 4);
  if (w.over) {
    f1_text(f, f.w, 39, secs, kFlCyan, F1Font::F8, F1Align::RIGHT);
    fl_sky_bar(f, s, 0, f.w - 1, 61);
  } else {
    const int after = fl_sky_left(f, 1, f.w, 56, w.where, kFlWhite, F1Font::F8, 5);
    fl_sky_right(f, after, f.w, 56, w.airline, kFlGrey, F1Font::F8);
  }
}

inline void fl_sky_text_square(F1Frame &f, const FlSkyWords &w, const FlScene &s) {
  const int x1 = f.w - 1, low = w.over ? 114 : 117;
  int x = fl_sky_left(f, 1, f.w, 85, w.label, w.label_rgb, F1Font::F16, 0);
  fl_sky_right(f, x, x1, 90, w.airline, kFlGrey, F1Font::F8);
  x = fl_sky_left(f, 1, f.w, 101, w.line, w.line_rgb, F1Font::F12, 5);
  if (!w.line[0])
    f1_text(f, 1, 104, w.wide, kFlLight);
  else if (!fl_sky_right(f, x, x1, 104, w.wide, kFlLight, F1Font::F8))
    fl_sky_right(f, x, x1, 104, w.type, kFlLight, F1Font::F8);
  x = fl_sky_left(f, 1, f.w, low, w.alt, kFlWhite, F1Font::F8, 4);
  x = fl_sky_left(f, x, f.w, low, w.speed, kFlWhite, F1Font::F8, 3);
  if (!w.over) {
    if (!fl_sky_right(f, x, x1, low, w.where, kFlLight, F1Font::F8))
      fl_sky_right(f, x, x1, low, w.brief, kFlLight, F1Font::F8);
    return;
  }
  char t[16];
  snprintf(t, sizeof(t), "over %us", w.secs);
  fl_sky_right(f, x, x1, low, t, kFlCyan, F1Font::F8);
  fl_sky_bar(f, s, 1, x1 - 1, 124);
}

inline void fl_sky_text_strip(F1Frame &f, const FlSkyWords &w, const FlScene &s) {
  const int x1 = f.w - 2;
  const int x = fl_sky_left(f, 2, x1, 1, w.label, w.label_rgb, F1Font::F16, 5);
  // The airline only where it ends before the route: at 192 wide a long one
  // would run into it
  const int line_w = f1_text_w(w.line, F1Font::F16);
  fl_sky_left(f, x, line_w > 0 ? x1 - line_w - 5 : x1, 6, w.airline, kFlLight, F1Font::F8, 0);
  f1_text(f, x1, 1, w.line, w.line_rgb, F1Font::F16, F1Align::RIGHT);
  char t[24];
  if (w.over)
    snprintf(t, sizeof(t), "Overhead in %u s", w.secs);
  else
    snprintf(t, sizeof(t), "%s", w.where);
  const int x0 = x1 - f1_text_w(t, F1Font::F8);
  f1_text(f, x0, 44, t, w.over ? kFlCyan : kFlWhite);
  fl_sky_facts(f, w, 2, x0 - 8, 44, kFlWhite, 8);
  if (w.over)
    fl_sky_bar(f, s, x1 - 80, x1 - 1, 53);
}

inline void fl_sky(F1Frame &f, const FlScene &s) {
  const bool strip = f.w > 128, square = f.h > 64, small = f.w < 128;
  const FlSkyRows &r = strip ? kFlSkyStrip : square ? kFlSkySquare : small ? kFlSky64 : kFlSkyWide;
  const FlSkyTint &t = fl_sky_tint(s.hour);
  // fl_frame_clear's work, less the rows fl_sky_back paints edge to edge
  f1_rect(f, 0, r.sky, f.w - 1, f.h - 1, 0x000000);
  f.nt = 0;
  fl_sky_back(f, r, t);
  const Plane &p = s.sky->p[s.card];
  const FlSkyArt &art = airline_call(p.call) ? kFlSkyJetArt : kFlSkyPropArt;
  const int y0 = fl_sky_row(p, r, art.h);
  fl_sky_far(f, r, s, y0, art.h);
  fl_sky_plane(f, r, t, art, y0, p, s.ms);
  FlSkyWords w;
  fl_sky_words(w, s, !strip, !small);
  if (strip)
    fl_sky_text_strip(f, w, s);
  else if (square)
    fl_sky_text_square(f, w, s);
  else if (small)
    fl_sky_text64(f, w, s);
  else
    fl_sky_text_wide(f, w, s);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
