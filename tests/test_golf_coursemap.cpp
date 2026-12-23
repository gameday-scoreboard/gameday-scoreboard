// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The golf course map: the tile layout, where a golfer's dot goes, and the
// tiles and the real map painted into a plain RGB565 buffer
// (golf_coursemap.h, golf_coursemap_draw.h). Expected pixels are worked out
// by hand from the layout rules in the design mockup and from the packed
// points in golf_holes.h. Build with `make` in tests/.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "golf_coursemap.h"
#include "golf_coursemap_draw.h"

using namespace golf;

static long checks = 0;
static long failures = 0;

#define CHECK(cond, ...)                               \
  do {                                                 \
    checks++;                                          \
    if (!(cond)) {                                     \
      failures++;                                      \
      std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      std::printf(__VA_ARGS__);                        \
      std::printf("\n");                               \
    }                                                  \
  } while (0)

// A frame filled with a colour no drawing uses, so what was painted shows.
static const uint16_t kSentinel = 0x0821;

struct Frame {
  int w, h;
  std::vector<uint16_t> px;
  MapCanvas c;
  Frame(int w_, int h_) : w(w_), h(h_), px(static_cast<size_t>(w_) * h_, kSentinel) {
    c.px = px.data();
    c.w = w;
    c.h = h;
  }
  uint16_t at(int x, int y) const { return px[static_cast<size_t>(y) * w + x]; }
};

static const PackedCourse *find_course(const char *key) {
  for (size_t i = 0; i < kCourseCount; i++)
    if (std::strcmp(kCourses[i].key, key) == 0) return &kCourses[i];
  return nullptr;
}

// ------------------------------------------------------------------ layout

static void test_tile_index() {
  // Hole n is tile n - 1; nothing else has a tile.
  for (int n = 1; n <= 18; n++) CHECK(tile_index(n) == n - 1, "hole %d tile %d", n, tile_index(n));
  CHECK(tile_index(0) == -1 && tile_index(19) == -1 && tile_index(-3) == -1, "no tile outside 1 to 18");

  // 128x64: cells 128 / 9 = 14 wide, (64 - 8) / 2 = 28 tall, the nine of
  // them 126 wide, so 1 px in from the left.
  TileLayout l = tile_layout(128, 64);
  CHECK(l.tile_w == 14 && l.tile_h == 28 && l.x0 == 1 && l.y0 == 8, "128 layout %d %d %d %d", l.tile_w, l.tile_h,
        l.x0, l.y0);
  struct {
    int hole, x, y;
  } want[] = {{1, 1, 8}, {5, 57, 8}, {9, 113, 8}, {10, 1, 36}, {14, 57, 36}, {18, 113, 36}};
  for (auto &w : want) {
    MapPx o = tile_origin(l, tile_index(w.hole));
    CHECK(o.x == w.x && o.y == w.y, "hole %d tile at (%d, %d), want (%d, %d)", w.hole, o.x, o.y, w.x, w.y);
  }
  // Every hole: front nine on the top row, back nine below, left to right.
  for (int n = 1; n <= 18; n++) {
    MapPx o = tile_origin(l, tile_index(n));
    CHECK(o.y == (n <= 9 ? 8 : 36), "hole %d row y %d", n, o.y);
    CHECK(o.x == 1 + ((n - 1) % 9) * 14, "hole %d column x %d", n, o.x);
  }

  // A dot on hole 1: x = 1 + 1 + 0 + 1 (a cell wider than 8) = 3. At the
  // tee y = 8 + 28 - 3 = 33, at the green 33 - (28 - 5) = 10, halfway
  // 33 - int(0.5 * 23) = 22. Slots step 2 px.
  MapPx d = tile_dot(l, 1, 0.0f, 0);
  CHECK(d.x == 3 && d.y == 33, "hole 1 tee dot (%d, %d)", d.x, d.y);
  d = tile_dot(l, 1, 1.0f, 0);
  CHECK(d.x == 3 && d.y == 10, "hole 1 green dot (%d, %d)", d.x, d.y);
  d = tile_dot(l, 1, 0.5f, 2);
  CHECK(d.x == 7 && d.y == 22, "hole 1 halfway slot 2 (%d, %d)", d.x, d.y);
  d = tile_dot(l, 18, 0.0f, 0);
  CHECK(d.x == 115 && d.y == 61, "hole 18 tee dot (%d, %d)", d.x, d.y);
  // Out of range fractions are held to the hole; no hole, no dot.
  CHECK(tile_dot(l, 1, -2.0f, 0).y == 33 && tile_dot(l, 1, 7.0f, 0).y == 10, "fraction clamped");
  CHECK(tile_dot(l, 1, NAN, 0).y == 33, "NaN fraction is the tee");
  CHECK(tile_dot(l, 0, 0.5f, 0).x == -1 && tile_dot(l, 19, 0.5f, 0).x == -1, "no dot off the course");
}

