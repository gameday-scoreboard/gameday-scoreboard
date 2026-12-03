// Test helper for golf_scores.h: finds one golfer in a scoreboard document
// the way the panel's read hands golfers over, one at a time through
// fill_golf_competitor_filter(). Host tests only: the fixtures are a few KB,
// and the panel never parses a whole scoreboard document.
#pragma once

#include <ArduinoJson.h>

#include <cstring>
#include <string>

#include "golf_scores.h"

namespace golf_test {

// The golfer with ESPN athlete id `id`, from every event and competition in
// `json`. False when the document doesn't parse, has no such golfer, or the
// golfer has no id.
inline bool find_golfer(const char *json, size_t len, const char *id, espn::golf::GolfCompetitor &out) {
  out = espn::golf::GolfCompetitor{};
  if (json == nullptr || id == nullptr) return false;
  JsonDocument whole;
  if (deserializeJson(whole, json, len, DeserializationOption::NestingLimit(20))) return false;
  JsonDocument filter;
  espn::golf::fill_golf_competitor_filter(filter.to<JsonObject>());
  for (JsonObjectConst ev : whole["events"].as<JsonArrayConst>()) {
    for (JsonObjectConst comp : ev["competitions"].as<JsonArrayConst>()) {
      for (JsonObjectConst c : comp["competitors"].as<JsonArrayConst>()) {
        const char *cid = c["id"].as<const char *>();
        if (cid == nullptr || strcmp(cid, id) != 0) continue;
        // As the panel gets it: this golfer's text alone, through the filter.
        std::string one;
        serializeJson(c, one);
        JsonDocument golfer;
        if (deserializeJson(golfer, one, DeserializationOption::Filter(filter))) return false;
        return espn::golf::parse_golf_competitor(golfer.as<JsonObjectConst>(), out);
      }
    }
  }
  return false;
}

}  // namespace golf_test
