// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Night map: the planes over the real highways, lakes and runways.
#pragma once

#include "flights_draw.h"
#include "flights_town.h"

namespace espn {
namespace flt {

inline float map_x(float e) { return (e - kFtMapE) / kFtMapKm + 64; }
inline float map_y(float n) { return 32 - (n - kFtMapN) / kFtMapKm; }
inline void night(F1Frame &f, const FlScene &s) {
  Lit &l = *lit(f);
  for (int i = 0; i < FW * FH; i++) {
    const uint16_t c = kFtMap[i];
    l.c[i][0] = c >> 8 & 0xF8; l.c[i][1] = c >> 3 & 0xFC; l.c[i][2] = c << 3 & 0xF8;
  }
  for (size_t i = 0; i + 2 < sizeof(kFtTwinkle); i += 3)
    add(l, kFtTwinkle[i], kFtTwinkle[i + 1], 0x462E12, 0.5f + 0.4f * sinf(s.ms / 1270.0f + kFtTwinkle[i + 2] * 0.157f));
  const Plane &c = s.sky->p[s.card];
  const float cosl = cosf(fl_rad(c.lat)), he = east(c.lon) - c.dist_km * sinf(fl_rad(c.brg_deg)) * KX / (KY * cosl), hn = north(c.lat) - c.dist_km * cosf(fl_rad(c.brg_deg));
  add(l, map_x(he), map_y(hn), 0xFFFFFF);
  auto one = [&](int i) {
    const Plane &p = s.sky->p[i]; const float x = map_x(east(p.lon)), y = map_y(north(p.lat));
    if (!std::isfinite(p.track)) return;
    const float len = std::min(30.0f, 8 + 0.06f * (std::isfinite(p.gs_kt) ? p.gs_kt : 100)), dx = sinf(fl_rad(p.track)), dy = -cosf(fl_rad(p.track));
    for (float q = i == s.card ? 8 : 5; q < len; q += 1) add(l, x - dx * q, y - dy * q, rgb_of(s, i), 0.55f * (1 - q / len));
  };
  for (int i = s.sky->n - 1; i >= 0; i--) if (i != s.card) one(i);
  one(s.card);
  show(f, l); f.nt = 0;
  for (int i = s.sky->n - 1; i >= -1; i--) {
    const int k = i < 0 ? s.card : i; if (i == s.card) continue;
    const Plane &p = s.sky->p[k];
    icon(f, map_x(east(p.lon)), map_y(north(p.lat)), p, rgb_of(s, k), k == s.card ? kBigIcon : kIcon, s.ms);
  }
  bar(f, s);
}

}  // namespace flt
}  // namespace espn
