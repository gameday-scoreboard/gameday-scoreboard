// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The password of the panel's setup hotspot ("Game Day 2f6a70") while a
// panel that has a saved network is off it. Each outage gets its own: one is
// made at boot and a new one at every join, in memory only, so a password
// seen in one outage opens nothing in the next. The panel's own screen shows
// it after a press of the button, so only someone at the panel can join. A
// new panel, and one in setup after "Reset Wi-Fi", has none and its hotspot
// is open (saved_networks.cpp). Plain C++ with no ESPHome in it, so
// tests/test_networks.cpp can build it on a PC.

#include <cstddef>
#include <cstdint>

namespace wifi_list {

// Eight characters from 31: about 40 bits, typed by hand from a 64 px
// screen. No I, L, O, 0 or 1, which read alike on the panel's font.
static constexpr size_t HOTSPOT_KEY_LEN = 8;
static constexpr char HOTSPOT_ALPHABET[] = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
static constexpr size_t HOTSPOT_ALPHABET_SIZE = sizeof(HOTSPOT_ALPHABET) - 1;
static_assert(HOTSPOT_ALPHABET_SIZE == 31, "the alphabet's size is part of the key's strength");

using HotspotKey = char[HOTSPOT_KEY_LEN + 1];

// Fills key from random32, a source of uniformly random 32-bit numbers (the
// chip's hardware generator, esp_random(), which is truly random while the
// radio is on). Five bits at a time, dropping the one value past the
// alphabet, so every character is equally likely.
template<typename R> inline void hotspot_key_make(HotspotKey &key, R random32) {
  size_t n = 0;
  while (n < HOTSPOT_KEY_LEN) {
    uint32_t bits = random32();
    for (int i = 0; i < 6 && n < HOTSPOT_KEY_LEN; i++, bits >>= 5) {
      const uint32_t v = bits & 31u;
      if (v < HOTSPOT_ALPHABET_SIZE)
        key[n++] = HOTSPOT_ALPHABET[v];
    }
  }
  key[n] = '\0';
}

}  // namespace wifi_list
