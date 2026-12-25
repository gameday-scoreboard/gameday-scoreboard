// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A racing board's page during a race: three scenes taking turns, 15 s each.
//
// - The field: the camera drops back a car at a time from the leader, then
//   to the followed driver. Before the green the cars stand on the grid.
// - The speedway: a scoring pylon and the track from above, the field going
//   round it.
// - One car: the leader, the next three and the followed driver, one at a
//   time, across the panel. Once the race is over, the winner.
//
// What is real: the order, each car's number, colors and driver, the places
// won since the start and the lap. ESPN has nothing about where a car is on
// the track, so its spot there, and its speed, are for show. The order can be
// 25 minutes old, so every scene says which lap it is from, and in turn with
// the race's name how old it is, once a new lap has come while the panel read
// (board_since).
//
// With no race on, and on the grid and once it is over in turn with the
// scenes, the page is the board (racing_board.h).
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "racing_board.h"

#if RACING_BOARDS()

#include "nascar_tracks.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr uint32_t kShowSceneMs = kBoardSceneMs;
constexpr uint8_t kShowPainted = 16;  // cars kept in their colors, more than any scene has on the screen
constexpr int kShowRows = 4;          // rows of the speedway painted in a frame that shows it
constexpr int kShowGround = 128 * 64;  // the most pixels the speedway takes
constexpr uint8_t kShowPts = 64;
constexpr float kShowTilt = 0.74f;  // how much the track is seen from the side; 1 is from straight above

enum class ShowScene : uint8_t { FIELD, SPEEDWAY, CAR };

// The speedway as drawn: the outline in units of half its length, x to the
// right and y away, seen from above the grandstand.
struct ShowTrack {
  const void *src;
  bool road;
  int x0, y0, w, h;
  int row;    // rows of `ground` painted so far
  uint8_t n;  // points, the first again at the end
  float x[kShowPts + 1], y[kShowPts + 1], cum[kShowPts + 1];
  float cx, cy, sc, tilt;
  uint16_t ground[kShowGround];
};

// What the scenes keep between frames; big, so it lives in PSRAM. All zero to
// start with, ShowState(): with no values of its own that is one memset.
struct ShowState {
  PaintedCar car[kShowPainted];
  uint32_t used[kShowPainted], uses;  // when each was last drawn, counted in cars
  ShowTrack track;
};

namespace detail {

// ---- Small things ----------------------------------------------------------

inline uint32_t show_hash(uint32_t v) {
  v = (v ^ 0x5bd1e995u) * 2654435761u;
  v ^= v >> 15;
  v *= 2246822519u;
  return v ^ v >> 13;
}

inline float show_ease(float t) { return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t); }

inline void show_shade(F1Frame &f, int x0, int y0, int x1, int y1, int k) {
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      f1_mix(f, x, y, 0x000000, k);
}

inline const PaintedCar &show_painted(ShowState &s, const BoardIn &b, const F1Car &c) {
  // In its colors already, else in the place of the one not drawn for longest
  const CarPaint paint = board_paint(b, c);
  const uint32_t key = car_paint_key(paint);
  int at = 0;
  for (int i = 0; i < kShowPainted; i++) {
    if (s.car[i].key == key) {
      at = i;
      break;
    }
    if (s.used[i] < s.used[at])
      at = i;
  }
  s.used[at] = ++s.uses;
  car_paint_table(s.car[at], *b.series->art, paint);
  return s.car[at];
}

// "UP 4" and "DOWN 12", the places won or lost since the start; "" for none.
inline uint32_t show_moved(char *out, size_t n, const F1Race &r, int i) {
  const int d = (int) r.car[i].grid - (i + 1);
  out[0] = '\0';
  if (r.car[i].grid != 0 && d != 0)
    snprintf(out, n, "%s %d", d > 0 ? "UP" : "DOWN", d > 0 ? d : -d);
  return d > 0 ? kF1Green : 0xFF4040;
}

// ---- The stands ------------------------------------------------------------

