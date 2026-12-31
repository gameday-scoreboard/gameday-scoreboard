// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The 3D stadium flyover: one downloaded file for a stadium, read and drawn.
// The file holds a few dozen small pictures of a camera flying over the city
// to the stadium. The camera stops on the last one, and that picture stays
// up. Each picture has two layers, the city at night and how much of the
// stadium's own light falls on each pixel, so the panel lights the stadium
// in any team's color. The camera's place for each picture and the roads go
// with it, which is how the cars stay on the roads while the camera moves.
// No stadium is built into the firmware.
//
// The file, little endian:
//   0   "GDF2"
//   4   picture width, height, pictures, roads (uint16 each)
//   12  the point the camera looks at: x, y, z (int16, hundredths)
//   18  64 colors, 3 bytes each
//   210 points in each road (1 byte a road), then zeros to a multiple of 4
//       each road's points: x, y (int16, hundredths)
//       each picture: camera x, y, z (int16, hundredths), 2 spare bytes,
//       where its bytes start and how many (uint32 each)
//       the pictures, each zlib: width x height color numbers, then
//       width x height light levels (0 to 15)
//   end CRC-32 of everything before it
//
// Plain C++ with no ESPHome includes, so the host tests run it
// (tests/test_stadium_fly.cpp).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "miniz.h"
#include "pixel_font.h"
#include "racing_page.h"

namespace espn {

// The picture a 128x64 panel shows: the rows under it are for the words.
constexpr int kFlyW = 128, kFlyH = 55;
constexpr int kFlyColors = 64, kFlyLevels = 16;
constexpr int kFlyHead = 18 + kFlyColors * 3;
constexpr uint32_t kFlyFrameMs = 90;  // a picture of the fly-in stays up this long
constexpr int kFlyMaxFrames = 400, kFlyMaxRoads = 200;
// The four files made so far are 201 to 273 KB; nothing bigger is taken.
constexpr uint32_t kFlyMaxBytes = 600 * 1024;
// All of a file's roads end to end, in the file's own units. Drawing the
// traffic takes time in step with it. The four files have 629 to 1,112.
constexpr float kFlyMaxRoadLen = 4000;
// And all their points: each piece of road costs a little whatever its
// length. The four files have 59 to 220.
constexpr uint32_t kFlyMaxPoints = 1000;

// A file as fly_open found it. Points into the file's bytes, which the caller
// keeps for as long as this is used.
struct FlyFile {
  const uint8_t *d{nullptr};
  uint32_t n{0};
  int frames{0}, roads{0};
  const uint8_t *pal{nullptr}, *len{nullptr}, *road{nullptr}, *tab{nullptr};
  float look[3]{};
  uint32_t crc{0};  // the file's own checksum: tells one file's pictures from another's
  bool ok() const { return this->d != nullptr; }
};

// What drawing needs between calls: the picture up now, unpacked, and the
// inflater's state. About 25 KB, so it is kept in PSRAM, never on a stack.
struct FlyWork {
  uint8_t pic[kFlyW * kFlyH * 2];  // color numbers, then light levels
  tinfl_decompressor inflate;
  int frame{-1};    // the picture in pic, -1 for none
  uint32_t crc{0};  // the checksum of the file it came from
};

namespace fly_detail {

inline uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t) p[3] << 24; }
inline int i16(const uint8_t *p) { return (int16_t) (p[0] | p[1] << 8); }

inline uint32_t crc32_of(const uint8_t *p, size_t n) {
  uint32_t c = 0xFFFFFFFF;
  while (n--) {
    c ^= *p++;
    for (int k = 0; k < 8; k++)
      c = c >> 1 ^ (0xEDB88320 & -(c & 1));
  }
  return ~c;
}

inline uint32_t hash(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  return x ^ (x >> 16);
}

inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

struct Eye {  // looks from p toward q; world units in, picture pixels out
  float p[3], d[3], r[3], u[3], f, cx, cy;
};

// fly_open has checked that p is never straight above, below or on q.
inline Eye eye_of(const float *p, const float *q, float fov, int w, int h) {
  Eye e;
  float n = 0;
  for (int i = 0; i < 3; i++)
    e.p[i] = p[i], e.d[i] = q[i] - p[i], n += e.d[i] * e.d[i];
  n = sqrtf(n);
  for (float &v : e.d)
    v /= n;
  const float m = hypotf(e.d[0], e.d[1]);
  e.r[0] = e.d[1] / m, e.r[1] = -e.d[0] / m, e.r[2] = 0;
  e.u[0] = e.r[1] * e.d[2], e.u[1] = -e.r[0] * e.d[2], e.u[2] = e.r[0] * e.d[1] - e.r[1] * e.d[0];
  e.f = h / 2.0f / tanf(fov * .00872665f), e.cx = w / 2.0f, e.cy = h / 2.0f;
  return e;
}

