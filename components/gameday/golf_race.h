// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// The golf "leaderboard, made big": the layout math behind its three parts,
// with no drawing in it.
//
// - The race: a lane per golfer, the ball as many strokes from the flag as
//   the golfer trails the lead. When scores change the balls roll and the
//   lanes re-sort, golfers on the same total keeping their old order so
//   only the ones who scored move.
// - How they got here: the place after each round as a climbing line
//   (climb_y).
// - Movers today: the places each golfer moved since the round started
//   (places_moved).
//
// Pure functions over fixed arrays: no ESPHome, no heap. Host-tested in
// tests/test_golf_race.cpp. Timings and pixel positions match the design
// mockup at 128x64 and 64x64.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace golf {

// Golfers in one race: the top six before the change and the top six after,
// so twelve when none of them overlap.
constexpr int kRaceRows = 12;
// Lanes on the screen at most; a golfer sorted below the last lane is off
// the bottom. 64 x 64 and 128 x 64 show three (RaceLayout::lanes).
constexpr int kRaceLanes = 6;
constexpr int kLaneTop = 9;  // y of the first lane, under the 8 px header
constexpr int kLaneH = 9;

// The race part's clock, in seconds from when it appears: the balls roll in
// one lane after another, then the change plays between kChangeStart and
// kChangeStart + kChangeLen, and the golfers who scored flash until kLitEnd.
constexpr float kArriveStart = 0.3f;
constexpr float kArriveStagger = 0.18f;
constexpr float kArriveLen = 1.2f;
constexpr float kChangeStart = 3.6f;
constexpr float kChangeLen = 1.8f;
constexpr float kLitEnd = 7.0f;

// One golfer in the race. Totals are strokes against par (-13 is 13 under).
// A place of 0 means the read didn't give one.
struct RaceRow {
  uint32_t id;           // the golfer's ESPN id
  int16_t total;         // total now
  int16_t prev_total;    // total before the change
  uint8_t place_before;  // place when the round started (1 for T1)
  uint8_t place_now;     // place now
  uint8_t thru;          // holes played in the round, 18 when done
};

// Where the race sits on a panel of a given size.
struct RaceLayout {
  int16_t name_x;   // left edge of the name
  int16_t track_x;  // where the mowed lane starts
  int16_t cup_x;    // the flag: a ball here is leading
  int16_t step;     // pixels a stroke behind the lead
  int16_t track_end{0};        // first x past the mowed lane; 0 for cup_x + 6
  int16_t lane_top{kLaneTop};  // y of the first lane
  int16_t lane_h{kLaneH};      // a lane's height, words and mowed lane together
  int8_t track_y{0};           // the mowed lane's top within its lane
  int8_t track_h{kLaneH - 1};  // the mowed lane's height
  int8_t green{4};             // the green's reach either side of the cup
  int8_t ball{2};              // the ball's size, and its trail's spacing
  int16_t flag_x{0};           // the country flag
  int8_t flag_y{1};
  int16_t place_r{0};          // right edge of the place; 0 for none
  int8_t name_chars{3};        // letters of the name
  bool big{false};             // words in the 12 px font
  int8_t lanes{kRaceLanes};    // lanes on the screen
  // The top three, big: three tall lanes with the name and total beside
  // each and no flag, place or header (the golf page draws the words).
  bool top_three{false};
};

