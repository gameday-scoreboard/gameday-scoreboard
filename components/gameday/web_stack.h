// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <cstdint>

namespace esphome {
namespace gameday {

// The web server task's stack, in bytes (web_stack.cpp). ESPHome's own is
// 4,512; the deepest request measured used 4,092 of it. With the picture
// library, a Waveshare panel filled to 200 pictures by upload (a 1,500-frame
// GIF, a 1 MB GIF, renames, 25-picture deletes) used 4,612 of these 5,632,
// all of it by the 50th upload (web_stack in /gameday/heap, 2026-12-16).
// Raise it if a change to an upload, rename or delete leaves under 800 free.
static constexpr uint32_t WEB_STACK_SIZE = 5632;

}  // namespace gameday
}  // namespace esphome
