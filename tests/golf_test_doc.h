// Test helper for golf_scores.h: hands the golfers of a scoreboard document
// over one at a time through fill_golf_competitor_filter(), the way the
// panel's read does. Host tests only: the fixtures are a few KB, and the
// panel never parses a whole scoreboard document.
#pragma once

#include <ArduinoJson.h>

#include <cstring>
#include <string>

#include "golf_scores.h"

namespace golf_test {

// Calls fn(const GolfCompetitor &) for each golfer with an id, in order,
// until fn returns false: in every event of `json`, or only in events[event]
// when `event` is 0 or more (a GolfField takes one event). False when the
// document doesn't parse.
template<typename F> bool each_golfer(const char *json, size_t len, F fn, int event = -1) {
  if (json == nullptr) return false;
  JsonDocument whole;
  if (deserializeJson(whole, json, len, DeserializationOption::NestingLimit(20))) return false;
  JsonDocument filter;
  espn::golf::fill_golf_competitor_filter(filter.to<JsonObject>());
  int index = -1;
  for (JsonObjectConst ev : whole["events"].as<JsonArrayConst>()) {
    index++;
    if (event >= 0 && index != event) continue;
    for (JsonObjectConst comp : ev["competitions"].as<JsonArrayConst>()) {
      for (JsonObjectConst c : comp["competitors"].as<JsonArrayConst>()) {
        // As the panel gets it: this golfer's text alone, through the filter.
        std::string one;
        serializeJson(c, one);
        JsonDocument golfer;
        if (deserializeJson(golfer, one, DeserializationOption::Filter(filter))) return false;
        espn::golf::GolfCompetitor g;
        if (espn::golf::parse_golf_competitor(golfer.as<JsonObjectConst>(), g) && !fn(g)) return true;
      }
    }
  }
  return true;
}

// The golfer with ESPN athlete id `id`. False when the document doesn't
// parse or has no such golfer.
inline bool find_golfer(const char *json, size_t len, const char *id, espn::golf::GolfCompetitor &out) {
  out = espn::golf::GolfCompetitor{};
  if (id == nullptr) return false;
  bool found = false;
  each_golfer(json, len, [&](const espn::golf::GolfCompetitor &g) {
    if (strcmp(g.id.data(), id) != 0) return true;
    out = g;
    found = true;
    return false;
  });
  return found;
}

}  // namespace golf_test
