// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// One golfer's place in the round from an ESPN golf leaderboard document
// (site.web.api.espn.com/apis/site/v2/sports/golf/leaderboard?league=<tour>&event=<id>):
// thru, hole, start hole, tee time, playoff, cut. Header only, host tested
// in tests/test_golf_leaderboard.cpp.
//
// What ESPN sends in competitors[].status (recorded at the RSM Classic and
// the Masters after the final round, and the Hero World Challenge and the
// Australian Open before round 1):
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
//   type.state     "pre", "in", "post"; type.name STATUS_SCHEDULED,
//                  STATUS_FINISH, STATUS_CUT (withdrawn golfers too, with
//                  displayValue "WD")
// No live round was recorded from this endpoint, so thru 1 to 17 and
// type.state "in" have not been seen from it yet.
#pragma once

#include <ArduinoJson.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "espn_parse.h"

namespace espn {
namespace golf {

enum class GolfState : uint8_t {
  UNKNOWN,
  SCHEDULED,     // type.state "pre"
  IN_PROGRESS,   // type.state "in"
  FINISHED,      // type.state "post", not cut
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
  int y = 0, mo = 0, d = 0, h = 0, mi = 0, sec = 0;
  int n = sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &sec);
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
  return true;
}

// Finds athlete `athlete_id` in a whole leaderboard document and fills
// `out`. The filter keeps each golfer's id and the status fields read above,
// so the rounds, statistics and athlete blocks never reach the document.
inline bool parse_golf_status(const char *json, size_t len, const char *athlete_id, GolfStatus &out) {
  out = GolfStatus{};
  if (json == nullptr || athlete_id == nullptr) return false;
  JsonDocument filter(espn::detail::json_allocator());
  JsonObject f = filter["events"][0]["competitions"][0]["competitors"][0].to<JsonObject>();
  f["id"] = true;
  JsonObject fs = f["status"].to<JsonObject>();
  fs["period"] = true;
  fs["thru"] = true;
  fs["hole"] = true;
  fs["startHole"] = true;
  fs["teeTime"] = true;
  fs["playoff"] = true;
  fs["displayValue"] = true;
  fs["type"]["name"] = true;
  fs["type"]["state"] = true;

  JsonDocument doc(espn::detail::json_allocator());
  DeserializationError err = deserializeJson(doc, json, len, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(20));
  if (err) return false;
  JsonArrayConst comps = doc["events"][0]["competitions"];
  for (JsonObjectConst comp : comps) {
    for (JsonObjectConst c : comp["competitors"].as<JsonArrayConst>()) {
      const char *id = c["id"].as<const char *>();
      if (id != nullptr && strcmp(id, athlete_id) == 0) return parse_golf_status(c, out);
    }
  }
  return false;
}

}  // namespace golf
}  // namespace espn
