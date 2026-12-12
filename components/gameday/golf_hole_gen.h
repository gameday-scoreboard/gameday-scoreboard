// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A believable golf hole, seen from above, made from par and yards alone,
// for every course we have no real shapes for (golf_holes.h has those).
//
// Space: u runs 0 (left) to 1 (right), v 0 (top) to 1 (bottom); the tee is
// on the left and the green on the right, and every shape stays inside
// 0..1 so the drawing never needs clipping. The same seed and hole number
// always give the same hole, so a hole looks the same on every panel and
// every time it is shown.
//
// Par 3: straight from tee to green, water in front now and then, and
// rarely an island green on a short one. Par 4: one dogleg. Par 5: two.
// A par outside 3 to 5 is drawn as the nearest of those; yards only pick
// whether a par 3 is short enough for an island.
//
// Everything is in fixed arrays: no heap, safe to call from draw code.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace golf {

struct GenPoint {
  float u;
  float v;
};

struct GenEllipse {
  float cu;
  float cv;
  float ru;
  float rv;
};

struct GenHole {
  static constexpr int kMaxPath = 4;
  static constexpr int kMaxBunkers = 3;
  static constexpr int kMaxWater = 1;
  static constexpr int kMaxTrees = 26;

  uint8_t number = 0;
  uint8_t par = 0;     // as given, even when outside 3 to 5
  uint8_t shape_par = 0;  // 3, 4 or 5: the shape that was drawn
  uint16_t yards = 0;
  std::array<GenPoint, kMaxPath> path{};  // tee first, green center last
  uint8_t path_len = 0;
  GenEllipse green{};
  GenPoint cup{};
  std::array<GenEllipse, kMaxBunkers> bunkers{};
  uint8_t bunker_count = 0;
  std::array<GenEllipse, kMaxWater> water{};
  uint8_t water_count = 0;
  bool island = false;  // water everywhere that isn't green, fringe or tee
  // Fairway: within fw_width of the center line, from fw_from to fw_to of
  // the way along it. A par 3 has none (fw_from > fw_to).
  float fw_from = 0;
  float fw_to = 0;
  float fw_width = 0;
  std::array<GenPoint, kMaxTrees> trees{};
  uint8_t tree_count = 0;
};

// A small deterministic generator (xorshift32 over a splitmix-style seed),
// the same on the host and the panel.
class GenRandom {
 public:
  explicit GenRandom(uint32_t seed) {
    uint32_t z = seed + 0x9E3779B9u;
    z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13)) * 0xC2B2AE35u;
    z ^= z >> 16;
    state_ = z ? z : 0x6D2B79F5u;
  }
  uint32_t next() {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return state_;
  }
  // 0 <= x < 1
  float unit() { return (next() >> 8) * (1.0f / 16777216.0f); }
  float uniform(float lo, float hi) { return lo + (hi - lo) * unit(); }
  int side() { return (next() & 0x100) ? 1 : -1; }

 private:
  uint32_t state_;
};

namespace gen_detail {

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

// Moves an ellipse so all of it is inside the frame.
inline GenEllipse fit(GenEllipse e) {
  e.ru = clampf(e.ru, 0.005f, 0.5f);
  e.rv = clampf(e.rv, 0.005f, 0.5f);
  e.cu = clampf(e.cu, e.ru, 1.0f - e.ru);
  e.cv = clampf(e.cv, e.rv, 1.0f - e.rv);
  return e;
}

inline GenPoint fit(GenPoint p) { return {clampf(p.u, 0.0f, 1.0f), clampf(p.v, 0.0f, 1.0f)}; }

}  // namespace gen_detail

