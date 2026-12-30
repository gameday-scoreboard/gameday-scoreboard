// Host tests for the Weather page: the forecast's hours, suns and facts
// (weather.h), what the page says (weather_page.h), and its place under
// Showing and After the game (showing.h, wake.h). Build with `make` in tests/.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "showing.h"
#include "wake.h"
#include "weather.h"
#include "weather_page.h"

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

#define CHECK_STR(a, b) CHECK_EQ(std::string(a), std::string(b))

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// 2026-11-23, the day the Coppell fixtures were read (3:15 AM Central).
static const int32_t kDay = wx_days_from_civil(2026, 11, 23);
static int32_t at(int hour, int minute) { return kDay * 1440 + hour * 60 + minute; }

static WxForecast coppell() {
  WxForecast f;
  std::string json = slurp("fixtures/wx_forecast_hourly_coppell.json");
  CHECK(parse_forecast(json, f));
  return f;
}

static WxPageIn page_in(int32_t now_min, int w = 128, int h = 64) {
  WxPageIn in;
  in.town = true;
  in.fresh = true;
  in.fahrenheit = true;
  in.w = (int16_t) w;
  in.h = (int16_t) h;
  in.now_min = now_min;
  in.epoch = 0;
  return in;
}

static void test_parse_hours() {
  WxForecast f = coppell();
  CHECK(f.valid);
  CHECK_EQ(wx_deg(f.t10, true), 43);
  CHECK_EQ(f.day0, kDay);
  // The hour under way and the 14 after it
  CHECK_EQ(f.hour0, at(3, 0) / 60);
  CHECK_EQ((int) f.n_hours, 15);
  CHECK_EQ((int) f.hours[0].t10, 434);
  CHECK_EQ((int) f.hours[0].code, 0);
  CHECK_EQ((int) f.hours[0].pop, 0);
  CHECK(f.hours[0].night);
  CHECK(!f.hours[5].night);  // 8 AM, after the 7:05 sunrise
  CHECK_EQ((int) f.hours[14].t10, 507);
  // Each day's sunrise and sunset, minutes into the day
  CHECK_EQ((int) f.sunrise[0], 7 * 60 + 5);
  CHECK_EQ((int) f.sunset[0], 17 * 60 + 22);
  CHECK_EQ((int) f.sunrise[3], 7 * 60 + 8);
  CHECK(wx_hour_at(f, at(3, 0) / 60) == &f.hours[0]);
  CHECK(wx_hour_at(f, at(17, 0) / 60) == &f.hours[14]);
  CHECK(wx_hour_at(f, at(18, 0) / 60) == nullptr);
  CHECK(wx_hour_at(f, at(2, 0) / 60) == nullptr);
  CHECK_EQ(wx_local_minutes("2026-11-23T17:22"), at(17, 22));
  CHECK_EQ(wx_local_minutes("2026-11-23"), 0);
  CHECK_EQ(wx_local_minutes(nullptr), 0);

  // An older reply's shape, with no hours or suns, still makes the card, and
  // the page has no hours to show
  WxForecast old;
  std::string json = slurp("fixtures/wx_forecast_coppell.json");
  CHECK(parse_forecast(json, old));
  CHECK(old.valid);
  CHECK_EQ((int) old.n_hours, 0);
  CHECK_EQ((int) old.sunrise[0], (int) kWxNoSun);
  CHECK(wx_hour_at(old, old.hour0) == nullptr);

  // A missing or out-of-step hour stays empty; a null chance is unknown
  json = "{\"current\":{\"temperature_2m\":50,\"weather_code\":0,\"is_day\":1},\"daily\":{\"time\":[\"2026-11-23\","
         "\"2026-11-24\",\"2026-11-25\"],\"weather_code\":[0,3,61],\"temperature_2m_max\":[60,61,62],"
         "\"temperature_2m_min\":[40,41,42]},\"hourly\":{\"time\":[\"2026-11-23T10:00\",\"2026-11-23T11:00\","
         "\"2026-11-23T13:00\"],\"temperature_2m\":[50,null,52],\"weather_code\":[1,2,3],"
         "\"precipitation_probability\":[5,null,500],\"is_day\":[1,1,1]}}";
  WxForecast gaps;
  CHECK(parse_forecast(json, gaps));
  CHECK_EQ((int) gaps.n_hours, 3);
  CHECK_EQ((int) gaps.hours[0].pop, -1);
  CHECK(wx_hour_at(gaps, at(10, 0) / 60) != nullptr);
  CHECK(wx_hour_at(gaps, at(11, 0) / 60) == nullptr);  // no temperature
  CHECK(wx_hour_at(gaps, at(12, 0) / 60) == nullptr);  // the reply skipped 12
  CHECK_EQ((int) gaps.hours[2].code, 255);             // 1 PM sits where 12 should

  // Open-Meteo stamps a chance and a rain code with the end of the hour they
  // are for: 80% and rain in the 1 AM entry is rain from midnight to 1 AM
  json = "{\"current\":{\"temperature_2m\":50,\"weather_code\":3,\"is_day\":0},\"daily\":{\"time\":[\"2026-11-23\","
         "\"2026-11-24\",\"2026-11-25\"],\"weather_code\":[3,61,3],\"temperature_2m_max\":[60,61,62],"
         "\"temperature_2m_min\":[40,41,42]},\"hourly\":{\"time\":[\"2026-11-23T22:00\",\"2026-11-23T23:00\","
         "\"2026-11-24T00:00\",\"2026-11-24T01:00\",\"2026-11-24T02:00\",\"2026-11-24T03:00\"],"
         "\"temperature_2m\":[50,49,48,47,46,45],\"weather_code\":[2,3,3,61,0,1],"
         "\"precipitation_probability\":[0,5,10,80,20,0],\"is_day\":[0,0,0,0,0,0]}}";
  WxForecast wet;
  CHECK(parse_forecast(json, wet));
  const int pops[] = {5, 10, 80, 20, 0, -1};  // -1: 3 to 4 AM is in the entry after the last
  const int codes[] = {2, 3, 61, 0, 0, 1};    // a dry sky is the one at its own time
  for (int i = 0; i < 6; i++) {
    CHECK_EQ((int) wet.hours[i].pop, pops[i]);
    CHECK_EQ((int) wet.hours[i].code, codes[i]);
  }
  CHECK_EQ((int) wet.hours[2].t10, 480);  // the temperature is at its time
  char line[48];
  uint32_t line_rgb = 0;
  const int32_t ten_pm = at(22, 0) / 60;
  CHECK(wx_rain_text(line, sizeof(line), line_rgb, wet, ten_pm, true));
  CHECK_STR(line, "Rain after 12 AM");
  CHECK(wx_rain_text(line, sizeof(line), line_rgb, wet, ten_pm + 2, true));  // 12:10 AM
  CHECK_STR(line, "Rain now");
  CHECK(!wx_rain_text(line, sizeof(line), line_rgb, wet, ten_pm + 3, true));  // 1:10 AM, over

  // fuzz_feeds' find: a first hour in the year 8681, whose minutes since
  // 1970 overflowed an int32_t. A date no panel is at reads as none, so the
  // page has no hours, and the days and suns are kept
  WxForecast far;
  json = slurp("fixtures/wx_forecast_far_year.json");
  CHECK(parse_forecast(json, far));
  CHECK(far.valid);
  CHECK_EQ(far.hour0, 0);
  CHECK_EQ((int) far.n_hours, 0);
  CHECK_EQ(far.day0, f.day0);
  CHECK_EQ((int) far.sunrise[0], 7 * 60 + 5);
  CHECK_EQ(wx_days_from_date("9999-12-31"), 0);
  CHECK_EQ(wx_days_from_date("1969-12-31"), 0);
  CHECK_EQ(wx_local_minutes("6054-01-01T00:00"), 0);
  CHECK_EQ(wx_local_minutes("2999-12-31T23:59"), wx_days_from_civil(2999, 12, 31) * 1440 + 23 * 60 + 59);

  // After midnight the suns move on a day with the rest
  WxForecast rolled = f;
  CHECK(wx_roll_day(rolled, kDay + 1));
  CHECK_EQ((int) rolled.sunrise[0], 7 * 60 + 6);
  CHECK_EQ((int) rolled.sunrise[2], 7 * 60 + 8);
  CHECK_EQ((int) rolled.sunrise[3], (int) kWxNoSun);
  CHECK_EQ(rolled.hour0, f.hour0);  // hours are kept by the clock, not the day
}

// The panel's UTC offset in its POSIX TZ, as utc_offset_at gives the parse.
static int32_t tz_offset_at(int64_t epoch) {
  time_t t = (time_t) epoch;
  struct tm lt{};
  localtime_r(&t, &lt);
  return (int32_t) lt.tm_gmtoff;
}

// Local minutes since 1970 of a wall time.
static int32_t wall(int y, unsigned m, unsigned d, int hour, int minute) {
  return wx_days_from_civil(y, m, d) * 1440 + hour * 60 + minute;
}

// A 15-hour reply as Open-Meteo sends it: every label with the one offset in
// force when it answered, from 9 PM on the date given. Hour i's temperature
// is 50 + i degrees; entry wet_i carries rain at 80% (for the hour before it).
static std::string clock_change_reply(int offset_s, int y, unsigned m, unsigned d, int wet_i, const char *days,
                                      const char *sunrise, const char *sunset) {
  std::string times, temps, codes, pops;
  const int32_t first = wall(y, m, d, 21, 0);
  for (int i = 0; i < 15; i++) {
    const int32_t t = first + 60 * i;
    const int32_t day = t / 1440;
    char date[24];
    const int dd = (int) d + (day - first / 1440);  // neither change is near a month's end
    snprintf(date, sizeof(date), "\"%04d-%02u-%02dT%02d:00\"", y, m, dd, (int) (t % 1440) / 60);
    times += (i ? "," : "") + std::string(date);
    temps += (i ? "," : "") + std::to_string(50 + i);
    codes += std::string(i ? "," : "") + (i == wet_i ? "61" : "0");
    pops += std::string(i ? "," : "") + (i == wet_i ? "80" : "0");
  }
  return "{\"utc_offset_seconds\":" + std::to_string(offset_s) +
         ",\"current\":{\"temperature_2m\":50,\"weather_code\":0,\"is_day\":0},\"daily\":{\"time\":[" + days +
         "],\"weather_code\":[0,0,0,0],\"temperature_2m_max\":[60,61,62,63],\"temperature_2m_min\":[40,41,42,43],"
         "\"sunrise\":[" + sunrise + "],\"sunset\":[" + sunset + "]},\"hourly\":{\"time\":[" + times +
         "],\"temperature_2m\":[" + temps + "],\"weather_code\":[" + codes + "],\"precipitation_probability\":[" +
         pops + "],\"is_day\":[0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}}";
}

