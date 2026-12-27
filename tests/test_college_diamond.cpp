// Host tests for college baseball and college softball on MLB's board
// (sport_baseball.cpp and the baseball rules other files keep), on recorded
// ESPN documents. Softball plays seven innings, both sports have a run rule
// and doubleheaders, a called game can stand as a tie, and ESPN gives these
// schools team ids of their own. Build with `make` in tests/.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ArduinoJson.h"
#include "best_game.h"
#include "celeb_baseball.h"
#include "celebrate.h"
#include "game_leaders.h"
#include "ha_events.h"
#include "line_score.h"
#include "recap.h"
#include "score_log.h"
#include "set_request.h"

#if LEAGUE_CBASE() && LEAGUE_CSOFT()

using namespace espn;
using espn::detail::baseball_score_play;
using espn::detail::line_inning_cols;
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

// Baseball's team ids, then softball's: Texas is 251 in every other college league.
constexpr uint32_t kUNC = 96, kOU = 112, kEKU = 348, kTexas = 126, kDuke = 93, kMiss = 92, kECU = 94, kHawaii = 79;
constexpr uint32_t kNeb = 511, kArk = 470, kTexTech = 613, kTexasSoft = 538, kUCF = 572;

static GameSnapshot event(const char *file, uint32_t team) {
  GameSnapshot s;
  CHECK(parse_event_str(slurp(file), Sport::BASEBALL, team, s));
  return s;
}

// A game under way, by hand, from a recorded read.
static GameSnapshot playing(GameSnapshot g, int inning, Half half, int ours, int theirs) {
  g.state = GameState::IN;
  g.completed = false;
  g.period = (uint8_t) inning;
  g.mlb.half = half;
  g.team_score = ours;
  g.opp_score = theirs;
  return g;
}

static std::string school_logo(int n) {
  return "https://a.espncdn.com/combiner/i?img=/i/teamlogos/ncaa/500-dark/" + std::to_string(n) + ".png&w=64&h=64";
}

static void test_leagues() {
  struct {
    League league;
    const char *key, *prefix, *path, *word;
    int number, teams;
    uint32_t texas;
  } rows[] = {
      {League::CBASE, "cbase", "NCAABSB", "college-baseball", "college baseball", 27, 309, kTexas},
      {League::CSOFT, "csoft", "NCAASB", "college-softball", "college softball", 28, 308, kTexasSoft},
  };
  for (const auto &r : rows) {
    const LeagueInfo *l = league_by_key(r.key);
    CHECK(l != nullptr && l->league == r.league && l->sport == Sport::BASEBALL && l->logo_by_id);
    CHECK_EQ((int) r.league, r.number);  // saved on panels: never renumbered
    CHECK_EQ(std::string(l->prefix), std::string(r.prefix));
    CHECK_EQ(std::string(league_path(r.league)), std::string(r.path));
    CHECK_EQ(league_live_name(r.league), std::string(r.word));
    const std::string base = std::string("https://site.api.espn.com/apis/site/v2/sports/baseball/") + r.path;
    CHECK_EQ(team_url(r.league, r.texas), base + "/teams/" + std::to_string(r.texas));
    CHECK_EQ(event_url(r.league, "401874453"), base + "/scoreboard/401874453");
    CHECK_EQ(scan_url(r.league, parse_iso8601_z("2026-06-13T18:00Z")), base + "/scoreboard?dates=20260613");
    CHECK(league_bit32(r.league) == (LeagueMask) 1 << r.number);
    CHECK_EQ(team_logo_url(r.league, r.texas, "TEX"), school_logo(251));
    // Not on the panel's list: no number to look a file up by.
    CHECK_EQ(team_logo_url(r.league, 129759, ""), std::string(""));

    int n = 0;
    for (const auto &t : kTeams) {
      if (t.league != r.league)
        continue;
      n++;
      CHECK(t.group != 0 && strlen(t.abbr) >= 2 && strlen(t.abbr) <= 4);
      if (t.espn_id == r.texas)
        CHECK_EQ(team_option(t), std::string(r.prefix) + ": Texas Longhorns");
    }
    CHECK_EQ(n, r.teams);
  }

  SetOp op;
  CHECK(parse_set("favs", "cbase:126,csoft:538,mlb:19", op, 16));
  CHECK_EQ((int) op.teams.size(), 3);
  CHECK(parse_set("live", "cbase,csoft", op, 16));
  CHECK(op.mask == ((LeagueMask) 1 << 27 | (LeagueMask) 1 << 28));
}

