#pragma once

#include <cstdint>
#include <cstdlib>

namespace esphome {
inline uint32_t fnv1_hash(const char *s) {
  uint32_t h = 2166136261UL;
  for (; *s != '\0'; s++)
    h = (h * 16777619UL) ^ (uint8_t) *s;
  return h;
}
template<class T> struct RAMAllocator {
  T *allocate(size_t n) { return static_cast<T *>(malloc(n * sizeof(T))); }
};
}  // namespace esphome
