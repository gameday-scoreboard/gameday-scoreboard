// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The forecast from Tomorrow.io, for an owner who picks it and adds a key from
// a free account of their own. One read asks for the weather now, the hours
// and the days together, since a free key has 25 reads an hour and 500 a day.
// Its terms want "Powered by Tomorrow.io" beside the weather: the device page
// and the apps show it. Home Assistant's integration
// (home-assistant.io/integrations/tomorrowio) uses the same API and was the
// guide here. Pure, with no ESPHome includes, so the host tests compile it
// directly.
#pragma once

#include "weather_own.h"

namespace espn {

// The key goes in a header (apikey), never here: ESPHome logs the address of a
// read that fails. timezone=auto gives each time the town's own offset.
inline std::string tomorrow_url(float lat, float lon) {
  char buf[640];
  snprintf(buf, sizeof(buf),
           "https://api.tomorrow.io/v4/timelines?location=%.4f,%.4f&fields=temperature,temperatureApparent,humidity,"
           "windSpeed,weatherCode,precipitationProbability,temperatureMax,temperatureMin,weatherCodeMax,sunriseTime,"
           "sunsetTime,uvIndex,windGust,dewPoint,visibility,cloudCover,pressureSeaLevel,rainAccumulation,snowIntensity,"
           "snowDepth&timesteps=current,1h,1d&units=imperial&timezone=auto&startTime=now&endTime=nowPlus4d",
           (double) lat, (double) lon);
  return buf;
}

// Its weather code as the WMO code the panel draws, 255 for one it doesn't
// know (0 is its "Unknown"). Ice pellets are drawn as freezing rain, as sleet
// is for the other sources.
inline uint8_t tomorrow_code(int code) {
  static const struct {
    uint16_t theirs;
    uint8_t wmo;
  } kCodes[] = {{1000, 0},  {1100, 1},  {1101, 2},  {1102, 3},  {1001, 3},  {2000, 45}, {2100, 45}, {4000, 51},
                {4200, 61}, {4001, 63}, {4201, 65}, {5001, 71}, {5100, 71}, {5000, 73}, {5101, 75}, {6000, 56},
                {6200, 66}, {6001, 66}, {6201, 67}, {7102, 66}, {7000, 66}, {7101, 67}, {8000, 95}};
  for (const auto &k : kCodes)
    if (k.theirs == code)
      return k.wmo;
  return 255;
}

// Parses the reply. False when it lacks the reading now or three days. A day
// runs from 6 AM to 6 AM, so its low is that night's, as with the National
// Weather Service; before 6 AM the first day is yesterday's and is passed over. So is a day
// before the panel's date (`now_at` is its clock), as in pirate.h.
template<typename TInput>
bool parse_tomorrow(TInput &input, float lat, float lon, int64_t now_at, WxForecast &out, WxUtcOffset offset) {
  JsonDocument filter(detail::json_allocator());
  JsonObject t = filter["data"]["timelines"].add<JsonObject>();
  t["timestep"] = true;
  JsonObject i = t["intervals"].add<JsonObject>();
  i["startTime"] = true;
  JsonObject v = i["values"].to<JsonObject>();
  for (const char *k : {"temperature", "temperatureApparent", "humidity", "windSpeed", "weatherCode",
                        "precipitationProbability", "temperatureMax", "temperatureMin", "weatherCodeMax", "sunriseTime",
                        "sunsetTime", "uvIndex", "windGust", "dewPoint", "visibility", "cloudCover",
                        "pressureSeaLevel", "rainAccumulation", "snowIntensity", "snowDepth"})
    v[k] = true;
  JsonDocument doc(detail::json_allocator());
  if (deserializeJson(doc, input, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(10)))
    return false;
  JsonArrayConst now, hours, days;
  for (JsonObjectConst line : doc["data"]["timelines"].as<JsonArrayConst>()) {
    const char *step = line["timestep"] | "";
    JsonArrayConst list = line["intervals"];
    if (strcmp(step, "current") == 0)
      now = list;
    else if (strcmp(step, "1h") == 0)
      hours = list;
    else if (strcmp(step, "1d") == 0)
      days = list;
  }

  WxForecast f;
  f.own = kWxSrcTomorrow;
  JsonObjectConst cur = now[0]["values"];
  const char *start = now[0]["startTime"].as<const char *>();
  const int64_t at = own_epoch(start);
  if (at == 0 || !detail::wx_degrees(cur["temperature"], f.t10))
    return false;
  f.code = tomorrow_code(cur["weatherCode"] | 0);
  f.night = wx_sun_down(at, lat, lon);
  int feel10 = 0;
  if (detail::wx_degrees(cur["temperatureApparent"], feel10))
    f.feel10 = (int16_t) feel10;
  const float hum = cur["humidity"] | -1.0f, wind = cur["windSpeed"] | -1.0f;
  if (hum >= 0.0f && hum <= 100.0f)
    f.humidity = (int16_t) (hum + 0.5f);
  if (wind >= 0.0f && wind < 300.0f)
    f.wind10 = (int16_t) (wind * 16.09344f + 0.5f);  // mph
  using detail::wx_more;
  f.more.uv10 = wx_more(cur["uvIndex"], 0, 30, 10);
  f.more.gust10 = wx_more(cur["windGust"], 0, 300, 16.09344f);
  f.more.dew10 = wx_more(cur["dewPoint"], -150, 120, 10);
  f.more.sight = wx_more(cur["visibility"], 0, 180, 160.9344f);  // miles
  f.more.clouds = wx_more(cur["cloudCover"], 0, 100, 1);
  f.more.press10 = wx_more(cur["pressureSeaLevel"], 25, 32.5f, 338.639f);  // inches of mercury

  f.more.snow10 = wx_more(cur["snowIntensity"], 0, 20, 254);  // inches an hour
  // Depth is null where it isn't measured, and may be left out of the now
  f.more.depth = wx_more(cur["snowDepth"], 0, 1200, 25.4f);  // inches
  if (f.more.depth == kWxNoFact)
    f.more.depth = wx_more(hours[0]["values"]["snowDepth"], 0, 1200, 25.4f);

  f.day0 = std::max(wx_local_minutes(start) / 1440, (int32_t) ((now_at + offset(now_at)) / 86400));
  size_t n = 0;
  for (JsonObjectConst r : days) {
    const int32_t date = wx_local_minutes(r["startTime"].as<const char *>()) / 1440;
    if (n == 0 && date < f.day0)
      continue;
    JsonObjectConst w = r["values"];
    WxDay d;
    if (n >= 4 || date != f.day0 + (int32_t) n || !detail::wx_degrees(w["temperatureMax"], d.hi10) ||
        !detail::wx_degrees(w["temperatureMin"], d.lo10))
      break;
    d.code = tomorrow_code(w["weatherCodeMax"] | 0);
    d.wday = (uint8_t) ((date + 4) % 7);  // 1970-01-01 was a Thursday
    (n == 0 ? f.today : n < 3 ? f.next[n - 1] : f.later) = d;
    own_suns(f, n, date, own_epoch(w["sunriseTime"].as<const char *>()), own_epoch(w["sunsetTime"].as<const char *>()),
             offset);
    n++;
  }
  if (n < 3)
    return false;
  f.has_later = n == 4;
  // The numbers side by side agree, as with a station's report.
  f.today.hi10 = std::max(f.today.hi10, f.t10);
  f.today.lo10 = std::min(f.today.lo10, f.t10);

  // Today's rain. The day's own number isn't documented as a total, and could
  // be its wettest hour, so the hours still to come are added up too and the
  // larger is used: rain from earlier today may be missing. An hour's is what
  // fell in the hour before it.
  float rain = -1;
  for (JsonObjectConst r : days)
    if (wx_local_minutes(r["startTime"].as<const char *>()) / 1440 == f.day0)
      rain = r["values"]["rainAccumulation"] | -1.0f;
  float ahead = -1;
  for (JsonObjectConst r : hours) {
    const int64_t t = own_epoch(r["startTime"].as<const char *>());
    const float fell = r["values"]["rainAccumulation"] | -1.0f;
    if (t > 0 && fell >= 0 && fell < 12.6f && (t + offset(t) - 1) / 86400 == f.day0)
      ahead = std::max(ahead, 0.0f) + fell;
  }
  rain = std::max(rain, ahead);
  if (rain >= 0 && rain <= 12.6f)
    f.more.rain100 = (int16_t) lroundf(rain * 2540);

  OwnHours to(f, offset, lat, lon);
  for (JsonObjectConst r : hours) {
    JsonObjectConst w = r["values"];
    if (!to.add(own_epoch(r["startTime"].as<const char *>()), w["temperature"], tomorrow_code(w["weatherCode"] | 0),
                w["precipitationProbability"] | -1.0f))
      break;
  }
  f.valid = true;
  out = f;
  return true;
}

// Compiled once for the HTTP reply, in espn_parse.cpp (weather.h says why).
bool parse_tomorrow_from(ByteSource &input, float lat, float lon, int64_t at, WxForecast &out, WxUtcOffset offset);

}  // namespace espn
