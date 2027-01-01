// Host tests for the Weather page's posters look
// (components/gameday/weather_posters.h): the readings each source gives, which
// posters take a turn, what they say, and that they draw inside the screen at
// every size. Build with `make` in tests/.
//
//   ./build/test_weather_posters --ppm <dir>   also saves each poster as a .ppm
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <tuple>
#include <vector>

#include "pirate.h"
#include "tomorrow_io.h"
#include "weather_page.h"
#include "weather_station.h"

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
    const long long a_ = (long long) (a), b_ = (long long) (b);                \
    checks++;                                                                  \
    if (a_ != b_) {                                                            \
      failures++;                                                              \
      printf("FAIL %s:%d: %s is %lld, not %lld\n", __FILE__, __LINE__, #a, a_, b_); \
    }                                                                          \
  } while (0)

static const char *ppm_dir = nullptr;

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

struct Size {
  int w, h;
};
static const Size kSizes[5] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
static const WxpKind kAll[kWxpKinds] = {WxpKind::STORM, WxpKind::UV,       WxpKind::GUST, WxpKind::RAIN,
                                        WxpKind::SNOW,  WxpKind::HEAT,     WxpKind::MOON, WxpKind::PRESSURE,
                                        WxpKind::DEW,   WxpKind::VISIBILITY, WxpKind::CLOUDS};

// ---- What the sources give -----------------------------------------------------

static int32_t utc(int64_t) { return 0; }

// Every address fits the panel's send buffer (buffer_size_tx in
// firmware/gameday-common.yaml), with room for the line's other words. A
// longer one is never sent.
static void test_address_sizes() {
  CHECK(forecast_url(-32.7831f, -170.8067f, "America/Argentina/ComodRivadavia").size() < 900);
  CHECK(tomorrow_url(-32.7831f, -170.8067f).size() < 900);
  CHECK(tomorrow_url(-32.7831f, -170.8067f).find("&endTime=nowPlus4d") != std::string::npos);
}

static void test_open_meteo() {
  const std::string url = forecast_url(32.95f, -96.99f, "America/Chicago");
  for (const char *k : {"uv_index", "wind_gusts_10m", "dew_point_2m", "visibility", "cloud_cover", "pressure_msl",
                        "snowfall", "snow_depth", "rain_sum", "showers_sum"})
    CHECK(url.find(k) != std::string::npos);

  const std::string start = "{\"current\":{\"temperature_2m\":30,\"weather_code\":73,\"is_day\":1";
  const std::string end = "},\"daily\":{\"time\":[\"2026-11-23\",\"2026-11-24\",\"2026-11-25\",\"2026-11-26\"],"
                          "\"weather_code\":[0,3,61,0],\"temperature_2m_max\":[60,61,62,63],"
                          "\"temperature_2m_min\":[40,41,42,43],\"rain_sum\":[20.1,0,0,0],\"showers_sum\":[1.2,0,0,0]}}";
  WxForecast f;
  std::string json = start + ",\"interval\":900,\"uv_index\":7.25,\"wind_gusts_10m\":41.8,\"dew_point_2m\":-3.4,"
                             "\"visibility\":24140,\"cloud_cover\":88,\"pressure_msl\":1013.2,\"snowfall\":0.7,"
                             "\"snow_depth\":0.12" + end;
  CHECK(parse_forecast(json, f));
  CHECK(f.more.uv10 == 72 || f.more.uv10 == 73);
  CHECK_EQ(f.more.gust10, 418);
  CHECK_EQ(f.more.dew10, -34);
  CHECK_EQ(f.more.sight, 2414);
  CHECK_EQ(f.more.clouds, 88);
  CHECK_EQ(f.more.press10, 10132);
  CHECK_EQ(f.more.snow10, 280);  // 0.7 cm in 15 minutes
  CHECK_EQ(f.more.depth, 120);
  CHECK_EQ(f.more.rain100, 2130);

  // A new day has no rain of its own yet, and the rest is still now's
  WxForecast next = f;
  CHECK(wx_roll_day(next, f.day0 + 1));
  CHECK_EQ(next.more.rain100, kWxNoFact);
  CHECK_EQ(next.more.uv10, f.more.uv10);

  // Missing, null, a word or out of all reason: not given
  json = start + ",\"uv_index\":null,\"wind_gusts_10m\":\"high\",\"dew_point_2m\":900,\"visibility\":-1,"
                 "\"pressure_msl\":0,\"snowfall\":0.7,\"snow_depth\":1e30},\"daily\":{\"time\":[\"2026-11-23\","
                 "\"2026-11-24\",\"2026-11-25\"],\"weather_code\":[0,3,61],\"temperature_2m_max\":[60,61,62],"
                 "\"temperature_2m_min\":[40,41,42]}}";
  WxForecast g;
  CHECK(parse_forecast(json, g));
  for (int16_t v : {g.more.uv10, g.more.gust10, g.more.dew10, g.more.sight, g.more.clouds, g.more.press10,
                    g.more.snow10, g.more.depth, g.more.rain100})
    CHECK_EQ(v, kWxNoFact);
}

