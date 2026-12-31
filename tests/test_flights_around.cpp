// Host tests for the Flights page's All around you look
// (components/gameday/flights_around.h) at every screen size.
// Build with `make` in tests/.
#include <fstream>
#include <sstream>
#include <string>

#include "flights_around.h"
#include "flights_looks.h"
#include "flights_scene_fixture.h"

using namespace fltest;
using namespace espn::flt;

constexpr float kLat = 32.78f, kLon = -96.80f;  // the fixture's home, Dallas
// Dallas on December 30, 2026 (CST, six hours behind): sunset is 5:29 PM
constexpr int64_t kMidnight = 1798610400, kNoon = kMidnight + 12 * 3600, kSunset = kMidnight + 17 * 3600 + 29 * 60,
                  kLate = kMidnight + 22 * 3600;
static const int kSizes[5][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};

static F1Frame draw(const int *z, Scene &sc, float mid, int64_t utc, const ArPlace &place = {}) {
  sc.s.home_lat = kLat, sc.s.home_lon = kLon, sc.s.utc = utc;
  F1Frame f = frame(z[0], z[1]);
  ArView v;
  v.mid = mid;
  v.on = true;
  v.place = place;
  around_at(f, sc.s, v);
  return f;
}
static int red(uint16_t c) { return c >> 11; }
static int blue(uint16_t c) { return c & 31; }
static int light(uint16_t c) { return red(c) + (c >> 6 & 31) + blue(c); }

// The sky's light by the sun's height, not the hour.
static void test_light() {
  CHECK(ar_light(30).day == 1 && ar_light(30).glow == 0 && ar_light(30).stars == 0);
  CHECK(ar_light(-0.8f).glow > 0.9f && ar_light(-0.8f).stars == 0);
  CHECK(ar_light(-20).day == 0 && ar_light(-20).glow == 0 && ar_light(-20).stars == 1);
  // 5:29 PM is still night in one season's sky and full day in another's:
  // Dallas on June 21, 2026 (CDT, five hours behind)
  constexpr int64_t kJune = 1782018000 + 17 * 3600 + 29 * 60;
  CHECK(ar_light(fl_sun(kLat, kLon, kJune).up_deg).day == 1);
  CHECK(ar_light(fl_sun(kLat, kLon, kSunset).up_deg).day < 0.8f);
}

static ArTown town_at(const F1Frame &f, float mid, int x, const ArPlace &place = {}) {
  const float ppd = f.w / ar_fit(f).view;
  return ar_town(place, (ar_left(mid, ppd, f.w / 2) + x) % (int) lroundf(360 * ppd), ppd, f.h >= 128);
}
// The most red in the sky low down in the middle of the screen.
static int low_red(const F1Frame &f, float mid) {
  int most = 0;
  const int y = ar_fit(f).hz - 7;
  for (int x = f.w / 2 - 16; x < f.w / 2 + 16; x++)
    if (town_at(f, mid, x).up < 7) most = std::max(most, red(px(f, x, y)));
  return most;
}

// At sunset the sky is red low in the west, where the sun is, and not in the east.
static void test_sunset_side() {
  Scene sc;
  scene(sc);
  sc.sky.n = 1;
  for (const auto &z : kSizes) {
    const int west = low_red(draw(z, sc, 242, kSunset + 600), 242), east = low_red(draw(z, sc, 62, kSunset + 600), 62);
    CHECK(east > 0 && west > east + 6);
  }
}

static std::string g_map;
static AreaMap area(const char *name) {
  std::ifstream in(std::string("fixtures/area_map/") + name, std::ios::binary);
  std::stringstream all;
  all << in.rdbuf();
  g_map = all.str();
  AreaMap m;
  CHECK(m.read((const uint8_t *) g_map.data(), g_map.size()));
  return m;
}
static ArPlace place_of(const AreaMap *m, float lat, float lon) {
  FlScene s;
  s.map = m;
  s.home_lat = lat, s.home_lon = lon;
  ArPlace p;
  ar_look_round(p, s);
  return p;
}
// How many of 100 columns round the horizon are buildings.
static int built(const ArPlace &p) {
  int n = 0;
  for (int c = 0; c < 270; c++) n += ar_town(p, c, 0.75f, false).shade != kArHill;
  return n * 100 / 270;
}

