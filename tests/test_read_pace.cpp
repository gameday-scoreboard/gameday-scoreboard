// Host tests for read_pace.h: how long a fetch task's reads may run, over a
// link that trickles. The fake socket reads the way ESP-IDF 5.5.6's
// esp_http_client_read does: a call returns only with all it was asked for,
// or after a 20 s gap with nothing new. The reads below go through
// ReadPace exactly as ContainerReader::wire_read_ does (ask, read, got).
// Expected times are worked out by hand from the bytes and the rate.
// Build with `make` in tests/.
#include <atomic>
#include <cstdint>
#include <cstdio>

#include "read_pace.h"

using espn::ReadPace;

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

static const uint64_t kSec = 1000000;  // microseconds
static const uint64_t kGap = 20 * kSec;  // http_request's timeout: 20s

// The firmware's loop (gameday.cpp): a job is written off at its deadline,
// and the next job waits RETRY_INTERVAL after that.
static const uint32_t kDeadlineMs = 120 * 1000;  // WORKER_DEADLINE
static const uint32_t kRetryMs = 60 * 1000;      // RETRY_INTERVAL

static uint64_t g_us = 0;
static uint32_t now_ms() { return (uint32_t) (g_us / 1000); }

// A body of `left` bytes, sent one byte at a time: `fast` microseconds
// apart until `slow_at` (a time), `slow` apart after it.
struct Link {
  size_t left;
  uint64_t fast;
  uint64_t slow_at;
  uint64_t slow;
  std::atomic<bool> *abort{nullptr};  // set once the clock passes abort_at
  uint64_t abort_at{0};
  int calls{0};

  int read(size_t max) {
    calls++;
    size_t n = 0;
    while (n < max && this->left > 0) {
      const uint64_t gap = g_us < this->slow_at ? this->fast : this->slow;
      if (gap >= kGap)
        break;
      g_us += gap;
      if (this->abort != nullptr && g_us >= this->abort_at)
        this->abort->store(true);
      n++;
      this->left--;
    }
    if (n == 0 && this->left > 0) {
      g_us += kGap;
      return -1;
    }
    return (int) n;
  }
};

static Link steady(size_t bytes, uint64_t gap_us) { return Link{bytes, gap_us, UINT64_MAX, gap_us}; }

// One body read: ContainerReader::wire_read_ in a loop, 1 KB at most a call
// (its buffer). Returns the bytes read.
static size_t read_body(Link &link, ReadPace &pace) {
  uint8_t sink[1024];
  (void) sink;
  size_t total = 0;
  while (true) {
    const size_t ask = pace.ask(now_ms(), sizeof(sink));
    if (ask == 0)
      break;
    int n = link.read(ask);
    pace.got(n);
    if (n <= 0)
      break;
    total += (size_t) n;
  }
  return total;
}

static void test_limits() {
  // 120 s, the plain job's deadline: reads stop at 90 s.
  CHECK(espn::read_limit_ms(kDeadlineMs) == 90 * 1000);
  // A 13-league scan: 60 s a league, less the margin.
  CHECK(espn::read_limit_ms(13 * 60 * 1000) == 13 * 60 * 1000 - 30 * 1000);
  // A deadline under twice the margin keeps half.
  CHECK(espn::read_limit_ms(40 * 1000) == 20 * 1000);
}

// A good link reads the whole body, in 1 KB reads after the first byte.
static void test_fast_link() {
  g_us = 0;
  Link link = steady(600000, 1);  // 1 MB/s: 600 KB in 0.6 s
  ReadPace pace(now_ms());
  pace.set_limit(0, espn::read_limit_ms(kDeadlineMs));
  CHECK(read_body(link, pace) == 600000);
  CHECK(!pace.timed_out());
  CHECK(link.calls <= 600000 / 1024 + 3);
}

// Golf's board (60 KB) and course (36 KB) in one job at 400 B/s. Without a
// limit, as on dev: 150 s and 90 s, so the course read is still going at
// 240 s, past the next job's start at 180 s. With the job's limit both
// stop by 90 s.
static void test_golf_job() {
  g_us = 0;
  {
    Link board = steady(60000, 2500);
    ReadPace pace(now_ms());
    CHECK(read_body(board, pace) == 60000);
    Link course = steady(36000, 2500);
    ReadPace pace2(now_ms());
    CHECK(read_body(course, pace2) == 36000);
    CHECK(now_ms() == 240 * 1000);
    CHECK(now_ms() > kDeadlineMs + kRetryMs);
  }
  g_us = 0;
  {
    const uint32_t limit = espn::read_limit_ms(kDeadlineMs);
    Link board = steady(60000, 2500);
    ReadPace pace(now_ms());
    pace.set_limit(0, limit);
    const size_t got = read_body(board, pace);
    CHECK(pace.timed_out());
    CHECK(got < 60000);
    CHECK(got >= 400 * 85);  // most of 90 s at 400 B/s
    CHECK(now_ms() <= limit + 1000);
    Link course = steady(36000, 2500);
    ReadPace pace2(now_ms());
    pace2.set_limit(0, limit);
    CHECK(read_body(course, pace2) == 0);
    CHECK(pace2.timed_out());
    CHECK(now_ms() < kDeadlineMs);
  }
}

// Top 25 (20 KB) at 100 B/s takes 200 s whole; the limit stops it at 90 s.
static void test_top25() {
  g_us = 0;
  const uint32_t limit = espn::read_limit_ms(kDeadlineMs);
  Link link = steady(20000, 10000);
  ReadPace pace(now_ms());
  pace.set_limit(0, limit);
  read_body(link, pace);
  CHECK(pace.timed_out());
  CHECK(now_ms() <= limit + 1000);
}