// A forecast read the evening before a daylight saving change labels the
// hours past it with the offset from before; the panel's clock doesn't.
// US Central, both 2027 changes and Open-Meteo's own reply across 11/1/2026.
static void test_clock_change() {
  const char *was = getenv("TZ");
  const std::string saved = was != nullptr ? was : "";
  setenv("TZ", "CST6CDT,M3.2.0,M11.1.0", 1);
  tzset();
  char line[48];
  uint32_t rgb = 0;

  // Spring, 3/14/2027: read at 9:15 PM CST, every label at -6. The entry
  // labeled 02:00 is 3 AM CDT, so 2 AM stays empty and every hour after it
  // moves on one; rain in the hour labeled 3:00 (stamped 04:00) is 4 AM's.
  std::string json = clock_change_reply(-21600, 2027, 3, 13, 7,
                                        "\"2027-03-13\",\"2027-03-14\",\"2027-03-15\",\"2027-03-16\"",
                                        "\"2027-03-13T06:47\",\"2027-03-14T06:46\",\"2027-03-15T06:44\","
                                        "\"2027-03-16T06:43\"",
                                        "\"2027-03-13T18:33\",\"2027-03-14T18:34\",\"2027-03-15T18:34\","
                                        "\"2027-03-16T18:35\"");
  WxForecast spring;
  CHECK(parse_forecast(json, spring, tz_offset_at));
  CHECK_EQ(spring.hour0, wall(2027, 3, 13, 21, 0) / 60);
  CHECK_EQ((int) spring.n_hours, 15);  // the entry labeled 11:00 (noon) is past the 15 kept
  CHECK_EQ((int) wx_hour_at(spring, wall(2027, 3, 14, 1, 0) / 60)->t10, 540);
  CHECK(wx_hour_at(spring, wall(2027, 3, 14, 2, 0) / 60) == nullptr);  // the clock skips it
  for (size_t k = 0; k < spring.n_hours; k++)
    CHECK_EQ(spring.hours[k].skipped, spring.hour0 + (int32_t) k == wall(2027, 3, 14, 2, 0) / 60);
  CHECK_EQ(wx_hour_on(spring, wall(2027, 3, 14, 1, 0) / 60, 1), wall(2027, 3, 14, 3, 0) / 60);
  CHECK_EQ((int) wx_hour_at(spring, wall(2027, 3, 14, 3, 0) / 60)->t10, 550);  // labeled 02:00
  CHECK_EQ((int) wx_hour_at(spring, wall(2027, 3, 14, 11, 0) / 60)->t10, 630);  // labeled 10:00
  CHECK_EQ((int) spring.sunrise[0], 6 * 60 + 47);   // before the change, as labeled
  CHECK_EQ((int) spring.sunrise[1], 7 * 60 + 46);   // labeled 06:46 CST
  const int32_t spring_nine = wall(2027, 3, 13, 21, 15) / 60;
  CHECK(wx_rain_text(line, sizeof(line), rgb, spring, spring_nine, true));
  CHECK_STR(line, "Rain after 4 AM");
  // The day ahead counts the hours that come: the sixth after 9:15 PM is
  // 4 AM, with the 4 AM entry's temperature (labeled 03:00), and no point
  // is left for the 2 AM the clock skips
  WxPageIn in = page_in(wall(2027, 3, 13, 21, 15), 256, 64);
  WxPageView v;
  CHECK(wx_day_fill(v, in, spring, spring_nine));
  CHECK_STR(v.mark[1].time, "1AM");
  CHECK_STR(v.mark[2].time, "4AM");
  CHECK_STR(v.mark[2].temp, "56\xC2\xB0");
  CHECK_EQ((int) v.day10[5], 550);  // 3 AM, labeled 02:00
  CHECK_EQ((int) v.day10[6], 560);
  for (int i = 1; i <= kWxDayHours; i++)
    CHECK(v.day10[i] != kWxNoFact);
  // So do the columns and the held line: 2, 4 and 6 hours after 10:10 PM
  // are 12, 3 and 5 AM, never a "2AM --" for the hour that doesn't come
  in = page_in(wall(2027, 3, 13, 22, 10), 256, 64);
  wx_page_compose(in, spring, v);
  CHECK_EQ((int) v.cols, (int) kWxCols);
  CHECK_STR(v.col[0].time, "12AM");
  CHECK_STR(v.col[0].temp, "53\xC2\xB0");
  CHECK_STR(v.col[1].time, "3AM");
  CHECK_STR(v.col[1].temp, "55\xC2\xB0");
  CHECK_STR(v.col[2].time, "5AM");
  CHECK_STR(v.col[2].temp, "57\xC2\xB0");
  CHECK_STR(v.col[5].time, "11AM");
  for (size_t i = 0; i < v.cols; i++)
    CHECK(v.col[i].on);
  WxFact fact = WxFact::HOURS;
  wx_fact_text(line, sizeof(line), rgb, fact, in, spring, 0);
  CHECK_STR(line, "12AM 53\xC2\xB0 3AM 55\xC2\xB0 5AM 57\xC2\xB0");
  // On a 128x64 the held hours take turns, all three of them
  in = page_in(wall(2027, 3, 13, 22, 10), 128, 64);
  wx_fact_text(line, sizeof(line), rgb, fact, in, spring, 1);
  CHECK_STR(line, "3 AM  55\xC2\xB0");
  wx_fact_text(line, sizeof(line), rgb, fact, in, spring, 2);
  CHECK_STR(line, "5 AM  57\xC2\xB0");
  // From 12:10 AM, the first column is 3 AM, and so is the day's first mark
  in = page_in(wall(2027, 3, 14, 0, 10), 256, 64);
  wx_page_compose(in, spring, v);
  CHECK_STR(v.col[0].time, "3AM");
  CHECK_STR(v.col[0].temp, "55\xC2\xB0");
  CHECK_STR(v.col[1].time, "5AM");
  CHECK(wx_day_fill(v, in, spring, wall(2027, 3, 14, 0, 10) / 60));
  CHECK_STR(v.mark[0].time, "3AM");
  CHECK_STR(v.mark[0].temp, "55\xC2\xB0");
  // From 3:10 AM CDT the clock is past it: 5, 7 and 9 AM
  in = page_in(wall(2027, 3, 14, 3, 10), 256, 64);
  wx_page_compose(in, spring, v);
  CHECK_STR(v.col[0].time, "5AM");
  CHECK_STR(v.col[0].temp, "57\xC2\xB0");
  // With no offset function the labels are kept, as a host build without a
  // clock has them
  WxForecast as_labeled;
  CHECK(parse_forecast(json, as_labeled));
  CHECK_EQ((int) wx_hour_at(as_labeled, wall(2027, 3, 14, 2, 0) / 60)->t10, 550);
  CHECK(wx_rain_text(line, sizeof(line), rgb, as_labeled, spring_nine, true));
  CHECK_STR(line, "Rain after 3 AM");

  // Fall, 11/7/2027: read at 9:15 PM CDT, every label at -5. 1 AM comes
  // twice: the first is kept, and the entry labeled 03:00 is 2 AM CST.
  json = clock_change_reply(-18000, 2027, 11, 6, 7, "\"2027-11-06\",\"2027-11-07\",\"2027-11-08\",\"2027-11-09\"",
                            "\"2027-11-06T07:49\",\"2027-11-07T07:50\",\"2027-11-08T07:51\",\"2027-11-09T07:52\"",
                            "\"2027-11-06T18:37\",\"2027-11-07T18:36\",\"2027-11-08T18:35\",\"2027-11-09T18:34\"");
  WxForecast fall;
  CHECK(parse_forecast(json, fall, tz_offset_at));
  CHECK_EQ(fall.hour0, wall(2027, 11, 6, 21, 0) / 60);
  CHECK_EQ((int) fall.n_hours, 14);
  CHECK_EQ((int) wx_hour_at(fall, wall(2027, 11, 7, 1, 0) / 60)->t10, 540);  // 1 AM CDT
  CHECK_EQ((int) wx_hour_at(fall, wall(2027, 11, 7, 2, 0) / 60)->t10, 560);  // labeled 03:00
  CHECK_EQ((int) wx_hour_at(fall, wall(2027, 11, 7, 10, 0) / 60)->t10, 640);  // labeled 11:00
  CHECK(wx_hour_at(fall, wall(2027, 11, 7, 11, 0) / 60) == nullptr);
  for (size_t k = 0; k < fall.n_hours; k++)
    CHECK(!fall.hours[k].skipped);  // nothing is skipped in the fall
  CHECK_EQ((int) fall.sunrise[0], 7 * 60 + 49);
  CHECK_EQ((int) fall.sunrise[1], 6 * 60 + 50);  // labeled 07:50 CDT
  CHECK_EQ((int) fall.sunrise[2], 6 * 60 + 51);  // labeled 07:51
  CHECK_EQ((int) fall.sunset[1], 17 * 60 + 36);  // labeled 18:36
  const int32_t fall_nine = wall(2027, 11, 6, 21, 15) / 60;
  CHECK(wx_rain_text(line, sizeof(line), rgb, fall, fall_nine, true));
  CHECK_STR(line, "Rain after 2 AM");
  in = page_in(wall(2027, 11, 6, 21, 15), 256, 64);
  CHECK(wx_day_fill(v, in, fall, fall_nine));
  CHECK_STR(v.mark[2].time, "3AM");
  CHECK_EQ((int) v.day10[6], 570);  // 3 AM CST, labeled 04:00
  // After 4 AM the sun line names tomorrow's sunrise by the clock
  CHECK(wx_sun_text(line, sizeof(line), fall, wall(2027, 11, 7, 4, 0), true));
  CHECK_STR(line, "Sunrise 6:50 AM");

  // Open-Meteo's own reply across 11/1/2026, asked on 12/15 (CST): every
  // label at -6, so the hours before the change are an hour behind the
  // clock. Its labels 00:00 and 01:00 are both 1 AM; 21:00 on 10/31 is 10 PM.
  json = slurp("fixtures/wx_forecast_fall_back.json");
  WxForecast real;
  CHECK(parse_forecast(json, real, tz_offset_at));
  CHECK_EQ(real.hour0, wall(2026, 10, 31, 22, 0) / 60);
  CHECK_EQ((int) real.n_hours, 14);
  CHECK_EQ((int) wx_hour_at(real, wall(2026, 10, 31, 22, 0) / 60)->t10, 687);
  CHECK_EQ((int) wx_hour_at(real, wall(2026, 11, 1, 1, 0) / 60)->t10, 663);  // labeled 00:00, CDT
  CHECK_EQ((int) wx_hour_at(real, wall(2026, 11, 1, 2, 0) / 60)->t10, 645);  // labeled 02:00, CST
  CHECK(wx_hour_at(real, wall(2026, 11, 1, 6, 0) / 60)->night);
  CHECK(!wx_hour_at(real, wall(2026, 11, 1, 7, 0) / 60)->night);  // after the 6:46 sunrise
  CHECK_EQ((int) real.sunrise[0], 7 * 60 + 45);  // labeled 06:45: the clock said 7:45 CDT
  CHECK_EQ((int) real.sunset[0], 18 * 60 + 37);
  CHECK_EQ((int) real.sunrise[1], 6 * 60 + 46);
  CHECK(wx_sun_text(line, sizeof(line), real, wall(2026, 10, 31, 7, 0), true));
  CHECK_STR(line, "Sunrise 7:45 AM");

  // A reply with no offset, or one no place has, keeps its labels
  WxForecast bare;
  const std::string no_off = json.substr(0, json.find("\"utc_offset_seconds\"")) +
                             json.substr(json.find(",", json.find("\"utc_offset_seconds\"")) + 1);
  CHECK(parse_forecast(no_off, bare, tz_offset_at));
  CHECK_EQ(bare.hour0, wall(2026, 10, 31, 21, 0) / 60);
  CHECK_EQ((int) bare.sunrise[0], 6 * 60 + 45);
  std::string far_off = json;
  far_off.replace(far_off.find("-21600"), 6, "-90000");
  CHECK(parse_forecast(far_off, bare, tz_offset_at));
  CHECK_EQ(bare.hour0, wall(2026, 10, 31, 21, 0) / 60);

  if (saved.empty())
    unsetenv("TZ");
  else
    setenv("TZ", saved.c_str(), 1);
  tzset();
}

static void test_text() {
  char b[32];
  wx_hour_text(b, sizeof(b), 0);
  CHECK_STR(b, "12AM");
  wx_hour_text(b, sizeof(b), 12);
  CHECK_STR(b, "12PM");
  wx_hour_text(b, sizeof(b), 13);
  CHECK_STR(b, "1PM");
  wx_hour_text(b, sizeof(b), 27);
  CHECK_STR(b, "3AM");
  wx_clock_text(b, sizeof(b), 17 * 60 + 22, true);
  CHECK_STR(b, "5:22 PM");
  wx_clock_text(b, sizeof(b), 7 * 60 + 5, false);
  CHECK_STR(b, "7:05");

  GameSnapshot g;
  g.valid = true;
  g.state = GameState::IN;
  g.team_abbr = "DAL";
  g.opp_abbr = "PHI";
  g.team_score = 21;
  g.opp_score = 17;
  g.short_detail = "4:12 - 3rd";
  wx_live_text(b, sizeof(b), g, true);
  CHECK_STR(b, "DAL 21 PHI 17  4:12 - 3rd");
  CHECK(strlen(b) <= kWxRowWide);
  wx_live_text(b, sizeof(b), g, false);
  CHECK_STR(b, "DAL 21-17");
  // A status too long for the row leaves it out
  g.team_abbr = "MICH";
  g.opp_abbr = "UCLA";
  g.team_score = 101;
  g.opp_score = 99;
  g.short_detail = "8:22 - 2nd Half";
  wx_live_text(b, sizeof(b), g, true);
  CHECK_STR(b, "MICH 101 UCLA 99");
  g.short_detail = "Halftime";
  wx_live_text(b, sizeof(b), g, true);
  CHECK_STR(b, "MICH 101 UCLA 99 Halftime");  // one space, so it fits
  CHECK(strlen(b) <= kWxRowWide);
  g.short_detail = "Halftime!";
  wx_live_text(b, sizeof(b), g, true);
  CHECK_STR(b, "MICH 101 UCLA 99");
  g.short_detail = "Top 5th";
  wx_live_text(b, sizeof(b), g, false);
  CHECK_STR(b, "MICH 101-99");
}

