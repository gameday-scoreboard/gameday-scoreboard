// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The local weather card: the owner's town, looked up once with Open-Meteo's
// geocoding API (no key), and its forecast read every half hour from
// Open-Meteo's forecast API, shown between games as a card of its own: the
// temperature now, today's high and low, an icon for the sky, and the next
// two days small underneath. Also the kickoff forecast on the next game's
// board: ESPN's own when the event has one, else Open-Meteo's for the hour
// of the kickoff at the venue's city. Temperatures are read in Fahrenheit and
// kept in tenths of a degree, so the owner's F/C setting needs no new read.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <ArduinoJson.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "espn_parse.h"
#include "message.h"
#include "psram.h"

namespace espn {

// The town as typed and the place found, in bytes: one line each, cleaned
// like the nickname.
constexpr size_t kTownMax = 40;
constexpr size_t kPlaceMax = 40;
// The Weather page (weather_page.h, firmware/pages/weather.yaml) reads the
// same forecast, with the next hours and each day's sunrise and sunset in it.
// Reads every half hour; the card shows a forecast up to this old, then steps
// out of the rotation until a read works again.
constexpr uint32_t kWxReadMs = 30 * 60 * 1000;
constexpr uint32_t kWxFreshMs = 3 * 60 * 60 * 1000;
// The card's turn: seconds 40 to 49 of every minute on the wall clock, the
// slot before the custom countdown's (countdown.h), the same 10 s dwell.
constexpr int64_t kWxTurnStartS = 40;
constexpr int64_t kWxTurnS = 10;

inline bool weather_turn(int64_t now) {
  int64_t s = now % 60;
  return s >= kWxTurnStartS && s < kWxTurnStartS + kWxTurnS;
}

// What the geocoder found for the town.
struct WxPlace {
  bool valid{false};  // Open-Meteo answered; name is "" when it knows no such place
  std::string name;   // "Coppell, Texas"
  float lat{0}, lon{0};
  std::string country;  // "US", the two letters (the auto unit)
  std::string town;     // where_url's answer only: the town as the panel keeps it, "Coppell"
};

enum class WxIcon : uint8_t { CLOUD = 0, SUN, MOON, PART, FOG, RAIN, SNOW, STORM };
constexpr int kWxIconCount = 8;
// No icon: a forecast with neither a number nor words the panel knows.
constexpr uint8_t kWxIconNone = 255;

// Temperatures in tenths of a degree F (wx_deg turns them into the unit
// shown).
struct WxDay {
  int hi10{0}, lo10{0};
  uint8_t code{0};
  uint8_t wday{0};  // 0 Sunday
};

// One hour of the forecast, for the Weather page (weather_page.h). Small,
// since the component keeps two forecasts (its own and the read's) in
// internal RAM.
struct WxHourly {
  int16_t t10{0};     // tenths of a degree F, as the hour starts
  uint8_t code{255};  // WMO weather code; 255 for an hour the reply left out
  int8_t pop{-1};     // the chance of rain, snow or storms in the hour from then on, 0 to 100; -1 unknown
  bool night{false};
  bool skipped{false};  // an hour the panel's clock skips (spring forward): it never comes
};
// The hours read: the one under way and the 14 after it, so a forecast read
// up to 2 hours ago still covers the page's next 12 hours. The last one has
// no chance: that is in the entry after it (parse_forecast).
constexpr size_t kWxHours = 15;
constexpr uint8_t kWxWetCode = 51;  // WMO codes from here up are rain, snow or storms
constexpr size_t kWxSunDays = 4;
constexpr int16_t kWxNoSun = -1;
constexpr int16_t kWxNoFact = INT16_MIN;

// What else a source says of the weather now, for the Weather page's posters
// (weather_posters.h). Each is kWxNoFact when the source hasn't it.
struct WxMore {
  int16_t uv10{kWxNoFact};      // UV index, tenths
  int16_t gust10{kWxNoFact};    // tenths of a km/h
  int16_t dew10{kWxNoFact};     // tenths of a degree F
  int16_t sight{kWxNoFact};     // how far one can see, in hundredths of a km
  int16_t clouds{kWxNoFact};    // percent of the sky
  int16_t press10{kWxNoFact};   // tenths of a hPa, at sea level
  int16_t rain100{kWxNoFact};   // today's rain, hundredths of a mm
  int16_t snow10{kWxNoFact};    // tenths of a mm of snow an hour
  int16_t depth{kWxNoFact};     // mm of snow lying
};

struct WxForecast {
  bool valid{false};
  bool nws{false};  // the days are the National Weather Service's (nws.h), not Open-Meteo's
  uint8_t own{0};   // all of it is from the owner's own source, a WxSrc; 0 the usual ones
  int t10{0};  // now
  // The Weather page's facts now: feels like (tenths of a degree F), the
  // humidity in percent and the wind in tenths of a km/h; each kWxNoFact
  // when the reply left it out.
  int16_t feel10{kWxNoFact};
  int16_t humidity{kWxNoFact};
  int16_t wind10{kWxNoFact};
  WxMore more;
  bool night{false};
  uint8_t code{0};  // WMO weather code now
  WxDay today;      // the high and low, today's code
  WxDay next[2];    // tomorrow and the day after
  WxDay later;      // the day after those, for the move past midnight (wx_roll_day)
  bool has_later{false};
  int16_t elev_m{kWxNoFact};  // the ground's height above sea level there, for Flights; kWxNoFact when left out
  int32_t day0{0};  // today's date in the reply, as days since 1970-01-01; 0 when it had none
  // The Weather page's: the hours from hour0 on (local hours since
  // 1970-01-01, wx_local_minutes / 60), one an entry, and each day's sunrise
  // and sunset from day0 on, as minutes into that day (kWxNoSun for none: a
  // polar day or night, or a reply without them).
  int32_t hour0{0};
  WxHourly hours[kWxHours];
  uint8_t n_hours{0};
  int16_t sunrise[kWxSunDays]{kWxNoSun, kWxNoSun, kWxNoSun, kWxNoSun};
  int16_t sunset[kWxSunDays]{kWxNoSun, kWxNoSun, kWxNoSun, kWxNoSun};
};

// The town as the panel keeps it: one line, printable, no emoji, at most
// kTownMax bytes cut on a whole character.
inline std::string town_clean(const std::string &v) { return message_clean(utf8_only(v), kTownMax, false); }

// A US ZIP: five digits. The lookup then asks for the US only, since "75019"
// on its own comes back as Paris.
inline bool town_is_us_zip(const std::string &town) {
  if (town.size() != 5)
    return false;
  for (char c : town)
    if (c < '0' || c > '9')
      return false;
  return true;
}

// Percent-encodes everything but the unreserved characters, so a town with a
// space, an apostrophe or an accent travels whole.
inline std::string url_encode(const std::string &s) {
  static const char *kHex = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : s) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
        c == '_' || c == '~') {
      out += (char) c;
    } else {
      out += '%';
      out += kHex[c >> 4];
      out += kHex[c & 15];
    }
  }
  return out;
}

