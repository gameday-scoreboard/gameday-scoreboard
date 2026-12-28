// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The forecast from Pirate Weather (pirateweather.net), for an owner who picks
// it and adds a key from a free account of their own. One read fills the whole
// forecast (weather.h WxForecast): the weather now, the hours, the days and
// the suns. While it fails, the panel reads its usual sources instead.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <algorithm>

#include "json_filter.h"
#include "poll_timing.h"
#include "weather.h"

namespace espn {

// The key goes in a header (apikey), never here: ESPHome logs the address of a
// read that fails. "panel" stands where the address would have it.
inline std::string pirate_url(float lat, float lon) {
  char buf[128];
  snprintf(buf, sizeof(buf),
           "https://api.pirateweather.net/forecast/panel/%.4f,%.4f?units=us&exclude=minutely,alerts,flags", (double) lat,
           (double) lon);
  return buf;
}

// Its icon as the WMO code the panel draws. Wind, none and a word the panel
// doesn't know say nothing about the sky, so the cloud cover (0 to 1) does,
// with Pirate Weather's own steps; 255 without either.
inline uint8_t pirate_code(const char *icon, float cloud) {
  static const struct {
    const char *word;
    uint8_t code;
  } kIcons[] = {{"clear", 0}, {"partly-cloudy", 2}, {"cloudy", 3},        {"fog", 45}, {"rain", 63},
                {"sleet", 66}, {"snow", 73},        {"thunderstorm", 95}, {"hail", 96}};
  for (const auto &k : kIcons)
    if (icon != nullptr && strncmp(icon, k.word, strlen(k.word)) == 0)
      return k.code;
  if (!(cloud >= 0.0f && cloud <= 1.0f))
    return 255;
  return cloud > 0.875f ? 3 : cloud > 0.375f ? 2 : 0;
}

namespace detail {

inline void fill_pirate_filter(JsonDocument &f) {
  JsonObject root = f.to<JsonObject>();
  keep(root, {"offset", "elevation"});
  keep(keep_in(root, "currently"),
       {"time", "icon", "cloudCover", "temperature", "apparentTemperature", "humidity", "windSpeed"});
  keep(keep_each(keep_in(root, "hourly"), "data"), {"time", "icon", "cloudCover", "temperature", "precipProbability"});
  keep(keep_each(keep_in(root, "daily"), "data"),
       {"time", "icon", "cloudCover", "temperatureHigh", "temperatureLow", "sunriseTime", "sunsetTime"});
}

inline uint8_t pirate_sky(JsonObjectConst o) { return pirate_code(o["icon"], o["cloudCover"] | -1.0f); }

// Its times are epochs; this is one on the panel's clock, as minutes since
// 1970-01-01, or 0 when it isn't a time.
inline int32_t pirate_minutes(JsonVariantConst t, WxUtcOffset offset) {
  const int64_t at = t | (int64_t) 0;
  if (at <= 0 || at > 32503680000LL)  // the year 3000
    return 0;
  return (int32_t) ((at + offset(at)) / 60);
}

}  // namespace detail

// Parses the reply. False when it lacks the reading now or three days. A
// value Pirate Weather has no data for is -999, out of range here. The high is
// the day's from 6 AM to 6 PM and the low is that night's, as the National
// Weather Service has them. `at` is the panel's clock: the days before its date,
// which a town behind it still has, are passed over. A forecast that began with
// one would be moved on (wx_roll_day) and read again at once, without end.
template<typename TInput>
bool parse_pirate(TInput &input, float lat, float lon, int64_t at, WxForecast &out, WxUtcOffset offset) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_pirate_filter(filter);
  JsonDocument doc(detail::json_allocator());
  if (deserializeJson(doc, input, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(10)))
    return false;
  WxForecast f;
  f.own = kWxSrcPirate;
  JsonObjectConst cur = doc["currently"];
  const int64_t now = cur["time"] | (int64_t) 0;
  if (!detail::wx_degrees(cur["temperature"], f.t10) || detail::pirate_minutes(cur["time"], offset) == 0)
    return false;
  f.code = detail::pirate_sky(cur);
  f.night = wx_sun_down(now, lat, lon);
  int feel10 = 0;
  if (detail::wx_degrees(cur["apparentTemperature"], feel10))
    f.feel10 = (int16_t) feel10;
  const float hum = cur["humidity"] | -1.0f, wind = cur["windSpeed"] | -1.0f;
  if (hum >= 0.0f && hum <= 1.0f)
    f.humidity = (int16_t) (hum * 100.0f + 0.5f);
  if (wind >= 0.0f && wind < 300.0f)
    f.wind10 = (int16_t) (wind * 16.09344f + 0.5f);  // mph

  JsonVariantConst elev = doc["elevation"];  // in feet with units=us
  if (elev.is<float>() && wx_elev_ok(elev.as<float>() * 0.3048f))
    f.elev_m = (int16_t) lroundf(elev.as<float>() * 0.3048f);

