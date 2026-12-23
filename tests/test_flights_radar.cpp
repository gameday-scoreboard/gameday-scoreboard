// Host tests for the Flights page's radar look (components/gameday/flights_radar.h)
// at each screen size. Build with `make` in tests/.
#include <cmath>

#include "flights_scene_fixture.h"
#include "flights_radar.h"

using namespace fltest;

// Each screen, its scope's centre and outer ring, and where the fixture's
// four planes are on it: distance / 16.09 km * ring, at the bearing. On the
// square SWA1555 is 2.0 / 16.09 * 44 = 5.5 px north, and JTL939 11.5 px at
// 250 degrees: 10.8 left, 3.9 down.
struct Screen {
  int w, h, cx, cy, r;
  int at[4][2];
};
static const Screen kScreens[5] = {
    {64, 64, 32, 22, 21, {{32, 19}, {27, 24}, {42, 30}, {43, 11}}},
    {128, 64, 31, 32, 30, {{31, 28}, {24, 35}, {45, 44}, {46, 17}}},
    {256, 64, 32, 32, 30, {{32, 28}, {25, 35}, {46, 44}, {47, 17}}},
    {128, 128, 64, 46, 44, {{64, 41}, {53, 50}, {84, 63}, {86, 24}}},
    // Three modules in a row: the strip's scope, its card 64 pixels narrower
    {192, 64, 32, 32, 30, {{32, 28}, {25, 35}, {46, 44}, {47, 17}}},
};
static const Screen &kSquare = kScreens[3];

static const uint32_t kBlue = 0x78DCFF;

static F1Frame draw(const Screen &k, const FlScene &s) {
  F1Frame f = frame(k.w, k.h);
  fl_radar(f, s);
  return f;
}

static bool is(const F1Frame &f, int x, int y, uint32_t rgb) { return px(f, x, y) == f1_565(rgb); }
static int green(const F1Frame &f, int x, int y) { return px(f, x, y) >> 5 & 63; }

static int count(const F1Frame &f, uint32_t rgb) {
  int n = 0;
  for (int y = 0; y < f.h; y++)
    for (int x = 0; x < f.w; x++)
      n += is(f, x, y, rgb);
  return n;
}

// The whole of a text, not just its start.
static bool says(const F1Frame &f, const char *s, uint32_t rgb) {
  for (uint8_t i = 0; i < f.nt; i++)
    if (strcmp(f.t[i].s, s) == 0 && f.t[i].rgb == rgb)
      return true;
  return false;
}

// Every text on the screen whole, none over another, none over a plane or
// home. Boxes from the fonts' cells: 5x8, 6x12, 8x16, 16x32.
static bool tidy(const F1Frame &f, const Screen &k, const FlScene &s) {
  static const int kCell[4][2] = {{5, 8}, {6, 12}, {8, 16}, {16, 32}};
  int box[kF1Texts][4];
  if (f.nt > kF1Texts)
    return false;
  for (int i = 0; i < f.nt; i++) {
    const F1Text &t = f.t[i];
    const int n = (int) strlen(t.s);
    int *b = box[i];
    b[0] = t.x;
    b[1] = t.y;
    b[2] = t.x + n * kCell[(int) t.font][0] + (n - 1) * t.space;
    b[3] = t.y + kCell[(int) t.font][1];
    bool ok = n > 0 && n <= 25 && b[0] >= 0 && b[1] >= 0 && b[2] <= f.w && b[3] <= f.h;
    for (int j = 0; j < i; j++)
      ok = ok && (b[0] >= box[j][2] || b[2] <= box[j][0] || b[1] >= box[j][3] || b[3] <= box[j][1]);
    for (int j = -1; j < s.sky->n; j++) {
      double x = k.cx, y = k.cy;
      if (j >= 0) {
        const Plane &p = s.sky->p[j];
        const double d = std::fmin(p.dist_km / s.radius_km * k.r, k.r - 5.0), a = p.brg_deg * 0.017453293;
        x += d * std::sin(a);
        y -= d * std::cos(a);
      }
      const int m = j < 0 ? 1 : 2;  // home is 3 by 3
      ok = ok && (x + m < b[0] || x - m > b[2] - 1 || y + m < b[1] || y - m > b[3] - 1);
    }
    if (!ok) {
      printf("  %dx%d: \"%s\" at %d,%d\n", f.w, f.h, t.s, t.x, t.y);
      return false;
    }
  }
  return true;
}