// The bigger screens. 256x64: all 18 in one row, 256 / 18 = 14 wide, under
// the header and a row of hole numbers, so 64 - 18 = 46 tall from y 18, the
// row 252 across so 2 px in. 128x128: two rows of nine 14 wide, 60 tall.
// The real course on 128x128 spans the width (or the height left over the
// two footer lines, 128 - 8 - 26 = 94, when it's taller than wide) and is
// centered across.
static void test_bigger_layouts() {
  TileLayout l = tile_layout(256, 64);
  CHECK(l.tile_w == 14 && l.tile_h == 46 && l.x0 == 2 && l.y0 == 18 && l.per_row == 18, "256 layout %d %d %d %d %d",
        l.tile_w, l.tile_h, l.x0, l.y0, l.per_row);
  for (int n = 1; n <= 18; n++) {
    MapPx o = tile_origin(l, tile_index(n));
    CHECK(o.x == 2 + (n - 1) * 14 && o.y == 18, "256: hole %d tile at (%d, %d)", n, o.x, o.y);
  }
  MapPx d = tile_dot(l, 18, 0.0f, 0);
  CHECK(d.x == 2 + 17 * 14 + 2 && d.y == 18 + 46 - 3, "256: hole 18 tee dot (%d, %d)", d.x, d.y);
  l = tile_layout(128, 128);
  CHECK(l.tile_w == 14 && l.tile_h == 60 && l.x0 == 1 && l.y0 == 8 && l.per_row == 9, "square layout %d %d %d %d %d",
        l.tile_w, l.tile_h, l.x0, l.y0, l.per_row);
  CHECK(tile_origin(l, tile_index(10)).y == 68, "square: back nine from y 68");
  MapBox b = course_box(128, 128, 1000);  // square course: 94 x 94
  CHECK(b.x == 17 && b.y == 8 && b.w == 94 && b.h == 94, "square box %d %d %d %d", b.x, b.y, b.w, b.h);
  b = course_box(128, 128, 2000);  // twice as wide: 128 x 64, centered in 94
  CHECK(b.x == 0 && b.y == 23 && b.w == 128 && b.h == 64, "wide course box %d %d %d %d", b.x, b.y, b.w, b.h);
  // 128x64 and 64x64 keep theirs
  b = course_box(128, 64, 1000);
  CHECK(b.x == 0 && b.y == 8 && b.w == 56 && b.h == 56, "128x64 box %d %d %d %d", b.x, b.y, b.w, b.h);
}

static void test_64_layout() {
  // 64x64: 64 / 9 = 7 wide, 28 tall, 63 across so 0 px in.
  TileLayout l = tile_layout(64, 64);
  CHECK(l.tile_w == 7 && l.tile_h == 28 && l.x0 == 0 && l.y0 == 8, "64 layout %d %d %d %d", l.tile_w, l.tile_h, l.x0,
        l.y0);
  MapPx o = tile_origin(l, tile_index(18));
  CHECK(o.x == 56 && o.y == 36, "hole 18 tile at (%d, %d)", o.x, o.y);
  // The last tile drawn is 6x27: its far corner (61, 62) is on the panel.
  CHECK(o.x + l.tile_w - 2 == 61 && o.y + l.tile_h - 2 == 62, "far corner (%d, %d)", o.x + l.tile_w - 2,
        o.y + l.tile_h - 2);
  // A dot: x = 0 + 1 + (slot * 2) % 5, so slots at 1, 3 and 5 of a 7 px cell.
  CHECK(tile_dot(l, 1, 0, 0).x == 1 && tile_dot(l, 1, 0, 1).x == 3 && tile_dot(l, 1, 0, 2).x == 5, "64 slots");
}

