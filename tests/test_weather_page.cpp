// Host tests for the Weather page: the forecast's hours and suns
// (weather.h), what the page says (weather_page.h), and its place under
// Showing and After the game (showing.h, wake.h). Build with `make` in tests/.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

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

static WxPageIn page_in(int32_t now_min, bool wide = true) {
  WxPageIn in;
  in.town = true;
  in.fresh = true;
  in.fahrenheit = true;
  in.wide = wide;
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

static void test_page() {
  const WxForecast f = coppell();
  WxPageView v;

  // 3:20 AM on two panels: now on the left, 5, 7 and 9 AM on the right
  wx_page_compose(page_in(at(3, 20)), f, v);
  CHECK(v.screen == WxPageScreen::BOTH);
  CHECK_STR(v.temp, "43\xC2\xB0");
  CHECK_STR(v.words, "Clear");
  CHECK_EQ((int) v.icon, (int) WxIcon::MOON);
  CHECK_STR(v.hilo, "Hi 56 Lo 40");
  CHECK_STR(v.col[0].time, "5AM");
  CHECK_STR(v.col[1].time, "7AM");
  CHECK_STR(v.col[2].time, "9AM");
  CHECK(v.col[0].on && v.col[1].on && v.col[2].on);
  CHECK_STR(v.col[0].temp, "42\xC2\xB0");
  CHECK_EQ((int) v.col[0].icon, (int) WxIcon::MOON);  // clear, before sunrise
  CHECK_EQ((int) v.col[1].icon, (int) WxIcon::PART);
  CHECK_EQ((int) v.col[2].icon, (int) WxIcon::CLOUD);
  CHECK_STR(v.col[2].pop, "0%");
  // A bigger screen draws six columns, 12 hours: 11 AM (48.6 F, overcast),
  // 1 PM (53.9 F, clear) and 3 PM (55.8 F, clear) in the recorded forecast
  CHECK_STR(v.col[3].time, "11AM");
  CHECK_STR(v.col[4].time, "1PM");
  CHECK_STR(v.col[5].time, "3PM");
  CHECK(v.col[3].on && v.col[4].on && v.col[5].on);
  CHECK_STR(v.col[3].temp, "49\xC2\xB0");
  CHECK_EQ((int) v.col[3].icon, (int) WxIcon::CLOUD);
  CHECK_STR(v.col[4].temp, "54\xC2\xB0");
  CHECK_EQ((int) v.col[4].icon, (int) WxIcon::SUN);
  CHECK_STR(v.col[5].temp, "56\xC2\xB0");
  CHECK_STR(v.col[5].pop, "0%");
  // Dry: the next sunrise
  CHECK_STR(v.bottom, "Sunrise 7:05 AM");
  CHECK_EQ(v.bottom_rgb, kWxRgbSun);

  // One panel: the same without the AM, now and the next hours in turns
  WxPageIn narrow = page_in(at(3, 20), false);
  wx_page_compose(narrow, f, v);
  CHECK(v.screen == WxPageScreen::NOW);
  CHECK_STR(v.bottom, "Sunrise 7:05");
  CHECK(strlen(v.bottom) <= kWxRowNarrow);
  narrow.epoch = kWxPageTurnS;
  wx_page_compose(narrow, f, v);
  CHECK(v.screen == WxPageScreen::NEXT);
  narrow.epoch = 2 * kWxPageTurnS + 3;
  wx_page_compose(narrow, f, v);
  CHECK(v.screen == WxPageScreen::NOW);

  // Noon: the sunset; 6 PM is past what the read has
  wx_page_compose(page_in(at(12, 0)), f, v);
  CHECK_STR(v.col[0].time, "2PM");
  CHECK_STR(v.col[2].time, "6PM");
  CHECK(v.col[1].on);
  CHECK(!v.col[2].on);
  // The later columns keep their hours and stay empty
  CHECK_STR(v.col[3].time, "8PM");
  CHECK_STR(v.col[5].time, "12AM");
  CHECK(!v.col[3].on && !v.col[5].on);
  CHECK_STR(v.col[5].temp, "");
  CHECK_STR(v.bottom, "Sunset 5:22 PM");

  // After the sunset, tomorrow's sunrise
  wx_page_compose(page_in(at(18, 30)), f, v);
  CHECK_STR(v.bottom, "Sunrise 7:06 AM");
  // Late in the evening, tomorrow's high and low
  wx_page_compose(page_in(at(21, 0)), f, v);
  CHECK_STR(v.bottom, "Tomorrow 48 / 36");
  CHECK_EQ(v.bottom_rgb, kWxRgbTomorrow);
  wx_page_compose(page_in(at(23, 59), false), f, v);
  CHECK_STR(v.bottom, "Tmrw 48/36");
  // Past midnight before the forecast moves on, the sunrise again
  wx_page_compose(page_in(at(24, 30)), f, v);
  CHECK_STR(v.bottom, "Sunrise 7:06 AM");

  // Celsius
  WxPageIn c = page_in(at(3, 20));
  c.fahrenheit = false;
  wx_page_compose(c, f, v);
  CHECK_STR(v.temp, "6\xC2\xB0");
  CHECK_STR(v.hilo, "Hi 13 Lo 4");

  // Storms in the 4 and 5 PM entries, so from 3 to 5 PM: inside the next 12
  // hours from 4 AM on, not at 3:20
  WxForecast s;
  std::string json = slurp("fixtures/wx_forecast_hourly_storms.json");
  CHECK(parse_forecast(json, s));
  wx_page_compose(page_in(at(3, 20)), s, v);
  CHECK_STR(v.bottom, "Sunrise 7:05 AM");
  wx_page_compose(page_in(at(4, 0)), s, v);
  CHECK_STR(v.bottom, "Storms after 3 PM");
  CHECK_EQ(v.bottom_rgb, kWxRgbStorm);
  wx_page_compose(page_in(at(10, 15), false), s, v);
  CHECK_STR(v.bottom, "Storms 3 PM");
  CHECK(strlen(v.bottom) <= kWxRowNarrow);
  wx_page_compose(page_in(at(15, 10)), s, v);
  CHECK_STR(v.bottom, "Storms now");
  wx_page_compose(page_in(at(16, 40)), s, v);
  CHECK_STR(v.bottom, "Storms now");
  wx_page_compose(page_in(at(17, 10)), s, v);
  CHECK_STR(v.bottom, "Sunset 5:22 PM");
  // A 30% shower from 10 to 11 AM isn't enough for the row, but its column
  // says so
  wx_page_compose(page_in(at(8, 0)), s, v);
  CHECK_STR(v.col[0].time, "10AM");
  CHECK_STR(v.col[0].pop, "30%");
  CHECK_EQ((int) v.col[0].icon, (int) WxIcon::RAIN);
  wx_page_compose(page_in(at(9, 0)), s, v);
  CHECK_STR(v.col[0].time, "11AM");
  CHECK_STR(v.col[0].pop, "0%");
  CHECK_EQ((int) v.col[0].icon, (int) WxIcon::PART);

  // A live game of the owner's comes first, still; two take turns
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
  wx_page_compose(live, s, v);
  CHECK_STR(v.bottom, "DAL 21 PHI 17  4:12 - 3rd");
  CHECK_EQ(v.bottom_rgb, kWxRgbLive);
  live.n_live = 2;
  live.live[1] = &b;
  live.epoch = kWxLiveTurnS;
  wx_page_compose(live, s, v);
  CHECK_STR(v.bottom, "TEX 3 OU 0  Top 2nd");
  live.epoch = 2 * kWxLiveTurnS + 4;
  wx_page_compose(live, s, v);
  CHECK_STR(v.bottom, "DAL 21 PHI 17  4:12 - 3rd");

  // Messages, the live game still under them
  WxPageIn m = page_in(at(5, 0));
  m.town = false;
  wx_page_compose(m, f, v);
  CHECK(v.screen == WxPageScreen::MESSAGE);
  CHECK_STR(v.title, "Weather");
  CHECK_STR(v.sub, "Set your town on the device page");
  CHECK_STR(v.bottom, "");
  m.town = true;
  m.not_found = true;
  wx_page_compose(m, f, v);
  CHECK_STR(v.sub, "Town not found");
  m.not_found = false;
  m.fresh = false;
  wx_page_compose(m, f, v);
  CHECK_STR(v.sub, "Getting the forecast");
  m.failing = true;
  m.n_live = 1;
  m.live[0] = &a;
  wx_page_compose(m, f, v);
  CHECK_STR(v.sub, "Can't reach the weather");
  CHECK_STR(v.bottom, "DAL 21 PHI 17  4:12 - 3rd");
  // A read with no hours (the card's older shape): columns empty, the
  // bottom row tomorrow's
  WxForecast old;
  json = slurp("fixtures/wx_forecast_coppell.json");
  CHECK(parse_forecast(json, old));
  wx_page_compose(page_in(old.day0 * 1440 + 9 * 60), old, v);
  CHECK(v.screen == WxPageScreen::BOTH);
  CHECK(!v.col[0].on);
  CHECK_STR(v.col[0].temp, "");
  CHECK_STR(v.bottom, "Tomorrow 73 / 66");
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
  CHECK(weather_watch_due(8 * sec, 0, 0, false, every));
  // The first read failed at 10 s: the next try is a minute after the last one.
  CHECK(!weather_watch_due(67 * sec, 8 * sec, 10 * sec, true, every));
  CHECK(weather_watch_due(68 * sec, 8 * sec, 10 * sec, true, every));
  // A start later today: the same minute, not an hour.
  CHECK(weather_watch_due(68 * sec, 8 * sec, 10 * sec, true, weather_watch_every_ms(false, now, now + 3 * 3600, 15)));
  // A good read waits the 6 hours, from when it came in.
  CHECK(!weather_watch_due(68 * sec, 8 * sec, 10 * sec, false, every));
  CHECK(!weather_watch_due(6 * hour + 9 * sec, 8 * sec, 10 * sec, false, every));
  CHECK(weather_watch_due(6 * hour + 10 * sec, 8 * sec, 10 * sec, false, every));
  // Across millis()'s wrap.
  CHECK(!weather_watch_due(30 * sec, 0u - 10 * sec, 0u - 8 * sec, true, every));
  CHECK(weather_watch_due(50 * sec, 0u - 10 * sec, 0u - 8 * sec, true, every));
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
    switch (kicks.due(event, kickoff, place, now)) {
      case 3:
        kicks.put_venue(place, true, 30.0f + g, -90.0f);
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
  k.put_venue("Nowhere", false, 0, 0);
  CHECK_EQ((int) k.due("1", 100, "Nowhere", 5000), 0);
  // A game moved to another hour or place reads again; the old read stays its own.
  k.put_venue("Town", true, 1, 2);
  k.put_slot("1", 100, "Town", WxHour{true, 700, 0, false}, 5000);
  CHECK_EQ((int) k.due("1", 100, "Town", 6000), 0);
  CHECK_EQ((int) k.due("1", 200, "Town", 6000), 4);
  CHECK_EQ((int) k.due("1", 100, "City", 6000), 3);
}

int main() {
  test_kick_reads();
  test_parse_hours();
  test_text();
  test_page();
  test_showing_and_after();
  printf("test_weather_page: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
