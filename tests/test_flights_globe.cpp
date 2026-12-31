// The Flights page's globe (flights_globe.h): the ball, the route and the
// words at every screen size, and a plane whose route isn't known.
#include <cmath>
#include <ctime>
#ifdef _WIN32
static struct tm *gmtime_r(const time_t *t, struct tm *o) { *o = *gmtime(t); return o; }
#endif

#include "flights_looks.h"
#include "flights_scene_fixture.h"

using namespace fltest;
using namespace espn;

static const int kSizes[5][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
static const uint32_t kThere = 20000;  // well after the globe has arrived

static void dallas(Scene &sc) {
  scene(sc);
  for (int i = 0; i < sc.sky.n; i++) sc.sky.p[i].lat = 32.78f, sc.sky.p[i].lon = -96.80f;
  sc.route.from_lat = 35.55f, sc.route.from_lon = 139.78f;  // Tokyo to Dallas
  sc.route.to_lat = 32.90f, sc.route.to_lon = -97.04f;
  strcpy(sc.route.from, "HND"), strcpy(sc.route.to, "DFW");
}

static bool green(uint16_t v) { return (v >> 5 & 63) > (v & 31) * 2 && (v >> 5 & 63) > (v >> 11) * 2; }
static bool blue(uint16_t v) { return (v & 31) * 2 > (v >> 5 & 63) && (v & 31) > 4; }

// Every text on the screen, none over another, none over the globe's box.
static void words_fit(const F1Frame &f) {
  const flt::GlobeBox b = flt::globe_box(f.w, f.h);
  for (int i = 0; i < f.nt; i++) {
    const F1Text &t = f.t[i];
    const int w = (int) strlen(t.s) * (f1_cell_w(t.font) + t.space) - t.space, h = f1_cell_h(t.font);
    const bool in = t.x >= 0 && t.x + w <= f.w + 1 && t.y >= 0 && t.y + h <= f.h;  // a letter's last column is blank
    if (!in) printf("%dx%d off the screen: '%s' at %d,%d\n", f.w, f.h, t.s, t.x, t.y);
    CHECK(in);
    if (b.round) {  // clear of the circle at the word's nearest corner
      const float dx = std::max(0.0f, std::max(t.x - b.cx, b.cx - (t.x + w - 2))), dy = std::max(0.0f, std::max(t.y - b.cy, b.cy - (t.y + 6)));
      const bool clear = dx * dx + dy * dy > b.r * b.r;
      if (!clear) printf("%dx%d on the globe: '%s' at %d,%d\n", f.w, f.h, t.s, t.x, t.y);
      CHECK(clear);
    } else {
      CHECK(t.x >= b.w || t.y >= b.h);
    }
    for (int j = 0; j < i; j++) {
      const F1Text &o = f.t[j];
      const int ow = (int) strlen(o.s) * (f1_cell_w(o.font) + o.space) - o.space, oh = f1_cell_h(o.font);
      const bool apart = t.x >= o.x + ow || o.x >= t.x + w || t.y >= o.y + oh || o.y >= t.y + h;
      if (!apart) printf("%dx%d '%s' over '%s'\n", f.w, f.h, t.s, o.s);
      CHECK(apart);
    }
  }
}

static void test_land() {
  using flt::is_land;
  using flt::vec;
  for (float x = 1e-6f; x < 100; x *= 1.07f) CHECK(fabsf(flt::quick_sqrt(x) / sqrtf(x) - 1) < 1e-5f);
  CHECK(flt::quick_sqrt(0) == 0 && flt::quick_sqrt(-1) == 0);
  for (int d = -179; d < 180; d++) CHECK(fabsf(flt::quick_atan2(sinf(d * 0.0174533f), cosf(d * 0.0174533f)) - d) < 0.3f);
  for (int i = -1000; i <= 1000; i++) CHECK(fabsf(flt::quick_lat(i / 1000.0f) - asinf(i / 1000.0f) * 57.29578f) < 0.02f);
  CHECK(is_land(vec(32.8f, -96.8f)));    // Dallas
  CHECK(is_land(vec(-25.0f, 134.0f)));   // Australia
  CHECK(is_land(vec(-85.0f, 10.0f)));    // Antarctica
  CHECK(!is_land(vec(0.0f, -150.0f)));   // the Pacific
  CHECK(!is_land(vec(35.0f, -45.0f)));   // the Atlantic
  is_land(vec(90, 0)), is_land(vec(-90, 180)), is_land(vec(0, -180));  // the table's corners
}

static void test_sizes() {
  for (auto &z : kSizes)
    for (int routed = 0; routed < 2; routed++)
      for (uint32_t ms : {0u, 2000u, 7000u, kThere}) {
        Scene sc;
        dallas(sc);
        if (!routed) sc.s.route = nullptr;
        F1Frame f = frame(z[0], z[1]);
        flt::globe(f, sc.s, ms);
        words_fit(f);
        CHECK(text(f, "SWA1555") != nullptr);
        const flt::GlobeBox b = flt::globe_box(f.w, f.h);
        int land = 0, sea = 0;
        for (int y = 0; y < b.h; y++)
          for (int x = 0; x < b.w; x++) land += green(px(f, x, y)), sea += blue(px(f, x, y));
        CHECK(sea > b.w * b.h / 20);
        if (ms == kThere) CHECK(land > b.w * b.h / 40);
        for (int y = 0; y < f.h; y++)  // nothing but words outside the globe's box, bar the climb arrow
          for (int x = 0; x < f.w; x++)
            if ((x >= b.w || y >= b.h) && f.w != 64) CHECK(px(f, x, y) == 0);
      }
}

static void test_no_route() {
  Scene sc;
  dallas(sc);
  sc.s.route = nullptr;
  F1Frame f = frame(128, 64);
  flt::globe(f, sc.s, kThere);
  CHECK(text(f, "Heading S") != nullptr);
  CHECK(text(f, "1,875 ft") != nullptr);
  CHECK(text(f, "185 mph") != nullptr);
  CHECK(text(f, "No route") == nullptr);

  // The dots ahead move
  uint16_t was[128 * 64];
  memcpy(was, g_px, sizeof was);
  sc.s.ms = 480;
  flt::globe(f, sc.s, kThere);
  CHECK(memcmp(was, g_px, sizeof was) != 0);

  // The dots run the way it is headed: the white ones sit right of the plane's
  // gold when it flies east, left of it when it flies west
  auto lead = [&](float track) {
    sc.sky.p[0].track = track;
    flt::globe(f, sc.s, kThere);
    float white = 0, gold = 0;
    int nw = 0, ng = 0;
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 67; x++) {
        const int r = px(f, x, y) >> 11, b = px(f, x, y) & 31;
        if (r > 20 && b > 24) white += x, nw++;
        if (r > 24 && b < 8) gold += x, ng++;
      }
    CHECK(nw > 0 && ng > 0);
    return nw && ng ? white / nw - gold / ng : 0;
  };
  CHECK(lead(90) > 2);
  CHECK(lead(270) < -2);

  sc.sky.p[0].track = NAN;  // no heading sent: where it is from home instead
  flt::globe(f, sc.s, kThere);
  CHECK(text(f, "Heading") == nullptr);
  CHECK(text(f, "1.2 mi N") != nullptr);

  sc.sky.p[0].ground = true;
  flt::globe(f, sc.s, kThere);
  CHECK(text(f, "On ground") != nullptr);
}

