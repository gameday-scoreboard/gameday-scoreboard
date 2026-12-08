// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// Paints the hole cam (golf_holecam.h) into an RGB565 buffer, 128x64 or
// 64x64. The hole itself is painted once, when the replay starts, into a
// buffer the caller owns (the drawing area's size; PSRAM on the panel), and
// each frame copies it and adds the flag, the ball, its flight and the
// golfer's swing inset. The putts play on a close-up of the green, which
// can be painted once into a second buffer or every frame.
//
// Text (hole, par, yards, the golfer's name, the result word) is not painted
// here: the page draws it with the panel's fonts in the header and footer
// rows, which are left black. Pure, no ESPHome or LVGL includes, no
// allocation.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "golf_holecam.h"

namespace golf {

// Colours from the design mockup.
constexpr uint32_t kCamRough = 0x08280A;     // (8, 40, 10)
constexpr uint32_t kCamRough2 = 0x0C320E;    // (12, 50, 14)
constexpr uint32_t kCamFairway = 0x1C701C;   // (28, 112, 28)
constexpr uint32_t kCamFairway2 = 0x228020;  // (34, 128, 32)
constexpr uint32_t kCamFringe = 0x249628;    // (36, 150, 40)
constexpr uint32_t kCamGreen = 0x3CC440;     // (60, 196, 64)
constexpr uint32_t kCamGreen2 = 0x42D046;    // (66, 208, 70)
constexpr uint32_t kCamTee = 0x30AA36;       // (48, 170, 54)
constexpr uint32_t kCamSand = 0xD2B260;      // (210, 178, 96)
constexpr uint32_t kCamSand2 = 0xBA9A50;     // (186, 154, 80)
constexpr uint32_t kCamWater = 0x1038B0;     // (16, 56, 176)
constexpr uint32_t kCamWater2 = 0x3268E2;    // (50, 104, 226)
constexpr uint32_t kCamTree = 0x006028;      // (0, 96, 40)
constexpr uint32_t kCamTree2 = 0x28963C;     // (40, 150, 60)
constexpr uint32_t kCamFlag = 0xF01E1E;      // (240, 30, 30)
constexpr uint32_t kCamPole = 0xC8C8C8;      // (200, 200, 200)
constexpr uint32_t kCamCup = 0x000000;
constexpr uint32_t kCamCupRim = 0x78E678;    // (120, 230, 120)
constexpr uint32_t kCamBall = 0xFFFFFF;
constexpr uint32_t kCamBallTop = 0xC8C8C8;   // (200, 200, 200)
constexpr uint32_t kCamBallShadow = 0x0A460A;  // (10, 70, 10), under a ball on the green
constexpr uint32_t kCamFlightShadow = 0x001400;  // (0, 20, 0)
constexpr uint32_t kCamSky = 0x060E28;       // (6, 14, 40), the inset's sky
constexpr uint32_t kCamInsetEdge = 0x464646;  // (70, 70, 70)
constexpr uint32_t kCamSkin = 0xECB284;      // (236, 178, 132)
constexpr uint32_t kCamPants = 0x46465A;     // (70, 70, 80)
constexpr uint32_t kCamShoes = 0xEBEBEB;     // (235, 235, 235)
constexpr uint32_t kCamClub = 0xAAAAB4;      // (170, 170, 180)
constexpr uint32_t kCamClubHead = 0xDCDCE6;  // (220, 220, 230)
constexpr uint32_t kCamDropGrey = 0x969696;  // (150, 150, 150)

// The result's colour: gold for an ace, eagle or better, red for a birdie,
// white for par, blue for bogey or worse.
constexpr uint32_t kCamGold = 0xFFB000;   // (255, 176, 0)
constexpr uint32_t kCamRed = 0xFF2828;    // (255, 40, 40)
constexpr uint32_t kCamWhite = 0xE1E1E1;  // (225, 225, 225)
constexpr uint32_t kCamBlue = 0x468CFF;   // (70, 140, 255)

// The trail behind a ball in flight: white at 52%, 44% ... 12%.
constexpr uint32_t kCamTrail[6] = {0x757575, 0x636363, 0x515151, 0x3F3F3F, 0x2D2D2D, 0x1B1B1B};

inline uint16_t cam_565(uint32_t rgb) {
  return static_cast<uint16_t>(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}

inline uint32_t cam_scale(uint32_t rgb, float k) {
  auto ch = [k](uint32_t v) -> uint32_t {
    const float f = v * k;
    return f <= 0 ? 0 : (f >= 255 ? 255 : static_cast<uint32_t>(f));
  };
  return (ch(rgb >> 16 & 0xFF) << 16) | (ch(rgb >> 8 & 0xFF) << 8) | ch(rgb & 0xFF);
}

// A w x h RGB565 buffer, `stride` pixels a row (0 means w). Writes outside
// it are dropped.
struct CamCanvas {
  uint16_t *px{nullptr};
  int w{0}, h{0}, stride{0};
  void put(int x, int y, uint32_t rgb) {
    if (px == nullptr || x < 0 || y < 0 || x >= w || y >= h) return;
    px[y * (stride ? stride : w) + x] = cam_565(rgb);
  }
  void put565(int x, int y, uint16_t v) {
    if (px == nullptr || x < 0 || y < 0 || x >= w || y >= h) return;
    px[y * (stride ? stride : w) + x] = v;
  }
  uint16_t get(int x, int y) const {
    if (px == nullptr || x < 0 || y < 0 || x >= w || y >= h) return 0;
    return px[y * (stride ? stride : w) + x];
  }
};

inline int cam_round(float v) { return static_cast<int>(std::lround(v)); }

// A straight line, ends included (Bresenham).
inline void cam_line(CamCanvas &c, int x0, int y0, int x1, int y1, uint32_t rgb) {
  const int dx = x1 > x0 ? x1 - x0 : x0 - x1;
  const int dy = y1 > y0 ? y0 - y1 : y1 - y0;
  const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    c.put(x0, y0, rgb);
    if (x0 == x1 && y0 == y1) break;
    const int e2 = 2 * err;
    if (e2 >= dy) err += dy, x0 += sx;
    if (e2 <= dx) err += dx, y0 += sy;
  }
}

inline void cam_rect(CamCanvas &c, int x0, int y0, int x1, int y1, uint32_t rgb) {
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) c.put(x, y, rgb);
}