static std::string pirate(const char *now, const char *day) {
  std::string s = std::string("{\"offset\":0,\"currently\":{\"time\":1694524740,\"icon\":\"rain\",\"temperature\":60") +
                  now + "},\"hourly\":{\"data\":[";
  for (int i = 0; i < 20; i++)
    s += std::string(i ? "," : "") + "{\"time\":" + std::to_string(1694523600 + i * 3600) +
         ",\"icon\":\"rain\",\"temperature\":60,\"precipProbability\":0.2}";
  s += "]},\"daily\":{\"data\":[";
  for (int i = 0; i < 4; i++)
    s += std::string(i ? "," : "") + "{\"time\":" + std::to_string(1694476800 + i * 86400) +
         ",\"icon\":\"rain\",\"temperatureHigh\":70,\"temperatureLow\":50" + day + "}";
  return s + "]}}";
}

static void test_pirate() {
  auto read = [](const std::string &json, WxForecast &f) {
    StringSource s(json);
    return parse_pirate_from(s, 39.06f, -108.57f, 1694524760, f, utc);
  };
  const char *now = ",\"uvIndex\":3.4,\"windGust\":20,\"dewPoint\":51.2,\"visibility\":10,\"pressure\":1009.5,"
                    "\"cloudCover\":0.62";
  WxForecast f;
  const std::string wet = std::string(now) + ",\"currentDayLiquid\":0.3";
  CHECK(read(pirate(wet.c_str(), ",\"liquidAccumulation\":0.2"), f));
  CHECK_EQ(f.more.uv10, 34);
  CHECK_EQ(f.more.gust10, 322);
  CHECK_EQ(f.more.dew10, 512);
  CHECK_EQ(f.more.sight, 1609);
  CHECK_EQ(f.more.clouds, 62);
  CHECK_EQ(f.more.press10, 10095);
  CHECK_EQ(f.more.rain100, 1270);  // half an inch: what fell and what is to come
  CHECK_EQ(f.more.depth, kWxNoFact);  // it has no snow on the ground
  // A wet morning and a dry afternoon
  CHECK(read(pirate(wet.c_str(), ",\"liquidAccumulation\":0"), f));
  CHECK_EQ(f.more.rain100, 762);
  // Rain and snow: 0.2 inches of rain, and none of the 5 inches of snow
  CHECK(read(pirate(now, ",\"precipType\":\"mixed\",\"precipAccumulation\":5.2,\"liquidAccumulation\":0.2,"
                         "\"snowAccumulation\":5"), f));
  CHECK_EQ(f.more.rain100, 508);
  CHECK(read(pirate(now, ",\"precipType\":\"rain\",\"precipAccumulation\":0.5"), f));
  CHECK_EQ(f.more.rain100, kWxNoFact);
  // Its -999 is a reading it doesn't have
  CHECK(read(pirate(",\"uvIndex\":-999,\"windGust\":-999,\"dewPoint\":-999,\"visibility\":-999,\"pressure\":-999", ""), f));
  for (int16_t v : {f.more.uv10, f.more.gust10, f.more.dew10, f.more.sight, f.more.press10, f.more.rain100})
    CHECK_EQ(v, kWxNoFact);
}

static void test_tomorrow() {
  // `late`: what the hour from 1 to 2 AM tomorrow and the day, 6 AM to 6 AM, say instead
  // `over`: what the hour from 11 AM to noon, which is now, says instead
  auto reply = [](const char *extra, const char *late = nullptr, const char *over = nullptr) {
    std::string now = "{\"data\":{\"timelines\":[";
    const char *step[3] = {"current", "1h", "1d"};
    for (int t = 0; t < 3; t++) {
      now += std::string(t ? "," : "") + "{\"timestep\":\"" + step[t] + "\",\"intervals\":[";
      for (int i = 0; i < (t == 0 ? 1 : t == 1 ? 20 : 4); i++) {
        char at[32];
        snprintf(at, sizeof(at), "2022-04-%02dT%02d:00:00Z", t == 2 ? 16 + i : 16 + (12 + i) / 24,
                 t == 1 ? (12 + i) % 24 : t == 2 ? 6 : 12);
        now += std::string(i ? "," : "") + "{\"startTime\":\"" + at + "\",\"values\":{\"temperature\":74,"
               "\"weatherCode\":1000,\"temperatureMax\":80,\"temperatureMin\":60,\"weatherCodeMax\":1000,\"uvIndex\":6,"
               "\"windGust\":30,\"dewPoint\":68.5,\"visibility\":9.94,\"cloudCover\":15,\"pressureSeaLevel\":29.92" +
               (late != nullptr && (t == 2 || (t == 1 && i == 14)) ? late
                : over != nullptr && t == 1 && i == 0               ? over
                                                                    : extra) + "}}";
      }
      now += "]}";
    }
    return now + "]}}";
  };
  auto read = [](const std::string &json, WxForecast &f) {
    StringSource s(json);
    return parse_tomorrow_from(s, 1, 2, 1650110460, f, utc);
  };
  const std::string url = tomorrow_url(1, 2);
  WxForecast f;
  CHECK(read(reply(""), f));
  CHECK_EQ(f.more.uv10, 60);
  CHECK_EQ(f.more.gust10, 483);
  CHECK_EQ(f.more.dew10, 685);
  CHECK_EQ(f.more.sight, 1600);
  CHECK_EQ(f.more.clouds, 15);
  CHECK_EQ(f.more.press10, 10132);
  CHECK(f.more.rain100 == kWxNoFact && f.more.depth == kWxNoFact && f.more.snow10 == kWxNoFact);
  // Today's rain: the 12 hours from noon to midnight
  CHECK(read(reply(",\"rainAccumulation\":0.1,\"snowIntensity\":0.5,\"snowDepth\":4"), f));
  CHECK_EQ(f.more.rain100, 3048);
  CHECK_EQ(f.more.snow10, 127);
  CHECK_EQ(f.more.depth, 102);
  // Rain at 2 AM tomorrow, which the service has in today's total, isn't today's
  CHECK(read(reply(",\"rainAccumulation\":0", ",\"rainAccumulation\":0.5"), f));
  CHECK_EQ(f.more.rain100, 0);
  // Nor is a shower that ended by noon still to come
  CHECK(read(reply(",\"rainAccumulation\":0", nullptr, ",\"rainAccumulation\":0.5"), f));
  CHECK_EQ(f.more.rain100, 0);
  // A dry day is known to be dry. Snow of an unknown depth has no poster
  CHECK(read(reply(",\"rainAccumulation\":0,\"snowIntensity\":0,\"snowDepth\":null"), f));
  CHECK_EQ(f.more.rain100, 0);
  CHECK(f.more.snow10 == 0 && f.more.depth == kWxNoFact);
  for (const char *k : {"uvIndex", "windGust", "dewPoint", "visibility", "cloudCover", "pressureSeaLevel",
                        "rainAccumulation", "snowIntensity", "snowDepth"})
    CHECK(url.find(k) != std::string::npos);
}

