// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The course table and the cut from an ESPN golf leaderboard document
// (site.web.api.espn.com/apis/site/v2/sports/golf/leaderboard?league=<tour>&event=<id>).
// Header only, host tested in tests/test_golf_leaderboard.cpp.
//
// What ESPN sends under events[0]:
//   courses[]            one per course played that week; two on a
//                        two-course week (the RSM Classic), `host: true` on
//                        the main one
//     id, name           "10586", "Sea Island Golf Club (Seaside Course)"
//     shotsToPar         the course's par, 70
//     totalYards         7157
//     holes[]            number 1 to 18, shotsToPar (the hole's par) and
//                        totalYards
//   tournament
//     cutRound           the round after which the cut is made; 0 for an
//                        event with no cut (the Hero World Challenge)
//     cutScore           the cut line to par, -2
//     cutCount           golfers who made it; 0 until the cut is made
//                        (before round 1 and after the final, recorded;
//                        what it holds during the cut round isn't, so a
//                        count sent before the competition is past the cut
//                        round counts as projected, not made)
//   competitions[0].status
//     period             the round the competition is on: 0 before round
//                        1, 5 for the RSM Classic's playoff
//     type.name          STATUS_SCHEDULED, STATUS_IN_PROGRESS,
//                        STATUS_PLAY_COMPLETE (a round done, the next not
//                        started: the Australian Open after round 1),
//                        STATUS_FINAL
//     type.state         "pre", "in", "post"
// The round state comes from the competition: the event's own status can
// read differently.
// The leaderboard does not say which course each golfer's round was on;
// that is `rounds[].courseId` in the player summary, which matches a
// course's `id` here (course_by_id).
//
// Yards are not always right: Kingston Heath (the 2026 Australian Open)
// lists hole 15 as a par 3 of 492 yards. A hole whose yards don't fit its
// par is flagged, and display_yards() gives the typical yards for its par
// instead.
#pragma once

#include <ArduinoJson.h>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "espn_parse.h"

