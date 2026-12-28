// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// How long a fetch task's reads may run, so the main loop never writes off
// a task that is still reading (ContainerReader and run_job_ in
// gameday.cpp). Pure, with no ESPHome includes, so the host tests compile
// it directly (tests/test_read_pace.cpp).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace espn {

// The loop writes a job's task off at the job's deadline (WORKER_DEADLINE,
// more for a job of many requests). The job's reads stop this long before
// it, so the read that ends last and the parse after it are done first.
// One read off the socket can still run past the stop: up to the HTTP
// timeout (20 s with nothing new), or on TLS one record at the link's pace.
static const uint32_t kReadStopMarginMs = 30 * 1000;

// How long after the job starts its reads stop, for a deadline of
// `deadline_ms`.
inline uint32_t read_limit_ms(uint32_t deadline_ms) {
  return deadline_ms > 2 * kReadStopMarginMs ? deadline_ms - kReadStopMarginMs : deadline_ms / 2;
}

// After the loop writes a task off, it starts no job while that task is
// still running, for up to this long. The task stops at its next read (its
// fetch slot's abort), but until it ends it may still write into the job
// the next start would rebuild under it. Past this the task is taken as
// stuck for good and the next job runs on another fetch task.
static const uint32_t kWrittenOffWaitMs = 5 * 60 * 1000;

// True while the loop must wait: a written-off task is running and the
// last write-off, at `gave_up_ms` (0: never), is under kWrittenOffWaitMs
// old.
inline bool hold_for_written_off(bool running, uint32_t now, uint32_t gave_up_ms) {
  return running && gave_up_ms != 0 && now - gave_up_ms < kWrittenOffWaitMs;
}

// True once a job's reads must stop: aborted, or `limit_ms` (0: none) have
// passed since `since_ms`.
inline bool read_time_up(uint32_t now, uint32_t since_ms, uint32_t limit_ms, bool aborted) {
  return aborted || (limit_ms != 0 && now - since_ms >= limit_ms);
}

// A job's stop where its fetch slot keeps it, for a read outside a
// ReadPace: the cleanup after a body (EspnConn::Reply::end in gameday.cpp).
// `moot` is the second flag a body read stops on (the job no longer wanted,
// job_moot_ in gameday.h), so a body stopped by it isn't drained either.
// Null pointers: no stop.
struct ReadStop {
  const uint32_t *since_ms{nullptr};
  const uint32_t *limit_ms{nullptr};
  const std::atomic<bool> *abort{nullptr};
  const std::atomic<bool> *moot{nullptr};

  bool up(uint32_t now) const {
    return read_time_up(now, since_ms != nullptr ? *since_ms : 0, limit_ms != nullptr ? *limit_ms : 0,
                        (abort != nullptr && abort->load()) || (moot != nullptr && moot->load()));
  }
};

// The cleanup after a body reads what's left of it so the connection can
// carry the next read. How many bytes it may ask for next, at most `max`:
// none once the job's reads must stop, since one read can run for minutes
// on a link that trickles (see ReadPace::ask), and no more than the `left`
// bytes when the body's length is known, so it never waits on bytes that
// aren't coming.
inline size_t drain_ask(bool time_up, size_t max, bool length_known, size_t left) {
  if (time_up)
    return 0;
  return length_known && left < max ? left : max;
}

// The stops one body read takes, checked before each read off the socket:
// the job's time limit and up to two abort flags.
class ReadPace {
 public:
  explicit ReadPace(uint32_t now) : asked_ms_(now) {}

  // Stop once `ms` have passed since `since`; 0 means no limit.
  void set_limit(uint32_t since, uint32_t ms) {
    this->since_ms_ = since;
    this->limit_ms_ = ms;
  }
  // Stop `ms` after `now` too, if that comes before the limit already set.
  void tighten_limit(uint32_t now, uint32_t ms) {
    if (this->limit_ms_ != 0) {
      const uint32_t used = now - this->since_ms_;
      const uint32_t left = used < this->limit_ms_ ? this->limit_ms_ - used : 0;
      if (left <= ms)
        return;
    }
    this->set_limit(now, ms);
  }
  // Stop once `flag` is set. Two at most; a third is ignored.
  void add_abort(const std::atomic<bool> *flag) {
    if (this->abort_[0] == nullptr)
      this->abort_[0] = flag;
    else if (this->abort_[1] == nullptr)
      this->abort_[1] = flag;
  }

