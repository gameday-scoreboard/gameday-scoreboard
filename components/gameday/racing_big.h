// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The F1 page on a bigger screen, two rows of two modules (128x128) or four
// in a row (256x64). f1_page_draw is what the page calls at every size: one
// and two modules go on to f1_draw (racing_page.h), whose scenes take turns.
//
// A bigger screen has room for the whole race at once, so the owner's scenes
// don't take turns there. While a race runs, two looks do: the big track, the
// circuit with every car and a line about the followed driver (the leader
// when nobody is followed), with the gap ribbon beside it on four in a row;
// and the timing tower, the top ten with their gaps, a smaller map and the
// closest battle. The rest of the weekend it is the running order, the next
// session, the moments and the messages, each laid out for the screen.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "racing_page.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// Director's scenes on a bigger screen: the track while a race runs, and
// nothing (the running order) once its flag is out.
inline uint8_t f1_big_scenes(const F1Race &r) {
  return r.flag == F1Flag::CHECKER ? 0 : (uint8_t) (1 << (uint8_t) F1Scene::TRACK);
}

// Three modules in a row (192x64): the 128x64 page with a short timing
// tower beside it (f1_three_wide below).
inline bool f1_tower_beside(const F1Frame &f) { return !f1_big(f) && f.w >= 192 && f.h == 64; }

// Whether the screen shows gaps for cars the owner's scenes may not need,
// a bigger screen or three in a row with its tower: then each round reads
// drivers for every scene (f1_pick_reads), not only the ones picked.
inline bool f1_reads_every_car(const F1Frame &f) { return f1_big(f) || f1_tower_beside(f); }

enum class F1Look : uint8_t { TRACK, TOWER, COUNT };
// How long each look stays up, as the Flights page's do.
constexpr uint32_t kF1LookMs = 24000;

// The look for this frame: the one the owner picked (f1look, racing_settings.h),
// or in turns the big track first, then each in turn. A pick holds the turn at
// its look, so back on turns that look has a whole turn before the other.
inline F1Look f1_big_look(F1PageState &ps, uint32_t now_ms, uint8_t pick = 0) {
  if (pick >= 1 && pick < kF1LookPicks) {
    ps.look = (uint8_t) (pick - 1);
    ps.look_ms = now_ms == 0 ? 1 : now_ms;
    return (F1Look) ps.look;
  }
  if (ps.look_ms == 0) {
    ps.look_ms = now_ms;
  } else if (now_ms - ps.look_ms >= kF1LookMs) {
    ps.look = (uint8_t) ((ps.look + 1) % (uint8_t) F1Look::COUNT);
    ps.look_ms = now_ms;
  }
  return (F1Look) ps.look;
}