// A circle's outline (midpoint), radius r.
inline void cam_circle(CamCanvas &c, int cx, int cy, int r, uint32_t rgb) {
  if (r <= 0) {
    c.put(cx, cy, rgb);
    return;
  }
  int x = r, y = 0, err = 1 - r;
  while (x >= y) {
    const int px[8] = {cx + x, cx - x, cx + x, cx - x, cx + y, cx - y, cx + y, cx - y};
    const int py[8] = {cy + y, cy + y, cy - y, cy - y, cy + x, cy + x, cy - x, cy - x};
    for (int i = 0; i < 8; i++) c.put(px[i], py[i], rgb);
    y++;
    if (err < 0) {
      err += 2 * y + 1;
    } else {
      x--;
      err += 2 * (y - x) + 1;
    }
  }
}

// ------------------------------------------------------------ the hole

namespace cam_detail {

inline bool is_sand_or_water(uint32_t c) {
  return c == kCamSand || c == kCamSand2 || c == kCamWater || c == kCamWater2;
}

// Fills a packed outline: inside by even-odd at each pixel, and its edges
// drawn so a small one still shows. `to_px` turns hole space into the
// canvas's pixels.
template <typename ToPx>
inline void fill_outline(CamCanvas &c, const ShotHole &h, const PackedShape &s, uint32_t rgb, ToPx to_px) {
  float xs[shot_detail::kMaxOutline], ys[shot_detail::kMaxOutline];
  const int n = shot_detail::outline_px(h, s, to_px, xs, ys);
  float x_lo = 1e9f, x_hi = -1e9f, y_lo = 1e9f, y_hi = -1e9f;
  for (int i = 0; i < n; i++) {
    x_lo = xs[i] < x_lo ? xs[i] : x_lo;
    x_hi = xs[i] > x_hi ? xs[i] : x_hi;
    y_lo = ys[i] < y_lo ? ys[i] : y_lo;
    y_hi = ys[i] > y_hi ? ys[i] : y_hi;
  }
  if (s.kind == ShapeKind::STREAM) {
    // A stream is an open line, 2 px wide.
    for (int i = 1; i < n; i++) {
      cam_line(c, cam_round(xs[i - 1]), cam_round(ys[i - 1]), cam_round(xs[i]), cam_round(ys[i]), rgb);
      cam_line(c, cam_round(xs[i - 1]), cam_round(ys[i - 1]) + 1, cam_round(xs[i]), cam_round(ys[i]) + 1, rgb);
    }
    return;
  }
  const int y0 = static_cast<int>(std::floor(y_lo > -1 ? y_lo : -1)), y1 = static_cast<int>(std::ceil(y_hi < c.h ? y_hi : c.h));
  const int x0 = static_cast<int>(std::floor(x_lo > -1 ? x_lo : -1)), x1 = static_cast<int>(std::ceil(x_hi < c.w ? x_hi : c.w));
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      if (shot_detail::px_in_polygon(xs, ys, n, x, y)) c.put(x, y, rgb);
  for (int i = 0, j = n - 1; i < n; j = i++)
    cam_line(c, cam_round(xs[j]), cam_round(ys[j]), cam_round(xs[i]), cam_round(ys[i]), rgb);
}

}  // namespace cam_detail