// Light added to a pixel, the way light adds up and not the way numbers do
inline void light(F1Frame &f, int h, int x, int y, uint32_t rgb, float k) {
  if (x < 0 || y < 0 || x >= f.w || y >= h || k <= .004f)
    return;
  uint16_t &o = f.px[y * (f.stride > 0 ? f.stride : f.w) + x];
  const float r = (o >> 11) << 3, g = (o >> 5 & 63) << 2, b = (o & 31) << 3, q = std::min(k, 1.0f);
  const float R = (rgb >> 16) * q, G = (rgb >> 8 & 255) * q, B = (rgb & 255) * q;
  o = (uint16_t) (std::min(31, (int) (sqrtf(r * r + R * R) + 2) >> 3) << 11 |
                  std::min(63, (int) (sqrtf(g * g + G * G) + 1) >> 2) << 5 |
                  std::min(31, (int) (sqrtf(b * b + B * B) + 2) >> 3));
}

inline void dot(F1Frame &f, int h, float x, float y, uint32_t rgb, float k) {
  const int x0 = (int) floorf(x), y0 = (int) floorf(y);
  for (int j = 0; j < 4; j++) {
    const int X = x0 + (j & 1), Y = y0 + (j >> 1);
    light(f, h, X, Y, rgb, k * sqrtf((1 - fabsf(x - X)) * (1 - fabsf(y - Y))));
  }
}

// A color the picture uses for a road: warm and bright. A car is drawn only
// when its middle is on one, so it goes behind the stadium and the
// buildings; its light is soft, and at a road's edge some of it falls on
// the pixel beside the road.
inline bool road_color(const uint8_t *p) { return p[0] >= 70 && p[0] >= p[2] * 2; }

// Cars run along the roads on the ground, so they stay on them as the camera
// moves. Headlights come toward the camera, tail lights go away. sx, sy: the
// picture's corner on the frame when the frame is smaller than the picture.
inline void traffic(F1Frame &f, int h, const FlyFile &s, const uint8_t *base, const Eye &e, int sx, int sy,
                    uint32_t ms) {
  constexpr float kGap = 3.6f, kSpeed = .0040f;
  const double way = (double) ms * kSpeed / kGap;
  const uint32_t step = (uint32_t) way;
  const float part = (float) (way - step);
  const uint8_t *q = s.road;
  for (int j = 0; j < s.roads; q += s.len[j] * 4, j++) {
    float done = 0;
    int c = 0;
    for (int i = 0; i + 1 < s.len[j]; i++) {
      const float ax = i16(q + i * 4) * .01f, ay = i16(q + i * 4 + 2) * .01f;
      const float dx = i16(q + i * 4 + 4) * .01f - ax, dy = i16(q + i * 4 + 6) * .01f - ay;
      const float len = hypotf(dx, dy);
      if (len < .01f)
        continue;
      const float ux = dx / len, uy = dy / len;
      for (;; c++) {
        // Two lanes, one each way: even cars go along the road, odd ones back
        const bool back = c & 1;
        const int k = c >> 1;
        const uint32_t id = hash(j * 977 + back * 31 + (back ? k + step : k - step));
        const float at = (k + (back ? 1 - part : part)) * kGap;
        if (k * kGap > done + len)
          break;
        if (at < done || at >= done + len || (id & 7) == 0)
          continue;
        const float o = back ? .28f : -.28f, m = at - done;
        const float X = ax + ux * m - uy * o - e.p[0], Y = ay + uy * m + ux * o - e.p[1], Z = .3f - e.p[2];
        const float z = X * e.d[0] + Y * e.d[1] + Z * e.d[2];
        if (z < 8)
          continue;
        const float px = e.cx + (X * e.r[0] + Y * e.r[1]) * e.f / z;
        const float py = e.cy - (X * e.u[0] + Y * e.u[1] + Z * e.u[2]) * e.f / z;
        // Fewer where they would run together into one line
        if ((id >> 8 & 255) > 45 * kGap * e.f / z)
          continue;
        const int x = (int) floorf(px), y = (int) floorf(py);
        if (x < 0 || y < 0 || x >= kFlyW || y >= kFlyH)
          continue;
        if (!road_color(s.pal + base[y * kFlyW + x] * 3))
          continue;
        const bool away = (ux * e.d[0] + uy * e.d[1] > 0) != back;
        dot(f, h, px - .5f - sx, py - .5f - sy, away ? 0xFF2010 : 0xFFF4DC, 1.0f + .4f * clamp01(py / kFlyH));
      }
      done += len;
      // Back to the first car that could be on the next piece
      c = std::max(0, c - 4);
    }
  }
}

