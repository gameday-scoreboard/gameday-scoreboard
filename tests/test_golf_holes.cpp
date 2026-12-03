// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Golf hole art: the real holes packed from OpenStreetMap (golf_holes.h,
// made by scripts/build_golf_holes.py) and the holes made from par and yards
// (golf_hole_gen.h). Expected center line ends are read by hand from
// scripts/data/golf/augusta_osm.json. Build with `make` in tests/.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "golf_hole_gen.h"
#include "golf_holes.h"

using namespace golf;

static long checks = 0;
static long failures = 0;

#define CHECK(cond, ...)                         \
  do {                                           \
    checks++;                                    \
    if (!(cond)) {                               \
      failures++;                                \
      std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      std::printf(__VA_ARGS__);                  \
      std::printf("\n");                         \
    }                                            \
  } while (0)

static const PackedCourse *find_course(const char *key) {
  for (size_t i = 0; i < kCourseCount; i++) {
    const char *a = kCourses[i].key;
    const char *b = key;
    while (*a && *a == *b) a++, b++;
    if (*a == 0 && *b == 0) return &kCourses[i];
  }
  return nullptr;
}

static const PackedHole *find_hole(const PackedCourse &c, int n) {
  for (int i = 0; i < c.hole_count; i++)
    if (c.holes[i].number == n) return &c.holes[i];
  return nullptr;
}

// Half a step: the most a packed value may be off from the JSON.
static const float kTol = kPackStep * 0.5f + 1e-4f;

static void check_line_ends(const PackedCourse &c, int n, int par, float u0, float v0, float u1, float v1) {
  const PackedHole *h = find_hole(c, n);
  CHECK(h != nullptr, "hole %d is packed", n);
  if (!h) return;
  CHECK(h->par == par, "hole %d par %d, want %d", n, h->par, par);
  CHECK(h->line_count >= 2, "hole %d has a center line", n);
  const PackedPoint a = c.points[h->line_first];
  const PackedPoint b = c.points[h->line_first + h->line_count - 1];
  CHECK(std::fabs(unpack(a.x) - u0) <= kTol && std::fabs(unpack(a.y) - v0) <= kTol,
        "hole %d tee (%.4f, %.4f), want (%.4f, %.4f)", n, unpack(a.x), unpack(a.y), u0, v0);
  CHECK(std::fabs(unpack(b.x) - u1) <= kTol && std::fabs(unpack(b.y) - v1) <= kTol,
        "hole %d green (%.4f, %.4f), want (%.4f, %.4f)", n, unpack(b.x), unpack(b.y), u1, v1);
}

static void test_augusta() {
  const PackedCourse *c = find_course("augusta");
  CHECK(c != nullptr, "augusta is packed");
  if (!c) return;
  CHECK(c->hole_count == 18, "augusta has %d holes", c->hole_count);
  // From augusta_osm.json: hole 13 "Azalea" line [[0.04, 0.067], ...,
  // [0.3978, 0.1163]]; hole 1 "Tea Olive" [[0.5787, 0.96], ..., [0.903, 0.7906]];
  // hole 12 "Golden Bell" [[0.1442, 0.2907], [0.0876, 0.15]].
  check_line_ends(*c, 13, 5, 0.04f, 0.067f, 0.3978f, 0.1163f);
  check_line_ends(*c, 1, 4, 0.5787f, 0.96f, 0.903f, 0.7906f);
  check_line_ends(*c, 12, 3, 0.1442f, 0.2907f, 0.0876f, 0.15f);
  CHECK(c->aspect_milli == 1288, "aspect %u, want 1288", c->aspect_milli);

  // Every hole has exactly one green and one tee, and every outline it
  // refers to has 3 to 6 points (streams up to 10). Rae's Creek runs past
  // 11, 12 and 13, and 14 is the one hole at Augusta with no bunker.
  for (int i = 0; i < c->hole_count; i++) {
    const PackedHole &h = c->holes[i];
    int greens = 0, tees = 0, bunkers = 0, streams = 0;
    for (int k = 0; k < h.ref_count; k++) {
      const PackedShape &s = c->shapes[c->refs[h.ref_first + k]];
      switch (s.kind) {
        case ShapeKind::GREEN: greens++; break;
        case ShapeKind::TEE: tees++; break;
        case ShapeKind::BUNKER: bunkers++; break;
        case ShapeKind::STREAM: streams++; break;
        default: break;
      }
      if (s.kind == ShapeKind::STREAM)
        CHECK(s.count >= 2 && s.count <= 10, "hole %d stream has %d points", h.number, s.count);
      else
        CHECK(s.count >= 3 && s.count <= 6, "hole %d outline has %d points", h.number, s.count);
    }
    CHECK(greens == 1, "hole %d has %d greens", h.number, greens);
    CHECK(tees == 1, "hole %d has %d tees", h.number, tees);
    if (h.number >= 11 && h.number <= 13) CHECK(streams == 1, "hole %d has %d streams", h.number, streams);
    if (h.number == 14) CHECK(bunkers == 0, "hole 14 has %d bunkers", bunkers);
  }
}

// The other courses: 18 holes each, and one hole's par read by hand from its
// JSON in scripts/data/golf/.
static void check_course(const char *key, int hole, int par) {
  const PackedCourse *c = find_course(key);
  CHECK(c != nullptr, "%s is packed", key);
  if (!c) return;
  CHECK(c->hole_count == 18, "%s has %d holes", key, c->hole_count);
  const PackedHole *h = find_hole(*c, hole);
  CHECK(h != nullptr && h->par == par, "%s hole %d par %d, want %d", key, hole, h ? h->par : -1, par);
}

