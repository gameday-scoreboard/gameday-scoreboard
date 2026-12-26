// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Team colors for the hockey leagues ESPN sends none for: the PWHL and
// women's college hockey. Each is the team's own: the first of its published
// colors that reads on a black panel once the board has lifted it (2.5 to 1
// or better, tests/test_womens_hockey.cpp), since a navy or a deep purple
// barely lights the LEDs. Pure, with no ESPHome includes.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

#include "leagues.h"

namespace espn {

struct HockeyColor {
  uint32_t espn_id;
  uint32_t rgb;
};

#if LEAGUE_PWHL()
// Names from the league's page on the 2026-27 uniforms (thepwhl.com), values
// from bestcolorcodes.com and Wikipedia's hockey colors, which agree to
// within a shade: the league publishes no numbers.
inline constexpr HockeyColor kPwhlColors[] = {
    {135279, 0xB5E3D8},  // Boston, aqua: its forest green 173F35 lifts to New York's teal
    {135287, 0xC02B2D},  // Detroit, racing red
    {135289, 0x64111D},  // Hamilton, maroon
    {135284, 0x9E7DC5},  // Minnesota, lavender: its purple 250E62 is too dark
    {135282, 0x862633},  // Montreal, burgundy
    {135283, 0x00BFB3},  // New York, teal
    {135280, 0xA51B2F},  // Ottawa, red
    {135286, 0x2B71B8},  // San Jose, coastal blue
    {135288, 0x8CB7C9},  // Seattle, glacier blue: its slate green 0A5458 lifts to New York's teal
    {135285, 0x0067B9},  // Toronto, royal blue
    {135281, 0x10457F},  // Vancouver, Pacific blue
    {135290, 0x686F12},  // Vegas, cactus green
};
#endif

#if LEAGUE_WCHK()
// From each school's brand guide or athletics site, as Wikipedia's college
// color table cites them (December 2026), but where the line says otherwise.
inline constexpr HockeyColor kWomensCollegeColors[] = {
    {127962, 0x005B99},  // Assumption, blue
    {132, 0x004D44},     // Bemidji State, green
    {103, 0x8C2232},     // Boston College, maroon
    {104, 0xCC0000},     // Boston University, scarlet
    {225, 0x4E3629},     // Brown, brown
    {2137, 0x03522B},    // Clarkson, green
    {2142, 0x821019},    // Colgate, maroon
    {172, 0xB31B1B},     // Cornell, carnelian
    {159, 0x00693E},     // Dartmouth, green
    {48, 0x00539F},      // Delaware, blue
    {121934, 0xA91938},  // Franklin Pierce, crimson
    {108, 0xA31F36},     // Harvard, crimson
    {107, 0x602D89},     // Holy Cross, purple
    {2815, 0xB5A36A},    // Lindenwood, gold with black
    {2341, 0x69B3E7},    // LIU, blue
    {311, 0x003263},     // Maine, navy
    {2385, 0x0F4F44},    // Mercyhurst, green
    {2771, 0x003768},    // Merrimack, blue
    {134, 0x7A0019},     // Minnesota Duluth, maroon
    {135, 0x5E0A2F},     // Minnesota, maroon
    {24059, 0x480059},   // Minnesota State, purple
    {160, 0x004990},     // New Hampshire, ESPN's blue in other sports: its athletics navy 041E42 is too dark
    {111, 0xD41B2C},     // Northeastern, red
    {194, 0xBA0C2F},     // Ohio State, scarlet
    {213, 0x1E407C},     // Penn State, Beaver Blue (brand.psu.edu): its navy 001E44 is too dark
    {430, 0x5E2750},     // Post, purple
    {163, 0xFF6000},     // Princeton, orange with black
    {2507, 0x8A8D8F},    // Providence, silver with black
    {2514, 0xFFB819},    // Quinnipiac, gold: its navy 0A2240 is too dark
    {178, 0xF76902},     // RIT, orange
    {2528, 0xE2231B},    // RPI, red
    {2523, 0xAA182C},    // Robert Morris, red: its navy 001E41 is too dark
    {2529, 0xCD1041},    // Sacred Heart, red
    {2830, 0x143E5F},    // Saint Anselm, blue
    {260, 0x5E2278},     // Saint Michael's, purple
    {2594, 0xA10209},    // St. Cloud State, red
    {2779, 0xAF1E2D},    // St. Lawrence, scarlet
    {2900, 0x500878},    // St. Thomas, purple
    {284, 0x582C83},     // Stonehill, purple PANTONE 268 C (stonehill.edu brand standards)
    {183, 0xFF431B},     // Syracuse, orange
    {41, 0xE4002B},      // UConn, red: its navy 000E2F is too dark
    {2785, 0x822433},    // Union, garnet
    {261, 0x005710},     // Vermont, green
    {275, 0xC5050C},     // Wisconsin, cardinal
    {43, 0x00356B},      // Yale, Yale Blue (yaleidentity.yale.edu)
};
#endif

#if LEAGUE_PWHL() || LEAGUE_WCHK()
// The color of a team ESPN sent none for, 0 when it isn't one listed above.
inline uint32_t hockey_color(League league, uint32_t espn_id) {
  const HockeyColor *at = nullptr;
  size_t n = 0;
#if LEAGUE_PWHL()
  if (league == League::PWHL)
    at = kPwhlColors, n = sizeof(kPwhlColors) / sizeof(kPwhlColors[0]);
#endif
#if LEAGUE_WCHK()
  if (league == League::WCHK)
    at = kWomensCollegeColors, n = sizeof(kWomensCollegeColors) / sizeof(kWomensCollegeColors[0]);
#endif
  for (size_t i = 0; i < n; i++)
    if (at[i].espn_id == espn_id)
      return at[i].rgb;
  return 0;
}

// The same into ESPN's own form ("0067B9"), where ESPN left it empty.
inline void fill_hockey_color(League league, uint32_t espn_id, std::string &color) {
  const uint32_t rgb = color.empty() ? hockey_color(league, espn_id) : 0;
  if (rgb == 0)
    return;
  char hex[8];
  snprintf(hex, sizeof(hex), "%06X", (unsigned) (rgb & 0xFFFFFF));
  color = hex;
}
#endif

}  // namespace espn
