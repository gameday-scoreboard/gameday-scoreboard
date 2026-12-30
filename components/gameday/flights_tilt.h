// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The radar tipped back, each plane at its height over the ground.
#pragma once

#include "flights_draw.h"

namespace espn {
namespace flt {

struct Tilt { int cx, cy; float rx, ry; int lift; int y1; float grow; };
inline int lift_of(const Plane &p, int most) {  // square root, so low planes still separate
  const float ft = p.alt_ft == kAltUnknown ? 0 : (float) p.alt_ft;
  return 2 + (int) lroundf(sqrtf(std::min(1.0f, std::max(0.0f, ft / 12000.0f))) * (most - 2));
}
inline void tilted_scene(F1Frame &f, const FlScene &s, const Tilt &t) {
  scope(f, t.cx, t.cy, t.rx, t.ry, 3, s.ms, 0, t.y1, 0, f.w - 1);
  home(f, t.cx, t.cy);
  int idx[kSkyMax]; for (int i = 0; i < s.sky->n; i++) idx[i] = i;
  int x, y;
  std::sort(idx, idx + s.sky->n, [&](int a, int b) { int xa, ya, xb, yb; at(s, a, t.cx, t.cy, t.rx - 4, t.ry / t.rx, xa, ya); at(s, b, t.cx, t.cy, t.rx - 4, t.ry / t.rx, xb, yb); return a == s.card ? false : b == s.card ? true : ya < yb; });
  for (int k = 0; k < s.sky->n; k++) {
    const int i = idx[k]; const Plane &p = s.sky->p[i]; const uint32_t c = rgb_of(s, i);
    at(s, i, t.cx, t.cy, t.rx - 4, t.ry / t.rx, x, y);
    const int up = lift_of(p, t.lift);
    for (int j = 0; j <= up; j++) f1_px(f, x, y - j, mix(0, c, i == s.card ? 0.55f : 0.28f));
    f1_px(f, x - 1, y, mix(0, c, 0.4f)); f1_px(f, x + 1, y, mix(0, c, 0.4f));
    trail(f, x, y - up, p.track, c, i == s.card ? 8 : 5, i == s.card ? 20 : 15, 0.6f, t.y1 + 1);
    icon(f, x, y - up, p, c, (i == s.card ? kBigIcon + 1 : kIcon) * t.grow / 1.1f, s.ms, 0.75f);
  }
}
inline void tilted(F1Frame &f, const FlScene &s) {
  fl_frame_clear(f);
  FlrWords w = flr_words(s); const Plane &p = s.sky->p[s.card];
  if (f.w == 128 && f.h == 64) {
    tilted_scene(f, s, {64, 33, 62, 19, 17, 53, 1.1f});
    flr_tight(w.sub); flr_tight(w.alt);
    f1_text(f, 1, 56, w.label, kFlGold); f1_text(f, 42, 56, w.sub, kFlWhite);
    f1_text(f, 128, 56, w.alt, kFlWhite, F1Font::F8, F1Align::RIGHT);
    vr(f, 128 - f1_text_w(w.alt, F1Font::F8) - 9, 58, p);
  } else if (f.w == 64) {
    tilted_scene(f, s, {32, 27, 31, 14, 12, 44, 0.8f});
    f1_text(f, 1, 46, w.label, kFlGold);
    vr(f, 56, 48, p);
    flr_tight(w.alt); f1_text(f, 1, 55, w.sub, kFlWhite);
  } else if (f.h == 128) {
    tilted_scene(f, s, {64, 60, 62, 28, 32, 92, 1.35f});
    f1_text(f, 1, 94, w.label, kFlGold, F1Font::F16);
    f1_text(f, 127, 97, w.sub, kFlWhite, F1Font::F12, F1Align::RIGHT);
    vr(f, 1, 114, p); flr_tight(w.alt); f1_text(f, 11, 112, w.alt, kFlWhite);
    f1_text(f, 127, 112, w.type, kFlLight, F1Font::F8, F1Align::RIGHT);
    f1_text(f, 1, 120, w.where, w.last_rgb); f1_text(f, 127, 120, w.speed, kFlLight, F1Font::F8, F1Align::RIGHT);
  } else {
    const bool big = f.w == 256; const int sw = big ? 160 : 118;
    tilted_scene(f, s, {sw / 2, 41, sw / 2 - 2.0f, 20, 20, 63, 1.15f});
    const int x = sw + 6;
    f1_rect(f, sw + 1, 1, sw + 2, 62, tone(p));
    f1_text(f, x, 0, w.label, kFlGold, F1Font::F16);
    f1_text(f, x, 16, w.sub, kFlWhite, big ? F1Font::F16 : F1Font::F12);
    flr_small_text(f, x, 33, w.type, kFlLight);
    vr(f, x, 45, p); f1_text(f, x + 10, 43, w.alt, kFlWhite);
    if (big) f1_text(f, f.w - 1, 43, w.speed, kFlLight, F1Font::F8, F1Align::RIGHT);
    f1_text(f, x, 54, w.where, w.last_rgb);
  }
}

}  // namespace flt
}  // namespace espn
