// Host tests for the Flights page's board look (components/gameday/flights_board.h)
// at each screen size. Positions, colors and words are worked out by hand from
// the fixture's planes and the look's tables. Build with `make` in tests/.
#include "flights_scene_fixture.h"
#include "flights_board.h"

using namespace fltest;

static const int kSizes[4][2] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}};

// RGB565 by hand: red >> 3, green >> 2, blue >> 3.
constexpr uint16_t kSwaBlue = 0x3276, kSwaGold = 0xFDE4, kSwaRed = 0xD0A5;  // 304CB2, FFBF27, D5152E
constexpr uint16_t kPlainBar = 0x4A49;                                      // 484848
constexpr uint16_t kSpiritYellow = 0xFF60;                                  // FFEC00
constexpr uint16_t kGreen = 0x4688, kOrange = 0xFC08;                       // kFlGreen, kFlOrange
constexpr uint16_t kHull = 0xEF5E;                                          // the airliner's EBEBF0

static F1Frame draw(const Scene &sc, int w, int h) {
  F1Frame f = frame(w, h);
  fl_board(f, sc.s);
  return f;
}

// The frame's text that is exactly `s`, or nullptr.
static const F1Text *exact(const F1Frame &f, const char *s) {
  for (uint8_t i = 0; i < f.nt; i++)
    if (strcmp(f.t[i].s, s) == 0)
      return &f.t[i];
  return nullptr;
}

static bool at(const F1Frame &f, const char *s, int x, int y, F1Font font, uint32_t rgb) {
  const F1Text *t = exact(f, s);
  if (t != nullptr && t->x == x && t->y == y && t->font == font && t->rgb == rgb)
    return true;
  if (t == nullptr)
    printf("  %dx%d: no \"%s\"\n", f.w, f.h, s);
  else
    printf("  %dx%d: \"%s\" at %d,%d font %d color %06x\n", f.w, f.h, s, t->x, t->y, (int) t->font, (unsigned) t->rgb);
  return false;
}

static int count(const F1Frame &f, uint16_t c) {
  int n = 0;
  for (int y = 0; y < f.h; y++)
    for (int x = 0; x < f.w; x++)
      n += px(f, x, y) == c;
  return n;
}

struct Box {
  int x0, y0, x1, y1;
};
static Box box(const F1Text &t) {
  static const int kW[4] = {5, 6, 8, 16}, kH[4] = {8, 12, 16, 32};
  const int n = (int) strlen(t.s), k = (int) t.font;
  return {t.x, t.y, t.x + n * kW[k] + (n - 1) * t.space, t.y + kH[k]};
}

// Every text inside the frame, none over another, and none cut at 25 letters.
static bool tidy(const F1Frame &f) {
  bool ok = f.nt > 0 && f.nt < kF1Texts;
  for (uint8_t i = 0; i < f.nt; i++) {
    const Box a = box(f.t[i]);
    if (a.x0 < 0 || a.y0 < 0 || a.x1 > f.w || a.y1 > f.h || strlen(f.t[i].s) > 24) {
      printf("  %dx%d: \"%s\" is outside\n", f.w, f.h, f.t[i].s);
      ok = false;
    }
    for (uint8_t j = 0; j < i; j++) {
      const Box b = box(f.t[j]);
      if (a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1) {
        printf("  %dx%d: \"%s\" over \"%s\"\n", f.w, f.h, f.t[i].s, f.t[j].s);
        ok = false;
      }
    }
  }
  return ok;
}

static void set_route(Scene &sc, const char *from, const char *to) {
  snprintf(sc.route.from, sizeof(sc.route.from), "%s", from);
  snprintf(sc.route.to, sizeof(sc.route.to), "%s", to);
}

// 2 km north is 1.2 mi; never nearer than 5 km, so not about to pass overhead.
static void pass_by(Scene &sc) { sc.s.cpa.km = 5.0f; }

// ---- The fixture's plane at each size ------------------------------------------

