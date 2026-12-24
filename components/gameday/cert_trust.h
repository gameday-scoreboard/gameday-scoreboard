// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// What happens when the panel can't verify who a server is because the
// server's root certificate isn't in the panel's list, as on a panel that
// has skipped updates for years. Every connection is refused then, except a
// read made under an UnverifiedOk: public scores, logos and the forecast.
// cert_trust.cpp hooks this into the TLS check; the rules are here so the
// host test drives them (tests/test_cert_trust.cpp).

#include <cstdint>

namespace espn {

// What a read is for. NONE: refuse a server that can't be verified.
enum class Source : uint8_t { NONE, SCORES, LOGOS, FORECAST };
static constexpr int kSources = 4;

// The state's word for each, for the device page and the apps.
inline const char *source_word(Source s) {
  static const char *const kWords[kSources] = {"", "scores", "logos", "forecast"};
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
      if (allowed == Source::NONE) {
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

// What the read running on this task is for. A handshake runs start to end on
// the task that asked for the read.
inline Source &source_here() {
  static thread_local Source source = Source::NONE;
  return source;
}

// While one of these lives, this task's connections may go ahead to a server
// the panel can't verify. Only around a read of public data: never one that
// sends a key or a password, and never the firmware or its release feed.
class UnverifiedOk {
 public:
  explicit UnverifiedOk(Source source) : before_(source_here()) { source_here() = source; }
  ~UnverifiedOk() { source_here() = this->before_; }
  UnverifiedOk(const UnverifiedOk &) = delete;
  UnverifiedOk &operator=(const UnverifiedOk &) = delete;

 private:
  Source before_;
};

#ifdef USE_ESP32
// Whether a source was read lately from a server the panel couldn't verify.
bool source_unverified(Source source);
// Whether the last look for an update was refused for that reason.
bool update_refused_unverified();
// A new look for an update starts: forget how the last one went.
void update_look_starts();
#else
inline bool source_unverified(Source) { return false; }
inline bool update_refused_unverified() { return false; }
inline void update_look_starts() {}
#endif

}  // namespace espn