namespace detail {

// The Grand Prix in at most `most` characters: "SAUDI ARABIAN GP", without
// the GP, or its first word ("BARCELONA" of "BARCELONA-CATALUNYA").
inline void f1_gp_short(char *out, size_t n, const char *name, int most) {
  char place[kF1NameMax];
  snprintf(place, sizeof(place), "%s", name);
  char *gp = strstr(place, " GRAND");
  if (gp == nullptr)
    gp = strstr(place, " GP");
  if (gp != nullptr)
    *gp = '\0';
  int len = snprintf(out, n, gp != nullptr ? "%s GP" : "%s", place);
  if (len > most)
    len = snprintf(out, n, "%s", place);
  if (len > most) {
    place[strcspn(place, " -")] = '\0';
    len = snprintf(out, n, "%s", place);
  }
  if (len > most)
    out[0] = '\0';
}

// The lap (or the session) and the flag from (x, y); returns the x after them.
inline int f1_big_lap(F1Frame &f, const F1PageIn &in, int x, int y) {
  char t[24];
  f1_lap_text(t, sizeof(t), *in.race, in.session);
  f1_text(f, x, y, t, kF1White);
  return f1_flag_box(f, x + f1_text_w(t, F1Font::F8) + 2, y, in.race->flag);
}

// The lap and the flag, and the Grand Prix at the right.
inline void f1_big_header(F1Frame &f, const F1PageIn &in, int x, int y) {
  char t[32];
  x = f1_big_lap(f, in, x, y);
  if (in.weekend == nullptr)
    return;
  f1_gp_short(t, sizeof(t), in.weekend->name, (f.w - 1 - x - 4) / f1_cell_w(F1Font::F8));
  f1_text(f, f.w - 1, y, t, kF1Grey, F1Font::F8, F1Align::RIGHT);
}

// The leader's and the followed driver's codes beside their dots, between
// rows y0 and y1. Of the four corners of its dot a code takes the one over
// the fewest cars and the least track, the leader's starting above and the
// followed driver's below, and stays there until another is clearly better.
inline void f1_big_tags(F1Frame &f, const F1PageIn &in, F1PageState &ps, const F1Named (&named)[2], int y0, int y1) {
  const F1Race &r = *in.race;
  const int w = 3 * f1_cell_w(F1Font::F8), h = f1_cell_h(F1Font::F8);
  const int stride = f.stride > 0 ? f.stride : f.w;
  const uint16_t track = f1_565(kF1TrackRgb);
  int lx = -w, ly = -h;  // the leader's code, off the screen until it is placed
  for (int k = 1; k >= 0; k--) {
    if (!named[k].on)
      continue;
    int best = -1, best_cost = 0, best_x = 0, best_y = 0;
    for (int c = 0; c < 4; c++) {  // 1: left of the dot, 2: the other side of it up or down
      const int x = (c & 1) != 0 ? named[k].x - 4 - w : named[k].x + 5;
      const bool above = (k == 1) != ((c & 2) != 0);
      int y = named[k].y + (above ? -11 : 3);
      y = y < y0 ? y0 : (y + h - 1 > y1 ? y1 - h + 1 : y);
      if (x < 0 || x + w > f.w - 1 || (x < lx + w && lx < x + w && y < ly + h && ly < y + h))
        continue;
      int cost = c == ps.tag[k] ? 0 : 24;  // six pixels of a car
      for (int yy = y; f.px != nullptr && yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) {
          const uint16_t p = f.px[yy * stride + xx];
          cost += p == 0 ? 0 : (p == track ? 1 : 4);
        }
      if (best < 0 || cost < best_cost) {
        best = c;
        best_cost = cost;
        best_x = x;
        best_y = y;
      }
    }
    if (best < 0)
      continue;
    ps.tag[k] = (uint8_t) best;
    if (k == 1) {
      lx = best_x;
      ly = best_y;
    }
    const F1Car &car = r.car[k == 1 ? 0 : in.follow];
    f1_text(f, best_x, best_y, car.code, k == 1 ? f1_on_black(car.rgb) : kF1Yellow);
  }
}

// The followed driver's gap to the car ahead, as each lap began: closing
// when the last lap took at least 0.1 s off it. After laps with no gap, or
// with the page away, the next one starts over.
inline void f1_big_trend(const F1Race &r, int me, F1PageState &ps) {
  int32_t gap;
  if (me < 1 || !f1_rel_gap(r, me - 1, me, gap))
    return;
  const uint32_t a = r.car[me - 1].id, b = r.car[me].id;
  if (ps.line_a != a || ps.line_b != b) {
    ps.line_a = a;
    ps.line_b = b;
    ps.line_closing = false;
  } else if (ps.line_lap == r.lap) {
    return;
  } else {
    ps.line_closing = r.lap == ps.line_lap + 1 && ps.line_gap - gap >= 100;
  }
  ps.line_gap = gap;
  ps.line_lap = r.lap;
}

// The line about the followed driver, or the leader: place and code at
// (x, y), the gap to the car ahead, and words on who that is. A lapped car has
// no gap from ESPN, so its words are the laps it is down. The square has the
// gap at the right and the words under it with the car behind; four in a
// row has it all on one line.
inline void f1_big_line(F1Frame &f, const F1PageIn &in, F1PageState &ps, int x, int y) {
  const F1Race &r = *in.race;
  const bool square = f.h >= 128;
  const int me = in.follow >= 0 ? in.follow : 0;
  const F1Car &c = r.car[me];
  char t[26], g[12];
  f1_rect(f, x, y, x + 1, y + 11, c.rgb);
  if (c.out)
    snprintf(t, sizeof(t), "%s", c.code);
  else
    snprintf(t, sizeof(t), "P%u %s", (unsigned) (me + 1), c.code);
  f1_text(f, x + 4, y, t, kF1Yellow, F1Font::F12);
  const int gx = square ? f.w - 1 : x + 4 + f1_text_w(t, F1Font::F12) + 6;
  const F1Align ga = square ? F1Align::RIGHT : F1Align::LEFT;
  const int wx = square ? x + 4 : f.w - 1, wy = square ? y + 13 : y + 3;
  const F1Align wa = square ? F1Align::LEFT : F1Align::RIGHT;
  if (c.out) {
    f1_text(f, gx, y, "OUT", kF1Red, F1Font::F12, ga);
    return;
  }
  int32_t gap;
  if (me == 0) {
    if (r.n > 1 && f1_rel_gap(r, 0, 1, gap)) {
      f1_gap_text(g, sizeof(g), gap, 4);
      snprintf(t, sizeof(t), "leads %s by %s", r.car[1].code, g);
    } else {
      snprintf(t, sizeof(t), "leads");
    }
    f1_text(f, wx, wy, t, kF1Grey, F1Font::F8, wa);
    return;
  }
  const bool known = f1_rel_gap(r, me - 1, me, gap);
  const uint8_t down = f1_laps_down(r, (uint8_t) me);
  const bool closing = known && ps.line_closing;
  if (known) {
    f1_gap_text(g, sizeof(g), gap, 4);
    snprintf(t, sizeof(t), "+%s", g);
    f1_text(f, gx, y, t, closing ? kF1Green : kF1White, F1Font::F12, ga);
  }
  if (!known && down > 0)
    snprintf(t, sizeof(t), down == 1 ? "%u lap down" : "%u laps down", (unsigned) down);
  else
    snprintf(t, sizeof(t), closing ? "closing on %s" : "behind %s", r.car[me - 1].code);
  f1_text(f, wx, wy, t, kF1Grey, F1Font::F8, wa);
  if (square && me + 1 < r.n && !r.car[me + 1].out && f1_rel_gap(r, me, me + 1, gap)) {
    f1_gap_text(g, sizeof(g), gap, 3);
    snprintf(t, sizeof(t), "+%s", g);
    f1_text(f, f.w - 1, wy, t, kF1Grey, F1Font::F8, F1Align::RIGHT);
    f1_text(f, f.w - 5 - f1_text_w(t, F1Font::F8), wy, r.car[me + 1].code, kF1Grey, F1Font::F8, F1Align::RIGHT);
  }
}

// Every car on one line from x0 to x1, the leader at the right and the rest
// back from it by their gaps, the lapped at the left end. From the leader
// back, each car with room for its code has it above; the followed driver's
// is below.
inline void f1_big_ribbon(F1Frame &f, const F1PageIn &in, int x0, int x1, int y) {
  const F1Race &r = *in.race;
  uint8_t nogap;
  const int span = f1_gap_span(r, nogap), w = 3 * f1_cell_w(F1Font::F8);
  f1_line(f, x0, y, x1, y, kF1Dim);
  int at[kF1Cars];
  for (uint8_t i = 0; i < r.n; i++) {
    const int32_t g = f1_gap(r, i), far = span * 1000;
    const bool shown = !r.car[i].out && (g >= 0 || f1_laps_down(r, i) > 0);
    at[i] = shown ? x1 - 4 - (int) std::lround((float) (x1 - x0 - 8) * (g >= 0 && g < far ? g : far) / far) : -1;
  }
  auto bar = [&](int i, int tall) { f1_rect(f, at[i] - 1, y - tall, at[i] + 1, y + tall, r.car[i].rgb); };
  auto tag = [&](int i) {
    const int x = at[i] - w / 2;
    return x < x0 ? x0 : (x + w > x1 + 1 ? x1 + 1 - w : x);
  };
  for (int i = (int) r.n - 1; i >= 0; i--)
    if (at[i] >= 0)
      bar(i, 3);
  int last = x1 + 4;  // the left edge of the code before, so the first fits
  for (uint8_t i = 0; i < r.n; i++) {
    if (at[i] < 0 || (int) i == in.follow || tag(i) + w + 3 > last)
      continue;
    last = tag(i);
    f1_text(f, last, y - 13, r.car[i].code, f1_on_black(r.car[i].rgb));
  }
  if (in.follow >= 0 && at[in.follow] >= 0) {
    bar(in.follow, 4);
    f1_text(f, tag(in.follow), y + 6, r.car[in.follow].code, kF1Yellow);
  }
}

// The circuit in this look's box. The cars' trails are places on the panel,
// so they start over when the box moves.
inline void f1_big_fit(F1PageState &ps, const F1Outline &o, int x, int y, int w, int h) {
  if (ps.fit.bx != x)  // no two looks' boxes start at the same x
    for (F1Glide &g : ps.car)
      g.nt = 0;
  ps.fit.fit(o, x, y, w, h);
}

inline void f1_big_track(F1Frame &f, const F1PageIn &in, F1PageState &ps) {
  F1Named named[2];
  if (f.h >= 128) {
    f1_big_fit(ps, in.outline, 6, 12, 116, 87);
    f1_track_map(f, in, ps, true, named);
    f1_big_header(f, in, 2, 2);  // clear of a caution's border
    f1_big_tags(f, in, ps, named, 11, 101);
    f1_line(f, 0, 103, f.w - 1, 103, kF1Dim);
    f1_big_line(f, in, ps, 1, 106);
  } else {
    f1_big_fit(ps, in.outline, 3, 3, 90, 58);
    f1_track_map(f, in, ps, false, named);
    f1_big_header(f, in, 100, 2);
    f1_big_ribbon(f, in, 100, 254, 30);
    f1_big_line(f, in, ps, 100, 47);
  }
  f1_caution(f, *in.race);
}

// One car of the timing tower from x: its place, its team's colour, its code,
// and its gap to the leader in at most four characters, "0.8", "41.0", "104".
inline void f1_big_tower_row(F1Frame &f, const F1PageIn &in, uint8_t i, int x, int y) {
  const F1Race &r = *in.race;
  const F1Car &c = r.car[i];
  char t[16];
  snprintf(t, sizeof(t), "%u", (unsigned) (i + 1));
  f1_text(f, x + 11, y, t, kF1Grey, F1Font::F8, F1Align::RIGHT);
  f1_rect(f, x + 12, y, x + 13, y + 6, c.rgb);
  f1_text(f, x + 15, y, c.code, (int) i == in.follow ? kF1Yellow : kF1White);
  const int32_t gap = f1_gap(r, i);
  const uint8_t down = f1_laps_down(r, i);
  t[0] = '\0';
  if (c.out)
    snprintf(t, sizeof(t), "OUT");
  else if (gap > 0)
    snprintf(t, sizeof(t), gap < 99950 ? "%.1f" : "%.0f", gap / 1000.0);
  else if (down > 0)
    snprintf(t, sizeof(t), "+%uL", (unsigned) down);
  f1_text(f, x + 54, y, t, c.out ? kF1Red : kF1Grey, F1Font::F8, F1Align::RIGHT);
}

// The closest pair in the top ten from (x, y), 66 px wide: the chaser left,
// the car ahead right, and their gap, green within a second. An arrow after
// it says the chaser has been closing.
inline void f1_big_battle(F1Frame &f, const F1PageIn &in, F1PageState &ps, int x, int y) {
  const F1Race &r = *in.race;
  const int w = 66, bw = (w - 4) / 2;
  const F1Battle b = f1_battle(in, ps, *in.race);
  if (b.a < 0) {
    f1_text(f, x + w / 2, y + 18, "NO BATTLE", kF1Grey, F1Font::F8, F1Align::CENTER);
    return;
  }
  char t[24];
  snprintf(t, sizeof(t), "BATTLE FOR P%u", (unsigned) (b.a + 1));
  f1_text(f, x, y, t, kF1Grey);
  f1_block(f, x, y + 10, &r.car[b.a + 1], bw, 14, F1Font::F12);
  f1_block(f, x + bw + 4, y + 10, &r.car[b.a], bw, 14, F1Font::F12);
  const uint32_t rgb = b.gap < 1000 ? kF1Green : kF1White;
  const bool closing = b.per_lap <= -50;
  f1_gap_text(t, sizeof(t), b.gap, 4);
  const int cx = x + w / 2 - (closing ? 6 : 0);
  f1_text(f, cx, y + 26, t, rgb, F1Font::F16, F1Align::CENTER);
  if (closing)
    for (int k = 0; k < 6; k++)
      f1_line(f, cx + 20 + k, y + 29 + k, cx + 20 + k, y + 39 - k, rgb);
}

inline void f1_big_tower(F1Frame &f, const F1PageIn &in, F1PageState &ps) {
  const bool square = f.h >= 128;
  F1Named named[2];
  if (square)
    f1_big_fit(ps, in.outline, 60, 13, 65, 62);
  else
    f1_big_fit(ps, in.outline, 121, 4, 60, 56);
  f1_track_map(f, in, ps, false, named);
  // The top ten; the followed driver takes the last row from further back
  for (uint8_t k = 0; k < 10 && k < in.race->n; k++) {
    const uint8_t i = k == 9 && in.follow > 9 ? (uint8_t) in.follow : k;
    if (square)
      f1_big_tower_row(f, in, i, 0, 12 + k * 11);
    else
      f1_big_tower_row(f, in, i, k / 5 * 58, 12 + k % 5 * 10);
  }
  if (square) {
    f1_big_header(f, in, 2, 2);
    f1_line(f, 55, 11, 55, f.h - 1, kF1Dim);
    f1_big_battle(f, in, ps, 59, 82);
  } else {
    f1_big_lap(f, in, 2, 2);
    f1_line(f, 116, 0, 116, f.h - 1, kF1Dim);
    f1_line(f, 185, 0, 185, f.h - 1, kF1Dim);
    f1_big_battle(f, in, ps, 189, 4);
  }
  f1_caution(f, *in.race);
}

// One car of the running order, between x0 and x1: its place, its team's
// colour, its code, and its gap to the leader.
inline void f1_big_row(F1Frame &f, const F1PageIn &in, uint8_t i, int x0, int x1, int y) {
  const F1Race &r = *in.race;
  const F1Car &c = r.car[i];
  char t[16], g[12];
  snprintf(t, sizeof(t), "%u", (unsigned) (i + 1));
  f1_text(f, x0 + 12, y, t, kF1Grey, F1Font::F8, F1Align::RIGHT);
  f1_rect(f, x0 + 14, y, x0 + 15, y + 6, c.rgb);
  f1_text(f, x0 + 18, y, c.code, (int) i == in.follow ? kF1Yellow : kF1White);
  const int32_t gap = f1_gap(r, i);
  const uint8_t down = f1_laps_down(r, i);
  t[0] = '\0';
  if (c.out) {
    snprintf(t, sizeof(t), "OUT");
  } else if (i == 0 && f1_racing(r.kind) && r.state != F1State::PRE) {
    snprintf(t, sizeof(t), "LEADER");
  } else if (gap > 0) {
    f1_gap_text(g, sizeof(g), gap, 6);
    snprintf(t, sizeof(t), "+%s", g);
  } else if (down > 0) {
    snprintf(t, sizeof(t), "+%uL", (unsigned) down);
  }
  f1_text(f, x1, y, t, c.out ? kF1Red : kF1Grey, F1Font::F8, F1Align::RIGHT);
}

// The running order, twelve cars: down the square, in two columns of six on
// four in a row. The followed driver takes the last row from further back.
inline void f1_big_order(F1Frame &f, const F1PageIn &in) {
  f1_big_header(f, in, 1, 0);
  for (uint8_t k = 0; k < 12 && k < in.race->n; k++) {
    const uint8_t i = k == 11 && in.follow > 11 ? (uint8_t) in.follow : k;
    if (f.h >= 128)
      f1_big_row(f, in, i, 0, f.w - 1, 10 + k * 10);
    else
      f1_big_row(f, in, i, k / 6 * 132, k / 6 * 132 + 123, 10 + k % 6 * 9);
  }
  f1_caution(f, *in.race);
}

inline void f1_big_moment(F1Frame &f, const F1PageIn &in) {
  const F1Race &r = *in.race;
  const F1Moment &m = in.dir->playing;
  const uint32_t age = in.now_ms - in.dir->play_ms;
  const bool square = f.h >= 128;
  const int mid = f.w / 2;
  char t[26];
  switch (m.kind) {
    case F1MomentKind::LIGHTS: {
      // Five columns of red lights, one more each second, then all out
      const bool gone = age >= 5600;
      const int on = gone ? 0 : (age / 1000 + 1 > 5 ? 5 : (int) (age / 1000) + 1);
      const int step = square ? 25 : 46, half = square ? 10 : 14, rad = square ? 8 : 6;
      const int top = square ? 14 : 3, row = square ? 22 : 16;
      for (int i = 0; i < 5; i++) {
        const int x = mid + (i - 2) * step;
        f1_rect(f, x - half, top, x + half, top + 2 * row + 2, 0x191919);
        for (int j = 0; j < 2; j++)
          f1_disc(f, x, top + 1 + row / 2 + j * row, rad, i < on ? kF1Red : 0x320000);
      }
      if (gone) {
        f1_text(f, mid, square ? 74 : 39, "LIGHTS OUT", kF1White, F1Font::F16, F1Align::CENTER);
        f1_text(f, mid, square ? 96 : 55, "AND AWAY WE GO", kF1Green, square ? F1Font::F12 : F1Font::F8,
                F1Align::CENTER);
      }
      break;
    }
    case F1MomentKind::OVERTAKE: {
      const F1Car *a = f1_find(r, m.a), *b = f1_find(r, m.b);
      snprintf(t, sizeof(t), "FOR P%u", (unsigned) m.pos);
      if (square)
        f1_text(f, mid, 10, t, kF1White, F1Font::F16, F1Align::CENTER);
      else
        f1_text(f, 1, 0, t, kF1White, F1Font::F12);
      float u = ((float) age - 500.0f) / 2500.0f;
      u = u < 0 ? 0 : (u > 1 ? 1 : u);
      u = u * u * (3 - 2 * u);
      const int w = square ? 44 : 56, h = square ? 24 : 17, top = square ? 36 : 12;
      const int from = square ? 4 : 30, to = f.w - w - from;
      f1_block(f, mid - w / 2, top, b, w, h, F1Font::F16);
      f1_block(f, from + (int) std::lround(u * (to - from)), top + h + 2, a, w, h, F1Font::F16);
      if (age >= 3000 && a != nullptr && b != nullptr) {
        snprintf(t, sizeof(t), "%s PASSES %s", a->code, b->code);
        f1_text(f, mid, square ? 100 : 51, t, kF1White, F1Font::F12, F1Align::CENTER);
      }
      break;
    }
    case F1MomentKind::FINISH: {
      if (age < 5000) {
        // A waving chequered flag, and the winner
        for (int gx = 0; gx < f.w; gx += 8) {
          const int off = (int) std::lround(3 * f1_wave(gx / 18.0f + age / 250.0f));
          for (int gy = -8; gy < f.h + 8; gy += 8)
            if (((gx / 8) + ((gy + 8) / 8)) % 2 == 0)
              f1_rect(f, gx, gy + off, gx + 7, gy + off + 7, kF1White);
        }
        const F1Car *w = f1_find(r, m.podium[0]);
        if (w != nullptr && square) {
          f1_rect(f, 26, 28, 101, 99, 0x000000);
          f1_text(f, mid, 31, w->code, kF1White, F1Font::F32, F1Align::CENTER);
          f1_text(f, mid, 65, "WINS", kF1White, F1Font::F32, F1Align::CENTER);
        } else if (w != nullptr) {
          snprintf(t, sizeof(t), "%s WINS", w->code);
          f1_rect(f, 58, 13, 197, 50, 0x000000);
          f1_text(f, mid, 16, t, kF1White, F1Font::F32, F1Align::CENTER);
        }
      } else {
        // The podium: P2 left, P1 in the middle, P3 right
        static const int kIdx[3] = {1, 0, 2};
        const int step = f.w / 3, bw = step - 2, bh = square ? 18 : 16;
        const int tops[3] = {square ? 66 : 28, square ? 46 : 18, square ? 82 : 38};
        for (int k = 0; k < 3; k++) {
          const F1Car *c = f1_find(r, m.podium[kIdx[k]]);
          if (c == nullptr)
            continue;
          const int x = k * step + 1, top = tops[k];
          f1_rect(f, x, top, x + bw - 1, f.h - 1, 0x282828);
          snprintf(t, sizeof(t), "%d", kIdx[k] + 1);
          f1_text(f, x + bw / 2, top + 4, t, kF1White, square ? F1Font::F32 : F1Font::F16, F1Align::CENTER);
          f1_block(f, x + 1, top - bh - 2, c, bw - 2, bh, F1Font::F16);
        }
      }
      break;
    }
    default:
      break;
  }
}

inline void f1_big_next(F1Frame &f, const F1PageIn &in) {
  const bool square = f.h >= 128;
  const int mid = f.w / 2;
  char t[24];
  f1_text(f, mid, square ? 8 : 0, "NEXT", kF1Grey, F1Font::F8, F1Align::CENTER);
  // A name too long for its field lost the end of GRAND PRIX
  const char *title = in.next_title;
  char gp[kF1NameMax + 4];
  if (strstr(title, " GRAND") != nullptr && strstr(title, "GRAND PRIX") == nullptr) {
    f1_gp_short(gp, sizeof(gp), title, square ? f.w / f1_cell_w(F1Font::F16) : (int) sizeof(F1Text::s) - 1);
    title = gp;
  }
  int y = f1_wrap(f, square ? 22 : 9, title, F1Font::F16, kF1White, square ? 2 : 1);
  if (square)
    y += 6;
  f1_text(f, mid, y, in.next_what, kF1Yellow, F1Font::F12, F1Align::CENTER);
  f1_text(f, mid, y + (square ? 16 : 12), in.next_when, kF1White, F1Font::F12, F1Align::CENTER);
  if (in.next_in_s >= 0) {
    f1_countdown(t, sizeof(t), in.next_in_s);
    f1_text(f, mid, square ? 102 : 51, t, kF1Grey, square ? F1Font::F16 : F1Font::F12, F1Align::CENTER);
  }
}

inline void f1_big_message(F1Frame &f, const F1PageIn &in) {
  const bool square = f.h >= 128;
  const int y = f1_wrap(f, square ? 30 : 6, in.msg_title, F1Font::F16, kF1White, square ? 2 : 1);
  f1_wrap(f, y + (square ? 8 : 4), in.msg_sub, F1Font::F12, kF1Grey, square ? 3 : 2);
}

// Three modules in a row (192x64), racing: the 128x64 page on the left and
// a short timing tower in the 64 pixels beside it, the order's first six,
// or beside the order itself the next six. A message or the next session
// centres on the whole screen.
inline F1Screen f1_three_wide(F1Frame &f, const F1PageIn &in, F1PageState &ps) {
  if (in.msg_title[0] != '\0' || !in.live || in.race == nullptr || in.race->n == 0 || in.dir == nullptr)
    return f1_draw(f, in, ps);
  const int w = f.w, stride = f.stride;
  f.stride = stride > 0 ? stride : w;
  f.w = 128;
  f.defer_caution = true;
  const F1Screen s = f1_draw(f, in, ps);
  f.defer_caution = false;
  f.w = w;
  f.stride = stride;
  const F1Race &r = *in.race;
  f1_line(f, 129, 0, 129, f.h - 1, kF1Dim);
  const bool order = s == F1Screen::ORDER;
  // The order's last row is your driver when further back, so its sixth
  // place goes on this side
  const uint8_t from = !order ? 0 : (in.follow >= 6 ? 5 : 6);
  for (uint8_t k = 0; k < 6 && from + k < r.n; k++)
    f1_big_tower_row(f, in, (uint8_t) (from + k), 133, order ? 9 + k * 9 : 2 + k * 10);
  // The borders go around the tower too: the place flash, then the safety
  // car's over its outer line, as on two panels
  if (s == F1Screen::SCENE && in.dir->scene == F1Scene::DRIVER && in.follow >= 0)
    f1_flash_box(f, f1_flash_rgb(ps, in.now_ms));
  if (s == F1Screen::SCENE || order)
    f1_caution(f, r);
  return s;
}

}  // namespace detail

