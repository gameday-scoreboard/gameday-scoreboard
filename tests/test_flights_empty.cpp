// Host tests for the Flights page with no plane within its distance, and the
// Space Station passing over (components/gameday/flights_empty.h,
// flights_iss.h). The station's angles were worked out apart from the code:
// home and the station as vectors from the Earth's centre, and the angle of
// the line between them over home's horizon. Build with `make` in tests/.
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

#include "flights_scene_fixture.h"
#include "flights_empty.h"
#include "flights_rare.h"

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

static Iss station(float lat, float lon, float alt_km) {
  Iss s;
  s.lat = lat;
  s.lon = lon;
  s.alt_km = alt_km;
  return s;
}

static void test_parse() {
  // wheretheiss.at on 2026-12-14, over Ukraine in sunlight
  std::string json = slurp("fixtures/flights_iss_daylight.json");
  Iss s;
  CHECK(parse_iss(json, s));
  CHECK_NEAR(s.lat, 51.778387807215, 1e-4);
  CHECK_NEAR(s.lon, 24.022795125858, 1e-4);
  CHECK_NEAR(s.alt_km, 419.3758681559, 1e-3);
  CHECK(s.sunlit);
  CHECK_NEAR(s.sun_lat, -23.214013967664, 1e-4);
  CHECK_NEAR(s.sun_lon, 68.396242911089, 1e-4);
  CHECK(s.at == 1797232857LL);

  // In the Earth's shadow, and the sun's longitude past 180 is west
  std::string dark = R"({"latitude":-10.5,"longitude":-170.25,"altitude":421.2,"visibility":"eclipsed",)"
                     R"("solar_lat":-23.2,"solar_lon":238.786,"timestamp":1797236000})";
  CHECK(parse_iss(dark, s));
  CHECK(!s.sunlit);
  CHECK_NEAR(s.sun_lon, 238.786 - 360.0, 1e-3);
  CHECK_NEAR(s.lon, -170.25, 1e-4);

  // "visible": lit by the sun over a place in darkness (wheretheiss.at's
  // word for 2026-12-14 7:23 AM Central over Texas)
  std::string seen = R"({"latitude":30.1,"longitude":-90.2,"altitude":420.5,"visibility":"visible"})";
  CHECK(parse_iss(seen, s));
  CHECK(s.sunlit);

  // A missing or impossible position leaves the last one as it was
  Iss keep = station(1.0f, 2.0f, 400.0f);
  std::string no_lat = R"({"longitude":24.0,"altitude":419.0,"visibility":"daylight"})";
  CHECK(!parse_iss(no_lat, keep));
  std::string low = R"({"latitude":10.0,"longitude":24.0,"altitude":12.0})";
  CHECK(!parse_iss(low, keep));
  std::string text = "Too Many Requests";
  CHECK(!parse_iss(text, keep));
  std::string cut = R"({"latitude":51.77,"longitu)";
  CHECK(!parse_iss(cut, keep));
  std::string empty;
  CHECK(!parse_iss(empty, keep));
  CHECK_NEAR(keep.lat, 1.0, 1e-6);
  CHECK_NEAR(keep.alt_km, 400.0, 1e-6);

  // No visibility or sun at all: a position still, never bright
  std::string bare = R"({"latitude":33.5,"longitude":-97.5,"altitude":420})";
  CHECK(parse_iss(bare, s));
  CHECK(!s.sunlit);
  CHECK(!std::isfinite(s.sun_lat));
  IssLook l = iss_look(kLat, kLon, s);
  CHECK(!l.bright);
  CHECK_STR(iss_seen_text(l), "In shadow");
}

