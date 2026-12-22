// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Text on a full-screen box: the banner (firmware/pages/message.yaml), the
// message card, the news card and, on one big game's screen, the no-game
// message (firmware/pages/gameday-live.yaml). The text
// takes the biggest font it fits in, centered; past the smallest it rolls up
// slowly, holding at the top and the bottom.
#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL
#include <cstdint>
#include <cstring>

#include <lvgl.h>

#include "card_size.h"

namespace esphome::gameday {

static constexpr int32_t kBoardRollPxPerS = 12;  // the boot screen's scroll speed
static constexpr uint32_t kBoardRollHoldMs = 2000;

inline void board_roll_y_(void *label, int32_t v) { lv_obj_set_y((lv_obj_t *) label, v); }

// True when every word of text fits on a line w wide in font, so wrapping
// never cuts one in two. A word ends where LVGL may wrap: at a space or a line
// break, or after one of LV_TXT_BREAK_CHARS ("-", ",", "."), which stays on
// the word's line. A word is measured from a copy on the stack; one longer
// than the copy holds doesn't fit.
inline bool board_words_fit(const char *text, const lv_font_t *font, int32_t w) {
  char word[48];
  size_t n = 0;
  for (const char *p = text;; p++) {
    if (*p != '\0' && *p != ' ' && *p != '\n') {
      if (n + 1 >= sizeof(word))
        return false;
      word[n++] = *p;
      if (strchr(LV_TXT_BREAK_CHARS, *p) == nullptr)
        continue;
    }
    if (n > 0) {
      word[n] = '\0';
      lv_point_t sz{};
      lv_text_get_size(&sz, word, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
      if (sz.x > w)
        return false;
      n = 0;
    }
    if (*p == '\0')
      return true;
  }
}

// fonts: biggest first. H is the box's height, the card's by default (the
// news card's headline sits under its top line). W is its width, the card's
// by default; the banner, which is over the whole screen, gives the screen's.
// A line is a pixel short of the box at each side. whole_words passes over a
// font that would cut a word in two at the wrap (board_words_fit), down to
// the last, which is used whatever it does; a font whose words fit only on a
// line as wide as the box ("upcoming" is 128 px in spleen_32) gets that line.
// Returns how long one pass of a rolling text takes in ms, 0 when it stands
// still.
inline uint32_t board_text(lv_obj_t *box, lv_obj_t *label, const char *text, const lv_font_t *const *fonts,
                           size_t n_fonts, int32_t H = kCardH, int32_t W = 0, bool whole_words = false) {
  if (W <= 0)
    W = card_w();
  lv_obj_set_size(box, W, H);
  lv_anim_delete(label, board_roll_y_);
  const lv_font_t *font = fonts[n_fonts - 1];
  int32_t line_w = W - 2;
  lv_point_t sz{};
  for (size_t i = 0; i < n_fonts; i++) {
    font = fonts[i];
    line_w = W - 2;
    bool cut = whole_words && !board_words_fit(text, font, line_w);
    if (cut && board_words_fit(text, font, W)) {
      line_w = W;
      cut = false;
    }
    lv_text_get_size(&sz, text, font, 0, 0, line_w, LV_TEXT_FLAG_NONE);
    if (sz.y <= H && (!cut || i + 1 == n_fonts))
      break;
  }
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_width(label, line_w);
  lv_label_set_text(label, text);
  lv_obj_set_x(label, (W - line_w) / 2);
  if (sz.y <= H) {
    lv_obj_set_y(label, (H - sz.y) / 2);
    return 0;
  }
  // Top lines first, then up to the last line and back.
  const int32_t travel = sz.y - H;
  const uint32_t ms = (uint32_t) travel * 1000 / kBoardRollPxPerS;
  lv_obj_set_y(label, 0);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, label);
  lv_anim_set_exec_cb(&a, board_roll_y_);
  lv_anim_set_values(&a, 0, -travel);
  lv_anim_set_duration(&a, ms);
  lv_anim_set_delay(&a, kBoardRollHoldMs);
  lv_anim_set_repeat_delay(&a, kBoardRollHoldMs);
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_start(&a);
  return kBoardRollHoldMs + ms + kBoardRollHoldMs;
}

}  // namespace esphome::gameday
#endif
