// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// How often the panel reads ESPN and how it backs off. Pure, with no ESPHome
// includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <string>


namespace espn {

// ---- Backoff ------------------------------------------------------------------

// After an ordinary failure (timeout, 5xx, a parse that came up empty) the
// wait doubles from 30 s up to 10 min. After ESPN refuses the panel (403 or
// 429) it doubles from 5 min up to an hour, so a block or a rate limit never
// turns into every panel in the fleet hammering it.
static const uint32_t kBackoffBaseMs = 30 * 1000;
static const uint32_t kBackoffCapMs = 10 * 60 * 1000;
static const uint32_t kThrottleBaseMs = 5 * 60 * 1000;
static const uint32_t kThrottleCapMs = 60 * 60 * 1000;

inline bool is_throttle_status(int status) { return status == 403 || status == 429; }

// Retry-After in seconds, as milliseconds. 0 when it is missing, not a plain
// number of seconds (the HTTP-date form is ignored) or absurd.
inline uint32_t parse_retry_after_ms(const std::string &value) {
  if (value.empty() || value.size() > 6)
    return 0;
  uint32_t s = 0;
  for (char c : value) {
    if (c < '0' || c > '9')
      return 0;
    s = s * 10 + (uint32_t) (c - '0');
  }
  return s * 1000;
}

// The wait before the next read after `fails` failures in a row (1 for the
// first). `rnd` is any random number. The result lands somewhere in the upper
// half of the doubled delay, so panels that failed together (an ESPN outage,
// a router reboot) spread out instead of coming back in one wave. A
// Retry-After longer than that is honored up to the cap, with up to a quarter
// on top for the same reason.
inline uint32_t backoff_ms(uint32_t fails, bool throttled, uint32_t retry_after_ms, uint32_t rnd) {
  const uint32_t base = throttled ? kThrottleBaseMs : kBackoffBaseMs;
  const uint32_t cap = throttled ? kThrottleCapMs : kBackoffCapMs;
  uint32_t d = base;
  for (uint32_t i = 1; i < fails && d < cap; i++)
    d *= 2;
  if (d > cap)
    d = cap;
  uint32_t wait = d / 2 + rnd % (d / 2 + 1);
  if (throttled && retry_after_ms > wait) {
    uint32_t ra = retry_after_ms > cap ? cap : retry_after_ms;
    wait = ra + rnd % (ra / 4 + 1);
  }
  return wait;
}

// The run of failed reads since ESPN last answered. Every fetch path shares
// the component's one run, so a failure anywhere lengthens the next wait.
struct Backoff {
  uint8_t streak{0};
  bool throttled{false};  // ESPN said 403 or 429 since the last good read

  // A read failed: start the next, longer wait and return it. A refusal keeps
  // the longer schedule until a good read clears it.
  uint32_t fail(bool refused, uint32_t retry_after_ms, uint32_t rnd) {
    if (refused)
      this->throttled = true;
    if (this->streak < 255)
      this->streak++;
    return backoff_ms(this->streak, this->throttled, retry_after_ms, rnd);
  }
  void clear() {
    this->streak = 0;
    this->throttled = false;
  }
};

// The ms left of a wait of wait_ms that started at since_ms (millis(), so
// safe across its wrap): 0 when none is running or it is over.
inline uint32_t backoff_left_ms(uint32_t since_ms, uint32_t wait_ms, uint32_t now) {
  const uint32_t age = now - since_ms;
  return age >= wait_ms ? 0 : wait_ms - age;
}

// When the fallback team's list of coming games (Up next) is read. Each team
// read asks for it, and it goes on a cycle of its own, after the game on the
// board. A read the job's time limit stopped is tried again after a failed
// read's wait, kUpcomingTries reads in all, and never before the game on the
// board was read again: on a link that slow one try takes the 90 s the limit
// allows, and the score can't wait behind several. A read the loop wrote off
// at the job's deadline counts as stopped too. One that failed any other way
// waits for the next team read. Main loop only.
static const uint8_t kUpcomingTries = 3;
struct UpcomingDue {
  bool due{false};
  bool after_poll{false};  // not before the board's game was read
  uint8_t stops{0};        // reads the limit stopped since ask()
  uint32_t since_ms{0};    // when the last of them ended
  uint32_t wait_ms{0};     // and the wait after it