static void test_station() {
  const int64_t now = 1800000000;
  WxForecast f;
  f.valid = true;
  f.t10 = 620;
  f.more.sight = 2400;
  f.more.gust10 = 300;
  f.more.press10 = 10100;
  WxStation s;
  s.valid = true;
  s.t10 = 640;
  s.at = now;
  // A station that isn't gusting says nothing of it, so the forecast's stays
  WxForecast w = wx_with_station(f, s, now);
  CHECK(w.more.gust10 == 300 && w.more.sight == 2400 && w.more.dew10 == kWxNoFact);
  s.dew10 = 610;
  s.gust10 = 500;
  s.sight = 1609;
  w = wx_with_station(f, s, now);
  CHECK(w.more.gust10 == 500 && w.more.sight == 1609 && w.more.dew10 == 610 && w.more.press10 == 10100);
  // "10+" miles: the forecast knows how much further, or it is 10
  s.sight_more = true;
  CHECK_EQ(wx_with_station(f, s, now).more.sight, 2400);
  f.more.sight = 800;
  CHECK_EQ(wx_with_station(f, s, now).more.sight, 1609);
}

static void test_pressure() {
  WxPressure p;
  WxForecast f;
  const int64_t t0 = 1800000000;
  f.more.press10 = 10100;
  CHECK_EQ(p.trend(f), kWxNoFact);
  for (int m = 0; m <= 180; m += 15, f.more.press10 -= 2) {
    p.add(t0 + m * 60, f);
    if (m <= 135)
      CHECK_EQ(p.trend(f), kWxNoFact);  // 2 and a quarter hours of them say nothing yet
  }
  f.more.press10 += 2;
  CHECK_EQ(p.trend(f), -24);
  // Reads failed for the 3 hours a forecast stays up after its last one: a
  // single reading never comes to be its own reading from 3 hours ago
  WxPressure once;
  once.add(t0, f);
  CHECK_EQ(once.trend(f), kWxNoFact);
  WxForecast back = f;
  back.more.press10 += 30;
  once.add(t0 + 170 * 60, back);
  CHECK_EQ(once.trend(back), 30);
  // Kept going: the ones past 3 hours make way
  for (int m = 195; m <= 600; m += 15)
    p.add(t0 + m * 60, f);
  CHECK_EQ(p.trend(f), 0);
  CHECK(p.n <= WxPressure::kKept);
  // Another source, or a clock set back, starts over
  WxForecast g = f;
  g.own = kWxSrcPirate;
  CHECK_EQ(p.trend(g), kWxNoFact);
  p.add(t0 + 630 * 60, g);
  CHECK_EQ(p.n, 1);
  p.add(t0, g);
  CHECK_EQ(p.n, 1);
  // No reading, no clock
  g.more.press10 = kWxNoFact;
  p.add(t0 + 9999, g);
  CHECK_EQ(p.trend(g), kWxNoFact);
  p.clear();
  p.add(0, f);
  CHECK_EQ(p.n, 0);
}

// ---- What the page makes of them -----------------------------------------------