static void test_angles() {
  // Straight overhead
  IssLook l = iss_look(kLat, kLon, station(kLat, kLon, 420.0f));
  CHECK_NEAR(l.up_deg, 90.0, 0.05);
  CHECK_NEAR(l.ground_km, 0.0, 0.01);

  // Over Colorado: 17.54 degrees up at 323.35, northwest
  l = iss_look(kLat, kLon, station(40.0f, -104.0f, 420.0f));
  CHECK_NEAR(l.up_deg, 17.54, 0.3);
  CHECK_NEAR(l.az_deg, 323.35, 0.3);
  CHECK_STR(compass8(l.az_deg), "NW");

  // Over western Oklahoma: 48.78 degrees up at 327.37
  l = iss_look(kLat, kLon, station(35.5f, -99.0f, 420.0f));
  CHECK_NEAR(l.up_deg, 48.78, 0.3);
  CHECK_NEAR(l.az_deg, 327.37, 0.3);
  char look[32], up[16];
  iss_look_text(l, true, look, sizeof(look), up, sizeof(up));
  CHECK_STR(look, "Look NW, 49\xC2\xB0 up");
  CHECK_STR(up, "");
  iss_look_text(l, false, look, sizeof(look), up, sizeof(up));
  CHECK_STR(look, "Look NW");
  CHECK_STR(up, "49\xC2\xB0 up");

  // Off Miami: 3.76 degrees up in the southeast, under the 10 the page needs
  l = iss_look(kLat, kLon, station(25.0f, -80.0f, 420.0f));
  CHECK_NEAR(l.up_deg, 3.76, 0.3);
  CHECK_NEAR(l.az_deg, 113.83, 0.3);
  CHECK(l.up_deg < kIssMinUpDeg);

  // The recorded position, over Ukraine: well under the horizon
  Iss rec;
  std::string json = slurp("fixtures/flights_iss_daylight.json");
  CHECK(parse_iss(json, rec));
  l = iss_look(kLat, kLon, rec);
  CHECK_NEAR(l.up_deg, -38.25, 0.3);
  CHECK_NEAR(l.az_deg, 32.49, 0.3);

  // Elevation by ground distance at 420 km up: 17.59 at 1,000 km, 9.84 at
  // 1,400 (not yet shown), on the horizon at 2,252
  CHECK_NEAR(iss_up_deg(1000.0f, 420.0f), 17.59, 0.05);
  CHECK_NEAR(iss_up_deg(1400.0f, 420.0f), 9.84, 0.05);
  CHECK(iss_up_deg(1400.0f, 420.0f) < kIssMinUpDeg);
  CHECK_NEAR(iss_up_deg(2252.4f, 420.0f), 0.0, 0.05);
  CHECK(iss_up_deg(2500.0f, 420.0f) < 0.0f);

  // No position: unknown, never up
  l = iss_look(kLat, kLon, Iss{});
  CHECK(l.up_deg < kIssMinUpDeg);
  CHECK(!std::isfinite(l.ground_km));
}

static void test_bright() {
  // The recorded read: sunlit, and the sun 73.87 degrees under Coppell's
  // horizon (night there), so bright
  Iss rec;
  std::string json = slurp("fixtures/flights_iss_daylight.json");
  CHECK(parse_iss(json, rec));
  IssLook l = iss_look(kLat, kLon, rec);
  CHECK_NEAR(l.sun_deg, -73.87, 0.3);
  CHECK(l.bright);
  CHECK_STR(iss_seen_text(l), "Bright");

  // The sun at 23 S, 97 W: 34.04 degrees up at home, a daytime sky
  Iss s = station(35.5f, -99.0f, 420.0f);
  s.sunlit = true;
  s.sun_lat = -23.0f;
  s.sun_lon = -97.0f;
  l = iss_look(kLat, kLon, s);
  CHECK_NEAR(l.sun_deg, 34.04, 0.3);
  CHECK(!l.bright);
  CHECK_STR(iss_seen_text(l), "Daytime");

  // The sun at 23 S, 83 E: 80.04 under; the station in the Earth's shadow
  s.sun_lon = 83.0f;
  s.sunlit = false;
  l = iss_look(kLat, kLon, s);
  CHECK_NEAR(l.sun_deg, -80.04, 0.3);
  CHECK(!l.bright);
  CHECK_STR(iss_seen_text(l), "In shadow");

  // Twilight: the sun under the horizon but above -6 is still too light
  s.sunlit = true;
  s.sun_lat = kLat - 94.0f;  // 94 degrees of arc south along home's meridian: the sun 4 under
  s.sun_lon = kLon;
  l = iss_look(kLat, kLon, s);
  CHECK_NEAR(l.sun_deg, -4.0, 0.1);
  CHECK(!l.bright);
  s.sun_lat = kLat - 97.0f;  // 7 under: dark enough
  l = iss_look(kLat, kLon, s);
  CHECK_NEAR(l.sun_deg, -7.0, 0.1);
  CHECK(l.bright);
}