// The notes ESPN put on the 2026 season's games, as it wrote them.
static void test_names() {
  struct {
    const char *note, *name, *card;
  } notes[] = {
      {"NCAA Baseball Championship - Athens Regional", "NCAA Athens Regional", "NCAA Athens Regional"},
      {"NCAA Baseball Championship - Athens Regional - Elimination Game", "NCAA Athens Regional - Elimination Game",
       "NCAA Athens Regional"},
      {"NCAA Baseball Championship - Athens Regional - Georgia advances to Super Regional", "NCAA Athens Regional",
       "NCAA Athens Regional"},
      {"NCAA Baseball Championship - Atlanta Regional Rescheduled from 5/29", "NCAA Atlanta Regional",
       "NCAA Atlanta Regional"},
      {"NCAA Baseball Championship - Athens Super Regional - Game 1", "NCAA Athens Super Regional - Game 1",
       "NCAA Athens Super Regional"},
      {"NCAA Baseball Championship - Los Angeles Super Regional - Game 2",
       "NCAA Los Angeles Super Regional - Game 2", "NCAA Super Regional"},
      {"NCAA Softball Championship - Knoxville Regional  - Elimination Game",
       "NCAA Knoxville Regional - Elimination Game", "NCAA Knoxville Regional"},
      {"NCAA Softball Championship - Gainesville Regional -  Florida advances to Super Regional",
       "NCAA Gainesville Regional", "NCAA Gainesville Regional"},
      {"NCAA Softball Championship - College Station Regional", "NCAA College Station Regional", "NCAA Regional"},
      {"Men's College World Series - Double Elimination Round", "Men's College World Series - Double Elimination Round",
       "Men's College World Series"},
      {"Men's College World Series - Oklahoma advances to Championship Series", "Men's College World Series",
       "Men's College World Series"},
      {"Men's College World Series Championship Final - Game 1",
       "Men's College World Series Championship Final - Game 1", "Men's College World Series"},
      {"Women's College World Series -  Texas advances to Championship Finals", "Women's College World Series",
       "Women's College World Series"},
      {"Women's College World Series Championship Finals - Game 2",
       "Women's College World Series Championship Finals - Game 2", "Women's College World Series"},
      {"ACC Tournament - Championship", "ACC Tournament - Championship", "ACC Tournament"},
      {"Big Ten Tournament - Semifinal", "Big Ten Tournament - Semifinal", "Big Ten Tournament"},
      {"Amegy Bank College Baseball Series", "Amegy Bank College Baseball Series", "Amegy Bank College Baseball"},
      {"", "", ""},
  };
  for (const auto &n : notes) {
    CHECK_EQ(diamond_game_name(n.note), std::string(n.name));
    CHECK_EQ(diamond_round(n.note), std::string(n.card));
    CHECK(diamond_round(n.note).size() <= kTourneyRoundMax);
  }
}

