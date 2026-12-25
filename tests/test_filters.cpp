// Host test for the lists of fields each ESPN, weather and flight read keeps
// (the fill_*_filter functions).
//
// A field missing from its list reads as absent on the panel and nothing says
// so; a field too many costs memory on every read. So each list is compared
// with fixtures/filters.json, which was written by the code as it was when
// each field had a line of its own (dev c556615b). A read that starts keeping
// another field adds it to that file by hand.
//
// Build with `make` in tests/. `./build/test_filters --print` prints every
// list as it is now, in the file's shape.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "espn_parse.h"
#include "flights.h"
#include "flights_iss.h"
#include "game_leaders.h"
#include "golf_course.h"
#include "golf_scores.h"
#include "weather.h"
#include "weather_station.h"

using espn::Sport;

static int failures = 0;
static int checks = 0;

#define CHECK_MSG(cond, ...)                                                   \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: ", __FILE__, __LINE__);                              \
      printf(__VA_ARGS__);                                                     \
      printf("\n");                                                            \
    }                                                                          \
  } while (0)

// One game's list as parse_event() builds it: the shared fields, then the
// sport's own on top.
static JsonObject game(JsonDocument &f, bool leaders) {
  JsonObject ev = f.to<JsonObject>();
  espn::detail::fill_event_filter(ev);
  if (leaders)
    espn::detail::fill_leaders_filter(ev);
  return ev;
}

static const std::vector<std::pair<const char *, std::function<void(JsonDocument &)>>> kFilters = {
    {"event", [](JsonDocument &f) { game(f, false); }},
    {"event football",
     [](JsonDocument &f) { espn::detail::fill_venue_place_filter(game(f, true)); }},
    {"event baseball",
     [](JsonDocument &f) {
       JsonObject ev = game(f, true);
       espn::detail::fill_baseball_filter(ev);
       espn::detail::fill_venue_place_filter(ev);
     }},
    {"event soccer",
     [](JsonDocument &f) {
       JsonObject ev = game(f, false);
       espn::detail::fill_soccer_filter(ev);
       espn::detail::fill_venue_place_filter(ev);
     }},
    {"event basketball", [](JsonDocument &f) { espn::detail::fill_basketball_filter(game(f, true)); }},
    {"event hockey", [](JsonDocument &f) { espn::detail::fill_hockey_filter(game(f, true)); }},
    {"scoreboard", [](JsonDocument &f) { espn::detail::fill_scoreboard_filter(f); }},
    {"upcoming", [](JsonDocument &f) { espn::detail::fill_upcoming_filter(f); }},
    {"scan", [](JsonDocument &f) { espn::detail::fill_scan_filter(f); }},
    {"scan finals", [](JsonDocument &f) { espn::detail::fill_scan_filter(f, true); }},
    {"scan pending", [](JsonDocument &f) { espn::detail::fill_scan_filter(f, false, true); }},
    {"scan tourney", [](JsonDocument &f) { espn::detail::fill_scan_filter(f, false, false, true); }},
    {"scan all", [](JsonDocument &f) { espn::detail::fill_scan_filter(f, true, true, true); }},
    {"team", [](JsonDocument &f) { espn::detail::fill_team_filter(f); }},
    {"team game", [](JsonDocument &f) { espn::detail::fill_team_game_filter(f); }},
    {"season", [](JsonDocument &f) { espn::detail::fill_season_filter(f); }},
    {"summary football",
     [](JsonDocument &f) { espn::detail::fill_summary_filter(f.to<JsonObject>(), Sport::FOOTBALL); }},
    {"summary baseball",
     [](JsonDocument &f) { espn::detail::fill_summary_filter(f.to<JsonObject>(), Sport::BASEBALL); }},
    {"golf", [](JsonDocument &f) { espn::detail::fill_golf_filter(f); }},
    {"golfer",
     [](JsonDocument &f) {
       espn::detail::fill_golf_competitor_filter(f.to<JsonObject>());
       espn::golf::fill_golf_competitor_filter(f.as<JsonObject>());
     }},
    {"golfer strokes", [](JsonDocument &f) { espn::golf::fill_golf_competitor_filter(f.to<JsonObject>()); }},
    {"golf tournament", [](JsonDocument &f) { espn::golf::fill_golf_tournament_filter(f); }},
    {"plane", [](JsonDocument &f) { espn::detail::fill_plane_filter(f.to<JsonObject>()); }},
    {"route", [](JsonDocument &f) { espn::detail::fill_route_filter(f); }},
    {"iss", [](JsonDocument &f) { espn::detail::fill_iss_filter(f); }},
    {"geocode", [](JsonDocument &f) { espn::detail::fill_geocode_filter(f); }},
    {"where", [](JsonDocument &f) { espn::detail::fill_where_filter(f); }},
    {"forecast", [](JsonDocument &f) { espn::detail::fill_forecast_filter(f); }},
    {"stations", [](JsonDocument &f) { espn::detail::fill_stations_filter(f.to<JsonObject>()); }},
};

