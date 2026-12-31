// Host tests for the weather now from airport weather stations
// (weather_station.h): the reports' weather and clouds as the page's codes,
// which station is used, when the reads go out, and what the forecast shows
// with a report. Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "weather_station.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK_EQ(a, b)                                                     \
  do {                                                                     \
    checks++;                                                              \
    auto va = (a);                                                         \
    auto vb = (b);                                                         \
    if (!(va == vb)) {                                                     \
      failures++;                                                          \
      std::ostringstream os;                                               \
      os << "FAIL " << __FILE__ << ":" << __LINE__ << ": " #a " is " << va \
         << ", expected " << vb;                                           \
      printf("%s\n", os.str().c_str());                                    \
    }                                                                      \
  } while (0)
#define CHECK(cond) CHECK_EQ((bool) (cond), true)

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static int code(const char *weather, int cover = 3, bool cold = false) { return wx_report_code(weather, cover, cold); }
static std::string words(const char *weather, bool cold = false) {
  return wx_words((uint8_t) code(weather, 3, cold), true);
}

// The groups come from the reports 1,000 stations around the world had out on
// 2026-12-22, and their meaning from the METAR code (WMO No. 306, FM 15).
static void test_weather_groups() {
  for (const char *w : {"TS", "VCTS", "-TSRA", "+TSRA BR", "TSRA", "VCTSRA", "VCTS -RA BR", "-RA VCTS", "TS FG"})
    CHECK_EQ(words(w), std::string("Storms"));
  CHECK_EQ(code("-RA"), 61);
  CHECK_EQ(code("RA BR"), 63);
  CHECK_EQ(code("+RA RA"), 65);
  CHECK_EQ(code("-RA -DZ"), 61);
  CHECK_EQ(code("-DZ RA"), 63);
  CHECK_EQ(code("-SHRA BR"), 80);
  CHECK_EQ(code("SHRA"), 81);
  CHECK_EQ(code("+SHRA"), 82);
  CHECK_EQ(code("-DZ BR"), 51);
  CHECK_EQ(code("DZ"), 53);
  CHECK_EQ(code("+DZ"), 55);
  CHECK_EQ(code("-FZDZ"), 56);
  CHECK_EQ(code("-FZRA -PL -SN"), 66);
  CHECK_EQ(code("FZRA"), 67);
  CHECK_EQ(code("PL"), 67);
  CHECK_EQ(code("-SN BR"), 71);
  CHECK_EQ(code("SN FZFG"), 73);
  CHECK_EQ(code("+SN"), 75);
  CHECK_EQ(code("-SHGS -SHSN"), 85);
  CHECK_EQ(code("SHSN"), 86);
  CHECK_EQ(code("SG"), 77);
  CHECK_EQ(code("RASN"), 63);  // more rain than snow
  CHECK_EQ(code("SNRA"), 73);
  CHECK_EQ(code("FG"), 45);
  CHECK_EQ(code("FZFG"), 48);
  // A station that can't tell what falls: rain, or snow when it's freezing
  CHECK_EQ(words("UP"), std::string("Rain"));
  CHECK_EQ(words("UP", true), std::string("Snow"));
  CHECK_EQ(words("BR SH UP"), std::string("Showers"));
  CHECK_EQ(words("-SN UP"), std::string("Snow"));
  // Not weather falling here now: the clouds say it. Mist, haze, nearby
  // showers and fog, fog in patches, blown snow, and weather that is over.
  for (const char *w : {"BR", "HZ", "FU", "IC", "VCSH", "VCFG", "BCFG", "MIFG", "PRFG", "BLSN", "DRSN", "RERA", "RETS",
                        "", " ", "-", "+", "R", "VC", "//"})
    CHECK_EQ(code(w, 2), 2);
  CHECK_EQ(code(nullptr, 1), 1);
  CHECK_EQ(code(nullptr, -1), 255);
}

// One report, as the service writes it
static std::string report(const char *id, int64_t at, float lat, float lon, const char *rest) {
  char buf[400];
  snprintf(buf, sizeof(buf), "{\"icaoId\":\"%s\",\"obsTime\":%lld,\"lat\":%.4f,\"lon\":%.4f,%s}", id, (long long) at,
           lat, lon, rest);
  return buf;
}

