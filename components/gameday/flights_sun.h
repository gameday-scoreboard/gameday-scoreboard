// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Where the sun is, for the Flights looks whose sky follows it.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cmath>
#include <cstdint>

#include "flights.h"

namespace espn {

struct FlSun {
  float up_deg, az_deg;  // height above the horizon, direction from true north
};

// The Astronomical Almanac's short formula, good to a few hundredths of a
// degree this century. The air bends the light by another half degree at the
// horizon, which is left out. utc: seconds since 1970.
inline FlSun fl_sun(float lat, float lon, int64_t utc) {
  // Days since noon on January 1, 2000. The angles that grow by the day are
  // cut to one turn as doubles: a float would lose minutes.
  const double d = (double) (utc - 946728000) / 86400.0;
  auto turn = [](double deg) { return (float) (deg - 360.0 * floor(deg / 360.0)); };
  const float g = fl_rad(turn(357.529 + 0.98560028 * d));
  const float l = fl_rad(turn(280.459 + 0.98564736 * d) + 1.915f * sinf(g) + 0.020f * sinf(2 * g));
  const float tilt = fl_rad(23.439f);
  const float ra = atan2f(cosf(tilt) * sinf(l), cosf(l)), dec = asinf(sinf(tilt) * sinf(l));
  const float hour = fl_rad(turn(280.46062 + 360.98564737 * d) + lon) - ra;
  const float la = fl_rad(lat);
  const float up = sinf(la) * sinf(dec) + cosf(la) * cosf(dec) * cosf(hour);
  FlSun s;
  s.up_deg = asinf(up > 1 ? 1.0f : up < -1 ? -1.0f : up) / kFlRadPerDeg;
  s.az_deg = fl_wrap360(
      atan2f(-cosf(dec) * sinf(hour), sinf(dec) * cosf(la) - cosf(dec) * cosf(hour) * sinf(la)) / kFlRadPerDeg);
  return s;
}

}  // namespace espn