static void test_route() {
  Scene sc;
  dallas(sc);
  F1Frame f = frame(128, 64);
  flt::globe(f, sc.s, kThere);
  CHECK(text(f, "HND > DFW") != nullptr);
  CHECK(text(f, "min left") == nullptr);  // text() looks at the start of a line
  bool left = false;
  for (int i = 0; i < f.nt; i++) left |= strstr(f.t[i].s, " min left") != nullptr;
  CHECK(left);

  // Just off the ground the time left would be hours too long: the speed instead
  std::swap(sc.route.from_lat, sc.route.to_lat), std::swap(sc.route.from_lon, sc.route.to_lon);
  Plane &p = sc.sky.p[0];
  p.gs_kt = 143, p.vrate_fpm = 1500;
  for (int alt : {3000, 24000}) {
    p.alt_ft = alt;
    flt::globe(f, sc.s, kThere);
    left = false;
    for (int i = 0; i < f.nt; i++) left |= strstr(f.t[i].s, " left") != nullptr;
    CHECK(left == (alt > 10000));
    CHECK((text(f, "165 mph") != nullptr) == (alt < 10000));
  }

  // The ends missing: as if there were no route
  sc.route.to_lon = NAN;
  flt::globe(f, sc.s, kThere);
  CHECK(text(f, "Heading S") != nullptr);
}

