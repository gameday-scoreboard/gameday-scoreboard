// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The card: the picture a page draws, 64 tall and 64 or 128 wide. A bigger
// screen (four modules in a row, or two rows of two; panel_shape.h) shows it
// in its top left corner, so a page lays out from the card's size and not the
// screen's.
#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL
#include <cstdint>

#include <lvgl.h>

namespace esphome::gameday {

static constexpr int32_t kCardMaxW = 128;
static constexpr int32_t kCardH = 64;

inline int32_t card_w() {
  const int32_t w = lv_display_get_horizontal_resolution(lv_display_get_default());
  return w < kCardMaxW ? w : kCardMaxW;
}

// The second area: the card-sized space a bigger screen has left, under the
// card on two rows of modules and beside it on four in a row. False on a
// screen with no room for one.
inline bool second_area(int32_t *x, int32_t *y) {
  lv_display_t *d = lv_display_get_default();
  const int32_t w = lv_display_get_horizontal_resolution(d), h = lv_display_get_vertical_resolution(d);
  if (h >= 2 * kCardH) {
    *x = 0;
    *y = kCardH;
    return true;
  }
  if (w >= 2 * kCardMaxW) {
    *x = kCardMaxW;
    *y = 0;
    return true;
  }
  return false;
}

}  // namespace esphome::gameday
#endif
