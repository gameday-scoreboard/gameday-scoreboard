// Host tests for the soccer leagues past MLS, the Premier League and the
// NWSL: a recorded game before, during and after, a club's next game, and
// two-leg ties. The leagues are switched off in what owners install
// (league_switches.h), so most of this runs in the build with every league
// on. Build with `make` in tests/.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ArduinoJson.h"
#include "best_game.h"
#include "celebrate.h"
#include "favorites.h"
#include "ha_events.h"
#include "recap.h"
#include "row_text.h"
#include "season.h"
#include "set_request.h"
#include "team_up.h"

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
static void show(const std::string &s) { printf("  [%s]\n", s.c_str()); }
static void show(int64_t v) { printf("  [%lld]\n", (long long) v); }

static std::string slurp(const std::string &path) {
  std::ifstream f("fixtures/" + path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// One league: its row, one club of it, and its recorded documents.
struct Case {
  League league;
  int number;  // saved on panels: never renumbered
  const char *key, *path, *name;
  int teams;
  const char *cups;  // the cups its clubs play in as well
  uint32_t club;
  const char *option;      // that club in the team list
  const char *team_file;   // and its next game in the team document
  const char *next_game;
  const char *kickoff;
  uint32_t pre_home;
  const char *pre;         // "SEV ALA", ours first
  uint32_t winner;
  const char *score;       // "GET 1 LEV 0", the winner first
  const char *final_line;  // the ticker after it
  uint32_t live_team;      // 0: no live game of this league was recorded
  const char *live;        // "BET 1 SEV 1 84'"
};

static const char *kUefa = "uefa.champions uefa.europa uefa.europa.conf";

static const std::vector<Case> kCases = {
#if LEAGUE_LALIGA()
    {League::LALIGA, 16, "laliga", "soccer/esp.1", "La Liga", 20, kUefa,
     86, "La Liga: Real Madrid", "team_laliga_rma.json", "401882808", "2026-11-07T20:00Z",
     243, "SEV ALA",
     2922, "GET 1 LEV 0",
     "Full time | Goals GET 90'+1' Unal (P) | Red cards LEV 1 | W-D-L GET 4-4-9, LEV 2-7-8",
     244, "BET 2 SEV 1 84'"},
#endif
#if LEAGUE_BUNDESLIGA()
    {League::BUNDESLIGA, 17, "bundesliga", "soccer/ger.1", "Bundesliga", 18, kUefa,
     132, "Bundesliga: Bayern Munich", "team_bundesliga_mun.json", "401884740", "2026-11-07T14:30Z",
     127, "HSV BMG",
     131, "B04 4 SGE 1",
     "Full time | Goals B04 11' Moreira, 83' Schick (P), 88' Moreira, 90'+2' Tella; SGE 90' Pimpong | "
     "Red cards SGE 1 | W-D-L B04 10-1-3, SGE 5-5-4",
     127, "HSV 1 RBL 1 45'+3'"},
#endif
#if LEAGUE_SERIEA()
    {League::SERIEA, 18, "seriea", "soccer/ita.1", "Serie A", 20, kUefa,
     103, "Serie A: AC Milan", "team_seriea_mil.json", "401875018", "2026-11-08T14:00Z",
     17530, "VEN UDI",
     107, "BOL 3 FIO 1",
     "Full time | Goals BOL 51' Darmian, 66' Piccoli (P), 87' Odgaard; FIO 12' Pellegrino | Red cards FIO 1 | "
     "W-D-L BOL 7-4-5, FIO 3-3-10",
     239, "TOR 1 PAR 1 36'"},
#endif
#if LEAGUE_LIGUE1()
    {League::LIGUE1, 19, "ligue1", "soccer/fra.1", "Ligue 1", 18, kUefa,
     160, "Ligue 1: Paris Saint-Germain", "team_ligue1_psg.json", "401876407", "2026-11-07T20:05Z",
     179, "TOU STR",
     273, "LOR 2 LILL 0",
     "Full time | Goals LOR 84' Mbamba, 90' Bernardeau (P) | Red cards LILL 1 | W-D-L LOR 6-4-4, LILL 6-4-4",
     169, "REN 4 BRE 3 90'+1'"},
#endif
#if LEAGUE_LIGAMX()
    {League::LIGAMX, 20, "ligamx", "soccer/mex.1", "Liga MX", 18, "concacaf.champions",
     227, "Liga MX: América", "team_ligamx_ame.json", "401876904", "2026-11-08T03:10Z",
     15720, "ASL JUA",
     228, "LEO 2 SAN 1",
     "Full time | Goals LEO 37' Echeverria (OG), 90' Diaz; SAN 50' Sordo | Red cards SAN 1 | "
     "W-D-L LEO 7-5-5, SAN 8-1-8",
     218, "CAZ 1 TIJ 1 52'"},
#endif
#if LEAGUE_UCL()
    {League::UCL, 21, "ucl", "soccer/uefa.champions", "Champions League", 36, "",
     437, "Champions League: FC Porto", "team_ucl_fcp.json", "401915278", "2027-01-19T20:00Z",
     437, "FCP SLP",
     437, "FCP 2 LIV 1",
     "Full time | UEFA Champions League, League Phase | Goals FCP 80' Pepe, 89' Sainz; LIV 60' Wirtz | "
     "W-D-L FCP 3-0-3, LIV 4-0-2",
     359, "ARS 0 B04 0 21'"},
#endif
#if LEAGUE_UEL()
    {League::UEL, 22, "uel", "soccer/uefa.europa", "Europa League", 36, "",
     256, "Europa League: Celtic", "team_uel_cel.json", "401915475", "2027-01-21T20:00Z",
     256, "CEL OLM",
     256, "CEL 3 OMON 2",
     "Full time | UEFA Europa League, League Phase | Goals CEL 23' Duran, 48' Hyun-Jun, 89' Hogh (P); "
     "OMON 11' Tankovic, 34' Ewandro | W-D-L CEL 3-0-3, OMON 2-0-4",
     244, "BET 1 NFO 2 45'"},
#endif
#if LEAGUE_EFLC()
    {League::EFLC, 23, "eflc", "soccer/eng.2", "Championship", 24, "",
     376, "Championship: Southampton", "team_eflc_sou.json", "401880073", "2026-12-26T15:00Z",
     372, "CHA SOU",
     376, "SOU 3 BLK 2",
     "Full time | Goals SOU 15' Larin, 52' Matsuki, 68' Larin (P); BLK 11' Beyuku, 63' Cantwell | Red cards BLK 1 | "
     "W-D-L SOU 11-6-5, BLK 8-5-9",
     306, "HUL 0 MID 0 73'"},
#endif
#if LEAGUE_WSL()
    {League::WSL, 24, "wsl", "soccer/eng.w.1", "WSL", 14, "uefa.wchampions",
     19973, "WSL: Arsenal", "team_wsl_ars.json", "401902837", "2027-01-10T14:00Z",
     19973, "ARS BHA",
     19257, "MNC 5 EVE 1",
     "Full time | Goals MNC 7' Fujino, 56' Mead, 65' Fujino, 86' Fowler, 90'+5' Wamser; EVE 44' Mcnamara (P) | "
     "W-D-L MNC 9-2-2, EVE 3-3-7",
     0, ""},
#endif
};

static GameSnapshot event(const std::string &file, uint32_t team) {
  GameSnapshot s;
  CHECK(parse_event_str(slurp(file), Sport::SOCCER, team, s));
  return s;
}

// A game under way, by hand, from a recorded final: the score and the clock.
static GameSnapshot playing(GameSnapshot g, int ours, int theirs, const char *clock) {
  g.state = GameState::IN;
  g.completed = false;
  g.team_winner = false;
  g.period = 2;
  g.display_clock = clock;
  g.soc.status = "STATUS_SECOND_HALF";
  g.team_score = ours;
  g.opp_score = theirs;
  return g;
}

static std::string score_line(const GameSnapshot &g) {
  return g.team_abbr + " " + std::to_string(g.team_score) + " " + g.opp_abbr + " " + std::to_string(g.opp_score);
}

static void test_league(const Case &c) {
  const LeagueInfo *l = league_by_key(c.key);
  CHECK(l != nullptr && l == league_info(c.league) && l->sport == Sport::SOCCER && l->logo_by_id && l->season_list);
  if (l == nullptr)
    return;
  CHECK_EQ((int) c.league, c.number);
  CHECK_EQ(std::string(l->prefix), std::string(c.name));
  CHECK_EQ(league_live_name(c.league), std::string(c.league == League::WSL ? "Women's Super League" : c.name));
  const std::string base = std::string("https://site.api.espn.com/apis/site/v2/sports/") + c.path;
  CHECK_EQ(team_url(c.league, c.club), base + "/teams/" + std::to_string(c.club));
  CHECK_EQ(event_url(c.league, c.next_game), base + "/scoreboard/" + c.next_game);
  CHECK_EQ(scan_url(c.league, parse_iso8601_z("2026-12-20T17:30Z")), base + "/scoreboard?dates=20261220");
  CHECK_EQ(schedule_url(c.league, c.club), base + "/teams/" + std::to_string(c.club) + "/schedule?fixture=true");

  int n = 0;
  bool found = false;
  for (const Team &t : kTeams) {
    n += t.league == c.league;
    found = found || (t.league == c.league && t.espn_id == c.club && team_option(t) == c.option);
  }
  CHECK_EQ(n, c.teams);
  CHECK(found);

  SetOp op;
  CHECK(parse_set("favs", std::string(c.key) + ":" + std::to_string(c.club) + ",nhl:25", op, 16));
  CHECK_EQ((int) op.teams.size(), 2);
  CHECK(parse_set("live", c.key, op, 16));

  // Read for a club's next game too.
  std::string cups;
  for (size_t i = 0; i < league_cup_count(c.league); i++)
    cups += (i == 0 ? "" : " ") + std::string(league_cup(c.league, i));
  CHECK_EQ(cups, std::string(c.cups));

  // Two halves of 45 minutes, like the Premier League's.
  CHECK_EQ(game_progress(c.league, 1, 1500), game_progress(League::EPL, 1, 1500));
}

static void test_games(const Case &c) {
  const std::string key = c.key;
  // Before: the home club's side of it.
  const GameSnapshot pre = event("event_" + key + "_pre.json", c.pre_home);
  CHECK(pre.valid && pre.state == GameState::PRE && pre.team_home);
  CHECK_EQ(pre.team_abbr + " " + pre.opp_abbr, std::string(c.pre));
  const bool cup = c.league == League::UCL || c.league == League::UEL;  // a cup's stage comes first
  CHECK_EQ(status_text(pre, TickerOptions(), "Sat 9:00 AM").substr(0, 18),
           std::string(cup ? "Sat 9:00 AM | UEFA" : "Sat 9:00 AM | Form"));

  // A club's next game, from its team document.
  Schedule next;
  CHECK(parse_team_str(slurp(c.team_file), next));
  CHECK_EQ(next.event_id, std::string(c.next_game));
  CHECK_EQ(next.kickoff_epoch, parse_iso8601_z(c.kickoff));

  // After.
  const GameSnapshot fin = event("event_" + key + "_final.json", c.winner);
  CHECK(fin.state == GameState::POST && fin.completed && fin.team_winner);
  CHECK_EQ(score_line(fin), std::string(c.score));
  CHECK_EQ(clock_text(fin), std::string("FT"));
  CHECK_EQ(status_text(fin, TickerOptions(), ""), std::string(c.final_line));

  // During: a recorded read, or the final wound back to level at 80 minutes.
  GameSnapshot live = playing(fin, fin.opp_score, fin.opp_score, "80'");
  if (c.live_team != 0) {
    live = event("event_" + key + "_live.json", c.live_team);
    CHECK(live.state == GameState::IN);
    CHECK_EQ(score_line(live) + " " + clock_text(live), std::string(c.live));
  }
  CHECK_EQ(clock_text(live), live.display_clock);
  GameSnapshot goal = live;
  goal.team_score++;
  CHECK_EQ(decide_splash(live, goal, true).text, std::string("GOAL!"));
  CHECK_EQ(decide_splash(playing(fin, fin.team_score, fin.opp_score, "90'+4'"), fin, true).text,
           fin.team_abbr + " WINS!");
}

// A league that is off is nowhere: no row, no club, no key the page can set.
static void test_off(League league, const char *key) {
  if (league_info(league) != nullptr)
    return;
  CHECK(league_by_key(key) == nullptr);
  CHECK_EQ((int) league_cup_count(league), 0);
  for (const Team &t : kTeams)
    CHECK(t.league != league);
}

#if SOCCER_TWO_LEGS()
static std::string row(const GameSnapshot &g) {
  const RowLines r = row_lines(g, RowOptions(), g.state == GameState::IN);
  std::string out;
  for (size_t i = 0; i < r.n; i++)
    out += (i == 0 ? "" : " / ") + r.line[i].form(0);
  return out;
}

static HaEvent final_event(const GameSnapshot &before, const GameSnapshot &after) {
  HaTracker t;
  HaContext ctx;
  t.update(before, ctx);
  std::vector<HaEvent> e = t.update(after, ctx);
  CHECK(!e.empty());
  return e.empty() ? HaEvent() : e.back();
}

// ARS 1, ATM 0 after 53 minutes of the Champions League semifinal's second
// leg, 5/5/26, after 1-1 in the first: a La Liga club's game in a cup.
static void test_second_leg_live() {
  const GameSnapshot a = event("event_ucl_leg2_live.json", 1068);
  CHECK(a.state == GameState::IN);
  CHECK_EQ((int) a.soc.leg, 2);
  CHECK_EQ((int) a.soc.team_total, 1);
  CHECK_EQ((int) a.soc.opp_total, 2);
  CHECK_EQ((int) a.soc.through, 0);
  CHECK_EQ(soccer_total(a), std::string("ARS 2-1 agg"));
  CHECK_EQ(row(a), std::string("44' Saka / ARS 2-1 agg"));
  CHECK_EQ(status_text(a, TickerOptions(), "").substr(0, 28), std::string("ARS lead 2-1 on aggregate | "));
  const GameSnapshot b = event("event_ucl_leg2_live.json", 359);
  CHECK_EQ(soccer_total(b), std::string("ARS 2-1 agg"));

  // Atletico level it: the total does too.
  GameSnapshot level = a;
  level.team_score = 1;
  level.soc.team_total = 2;
  CHECK_EQ(soccer_total(level), std::string("2-2 agg"));
  CHECK_EQ(status_text(level, TickerOptions(), "").substr(0, 24), std::string("Level 2-2 on aggregate |"));
  // Before kickoff ESPN's total is the first leg's score: the ticker says so, the row waits.
  GameSnapshot pre = a;
  pre.state = GameState::PRE;
  pre.soc.team_total = pre.soc.opp_total = 1;
  CHECK_EQ(soccer_total(pre), std::string(""));
  CHECK(status_text(pre, TickerOptions(), "Tue 2:00 PM").find("| 2nd leg, level 1-1 on aggregate |") !=
        std::string::npos);
  // A favorite's two sides (favorites.h) swap the totals with the scores.
  GameSnapshot other = b;
  read_other_side(a, other);
  CHECK_EQ((int) other.soc.team_total, 2);
  CHECK_EQ((int) other.soc.opp_total, 1);
}

// Losing the game and winning the tie, by hand from the same read: ARS win
// it 2-1, ATM go through 4-3.
static void test_second_leg_final() {
  GameSnapshot before = event("event_ucl_leg2_live.json", 1068);
  before.team_score = 1;
  before.opp_score = 2;
  before.soc.team_total = 4;
  before.soc.opp_total = 3;
  GameSnapshot after = before;
  after.state = GameState::POST;
  after.completed = true;
  after.soc.status = "STATUS_FULL_TIME";
  after.soc.through = 1;
  CHECK_EQ(decide_splash(before, after, true).text, std::string("ATM WINS!"));
  CHECK(celeb_team_won(after));
  CHECK_EQ(celeb_final_line(after, true), std::string("AGG 4-3"));
  CHECK_EQ(status_text(after, TickerOptions(), "").substr(0, 38),
           std::string("Full time | ATM win 4-3 on aggregate |"));
  CHECK_EQ(final_event(before, after).result, std::string("win"));
  CHECK_EQ(final_event(before, after).winner, std::string("ATM"));
}
#endif

#if LEAGUE_LIGAMX()
// The 2026 Apertura final: CAZ 2, GDL 1, then GDL 2, CAZ 1 after extra time,
// 3-3 over both, and CAZ win 5-4 on penalties.
static void test_liga_mx_final() {
  const GameSnapshot one = event("event_ligamx_leg1.json", 218);
  CHECK_EQ((int) one.soc.leg, 1);
  CHECK_EQ((int) one.soc.team_total, -1);  // ESPN gives no total in a first leg
  CHECK_EQ(soccer_total(one), std::string(""));
  CHECK_EQ(status_text(one, TickerOptions(), ""),
           std::string("Full time | 1st leg | Liga MX, Apertura - Finals | Goals CAZ 55' Fernandez, 81' Ibanez; "
                       "GDL 11' Castillo | Red cards GDL 1"));
  CHECK_EQ(decide_splash(playing(one, 2, 1, "90'+10'"), one, true).text, std::string("CAZ WINS!"));

  const GameSnapshot two = event("event_ligamx_leg2_pens.json", 218);
  CHECK_EQ((int) two.soc.leg, 2);
  CHECK_EQ(score_line(two), std::string("CAZ 1 GDL 2"));
  CHECK_EQ((int) two.soc.through, 1);
  CHECK_EQ(clock_text(two), std::string("PENS"));
  CHECK_EQ(soccer_total(two), std::string("3-3 agg"));
  CHECK_EQ(status_text(two, TickerOptions(), ""),
           std::string("CAZ win 5-4 on penalties | 3-3 on aggregate | Liga MX, Apertura - Finals | "
                       "Goals CAZ 93' Paradela; GDL 50' Castillo, 107' Alvarado"));
  GameSnapshot shootout = two;
  shootout.state = GameState::IN;
  shootout.completed = false;
  shootout.soc.status = "STATUS_SHOOTOUT";
  shootout.soc.through = 0;
  CHECK_EQ(decide_splash(shootout, two, true).text, std::string("CAZ WINS!"));
  CHECK(celeb_team_won(two));
  CHECK_EQ(celeb_final_line(two, true), std::string("3-3 (5-4)"));
  CHECK_EQ(final_event(shootout, two).result, std::string("win"));

  // Guadalajara won the game and lost the final.
  const GameSnapshot gdl = event("event_ligamx_leg2_pens.json", 219);
  CHECK_EQ((int) gdl.soc.through, -1);
  CHECK(!celeb_team_won(gdl));
  GameSnapshot gdl_live = gdl;
  gdl_live.state = GameState::IN;
  gdl_live.completed = false;
  CHECK_EQ(decide_splash(gdl_live, gdl, true).text, std::string(""));
  CHECK_EQ(final_event(gdl_live, gdl).result, std::string("loss"));
}

// GDL 1, MTY 1 in the semifinal's second leg, 1-1 over both: the better seed,
// at home, went on to the final. ESPN names no winner, and its note says MTY
// won on away goals.
static void test_liga_mx_seed() {
  const GameSnapshot g = event("event_ligamx_leg2_level.json", 219);
  CHECK(!g.team_winner);
  CHECK_EQ((int) g.soc.through, 1);
  CHECK_EQ(status_text(g, TickerOptions(), "").substr(0, 52),
           std::string("Full time | GDL advance, 1-1 on aggregate | Liga MX,"));
  CHECK_EQ(decide_splash(playing(g, 1, 1, "90'+4'"), g, true).text, std::string("GDL WINS!"));
  CHECK_EQ(celeb_final_line(g, true), std::string("AGG 1-1"));
  CHECK_EQ((int) event("event_ligamx_leg2_level.json", 220).soc.through, -1);

  // A first leg under way: UANL 3, GDL 1 on 5/2/26.
  const GameSnapshot one = event("event_ligamx_leg1_live.json", 219);
  CHECK(one.state == GameState::IN);
  CHECK_EQ(row(one), std::string("55' Sanchez"));
  CHECK_EQ(status_text(one, TickerOptions(), "").substr(0, 10), std::string("1st leg | "));
}

// Liga MX plays two championships a season, and the recap card is the last
// one's: its own record and how its playoffs ended.
static void test_liga_mx_recap() {
  SeasonRead r;
  CHECK(parse_season_str(slurp("schedule_ligamx_caz_2026.json"), 218, r));
  CHECK_EQ((int) r.year, 2026);
  CHECK_EQ(recap_body(r, Sport::SOCCER, ""), std::string("10-2-5\nwon Apertura Finals"));
  CHECK(parse_season_str(slurp("schedule_ligamx_gdl_2026.json"), 219, r));
  CHECK_EQ(recap_body(r, Sport::SOCCER, ""), std::string("9-6-2\nlost Apertura Finals"));
  // July 2025 to May 2026: the Clausura alone, in the year it ended.
  CHECK(parse_season_str(slurp("schedule_ligamx_caz_2025.json"), 218, r));
  CHECK_EQ((int) r.year, 2026);
  CHECK_EQ(recap_body(r, Sport::SOCCER, ""), std::string("9-6-2\nwon Clausura Finals"));
}
#endif

#if LEAGUE_EFLC()
// HUL 2, MIL 0 in the second leg of a promotion semifinal, 0-0 in the first,
// and then the final: one game, 1-0, and up to the Premier League.
static void test_championship_playoffs() {
  const GameSnapshot g = event("event_eflc_leg2.json", 306);
  CHECK_EQ((int) g.soc.leg, 2);
  CHECK_EQ((int) g.soc.through, 1);
  CHECK_EQ(status_text(g, TickerOptions(), ""),
           std::string("Full time | HUL win 2-0 on aggregate | EFL Championship, Promotion Semifinals | "
                       "Goals HUL 64' Belloumi, 79' Gelhardt"));
  CHECK_EQ(celeb_final_line(g, true), std::string("AGG 2-0"));
  SeasonRead r;
  CHECK(parse_season_str(slurp("schedule_eflc_hul_2025.json"), 306, r));
  CHECK_EQ(recap_body(r, Sport::SOCCER, ""), std::string("21-10-15\nwon Promotion Final"));
}
#endif

#if LEAGUE_UCL() || LEAGUE_UEL()
static std::string pick(const std::string &ref) {
  uint8_t league = 0;
  uint32_t id = 0;
  CHECK(parse_team_ref(ref, league, id));
  return std::string(league_key((League) league)) + ":" + std::to_string(id);
}

static int picks(const std::string &favs) {
  SetOp op;
  CHECK(parse_set("favs", favs, op, 16));
  return (int) op.teams.size();
}
#endif

#if LEAGUE_UCL()
// Arsenal in the Premier League and in the Champions League is one club: one
// pick, one game, one goal, one next game.
static void test_one_club() {
  CHECK_EQ(pick("ucl:359"), std::string("epl:359"));
  CHECK_EQ(pick("epl:359"), std::string("epl:359"));
  CHECK_EQ(pick("ucl:437"), std::string("ucl:437"));  // FC Porto plays in no other league here
  CHECK_EQ(pick("ucl:86"), std::string(LEAGUE_LALIGA() ? "laliga:86" : "ucl:86"));
  CHECK_EQ(pick("nfl:6"), std::string("nfl:6"));
  CHECK_EQ(picks("epl:359,ucl:359"), 1);
  CHECK_EQ(picks("ucl:359,ucl:437,epl:359"), 2);

  CHECK(same_clubs((uint8_t) League::EPL, (uint8_t) League::UCL));
  CHECK(!same_clubs((uint8_t) League::UCL, (uint8_t) League::NFL));
  CHECK(!same_clubs((uint8_t) League::NBA, (uint8_t) League::NFL));
  // A read of the Champions League watches the Premier League's favorites too.
  CHECK(watched_ids({{(uint8_t) League::EPL, 359}, {(uint8_t) League::NFL, 6}}, (uint8_t) League::UCL) ==
        std::vector<uint32_t>{359});

  // RMA @ ARS, found by the Champions League's scan: the Arsenal pick's game.
  LiveGame g;
  g.league = (uint8_t) League::UCL;
  g.event_id = "401915367";
  g.away_id = 86;
  g.home_id = 359;
  CHECK_EQ(live_fav_rank(g, {{(uint8_t) League::NFL, 86}, {(uint8_t) League::EPL, 359}}), 1);
  CHECK_EQ(live_fav_rank(g, {{(uint8_t) League::NFL, 359}, {(uint8_t) League::EPL, 360}}), -1);

  // Two panels, one with the pick and one with Live games: one game, one goal.
  GameClaim fav, scan;
  fav.rank = ClaimRank::FAVORITE;
  scan.rank = ClaimRank::PICK;
  fav.event = scan.event = 401915367;
  fav.league = (uint8_t) League::EPL;
  scan.league = (uint8_t) League::UCL;
  CHECK(fav.same_game(scan));
  TeamScore a, b;
  a.kind = b.kind = CelebKind::GOAL_NET;
  a.event = b.event = 401915367;
  a.team = b.team = 359;
  a.us = b.us = 1;
  a.league = (uint8_t) League::EPL;
  b.league = (uint8_t) League::UCL;
  CHECK(a.same_score(b));
  b.league = (uint8_t) League::NFL;
  CHECK(!a.same_score(b));

  // Its next game: the league's or a cup's, whichever is sooner, each once.
  std::vector<Schedule> comps(2);
  CHECK(parse_team_str(slurp("team_epl_ars.json"), comps[0]));
  CHECK(parse_team_str(slurp("team_ucl_ars.json"), comps[1]));
  adopt_comp(comps[1], league_cup(League::EPL, 0));
  const int64_t league_ko = parse_iso8601_z("2026-10-10T11:30Z");
  CHECK_EQ(comps[pick_schedule(comps, league_ko - 86400, "")].event_id, std::string("401879268"));
  CHECK_EQ(comps[pick_schedule(comps, league_ko + 5 * 3600, "")].event_id, std::string("401915417"));
}

// Nine games on 12/9/26, read as one night: ARS 2, RMA 4 once, with its colors.
static void test_cup_night() {
  LiveList live;
  FinalList finals;
  PendingList later;
  int64_t next = -1;
  std::string day = slurp("day_ucl_20261209.json");
  CHECK(parse_live_games(day, live, &next, &finals, &later));
  CHECK_EQ((int) finals.size(), 9);
  int arsenal = 0;
  for (const Final &f : finals)
    if (f.home_id == 359 || f.away_id == 359) {
      arsenal++;
      CHECK_EQ(f.away_abbr + " " + std::to_string(f.away_score) + " " + f.home_abbr + " " +
                   std::to_string(f.home_score),
               std::string("RMA 4 ARS 2"));
    }
  CHECK_EQ(arsenal, 1);
}

// PSG 1, MUN 1 in the semifinal's second leg, 6-5 over both, and then the
// final, one game, 1-1 and 4-3 on penalties.
static void test_ucl_knockouts() {
  const GameSnapshot g = event("event_ucl_leg2_final.json", 160);
  CHECK_EQ(score_line(g), std::string("PSG 1 MUN 1"));
  CHECK_EQ((int) g.soc.through, 1);
  CHECK_EQ(soccer_total(g), std::string("PSG 6-5 agg"));
  CHECK_EQ(status_text(g, TickerOptions(), "").substr(0, 38), std::string("Full time | PSG win 6-5 on aggregate |"));
  CHECK_EQ(decide_splash(playing(g, 1, 1, "90'+5'"), g, true).text, std::string("PSG WINS!"));
  CHECK_EQ(celeb_final_line(g, true), std::string("AGG 6-5"));
  CHECK_EQ((int) event("event_ucl_leg2_final.json", 132).soc.through, -1);

  const GameSnapshot f = event("event_ucl_cup_final.json", 160);
  CHECK_EQ((int) f.soc.leg, 0);
  CHECK_EQ(status_text(f, TickerOptions(), "").substr(0, 56),
           std::string("PSG win 4-3 on penalties | UEFA Champions League, Final "));
  CHECK_EQ(celeb_final_line(f, true), std::string("1-1 (4-3)"));

  // The recap counts the league phase, not the rounds after it.
  SeasonRead r;
  CHECK(parse_season_str(slurp("schedule_ucl_psg_2025.json"), 160, r));
  CHECK_EQ(recap_body(r, Sport::SOCCER, ""), std::string("4-2-2\nwon Final"));
}
#endif

#if LEAGUE_UEL()
// 9/24/25 as ESPN sent it at 7:47 PM UTC: seven games on and two over, each
// listed once, and the Betis pick's game found in its cup.
static void test_cup_night_live() {
  LiveList live;
  FinalList finals;
  PendingList later;
  int64_t next = -1;
  std::string day = slurp("day_uel_live.json");
  CHECK(parse_live_games(day, live, &next, &finals, &later));
  CHECK_EQ((int) live.size(), 7);
  CHECK_EQ((int) finals.size(), 2);
  int betis = 0;
  for (LiveGame &g : live) {
    g.league = (uint8_t) League::UEL;
    if (live_fav_rank(g, {{(uint8_t) (LEAGUE_LALIGA() ? League::LALIGA : League::UEL), 244}}) != 0)
      continue;
    betis++;
    CHECK_EQ(g.away_abbr + " " + std::to_string(g.away_score) + " " + g.home_abbr + " " + std::to_string(g.home_score),
             std::string("NFO 2 BET 1"));
  }
  CHECK_EQ(betis, 1);
}

// CEL win 1-0 at VFB and are out, 4-2 over both.
static void test_uel_knockouts() {
  const GameSnapshot g = event("event_uel_leg2_final.json", 256);
  CHECK_EQ(score_line(g), std::string("CEL 1 VFB 0"));
  CHECK_EQ((int) g.soc.through, -1);
  CHECK_EQ(status_text(g, TickerOptions(), "").substr(0, 38), std::string("Full time | VFB win 4-2 on aggregate |"));
  CHECK_EQ(decide_splash(playing(g, 1, 0, "90'+5'"), g, true).text, std::string(""));
  CHECK(!celeb_team_won(g));
  SeasonRead r;
  CHECK(parse_season_str(slurp("schedule_uel_cel_2025.json"), 256, r));
  CHECK_EQ(recap_body(r, Sport::SOCCER, ""), std::string("3-2-3\nlost Knockout Round"));

  // Celtic and Celta Vigo are both CEL: the team list and a pick go by id.
  CHECK_EQ(pick("uel:256"), std::string("uel:256"));
  CHECK_EQ(pick("uel:85"), std::string(LEAGUE_LALIGA() ? "laliga:85" : "uel:85"));
  CHECK_EQ(picks("uel:256,uel:85"), 2);
}
#endif

int main() {
  for (const Case &c : kCases) {
    test_league(c);
    test_games(c);
  }
  test_off(League::LALIGA, "laliga");
  test_off(League::BUNDESLIGA, "bundesliga");
  test_off(League::SERIEA, "seriea");
  test_off(League::LIGUE1, "ligue1");
  test_off(League::LIGAMX, "ligamx");
  test_off(League::UCL, "ucl");
  test_off(League::UEL, "uel");
  test_off(League::EFLC, "eflc");
  test_off(League::WSL, "wsl");
#if SOCCER_TWO_LEGS()
  test_second_leg_live();
  test_second_leg_final();
#endif
#if LEAGUE_LIGAMX()
  test_liga_mx_final();
  test_liga_mx_seed();
  test_liga_mx_recap();
#endif
#if LEAGUE_UCL()
  test_one_club();
  test_cup_night();
  test_ucl_knockouts();
#endif
#if LEAGUE_UEL()
  test_cup_night_live();
  test_uel_knockouts();
#endif
#if LEAGUE_EFLC()
  test_championship_playoffs();
#endif
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