static void test_course_box() {
  // Augusta is 1.288 wide per 1 tall. 128x64: 56 rows below the header,
  // round(56 * 1.288) = 72 wide on the left, 56 left over for the top five.
  const PackedCourse *a = find_course("augusta");
  CHECK(a != nullptr, "augusta is packed");
  if (!a) return;
  MapBox b = course_box(128, 64, a->aspect_milli);
  CHECK(b.x == 0 && b.y == 8 && b.w == 72 && b.h == 56, "augusta 128 box %d %d %d %d", b.x, b.y, b.w, b.h);
  // 64x64: full width, round(64 / 1.288) = 50 tall, centered in 56: y 11.
  b = course_box(64, 64, a->aspect_milli);
  CHECK(b.x == 0 && b.y == 11 && b.w == 64 && b.h == 50, "augusta 64 box %d %d %d %d", b.x, b.y, b.w, b.h);
  // Royal Birkdale is 2.122 wide: full height would be 119 wide and leave 9
  // for the list, so it's held to 128 - 48 = 80 wide, round(80 / 2.122) = 38
  // tall, centered: y = 8 + (56 - 38) / 2 = 17.
  b = course_box(128, 64, 2122);
  CHECK(b.x == 0 && b.y == 17 && b.w == 80 && b.h == 38, "birkdale 128 box %d %d %d %d", b.x, b.y, b.w, b.h);
  // A course taller than wide on 64x64 is held to the 56 rows: 0.5 wide
  // gives 28 x 56, centered: x 18.
  b = course_box(64, 64, 500);
  CHECK(b.x == 18 && b.y == 8 && b.w == 28 && b.h == 56, "tall 64 box %d %d %d %d", b.x, b.y, b.w, b.h);
  // A bad aspect still gives a box at least a pixel each way, on the panel.
  for (uint16_t asp : {0, 1, 65535}) {
    b = course_box(64, 64, asp);
    CHECK(b.w >= 1 && b.h >= 1 && b.x >= 0 && b.x + b.w <= 64 && b.y >= 8 && b.y + b.h <= 64,
          "aspect %u box %d %d %d %d", asp, b.x, b.y, b.w, b.h);
  }
}

static void test_hole_and_time() {
  // ESPN's thru is holes finished: on hole thru + 1, nothing when done.
  CHECK(hole_from_thru(0, false) == 0, "not teed off");
  CHECK(hole_from_thru(0, true) == 1, "on the first");
  CHECK(hole_from_thru(12, true) == 13, "thru 12 is on 13");
  CHECK(hole_from_thru(17, true) == 18, "thru 17 is on 18");
  CHECK(hole_from_thru(18, true) == 0, "thru 18 is finished");
  CHECK(hole_from_thru(8, true, 10) == 18 && hole_from_thru(9, true, 10) == 1, "split tee wraps to 1");
  CHECK(hole_from_thru(3, true, 0) == 4, "bad start hole is 1");

  // 7 of a par 4's 14 minutes is halfway; 5 of a par 3's 10; 9 of a par 5's
  // 18. Never past 0.95.
  CHECK(std::fabs(hole_frac_estimate(7 * 60000, 4) - 0.5f) < 1e-6f, "par 4 halfway");
  CHECK(std::fabs(hole_frac_estimate(5 * 60000, 3) - 0.5f) < 1e-6f, "par 3 halfway");
  CHECK(std::fabs(hole_frac_estimate(9 * 60000, 5) - 0.5f) < 1e-6f, "par 5 halfway");
  CHECK(hole_frac_estimate(0, 4) == 0.0f, "just teed off");
  CHECK(hole_frac_estimate(3600000, 4) == 0.95f, "an hour on one hole stays short of the pin");

  // int(t * 3) % 2 == 0: on 0 to 333 ms, off 334 to 666, on again at 667.
  CHECK(blink_on(0) && blink_on(333) && !blink_on(334) && !blink_on(666) && blink_on(667), "blink");
  // A panel up for 30 days: 2592000000 ms, * 3 / 1000 = 7776000, even.
  CHECK(blink_on(2592000000u), "blink after a month");
}

// ---------------------------------------------------------------- painting

// No write fell outside the frame, and every pixel that changed is inside
// one of the rectangles given.
struct Rect {
  int x0, y0, x1, y1;
};

