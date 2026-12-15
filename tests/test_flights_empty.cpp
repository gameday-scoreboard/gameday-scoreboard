// Host tests for the Flights page with no plane within its distance
// (components/gameday/flights_empty.h). Build with `make` in tests/.
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

#include "flights_scene_fixture.h"
#include "flights_empty.h"

using namespace fltest;

#define CHECK_NEAR(a, b, tol) CHECK(std::fabs((double) (a) - (double) (b)) <= (tol))
#define CHECK_STR(a, b) CHECK(std::string(a) == std::string(b))

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// Home in Coppell, Texas, as the adsb.lol fixture was read around.
static const float kLat = 32.96f, kLon = -96.99f;

static void test_far_distance() {
  // 50 mi is 80.47 km; 80 km in metric; the owner's own 50 mi or 80 km
  // step is as far already
  CHECK_NEAR(fl_far_km(1, false), 80.4672, 0.01);
  CHECK_NEAR(fl_far_km(1, true), 80.0, 0.01);
  CHECK_NEAR(fl_far_km(4, false), 80.4672, 0.01);
  CHECK_NEAR(fl_far_km(4, true), 80.0, 0.01);
  CHECK_NEAR(fl_far_km(0, false), 80.4672, 0.01);
}

static void test_choice() {
  // Farther out once a read has looked farther; the message until then
  CHECK(fl_empty_screen(0, true, true, true) == FlEmpty::FARTHER);
  CHECK(fl_empty_screen(0, false, true, true) == FlEmpty::MESSAGE);
  // The weather with a forecast, the message without
  CHECK(fl_empty_screen(1, true, true, true) == FlEmpty::WEATHER);
  CHECK(fl_empty_screen(1, false, false, true) == FlEmpty::MESSAGE);
  // The clock once the time is set
  CHECK(fl_empty_screen(2, false, true, true) == FlEmpty::CLOCK);
  CHECK(fl_empty_screen(2, false, true, false) == FlEmpty::MESSAGE);

  // The recorded DFW read: its nearest plane is 1.922 nm (3.56 km) out
  std::string json = slurp("fixtures/flights_adsblol_point_dfw25.json");
  Sky s;
  CHECK(parse_sky(json, kLat, kLon, 25 * 1.852f, s));
  CHECK(fl_far_after(0, s, 3.0f));    // none within 3 km: look farther
  CHECK(!fl_far_after(0, s, 4.0f));   // one within 4 km
  CHECK(!fl_far_after(1, s, 3.0f));   // the weather picked: never farther

  // Nothing to show farther out: only a read that went out that far may say
  // none is there. A 5 mi read (8.05 km) that just switched on looking
  // farther says where the next read looks; a 50 mi read (80.47 km) says none.
  char sub[40];
  fl_far_none(sub, sizeof(sub), "50 mi", 8.05f, 80.47f);
  CHECK(std::string(sub) == "Looking out 50 mi");
  fl_far_none(sub, sizeof(sub), "50 mi", 80.47f, 80.47f);
  CHECK(std::string(sub) == "No planes within 50 mi");
  fl_far_none(sub, sizeof(sub), "80 km", 0.0f, 80.0f);  // no read yet
  CHECK(std::string(sub) == "Looking out 80 km");
  fl_far_none(sub, sizeof(sub), "120 km", 120.0f, 120.0f);  // the owner's own distance is past 80 km
  CHECK(std::string(sub) == "No planes within 120 km");
  CHECK(!fl_far_after(2, s, 3.0f));
  Sky none;
  CHECK(fl_far_after(0, none, 16.09f));  // an empty read

  char line[32];
  fl_planes_line(line, sizeof(line), 0, "10 mi", true);
  CHECK_STR(line, "No planes within 10 mi");
  fl_planes_line(line, sizeof(line), 1, "15 km", true);
  CHECK_STR(line, "1 plane within 15 km");
  fl_planes_line(line, sizeof(line), 16, "10 mi", true);
  CHECK_STR(line, "16 planes within 10 mi");
  fl_planes_line(line, sizeof(line), 0, "10 mi", false);
  CHECK_STR(line, "Quiet sky");
  fl_planes_line(line, sizeof(line), 3, "10 mi", false);
  CHECK_STR(line, "3 planes");
}

