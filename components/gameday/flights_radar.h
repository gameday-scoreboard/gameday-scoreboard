// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's radar look: a scope around home, north up, with every
// plane where it is, and the details of the one the look is about beside or
// under it. That one is gold with a ring round it, the others light blue, an
// emergency red.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <new>

#include "flights_scene.h"
#include "psram.h"

// Built for size, as flights.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr uint32_t kFlrTurnMs = 4000;  // one turn of the sweep
constexpr uint32_t kFlrPlane = 0x78DCFF, kFlrRing = 0x785000, kFlrNorth = 0x008C3C, kFlrScale = 0x007834;
constexpr int kFlrTrail = 10;  // pixels from a plane's centre to its trail's end
constexpr int kFlrEdge = 5;  // a plane's centre stays this far inside the outer ring, so all of its mark does

struct FlrScope {
  int cx, cy, r;
  int ring;  // the radius of the ring round the gold plane
};

// ---- The scope -------------------------------------------------------------

// The rings at the radius and half of it, the cross hairs, and the sweep
// turning clockwise with its tail fading over the 60 degrees behind it.
inline void flr_scope(F1Frame &f, const FlrScope &sc, uint32_t ms) {
  const float a = fl_rad((float) (ms % kFlrTurnMs) * 360.0f / kFlrTurnMs);
  const float sx = sinf(a), sy = -cosf(a);
  const int r = sc.r, half = r / 2;
  auto on_ring = [](int d, int q) { return d <= q * q + q && d >= q * q - q + 1; };
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++) {
      const int d = x * x + y * y;
      if (d > r * r + r)
        continue;
      int g = on_ring(d, r) ? 70 : on_ring(d, half) ? 50 : x == 0 || y == 0 ? 30 : 0;
      // How far along the sweep the pixel is, and how far behind it
      const float along = x * sx + y * sy, behind = x * sy - y * sx;
      if (along > 0 && behind > -0.5f && behind < along * 1.732f)
        g += behind < 0.5f ? 110 : (int) (90.0f * (1.0f - behind / (along * 1.732f)));
      if (g > 0)
        f1_px(f, sc.cx + x, sc.cy + y, (uint32_t) g << 8 | (uint32_t) (g * 7 / 16));
    }
}

inline void flr_at(const FlrScope &sc, const FlScene &s, const Plane &p, int &x, int &y) {
  float d = s.radius_km > 0 ? p.dist_km / s.radius_km * sc.r : 0;
  if (d > sc.r - kFlrEdge)
    d = (float) (sc.r - kFlrEdge);
  x = sc.cx + (int) lroundf(d * sinf(fl_rad(p.brg_deg)));
  y = sc.cy - (int) lroundf(d * cosf(fl_rad(p.brg_deg)));
}

// A plane from above, its nose along its track to the nearest eighth of a
// turn, and a trail straight back along the track itself. One that sends no
// track is a dot.
inline void flr_plane(F1Frame &f, const FlrScope &sc, int x, int y, float track, uint32_t rgb) {
  static const uint8_t kMark[2][7] = {
      {0b0001000, 0b0001000, 0b0011100, 0b0111110, 0b0001000, 0b0001000, 0b0011100},   // north
      {0b0000001, 0b0000010, 0b0111100, 0b0001100, 0b0110100, 0b0010100, 0b0000000}};  // northeast
  const float t = fl_wrap360(track);
  if (!std::isfinite(t)) {
    f1_disc(f, x, y, 1, rgb);
    return;
  }
  const float dx = sinf(fl_rad(t)), dy = -cosf(fl_rad(t));
  for (int i = 4; i <= kFlrTrail; i++) {
    const int tx = x - (int) lroundf(dx * i), ty = y - (int) lroundf(dy * i);
    const int ox = tx - sc.cx, oy = ty - sc.cy;
    if (ox * ox + oy * oy < sc.r * sc.r - sc.r)  // not over the outer ring
      f1_px(f, tx, ty, f1_dim(rgb, (uint32_t) (150 - i * 11)));
  }
  const int eighth = (int) ((t + 22.5f) / 45.0f) % 8;
  for (int j = 0; j < 7; j++)
    for (int i = 0; i < 7; i++)
      if (kMark[eighth % 2][j] >> (6 - i) & 1) {
        int px = i - 3, py = j - 3;
        for (int q = eighth / 2; q > 0; q--) {  // a quarter turn clockwise
          const int was = px;
          px = -py;
          py = was;
        }
        f1_px(f, x + px, y + py, rgb);
      }
}

