// Host tests for the win chance chart (components/gameday/win_chart.h): game
// time from the period and clock, the points kept for each game, and the
// chart laid out for the panel. Build with `make` in tests/.
//
// Expected values are worked out by hand from the header's rules: 15-minute
// quarters in football, with a 10-minute overtime in the NFL's regular season
// and 15 minutes in its playoffs and in college, the league's quarters
// or college halves and 5-minute overtimes in basketball; a column is
// secs * width / span, a row ((100 - pct) * (h - 1) + 50) / 100.
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "demo.h"
#include "win_chart.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

static GameSnapshot live(Sport sport, const char *event, int period, const char *clock, int pct) {
  GameSnapshot g;
  g.valid = true;
  g.state = GameState::IN;
  g.sport = sport;
  g.event_id = event;
  g.period = period;
  g.display_clock = clock;
  g.team_win_pct = (int8_t) pct;
  return g;
}

static GameSnapshot football(const char *event, int period, const char *clock, int pct) {
  return live(Sport::FOOTBALL, event, period, clock, pct);
}

// The panel watching a stretch of football at one chance: a read every 30 s
// of the game clock after from and before to (game seconds, in regulation).
static void watch(WinCharts *cs, const char *event, int from, int to, int pct, const WinClock &clk) {
  for (int s = from + 30; s < to; s += 30) {
    const int left = 900 - s % 900;
    char text[8];
    snprintf(text, sizeof text, "%d:%02d", left / 60, left % 60);
    cs->read(football(event, s / 900 + 1, text, pct), clk);
  }
}

// The plot of a game the panel read to its last period.
static WinPlot plot(const WinChart &c, bool home, int w, int h, bool final) {
  return win_plot(c, home, w, h, c.last_period, final);
}

static void test_game_secs() {
  GameSnapshot g = football("1", 4, "5:37", 2);
  WinClock fc = win_clock(League::NFL, g);
  CHECK(fc.periods == 4 && fc.period_s == 900 && fc.ot_s == 900 && fc.ot == WinOt::SUDDEN);
  // Q4 5:37: three quarters and 9:23 of the fourth
  CHECK(win_game_secs(g, fc) == 3263);
  // Halftime: the end of the second quarter
  CHECK(win_game_secs(football("1", 2, "0:00", 50), fc) == 1800);
  // Kickoff
  CHECK(win_game_secs(football("1", 1, "15:00", 50), fc) == 0);
  // A clock past the period's length counts as its start
  CHECK(win_game_secs(football("1", 1, "16:00", 50), fc) == 0);
  // A playoff overtime at 10:00: 5 minutes into its 15
  CHECK(win_game_secs(football("1", 5, "10:00", 50), fc) == 3900);
  // The regular season's starts at 10:00, where the fourth quarter ended
  g.regular_season = true;
  WinClock rc = win_clock(League::NFL, g);
  CHECK(rc.ot_s == 600 && win_game_secs(football("1", 5, "10:00", 50), rc) == 3600);
  CHECK(win_game_secs(football("1", 5, "0:00", 50), rc) == 4200);
  // College football's has no clock, in any season
  WinClock cc = win_clock(League::NCAA, g);
  CHECK(cc.ot_s == 900 && cc.ot == WinOt::UNTIMED);
  // Second overtime at 7:30
  CHECK(win_game_secs(football("1", 6, "7:30", 50), fc) == 3600 + 900 + 450);
  // No clock, or no period yet
  CHECK(win_game_secs(football("1", 3, "", 50), fc) == -1);
  CHECK(win_game_secs(football("1", 0, "15:00", 50), fc) == -1);

  // Men's college basketball: two 20-minute halves, from the game itself
  GameSnapshot m = live(Sport::BASKETBALL, "2", 2, "8:27", 60);
  m.nba.regulation = 2;
  WinClock mc = win_clock(League::MCBB, m);
  CHECK(mc.periods == 2 && mc.period_s == 1200 && mc.ot_s == 300);
  CHECK(win_game_secs(m, mc) == 1200 + 693);
  // NBA: 12-minute quarters, the last minute in tenths ("12.3" is 12 s)
  GameSnapshot n = live(Sport::BASKETBALL, "3", 3, "12.3", 60);
  WinClock nc = win_clock(League::NBA, n);
  CHECK(nc.periods == 4 && nc.period_s == 720);
  CHECK(win_game_secs(n, nc) == 2 * 720 + 708);
  // WNBA: 10-minute quarters; overtime 2:00 left is 3 minutes in
  GameSnapshot w = live(Sport::BASKETBALL, "4", 5, "2:00", 60);
  WinClock wc = win_clock(League::WNBA, w);
  CHECK(wc.period_s == 600);
  CHECK(win_game_secs(w, wc) == 2400 + 180);
  // Hockey has no chart
  GameSnapshot h = live(Sport::HOCKEY, "5", 2, "10:00", 60);
  WinClock hc = win_clock(League::NHL, h);
  CHECK(hc.periods == 0);
  CHECK(win_game_secs(h, hc) == -1);
}

