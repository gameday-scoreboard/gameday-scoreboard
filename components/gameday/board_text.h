// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Text on a full-screen box: the banner (firmware/pages/message.yaml), the
// message card, the news card and, on one big game's screen, the no-game
// message (firmware/pages/gameday-live.yaml). The text
// takes the biggest font it fits in, centered; past the smallest it rolls up
// slowly, holding at the top and the bottom. A time, a price or a score stays
// on one line in all of them.
#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL
#include <cstdint>
#include <cstring>

#include <lvgl.h>

#include "card_size.h"
#include "psram.h"

namespace esphome::gameday {

static constexpr int32_t kBoardRollPxPerS = 12;  // the boot screen's scroll speed
static constexpr uint32_t kBoardRollHoldMs = 2000;

inline void board_roll_y_(void *label, int32_t v) { lv_obj_set_y((lv_obj_t *) label, v); }

// LVGL may wrap at a space, or after one of LV_TXT_BREAK_CHARS ("-", ",", ".",
// ":"), which stays on its word's line, so by itself it makes "7:" and "30" of
// 7:30. True when the letter at p is one of those inside a number, where no
// line may end: a digit follows, and before it is a digit (7:30, 110-98,
// 1,250), a "$" ($.50) or nothing (-5, .300). After a letter it ends a word
// ("Sat,7:30").
inline bool board_in_number(const char *text, const char *p) {
  if (*p == '\0' || strchr(":.,-", *p) == nullptr || p[1] < '0' || p[1] > '9')
    return false;
  const char before = p == text ? ' ' : p[-1];
  return (before >= '0' && before <= '9') || before == '$' || before == ' ' || before == '\n';
}

// How long the word at p is, in bytes. It ends before a space or a line break,
// or after a letter LVGL may wrap at, unless that one is inside a number.
// number says whether the word has one of those. With numbers false they end
// the word too, as in LVGL.
inline size_t board_word_len(const char *text, const char *p, bool *number, bool numbers = true) {
  *number = false;
  size_t n = 0;
  while (p[n] != '\0' && p[n] != ' ' && p[n] != '\n') {
    const char *c = p + n++;
    if (numbers && board_in_number(text, c))
      *number = true;
    else if (strchr(LV_TXT_BREAK_CHARS, *c) != nullptr)
      break;
  }
  return n;
}

// True when every word of text fits on a line w wide in font, so wrapping
// never cuts one in two. words false looks only at the numbers with one of
// those letters inside, numbers false lets them wrap there. A word is measured
// from a copy on the stack; one longer than the copy holds doesn't fit.
inline bool board_words_fit(const char *text, const lv_font_t *font, int32_t w, bool words = true,
                            bool numbers = true) {
  char word[48];
  for (const char *p = text; *p != '\0';) {
    bool number;
    const size_t n = board_word_len(text, p, &number, numbers);
    if (n == 0) {  // a space or a line break
      p++;
      continue;
    }
    if (words || number) {
      if (n >= sizeof(word))
        return false;
      memcpy(word, p, n);
      word[n] = '\0';
      lv_point_t sz{};
      lv_text_get_size(&sz, word, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
      if (sz.x > w)
        return false;
    }
    p += n;
  }
  return true;
}

// Puts a line break before each number LVGL would cut in two on a line w wide
// in font, in place of the space there. A number wider than the line is left
// to LVGL.
inline void board_keep_numbers(::espn::PsString &text, const lv_font_t *font, int32_t w) {
  // The size of the text from one byte up to another, wrapped at max_w.
  auto size = [&](size_t from, size_t to, int32_t max_w) {
    const char c = text[to];
    text[to] = '\0';
    lv_point_t sz{};
    lv_text_get_size(&sz, text.c_str() + from, font, 0, 0, max_w, LV_TEXT_FLAG_NONE);
    text[to] = c;
    return sz;
  };
  for (size_t i = 0; i < text.size();) {
    bool number;
    size_t end = i + board_word_len(text.c_str(), text.c_str() + i, &number);
    if (end == i) {
      i++;
      continue;
    }
    // More lines with the number than without it: it is cut, or already goes
    // to the next line whole, where a break changes nothing.
    if (number && i > 0 && text[i - 1] != '\n' && size(i, end, LV_COORD_MAX).x <= w &&
        size(0, end, w).y > size(0, i, w).y) {
      if (text[i - 1] == ' ') {
        text[i - 1] = '\n';
      } else {
        text.insert(i, 1, '\n');
        end++;
      }
    }
    i = end;
  }
}

// Sets a wrapping label's text, w wide in the font it has, its numbers whole.
inline void board_label_text(lv_obj_t *label, const char *text, int32_t w) {
  ::espn::PsString kept = text;
  board_keep_numbers(kept, lv_obj_get_style_text_font(label, LV_PART_MAIN), w);
  lv_label_set_text(label, kept.c_str());
}

// True when shown, a label's text, is text with the line breaks
// board_keep_numbers may have put in.
inline bool board_same_text(const char *shown, const char *text) {
  for (; *shown != '\0'; shown++) {
    if (*shown == *text)
      text++;
    else if (*shown != '\n')
      return false;
    else if (*text == ' ')
      text++;
  }
  return *text == '\0';
}

// fonts: biggest first. H is the box's height, the card's by default (the
// news card's headline sits under its top line). W is its width, the card's
// by default; the banner, which is over the whole screen, gives the screen's.
// A line is a pixel short of the box at each side. whole_words passes over a
// font that would cut a word in two at the wrap (board_words_fit), down to
// the last, which is used whatever it does; a font whose words fit only on a
// line as wide as the box ("upcoming" is 128 px in spleen_32) gets that line.
// A font that would cut a number is passed over either way, unless the number
// is too long for the last one too. The label's text can have line breaks that
// text doesn't (board_same_text compares the two).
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
  const bool whole_numbers = board_words_fit(text, font, W, false);
  ::espn::PsString kept;
  for (size_t i = 0; i < n_fonts; i++) {
    font = fonts[i];
    line_w = W - 2;
    bool cut = !board_words_fit(text, font, line_w, whole_words, whole_numbers);
    if (cut && board_words_fit(text, font, W, whole_words, whole_numbers)) {
      line_w = W;
      cut = false;
    }
    kept = text;
    board_keep_numbers(kept, font, line_w);
    lv_text_get_size(&sz, kept.c_str(), font, 0, 0, line_w, LV_TEXT_FLAG_NONE);
    if (sz.y <= H && (!cut || i + 1 == n_fonts))
      break;
  }
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_width(label, line_w);
  lv_label_set_text(label, kept.c_str());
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
