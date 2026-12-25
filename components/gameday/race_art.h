// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The shapes a racing series' own data comes in: its cars' colors
// (nascar_paint.h), its car's pictures (nascar_car_art.h) and its tracks
// (race_tracks.h). racing_board.h's table of series points at them.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>

#include "racing_page.h"

#if RACING_BOARDS()

namespace espn {

struct CarPaint {
  uint32_t body, trim, ink;
};

// One car's colors in a series' list.
struct PaintRow {
  uint8_t num;               // car_key
  uint16_t body, trim, ink;  // as the panel's pixels, to keep the list small
  constexpr PaintRow(uint8_t n, uint32_t b, uint32_t t, uint32_t i)
      : num(n), body(f1_565(b)), trim(f1_565(t)), ink(f1_565(i)) {}
};

// The most entries a series' art table has; 255 is a pixel with nothing there.
constexpr int kCarEntries = 255;

struct CarSprite {
  uint8_t w, h;
  const uint8_t (*row)[2];  // each row's first pixel and how many
  const uint8_t *px;        // those pixels, row by row: an entry in the art's table
  uint8_t dw, dh;           // a digit's size
  const uint8_t *digit;     // ten of them, two pixels a byte, each row a whole number of bytes
  int8_t at[3][2];          // the top left of one digit, then of two
};

// A series' car: the table its pictures share, and one for each place on the page.
struct CarArt {
  // The light whatever the paint is (red, green, blue), then how much of the
  // body's color and of the trim's, all (v / 255)^2 * 6 in linear light, and
  // how solid the pixel is.
  const uint8_t (*table)[6];
  uint8_t entries;
  const CarSprite *far, *near, *side64;  // the field's two lanes, and both on one module
  const CarSprite *hero, *hero64;        // one car across the panel, and on one module
};

struct RaceTrack {
  const char *word;         // in the race's name on the board
  const uint8_t (*pt)[2];   // the outline, as F1Outline's
  uint8_t n;
  bool road;                // a road or street course, not an oval
};

}  // namespace espn

#endif  // RACING_BOARDS()