// A chance ESPN can't send (0 or 100: the parser keeps 1 to 99) or none
// at all leaves the chart alone.
static void test_out_of_range() {
  WinCharts *cs = new WinCharts();
  WinClock fc = win_clock(League::NFL, football("r", 1, "15:00", 50));
  cs->read(football("r", 1, "14:00", 0), fc);
  cs->read(football("r", 1, "13:00", 100), fc);
  cs->read(football("r", 1, "12:00", -1), fc);
  CHECK(cs->find("r") == nullptr && cs->version == 0);
  cs->read(football("r", 1, "11:00", 1), fc);
  cs->read(football("r", 1, "10:00", 99), fc);
  const WinChart *c = cs->find("r");
  CHECK(c != nullptr && c->n == 2 && c->pct[0] == 1 && c->pct[1] == 99);
  // An invalid read or a game with no period yet adds nothing
  GameSnapshot bad = football("r", 1, "9:00", 40);
  bad.valid = false;
  cs->read(bad, fc);
  cs->read(football("r", 0, "9:00", 40), fc);
  CHECK(c->n == 2);
  delete cs;
}

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static std::string root_id(const std::string &json) {
  size_t at = json.find("\"id\":\"");
  if (at == std::string::npos)
    return "";
  at += 6;
  return json.substr(at, json.find('"', at) - at);
}

// Real ESPN documents: football and basketball both send lastPlay's
// probability, so both sports get the chart.
static void test_fixtures() {
  GameSnapshot kc;
  std::string sack = slurp("fixtures/event_nfl_sack.json");
  CHECK(parse_event_str(sack, Sport::FOOTBALL, 12, kc, root_id(sack)));  // KC at home, Q4 7:20
  WinClock fc = win_clock(League::NFL, kc);
  CHECK(win_game_secs(kc, fc) == 2700 + 460);
  CHECK(kc.team_win_pct == 99);  // ESPN's 0.9989, held under 100
  // The season type the overtime's length comes from: a regular-season
  // overtime, and the Super Bowl
  GameSnapshot ot, sb;
  std::string ot_doc = slurp("fixtures/event_nfl_ot.json");
  std::string sb_doc = slurp("fixtures/event_nfl_super_bowl.json");
  CHECK(parse_event_str(ot_doc, Sport::FOOTBALL, 6, ot, root_id(ot_doc)));
  CHECK(ot.regular_season && ot.period == 5 && win_clock(League::NFL, ot).ot_s == 600);
  CHECK(parse_event_str(sb_doc, Sport::FOOTBALL, 17, sb, root_id(sb_doc)));
  CHECK(!sb.regular_season && win_clock(League::NFL, sb).ot_s == 900);

  // WNBA: ATL at home, 4.5 left in the 2nd (10-minute quarters), then halftime
  GameSnapshot atl, half;
  std::string live = slurp("fixtures/event_wnba_live.json");
  std::string ht = slurp("fixtures/event_wnba_half.json");
  CHECK(parse_event_str(live, Sport::BASKETBALL, 20, atl, root_id(live)));
  CHECK(parse_event_str(ht, Sport::BASKETBALL, 20, half, root_id(ht)));
  WinClock wc = win_clock(League::WNBA, atl);
  CHECK(wc.periods == 4 && wc.period_s == 600);
  CHECK(win_game_secs(atl, wc) == 600 + 596);
  CHECK(atl.team_win_pct == 65);
  CHECK(win_game_secs(half, wc) == 1200);
  CHECK(half.team_win_pct == 67);
  CHECK(win_chart_due(half) && !win_chart_due(atl));
  WinCharts *cs = new WinCharts();
  cs->read(atl, wc);
  cs->read(half, wc);
  const WinChart *c = cs->find(atl.event_id);
  CHECK(c != nullptr && c->n == 2 && c->secs[1] == 1200 && c->pct[1] == 67);
  // From NY's side the same game reads 100 less
  GameSnapshot ny;
  CHECK(parse_event_str(ht, Sport::BASKETBALL, 9, ny, root_id(ht)));
  CHECK(ny.team_win_pct == 33);
  delete cs;
}

