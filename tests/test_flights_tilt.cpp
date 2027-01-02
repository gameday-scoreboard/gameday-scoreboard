// Host tests for the Flights page's tilted radar (components/gameday/flights_tilt.h)
// at each screen size. Build with `make` in tests/.
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

#include "flights_scene_fixture.h"
#include "flights_looks.h"

using namespace fltest;

// Each screen, its radar's middle and half its width and height, the most a
// stem goes up, and the first row or column the words have to themselves.
struct Screen {
  int w, h, cx, cy;
  double rx, ry;
  int lift, words_y, words_x;
};
static const Screen kScreens[5] = {
    {64, 64, 32, 29, 31, 15, 13, 46, 64},      {128, 64, 64, 33, 62, 19, 17, 55, 128},
    {192, 64, 59, 41, 57, 20, 20, 64, 118},    {256, 64, 80, 41, 78, 20, 20, 64, 160},
    {128, 128, 64, 75, 63, 44, 24, 128, 128},
};

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static F1Frame draw(const Screen &k, const FlScene &s) {
  F1Frame f = frame(k.w, k.h);
  fl_draw_look(FlLook::TILT, f, s);
  return f;
}

static bool says(const F1Frame &f, const char *s) {
  for (uint8_t i = 0; i < f.nt; i++)
    if (strcmp(f.t[i].s, s) == 0)
      return true;
  return false;
}

// Every text whole on the screen, none over another, and none of the words
// over the radar. Boxes from the fonts' cells: 5x8, 6x12, 8x16.
static bool tidy(const F1Frame &f, const Screen &k) {
  static const int kCell[4][2] = {{5, 8}, {6, 12}, {8, 16}, {16, 32}};
  int box[kF1Texts][4];
  for (int i = 0; i < f.nt; i++) {
    const F1Text &t = f.t[i];
    const int n = (int) strlen(t.s);
    int *b = box[i];
    b[0] = t.x, b[1] = t.y;
    b[2] = t.x + n * kCell[(int) t.font][0] + (n - 1) * t.space, b[3] = t.y + kCell[(int) t.font][1];
    bool ok = b[0] >= 0 && b[1] >= 0 && b[2] <= f.w && b[3] <= f.h;
    const bool on_radar = b[1] < k.words_y && b[0] < k.words_x;
    if (on_radar)  // only a name, on the two sizes that have them, and all of it on the radar
      ok = ok && (k.h == 128 || k.w == 256) && b[2] <= k.words_x && b[3] <= k.words_y;
    for (int j = 0; j < i; j++)
      ok = ok && (b[0] >= box[j][2] || b[2] <= box[j][0] || b[1] >= box[j][3] || b[3] <= box[j][1]);
    if (!ok) {
      printf("  %dx%d: \"%s\" at %d,%d\n", f.w, f.h, t.s, t.x, t.y);
      return false;
    }
  }
  return true;
}

// The gold plane's foot on the ground and its body over it. SWA1555 is 2.0 of
// 16.09 km north, at 1,875 ft: 2 + sqrt(1875 / 12000) * (lift - 2) pixels up,
// which is 0.3953 of the way.
static void test_height() {
  for (const Screen &k : kScreens) {
    Scene sc;
    scene(sc, 1);
    F1Frame f = draw(k, sc.s);
    const int foot = (int) std::lround(k.cy - 2.0 / 16.09 * (k.ry - 1));
    const int up = 2 + (int) std::lround(0.3953 * (k.lift - 2));
    CHECK(px(f, k.cx, foot) != 0);
    CHECK((px(f, k.cx, foot - up) >> 11) > 20);  // the body, gold going to white
    // At 12,000 ft and over, all the way up, on every size
    sc.sky.p[0].alt_ft = 36000;
    f = draw(k, sc.s);
    CHECK((px(f, k.cx, foot - k.lift) >> 11) > 20);
  }
}