namespace espn {
namespace golf {

constexpr int kMaxCourses = 2;
constexpr int kCourseHoles = 18;

struct GolfHole {
  uint8_t par = 0;              // 3 to 5; 0 when ESPN sent none or another value
  uint16_t yards = 0;           // as ESPN sent it; 0 when it sent none
  bool yards_suspect = false;   // yards missing or out of line for the par
};

// Fixed size, no heap.
struct GolfCourse {
  std::array<char, 12> id{};     // "10586"
  std::array<char, 48> name{};   // cut at a whole UTF-8 character
  uint8_t par = 0;               // the course's par, 70
  uint16_t yards = 0;            // 7157
  bool host = false;
  uint8_t holes = 0;             // holes with a par, up to 18
  std::array<GolfHole, kCourseHoles> hole{};  // hole[n - 1] is hole n
};

struct GolfCut {
  uint8_t round = 0;       // cutRound; 0 = this event has no cut
  uint16_t count = 0;      // cutCount; 0 = none sent
  int8_t score = 0;        // cutScore to par; read it only when count > 0
  bool projected = false;  // a count sent before the cut round was over
  bool made() const { return count > 0 && !projected; }
};

// The competition's round state, competitions[0].status.
enum class GolfRoundState : uint8_t {
  UNKNOWN,
  SCHEDULED,      // "pre": round 1 not started
  IN_PROGRESS,    // "in": a round under way
  PLAY_COMPLETE,  // STATUS_PLAY_COMPLETE, or "post" without STATUS_FINAL
  FINAL,          // STATUS_FINAL: the event is over
};

struct GolfTournament {
  std::array<GolfCourse, kMaxCourses> courses{};
  uint8_t n_courses = 0;   // courses kept, up to kMaxCourses
  GolfCut cut;
  uint8_t round = 0;       // competitions[0].status.period, 0 to 5
  GolfRoundState round_state = GolfRoundState::UNKNOWN;
  // True once `round` is done: a round played and no other started.
  bool round_over() const {
    return this->round_state == GolfRoundState::PLAY_COMPLETE || this->round_state == GolfRoundState::FINAL;
  }
};

// False when the yards can't be right for the par: a par 3 over 300, a par
// 4 under 250 or over 520, a par 5 under 440, or no yards at all. The 8
// courses recorded in 2026 (144 holes, majors included) flag only
// Kingston Heath's 15th; the longest par 4 among them is 520 yards
// (Augusta's 11th).
inline bool yards_fit_par(uint8_t par, uint16_t yards) {
  if (yards == 0) return false;
  switch (par) {
    case 3:
      return yards <= 300;
    case 4:
      return yards >= 250 && yards <= 520;
    case 5:
      return yards >= 440;
    default:
      return false;
  }
}

// The yards a drawn hole uses when ESPN's don't fit: the average for that
// par over the 8 recorded courses (189, 428 and 570), rounded to 10.
inline uint16_t typical_yards(uint8_t par) {
  switch (par) {
    case 3:
      return 190;
    case 4:
      return 430;
    case 5:
      return 570;
    default:
      return 0;
  }
}

inline uint16_t display_yards(const GolfHole &h) { return h.yards_suspect ? typical_yards(h.par) : h.yards; }

inline const GolfCourse *course_by_id(const GolfTournament &t, const char *id) {
  if (id == nullptr || id[0] == '\0') return nullptr;
  for (int i = 0; i < t.n_courses; i++) {
    if (strcmp(t.courses[i].id.data(), id) == 0) return &t.courses[i];
  }
  return nullptr;
}

namespace detail {

// Copies `s` into `out`, cut short at a whole UTF-8 character.
template<size_t N> inline void copy_text(const char *s, std::array<char, N> &out) {
  out.fill('\0');
  if (s == nullptr) return;
  size_t len = strlen(s);
  if (len > N - 1) {
    len = N - 1;
    // Back off over continuation bytes, then the lead byte they belong to.
    while (len > 0 && (static_cast<unsigned char>(s[len]) & 0xC0) == 0x80) len--;
  }
  memcpy(out.data(), s, len);
}

inline void parse_course(JsonObjectConst c, GolfCourse &out) {
  out = GolfCourse{};
  copy_text(c["id"].as<const char *>(), out.id);
  copy_text(c["name"].as<const char *>(), out.name);
  int par = c["shotsToPar"] | 0;
  int yards = c["totalYards"] | 0;
  out.par = (par > 0 && par < 100) ? static_cast<uint8_t>(par) : 0;
  out.yards = (yards > 0 && yards < 20000) ? static_cast<uint16_t>(yards) : 0;
  out.host = c["host"] | false;
  for (JsonObjectConst h : c["holes"].as<JsonArrayConst>()) {
    int n = h["number"] | 0;
    if (n < 1 || n > kCourseHoles) continue;
    GolfHole &hole = out.hole[n - 1];
    int hp = h["shotsToPar"] | 0;
    int hy = h["totalYards"] | 0;
    hole.par = (hp >= 3 && hp <= 5) ? static_cast<uint8_t>(hp) : 0;
    hole.yards = (hy > 0 && hy < 2000) ? static_cast<uint16_t>(hy) : 0;
    hole.yards_suspect = !yards_fit_par(hole.par, hole.yards);
  }
  // Counted after the loop, so a hole listed twice counts once, by its last entry.
  out.holes = 0;
  for (const GolfHole &h : out.hole)
    if (h.par != 0) out.holes++;
}

inline GolfRoundState round_state_of(JsonObjectConst status) {
  const char *name = status["type"]["name"].as<const char *>();
  if (name != nullptr && strcmp(name, "STATUS_FINAL") == 0) return GolfRoundState::FINAL;
  if (name != nullptr && strcmp(name, "STATUS_PLAY_COMPLETE") == 0) return GolfRoundState::PLAY_COMPLETE;
  const char *state = status["type"]["state"].as<const char *>();
  if (state == nullptr) return GolfRoundState::UNKNOWN;
  if (strcmp(state, "pre") == 0) return GolfRoundState::SCHEDULED;
  if (strcmp(state, "in") == 0) return GolfRoundState::IN_PROGRESS;
  // ESPN sends a suspended round (darkness, weather) as "post" with
  // completed false (the recorded 2026-11-21 RSM scoreboard): play resumes,
  // so the round isn't over and a cut sent then is still projected.
  if (name != nullptr && strcmp(name, "STATUS_SUSPENDED") == 0) return GolfRoundState::IN_PROGRESS;
  if (strcmp(state, "post") == 0)
    return status["type"]["completed"] == false ? GolfRoundState::IN_PROGRESS : GolfRoundState::PLAY_COMPLETE;
  return GolfRoundState::UNKNOWN;
}

}  // namespace detail

// Fills `out` from events[0] of a leaderboard document. Keeps the first two
// courses in ESPN's order; a host course listed later takes the second
// place. A missing courses block leaves n_courses at 0. A cut count counts
// as made only once the competition is past the cut round (or has finished
// it); without a competition status it stays projected.
inline void parse_golf_tournament(JsonObjectConst event, GolfTournament &out) {
  out = GolfTournament{};
  for (JsonObjectConst c : event["courses"].as<JsonArrayConst>()) {
    bool host = c["host"] | false;
    if (out.n_courses < kMaxCourses) {
      detail::parse_course(c, out.courses[out.n_courses++]);
    } else if (host && !out.courses[0].host && !out.courses[kMaxCourses - 1].host) {
      detail::parse_course(c, out.courses[kMaxCourses - 1]);
    }
  }
  JsonObjectConst t = event["tournament"];
  int round = t["cutRound"] | 0;
  int count = t["cutCount"] | 0;
  int score = t["cutScore"] | 0;
  out.cut.round = (round > 0 && round <= 4) ? static_cast<uint8_t>(round) : 0;
  bool score_ok = score >= -60 && score <= 60;
  out.cut.count = (count > 0 && count <= 999 && score_ok) ? static_cast<uint16_t>(count) : 0;
  out.cut.score = (out.cut.count > 0) ? static_cast<int8_t>(score) : 0;
  JsonObjectConst st = event["competitions"][0]["status"];
  int period = st["period"] | 0;
  out.round = (period >= 0 && period <= 5) ? static_cast<uint8_t>(period) : 0;
  out.round_state = detail::round_state_of(st);
  bool past_cut = out.round > out.cut.round || (out.round == out.cut.round && out.round_over());
  out.cut.projected = out.cut.count > 0 && !past_cut;
}

// The filter a leaderboard document is read through: only the courses, the
// cut and the competition's status, so the golfers (about 275 KB for a
// 147-golfer field) cost nothing.
inline void fill_golf_tournament_filter(JsonDocument &filter) {
  JsonObject fe = filter["events"][0].to<JsonObject>();
  JsonObject fc = fe["courses"][0].to<JsonObject>();
  fc["id"] = true;
  fc["name"] = true;
  fc["shotsToPar"] = true;
  fc["totalYards"] = true;
  fc["host"] = true;
  JsonObject fh = fc["holes"][0].to<JsonObject>();
  fh["number"] = true;
  fh["shotsToPar"] = true;
  fh["totalYards"] = true;
  fe["tournament"]["cutRound"] = true;
  fe["tournament"]["cutScore"] = true;
  fe["tournament"]["cutCount"] = true;
  JsonObject fcomp = fe["competitions"][0].to<JsonObject>();
  JsonObject fst = fcomp["status"].to<JsonObject>();
  fst["period"] = true;
  fst["type"]["name"] = true;
  fst["type"]["state"] = true;
  fst["type"]["completed"] = true;
}

// The whole leaderboard document from `in`: a buffer and its length, or a
// stream (anything ArduinoJson reads, with read() and readBytes()). False
// when the document doesn't parse or has no event.
template<typename... In> inline bool parse_golf_tournament_from(GolfTournament &out, In &&...in) {
  out = GolfTournament{};
  JsonDocument filter(espn::detail::json_allocator());
  fill_golf_tournament_filter(filter);
  JsonDocument doc(espn::detail::json_allocator());
  DeserializationError err = deserializeJson(doc, in..., DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(20));
  if (err) return false;
  JsonObjectConst event = doc["events"][0];
  if (event.isNull()) return false;
  parse_golf_tournament(event, out);
  return true;
}

inline bool parse_golf_tournament(const char *json, size_t len, GolfTournament &out) {
  if (json == nullptr) {
    out = GolfTournament{};
    return false;
  }
  return parse_golf_tournament_from(out, json, len);
}

// The ESPN id of the week's host course (`host: true`), else of the first
// course listed; 0 with none, or an id that isn't a number.
inline uint32_t host_course_id(const GolfTournament &t) {
  const GolfCourse *c = nullptr;
  for (int i = 0; i < t.n_courses && c == nullptr; i++)
    if (t.courses[i].host) c = &t.courses[i];
  if (c == nullptr && t.n_courses > 0) c = &t.courses[0];
  if (c == nullptr) return 0;
  char *end = nullptr;
  const unsigned long long id = strtoull(c->id.data(), &end, 10);
  return (end == c->id.data() || *end != '\0' || id > 0xFFFFFFFFull) ? 0 : (uint32_t) id;
}

}  // namespace golf
}  // namespace espn