// Looking farther out: the fixture's planes as if 10 to 40 km out, the
// radar's ring at 50 mi.
static void test_quiet() {
  Scene sc;
  scene(sc);
  for (int i = 0; i < sc.sky.n; i++)
    sc.sky.p[i].dist_km *= 3.5f;  // SWA1555 7 km out, EJA926 39.9 km
  sc.s.radius_km = fl_far_km(1, false);
  sc.s.radius = "50 mi";
  sc.s.route = &sc.route;

  F1Frame f = frame(128, 64);
  fl_quiet(f, sc.s, "50 mi");
  CHECK(text(f, "Quiet sky") != nullptr);
  CHECK(text(f, "Looking") != nullptr);
  CHECK(text(f, "out 50 mi") != nullptr);
  const F1Text *t = text(f, "SWA1555");
  CHECK(t != nullptr && t->rgb == kFlGold && t->x == 67);
  CHECK(text(f, "4.3 mi N") != nullptr);  // 7 km
  CHECK(text(f, "DAL > HOU") != nullptr);
  // The radar left: home in white at its centre (SWA1555's mark, 2.6 px
  // north, covers the top of it)
  CHECK(px(f, 30, 33) == f1_565(kFlWhite));
  // No route: no route line
  sc.s.route = nullptr;
  f = frame(128, 64);
  fl_quiet(f, sc.s, "50 mi");
  CHECK(text(f, "DAL") == nullptr);

  f = frame(64, 64);
  fl_quiet(f, sc.s, "50 mi");
  const F1Text *quiet = text(f, "Quiet");
  CHECK(quiet != nullptr);
  t = text(f, "50mi");
  CHECK(t != nullptr && t->x + 20 == 63);
  // The two share a line: they mustn't run into each other (a panel showed
  // "Quiet sk50mi" with "Quiet sky" there)
  CHECK(quiet != nullptr && t != nullptr && quiet->x + f1_text_w(quiet->s, quiet->font) < t->x);
  f = frame(64, 64);
  fl_quiet(f, sc.s, "80 km");
  quiet = text(f, "Quiet");
  t = text(f, "80km");
  CHECK(quiet != nullptr && t != nullptr && quiet->x + f1_text_w(quiet->s, quiet->font) < t->x);
  f = frame(64, 64);
  fl_quiet(f, sc.s, "50 mi");
  CHECK(text(f, "SWA1555") != nullptr);
  CHECK(text(f, "4.3mi") != nullptr);

  f = frame(128, 128);
  sc.s.route = &sc.route;
  fl_quiet(f, sc.s, "80 km");
  CHECK(text(f, "Quiet sky, out 80 km") != nullptr);
  t = text(f, "SWA1555");
  CHECK(t != nullptr && t->font == F1Font::F12);
  CHECK(text(f, "DAL > HOU") != nullptr);
}

static void test_clock_page() {
  char d[24];
  fl_date_text(d, sizeof(d), 1, 12, 14, true);  // Monday, December 14, 2026
  CHECK_STR(d, "Monday, Dec 14");
  fl_date_text(d, sizeof(d), 1, 12, 14, false);
  CHECK_STR(d, "Mon Dec 14");
  fl_date_text(d, sizeof(d), 6, 1, 2, true);
  CHECK_STR(d, "Saturday, Jan 2");
  fl_date_text(d, sizeof(d), 7, 1, 2, true);  // out of range
  CHECK_STR(d, "");
  fl_date_text(d, sizeof(d), 0, 13, 2, true);
  CHECK_STR(d, "");

  // 6:05 PM on two panels: 64 px of digits and AM or PM beside, centred
  F1Frame f = frame(128, 64);
  fl_clock(f, 18, 5, "Monday, Dec 14", "No planes within 10 mi");
  const F1Text *t = text(f, "6:05");
  CHECK(t != nullptr && t->font == F1Font::F32 && t->x == (128 - 64 - 2 - 16) / 2);
  const F1Text *a = text(f, "PM");
  CHECK(a != nullptr && t != nullptr && a->x == t->x + 66 && a->y == t->y + 16);
  CHECK(text(f, "Monday, Dec 14") != nullptr);
  CHECK(text(f, "No planes within 10 mi") != nullptr);
  // Midnight and noon are 12
  f = frame(128, 64);
  fl_clock(f, 0, 0, "", "");
  CHECK(text(f, "12:00") != nullptr && text(f, "AM") != nullptr);
  f = frame(128, 64);
  fl_clock(f, 12, 30, "", "");
  CHECK(text(f, "12:30") != nullptr && text(f, "PM") != nullptr);
  // One panel: the 16 px digits
  f = frame(64, 64);
  fl_clock(f, 9, 41, "Mon Dec 14", "Quiet sky");
  t = text(f, "9:41");
  CHECK(t != nullptr && t->font == F1Font::F16);
  CHECK(text(f, "Mon Dec 14") != nullptr);
  CHECK(text(f, "Quiet sky") != nullptr);
}

int main() {
  test_far_distance();
  test_choice();
  test_quiet();
  test_clock_page();
  return done("test_flights_empty");
}