// The line's words for the fact up `epoch` seconds in.
static std::string line_at(WxPageIn in, const WxForecast &f, int64_t epoch, WxFact *fact = nullptr,
                           uint32_t *rgb = nullptr) {
  WxPageView v;
  in.epoch = epoch;
  wx_page_compose(in, f, v);
  if (fact != nullptr)
    *fact = v.fact;
  if (rgb != nullptr)
    *rgb = v.line_rgb;
  return v.line;
}

// Every line in one round of the turns, in order.
static std::vector<std::string> round_of(const WxPageIn &in, const WxForecast &f) {
  std::vector<std::string> out;
  const WxLine l = wx_line_facts(in, f);
  const int turns = l.n * (in.n_live > 0 ? 2 : 1);
  for (int i = 0; i < turns; i++)
    out.push_back(line_at(in, f, i * kWxFactTurnS + 2));
  return out;
}

static bool has(const std::vector<std::string> &v, const std::string &s) {
  for (const auto &x : v)
    if (x == s)
      return true;
  return false;
}

static void test_page() {
  const WxForecast f = coppell();
  WxPageView v;

  // 3:20 AM, a clear night: the sky, the temperature (the page draws the
  // degree ring) and the words. This read is the card's older shape with no
  // feels like, wind or humidity, so feels like is left off and so are their
  // turns.
  wx_page_compose(page_in(at(3, 20)), f, v);
  CHECK(v.screen == WxPageScreen::SKY);
  CHECK_STR(v.temp, "43");
  CHECK_STR(v.feels, "");
  CHECK_STR(v.words, "Clear");
  CHECK_EQ((int) v.icon, (int) WxIcon::MOON);
  CHECK(v.night);
  CHECK_EQ((int) v.cols, 0);  // a 128x64 panel has the next hours on the line
  // The turns, 5 s each: the chance of rain (no wind in this read), the
  // high and low, the next hours, the sunrise; then round again
  WxPageIn in = page_in(at(3, 20));
  WxFact fact;
  CHECK_STR(line_at(in, f, 0, &fact), "Rain 0%");
  CHECK(fact == WxFact::RAIN_WIND);
  CHECK_STR(line_at(in, f, 4), "Rain 0%");
  CHECK_STR(line_at(in, f, 5, &fact), "Hi 56  Lo 40");
  CHECK(fact == WxFact::HILO);
  CHECK_STR(line_at(in, f, 10, &fact), "5 AM  42\xC2\xB0");
  CHECK(fact == WxFact::HOURS);
  uint32_t rgb = 0;
  CHECK_STR(line_at(in, f, 15, &fact, &rgb), "Sunrise 7:05 AM");
  CHECK(fact == WxFact::SUN);
  CHECK_EQ(rgb, kWxsLight);
  CHECK_STR(line_at(in, f, 20), "Rain 0%");
  CHECK_EQ((int) wx_line_facts(in, f).n, 4);
  // The next hours turn is one hour, a later one each time round: 2 hours
  // out, then 4, then 6, then 2 again
  CHECK_STR(line_at(in, f, 30), "7 AM  41\xC2\xB0");
  CHECK_STR(line_at(in, f, 50, &fact), "9 AM  45\xC2\xB0");
  CHECK(fact == WxFact::HOURS);
  CHECK_STR(line_at(in, f, 70), "5 AM  42\xC2\xB0");

  // A 64x64 panel: shorter words, one next hour
  WxPageIn small = page_in(at(3, 20), 64, 64);
  CHECK_STR(line_at(small, f, 0), "Rain 0%");
  CHECK_STR(line_at(small, f, 5), "Hi 56 Lo 40");
  CHECK_STR(line_at(small, f, 10), "5 AM 42\xC2\xB0");
  CHECK_STR(line_at(small, f, 30), "7 AM 41\xC2\xB0");
  CHECK_STR(line_at(small, f, 50), "9 AM 45\xC2\xB0");
  CHECK_STR(line_at(small, f, 15), "Sunrise 7:05");

  // The bigger screens: six columns, 12 hours, and no next hours turn
  for (const auto &wh : {std::make_pair(256, 64), std::make_pair(128, 128)}) {
    WxPageIn big = page_in(at(3, 20), wh.first, wh.second);
    wx_page_compose(big, f, v);
    CHECK_EQ((int) v.cols, (int) kWxCols);
    CHECK_STR(v.col[0].time, "5AM");
    CHECK_STR(v.col[0].temp, "42\xC2\xB0");
    CHECK_STR(v.col[2].pop, "0%");
    CHECK_STR(v.col[3].time, "11AM");
    CHECK_STR(v.col[5].time, "3PM");
    CHECK_STR(v.col[5].temp, "56\xC2\xB0");
    CHECK(v.col[5].on);
    const auto r = round_of(big, f);
    CHECK_EQ(r.size(), (size_t) 3);
    CHECK(has(r, "Rain 0%") && has(r, "Hi 56  Lo 40") && has(r, "Sunrise 7:05 AM"));
  }
  // Noon on a strip: 6 PM is past what the read has, and the later columns
  // keep their hours with "--"
  wx_page_compose(page_in(at(12, 0), 256, 64), f, v);
  CHECK_STR(v.col[0].time, "2PM");
  CHECK(v.col[1].on);
  CHECK(!v.col[2].on);
  CHECK_STR(v.col[2].temp, "--");
  CHECK_STR(v.col[2].pop, "");
  CHECK_STR(v.col[5].time, "12AM");

  // The sunset after noon, tomorrow's sunrise after it
  in = page_in(at(12, 0));
  CHECK(has(round_of(in, f), "Sunset 5:22 PM"));
  in = page_in(at(18, 30));
  CHECK(has(round_of(in, f), "Sunrise 7:06 AM"));
  // From 9 PM the high and low are tomorrow's, until midnight; the hours
  // are past the read, so no next hours, and nothing to say of rain
  in = page_in(at(21, 0));
  auto r = round_of(in, f);
  CHECK_EQ(r.size(), (size_t) 2);
  CHECK(has(r, "Tomorrow 48 / 36") && has(r, "Sunrise 7:06 AM"));
  CHECK(has(round_of(page_in(at(23, 59), 64, 64), f), "Tmrw 48/36"));
  CHECK(has(round_of(page_in(at(24, 30)), f), "Hi 56  Lo 40"));  // past midnight, before the read moves on

  // Celsius
  in = page_in(at(3, 20));
  in.fahrenheit = false;
  wx_page_compose(in, f, v);
  CHECK_STR(v.temp, "6");
  CHECK_STR(line_at(in, f, 5), "Hi 13  Lo 4");
}

// The read the page makes now: feels like, the wind and the humidity.
static void test_sky_facts() {
  WxForecast f;
  std::string json = slurp("fixtures/wx_forecast_sky_coppell.json");
  CHECK(parse_forecast(json, f));
  CHECK(f.valid);
  CHECK_EQ((int) f.feel10, 429);
  CHECK_EQ((int) f.humidity, 44);
  CHECK_EQ((int) f.wind10, 105);  // 10.5 km/h
  const int32_t now = wx_days_from_civil(2026, 12, 9) * 1440 + 19 * 60 + 30;

  WxPageView v;
  WxPageIn in = page_in(now);
  wx_page_compose(in, f, v);
  CHECK_STR(v.temp, "50");
  CHECK_STR(v.feels, "Feels like 43\xC2\xB0");
  CHECK_STR(v.words, "Clear");  // clear now, mostly clear for the day
  CHECK_EQ((int) v.icon, (int) WxIcon::MOON);
  // All five, in the order picked
  const std::vector<std::string> want = {"Rain 0%  Wind 7 mph", "Hi 62  Lo 43", "9 PM  47\xC2\xB0",
                                         "Humidity 44%",
                                         "Sunrise 7:20 AM"};
  CHECK(round_of(in, f) == want);
  // Celsius: the wind in km/h
  in.fahrenheit = false;
  wx_page_compose(in, f, v);
  CHECK_STR(v.temp, "10");
  CHECK_STR(v.feels, "Feels like 6\xC2\xB0");
  CHECK_STR(line_at(in, f, 0), "Rain 0%  Wind 11 km/h");
  // 64x64: rain and wind a turn each, and humidity's 12 letters fit
  WxPageIn small = page_in(now, 64, 64);
  wx_page_compose(small, f, v);
  CHECK_STR(v.feels, "Feels 43\xC2\xB0");
  const std::vector<std::string> want64 = {"Rain 0%", "Wind 7 mph", "Hi 62 Lo 43", "9 PM 47\xC2\xB0", "Humidity 44%",
                                           "Sunrise 7:20"};
  CHECK(round_of(small, f) == want64);
  for (const auto &s : want64)
    CHECK(wx_letters(s.c_str()) <= 12);
  small.fahrenheit = false;
  CHECK(has(round_of(small, f), "Wind 11 km/h"));
  // The wind's unit, and a gale that would run long on 64 wide
  CHECK_EQ(wx_wind(161, true), 10);  // 16.1 km/h is 10 mph
  CHECK_EQ(wx_wind(161, false), 16);
  char b[24];
  wx_wind_text(b, sizeof(b), 1609, false, 12);
  CHECK_STR(b, "Wind 161km/h");
  wx_wind_text(b, sizeof(b), 1609, true, 12);
  CHECK_STR(b, "Wind 100 mph");
  WxForecast damp = f;
  damp.humidity = 100;
  CHECK(has(round_of(page_in(now, 64, 64), damp), "Humid 100%"));
  CHECK(has(round_of(page_in(now), damp), "Humidity 100%"));

  // A reply with only some of the facts: each missing one's turn is skipped
  WxForecast part = f;
  part.humidity = kWxNoFact;
  part.wind10 = kWxNoFact;
  CHECK(round_of(page_in(now), part) ==
        std::vector<std::string>({"Rain 0%", "Hi 62  Lo 43", "9 PM  47\xC2\xB0", "Sunrise 7:20 AM"}));
  part.feel10 = kWxNoFact;
  wx_page_compose(page_in(now), part, v);
  CHECK_STR(v.feels, "");
  // Out of range values aren't kept
  json = "{\"current\":{\"temperature_2m\":50,\"weather_code\":0,\"is_day\":1,\"apparent_temperature\":\"hot\","
         "\"relative_humidity_2m\":140,\"wind_speed_10m\":-3},\"daily\":{\"time\":[\"2026-11-23\",\"2026-11-24\","
         "\"2026-11-25\"],\"weather_code\":[0,3,61],\"temperature_2m_max\":[60,61,62],\"temperature_2m_min\":[40,41,42]}}";
  WxForecast odd;
  CHECK(parse_forecast(json, odd));
  CHECK_EQ((int) odd.feel10, (int) kWxNoFact);
  CHECK_EQ((int) odd.humidity, (int) kWxNoFact);
  CHECK_EQ((int) odd.wind10, (int) kWxNoFact);
}

// A likely hour whose code is only clouds: snow at freezing or under, rain
// above it. A wet code keeps its own word at any temperature.
static void test_snow_when_freezing() {
  WxForecast s;
  std::string json = slurp("fixtures/wx_forecast_hourly_storms.json");
  CHECK(parse_forecast(json, s));
  const int32_t now = at(12, 10);
  const auto line = [&](uint8_t code, int16_t t10, uint32_t &rgb, bool wide = true) {
    WxForecast f = s;
    for (size_t i = 0; i < f.n_hours; i++) {
      const bool on = f.hour0 + (int32_t) i >= wx_now_hour(now) + 5;
      f.hours[i].code = code;
      f.hours[i].t10 = t10;
      f.hours[i].pop = on ? 60 : 0;
    }
    char out[48] = "";
    CHECK(wx_rain_text(out, sizeof(out), rgb, f, wx_now_hour(now), wide));
    return std::string(out);
  };
  uint32_t rgb = 0;
  for (uint8_t code : {0, 2, 3, 45, 48}) {
    CHECK_STR(line(code, 190, rgb), "Snow after 5 PM");
    CHECK_EQ(rgb, kWxRgbSnow);
    CHECK_STR(line(code, 500, rgb), "Rain after 5 PM");
    CHECK_EQ(rgb, kWxRgbRain);
  }
  CHECK_STR(line(3, 190, rgb, false), "Snow 5 PM");
  CHECK_STR(line(3, 320, rgb), "Snow after 5 PM");
  CHECK_STR(line(3, 321, rgb), "Rain after 5 PM");
  for (uint8_t code : {56, 57, 61, 66, 67, 80}) {
    CHECK_STR(line(code, 190, rgb), "Rain after 5 PM");
    CHECK_EQ(rgb, kWxRgbRain);
  }
  CHECK_STR(line(95, 190, rgb), "Storms after 5 PM");
  CHECK_STR(line(73, 500, rgb), "Snow after 5 PM");
}

