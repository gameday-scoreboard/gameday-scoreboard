// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#include "fx_stage.h"

#ifdef USE_LVGL
#include <cstring>

#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome::gameday {

static const char *const TAG = "fx_stage";

FxStage &FxStage::get() {
  // On the heap: the build sits at its static RAM cap.
  static FxStage *one = new FxStage();  // NOLINT(cppcoreguidelines-owning-memory)
  return *one;
}

bool FxStage::begin(lv_obj_t *page, int width, int height) {
  if (this->img_ != nullptr && width == this->w_ && height == this->h_)
    return true;
  if (this->img_ != nullptr || page == nullptr || width <= 0 || height <= 0)
    return false;
  // Three bytes a pixel covers both formats an effect draws in. External
  // RAM first, as the effect's own frame is.
  RAMAllocator<uint8_t> alloc;
  this->buf_ = alloc.allocate((size_t) width * height * 3);
  if (this->buf_ == nullptr) {
    ESP_LOGW(TAG, "No memory for a sliding effect: it changes with a cut");
    return false;
  }
  memset(this->buf_, 0, (size_t) width * height * 3);
  this->w_ = width;
  this->h_ = height;
  this->dsc_.header.magic = LV_IMAGE_HEADER_MAGIC;
  this->dsc_.header.cf = LV_COLOR_FORMAT_RGB565;
  this->dsc_.header.w = width;
  this->dsc_.header.h = height;
  this->dsc_.header.stride = width * 2;
  this->dsc_.data_size = (uint32_t) width * height * 2;
  this->dsc_.data = this->buf_;
  this->img_ = lv_image_create(page);
  lv_obj_set_pos(this->img_, 0, 0);
  lv_obj_set_size(this->img_, width, height);
  lv_image_set_src(this->img_, &this->dsc_);
  lv_obj_add_flag(this->img_, LV_OBJ_FLAG_HIDDEN);
  return true;
}

void FxStage::show(bool on) {
  this->on_ = on;
  if (this->img_ == nullptr)
    return;
  if (on)
    lv_obj_remove_flag(this->img_, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_add_flag(this->img_, LV_OBJ_FLAG_HIDDEN);
}

void FxStage::draw_pixels_internal(int x_start, int y_start, int w, int h, const uint8_t *ptr,
                                   display::ColorBitness bitness, bool big_endian, int x_offset, int y_offset,
                                   int x_pad) {
  // An effect sends the whole frame in one block.
  if (this->img_ == nullptr || x_start != 0 || y_start != 0 || w != this->w_ || h != this->h_ || x_offset != 0 ||
      y_offset != 0 || x_pad != 0)
    return;
  const bool rgb565 = bitness == display::COLOR_BITNESS_565;
  const uint32_t bpp = rgb565 ? 2 : 3;
  const auto cf = rgb565 ? LV_COLOR_FORMAT_RGB565 : LV_COLOR_FORMAT_RGB888;
  const size_t n = (size_t) w * h;
  if (rgb565 && !big_endian) {
    memcpy(this->buf_, ptr, n * 2);
  } else if (rgb565) {
    for (size_t i = 0; i < n * 2; i += 2) {
      this->buf_[i] = ptr[i + 1];
      this->buf_[i + 1] = ptr[i];
    }
  } else {
    // 24 bit is blue first in memory, as LVGL has it.
    memcpy(this->buf_, ptr, n * 3);
  }
  if (this->dsc_.header.cf != cf) {
    this->dsc_.header.cf = cf;
    this->dsc_.header.stride = w * bpp;
    this->dsc_.data_size = (uint32_t) w * h * bpp;
    lv_image_set_src(this->img_, &this->dsc_);
  }
  this->frames_++;
  lv_obj_invalidate(this->img_);
}

}  // namespace esphome::gameday

#endif  // USE_LVGL
