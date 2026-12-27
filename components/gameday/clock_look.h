// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Clock page's looks by number, the clklook setting (kept in wake.h's
// WakePrefs); clock_looks.h draws them.
#pragma once

#include <cstdint>

namespace espn {

// What the apps send, and a new look goes at the end.
enum class ClkLook : uint8_t { DIGITAL, NIXIE, WALL, NIGHT, FLIP, BULBS, SKY };
constexpr uint8_t kClkLooks = 7;
constexpr ClkLook kClkFirst = ClkLook::SKY;  // until somebody picks one

// Saved as its number, but for Digital: 0 is what the spare byte held before
// there were looks, so it means nobody has picked one.
constexpr uint8_t kClkDigitalSaved = 0xFF;
inline uint8_t clk_look_saved(uint8_t look) { return look == (uint8_t) ClkLook::DIGITAL ? kClkDigitalSaved : look; }
inline uint8_t clk_look_from_saved(uint8_t saved) {
  if (saved == kClkDigitalSaved)
    return (uint8_t) ClkLook::DIGITAL;
  return saved == 0 || saved >= kClkLooks ? (uint8_t) kClkFirst : saved;
}

}  // namespace espn