static void test_64() {
  Scene sc;
  scene(sc);
  F1Frame f = draw(sc, 64, 64);
  CHECK(at(f, "SOUTHWEST", 2, 1, F1Font::F8, 0xFFFFFF));
  CHECK(exact(f, "SWA1555") == nullptr);
  CHECK(at(f, "DAL", 1, 13, F1Font::F16, kFlGold));
  CHECK(at(f, "HOU", 39, 13, F1Font::F16, kFlGold));
  CHECK(at(f, "737-700", 15, 30, F1Font::F8, kFlGrey));
  CHECK(exact(f, "1,875") != nullptr && exact(f, "1,875")->font == F1Font::F8);
  CHECK(exact(f, "185") != nullptr && exact(f, "mph") != nullptr && exact(f, "ft") != nullptr);
  CHECK(at(f, "Over in 24 s", 2, 56, F1Font::F8, kFlCyan));
  CHECK(count(f, kHull) == 0);
  CHECK(tidy(f));
}

static void test_128x64() {
  Scene sc;
  scene(sc);
  F1Frame f = draw(sc, 128, 64);
  CHECK(at(f, "SOUTHWEST", 2, 1, F1Font::F8, 0xFFFFFF));
  CHECK(at(f, "SWA1555", 91, 1, F1Font::F8, 0xFFFFFF));
  CHECK(at(f, "DAL", 2, 14, F1Font::F16, kFlGold));
  CHECK(at(f, "HOU", 50, 14, F1Font::F16, kFlGold));
  CHECK(exact(f, "Dallas") == nullptr);
  CHECK(at(f, "1,875", 2, 33, F1Font::F16, kFlWhite));
  CHECK(at(f, "ft", 44, 38, F1Font::F8, kFlGrey));
  // 24 for the digits, 2, 15 for the unit, ending at 126
  CHECK(at(f, "185", 85, 33, F1Font::F16, kFlWhite));
  CHECK(at(f, "mph", 111, 38, F1Font::F8, kFlGrey));
  CHECK(at(f, "Over in 24 s", 2, 51, F1Font::F12, kFlCyan));
  CHECK(at(f, "737-700", 91, 54, F1Font::F8, kFlGrey));
  CHECK(count(f, kHull) > 100);
  CHECK(tidy(f));
}

static void test_256x64() {
  Scene sc;
  scene(sc);
  F1Frame f = draw(sc, 256, 64);
  CHECK(at(f, "SOUTHWEST", 2, 0, F1Font::F12, 0xFFFFFF));
  CHECK(at(f, "SWA1555", 219, 2, F1Font::F8, 0xFFFFFF));
  CHECK(at(f, "DAL", 2, 15, F1Font::F32, kFlGold));
  CHECK(at(f, "HOU", 82, 15, F1Font::F32, kFlGold));
  // Under the middles of the codes, 26 and 106
  CHECK(at(f, "Dallas", 11, 50, F1Font::F8, kFlGrey));
  CHECK(at(f, "Houston", 89, 50, F1Font::F8, kFlGrey));
  CHECK(at(f, "1,875", 184, 15, F1Font::F16, kFlWhite));
  CHECK(at(f, "185", 184, 32, F1Font::F16, kFlWhite));
  CHECK(at(f, "Overhead in 24 s", 134, 50, F1Font::F12, kFlCyan));
  CHECK(exact(f, "737-700") != nullptr);
  CHECK(exact(f, "NEXT") == nullptr);
  CHECK(count(f, kHull) > 100);
  CHECK(tidy(f));
}

// Three modules in a row, 192x64: the 128x64 board where it is, the head bar
// the whole width, and the next two planes in the 64 pixels on the right.
static void test_192x64() {
  Scene sc;
  scene(sc);
  const F1Frame small = draw(sc, 128, 64);
  F1Frame f = draw(sc, 192, 64);
  CHECK(at(f, "SOUTHWEST", 2, 1, F1Font::F8, 0xFFFFFF));
  CHECK(at(f, "SWA1555", 155, 1, F1Font::F8, 0xFFFFFF));  // at the right end of the bar
  for (uint8_t i = 0; i < small.nt; i++) {
    if (strcmp(small.t[i].s, "SWA1555") == 0)
      continue;
    const F1Text &t = small.t[i];
    CHECK(at(f, t.s, t.x, t.y, t.font, t.rgb));
  }
  CHECK(at(f, "NEXT", 132, 14, F1Font::F8, kFlGrey));
  CHECK(at(f, "JTL939", 132, 23, F1Font::F8, kFlWhite));
  CHECK(at(f, "N5NR", 132, 41, F1Font::F8, kFlLight));
  CHECK(exact(f, "EJA926") == nullptr);  // two planes fit
  CHECK(f.nt == small.nt + 5);
  CHECK(px(f, 129, 30) == f1_565(kFlDim) && px(f, 191, 5) != 0);  // the line, the bar out to the edge
  CHECK(tidy(f));
  // One plane in the sky: "none" under NEXT
  sc.sky.n = 1;
  f = draw(sc, 192, 64);
  CHECK(at(f, "none", 132, 23, F1Font::F8, kFlGrey));
  CHECK(tidy(f));
}