static void test_fill() {
  WxPageIn in;
  in.fahrenheit = true;
  WxForecast f;
  f.valid = true;
  f.t10 = 950;
  f.feel10 = 1080;
  f.humidity = 60;
  f.day0 = 20000;
  f.hour0 = 20000 * 24 + 14;
  f.n_hours = 10;
  for (int i = 0; i < 10; i++) {
    f.hours[i].t10 = 900;
    f.hours[i].code = 95;
    f.hours[i].pop = (int8_t) (i == 9 ? 99 : 20 + i * 5);
  }
  f.hours[4].code = 61;
  // A source with nothing more: no poster but what the panel works out
  WxpData d;
  wx_posters_fill(d, in, f, f.hour0);
  for (WxpKind k : kAll)
    CHECK_EQ(d.has(k), k == WxpKind::STORM || k == WxpKind::HEAT);
  // The first storm of the next hours, 7 in all, as likely as the likeliest
  CHECK_EQ((int) d.storm, 50);
  CHECK_EQ(d.storm_hour, 14);
  // Not one where it hardly rains, and one of unknown chance
  WxForecast later = f;
  later.hours[0].pop = 4;
  later.hours[1].pop = 0;
  later.hours[2].pop = -1;
  WxpData l;
  wx_posters_fill(l, in, later, f.hour0);
  CHECK(l.has(WxpKind::STORM) && wxp_worth(l, WxpKind::STORM) && l.storm_hour == 16);
  // Rain at 90% with no storm in it is no storm
  for (WxHourly &h : later.hours)
    h.code = 63, h.pop = 90;
  WxpData rainy;
  wx_posters_fill(rainy, in, later, f.hour0);
  CHECK(!rainy.has(WxpKind::STORM));
  // 35 C at 60%: extreme, in the shade
  CHECK(d.heat > 32 && d.heat < 40);
  // The dew point goes before the humidity
  f.more.dew10 = 500;
  WxpData dry;
  wx_posters_fill(dry, in, f, f.hour0);
  CHECK(dry.heat < d.heat - 3);
  CHECK(!d.metric);
  in.fahrenheit = false;
  in.epoch = 947182440 + 2551443 / 2;
  WxpData c;
  wx_posters_fill(c, in, f, f.hour0);
  CHECK(c.metric && c.temp == 35 && c.dew == 10 && c.has(WxpKind::MOON));
  CHECK(fabsf(c.moon - 0.5f) < 0.001f);

  // Day and night by the clock, under a forecast read at 6:50 AM, in the dark
  WxForecast early = f;
  early.night = true;
  early.sunrise[0] = early.sunrise[1] = 7 * 60 + 10;
  early.sunset[0] = early.sunset[1] = 17 * 60 + 30;
  for (auto [hour, minute, night] : {std::tuple{6, 50, true}, {7, 9, true}, {7, 10, false}, {17, 29, false},
                                     {17, 30, true}, {24, 5, true}, {31, 30, false}}) {
    in.now_min = 20000 * 1440 + hour * 60 + minute;
    WxpData s;
    wx_posters_fill(s, in, early, f.hour0);
    CHECK_EQ(s.night, night);
    CHECK_EQ(wxp_worth(s, WxpKind::MOON), night);
  }
  // Reykjavik in June: up at 2:55 AM, down at 12:03 AM
  early.sunrise[0] = early.sunrise[1] = 2 * 60 + 55;
  early.sunset[0] = early.sunset[1] = 3;
  for (auto [minute, night] : {std::pair{0, false}, {2, false}, {3, true}, {174, true}, {175, false}, {720, false},
                               {1439, false}, {1440, false}, {1443, true}}) {
    in.now_min = 20000 * 1440 + minute;
    WxpData s;
    wx_posters_fill(s, in, early, f.hour0);
    CHECK_EQ(s.night, night);
  }
  // Without the two, the forecast's own word
  early.sunset[0] = kWxNoSun;
  in.now_min = 20000 * 1440 + 12 * 60;
  WxpData own;
  wx_posters_fill(own, in, early, f.hour0);
  CHECK(own.night);

  // Exactly the least that gets a turn, by way of the forecast's whole numbers
  auto worth = [&](int16_t WxMore::*at, int16_t v, WxpKind k) {
    WxForecast e = f;
    e.more.*at = v;
    WxpData q;
    wx_posters_fill(q, in, e, f.hour0);
    return wxp_worth(q, k);
  };
  CHECK(worth(&WxMore::gust10, 241, WxpKind::GUST));    // 15 mph is 24.14 km/h
  CHECK(!worth(&WxMore::gust10, 240, WxpKind::GUST));   // 14.9
  CHECK(worth(&WxMore::rain100, 25, WxpKind::RAIN));    // 0.01 inch is 0.254 mm
  CHECK(!worth(&WxMore::rain100, 20, WxpKind::RAIN));   // 0.2 mm

  // Against full and new moons of 2026: Jan 3 10:03 and Dec 9 00:52 UTC
  CHECK(fabsf(wx_moon_phase(1767434580) - 0.5f) < 0.025f);
  const float n = wx_moon_phase(1796777520);
  CHECK(n < 0.025f || n > 0.975f);
  CHECK(wx_moon_phase(0) >= 0 && wx_moon_phase(0) < 1);
}

static WxpData all_of(bool metric) {
  WxpData d;
  d.metric = metric;
  d.feels_known = d.trend_known = d.night = true;
  d.temp = 101;
  d.feels = 114;
  d.hi = 104;
  d.lo = -12;
  d.uv = 11;
  d.gust = 104;
  d.storm = 100;
  d.hour = 13;
  d.storm_hour = 12;
  d.rain = 12.55f;
  d.depth = 38;
  d.snow = 12.5f;
  d.heat = 36;
  d.moon = 0.4f;
  d.pressure = 30.12f;
  d.trend = -0.2f;
  d.dew = 81;
  d.dew_f = 81;
  d.visibility = 100;
  d.clouds = 100;
  for (WxpKind k : kAll)
    d.set(k);
  return d;
}