static void test_record() {
  WinCharts *cs = new WinCharts();
  WinClock fc = win_clock(League::NFL, football("e", 1, "15:00", 50));
  // Nothing recorded before the start, after the final, or without a chance
  GameSnapshot pre = football("e", 1, "15:00", 50);
  pre.state = GameState::PRE;
  cs->read(pre, fc);
  GameSnapshot none = football("e", 1, "14:00", -1);
  cs->read(none, fc);
  CHECK(cs->find("e") == nullptr);
  CHECK(cs->version == 0);

  cs->read(football("e", 1, "14:00", 50), fc);
  const WinChart *c = cs->find("e");
  CHECK(c != nullptr && c->n == 1 && c->secs[0] == 60 && c->pct[0] == 50);
  const uint32_t v = cs->version;
  CHECK(v > 0);
  // The same chance three times: the flat stretch keeps two points, its
  // ends, and the second moves along
  cs->read(football("e", 1, "13:00", 55), fc);
  cs->read(football("e", 1, "12:00", 55), fc);
  cs->read(football("e", 1, "11:00", 55), fc);
  CHECK(c->n == 3);
  CHECK(c->secs[1] == 120 && c->secs[2] == 240 && c->pct[2] == 55);
  CHECK(cs->version > v);
  // The clock put back a few seconds: the last point changes its chance,
  // no new point
  cs->read(football("e", 1, "11:05", 60), fc);
  CHECK(c->n == 3 && c->secs[2] == 240 && c->pct[2] == 60);
  // The same read again changes nothing
  const uint32_t v2 = cs->version;
  cs->read(football("e", 1, "11:05", 60), fc);
  CHECK(cs->version == v2);
  // An event id too long to keep is left out
  cs->read(football("0123456789012345678901234567", 1, "10:00", 50), fc);
  CHECK(cs->find("0123456789012345678901234567") == nullptr);
  delete cs;
}

static void test_full() {
  WinCharts *cs = new WinCharts();
  WinClock fc = win_clock(League::NFL, football("f", 1, "15:00", 50));
  // 300 reads 10 s apart, the chance going up and down, so none merge
  int kept_last = -1;
  for (int i = 1; i <= 300; i++) {
    GameSnapshot g = football("f", 1 + (i * 10) / 900, "0:00", 40 + (i % 2) * 20);
    int secs = i * 10;
    g.period = secs / 900 + 1;
    int left = 900 - secs % 900;
    char clk[8];
    snprintf(clk, sizeof clk, "%d:%02d", left / 60, left % 60);
    g.display_clock = clk;
    cs->read(g, fc);
    kept_last = secs;
  }
  const WinChart *c = cs->find("f");
  CHECK(c != nullptr);
  // Full at 256, halved to 128, then 44 more: 172
  CHECK(c->n == 172);
  CHECK(c->secs[c->n - 1] == kept_last);
  // Still in time order
  bool ordered = true;
  for (int i = 1; i < c->n; i++)
    if (c->secs[i] <= c->secs[i - 1])
      ordered = false;
  CHECK(ordered);
  delete cs;
}

static void test_games() {
  WinCharts *cs = new WinCharts();
  WinClock fc = win_clock(League::NFL, football("a", 1, "15:00", 50));
  cs->read(football("a", 1, "14:00", 50), fc);
  cs->read(football("b", 1, "14:00", 50), fc);
  cs->read(football("c", 1, "14:00", 50), fc);
  cs->read(football("d", 1, "14:00", 50), fc);
  // a read again, so b is now the least recently read
  cs->read(football("a", 1, "13:00", 52), fc);
  cs->read(football("e", 1, "14:00", 50), fc);
  CHECK(cs->find("a") != nullptr);
  CHECK(cs->find("b") == nullptr);
  CHECK(cs->find("c") != nullptr && cs->find("d") != nullptr && cs->find("e") != nullptr);
  // The new game starts empty in b's place
  CHECK(cs->find("e")->n == 1);
  CHECK(cs->find("") == nullptr);
  delete cs;
}

