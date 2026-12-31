// Host tests for the Flights page's night map (components/gameday/flights_night.h)
// at each screen size, on the area maps of Dallas and the San Francisco Bay.
#include <fstream>
#include <iterator>
#include <vector>

#include "flights_scene_fixture.h"
#include "flights_night.h"

using namespace fltest;

static const int kSizes[5][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};

struct Map {
  std::vector<uint8_t> bytes;
  AreaMap m;
  explicit Map(const char *path) {
    std::ifstream f(path, std::ios::binary);
    bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    CHECK(m.read(bytes.data(), bytes.size()));
  }
};

static F1Frame draw(int w, int h, const FlScene &s) {
  F1Frame f = frame(w, h);
  flt::night(f, s);
  return f;
}
static void at(Scene &sc, const Map &m, float lat, float lon) {
  sc.s.map = &m.m;
  sc.s.home_lat = lat;
  sc.s.home_lon = lon;
}
static int blue(uint16_t c) { return c & 31; }
static int red(uint16_t c) { return c >> 11; }

// Every text whole and off every other text. Off the map too, but on the
// square, where it stays in its corner.
static bool tidy(const F1Frame &f) {
  static const int kCell[4][2] = {{5, 8}, {6, 12}, {8, 16}, {16, 32}};
  int mw, mh, box[kF1Texts][4];
  flt::night_box(f, mw, mh);
  for (int i = 0; i < f.nt; i++) {
    const F1Text &t = f.t[i];
    const int n = (int) strlen(t.s);
    int *b = box[i];
    b[0] = t.x, b[1] = t.y, b[2] = t.x + n * kCell[(int) t.font][0] + (n - 1) * t.space, b[3] = t.y + kCell[(int) t.font][1];
    bool ok = b[0] >= 0 && b[1] >= 0 && b[2] <= f.w && b[3] <= f.h && (b[0] >= mw || b[1] >= mh || f.h == 128);
    if (f.h == 128)
      ok = ok && (b[2] <= 1 + flt::kNightCornerW || b[0] >= 127 - flt::kNightCornerW) && (b[3] <= 1 + flt::kNightCornerH || b[1] >= 127 - flt::kNightCornerH);
    for (int j = 0; j < i; j++)
      ok = ok && (b[0] >= box[j][2] || b[2] <= box[j][0] || b[1] >= box[j][3] || b[3] <= box[j][1]);
    if (!ok) {
      printf("  %dx%d: \"%s\" at %d,%d to %d,%d\n", f.w, f.h, t.s, b[0], b[1], b[2], b[3]);
      return false;
    }
  }
  return f.nt > 0;
}

static void test_zoom() {
  // Close by: the closest step. 0.2 km a pixel, 128x55
  CHECK(flt::night_zoom(0, 2, 128, 55, -1) == 0);
  // 5 km north is 25 px up of 27.5, too near the edge: 0.28 gives 17.9
  CHECK(flt::night_zoom(0, 5, 128, 55, -1) == 1);
  CHECK(flt::night_zoom(0, -5, 128, 55, -1) == 1);
  // 4 km is 20 px up: in at the closest, but not enough to zoom back in
  CHECK(flt::night_zoom(0, 4, 128, 55, 0) == 0);
  CHECK(flt::night_zoom(0, 4, 128, 55, 1) == 1);
  CHECK(flt::night_zoom(0, 3, 128, 55, 1) == 0);
  // Every plane the page can show is on the map, at every size and bearing
  for (auto &z : kSizes) {
    F1Frame f = frame(z[0], z[1]);
    int w, h;
    flt::night_box(f, w, h);
    for (float km = 0; km <= 80.5f; km += 0.5f)
      for (int b = 0; b < 360; b += 15) {
        const float e = km * sinf(b * 0.0174533f), n = km * cosf(b * 0.0174533f);
        const float k = flt::kNightZoom[flt::night_zoom(e, n, w, h, -1)];
        CHECK(fabsf(e) / k <= w / 2.0f - 4 && fabsf(n) / k <= h / 2.0f - 4);
        // and on the square never under the words
        CHECK(h != 128 || fabsf(e) / k <= 64 - flt::kNightCornerW - 7 || fabsf(n) / k <= 64 - flt::kNightCornerH - 7);
      }
  }
}

