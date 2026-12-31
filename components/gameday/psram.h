// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// PSRAM for the component's own containers: logos, the favorites list, the
// finals rotation, a scan's games. Plain new and malloc only use internal
// RAM in this build. Pure, with no ESPHome includes, so the host tests
// compile it; there it is the plain heap. JSON documents use ESPHome's
// json::SpiRamAllocator instead (espn_parse_impl.h's json_allocator()).
#pragma once

#include <cstddef>
#include <cstdlib>
#include <string>
#include <vector>

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif

namespace espn {

// PSRAM first, internal RAM only if PSRAM is full. nullptr with no room, for
// a caller that can do without.
inline void *psram_try_alloc(size_t size) {
#ifdef ESP_PLATFORM
  return heap_caps_malloc_prefer(size, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT);
#else
  return malloc(size);
#endif
}

// The same, but aborts on failure, as operator new does with exceptions off.
inline void *psram_alloc(size_t size) {
  void *p = psram_try_alloc(size);
  if (p == nullptr)
    abort();
  return p;
}

// ESP-IDF's free takes memory from either heap.
inline void psram_free(void *p) { free(p); }

template<class T> struct PsramAllocator {
  using value_type = T;
  PsramAllocator() = default;
  template<class U> PsramAllocator(const PsramAllocator<U> &) {}
  T *allocate(size_t n) { return static_cast<T *>(psram_alloc(n * sizeof(T))); }
  void deallocate(T *p, size_t) { psram_free(p); }
  template<class U> bool operator==(const PsramAllocator<U> &) const { return true; }
  template<class U> bool operator!=(const PsramAllocator<U> &) const { return false; }
};

template<class T> using PsVector = std::vector<T, PsramAllocator<T>>;
using PsString = std::basic_string<char, std::char_traits<char>, PsramAllocator<char>>;

// A file's bytes in PSRAM (internal RAM only if PSRAM is full), for a block
// that can be too big to count on: alloc() says false instead of aborting
// when no block that size is free. A check of the largest free block first
// isn't enough: another task can take the room before the allocation.
class PsBytes {
 public:
  PsBytes() = default;
  ~PsBytes() { this->reset(); }
  PsBytes(const PsBytes &) = delete;
  PsBytes &operator=(const PsBytes &) = delete;

  // n bytes, not cleared, in place of what it held. False, holding none,
  // when there is no room or n is 0.
  bool alloc(size_t n) {
    this->reset();
    if (n == 0)
      return false;
    this->p_ = static_cast<unsigned char *>(psram_try_alloc(n));
    this->n_ = this->p_ != nullptr ? n : 0;
    return this->p_ != nullptr;
  }
  void reset() {
    psram_free(this->p_);
    this->p_ = nullptr;
    this->n_ = 0;
  }
  void swap(PsBytes &o) {
    unsigned char *p = this->p_;
    const size_t n = this->n_;
    this->p_ = o.p_;
    this->n_ = o.n_;
    o.p_ = p;
    o.n_ = n;
  }
  unsigned char *data() { return this->p_; }
  const unsigned char *data() const { return this->p_; }
  size_t size() const { return this->n_; }
  bool empty() const { return this->n_ == 0; }

 private:
  unsigned char *p_{nullptr};
  size_t n_{0};
};

}  // namespace espn
