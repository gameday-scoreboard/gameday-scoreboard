// Host tests for Tomorrow.io's forecast (tomorrow_io.h), an owner's own source:
// the reply as the panel's forecast, its codes, a read before 6 AM, times on
// UTC, and replies that aren't a forecast. The reply is put together from
// three recorded ones (fixtures/README.md); its expected values were read off
// it by hand.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "tomorrow_io.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

#define CHECK_EQ(a, b)                                                           \
  do {                                                                           \
    checks++;                                                                    \
    const long long va = (long long) (a), vb = (long long) (b);                  \
    if (va != vb) {                                                              \
      failures++;                                                                \
      printf("FAIL %s:%d: %s: %lld != %lld\n", __FILE__, __LINE__, #a, va, vb);  \
    }                                                                            \
  } while (0)

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// Reads as the panel does, off the socket.
struct StringSource : ByteSource {
  explicit StringSource(std::string s) : s(std::move(s)) {}
  size_t next_block(char *buf, size_t n) override {
    const size_t take = s.copy(buf, n, pos);
    pos += take;
    return take;
  }
  std::string s;
  size_t pos{0};
};

static int32_t edt(int64_t) { return -4 * 3600; }
static int32_t utc(int64_t) { return 0; }

// The panel's clock when it asked: 10:16 PM on Saturday, 2022-04-16, in Florida.
static constexpr int64_t kReadAt = 1650161770;
static bool read(const std::string &json, WxForecast &f, WxUtcOffset offset = edt, int64_t at = kReadAt) {
  StringSource s(json);
  return parse_tomorrow_from(s, 25.77f, -80.19f, at, f, offset);
}

static std::string recorded() { return slurp("fixtures/tomorrow_florida.json"); }

static std::string swap(std::string s, const std::string &from, const std::string &to) {
  size_t n = 0;
  for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size(), n++)
    s.replace(at, from.size(), to);
  CHECK(n > 0);
  return s;
}

static void test_recorded() {
  WxForecast f;
  CHECK(read(recorded(), f));
  CHECK(f.valid && f.own == kWxSrcTomorrow && !f.nws);
  CHECK_EQ(f.t10, 745);
  CHECK_EQ(f.feel10, 745);
  CHECK_EQ(f.humidity, 83);
  CHECK_EQ(f.wind10, 54);  // 3.36 mph
  CHECK_EQ(f.code, 1);
  CHECK(f.night);  // 10:16 PM
  CHECK_EQ(f.day0, wx_days_from_civil(2022, 4, 16));
  // Saturday to Tuesday
  const WxDay *days[] = {&f.today, &f.next[0], &f.next[1], &f.later};
  const int hi[] = {871, 879, 843, 783}, lo[] = {654, 660, 668, 651}, code[] = {1, 3, 3, 3}, wday[] = {6, 0, 1, 2};
  for (int i = 0; i < 4; i++) {
    CHECK(days[i]->hi10 == hi[i] || (i == 0 && days[i]->hi10 == 870));  // 87.05 rounds either way
    CHECK_EQ(days[i]->lo10, lo[i]);
    CHECK_EQ(days[i]->code, code[i]);
    CHECK_EQ(days[i]->wday, wday[i]);
    CHECK_EQ(f.sunrise[i], 6 * 60 + 55 - i);
    CHECK_EQ(f.sunset[i], 19 * 60 + 43 + i);
  }
  CHECK(f.has_later);
  // The hours from 10 PM
  CHECK_EQ(f.hour0, wx_days_from_civil(2022, 4, 16) * 24 + 22);
  CHECK_EQ(f.n_hours, kWxHours);
  CHECK_EQ(f.hours[0].t10, 729);
  CHECK_EQ(f.hours[1].code, 3);
  CHECK_EQ(f.hours[9].code, 2);
  CHECK_EQ(f.hours[14].t10, 822);
  CHECK_EQ(f.hours[14].pop, 0);
  CHECK(f.hours[8].night && !f.hours[10].night);  // 6 AM and 8 AM

  // A panel already on Sunday, in UTC: it starts there, so the panel's day tick
  // (gameday.cpp wx_day_tick_) doesn't move it on and read again without end
  CHECK(read(recorded(), f, utc));
  CHECK_EQ(f.day0, wx_days_from_civil(2022, 4, 17));
  CHECK_EQ(f.today.hi10, 879);
  CHECK_EQ(f.today.wday, 0);
  CHECK_EQ(f.next[1].hi10, 783);
  CHECK(!wx_roll_day(f, wx_days_from_civil(2022, 4, 17)));
  CHECK_EQ(f.hour0, wx_days_from_civil(2022, 4, 17) * 24 + 2);
}

// At 3:16 AM on Sunday the first day is still Saturday's, which began at 6 AM.
static void test_before_six() {
  WxForecast f;
  CHECK(read(swap(recorded(), "2022-04-16T22:16:00", "2022-04-17T03:16:00"), f));
  CHECK_EQ(f.day0, wx_days_from_civil(2022, 4, 17));
  CHECK_EQ(f.today.hi10, 879);
  CHECK_EQ(f.today.wday, 0);
  CHECK_EQ(f.sunrise[0], 6 * 60 + 54);
  CHECK(!f.has_later);  // one day fewer left
  // A panel two days on has too few days left: a failed read, which waits
  CHECK(!read(recorded(), f, edt, kReadAt + 2 * 86400));
  // One still on Friday keeps the town's days
  CHECK(read(recorded(), f, edt, kReadAt - 86400));
  CHECK_EQ(f.day0, wx_days_from_civil(2022, 4, 16));
}