static void test_128x128() {
  Scene sc;
  scene(sc);
  F1Frame f = draw(sc, 128, 128);
  CHECK(at(f, "SOUTHWEST", 2, 1, F1Font::F12, 0xFFFFFF));
  CHECK(at(f, "SWA1555", 91, 3, F1Font::F8, 0xFFFFFF));
  CHECK(at(f, "DAL", 17, 18, F1Font::F16, kFlGold));
  CHECK(at(f, "HOU", 87, 18, F1Font::F16, kFlGold));
  CHECK(at(f, "Dallas", 14, 34, F1Font::F8, kFlGrey));
  CHECK(at(f, "Houston", 82, 34, F1Font::F8, kFlGrey));
  CHECK(exact(f, "Boeing 737-700") != nullptr);
  CHECK(exact(f, "1,875") != nullptr && exact(f, "185") != nullptr);
  CHECK(exact(f, "Overhead in 24 s") != nullptr && exact(f, "Overhead in 24 s")->rgb == kFlCyan);
  // 4.2 km and 9.7 km; EJA926 is the third and has no line
  CHECK(at(f, "NEXT", 2, 111, F1Font::F8, kFlGrey));
  CHECK(at(f, "JTL939", 29, 111, F1Font::F8, kFlWhite));
  CHECK(at(f, "2.6 mi", 96, 111, F1Font::F8, kFlWhite));
  CHECK(at(f, "N5NR", 29, 119, F1Font::F8, kFlLight));
  CHECK(at(f, "6.0 mi", 96, 119, F1Font::F8, kFlLight));
  CHECK(exact(f, "EJA926") == nullptr);
  CHECK(px(f, 0, 109) == 0x4208 && px(f, 127, 109) == 0x4208);  // the dim line, 404040
  CHECK(count(f, kHull) > 100);
  CHECK(tidy(f));
}

// ---- The bar -------------------------------------------------------------------

static void test_bar_colors() {
  const int bar_h[4] = {10, 10, 12, 13}, gold_h[4] = {1, 1, 1, 2};
  for (int i = 0; i < 4; i++) {
    Scene sc;
    scene(sc);
    const int w = kSizes[i][0], h = kSizes[i][1], b = bar_h[i], g = gold_h[i];
    F1Frame f = draw(sc, w, h);
    CHECK(px(f, 0, 0) == kSwaBlue && px(f, w - 1, b - 1) == kSwaBlue);
    CHECK(px(f, 0, b) == kSwaGold && px(f, w - 1, b + g - 1) == kSwaGold);
    CHECK(px(f, 0, b + g) == kSwaRed && px(f, w - 1, b + g) == kSwaRed);
    CHECK(px(f, 0, b + g + 1) == 0);

    // Spirit's yellow takes black letters
    snprintf(sc.sky.p[0].call, sizeof(sc.sky.p[0].call), "NKS12");
    f = draw(sc, w, h);
    CHECK(px(f, 0, 0) == kSpiritYellow);
    CHECK(exact(f, "SPIRIT") != nullptr && exact(f, "SPIRIT")->rgb == 0x000000);
    if (w >= 128)
      CHECK(exact(f, "NKS12") != nullptr && exact(f, "NKS12")->rgb == 0x000000);
  }
}

// A code the airline table doesn't have, and a private plane whose first
// letters are an airline's: both get the grey bar with the label on it, once.
static void test_no_airline() {
  for (const char *call : {"XQZ41", "SWALLOW", "N5NR"})
    for (const auto &wh : kSizes) {
      Scene sc;
      scene(sc);
      snprintf(sc.sky.p[0].call, sizeof(sc.sky.p[0].call), "%s", call);
      F1Frame f = draw(sc, wh[0], wh[1]);
      CHECK(px(f, 0, 0) == kPlainBar);
      const F1Text *t = exact(f, call);
      CHECK(t != nullptr && t->x == 2 && t->y <= 1 && t->rgb == 0xFFFFFF);
      CHECK(tidy(f));
    }
}

