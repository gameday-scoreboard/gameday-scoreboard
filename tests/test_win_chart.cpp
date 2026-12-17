// Host tests for the win chance chart (components/gameday/win_chart.h): game
// time from the period and clock, the points kept for each game, and the
// chart laid out for the panel. Build with `make` in tests/.
//
// Expected values are worked out by hand from the header's rules: 15-minute
// quarters and a 15-minute overtime slot in football, the league's quarters
// or college halves and 5-minute overtimes in basketball; a column is
// secs * width / span, a row ((100 - pct) * (h - 1) + 50) / 100.
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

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

static void test_game_secs() {
  GameSnapshot g = football("1", 4, "5:37", 2);
  WinClock fc = win_clock(League::NFL, g);
  CHECK(fc.periods == 4 && fc.period_s == 900 && fc.ot_s == 900);
  // Q4 5:37: three quarters and 9:23 of the fourth
  CHECK(win_game_secs(g, fc) == 3263);
  // Halftime: the end of the second quarter
  CHECK(win_game_secs(football("1", 2, "0:00", 50), fc) == 1800);
  // Kickoff
  CHECK(win_game_secs(football("1", 1, "15:00", 50), fc) == 0);
  // A clock past the period's length counts as its start
  CHECK(win_game_secs(football("1", 1, "16:00", 50), fc) == 0);
  // Overtime at 10:00 (the regular season's): 5 minutes into the 15-minute slot
  CHECK(win_game_secs(football("1", 5, "10:00", 50), fc) == 3900);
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
  // Three points: not enough of the game for a chart
  cs->read(football("p", 1, "14:00", 60), fc);   // 60 s, column 2
  cs->read(football("p", 1, "10:00", 70), fc);   // 300 s, column 10
  cs->read(football("p", 2, "15:00", 40), fc);   // 900 s, column 32
  const WinChart *c = cs->find("p");
  CHECK(!win_plot(*c, false, 128, 42, false).ok);
  cs->read(football("p", 2, "0:00", 30), fc);    // halftime, 1800 s, column 64
  WinPlot p = win_plot(*c, false, 128, 42, false);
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
  WinPlot f = win_plot(*c, false, 128, 42, true);
  CHECK(f.ok && f.y[64] == win_row(30, 42) && f.y[65] == -1 && f.y[127] == -1);
  // Q4 5:37 at 2%: column 116
  cs->read(football("p", 4, "5:37", 2), fc);
  p = win_plot(*c, false, 128, 42, false);
  CHECK(p.y[116] == win_row(2, 42) && p.y[117] == -1);
  // A single panel: two columns' worth of game a column, the later point wins
  WinPlot n = win_plot(*c, false, 64, 46, false);
  CHECK(n.ok && n.y[1] == win_row(60, 46) && n.y[5] == win_row(70, 46) && n.y[58] == win_row(2, 46));
  CHECK(n.ticks[0] == 16);
  // Overtime: the span grows by a slot, so the end of regulation moves left
  cs->read(football("p", 5, "10:00", 80), fc);  // 3900 s of 4500
  p = win_plot(*c, false, 128, 42, false);
  CHECK(p.y[3900 * 128 / 4500] == win_row(80, 42));
  CHECK(p.nticks == 4 && p.ticks[3] == 3600 * 128 / 4500);
  // Sizes it can't draw
  CHECK(!win_plot(*c, false, 200, 42, false).ok);
  CHECK(!win_plot(*c, false, 128, 4, false).ok);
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
  CHECK(c->pct[0] == 30 && c->pct[1] == 30 && c->pct[2] == 20 && c->pct[3] == 40);
  WinPlot away = win_plot(*c, false, 128, 42, false);
  CHECK(away.ok && away.y[2] == win_row(30, 42) && away.y[4] == win_row(30, 42));
  CHECK(away.y[10] == win_row(20, 42) && away.y[32] == win_row(40, 42));
  WinPlot home = win_plot(*c, true, 128, 42, false);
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
  WinPlot f = win_plot(*cs->find("e"), false, 128, 42, true);
  CHECK(f.ok && f.y[85] == win_row(80, 42) && f.y[86] == -1 && f.y[127] == -1);
  // Read again with 1:30 left: 2700 + 810 = 3510 s, within 90 s of the end
  cs->read(football("e", 4, "1:30", 75), fc);   // column 124
  f = win_plot(*cs->find("e"), false, 128, 42, true);
  CHECK(f.y[85] == win_row(80, 42) && f.y[124] == win_row(75, 42));
  CHECK(f.y[125] == win_row(75, 42) && f.y[127] == win_row(75, 42));
  // Not yet over: the line stops at the last reading
  WinPlot p = win_plot(*cs->find("e"), false, 128, 42, false);
  CHECK(p.y[124] == win_row(75, 42) && p.y[125] == -1);
  // One second more left, 3509 s: 91 s short of the end, the line stops
  cs->read(football("o", 1, "14:00", 60), fc);
  cs->read(football("o", 1, "10:00", 70), fc);
  cs->read(football("o", 2, "15:00", 40), fc);
  cs->read(football("o", 4, "1:31", 25), fc);   // column 124
  f = win_plot(*cs->find("o"), false, 128, 42, true);
  CHECK(f.y[124] == win_row(25, 42) && f.y[125] == -1 && f.y[127] == -1);
  // An overtime the panel saw can end on a score before its clock runs out:
  // OT 12:00 is 3600 + 300 = 3900 s of a 4500 s game, column 110
  cs->read(football("o", 5, "12:00", 90), fc);
  f = win_plot(*cs->find("o"), false, 128, 42, true);
  CHECK(f.y[110] == win_row(90, 42) && f.y[111] == win_row(90, 42) && f.y[127] == win_row(90, 42));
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
  test_due();
  printf("win chart: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
