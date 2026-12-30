// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Night map: the planes over the real roads, water and runways, home in the
// middle. The ground is drawn from the area map's shapes into one still
// picture, again only when home, the map, the size or the zoom changes.
#pragma once

#include "area_map.h"
#include "flights_draw.h"

namespace espn {
namespace flt {

// Kilometers a pixel, closest first. The map zooms out until the card's plane
// is on it: the last holds a plane 80 km away on the smallest screen.
constexpr float kNightZoom[] = {0.2f, 0.28f, 0.4f, 0.56f, 0.8f, 1.2f, 1.8f, 2.7f, 4.6f};
constexpr int kNightZooms = sizeof(kNightZoom) / sizeof(kNightZoom[0]);
constexpr int kNightEdge = 7;    // pixels the card's plane keeps from the edge
constexpr int kNightCloser = 5;  // and this many more before the map zooms back in

// The part of the screen the map gets; the words have the rest.
inline void night_box(const F1Frame &f, int &w, int &h) {
  w = f.w == 256 ? 160 : f.w == 192 ? 118 : f.w;
  h = f.h == 128 ? 92 : f.w == 64 ? 45 : f.w == 128 ? 55 : 64;
}

// The step that shows a plane e, n kilometers from home; `was` is the step
// now, -1 for none.
inline int night_zoom(float e, float n, int w, int h, int was) {
  for (int z = 0; z < kNightZooms - 1; z++) {
    const float keep = (float) (kNightEdge + (z < was ? kNightCloser : 0));
    if (fabsf(e) / kNightZoom[z] <= w * 0.5f - keep && fabsf(n) / kNightZoom[z] <= h * 0.5f - keep)
      return z;
  }
  return kNightZooms - 1;
}

struct NightGround {
  int w{0}, h{0}, zoom{-1};
  const AreaMap *map{nullptr};
  AreaId area;
  uint32_t made{0};
  float lat{0}, lon{0}, radius{0};  // radius: for the rings with no map
  uint16_t px[kLitMost];
};

// Part way from what is there to rgb.
inline void tint(Lit &l, int x, int y, uint32_t rgb, float k) {
  if (x < 0 || y < 0 || x >= l.w || y >= l.h) return;
  uint8_t *p = l.c[y * l.w + x];
  for (int i = 0; i < 3; i++) p[i] = (uint8_t) (p[i] + ((int) (rgb >> (16 - 8 * i) & 255) - p[i]) * k);
}
// A soft line, its light shared between the two pixels it passes between.
inline void night_lines(Lit &l, const AreaMap &m, AreaKind kind, int rank, const AreaView &v, uint32_t rgb) {
  m.each(kind, AreaForm::LINE, [&](const AreaShape &s) {
    if (rank != 0 && s.rank != rank) return;
    for (int i = 1; i < s.n; i++) {
      float x0 = v.x(s.e(i - 1)), y0 = v.y(s.no(i - 1)), x1 = v.x(s.e(i)), y1 = v.y(s.no(i));
      if (!area_clip(x0, y0, x1, y1, (float) v.w, (float) v.h)) continue;
      const float dx = x1 - x0, dy = y1 - y0;
      const bool flat = fabsf(dx) >= fabsf(dy);
      const int steps = (int) ceilf(std::max(fabsf(dx), fabsf(dy)));
      for (int q = 0; q <= steps; q++) {
        const float t = steps ? (float) q / steps : 0, x = x0 + dx * t - 0.5f, y = y0 + dy * t - 0.5f;
        const float at = flat ? y : x, lo = floorf(at), part = at - lo;
        const int a = (int) lo, b = (int) lroundf(flat ? x : y);
        for (int side = 0; side < 2; side++) {
          const float k = std::min(1.0f, 1.25f * (side ? part : 1 - part));
          const int px = flat ? b : a + side, py = flat ? a + side : b;
          if (px < v.w && py < v.h) tint(l, px, py, rgb, k);
        }
      }
    }
  });
}

inline void night_draw_ground(Lit &l, const AreaMap &m, const AreaView &v) {
  fill(l, 0);
  for (int y = 0; y < v.h; y++) for (int x = 0; x < v.w; x++) put(l, x, y, 0x040A12);
  area_fill(m, AreaKind::WATER, v, [&](int x, int y) { put(l, x, y, 0x08264E); });
  night_lines(l, m, AreaKind::RIVER, 0, v, 0x0A2448);
  // Small roads only from close up: farther out they run together
  if (v.km_px < 0.3f) night_lines(l, m, AreaKind::ROAD, 4, v, 0x2A1A08);
  if (v.km_px < 0.5f) night_lines(l, m, AreaKind::ROAD, 3, v, 0x3E260C);
  night_lines(l, m, AreaKind::ROAD, 2, v, v.km_px < 1 ? 0x6E4414 : 0x4A2C0E);
  night_lines(l, m, AreaKind::ROAD, 1, v, v.km_px < 1 ? 0xB06A1E : 0x8A5418);
  m.each(AreaKind::RUNWAY, AreaForm::LINE, [&](const AreaShape &s) {
    if (s.n != 2 || (s.rank > 1 && v.km_px > 0.5f)) return;
    float x0 = v.x(s.e(0)), y0 = v.y(s.no(0)), x1 = v.x(s.e(1)), y1 = v.y(s.no(1));
    if (!area_clip(x0, y0, x1, y1, (float) v.w, (float) v.h)) return;
    const int steps = std::max(1, (int) ceilf(std::max(fabsf(x1 - x0), fabsf(y1 - y0))));
    for (int q = 0; q <= steps; q++) {
      const int x = (int) (x0 + (x1 - x0) * q / steps), y = (int) (y0 + (y1 - y0) * q / steps);
      if (x < v.w && y < v.h) put(l, x, y, s.rank == 1 ? 0xD8E4F4 : 0x8C98A8);
    }
  });
  // The ground fades out where the map ends
  const float fade = 6 * v.km_px;
  for (int y = 0; y < v.h; y++) for (int x = 0; x < v.w; x++) {
    const float e = v.e + (x + 0.5f - v.w * 0.5f) * v.km_px, n = v.n - (y + 0.5f - v.h * 0.5f) * v.km_px;
    const float k = std::min(m.reach_e() - fabsf(e), m.reach_n() - fabsf(n)) / fade;
    if (k >= 1) continue;
    uint8_t *p = l.c[y * l.w + x];
    for (int i = 0; i < 3; i++) p[i] = (uint8_t) (p[i] * std::max(0.0f, k));
  }
}

// The words: under the map, or beside it on a wide screen.
inline void night_words(F1Frame &f, const FlScene &s, int mw, int mh) {
  if (f.w == 128 && f.h == 64) { bar(f, s); return; }
  const Plane &p = s.sky->p[s.card];
  const bool big = f.w == 256;
  FlrWords w = flr_words(s, big);
  if (mw < f.w) f1_rect(f, mw, 0, f.w - 1, f.h - 1, 0);
  else f1_rect(f, 0, mh, f.w - 1, f.h - 1, 0);
  if (f.w == 64) {
    f1_text(f, 1, 46, w.label, kFlGold);
    vr(f, 56, 48, p);
    flr_small_text(f, 1, 55, w.sub, kFlWhite);
  } else if (f.h == 128) {
    f1_text(f, 1, 94, w.label, kFlGold, F1Font::F16);
    f1_text(f, 127, 97, w.sub, kFlWhite, flr_fit(w.sub, 124 - f1_text_w(w.label, F1Font::F16), F1Font::F12), F1Align::RIGHT);
    vr(f, 1, 114, p); flr_tight(w.alt); f1_text(f, vrate_dir(p.vrate_fpm) ? 11 : 1, 112, w.alt, kFlWhite);
    f1_text(f, 127, 112, w.type, kFlLight, F1Font::F8, F1Align::RIGHT);
    f1_text(f, 1, 120, w.where, w.last_rgb);
    f1_text(f, 127, 120, w.speed, kFlLight, F1Font::F8, F1Align::RIGHT);
  } else {
    const int x = mw + 6, room = f.w - x;
    f1_rect(f, mw + 1, 1, mw + 2, 62, tone(p));
    f1_text(f, x, 0, w.label, kFlGold, flr_fit(w.label, room, F1Font::F16));
    f1_text(f, x, 16, w.sub, kFlWhite, flr_fit(w.sub, room, big ? F1Font::F16 : F1Font::F12));
    flr_small_text(f, x, 33, w.type, kFlLight);
    vr(f, x, 45, p); f1_text(f, vrate_dir(p.vrate_fpm) ? x + 10 : x, 43, w.alt, kFlWhite);
    if (big) {
      if (x + 10 + f1_text_w(w.alt, F1Font::F8) + 4 + f1_text_w(w.speed, F1Font::F8) > f.w) flr_tight(w.speed);
      f1_text(f, f.w - 1, 43, w.speed, kFlLight, F1Font::F8, F1Align::RIGHT);
    } else if (w.overhead) snprintf(w.where, sizeof(w.where), "Over in %ds", w.secs);  // 12 letters fit
    f1_text(f, x, 54, w.where, w.last_rgb);
  }
}

inline void night(F1Frame &f, const FlScene &s) {
  static NightGround *g = nullptr;  // main loop only, as lit() is
  Lit &l = *lit(f);
  if (g == nullptr) g = new (psram_alloc(sizeof(NightGround))) NightGround;
  int mw, mh; night_box(f, mw, mh);
  float e[kSkyMax], n[kSkyMax];  // km from home
  for (int i = 0; i < s.sky->n; i++) {
    const Plane &p = s.sky->p[i]; const float a = fl_rad(p.brg_deg);
    e[i] = p.dist_km * sinf(a); n[i] = p.dist_km * cosf(a);
  }
  const bool mapped = s.map != nullptr && s.map->ok() && std::isfinite(s.home_lat) && std::isfinite(s.home_lon);
  const AreaMap *m = mapped ? s.map : nullptr;
  const bool same = g->w == f.w && g->h == f.h && g->map == m &&
                    (m == nullptr ? g->radius == s.radius_km : (g->area == m->id() && g->made == m->made() && g->lat == s.home_lat && g->lon == s.home_lon));
  const int zoom = night_zoom(e[s.card], n[s.card], mw, mh, same ? g->zoom : -1);
  const float km = kNightZoom[zoom];
  AreaView v{0, 0, km, mw, mh};
  if (m != nullptr) v.e = m->east(s.home_lon), v.n = m->north(s.home_lat);
  if (!same || zoom != g->zoom) {
    if (m != nullptr) night_draw_ground(l, *m, v);
    else {  // no map yet: a ring each quarter of the way out
      fill(l, 0);
      const float step = s.radius_km / 4 / km;
      for (int y = 0; y < mh; y++) for (int x = 0; x < mw; x++) {
        const float d = hypotf(x + 0.5f - mw * 0.5f, y + 0.5f - mh * 0.5f), q = roundf(d / step);
        if (q >= 1 && q <= 4 && fabsf(d - q * step) <= 0.5f) put(l, x, y, 0x142030);
      }
    }
    for (int i = 0; i < f.w * f.h; i++) g->px[i] = f1_565((uint32_t) l.c[i][0] << 16 | (uint32_t) l.c[i][1] << 8 | l.c[i][2]);
    g->w = f.w; g->h = f.h; g->zoom = zoom; g->map = m; g->radius = s.radius_km;
    if (m != nullptr) g->area = m->id(), g->made = m->made(), g->lat = s.home_lat, g->lon = s.home_lon;
  }
  for (int i = 0; i < f.w * f.h; i++) {
    const uint16_t c = g->px[i];
    l.c[i][0] = c >> 8 & 0xF8; l.c[i][1] = c >> 3 & 0xFC; l.c[i][2] = c << 3 & 0xF8;
  }
  // Town lights, about one in three of them twinkling
  if (m != nullptr) area_points(*m, AreaKind::LIGHT, v, [&](int x, int y, uint8_t rank) {
    if (rank < 2 && km > 0.3f) return;
    const uint32_t h = hash(x, y);
    const float k = h % 3 ? 0.55f : 0.5f + 0.4f * sinf(s.ms / 1270.0f + (h >> 8 & 63) * 0.1f);
    add(l, x, y, rank > 2 ? 0xA07838 : 0x644A20, k);
  });
  auto X = [&](int i) { return mw * 0.5f + e[i] / km; };
  auto Y = [&](int i) { return mh * 0.5f - n[i] / km; };
  const float grow = f.w == 64 ? 0.85f : f.h == 128 ? 1.2f : 1.0f;
  // The nearest planes get a picture. One that would lie over another is a
  // point of light.
  bool drawn[kSkyMax] = {}; drawn[s.card] = true;
  for (int i = 0; i < s.sky->n; i++) {
    if (i == s.card) continue;
    drawn[i] = true;
    for (int j = 0; j < s.sky->n; j++)
      if (j != i && (j == s.card || (j < i && drawn[j])) && hypotf(X(i) - X(j), Y(i) - Y(j)) < (j == s.card ? 11 : 9) * grow) { drawn[i] = false; break; }
  }
  for (int i = s.sky->n - 1; i >= -1; i--) {
    const int k = i < 0 ? s.card : i; if (i == s.card) continue;
    const Plane &p = s.sky->p[k];
    if (!std::isfinite(p.track) || !drawn[k]) continue;
    const float len = std::min(30.0f, 8 + 0.06f * (std::isfinite(p.gs_kt) ? p.gs_kt : 100)), dx = sinf(fl_rad(p.track)), dy = -cosf(fl_rad(p.track));
    for (float q = k == s.card ? 8 : 5; q < len; q += 1) add(l, X(k) - dx * q, Y(k) - dy * q, rgb_of(s, k), 0.55f * (1 - q / len));
  }
  show(f, l); f.nt = 0;
  home(f, mw / 2, mh / 2);
  for (int i = s.sky->n - 1; i >= 0; i--) if (i != s.card) {
    if (drawn[i]) icon(f, X(i), Y(i), s.sky->p[i], rgb_of(s, i), kIcon * grow, s.ms);
    else f1_rect(f, (int) X(i), (int) Y(i), (int) X(i) + 1, (int) Y(i) + 1, rgb_of(s, i));
  }
  icon(f, X(s.card), Y(s.card), s.sky->p[s.card], kFlGold, kBigIcon * grow, s.ms);
  night_words(f, s, mw, mh);
}

}  // namespace flt
}  // namespace espn
