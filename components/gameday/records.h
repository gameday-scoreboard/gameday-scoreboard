// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The teams' records under the logos on a wide board, and the owner's
// "Team records during games" setting. During play the clock has the row
// the records share, and a three-part hockey record ran into "12:30 3rd";
// so by default the records show before and after the game and at its
// breaks, when the clock isn't running, and step aside while it runs.
//
// Pure, no ESPHome includes, so the host tests drive it with snapshots.

#include <cstdint>
#include <string>

#include "espn_parse.h"
#include "ha_events.h"

namespace espn {

// Stored in two bits of the saved live-screen byte, so a panel from before
// the setting (zero there) gets the default, At breaks.
enum class RecordsLive : uint8_t { BREAKS = 0, ALWAYS = 1, NEVER = 2 };
constexpr uint8_t kRecordsLiveCount = 3;

// The set key's words: "breaks", "always", "never".
inline const char *records_live_word(RecordsLive r) {
  switch (r) {
    case RecordsLive::ALWAYS:
      return "always";
    case RecordsLive::NEVER:
      return "never";
    default:
      return "breaks";
  }
}

// "never" -> 2; -1 for a word this firmware doesn't have.
inline int records_live_parse(const std::string &v) {
  for (uint8_t r = 0; r < kRecordsLiveCount; r++)
    if (v == records_live_word((RecordsLive) r))
      return r;
  return -1;
}

// A stored value past the last choice (newer firmware's) reads as the default.
inline RecordsLive records_live_from_stored(uint8_t v) {
  return v < kRecordsLiveCount ? (RecordsLive) v : RecordsLive::BREAKS;
}

// The live game is stopped between periods: halftime, an intermission, the
// end of a quarter or period, and in baseball the middle or end of an inning.
// ha_at_break is the same list for Home Assistant, which counts only the end
// of an inning as a period over.
inline bool records_break(const GameSnapshot &g) {
  if (g.state != GameState::IN)
    return false;
  if (g.sport == Sport::BASEBALL)
    return g.mlb.half == Half::MID || g.mlb.half == Half::END;
  return ha_at_break(g);
}

// Whether the board shows the records under the logos for this read. Before
// the start, after the final and with no game they always show (a single
// panel has no room for them at all; the page decides that).
inline bool records_on_board(const GameSnapshot &g, RecordsLive setting) {
  if (!g.valid || g.state != GameState::IN)
    return true;
  switch (setting) {
    case RecordsLive::ALWAYS:
      return true;
    case RecordsLive::NEVER:
      return false;
    default:
      return records_break(g);
  }
}

// The clock row of a wide board (gameday-live.yaml): the card is 128 px, the
// clock's letters are 6 px and centered, a record's are 5 px. A record is
// centered in the 36 px at its edge, or starts at the edge past 7 letters.
constexpr int kRecordBox = 36;
constexpr int record_box(size_t chars) { return chars * 5 > (size_t) kRecordBox ? 40 : kRecordBox; }
constexpr bool record_clears_clock(size_t record, size_t clock) {
  const int box = record_box(record), text = (int) record * 5;
  return record <= 8 && clock <= 21 && (box + text + 1) / 2 < (128 - (int) clock * 6) / 2;
}

// Hockey's records are the long ones. When one would touch the clock row's
// words, "End of 2nd" drops its "of"; when that isn't enough (a clock that is
// running, with Always), the records step aside. Returns whether they stay.
inline bool fit_hockey_records(std::string &clock, const std::string &team, const std::string &opp) {
  const size_t longest = team.size() > opp.size() ? team.size() : opp.size();
  if (longest == 0 || record_clears_clock(longest, clock.size()))
    return true;
  if (clock.compare(0, 7, "End of ") == 0)
    clock.erase(4, 3);
  return record_clears_clock(longest, clock.size());
}

}  // namespace espn
