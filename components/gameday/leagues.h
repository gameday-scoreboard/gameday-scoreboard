// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Every league the panel can follow and what differs between them. Pure, no
// ESPHome includes, so the host tests use it too. The scripts and
// tests/web/mock_device.py read kLeagues through leagues_table.py, which stops
// on a row it can't read: keep LeagueInfo's field order.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>

#include "league_switches.h"

namespace espn {

// Saved in prefs and the boot cache: append, never renumber. 16 to 35 are
// handed out ahead of their rows; a value with no row costs nothing.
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
  NWSL = 15,
  LALIGA = 16,
  BUNDESLIGA = 17,
  SERIEA = 18,
  LIGUE1 = 19,
  LIGAMX = 20,
  UCL = 21,
  UEL = 22,
  EFLC = 23,
  WSL = 24,
  PWHL = 25,
  WCHK = 26,
  CBASE = 27,
  CSOFT = 28,
  UFL = 29,
  GLEAGUE = 30,
  MCVB = 31,
  PLL = 32,
  NLL = 33,
  MCLAX = 34,
  WCLAX = 35
};

enum class Sport : uint8_t {
  FOOTBALL = 0,
  BASEBALL = 1,
  BASKETBALL = 2,
  HOCKEY = 3,
  SOCCER = 4,
  VOLLEYBALL = 5,
  GOLF = 6,
  LACROSSE = 7
};

// Lacrosse is in a build that has one of its leagues.
#define SPORT_LACROSSE() (LEAGUE_PLL() || LEAGUE_NLL() || LEAGUE_MCLAX() || LEAGUE_WCLAX())

// The state document's and /gameday/set's word for each, in Sport order.
constexpr int kSportCount = SPORT_LACROSSE() ? 8 : 7;
constexpr const char *kSportKeys[kSportCount] = {"football", "baseball",   "basketball", "hockey",
                                                 "soccer",   "volleyball", "golf",
#if SPORT_LACROSSE()
                                                 "lacrosse"
#endif
};
static_assert(kSportKeys[kSportCount - 1] != nullptr, "a key per Sport");

// False at compile time in a build with no lacrosse league, so code behind it
// takes no bytes there.
constexpr bool is_lacrosse(Sport s) { return SPORT_LACROSSE() && s == Sport::LACROSSE; }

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
  // "All college football live games", where owners don't use the prefix.
  const char *live_name = nullptr;
};

// A row whose switch in league_switches.h is 0 is left out.
#define LEAGUE_ROW(name, ...) LEAGUE_ROW_IF(LEAGUE_##name(), name, __VA_ARGS__)
#define LEAGUE_ROW_IF(on, name, ...) LEAGUE_ROW_PASTE(on, name, __VA_ARGS__)
#define LEAGUE_ROW_PASTE(on, name, ...) LEAGUE_ROW_##on(name, __VA_ARGS__)
#define LEAGUE_ROW_1(name, ...) {League::name, __VA_ARGS__},
#define LEAGUE_ROW_0(name, ...)