inline uint32_t flr_rgb(const FlScene &s, uint8_t i) {
  return s.sky->p[i].emergency ? kFlRed : i == s.card ? kFlGold : kFlrPlane;
}

// Every plane, the nearest over the ones farther out, then home, and the
// gold one over them all.
inline void flr_planes(F1Frame &f, const FlrScope &sc, const FlScene &s) {
  int x, y;
  for (int i = s.sky->n - 1; i >= 0; i--) {
    if (i == s.card)
      continue;
    flr_at(sc, s, s.sky->p[i], x, y);
    flr_plane(f, sc, x, y, s.sky->p[i].track, flr_rgb(s, (uint8_t) i));
  }
  f1_rect(f, sc.cx - 1, sc.cy - 1, sc.cx + 1, sc.cy + 1, kFlWhite);
  flr_at(sc, s, s.sky->p[s.card], x, y);
  f1_disc(f, x, y, sc.ring, kFlrRing, true);
  flr_plane(f, sc, x, y, s.sky->p[s.card].track, flr_rgb(s, s.card));
}

// ---- Names on the big scope ------------------------------------------------

struct FlrBox {
  int x0, y0, x1, y1;
};

// What a name on the scope keeps clear of: home, the planes, their trails
// and the names already there. The corners come in any order. 1,172 B, too
// much for the loop task's stack once kF1Texts went to 40, so it is made
// once in PSRAM (flr_taken) and only the 128x128 scope ever makes it.
struct FlrTaken {
  FlrBox b[1 + 2 * kSkyMax + kF1Texts];
  uint8_t n{0};
  void add(int xa, int ya, int xb, int yb) {
    if (n < sizeof(b) / sizeof(b[0]))
      b[n++] = {xa < xb ? xa : xb, ya < yb ? ya : yb, xa < xb ? xb : xa, ya < yb ? yb : ya};
  }
};

// A small text at x, y if it is on the screen above `bottom` and clear of
// everything there, on black so the scope's lines don't run through it.
inline bool flr_name(F1Frame &f, FlrTaken &taken, int x, int y, int bottom, const char *s, uint32_t rgb) {
  const int x1 = x + f1_text_w(s, F1Font::F8) - 1, y1 = y + f1_cell_h(F1Font::F8) - 1;
  if (x < 0 || y < 0 || x1 >= f.w || y1 >= bottom || f.nt >= kF1Texts)
    return false;
  for (uint8_t i = 0; i < taken.n; i++) {
    const FlrBox &b = taken.b[i];
    if (x <= b.x1 + 1 && x1 >= b.x0 - 1 && y <= b.y1 && y1 >= b.y0)
      return false;
  }
  f1_rect(f, x, y, x1, y1, 0x000000);
  f1_text(f, x, y, s, rgb);
  taken.add(x, y, x1, y1);
  return true;
}

// The scope's box list, emptied for a frame. Only the loop task draws the
// Flights page (gd_fl_draw in pages/flights.yaml), so one list serves every
// frame.
inline FlrTaken &flr_taken() {
  static FlrTaken *taken = nullptr;
  if (taken == nullptr)
    taken = new (psram_alloc(sizeof(FlrTaken))) FlrTaken();
  taken->n = 0;
  return *taken;
}