static void test_advance_and_gap() {
  // Two reads 15 s apart, crossing the date line: a degree north and a
  // degree east each, so 15 s later another
  Iss a = station(10.0f, 179.5f, 420.0f), b = station(11.0f, -179.5f, 420.0f);
  a.at = 1000;
  b.at = 1015;
  Iss c = iss_advance(a, b, 15.0f);
  CHECK_NEAR(c.lat, 12.0, 1e-3);
  CHECK_NEAR(c.lon, -178.5, 1e-3);
  c = iss_advance(a, b, 0.0f);
  CHECK_NEAR(c.lon, -179.5, 1e-3);
  // Too far apart, the same time, or out of order: the newest as it is
  a.at = 1015 - 151;
  CHECK_NEAR(iss_advance(a, b, 15.0f).lat, 11.0, 1e-6);
  a.at = 1015;
  CHECK_NEAR(iss_advance(a, b, 15.0f).lat, 11.0, 1e-6);
  a.at = 1020;
  CHECK_NEAR(iss_advance(a, b, 15.0f).lat, 11.0, 1e-6);
  // Only one read so far
  CHECK_NEAR(iss_advance(Iss{}, b, 15.0f).lat, 11.0, 1e-6);

  // Every 15 s within 2,500 km, every 2 minutes farther or unknown
  IssLook l;
  l.ground_km = 2400.0f;
  CHECK(iss_gap_ms(l) == 15000);
  l.ground_km = 2600.0f;
  CHECK(iss_gap_ms(l) == 120000);
  CHECK(iss_gap_ms(IssLook{}) == 120000);
  // The station can't rise between two far reads: 2 minutes at 7.7 km/s
  // from 2,500 km is still 1,580 km out, under 10 degrees
  CHECK(iss_up_deg(kIssNearKm - 7.7f * kIssFarMs / 1000.0f, 420.0f) < kIssMinUpDeg);
}

// Whether a new read logs a pass, from the two reads as they were read.
// Due north of home along the meridian, a degree of latitude is 111.19 km:
// 12.6 degrees is 1,401 km out (9.8 up, under 10) and 9.0 is 1,001 km
// (17.5 up), the elevations test_angles worked out by hand.
static void test_pass_change() {
  Iss low = station(kLat + 12.6f, kLon, 420.0f), high = station(kLat + 9.0f, kLon, 420.0f);
  low.at = 1000;
  high.at = 1015;
  CHECK(iss_look(kLat, kLon, low).up_deg < kIssMinUpDeg);
  CHECK(iss_look(kLat, kLon, high).up_deg > kIssMinUpDeg);
  // Rising through 10 degrees between two reads 15 s apart, and setting
  CHECK(iss_pass_change(kLat, kLon, &low, high) == IssPass::ROSE);
  CHECK(iss_pass_change(kLat, kLon, &high, low) == IssPass::SET);
  // Up both times, or under both times: nothing to log
  Iss higher = station(kLat + 5.0f, kLon, 420.0f);
  CHECK(iss_pass_change(kLat, kLon, &high, higher) == IssPass::NONE);
  Iss far = station(kLat + 30.0f, kLon, 420.0f);
  CHECK(iss_pass_change(kLat, kLon, &far, low) == IssPass::NONE);
  // The old way moved the last read on to the new one's time first, which
  // put it where the new read is: the same side of 10 degrees, no line.
  // From the stored read as it was, the rise shows.
  const Iss moved = iss_advance(low, high, 0.0f);
  CHECK(iss_pass_change(kLat, kLon, &moved, high) == IssPass::NONE);
  // No recent read before it (the first, or Flights back after a while):
  // counts as under, so a read mid pass logs it rising
  CHECK(iss_pass_change(kLat, kLon, nullptr, high) == IssPass::ROSE);
  CHECK(iss_pass_change(kLat, kLon, nullptr, low) == IssPass::NONE);
  // A read with no position never counts as up
  CHECK(iss_pass_change(kLat, kLon, &high, Iss{}) == IssPass::SET);
}