static void test_plot() {
  CHECK(win_row(50, 42) == 21);
  CHECK(win_row(99, 42) == 0);
  CHECK(win_row(1, 42) == 41);
  CHECK(win_row(2, 42) == 40);

  WinCharts *cs = new WinCharts();
  WinClock fc = win_clock(League::NFL, football("p", 1, "15:00", 50));
  cs->read(football("p", 1, "14:00", 60), fc);  // 60 s, column 2
  watch(cs, "p", 60, 300, 60, fc);              // to 270 s, column 9
  cs->read(football("p", 1, "10:00", 70), fc);  // 300 s, column 10
  // Points in three columns: not enough of the game for a chart
  const WinChart *c = cs->find("p");
  CHECK(!plot(*c, false, 128, 42, false).ok);
  watch(cs, "p", 300, 900, 70, fc);
  cs->read(football("p", 2, "15:00", 40), fc);  // 900 s, column 32
  watch(cs, "p", 900, 1800, 40, fc);
  cs->read(football("p", 2, "0:00", 30), fc);   // halftime, 1800 s, column 64
  WinPlot p = plot(*c, false, 128, 42, false);
  CHECK(p.ok && p.w == 128 && p.h == 42 && p.mid == 21);
  CHECK(p.y[0] == -1 && p.y[1] == -1);
  CHECK(p.y[2] == win_row(60, 42));
  // Carried on between points
  CHECK(p.y[5] == win_row(60, 42));
  CHECK(p.y[10] == win_row(70, 42));
  CHECK(p.y[31] == win_row(70, 42));
  CHECK(p.y[32] == win_row(40, 42));
  CHECK(p.y[64] == win_row(30, 42));
  // Nothing past halftime yet
  CHECK(p.y[65] == -1 && p.y[127] == -1);
  // Quarter lines at 32, 64 and 96
  CHECK(p.nticks == 3 && p.ticks[0] == 32 && p.ticks[1] == 64 && p.ticks[2] == 96);
  // A final whose last reading is at halftime: the second half was never
  // seen, so the line stops at the half instead of running flat to the edge
  WinPlot f = plot(*c, false, 128, 42, true);
  CHECK(f.ok && f.y[64] == win_row(30, 42) && f.y[65] == -1 && f.y[127] == -1);
  // Q4 5:37 at 2%: column 116
  cs->read(football("p", 4, "5:37", 2), fc);
  p = plot(*c, false, 128, 42, false);
  CHECK(p.y[116] == win_row(2, 42) && p.y[117] == -1);
  // A single panel: two columns' worth of game a column, the later point wins
  WinPlot n = plot(*c, false, 64, 46, false);
  CHECK(n.ok && n.y[1] == win_row(60, 46) && n.y[5] == win_row(70, 46) && n.y[58] == win_row(2, 46));
  CHECK(n.ticks[0] == 16);
  // Overtime: the span grows by a slot, so the end of regulation moves left
  cs->read(football("p", 5, "10:00", 80), fc);  // 3900 s of 4500
  p = plot(*c, false, 128, 42, false);
  CHECK(p.y[3900 * 128 / 4500] == win_row(80, 42));
  CHECK(p.nticks == 4 && p.ticks[3] == 3600 * 128 / 4500);
  // Sizes it can't draw
  CHECK(!plot(*c, false, 200, 42, false).ok);
  CHECK(!plot(*c, false, 128, 4, false).ok);
  delete cs;
}

static void test_due() {
  GameSnapshot g = football("d", 2, "0:00", 50);
  CHECK(!win_chart_due(g));
  g.short_detail = "Halftime";
  CHECK(win_chart_due(g));
  g.state = GameState::POST;
  g.completed = false;
  CHECK(!win_chart_due(g));
  g.completed = true;
  CHECK(win_chart_due(g));
  GameSnapshot b = live(Sport::BASKETBALL, "b", 2, "0.0", 50);
  b.nba.phase = Phase::HALFTIME;
  CHECK(win_chart_due(b));
  GameSnapshot h = live(Sport::HOCKEY, "h", 3, "0:00", 50);
  h.state = GameState::POST;
  h.completed = true;
  CHECK(!win_chart_due(h));
}

