// Host tests for the Flights page's rare plane banner
// (components/gameday/flights_rare.h) at each screen size. Positions, colors
// and words are worked out by hand from the planes below. Build with `make`
// in tests/.
#include "flights_scene_fixture.h"
#include "flights_looks.h"

using namespace fltest;

static const int kSizes[4][2] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}};

// RGB565 by hand: red >> 3, green >> 2, blue >> 3.
constexpr uint16_t kRed565 = 0x9082, kGold565 = 0x82C0;  // 901010, 805800

static int luma(uint32_t rgb) { return (299 * (rgb >> 16 & 255) + 587 * (rgb >> 8 & 255) + 114 * (rgb & 255)) / 1000; }
static int luma565(uint16_t c) { return luma((c >> 11) << 19 | (c >> 5 & 63) << 10 | (c & 31) << 3); }

static F1Frame draw(const Scene &sc, int w, int h, FlLook look = FlLook::BOARD) {
  F1Frame f = frame(w, h);
  fl_draw_look(look, f, sc.s);
  return f;
}

static bool at(const F1Frame &f, const char *s, int x, int y, F1Font font, uint32_t rgb) {
  for (uint8_t i = 0; i < f.nt; i++) {
    const F1Text &t = f.t[i];
    if (strcmp(t.s, s) != 0)
      continue;
    if (t.x == x && t.y == y && t.font == font && t.rgb == rgb)
      return true;
    printf("  %dx%d: \"%s\" at %d,%d font %d color %06x\n", f.w, f.h, s, t.x, t.y, (int) t.font, (unsigned) t.rgb);
    return false;
  }
  printf("  %dx%d: no \"%s\"\n", f.w, f.h, s);
  return false;
}