// Hills in the country, buildings in the city, some of each at its edge, and
// hills while there is no map or no home.
static void test_place() {
  CHECK(built(ArPlace{}) == 0);
  CHECK(built(place_of(nullptr, kLat, kLon)) == 0);
  const AreaMap bay = area("n380w1225.gdam");
  CHECK(built(place_of(&bay, 38.07f, -122.74f)) < 8);   // Point Reyes
  CHECK(built(place_of(&bay, 37.77f, -122.42f)) > 90);  // San Francisco
  CHECK(built(place_of(&bay, NAN, NAN)) == 0);
  const AreaMap dfw = area("n330w0970.gdam");
  const ArPlace dallas = place_of(&dfw, kLat, kLon), decatur = place_of(&dfw, 33.23f, -97.24f);
  CHECK(built(dallas) > 85);
  CHECK(built(decatur) > 10 && built(decatur) < 60);
  CHECK(ar_built(decatur, 90) > ar_built(decatur, 270));  // its town is east, open country west
  CHECK(dallas.big > 0.9f);
  // Worked out again for a new home or map, and gone with the map
  FlScene s;
  s.map = &dfw;
  s.home_lat = kLat, s.home_lon = kLon;
  ArPlace p;
  ar_look_round(p, s);
  CHECK(p.town[0] == dallas.town[0]);
  s.home_lat = 33.23f, s.home_lon = -97.24f;
  ar_look_round(p, s);
  CHECK(p.town[0] == decatur.town[0]);
  s.map = nullptr;
  ar_look_round(p, s);
  CHECK(built(p) == 0);
}

// The buildings: their shape the same as the view turns, windows lit after
// dark and not at noon, and none lit in the hills.
static void test_city() {
  Scene sc;
  scene(sc, 1);
  sc.sky.p[0].alt_ft = 39000;
  const AreaMap dfw = area("n330w0970.gdam");
  const ArPlace dallas = place_of(&dfw, kLat, kLon);
  for (const auto &z : kSizes) {
    F1Frame f = frame(z[0], z[1]);
    const int hz = ar_fit(f).hz;
    int tall = 0;
    for (int mid = 0; mid < 360; mid += 5)
      for (int x = 0; x < f.w; x++) {
        const ArTown t = town_at(f, mid, x, dallas);
        tall = std::max(tall, (int) t.up);
        CHECK(t.up < hz / 2);
      }
    CHECK(tall >= 9);
    const float step = ar_fit(f).view / f.w;
    for (int x = 1; x < f.w; x++) CHECK(town_at(f, 100 + step * 1.001f, x - 1, dallas).up == town_at(f, 100, x, dallas).up);
    auto lit = [&](int64_t utc, const ArPlace &p) {
      int n = 0;
      for (int mid = 0; mid < 360; mid += 30) {
        f = draw(z, sc, mid, utc, p);
        for (int x = 0; x < f.w; x++)
          for (int y = hz - town_at(f, mid, x, p).up + 1; y <= hz; y++) n += red(px(f, x, y)) > blue(px(f, x, y)) + 10;
      }
      return n;
    };
    CHECK(lit(kLate, dallas) > 40);
    CHECK(lit(kNoon, dallas) == 0);
    CHECK(lit(kLate, ArPlace{}) == 0);
  }
}

