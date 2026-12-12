// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// The golf moment films: short scenes, 7 to 12 seconds, that cut in when
// something happens on the course. This file is their clock and geometry:
// which phase a film is in at t seconds, where the ball, the rows, the bird
// and the camera are, and where the page should put which text.
// golf_films_draw.h paints them; the page writes the text with the panel's
// fonts on top.
//
//   Hole in one   tee close-up, the tracer, the cup cam (two hops and the
//                 drop), a white flash, then fireworks and arms up.
//   New leader    the leader's row climbs on a gold bar with a light
//                 sweeping it, then a crown drops onto the name.
//   Cut line      a red line drops in, sways and settles, then a stamp on
//                 the golfer on the number.
//   Playoff       evening sky and stands, the golfers walk onto the tee,
//                 practice swings, then the trophy and the winner jumping.
//   Eagle         an eagle swoops in on a curve and perches on the flag at
//                 the cup the hole cam gives, the word lands, the score
//                 ticks over.
//   Back nine     a title card, then the camera flies over the holes whose
//                 centres the caller gives, then the race.
//   Birdie putt   the green close up with the crowd round it, the read as
//                 dots the ball eats, a slow roll, the drop, a fist pump,
//                 BIRDIE. Only the birdie is real: ESPN sends no putt
//                 length or line.
//
// Pure, no ESPHome or LVGL includes, no allocation. Host-tested.
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "golf_race.h"

