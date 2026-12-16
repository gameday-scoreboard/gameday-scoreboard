// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The password of the panel's setup hotspot ("Game Day 2f6a70"), as it is
// kept in flash. A new panel has none, so the first setup on the hotspot
// needs nothing typed. The first time the panel joins a Wi-Fi network it
// makes one, and from then on the hotspot that comes up in an outage or
// after "Reset Wi-Fi" asks for it. The panel's own screen shows it, so only
// someone at the panel can join. Factory Reset erases it with the rest of
// the settings. Plain C++ with no ESPHome in it, so tests/test_networks.cpp
// can build it on a PC.

#include <cstddef>
#include <cstdint>

namespace wifi_list {

// Eight characters from 31: about 40 bits, typed by hand from a 64 px
// screen. No I, L, O, 0 or 1, which read alike on the panel's font.
static constexpr size_t HOTSPOT_KEY_LEN = 8;
static constexpr char HOTSPOT_ALPHABET[] = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
static constexpr size_t HOTSPOT_ALPHABET_SIZE = sizeof(HOTSPOT_ALPHABET) - 1;
static_assert(HOTSPOT_ALPHABET_SIZE == 31, "the alphabet's size is part of the key's strength");

struct HotspotKey {
  char key[12];  // HOTSPOT_KEY_LEN characters and a terminator, the rest zero
};
static_assert(sizeof(HotspotKey) == 12,
              "HotspotKey is saved: a new size needs a new preference key or a migration, not a new number");

inline bool hotspot_char_ok(char c) {
  for (size_t i = 0; i < HOTSPOT_ALPHABET_SIZE; i++)
    if (HOTSPOT_ALPHABET[i] == c)
      return true;
  return false;
}

// A key the panel made: HOTSPOT_KEY_LEN characters from the alphabet, then
// zeros. Anything else (flash never written, a key from a later format) is
// treated as no key.
inline bool hotspot_key_valid(const HotspotKey &k) {
  for (size_t i = 0; i < HOTSPOT_KEY_LEN; i++)
    if (!hotspot_char_ok(k.key[i]))
      return false;
  for (size_t i = HOTSPOT_KEY_LEN; i < sizeof(k.key); i++)
    if (k.key[i] != '\0')
      return false;
  return true;
}

// Fills k from random32, a source of uniformly random 32-bit numbers (the
// chip's hardware generator, esp_random(), which is truly random while the
// radio is on). Five bits at a time, dropping the one value past the
// alphabet, so every character is equally likely.
template<typename R> inline void hotspot_key_make(HotspotKey &k, R random32) {
  k = HotspotKey{};
  size_t n = 0;
  while (n < HOTSPOT_KEY_LEN) {
    uint32_t bits = random32();
    for (int i = 0; i < 6 && n < HOTSPOT_KEY_LEN; i++, bits >>= 5) {
      const uint32_t v = bits & 31u;
      if (v < HOTSPOT_ALPHABET_SIZE)
        k.key[n++] = HOTSPOT_ALPHABET[v];
    }
  }
}

}  // namespace wifi_list
