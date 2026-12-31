// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What the Flights page (firmware/pages/flights.yaml) draws: a message, the
// card for one plane, or the list of the nearest four, as text for its
// labels. The component works out the inputs from its last read; this file
// only turns them into words, so the host tests cover every screen.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "flights.h"
#include "poll_timing.h"

// Built for size, as flights.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// Why the last read failed, for the state document and the page's message.
enum class FlErr : uint8_t { NONE, NET, LIMIT, HTTP };

inline const char *fl_err_word(FlErr e) {
  switch (e) {
    case FlErr::NET:
      return "net";
    case FlErr::LIMIT:
      return "limit";
    case FlErr::HTTP:
      return "http";
    default:
      return "none";
  }
}

// The owner's receiver is read this often.
constexpr uint32_t kFlReceiverMs = 10 * 1000;
// adsb.lol is read every flevery minutes (flights.h kFlEveryDefault).
// Failed reads of the receiver in a row before adsb.lol takes over. While
// it has, the receiver is tried again this often, and takes back over the
// first time it answers.
constexpr uint8_t kFlReceiverFails = 2;
constexpr uint32_t kFlReceiverRetryMs = 60 * 1000;
// Whether a failed read of the receiver is what the page should say: not once
// adsb.lol has taken over (fails, before this one) and its last read worked.
inline bool fl_receiver_error_counts(uint8_t fails, bool lol_read, bool lol_failing) {
  return fails < kFlReceiverFails || !lol_read || lol_failing;
}
// Without a receiver that answers, the planes come from adsb.fi, read this
// often. It has no daily limit, so the page reads it far more often than
// adsb.lol. After this many failed reads in a row adsb.lol takes over, at
// its own pace (fl_lol_gap_ms), and adsb.fi is tried again every 15
// minutes, taking back over the first time it answers.
constexpr uint32_t kFlFiMs = 30 * 1000;
constexpr uint8_t kFlFiFails = 2;
constexpr uint32_t kFlFiRetryMs = 15 * 60 * 1000;
inline bool fl_fi_up(uint8_t fails) { return fails < kFlFiFails; }
// With Flights down and rare planes taking the panel (wake.h rare_take_step),
// the receiver keeps its 10 s and adsb.lol is read this often, or as often
// as the page reads it when that is slower: at most 288 reads a day.
constexpr uint32_t kFlWatchLolMs = 5 * 60 * 1000;
// The time between two reads of adsb.lol: every, the minutes as saved, key,
// whether the owner has one, and on, whether the page is up (else the watch
// for a rare plane is reading).
inline uint32_t fl_lol_gap_ms(uint8_t every, bool key, bool on) {
  const uint32_t gap = (uint32_t) fl_every(every) * (key ? 30 * 1000 : 60 * 1000);
  return !on && gap < kFlWatchLolMs ? kFlWatchLolMs : gap;
}
// The time between two tries of adsb.fi: fails, its failed reads in a row,
// and on as for adsb.lol.
inline uint32_t fl_fi_gap_ms(uint8_t fails, bool on) {
  return !fl_fi_up(fails) ? kFlFiRetryMs : on ? kFlFiMs : kFlWatchLolMs;
}
// Whether adsb.lol or adsb.fi is due a read: never read (last_ms 0), or gap_ms since
// the last one. The times are 64-bit millis_64(), which don't come round, so
// the last read's time is kept while the page is down: coming back up, as a
// page of a rotation does every few minutes, never reads sooner than the gap.
inline bool fl_lol_due(uint64_t last_ms, uint64_t now_ms, uint32_t gap_ms) {
  return last_ms == 0 || now_ms - last_ms >= gap_ms;
}
// A read older than this isn't drawn: the page says it is looking, or that
// it can't reach the data. A read and a half of the receiver's slowest (quick
// is the receiver or adsb.fi, which is read more often still), and
// for adsb.lol the page's time between reads and 90 s more, so the planes
// stay up, flying on from where they were, until the next read is in.
constexpr uint32_t kFlStaleMs = 150 * 1000;
constexpr uint32_t kFlStaleOverMs = 90 * 1000;
inline uint32_t fl_stale_ms(bool quick, uint8_t every, bool key) {
  return quick ? kFlStaleMs : fl_lol_gap_ms(every, key, true) + kFlStaleOverMs;
}
// The page coming up after a read's stale time or more down forgets the
// reads from before (their millis() stamps): 49.7 days on, millis() comes
// round to them again and they would pass for fresh. down_ms and now_ms are
// 64-bit millis_64() times, which don't come round.
inline bool fl_up_forgets(uint64_t down_ms, uint64_t now_ms, uint32_t stale_ms = kFlStaleMs) {
  return now_ms - down_ms >= stale_ms;
}
// Routes: one lookup per 15 s at most, only for the card's plane, kept for
// 3 hours (1 hour for a callsign adsbdb doesn't know).
constexpr uint32_t kFlRouteGapMs = 15 * 1000;
constexpr uint32_t kFlRouteHitMs = 3 * 3600 * 1000;
constexpr uint32_t kFlRouteMissMs = 3600 * 1000;
constexpr size_t kFlRouteCache = 16;
// A daily limit's wait is kept up to a day.
constexpr uint32_t kFlLimitMaxMs = 24 * 3600 * 1000;
// The waits after failed reads (adsb.lol's, a route's, the Space Station's)
// are kept through a shorter time down, since one may still be running: a
// limit's wait goes up to a day (kFlLimitMaxMs). Down longer than that and
// the fetch task's deadline for a read still running when the page went
// down, every one has run out; 49.7 days on, millis() comes round to the old
// failure and its wait would run again, so the page coming up forgets them.
constexpr uint32_t kFlWaitsForgetMs = kFlLimitMaxMs + 10 * 60 * 1000;
inline bool fl_up_forgets_waits(uint64_t down_ms, uint64_t now_ms) { return now_ms - down_ms >= kFlWaitsForgetMs; }
// A failed read's wait forgotten: no failure, no wait left, no failures in
// a row.
inline void fl_forget_wait(uint32_t &fail_ms, uint32_t &backoff_ms, Backoff &streak) {
  fail_ms = 0;
  backoff_ms = 0;
  streak.clear();
}
// With more than one plane, the card and the list of the nearest take turns
// this long each. A plane about to pass overhead keeps the card.
constexpr uint32_t kFlTurnMs = 8000;
constexpr size_t kFlListRows = 4;

