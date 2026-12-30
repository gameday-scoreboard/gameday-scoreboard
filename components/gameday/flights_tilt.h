// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The radar tipped back, each plane at its height over the ground: a stem from
// the spot it is over up to the plane. Planes that would cover each other are
// drawn smaller, then as a light. Every screen size.
#pragma once

#include "flights_draw.h"

namespace espn {
namespace flt {

// The radar's middle and size, how far a stem goes up, the last row it draws
// on, and the size of its planes.
struct Tilt {
  int cx, cy;
  float rx, ry;
  int lift, bottom;
  float grow;
  int names;  // the other planes' call signs, kept left of this column; 0 for none
};

constexpr float kTiltSquash = 0.75f;  // a plane seen from a little above the horizon
constexpr float kTiltLight = 3;       // a plane with no room is a light this wide
constexpr uint32_t kTiltTurnMs = 5000;  // how long each half of the 128x64 line stays up

// The stem's pixels. The square root of the height, so low planes separate too.
inline int lift_of(const Plane &p, int most) {
  const float ft = p.alt_ft == kAltUnknown ? 0 : (float) p.alt_ft;
  return 2 + (int) lroundf(sqrtf(std::min(1.0f, std::max(0.0f, ft / 12000.0f))) * (most - 2));
}

// scope() for a tilted radar of three rings. It works out an angle only behind
// the sweep and a ring only beside one, which is most of the time a frame takes.
inline void tilt_ground(F1Frame &f, const Tilt &t, uint32_t ms) {
  const float a = fl_rad((float) (ms % 4000) * 0.09f), sa = sinf(a), ca = cosf(a);
  const float reach = 1.0f + 0.5f / t.ry, iy = 1 / t.ry, ix = 1 / t.rx, near = 1.2f * iy;
  for (int y = std::max(0, t.cy - (int) t.ry - 1); y <= std::min(t.bottom, t.cy + (int) t.ry + 1); y++) {
    const float v = (y - t.cy) * iy, room = reach * reach - v * v;
    if (room < 0)
      continue;
    const int half = (int) (t.rx * sqrtf(room));
    for (int x = std::max(0, t.cx - half); x <= std::min(f.w - 1, t.cx + half); x++) {
      const float u = (x - t.cx) * ix, dd = u * u + v * v;
      uint32_t c = 0;
      const float along = u * sa - v * ca, behind = -v * sa - u * ca;  // of the sweep, and clockwise back from it
      if (dd <= 1.0f && along > 0 && behind >= 0 && behind < along * 5.671f) {  // the tangent of 80 degrees
        const float k = 1 - atan2f(behind, along) * 0.7162f;
        c = mix(0, 0x0E5A66, k * k * 0.95f);
      }
      static const float kRing[3] = {1 / 9.0f, 4 / 9.0f, 1};  // squared, at equal steps
      for (int q = 0; q < 3; q++) {
        const float off = fabsf(dd - kRing[q]);
        if (off > near)
          continue;
        // half a pixel from the ring, along the gradient
        const float gx = u * ix, gy = v * iy;
        if (off * off <= gx * gx + gy * gy)
          c = mix(c, q == 2 ? 0x2C4460 : 0x1E3048, 0.85f);
      }
      if (c)
        f1_px(f, x, y, c);
    }
  }
}

struct TiltPlane {
  float x, y;  // the plane, over the ground at gx, gy
  int gx, gy;
  float len;  // nose to tail; kTiltLight for a light
};

// icon() from flights_draw.h squashed to the tilt, the same nine samples a
// pixel but in whole numbers, stepped along each row.
// The dark edge and the plane are one pass.
inline void tilt_icon(F1Frame &f, int cx, int cy, const Plane &p, uint32_t rgb, float len, uint32_t ms) {
  if (!std::isfinite(p.track)) {
    f1_disc(f, cx, cy, 1, rgb);
    return;
  }
  constexpr int kArt = 48;
  constexpr float kOne = 65536.0f;
  const uint8_t kind = kind_of(p);
  if (kind == SMALL)
    len *= 0.95f;
  if (heavy(p))
    len *= 1.18f;
  const uint8_t *L = kFtTopL + kind * kArt * kArt, *A = kFtTopA + kind * kArt * kArt;
  const float a = fl_rad(p.track), c = cosf(a), s = sinf(a);
  // Of the picture, for a pixel right and a pixel down: the plane's, then the dark edge's
  int ux[2], uy[2], vx[2], vy[2];
  for (int k = 0; k < 2; k++) {
    const float inv = kOne * 46 / (k == 0 ? len : len + 2.5f);
    ux[k] = (int) (c * inv), vx[k] = (int) (-s * inv);
    uy[k] = (int) (s * inv / kTiltSquash), vy[k] = (int) (c * inv / kTiltSquash);
  }
  int ou[9], ov[9];  // the nine samples, a third of a pixel apart
  for (int q = 0; q < 9; q++) {
    ou[q] = ((q % 3 - 1) * ux[0] + (q / 3 - 1) * uy[0]) / 3;
    ov[q] = ((q % 3 - 1) * vx[0] + (q / 3 - 1) * vy[0]) / 3;
  }
  const int half = kArt / 2 << 16, r = (int) (kArt * 0.52f * (len + 2.5f) / 46) + 1;
  const int ry = (int) (r * kTiltSquash) + 1, far = (r + 1) * (r + 1);
  auto inside = [](int u, int v) { return (uint32_t) u < (uint32_t) kArt << 16 && (uint32_t) v < (uint32_t) kArt << 16; };
  for (int y = std::max(0, cy - ry); y <= std::min(f.h - 1, cy + ry); y++)
    for (int x = std::max(0, cx - r); x <= std::min(f.w - 1, cx + r); x++) {
      const int dx = x - cx, dy = y - cy;
      if (dx * dx + dy * dy * 16 / 9 > far)
        continue;
      const int su = dx * ux[1] + dy * uy[1] + half, sv = dx * vx[1] + dy * vy[1] + half;
      if (inside(su, sv) && A[(sv >> 16) * kArt + (su >> 16)] > 40)
        blend(f, x, y, 0, 0.8f);
      const int u0 = dx * ux[0] + dy * uy[0] + half, v0 = dx * vx[0] + dy * vy[0] + half;
      int sum = 0, lum = 0;
      for (int q = 0; q < 9; q++) {
        const int u = u0 + ou[q], v = v0 + ov[q];
        if (!inside(u, v))
          continue;
        const int i = (v >> 16) * kArt + (u >> 16);
        if (A[i] == 0)
          continue;
        sum += A[i];
        lum += L[i] * A[i] / 255;
      }
      if (sum >= 60)
        blend(f, x, y, shade(rgb, lum * 255.0f / sum), sum / 2295.0f * 1.35f);
    }
  if (kind == HELI)
    rotor(f, cx + s * len * 0.1f, cy - c * len * 0.1f * kTiltSquash, len * 0.46f, len * 0.46f * kTiltSquash, ms);
}

inline bool tilt_covers(const TiltPlane &a, const TiltPlane &b) {
  const float dx = a.x - b.x, dy = (a.y - b.y) / kTiltSquash, r = (a.len + b.len) * 0.43f;
  return dx * dx + dy * dy < r * r;
}

// Where each plane is and how big it can be. The one the look is about keeps its size.
inline void tilt_place(const FlScene &s, const Tilt &t, TiltPlane *o) {
  const int n = s.sky->n;
  const float full = kIcon * t.grow / 1.1f, less = std::max(7.0f, full * 0.65f);
  for (int i = 0; i < n; i++) {
    const Plane &p = s.sky->p[i];
    const float d = std::min(1.0f, p.dist_km / s.radius_km), b = fl_rad(p.brg_deg);
    const float x = t.cx + d * (t.rx - 4) * sinf(b), y = t.cy - d * (t.ry - 1) * cosf(b);
    o[i] = {x, y - lift_of(p, t.lift), (int) lroundf(x), (int) lroundf(y),
            i == s.card ? (kBigIcon + 1) * t.grow / 1.1f : full};
  }
  // All that touch go one size down together, so a line of planes on approach stays alike
  uint32_t touch = 0;
  for (int i = 0; i < n; i++)
    for (int j = 0; j < i; j++)
      if (tilt_covers(o[i], o[j]))
        touch |= 1u << i | 1u << j;
  for (int i = 0; i < n; i++)
    if (i != s.card && touch >> i & 1)
      o[i].len = less;
  // Then the farther of two that still do is a light
  for (int i = n - 1; i >= 0; i--)
    for (int j = 0; j < n && i != s.card && o[i].len > kTiltLight; j++)
      if ((j < i || j == s.card) && tilt_covers(o[i], o[j]))
        o[i].len = kTiltLight;
}

inline void tilt_names(F1Frame &f, const FlScene &s, const Tilt &t, const TiltPlane *o) {
  FlrTaken &taken = flr_taken();
  taken.add(t.cx - 1, t.cy - 1, t.cx + 1, t.cy + 1);
  taken.add(t.names, 0, f.w, f.h);
  for (int i = 0; i < s.sky->n; i++) {
    const int x = (int) lroundf(o[i].x), y = (int) lroundf(o[i].y), r = (int) (o[i].len / 2);
    taken.add(x - r, y - (int) (r * kTiltSquash), x + r, y + (int) (r * kTiltSquash));
    taken.add(o[i].gx, y, o[i].gx, o[i].gy);
  }
  for (int i = 0; i < s.sky->n; i++) {
    const Plane &p = s.sky->p[i];
    if (i == s.card || (p.call[0] == '\0' && p.reg[0] == '\0'))
      continue;
    const char *name = plane_label(p);
    const int x = (int) lroundf(o[i].x), y = (int) lroundf(o[i].y), r = (int) (o[i].len / 2) + 3;
    const int left = x - r - f1_text_w(name, F1Font::F8) + 1;
    const int at[4][2] = {{x + r, y - 4}, {left, y - 4}, {x + r, y - 8}, {left, y - 8}};
    for (const auto &xy : at)
      if (flr_name(f, taken, xy[0], xy[1], t.bottom + 1, name, p.emergency ? kFlRed : kFlGrey))
        break;
  }
}

inline void tilted_scene(F1Frame &f, const FlScene &s, const Tilt &t) {
  TiltPlane o[kSkyMax];
  tilt_ground(f, t, s.ms);
  home(f, t.cx, t.cy);
  tilt_place(s, t, o);
  int idx[kSkyMax];
  for (int i = 0; i < s.sky->n; i++)
    idx[i] = i;
  // Far ones first, the look's plane over them all
  std::sort(idx, idx + s.sky->n, [&](int a, int b) {
    if (a == s.card || b == s.card)
      return b == s.card && a != b;
    return o[a].gy != o[b].gy ? o[a].gy < o[b].gy : a < b;
  });
  for (int k = 0; k < s.sky->n; k++) {
    const int i = idx[k];
    const uint32_t c = rgb_of(s, i);
    const TiltPlane &q = o[i];
    for (int y = (int) lroundf(q.y); y <= q.gy; y++)
      f1_px(f, q.gx, y, mix(0, c, i == s.card ? 0.55f : 0.28f));
    f1_px(f, q.gx - 1, q.gy, mix(0, c, 0.4f));
    f1_px(f, q.gx + 1, q.gy, mix(0, c, 0.4f));
    if (q.len > kTiltLight)
      trail(f, q.gx, (int) lroundf(q.y), s.sky->p[i].track, c, (int) (q.len * 0.45f), (int) (q.len * (i == s.card ? 1.1f : 1.3f)),
            0.6f, t.bottom + 1);
  }
  if (t.names)
    tilt_names(f, s, t, o);
  for (int k = 0; k < s.sky->n; k++) {
    const int i = idx[k];
    const uint32_t c = rgb_of(s, i);
    const int x = o[i].gx, y = (int) lroundf(o[i].y);
    if (o[i].len > kTiltLight) {
      tilt_icon(f, x, y, s.sky->p[i], c, o[i].len, s.ms);
    } else {
      f1_disc(f, x, y, 1, c);
      f1_px(f, x, y, kFlWhite);
    }
  }
}

// "7.6k": the height in thousands, for a line with no room for all of it.
inline void tilt_short_alt(char *out, size_t n, const Plane &p, bool metric) {
  out[0] = '\0';
  if (p.alt_ft == kAltUnknown || p.ground)
    return;
  const float h = metric ? p.alt_ft * 0.3048f : (float) p.alt_ft;
  if (h < 1000)
    snprintf(out, n, "%ld", lroundf(h));
  else
    snprintf(out, n, h < 9950 ? "%.1fk" : "%.0fk", h / 1000);
}

// The height at the right edge with its arrow.
inline void tilt_alt(F1Frame &f, int right, int y, const char *alt, const Plane &p) {
  if (alt[0] == '\0')
    return;
  f1_text(f, right, y, alt, kFlWhite, F1Font::F8, F1Align::RIGHT);
  vr(f, right - f1_text_w(alt, F1Font::F8) - 8, y + 2, p);
}

// 64x64: the call sign and how far, then the route and the height.
inline void tilt_small_words(F1Frame &f, const FlScene &s) {
  FlrWords w = flr_words(s);
  const Plane &p = s.sky->p[s.card];
  char t[32];
  if (w.overhead)
    snprintf(t, sizeof(t), "%ds", w.secs);
  else
    snprintf(t, sizeof(t), "%ld%s", lroundf(s.metric ? p.dist_km : p.dist_km / kKmPerMi), s.metric ? "km" : "mi");
  const bool quiet = s.quiet && s.ms / kTiltTurnMs % 2;  // in turn with the call sign
  if (quiet) {
    snprintf(t, sizeof(t), "Quiet, %s", s.radius);
    f1_text(f, 1, 47, t, kFlGrey);
  } else {
    f1_text(f, 1, 47, w.label, p.emergency ? kFlRed : kFlGold);
  }
  if (!quiet && 1 + f1_text_w(w.label, F1Font::F8) + 3 + f1_text_w(t, F1Font::F8) <= 64)
    f1_text(f, 64, 47, t, w.overhead ? kFlCyan : kFlLight, F1Font::F8, F1Align::RIGHT);
  flr_tight(w.alt);
  if (s.route != nullptr)
    flr_tight(w.sub);
  auto room = [&]() { return 64 - 1 - (int) strlen(w.sub) * 5 - (w.alt[0] ? f1_text_w(w.alt, F1Font::F8) + 8 : 0); };
  if (room() < 0)
    tilt_short_alt(w.alt, sizeof(w.alt), p, s.metric);
  if (room() < 0 && s.route == nullptr)
    snprintf(w.sub, sizeof(w.sub), "%s", p.type);
  flr_small_text(f, 1, 56, w.sub, w.sub_rgb == kFlGold ? kFlWhite : w.sub_rgb);
  tilt_alt(f, 64, 56, w.alt, p);
}

// 128x64: one line. The route and the height, then the type, speed and distance.
inline void tilt_line(F1Frame &f, const FlScene &s) {
  FlrWords w = flr_words(s);
  const Plane &p = s.sky->p[s.card];
  f1_text(f, 1, 56, w.label, p.emergency ? kFlRed : kFlGold);
  const int x = 1 + f1_text_w(w.label, F1Font::F8) + 6, letters = (128 - x) / 5;
  flr_tight(w.alt);
  if (s.route != nullptr)
    flr_tight(w.sub);
  if (w.overhead && s.ms / kTiltTurnMs % 2) {
    f1_text(f, 128, 56, w.where, kFlCyan, F1Font::F8, F1Align::RIGHT);
    return;
  }
  if (s.ms / kTiltTurnMs % 2 == 0) {
    if ((int) strlen(w.sub) * 5 + 14 + f1_text_w(w.alt, F1Font::F8) > 128 - x)
      snprintf(w.sub, sizeof(w.sub), "%s", p.type);
    flr_small_text(f, x, 56, w.sub, w.sub_rgb == kFlGold ? kFlWhite : w.sub_rgb);
    tilt_alt(f, 128, 56, w.alt, p);
    return;
  }
  char d[16], t[64];
  if (s.quiet) {
    snprintf(t, sizeof(t), "Quiet, %s out", s.radius);
    f1_text(f, 128, 56, t, kFlGrey, F1Font::F8, F1Align::RIGHT);
    return;
  }
  dist_text(d, sizeof(d), p.dist_km, s.metric);
  flr_tight(d);
  flr_tight(w.speed);
  const char *type = w.type;
  for (int k = 0; k < 3; k++) {  // the type's name, its code, or neither
    snprintf(t, sizeof(t), "%s%s%s%s%s", type, type[0] ? " " : "", w.speed, w.speed[0] ? " " : "", d);
    if ((int) strlen(t) <= letters)
      break;
    type = k == 0 ? p.type : "";
  }
  flr_small_text(f, 128 - (int) strlen(t) * 5, 56, t, kFlLight);
}

// 128x128: the bottom 34 rows.
inline void tilt_square_words(F1Frame &f, const FlScene &s) {
  FlrWords w = flr_words(s);
  const Plane &p = s.sky->p[s.card];
  f1_text(f, 1, 94, w.label, p.emergency ? kFlRed : kFlGold, F1Font::F16);
  const F1Font font = flr_fit(w.sub, 127 - 1 - f1_text_w(w.label, F1Font::F16) - 5, F1Font::F12);
  f1_text(f, 127, font == F1Font::F12 ? 97 : 100, w.sub, kFlWhite, font, F1Align::RIGHT);
  if (s.quiet) {
    snprintf(w.type, sizeof(w.type), "Quiet sky");
    snprintf(w.speed, sizeof(w.speed), "%.11s out", s.radius);
  }
  vr(f, 1, 114, p);
  f1_text(f, vrate_dir(p.vrate_fpm) ? 11 : 1, 112, w.alt, kFlWhite);
  const int room = 127 - 11 - f1_text_w(w.alt, F1Font::F8) - 5;
  if ((int) strlen(w.type) * 5 > room)
    snprintf(w.type, sizeof(w.type), "%s", p.type);
  flr_small_text(f, 127 - (int) strlen(w.type) * 5, 112, w.type, kFlLight);
  f1_text(f, 1, 120, w.where, w.last_rgb);
  f1_text(f, 127, 120, w.speed, kFlLight, F1Font::F8, F1Align::RIGHT);
}

// 192x64 and 256x64: a card from column x to the right edge.
inline void tilt_card(F1Frame &f, const FlScene &s, int x) {
  FlrWords w = flr_words(s);
  const Plane &p = s.sky->p[s.card];
  const int room = f.w - 1 - x;
  f1_rect(f, x - 5, 1, x - 4, 62, tone(p));
  const F1Font name = flr_fit(w.label, room, F1Font::F16);
  f1_text(f, x, name == F1Font::F16 ? 0 : 2, w.label, p.emergency ? kFlRed : kFlGold, name);
  const F1Font sub = flr_fit(w.sub, room, f.w >= 256 ? F1Font::F16 : F1Font::F12);
  f1_text(f, x, sub == F1Font::F16 ? 16 : 18, w.sub, kFlWhite, sub);
  if (s.quiet) {
    snprintf(w.type, sizeof(w.type), "%s %.11s", f.w >= 256 ? "Quiet sky," : "Quiet,", s.radius);
    w.speed[0] = '\0';
  } else if ((int) strlen(w.type) * 5 > room) {
    snprintf(w.type, sizeof(w.type), "%s", p.type);
  }
  flr_small_text(f, x, 34, w.type, kFlLight);
  auto beside = [&]() { return x + (int) strlen(w.type) * 5 + 5 + f1_text_w(w.speed, F1Font::F8) <= f.w - 1; };
  if (!beside())
    flr_tight(w.speed);
  if (beside())
    f1_text(f, f.w - 1, 34, w.speed, kFlLight, F1Font::F8, F1Align::RIGHT);
  vr(f, x, 46, p);
  f1_text(f, vrate_dir(p.vrate_fpm) ? x + 10 : x, 44, w.alt, kFlWhite);
  if (w.overhead && f1_text_w(w.where, F1Font::F8) > room)
    snprintf(w.where, sizeof(w.where), "Over in %ds", w.secs);
  f1_text(f, x, 54, w.where, w.last_rgb);
}

inline void tilted(F1Frame &f, const FlScene &s) {
  fl_frame_clear(f);
  if (f.w == 64) {
    tilted_scene(f, s, {32, 29, 31, 15, 13, 45, 0.8f, 0});
    tilt_small_words(f, s);
  } else if (f.h == 128) {
    tilted_scene(f, s, {64, 60, 62, 28, 32, 92, 1.35f, 128});
    tilt_square_words(f, s);
  } else if (f.w == 128) {
    tilted_scene(f, s, {64, 33, 62, 19, 17, 54, 1.1f, 0});
    tilt_line(f, s);
  } else {
    const int sw = f.w >= 256 ? 160 : 118;
    tilted_scene(f, s, {sw / 2, 41, sw / 2 - 2.0f, 20, 20, 63, 1.15f, f.w >= 256 ? sw : 0});
    tilt_card(f, s, sw + 6);
  }
}

}  // namespace flt
}  // namespace espn