// The hole from above into `bg`, a canvas the size of the drawing area:
// rough, the fairway along the center line, water, bunkers, the green and
// its fringe, a real hole's outlines on top, trees down the sides and the
// tee box. Slow (every pixel against every part of the hole), so it runs
// once per replay, and in pieces on the panel (cam_paint_step): rows
// [y0, y1) of the ground first, then paint_hole_top once every row is down.
inline void paint_hole_rows(CamCanvas &bg, const ShotHole &h, int y0, int y1) {
  const int w = bg.w, ht = bg.h;
  if (w <= 0 || ht <= 0 || h.path_len < 2) return;
  y0 = y0 < 0 ? 0 : y0;
  y1 = y1 > ht ? ht : y1;
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < w; x++) {
      const float fx = static_cast<float>(x), fy = static_cast<float>(y);
      uint32_t c = ((x / 2 + y / 2) % 2) ? kCamRough2 : kCamRough;
      float along = 0;
      const float d = hole_px_line(h, w, ht, fx, fy, &along);
      if (d < h.fw_width * ht && h.fw_from <= along && along <= h.fw_to) c = ((x / 4) % 2) ? kCamFairway2 : kCamFairway;
      const uint32_t water = ((x + y * 3) % 11 == 0) ? kCamWater2 : kCamWater;
      if (h.island && hole_px_ell(w, ht, fx, fy, h.green, 2.5f) > 1 && along > 0.12f) c = water;
      for (int i = 0; i < h.water_count; i++)
        if (hole_px_ell(w, ht, fx, fy, h.water[i], 0) <= 1) c = water;
      // A real hole's bunkers are drawn from their outlines below.
      if (h.course == nullptr)
        for (int i = 0; i < h.bunker_count; i++)
          if (hole_px_ell(w, ht, fx, fy, h.bunkers[i], 0) <= 1) c = ((x + y) % 5 == 0) ? kCamSand2 : kCamSand;
      const float g = hole_px_ell(w, ht, fx, fy, h.green, 0);
      if (g <= 1.0f)
        c = (((x + y) / 2) % 2) ? kCamGreen2 : kCamGreen;
      else if (g <= 1.35f && !cam_detail::is_sand_or_water(c))
        c = kCamFringe;
      bg.put(x, y, c);
    }
}

// What goes over the ground: a real hole's outlines, the trees and the tee
// box. Fast next to the ground; it needs every row painted first.
inline void paint_hole_top(CamCanvas &bg, const ShotHole &h) {
  const int w = bg.w, ht = bg.h;
  if (w <= 0 || ht <= 0 || h.path_len < 2) return;
  if (h.course && h.packed) {
    static constexpr ShapeKind kOrder[5] = {ShapeKind::WATER, ShapeKind::STREAM, ShapeKind::BUNKER, ShapeKind::TEE,
                                            ShapeKind::GREEN};
    static constexpr uint32_t kColour[5] = {kCamWater, kCamWater2, kCamSand, kCamTee, kCamGreen};
    for (int o = 0; o < 5; o++)
      for (int r = 0; r < h.packed->ref_count; r++) {
        const PackedShape &s = h.course->shapes[h.course->refs[h.packed->ref_first + r]];
        if (s.kind == kOrder[o])
          cam_detail::fill_outline(bg, h, s, kColour[o], [w, ht](GenPoint q) { return GenPoint{q.u * (w - 1), q.v * (ht - 1)}; });
      }
  }
  for (int i = 0; i < h.tree_count; i++) {
    const int tx = static_cast<int>(h.trees[i].u * (w - 1)), ty = static_cast<int>(h.trees[i].v * (ht - 1));
    cam_rect(bg, tx - 1, ty - 1, tx + 1, ty + 1, kCamTree);
    bg.put(tx, ty - 1, kCamTree2);
    bg.put(tx - 1, ty, kCamTree2);
  }
  const int tx = cam_round(h.path[0].u * (w - 1)), ty = cam_round(h.path[0].v * (ht - 1));
  cam_rect(bg, tx - 1, ty - 2, tx + 2, ty + 2, kCamTee);
}

