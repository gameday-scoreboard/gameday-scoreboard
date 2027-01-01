// Host tests for Pirate Weather's forecast (pirate.h), an owner's own source:
// the reply as the panel's forecast, its words as weather codes, daylight
// saving, replies that aren't one, and the waits after a failed read. The
// reply is recorded: Grand Junction, Colorado, 7:19 AM on 2023-09-12
// (fixtures/README.md). Its expected values were read off it by hand.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "pirate.h"
#include "weather_page.h"
#include "weather_station.h"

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

static int32_t mdt(int64_t) { return -6 * 3600; }
static int32_t utc(int64_t) { return 0; }
// US Central: CDT until 2 AM on 2026-11-01, CST until 2 AM on 2027-03-14.
static int32_t central(int64_t t) { return t >= 1793516400 && t < 1805011200 ? -6 * 3600 : -5 * 3600; }

// `at`: the panel's clock when it asked, a few seconds after the recording's.
static constexpr int64_t kReadAt = 1694524760;
static bool read(const std::string &json, WxForecast &f, WxUtcOffset offset, float lat = 39.06f, float lon = -108.57f,
                 int64_t at = kReadAt) {
  StringSource s(json);
  return parse_pirate_from(s, lat, lon, at, f, offset);
}

static const char *const kRecorded = "fixtures/pirate_grand_junction.json";

static void test_recorded() {
  WxForecast f;
  CHECK(read(slurp(kRecorded), f, mdt));
  CHECK(f.valid && f.own == kWxSrcPirate && !f.nws);
  CHECK_EQ(f.t10, 596);
  CHECK_EQ(f.feel10, 561);
  CHECK_EQ(f.humidity, 35);
  CHECK_EQ(f.wind10, 91);  // 5.65 mph
  CHECK_EQ(f.code, 3);
  CHECK(!f.night);  // 22 minutes after sunrise
  CHECK_EQ(f.day0, wx_days_from_civil(2023, 9, 12));
  // Tuesday to Friday
  const WxDay *days[] = {&f.today, &f.next[0], &f.next[1], &f.later};
  const int hi[] = {854, 820, 738, 759}, lo[] = {583, 540, 547, 545}, code[] = {3, 63, 63, 0};
  for (int i = 0; i < 4; i++) {
    CHECK_EQ(days[i]->hi10, hi[i]);
    CHECK_EQ(days[i]->lo10, lo[i]);
    CHECK_EQ(days[i]->code, code[i]);
    CHECK_EQ(days[i]->wday, 2 + i);
  }
  CHECK(f.has_later);
  CHECK_EQ(f.sunrise[0], 6 * 60 + 53);
  CHECK_EQ(f.sunset[0], 19 * 60 + 27);
  // The hours from 7 AM
  CHECK_EQ(f.hour0, wx_days_from_civil(2023, 9, 12) * 24 + 7);
  CHECK_EQ(f.n_hours, kWxHours);
  CHECK_EQ(f.hours[0].t10, 599);
  CHECK_EQ(f.hours[1].code, 0);
  CHECK_EQ(f.hours[10].t10, 860);
  CHECK_EQ(f.hours[10].pop, 0);
  CHECK(!f.hours[12].night && f.hours[13].night);  // 7 PM and 8 PM
  CHECK_EQ(f.hours[14].code, 2);

  // A panel on another clock than the town's: the hours and suns are the
  // panel's.
  CHECK(read(slurp(kRecorded), f, utc));
  CHECK_EQ(f.day0, wx_days_from_civil(2023, 9, 12));
  CHECK_EQ(f.hour0, wx_days_from_civil(2023, 9, 12) * 24 + 13);
  CHECK_EQ(f.sunrise[0], 12 * 60 + 53);
  CHECK_EQ(f.sunset[0], kWxNoSun);  // past the panel's midnight

  // A station's report is the usual sources' now, not this one's.
  WxStation s;
  s.valid = true;
  s.at = 1694524740;
  s.t10 = 900;
  CHECK_EQ(wx_with_station(f, s, s.at + 60).t10, 596);
}

// A reply for Dallas read at `now`, whose hours start there and whose days
// start at the four local midnights given.
static std::string reply(int64_t now, int offset_h, const int64_t (&midnight)[4], const char *hour0 = "50") {
  std::string s = "{\"offset\":" + std::to_string(offset_h) + ",\"currently\":{\"time\":" + std::to_string(now) +
                  ",\"icon\":\"clear-night\",\"temperature\":30,\"humidity\":-999,\"windSpeed\":-999},\"hourly\":{\"data\":[";
  for (int i = 0; i < 20; i++)
    s += std::string(i ? "," : "") + "{\"time\":" + std::to_string(now + i * 3600) + ",\"icon\":\"rain\",\"temperature\":" +
         (i == 0 ? hour0 : std::to_string(50 + i).c_str()) + ",\"precipProbability\":0.256}";
  s += "]},\"daily\":{\"data\":[";
  for (int i = 0; i < 4; i++)
    s += std::string(i ? "," : "") + "{\"time\":" + std::to_string(midnight[i]) +
         ",\"icon\":\"snow\",\"temperatureHigh\":60,\"temperatureLow\":40}";
  return s + "]}}";
}

