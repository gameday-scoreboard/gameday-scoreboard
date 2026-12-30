// Host tests for the Flights page's trip look (components/gameday/flights_trip.h):
// how far along its route a plane is and the phase of its flight, then the look
// at each screen size. The routes run along the equator and a meridian, where
// a degree is 6371.0088 km * pi / 180 = 111.195 km, so every distance, time
// and position below is worked out by hand. Build with `make` in tests/.
#include "flights_scene_fixture.h"
#include "flights_looks.h"

using namespace fltest;

// RGB565 by hand: red >> 3, green >> 2, blue >> 3.
constexpr uint16_t kWhite565 = 0xFFFF, kGold565 = 0xFD80, kGrey565 = 0x9492;  // FFFFFF, FFB000, 909090

constexpr float kDeg = 111.195f;  // km in a degree of a great circle

// DFW at 0 N 0 E to ATL at 0 N 10 E: 1,111.95 km along the equator.
static Route equator() {
  Route r;
  r.found = true;
  snprintf(r.call, sizeof(r.call), "DAL1180");
  snprintf(r.from, sizeof(r.from), "DFW");
  snprintf(r.to, sizeof(r.to), "ATL");
  r.from_lat = 0;
  r.from_lon = 0;
  r.to_lat = 0;
  r.to_lon = 10;
  return r;
}

static Plane at(float lat, float lon, int32_t alt, float gs, int16_t vrate) {
  Plane p = plane("DAL1180", "A321", 2.0f, 0.0f, 90.0f, alt, gs, vrate);
  p.lat = lat;
  p.lon = lon;
  return p;
}

static bool near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static void test_progress() {
  const Route r = equator();
  // A degree out of ten
  FlTrip t = fl_trip(r, at(0, 1, 11400, 480, 1500));
  CHECK(near(t.from_km, kDeg, 0.05f));
  CHECK(near(t.to_km, 9 * kDeg, 0.3f));
  CHECK(near(t.done, 0.1f, 0.0005f));
  // A quarter of the way
  t = fl_trip(r, at(0, 2.5f, 35000, 450, 0));
  CHECK(near(t.done, 0.25f, 0.0005f));
  // Off the line, halfway between the ends: the same distance to each
  t = fl_trip(r, at(1, 5, 35000, 450, 0));
  CHECK(near(t.done, 0.5f, 0.0005f));
  // At either end
  CHECK(near(fl_trip(r, at(0, 0, 0, 0, 0)).done, 0.0f, 0.0005f));
  CHECK(near(fl_trip(r, at(0, 10, 0, 0, 0)).done, 1.0f, 0.0005f));
  // Along a meridian, north from 30 N to 40 N, at 35 N: halfway, 555.98 km each way
  Route m = r;
  m.from_lat = 30;
  m.from_lon = -90;
  m.to_lat = 40;
  m.to_lon = -90;
  t = fl_trip(m, at(35, -90, 35000, 450, 0));
  CHECK(near(t.done, 0.5f, 0.0005f));
  CHECK(near(t.to_km, 5 * kDeg, 0.2f));
  // A route whose ends are the same place, and the plane on it: nothing flown
  Route same = r;
  same.to_lon = 0;
  t = fl_trip(same, at(0, 0, 35000, 450, 0));
  CHECK(t.done == 0.0f);
  // An end that isn't a number (route_fits keeps these out; nothing breaks if one gets in)
  Route bad = r;
  bad.to_lat = NAN;
  t = fl_trip(bad, at(0, 1, 35000, 450, 0));
  CHECK(t.done == 0.0f && t.to_km == 0.0f);
}

