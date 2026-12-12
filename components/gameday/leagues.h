// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Every league the panel can follow and what differs between them. Pure, no
// ESPHome includes, so the host tests use it too. scripts/build_teams.py,
// scripts/build_web.py, __init__.py and tests/web/mock_device.py read kLeagues
// through leagues_table.py, which stops on a row it can't read: keep
// LeagueInfo's field order.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>

namespace espn {

// Saved in prefs and the boot cache: append, never renumber.
enum class League : uint8_t {
  NFL = 0,
  NCAA = 1,
  NBA = 2,
  NHL = 3,
  MLB = 4,
  WNBA = 5,
  MLS = 6,
  EPL = 7,
  MCBB = 8,
  WCBB = 9,
  PGA = 10,
  LPGA = 11,
  EUR = 12,
  WCVB = 13,
  MCHK = 14,
  NWSL = 15
};

enum class Sport : uint8_t { FOOTBALL = 0, BASEBALL = 1, BASKETBALL = 2, HOCKEY = 3, SOCCER = 4, VOLLEYBALL = 5, GOLF = 6 };

// The state document's and /gameday/set's word for each, in Sport order.
constexpr int kSportCount = 7;
constexpr const char *kSportKeys[kSportCount] = {"football", "baseball",   "basketball", "hockey",
                                                 "soccer",   "volleyball", "golf"};
static_assert((int) Sport::GOLF + 1 == kSportCount, "a key per Sport");

// A sport row in Playing (playlists.h) is numbered 1 + its Sport; 0 is none.
// "football" -> 1, and 0 for a word that names no sport.
inline uint8_t sport_row_from_key(const char *k) {
  for (int s = 0; s < kSportCount; s++)
    if (strcmp(k, kSportKeys[s]) == 0)
      return (uint8_t) (s + 1);
  return 0;
}

struct LeagueInfo {
  League league;
  const char *key;       // team refs and the state document: "nfl", "mlb"
  const char *path;      // ESPN site API path: "football/nfl"
  const char *prefix;    // Home Assistant team options and logs: "NFL"
  const char *logo_dir;  // a.espncdn.com/i/teamlogos/<dir>/500/...
  Sport sport;
  bool season_list;    // the team schedule is small enough for the Up next list
  bool logo_by_id;     // logo files are named by team id, not abbreviation
  uint8_t linger_min;  // a final stays on the board this long before the next game
};

constexpr LeagueInfo kLeagues[] = {
    {League::NFL, "nfl", "football/nfl", "NFL", "nfl", Sport::FOOTBALL, true, false, 30},
    {League::NCAA, "ncaa", "football/college-football", "NCAAF", "ncaa", Sport::FOOTBALL, true, true, 30},
    // A regular-season team schedule is ~2.7 MB, so no Up next list. Game 2
    // of a doubleheader can start half an hour after game 1: short linger.
    {League::MLB, "mlb", "baseball/mlb", "MLB", "mlb", Sport::BASEBALL, false, false, 10},
    // Soccer logos are named by team id. Up next is the league's own fixture
    // list (~100-280 KB); cup games come from the kCups reads below.
    {League::MLS, "mls", "soccer/usa.1", "MLS", "soccer", Sport::SOCCER, true, true, 30},
    {League::EPL, "epl", "soccer/eng.1", "EPL", "soccer", Sport::SOCCER, true, true, 30},
    // The NWSL, women's pro soccer in the US, on the same board as MLS.
    {League::NWSL, "nwsl", "soccer/usa.nwsl", "NWSL", "soccer", Sport::SOCCER, true, true, 30},
    // An 82-game NBA season schedule is ~1 MB (WNBA ~840 KB): no Up next list.
    {League::NBA, "nba", "basketball/nba", "NBA", "nba", Sport::BASKETBALL, false, false, 30},
    {League::WNBA, "wnba", "basketball/wnba", "WNBA", "wnba", Sport::BASKETBALL, false, false, 30},
    // A college season schedule is ~570 KB. Its teams are left out of Home
    // Assistant's team select (__init__.py).
    {League::MCBB, "mcbb", "basketball/mens-college-basketball", "NCAAM", "ncaa", Sport::BASKETBALL, false, true, 30},
    // Women's college basketball: the same Division I list shape as the
    // men's (build_teams.py reads it the same way), and a season schedule
    // runs to a few hundred KB, so no Up next list either.
    {League::WCBB, "wcbb", "basketball/womens-college-basketball", "NCAAW", "ncaa", Sport::BASKETBALL, false, true, 30},
    // A team's season schedule is ~1.1 MB, so no Up next list
    {League::NHL, "nhl", "hockey/nhl", "NHL", "nhl", Sport::HOCKEY, false, false, 30},
    // Women's college volleyball. A team's season schedule is ~300 KB, the
    // size of football's.
    {League::WCVB, "wcvb", "volleyball/womens-college-volleyball", "NCAAVB", "ncaa", Sport::VOLLEYBALL, true, true, 30},
    // Men's college hockey, on the NHL's board with college rules (Hockey,
    // espn_parse.h). A team's season schedule is ~285 KB, the size of
    // football's.
    {League::MCHK, "mchk", "hockey/mens-college-hockey", "NCAAH", "ncaa", Sport::HOCKEY, true, true, 30},
    // Golf has no teams: a favorite in one of these leagues is a golfer, by
    // ESPN athlete id, and the board is the tour's leaderboard (golf.h). The
    // logo dir names no team logo; a golfer has none on the panel.
    {League::PGA, "pga", "golf/pga", "PGA", "golf", Sport::GOLF, false, true, 30},
    {League::LPGA, "lpga", "golf/lpga", "LPGA", "golf", Sport::GOLF, false, true, 30},
    {League::EUR, "eur", "golf/eur", "DPWT", "golf", Sport::GOLF, false, true, 30},
};

// The leagues the firmware has: rows, game and leaderboard leagues both.
constexpr size_t kLeagueRowCount = sizeof(kLeagues) / sizeof(kLeagues[0]);

// One past the highest League value, for a small array or a loop over every
// value. A value no row has reads as an unknown league.
constexpr size_t league_value_count() {
  size_t n = 0;
  for (const auto &l : kLeagues)
    n = (size_t) l.league >= n ? (size_t) l.league + 1 : n;
  return n;
}
constexpr size_t kLeagueCount = league_value_count();

// No two rows share a League value.
constexpr bool leagues_unique() {
  for (size_t i = 0; i < kLeagueRowCount; i++)
    for (size_t k = 0; k < i; k++)
      if (kLeagues[k].league == kLeagues[i].league)
        return false;
  return true;
}
static_assert(leagues_unique(), "two kLeagues rows share a League value");

inline const LeagueInfo *league_info(League league) {
  for (const auto &l : kLeagues)
    if (l.league == league)
      return &l;
  return nullptr;
}

// A leaderboard sport ranks a field (golf) instead of pairing two teams in a
// game. Its leagues have no Live games, no scan and no finals rotation; the
// Golf leaderboard card shows them instead (the leaderboards setting).
constexpr bool leaderboard_sport(Sport s) { return s == Sport::GOLF; }

inline bool leaderboard_league(League league) {
  const LeagueInfo *l = league_info(league);
  return l != nullptr && leaderboard_sport(l->sport);
}

// The leagues with games between two teams, for arrays only those use.
constexpr size_t game_league_count() {
  size_t n = 0;
  for (const auto &l : kLeagues)
    n += leaderboard_sport(l.sport) ? 0 : 1;
  return n;
}
constexpr size_t kGameLeagueCount = game_league_count();

// A game league's place in an array that keeps something per league for
// good (kGameLeagueCount long): its rank among the game leagues by League
// value, so a value no row has costs no RAM. kGameLeagueCount for a
// leaderboard league or a value this firmware doesn't have.
constexpr size_t game_league_slot(uint8_t league) {
  size_t below = 0;
  bool game = false;
  for (const auto &l : kLeagues) {
    if ((uint8_t) l.league == league)
      game = !leaderboard_sport(l.sport);
    else if ((uint8_t) l.league < league && !leaderboard_sport(l.sport))
      below++;
  }
  return game ? below : kGameLeagueCount;
}

// The league's name in "All NFL live games", as the device page says it: its
// short name, or the long one where the short one is an abbreviation owners
// don't use (app.js liveName).
inline std::string league_live_name(League league) {
  if (league == League::NCAA)
    return "college football";
  if (league == League::MCBB)
    return "men's college basketball";
  if (league == League::WCBB)
    return "women's college basketball";
  if (league == League::WCVB)
    return "women's college volleyball";
  if (league == League::MCHK)
    return "men's college hockey";
  if (league == League::EPL)
    return "Premier League";
  const LeagueInfo *l = league_info(league);
  return l != nullptr ? l->prefix : "";
}

inline const LeagueInfo *league_by_key(const char *key) {
  for (const auto &l : kLeagues)
    if (strcmp(l.key, key) == 0)
      return &l;
  return nullptr;
}

// "nfl" for a known league, "" for a byte this firmware does not know.
inline const char *league_key(League league) {
  const LeagueInfo *l = league_info(league);
  return l != nullptr ? l->key : "";
}

inline Sport league_sport(League league) {
  const LeagueInfo *l = league_info(league);
  return l != nullptr ? l->sport : Sport::FOOTBALL;
}

// Cups a club in a league can also be playing in. ESPN's team endpoint is
// per competition (soccer/<slug>/teams/<id>, the same team ids everywhere)
// and names the next game in that competition only. A club's next game is
// the earliest across its league and these. Slug first, because the
// scripts' kLeagues regex must not match these rows.
struct CupInfo {
  const char *slug;
  League league;
};

constexpr CupInfo kCups[] = {
    {"uefa.champions", League::EPL},
    {"uefa.europa", League::EPL},
    {"uefa.europa.conf", League::EPL},
    {"concacaf.champions", League::MLS},
};

// The n-th cup of a league (0-based), nullptr past the last one.
inline const char *league_cup(League league, size_t n) {
  for (const auto &c : kCups)
    if (c.league == league && n-- == 0)
      return c.slug;
  return nullptr;
}

inline size_t league_cup_count(League league) {
  size_t n = 0;
  while (league_cup(league, n) != nullptr)
    n++;
  return n;
}

}  // namespace espn
