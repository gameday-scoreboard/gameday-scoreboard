// Host tests for the Flights page's sky look (components/gameday/flights_sky.h)
// at each screen size. Build with `make` in tests/.
//
// Where the fixture's SWA1555 is drawn, by hand. Its picture is 47 by 15, the
// fin at its top left and the nose at column 46, row 7. Its track, 180, is
// drawn left to right. 1,875 ft is sqrt(1875 / 40000) = 0.2165 of the way up
// the rows it flies in. It crosses the screen, its own length and its
// contrail's in 12 s.
//
//   size     flies in   room        top row             crossing           in 3 s
//   64x64     1 to 28   28-14-1=13   1+13-round(2.8)=11  64+47+16=127       31
//   128x64    1 to 27   27-14-1=12   1+12-round(2.6)=10  128+47+44=219      54
//   256x64   18 to 42   42-14-18=10  18+10-round(2.2)=26 256+47+100=403    100
//   128x128   2 to 66   66-14-2=50   2+50-round(10.8)=41 128+47+50=225      56
#include "flights_scene_fixture.h"
#include "flights_sky.h"

using namespace fltest;

constexpr uint32_t kBody = 0xEBEBF0, kFin = 0xC81E28, kFarOff = 0xAABED2, kRoof = 0x080A10, kStar = 0x9696AA;

struct Size {
  int w, h;
  int sky;       // rows of sky
  int top, low;  // the first and last row a plane flies in
  int y0, in3s;  // SWA1555's top row, and how far it gets in 3 s
};
static const Size kSizes[4] = {{64, 64, 36, 1, 28, 11, 31},
                               {128, 64, 36, 1, 27, 10, 54},
                               {256, 64, 64, 18, 42, 26, 100},
                               {128, 128, 84, 2, 66, 41, 56}};

static F1Frame draw(const Size &z, const Scene &sc) {
  F1Frame f = frame(z.w, z.h);
  fl_sky(f, sc.s);
  return f;
}

static bool is(const F1Frame &f, int x, int y, uint32_t rgb) { return px(f, x, y) == f1_565(rgb); }

static int count(const F1Frame &f, uint32_t rgb) {
  int n = 0;
  for (int i = 0; i < f.w * f.h; i++)
    n += g_px[i] == f1_565(rgb);
  return n;
}

static int luma(uint32_t rgb) { return (299 * (rgb >> 16 & 255) + 587 * (rgb >> 8 & 255) + 114 * (rgb & 255)) / 1000; }
static int luma565(uint16_t c) { return luma((c >> 11) << 19 | (c >> 5 & 63) << 10 | (c & 31) << 3); }

static bool said(const F1Frame &f, const char *s, int x, int y, F1Font font, uint32_t rgb) {
  const F1Text *t = text(f, s);
  const bool ok = t != nullptr && strcmp(t->s, s) == 0 && t->x == x && t->y == y && t->font == font && t->rgb == rgb;
  if (!ok)
    printf("  \"%s\" at %dx%d: %s %d,%d\n", s, f.w, f.h, t ? t->s : "none", t ? t->x : 0, t ? t->y : 0);
  return ok;
}

