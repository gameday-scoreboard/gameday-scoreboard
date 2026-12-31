// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// One radar with a choice of what is beside or under it: the look's plane in
// full, or a list of it and the next closest. Covers all five screens.
#pragma once

#include "flights_draw.h"

namespace espn {
namespace flt {

// ---- Where everything goes -------------------------------------------------

struct Dial {
  int cx, cy, r;
  float big, len;  // nose to tail of the look's plane and of the others, with room to spare
};
inline Dial dial_for(const F1Frame &f) {
  if (f.h == 128) return {64, 64, 57, 20, 13};  // leaves two lines of text in each corner
  if (f.w == 64) return {32, 22, 22, 13, 9};
  return {31, 32, 30, kBigIcon, kIcon};
}

// ---- The rings and the sweep ----------------------------------------------
// The angle is only worked out inside the sweep's tail, which is most of what
// a frame would cost otherwise. tests/test_flights_scope.cpp has the plain way.
inline void dial(F1Frame &f, const Dial &d, uint32_t ms) {
  const float a = (float) (ms % 4000) * 0.09f, sx = sinf(fl_rad(a)), sy = -cosf(fl_rad(a));
  const float edge = (d.r + 0.5f) * (d.r + 0.5f), half = d.r / 2.0f;
  for (int y = -d.r; y <= d.r; y++) for (int x = -d.r; x <= d.r; x++) {
    const int q = x * x + y * y;
    if (q > edge) continue;
    uint32_t c = 0;
    const float along = x * sx + y * sy, behind = x * sy - y * sx;
    if (q <= d.r * d.r && along > 0 && behind >= 0 && behind < along * 5.671f) {  // 80 degrees
      const float k = 1 - atan2f(behind, along) / (80 * kFlRadPerDeg);
      c = mix(0, 0x0E5A66, k * k * 0.95f);
    }
    if (q >= (d.r - 0.5f) * (d.r - 0.5f)) c = mix(c, 0x2C4460, 0.85f);
    else if (q >= (half - 0.5f) * (half - 0.5f) && q <= (half + 0.5f) * (half + 0.5f)) c = mix(c, 0x1E3048, 0.85f);
    if (c) f1_px(f, d.cx + x, d.cy + y, c);
  }
}

// ---- The planes, none over another -----------------------------------------
// Each plane is as long as the gap to its neighbors allows, so two that close
// in shrink together instead of piling up. With no room for kLeast the one
// farther from home is a dot, moved off the plane it would be under, or left
// out when there is no room for that either.
constexpr float kLeast = 7, kDot = 3;
struct Mark {
  float x, y;
  float len;  // nose to tail as drawn, kDot for a dot, 0 for one left out
};
inline float gap_of(const Mark &a, const Mark &b) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

inline void marks(const FlScene &s, const Dial &d, Mark *m) {
  const int n = s.sky->n;
  for (int i = 0; i < n; i++) {
    const Plane &p = s.sky->p[i];
    const float most = (i == s.card ? d.big : d.len) * (heavy(p) ? kHeavy : 1);
    // Inside the outer ring, wing tips and all
    const float out = std::min(s.radius_km > 0 ? p.dist_km / s.radius_km * d.r : 0.0f, d.r + 1 - most / 2);
    m[i] = {out * sinf(fl_rad(p.brg_deg)), -out * cosf(fl_rad(p.brg_deg)), std::isfinite(p.track) ? most : kDot};
  }
  // The look's plane gives up some of its size too, when that leaves a close
  // neighbor room to be a plane and not a dot
  Mark &me = m[s.card];
  if (me.len > kDot)
    for (int j = 0; j < n; j++) {
      const float room = j == s.card || m[j].len <= kDot ? 0 : 2 * gap_of(me, m[j]) - kLeast;
      if (room > d.len) me.len = std::min(me.len, room);
    }
  float want[kSkyMax];
  for (int i = 0; i < n; i++) {
    want[i] = m[i].len;
    if (i == s.card || want[i] <= kDot) continue;
    for (int j = 0; j < n; j++)
      if (j != i) want[i] = std::min(want[i], j == s.card ? 2 * gap_of(m[i], m[j]) - m[j].len : gap_of(m[i], m[j]));
    want[i] = std::max(want[i], kLeast);
  }
  uint8_t placed[kSkyMax]; int np = 0;
  placed[np++] = s.card;
  auto blocker = [&](const Mark &a) {  // the placed plane it runs into most, or -1
    int worst = -1; float over = 0.01f;
    for (int k = 0; k < np; k++) {
      const Mark &b = m[placed[k]]; const float o = (a.len + b.len) / 2 - gap_of(a, b);
      if (o > over) over = o, worst = placed[k];
    }
    return worst;
  };
  for (int pass = 0; pass < 2; pass++) for (int i = 0; i < n; i++) {
    if (i == s.card || s.sky->p[i].emergency != (pass == 0)) continue;  // an emergency gets its room first
    Mark a = m[i]; a.len = want[i];
    int b = blocker(a);
    if (b >= 0) {
      a.len = kDot; b = blocker(a);
      if (b >= 0) {
        const float g = gap_of(a, m[b]), need = (kDot + m[b].len) / 2 + 0.1f;
        const float ux = g > 0.01f ? (a.x - m[b].x) / g : 1, uy = g > 0.01f ? (a.y - m[b].y) / g : 0;
        a.x = m[b].x + ux * need; a.y = m[b].y + uy * need;
        if (blocker(a) >= 0 || a.x * a.x + a.y * a.y > (float) d.r * d.r) a.len = 0;
      }
    }
    m[i] = a;
    if (a.len > 0) placed[np++] = (uint8_t) i;
  }
}

inline void draw_marks(F1Frame &f, const FlScene &s, const Dial &d, const Mark *m) {
  auto xy = [&](int i, int &x, int &y) { x = d.cx + (int) lroundf(m[i].x); y = d.cy + (int) lroundf(m[i].y); };
  auto size = [&](int i) { return m[i].len / (heavy(s.sky->p[i]) ? kHeavy : 1); };  // icon() grows a heavy one again
  int x, y;
  for (int i = s.sky->n - 1; i >= 0; i--) {  // every trail under every plane, and inside the ring
    if (m[i].len <= kDot) continue;
    xy(i, x, y);
    const float t = fl_rad(s.sky->p[i].track), dx = sinf(t), dy = -cosf(t);
    const int from = (int) (m[i].len / 2), len = from + (i == s.card ? 9 : 6);
    for (int q = from; q <= len; q++) {
      const int tx = x - (int) lroundf(dx * q), ty = y - (int) lroundf(dy * q), ox = tx - d.cx, oy = ty - d.cy;
      if (ox * ox + oy * oy < d.r * d.r - d.r)
        f1_px(f, tx, ty, mix(0, rgb_of(s, i), 0.62f * (1.0f - (float) (q - from) / (len - from + 1))));
    }
  }
  home(f, d.cx, d.cy);
  for (int i = s.sky->n - 1; i >= 0; i--) {
    if (i == s.card || m[i].len <= 0) continue;
    xy(i, x, y);
    if (m[i].len <= kDot) f1_disc(f, x, y, 1, rgb_of(s, i));
    else icon(f, x, y, s.sky->p[i], rgb_of(s, i), size(i), s.ms);
  }
  xy(s.card, x, y);
  icon(f, x, y, s.sky->p[s.card], s.sky->p[s.card].emergency ? kFlRed : kFlGold, size(s.card), s.ms);
}

inline bool listed(const F1Frame &f, const char *name) {
  for (int i = 0; i < f.nt; i++) if (!strcmp(f.t[i].s, name)) return true;
  return false;
}
// 128x128 only: the other planes' names, where there is room beside them. One
// that is in a corner already isn't said twice.
inline void names(F1Frame &f, const FlScene &s, const Dial &d, const Mark *m) {
  FlrTaken &taken = flr_taken();
  taken.add(d.cx - 1, d.cy - 1, d.cx + 1, d.cy + 1);
  for (int i = 0; i < f.nt; i++)  // the corners
    taken.add(f.t[i].x, f.t[i].y, f.t[i].x + f1_text_w(f.t[i].s, f.t[i].font) - 1, f.t[i].y + f1_cell_h(f.t[i].font) - 1);
  for (int i = 0; i < s.sky->n; i++) {
    if (m[i].len <= 0) continue;
    const int x = d.cx + (int) lroundf(m[i].x), y = d.cy + (int) lroundf(m[i].y), r = (int) (m[i].len / 2) + 1;
    taken.add(x - r, y - r, x + r, y + r);
  }
  for (int i = 0; i < s.sky->n; i++) {
    const Plane &p = s.sky->p[i];
    if (i == s.card || m[i].len <= kDot || listed(f, plane_label(p)) || (p.call[0] == '\0' && p.reg[0] == '\0')) continue;
    const char *name = plane_label(p);
    const int x = d.cx + (int) lroundf(m[i].x), y = d.cy + (int) lroundf(m[i].y), g = (int) (m[i].len / 2) + 3;
    const int w = f1_text_w(name, F1Font::F8);
    const int spot[4][2] = {{x + g, y - 4}, {x - g - w + 1, y - 4}, {x - w / 2, y + g}, {x - w / 2, y - g - 7}};
    for (const auto &q : spot)
      if (flr_name(f, taken, q[0], q[1], f.h, name, p.emergency ? kFlRed : kFlGrey)) break;
  }
}

// ---- Words -----------------------------------------------------------------

inline uint32_t card_rgb(const Plane &p) { return p.emergency ? kFlRed : kFlGold; }
// "2.4mi", or "2mi" when that doesn't fit in `room` pixels. A list on a small
// screen asks for the short one on every row, so they match.
inline void near_text(char *t, size_t n, const Plane &p, bool metric, int room) {
  dist_text(t, n, p.dist_km, metric); flr_tight(t);
  if (f1_text_w(t, F1Font::F8) > room)
    snprintf(t, n, "%ld%s", lroundf(metric ? p.dist_km : p.dist_km / kKmPerMi), metric ? "km" : "mi");
}
// The height with its climb arrow before it; nothing when it isn't known.
inline void height(F1Frame &f, int x, int y, const Plane &p, const char *alt, uint32_t rgb, F1Font font = F1Font::F8) {
  if (alt[0] == '\0') return;
  vr(f, x, y + (f1_cell_h(font) - 4) / 2, p);
  f1_text(f, vrate_dir(p.vrate_fpm) ? x + 10 : x, y, alt, rgb, font);
}
inline void height_right(F1Frame &f, int right, int y, const Plane &p, const char *alt, uint32_t rgb) {
  if (alt[0] == '\0') return;
  f1_text(f, right, y, alt, rgb, F1Font::F8, F1Align::RIGHT);
  vr(f, right - f1_text_w(alt, F1Font::F8) - 10, y + 2, p);
}

// 128x128: two lines in a corner, 0 to 3 as they are read. `edge` is the line
// on the screen's edge, with room for 10 letters beside the radar, and `in`
// the one toward the middle, with room for 6.
inline void corner(F1Frame &f, int k, const char *edge, uint32_t edge_rgb, const char *in, uint32_t in_rgb) {
  const F1Align a = k % 2 ? F1Align::RIGHT : F1Align::LEFT; const int x = k % 2 ? 128 : 0;
  f1_text(f, x, k < 2 ? 0 : 120, edge, edge_rgb, F1Font::F8, a);
  f1_text(f, x, k < 2 ? 8 : 112, in, in_rgb, F1Font::F8, a);
}
// "9.2 mi WSW" as "9.2mi WSW"
inline void where_corner(char *t, size_t n, const Plane &p, bool metric) {
  where_text(t, n, p, metric);
  char *gap = strchr(t, ' ');
  if (gap != nullptr) memmove(gap, gap + 1, strlen(gap));
}

// ---- One plane in full -----------------------------------------------------

inline void full(F1Frame &f, const FlScene &s) {
  const bool wide = f.w >= 192;
  FlrWords w = flr_words(s, wide); const Plane &p = s.sky->p[s.card];
  if (f.w == 64) {
    char t[16];
    if (w.overhead) snprintf(t, sizeof t, "%ds", w.secs);
    else near_text(t, sizeof t, p, s.metric, 61 - f1_text_w(w.label, F1Font::F8));
    f1_text(f, 1, 47, w.label, card_rgb(p));
    f1_text(f, 64, 47, t, w.last_rgb, F1Font::F8, F1Align::RIGHT);
    flr_small_text(f, 1, 56, w.sub, kFlWhite);
    if (f1_text_w(w.sub, F1Font::F8) < 54) vr(f, 56, 58, p);
    return;
  }
  if (f.h == 128) {
    corner(f, 0, w.label, card_rgb(p), strlen(w.type) <= 6 ? w.type : p.type, kFlLight);
    flr_tight(w.sub);
    corner(f, 1, w.sub, kFlWhite, "", 0);
    flr_tight(w.alt); flr_tight(w.speed);
    if (char *cut = strchr(w.speed, '/')) memmove(cut, cut + 1, strlen(cut));  // "519kmh"
    if (strlen(w.speed) > 6) for (char *c = w.speed; *c; c++) if (*c >= 'a') { *c = '\0'; break; }  // "1,020"
    corner(f, 2, "", 0, w.speed, kFlLight);
    height(f, 0, 120, p, w.alt, kFlWhite);
    char t[24];
    if (w.overhead) snprintf(t, sizeof t, "Over %ds", w.secs);
    else where_corner(t, sizeof t, p, s.metric);
    corner(f, 3, t, w.last_rgb, "", 0);
    return;
  }
  f1_rect(f, 64, 1, 65, 62, tone(p));
  if (!wide) {
    if (w.overhead) snprintf(w.where, sizeof w.where, "Over in %ds", w.secs);
    const F1Font big = flr_fit(w.label, 60, F1Font::F16);
    f1_text(f, 68, big == F1Font::F16 ? 0 : 2, w.label, card_rgb(p), big);
    f1_text(f, 68, 16, w.sub, kFlWhite, flr_fit(w.sub, 60, F1Font::F12));
    flr_small_text(f, 68, 30, w.type, kFlLight);
    if (78 + f1_text_w(w.alt, F1Font::F8) > f.w) flr_tight(w.alt);
    height(f, 68, 39, p, w.alt, kFlWhite);
    f1_text(f, 68, 47, w.speed, kFlLight);
    f1_text(f, 68, 55, w.where, w.last_rgb);
    return;
  }
  // 192x64 and 256x64
  const int x = 70, right = f.w - 1, room = right - x;
  if (w.overhead && f.w < 256) snprintf(w.where, sizeof w.where, "Over in %ds", w.secs);
  f1_text(f, x, 0, w.label, card_rgb(p), F1Font::F16);
  const int after = x + f1_text_w(w.label, F1Font::F16), pic = f.w == 256 ? 46 : 40;
  const F1Font sub = flr_fit(w.sub, room - pic - 4, F1Font::F16);
  f1_text(f, x, 17, w.sub, kFlWhite, sub);
  if (std::max(after, x + f1_text_w(w.sub, sub)) + 4 <= right - pic)
    side(f, right - 2 - pic / 2.0f, 17, kind_of(p), card_rgb(p), pic, true);
  const char *airline = p.call[0] ? airline_short(p.call) : nullptr;
  if (airline != nullptr && after + 6 + f1_text_w(airline, F1Font::F8) + 4 <= right - pic) f1_text(f, after + 6, 5, airline, kFlGrey);
  const int beside = room - 6 - f1_text_w(w.speed, F1Font::F12);
  if (f1_text_w(w.type, F1Font::F12) > beside) plane_type_name(w.type, sizeof w.type, p.type, false);
  f1_text(f, x, 35, w.type, kFlLight, flr_fit(w.type, beside, F1Font::F12));
  f1_text(f, right, 35, w.speed, kFlLight, F1Font::F12, F1Align::RIGHT);
  height(f, x, 50, p, w.alt, kFlWhite, F1Font::F12);
  const F1Font last = flr_fit(w.where, room - 16 - f1_text_w(w.alt, F1Font::F12), F1Font::F12);
  f1_text(f, right, last == F1Font::F12 ? 50 : 53, w.where, w.last_rgb, last, F1Align::RIGHT);
}

// ---- The closest few -------------------------------------------------------

// The look's plane first, then the rest, nearest first.
inline void few(F1Frame &f, const FlScene &s) {
  const int most = f.w == 64 ? 2 : f.h == 128 ? 4 : 3;
  int i = s.card;
  for (int k = 0, next = 0; k < most && k < s.sky->n; k++) {
    if (k > 0) { if (next == s.card) next++; i = next++; }
    const Plane &p = s.sky->p[i]; const bool me = i == s.card;
    const uint32_t name = p.emergency ? kFlRed : me ? kFlGold : kFlWhite, bar = me ? card_rgb(p) : tone(p);
    const char *label = plane_label(p);
    char a[16], d[16]; alt_text(a, sizeof a, p, s.metric); flr_tight(a);
    if (f.w == 64) {
      const int y = 47 + 9 * k;
      near_text(d, sizeof d, p, s.metric, 0);
      f1_rect(f, 0, y, 0, y + 6, bar);
      f1_text(f, 2, y, label, name);
      f1_text(f, 64, y, d, kFlLight, F1Font::F8, F1Align::RIGHT);
    } else if (f.h == 128) {
      near_text(d, sizeof d, p, s.metric, 30);
      corner(f, k, label, name, d, kFlLight);
    } else if (f.w == 128) {
      const int y = 1 + 22 * k;
      near_text(d, sizeof d, p, s.metric, 0);
      f1_rect(f, 64, y, 65, y + 17, bar);
      f1_text(f, 68, y, label, name);
      vr(f, 120, y + 2, p);
      f1_text(f, 68, y + 9, a, kFlLight);
      f1_text(f, 128, y + 9, d, kFlGrey, F1Font::F8, F1Align::RIGHT);
    } else {
      const int y = 22 * k, right = f.w - 1;
      char t[24]; plane_type_name(t, sizeof t, p.type, f.w == 256);
      near_text(d, sizeof d, p, s.metric, 40);
      f1_rect(f, 64, y + 1, 65, y + 18, bar);
      f1_text(f, 70, y, label, name, F1Font::F12);
      f1_text(f, right, y, d, kFlWhite, F1Font::F12, F1Align::RIGHT);
      flr_small_text(f, 70, y + 12, t, kFlGrey);
      height_right(f, right, y + 12, p, a, kFlLight);
      if (f.w == 256) {
        const char *airline = p.call[0] ? airline_short(p.call) : nullptr;
        if (airline != nullptr) f1_text(f, 76 + f1_text_w(label, F1Font::F12), y + 3, airline, kFlGrey);
      }
    }
  }
}

// ---- A quiet sky -----------------------------------------------------------

// Nothing within the owner's distance: the radar reaches out to s.radius, and
// this says so with the nearest plane it found, whichever side is picked.
inline void quiet_words(F1Frame &f, const FlScene &s) {
  const Plane &p = s.sky->p[s.card];
  const FlrWords w = flr_words(s);
  char t[32], where[24];
  where_text(where, sizeof where, p, s.metric);
  if (f.w == 64) {
    snprintf(t, sizeof t, "%s", s.radius); flr_tight(t);
    f1_text(f, 1, 47, "Quiet", kFlGrey);
    f1_text(f, 64, 47, t, kFlGrey, F1Font::F8, F1Align::RIGHT);
    near_text(t, sizeof t, p, s.metric, 61 - f1_text_w(w.label, F1Font::F8));
    f1_text(f, 1, 56, w.label, card_rgb(p));
    f1_text(f, 64, 56, t, kFlWhite, F1Font::F8, F1Align::RIGHT);
  } else if (f.h == 128) {
    snprintf(t, sizeof t, "%s", s.radius); flr_tight(t);
    corner(f, 0, "Quiet sky", kFlGrey, t, kFlGrey);
    corner(f, 1, w.label, card_rgb(p), "", 0);
    where_corner(where, sizeof where, p, s.metric);
    corner(f, 3, where, kFlWhite, "", 0);
    if (s.route != nullptr) { snprintf(t, sizeof t, "%s", w.sub); flr_tight(t); corner(f, 2, t, kFlWhite, "", 0); }
  } else {
    const bool wide = f.w >= 192; const int x = wide ? 70 : 68;
    f1_rect(f, 64, 1, 65, 62, tone(p));
    if (wide) {
      snprintf(t, sizeof t, "Quiet sky, out %s", s.radius);
      f1_text(f, x, 2, t, kFlGrey);
    } else {
      f1_text(f, x, 1, "Quiet sky", kFlGrey);
      snprintf(t, sizeof t, "out %s", s.radius);
      f1_text(f, x, 10, t, kFlGrey);
    }
    const F1Font big = flr_fit(w.label, 60, F1Font::F16);
    f1_text(f, x, wide ? 15 : 21, w.label, card_rgb(p), wide ? F1Font::F16 : big);
    if (s.route != nullptr) f1_text(f, x, wide ? 34 : 38, w.sub, kFlWhite, wide ? F1Font::F12 : flr_fit(w.sub, 60, F1Font::F12));
    f1_text(f, x, wide ? 50 : 54, where, kFlWhite, wide ? F1Font::F12 : F1Font::F8);
  }
}

// ---- The look --------------------------------------------------------------

inline void radar_with(F1Frame &f, const FlScene &s, bool closest) {
  fl_frame_clear(f);
  const Dial d = dial_for(f);
  Mark m[kSkyMax];
  marks(s, d, m);
  dial(f, d, s.ms);
  if (s.quiet) quiet_words(f, s);
  else if (closest) few(f, s);
  else full(f, s);
  if (f.h == 128) names(f, s, d, m);
  draw_marks(f, s, d, m);
}
inline void tidy(F1Frame &f, const FlScene &s) { radar_with(f, s, false); }
inline void list(F1Frame &f, const FlScene &s) { radar_with(f, s, true); }

}  // namespace flt
}  // namespace espn