  // Each day starts at the town's own midnight, which is an hour off the
  // reply's offset past a daylight saving change, so the date is read at noon.
  const float town_h = doc["offset"] | 0.0f;
  if (!(town_h >= -14.0f && town_h <= 14.0f))
    return false;
  auto date_of = [&](JsonObjectConst r) {
    if (detail::pirate_minutes(r["time"], offset) == 0)
      return (int32_t) 0;
    return (int32_t) (((r["time"] | (int64_t) 0) + 12 * 3600 + (int64_t) (town_h * 3600.0f)) / 86400);
  };
  const int32_t today = (int32_t) ((at + offset(at)) / 86400);
  JsonArrayConst days = doc["daily"]["data"];
  size_t past = 0;
  while (past < days.size() && date_of(days[past]) < today)
    past++;
  for (size_t i = 0; i < 4; i++) {
    JsonObjectConst r = days[past + i];
    WxDay &d = i == 0 ? f.today : i < 3 ? f.next[i - 1] : f.later;
    const int32_t date = date_of(r);
    if (date == 0 || (i > 0 && date != f.day0 + (int32_t) i) || !detail::wx_degrees(r["temperatureHigh"], d.hi10) ||
        !detail::wx_degrees(r["temperatureLow"], d.lo10)) {
      if (i < 3)
        return false;
      d = WxDay{};
      break;
    }
    if (i == 0)
      f.day0 = date;
    d.code = detail::pirate_sky(r);
    d.wday = (uint8_t) ((date + 4) % 7);  // 1970-01-01 was a Thursday
    f.has_later = i == 3;
    const int32_t rise = detail::pirate_minutes(r["sunriseTime"], offset) - date * 1440;
    const int32_t set = detail::pirate_minutes(r["sunsetTime"], offset) - date * 1440;
    if (rise >= 0 && rise < 1440)
      f.sunrise[i] = (int16_t) rise;
    if (set >= 0 && set < 1440)
      f.sunset[i] = (int16_t) set;
  }
  // The numbers side by side agree, as with a station's report.
  f.today.hi10 = std::max(f.today.hi10, f.t10);
  f.today.lo10 = std::min(f.today.lo10, f.t10);

  // The hours, on the panel's clock. In the fall two are 1 AM and the first is
  // kept; in the spring 2 AM never comes and is marked skipped (wx_hour_on).
  JsonArrayConst hours = doc["hourly"]["data"];
  f.hour0 = detail::pirate_minutes(hours[0]["time"], offset) / 60;
  int32_t last = -1;
  for (JsonObjectConst r : hours) {
    const int64_t at = r["time"] | (int64_t) 0;
    const int32_t minutes = detail::pirate_minutes(r["time"], offset);
    const int32_t k = minutes / 60 - f.hour0;
    if (f.hour0 == 0 || minutes == 0 || k >= (int32_t) kWxHours)
      break;
    if (k <= last)
      continue;
    const int32_t before = (int32_t) ((at - 3600 + offset(at - 3600)) / 3600) - f.hour0;
    if (last >= 0 && k == last + 2 && before == last)
      f.hours[k - 1].skipped = true;
    last = k;
    f.n_hours = (uint8_t) (k + 1);
    int t10 = 0;
    if (!detail::wx_degrees(r["temperature"], t10))
      continue;
    WxHourly &h = f.hours[k];
    h.t10 = (int16_t) t10;
    h.code = detail::pirate_sky(r);
    const float pop = r["precipProbability"] | -1.0f;
    h.pop = (int8_t) (pop >= 0.0f && pop <= 1.0f ? (int) (pop * 100.0f + 0.5f) : -1);
    h.night = wx_sun_down(at, lat, lon);
  }
  f.valid = true;
  out = f;
  return true;
}

// Compiled once for the HTTP reply, in espn_parse.cpp (weather.h says why).
bool parse_pirate_from(ByteSource &input, float lat, float lon, int64_t at, WxForecast &out, WxUtcOffset offset);

// How the owner's source is doing. In PSRAM, main loop only.
struct WxOwnReads {
  int status{-1};        // the last read's HTTP status, 0 no answer, -1 none yet
  uint32_t fail_ms{0};   // millis() of the last failure, 0 for none since a good read
  uint32_t backoff_ms{0};
  Backoff fail;          // failed reads in a row

  bool ready(uint32_t now) const { return this->fail_ms == 0 || now - this->fail_ms >= this->backoff_ms; }
  void answered() {
    *this = WxOwnReads{};
    this->status = 200;
  }
  // A key it doesn't take (401) waits like a used-up one (429), up to 5
  // minutes at first and an hour at most, however long its Retry-After: a new
  // key can take 20 minutes to start working.
  void failed(int http_status, uint32_t retry_after_ms, uint32_t now, uint32_t rnd) {
    this->status = http_status;
    this->backoff_ms = std::min(
        this->fail.fail(http_status == 401 || is_throttle_status(http_status), retry_after_ms, rnd), kThrottleCapMs);
    this->fail_ms = now == 0 ? 1 : now;
  }
};

}  // namespace espn
