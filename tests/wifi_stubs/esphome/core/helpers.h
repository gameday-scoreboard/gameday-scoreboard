#pragma once

#include <cstdint>

namespace esphome {
inline uint32_t fnv1_hash(const char *s) {
  uint32_t h = 2166136261UL;
  for (; *s != '\0'; s++)
    h = (h * 16777619UL) ^ (uint8_t) *s;
  return h;
}
}  // namespace esphome