// Draws one frame of the F1 page at any size.
inline F1Screen f1_page_draw(F1Frame &f, const F1PageIn &in, F1PageState &ps) {
  if (!f1_big(f))
    return f1_tower_beside(f) ? detail::f1_three_wide(f, in, ps) : f1_draw(f, in, ps);
  f.nt = 0;
  if (f.px != nullptr)
    memset(f.px, 0, sizeof(uint16_t) * (f.stride > 0 ? f.stride : f.w) * f.h);
  ps.frame++;
  if (in.msg_title[0] != '\0') {
    detail::f1_big_message(f, in);
    return F1Screen::MESSAGE;
  }
  if (!in.live || in.race == nullptr || in.race->n == 0 || in.dir == nullptr) {
    detail::f1_big_next(f, in);
    return F1Screen::NEXT;
  }
  // Every frame, whatever is up, so each lap's first gap is the one kept
  detail::f1_big_trend(*in.race, in.follow, ps);
  if (in.dir->playing.kind != F1MomentKind::NONE) {
    detail::f1_big_moment(f, in);
    return F1Screen::MOMENT;
  }
  if (in.dir->scene == F1Scene::TRACK) {
    if (f1_big_look(ps, in.now_ms, in.look) == F1Look::TOWER)
      detail::f1_big_tower(f, in, ps);
    else
      detail::f1_big_track(f, in, ps);
    return F1Screen::SCENE;
  }
  detail::f1_big_order(f, in);
  return F1Screen::ORDER;
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
