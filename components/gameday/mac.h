// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once
// A device address as text, "aa:bb:cc:dd:ee:ff", read into its six bytes: the
// paired remote's (firmware/pages/wizmote.yaml).
#include <cstdint>

namespace espn {

inline int hex_digit(char c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// Returns how many of the six it read before something else than two hex
// digits or the colon between them; the rest of out stays as it was.
inline int read_mac(const char *s, uint8_t *out) {
  for (int n = 0; n < 6; n++) {
    if (n != 0 && *s++ != ':')
      return n;
    const int hi = hex_digit(s[0]);
    const int lo = hi < 0 ? -1 : hex_digit(s[1]);
    if (lo < 0)
      return n;
    out[n] = (uint8_t) (hi * 16 + lo);
    s += 2;
  }
  return 6;
}

}  // namespace espn