// Rain on the way and a live game are turns too, never holding the line.
static void test_rain_and_live() {
  WxForecast s;
  std::string json = slurp("fixtures/wx_forecast_hourly_storms.json");
  CHECK(parse_forecast(json, s));
  // Storms in the 4 and 5 PM entries, so from 3 to 5 PM: inside the next 12
  // hours from 5 AM on, not at 3:20, when the 30% shower from 10 to 11 AM is
  // the chance of rain
  WxPageIn in = page_in(at(3, 20));
  CHECK_STR(line_at(in, s, 0), "Rain 30%");
  in = page_in(at(5, 0));
  uint32_t rgb = 0;
  WxFact fact;
  CHECK_STR(line_at(in, s, 0, &fact, &rgb), "Storms after 3 PM");
  CHECK(fact == WxFact::RAIN);
  CHECK_EQ(rgb, kWxRgbStorm);
  // ... and the high and low and the next hours still come up
  auto r = round_of(in, s);
  CHECK_EQ(r.size(), (size_t) 4);
  CHECK(has(r, "Hi 56  Lo 40") && has(r, "7 AM  41\xC2\xB0") &&
        has(r, "Sunrise 7:05 AM"));
  CHECK(has(round_of(page_in(at(10, 15), 64, 64), s), "Storms 3 PM"));
  CHECK(has(round_of(page_in(at(16, 40)), s), "Storms now"));
  // With the wind in the read, rain on the way gives the wind a turn of its
  // own, as a 64x64 panel does
  WxForecast windy = s;
  windy.wind10 = 322;
  r = round_of(page_in(at(5, 0)), windy);
  CHECK(r.front() == "Storms after 3 PM");
  CHECK(has(r, "Wind 20 mph"));

  // A 60% chance of rain all day (the bench's forecast): the line still
  // takes turns
  WxForecast wet = s;
  for (size_t i = 0; i < wet.n_hours; i++) {
    wet.hours[i].pop = 60;
    wet.hours[i].code = 61;
  }
  r = round_of(page_in(at(5, 0)), wet);
  CHECK(r.front() == "Rain now");
  CHECK(has(r, "Hi 56  Lo 40") && has(r, "7 AM  41\xC2\xB0"));

  // A live game of the owner's comes up every other turn; two take those
  // turns in turn
  GameSnapshot a, b;
  a.valid = b.valid = true;
  a.state = b.state = GameState::IN;
  a.team_abbr = "DAL";
  a.opp_abbr = "PHI";
  a.team_score = 21;
  a.opp_score = 17;
  a.short_detail = "4:12 - 3rd";
  b.team_abbr = "TEX";
  b.opp_abbr = "OU";
  b.team_score = 3;
  b.opp_score = 0;
  b.short_detail = "Top 2nd";
  WxPageIn live = page_in(at(5, 0));
  live.n_live = 1;
  live.live[0] = &a;
  r = round_of(live, s);
  CHECK_EQ(r.size(), (size_t) 8);
  CHECK_STR(r[0], "Storms after 3 PM");
  CHECK_STR(r[1], "DAL 21 PHI 17  4:12 - 3rd");
  CHECK_STR(r[2], "Hi 56  Lo 40");
  CHECK_STR(r[3], "DAL 21 PHI 17  4:12 - 3rd");
  CHECK_STR(r[4], "7 AM  41\xC2\xB0");
  CHECK_STR(r[6], "Sunrise 7:05 AM");
  CHECK_STR(line_at(live, s, 5, &fact, &rgb), "DAL 21 PHI 17  4:12 - 3rd");
  CHECK(fact == WxFact::LIVE);
  CHECK_EQ(rgb, kWxRgbLive);
  live.n_live = 2;
  live.live[1] = &b;
  CHECK_STR(line_at(live, s, 5), "DAL 21 PHI 17  4:12 - 3rd");
  CHECK_STR(line_at(live, s, 15), "TEX 3 OU 0  Top 2nd");
  CHECK_STR(line_at(live, s, 25), "DAL 21 PHI 17  4:12 - 3rd");
  CHECK_STR(line_at(live, s, 10), "Hi 56  Lo 40");
  WxPageIn live64 = live;
  live64.w = live64.h = 64;
  CHECK_STR(line_at(live64, s, 5), "DAL 21-17");

  // The messages, a live game under them
  WxPageView v;
  WxPageIn m = page_in(at(5, 0));
  m.town = false;
  wx_page_compose(m, s, v);
  CHECK(v.screen == WxPageScreen::MESSAGE);
  CHECK_STR(v.title, "Weather");
  CHECK_STR(v.sub, "Set your town on the device page");
  CHECK_STR(v.line, "");
  // With the device page's address: where to go, by name
  m.addr = "gameday-74de74.local";
  wx_page_compose(m, s, v);
  CHECK_STR(v.sub, "Pick your town at gameday-74de74.local");
  // One too long for the line says the old words
  m.addr = "a-very-long-panel-name-indeed.local";
  wx_page_compose(m, s, v);
  CHECK_STR(v.sub, "Set your town on the device page");
  m.addr = nullptr;
  m.town = true;
  m.not_found = true;
  wx_page_compose(m, s, v);
  CHECK_STR(v.sub, "Town not found");
  m.not_found = false;
  m.fresh = false;
  wx_page_compose(m, s, v);
  CHECK_STR(v.sub, "Getting the forecast");
  m.trouble = Trouble::OFFLINE;
  wx_page_compose(m, s, v);
  CHECK_STR(v.sub, "Can't get online");
  m.trouble = Trouble::WEATHER;
  m.n_live = 1;
  m.live[0] = &a;
  wx_page_compose(m, s, v);
  CHECK_STR(v.sub, "Waiting on the forecast");
  CHECK_STR(v.line, "DAL 21 PHI 17  4:12 - 3rd");
  // Nothing is drawn for a message: the page's labels have it
  static uint16_t px[128 * 64];
  F1Frame fr;
  fr.px = px;
  WxsTexts t;
  t.n = 5;
  wx_page_draw(fr, v, 0, t);
  CHECK_EQ((int) t.n, 0);

  // A read with no hours (the card's older shape): the high and low and
  // the sunrise or sunset, the columns empty
  WxForecast old;
  json = slurp("fixtures/wx_forecast_coppell.json");
  CHECK(parse_forecast(json, old));
  WxPageIn o = page_in(old.day0 * 1440 + 9 * 60, 256, 64);
  wx_page_compose(o, old, v);
  CHECK(v.screen == WxPageScreen::SKY);
  CHECK(!v.col[0].on);
  CHECK_STR(v.col[0].temp, "--");
  r = round_of(o, old);
  CHECK_EQ(r.size(), (size_t) 1);
  CHECK_STR(r[0], "Hi 82  Lo 67");
}

// The line held on one fact: the same words whatever the time of the turn, a
// live game or rain on the way, at every size.
static void test_held() {
  WxForecast f;
  std::string json = slurp("fixtures/wx_forecast_sky_coppell.json");
  CHECK(parse_forecast(json, f));
  const int32_t now = wx_days_from_civil(2026, 12, 9) * 1440 + 19 * 60 + 30;
  GameSnapshot g;
  g.valid = true;
  g.state = GameState::IN;
  g.team_abbr = "DAL";
  g.opp_abbr = "PHI";
  g.team_score = 21;
  g.opp_score = 17;
  auto held = [&](const WxForecast &fc, int32_t at_min, WxHold hold, int w, int h, bool fahr = true) {
    WxPageIn in = page_in(at_min, w, h);
    in.fahrenheit = fahr;
    in.hold = hold;
    uint32_t rgb = 0;
    WxFact fact = WxFact::HILO;
    const std::string s = line_at(in, fc, 0, &fact, &rgb);
    CHECK(wx_letters(s.c_str()) <= (fact == WxFact::HILO ? wx_hilo_max(w) : wx_line_max(w)));
    CHECK_EQ(rgb, kWxsLight);
    // Two minutes of turns, with and without a live game. Held on the next
    // hours of a 64x64 or 128x64, the hours take turns: 2, 4 and 6 hours out
    const bool hours = fact == WxFact::HOURS && !wx_page_big(w, h);
    for (uint8_t live = 0; live < 2; live++) {
      in.n_live = live;
      in.live[0] = &g;
      for (int64_t e = 0; e < 120; e += kWxFactTurnS)
        CHECK_STR(line_at(in, fc, e), hours ? line_at(in, fc, e % (3 * kWxFactTurnS)) : s);
    }
    if (hours) {
      CHECK(line_at(in, fc, kWxFactTurnS) != s);
      CHECK(line_at(in, fc, 2 * kWxFactTurnS) != line_at(in, fc, kWxFactTurnS));
    }
    return s;
  };
  struct Want {
    WxHold hold;
    const char *wide, *small;
  };
  // The next hours on a 256x64 or 128x128, beside their columns: all three
  CHECK_STR(held(f, now, WxHold::HOURS, 256, 64), "9PM 47\xC2\xB0 11PM 45\xC2\xB0 1AM 46\xC2\xB0");
  CHECK_STR(held(f, now, WxHold::HOURS, 128, 128), "9PM 47\xC2\xB0 11PM 45\xC2\xB0 1AM 46\xC2\xB0");
  const Want want[] = {
      {WxHold::HILO, "Hi 62  Lo 43", "Hi 62 Lo 43"},
      {WxHold::RAIN_WIND, "Rain 0%  Wind 7 mph", "0% 7 mph"},
      {WxHold::HOURS, "9 PM  47\xC2\xB0", "9 PM 47\xC2\xB0"},
      {WxHold::HUMIDITY, "Humidity 44%", "Humidity 44%"},
      {WxHold::SUN, "Sunrise 7:20 AM", "Sunrise 7:20"},
  };
  CHECK_EQ(sizeof(want) / sizeof(want[0]), (size_t) kWxHolds - 1);
  for (const Want &x : want) {
    CHECK_STR(held(f, now, x.hold, 128, 64), x.wide);
    // The bigger screens too
    if (x.hold != WxHold::HOURS) {
      CHECK_STR(held(f, now, x.hold, 256, 64), x.wide);
      CHECK_STR(held(f, now, x.hold, 128, 128), x.wide);
    }
    CHECK_STR(held(f, now, x.hold, 64, 64), x.small);
  }
  // After 9 PM the high and low are tomorrow's, as in its turn
  CHECK_STR(held(coppell(), at(21, 0), WxHold::HILO, 128, 64), "Tomorrow 48 / 36");

  // Storms on the way (60% from 3 PM) don't take the held line: it stays the
  // chance and the wind, and fits 64 wide at its longest
  WxForecast s;
  json = slurp("fixtures/wx_forecast_hourly_storms.json");
  CHECK(parse_forecast(json, s));
  s.wind10 = 322;
  CHECK_STR(held(s, at(5, 0), WxHold::RAIN_WIND, 128, 64), "Rain 60%  Wind 20 mph");
  CHECK_STR(held(s, at(5, 0), WxHold::RAIN_WIND, 64, 64), "60% 20 mph");
  CHECK_STR(held(s, at(5, 0), WxHold::RAIN_WIND, 64, 64, false), "60% 32 km/h");
  CHECK_STR(held(s, at(5, 0), WxHold::HILO, 64, 64), "Hi 56 Lo 40");
  WxForecast gale = s;
  gale.hours[0].pop = 100;
  gale.wind10 = 1609;
  CHECK_STR(held(gale, at(3, 20), WxHold::RAIN_WIND, 64, 64), "100% 100 mph");
  CHECK_STR(held(gale, at(3, 20), WxHold::RAIN_WIND, 64, 64, false), "100% 161km/h");
  // Only one of the two in the read: its own words
  WxForecast part = s;
  part.wind10 = kWxNoFact;
  CHECK_STR(held(part, at(5, 0), WxHold::RAIN_WIND, 64, 64), "Rain 60%");
  part = s;
  part.n_hours = 0;
  CHECK_STR(held(part, at(5, 0), WxHold::RAIN_WIND, 64, 64), "Wind 20 mph");

  // A sunrise from 10:00 on, as in Anchorage in December (10:15 AM, sunset
  // 3:41 PM): "Sunrise 10:15" is 13 letters, so 64 wide says "Rise 10:15".
  // The wider screens and a sunrise before 10 keep "Sunrise".
  WxForecast north = f;
  for (size_t i = 0; i < kWxSunDays; i++) {
    north.sunrise[i] = 10 * 60 + 15;
    north.sunset[i] = 15 * 60 + 41;
  }
  CHECK_STR(held(north, now, WxHold::SUN, 64, 64), "Rise 10:15");
  CHECK_STR(held(north, now, WxHold::SUN, 128, 64), "Sunrise 10:15 AM");
  CHECK_STR(held(north, now, WxHold::SUN, 256, 64), "Sunrise 10:15 AM");
  CHECK_STR(held(north, now, WxHold::SUN, 128, 128), "Sunrise 10:15 AM");
  // The fuzz input that found it: a sunrise at 12:06 PM
  for (size_t i = 0; i < kWxSunDays; i++)
    north.sunrise[i] = 12 * 60 + 6;
  CHECK_STR(held(north, now, WxHold::SUN, 64, 64), "Rise 12:06");
  CHECK_STR(held(north, now, WxHold::SUN, 128, 64), "Sunrise 12:06 PM");
  for (size_t i = 0; i < kWxSunDays; i++)
    north.sunrise[i] = 9 * 60 + 59;
  CHECK_STR(held(north, now, WxHold::SUN, 64, 64), "Sunrise 9:59");
  // In the turns too
  north.sunrise[1] = north.sunrise[2] = 10 * 60 + 15;
  const std::vector<std::string> turns = round_of(page_in(now, 64, 64), north);
  CHECK(has(turns, "Rise 10:15") && !has(turns, "Sunrise 10:15"));
  // A sunset from 10:00 on is 12 letters and keeps its word
  WxForecast late = f;
  for (size_t i = 0; i < kWxSunDays; i++) {
    late.sunrise[i] = 6 * 60;
    late.sunset[i] = 22 * 60 + 15;
  }
  CHECK_STR(held(late, now, WxHold::SUN, 64, 64), "Sunset 10:15");
  CHECK_STR(held(late, now, WxHold::SUN, 128, 64), "Sunset 10:15 PM");

  // A fact the read hasn't: the high and low, never bare ground
  WxForecast bare = f;
  bare.humidity = bare.wind10 = kWxNoFact;
  bare.n_hours = 0;
  for (size_t i = 0; i < kWxSunDays; i++)
    bare.sunrise[i] = bare.sunset[i] = kWxNoSun;
  for (const Want &x : want)
    CHECK_STR(held(bare, now, x.hold, 128, 64), "Hi 62  Lo 43");

  // Under a message a held line stays empty through a live game
  WxPageIn m = page_in(now);
  m.fresh = false;
  m.n_live = 1;
  m.live[0] = &g;
  CHECK_STR(line_at(m, f, 0), "DAL 21 PHI 17");
  m.hold = WxHold::HUMIDITY;
  CHECK_STR(line_at(m, f, 0), "");

  // The saved number: 0, a panel from before the setting, and one this
  // firmware doesn't know take turns
  CHECK(wx_hold_from_stored(0) == WxHold::TURNS);
  CHECK(wx_hold_from_stored(1) == WxHold::HILO);
  CHECK(wx_hold_from_stored(5) == WxHold::SUN);
  CHECK(wx_hold_from_stored(6) == WxHold::TURNS);
  CHECK(wx_hold_from_stored(255) == WxHold::TURNS);
}