static void test_time_to_go() {
  const Route r = equator();
  // 9 degrees, 1,000.76 km, at 480 kt (888.96 km/h): 1.1258 h, 67.5 min, 68
  FlTrip t = fl_trip(r, at(0, 1, 11400, 480, 1500));
  CHECK(near(t.eta_s, 4053.0f, 3.0f));
  char out[32];
  CHECK(strcmp(fl_eta_text(out, sizeof(out), t.eta_s, false), "1h 8m") == 0);
  CHECK(strcmp(fl_eta_text(out, sizeof(out), t.eta_s, true), "1h8m") == 0);
  // 7.5 degrees, 833.96 km, at 450 kt (833.40 km/h): 60.04 min
  t = fl_trip(r, at(0, 2.5f, 35000, 450, 0));
  CHECK(strcmp(fl_eta_text(out, sizeof(out), t.eta_s, false), "1h") == 0);
  // Half a degree, 55.60 km, at 278 kt (514.86 km/h): 6.48 min
  t = fl_trip(r, at(0, 9.5f, 3100, 278, -800));
  CHECK(strcmp(fl_eta_text(out, sizeof(out), t.eta_s, false), "6 min") == 0);
  CHECK(strcmp(fl_eta_text(out, sizeof(out), t.eta_s, true), "6m") == 0);
  // The rounding at the hour, and the shortest
  CHECK(strcmp(fl_eta_text(out, sizeof(out), 3564.0f, false), "59 min") == 0);
  CHECK(strcmp(fl_eta_text(out, sizeof(out), 3570.0f, false), "1h") == 0);
  CHECK(strcmp(fl_eta_text(out, sizeof(out), 3660.0f, false), "1h 1m") == 0);
  CHECK(strcmp(fl_eta_text(out, sizeof(out), 36000.0f, true), "10h") == 0);
  CHECK(strcmp(fl_eta_text(out, sizeof(out), 7.0f, false), "1 min") == 0);
  CHECK(strcmp(fl_eta_text(out, sizeof(out), 0.0f, true), "1m") == 0);
  // Just off the runway the speed is still low: no time until 10,000 ft, and
  // the same plane low on its way in keeps its time
  CHECK(std::isnan(fl_trip(r, at(0, 0.5f, 3100, 160, 1500)).eta_s));
  CHECK(std::isfinite(fl_trip(r, at(0, 0.5f, 10000, 300, 1500)).eta_s));
  // Coming down at a stop far from the route's end reads no time either
  CHECK(std::isnan(fl_trip(r, at(0, 5, 1500, 142, -700)).eta_s));
  // No speed, or taxiing: no time
  CHECK(std::isnan(fl_trip(r, at(0, 5, 35000, NAN, 0)).eta_s));
  CHECK(std::isnan(fl_trip(r, at(0, 5, 35000, 30, 0)).eta_s));
}