// A dark crowd scrolling by, brighter toward the track by from/16 to to/16,
// with a camera flash here and there.
inline void show_stands(F1Frame &f, int y0, int y1, int shift, uint32_t ms, int from, int to) {
  static constexpr uint32_t kTint[4] = {0x3C486E, 0x4A4048, 0x2E3A62, 0x443E5A};
  for (int x = 0; x < f.w; x++) {
    const uint32_t sx = (uint32_t) (x + shift);
    const uint32_t tint = kTint[show_hash(sx >> 4) & 3];
    for (int y = y0; y < y1; y++) {
      const uint32_t v = (show_hash((sx >> 2) * 64 + y) & 7) + (show_hash(((sx + 2) >> 2) * 64 + y + 32) & 7);
      // Every third row is the aisle between two of seats
      const uint32_t k = (uint32_t) (from + (to - from) * (y - y0) / (y1 - y0)) * ((y - y0) % 3 == 0 ? 7 : 16);
      const uint32_t c = 0x13172C + f1_dim(tint, v * 18);
      f1_px(f, x, y, f1_dim(c, k));
    }
  }
  // A flash pops for a sixth of a second, each at its own time
  for (int x = -6; x < f.w; x++) {
    const uint32_t sx = (uint32_t) (x + shift);
    if (sx % 6 != 0)
      continue;
    const uint32_t h = show_hash(sx + 7919);
    if ((ms + h % 9000) % 9000 < 160)
      f1_px(f, x + (int) (h >> 16) % 6, y0 + 2 + (int) (h >> 20) % (y1 - y0 - 3), kF1White);
  }
}

// The light towers over the stands, one every 64 pixels.
inline void show_towers(F1Frame &f, int y, int shift) {
  for (int cx = 32 - shift % 64; cx < f.w + 8; cx += 64) {
    for (int dy = 3; dy < 9; dy++)
      f1_mix(f, cx, y + dy, 0x808890, 4);
    for (int dy = -2; dy <= 5; dy++)
      for (int dx = -7; dx <= 7; dx++) {
        const int ax = dx < 0 ? -dx : dx, ay = dy < 1 ? 1 - dy : dy - 1;
        if (ax <= 4 && dy >= 0 && dy < 3)
          f1_px(f, cx + dx, y + dy, (dx + dy) % 2 == 0 ? 0xF3E9C8 : 0xB2AA93);
        else if (8 - ax - 2 * ay > 0)
          f1_mix(f, cx + dx, y + dy, 0xFFF4D2, (8 - ax - 2 * ay) / 2);
      }
  }
}

// ---- The bar under a scene -------------------------------------------------

// The car's place in a box, its driver and the places won.
inline void show_bar(F1Frame &f, const F1PageIn &in, int i, int y) {
  const F1Car &c = in.race->car[i];
  const uint32_t ink = i == in.follow ? kF1Yellow : kF1White;
  char t[12], name[kRacerMax];
  snprintf(t, sizeof(t), "%d", i + 1);
  if (f.w < 128) {
    const int n = f1_text_w(t, F1Font::F8);
    f1_rect(f, 0, y, n + 1, y + 8, ink);
    f1_text(f, 1, y + 1, t, 0x000000);
    board_fit(name, sizeof(name), c.code, (f.w - n - 4) / 5, in.now_ms);
    f1_text(f, n + 4, y + 1, name, ink);
    return;
  }
  const int n = f1_text_w(t, F1Font::F12);
  f1_rect(f, 0, y, n + 3, y + 11, ink);
  f1_text(f, 2, y, t, 0x000000, F1Font::F12);
  char moved[12];
  const uint32_t rgb = show_moved(moved, sizeof(moved), *in.race, i);
  const int room = f.w - n - 8 - f1_text_w(moved, F1Font::F8) - 4;
  board_fit(name, sizeof(name), c.code, room / 6, in.now_ms);
  f1_text(f, n + 8, y, name, ink, F1Font::F12);
  f1_text(f, f.w, y + 2, moved, rgb, F1Font::F8, F1Align::RIGHT);
}

// ---- The field drives by ---------------------------------------------------

constexpr int kFieldStops = 10;
constexpr uint32_t kFieldHoldMs = 1050, kFieldGoMs = kShowSceneMs / kFieldStops - kFieldHoldMs;