// The panel's day tick (gameday.cpp wx_day_tick_) reads again whenever
// wx_roll_day moves the forecast on, so a forecast just read must not move, or
// the panel reads without end and uses up the owner's key.
static void test_panel_date_ahead() {
  WxForecast f;
  // 3:19 AM on the 13th on the panel, still 7:19 AM on the 12th in the town
  const auto ahead = [](int64_t) { return (int32_t) 14 * 3600; };
  const int32_t panel_day = wx_days_from_civil(2023, 9, 13);
  CHECK(read(slurp(kRecorded), f, ahead));
  CHECK_EQ(f.day0, panel_day);
  CHECK_EQ(f.today.hi10, 820);
  CHECK_EQ(f.today.lo10, 540);
  CHECK_EQ(f.today.wday, 3);
  CHECK_EQ(f.next[0].hi10, 738);
  CHECK_EQ(f.next[1].hi10, 759);
  CHECK(f.has_later);
  CHECK(!wx_roll_day(f, panel_day));
  // At the panel's next midnight it moves on once, and the read after that stays
  CHECK(wx_roll_day(f, panel_day + 1));
  CHECK(read(slurp(kRecorded), f, ahead, 39.06f, -108.57f, kReadAt + 86400));
  CHECK_EQ(f.day0, panel_day + 1);
  CHECK(!wx_roll_day(f, panel_day + 1));

  // Too old a reply to have three days left is a failed read, which waits
  const int64_t days[] = {1793422800, 1793509200, 1793599200, 1793685600};
  const std::string four = reply(1793505600, -5, days);
  CHECK(read(four, f, central, 32.95f, -97.0f, 1793505600 + 86400));
  CHECK(!f.has_later && !wx_roll_day(f, wx_days_from_civil(2026, 11, 1)));
  CHECK(!read(four, f, central, 32.95f, -97.0f, 1793505600 + 2 * 86400));

  // A panel whose date is behind the town's keeps the town's days
  const auto behind = [](int64_t) { return (int32_t) -14 * 3600; };
  CHECK(read(slurp(kRecorded), f, behind));
  CHECK_EQ(f.day0, wx_days_from_civil(2023, 9, 12));
  CHECK(!wx_roll_day(f, wx_days_from_civil(2023, 9, 11)));
}

static void test_codes() {
  const struct {
    const char *icon;
    float cloud;
    int code;
  } kCases[] = {
      {"clear-day", 0.9f, 0}, {"clear-night", 0, 0},    {"partly-cloudy-day", 0, 2}, {"partly-cloudy-night", 0, 2},
      {"cloudy", 0, 3},       {"fog", 0, 45},           {"rain", 0, 63},             {"sleet", 0, 66},
      {"snow", 0, 73},        {"thunderstorm", 0, 95},  {"hail", 0, 96},
      // No sky in the word: the cloud cover has it
      {"wind", 0.1f, 0},      {"wind", 0.5f, 2},        {"wind", 0.9f, 3},           {"none", 0.375f, 0},
      {"none", 0.875f, 2},    {"new-word", -999, 255},  {"", 1, 3},                  {nullptr, -1, 255},
  };
  for (const auto &k : kCases) {
    checks++;
    if ((int) pirate_code(k.icon, k.cloud) != k.code) {
      failures++;
      printf("FAIL %s %.3f: %d != %d\n", k.icon ? k.icon : "(none)", k.cloud, (int) pirate_code(k.icon, k.cloud),
             k.code);
    }
  }
}

static void test_daylight_saving() {
  WxForecast f;
  // 11 PM CDT on 10/31/2026. 2 AM CDT never comes, 1 AM comes twice.
  const int64_t fall[] = {1793422800, 1793509200, 1793599200, 1793685600};
  CHECK(read(reply(1793505600, -5, fall), f, central, 32.95f, -97.0f));
  CHECK_EQ(f.day0, wx_days_from_civil(2026, 10, 31));
  CHECK_EQ(f.today.wday, 6);
  CHECK(f.has_later);
  CHECK_EQ(f.hours[0].t10, 500);
  CHECK_EQ(f.hours[2].t10, 520);  // the first 1 AM
  CHECK_EQ(f.hours[3].t10, 540);  // 2 AM CST, the entry after the second
  for (const auto &h : f.hours)
    CHECK(!h.skipped);
  CHECK_EQ(f.hours[3].pop, 26);
  CHECK_EQ(f.humidity, kWxNoFact);
  CHECK_EQ(f.wind10, kWxNoFact);
  CHECK_EQ(f.feel10, kWxNoFact);
  CHECK(f.night);
  // Colder now than the low: the low is what it is now
  CHECK_EQ(f.today.lo10, 300);
  CHECK_EQ(f.today.hi10, 600);

  // 11 PM CST on 3/13/2027: 2 AM is skipped, and two hours after midnight is 3
  const int64_t spring[] = {1804917600, 1805004000, 1805086800, 1805173200};
  CHECK(read(reply(1805000400, -6, spring), f, central, 32.95f, -97.0f));
  CHECK_EQ(f.day0, wx_days_from_civil(2027, 3, 13));
  CHECK_EQ(f.hours[2].t10, 520);
  CHECK(f.hours[3].skipped);
  CHECK_EQ(f.hours[3].code, 255);
  CHECK_EQ(f.hours[4].t10, 530);
  CHECK_EQ(wx_hour_on(f, f.hour0 + 1, 2), f.hour0 + 4);
}

