// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What a look of the Flights page draws from, and on. A look is one function
// in its own file (flights_radar.h, flights_sky.h, flights_board.h,
// flights_trip.h) that
// turns the planes as they are now into a frame: pixels on a canvas and
// lines of text on labels over it, in the panel's Spleen fonts. The frame is
// the F1 page's (racing_page.h: F1Frame, f1_px, f1_line, f1_disc, f1_rect,
// f1_box, f1_text), and covers the whole screen: 64x64, 128x64, 256x64 or
// 128x128. A look reads the size from the frame and lays itself out for it.
//
// The page's messages (no town, looking for planes, none in range, the data
// paused) are not a look's: firmware/pages/flights.yaml draws those, and
// calls a look only with at least one plane.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cmath>

#include "flights.h"
#include "flights_settings.h"
#include "racing_page.h"

namespace espn {

class AreaMap;  // area_map.h

struct FlScene {
  const Sky *sky{nullptr};      // the planes now, nearest first, all within radius_km; n >= 1
  uint8_t card{0};              // sky->p[card] is the plane the look is about
  const Route *route{nullptr};  // its route when one is known and fits the plane, else nullptr
  Cpa cpa{};                    // when and how close it passes; cpa_overhead(cpa): about to pass overhead
  float radius_km{16.0f};       // how far out the page looks: the radar's outer ring
  const char *radius{""};       // the same as the owner set it, "10 mi"
  bool metric{false};
  float home_lat{NAN}, home_lon{NAN};
  const AreaMap *map{nullptr};  // the area around home, nullptr until the panel has it
  bool quiet{false};  // nothing within the owner's distance: these are the planes farther out (fl_look_quiet)
  uint8_t side{0};  // flside, what the radar has beside its scope (flights_settings.h)
  uint32_t look_ms{0};  // since this look came up, for one that plays from its start (set by fl_draw_turn)
  uint32_t ms{0};  // since the page came up, for what moves (a sweep, a plane crossing)
  int64_t utc{0};  // seconds since 1970, for where the sun is; 0 before the clock is set
  int8_t hour{-1};  // the hour where the panel is, 0 to 23; -1 before the clock is set
  FlRare rare{FlRare::NONE};  // why the card's plane is rare while its banner shows (flights_rare.h), else NONE
};

constexpr uint32_t kFlWhite = 0xFFFFFF, kFlLight = 0xC0C0C0, kFlGrey = 0x909090, kFlDim = 0x404040,
                   kFlGold = 0xFFB000, kFlCyan = 0x40E0FF, kFlGreen = 0x40D040, kFlOrange = 0xFF8040,
                   kFlRed = 0xFF2020;

// Every look starts here: the last frame's pixels and texts gone.
inline void fl_frame_clear(F1Frame &f) {
  f1_rect(f, 0, 0, f.w - 1, f.h - 1, 0x000000);
  f.nt = 0;
}

}  // namespace espn
