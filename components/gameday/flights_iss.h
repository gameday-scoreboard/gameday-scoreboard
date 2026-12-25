// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Space Station on the Flights page: where it is, read from
// wheretheiss.at, and where to look for it from home. The page shows it
// while it is more than kIssMinUpDeg above the horizon.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <ArduinoJson.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "flights.h"

// Built for size, as flights.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// wheretheiss.at's position of the station (NORAD 25544): no key, and about
// one request a second allowed (its headers said 350 in 5 minutes on
// 2026-12-14).
constexpr const char *kIssUrl = "https://api.wheretheiss.at/v1/satellites/25544";
// The page shows the station over this elevation from home.
constexpr float kIssMinUpDeg = 10.0f;
// Read every 15 s once the point under it is within this of home, else
// every 2 minutes. At 7.7 km/s it covers about 900 km in 2 minutes, and it
// is still under the horizon 2,300 km out, so it never rises between two
// far reads.
constexpr float kIssNearKm = 2500.0f;
constexpr uint32_t kIssNearMs = 15 * 1000, kIssFarMs = 120 * 1000;
// A position older than this isn't drawn.
constexpr uint32_t kIssStaleMs = 60 * 1000;
// Two reads further apart than this aren't used to move it on between reads.
constexpr int64_t kIssStepMaxS = 150;
// The sky at home is dark enough to see it once the sun is this far below
// the horizon (civil twilight's end).
constexpr float kIssDarkSunDeg = -6.0f;

struct Iss {
  float lat{NAN}, lon{NAN};  // the point under it
  float alt_km{NAN};
  bool sunlit{false};                // "daylight" or "visible" (lit over a dark place); "eclipsed" is in the Earth's shadow
  float sun_lat{NAN}, sun_lon{NAN};  // where the sun is overhead
  int64_t at{0};                     // the position's time, epoch seconds
};

// Where to look for it from home.
struct IssLook {
  float up_deg{-90.0f};  // its elevation; -90 when unknown
  float az_deg{0};       // its bearing, 0 to 360
  float ground_km{NAN};  // home to the point under it
  float sun_deg{NAN};    // the sun's elevation at home
  bool bright{false};    // lit by the sun, in a dark sky
};

// The elevation of something alt_km over a point ground_km from home, on a
// round Earth: 90 overhead, 0 on the horizon.
inline float iss_up_deg(float ground_km, float alt_km) {
  const float g = ground_km / kEarthKm, r = kEarthKm / (kEarthKm + alt_km);
  return atan2f(cosf(g) - r, sinf(g)) / kFlRadPerDeg;
}

inline IssLook iss_look(float home_lat, float home_lon, const Iss &s) {
  IssLook l;
  if (!std::isfinite(s.lat) || !std::isfinite(s.lon) || !std::isfinite(s.alt_km))
    return l;
  l.ground_km = haversine_km(home_lat, home_lon, s.lat, s.lon);
  l.up_deg = iss_up_deg(l.ground_km, s.alt_km);
  l.az_deg = bearing_deg(home_lat, home_lon, s.lat, s.lon);
  // The sun is 90 degrees up where it is overhead, less a degree for each
  // degree of arc from there.
  if (std::isfinite(s.sun_lat) && std::isfinite(s.sun_lon))
    l.sun_deg = 90.0f - haversine_km(home_lat, home_lon, s.sun_lat, s.sun_lon) / kFlKmPerDeg;
  l.bright = s.sunlit && std::isfinite(l.sun_deg) && l.sun_deg < kIssDarkSunDeg;
  return l;
}

// Moved on secs past b along the line from the read before it, a: over the
// seconds between two reads 15 s apart it is a straight line. b as it is
// when the two are too far apart or out of order.
inline Iss iss_advance(const Iss &a, const Iss &b, float secs) {
  Iss s = b;
  const int64_t dt = b.at - a.at;
  if (dt <= 0 || dt > kIssStepMaxS || !std::isfinite(a.lat) || !std::isfinite(a.lon) || !std::isfinite(b.lat) ||
      !std::isfinite(b.lon))
    return s;
  float dlon = b.lon - a.lon;
  if (dlon > 180.0f)
    dlon -= 360.0f;
  else if (dlon < -180.0f)
    dlon += 360.0f;
  s.lat = b.lat + (b.lat - a.lat) / (float) dt * secs;
  s.lat = s.lat > 90.0f ? 90.0f : s.lat < -90.0f ? -90.0f : s.lat;
  s.lon = fl_wrap360(b.lon + dlon / (float) dt * secs + 180.0f) - 180.0f;
  return s;
}

