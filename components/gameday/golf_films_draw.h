// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// Paints the golf moment films (golf_films.h) into an RGB565 buffer, one
// frame at t seconds into the film. Each paint clears the frame first,
// except the eagle's, which goes over the hole cam's last frame. Text is
// the page's: film_texts() says where it goes, and the black bands behind
// the header and footer are painted here. Pure, no ESPHome or LVGL
// includes, no allocation.
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "golf_films.h"
#include "golf_race_draw.h"
#include "golf_sprites.h"

namespace golf {

// Colours from the design mockup.
constexpr uint32_t kFilmFairway = 0x1C701C;  // (28, 112, 28)
constexpr uint32_t kFilmGreen = 0x3CC440;    // (60, 196, 64)
constexpr uint32_t kFilmGreen2 = 0x42D046;   // (66, 208, 70)
constexpr uint32_t kFilmTee = 0x30AA36;      // (48, 170, 54)
constexpr uint32_t kFilmWater = 0x1038B0;    // (16, 56, 176)
constexpr uint32_t kFilmWater2 = 0x3268E2;   // (50, 104, 226)
constexpr uint32_t kFilmTrees = 0x082C16;    // (8, 44, 22)
constexpr uint32_t kFilmTracer = 0xFFBE28;   // (255, 190, 40)
constexpr uint32_t kFilmBall = 0xFFFFFF;
constexpr uint32_t kFilmLip = 0xC8FFC8;      // (200, 255, 200)
constexpr uint32_t kFilmRed = 0xFF2828;
constexpr uint32_t kSkyTop = 0x060E30;       // (6, 14, 48)
constexpr uint32_t kSkyBottom = 0x28508C;    // (40, 80, 140)
constexpr uint32_t kFilmRough = 0x08280A;    // (8, 40, 10)
constexpr uint32_t kFilmRough2 = 0x0C320E;   // (12, 50, 14)
constexpr uint32_t kFilmFringe = 0x249628;   // (36, 150, 40)
constexpr uint32_t kFilmSand = 0xD2B260;     // (210, 178, 96)
constexpr uint32_t kFilmCupLip = 0x78E678;   // (120, 230, 120)
constexpr uint32_t kFilmBallShade = 0x0A460A;  // (10, 70, 10), under the ball
constexpr uint32_t kFilmBallTop = 0xC8C8C8;  // (200, 200, 200)
constexpr uint32_t kFilmRead = 0xEBFFEB;     // (235, 255, 235), the read's dots
constexpr uint32_t kFilmBoxFill = 0x060E28;  // (6, 14, 40)
constexpr uint32_t kFilmBoxLine = 0x464646;  // (70, 70, 70)

// The films' seeds: the same crowd and confetti every time a film plays.
constexpr uint32_t kAceConfettiSeed = 4;
constexpr uint32_t kAceFireworkSeed = 6;
constexpr uint32_t kAceCupCrowdSeed = 7;
constexpr uint32_t kAcePartyCrowdSeed = 9;
constexpr uint32_t kPlayoffCrowdSeed = 5;
constexpr uint32_t kPlayoffConfettiSeed = 8;
constexpr uint32_t kBirdieCrowdSeed = 11;

inline void film_clear(RaceCanvas &c, uint32_t rgb = 0) { draw_race_rect(c, 0, 0, c.w - 1, c.h - 1, rgb); }

// The black band behind the 8 px header, and behind a footer from row y.
inline void film_header_band(RaceCanvas &c) { draw_race_rect(c, 0, 0, c.w - 1, 7, 0); }
inline void film_footer_band(RaceCanvas &c, int y) { draw_race_rect(c, 0, y, c.w - 1, c.h - 1, 0); }

// A sky fading from top to bottom over rows y0 up to y1.
inline void film_sky(RaceCanvas &c, int y0, int y1, uint32_t top = kSkyTop, uint32_t bottom = kSkyBottom) {
  int span = y1 - y0 > 1 ? y1 - y0 : 1;
  for (int y = y0; y < y1; y++) {
    uint32_t rgb = lerp_rgb(top, bottom, static_cast<float>(y - y0) / span);
    for (int x = 0; x < c.w; x++) c.put(x, y, rgb);
  }
}

// A wooded skyline down to row base, scrolled by offset.
inline void film_treeline(RaceCanvas &c, int base, float offset, float seed) {
  for (int x = 0; x < c.w; x++) {
    float fx = x + offset;
    int top = px_floor(base - 5 - 3.0f * std::sin(fx / 9.0f + seed) - 2.0f * std::sin(fx / 4.0f));
    for (int y = top; y <= base; y++) c.put(x, y, kFilmTrees);
  }
}

// ---------------------------------------------------------------- hole in one

// The swing close up at scale 2 (1 at 64 wide), k through the shot: the
// golfer swings, and after impact the ball flies off up and right with a
// fading gold trail.
inline void draw_ace_tee(RaceCanvas &c, float k, uint32_t shirt) {
  int w = c.w, h = c.h;
  int base = ace_tee_base(h);
  film_sky(c, 8, base);
  film_treeline(c, base - 6, 0.0f, 1.0f);
  draw_race_rect(c, 0, base - 6, w - 1, h - 1, scale_rgb(kFilmFairway, 0.5f));
  draw_race_rect(c, 0, base, w - 1, base + 1, kFilmTee);
  int sc = ace_scale(w);
  int ball = draw_golfer_swing(c, ace_tee_x(w), base, shirt, swing_angle(k), sc, 7, 3) + 2 * sc;
  if (k < kImpactT) {
    draw_race_rect(c, ball, base - 1, ball + 1, base, kFilmBall);
  } else {
    float kk = (k - kImpactT) / (1.0f - kImpactT);
    for (int j = 1; j <= 5; j++) {
      float q = kk - j * 0.04f;
      if (q > 0.0f) c.put(px_floor(ball + q * w * 1.4f), px_floor(base - q * h * 1.6f), scale_rgb(kGold, 1.0f - j * 0.15f));
    }
    float by = base - kk * h * 1.6f;
    if (by > 8.0f) {
      int bx = px_floor(ball + kk * w * 1.4f);
      draw_race_rect(c, bx, px_floor(by), bx + 1, px_floor(by) + 1, kFilmBall);
    }
  }
}

// The tracer over the hole, k through the shot: the camera eases down the
// hole past the water to the green with the stands behind it, the ball
// drawing its gold arc.
inline void draw_ace_tracer(RaceCanvas &c, float k, float t) {
  int w = c.w, h = c.h;
  TracerView v = ace_tracer_view(w, h, k);
  film_sky(c, 8, v.base);
  film_treeline(c, v.base - 4, v.camx * 0.5f, 2.0f);
  int ripple = static_cast<int>(t * 10.0f);
  for (int x = 0; x < w; x++) {
    float wx = x + v.camx;
    uint32_t col = kFilmFairway;
    if (wx > v.world_w * 0.25f && wx < v.world_w * 0.6f)
      col = (x + ripple) % 9 ? kFilmWater : kFilmWater2;
    else if (std::fabs(wx - v.cup) < w * 0.16f)
      col = kFilmGreen2;
    for (int y = v.base + 2; y < h; y++) c.put(x, y, scale_rgb(col, 0.55f));
    c.put(x, v.base, col);
    c.put(x, v.base + 1, col);
  }
  // The stands behind the green: three rows of heads and shirts.
  float gx0 = v.cup - v.camx - w * 0.22f;
  if (gx0 < w) {
    int x0 = gx0 > 0.0f ? static_cast<int>(gx0) : 0;
    int x1 = static_cast<int>(gx0 + w * 0.44f);
    if (x1 > w) x1 = w;
    for (int row = 0; row < 3; row++)
      for (int x = x0; x < x1; x++)
        if ((x + row) % 2 == 0) {
          c.put(x, v.base - 9 + row * 2, kCrowdShirts[(x * 7 + row * 3) % 8]);
          c.put(x, v.base - 10 + row * 2, kSkin);
        }
  }
  float fx = v.cup - v.camx;
  if (fx >= 0.0f && fx < w) draw_pin(c, static_cast<int>(fx), v.base, 12, static_cast<int>(t * 6.0f));
  // The arc so far, 40 steps, then the ball.
  BallSpot prev = ace_tracer_ball(v, h, 0.0f);
  for (int q = 1; q <= 40; q++) {
    BallSpot p = ace_tracer_ball(v, h, q / 40.0f * k);
    draw_race_line(c, px_floor(prev.x), px_floor(prev.y), px_floor(p.x), px_floor(p.y), kFilmTracer);
    prev = p;
  }
  BallSpot b = ace_tracer_ball(v, h, k);
  draw_race_rect(c, px_floor(b.x), px_floor(b.y) - 1, px_floor(b.x) + 1, px_floor(b.y), kFilmBall);
  film_header_band(c);
}

// The cup cam s seconds after the roll starts: the crowd behind the green,
// the cup and its flag, the ball's two hops and the drop. When it drops
// the crowd jumps, the flag shakes and the top clears for "IN!".
inline void draw_ace_cup(RaceCanvas &c, float s, float t) {
  int w = c.w, h = c.h;
  bool wide = film_wide(w);
  int gy = ace_green_y(w, h);
  bool in = s >= kFilmSpecs[0].start[kAceCupDrop] - kFilmSpecs[0].start[kAceCupRoll];
  film_sky(c, 8, gy - 14, 0x0A183C, 0x1E3C6E);
  draw_race_rect(c, 0, gy - 14, w - 1, gy - 1, 0x0E3C14);
  draw_crowd(c, 0, w, gy - 12, t, in ? 1.0f : 0.2f, 3, kAceCupCrowdSeed);
  draw_race_rect(c, 0, gy, w - 1, h - 1, kFilmGreen);
  for (int x = 0; x < w; x += 3) c.put(x, gy, kFilmGreen2);
  int cx = ace_cup_x(w), cw = ace_cup_w(w);
  draw_race_rect(c, cx - cw / 2, gy, cx + cw / 2, gy + 6, 0);
  draw_race_line(c, cx - cw / 2, gy, cx + cw / 2, gy, kFilmLip);
  int jig = in ? static_cast<int>(std::sin(t * 40.0f) * 1.5f) : 0;
  draw_race_line(c, cx + jig, 10, cx, gy + 5, kRacePole);
  int flap = static_cast<int>(t * 8.0f);
  for (int i = 0; i < (wide ? 7 : 5); i++) {
    int yy = 10 + ((i + flap) % 4 >= 2 ? 1 : 0);
    for (int y = yy; y <= yy + 3; y++) c.put(cx + 1 + i + jig, y, kRaceFlag);
  }
  BallSpot b = ace_cup_ball(w, h, s);
  if (b.visible) draw_race_rect(c, px_floor(b.x), px_floor(b.y), px_floor(b.x) + 1, px_floor(b.y) + 1, kFilmBall);
  draw_race_rect(c, 0, 0, w - 1, in ? (wide ? 11 : 7) : 7, 0);
}

// The party s seconds after the flash starts: confetti, fireworks one
// after another, the crowd jumping along the bottom and the golfer jumping
// with arms up (on the left at 128 wide, beside the title; in the middle
// at 64).
inline void draw_ace_party(RaceCanvas &c, float s, uint32_t shirt) {
  int w = c.w, h = c.h;
  bool wide = film_wide(w);
  draw_confetti(c, kAceConfettiSeed, wide ? 110 : 60, s);
  draw_fireworks(c, kAceFireworkSeed, 6, s);
  draw_crowd(c, 0, w, h - 4, s, 1.0f, 2, kAcePartyCrowdSeed);
  if (wide) {
    int jump = static_cast<int>(std::fabs(std::sin(s * 6.0f)) * 5.0f);
    draw_posed(c, 6, h - 7 - jump, shirt, Pose::kArmsUp, s, 2);
  } else {
    int jump = static_cast<int>(std::fabs(std::sin(s * 6.0f)) * 3.0f);
    draw_posed(c, w / 2 - 4, h - 8 - jump, shirt, Pose::kArmsUp, s, 1);
  }
}

// One frame of the hole in one, t seconds in, for a golfer in `shirt`.
inline void draw_hole_in_one(RaceCanvas &c, float t, uint32_t shirt) {
  FilmTime ft = film_time(Film::kHoleInOne, t);
  const FilmSpec &s = film_spec(Film::kHoleInOne);
  film_clear(c);
  switch (ft.phase) {
    case kAceTee:
      draw_ace_tee(c, ft.k, shirt);
      film_header_band(c);
      break;
    case kAceTracer:
      draw_ace_tracer(c, ft.k, t);
      break;
    case kAceCupRoll:
    case kAceCupDrop:
      draw_ace_cup(c, t - s.start[kAceCupRoll], t);
      break;
    case kAceFlash:
      film_clear(c, 0xFFFFFF);
      break;
    default:
      draw_ace_party(c, t - s.start[kAceFlash], shirt);
      break;
  }
}

// ---------------------------------------------------------------- new leader

constexpr uint32_t kLeaderBarGold = 0x3C2800;   // (60, 40, 0)
constexpr uint32_t kLeaderSweepGold = 0x785A0A;  // (120, 90, 10)

// One frame of the new leader, t seconds in, when the leader was row j
// (0 to 3) of the board before. Paints the leader's gold bar with its
// sweep, the crown once the climb is done and the bands; the page writes
// the rows at leader_row() over it.
inline void draw_new_leader(RaceCanvas &c, float t, int j) {
  int w = c.w, h = c.h;
  bool wide = film_wide(w), tall = film_tall(h);
  // The bar round the row's text: 1 px above the 8 px letters, or 5 above
  // the 12 px ones on the square
  const int y0 = tall ? -5 : -1, y1 = tall ? kTallRowH - 8 : (wide ? 12 : 10) - 2;
  film_clear(c);
  LeaderRow r = leader_row(j, j, w, t, h);
  if (r.visible) {
    draw_race_rect(c, 0, r.y + y0, w - 1, r.y + y1, kLeaderBarGold);
    int sx = leader_sweep_x(w, t);
    for (int d = -3; d <= 3; d++) {
      int x = sx + d;
      if (x < 0 || x >= w) continue;
      uint32_t rgb = scale_rgb(kLeaderSweepGold, 1.0f - (d < 0 ? -d : d) / 4.0f);
      for (int y = r.y + y0; y <= r.y + y1; y++) c.put(x, y, rgb);
    }
    if (film_time(Film::kNewLeader, t).phase >= kLeaderCrown)
      draw_crown(c, tall ? 22 : wide ? 20 : 13, r.y + (tall ? 2 : -2) - leader_crown_drop(t));
  }
  film_header_band(c);
  if (film_time(Film::kNewLeader, t).phase == kLeaderLead) film_footer_band(c, h - 9);
}

// ---------------------------------------------------------------- cut line

// One frame of the cut line, t seconds in: the dashed red line (dimmer
// until it settles) at cut_line_y() and the bands. The page writes the
// five rows at cut_row_y(), bright above the line and dim below, and the
// stamp in its box.
inline void draw_cut_line(RaceCanvas &c, float t) {
  int w = c.w, h = c.h;
  film_clear(c);
  FilmTime ft = film_time(Film::kCutLine, t);
  int ly = cut_line_y(t, h);
  uint32_t rgb = ft.phase >= kCutSettle ? kFilmRed : scale_rgb(kFilmRed, 0.8f);
  for (int x = 0; x < w; x += 4) {
    c.put(x, ly, rgb);
    c.put(x + 1, ly, rgb);
  }
  film_header_band(c);
  if (ft.phase == kCutWeekend) film_footer_band(c, h - 9);
}

// ---------------------------------------------------------------- playoff

// One frame of the playoff, t seconds in, for n golfers (2 to 4) in their
// shirts, the winner first. On the 18th tee at dusk: the sky, the stands
// and the crowd (on its feet from 4.5 s), the rope, the fairway and the
// tee, the golfers walking in and swinging. Then confetti, the trophy and
// the winner jumping with arms up.
inline void draw_playoff(RaceCanvas &c, float t, const uint32_t *shirts, int n) {
  int w = c.w, h = c.h;
  bool wide = film_wide(w);
  if (n > kPlayoffMax) n = kPlayoffMax;
  if (shirts == nullptr) n = 0;
  film_clear(c);
  FilmTime ft = film_time(Film::kPlayoff, t);
  if (ft.phase < kPlayoffTrophy) {
    int base = playoff_base(h);
    film_sky(c, 8, 20, 0x1E0A32, 0xC85A28);
    draw_race_rect(c, 0, 20, w - 1, 36, 0x1E1E28);
    draw_crowd(c, 0, w, 22, t, t > 4.5f ? 1.0f : 0.4f, 4, kPlayoffCrowdSeed);
    for (int x = 0; x < w; x += 2) c.put(x, 37, 0xC8C8C8);
    draw_race_rect(c, 0, 38, w - 1, base, scale_rgb(kFilmFairway, 0.6f));
    draw_race_rect(c, 0, base, w - 1, h - 1, scale_rgb(kFilmTee, 0.5f));
    draw_race_line(c, 0, base, w - 1, base, kFilmTee);
    for (int i = 0; i < n; i++) {
      PlayoffGolfer g = playoff_golfer(i, n, w, t);
      switch (g.state) {
        case OnTee::kWalking:
          draw_posed(c, g.x, base, shirts[i], Pose::kWalk, t);
          break;
        case OnTee::kSwinging:
          draw_golfer_swing(c, g.x, base, shirts[i], swing_angle(g.k), 1, 6, 3);
          break;
        case OnTee::kStanding:
          draw_posed(c, g.x, base, shirts[i], Pose::kStand, t);
          break;
        default:
          break;
      }
    }
    film_header_band(c);
    return;
  }
  float s = ft.local;
  draw_confetti(c, kPlayoffConfettiSeed, wide ? 110 : 60, s);
  if (wide) {
    draw_trophy(c, 4, 16, 3, s);
    if (n > 0) draw_posed(c, 110, h - 3 - playoff_jump(s), shirts[0], Pose::kArmsUp, s, 1);
  } else {
    // 64 wide: the winner's name fills the top line and the title sits
    // beside the trophy (golf_films.h film_texts), so no room is left for
    // the winner jumping. The trophy alone.
    draw_trophy(c, 2, 22, 2, s);
  }
}

// ---------------------------------------------------------------- eagle

// One frame of the eagle, t seconds in, over the hole cam's last frame
// (not cleared): the pin at the cup (cup_x, cup_y) with its flag to the
// left, the bird swooping in and perching on it, and from the tick the
// black band the score sits on.
inline void draw_eagle(RaceCanvas &c, float t, int cup_x, int cup_y) {
  int w = c.w, h = c.h;
  EaglePerch p = eagle_perch(w, cup_x, cup_y);
  for (int y = p.pole_top; y <= cup_y; y++) c.put(cup_x, y, kRacePole);
  int flap = static_cast<int>(t * 6.0f);
  for (int i = 0; i < 3 * p.scale; i++) {
    int yy = p.pole_top + 2 + ((i + flap) % 4 >= 2 ? 1 : 0);
    for (int y = yy; y <= yy + 2 * p.scale; y++) c.put(cup_x - 1 - i, y, kRaceFlag);
  }
  BirdSpot b = eagle_bird(w, cup_x, cup_y, t);
  draw_bird(c, px_floor(b.x), px_floor(b.y), b.frame, p.scale);
  if (film_time(Film::kEagle, t).phase >= kEagleTick) film_footer_band(c, eagle_band_y(w, h));
}

// ---------------------------------------------------------------- birdie putt

// Fills the ellipse centred on (cx, cy) with half axes rx, ry.
inline void film_ellipse(RaceCanvas &c, float cx, float cy, float rx, float ry, uint32_t rgb) {
  for (int y = px_floor(cy - ry); y <= px_floor(cy + ry) + 1; y++)
    for (int x = px_floor(cx - rx); x <= px_floor(cx + rx) + 1; x++) {
      float dx = (x - cx) / rx, dy = (y - cy) / ry;
      if (dx * dx + dy * dy <= 1.0f) c.put(x, y, rgb);
    }
}

// The putt's ball at (x, y): 2 px wide with a highlight above and a shadow
// under at 128 wide, one pixel and its shadow at 64.
inline void draw_putt_ball(RaceCanvas &c, int x, int y, bool wide) {
  if (wide) {
    draw_race_rect(c, x, y + 1, x + 1, y + 1, kFilmBallShade);
    draw_race_rect(c, x, y, x + 1, y, kFilmBall);
    c.put(x, y - 1, kFilmBallTop);
  } else {
    c.put(x, y + 1, kFilmBallShade);
    c.put(x, y, kFilmBall);
  }
}

// One frame of the birdie putt, t seconds in, for a golfer in `shirt`: the
// rough with a bunker in two corners, the striped green and its fringe, the
// crowd along the top, the cup and (until the roll) the flag, the read's
// dots, the ball, the ring as it drops, the golfer's box, and the bands:
// the header, the 64 wide footer, and at 128 wide the BIRDIE band.
inline void draw_birdie_putt(RaceCanvas &c, float t, uint32_t shirt) {
  int w = c.w, h = c.h;
  bool wide = film_wide(w);
  PuttGreen g = birdie_green(w, h);
  FilmTime ft = film_time(Film::kBirdiePutt, t);
  film_clear(c);
  for (int y = g.ay; y < g.ay + g.ah; y++)
    for (int x = g.ax; x < g.ax + g.aw; x++) {
      float dx = (x - g.cx) / g.rx, dy = (y - g.cy) / g.ry;
      float e = dx * dx + dy * dy;
      uint32_t rgb;
      if (e <= 1.0f)
        rgb = ((x + y) / 3) % 2 ? kFilmGreen2 : kFilmGreen;
      else if (e <= 1.25f)
        rgb = kFilmFringe;
      else
        rgb = (x / 2 + y / 2) % 2 ? kFilmRough2 : kFilmRough;
      c.put(x, y, rgb);
    }
  film_ellipse(c, g.ax + 0.06f * g.aw, g.ay + 0.05f * g.ah, 0.2f * g.aw, 0.25f * g.ah, kFilmSand);
  film_ellipse(c, g.ax + 0.97f * g.aw, static_cast<float>(g.ay + g.ah), 0.25f * g.aw, 0.25f * g.ah, kFilmSand);
  draw_crowd(c, g.ax, g.ax + g.aw, g.ay + 2, t, birdie_excite(t), 2, kBirdieCrowdSeed);

  float r = wide ? 2.0f : 1.5f;
  film_ellipse(c, g.cup_x + 0.5f, g.cup_y + 0.5f, r + 1.0f, r + 1.0f, kFilmCupLip);
  film_ellipse(c, g.cup_x + 0.5f, g.cup_y + 0.5f, r, r, 0);
  if (birdie_flag_in(t)) draw_pin(c, g.cup_x, g.cup_y - 1, wide ? 14 : 10, static_cast<int>(t * 6.0f));

  // A 12 px putt at 64 wide puts every other dot under a pixel apart, so
  // only every fourth is drawn there.
  for (int j = wide ? 2 : 4; j < 30; j += wide ? 2 : 4) {
    if (!birdie_dot(j, t)) continue;
    MapPoint p = birdie_path(g, j / 30.0f);
    c.put(static_cast<int>(std::lround(p.x)), static_cast<int>(std::lround(p.y)), kFilmRead);
  }
  BallSpot b = birdie_ball(w, h, t);
  if (b.visible) draw_putt_ball(c, static_cast<int>(std::lround(b.x)), static_cast<int>(std::lround(b.y)), wide);
  if (ft.phase == kPuttDrop) {
    float k = birdie_ring_k(t);
    if (k < 0.3f) c.put(g.cup_x, g.cup_y, 0x969696);
    float rr = 2.0f + k * 8.0f;
    uint32_t ring = scale_rgb(kFilmWhite, 1.0f - k);
    for (int i = 0; i < 48; i++) {
      float a = i * (6.2831853f / 48.0f);
      c.put(static_cast<int>(std::lround(g.cup_x + 0.5f + std::cos(a) * rr)),
            static_cast<int>(std::lround(g.cup_y + 0.5f + std::sin(a) * rr)), ring);
    }
  }

  PuttBox box = birdie_box(w, h, t);
  if (box.visible) {
    draw_race_rect(c, box.x, box.y, box.x + box.w - 1, box.y + box.h - 1, kFilmBoxLine);
    draw_race_rect(c, box.x + 1, box.y + 1, box.x + box.w - 2, box.y + box.h - 2, kFilmBoxFill);
    if (ft.phase == kPuttStroke)
      draw_golfer_swing(c, box.x + 6, box.y + box.h - 3, shirt, birdie_putter_angle(ft.k), 1, 7, 4);
    else
      draw_posed(c, box.x + 6, box.y + box.h - 3, shirt, Pose::kFist, ft.local, 1);
  }

  film_header_band(c);
  if (!wide) {
    film_footer_band(c, h - 8);
  } else if (ft.phase == kPuttCheer) {
    int y = birdie_band_y(h);
    film_footer_band(c, y);
    draw_race_line(c, 0, y, w - 1, y, scale_rgb(kFilmRed, 0.5f));
  }
}

// ---------------------------------------------------------------- back nine

// One frame of the back nine, t seconds in. The title card is black under
// the page's text; through the flight the page draws the course map at
// nine_view() and this only clears the header band; the race clears the
// frame and grows a bar under each of n rows (at most four), gaps[i]
// strokes behind the leader, in colours[i] at 60%.
inline void draw_back_nine(RaceCanvas &c, float t, const int *gaps, const uint32_t *colours, int n) {
  FilmTime ft = film_time(Film::kBackNine, t);
  if (ft.phase == kNineFlight) {
    film_header_band(c);
    return;
  }
  film_clear(c);
  if (ft.phase == kNineTitle) return;
  film_header_band(c);
  if (gaps == nullptr || colours == nullptr) return;
  if (n > 4) n = 4;
  // The bar a row under its name: 2 px thick under the 12 px letters
  const bool tall = film_tall(c.h);
  for (int i = 0; i < n; i++) {
    int y = nine_row_y(i, c.h) + (tall ? 15 : 9);
    for (int k = 0; k < (tall ? 2 : 1); k++)
      draw_race_line(c, 1, y + k, nine_bar_w(c.w, gaps[i], t), y + k, scale_rgb(colours[i], 0.6f));
  }
}

}  // namespace golf
