// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The 3D stadium flyover (stadium_fly.h): which stadium's file the panel
// reads, when, and when the flyover is up. The file is read only for a game
// the board is about to show, half an hour before its kickoff, and dropped
// when the game has started. The server names each file by ESPN's number for
// the stadium, so the firmware has no list of stadiums, and a game moved to
// another stadium gets that one's file. The reads are stadium_screen.cpp's.
// Plain C++ with no ESPHome includes, so the host tests run it
// (tests/test_stadium_keep.cpp). Main loop only.

#include <atomic>
#include <cstdio>

#include "poll_timing.h"
#include "psram.h"
#include "stadium_fly.h"

namespace espn {

// The file is read from this long before the kickoff ESPN lists.
constexpr int64_t kFlyReadS = 30 * 60;
// The camera flies in this long before it.
constexpr int64_t kFlyShowS = 5 * 60;
// A game listed as started that ESPN still shows as not: the stadium stays
// up this long past the listed kickoff, then the board is back.
constexpr int64_t kFlyLateS = 15 * 60;
// The wait before asking again for a stadium the server has no file for.
constexpr uint32_t kFlyNoneMs = 6u * 60 * 60 * 1000;
// A server that trickles a file out is cut off after this long, well inside
// the time the loop gives a fetch task, so the board's own read never waits
// long behind a stadium. A file is about 250 KB: half a second at home.
constexpr uint32_t kFlyReadLimitMs = 30000;
// A failed read this long after the last one's wait ended starts over at the
// shortest wait: the trouble then says nothing about the server now.
constexpr uint32_t kFlyFreshMs = 60u * 60 * 1000;
constexpr size_t kFlyNameMax = 24;

// Every stadium file's address starts with this root, which ends in a slash.
// The server sends each file whole, with its length (Content-Length) and
// no content encoding: an answer without a length is taken as no file.
// A bench build points it at a server of its own (set_fly_root; nothing in
// the firmware calls it). Pass a
// string literal or text that is never freed: only the pointer is kept. The
// main loop sets it, the fetch task reads it, and the atomic guards it.
inline std::atomic<const char *> g_fly_root{"https://maps.gameday-scoreboard.com/stadium/v1/"};
inline void set_fly_root(const char *root) { g_fly_root.store(root, std::memory_order_relaxed); }
inline const char *fly_root() { return g_fly_root.load(std::memory_order_relaxed); }

// The game on the board, as much of it as the flyover goes by.
struct FlyGame {
  uint32_t venue{0};   // ESPN's number for the stadium, 0 when it gives none
  int64_t kickoff{0};  // 0 for none, or a time not set yet
  bool nfl{false};
  bool pre{false};  // not started
};

// The files made are for two panels side by side.
inline bool fly_fits(int w, int h) { return w == kFlyW && h == 64; }

// The stadium whose file the panel should have now, 0 for none. on: 3D
// stadium flyover and Before kickoff are both on. now: 0 with no clock.
inline uint32_t fly_wanted(bool on, bool fits, const FlyGame &g, int64_t now) {
  if (!on || !fits || !g.nfl || !g.pre || g.venue == 0 || g.kickoff == 0 || now == 0)
    return 0;
  const int64_t to_go = g.kickoff - now;
  return to_go <= kFlyReadS && to_go > -kFlyLateS ? g.venue : 0;
}

// Whether the flyover is up for the game now, given its file.
inline bool fly_time(const FlyGame &g, int64_t now) {
  if (!g.pre || g.kickoff == 0 || now == 0)
    return false;
  const int64_t to_go = g.kickoff - now;
  return to_go <= kFlyShowS && to_go > -kFlyLateS;
}

// "3687-128x64.gdfl"
inline void fly_name(uint32_t venue, char *out, size_t n) { snprintf(out, n, "%u-%dx64.gdfl", (unsigned) venue, kFlyW); }

// The stadium's light: the home team's color, its second color when the
// first is too dark to light anything (navy, black), else white.
inline uint32_t fly_light(uint32_t color, uint32_t alt) {
  auto bright = [](uint32_t c) {
    return (299 * (c >> 16 & 255) + 587 * (c >> 8 & 255) + 114 * (c & 255)) / 1000 >= 60;
  };
  return bright(color) ? color : bright(alt) ? alt : 0xFFFFFF;
}

// The line under the picture. left: "NYG @ DAL", or "NYG vs DAL" at a
// neutral site. right: the time to the listed kickoff, "4:59", then
// "KICKOFF". Each buffer holds 12 characters or more.
inline void fly_words(const char *away, const char *home, bool neutral, int64_t to_go, char *left, size_t left_n,
                      char *right, size_t right_n) {
  snprintf(left, left_n, "%.4s %s %.4s", away, neutral ? "vs" : "@", home);
  if (to_go > 0)
    snprintf(right, right_n, "%d:%02d", (int) (to_go / 60 > 99 ? 99 : to_go / 60), (int) (to_go % 60));
  else
    snprintf(right, right_n, "KICKOFF");
}

// The one stadium file the panel holds, and the waits after a read that
// brought none.
class FlyKeep {
 public:
  FlyKeep() = default;
  FlyKeep(const FlyKeep &) = delete;
  FlyKeep &operator=(const FlyKeep &) = delete;

