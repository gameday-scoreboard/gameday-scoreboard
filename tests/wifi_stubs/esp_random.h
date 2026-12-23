#pragma once
// esp_random() for the host build: a fixed sequence, so a test can say which
// hotspot key the panel makes. Tests set stub_random_next to pick it.
#include <cstdint>

inline uint32_t stub_random_next = 0x12345678u;
inline uint32_t esp_random() {
  // xorshift32: every value comes up, in a fixed order.
  uint32_t x = stub_random_next;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  stub_random_next = x;
  return x;
}
