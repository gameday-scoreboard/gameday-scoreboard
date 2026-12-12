// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The card: the picture a page draws, 64 tall and 64 or 128 wide. A wider or
// taller screen (three or four modules in a row, or two rows of two;
// panel_shape.h) shows it in its top left corner, so a page lays out from the card's size and not the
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

// The second area: the space a screen wider or taller than the card has
// left. Under the card on two rows of modules, beside it on four in a row
// (both card-sized), and a 64 wide column beside it on three in a row. w is
// its width. False on a screen with no room for one.
inline bool second_area(int32_t *x, int32_t *y, int32_t *w) {
  lv_display_t *d = lv_display_get_default();
  const int32_t dw = lv_display_get_horizontal_resolution(d), dh = lv_display_get_vertical_resolution(d);
  if (dh >= 2 * kCardH) {
    *x = 0;
    *y = kCardH;
    *w = kCardMaxW;
    return true;
  }
  if (dw >= kCardMaxW + kCardH) {
    *x = kCardMaxW;
    *y = 0;
    *w = dw - kCardMaxW < kCardMaxW ? dw - kCardMaxW : kCardMaxW;
    return true;
  }
  return false;
}

}  // namespace esphome::gameday
#endif