// The line of cars the camera goes down: the first eleven, then the followed
// car with two either side when it is further back. Slot s's car, -1 for none.
inline int field_car(const F1PageIn &in, int s) {
  const bool apart = in.follow > 12;
  const int i = apart && s > 10 ? in.follow + s - 13 : s;
  return s >= 0 && i < in.race->n && (!apart || s <= 15) ? i : -1;
}

// The slot the camera's nth stop is at: nine from the front, then the
// followed car, or the tenth.
inline int field_stop(const F1PageIn &in, int n) {
  n = n < kFieldStops ? n : kFieldStops - 1;
  if (n == kFieldStops - 1 && in.follow >= kFieldStops)
    return in.follow > 12 ? 13 : in.follow;
  return n < in.race->n ? n : in.race->n - 1;
}

inline void show_field(F1Frame &f, const F1PageIn &in, const BoardIn &b, ShowState &st, uint32_t ms) {
  const bool narrow = f.w < 128, rolling = in.race->state != F1State::PRE;
  const int h = 64, wall = 23, road = 27, end = narrow ? h - 9 : h - 13;
  const uint32_t t = rolling ? ms : 0;
  const int shift = (int) (t * 96 / 1000);
  // Where the camera is
  const int k = (int) (ms / (kFieldHoldMs + kFieldGoMs));
  const uint32_t in_stop = ms % (kFieldHoldMs + kFieldGoMs);
  const float go = in_stop > kFieldHoldMs ? (float) (in_stop - kFieldHoldMs) / kFieldGoMs : 0;
  const CarArt &art = *b.series->art;
  const CarSprite &near = narrow ? *art.side64 : *art.near, &far = narrow ? *art.side64 : *art.far;
  const int gap = narrow ? 45 : 54;
  const int from = field_stop(in, k), to = field_stop(in, k + 1);
  const float cam = (from + (to - from) * show_ease(go)) * gap;
  const int pan = rolling ? shift : -(int) cam;

  show_stands(f, 9, wall, rolling ? shift * 45 / 100 : pan * 45 / 100 + 4096, in.now_ms, 13, 17);
  show_towers(f, 9, rolling ? (int) (t * 21 / 1000) : (pan * 21 / 96 + 4096) % 64);
  const int s0 = pan + 36 * 1024;  // never below 0
  for (int x = 0; x < f.w; x++) {
    const bool red = (x + s0) / 18 % 2 != 0, dash = (x + s0) % 36 < 15;
    f1_px(f, x, wall, 0xC8C8C8);
    for (int y = wall + 1; y < road; y++)
      f1_px(f, x, y, red && y < road - 1 ? 0x900F13 : 0x909498);
    for (int y = road; y < end; y++) {
      const uint32_t v = 88 + 24 * (y - road) / (end - road);  // light enough for a black car to show
      f1_px(f, x, y, dash && y == road + 9 ? 0xA3A3A3 : v << 16 | (v + 2) << 8 | (v + 8));
    }
  }
  // The far lane first, then the near one over it
  for (int lane = 0; lane < 2; lane++)
    for (int s = from - 5; s <= from + 5 || s <= to + 5; s++) {
      const int i = field_car(in, s);
      if (i < 0 || (s & 1) == lane)
        continue;
      const CarSprite &a = lane == 0 ? far : near;
      const float sway = rolling ? 1.6f * f1_wave(ms * 0.0014f + s * 1.7f) : 0;
      const int x = (int) std::lround(f.w / 2 - (s * gap - cam) + sway) - a.w / 2;
      const int bump = rolling && (ms / 90 + s * 3) % 9 == 0;
      const F1Car &c = in.race->car[i];
      if (x > -a.w && x < f.w)
        car_draw(f, a, x, end - (lane == 0 ? 9 : 0) - a.h + bump, show_painted(st, b, c), c.num);
    }
  f1_rect(f, 0, end, f.w - 1, h - 1, 0x000000);
  const int slot = field_stop(in, go > 0.5f ? k + 1 : k), i = field_car(in, slot);
  show_bar(f, in, i >= 0 ? i : 0, narrow ? h - 9 : h - 12);
}