inline std::string geocode_url(const std::string &town) {
  std::string url = "https://geocoding-api.open-meteo.com/v1/search?name=" + url_encode(town) +
                    "&count=1&language=en&format=json";
  if (town_is_us_zip(town))
    url += "&countryCode=US";
  return url;
}

// Where the panel is, guessed from its internet address, for a panel nobody
// has given a town yet (freeipapi.com: free, also for products, no key).
inline const char *where_url() { return "https://free.freeipapi.com/api/v1/json"; }

// Whether the panel guesses its town at boot. town_by is who set the town: 0 not known, 1 the guess, 2 the owner.
// A saved weather blob with no town and town_by 0 comes from a firmware that kept no source.
// Its empty town counts as the owner's, because that owner may have cleared it on purpose.
inline bool town_guess_at_boot(bool blob_saved, bool has_town, uint8_t town_by) {
  if (has_town || town_by == 2)
    return false;
  return !(blob_saved && town_by == 0);
}

// tz_iana is the panel's timezone (timezones.h), so "today" is the panel's day.
inline std::string forecast_url(float lat, float lon, const char *tz_iana) {
  char buf[64];
  snprintf(buf, sizeof(buf), "latitude=%.4f&longitude=%.4f", (double) lat, (double) lon);
  return std::string("https://api.open-meteo.com/v1/forecast?") + buf +
         "&current=temperature_2m,weather_code,is_day,apparent_temperature,relative_humidity_2m,wind_speed_10m,"
         "uv_index,wind_gusts_10m,dew_point_2m,visibility,cloud_cover,pressure_msl,snowfall,snow_depth"
         "&daily=weather_code,temperature_2m_max,temperature_2m_min,"
         "sunrise,sunset,rain_sum,showers_sum&hourly=temperature_2m,weather_code,precipitation_probability,is_day"
         "&temperature_unit=fahrenheit&timezone=" +
         url_encode(tz_iana) + "&forecast_days=4&forecast_hours=15";
}

namespace detail {

inline void fill_geocode_filter(JsonDocument &f) {
  keep(keep_each(f.to<JsonObject>(), "results"),
       {"name", "admin1", "country", "country_code", "latitude", "longitude"});
}

inline void fill_where_filter(JsonDocument &f) {
  keep(f.to<JsonObject>(), {"cityName", "regionName", "countryName", "countryCode", "latitude", "longitude"});
}

inline void fill_forecast_filter(JsonDocument &f) {
  JsonObject root = f.to<JsonObject>();
  keep(root, {"utc_offset_seconds", "elevation"});
  keep(keep_in(root, "current"), {"temperature_2m", "weather_code", "is_day", "apparent_temperature",
                                  "relative_humidity_2m", "wind_speed_10m", "interval", "uv_index", "wind_gusts_10m",
                                  "dew_point_2m", "visibility", "cloud_cover", "pressure_msl", "snowfall",
                                  "snow_depth"});
  keep(keep_in(root, "daily"),
       {"time", "weather_code", "temperature_2m_max", "temperature_2m_min", "sunrise", "sunset",
        "rain_sum", "showers_sum"});
  keep(keep_in(root, "hourly"), {"time", "temperature_2m", "weather_code", "precipitation_probability", "is_day"});
}

// A temperature that could be real, in tenths of a degree. False for a
// missing or absurd one.
inline bool wx_degrees(JsonVariantConst v, int &out) {
  if (!v.is<float>())
    return false;
  float f = v.as<float>() * 10.0f;
  if (!(f > -1500.0f && f < 2000.0f))  // NaN fails too
    return false;
  out = (int) (f < 0 ? f - 0.5f : f + 0.5f);
  return true;
}

// A reading of WxMore's: v times `per`, when v is from lo to hi in its own
// units, else kWxNoFact.
inline int16_t wx_more(JsonVariantConst v, float lo, float hi, float per) {
  const float x = v.is<float>() ? v.as<float>() : NAN;
  return x >= lo && x <= hi ? (int16_t) lroundf(x * per) : kWxNoFact;  // NaN fails too
}
// The furthest a source is believed to see, km. A clear sky's model says more.
constexpr float kWxSightMax = 300.0f;

inline uint8_t wx_code(JsonVariantConst v) {
  int c = v | -1;
  return c >= 0 && c <= 99 ? (uint8_t) c : 255;
}

}  // namespace detail

// Days since 1970-01-01 of a civil date (Howard Hinnant's days_from_civil).
inline int32_t wx_days_from_civil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned) (y - era * 400);
  const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t) doe - 719468;
}

// The years a reply's date may be in. Open-Meteo's are days from the panel's
// own; outside these, the minutes since 1970 of a date and the days after it
// (day * 1440) would no longer fit an int32_t, past the year 6053.
constexpr int kWxYearMin = 1970;
constexpr int kWxYearMax = 2999;

// "2026-11-05" as days since 1970-01-01; 0 when it isn't a date.
inline int32_t wx_days_from_date(const char *date) {
  int t[3];
  if (date == nullptr || scan_counts(date, "422", "--", t) != 3)
    return 0;
  const int y = t[0], m = t[1], d = t[2];
  if (y < kWxYearMin || y > kWxYearMax || m < 1 || m > 12 || d < 1 || d > 31)
    return 0;
  return wx_days_from_civil(y, (unsigned) m, (unsigned) d);
}

// "2026-11-23T17:22" as local minutes since 1970-01-01 (the reply's times
// are the panel's own, its time zone asked for); 0 when it isn't one.
inline int32_t wx_local_minutes(const char *t) {
  int v[5];
  if (t == nullptr || scan_counts(t, "42222", "--T:", v) != 5)
    return 0;
  const int y = v[0], m = v[1], d = v[2], hh = v[3], mm = v[4];
  if (y < kWxYearMin || y > kWxYearMax || m < 1 || m > 12 || d < 1 || d > 31 || hh > 23 || mm > 59)
    return 0;
  return wx_days_from_civil(y, (unsigned) m, (unsigned) d) * 1440 + hh * 60 + mm;
}

// The panel's UTC offset in seconds at an epoch, from its time zone (the
// firmware's utc_offset_at; night.h's NightUtcOffset is the same).
using WxUtcOffset = int32_t (*)(int64_t epoch);

// Open-Meteo's offsets run from -12 to +14 hours.
constexpr int32_t kWxOffsetMaxS = 18 * 3600;

// A reply time (wx_local_minutes) on the panel's clock. Open-Meteo labels
// every time in a reply with one offset, reply_s (utc_offset_seconds), the
// one in force when it answers, so past a daylight saving change its labels
// are an hour off the clock: asked at 11 PM CDT on 10/31, its "03:00" is
// 2 AM CST. With no offset function the label is kept. 0 stays 0.
inline int32_t wx_panel_minutes(int32_t label, int32_t reply_s, WxUtcOffset offset) {
  if (label == 0 || offset == nullptr)
    return label;
  const int64_t epoch = (int64_t) label * 60 - reply_s;
  const int64_t m = (epoch + offset(epoch)) / 60;
  return m > 0 && m <= INT32_MAX ? (int32_t) m : 0;
}