static void test_planes_where_they_are() {
  for (const Screen &k : kScreens) {
    Scene sc;
    scene(sc);
    F1Frame f = draw(k, sc.s);
    CHECK(is(f, k.at[0][0], k.at[0][1], kFlGold));
    for (int i = 1; i < 4; i++)
      CHECK(is(f, k.at[i][0], k.at[i][1], kBlue));
    CHECK(tidy(f, k, sc.s));
    // Another plane's turn: it is the gold one, and home shows
    sc.s.card = 3;
    sc.s.route = nullptr;
    f = draw(k, sc.s);
    CHECK(is(f, k.at[3][0], k.at[3][1], kFlGold));
    for (int i = 0; i < 3; i++)
      CHECK(is(f, k.at[i][0], k.at[i][1], kBlue));
    for (int d = 0; d < 9; d++)
      CHECK(is(f, k.cx + d % 3 - 1, k.cy + d / 3 - 1, kFlWhite));
    CHECK(tidy(f, k, sc.s));
  }
}

// The outer ring and the half one, away from the sweep (at 1 s it points
// east, its tail to the north).
static void test_rings() {
  for (const Screen &k : kScreens) {
    Scene sc;
    scene(sc, 1);
    sc.s.ms = 1000;
    F1Frame f = draw(k, sc.s);
    CHECK(green(f, k.cx - k.r, k.cy) > green(f, k.cx - k.r + 3, k.cy));
    CHECK(green(f, k.cx, k.cy + k.r) > green(f, k.cx, k.cy + k.r - 3));
    CHECK(green(f, k.cx, k.cy + k.r / 2) > green(f, k.cx, k.cy + k.r / 2 + 3));
    CHECK(green(f, k.cx, k.cy + k.r - 3) > 0);  // the cross hair
    CHECK(px(f, k.cx - 4, k.cy + 4) == 0);
  }
}

// One turn in 4 s, clockwise from north: east at 1 s, west at 3 s, the tail
// on the side it came from.
static void test_sweep() {
  for (const Screen &k : kScreens) {
    Scene sc;
    scene(sc);
    for (int i = 0; i < 4; i++)
      sc.sky.p[i].call[0] = '\0';  // no names on the square's scope, which stand on black
    const int d = k.r * 3 / 4;
    sc.s.ms = 1000;
    F1Frame f = draw(k, sc.s);
    const int lit = green(f, k.cx + d, k.cy - 2);
    CHECK(lit > 0);
    CHECK(px(f, k.cx + d, k.cy + 2) == 0);
    CHECK(px(f, k.cx - d, k.cy + 2) == 0);
    CHECK(green(f, k.cx + d, k.cy - 2) > green(f, k.cx + d, k.cy - k.r / 3));
    for (int i = 1; i < 4; i++)
      CHECK(is(f, k.at[i][0], k.at[i][1], kBlue));
    const int blue = count(f, kBlue), gold = count(f, kFlGold);

    sc.s.ms = 3000;
    f = draw(k, sc.s);
    CHECK(px(f, k.cx + d, k.cy - 2) == 0);
    CHECK(green(f, k.cx - d, k.cy + 2) > 0);
    CHECK(is(f, k.at[0][0], k.at[0][1], kFlGold));
    for (int i = 1; i < 4; i++)
      CHECK(is(f, k.at[i][0], k.at[i][1], kBlue));
    CHECK(count(f, kBlue) == blue && count(f, kFlGold) == gold);

    sc.s.ms = 5000;  // the next turn
    f = draw(k, sc.s);
    CHECK(green(f, k.cx + d, k.cy - 2) == lit);
  }
}