// ---- One car ---------------------------------------------------------------

constexpr uint32_t kCarStopMs = kShowSceneMs / 5;

inline void show_car(F1Frame &f, const F1PageIn &in, const BoardIn &b, ShowState &st, uint32_t ms) {
  const F1Race &r = *in.race;
  const bool narrow = f.w < 128, over = r.state == F1State::POST;
  const int h = 64, wall = 26, end = narrow ? h - 9 : h;
  const int shift = (int) (ms * 110 / 1000);
  show_stands(f, 9, wall, shift * 77 / 100, in.now_ms, 7, 14);
  show_towers(f, 10, shift * 38 / 100);
  for (int y = wall; y < end; y++)
    for (int x = 0; x < f.w; x++) {
      const uint32_t v = 80 + 34 * (y - wall) / (h - wall);
      f1_px(f, x, y, y < wall + 3 ? 0x92959A : v << 16 | (v + 2) << 8 | (v + 8));
    }
  // Lane marks rush at the camera
  for (int k = 0; k < 3 + f.w / 128; k++)
    for (int y = wall + 3; y < end; y++) {
      const float z = (float) (y - wall - 1) / (h - wall);
      const float d = 8 / z + ms * 0.026f + k * 3;
      if (d - 9 * std::floor(d / 9) >= 4.2f)
        continue;
      const int x = (int) (f.w - 10 - z * 150 + k * 95 * (z + 0.15f));
      for (int dx = 0; dx < (int) (1 + 2.2f * z); dx++)
        f1_mix(f, x + dx, y, 0xE0E0E0, (int) (3 + 9 * z));
    }
  // Whose turn: the first four and the followed car, or the fifth; the
  // winner alone once it's over
  const int k = over ? 0 : (int) (ms / kCarStopMs) % 5;
  int i = k == 4 && in.follow > 4 ? in.follow : k;
  i = i < r.n ? i : r.n - 1;
  const uint32_t t = over ? ms : ms % kCarStopMs;
  const CarSprite &a = narrow ? *b.series->art->hero64 : *b.series->art->hero;
  const float slide = f.w + 22;
  float x = f.w - a.w + (narrow ? 1 : 3) + 0.8f * f1_wave(ms * 0.005f);
  if (t < 500)
    x -= (1 - show_ease(t / 500.0f)) * slide;
  if (!over && t > kCarStopMs - 400)
    x += show_ease((t - (kCarStopMs - 400)) / 400.0f) * slide;
  car_draw(f, a, (int) std::lround(x), end - (narrow ? 0 : 2) - a.h + ((ms / 83) % 7 == 0),
           show_painted(st, b, r.car[i]), r.car[i].num);
  if (narrow) {
    f1_rect(f, 0, end, f.w - 1, h - 1, 0x000000);
    show_bar(f, in, i, end);
    return;
  }
  if (t < 350 || (!over && t > kCarStopMs - 250))
    return;
  const uint32_t ink = i == in.follow ? kF1Yellow : kF1White;
  char p[8], name[kRacerMax], moved[12];
  snprintf(p, sizeof(p), over ? "WIN" : "P%d", i + 1);
  const uint32_t rgb = show_moved(moved, sizeof(moved), r, i);
  if (f.w >= 192) {
    // Room beside the car
    board_fit(name, sizeof(name), r.car[i].code, (f.w - a.w) / 8, in.now_ms);
    const int w = f1_text_w(name, F1Font::F16) + 4;
    show_shade(f, 0, 9, w > 52 ? w : 52, 63, 11);
    f1_text(f, 2, 8, p, ink, F1Font::F32);
    f1_text(f, 2, 40, name, ink, F1Font::F16);
    f1_text(f, 2, 56, moved, rgb);
    return;
  }
  const int nx = 1 + f1_text_w(p, F1Font::F16) + 4;
  board_fit(name, sizeof(name), r.car[i].code, (f.w - nx) / 6, in.now_ms);
  show_shade(f, 0, 9, nx + f1_text_w(name, F1Font::F12), 25, 11);
  f1_text(f, 1, 10, p, ink, F1Font::F16);
  f1_text(f, nx, 12, name, ink, F1Font::F12);
  if (moved[0] != '\0') {
    show_shade(f, 0, h - 10, f1_text_w(moved, F1Font::F8) + 1, h - 1, 11);
    f1_text(f, 1, h - 9, moved, rgb);
  }
}