// The day of the week of "2026-10-29", 0 Sunday. 0 for a date that doesn't read.
inline uint8_t weekday_of(const char *date) {
  int v[3];
  if (date == nullptr || scan_counts(date, "422", "--", v) != 3)
    return 0;
  int y = v[0];
  const int m = v[1], d = v[2];
  if (m < 1 || m > 12 || d < 1 || d > 31)
    return 0;
  // Sakamoto's method
  static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3)
    y -= 1;
  return (uint8_t) ((y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7);
}

inline const char *weekday_text(uint8_t wday) {
  static const char *const kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  return kDays[wday % 7];
}

// The place name shown back: "Coppell, Texas" in the US (the state), "Paris,
// France" elsewhere, cut to kPlaceMax bytes.
inline std::string place_text(const std::string &name, const std::string &admin1, const std::string &country,
                              const std::string &country_code) {
  std::string region = country_code == "US" && !admin1.empty() ? admin1 : country;
  std::string text = region.empty() ? name : name + ", " + region;
  return message_clean(utf8_only(text), kPlaceMax, false);
}

// Parses the geocoder's answer. `input` is anything ArduinoJson can read
// from. False when the document isn't the geocoder's; true with an empty name
// when it answered and knows no such place.
template<typename TInput> bool parse_geocode(TInput &input, WxPlace &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_geocode_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(10));
  if (err || !doc.is<JsonObjectConst>())
    return false;
  WxPlace p;
  p.valid = true;
  JsonObjectConst r = doc["results"][0];
  if (!r.isNull()) {
    std::string name = detail::str_or_empty(r["name"]);
    JsonVariantConst lat = r["latitude"], lon = r["longitude"];
    if (!name.empty() && lat.is<float>() && lon.is<float>()) {
      float la = lat.as<float>(), lo = lon.as<float>();
      if (la >= -90.0f && la <= 90.0f && lo >= -180.0f && lo <= 180.0f) {
        p.name = place_text(name, detail::str_or_empty(r["admin1"]), detail::str_or_empty(r["country"]),
                            detail::str_or_empty(r["country_code"]));
        p.lat = la;
        p.lon = lo;
        std::string cc = detail::str_or_empty(r["country_code"]);
        if (cc.size() == 2)
          p.country = cc;
      }
    }
  }
  out = p;
  return true;
}

// Parses where_url's answer into the place the geocoder would have found
// for that town, with town set. False when the document isn't one; true with
// an empty name when it has no town (an address it can't place, 0,0).
template<typename TInput> bool parse_where(TInput &input, WxPlace &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_where_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(10));
  if (err || !doc.is<JsonObjectConst>() || !doc["latitude"].is<float>() || !doc["longitude"].is<float>())
    return false;
  WxPlace p;
  p.valid = true;
  std::string city = detail::str_or_empty(doc["cityName"]);
  std::string cc = detail::str_or_empty(doc["countryCode"]);
  float la = doc["latitude"].as<float>(), lo = doc["longitude"].as<float>();
  const bool nowhere = la == 0.0f && lo == 0.0f;
  if (!city.empty() && !nowhere && la >= -90.0f && la <= 90.0f && lo >= -180.0f && lo <= 180.0f) {
    p.town = town_clean(city);
    p.name = place_text(city, detail::str_or_empty(doc["regionName"]), detail::str_or_empty(doc["countryName"]), cc);
    p.lat = la;
    p.lon = lo;
    if (cc.size() == 2)
      p.country = cc;
  }
  out = p;
  return true;
}

// Whether a height in meters is a place on land: the Dead Sea's shore is at
// -430, the highest town at 5,100. NaN isn't.
inline bool wx_elev_ok(float m) { return m >= -500.0f && m <= 9000.0f; }