static void test_details_overhead() {
  Scene sc;
  scene(sc);
  F1Frame f = draw(kSizes[0], sc);
  CHECK(said(f, "SWA1555", 1, 36, F1Font::F8, kFlWhite));
  CHECK(said(f, "DAL > HOU", 1, 44, F1Font::F8, kFlGold));
  CHECK(said(f, "24s", 64 - 15, 36, F1Font::F8, kFlCyan));
  // The last line's turns, 3 s each
  const char *const turns[5] = {"Southwest", "737-700", "1,875ft", "185mph", "Southwest"};
  for (int i = 0; i < 5; i++) {
    sc.s.ms = i * 3000;
    f = draw(kSizes[0], sc);
    CHECK(said(f, turns[i], 1, 52, F1Font::F8, kFlLight));
    CHECK(f.nt == 4);
  }
  sc.s.ms = 0;

  f = draw(kSizes[1], sc);
  CHECK(said(f, "SWA1555", 1, 36, F1Font::F12, kFlWhite));
  CHECK(said(f, "DAL > HOU", 1 + 42 + 6, 36, F1Font::F12, kFlGold));
  CHECK(said(f, "24s", 128 - 15, 39, F1Font::F8, kFlCyan));
  // "-7" spreads a 5x8 line's letters by a pixel: 7 * 5 + 6 = 41 wide
  CHECK(said(f, "737-700", 1, 50, F1Font::F8, kFlLight));
  CHECK(said(f, "1,875ft", 1 + 41 + 4, 50, F1Font::F8, kFlLight));
  CHECK(said(f, "185mph", 46 + 35 + 4, 50, F1Font::F8, kFlLight));

  f = draw(kSizes[2], sc);
  CHECK(said(f, "SWA1555", 2, 1, F1Font::F16, kFlWhite));
  CHECK(said(f, "Southwest", 2 + 56 + 5, 6, F1Font::F8, kFlLight));
  CHECK(said(f, "DAL > HOU", 254 - 72, 1, F1Font::F16, kFlGold));
  CHECK(said(f, "737-700", 2, 44, F1Font::F8, kFlWhite));
  CHECK(said(f, "1,875 ft", 2 + 41 + 8, 44, F1Font::F8, kFlWhite));
  CHECK(said(f, "185 mph", 51 + 40 + 8, 44, F1Font::F8, kFlWhite));
  CHECK(said(f, "Overhead in 24 s", 254 - 80, 44, F1Font::F8, kFlCyan));

  f = draw(kSizes[3], sc);
  CHECK(said(f, "SWA1555", 1, 85, F1Font::F16, kFlWhite));
  CHECK(said(f, "Southwest", 127 - 45, 90, F1Font::F8, kFlGrey));
  CHECK(said(f, "DAL > HOU", 1, 101, F1Font::F12, kFlGold));
  CHECK(said(f, "737-700", 127 - 41, 104, F1Font::F8, kFlLight));
  CHECK(said(f, "1,875ft", 1, 114, F1Font::F8, kFlWhite));
  CHECK(said(f, "185mph", 1 + 35 + 4, 114, F1Font::F8, kFlWhite));
  CHECK(said(f, "over 24s", 127 - 40, 114, F1Font::F8, kFlCyan));
}

// 24 s of 180 to go: 156 / 180 of the bar.
static void test_bar() {
  const struct {
    int x0, x1, y, len;
  } bars[4] = {{0, 63, 61, 55}, {0, 127, 61, 110}, {174, 253, 53, 69}, {1, 126, 124, 109}};
  Scene sc;
  scene(sc);
  for (int i = 0; i < 4; i++) {
    sc.s.cpa.secs = 24.0f;
    F1Frame f = draw(kSizes[i], sc);
    CHECK(count(f, kFlCyan) == 3 * bars[i].len);
    CHECK(is(f, bars[i].x0, bars[i].y, kFlCyan));
    CHECK(is(f, bars[i].x0 + bars[i].len - 1, bars[i].y + 1, kFlCyan));
    CHECK(is(f, bars[i].x0 + bars[i].len, bars[i].y + 1, 0x000000));
    CHECK(is(f, bars[i].x1, bars[i].y + 2, kFlDim));
    sc.s.cpa.secs = 179.9f;
    f = draw(kSizes[i], sc);
    CHECK(count(f, kFlCyan) == 0);
    CHECK(is(f, bars[i].x0, bars[i].y, kFlDim));
    sc.s.cpa.secs = 0.01f;
    f = draw(kSizes[i], sc);
    CHECK(count(f, kFlCyan) == 3 * (bars[i].x1 - bars[i].x0));  // all but the last column
  }
}