static int times(const WxpRound &r, uint8_t k) {
  int n = 0;
  for (uint8_t i = 0; i < r.n; i++)
    n += r.at[i] == k;
  return n;
}

static void test_round() {
  // Nothing given: the weather now is all there is
  WxpData d;
  WxpRound r = wxp_round(d, true);
  CHECK(r.n == 1 && r.at[0] == kWxpNow);
  CHECK_EQ(wxp_round(d, false).n, 0);
  // Quiet weather: only what is always worth a look
  for (WxpKind k : kAll)
    if (k != WxpKind::STORM)
      d.set(k);
  d.visibility = 10;
  r = wxp_round(d, true);
  CHECK_EQ(r.n, 5);
  for (WxpKind k : {WxpKind::PRESSURE, WxpKind::DEW, WxpKind::VISIBILITY, WxpKind::CLOUDS})
    CHECK_EQ(times(r, (uint8_t) k), 1);
  // A storm on the way goes right after the weather now, and comes back
  d.set(WxpKind::STORM);
  d.storm = 70;
  r = wxp_round(d, true);
  CHECK(r.at[0] == kWxpNow && r.at[1] == (uint8_t) WxpKind::STORM && times(r, (uint8_t) WxpKind::STORM) == 2);
  // No UV at night or in the rain, no rain while it snows, no moon by day
  d.uv = 5;
  d.rain = 1;
  CHECK(wxp_worth(d, WxpKind::UV) && wxp_worth(d, WxpKind::RAIN) && !wxp_worth(d, WxpKind::MOON));
  d.night = true;
  CHECK(!wxp_worth(d, WxpKind::UV));
  d.night = false;
  d.code = 61;
  CHECK(!wxp_worth(d, WxpKind::UV));
  d.snow = 0.2f;
  d.night = true;
  CHECK(!wxp_worth(d, WxpKind::RAIN) && wxp_worth(d, WxpKind::MOON));
  // A source without the rate has only its word for snow: 71 to 77, and showers 85 and 86
  d.snow = 0;
  for (auto [code, rain] : {std::pair{61, true}, {71, false}, {73, false}, {77, false}, {80, true}, {85, false},
                            {86, false}, {95, true}}) {
    d.code = (uint8_t) code;
    CHECK_EQ(wxp_worth(d, WxpKind::RAIN), rain);
  }
  // All of them at once stay inside the round
  WxpData most = all_of(false);
  CHECK(wxp_round(most, true).n <= kWxpRoundMax);
}

static void test_words() {
  WxpData d = all_of(false);
  // A little snow isn't 0 inches, and none on the ground yet is
  for (auto [depth, metric, want] : {std::tuple{0.3f, false, "0.3"}, {0.3f, true, "0.8"}, {0.0f, false, "0"},
                                     {0.04f, false, "0.1"}, {0.04f, true, "0.1"},
                                     {0.97f, false, "1"}, {38.0f, true, "97"}}) {
    d.depth = depth;
    d.metric = metric;
    CHECK(strcmp(wxp_say(d, WxpKind::SNOW, true).num, want) == 0);
  }
  d.metric = false;
  // 0.4 mm an hour on a dusting: the poster, with no "0.0/HOUR" on it
  WxpData dust;
  dust.set(WxpKind::SNOW);
  dust.depth = 0.04f;
  dust.snow = 0.016f;
  CHECK(wxp_worth(dust, WxpKind::SNOW) && wxp_say(dust, WxpKind::SNOW, true).word[0] == '\0');
  dust.depth = 0;
  CHECK(!wxp_worth(dust, WxpKind::SNOW));  // nothing it could say
  dust.snow = 0.1f;
  CHECK(wxp_worth(dust, WxpKind::SNOW) && strcmp(wxp_say(dust, WxpKind::SNOW, true).word, "0.1/HOUR") == 0);
  // A half goes the same way in the number and the word
  for (auto [uv, num, word] : {std::tuple{0.5f, "1", "LOW"}, {2.5f, "3", "MEDIUM"}, {10.5f, "11", "EXTREME"}}) {
    d.uv = uv;
    const WxpSay s = wxp_say(d, WxpKind::UV, true);
    CHECK(strcmp(s.num, num) == 0 && strcmp(s.word, word) == 0);
  }
  // A storm is its hour, with no chance on it: what comes with it is the rain's
  for (auto [hour, num, unit, word] : {std::tuple{12, "12", "PM", ""}, {0, "12", "AM", ""}, {20, "8", "PM", ""},
                                       {13, "1", "PM", "NOW"}}) {
    d.storm_hour = (uint8_t) hour;
    const WxpSay s = wxp_say(d, WxpKind::STORM, true);
    CHECK(strcmp(s.num, num) == 0 && strcmp(s.unit, unit) == 0 && strcmp(s.word, word) == 0);
  }
  CHECK(strcmp(wxp_say(d, WxpKind::DEW, true).word, "OPPRESSIVE") == 0);
  CHECK(strcmp(wxp_say(d, WxpKind::RAIN, true).num, "12.55") == 0);
  CHECK(strcmp(wxp_say(d, WxpKind::PRESSURE, true).num, "30.12") == 0);
  // Rising or falling is an arrow beside PRESSURE and a word on a square
  // screen; steady is a word on both, and says nothing until it is known
  for (auto [trend, square, wide] : {std::tuple{0.2f, "RISING", ""}, {-0.2f, "FALLING", ""}, {0.0f, "STEADY", "STEADY"}}) {
    d.trend = trend;
    CHECK(strcmp(wxp_say(d, WxpKind::PRESSURE, false).name, square) == 0);
    CHECK(strcmp(wxp_say(d, WxpKind::PRESSURE, true).word, wide) == 0);
  }
  d.trend_known = false;
  CHECK(wxp_say(d, WxpKind::PRESSURE, false).name[0] == '\0' && wxp_say(d, WxpKind::PRESSURE, true).word[0] == '\0');
  d.metric = true;
  CHECK(strcmp(wxp_say(d, WxpKind::PRESSURE, true).num, "1020") == 0);
  CHECK(strcmp(wxp_say(d, WxpKind::GUST, true).num, "167") == 0);
  CHECK(strcmp(wxp_say(d, WxpKind::GUST, true).unit, "KM/H") == 0);
  CHECK(strcmp(wxp_say(d, WxpKind::RAIN, true).num, "319") == 0);
  d.rain = 0.1f;
  CHECK(strcmp(wxp_say(d, WxpKind::RAIN, true).num, "2.5") == 0);
}