// 128 x 64 and 64 x 64 show the top three, big: three 19 px lanes from
// y 4, the mowed lane filling each but its top and bottom rows, seven
// letters of the name beside it on 128 (the total in the 12 px font at the
// right), three on 64 (the total under the name's line, right of the lane).
// Anything narrower than 128 gets the 64 layout. The 256 x 64 strip shows
// six lanes with place, flag and the whole name; the 128 x 128 square puts
// each golfer's words in the bigger font over a mowed lane as wide as the
// screen.
inline RaceLayout race_layout(int width, int height = 64) {
  if (width >= 128 && height >= 128) {
    RaceLayout l{29, 0, 118, 14};
    l.track_end = 128;
    l.lane_top = 8;
    l.lane_h = 20;
    l.track_y = 12;
    l.track_h = 7;
    l.green = 5;
    l.ball = 3;
    l.flag_x = 20;
    l.flag_y = 4;
    l.place_r = 18;
    l.name_chars = 12;
    l.big = true;
    return l;
  }
  if (width >= 256) {
    RaceLayout l{25, 90, 226, 14};
    l.flag_x = 17;
    l.place_r = 15;
    l.name_chars = 12;
    return l;
  }
  RaceLayout l = width >= 128 ? RaceLayout{0, 38, 104, 8} : RaceLayout{0, 17, 43, 4};
  l.lanes = 3;
  l.top_three = true;
  l.lane_top = 4;
  l.lane_h = 19;
  l.track_y = 1;
  l.track_h = 17;
  l.name_chars = width >= 128 ? 7 : 3;
  return l;
}

