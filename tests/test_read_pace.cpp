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
#include <cstring>

#include "health.h"
#include "poll_timing.h"
#include "read_pace.h"

using espn::ReadPace;
using espn::ReadStop;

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
  size_t waiting{0};  // bytes already in at the start (with the headers)

  int read(size_t max) {
    calls++;
    size_t n = 0;
    while (n < max && this->left > 0 && this->waiting > 0) {
      this->waiting--;
      this->left--;
      n++;
    }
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
    pace.got(n, now_ms());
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

// A good link reads the whole body, in 1 KB reads after the first few
// (1, 2, 4 ... bytes while no read has had to wait).
static void test_fast_link() {
  g_us = 0;
  Link link = steady(600000, 1);  // 1 MB/s: 600 KB in 0.6 s
  ReadPace pace(now_ms());
  pace.set_limit(0, espn::read_limit_ms(kDeadlineMs));
  CHECK(read_body(link, pace) == 600000);
  CHECK(!pace.timed_out());
  CHECK(link.calls <= 600000 / 1024 + 12);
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

// The owner changes the board in the moment the limit runs out: the read was
// stopped, it didn't fail.
static void test_abort_at_the_limit() {
  std::atomic<bool> moot{true};
  ReadPace pace(0);
  pace.set_limit(0, 90 * 1000);
  pace.add_abort(&moot);
  CHECK(pace.ask(90 * 1000, 1024) == 0);
  CHECK(pace.aborted());
  CHECK(!pace.timed_out());
  CHECK(!pace.cut());
}

// cut(): the link let the read down. By its limit or by the socket, but not
// by a flag, and not at the reply's own end.
static void test_cut() {
  {
    g_us = 0;
    Link link = steady(20000, 10000);  // 100 B/s: 200 s for a 90 s limit
    ReadPace pace(now_ms());
    pace.set_limit(0, espn::read_limit_ms(kDeadlineMs));
    CHECK(read_body(link, pace) < 20000);
    CHECK(pace.cut());
  }
  {
    g_us = 0;
    Link link = steady(200, 10000);  // 2 s: all of it came
    ReadPace pace(now_ms());
    pace.set_limit(0, espn::read_limit_ms(kDeadlineMs));
    CHECK(read_body(link, pace) == 200);
    CHECK(!pace.cut());
    pace.lost();  // the socket closed with more to come
    CHECK(pace.cut());
    CHECK(!pace.timed_out());
  }
}

// A look through the leagues: one read answers, and the job's time is up
// before the next. The look stops there, and the status page goes on showing
// the answer that came, with its own age.
static void test_read_status() {
  espn::ReadStatus s;
  CHECK(s.shown_ms() == 0);  // nothing read yet
  s.answered(200, 50 * 1000);
  s.not_sent();
  CHECK(s.job() == 0);
  CHECK(s.shown() == 200);
  CHECK(s.shown_ms() == 50 * 1000);
  // What the page gets 70 s later.
  espn::Health h{};
  h.version = h.channel = "";
  h.espn_status = s.shown();
  h.espn_ago = (120 * 1000 - s.shown_ms()) / 1000;
  char buf[384];
  espn::health_json(buf, sizeof(buf), h);
  CHECK(strstr(buf, "\"espn\":200,\"espn_ago\":70") != nullptr);
  // A read that was sent and got nothing back is No answer, from now.
  s.answered(0, 130 * 1000);
  CHECK(s.job() == 0);
  CHECK(s.shown() == 0);
  CHECK(s.shown_ms() == 130 * 1000);
  // ESPN's silence counts from the first miss, not the latest, and a read
  // that was never sent changes nothing.
  CHECK(s.silent_ms() == 130 * 1000);
  s.not_sent();
  s.answered(0, 160 * 1000);
  CHECK(s.silent_ms() == 130 * 1000);
  s.answered(503, 190 * 1000);  // a refusal is an answer
  CHECK(s.silent_ms() == 0);
  s.not_sent();
  CHECK(s.silent_ms() == 0);
  s.answered(0, 0);  // millis() wrapped to 0: still a miss
  CHECK(s.silent_ms() == 1);
  s.answered(200, 0);  // millis() wrapped to 0: still a read
  CHECK(s.shown_ms() == 1);
}

// Up next's list on a link too slow for it. With a random number of 0 the
// waits are half of 30 s, then half of 60 s.
static void test_upcoming_due() {
  const uint32_t kPhase = 15 * 60 * 1000;  // the game's own reads, before kickoff
  espn::UpcomingDue up;
  CHECK(!up.ready(1000, true));
  CHECK(up.next_in(1000, kPhase) == kPhase);
  up.ask();
  CHECK(up.ready(1000, true));
  CHECK(up.next_in(1000, kPhase) == 0);
  // Stopped at the limit: due again 15 s later, not at the next team read.
  CHECK(up.ended(true, 90 * 1000, 0));
  CHECK(!up.ready(90 * 1000, true));
  CHECK(up.next_in(90 * 1000, kPhase) == 15 * 1000);
  CHECK(up.next_in(90 * 1000, 10 * 1000) == 10 * 1000);  // a live game's poll comes first
  // Then the game on the board is read before the list is.
  CHECK(!up.ready(105 * 1000, true));
  up.game_read();
  CHECK(!up.ready(105 * 1000 - 1, true));
  CHECK(up.ready(105 * 1000, true));
  // The second try stops too: 30 s. A team with no game has none to read
  // first.
  CHECK(up.ended(true, 200 * 1000, 0));
  CHECK(up.next_in(200 * 1000, kPhase) == 30 * 1000);
  CHECK(!up.ready(230 * 1000 - 1, false));
  CHECK(up.ready(230 * 1000, false));
  // The third is the last, until the next team read asks again.
  CHECK(!up.ended(true, 330 * 1000, 0));
  CHECK(!up.ready(24 * 3600 * 1000, false));
  CHECK(up.next_in(330 * 1000, kPhase) == kPhase);
  up.ask();
  CHECK(up.ready(400 * 1000, true));
  CHECK(up.ended(true, 490 * 1000, 0));
  CHECK(up.left(490 * 1000) == 15 * 1000);  // and the count starts over
  // Read, refused, or failed some other way: not due.
  CHECK(!up.ended(false, 600 * 1000, 0));
  CHECK(!up.ready(600 * 1000, false));
  // Started from the saved team: behind the game's first read.
  up.ask(true);
  CHECK(!up.ready(1000, true));
  up.game_read();
  CHECK(up.ready(1000, true));
  // Across millis() wrapping.
  const uint32_t late = 0xFFFFFFFFu - 5 * 1000;
  up.ask();
  CHECK(up.ended(true, late, 0));
  up.game_read();
  CHECK(!up.ready(late + 14 * 1000, true));
  CHECK(up.ready(late + 15 * 1000, true));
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

// The reply's cleanup after the body (EspnConn::Reply::end) reads what's
// left so the connection can carry the next read, 128 bytes a read. At a
// byte every 5 s that one read takes 640 s, so after a paced stop the task
// would end long after the loop wrote it off. With the job's stop up the
// cleanup asks for nothing and closes, and the task ends before the
// deadline.
static size_t drain(Link &link, const ReadStop &stop, size_t length_left, bool length_known) {
  size_t drained = 0;
  while (drained < 4096 && link.left > 0) {
    const size_t ask = espn::drain_ask(stop.up(now_ms()), 128, length_known, length_known ? length_left - drained : 0);
    if (ask == 0)
      break;
    const int n = link.read(ask);
    if (n <= 0)
      break;
    drained += (size_t) n;
  }
  return drained;
}

static void test_drain_after_stop() {
  const uint32_t limit = espn::read_limit_ms(kDeadlineMs);
  // Dev: one 128-byte read after the stop.
  g_us = 0;
  {
    Link link = steady(1000000, 5 * kSec);
    ReadPace pace(now_ms());
    pace.set_limit(0, limit);
    read_body(link, pace);
    CHECK(pace.timed_out());
    const uint32_t stopped = now_ms();
    CHECK(link.read(128) == 128);
    CHECK(now_ms() - stopped == 128u * 5 * 1000);
    CHECK(now_ms() > kDeadlineMs + 5 * 60 * 1000);  // past the write-off and the hold
  }
  // Fix: the slot's stop is up, so the cleanup reads nothing.
  g_us = 0;
  uint32_t since = 0;
  uint32_t lim = limit;
  std::atomic<bool> abort{false};
  ReadStop stop{&since, &lim, &abort};
  Link link = steady(1000000, 5 * kSec);
  ReadPace pace(now_ms());
  pace.set_limit(since, lim);
  pace.add_abort(&abort);
  read_body(link, pace);
  CHECK(pace.timed_out());
  CHECK(stop.up(now_ms()));
  const int calls = link.calls;
  CHECK(drain(link, stop, 1000000, true) == 0);
  CHECK(link.calls == calls);
  CHECK(now_ms() < kDeadlineMs);
  // Written off before the limit: the abort stops the cleanup too.
  g_us = 0;
  ReadStop stop2{&since, &lim, &abort};
  CHECK(!stop2.up(now_ms()));
  abort = true;
  CHECK(stop2.up(now_ms()));
  CHECK(espn::drain_ask(stop2.up(now_ms()), 128, false, 0) == 0);
  // No stop (off a fetch task): never up.
  ReadStop none;
  CHECK(!none.up(UINT32_MAX));
}

// The body read stopped by the second flag (the job no longer wanted:
// the owner changed the board, or the board's read came due) 30 s in,
// with the job's limit still far off. Dev's cleanup then read 128 more
// bytes, 640 s at a byte every 5 s; with the flag in the stop it reads
// nothing and the task ends long before the deadline.
static void test_drain_after_moot() {
  const uint32_t limit = espn::read_limit_ms(kDeadlineMs);
  g_us = 0;
  uint32_t since = 0;
  uint32_t lim = limit;
  std::atomic<bool> abort{false};
  std::atomic<bool> moot{false};
  ReadStop slot_only{&since, &lim, &abort};
  ReadStop stop{&since, &lim, &abort, &moot};
  Link link = steady(1000000, 5 * kSec);
  ReadPace pace(now_ms());
  pace.set_limit(since, lim);
  pace.add_abort(&abort);
  pace.add_abort(&moot);
  // Read until 30 s, then the loop sets the flag.
  char buf[64];
  while (now_ms() < 30 * 1000) {
    const size_t n = pace.ask(now_ms(), sizeof(buf));
    if (n == 0)
      break;
    pace.got((int) link.read(n), now_ms());
  }
  moot = true;
  CHECK(pace.ask(now_ms(), sizeof(buf)) == 0);
  CHECK(pace.aborted());
  CHECK(!pace.timed_out());
  const uint32_t stopped = now_ms();
  CHECK(stopped < limit);
  // The slot's own stop doesn't see the flag: dev's cleanup reads on.
  CHECK(!slot_only.up(stopped));
  CHECK(espn::drain_ask(slot_only.up(stopped), 128, false, 0) == 128);
  // With it, the cleanup reads nothing.
  CHECK(stop.up(stopped));
  const int calls = link.calls;
  CHECK(drain(link, stop, 1000000, true) == 0);
  CHECK(link.calls == calls);
  CHECK(now_ms() == stopped);
  CHECK(now_ms() < kDeadlineMs);
}

// A parse that ended in time leaves a few bytes (gzip's 8-byte trailer):
// the cleanup asks for exactly those, so it never waits on bytes that
// aren't coming. A chunked body (length unknown) asks for up to 128.
static void test_drain_in_time() {
  CHECK(espn::drain_ask(false, 128, true, 8) == 8);
  CHECK(espn::drain_ask(false, 128, true, 4000) == 128);
  CHECK(espn::drain_ask(false, 128, false, 0) == 128);
  g_us = 0;
  uint32_t since = 0;
  uint32_t lim = espn::read_limit_ms(kDeadlineMs);
  ReadStop stop{&since, &lim, nullptr};
  // The trailer at a byte every 2 s, then more at a byte every 5 s: asked
  // for 128, the read would wait 600 s more for bytes past the body.
  Link trailer{1000, 2 * kSec, 16 * kSec, 5 * kSec};
  CHECK(drain(trailer, stop, 8, true) == 8);
  CHECK(trailer.calls == 1);
  CHECK(now_ms() == 16 * 1000);
}

// The message list read's own 30 s limit only tightens the job's: a body
// that starts 70 s into a 90 s job still stops at 90 s.
static void test_tighten_limit() {
  const uint32_t limit = espn::read_limit_ms(kDeadlineMs);
  const uint32_t msg = 30 * 1000;
  g_us = 70 * kSec;
  {
    Link link = steady(1000000, 10000);  // 100 B/s
    ReadPace pace(now_ms());
    pace.set_limit(0, limit);
    pace.tighten_limit(now_ms(), msg);
    read_body(link, pace);
    CHECK(pace.timed_out());
    CHECK(now_ms() <= limit + 1000);
  }
  // Early in the job, the 30 s limit is the tighter one.
  g_us = 5 * kSec;
  {
    Link link = steady(1000000, 10000);
    ReadPace pace(now_ms());
    pace.set_limit(0, limit);
    pace.tighten_limit(now_ms(), msg);
    read_body(link, pace);
    CHECK(pace.timed_out());
    CHECK(now_ms() >= 5 * 1000 + msg - 1000);
    CHECK(now_ms() <= 5 * 1000 + msg + 1000);
  }
  // With no job limit (off a fetch task), the 30 s one applies.
  g_us = 0;
  {
    Link link = steady(1000000, 10000);
    ReadPace pace(now_ms());
    pace.tighten_limit(now_ms(), msg);
    read_body(link, pace);
    CHECK(pace.timed_out());
    CHECK(now_ms() <= msg + 1000);
  }
  // Past the job's limit already: stops at once.
  g_us = 95 * kSec;
  {
    ReadPace pace(now_ms());
    pace.set_limit(0, limit);
    pace.tighten_limit(now_ms(), msg);
    CHECK(pace.ask(now_ms(), 512) == 0);
  }
}

// The body's first bytes come in with the headers and the rest at a byte
// every 5 s. The first ask returns at once; asked for 1 KB next, as when
// the pace counted from the reader's start, that read takes 85 minutes.
// Paced from the first read that waited, the read stops by the limit.
static void test_bytes_with_headers() {
  const uint32_t limit = espn::read_limit_ms(kDeadlineMs);
  g_us = 0;
  {
    Link link = steady(1000000, 5 * kSec);
    link.waiting = 1;
    CHECK(link.read(1) == 1);
    CHECK(now_ms() == 0);
    CHECK(link.read(1024) == 1024);
    CHECK(now_ms() == 1024u * 5 * 1000);
  }
  const size_t waits[] = {1, 24};
  for (size_t waiting : waits) {
    g_us = 0;
    Link link = steady(1000000, 5 * kSec);
    link.waiting = waiting;
    ReadPace pace(now_ms());
    pace.set_limit(0, limit);
    const size_t got = read_body(link, pace);
    CHECK(pace.timed_out());
    CHECK(got >= waiting);
    CHECK(now_ms() <= limit + 5 * 1000);
    CHECK(now_ms() < kDeadlineMs);
  }
  // 200 bytes waiting at this pace: the doubling asks 1 to 64 (127 bytes)
  // at once, then 128, which waits for 55 more, 275 s. That read runs past
  // the deadline, the same as a TLS record would; the loop writes the task
  // off and waits for it (hold_for_written_off). The overshoot stays under
  // what was waiting, at the link's pace.
  {
    g_us = 0;
    Link link = steady(1000000, 5 * kSec);
    link.waiting = 200;
    ReadPace pace(now_ms());
    pace.set_limit(0, limit);
    read_body(link, pace);
    CHECK(pace.timed_out());
    CHECK(now_ms() <= limit + 200u * 5 * 1000);
  }
  // The bench's link: the first byte 230 ms after the headers, then a byte
  // every 5 s. Paced on that one byte alone, the next ask was 390 bytes,
  // 32 minutes at this pace. Asking at most twice the last read, the read
  // stops by the limit.
  {
    g_us = 0;
    Link link{1000000, 230000, 230000, 5 * kSec};
    CHECK(link.read(1) == 1);
    CHECK(link.read(390) == 390);
    CHECK(now_ms() == 230 + 390u * 5 * 1000);
  }
  {
    g_us = 0;
    Link link{1000000, 230000, 230000, 5 * kSec};
    ReadPace pace(now_ms());
    pace.set_limit(0, limit);
    read_body(link, pace);
    CHECK(pace.timed_out());
    CHECK(now_ms() <= limit + 5 * 1000);
    CHECK(now_ms() < kDeadlineMs);
  }
  // A whole packet waiting (1400 bytes), then 10 B/s: the read that runs
  // past what was waiting asks for up to as much again, 65 s at this pace,
  // and the read still stops by the limit.
  g_us = 0;
  Link link = steady(1000000, 100000);
  link.waiting = 1400;
  ReadPace pace(now_ms());
  pace.set_limit(0, limit);
  read_body(link, pace);
  CHECK(pace.timed_out());
  CHECK(now_ms() <= limit + 10 * 1000);
  CHECK(now_ms() < kDeadlineMs);
}

int main() {
  test_limits();
  test_fast_link();
  test_golf_job();
  test_top25();
  test_byte_every_19s();
  test_abort();
  test_abort_at_the_limit();
  test_cut();
  test_read_status();
  test_upcoming_due();
  test_hold_rule();
  test_against_loop();
  test_drain_after_stop();
  test_drain_after_moot();
  test_drain_in_time();
  test_tighten_limit();
  test_bytes_with_headers();
  printf("read_pace: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
