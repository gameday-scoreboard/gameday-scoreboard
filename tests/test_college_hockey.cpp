// Host tests for men's college hockey on the NHL's board (sport_hockey.cpp
// and the hockey rules other files keep), on recorded ESPN documents. A
// college game can end tied after overtime, never shows a shootout, and
// plays 20-minute overtimes in a tournament. Build with `make` in tests/.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ArduinoJson.h"
#include "best_game.h"
#include "celeb_hockey.h"
#include "game_leaders.h"
#include "ha_events.h"
#include "line_score.h"
#include "recap.h"
#include "score_log.h"
#include "season.h"
#include "set_request.h"

using namespace espn;
using espn::detail::line_extra_name;
using espn::detail::line_period_cols;
using espn::detail::LineCol;
using espn::detail::score_period;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)
#define CHECK_EQ(a, b)                                    \
  do {                                                    \
    checks++;                                             \
    auto av = (a);                                        \
    decltype(av) bv = (b);                                \
    if (!(av == bv)) {                                    \
      failures++;                                         \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #a); \
      show(av);                                           \
      show(bv);                                           \
    }                                                     \
  } while (0)
static void show(const std::string &s) { printf("  [%s]\n", s.c_str()); }
static void show(int64_t v) { printf("  [%lld]\n", (long long) v); }