static void test_next_game() {
  // The team reads name the next game and nothing else.
  Schedule s;
  CHECK(parse_team_str(slurp("team_cbase_tex.json"), s));
  CHECK_EQ(s.event_id, std::string("401939632"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2027-02-20T01:00Z"));
  CHECK(parse_team_str(slurp("team_csoft_tex.json"), s));
  CHECK_EQ(s.event_id, std::string("401948397"));
  // An opponent sent with no letters has them before its game is read.
  std::string small = slurp("team_cbase_tex.json");
  const std::string clem = R"({"abbreviation":"CLEM"})";
  const size_t at = small.find(clem);
  CHECK(at != std::string::npos);
  if (at != std::string::npos)
    small.replace(at, clem.size(), R"({"location":"Kentucky State"})");
  CHECK(parse_team_str(small, s));
  CHECK_EQ(s.opp_abbr, std::string("KENS"));

  GameSnapshot p = event("event_cbase_pre.json", kECU);
  CHECK(p.state == GameState::PRE && p.mlb.college);
  CHECK_EQ(p.team_abbr + " " + p.opp_abbr, std::string("ECU M-OH"));
  CHECK_EQ(p.team_logo, school_logo(151));
  CHECK_EQ(p.opp_logo, school_logo(193));
  CHECK_EQ(baseball_status_text(p, TickerOptions(), "Fri 12:00 PM").substr(0, 12), std::string("Fri 12:00 PM"));
  // The first pitch ESPN hasn't set: midnight Eastern, marked as no time.
  GameSnapshot tbd = event("event_cbase_pre_tbd.json", 441);
  CHECK(tbd.state == GameState::PRE && tbd.time_tbd);
  // Softball's first game of 2027.
  GameSnapshot soft = event("event_csoft_pre.json", 559);
  CHECK(soft.valid && soft.mlb.college && soft.state == GameState::PRE);
  CHECK_EQ((int) soft.mlb.innings, 7);
  CHECK_EQ((int) p.mlb.innings, 9);
}

static void test_finals() {
  const TickerOptions o;
  // OU 13, UNC 2 in the last game of the 2026 Men's College World Series.
  GameSnapshot f = event("event_cbase_final.json", kUNC);
  CHECK(f.state == GameState::POST && f.completed && !f.team_winner);
  CHECK_EQ((int) f.mlb.innings, 9);
  CHECK_EQ((int) f.team_rank, 5);
  CHECK_EQ(f.team_logo, school_logo(153));
  CHECK_EQ(f.opp_logo, school_logo(201));
  CHECK_EQ(status_text(f, o, ""),
           std::string("Final | Men's College World Series Championship Final - Game 3 | UNC 10 H 1 E, OU 14 H 1 E | "
                       "OU wins series 2-1"));
  // TEX beat TTU for the 2026 Women's College World Series.
  GameSnapshot w = event("event_csoft_final.json", kTexasSoft);
  CHECK(w.team_winner && w.mlb.college);
  CHECK_EQ((int) w.mlb.innings, 7);
  CHECK_EQ(status_text(w, o, ""),
           std::string("Final | Women's College World Series Championship Finals - Game 2 | TEX 8 H 0 E, TTU 4 H 1 E | "
                       "TEX wins series 2-0"));
  std::vector<LineCol> cols = line_inning_cols(w, 2, true);
  CHECK_EQ((int) cols.size(), 7 + 3);
  CHECK_EQ(cols[6].a + "-" + cols[6].b, std::string("2-0"));

  // The run rule: TTU 8, MSST 0 after five, and UNC 13, DUKE 0 after seven
  // with the home side still to bat.
  GameSnapshot r5 = event("event_csoft_final5.json", kTexTech);
  CHECK_EQ(status_text(r5, o, "").substr(0, 8), std::string("Final/5 "));
  CHECK_EQ((int) line_inning_cols(r5, 2, true).size(), 5 + 3);
  GameSnapshot r7 = event("event_cbase_tenrun.json", kDuke);
  CHECK_EQ(status_text(r7, o, ""), std::string("Final/7 | DUKE 3 H 3 E, UNC 11 H 0 E | DUKE 23-24 | #2 UNC 37-9-1"));

  // Extra innings: MISS and UGA through 14, the second game of a doubleheader.
  GameSnapshot x = event("event_cbase_extra14.json", kMiss);
  CHECK_EQ(status_text(x, o, "").substr(0, 11), std::string("Final/14 | "));
  CHECK_EQ((int) x.team_line_count, 14);
  // NEB 5, ARK 3 in the 10th of a softball game.
  GameSnapshot x10 = event("event_csoft_final10.json", kNeb);
  CHECK_EQ(status_text(x10, o, ""),
           std::string("Final/10 | Women's College World Series - Double Elimination Round | "
                       "NEB 8 H 1 E, ARK 8 H 1 E | #4 NEB 52-6 | #5 ARK 47-12"));
  // A regional that ended in the 11th: the note's result is no name.
  GameSnapshot reg = event("event_cbase_regional.json", 148);
  CHECK_EQ(reg.game_name, std::string("NCAA Tuscaloosa Regional"));

  // Called with the score level: UNC 3, ECU 3 after five and UCF 2, UTAH 2
  // after nine. Neither side won, and neither side's win shows.
  for (GameSnapshot t : {event("event_cbase_tie.json", kUNC), event("event_csoft_tie.json", kUCF)}) {
    CHECK(t.state == GameState::POST && t.completed && !t.team_winner);
    CHECK_EQ(t.team_score, t.opp_score);
    CHECK_EQ(ha_status_text(t, "").substr(0, 8), std::string("Final | "));
    GameSnapshot before = playing(t, t.period, Half::BOTTOM, t.team_score, t.opp_score);
    CHECK(baseball_splash(before, t, true, false).text.empty());
    CHECK(baseball_splash(before, t, true, true).text.empty());
    // ESPN sends no innings for either: the runs, hits and errors alone.
    CHECK_EQ((int) t.team_line_count, 0);
    CHECK_EQ((int) line_inning_cols(t, 2, true).size(), 3);
  }

  // Schools outside Division I come with no letters: Kentucky State's aren't
  // Kent State's KENT, and Chaminade has a logo link and no color.
  GameSnapshot k = event("event_cbase_noletters.json", kEKU);
  CHECK_EQ(k.opp_abbr, std::string("KENS"));
  CHECK_EQ(k.opp_logo, school_logo(2310));
  // A name whose fourth character is its space: no stray space in the letters.
  std::string cal = slurp("event_cbase_noletters.json");
  const std::string kyst = "\"Kentucky State\"";
  const size_t at = cal.find(kyst);
  CHECK(at != std::string::npos);
  if (at != std::string::npos)
    cal.replace(at, kyst.size(), "\"Cal Tech\"");
  GameSnapshot ct;
  CHECK(parse_event_str(cal, Sport::BASEBALL, kEKU, ct));
  CHECK_EQ(ct.opp_abbr, std::string("CALT"));
  GameSnapshot h = event("event_cbase_smallschool.json", kHawaii);
  CHECK_EQ(h.opp_abbr, std::string("CHAM"));
  CHECK_EQ(h.opp_logo, std::string("https://a.espncdn.com/combiner/i?img=/guid/ac97e846-3743-337d-94e1-b935381e9b97/"
                                   "logos/default-dark.png&w=64&h=64"));
}

static void test_live() {
  // NEB and ARK in the bottom of the 10th on 5/28/26, a runner on second.
  GameSnapshot a = event("event_csoft_walkoff_before.json", kNeb), b = event("event_csoft_walkoff.json", kNeb);
  CHECK(a.state == GameState::IN && a.mlb.half == Half::BOTTOM);
  CHECK_EQ(baseball_clock_text(a), std::string("Bot 10th"));
  CHECK_EQ((int) a.mlb.outs, 2);
  CHECK_EQ((int) a.mlb.bases, (int) Baseball::SECOND);
  CHECK_EQ(baseball_status_text(a, TickerOptions(), ""),
           std::string("1-0, 2 outs | P R. Herron, AB A. Kuszak | Bot 10th | Pitch 1 : Ball 1"));
  CHECK(in_overtime(League::CSOFT, a.period));
  CHECK_EQ(baseball_splash(a, b, true, false).text, std::string("HOME RUN!"));
  CHECK_EQ(baseball_score_play(b), std::string("A. Kuszak homered to center, H. Coor scored"));
  CHECK_EQ(score_period(b), std::string("B10"));
  CHECK(baseball_walk_off(a, b));
  // Arkansas's board and a neutral one.
  GameSnapshot aa = event("event_csoft_walkoff_before.json", kArk), ab = event("event_csoft_walkoff.json", kArk);
  CHECK_EQ(baseball_splash(aa, ab, true, false).text, std::string("NEB HOME RUN"));
  CHECK_EQ(baseball_splash(aa, ab, true, true).text, std::string("NEB HOME RUN"));

  // OU at 10-2 in the 8th on 6/22/26, two on: a home run worth three.
  GameSnapshot c = event("event_cbase_hr_before.json", kOU), d = event("event_cbase_hr.json", kOU);
  CHECK_EQ((int) c.mlb.bases, (int) (Baseball::SECOND | Baseball::THIRD));
  CHECK_EQ(baseball_splash(c, d, true, false).text, std::string("HOME RUN!"));
  CHECK(!baseball_walk_off(c, d) && !baseball_grand_slam(c, d, true));
  CHECK_EQ(baseball_score_play(d), std::string("K. Branch homered to left, B. Brock and D. Harris scored"));

  // Between half innings the ticker says which game it is.
  GameSnapshot mid = playing(c, 8, Half::MID, 13, 2);
  mid.short_detail = "Mid 8th";
  CHECK_EQ(baseball_status_text(mid, TickerOptions(), ""),
           std::string("OU 13 H 1 E, UNC 9 H 1 E | Men's College World Series Championship Final - Game 3"));
}

static void test_softball_seven() {
  const GameSnapshot soft = event("event_csoft_final.json", kTexasSoft);
  const GameSnapshot base = event("event_cbase_hr_before.json", kUNC);
  CHECK(!soft.team_home && base.team_home);
  GameSnapshot home = soft;
  home.team_home = true;

  // The home side goes ahead in the bottom of the 7th: over in softball, not
  // in a nine-inning game.
  GameSnapshot h = playing(home, 7, Half::BOTTOM, 2, 2);
  CHECK(baseball_walk_off(h, playing(h, 7, Half::BOTTOM, 3, 2)));
  CHECK(!baseball_walk_off(playing(h, 6, Half::BOTTOM, 2, 2), playing(h, 6, Half::BOTTOM, 3, 2)));
  GameSnapshot b7 = playing(base, 7, Half::BOTTOM, 2, 2);
  CHECK(!baseball_walk_off(b7, playing(b7, 7, Half::BOTTOM, 3, 2)));
  GameSnapshot b9 = playing(base, 9, Half::BOTTOM, 2, 2);
  CHECK(baseball_walk_off(b9, playing(b9, 9, Half::BOTTOM, 3, 2)));
  // The run rule ends a game the home side already led.
  GameSnapshot lead = playing(home, 5, Half::BOTTOM, 7, 0), over = lead;
  over.state = GameState::POST;
  over.completed = true;
  over.team_score = 8;
  CHECK(!baseball_walk_off(lead, over));
  GameSnapshot lead7 = playing(home, 7, Half::BOTTOM, 7, 0), over7 = over;
  over7.period = 7;
  CHECK(!baseball_walk_off(lead7, over7));
  // A college baseball final after seven was the run rule or a doubleheader's
  // seven-inning game, which can end on a walk-off.
  GameSnapshot dh = event("event_cbase_tenrun.json", kDuke);
  CHECK_EQ((int) dh.mlb.innings, 7);

  // Late from the 6th, extra innings from the 8th; baseball's from the 7th and 10th.
  CHECK(game_progress(League::CSOFT, 6, -1) >= kLateProgress && game_progress(League::CSOFT, 5, -1) < kLateProgress);
  CHECK(in_overtime(League::CSOFT, 8) && !in_overtime(League::CSOFT, 7));
  CHECK(in_overtime(League::CBASE, 10) && !in_overtime(League::CBASE, 9));
  CHECK_EQ(game_progress(League::CBASE, 7, -1), game_progress(League::MLB, 7, -1));

  // The Game leaders card halfway: after four in softball, five in baseball.
  CHECK(leaders_stage(playing(soft, 4, Half::END, 1, 0)) == LeadersStage::HALF);
  CHECK(leaders_stage(playing(soft, 5, Half::END, 1, 0)) == LeadersStage::NONE);
  CHECK(leaders_stage(playing(base, 5, Half::END, 1, 0)) == LeadersStage::HALF);
  CHECK(leaders_stage(playing(base, 4, Half::END, 1, 0)) == LeadersStage::NONE);
  GameLeaders gl;
  const std::string sum = slurp("summary_csoft_final10.json");
  CHECK(parse_summary_str(sum, Sport::BASEBALL, kNeb, "401873585", LeadersStage::FINAL, gl));
  CHECK(gl.valid && gl.any());
}

static void test_days() {
  // Three games of 5/31/26: every final says which regional it was.
  std::string day = slurp("day_cbase_20260531.json");
  LiveList live;
  FinalList finals;
  PendingList later;
  int64_t next = -1;
  CHECK(parse_live_games(day, live, &next, &finals, &later, nullptr, nullptr, kDiamondNames));
  CHECK(live.empty() && later.empty());
  CHECK_EQ((int) finals.size(), 3);
  for (auto &f : finals) {
    f.league = (uint8_t) League::CBASE;
    CHECK(strncmp(f.round, "NCAA ", 5) == 0);
    GameSnapshot s = final_snapshot(f);
    CHECK(s.valid && s.team_logo.find("/500-dark/") != std::string::npos);
  }
  if (finals.size() == 3) {
    CHECK_EQ(std::string(finals[0].round), std::string("NCAA Los Angeles Regional"));
    CHECK_EQ(finals[0].detail, std::string("Final/10"));
    CHECK_EQ((int) finals[0].away_rank, 1);  // UCLA
  }

  // A side with no letters gets the same ones on the finals' cards.
  day = "{\"events\":[" + slurp("event_cbase_noletters.json") + "]}";
  finals.clear();
  CHECK(parse_live_games(day, live, &next, &finals, &later, nullptr, nullptr, kDiamondNames));
  CHECK_EQ((int) finals.size(), 1);
  if (!finals.empty()) {
    CHECK_EQ(finals[0].away_abbr, std::string("KENS"));
    CHECK_EQ(finals[0].home_abbr, std::string("EKU"));
  }
  // And on the ticker's other games, which leave out a side with none.
  StripList strip;
  CHECK(parse_strip_day(day, (uint8_t) League::CBASE, strip));
  CHECK_EQ((int) strip.size(), 1);
  if (!strip.empty()) {
    CHECK_EQ(std::string(strip[0].away), std::string("KENS"));
    CHECK_EQ(std::string(strip[0].home), std::string("EKU"));
    CHECK_EQ((int) strip[0].home_score, 12);
  }

  // The Women's College World Series on 5/28/26.
  day = slurp("day_csoft_20260528.json");
  finals.clear();
  CHECK(parse_live_games(day, live, &next, &finals, &later, nullptr, nullptr, kDiamondNames));
  CHECK_EQ((int) finals.size(), 4);
  for (const auto &f : finals)
    CHECK_EQ(std::string(f.round), std::string("Women's College World Series"));

  // ECU and M-OH twice on 2/19/27. Game 1 comes first, and game 2 once the
  // panel has seen game 1's final.
  const std::string dh = slurp("day_cbase_20270219.json");
  Schedule game;
  CHECK(parse_team_game_str(dh, kECU, game));
  CHECK_EQ(game.event_id, std::string("401948108"));
  CHECK_EQ(game.kickoff_epoch, parse_iso8601_z("2027-02-19T18:00Z"));
  CHECK(parse_team_game_str(dh, kECU, game, "401948108"));
  CHECK_EQ(game.event_id, std::string("401947829"));
  CHECK_EQ(game.kickoff_epoch, parse_iso8601_z("2027-02-19T21:00Z"));
  std::string pre = dh;
  finals.clear();
  CHECK(parse_live_games(pre, live, &next, &finals, &later, nullptr, nullptr, kDiamondNames));
  CHECK(finals.empty() && next == parse_iso8601_z("2027-02-19T18:00Z"));
  CHECK_EQ((int) later.size(), 3);
  for (const auto &p : later)
    if (p.event_id == "401939632")
      CHECK_EQ(std::string(p.round), std::string("Shriners Children's College"));
}

// About a third of ESPN's games have a side with no color, and a dark one is
// common: the letters still have to read on black.
static void test_colors() {
  GameSnapshot h = event("event_cbase_smallschool.json", kHawaii);
  CHECK_EQ(h.opp_color, std::string(""));
  for (const std::string &c : {h.opp_color, std::string("000000"), std::string("002942"), std::string("000063")}) {
    const uint32_t v = celeb_bright(parse_color(c));
    CHECK(std::max({v >> 16 & 0xFF, v >> 8 & 0xFF, v & 0xFF}) >= 0x60);
  }
}

int main() {
  test_leagues();
  test_names();
  test_next_game();
  test_finals();
  test_live();
  test_softball_seven();
  test_days();
  test_colors();
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}

#else  // both leagues are off in what owners install

int main() {
  printf("college baseball and softball are switched off\n");
  return 0;
}

#endif