// Two favorites in one game: the board can follow it from either side, and
// ESPN's chance is for the side followed. Every point is kept for the side
// the game was first read from, and the plot is laid out for the side the
// board follows now.
static GameSnapshot side(bool home, const char *clock, int period, int pct) {
  GameSnapshot g = football("s", period, clock, pct);
  g.team_home = home;
  return g;
}

static void test_sides() {
  WinCharts *cs = new WinCharts();
  WinClock fc = win_clock(League::NFL, side(false, "15:00", 1, 50));
  cs->read(side(false, "14:00", 1, 30), fc);  // away 30%, 60 s, column 2
  cs->read(side(true, "13:00", 1, 70), fc);   // home 70% is away 30%, 120 s, column 4
  cs->read(side(true, "10:00", 1, 80), fc);   // away 20%, 300 s, column 10
  cs->read(side(false, "15:00", 2, 40), fc);  // away 40%, 900 s, column 32
  const WinChart *c = cs->find("s");
  CHECK(c != nullptr && !c->home && c->n == 4);
  CHECK(c->chance(0) == 30 && c->chance(1) == 30 && c->chance(2) == 20 && c->chance(3) == 40);
  WinPlot away = plot(*c, false, 128, 42, false);
  CHECK(away.ok && away.y[2] == win_row(30, 42) && away.y[4] == win_row(30, 42));
  CHECK(away.y[10] == win_row(20, 42) && away.y[32] == win_row(40, 42));
  WinPlot home = plot(*c, true, 128, 42, false);
  CHECK(home.ok && home.y[2] == win_row(70, 42) && home.y[4] == win_row(70, 42));
  CHECK(home.y[10] == win_row(80, 42) && home.y[32] == win_row(60, 42));
  // A game first read from the home side keeps home's chance
  GameSnapshot h = football("h", 1, "14:00", 65);
  h.team_home = true;
  cs->read(h, fc);
  const WinChart *hc = cs->find("h");
  CHECK(hc != nullptr && hc->home && hc->n == 1 && hc->pct[0] == 65);
  delete cs;
}

// At the final the line runs to the right edge only when the panel saw the
// game to its end. Columns worked out by hand: NFL, 3600 s over 128 columns.
static void test_final_edge() {
  WinCharts *cs = new WinCharts();
  WinClock fc = win_clock(League::NFL, football("e", 1, "15:00", 50));
  // Last read late in the 3rd: Q3 5:00 is 1800 + 600 = 2400 s, column 85
  cs->read(football("e", 1, "14:00", 60), fc);  // 60 s, column 2
  cs->read(football("e", 1, "10:00", 70), fc);  // 300 s, column 10
  cs->read(football("e", 2, "15:00", 40), fc);  // 900 s, column 32
  cs->read(football("e", 3, "5:00", 80), fc);   // 2400 s, column 85
  WinPlot f = plot(*cs->find("e"), false, 128, 42, true);
  CHECK(f.ok && f.y[85] == win_row(80, 42) && f.y[86] == -1 && f.y[127] == -1);
  // Read again with 1:30 left: 2700 + 810 = 3510 s, within 90 s of the end
  cs->read(football("e", 4, "1:30", 75), fc);   // column 124
  f = plot(*cs->find("e"), false, 128, 42, true);
  CHECK(f.y[85] == win_row(80, 42) && f.y[124] == win_row(75, 42));
  CHECK(f.y[125] == win_row(75, 42) && f.y[127] == win_row(75, 42));
  // Not yet over: the line stops at the last reading
  WinPlot p = plot(*cs->find("e"), false, 128, 42, false);
  CHECK(p.y[124] == win_row(75, 42) && p.y[125] == -1);
  // One second more left, 3509 s: 91 s short of the end, the line stops
  cs->read(football("o", 1, "14:00", 60), fc);
  cs->read(football("o", 1, "10:00", 70), fc);
  cs->read(football("o", 2, "15:00", 40), fc);
  cs->read(football("o", 4, "1:31", 25), fc);   // column 124
  f = plot(*cs->find("o"), false, 128, 42, true);
  CHECK(f.y[124] == win_row(25, 42) && f.y[125] == -1 && f.y[127] == -1);
  // An overtime the panel saw can end on a score before its clock runs out:
  // OT 12:00 is 3600 + 300 = 3900 s of a 4500 s game, column 110
  cs->read(football("o", 5, "12:00", 90), fc);
  f = plot(*cs->find("o"), false, 128, 42, true);
  CHECK(f.y[110] == win_row(90, 42) && f.y[111] == win_row(90, 42) && f.y[127] == win_row(90, 42));
  // Basketball plays an overtime out: last read with 4:00 left in it, the rest
  // was never seen. NBA: 2880 + 60 = 2940 s of 3180, column 118
  GameSnapshot b = live(Sport::BASKETBALL, "b", 4, "3:00", 60);
  WinClock bc = win_clock(League::NBA, b);
  cs->read(b, bc);  // 2700 s, column 108
  cs->read(live(Sport::BASKETBALL, "b", 4, "2:00", 55), bc);
  cs->read(live(Sport::BASKETBALL, "b", 4, "1:00", 45), bc);
  cs->read(live(Sport::BASKETBALL, "b", 4, "0:00", 50), bc);
  cs->read(live(Sport::BASKETBALL, "b", 5, "4:00", 70), bc);
  f = plot(*cs->find("b"), false, 128, 42, true);
  CHECK(f.ok && f.y[118] == win_row(70, 42) && f.y[119] == -1 && f.y[127] == -1);
  delete cs;
}