// Passed already, too far to the side, or not moving: where it is, and no bar.
static void test_not_overhead() {
  Scene sc;
  scene(sc);
  const Cpa cpas[3] = {{-5.0f, 0.0f}, {24.0f, 2.5f}, {NAN, 2.0f}};
  for (const Cpa &c : cpas) {
    sc.s.cpa = c;
    for (const Size &z : kSizes) {
      F1Frame f = draw(z, sc);
      // 1,875 ft (0.5715 km) up 2 km north: atan(0.5715 / 2) is 16 degrees
      // The words where they fit: not on 64 wide, nor on 128x128 beside the
      // altitude and speed
      CHECK(text(f, z.w < 128 || z.h > 64 ? "16\u00B0 N" : "Look up 16\u00B0 N") != nullptr);
      CHECK(count(f, kFlCyan) == 0);
      for (int i = 0; i < f.nt; i++)
        CHECK(f.t[i].rgb != kFlCyan);
    }
  }
  F1Frame f = draw(kSizes[0], sc);
  CHECK(said(f, "16\u00B0 N", 1, 55, F1Font::F8, kFlLight));
  f = draw(kSizes[1], sc);
  CHECK(said(f, "Look up 16\u00B0 N", 1, 56, F1Font::F8, kFlWhite));
  CHECK(said(f, "Southwest", 128 - 45, 56, F1Font::F8, kFlGrey));
  f = draw(kSizes[2], sc);
  CHECK(said(f, "Look up 16\u00B0 N", 254 - 65, 44, F1Font::F8, kFlWhite));  // 13 letters
  CHECK(said(f, "Boeing 737-700", 2, 44, F1Font::F8, kFlWhite));  // room for the maker
  f = draw(kSizes[3], sc);
  CHECK(said(f, "16\u00B0 N", 127 - 25, 117, F1Font::F8, kFlLight));
}

// 1,875 ft is 571.5 m and 161 kt is 298.2 km/h.
static void test_metric() {
  Scene sc;
  scene(sc);
  sc.s.metric = true;
  sc.s.cpa.secs = NAN;
  for (int i = 1; i < 4; i++) {
    F1Frame f = draw(kSizes[i], sc);
    CHECK(text(f, i == 2 ? "572 m" : "572m") != nullptr);
    CHECK(text(f, i == 2 ? "298 km/h" : "298km/h") != nullptr);
    CHECK(text(f, i == 3 ? "16\u00B0 N" : "Look up 16\u00B0 N") != nullptr);  // the same in metric
  }
  sc.s.ms = 9000;  // where, airline, type, altitude
  F1Frame f = draw(kSizes[0], sc);
  CHECK(text(f, "572m") != nullptr);
}

static void test_no_route() {
  for (const Size &z : kSizes) {
    Scene sc;
    scene(sc);
    sc.s.route = nullptr;
    snprintf(sc.sky.p[0].reg, sizeof(sc.sky.p[0].reg), "N7605P");
    F1Frame f = draw(z, sc);
    const F1Text *t = text(f, "N7605P");
    CHECK(t != nullptr && t->rgb == kFlGrey);
    for (int i = 0; i < f.nt; i++)
      CHECK(f.t[i].rgb != kFlGold);
    // A plane that is called by its registration says it once
    snprintf(sc.sky.p[0].call, sizeof(sc.sky.p[0].call), "N7605P");
    for (int i = 0; i < 2; i++) {
      if (i == 1)  // none sent
        sc.sky.p[0].call[0] = '\0';
      f = draw(z, sc);
      int n = 0;
      for (int k = 0; k < f.nt; k++)
        n += strcmp(f.t[k].s, "N7605P") == 0;
      CHECK(n == 1);
    }
  }
}

static void test_emergency() {
  for (const Size &z : kSizes) {
    Scene sc;
    scene(sc);
    CHECK(text(draw(z, sc), "SWA1555")->rgb == kFlWhite);
    sc.sky.p[0].emergency = true;
    CHECK(text(draw(z, sc), "SWA1555")->rgb == kFlRed);
  }
}

static void test_sky_by_hour() {
  // Column 45 is a gap in the skyline, column 0 a building
  for (const Size &z : kSizes)
    for (int hour = -1; hour < 24; hour++) {
      Scene sc;
      scene(sc, 1);
      sc.s.hour = (int8_t) hour;
      F1Frame f = draw(z, sc);
      const bool warm = hour == 6 || hour == 7 || (hour >= 17 && hour <= 20), day = hour >= 8 && hour <= 16;
      CHECK(is(f, 45, 0, warm ? 0x080E3C : day ? 0x041A5C : 0x040A28));
      CHECK(is(f, 45, z.sky - 1, warm ? 0xE66E28 : day ? 0x3C82BE : 0x0E286E));
      CHECK(luma565(px(f, 45, z.sky - 1)) > luma565(px(f, 45, 0)));
      CHECK(is(f, 0, z.sky - 1, kRoof));
      // The first star is 6/64 down the rows the plane flies in
      CHECK(is(f, 10, z.top + 6 * (z.low - z.top) / 64, kStar) == (!warm && !day));
      if (z.sky < z.h)
        CHECK(is(f, 45, z.sky, 0x000000));
    }
}