// The columns a Spleen 5x8 line has ink in, from the font the panel draws
// with: the first and the last, counted from the line's left edge.
static void ink_cols(const std::string &s, int &first, int &last) {
  static std::vector<std::vector<int>> rows;
  if (rows.empty()) {
    rows.resize(128);
    std::ifstream bdf("../firmware/fonts/spleen-5x8.bdf");
    std::string line;
    int code = -1;
    bool bits = false;
    while (std::getline(bdf, line)) {
      if (line.rfind("ENCODING ", 0) == 0)
        code = atoi(line.c_str() + 9);
      else if (line.rfind("BITMAP", 0) == 0)
        bits = true;
      else if (line.rfind("ENDCHAR", 0) == 0)
        bits = false;
      else if (bits && code >= 0 && code < 128)
        rows[code].push_back((int) strtol(line.c_str(), nullptr, 16));
    }
  }
  first = 1000;
  last = -1;
  for (size_t i = 0; i < s.size(); i++)
    for (int row : rows[(unsigned char) s[i] & 127])
      for (int c = 0; c < 5; c++)
        if ((row & (0x80 >> c)) != 0) {
          first = std::min(first, (int) i * 5 + c);
          last = std::max(last, (int) i * 5 + c);
        }
}

// Every high and low from -99 to 199 degrees, in F and C, is whole on every
// panel size, today's and tomorrow's.
static void test_hilo_fits() {
  // The words at the edges, on a 64 wide screen and wider
  struct Want {
    int hi, lo;
    const char *small, *small_tmrw, *wide, *wide_tmrw;
  };
  const Want want[] = {
      {82, 67, "Hi 82 Lo 67", "Tmrw 82/67", "Hi 82  Lo 67", "Tomorrow 82 / 67"},
      {-5, -12, "Hi -5 Lo -12", "Tmrw -5/-12", "Hi -5  Lo -12", "Tomorrow -5 / -12"},
      {-23, -29, "Hi -23 Lo -29", "Tmrw -23/-29", "Hi -23  Lo -29", "Tomorrow -23 / -29"},
      {105, 100, "Hi 105 Lo 100", "Tmrw 105/100", "Hi 105  Lo 100", "Tomorrow 105 / 100"},
      // What the fuzzer found, and the lowest the readers let through
      {48, -136, "Hi 48 Lo -136", "Tmrw 48/-136", "Hi 48  Lo -136", "Tomorrow 48 / -136"},
      {-136, -140, "Hi-136 Lo-140", "Tmrw-136/-140", "Hi -136  Lo -140", "Tomorrow -136 / -140"},
  };
  const int sizes[5][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
  WxForecast f = coppell();
  auto text = [&](int hi, int lo, bool fahr, bool tomorrow, int w, int h, char (&out)[56]) {
    // Tenths of a degree F, as the forecast has them; a degree C is 1.8 F
    const int hi10 = fahr ? hi * 10 : 320 + hi * 18, lo10 = fahr ? lo * 10 : 320 + lo * 18;
    WxDay &d = tomorrow ? f.next[0] : f.today;
    d.hi10 = hi10;
    d.lo10 = lo10;
    WxPageIn in = page_in(at(tomorrow ? 21 : 9, 0), w, h);
    in.fahrenheit = fahr;
    uint32_t rgb = 0;
    wx_fact_text(out, sizeof(out), rgb, WxFact::HILO, in, f);
  };
  char s[56];
  for (const Want &x : want)
    for (bool fahr : {true, false}) {
      text(x.hi, x.lo, fahr, false, 64, 64, s);
      CHECK_STR(s, x.small);
      text(x.hi, x.lo, fahr, true, 64, 64, s);
      CHECK_STR(s, x.small_tmrw);
      text(x.hi, x.lo, fahr, false, 128, 64, s);
      CHECK_STR(s, x.wide);
      text(x.hi, x.lo, fahr, true, 128, 64, s);
      CHECK_STR(s, x.wide_tmrw);
    }

  // Each pair's line, drawn: every bit of ink on the screen, both numbers in
  // full, and the spaces kept. One check a size, naming the first that fails.
  size_t walked = 0;
  for (const auto &wh : sizes) {
    std::string bad;
    for (int hi = -99; hi <= 199 && bad.empty(); hi++)
      for (int lo = -99; lo <= hi && bad.empty(); lo++)
        for (int k = 0; k < 4 && bad.empty(); k++) {
          const bool tomorrow = (k & 2) != 0;
          text(hi, lo, (k & 1) != 0, tomorrow, wh[0], wh[1], s);
          WxPageView v;
          v.fact = WxFact::HILO;
          snprintf(v.line, sizeof(v.line), "%s", s);
          F1Frame fr;
          fr.w = wh[0];
          fr.h = wh[1];
          WxsTexts out;
          wxs_line(out, fr, v);
          int a = 0, b = 0;
          if (tomorrow ? sscanf(s, wh[0] < 128 ? "Tmrw %d/%d" : "Tomorrow %d / %d", &a, &b) != 2
                       : sscanf(s, "Hi %d Lo %d", &a, &b) != 2)
            bad = s;
          int first, last;
          ink_cols(s, first, last);
          if (a != hi || b != lo || s[tomorrow ? (wh[0] < 128 ? 4 : 8) : 2] != ' ' || out.n != 1 ||
              out.t[0].font != WxsFont::F8 || last < 0 || out.t[0].x + first < 0 || out.t[0].x + last >= fr.w)
            bad = s;
          walked++;
        }
    CHECK_STR(bad, "");
  }
  // 299 highs, each with every low up to it, in F and C, today and tomorrow
  CHECK_EQ(walked, (size_t) 299 * 300 / 2 * 4 * 5);

  // Past what the readers let through, a line may run long but never past
  // its own bytes
  for (int t10 : {INT16_MIN, INT16_MAX, INT32_MIN / 1000, INT32_MAX / 1000})
    for (bool tomorrow : {false, true})
      for (int w : {64, 128}) {
        struct {
          char line[24];
          char after[8];
        } g;
        memset(&g, 'x', sizeof(g));
        f.today.hi10 = f.today.lo10 = f.next[0].hi10 = f.next[0].lo10 = t10;
        uint32_t rgb = 0;
        wx_fact_text(g.line, sizeof(g.line), rgb, WxFact::HILO, page_in(at(tomorrow ? 21 : 9, 0), w, 64), f);
        CHECK(memchr(g.line, '\0', sizeof(g.line)) != nullptr);
        CHECK(memcmp(g.after, "xxxxxxxx", 8) == 0);
      }

  // The forecast CI's fuzzer found: its second day is 47.9 and -136.2
  std::string json = slurp("fixtures/wx_forecast_bad_low.json");
  WxForecast odd;
  CHECK(parse_forecast(json, odd));
  WxPageIn in = page_in(at(21, 30), 64, 64);
  in.hold = WxHold::HILO;
  CHECK_STR(line_at(in, odd, 0), "Tmrw 48/-136");
}

// The texts' places on each screen: inside it, off the ground (but the line
// and the columns), clear of each other and of the storm's bolt, at the
// hottest and coldest temperatures in F and C.
static void test_layout() {
  static uint16_t px[256 * 128];
  const int sizes[4][2] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}};
  const WxForecast base = coppell();
  int drawn = 0;
  for (const auto &wh : sizes) {
    for (int t10 : {1199, -399, 999, 1150, 20}) {  // 120 F, -40 F (and C), 100 F, 46 C, -17 C
      for (bool fahr : {true, false}) {
        for (uint8_t code : {0, 2, 3, 45, 61, 71, 95}) {
          WxForecast f = base;
          f.t10 = t10;
          f.feel10 = (int16_t) (t10 - 80);
          f.code = code;
          f.humidity = 100;
          f.wind10 = 1609;
          WxPageIn in = page_in(at(3, 20), wh[0], wh[1]);
          in.fahrenheit = fahr;
          for (int64_t e = 0; e < 40; e += 5) {
            in.epoch = e;
            WxPageView v;
            wx_page_compose(in, f, v);
            F1Frame fr;
            fr.w = wh[0];
            fr.h = wh[1];
            fr.px = px;
            WxsTexts out;
            // The storm's bolt is up 3,000 to 3,400 ms into each 8 s beat
            const uint32_t ms = code == 95 ? 3100 : 0;
            wx_page_draw(fr, v, ms, out);
            drawn++;
            CHECK(out.n >= 4);
            const int floor = fr.h - wx_sky_ground_rows(fr);
            for (uint8_t i = 0; i < out.n; i++) {
              const WxsText &a = out.t[i];
              const int w = wxs_text_w(a.s, a.font), h = wxs_cell_h(a.font);
              // Inside the screen, a pixel of outline too
              const int pad = a.outlined ? 1 : 0;
              CHECK(a.x - pad >= 0 && a.x + w + pad <= fr.w);
              // The next hours turn's 6x12 hangs nothing below the line: its
              // ink ends 3 rows above the cell's bottom, on the screen
              const bool hours = !a.outlined && a.font == WxsFont::F12;
              if (hours)
                CHECK(strpbrk(a.s, "gjpqy,") == nullptr);
              CHECK(a.y + h - (hours ? 3 : 0) <= fr.h);
              // The weather now stays in the sky, the line on the ground
              if (a.outlined)
                CHECK(a.y + h <= floor + (a.font == WxsFont::F8 ? 1 : 0));
              // Spleen 5x8's top row is blank, so the line's letters are on
              // the ground from wx_sky_ground_top() down. The hours in 6x12
              // a row higher reach its lit edge, as a 5x8 "%" does.
              if (!a.outlined && a.y >= floor - 1)
                CHECK(a.y + 1 + (hours ? 1 : 0) >= wx_sky_ground_top(fr));
              for (uint8_t j = i + 1; j < out.n; j++) {
                const WxsText &b = out.t[j];
                const int bw = wxs_text_w(b.s, b.font), bh = wxs_cell_h(b.font);
                const bool overlap = a.x < b.x + bw && b.x < a.x + w && a.y < b.y + bh && b.y < a.y + h;
                // The 32 px font's cell is mostly empty under its digits, and
                // the feels like line starts in it on a 128x64 panel (the
                // mockup's places); the rest never meet
                const bool big = a.font == WxsFont::F32 || b.font == WxsFont::F32;
                if (!big)
                  CHECK(!overlap);
              }
              // No bolt pixel under a letter or its outline
              if (code == 95 && a.outlined) {
                const uint16_t bolt = f1_565(0xFFE246);
                bool hit = false;
                for (int y = a.y - 1; y <= a.y + h && y < fr.h; y++)
                  for (int x = a.x - 1; x <= a.x + w && x < fr.w; x++)
                    if (y >= 0 && x >= 0 && px[y * fr.w + x] == bolt)
                      hit = true;
                CHECK(!hit);
              }
            }
          }
        }
      }
    }
  }
  CHECK(drawn > 0);

  // The places themselves, at 62 and feels like 57 as the mockup has them
  WxForecast f = base;
  f.t10 = 620;
  f.feel10 = 570;
  f.code = 2;
  f.night = false;
  for (const auto &wh : sizes) {
    WxPageView v;
    wx_page_compose(page_in(at(9, 0), wh[0], wh[1]), f, v);
    F1Frame fr;
    fr.w = wh[0];
    fr.h = wh[1];
    fr.px = px;
    WxsTexts out;
    wx_page_draw(fr, v, 0, out);
    CHECK_STR(out.t[0].s, "62");
    CHECK(out.t[0].outlined && out.t[1].outlined && out.t[2].outlined);
    CHECK_EQ(out.t[0].edge, wx_sky_outline(WxIcon::PART, false));
    CHECK_EQ(out.t[1].rgb, kWxsFeel);
    if (wh[0] == 64) {
      CHECK(out.t[0].font == WxsFont::F24 && out.t[0].x == 2 && out.t[0].y == 0);
      CHECK_STR(out.t[1].s, "Feels 57\xC2\xB0");
      CHECK(out.t[1].x == 3 && out.t[1].y == 25);
      CHECK(out.t[2].y == 39);
      CHECK(out.n == 4 && out.t[3].y == 55);
    } else if (wh[1] == 128) {
      CHECK(out.t[0].x == 3 && out.t[0].y == 22);
      CHECK(out.t[2].font == WxsFont::F12 && out.t[2].y == 69);
      // 7 and 9 PM are past the read, and 5 PM, its last hour, has its chance
      // in the entry after it: no chance of rain under those three
      CHECK_EQ((int) out.n, 4 + 15);
      CHECK_EQ((int) out.t[3].y, 93);  // the first column's hour, on the ground
      CHECK_EQ((int) out.t[out.n - 1].y, 119);
    } else {
      CHECK(out.t[0].x == 3 && out.t[0].y == -2);
      CHECK_STR(out.t[1].s, "Feels like 57\xC2\xB0");
      CHECK(out.t[1].y == 28 && out.t[2].y == 42);
      CHECK_EQ((int) out.n, wh[0] == 256 ? 4 + 15 : 4);
      CHECK_EQ((int) out.t[out.n - 1].y, 55);
    }
    // The degree ring is white right after the digits
    const int rx = wh[0] == 64 ? 3 + 24 + 1 : 5 + 32 + 2;
    const int ry = wh[0] == 64 ? 3 : wh[1] == 128 ? 26 : 2;
    CHECK_EQ(px[ry * fr.w + rx], f1_565(kWxsWhite));
    CHECK_EQ(px[(ry + 1) * fr.w + rx], f1_565(wx_sky_outline(WxIcon::PART, false)));  // its middle
    // The temperature, Feels like and the words start their ink on one
    // edge: x 3 on 64x64, else x 5
    const int e = wh[0] == 64 ? 3 : 5;
    for (uint8_t i = 0; i < 3; i++)
      CHECK_EQ(out.t[i].x + wxs_lead(out.t[i].s, out.t[i].font), e);
  }

  // The edge holds for a minus, a 1 and an I, which start further in
  struct Lead {
    const char *s;
    WxsFont font;
    int lead;
  };
  const Lead leads[] = {{"62", WxsFont::F32, 2},     {"104", WxsFont::F32, 3}, {"-12", WxsFont::F32, 2},
                        {"7", WxsFont::F24, 1},      {"-4", WxsFont::F24, 2},  {"12", WxsFont::F24, 2},
                        {"Feels 1\xC2\xB0", WxsFont::F12, 0}, {"Icy rain", WxsFont::F8, 1},
                        {"Icy drizzle", WxsFont::F12, 1},       {"Snow", WxsFont::F8, 0}};
  for (const Lead &l : leads)
    CHECK_EQ(wxs_lead(l.s, l.font), l.lead);

  // The next hours turn on a 64x64 or 128x64: 6x12, centered, its ink on
  // the line's rows; the bigger screens keep the line in 5x8
  for (const auto &wh : sizes) {
    WxPageIn in = page_in(at(9, 0), wh[0], wh[1]);
    in.hold = WxHold::HOURS;
    WxPageView v;
    wx_page_compose(in, base, v);
    F1Frame fr;
    fr.w = wh[0];
    fr.h = wh[1];
    fr.px = px;
    WxsTexts out;
    wx_page_draw(fr, v, 0, out);
    const WxsText &line = out.t[out.n - 1];
    CHECK_STR(line.s, v.line);
    const bool big = wx_page_big(wh[0], wh[1]);
    CHECK(line.font == (big ? WxsFont::F8 : WxsFont::F12));
    CHECK_EQ((int) line.y, wh[1] - (big ? 9 : 10));
    CHECK_EQ(line.x + wxs_text_w(line.s, line.font) / 2, wh[0] / 2);
  }
  // Its widest, below zero and three digits, fit with room to spare
  for (int t10 : {-120, 1040}) {
    WxForecast f = base;
    for (size_t i = 0; i < f.n_hours; i++)
      f.hours[i].t10 = (int16_t) t10;
    for (int w : {64, 128}) {
      WxPageIn in = page_in(at(9, 0), w, 64);
      in.hold = WxHold::HOURS;
      WxPageView v;
      wx_page_compose(in, f, v);
      F1Frame fr;
      fr.w = w;
      fr.h = 64;
      fr.px = px;
      WxsTexts out;
      wx_page_draw(fr, v, 0, out);
      const WxsText &line = out.t[out.n - 1];
      CHECK_STR(line.s, t10 < 0 ? (w == 64 ? "11 AM -12\xC2\xB0" : "11 AM  -12\xC2\xB0")
                                : (w == 64 ? "11 AM 104\xC2\xB0" : "11 AM  104\xC2\xB0"));
      CHECK(line.font == WxsFont::F12);
      CHECK(line.x >= 2 && line.x + wxs_text_w(line.s, WxsFont::F12) <= w - 2);
    }
  }
}