static std::string text(JsonVariantConst v) {
  std::string s;
  serializeJson(v, s);
  return s;
}

int main(int argc, char **argv) {
  const bool print = argc > 1 && strcmp(argv[1], "--print") == 0;
  if (print) {
    for (size_t i = 0; i < kFilters.size(); i++) {
      JsonDocument f;
      kFilters[i].second(f);
      printf("%s\"%s\": %s%s\n", i == 0 ? "{\n" : "", kFilters[i].first, text(f).c_str(),
             i + 1 < kFilters.size() ? "," : "\n}");
    }
    return 0;
  }

  std::ifstream in("fixtures/filters.json");
  std::stringstream ss;
  ss << in.rdbuf();
  JsonDocument want;
  DeserializationError err = deserializeJson(want, ss.str(), DeserializationOption::NestingLimit(40));
  CHECK_MSG(!err, "fixtures/filters.json: %s", err.c_str());
#if LEAGUE_GLEAGUE()
  // Read only while the G League is on, so not in the file: which of ESPN's leagues a game is in,
  // and which part of the season a day's games are.
  want["event basketball"]["uid"] = true;
  for (const char *scan : {"scan", "scan finals", "scan pending"})
    want[scan]["events"][0]["season"]["type"] = true;
#endif
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
  // College baseball and softball, in no build an owner installs: which of
  // the two a game is, and the school's name for one sent with no letters.
  want["event baseball"]["uid"] = true;
  want["event baseball"]["competitions"][0]["competitors"][0]["team"]["location"] = true;
  want["team"]["team"]["nextEvent"][0]["competitions"][0]["competitors"][0]["team"]["location"] = true;
#endif

#if SOCCER_TWO_LEGS()
  // Read only while a league with two-leg ties is on, so not in the file.
  JsonObject soccer = want["event soccer"], season = want["season"]["events"][0]["competitions"][0];
  soccer["competitions"][0]["leg"]["value"] = true;
  soccer["competitions"][0]["competitors"][0]["aggregateScore"] = true;
#if LEAGUE_LIGAMX()
  soccer["uid"] = true;
#endif
  season["leg"]["value"] = true;
  season["competitors"][0]["score"]["aggregateScore"] = true;
  season["competitors"][0]["score"]["shootoutScore"] = true;
#endif

  std::set<std::string> seen;
  for (const auto &f : kFilters) {
    JsonDocument got;
    f.second(got);
    seen.insert(f.first);
#if LEAGUE_PWHL()
    // With the PWHL on, a scan also keeps what tells its level finals (pwhl_level_final).
    if (strncmp(f.first, "scan", 4) == 0) {
      want[f.first]["events"][0]["uid"] = true;
      want[f.first]["events"][0]["status"]["type"]["completed"] = true;
    }
#endif
    JsonVariantConst w = want[f.first];
    CHECK_MSG(w.is<JsonObjectConst>(), "\"%s\" isn't in fixtures/filters.json", f.first);
    // Compared as JSON: the same fields, in any order.
    CHECK_MSG(got.as<JsonVariantConst>() == w, "\"%s\" keeps\n  %s\nnot\n  %s", f.first, text(got).c_str(),
              text(w).c_str());
    CHECK_MSG(!got.overflowed(), "\"%s\" ran out of memory", f.first);
  }
  for (JsonPairConst p : want.as<JsonObjectConst>())
    CHECK_MSG(seen.count(p.key().c_str()) == 1, "nothing builds \"%s\"", p.key().c_str());

  printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
