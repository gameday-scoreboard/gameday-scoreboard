// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <mutex>

namespace esphome::gameday {

// Held around every PNG decode. pngle 1.1.0 keeps the pixel it is on in one
// static buffer for all its decoders (adjust_color), so an upload checked on
// the web server's task while the main loop decoded a logo or a picture left
// wrong colors in it.
inline std::mutex &png_lock() {
  static std::mutex lock;
  return lock;
}

}  // namespace esphome::gameday
