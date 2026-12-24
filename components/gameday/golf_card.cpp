// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// The golf card's picture between games: a canvas in the card's box
// (gd_golf_card in firmware/pages/gameday-live.yaml) that golf_card_look.h
// paints a frame into, twenty times a second while the card is up. Made
// here rather than as a YAML widget: every widget in YAML is an object in
// static internal RAM. The canvas is made at the first turn and its buffer
// is in PSRAM, so a panel that never shows golf has neither.
#include "gameday.h"

#include <esp_heap_caps.h>

namespace esphome::gameday {

static const char *const TAG = "gameday.golfcard";

// Whether the picture's buffer is there, made on the first call. Asked
// before a turn starts, so a panel with no room for it keeps its board up
// rather than an empty box.
bool GamedayComponent::golf_card_room_() {
  GolfCard &c = *this->golf_;
  if (c.px != nullptr)
    return true;
  const int32_t w = card_w();
  c.px = (uint16_t *) heap_caps_calloc((size_t) w * kCardH, sizeof(uint16_t), MALLOC_CAP_SPIRAM);
  if (c.px == nullptr) {
    ESP_LOGW(TAG, "Golf card: no room for its picture, turn skipped");
    return false;
  }
  c.px_w = (int16_t) w;
  return true;
}

void GamedayComponent::golf_card_up(lv_obj_t *box) {
  if (this->golf_ == nullptr || box == nullptr)
    return;
  GolfCard &c = *this->golf_;
  if (c.canvas == nullptr && c.px != nullptr) {
    c.canvas = lv_canvas_create(box);
    lv_canvas_set_buffer(c.canvas, c.px, c.px_w, kCardH, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(c.canvas, 0, 0);
  }
  this->golf_card_frame_();
}

// The picture goes with the boards (golf_free_): nothing may point at its
// buffer once it is freed.
void GamedayComponent::golf_card_free_() {
  GolfCard &c = *this->golf_;
  if (c.canvas != nullptr)
    lv_obj_delete(c.canvas);
  c.canvas = nullptr;
  heap_caps_free(c.px);
  c.px = nullptr;
}

void GamedayComponent::golf_card_frame_() {
  GolfCard &c = *this->golf_;
  c.frame_ms = millis();
  if (c.canvas == nullptr || c.px == nullptr)
    return;
  ::espn::GolfCardCanvas cv;
  cv.px = c.px;
  cv.w = c.px_w;
  cv.h = kCardH;
  cv.stride = c.px_w;
  ::espn::golf_card_draw(cv, c.turn, c.frame_ms - c.turn_ms, c.frame_ms - c.since_ms, c.px_w >= 128);
  // Only the rows that changed go to the panel: the flag waves, the rest
  // mostly stands still
  const ::espn::FrameBand band = ::espn::frame_rows_changed(c.rows, cv.px, cv.stride, cv.w, cv.h);
  if (band.any()) {
    lv_area_t a;
    lv_obj_get_coords(c.canvas, &a);
    a.y2 = a.y1 + band.y1;
    a.y1 += band.y0;
    lv_obj_invalidate_area(c.canvas, &a);
  }
}

}  // namespace esphome::gameday
