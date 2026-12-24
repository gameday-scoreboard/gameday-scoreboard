// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Other games' scores on the ticker (Ticker > Other games' scores): after the
// board's own line, the next three other games of the day, taking turns each
// pass, the teams in their colors and a final's loser dimmed. The games come
// from each followed league's day scoreboard, read on its own slower turn
// (gameday.cpp, strip_due_). Pure, with no ESPHome includes, so the host
// tests compile it directly.
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "leagues.h"
#include "poll_timing.h"
#include "psram.h"

namespace espn {

// Games kept for each league, and shown across the ones on the ticker, best
// first (strip_before): a college Saturday has sixty, and at three a pass the
// last of 24 comes round in eight passes.
constexpr size_t kStripMax = 24;
// Games one pass of the ticker carries after the board's own line.
constexpr size_t kStripPerPass = 3;
// At most this many leagues are read: the board's, then the favorites'.
constexpr size_t kStripLeagues = 4;
// One more league to read, n in `out` so far. Not one that's there already, a
// leaderboard (golf), which has no games to show, or one not in this build,
// which would hold a place and never be read.
inline void strip_add_league(uint8_t league, uint8_t *out, size_t &n) {
  if (n == kStripLeagues || league_info((League) league) == nullptr || leaderboard_league((League) league) ||
      std::find(out, out + n, league) != out + n)
    return;
  out[n++] = league;
}
// Leagues whose last day read is kept, on the ticker or not: Live games moves
// the board from league to league, and the one it left is back within a few
// switches, still inside its two minutes.
constexpr size_t kStripKept = 8;
// A league's day is read again after this long while one of its games is
// live or about to start, else after kStripIdleMs. A failed read waits at
// least kStripRetryMs, longer as failures run on (strip_failed).
constexpr uint32_t kStripLiveMs = 2u * 60u * 1000u;
constexpr uint32_t kStripIdleMs = 15u * 60u * 1000u;
constexpr uint32_t kStripRetryMs = 60u * 1000u;
// A league's games leave the ticker when its last good read is this old: three
// reads missed on a busy day (6 minutes), two otherwise (30 minutes). A live
// score the panel can't read again stops showing as live.
constexpr uint32_t kStripStaleLiveMs = 3u * kStripLiveMs;
constexpr uint32_t kStripStaleIdleMs = 2u * kStripIdleMs;
// Day reads in a row a league may lose to the board's own read (strip_stop)
// before the next one counts as failed: a link too slow to fit a day into the
// gap backs off instead of starting the day over at every gap.
constexpr uint8_t kStripCutsMax = 3;
// A day read starts only when the board's next read is at least this far
// off (espn_quiet_ms_), and the main loop stops it if that read comes due
// first: the board's own score never waits behind a day read.
constexpr uint32_t kStripGapMs = 6u * 1000u;
// Whether that gap ever comes. On Switch every's plain timer (best_game.h
// rotate_on_timer) Live games reads a game at least every switch_s.
inline bool strip_has_gap(bool on_timer, int switch_s) {
  return !on_timer || (uint32_t) switch_s * 1000u >= kStripGapMs;
}
// Whether the main loop stops a day read in flight, and for what: the
// board's own read coming due (board_in_ms, strip_quiet_ms_), or Favorite
// teams' Alternate flip (switch_in_ms, favorites.h alternate_flip_in_ms),
// which can't run while the read holds the worker. A read stopped for the
// board is due again at the next gap; one stopped for the flip waits
// kStripRetryMs like a failed one, since at a short Switch every the next
// gap ends the same way.
enum class StripStop : uint8_t { NONE, BOARD, SWITCH };
inline StripStop strip_stop(uint32_t board_in_ms, uint32_t switch_in_ms) {
  if (board_in_ms == 0)
    return StripStop::BOARD;
  return switch_in_ms == 0 ? StripStop::SWITCH : StripStop::NONE;
}
// The ticker fits the whole line (no scroll, so no laps to count): turns
// come this often instead.
constexpr uint32_t kStripStillTurnMs = 8u * 1000u;

constexpr uint32_t kStripLiveRgb = 0xFFD000;   // a live game's clock, gold
constexpr uint32_t kStripFinalRgb = 0x909090;  // "Final", gray
constexpr uint32_t kStripLaterRgb = 0x70B0FF;  // a kickoff later today, blue
constexpr uint32_t kStripScoreRgb = 0xFFFFFF;
constexpr uint32_t kStripLoserRgb = 0x707070;  // a final's losing score

enum class StripState : uint8_t { LIVE = 0, FINAL = 1, LATER = 2 };

struct StripGame {
  uint8_t league{0};
  StripState state{StripState::LIVE};
  uint8_t rank{99};  // the better AP rank of the two sides, 99 when neither is ranked
  bool fav{false};   // a favorite plays in it
  bool on{true};     // its league is on the ticker now (strip_show)
  bool tbd{false};   // later today, with no start time yet: kickoff is ESPN's midnight Eastern placeholder
  bool neutral{false};  // ESPN's neutralSite: a bowl, a tournament game, neither side at home
  uint32_t away_id{0}, home_id{0};
  uint32_t away_rgb{0xFFFFFF}, home_rgb{0xFFFFFF};  // lifted for the panel (strip_rgb)
  int16_t away_score{0}, home_score{0};
  int64_t kickoff{0};
  uint32_t event{0};     // ESPN's id for the game, for two or four games on one screen (games_feed.h)
  int16_t interest{0};   // how worth watching a live one is (best_game.h live_interest)
  char away[8]{}, home[8]{};
  // "4th 1:52", "Half", "Final/OT"; a game later today gets its local
  // kickoff time ("4:25 PM") from the main loop, which has the clock.
  char status[16]{};
};
using StripList = PsVector<StripGame>;

// A team's color as the ticker shows it: ESPN's hex ("00338D"), dark ones
// lifted like the board's abbreviations, near black or none as white.
inline uint32_t strip_rgb(const char *hex) {
  uint32_t c = hex != nullptr && strlen(hex) == 6 ? (uint32_t) strtoul(hex, nullptr, 16) : 0;
  uint32_t r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
  uint32_t m = std::max(r, std::max(g, b));
  if (m < 0x30)
    return 0xFFFFFF;
  if (m < 0xC0) {
    r = r * 0xC0 / m;
    g = g * 0xC0 / m;
    b = b * 0xC0 / m;
  }
  return (r << 16) | (g << 8) | b;
}

// ESPN's shortDetail for a live game, shorter and clock last: "1:52 - 4th"
// is "4th 1:52", "Halftime" is "Half", "End of 3rd" is "End 3rd". Innings
// ("Top 5th") and soccer's minute ("67'") stay as they are.
inline void strip_status(const std::string &d, char *out, size_t n) {
  std::string s = d;
  size_t dash = s.find(" - ");
  if (dash != std::string::npos)
    s = s.substr(dash + 3) + " " + s.substr(0, dash);
  if (s == "Halftime")
    s = "Half";
  if (s.compare(0, 7, "End of ") == 0)
    s = "End " + s.substr(7);
  snprintf(out, n, "%s", s.c_str());
}

// Favorites first, then live, final and later today; ranked games first
// within live and final, later games by kickoff, TBD last. Games level on all that
// keep one order from read to read: by league, start and teams.
inline bool strip_before(const StripGame &a, const StripGame &b) {
  if (a.fav != b.fav)
    return a.fav;
  if (a.state != b.state)
    return a.state < b.state;
  if (a.state != StripState::LATER && a.rank != b.rank)
    return a.rank < b.rank;
  if (a.tbd != b.tbd)
    return b.tbd;
  if (a.state == StripState::LATER && a.kickoff != b.kickoff)
    return a.kickoff < b.kickoff;
  if (a.league != b.league)
    return a.league < b.league;
  if (a.kickoff != b.kickoff)
    return a.kickoff < b.kickoff;
  return a.away_id != b.away_id ? a.away_id < b.away_id : a.home_id < b.home_id;
}

// In place: std::stable_sort would take a buffer of its own from internal
// RAM, up to the size of the list.
inline void strip_sort(StripList &v) { std::sort(v.begin(), v.end(), strip_before); }

// One league's day joins the list: its best kStripMax games. `day` is left
// sorted and cut.
inline void strip_add_day(StripList &v, StripList &day) {
  strip_sort(day);
  if (day.size() > kStripMax)
    day.resize(kStripMax);
  v.insert(v.end(), day.begin(), day.end());
  strip_sort(v);
}

inline bool strip_is_board(const StripGame &g, uint32_t a, uint32_t b) {
  return (g.away_id == a && g.home_id == b) || (g.away_id == b && g.home_id == a);
}

// The games on the ticker other than the board's own (its two team ids).
inline size_t strip_others(const StripList &v, uint32_t a, uint32_t b) {
  size_t n = 0;
  for (const auto &g : v)
    n += !g.on || strip_is_board(g, a, b) ? 0 : 1;
  return std::min(n, kStripMax);
}

// The line kStripLine holds: the board's own text (a long last play is cut
// short well before this) and one pass of three games.
constexpr size_t kStripLine = 1024;

// How the line writes a '#' of its own ("#19 ILL"). LVGL's recolor takes
// every '#' as a color command and its escape doesn't work (9.6.0,
// lv_text_is_cmd tests LV_TEXT_CMD_STATE_WAIT twice), so the 5x8 font has the
// same glyph again at U+FF03 (firmware/fonts/spleen-5x8.bdf).
constexpr const char *kStripHash = "\xEF\xBC\x83";

// Text appended into a fixed buffer, kept NUL-terminated; what doesn't fit
// is dropped. The ticker reuses one buffer, so drawing allocates nothing.
struct StripBuf {
  char *s;
  size_t cap;
  size_t len{0};
  StripBuf(char *buf, size_t n) : s(buf), cap(n) {
    if (cap > 0)
      s[0] = '\0';
  }
  void ch(char c) {
    if (len + 1 < cap) {
      s[len++] = c;
      s[len] = '\0';
    }
  }
  void add(const char *t) {
    for (; *t != '\0'; t++)
      this->ch(*t);
  }
  // Words for a recolored label: each '#' as kStripHash.
  void words(const char *t) {
    for (; *t != '\0'; t++) {
      if (*t == '#')
        this->add(kStripHash);
      else
        this->ch(*t);
    }
  }
  void cut(size_t n) {
    if (n < len) {
      len = n;
      s[len] = '\0';
    }
  }
};

namespace detail {
inline void strip_put(StripBuf &out, uint32_t rgb, const char *text) {
  char cmd[10];
  snprintf(cmd, sizeof cmd, "#%06x ", (unsigned) (rgb & 0xFFFFFF));
  out.add(cmd);
  out.words(text);
  out.ch('#');
}
}  // namespace detail

// One game in LVGL's recolor form: "PHI 7 ARI 14 1st 6:43", "CAR @ MIN 4:25 PM",
// "UVA vs NU 11:00 AM" at a neutral site.
inline void strip_game(const StripGame &g, StripBuf &out) {
  char num[8];
  detail::strip_put(out, g.away_rgb, g.away);
  if (g.state == StripState::LATER) {
    out.add(g.neutral ? " vs " : " @ ");
    detail::strip_put(out, g.home_rgb, g.home);
    out.ch(' ');
    detail::strip_put(out, kStripLaterRgb, g.status);
    return;
  }
  const bool fin = g.state == StripState::FINAL;
  out.ch(' ');
  snprintf(num, sizeof num, "%d", g.away_score);
  detail::strip_put(out, fin && g.away_score < g.home_score ? kStripLoserRgb : kStripScoreRgb, num);
  out.ch(' ');
  detail::strip_put(out, g.home_rgb, g.home);
  out.ch(' ');
  snprintf(num, sizeof num, "%d", g.home_score);
  detail::strip_put(out, fin && g.home_score < g.away_score ? kStripLoserRgb : kStripScoreRgb, num);
  out.ch(' ');
  detail::strip_put(out, fin ? kStripFinalRgb : kStripLiveRgb, g.status);
}

// Pass `turn` of the other games, appended: kStripPerPass of them from
// turn * kStripPerPass on, wrapping, joined with a middle dot. A game that
// doesn't fit whole is left off, so no color command is cut in half.
// Returns how many went in.
inline size_t strip_pass(const StripList &v, uint32_t a, uint32_t b, uint32_t turn, StripBuf &out) {
  size_t idx[kStripMax];
  size_t n = 0;
  for (size_t i = 0; i < v.size() && n < kStripMax; i++)
    if (v[i].on && !strip_is_board(v[i], a, b))
      idx[n++] = i;
  if (n == 0)
    return 0;
  const size_t take = std::min(n, kStripPerPass);
  const size_t from = (size_t) ((uint64_t) turn * kStripPerPass % n);
  size_t put = 0;
  for (size_t s = 0; s < take; s++) {
    char one[128];
    StripBuf g(one, sizeof one);
    if (put > 0)
      g.add(" \xC2\xB7 ");  // a middle dot, one of the panel's glyphs
    strip_game(v[idx[(from + s) % n]], g);
    if (out.len + g.len + 1 > out.cap)
      break;
    out.add(one);
    put++;
  }
  return put;
}

// The ticker's whole line: the board's own text, in the label's own color,
// then this pass of other games. False when no other game goes in: the
// caller then draws the own text as it came, without recolor.
inline bool strip_line(const char *own, const StripList &v, uint32_t a, uint32_t b, uint32_t turn, StripBuf &out) {
  out.words(own);
  const size_t mark = out.len;
  if (mark > 0)
    out.add(" | ");
  if (strip_pass(v, a, b, turn, out) > 0)
    return true;
  out.cut(mark);
  return false;
}

// Characters a recolor line draws (UTF-8 lead bytes only), for the scroll's
// pace: "#rrggbb " and the closing '#' draw nothing.
inline size_t strip_visible_len(const char *s) {
  size_t n = 0;
  const size_t len = strlen(s);
  for (size_t i = 0; i < len; i++) {
    if (s[i] == '#') {
      bool cmd = i + 7 < len && s[i + 7] == ' ';
      for (size_t k = 1; cmd && k < 7; k++)
        cmd = isxdigit((unsigned char) s[i + k]) != 0;
      if (cmd)
        i += 7;
      continue;
    }
    if (((unsigned char) s[i] & 0xC0) != 0x80)
      n++;
  }
  return n;
}

// A league's day is busy while one of its games is live, or one later
// today starts within kStripLiveMs of now (or has started since the read).
inline bool strip_busy_day(const StripList &v, uint8_t league, int64_t now_epoch) {
  for (const auto &g : v) {
    if (g.league != league)
      continue;
    if (g.state == StripState::LIVE)
      return true;
    if (g.state == StripState::LATER && !g.tbd && g.kickoff > 0 &&
        g.kickoff - now_epoch <= (int64_t) (kStripLiveMs / 1000))
      return true;
  }
  return false;
}

// One followed league's day read: when it last came in, and when it last
// failed and how long it waits for that. Found by its league, never by its
// place: the board's league leads the list, so the order changes with every
// card.
struct StripRead {
  uint8_t league{0xFF};
  uint8_t cuts{0};  // reads in a row stopped for the board's own (strip_cut)
  Backoff fails;    // failed reads in a row, and whether ESPN refused one
  uint32_t read_ms{0};
  uint32_t fail_ms{0};
  uint32_t wait_ms{0};  // from fail_ms to the next try
};
using StripReads = std::array<StripRead, kStripKept>;

// When a followed league's day is due again (strip_due_): never read, after
// a failed read, while a game is live or about to start, and otherwise.
inline bool strip_read_due(uint32_t now, const StripRead &r, bool busy_day) {
  if (r.fail_ms != 0)
    return now - r.fail_ms >= r.wait_ms;
  if (r.read_ms == 0)
    return true;
  return now - r.read_ms >= (busy_day ? kStripLiveMs : kStripIdleMs);
}

// A league's day came in: the next read is on the usual clock.
inline void strip_read_ok(StripRead &r, uint32_t now) {
  r.read_ms = now;
  r.fail_ms = 0;
  r.wait_ms = 0;
  r.cuts = 0;
  r.fails.clear();
}

// A league's day read failed: it waits the board's back-off for a run of
// failures (poll_timing.h, from 30 s doubling to 10 minutes, or after a 403
// or 429 from 5 minutes to an hour, ESPN's Retry-After honored), never less
// than kStripRetryMs. Returns the wait.
inline uint32_t strip_failed(StripRead &r, uint32_t now, bool refused, uint32_t retry_after_ms, uint32_t rnd) {
  r.fail_ms = now;
  r.wait_ms = std::max(kStripRetryMs, r.fails.fail(refused, retry_after_ms, rnd));
  return r.wait_ms;
}

// A league's day read was stopped for the board's own: due again at the next
// gap, unless kStripCutsMax went that way in a row, when it counts as failed
// (true). Its games stay up meanwhile, until they are stale (strip_show).
inline bool strip_cut(StripRead &r, uint32_t now, uint32_t rnd) {
  if (r.cuts < 255)
    r.cuts++;
  if (r.cuts <= kStripCutsMax)
    return false;
  strip_failed(r, now, false, 0, rnd);
  return true;
}

inline bool strip_listed(const uint8_t *lg, size_t n, uint8_t league) {
  return std::find(lg, lg + n, league) != lg + n;
}

// The first of the `n` leagues in `lg` whose day is due a read, -1 for none.
inline int strip_due(const StripReads &reads, const uint8_t *lg, size_t n, const StripList &games, uint32_t now,
                     int64_t now_epoch) {
  for (size_t i = 0; i < n; i++) {
    const auto r = std::find_if(reads.begin(), reads.end(), [&](const StripRead &e) { return e.league == lg[i]; });
    if (r == reads.end())
      return lg[i];  // a league new to the list
    if (strip_read_due(now, *r, strip_busy_day(games, lg[i], now_epoch)))
      return lg[i];
  }
  return -1;
}

// Where `league`'s read is noted: its own entry, else a free one, else that
// of the league off the list read longest ago. nullptr when `league` itself
// is no longer on the list.
inline StripRead *strip_read_entry(StripReads &reads, const uint8_t *lg, size_t n, uint8_t league, uint32_t now) {
  if (!strip_listed(lg, n, league))
    return nullptr;
  StripRead *spare = nullptr;
  auto age = [&](const StripRead &r) { return r.league == 0xFF || r.read_ms == 0 ? UINT32_MAX : now - r.read_ms; };
  for (auto &r : reads) {
    if (r.league == league)
      return &r;
    if (!strip_listed(lg, n, r.league) && (spare == nullptr || age(r) > age(*spare)))
      spare = &r;
  }
  if (spare != nullptr) {
    *spare = StripRead{};
    spare->league = league;
  }
  return spare;
}

// A league's new day is in: its last games go, and those of a league whose
// entry another one took (strip_read_entry).
inline void strip_drop_old(const StripReads &reads, StripList &games, uint8_t league) {
  auto kept = [&](uint8_t lg) {
    return std::any_of(reads.begin(), reads.end(), [&](const StripRead &r) { return r.league == lg; });
  };
  games.erase(std::remove_if(games.begin(), games.end(),
                             [&](const StripGame &g) { return g.league == league || !kept(g.league); }),
              games.end());
}

// Before each draw: only the games of the `n` leagues in `lg` are on the
// ticker, so scores nothing reads again never show as live. A league loses
// its games when it comes back on with its day due again, and when its last
// good read is stale (kStripStaleLiveMs, kStripStaleIdleMs) because its reads
// fail or are stopped; it is read at the next gap its back-off allows.
inline void strip_show(StripReads &reads, StripList &games, const uint8_t *lg, size_t n, uint32_t now,
                       int64_t now_epoch) {
  for (size_t i = 0; i < n; i++) {
    const uint8_t league = lg[i];
    bool any = false, off = false;
    for (const auto &g : games) {
      if (g.league == league) {
        any = true;
        off = off || !g.on;
      }
    }
    if (!any)
      continue;
    auto r = std::find_if(reads.begin(), reads.end(), [&](const StripRead &e) { return e.league == league; });
    if (r == reads.end() && !off)
      continue;
    if (r != reads.end() && r->read_ms != 0) {
      const bool busy = strip_busy_day(games, league, now_epoch);
      const uint32_t age = now - r->read_ms;
      if (age < (busy ? kStripStaleLiveMs : kStripStaleIdleMs) && (!off || age < (busy ? kStripLiveMs : kStripIdleMs)))
        continue;
    }
    if (r != reads.end())
      r->read_ms = 0;
    games.erase(std::remove_if(games.begin(), games.end(), [&](const StripGame &g) { return g.league == league; }),
                games.end());
  }
  for (auto &g : games)
    g.on = strip_listed(lg, n, g.league);
}

}  // namespace espn