inline float clamp01(float t) { return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
// Smoothstep, for the change: slow out, slow in.
inline float ease(float t) {
  t = clamp01(t);
  return t * t * (3.0f - 2.0f * t);
}
// Fast start, slow finish, for a ball rolling in.
inline float ease_out(float t) {
  t = clamp01(t);
  return 1.0f - (1.0f - t) * (1.0f - t);
}

// How far the change has played at time t: 0 before it, 1 after it.
inline float change_progress(float t) { return ease((t - kChangeStart) / kChangeLen); }

// The ball's x for a golfer `behind` strokes back of the lead (fractions
// while a change plays).
inline float ball_x(const RaceLayout &l, float behind) { return l.cup_x - behind * l.step; }

// Places moved since the round started: positive is up the board (T4 to
// T2 is +2), negative down. 0 when either place is unknown.
inline int places_moved(const RaceRow &r) {
  if (r.place_before == 0 || r.place_now == 0) return 0;
  return static_cast<int>(r.place_before) - static_cast<int>(r.place_now);
}

// The lanes before and after a change. Rows come in the order the board
// showed them before the change; slot_before[i] is row i's lane then and
// slot_after[i] its lane after a stable sort on the new totals. Rows past
// kRaceRows are ignored.
struct RaceOrder {
  std::array<uint8_t, kRaceRows> slot_before{};
  std::array<uint8_t, kRaceRows> slot_after{};
  std::array<uint8_t, kRaceRows> row_at_after{};  // row index in each lane after
  uint8_t n = 0;
};

inline RaceOrder race_order(const RaceRow *rows, size_t count) {
  RaceOrder o;
  size_t n = (rows == nullptr) ? 0 : (count > kRaceRows ? static_cast<size_t>(kRaceRows) : count);
  o.n = static_cast<uint8_t>(n);
  for (size_t i = 0; i < n; i++) {
    o.slot_before[i] = static_cast<uint8_t>(i);
    o.row_at_after[i] = static_cast<uint8_t>(i);
  }
  // Insertion sort: stable, so golfers on the same total keep their order.
  for (size_t i = 1; i < n; i++) {
    uint8_t cur = o.row_at_after[i];
    size_t j = i;
    while (j > 0 && rows[o.row_at_after[j - 1]].total > rows[cur].total) {
      o.row_at_after[j] = o.row_at_after[j - 1];
      j--;
    }
    o.row_at_after[j] = cur;
  }
  for (size_t s = 0; s < n; s++) o.slot_after[o.row_at_after[s]] = static_cast<uint8_t>(s);
  return o;
}

// The lowest total among the rows, before the change (prev_total) or after
// it. 0 for no rows.
inline int race_lead(const RaceRow *rows, size_t count, bool after) {
  size_t n = (rows == nullptr) ? 0 : (count > kRaceRows ? static_cast<size_t>(kRaceRows) : count);
  if (n == 0) return 0;
  int lead = after ? rows[0].total : rows[0].prev_total;
  for (size_t i = 1; i < n; i++) {
    int v = after ? rows[i].total : rows[i].prev_total;
    if (v < lead) lead = v;
  }
  return lead;
}

// One golfer's lane at a moment of the race.
struct LaneFrame {
  bool visible;     // false while sorted below the last lane
  int16_t y;        // top of the lane
  float slot;       // lane, fractional while lanes swap
  float ball_x;     // left edge of the 2x2 ball
  float total;      // total shown, rolling while the change plays
  bool moved;       // the total changed
  bool lit;         // flashing: moved, and the change is playing or just did
  bool rolling;     // ball still arriving or rolling: draw the trail
  uint8_t place;    // place to print: before until halfway, then now
};

// Every row's lane at time t seconds into the race part. out[i] is row i.
// Returns how many rows were laid out (at most kRaceRows).
inline size_t race_frame(const RaceRow *rows, size_t count, const RaceLayout &l, float t,
                         std::array<LaneFrame, kRaceRows> &out) {
  RaceOrder o = race_order(rows, count);
  if (o.n == 0) return 0;
  float k = change_progress(t);
  float lead = lerp(static_cast<float>(race_lead(rows, o.n, false)),
                    static_cast<float>(race_lead(rows, o.n, true)), k);
  for (size_t i = 0; i < o.n; i++) {
    const RaceRow &r = rows[i];
    LaneFrame &f = out[i];
    f.slot = lerp(o.slot_before[i], o.slot_after[i], k);
    f.visible = f.slot <= l.lanes - 0.5f;
    f.y = static_cast<int16_t>(l.lane_top + std::lround(f.slot * l.lane_h));
    float arrive = clamp01((t - kArriveStart - o.slot_before[i] * kArriveStagger) / kArriveLen);
    f.total = lerp(r.prev_total, r.total, k);
    f.ball_x = lerp(l.track_x - 2, ball_x(l, f.total - lead), ease_out(arrive));
    f.moved = r.total != r.prev_total;
    f.lit = f.moved && t > kChangeStart && t < kLitEnd;
    f.rolling = arrive < 1.0f || (k > 0.0f && k < 1.0f && f.moved);
    f.place = k >= 0.5f ? r.place_now : r.place_before;
  }
  return o.n;
}

// The climb chart's y for a place: places 1 to 5 on fixed rows 9 px apart,
// below that a log scale from 46 down to the bottom row (62) at 60th, so
// 17th and 45th still read as far apart. Place 0 (unknown) is drawn at 60th.
// A screen 128 or more tall takes twice the room: rows 20 px apart, the log
// scale from 90 down to 124.
inline float climb_y(int place, int height = 64) {
  const bool tall = height >= 128;
  const float row = tall ? 20.0f : 9.0f, fifth = tall ? 90.0f : 46.0f, bottom = tall ? 124.0f : 62.0f;
  if (place <= 0) place = 60;
  if (place <= 5) return 10.0f + (place - 1) * row;
  float y = fifth + (bottom - fifth) * std::log(place / 5.0f) / std::log(60.0f / 5.0f);
  return y < bottom ? y : bottom;
}

// The climb chart's four columns (after rounds 1, 2, 3 and now).
inline std::array<int16_t, 4> climb_cols(int width) {
  if (width >= 256) return {6, 56, 106, 156};
  if (width >= 128) return {6, 26, 46, 66};
  return {2, 12, 22, 32};
}

// The three parts take turns on a 23 s loop: the race for 8.5 s, how they
// got here until 16 s, the movers until 23 s.
enum class BoardPart : uint8_t { kRace, kClimb, kMovers };
constexpr float kRaceEnd = 8.5f;
constexpr float kClimbEnd = 16.0f;
constexpr float kBoardLoop = 23.0f;

struct PartTime {
  BoardPart part;
  float t;  // seconds since this part appeared
};

// Which part shows at t seconds since the page appeared, and for how long
// it has shown. Past 23 s the loop starts again; a negative or NaN t is 0.
inline PartTime board_part(float t) {
  if (!(t > 0.0f)) t = 0.0f;
  t = std::fmod(t, kBoardLoop);
  if (t < kRaceEnd) return PartTime{BoardPart::kRace, t};
  if (t < kClimbEnd) return PartTime{BoardPart::kClimb, t - kRaceEnd};
  return PartTime{BoardPart::kMovers, t - kClimbEnd};
}

}  // namespace golf