// ---- The speedway ----------------------------------------------------------

// A point on the track plane to the panel: what is further away is smaller
// and closer together.
inline void track_at(const ShowTrack &t, float x, float y, float &px, float &py) {
  const float q = 1 / (1 + 0.20f * (y + 0.3f));
  px = t.cx + x * t.sc * q;
  py = t.cy - y * t.sc * t.tilt * q;
}

constexpr float kOvalHalf = 0.080f, kRoadHalf = 0.042f;  // half the racing surface's width

// The outline fitted to a box on the panel, its picture to be painted.
inline void track_fit(ShowTrack &t, const F1Outline &o, bool road, int x0, int y0, int w, int h) {
  if (t.src == (const void *) o.pt && t.x0 == x0 && t.y0 == y0 && t.w == w && t.h == h)
    return;
  t.src = o.pt;
  t.road = road;
  t.x0 = x0;
  t.y0 = y0;
  t.w = w;
  t.h = w * h <= kShowGround ? h : kShowGround / w;
  t.row = 0;
  t.n = 0;
  const uint8_t n = o.n > kShowPts ? kShowPts : o.n;
  if (o.pt == nullptr || n < 3)
    return;
  int lx = 255, hx = 0, ly = 255, hy = 0;
  for (uint8_t i = 0; i < n; i++) {
    lx = o.pt[i][0] < lx ? o.pt[i][0] : lx;
    hx = o.pt[i][0] > hx ? o.pt[i][0] : hx;
    ly = o.pt[i][1] < ly ? o.pt[i][1] : ly;
    hy = o.pt[i][1] > hy ? o.pt[i][1] : hy;
  }
  const float half = (hx - lx > hy - ly ? hx - lx : hy - ly) / 2.0f;
  for (uint8_t i = 0; i <= n; i++) {
    const uint8_t k = i == n ? 0 : i;
    t.x[i] = (o.pt[k][0] - (lx + hx) / 2.0f) / half;
    t.y[i] = ((ly + hy) / 2.0f - o.pt[k][1]) / half;
    t.cum[i] = i == 0 ? 0 : t.cum[i - 1] + std::hypot(t.x[i] - t.x[i - 1], t.y[i] - t.y[i - 1]);
  }
  t.n = n + 1;
  // Its box at one pixel a unit, then as big as fits with the wall round it
  t.cx = t.cy = 0;
  t.sc = 1;
  t.tilt = kShowTilt;
  float ax = 9, bx = -9, ay = 9, by = -9;
  for (uint8_t i = 0; i < n; i++) {
    float px, py;
    track_at(t, t.x[i], t.y[i], px, py);
    ax = px < ax ? px : ax;
    bx = px > bx ? px : bx;
    ay = py < ay ? py : ay;
    by = py > by ? py : by;
  }
  const float edge = (road ? kRoadHalf : kOvalHalf) + 0.06f;
  const float sx = (w - 1) / (bx - ax + 2 * edge);
  const float sy = (t.h - 1) / (by - ay + 2 * edge * 0.8f);
  if (sy > sx) {
    // Room above and below: seen from higher up
    const float up = sy / sx < 1.35f ? sy / sx : 1.35f;
    t.tilt *= up;
    ay *= up;
    by *= up;
  }
  t.sc = sx < sy ? sx : sy;
  t.cx = x0 + (w - 1) / 2.0f - (ax + bx) / 2 * t.sc;
  t.cy = y0 + (t.h - 1) / 2.0f - (ay + by) / 2 * t.sc;
}

