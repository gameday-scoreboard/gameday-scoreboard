// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// A map of the area around the owner's town, for any page to draw: roads,
// water, runways and lights as shapes, so each page picks its own colors,
// zoom and size. One file holds one area. scripts/build_area_map.py makes
// it. Pure, with no ESPHome includes (tests/test_area_map.cpp).
//
// The world is cut into areas half a degree apart, and the panel takes the
// one whose center is nearest to its town (area_of). An area reaches 60 km
// from its center, so there are at least 32 km of map on every side of the
// town, and the file's name says only which half degree the town is in.
//
// The file, little endian, every part an even number of bytes long:
//   0  "GDAM"
//   4  u8  version, kAreaVersion
//   5  u8  layers
//   6  u16 decimeters in one unit of the points (100: 10 m)
//   8  i32 the center's latitude, 1/100000 degree
//   12 i32 the center's longitude, the same
//   16 u16 how far the map reaches east and west of the center, in units
//   18 u16 how far it reaches north and south
//   20 u32 the file's length
//   24 u32 CRC-32 of everything after byte 32
//   28 u32 the day it was made, 20261230
//   32 the layers, each: u8 kind, u8 form, u16 shapes, u32 bytes that follow
//      the shapes, each: u16 points, u8 rank, u8 spare (0), then an i16 pair a
//      point, east and north of the center
// A reader skips a layer whose kind or form it doesn't know, so a new layer
// needs no new version. The version changes only when a reader of the old one
// would draw it wrong.
//
// Points lie on a flat map: north is degrees of latitude from the center and
// east is degrees of longitude times the cosine of the center's latitude.
// Put a plane, a town or a stadium on it with east() and north(), which do
// the same.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "psram.h"