static int changed_outside(const Frame &f, const Rect *r, int nr) {
  int bad = 0;
  for (int y = 0; y < f.h; y++)
    for (int x = 0; x < f.w; x++) {
      if (f.at(x, y) == kSentinel) continue;
      bool in = false;
      for (int i = 0; i < nr; i++) in = in || (x >= r[i].x0 && x <= r[i].x1 && y >= r[i].y0 && y <= r[i].y1);
      if (!in) bad++;
    }
  return bad;
}

static int count_colour(const Frame &f, uint32_t rgb, Rect r) {
  int n = 0;
  for (int y = r.y0; y <= r.y1; y++)
    for (int x = r.x0; x <= r.x1; x++) n += f.at(x, y) == map_565(rgb);
  return n;
}

static void test_real_map_inside() {
  for (size_t i = 0; i < kCourseCount; i++) {
    const PackedCourse &course = kCourses[i];
    for (int w : {128, 64}) {
      Frame f(w, 64);
      MapBox b = course_box(w, 64, course.aspect_milli);
      CHECK(b.x >= 0 && b.y >= kMapHeader && b.x + b.w <= w && b.y + b.h <= 64, "%s %d box off the panel",
            course.key, w);
      if (w >= 128) CHECK(w - (b.x + b.w) >= kMapSideMin, "%s leaves %d for the list", course.key, w - b.x - b.w);
      paint_course_map(f.c, b, course);
      Rect r{b.x, b.y, b.x + b.w - 1, b.y + b.h - 1};
      CHECK(f.c.dropped == 0, "%s %d: %u writes off the panel", course.key, w, f.c.dropped);
      CHECK(changed_outside(f, &r, 1) == 0, "%s %d painted outside its box", course.key, w);
      // The whole box is painted, and there is fairway, green and a tee in it.
      int blank = 0;
      for (int y = r.y0; y <= r.y1; y++)
        for (int x = r.x0; x <= r.x1; x++) blank += f.at(x, y) == kSentinel;
      CHECK(blank == 0, "%s %d: %d pixels of the box unpainted", course.key, w, blank);
      CHECK(count_colour(f, kMapFairway, r) > 50, "%s %d fairway", course.key, w);
      CHECK(count_colour(f, kMapGreen2, r) >= 18, "%s %d greens: %d px", course.key, w,
            count_colour(f, kMapGreen2, r));
      CHECK(count_colour(f, kMapTee, r) > 0, "%s %d tees", course.key, w);
    }
  }

  // Augusta: water (Rae's Creek, the ponds at 11, 15 and 16) and sand.
  const PackedCourse *a = find_course("augusta");
  if (!a) return;
  Frame f(128, 64);
  MapBox b = course_box(128, 64, a->aspect_milli);
  paint_course_map(f.c, b, *a);
  Rect r{b.x, b.y, b.x + b.w - 1, b.y + b.h - 1};
  CHECK(count_colour(f, kMapWater, r) + count_colour(f, kMapStream, r) > 0, "augusta water");
  CHECK(count_colour(f, kMapSand, r) > 10, "augusta sand");
  // The list's side of the panel is untouched.
  Rect side{72, 0, 127, 63};
  int painted = 0;
  for (int y = side.y0; y <= side.y1; y++)
    for (int x = side.x0; x <= side.x1; x++) painted += f.at(x, y) != kSentinel;
  CHECK(painted == 0, "%d px painted where the top five go", painted);
}

