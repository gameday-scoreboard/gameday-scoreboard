// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// One golfer's place in the round from an ESPN golf leaderboard document
// (site.web.api.espn.com/apis/site/v2/sports/golf/leaderboard?league=<tour>&event=<id>):
// thru, hole, start hole, tee time, playoff, cut. Header only, host tested
// in tests/test_golf_leaderboard.cpp.
//
// What ESPN sends in competitors[].status (recorded at the RSM Classic and
// the Masters after the final round, the Australian Open before round 1,
// and the Hero World Challenge during round 1, read every 2 minutes):
//   period         the golfer's round; 5 for the four golfers in the RSM
//                  playoff
//   thru           holes finished in that round, 18 when done; 0 before
//                  teeing off; missing for golfers who missed the cut
//   hole           the last hole played: 9 for a round started on the 10th
//                  tee and finished
//   startHole      1 or 10; 0 for the playoff round; missing for a golfer
//                  who withdrew in round 1
//   teeTime        "2026-11-22T13:26Z" (UTC, no seconds)
//   playoff        true for golfers in a playoff
//   displayValue   "F", "CUT", "WD", or the tee time before the round
//   position       displayName "1", "T21", or "-" for a golfer cut or not
//                  started (whose id still holds a number); isTie
//   type.state     "pre", "in", "post"; type.name STATUS_SCHEDULED,
//                  STATUS_FINISH, STATUS_CUT (withdrawn golfers too, with
//                  displayValue "WD")
// During a round a golfer on the course is "in" with thru and hole moving
// ("Thru 12"), and a golfer done for the day is "post" with thru 18 ("F")
// while the round goes on, so FINISHED means finished the round shown.
// In 2-minute reads of the Hero, most reads moved some golfer's thru; the
// scoreboard's hole count and this thru were a hole apart for a golfer now
// and then, either way round, for one read.
#pragma once

#include <ArduinoJson.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "espn_parse.h"
#include "golf_course.h"

