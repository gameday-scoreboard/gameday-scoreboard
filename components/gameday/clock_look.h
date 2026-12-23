// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Clock page's looks by number, the clklook setting (kept in wake.h's
// WakePrefs); clock_looks.h draws them.
#pragma once

#include <cstdint>

namespace espn {

// PLAIN is the page's own lines of text, what the Clock has always shown.
// Saved, and what the apps send: a new look goes at the end.
enum class ClkLook : uint8_t { PLAIN, NIXIE, WALL, NIGHT, FLIP, TEAM, BULBS, SKY };
constexpr uint8_t kClkLooks = 8;

}  // namespace espn