// Parses the forecast. False when it lacks the reading now or three days.
// offset, when given, puts the hours and suns on the panel's own clock
// (wx_panel_minutes), so they stay right across a daylight saving change.
template<typename TInput> bool parse_forecast(TInput &input, WxForecast &out, WxUtcOffset offset = nullptr) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_forecast_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(10));
  if (err || !doc.is<JsonObjectConst>())
    return false;
  WxForecast f;
  // A reply without its offset keeps its labels as they are
  JsonVariantConst off = doc["utc_offset_seconds"];
  const int32_t reply_s = off.is<int32_t>() ? off.as<int32_t>() : 0;
  if (!off.is<int32_t>() || reply_s < -kWxOffsetMaxS || reply_s > kWxOffsetMaxS)
    offset = nullptr;
  auto on_clock = [&](JsonVariantConst t) {
    return wx_panel_minutes(wx_local_minutes(t.as<const char *>()), reply_s, offset);
  };
  JsonObjectConst cur = doc["current"];
  if (!detail::wx_degrees(cur["temperature_2m"], f.t10))
    return false;
  f.code = detail::wx_code(cur["weather_code"]);
  f.night = cur["is_day"].is<int>() && cur["is_day"].as<int>() == 0;
  // The page's facts. A reply without them still makes the page, with
  // fewer turns on its line.
  int feel10 = 0;
  if (detail::wx_degrees(cur["apparent_temperature"], feel10))
    f.feel10 = (int16_t) feel10;
  JsonVariantConst hum = cur["relative_humidity_2m"], wind = cur["wind_speed_10m"];
  if (hum.is<float>() && hum.as<float>() >= 0.0f && hum.as<float>() <= 100.0f)
    f.humidity = (int16_t) (hum.as<float>() + 0.5f);
  if (wind.is<float>() && wind.as<float>() >= 0.0f && wind.as<float>() < 500.0f)
    f.wind10 = (int16_t) (wind.as<float>() * 10.0f + 0.5f);
  using detail::wx_more;
  f.more.uv10 = wx_more(cur["uv_index"], 0, 30, 10);
  f.more.gust10 = wx_more(cur["wind_gusts_10m"], 0, 500, 10);
  f.more.dew10 = wx_more(cur["dew_point_2m"], -150, 120, 10);
  f.more.sight = wx_more(cur["visibility"], 0, detail::kWxSightMax * 1000, 0.1f);  // m
  f.more.clouds = wx_more(cur["cloud_cover"], 0, 100, 1);
  f.more.press10 = wx_more(cur["pressure_msl"], 850, 1100, 10);
  // Snowfall is what fell in the reply's last `interval` seconds, in cm
  const float span = cur["interval"] | 0.0f;
  if (span >= 60)
    f.more.snow10 = wx_more(cur["snowfall"], 0, 50 * span / 3600, 100 * 3600 / span);
  f.more.depth = wx_more(cur["snow_depth"], 0, 30, 1000);  // m
  // Its precipitation counts melted snow, so the rain is its two kinds
  const int16_t rain = wx_more(doc["daily"]["rain_sum"][0], 0, 160, 100);
  const int16_t showers = wx_more(doc["daily"]["showers_sum"][0], 0, 160, 100);
  if (rain != kWxNoFact && showers != kWxNoFact)
    f.more.rain100 = rain + showers;
  JsonVariantConst elev = doc["elevation"];
  if (elev.is<float>() && wx_elev_ok(elev.as<float>()))
    f.elev_m = (int16_t) lroundf(elev.as<float>());
  JsonObjectConst daily = doc["daily"];
  JsonArrayConst hi = daily["temperature_2m_max"], lo = daily["temperature_2m_min"], code = daily["weather_code"],
                 time = daily["time"];
  if (hi.size() < 3 || lo.size() < 3)
    return false;
  for (size_t i = 0; i < 4; i++) {
    WxDay &d = i == 0 ? f.today : i < 3 ? f.next[i - 1] : f.later;
    if (!detail::wx_degrees(hi[i], d.hi10) || !detail::wx_degrees(lo[i], d.lo10)) {
      if (i < 3)
        return false;
      d = WxDay{};
      break;
    }
    d.code = detail::wx_code(code[i]);
    d.wday = weekday_of(time[i].as<const char *>());
    f.has_later = i == 3;
  }
  f.day0 = wx_days_from_date(time[0].as<const char *>());
  // The Weather page's hours and suns. A reply without them (an older
  // read's shape) still makes the card.
  JsonArrayConst sr = daily["sunrise"], ss = daily["sunset"];
  for (size_t i = 0; i < kWxSunDays && f.day0 != 0; i++) {
    const int32_t day = (f.day0 + (int32_t) i) * 1440;
    const int32_t rise = on_clock(sr[i]), set = on_clock(ss[i]);
    if (rise >= day && rise < day + 1440)
      f.sunrise[i] = (int16_t) (rise - day);
    if (set >= day && set < day + 1440)
      f.sunset[i] = (int16_t) (set - day);
  }
  JsonObjectConst hourly = doc["hourly"];
  JsonArrayConst ht = hourly["time"], htemp = hourly["temperature_2m"], hcode = hourly["weather_code"],
                 hpop = hourly["precipitation_probability"], hday = hourly["is_day"];
  const int32_t label0 = ht.size() > 0 ? wx_local_minutes(ht[0].as<const char *>()) : 0;
  f.hour0 = wx_panel_minutes(label0, reply_s, offset) / 60;
  int32_t last = -1;
  for (size_t i = 0; f.hour0 != 0 && i < ht.size() && i < kWxHours; i++) {
    // The i-th entry's hour on the panel's clock. Across a change it isn't
    // the i-th: in the fall two entries are 1 AM, and the first is kept; in
    // the spring 2 AM never comes, stays empty and is marked skipped, so the
    // page counts past it (wx_hour_on).
    const int32_t k = wx_panel_minutes(label0 + 60 * (int32_t) i, reply_s, offset) / 60 - f.hour0;
    if (k < 0 || k >= (int32_t) kWxHours || f.hours[k].code != 255)
      continue;
    for (int32_t s = last + 1; last >= 0 && s < k; s++)
      f.hours[s].skipped = true;
    last = k;
    if (k + 1 > f.n_hours)
      f.n_hours = (uint8_t) (k + 1);
    WxHourly &h = f.hours[k];
    int t10 = 0;
    // Each entry is the hour after the one before; one that isn't, or has no
    // temperature, stays empty (code 255).
    if (wx_local_minutes(ht[i].as<const char *>()) / 60 != label0 / 60 + (int32_t) i ||
        !detail::wx_degrees(htemp[i], t10))
      continue;
    h.code = detail::wx_code(hcode[i]);
    h.t10 = (int16_t) t10;
    // Open-Meteo stamps a chance, and a rain, snow or storm code, with the end
    // of the hour it is for ("preceding hour" in its docs), so this hour's are
    // in the next entry. A dry sky's code is the one at its own time.
    if (i + 1 < ht.size() && wx_local_minutes(ht[i + 1].as<const char *>()) / 60 == label0 / 60 + (int32_t) i + 1) {
      const int pop = hpop[i + 1] | -1;
      h.pop = (int8_t) (pop >= 0 && pop <= 100 ? pop : -1);
      const uint8_t next = detail::wx_code(hcode[i + 1]);
      if (next != 255 && h.code != 255 && (next >= kWxWetCode || h.code >= kWxWetCode))
        h.code = next;
    }
    h.night = hday[i].is<int>() && hday[i].as<int>() == 0;
  }
  f.valid = true;
  out = f;
  return true;
}

// After midnight, until the next read lands, the forecast's first day is
// yesterday. Moves it on a day, so today's high and low are today's; drops
// it (valid false) when it is more than a day behind or has no fourth day.
// today is the panel's date in days since 1970-01-01. True when it changed
// the forecast.
inline bool wx_roll_day(WxForecast &f, int32_t today) {
  if (!f.valid || f.day0 == 0 || today <= f.day0)
    return false;
  if (today - f.day0 > 1 || !f.has_later) {
    f.valid = false;
    return true;
  }
  f.today = f.next[0];
  f.next[0] = f.next[1];
  f.next[1] = f.later;
  f.later = WxDay{};
  f.has_later = false;
  for (size_t i = 0; i < kWxSunDays; i++) {
    f.sunrise[i] = i + 1 < kWxSunDays ? f.sunrise[i + 1] : kWxNoSun;
    f.sunset[i] = i + 1 < kWxSunDays ? f.sunset[i + 1] : kWxNoSun;
  }
  f.day0 = today;
  f.more.rain100 = kWxNoFact;  // yesterday's
  return true;
}

// The pressure over the last 3 hours, from the forecasts the panel has read:
// no source is asked for it. Another town or source starts it over.
struct WxPressure {
  static constexpr size_t kKept = 8;
  static constexpr int64_t kEveryS = 25 * 60;
  int64_t at[kKept]{};
  int16_t p10[kKept]{};
  int64_t last{0};  // when the forecast in use was read, kept or not
  uint8_t n{0};
  uint8_t own{0};

  void clear() { this->n = 0; }
  void add(int64_t now, const WxForecast &f) {
    if (now <= 0 || f.more.press10 == kWxNoFact)
      return;
    if (this->n > 0 && (f.own != this->own || now < this->at[this->n - 1]))
      this->n = 0;
    this->own = f.own;
    this->last = now;
    if (this->n > 0 && now - this->at[this->n - 1] < kEveryS)
      return;
    if (this->n == kKept) {
      this->n--;
      for (size_t i = 0; i < this->n; i++) {
        this->at[i] = this->at[i + 1];
        this->p10[i] = this->p10[i + 1];
      }
    }
    this->at[this->n] = now;
    this->p10[this->n++] = f.more.press10;
  }
  // Tenths of a hPa it went up in about the 3 hours before the last reading;
  // kWxNoFact with no reading from then. Reads that fail add nothing, so one
  // old reading is never compared with itself.
  int16_t trend(const WxForecast &f) const {
    constexpr int32_t kBack = 3 * 3600, kOff = 40 * 60;
    if (f.more.press10 == kWxNoFact || f.own != this->own)
      return kWxNoFact;
    int32_t best = kOff + 1;
    int16_t went = kWxNoFact;
    for (size_t i = 0; i < this->n; i++) {
      const int32_t far = std::abs((int32_t) (this->last - this->at[i]) - kBack);
      if (far < best) {
        best = far;
        went = (int16_t) (f.more.press10 - this->p10[i]);
      }
    }
    return went;
  }
};