static void test_crossing_east() {
  for (const Size &z : kSizes) {
    Scene sc;
    scene(sc, 1);
    sc.s.hour = 12;
    F1Frame f = draw(z, sc);
    CHECK(is(f, 46, z.y0 + 7, kBody));
    CHECK(!is(f, 47, z.y0 + 7, kBody));
    CHECK(is(f, 0, z.y0, kFin));
    static uint16_t first[256 * 128];
    memcpy(first, g_px, sizeof(first));

    sc.s.ms = 3000;
    f = draw(z, sc);
    CHECK(is(f, z.in3s, z.y0, kFin));
    CHECK(!is(f, 0, z.y0, kFin));
    if (z.in3s + 46 < z.w)
      CHECK(is(f, z.in3s + 46, z.y0 + 7, kBody));

    sc.s.ms = 12000;
    f = draw(z, sc);
    CHECK(memcmp(first, g_px, sizeof(first)) == 0);
  }
}

static void test_direction() {
  const struct {
    float track;
    bool west;
  } tracks[] = {{90, false}, {10, false}, {170, false}, {270, true},  {190, true}, {350, true},
                {0, false},  {180, false}, {181, false}, {359, false}, {NAN, false}};
  for (const Size &z : kSizes)
    for (const auto &t : tracks) {
      Scene sc;
      scene(sc, 1);
      sc.sky.p[0].track = t.track;
      F1Frame f = draw(z, sc);
      CHECK(is(f, t.west ? z.w - 1 : 0, z.y0, kFin));
      CHECK(is(f, t.west ? z.w - 1 - 46 : 46, z.y0 + 7, kBody));
      sc.s.ms = 3000;
      f = draw(z, sc);
      CHECK(is(f, t.west ? z.w - 1 - z.in3s : z.in3s, z.y0, kFin));
    }
}

static void test_contrail() {
  Scene sc;
  scene(sc, 1);
  sc.s.hour = 12;
  sc.s.ms = 6000;  // 109 of 219 across, so the contrail is columns 65 to 108
  F1Frame f = draw(kSizes[1], sc);
  const uint16_t sky = px(f, 0, 17);
  CHECK(luma565(px(f, 108, 17)) > luma565(px(f, 90, 17)));
  CHECK(luma565(px(f, 90, 17)) > luma565(px(f, 70, 17)));
  CHECK(luma565(px(f, 70, 17)) > luma565(sky));
  CHECK(px(f, 64, 17) == sky);
  // On the ground: along the bottom, and no contrail
  sc.sky.p[0].ground = true;
  f = draw(kSizes[1], sc);
  CHECK(is(f, 109, 13, kFin));
  CHECK(px(f, 108, 20) == px(f, 0, 20));
  CHECK(text(f, "Ground") != nullptr && text(f, "185mph") == nullptr);
}

static void test_height() {
  for (const Size &z : kSizes) {
    const int bottom = z.low - 14;
    const struct {
      int32_t ft;
      int y0;
    } at[] = {{0, bottom},
              {-200, bottom},
              {10000, z.top + (bottom - z.top) / 2},  // sqrt(1/4); 64x64's 13 rows round up to 7, so row 7
              {40000, z.top},
              {51000, z.top}};
    for (const auto &a : at) {
      Scene sc;
      scene(sc, 1);
      sc.sky.p[0].alt_ft = a.ft;
      CHECK(is(draw(z, sc), 0, a.y0, kFin));
    }
    Scene sc;
    scene(sc, 1);
    sc.sky.p[0].alt_ft = kAltUnknown;
    CHECK(is(draw(z, sc), 0, z.top + (bottom - z.top) / 2, kFin));
  }
}