// The look: the saved number, the turns, and the same words and line in
// both looks.
static void test_looks() {
  // Saved as the pick plus one: 0, a panel nobody picked a look on, and a
  // number this firmware doesn't know (a later look) get the sky
  CHECK_EQ((int) wx_look_from_stored(0), (int) kWxLookSky);
  CHECK_EQ((int) wx_look_from_stored(1), (int) kWxLookTurns);
  CHECK_EQ((int) wx_look_from_stored(2), 1);
  CHECK_EQ((int) wx_look_from_stored(3), 2);
  CHECK_EQ((int) wx_look_from_stored(4), 3);  // the day ahead
  CHECK_EQ((int) wx_look_from_stored(5), 4);  // the posters
  CHECK_EQ((int) wx_look_from_stored(6), (int) kWxLookSky);
  CHECK_EQ((int) wx_look_from_stored(255), (int) kWxLookSky);
  // Picked, whatever the turn; in turns, the sky, the big picture, the day
  // ahead, the posters, the sky
  for (uint8_t turn = 0; turn < 5; turn++) {
    CHECK(wx_look_now(1, turn) == WxLook::SKY);
    CHECK(wx_look_now(2, turn) == WxLook::BIG);
    CHECK(wx_look_now(3, turn) == WxLook::DAY);
    CHECK(wx_look_now(4, turn) == WxLook::POSTERS);
  }
  CHECK(wx_look_now(0, 0) == WxLook::SKY);
  CHECK(wx_look_now(0, 1) == WxLook::BIG);
  CHECK(wx_look_now(0, 2) == WxLook::DAY);
  CHECK(wx_look_now(0, 3) == WxLook::POSTERS);
  CHECK(wx_look_now(0, 4) == WxLook::SKY);

  WxForecast f = coppell();
  f.t10 = 620;
  f.feel10 = 570;
  f.code = 2;
  const int sizes[4][2] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}};
  for (const auto &wh : sizes) {
    for (uint8_t hold = 0; hold < kWxHolds; hold++) {
      for (int64_t e = 0; e < 30; e += 5) {
        WxPageIn in = page_in(at(9, 0), wh[0], wh[1]);
        in.hold = (WxHold) hold;
        in.epoch = e;
        WxPageView sky, big;
        wx_page_compose(in, f, sky);
        in.look = WxLook::BIG;
        wx_page_compose(in, f, big);
        CHECK(sky.look == WxLook::SKY && big.look == WxLook::BIG);
        // The bottom line, held or in turns, and the columns are the same
        CHECK_STR(big.line, sky.line);
        CHECK(big.fact == sky.fact);
        CHECK_EQ((int) big.cols, (int) sky.cols);
        CHECK_STR(big.temp, sky.temp);
        CHECK_STR(big.words, sky.words);
        // Feels like is short beside the big picture on 128x64 and 256x64
        if (wh[0] == 64 || wh[1] == 64)
          CHECK_STR(big.feels, "Feels 57\xC2\xB0");
        else
          CHECK_STR(big.feels, "Feels like 57\xC2\xB0");
      }
    }
  }
  // A message is a message in either look
  WxPageIn m = page_in(at(9, 0));
  m.fresh = false;
  m.look = WxLook::BIG;
  WxPageView v;
  wx_page_compose(m, f, v);
  CHECK(v.screen == WxPageScreen::MESSAGE);
  CHECK_STR(v.sub, "Getting the forecast");
}

// The rows of a text's cell with ink in them: Spleen's digits for the
// temperature, its letters, digits and the degree sign for the rest (read
// from the fonts' BDF files).
static void ink_rows(const WxsText &t, int &top, int &bottom) {
  switch (t.font) {
    case WxsFont::F32: top = 6, bottom = 25; break;
    case WxsFont::F24: top = 4, bottom = 18; break;
    case WxsFont::F16: top = 2, bottom = 11; break;
    case WxsFont::F12: top = 1, bottom = 11; break;
    default: top = 0, bottom = 7; break;
  }
}