static void test_sizes(const Map &dallas) {
  for (auto &z : kSizes) {
    Scene sc;
    scene(sc);
    at(sc, dallas, 32.96f, -96.99f);
    for (int card = 0; card < 4; card++) {
      sc.s.card = (uint8_t) card;
      F1Frame f = draw(z[0], z[1], sc.s);
      CHECK(tidy(f));
      int mw, mh;
      flt::night_box(f, mw, mh);
      CHECK(px(f, mw / 2, mh / 2) != 0);  // home, or a plane over it
      // The card's plane is gold where it belongs
      const Plane &p = sc.sky.p[card];
      const float e = p.dist_km * sinf(p.brg_deg * 0.0174533f), n = p.dist_km * cosf(p.brg_deg * 0.0174533f);
      bool gold = false;
      for (int i = 0; i < flt::kNightZooms && !gold; i++) {
        const int x = (int) (mw * 0.5f + e / flt::kNightZoom[i]), y = (int) (mh * 0.5f - n / flt::kNightZoom[i]);
        for (int dy = -3; dy <= 3; dy++)
          for (int dx = -3; dx <= 3; dx++)
            if (x + dx >= 0 && y + dy >= 0 && x + dx < mw && y + dy < mh) {
              const uint16_t c = px(f, x + dx, y + dy);
              gold = gold || (red(c) > 20 && red(c) > blue(c) + 8);
            }
      }
      CHECK(gold);
    }
    // Longest words: no route, an emergency, a long call sign
    sc.s.card = 0;
    sc.s.route = nullptr;
    snprintf(sc.sky.p[0].call, sizeof(sc.sky.p[0].call), "SWA1555A");
    snprintf(sc.sky.p[0].reg, sizeof(sc.sky.p[0].reg), "N8541W");
    sc.sky.p[0].alt_ft = 41000;
    CHECK(tidy(draw(z[0], z[1], sc.s)));
  }
}

// Four letter airport codes, the longest names a plane has, and an emergency's
// call sign, which is red on every size.
static void test_words(const Map &dallas) {
  for (auto &z : kSizes)
    for (const char *type : {"CRJX", "DH8D", "K35R", "B737"})
      for (int32_t alt : {4000, 41000}) {
        Scene sc;
        scene(sc);
        at(sc, dallas, 32.96f, -96.99f);
        Plane &p = sc.sky.p[0];
        snprintf(p.type, sizeof(p.type), "%s", type);
        snprintf(sc.route.from, sizeof(sc.route.from), "KSEE");
        snprintf(sc.route.to, sizeof(sc.route.to), "KSMO");
        p.alt_ft = alt;
        p.emergency = true;
        const F1Frame f = draw(z[0], z[1], sc.s);
        CHECK(tidy(f));
        const F1Text *name = text(f, "SWA1555");
        CHECK(name != nullptr && name->rgb == kFlRed);
      }
  // The climb arrow stays off the route: the pixels between them are black
  Scene sc;
  scene(sc);
  at(sc, dallas, 32.96f, -96.99f);
  snprintf(sc.route.from, sizeof(sc.route.from), "KSEE");
  snprintf(sc.route.to, sizeof(sc.route.to), "KSMO");
  sc.sky.p[0].alt_ft = 4000;
  const F1Frame f = draw(128, 64, sc.s);
  for (int y = 56; y < 64; y++)
    for (int x = 42; x < 87; x++)
      CHECK(px(f, x, y) == 0);
}