// The next rows of the picture. A row measures each pixel to the whole
// outline, so they are painted a few a frame while another scene plays.
inline void track_paint(ShowTrack &t, int rows) {
  const float half = t.road ? kRoadHalf : kOvalHalf;
  auto over = [](float v[3], uint32_t rgb, float k) __attribute__((noinline)) {
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    for (int c = 0; c < 3; c++)
      v[c] += ((float) (rgb >> (16 - 8 * c) & 0xFF) - v[c]) * k;
  };
  for (; rows > 0 && t.row < t.h && t.n > 0; rows--, t.row++) {
    const float v = (t.cy - (t.y0 + t.row)) / (t.sc * t.tilt);
    const float y = v * 1.06f / (1 - 0.2f * v), q = 1 / (1 + 0.20f * (y + 0.3f));
    const float soft = 1 / (t.sc * q * 0.85f);  // a pixel, in track units
    for (int col = 0; col < t.w; col++) {
      const float x = (t.x0 + col - t.cx) / (t.sc * q);
      float best = 99;
      bool in = false;
      for (uint8_t i = 1; i < t.n; i++) {
        const float ax = t.x[i - 1], ay = t.y[i - 1], dx = t.x[i] - ax, dy = t.y[i] - ay;
        const float l = dx * dx + dy * dy;
        float u = l > 0 ? ((x - ax) * dx + (y - ay) * dy) / l : 0;
        u = u < 0 ? 0 : u > 1 ? 1 : u;
        const float ex = x - ax - u * dx, ey = y - ay - u * dy, d = ex * ex + ey * ey;
        best = d < best ? d : best;
        if ((ay > y) != (t.y[i] > y) && x < ax + (y - ay) * dx / dy)
          in = !in;
      }
      const float d = std::sqrt(best);
      auto within = [&](float r) { return (r - d) / soft + 0.5f; };
      float c[3] = {0, 0, 0};
      over(c, in ? 0x146024 : t.road ? 0x0C3416 : 0x12161F, 1);
      if (in)
        over(c, 0x1C7830, (d - half * 2.2f) * 8);
      if (!t.road) {
        if (!in) {
          over(c, 0x2A303E, within(half + 0.11f));
          over(c, 0xC4C8D0, within(half + 0.035f));
        } else {
          over(c, 0xB8B8B8, within(half + 0.022f) * 0.8f);
        }
      } else {
        over(c, 0x8A8A8A, within(half + 0.012f) * 0.7f);
      }
      // The groove is darker low on the track
      over(c, in ? 0x3C3F47 : 0x565A64, within(half));
      t.ground[t.row * t.w + col] =
          f1_565((uint32_t) c[0] << 16 | (uint32_t) c[1] << 8 | (uint32_t) c[2]);
    }
  }
}

// A lap fraction's spot, `side` of the way from the middle of the track to
// its left edge.
inline void track_spot(const ShowTrack &t, float u, float side, float &px, float &py) {
  u = (u - std::floor(u)) * t.cum[t.n - 1];
  uint8_t i = 1;
  while (i < t.n - 1 && t.cum[i] < u)
    i++;
  const float dx = t.x[i] - t.x[i - 1], dy = t.y[i] - t.y[i - 1], l = t.cum[i] - t.cum[i - 1];
  const float k = l > 0 ? (u - t.cum[i - 1]) / l : 0, off = l > 0 ? side * (t.road ? kRoadHalf : kOvalHalf) / l : 0;
  track_at(t, t.x[i - 1] + dx * k - dy * off, t.y[i - 1] + dy * k + dx * off, px, py);
}