// The firmware's entry points, reading the HTTP reply straight from the
// socket (byte_source.h). They are compiled once, in espn_parse.cpp:
// instantiated in gameday.cpp, their literal pools landed out of reach of
// their code and the link failed.
bool parse_geocode_from(ByteSource &input, WxPlace &out);
bool parse_where_from(ByteSource &input, WxPlace &out);
bool parse_forecast_from(ByteSource &input, WxForecast &out, WxUtcOffset offset = nullptr);

// ---- The kickoff forecast ------------------------------------------------------

// Open-Meteo forecasts 16 days out and refuses an hour past that, so a game
// further off gets its forecast once it comes this close.
constexpr int64_t kWxKickAheadS = 15 * 86400;
// One read per game every three hours; a forecast past twice that is no
// longer shown.
constexpr uint32_t kWxKickReadMs = 3 * 60 * 60 * 1000;
constexpr uint32_t kWxKickStaleMs = 2 * kWxKickReadMs;
// A weather read starts only when the next ESPN read is at least this far off:
// the HTTP client's 20 s timeout and some room, so a read that hangs to its
// end still finishes before ESPN's turn.
constexpr uint32_t kWxEspnGapMs = 25 * 1000;

// The Weather Service can move a location to another square, so the lookup
// is made again this often.
constexpr uint32_t kNwsGridMs = 7u * 24 * 60 * 60 * 1000;
constexpr size_t kNwsOfficeMax = 4;
// Its hourly forecast reaches 156 hours from the hour it was made, which can
// be a few hours back. Open-Meteo has the kickoffs past this.
constexpr int64_t kNwsKickAheadS = 150 * 3600;

// A location's forecast office and square, "FWD" 89,104.
struct NwsGrid {
  char office[kNwsOfficeMax + 1]{};
  uint16_t x{0}, y{0};
};

// The forecast for one hour at the venue.
struct WxHour {
  bool valid{false};
  int t10{0};  // tenths of a degree F
  uint8_t code{0};
  bool night{false};
  bool nws{false};  // the National Weather Service's (nws.h), not Open-Meteo's
};

// The venues looked up lately, so the next poll's forecast needs no lookup,
// and the kickoff forecasts read lately, each for its event, kickoff and
// venue, so a game moved to another hour or place reads again. The oldest
// goes when they are full, so there is one for each favorite: with fewer,
// cards that take turns push each other out and every turn reads again.
constexpr size_t kWxKickCache = 16;
struct WxKicks {
  struct Slot {
    PsString event;  // "" for an empty slot
    int64_t kickoff{0};
    PsString place;
    WxHour hour;
    uint32_t read_ms{0};  // millis() of its last good read
  };
  struct Venue {
    PsString place;     // as ESPN wrote it, "Evanston, IL"; "" for an empty slot
    bool found{false};  // false: Open-Meteo knows no such place
    float lat{0}, lon{0};
    // In the US, where the National Weather Service has the hour (nws.h)
    bool us{false};
    bool grid_known{false};
    NwsGrid grid;
    uint32_t grid_ms{0};
    uint32_t nws_fail_ms{0};  // its last failure, 0 for none: Open-Meteo has the reads until the next one is due
  };
  std::array<Slot, kWxKickCache> slots;
  std::array<Venue, kWxKickCache> venues;
  uint8_t slot_next{0}, venue_next{0};

  const Venue *venue(const std::string &place) const {
    for (const auto &v : venues)
      if (!v.place.empty() && v.place == place.c_str())
        return &v;
    return nullptr;
  }
  const Slot *slot(const std::string &event, int64_t kickoff, const std::string &place) const {
    for (const auto &k : slots)
      if (!k.event.empty() && k.event == event.c_str() && k.kickoff == kickoff && k.place == place.c_str())
        return &k;
    return nullptr;
  }
  const Venue &put_venue(const std::string &place, bool found, float lat, float lon, bool us) {
    Venue &v = venues[venue_next];
    venue_next = (uint8_t) ((venue_next + 1) % venues.size());
    v.place = place.c_str();
    v.found = found;
    v.lat = lat;
    v.lon = lon;
    v.us = us;
    v.grid_known = false;
    v.nws_fail_ms = 0;
    return v;
  }
  // Into the game's own slot, else the oldest one.
  const Slot *put_slot(const std::string &event, int64_t kickoff, const std::string &place, const WxHour &hour,
                       uint32_t now) {
    Slot *k = const_cast<Slot *>(slot(event, kickoff, place));
    if (k == nullptr) {
      k = &slots[slot_next];
      slot_next = (uint8_t) ((slot_next + 1) % slots.size());
    }
    k->event = event.c_str();
    k->kickoff = kickoff;
    k->place = place.c_str();
    k->hour = hour;
    k->read_ms = now;
    return k;
  }
  // The Weather Service's square for the venue, or its failure. A 404 or a
  // server error can be a square it moved, so that one is looked up again.
  void put_grid(const std::string &place, const NwsGrid &grid, uint32_t now) {
    if (Venue *v = const_cast<Venue *>(venue(place)); v != nullptr) {
      v->grid = grid;
      v->grid_known = true;
      v->grid_ms = now;
    }
  }
  void nws_failed(const std::string &place, int http_status, uint32_t now) {
    if (Venue *v = const_cast<Venue *>(venue(place)); v != nullptr) {
      v->nws_fail_ms = now == 0 ? 1 : now;
      if (http_status == 404 || http_status >= 500)
        v->grid_known = false;
    }
  }
  // What the game's forecast needs read now: 3 its venue's place, 4 its hour
  // from Open-Meteo, 9 the venue's Weather Service square, 10 its hour from
  // there, 0 nothing. t is the time now, as an epoch.
  uint8_t due(const std::string &event, int64_t kickoff, const std::string &place, uint32_t now, int64_t t) const {
    const Venue *v = venue(place);
    if (v != nullptr && !v->found)
      return 0;  // Open-Meteo knows no such place
    const Slot *k = slot(event, kickoff, place);
    if (k != nullptr && now - k->read_ms < kWxKickReadMs)
      return 0;
    if (v == nullptr)
      return 3;
    if (!v->us || kickoff - t > kNwsKickAheadS || (v->nws_fail_ms != 0 && now - v->nws_fail_ms < kWxKickReadMs))
      return 4;
    return v->grid_known && now - v->grid_ms < kNwsGridMs ? 10 : 9;
  }
};