inline void paint_hole(CamCanvas &bg, const ShotHole &h) {
  paint_hole_rows(bg, h, 0, bg.h);
  paint_hole_top(bg, h);
}

// The green close-up into `gbg`, a canvas the size of the drawing area at
// `a`: the green, its fringe and rough round it, striped, and the bunkers
// beside the green. The cup and flag go on per frame. Rows [y0, y1) only,
// so the panel can paint it in pieces too. Pixel for pixel what
// green_px_lie says, but a real hole's bunker outlines are turned into
// pixels once a call here, not once a pixel: on the panel that took a
// bunker-heavy green (TPC Sawgrass 14) to about 12 ms a row.
inline void paint_green_rows(CamCanvas &gbg, const ShotHole &h, const CamArea &a, int y0, int y1) {
  y0 = y0 < 0 ? 0 : y0;
  y1 = y1 > a.h ? a.h : y1;
  const bool real = h.course && h.packed;
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < a.w; x++) {
      const int X = x + a.x, Y = y + a.y;  // the stripes follow the panel's pixels
      uint32_t c;
      switch (real ? green_px_ground(h, x, y) : green_px_lie(h, x, y)) {
        case Lie::GREEN:
          c = (((X + Y) / 3) % 2) ? kCamGreen2 : kCamGreen;
          break;
        case Lie::FRINGE:
          c = kCamFringe;
          break;
        case Lie::SAND:
          c = kCamSand;
          break;
        default:
          c = ((X / 2 + Y / 2) % 2) ? kCamRough2 : kCamRough;
          break;
      }
      gbg.put(x, y, c);
    }
  if (!real || y0 >= y1) return;
  // Only rows [y0, y1) of the canvas, with y counted from y0.
  const int stride = gbg.stride ? gbg.stride : gbg.w;
  CamCanvas rows{gbg.px ? gbg.px + y0 * stride : nullptr, gbg.w, y1 - y0, stride};
  auto to_px = [&h](GenPoint q) { return green_to_px(h, q); };
  float xs[shot_detail::kMaxOutline], ys[shot_detail::kMaxOutline];
  for (int r = 0; r < h.packed->ref_count; r++) {
    const PackedShape &s = shot_detail::shape(h, r);
    if (s.kind != ShapeKind::BUNKER) continue;
    const int n = shot_detail::outline_px(h, s, to_px, xs, ys);
    if (n < 2) continue;
    // Inside, by even-odd at each pixel of the outline's box in these rows.
    float x_lo = 1e9f, x_hi = -1e9f, y_lo = 1e9f, y_hi = -1e9f;
    for (int i = 0; i < n; i++) {
      x_lo = xs[i] < x_lo ? xs[i] : x_lo;
      x_hi = xs[i] > x_hi ? xs[i] : x_hi;
      y_lo = ys[i] < y_lo ? ys[i] : y_lo;
      y_hi = ys[i] > y_hi ? ys[i] : y_hi;
    }
    const int by0 = std::max(y0, static_cast<int>(std::floor(y_lo))), by1 = std::min(y1 - 1, static_cast<int>(std::ceil(y_hi)));
    const int bx0 = std::max(0, static_cast<int>(std::floor(x_lo))), bx1 = std::min(a.w - 1, static_cast<int>(std::ceil(x_hi)));
    for (int y = by0; y <= by1; y++)
      for (int x = bx0; x <= bx1; x++)
        if (shot_detail::px_in_polygon(xs, ys, n, x, y)) gbg.put(x, y, kCamSand);
    // The edges, each walked once (px_on_line walks one from its start for
    // every pixel it is asked about, which a magnified edge makes long).
    for (int i = 0, j = n - 1; i < n; j = i++)
      cam_line(rows, shot_detail::iround(xs[j]), shot_detail::iround(ys[j]) - y0, shot_detail::iround(xs[i]),
               shot_detail::iround(ys[i]) - y0, kCamSand);
  }
}