// The hole `number` (1 to 18) of a course, from its par and yards. `seed`
// picks the course: use one per event so its holes differ from another's.
inline GenHole gen_hole(uint8_t number, uint8_t par, uint16_t yards, uint32_t seed) {
  using gen_detail::clampf;
  using gen_detail::fit;
  GenHole h;
  h.number = number;
  h.par = par;
  h.yards = yards;
  h.shape_par = par < 3 ? 3 : (par > 5 ? 5 : par);
  GenRandom r(seed * 101u + number);
  const int side = r.side();
  auto add_bunker = [&h](GenEllipse e) {
    if (h.bunker_count < GenHole::kMaxBunkers) h.bunkers[h.bunker_count++] = fit(e);
  };
  auto add_water = [&h](GenEllipse e) {
    if (h.water_count < GenHole::kMaxWater) h.water[h.water_count++] = fit(e);
  };

  if (h.shape_par == 3) {
    const float gv = 0.5f + r.uniform(-0.15f, 0.15f);
    h.path[0] = {0.08f, 0.5f};
    h.path[1] = {0.84f, gv};
    h.path_len = 2;
    // A short par 3 is sometimes an island; the rest sometimes play over a pond.
    const bool short_hole = yards > 0 && yards <= 160;
    const float roll = r.unit();
    if (short_hole && roll < 0.08f) {
      h.island = true;
      h.green = fit(GenEllipse{0.80f, gv, 0.085f, 0.27f});
      add_bunker({0.72f, gv + side * 0.2f, 0.02f, 0.07f});
    } else {
      h.green = fit(GenEllipse{0.84f, gv, 0.06f, 0.2f});
      add_bunker({0.86f, gv + side * 0.32f, 0.035f, 0.09f});
      add_bunker({0.73f, gv - side * 0.25f, 0.03f, 0.1f});
      if (roll < 0.45f) add_water({0.48f, 0.5f, 0.12f, 0.4f});
    }
    h.fw_from = 2;
    h.fw_to = 1;
    h.fw_width = 0;
    h.cup = {h.green.cu + 0.02f, gv + r.uniform(-0.08f, 0.08f)};
  } else if (h.shape_par == 4) {
    const float tv = 0.5f + r.uniform(-0.15f, 0.15f);
    const float gv = 0.5f - side * r.uniform(0.0f, 0.22f);
    // The bend sits off the straight tee-to-green line by 0.1 to 0.28.
    const float chord = tv + (gv - tv) * (0.56f - 0.05f) / (0.88f - 0.05f);
    const float dv = clampf(chord + side * r.uniform(0.1f, 0.28f), 0.1f, 0.9f);
    h.path[0] = {0.05f, tv};
    h.path[1] = {0.56f, dv};
    h.path[2] = {0.88f, gv};
    h.path_len = 3;
    h.green = fit(GenEllipse{0.88f, gv, 0.05f, 0.17f});
    add_bunker({0.60f, dv + side * 0.24f, 0.04f, 0.1f});
    add_bunker({0.80f, gv + side * 0.28f, 0.03f, 0.09f});
    add_bunker({0.95f, gv - side * 0.26f, 0.025f, 0.08f});
    if (r.unit() < 0.3f) add_water({0.32f, 0.5f - side * 0.38f, 0.14f, 0.12f});
    h.fw_from = 0.24f;
    h.fw_to = 0.93f;
    h.fw_width = 0.11f;
    h.cup = {0.885f, gv + r.uniform(-0.1f, 0.1f)};
  } else {
    const float tv = 0.5f + r.uniform(-0.12f, 0.12f);
    const float b1 = 0.5f + side * 0.22f;
    const float b2 = 0.5f - side * 0.2f;
    const float gv = 0.5f + side * r.uniform(0.0f, 0.15f);
    h.path[0] = {0.04f, tv};
    h.path[1] = {0.38f, b1};
    h.path[2] = {0.68f, b2};
    h.path[3] = {0.9f, gv};
    h.path_len = 4;
    h.green = fit(GenEllipse{0.9f, gv, 0.045f, 0.16f});
    add_bunker({0.4f, b1 + side * 0.25f, 0.035f, 0.09f});
    add_bunker({0.68f, b2 - side * 0.24f, 0.04f, 0.08f});
    add_bunker({0.83f, gv - side * 0.26f, 0.03f, 0.08f});
    if (r.unit() < 0.5f) add_water({0.79f, gv + side * 0.34f, 0.06f, 0.14f});
    h.fw_from = 0.2f;
    h.fw_to = 0.95f;
    h.fw_width = 0.11f;
    h.cup = {0.905f, gv + r.uniform(-0.08f, 0.08f)};
  }
  // The cup stays on the green.
  h.cup.u = clampf(h.cup.u, h.green.cu - h.green.ru * 0.7f, h.green.cu + h.green.ru * 0.7f);
  h.cup.v = clampf(h.cup.v, h.green.cv - h.green.rv * 0.7f, h.green.cv + h.green.rv * 0.7f);
  for (int i = 0; i < h.path_len; i++) h.path[i] = fit(h.path[i]);
  // Trees down both sides, away from play.
  for (int i = 0; i < GenHole::kMaxTrees; i++) {
    const float u = r.uniform(0.12f, 0.98f);
    const float v = (r.next() & 1) ? r.uniform(0.0f, 0.12f) : r.uniform(0.88f, 1.0f);
    h.trees[h.tree_count++] = fit(GenPoint{u, v});
  }
  return h;
}

}  // namespace golf
