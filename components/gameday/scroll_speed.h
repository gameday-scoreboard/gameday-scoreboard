// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Scroll Speed setting (gameday-common.yaml) as the ticker's pace. Each
// step is about 19% faster than the one below it, so the steps look even:
// 10, the default, moves about 4 characters a second, 1 about 1 and 20 about
// 22. LVGL scrolls a label over a set time, not at a set speed, so the
// scoreboard page (gameday-live.yaml) turns the text's length into a time
// here.
// Pure, no ESPHome includes, so the host tests cover it.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace espn {

constexpr int kScrollMin = 1;
constexpr int kScrollMax = 20;
constexpr int kScrollDefault = 10;

// Milliseconds a character takes at each step, 1 to 20: 254 x (46 / 254) ^
// ((step - 10) / 10), rounded. 10 and 20 are the old scale's 1 and 9.
inline constexpr uint16_t kScrollMsPerChar[kScrollMax] = {
    1182, 997, 840, 708, 597, 503, 424, 357, 301, 254,  // 1 to 10
    214,  180, 152, 128, 108, 91,  77,  65,  55,  46,   // 11 to 20
};

// The setting's value as a step, the nearest one, kept in range. A panel
// that hasn't read its setting yet scrolls at the default.
inline int scroll_step(float speed) {
  if (std::isnan(speed))
    return kScrollDefault;
  if (speed <= kScrollMin)
    return kScrollMin;
  if (speed >= kScrollMax)
    return kScrollMax;
  return (int) (speed + 0.5f);
}

inline uint32_t scroll_ms_per_char(float speed) { return kScrollMsPerChar[scroll_step(speed) - 1]; }

// Characters in UTF-8 text: a middle dot or an accented letter is two bytes
// and one character on the panel.
inline size_t utf8_chars(const char *text) {
  size_t n = 0;
  for (const char *p = text; p != nullptr && *p != '\0'; p++)
    if ((*p & 0xC0) != 0x80)
      n++;
  return n;
}

// LVGL's circular scroll moves the text's width plus a gap of three spaces
// (LV_LABEL_WAIT_CHAR_COUNT) in one pass.
constexpr size_t kScrollGapChars = 3;

// How long one pass of the ticker takes for this text. No floor: a short
// line that still overflows moves at the same pace as a long one.
inline uint32_t ticker_anim_ms(const char *text, float speed) {
  return (uint32_t) ((utf8_chars(text) + kScrollGapChars) * scroll_ms_per_char(speed));
}

}  // namespace espn
