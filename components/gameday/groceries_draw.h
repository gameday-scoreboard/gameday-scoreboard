// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Draws a page of the grocery list (groceries.h) into one RGB565 frame the
// size of the screen: a bar with the list's name and how much is left, then a
// box and a name a row, in two columns on the wide screens. A crossed off one
// is dim behind a green box. The bar is green once nothing is left. Nothing
// here allocates. Pure, with no ESPHome includes, so the host tests compile
// it directly.
#pragma once

#include "groceries.h"
#include "keep_score_draw.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr uint32_t kGroceryBlue = 0x2F7BFF, kGroceryGreen = 0x28C860, kGroceryDone = 0x586070;

struct GroceryLayout {
  int bar, row, rows, cols, box;
  KeepFont font;
};
inline GroceryLayout grocery_layout(int w, int h) {
  if (h >= 128)
    return {20, 18, (h - 20) / 18, 1, 8, kKeepF16};
  if (w < 128)
    return {11, 9, 5, 1, 5, kKeepF8};
  return {15, 12, 4, w >= 192 ? 2 : 1, 6, kKeepF12};
}
// Items on a page.
inline int grocery_rows(int w, int h) {
  const GroceryLayout l = grocery_layout(w, h);
  return l.rows * l.cols;
}

inline void grocery_draw(CelebFrame &f, const Groceries &g, int page) {
  f.clear();
  const GroceryLayout l = grocery_layout(f.w, f.h);
  const int rows = l.rows * l.cols, left = grocery_left(g), pages = grocery_pages(g, rows);
  page = page < 0 ? 0 : page % pages;
  const bool wide = f.w >= 128, all = left == 0;
  const KeepFont bf = f.h >= 128 || f.w >= 192 ? kKeepF16 : wide ? kKeepF12 : kKeepF8;
  const uint32_t rgb = all ? kGroceryGreen : kGroceryBlue, ink = keep_ink(rgb);
  f.rect(0, 0, f.w - 1, l.bar - 1, rgb);
  const int ty = (l.bar - bf.h + 1) / 2;
  char s[16];
  snprintf(s, sizeof(s), "%d", left);
  const int cw = all ? 0 : keep_text_w(s, bf);
  if (!all)
    keep_text(f, f.w - 2 - cw, ty, s, bf, ink);
  // The name beside the count, smaller where both don't fit
  KeepFont nf = bf;
  if (keep_text_w(g.title, nf) > f.w - cw - 7)
    nf = nf.h == 16 ? kKeepF12 : kKeepF8;
  char title[kKeepNameMax + 1];
  snprintf(title, sizeof(title), "%s", g.title);
  const int fit = (f.w - cw - 6) / nf.w;
  if ((int) strlen(title) > fit)
    title[fit] = '\0';
  keep_text(f, 3, (l.bar - nf.h + 1) / 2, title, nf, ink);

  if (g.count == 0) {
    const KeepFont ef = f.h >= 128 ? kKeepF16 : wide ? kKeepF12 : kKeepF8;
    keep_text_mid(f, 0, f.w - 1, l.bar + (f.h - l.bar - ef.h) / 2, "NOTHING ON IT", ef, kKeepGrey);
    return;
  }

  const int colw = f.w / l.cols, more = left - (page + 1) * rows;
  char tail[20] = "";
  if (more > 0 && wide)
    snprintf(tail, sizeof(tail), "+%d MORE", more);
  for (int i = 0; i < rows; i++) {
    const GroceryItem *it = grocery_shown(g, page * rows + i);
    if (it == nullptr)
      break;
    const int x = i / l.rows * colw + 3, y = l.bar + 1 + i % l.rows * l.row;
    const int by = y + (l.row - l.box) / 2, tx = x + l.box + (wide ? 5 : 3);
    // The last row leaves room for what is on the pages after it
    const int room = (i / l.rows + 1) * colw - 1 - tx - (i == rows - 1 && tail[0] != '\0' ? keep_text_w(tail, kKeepF8) + 4 : 0);
    if (it->done) {
      f.rect(x, by, x + l.box - 1, by + l.box - 1, kGroceryGreen);
    } else {
      f.hline(x, x + l.box - 1, by, kKeepGrey);
      f.hline(x, x + l.box - 1, by + l.box - 1, kKeepGrey);
      f.vline(x, by, by + l.box - 1, kKeepGrey);
      f.vline(x + l.box - 1, by, by + l.box - 1, kKeepGrey);
    }
    KeepFont font = l.font;
    while (font.h > 8 && keep_text_w(it->text, font) > room)
      font = font.h == 16 ? kKeepF12 : kKeepF8;
    char text[kGroceryTextMax + 1];
    snprintf(text, sizeof(text), "%s", it->text);
    if (keep_text_w(text, font) > room)
      text[room / font.w] = '\0';
    keep_text(f, tx, y + (l.row - font.h) / 2, text, font, it->done ? kGroceryDone : kKeepWhite);
    if (it->done)
      f.hline(tx - 1, tx + keep_text_w(text, font), y + l.row / 2, kGroceryDone);
  }
  if (tail[0] != '\0')
    keep_text(f, f.w - 1 - keep_text_w(tail, kKeepF8), f.h - 9, tail, kKeepF8, kKeepGold);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