// Kalitta has a name and no colors. China Southern's 14 letters don't fit a
// single panel, so its callsign is there.
static void test_airline_names() {
  Scene sc;
  scene(sc);
  snprintf(sc.sky.p[0].call, sizeof(sc.sky.p[0].call), "CKS241");
  F1Frame f = draw(sc, 64, 64);
  CHECK(px(f, 0, 0) == kPlainBar && exact(f, "KALITTA") != nullptr);

  snprintf(sc.sky.p[0].call, sizeof(sc.sky.p[0].call), "CSN32811");
  f = draw(sc, 64, 64);
  CHECK(exact(f, "CSN32811") != nullptr && text(f, "CHINA") == nullptr);
  // On the square it goes down a font to leave room for the callsign: 84 and
  // 40 pixels don't fit in 128, 70 and 40 do
  f = draw(sc, 128, 128);
  CHECK(exact(f, "CHINA SOUTHERN") != nullptr && exact(f, "CHINA SOUTHERN")->font == F1Font::F8);
  CHECK(tidy(f));
  f = draw(sc, 256, 64);
  CHECK(exact(f, "CHINA SOUTHERN") != nullptr && exact(f, "CHINA SOUTHERN")->font == F1Font::F12);
}

static void test_emergency() {
  for (const auto &wh : kSizes) {
    Scene sc;
    scene(sc);
    sc.sky.p[0].emergency = true;
    F1Frame f = draw(sc, wh[0], wh[1]);
    const F1Text *t = exact(f, "SWA1555");
    CHECK(t != nullptr && t->rgb == kFlRed);
    // Red letters on black, the rest of the bar still the airline's
    CHECK(t != nullptr && px(f, t->x, t->y) == 0 && px(f, t->x + 34, t->y + 7) == 0);
    CHECK(px(f, wh[0] == 64 ? 63 : 0, 0) == kSwaBlue);
    CHECK((exact(f, "SOUTHWEST") != nullptr) == (wh[0] > 64));
    CHECK(tidy(f));
  }
  // The next plane's label too
  Scene sc;
  scene(sc);
  sc.sky.p[1].emergency = true;
  F1Frame f = draw(sc, 128, 128);
  CHECK(exact(f, "JTL939") != nullptr && exact(f, "JTL939")->rgb == kFlRed);
}

// ---- The route -----------------------------------------------------------------

static void test_no_route() {
  for (const auto &wh : kSizes) {
    Scene sc;
    scene(sc);
    sc.s.route = nullptr;
    snprintf(sc.sky.p[0].reg, sizeof(sc.sky.p[0].reg), "N7605P");
    const bool big = wh[0] == 256 || wh[1] == 128;
    F1Frame f = draw(sc, wh[0], wh[1]);
    const F1Text *t = exact(f, "N7605P");
    CHECK(t != nullptr && t->rgb == kFlGold && t->font == (big ? F1Font::F32 : F1Font::F16));
    CHECK(exact(f, big ? "Boeing 737-700" : "737-700") != nullptr);
    CHECK(exact(f, "DAL") == nullptr && exact(f, "Dallas") == nullptr);
    CHECK(tidy(f));

    // A plane that flies under its registration: the bar has it, so the type is big
    sc.sky.p[0] = plane("N5NR", "C172", 9.7f, 130.0f, 310.0f, 2150, 95.0f, 0);
    snprintf(sc.sky.p[0].reg, sizeof(sc.sky.p[0].reg), "N5NR");
    f = draw(sc, wh[0], wh[1]);
    t = exact(f, "C172");
    CHECK(t != nullptr && t->rgb == kFlGold && t->font == (big ? F1Font::F32 : F1Font::F16));
    CHECK((exact(f, "Cessna 172 Skyhawk") != nullptr) == big);
    CHECK(tidy(f));

    // Neither known: the callsign stands there
    sc.sky.p[0].reg[0] = sc.sky.p[0].type[0] = '\0';
    f = draw(sc, wh[0], wh[1]);
    int said = 0;
    for (uint8_t i = 0; i < f.nt; i++)
      said += strcmp(f.t[i].s, "N5NR") == 0 && f.t[i].y > 8 && f.t[i].rgb == kFlGold;
    CHECK(said == 1);
    CHECK(tidy(f));
  }
}