  // Before a read off the socket at `now`: how many bytes to ask for, at
  // most `max`. 0 means stop, as at the end of the body.
  //
  // ESP-IDF's esp_http_client_read (5.5.6) returns only with the whole
  // amount asked for, or after a 20 s gap with nothing new, so on a link
  // that trickles, one 1 KB read can run for minutes past the limit. With a
  // limit set, ask for no more than the link's pace brings in the time
  // left, and no more than twice what the last read brought, starting at
  // one byte. One byte's wait says little about a link (on a bench link
  // sending a byte every 5 s, the first came 230 ms after the headers and
  // made it look 20 times as fast), so a read takes at most about twice as
  // long as the one before while the pace builds up. The pace counts from
  // the first read that had to wait: bytes that came in with the headers,
  // or were already waiting, return at once and say nothing about the
  // link, and doubling past them overshoots by no more than that much
  // again.
  size_t ask(uint32_t now, size_t max) {
    // The flags first: a read nobody wants anymore was stopped, not failed,
    // though its time ran out too.
    for (const std::atomic<bool> *flag : this->abort_) {
      if (flag != nullptr && flag->load()) {
        this->aborted_ = true;
        return 0;
      }
    }
    if (this->limit_ms_ != 0 && now - this->since_ms_ >= this->limit_ms_) {
      this->timed_out_ = true;
      return 0;
    }
    this->asked_ms_ = now;
    if (this->limit_ms_ == 0 || max == 0)
      return max;
    size_t cap = this->last_n_ == 0 ? 1 : 2 * this->last_n_;
    if (cap > max)
      cap = max;
    const uint32_t spent = now - this->paced_from_ms_;
    if (!this->paced_ || spent == 0)
      return cap;
    const uint32_t left = this->limit_ms_ - (now - this->since_ms_);
    const uint64_t want = (uint64_t) this->got_ * left / spent;
    if (want < 1)
      return 1;
    return want < cap ? (size_t) want : cap;
  }
  // After a read off the socket, at `now`: `n` bytes came.
  void got(int n, uint32_t now) {
    if (n <= 0)
      return;
    this->last_n_ = (size_t) n;
    if (!this->paced_ && now == this->asked_ms_)
      return;  // it was waiting: says nothing about the link
    if (!this->paced_) {
      // Some of these bytes may have been waiting: only the last one surely
      // came over the link while this read waited.
      this->paced_ = true;
      this->paced_from_ms_ = this->asked_ms_;
      this->got_ = 1;
      return;
    }
    this->got_ += (size_t) n;
  }

  // The socket gave out before the reply's end: its timeout, or a dropped
  // connection.
  void lost() { this->lost_ = true; }

  bool timed_out() const { return this->timed_out_; }
  bool aborted() const { return this->aborted_; }
  // The link was too slow or gave out before the reply's end, not a document
  // that ended early and not a read stopped by a flag.
  bool cut() const { return this->lost_ || this->timed_out_; }

 private:
  uint32_t asked_ms_;           // when the last ask was made
  uint32_t paced_from_ms_{0};   // when the first read that waited was asked for
  bool paced_{false};           // a read has waited, so got_ / time is the pace
  size_t last_n_{0};            // bytes the last read brought
  uint32_t since_ms_{0};
  uint32_t limit_ms_{0};  // 0: no limit
  const std::atomic<bool> *abort_[2]{nullptr, nullptr};
  size_t got_{0};  // bytes since paced_from_ms_
  bool timed_out_{false};
  bool aborted_{false};
  bool lost_{false};
};

// How the last ESPN read was answered: its HTTP status, 0 for no answer. The
// job goes by job() to stop or go on. The status page shows shown() beside
// the time since shown_ms(), so those two only change when a read was sent.
class ReadStatus {
 public:
  // A read was sent and came back at `now`, or got no answer (status 0).
  void answered(int status, uint32_t now) {
    this->job_ = status;
    this->shown_ = status;
    this->shown_ms_ = now == 0 ? 1 : now;
    if (status != 0)
      this->silent_ms_ = 0;
    else if (this->silent_ms_ == 0)
      this->silent_ms_ = now == 0 ? 1 : now;
  }
  // The job's time was up before this read was sent. For the job that is no
  // answer; the page keeps the last read that was sent.
  void not_sent() { this->job_ = 0; }

  int job() const { return this->job_.load(); }
  int shown() const { return this->shown_.load(); }
  uint32_t shown_ms() const { return this->shown_ms_.load(); }  // millis(), 0 before the first
  // millis() of the first read with no answer since the last answer, 0 while ESPN answers.
  uint32_t silent_ms() const { return this->silent_ms_.load(); }

 private:
  // Written by the fetch task that runs the job. job_ is read there too, and
  // by the main loop once the job is done; the others by the web server
  // task.
  std::atomic<int> job_{0};
  std::atomic<int> shown_{0};
  std::atomic<uint32_t> shown_ms_{0};
  std::atomic<uint32_t> silent_ms_{0};
};

}  // namespace espn
