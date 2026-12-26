// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A picture over the whole screen, whatever page is up: a black box on
// LVGL's top layer with PictureCard's canvas in the middle. Show now
// (media_card.cpp) and the owner's rotation (rotation_screen.cpp) draw with
// it. Main loop only. Only the firmware build compiles this.
#pragma once

#include <cstring>

#include "esphome/core/defines.h"
#ifdef USE_LVGL
#include <lvgl.h>
#endif

#include "picture_card.h"

namespace esphome::gameday {

class PictureOver {
 public:
  // The picture in card, pixel for pixel, or half size when it is wider
  // than the screen. front: over everything else on the top layer, for a
  // picture somebody just asked for; else under it, so a banner or the heat
  // mark still shows. The box is made the first time.
  void up(const PictureCard &card, bool front) {
    if (this->box_ == nullptr) {
      this->box_ = lv_obj_create(lv_layer_top());
      lv_obj_remove_style_all(this->box_);
      lv_obj_set_style_bg_color(this->box_, lv_color_hex(0x000000), 0);
      lv_obj_set_style_bg_opa(this->box_, LV_OPA_COVER, 0);
      lv_obj_remove_flag(this->box_, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_remove_flag(this->box_, LV_OBJ_FLAG_CLICKABLE);
      this->img_ = lv_image_create(this->box_);
    }
    lv_display_t *disp = lv_display_get_default();
    const int32_t W = lv_display_get_horizontal_resolution(disp), H = lv_display_get_vertical_resolution(disp);
    const uint16_t w = card.width(), h = card.height();
    lv_obj_set_pos(this->box_, 0, 0);
    lv_obj_set_size(this->box_, W, H);
    memset(&this->dsc_, 0, sizeof(this->dsc_));
    this->dsc_.header.magic = LV_IMAGE_HEADER_MAGIC;
    this->dsc_.header.cf = LV_COLOR_FORMAT_RGB565;
    this->dsc_.header.w = w;
    this->dsc_.header.h = h;
    this->dsc_.header.stride = w * 2;
    this->dsc_.data = card.pixels();
    this->dsc_.data_size = (uint32_t) w * h * 2;
    lv_image_set_src(this->img_, &this->dsc_);
    lv_obj_set_size(this->img_, w, h);
    lv_image_set_pivot(this->img_, w / 2, h / 2);
    lv_image_set_scale(this->img_, ::espn::pic_scale(w, W));
    lv_obj_center(this->img_);
    this->front(front);
    lv_obj_remove_flag(this->box_, LV_OBJ_FLAG_HIDDEN);
  }
  void front(bool on) {
    if (this->box_ == nullptr)
      return;
    if (on)
      lv_obj_move_foreground(this->box_);
    else
      lv_obj_move_background(this->box_);
  }
  // Call before PictureCard frees its canvas: nothing points at it after.
  void down() {
    if (this->box_ == nullptr)
      return;
    lv_obj_add_flag(this->box_, LV_OBJ_FLAG_HIDDEN);
    lv_image_set_src(this->img_, nullptr);
  }
  // A GIF's next frame is on the canvas. The build keeps no image cache: a
  // redraw reads the canvas.
  void frame() { lv_obj_invalidate(this->img_); }

 protected:
  lv_obj_t *box_{nullptr};
  lv_obj_t *img_{nullptr};
  lv_image_dsc_t dsc_{};  // points at PictureCard's canvas
};

}  // namespace esphome::gameday
