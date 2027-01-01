// Host tests for the Flights page's radar with one plane or the closest few
// (components/gameday/flights_scope.h) at each screen size. Build with `make`
// in tests/.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "flights_scene_fixture.h"
#include "flights_scope.h"

using namespace fltest;

static const int kSizes[5][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};

static float rnd(float lo, float hi) { return lo + (hi - lo) * (float) (rand() % 10001) / 10000.0f; }

// `n` planes at random, nearest first, as a read has them. A `spread` under 1
// packs them around one spot.
static void crowd(Scene &sc, int n, float spread) {
  static const char *const kCalls[] = {"SWA1555A", "N5NR", "AAL2253", "EJA926", "", "GLF4"};
  static const char *const kTypes[] = {"B737", "C172", "B77W", "EC35", "", "E75L", "A388"};
  scene(sc);
  sc.sky.n = 0;
  for (int i = 0; i < n; i++) {
    const float x = 6 * (1 - spread) + rnd(-15, 15) * spread, y = 4 * (1 - spread) + rnd(-15, 15) * spread;
    Plane p = plane(kCalls[rand() % 6], kTypes[rand() % 7], std::min(16.0f, std::hypot(x, y)),
                    fl_wrap360(std::atan2(x, y) * 57.29578f), rnd(0, 359), rand() % 41000, rnd(60, 600),
                    (int16_t) (rand() % 2000 - 1000));
    snprintf(p.hex, sizeof(p.hex), "a%05x", (unsigned) i & 0xFFFFF);
    if (rand() % 8 == 0)
      p.track = NAN;
    if (rand() % 10 == 0)
      p.alt_ft = kAltUnknown;
    p.emergency = rand() % 12 == 0;
    sc.sky.p[sc.sky.n++] = p;
  }
  std::stable_sort(sc.sky.p, sc.sky.p + n, [](const Plane &a, const Plane &b) { return a.dist_km < b.dist_km; });
  sc.s.card = (uint8_t) (rand() % n);
}

// Every text whole on the screen and none over another. With `d`, none over
// the radar either; the 128x128 screen puts names there.
static bool words_fit(const F1Frame &f, const flt::Dial *d) {
  static const int kCell[4][2] = {{5, 8}, {6, 12}, {8, 16}, {16, 32}};
  int box[kF1Texts][4];
  for (int i = 0; i < f.nt; i++) {
    const F1Text &t = f.t[i];
    const int n = (int) strlen(t.s);
    int *b = box[i];
    b[0] = t.x;
    b[1] = t.y;
    b[2] = t.x + n * kCell[(int) t.font][0] + (n - 1) * t.space;
    b[3] = t.y + kCell[(int) t.font][1];
    bool ok = n > 0 && b[0] >= 0 && b[1] >= 0 && b[2] <= f.w && b[3] <= f.h;
    for (int j = 0; j < i; j++)
      ok = ok && (b[0] >= box[j][2] || b[2] <= box[j][0] || b[1] >= box[j][3] || b[3] <= box[j][1]);
    if (d != nullptr) {
      const int nx = std::max(b[0], std::min(d->cx, b[2] - 1)), ny = std::max(b[1], std::min(d->cy, b[3] - 1));
      ok = ok && (nx - d->cx) * (nx - d->cx) + (ny - d->cy) * (ny - d->cy) > d->r * d->r;
    }
    if (!ok) {
      printf("  %dx%d: \"%s\" at %d,%d\n", f.w, f.h, t.s, t.x, t.y);
      return false;
    }
  }
  return true;
}