// North, the rings' distances, and the planes' names, the gold one's first
// and then the nearest. One that has no room beside, under or over its
// plane is left out.
inline void flr_names(F1Frame &f, const FlrScope &sc, const FlScene &s, int bottom) {
  FlrTaken &taken = flr_taken();
  int x, y;
  taken.add(sc.cx - 1, sc.cy - 1, sc.cx + 1, sc.cy + 1);
  for (uint8_t i = 0; i < s.sky->n; i++) {
    flr_at(sc, s, s.sky->p[i], x, y);
    const int r = i == s.card ? sc.ring : 3;
    taken.add(x - r, y - r, x + r, y + r);
    const float t = fl_rad(fl_wrap360(s.sky->p[i].track));
    if (std::isfinite(t))
      taken.add(x, y, x - (int) lroundf(sinf(t) * kFlrTrail), y + (int) lroundf(cosf(t) * kFlrTrail));
  }
  flr_name(f, taken, sc.cx - 2, 0, bottom, "N", kFlrNorth);
  const double out = s.metric ? s.radius_km : s.radius_km / kKmPerMi;
  char t[16];
  snprintf(t, sizeof(t), "%ld", lround(out));
  if (flr_name(f, taken, sc.cx + sc.r + 3, sc.cy - 8, bottom, t, kFlrScale))
    flr_name(f, taken, sc.cx + sc.r + 3, sc.cy, bottom, s.metric ? "km" : "mi", kFlrScale);
  snprintf(t, sizeof(t), lround(out) % 2 ? "%.1f" : "%.0f", lround(out) / 2.0);
  flr_name(f, taken, sc.cx + sc.r / 2 + 1, sc.cy + 1, bottom, t, kFlrScale);

  for (int k = -1; k < s.sky->n; k++) {
    const uint8_t i = k < 0 ? s.card : (uint8_t) k;
    const Plane &p = s.sky->p[i];
    if (k == s.card || (p.call[0] == '\0' && p.reg[0] == '\0'))
      continue;
    const char *name = plane_label(p);
    const int w = f1_text_w(name, F1Font::F8), gap = i == s.card ? sc.ring + 3 : 5;
    const uint32_t rgb = i == s.card || p.emergency ? flr_rgb(s, i) : kFlGrey;
    flr_at(sc, s, p, x, y);
    const int right = x + gap, left = x - gap - w + 1;
    const int at[8][2] = {{right, y - 4}, {left, y - 4}, {right, y - 8}, {right, y + 1}, {left, y - 8}, {left, y + 1},
                          {x - w / 2, y + gap}, {x - w / 2, y - gap - 7}};
    for (const auto &xy : at)
      if (flr_name(f, taken, xy[0], xy[1], bottom, name, rgb))
        break;
  }
}

// ---- The details -----------------------------------------------------------

struct FlrWords {
  const char *label;
  uint32_t label_rgb, sub_rgb, last_rgb;
  // The route, the registration when there is none, or the type when that
  // only repeats the label; `type` is then empty
  char sub[24];
  char type[24];
  char alt[16], speed[16];
  bool overhead;
  int secs;
  char where[24];
};

inline FlrWords flr_words(const FlScene &s, bool wide = false) {
  const Plane &p = s.sky->p[s.card];
  FlrWords w{};
  w.label = plane_label(p);
  w.label_rgb = p.emergency ? kFlRed : kFlWhite;
  plane_type_name(w.type, sizeof(w.type), p.type, wide);
  if (s.route != nullptr) {
    w.sub_rgb = kFlGold;
    snprintf(w.sub, sizeof(w.sub), "%s > %s", s.route->from, s.route->to);
  } else if (p.reg[0] != '\0' && strcmp(w.label, p.reg) != 0) {  // a private plane's callsign is often the same
    w.sub_rgb = kFlGrey;
    snprintf(w.sub, sizeof(w.sub), "%s", p.reg);
  } else {
    w.sub_rgb = kFlLight;
    memcpy(w.sub, w.type, sizeof(w.sub));
    w.type[0] = '\0';
  }
  alt_text(w.alt, sizeof(w.alt), p, s.metric);
  speed_text(w.speed, sizeof(w.speed), p.ground ? NAN : p.gs_kt, s.metric);
  w.overhead = cpa_overhead(s.cpa);
  w.secs = w.overhead ? (int) lroundf(s.cpa.secs) : 0;
  w.last_rgb = w.overhead ? kFlCyan : kFlWhite;
  if (w.overhead)
    snprintf(w.where, sizeof(w.where), "Overhead in %d s", w.secs);
  else
    where_text(w.where, sizeof(w.where), p, s.metric);
  return w;
}

// "1,875 ft" as "1,875ft"
inline void flr_tight(char *s) {
  char *to = s;
  for (; *s; s++)
    if (*s != ' ')
      *to++ = *s;
  *to = '\0';
}