// Waco and Lubbock aren't in the city table: no cities, and every other text
// is where it was.
static void test_city_not_known() {
  for (const auto &wh : kSizes) {
    Scene sc;
    scene(sc);
    const F1Frame known = draw(sc, wh[0], wh[1]);
    set_route(sc, "ACT", "LBB");
    const F1Frame f = draw(sc, wh[0], wh[1]);
    const bool cities = wh[0] == 256 || wh[1] == 128;
    CHECK(f.nt == known.nt - (cities ? 2 : 0));
    uint8_t j = 0;
    for (uint8_t i = 0; i < known.nt; i++) {
      if (strcmp(known.t[i].s, "Dallas") == 0 || strcmp(known.t[i].s, "Houston") == 0)
        continue;
      CHECK(f.t[j].x == known.t[i].x && f.t[j].y == known.t[i].y && f.t[j].font == known.t[i].font);
      j++;
    }
    CHECK(tidy(f));
  }
}

static void test_four_letter_codes() {
  for (const auto &wh : kSizes) {
    Scene sc;
    scene(sc);
    set_route(sc, "DAL", "KGYI");
    F1Frame f = draw(sc, wh[0], wh[1]);
    const F1Font font = wh[0] == 256 ? F1Font::F32 : F1Font::F16;
    CHECK(exact(f, "DAL") != nullptr && exact(f, "DAL")->font == font);
    CHECK(exact(f, "KGYI") != nullptr && exact(f, "KGYI")->font == font);
    CHECK(tidy(f));
    // Two of them leave no room for the arrow on a single panel (64 of 62
    // pixels) or in the strip's big font (128 of 128): a size down
    set_route(sc, "KTKI", "KGYI");
    f = draw(sc, wh[0], wh[1]);
    const F1Font both = wh[0] == 64 ? F1Font::F12 : F1Font::F16;
    CHECK(exact(f, "KTKI") != nullptr && exact(f, "KTKI")->font == both);
    CHECK(exact(f, "KGYI") != nullptr && exact(f, "KGYI")->font == both);
    CHECK(tidy(f));
  }
  // "DALX" starts like Dallas's code and isn't it
  Scene sc;
  scene(sc);
  set_route(sc, "DALX", "HOU");
  F1Frame f = draw(sc, 128, 128);
  CHECK(exact(f, "Dallas") == nullptr && exact(f, "Houston") != nullptr);
}

// The arrow is between the codes and touches neither: a black column beside
// each, white and grey inside.
static void test_arrow() {
  const int gap[4][3] = {{25, 38, 21}, {26, 49, 22}, {50, 81, 31}, {41, 86, 26}};  // first x, last x, middle row
  for (int i = 0; i < 4; i++) {
    Scene sc;
    scene(sc);
    F1Frame f = draw(sc, kSizes[i][0], kSizes[i][1]);
    const int y = gap[i][2];
    int white = 0, grey = 0;
    for (int x = gap[i][0]; x <= gap[i][1]; x++) {
      white += px(f, x, y) == 0xFFFF;
      grey += px(f, x, y) == 0x9492;  // 909090
    }
    CHECK(white == (i == 2 ? 7 : 4));
    CHECK(grey >= 1);
    CHECK(px(f, gap[i][0], y) == 0 && px(f, gap[i][1], y) == 0);
  }
}

// ---- The numbers ---------------------------------------------------------------

static void test_climb_and_descend() {
  for (const auto &wh : kSizes) {
    // Rows of 1, 3, 5, 7 on a single panel; 1, 1, 3, 3, 5, 5, 7 elsewhere
    const int size = wh[0] == 64 ? 16 : 25;
    Scene sc;
    scene(sc);
    F1Frame f = draw(sc, wh[0], wh[1]);
    CHECK(count(f, kGreen) == size && count(f, kOrange) == 0);
    sc.sky.p[0].vrate_fpm = -900;
    f = draw(sc, wh[0], wh[1]);
    CHECK(count(f, kGreen) == 0 && count(f, kOrange) == size);
    // It points down: its top row is the wide one
    int top = 0;
    for (int y = 0; y < f.h && top == 0; y++)
      for (int x = 0; x < f.w; x++)
        top += px(f, x, y) == kOrange;
    CHECK(top == 7);
    sc.sky.p[0].vrate_fpm = 0;
    f = draw(sc, wh[0], wh[1]);
    CHECK(count(f, kGreen) == 0 && count(f, kOrange) == 0);
    CHECK(exact(f, "1,875") != nullptr);
  }
}