inline void track_field(F1Frame &f, const ShowTrack &t, const F1PageIn &in, const BoardIn &b, uint32_t ms) {
  if (t.n == 0)
    return;
  float px, py;
  // The start and finish line
  for (int q = 0; q < 5; q++) {
    track_spot(t, 0, -0.8f + 0.4f * q, px, py);
    f1_px(f, (int) std::lround(px), (int) std::lround(py), q % 2 == 0 ? kF1White : 0x101010);
  }
  if (!t.road)
    for (int k = 0; k < 9; k++) {  // light towers round the outside
      track_spot(t, k / 9.0f + 0.03f, -2.3f, px, py);
      const int x = (int) px, y = (int) py;
      if (x <= t.x0 || y <= t.y0 || x >= t.x0 + t.w - 1 || y >= t.y0 + t.h - 1)
        continue;
      f1_px(f, x, y, 0xFFF4CD);
      f1_mix(f, x - 1, y, 0xFFF4CD, 11);
      f1_mix(f, x + 1, y, 0xFFF4CD, 11);
      f1_mix(f, x, y + 1, 0xFFF4CD, 6);
    }
  // The first ten and the followed car, a second's gap where they aren't
  // next to each other. Each car's tail first, so none covers a car.
  constexpr int kDots = 11, kTail = 5;
  const F1Race &r = *in.race;
  for (int tail = kTail; tail >= 0; tail--)
    for (int k = kDots - 1; k >= 0; k--) {
      if (k == kDots - 1 && in.follow < kDots - 1)
        continue;
      const int i = k == kDots - 1 ? in.follow : k;
      if (i >= r.n)
        continue;
      const float u = 0.25f + ms / 9000.0f - (k + (i != k ? 1.5f : 0)) * 0.034f - tail * 0.007f;
      track_spot(t, u, k % 2 == 0 ? -0.35f : 0.35f, px, py);
      const int x = (int) std::lround(px), y = (int) std::lround(py);
      const uint32_t rgb = car_dot_rgb(board_paint(b, r.car[i]));
      if (tail > 0) {
        f1_mix(f, x, y, rgb, 11 - 2 * tail);
        continue;
      }
      if (i == in.follow)
        f1_rect(f, x - 2, y - 2, x + 2, y + 2, kF1Yellow);
      f1_rect(f, x - 1, y - 1, x + 1, y + 1, rgb);
    }
}

inline void show_speedway(F1Frame &f, const F1PageIn &in, const BoardIn &b, ShowState &st, uint32_t ms) {
  const ShowTrack &t = st.track;
  if (f.px != nullptr)
    for (int y = 0; y < t.row; y++)
      memcpy(f.px + (t.y0 + y) * (f.stride > 0 ? f.stride : f.w) + t.x0, t.ground + y * t.w, sizeof(uint16_t) * t.w);
  track_field(f, t, in, b, ms);
  const F1Race &r = *in.race;
  char lap[12], age[16];
  board_lap_text(lap, age, in, b);
  if (f.w < 128) {
    // The first five and the followed car under it, one at a time
    const int k = (int) (ms / 2500) % 6, i = board_row_car(in, k, 6);
    show_bar(f, in, i < r.n ? i : 0, 55);
    board_header(f, b.race, lap, age, in.now_ms);
    return;
  }
  if (f.h >= 128) {
    board_header(f, b.race, lap, age, in.now_ms);
    return;
  }
  // The scoring pylon at the left, its lap on top; names with the room
  const int cols = f.w >= 192 ? 2 : 1, wide = f.w >= 256 ? 78 : 27, pitch = f.w >= 256 ? 80 : 29;
  for (int k = 0; k < cols * 6 && k < r.n; k++) {
    const int x = k / 6 * pitch;
    board_row(f, in, b, board_row_car(in, k, cols * 6), x, x + wide - 1, 10 + k % 6 * 9);
  }
  const int edge = cols * pitch - 1;
  for (int y = 0; y < f.h; y++) {
    f1_px(f, edge, y, 0x787C84);
    f1_px(f, edge + 1, y, 0x282A30);
  }
  char top[16];
  if (cols == 1)
    snprintf(top, sizeof(top), r.lap == 0 ? "GRID" : r.lap > 99 ? "L%u" : "LAP%u", (unsigned) r.lap);
  f1_text(f, cols == 1 ? 1 : 0, 0, cols == 1 ? top : lap, kF1Grey);
  const bool say_age = age[0] != '\0' && in.now_ms / kBoardTurnMs % 2 == 1;
  char title[26];
  snprintf(title, sizeof(title), "%.*s", (f.w - edge - 3) / 5, say_age ? age : b.race);
  f1_text(f, edge + 3, 0, title, say_age ? kF1Grey : kF1White);
  const int i = in.follow >= 0 ? in.follow : 0;
  char moved[12], name[kRacerMax];
  const uint32_t rgb = show_moved(moved, sizeof(moved), r, i);
  board_fit(name, sizeof(name), r.car[i].code, (f.w - edge - 3 - f1_text_w(moved, F1Font::F8)) / 5 - 1, in.now_ms);
  f1_text(f, edge + 3, f.h - 8, name, i == in.follow ? kF1Yellow : kF1White);
  f1_text(f, f.w, f.h - 8, moved, rgb, F1Font::F8, F1Align::RIGHT);
}