// A moment as a calendar date and hour, in UTC (civil_from_days, so no
// gmtime_r is needed on any host).
struct WxCivil {
  long long year;
  unsigned month, day;
  int hour;
};
inline WxCivil wx_civil(int64_t epoch) {
  int64_t days = epoch >= 0 ? epoch / 86400 : (epoch - 86399) / 86400;
  WxCivil c{};
  c.hour = (int) ((epoch - days * 86400) / 3600);
  days += 719468;
  const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
  const unsigned doe = (unsigned) (days - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  c.day = doy - (153 * mp + 2) / 5 + 1;
  c.month = mp < 10 ? mp + 3 : mp - 9;
  c.year = (long long) yoe + era * 400 + (c.month <= 2);
  return c;
}

// One hour, the kickoff's, in UTC: "2026-11-02T01:00".
inline std::string wx_utc_hour(int64_t epoch) {
  const WxCivil c = wx_civil(epoch);
  char buf[48];
  snprintf(buf, sizeof(buf), "%04lld-%02u-%02uT%02d:00", c.year, c.month, c.day, c.hour);
  return buf;
}

inline std::string hour_url(float lat, float lon, int64_t epoch) {
  char buf[64];
  snprintf(buf, sizeof(buf), "latitude=%.4f&longitude=%.4f", (double) lat, (double) lon);
  const std::string h = wx_utc_hour(epoch);
  return std::string("https://api.open-meteo.com/v1/forecast?") + buf +
         "&hourly=temperature_2m,weather_code,is_day&temperature_unit=fahrenheit&timezone=GMT&start_hour=" + h +
         "&end_hour=" + h;
}

namespace detail {

inline void fill_hour_filter(JsonDocument &f) {
  keep(keep_in(f.to<JsonObject>(), "hourly"), {"temperature_2m", "weather_code", "is_day"});
}

}  // namespace detail

// Parses the hour's forecast. False with no reading for it (an hour past what
// Open-Meteo forecasts answers {"error":true}).
template<typename TInput> bool parse_hour(TInput &input, WxHour &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_hour_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(10));
  if (err || !doc.is<JsonObjectConst>())
    return false;
  WxHour w;
  JsonObjectConst hourly = doc["hourly"];
  if (!detail::wx_degrees(hourly["temperature_2m"][0], w.t10))
    return false;
  w.code = detail::wx_code(hourly["weather_code"][0]);
  if (w.code == 255)
    return false;
  JsonVariantConst day = hourly["is_day"][0];
  w.night = day.is<int>() && day.as<int>() == 0;
  w.valid = true;
  out = w;
  return true;
}
bool parse_hour_from(ByteSource &input, WxHour &out);

// Whether the next game gets a forecast of the panel's own: before the start
// with a real kickoff time, in a sport played outside (football, baseball,
// soccer), not indoors (indoor 1; -1 is a venue that doesn't say), with no
// forecast from ESPN, a city to look up, and a kickoff close enough for
// Open-Meteo, or under an hour gone.
inline bool wx_kick_wanted(bool pre, bool outdoor_sport, int8_t indoor, bool espn_has, const std::string &place,
                           int64_t kickoff, int64_t now) {
  if (!pre || !outdoor_sport || indoor == 1 || espn_has || place.empty() || kickoff <= 0 || now <= 0)
    return false;
  return kickoff > now - 3600 && kickoff - now <= kWxKickAheadS;
}

// The icon for a WMO weather code. Clear skies at night get the moon.
inline WxIcon wx_icon(uint8_t code, bool night) {
  if (code <= 1)
    return night ? WxIcon::MOON : WxIcon::SUN;
  if (code == 2)
    return WxIcon::PART;
  if (code == 3)
    return WxIcon::CLOUD;
  if (code == 45 || code == 48)
    return WxIcon::FOG;
  if (code >= 51 && code <= 67)
    return WxIcon::RAIN;
  if (code >= 71 && code <= 77)
    return WxIcon::SNOW;
  if (code >= 80 && code <= 82)
    return WxIcon::RAIN;
  if (code == 85 || code == 86)
    return WxIcon::SNOW;
  if (code >= 95 && code <= 99)
    return WxIcon::STORM;
  return WxIcon::CLOUD;
}

// The words under the temperature. At most 12 characters, so they fit a
// single panel in its smallest font; the wide board gets the longer form.
inline const char *wx_words(uint8_t code, bool wide) {
  switch (code) {
    case 0:
      return "Clear";
    case 1:
      return "Mostly clear";
    case 2:
      return wide ? "Partly cloudy" : "Some clouds";
    case 3:
      return "Cloudy";
    case 45:
    case 48:
      return "Fog";
    case 51:
    case 53:
    case 55:
      return "Drizzle";
    case 56:
    case 57:
      return wide ? "Freezing drizzle" : "Icy drizzle";
    case 61:
    case 63:
    case 65:
      return "Rain";
    case 66:
    case 67:
      return wide ? "Freezing rain" : "Icy rain";
    case 71:
    case 73:
    case 75:
    case 77:
      return "Snow";
    case 80:
    case 81:
    case 82:
      return "Showers";
    case 85:
    case 86:
      return "Snow showers";
    case 95:
    case 96:
    case 97:
    case 99:
      return "Storms";
    default:
      return "";
  }
}

// "71°" (the degree sign in UTF-8, which the panel's fonts have)
inline std::string wx_temp_text(int t) { return std::to_string(t) + "\xC2\xB0"; }

// "80/66" for a day's high and low
inline std::string wx_hilo_text(int hi, int lo) { return std::to_string(hi) + "/" + std::to_string(lo); }

// What a page with no town says: where to set one, by the device page's
// address when it fits, so nobody has to know what "the device page" is.
inline void wx_town_ask(char *out, size_t n, const char *addr) {
  if (addr != nullptr && addr[0] != '\0' && (size_t) snprintf(out, n, "Pick your town at %s", addr) < n)
    return;
  snprintf(out, n, "Set your town on the device page");
}

// The status a failed weather read keeps for the card and the device page.
// 200 there means Open-Meteo answered (for a lookup, that it knows no such
// place), so an answer that came back 200 but didn't parse (cut off, a
// proxy's page) keeps 0, no answer, as a read given up on does.
inline int wx_failed_status(int http_status) { return http_status == 200 ? 0 : http_status; }

// What the card says when it has no forecast to draw: with no town set, or a
// town the geocoder didn't know. "" when it has a forecast, or nothing to say.
inline std::string wx_card_text(bool on, const std::string &town, bool lookup_answered, bool found) {
  if (!on)
    return "";
  if (town.empty())
    return "Set a town on the device page";
  if (lookup_answered && !found)
    return "Town not found";
  return "";
}

// Whether the card has a turn: on, and either words to say (wx_card_text) or
// a forecast read within kWxFreshMs. read_ago_ms is millis() since the last
// good read, with 0 for none yet.
inline bool wx_card_ready(bool on, const std::string &town, bool lookup_answered, bool found, bool forecast,
                          uint32_t read_ago_ms, bool ever_read) {
  if (!on)
    return false;
  if (!wx_card_text(on, town, lookup_answered, found).empty())
    return true;
  return forecast && ever_read && read_ago_ms < kWxFreshMs;
}

// ---- Degrees F or C ---------------------------------------------------------

// The wxunit setting: auto (the town's country, else the time zone), F or C.
constexpr uint8_t kWxUnitAuto = 0, kWxUnitF = 1, kWxUnitC = 2;

// The wxline setting, the Weather page's bottom line (weather_page.h): the
// facts take turns, or the line stays on one. Saved by number.
enum class WxHold : uint8_t { TURNS, HILO, RAIN_WIND, HOURS, HUMIDITY, SUN };
constexpr uint8_t kWxHolds = 6;
// A saved number this firmware doesn't know takes turns.
inline WxHold wx_hold_from_stored(uint8_t v) { return v < kWxHolds ? (WxHold) v : WxHold::TURNS; }

