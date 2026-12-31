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
  float squash = 0.75f;  // a plane's height for its width, seen from a little above the horizon
};

// 128x128's words, a short line or two in each corner, and the pixels they take.
struct TiltWord {
  char s[24];
  uint32_t rgb;
  int x0, y0, x1, y1;
};
struct TiltCorners {
  TiltWord w[8];
  int n{0};
  void add(const char *s, int x, int y, uint32_t rgb, bool right, int more = 0) {
    if (s[0] == '\0')
      return;
    TiltWord &o = w[n++];
    snprintf(o.s, sizeof(o.s), "%s", s);
    const int len = (int) strlen(o.s) * 5;
    o.rgb = rgb, o.x0 = right ? x - len : x, o.y0 = y, o.x1 = o.x0 + len - 1 + more, o.y1 = y + 7;
  }
};

constexpr float kTiltLight = 3;       // a plane with no room is a light this wide
constexpr uint32_t kTiltTurnMs = 5000;  // how long each half of the 128x64 line stays up

// The stem's pixels. The square root of the height, so low planes separate too.
inline int lift_of(const Plane &p, int most) {
  const float ft = p.alt_ft == kAltUnknown ? 0 : (float) p.alt_ft;
  return 2 + (int) lroundf(sqrtf(std::min(1.0f, std::max(0.0f, ft / 12000.0f))) * (most - 2));
}