static void test_times() {
  CHECK_EQ(own_epoch("2026-12-23T07:00:00-06:00"), 1798030800);
  CHECK_EQ(own_epoch("2026-12-23T13:00:00Z"), 1798030800);
  CHECK_EQ(own_epoch("2026-12-23T18:30:00+05:30"), 1798030800);
  for (const char *bad : {"", "soon", "2026-12-23", "2026-12-23T07:00:00", "2026-12-23T07:00:00-99:00",
                          "2026-12-23T07:00:00-xx", "2026-12-23T07:00:00-", "2026-12-23T07:00:00-06",
                          "2026-12-23T07:00:00-06:", "2026-12-23T07:00:00-06:0", "2026-12-23T07:00:00-0600",
                          "2026-12-23T07:00:00-06:60"})
    CHECK_EQ(own_epoch(bad), 0);
  CHECK_EQ(own_epoch(nullptr), 0);
  // One digit a field: the time ends before the zone's place in a full one.
  // What follows it here is another text, which must not be read as its zone.
  const char text[] = "2026-1-2T3:4\0xxxxZ";
  CHECK_EQ(own_epoch(text), 0);
  const std::string alone = "2026-1-2T3:4";  // nor past its own end (the sanitizers)
  CHECK_EQ(own_epoch(std::vector<char>(alone.c_str(), alone.c_str() + alone.size() + 1).data()), 0);
  // A town on UTC
  WxForecast f;
  CHECK(read(swap(recorded(), "-04:00", "Z"), f, utc, kReadAt - 4 * 3600));
  CHECK_EQ(f.hour0, wx_days_from_civil(2022, 4, 16) * 24 + 22);
  CHECK_EQ(f.sunrise[0], 6 * 60 + 55);
}

static void test_codes() {
  const int kCases[][2] = {{0, 255},   {1000, 0},  {1100, 1},  {1101, 2},  {1102, 3},  {1001, 3},  {2000, 45},
                           {2100, 45}, {4000, 51}, {4200, 61}, {4001, 63}, {4201, 65}, {5001, 71}, {5100, 71},
                           {5000, 73}, {5101, 75}, {6000, 56}, {6200, 66}, {6001, 66}, {6201, 67}, {7102, 66},
                           {7000, 66}, {7101, 67}, {8000, 95}, {9999, 255}, {-1, 255}, {66536, 255}};
  for (const auto &k : kCases)
    CHECK_EQ(tomorrow_code(k[0]), k[1]);
}

static void test_not_a_forecast() {
  const std::string whole = recorded();
  WxForecast f;
  f.t10 = 777;
  for (const std::string &bad :
       {std::string(), std::string("<html>"), std::string("[]"), std::string("{}"),
        std::string("{\"code\":429001,\"type\":\"Too Many Calls\",\"message\":\"The request limit has been reached\"}"),
        whole.substr(0, 400), whole.substr(0, whole.size() - 100), swap(whole, "\"current\"", "\"gone\""),
        swap(whole, "\"1d\"", "\"gone\""), swap(whole, "\"temperatureMax\"", "\"gone\""),
        swap(whole, "2022-04-18T06:00:00", "2022-04-25T06:00:00")})
    CHECK(!read(bad, f));
  CHECK_EQ(f.t10, 777);  // left as it was

  // No hours, suns or facts still makes the card
  CHECK(read(swap(swap(swap(whole, "\"1h\"", "\"gone\""), "sunriseTime", "gone"), "humidity", "gone"), f));
  CHECK_EQ(f.n_hours, 0);
  CHECK_EQ(f.sunrise[0], kWxNoSun);
  CHECK_EQ(f.humidity, kWxNoFact);
}

// One read, with no key in the address, that asks for all three at once.
static void test_url() {
  const std::string url = tomorrow_url(-32.9546f, -170.0152f);
  CHECK(url.rfind("https://api.tomorrow.io/v4/timelines?location=-32.9546,-170.0152&fields=", 0) == 0);
  CHECK(url.find("&timesteps=current,1h,1d&") != std::string::npos);
  CHECK(url.rfind("&endTime=nowPlus4d") == url.size() - 18);  // not cut short
  CHECK(url.find("apikey") == std::string::npos);
}

// Flights needs the town's height, which this source never sends: Open-Meteo
// is asked for it once.
static void test_height() {
  WxForecast f;
  CHECK(read(slurp("fixtures/tomorrow_florida.json"), f, edt));
  CHECK_EQ(f.elev_m, kWxNoFact);
  CHECK(wx_height_due(f, true, false, false, false));
  CHECK(!wx_height_due(f, false, false, false, false));  // Flights isn't up
  CHECK(!wx_height_due(f, true, true, false, false));    // known
  CHECK(!wx_height_due(f, true, false, true, false));    // answered already
  CHECK(!wx_height_due(f, true, false, false, true));    // a failed read waits
  WxForecast g = f;
  g.elev_m = 0;  // a source that sent one, at the sea
  CHECK(!wx_height_due(g, true, false, false, false));
  g = f;
  g.own = 0;  // the usual sources' read has it, or there is none to be had
  CHECK(!wx_height_due(g, true, false, false, false));
  CHECK(!wx_height_due(WxForecast{}, true, false, false, false));  // no forecast yet
}

int main() {
  test_recorded();
  test_before_six();
  test_times();
  test_codes();
  test_not_a_forecast();
  test_url();
  test_height();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