// The panel misses an overtime and comes back at Final/OT: the chart is as
// long as the game was, and the line stops where the panel last saw it.
static void test_missed_overtime() {
  WinCharts *cs = new WinCharts();
  WinClock fc = win_clock(League::NFL, football("m", 1, "15:00", 50));
  cs->read(football("m", 1, "14:00", 60), fc);
  cs->read(football("m", 1, "10:00", 70), fc);
  cs->read(football("m", 2, "15:00", 40), fc);
  cs->read(football("m", 4, "0:30", 85), fc);  // 3570 s
  const WinChart *c = cs->find("m");
  // A playoff final in its fifth period: 3570 of 4500 s is column 101, and the
  // fourth quarter ends at 3600 s, column 102
  WinPlot f = win_plot(*c, false, 128, 42, 5, true);
  CHECK(f.ok && f.y[101] == win_row(85, 42) && f.y[102] == -1 && f.y[127] == -1);
  CHECK(f.nticks == 4 && f.ticks[3] == 102);
  // The same game over in four quarters was seen to its end
  f = win_plot(*c, false, 128, 42, 4, true);
  CHECK(f.y[126] == win_row(85, 42) && f.y[127] == win_row(85, 42) && f.nticks == 3);
  // A final without a period, or with nonsense in it, goes by the last read
  CHECK(win_plot(*c, false, 128, 42, 0, true).y[127] == win_row(85, 42));
  CHECK(win_plot(*c, false, 128, 42, 2000000000, true).nticks == 3);
  // Last read as the fourth quarter ran out
  cs->read(football("m", 4, "0:00", 50), fc);  // 3600 s
  f = win_plot(*c, false, 128, 42, 5, true);
  CHECK(f.y[102] == win_row(50, 42) && f.y[103] == -1 && f.y[127] == -1);

  // College: the first overtime seen, the second missed. 4500 of 5400 s is
  // column 106
  GameSnapshot g = football("n", 4, "1:00", 60);
  WinClock nc = win_clock(League::NCAA, g);
  cs->read(g, nc);  // 3540 s, column 83
  cs->read(football("n", 4, "0:30", 55), nc);
  cs->read(football("n", 4, "0:00", 50), nc);
  cs->read(football("n", 5, "0:00", 45), nc);
  const WinChart *n = cs->find("n");
  f = win_plot(*n, false, 128, 42, 6, true);
  CHECK(f.y[106] == win_row(45, 42) && f.y[107] == -1 && f.y[127] == -1);
  f = win_plot(*n, false, 128, 42, 5, true);
  CHECK(f.y[127] == win_row(45, 42));
  delete cs;
}

