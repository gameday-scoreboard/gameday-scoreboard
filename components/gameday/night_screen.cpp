// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// The goodnight screen: for the 8 seconds before the night schedule turns the
// screen off (night.h), the panel says so over whatever is on, until when,
// and what brings it back, so a dark panel doesn't look broken. On LVGL's top
// layer, made when it goes up and deleted when it comes down, so it holds no
// memory the rest of the day.
#include "gameday.h"

#ifdef USE_LVGL

namespace esphome::gameday {

void GamedayComponent::night_bye_draw(const lv_font_t *small, const lv_font_t *f12, const lv_font_t *mid, bool busy) {
  if (this->night_bye_box_ != nullptr) {
    lv_obj_delete(this->night_bye_box_);
    this->night_bye_box_ = nullptr;
  }
  if (!this->night_bye_up() || busy)
    return;
  lv_obj_t *box = this->night_bye_box_ = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(box, lv_color_hex(0x000000), 0);
  // Rows of one 64-high card, in the middle of a taller screen.
  const int32_t top = (lv_display_get_vertical_resolution(nullptr) - 64) / 2;
  auto line = [&](const char *text, const lv_font_t *font, uint32_t color, int32_t y) {
    lv_obj_t *l = lv_label_create(box);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, top + y);
  };
  const std::string until = ::espn::night_clock12(this->night_.end);
  if (lv_display_get_horizontal_resolution(nullptr) >= 128) {
    char text[40];
    snprintf(text, sizeof(text), "Screen off until %s", until.c_str());
    line("Good night", mid, 0xFFB000, 3);
    line(text, small, 0xFFFFFF, 24);
    line("Press the top button", small, 0x909090, 41);
    line("to turn it on", small, 0x909090, 51);
  } else {
    line("Good night", f12, 0xFFB000, 8);
    line("Off until", small, 0x909090, 28);
    line(until.c_str(), f12, 0xFFFFFF, 40);
  }
}

}  // namespace esphome::gameday

#endif  // USE_LVGL