// The same for a tilted radar of three rings. It works out an angle only behind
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
inline void tilt_icon(F1Frame &f, int cx, int cy, const Plane &p, uint32_t rgb, float len, float squash, uint32_t ms) {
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
    len *= kHeavy;
  const uint8_t *L = kFtTopL + kind * kArt * kArt, *A = kFtTopA + kind * kArt * kArt;
  const float a = fl_rad(p.track), c = cosf(a), s = sinf(a);
  // Of the picture, for a pixel right and a pixel down: the plane's, then the dark edge's
  int ux[2], uy[2], vx[2], vy[2];
  for (int k = 0; k < 2; k++) {
    const float inv = kOne * 46 / (k == 0 ? len : len + 2.5f);
    ux[k] = (int) (c * inv), vx[k] = (int) (-s * inv);
    uy[k] = (int) (s * inv / squash), vy[k] = (int) (c * inv / squash);
  }
  int ou[9], ov[9];  // the nine samples, a third of a pixel apart
  for (int q = 0; q < 9; q++) {
    ou[q] = ((q % 3 - 1) * ux[0] + (q / 3 - 1) * uy[0]) / 3;
    ov[q] = ((q % 3 - 1) * vx[0] + (q / 3 - 1) * vy[0]) / 3;
  }
  const float round = 1 / (squash * squash);
  const int half = kArt / 2 << 16, r = (int) (kArt * 0.52f * (len + 2.5f) / 46) + 1;
  const int ry = (int) (r * squash) + 1, far = (r + 1) * (r + 1);
  auto inside = [](int u, int v) { return (uint32_t) u < (uint32_t) kArt << 16 && (uint32_t) v < (uint32_t) kArt << 16; };
  for (int y = std::max(0, cy - ry); y <= std::min(f.h - 1, cy + ry); y++)
    for (int x = std::max(0, cx - r); x <= std::min(f.w - 1, cx + r); x++) {
      const int dx = x - cx, dy = y - cy;
      if (dx * dx + (int) (dy * dy * round) > far)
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
    rotor(f, cx + s * len * 0.1f, cy - c * len * 0.1f * squash, len * 0.46f, len * 0.46f * squash, ms);
}

inline bool tilt_covers(const TiltPlane &a, const TiltPlane &b, float squash) {
  const float dx = a.x - b.x, dy = (a.y - b.y) / squash, r = (a.len + b.len) * 0.43f;
  return dx * dx + dy * dy < r * r;
}

// A plane that would be on a corner's words stops short of them on its stem, or
// goes a little farther up it.
inline void tilt_clear(TiltPlane &o, const TiltCorners &words, const Tilt &t) {
  const float r = o.len * 0.55f + 1, ry = r * t.squash;
  float top = 0, low = 2.0f * t.cy;
  for (int i = 0; i < words.n; i++) {
    const TiltWord &w = words.w[i];
    if (o.x + r < w.x0 || o.x - r > w.x1)
      continue;
    if (w.y0 < t.cy)
      top = std::max(top, w.y1 + 1 + ry);
    else
      low = std::min(low, w.y0 - 1 - ry);
  }
  o.y = std::min(low, std::max(top, o.y));
}

// Where each plane is and how big it can be. The one the look is about keeps its size.
inline void tilt_place(const FlScene &s, const Tilt &t, TiltPlane *o, const TiltCorners *words = nullptr) {
  const int n = s.sky->n;
  const float full = kIcon * t.grow / 1.1f, less = std::max(7.0f, full * 0.65f);
  for (int i = 0; i < n; i++) {
    const Plane &p = s.sky->p[i];
    const float d = std::min(1.0f, p.dist_km / s.radius_km), b = fl_rad(p.brg_deg);
    const float x = t.cx + d * (t.rx - 4) * sinf(b), y = t.cy - d * (t.ry - 1) * cosf(b);
    o[i] = {x, y - lift_of(p, t.lift), (int) lroundf(x), (int) lroundf(y),
            i == s.card ? (kBigIcon + 1) * t.grow / 1.1f : full};
    if (words != nullptr)
      tilt_clear(o[i], *words, t);
    else  // the whole picture, dark edge and all, above the words
      o[i].y = std::min(o[i].y, t.bottom - 1.5f - 0.543f * (o[i].len * (heavy(p) ? kHeavy : 1) + 2.5f) * t.squash);
  }
  // All that touch go one size down together, so a line of planes on approach stays alike
  uint32_t touch = 0;
  for (int i = 0; i < n; i++)
    for (int j = 0; j < i; j++)
      if (tilt_covers(o[i], o[j], t.squash))
        touch |= 1u << i | 1u << j;
  for (int i = 0; i < n; i++)
    if (i != s.card && touch >> i & 1)
      o[i].len = less;
  // Then the farther of two that still do is a light
  for (int i = n - 1; i >= 0; i--)
    for (int j = 0; j < n && i != s.card && o[i].len > kTiltLight; j++)
      if ((j < i || j == s.card) && tilt_covers(o[i], o[j], t.squash))
        o[i].len = kTiltLight;
}

inline void tilt_names(F1Frame &f, const FlScene &s, const Tilt &t, const TiltPlane *o, const TiltCorners *words) {
  FlrTaken &taken = flr_taken();
  taken.add(t.cx - 1, t.cy - 1, t.cx + 1, t.cy + 1);
  if (words == nullptr)
    taken.add(t.names, 0, f.w, f.h);
  else
    for (int i = 0; i < words->n; i++)
      taken.add(words->w[i].x0, words->w[i].y0, words->w[i].x1, words->w[i].y1);
  for (int i = 0; i < s.sky->n; i++) {
    const int x = (int) lroundf(o[i].x), y = (int) lroundf(o[i].y), r = (int) (o[i].len / 2);
    taken.add(x - r, y - (int) (r * t.squash), x + r, y + (int) (r * t.squash));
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

inline void tilted_scene(F1Frame &f, const FlScene &s, const Tilt &t, const TiltCorners *words = nullptr) {
  TiltPlane o[kSkyMax];
  tilt_ground(f, t, s.ms);
  home(f, t.cx, t.cy);
  for (int i = 0; words != nullptr && i < words->n; i++) {  // on black, so the rings don't run through them
    const TiltWord &w = words->w[i];
    f1_rect(f, w.x0 - 1, w.y0, w.x1 + 1, w.y1, 0);
    flr_small_text(f, w.x0, w.y0, w.s, w.rgb);
  }
  tilt_place(s, t, o, words);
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
    tilt_names(f, s, t, o, words);
  for (int k = 0; k < s.sky->n; k++) {
    const int i = idx[k];
    const uint32_t c = rgb_of(s, i);
    const int x = o[i].gx, y = (int) lroundf(o[i].y);
    if (o[i].len > kTiltLight) {
      tilt_icon(f, x, y, s.sky->p[i], c, o[i].len, t.squash, s.ms);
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

// 128x128: who and what top left, the route top right, the height bottom left,
// the speed and how far bottom right.
inline void tilt_corner_words(TiltCorners &o, const FlScene &s) {
  FlrWords w = flr_words(s);
  const Plane &p = s.sky->p[s.card];
  auto fits = [&](char *t, size_t n) {
    if (strlen(t) > 9)  // 45 pixels
      snprintf(t, n, "%s", p.type);
  };
  o.add(w.label, 1, 1, p.emergency ? kFlRed : kFlGold, false);
  if (s.quiet)
    snprintf(w.type, sizeof(w.type), "Quiet sky");
  fits(w.type, sizeof(w.type));
  o.add(w.type, 1, 10, kFlLight, false);
  char t[24];
  if (s.route == nullptr)
    fits(w.sub, sizeof(w.sub));
  o.add(w.sub, 127, 1, kFlWhite, true);
  flr_tight(w.alt);
  o.add(w.alt, 1, 119, kFlWhite, false, vrate_dir(p.vrate_fpm) ? 10 : 0);
  if (w.overhead) {
    o.add("Overhead", 127, 110, kFlCyan, true);
    snprintf(t, sizeof(t), "in %d s", w.secs);
  } else {
    if (s.quiet)
      snprintf(w.speed, sizeof(w.speed), "%.11s out", s.radius);
    else
      flr_tight(w.speed);
    o.add(w.speed, 127, 110, kFlLight, true);
    where_text(t, sizeof(t), p, s.metric);
  }
  o.add(t, 127, 119, w.last_rgb, true);
}

inline void tilted_square(F1Frame &f, const FlScene &s) {
  TiltCorners words;
  tilt_corner_words(words, s);
  tilted_scene(f, s, {64, 75, 63, 44, 24, 127, 1.35f, 128, 0.86f}, &words);
  const Plane &p = s.sky->p[s.card];
  char alt[16];
  alt_text(alt, sizeof(alt), p, s.metric);
  flr_tight(alt);
  if (alt[0] != '\0')
    vr(f, 1 + (int) strlen(alt) * 5 + 2, 121, p);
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
    tilted_square(f, s);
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