// Small text without the pixel f1_text puts between the letters of one with
// a "-7" in it: "737-700" is a name, and the wide spacing would run it off.
inline void flr_small_text(F1Frame &f, int x, int y, const char *s, uint32_t rgb) {
  const uint8_t was = f.nt;
  f1_text(f, x, y, s, rgb);
  if (f.nt > was)
    f.t[was].space = 0;
}

// The biggest font up to `font` that fits the text in `room` pixels.
inline F1Font flr_fit(const char *s, int room, F1Font font) {
  while (font != F1Font::F8 && f1_text_w(s, font) > room)
    font = (F1Font) ((uint8_t) font - 1);
  return font;
}

// 64x64: the label and the seconds to overhead (or how far), then the route.
inline void flr_small(F1Frame &f, const FlScene &s) {
  FlrWords w = flr_words(s);
  const Plane &p = s.sky->p[s.card];
  f1_rect(f, 0, 46, 63, 46, kFlDim);
  f1_text(f, 1, 47, w.label, w.label_rgb);
  char t[16];
  if (w.overhead)
    snprintf(t, sizeof(t), "%ds", w.secs);
  else
    dist_text(t, sizeof(t), p.dist_km, s.metric);
  flr_tight(t);
  if (1 + f1_text_w(w.label, F1Font::F8) + 2 + f1_text_w(t, F1Font::F8) > 63)  // "SWA1555A 2.4mi"
    snprintf(t, sizeof(t), "%ld%s", lroundf(s.metric ? p.dist_km : p.dist_km / kKmPerMi), s.metric ? "km" : "mi");
  f1_text(f, 63, 47, t, w.last_rgb, F1Font::F8, F1Align::RIGHT);
  flr_small_text(f, 1, 56, w.sub, w.sub_rgb);
}

// 128x64: the right half.
inline void flr_wide(F1Frame &f, const FlScene &s) {
  FlrWords w = flr_words(s);
  f1_rect(f, 64, 0, 64, 63, kFlDim);
  const F1Font font = flr_fit(w.label, 61, F1Font::F16);
  f1_text(f, 67, font == F1Font::F16 ? 0 : 2, w.label, w.label_rgb, font);
  f1_text(f, 67, 16, w.sub, w.sub_rgb, flr_fit(w.sub, 61, F1Font::F12));
  flr_small_text(f, 67, 29, w.type, kFlLight);
  const int y = w.type[0] != '\0' ? 38 : 33;
  f1_text(f, 67, y, w.alt, kFlWhite);
  f1_text(f, 67, y + 9, w.speed, kFlWhite);
  if (w.overhead)
    snprintf(w.where, sizeof(w.where), "Over in %ds", w.secs);  // 12 letters fit
  f1_text(f, 67, 56, w.where, w.last_rgb);
}

// An airliner from the side, 46 by 15, for a flight of an airline we know.
inline void flr_airliner(F1Frame &f, int x, int y) {
  constexpr uint32_t kBody = 0xEBEBF0;
  f1_rect(f, x + 2, y + 5, x + 40, y + 9, kBody);
  f1_rect(f, x, y + 6, x + 43, y + 8, kBody);
  f1_rect(f, x + 44, y + 7, x + 45, y + 7, kBody);
  for (int i = 0; i < 6; i++) {
    f1_rect(f, x, y + i, x + 2 + i, y + i, kFlGold);                // the tail
    f1_rect(f, x + 18 - i, y + 9 + i, x + 26 - 2 * i, y + 9 + i, 0xA0A0A8);  // the wing
  }
  for (int i = 10; i < 38; i += 3)
    f1_px(f, x + i, y + 6, 0x283C5A);
}