// N5NR, flying west at 2,150 ft: 24 by 9, the nose at column 23, row 5.
// sqrt(2150 / 40000) = 0.2318; 64x64 has 28 - 8 - 1 = 19 rows of room, so its
// top row is 1 + 19 - round(4.4) = 16.
static void test_private_plane() {
  Scene sc;
  scene(sc);
  sc.s.card = 2;
  sc.s.route = nullptr;
  sc.s.cpa.secs = NAN;
  F1Frame f = draw(kSizes[0], sc);
  CHECK(is(f, 63, 16, kFin));
  CHECK(is(f, 63 - 23, 16 + 5, kBody));
  CHECK(!is(f, 63 - 24, 16 + 5, kBody));
  CHECK(text(f, "N5NR") != nullptr);
  // No route and no registration: the first detail takes their line
  // 2,150 ft (0.655 km) up 6 mi (9.66 km) out is under 4 degrees: low
  CHECK(said(f, "Low SE", 1, 46, F1Font::F8, kFlLight));
  CHECK(said(f, "C172", 1, 55, F1Font::F8, kFlLight));
}

// Each far-off plane is 8 pixels.
static void test_far_planes() {
  for (const Size &z : kSizes) {
    Scene sc;
    for (int n = 1; n <= 4; n++) {
      scene(sc, n);
      CHECK(count(draw(z, sc), kFarOff) == 8 * (n - 1));
    }
    while (sc.sky.n < kSkyMax) {
      sc.sky.p[sc.sky.n] = sc.sky.p[3];
      sc.sky.n++;
    }
    CHECK(count(draw(z, sc), kFarOff) == 24);
  }
  // On 128x64 JTL939, eastward, starts 134 / 7 - 6 = 13 in on row 2, and is
  // half of 134 further on 30 s later
  Scene sc;
  scene(sc, 2);
  F1Frame f = draw(kSizes[1], sc);
  CHECK(is(f, 13, 2, kFarOff) && is(f, 18, 2, kFarOff) && is(f, 13, 1, kFarOff) && !is(f, 18, 1, kFarOff));
  sc.s.ms = 30000;
  f = draw(kSizes[1], sc);
  CHECK(is(f, 80, 1, kFarOff) && is(f, 85, 2, kFarOff) && !is(f, 13, 2, kFarOff));
  sc.s.ms = 0;
  sc.sky.p[1].track = 270;
  f = draw(kSizes[1], sc);
  CHECK(is(f, 127 - 13, 1, kFarOff) && is(f, 127 - 18, 2, kFarOff));
}

// What moves stays in its rows, which on the strip are clear of the text.
static void test_moves_in_its_rows() {
  static uint16_t still[256 * 128];
  for (const Size &z : kSizes)
    for (int32_t ft : {0, 1875, 12000, 40000}) {
      Scene sc;
      scene(sc);
      sc.s.hour = 12;
      sc.sky.p[0].alt_ft = ft;
      F1Frame f = draw(z, sc);
      memcpy(still, g_px, sizeof(still));
      bool moved = false;
      for (uint32_t ms = 0; ms < 60000; ms += 700) {
        sc.s.ms = ms;
        f = draw(z, sc);
        bool outside = false;
        for (int y = 0; y < z.h; y++)
          if (memcmp(still + y * z.w, g_px + y * z.w, z.w * 2) != 0)
            (y >= z.top && y <= z.low ? moved : outside) = true;
        CHECK(!outside);
        for (int i = 0; i < f.nt; i++)
          CHECK(f.t[i].y > z.low || f.t[i].y + f1_cell_h(f.t[i].font) <= z.top);
      }
      CHECK(moved);
    }
}

