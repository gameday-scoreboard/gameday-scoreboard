// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// Lacrosse's box score between the two scores of a 64 wide board
// (lacrosse.h draws it). It borrows the field strip's canvas and buffer, which
// only a wide board draws on.
#include "gameday.h"
#include "lacrosse.h"

#if SPORT_LACROSSE()

namespace esphome::gameday {

void GamedayComponent::lacrosse_grid(lv_obj_t *canvas) {
  const ::espn::LacrosseQuarters q = ::espn::lacrosse_quarters(this->game_);
  lv_draw_buf_t *buf = lv_canvas_get_draw_buf(canvas);
  const bool on = ::espn::lacrosse_grid_fits(q) && buf != nullptr && buf->data != nullptr;
  lv_obj_set_hidden(canvas, !on);
  if (!on)
    return;
  constexpr int32_t w = ::espn::kLacrosseGridW, h = ::espn::kLacrosseGridH;
  uint16_t *px = (uint16_t *) buf->data;
  if (lv_obj_get_style_width(canvas, LV_PART_MAIN) != w) {
    lv_canvas_set_buffer(canvas, px, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_size(canvas, w, h);
  }
  lv_obj_set_pos(canvas, ::espn::lacrosse_grid_x(card_w(), this->game_.team_score, this->game_.opp_score), 42);
  const uint32_t ours = ::espn::row_name_rgb(::espn::parse_color(this->game_.team_color));
  const uint32_t theirs =
      ::espn::lacrosse_grid_opp_rgb(ours, ::espn::row_name_rgb(::espn::parse_color(this->game_.opp_color)),
                                    ::espn::row_name_rgb(this->game_.opp_alt));
  ::espn::lacrosse_grid_draw(px, q, ::espn::rgb565(ours), ::espn::rgb565(theirs));
  lv_obj_invalidate(canvas);
}

}  // namespace esphome::gameday

#endif  // SPORT_LACROSSE()
