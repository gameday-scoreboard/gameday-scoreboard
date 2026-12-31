// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The weather right now, from the airport weather stations around the owner's
// town. Open-Meteo's "current" weather is a model's guess, and on 2026-12-22
// every model it has said Cloudy through a thunderstorm two stations
// reported. The Aviation Weather Center (aviationweather.gov, free, no key)
// has the stations' own reports (METARs) worldwide, so the panel takes the
// temperature and the sky now from the nearest station with a fresh one, and
// keeps Open-Meteo's when there is none. The forecast stays Open-Meteo's
// (weather.h).
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <ArduinoJson.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "poll_timing.h"
#include "weather.h"

namespace espn {

// Stations report about once an hour, and at once when the weather turns.
constexpr uint32_t kWxStationMs = 15 * 60 * 1000;
// A report this old no longer says what it's like now.
constexpr int64_t kWxStationFreshS = 90 * 60;
// A report dated further ahead of the panel's clock than this is a bad one.
constexpr int64_t kWxStationAheadS = 10 * 60;
// Half the side of the box asked for, in degrees (0.4 is 44 km north and
// south), and of the wider one for a town with no station that near.
constexpr float kWxBoxDeg = 0.4f, kWxBoxWideDeg = 1.0f;

// One station's report.
struct WxStation {
  bool valid{false};
  bool near{false};   // inside the small box
  uint8_t code{255};  // WMO weather code; 255 when it says nothing of the sky
  int t10{0};         // tenths of a degree F
  int16_t dew10{kWxNoFact};   // the same
  int16_t gust10{kWxNoFact};  // tenths of a km/h; only when it's gusting
  int16_t sight{kWxNoFact};   // hundredths of a km
  bool sight_more{false};     // or further: 10 miles is the most a station says
  int64_t at{0};      // when it was made
  float km{0};        // from the town
  char id[8]{};       // "KDFW"
};

// The box goes out at two decimals, about a kilometer, so the town's exact
// spot doesn't.
inline std::string stations_url(float lat, float lon, bool wide) {
  const float d = wide ? kWxBoxWideDeg : kWxBoxDeg;
  char buf[160];
  snprintf(buf, sizeof(buf),
           "https://aviationweather.gov/api/data/metar?bbox=%.2f,%.2f,%.2f,%.2f&format=json&hours=2",
           (double) std::max(lat - d, -90.0f), (double) std::max(lon - d, -180.0f), (double) std::min(lat + d, 90.0f),
           (double) std::min(lon + d, 180.0f));
  return buf;
}

namespace detail {

// What one group of a report's weather ("-TSRA", "VCTS", "FZFG") comes to.
// The higher rank wins when a report has several; 0 is no weather here now.
struct WxGroup {
  uint8_t rank{0};
  uint8_t code{0};
};

// g[n] is a sign, then two-letter codes. cold says it's freezing, for
// precipitation a station couldn't name (UP).
inline WxGroup wx_group(const char *g, size_t n, bool cold) {
  const bool light = n > 0 && g[0] == '-', heavy = n > 0 && g[0] == '+';
  if (light || heavy) {
    g++;
    n--;
  }
  auto is = [&](size_t i, const char *k) { return g[i] == k[0] && g[i + 1] == k[1]; };
  // RE is weather that is over. VC is weather nearby: a storm counts, since
  // its thunder is heard at the station; fog or a shower down the road doesn't.
  if (n < 2 || is(0, "RE"))
    return {};
  const bool nearby = is(0, "VC");
  bool shower = false, freezing = false;
  const char *what = nullptr;
  for (size_t i = 0; i + 1 < n; i += 2) {
    if (is(i, "TS") || (!nearby && (is(i, "GR") || is(i, "FC"))))
      return {7, 95};
    // Snow the wind picked up, and fog in patches or ankle deep
    if (is(i, "BL") || is(i, "DR") || is(i, "MI") || is(i, "BC") || is(i, "PR"))
      return {};
    if (is(i, "SH"))
      shower = true;
    else if (is(i, "FZ"))
      freezing = true;
    else if (what == nullptr && !is(i, "VC"))
      what = g + i;  // of "RASN", the first is the most of it
  }
  if (nearby || (what == nullptr && !shower))
    return {};
  // Light, moderate or heavy
  auto by = [&](uint8_t l, uint8_t m, uint8_t h) { return light ? l : heavy ? h : m; };
  auto fell = [&](const char *k) { return what != nullptr && what[0] == k[0] && what[1] == k[1]; };
  if (fell("FG"))
    return {1, (uint8_t) (freezing ? 48 : 45)};
  if (fell("PL") || (freezing && (fell("RA") || fell("UP"))))
    return {6, by(66, 67, 67)};
  if (freezing && fell("DZ"))
    return {6, by(56, 57, 57)};
  if (fell("RA"))
    return {5, shower ? by(80, 81, 82) : by(61, 63, 65)};
  if (fell("DZ"))
    return {4, by(51, 53, 55)};
  if (fell("SN") || fell("GS"))
    return {3, shower ? by(85, 86, 86) : by(71, 73, 75)};
  if (fell("SG"))
    return {3, 77};
  if (what == nullptr || fell("UP"))
    return {2, cold ? by(71, 73, 75) : shower ? by(80, 81, 82) : by(61, 63, 65)};
  return {};  // mist, haze, smoke, dust: the clouds say more
}

// How much of the sky one cloud layer covers, as a WMO code; -1 when the
// report doesn't say. CAVOK is a pilot's "no cloud that matters", OVX a sky
// that can't be seen.
inline int wx_cover(const char *c) {
  if (c == nullptr)
    return -1;
  static const struct {
    const char *name;
    int8_t code;
  } kCovers[] = {{"CLR", 0}, {"SKC", 0}, {"CAVOK", 0}, {"FEW", 1}, {"SCT", 2}, {"BKN", 3}, {"OVC", 3}, {"OVX", 3}};
  for (const auto &k : kCovers)
    if (strcmp(c, k.name) == 0)
      return k.code;
  return -1;
}

}  // namespace detail

// The WMO code the page draws for a report: its weather, else its thickest
// cloud (cover, -1 for none given).
inline uint8_t wx_report_code(const char *weather, int cover, bool cold) {
  detail::WxGroup best;
  for (const char *g = weather == nullptr ? "" : weather; *g != '\0';) {
    const size_t n = strcspn(g, " ");
    const detail::WxGroup w = detail::wx_group(g, n, cold);
    if (w.rank > best.rank || (w.rank == best.rank && w.code > best.code))
      best = w;
    g += n;
    g += strspn(g, " ");
  }
  if (best.rank > 0)
    return best.code;
  return cover >= 0 ? (uint8_t) cover : 255;
}

namespace detail {

inline void fill_stations_filter(JsonObject r) {
  keep(r, {"icaoId", "obsTime", "lat", "lon", "temp", "dewp", "wgst", "visib", "wxString", "cover"});
  keep(keep_each(r, "clouds"), {"cover"});
}

// The stations nearest the town, nearest first, each with its newest report.
// Enough that a dozen dead ones in a row is the only way to miss a good one.
struct WxNearest {
  std::array<WxStation, 12> s;
  size_t n{0};