static void test_other_courses() {
  check_course("tpc_sawgrass", 17, 3);  // the island green
  check_course("shinnecock_hills", 7, 3);  // Redan
  check_course("royal_birkdale", 12, 3);
  check_course("aronimink", 17, 3);
}

static bool ellipse_inside(const GenEllipse &e) {
  return e.cu - e.ru >= -1e-6f && e.cu + e.ru <= 1 + 1e-6f && e.cv - e.rv >= -1e-6f && e.cv + e.rv <= 1 + 1e-6f;
}

static bool point_inside(const GenPoint &p) { return p.u >= 0 && p.u <= 1 && p.v >= 0 && p.v <= 1; }

static bool same(const GenHole &a, const GenHole &b) {
  if (a.path_len != b.path_len || a.bunker_count != b.bunker_count || a.water_count != b.water_count ||
      a.island != b.island || a.tree_count != b.tree_count)
    return false;
  for (int i = 0; i < a.path_len; i++)
    if (a.path[i].u != b.path[i].u || a.path[i].v != b.path[i].v) return false;
  for (int i = 0; i < a.bunker_count; i++)
    if (a.bunkers[i].cu != b.bunkers[i].cu || a.bunkers[i].cv != b.bunkers[i].cv) return false;
  for (int i = 0; i < a.tree_count; i++)
    if (a.trees[i].u != b.trees[i].u || a.trees[i].v != b.trees[i].v) return false;
  return a.green.cu == b.green.cu && a.green.cv == b.green.cv && a.cup.u == b.cup.u && a.cup.v == b.cup.v;
}

// Distance of p from the straight line through a and b.
static float off_chord(GenPoint p, GenPoint a, GenPoint b) {
  const float du = b.u - a.u, dv = b.v - a.v;
  const float len = std::sqrt(du * du + dv * dv);
  return std::fabs((p.u - a.u) * dv - (p.v - a.v) * du) / len;
}

static void test_generator() {
  // The same seed and hole give the same hole; another seed another hole.
  int differ = 0;
  for (uint32_t seed = 0; seed < 50; seed++) {
    for (int n = 1; n <= 18; n++) {
      const uint8_t par = 3 + (n % 3);
      const GenHole a = gen_hole(n, par, 420, seed);
      const GenHole b = gen_hole(n, par, 420, seed);
      CHECK(same(a, b), "seed %u hole %d is not deterministic", seed, n);
      if (!same(a, gen_hole(n, par, 420, seed + 1))) differ++;
    }
  }
  CHECK(differ > 850, "only %d of 900 holes change with the seed", differ);

  int islands = 0, short_par3s = 0, waters = 0;
  for (uint32_t seed = 0; seed < 200; seed++) {
    for (int par = 0; par <= 7; par++) {
      for (int yards : {0, 120, 155, 200, 450, 600, 65535}) {
        const GenHole h = gen_hole(1 + seed % 18, par, yards, seed);
        CHECK(h.par == par, "par kept as given");
        CHECK(h.shape_par >= 3 && h.shape_par <= 5, "par %d drawn as %d", par, h.shape_par);
        CHECK(h.path_len >= 2 && h.path_len <= GenHole::kMaxPath, "path has %d points", h.path_len);
        // Shapes stay inside the frame.
        bool inside = ellipse_inside(h.green) && point_inside(h.cup);
        for (int i = 0; i < h.path_len; i++) inside = inside && point_inside(h.path[i]);
        for (int i = 0; i < h.bunker_count; i++) inside = inside && ellipse_inside(h.bunkers[i]);
        for (int i = 0; i < h.water_count; i++) inside = inside && ellipse_inside(h.water[i]);
        for (int i = 0; i < h.tree_count; i++) inside = inside && point_inside(h.trees[i]);
        CHECK(inside, "seed %u par %d yards %d leaves the frame", seed, par, yards);
        // Tee left, green right.
        CHECK(h.path[0].u < 0.2f && h.path[h.path_len - 1].u > 0.75f, "tee left, green right");
        // The cup is on the green.
        const float gu = (h.cup.u - h.green.cu) / h.green.ru, gv = (h.cup.v - h.green.cv) / h.green.rv;
        CHECK(gu * gu + gv * gv <= 1.0f, "seed %u par %d cup off the green", seed, par);
        if (h.shape_par == 3) {
          // A par 3 has no dogleg and no fairway.
          CHECK(h.path_len == 2, "par 3 path has %d points", h.path_len);
          CHECK(h.fw_from > h.fw_to, "par 3 has a fairway");
          if (yards > 0 && yards <= 160) short_par3s++;
          if (h.island) islands++;
          CHECK(!h.island || (yards > 0 && yards <= 160), "island green on a %d yard hole", yards);
        } else {
          CHECK(!h.island, "island on a par %d", h.shape_par);
          CHECK(h.path_len == (h.shape_par == 4 ? 3 : 4), "par %d path has %d points", h.shape_par, h.path_len);
          // The bend is a real dogleg, not a straight line.
          float bend = 0;
          for (int i = 1; i < h.path_len - 1; i++)
            bend = std::fmax(bend, off_chord(h.path[i], h.path[0], h.path[h.path_len - 1]));
          CHECK(bend > 0.05f, "par %d seed %u bend only %.3f", h.shape_par, seed, bend);
        }
        if (h.water_count) waters++;
      }
    }
  }
  // An island green is rare: some, but not many, of the short par 3s.
  CHECK(islands > 0 && islands * 5 < short_par3s, "%d islands in %d short par 3s", islands, short_par3s);
  CHECK(waters > 0, "never any water");
}

int main() {
  test_augusta();
  test_other_courses();
  test_generator();
  std::printf("golf holes: %ld checks, %ld failures\n", checks, failures);
  return failures ? 1 : 0;
}