static void test_augusta_13_tee() {
  const PackedCourse *a = find_course("augusta");
  if (!a) return;
  // Augusta's hole 13 center line is packed points 38 to 41: (10, 17),
  // (60, 58), (93, 43), (101, 30). In the 128x64 box (0, 8, 72, 56) the tee
  // is x = 10 / 255 * 71 = 2.78 -> 3, y = 8 + 17 / 255 * 55 = 11.67 -> 12,
  // and the green end x = 101 / 255 * 71 = 28.12 -> 28,
  // y = 8 + 30 / 255 * 55 = 14.47 -> 14.
  const PackedHole *h = course_hole(*a, 13);
  CHECK(h != nullptr && h->line_first == 38 && h->line_count == 4, "hole 13 line");
  if (!h) return;
  CHECK(a->points[38].x == 10 && a->points[38].y == 17 && a->points[41].x == 101 && a->points[41].y == 30,
        "hole 13 packed ends");
  MapBox b = course_box(128, 64, a->aspect_milli);
  MapPx p = course_dot(b, *a, 13, 0.0f, 0);
  CHECK(p.x == 3 && p.y == 12, "hole 13 tee dot (%d, %d), want (3, 12)", p.x, p.y);
  p = course_dot(b, *a, 13, 1.0f, 0);
  CHECK(p.x == 28 && p.y == 14, "hole 13 green dot (%d, %d), want (28, 14)", p.x, p.y);
  // The second and third golfer on the tee: one right, one left.
  CHECK(course_dot(b, *a, 13, 0, 1).x == 4 && course_dot(b, *a, 13, 0, 2).x == 2, "nudges");
  // 64x64 box (0, 11, 64, 50): x = 10 / 255 * 63 = 2.47 -> 2,
  // y = 11 + 17 / 255 * 49 = 14.27 -> 14.
  MapBox b64 = course_box(64, 64, a->aspect_milli);
  p = course_dot(b64, *a, 13, 0.0f, 0);
  CHECK(p.x == 2 && p.y == 14, "64: hole 13 tee dot (%d, %d), want (2, 14)", p.x, p.y);

  // Going along the hole moves the dot away from the tee, a pixel at a time
  // at most per 1/30 (the line is 29.8 px long; worked from the four points).
  float total = 0;
  for (int i = 39; i <= 41; i++) {
    float x0 = a->points[i - 1].x / 255.0f * 71, y0 = a->points[i - 1].y / 255.0f * 55;
    float x1 = a->points[i].x / 255.0f * 71, y1 = a->points[i].y / 255.0f * 55;
    total += std::hypot(x1 - x0, y1 - y0);
  }
  CHECK(std::fabs(total - 29.81f) < 0.05f, "hole 13 is %.2f px", total);
  MapPt q0 = along_line(b, *a, *h, 0), q1 = along_line(b, *a, *h, 1);
  for (int k = 1; k <= 30; k++) {
    MapPt q = along_line(b, *a, *h, k / 30.0f), qp = along_line(b, *a, *h, (k - 1) / 30.0f);
    CHECK(std::hypot(q.x - qp.x, q.y - qp.y) <= total / 30.0f + 1e-3f, "step %d too long", k);
  }
  CHECK(std::fabs(q0.x - 2.784f) < 0.01f && std::fabs(q1.y - 14.471f) < 0.01f, "line ends");

  // Painted: the leader at the tee is a 2x2 gold dot at (3, 12), and the pin
  // on 13's green is red at (28, 14).
  Frame f(128, 64);
  paint_course_map(f.c, b, *a);
  MapGolfer g{13, 0.0f, 0, false, true};
  size_t n = draw_course_dots(f.c, b, *a, &g, 1, 0);
  CHECK(n == 1, "%zu dots", n);
  for (int y = 12; y <= 13; y++)
    for (int x = 3; x <= 4; x++) CHECK(f.at(x, y) == map_565(kMapGold), "gold at (%d, %d)", x, y);
  CHECK(f.at(28, 14) == map_565(kMapFlag), "pin on 13");
  CHECK(f.c.dropped == 0, "dots off the panel");
}

static void test_tiles_paint() {
  static const uint8_t kPars[18] = {4, 5, 4, 3, 4, 3, 4, 5, 4, 4, 4, 3, 5, 4, 5, 3, 4, 4};
  static const uint16_t kYards[18] = {445, 585, 350, 240, 495, 180, 450, 570, 460,
                                      495, 520, 155, 545, 440, 550, 170, 440, 465};
  const PackedCourse *a = find_course("augusta");
  for (int w : {128, 64}) {
    for (int real = 0; real < 2; real++) {
      Frame f(w, 64);
      TileLayout l = tile_layout(w, 64);
      if (real && a)
        paint_tiles_packed(f.c, l, *a);
      else
        paint_tiles_gen(f.c, l, kPars, kYards, 2026);
      CHECK(f.c.dropped == 0, "%d %s tiles: %u writes off the panel", w, real ? "real" : "made up", f.c.dropped);
      Rect r[18];
      for (int i = 0; i < 18; i++) {
        MapPx o = tile_origin(l, i);
        r[i] = {o.x, o.y, o.x + l.tile_w - 2, o.y + l.tile_h - 2};
      }
      CHECK(changed_outside(f, r, 18) == 0, "%d %s tiles painted outside their tiles", w, real ? "real" : "made up");
      for (int i = 0; i < 18; i++) {
        // Every tile is painted edge to edge, has a green, and its pin is in
        // the top half (green at the top) and its tee in the bottom third.
        int blank = 0, flag_y = -1, tee_y = -1;
        for (int y = r[i].y0; y <= r[i].y1; y++)
          for (int x = r[i].x0; x <= r[i].x1; x++) {
            blank += f.at(x, y) == kSentinel;
            if (f.at(x, y) == map_565(kMapFlag)) flag_y = y - r[i].y0;
            if (f.at(x, y) == map_565(kMapTee)) tee_y = y - r[i].y0;
          }
        CHECK(blank == 0, "%d tile %d: %d unpainted", w, i + 1, blank);
        CHECK(count_colour(f, kMapGreen, r[i]) > 0, "%d %s tile %d has no green", w, real ? "real" : "made up", i + 1);
        CHECK(flag_y >= 0 && flag_y < (l.tile_h - 1) / 2, "%d %s tile %d pin row %d", w, real ? "real" : "made up",
              i + 1, flag_y);
        CHECK(tee_y >= (l.tile_h - 1) * 2 / 3, "%d %s tile %d tee row %d", w, real ? "real" : "made up", i + 1, tee_y);
      }
      // The gaps between tiles are left for the page (dark there).
      int gap = 0;
      for (int y = kMapHeader; y < 64; y++) gap += f.at(l.x0 + l.tile_w - 1, y) != kSentinel;
      CHECK(gap == 0, "%d: %d px painted in the gap after tile 1", w, gap);
    }
  }
}