// What each size says about a plane at 1,875 ft, climbing, 185 mph, 1.2 mi north.
static void test_words() {
  for (const Screen &k : kScreens) {
    Scene sc;
    scene(sc);
    sc.s.cpa = Cpa{};
    sc.s.cpa.secs = NAN;
    F1Frame f = draw(k, sc.s);
    CHECK(tidy(f, k));
    CHECK(says(f, "SWA1555"));
    CHECK(says(f, k.w == 64 ? "1.9k" : k.w == 128 ? "1,875ft" : "1,875 ft"));
    if (k.h == 128)
      CHECK(says(f, "185mph"));
    CHECK(says(f, k.h == 64 && k.w <= 128 ? "DAL>HOU" : "DAL > HOU"));
  }
  // 128x64 says the rest five seconds later, and the height again after that
  Scene sc;
  scene(sc);
  sc.s.cpa.secs = NAN;
  sc.s.ms = 5000;
  F1Frame f = draw(kScreens[1], sc.s);
  CHECK(tidy(f, kScreens[1]));
  CHECK(f.nt == 2 && strstr(f.t[1].s, "185mph 1.2mi") != nullptr);
  sc.s.ms = 10000;
  f = draw(kScreens[1], sc.s);
  CHECK(says(f, "1,875ft"));
}

// The longest words any plane brings, in both units, with a route and without,
// known height or not, overhead or not.
static void test_long_words() {
  for (const Screen &k : kScreens)
    for (int c = 0; c < 64; c++) {
      Scene sc;
      scene(sc);
      Plane &p = sc.sky.p[0];
      snprintf(p.call, sizeof(p.call), "SWA1555A");
      snprintf(p.reg, sizeof(p.reg), "N12345");
      p.gs_kt = 560;
      p.dist_km = 15.9f;
      p.alt_ft = c & 1 ? 41000 : kAltUnknown;
      p.ground = false;
      sc.s.metric = c & 2;
      if (c & 4)
        sc.s.route = nullptr;
      if (c & 8)
        p.reg[0] = '\0';
      if (!(c & 16))
        sc.s.cpa.secs = NAN;
      sc.s.ms = c & 32 ? 5000 : 0;
      CHECK(tidy(draw(k, sc.s), k));
    }
}

// The recorded Dallas read has a line of planes on approach. No plane that is
// drawn as a plane covers another: their middles are at least the two half
// lengths apart, less a wingtip, the height of each squashed to 0.75.
static void test_no_overlap() {
  Sky sky;
  std::string json = slurp("fixtures/flights_adsblol_point_dfw25.json");
  CHECK(parse_sky(json, 32.96f, -96.99f, 16.09f, sky));
  CHECK(sky.n > 5);
  for (const Screen &k : kScreens)
    for (int card = 0; card < sky.n; card++) {
      FlScene s;
      s.sky = &sky;
      s.card = (uint8_t) card;
      s.radius_km = 16.09f;
      s.radius = "10 mi";
      flt::TiltPlane o[kSkyMax];
      flt::tilt_place(s, {k.cx, k.cy, (float) k.rx, (float) k.ry, k.lift, k.words_y - 1, k.w == 64 ? 0.8f : 1.1f, 0}, o);
      int planes = 0;
      for (int i = 0; i < sky.n; i++) {
        planes += o[i].len > flt::kTiltLight;
        for (int j = 0; j < i; j++) {
          if (o[i].len <= flt::kTiltLight || o[j].len <= flt::kTiltLight)
            continue;
          const double dx = o[i].x - o[j].x, dy = (o[i].y - o[j].y) / 0.75;
          CHECK(std::sqrt(dx * dx + dy * dy) >= 0.85 * (o[i].len + o[j].len) / 2);
        }
      }
      CHECK(o[card].len > flt::kTiltLight);
      CHECK(planes * 2 >= sky.n);  // most still look like planes
      CHECK(tidy(draw(k, s), k));
    }
}

// 128x128: a plane at the edge of the radar, anywhere around it and at any
// height, is clear of the words in the corners and over its foot.
static void test_corners() {
  const Screen &k = kScreens[4];
  for (int deg = 0; deg < 360; deg += 3)
    for (int c = 0; c < 24; c++) {
      Scene sc;
      scene(sc, 1);
      Plane &p = sc.sky.p[0];
      snprintf(p.call, sizeof(p.call), "SWA1555A");
      p.brg_deg = (float) deg;
      p.dist_km = 16;
      p.alt_ft = c & 1 ? 41000 : c & 2 ? 100 : 5000;
      if (c & 4)
        sc.s.route = nullptr;
      if (!(c & 8))
        sc.s.cpa.secs = NAN;
      sc.s.quiet = c & 16;
      flt::TiltCorners words;
      flt::tilt_corner_words(words, sc.s);
      flt::TiltPlane o[kSkyMax];
      flt::tilt_place(sc.s, {k.cx, k.cy, (float) k.rx, (float) k.ry, k.lift, 127, 1.35f, 128, 0.86f}, o, &words);
      CHECK(o[0].y < o[0].gy);
      const double r = o[0].len / 2, ry = r * 0.86;
      for (int i = 0; i < words.n; i++) {
        const flt::TiltWord &w = words.w[i];
        CHECK(o[0].x + r < w.x0 || o[0].x - r > w.x1 || o[0].y + ry < w.y0 || o[0].y - ry > w.y1);
      }
      CHECK(tidy(draw(k, sc.s), k));
    }
}

