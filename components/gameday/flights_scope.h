// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Two looks on one radar: the closest plane in full, or the closest three.
#pragma once

#include "flights_draw.h"

namespace espn {
namespace flt {

// ---- The radar and one plane
inline void tidy(F1Frame &f, const FlScene &s) {
  fl_frame_clear(f);
  scope(f, 31, 32, 30, 30, 2, s.ms, 0, 63, 0, 62);
  round_planes(f, s, 31, 32, 30);
  FlrWords w = flr_words(s); const Plane &p = s.sky->p[s.card];
  f1_rect(f, 64, 1, 65, 62, tone(p));
  f1_text(f, 69, 0, w.label, kFlWhite, F1Font::F16);
  f1_text(f, 69, 16, w.sub, w.sub_rgb, F1Font::F12);
  flr_small_text(f, 69, 30, w.type, kFlLight);
  vr(f, 69, 41, p); f1_text(f, 79, 39, w.alt, kFlWhite);
  f1_text(f, 69, 47, w.speed, kFlLight);
  f1_text(f, 69, 55, w.overhead ? "Over soon" : w.where, w.last_rgb);
}

// ---- The radar and a list of three
inline void row(F1Frame &f, const FlScene &s, int i, int x, int y, int right, bool two) {
  const Plane &p = s.sky->p[i]; const bool me = i == s.card;
  f1_rect(f, x, y, x + 1, y + (two ? 17 : 8), me ? kFlGold : tone(p));
  f1_text(f, x + 4, y + (two ? 0 : 1), plane_label(p), me ? kFlGold : kFlWhite);
  char a[16]; alt_text(a, sizeof a, p, s.metric); flr_tight(a);
  if (two) {
    char t[24]; plane_type_name(t, sizeof t, p.type, false);
    vr(f, right - 7, y + 2, p);
    f1_text(f, x + 4, y + 9, a, kFlLight); 
    char d[16]; snprintf(d, sizeof d, "%ldmi", lroundf(p.dist_km / kKmPerMi));
    f1_text(f, right, y + 9, d, kFlGrey, F1Font::F8, F1Align::RIGHT);
  }
}
inline void order(const FlScene &s, int *o) { int n = 0; o[n++] = s.card; for (int i = 0; i < s.sky->n; i++) if (i != s.card) o[n++] = i; }
inline void list(F1Frame &f, const FlScene &s) {
  fl_frame_clear(f);
  scope(f, 31, 32, 30, 30, 2, s.ms, 0, 63, 0, 62);
  round_planes(f, s, 31, 32, 30);
  int o[kSkyMax]; order(s, o);
  for (int k = 0; k < 3 && k < s.sky->n; k++) row(f, s, o[k], 64, 1 + k * 22, 127, true);
}

}  // namespace flt
}  // namespace espn