static void test_dots() {
  TileLayout l = tile_layout(128, 64);
  const PackedCourse *a = find_course("augusta");
  if (!a) return;
  MapBox b = course_box(128, 64, a->aspect_milli);

  // Nobody: nothing painted on the tiles; on the map only the 18 pins.
  {
    Frame f(128, 64);
    CHECK(draw_tile_dots(f.c, l, nullptr, 0, 0) == 0, "empty tiles");
    MapGolfer none[1] = {};
    CHECK(draw_tile_dots(f.c, l, none, 0, 0) == 0, "zero golfers");
    int painted = 0;
    for (uint16_t p : f.px) painted += p != kSentinel;
    CHECK(painted == 0, "%d px for no golfers", painted);
    CHECK(draw_course_dots(f.c, b, *a, nullptr, 0, 0) == 0, "empty map");
    painted = 0;
    for (uint16_t p : f.px) painted += p != kSentinel;
    CHECK(painted <= 18 && painted > 0, "only pins: %d px", painted);
  }

  // Thirty golfers, leaderboard order. Hole 7 has five: the 3rd, 9th, 15th,
  // 21st and 27th (i % 6 == 2), the 27th followed. One is done (thru 18) and
  // one hasn't teed off.
  MapGolfer g[30];
  int on_hole[19] = {};
  for (int i = 0; i < 30; i++) {
    int hole = (i % 6 == 2) ? 7 : 1 + (i * 5) % 18;
    if (hole == 7 && i % 6 != 2) hole = 8;
    g[i] = MapGolfer{static_cast<uint8_t>(hole), (i % 10) / 10.0f, 0, false, i == 0};
  }
  g[26].followed = true;
  g[26].colour = 0x78C8FF;
  g[29].hole = static_cast<uint8_t>(hole_from_thru(18, true));  // finished
  g[28].hole = static_cast<uint8_t>(hole_from_thru(0, false));  // not out yet
  CHECK(g[29].hole == 0 && g[28].hole == 0, "finished and waiting have no hole");
  for (int i = 0; i < 30; i++) on_hole[g[i].hole]++;
  CHECK(on_hole[7] == 5, "hole 7 has %d", on_hole[7]);
  size_t want_tiles = 0, want_map = 0;
  for (int n = 1; n <= 18; n++) {
    want_tiles += on_hole[n] < kTileSlots ? on_hole[n] : kTileSlots;
    want_map += on_hole[n];
  }
  CHECK(want_map == 28, "28 on the course, %zu", want_map);

  for (uint32_t ms : {0u, 400u}) {
    Frame f(128, 64);
    size_t n = draw_tile_dots(f.c, l, g, 30, ms);
    CHECK(n == want_tiles, "tiles: %zu dots, want %zu", n, want_tiles);
    CHECK(f.c.dropped == 0, "tile dots off the panel");
    // The followed golfer is 27th but takes hole 7's first slot, 2x2, in
    // their colour at 0 ms and white at 400 ms. Hole 7's tile is at x 85 on
    // the top row: x = 85 + 1 + 0 + 1 = 87, and 0.6 of the way up
    // y = 8 + 25 - int(0.6 * 23) = 20.
    MapPx d = tile_dot(l, 7, 0.6f, 0);
    CHECK(d.x == 87 && d.y == 20, "followed dot at (%d, %d)", d.x, d.y);
    uint16_t want = map_565(ms == 0 ? 0x78C8FFu : kMapBlinkOff);
    for (int y = 0; y < 2; y++)
      for (int x = 0; x < 2; x++) CHECK(f.at(d.x + x, d.y + y) == want, "followed blink at %u ms", ms);
    // Slots 1 and 2 go to the 3rd and 9th; the 15th and 21st don't fit.
    MapPx s1 = tile_dot(l, 7, g[2].frac, 1), s2 = tile_dot(l, 7, g[8].frac, 2);
    CHECK(f.at(s1.x, s1.y) == map_565(kMapDot) && f.at(s2.x, s2.y) == map_565(kMapDot), "hole 7 others");
    // The leader is gold, 2x2, on their tile.
    MapPx ld = tile_dot(l, g[0].hole, g[0].frac, 0);
    CHECK(f.at(ld.x, ld.y) == map_565(kMapGold) && f.at(ld.x + 1, ld.y + 1) == map_565(kMapGold), "leader gold");
  }

  {
    Frame f(128, 64);
    paint_course_map(f.c, b, *a);
    size_t n = draw_course_dots(f.c, b, *a, g, 30, 0);
    CHECK(n == want_map, "map: %zu dots, want %zu", n, want_map);
    CHECK(f.c.dropped == 0, "map dots off the panel");
    Rect r{b.x, b.y, b.x + b.w - 1, b.y + b.h - 1};
    CHECK(changed_outside(f, &r, 1) == 0, "map dots outside the map");
  }

  // A golfer on 18: there while playing it, gone once finished.
  {
    Frame f(128, 64);
    MapGolfer last{static_cast<uint8_t>(hole_from_thru(17, true)), 0.5f, 0, false, false};
    CHECK(last.hole == 18 && draw_tile_dots(f.c, l, &last, 1, 0) == 1, "playing 18");
    MapPx d = tile_dot(l, 18, 0.5f, 0);
    CHECK(f.at(d.x, d.y) == map_565(kMapDot) && f.at(d.x + 1, d.y) == map_565(kMapDot), "dot on 18");
    Frame f2(128, 64);
    MapGolfer done{static_cast<uint8_t>(hole_from_thru(18, true)), 1.0f, 0, false, false};
    CHECK(draw_tile_dots(f2.c, l, &done, 1, 0) == 0 && draw_course_dots(f2.c, b, *a, &done, 1, 0) == 0,
          "finished: no dot");
  }
}