// ---- Drawing -------------------------------------------------------------------

struct Screen {
  static constexpr int kPad = 4;
  static constexpr uint16_t kCanary = 0xBEEF;
  int w, h;
  std::vector<uint16_t> px;
  std::vector<uint8_t> buf;
  WxpKeep keep;
  F1Frame f;

  // The screen with a border around it, so a stray pixel shows, and the
  // buffer with one after it.
  explicit Screen(Size s)
      : w(s.w), h(s.h), px((size_t) (s.w + 2 * kPad) * (s.h + 2 * kPad), kCanary),
        buf(wxp_buffer_bytes(s.w, s.h) + 16, 0xA5) {
    this->f.w = (int16_t) w;
    this->f.h = (int16_t) h;
    this->f.stride = w + 2 * kPad;
    this->f.px = this->px.data() + kPad * (w + 2 * kPad) + kPad;
    wxp_begin(this->keep, this->buf.data(), w, h);
  }
  bool clean() const {
    for (int y = 0; y < h + 2 * kPad; y++)
      for (int x = 0; x < w + 2 * kPad; x++)
        if ((x < kPad || y < kPad || x >= w + kPad || y >= h + kPad) && px[y * (w + 2 * kPad) + x] != kCanary)
          return false;
    for (size_t i = wxp_buffer_bytes(w, h); i < buf.size(); i++)
      if (buf[i] != 0xA5)
        return false;
    return true;
  }
  uint16_t at(int x, int y) const { return this->f.px[y * this->f.stride + x]; }
  std::vector<uint16_t> shot() const {
    std::vector<uint16_t> s;
    for (int y = 0; y < h; y++)
      s.insert(s.end(), f.px + y * f.stride, f.px + y * f.stride + w);
    return s;
  }
  void save(const std::string &name) const {
    if (ppm_dir == nullptr)
      return;
    FILE *o = fopen((std::string(ppm_dir) + "/" + name + ".ppm").c_str(), "wb");
    if (o == nullptr)
      return;
    fprintf(o, "P6 %d %d 255\n", w, h);
    for (uint16_t p : this->shot()) {
      const uint8_t rgb[3] = {(uint8_t) ((p >> 11) * 255 / 31), (uint8_t) ((p >> 5 & 63) * 255 / 63),
                              (uint8_t) ((p & 31) * 255 / 31)};
      fwrite(rgb, 1, 3, o);
    }
    fclose(o);
  }
};

// Every poster alone, at its longest and at nothing, in both units.
static void test_draws() {
  for (const Size &size : kSizes)
    for (int metric = 0; metric < 2; metric++)
      for (int least = 0; least < 2; least++)
        for (WxpKind k : kAll) {
          WxpData d = all_of(metric != 0);
          if (least) {
            const bool m = d.metric;
            d = WxpData{};
            d.metric = m;
            d.uv = 1;
            d.gust = 15;
            d.storm = 5;
            d.rain = 0.01f;
            d.depth = 0.3f;
            d.heat = 28;
            d.pressure = 25.2f;
          }
          // What each needs to get a turn
          d.night = k == WxpKind::MOON;
          if (k == WxpKind::RAIN)
            d.snow = 0;
          d.have = 0;
          d.set(k);
          Screen s(size);
          // Its whole turn, which comes after the weather now's where that has one
          const int left = size.w - wxp_turn_w(size.w);
          const uint32_t start = left == 0 ? kWxpTurnMs : 0;
          uint32_t ms = 0;
          for (; ms < start + kWxpTurnMs; ms += 200) {
            wx_posters(s.f, s.keep, d, ms);
            CHECK(s.clean());
            if (ms >= start)
              CHECK_EQ(s.keep.showing, (uint8_t) k);
          }
          // Something to see on the side with the number, all of it drawn now
          for (int y = 0; y < size.h; y++)
            memset(s.f.px + y * s.f.stride, 0, sizeof(uint16_t) * size.w);
          wx_posters(s.f, s.keep, d, ms - 1);
          CHECK_EQ(s.keep.showing, (uint8_t) k);
          CHECK(s.clean());
          int lit = 0;
          for (int y = 0; y < size.h; y++)
            for (int x = left; x < size.w; x++)
              lit += (s.at(x, y) >> 5 & 63) > 48;
          CHECK(lit > 20);
          char name[64];
          snprintf(name, sizeof(name), "%dx%d-%d-%s-%s", size.w, size.h, (int) k, metric ? "metric" : "us",
                   least ? "least" : "most");
          s.save(name);
        }
}