static void test_high_and_fast() {
  for (const auto &wh : kSizes) {
    Scene sc;
    scene(sc);
    // 487 kt is 560 mph; the longest type name is under the strip's plane
    sc.sky.p[0] = plane("UAL1", "B77W", 2.0f, 0.0f, 180.0f, 41000, 487.0f, 900);
    F1Frame f = draw(sc, wh[0], wh[1]);
    CHECK(exact(f, "41,000") != nullptr && exact(f, "560") != nullptr);
    CHECK(count(f, kGreen) == (wh[0] == 64 ? 16 : 25));  // the whole triangle is on the screen
    for (int y = 16; y < f.h; y++)
      CHECK(px(f, f.w - 1, y) != kGreen);
    CHECK(tidy(f));
  }
}

static void test_metric() {
  for (const auto &wh : kSizes) {
    Scene sc;
    scene(sc);
    sc.s.metric = true;
    pass_by(sc);
    F1Frame f = draw(sc, wh[0], wh[1]);
    // 1,875 ft is 571.5 m, 161 kt is 298.2 km/h
    CHECK(exact(f, "572") != nullptr && exact(f, "m") != nullptr);
    CHECK(exact(f, "298") != nullptr && exact(f, "km/h") != nullptr);
    CHECK(exact(f, "2.0 km N") != nullptr);
    if (wh[1] == 128)
      CHECK(exact(f, "4.2 km") != nullptr && exact(f, "9.7 km") != nullptr);
    CHECK(tidy(f));
  }
}

static void test_ground_and_unknown() {
  for (const auto &wh : kSizes) {
    Scene sc;
    scene(sc);
    sc.sky.p[0].ground = true;
    sc.sky.p[0].alt_ft = 0;
    F1Frame f = draw(sc, wh[0], wh[1]);
    CHECK(exact(f, "Ground") != nullptr && exact(f, "ft") == nullptr && exact(f, "mph") == nullptr);
    CHECK(count(f, kGreen) == 0);
    CHECK(tidy(f));

    scene(sc);
    sc.sky.p[0].alt_ft = kAltUnknown;
    sc.sky.p[0].gs_kt = NAN;
    f = draw(sc, wh[0], wh[1]);
    CHECK(exact(f, "ft") == nullptr && exact(f, "mph") == nullptr);
    CHECK(count(f, kGreen) == 0);
    CHECK(tidy(f));
  }
}

// ---- Where it is, and the next planes ------------------------------------------

static void test_where() {
  for (const auto &wh : kSizes) {
    Scene sc;
    scene(sc);
    pass_by(sc);
    F1Frame f = draw(sc, wh[0], wh[1]);
    CHECK(exact(f, "1.2 mi N") != nullptr && exact(f, "1.2 mi N")->rgb == kFlWhite);
    CHECK(text(f, "Over") == nullptr);

    // Three digits still fit
    sc.s.cpa.km = 0.0f;
    sc.s.cpa.secs = 179.0f;
    f = draw(sc, wh[0], wh[1]);
    const bool big = wh[0] == 256 || wh[1] == 128;
    CHECK(exact(f, big ? "Overhead in 179 s" : "Over in 179s") != nullptr);
    CHECK(tidy(f));
  }
}

static void test_next_planes() {
  Scene sc;
  scene(sc, 1);
  F1Frame f = draw(sc, 128, 128);
  CHECK(exact(f, "NEXT") == nullptr && exact(f, "JTL939") == nullptr);
  CHECK(count(f, 0x4208) == 0);
  CHECK(tidy(f));

  scene(sc, 2);
  f = draw(sc, 128, 128);
  CHECK(exact(f, "NEXT") != nullptr && exact(f, "JTL939") != nullptr && exact(f, "N5NR") == nullptr);
  CHECK(tidy(f));

  // About the second plane: the nearest is the first of the next, and it isn't
  // listed itself
  scene(sc);
  sc.s.card = 1;
  sc.s.route = nullptr;
  pass_by(sc);
  f = draw(sc, 128, 128);
  CHECK(at(f, "SWA1555", 29, 111, F1Font::F8, kFlWhite));
  CHECK(at(f, "N5NR", 29, 119, F1Font::F8, kFlLight));
  CHECK(exact(f, "JTL939") != nullptr && exact(f, "JTL939")->y < 13);
}

// ---- The tables ----------------------------------------------------------------