// Every pixel of the screen is this frame's, at every size and hour, and the
// words fit on it.
static void test_covers() {
  Scene sc;
  scene(sc);
  for (const auto &z : kSizes)
    for (int64_t utc : {(int64_t) 0, kNoon, kSunset, kLate})
      for (int mid = 0; mid < 360; mid += 15) {
        F1Frame f = frame(z[0], z[1]);
        for (int i = 0; i < z[0] * z[1] + 64; i++) g_px[i] = 0xF81F;
        ArView v;
        v.mid = mid;
        sc.s.home_lat = kLat, sc.s.home_lon = kLon, sc.s.utc = utc;
        around_at(f, sc.s, v);
        int old = 0;
        for (int i = 0; i < z[0] * z[1]; i++) old += g_px[i] == 0xF81F;
        CHECK(old == 0);
        for (int i = z[0] * z[1]; i < z[0] * z[1] + 64; i++) CHECK(g_px[i] == 0xF81F);
        for (int i = 0; i < f.nt; i++) {
          const F1Text &t = f.t[i];
          const bool point = strlen(t.s) == 1;  // a compass letter may run off the edge
          const bool in = point || (t.x >= 0 && t.x + f1_text_w(t.s, t.font) <= z[0]);
          if (!in || t.y < 0 || t.y + f1_cell_h(t.font) > z[1])
            printf("  \"%s\" at %d,%d on %dx%d\n", t.s, t.x, t.y, z[0], z[1]);
          CHECK(in && t.y >= 0 && t.y + f1_cell_h(t.font) <= z[1]);
        }
      }
}

// Before the clock is set there is no telling the sun or the stars: a plain
// night. At night with the clock set, the stars are out, and at noon none.
static void test_stars() {
  Scene sc;
  scene(sc);
  sc.sky.n = 1;
  sc.sky.p[0].brg_deg = 180;  // behind the view, and so is the noon sun
  const int z[2] = {256, 64};
  auto stars = [&](int64_t utc) {
    const F1Frame f = draw(z, sc, 0, utc);
    int n = 0;
    for (int y = 1; y < 30; y++)
      for (int x = 40; x < 216; x++) n += light(px(f, x, y)) > light(px(f, x - 1, y)) + 8;
    return n;
  };
  CHECK(stars(0) == 0);
  CHECK(stars(kNoon) == 0);
  CHECK(stars(kLate) > 15);
}

// Polaris stands in the north, as high as the home's latitude, all night.
static void test_polaris() {
  Scene sc;
  scene(sc);
  sc.sky.n = 1;
  sc.sky.p[0].brg_deg = 180;
  const int z[2] = {128, 128};
  for (int64_t utc : {kLate, kLate + 4 * 3600}) {
    const F1Frame f = draw(z, sc, 0, utc);
    // sqrt(32.78 / 90) = 0.604 of the 102 rows over row 103: row 41
    int best = 0;
    for (int y = 39; y <= 43; y++)
      for (int x = 62; x <= 66; x++) best = std::max(best, light(px(f, x, y)));
    CHECK(best > light(px(f, 64, 51)) + 8);
  }
}

static float turn(ArView &v, Scene &sc, int secs, float *shown) {
  float gone = 0;
  *shown = 0;
  for (int ms = 0; ms <= secs * 1000; ms += 50) {
    const float was = v.mid;
    ar_turn(v, sc.s, ms);
    if (ms > 0) gone += fl_wrap360(v.mid - was);
    if (ar_apart(v.mid, sc.sky.p[0].brg_deg) < 24) *shown += 0.05f;
  }
  return gone;
}

// Once round takes about 22 s with one plane or many, and one plane alone
// keeps more than half of it.
static void test_turn() {
  Scene sc;
  scene(sc, 1);
  ArView one, all;
  float shown;
  float gone = turn(one, sc, 22, &shown);
  CHECK(gone > 300 && gone < 420);
  CHECK(shown > 11);
  scene(sc, 4);
  gone = turn(all, sc, 22, &shown);
  CHECK(gone > 290 && gone < 430);
  // A break starts it again at the card's plane
  ar_turn(all, sc.s, 60000);
  CHECK(ar_apart(all.mid, 350) < 0.1f);
  // Planes all the way round: never stopped, never faster than with none
  for (int i = 0; i < 16; i++) sc.sky.p[i] = plane("AAL1", "B738", 5, i * 22.5f, 90, 9000, 300, 0);
  sc.sky.n = 16;
  CHECK(ar_slow(sc.sky) > 10 && ar_slow(sc.sky) <= kArFast);
}