// The wxlook setting, the Weather page's look (weather_page.h), numbered as
// the Flights page's fllook is: 0 the looks take turns, a different one each
// time the page comes up, then one number per look: 1 the sky, 2 the big
// picture, 3 the day ahead, 4 the posters.
enum class WxLook : uint8_t { SKY, BIG, DAY, POSTERS };
constexpr uint8_t kWxLooks = 4;                   // the looks, all in the turns
constexpr uint8_t kWxLookPicks = kWxLooks + 1;    // and taking turns
constexpr uint8_t kWxLookTurns = 0, kWxLookSky = 1;
constexpr uint8_t kWxLookDefault = kWxLookSky;
// Saved as the pick plus one, so a panel nobody picked a look on (0, the
// spare byte it had before the setting) keeps following kWxLookDefault, and a
// saved number this firmware doesn't know (a later look) gets it too.
inline uint8_t wx_look_from_stored(uint8_t v) {
  return v >= 1 && v <= kWxLookPicks ? (uint8_t) (v - 1) : kWxLookDefault;
}
// The look up now: the one picked, or in turns the `turn`th.
inline WxLook wx_look_now(uint8_t pick, uint8_t turn) {
  if (pick >= 1 && pick < kWxLookPicks)
    return (WxLook) (pick - 1);
  return (WxLook) (turn % kWxLooks);
}

// Places that read Fahrenheit: the US and its territories, and a few others.
inline bool wx_country_f(const std::string &cc) {
  static const char *const kF[] = {"US", "PR", "GU", "VI", "AS", "MP", "UM", "LR", "BS", "BZ", "KY", "PW", "FM", "MH"};
  for (const char *c : kF)
    if (cc == c)
      return true;
  return false;
}

// The panel's US time zones (timezones.h): Fahrenheit when no town says
// otherwise.
inline bool wx_tz_f(const char *iana) {
  if (iana == nullptr)
    return true;
  static const char *const kF[] = {"America/New_York", "America/Chicago",   "America/Denver",  "America/Phoenix",
                                   "America/Los_Angeles", "America/Anchorage", "Pacific/Honolulu"};
  for (const char *z : kF)
    if (strcmp(iana, z) == 0)
      return true;
  return false;
}

// F or C, for the setting, the town's country ("" when the town isn't known
// or was looked up before the panel kept it) and the panel's time zone.
inline bool wx_fahrenheit(uint8_t unit, const std::string &country, const char *tz_iana) {
  if (unit == kWxUnitF)
    return true;
  if (unit == kWxUnitC)
    return false;
  return country.empty() ? wx_tz_f(tz_iana) : wx_country_f(country);
}

// Tenths of a degree F as whole degrees in the unit shown, rounded half away
// from zero.
inline int wx_deg(int t10, bool fahrenheit) {
  // C in tenths of tenths: (F - 32) * 5 / 9, times 100
  long v = fahrenheit ? (long) t10 * 10 : ((long) t10 - 320) * 500 / 9 / 10;
  return (int) (v < 0 ? (v - 50) / 100 : (v + 50) / 100);
}

// "54F", the ticker's way of writing it, as ESPN writes its forecast.
inline std::string wx_ticker_temp(int t10, bool fahrenheit) {
  return std::to_string(wx_deg(t10, fahrenheit)) + (fahrenheit ? "F" : "C");
}

// The ticker's forecast: "54F Clear", or the temperature alone with no words.
inline std::string wx_ticker_text(int t10, bool fahrenheit, const std::string &words) {
  std::string t = wx_ticker_temp(t10, fahrenheit);
  return words.empty() ? t : t + " " + words;
}

// The words of ESPN's forecast text ("54F Clear" is "Clear"), "" without any.
inline std::string espn_wx_words(const std::string &espn_text) {
  size_t sp = espn_text.find(' ');
  return sp == std::string::npos ? std::string() : espn_text.substr(sp + 1);
}

// ---- Icons for ESPN's forecast ------------------------------------------------

// ESPN's event forecast comes from AccuWeather, whose icon number rides in
// one of its two fields ("1" Sunny, "33" Clear at night). kWxIconNone for a
// number it doesn't have.
inline uint8_t accu_icon(int id) {
  switch (id) {
    case 1:
    case 2:
    case 5:
    case 30:
    case 31:
      return (uint8_t) WxIcon::SUN;
    case 3:
    case 4:
    case 35:
    case 36:
      return (uint8_t) WxIcon::PART;
    case 6:
    case 7:
    case 8:
    case 32:
    case 38:
      return (uint8_t) WxIcon::CLOUD;
    case 11:
      return (uint8_t) WxIcon::FOG;
    case 12:
    case 13:
    case 14:
    case 18:
    case 26:
    case 39:
    case 40:
      return (uint8_t) WxIcon::RAIN;
    case 15:
    case 16:
    case 17:
    case 41:
    case 42:
      return (uint8_t) WxIcon::STORM;
    case 19:
    case 20:
    case 21:
    case 22:
    case 23:
    case 24:
    case 25:
    case 29:
    case 43:
    case 44:
      return (uint8_t) WxIcon::SNOW;
    case 33:
    case 34:
    case 37:
      return (uint8_t) WxIcon::MOON;
    default:
      return kWxIconNone;
  }
}

// The icon for words like "Mostly sunny" or "Chance of a t-storm", for a
// forecast that carries no number. kWxIconNone when nothing matches.
inline uint8_t words_icon(const std::string &words) {
  std::string w;
  for (char c : words)
    w += (char) (c >= 'A' && c <= 'Z' ? c + 32 : c);
  auto has = [&](const char *k) { return w.find(k) != std::string::npos; };
  if (has("storm") || has("thunder"))
    return (uint8_t) WxIcon::STORM;
  if (has("snow") || has("flurr") || has("sleet") || has(" ice") || w.rfind("ice", 0) == 0)
    return (uint8_t) WxIcon::SNOW;
  if (has("rain") || has("shower") || has("drizzle"))
    return (uint8_t) WxIcon::RAIN;
  if (has("fog") || has("mist"))
    return (uint8_t) WxIcon::FOG;
  if (has("partly") || has("intermittent"))
    return (uint8_t) WxIcon::PART;
  if (has("cloud") || has("overcast") || has("dreary"))
    return (uint8_t) WxIcon::CLOUD;
  if (has("sun") || has("clear") || has("fair") || has("haz") || has("hot"))
    return (uint8_t) WxIcon::SUN;
  return kWxIconNone;
}

// The icon of ESPN's forecast: from AccuWeather's number when the forecast
// has one, else from the words.
inline uint8_t espn_wx_icon(int accu, const std::string &words) {
  uint8_t i = accu_icon(accu);
  return i != kWxIconNone ? i : words_icon(words);
}

// A sun at a kickoff after dark is the moon, and the other way round: ESPN's
// number is for the hour it was read, not always the kickoff's.
inline uint8_t wx_icon_at(uint8_t icon, bool night) {
  if (night && icon == (uint8_t) WxIcon::SUN)
    return (uint8_t) WxIcon::MOON;
  if (!night && icon == (uint8_t) WxIcon::MOON)
    return (uint8_t) WxIcon::SUN;
  return icon;
}

