// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// The golf "leaderboard, made big": the clock its three parts share, and
// where the climb's lines go, with no drawing in it.
//
// - The race, in the owner's look (golf_settings.h): golf_spotlight.h draws
//   the Spotlight on a 64 x 64 or 128 x 64 screen and golf_spotlight_big.h on
//   a bigger one, golf_broadcast.h the Broadcast table on all of them.
// - How they got here: the place after each round as a climbing line
//   (climb_y).
// - Movers today: the places each golfer moved since the round started.
//
// Pure functions over fixed arrays: no ESPHome, no heap. Host-tested in
// tests/test_golf_race.cpp. The race's timings, and where the climb and the
// movers sit at 128x64 and 64x64, match the design mockup.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace golf {

constexpr int kLaneTop = 9;  // y of the first row, under the 8 px header

// The race part's clock, in seconds from when it appears: the balls roll in
// one lane after another, then the change plays between kChangeStart and
// kChangeStart + kChangeLen, and the golfers who scored flash until kLitEnd.
constexpr float kArriveStart = 0.3f;
constexpr float kArriveStagger = 0.18f;
constexpr float kArriveLen = 1.2f;
constexpr float kChangeStart = 3.6f;
constexpr float kChangeLen = 1.8f;
constexpr float kLitEnd = 7.0f;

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
