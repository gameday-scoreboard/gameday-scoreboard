// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A page's scenes setting as words: "track,battle" to a bit per scene and
// back, for the F1 page (racing_settings.h) and the golf page
// (golf_settings.h). keys[k] is scene k's word.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace espn {

// The words in any order to the scene bits; 0 for a list with an unknown
// word, a repeat or nothing in it.
inline uint8_t scene_bits_from(const char *s, const char *const *keys, uint8_t n) {
  if (s == nullptr)
    return 0;
  uint8_t bits = 0;
  const char *p = s;
  while (*p != '\0') {
    const char *end = strchr(p, ',');
    const size_t len = end != nullptr ? (size_t) (end - p) : strlen(p);
    int hit = -1;
    for (uint8_t k = 0; k < n; k++)
      if (strlen(keys[k]) == len && strncmp(p, keys[k], len) == 0)
        hit = k;
    if (hit < 0 || (bits & (1 << hit)) != 0)
      return 0;
    bits |= (uint8_t) (1 << hit);
    if (end == nullptr)
      break;
    p = end + 1;
    if (*p == '\0')
      return 0;  // "track," has a word missing
  }
  return bits;
}

// The scene bits as words, in the scenes' own order.
inline void scene_bits_text(uint8_t bits, const char *const *keys, uint8_t n, char *out, size_t len) {
  size_t o = 0;
  out[0] = '\0';
  for (uint8_t k = 0; k < n; k++) {
    if ((bits & (1 << k)) == 0)
      continue;
    const int w = snprintf(out + o, len - o, "%s%s", o == 0 ? "" : ",", keys[k]);
    if (w < 0 || (size_t) w >= len - o)
      break;
    o += (size_t) w;
  }
}

}  // namespace espn
