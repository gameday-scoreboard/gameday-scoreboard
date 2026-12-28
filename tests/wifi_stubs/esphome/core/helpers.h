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
// What RAMAllocator has handed out and not had back, in bytes, and whether
// it has none to give.
namespace fake_psram {
inline size_t in_use = 0;
inline bool full = false;
}  // namespace fake_psram
template<class T> struct RAMAllocator {
  T *allocate(size_t n) {
    if (fake_psram::full)
      return nullptr;
    fake_psram::in_use += n * sizeof(T);
    return static_cast<T *>(malloc(n * sizeof(T)));
  }
  void deallocate(T *p, size_t n) {
    fake_psram::in_use -= n * sizeof(T);
    free(p);
  }
};
}  // namespace esphome