// Every text inside the frame, none over another, and each at least twice
// as bright as anything behind it.
static void check_texts(const F1Frame &f) {
  static const int kW[4] = {5, 6, 8, 16}, kH[4] = {8, 12, 16, 32};
  struct Box {
    int x0, y0, x1, y1;
  } b[kF1Texts];
  CHECK(f.nt > 0);
  for (int i = 0; i < f.nt; i++) {
    const F1Text &t = f.t[i];
    int n = 0;  // letters, not bytes
    for (const char *c = t.s; *c; c++)
      n += ((unsigned char) *c & 0xC0) != 0x80;
    const int k = (int) t.font;
    b[i] = {t.x, t.y, t.x + n * kW[k] + (n - 1) * t.space, t.y + kH[k]};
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

// RCH817, a C-17 2 km north at 4,200 ft (1.280 km): atan(1.280 / 2) is 32.6
// degrees, so "Look up 33° N".
static void military(Scene &sc) {
  scene(sc);
  Plane &p = sc.sky.p[0];
  snprintf(p.call, sizeof(p.call), "RCH817");
  snprintf(p.type, sizeof(p.type), "C17");
  p.military = 1;
  p.alt_ft = 4200;
  sc.s.route = nullptr;
  sc.s.rare = plane_rare(p, FlRareKind::NOTABLE);
}

static void test_military() {
  Scene sc;
  military(sc);
  CHECK(sc.s.rare == FlRare::MILITARY);
  for (const auto &z : kSizes) {
    for (FlLook look : {FlLook::SCOPE, FlLook::AROUND, FlLook::BOARD}) {
      F1Frame f = draw(sc, z[0], z[1], look);
      const bool square = z[1] > 64;
      const int band = square ? 14 : 10;
      // The red band across the top, and nothing of it below.
      CHECK(px(f, 0, 0) == kRed565);
      CHECK(px(f, z[0] - 1, band - 1) == kRed565);
      CHECK(px(f, 0, band) != kRed565);
      check_texts(f);
      CHECK(at(f, "RCH817", 1, square ? 18 : 11, F1Font::F16, kFlWhite));
    }
  }
  // "RARE PLANE  MILITARY" is 20 letters, 100 pixels in 5x8 and 120 in 6x12:
  // centered. At 64 wide only "MILITARY" (40) fits; "RARE MILITARY" is 65.
  CHECK(at(draw(sc, 64, 64), "MILITARY", 12, 1, F1Font::F8, kFlWhite));
  CHECK(at(draw(sc, 128, 64), "RARE PLANE  MILITARY", 14, 1, F1Font::F8, kFlWhite));
  CHECK(at(draw(sc, 256, 64), "RARE PLANE  MILITARY", 78, 1, F1Font::F8, kFlWhite));
  CHECK(at(draw(sc, 128, 128), "RARE PLANE  MILITARY", 4, 1, F1Font::F12, kFlWhite));
  // The type with its name where it fits: "C-17 Globemaster" is 16 letters
  // and a pixel between each ("-1"), 95 pixels.
  CHECK(at(draw(sc, 64, 64), "C-17", 1, 28, F1Font::F8, kFlGold));
  CHECK(at(draw(sc, 128, 64), "C-17 Globemaster", 1, 28, F1Font::F8, kFlGold));
  CHECK(at(draw(sc, 128, 128), "C-17 Globemaster", 1, 35, F1Font::F12, kFlGold));
  // How high and where to look: two rows at 64 wide, else one row with the
  // words ("Look up 33° N" is 13 letters, 65 pixels) to the right.
  F1Frame f = draw(sc, 64, 64);
  CHECK(at(f, "4,200ft", 1, 46, F1Font::F8, kFlWhite));
  CHECK(at(f, "33° N", 1, 55, F1Font::F8, kFlCyan));
  f = draw(sc, 128, 64);
  CHECK(at(f, "4,200 ft", 1, 55, F1Font::F8, kFlWhite));
  CHECK(at(f, "Look up 33° N", 126 - 65, 55, F1Font::F8, kFlCyan));
  CHECK(at(draw(sc, 256, 64), "Look up 33° N", 254 - 65, 55, F1Font::F8, kFlCyan));
  CHECK(at(draw(sc, 128, 128), "Look up 33° N", 126 - 65, 119, F1Font::F8, kFlCyan));
  // No registration and no route: no third line.
  CHECK(draw(sc, 128, 64).nt == 5);
}

// UAE153, an A380 with its route known: the banner is gold and its third
// line says why it stands out, in place of the route.
static void test_type() {
  Scene sc;
  scene(sc);
  Plane &p = sc.sky.p[0];
  snprintf(p.call, sizeof(p.call), "UAE153");
  snprintf(p.type, sizeof(p.type), "A388");
  sc.s.rare = plane_rare(p, FlRareKind::NOTABLE);
  CHECK(sc.s.rare == FlRare::TYPE);
  for (const auto &z : kSizes) {
    F1Frame f = draw(sc, z[0], z[1]);
    CHECK(px(f, 0, 0) == kGold565);
    check_texts(f);
    // 16 letters, 80 pixels: at 64 wide the route instead.
    CHECK(at(f, z[0] < 128 ? "DAL > HOU" : "Biggest airliner", 1, z[1] > 64 ? 51 : 37, F1Font::F8, kFlLight));
  }
  // "RARE PLANE  A380" is 80 pixels: at 64 wide "RARE A380", 45.
  CHECK(at(draw(sc, 64, 64), "RARE A380", 10, 1, F1Font::F8, kFlWhite));
  CHECK(at(draw(sc, 128, 64), "RARE PLANE  A380", 24, 1, F1Font::F8, kFlWhite));
  CHECK(at(draw(sc, 64, 64), "Airbus A380", 1, 28, F1Font::F8, kFlGold));
  // The same plane as a notable one only (adsb.lol's flag on a plain type):
  // "NOTABLE", and its route on the third line.
  snprintf(p.type, sizeof(p.type), "B738");
  p.interesting = 1;
  sc.s.rare = plane_rare(p, FlRareKind::NOTABLE);
  CHECK(sc.s.rare == FlRare::NOTABLE);
  F1Frame f = draw(sc, 128, 64);
  CHECK(at(f, "RARE PLANE  NOTABLE", 17, 1, F1Font::F8, kFlWhite));
  CHECK(at(f, "DAL > HOU", 1, 37, F1Font::F8, kFlLight));
}

// The longest call sign, 8 letters in 8x16, fills a 64 wide screen from its
// first column; a plane with no type leaves its row empty.
static void test_long_name() {
  Scene sc;
  military(sc);
  Plane &p = sc.sky.p[0];
  snprintf(p.call, sizeof(p.call), "RCH81712");
  p.type[0] = '\0';
  for (const auto &z : kSizes)
    check_texts(draw(sc, z[0], z[1]));
  CHECK(at(draw(sc, 64, 64), "RCH81712", 0, 11, F1Font::F16, kFlWhite));
  CHECK(at(draw(sc, 128, 64), "RCH81712", 1, 11, F1Font::F16, kFlWhite));
  // Low in the sky, and on the ground (it isn't rare there, but the banner
  // draws what it is given).
  p.alt_ft = 300;  // 0.091 km at 2 km: under 3 degrees
  CHECK(at(draw(sc, 128, 64), "Low in the N", 126 - 60, 55, F1Font::F8, kFlCyan));
  p.alt_ft = kAltUnknown;
  F1Frame f = draw(sc, 128, 64);
  check_texts(f);
  CHECK(at(f, "Low in the N", 126 - 60, 55, F1Font::F8, kFlCyan));
}

// With no rare plane the owner's look draws as before: no band.
static void test_no_banner() {
  Scene sc;
  military(sc);
  sc.s.rare = FlRare::NONE;
  for (const auto &z : kSizes) {
    F1Frame f = draw(sc, z[0], z[1], FlLook::BOARD);
    CHECK(px(f, 0, 0) != kRed565);
    CHECK(text(f, "RARE") == nullptr);
    CHECK(text(f, "MILITARY") == nullptr);
  }
}

// Which plane takes the panel: rare, within the distance now, not one that
// had its turn; of two, the one the card would want.
static void test_near() {
  const float lat = 32.95f, lon = -97.0f;
  auto plane = [&](const char *hex, const char *type, float north_km, int32_t alt_ft) {
    Plane p;
    snprintf(p.hex, sizeof(p.hex), "%s", hex);
    snprintf(p.type, sizeof(p.type), "%s", type);
    p.alt_ft = alt_ft;
    p.gs_kt = 360;  // 11.1 km a minute
    p.track = 180;  // toward home
    p.lat = lat + north_km / 111.19f;
    p.lon = lon;
    plane_locate(p, lat, lon);
    return p;
  };
  Sky sky;
  sky.p[0] = plane("a00001", "B738", 2, 3000);
  sky.p[1] = plane("a00002", "A388", 10, 9000);
  sky.p[2] = plane("a00003", "B52", 14, 20000);
  sky.p[3] = plane("a00004", "B748", 25, 30000);
  sky.n = 4;
  const char *had = "";
  auto near = [&](FlRareKind kind, float secs) {
    return fl_rare_near(sky, kind, 16.09f, secs, lat, lon, [&](const char *hex) { return strcmp(hex, had) == 0; });
  };
  CHECK(near(FlRareKind::NOTABLE, 0) == 2);  // 23 degrees up, the A380 15
  had = "a00003";
  CHECK(near(FlRareKind::NOTABLE, 0) == 1);
  sky.n = 2;
  had = "a00002";
  CHECK(near(FlRareKind::NOTABLE, 0) == -1);  // an ordinary 737 is left
  had = "";
  CHECK(near(FlRareKind::MILITARY, 0) == -1);
  sky.p[1].military = 1;
  CHECK(near(FlRareKind::MILITARY, 0) == 1);
  sky.p[1].ground = true;
  CHECK(near(FlRareKind::NOTABLE, 0) == -1);
  // 25 km out at the read, 14 km a minute later: near home then
  sky.p[0] = plane("a00004", "B748", 25, 30000);
  sky.n = 1;
  CHECK(near(FlRareKind::NOTABLE, 0) == -1);
  CHECK(near(FlRareKind::NOTABLE, 60) == 0);
  // and one that has flown past the distance since
  CHECK(near(FlRareKind::NOTABLE, 240) == -1);
}

int main() {
  test_military();
  test_type();
  test_long_name();
  test_no_banner();
  test_near();
  return done("test_flights_rare");
}
