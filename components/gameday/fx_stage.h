// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// An effect on a page that slides. An effect paints the panel itself with
// LVGL paused, so LVGL can't move it. While a page change slides to or from
// the Effects page, the effect draws here instead: each frame is copied into
// a picture on the Effects page, and LVGL, running again, slides that page
// like any other. The effect keeps playing the whole way. When the slide
// ends the effect gets the panel back, or stops.
#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL
#include <lvgl.h>

#include <cstdint>

#include "esphome/components/display/display.h"

namespace esphome::gameday {

class FxStage : public display::Display {
 public:
  static FxStage &get();
  // The picture, on the Effects page, the size of the screen. False when
  // there is no memory for it: the change is then a cut for the effect.
  bool begin(lv_obj_t *page, int width, int height);
  void show(bool on);
  bool on() const { return this->on_; }
  uint32_t frames() const { return this->frames_; }

  void update() override {}
  void draw_pixel_at(int x, int y, Color color) override {}
  display::DisplayType get_display_type() override { return display::DisplayType::DISPLAY_TYPE_COLOR; }

 protected:
  void draw_pixels_internal(int x_start, int y_start, int w, int h, const uint8_t *ptr, display::ColorBitness bitness,
                            bool big_endian, int x_offset, int y_offset, int x_pad) override;
  int get_width_internal() override { return this->w_; }
  int get_height_internal() override { return this->h_; }

  lv_obj_t *img_{nullptr};
  uint8_t *buf_{nullptr};
  lv_image_dsc_t dsc_{};
  uint32_t frames_{0};
  int w_{0};
  int h_{0};
  bool on_{false};
};

}  // namespace esphome::gameday

#endif  // USE_LVGL