  // The file for the stadium, or nullptr when the panel doesn't hold it.
  const FlyFile *file(uint32_t venue) const {
    return venue != 0 && venue == this->venue_ && this->file_.ok() ? &this->file_ : nullptr;
  }
  uint32_t held() const { return this->file_.ok() ? this->venue_ : 0; }

  // Every look: the file goes with the flyover switched off, once its game
  // is on the board and has started (started: the stadium of a game on the
  // board that is no longer before its start, 0 for none), and at the latest
  // when its game's time is over (now is past `until`).
  void tick(bool on, int64_t now, uint32_t started = 0) {
    if (this->file_.ok() && (!on || (now != 0 && now >= this->until_) || started == this->venue_))
      this->drop();
  }
  void drop() {
    this->file_ = FlyFile{};
    this->bytes_.reset();
    this->venue_ = 0;
  }

  // Every look, with millis(): waits that are over are forgotten, so none
  // comes back when millis() wraps after 49.7 days, and a run of failed reads
  // that ended over an hour ago doesn't lengthen the wait at a later game.
  void age(uint32_t now_ms) {
    for (None &n : this->none_)
      if (n.venue != 0 && now_ms - n.ms >= kFlyNoneMs)
        n.venue = 0;
    if (this->fail_ms_ != 0 && now_ms - this->fail_ms_ >= this->wait_ms_ + kFlyFreshMs) {
      this->fail_ms_ = 0;
      this->fail_.clear();
    }
  }

  // Whether to read the wanted stadium's file now. Not while the panel holds
  // another one: with two games taking turns on the board the first one's
  // stadium stays, and the other game shows the board as always.
  bool due(uint32_t want, uint32_t now_ms) const {
    if (want == 0 || this->file_.ok())
      return false;
    if (this->fail_ms_ != 0 && now_ms - this->fail_ms_ < this->wait_ms_)
      return false;
    for (const None &n : this->none_)
      if (n.venue == want && now_ms - n.ms < kFlyNoneMs)
        return false;
    return true;
  }

  // A read brought a whole file, which fly_open took as f on the fetch task:
  // b's bytes are f's. until: when its game's time is over. The bytes move
  // here and stay where they are, so f still points into them.
  void take(uint32_t venue, int64_t until, PsBytes &b, const FlyFile &f) {
    this->drop();
    this->bytes_.swap(b);
    this->file_ = f;
    this->venue_ = venue;
    this->until_ = until;
    this->fail_ms_ = 0;
    this->fail_.clear();
  }

  // A read brought no file: status is the server's answer, 0 for none.
  // Returns the wait before the next try for this stadium, in ms.
  uint32_t failed(uint32_t venue, int status, bool refused, uint32_t retry_after_ms, uint32_t now_ms,
                  uint32_t rnd) {
    if (status == 404)
      return this->none(venue, now_ms);
    this->fail_ms_ = now_ms == 0 ? 1 : now_ms;
    this->wait_ms_ = this->fail_.fail(refused, retry_after_ms, rnd);
    return this->wait_ms_;
  }

  // No file for this stadium, or one whose checksum is right and whose
  // pictures don't unpack, which another read wouldn't mend: it isn't asked
  // for again for kFlyNoneMs. Returns that wait.
  // The server answered, so a run of failed reads before it is over.
  uint32_t none(uint32_t venue, uint32_t now_ms) {
    None &n = this->none_[this->none_next_++ % kNone];
    n.venue = venue;
    n.ms = now_ms;
    this->fail_ms_ = 0;
    this->fail_.clear();
    return kFlyNoneMs;
  }

 private:
  // The stadiums with no file to use, the last few.
  struct None {
    uint32_t venue{0}, ms{0};
  };
  static constexpr uint8_t kNone = 4;
  PsBytes bytes_;  // file_'s bytes
  FlyFile file_;
  uint32_t venue_{0};
  int64_t until_{0};
  uint32_t fail_ms_{0}, wait_ms_{0};
  Backoff fail_;
  None none_[kNone]{};
  uint8_t none_next_{0};
};

}  // namespace espn
