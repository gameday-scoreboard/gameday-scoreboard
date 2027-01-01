// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's looks as a setting: which ones the owner picked. Apart
// from the page so the set request parser (set_request.h) reads them without
// the drawing code.
#pragma once

#include <cstddef>
#include <cstdint>

#include "scene_words.h"

namespace espn {

// The looks, in the order of the fllooks words and of fllook, which is one
// more than these: the radar, all around you, the flight board, the trip, the
// tilted radar, ride along, the night map and the globe. The first four keep
// the fllook numbers of the looks owners had before: 1 was the first radar
// and 2 out the window. Saved, so the order stays.
enum class FlLook : uint8_t { SCOPE, AROUND, BOARD, TRIP, TILT, RIDE, NIGHT, GLOBE, COUNT };
constexpr uint8_t kFlLooks = (uint8_t) FlLook::COUNT;
constexpr uint8_t kFlAllLooks = 0xFF;
static_assert(kFlLooks == 8, "a ninth look needs wider bits here and in scene_words.h");
inline constexpr const char *kFlLookKeys[] = {"radar", "around", "board", "trip", "tilted", "ride", "night", "globe"};

constexpr uint8_t fl_look_bit(FlLook l) { return (uint8_t) (1u << (uint8_t) l); }

// "night,radar" to the look bits; 0 for a list with an unknown word, a repeat
// or nothing in it.
inline uint8_t fl_looks_from(const char *s) { return scene_bits_from(s, kFlLookKeys, kFlLooks); }

// The look bits as "radar,around,board,...", in that order.
constexpr size_t kFlLooksText = 56;
inline void fl_looks_text(uint8_t bits, char *out, size_t n) { scene_bits_text(bits, kFlLookKeys, kFlLooks, out, n); }

// fllook, the setting from before fllooks: 0 every look takes turns, 1 to 8
// that look alone. Two to seven looks read back as 0.
constexpr uint8_t kFlLookPicks = kFlLooks + 1;
inline uint8_t fl_looks_of_pick(uint8_t pick) {
  return pick >= 1 && pick < kFlLookPicks ? (uint8_t) (1u << (pick - 1)) : kFlAllLooks;
}
inline uint8_t fl_pick_of_looks(uint8_t bits) {
  for (uint8_t k = 0; k < kFlLooks; k++)
    if (bits == (1u << k))
      return (uint8_t) (k + 1);
  return 0;
}

// The saved looks, checked against the pick saved beside them: older firmware
// knows only the pick, so when the two disagree it was changed there since.
inline uint8_t fl_looks_loaded(uint8_t bits, uint8_t pick) {
  return bits != 0 && fl_pick_of_looks(bits) == pick ? bits : fl_looks_of_pick(pick);
}

// flside, what the radar has beside its scope: 0 one plane in full, 1 the
// closest planes.
constexpr uint8_t kFlSides = 2;

}  // namespace espn