static void test_phase() {
  const Route r = equator();
  struct Case {
    float lon;
    int32_t alt;
    float gs;
    int16_t vrate;
    bool ground;
    FlPhase phase;
    const char *wide, *narrow, *line, *narrow_line;
  };
  const Case cases[] = {
      // 111 km out of DFW and climbing
      {1, 11400, 480, 1500, false, FlPhase::CLIMB_OUT, "Climbing out of DFW", "Climbing out", "ATL in 1h 8m",
       "ATL in 1h8m"},
      // Climbing 278 km out is past the 250 km of climbing out
      {2.5f, 24000, 450, 1000, false, FlPhase::CLIMB, "Climbing", "Climbing", "ATL in 1h", "ATL in 1h"},
      // Level, halfway: 555.98 km at 450 kt is 40.0 min
      {5, 35000, 450, 0, false, FlPhase::CRUISE, "Cruising", "Cruising", "ATL in 40 min", "ATL in 40m"},
      // 100 fpm is level
      {5, 35000, 450, 100, false, FlPhase::CRUISE, "Cruising", "Cruising", "ATL in 40 min", "ATL in 40m"},
      // Climbing past halfway
      {6, 37000, 450, 600, false, FlPhase::CLIMB, "Climbing", "Climbing", "ATL in 32 min", "ATL in 32m"},
      // Descending 333.6 km out, past the 250 km of landing: 24.0 min at 450 kt
      {7, 30000, 450, -1500, false, FlPhase::DESCEND, "Descending", "Descending", "ATL in 24 min", "ATL in 24m"},
      // Descending 55.6 km out
      {9.5f, 3100, 278, -800, false, FlPhase::LANDING, "Landing at ATL in 6 min", "Landing", "From DFW",
       "ATL in 6m"},
      // Landing with no speed
      {9.5f, 3100, NAN, -800, false, FlPhase::LANDING, "Landing at ATL", "Landing", "From DFW", "To ATL"},
      // Descending in the first half isn't landing anywhere, and low there is a stop
      // on the way: no time, since the speed isn't the trip's
      {1, 9000, 300, -1200, false, FlPhase::DESCEND, "Descending", "Descending", "To ATL", "To ATL"},
      // On the ground at each end
      {0.01f, 0, 12, 0, true, FlPhase::GROUND, "On the ground at DFW", "On ground", "To ATL", "To ATL"},
      {9.99f, 0, 12, 0, true, FlPhase::GROUND, "On the ground at ATL", "On ground", "From DFW", "At ATL"},
      // No altitude: the climb rate still says which way it goes. 0.18 degrees, 20.0 km,
      // from ATL at 278 kt is 2.3 min
      {1, kAltUnknown, 480, 1500, false, FlPhase::CLIMB_OUT, "Climbing out of DFW", "Climbing out", "ATL in 1h 8m",
       "ATL in 1h8m"},
      {9.82f, kAltUnknown, 278, -1500, false, FlPhase::LANDING, "Landing at ATL in 2 min", "Landing", "From DFW",
       "ATL in 2m"},
      // No altitude and no climb rate says nothing about the phase: 2 min out could be
      // landing, so it isn't called cruising, there or halfway
      {9.82f, kAltUnknown, 278, 0, false, FlPhase::FLYING, "In flight", "In flight", "ATL in 2 min", "ATL in 2m"},
      {5, kAltUnknown, 450, 0, false, FlPhase::FLYING, "In flight", "In flight", "ATL in 40 min", "ATL in 40m"},
      // Level but low near an end: on approach or departure (seen on a panel: an A319
      // at 550 ft a mile from DFW with no climb rate). 55.6 km at 278 kt is 6.48 min
      {9.5f, 550, 278, 0, false, FlPhase::LANDING, "Landing at ATL in 6 min", "Landing", "From DFW", "ATL in 6m"},
      {1, 3000, 250, 0, false, FlPhase::CLIMB_OUT, "Climbing out of DFW", "Climbing out", "To ATL", "To ATL"},
      // 10,000 ft is no longer low, and low in the middle is just level,
      // with no time
      {9.5f, 10000, 278, 0, false, FlPhase::CRUISE, "Cruising", "Cruising", "ATL in 6 min", "ATL in 6m"},
      {5, 4000, 250, 0, false, FlPhase::CRUISE, "Cruising", "Cruising", "To ATL", "To ATL"},
  };
  for (const Case &c : cases) {
    Plane p = at(0, c.lon, c.alt, c.gs, c.vrate);
    p.ground = c.ground;
    const FlTrip t = fl_trip(r, p);
    char out[32];
    CHECK(t.phase == c.phase);
    CHECK(strcmp(fl_phase_text(out, sizeof(out), t, r, false), c.wide) == 0);
    if (strcmp(out, c.wide) != 0)
      printf("  phase at %.2f E: \"%s\"\n", (double) c.lon, out);
    CHECK(strcmp(fl_phase_text(out, sizeof(out), t, r, true), c.narrow) == 0);
    CHECK(strcmp(fl_trip_line(out, sizeof(out), t, r, false), c.line) == 0);
    if (strcmp(out, c.line) != 0)
      printf("  line at %.2f E: \"%s\"\n", (double) c.lon, out);
    CHECK(strcmp(fl_trip_line(out, sizeof(out), t, r, true), c.narrow_line) == 0);
    if (strcmp(out, c.narrow_line) != 0)
      printf("  narrow line at %.2f E: \"%s\"\n", (double) c.lon, out);
  }
}

// ---- The look ----------------------------------------------------------------

struct TripScene {
  Scene sc;
  Route r;
};

// The mockup's two: DAL1180 just out of DFW, and SWA2265 about to land.
static void climbing(TripScene &t) {
  scene(t.sc);
  t.r = equator();
  t.sc.sky.p[0] = at(0, 1, 11400, 480, 1500);
  t.sc.s.route = &t.r;
}