enum class FlScreen : uint8_t { MESSAGE, CARD, LIST };

struct FlView {
  FlScreen screen{FlScreen::MESSAGE};
  // MESSAGE: a title and the line under it.
  char title[24]{};
  char sub[48]{};
  // CARD
  char call[12]{};
  bool emergency{false};
  char airline[16]{};  // two panels only; "" when unknown or no room
  char line2[24]{};    // the route, else the registration
  bool route{false};   // line2 is a route, drawn in gold
  char type[24]{};
  char alt[32]{};    // two panels: the altitude and the speed together
  char speed[16]{};  // one panel: the speed on its own line
  char where[24]{};  // "2.4 mi SW", or "Overhead in 40 s"
  int8_t vdir{0};    // 1 climbing, -1 descending, 0 level or overhead
  bool overhead{false};
  // LIST: a row per plane; one panel puts the altitude and distance on a
  // second row under the callsign.
  uint8_t rows{0};
  char row[kFlListRows][24]{};
  char row2[kFlListRows][16]{};
  bool row_emergency[kFlListRows]{};
  // No plane within the distance and the owner picked the weather for it:
  // the page draws the Weather page's look in its place (pages/flights.yaml).
  bool weather{false};
};

struct FlPageIn {
  bool home{false};   // the weather town is found
  bool finding{false};  // a town is set and its place still being looked up; home is false
  const char *addr{nullptr};  // the device page's address, for the ask with no town (wx_town_ask)
  bool fresh{false};  // the last good read is recent enough to draw
  FlErr err{FlErr::NONE};
  uint32_t wait_s{0};      // left on adsb.lol's wait after a refusal
  const char *radius{""};  // "10 mi"
  bool metric{false};
  bool wide{true};       // two panels, 128 wide
  bool list_turn{false};  // the list's turn, when there is more than one plane
};

// "12,400" or "3,780", the unit left off; "Ground"; "" when unknown.
inline const char *fl_alt_short(char *out, size_t n, const Plane &p, bool metric) {
  if (n == 0)
    return out;
  out[0] = '\0';
  if (p.ground)
    snprintf(out, n, "Ground");
  else if (p.alt_ft != kAltUnknown)
    fl_grouped(out, n, metric ? fl_ft_to_m(p.alt_ft) : (long) p.alt_ft);
  return out;
}

// "2.4mi", for the narrow list.
inline const char *fl_dist_short(char *out, size_t n, float km, bool metric) {
  char d[16];
  dist_text(d, sizeof(d), km, metric);
  size_t at = 0;
  for (const char *c = d; *c && at + 1 < n; c++)
    if (*c != ' ')
      out[at++] = *c;
  if (n > 0)
    out[at] = '\0';
  return out;
}

inline void fl_message(FlView &v, const char *title, const char *sub) {
  v.screen = FlScreen::MESSAGE;
  snprintf(v.title, sizeof(v.title), "%s", title);
  snprintf(v.sub, sizeof(v.sub), "%s", sub);
}