inline constexpr LeagueInfo kLeagues[] = {
    LEAGUE_ROW(NFL, "nfl", "football/nfl", "NFL", "nfl", Sport::FOOTBALL, true, false, 30)
    LEAGUE_ROW(NCAA, "ncaa", "football/college-football", "NCAAF", "ncaa", Sport::FOOTBALL, true, true, 30,
               "college football")
    // The UFL, spring pro football with scoring rules of its own (read_try,
    // espn_parse.h). A team's season schedule is ~100 KB.
    LEAGUE_ROW(UFL, "ufl", "football/ufl", "UFL", "ufl", Sport::FOOTBALL, true, false, 30)
    // A regular-season team schedule is ~2.7 MB, so no Up next list. Game 2
    // of a doubleheader can start half an hour after game 1: short linger.
    LEAGUE_ROW(MLB, "mlb", "baseball/mlb", "MLB", "mlb", Sport::BASEBALL, false, false, 10)
    // Soccer logos are named by team id. Up next is the league's own fixture
    // list (~100-280 KB); cup games come from the kCups reads below.
    LEAGUE_ROW(MLS, "mls", "soccer/usa.1", "MLS", "soccer", Sport::SOCCER, true, true, 30)
    LEAGUE_ROW(EPL, "epl", "soccer/eng.1", "EPL", "soccer", Sport::SOCCER, true, true, 30, "Premier League")
    // The NWSL, women's pro soccer in the US, on the same board as MLS.
    LEAGUE_ROW(NWSL, "nwsl", "soccer/usa.nwsl", "NWSL", "soccer", Sport::SOCCER, true, true, 30)
    // Europe's other big leagues and Mexico's, on the same board.
    LEAGUE_ROW(LALIGA, "laliga", "soccer/esp.1", "La Liga", "soccer", Sport::SOCCER, true, true, 30)
    LEAGUE_ROW(BUNDESLIGA, "bundesliga", "soccer/ger.1", "Bundesliga", "soccer", Sport::SOCCER, true, true, 30)
    LEAGUE_ROW(SERIEA, "seriea", "soccer/ita.1", "Serie A", "soccer", Sport::SOCCER, true, true, 30)
    LEAGUE_ROW(LIGUE1, "ligue1", "soccer/fra.1", "Ligue 1", "soccer", Sport::SOCCER, true, true, 30)
    LEAGUE_ROW(LIGAMX, "ligamx", "soccer/mex.1", "Liga MX", "soccer", Sport::SOCCER, true, true, 30)
    // The two European cups as leagues of their own, for the whole
    // competition and the clubs from every other country.
    LEAGUE_ROW(UCL, "ucl", "soccer/uefa.champions", "Champions League", "soccer", Sport::SOCCER, true, true, 30)
    LEAGUE_ROW(UEL, "uel", "soccer/uefa.europa", "Europa League", "soccer", Sport::SOCCER, true, true, 30)
    // England's second division, and its top women's league.
    LEAGUE_ROW(EFLC, "eflc", "soccer/eng.2", "Championship", "soccer", Sport::SOCCER, true, true, 30)
    LEAGUE_ROW(WSL, "wsl", "soccer/eng.w.1", "WSL", "soccer", Sport::SOCCER, true, true, 30, "Women's Super League")
    // An 82-game NBA season schedule is ~1 MB (WNBA ~840 KB): no Up next list.
    LEAGUE_ROW(NBA, "nba", "basketball/nba", "NBA", "nba", Sport::BASKETBALL, false, false, 30)
    LEAGUE_ROW(WNBA, "wnba", "basketball/wnba", "WNBA", "wnba", Sport::BASKETBALL, false, false, 30)
    // A college season schedule is ~570 KB, so no Up next list.
    LEAGUE_ROW(MCBB, "mcbb", "basketball/mens-college-basketball", "NCAAM", "ncaa", Sport::BASKETBALL, false, true, 30,
               "men's college basketball")
    // Women's college basketball: the same Division I list shape as the
    // men's (build_teams.py reads it the same way), and a season schedule
    // runs to a few hundred KB, so no Up next list either.
    LEAGUE_ROW(WCBB, "wcbb", "basketball/womens-college-basketball", "NCAAW", "ncaa", Sport::BASKETBALL, false, true, 30,
               "women's college basketball")
    // The NBA's G League, on the NBA's board. A team's season schedule is
    // ~570 KB, so no Up next list.
    LEAGUE_ROW(GLEAGUE, "gleague", "basketball/nba-development", "G League", "nba-development", Sport::BASKETBALL,
               false, false, 30)
    // A team's season schedule is ~1.1 MB, so no Up next list
    LEAGUE_ROW(NHL, "nhl", "hockey/nhl", "NHL", "nhl", Sport::HOCKEY, false, false, 30)
    // The PWHL, women's pro hockey, on the NHL's board with its own points
    // (Hockey, espn_parse.h). A team's season schedule is ~110 KB.
    LEAGUE_ROW(PWHL, "pwhl", "hockey/pwhl", "PWHL", "pwhl", Sport::HOCKEY, true, true, 30)
    // Women's college volleyball. A team's season schedule is ~300 KB, the
    // size of football's.
    LEAGUE_ROW(WCVB, "wcvb", "volleyball/womens-college-volleyball", "NCAAVB", "ncaa", Sport::VOLLEYBALL, true, true, 30,
               "women's college volleyball")
    // Men's college volleyball, on the same board. Its season runs January
    // to May, and a team's schedule is up to ~280 KB.
    LEAGUE_ROW(MCVB, "mcvb", "volleyball/mens-college-volleyball", "NCAAMVB", "ncaa", Sport::VOLLEYBALL, true, true, 30,
               "men's college volleyball")
    // Men's college hockey, on the NHL's board with college rules (Hockey,
    // espn_parse.h). A team's season schedule is ~285 KB, the size of
    // football's.
    LEAGUE_ROW(MCHK, "mchk", "hockey/mens-college-hockey", "NCAAH", "ncaa", Sport::HOCKEY, true, true, 30,
               "men's college hockey")
    // Women's college hockey, on the men's rules but for a shootout. A
    // team's season schedule is ~320 KB.
    LEAGUE_ROW(WCHK, "wchk", "hockey/womens-college-hockey", "NCAAWH", "ncaa", Sport::HOCKEY, true, true, 30,
               "women's college hockey")
    // College baseball and softball, on MLB's board with college rules
    // (Baseball, espn_parse.h). A team's season schedule is ~550 KB, so no Up
    // next list. Game 2 of a doubleheader starts 20 minutes after game 1:
    // short linger. Logo files go by the school's number, in the team's group
    // (teams.h).
    LEAGUE_ROW(CBASE, "cbase", "baseball/college-baseball", "NCAABSB", "ncaa", Sport::BASEBALL, false, true, 10,
               "college baseball")
    LEAGUE_ROW(CSOFT, "csoft", "baseball/college-softball", "NCAASB", "ncaa", Sport::BASEBALL, false, true, 10,
               "college softball")
    // Golf has no teams: a favorite in one of these leagues is a golfer, by
    // ESPN athlete id, and the board is the tour's leaderboard (golf.h). The
    // logo dir names no team logo; a golfer has none on the panel.
    LEAGUE_ROW(PGA, "pga", "golf/pga", "PGA", "golf", Sport::GOLF, false, true, 30)
    LEAGUE_ROW(LPGA, "lpga", "golf/lpga", "LPGA", "golf", Sport::GOLF, false, true, 30)
    LEAGUE_ROW(EUR, "eur", "golf/eur", "DPWT", "golf", Sport::GOLF, false, true, 30)
    // Lacrosse: the PLL outdoors, the NLL indoors (box lacrosse), and college.
    // A team's season schedule is ~155 KB or less.
    LEAGUE_ROW(PLL, "pll", "lacrosse/pll", "PLL", "pll", Sport::LACROSSE, true, true, 30)
    LEAGUE_ROW(NLL, "nll", "lacrosse/nll", "NLL", "nll", Sport::LACROSSE, true, true, 30)
    LEAGUE_ROW(MCLAX, "mclax", "lacrosse/mens-college-lacrosse", "NCAAMLAX", "ncaa", Sport::LACROSSE, true, true, 30,
               "men's college lacrosse")
    LEAGUE_ROW(WCLAX, "wclax", "lacrosse/womens-college-lacrosse", "NCAAWLAX", "ncaa", Sport::LACROSSE, true, true, 30,
               "women's college lacrosse")
};