  void add(const WxStation &r) {
    for (size_t i = 0; i < this->n; i++) {
      if (strcmp(this->s[i].id, r.id) != 0)
        continue;
      if (r.at <= this->s[i].at)
        return;
      std::copy(this->s.begin() + i + 1, this->s.begin() + this->n, this->s.begin() + i);
      this->n--;
      break;
    }
    size_t at = this->n;
    while (at > 0 && r.km < this->s[at - 1].km)
      at--;
    if (at >= this->s.size())
      return;
    if (this->n < this->s.size())
      this->n++;
    for (size_t i = this->n - 1; i > at; i--)
      this->s[i] = this->s[i - 1];
    this->s[at] = r;
  }
};

// One report, with valid false when it has no temperature. False when it
// can't be placed or isn't from the last kWxStationFreshS.
inline bool read_station(JsonObjectConst o, float lat, float lon, int64_t now, WxStation &out) {
  const char *id = o["icaoId"] | "";
  JsonVariantConst la = o["lat"], lo = o["lon"], temp = o["temp"];
  WxStation s;
  s.at = o["obsTime"] | (int64_t) 0;
  if (id[0] == '\0' || !la.is<float>() || !lo.is<float>() || s.at <= 0 || now - s.at >= kWxStationFreshS ||
      s.at - now > kWxStationAheadS)
    return false;
  snprintf(s.id, sizeof(s.id), "%s", id);
  const float slat = la.as<float>(), slon = lo.as<float>();
  if (!(fabsf(slat) <= 90.0f && fabsf(slon) <= 180.0f))
    return false;
  // Flat ground is close enough across a box this small
  const float north = slat - lat, east = slon - lon;
  const float x = east * cosf(lat * 0.0174533f);
  s.km = 111.2f * sqrtf(north * north + x * x);
  s.near = fabsf(north) <= kWxBoxDeg && fabsf(east) <= kWxBoxDeg;
  const float c = temp.is<float>() ? temp.as<float>() : NAN;
  s.valid = c > -90.0f && c < 60.0f;  // NaN fails too
  if (s.valid)
    s.t10 = (int) lroundf(c * 18.0f) + 320;
  const float dew = o["dewp"] | NAN, gust = o["wgst"] | NAN;
  if (dew > -100.0f && dew < 50.0f)
    s.dew10 = (int16_t) (lroundf(dew * 18.0f) + 320);
  if (gust > 0.0f && gust < 270.0f)
    s.gust10 = (int16_t) lroundf(gust * 18.52f);  // knots
  // Miles, as a number or as "10+"
  const char *far = o["visib"].as<const char *>();
  char *end = nullptr;
  const float miles = far != nullptr ? strtof(far, &end) : o["visib"] | NAN;
  const bool more = far != nullptr && strcmp(end, "+") == 0;
  // Text that is more than its number, like "1/2", isn't read as the start of it
  if (miles >= 0.0f && miles <= 100.0f && (far == nullptr || (far[0] >= '0' && far[0] <= '9' && (more || *end == '\0')))) {
    s.sight = (int16_t) lroundf(miles * 160.9344f);
    s.sight_more = more;
  }
  int cover = wx_cover(o["cover"].as<const char *>());
  for (JsonObjectConst layer : o["clouds"].as<JsonArrayConst>())
    cover = std::max(cover, wx_cover(layer["cover"].as<const char *>()));
  s.code = wx_report_code(o["wxString"].as<const char *>(), cover, s.valid && s.t10 <= 320);
  out = s;
  return true;
}

}  // namespace detail

// Parses the stations' reports into the nearest one that can be used at now:
// each station's newest, under 90 minutes old and with a temperature. False
// when the document isn't the list; true with out.valid false when no station
// in it will do. One report is held at a time: a stormy evening on the Gulf
// coast came to 83 of them, 44 KB.
template<typename TInput>
bool parse_stations(TInput &input, float lat, float lon, int64_t now, WxStation &out) {
  detail::JsonWalk<TInput> w(input);
  JsonDocument filter(detail::json_allocator());
  detail::fill_stations_filter(filter.to<JsonObject>());
  filter.shrinkToFit();
  JsonDocument doc(detail::json_allocator());
  uint8_t limit = 10;
  if (!w.enter('[', limit))
    return false;
  detail::WxNearest nearest;
  WxStation s;
  for (bool first = true; w.next_item(first);) {
    if (!w.value(doc, filter.as<JsonVariantConst>(), limit))
      return false;
    if (detail::read_station(doc.as<JsonObjectConst>(), lat, lon, now, s))
      nearest.add(s);
  }
  if (w.failed())
    return false;
  out = WxStation{};
  for (size_t i = 0; i < nearest.n && !out.valid; i++)
    if (nearest.s[i].valid)
      out = nearest.s[i];
  return true;
}
bool parse_stations_from(ByteSource &input, float lat, float lon, int64_t now, WxStation &out);

// The panel's reads of the stations: the report in use, and when the next
// read is due. A failed read waits as long as a good one, or longer, so a
// panel never asks more often than every kWxStationMs. The one exception is
// a small box with no station to use, which is followed by the wide one.
struct WxStationReads {
  WxStation now;
  uint32_t try_ms{0};   // millis() of the last read's end
  uint32_t wait_ms{0};  // from then to the next; 0 for right away
  Backoff fail;
  bool wide{false};  // ask for the wide box

