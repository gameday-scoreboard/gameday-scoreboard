// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The picture the size of the screen that the pages drawn as one picture
// draw into: the Flights radar (pages/flights.yaml) and the Weather page's
// sky (pages/weather.yaml). RGB565 in PSRAM, made the first time a page
// needs it, so a panel that never shows either pays nothing. Only one page
// is up at a time and each draws every pixel of every frame before it is
// shown, so they share the one picture, each on a canvas of its own.
#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL
#include <cstdint>
#include <new>

#include <lvgl.h>

#include "psram.h"

namespace esphome::gameday {

inline lv_draw_buf_t *screen_picture() {
  static lv_draw_buf_t *buf = nullptr;
  if (buf == nullptr) {
    lv_display_t *disp = lv_display_get_default();
    const int32_t w = lv_display_get_horizontal_resolution(disp), h = lv_display_get_vertical_resolution(disp);
    buf = new (::espn::psram_alloc(sizeof(lv_draw_buf_t))) lv_draw_buf_t();
    const uint32_t size = LV_DRAW_BUF_SIZE(w, h, LV_COLOR_FORMAT_RGB565);
    lv_draw_buf_init(buf, w, h, LV_COLOR_FORMAT_RGB565, 0, ::espn::psram_alloc(size), size);
    lv_draw_buf_set_flag(buf, LV_IMAGE_FLAGS_MODIFIABLE);
  }
  return buf;
}

}  // namespace esphome::gameday

#endif  // USE_LVGL