// 256x64 and 192x64 (three modules in a row): a card right of the scope, out
// to the screen's right edge. The card on 192x64 is 64 pixels narrower, so
// what doesn't fit there is left out: the airliner, then the speed, the
// plane's type and the next plane.
inline void flr_strip(F1Frame &f, const FlScene &s) {
  FlrWords w = flr_words(s, true);
  const Plane &p = s.sky->p[s.card];
  const int right = f.w - 2;
  f1_rect(f, 66, 0, 66, 63, kFlDim);
  f1_text(f, 70, 1, w.label, w.label_rgb, F1Font::F16);
  const char *airline = p.call[0] ? airline_short(p.call) : nullptr;
  // The second line's room: 132 on the strip as it always was, else to the
  // edge, or to the airliner when there's one
  int sub_w = f.w >= 256 ? 132 : right - 70;
  if (airline != nullptr) {
    const int ax = 76 + f1_text_w(w.label, F1Font::F16);
    f1_text(f, ax, 5, airline, kFlGrey);
    if (f.w >= 256 || ax + f1_text_w(airline, F1Font::F8) + 4 <= f.w - 50) {
      flr_airliner(f, f.w - 50, 17);
      if (f.w < 256)
        sub_w = f.w - 50 - 74;
    }
  }
  f1_text(f, 70, 18, w.sub, w.sub_rgb, flr_fit(w.sub, sub_w, F1Font::F16));

  char t[40];
  snprintf(t, sizeof(t), "%s%s%s", w.alt, w.alt[0] && w.speed[0] ? "  " : "", w.speed);
  if (w.type[0] != '\0') {
    auto room = [&]() { return right - 70 - 6 - f1_text_w(t, F1Font::F8); };
    if (f1_text_w(w.type, F1Font::F12) > room())
      plane_type_name(w.type, sizeof(w.type), p.type, false);
    if (f1_text_w(w.type, F1Font::F12) > room() && w.alt[0] != '\0')
      snprintf(t, sizeof(t), "%s", w.alt);
    f1_text(f, right, 40, t, kFlWhite, F1Font::F8, F1Align::RIGHT);
    if (f1_text_w(w.type, F1Font::F12) <= room())
      f1_text(f, 70, 37, w.type, kFlLight, F1Font::F12);
  } else {
    f1_text(f, 70, 37, t, kFlWhite, F1Font::F12);
  }

  f1_text(f, 70, 51, w.where, w.last_rgb, F1Font::F12);
  if (s.sky->n > 1) {
    snprintf(t, sizeof(t), "next %s", plane_label(s.sky->p[s.card == 0 ? 1 : 0]));
    if (70 + f1_text_w(w.where, F1Font::F12) + 6 <= right - f1_text_w(t, F1Font::F8))
      f1_text(f, right, 54, t, kFlGrey, F1Font::F8, F1Align::RIGHT);
  }
}

// 128x128: the bottom 34 rows.
inline void flr_square(F1Frame &f, const FlScene &s) {
  FlrWords w = flr_words(s);
  const Plane &p = s.sky->p[s.card];
  f1_rect(f, 0, 93, 127, 93, kFlDim);
  f1_text(f, 1, 94, w.label, w.label_rgb, F1Font::F16);
  const int x = 1 + f1_text_w(w.label, F1Font::F16) + 5;
  const F1Font font = flr_fit(w.sub, 128 - x, F1Font::F12);
  f1_text(f, x, font == F1Font::F12 ? 97 : 100, w.sub, w.sub_rgb, font);
  flr_tight(w.alt);
  flr_tight(w.speed);
  if (strlen(w.type) + strlen(w.alt) + strlen(w.speed) > 23)  // 25 letters fit, two of them spaces
    snprintf(w.type, sizeof(w.type), "%s", p.type);
  char t[64];
  snprintf(t, sizeof(t), "%s%s%s%s%s", w.type, w.type[0] && w.alt[0] ? " " : "", w.alt,
           (w.type[0] || w.alt[0]) && w.speed[0] ? " " : "", w.speed);
  flr_small_text(f, 1, 111, t, kFlLight);
  f1_text(f, 1, 120, w.where, w.last_rgb);
}

inline void fl_radar(F1Frame &f, const FlScene &s) {
  fl_frame_clear(f);
  const bool square = f.w == 128 && f.h == 128;
  const FlrScope sc = square       ? FlrScope{64, 46, 44, 6}
                      : f.w == 64  ? FlrScope{32, 22, 21, 5}
                      : f.w == 128 ? FlrScope{31, 32, 30, 5}
                                   : FlrScope{32, 32, 30, 5};
  flr_scope(f, sc, s.ms);
  if (square) {
    flr_square(f, s);
    flr_names(f, sc, s, 93);
  } else if (f.w == 64) {
    flr_small(f, s);
  } else if (f.w == 128) {
    flr_wide(f, s);
  } else {  // 256x64, or 192x64
    flr_strip(f, s);
  }
  flr_planes(f, sc, s);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