// Where the speedway goes on a screen this size.
inline void show_track_fit(const F1Frame &f, ShowTrack &t, const BoardIn &b) {
  const int x0 = f.w >= 256 ? 162 : f.w >= 192 ? 60 : f.h >= 128 || f.w < 128 ? 0 : 31;
  bool road;
  const F1Outline o = nascar_track(b.race, road);
  track_fit(t, o, road, x0, 9, f.w - x0, f.h >= 128 ? 55 : f.w < 128 ? 45 : 46);
}

// One of the scenes, `ms` into it.
inline void show_draw(F1Frame &f, const F1PageIn &in, const BoardIn &b, ShowState &st, ShowScene scene, uint32_t ms) {
  // The last scene is still there, and the speedway doesn't cover all of it
  for (int y = 0; f.px != nullptr && y < f.h; y++)
    memset(f.px + y * (f.stride > 0 ? f.stride : f.w), 0, sizeof(uint16_t) * f.w);
  show_track_fit(f, st.track, b);
  track_paint(st.track, scene == ShowScene::SPEEDWAY ? kShowRows : 2);
  if (scene == ShowScene::SPEEDWAY) {
    show_speedway(f, in, b, st, ms);
  } else {
    if (scene == ShowScene::FIELD)
      show_field(f, in, b, st, ms);
    else
      show_car(f, in, b, st, ms);
    char lap[12], age[16];
    board_lap_text(lap, age, in, b);
    board_header(f, b.race, lap, age, in.now_ms);
  }
  // Four modules in a square have room for the order too
  if (f.h >= 128)
    for (int k = 0; k < 6 && k < in.race->n; k++)
      board_row(f, in, b, board_row_car(in, k, 6), 0, f.w - 1, 68 + k * 10);
}

}  // namespace detail

// Which scene, and how far into it, with the page's turns run for up_ms.
inline ShowScene show_scene(uint32_t up_ms, uint32_t &ms) {
  ms = up_ms % kShowSceneMs;
  return (ShowScene) (up_ms / kShowSceneMs % 3);
}

// Draws one frame at any size, with the page's turns run for up_ms
// (BoardClock). The messages and the next race are drawn as F1's page draws
// them.
inline F1Screen board_page_draw(F1Frame &f, F1PageIn in, const BoardIn &b, uint32_t follow, F1PageState &ps,
                                ShowState &st, uint32_t up_ms) {
  const bool live = in.live && in.race != nullptr && in.race->n > 0;
  const F1State state = live ? in.race->state : F1State::PRE;
  const bool points = b.points != nullptr && b.points->n > 0;
  BoardView v = board_view(live, state, points, in.next_title[0] != '\0', up_ms);
  if (in.msg_title[0] != '\0' || v == BoardView::NEXT) {
    in.live = false;
    return f1_page_draw(f, in, ps);
  }
  f.nt = 0;
  if (v == BoardView::SCENE) {
    uint32_t ms, len;
    board_turn_at(true, state, up_ms, ms, len);
    ShowScene scene = state == F1State::PRE ? ShowScene::FIELD : ShowScene::CAR;
    if (state == F1State::IN)
      scene = show_scene(up_ms, ms);
    detail::show_draw(f, in, b, st, scene, ms);
    return F1Screen::SCENE;
  }
  if (f.px != nullptr)
    memset(f.px, 0, sizeof(uint16_t) * (f.stride > 0 ? f.stride : f.w) * f.h);
  if (v == BoardView::POINTS)
    detail::board_points(f, *b.points, follow, in.now_ms);
  else
    detail::board_order(f, in, b);
  return F1Screen::ORDER;
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#endif  // RACING_BOARDS()