static void test_not_a_forecast() {
  const std::string whole = slurp(kRecorded);
  WxForecast f;
  f.t10 = 777;
  auto without = [&](const char *word) {
    std::string s = whole;
    for (size_t at; (at = s.find(word)) != std::string::npos;)
      s[at + 1] = 'X';
    return s;
  };
  for (const std::string &bad :
       {std::string(), std::string("<html>"), std::string("[]"), std::string("{}"),
        std::string("{\"message\":\"Unauthorized\"}"), whole.substr(0, 400), whole.substr(0, whole.size() - 100),
        without("\"currently\""), without("\"daily\""), without("\"temperatureHigh\"")})
    CHECK(!read(bad, f, mdt));
  CHECK_EQ(f.t10, 777);  // left as it was

  // No hours still makes the card; no data for one hour leaves it empty
  CHECK(read(without("\"hourly\""), f, mdt));
  CHECK_EQ(f.n_hours, 0);
  const int64_t days[] = {1793422800, 1793509200, 1793599200, 1793685600};
  CHECK(read(reply(1793505600, -5, days, "-999"), f, central));
  CHECK_EQ(f.hours[0].code, 255);
  CHECK_EQ(f.hours[1].t10, 510);
  // Days that don't follow each other, or a time no clock has
  const int64_t gap[] = {1793422800, 1793509200, 1793685600, 1793772000};
  CHECK(!read(reply(1793505600, -5, gap), f, central));
  const int64_t huge[] = {INT64_MAX, INT64_MAX, INT64_MAX, INT64_MAX};
  CHECK(!read(reply(1793505600, -5, huge), f, central));
  CHECK(!read(reply(1793505600, 99, days), f, central));
}

// The town's height above sea level, for Flights: feet in the reply (units=us)
static void test_height() {
  WxForecast f;
  CHECK(read(slurp(kRecorded), f, mdt));
  CHECK_EQ(f.elev_m, kWxNoFact);  // recorded before Pirate Weather sent it
  const std::string rest = slurp(kRecorded).substr(1);
  const struct {
    const char *sent;
    int m;
  } heights[] = {{"5280", 1609},        {"0", 0},           {"-1411", -430},      {"16732", 5100},     {"null", kWxNoFact},
                 {"\"12\"", kWxNoFact}, {"1e9", kWxNoFact}, {"-1700", kWxNoFact}, {"-999", kWxNoFact}, {"-998", -304}, {"29600", kWxNoFact}};
  for (const auto &h : heights) {
    WxForecast at;
    CHECK(read(std::string("{\"elevation\":") + h.sent + "," + rest, at, mdt));
    CHECK_EQ(at.elev_m, h.m);
  }
}

static void test_waits() {
  const std::string url = pirate_url(32.9546f, -97.015f);
  CHECK(url == "https://api.pirateweather.net/forecast/panel/32.9546,-97.0150?units=us&version=2&exclude=minutely,alerts,flags");

  const uint32_t minute = 60 * 1000, t = 5000;
  WxOwnReads r;
  CHECK(r.ready(0) && r.ready(t));
  // No answer: a short wait
  r.failed(0, 0, t, 0);
  CHECK_EQ(r.status, 0);
  CHECK(!r.ready(t + 1000));
  CHECK(r.ready(t + 2 * minute));
  // A wrong key and a used-up month: up to 5 minutes, then up to an hour
  for (int status : {401, 429}) {
    r = WxOwnReads{};
    r.failed(status, 0, t, 0);
    CHECK_EQ(r.status, status);
    CHECK(!r.ready(t + 2 * minute));
    CHECK(r.ready(t + 5 * minute));
    for (int i = 0; i < 300; i++)
      r.failed(status, 0, t, UINT32_MAX);
    CHECK(!r.ready(t + 29 * minute));
    CHECK(r.ready(t + 60 * minute));
  }
  // Told to wait two hours: an hour still, with nothing on top
  r = WxOwnReads{};
  r.failed(429, 120 * minute, t, 900000);
  CHECK(!r.ready(t + 59 * minute));
  CHECK(r.ready(t + 60 * minute));
  r.answered();
  CHECK_EQ(r.status, 200);
  CHECK(r.ready(t));
  // The clock's millis() at 0 is still a failure
  r.failed(0, 0, 0, 0);
  CHECK(!r.ready(1000));
}

int main() {
  test_recorded();
  test_panel_date_ahead();
  test_codes();
  test_daylight_saving();
  test_not_a_forecast();
  test_height();
  test_waits();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