// When the next read is due, in ms from boot.
static void test_read_due() {
  // The first read at once
  CHECK(iss_read_due(5000, 0, 0, 0, 0));
  // Tried at 1 s while far: not again for 2 minutes
  CHECK(!iss_read_due(31000, 1000, kIssFarMs, 0, 0));
  CHECK(iss_read_due(121000, 1000, kIssFarMs, 0, 0));
  // Near: every 15 s
  CHECK(!iss_read_due(15999, 1000, kIssNearMs, 0, 0));
  CHECK(iss_read_due(16000, 1000, kIssNearMs, 0, 0));
  // Flights back up after 10 minutes on another page, the last read far:
  // the gap ran on while it was down, so it reads at once
  CHECK(iss_read_due(1000 + 600000, 1000, kIssFarMs, 0, 0));
  // Back after 30 s: the far read's 2 minutes still hold, and the station
  // can't rise in them (test_advance_and_gap)
  CHECK(!iss_read_due(1000 + 30000, 1000, kIssFarMs, 0, 0));
  // A failure's wait still runs: failed at 20 s with 30 s to wait
  CHECK(!iss_read_due(31000, 0, kIssFarMs, 20000, 30000));
  CHECK(iss_read_due(50000, 0, kIssFarMs, 20000, 30000));
  // Across millis() wrapping: tried 1 s before the wrap, due 2 minutes on
  const uint32_t before_wrap = 0xFFFFFFFFu - 999u;
  CHECK(!iss_read_due(5000, before_wrap, kIssFarMs, 0, 0));
  CHECK(iss_read_due(before_wrap + kIssFarMs, before_wrap, kIssFarMs, 0, 0));
}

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

static void test_iss_page() {
  IssLook l = iss_look(kLat, kLon, station(35.5f, -99.0f, 420.0f));
  l.bright = true;
  F1Frame f = frame(128, 64);
  fl_iss(f, l, "No planes within 10 mi");
  const F1Text *t = text(f, "ISS");
  CHECK(t != nullptr && t->font == F1Font::F16);
  CHECK(text(f, "overhead") != nullptr);
  t = text(f, "Space station");
  CHECK(t != nullptr && t->rgb == kFlGold);
  t = text(f, "Look NW, 49");
  CHECK(t != nullptr && t->rgb == kFlCyan);
  t = text(f, "Bright");
  CHECK(t != nullptr && t->rgb == kFlWhite);
  CHECK(text(f, "No planes within 10 mi") != nullptr);
  // The station: its blue panels either side of the white body
  CHECK(px(f, 24, 15) == f1_565(kFlWhite));
  CHECK(px(f, 15, 15) == f1_565(0x2050D0));
  CHECK(px(f, 33, 15) == f1_565(0x2050D0));

  l.bright = false;
  l.sun_deg = 20.0f;
  f = frame(64, 64);
  fl_iss(f, l, "Quiet sky");
  CHECK(text(f, "ISS") != nullptr);
  CHECK(text(f, "Look NW") != nullptr);
  CHECK(text(f, "49") != nullptr);
  t = text(f, "Daytime");
  CHECK(t != nullptr && t->rgb == kFlGrey);
  CHECK(text(f, "Quiet sky") == nullptr);  // no room on one panel
}

