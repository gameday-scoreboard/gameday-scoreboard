// Builds the fuzz seeds from tests/fixtures: each ESPN fixture cut down to
// the fields one parser's filter keeps, with at most a few events, so a
// mutation lands on something a parser reads instead of one of the hundreds
// of fields it skips. The set requests come from set_cases.json. The feeds
// (fuzz_feeds) get the F1, weather, flights and UFC fixtures with their long
// lists cut short, and a few documents from the recorded F1 race.
//   fuzz_seeds <fixtures folder> <espn seed folder> <set seed folder> <feeds seed folder>
#include <ArduinoJson.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <string>

#include "espn_parse.h"
#include "game_leaders.h"
#include "miniz.h"

using namespace espn;
namespace fs = std::filesystem;

static std::string slurp(const fs::path &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static const size_t kMaxEvents = 4;
static const size_t kMaxCompetitors = 12;

// Drops all but the first `keep` of an array, if v is one.
static void cut(JsonVariant v, size_t keep) {
  JsonArray a = v.as<JsonArray>();
  while (!a.isNull() && a.size() > keep)
    a.remove(keep);
}

// A feed's document with its long lists cut: the planes (adsb.lol's "ac",
// a receiver's "aircraft"), the F1 weekend's drivers in each session, the
// NASCAR and IndyCar points (14 rows, one more than the reader keeps), the
// season calendar (its last few Grands Prix, which hold the one after the
// recorded weekend), a running order's cars and the National Weather Service's
// periods (eight are four days, all its days reader needs).
static std::string feed_seed(const std::string &json) {
  JsonDocument doc;
  if (deserializeJson(doc, json, DeserializationOption::NestingLimit(40)))
    return "";
  cut(doc.as<JsonVariant>(), 6);  // the weather stations' reports
  cut(doc["ac"], 8);
  cut(doc["aircraft"], 8);
  cut(doc["competitors"], 12);
  cut(doc["events"], 2);
  cut(doc["children"][0]["standings"]["entries"], 14);
  cut(doc["properties"]["periods"], 8);
  for (JsonObject ev : doc["events"].as<JsonArray>()) {
    JsonArray comps = ev["competitions"];
    for (JsonObject c : comps)
      cut(c["competitors"], 6);
  }
  for (JsonObject league : doc["leagues"].as<JsonArray>()) {
    JsonArray cal = league["calendar"];
    while (!cal.isNull() && cal.size() > 4)
      cal.remove(0);
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

// A UFC scoreboard with its card cut to three bouts, so it fits the feeds'
// 8 KB inputs: the bouts already final come off the front first, so the
// bout on (live, walking out, between rounds) and those after it stay.
static std::string ufc_seed(const std::string &json) {
  JsonDocument doc;
  if (deserializeJson(doc, json, DeserializationOption::NestingLimit(40)))
    return "";
  for (JsonObject ev : doc["events"].as<JsonArray>()) {
    JsonArray bouts = ev["competitions"];
    while (!bouts.isNull() && bouts.size() > 3 &&
           strcmp(bouts[0]["status"]["type"]["name"] | "", "STATUS_FINAL") == 0)
      bouts.remove(0);
    cut(bouts, 3);
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

static size_t feed_seeds(const fs::path &fixtures, const fs::path &out) {
  fs::create_directories(out);
  std::set<std::string> seen;
  size_t n = 0;
  auto keep = [&](const std::string &name, const std::string &json) {
    std::string seed = feed_seed(json);
    if (seed.empty() || !seen.insert(seed).second)
      return;
    std::ofstream(out / (name + ".json"), std::ios::binary) << seed;
    n++;
  };
  for (const fs::path &dir : {fixtures, fixtures / "f1", fixtures / "nascar", fixtures / "indycar"})
    for (const auto &e : fs::directory_iterator(dir)) {
      const std::string name = e.path().filename().string();
      const bool feed = dir != fixtures || name.rfind("wx_", 0) == 0 || name.rfind("nws_", 0) == 0 || name.rfind("flights_", 0) == 0 ||
                        name.rfind("pirate_", 0) == 0 || name.rfind("tomorrow_", 0) == 0;
      if (feed && e.path().extension() == ".json")
        keep((dir == fixtures ? "" : dir.filename().string() + "_") + e.path().stem().string(), slurp(e.path()));
    }
  // The UFC cards recorded on fight night and before UFC 335, and the bouts'
  // details documents as ESPN sent them
  for (const auto &e : fs::directory_iterator(fixtures / "ufc")) {
    if (e.path().extension() != ".json")
      continue;
    const std::string seed = ufc_seed(slurp(e.path()));
    if (seed.empty() || !seen.insert(seed).second)
      continue;
    std::ofstream(out / ("ufc_" + e.path().stem().string() + ".json"), std::ios::binary) << seed;
    n++;
  }
  // The recorded race, one document a line: every kind's first, then one
  // every few hundred lines, so the seeds hold the order and the statistics
  // from the start, the middle and the end.
  const std::string z = slurp(fixtures / "f1" / "qatar_race_tape.jsonl.z");
  size_t len = 0;
  void *raw = tinfl_decompress_mem_to_heap(z.data(), z.size(), &len, TINFL_FLAG_PARSE_ZLIB_HEADER);
  if (raw == nullptr) {
    fprintf(stderr, "qatar_race_tape.jsonl.z does not inflate\n");
    return n;
  }
  std::istringstream lines(std::string((const char *) raw, len));
  mz_free(raw);
  std::set<std::string> kinds;
  std::string line;
  for (size_t i = 0; std::getline(lines, line); i++) {
    JsonDocument row;
    if (deserializeJson(row, line))
      continue;
    const std::string kind = row["k"] | "";
    if (!kinds.insert(kind).second && i % 400 != 0)
      continue;
    std::string doc;
    serializeJson(row["d"], doc);
    keep("f1_tape_" + std::to_string(i) + "_" + kind, doc);
  }
  return n;
}

int main(int argc, char **argv) {
  if (argc != 5) {
    fprintf(stderr, "usage: fuzz_seeds <fixtures> <espn out> <set out> <feeds out>\n");
    return 2;
  }
  fs::path fixtures = argv[1], espn_out = argv[2], set_out = argv[3], feeds_out = argv[4];
  fs::create_directories(espn_out);
  fs::create_directories(set_out);

  std::vector<std::function<void(JsonDocument &)>> filters = {
      [](JsonDocument &f) {
        JsonObject ev = f.to<JsonObject>();
        espn::detail::fill_event_filter(ev);
        espn::detail::fill_baseball_filter(ev);
        espn::detail::fill_soccer_filter(ev);
        espn::detail::fill_basketball_filter(ev);
        espn::detail::fill_hockey_filter(ev);
      },
      [](JsonDocument &f) { espn::detail::fill_scoreboard_filter(f); },
      [](JsonDocument &f) { espn::detail::fill_scan_filter(f, true, true); },
      [](JsonDocument &f) { espn::detail::fill_team_filter(f); },
      [](JsonDocument &f) { espn::detail::fill_upcoming_filter(f); },
      [](JsonDocument &f) { espn::detail::fill_season_filter(f); },
      // parse_rankings' and parse_news' filters, which they build inline.
      [](JsonDocument &f) {
        f["date"] = true;
        f["occurrence"]["displayValue"] = true;
        f["occurrence"]["last"] = true;
        JsonObject rank = f["ranks"][0].to<JsonObject>();
        rank["current"] = true;
        rank["previous"] = true;
        rank["record"]["summary"] = true;
        rank["team"]["$ref"] = true;
      },
      [](JsonDocument &f) { f["articles"][0]["headline"] = true; },
      [](JsonDocument &f) { espn::detail::fill_golf_filter(f); },
      // The game summary, with the header's teams so the fuzzer finds the
      // event and team ids parse_summary checks.
      [](JsonDocument &f) {
        JsonObject o = f.to<JsonObject>();
        espn::detail::fill_summary_filter(o, Sport::FOOTBALL);
        espn::detail::fill_summary_filter(o, Sport::BASEBALL);
        o["header"]["competitions"][0]["competitors"][0]["team"]["id"] = true;
        JsonObject play = o["scoringPlays"][0].to<JsonObject>();
        play["period"]["number"] = true;
        play["clock"]["displayValue"] = true;
        play["awayScore"] = true;
        play["homeScore"] = true;
        play["text"] = true;
      },
  };
  std::set<std::string> seen;
  size_t espn_seeds = 0;
  for (const auto &e : fs::directory_iterator(fixtures)) {
    if (e.path().extension() != ".json" || e.path().filename() == "set_cases.json")
      continue;
    std::string json = slurp(e.path());
    for (size_t i = 0; i < filters.size(); i++) {
      JsonDocument filter, doc;
      filters[i](filter);
      if (deserializeJson(doc, json, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(40)))
        continue;
      JsonArray events = doc["events"];
      while (events.size() > kMaxEvents)
        events.remove(kMaxEvents);
      // A golf leaderboard's field is a hundred golfers or more.
      for (JsonObject ev : events) {
        JsonArray field = ev["competitions"][0]["competitors"];
        while (field.size() > kMaxCompetitors)
          field.remove(kMaxCompetitors);
      }
      std::string out;
      serializeJson(doc, out);
      if (out.size() < 32 || !seen.insert(out).second)
        continue;
      std::ofstream(espn_out / (e.path().stem().string() + "_" + std::to_string(i) + ".json"), std::ios::binary)
          << out;
      espn_seeds++;
    }
  }

  JsonDocument cases;
  if (deserializeJson(cases, slurp(fixtures / "set_cases.json"))) {
    fprintf(stderr, "set_cases.json does not parse\n");
    return 1;
  }
  size_t set_seeds = 0;
  for (JsonObjectConst c : cases["cases"].as<JsonArrayConst>()) {
    std::string body;
    for (JsonArrayConst kv : c["set"].as<JsonArrayConst>())
      body += (body.empty() ? "" : "&") + std::string(kv[0] | "") + "=" + std::string(kv[1] | "");
    std::ofstream(set_out / ("case_" + std::to_string(set_seeds++) + ".txt"), std::ios::binary) << body;
  }
  const size_t feeds = feed_seeds(fixtures, feeds_out);
  printf("%zu ESPN seeds, %zu set seeds, %zu feed seeds\n", espn_seeds, set_seeds, feeds);
  return 0;
}