static void check_planes_apart() {
  for (int round = 0; round < 4000; round++) {
    Scene sc;
    crowd(sc, 1 + rand() % (int) kSkyMax, round % 3 == 0 ? 0.15f : round % 3 == 1 ? 0.5f : 1.0f);
    for (const auto &k : kSizes) {
      F1Frame f = frame(k[0], k[1]);
      const flt::Dial d = flt::dial_for(f);
      flt::Mark m[kSkyMax];
      flt::marks(sc.s, d, m);
      bool apart = true, inside = true, sized = true;
      for (int i = 0; i < sc.sky.n; i++) {
        if (m[i].len <= 0)
          continue;
        inside = inside && std::hypot(m[i].x, m[i].y) <= d.r + 0.01f;
        sized = sized && (m[i].len == flt::kDot || m[i].len >= flt::kLeast);
        for (int j = 0; j < i; j++)
          if (m[j].len > 0)
            apart = apart && flt::gap_of(m[i], m[j]) >= (m[i].len + m[j].len) / 2 - 0.02f;
      }
      CHECK(apart);
      CHECK(inside);
      CHECK(sized);
      CHECK(m[sc.s.card].len > 0);  // the look's plane is always there
      if (std::isfinite(sc.sky.p[sc.s.card].track))
        CHECK(m[sc.s.card].len > d.len);  // and the biggest
    }
  }
}

// Two heavy planes side by side, as drawn: no pixel is in both.
static void check_heavy_apart() {
  static uint16_t one[256 * 128];
  for (const auto &k : kSizes)
    for (float km = 3.0f; km < 9; km += 0.5f) {
      Scene sc;
      scene(sc, 2);
      for (int i = 0; i < 2; i++) {
        sc.sky.p[i] = plane("UAL1", "B77W", i * km, 90, 90, 9000, 300, 0);
        snprintf(sc.sky.p[i].hex, sizeof(sc.sky.p[i].hex), "a0000%d", i);
      }
      F1Frame f = frame(k[0], k[1]);
      const flt::Dial d = flt::dial_for(f);
      flt::Mark m[kSkyMax];
      flt::marks(sc.s, d, m);
      CHECK(m[1].len <= flt::kDot || (m[0].len + m[1].len) / 2 <= m[1].x - m[0].x + 0.02f);
      if (m[1].len <= flt::kDot)
        continue;
      auto alone = [&](int i) {
        f = frame(k[0], k[1]);
        flt::icon(f, d.cx + lroundf(m[i].x), d.cy + lroundf(m[i].y), sc.sky.p[i], kFlGold, m[i].len / flt::kHeavy, 0);
      };
      alone(0);
      memcpy(one, g_px, sizeof(one));
      alone(1);
      int both = 0;
      for (int i = 0; i < f.w * f.h; i++)
        both += one[i] != 0 && g_px[i] != 0;
      CHECK(both <= 2);  // a nose on a tail, by rounding
    }
}

// A plane with nothing near it is where it is, at full size: 2.0 / 16.09 * 30
// is 3.7 pixels north.
static void check_places() {
  Scene sc;
  scene(sc, 1);
  F1Frame f = frame(128, 64);
  const flt::Dial d = flt::dial_for(f);
  flt::Mark m[kSkyMax];
  flt::marks(sc.s, d, m);
  CHECK(std::fabs(m[0].x) < 0.01f && std::fabs(m[0].y + 3.73f) < 0.01f);
  CHECK(m[0].len == d.big);
  flt::tidy(f, sc.s);
  CHECK(px(f, 31, 28) != 0);
}

// The rings and the sweep worked out pixel by pixel, which dial() has to match.
static void plain_scope(F1Frame &f, int cx, int cy, float rx, float ry, int rings, uint32_t ms, int y0, int y1, int x0, int x1, bool sweep = true) {
  const float a = fmodf(ms / 4000.0f, 1.0f) * 360.0f;
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
    const float u = (x - cx) / rx, v = (y - cy) / ry, d = sqrtf(u * u + v * v);
    if (d > 1.0f + 0.5f / ry) continue;
    uint32_t c = 0;
    if (sweep && d <= 1.0f) {
      const float b = fl_wrap360(atan2f(u, -v) / kFlRadPerDeg), behind = fl_wrap360(a - b);
      if (behind < 80) { const float k = 1 - behind / 80; c = flt::mix(0, 0x0E5A66, k * k * 0.95f); }
    }
    for (int q = 1; q <= rings; q++) {
      const float want = (float) q / rings;
      // distance to the ring in pixels, along the gradient
      const float gx = u / rx, gy = v / ry, g = sqrtf(gx * gx + gy * gy) / (d > 0.001f ? d : 0.001f);
      if (fabsf(d - want) / (g > 0 ? g : 1) <= 0.5f) c = flt::mix(c, q == rings ? 0x2C4460 : 0x1E3048, 0.85f);
    }
    if (c) f1_px(f, x, y, c);
  }
}