static WxStation nearest(const std::string &json, int64_t now, bool ok = true) {
  WxStation s;
  CHECK_EQ(parse_stations(json, 40.0f, -100.0f, now, s), ok);
  return s;
}

static void test_clouds() {
  const int64_t now = 1800000000;
  const struct {
    const char *rest;
    int code;
  } kSkies[] = {
      {"\"temp\":20,\"cover\":\"CLR\",\"clouds\":[]", 0},
      {"\"temp\":20,\"cover\":\"CAVOK\"", 0},
      {"\"temp\":20,\"clouds\":[{\"cover\":\"SKC\"}]", 0},
      {"\"temp\":20,\"cover\":\"FEW\",\"clouds\":[{\"cover\":\"FEW\",\"base\":900}]", 1},
      {"\"temp\":20,\"clouds\":[{\"cover\":\"FEW\"},{\"cover\":\"SCT\"}]", 2},
      // The thickest layer, wherever it is in the list
      {"\"temp\":20,\"cover\":\"SCT\",\"clouds\":[{\"cover\":\"BKN\"},{\"cover\":\"SCT\"}]", 3},
      {"\"temp\":20,\"clouds\":[{\"cover\":\"OVC\"}]", 3},
      {"\"temp\":20,\"cover\":\"OVX\",\"clouds\":[{\"cover\":\"OVX\"}]", 3},
      {"\"temp\":20,\"wxString\":null,\"clouds\":null", 255},
      {"\"temp\":20,\"wxString\":\"-RA\",\"cover\":\"CLR\"", 61},
      {"\"temp\":-3,\"wxString\":\"UP\"", 73},
  };
  for (const auto &k : kSkies)
    CHECK_EQ((int) nearest("[" + report("KAAA", now - 60, 40, -100, k.rest) + "]", now).code, k.code);
}

// How far the station sees, in hundredths of a kilometer: a number, a number
// as text or "10+". The start of any other text isn't the distance.
static void test_sight() {
  const int64_t now = 1800000000;
  const int none = WxStation{}.sight;
  const struct {
    const char *visib;
    int sight;  // the mile is 1.609344 km
    bool more;
  } kSights[] = {
      {"\"10+\"", 1609, true},  {"\"6+\"", 966, true},      {"\"3\"", 483, false},     {"0.25", 40, false},
      {"\"0.5\"", 80, false},   {"0", 0, false},            {"\"1/2\"", none, false},  {"\"0unknown\"", none, false},
      {"\"1 1/2\"", none, false}, {"\"10++\"", none, false}, {"\"10+SM\"", none, false}, {"\"+10\"", none, false},
      {"\"\"", none, false},      {"\"+\"", none, false},    {"null", none, false},      {"\"M\"", none, false},
  };
  for (const auto &k : kSights) {
    const std::string rest = std::string("\"temp\":20,\"cover\":\"CLR\",\"visib\":") + k.visib;
    const WxStation s = nearest("[" + report("KAAA", now - 60, 40, -100, rest.c_str()) + "]", now);
    CHECK(s.valid);
    CHECK_EQ((int) s.sight, k.sight);
    CHECK_EQ(s.sight_more, k.more);
  }
}