// Nothing within the owner's distance: the words say so at every size.
static void test_quiet() {
  for (auto &z : kSizes)
    for (int routed = 0; routed < 2; routed++) {
      Scene sc;
      dallas(sc);
      sc.sky.p[0].dist_km = 67.6f, sc.sky.p[0].brg_deg = 315;
      if (!routed) sc.s.route = nullptr;
      sc.s.quiet = true;
      F1Frame f = frame(z[0], z[1]);
      CHECK(fl_look_quiet(FlLook::GLOBE));
      fl_draw_look(FlLook::GLOBE, f, sc.s);
      words_fit(f);
      if (z[1] == 128) {
        CHECK(text(f, "Quiet") != nullptr);
        CHECK(text(f, "42mi") != nullptr);
        CHECK(text(f, "NW") != nullptr);
      } else if (z[0] == 64) {
        CHECK(text(f, "42mi") != nullptr);
      } else {
        CHECK(text(f, "Quiet sky") != nullptr);
        CHECK(text(f, "42 mi NW") != nullptr);
      }
    }
}

// Midday in Dallas is lit, and the middle of its night is dark.
static void test_sun() {
  auto bright = [](int64_t utc) {
    Scene sc;
    dallas(sc);
    sc.s.route = nullptr;
    sc.s.utc = utc;
    F1Frame f = frame(128, 64);
    flt::globe(f, sc.s, kThere);
    long n = 0;
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 67; x++) n += px(f, x, y) >> 5 & 63;
    return n;
  };
  const long noon = bright(1781978400), night = bright(1781935200);  // June 20, 2026, 18:00 and 06:00 UTC
  CHECK(noon > night * 2);
  CHECK(bright(0) > night * 2);  // no clock yet: daylight
}

// The longest words there are, and places where the math could divide by nothing.
static void test_hard() {
  const float at[][2] = {{90, 0}, {-90, 0}, {0, 180}, {0, -180}, {0, 0}, {51.5f, -0.1f}};
  for (auto &z : kSizes)
    for (auto &a : at)
      for (int routed = 0; routed < 3; routed++) {
        Scene sc;
        dallas(sc);
        Plane &p = sc.sky.p[0];
        p.lat = a[0], p.lon = a[1], p.alt_ft = 43000, p.gs_kt = 61;
        strcpy(p.call, "SWA1555A"), strcpy(p.type, "K35R"), p.emergency = true;
        strcpy(sc.route.from, "EGLL"), strcpy(sc.route.to, "KDFW");
        sc.route.from_lat = a[0], sc.route.from_lon = a[1];
        sc.route.to_lat = routed == 2 ? a[0] : -a[0], sc.route.to_lon = routed == 2 ? a[1] : a[1] + 180;
        if (!routed) sc.s.route = nullptr;
        sc.s.metric = routed == 1;
        for (uint32_t ms : {0u, 5000u, kThere}) {
          F1Frame f = frame(z[0], z[1]);
          flt::globe(f, sc.s, ms);
          words_fit(f);
          CHECK(f.nt >= 2 && f.t[0].rgb == kFlRed);
        }
      }
}

// Islands of a pixel or two blinked green in the Pacific while the globe turned
// (seen on a panel): hardly any speck of land may stand alone in open sea.
static void test_no_specks() {
  using namespace espn::flt;
  int specks[2] = {}, land = 0;
  for (const auto &z : kSizes) {
    F1Frame f = frame(z[0], z[1]);
    Lit &l = *lit(f);
    const GlobeBox b = globe_box(f.w, f.h);
    for (int step = 0; step < 240; step++) {
      const V3 mid = vec(30, 130 + step * 0.5f);
      memset(l.c, 0, (size_t) l.w * l.h * 3);
      globe_ball(l, b, globe_view(mid, b.r * (step % 2 ? 1.0f : 1.6f)), mid);
      auto not_sea = [&](int x, int y) {  // greener than the sea's own blue
        const uint8_t *q = l.c[y * l.w + x];
        return q[1] * 2 > q[2];
      };
      for (int y = 1; y < b.h - 1; y++)
        for (int x = 1; x < b.w - 1; x++) {
          const float dx = x - b.cx, dy = y - b.cy;
          if (dx * dx + dy * dy > b.r * b.r * 0.8f || !not_sea(x, y)) continue;
          int n = 0;
          for (int i = 0; i < 49; i++) {
            const int u = x + i % 7 - 3, v = y + i / 7 - 3;
            n += u >= 0 && v >= 0 && u < b.w && v < b.h && not_sea(u, v);
          }
          land++, specks[step % 2] += n < 3;
        }
    }
  }
  printf("specks %d whole, %d close in, of %d\n", specks[1], specks[0], land);
  CHECK(land > 100000);
  CHECK(specks[0] + specks[1] < 40);  // 403 before the fix; scraps of bigger coasts are left
}

int main() {
  test_no_specks();
  test_land();
  test_sizes();
  test_no_route();
  test_route();
  test_quiet();
  test_sun();
  test_hard();
  return done("test_flights_globe");
}