// The big picture page: the texts where its sheets have them, inside the
// screen, clear of each other, and never on the picture, at the hottest and
// coldest temperatures in F and C.
static void test_big_layout() {
  static uint16_t px[256 * 128], pic[256 * 128];
  const int sizes[5][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
  const WxForecast base = coppell();
  int drawn = 0;
  for (const auto &wh : sizes) {
    for (int t10 : {1199, -399, 999, 1150, 20, 620}) {  // 120 F, -40, 100 F, 46 C, -17 C, 62 F
      for (bool fahr : {true, false}) {
        for (uint8_t code : {0, 1, 2, 3, 45, 56, 61, 71, 85, 95}) {  // 1, 56 and 85: the longest words
          for (bool night : {false, true}) {
            WxForecast f = base;
            f.t10 = t10;
            f.feel10 = (int16_t) (t10 - 80);
            f.code = code;
            f.night = night;
            WxPageIn in = page_in(at(3, 20), wh[0], wh[1]);
            in.fahrenheit = fahr;
            in.look = WxLook::BIG;
            WxPageView v;
            wx_page_compose(in, f, v);
            F1Frame fr;
            fr.w = wh[0];
            fr.h = wh[1];
            for (uint32_t ms : {0u, 3100u, 21000u}) {
              fr.px = pic;
              wx_big(fr, v.icon, v.night, ms);
              fr.px = px;
              WxsTexts out;
              wx_page_draw(fr, v, ms, out);
              drawn++;
              CHECK(out.n >= 4);
              for (uint8_t i = 0; i < out.n; i++) {
                const WxsText &a = out.t[i];
                CHECK(!a.outlined);
                const int w = wxs_text_w(a.s, a.font);
                int top, bottom;
                ink_rows(a, top, bottom);
                CHECK(a.x >= 0 && a.x + w <= fr.w);
                CHECK(a.y + top >= 0 && a.y + bottom < fr.h);
                // No picture under the letters
                bool hit = false;
                for (int y = a.y + top; y <= a.y + bottom; y++)
                  for (int x = a.x; x < a.x + w; x++)
                    if (y >= 0 && y < fr.h && x < fr.w && pic[y * fr.w + x] != 0)
                      hit = true;
                CHECK(!hit);
                if (hit)
                  printf("  on the picture: \"%s\" at %dx%d, code %d\n", a.s, wh[0], wh[1], code);
                for (uint8_t j = i + 1; j < out.n; j++) {
                  const WxsText &b = out.t[j];
                  int bt, bb;
                  ink_rows(b, bt, bb);
                  const int bw = wxs_text_w(b.s, b.font);
                  CHECK(!(a.x < b.x + bw && b.x < a.x + w && a.y + top <= b.y + bb && b.y + bt <= a.y + bottom));
                }
              }
              // The degree ring is drawn on black only
              bool ring_on_picture = false;
              for (int k = 0; k < fr.w * fr.h; k++)
                if (px[k] != pic[k] && pic[k] != 0) {
                  if (!ring_on_picture)
                    printf("  ring on the picture at %dx%d (%d, %d), %s, code %d, ms %u\n", wh[0], wh[1], k % fr.w,
                           k / fr.w, v.temp, code, ms);
                  ring_on_picture = true;
                }
              CHECK(!ring_on_picture);
            }
          }
        }
      }
    }
  }
  CHECK(drawn > 0);

  // The places, at 62 and feels like 57 as the sheets have them
  WxForecast f = base;
  f.t10 = 620;
  f.feel10 = 570;
  f.code = 2;
  for (const auto &wh : sizes) {
    WxPageIn in = page_in(at(9, 0), wh[0], wh[1]);
    in.look = WxLook::BIG;
    WxPageView v;
    wx_page_compose(in, f, v);
    F1Frame fr;
    fr.w = wh[0];
    fr.h = wh[1];
    fr.px = px;
    WxsTexts out;
    wx_page_draw(fr, v, 0, out);
    CHECK_STR(out.t[0].s, "62");
    CHECK_EQ((int) out.t[out.n - 1].y, wh[1] - 9);  // the line
    CHECK_STR(out.t[out.n - 1].s, v.line);
    if (wh[0] == 64) {
      CHECK(out.t[0].font == WxsFont::F24 && out.t[0].x == 36 && out.t[0].y == 5);
      CHECK_STR(out.t[1].s, "Feels 57\xC2\xB0");
      CHECK_EQ(out.t[1].x + wxs_text_w(out.t[1].s, WxsFont::F12) / 2, 32);
      CHECK(out.t[1].y == 33 && out.t[2].y == 45);
      CHECK_EQ((int) out.n, 4);
    } else if (wh[1] == 128) {
      CHECK(out.t[0].font == WxsFont::F32 && out.t[0].x == 12 && out.t[0].y == 46);
      CHECK_STR(out.t[1].s, "Feels");
      CHECK_STR(out.t[2].s, "like 57\xC2\xB0");
      CHECK(out.t[1].x == 62 && out.t[1].y == 52 && out.t[2].x == 62 && out.t[2].y == 64);
      CHECK_STR(out.t[3].s, "Some clouds");
      CHECK(out.t[3].font == WxsFont::F12 && out.t[3].y == 79);
      CHECK_EQ((int) out.t[4].y, 93);  // the first column's hour
      CHECK_EQ(out.t[4].x + wxs_text_w(out.t[4].s, WxsFont::F8) / 2, 1 + 10);
      CHECK_EQ((int) out.n, 5 + 15);
    } else {
      CHECK(out.t[0].font == WxsFont::F32 && out.t[0].x == 62 && out.t[0].y == -2);
      CHECK_STR(out.t[1].s, "Feels 57\xC2\xB0");
      CHECK(out.t[1].x == 62 && out.t[1].y == 28 && out.t[2].x == 62 && out.t[2].y == 42);
      if (wh[0] == 256) {
        CHECK_EQ((int) out.n, 4 + 15);
        CHECK_EQ((int) out.t[3].y, 15);
        CHECK_EQ(out.t[3].x + wxs_text_w(out.t[3].s, WxsFont::F8) / 2, 128 + 10);
      } else if (wh[0] == 192) {
        // Three modules in a row: three columns in the right 64
        CHECK_EQ((int) out.n, 4 + 9);
        CHECK_EQ((int) out.t[3].y, 15);
        CHECK_EQ(out.t[3].x + wxs_text_w(out.t[3].s, WxsFont::F8) / 2, 128 + 10);
        CHECK_EQ(out.t[9].x + wxs_text_w(out.t[9].s, WxsFont::F8) / 2, 128 + 42 + 10);
      } else {
        CHECK_EQ((int) out.n, 4);
      }
    }
  }
  // Three characters on 64x64 take 8x16 to fit beside the picture, the
  // degree ring right after them
  for (int t10 : {1040, 104}) {  // 104 F, then 10.4 F as -12 C
    WxForecast g = f;
    g.t10 = (int16_t) t10;
    WxPageIn in = page_in(at(9, 0), 64, 64);
    in.fahrenheit = t10 == 1040;
    in.look = WxLook::BIG;
    WxPageView v;
    wx_page_compose(in, g, v);
    CHECK_EQ(wx_letters(v.temp), (size_t) 3);
    F1Frame fr;
    fr.w = 64;
    fr.h = 64;
    fr.px = px;
    WxsTexts out;
    wx_page_draw(fr, v, 0, out);
    CHECK(out.t[0].font == WxsFont::F16 && out.t[0].x == 36 && out.t[0].y == 9);
    CHECK_EQ(px[11 * 64 + 37 + 24 + 1], f1_565(kWxsWhite));  // the ring's top
  }
}

// Three modules in a row, 192x64: the big picture has three hour columns in
// the 64 pixels right of its words and leaves the next hours off its line;
// the sky and the day ahead fill the width as they are and keep the line's
// next hours turn.
static void test_three_wide() {
  const WxForecast f = coppell();
  WxPageIn in = page_in(at(3, 20), 192, 64);
  WxPageView sky;
  wx_page_compose(in, f, sky);
  CHECK_EQ((int) sky.cols, 0);
  CHECK(has(round_of(in, f), "5 AM  42\xC2\xB0"));
  in.look = WxLook::BIG;
  WxPageView big;
  wx_page_compose(in, f, big);
  CHECK(big.look == WxLook::BIG);
  CHECK_EQ((int) big.cols, (int) kWxColsThreeWide);
  CHECK_STR(big.col[0].time, "5AM");
  CHECK_STR(big.col[0].temp, "42\xC2\xB0");
  CHECK_STR(big.col[2].time, "9AM");
  const auto r = round_of(in, f);
  CHECK_EQ(r.size(), (size_t) 3);
  CHECK(!has(r, "5 AM  42\xC2\xB0"));
  // The other shapes are as they were
  CHECK_EQ((int) wx_page_cols(128, 64, WxLook::BIG), 0);
  CHECK_EQ((int) wx_page_cols(64, 64, WxLook::BIG), 0);
  CHECK_EQ((int) wx_page_cols(256, 64, WxLook::SKY), (int) kWxCols);
  CHECK_EQ((int) wx_page_cols(128, 128, WxLook::DAY), (int) kWxCols);
  CHECK_EQ((int) wx_page_cols(192, 64, WxLook::DAY), 0);
}

static void test_showing_and_after() {
  CHECK(showing_now("Weather", false, false, false, true) == Showing::PICKED);
  CHECK(showing_now("Weather", false, false, false, false) == Showing::AUTO);
  CHECK(showing_now("Flights", false, false, false, true) == Showing::AUTO);  // Weather's pin is its own
  CHECK_EQ(after_parse("weather"), 6);
  CHECK_STR(after_word((uint8_t) After::WEATHER), "weather");
  CHECK_EQ((int) kAfterCount, 7);
  WakePrefs p = wake_defaults();
  p.after = 7;  // a later firmware's
  wake_sanitize(p);
  CHECK_EQ((int) p.after, (int) After::SCOREBOARD);
  p.after = (uint8_t) After::WEATHER;
  wake_sanitize(p);
  CHECK_EQ((int) p.after, (int) After::WEATHER);
  WakeState s;
  WakeInputs in;
  in.clock_valid = true;
  in.has_team = true;
  in.now = 1000000;
  CHECK(wake_weather(p, s, in));
  CHECK(!wake_flights(p, s, in));
  s.held = true;
  CHECK(!wake_weather(p, s, in));
  CHECK_STR(wake_word(false, false, false, false, false, true), "weather");
  CHECK_STR(wake_word(true, false, false, false, false, true), "asleep");

  // The picked page's reads of the owner's games
  const int64_t now = 1800000000;
  CHECK_EQ(weather_watch_every_ms(true, now, 0, 15), 60u * 1000u);
  CHECK_EQ(weather_watch_every_ms(false, now, 0, 15), 6u * 3600u * 1000u);
  CHECK_EQ(weather_watch_every_ms(false, now, now + 3 * 3600, 15), 3600u * 1000u);
  CHECK_EQ(weather_watch_every_ms(false, now, now + 10 * 60, 15), 60u * 1000u);
  // When that read is due, on millis(). No start known: every 6 hours.
  const uint32_t sec = 1000, hour = 3600 * sec, every = weather_watch_every_ms(false, now, 0, 15);
  // Just restarted, nothing read: at once.
  CHECK(weather_watch_due(8 * sec, 0, 0, false, every, false));
  // The first read failed at 10 s: the next try is a minute after the last one.
  CHECK(!weather_watch_due(67 * sec, 8 * sec, 10 * sec, true, every, false));
  CHECK(weather_watch_due(68 * sec, 8 * sec, 10 * sec, true, every, false));
  // A start later today: the same minute, not an hour.
  CHECK(weather_watch_due(68 * sec, 8 * sec, 10 * sec, true, weather_watch_every_ms(false, now, now + 3 * 3600, 15), false));
  // A good read waits the 6 hours, from when it came in.
  CHECK(!weather_watch_due(68 * sec, 8 * sec, 10 * sec, false, every, false));
  CHECK(!weather_watch_due(6 * hour + 9 * sec, 8 * sec, 10 * sec, false, every, false));
  CHECK(weather_watch_due(6 * hour + 10 * sec, 8 * sec, 10 * sec, false, every, false));
  // With another favorite's game still to be read: a minute after the last read.
  CHECK(!weather_watch_due(67 * sec, 8 * sec, 10 * sec, false, every, true));
  CHECK(weather_watch_due(68 * sec, 8 * sec, 10 * sec, false, every, true));
  // Across millis()'s wrap.
  CHECK(!weather_watch_due(30 * sec, 0u - 10 * sec, 0u - 8 * sec, true, every, false));
  CHECK(weather_watch_due(50 * sec, 0u - 10 * sec, 0u - 8 * sec, true, every, false));
}

// Reads to Open-Meteo over `hours` of Favorite teams turning `games` cards, 20
// seconds each, every game in a town of its own.
static int kick_reads(int games, int hours) {
  static WxKicks kicks;
  kicks = WxKicks{};
  int reads = 0;
  for (int t = 1; t <= hours * 3600; t++) {
    const int g = (t / 20) % games;
    const std::string event = std::to_string(401800000 + g), place = "Town " + std::to_string(g);
    const int64_t kickoff = 1797000000 + g * 3600;
    const uint32_t now = (uint32_t) t * 1000u;
    switch (kicks.due(event, kickoff, place, now, 0)) {
      case 3:
        kicks.put_venue(place, true, 30.0f + g, -90.0f, false);
        reads++;
        break;
      case 4:
        kicks.put_slot(event, kickoff, place, WxHour{true, 700, 0, false}, now);
        reads++;
        break;
      default:
        break;
    }
  }
  return reads;
}

// weather.md: each game's forecast is read at most once every three hours.
static void test_kick_reads() {
  // A lookup and an hour for each game, however many favorites there are.
  for (int games : {1, 4, 5, 6, 16}) {
    const int n = kick_reads(games, 1);
    printf("%d outdoor favorites, an hour of turns: %d reads\n", games, n);
    CHECK_EQ(n, 2 * games);
  }
  // Seven hours: the lookup once, the hour three times.
  CHECK_EQ(kick_reads(6, 7), 6 * 4);
  // A place Open-Meteo doesn't know isn't asked for again.
  WxKicks k;
  k.put_venue("Nowhere", false, 0, 0, false);
  CHECK_EQ((int) k.due("1", 100, "Nowhere", 5000, 0), 0);
  // A game moved to another hour or place reads again; the old read stays its own.
  k.put_venue("Town", true, 1, 2, false);
  k.put_slot("1", 100, "Town", WxHour{true, 700, 0, false}, 5000);
  CHECK_EQ((int) k.due("1", 100, "Town", 6000, 0), 0);
  CHECK_EQ((int) k.due("1", 200, "Town", 6000, 0), 4);
  CHECK_EQ((int) k.due("1", 100, "City", 6000, 0), 3);
}

// A forecast at 10:20 AM on kDay with the hours from 10 AM in whole degrees
// F (kMissing for an hour the read left out): the mockup's day by default.
static constexpr int kMissing = -999;
static WxForecast day_of(std::vector<int> hours = {62, 65, 68, 71, 73, 74, 74, 72, 67, 62, 58, 55, 53}) {
  WxForecast f;
  f.valid = true;
  f.t10 = hours[0] * 10;
  f.feel10 = 570;
  f.code = 2;
  f.hour0 = at(10, 0) / 60;
  f.n_hours = (uint8_t) hours.size();
  for (size_t i = 0; i < hours.size(); i++) {
    f.hours[i].code = hours[i] == kMissing ? 255 : 2;
    f.hours[i].t10 = (int16_t) (hours[i] * 10);
  }
  return f;
}

static WxPageView day_view(const WxForecast &f, int w, int h, bool fahr = true) {
  WxPageIn in = page_in(at(10, 20), w, h);
  in.look = WxLook::DAY;
  in.fahrenheit = fahr;
  WxPageView v;
  wx_page_compose(in, f, v);
  return v;
}

// The day ahead: the hours it takes, its labels, where the line goes and
// its colors, missing hours, and the texts clear of the line, the picture
// and each other at every size.
static void test_day() {
  // The mockup's colors by degrees F, and halfway between two of them
  CHECK_EQ(wx_day_heat(-400), 0x5A3CDCu);
  CHECK_EQ(wx_day_heat(320), 0x286EFFu);
  CHECK_EQ(wx_day_heat(650), 0xF5CD28u);
  CHECK_EQ(wx_day_heat(1300), 0xBE0046u);
  CHECK_EQ(wx_day_heat(600), wxs_mix(0x32CD5A, 0xF5CD28, 0.5f));

  // Now and the 12 hours after it; marks every 4 hours, every 2 on 256 wide
  const WxForecast f = day_of();
  WxPageView v = day_view(f, 128, 64);
  CHECK(v.screen == WxPageScreen::SKY && v.look == WxLook::DAY);
  CHECK_EQ((int) v.day10[0], 620);
  CHECK_EQ((int) v.day10[4], 730);
  CHECK_EQ((int) v.day10[12], 530);
  CHECK_STR(v.feels, "Feels like 57\xC2\xB0");
  CHECK_STR(v.line, "");  // no line of facts
  CHECK_EQ((int) v.cols, 0);
  CHECK_EQ((int) v.marks, 2);
  CHECK_STR(v.mark[0].time, "2PM");
  CHECK_STR(v.mark[0].temp, "73\xC2\xB0");
  CHECK_STR(v.mark[1].time, "6PM");
  CHECK_STR(v.mark[1].temp, "67\xC2\xB0");
  v = day_view(f, 256, 64);
  CHECK_EQ((int) v.marks, 5);
  CHECK_STR(v.mark[0].time, "12PM");
  CHECK_STR(v.mark[0].temp, "68\xC2\xB0");
  CHECK_STR(v.mark[4].time, "8PM");
  CHECK_STR(v.mark[4].temp, "58\xC2\xB0");
  v = day_view(f, 64, 64);
  CHECK_STR(v.feels, "Feels 57\xC2\xB0");
  CHECK_EQ((int) v.marks, 2);
  CHECK_STR(v.mark[0].temp, "");  // no room on 64 wide
  v = day_view(f, 128, 128);
  CHECK_STR(v.feels, "Feels 57\xC2\xB0");
  // In C: 73 F is 23 C, 32 F is 0
  WxForecast c = day_of({62, 65, 68, 71, 73, 74, 74, 72, 32, 62, 58, 55, 53});
  v = day_view(c, 128, 64, false);
  CHECK_STR(v.mark[0].temp, "23\xC2\xB0");
  CHECK_STR(v.mark[1].temp, "0\xC2\xB0");

  // The line: the warmest hour (74 at 3 and 4 PM) at row 30, the coldest
  // (53 at 10 PM, the last column) at row 46, in their colors
  static uint16_t px[256 * 128], pic[256 * 128];
  F1Frame fr;
  fr.w = 128;
  fr.h = 64;
  fr.px = px;
  WxsTexts out;
  v = day_view(f, 128, 64);
  wx_page_draw(fr, v, 0, out);
  const int x5 = 5 * 127 / 12;
  CHECK_EQ(px[30 * 128 + x5], f1_565(wx_day_heat(740)));
  CHECK_EQ(px[29 * 128 + x5], 0);
  CHECK_EQ(px[46 * 128 + 127], f1_565(wx_day_heat(530)));
  CHECK_EQ(px[45 * 128 + 127], 0);
  // Now's white mark, the fill under the line to row 54 and black under it
  CHECK_EQ(px[40 * 128 + 1], f1_565(0xFFFFFF));  // 62: 46 - 9/21 of 16 rows is 39.1
  CHECK(px[54 * 128 + x5] != 0);
  CHECK_EQ(px[55 * 128 + x5], 0);
  // The texts: 62, its feels like and words beside it, the hours on row
  // 56, their temperatures over the line
  CHECK_STR(out.t[0].s, "62");
  CHECK(out.t[0].font == WxsFont::F16 && out.t[0].x == 1 && out.t[0].y == 0);
  CHECK(out.t[1].x == 26 && out.t[1].y == 1 && out.t[2].x == 26 && out.t[2].y == 10);
  CHECK_STR(out.t[2].s, "Some clouds");
  CHECK_STR(out.t[3].s, "2PM");
  CHECK_EQ((int) out.t[3].y, 56);
  CHECK_EQ(out.t[3].x + wxs_text_w("2PM", WxsFont::F8) / 2, 4 * 127 / 12);
  CHECK_STR(out.t[4].s, "73\xC2\xB0");
  CHECK_EQ((int) out.n, 7);
  // The dot runs along the line: halfway at half its time
  F1Frame g = fr;
  g.px = pic;
  WxsTexts o2;
  wx_page_draw(g, v, kWxdRunMs / 2, o2);
  int t10 = 0, y = 0;
  const WxdLine l = wx_day_line(fr, v.day10);
  CHECK(wx_day_at(l, 64, t10, y));
  CHECK_EQ(pic[(y - 1) * 128 + 64], f1_565(0xFFFFFF));
  CHECK(px[(y - 1) * 128 + 64] != f1_565(0xFFFFFF));

  // A day that hardly changes stays near the middle: 70 and 71 span 10
  // degrees, so 70 is at 46 - 4.5/10 of 16 rows
  v = day_view(day_of({70, 70, 70, 71, 71, 71, 70, 70, 70, 70, 70, 70, 70}), 128, 64);
  wx_page_draw(fr, v, 0, out);
  CHECK_EQ(px[39 * 128 + 127], f1_565(wx_day_heat(700)));

  // Missing hours: bridged between two, the line ending at the last; a
  // mark under no line is left out, one over a gap has no temperature
  const WxForecast gap = day_of({55, kMissing, kMissing, 57, 59, kMissing, 61, 60, kMissing, kMissing, kMissing,
                                 kMissing, kMissing});
  v = day_view(gap, 256, 64);
  CHECK_EQ((int) v.day10[1], (int) kWxNoFact);
  CHECK_EQ((int) v.marks, 3);  // 12, 2 and 4 PM; 6 PM is past 5 PM's end
  CHECK_STR(v.mark[0].temp, "");
  CHECK_STR(v.mark[1].temp, "59\xC2\xB0");
  fr.w = 256;
  wx_page_draw(fr, v, 0, out);
  const WxdLine lg = wx_day_line(fr, v.day10);
  CHECK(wx_day_at(lg, 7 * 255 / 12, t10, y));
  CHECK_EQ(t10, 600);
  CHECK(!wx_day_at(lg, 7 * 255 / 12 + 1, t10, y));
  CHECK(wx_day_at(lg, 21, t10, y) && t10 > 550 && t10 < 570);  // half an hour in, between 55 and 57
  for (int x = 7 * 255 / 12 + 1; x < 256; x++)
    for (int yy = 21; yy < 55; yy++)
      CHECK_EQ(px[yy * 256 + x] == 0 || x >= wx_day_box(fr).x - kWxbSpill, true);
  // None after now: the sky look, with its line of facts
  WxForecast none = gap;
  none.n_hours = 0;
  none.hour0 = 0;
  v = day_view(none, 128, 64);
  CHECK(v.screen == WxPageScreen::SKY && v.look == WxLook::SKY);
  CHECK(v.line[0] != '\0');
  // Hours from 3 hours before now: the 13 read reach 9 hours ahead, and the
  // line stops there
  WxForecast old = f;
  old.hour0 -= 3;
  v = day_view(old, 128, 64);
  CHECK(v.look == WxLook::DAY);
  CHECK_EQ((int) v.day10[9], 530);
  CHECK_EQ((int) v.day10[10], (int) kWxNoFact);

  // Every size, hot and cold, F and C, every weather: the texts inside the
  // screen, clear of each other, and on black (no line, fill or picture
  // under their letters)
  const int sizes[4][2] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}};
  int drawn = 0;
  for (const auto &wh : sizes)
    for (int now : {120, -40, 104, 62, 0})
      for (bool fahr : {true, false})
        for (uint8_t code : {0, 1, 2, 3, 45, 56, 61, 71, 85, 95})
          for (bool night : {false, true}) {
            std::vector<int> hours;
            for (int i = 0; i < 13; i++)
              hours.push_back(now + (i % 5 == 3 ? kMissing - now : (i * 7) % 11 - 5));
            hours[0] = now;
            WxForecast g2 = day_of(hours);
            g2.code = code;
            g2.night = night;
            g2.feel10 = (int16_t) (now * 10 - 80);
            WxPageView dv = day_view(g2, wh[0], wh[1], fahr);
            CHECK(dv.look == WxLook::DAY);
            F1Frame d;
            d.w = wh[0];
            d.h = wh[1];
            d.px = px;
            for (uint32_t ms : {0u, 3100u, 6500u}) {
              WxsTexts o;
              wx_page_draw(d, dv, ms, o);
              drawn++;
              CHECK(o.n >= 3);
              for (uint8_t i = 0; i < o.n; i++) {
                const WxsText &a = o.t[i];
                const int w = wxs_text_w(a.s, a.font);
                int top, bottom;
                ink_rows(a, top, bottom);
                CHECK(a.x >= 0 && a.x + w <= d.w);
                CHECK(a.y + top >= 0 && a.y + bottom < d.h);
                bool hit = false;
                for (int yy = a.y + top; yy <= a.y + bottom; yy++)
                  for (int x = a.x; x < a.x + w; x++)
                    if (yy >= 0 && yy < d.h && x >= 0 && x < d.w && px[yy * d.w + x] != 0)
                      hit = true;
                CHECK(!hit);
                if (hit)
                  printf("  on the drawing: \"%s\" at %dx%d, %d, code %d, ms %u\n", a.s, wh[0], wh[1], now, code, ms);
                for (uint8_t j = i + 1; j < o.n; j++) {
                  const WxsText &b = o.t[j];
                  int bt, bb;
                  ink_rows(b, bt, bb);
                  const int bw = wxs_text_w(b.s, b.font);
                  CHECK(!(a.x < b.x + bw && b.x < a.x + w && a.y + top <= b.y + bb && b.y + bt <= a.y + bottom));
                }
              }
            }
          }
  CHECK(drawn > 0);
}

int main() {
  test_kick_reads();
  test_parse_hours();
  test_clock_change();
  test_text();
  test_page();
  test_sky_facts();
  test_snow_when_freezing();
  test_rain_and_live();
  test_held();
  test_hilo_fits();
  test_layout();
  test_looks();
  test_big_layout();
  test_three_wide();
  test_day();
  test_showing_and_after();
  printf("test_weather_page: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
