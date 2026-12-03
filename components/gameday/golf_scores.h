// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// One golfer's rounds and hole scores from an ESPN golf scoreboard document
// (site.api.espn.com/apis/site/v2/sports/golf/<tour>/scoreboard). Header
// only, host tested in tests/test_golf_scores.cpp.
//
// What ESPN sends for a competitor:
//   athlete.flag.href   ".../countries/500/eng.png"; the last path part,
//                        without ".png", is the country code
//   linescores[]         one per round, keyed by `period` (1 to 4). A
//                        playoff or other entry (period 5, 402) is skipped.
//     displayValue       the round to par: "-4", "+2", "E" for even, "-"
//                        or missing for a round not played
//     linescores[]       one per hole played, in play order. `period` is the
//                        hole number, so a round started on the 10th tee
//                        lists 10 to 18 first; `value` is the strokes.
// LPGA and DP World documents can send `linescores: []`, or rounds with no
// holes; those come back as rounds with no strokes.
#pragma once

#include <ArduinoJson.h>

#include <array>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "espn_parse.h"

namespace espn {
namespace golf {

constexpr int kRounds = 4;
constexpr int kHoles = 18;
// round_to_par for a round not played.
constexpr int8_t kNotPlayed = INT8_MIN;

// Fixed size, no heap: a panel can keep a field of these in PSRAM.
struct GolfCompetitor {
  std::array<char, 12> id{};       // ESPN athlete id, "4585549"
  std::array<char, 4> country{};   // "eng", empty when ESPN sends no flag
  std::array<int8_t, kRounds> round_to_par{kNotPlayed, kNotPlayed, kNotPlayed, kNotPlayed};
  // strokes[r][h]: round r + 1, hole h + 1. 0 = not played.
  std::array<std::array<uint8_t, kHoles>, kRounds> strokes{};
  uint8_t current_round = 0;  // 1 to 4, the latest round with a hole played; 0 = none
  uint8_t thru = 0;           // holes played in current_round, 0 to 18
};

namespace detail {

// "-4" to -4, "+2" to 2, "E" to 0. "-", empty or missing is kNotPlayed, as
// is anything outside what a round can be.
inline int8_t to_par_value(const char *s) {
  if (s == nullptr || s[0] == '\0') return kNotPlayed;
  if (s[0] == 'E' && s[1] == '\0') return 0;
  if (s[0] == '-' && s[1] == '\0') return kNotPlayed;
  char *end = nullptr;
  long v = strtol(s, &end, 10);
  if (end == s || *end != '\0' || v < -60 || v > 99) return kNotPlayed;
  return static_cast<int8_t>(v);
}

// "https://a.espncdn.com/i/teamlogos/countries/500/eng.png" to "eng".
inline void country_from_flag(const char *href, std::array<char, 4> &out) {
  out.fill('\0');
  if (href == nullptr) return;
  const char *slash = strrchr(href, '/');
  const char *name = slash ? slash + 1 : href;
  const char *dot = strchr(name, '.');
  size_t len = dot ? static_cast<size_t>(dot - name) : strlen(name);
  if (len == 0 || len >= out.size()) return;
  memcpy(out.data(), name, len);
}

}  // namespace detail

// Fills `out` from one entry of competitions[0].competitors. False when the
// entry has no id.
inline bool parse_golf_competitor(JsonObjectConst c, GolfCompetitor &out) {
  out = GolfCompetitor{};
  const char *id = c["id"].as<const char *>();
  if (id == nullptr || id[0] == '\0') return false;
  strncpy(out.id.data(), id, out.id.size() - 1);
  detail::country_from_flag(c["athlete"]["flag"]["href"].as<const char *>(), out.country);

  for (JsonObjectConst round : c["linescores"].as<JsonArrayConst>()) {
    int r = round["period"] | 0;
    if (r < 1 || r > kRounds) continue;
    out.round_to_par[r - 1] = detail::to_par_value(round["displayValue"].as<const char *>());
    uint8_t played = 0;
    for (JsonObjectConst hole : round["linescores"].as<JsonArrayConst>()) {
      int h = hole["period"] | 0;
      JsonVariantConst value = hole["value"];
      if (h < 1 || h > kHoles || !value.is<float>()) continue;
      int strokes = static_cast<int>(value.as<float>() + 0.5f);
      if (strokes < 1 || strokes > 20) continue;
      if (out.strokes[r - 1][h - 1] == 0) played++;
      out.strokes[r - 1][h - 1] = static_cast<uint8_t>(strokes);
    }
    if (played > 0 && r >= out.current_round) {
      out.current_round = static_cast<uint8_t>(r);
      out.thru = played;
    }
  }
  return true;
}

// Finds athlete `athlete_id` in a whole scoreboard document and fills `out`.
// The filter keeps only the fields read above, so a full field (150 golfers,
// about 800 KB) costs the document only those.
inline bool parse_golf_competitor(const char *json, size_t len, const char *athlete_id,
                                  GolfCompetitor &out) {
  out = GolfCompetitor{};
  if (json == nullptr || athlete_id == nullptr) return false;
  JsonDocument filter(espn::detail::json_allocator());
  JsonObject f = filter["events"][0]["competitions"][0]["competitors"][0].to<JsonObject>();
  f["id"] = true;
  f["athlete"]["flag"]["href"] = true;
  JsonObject fr = f["linescores"][0].to<JsonObject>();
  fr["period"] = true;
  fr["displayValue"] = true;
  fr["linescores"][0]["period"] = true;
  fr["linescores"][0]["value"] = true;

  JsonDocument doc(espn::detail::json_allocator());
  DeserializationError err = deserializeJson(doc, json, len, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(20));
  if (err) return false;
  for (JsonObjectConst ev : doc["events"].as<JsonArrayConst>()) {
    for (JsonObjectConst comp : ev["competitions"].as<JsonArrayConst>()) {
      for (JsonObjectConst c : comp["competitors"].as<JsonArrayConst>()) {
        const char *id = c["id"].as<const char *>();
        if (id != nullptr && strcmp(id, athlete_id) == 0) return parse_golf_competitor(c, out);
      }
    }
  }
  return false;
}

}  // namespace golf
}  // namespace espn