// The nose, three pixels out along the track, and the trail dimmer behind.
static void test_points_along_its_track() {
  static const int kDir[8][2] = {{0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
  for (int i = 0; i < 8; i++) {
    Scene sc;
    scene(sc, 1);
    sc.sky.p[0] = plane("SWA1555", "B737", 8.0f, 225.0f, i * 45.0f, 1875, 161.0f, 0);
    sc.s.ms = 1000;  // the sweep is in the other half
    const F1Frame f = draw(kSquare, sc.s);
    const int x = 64 - 15, y = 46 + 15;  // 8 / 16.09 * 44 = 21.9 px, 15.5 each way
    const int cx = is(f, x, y, kFlGold) ? x : x - 1, cy = is(f, x, y, kFlGold) ? y : y + 1;
    CHECK(is(f, cx + 3 * kDir[i][0], cy + 3 * kDir[i][1], kFlGold));
    CHECK(!is(f, cx - 4 * kDir[i][0], cy - 4 * kDir[i][1], kFlGold));
    const int back = i % 2 ? 6 : 8;  // a diagonal step is 1.4 px
    const uint16_t trail = px(f, cx - back * kDir[i][0], cy - back * kDir[i][1]);
    CHECK((trail >> 11) > 0 && (trail >> 11) < 31);
  }
  // No track: a dot, 3 by 3, with no trail
  Scene sc;
  scene(sc, 1);
  sc.sky.p[0].track = NAN;
  sc.sky.p[0].dist_km = 8.0f;
  const F1Frame f = draw(kSquare, sc.s);
  CHECK(count(f, kFlGold) == 9);
}

// All round the edge of the range and just past it, whichever way it flies,
// the mark is inside the outer ring and its ring is on the screen.
static void test_edge() {
  for (const Screen &k : kScreens) {
    int outside = 0, rings = 0, marks = 0, whole = 0;
    for (int brg = 0; brg < 360; brg += 5) {
      Scene sc;
      scene(sc, 1);
      Plane &p = sc.sky.p[0];
      p.dist_km = brg % 10 ? 16.09f : 16.5f;
      p.brg_deg = (float) brg;
      p.track = (float) brg;
      const F1Frame f = draw(k, sc.s);
      for (int y = 0; y < f.h; y++)
        for (int x = 0; x < f.w; x++)
          if (is(f, x, y, kFlGold) && x < k.cx + k.r + 10) {
            const int d = (x - k.cx) * (x - k.cx) + (y - k.cy) * (y - k.cy);
            outside += d > k.r * k.r + k.r;
            marks++;
          }
      const int n = count(f, 0x785000);
      whole = n > whole ? n : whole;
      rings += n >= whole - 3;  // the trail crosses it
      CHECK(tidy(f, k, sc.s));
    }
    CHECK(marks > 72 * 10);
    CHECK(outside == 0);
    CHECK(rings == 72);
  }
}

// Two planes on one spot: the gold one is whole, whichever is nearer.
static void test_same_spot() {
  for (const Screen &k : kScreens) {
    Scene sc;
    scene(sc, 1);
    sc.sky.p[0].dist_km = 9.0f;
    const int alone = count(draw(k, sc.s), kFlGold);
    sc.sky.p[sc.sky.n++] = sc.sky.p[0];
    sc.sky.p[1].track = 45.0f;
    const F1Frame f = draw(k, sc.s);
    CHECK(alone > 10 && count(f, kFlGold) == alone);
    CHECK(tidy(f, k, sc.s));
    sc.sky.p[0].track = 45.0f;
    sc.sky.p[1].track = 180.0f;
    sc.s.card = 1;
    CHECK(count(draw(k, sc.s), kFlGold) == alone);
  }
}

static void test_details() {
  Scene sc;
  scene(sc);
  F1Frame f = draw(kScreens[0], sc.s);
  CHECK(f.nt == 3);
  CHECK(says(f, "SWA1555", kFlWhite) && says(f, "24s", kFlCyan) && says(f, "DAL > HOU", kFlGold));

  f = draw(kScreens[1], sc.s);
  CHECK(text(f, "SWA1555")->font == F1Font::F16);
  CHECK(says(f, "DAL > HOU", kFlGold) && says(f, "737-700", kFlLight));
  CHECK(says(f, "1,875 ft", kFlWhite) && says(f, "185 mph", kFlWhite) && says(f, "Over in 24s", kFlCyan));
  for (int i = 0; i < f.nt; i++)
    CHECK(f.t[i].x > 64);

  f = draw(kScreens[2], sc.s);
  CHECK(says(f, "Southwest", kFlGrey) && says(f, "DAL > HOU", kFlGold) && says(f, "Boeing 737-700", kFlLight));
  CHECK(says(f, "1,875 ft  185 mph", kFlWhite) && says(f, "Overhead in 24 s", kFlCyan));
  CHECK(says(f, "next JTL939", kFlGrey));

  // 192x64: the strip's card to the nearer edge, the speed and the next
  // plane left out, the route in its full size
  f = draw(kScreens[4], sc.s);
  CHECK(says(f, "Southwest", kFlGrey) && says(f, "DAL > HOU", kFlGold) && says(f, "737-700", kFlLight));
  CHECK(text(f, "DAL > HOU")->font == F1Font::F16);
  CHECK(says(f, "1,875 ft", kFlWhite) && says(f, "Overhead in 24 s", kFlCyan));
  CHECK(text(f, "next JTL939") == nullptr && count(f, 0xEBEBF0) == 0);
  for (int i = 0; i < f.nt; i++)
    CHECK(f.t[i].x + f1_text_w(f.t[i].s, f.t[i].font) <= 190);

  f = draw(kSquare, sc.s);
  CHECK(says(f, "DAL > HOU", kFlGold) && says(f, "737-700 1,875ft 185mph", kFlLight));
  CHECK(says(f, "Overhead in 24 s", kFlCyan));
  CHECK(says(f, "N", 0x008C3C) && text(f, "10") != nullptr && text(f, "mi") != nullptr && text(f, "5") != nullptr);
  CHECK(says(f, "JTL939", kFlGrey) && says(f, "N5NR", kFlGrey) && says(f, "EJA926", kFlGrey));
}

// The square's box list is kept from one frame to the next (flr_taken): a
// frame drawn after a full sky still finds room for every name, so nothing
// of the last frame's boxes is left in it.
static void test_names_every_frame() {
  Scene full, four;
  scene(full);
  full.sky.n = 0;
  for (int i = 0; i < 16; i++) {
    char call[9];
    snprintf(call, sizeof(call), "AAL%d", 100 + i);
    full.sky.p[full.sky.n++] =
        plane(call, "A321", 1.0f + i * 0.9f, (float) (i * 22), (float) (i * 40), 30000, 400.0f, 0);
  }
  scene(four);
  for (int frame = 0; frame < 3; frame++) {
    draw(kSquare, full.s);
    const F1Frame f = draw(kSquare, four.s);
    CHECK(says(f, "N", 0x008C3C) && text(f, "mi") != nullptr);
    CHECK(says(f, "JTL939", kFlGrey) && says(f, "N5NR", kFlGrey) && says(f, "EJA926", kFlGrey));
  }
}

// Passed already, or never within 2 km: where it is, in white. 2.0 km is
// 1.2 mi.
static void test_not_overhead() {
  for (int i = 0; i < 4; i++) {
    Scene sc;
    scene(sc);
    sc.s.cpa.secs = i % 2 ? -3.0f : 60.0f;
    sc.s.cpa.km = i % 2 ? 2.0f : 5.0f;
    F1Frame f = draw(kScreens[i], sc.s);
    CHECK(says(f, i == 0 ? "1.2mi" : "1.2 mi N", kFlWhite));
    CHECK(text(f, "Over") == nullptr && text(f, "24s") == nullptr);
    CHECK(tidy(f, kScreens[i], sc.s));
    sc.s.cpa = Cpa{};  // not moving
    f = draw(kScreens[i], sc.s);
    CHECK(says(f, i == 0 ? "1.2mi" : "1.2 mi N", kFlWhite));
  }
}

// No route: the registration in grey, or the type in its place when the
// registration is the label or isn't known, said once.
static void test_no_route() {
  for (const Screen &k : kScreens) {
    Scene sc;
    scene(sc);
    sc.s.route = nullptr;
    snprintf(sc.sky.p[0].reg, sizeof(sc.sky.p[0].reg), "N7605P");
    F1Frame f = draw(k, sc.s);
    CHECK(says(f, "N7605P", kFlGrey) && text(f, "DAL") == nullptr);
    CHECK(tidy(f, k, sc.s));

    sc.sky.p[0].reg[0] = '\0';
    f = draw(k, sc.s);
    CHECK(says(f, k.w >= 192 ? "Boeing 737-700" : "737-700", kFlLight));
    CHECK(tidy(f, k, sc.s));

    // No callsign: the registration is the label; nothing at all, the address
    sc.sky.p[0].call[0] = '\0';
    snprintf(sc.sky.p[0].reg, sizeof(sc.sky.p[0].reg), "N7605P");
    f = draw(k, sc.s);
    CHECK(says(f, "N7605P", kFlWhite) && !says(f, "N7605P", kFlGrey) && text(f, "Southwest") == nullptr);
    CHECK(tidy(f, k, sc.s));
    sc.sky.p[0].reg[0] = '\0';
    f = draw(k, sc.s);
    CHECK(says(f, "a000c8", kFlWhite));  // the fixture's address for 2.00 km
    CHECK(tidy(f, k, sc.s));
  }
}

static void test_emergency() {
  for (const Screen &k : kScreens) {
    Scene sc;
    scene(sc);
    sc.sky.p[2].emergency = true;
    F1Frame f = draw(k, sc.s);
    CHECK(is(f, k.at[2][0], k.at[2][1], kFlRed) && is(f, k.at[0][0], k.at[0][1], kFlGold));
    CHECK(says(f, "SWA1555", kFlWhite));
    sc.sky.p[0].emergency = true;
    f = draw(k, sc.s);
    CHECK(is(f, k.at[0][0], k.at[0][1], kFlRed));
    CHECK(says(f, "SWA1555", kFlRed) && !says(f, "SWA1555", kFlWhite));
  }
}

// 1,875 ft is 571.5 m, 161 kt 298 km/h. A 25 km range has its half ring at 12.5.
static void test_metric() {
  Scene sc;
  scene(sc);
  sc.s.metric = true;
  sc.s.radius_km = 25.0f;
  sc.s.radius = "25 km";
  sc.s.cpa = Cpa{};
  F1Frame f = draw(kScreens[0], sc.s);
  CHECK(says(f, "2.0km", kFlWhite));
  f = draw(kScreens[1], sc.s);
  CHECK(says(f, "572 m", kFlWhite) && says(f, "298 km/h", kFlWhite) && says(f, "2.0 km N", kFlWhite));
  f = draw(kScreens[2], sc.s);
  CHECK(says(f, "572 m  298 km/h", kFlWhite));
  f = draw(kSquare, sc.s);
  CHECK(says(f, "737-700 572m 298km/h", kFlLight));
  CHECK(text(f, "25") != nullptr && text(f, "km") != nullptr && text(f, "12.5") != nullptr && text(f, "mi") == nullptr);
  CHECK(tidy(f, kSquare, sc.s));
}

// The longest of everything: an eight letter label, four letter airports, a
// nine letter type, six figures of feet and four of speed, three minutes out.
static void test_longest() {
  for (int v = 0; v < 8; v++)
    for (const Screen &k : kScreens) {
      Scene sc;
      scene(sc);
      Plane &p = sc.sky.p[0];
      snprintf(p.call, sizeof(p.call), "SWA1555A");
      snprintf(p.type, sizeof(p.type), v & 1 ? "B77W" : "B3XM");
      p.alt_ft = 45000;
      p.gs_kt = 640.0f;
      snprintf(sc.route.from, sizeof(sc.route.from), "KDAL");
      snprintf(sc.route.to, sizeof(sc.route.to), "KHOU");
      sc.s.metric = v & 2;
      sc.s.cpa.secs = v & 4 ? 179.4f : -1.0f;
      const F1Frame f = draw(k, sc.s);
      CHECK(text(f, "SWA1555A") != nullptr && says(f, "KDAL > KHOU", kFlGold));
      CHECK(tidy(f, k, sc.s));
    }
  Scene sc;
  scene(sc);
  snprintf(sc.sky.p[0].call, sizeof(sc.sky.p[0].call), "SWA1555A");
  sc.s.cpa = Cpa{};
  CHECK(says(draw(kScreens[0], sc.s), "1mi", kFlWhite));  // "1.2mi" would run into the label
}

// On the ground there is no speed; unknown figures leave no gaps or stray
// spaces.
static void test_missing_figures() {
  Scene sc;
  scene(sc, 1);
  sc.sky.p[0].ground = true;
  CHECK(says(draw(kSquare, sc.s), "737-700 Ground", kFlLight));
  CHECK(says(draw(kScreens[2], sc.s), "Ground", kFlWhite));
  scene(sc, 1);
  sc.sky.p[0].alt_ft = kAltUnknown;
  CHECK(says(draw(kSquare, sc.s), "737-700 185mph", kFlLight));
  sc.sky.p[0].type[0] = '\0';
  CHECK(says(draw(kSquare, sc.s), "185mph", kFlLight));
  sc.sky.p[0].gs_kt = NAN;
  for (const Screen &k : kScreens)
    CHECK(tidy(draw(k, sc.s), k, sc.s));
}

static void test_one_plane() {
  for (const Screen &k : kScreens) {
    Scene sc;
    scene(sc, 1);
    const F1Frame f = draw(k, sc.s);
    CHECK(is(f, k.at[0][0], k.at[0][1], kFlGold));
    CHECK(count(f, kBlue) == 0);
    CHECK(text(f, "next") == nullptr);
    CHECK(tidy(f, k, sc.s));
  }
}

// Sixteen planes all over the sky, 200 skies: the details are always there,
// and names only where there is room.
static void test_full_sky() {
  uint32_t seed = 12345;
  auto roll = [&seed](uint32_t n) {
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % n;
  };
  int most = 0;
  for (int sky = 0; sky < 200; sky++) {
    Scene sc;
    scene(sc);
    sc.sky.n = 0;
    for (int i = 0; i < 16; i++) {
      char call[9];
      snprintf(call, sizeof(call), i % 5 ? "AAL%u" : "N%u", 10 + roll(9990));
      sc.sky.p[sc.sky.n++] = plane(call, "A321", (float) (i + 1) + roll(10) * 0.009f, (float) roll(360),
                                   (float) roll(360), 30000, 400.0f, 0);
    }
    sc.s.card = (uint8_t) roll(16);
    sc.s.ms = roll(60000);
    for (const Screen &k : kScreens) {
      const F1Frame f = draw(k, sc.s);
      CHECK(tidy(f, k, sc.s));
      CHECK(text(f, sc.sky.p[sc.s.card].call) != nullptr && says(f, "DAL > HOU", kFlGold));
      CHECK(text(f, k.w == 64 ? "24s" : "Over") != nullptr);
      CHECK(count(f, kFlGold) > 10);
      most = f.nt > most ? f.nt : most;
    }
  }
  CHECK(most > 10 && most <= kF1Texts);
}

int main() {
  test_planes_where_they_are();
  test_rings();
  test_sweep();
  test_points_along_its_track();
  test_edge();
  test_same_spot();
  test_details();
  test_names_every_frame();
  test_not_overhead();
  test_no_route();
  test_emergency();
  test_metric();
  test_longest();
  test_missing_figures();
  test_one_plane();
  test_full_sky();
  return done("test_flights_radar");
}