inline void paint_green(CamCanvas &gbg, const ShotHole &h, const CamArea &a) { paint_green_rows(gbg, h, a, 0, a.h); }

// Paints a replay's two backgrounds `rows` rows a call: the hole's ground,
// then the green close-up, then the hole's outlines, trees and tee. `step`
// starts at 0 and is kept by the caller; true once both pictures are done.
// On the ESP32-S3 (Waveshare, 128x56 area, measured 12/3 2026) the whole
// hole took 31 to 61 ms and the green about 24 ms in one call, more than a
// loop pass may take; 8 rows a call keeps each call near 9 ms or under.
inline bool cam_paint_step(CamCanvas &hole, CamCanvas &green, const CamScene &s, int &step, int rows) {
  const int ah = s.area.h;
  rows = rows < 1 ? 1 : rows;
  if (step < ah) {
    paint_hole_rows(hole, s.hole, step, step + rows);
    step = step + rows < ah ? step + rows : ah;
    return false;
  }
  if (step < 2 * ah) {
    const int y = step - ah;
    paint_green_rows(green, s.hole, s.area, y, y + rows);
    step = step + rows < 2 * ah ? step + rows : 2 * ah;
    return false;
  }
  if (step == 2 * ah) {
    paint_hole_top(hole, s.hole);
    step++;
  }
  return true;
}

// ------------------------------------------------------------ the golfer

// The golfer from the side, facing right, 8 wide and 15 tall. 0 is empty,
// then cap, brim, skin, shirt, pants, shoes. The arms and club are lines
// from the shoulder, so one body swings at any angle.
constexpr int kGolferW = 8;
constexpr int kGolferH = 15;
constexpr int kGolferShoulderX = 3;
constexpr int kGolferShoulderY = 5;
inline constexpr uint8_t kGolferBody[kGolferH][kGolferW] = {
    {0, 0, 1, 1, 1, 0, 0, 0},  // ..HHH...
    {0, 1, 1, 1, 1, 2, 2, 0},  // .HHHHBB.
    {0, 0, 3, 3, 3, 0, 0, 0},  // ..SSS...
    {0, 0, 3, 3, 3, 0, 0, 0},  // ..SSS...
    {0, 0, 4, 4, 4, 0, 0, 0},  // ..TTT...
    {0, 4, 4, 4, 4, 4, 0, 0},  // .TTTTT..
    {0, 4, 4, 4, 4, 4, 0, 0},  // .TTTTT..
    {0, 4, 4, 4, 4, 4, 0, 0},  // .TTTTT..
    {0, 0, 5, 5, 5, 0, 0, 0},  // ..PPP...
    {0, 0, 5, 5, 5, 0, 0, 0},  // ..PPP...
    {0, 0, 5, 0, 5, 0, 0, 0},  // ..P.P...
    {0, 5, 5, 0, 5, 5, 0, 0},  // .PP.PP..
    {0, 5, 0, 0, 0, 5, 0, 0},  // .P...P..
    {0, 5, 0, 0, 0, 5, 0, 0},  // .P...P..
    {6, 6, 0, 0, 0, 6, 6, 0},  // WW...WW.
};

