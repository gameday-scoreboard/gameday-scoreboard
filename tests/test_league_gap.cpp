// A build with a league switched off below one that is on (league_gap.h): men's
// college hockey, 14, is under kLeagueCount and has no row. A pick, a saved
// bit or a button from firmware that had it must read as no league at all,
// and take nothing from the others.
#include <ArduinoJson.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

#include "espn_parse.h"
#include "leaderboards.h"
#include "live_scan.h"
#include "playlists.h"
#include "recap.h"
#include "score_strip.h"
#include "set_request.h"

using namespace espn;

// The panel's clock for recap.h, here UTC.
static struct tm utc_tm(int64_t epoch) {
  time_t t = (time_t) epoch;
  struct tm out {};
  gmtime_r(&t, &out);
  return out;
}

static int failures = 0, checks = 0;
#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

constexpr uint8_t GAP = (uint8_t) League::MCHK, ABOVE = (uint8_t) League::NWSL;
static_assert(GAP < ABOVE && ABOVE < kLeagueCount, "the off league is numbered below one that is on");
constexpr uint32_t kGapTeam = 2005, kAboveTeam = 21422;  // Air Force hockey, Angel City
constexpr size_t kFavMax = 16;                           // gameday.h FAV_MAX

using Leagues = std::vector<League>;

// The picks as a panel saves them, with the off league's bit still in.
using Mask = decltype(live_mask_from_keys(""));
static Mask with_gap(const char *keys) { return (Mask) (live_mask_from_keys(keys) | (Mask) ((Mask) 1 << GAP)); }

static void test_lookups() {
  const League gap = League::MCHK;
  CHECK(league_info(gap) == nullptr && league_by_key("mchk") == nullptr);
  CHECK(std::string(league_key(gap)).empty() && league_live_name(gap).empty() && league_path(gap)[0] == '\0');
  CHECK(!leaderboard_league(gap) && sport_bit(GAP) == 0);
  CHECK(std::string(recap_league_word(GAP)).empty() && std::string(leaderboard_name(gap)).empty());
  CHECK(team_logo_url(gap, kGapTeam, "AF").empty());
  CHECK(!known_team(GAP, kGapTeam) && known_team(ABOVE, kAboveTeam));

  // Every game league has a place of its own, in order, and the gap has none.
  size_t next = 0;
  for (int v = 0; v < 256; v++) {
    const LeagueInfo *l = league_info((League) v);
    const bool game = l != nullptr && !leaderboard_sport(l->sport);
    CHECK(game_league_slot((uint8_t) v) == (game ? next : kGameLeagueCount));
    next += game ? 1 : 0;
  }
  CHECK(next == kGameLeagueCount && game_league_slot(ABOVE) == game_league_slot(GAP - 1) + 1);
}

static std::vector<uint8_t> strip(const std::vector<uint8_t> &leagues) {
  uint8_t out[kStripLeagues];
  size_t n = 0;
  for (uint8_t l : leagues)
    strip_add_league(l, out, n);
  return {out, out + n};
}

static void test_ticker_places() {
  const uint8_t nfl = (uint8_t) League::NFL, nba = (uint8_t) League::NBA, nhl = (uint8_t) League::NHL,
                mlb = (uint8_t) League::MLB, pga = (uint8_t) League::PGA;
  // Hockey's teams first, and four other leagues still get the four places.
  CHECK(strip({GAP, GAP, nfl, pga, nfl, ABOVE, nba, nhl, mlb}) == (std::vector<uint8_t>{nfl, ABOVE, nba, nhl}));
  CHECK(strip({nfl, GAP, nba}) == (std::vector<uint8_t>{nfl, nba}));
  for (int v = 0; v < 256; v++)
    CHECK(strip({(uint8_t) v}).size() == (game_league_slot((uint8_t) v) < kGameLeagueCount ? 1u : 0u));
}

