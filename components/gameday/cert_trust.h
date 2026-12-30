// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// What happens when the panel can't verify who a server is because the
// server's root certificate isn't in the panel's list, as on a panel that
// has skipped updates for years. Every connection is refused then, except a
// read made under an UnverifiedOk: public scores, logos and the forecast.
// cert_trust.cpp hooks this into the TLS check; the rules are here so the
// host test drives them (tests/test_cert_trust.cpp).

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace espn {

// What a read is for. NONE: refuse a server that can't be verified. CLOCK is
// refused as well, since anyone could set a false date, but the state says so:
// with no clock the panel reads no scores.
enum class Source : uint8_t { NONE, SCORES, LOGOS, FORECAST, CLOCK };
static constexpr int kSources = 5;

inline bool may_go_unverified(Source s) {
  return s == Source::SCORES || s == Source::LOGOS || s == Source::FORECAST;
}

// The state's word for each, for the device page and the apps.
inline const char *source_word(Source s) {
  static const char *const kWords[kSources] = {"", "scores", "logos", "forecast", "clock"};
  return kWords[(int) s];
}

// mbedTLS's values, named here for the host test; cert_trust.cpp checks them.
static constexpr uint32_t kCertNotTrusted = 0x08;
static constexpr uint32_t kCertBadMd = 0x4000;
static constexpr int kCertVerifyFailed = -0x2700;

// Whether one certificate's only fault is that the list doesn't vouch for it.
// A wrong name or any other fault is not this. ESP-IDF answers the same when
// the root it names is in the list but its signature doesn't check out, and
// mbedTLS for a bad signature further down the chain, so only the top
// certificate's counts (CertCheck). Its own signature is one nobody here can
// check, so a weak hash on it changes nothing.
inline bool cert_unknown_root(int ret, uint32_t flags) {
  return ret == kCertVerifyFailed && (flags & ~kCertBadMd) == kCertNotTrusted;
}

// One connection's certificates, checked from the root's end down to the
// server's own at depth 0. Only the first can have an unknown root: each one
// after it was signed by the one before, or the server is refused.
class CertCheck {
 public:
  // Takes ESP-IDF's answer for one certificate and returns the one to give
  // mbedTLS, changing flags along with it. `allowed` is the running read's.
  int step(int ret, int depth, uint32_t *flags, Source allowed) {
    const bool top = !this->started_;
    this->started_ = true;
    if (top && cert_unknown_root(ret, *flags)) {
      if (!may_go_unverified(allowed)) {
        this->refused_ = true;
        return ret;
      }
      this->let_through_ = true;
      *flags = 0;
      ret = 0;
    }
    if (depth == 0)
      this->unverified_ = this->let_through_ && ret == 0 && *flags == 0;
    return ret;
  }
  // The connection goes ahead with nobody vouching for the server.
  bool unverified() const { return this->unverified_; }
  // It was refused for an unknown root alone.
  bool refused() const { return this->refused_; }

 private:
  bool started_{false}, let_through_{false}, unverified_{false}, refused_{false};
};

// How long after its last unverified read a source still counts as one. The
// weather and the scores ask several servers, and a logo is read once.
static constexpr uint32_t kUnverifiedForS = 24 * 3600;

// at and now in seconds since the start; at 0: never.
inline bool unverified_lately(uint32_t at, uint32_t now) { return at != 0 && now - at < kUnverifiedForS; }

// What the panel couldn't verify, as the state has it: what it read in the
// last day, "clock" when it has no time and its last read of it was refused, and
// "updates" when its last look for one was refused.
struct Unverified {
  bool scores, logos, forecast, clock, updates;
};

// The state's "unverified" list: ["scores","updates"], or "" when there is none.
static constexpr size_t kUnverifiedJsonMax = 48;
inline void unverified_json(char (&out)[kUnverifiedJsonMax], const Unverified &u) {
  const struct {
    bool on;
    const char *word;
  } parts[] = {{u.scores, source_word(Source::SCORES)},
               {u.logos, source_word(Source::LOGOS)},
               {u.forecast, source_word(Source::FORECAST)},
               {u.clock, source_word(Source::CLOCK)},
               {u.updates, "updates"}};
  size_t n = 0;
  out[0] = '\0';
  for (const auto &p : parts)
    if (p.on)
      n += snprintf(out + n, sizeof(out) - n, "%c\"%s\"", n == 0 ? '[' : ',', p.word);
  if (n != 0)
    snprintf(out + n, sizeof(out) - n, "]");
}

// What the read running on this task is for. A handshake runs start to end on
// the task that asked for the read.
inline Source &source_here() {
  static thread_local Source source = Source::NONE;
  return source;
}

// While one of these lives, this task's reads are for that source.
class ReadFor {
 public:
  explicit ReadFor(Source source) : before_(source_here()) { source_here() = source; }
  ~ReadFor() { source_here() = this->before_; }
  ReadFor(const ReadFor &) = delete;
  ReadFor &operator=(const ReadFor &) = delete;

 private:
  Source before_;
};

// The same for a source that may go unverified: this task's connections go
// ahead to a server the panel can't verify. Only around a read of public data:
// never one that sends a key or a password, and never the firmware or its
// release feed.
class UnverifiedOk : public ReadFor {
 public:
  using ReadFor::ReadFor;
};

// Whether the last clock read was refused. Once one fails for any other reason,
// as in an outage, the certificate is no longer why there is no time. The fetch
// task writes it, any task may ask.
class ClockRefusal {
 public:
  void read_starts() { this->this_read_ = false; }
  // True when the read before this one wasn't refused.
  bool refused() {
    this->this_read_ = true;
    return !this->last_read_.exchange(true);
  }
  void read_ends() { this->last_read_ = this->this_read_; }
  bool last_read() const { return this->last_read_; }

 private:
  bool this_read_{false};  // the fetch task's own
  std::atomic<bool> last_read_{false};
};
inline ClockRefusal clock_refusal;

// Around the clock read.
class ClockRead : public ReadFor {
 public:
  ClockRead() : ReadFor(Source::CLOCK) { clock_refusal.read_starts(); }
  ~ClockRead() { clock_refusal.read_ends(); }
};

#ifdef USE_ESP32
// As it stands now. From any task. A clock that is set, from whatever source,
// ends the word about the refused read.
Unverified unverified_now(bool clock_set);
// Whether this task's last handshake went ahead with a server nobody vouches for.
bool handshake_unverified();
// The owner asked for a new look for an update: forget how the last one went.
// The panel's own looks don't: one that never reaches the server says nothing
// about it.
void forget_update_refusal();
#else
inline Unverified unverified_now(bool) { return {}; }
inline bool handshake_unverified() { return false; }
inline void forget_update_refusal() {}
#endif

}  // namespace espn