// A byte every 19 s, never a 20 s gap. On dev one 1 KB read takes 1024 x
// 19 s; paced, the reads ask for a byte or a few and the last one ends
// within 19 s of the limit, before the deadline.
static void test_byte_every_19s() {
  g_us = 0;
  {
    Link link = steady(30000, 19 * kSec);
    ReadPace pace(now_ms());
    CHECK(link.read(1024) == 1024);
    CHECK(now_ms() == 1024u * 19 * 1000);
    (void) pace;
  }
  g_us = 0;
  const uint32_t limit = espn::read_limit_ms(kDeadlineMs);
  Link link = steady(30000, 19 * kSec);
  ReadPace pace(now_ms());
  pace.set_limit(0, limit);
  const size_t got = read_body(link, pace);
  CHECK(pace.timed_out());
  CHECK(got >= 4 && got <= 6);  // about 90 s / 19 s
  CHECK(now_ms() <= limit + 19 * 1000);
  CHECK(now_ms() < kDeadlineMs);
}

// The loop writes the job off (the slot's abort) at 30 s of a 100 B/s
// read with the job's limit set: the read stops at its next ask. The ask
// before it was at most 1 KB, 10 s at this pace.
static void test_abort() {
  g_us = 0;
  std::atomic<bool> abort{false};
  Link link = steady(20000, 10000);
  link.abort = &abort;
  link.abort_at = 30 * kSec;
  ReadPace pace(now_ms());
  pace.set_limit(0, espn::read_limit_ms(kDeadlineMs));
  pace.add_abort(&abort);
  read_body(link, pace);
  CHECK(pace.aborted());
  CHECK(!pace.timed_out());
  CHECK(now_ms() >= 30 * 1000);
  CHECK(now_ms() <= 40 * 1000 + 1);
  // Either of the two flags stops it (job_moot_ and the slot's).
  std::atomic<bool> moot{false}, slot{true};
  ReadPace both(now_ms());
  both.add_abort(&moot);
  both.add_abort(&slot);
  CHECK(both.ask(now_ms(), 1024) == 0);
  CHECK(both.aborted());
}

static void test_hold_rule() {
  const uint32_t off = 500 * 1000;  // written off at 500 s
  CHECK(espn::hold_for_written_off(true, off + kRetryMs, off));
  CHECK(espn::hold_for_written_off(true, off + 5 * 60 * 1000 - 1, off));
  CHECK(!espn::hold_for_written_off(true, off + 5 * 60 * 1000, off));
  CHECK(!espn::hold_for_written_off(false, off + kRetryMs, off));
  CHECK(!espn::hold_for_written_off(true, off + kRetryMs, 0));
  // Across millis() wrapping.
  const uint32_t late = 0xFFFFFFFFu - 10 * 1000;
  CHECK(espn::hold_for_written_off(true, late + kRetryMs, late));
}

// One job on a link that slows mid-body, end to end with the loop: the
// task reads paced under the job's limit and writes its job when the read
// ends. The loop writes the job off at its deadline if the task is still
// going, and starts the next job (rebuilding the one the task writes into)
// at its first tick after RETRY_INTERVAL that hold_for_written_off allows.
// The task's write must come before that start, every time.
static void job_against_loop(const char *what, Link link, bool expect_write_off) {
  g_us = 0;
  std::atomic<bool> abort{false};
  ReadPace pace(now_ms());
  pace.set_limit(0, espn::read_limit_ms(kDeadlineMs));
  pace.add_abort(&abort);
  // The task: reads until it stops. It runs alone in model time, so the
  // loop's write-off is applied when the clock passes the deadline.
  link.abort = &abort;
  link.abort_at = (uint64_t) kDeadlineMs * 1000;
  read_body(link, pace);
  const uint32_t task_end = now_ms();  // the parse and the job's writes
  const bool written_off = task_end >= kDeadlineMs;
  CHECK(written_off == expect_write_off);
  uint32_t next_start = 0;
  if (written_off) {
    const uint32_t gave_up = kDeadlineMs;
    for (uint32_t t = gave_up + kRetryMs;; t += 16) {  // a loop tick
      const bool running = t < task_end;
      if (!espn::hold_for_written_off(running, t, gave_up)) {
        next_start = t;
        break;
      }
    }
    CHECK(next_start >= task_end);
  }
  printf("  %-36s read ended %6.1f s, %s\n", what, task_end / 1000.0,
         written_off ? "written off, next job waited for it" : "before the deadline");
}

static void test_against_loop() {
  // Steady links end before the deadline: never written off.
  job_against_loop("400 B/s, 96 KB", steady(96000, 2500), false);
  job_against_loop("100 B/s, 20 KB", steady(20000, 10000), false);
  job_against_loop("a byte every 19 s", steady(30000, 19 * kSec), false);
  // 2 KB/s for 80 s, then 10 B/s: the 1 KB read asked at the fast pace
  // takes 102 s and runs past the deadline. The abort stops the task after
  // that read, and the next job waits for it.
  Link drop{400000, 500, 80 * kSec, 100000};
  job_against_loop("2 KB/s, then 10 B/s at 80 s", drop, true);
}

int main() {
  test_limits();
  test_fast_link();
  test_golf_job();
  test_top25();
  test_byte_every_19s();
  test_abort();
  test_hold_rule();
  test_against_loop();
  printf("read_pace: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
