// Each Grand Prix's own outline on the F1 track map (f1_circuits.h, built
// by scripts/build_f1_circuits.py from OpenStreetMap): the weekend's
// circuit id picks it, an unknown one keeps the generic shape, and every
// circuit draws as one closed loop inside the track map's box at 128x64
// and 64x64, run the way the cars run.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "f1_circuits.h"
#include "racing.h"
#include "racing_page.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

#define CHECK_EQ(a, b)                                                         \
  do {                                                                         \
    checks++;                                                                  \
    auto va = (a);                                                             \
    auto vb = (b);                                                             \
    if (!(va == vb)) {                                                         \
      failures++;                                                              \
      std::ostringstream os;                                                   \
      os << va << " != " << vb;                                                \
      printf("FAIL %s:%d: %s: %s\n", __FILE__, __LINE__, #a, os.str().c_str()); \
    }                                                                          \
  } while (0)

struct StrSource : WxSource {
  explicit StrSource(const std::string &s) : s(s) {}
  int read() override { return i < s.size() ? (unsigned char) s[i++] : -1; }
  size_t readBytes(char *dst, size_t n) override {
    size_t k = std::min(n, s.size() - i);
    memcpy(dst, s.data() + i, k);
    i += k;
    return k;
  }
  const std::string &s;
  size_t i{0};
};

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// 2026-11-29 16:30 UTC: lap 20 or so of the Qatar race.
static const int64_t kRaceNow = 1795969800;

// The calendar's circuits by ESPN id, and which run anticlockwise: from
// scripts/data/f1/circuits.json's `direction`, which the OpenStreetMap
// build took from each circuit's race direction, not from this code.
static const uint32_t kIds[] = {601, 619,  618, 603, 4069, 4243, 608, 606, 5826, 779, 611,  616, 613, 1102,
                                615, 605,  607, 602, 740,  609,  782, 617, 4250, 4211, 744, 1125, 614};
static const uint32_t kAnticlockwise[] = {4069, 4243, 607, 609, 617, 4250, 744, 614};

static bool anticlockwise(uint32_t id) {
  for (uint32_t a : kAnticlockwise)
    if (a == id)
      return true;
  return false;
}

static uint16_t g_px[128 * 64];

struct Box {
  int x0, y0, w, h;
};

// The track scene with no cars: the circuit and its start/finish pixel.
static Box draw_track(int w, const F1Outline &o, F1PageState &ps) {
  memset(g_px, 0, sizeof(g_px));
  F1Frame f;
  f.w = w;
  f.h = 64;
  f.px = g_px;
  F1Race r;
  F1Weekend wk;
  F1Director d;
  F1PageIn in;
  in.race = &r;
  in.weekend = &wk;
  in.dir = &d;
  in.outline = o;
  in.live = true;
  in.session = "RACE";
  espn::detail::f1_track_scene(f, in, ps);
  // The boxes f1_track_scene fits the circuit in
  return w >= 128 ? Box{1, 1, 62, 62} : Box{1, 10, 62, 53};
}

static bool lit(int w, int x, int y) { return x >= 0 && y >= 0 && x < w && y < 64 && g_px[y * w + x] != 0; }

static void test_lookup() {
  // The recorded Qatar weekend names its circuit, and it has its own outline
  F1Weekend w;
  std::string doc = slurp("fixtures/f1/weekend_qatar_race.json");
  StrSource src(doc);
  CHECK(parse_f1_weekend_from(src, kRaceNow, w));
  CHECK_EQ(w.circuit, 4211u);
  const F1Outline q = f1_circuit_outline(w.circuit);
  const F1Outline gen = f1_generic_outline();
  CHECK(q.pt != gen.pt);
  CHECK(q.n >= 3);
  // Every calendar circuit is there, each with its own points
  CHECK_EQ(sizeof(kF1Circuits) / sizeof(kF1Circuits[0]), sizeof(kIds) / sizeof(kIds[0]));
  std::set<const void *> seen;
  for (uint32_t id : kIds) {
    const F1Outline o = f1_circuit_outline(id);
    CHECK(o.pt != gen.pt);
    CHECK(o.n >= 3 && o.n <= kF1TrackPts);
    seen.insert((const void *) o.pt);
  }
  CHECK_EQ(seen.size(), sizeof(kIds) / sizeof(kIds[0]));
  // No circuit id yet, or a venue the data doesn't have: the generic shape
  for (uint32_t id : {0u, 1u, 600u, 9999u, 0xFFFFFFFFu}) {
    const F1Outline o = f1_circuit_outline(id);
    CHECK(o.pt == gen.pt);
    CHECK_EQ((int) o.n, (int) gen.n);
  }
}

static void test_direction() {
  // Screen y points down, so a loop that runs clockwise on the panel has a
  // positive shoelace sum.
  for (uint32_t id : kIds) {
    const F1Outline o = f1_circuit_outline(id);
    long s = 0;
    for (uint8_t i = 0; i < o.n; i++) {
      const uint8_t j = (uint8_t) ((i + 1) % o.n);
      s += (long) o.pt[i][0] * o.pt[j][1] - (long) o.pt[j][0] * o.pt[i][1];
    }
    const bool cw = s > 0;
    if (cw == anticlockwise(id))
      printf("  circuit %u runs the wrong way\n", (unsigned) id);
    CHECK_EQ(cw, !anticlockwise(id));
  }
}

static void test_drawn() {
  std::vector<std::vector<uint16_t>> pics;
  for (int w : {64, 128}) {
    for (uint32_t id : kIds) {
      F1PageState ps;
      const F1Outline o = f1_circuit_outline(id);
      const Box b = draw_track(w, o, ps);
      int minx = 999, maxx = -1, miny = 999, maxy = -1, n = 0;
      bool inside = true;
      for (int y = 0; y < 64; y++)
        for (int x = 0; x < w; x++)
          if (lit(w, x, y)) {
            n++;
            minx = x < minx ? x : minx;
            maxx = x > maxx ? x : maxx;
            miny = y < miny ? y : miny;
            maxy = y > maxy ? y : maxy;
            if (x < b.x0 || y < b.y0 || x >= b.x0 + b.w || y >= b.y0 + b.h)
              inside = false;
          }
      if (!inside)
        printf("  circuit %u at %dx64 leaves its box\n", (unsigned) id, w);
      CHECK(inside);
      // It fills its box one way: the fit scales to the tighter side
      const bool fills = maxx - minx + 1 == b.w || maxy - miny + 1 == b.h;
      if (!fills)
        printf("  circuit %u at %dx64 is %dx%d in a %dx%d box\n", (unsigned) id, w, maxx - minx + 1, maxy - miny + 1,
               b.w, b.h);
      CHECK(fills);
      // One loop: every lit pixel reachable from the start/finish pixel
      int sx, sy;
      ps.fit.at(0, sx, sy);
      CHECK_EQ(g_px[sy * w + sx], f1_565(kF1Grey));
      CHECK_EQ(sx, (int) std::lround(ps.fit.x[0]));
      CHECK_EQ(sy, (int) std::lround(ps.fit.y[0]));
      std::vector<char> seen(128 * 64, 0);
      std::vector<int> todo{sy * w + sx};
      seen[sy * w + sx] = 1;
      int reached = 0;
      while (!todo.empty()) {
        const int p = todo.back();
        todo.pop_back();
        reached++;
        const int px = p % w, py = p / w;
        for (int dy = -1; dy <= 1; dy++)
          for (int dx = -1; dx <= 1; dx++)
            if (lit(w, px + dx, py + dy) && !seen[(py + dy) * w + px + dx]) {
              seen[(py + dy) * w + px + dx] = 1;
              todo.push_back((py + dy) * w + px + dx);
            }
      }
      if (reached != n)
        printf("  circuit %u at %dx64: %d of %d pixels joined\n", (unsigned) id, w, reached, n);
      CHECK_EQ(reached, n);
      // A car anywhere on the lap sits on the drawn circuit
      int off = 0;
      for (int k = 0; k < 500; k++) {
        int x, y;
        ps.fit.at(k / 500.0f, x, y);
        bool near = false;
        for (int dy = -1; dy <= 1 && !near; dy++)
          for (int dx = -1; dx <= 1 && !near; dx++)
            near = lit(w, x + dx, y + dy);
        off += near ? 0 : 1;
      }
      CHECK_EQ(off, 0);
      if (w == 64)
        pics.emplace_back(g_px, g_px + 64 * 64);
    }
  }
  // No two circuits draw the same picture
  std::set<std::vector<uint16_t>> distinct(pics.begin(), pics.end());
  CHECK_EQ(distinct.size(), pics.size());
}

int main() {
  test_lookup();
  test_direction();
  test_drawn();
  printf("test_f1_circuits: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