// Play the panel missed in the middle of a game leaves its columns empty.
static void test_gap() {
  WinCharts *cs = new WinCharts();
  WinClock fc = win_clock(League::NFL, football("g", 1, "15:00", 50));
  cs->read(football("g", 1, "14:00", 60), fc);  // 60 s, column 2
  watch(cs, "g", 60, 1500, 60, fc);             // to 1470 s, column 52
  cs->read(football("g", 2, "5:00", 45), fc);   // 1500 s, column 53
  cs->read(football("g", 3, "5:00", 45), fc);   // back at 2400 s, column 85
  watch(cs, "g", 2400, 3600, 45, fc);
  cs->read(football("g", 4, "0:00", 1), fc);
  const WinChart *c = cs->find("g");
  WinPlot p = plot(*c, false, 128, 42, true);
  CHECK(p.ok && p.y[2] == win_row(60, 42) && p.y[52] == win_row(60, 42));
  CHECK(p.y[53] == win_row(45, 42) && p.y[54] == -1 && p.y[70] == -1 && p.y[84] == -1);
  CHECK(p.y[85] == win_row(45, 42) && p.y[100] == win_row(45, 42) && p.y[127] == win_row(1, 42));
  // From the other side of the game the same columns are empty
  WinPlot h = plot(*c, true, 128, 42, true);
  CHECK(h.y[53] == win_row(55, 42) && h.y[54] == -1 && h.y[84] == -1 && h.y[85] == win_row(55, 42));
  // ESPN changing its mind about the play the panel came back on
  cs->read(football("r", 1, "14:00", 60), fc);
  cs->read(football("r", 2, "15:00", 60), fc);
  cs->read(football("r", 2, "15:00", 30), fc);
  const WinChart *r = cs->find("r");
  CHECK(r->n == 2 && r->gap(1) && r->chance(1) == 30);

  // Two minutes of game clock between reads is still the game going by, a
  // second more isn't
  cs->read(football("s", 1, "14:00", 60), fc);
  cs->read(football("s", 1, "12:00", 50), fc);  // 180 s
  cs->read(football("s", 1, "9:59", 40), fc);   // 301 s
  const WinChart *s = cs->find("s");
  CHECK(s->n == 3 && !s->gap(0) && !s->gap(1) && s->gap(2));
  // Even the shortest gap leaves a column empty on a single panel, at 56 s a
  // column: 180 s is column 3, 301 s column 5
  cs->read(football("s", 1, "8:40", 45), fc);   // 380 s, column 6
  WinPlot n = plot(*s, false, 64, 46, false);
  CHECK(n.ok && n.y[3] == win_row(50, 46) && n.y[4] == -1 && n.y[5] == win_row(40, 46));
  delete cs;
}

// Going into overtime isn't a gap: the NFL's regular-season one starts at
// 10:00, and college football's shows 0:00 from its first play.
static void test_overtime_start() {
  WinCharts *cs = new WinCharts();
  GameSnapshot g = football("o", 4, "0:20", 50);
  g.regular_season = true;
  WinClock rc = win_clock(League::NFL, g);
  cs->read(g, rc);                                 // 3580 s
  cs->read(football("o", 5, "9:30", 60), rc);      // 3630 s
  CHECK(cs->find("o")->n == 2 && !cs->find("o")->gap(1));
  // A playoff one starts at 15:00, so 9:30 is five and a half minutes missed
  WinClock fc = win_clock(League::NFL, football("q", 1, "15:00", 50));
  cs->read(football("q", 4, "0:20", 50), fc);
  cs->read(football("q", 5, "9:30", 60), fc);
  CHECK(cs->find("q")->gap(1));

  WinClock nc = win_clock(League::NCAA, g);
  cs->read(football("c", 4, "0:20", 50), nc);
  cs->read(football("c", 5, "0:00", 60), nc);
  cs->read(football("c", 6, "0:00", 70), nc);
  const WinChart *c = cs->find("c");
  CHECK(c->n == 3 && !c->gap(1) && !c->gap(2));
  // The first overtime missed, and the end of the fourth quarter missed
  cs->read(football("d", 4, "0:20", 50), nc);
  cs->read(football("d", 6, "0:00", 70), nc);
  CHECK(cs->find("d")->gap(1));
  cs->read(football("e", 4, "3:00", 50), nc);
  cs->read(football("e", 5, "0:00", 70), nc);
  CHECK(cs->find("e")->gap(1));
  delete cs;
}