static void test_words() {
  Scene sc;
  scene(sc, 1);
  // 1,875 ft at 2 km is 16 degrees up. Told while the view is the other way too
  for (float mid : {0.0f, 180.0f}) {
    F1Frame f = draw(kSizes[1], sc, mid, kNoon);
    CHECK(text(f, "Look N, 16\xC2\xB0 up") != nullptr);
    CHECK(text(f, "1,875ft") != nullptr);
    CHECK((text(f, "SWA1555") != nullptr) == (mid == 0));
  }
  F1Frame f = draw(kSizes[0], sc, 180, kNoon);
  CHECK(text(f, "SWA1555") && text(f, "Look N, 16\xC2\xB0"));
  sc.s.look_ms = 3000;
  f = draw(kSizes[0], sc, 180, kNoon);
  CHECK(text(f, "1,875 ft") != nullptr);
  sc.sky.p[0].alt_ft = 39000;
  f = draw(kSizes[1], sc, 0, kNoon);
  CHECK(text(f, "Look straight up") != nullptr);
}

// No home, no sun or stars, and nothing breaks. With no plane within the
// distance the far ones come with how far off they are.
static void test_quiet() {
  Scene sc;
  scene(sc, 1);
  sc.sky.p[0].dist_km = 48.0f;
  sc.s.quiet = true;
  sc.s.radius = "50 mi";
  sc.s.radius_km = 80.5f;
  sc.s.look_ms = 3000;
  for (const auto &z : kSizes) {
    const F1Frame f = draw(z, sc, 0, kNoon);
    CHECK(text(f, "Quiet sky") != nullptr);
    CHECK(text(f, z[0] < 128 ? "30 mi" : "30mi") != nullptr);
    CHECK(text(f, "1,875") == nullptr);
  }
  // A high plane's name goes under it, off the quiet sky's words
  sc.sky.p[0].dist_km = 15.0f;
  sc.sky.p[0].alt_ft = 35000;
  for (const auto &z : kSizes) {
    const F1Frame f = draw(z, sc, 0, kNoon);
    const F1Text *q = text(f, "Quiet sky");
    for (int i = 0; i < f.nt; i++)
      CHECK(&f.t[i] == q || f.t[i].y >= q->y + 8 || f.t[i].y + 8 <= q->y || z[1] == 128);
  }
  CHECK(fl_look_quiet(FlLook::AROUND));
  F1Frame f = frame(128, 64);
  ArView v;
  sc.s.home_lat = NAN;
  around_at(f, sc.s, v);
  CHECK(blue(px(f, 64, 20)) < 14);
}

// An emergency's call sign is red, in the sky and in the words, for the
// card's plane too.
static void test_emergency() {
  Scene sc;
  scene(sc, 1);
  sc.sky.p[0].emergency = true;
  const char *name = plane_label(sc.sky.p[0]);
  for (const auto &z : kSizes) {
    const F1Frame f = draw(z, sc, lroundf(sc.sky.p[0].brg_deg), kNoon);
    int n = 0;
    for (int i = 0; i < f.nt; i++)
      if (strcmp(f.t[i].s, name) == 0) {
        n++;
        CHECK(f.t[i].rgb == kFlRed);
      }
    CHECK(n >= 1);
  }
}