// Every row is an airline the page has a name for, once, with letters that
// stand out from the bar.
static void test_airline_table() {
  const int n = sizeof(kFlbPaints) / sizeof(kFlbPaints[0]);
  for (int i = 0; i < n; i++) {
    CHECK(airline_short(kFlbPaints[i].code) != nullptr);
    for (int j = 0; j < i; j++)
      CHECK(strcmp(kFlbPaints[i].code, kFlbPaints[j].code) != 0);
    const uint32_t c = kFlbPaints[i].bar;
    const int light = (int) (299 * (c >> 16) + 587 * (c >> 8 & 0xFF) + 114 * (c & 0xFF)) / 1000;
    CHECK(light <= 140 || light >= 180);
  }
}

// San Francisco, the longest name, beside every other city, both ways round:
// at least a letter's width between them.
static void test_city_table() {
  int n = 0;
  for (const char *e = kFlbCities; *e; e += strlen(e) + 1, n++) {
    char code[4] = {e[0], e[1], e[2], '\0'};
    CHECK(fl_upper(code[0]) && fl_upper(code[1]) && fl_upper(code[2]));
    CHECK(strlen(e + 3) >= 4 && (strlen(e + 3) <= 11 || strcmp(code, "SFO") == 0));
    for (const char *o = kFlbCities; o != e; o += strlen(o) + 1)
      CHECK(memcmp(o, e, 3) != 0);
    if (strcmp(code, "SFO") == 0)
      continue;
    for (int way = 0; way < 2; way++)
      for (int i = 2; i < 4; i++) {
        Scene sc;
        scene(sc);
        set_route(sc, way ? code : "SFO", way ? "SFO" : code);
        F1Frame f = draw(sc, kSizes[i][0], kSizes[i][1]);
        const F1Text *a = exact(f, way ? e + 3 : "San Francisco"), *b = exact(f, way ? "San Francisco" : e + 3);
        CHECK(a != nullptr && b != nullptr && b->x - box(*a).x1 >= 5);
        CHECK(tidy(f));
      }
  }
  CHECK(n >= 60);
}

// The longest and shortest of everything together.
static void test_any_sky_is_tidy() {
  static const char *const kCalls[] = {"SWA1555", "CSN32811", "AWI12345", "N5NR", "", "XQZ41"};
  static const char *const kRoutes[][2] = {{"DAL", "HOU"}, {"SFO", "KGYI"}, {"KTKI", "LAX"}, {"KTKI", "KGYI"}};
  static const char *const kTypesSeen[] = {"B77W", "K35R", "CL30", "ZZZZ", ""};
  static const int32_t kAlts[] = {41000, 60000, -1200, 0, kAltUnknown};
  static const int kAllSizes[5][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
  for (const auto &wh : kAllSizes)
    for (const char *call : kCalls)
      for (int r = -1; r < 4; r++)
        for (const char *type : kTypesSeen)
          for (int32_t alt : kAlts)
            for (int bits = 0; bits < 8; bits++) {
              Scene sc;
              scene(sc);
              sc.sky.p[0] = plane(call, type, 99.4f, 225.0f, 45.0f, alt, 520.0f, bits & 1 ? 900 : -900);
              snprintf(sc.sky.p[0].reg, sizeof(sc.sky.p[0].reg), "%s", bits & 1 ? "XA-ABCDE" : "");
              snprintf(sc.sky.p[2].call, sizeof(sc.sky.p[2].call), "CSN32811");
              sc.sky.p[2].dist_km = 99.4f;
              sc.sky.p[0].emergency = bits & 2;
              sc.s.metric = bits & 4;
              if (bits & 1)
                sc.s.cpa.secs = 179.4f;
              else
                pass_by(sc);
              if (r < 0)
                sc.s.route = nullptr;
              else
                set_route(sc, kRoutes[r][0], kRoutes[r][1]);
              CHECK(tidy(draw(sc, wh[0], wh[1])));
            }
}

int main() {
  test_64();
  test_128x64();
  test_256x64();
  test_192x64();
  test_128x128();
  test_bar_colors();
  test_no_airline();
  test_airline_names();
  test_emergency();
  test_no_route();
  test_city_not_known();
  test_four_letter_codes();
  test_arrow();
  test_climb_and_descend();
  test_high_and_fast();
  test_metric();
  test_ground_and_unknown();
  test_where();
  test_next_planes();
  test_airline_table();
  test_city_table();
  test_any_sky_is_tidy();
  return done("test_flights_board");
}