// The dial's faint hand is where the pressure was 3 hours ago.
static void test_dial() {
  WxpData d = all_of(false);
  d.night = false;
  d.have = 0;
  d.set(WxpKind::PRESSURE);
  d.pressure = 29.92f;
  d.trend = 0.4f;
  Screen with({128, 64}), without({128, 64});
  WxpData none = d;
  none.trend_known = false;
  const uint32_t ms = kWxpTurnMs + 3000;
  for (uint32_t t = 0; t <= ms; t += 200) {
    wx_posters(with.f, with.keep, d, t);
    wx_posters(without.f, without.keep, none, t);
  }
  CHECK_EQ(with.keep.showing, (uint8_t) WxpKind::PRESSURE);
  // What the hand adds, past the needle's hub
  float sx = 0, sy = 0;
  int n = 0;
  for (int y = 0; y < 48; y++)
    for (int x = 84; x < 123; x++) {
      const float dx = x - 103.0f, dy = 24.0f - y;
      if (with.at(x, y) != without.at(x, y) && dx * dx + dy * dy > 36) {
        sx += dx;
        sy += dy;
        n++;
      }
    }
  CHECK(n > 3);
  const float was = -130 + 260 * (29.52f - 28.9f) / 2;
  CHECK(fabsf(atan2f(sx, sy) * 57.29578f - was) < 6);
}

// The least a reading can say has a picture that agrees with its number: no
// cloud at 0%, and no poster at all for no rain or a light wind.
static void test_least() {
  WxpData d;
  for (WxpKind k : kAll)
    d.set(k);
  for (float rain : {0.0f, 0.009f}) {
    d.rain = rain;
    CHECK(!wxp_worth(d, WxpKind::RAIN));
  }
  d.rain = 0.01f;
  CHECK(wxp_worth(d, WxpKind::RAIN));
  for (float gust : {0.0f, 14.9f}) {
    d.gust = gust;
    CHECK(!wxp_worth(d, WxpKind::GUST));
  }
  d.gust = 15;
  CHECK(wxp_worth(d, WxpKind::GUST));
  // A frame without a stride has rows as wide as it is: the same picture
  for (const Size &size : kSizes) {
    WxpData none;
    none.temp = 71;
    Screen s(size), t(size);
    std::vector<uint16_t> tight((size_t) size.w * size.h);
    t.f.px = tight.data();
    t.f.stride = 0;
    wx_posters(s.f, s.keep, none, 1000);
    wx_posters(t.f, t.keep, none, 1000);
    CHECK(tight == s.shot());
  }
  // No reading worth a turn: the weather now once, over the whole of a wide screen
  for (const Size &size : {kSizes[2], kSizes[3]}) {
    WxpData none;
    none.temp = 71;
    Screen s(size);
    for (uint32_t ms = 0; ms < 12000; ms += 500)
      wx_posters(s.f, s.keep, none, ms);
    CHECK(s.clean() && s.keep.showing == kWxpNow);
    const int half = size.w - wxp_turn_w(size.w);
    int left = 0, right = 0;
    for (int y = 40; y < size.h; y++)
      for (int x = 0; x < size.w; x++)
        if (s.at(x, y) == f1_565(0xE0E0E0))
          (x < std::max(half, 128) ? left : right)++;
    CHECK(left > 20 && right == 0);
    CHECK(s.at(half - 1, 20) != f1_565(0x05060C));
  }
  // A day sky with no cloud in it has nothing that moves
  for (const Size &size : kSizes)
    for (int clouds : {0, 1, 50}) {
      WxpData c;
      c.set(WxpKind::CLOUDS);
      c.clouds = clouds;
      Screen s(size);
      WxpArt a(s.f, s.keep, c);
      wxp_clouds(a, 2000);
      const std::vector<uint16_t> first = s.shot();
      int moved = 0;
      for (uint32_t ms = 4000; ms <= 60000; ms += 4000) {
        wxp_clouds(a, ms);
        moved += s.shot() != first;
      }
      CHECK_EQ(moved > 0, clouds > 0);
    }
}

