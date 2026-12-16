// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A picture one task writes while another copies it out, without a lock the
// writer would wait on: the writer counts each change twice, once before and
// once after, and a copy taken while the count was odd, or that saw it move,
// is thrown away (a sequence lock). The live screen (screen_mirror.h) uses it
// so a copy can't hold half of one redraw and half of the next.
// Host-tested in tests/test_frame_guard.cpp; no ESPHome or LVGL here.
#pragma once

#include <atomic>
#include <cstdint>

namespace espn {

class FrameGuard {
 public:
  // The writer's task, around each change to the picture. One writer only.
  void begin_write() {
    this->gen_.store(this->gen_.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
  }
  void end_write() {
    this->gen_.store(this->gen_.load(std::memory_order_relaxed) + 1, std::memory_order_release);
  }
  // Any other task: copy() takes the copy. True when no change was under way
  // when it started and none began before it ended, so the copy is whole.
  // False means throw the copy away and try again.
  template<typename F> bool read(F &&copy) const {
    const uint32_t before = this->gen_.load(std::memory_order_acquire);
    if (before & 1u)
      return false;
    copy();
    std::atomic_thread_fence(std::memory_order_acquire);
    return this->gen_.load(std::memory_order_relaxed) == before;
  }

 private:
  std::atomic<uint32_t> gen_{0};  // odd while a change is under way
};

}  // namespace espn