static void report_sizes() {
  size_t course_bytes = 0;
  const PackedCourse *a = find_course("augusta");
  if (a) {
    size_t pts = 0, refs = 0;
    int shapes = 0;
    for (int i = 0; i < a->hole_count; i++) {
      const PackedHole &h = a->holes[i];
      if (h.line_first + h.line_count > pts) pts = h.line_first + h.line_count;
      if (h.ref_first + h.ref_count > refs) refs = h.ref_first + h.ref_count;
      for (int r = 0; r < h.ref_count; r++)
        if (a->refs[h.ref_first + r] + 1 > shapes) shapes = a->refs[h.ref_first + r] + 1;
    }
    (void) pts;
    course_bytes = refs + shapes * sizeof(PackedShape) + a->hole_count * sizeof(PackedHole);
  }
  std::printf("course map sizes: frame buffer 128x64 %zu B, 64x64 %zu B; GenHole %zu B on the stack; "
              "Augusta holes+shapes+refs %zu B (points are in golf_holes.h)\n",
              static_cast<size_t>(128 * 64 * 2), static_cast<size_t>(64 * 64 * 2), sizeof(GenHole), course_bytes);
}

int main() {
  test_tile_index();
  test_64_layout();
  test_bigger_layouts();
  test_course_box();
  test_hole_and_time();
  test_real_map_inside();
  test_augusta_13_tee();
  test_tiles_paint();
  test_dots();
  report_sizes();
  std::printf("golf course map: %ld checks, %ld failures\n", checks, failures);
  return failures ? 1 : 0;
}