// dial() draws the rings and the sweep as the plain way does.
static void check_dial() {
  static uint16_t was[256 * 128];
  for (const auto &k : kSizes)
    for (uint32_t ms : {0u, 700u, 1900u, 3300u, 123456u}) {
      F1Frame f = frame(k[0], k[1]);
      const flt::Dial d = flt::dial_for(f);
      plain_scope(f, d.cx, d.cy, d.r, d.r, 2, ms, 0, f.h - 1, 0, f.w - 1);
      memcpy(was, g_px, sizeof(was));
      f = frame(k[0], k[1]);
      flt::dial(f, d, ms);
      int off = 0;
      for (int i = 0; i < f.w * f.h; i++)
        off += was[i] != g_px[i];
      // A pixel on the sweep's edge or a ring's may round the other way
      if (off > d.r)
        printf("  %dx%d at %u ms: %d pixels differ\n", k[0], k[1], (unsigned) ms, off);
      CHECK(off <= d.r);
    }
}

static void check_words() {
  for (int round = 0; round < 3000; round++) {
    Scene sc;
    crowd(sc, 1 + rand() % (int) kSkyMax, 1.0f);
    if (round % 2)
      sc.s.route = nullptr;
    if (round % 3)
      sc.s.cpa = Cpa{};
    sc.s.metric = round % 5 == 0;
    sc.s.quiet = round % 4 == 0;
    sc.s.radius = sc.s.metric ? "100 km" : "10 mi";
    for (const auto &k : kSizes)
      for (bool closest : {false, true}) {
        F1Frame f = frame(k[0], k[1]);
        flt::radar_with(f, sc.s, closest);
        const flt::Dial d = flt::dial_for(f);
        CHECK(f.nt < kF1Texts);
        CHECK(words_fit(f, k[1] == 128 ? nullptr : &d));
        if (k[1] == 128) {  // the corners alone, without the names on the radar
          fl_frame_clear(f);
          if (sc.s.quiet)
            flt::quiet_words(f, sc.s);
          else if (closest)
            flt::few(f, sc.s);
          else
            flt::full(f, sc.s);
          CHECK(words_fit(f, &d));
        }
        CHECK(text(f, plane_label(sc.sky.p[sc.s.card])) != nullptr);
      }
  }
}

static void check_lists() {
  Scene sc;
  scene(sc);
  sc.s.card = 2;  // N5NR, then the nearest two
  F1Frame f = frame(128, 64);
  flt::list(f, sc.s);
  const F1Text *a = text(f, "N5NR"), *b = text(f, "SWA1555"), *c = text(f, "JTL939");
  CHECK(a && b && c && a->y < b->y && b->y < c->y);
  CHECK(a && a->rgb == kFlGold);
  CHECK(text(f, "EJA926") == nullptr);
  CHECK(text(f, "6mi") != nullptr);  // 9.7 km
  sc.s.metric = true;
  flt::list(f, sc.s);
  CHECK(text(f, "10km") != nullptr);
  CHECK(text(f, "6mi") == nullptr);
  f = frame(64, 64);
  flt::list(f, sc.s);
  CHECK(text(f, "N5NR") && text(f, "SWA1555") && !text(f, "JTL939"));
}

// A quiet sky says so, whichever side is picked.
static void check_quiet() {
  Scene sc;
  scene(sc);
  sc.s.quiet = true;
  sc.s.radius = "50 mi";
  for (const auto &k : kSizes)
    for (bool closest : {false, true}) {
      F1Frame f = frame(k[0], k[1]);
      flt::radar_with(f, sc.s, closest);
      CHECK(text(f, "Quiet") != nullptr);
      CHECK(text(f, "SWA1555") != nullptr);
      CHECK(text(f, "JTL939") == nullptr || k[1] == 128);  // only a name on the big radar
    }
}

int main() {
  srand(7);
  check_heavy_apart();
  check_places();
  check_planes_apart();
  check_dial();
  check_words();
  check_lists();
  check_quiet();
  return done("test_flights_scope");
}
