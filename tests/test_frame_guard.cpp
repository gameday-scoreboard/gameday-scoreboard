// Host tests for frame_guard.h, the sequence lock the live screen
// (screen_mirror.h) copies its picture under. A writer task redraws the
// whole picture in one value that alternates, in two areas one after the
// other the way LVGL flushes a redraw's areas, under one write, and every
// copy the guard calls whole must hold one value only.
// Without the guard, most copies in the same loop come out mixed. The
// expected answers come from the pictures: a whole one is all 0 or all
// 0xFFFF, so a copy holding both is torn.
// Build with `make` in tests/.
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>

#include "frame_guard.h"

using espn::FrameGuard;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

// The size of a 128x64 screen, as screen_mirror.h keeps it.
static constexpr int kW = 128, kH = 64, kPx = kW * kH;

// 0 for all 0, 1 for all 0xFFFF, -1 for a picture holding both.
static int which(const uint16_t *p) {
  bool zero = false, one = false;
  for (int k = 0; k < kPx; k++) {
    zero |= p[k] == 0;
    one |= p[k] == 0xFFFF;
  }
  return zero && one ? -1 : one ? 1 : 0;
}

// One task, in order: a copy with no change under way is whole, a copy
// started during a change or overlapped by one is not, and copy() isn't
// called at all while a change is under way.
static void test_in_order() {
  FrameGuard g;
  int copies = 0;
  CHECK(g.read([&] { copies++; }));
  CHECK(copies == 1);

  g.begin_write();
  CHECK(!g.read([&] { copies++; }));
  CHECK(copies == 1);  // skipped: nothing to copy while the writer is in it
  g.end_write();
  CHECK(g.read([&] { copies++; }));
  CHECK(copies == 2);

  // A whole change landing during the copy, as a flush on the other core
  // would: the copy started with the count even and saw it move.
  CHECK(!g.read([&] {
    copies++;
    g.begin_write();
    g.end_write();
  }));
  CHECK(copies == 3);
  // Only the start of a change during the copy.
  CHECK(!g.read([&] { g.begin_write(); }));
  g.end_write();
  // Back to whole once the writer is done, however many changes went by.
  for (int i = 0; i < 1000; i++) {
    g.begin_write();
    g.end_write();
  }
  CHECK(g.read([] {}));
}

// Two tasks, the way the loop's redraw and the web server's copy run. Counts
// copies, not time, so a busy machine gives fewer kept copies, never a
// wrong one.
static void test_two_tasks() {
  static uint16_t live[kPx], out[kPx], a[kPx], b[kPx];
  for (int k = 0; k < kPx; k++) {
    a[k] = 0;
    b[k] = 0xFFFF;
  }
  memset(live, 0, sizeof(live));
  FrameGuard g;
  std::atomic<bool> stop{false};
  std::atomic<long> flushes{0};
  std::thread writer([&] {
    for (long i = 0; !stop.load(std::memory_order_relaxed); i++) {
      // One redraw: the top half's area, then the bottom half's, each row by
      // row as flush_ copies an area, between render_start_ and render_ready_.
      g.begin_write();
      const uint16_t *src = i & 1 ? b : a;
      for (int y = 0; y < kH / 2; y++)
        memcpy(&live[y * kW], src + y * kW, kW * sizeof(uint16_t));
      std::this_thread::yield();  // the second area is drawn before it is flushed
      for (int y = kH / 2; y < kH; y++)
        memcpy(&live[y * kW], src + y * kW, kW * sizeof(uint16_t));
      g.end_write();
      flushes.fetch_add(1, std::memory_order_relaxed);
    }
  });
  const int n = 200000;
  int kept = 0, torn_kept = 0, thrown = 0, torn_thrown = 0;
  for (int i = 0; i < n; i++) {
    if (g.read([&] { memcpy(out, live, sizeof(out)); })) {
      kept++;
      if (which(out) < 0)
        torn_kept++;
    } else {
      thrown++;
      if (which(out) < 0)
        torn_thrown++;
    }
  }
  stop = true;
  writer.join();
  printf("  %d copies with %ld flushes beside them: %d kept (%d of them mixed), %d thrown away (%d of them mixed)\n", n,
         flushes.load(), kept, torn_kept, thrown, torn_thrown);
  CHECK(torn_kept == 0);
  // With the writer stopped, a copy is whole and shows the last flush.
  CHECK(g.read([&] { memcpy(out, live, sizeof(out)); }));
  const long done = flushes.load();
  CHECK(which(out) == (done > 0 && ((done - 1) & 1) ? 1 : 0));
}

int main() {
  test_in_order();
  test_two_tasks();
  printf("frame_guard: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