static void landing(TripScene &t) {
  scene(t.sc);
  t.r = equator();
  t.sc.sky.p[0] = at(0, 9.5f, 3100, 278, -800);
  snprintf(t.sc.sky.p[0].call, sizeof(t.sc.sky.p[0].call), "SWA2265");
  snprintf(t.sc.sky.p[0].type, sizeof(t.sc.sky.p[0].type), "B38M");
  t.sc.s.route = &t.r;
}

static F1Frame draw(const TripScene &t, int w, int h, uint8_t looks = fl_look_bit(FlLook::TRIP)) {
  F1Frame f = frame(w, h);
  fl_draw_look(fl_look_now(looks, 0, t.sc.s.route != nullptr, true), f, t.sc.s);
  return f;
}

static const F1Text *exact(const F1Frame &f, const char *s) {
  for (uint8_t i = 0; i < f.nt; i++)
    if (strcmp(f.t[i].s, s) == 0)
      return &f.t[i];
  return nullptr;
}

static bool is_at(const F1Frame &f, const char *s, int x, int y, F1Font font, uint32_t rgb) {
  const F1Text *t = exact(f, s);
  if (t != nullptr && t->x == x && t->y == y && t->font == font && t->rgb == rgb)
    return true;
  if (t == nullptr)
    printf("  %dx%d: no \"%s\"\n", f.w, f.h, s);
  else
    printf("  %dx%d: \"%s\" at %d,%d font %d color %06x\n", f.w, f.h, s, t->x, t->y, (int) t->font, (unsigned) t->rgb);
  return false;
}

static int row_count(const F1Frame &f, int y, uint16_t c) {
  int n = 0;
  for (int x = 0; x < f.w; x++)
    n += px(f, x, y) == c;
  return n;
}

// Every text inside the frame, none over another, none cut at 25 letters.
static bool tidy(const F1Frame &f) {
  static const int kW[4] = {5, 6, 8, 16}, kH[4] = {8, 12, 16, 32};
  bool ok = f.nt > 0 && f.nt < kF1Texts;
  for (uint8_t i = 0; i < f.nt; i++) {
    const F1Text &a = f.t[i];
    const int n = (int) strlen(a.s), ax1 = a.x + n * kW[(int) a.font], ay1 = a.y + kH[(int) a.font];
    if (a.x < 0 || a.y < 0 || ax1 > f.w || ay1 > f.h || n > 24) {
      printf("  %dx%d: \"%s\" is outside\n", f.w, f.h, a.s);
      ok = false;
    }
    for (uint8_t j = 0; j < i; j++) {
      const F1Text &b = f.t[j];
      const int bn = (int) strlen(b.s), bx1 = b.x + bn * kW[(int) b.font], by1 = b.y + kH[(int) b.font];
      if (a.x < bx1 && b.x < ax1 && a.y < by1 && b.y < ay1) {
        printf("  %dx%d: \"%s\" over \"%s\"\n", f.w, f.h, a.s, b.s);
        ok = false;
      }
    }
  }
  return ok;
}