  void ask(bool behind_game = false) {
    *this = UpcomingDue{};
    this->due = true;
    this->after_poll = behind_game;
  }
  void clear() { *this = UpcomingDue{}; }
  void game_read() { this->after_poll = false; }
  // Read it now? `has_game`: the board has a game to read first.
  bool ready(uint32_t now, bool has_game) const {
    return this->due && !(this->after_poll && has_game) && this->left(now) == 0;
  }
  uint32_t left(uint32_t now) const { return backoff_left_ms(this->since_ms, this->wait_ms, now); }
  // The wait before the board's next cycle, `phase_ms` without a list due.
  uint32_t next_in(uint32_t now, uint32_t phase_ms) const {
    if (!this->due)
      return phase_ms;
    const uint32_t ms = this->left(now);
    return ms < phase_ms ? ms : phase_ms;
  }
  // A read of the list ended; `stopped`: at the time limit. `rnd` is any
  // random number. True when it will be tried again after wait_ms.
  bool ended(bool stopped, uint32_t now, uint32_t rnd) {
    if (!stopped || this->stops + 1 >= kUpcomingTries) {
      this->clear();
      return false;
    }
    this->stops++;
    this->since_ms = now;
    this->wait_ms = backoff_ms(this->stops, false, 0, rnd);
    this->after_poll = true;
    return true;
  }
};

// The count of failed reads in a row after one more. It stops at 255 instead
// of wrapping to 0, which would read as "ESPN answered" after about 42 hours
// of outage.
inline uint8_t miss_count_after(uint8_t misses) { return misses < 255 ? (uint8_t) (misses + 1) : misses; }

// Favorites: the wait between polls of a live favorite while another
// favorite's game has the board (for Jump to the action and the score
// banner). `base` while they work; after a failure 5 minutes, doubling up to
// an hour, so one favorite whose game can't be read stops costing a read
// every 30 seconds.
inline uint32_t side_poll_wait_ms(uint8_t fails, uint32_t base) {
  if (fails == 0)
    return base;
  uint32_t d = 5 * 60 * 1000;
  for (uint8_t i = 1; i < fails && d < 60 * 60 * 1000; i++)
    d *= 2;
  return d > 60 * 60 * 1000 ? 60 * 60 * 1000 : d;
}

// What a Favorites read that came back does to the board's shared state: the
// miss count and freshness the ticker and page report, and the back-off every
// read waits out. Only a read of the board's own favorite (`board`, or
// nothing is on the board) counts a miss, backs off or marks the board fresh.
// A read about another favorite, its side poll (side_poll_wait_ms) or its
// refresh, touches none of it, except a refusal (403 or 429), which every
// read has to respect. Any read that worked other than a side poll clears
// the back-off: ESPN answered.
struct FavPollEffect {
  bool count_miss{false};
  bool back_off{false};
  bool mark_good{false};
  bool clear_backoff{false};
};
inline FavPollEffect fav_poll_effect(bool ok, bool side, bool refused, bool board) {
  FavPollEffect fx;
  bool ours = board && !side;
  fx.count_miss = !ok && ours;
  fx.back_off = !ok && (ours || refused);
  fx.mark_good = ok && ours;
  fx.clear_backoff = ok && !side;
  return fx;
}

// A game poll that didn't give the game: did ESPN stop serving it under its
// id? opened: a reply came back (status is its HTTP status when none did).
// parsed: that reply's document read through whole (parse_event). Gone is a
// 404, or a whole document for another game or without our team. A reply cut
// short is the network's doing, not ESPN's answer: the game is still there,
// and the next poll asks again.
inline bool poll_says_gone(bool opened, int status, bool parsed) { return opened ? parsed : status == 404; }

// After a fallback team game poll failed: read the team endpoint again now
// instead of backing off. Yes when the game came from the boot cache and no poll has
// confirmed it, or when ESPN answered but didn't serve the game (gone:
// poll_says_gone), once per game (again: the team was already read again for
// this one and named it anyway). Never on a refusal (403 or 429), which every
// read waits out, nor on a reply cut short: a team read in the middle of a
// game is the one that can lose it (take_today_game).
inline bool reread_team_after_poll(bool cache_unconfirmed, bool gone, bool throttled, bool again) {
  if (throttled)
    return false;
  return cache_unconfirmed || (gone && !again);
}

// Favorite teams, the board's poll and another favorite's team read both due:
// does the team read go first? Not while ESPN answers, since the live score
// comes first. After a failed read (streak: how many in a row) they take
// turns, so one game or one team ESPN won't give never holds up the rest.
// polled_last: of the two, the board's poll went last.
inline bool team_read_first(uint8_t streak, bool polled_last) { return streak != 0 && polled_last; }

// A favorite's team read worked: is the run of failed reads over? Not when
// the same job's game read was refused, or a longer wait after a refusal
// would start over each time, nor when another favorite's game read failed,
// which says nothing about the board's.
inline bool team_read_ends_run(bool board, bool game_ok, bool no_event, bool throttled) {
  return game_ok || no_event || (board && !throttled);
}

// Live games: read the leagues for another game now, since ESPN doesn't serve
// the one on the board (gone). asked: its poll or Refresh scores asked for a
// fresh look. Two polls in a row have to fail (misses), as one 404 can be a
// hiccup.
inline bool scan_for_gone_game(bool asked, bool gone, uint8_t misses) { return asked && gone && misses >= 2; }

// ESPN doesn't serve the game on the board, and it is read again: wait out
// the back-off first? In Live games from the second failed read in a row,
// since the next read is then a look through every league. That look can
// name another game ESPN won't serve, and only a game that reads ends the
// run, so without the wait the panel would go round all the leagues nonstop.
inline bool gone_game_waits(bool live, uint8_t misses) { return live && misses >= 2; }

// Whether a soccer cup job (one cup's team read, then the game poll when the
// pick moved) must back off. A poll is the job's last read, so its result
// decides. Without one, a failed or refused cup read backs off.
inline bool cup_read_backs_off(bool cup_ok, bool polled, bool game_ok, bool throttled) {
  return polled ? !game_ok : (!cup_ok || throttled);
}

// ---- Live modes' scan clock ---------------------------------------------------

// While nothing is live (favorite #1's card, or the finals rotation with no
// team) the board waits `rescan_ms` from `started_ms` before it scans for a
// live game again. 0 means no wait is running: scan now. A favorite's game
// due to start (take_due) cuts the wait short. Times are millis(), so the
// subtraction is safe across its wrap.
inline bool live_rescan_due(uint32_t now, uint32_t started_ms, uint32_t rescan_ms, bool take_due) {
  return started_ms == 0 || now - started_ms >= rescan_ms || take_due;
}

// The scan clock after a scan failed, or its worker was given up on. While
// the board waits on a scan, the wait starts over from nothing, so the next
// try is the back-off's retry and not the end of a wait that can run three
// hours. While a game is followed the clock times its rotate, and the next
// cycle's own checks decide whether to scan again.
inline uint32_t live_clock_after_failed_scan(uint32_t started_ms, bool fallback, bool recap_on) {
  return fallback || recap_on ? 0 : started_ms;
}

}  // namespace espn