// How long until the next read: often while it is near, seldom while far.
inline uint32_t iss_gap_ms(const IssLook &l) {
  return std::isfinite(l.ground_km) && l.ground_km < kIssNearKm ? kIssNearMs : kIssFarMs;
}

// Whether a read is due at now: the first at once (tried_ms 0), then gap_ms
// after the last try, and none while a failure's wait runs. The gap counts
// on while the page is down, so Flights back after 2 minutes or more reads
// at once, and sooner than that it can't have risen since the last read.
inline bool iss_read_due(uint32_t now, uint32_t tried_ms, uint32_t gap_ms, uint32_t fail_ms, uint32_t backoff_ms) {
  if (fail_ms != 0 && now - fail_ms < backoff_ms)
    return false;
  return tried_ms == 0 || now - tried_ms >= gap_ms;
}

// A new read against the one before it, each where it was when read: it
// rose over kIssMinUpDeg, set under it, or neither. before is nullptr when
// there is none recent enough to count, which counts as under.
enum class IssPass : uint8_t { NONE, ROSE, SET };
inline IssPass iss_pass_change(float home_lat, float home_lon, const Iss *before, const Iss &after) {
  const bool was_up = before != nullptr && iss_look(home_lat, home_lon, *before).up_deg > kIssMinUpDeg;
  const bool up = iss_look(home_lat, home_lon, after).up_deg > kIssMinUpDeg;
  return up == was_up ? IssPass::NONE : up ? IssPass::ROSE : IssPass::SET;
}

// "Look NW, 62° up" on two panels; "Look NW" and "62° up" on one.
inline void iss_look_text(const IssLook &l, bool wide, char *look, size_t nl, char *up, size_t nu) {
  const long deg = lroundf(l.up_deg);
  if (wide) {
    snprintf(look, nl, "Look %s, %ld\xC2\xB0 up", compass8(l.az_deg), deg);
    if (nu > 0)
      up[0] = '\0';
  } else {
    snprintf(look, nl, "Look %s", compass8(l.az_deg));
    snprintf(up, nu, "%ld\xC2\xB0 up", deg);
  }
}

// Whether it can be seen: "Bright" when lit in a dark sky, "Daytime" when
// the sky is too light, "In shadow" when the Earth hides it from the sun.
inline const char *iss_seen_text(const IssLook &l) {
  if (l.bright)
    return "Bright";
  return std::isfinite(l.sun_deg) && l.sun_deg >= kIssDarkSunDeg ? "Daytime" : "In shadow";
}

namespace detail {

inline void fill_iss_filter(JsonDocument &f) {
  for (const char *k : {"latitude", "longitude", "altitude", "visibility", "solar_lat", "solar_lon", "timestamp"})
    f[k] = true;
}

}  // namespace detail

// Parses wheretheiss.at's answer. False without a position; out is
// untouched then.
template<typename TInput> bool parse_iss(TInput &input, Iss &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_iss_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(4));
  if (err || !doc.is<JsonObjectConst>())
    return false;
  JsonObjectConst o = doc.as<JsonObjectConst>();
  Iss s;
  s.lat = detail::fl_num(o, "latitude", -90, 90);
  s.lon = detail::fl_num(o, "longitude", -180, 180);
  s.alt_km = detail::fl_num(o, "altitude", 100, 2000);
  if (!std::isfinite(s.lat) || !std::isfinite(s.lon) || !std::isfinite(s.alt_km))
    return false;
  const char *vis = detail::fl_text(o, "visibility");
  // "visible" is lit by the sun over a place in darkness
  s.sunlit = vis != nullptr && (strcmp(vis, "daylight") == 0 || strcmp(vis, "visible") == 0);
  // solar_lon comes 0 to 360
  s.sun_lat = detail::fl_num(o, "solar_lat", -90, 90);
  const float sun_lon = fl_wrap360(detail::fl_num(o, "solar_lon", -360, 360));
  s.sun_lon = std::isfinite(sun_lon) && sun_lon > 180.0f ? sun_lon - 360.0f : sun_lon;
  JsonVariantConst at = o["timestamp"];
  s.at = at.is<int64_t>() ? at.as<int64_t>() : 0;
  out = s;
  return true;
}

// The firmware's entry point, compiled once in espn_parse.cpp as
// parse_sky_from is.
bool parse_iss_from(ByteSource &input, Iss &out);

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
