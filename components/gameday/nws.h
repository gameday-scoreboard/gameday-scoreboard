// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The forecast days for a town in the US, and the kickoff hour at a stadium
// there, from the National Weather Service (api.weather.gov: public domain, no key; it asks for a User-Agent that
// names the app). A location is looked up once for its forecast office and
// grid square, then the forecast is read for that square. Its days go on top
// of Open-Meteo's (weather.h), which the panel still reads for the hours and
// the suns, so a read that fails here leaves Open-Meteo's days.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "poll_timing.h"
#include "weather.h"

namespace espn {

// Today, the three days wx_use_nws fills, and one for a read kept past
// midnight.
constexpr size_t kNwsDays = 5;
// The forecast has 14 day and night periods, the hourly one 156. More than
// this isn't either.
constexpr int kNwsPeriodsMax = 400;

// The country codes the Weather Service forecasts: the US and its territories.
inline bool nws_country(const std::string &cc) {
  static const char *const kNws[] = {"US", "PR", "GU", "VI", "AS", "MP"};
  for (const char *c : kNws)
    if (cc == c)
      return true;
  return false;
}

// One day: the high of its daytime period, the low of the night after it, in
// tenths of a degree F (kWxNoFact for a half the reply lacks: in the evening
// today has no daytime period left) and the daytime's WMO code (255 for none
// or for words the panel doesn't know).
struct NwsDay {
  int16_t hi10{kWxNoFact}, lo10{kWxNoFact};
  uint8_t code{255};
};
struct NwsDays {
  bool valid{false};
  int32_t day0{0};  // days[0]'s date, as days since 1970-01-01
  NwsDay days[kNwsDays];
};

inline std::string nws_grid_url(float lat, float lon) {
  char buf[72];
  snprintf(buf, sizeof(buf), "https://api.weather.gov/points/%.4f,%.4f", (double) lat, (double) lon);
  return buf;
}
inline std::string nws_days_url(const NwsGrid &g) {
  char buf[96];
  snprintf(buf, sizeof(buf), "https://api.weather.gov/gridpoints/%s/%u,%u/forecast", g.office, (unsigned) g.x,
           (unsigned) g.y);
  return buf;
}

inline std::string nws_hours_url(const NwsGrid &g) { return nws_days_url(g) + "/hourly"; }

namespace detail {

// One half of a forecast's words, lower case, as a WMO code; 255 when it
// names no weather the panel draws ("areas of frost").
inline uint8_t nws_part_code(const char *w) {
  auto has = [w](const char *k) { return strstr(w, k) != nullptr; };
  if (has("storm") || has("tstm") || has("hurricane") || has("tornado"))
    return 95;
  if (has("freezing rain") || has("sleet") || has("ice pellets") || has("wintry mix"))
    return 66;
  if (has("freezing drizzle"))
    return 56;
  if (has("snow") || has("flurries") || has("blizzard"))
    return has("shower") ? 85 : has("heavy") || has("blizzard") ? 75 : has("light") || has("flurries") ? 71 : 73;
  if (has("shower"))
    return has("heavy") ? 82 : 80;
  if (has("drizzle") || has("sprinkles"))
    return 51;
  if (has("rain"))
    return has("heavy") ? 65 : has("light") ? 61 : 63;
  if (has("fog"))
    return 45;
  if (has("partly"))
    return 2;
  if (has("mostly sunny") || has("mostly clear"))
    return 1;
  if (has("cloud") || has("overcast"))
    return 3;
  if (has("sunny") || has("clear"))
    return 0;
  return 255;
}

}  // namespace detail

// The Weather Service's words ("Chance Rain Showers then Partly Cloudy") as
// the WMO code the panel draws: the worse of the two halves, as Open-Meteo's
// code for a day is its worst. A half that is only a slight chance or an
// isolated shower (20% or less) gives way to the other half.
inline uint8_t nws_code(const char *words) {
  if (words == nullptr)
    return 255;
  char buf[128];
  size_t n = 0;
  for (; words[n] != '\0' && n + 1 < sizeof(buf); n++)
    buf[n] = (char) (words[n] >= 'A' && words[n] <= 'Z' ? words[n] + 32 : words[n]);
  buf[n] = '\0';
  uint8_t sure = 255, slight = 255;
  for (char *part = buf; part != nullptr;) {
    char *then = strstr(part, " then ");
    if (then != nullptr)
      *then = '\0';
    const uint8_t code = detail::nws_part_code(part);
    uint8_t &best = strstr(part, "slight chance") != nullptr || strstr(part, "isolated") != nullptr ? slight : sure;
    if (code != 255 && (best == 255 || code > best))
      best = code;
    part = then != nullptr ? then + 6 : nullptr;
  }
  return sure != 255 ? sure : slight;
}

namespace detail {

inline void fill_nws_grid_filter(JsonDocument &f) {
  JsonObject p = f["properties"].to<JsonObject>();
  p["gridId"] = true;
  p["gridX"] = true;
  p["gridY"] = true;
}

}  // namespace detail

// Parses the location lookup. False when it isn't one.
template<typename TInput> bool parse_nws_grid(TInput &input, NwsGrid &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_nws_grid_filter(filter);
  JsonDocument doc(detail::json_allocator());
  if (deserializeJson(doc, input, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(10)))
    return false;
  JsonObjectConst r = doc["properties"];
  const char *office = r["gridId"].as<const char *>();
  if (office == nullptr || office[0] == '\0' || strlen(office) > kNwsOfficeMax || !r["gridX"].is<uint16_t>() ||
      !r["gridY"].is<uint16_t>())
    return false;
  for (const char *c = office; *c != '\0'; c++)
    if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9')))
      return false;  // it goes into the next read's address
  NwsGrid g;
  strcpy(g.office, office);
  g.x = r["gridX"].as<uint16_t>();
  g.y = r["gridY"].as<uint16_t>();
  out = g;
  return true;
}

namespace detail {

inline void fill_nws_period_filter(JsonDocument &f) {
  f["startTime"] = true;
  f["isDaytime"] = true;
  f["temperature"] = true;
  f["temperatureUnit"] = true;
  f["shortForecast"] = true;
}

}  // namespace detail

// Hands `each` the forecast's periods one at a time, so the document never
// holds more than one. `each` returns false to stop the read there. False
// when the reply isn't a forecast or ends early.
template<typename TInput, typename F> bool nws_periods(TInput &input, F &&each) {
  static const char kKey[] = "\"periods\"";
  auto next = [&input]() {
    int c;
    do
      c = input.read();
    while (c == ' ' || c == '\n' || c == '\r' || c == '\t');
    return c;
  };
  for (size_t m = 0; m < sizeof(kKey) - 1;) {
    const int c = input.read();
    if (c < 0)
      return false;
    m = c == kKey[m] ? m + 1 : c == '"' ? 1 : 0;
  }
  if (next() != ':' || next() != '[')
    return false;
  JsonDocument filter(detail::json_allocator());
  detail::fill_nws_period_filter(filter);
  JsonDocument doc(detail::json_allocator());
  for (int i = 0; i < kNwsPeriodsMax; i++) {
    if (deserializeJson(doc, input, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(5)))
      return false;
    if (!each(doc.as<JsonObjectConst>()))
      return true;
    const int c = next();
    if (c == ']')
      return true;
    if (c != ',')
      return false;
  }
  return false;
}

// A period's temperature in tenths of a degree F; false without one in F.
inline bool nws_degrees(JsonObjectConst p, int &out) {
  const char *unit = p["temperatureUnit"].as<const char *>();
  return unit != nullptr && strcmp(unit, "F") == 0 && detail::wx_degrees(p["temperature"], out);
}

// Parses the forecast into days. A period belongs to the date it starts on, and
// one from midnight to 6 AM to the night before. False without tomorrow whole.
template<typename TInput> bool parse_nws_days(TInput &input, NwsDays &out) {
  NwsDays d;
  const bool whole = nws_periods(input, [&d](JsonObjectConst p) {
    const int32_t start = wx_local_minutes(p["startTime"].as<const char *>());
    int t10 = 0;
    if (start == 0 || !p["isDaytime"].is<bool>() || !nws_degrees(p, t10))
      return true;
    const bool day = p["isDaytime"].as<bool>();
    if (d.day0 == 0)
      d.day0 = start / 1440;
    const int32_t i = start / 1440 - d.day0 - (!day && start % 1440 < 12 * 60 ? 1 : 0);
    if (i >= (int32_t) kNwsDays)
      return false;
    if (i < 0)
      return true;
    if (day) {
      d.days[i].hi10 = (int16_t) t10;
      d.days[i].code = nws_code(p["shortForecast"].as<const char *>());
    } else {
      d.days[i].lo10 = (int16_t) t10;
    }
    return true;
  });
  if (!whole || d.days[1].hi10 == kWxNoFact || d.days[1].lo10 == kWxNoFact)
    return false;
  d.valid = true;
  out = d;
  return true;
}

// "2026-12-22T21:00:00-06:00" as an epoch; 0 when it isn't one.
inline int64_t nws_epoch(const char *t) {
  const int32_t local = wx_local_minutes(t);
  char sign = 0;
  int h = 0, m = 0;
  if (local == 0 || strlen(t) != 25 || sscanf(t + 19, "%c%2d:%2d", &sign, &h, &m) != 3 || (sign != '+' && sign != '-') ||
      h < 0 || h > 14 || m < 0 || m > 59)
    return 0;
  return ((int64_t) local - (sign == '-' ? -1 : 1) * (h * 60 + m)) * 60;
}

// Finds the kickoff's hour in the hourly forecast, 160 KB for six and a half
// days, and stops reading there. False when it holds no such hour. The sky is
// by day; whether the sun is down is worked out from the place (wx_sun_down).
template<typename TInput> bool parse_nws_hour(TInput &input, int64_t kickoff, WxHour &out) {
  WxHour w;
  w.nws = true;
  nws_periods(input, [&w, kickoff](JsonObjectConst p) {
    const int64_t start = nws_epoch(p["startTime"].as<const char *>());
    if (start == 0 || kickoff >= start + 3600)
      return true;
    w.code = nws_code(p["shortForecast"].as<const char *>());
    w.valid = kickoff >= start && nws_degrees(p, w.t10) && w.code != 255;
    return false;
  });
  if (!w.valid)
    return false;
  out = w;
  return true;
}

// In the evening a read has no daytime period left for today: keeps the high
// and the code of the read before it, when that one is from today too.
inline void nws_keep_today(NwsDays &now, const NwsDays &was) {
  if (!was.valid || now.days[0].hi10 != kWxNoFact)
    return;
  const int32_t i = now.day0 - was.day0;
  if (i < 0 || i >= (int32_t) kNwsDays)
    return;
  now.days[0].hi10 = was.days[i].hi10;
  now.days[0].code = was.days[i].code;
}

// Puts the Weather Service's days on top of the forecast's own, by date. A
// high, low or code it lacks stays Open-Meteo's. f.nws says whether tomorrow
// is the Weather Service's.
inline void wx_use_nws(WxForecast &f, const NwsDays &d) {
  if (!f.valid || !d.valid || f.day0 == 0)
    return;
  for (int32_t k = 0; k < 4; k++) {
    const int32_t i = f.day0 + k - d.day0;
    if (i < 0 || i >= (int32_t) kNwsDays || (k == 3 && !f.has_later))
      continue;
    WxDay &day = k == 0 ? f.today : k < 3 ? f.next[k - 1] : f.later;
    const NwsDay &n = d.days[i];
    if (n.hi10 != kWxNoFact)
      day.hi10 = n.hi10;
    if (n.lo10 != kWxNoFact)
      day.lo10 = n.lo10;
    if (n.code != 255)
      day.code = n.code;
    if (k == 1)
      f.nws = n.hi10 != kWxNoFact && n.lo10 != kWxNoFact;
  }
}

// Compiled once for the HTTP reply, in espn_parse.cpp (weather.h WxSource).
bool parse_nws_grid_from(WxSource &input, NwsGrid &out);
bool parse_nws_days_from(WxSource &input, NwsDays &out);
bool parse_nws_hour_from(WxSource &input, int64_t kickoff, WxHour &out);

// The town's Weather Service reads. In PSRAM, main loop only.
struct NwsTown {
  float lat{0}, lon{0};     // the place all of this is for
  bool grid_known{false};
  bool outside{false};      // the lookup answered 404: not a place it forecasts
  NwsGrid grid;
  uint32_t grid_ms{0};      // millis() of the lookup's answer
  NwsDays days;             // the last read's; not valid after one that failed
  uint32_t read_ms{0};      // millis() of the last good read, 0 for none
  uint32_t fail_ms{0};      // of the last failure, 0 for none since a good read
  uint32_t backoff_ms{0};
  Backoff fail;             // failed reads in a row
  int status{-1};           // the last read's HTTP status, 0 no answer, -1 none yet

  // What to read now: 1 the location lookup, 2 the forecast, 0 nothing.
  uint8_t due(uint32_t now) const {
    if (fail_ms != 0 && now - fail_ms < backoff_ms)
      return 0;
    const bool answered = grid_known || outside;
    if (answered && now - grid_ms < kNwsGridMs) {
      if (outside)
        return 0;
      return !days.valid || now - read_ms >= kWxReadMs ? 2 : 0;
    }
    return 1;
  }
  // A read failed: Open-Meteo has the days until one works. A 404 to the
  // lookup is an answer. One to the forecast, or a server error, can be a
  // square the Weather Service moved, so the location is looked up again.
  void failed(bool lookup, int http_status, uint32_t wait_ms, uint32_t now) {
    status = http_status;
    days.valid = false;
    if (lookup && http_status == 404) {
      outside = true;
      grid_known = false;
      grid_ms = now;
      fail_ms = 0;
      return;
    }
    if (!lookup && (http_status == 404 || http_status >= 500))
      grid_known = false;
    fail_ms = now == 0 ? 1 : now;
    backoff_ms = wait_ms;
  }
};

}  // namespace espn
