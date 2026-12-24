// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// Reads a football game's scores out of its summary for What did I miss
// (catchup.h). The document is 400 KB to 1.2 MB; the filter keeps the
// scoringPlays list and the game's id, a few KB in PSRAM. Host tested
// (tests/test_catchup.cpp).
#include "catchup.h"
#include "espn_parse_impl.h"

namespace espn {

bool parse_catchup_from(ByteSource &in, const char *event, bool home, CatchUp &out) {
  JsonDocument filter(detail::json_allocator());
  filter["header"]["id"] = true;
  JsonObject play = filter["scoringPlays"].add<JsonObject>();
  play["period"]["number"] = true;
  play["clock"]["displayValue"] = true;
  play["awayScore"] = true;
  play["homeScore"] = true;
  play["text"] = true;
  JsonDocument doc(detail::json_allocator());
  if (deserializeJson(doc, in, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(40)))
    return false;
  if (strcmp(doc["header"]["id"] | "", event) != 0)
    return false;
  out.n = 0;
  int us = 0, them = 0;
  for (JsonObjectConst p : doc["scoringPlays"].as<JsonArrayConst>()) {
    const int a = p["awayScore"] | -1, h = p["homeScore"] | -1;
    const int now_us = home ? h : a, now_them = home ? a : h;
    if (a < 0 || h < 0 || a > 255 || h > 255)
      continue;
    // Down: a score was taken back. Those above it go, and the list carries on
    // from the last one left.
    if (now_us < us || now_them < them) {
      while (out.n > 0 && (out.score[out.n - 1].us > now_us || out.score[out.n - 1].them > now_them))
        out.n--;
      if (out.n == 0)
        out.from_us = out.from_them = 0;
      us = out.n > 0 ? out.score[out.n - 1].us : 0;
      them = out.n > 0 ? out.score[out.n - 1].them : 0;
    }
    const int up_us = now_us - us, up_them = now_them - them;
    if ((up_us > 0) == (up_them > 0)) {
      // Nothing new, or a score between is missing: go on from here
      us = now_us;
      them = now_them;
      continue;
    }
    MissedScore s;
    const int period = p["period"]["number"] | 0;
    s.period = (uint8_t) (period < 1 ? 1 : period > 13 ? 13 : period);
    int min = 0, sec = 0;
    if (sscanf(p["clock"]["displayValue"] | "", "%2d:%2d", &min, &sec) == 2 && min >= 0 && min <= 15 && sec >= 0 &&
        sec < 60)
      s.left = (int16_t) (min * 60 + sec);
    s.ours = up_us > 0;
    s.us = (int16_t) (us = now_us);
    s.them = (int16_t) (them = now_them);
    const int up = s.ours ? up_us : up_them;
    s.points = (int8_t) (up > 99 ? 99 : up);
    catch_text(s.text, ascii_fold(p["text"] | "").c_str(), s.points);
    out.add(s);
  }
  return true;
}

}  // namespace espn
