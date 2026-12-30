// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Where things are around the map: km east and north of its middle.
#pragma once

#include "flights_dallas.h"

namespace espn {
namespace flt {

constexpr float KY = 111.195f, KX = 93.302f;  // km a degree at the map's middle
inline float east(float lon) { return (lon - kFtLon0) * KX; }
inline float north(float lat) { return (lat - kFtLat0) * KY; }

}  // namespace flt
}  // namespace espn