static std::string slurp(const std::string &path) {
  std::ifstream f("fixtures/" + path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

constexpr uint32_t kFerrisSt = 2222, kNMich = 128, kLowell = 2349, kVermont = 261, kMichigan = 130, kDenver = 2172,
                   kUConn = 41, kBC = 103, kStonehill = 284, kYale = 43, kNotreDame = 87;

static GameSnapshot event(const char *file, uint32_t team) {
  GameSnapshot s;
  CHECK(parse_event_str(slurp(file), Sport::HOCKEY, team, s));
  return s;
}

// A game under way, by hand, from a recorded final: the period, ESPN's
// clock and its words for it.
static GameSnapshot playing(GameSnapshot g, int period, const char *clock, const char *detail) {
  g.state = GameState::IN;
  g.completed = false;
  g.period = (uint8_t) period;
  g.display_clock = clock;
  g.short_detail = detail;
  return g;
}

static void test_league() {
  const LeagueInfo *l = league_by_key("mchk");
  CHECK(l != nullptr && l->league == League::MCHK && l->sport == Sport::HOCKEY && l->logo_by_id && l->season_list);
  CHECK_EQ((int) League::MCHK, 14);  // saved on panels: never renumbered
  CHECK_EQ(std::string(l->prefix), std::string("NCAAH"));
  CHECK_EQ(std::string(league_path(League::MCHK)), std::string("mens-college-hockey"));
  CHECK_EQ(league_live_name(League::MCHK), std::string("men's college hockey"));
  const std::string base = "https://site.api.espn.com/apis/site/v2/sports/hockey/mens-college-hockey";
  CHECK_EQ(team_url(League::MCHK, kMichigan), base + "/teams/130");
  CHECK_EQ(event_url(League::MCHK, "401904849"), base + "/scoreboard/401904849");
  // All of Division I is on the plain scoreboard (27 games on 11/21, the
  // same as group 51's), and no conference group narrows a team's day.
  CHECK_EQ(scan_url(League::MCHK, parse_iso8601_z("2026-11-22T02:00Z")), base + "/scoreboard?dates=20261121");
  CHECK_EQ(team_day_url(League::MCHK, 52, parse_iso8601_z("2026-12-05T00:00Z")), base + "/scoreboard?dates=20261204");
  CHECK_EQ(team_logo_url(League::MCHK, kMichigan, "MICH"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/ncaa/500-dark/130.png&w=64&h=64"));

  // Every Division I team, by its team list name.
  int n = 0;
  bool alaska = false, union_ = false, stonehill = false;
  for (const auto &t : kTeams) {
    if (t.league != League::MCHK)
      continue;
    n++;
    if (t.espn_id == 298)
      alaska = std::string(t.name) == "Alaska Nanooks";
    if (t.espn_id == 2785)
      union_ = std::string(t.name) == "Union Garnet Chargers";
    if (t.espn_id == kStonehill)
      stonehill = std::string(t.abbr) == "STO";
    if (t.espn_id == kMichigan)
      CHECK_EQ(team_option(t), std::string("NCAAH: Michigan Wolverines"));
  }
  CHECK(n >= 60 && alaska && union_ && stonehill);

  CHECK_EQ((int) game_league_slot((uint8_t) League::MCHK), 11);
  CHECK(league_bit((uint8_t) League::MCHK) == (1u << 14));

  SetOp op;
  CHECK(parse_set("favs", "mchk:130,nhl:25", op, 16));
  CHECK_EQ((int) op.teams.size(), 2);
  CHECK(parse_set("live", "mchk,nhl", op, 16));
  CHECK_EQ((int) op.mask, (1 << 14) | (1 << 3));

  // Three 20-minute periods, as the NHL's.
  CHECK_EQ(game_progress(League::MCHK, 2, 600), game_progress(League::NHL, 2, 600));
  CHECK(in_overtime(League::MCHK, 4));
  CHECK(!in_overtime(League::MCHK, 3));
}

static void test_team_and_season() {
  // ESPN's college team document names the next game but carries no color
  // and no record.
  Schedule s;
  CHECK(parse_team_str(slurp("team_mchk_sto.json"), s));
  CHECK_EQ(s.event_id, std::string("401904964"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-12-06T00:00Z"));
  CHECK_EQ(s.opp_abbr, std::string("YALE"));
  CHECK_EQ(s.team_record, std::string(""));

  // Ferris State through 11/29: 1 win, 10 losses (two in overtime) and 3
  // ties, as ESPN writes it. The NHL's rule would make it 1-8-2.
  SeasonRead r;
  CHECK(parse_season_str(slurp("schedule_mchk_frst.json"), kFerrisSt, r));
  CHECK_EQ((int) r.wins, 1);
  CHECK_EQ((int) r.losses, 10);
  CHECK_EQ((int) r.ties, 3);
  CHECK_EQ((int) r.late_losses, 2);
  CHECK_EQ(season_record(r, Sport::HOCKEY, "", true), std::string("1-10-3"));
  CHECK_EQ(season_record(r, Sport::HOCKEY, ""), std::string("1-8-2"));  // the NHL's reading
  CHECK_EQ(recap_body(r, Sport::HOCKEY, "", true), std::string("1-10-3"));
  CHECK_EQ((int) r.next.size(), 4);
  CHECK_EQ(r.next[0].opp, std::string("LSS"));
  CHECK(r.next[0].home);

  // Wisconsin's 2026 NCAA tournament: lost the title game 12 days after it
  // won its regional.
  CHECK(parse_season_str(slurp("schedule_mchk_wis_2026_post.json"), 275, r));
  CHECK_EQ(recap_body(r, Sport::HOCKEY, "21-12-2", true), std::string("21-12-2\nlost NCAA National Championship"));
  CHECK_EQ(season_round("NCAA Men's Hockey Championship - Loveland Regional Semifinal", "Postseason"),
           std::string("NCAA Regional Semifinal"));
  CHECK_EQ(season_round("NCAA Men's Hockey Championship - Worcester Regional Final", "Postseason"),
           std::string("NCAA Regional Final"));
  CHECK_EQ(season_round("NCAA Men's Hockey Championship - Frozen Four", "Postseason"),
           std::string("NCAA Frozen Four"));
}

static void test_pre() {
  GameSnapshot p = event("event_mchk_pre.json", kYale);
  CHECK(p.state == GameState::PRE);
  CHECK(p.nhl.college && !p.nhl.playoffs);
  // ESPN spells Stonehill out on its events; the board takes the team
  // list's three letters, the way a logo's label fits them.
  CHECK_EQ(p.opp_abbr, std::string("STO"));
  CHECK_EQ(p.team_abbr, std::string("YALE"));
  CHECK_EQ(p.team_record, std::string("5-4-0"));
  CHECK_EQ(hockey_board_record(p.team_record, p.nhl.college), std::string("5-4-0"));
  CHECK_EQ(hockey_board_record("20-12-10", true), std::string("20-12-10"));  // no NHL points for ties
  CHECK_EQ(hockey_board_record("20-12-10"), std::string("50 pts"));
  CHECK_EQ(p.team_color, std::string(""));  // ESPN gives college hockey no colors
  // The final and coming-up cards, built from the day's list, are college too
  Final f;
  f.league = (uint8_t) League::MCHK;
  CHECK(final_snapshot(f).nhl.college);
  Pending up;
  up.league = (uint8_t) League::MCHK;
  CHECK(pending_snapshot(up).nhl.college);
  f.league = up.league = (uint8_t) League::NHL;
  CHECK(!final_snapshot(f).nhl.college && !pending_snapshot(up).nhl.college);
  // Those cards take the short name too, on the recorded game: ESPN's day
  // list spells Stonehill out as its event does.
  std::string day = "{\"events\":[" + slurp("event_mchk_pre.json") + "]}";
  LiveList live;
  PendingList later;
  CHECK(parse_live_games(day, live, nullptr, nullptr, &later));
  CHECK_EQ((int) later.size(), 1);
  if (later.size() == 1) {
    later[0].league = (uint8_t) League::MCHK;
    CHECK_EQ(later[0].home_abbr, std::string("STONEHILL"));
    GameSnapshot card = pending_snapshot(later[0]);
    CHECK_EQ(card.team_abbr, std::string("YALE"));
    CHECK_EQ(card.opp_abbr, std::string("STO"));
    CHECK_EQ(recap_matchup(later[0]), std::string("YALE at STO"));
  }
  FinalList finals;
  std::string finished = slurp("day_mchk_20261205.json");
  CHECK(parse_live_games(finished, live, nullptr, &finals));
  int stonehill = 0;
  for (const Final &x : finals) {
    if (x.home_id != kStonehill)
      continue;
    stonehill++;
    Final done = x;
    done.league = (uint8_t) League::MCHK;
    GameSnapshot card = final_snapshot(done);
    CHECK_EQ(card.team_abbr, std::string("YALE"));
    CHECK_EQ(card.opp_abbr, std::string("STO"));
    CHECK_EQ(card.team_score, 4);
    CHECK_EQ(card.opp_score, 5);
  }
  CHECK_EQ(stonehill, 1);
  GameSnapshot q = event("event_mchk_pre.json", kStonehill);
  CHECK_EQ(q.team_abbr, std::string("STO"));
  CHECK_EQ(q.opp_abbr, std::string("YALE"));

  // Notre Dame the morning of 1/2, hours before it hosts Stonehill: ESPN's
  // team and schedule documents spell the opponent out too. Each read takes
  // the team list's three letters, as the board does.
  Schedule next;
  CHECK(parse_team_str(slurp("team_mchk_nd.json"), next, League::MCHK));
  CHECK_EQ(next.event_id, std::string("401904969"));
  CHECK_EQ(next.opp_id, kStonehill);
  CHECK_EQ(next.opp_abbr, std::string("STO"));
  std::vector<Upcoming> ahead;
  CHECK(parse_upcoming_str(slurp("schedule_mchk_nd.json"), kNotreDame, 4, ahead, League::MCHK));
  CHECK_EQ((int) ahead.size(), 4);
  if (ahead.size() == 4) {
    CHECK_EQ(ahead[0].opp_id, kStonehill);
    CHECK_EQ(ahead[0].opp_abbr, std::string("STO"));
    CHECK_EQ(ahead[0].opp_name, std::string("Stonehill"));
    CHECK_EQ(ahead[1].opp_abbr, std::string("MICH"));  // a short one stays ESPN's
  }
  SeasonRead season;
  CHECK(parse_season_str(slurp("schedule_mchk_nd.json"), kNotreDame, season, League::MCHK));
  CHECK_EQ((int) season.wins, 1);  // the 3-0 win over Stonehill the night before
  CHECK_EQ((int) season.next.size(), 4);  // four are kept, of the five ahead
  if (season.next.size() == 4) {
    CHECK_EQ(season.next[0].opp, std::string("STO"));
    CHECK_EQ(season.next[1].opp, std::string("MICH"));
    struct tm kick {};
    kick.tm_wday = 6, kick.tm_mon = 0, kick.tm_mday = 2, kick.tm_hour = 15;  // Saturday 1/2, 3 PM Central
    CHECK_EQ(schedule_line(kick, season.next[0], true), std::string("Sat 1/2 vs STO 3P"));
    CHECK_EQ(schedule_line(kick, season.next[0], false), std::string("Sat 1/2\nSTO 3P"));
  }
  // The short name is college hockey's: the same documents read as another
  // league's keep ESPN's spelling, whatever team has that number there.
  CHECK(parse_team_str(slurp("team_mchk_nd.json"), next));
  CHECK_EQ(next.opp_abbr, std::string("STONEHILL"));
  CHECK(parse_upcoming_str(slurp("schedule_mchk_nd.json"), kNotreDame, 4, ahead));
  CHECK_EQ(ahead.empty() ? std::string() : ahead[0].opp_abbr, std::string("STONEHILL"));
  CHECK(parse_season_str(slurp("schedule_mchk_nd.json"), kNotreDame, season));
  CHECK_EQ(season.next.empty() ? std::string() : season.next[0].opp, std::string("STONEHILL"));

  // The NHL's events stay NHL.
  GameSnapshot nhl;
  CHECK(parse_event_str(slurp("event_nhl_live.json"), Sport::HOCKEY, 28, nhl));
  CHECK(nhl.valid && !nhl.nhl.college);
}

static void test_finals() {
  // FRST 1, NMI 1 on 11/21: tied after the 5-minute overtime. ESPN shows no
  // shootout: period 4, "Final/OT", neither side the winner.
  GameSnapshot t = event("event_mchk_tie.json", kFerrisSt);
  CHECK(t.state == GameState::POST && t.completed);
  CHECK(t.nhl.college);
  CHECK_EQ((int) t.period, 4);
  CHECK_EQ(t.team_score, 1);
  CHECK_EQ(t.opp_score, 1);
  CHECK(!t.team_winner);
  CHECK_EQ(status_text(t, TickerOptions(), ""), std::string("Final/OT | FRST 1-8-3 | NMI 6-7-1"));
  CHECK_EQ(ha_status_text(t, ""), std::string("Final | FRST 1, NMI 1"));
  std::vector<LineCol> cols = line_period_cols(t);
  CHECK_EQ((int) cols.size(), 5);
  CHECK_EQ(cols[3].head, std::string("OT"));
  CHECK_EQ(cols[3].a + "-" + cols[3].b, std::string("0-0"));
  // A tie splashes no winner, either way the board looks at it.
  GameSnapshot before = playing(t, 4, "0:01", "0:01 - OT");
  CHECK(hockey_splash(before, t, true, false).text.empty());
  CHECK(hockey_splash(before, t, true, true).text.empty());
  // ESPN's college summary has no leaders and an empty box score, so the
  // Game leaders card has nothing to show and stays off.
  GameLeaders gl;
  CHECK(parse_summary_str(slurp("summary_mchk_tie.json"), Sport::HOCKEY, kFerrisSt, "401904610", LeadersStage::FINAL, gl));
  CHECK(gl.valid && !gl.any());

  // UVM 2, UML 1 in overtime on 11/21.
  GameSnapshot o = event("event_mchk_ot.json", kVermont);
  CHECK(o.state == GameState::POST && o.team_winner);
  CHECK_EQ(status_text(o, TickerOptions(), "").substr(0, 8), std::string("Final/OT"));
  CHECK_EQ(hockey_splash(playing(o, 4, "1:10", "1:10 - OT"), o, true, false).text, std::string("UVM WINS!"));

  // DEN 4, MICH 3 in the Frozen Four, 4/9/26: period 5 is the second
  // overtime, never a shootout.
  GameSnapshot f = event("event_mchk_2ot.json", kMichigan);
  CHECK(f.nhl.college && f.nhl.playoffs);
  CHECK_EQ((int) f.period, 5);
  CHECK_EQ(status_text(f, TickerOptions(), "").substr(0, 9), std::string("Final/2OT"));
  CHECK_EQ(std::string(line_extra_name(f, 5)), std::string("OT"));
  CHECK_EQ(score_period(f), std::string("2OT"));

  // BC at UConn in the Hockey East semifinal, 3/20/26: a conference
  // tournament is still season type 2, but plays its overtime to a goal.
  GameSnapshot c = event("event_mchk_confot.json", kUConn);
  CHECK(c.nhl.college && !c.nhl.playoffs);
  CHECK(c.team_winner);
  CHECK_EQ((int) c.period, 4);
}

static void test_live_periods() {
  const GameSnapshot base = event("event_mchk_confot.json", kUConn);
  // The regulation periods read like the NHL's.
  CHECK_EQ(hockey_clock_text(playing(base, 2, "12:34", "12:34 - 2nd")), std::string("12:34 2nd"));
  CHECK_EQ(hockey_clock_text(playing(base, 4, "3:10", "3:10 - OT")), std::string("3:10 OT"));
  // A second overtime in a conference tournament (type 2): the NHL's
  // regular season would call period 5 the shootout.
  GameSnapshot ot2 = playing(base, 5, "14:02", "14:02 - 2OT");
  CHECK_EQ(hockey_clock_text(ot2), std::string("14:02 2OT"));
  CHECK_EQ(score_period(ot2), std::string("2OT"));
  CHECK_EQ(ha_period_name(ot2, 5), std::string("2nd overtime"));
  CHECK_EQ(ha_period_text(ot2), std::string("2nd overtime"));
  ot2.team_line_count = ot2.opp_line_count = 5;
  CHECK_EQ(std::string(line_extra_name(ot2, 5)), std::string("OT"));
  GameSnapshot nhl_so = ot2;
  nhl_so.nhl.college = false;
  CHECK_EQ(hockey_clock_text(nhl_so), std::string("SO"));
  CHECK_EQ(score_period(nhl_so), std::string("SO"));
  CHECK_EQ(ha_period_name(nhl_so, 5), std::string("shootout"));
  CHECK_EQ(std::string(line_extra_name(nhl_so, 5)), std::string("SO"));

  // A goal in a second overtime is a goal, and a hat trick counts.
  GameSnapshot prev = playing(base, 5, "15:00", "15:00 - 2OT");
  GameSnapshot cur = prev;
  cur.team_score++;
  CHECK_EQ(hockey_splash(prev, cur, true, false).text, std::string("GOAL!"));

  // Between periods: ESPN's words.
  GameSnapshot end2 = playing(base, 2, "0:00", "End of 2nd");
  CHECK_EQ(hockey_clock_text(end2), std::string("End of 2nd"));
  CHECK_EQ(ha_period_text(end2), std::string("End of 2nd"));
}

// MSU at OSU on 12/3/26, read live from ESPN's scoreboard: MSU won 4-3 in
// the regular season's 5-minute overtime.
static void test_live_game() {
  constexpr uint32_t kMichSt = 127;
  // The first intermission. ESPN keeps "End of 1st" and the clock at 0:00
  // the whole way through, with no last play and an empty situation.
  GameSnapshot e1 = event("event_mchk_live_end1.json", kMichSt);
  CHECK(e1.valid && e1.nhl.college && e1.state == GameState::IN);
  CHECK_EQ((int) e1.period, 1);
  CHECK_EQ(e1.last_play, std::string(""));
  CHECK_EQ(hockey_clock_text(e1), std::string("End of 1st"));
  CHECK_EQ(hockey_intermission_text(e1), std::string("End of 1st"));
  CHECK_EQ(e1.team_record + " " + e1.opp_record, std::string("7-4-1 5-9-0"));
  // ESPN moves to "20:00 - 2nd" only at the faceoff, and that's the period
  // under way, not the end of an intermission.
  GameSnapshot p2 = event("event_mchk_live_2nd.json", kMichSt);
  CHECK_EQ((int) p2.period, 2);
  CHECK(!hockey_late_intermission(p2));
  CHECK_EQ(hockey_intermission_text(p2), std::string(""));
  CHECK_EQ(hockey_clock_text(p2), std::string("20:00 2nd"));
  // Overtime, 3-3 with 18 seconds left.
  GameSnapshot ot = event("event_mchk_live_ot.json", kMichSt);
  CHECK_EQ((int) ot.period, 4);
  CHECK_EQ(hockey_clock_text(ot), std::string("0:18 OT"));
  CHECK_EQ(ot.team_score, 3);
  CHECK_EQ(ot.opp_score, 3);
  // The winner: ESPN shows "End of OT" with MSU's goal for a minute before
  // the final.
  GameSnapshot goal = event("event_mchk_live_otgoal.json", kMichSt);
  CHECK(goal.state == GameState::IN);
  CHECK_EQ(goal.team_score, 4);
  CHECK_EQ(hockey_clock_text(goal), std::string("End of OT"));
  CHECK_EQ(hockey_splash(ot, goal, true, false).text, std::string("GOAL!"));
  GameSnapshot fin = event("event_mchk_live_final.json", kMichSt);
  CHECK(fin.state == GameState::POST && fin.completed && fin.team_winner);
  CHECK_EQ((int) fin.period, 4);
  CHECK_EQ(status_text(fin, TickerOptions(), ""), std::string("Final/OT | #9 MSU 8-4-1 | OSU 5-10-0"));
  CHECK_EQ(hockey_splash(goal, fin, true, false).text, std::string("MSU WINS!"));
  CHECK_EQ(score_period(fin), std::string("OT"));
}

int main() {
  test_league();
  test_team_and_season();
  test_pre();
  test_finals();
  test_live_periods();
  test_live_game();
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
