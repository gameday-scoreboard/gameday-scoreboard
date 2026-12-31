// Host tests for the PWHL and women's college hockey on the NHL's board
// (sport_hockey.cpp and the hockey rules other files keep), on recorded ESPN
// documents. Both leagues are switched off in league_switches.h; a league's
// checks run only in a build that has it. Build with `make` in tests/.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ArduinoJson.h"
#include "celeb_hockey.h"
#include "ha_events.h"
#include "hockey_colors.h"
#include "line_score.h"
#include "recap.h"
#include "score_log.h"
#include "score_strip.h"
#include "season.h"
#include "set_request.h"

using namespace espn;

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
[[maybe_unused]] static void show(const std::string &s) { printf("  [%s]\n", s.c_str()); }
[[maybe_unused]] static void show(int64_t v) { printf("  [%lld]\n", (long long) v); }

#if LEAGUE_PWHL() || LEAGUE_WCHK()
using espn::detail::line_extra_name;
using espn::detail::score_period;

static std::string slurp(const std::string &path) {
  std::ifstream f("fixtures/" + path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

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

// With no plays and no shots from ESPN there is nothing for the row under
// the clock, and an empty line is not a line.
static void check_empty_row(const GameSnapshot &g) {
  CHECK_EQ((int) g.nhl.team_shots, -1);
  CHECK_EQ((int) g.nhl.opp_shots, -1);
  CHECK_EQ(g.last_play, std::string(""));
  GoalHolds holds;
  holds.update(g);
  CHECK(holds.find(g.event_id) == nullptr);
  CHECK_EQ(hockey_situation(g, holds.find(g.event_id)), std::string(""));
}

// How far a color stands out from a black panel, as WCAG measures contrast.
static double contrast(uint32_t rgb) {
  double lum = 0;
  const double part[] = {0.2126, 0.7152, 0.0722};
  for (int i = 0; i < 3; i++) {
    const double v = ((rgb >> (16 - 8 * i)) & 0xFF) / 255.0;
    lum += part[i] * (v <= 0.03928 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4));
  }
  return (lum + 0.05) / 0.05;
}

static void test_colors(League league, int teams) {
  int n = 0;
  for (const Team &t : kTeams) {
    if (t.league != league)
      continue;
    n++;
    const uint32_t rgb = hockey_color(league, t.espn_id);
    char hex[8];
    snprintf(hex, sizeof(hex), "%06X", (unsigned) (rgb & 0xFFFFFF));
    const uint32_t drawn = strip_rgb(hex);  // as the ticker and the abbreviations lift it
    if (rgb == 0 || drawn == 0xFFFFFF || contrast(drawn) < 2.5)
      printf("  %s %s: %.2f\n", t.name, hex, contrast(drawn));
    CHECK(rgb != 0 && drawn != 0xFFFFFF && contrast(drawn) >= 2.5);
    std::string color;
    fill_hockey_color(league, t.espn_id, color);
    CHECK_EQ(color, std::string(hex));
  }
  CHECK_EQ(n, teams);
  CHECK_EQ((int64_t) hockey_color(league, 1), (int64_t) 0);
  std::string espn = "112233";  // a color ESPN sends stays
  fill_hockey_color(league, 135280, espn);
  CHECK_EQ(espn, std::string("112233"));
  std::string none;
  fill_hockey_color(League::NHL, 135280, none);  // no other league takes one
  CHECK_EQ(none, std::string(""));
}
#endif

#if LEAGUE_PWHL()
constexpr uint32_t kOttawa = 135280, kDetroit = 135287, kToronto = 135285, kMontreal = 135282;

static void test_pwhl_league() {
  const LeagueInfo *l = league_by_key("pwhl");
  CHECK(l != nullptr && l->league == League::PWHL && l->sport == Sport::HOCKEY && l->logo_by_id && l->season_list);
  CHECK_EQ((int) League::PWHL, 25);  // saved on panels: never renumbered
  CHECK_EQ(league_live_name(League::PWHL), std::string("PWHL"));
  CHECK(!college_hockey(League::PWHL));
  const std::string base = "https://site.api.espn.com/apis/site/v2/sports/hockey/pwhl";
  CHECK_EQ(team_url(League::PWHL, kOttawa), base + "/teams/135280");
  CHECK_EQ(event_url(League::PWHL, "401935397"), base + "/scoreboard/401935397");
  // The logo a game names, so the cache holds one copy.
  const GameSnapshot p = event("event_pwhl_pre.json", kOttawa);
  CHECK_EQ(team_logo_url(League::PWHL, kOttawa, "OTT"), p.team_logo);
  for (const Team &t : kTeams)
    if (t.league == League::PWHL && t.espn_id == 135286)
      CHECK_EQ(team_option(t), std::string("PWHL: San Jose Sea Lions"));
  SetOp op;
  CHECK(parse_set("favs", "pwhl:135280,nhl:25", op, 16));
  CHECK_EQ((int) op.teams.size(), 2);
}

static void test_pwhl_record() {
  // Regulation wins, overtime wins, overtime losses, regulation losses:
  // 3, 2, 1 and 0 points. Ottawa's 2025-26, 44 points in the table.
  CHECK_EQ(pwhl_board_record("0-3-1-2"), std::string("0-3-1-2"));
  CHECK_EQ(pwhl_board_record("9-8-1-12"), std::string("44 pts"));
  CHECK_EQ(pwhl_board_record("16-6-2-6"), std::string("62 pts"));
  CHECK_EQ(pwhl_board_record("21-12-2"), std::string("21-12-2"));
  CHECK_EQ(pwhl_board_record(""), std::string(""));
  // Between periods the clock's "End of 2nd" leaves no room for seven.
  CHECK_EQ(pwhl_board_record("2-0-1-0", true), std::string("7 pts"));
  CHECK_EQ(pwhl_board_record("0-2-1-2", true), std::string("5 pts"));
  CHECK_EQ(pwhl_board_record("", true), std::string(""));
  for (const char *odd : {"21-12-2", "1-2-3-4-5", "1-2--3-4", "1068893704-1-1-1", "9-8-1-"})
    CHECK_EQ(pwhl_board_record(odd, true), std::string(odd));

  // Ottawa's 2025-26 schedule, every game in it: the record comes out as
  // ESPN's games wrote it at the end of the season.
  SeasonRead r;
  CHECK(parse_season_str(slurp("schedule_pwhl_ott_2026.json"), kOttawa, r));
  r.pwhl = true;
  CHECK_EQ(season_record(r, Sport::HOCKEY, ""), std::string("9-8-1-12"));
  CHECK_EQ(recap_body(r, Sport::HOCKEY, ""), std::string("9-8-1-12\nlost in the playoffs"));
  CHECK_EQ(recap_header("OTT", r.year), std::string("OTT 2026"));

  // ESPN's team document counts regulation wins and losses only (0-3-1-2).
  Schedule s;
  CHECK(parse_team_str(slurp("team_pwhl_ott.json"), s));
  CHECK_EQ(s.event_id, std::string("401935190"));
  CHECK_EQ(s.opp_abbr, std::string("MTL"));
  CHECK_EQ(s.team_record, std::string("0-2"));
}

// DET at OTT, 12/23/26, as the panel would have read it: ESPN's scoreboard
// was saved once a minute.
static void test_pwhl_live_game() {
  GameSnapshot pre = event("event_pwhl_pre.json", kOttawa);
  CHECK(pre.state == GameState::PRE && pre.nhl.pwhl && !pre.nhl.college && !pre.nhl.playoffs);
  CHECK_EQ(pre.team_record + " " + pre.opp_record, std::string("0-2-1-2 2-0-1-0"));
  CHECK_EQ(pre.team_color + " " + pre.opp_color, std::string("A51B2F C02B2D"));

  GameSnapshot p2 = event("event_pwhl_live_2nd.json", kOttawa);
  CHECK(p2.state == GameState::IN);
  CHECK_EQ(hockey_clock_text(p2), std::string("12:29 2nd"));
  CHECK_EQ(p2.team_score, 2);
  CHECK_EQ(p2.opp_score, 0);
  check_empty_row(p2);
  TickerOptions o;
  o.clock = false;  // as the board's ticker has it: the clock has its own row
  CHECK_EQ(status_text(p2, o, ""), std::string("12:29 - 2nd"));

  // The second intermission, with a goal ESPN counted a minute after it
  // ended the period.
  GameSnapshot e2 = event("event_pwhl_live_end2.json", kOttawa);
  CHECK_EQ(hockey_clock_text(e2), std::string("End of 2nd"));
  CHECK_EQ(e2.opp_score, 1);
  check_empty_row(e2);

  // Detroit tied it with two goals ESPN counted in one read.
  GameSnapshot e3 = event("event_pwhl_live_end3.json", kOttawa);
  CHECK_EQ(hockey_clock_text(e3), std::string("End of 3rd"));
  CHECK_EQ(e3.team_score, 3);
  CHECK_EQ(e3.opp_score, 3);

  GameSnapshot ot = event("event_pwhl_live_ot.json", kOttawa);
  CHECK_EQ(hockey_clock_text(ot), std::string("1:40 OT"));
  CHECK_EQ(score_period(ot), std::string("OT"));
  CHECK_EQ(ha_period_text(ot), std::string("overtime"));
  check_empty_row(ot);

  // "Final/OT" at 3-3, two minutes later and for up to a quarter hour: the
  // game stays on, with no winner told yet.
  const int64_t read_at = parse_iso8601_z("2026-12-24T02:51Z");
  GameSnapshot level = event("event_pwhl_live_level.json", kOttawa);
  CHECK(level.state == GameState::POST && level.completed);
  CHECK_EQ(level.team_score, level.opp_score);
  pwhl_hold_level(level, read_at);
  CHECK(level.state == GameState::IN && !level.completed);
  CHECK_EQ(hockey_clock_text(level), std::string("Final/OT"));
  CHECK(hockey_splash(ot, level, true, false).text.empty());
  check_empty_row(level);

  // Then the goal: Ottawa's win, once.
  GameSnapshot fin = event("event_pwhl_live_final.json", kOttawa);
  pwhl_hold_level(fin, read_at + 15 * 60);
  CHECK(fin.state == GameState::POST && fin.completed && fin.team_winner);
  CHECK_EQ(hockey_splash(level, fin, true, false).text, std::string("OTT WINS!"));
  CHECK_EQ(hockey_splash(level, event("event_pwhl_live_final.json", kDetroit), true, false).text, std::string(""));
  CHECK_EQ(status_text(fin, o, ""), std::string("Final/OT | OTT 0-2-1-2 | DET 2-0-1-0"));

  // A game that never gets its goal is over 4 hours after its start.
  GameSnapshot late = event("event_pwhl_live_level.json", kOttawa);
  pwhl_hold_level(late, late.kickoff_epoch + 4 * 3600);
  CHECK(late.state == GameState::POST && late.completed);
  // Nothing else is held: a college tie, or the PWHL's own postponed game.
  GameSnapshot tie = event("event_mchk_tie.json", 2222);
  pwhl_hold_level(tie, tie.kickoff_epoch + 3600);
  CHECK(tie.state == GameState::POST && tie.completed);
  GameSnapshot off = event("event_pwhl_live_level.json", kOttawa);
  off.completed = false;
  pwhl_hold_level(off, read_at);
  CHECK(off.state == GameState::POST);
}

// The same night on the day's list: the finals rotation, Live games and the
// ticker's other scores.
static void test_pwhl_day() {
  LiveList live;
  FinalList finals;
  PendingList pending;
  int64_t next = 0;
  std::string json = slurp("day_pwhl_20261223_level.json");
  CHECK(parse_live_games(json, live, &next, &finals, &pending));
  CHECK_EQ((int) live.size(), 1);  // the level "Final/OT", still on
  CHECK_EQ(live[0].event_id, std::string("401935397"));
  CHECK(finals.empty());
  CHECK_EQ((int) pending.size(), 1);
  pending[0].league = (uint8_t) League::PWHL;  // as the scan's caller sets it
  const GameSnapshot later = pending_snapshot(pending[0]);
  CHECK(later.nhl.pwhl);
  CHECK_EQ(later.team_abbr + " " + later.opp_abbr, std::string("BOS SEA"));
  CHECK_EQ(later.team_color + " " + later.opp_color, std::string("B5E3D8 8CB7C9"));
  LiveList lean;
  CHECK(parse_live_games(json, lean) && lean.size() == 1);
  StripList strip;
  CHECK(parse_strip_day(json, (uint8_t) League::PWHL, strip));
  CHECK_EQ((int) strip.size(), 2);
  CHECK(strip[0].state == StripState::LIVE && strip[1].state == StripState::LATER);
  CHECK_EQ((int64_t) strip[0].home_rgb, (int64_t) strip_rgb("A51B2F"));

  // The lists let go of it when the board does, 4 hours after its start: a
  // goal that never lands doesn't keep it live all night.
  const int64_t over = strip[0].kickoff + 4 * 3600;
  for (int64_t now : {over - 1, over}) {
    const bool on = now < over;
    live.clear(), finals.clear(), pending.clear(), strip.clear();
    CHECK(parse_live_games(json, live, &next, &finals, &pending, nullptr, nullptr, 0, nullptr, false, now));
    CHECK_EQ((int) live.size(), on ? 1 : 0);
    CHECK_EQ((int) finals.size(), on ? 0 : 1);
    CHECK(parse_strip_day(json, (uint8_t) League::PWHL, strip, now));
    CHECK(strip.size() == 2 && strip[0].state == (on ? StripState::LIVE : StripState::FINAL));
  }
  // A period no game gets to adds no overtimes to those 4 hours.
  JsonDocument wild;
  deserializeJson(wild, json);
  for (JsonObject ev : wild["events"].as<JsonArray>())
    if (ev["id"] == "401935397")
      ev["status"]["period"] = 20000;
  std::string wild_json;
  serializeJson(wild, wild_json);
  live.clear();
  CHECK(parse_live_games(wild_json, live, &next, &finals, &pending, nullptr, nullptr, 0, nullptr, false, over));
  CHECK(live.empty());

  json = slurp("day_pwhl_20261223.json");
  live.clear(), finals.clear(), pending.clear(), strip.clear();
  CHECK(parse_live_games(json, live, &next, &finals, &pending));
  CHECK(live.empty() && pending.empty());
  CHECK_EQ((int) finals.size(), 2);
  finals[0].league = (uint8_t) League::PWHL;
  const GameSnapshot f = final_snapshot(finals[0]);
  CHECK(f.nhl.pwhl && !f.nhl.college);
  CHECK_EQ(f.team_abbr + " " + f.team_record + ", " + f.opp_abbr + " " + f.opp_record,
           std::string("DET 2-0-2-0, OTT 0-3-1-2"));
  CHECK_EQ(f.team_color + " " + f.opp_color, std::string("C02B2D A51B2F"));
  CHECK(parse_strip_day(json, (uint8_t) League::PWHL, strip));
  CHECK(strip.size() == 2 && strip[0].state == StripState::FINAL);
  CHECK_EQ(std::string(strip[0].status), std::string("Final/OT"));
}

static void test_pwhl_finals() {
  // BOS at TOR on 12/12/26, 2-1 in a shootout: the winner's extra goal is
  // in the score, and period 5 is the shootout, as the NHL's.
  GameSnapshot so = event("event_pwhl_final_so.json", kToronto);
  CHECK_EQ((int) so.period, 5);
  CHECK_EQ(so.team_score, 1);
  CHECK_EQ(so.opp_score, 2);
  CHECK_EQ(status_text(so, TickerOptions(), "").substr(0, 8), std::string("Final/SO"));
  CHECK_EQ(std::string(line_extra_name(so, 5)), std::string("SO"));
  GameSnapshot live = playing(so, 5, "0:00", "SO");
  live.opp_score = 1;
  CHECK_EQ(hockey_clock_text(live), std::string("SO"));
  CHECK_EQ(ha_period_name(live, 5), std::string("shootout"));
  CHECK_EQ(hockey_splash(live, so, true, true).text, std::string("BOS WINS!"));

  // MIN at MTL on 5/5/26, the playoffs: 20-minute overtimes to a goal.
  GameSnapshot ot3 = event("event_pwhl_final_3ot.json", kMontreal);
  CHECK(ot3.nhl.playoffs && ot3.nhl.pwhl && ot3.team_winner);
  CHECK_EQ((int) ot3.period, 6);
  CHECK_EQ(status_text(ot3, TickerOptions(), "").substr(0, 9), std::string("Final/3OT"));
  CHECK_EQ(hockey_clock_text(playing(ot3, 6, "10:28", "10:28 - 3OT")), std::string("10:28 3OT"));
  // Its last goal gets the same wait, and more for each overtime before it.
  ot3.opp_score = ot3.team_score;
  pwhl_hold_level(ot3, ot3.kickoff_epoch + 5 * 3600);
  CHECK(ot3.state == GameState::IN);
}
#endif

#if LEAGUE_WCHK()
constexpr uint32_t kBC = 103, kUNH = 160, kNortheastern = 111, kWisconsin = 275, kRPI = 2528, kMankato = 24059;

static void test_wchk_league() {
  const LeagueInfo *l = league_by_key("wchk");
  CHECK(l != nullptr && l->league == League::WCHK && l->sport == Sport::HOCKEY && l->logo_by_id && l->season_list);
  CHECK_EQ((int) League::WCHK, 26);  // saved on panels: never renumbered
  CHECK_EQ(league_live_name(League::WCHK), std::string("women's college hockey"));
  CHECK(college_hockey(League::WCHK));
  const std::string base = "https://site.api.espn.com/apis/site/v2/sports/hockey/womens-college-hockey";
  CHECK_EQ(team_url(League::WCHK, kBC), base + "/teams/103");
  CHECK_EQ(scan_url(League::WCHK, parse_iso8601_z("2026-10-09T22:15Z")), base + "/scoreboard?dates=20261009");
  CHECK_EQ(team_logo_url(League::WCHK, kBC, "BC"), event("event_wchk_pre.json", kBC).team_logo);

  // Division I only: the 45 schools of ESPN's standings. Its team list also
  // has two schools with no Division I team and two rows of schools listed twice.
  for (const Team &t : kTeams) {
    if (t.league != League::WCHK)
      continue;
    CHECK(t.espn_id != 155 && t.espn_id != 315 && t.espn_id != 2364 && t.espn_id != 127963);
    CHECK(std::string(t.abbr).size() <= 5);
    if (t.espn_id == kWisconsin)
      CHECK_EQ(team_option(t), std::string("NCAAWH: Wisconsin Badgers"));
  }
  SetOp op;
  CHECK(parse_set("live", "wchk,nhl", op, 16));
}

static void test_wchk_season() {
  Schedule s;
  CHECK(parse_team_str(slurp("team_wchk_msu.json"), s));
  CHECK_EQ(s.event_id, std::string("401903794"));
  CHECK_EQ(s.team_record, std::string("6-12-1"));

  // RPI's 2025-26. ESPN closed both games with Union without a score, "Final"
  // 0-0 at period 0: no tie, and no game to count.
  SeasonRead r;
  CHECK(parse_season_str(slurp("schedule_wchk_rpi_2026.json"), kRPI, r));
  CHECK_EQ(recap_body(r, Sport::HOCKEY, "", college_hockey(League::WCHK)), std::string("7-26-0"));

  // Wisconsin won the 2026 title 14 days after its first game of the
  // tournament.
  CHECK(parse_season_str(slurp("schedule_wchk_wis_2026_post.json"), kWisconsin, r));
  CHECK_EQ(recap_body(r, Sport::HOCKEY, "35-4-2", true), std::string("35-4-2\nwon NCAA Championship"));
  CHECK_EQ(season_round("NCAA Women's Ice Hockey Championship - Frozen Four", "Postseason"),
           std::string("NCAA Frozen Four"));
  CHECK_EQ(season_round("NCAA Women's Ice Hockey Championship - 1st Round", "Postseason"),
           std::string("NCAA 1st Round"));
}

static void test_wchk_games() {
  GameSnapshot p = event("event_wchk_pre.json", kBC);
  CHECK(p.state == GameState::PRE && p.nhl.college && !p.nhl.playoffs && !p.nhl.college_so);
  CHECK_EQ(p.team_record + " " + p.opp_record, std::string("8-10-0 4-14-0"));
  CHECK_EQ(hockey_board_record("20-12-10", p.nhl.college), std::string("20-12-10"));  // no points for ties
  CHECK_EQ(p.team_color + " " + p.opp_color, std::string("8C2232 004D44"));

  // BU at UNH on 10/9/26: level after overtime, then a conference shootout.
  // The result stays a tie, and ESPN's score stays 4-4.
  GameSnapshot so = event("event_wchk_so.json", kUNH);
  CHECK_EQ((int) so.period, 5);
  CHECK(so.nhl.college && so.nhl.college_so && !so.team_winner);
  CHECK_EQ(so.team_score, so.opp_score);
  CHECK_EQ(status_text(so, TickerOptions(), ""), std::string("Final/SO | UNH 2-2-1 | BU 0-2-1"));
  CHECK_EQ(std::string(line_extra_name(so, 5)), std::string("SO"));
  CHECK_EQ(score_period(so), std::string("SO"));
  CHECK(hockey_splash(playing(so, 5, "0:00", "SO"), so, true, true).text.empty());

  // BU at Northeastern on 2/28/26, a conference quarterfinal (still season
  // type 2): period 5 is a second overtime.
  GameSnapshot ot2 = event("event_wchk_conf2ot.json", kNortheastern);
  CHECK(ot2.nhl.college && !ot2.nhl.college_so && ot2.team_winner);
  CHECK_EQ((int) ot2.period, 5);
  CHECK_EQ(std::string(line_extra_name(ot2, 5)), std::string("OT"));
  CHECK_EQ(score_period(ot2), std::string("2OT"));
  CHECK_EQ(hockey_clock_text(playing(ot2, 5, "14:02", "14:02 - 2OT")), std::string("14:02 2OT"));
  CHECK_EQ(ha_period_name(ot2, 5), std::string("2nd overtime"));

  // The 2026 title game, WIS 3-2 over Ohio State.
  GameSnapshot title = event("event_wchk_title.json", kWisconsin);
  CHECK(title.nhl.college && title.nhl.playoffs && title.team_winner);
  CHECK_EQ(title.team_rank, 2);

  // No women's game has been read live: a period under way by hand, in the
  // men's words (event_mchk_live_*).
  GameSnapshot live = playing(title, 2, "12:34", "12:34 - 2nd");
  CHECK_EQ(hockey_clock_text(live), std::string("12:34 2nd"));
  check_empty_row(event("event_wchk_so.json", kUNH));
}

static void test_wchk_day() {
  LiveList live;
  FinalList finals;
  PendingList pending;
  int64_t next = 0;
  const std::string json = slurp("day_wchk_20261009.json");
  CHECK(parse_live_games(json, live, &next, &finals, &pending));
  CHECK_EQ((int) finals.size(), 16);
  int shootouts = 0;
  for (Final &f : finals) {
    f.league = (uint8_t) League::WCHK;
    const GameSnapshot g = final_snapshot(f);
    CHECK(g.nhl.college);
    CHECK(g.team_color.size() == 6 && g.opp_color.size() == 6);
    shootouts += f.detail == "Final/SO";
  }
  CHECK(shootouts >= 1);
  StripList strip;
  CHECK(parse_strip_day(json, (uint8_t) League::WCHK, strip));
  CHECK_EQ((int) strip.size(), 16);
  for (const StripGame &g : strip)
    CHECK(g.away_rgb != 0xFFFFFF && g.home_rgb != 0xFFFFFF);
}
#endif

int main() {
#if LEAGUE_PWHL()
  test_colors(League::PWHL, 12);
  test_pwhl_league();
  test_pwhl_record();
  test_pwhl_live_game();
  test_pwhl_day();
  test_pwhl_finals();
#else
  CHECK(league_by_key("pwhl") == nullptr);
#endif
#if LEAGUE_WCHK()
  test_colors(League::WCHK, 45);
  test_wchk_league();
  test_wchk_season();
  test_wchk_games();
  test_wchk_day();
#else
  CHECK(league_by_key("wchk") == nullptr);
#endif
  // Neither joins the leagues a panel with nothing picked reads.
  for (League l : no_team_leagues())
    CHECK((int) l != 25 && (int) l != 26);
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