// A chart that fills up and drops every other point keeps its gaps, as wide
// as they were.
static void test_full_gap() {
  WinCharts *cs = new WinCharts();
  WinClock fc = win_clock(League::NFL, football("f", 1, "15:00", 50));
  for (int s = 10; s <= 3590; s += 10) {
    if (s > 1010 && s < 1500)
      continue;
    const int left = 900 - s % 900;
    char text[8];
    snprintf(text, sizeof text, "%d:%02d", left / 60, left % 60);
    cs->read(football("f", s / 900 + 1, text, 40 + (s / 10 % 2) * 20), fc);
  }
  const WinChart *c = cs->find("f");
  int gaps = 0, at = 0;
  for (int i = 0; i < c->n; i++)
    if (c->gap(i)) {
      gaps++;
      at = i;
    }
  // 310 reads: past 256, so the halving ran
  CHECK(c->n < 256 && gaps == 1 && c->secs[at] == 1500 && c->secs[at - 1] == 1010);
  // 1010 s is column 35, 1500 s column 53
  WinPlot p = plot(*c, false, 128, 42, true);
  CHECK(p.y[34] >= 0 && p.y[35] >= 0 && p.y[36] == -1 && p.y[52] == -1 && p.y[53] >= 0 && p.y[54] >= 0);
  delete cs;
}

// The demo build's script read the way the panel plays it (demo.h): its steps
// jump up to 1305 s of game clock, and the final's chart is still one line from
// kickoff to the right edge.
static void play_demo(WinCharts *cs, const char *event, League league, bool scripted) {
  for (const DemoStep &d : kDemoSteps) {
    GameSnapshot g = football(event, d.period, d.clock, d.win);
    g.state = d.state;
    g.completed = d.state == GameState::POST;
    g.team_home = true;
    cs->read(g, win_clock(league, g), scripted);
  }
}

static int empty_columns(const WinPlot &p) {
  int n = 0;
  for (int x = 0; x < p.w; x++)
    n += p.y[x] < 0;
  return n;
}

static void test_demo_script() {
  const int period = kDemoSteps[kDemoStepCount - 1].period;
  WinCharts *cs = new WinCharts();
  for (League league : {League::NFL, League::NCAA}) {
    const char *event = league == League::NFL ? "demo-1" : "demo-2";
    play_demo(cs, event, league, true);
    const WinChart *c = cs->find(event);
    CHECK(c != nullptr);
    if (c == nullptr)
      continue;
    // Every live step is a point of its own, with no gap before it
    CHECK(c->n == kDemoStepCount - 2);
    for (int i = 0; i < c->n; i++)
      CHECK(!c->gap(i));
    const WinPlot p = win_plot(*c, true, 128, 42, period, true);
    CHECK(p.ok && empty_columns(p) == 0);
    // Kickoff at 55%; 74% from Q1 9:35 (325 s, column 11) to the field goal
    // at Q1 2:10 (770 s, column 27); halftime's 71% (column 64) up to Q4 8:15
    // (3105 s, column 110); 96% from Q4 1:20 (3520 s, column 125) to the edge
    CHECK(p.y[0] == win_row(55, 42) && p.y[10] == win_row(55, 42));
    CHECK(p.y[11] == win_row(74, 42) && p.y[26] == win_row(74, 42) && p.y[27] == win_row(68, 42));
    CHECK(p.y[64] == win_row(71, 42) && p.y[109] == win_row(71, 42) && p.y[110] == win_row(91, 42));
    CHECK(p.y[125] == win_row(96, 42) && p.y[127] == win_row(96, 42));
    const WinPlot n = win_plot(*c, true, 64, 46, period, true);
    CHECK(n.ok && empty_columns(n) == 0);
  }
  // The same reads from a real game are play the panel missed
  play_demo(cs, "real", League::NFL, false);
  const WinChart *r = cs->find("real");
  CHECK(r != nullptr && r->gap(1) && empty_columns(win_plot(*r, true, 128, 42, period, true)) > 0);
  delete cs;
}

int main() {
  test_game_secs();
  test_out_of_range();
  test_fixtures();
  test_record();
  test_full();
  test_games();
  test_plot();
  test_sides();
  test_final_edge();
  test_missed_overtime();
  test_gap();
  test_overtime_start();
  test_full_gap();
  test_demo_script();
  test_due();
  printf("win chart: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