static void test_live_masks() {
  const Leagues both = {League::NWSL, League::NHL};
  CHECK(live_mask_from_keys("nhl,mchk,nwsl") == live_mask_from_keys("nhl,nwsl"));
  CHECK(live_mask_leagues(with_gap("nhl,nwsl"), {}) == both);
  CHECK(live_leagues(with_gap("nhl,nwsl"), {}) == both);
  CHECK(live_leagues(0, {GAP, ABOVE}) == Leagues{League::NWSL});  // auto, the favorites' leagues
  CHECK(!live_every_league(with_gap("nwsl"), 0));
  // Hockey alone names nothing, so Live games reads what a new panel reads.
  CHECK(live_every_league(with_gap(""), 0) && live_leagues(with_gap(""), {}) == no_team_leagues());
  CHECK(live_every_league(0, with_gap("")) && live_leagues(0, {GAP}) == no_team_leagues());

  const Leagues all = no_team_leagues();
  CHECK(all.size() == std::size(kNoTeamLeagues) - 1);  // the gap's
  CHECK(std::find(all.begin(), all.end(), League::MCHK) == all.end());
  CHECK(std::find(all.begin(), all.end(), League::NWSL) != all.end());
  CHECK(scan_leagues((uint8_t) Mode::LIVE, all) == all);

  LiveList on;
  LiveGame g;
  g.league = ABOVE;
  on.push_back(g);
  CHECK(scan_live_leagues(on) == live_mask_from_keys("nwsl"));
  CHECK(scan_order({League::NHL, League::NWSL}, with_gap("nwsl")) == both);
}

static void test_playlists() {
  const std::vector<ListDef> l = parse_lists("Sunday=mchk:2005,nwsl:21422,@lg:mchk,@lg:nwsl", kFavMax);
  CHECK(l.size() == 1 && l[0].leagues == live_mask_from_keys("nwsl"));
  CHECK(l.size() == 1 && l[0].teams == (std::vector<TeamRef>{{ABOVE, kAboveTeam}}));
  CHECK(list_leagues_text(with_gap("nhl,nwsl")) == ",@lg:nwsl,@lg:nhl");
  CHECK(sport_list_scan(with_gap("nhl"), {{GAP, kGapTeam}, {ABOVE, kAboveTeam}}) ==
        (Leagues{League::NWSL, League::NHL}));
}

static void test_settings() {
  SetOp op;
  CHECK(parse_set("favs", "mchk:2005,nwsl:21422", op, kFavMax));
  CHECK(op.teams == (std::vector<TeamRef>{{ABOVE, kAboveTeam}}) && op.refused == std::vector<std::string>{"mchk:2005"});
  LeaderboardsText t;
  CHECK(parse_leaderboards("golf:pga,mchk", t) && t.on == league_bit32(League::PGA));
  CHECK(t.skipped == std::vector<std::string>{"golf:mchk"});

  // A remote button saved for hockey is gone, even with the team still among
  // the favorites. The same buttons for the league above it work.
  const std::vector<TeamRef> favs = {{GAP, kGapTeam}, {ABOVE, kAboveTeam}};
  for (RemoteKind kind : {RemoteKind::TEAM, RemoteKind::LEAGUE}) {
    RemoteTarget r;
    r.kind = (uint8_t) kind;
    r.league = GAP;
    r.id = kGapTeam;
    CHECK(remote_resolve(1, r, favs, {}).gone);
    r.league = ABOVE;
    r.id = kAboveTeam;
    const RemoteAction a = remote_resolve(1, r, favs, {});
    CHECK(!a.gone && a.kind == kind);
  }
}

static void test_finals() {
  const int64_t noon = 1766422800;  // 2025-12-22, 12 PM Eastern
  Final f;
  f.kickoff_epoch = noon - 3600;
  FinalList finals;
  for (uint8_t league : {(uint8_t) League::NHL, ABOVE, GAP}) {
    f.league = league;
    finals.push_back(f);
  }
  RecapDays days;
  recap_absorb(days, finals, {}, 0, noon);
  CHECK(recap_count(days, ABOVE) == 1);
  // A header and a final for each league picked, and none for hockey.
  const RecapCards cards = recap_cards(days, live_mask_from_keys("nhl,mchk,nwsl"), false, noon, utc_tm);
  CHECK(cards.size() == 4);
  for (const auto &c : cards)
    CHECK(days[c.day].league != GAP);
}

int main() {
  test_lookups();
  test_ticker_places();
  test_live_masks();
  test_playlists();
  test_settings();
  test_finals();
  printf("league gap: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