namespace golf {

enum class Film : uint8_t { kHoleInOne, kNewLeader, kCutLine, kPlayoff, kEagle, kBackNine, kBirdiePutt, kCount };

// Each film's phases, in order.
enum AcePhase : uint8_t { kAceTee, kAceTracer, kAceCupRoll, kAceCupDrop, kAceFlash, kAceParty };
enum LeaderPhase : uint8_t { kLeaderBoard, kLeaderClimb, kLeaderCrown, kLeaderLead };
enum CutPhase : uint8_t { kCutDrop, kCutSway, kCutSettle, kCutStamp, kCutWeekend };
enum PlayoffPhase : uint8_t { kPlayoffWalk, kPlayoffPractice, kPlayoffTrophy };
enum EaglePhase : uint8_t { kEagleSwoop, kEagleLand, kEagleTick, kEagleHold };
enum NinePhase : uint8_t { kNineTitle, kNineFlight, kNineRace };
enum PuttPhase : uint8_t { kPuttRead, kPuttStroke, kPuttRoll, kPuttDrop, kPuttCheer };

constexpr int kMaxFilmPhases = 6;

struct FilmSpec {
  float duration;
  uint8_t phases;
  float start[kMaxFilmPhases];  // when each phase starts, seconds into the film
};

constexpr FilmSpec kFilmSpecs[static_cast<int>(Film::kCount)] = {
    // Hole in one: 1.8 s on the tee, 2.8 s of tracer, 1.4 s of roll and
    // 0.3 s of drop on the cup cam, 0.15 s of flash, the rest a party.
    {11.0f, 6, {0.0f, 1.8f, 4.6f, 6.0f, 6.3f, 6.45f}},
    // New leader: the old board for 0.9 s, a 1.2 s climb, the crown drops
    // for 0.5 s, then the lead line.
    {7.0f, 4, {0.0f, 0.9f, 2.1f, 2.6f}},
    // Cut line: drops in over 1 s, sways 1.6 s, settles, the stamp lands
    // at 2.8 s, the weekend line at 3.4 s.
    {7.5f, 5, {0.0f, 1.0f, 2.6f, 2.8f, 3.4f}},
    // Playoff: up to four walk in 0.9 s apart, practice swings 0.7 s apart
    // from 4.4 s, the trophy at 7.5 s.
    {12.0f, 3, {0.0f, 4.4f, 7.5f}},
    // Eagle: a 1.6 s swoop, the word lands, the score ticks over from
    // 2.6 s for 1.2 s, then holds. The hole cam plays the hole before it.
    {7.0f, 4, {0.0f, 1.6f, 2.6f, 3.8f}},
    // Back nine: 2 s of title, 7.5 s of flight, then the race.
    {12.0f, 3, {0.0f, 2.0f, 9.5f}},
    // Birdie putt: the read for 2.2 s (its dots drawn in from 1 s), the
    // stroke 0.5 s, a 2.7 s roll, the drop 0.7 s, then the cheer.
    {8.6f, 5, {0.0f, 2.2f, 2.7f, 5.4f, 6.1f}},
};

inline const FilmSpec &film_spec(Film f) { return kFilmSpecs[static_cast<int>(f)]; }
inline float film_duration(Film f) { return film_spec(f).duration; }

struct FilmTime {
  uint8_t phase;  // the film's own phase enum
  float local;    // seconds into the phase
  float k;        // 0 to 1 through the phase
  bool done;      // t is at or past the film's end; the last phase holds
};

// Where a film is at t seconds. Before 0 is the first phase at 0.
inline FilmTime film_time(Film f, float t) {
  const FilmSpec &s = film_spec(f);
  if (!(t > 0.0f)) t = 0.0f;  // NaN too
  FilmTime ft{0, 0.0f, 0.0f, t >= s.duration};
  for (int i = s.phases - 1; i >= 0; i--) {
    if (t >= s.start[i]) {
      float end = (i + 1 < s.phases) ? s.start[i + 1] : s.duration;
      ft.phase = static_cast<uint8_t>(i);
      ft.local = t - s.start[i];
      ft.k = clamp01(ft.local / (end - s.start[i]));
      break;
    }
  }
  return ft;
}

inline bool film_wide(int w) { return w >= 128; }

// ---------------------------------------------------------------- text

// What a piece of text is. The film says where and how; the page knows the
// words. Per film:
//   Hole in one  kHeader "17 PAR 3 196Y" (64: "17 P3 196"), kName the
//                golfer, kTitle "IN!" then "HOLE IN ONE" (64: "HOLE", with
//                kTitle2 "IN ONE"), kDetail "17TH, 196 YARDS" (64: "17TH").
//   New leader   kHeader "NEW LEADER" or "TIED AT THE TOP" (64: "TIED"),
//                kFooter "LEADS BY 1, THRU 5" (64: no "THRU"). The rows'
//                place, name and total go at leader_row().
//   Cut line     kHeader "PROJECTED CUT" up to the settle, then "CUT LINE"
//                (64: "CUT"), kHeaderRight the cut score, kStamp "MADE IT"
//                (64: "IN"), kFooter "71 PLAY THE WEEKEND" (64: "71
//                THROUGH"). The rows go at cut_row_y().
//   Playoff      kHeader "PLAYOFF", kHeaderRight the score they're tied on
//                ("-16"; ESPN doesn't say which hole the playoff is on, so
//                the film names none), kTitle "SUDDEN
//                DEATH" (128 only), then kName the winner, kTitle "WINS",
//                kFooter "IN A PLAYOFF" (64: "PLAYOFF"). Names under the
//                golfers go at playoff_name_spot().
//   Eagle        kTitle "EAGLE", kName the golfer (128 only), kScore the
//                total (eagle_tick says how far it has ticked), kPlace.
//   Back nine    kKicker "SUNDAY", kTitle "BACK NINE" (64: "BACK" with
//                kTitle2 "NINE"), kDetail the course (128 only), then
//                kHeader the hole number and name during the flight and
//                "BACK NINE" for the race, kHeaderRight "R4" (128 only).
//   Birdie putt  kHeader "11 PAR 4 437Y" (64: "11 P4"), kName the golfer
//                (64: in the footer until the cheer), then kTitle "BIRDIE"
//                and kScore the golfer's total after it (128 only).
enum class FilmTextId : uint8_t {
  kHeader,
  kHeaderRight,
  kKicker,
  kTitle,
  kTitle2,
  kName,
  kDetail,
  kScore,
  kPlace,
  kStamp,
  kFooter,
};

enum class FilmFont : uint8_t { k8, k12, k16 };  // the mockup's 8, 12 and 16 px fonts
enum class FilmAlign : uint8_t { kLeft, kCentre, kRight };

constexpr uint32_t kTextGolfer = 0x1000000;  // "the golfer's colour": the page fills it in
constexpr uint32_t kTextGold = 0xFFB000;
constexpr uint32_t kTextWhite = 0xE1E1E1;
constexpr uint32_t kTextDim = 0x5A5A5A;
constexpr uint32_t kTextRed = 0xFF2828;
constexpr uint32_t kTextGreen = 0x3CDC5A;
constexpr uint8_t kAllLetters = 0xFF;

struct FilmText {
  FilmTextId id;
  int16_t x, y;      // x is the left, centre or right edge by align; y the top
  FilmAlign align;
  FilmFont font;
  uint32_t rgb;      // 0xRRGGBB, or kTextGolfer
  uint8_t letters;   // letters shown so far, kAllLetters for the whole word
  bool shimmer;      // each letter catches the light in turn (shimmer_glint)
  bool box;          // clear a black box behind the text first
  uint32_t outline;  // the box's outline colour, 0 for none
};

constexpr size_t kMaxFilmTexts = 6;

struct FilmTexts {
  FilmText at[kMaxFilmTexts];
  size_t n{0};
  void add(FilmTextId id, int x, int y, FilmAlign a, FilmFont f, uint32_t rgb, uint8_t letters = kAllLetters,
           bool shimmer = false, bool box = false, uint32_t outline = 0) {
    if (n >= kMaxFilmTexts) return;
    at[n++] = FilmText{id, static_cast<int16_t>(x), static_cast<int16_t>(y), a, f, rgb, letters, shimmer, box, outline};
  }
  const FilmText *find(FilmTextId id) const {
    for (size_t i = 0; i < n; i++)
      if (at[i].id == id) return &at[i];
    return nullptr;
  }
};

// Letters of a len-letter word shown k of the way through its reveal: one
// at a time, none at k 0, all just before k 1.
inline uint8_t shimmer_letters(int len, float k) {
  int n = static_cast<int>(k * (len + 1));
  if (n < 0) n = 0;
  if (n > len) n = len;
  return static_cast<uint8_t>(n);
}

// Whether letter i of a shimmering word catches the light at t: a glint
// moves along the word 12 letters a second, every 14 letters.
inline bool shimmer_glint(int i, float t) {
  float d = std::fmod(i - t * 12.0f, 14.0f);
  if (d < 0.0f) d += 14.0f;
  return d < 1.5f;
}

// ---------------------------------------------------------------- hole in one

struct BallSpot {
  float x, y;
  bool visible;
};

// The tee close-up: the ground line, the golfer's left edge and scale.
inline int ace_tee_base(int h) { return h - 5; }
inline int ace_tee_x(int w) { return static_cast<int>(w * 0.22f); }
inline int ace_scale(int w) { return film_wide(w) ? 2 : 1; }

// The tracer shot: the hole is 2.2 screens long with the cup 28% of a
// screen from its end; the camera eases along it a little ahead of the
// ball. k is 0 to 1 through the phase.
struct TracerView {
  int world_w, cup, base;
  float camx;
};
inline TracerView ace_tracer_view(int w, int h, float k) {
  TracerView v;
  v.world_w = static_cast<int>(w * 2.2f);
  v.cup = v.world_w - static_cast<int>(w * 0.28f);
  v.base = h - 8;
  v.camx = ease(clamp01(k * 1.15f)) * (v.world_w - w);
  return v;
}

// The ball on its arc q of the way from the tee (x 6) to 6 px short of the
// cup, peaking at 62% of the screen's height, in screen pixels.
inline BallSpot ace_tracer_ball(const TracerView &v, int h, float q) {
  float x0 = 6.0f, x1 = static_cast<float>(v.cup - 6);
  float top = h * 0.62f;
  return BallSpot{x0 + (x1 - x0) * q - v.camx, v.base - 1 - 4.0f * top * q * (1.0f - q), true};
}

// The cup cam: the green's edge, the cup's centre and width.
inline int ace_green_y(int w, int h) { return film_wide(w) ? h - 14 : h - 12; }
inline int ace_cup_x(int w) { return static_cast<int>(w * 0.62f); }
inline int ace_cup_w(int w) { return film_wide(w) ? 6 : 4; }

// The ball on the cup cam s seconds into the shot (from the start of the
// roll): it comes in from the left over 1.4 s, a 14 px hop then a 5 px
// one, rolls up to the cup, then drops 7 px into it over 0.3 s and is gone
// once below the lip's 5 px.
inline BallSpot ace_cup_ball(int w, int h, float s) {
  const float roll = kFilmSpecs[0].start[kAceCupDrop] - kFilmSpecs[0].start[kAceCupRoll];
  const float drop = kFilmSpecs[0].start[kAceFlash] - kFilmSpecs[0].start[kAceCupDrop];
  int gy = ace_green_y(w, h);
  int cx = ace_cup_x(w);
  if (s < roll) {
    float q = clamp01(s / roll);
    float hop = 0.0f;
    if (q < 0.45f)
      hop = 14.0f * std::fabs(std::sin(q / 0.45f * 3.14159265f));
    else if (q < 0.7f)
      hop = 5.0f * std::fabs(std::sin((q - 0.45f) / 0.25f * 3.14159265f));
    return BallSpot{lerp(-4.0f, static_cast<float>(cx - 1), q), gy - 2 - hop, true};
  }
  float q = clamp01((s - roll) / drop);
  float y = gy - 2 + q * 7.0f;
  return BallSpot{static_cast<float>(cx - 1), y, y < gy + 5};
}

// ---------------------------------------------------------------- new leader

constexpr int kLeaderRows = 3;

struct LeaderRow {
  int y;
  bool visible;
};

// Row i of the board as it was, t seconds in, when the new leader was row
// j: the leader climbs to the top as the rows above step down one, over the
// climb. A row pushed past the third slot drops off. Rows are 12 px apart
// from y 10 (10 px at 64 wide).
// A screen 128 or more tall (the 128 x 128 square): the board films' rows
// are twice as tall, in the 12 px letters, so they fill it.
inline bool film_tall(int h) { return h >= 128; }

// The board films' rows on the square: the new leader's and the back
// nine's 24 px apart from y 16, the cut line's 18 px apart from y 14.
constexpr int kTallRowH = 24;
constexpr int kTallRowY = 16;
constexpr int kTallCutRowH = 18;
constexpr int kTallCutRowY = 14;

inline LeaderRow leader_row(int i, int j, int w, float t, int h = 64) {
  const FilmSpec &s = film_spec(Film::kNewLeader);
  float k = ease((t - s.start[kLeaderClimb]) / (s.start[kLeaderCrown] - s.start[kLeaderClimb]));
  float slot = static_cast<float>(i);
  if (i == j)
    slot = lerp(static_cast<float>(i), 0.0f, k);
  else if (i < j)
    slot = lerp(static_cast<float>(i), static_cast<float>(i + 1), k);
  const int rh = film_tall(h) ? kTallRowH : film_wide(w) ? 12 : 10;
  const int y0 = film_tall(h) ? kTallRowY : 10;
  return LeaderRow{y0 + static_cast<int>(std::lround(slot * rh)), slot <= kLeaderRows - 0.2f};
}

// How far above its place the crown still is: 6 px when it appears at the
// end of the climb, landing 0.33 s later.
inline int leader_crown_drop(float t) {
  float d = 1.0f - (t - film_spec(Film::kNewLeader).start[kLeaderCrown]) * 3.0f;
  if (d < 0.0f) d = 0.0f;
  if (d > 1.0f) d = 1.0f;
  return static_cast<int>(d * 6.0f);
}

// Where the leader's name starts: 7 px further right once the crown is on.
inline int leader_name_x(int w, float t, int h = 64) {
  int x = film_tall(h) ? 22 : film_wide(w) ? 20 : 13;
  return t >= film_spec(Film::kNewLeader).start[kLeaderCrown] ? x + (film_tall(h) ? 9 : 7) : x;
}

// The centre of the light sweeping the gold bar, 60 px a second, starting
// 15 px off the left edge and gone 15 px off the right before it repeats.
inline int leader_sweep_x(int w, float t) { return static_cast<int>(std::fmod(t * 60.0f, w + 30.0f) - 15.0f); }

// ---------------------------------------------------------------- cut line

constexpr int kCutRowH = 9;
constexpr int kCutLineSlot = 3;  // the line settles under the third of five rows

// Where the line is, in rows: it drops from slot 6 to 3 over the first
// second, sways up to 0.9 of a row and dies away over 1.6 s, then stays.
inline float cut_line_slot(float t) {
  const FilmSpec &s = film_spec(Film::kCutLine);
  if (t < s.start[kCutSway]) return lerp(6.0f, kCutLineSlot, ease_out(t / s.start[kCutSway]));
  if (t < s.start[kCutSettle]) {
    float u = t - s.start[kCutSway];
    float len = s.start[kCutSettle] - s.start[kCutSway];
    return kCutLineSlot + std::sin(u * 7.0f) * 0.9f * (1.0f - u / len);
  }
  return kCutLineSlot;
}

// The line's y on screen.
inline int cut_line_y(float t, int h = 64) {
  if (film_tall(h)) return kTallCutRowY + static_cast<int>(cut_line_slot(t) * kTallCutRowH) - 3;
  return 10 + static_cast<int>(cut_line_slot(t) * kCutRowH) - 1;
}

// Row i's top: the five rows slide up 20 px into place over 0.8 s.
inline int cut_row_y(int i, float t, int h = 64) {
  float k = ease_out(clamp01(t / 0.8f));
  if (film_tall(h)) return kTallCutRowY + i * kTallCutRowH + static_cast<int>((1.0f - k) * 40.0f);
  return 10 + i * kCutRowH + static_cast<int>((1.0f - k) * 20.0f);
}

// Whether row i is above the line (in, drawn bright) at t.
inline bool cut_row_in(int i, float t) { return i + 0.5f < cut_line_slot(t); }

// The stamp's growth, 0 to 1 over its first 0.25 s.
inline float cut_stamp_k(float t) {
  return clamp01((t - film_spec(Film::kCutLine).start[kCutStamp]) / 0.25f);
}

// ---------------------------------------------------------------- playoff

constexpr int kPlayoffMax = 4;

enum class OnTee : uint8_t { kAbsent, kWalking, kStanding, kSwinging };

struct PlayoffGolfer {
  OnTee state;
  int x;    // left edge
  float k;  // walk or swing progress, 0 to 1
};

// The ground line the golfers stand on.
inline int playoff_base(int h) { return h - 9; }

// Golfer i of n, t seconds in: each walks in from 10 px off the left over
// 0.9 s, 0.9 s after the one before, to the middle of their share of the
// width; from 4.4 s each takes a 1 s practice swing, 0.7 s after the one
// before.
inline PlayoffGolfer playoff_golfer(int i, int n, int w, float t) {
  if (n < 1) n = 1;
  if (n > kPlayoffMax) n = kPlayoffMax;
  int slot = w / n;
  int x_end = i * slot + slot / 2 - 4;
  float arrive = 0.9f + i * 0.9f;
  if (t < arrive - 0.9f) return PlayoffGolfer{OnTee::kAbsent, -10, 0.0f};
  if (t < arrive) {
    float k = (t - (arrive - 0.9f)) / 0.9f;
    return PlayoffGolfer{OnTee::kWalking, static_cast<int>(std::lround(lerp(-10.0f, static_cast<float>(x_end), k))), k};
  }
  float k = t - film_spec(Film::kPlayoff).start[kPlayoffPractice] - i * 0.7f;
  if (k > 0.0f && k < 1.0f) return PlayoffGolfer{OnTee::kSwinging, x_end, k};
  return PlayoffGolfer{OnTee::kStanding, x_end, 0.0f};
}

// Where golfer i's name goes under the tee (128 wide): centred in their
// share of the width, on the row below the ground line.
inline FilmText playoff_name_spot(int i, int n, int w, int h) {
  if (n < 1) n = 1;
  if (n > kPlayoffMax) n = kPlayoffMax;
  int slot = w / n;
  return FilmText{FilmTextId::kName, static_cast<int16_t>(i * slot + slot / 2),
                  static_cast<int16_t>(playoff_base(h) + 1), FilmAlign::kCentre, FilmFont::k8, kTextGolfer,
                  kAllLetters, false, false, 0};
}

// On a 64 wide panel only one name fits: the golfer walking in or
// swinging, or -1 for none.
inline int playoff_on_tee(int n, int w, float t) {
  int who = -1;
  for (int i = 0; i < n && i < kPlayoffMax; i++) {
    PlayoffGolfer g = playoff_golfer(i, n, w, t);
    if (g.state == OnTee::kWalking || g.state == OnTee::kSwinging) who = i;
  }
  return who;
}

// The winner's hop with the trophy, s seconds into it: up to 4 px.
inline int playoff_jump(float s) { return static_cast<int>(std::fabs(std::sin(s * 6.0f)) * 4.0f); }

// ---------------------------------------------------------------- eagle

struct EaglePerch {
  int scale;      // 2 at 128 wide
  int top;        // the bird's top when perched
  int pole_top;   // the flag pole's top
  int x;          // the bird's left edge when perched
};

// The perch over the cup at (cup_x, cup_y): the pole stands 14 px plus the
// bird's height over the cup, and the bird sits on top of it with its
// tail over the pole.
inline EaglePerch eagle_perch(int w, int cup_x, int cup_y) {
  EaglePerch p;
  p.scale = film_wide(w) ? 2 : 1;
  p.top = cup_y - 14 - 7 * p.scale;
  p.pole_top = p.top + 7 * p.scale;
  p.x = cup_x - 5 * p.scale;
  return p;
}

struct BirdSpot {
  float x, y;
  int frame;  // 0 wings up, 1 wings down
};

// The bird t seconds in: over 1.6 s it swoops from 30 px off the left and
// 2 px above the top down to the perch, easing off, on a curve that dips
// 8 px below the straight line at its middle, flapping 8 times a second.
// Perched, it holds its wings down for 0.3 s, then flaps twice a second.
inline BirdSpot eagle_bird(int w, int cup_x, int cup_y, float t) {
  EaglePerch p = eagle_perch(w, cup_x, cup_y);
  float land = film_spec(Film::kEagle).start[kEagleLand];
  if (t < land) {
    float q = ease_out(t / land);
    float x = lerp(-30.0f, static_cast<float>(p.x), q);
    float y = lerp(-2.0f, static_cast<float>(p.top), q) - std::sin(q * 3.14159265f) * 8.0f;
    return BirdSpot{x, y, static_cast<int>(t * 8.0f) % 2};
  }
  int frame = t < land + 0.3f ? 1 : static_cast<int>(t * 2.0f) % 2;
  return BirdSpot{static_cast<float>(p.x), static_cast<float>(p.top), frame};
}

// The word's drop and shake: it falls from 16 px above the top to y 9 over
// 0.25 s and shakes 2 px side to side for 0.5 s.
inline int eagle_word_y(float t) {
  float k = clamp01((t - film_spec(Film::kEagle).start[kEagleLand]) / 0.25f);
  return static_cast<int>(lerp(-16.0f, 9.0f, k));
}
inline int eagle_shake(float t) {
  float s = t - film_spec(Film::kEagle).start[kEagleLand];
  if (s < 0.0f || s >= 0.5f) return 0;
  return static_cast<int>(std::lround(std::sin(s * 80.0f) * 2.0f));
}

struct EagleTick {
  int strokes_off;  // how many of the two strokes the total shows taken off
  bool new_place;   // the place has moved to the new one
};

// The score ticks over 1.2 s: one stroke a third of the way, the second at
// two thirds, the new place at the end.
inline EagleTick eagle_tick(float t) {
  float q = clamp01((t - film_spec(Film::kEagle).start[kEagleTick]) / 1.2f);
  return EagleTick{(q > 0.33f ? 1 : 0) + (q > 0.66f ? 1 : 0), q >= 1.0f};
}

// The band the score sits on at the bottom: its top row.
inline int eagle_band_y(int w, int h) { return film_wide(w) ? h - 14 : h - 9; }

// ---------------------------------------------------------------- back nine

struct MapPoint {
  float x, y;
};

struct NineView {
  float x, y;  // the camera's top left on the map
  int hole;    // index into the caller's holes of the one named in the header
};

// The title's slide: it comes in from the right edge over 0.6 s.
inline int nine_title_dx(int w, float t) { return static_cast<int>(lerp(static_cast<float>(w), 0.0f, ease_out(t / 0.6f))); }

// The camera t seconds in, over a map map_w x map_h with the view w x
// view_h under the header: through the flight it moves from hole to hole,
// one after the other over the caller's n hole centres, easing between
// them and kept inside the map. Before the flight it is on the first hole,
// after it on the last.
inline NineView nine_view(const MapPoint *holes, int n, int map_w, int map_h, int w, int view_h, float t) {
  NineView v{0.0f, 0.0f, 0};
  if (holes == nullptr || n < 1) return v;
  const FilmSpec &s = film_spec(Film::kBackNine);
  float len = s.start[kNineRace] - s.start[kNineFlight];
  float pos = clamp01((t - s.start[kNineFlight]) / len) * (n - 1);
  int i = static_cast<int>(pos);
  if (i > n - 1) i = n - 1;
  float f = pos - i;
  const MapPoint &a = holes[i];
  const MapPoint &b = holes[i + 1 < n ? i + 1 : n - 1];
  float e = ease(f);
  float cx = lerp(a.x, b.x, e), cy = lerp(a.y, b.y, e);
  float max_x = static_cast<float>(map_w - w), max_y = static_cast<float>(map_h - view_h);
  if (max_x < 0.0f) max_x = 0.0f;
  if (max_y < 0.0f) max_y = 0.0f;
  float vx = cx - w / 2.0f, vy = cy - view_h / 2.0f;
  v.x = vx < 0.0f ? 0.0f : (vx > max_x ? max_x : vx);
  v.y = vy < 0.0f ? 0.0f : (vy > max_y ? max_y : vy);
  v.hole = i + (f > 0.5f ? 1 : 0);
  if (v.hole > n - 1) v.hole = n - 1;
  return v;
}

// The race's rows: 12 px apart from y 10.
inline int nine_row_y(int i, int h = 64) { return film_tall(h) ? kTallRowY + i * kTallRowH : 10 + i * 12; }

// The bar under a race row, gap strokes behind the leader: full width for
// the leader, a fifth shorter a stroke down to four, growing in over 0.8 s.
inline int nine_bar_w(int w, int gap, float t) {
  if (gap < 0) gap = 0;
  if (gap > 4) gap = 4;
  float grow = clamp01((t - film_spec(Film::kBackNine).start[kNineRace]) / 0.8f);
  int bw = static_cast<int>((w - 4) * (1.0f - gap / 5.0f) * grow);
  return bw < 1 ? 1 : bw;
}

// ---------------------------------------------------------------- birdie putt

// The green close up: the area under the header (and over the 8 px footer
// at 64 wide), the green an ellipse with its centre 62% across and 55%
// down, 55% of the width and 48% of the height across its half axes, the
// cup 68% across and half way down, and the putt 22 px left of the cup
// and 1 px lower (12 px at 64 wide).
struct PuttGreen {
  int ax, ay, aw, ah;
  float cx, cy, rx, ry;
  int cup_x, cup_y;
  float start_x, start_y;
};

inline PuttGreen birdie_green(int w, int h) {
  PuttGreen g;
  g.ax = 0;
  g.ay = 8;
  g.aw = w;
  g.ah = film_wide(w) ? h - 8 : h - 16;
  g.cx = g.ax + 0.62f * g.aw;
  g.cy = g.ay + 0.55f * g.ah;
  g.rx = 0.55f * g.aw;
  g.ry = 0.48f * g.ah;
  g.cup_x = g.ax + static_cast<int>(0.68f * g.aw);
  g.cup_y = g.ay + g.ah / 2;
  g.start_x = static_cast<float>(g.cup_x - (film_wide(w) ? 22 : 12));
  g.start_y = static_cast<float>(g.cup_y + 1);
  return g;
}

// A point e of the way along the putt (0 the start, 1 the cup): a curve
// that breaks to the left of the straight line by 12% of its length, as
// the mockup draws it.
inline MapPoint birdie_path(const PuttGreen &g, float e) {
  float ax = g.start_x, ay = g.start_y;
  float bx = static_cast<float>(g.cup_x), by = static_cast<float>(g.cup_y);
  float mx = (ax + bx) / 2.0f + (by - ay) * 0.12f;
  float my = (ay + by) / 2.0f - (bx - ax) * 0.12f;
  float u = 1.0f - e;
  return MapPoint{u * u * ax + 2.0f * u * e * mx + e * e * bx, u * u * ay + 2.0f * u * e * my + e * e * by};
}

// How far along the putt the ball is t seconds in: 0 until the roll, then
// 1 - (1 - q)^2.6 over the roll's 2.7 s, so it slows to a crawl at the lip.
inline float birdie_roll(float t) {
  const FilmSpec &s = film_spec(Film::kBirdiePutt);
  float q = clamp01((t - s.start[kPuttRoll]) / (s.start[kPuttDrop] - s.start[kPuttRoll]));
  return 1.0f - std::pow(1.0f - q, 2.6f);
}

// The ball: on its spot through the read and the stroke, rolling, then
// gone into the cup from the drop.
inline BallSpot birdie_ball(int w, int h, float t) {
  PuttGreen g = birdie_green(w, h);
  FilmTime ft = film_time(Film::kBirdiePutt, t);
  if (ft.phase >= kPuttDrop) return BallSpot{static_cast<float>(g.cup_x), static_cast<float>(g.cup_y), false};
  MapPoint p = birdie_path(g, birdie_roll(t));
  return BallSpot{p.x, p.y, true};
}

// The flag stays in the cup through the read and the stroke, and is out
// for the roll.
inline bool birdie_flag_in(float t) { return t < film_spec(Film::kBirdiePutt).start[kPuttRoll]; }

// The read: dot j of 30 along the putt (even j only) shows from when the
// line is drawn in (1 s to 2 s) until the ball has passed it, and none
// from the drop.
inline bool birdie_dot(int j, float t) {
  const FilmSpec &s = film_spec(Film::kBirdiePutt);
  if (j <= 0 || j >= 30 || j % 2 != 0) return false;
  if (!(t > 1.0f) || t >= s.start[kPuttDrop]) return false;
  float shown = clamp01(t - 1.0f);
  float passed = t < s.start[kPuttRoll] ? 0.0f : birdie_roll(t);
  float e = j / 30.0f;
  return passed < e && e <= shown;
}

// The ring that spreads from the cup as the ball drops: 2 px out at the
// start of the drop to 10 at its end, fading from white.
inline float birdie_ring_k(float t) {
  const FilmSpec &s = film_spec(Film::kBirdiePutt);
  return clamp01((t - s.start[kPuttDrop]) / (s.start[kPuttCheer] - s.start[kPuttDrop]));
}

// The crowd: still but for a few through the roll, all up from the drop.
inline float birdie_excite(float t) { return t >= film_spec(Film::kBirdiePutt).start[kPuttDrop] ? 1.0f : 0.15f; }

// The box in the bottom-left corner, 20 x 22, with the golfer putting in
// it through the stroke and pumping a fist through the cheer. At 128 wide
// it sits 14 px higher for the cheer, over the BIRDIE band.
struct PuttBox {
  int x, y, w, h;
  bool visible;
};

inline PuttBox birdie_box(int w, int h, float t) {
  PuttGreen g = birdie_green(w, h);
  FilmTime ft = film_time(Film::kBirdiePutt, t);
  PuttBox b{g.ax + 1, g.ay + g.ah - 23, 20, 22, ft.phase == kPuttStroke || ft.phase == kPuttCheer};
  if (ft.phase == kPuttCheer && film_wide(w)) b.y -= 14;
  return b;
}

// The putter's angle (as swing_angle's) k of the way through the stroke:
// back from address to 110 degrees by 45%, through the ball at 60%, on to
// 55 degrees.
inline float birdie_putter_angle(float k) {
  k = clamp01(k);
  if (k < 0.45f) return 78.0f + 32.0f * ease(k / 0.45f);
  if (k < 0.6f) return 110.0f - 32.0f * ((k - 0.45f) / 0.15f);
  return 78.0f - 23.0f * ease_out((k - 0.6f) / 0.4f);
}

// The BIRDIE band at 128 wide: its top row, and how far right of its place
// it still is, sliding in over the cheer's first 0.15 s.
inline int birdie_band_y(int h) { return h - 14; }
inline int birdie_band_dx(int w, float t) {
  float k = clamp01((t - film_spec(Film::kBirdiePutt).start[kPuttCheer]) / 0.15f);
  return static_cast<int>((1.0f - ease_out(k)) * w);
}

// ---------------------------------------------------------------- the text

// The texts a film shows at t on a w x h panel: their places, fonts and
// colours. See FilmTextId for which words each one carries.
inline FilmTexts film_texts(Film f, float t, int w, int h) {
  FilmTexts out;
  bool wide = film_wide(w);
  FilmTime ft = film_time(f, t);
  using A = FilmAlign;
  using F = FilmFont;
  using I = FilmTextId;
  switch (f) {
    case Film::kHoleInOne: {
      if (ft.phase <= kAceCupRoll) {
        out.add(I::kHeader, 1, 0, A::kLeft, F::k8, kTextGold);
        if (wide) out.add(I::kName, w, 0, A::kRight, F::k8, kTextGolfer);
      } else if (ft.phase == kAceCupDrop) {
        out.add(I::kTitle, w / 2, 0, A::kCentre, wide ? F::k12 : F::k8, kTextGold);
      } else if (ft.phase == kAceParty) {
        float s = t - film_spec(f).start[kAceFlash];
        if (wide) {
          out.add(I::kTitle, 78, 6, A::kCentre, F::k16, kTextGold, shimmer_letters(11, s), true);
          if (s > 1.2f) {
            out.add(I::kName, 78, 26, A::kCentre, F::k12, kTextGolfer);
            out.add(I::kDetail, 78, 40, A::kCentre, F::k8, kTextWhite);
          }
        } else {
          out.add(I::kTitle, w / 2, 2, A::kCentre, F::k12, kTextGold, shimmer_letters(4, s / 0.6f), true);
          out.add(I::kTitle2, w / 2, 14, A::kCentre, F::k12, kTextGold, shimmer_letters(6, (s - 0.4f) / 0.6f), true);
          if (s > 1.2f) {
            out.add(I::kName, 1, 30, A::kLeft, F::k8, kTextGolfer);
            out.add(I::kDetail, w, 30, A::kRight, F::k8, kTextWhite);
          }
        }
      }
      break;
    }
    case Film::kNewLeader: {
      bool flash = static_cast<int>(t * 5.0f) % 2 == 0 && t < 2.4f;
      out.add(I::kHeader, 1, 0, A::kLeft, F::k8, flash ? kTextWhite : kTextGold);
      if (ft.phase == kLeaderLead) out.add(I::kFooter, w / 2, h - 8, A::kCentre, F::k8, kTextWhite);
      break;
    }
    case Film::kCutLine: {
      out.add(I::kHeader, 1, 0, A::kLeft, F::k8, kTextGold);
      out.add(I::kHeaderRight, w, 0, A::kRight, F::k8, kTextRed);
      if (ft.phase >= kCutStamp) {
        uint32_t outline = cut_stamp_k(t) >= 1.0f ? kTextGreen : 0x14501E;
        out.add(I::kStamp, w - (wide ? 26 : 18), film_tall(h) ? kTallCutRowY + 2 * kTallCutRowH + 2 : 10 + 2 * kCutRowH,
                A::kRight, F::k8, kTextGreen, kAllLetters, false,
                true, outline);
      }
      if (ft.phase == kCutWeekend) out.add(I::kFooter, w / 2, h - 8, A::kCentre, F::k8, kTextWhite);
      break;
    }
    case Film::kPlayoff: {
      if (ft.phase < kPlayoffTrophy) {
        out.add(I::kHeader, 1, 0, A::kLeft, F::k8, kTextGold);
        if (wide) {
          out.add(I::kHeaderRight, w, 0, A::kRight, F::k8, kTextWhite);
          if (t > 4.2f)
            out.add(I::kTitle, w / 2, 10, A::kCentre, F::k12, static_cast<int>(t * 3.0f) % 2 ? kTextWhite : kTextGold);
        }
      } else {
        float s = ft.local;
        if (wide) {
          out.add(I::kName, 74, 6, A::kCentre, F::k16, kTextGolfer);
          out.add(I::kTitle, 74, 26, A::kCentre, F::k16, kTextGold, shimmer_letters(4, s / 0.6f), true);
          out.add(I::kFooter, 74, h - 10, A::kCentre, F::k8, kTextDim);
        } else {
          out.add(I::kName, w / 2, 2, A::kCentre, F::k12, kTextGolfer);
          out.add(I::kTitle, 42, 24, A::kCentre, F::k12, kTextGold, shimmer_letters(4, s / 0.6f), true);
          out.add(I::kFooter, w / 2, h - 9, A::kCentre, F::k8, kTextDim);
        }
      }
      break;
    }
    case Film::kEagle: {
      // 64 wide has no room for the name by the score: it goes on the top
      // line, there from the start, so the film always says whose eagle.
      if (!wide) out.add(I::kName, 1, 0, A::kLeft, F::k8, kTextGolfer);
      if (ft.phase >= kEagleLand)
        out.add(I::kTitle, 2 + eagle_shake(t), eagle_word_y(t), A::kLeft, wide ? F::k16 : F::k12, kTextGold,
                kAllLetters, false, true);
      if (ft.phase >= kEagleTick) {
        uint32_t place = eagle_tick(t).new_place ? kTextGold : kTextWhite;
        if (wide) {
          out.add(I::kName, 2, h - 13, A::kLeft, F::k12, kTextGolfer);
          out.add(I::kScore, w - 26, h - 13, A::kRight, F::k12, kTextRed);
          out.add(I::kPlace, w, h - 11, A::kRight, F::k8, place);
        } else {
          out.add(I::kScore, 1, h - 8, A::kLeft, F::k8, kTextRed);
          out.add(I::kPlace, w, h - 8, A::kRight, F::k8, place);
        }
      }
      break;
    }
    case Film::kBackNine: {
      if (ft.phase == kNineTitle) {
        int dx = nine_title_dx(w, t);
        out.add(I::kKicker, w / 2, 4, A::kCentre, F::k8, kTextDim);
        if (wide) {
          out.add(I::kTitle, w / 2 + dx, 18, A::kCentre, F::k16, kTextGold, kAllLetters, true);
          out.add(I::kDetail, w / 2, 40, A::kCentre, F::k8, kTextWhite);
        } else {
          out.add(I::kTitle, w / 2 + dx, 16, A::kCentre, F::k12, kTextGold, kAllLetters, true);
          out.add(I::kTitle2, w / 2 + dx, 30, A::kCentre, F::k12, kTextGold, kAllLetters, true);
        }
      } else {
        out.add(I::kHeader, 1, 0, A::kLeft, F::k8, kTextGold);
        if (ft.phase == kNineRace && wide) out.add(I::kHeaderRight, w, 0, A::kRight, F::k8, kTextWhite);
      }
      break;
    }
    case Film::kBirdiePutt: {
      out.add(I::kHeader, 1, 0, A::kLeft, F::k8, kTextGold);
      if (wide) {
        out.add(I::kName, w, 0, A::kRight, F::k8, kTextGolfer);
        if (ft.phase == kPuttCheer) {
          int y = birdie_band_y(h) + 2, dx = birdie_band_dx(w, t);
          out.add(I::kTitle, 2 + dx, y, A::kLeft, F::k12, kTextRed);
          out.add(I::kScore, w - 2 + dx, y, A::kRight, F::k12, kTextRed);
        }
      } else if (ft.phase == kPuttCheer) {
        out.add(I::kTitle, w / 2, h - 8, A::kCentre, F::k8, kTextRed);
      } else {
        out.add(I::kName, 1, h - 8, A::kLeft, F::k8, kTextGolfer);
      }
      break;
    }
    default:
      break;
  }
  return out;
}

}  // namespace golf
