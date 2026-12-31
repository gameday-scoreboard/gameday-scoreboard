// Host tests for the Flights page's core (components/gameday/flights.h): the
// adsb.lol, receiver and adsbdb parsers, the geometry, the card pick and the
// text. Build with `make` in tests/.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "flights.h"
#include "flights_looks.h"
#include "flights_iss.h"
#include "flights_page.h"
#include "health.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

#define CHECK_EQ(a, b)                                                         \
  do {                                                                         \
    checks++;                                                                  \
    auto va = (a);                                                             \
    auto vb = (b);                                                             \
    if (!(va == vb)) {                                                         \
      failures++;                                                              \
      std::ostringstream os;                                                   \
      os << va << " != " << vb;                                                \
      printf("FAIL %s:%d: %s: %s\n", __FILE__, __LINE__, #a, os.str().c_str()); \
    }                                                                          \
  } while (0)

#define CHECK_STR(a, b) CHECK_EQ(std::string(a), std::string(b))
#define CHECK_NEAR(a, b, tol) CHECK(std::fabs((double) (a) - (double) (b)) <= (tol))

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// The point the adsb.lol fixture was read around, 25 nm.
static const double kHomeLat = 32.96, kHomeLon = -96.99;
static const float kRadius25nm = 25 * 1.852f;

static int find_hex(const Sky &s, const char *hex) {
  for (int i = 0; i < s.n; i++)
    if (strcmp(s.p[i].hex, hex) == 0)
      return i;
  return -1;
}

// The page coming up after a long time down forgets the reads from before:
// their millis() stamps come round again 49.7 days on and would read as
// fresh (in.fresh, fl_due_'s adsb.lol gap). The time down is 64-bit.
static void test_up_forgets() {
  const uint32_t read = 0xFFFF0000u;           // the last read, just before the wrap
  const uint64_t down = (uint64_t) read + 5000;  // the page went down 5 s later
  // Back after 20 s: the read is still fresh and kept.
  CHECK(!fl_up_forgets(down, down + 20000));
  CHECK(!fl_up_forgets(down, down + kFlStaleMs - 1));
  CHECK(fl_up_forgets(down, down + kFlStaleMs));
  // Back 49.7 days later, a minute past the read's millis(): the 32-bit sum
  // calls it fresh, the 64-bit time down forgets it.
  const uint64_t up = (uint64_t) read + (1ull << 32) + 60000;
  const uint32_t now = (uint32_t) up;
  CHECK(now - read < kFlStaleMs);
  CHECK(fl_up_forgets(down, up));
}

// adsb.lol allows a home 500 reads a day without a key and 1,000 with a free
// one. The time between reads comes from flevery, and the last read's time
// is kept while the page is down, so a day stays under the limit however
// often the page comes and goes.
static uint32_t lol_reads_in_a_day(uint8_t every, bool key, uint32_t up_s, uint32_t down_s, bool watch) {
  // The panel's loop, a second at a time, starting hours into its run: the
  // page is up for up_s, then down for down_s, all day. Down, only a watch
  // for rare planes reads.
  uint32_t reads = 0;
  uint64_t last = 0;
  const uint64_t start = 5ull * 3600 * 1000;
  for (uint32_t s = 0; s < 24 * 3600; s++) {
    const bool on = down_s == 0 || s % (up_s + down_s) < up_s;
    if (!on && !watch)
      continue;
    const uint64_t now = start + (uint64_t) s * 1000;
    if (fl_lol_due(last, now, fl_lol_gap_ms(every, key, on))) {
      last = now;
      reads++;
    }
  }
  return reads;
}

// adsb.fi first, adsb.lol when it stops answering.
static void test_fi_source() {
  // Up until two failed reads in a row.
  CHECK(fl_fi_up(0));
  CHECK(fl_fi_up(1));
  CHECK(!fl_fi_up(2));
  CHECK(!fl_fi_up(255));
  // Every 30 s with the page up, every 5 minutes on the watch for a rare
  // plane, and every 15 minutes once adsb.lol has taken over.
  CHECK_EQ(fl_fi_gap_ms(0, true), 30000u);
  CHECK_EQ(fl_fi_gap_ms(1, true), 30000u);
  CHECK_EQ(fl_fi_gap_ms(0, false), kFlWatchLolMs);
  CHECK_EQ(fl_fi_gap_ms(2, true), 900000u);
  CHECK_EQ(fl_fi_gap_ms(2, false), 900000u);
  // A day with the page up: one read each 30 s, and none sooner when the
  // page comes back up, as a page of a rotation does.
  int reads = 0;
  uint64_t last = 0;
  for (uint64_t now = 1000; now < 24ull * 3600 * 1000; now += 1000) {
    if (fl_lol_due(last, now, fl_fi_gap_ms(0, true))) {
      last = now;
      reads++;
    }
  }
  CHECK_EQ(reads, 2880);
  // Its planes go stale like the receiver's, whatever flevery says.
  CHECK_EQ(fl_stale_ms(true, 30, false), kFlStaleMs);
  CHECK(kFlStaleMs > 2 * kFlFiMs);  // two failed reads, then adsb.lol, before the planes go
}

static void test_read_pace() {
  // The saved minutes: an older blob's 0 and anything out of range are 3.
  CHECK_EQ((int) fl_every(0), 3);
  CHECK_EQ((int) fl_every(2), 3);
  CHECK_EQ((int) fl_every(3), 3);
  CHECK_EQ((int) fl_every(6), 6);
  CHECK_EQ((int) fl_every(30), 30);
  CHECK_EQ((int) fl_every(31), 3);
  CHECK_EQ((int) fl_every(255), 3);
  // Every 3 minutes, twice as often with a key.
  CHECK_EQ(fl_lol_gap_ms(0, false, true), 180000u);
  CHECK_EQ(fl_lol_gap_ms(3, true, true), 90000u);
  CHECK_EQ(fl_lol_gap_ms(6, false, true), 360000u);
  CHECK_EQ(fl_lol_gap_ms(30, true, true), 900000u);
  // The watch for a rare plane: every 5 minutes, or the page's time when
  // that is slower.
  CHECK_EQ(fl_lol_gap_ms(3, false, false), kFlWatchLolMs);
  CHECK_EQ(fl_lol_gap_ms(3, true, false), kFlWatchLolMs);
  CHECK_EQ(fl_lol_gap_ms(10, false, false), 600000u);
  CHECK_EQ(fl_lol_gap_ms(10, true, false), kFlWatchLolMs);
  // Never read, it reads now; then not until the gap is up.
  CHECK(fl_lol_due(0, 1000, 180000));
  CHECK(!fl_lol_due(1000, 1000 + 179999, 180000));
  CHECK(fl_lol_due(1000, 1000 + 180000, 180000));
  // 49.7 days on, when a 32-bit millis() comes round, the gap still holds.
  const uint64_t wrap = (1ull << 32) - 60000;
  CHECK(!fl_lol_due(wrap, wrap + 120000, 180000));
  CHECK(fl_lol_due(wrap, wrap + 180000, 180000));

  // One panel on Flights all day: 480 reads, under the 500.
  CHECK_EQ(lol_reads_in_a_day(3, false, 1, 0, false), 480u);
  // With a key: 960, under the 1,000.
  CHECK_EQ(lol_reads_in_a_day(3, true, 1, 0, false), 960u);
  // Two panels at 6 minutes, three at 9, share the 500.
  CHECK(2 * lol_reads_in_a_day(6, false, 1, 0, false) <= 500);
  CHECK(3 * lol_reads_in_a_day(9, false, 1, 0, false) <= 500);
  // A page of a rotation, up and down all day, with and without the watch
  // for rare planes: coming back up never reads sooner than the gap.
  static const uint32_t kTurns[][2] = {{20, 40}, {24, 96}, {60, 60}, {30, 150}, {60, 240}, {300, 10}, {10, 600}, {179, 1}};
  for (const auto &t : kTurns) {
    for (int watch = 0; watch < 2; watch++) {
      CHECK(lol_reads_in_a_day(3, false, t[0], t[1], watch != 0) <= 480);
      CHECK(lol_reads_in_a_day(3, true, t[0], t[1], watch != 0) <= 960);
      CHECK(2 * lol_reads_in_a_day(6, false, t[0], t[1], watch != 0) <= 500);
    }
  }
  // Down all day with the watch on: every 5 minutes, 288.
  CHECK_EQ(lol_reads_in_a_day(3, false, 0, 1, true), 288u);

  // The planes stay on screen until the next read is in: a read is drawn for
  // its gap and 90 s more, whatever the minutes. The receiver's keeps 150 s.
  for (int every = 0; every <= 31; every++) {
    for (int key = 0; key < 2; key++) {
      const uint32_t gap = fl_lol_gap_ms((uint8_t) every, key != 0, true);
      CHECK_EQ(fl_stale_ms(false, (uint8_t) every, key != 0), gap + kFlStaleOverMs);
      // A page down long enough to forget its read is also due one.
      CHECK(fl_stale_ms(false, (uint8_t) every, key != 0) > gap);
    }
  }
  CHECK_EQ(fl_stale_ms(false, 3, false), 270000u);
  CHECK_EQ(fl_stale_ms(true, 3, false), kFlStaleMs);
  CHECK_EQ(fl_stale_ms(true, 30, true), kFlStaleMs);
  // Up again inside that time the read is kept, after it forgotten.
  const uint64_t down = 7ull * 3600 * 1000;
  CHECK(!fl_up_forgets(down, down + 269999, fl_stale_ms(false, 3, false)));
  CHECK(fl_up_forgets(down, down + 270000, fl_stale_ms(false, 3, false)));
}

// Back after a day or more, it forgets the waits after old failures too. An
// hour's adsb.lol wait that began just before millis() came round would run
// again 49.7 days on: the page would show the old error with its wait_s and
// skip the reads.
static void test_up_forgets_wait() {
  const uint32_t fail = 0xFFFF0000u;
  uint32_t fail_ms = fail, backoff_ms = 3600u * 1000;
  Backoff streak;
  streak.fail(true, 0, 0);  // refused, as a 429 is
  const uint64_t down = (uint64_t) fail + 5000;
  // Back 5 minutes after the failure, the hour's wait is still running and
  // is kept, though the reads are forgotten: 3,600 - 300 = 3,300 s left.
  const uint64_t soon = (uint64_t) fail + 300000;
  CHECK(fl_up_forgets(down, soon));
  CHECK(!fl_up_forgets_waits(down, soon));
  CHECK_EQ(backoff_wait_s(fail_ms, backoff_ms, (uint32_t) soon), 3300u);
  CHECK(!iss_read_due((uint32_t) soon, 0, kIssFarMs, fail_ms, backoff_ms));
  // A day's limit, the longest wait, ends before the waits are forgotten:
  // down 24 hours and 10 minutes (a 2-minute read still running when the
  // page went down and 8 more to spare).
  CHECK_EQ(kFlWaitsForgetMs, 24u * 3600 * 1000 + 600u * 1000);
  CHECK(!fl_up_forgets_waits(down, down + 24ull * 3600 * 1000));
  CHECK(fl_up_forgets_waits(down, down + 24ull * 3600 * 1000 + 600u * 1000));
  const uint64_t up = (uint64_t) fail + (1ull << 32) + 60000;  // a minute past the failure's millis()
  const uint32_t now = (uint32_t) up;
  CHECK(fl_up_forgets_waits(down, up));
  // Kept, the wait reads as a minute old: 3,600 - 60 = 3,540 s left, and
  // no read is due (the same test as fl_due_'s and the Space Station's).
  CHECK_EQ(backoff_wait_s(fail_ms, backoff_ms, now), 3540u);
  CHECK(!iss_read_due(now, 0, kIssFarMs, fail_ms, backoff_ms));
  fl_forget_wait(fail_ms, backoff_ms, streak);
  CHECK_EQ(fail_ms, 0u);
  CHECK_EQ(backoff_wait_s(fail_ms, backoff_ms, now), 0u);
  CHECK(iss_read_due(now, 0, kIssFarMs, fail_ms, backoff_ms));
  CHECK_EQ((int) streak.streak, 0);
  CHECK(!streak.throttled);
  // The next failure waits as a first one does, not the refusal's longer one.
  Backoff first;
  CHECK_EQ(streak.fail(false, 0, 7), first.fail(false, 0, 7));
}

static void test_urls() {
  CHECK_STR(point_url(32.95457, -97.01501, 25), "https://api.adsb.lol/v2/point/32.95/-97.02/25");
  CHECK_STR(point_url(-0.001, 0.004, 5), "https://api.adsb.lol/v2/point/0.00/0.00/5");
  CHECK_STR(point_url(51.4775, -0.4614, 250), "https://api.adsb.lol/v2/point/51.48/-0.46/100");
  CHECK_STR(point_url(51.4775, -0.4614, 0), "https://api.adsb.lol/v2/point/51.48/-0.46/1");
  CHECK_STR(fi_url(32.95457, -97.01501, 25), "https://opendata.adsb.fi/api/v3/lat/32.95/lon/-97.02/dist/25");
  CHECK_STR(fi_url(-0.001, 0.004, 5), "https://opendata.adsb.fi/api/v3/lat/0.00/lon/0.00/dist/5");
  CHECK_STR(fi_url(-33.9461, 151.1772, 250), "https://opendata.adsb.fi/api/v3/lat/-33.95/lon/151.18/dist/100");
  CHECK_STR(fi_url(51.4775, -0.4614, 0), "https://opendata.adsb.fi/api/v3/lat/51.48/lon/-0.46/dist/1");
  // The flrad steps: 10 mi asks for 9 nm, 25 nm stays 25.
  CHECK_NEAR(fl_radius_km(1, false), 16.0934, 0.001);
  CHECK_NEAR(fl_radius_km(1, true), 15, 0.001);
  CHECK_NEAR(fl_radius_km(4, false), 80.4672, 0.001);
  CHECK_NEAR(fl_radius_km(9, true), 15, 0.001);
  CHECK_EQ(radius_nm_for(fl_radius_km(1, false)), 9);
  CHECK_EQ(radius_nm_for(25 * 1.852f), 25);
  CHECK_EQ(radius_nm_for(500), 100);
  CHECK_EQ(radius_nm_for(0), 1);

  CHECK_STR(receiver_url("192.168.1.50"), "http://192.168.1.50/tar1090/data/aircraft.json");
  CHECK_STR(receiver_url(" adsb.local:8080/ "), "http://adsb.local:8080/tar1090/data/aircraft.json");
  CHECK_STR(receiver_url("http://10.0.0.5/data/aircraft.json"), "http://10.0.0.5/data/aircraft.json");
  CHECK_STR(receiver_url("http://10.0.0.5:8504"), "http://10.0.0.5:8504/tar1090/data/aircraft.json");
  CHECK_STR(receiver_url("10.0.0.5/skyaware/data/aircraft.json"), "http://10.0.0.5/skyaware/data/aircraft.json");
  // The map's address as the browser has it: tar1090, PiAware's SkyAware, and
  // tar1090 with a plane picked
  CHECK_STR(receiver_url("http://192.168.1.50/tar1090/"), "http://192.168.1.50/tar1090/data/aircraft.json");
  CHECK_STR(receiver_url("192.168.1.50/tar1090"), "http://192.168.1.50/tar1090/data/aircraft.json");
  CHECK_STR(receiver_url("http://192.168.1.50:8080/skyaware/"), "http://192.168.1.50:8080/skyaware/data/aircraft.json");
  CHECK_STR(receiver_url("http://192.168.1.50/tar1090/?icao=a1b2c3"),
            "http://192.168.1.50/tar1090/data/aircraft.json");
  CHECK_STR(receiver_url("http://10.0.0.5:8504/?icao=a1b2c3#map"), "http://10.0.0.5:8504/tar1090/data/aircraft.json");
  CHECK_STR(receiver_url("http://10.0.0.5//"), "http://10.0.0.5/tar1090/data/aircraft.json");
  // A page file on the end: dump1090's map, tar1090's own page, and a map at
  // the top of its port
  CHECK_STR(receiver_url("http://192.168.1.50/dump1090/gmap.html"), "http://192.168.1.50/dump1090/data/aircraft.json");
  CHECK_STR(receiver_url("192.168.1.50/tar1090/index.html"), "http://192.168.1.50/tar1090/data/aircraft.json");
  CHECK_STR(receiver_url("http://192.168.1.50/tar1090/index.html?icao=a1b2c3"),
            "http://192.168.1.50/tar1090/data/aircraft.json");
  CHECK_STR(receiver_url("http://192.168.1.50:8080/index.html"), "http://192.168.1.50:8080/data/aircraft.json");
  CHECK_STR(receiver_url("http://192.168.1.50:8080/GMAP.HTM"), "http://192.168.1.50:8080/data/aircraft.json");
  CHECK_STR(receiver_url("adsb.html"), "http://adsb.html/tar1090/data/aircraft.json");
  CHECK_STR(receiver_url(""), "");
  CHECK_STR(receiver_url("   "), "");
  CHECK_STR(receiver_url("my pi"), "");

  CHECK_STR(route_url("aal2192 "), "https://api.adsbdb.com/v0/callsign/AAL2192");
  CHECK_STR(route_url("SWA/1939"), "https://api.adsbdb.com/v0/callsign/SWA1939");
}

static void test_sky_adsblol() {
  std::string json = slurp("fixtures/flights_adsblol_point_dfw25.json");
  Sky s;
  CHECK(parse_sky(json, kHomeLat, kHomeLon, kRadius25nm, s));
  // 69 planes in the reply, all within 25 nm; 19 of them on the ground.
  CHECK_EQ((int) s.heard, 69);
  CHECK_EQ((int) s.airborne, 50);
  CHECK_EQ((int) s.n, (int) kSkyMax);
  for (int i = 0; i < s.n; i++) {
    CHECK(!s.p[i].ground);
    if (i > 0)
      CHECK(s.p[i - 1].dist_km <= s.p[i].dist_km);
  }
  // Nearest first, as adsb.lol's own "dst" orders them.
  CHECK_STR(s.p[0].hex, "aa0a6e");
  CHECK_STR(s.p[0].call, "SKW6306");
  CHECK_STR(s.p[0].type, "CRJ7");
  CHECK_EQ(s.p[0].alt_ft, 1650);
  CHECK_NEAR(s.p[0].dist_km, 1.922 * 1.852, 0.05);
  CHECK_STR(s.p[1].call, "ENY4010");
  CHECK_STR(s.p[2].call, "AAL2253");
  CHECK_STR(s.p[15].hex, "ac692a");
  int aal = find_hex(s, "a695ea");
  CHECK(aal >= 0);
  if (aal >= 0) {
    const Plane &p = s.p[aal];
    CHECK_STR(p.call, "AAL2192");
    CHECK_STR(p.reg, "N523UW");
    CHECK_EQ(p.alt_ft, 1850);
    CHECK_EQ((int) p.vrate_fpm, -768);
    CHECK_NEAR(p.gs_kt, 146.8, 0.01);
    CHECK_NEAR(p.track, 139.14, 0.01);
    CHECK_NEAR(p.brg_deg, 268.2, 0.5);
    CHECK(!p.emergency);
    CHECK_EQ((int) p.military, 0);
  }
  // A plane with no "t" keeps an empty type.
  CHECK_EQ(find_hex(s, "a760b3"), -1);  // on the ground, so not kept

  // The radius: 10 km holds 20 planes, 3 of them in the air.
  CHECK(parse_sky(json, kHomeLat, kHomeLon, 10.0f, s));
  CHECK_EQ((int) s.heard, 20);
  CHECK_EQ((int) s.airborne, 3);
  CHECK_EQ((int) s.n, 3);
  CHECK_STR(s.p[2].call, "AAL2253");
  CHECK(parse_sky(json, kHomeLat, kHomeLon, 40.0f, s));
  CHECK_EQ((int) s.heard, 59);
  CHECK_EQ((int) s.airborne, 40);

  // Standing at the airport's gates, only planes on the ground: they stay,
  // nearest first, and one without a callsign is named by its registration.
  CHECK(parse_sky(json, 32.908424, -97.033928, 0.5f, s));
  CHECK_EQ((int) s.airborne, 0);
  CHECK(s.n >= 1);
  CHECK(s.heard == s.n);
  CHECK_STR(s.p[0].hex, "acb470");
  CHECK(s.p[0].ground);
  CHECK_STR(s.p[0].call, "");
  CHECK_STR(plane_label(s.p[0]), "N918AN");
  CHECK(s.p[0].dist_km < 0.01f);
  for (int i = 0; i < s.n; i++)
    CHECK(s.p[i].ground);

  // Nobody within a few hundred meters out in the country.
  CHECK(parse_sky(json, 33.5, -96.0, 1.0f, s));
  CHECK_EQ((int) s.n, 0);
  CHECK_EQ((int) s.heard, 0);
}

static void test_sky_receiver() {
  std::string json = slurp("fixtures/flights_readsb_small.json");
  Sky s;
  CHECK(parse_sky(json, kHomeLat, kHomeLon, 25.0f, s));
  // No position, a 75 s old position and one 115 km out are dropped; the
  // plane on the ground counts as heard but gives way to the two in the air.
  CHECK_EQ((int) s.heard, 3);
  CHECK_EQ((int) s.airborne, 2);
  CHECK_EQ((int) s.n, 2);
  // The made-up TIS-B address, its altitude from alt_geom, 2 s of flying
  // south at 120 kt added.
  const Plane &a = s.p[0];
  CHECK_STR(a.hex, "~2b0c41");
  CHECK_STR(a.call, "");
  CHECK_STR(plane_label(a), "N12345");
  CHECK_EQ(a.alt_ft, 2500);
  CHECK_EQ((int) a.vrate_fpm, -800);
  CHECK(a.emergency);  // "minfuel"
  CHECK_NEAR(a.lat, 32.93 - 120 * 1.852 * 2 / 3600 / 111.195, 1e-5);
  const Plane &b = s.p[1];
  CHECK_STR(b.hex, "ae1234");
  CHECK_STR(b.call, "RCH123");
  CHECK(b.emergency);  // squawk 7700
  CHECK_EQ((int) b.military, 1);
  CHECK_EQ(vrate_dir(b.vrate_fpm), 1);
  CHECK(a.dist_km < b.dist_km);

  // Ground only, at the ground plane's spot; its address comes out lower case.
  CHECK(parse_sky(json, 32.90, -97.04, 1.0f, s));
  CHECK_EQ((int) s.n, 1);
  CHECK_EQ((int) s.airborne, 0);
  CHECK_STR(s.p[0].hex, "a0b0c0");
  CHECK(s.p[0].ground);
  CHECK_EQ(s.p[0].alt_ft, 0);

  // Not a list of aircraft: false, and the last read stays.
  Sky keep = s;
  std::string bad = "{\"msg\":\"No error\"}";
  CHECK(!parse_sky(bad, kHomeLat, kHomeLon, 25.0f, s));
  bad = "<html><body>502</body></html>";
  CHECK(!parse_sky(bad, kHomeLat, kHomeLon, 25.0f, s));
  bad = "{\"ac\":7}";
  CHECK(!parse_sky(bad, kHomeLat, kHomeLon, 25.0f, s));
  CHECK_EQ((int) s.n, (int) keep.n);
  CHECK_STR(s.p[0].hex, keep.p[0].hex);
  // An empty sky is a good read.
  std::string empty = "{\"ac\":[],\"msg\":\"No error\",\"total\":0}";
  CHECK(parse_sky(empty, kHomeLat, kHomeLon, 25.0f, s));
  CHECK_EQ((int) s.n, 0);

  // The firmware's entry point reads through a ByteSource.
  struct StringSource : ByteSource {
    explicit StringSource(const std::string &s) : s(s) {}
    size_t next_block(char *dst, size_t n) override {
      size_t take = std::min(n, s.size() - pos);
      memcpy(dst, s.data() + pos, take);
      pos += take;
      return take;
    }
    const std::string &s;
    size_t pos{0};
  };
  StringSource src(json);
  CHECK(parse_sky_from(src, kHomeLat, kHomeLon, 25.0f, s) && s.n == 2);
  std::string route = slurp("fixtures/flights_adsbdb_aal2192.json");
  StringSource rsrc(route);
  Route r;
  CHECK(parse_route_from(rsrc, r) && r.found);
}

// The far read over DFW at midday on a weekday: 132 planes in the reply.
// The figures come from the fixture itself (a script counting the planes
// with a position within 50 mi, and the nearest one in the air).
static void test_sky_far_busy() {
  std::string json = slurp("fixtures/flights_adsblol_point_dfw43.json");
  Sky s;
  CHECK(parse_sky(json, 32.90f, -97.04f, fl_far_km(kFlRadiusDefault, false), s));
  CHECK_EQ((int) s.heard, 132);
  CHECK_EQ((int) s.airborne, 97);
  CHECK_EQ((int) s.n, (int) kSkyMax);
  for (int i = 0; i < s.n; i++) {
    CHECK(!s.p[i].ground);
    if (i > 0)
      CHECK(s.p[i - 1].dist_km <= s.p[i].dist_km);
  }
  CHECK_STR(s.p[0].hex, "a2da59");
  CHECK_STR(s.p[0].call, "ENY3362");

  // Cut off part way: false, and the last read stays.
  Sky keep = s;
  std::string cut = json.substr(0, json.size() / 2);
  CHECK(!parse_sky(cut, 32.90f, -97.04f, fl_far_km(kFlRadiusDefault, false), s));
  CHECK_EQ((int) s.n, (int) keep.n);
  CHECK_EQ((int) s.heard, (int) keep.heard);
  CHECK_STR(s.p[0].hex, keep.p[0].hex);
}

// The list streams in one plane at a time; these read as the whole document
// did through ArduinoJson.
static void test_sky_keys() {
  const std::string a = R"({"hex":"aaaaaa","lat":32.9,"lon":-97.04,"alt_baro":1000,"seen_pos":0})";
  const std::string b = R"({"hex":"bbbbbb","lat":32.91,"lon":-97.04,"alt_baro":2000,"seen_pos":0})";
  auto one = [](std::string json, const char *hex) {
    Sky s;
    bool ok = parse_sky(json, 32.9f, -97.04f, 25.0f, s);
    CHECK(ok);
    CHECK_EQ((int) s.n, 1);
    if (ok && s.n == 1)
      CHECK_STR(s.p[0].hex, hex);
  };
  auto none = [](std::string json) {
    Sky s;
    CHECK(!parse_sky(json, 32.9f, -97.04f, 25.0f, s));
  };
  // "ac" wins over "aircraft" in either order.
  one(R"({"aircraft":[)" + a + R"(],"ac":[)" + b + "]}", "bbbbbb");
  one(R"({"ac":[)" + b + R"(],"aircraft":[)" + a + "]}", "bbbbbb");
  // A later key replaces an earlier one, a list or not.
  one(R"({"ac":[)" + a + R"(],"ac":[)" + b + "]}", "bbbbbb");
  none(R"({"ac":[)" + a + R"(],"ac":7})");
  none(R"({"aircraft":[)" + a + R"(],"aircraft":null})");
  one(R"({"ac":null,"aircraft":[)" + a + "]}", "aaaaaa");
  // Escaped keys read as the text they stand for, and a key without quotes
  // as itself; a longer key that only starts with "aircraft" is neither.
  // JSON's backslash-u escape, built from a backslash and "u00".
  const std::string esc = std::string(1, '\\') + "u00";
  one(R"({"a)" + esc + R"(63":[)" + a + "]}", "aaaaaa");
  one(R"({")" + esc + R"(61ircraft":[)" + a + "]}", "aaaaaa");
  none(R"({")" + esc + R"(61ircraftXX":[)" + a + "]}");
  one("{ac:[" + a + "]}", "aaaaaa");
  // What isn't a plane in the list is passed over.
  {
    Sky s;
    std::string mixed = R"({"ac":[)" + a + R"(,7,"x",[1],null,)" + b + "]}";
    CHECK(parse_sky(mixed, 32.9f, -97.04f, 25.0f, s));
    CHECK_EQ((int) s.n, 2);
  }
  // Nested too deep, in a plane or a key the read skips: false, as before.
  none(R"({"ac":[{"x":[[[[[[[[[[1]]]]]]]]]],)" + a.substr(1) + "]}");
  none(R"({"y":[[[[[[[[[[[1]]]]]]]]]]],"ac":[)" + a + "]}");
  one(R"({"ac":[{"x":[[[[[1]]]]],)" + a.substr(1) + "]}", "aaaaaa");
  // Cut off after the list: false. ArduinoJson takes a comma before the
  // closing bracket, and so does the walk.
  none(R"({"ac":[)" + a + "]");
  none(R"({"ac":[])");
  one(R"({"ac":[)" + a + ",]}", "aaaaaa");
  // An object where the list goes, or no object at all.
  none(R"({"ac":{}})");
  none("[]");
  none("");
}

static void test_routes() {
  Route r;
  std::string json = slurp("fixtures/flights_adsbdb_aal2192.json");
  CHECK(parse_route(json, r));
  CHECK(r.found);
  CHECK_STR(r.call, "AAL2192");
  CHECK_STR(r.from, "ORD");
  CHECK_STR(r.to, "SFO");
  CHECK_NEAR(r.from_lat, 41.9786, 1e-4);
  CHECK_NEAR(r.to_lon, -122.375, 1e-4);

  // adsbdb says AAL2192 flies Chicago to San Francisco, but the plane is
  // descending into DFW at 1,850 ft: the route doesn't fit.
  std::string sky_json = slurp("fixtures/flights_adsblol_point_dfw25.json");
  Sky s;
  CHECK(parse_sky(sky_json, kHomeLat, kHomeLon, kRadius25nm, s));
  int i = find_hex(s, "a695ea");
  CHECK(i >= 0);
  if (i >= 0) {
    CHECK(!route_fits(r, s.p[i]));
    // The same plane on DFW to Chicago fits.
    Route dfw_ord = r;
    strcpy(dfw_ord.from, "DFW");
    strcpy(dfw_ord.to, "ORD");
    dfw_ord.from_lat = 32.8968f;
    dfw_ord.from_lon = -97.0380f;
    dfw_ord.to_lat = 41.9786f;
    dfw_ord.to_lon = -87.9048f;
    CHECK(route_fits(dfw_ord, s.p[i]));
    // A route with no coordinates can't be checked, so it isn't shown.
    dfw_ord.to_lat = NAN;
    CHECK(!route_fits(dfw_ord, s.p[i]));
  }
  // A plane over Kansas fits Chicago to San Francisco a little off the line.
  Plane over;
  over.lat = 39.5;
  over.lon = -100.0;
  CHECK(route_fits(r, over));

  // A callsign adsbdb doesn't know is a good answer with no route.
  json = slurp("fixtures/flights_adsbdb_unknown.json");
  r.found = true;
  CHECK(parse_route(json, r));
  CHECK(!r.found);
  CHECK(!route_fits(r, over));
  // An airport with no IATA code goes by its ICAO one.
  json =
      "{\"response\":{\"flightroute\":{\"callsign\":\"N123\",\"origin\":{\"iata_code\":null,\"icao_code\":\"KADS\","
      "\"latitude\":32.97,\"longitude\":-96.84},\"destination\":{\"iata_code\":\"AUS\",\"icao_code\":\"KAUS\","
      "\"latitude\":30.19,\"longitude\":-97.67}}}}";
  CHECK(parse_route(json, r));
  CHECK(r.found);
  CHECK_STR(r.from, "KADS");
  CHECK_STR(r.to, "AUS");
  // Not adsbdb's document.
  r = Route{};
  strcpy(r.from, "XXX");
  json = "<html>";
  CHECK(!parse_route(json, r));
  json = "{\"error\":\"rate limited\"}";
  CHECK(!parse_route(json, r));
  CHECK_STR(r.from, "XXX");
}

static void test_geometry() {
  CHECK_STR(compass8(0), "N");
  CHECK_STR(compass8(22.4f), "N");
  CHECK_STR(compass8(22.5f), "NE");
  CHECK_STR(compass8(90), "E");
  CHECK_STR(compass8(180), "S");
  CHECK_STR(compass8(225), "SW");
  CHECK_STR(compass8(315), "NW");
  CHECK_STR(compass8(359), "N");
  CHECK_STR(compass8(360), "N");
  CHECK_STR(compass8(-90), "W");
  CHECK_STR(compass8(NAN), "");

  // DFW to ORD, about 1,290 km and a bit east of north-east.
  CHECK_NEAR(haversine_km(32.8968, -97.0380, 41.9786, -87.9048), 1291, 5);
  CHECK_NEAR(bearing_deg(32.8968, -97.0380, 41.9786, -87.9048), 37, 2);
  CHECK_NEAR(bearing_deg(0, 0, -1, 0), 180, 1e-6);

  // A minute north at 360 kt is 11.112 km.
  Plane p;
  p.lat = 33.0;
  p.lon = -97.0;
  p.track = 0;
  p.gs_kt = 360;
  plane_advance(p, 0, 33.0, -97.0);
  CHECK_NEAR(p.dist_km, 0, 1e-6);
  plane_advance(p, 60, 33.0, -97.0);
  CHECK_NEAR(p.dist_km, 11.112, 0.01);
  CHECK_NEAR(p.brg_deg, 0, 0.01);
  CHECK_NEAR(p.lon, -97.0, 1e-9);
  // A plane on the ground or with no track stays put.
  Plane g = p;
  g.ground = true;
  plane_advance(g, 60, 33.0, -97.0);
  CHECK_NEAR(g.lat, p.lat, 1e-12);
  g = p;
  g.track = NAN;
  plane_advance(g, 60, 33.0, -97.0);
  CHECK_NEAR(g.lat, p.lat, 1e-12);
}

// plane_type_name into a buffer of the page's size.
static const char *type_name(const char *code, bool wide) {
  static char buf[24];
  return plane_type_name(buf, sizeof(buf), code, wide);
}

static Plane at(const char *hex, float dist_km, float brg_deg, float track = NAN, float gs_kt = NAN) {
  Plane p;
  snprintf(p.hex, sizeof(p.hex), "%s", hex);
  p.dist_km = dist_km;
  p.brg_deg = brg_deg;
  p.track = track;
  p.gs_kt = gs_kt;
  return p;
}

static void test_cpa() {
  // 10 km south heading north at 360 kt (0.1852 km/s): over the house in 54 s.
  Cpa c = plane_cpa(at("a", 10, 180, 0, 360));
  CHECK_NEAR(c.secs, 54.0, 0.1);
  CHECK_NEAR(c.km, 0, 0.01);
  CHECK(cpa_overhead(c));
  // Crossing 1.5 km east of home.
  Plane p = at("a", 10, 180, 0, 360);
  float x = 1.5f, y = -10.0f;
  p.dist_km = std::hypot(x, y);
  p.brg_deg = (float) (std::atan2(x, y) * 180.0 / 3.14159265358979);
  c = plane_cpa(p);
  CHECK_NEAR(c.km, 1.5, 0.01);
  CHECK(cpa_overhead(c));
  // 3 km abeam is not overhead.
  p.dist_km = std::hypot(3.0f, y);
  p.brg_deg = (float) (std::atan2(3.0, y) * 180.0 / 3.14159265358979);
  CHECK(!cpa_overhead(plane_cpa(p)));
  // Flying across the line to home: closest now.
  c = plane_cpa(at("a", 10, 180, 90, 360));
  CHECK_NEAR(c.secs, 0, 0.01);
  CHECK(!cpa_overhead(c));
  // Flying away: already passed.
  c = plane_cpa(at("a", 1, 180, 180, 360));
  CHECK(c.secs < 0);
  CHECK_NEAR(c.km, 1, 1e-6);
  CHECK(!cpa_overhead(c));
  // Over the house, but 324 s away.
  c = plane_cpa(at("a", 60, 180, 0, 360));
  CHECK_NEAR(c.secs, 324, 0.5);
  CHECK(!cpa_overhead(c));
  // On the ground, or no speed: no approach.
  p = at("a", 1, 180, 0, 20);
  p.ground = true;
  c = plane_cpa(p);
  CHECK(std::isnan(c.secs));
  CHECK(!cpa_overhead(c));
  CHECK(!cpa_overhead(plane_cpa(at("a", 1, 180, 0, NAN))));
}

static Sky sky_of(std::initializer_list<Plane> planes) {
  Sky s;
  for (const Plane &p : planes)
    s.p[s.n++] = p;
  return s;
}

// A plane dist_km out at alt_ft, not moving.
static Plane up(const char *hex, float dist_km, int32_t alt_ft, float brg_deg = 0) {
  Plane p = at(hex, dist_km, brg_deg);
  p.alt_ft = alt_ft;
  return p;
}

static void test_pick() {
  Sky empty;
  CHECK_EQ(pick_card(empty, ""), -1);
  CHECK_EQ(pick_card(empty, "abc"), -1);

  // How high: 10,000 ft (3.048 km) at 3.048 km out is 45 degrees.
  CHECK_NEAR(plane_elev_deg(up("a", 3.048f, 10000)), 45.0, 0.01);
  Plane g = up("g", 1, 0);
  g.ground = true;
  CHECK_NEAR(plane_elev_deg(g), -90.0, 0.01);
  CHECK_NEAR(plane_elev_deg(at("n", 1, 0)), -90.0, 0.01);  // no altitude

  // The highest in the sky wins, not the nearest: 10,000 ft at 10 km (17
  // degrees) over 2,000 ft at 3 km (11.5), and either over a plane on the
  // ground next door.
  Sky s = sky_of({g, up("low", 3, 2000), up("high", 10, 10000)});
  CHECK_EQ(pick_card(s, nullptr), 2);
  CHECK_EQ(pick_card(s, ""), 2);
  // The current plane stays against one under 5 degrees higher...
  s = sky_of({up("a", 10, 10000), up("cur", 3, 1800)});  // 17 against 10.4
  CHECK_EQ(pick_card(s, "cur"), 0);
  s = sky_of({up("a", 10, 7000), up("cur", 3, 1800)});  // 12 against 10.4
  CHECK_EQ(pick_card(s, "cur"), 1);
  // ...and the highest takes over when the current one left the read.
  CHECK_EQ(pick_card(s, "gone"), 0);

  // About to pass overhead jumps the line: 8 km south, heading north at
  // 300 kt, low (6.5 degrees), against one at 40 degrees that has the card.
  Plane over = up("over", 8, 3000, 180);
  over.track = 0;
  over.gs_kt = 300;
  s = sky_of({up("top", 4, 11000), over});
  CHECK_EQ(pick_card(s, nullptr), 1);
  CHECK_EQ(pick_card(s, "top"), 1);

  // A rare plane goes first when rare planes are on, even low and far.
  Plane mil = up("mil", 30, 3000);
  mil.military = 1;
  s = sky_of({up("top", 4, 11000), over, mil});
  CHECK_EQ(pick_card(s, nullptr, FlRareMode::ON_FLIGHTS), 2);
  CHECK_EQ(pick_card(s, "top", FlRareMode::ON_FLIGHTS), 2);
  CHECK_EQ(pick_card(s, nullptr, FlRareMode::OFF), 1);
  // Notable ones count only for Notable.
  Plane gov = up("gov", 30, 3000);
  gov.interesting = 1;
  Plane big = up("big", 30, 3000);
  snprintf(big.type, sizeof(big.type), "A388");
  s = sky_of({up("top", 4, 11000), gov});
  CHECK_EQ(pick_card(s, nullptr, FlRareMode::ON_FLIGHTS, FlRareKind::NOTABLE), 1);
  CHECK_EQ(pick_card(s, nullptr, FlRareMode::ON_FLIGHTS, FlRareKind::MILITARY), 0);
  s = sky_of({up("top", 4, 11000), big});
  CHECK_EQ(pick_card(s, nullptr, FlRareMode::ON_FLIGHTS), 1);
  CHECK_EQ(pick_card(s, nullptr, FlRareMode::ON_FLIGHTS, FlRareKind::MILITARY), 0);

  // Why a plane is rare.
  CHECK(plane_rare(mil, FlRareKind::MILITARY) == FlRare::MILITARY);
  CHECK(plane_rare(gov, FlRareKind::NOTABLE) == FlRare::NOTABLE);
  CHECK(plane_rare(big, FlRareKind::NOTABLE) == FlRare::TYPE);
  CHECK(plane_rare(up("x", 3, 3000), FlRareKind::NOTABLE) == FlRare::NONE);
  mil.ground = true;
  CHECK(plane_rare(mil, FlRareKind::NOTABLE) == FlRare::NONE);  // on the ground it isn't
  CHECK_STR(rare_type_line("A388"), "Biggest airliner");
  CHECK_STR(rare_type_line("C5M"), "C-5 Galaxy");
  CHECK(rare_type_line("B738") == nullptr);
  CHECK(rare_type_line("") == nullptr);
  CHECK(rare_type_line(nullptr) == nullptr);

  // Where to look.
  char t[24];
  CHECK_STR(look_text(t, sizeof(t), up("a", 3.048f, 10000, 45), true), "Look up 45\u00B0 NE");
  CHECK_STR(look_text(t, sizeof(t), up("a", 3.048f, 10000, 45), false), "45\u00B0 NE");
  CHECK_STR(look_text(t, sizeof(t), up("a", 40, 5000, 225), true), "Low in the SW");
  CHECK_STR(look_text(t, sizeof(t), up("a", 40, 5000, 225), false), "Low SW");
  CHECK_EQ(f1_text_w("52\u00B0 NE", F1Font::F8), 6 * 5);
}

// A town well above sea level: a plane's altitude is from sea level, how high
// it is in the owner's sky from home. Denver is at 1,609 m, 5,279 ft.
static Plane denver(const char *hex, float dist_km, int32_t alt_ft, float brg_deg = 0) {
  Plane p = up(hex, dist_km, alt_ft, brg_deg);
  p.home_ft = fl_home_ft(1609);
  return p;
}

static void test_high_town() {
  CHECK_EQ(fl_home_ft(1609), 5279);
  CHECK_EQ(fl_home_ft(0), 0);
  CHECK_EQ(fl_home_ft(-430), -1411);
  CHECK_EQ(fl_home_ft(kWxNoFact), 0);

  // Worked out by hand: 10,000 ft is 1,439 m over the town, at 10 km 8.2
  // degrees; 6,000 ft is 220 m over it, at 2 km 6.3 degrees.
  CHECK_NEAR(plane_elev_deg(denver("a", 10, 10000)), 8.19, 0.02);
  CHECK_NEAR(plane_elev_deg(denver("a", 2, 6000)), 6.27, 0.02);
  // Lower than the town, over a valley: on the horizon, not under it.
  CHECK_NEAR(plane_elev_deg(denver("a", 20, 4500)), 0.0, 0.01);
  CHECK_NEAR(plane_elev_deg(denver("a", 0, 5279)), 0.0, 0.01);
  Plane g = denver("g", 1, 0);
  g.ground = true;
  CHECK_NEAR(plane_elev_deg(g), -90.0, 0.01);
  CHECK_NEAR(plane_elev_deg(denver("n", 1, kAltUnknown)), -90.0, 0.01);

  char t[24];
  CHECK_STR(look_text(t, sizeof(t), denver("a", 10, 10000, 45), true), "Look up 8\u00B0 NE");
  CHECK_STR(look_text(t, sizeof(t), denver("a", 5, 6500, 45), true), "Low in the NE");  // 372 m up, 4.3 degrees
  CHECK_STR(alt_text(t, sizeof(t), denver("a", 10, 10000), false), "10,000 ft");  // still from sea level

  // One landing 2 km out at 6,000 ft against one at 11,000 ft 6 km out: 42
  // degrees against 29 from sea level, 6 against 16 from the town.
  CHECK_EQ(pick_card(sky_of({denver("land", 2, 6000), denver("high", 6, 11000)}), nullptr), 1);
  // With the town's height not known yet, as from sea level.
  CHECK_EQ(pick_card(sky_of({up("land", 2, 6000), up("high", 6, 11000)}), nullptr), 0);
  CHECK_NEAR(plane_elev_deg(up("a", 10, 10000)), 16.95, 0.02);
  // Moving the plane on keeps the home's height.
  Plane m = denver("m", 10, 10000);
  plane_advance(m, 0, 33.0, -97.0);
  CHECK_EQ(m.home_ft, 5279);
}

static void test_names() {
  CHECK(airline_call("AAL2192"));
  CHECK(airline_call("WNG23A"));
  CHECK(!airline_call("N716DP"));
  CHECK(!airline_call("AAL"));
  CHECK(!airline_call("aal1"));
  CHECK(!airline_call(""));
  CHECK(!airline_call(nullptr));

  CHECK_STR(airline_short("AAL2192"), "American");
  CHECK_STR(airline_short("AAL"), "American");
  CHECK_STR(airline_short("SKW6306"), "SkyWest");
  CHECK_STR(airline_short("ENY4010"), "Envoy");
  CHECK_STR(airline_short("JIA5117"), "PSA");
  CHECK_STR(airline_short("FFT1342"), "Frontier");
  CHECK_STR(airline_short("FDX1"), "FedEx");
  CHECK_STR(airline_short("BAW283"), "British");
  CHECK_STR(airline_short("ACA1"), "Air Canada");
  CHECK(airline_short("N716DP") == nullptr);
  CHECK(airline_short("CXK215") == nullptr);
  CHECK(airline_short("AALX") == nullptr);
  CHECK(airline_short("") == nullptr);
  CHECK(airline_short(nullptr) == nullptr);
  // The table: one row a code, names that fit.
  size_t na = 0;
  bool fits = true, unique = true;
  for (const char *e = kAirlines; *e; e += strlen(e) + 1, na++) {
    fits = fits && fl_upper(e[0]) && fl_upper(e[1]) && fl_upper(e[2]) && strlen(e + 3) >= 1 && strlen(e + 3) <= 14;
    for (const char *k = e + strlen(e) + 1; *k; k += strlen(k) + 1)
      unique = unique && memcmp(e, k, 3) != 0;
  }
  CHECK(na >= 60);
  CHECK(fits);
  CHECK(unique);

  CHECK_STR(type_name("A321", false), "A321");
  CHECK_STR(type_name("A321", true), "Airbus A321");
  CHECK_STR(type_name("B738", false), "737-800");
  CHECK_STR(type_name("B738", true), "Boeing 737-800");
  CHECK_STR(type_name("E75L", false), "E175");
  CHECK_STR(type_name("CRJ9", false), "CRJ-900");
  CHECK_STR(type_name("B38M", true), "Boeing 737 MAX 8");
  CHECK_STR(type_name("ZZZZ", true), "ZZZZ");
  CHECK_STR(type_name("", false), "");
  CHECK_STR(type_name(nullptr, false), "");
  // Each row: the code, the narrow name, the wide name ("" for the same).
  auto next_type = [](const char *e) {
    for (int f = 0; f < 3; f++)
      e += strlen(e) + 1;
    return e;
  };
  size_t nt = 0;
  fits = unique = true;
  for (const char *e = kTypes; *e; e = next_type(e), nt++) {
    const char *narrow = e + strlen(e) + 1, *wide = narrow + strlen(narrow) + 1;
    fits = fits && strlen(e) >= 3 && strlen(e) <= 4 && *narrow && strlen(narrow) <= 9 &&
           strlen(type_name(e, true)) <= 20 && strcmp(wide, narrow) != 0 &&
           ((uint8_t) wide[0] > ' ' || strlen(wide) <= 1);
    for (const char *k = next_type(e); *k; k = next_type(k))
      unique = unique && strcmp(e, k) != 0;
  }
  CHECK(nt >= 70);
  CHECK(fits);
  CHECK(unique);
  CHECK_STR(type_name("MD11", true), "MD-11");
  CHECK_STR(type_name("B06", true), "Bell 206 JetRanger");
  CHECK_STR(type_name("K35R", false), "KC-135");

  CHECK(plane_emergency("7700", nullptr));
  CHECK(plane_emergency("7600", "none"));
  CHECK(plane_emergency("7500", "none"));
  CHECK(plane_emergency(nullptr, "general"));
  CHECK(!plane_emergency("1200", "none"));
  CHECK(!plane_emergency("1200", ""));
  CHECK(!plane_emergency(nullptr, nullptr));

  Plane p;
  CHECK_STR(plane_label(p), "");
  strcpy(p.hex, "a1b2c3");
  CHECK_STR(plane_label(p), "a1b2c3");
  strcpy(p.reg, "N1");
  CHECK_STR(plane_label(p), "N1");
  strcpy(p.call, "DAL1");
  CHECK_STR(plane_label(p), "DAL1");
}

static void test_text() {
  char buf[24];
  Plane p;
  CHECK_STR(alt_text(buf, sizeof(buf), p, false), "");
  p.alt_ft = 12400;
  CHECK_STR(alt_text(buf, sizeof(buf), p, false), "12,400 ft");
  CHECK_STR(alt_text(buf, sizeof(buf), p, true), "3,780 m");
  p.alt_ft = 900;
  CHECK_STR(alt_text(buf, sizeof(buf), p, false), "900 ft");
  p.alt_ft = 37000;
  CHECK_STR(alt_text(buf, sizeof(buf), p, true), "11,278 m");
  p.alt_ft = 1234567;
  CHECK_STR(alt_text(buf, sizeof(buf), p, false), "1,234,567 ft");
  p.alt_ft = -200;
  CHECK_STR(alt_text(buf, sizeof(buf), p, false), "-200 ft");
  p.ground = true;
  CHECK_STR(alt_text(buf, sizeof(buf), p, false), "Ground");
  char tiny[5];
  p.ground = false;
  p.alt_ft = 12400;
  CHECK_STR(alt_text(tiny, sizeof(tiny), p, false), "12,4");

  CHECK_STR(speed_text(buf, sizeof(buf), 269.4f, false), "310 mph");
  CHECK_STR(speed_text(buf, sizeof(buf), 269.4f, true), "499 km/h");
  CHECK_STR(speed_text(buf, sizeof(buf), NAN, true), "");

  CHECK_STR(dist_text(buf, sizeof(buf), 3.9f, true), "3.9 km");
  CHECK_STR(dist_text(buf, sizeof(buf), 3.86f, false), "2.4 mi");
  CHECK_STR(dist_text(buf, sizeof(buf), 16.0934f, false), "10 mi");
  CHECK_STR(dist_text(buf, sizeof(buf), 9.94f, true), "9.9 km");
  CHECK_STR(dist_text(buf, sizeof(buf), 9.96f, true), "10 km");
  CHECK_STR(dist_text(buf, sizeof(buf), 0.0f, false), "0.0 mi");

  p.dist_km = 3.86f;
  p.brg_deg = 225;
  CHECK_STR(where_text(buf, sizeof(buf), p, false), "2.4 mi SW");

  CHECK_EQ(vrate_dir(0), 0);
  CHECK_EQ(vrate_dir(249), 0);
  CHECK_EQ(vrate_dir(-249), 0);
  CHECK_EQ(vrate_dir(250), 1);
  CHECK_EQ(vrate_dir(-768), -1);
}

// Which failed read of the receiver the page tells about.
static void test_receiver_error() {
  CHECK(fl_receiver_error_counts(0, false, false));
  CHECK(fl_receiver_error_counts(1, true, false));   // the second in a row hands over to adsb.lol
  CHECK(fl_receiver_error_counts(2, false, false));  // which hasn't been read yet
  CHECK(fl_receiver_error_counts(2, true, true));    // or fails too
  CHECK(!fl_receiver_error_counts(2, true, false));
  CHECK(!fl_receiver_error_counts(255, true, false));
}

// The page's screens (flights_page.h).
static void test_page() {
  FlPageIn in;
  in.radius = "10 mi";
  FlView v;
  Sky empty;
  fl_compose(in, empty, -1, nullptr, v);
  CHECK(v.screen == FlScreen::MESSAGE);
  CHECK_STR(v.sub, "Set your town on the device page");
  in.addr = "gameday-74de74.local";
  fl_compose(in, empty, -1, nullptr, v);
  CHECK_STR(v.sub, "Pick your town at gameday-74de74.local");
  // A town just typed, its place still being looked up. The old town's read
  // is still fresh then, and says nothing of the new one.
  in.finding = true;
  fl_compose(in, empty, -1, nullptr, v);
  CHECK_STR(v.sub, "Looking for planes");
  in.fresh = true;
  fl_compose(in, sky_of({at("a1b2c3", 3.86f, 225, 90, 310)}), 0, nullptr, v);
  CHECK(v.screen == FlScreen::MESSAGE);
  CHECK_STR(v.sub, "Looking for planes");
  // A running limit still says so
  in.err = FlErr::LIMIT;
  in.wait_s = 90;
  fl_compose(in, empty, -1, nullptr, v);
  CHECK_STR(v.title, "Flight data paused");
  CHECK_STR(v.sub, "Back in 2 min");
  in.err = FlErr::NONE;
  in.wait_s = 0;
  in.fresh = false;
  in.finding = false;
  in.addr = nullptr;

  in.home = true;
  fl_compose(in, empty, -1, nullptr, v);
  CHECK_STR(v.sub, "Looking for planes");
  in.err = FlErr::NET;
  fl_compose(in, empty, -1, nullptr, v);
  CHECK_STR(v.sub, "Can't reach flight data");
  in.err = FlErr::LIMIT;
  in.wait_s = 3 * 3600 - 10;
  fl_compose(in, empty, -1, nullptr, v);
  CHECK_STR(v.title, "Flight data paused");
  CHECK_STR(v.sub, "Daily limit, back in 3h");
  in.wait_s = 90;
  fl_compose(in, empty, -1, nullptr, v);
  CHECK_STR(v.sub, "Back in 2 min");
  in.wait_s = 0;
  in.fresh = true;
  fl_compose(in, empty, -1, nullptr, v);
  CHECK_STR(v.sub, "No planes within 10 mi");
  in.err = FlErr::NONE;

  // The card: an airline flight climbing out, with a route that fits.
  Plane a = at("a1b2c3", 3.86f, 225, 90, 310);
  snprintf(a.call, sizeof(a.call), "AAL2192");
  snprintf(a.reg, sizeof(a.reg), "N7605P");
  snprintf(a.type, sizeof(a.type), "B738");
  a.alt_ft = 12400;
  a.vrate_fpm = 1800;
  Plane b = at("d4e5f6", 8, 10, 180, 120);
  snprintf(b.reg, sizeof(b.reg), "N123AB");
  b.alt_ft = 3500;
  Sky s = sky_of({a, b});
  Route r;
  r.found = true;
  snprintf(r.from, sizeof(r.from), "DFW");
  snprintf(r.to, sizeof(r.to), "ORD");
  fl_compose(in, s, 0, &r, v);
  CHECK(v.screen == FlScreen::CARD);
  CHECK_STR(v.call, "AAL2192");
  CHECK_STR(v.airline, "American");
  CHECK_STR(v.line2, "DFW > ORD");
  CHECK(v.route);
  CHECK_STR(v.type, "Boeing 737-800");
  CHECK_STR(v.alt, "12,400 ft  357 mph");
  CHECK_STR(v.where, "2.4 mi SW");
  CHECK_EQ((int) v.vdir, 1);
  CHECK(!v.emergency);
  // No route: the registration. One panel: the narrow names, speed apart.
  in.wide = false;
  fl_compose(in, s, 0, nullptr, v);
  CHECK_STR(v.line2, "N7605P");
  CHECK(!v.route);
  CHECK_STR(v.airline, "");
  CHECK_STR(v.type, "737-800");
  CHECK_STR(v.alt, "12,400 ft");
  CHECK_STR(v.speed, "357 mph");
  // A plane with no callsign goes by its registration, with nothing under it.
  fl_compose(in, s, 1, nullptr, v);
  CHECK_STR(v.call, "N123AB");
  CHECK_STR(v.line2, "");
  in.wide = true;

  // The list's turn: the nearest four, a row each, or two rows on one panel.
  in.list_turn = true;
  fl_compose(in, s, 0, nullptr, v);
  CHECK(v.screen == FlScreen::LIST);
  CHECK_EQ((int) v.rows, 2);
  CHECK_STR(v.row[0], "AAL2192 12,400 2.4 mi");
  CHECK_STR(v.row[1], "N123AB  3,500  5.0 mi");
  in.wide = false;
  fl_compose(in, s, 0, nullptr, v);
  CHECK_STR(v.row[0], "AAL2192");
  CHECK_STR(v.row2[0], "12,400 2.4mi");
  in.wide = true;
  // One plane: the card stays.
  Sky one = sky_of({a});
  fl_compose(in, one, 0, nullptr, v);
  CHECK(v.screen == FlScreen::CARD);

  // About to pass over the house: the card keeps the screen and says when.
  Plane o = at("0a0b0c", 1.0f, 180, 0, 360);
  snprintf(o.call, sizeof(o.call), "SWA100");
  o.alt_ft = 3000;
  o.emergency = true;
  Sky over = sky_of({o, b});
  fl_compose(in, over, 0, nullptr, v);
  CHECK(v.screen == FlScreen::CARD);
  CHECK(v.overhead);
  CHECK(v.emergency);
  CHECK_STR(v.where, "Overhead in 5 s");
  CHECK_EQ((int) v.vdir, 0);
  in.wide = false;
  fl_compose(in, over, 0, nullptr, v);
  CHECK_STR(v.where, "Overhead 5s");

  CHECK_STR(fl_err_word(FlErr::LIMIT), "limit");
  CHECK_STR(fl_err_word(FlErr::NONE), "none");
}

// The picked looks have 24 s each, in the page's order whatever order they were
// picked in; one alone stays up.
static void test_look_turns() {
  for (uint32_t ms : {0u, 23999u, 24000u, 100000u})
    for (bool route : {false, true})
      for (uint8_t k = 0; k < kFlLooks; k++)
        CHECK(fl_look_now((uint8_t) (1u << k), ms, route, true) == (FlLook) k);
  // Every look: the trip sits out without a route, so seven turns, not eight
  const FlLook all[] = {FlLook::SCOPE, FlLook::TILT, FlLook::BOARD, FlLook::RIDE,
                        FlLook::NIGHT, FlLook::AROUND, FlLook::TRIP, FlLook::GLOBE};
  for (uint32_t i = 0; i < 16; i++) {
    CHECK(fl_look_now(0xFF, i * 24000, true, true) == all[i % 8]);
    CHECK(fl_look_now(0xFF, i * 24000 + 23999, false, true) == (i % 7 == 6 ? FlLook::GLOBE : all[i % 7]));
  }
  const uint8_t two = fl_looks_from("night,radar");
  CHECK(fl_look_now(two, 0, false, true) == FlLook::SCOPE);
  CHECK(fl_look_now(two, 24000, false, true) == FlLook::NIGHT);
  CHECK(fl_look_now(two, 48000, false, true) == FlLook::SCOPE);
  // The trip sits out beside another look with no route, and stays when it is
  // all there is. The globe has something to show either way.
  CHECK(fl_look_now(fl_looks_from("board,trip"), 24000, false, true) == FlLook::BOARD);
  CHECK(fl_look_now(fl_looks_from("board,trip"), 24000, true, true) == FlLook::TRIP);
  CHECK(fl_look_now(fl_look_bit(FlLook::TRIP), 24000, false, true) == FlLook::TRIP);
  CHECK(fl_look_now(fl_looks_from("board,globe"), 24000, false, true) == FlLook::GLOBE);
  // The night map sits out with no area map, and stays when it is all there is
  CHECK(fl_look_now(two, 24000, false, false) == FlLook::SCOPE);
  CHECK(fl_look_now(fl_look_bit(FlLook::NIGHT), 24000, false, false) == FlLook::NIGHT);
  CHECK(fl_look_now(0xFF, 4 * 24000, true, false) == FlLook::AROUND);
  // 49 days up: 4294967295 / 24000 = 178956, 178956 % 8 = 4, % 7 = 1
  CHECK(fl_look_now(0xFF, 4294967295u, true, true) == FlLook::NIGHT);
  CHECK(fl_look_now(0xFF, 4294967295u, false, true) == FlLook::TILT);
  CHECK(fl_look_now(0, 24000, false, true) == FlLook::TILT);  // nothing picked is every look
}

static void test_look_picks() {
  char t[kFlLooksText];
  fl_looks_text(kFlAllLooks, t, sizeof(t));
  CHECK_STR(t, "radar,around,board,trip,tilted,ride,night,globe");
  CHECK_EQ((int) fl_looks_from(t), 0xFF);
  CHECK_EQ((int) fl_looks_from("globe,radar"), 0x81);
  CHECK_EQ((int) fl_looks_from("radar,sky"), 0);
  // fllook, from before the list: 0 all of them, 3 the flight board
  CHECK_EQ((int) fl_looks_of_pick(0), 0xFF);
  CHECK_EQ((int) fl_looks_of_pick(3), 0x04);
  CHECK_EQ((int) fl_looks_of_pick(9), 0xFF);
  CHECK_EQ((int) fl_pick_of_looks(0x04), 3);
  CHECK_EQ((int) fl_pick_of_looks(0x05), 0);
  CHECK_EQ((int) fl_pick_of_looks(0xFF), 0);
  // Saved by older firmware, which has only the pick
  CHECK_EQ((int) fl_looks_loaded(0, 0), 0xFF);
  CHECK_EQ((int) fl_looks_loaded(0, 4), 0x08);
  // Two looks kept, then one picked on older firmware, then back
  CHECK_EQ((int) fl_looks_loaded(0x05, 0), 0x05);
  CHECK_EQ((int) fl_looks_loaded(0x05, 3), 0x04);
  // One look here, taking turns picked on older firmware
  CHECK_EQ((int) fl_looks_loaded(0x04, 0), 0xFF);
}

// With nothing within the distance, a look that can't say so leaves it to the
// quiet sky's radar.
static void test_quiet_look() {
  static uint16_t a[128 * 64], b[128 * 64];
  Plane p;
  snprintf(p.call, sizeof(p.call), "SWA2265");
  p.dist_km = 30;
  Sky sky = sky_of({p});
  FlScene s;
  s.sky = &sky;
  s.radius_km = 80;
  s.radius = "50 mi";
  s.quiet = true;
  static F1Frame f, g;
  f.w = g.w = f.stride = g.stride = 128;
  f.h = g.h = 64;
  f.px = a;
  g.px = b;
  fl_draw_turn(fl_look_bit(FlLook::BOARD), f, s);
  fl_quiet(g, s, "50 mi");
  CHECK(memcmp(a, b, sizeof(a)) == 0);
  CHECK(f.nt == g.nt && f.nt > 0);
  CHECK_STR(f.t[0].s, "Quiet sky");
}

int main() {
  test_look_turns();
  test_look_picks();
  test_quiet_look();
  test_up_forgets();
  test_read_pace();
  test_fi_source();
  test_up_forgets_wait();
  test_urls();
  test_sky_adsblol();
  test_sky_receiver();
  test_sky_far_busy();
  test_sky_keys();
  test_routes();
  test_geometry();
  test_cpa();
  test_pick();
  test_high_town();
  test_names();
  test_text();
  test_receiver_error();
  test_page();
  printf("test_flights: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
