// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// Paints the golf scorecard (golf_scorecard.h) into an RGB565 buffer: the
// coloured cells lighting up in the order the holes were played, a dim dot
// on each hole still to play and a blinking outline on the one they're on,
// or, with no hole data, a dim frame round each of the four rounds. The page
// hands it its LVGL canvas buffer; the host tests hand it a plain array.
// Text (the name, place, total, today, thru, hole numbers and the strokes
// digits) is not painted here: the page draws it with the panel's fonts on
// top, in hole_colours(cls).text. Pure, no ESPHome or LVGL includes, no
// allocation.
#include <cstdint>

#include "golf_scorecard.h"

namespace golf {

// From the mockup: the dot on a hole not played and the outline on the
// next hole.
constexpr uint32_t kCardDot = 0x3C3C3C;      // (60, 60, 60)
constexpr uint32_t kCardOutline = 0x787878;  // (120, 120, 120)

inline uint16_t card_565(uint32_t rgb) {
  return static_cast<uint16_t>(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}

// A w x h RGB565 buffer, `stride` pixels a row (0 means w). Writes outside
// it are dropped.
struct CardCanvas {
  uint16_t *px{nullptr};
  int w{0}, h{0}, stride{0};
  void put(int x, int y, uint32_t rgb) {
    if (px == nullptr || x < 0 || y < 0 || x >= w || y >= h) return;
    px[y * (stride ? stride : w) + x] = card_565(rgb);
  }
};

inline void draw_card_fill(CardCanvas &c, const CardRect &r, uint32_t rgb) {
  for (int y = r.y; y < r.y + r.h; y++)
    for (int x = r.x; x < r.x + r.w; x++) c.put(x, y, rgb);
}

inline void draw_card_frame(CardCanvas &c, const CardRect &r, uint32_t rgb) {
  int x1 = r.x + r.w - 1, y1 = r.y + r.h - 1;
  for (int x = r.x; x <= x1; x++) {
    c.put(x, r.y, rgb);
    c.put(x, y1, rgb);
  }
  for (int y = r.y + 1; y < y1; y++) {
    c.put(r.x, y, rgb);
    c.put(x1, y, rgb);
  }
}

// One frame of the card at t seconds. Returns how many cells are lit, 0
// for a rounds-only card.
inline int draw_scorecard(CardCanvas &c, const CardRound &card, float t) {
  if (card.round == 0) {
    for (int r = 1; r <= kRounds; r++) draw_card_frame(c, card_round_box(c.w, r, c.h), kCardDot);
    return 0;
  }
  int lit = card_lit(card, t);
  for (int k = 0; k < kHoles; k++) {
    int hole = card.play_order[k];
    if (hole < 1 || hole > kHoles) continue;
    CardRect r = card_cell(c.w, hole, c.h);
    if (k >= card.thru) {
      c.put(r.x + r.w / 2, r.y + r.h / 2, kCardDot);
      if (hole == card.on_hole && card_on_blink(t)) draw_card_frame(c, r, kCardOutline);
      continue;
    }
    if (k >= lit) continue;
    const HoleColours &hc = hole_colours(card.cls[hole - 1]);
    if (hc.has_fill) draw_card_fill(c, r, hc.fill);
  }
  return lit;
}

}  // namespace golf
