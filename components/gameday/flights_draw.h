// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What the Flights looks draw with: the planes, the radar's rings, and a canvas
// that adds light up before it becomes the frame. Shared: a change here shows in
// every look that uses it.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

#include "flights_planes.h"
#include "flights_radar.h"
#include "psram.h"

namespace espn {
namespace flt {

constexpr uint32_t UP = 0x38D860, DOWN = 0x3C96FF, LEVEL = 0x9AA6B4, RINGC = 0x1C2C40, RING2 = 0x142030;
inline uint32_t mix(uint32_t a, uint32_t b, float k) {
  auto c = [&](int s) { return (uint32_t) ((a >> s & 255) * (1 - k) + (b >> s & 255) * k); };
  return c(16) << 16 | c(8) << 8 | c(0);
}
inline uint32_t tone(const Plane &p) { int v = vrate_dir(p.vrate_fpm); return p.emergency ? kFlRed : v > 0 ? UP : v < 0 ? DOWN : LEVEL; }
inline uint32_t rgb_of(const FlScene &s, int i) { return i == s.card ? kFlGold : tone(s.sky->p[i]); }
inline bool heavy(const Plane &p) { return !strncmp(p.type, "B77", 3) || !strncmp(p.type, "B78", 3) || !strncmp(p.type, "A35", 3) || !strncmp(p.type, "A38", 3); }

// ---- The planes: shaded pictures of solid models, turned, sized and tinted -----
enum : uint8_t { AIRLINER, SMALL, HELI };
inline uint8_t kind_of(const Plane &p) {
  static const char *const kHeli[] = {"B06", "B407", "B412", "B429", "AS50", "AS55", "EC20", "EC30", "EC35", "EC45", "EC55", "A109", "A139", "A169", "R22", "R44", "R66", "S76", "S92", "H60", "B505", "B212", "UH1", "H64", "H47"};
  static const char *const kSmall[] = {"C15", "C17", "C18", "C20", "C21", "P28", "PA", "SR2", "BE3", "BE5", "BE9", "BE2", "B350", "DA4", "DA2", "M20", "RV", "PC12", "PC7", "AA5", "DH8", "AT7", "AT4", "C30J", "C130", "TBM", "P46"};
  if (!strcmp(p.type, "C17")) return AIRLINER;  // the big Air Force one, not a Cessna 17x
  for (auto *k : kHeli) if (!strcmp(p.type, k)) return HELI;
  for (auto *k : kSmall) if (!strncmp(p.type, k, strlen(k))) return SMALL;
  // No type sent: an N-number for a call sign is nearly always somebody's own small plane
  return p.type[0] == 0 && p.call[0] == 'N' && p.call[1] >= '0' && p.call[1] <= '9' ? SMALL : AIRLINER;
}
inline void blend(F1Frame &f, int x, int y, uint32_t rgb, float k) {
  if (x < 0 || y < 0 || x >= f.w || y >= f.h) return;
  uint16_t &v = f.px[y * (f.stride > 0 ? f.stride : f.w) + x];
  v = f1_565(mix((uint32_t) (v >> 8 & 0xF8) << 16 | (uint32_t) (v >> 3 & 0xFC) << 8 | (uint32_t) (v << 3 & 0xF8), rgb, std::min(1.0f, k)));
}
// lum 128 is the tint itself, brighter goes to white: the body reads white, the wings carry the color
inline uint32_t shade(uint32_t rgb, float lum) { return lum <= 128 ? mix(0, rgb, lum / 128) : mix(rgb, 0xFFFFFF, (lum - 128) / 127); }
inline void picture(F1Frame &f, const uint8_t *L, const uint8_t *A, int tw, int th, float cx, float cy, float c, float s, float scale, uint32_t rgb, float squash, bool shadow) {
  const int r = (int) (tw * 0.52f * scale) + 1; const float inv = 1 / scale; const int far = (r + 1) * (r + 1);  // nothing of a plane is in the corners
  for (int y = (int) cy - r; y <= (int) cy + r; y++) for (int x = (int) cx - r; x <= (int) cx + r; x++) {
    if (x < 0 || y < 0 || x >= f.w || y >= f.h) continue;
    if ((x - (int) cx) * (x - (int) cx) + (y - (int) cy) * (y - (int) cy) > far) continue;
    int a = 0, l = 0;
    if (shadow) {
      const float dx = (x - cx) * inv, dy = (y - cy) * inv / squash, u = dx * c + dy * s + tw / 2.0f, v = -dx * s + dy * c + th / 2.0f;
      if (u >= 0 && v >= 0 && u < tw && v < th && A[(int) v * tw + (int) u] > 40) blend(f, x, y, 0, 0.8f);
      continue;
    }
    for (int q = 0; q < 9; q++) {
      const float dx = (x - cx + (q % 3 - 1) * 0.333f) * inv, dy = (y - cy + (q / 3 - 1) * 0.333f) * inv / squash;
      const float u = dx * c + dy * s + tw / 2.0f, v = -dx * s + dy * c + th / 2.0f;
      if (u < 0 || v < 0 || u >= tw || v >= th) continue;
      const int i = (int) v * tw + (int) u; a += A[i]; l += L[i] * A[i] / 255;
    }
    if (a < 60) continue;
    blend(f, x, y, shade(rgb, l * 255.0f / a), a / 2295.0f * 1.35f);
  }
}
// From the side, nose to the right unless flipped.
inline void side(F1Frame &f, float cx, float cy, uint8_t kind, uint32_t rgb, float len, bool flip) {
  const uint8_t *L = kFtSideL + kind * 64 * 32, *A = kFtSideA + kind * 64 * 32; const float inv = 62 / len; const int r = (int) (len / 2) + 2;
  for (int y = (int) cy - r / 2 - 2; y <= (int) cy + r / 2 + 2; y++) for (int x = (int) cx - r; x <= (int) cx + r; x++) {
    int a = 0, l = 0;
    for (int q = 0; q < 16; q++) {
      const float dx = (x - cx + (q % 4 - 1.5f) * 0.25f) * inv, u = (flip ? -dx : dx) + 32, v = (y - cy + (q / 4 - 1.5f) * 0.25f) * inv / 1.3f + 16;
      if (u < 0 || v < 0 || u >= 64 || v >= 32) continue;
      const int i = (int) v * 64 + (int) u; a += A[i]; l += L[i] * A[i] / 255;
    }
    if (a >= 500) blend(f, x, y, shade(rgb, l * 255.0f / a), a / 4080.0f * 1.4f);
  }
}
inline void rotor(F1Frame &f, float cx, float cy, float rx, float ry, uint32_t ms) {
  for (int k = 0; k < 2; k++) {
    const float a = ms * 0.011f + k * 1.5708f, dx = cosf(a) * rx, dy = sinf(a) * ry; const int n = (int) (rx * 2) + 1;
    for (int i = -n; i <= n; i++) blend(f, lroundf(cx + dx * i / n), lroundf(cy + dy * i / n), 0xC8D2E6, rx > 6 ? 0.6f : 0.32f);
  }
}
// From above. len: nose to tail in pixels.
inline void icon(F1Frame &f, float x, float y, const Plane &p, uint32_t rgb, float len, uint32_t ms, float squash = 1.0f) {
  if (!std::isfinite(p.track)) { f1_disc(f, lroundf(x), lroundf(y), 1, rgb); return; }
  const uint8_t k = kind_of(p); if (k == SMALL) len *= 0.95f; if (heavy(p)) len *= 1.18f;
  const uint8_t *L = kFtTopL + k * 48 * 48, *A = kFtTopA + k * 48 * 48; const float t = fl_rad(p.track), c = cosf(t), s = sinf(t);
  picture(f, L, A, 48, 48, x, y, c, s, (len + 2.5f) / 46, 0, squash, true);
  picture(f, L, A, 48, 48, x, y, c, s, len / 46, rgb, squash, false);
  if (k == HELI) rotor(f, x + s * len * 0.1f, y - c * len * 0.1f * squash, len * 0.46f, len * 0.46f * squash, ms);
}
constexpr float kBigIcon = 17, kIcon = 11.5f;
inline void trail(F1Frame &f, int x, int y, float track, uint32_t rgb, int from, int len, float squash = 1.0f, int bottom = 999) {
  if (!std::isfinite(track)) return;
  const float dx = sinf(fl_rad(track)), dy = -cosf(fl_rad(track)) * squash;
  for (int i = from; i <= len; i++) {
    const int tx = x - (int) lroundf(dx * i), ty = y - (int) lroundf(dy * i);
    if (ty < bottom) f1_px(f, tx, ty, mix(0, rgb, 0.62f * (1.0f - (float) (i - from) / (len - from + 1))));
  }
}
// Rings and a soft sweep; ry < r tilts it. `outer` rings at equal steps.
inline void scope(F1Frame &f, int cx, int cy, float rx, float ry, int rings, uint32_t ms, int y0, int y1, int x0, int x1, bool sweep = true) {
  const float a = fmodf(ms / 4000.0f, 1.0f) * 360.0f;
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
    const float u = (x - cx) / rx, v = (y - cy) / ry, d = sqrtf(u * u + v * v);
    if (d > 1.0f + 0.5f / ry) continue;
    uint32_t c = 0;
    if (sweep && d <= 1.0f) {
      const float b = fl_wrap360(atan2f(u, -v) / kFlRadPerDeg), behind = fl_wrap360(a - b);
      if (behind < 80) { const float k = 1 - behind / 80; c = mix(0, 0x0E5A66, k * k * 0.95f); }
    }
    for (int q = 1; q <= rings; q++) {
      const float want = (float) q / rings;
      // distance to the ring in pixels, along the gradient
      const float gx = u / rx, gy = v / ry, g = sqrtf(gx * gx + gy * gy) / (d > 0.001f ? d : 0.001f);
      if (fabsf(d - want) / (g > 0 ? g : 1) <= 0.5f) c = mix(c, q == rings ? 0x2C4460 : 0x1E3048, 0.85f);
    }
    if (c) f1_px(f, x, y, c);
  }
}
inline void vr(F1Frame &f, int x, int y, const Plane &p) {
  const int v = vrate_dir(p.vrate_fpm);
  if (v) espn::detail::f1_tri(f, x, y, v > 0, v > 0 ? UP : DOWN);
}
inline void at(const FlScene &s, int i, int cx, int cy, float r, float k, int &x, int &y) {
  const Plane &p = s.sky->p[i];
  float d = std::min(1.0f, p.dist_km / s.radius_km) * r;
  x = cx + (int) lroundf(d * sinf(fl_rad(p.brg_deg))); y = cy - (int) lroundf(d * k * cosf(fl_rad(p.brg_deg)));
}
inline void home(F1Frame &f, int x, int y) { f1_px(f, x, y, 0xFFFFFF); f1_px(f, x - 1, y, 0xB0B0B0); f1_px(f, x + 1, y, 0xB0B0B0); f1_px(f, x, y - 1, 0xB0B0B0); f1_px(f, x, y + 1, 0xB0B0B0); }
inline void round_planes(F1Frame &f, const FlScene &s, int cx, int cy, int r, float grow = 1) {
  int x, y;
  for (int i = s.sky->n - 1; i >= 0; i--) { at(s, i, cx, cy, r - 3, 1, x, y); trail(f, x, y, s.sky->p[i].track, rgb_of(s, i), i == s.card ? 8 : 5, i == s.card ? 18 : 13); }
  home(f, cx, cy);
  for (int i = s.sky->n - 1; i >= 0; i--) if (i != s.card) { at(s, i, cx, cy, r - 3, 1, x, y); icon(f, x, y, s.sky->p[i], rgb_of(s, i), kIcon * grow, s.ms); }
  at(s, s.card, cx, cy, r - 3, 1, x, y); icon(f, x, y, s.sky->p[s.card], kFlGold, kBigIcon * grow, s.ms);
}

// ---- The light the scenes add up in, before it becomes the frame ------------
// The size the looks were first drawn for. A look that covers the other sizes
// uses l.w and l.h instead.
constexpr int FW = 128, FH = 64;
constexpr int kLitMost = 128 * 128;  // the biggest screen, and 256x64
struct Lit {
  int w, h;
  uint8_t c[kLitMost][3];
};
// Main loop only. nullptr with no memory for it, or for a frame it can't hold.
inline Lit *lit(const F1Frame &f) {
  static Lit *l = nullptr;
  if (f.w * f.h > kLitMost) return nullptr;
  if (l == nullptr) l = static_cast<Lit *>(psram_alloc(sizeof(Lit)));
  if (l != nullptr) l->w = f.w, l->h = f.h;
  return l;
}
inline void fill(Lit &l, uint32_t rgb) {
  for (int i = 0; i < l.w * l.h; i++) l.c[i][0] = rgb >> 16, l.c[i][1] = rgb >> 8, l.c[i][2] = rgb;
}
inline void put(Lit &l, int x, int y, uint32_t rgb) {
  if (x < 0 || y < 0 || x >= l.w || y >= l.h) return;
  uint8_t *p = l.c[y * l.w + x];
  p[0] = rgb >> 16, p[1] = rgb >> 8, p[2] = rgb;
}
inline void add(Lit &l, float fx, float fy, uint32_t rgb, float k = 1.0f) {
  if (!(fx > -1 && fy > -1 && fx < l.w && fy < l.h)) return;
  const int x = (int) lroundf(fx), y = (int) lroundf(fy);
  if (x < 0 || y < 0 || x >= l.w || y >= l.h) return;
  uint8_t *p = l.c[y * l.w + x];
  for (int i = 0; i < 3; i++)
    p[i] = (uint8_t) std::min(255, p[i] + (int) ((rgb >> (16 - 8 * i) & 255) * k));
}
inline void show(F1Frame &f, const Lit &l) {
  const int st = f.stride > 0 ? f.stride : f.w;
  for (int y = 0; y < l.h; y++)
    for (int x = 0; x < l.w; x++) {
      const uint8_t *p = l.c[y * l.w + x];
      f.px[y * st + x] = (uint16_t) ((p[0] & 0xF8) << 8 | (p[1] & 0xFC) << 3 | p[2] >> 3);
    }
}
inline uint32_t hash(int32_t x, int32_t y, uint32_t z = 0) {
  uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u + z * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
// The line under a scene: call sign, route, height.
inline void bar(F1Frame &f, const FlScene &s) {
  FlrWords w = flr_words(s);
  f1_rect(f, 0, 55, 127, 63, 0);
  flr_tight(w.sub); flr_tight(w.alt);
  f1_text(f, 1, 56, w.label, kFlGold); f1_text(f, 42, 56, w.sub, kFlWhite);
  f1_text(f, 128, 56, w.alt, kFlWhite, F1Font::F8, F1Align::RIGHT);
  vr(f, 128 - f1_text_w(w.alt, F1Font::F8) - 9, 58, s.sky->p[s.card]);
}

}  // namespace flt
}  // namespace espn
