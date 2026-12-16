// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The picture the size of the screen that the pages drawn as one picture
// draw into: the Flights radar (pages/flights.yaml) and the Weather page's
// sky (pages/weather.yaml). RGB565 in PSRAM, made the first time a page
// needs it, so a panel that never shows either pays nothing. Only one page
// is up at a time and each draws every pixel of every frame before it is
// shown, so they share the one picture, each on a canvas of its own.
//
// A frame reaches the screen through screen_picture_send, which marks only
// the rows that changed since the frame before (picture_rows.h), in place of
// lv_obj_invalidate on the whole canvas: LVGL sends each marked area to the
// panel on the loop task, about 13 ms for a whole 128x64 screen. Whatever
// else makes LVGL draw the canvas (a page opening, a label moving, the
// canvas shown again, the screen lit again) draws it from this same picture,
// so a row left unmarked is never one the screen shows wrong.
#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL
#include <cstdint>
#include <new>

#include <lvgl.h>

#include "picture_rows.h"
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

// Each row's checksum from the last frame sent, kept with the picture.
inline uint64_t *screen_picture_sums() {
  static uint64_t *sums = nullptr;
  if (sums == nullptr) {
    const uint32_t h = screen_picture()->header.h;
    sums = static_cast<uint64_t *>(::espn::psram_alloc(h * sizeof(uint64_t)));
    for (uint32_t y = 0; y < h; y++)
      sums[y] = 0;
  }
  return sums;
}

// Marks on the canvas showing the picture only the rows that changed since
// the last frame sent; a frame the same as the one before sends nothing.
inline void screen_picture_send(lv_obj_t *canvas) {
  lv_draw_buf_t *buf = screen_picture();
  ::espn::RowBand band[::espn::kRowBands];
  const int n = ::espn::changed_rows(reinterpret_cast<const uint16_t *>(buf->data), (int) (buf->header.stride / 2),
                                     (int) buf->header.w, (int) buf->header.h, screen_picture_sums(), band);
  lv_area_t c;
  lv_obj_get_coords(canvas, &c);
  for (int i = 0; i < n; i++) {
    const lv_area_t a = {c.x1, c.y1 + band[i].y0, c.x2, c.y1 + band[i].y1};
    lv_obj_invalidate_area(canvas, &a);
  }
}

// lv_canvas_finish_layer, which draws the layer's texts into the picture,
// without the whole canvas invalidate it ends with: screen_picture_send marks
// what changed.
inline void screen_picture_finish_layer(lv_obj_t *canvas, lv_layer_t *layer) {
  lv_display_t *disp = lv_obj_get_display(canvas);
  lv_display_enable_invalidation(disp, false);
  lv_canvas_finish_layer(canvas, layer);
  lv_display_enable_invalidation(disp, true);
}

}  // namespace esphome::gameday

#endif  // USE_LVGL
