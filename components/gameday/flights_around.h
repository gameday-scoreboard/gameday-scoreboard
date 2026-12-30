// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// All around you: the planes where you would look for them.
#pragma once

#include "flights_draw.h"

namespace espn {
namespace flt {

inline void around(F1Frame &f, const FlScene &s, uint32_t in_ms) {
  Lit &l = *lit(f); constexpr float view = 170, ppd = 128 / view; constexpr int hz = 46;
  // Starts on the plane the page is about and goes round once a turn
  static float from = 0; if (in_ms < 100 || in_ms > 2400000) from = s.sky->p[s.card].brg_deg;
  const float mid = fl_wrap360(from - 40 + in_ms * 360.0f / 22000);
  const bool dark = s.hour < 0 || s.hour >= 18 || s.hour < 7;
  const float low = s.hour == 17 || s.hour == 18 ? 1.0f : 0.0f, dawn = s.hour == 7 || s.hour == 6 ? 1.0f : 0.0f;
  for (int x = 0; x < FW; x++) {
    const float az = mid + (x - 64) / ppd, west = std::max(0.0f, cosf(fl_rad(az - 245))) * low + std::max(0.0f, cosf(fl_rad(az - 115))) * dawn;
    for (int y = 0; y <= hz; y++) {
      const float k = (float) y / hz, k4 = k * k * k * k * west; const float d = dark ? 0 : 1;
      put(l, x, y, (uint32_t) std::min(255.0f, 4 + 16 * k + 150 * k4 + d * (8 + 40 * k)) << 16 | (uint32_t) std::min(255.0f, 7 + 22 * k + 56 * k4 + d * (30 + 60 * k)) << 8 | (uint32_t) std::min(255.0f, 28 + 46 * k + d * (70 + 40 * k)));
    }
    for (int y = hz + 1; y < FH; y++) put(l, x, y, 0);
  }
  auto X = [&](float b) { return 64 + (fl_wrap360(b - mid + 180) - 180) * ppd; };
  if (dark) for (int i = 0; i < 150; i++) {
    const uint32_t h = hash(i, 5); const int y = (h >> 12) % 46; add(l, X((h % 3600) / 10.0f), y, (50 + (h >> 20) % 150) * 0x10101, std::max(0.0f, 1 - y / 40.0f));
  }
  for (float b = 0; b < 360;) {  // roofs along the horizon, made up
    const uint32_t h = hash((int) (b * 10), 9); const float w = 2 + (h % 30) / 10.0f; static const uint8_t tall[6] = {1, 2, 2, 3, 4, 6};
    const int hh = tall[(h >> 8) % 6], x0 = lroundf(X(b)), x1 = lroundf(X(b) + w * ppd);
    if (x0 > -8 && x0 < 136) { for (int x = x0; x <= x1; x++) for (int y = hz - hh; y <= hz; y++) put(l, x, y, 0x05070E); if (hh >= 4) add(l, x0 + 1, hz - hh + 1, 0xFFBE5A, 0.8f); }
    b += w;
  }
  for (int b = 0; b < 360; b += 15) if (b % 90) for (int y = hz + 1; y <= hz + (b % 45 ? 1 : 3); y++) put(l, lroundf(X(b)), y, 0x5A6478);
  int tx = -1, ty = 0, best = -1; float close = 1e9f;
  for (int i = s.sky->n - 1; i >= -1; i--) {
    const int k = i < 0 ? s.card : i; if (i == s.card) continue;
    const Plane &p = s.sky->p[k]; const float x = X(p.brg_deg), y = std::max(8.0f, hz - 4 - sqrtf(std::max(0.0f, plane_elev_deg(p)) / 30) * 38);
    const int L = k == s.card ? 5 : 3, sd = !std::isfinite(p.track) || sinf(fl_rad(p.track - p.brg_deg)) >= 0 ? 1 : -1;
    if (x < -14 || x > 142) continue;
    const float len = L == 5 ? 29 : 16;
    for (int q = 1; q < 12; q++) add(l, x - sd * (q + len / 2), y, 0xFFFFFF, 0.30f * (1 - q / 12.0f));
    const float off = fabsf(x - 64) - (k == s.card ? 30 : 0);
    if (off < close && x > 22 && x < 106) { close = off; best = k; tx = lroundf(x); ty = lroundf(y); }
  }
  show(f, l); f.nt = 0;
  for (int i = s.sky->n - 1; i >= -1; i--) {
    const int k = i < 0 ? s.card : i; if (i == s.card) continue;
    const Plane &p = s.sky->p[k]; const float x = X(p.brg_deg), y = std::max(8.0f, hz - 4 - sqrtf(std::max(0.0f, plane_elev_deg(p)) / 30) * 38);
    if (x < -14 || x > 142) continue;
    const float sd = !std::isfinite(p.track) || sinf(fl_rad(p.track - p.brg_deg)) >= 0 ? 1 : -1, len = (k == s.card ? 29 : 16) * (kind_of(p) == AIRLINER ? 1.0f : 0.85f); const uint8_t kd = kind_of(p);
    side(f, x, y, kd, rgb_of(s, k), len, sd < 0);
    if (kd == HELI) rotor(f, x + sd * len * 0.18f, y - len * 0.17f, len * 0.42f, 0.4f, s.ms);
    if (s.ms % 1100 < 90) blend(f, lroundf(x), lroundf(y) + 1, 0xFFFFFF, 1);
  }
  static const char *const kPt[4] = {"N", "E", "S", "W"};
  for (int i = 0; i < 4; i++) { const int x = lroundf(X(i * 90.0f)) - 2; if (x > -5 && x < 128) f1_text(f, x, hz + 1, kPt[i], 0x78BEFF); }
  if (best >= 0) {
    const Plane &p = s.sky->p[best]; const char *w = plane_label(p); const int ww = f1_text_w(w, F1Font::F8);
    f1_text(f, std::min(127 - ww, std::max(7, tx - ww / 2)), ty >= 18 ? ty - 16 : ty + 7, w, rgb_of(s, best));
    char t[32]; snprintf(t, sizeof t, "Look %s, %ld\xC2\xB0 up", compass8(p.brg_deg), lroundf(std::max(0.0f, plane_elev_deg(p))));
    f1_text(f, 1, 56, t, kFlCyan);
    alt_text(t, sizeof t, p, s.metric); flr_tight(t); f1_text(f, 128, 56, t, kFlWhite, F1Font::F8, F1Align::RIGHT);
  } else f1_text(f, 1, 56, "No planes this way", kFlGrey);
}

}  // namespace flt
}  // namespace espn