static void test_turns() {
  for (const Size &size : kSizes) {
    WxpData d = all_of(false);
    d.have = 0;
    d.set(WxpKind::CLOUDS);
    d.set(WxpKind::DEW);
    const bool wide = size.w >= 192;
    Screen s(size);
    // From near the end of millis(), so it wraps on the way
    uint32_t ms = UINT32_MAX - 7000;
    wx_posters(s.f, s.keep, d, ms);
    CHECK_EQ(s.keep.showing, wide ? (uint8_t) WxpKind::DEW : kWxpNow);
    for (int i = 0; i < 24; i++)
      wx_posters(s.f, s.keep, d, ms += 200);
    CHECK_EQ(s.keep.showing, wide ? (uint8_t) WxpKind::DEW : kWxpNow);
    const std::vector<uint16_t> before = s.shot();
    // The next one starts at the right edge, over the last frame of the old
    wx_posters(s.f, s.keep, d, ms += 200);
    CHECK_EQ(s.keep.showing, (uint8_t) (wide ? WxpKind::CLOUDS : WxpKind::DEW));
    int same = 0;
    const int left = size.w - wxp_turn_w(size.w);
    const std::vector<uint16_t> after = s.shot();
    for (int y = 0; y < size.h; y++)
      for (int x = left; x < size.w; x++)
        same += before[y * size.w + x] == after[y * size.w + x];
    CHECK_EQ(same, wxp_turn_w(size.w) * size.h);
    for (int i = 0; i < 10; i++) {
      wx_posters(s.f, s.keep, d, ms += 50);
      CHECK(s.clean());
    }
    CHECK(s.keep.slid);
    // Round again, whole
    for (int i = 0; i < 200; i++) {
      wx_posters(s.f, s.keep, d, ms += 100);
      CHECK(s.clean());
    }
    // The page was away: it starts at the first, with nothing to slide out
    wx_posters(s.f, s.keep, d, ms += 60000);
    CHECK_EQ(s.keep.showing, wide ? (uint8_t) WxpKind::DEW : kWxpNow);
    CHECK(!s.keep.slid);
    // The reading on screen gone: the next frame has moved on, to another
    // reading or the weather now, and with none left it stays on the weather now
    while (s.keep.showing != (uint8_t) WxpKind::DEW)
      wx_posters(s.f, s.keep, d, ms += 200);
    d.have = 0;
    d.set(WxpKind::CLOUDS);
    wx_posters(s.f, s.keep, d, ms += 200);
    CHECK_EQ(s.keep.showing, wide ? (uint8_t) WxpKind::CLOUDS : kWxpNow);
    d.have = 0;
    for (int i = 0; i < 60; i++) {
      wx_posters(s.f, s.keep, d, ms += 200);
      CHECK_EQ(s.keep.showing, kWxpNow);
    }
    // Readings again: the first of them, the one that matters most, not the second
    d.set(WxpKind::CLOUDS);
    d.set(WxpKind::DEW);
    for (int i = 0; i < 60 && s.keep.showing == kWxpNow; i++)
      wx_posters(s.f, s.keep, d, ms += 200);
    CHECK_EQ(s.keep.showing, (uint8_t) WxpKind::DEW);
    CHECK(s.clean());
  }
}

// Through the page itself: the look asked for, at every size.
static void test_page() {
  WxForecast f;
  f.valid = true;
  f.t10 = 743;
  f.feel10 = 760;
  f.today.hi10 = 800;
  f.today.lo10 = 610;
  f.day0 = 20000;
  f.hour0 = 20000 * 24 + 14;
  f.n_hours = 12;
  for (WxHourly &h : f.hours)
    h.t10 = 700, h.code = 1, h.pop = 0;
  f.more.dew10 = 610;
  for (const Size &size : kSizes) {
    WxPageIn in;
    in.town = in.fresh = in.fahrenheit = true;
    in.w = (int16_t) size.w;
    in.h = (int16_t) size.h;
    in.now_min = 20000 * 1440 + 14 * 60 + 20;
    in.look = WxLook::POSTERS;
    WxPageView v;
    wx_page_compose(in, f, v);
    CHECK(v.screen == WxPageScreen::SKY && v.look == WxLook::POSTERS);
    CHECK(v.posters.has(WxpKind::DEW) && v.posters.temp == 74);
    std::vector<uint16_t> px((size_t) size.w * size.h);
    F1Frame fr;
    fr.w = (int16_t) size.w;
    fr.h = (int16_t) size.h;
    fr.px = px.data();
    WxsTexts out;
    wx_page_draw(fr, v, 1000, out);
    CHECK_EQ(out.n, 0);  // its words are in the picture
    int lit = 0;
    for (uint16_t p : px)
      lit += p != 0;
    CHECK(lit > size.w * size.h / 2);
  }
}

// Five frames a second for the other looks, more for the posters, and never
// over a third of the time.
static void test_pace() {
  WxPace p;
  uint32_t ms = UINT32_MAX - 300;  // millis() wraps on the way
  CHECK(p.due(ms));
  p.drew(ms + 8);
  CHECK(!p.due(ms + 150) && p.due(ms + 200));
  ms += 200;
  p.posters = true;
  p.drew(ms + 11);
  CHECK(!p.due(ms + 30) && p.due(ms + 50));
  ms += 50;
  CHECK(!p.posters);
  p.posters = true;
  p.drew(ms + 30);
  CHECK(!p.due(ms + 50) && p.due(ms + 100));
  ms += 100;
  p.posters = true;
  p.drew(ms + 90);
  CHECK(!p.due(ms + 250) && p.due(ms + 270));
}

int main(int argc, char **argv) {
  if (argc == 3 && strcmp(argv[1], "--ppm") == 0)
    ppm_dir = argv[2];
  test_address_sizes();
  test_open_meteo();
  test_pirate();
  test_tomorrow();
  test_station();
  test_pressure();
  test_fill();
  test_round();
  test_words();
  test_draws();
  test_dial();
  test_least();
  test_turns();
  test_page();
  test_pace();
  printf("test_weather_posters: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