// The golfer with feet on row y, left edge x, the club at `angle` degrees
// (swing_angle). The cap is the shirt's colour, its brim at 70%. Returns
// where the ball sits: x + 6 on row y.
inline CamPx draw_golfer(CamCanvas &c, int x, int y, uint32_t shirt, float angle, int arm_len, int club_len) {
  const uint32_t cols[7] = {0, shirt, cam_scale(shirt, 0.7f), kCamSkin, shirt, kCamPants, kCamShoes};
  const int top = y - kGolferH + 1;
  for (int r = 0; r < kGolferH; r++)
    for (int col = 0; col < kGolferW; col++)
      if (kGolferBody[r][col]) c.put(x + col, top + r, cols[kGolferBody[r][col]]);
  const float a = angle * 3.14159265f / 180.0f;
  const float sx = x + kGolferShoulderX, sy = top + kGolferShoulderY;
  const float hx = sx + std::cos(a) * arm_len, hy = sy + std::sin(a) * arm_len;
  cam_line(c, cam_round(sx), cam_round(sy), cam_round(hx), cam_round(hy), kCamSkin);
  const float cx = hx + std::cos(a) * club_len, cy = hy + std::sin(a) * club_len;
  cam_line(c, cam_round(hx), cam_round(hy), cam_round(cx), cam_round(cy), kCamClub);
  c.put(cam_round(cx), cam_round(cy), kCamClubHead);
  return {static_cast<float>(x + 6), static_cast<float>(y)};
}

// The pin: a pole from the cup at (x, y) up `h` pixels, the flag 4 wide to
// its right, rippling with `wave`.
inline void draw_cam_flag(CamCanvas &c, int x, int y, int h, int wave) {
  cam_line(c, x, y - h, x, y, kCamPole);
  for (int i = 0; i < 4; i++) {
    const int yy = y - h + (((i + wave) % 4) >= 2 ? 1 : 0);
    for (int j = 0; j < 3; j++) c.put(x + 1 + i, yy + j, kCamFlag);
  }
}

constexpr int kInsetW = 20;
constexpr int kInsetH = 22;

// Where the swing inset goes: the corner of the area farthest from both
// the ball and the cup. Returns its top left.
inline CamPx cam_inset_at(const CamArea &a, CamPx ball, CamPx cup) {
  float best = -1;
  CamPx at{static_cast<float>(a.x + 1), static_cast<float>(a.y + 1)};
  const int xs[2] = {a.x + 1, a.x + a.w - kInsetW - 1};
  const int ys[2] = {a.y + 1, a.y + a.h - kInsetH - 1};
  for (int cx : xs)
    for (int cy : ys) {
      const float mx = cx + kInsetW / 2.0f, my = cy + kInsetH / 2.0f;
      const float db = std::sqrt((mx - ball.x) * (mx - ball.x) + (my - ball.y) * (my - ball.y));
      const float dc = std::sqrt((mx - cup.x) * (mx - cup.x) + (my - cup.y) * (my - cup.y));
      const float d = db < dc ? db : dc;
      if (d > best) {
        best = d;
        at = {static_cast<float>(cx), static_cast<float>(cy)};
      }
    }
  return at;
}

// The swing inset: a side view of the golfer swinging, k (0 to 1) through
// the swing, in a box with sky and a strip of fairway. The ball leaves at
// impact: up and away for a full shot, along the ground for a putt.
inline void draw_inset(CamCanvas &c, const CamArea &a, CamPx ball, CamPx cup, float k, bool putt, uint32_t shirt) {
  const CamPx at = cam_inset_at(a, ball, cup);
  const int bx = static_cast<int>(at.x), by = static_cast<int>(at.y);
  cam_rect(c, bx, by, bx + kInsetW - 1, by + kInsetH - 1, kCamSky);
  cam_line(c, bx, by, bx + kInsetW - 1, by, kCamInsetEdge);
  cam_line(c, bx, by + kInsetH - 1, bx + kInsetW - 1, by + kInsetH - 1, kCamInsetEdge);
  cam_line(c, bx, by, bx, by + kInsetH - 1, kCamInsetEdge);
  cam_line(c, bx + kInsetW - 1, by, bx + kInsetW - 1, by + kInsetH - 1, kCamInsetEdge);
  cam_rect(c, bx + 1, by + kInsetH - 4, bx + kInsetW - 2, by + kInsetH - 2, kCamFairway);
  const int fx = bx + 4, fy = by + kInsetH - 4;
  const CamPx feet = draw_golfer(c, fx, fy, shirt, swing_angle(k, putt), 3, putt ? 5 : 7);
  const int ball_x = static_cast<int>(feet.x) + 2;
  if (k < kSwingImpact) {
    c.put(ball_x, fy, kCamBall);
    return;
  }
  const float kk = (k - kSwingImpact) / (1 - kSwingImpact);
  if (putt) {
    const int x = ball_x + static_cast<int>(kk * 8);
    c.put(x < bx + kInsetW - 2 ? x : bx + kInsetW - 2, fy, kCamBall);
  } else {
    const float x = ball_x + kk * 30, y = fy - kk * 26;
    if (x < bx + kInsetW - 1 && y > by) c.put(cam_round(x), cam_round(y), kCamBall);
  }
}

