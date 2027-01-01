// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Pieces the Flights page's screens share: the small scope an empty sky shows,
// a plane's details as words, and names that keep clear of what is drawn. The
// Radar look itself is flights_scope.h.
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
constexpr uint32_t kFlrPlane = 0x78DCFF, kFlrRing = 0x785000;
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
// once in PSRAM (flr_taken).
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

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