// Every text in the frame, none over another, and each at least twice as
// bright as anything behind it.
static void check_texts(const F1Frame &f) {
  struct Box {
    int x0, y0, x1, y1;
  } b[kF1Texts];
  CHECK(f.nt > 0 && f.nt <= kF1Texts);
  for (int i = 0; i < f.nt; i++) {
    const F1Text &t = f.t[i];
    int n = 0;  // letters, not bytes: "°" is two in UTF-8
    for (const char *c = t.s; *c; c++)
      n += ((unsigned char) *c & 0xC0) != 0x80;
    const int cw = t.font == F1Font::F8 ? 5 : t.font == F1Font::F12 ? 6 : 8;
    const int ch = t.font == F1Font::F8 ? 8 : t.font == F1Font::F12 ? 12 : 16;
    b[i] = {t.x, t.y, t.x + n * cw + (n - 1) * t.space, t.y + ch};
    const bool in = b[i].x0 >= 0 && b[i].y0 >= 0 && b[i].x1 <= f.w && b[i].y1 <= f.h;
    CHECK(in);
    if (!in) {
      printf("  %dx%d \"%s\" %d,%d to %d,%d\n", f.w, f.h, t.s, b[i].x0, b[i].y0, b[i].x1, b[i].y1);
      continue;
    }
    for (int j = 0; j < i; j++) {
      const bool apart = b[i].x0 >= b[j].x1 || b[j].x0 >= b[i].x1 || b[i].y0 >= b[j].y1 || b[j].y0 >= b[i].y1;
      CHECK(apart);
      if (!apart)
        printf("  %dx%d \"%s\" over \"%s\"\n", f.w, f.h, t.s, f.t[j].s);
    }
    int behind = 0;
    for (int y = b[i].y0; y < b[i].y1; y++)
      for (int x = b[i].x0; x < b[i].x1; x++)
        behind = luma565(px(f, x, y)) > behind ? luma565(px(f, x, y)) : behind;
    CHECK(luma(t.rgb) >= 2 * behind);
  }
}

static void test_texts_fit() {
  const struct {
    const char *call, *type, *from, *to;
    int32_t ft;
    float kt, km;
  } planes[] = {
      {"SWA1555", "B737", "DAL", "HOU", 1875, 161, 2.0f},      {"CSN3456K", "A339", "KDFW", "ZGGG", 41000, 620, 14.6f},
      {"AWI12345", "BCS3", "KDAL", "KHOU", -1200, 99, 9.4f},   {"N5NR", "C172", "T31", "X", 400, 60, 0.0f},
      {"RCH4521", "K35R", "KTIK", "KADW", 51000, 600, 79.6f},  {"DAL9", "", "ATL", "LAX", kAltUnknown, NAN, 5.0f},
      {"", "ZZZZ", "", "", 35000, 450, 80.0f}};
  // Three modules in a row too: it takes the strip's layout with less room,
  // so a long airline (Air Wisconsin, China Southern) meets the route
  const Size sizes[5] = {kSizes[0], kSizes[1], kSizes[2], kSizes[3], {192, 64, 64, 18, 42, 0, 0}};
  for (const Size &z : sizes)
    for (const auto &p : planes)
      for (int k = 0; k < 16; k++)
        for (float secs : {NAN, 3.0f, 24.0f, 179.9f})
          for (int hour : {12, 18, 23}) {
            Scene sc;
            scene(sc);
            sc.sky.p[0] = plane(p.call, p.type, p.km, 225.0f, 200.0f, p.ft, p.kt, 0);
            snprintf(sc.sky.p[0].reg, sizeof(sc.sky.p[0].reg), "%s", k & 8 ? "" : "D-1234AB");
            snprintf(sc.route.from, sizeof(sc.route.from), "%s", p.from);
            snprintf(sc.route.to, sizeof(sc.route.to), "%s", p.to);
            sc.s.metric = k & 1;
            sc.s.route = k & 2 ? &sc.route : nullptr;
            sc.sky.p[0].emergency = k & 4;
            sc.s.cpa.secs = secs;
            sc.s.hour = (int8_t) hour;
            for (uint32_t ms = 0; ms < 15000; ms += 3000) {
              sc.s.ms = ms;
              check_texts(draw(z, sc));
            }
          }
}

int main() {
  test_details_overhead();
  test_bar();
  test_not_overhead();
  test_metric();
  test_no_route();
  test_emergency();
  test_sky_by_hour();
  test_crossing_east();
  test_direction();
  test_contrail();
  test_height();
  test_private_plane();
  test_far_planes();
  test_moves_in_its_rows();
  test_texts_fit();
  return done("test_flights_sky");
}