// A plane at the near edge of the radar, on any heading, a heavy one too,
// stays above the words below it.
static void test_near_edge() {
  Scene sc;
  scene(sc, 1);
  Plane &p = sc.sky.p[0];
  snprintf(p.type, sizeof(p.type), "B77W");
  p.dist_km = 16.0f;
  p.alt_ft = kAltUnknown;
  for (const Screen &k : kScreens) {
    if (k.words_y >= k.h)
      continue;
    for (int track = 0; track < 360; track += 15)
      for (int brg = 120; brg <= 240; brg += 10) {
        p.track = (float) track;
        p.brg_deg = (float) brg;
        const F1Frame f = draw(k, sc.s);
        int under = 0;
        for (int y = k.words_y; y < k.h; y++)
          for (int x = 0; x < k.w; x++)
            under += px(f, x, y) != 0;
        CHECK(under <= 12);  // the climb arrow's
      }
  }
}

// The same spot, sixteen times: the look's plane stays, the rest are lights.
static void test_all_in_one_place() {
  Scene sc;
  scene(sc);
  for (int i = 0; i < (int) kSkyMax; i++)
    sc.sky.p[i] = sc.sky.p[0];
  sc.sky.n = kSkyMax;
  sc.s.card = 7;
  for (const Screen &k : kScreens) {
    flt::TiltPlane o[kSkyMax];
    flt::tilt_place(sc.s, {k.cx, k.cy, (float) k.rx, (float) k.ry, k.lift, k.words_y - 1, 1, 0}, o);
    for (int i = 0; i < (int) kSkyMax; i++)
      CHECK((o[i].len > flt::kTiltLight) == (i == 7));
    CHECK(tidy(draw(k, sc.s), k));
  }
}

// The sweep points north at 0 s and east at 1 s, and lights what it has passed.
static void test_sweep() {
  for (const Screen &k : kScreens) {
    Scene sc;
    scene(sc, 1);
    auto blue = [&](uint32_t ms, double u, double v) {
      sc.s.ms = ms;
      F1Frame f = draw(k, sc.s);
      return px(f, k.cx + (int) std::lround(u * k.rx), k.cy + (int) std::lround(v * k.ry)) & 31;
    };
    CHECK(blue(1000, 0.80, -0.1) > 4);  // just behind it
    CHECK(blue(1000, 0.80, 0.15) == 0);  // ahead
    CHECK(blue(3000, -0.80, 0.1) > 4);
    CHECK(blue(3000, -0.80, -0.15) == 0);
  }
}

// Nothing within the owner's distance: every size says so, and how far it looks.
static void test_quiet() {
  for (const Screen &k : kScreens)
    for (const char *far : {"50 mi", "80 km"})
      for (uint32_t ms : {0u, 5000u}) {
        Scene sc;
        scene(sc);
        snprintf(sc.sky.p[0].call, sizeof(sc.sky.p[0].call), "SWA1555A");
        sc.sky.p[0].dist_km = 70;
        sc.sky.p[0].alt_ft = 41000;
        sc.s.cpa = Cpa{};
        sc.s.quiet = true;
        sc.s.radius_km = 80.4672f;
        sc.s.radius = far;
        sc.s.metric = far[0] == '8';
        sc.s.ms = ms;
        F1Frame f = draw(k, sc.s);
        CHECK(tidy(f, k));
        const bool one_line = k.w <= 128 && k.h == 64;
        if (one_line && ms == 0) {
          CHECK(says(f, "SWA1555A"));
          continue;
        }
        CHECK(text(f, "Quiet") != nullptr);
        bool out = false;
        for (uint8_t i = 0; i < f.nt; i++)
          out = out || strstr(f.t[i].s, far) != nullptr;
        CHECK(out);
      }
}

int main() {
  test_quiet();
  test_height();
  test_words();
  test_long_words();
  test_no_overlap();
  test_near_edge();
  test_all_in_one_place();
  test_corners();
  test_sweep();
  return done("test_flights_tilt");
}