  bool due(uint32_t ms) const { return this->wait_ms == 0 || ms - this->try_ms >= this->wait_ms; }

  void failed(uint32_t ms, bool refused, uint32_t retry_after_ms, uint32_t rnd) {
    this->try_ms = ms;
    this->wait_ms = std::max(kWxStationMs, this->fail.fail(refused, retry_after_ms, rnd));
  }

  void answered(uint32_t ms, const WxStation &s) {
    this->fail.clear();
    this->try_ms = ms;
    if (!this->wide && !s.valid) {
      this->wide = true;
      this->wait_ms = 0;
      return;
    }
    // The small box again once a station inside it reports
    this->wide = this->wide && !(s.valid && s.near);
    this->wait_ms = kWxStationMs;
    this->now = s;
  }
};

// The forecast with the station's report as the weather now, while the report
// is fresh; one from the owner's own source stays as it is. Feels like moves with the temperature, and today's high and low
// make room for it, so the numbers side by side agree.
inline WxForecast wx_with_station(const WxForecast &f, const WxStation &s, int64_t now) {
  WxForecast w = f;
  if (!f.valid || f.own != 0 || !s.valid || now <= 0 || now - s.at >= kWxStationFreshS)
    return w;
  if (f.feel10 != kWxNoFact)
    w.feel10 = (int16_t) (f.feel10 + s.t10 - f.t10);
  w.t10 = s.t10;
  w.today.hi10 = std::max(f.today.hi10, s.t10);
  w.today.lo10 = std::min(f.today.lo10, s.t10);
  if (s.code != 255)
    w.code = s.code;
  if (s.dew10 != kWxNoFact)
    w.more.dew10 = s.dew10;
  if (s.gust10 != kWxNoFact)
    w.more.gust10 = s.gust10;
  // "10+" miles leaves how much further to the forecast
  if (s.sight != kWxNoFact && !(s.sight_more && f.more.sight > s.sight))
    w.more.sight = s.sight;
  return w;
}

}  // namespace espn