// Water is where the map has it, north up and east to the right.
static void test_places(const Map &dallas, const Map &bay) {
  Scene sc;
  scene(sc, 1);
  sc.sky.p[0].dist_km = 1.0f;
  // The plane is 1 km off, so the map is at its closest, 0.2 km a pixel
  auto wet = [&](const Map &m, float lat, float lon, float e, float n) {
    at(sc, m, lat, lon);
    F1Frame f = draw(128, 128, sc.s);
    int mw, mh;
    flt::night_box(f, mw, mh);
    const uint16_t c = px(f, (int) (mw * 0.5f + e / 0.2f), (int) (mh * 0.5f - n / 0.2f));
    return blue(c) >= 9 && red(c) <= 3;
  };
  CHECK(wet(dallas, 33.05f, -96.96f, 0, 5.56f));     // the lake at 33.10
  CHECK(!wet(dallas, 33.15f, -96.80f, 0, 5.56f));    // Frisco
  CHECK(wet(bay, 37.80f, -122.40f, 5, 5));           // the bay, northeast
  CHECK(!wet(bay, 37.76f, -122.44f, 0, 0.9f));       // the city
  CHECK(wet(bay, 37.76f, -122.46f, -9, 0));          // the ocean, west
}

// The still picture is made again when what it shows changes, and only then
// does it cost anything: the same scene twice is the same frame.
static void test_again(const Map &dallas, const Map &bay) {
  Scene sc;
  scene(sc);
  auto shot = [&](int w, int h) {
    F1Frame f = draw(w, h, sc.s);
    return std::vector<uint16_t>(f.px, f.px + w * h);
  };
  at(sc, dallas, 32.96f, -96.99f);
  const auto a = shot(128, 64);
  CHECK(shot(128, 64) == a);
  at(sc, bay, 37.77f, -122.42f);
  const auto b = shot(128, 64);
  CHECK(b != a);
  at(sc, bay, 37.87f, -122.27f);
  CHECK(shot(128, 64) != b);
  sc.s.map = nullptr;
  const auto none = shot(128, 64);
  CHECK(none != a && none != b);
  sc.s.radius_km = 40;  // the rings follow the owner's distance
  CHECK(shot(128, 64) != none);
  sc.s.radius_km = 16.09f;
  shot(64, 64);
  at(sc, dallas, 32.96f, -96.99f);
  CHECK(shot(128, 64) == a);
}

static void test_no_map() {
  for (auto &z : kSizes) {
    Scene sc;
    scene(sc);
    AreaMap empty;
    for (int i = 0; i < 2; i++) {
      sc.s.map = i ? &empty : nullptr;
      sc.s.home_lat = sc.s.home_lon = 0;
      F1Frame f = draw(z[0], z[1], sc.s);
      CHECK(tidy(f));
      int lit = 0;
      for (int k = 0; k < z[0] * z[1]; k++)
        lit += f.px[k] != 0;
      CHECK(lit > 100);
    }
  }
}

// Home near the area's corner, and a plane with nothing known about it.
static void test_edges(const Map &dallas) {
  Scene sc;
  scene(sc);
  at(sc, dallas, 33.249f, -96.751f);
  sc.sky.p[3].dist_km = 79;
  sc.s.card = 3;
  for (auto &z : kSizes)
    CHECK(tidy(draw(z[0], z[1], sc.s)));
  Plane &p = sc.sky.p[3];
  p.track = NAN, p.gs_kt = NAN, p.alt_ft = kAltUnknown, p.type[0] = p.call[0] = '\0';
  for (auto &z : kSizes)
    CHECK(tidy(draw(z[0], z[1], sc.s)));
}

int main() {
  const Map dallas("fixtures/area_map/n330w0970.gdam"), bay("fixtures/area_map/n380w1225.gdam");
  test_zoom();
  test_sizes(dallas);
  test_words(dallas);
  test_places(dallas, bay);
  test_again(dallas, bay);
  test_no_map();
  test_edges(dallas);
  return done("flights night map");
}