// A plane's name stays off the planes above it; the one the words are about
// keeps its name.
static void test_names() {
  Scene sc;
  scene(sc, 2);
  sc.sky.p[1] = plane("JTL939", "B738", 6.0f, 60.0f, 90.0f, 3000, 200.0f, 0);
  sc.sky.p[2] = plane("AAL1", "B738", 7.0f, 60.0f, 90.0f, 8000, 200.0f, 0);
  F1Frame f = draw(kSizes[1], sc, 20, kNoon);
  CHECK(text(f, "SWA1555") != nullptr && text(f, "JTL939") != nullptr);
  sc.sky.n = 3;
  f = draw(kSizes[1], sc, 20, kNoon);
  CHECK(text(f, "SWA1555") != nullptr && text(f, "JTL939") == nullptr);
}

// 128x128 has its words in the four corners, over the scene, and no plane's
// name runs into them however high the plane is.
static void test_corners() {
  Scene sc;
  scene(sc);
  Route rt;
  rt.found = true;
  strcpy(rt.from, "OKC");
  strcpy(rt.to, "DFW");
  for (int quiet = 0; quiet < 2; quiet++)
    for (int alt = 500; alt < 42000; alt += 1500)
      for (int mid = 0; mid < 360; mid += 15) {
        sc.s.quiet = quiet;
        sc.s.route = &rt;
        sc.s.radius = "50 mi";
        for (int i = 0; i < sc.sky.n; i++) sc.sky.p[i].alt_ft = alt + i * 700;
        const F1Frame f = draw(kSizes[4], sc, mid, kNoon);
        int corner[4] = {};
        for (int i = 0; i < f.nt; i++) {
          const F1Text &a = f.t[i];
          const int w = f1_text_w(a.s, a.font), h = a.font == F1Font::F12 ? 12 : 8;
          corner[0] += a.x <= 1 && a.y == 0;
          corner[1] += a.x + w >= 127 && a.y == 0;
          corner[2] += a.x <= 1 && a.y == 120;
          corner[3] += a.x + w >= 127 && a.y == 120;
          for (int j = 0; j < i; j++) {
            const F1Text &b = f.t[j];
            CHECK(a.x >= b.x + f1_text_w(b.s, b.font) || b.x >= a.x + w || a.y >= b.y + (b.font == F1Font::F12 ? 12 : 8) ||
                  b.y >= a.y + h);
          }
        }
        for (int c : corner) CHECK(c == 1);
      }
  // The ground goes down to the last row
  const F1Frame f = draw(kSizes[4], sc, 0, kNoon);
  CHECK(px(f, 90, 127) != 0 && px(f, 90, 127) == px(f, 90, 112));
}

// The fast side view is the shared one, to within a step or two of colour.
static void test_side() {
  static uint16_t was[128 * 64];
  for (int kind = 0; kind < 3; kind++)
    for (float len : {12.0f, 17.3f, 29.0f, 37.7f})
      for (int flip = 0; flip < 2; flip++)
        for (float at : {60.0f, 60.6f, 3.0f, 126.0f}) {
          F1Frame f = frame(128, 64);
          for (int i = 0; i < 128 * 64; i++) g_px[i] = f1_565(0x204070);
          side(f, at, 30.4f, kind, 0x38D860, len, flip);
          memcpy(was, g_px, sizeof(was));
          for (int i = 0; i < 128 * 64; i++) g_px[i] = f1_565(0x204070);
          ar_side(f, at, 30.4f, kind, 0x38D860, len, flip);
          int off = 0;
          for (int i = 0; i < 128 * 64; i++)
            off += abs(red(was[i]) - red(g_px[i])) > 2 || abs(blue(was[i]) - blue(g_px[i])) > 2;
          if (off > 3)
            printf("  kind %d len %.1f flip %d at %.1f: %d pixels off\n", kind, len, flip, at, off);
          CHECK(off <= 3);
        }
}

int main() {
  test_light();
  test_sunset_side();
  test_place();
  test_city();
  test_covers();
  test_stars();
  test_polaris();
  test_turn();
  test_quiet();
  test_emergency();
  test_words();
  test_side();
  test_names();
  test_corners();
  return done("test_flights_around");
}