// A line in the 5x8 font, painted into the frame with its top left at x, y.
inline void words(F1Frame &f, int x, int y, const char *s, uint32_t rgb) {
  for (; *s != '\0'; s++, x += 5) {
    const char ch = *s < kPixelFontFirst || *s > kPixelFontLast ? '?' : *s;
    const uint8_t *rows = kSpleen5x8[ch - kPixelFontFirst];
    for (int r = 0; r < 8; r++)
      for (int k = 0; k < 5; k++)
        if (rows[r] & (0x80 >> k))
          f1_px(f, x + k, y + r, rgb);
  }
}

}  // namespace fly_detail

// Everything a file says about itself is checked here, so the drawing can
// trust it. False for anything that isn't a whole file for this picture size.
// It reads every byte for the checksum, so a big file takes a while: the
// firmware calls it on the fetch task.
inline bool fly_open(FlyFile &f, const uint8_t *d, uint32_t n) {
  using namespace fly_detail;
  f = FlyFile{};
  if (d == nullptr || n < (uint32_t) kFlyHead + 4 || n > kFlyMaxBytes || memcmp(d, "GDF2", 4) != 0 ||
      u32(d + n - 4) != crc32_of(d, n - 4))
    return false;
  const int w = d[4] | d[5] << 8, h = d[6] | d[7] << 8, frames = d[8] | d[9] << 8, roads = d[10] | d[11] << 8;
  if (w != kFlyW || h != kFlyH || frames < 2 || frames > kFlyMaxFrames || roads > kFlyMaxRoads)
    return false;
  uint32_t at = kFlyHead, pts = 0;
  if (at + roads > n)
    return false;
  for (int i = 0; i < roads; i++)
    pts += d[at + i];
  const uint8_t *len = d + at;
  at = (at + roads + 3) & ~3U;
  if (pts > kFlyMaxPoints || at + pts * 4 + frames * 16 + 4 > n)
    return false;
  // The traffic's work is bounded here too: a file can't ask for more road
  // than a panel draws cars on in a frame's time.
  float road_len = 0;
  const uint8_t *q = d + at;
  for (int j = 0; j < roads; q += len[j] * 4, j++)
    for (int i = 0; i + 1 < len[j]; i++)
      road_len += hypotf((float) (i16(q + i * 4 + 4) - i16(q + i * 4)), (float) (i16(q + i * 4 + 6) - i16(q + i * 4 + 2))) * .01f;
  if (road_len > kFlyMaxRoadLen)
    return false;
  const uint8_t *tab = d + at + pts * 4;
  for (int i = 0; i < frames; i++) {
    const uint8_t *e = tab + i * 16;
    const uint32_t off = u32(e + 8), size = u32(e + 12);
    if (off > n - 4 || size > n - 4 - off)
      return false;
    // A camera straight above the point it looks at has no "up" to draw by
    if (i16(e) == i16(d + 12) && i16(e + 2) == i16(d + 14))
      return false;
  }
  f.pal = d + 18;
  f.len = len;
  f.road = d + at;
  f.tab = tab;
  for (int i = 0; i < 3; i++)
    f.look[i] = i16(d + 12 + i * 2) * .01f;
  f.frames = frames;
  f.roads = roads;
  f.n = n;
  f.crc = u32(d + n - 4);
  f.d = d;
  return true;
}

// The picture a moment into the fly-in: the last one once the camera is there.
inline int fly_frame(const FlyFile &f, uint32_t ms) {
  return (int) std::min<uint32_t>(ms / kFlyFrameMs, (uint32_t) f.frames - 1);
}
// How long the fly-in takes before the camera stops.
inline uint32_t fly_ms(const FlyFile &f) { return (uint32_t) (f.frames - 1) * kFlyFrameMs; }

// What to show over the stadium.
struct FlyShow {
  uint32_t ms{0};          // since the fly-in began
  uint32_t now{0};         // a clock that keeps going, for the cars
  uint32_t light{0xFFFFFF};  // the stadium's own light: a team's color
  const char *left{nullptr}, *right{nullptr};  // the line under the picture, painted in the 5x8 font
  uint32_t left_rgb{0xFFFFFF}, right_rgb{0xFFFFFF};
};