static void test_which_station() {
  // The Gulf coast on 2026-12-22 at 10:14 PM Central, as the service sent it.
  // Kenner, Louisiana is beside New Orleans airport (KMSY), whose newest
  // report, 10:05 PM, was 17.8 C with a thunderstorm and light rain. The next
  // nearest is Lakefront (KNEW), 10:08 PM: 16.7 C, a thunderstorm and mist.
  const std::string gulf = slurp("fixtures/wx_stations_gulf.json");
  const float lat = 29.9941f, lon = -90.2417f;
  WxStation s;
  CHECK(parse_stations(gulf, lat, lon, 1797999240, s));
  CHECK(s.valid && s.near);
  CHECK_EQ(std::string(s.id), std::string("KMSY"));
  CHECK_EQ(s.at, (int64_t) 1797998700);
  CHECK_EQ(s.t10, 640);
  CHECK_EQ((int) s.code, 95);
  CHECK(s.km > 3.0f && s.km < 4.0f);
  // 90 minutes after KMSY's last report, Lakefront's is still fresh for
  // three more; after that nothing is.
  CHECK(parse_stations(gulf, lat, lon, 1797998700 + 5400, s));
  CHECK_EQ(std::string(s.id), std::string("KNEW"));
  CHECK_EQ(s.t10, 621);
  CHECK(parse_stations(gulf, lat, lon, 1797998880 + 5400, s));
  CHECK(!s.valid);

  const int64_t now = 1800000000;
  const std::string ok = "\"temp\":10,\"cover\":\"CLR\"", none = "\"temp\":null,\"cover\":\"CLR\"";
  const std::string near_none = report("KAAA", now - 300, 40.1f, -100, none.c_str()),
                    near_older = report("KAAA", now - 3000, 40.1f, -100, ok.c_str()),
                    mid_old = report("KBBB", now - 5400, 40.2f, -100, ok.c_str()),
                    far_ok = report("KCCC", now - 5399, 40.3f, -100, ok.c_str()),
                    farther = report("KDDD", now, 39.6f, -100, ok.c_str());
  // The nearest has no temperature and the next is 90 minutes old
  for (const std::string &list : {near_none + "," + mid_old + "," + far_ok + "," + farther,
                                  farther + "," + far_ok + "," + mid_old + "," + near_none,
                                  near_older + "," + near_none + "," + far_ok,
                                  near_none + "," + near_older + "," + far_ok}) {
    s = nearest("[" + list + "]", now);
    CHECK(s.valid);
    CHECK_EQ(std::string(s.id), std::string("KCCC"));
    CHECK_EQ(s.t10, 500);
  }
  // A clock ahead of the panel's by a little is fine, by hours is not
  CHECK(nearest("[" + report("KAAA", now + 600, 40, -100, ok.c_str()) + "]", now).valid);
  CHECK(!nearest("[" + report("KAAA", now + 601, 40, -100, ok.c_str()) + "]", now).valid);
  // East and west shrink away from the equator: at 60 north, 0.3 degrees east
  // is nearer than 0.2 north
  const std::string ew = "[" + report("NNNN", now, 60.2f, 10, ok.c_str()) + "," + report("EEEE", now, 60, 10.3f, ok.c_str()) + "]";
  CHECK(parse_stations(ew, 60.0f, 10.0f, now, s));
  CHECK_EQ(std::string(s.id), std::string("EEEE"));
  // Outside the small box, on the wide read
  s = nearest("[" + report("KAAA", now, 40.9f, -100, ok.c_str()) + "]", now);
  CHECK(s.valid && !s.near);
  // More stations than are kept, the good one nearest and last
  std::string many = "[";
  for (int i = 0; i < 40; i++)
    many += report(("K" + std::to_string(100 + i)).c_str(), now, 40.39f - 0.005f * i, -100, none.c_str()) + ",";
  s = nearest(many + report("KZZZ", now, 40.01f, -100, ok.c_str()) + "]", now);
  CHECK_EQ(std::string(s.id), std::string("KZZZ"));
  // Reports that can't be placed or read are passed over
  s = nearest("[null,7,{},{\"icaoId\":\"KAAA\"}," +
                  report("", now, 40, -100, ok.c_str()) + "," + report("KBAD", now, 40, -100, "\"temp\":\"10\"") + "," +
                  report("KHOT", now, 40, -100, "\"temp\":999") + "," + report("KFAR", now, 400, -100, ok.c_str()) + "," + farther + "]",
              now);
  CHECK_EQ(std::string(s.id), std::string("KDDD"));

  CHECK(!nearest("[]", now).valid);
  nearest("{\"status\":\"error\"}", now, false);
  nearest("<html>", now, false);
  nearest("", now, false);
  // Cut off part way: the last good report stays in use, so nothing is taken
  nearest("[" + farther + ",{\"icaoId\":\"K", now, false);
  nearest("[" + farther, now, false);
}