// The page for now. sky's planes are where they are now (moved on from the
// read), nearest first as the read had them; card is the card's plane, -1
// for none; route its route when one fits, else nullptr.
inline void fl_compose(const FlPageIn &in, const Sky &sky, int card, const Route *route, FlView &v) {
  v = FlView{};
  if (!in.home && !in.finding) {
    char ask[sizeof(v.sub)];
    wx_town_ask(ask, sizeof(ask), in.addr);
    fl_message(v, "Flights", ask);
    return;
  }
  if (in.err == FlErr::LIMIT && in.wait_s > 0) {
    char sub[48];
    if (in.wait_s >= 3600)
      snprintf(sub, sizeof(sub), "Daily limit, back in %uh", (unsigned) ((in.wait_s + 3599) / 3600));
    else
      snprintf(sub, sizeof(sub), "Back in %u min", (unsigned) ((in.wait_s + 59) / 60));
    fl_message(v, "Flight data paused", sub);
    return;
  }
  if (!in.home || !in.fresh) {
    if (in.err == FlErr::NET || in.err == FlErr::HTTP)
      fl_message(v, "Flights", "Can't reach flight data");
    else
      fl_message(v, "Flights", "Looking for planes");
    return;
  }
  if (sky.n == 0 || card < 0 || card >= sky.n) {
    char sub[48];
    snprintf(sub, sizeof(sub), "No planes within %s", in.radius);
    fl_message(v, "Flights", sub);
    return;
  }

  const Plane &p = sky.p[card];
  Cpa c = plane_cpa(p);
  v.overhead = cpa_overhead(c);
  if (in.list_turn && sky.n > 1 && !v.overhead) {
    v.screen = FlScreen::LIST;
    v.rows = (uint8_t) (sky.n < kFlListRows ? sky.n : kFlListRows);
    for (uint8_t i = 0; i < v.rows; i++) {
      const Plane &q = sky.p[i];
      char alt[16], dist[16];
      fl_alt_short(alt, sizeof(alt), q, in.metric);
      v.row_emergency[i] = q.emergency;
      if (in.wide) {
        dist_text(dist, sizeof(dist), q.dist_km, in.metric);
        snprintf(v.row[i], sizeof(v.row[i]), "%-8.8s%-7s%6s", plane_label(q), alt, dist);
      } else {
        fl_dist_short(dist, sizeof(dist), q.dist_km, in.metric);
        snprintf(v.row[i], sizeof(v.row[i]), "%.8s", plane_label(q));
        snprintf(v.row2[i], sizeof(v.row2[i]), "%s %s", alt, dist);
      }
    }
    return;
  }

  v.screen = FlScreen::CARD;
  snprintf(v.call, sizeof(v.call), "%s", plane_label(p));
  v.emergency = p.emergency;
  const char *airline = p.call[0] ? airline_short(p.call) : nullptr;
  if (in.wide && airline != nullptr) {
    // Right of the callsign (8 px a character) in the 5 px font, cut to fit.
    int room = (128 - 8 * (int) strlen(v.call) - 4) / 5;
    if (room > 0)
      snprintf(v.airline, sizeof(v.airline), "%.*s", room, airline);
  }
  if (route != nullptr) {
    snprintf(v.line2, sizeof(v.line2), "%s > %s", route->from, route->to);
    v.route = true;
  } else if (p.call[0] && p.reg[0]) {
    snprintf(v.line2, sizeof(v.line2), "%s", p.reg);
  }
  plane_type_name(v.type, sizeof(v.type), p.type, in.wide);
  char alt[16], speed[16];
  alt_text(alt, sizeof(alt), p, in.metric);
  speed_text(speed, sizeof(speed), p.ground ? NAN : p.gs_kt, in.metric);
  if (in.wide) {
    snprintf(v.alt, sizeof(v.alt), "%s%s%s", alt, alt[0] && speed[0] ? "  " : "", speed);
  } else {
    snprintf(v.alt, sizeof(v.alt), "%s", alt);
    snprintf(v.speed, sizeof(v.speed), "%s", speed);
  }
  if (v.overhead) {
    unsigned secs = (unsigned) lroundf(c.secs);
    snprintf(v.where, sizeof(v.where), in.wide ? "Overhead in %u s" : "Overhead %us", secs);
  } else {
    where_text(v.where, sizeof(v.where), p, in.metric);
    v.vdir = (int8_t) (p.ground ? 0 : vrate_dir(p.vrate_fpm));
  }
}

// Set by firmware/pages/flights.yaml around a page change the panel makes
// itself (After the game), so the page select's callback doesn't take it
// for somebody picking Flights.
struct FlFlags {
  bool own_change{false};
};
inline FlFlags &fl_flags() {
  static FlFlags f;
  return f;
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