// Where a US venue is, to the degree: about the middle of its state's
// stadiums, from the state in its place ("Green Bay, WI", "San Diego,
// California"). A stadium far from the middle of a big state, like El Paso,
// can be half an hour off. False for a place outside the US or one it can't
// tell.
inline bool wx_state_spot(const std::string &place, float &lat, float &lon) {
  struct St {
    const char *ab, *name;
    uint8_t north, west;
  };
  static const St kStates[] = {
      {"AL", "Alabama", 33, 87}, {"AK", "Alaska", 61, 150}, {"AZ", "Arizona", 33, 112},
      {"AR", "Arkansas", 36, 93}, {"CA", "California", 35, 119}, {"CO", "Colorado", 40, 105},
      {"CT", "Connecticut", 42, 73}, {"DE", "Delaware", 39, 75}, {"DC", "District of Columbia", 39, 77},
      {"FL", "Florida", 28, 82}, {"GA", "Georgia", 33, 84}, {"HI", "Hawaii", 21, 158}, {"ID", "Idaho", 44, 116},
      {"IL", "Illinois", 41, 88}, {"IN", "Indiana", 40, 86}, {"IA", "Iowa", 42, 93}, {"KS", "Kansas", 39, 96},
      {"KY", "Kentucky", 38, 85}, {"LA", "Louisiana", 30, 91}, {"ME", "Maine", 44, 70},
      {"MD", "Maryland", 39, 77}, {"MA", "Massachusetts", 42, 71}, {"MI", "Michigan", 42, 84},
      {"MN", "Minnesota", 45, 93}, {"MS", "Mississippi", 33, 89}, {"MO", "Missouri", 39, 92},
      {"MT", "Montana", 46, 112}, {"NE", "Nebraska", 41, 97}, {"NV", "Nevada", 37, 116},
      {"NH", "New Hampshire", 43, 71}, {"NJ", "New Jersey", 41, 74}, {"NM", "New Mexico", 35, 107},
      {"NY", "New York", 42, 75}, {"NC", "North Carolina", 36, 80}, {"ND", "North Dakota", 47, 97},
      {"OH", "Ohio", 40, 83}, {"OK", "Oklahoma", 36, 97}, {"OR", "Oregon", 45, 123},
      {"PA", "Pennsylvania", 40, 77}, {"RI", "Rhode Island", 42, 71}, {"SC", "South Carolina", 34, 81},
      {"SD", "South Dakota", 44, 97}, {"TN", "Tennessee", 36, 86}, {"TX", "Texas", 31, 97},
      {"UT", "Utah", 41, 112}, {"VT", "Vermont", 44, 73}, {"VA", "Virginia", 38, 78},
      {"WA", "Washington", 47, 122}, {"WV", "West Virginia", 39, 81}, {"WI", "Wisconsin", 44, 89},
      {"WY", "Wyoming", 41, 106},
  };
  size_t comma = place.rfind(", ");
  if (comma == std::string::npos)
    return false;
  const std::string st = place.substr(comma + 2);
  for (const auto &s : kStates) {
    if (st == s.ab || st == s.name) {
      lat = s.north;
      lon = -(float) s.west;
      return true;
    }
  }
  return false;
}

// Whether the sun has set at a spot (its upper edge is under the horizon), as
// Open-Meteo's is_day has it. The Astronomical Almanac's low precision sun,
// with the equation of time for the hour angle.
inline bool wx_sun_down(int64_t t, float lat, float lon) {
  constexpr float kRad = 3.14159265f / 180.0f;
  const float d = (float) (t - 946728000) / 86400.0f;  // days since noon UTC on 2000-01-01
  const float g = (357.529f + 0.98560028f * d) * kRad;
  const float l = (280.459f + 0.98564736f * d + 1.915f * sinf(g) + 0.020f * sinf(2 * g)) * kRad;
  const float eot = -1.915f * sinf(g) - 0.020f * sinf(2 * g) + 2.466f * sinf(2 * l) - 0.053f * sinf(4 * l);
  const float sin_dec = 0.39777f * sinf(l);
  const float cos_dec = sqrtf(1 - sin_dec * sin_dec);
  const float hour = ((float) (t % 86400) / 240.0f - 180.0f + lon + eot) * kRad;
  const float sin_up = sinf(lat * kRad) * sin_dec + cosf(lat * kRad) * cos_dec * cosf(hour);
  return sin_up < -0.01454f;  // 0.833 degrees under
}

// Whether the sun is down at a kickoff at a US venue: 1 down, 0 up, -1 when
// the venue's state isn't known.
inline int wx_venue_dark(int64_t kickoff, const std::string &place) {
  float lat, lon;
  if (kickoff <= 0 || !wx_state_spot(place, lat, lon))
    return -1;
  return wx_sun_down(kickoff, lat, lon) ? 1 : 0;
}

// ---- Whose weather -------------------------------------------------------------

// The owner's pick (wxsrc). The usual sources need no key.
enum WxSrc : uint8_t { kWxSrcUsual = 0, kWxSrcPirate = 1, kWxSrcTomorrow = 2, kWxSrcs = 3 };

// ---- When a weather read may start --------------------------------------------

// The ms until a read last made at last_ms, every interval_ms, is due: 0 when
// it is due now or was never made.
inline uint32_t wx_due_in_ms(uint32_t last_ms, uint32_t interval_ms, uint32_t now) {
  if (last_ms == 0)
    return 0;
  uint32_t age = now - last_ms;
  return age >= interval_ms ? 0 : interval_ms - age;
}

// A favorite's next schedule read (Favorite teams mode re-reads one every
// schedule_ms, or after retry_ms while it has none): the ms until it's due.
inline uint32_t wx_fav_read_in_ms(bool missing, uint32_t fetched_ms, uint32_t now, uint32_t retry_ms,
                                  uint32_t schedule_ms) {
  if (missing && fetched_ms == 0)
    return 0;
  return wx_due_in_ms(fetched_ms, missing ? retry_ms : schedule_ms, now);
}

// A weather read starts only when the next ESPN read is this far off or more.
inline bool wx_gap_ok(uint32_t espn_quiet_ms) { return espn_quiet_ms >= kWxEspnGapMs; }

// Whether a weather read starts now. A forecast waits for the gap
// (gap_ok: a picked page, or no board read waiting after a settings change
// and the next ESPN read kWxEspnGapMs off). A new town's reads go without
// the gap (now: its lookup, then its first forecast): a live game reads ESPN
// every 10 s and never leaves one, and setup's Where's home needs the place
// and its weather while the game plays. They still run between ESPN reads,
// never beside one, so at most the next poll waits for each, and they let
// the board's read after a settings change go first (side_wait).
inline bool wx_read_may_start(bool gap_ok, bool side_wait, bool now) { return gap_ok || (now && !side_wait); }

// Whether a game the panel follows being live holds the forecast read back
// until it ends. It does, except with a page that shows the weather on screen
// (page_up: the Weather page, whose bottom row has the score, or the Clock
// with its weather) and for a place's first forecast (first: none read since
// the town was found, or since boot), which goes between two polls the way
// the town's lookup does.
inline bool wx_live_holds(bool live, bool page_up, bool first) { return live && !page_up && !first; }

}  // namespace espn
