// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// The golf "Your golfer" scorecard: the layout math, with no drawing in it.
//
// The card shows one golfer's current round as 18 cells, the front nine on
// the top row and the back nine below, each in the colour of the result on
// that hole (golf_scorecard_draw.h paints them). Above the cells the page
// writes the name in the golfer's colour, the place, the total, today, thru
// and the hole they're on. A golfer whose tour sends no holes (the LPGA,
// some DP World events) gets the rounds only, with no cells.
//
// Hole pars come from the page (golf_page.h golf_card_pars(): ESPN's to-par
// for each hole the golfer played, so a round on the second course of a
// two-course week gets that course's pars). A round whose strokes don't add
// up to the round's to-par ESPN sends with those pars, or that has a played
// hole with no par, keeps plain cells, and today is ESPN's number.
//
// Pure functions over fixed arrays: no ESPHome, no heap. Host-tested in
// tests/test_golf_scorecard.cpp. Pixel positions and timings match the
// design mockup at 128x64 and 64x64.
#include <array>
#include <cstddef>
#include <cstdint>

#include "golf_scores.h"

namespace golf {

using espn::golf::GolfCompetitor;
using espn::golf::kHoles;
using espn::golf::kNotPlayed;
using espn::golf::kRounds;

// Par of each hole, hole 1 first. 0 means the course didn't give one.
using CoursePars = std::array<uint8_t, kHoles>;

// The result on one hole, which picks its cell's colours.
enum class HoleClass : uint8_t {
  kNotPlayed = 0,
  kNoPar,    // played, but the par isn't known: a plain cell
  kAce,      // a hole in one: gold, like an eagle
  kEagle,    // two or more under: gold
  kBirdie,   // one under: red
  kPar,      // plain
  kBogey,    // one over: blue
  kDouble,   // two or more over: purple
};
constexpr int kHoleClasses = 8;

// The mockup's hole_colours(): a hole in one is an ace whatever the par.
inline HoleClass hole_class(uint8_t strokes, uint8_t par) {
  if (strokes == 0) return HoleClass::kNotPlayed;
  if (strokes == 1) return HoleClass::kAce;
  if (par == 0) return HoleClass::kNoPar;
  int d = static_cast<int>(strokes) - static_cast<int>(par);
  if (d <= -2) return HoleClass::kEagle;
  if (d == -1) return HoleClass::kBirdie;
  if (d == 0) return HoleClass::kPar;
  if (d == 1) return HoleClass::kBogey;
  return HoleClass::kDouble;
}

// A cell's fill and the colour of the strokes digit the page writes on it,
// as 0xRRGGBB. has_fill false leaves the cell black.
struct HoleColours {
  uint32_t fill;
  uint32_t text;
  bool has_fill;
};

// From the mockup's gfx.py, indexed by HoleClass.
constexpr uint32_t kCardWhite = 0xE1E1E1;  // (225, 225, 225)
inline constexpr HoleColours kHoleColours[kHoleClasses] = {
    {0x000000, 0x000000, false},     // not played: the draw code's dot instead
    {0x000000, kCardWhite, false},   // no par
    {0xFFBE00, 0x000000, true},      // ace (255, 190, 0)
    {0xFFBE00, 0x000000, true},      // eagle
    {0xC81414, 0xFFFFFF, true},      // birdie (200, 20, 20)
    {0x000000, kCardWhite, false},   // par
    {0x1E46C8, 0xFFFFFF, true},      // bogey (30, 70, 200)
    {0x5A148C, 0xFFFFFF, true},      // double or worse (90, 20, 140)
};

inline const HoleColours &hole_colours(HoleClass c) { return kHoleColours[static_cast<int>(c)]; }

// Where everything sits on one panel width. The page writes the text at
// these spots; the draw code paints the cells.
struct CardGeom {
  int16_t cell_x0;       // left edge of the first cell in a row
  int16_t cell_pitch;    // from one cell's left edge to the next
  int16_t cell_w, cell_h;
  int16_t cell_y[2];     // top of the front nine's cells, then the back nine's
  int16_t number_y[2];   // hole numbers above each row (wide only), -1 for none
  int16_t name_y;        // the name, total and place
  int16_t line2_y;       // 128: "R4 -1  THRU 13  ON 14 P4"; 64: place, thru
  int16_t today_y;       // 64 only: "R4 -1" under the cells; -1 on 128
  int16_t on_y;          // 64 only: "ON 14 P4"; -1 on 128
  int8_t per_row;        // cells in a row: 9, or all 18 in one
  bool big;              // the strokes in the 16 px font (the 8 px one twice the size)
};

// 128 wide: the name in the 12 px font, cells 13 x 11 with the hole number
// over each. Narrower gets the 64 layout: cells 6 x 10, no hole numbers,
// today and the next hole under the card. The 128 x 128 square: the two
// rows of nine, cells 13 x 22 with the strokes twice the size. The 256 x 64
// strip: all 18 in one row of cells 13 x 24 under the name.
inline constexpr CardGeom kCardGeom[4] = {
    {1, 14, 13, 11, {29, 50}, {21, 42}, 0, 12, -1, -1, 9, false},   // 128 x 64
    {1, 7, 6, 10, {20, 32}, {-1, -1}, 0, 9, 46, 55, 9, false},      // 64 x 64
    {1, 14, 13, 22, {65, 105}, {56, 96}, 0, 44, -1, -1, 9, true},  // 128 x 128
    {2, 14, 13, 24, {38, 38}, {29, 29}, 0, 3, -1, -1, 18, true},   // 256 x 64
};

inline const CardGeom &card_geom(int width, int height = 64) {
  if (width >= 128 && height >= 128) return kCardGeom[2];
  if (width >= 256) return kCardGeom[3];
  return kCardGeom[width >= 128 ? 0 : 1];
}

struct CardRect {
  int16_t x, y, w, h;
};

// The cell of hole `hole` (1 to 18): holes 1 to 9 left to right on the top
// row, 10 to 18 below; on the strip, 1 to 18 in one row.
inline CardRect card_cell(int width, int hole, int height = 64) {
  const CardGeom &g = card_geom(width, height);
  int i = hole - 1;
  int row = i / g.per_row, col = i % g.per_row;
  return CardRect{static_cast<int16_t>(g.cell_x0 + col * g.cell_pitch), g.cell_y[row], g.cell_w, g.cell_h};
}

// Top left of the strokes digit (5 x 8 font, or 10 x 16 when big) in a
// cell, as the mockup centres it.
inline void card_digit_xy(const CardRect &r, int &x, int &y, bool big = false) {
  const int w = big ? 10 : 5, h = big ? 16 : 8;
  x = r.x + (r.w - w) / 2 + (r.w - w) % 2;
  y = r.y + (r.h - h) / 2;
}

// Rounds only (no hole data): four boxes on the two rows of cells, rounds
// 1 and 2 on top, 3 and 4 below, for the page to write "R1 -7" in; on the
// strip's one row, all four side by side.
inline CardRect card_round_box(int width, int round, int height = 64) {
  const CardGeom &g = card_geom(width, height);
  int span = g.per_row * g.cell_pitch - 1;  // the width of a row of cells
  const int per = g.per_row > 9 ? 4 : 2;      // boxes in a row
  int w = (span - (per - 1)) / per;
  int r = round - 1;
  int row = r / per, col = r % per;
  return CardRect{static_cast<int16_t>(g.cell_x0 + col * (w + 1)), g.cell_y[row], static_cast<int16_t>(w),
                  g.cell_h};
}

// The card's clock: cell k in play order lights at k * kCardLightStep
// seconds, the first at once; the hole they're on blinks twice a second.
constexpr float kCardLightStep = 0.09f;
constexpr float kCardDuration = 8.0f;

// The round the card shows, worked out once per ESPN read.
struct CardRound {
  uint8_t round = 0;       // 1 to 4; 0 = no hole data, rounds only
  uint8_t thru = 0;        // holes played in it
  uint8_t start_hole = 0;  // the tee they started on (1 or 10, any for a shotgun); 0 = none
  uint8_t on_hole = 0;     // the next hole to play; 0 when the round is done
  uint8_t on_par = 0;      // its par, 0 if unknown
  bool pars_fit = false;   // the course's pars add up to ESPN's to-par for this round
  int8_t today = 0;        // the round to par so far
  bool today_known = false;
  // Holes in the order they're played from start_hole, played ones first.
  std::array<uint8_t, kHoles> play_order{};
  std::array<HoleClass, kHoles> cls{};  // by hole, hole 1 first
};

// The total to par over the rounds ESPN has a to-par for. -16 is 16 under.
inline int card_total(const GolfCompetitor &g) {
  int t = 0;
  for (int r = 0; r < kRounds; r++)
    if (g.round_to_par[r] != kNotPlayed) t += g.round_to_par[r];
  return t;
}

// The tee a round started on: the first played hole, counting from hole 1,
// whose hole before it (18 before 1) wasn't played. A full round reads from
// hole 1; a round with no hole played gives 0.
inline int card_start_hole(const std::array<uint8_t, kHoles> &strokes) {
  int played = 0;
  for (uint8_t s : strokes) played += s ? 1 : 0;
  if (played == 0) return 0;
  if (played == kHoles) return 1;
  for (int h = 0; h < kHoles; h++) {
    int prev = (h + kHoles - 1) % kHoles;
    if (strokes[h] && !strokes[prev]) return h + 1;
  }
  return 1;
}

inline CardRound card_round(const GolfCompetitor &g, const CoursePars &pars) {
  CardRound c;
  if (g.current_round < 1 || g.current_round > kRounds) return c;
  c.round = g.current_round;
  const std::array<uint8_t, kHoles> &s = g.strokes[c.round - 1];
  c.start_hole = static_cast<uint8_t>(card_start_hole(s));
  // A round with no hole played yet (start_hole 0) is laid out from hole 1.
  const int from = c.start_hole != 0 ? c.start_hole : 1;

  // Play order: played holes from the start tee round, then the rest.
  int n = 0;
  for (int k = 0; k < kHoles; k++) {
    int h = (from - 1 + k) % kHoles;
    if (s[h]) c.play_order[n++] = static_cast<uint8_t>(h + 1);
  }
  c.thru = static_cast<uint8_t>(n);
  for (int k = 0; k < kHoles; k++) {
    int h = (from - 1 + k) % kHoles;
    if (!s[h]) {
      if (c.on_hole == 0) c.on_hole = static_cast<uint8_t>(h + 1);
      c.play_order[n++] = static_cast<uint8_t>(h + 1);
    }
  }

  // Today from the pars, checked against ESPN's to-par for the round.
  int sum = 0;
  bool all_pars = true;
  for (int h = 0; h < kHoles; h++) {
    if (!s[h]) continue;
    if (pars[h] == 0) all_pars = false;
    sum += static_cast<int>(s[h]) - static_cast<int>(pars[h]);
  }
  int8_t espn = g.round_to_par[c.round - 1];
  c.pars_fit = all_pars && c.thru > 0 && (espn == kNotPlayed || sum == espn);
  if (c.pars_fit) {
    c.today = static_cast<int8_t>(sum);
    c.today_known = true;
  } else if (espn != kNotPlayed) {
    c.today = espn;
    c.today_known = true;
  }
  if (c.on_hole && c.pars_fit) c.on_par = pars[c.on_hole - 1];

  for (int h = 0; h < kHoles; h++) c.cls[h] = hole_class(s[h], c.pars_fit ? pars[h] : 0);
  return c;
}

// TV boards star thru for a round that started on the back nine ("9*").
inline bool card_thru_starred(const CardRound &c) {
  return c.start_hole > 1 && c.thru > 0 && c.thru < kHoles;
}

// Cells lit t seconds into the card: one at once, then one every
// kCardLightStep, up to the holes played.
inline int card_lit(const CardRound &c, float t) {
  if (t < 0.0f) return 0;
  int n = static_cast<int>(t / kCardLightStep) + 1;
  return n < c.thru ? n : c.thru;
}

// Whether hole `hole` (1 to 18) is lit at t, so the page writes its strokes.
inline bool card_hole_lit(const CardRound &c, int hole, float t) {
  int lit = card_lit(c, t);
  for (int k = 0; k < lit; k++)
    if (c.play_order[k] == hole) return true;
  return false;
}

// Whether the hole they're on shows its outline at t (on, off, every half
// second).
inline bool card_on_blink(float t) {
  if (t < 0.0f) return false;
  return static_cast<int>(t * 2.0f) % 2 == 0;
}

}  // namespace golf
