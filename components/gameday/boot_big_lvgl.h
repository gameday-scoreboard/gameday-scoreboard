// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Puts the start-up and setup screens' plan for a big screen (boot_big.h) on
// their LVGL objects. firmware/pages/boot.yaml owns the objects.
#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL
#include <lvgl.h>

#include "boot_big.h"

namespace esphome::gameday {

inline ::espn::BootShape boot_shape() {
  lv_display_t *d = lv_display_get_default();
  return ::espn::boot_shape((int) lv_display_get_horizontal_resolution(d), (int) lv_display_get_vertical_resolution(d));
}

struct BootWidgets {
  lv_obj_t *title, *rule, *bar;
  lv_obj_t *line[4];
  const lv_font_t *f8, *f12, *f16, *f24, *f32;
  const lv_font_t *font(int px) const {
    return px >= 32 ? f32 : px >= 24 ? f24 : px >= 16 ? f16 : px >= 12 ? f12 : f8;
  }
};

// Only a font or color that changed is set: this runs twice a second, and
// setting a style draws the object again and restarts a line's scroll.
inline void boot_set_font(lv_obj_t *o, const lv_font_t *f) {
  if (lv_obj_get_style_text_font(o, LV_PART_MAIN) != f)
    lv_obj_set_style_text_font(o, f, 0);
}

inline void boot_place(lv_obj_t *o, const ::espn::BootBox &b) {
  lv_obj_set_hidden(o, b.h == 0);
  if (b.h == 0)
    return;
  lv_obj_set_pos(o, b.x, b.y);
  lv_obj_set_width(o, b.w);
}

// Places the title, the rule, the bar and the four lines. The caller writes
// the lines' text and shows or hides the bar.
inline void boot_apply(const BootWidgets &ui, const ::espn::BootPlan &p) {
  boot_place(ui.title, p.title);
  if (p.title.h != 0)
    boot_set_font(ui.title, ui.font(p.title.h));
  boot_place(ui.rule, p.rule);
  if (p.rule.h != 0)
    lv_obj_set_height(ui.rule, p.rule.h);
  if (p.bar.h != 0) {
    lv_obj_set_pos(ui.bar, p.bar.x, p.bar.y);
    lv_obj_set_size(ui.bar, p.bar.w, p.bar.h);
  }
  for (int i = 0; i < 4; i++) {
    lv_obj_t *l = ui.line[i];
    if (p.row[i].font == 0)
      continue;
    boot_set_font(l, ui.font(p.row[i].font));
    const lv_color_t c = lv_color_hex(p.row[i].white ? 0xFFFFFF : 0xB0B8C4);
    if (!lv_color_eq(lv_obj_get_style_text_color(l, LV_PART_MAIN), c))
      lv_obj_set_style_text_color(l, c, 0);
    lv_obj_set_pos(l, p.x, p.row[i].y);
    lv_obj_set_width(l, p.w);
  }
}

// The square's bigger QR code, sized the first time one shows, since most
// boots show none. True when the code has to be encoded again. Its buffer
// (about 1.3 KB) is in PSRAM.
inline bool boot_qr_fit(lv_obj_t *box, lv_obj_t *qr) {
  const lv_draw_buf_t *buf = lv_canvas_get_draw_buf(qr);
  const int size = ::espn::BOOT_QR_SQUARE;
  if (boot_shape() != ::espn::BootShape::SQUARE || buf == nullptr || buf->header.w == (uint32_t) size)
    return false;
  lv_obj_set_pos(box, (128 - size) / 2, 0);
  lv_obj_set_size(box, size, size);
  lv_qrcode_set_size(qr, size);
  return true;
}

// The joined moment's canvas at the whole screen. Its own buffer is 128x64;
// a bigger screen gets one of its size (32 KB of PSRAM) the first time it
// joins a network it was just given, at most once a boot. Without the memory
// the confetti stays in the corner.
inline void boot_canvas_fit(lv_obj_t *canvas, int w, int h) {
  const lv_draw_buf_t *buf = lv_canvas_get_draw_buf(canvas);
  if (buf != nullptr && (int) buf->header.w >= w && (int) buf->header.h >= h)
    return;
  lv_draw_buf_t *big = lv_draw_buf_create(w, h, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
  if (big == nullptr)
    return;
  lv_draw_buf_clear(big, nullptr);
  lv_canvas_set_draw_buf(canvas, big);
  lv_obj_set_size(canvas, w, h);
}

}  // namespace esphome::gameday
#endif