static void test_128x64() {
  TripScene t;
  climbing(t);
  F1Frame f = draw(t, 128, 64);
  CHECK(is_at(f, "DAL1180", 1, 0, F1Font::F16, kFlWhite));
  // 128 - 2 - 56 - 5 = 65 pixels for the type: "A321" in F12, against the right edge
  CHECK(is_at(f, "A321", 103, 2, F1Font::F12, kFlLight));
  CHECK(is_at(f, "DFW", 1, 18, F1Font::F16, kFlWhite));
  CHECK(is_at(f, "ATL", 102, 18, F1Font::F16, kFlWhite));
  CHECK(is_at(f, "Climbing out of DFW", 1, 40, F1Font::F12, kFlCyan));
  CHECK(is_at(f, "ATL in 1h 8m", 1, 56, F1Font::F8, kFlWhite));
  CHECK(is_at(f, "11,400 ft", 82, 56, F1Font::F8, kFlGrey));
  // The line runs from 28 (1 + 24 + 3) to 99 (126 - 24 - 3); the arrow's tip at
  // 28 + 5 + 0.1 * 66 rounded, 40. Gold from 28 to 34 every other pixel, grey
  // from 99 down to 42 every third: 28, 30, 32, 34 and 99, 96, ..., 42
  CHECK(px(f, 40, 26) == kWhite565 && px(f, 41, 26) != kWhite565);
  CHECK(row_count(f, 26, kGold565) == 4);
  CHECK(row_count(f, 26, kGrey565) == 20);
  CHECK(px(f, 28, 26) == kGold565 && px(f, 99, 26) == kGrey565);
  // A rule of dots across at 37
  CHECK(row_count(f, 37, 0x4208) == 64);  // 404040
  CHECK(tidy(f));

  landing(t);
  f = draw(t, 128, 64);
  CHECK(is_at(f, "SWA2265", 1, 0, F1Font::F16, kFlWhite));
  CHECK(is_at(f, "737 MAX 8", 73, 2, F1Font::F12, kFlLight));
  // 23 letters are 138 pixels in F12: down to F8, centered in the F12 row
  CHECK(is_at(f, "Landing at ATL in 6 min", 1, 42, F1Font::F8, kFlCyan));
  CHECK(is_at(f, "From DFW", 1, 56, F1Font::F8, kFlWhite));
  CHECK(is_at(f, "3,100 ft", 87, 56, F1Font::F8, kFlGrey));
  // 0.95 along: 33 + 62.7 rounded, 96; nothing grey left but 99
  CHECK(px(f, 96, 26) == kWhite565 && px(f, 97, 26) != kWhite565);
  CHECK(row_count(f, 26, kGrey565) == 1);
  CHECK(tidy(f));
}

static void test_64() {
  TripScene t;
  climbing(t);
  F1Frame f = draw(t, 64, 64);
  CHECK(is_at(f, "DAL1180", 1, 0, F1Font::F8, kFlWhite));
  // 64 - 2 - 35 - 5 = 22 pixels: "A321" is 20
  CHECK(is_at(f, "A321", 43, 0, F1Font::F8, kFlLight));
  CHECK(is_at(f, "DFW", 0, 10, F1Font::F12, kFlWhite));
  CHECK(is_at(f, "ATL", 45, 10, F1Font::F12, kFlWhite));
  // 12 letters are 72 pixels in F12
  CHECK(is_at(f, "Climbing out", 1, 29, F1Font::F8, kFlCyan));
  CHECK(is_at(f, "ATL in 1h8m", 1, 42, F1Font::F8, kFlWhite));
  CHECK(is_at(f, "11,400 ft", 1, 52, F1Font::F8, kFlGrey));
  // The line from 21 to 42, the tip at 21 + 3 + 0.1 * 18 rounded, 26
  CHECK(px(f, 26, 16) == kWhite565 && px(f, 27, 16) != kWhite565);
  CHECK(tidy(f));

  landing(t);
  f = draw(t, 64, 64);
  CHECK(is_at(f, "Landing", 1, 27, F1Font::F12, kFlCyan));
  CHECK(is_at(f, "ATL in 6m", 1, 42, F1Font::F8, kFlWhite));
  // "737 MAX 8" is 45 pixels: no room beside the label
  CHECK(exact(f, "737 MAX 8") == nullptr);
  CHECK(tidy(f));
}

static void test_wider() {
  TripScene t;
  landing(t);
  // 192: 23 letters in F12 are 138, so the phase keeps F12
  F1Frame f = draw(t, 192, 64);
  CHECK(is_at(f, "Landing at ATL in 6 min", 1, 40, F1Font::F12, kFlCyan));
  CHECK(is_at(f, "ATL", 166, 18, F1Font::F16, kFlWhite));
  CHECK(tidy(f));
  // 256: F16, 184 pixels
  f = draw(t, 256, 64);
  CHECK(is_at(f, "Landing at ATL in 6 min", 1, 40, F1Font::F16, kFlCyan));
  CHECK(is_at(f, "3,100 ft", 215, 56, F1Font::F8, kFlGrey));
  CHECK(tidy(f));
}