// ------------------------------------------------------------ the result

inline uint32_t cam_result_colour(int strokes, int par) {
  if (strokes == 1 || strokes - par <= -2) return kCamGold;
  if (strokes - par == -1) return kCamRed;
  if (strokes == par) return kCamWhite;
  return kCamBlue;
}

// The result band along the bottom of a 128 wide panel: 14 rows of black
// for the page's result word and total, under a line of the result's colour
// at half strength.
constexpr int kCamBandH = 14;

inline void draw_result_band(CamCanvas &c, int strokes, int par) {
  const int y = c.h - kCamBandH;
  cam_rect(c, 0, y, c.w - 1, c.h - 1, 0);
  cam_line(c, 0, y, c.w - 1, y, cam_scale(cam_result_colour(strokes, par), 0.5f));
}

// ------------------------------------------------------------- a frame

// A ball: 2 px wide with a highlight on a 128 wide panel, 1 px on 64, each
// with a shadow below it.
inline void draw_cam_ball(CamCanvas &c, float fx, float fy, bool wide) {
  const int x = cam_round(fx), y = cam_round(fy);
  if (wide) {
    c.put(x, y + 1, kCamBallShadow);
    c.put(x + 1, y + 1, kCamBallShadow);
    c.put(x, y, kCamBall);
    c.put(x + 1, y, kCamBall);
    c.put(x, y - 1, kCamBallTop);
  } else {
    c.put(x, y + 1, kCamBallShadow);
    c.put(x, y, kCamBall);
  }
}

// The close-up of the green for one frame: its background, the cup, the
// flag (out until the putt that drops is on its way), the ball, the drop
// ring and the putting inset.
inline void draw_cam_green(CamCanvas &c, const CamScene &s, const uint16_t *green_bg, const CamPhase &p, const CamBall &b,
                           float t, uint32_t shirt) {
  const CamArea &a = s.area;
  if (green_bg) {
    for (int y = 0; y < a.h; y++)
      for (int x = 0; x < a.w; x++) c.put565(a.x + x, a.y + y, green_bg[y * a.w + x]);
  } else {
    CamCanvas sub{c.px ? c.px + a.y * (c.stride ? c.stride : c.w) + a.x : nullptr, a.w, a.h, c.stride ? c.stride : c.w};
    paint_green(sub, s.hole, a);
  }
  const CamPx cup = cam_green_px(a, s.hole, s.hole.cup);
  const int ux = cam_round(cup.x), uy = cam_round(cup.y);
  const float r = cam_cup_radius(a);
  for (int y = uy - 4; y <= uy + 4; y++)
    for (int x = ux - 4; x <= ux + 4; x++) {
      const float d2 = static_cast<float>((x - ux) * (x - ux) + (y - uy) * (y - uy));
      if (d2 <= r * r) c.put(x, y, kCamCup);
      else if (d2 <= (r + 1) * (r + 1)) c.put(x, y, kCamCupRim);
    }
  const bool pin_out = !(p.kind == CamSeg::CURL || p.kind == CamSeg::DROP || p.kind == CamSeg::RESULT ||
                         (p.kind == CamSeg::PUTT && p.k > 0.4f));
  if (pin_out) draw_cam_flag(c, ux, uy - 1, a.h > 40 ? 14 : 10, static_cast<int>(t * 6));
  if (p.kind == CamSeg::DROP) {
    if (p.k < 0.3f) c.put(ux, uy, kCamDropGrey);
    cam_circle(c, ux, uy, cam_round(2 + p.k * 8), cam_scale(kCamWhite, 1 - p.k));
  } else if (b.visible) {
    draw_cam_ball(c, b.x, b.y, a.w >= 100);
  }
  if (p.kind == CamSeg::STROKE) draw_inset(c, a, {b.x, b.y}, cup, p.k, true, shirt);
}