static void test_url() {
  CHECK_EQ(stations_url(32.9546f, -97.0150f, false),
           std::string("https://aviationweather.gov/api/data/metar?bbox=32.55,-97.42,33.35,-96.61&format=json&hours=2"));
  CHECK_EQ(stations_url(-33.8678f, 151.2073f, true),
           std::string("https://aviationweather.gov/api/data/metar?bbox=-34.87,150.21,-32.87,152.21&format=json&hours=2"));
  // The map's edges
  CHECK_EQ(stations_url(89.9f, 179.9f, true),
           std::string("https://aviationweather.gov/api/data/metar?bbox=88.90,178.90,90.00,180.00&format=json&hours=2"));
}

static void test_reads() {
  const uint32_t min = 60 * 1000;
  WxStation none, near, far;
  near.valid = near.near = far.valid = true;
  WxStationReads r;
  CHECK(r.due(0));
  // No station in the small box: the wide one at once, then every 15 minutes
  r.answered(1000, none);
  CHECK(r.wide && r.due(1000));
  r.answered(2000, far);
  CHECK(r.wide && r.now.valid);
  CHECK(!r.due(2000 + 15 * min - 1));
  CHECK(r.due(2000 + 15 * min));
  // The one in the small box is back
  r.answered(3000, near);
  CHECK(!r.wide && !r.due(3000));
  // None anywhere: no quicker than 15 minutes, and the old report goes
  r = WxStationReads{};
  r.answered(1000, near);
  r.answered(2000, none);
  CHECK(r.now.valid && r.due(2000));  // the wide box is still to be asked
  r.answered(3000, none);
  CHECK(!r.now.valid && !r.due(3000 + 15 * min - 1) && r.due(3000 + 15 * min));
  // Failures keep the report and never ask sooner than a good read would,
  // across millis() wrapping
  r.answered(1000, near);
  for (uint32_t i = 0, ms = UINT32_MAX - 20 * min; i < 6; i++, ms += 15 * min) {
    r.failed(ms, false, 0, i * 12345);
    CHECK(r.now.valid);
    CHECK(!r.due(ms + 15 * min - 1));
    CHECK(r.due(ms + 15 * min));
  }
  // Refused with a Retry-After of 40 minutes
  r.failed(5000, true, 40 * min, 0);
  CHECK(!r.due(5000 + 40 * min - 1));
  r.answered(6000, near);
  CHECK_EQ((int) r.fail.streak, 0);
}

static void test_shown() {
  const int64_t now = 1800000000;
  WxForecast f;
  f.valid = true;
  f.t10 = 620;
  f.feel10 = 600;
  f.code = 3;
  f.night = true;
  f.today.hi10 = 700;
  f.today.lo10 = 610;
  f.next[0].code = 61;
  WxStation s;
  s.valid = true;
  s.t10 = 640;
  s.code = 95;
  s.at = now - 5399;
  WxForecast w = wx_with_station(f, s, now);
  CHECK_EQ(w.t10, 640);
  CHECK_EQ((int) w.code, 95);
  CHECK_EQ((int) w.feel10, 620);  // still 2 degrees under
  CHECK(w.night && w.today.hi10 == 700 && w.today.lo10 == 610 && w.next[0].code == 61);
  // Outside the day's forecast range
  s.t10 = 720;
  CHECK_EQ(wx_with_station(f, s, now).today.hi10, 720);
  s.t10 = 590;
  CHECK_EQ(wx_with_station(f, s, now).today.lo10, 590);
  // No feels like, and a station that says nothing of the sky
  s.code = 255;
  f.feel10 = kWxNoFact;
  w = wx_with_station(f, s, now);
  CHECK(w.t10 == 590 && w.code == 3 && w.feel10 == kWxNoFact);
  // Open-Meteo's now: the report is 90 minutes old, there is none, or the
  // clock isn't set
  s.at = now - 5400;
  CHECK_EQ(wx_with_station(f, s, now).t10, 620);
  CHECK_EQ(wx_with_station(f, WxStation{}, now).t10, 620);
  s.at = now;
  CHECK_EQ(wx_with_station(f, s, 0).t10, 620);
  f.valid = false;
  CHECK(!wx_with_station(f, s, now).valid);
}

int main() {
  test_weather_groups();
  test_clouds();
  test_sight();
  test_which_station();
  test_url();
  test_reads();
  test_shown();
  printf("test_weather_station: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