namespace espn {
namespace golf {

enum class GolfState : uint8_t {
  UNKNOWN,
  SCHEDULED,     // type.state "pre"
  IN_PROGRESS,   // type.state "in"
  FINISHED,      // type.state "post", not cut: done with `round`
  CUT,           // STATUS_CUT
  WITHDRAWN,     // displayValue "WD"
  DISQUALIFIED,  // displayValue "DQ"
};

// thru when ESPN sent none.
constexpr uint8_t kThruUnknown = 0xFF;

// Fixed size, no heap.
struct GolfStatus {
  std::array<char, 12> id{};   // ESPN athlete id
  GolfState state = GolfState::UNKNOWN;
  uint8_t round = 0;           // 1 to 4, 5 for a playoff; 0 = not sent
  uint8_t thru = kThruUnknown; // 0 to 18
  uint8_t hole = 0;            // last hole played, 1 to 18; 0 = not sent
  uint8_t start_hole = 0;      // 1 to 18; 0 = not sent (or the playoff's 0)
  int64_t tee_time = 0;        // UTC seconds; 0 = not sent
  bool playoff = false;
  uint8_t place = 0;           // position.displayName's number, 1 to 255; 0 for "-" or none
  bool tied = false;           // position.isTie, only with a place
};

namespace detail {

// Days from 1970-01-01 to a civil date (Howard Hinnant's days_from_civil).
inline int64_t golf_days_from_civil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

// "2026-11-22T13:26Z" or "2026-11-22T13:26:00Z" to UTC seconds; 0 when it
// isn't one. No std::string, so a read allocates nothing outside the JSON
// document.
inline int64_t tee_time_utc(const char *s) {
  if (s == nullptr) return 0;
  int v[6] = {};
  const int n = scan_counts(s, "422222", "--T::", v);
  const int y = v[0], mo = v[1], d = v[2], h = v[3], mi = v[4];
  int sec = v[5];
  if (n < 5 || y < 1970 || y > 2200 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 ||
      mi > 59 || sec < 0 || sec > 60)
    return 0;
  if (n == 5) sec = 0;
  return golf_days_from_civil(y, static_cast<unsigned>(mo), static_cast<unsigned>(d)) * 86400 + h * 3600 +
         mi * 60 + sec;
}

inline GolfState state_of(JsonObjectConst s) {
  const char *shown = s["displayValue"].as<const char *>();
  if (shown != nullptr && strcmp(shown, "WD") == 0) return GolfState::WITHDRAWN;
  if (shown != nullptr && strcmp(shown, "DQ") == 0) return GolfState::DISQUALIFIED;
  const char *name = s["type"]["name"].as<const char *>();
  if (name != nullptr && strcmp(name, "STATUS_CUT") == 0) return GolfState::CUT;
  const char *state = s["type"]["state"].as<const char *>();
  if (state == nullptr) return GolfState::UNKNOWN;
  if (strcmp(state, "pre") == 0) return GolfState::SCHEDULED;
  if (strcmp(state, "in") == 0) return GolfState::IN_PROGRESS;
  if (strcmp(state, "post") == 0) return GolfState::FINISHED;
  return GolfState::UNKNOWN;
}

// "1" to 1, "T21" to 21; "-", empty or anything else to 0.
inline uint8_t place_number(const char *s) {
  if (s == nullptr) return 0;
  if (s[0] == 'T') s++;
  if (s[0] < '1' || s[0] > '9') return 0;
  int n = 0;
  for (; *s != '\0'; s++) {
    if (*s < '0' || *s > '9') return 0;
    n = n * 10 + (*s - '0');
    if (n > 255) return 0;
  }
  return static_cast<uint8_t>(n);
}

inline uint8_t hole_number(JsonVariantConst v) {
  int n = v | 0;
  return (n >= 1 && n <= 18) ? static_cast<uint8_t>(n) : 0;
}

}  // namespace detail

// Fills `out` from one entry of competitions[0].competitors. False when the
// entry has no id. A missing status leaves everything unknown.
inline bool parse_golf_status(JsonObjectConst c, GolfStatus &out) {
  out = GolfStatus{};
  const char *id = c["id"].as<const char *>();
  if (id == nullptr || id[0] == '\0') return false;
  strncpy(out.id.data(), id, out.id.size() - 1);
  JsonObjectConst s = c["status"];
  if (s.isNull()) return true;
  out.state = detail::state_of(s);
  int round = s["period"] | 0;
  out.round = (round >= 1 && round <= 5) ? static_cast<uint8_t>(round) : 0;
  JsonVariantConst thru = s["thru"];
  if (thru.is<int>()) {
    int t = thru.as<int>();
    if (t >= 0 && t <= 18) out.thru = static_cast<uint8_t>(t);
  }
  out.hole = detail::hole_number(s["hole"]);
  out.start_hole = detail::hole_number(s["startHole"]);
  out.tee_time = detail::tee_time_utc(s["teeTime"].as<const char *>());
  out.playoff = s["playoff"] | false;
  out.place = detail::place_number(s["position"]["displayName"].as<const char *>());
  out.tied = out.place != 0 && (s["position"]["isTie"] | false);
  return true;
}

// The winner: first and alone once the competition is final (a playoff
// leaves the winner at "1" and the others at "2" and down).
inline bool is_winner(const GolfStatus &s, const GolfTournament &t) {
  return t.round_state == GolfRoundState::FINAL && s.place == 1 && !s.tied;
}

namespace detail {

// A reader with one character of push-back, so the walk below can look at
// the next character and still hand it to ArduinoJson.
template<typename R> struct PeekReader {
  R &in;
  int held = -2;  // -2: nothing held
  explicit PeekReader(R &r) : in(r) {}
  int read() {
    if (held != -2) {
      int c = held;
      held = -2;
      return c;
    }
    return in.read();
  }
  size_t readBytes(char *dst, size_t n) {
    size_t k = 0;
    if (n > 0 && held >= 0) {
      dst[k++] = static_cast<char>(held);
      held = -2;
    }
    return k + in.readBytes(dst + k, n - k);
  }
  void unread(int c) { held = c; }
  int next_non_space() {
    for (;;) {
      int c = read();
      if (c != ' ' && c != '\n' && c != '\r' && c != '\t') return c;
    }
  }
};

// A document already in memory, as a reader.
struct TextReader {
  const char *p;
  const char *end;
  int read() { return p < end ? static_cast<unsigned char>(*p++) : -1; }
  size_t readBytes(char *dst, size_t n) {
    size_t left = static_cast<size_t>(end - p);
    size_t k = left < n ? left : n;
    memcpy(dst, p, k);
    p += k;
    return k;
  }
};

// Reads up to and past the `[` of `"competitors": [`. A leaderboard has one
// such key, competitions[0]'s (in all 9 recorded); the same word inside a
// string can't match, since its quotes are escaped there. A string value
// that is exactly "competitors" ahead of the key would stop the walk (no
// recorded document has one).
template<typename R> bool skip_to_competitors(PeekReader<R> &in) {
  static const char kKey[] = "\"competitors\"";
  const size_t n = sizeof(kKey) - 1;
  size_t matched = 0;
  while (matched < n) {
    int c = in.read();
    if (c < 0) return false;
    if (c == kKey[matched]) {
      matched++;
    } else {
      matched = (c == kKey[0]) ? 1 : 0;  // '"' is only first and last
    }
  }
  return in.next_non_space() == ':' && in.next_non_space() == '[';
}

}  // namespace detail

// Calls fn(const GolfStatus &) for each golfer in a leaderboard document, in
// ESPN's order, until fn returns false. `in` is anything with read() and
// readBytes(), like the HTTP stream. Each golfer goes through the filter on
// its own, so the JSON document holds one golfer at a time, never the field:
// a whole field through the same filter took 57,745 B for the RSM Classic
// (147 golfers) and 67,505 B for the Australian Open (156) on the host.
// False when the input has no competitors list or breaks off inside it.
template<typename R, typename F> bool each_golf_status(R &in, F fn) {
  JsonDocument filter(espn::detail::json_allocator());
  filter["id"] = true;
  JsonObject fs = filter["status"].to<JsonObject>();
  fs["period"] = true;
  fs["thru"] = true;
  fs["hole"] = true;
  fs["startHole"] = true;
  fs["teeTime"] = true;
  fs["playoff"] = true;
  fs["displayValue"] = true;
  fs["type"]["name"] = true;
  fs["type"]["state"] = true;
  fs["position"]["displayName"] = true;
  fs["position"]["isTie"] = true;

  detail::PeekReader<R> pin(in);
  if (!detail::skip_to_competitors(pin)) return false;
  JsonDocument doc(espn::detail::json_allocator());
  int c = pin.next_non_space();
  if (c == ']') return true;
  for (;;) {
    if (c != '{') return false;
    pin.unread(c);
    DeserializationError err = deserializeJson(doc, pin, DeserializationOption::Filter(filter),
                                               DeserializationOption::NestingLimit(20));
    if (err) return false;
    GolfStatus s;
    if (parse_golf_status(doc.as<JsonObjectConst>(), s) && !fn(s)) return true;
    c = pin.next_non_space();
    if (c == ']') return true;
    if (c != ',') return false;
    c = pin.next_non_space();
  }
}

// Finds athlete `athlete_id` in a whole leaderboard document and fills `out`.
// False both when the golfer isn't in the field and when the read failed
// before reaching them; `read_ok`, when given, tells the two apart (false:
// the document broke off, a golfer didn't parse or memory ran out). On a
// failed read, keep the golfer's last status rather than clearing it.
inline bool parse_golf_status(const char *json, size_t len, const char *athlete_id, GolfStatus &out,
                              bool *read_ok = nullptr) {
  out = GolfStatus{};
  if (read_ok != nullptr) *read_ok = false;
  if (json == nullptr || athlete_id == nullptr) return false;
  detail::TextReader in{json, json + len};
  bool found = false;
  bool ok = each_golf_status(in, [&](const GolfStatus &s) {
    if (strcmp(s.id.data(), athlete_id) != 0) return true;
    out = s;
    found = true;
    return false;
  });
  if (read_ok != nullptr) *read_ok = ok;
  return found;
}

}  // namespace golf
}  // namespace espn