// One frame of the hole cam at t seconds into `s`. `hole_bg` is the area's
// hole from paint_hole; `green_bg` the close-up from paint_green, or
// nullptr to paint it this frame. `shirt` is the golfer's colour. The header
// (and on one panel the footer) is left black for the page's text, and on a
// 128 wide panel the result band goes on at the end.
inline void draw_holecam(CamCanvas &c, const CamScene &s, const uint16_t *hole_bg, const uint16_t *green_bg, float t,
                         uint32_t shirt) {
  const CamArea &a = s.area;
  const CamPhase p = cam_phase(s.tl, t);
  const CamBall b = cam_ball(s.hole, s.plan, s.tl, a, t);
  if (p.view == CamView::ZOOM) {
    // A quick zoom from the whole hole into the green, out of the hole's picture.
    const CamPx g = cam_hole_px(a, {s.hole.green.cu, s.hole.green.cv});
    const float z = 1 + cam_ease(p.k) * 5;
    const float cw = a.w / z, ch = a.h / z;
    float l = g.x - a.x - cw / 2, tp = g.y - a.y - ch / 2;
    l = shot_detail::clampf(l, 0.0f, a.w - cw);
    tp = shot_detail::clampf(tp, 0.0f, a.h - ch);
    for (int y = 0; y < a.h; y++)
      for (int x = 0; x < a.w; x++) {
        int sx = static_cast<int>(l + (x + 0.5f) * cw / a.w), sy = static_cast<int>(tp + (y + 0.5f) * ch / a.h);
        sx = sx < a.w ? sx : a.w - 1;
        sy = sy < a.h ? sy : a.h - 1;
        c.put565(a.x + x, a.y + y, hole_bg ? hole_bg[sy * a.w + sx] : 0);
      }
  } else if (p.view == CamView::GREEN) {
    draw_cam_green(c, s, green_bg, p, b, t, shirt);
  } else {
    for (int y = 0; y < a.h; y++)
      for (int x = 0; x < a.w; x++) c.put565(a.x + x, a.y + y, hole_bg ? hole_bg[y * a.w + x] : 0);
    const CamPx cup = cam_hole_px(a, s.hole.cup);
    const int cx = cam_round(cup.x), cy = cam_round(cup.y);
    draw_cam_flag(c, cx, cy, a.h < 40 ? 6 : 8, static_cast<int>(t * 6));
    c.put(cx, cy, kCamCup);
    if (p.kind == CamSeg::FLIGHT && p.shot >= 0) {
      const Shot &sh = s.plan.shots[p.shot];
      const float peak = cam_flight_peak(a, sh);
      for (int j = 1; j <= 6; j++) {
        const float kk = p.k - j * 0.035f;
        if (kk <= 0) break;
        const CamPx q = cam_hole_px(a, {shot_detail::lerpf(sh.from.u, sh.to.u, kk), shot_detail::lerpf(sh.from.v, sh.to.v, kk)});
        c.put(cam_round(q.x), cam_round(q.y - 4 * peak * kk * (1 - kk)), kCamTrail[j - 1]);
      }
      c.put(cam_round(b.gx), cam_round(b.gy), kCamFlightShadow);
    }
    if (p.kind == CamSeg::DROP) {
      cam_circle(c, cx, cy, cam_round(1 + p.k * 4), cam_scale(kCamWhite, 1 - p.k));
    } else if (b.visible) {
      const int bx = cam_round(b.x), by = cam_round(b.y);
      if (p.kind == CamSeg::SWING || p.kind == CamSeg::INTRO) {
        // The golfer from above: a head and a shirt beside the ball.
        c.put(bx - 1, cam_round(b.gy) - 1, kCamSkin);
        c.put(bx - 1, cam_round(b.gy), shirt);
      }
      if (b.height > 7)
        cam_rect(c, bx, by, bx + 1, by + 1, kCamBall);
      else
        c.put(bx, by, kCamBall);
    }
    if (p.kind == CamSeg::SWING) draw_inset(c, a, {b.x, b.y}, cup, p.k, false, shirt);
  }
  // Black rows for the page's text.
  cam_rect(c, 0, 0, c.w - 1, a.y - 1, 0);
  if (a.y + a.h < c.h) cam_rect(c, 0, a.y + a.h, c.w - 1, c.h - 1, 0);
  if (p.kind == CamSeg::RESULT && c.w >= 128) draw_result_band(c, s.strokes, s.hole.par);
}

}  // namespace golf
