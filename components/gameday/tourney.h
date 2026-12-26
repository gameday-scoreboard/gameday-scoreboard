// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Tournament rows: built-in rows in Playing, beside the sport rows, that
// play one tournament's games ("Bowl season", "NFL playoffs"). Each is
// offered inside a fixed window of dates, the same every year and a few days
// wider than any recent season, and goes away kTourneyLinger after its title
// game is final. While one plays, the panel runs Live games over its league
// with a filter on the games (tourney_keeps), every favorite still taking the
// panel near its kickoff, and the cards between games carry the round or the
// bowl (tourney_round). Pure, no ESPHome includes, so the host tests cover it.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>

#include "leagues.h"

namespace espn {

std::string short_game_name(const std::string &headline);  // espn_parse.cpp

// What a game's card says it is, at most this many bytes: "Rose Bowl",
// "CFP Quarterfinal", "FCS Semifinals".
constexpr size_t kTourneyRoundMax = 28;

// The day after the title game, and the one after that, the row stays up
// with the final in the rotation.
constexpr int64_t kTourneyLinger = 2 * 86400;

struct TourneyInfo {
  const char *key;   // the state document and set requests: "bowls"
  const char *name;  // Playing, Home Assistant and the panel: "Bowl season"
  const char *what;  // the log and the bar: "bowl games and the CFP"
  League league;
  // The window, local date, both ends in. A window from December into
  // January runs over New Year.
  uint8_t from_month, from_day, to_month, to_day;
};

// Saved by number (1 up, PrefsTourney::tourney and ::ended), so a new row goes at the end.
constexpr uint8_t kTourneyCount = 3;
// Saved ends (PrefsTourney) have room for this many rows.
constexpr uint8_t kTourneySlots = 8;
static_assert(kTourneyCount <= kTourneySlots, "PrefsTourney saves an end for each row");
constexpr TourneyInfo kTourneys[kTourneyCount] = {
    // Every college football game from Dec 10 to the CFP title game: the
    // bowls, the CFP, Army-Navy and the FCS playoffs. Conference title games
    // are the weekend before. 2025: last game the title game on 1/19/2026,
    // nothing on 1/24, 1/27 or 1/31.
    {"bowls", "Bowl season", "bowl games and the CFP", League::NCAA, 12, 10, 1, 31},
    // ESPN's postseason games, the Pro Bowl left out: week 18 is inside the
    // window (1/4/2026) and is regular season. 2026 season: wild card week
    // from 1/13/2027, Super Bowl week ending 2/16/2027.
    {"nfl_playoffs", "NFL playoffs", "the NFL playoffs", League::NFL, 1, 8, 2, 20},
    // Women's college volleyball's NCAA tournament. 2026: semifinals 12/17,
    // final 12/20; 2025's final was 12/21.
    {"ncaa_volleyball", "NCAA volleyball", "the NCAA volleyball tournament", League::WCVB, 12, 1, 12, 31},
};

// t is 1-based, as saved; nullptr for 0 or a number this firmware doesn't have.
inline const TourneyInfo *tourney_info(uint8_t t) {
  return t >= 1 && t <= kTourneyCount ? &kTourneys[t - 1] : nullptr;
}

// "bowls" -> 1; 0 for a key this firmware doesn't have.
inline uint8_t tourney_by_key(const char *key) {
  for (uint8_t i = 0; i < kTourneyCount; i++)
    if (strcmp(key, kTourneys[i].key) == 0)
      return (uint8_t) (i + 1);
  return 0;
}

inline const char *tourney_key(uint8_t t) {
  const TourneyInfo *i = tourney_info(t);
  return i != nullptr ? i->key : "";
}

#if LEAGUE_CBASE() || LEAGUE_CSOFT()
// No row of its own: a college baseball or softball read keeps every game,
// and its cards say which tournament (diamond_round, sport_baseball.cpp).
constexpr uint8_t kDiamondNames = 255;
#endif

// month 1 to 12, day 1 to 31, local.
inline bool tourney_window(uint8_t t, int month, int day) {
  const TourneyInfo *i = tourney_info(t);
  if (i == nullptr || month < 1 || month > 12 || day < 1 || day > 31)
    return false;
  int v = month * 100 + day, from = i->from_month * 100 + i->from_day, to = i->to_month * 100 + i->to_day;
  return from <= to ? v >= from && v <= to : v >= from || v <= to;
}

// The headline every game of the NCAA volleyball tournament starts with; the
// final has it alone ("NCAA Women's Volleyball Championship", 12/21/2025).
static constexpr char kVolleyballTitle[] = "NCAA Women's Volleyball Championship";

inline bool starts_with(const std::string &s, const char *p) { return s.compare(0, strlen(p), p) == 0; }

// A game of an NCAA volleyball tournament. The men's was "NC Men's Volleyball
// Tournament - Final" on 5/11/2026.
inline bool volleyball_tourney(const std::string &headline) {
#if LEAGUE_MCVB()
  if (starts_with(headline, "NC Men's Volleyball") || starts_with(headline, "NCAA Men's Volleyball"))
    return true;
#endif
  return starts_with(headline, kVolleyballTitle);
}

// Does a game in the row's league count? season_type is ESPN's
// events[].season.type (2 regular season, 3 postseason), headline its
// competitions[0].notes[0].headline ("" for none).
inline bool tourney_keeps(uint8_t t, int season_type, const std::string &headline) {
  switch (t) {
    case 1:  // the window does it: every game in it is bowl season
      return true;
    case 2:
      return season_type == 3 && headline.find("Pro Bowl") == std::string::npos;
    case 3:
      // Season type 2 in 2025 and 3 on 2026's games so far: the name holds either way.
      return starts_with(headline, kVolleyballTitle);
#if LEAGUE_CBASE() || LEAGUE_CSOFT()
    case kDiamondNames:
      return true;
#endif
    default:
      return false;
  }
}

// Is this game the tournament's last? Read off a final, it ends the row
// kTourneyLinger after its kickoff.
inline bool tourney_title(uint8_t t, const std::string &headline) {
  switch (t) {
    case 1:
      return headline.find("College Football Playoff National Championship") != std::string::npos;
    case 2:
      return starts_with(headline, "Super Bowl") && headline.find("Pro Bowl") == std::string::npos;
    case 3:
      return headline == kVolleyballTitle;
    default:
      return false;
  }
}

// The row whose title game a football board's game is, from the name the board
// keeps for it (GameSnapshot::game_name, short_game_name): 1 for the CFP
// National Championship, 2 for the Super Bowl, 0 for any other game.
inline uint8_t tourney_title_named(const std::string &game_name) {
  if (game_name == "CFP Championship")
    return 1;
  return tourney_title(2, game_name) ? 2 : 0;
}

// What a card says the game is, from its headline, at most kTourneyRoundMax
// bytes: "Rose Bowl", "CFP First Round", "FCS Quarterfinals", "NFC Wild Card",
// "Semifinal". "" with no headline.
inline std::string tourney_round(const std::string &headline) {
  std::string s;
  static const char kFcs[] = "FCS Championship - ";
  if (headline == kVolleyballTitle) {
    s = "National Championship";
  } else if (starts_with(headline, kVolleyballTitle) && headline.size() > sizeof(kVolleyballTitle) + 2 &&
             headline.compare(sizeof(kVolleyballTitle) - 1, 3, " - ") == 0) {
    s = headline.substr(sizeof(kVolleyballTitle) + 2);
  } else if (starts_with(headline, kFcs)) {
    s = "FCS " + headline.substr(sizeof(kFcs) - 1);
  } else {
    s = short_game_name(headline);
    static const char kGame[] = " Game";  // "CFP First Round Game"
    size_t n = sizeof(kGame) - 1;
    if (s.size() > n && s.compare(s.size() - n, n, kGame) == 0)
      s.resize(s.size() - n);
  }
  if (s.size() > kTourneyRoundMax) {
    s.resize(kTourneyRoundMax);
    size_t sp = s.rfind(' ');
    if (sp != std::string::npos && sp > 0)
      s.resize(sp);
  }
  return s;
}

// An end older than this is last season's: every window is under three
// months, and the next one opens over 300 days after the last ended.
constexpr int64_t kTourneyEndStale = 180 * 86400;

// Does Playing offer row t now? Inside its window, and not past the end its
// title game set (ended_at, 0 when no title final has been read). A panel
// that runs from one season into the next without a restart still has last
// season's end: it no longer counts.
inline bool tourney_offered(uint8_t t, int month, int day, int64_t now, int64_t ended_at) {
  return tourney_window(t, month, day) && (ended_at == 0 || now < ended_at || now - ended_at > kTourneyEndStale);
}

// The rows offered now, a bit per row (bit t - 1).
inline uint8_t tourney_rows(int month, int day, int64_t now, const int64_t *ended_at) {
  uint8_t rows = 0;
  for (uint8_t t = 1; t <= kTourneyCount; t++)
    if (tourney_offered(t, month, day, now, ended_at[t - 1]))
      rows |= (uint8_t) (1u << (t - 1));
  return rows;
}

}  // namespace espn
