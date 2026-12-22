// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A canvas over every page, on LVGL's top layer, for something somebody asked
// to see: nothing under it stops or has to come back. Its pixels (2 bytes
// each) are in PSRAM, taken when it goes up and freed when it comes down.
// Main loop only.
#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL
#include <esp_heap_caps.h>
#include <lvgl.h>

#include "celebrate_fx.h"

namespace esphome::gameday {

struct TopCanvas {
  lv_obj_t *box{nullptr}, *canvas{nullptr};
  uint16_t *px{nullptr};
  int w{0}, h{0};

  // False while PSRAM has no room; the caller tries again later.
  bool up() {
    if (this->box != nullptr)
      return true;
    this->w = lv_display_get_horizontal_resolution(nullptr);
    this->h = lv_display_get_vertical_resolution(nullptr);
    this->px = (uint16_t *) heap_caps_calloc((size_t) this->w * this->h, sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    if (this->px == nullptr)
      return false;
    this->box = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(this->box);
    lv_obj_set_size(this->box, this->w, this->h);
    lv_obj_remove_flag(this->box, LV_OBJ_FLAG_SCROLLABLE);
    this->canvas = lv_canvas_create(this->box);
    lv_canvas_set_buffer(this->canvas, this->px, this->w, this->h, LV_COLOR_FORMAT_RGB565);
    return true;
  }
  void down() {
    if (this->box != nullptr)
      lv_obj_delete(this->box);  // and its canvas
    this->box = this->canvas = nullptr;
    heap_caps_free(this->px);
    this->px = nullptr;
  }
  void hide(bool on) {
    if (on)
      lv_obj_add_flag(this->box, LV_OBJ_FLAG_HIDDEN);
    else
      lv_obj_remove_flag(this->box, LV_OBJ_FLAG_HIDDEN);
  }
  ::espn::CelebFrame frame() const {
    ::espn::CelebFrame f;
    f.px = this->px;
    f.w = this->w;
    f.h = this->h;
    f.stride = (int) (lv_canvas_get_draw_buf(this->canvas)->header.stride / 2);
    return f;
  }
  void drawn() const { lv_obj_invalidate(this->canvas); }
};

}  // namespace esphome::gameday
#endif