namespace espn {

constexpr uint8_t kAreaVersion = 1;
constexpr size_t kAreaHead = 32;
// A file past this is refused before any memory is taken for it.
constexpr size_t kAreaMaxBytes = 48 * 1024;
constexpr float kAreaKmPerDeg = 111.195f;

enum class AreaKind : uint8_t {
  ROAD = 1,    // lines. Rank 1 motorway, 2 trunk, 3 primary, 4 secondary
  WATER = 2,   // areas: lakes, wide rivers and the sea. Rank 0
  RUNWAY = 3,  // lines of two points. Rank 1 for 2.4 km and longer, 2 the rest
  LIGHT = 4,   // points: where the traffic signals are. Rank 1 few to 3 many
  RIVER = 5,   // lines, along the middle of the river. Rank 0
};
enum class AreaForm : uint8_t {
  POINTS = 0,
  LINE = 1,
  // One ring, its last point joined to its first. Rings never overlap and have
  // no holes: water around an island is cut into rings that meet, so a page
  // fills them but doesn't outline them.
  AREA = 2,
};

// Which area: its center in half degrees.
struct AreaId {
  int16_t lat2{INT16_MAX}, lon2{0};
  bool ok() const { return this->lat2 != INT16_MAX; }
  bool operator==(const AreaId &o) const { return this->lat2 == o.lat2 && this->lon2 == o.lon2; }
  bool operator!=(const AreaId &o) const { return !(*this == o); }
};

inline AreaId area_of(float lat, float lon) {
  if (!std::isfinite(lat) || !std::isfinite(lon) || fabsf(lat) > 90 || fabsf(lon) > 180)
    return {};
  AreaId id;
  id.lat2 = (int16_t) lroundf(lat * 2);
  id.lon2 = (int16_t) lroundf(lon * 2);
  if (id.lon2 == 360)  // the 180th meridian has one name
    id.lon2 = -360;
  return id;
}

// The area's file, "n330w0970.gdam": the center in tenths of a degree.
constexpr size_t kAreaNameMax = 16;
inline bool area_name(AreaId id, char (&out)[kAreaNameMax]) {
  out[0] = '\0';
  if (!id.ok() || abs(id.lat2) > 180 || abs(id.lon2) > 360)
    return false;
  snprintf(out, sizeof(out), "%c%03u%c%04u.gdam", id.lat2 < 0 ? 's' : 'n', (unsigned) (abs(id.lat2) * 5) % 1000u,
           id.lon2 < 0 ? 'w' : 'e', (unsigned) (abs(id.lon2) * 5) % 10000u);
  return true;
}

inline uint32_t area_crc(const uint8_t *p, size_t n) {
  static const uint32_t kNibble[16] = {0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4,
                                       0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
                                       0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
  uint32_t c = 0xFFFFFFFF;
  for (size_t i = 0; i < n; i++) {
    c ^= p[i];
    c = (c >> 4) ^ kNibble[c & 15];
    c = (c >> 4) ^ kNibble[c & 15];
  }
  return ~c;
}

inline uint16_t area_u16(const uint8_t *p) { return (uint16_t) (p[0] | p[1] << 8); }
inline uint32_t area_u32(const uint8_t *p) { return area_u16(p) | (uint32_t) area_u16(p + 2) << 16; }

struct AreaShape {
  uint8_t rank;
  uint16_t n;
  const uint8_t *at;  // the points
  float km;           // one unit
  float e(int i) const { return (float) (int16_t) area_u16(this->at + 4 * i) * this->km; }
  float no(int i) const { return (float) (int16_t) area_u16(this->at + 4 * i + 2) * this->km; }
};

// Reads a file in place: the bytes stay the caller's and must outlive it.
class AreaMap {
 public:
  // Checks the whole file, so nothing after this can read past its end.
  // False, holding no map, for a damaged one or a version it doesn't know.
  bool read(const uint8_t *p, size_t n) {
    *this = AreaMap{};
    if (p == nullptr || n < kAreaHead || n > kAreaMaxBytes || memcmp(p, "GDAM", 4) != 0 || p[4] != kAreaVersion ||
        area_u32(p + 20) != n || area_u16(p + 6) == 0 || area_crc(p + kAreaHead, n - kAreaHead) != area_u32(p + 24))
      return false;
    const int32_t lat = (int32_t) area_u32(p + 8), lon = (int32_t) area_u32(p + 12);
    if (lat < -9000000 || lat > 9000000 || lon < -18000000 || lon > 18000000)
      return false;
    size_t at = kAreaHead;
    for (int i = 0; i < p[5]; i++) {
      if (n - at < 8 || area_u32(p + at + 4) > n - at - 8)
        return false;
      const size_t end = at + 8 + area_u32(p + at + 4);
      if (p[at + 1] <= (uint8_t) AreaForm::AREA) {
        size_t s = at + 8;
        for (int k = area_u16(p + at + 2); k > 0; k--) {
          if (end - s < 4 || end - s - 4 < 4u * area_u16(p + s))
            return false;
          s += 4 + 4u * area_u16(p + s);
        }
        if (s != end)
          return false;
      }
      at = end;
    }
    if (at != n)
      return false;
    this->p_ = p;
    this->lat_ = (float) lat / 100000.0f;
    this->lon_ = (float) lon / 100000.0f;
    this->cos_ = cosf(this->lat_ * 0.01745329252f);
    this->km_ = (float) area_u16(p + 6) / 10000.0f;
    return true;
  }
  bool ok() const { return this->p_ != nullptr; }
  // Which area this is; not ok() with no map.
  AreaId id() const { return this->ok() ? area_of(this->lat_, this->lon_) : AreaId{}; }
  float lat() const { return this->lat_; }
  float lon() const { return this->lon_; }
  // Its checksum: two maps made on the same day differ in it.
  uint32_t sum() const { return this->ok() ? area_u32(this->p_ + 24) : 0; }
  uint32_t made() const { return this->ok() ? area_u32(this->p_ + 28) : 0; }
  // Kilometers from the center to the map's edge.
  float reach_e() const { return this->ok() ? (float) area_u16(this->p_ + 16) * this->km_ : 0; }
  float reach_n() const { return this->ok() ? (float) area_u16(this->p_ + 18) * this->km_ : 0; }
  // A place's kilometers east and north of the center.
  float east(float lon) const {
    float d = lon - this->lon_;
    if (d > 180)
      d -= 360;
    else if (d < -180)
      d += 360;
    return d * kAreaKmPerDeg * this->cos_;
  }
  float north(float lat) const { return (lat - this->lat_) * kAreaKmPerDeg; }

  // Calls f(const AreaShape &) for each shape of a kind, in the file's order:
  // the main roads first. A kind the file doesn't have, or has in another
  // form, calls it for none.
  template<class F> void each(AreaKind kind, AreaForm form, F f) const {
    if (!this->ok())
      return;
    const uint8_t *l = this->p_ + kAreaHead;
    for (int i = 0; i < this->p_[5]; i++, l += 8 + area_u32(l + 4)) {
      if (l[0] != (uint8_t) kind || l[1] != (uint8_t) form)
        continue;
      const uint8_t *s = l + 8;
      for (int k = area_u16(l + 2); k > 0; k--) {
        const AreaShape shape{s[2], area_u16(s), s + 4, this->km_};
        f(shape);
        s += 4 + 4u * shape.n;
      }
    }
  }

 private:
  const uint8_t *p_{nullptr};
  float lat_{0}, lon_{0}, cos_{1}, km_{0};
};

// ---- Drawing it from straight above, north up --------------------------------

// What part of the map fills w by h pixels.
struct AreaView {
  float e, n;    // the middle, km from the map's center (AreaMap::east, north)
  float km_px;   // kilometers a pixel
  int w, h;
  float x(float east) const { return (east - this->e) / this->km_px + (float) this->w * 0.5f; }
  float y(float north) const { return (float) this->h * 0.5f - (north - this->n) / this->km_px; }
};

// Cuts the line to the box from 0,0 to w,h. False when none of it is inside.
inline bool area_clip(float &x0, float &y0, float &x1, float &y1, float w, float h) {
  const float dx = x1 - x0, dy = y1 - y0;
  float t0 = 0, t1 = 1;
  const float p[4] = {-dx, dx, -dy, dy}, q[4] = {x0, w - x0, y0, h - y0};
  for (int i = 0; i < 4; i++) {
    if (p[i] == 0) {
      if (q[i] < 0)
        return false;
      continue;
    }
    const float t = q[i] / p[i];
    if (p[i] < 0)
      t0 = fmaxf(t0, t);
    else
      t1 = fminf(t1, t);
  }
  if (t0 > t1)
    return false;
  x1 = x0 + dx * t1;
  y1 = y0 + dy * t1;
  x0 += dx * t0;
  y0 += dy * t0;
  return true;
}

// Calls put(x, y, rank) for the pixels of each line of a kind. A pixel where
// lines meet comes more than once.
template<class F> void area_lines(const AreaMap &m, AreaKind kind, const AreaView &v, F put) {
  m.each(kind, AreaForm::LINE, [&](const AreaShape &s) {
    for (int i = 1; i < s.n; i++) {
      float x0 = v.x(s.e(i - 1)), y0 = v.y(s.no(i - 1)), x1 = v.x(s.e(i)), y1 = v.y(s.no(i));
      if (!area_clip(x0, y0, x1, y1, (float) v.w, (float) v.h))
        continue;
      const int steps = (int) ceilf(fmaxf(fabsf(x1 - x0), fabsf(y1 - y0)));
      for (int k = 0; k <= steps; k++) {
        const float t = steps == 0 ? 0 : (float) k / (float) steps;
        const int x = (int) (x0 + (x1 - x0) * t), y = (int) (y0 + (y1 - y0) * t);
        if (x >= 0 && y >= 0 && x < v.w && y < v.h)
          put(x, y, s.rank);
      }
    }
  });
}

// Calls put(x, y) once for each pixel whose middle is inside an area of a
// kind. Takes a byte a pixel from PSRAM while it runs; false, drawing nothing,
// when there is no room. Keep the picture when the view stays still.
template<class F> bool area_fill(const AreaMap &m, AreaKind kind, const AreaView &v, F put) {
  PsBytes turns;  // 1 where an odd number of edges crosses left of the pixel's middle
  if (v.w <= 0 || v.h <= 0 || !turns.alloc((size_t) v.w * v.h))
    return false;
  memset(turns.data(), 0, turns.size());
  m.each(kind, AreaForm::AREA, [&](const AreaShape &s) {
    for (int i = 0, j = s.n - 1; i < s.n; j = i++) {
      float x0 = v.x(s.e(j)), y0 = v.y(s.no(j)), x1 = v.x(s.e(i)), y1 = v.y(s.no(i));
      if (y0 == y1)
        continue;
      const float slope = (x1 - x0) / (y1 - y0), top = fminf(y0, y1), end = fmaxf(y0, y1);
      const int from = (int) fmaxf(0, ceilf(top - 0.5f)), to = (int) fminf((float) v.h, ceilf(end - 0.5f));
      for (int y = from; y < to; y++) {
        const float x = ceilf(x0 + ((float) y + 0.5f - y0) * slope - 0.5f);
        if (x < (float) v.w)
          turns.data()[(size_t) y * v.w + (x > 0 ? (int) x : 0)] ^= 1;
      }
    }
  });
  for (int y = 0; y < v.h; y++) {
    uint8_t in = 0;
    for (int x = 0; x < v.w; x++) {
      in ^= turns.data()[(size_t) y * v.w + x];
      if (in)
        put(x, y);
    }
  }
  return true;
}

// Calls put(x, y, rank) for each point of a kind that is in view.
template<class F> void area_points(const AreaMap &m, AreaKind kind, const AreaView &v, F put) {
  m.each(kind, AreaForm::POINTS, [&](const AreaShape &s) {
    for (int i = 0; i < s.n; i++) {
      const float x = v.x(s.e(i)), y = v.y(s.no(i));
      if (x >= 0 && y >= 0 && x < (float) v.w && y < (float) v.h)
        put((int) x, (int) y, s.rank);
    }
  });
}

}  // namespace espn