static void test_128x128() {
  TripScene t;
  climbing(t);
  F1Frame f = draw(t, 128, 128);
  CHECK(is_at(f, "DAL1180", 1, 2, F1Font::F16, kFlWhite));
  CHECK(is_at(f, "DFW", 1, 28, F1Font::F16, kFlWhite));
  CHECK(is_at(f, "ATL", 102, 28, F1Font::F16, kFlWhite));
  // The cities under the codes, kept on the screen: Dallas from 13 - 15 moves to 1,
  // Atlanta from 114 - 17 = 97 ends at 132, so moves to 127 - 35 = 92
  CHECK(is_at(f, "Dallas", 1, 47, F1Font::F8, kFlGrey));
  CHECK(is_at(f, "Atlanta", 92, 47, F1Font::F8, kFlGrey));
  CHECK(is_at(f, "Climbing out of DFW", 1, 64, F1Font::F12, kFlCyan));
  CHECK(is_at(f, "ATL in 1h 8m", 1, 80, F1Font::F12, kFlWhite));
  CHECK(is_at(f, "11,400", 1, 96, F1Font::F12, kFlWhite));
  // 480 kt is 552.4 mph: "552" in F12 and " mph" small, 126 - (18 + 2 + 15) = 91
  CHECK(is_at(f, "552", 91, 96, F1Font::F12, kFlWhite));
  CHECK(tidy(f));
}

// Picked with no route known, the look is the board's card.
static void test_no_route() {
  TripScene t;
  climbing(t);
  t.sc.s.route = nullptr;
  F1Frame f = frame(128, 64);
  fl_draw_look(fl_look_now(fl_look_bit(FlLook::TRIP), 0, false, true), f, t.sc.s);
  F1Frame g = frame(128, 64);
  // frame() clears the one buffer both share, so compare the texts
  fl_board(g, t.sc.s);
  CHECK(f.nt == g.nt && f.nt > 0);
  for (uint8_t i = 0; i < f.nt && i < g.nt; i++)
    CHECK(strcmp(f.t[i].s, g.t[i].s) == 0 && f.t[i].x == g.t[i].x && f.t[i].y == g.t[i].y);
  CHECK(exact(f, "Climbing out of DFW") == nullptr);
}

static void test_emergency() {
  TripScene t;
  climbing(t);
  t.sc.sky.p[0].emergency = true;
  CHECK(is_at(draw(t, 128, 64), "DAL1180", 1, 0, F1Font::F16, kFlRed));
}

// Every size, both code lengths, every phase, the longest label and type,
// metric, unknown altitude and speed: nothing off the screen or overlapping.
static void test_any_trip_is_tidy() {
  static const int kAllSizes[5][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
  static const char *const kCodes[][2] = {{"DFW", "ATL"}, {"KDFW", "EGLL"}, {"DFW", "EGLL"}};
  static const float kLons[] = {0, 0.01f, 1, 2.5f, 5, 7, 9.5f, 9.99f, 10, 11};
  static const int16_t kRates[] = {-3000, 0, 3000};
  static const char *const kLabels[][2] = {{"DAL1180", "A321"}, {"CSN32811", "B77W"}, {"N5NR", "C172"}};
  for (const auto &wh : kAllSizes)
    for (const auto &codes : kCodes)
      for (float lon : kLons)
        for (int16_t rate : kRates)
          for (const auto &label : kLabels)
            for (int bits = 0; bits < 16; bits++) {
              TripScene t;
              climbing(t);
              snprintf(t.r.from, sizeof(t.r.from), "%s", codes[0]);
              snprintf(t.r.to, sizeof(t.r.to), "%s", codes[1]);
              Plane &p = t.sc.sky.p[0];
              p = at(0, lon, bits & 1 ? kAltUnknown : 41000, bits & 2 ? NAN : 487, rate);
              snprintf(p.call, sizeof(p.call), "%s", label[0]);
              snprintf(p.type, sizeof(p.type), "%s", label[1]);
              p.ground = bits & 4;
              p.emergency = bits & 8;
              t.sc.s.metric = bits & 1;
              CHECK(tidy(draw(t, wh[0], wh[1])));
            }
}

int main() {
  test_progress();
  test_time_to_go();
  test_phase();
  test_128x64();
  test_64();
  test_wider();
  test_128x128();
  test_no_route();
  test_emergency();
  test_any_trip_is_tidy();
  return done("test_flights_trip");
}