#undef LEAGUE_ROW
#undef LEAGUE_ROW_IF
#undef LEAGUE_ROW_PASTE
#undef LEAGUE_ROW_1
#undef LEAGUE_ROW_0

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

// College basketball, which ESPN lists as the Top 25's games or as all of
// Division I: scan_url's top25 picks which.
constexpr bool top25_slate_league(League league) { return league == League::MCBB || league == League::WCBB; }

// Hockey by college rules: a game can end tied, and a record is wins, losses
// and ties.
constexpr bool college_hockey(League league) {
  return league == League::MCHK || (LEAGUE_WCHK() != 0 && league == League::WCHK);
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
// short name, or live_name where the short one is an abbreviation owners don't
// use (app.js liveName).
inline std::string league_live_name(League league) {
  const LeagueInfo *l = league_info(league);
  return l == nullptr ? "" : l->live_name != nullptr ? l->live_name : l->prefix;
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
#if LEAGUE_LALIGA()
    {"uefa.champions", League::LALIGA},
    {"uefa.europa", League::LALIGA},
    {"uefa.europa.conf", League::LALIGA},
#endif
#if LEAGUE_BUNDESLIGA()
    {"uefa.champions", League::BUNDESLIGA},
    {"uefa.europa", League::BUNDESLIGA},
    {"uefa.europa.conf", League::BUNDESLIGA},
#endif
#if LEAGUE_SERIEA()
    {"uefa.champions", League::SERIEA},
    {"uefa.europa", League::SERIEA},
    {"uefa.europa.conf", League::SERIEA},
#endif
#if LEAGUE_LIGUE1()
    {"uefa.champions", League::LIGUE1},
    {"uefa.europa", League::LIGUE1},
    {"uefa.europa.conf", League::LIGUE1},
#endif
#if LEAGUE_LIGAMX()
    {"concacaf.champions", League::LIGAMX},
#endif
#if LEAGUE_WSL()
    {"uefa.wchampions", League::WSL},
#endif
};

// Whether this build's leagues play two-leg ties, or send their clubs to a
// cup that does: the board then shows a second leg's total score.
#define SOCCER_TWO_LEGS()                                                                              \
  (LEAGUE_LALIGA() || LEAGUE_BUNDESLIGA() || LEAGUE_SERIEA() || LEAGUE_LIGUE1() || LEAGUE_LIGAMX() || \
   LEAGUE_UCL() || LEAGUE_UEL() || LEAGUE_EFLC() || LEAGUE_WSL())

// Whose team ids a league's are: ESPN numbers a soccer club once for every
// competition, so Arsenal in the Champions League is Arsenal in the Premier
// League. Any other league has its own numbers.
inline uint8_t club_group(uint8_t league) {
#if SOCCER_TWO_LEGS()
  if (league < kLeagueCount && league_sport((League) league) == Sport::SOCCER)
    return (uint8_t) League::EPL;
#endif
  return league;
}

// The same team id in these two leagues is the same club, and the same game
// id the same game.
inline bool same_clubs(uint8_t a, uint8_t b) { return club_group(a) == club_group(b); }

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