// Draws the whole frame. False when the picture can't be unpacked: the frame
// is left as it was, and the caller shows what it would with no file.
inline bool fly_draw(FlyWork &w, const FlyFile &file, F1Frame &f, const FlyShow &show) {
  using namespace fly_detail;
  if (!file.ok() || f.px == nullptr)
    return false;
  const int frame = fly_frame(file, show.ms);
  const uint8_t *e = file.tab + frame * 16;
  if (frame != w.frame || file.crc != w.crc) {
    w.frame = -1;
    tinfl_init(&w.inflate);
    size_t in = u32(e + 12), out = sizeof(w.pic);
    if (tinfl_decompress(&w.inflate, file.d + u32(e + 8), &in, w.pic, w.pic, &out,
                         TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) !=
            TINFL_STATUS_DONE ||
        out != sizeof(w.pic))
      return false;
    // The numbers index the colors and the light table: none past their ends
    for (int i = 0; i < kFlyW * kFlyH; i++) {
      w.pic[i] &= kFlyColors - 1;
      if (w.pic[kFlyW * kFlyH + i] >= kFlyLevels)
        w.pic[kFlyW * kFlyH + i] = kFlyLevels - 1;
    }
    w.frame = frame;
    w.crc = file.crc;
  }
  f.nt = 0;
  const int h = std::min(f.h - 9, kFlyH), W = std::min(f.w, kFlyW);
  if (h <= 0 || W <= 0)
    return false;
  f1_rect(f, 0, 0, f.w - 1, f.h - 1, 0);
  const uint8_t *base = w.pic, *glow = w.pic + kFlyW * kFlyH;
  const float p[3] = {i16(e) * .01f, i16(e + 2) * .01f, i16(e + 4) * .01f};
  const Eye eye = eye_of(p, file.look, 29, kFlyW, kFlyH);
  const int sx = (kFlyW - W) / 2, sy = (kFlyH + 1) / 2 - (h + 1) / 2;
  // The stadium's light breathes slowly
  // In double: a float holds a clock weeks old only to a quarter second,
  // and the light would step.
  const float k = 1.12f + .08f * (float) sin(show.now * .0016);
  uint32_t lit[kFlyLevels][3], own[kFlyLevels];  // own: how much of the picture stays under it, in 256ths
  for (int g = 0; g < kFlyLevels; g++) {
    own[g] = (uint32_t) (256 * (1 - .75f * clamp01(g / 15.0f * k * 1.5f)));
    for (int c = 0; c < 3; c++) {
      const float v = show.light >> (16 - 8 * c) & 255, q = powf(g / 15.0f, .8f) * k;
      // The brightest parts go toward white, as a bright light does
      const float u = (v + (255 - v) * std::max(0.0f, q - .7f) * .5f) * q;
      lit[g][c] = (uint32_t) (u * u);
    }
  }
  const int stride = f.stride > 0 ? f.stride : f.w;
  for (int y = 0; y < h; y++) {
    const uint8_t *b = base + (y + sy) * kFlyW + sx, *g = glow + (y + sy) * kFlyW + sx;
    uint16_t *o = f.px + y * stride;
    for (int x = 0; x < W; x++) {
      const uint8_t *c = file.pal + b[x] * 3;
      if (g[x] == 0) {
        o[x] = (uint16_t) (c[0] >> 3 << 11 | c[1] >> 2 << 5 | c[2] >> 3);
        continue;
      }
      const uint32_t m = own[g[x]], *l = lit[g[x]];
      const int R = std::min(255, (int) sqrtf((float) ((c[0] * c[0] * m >> 8) + l[0])));
      const int G = std::min(255, (int) sqrtf((float) ((c[1] * c[1] * m >> 8) + l[1])));
      const int B = std::min(255, (int) sqrtf((float) ((c[2] * c[2] * m >> 8) + l[2])));
      o[x] = (uint16_t) (R >> 3 << 11 | G >> 2 << 5 | B >> 3);
    }
  }
  traffic(f, h, file, base, eye, sx, sy, show.now);
  if (show.left != nullptr)
    words(f, 1, f.h - 8, show.left, show.left_rgb);
  if (show.right != nullptr)
    words(f, f.w - 1 - 5 * (int) strlen(show.right), f.h - 8, show.right, show.right_rgb);
  return true;
}

}  // namespace espn