// A rare plane first heard while the page looks farther out: it takes the
// card, and its banner starts, at the read that finds it within the
// distance, not at the far read that first heard it.
static void test_card_through_far() {
  const float near_km = 16.09f;  // 10 mi
  Plane mil = plane("RCH401", "C17", 64.0f, 0.0f, 180.0f, 20000, 300.0f, 0);
  mil.military = true;
  snprintf(mil.hex, sizeof(mil.hex), "ae1234");
  Sky far;  // the far read at 60 s: nothing within 10 mi
  espn::detail::sky_insert(far, mil);
  espn::detail::sky_insert(far, plane("SWA1234", "B737", 30.0f, 90.0f, 270.0f, 5000, 250.0f, 0));
  char card[8] = "";
  uint32_t card_ms = 0;
  // Before, the card came from the whole far read and was stamped then.
  CHECK(pick_card(far, card, FlRareMode::ON_FLIGHTS, FlRareKind::NOTABLE) >= 0);
  CHECK(fl_card_after(far, near_km, card, card_ms, 60000, FlRareMode::ON_FLIGHTS, FlRareKind::NOTABLE) == -1);
  CHECK_STR(card, "");
  CHECK(card_ms == 0);

  // At 600 s it reads 8 km out, within the distance: the card from now
  Sky near;
  mil.dist_km = 8.0f;
  espn::detail::sky_insert(near, mil);
  espn::detail::sky_insert(near, plane("SWA1234", "B737", 12.0f, 90.0f, 270.0f, 5000, 250.0f, 0));
  const int i = fl_card_after(near, near_km, card, card_ms, 600000, FlRareMode::ON_FLIGHTS, FlRareKind::NOTABLE);
  CHECK(i >= 0 && strcmp(near.p[i].hex, "ae1234") == 0);
  CHECK(card_ms == 600000);
  // The page has been up since 0: the banner shows for 20 s from 600 s
  CHECK(fl_rare_banner_on(600000 + 5000, card_ms, 0));
  CHECK(!fl_rare_banner_on(600000 + kFlRareBannerMs, card_ms, 0));
  // Before the fix the stamp was 60 s, and at 605 s the banner was long over
  CHECK(!fl_rare_banner_on(605000, 60000, 0));

  // The next read keeps the card and its time
  CHECK(fl_card_after(near, near_km, card, card_ms, 660000, FlRareMode::ON_FLIGHTS, FlRareKind::NOTABLE) == i);
  CHECK(card_ms == 600000);
  // Taken while another page showed: counted from when Flights came up
  CHECK(fl_rare_banner_on(700000, card_ms, 690000));
  CHECK(!fl_rare_banner_on(690000 + kFlRareBannerMs, card_ms, 690000));

  // The page up for 30 days when the plane takes the card: still 20 s of
  // banner. Past 24.8 days a signed difference called the card the older one.
  const uint32_t days30 = 30u * 24 * 3600 * 1000;  // 2,592,000,000
  CHECK(fl_rare_banner_on(days30, days30, 0));
  CHECK(fl_rare_banner_on(days30 + 19999, days30, 0));
  CHECK(!fl_rare_banner_on(days30 + 20000, days30, 0));
  // The same 30 days with millis() starting over at 49.7 days in between
  const uint32_t up = 4000000000u, took = up + days30;  // took: 2,297,032,704
  CHECK(took < up);
  CHECK(fl_rare_banner_on(took + 5000, took, up));
  CHECK(!fl_rare_banner_on(took + 20000, took, up));
  // A plane on the card for 30 days with the page just come up
  CHECK(fl_rare_banner_on(days30 + 5000, 0, days30));
  CHECK(!fl_rare_banner_on(days30 + 20000, 0, days30));

  // Gone out of the distance again: no card, so coming back is a new one
  Sky gone;
  mil.dist_km = 20.0f;
  espn::detail::sky_insert(gone, mil);
  CHECK(fl_card_after(gone, near_km, card, card_ms, 720000, FlRareMode::ON_FLIGHTS, FlRareKind::NOTABLE) == -1);
  CHECK_STR(card, "");
}

// Looking farther out, the route looked up is the one for the plane the far
// look draws: the nearest, not the card's pick by height.
static void test_far_route() {
  Sky read;
  espn::detail::sky_insert(read, plane("UAL5678", "B738", 60.0f, 45.0f, 220.0f, 36000, 450.0f, 0));  // 10.4 deg up
  espn::detail::sky_insert(read, plane("SWA1234", "B737", 30.0f, 200.0f, 30.0f, 5000, 250.0f, 0));   // 2.9 deg up
  // Before, the card was the cruiser, and its route was the one asked for
  const int old_card = pick_card(read, nullptr, FlRareMode::ON_FLIGHTS, FlRareKind::NOTABLE);
  CHECK(old_card >= 0 && strcmp(read.p[old_card].call, "UAL5678") == 0);
  // Now no card (none within 10 mi), and the route is the nearest one's
  char card[8] = "";
  uint32_t card_ms = 0;
  const int c = fl_card_after(read, 16.09f, card, card_ms, 1000, FlRareMode::ON_FLIGHTS, FlRareKind::NOTABLE);
  CHECK(c == -1);
  const int r = fl_route_plane(read, c, true);
  CHECK(r >= 0 && strcmp(read.p[r].call, "SWA1234") == 0);
  // Not looking farther out (the weather or the clock picked): no route
  CHECK(fl_route_plane(read, c, false) == -1);
  // A card within the distance: its route, far or not
  CHECK(fl_route_plane(read, 1, true) == 1);
  CHECK(fl_route_plane(Sky{}, -1, true) == -1);
}

int main() {
  test_parse();
  test_angles();
  test_bright();
  test_advance_and_gap();
  test_pass_change();
  test_read_due();
  test_far_distance();
  test_card_through_far();
  test_far_route();
  test_choice();
  test_quiet();
  test_clock_page();
  test_iss_page();
  return done("test_flights_empty");
}
