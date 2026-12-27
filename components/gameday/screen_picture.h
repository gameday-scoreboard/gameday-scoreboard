// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The picture the size of the screen that the pages drawn as one picture
// draw into: the Flights radar (pages/flights.yaml), the Weather page's sky
// (pages/weather.yaml), F1 (pages/f1.yaml) and the Clock's looks
// (pages/clock_big.yaml). RGB565 in PSRAM, made the first time a page needs
// it, so a panel that never shows one pays nothing.
// Only one page is up at a time, so they share the one picture, each on a
// canvas of its own. Each draws every pixel of every frame before it is
// shown, except the Clock, which draws what changed and starts over when the
// picture isn't its own (screen_picture_by).
// A frame goes to the screen through screen_picture_send, which marks only
// the rows that changed (frame_rows.h). Anything else that makes LVGL draw
// the canvas (a page opening, the canvas shown, the screen lit) draws it from
// this same picture, so a row left unmarked is never shown wrong.
#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL
#include <cstdint>
#include <new>

#include <lvgl.h>

#include "frame_rows.h"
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

// Each row's hash from the last frame sent, kept with the picture.
inline ::espn::FrameRows &screen_picture_rows() {
  static ::espn::FrameRows *rows = nullptr;
  if (rows == nullptr)
    rows = new (::espn::psram_alloc(sizeof(::espn::FrameRows))) ::espn::FrameRows();
  return *rows;
}

// The canvas the picture was last drawn for. Compared, never drawn on.
inline const lv_obj_t *&screen_picture_by() {
  static const lv_obj_t *by = nullptr;
  return by;
}

// Marks on a canvas only the rows of its w x h picture at px (stride pixels
// from one row to the next) that changed since the last frame sent with rows;
// a frame the same as the one before marks nothing. The picture starts at the
// canvas's top left corner.
inline void canvas_send_rows(lv_obj_t *canvas, ::espn::FrameRows &rows, const uint16_t *px, int stride, int w, int h) {
  ::espn::FrameBand band[::espn::kFrameBands];
  const int n = ::espn::frame_rows_bands(rows, px, stride, w, h, band);
  lv_area_t c;
  lv_obj_get_coords(canvas, &c);
  for (int i = 0; i < n; i++) {
    const lv_area_t a = {c.x1, c.y1 + band[i].y0, c.x2, c.y1 + band[i].y1};
    lv_obj_invalidate_area(canvas, &a);
  }
}

// canvas_send_rows for the canvas showing the shared picture.
inline void screen_picture_send(lv_obj_t *canvas) {
  lv_draw_buf_t *buf = screen_picture();
  screen_picture_by() = canvas;
  canvas_send_rows(canvas, screen_picture_rows(), reinterpret_cast<const uint16_t *>(buf->data),
                   (int) (buf->header.stride / 2), (int) buf->header.w, (int) buf->header.h);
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
