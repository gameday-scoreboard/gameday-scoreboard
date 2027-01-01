// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Clock's Digital look, the one a new panel starts on: the time in big
// white digits made of straight bars, like a digital clock's, and under it the
// date and AM or PM in small letters. With Show date off there is no small
// line and the digits fill the screen. Nothing moves; it is drawn again when
// the minute turns or the switch is flipped.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include "clock_ink.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

struct ClkDigitalLay {
  int dw, dh, bar;  // a digit's box, and how thick its bars are
  int gap, colon;   // between digits, and the room the colon has
  int y0, date;     // the rows of the digits and of the small line
  ClkFont font;
};
// With no small line: as large as leaves 12:58 a pixel or more at each side
inline ClkDigitalLay clk_digital_alone(const ClkFrame &f) {
  if (f.w < 128)
    return {14, 52, 4, 2, 8, 6, 0, ClkFont::F8};
  if (f.h >= 128)
    return {32, 104, 8, 4, 14, 12, 0, ClkFont::F8};
  if (f.w < 192)
    return {32, 60, 8, 4, 14, 2, 0, ClkFont::F8};
  if (f.w < 256)
    return {48, 60, 9, 7, 20, 2, 0, ClkFont::F8};
  return {62, 60, 10, 9, 28, 2, 0, ClkFont::F8};
}
inline ClkDigitalLay clk_digital_size(const ClkFrame &f, bool date) {
  if (!date)
    return clk_digital_alone(f);
  if (f.w < 128)
    return {12, 38, 3, 2, 7, 5, 51, ClkFont::F8};
  if (f.h >= 128)
    return {25, 72, 6, 4, 14, 16, 100, ClkFont::F16};
  if (f.w < 192)
    return {25, 44, 6, 4, 14, 2, 51, ClkFont::F12};
  if (f.w < 256)
    return {36, 44, 7, 6, 18, 2, 51, ClkFont::F12};
  return {46, 44, 8, 8, 22, 2, 51, ClkFont::F12};
}

constexpr uint32_t kClkDigitalInk = 0xFFFFFF, kClkDigitalSmall = 0xC0C0C0;

// Which bars each digit has, from bit 0: top, upper right, lower right,
// bottom, lower left, upper left, middle.
inline constexpr uint8_t kClkBars[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

inline void clk_digital_digit(ClkFrame &f, const ClkDigitalLay &l, int digit, int x, int y) {
  const int x1 = x + l.dw - 1, y1 = y + l.dh - 1, b = l.bar, mid = y + (l.dh - b) / 2;
  const uint8_t on = kClkBars[digit];
  const int box[7][4] = {{x, y, x1, y + b - 1},           {x1 - b + 1, y, x1, mid + b - 1}, {x1 - b + 1, mid, x1, y1},
                         {x, y1 - b + 1, x1, y1},         {x, mid, x + b - 1, y1},          {x, y, x + b - 1, mid + b - 1},
                         {x, mid, x1, mid + b - 1}};
  for (int i = 0; i < 7; i++)
    if (on >> i & 1)
      clk_rect(f, box[i][0], box[i][1], box[i][2], box[i][3], kClkDigitalInk);
}

inline uint32_t clk_digital(ClkFrame &f, ClkKeep &k, const ClkNow &t) {
  const int key = (((t.month * 32 + t.mday) * 7 + t.wday) * 1440 + t.hour * 60 + t.minute) * 2 + t.date;
  if (k.fresh || k.back_key != key) {
    k.back_key = key;
    const ClkDigitalLay l = clk_digital_size(f, t.date);
    clk_clear(f);
    // The time in the middle of the screen, three digits or four
    const int h = t.hour12();
    // An hour's 1 is only its bar, at the right of its box, so that is all the
    // room it takes: 1:00 and 12:59 sit in the middle too
    const int tens = h >= 10 ? l.bar + l.gap : 0, ones = h == 1 ? l.bar : l.dw;
    int x = (f.w - (tens + ones + l.colon + 2 * l.dw + l.gap)) / 2;
    if (h >= 10)
      clk_digital_digit(f, l, 1, x + l.bar - l.dw, l.y0);
    x += tens + ones - l.dw;
    clk_digital_digit(f, l, h % 10, x, l.y0);
    x += l.dw;
    const int cx = x + (l.colon - l.bar) / 2;
    for (const int cy : {l.y0 + l.dh * 3 / 10, l.y0 + l.dh * 7 / 10})
      clk_rect(f, cx, cy - l.bar / 2, cx + l.bar - 1, cy - l.bar / 2 + l.bar - 1, kClkDigitalInk);
    x += l.colon;
    clk_digital_digit(f, l, t.minute / 10, x, l.y0);
    clk_digital_digit(f, l, t.minute % 10, x + l.dw + l.gap, l.y0);
    if (t.date) {
      // "THU DEC 24  PM"
      char date[24], line[32];
      clk_date(date, sizeof(date), t);
      snprintf(line, sizeof(line), f.w < 128 || t.wx ? "%s %s" : "%s  %s", date, t.ampm());
      if (!t.wx) {
        clk_text_mid(f, f.w / 2, l.date, line, kClkDigitalSmall, l.font);
      } else if (f.w < 128) {
        clk_wx_narrow(f, l.date, t, kClkDigitalSmall, 0);
      } else if (f.h >= 128) {
        // Two lines under the time
        clk_text_mid(f, f.w / 2, l.date - 9, line, kClkDigitalSmall, l.font);
        clk_wx_big(f, f.w / 2, l.date + 10, t, kClkDigitalSmall);
      } else {
        clk_wx_line(f, f.w / 2, l.date, line, t, kClkDigitalSmall, l.font, 0);
      }
    }
  }
  return clk_next(false, t);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
