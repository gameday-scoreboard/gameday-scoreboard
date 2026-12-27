// Host tests for the National Weather Service's forecast days (nws.h): the
// location lookup, the forecast's periods as days, its words as weather
// codes, its days over Open-Meteo's, the kickoff's hour, and when each read is due. The replies
// are recorded: Dallas at 10:25 PM on 2026-12-22, so tonight is its first
// period, and Guam at 2:25 PM the day after there.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "nws.h"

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
    auto va = (a);                                                               \
    auto vb = (b);                                                               \
    if (!(va == vb)) {                                                           \
      failures++;                                                                \
      std::ostringstream os;                                                     \
      os << va << " != " << vb;                                                  \
      printf("FAIL %s:%d: %s: %s\n", __FILE__, __LINE__, #a, os.str().c_str()); \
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

static bool days_of(const std::string &json, NwsDays &out) {
  StringSource s(json);
  return parse_nws_days_from(s, out);
}

static std::string period(const char *start, bool day, int t, const char *words) {
  std::ostringstream os;
  os << "{\"startTime\":\"" << start << "\",\"isDaytime\":" << (day ? "true" : "false") << ",\"temperature\":" << t
     << ",\"temperatureUnit\":\"F\",\"shortForecast\":\"" << words << "\"}";
  return os.str();
}

static void test_grid() {
  NwsGrid g;
  StringSource s(slurp("fixtures/nws_point_dallas.json"));
  CHECK(parse_nws_grid_from(s, g));
  // The address the Weather Service's own reply gives for the forecast
  CHECK_EQ(nws_days_url(g), std::string("https://api.weather.gov/gridpoints/FWD/89,104/forecast"));
  CHECK_EQ(nws_grid_url(32.7767f, -96.797f), std::string("https://api.weather.gov/points/32.7767,-96.7970"));
  // Its 404 for Toronto, and offices that can't go into an address
  for (std::string bad : {slurp("fixtures/nws_point_toronto.json"), std::string(),
                          std::string("{\"properties\":{\"gridId\":\"A/B\",\"gridX\":1,\"gridY\":2}}"),
                          std::string("{\"properties\":{\"gridId\":\"TOOLONG\",\"gridX\":1,\"gridY\":2}}"),
                          std::string("{\"properties\":{\"gridId\":\"FWD\",\"gridX\":-1,\"gridY\":2}}"),
                          std::string("{\"properties\":{\"gridId\":\"FWD\",\"gridX\":1}}")}) {
    StringSource b(bad);
    CHECK(!parse_nws_grid_from(b, g));
  }
  for (const char *cc : {"US", "PR", "GU", "VI", "AS", "MP"})
    CHECK(nws_country(cc));
  for (const char *cc : {"CA", "MX", "GB", "BS", ""})
    CHECK(!nws_country(cc));
}

static void test_days() {
  NwsDays d;
  CHECK(days_of(slurp("fixtures/nws_forecast_dallas.json"), d) && d.valid);
  CHECK_EQ(d.day0, wx_days_from_civil(2026, 12, 22));
  // Tuesday at 10 PM: tonight's low, no high left
  CHECK_EQ(d.days[0].hi10, kWxNoFact);
  CHECK_EQ(d.days[0].lo10, (int16_t) 400);
  CHECK_EQ((int) d.days[0].code, 255);
  // Wednesday to Saturday, read off the reply by hand
  const int hi[] = {460, 510, 640, 690}, lo[] = {290, 350, 460, 400}, code[] = {0, 1, 0, 0};
  for (int i = 0; i < 4; i++) {
    CHECK_EQ((int) d.days[i + 1].hi10, hi[i]);
    CHECK_EQ((int) d.days[i + 1].lo10, lo[i]);
    CHECK_EQ((int) d.days[i + 1].code, code[i]);
  }
  // Guam, in the afternoon: today whole, its date the town's own
  CHECK(days_of(slurp("fixtures/nws_forecast_guam.json"), d));
  CHECK_EQ(d.day0, wx_days_from_civil(2026, 12, 23));
  CHECK_EQ((int) d.days[0].hi10, 870);
  CHECK_EQ((int) d.days[0].lo10, 780);
  CHECK_EQ((int) d.days[0].code, 80);
  CHECK_EQ((int) d.days[2].hi10, 880);

  // At 1 AM the first period is what is left of last night: not today's low
  const std::string night = "{\"properties\":{\"periods\": [" + period("2026-12-23T01:00:00-06:00", false, 44, "Clear") +
                            "," + period("2026-12-23T06:00:00-06:00", true, 46, "Sunny") + "," +
                            period("2026-12-23T18:00:00-06:00", false, 29, "Clear") + "," +
                            period("2026-12-24T06:00:00-06:00", true, -5, "Snow") + "," +
                            period("2026-12-24T18:00:00-06:00", false, -12, "Clear") + "]}}";
  CHECK(days_of(night, d));
  CHECK_EQ(d.day0, wx_days_from_civil(2026, 12, 23));
  CHECK_EQ((int) d.days[0].hi10, 460);
  CHECK_EQ((int) d.days[0].lo10, 290);
  CHECK_EQ((int) d.days[1].hi10, -50);
  CHECK_EQ((int) d.days[1].lo10, -120);

  // Not a forecast, cut off, or without tomorrow
  const std::string dallas = slurp("fixtures/nws_forecast_dallas.json");
  for (std::string bad :
       {std::string(), std::string("<html>"), slurp("fixtures/nws_point_toronto.json"),
        std::string("{\"properties\":{\"periods\":[]}}"), std::string("{\"properties\":{\"periods\":null}}"),
        std::string("{\"properties\":{\"periods\":[") + period("2026-12-23T06:00:00-06:00", true, 46, "Sunny") + "]}}",
        dallas.substr(0, 3000)})
    CHECK(!days_of(bad, d));
  // Degrees C, or a temperature in another shape, isn't read as F
  std::string c = night;
  for (size_t at; (at = c.find("\"F\"")) != std::string::npos;)
    c.replace(at, 3, "\"C\"");
  CHECK(!days_of(c, d));
}

static void test_words() {
  const struct {
    const char *words;
    int code;
  } kCases[] = {
      {"Sunny", 0},
      {"Clear", 0},
      {"Mostly Sunny", 1},
      {"Mostly Clear", 1},
      {"Partly Sunny", 2},
      {"Partly Cloudy", 2},
      {"Mostly Cloudy", 3},
      {"Cloudy", 3},
      {"Patchy Fog then Sunny", 45},
      {"Areas Of Drizzle", 51},
      {"Light Rain Likely", 61},
      {"Rain", 63},
      {"Heavy Rain", 65},
      {"Chance Rain Showers", 80},
      {"Chance Rain Showers then Partly Cloudy", 80},
      {"Light Snow", 71},
      {"Snow Likely", 73},
      {"Heavy Snow", 75},
      {"Rain And Snow Showers Likely", 85},
      {"Chance Freezing Rain", 66},
      {"Freezing Drizzle", 56},
      {"Chance Showers And Thunderstorms", 95},
      {"Slight Chance T-storms then Rain Showers", 80},
      {"Rain Showers then Slight Chance Rain And Snow Showers", 80},
      // A slight chance alone is still the day's weather; beside a sky it isn't
      {"Slight Chance Light Snow", 71},
      {"Isolated Rain Showers then Mostly Sunny", 1},
      {"Partly Cloudy then Isolated Rain Showers", 2},
      {"Areas Of Frost then Sunny", 0},
      {"Areas Of Frost", 255},
      {"", 255},
  };
  for (const auto &k : kCases) {
    checks++;
    if ((int) nws_code(k.words) != k.code) {
      failures++;
      printf("FAIL \"%s\": %d != %d\n", k.words, (int) nws_code(k.words), k.code);
    }
  }
  CHECK_EQ((int) nws_code(nullptr), 255);
  CHECK_EQ((int) nws_code(std::string(500, 'x').c_str()), 255);
}

static WxForecast open_meteo(int32_t day0) {
  WxForecast f;
  f.valid = true;
  f.t10 = 640;
  f.day0 = day0;
  WxDay *days[] = {&f.today, &f.next[0], &f.next[1], &f.later};
  for (int i = 0; i < 4; i++)
    *days[i] = WxDay{900 + i, 100 + i, 3, (uint8_t) i};
  f.has_later = true;
  return f;
}

static void test_over_open_meteo() {
  NwsDays d;
  CHECK(days_of(slurp("fixtures/nws_forecast_dallas.json"), d));
  WxForecast f = open_meteo(d.day0);
  wx_use_nws(f, d);
  CHECK(f.nws);
  // Tonight's low is the Weather Service's, the day's high still Open-Meteo's
  CHECK_EQ(f.today.hi10, 900);
  CHECK_EQ(f.today.lo10, 400);
  CHECK_EQ((int) f.today.code, 3);
  CHECK_EQ(f.next[0].hi10, 460);
  CHECK_EQ((int) f.next[0].code, 0);
  CHECK_EQ((int) f.next[0].wday, 1);
  CHECK_EQ(f.later.lo10, 460);
  CHECK_EQ(f.t10, 640);

  // Read again past midnight with the same days: by date, not by place
  f = open_meteo(d.day0 + 1);
  wx_use_nws(f, d);
  CHECK_EQ(f.today.hi10, 460);
  CHECK_EQ(f.later.hi10, 690);
  // Days of another week leave Open-Meteo's
  for (int32_t off : {-9, 9}) {
    f = open_meteo(d.day0 + off);
    wx_use_nws(f, d);
    CHECK(!f.nws && f.today.hi10 == 900 && f.next[0].hi10 == 901 && f.later.hi10 == 903);
  }
  NwsDays none;
  f = open_meteo(d.day0);
  wx_use_nws(f, none);
  CHECK(!f.nws && f.next[0].hi10 == 901);

  // The evening's read keeps the high the afternoon's had
  NwsDays noon;
  noon.valid = true;
  noon.day0 = d.day0;
  noon.days[0].hi10 = 660;
  noon.days[0].code = 80;
  NwsDays eve = d;
  nws_keep_today(eve, noon);
  CHECK_EQ((int) eve.days[0].hi10, 660);
  CHECK_EQ((int) eve.days[0].code, 80);
  CHECK_EQ((int) eve.days[0].lo10, 400);
  noon.day0 -= 9;
  eve = d;
  nws_keep_today(eve, noon);
  CHECK_EQ(eve.days[0].hi10, kWxNoFact);
}

static void test_due() {
  const uint32_t t = 1000;
  const uint32_t half_hour = 30 * 60 * 1000, week = 7u * 24 * 3600 * 1000;
  NwsTown n;
  CHECK_EQ((int) n.due(t), 1);
  n.grid_known = true;
  n.grid_ms = t;
  CHECK_EQ((int) n.due(t), 2);
  n.days.valid = true;
  n.read_ms = t;
  CHECK_EQ((int) n.due(t + half_hour - 1), 0);
  CHECK_EQ((int) n.due(t + half_hour), 2);
  CHECK_EQ((int) n.due(t + week), 1);  // the square is looked up again

  // No answer: Open-Meteo's days at once, the same square after the wait
  NwsTown a = n;
  a.failed(false, 0, 60000, t);
  CHECK(!a.days.valid);
  CHECK_EQ(a.status, 0);
  CHECK_EQ((int) a.due(t + 59999), 0);
  CHECK_EQ((int) a.due(t + 60000), 2);
  a = n;
  a.failed(false, 429, 60000, t);
  CHECK_EQ((int) a.due(t + 60000), 2);
  // A square it no longer knows, or its own error: the location again
  for (int s : {404, 500, 503}) {
    a = n;
    a.failed(false, s, 60000, t);
    CHECK_EQ((int) a.due(t + 59999), 0);
    CHECK_EQ((int) a.due(t + 60000), 1);
  }
  // Not a place it forecasts: not asked again for a week
  a = NwsTown{};
  a.failed(true, 404, 60000, t);
  CHECK(a.outside);
  CHECK_EQ((int) a.due(t + week - 1), 0);
  CHECK_EQ((int) a.due(t + week), 1);
  a = NwsTown{};
  a.failed(true, 500, 60000, t);
  CHECK(!a.outside);
  CHECK_EQ((int) a.due(t + 60000), 1);
}

static bool hour_of(const std::string &json, int64_t kickoff, WxHour &out, size_t *read = nullptr) {
  StringSource s(json);
  const bool ok = parse_nws_hour_from(s, kickoff, out);
  if (read != nullptr)
    *read = s.pos;
  return ok;
}

static void test_kickoff_hour() {
  // Epochs from the calendar (date -d), not from the parser
  CHECK_EQ(nws_epoch("2026-12-22T21:00:00-06:00"), (int64_t) 1797994800);
  CHECK_EQ(nws_epoch("2026-12-23T14:00:00+10:00"), (int64_t) 1797998400);
  CHECK_EQ(nws_epoch("2026-12-22T21:00:00-14:59"), (int64_t) 1797973200 + (14 * 60 + 59) * 60);
  for (const char *bad : {"", "2026-12-22T21:00", "2026-12-22T21:00:00Z", "2026-12-22T21:00:00-99:00", "tonight",
                          "2026-12-22T21:00:00-06:0", "2026-12-22T21:00:00-15:00", "2026-12-22T21:00:00-06:60",
                          "2026-12-22T21:00:00 06:00", "2026-12-22T21:00:00-06.00"})
    CHECK_EQ(nws_epoch(bad), (int64_t) 0);
  CHECK_EQ(nws_epoch(nullptr), (int64_t) 0);

  const std::string json = slurp("fixtures/nws_hourly_dallas.json");
  const int64_t first = 1797994800;  // 9 PM Central, 65 and Chance Rain Showers
  WxHour h;
  size_t read = 0;
  CHECK(hour_of(json, first, h, &read) && h.valid && h.nws);
  CHECK_EQ(h.t10, 650);
  CHECK_EQ((int) h.code, 80);
  CHECK(read < 5000);  // of 162,084: the rest is never read
  // 8:20 PM on Wednesday is in the hour from 8 PM, as is its last second
  WxHour late;
  CHECK(hour_of(json, first + 23 * 3600 + 20 * 60, h) && hour_of(json, first + 24 * 3600 - 1, late));
  CHECK_EQ(h.t10, late.t10);
  CHECK_EQ(h.t10, 390);  // the reply says 39 at 8 PM
  // The last hour it has, and what it hasn't: before the first, past the last
  CHECK(hour_of(json, first + 155 * 3600, h));
  CHECK(!hour_of(json, first - 1, h));
  CHECK(!hour_of(json, first + 156 * 3600, h));
  CHECK(!hour_of(json.substr(0, 20000), first + 100 * 3600, h));
  CHECK(!hour_of(slurp("fixtures/nws_point_toronto.json"), first, h));
  CHECK(!hour_of("", first, h));
}

static void test_kickoff_due() {
  const uint32_t now = 5000, read = 3 * 3600 * 1000;
  const int64_t t = 1797994800, soon = t + 86400, far = t + 7 * 86400;
  WxKicks k;
  CHECK_EQ((int) k.due("1", soon, "Dallas, TX", now, t), 3);
  k.put_venue("Dallas, TX", true, 32.8f, -96.8f, true);
  k.put_venue("London, England", true, 51.5f, -0.1f, false);
  CHECK_EQ((int) k.due("1", soon, "Dallas, TX", now, t), 9);
  CHECK_EQ((int) k.due("1", soon, "London, England", now, t), 4);
  CHECK_EQ((int) k.due("1", far, "Dallas, TX", now, t), 4);  // past its hourly forecast
  k.put_grid("Dallas, TX", NwsGrid{"FWD", 89, 104}, now);
  CHECK_EQ((int) k.due("1", soon, "Dallas, TX", now, t), 10);
  CHECK_EQ(nws_hours_url(k.venue("Dallas, TX")->grid),
           std::string("https://api.weather.gov/gridpoints/FWD/89,104/forecast/hourly"));
  // No answer: Open-Meteo has this read, the Weather Service the next one
  k.nws_failed("Dallas, TX", 0, now);
  CHECK_EQ((int) k.due("1", soon, "Dallas, TX", now + 1, t), 4);
  k.put_slot("1", soon, "Dallas, TX", WxHour{true, 500, 0}, now + 1);
  CHECK_EQ((int) k.due("1", soon, "Dallas, TX", now + 2, t), 0);
  CHECK_EQ((int) k.due("1", soon, "Dallas, TX", now + 1 + read, t), 10);
  // A square it no longer knows is looked up again
  k.nws_failed("Dallas, TX", 404, now);
  CHECK_EQ((int) k.due("1", soon, "Dallas, TX", now + 1 + read, t), 9);
}

int main() {
  test_kickoff_hour();
  test_kickoff_due();
  test_grid();
  test_days();
  test_words();
  test_over_open_meteo();
  test_due();
  printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
