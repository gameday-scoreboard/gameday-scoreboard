// Host tests for lacrosse (sport_lacrosse.cpp, lacrosse.h and the rules other
// files keep), on recorded ESPN documents. No live game has been recorded: a
// game under way here is a real final wound back by hand, with ESPN's words
// for the clock taken from its other sports. Build with `make` in tests/.
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ArduinoJson.h"
#include "best_game.h"
#include "celeb_now.h"
#include "celebrate.h"
#include "celebrate_fx.h"
#include "favorites.h"
#include "game_leaders.h"
#include "games_feed.h"
#include "games_view.h"
#include "ha_events.h"
#include "lacrosse.h"
#include "line_score.h"
#include "offseason.h"
#include "playlists.h"
#include "recap.h"
#include "row_text.h"
#include "score_log.h"
#include "season.h"
#include "set_request.h"
#include "team_up.h"
#include "tv_delay.h"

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

// A build with no lacrosse league has no lacrosse: no word, no row, no name.
static void test_off() {
  CHECK(kSportCount == (SPORT_LACROSSE() ? 8 : 7));
  CHECK(sport_row_from_key("lacrosse") == (SPORT_LACROSSE() ? 8 : 0));
  CHECK(is_lacrosse(Sport::LACROSSE) == (bool) SPORT_LACROSSE());
  CHECK(!is_lacrosse(Sport::HOCKEY));
  CHECK_EQ(std::string(kSportRowNames[0]), std::string("All football"));
  CHECK_EQ(std::string(kSportRowNames[6]), std::string("All golf"));
}

#if SPORT_LACROSSE()

static std::string slurp(const std::string &path) {
  std::ifstream f("fixtures/" + path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static std::tm utc_tm(int64_t t) {
  std::time_t tt = (std::time_t) t;
  std::tm out{};
#ifdef _WIN32
  gmtime_s(&out, &tt);
#else
  gmtime_r(&tt, &out);
#endif
  return out;
}

static GameSnapshot event(const char *file, uint32_t team) {
  GameSnapshot s;
  CHECK(parse_event_str(slurp(file), Sport::LACROSSE, team, s));
  return s;
}

// A recorded final wound back to the given quarter: the finished quarters'
// real goals, and ours and theirs so far in this one.
[[maybe_unused]] static GameSnapshot playing(GameSnapshot g, int quarter, int ours, int theirs, const char *clock,
                                             const char *detail) {
  g.state = GameState::IN;
  g.completed = g.team_winner = false;
  g.period = (uint8_t) quarter;
  g.display_clock = clock;
  g.short_detail = detail;
  g.team_line_count = g.opp_line_count = (uint8_t) quarter;
  g.team_lines[quarter - 1] = (uint8_t) ours;
  g.opp_lines[quarter - 1] = (uint8_t) theirs;
  g.team_score = g.opp_score = 0;
  for (int i = 0; i < quarter; i++) {
    g.team_score += g.team_lines[i];
    g.opp_score += g.opp_lines[i];
  }
  return g;
}

static std::string row(const GameSnapshot &g, int form = 0) {
  RowLines r = row_lines(g, RowOptions(), g.state == GameState::IN);
  return r.n == 0 ? "" : r.line[0].form(form);
}

static void test_sport() {
  CHECK_EQ((int) Sport::LACROSSE, 7);
  CHECK_EQ(std::string(kSportKeys[7]), std::string("lacrosse"));
  CHECK_EQ(std::string(kSportRowNames[7]), std::string("All lacrosse"));
  // Home Assistant's select, which compares a playlist's name with every row's.
  CHECK(list_is_option("Sundays", "Sundays") && !list_is_option("Sundays", "Hoops"));
  const uint8_t row = 1u << (uint8_t) Sport::LACROSSE;
  CHECK_EQ(list_option_name("All lacrosse", row, 0), std::string("All lacrosse playlist"));
  CHECK_EQ(list_option_name("All lacrosse", 0, 0), std::string("All lacrosse"));
  CHECK(list_is_option("All lacrosse", "All lacrosse playlist"));
  CHECK_EQ(std::string(ha_sport(Sport::LACROSSE)), std::string("lacrosse"));
  CHECK_EQ(std::string(remote_sport_key(7)), std::string("lacrosse"));
  CHECK(leaders_stage(GameSnapshot()) == LeadersStage::NONE);
}

// The goal: the show, its words over the goal at every size, and Celebrate now.
static void test_goal_show() {
  const CelebPlan now = celeb_now_plan(CelebLevel::FULL, true, Sport::LACROSSE, 0x582C83);
  CHECK(now.kind == CelebKind::LAX_GOAL && now.text == "GOAL!" && now.duration_ms == kCelebLaxGoalMs);
  CHECK(celeb_animated(CelebKind::LAX_GOAL) && !celeb_is_art(CelebKind::LAX_GOAL));
  // Goals come all game long: another panel's owner hears of the win, not of each.
  CHECK(!team_celeb_kind(CelebKind::LAX_GOAL) && team_celeb_kind(CelebKind::WIN));
  static const int kSizes[][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
  for (const auto &size : kSizes) {
    const int w = size[0], h = size[1];
    std::vector<uint16_t> px((size_t) w * h);
    CelebFrame f{px.data(), w, h, w};
    Celebration c;
    c.start(now, w, h, 7);
    size_t lit_before = 0, lit_after = 0;
    int frames = 0;
    for (float t = 0; c.running() && frames < 400; t += 1.0f / 30, frames++) {
      c.step(1.0f / 30);
      c.render(f);
      size_t lit = 0;
      for (uint16_t p : px)
        lit += p != 0;
      if (frames == 10)
        lit_before = lit;
      if (frames == 30)
        lit_after = lit;
    }
    CHECK(frames >= 100 && frames <= 110);
    CHECK(lit_before > 200 && lit_after > 200);
    const CelebLabel label = celeb_label(CelebKind::LAX_GOAL, "GOAL!", "", w, h);
    CHECK(label.place.y >= 0 && label.place.y < h / 3);
  }
}

static void test_quarters_of(const char *team, const char *opp) {
  GameSnapshot g;
  g.valid = true;
  g.sport = Sport::LACROSSE;
  g.state = GameState::IN;
  g.team_abbr = team;
  g.opp_abbr = opp;
  g.short_detail = "8:00 - 2nd";
  g.period = 2;
  // One quarter in, the quarters are the score.
  g.team_line_count = g.opp_line_count = 1;
  g.team_lines[0] = 3;
  g.opp_lines[0] = 1;
  CHECK_EQ((int) lacrosse_quarters(g).n, 0);
  // The second joins with its first goal, or once it is over.
  g.team_line_count = g.opp_line_count = 2;
  CHECK_EQ((int) lacrosse_quarters(g).n, 0);
  g.short_detail = "Halftime";
  CHECK_EQ((int) lacrosse_quarters(g).n, 2);
  g.short_detail = "7:40 - 2nd";
  g.opp_lines[1] = 1;
  CHECK_EQ((int) lacrosse_quarters(g).n, 2);
  char forms[3][kLacrosseRowMax];
  lacrosse_row_forms(g, forms);
  CHECK_EQ(std::string(forms[0]), std::string(team) + " 3 0 | " + opp + " 1 1");
  CHECK_EQ(std::string(forms[1]), std::string(team) + " 3 0|" + opp + " 1 1");
  CHECK_EQ(std::string(forms[2]), std::string("3-1 0-1"));
  // Overtimes share a column, and the longest row there can be fits whole.
  g.period = 8;
  g.team_line_count = g.opp_line_count = 8;
  for (int i = 0; i < 8; i++)
    g.team_lines[i] = g.opp_lines[i] = 60;
  const LacrosseQuarters q = lacrosse_quarters(g);
  CHECK_EQ((int) q.n, 5);
  CHECK_EQ((int) q.team[4], 240);
  g.team_abbr = g.opp_abbr = "ABCDEFGH";
  lacrosse_row_forms(g, forms);
  CHECK_EQ(std::string(forms[0]), std::string("ABCDEF 60 60 60 60 240 | ABCDEF 60 60 60 60 240"));
  CHECK_EQ(std::string(forms[2]), std::string("60-60 60-60 60-60 60-60 240-240"));
}

// The box score of a 64 wide board: its digits, in the two colors.
static void test_grid() {
  LacrosseQuarters q;
  CHECK(!lacrosse_grid_fits(q));
  q.n = 4;
  const uint8_t us[] = {3, 2, 3, 1}, them[] = {1, 2, 2, 4};
  for (int i = 0; i < 4; i++) {
    q.team[i] = us[i];
    q.opp[i] = them[i];
  }
  CHECK(lacrosse_grid_fits(q));
  uint16_t px[kLacrosseGridW * kLacrosseGridH];
  auto draw = [&] {
    lacrosse_grid_draw(px, q, 1, 2);
    std::string out;
    for (int y = 0; y < kLacrosseGridH; y++) {
      for (int x = 0; x < kLacrosseGridW; x++)
        out += px[y * kLacrosseGridW + x] == 0 ? '.' : px[y * kLacrosseGridW + x] == 1 ? '#' : 'o';
      out += '\n';
    }
    return out;
  };
  CHECK_EQ(draw(), std::string(".###..###..###...#..\n"
                               "...#....#....#..##..\n"
                               "..##..###...##...#..\n"
                               "...#..#......#...#..\n"
                               ".###..###..###..###.\n"
                               "....................\n"
                               "..o...ooo..ooo..o.o.\n"
                               ".oo.....o....o..o.o.\n"
                               "..o...ooo..ooo..ooo.\n"
                               "..o...o....o......o.\n"
                               ".ooo..ooo..ooo....o.\n"));
  // Overtime's column closes the others up.
  q.n = 5;
  const std::string five = draw();
  CHECK(five.find('#') != std::string::npos);
  CHECK_EQ(five.substr(0, 20), std::string("###.###.###..#..###."));
  q.opp[2] = 10;
  CHECK(!lacrosse_grid_fits(q));

  CHECK_EQ(lacrosse_grid_x(64, 9, 9), 22);
  CHECK_EQ(lacrosse_grid_x(64, 10, 9), 23);
  CHECK_EQ(lacrosse_grid_x(64, 9, 10), 21);
  CHECK_EQ(lacrosse_grid_x(64, 14, 12), 22);

  // Two rows that would look alike: their second color, then white, then gray.
  const uint32_t navy = 0x3981FF, blue = 0x5A69FF, gold = 0xD8A020, orange = 0xFF6518;
  CHECK_EQ(lacrosse_grid_opp_rgb(navy, orange, gold), orange);
  CHECK_EQ(lacrosse_grid_opp_rgb(navy, blue, gold), gold);
  CHECK_EQ(lacrosse_grid_opp_rgb(navy, blue, navy), 0xFFFFFFu);
  CHECK_EQ(lacrosse_grid_opp_rgb(0xFFFFFF, 0xF0F0F0, 0xFFFFFF), 0x909090u);
}

#endif  // SPORT_LACROSSE()

#if LEAGUE_NLL()

constexpr uint32_t kBuffalo = 125429, kHalifax = 125426, kVegas = 127110, kRochester = 125428, kOshawa = 125424,
                   kGeorgia = 125425;

static void test_nll_league() {
  const LeagueInfo *l = league_by_key("nll");
  CHECK(l != nullptr && l->league == League::NLL && l->sport == Sport::LACROSSE && l->logo_by_id && l->season_list);
  CHECK_EQ((int) League::NLL, 33);  // saved on panels: never renumbered
  CHECK_EQ(std::string(l->prefix), std::string("NLL"));
  const std::string base = "https://site.api.espn.com/apis/site/v2/sports/lacrosse/nll";
  CHECK_EQ(team_url(League::NLL, kBuffalo), base + "/teams/125429");
  CHECK_EQ(event_url(League::NLL, "401931364"), base + "/scoreboard/401931364");
  CHECK_EQ(scan_url(League::NLL, parse_iso8601_z("2026-12-20T02:00Z")), base + "/scoreboard?dates=20261219");
  CHECK_EQ(team_logo_url(League::NLL, kBuffalo, "BUF"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/nll/500-dark/125429.png&w=64&h=64"));
  int n = 0;
  for (const auto &t : kTeams)
    if (t.league == League::NLL) {
      n++;
      if (t.espn_id == kHalifax)
        CHECK_EQ(team_option(t), std::string("NLL: Halifax Thunderbirds"));
    }
  CHECK_EQ(n, 12);
  CHECK(!leaderboard_league(League::NLL));
  CHECK(game_league_slot((uint8_t) League::NLL) < kGameLeagueCount);

  SetOp op;
  CHECK(parse_set("favs", "nll:125429,nfl:2", op, 16));
  CHECK_EQ((int) op.teams.size(), 2);
  CHECK(parse_set("live", "nll,nhl", op, 16));
  CHECK_EQ((int64_t) op.mask, (int64_t) ((1ull << 33) | (1ull << 3)));

  // Four 15-minute quarters, then a goal wins it.
  CHECK_EQ(game_progress(League::NLL, 3, 450), 625);
  CHECK(!in_overtime(League::NLL, 4));
  CHECK(in_overtime(League::NLL, 5));
}

static void test_nll_team_and_season() {
  Schedule s;
  CHECK(parse_team_str(slurp("team_nll_buf.json"), s));
  CHECK_EQ(s.event_id, std::string("401931368"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2026-12-27T23:00Z"));
  CHECK_EQ(s.opp_abbr, std::string("TOR"));
  CHECK_EQ(s.team_record, std::string("0-2"));

  SeasonRead r;
  CHECK(parse_season_str(slurp("schedule_nll_buf.json"), kBuffalo, r));
  CHECK_EQ((int) r.wins, 0);
  CHECK_EQ((int) r.losses, 2);
  CHECK_EQ(season_record(r, Sport::LACROSSE, ""), std::string("0-2"));
  CHECK_EQ(season_record(r, Sport::LACROSSE, "0-1"), std::string("0-1"));  // ESPN's own: no playoff game in it

  // Oshawa's next game after its opener was 22 days off: still the season.
  const int64_t horizon = season_horizon(Sport::LACROSSE), day = 24 * 3600;
  CHECK(!off_season(GameState::PRE, s.kickoff_epoch, s.kickoff_epoch - 22 * day, horizon));
  CHECK(off_season(GameState::PRE, s.kickoff_epoch, s.kickoff_epoch - 32 * day, horizon));
  CHECK(off_season(GameState::POST, s.kickoff_epoch, s.kickoff_epoch + 32 * day, horizon));
  CHECK(!r.next.empty());
  CHECK_EQ(r.next.empty() ? std::string() : std::string(r.next[0].opp), std::string("TOR"));
  std::vector<Upcoming> up;
  CHECK(parse_upcoming_str(slurp("schedule_nll_buf.json"), kBuffalo, 3, up));
  CHECK_EQ((int) up.size(), 3);
}

static void test_nll_pre() {
  GameSnapshot p = event("event_nll_pre.json", kOshawa);
  CHECK(p.state == GameState::PRE);
  CHECK_EQ(p.team_abbr + " " + p.opp_abbr, std::string("OSH GA"));
  CHECK_EQ(p.team_record + " " + p.opp_record, std::string("2-0 1-1"));
  TickerOptions o;
  o.league = "NLL";
  o.records = true;
  CHECK_EQ(status_text(p, o, "Sat 4:00 PM"), std::string("NLL | Sat 4:00 PM | OSH 2-0, GA 1-1"));
  CHECK_EQ(row(p), std::string(""));
  CHECK_EQ((int) line_score_text(p, 128).font, 0);
}

static void test_nll_finals() {
  // HFX 10, BUF 9 in overtime on 12/19/2026.
  GameSnapshot g = event("event_nll_ot.json", kBuffalo);
  CHECK(g.state == GameState::POST && g.completed && !g.team_winner);
  CHECK_EQ(g.team_score, 9);
  CHECK_EQ(g.opp_score, 10);
  CHECK_EQ((int) g.period, 5);
  CHECK_EQ(status_text(g, TickerOptions(), ""), std::string("Final/OT | BUF 0-2 | HFX 3-0"));
  CHECK_EQ(row(g), std::string("BUF 3 2 3 1 0 | HFX 1 2 2 4 1"));
  CHECK_EQ(row(g, 2), std::string("3-1 2-2 3-2 1-4 0-1"));
  LineScoreText t = line_score_text(g, 128);
  CHECK_EQ(t.title, std::string("Final/OT"));
  CHECK_EQ(t.head, std::string(" 1  2  3  4 OT   T"));
  CHECK_EQ(t.body, std::string(" 3  2  3  1  0   9\n 1  2  2  4  1  10"));
  CHECK_EQ(line_score_text(g, 64).body, std::string("1H    5    3\n2H    4    6\nOT    0    1\nT     9   10"));
  CHECK_EQ(ha_period_text(g), std::string("Final"));
  CHECK_EQ(ha_status_text(g, ""), std::string("Final | BUF 9, HFX 10"));
  CHECK(leaders_stage(g) == LeadersStage::NONE);
  GameLeaders gl;
  const std::string summary = slurp("summary_nll_ot.json");
  CHECK(parse_summary_str(summary, Sport::LACROSSE, kBuffalo, "401931364", LeadersStage::FINAL, gl));
  CHECK(!gl.any());

  // LV 15, ROC 14 the day before.
  g = event("event_nll_final.json", kVegas);
  CHECK(g.team_winner);
  CHECK_EQ(status_text(g, TickerOptions(), "").substr(0, 7), std::string("Final |"));
  CHECK_EQ(row(g), std::string("LV 6 2 4 3 | ROC 1 4 5 4"));
  // ESPN has finals whose quarters are all 0: no row and no line score then.
  for (int i = 0; i < 4; i++)
    g.team_lines[i] = g.opp_lines[i] = 0;
  CHECK_EQ(row(g), std::string(""));
  CHECK_EQ((int) line_score_text(g, 128).font, 0);
  // Called off
  g.completed = false;
  g.short_detail = "Postponed";
  CHECK_EQ(status_text(g, TickerOptions(), ""), std::string("Postponed"));

  // Two or four games on one screen
  const std::tm now = utc_tm(parse_iso8601_z("2026-12-20T03:00Z"));
  g = event("event_nll_ot.json", kHalifax);
  const Spot s = spot_from(g, now, now);
  CHECK(s.state == TileState::FINAL && s.sport == Sport::LACROSSE);
  CHECK_EQ(std::string(s.side[0].abbr) + " " + s.side[1].abbr, std::string("BUF HFX"));
  CHECK_EQ(std::string(s.when) + " " + s.clock, std::string("OT FINAL"));
}

static void test_nll_live() {
  const GameSnapshot fin = event("event_nll_ot.json", kBuffalo);
  // The mockup's moment: 8 to 5, the fourth about to start.
  GameSnapshot g = playing(fin, 4, 0, 0, "15:00", "15:00 - 4th");
  CHECK_EQ(clock_text(g), std::string("15:00 4th"));
  CHECK_EQ(row(g), std::string("BUF 3 2 3 | HFX 1 2 2"));
  TickerOptions o;
  o.league = "NLL";
  o.clock = false;
  o.row_sets = true;
  CHECK_EQ(status_text(g, o, ""), std::string("NLL | BUF 0-2 | HFX 3-0"));
  o.clock = true;
  CHECK_EQ(status_text(g, o, ""), std::string("15:00 - 4th | NLL | BUF 0-2 | HFX 3-0"));
  // A 64 wide board has the quarters between its scores until one has ten goals.
  o.clock = o.row_sets = false;
  CHECK_EQ(status_text(g, o, ""), std::string("NLL | BUF 0-2 | HFX 3-0"));
  GameSnapshot rout = playing(fin, 3, 10, 0, "1:00", "1:00 - 3rd");
  CHECK_EQ(status_text(rout, o, ""), std::string("NLL | BUF 3 2 10 | HFX 1 2 0 | BUF 0-2 | HFX 3-0"));

  CHECK_EQ(ha_period_text(g), std::string("4th quarter"));
  const std::tm now = utc_tm(parse_iso8601_z("2026-12-20T01:00Z"));
  Spot s = spot_from(g, now, now);
  CHECK_EQ(std::string(s.when) + " " + s.clock, std::string("Q4 15:00"));

  // Halftime: the line score, and the quarters stay on the row.
  GameSnapshot half = playing(fin, 2, 2, 2, "0:00", "Halftime");
  CHECK(at_halftime(half) && ha_at_break(half) && at_break(half));
  CHECK_EQ(line_score_text(half, 128).title, std::string("Halftime"));
  CHECK_EQ(row(half), std::string("BUF 3 2 | HFX 1 2"));

  // Close and late, as other sports' last two minutes are
  GameSnapshot late = playing(fin, 4, 1, 3, "1:30", "1:30 - 4th");
  CHECK_EQ(late.team_score - late.opp_score, 1);
  CHECK(in_action(late, League::NLL));
  CHECK(in_action(playing(fin, 5, 0, 0, "2:00", "2:00 - OT"), League::NLL));
  CHECK(!in_action(playing(fin, 4, 0, 0, "1:30", "1:30 - 4th"), League::NLL));  // three down
}

static void test_nll_goals() {
  const GameSnapshot fin = event("event_nll_ot.json", kBuffalo);
  const GameSnapshot a = playing(fin, 4, 0, 0, "12:00", "12:00 - 4th");
  const GameSnapshot ours = playing(fin, 4, 1, 0, "11:40", "11:40 - 4th");
  const GameSnapshot theirs = playing(fin, 4, 0, 1, "11:40", "11:40 - 4th");
  CHECK_EQ(decide_splash(a, ours, true).text, std::string("GOAL!"));
  CHECK_EQ(decide_splash(a, ours, true, true).text, std::string("BUF GOAL"));
  CHECK_EQ(decide_splash(a, theirs, true).text, std::string("HFX GOAL"));
  CHECK_EQ(decide_splash(a, theirs, false).text, std::string(""));
  CHECK_EQ(decide_splash(ours, a, true).text, std::string(""));  // taken back on review
  CelebPlan p = decide_celebration(a, ours, decide_splash(a, ours, true), CelebLevel::FULL, false);
  CHECK(p.kind == CelebKind::LAX_GOAL && p.duration_ms == kCelebLaxGoalMs);
  CHECK(p.line2.empty());  // ESPN never says who scored
  p = decide_celebration(a, ours, decide_splash(a, ours, true), CelebLevel::SUBTLE, false);
  CHECK(p.kind == CelebKind::FLASH);
  p = decide_celebration(a, theirs, decide_splash(a, theirs, true), CelebLevel::FULL, false);
  CHECK(p.kind == CelebKind::MUTED);
  CHECK_EQ(fav_score_banner(a, ours), std::string("BUF GOAL, 9-5"));
  CHECK_EQ(std::string(tv_score_word(Sport::LACROSSE, 1)), std::string("goal"));
  CHECK_EQ(std::string(ha_play(ours, 1)), std::string("goal"));

  // The overtime winner is a goal, then the win.
  const GameSnapshot h = event("event_nll_ot.json", kHalifax);
  const GameSnapshot ot = playing(h, 5, 0, 0, "13:00", "13:00 - OT");
  const GameSnapshot won = playing(h, 5, 1, 0, "12:10", "12:10 - OT");
  CHECK_EQ(row(ot), std::string("HFX 1 2 2 4 | BUF 3 2 3 1"));
  CHECK_EQ(row(won), std::string("HFX 1 2 2 4 1 | BUF 3 2 3 1 0"));
  CHECK_EQ(decide_splash(ot, won, true).text, std::string("GOAL!"));
  CHECK_EQ(decide_splash(won, h, true).text, std::string("HFX WINS!"));
  p = decide_celebration(won, h, decide_splash(won, h, true), CelebLevel::FULL, false);
  CHECK(p.kind == CelebKind::WIN);
  CHECK_EQ(p.line2, std::string("10-9"));

  // Nothing to log: ESPN has no plays and no scorers.
  ScoreLog log;
  log.update(a);
  log.update(ours);
  CHECK(log.lines(ours.event_id).empty());
}

static void test_nll_day() {
  // 12/19/2026's three games, all over.
  FinalList finals;
  PendingList pending;
  LiveList live;
  int64_t next = 0;
  const int64_t now = parse_iso8601_z("2026-12-20T05:30Z");
  std::string doc = slurp("day_nll_20261219.json");
  CHECK(parse_live_games(doc, live, &next, &finals, &pending));
  CHECK(live.empty() && pending.empty());
  CHECK_EQ((int) finals.size(), 3);
  for (Final &f : finals)
    f.league = (uint8_t) League::NLL;
  RecapDays days;
  recap_absorb(days, finals, pending, 0, now);
  CHECK_EQ((int) recap_count(days, (uint8_t) League::NLL), 3);
  CHECK_EQ(days.empty() ? std::string() : recap_header(days[0], now, utc_tm), std::string("Yesterday's NLL scores"));
  if (!finals.empty()) {
    const GameSnapshot s = final_snapshot(finals[0]);
    CHECK(s.sport == Sport::LACROSSE);
    CHECK_EQ(row(s), std::string(""));  // the day's scan keeps no quarters
  }
  // 12/26/2026, before its game.
  live.clear();
  next = 0;
  doc = slurp("day_nll_20261226.json");
  CHECK(parse_live_games(doc, live, &next));
  CHECK(live.empty());
  CHECK_EQ(next, parse_iso8601_z("2026-12-26T22:00Z"));

  auto g = [](int away, int home, int quarter, int clock_s) {
    LiveGame v;
    v.league = (uint8_t) League::NLL;
    v.away_score = (int16_t) away;
    v.home_score = (int16_t) home;
    v.period = (uint8_t) quarter;
    v.clock_s = (int16_t) clock_s;
    v.away_rank = v.home_rank = 99;
    return v;
  };
  CHECK(live_interest(g(9, 9, 5, 700)) > live_interest(g(9, 8, 4, 100)));
  CHECK(live_interest(g(9, 8, 4, 100)) > live_interest(g(12, 5, 4, 100)));
  CHECK(live_interest(g(9, 8, 4, 100)) > live_interest(g(2, 2, 1, 600)));
}

#endif  // LEAGUE_NLL()

#if LEAGUE_PLL() || LEAGUE_MCLAX() || LEAGUE_WCLAX()

static void check_league(League league, int number, const char *key, const char *prefix, const char *path, int teams) {
  const LeagueInfo *l = league_by_key(key);
  CHECK(l != nullptr && l->league == league && l->sport == Sport::LACROSSE && l->logo_by_id && l->season_list);
  CHECK_EQ((int) league, number);  // saved on panels: never renumbered
  CHECK_EQ(std::string(l->prefix), std::string(prefix));
  CHECK_EQ(event_url(league, "7"),
           std::string("https://site.api.espn.com/apis/site/v2/sports/lacrosse/") + path + "/scoreboard/7");
  int n = 0;
  for (const auto &t : kTeams) {
    n += t.league == league;
    if (t.league == league)
      CHECK(strlen(t.abbr) <= 5);  // the most the label under a logo holds
  }
  CHECK_EQ(n, teams);
  CHECK(game_league_slot((uint8_t) league) < kGameLeagueCount);
  CHECK(!in_overtime(league, 4) && in_overtime(league, 5));
}

#endif

#if LEAGUE_PLL()

constexpr uint32_t kCannons = 122997, kWhipsnakes = 127638, kArchers = 127631, kOutlaws = 122896;

static void test_pll() {
  check_league(League::PLL, 32, "pll", "PLL", "pll", 8);
  CHECK_EQ(team_logo_url(League::PLL, kArchers, "ARC"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/pll/500-dark/127631.png&w=64&h=64"));
  CHECK_EQ(game_progress(League::PLL, 3, 360), 625);  // 12-minute quarters

  // CAN 14, WHP 12: overtime won by a two-point goal, 8/7/2026.
  GameSnapshot g = event("event_pll_ot.json", kCannons);
  CHECK(g.completed && g.team_winner && g.two_point_goals);
  CHECK_EQ(status_text(g, TickerOptions(), ""), std::string("Final/OT | CAN 6-5 | WHP 5-6"));
  CHECK_EQ(row(g), std::string("CAN 5 0 4 3 2 | WHP 2 6 3 1 0"));
  CHECK_EQ(line_score_text(g, 128).body, std::string(" 5  0  4  3  2  14\n 2  6  3  1  0  12"));

  const GameSnapshot ot = playing(g, 5, 0, 0, "9:00", "9:00 - OT");
  const GameSnapshot two = playing(g, 5, 2, 0, "8:10", "8:10 - OT");
  const GameSnapshot one = playing(g, 5, 1, 0, "8:10", "8:10 - OT");
  const GameSnapshot theirs = playing(g, 5, 0, 2, "8:10", "8:10 - OT");
  CHECK_EQ(decide_splash(ot, two, true).text, std::string("2-POINT!"));
  CHECK_EQ(decide_splash(ot, two, true, true).text, std::string("CAN 2-POINT"));
  CHECK_EQ(decide_splash(ot, one, true).text, std::string("GOAL!"));
  CHECK_EQ(decide_splash(ot, theirs, true).text, std::string("WHP 2-POINT"));
  CHECK_EQ(fav_score_banner(ot, two), std::string("CAN GOAL, 14-12"));
  CelebPlan p = decide_celebration(ot, two, decide_splash(ot, two, true), CelebLevel::FULL, false);
  CHECK(p.kind == CelebKind::LAX_GOAL && p.text == "2-POINT!" && p.line2.empty());

  // The same on a screen of two or four games
  const std::tm now = utc_tm(parse_iso8601_z("2026-08-08T00:30Z"));
  auto shown = [&](const GameSnapshot &after) {
    const Spot a = spot_from(ot, now, now);
    GamesFeed feed;
    feed.pool[0].c.t.event = a.event;
    feed.read_ok(a.event, a, 1000);
    feed.read_ok(a.event, spot_from(after, now, now), 11000);
    return std::string(feed.pool[0].spot.word);
  };
  CHECK_EQ(shown(two), std::string("2-POINT"));
  CHECK_EQ(shown(one), std::string("GOAL"));

  // ARC 16, OUT 11: ESPN has no quarters for it, and calls its period 0.
  g = event("event_pll_final.json", kOutlaws);
  CHECK(g.state == GameState::POST && g.completed && g.period == 0);
  CHECK_EQ(status_text(g, TickerOptions(), "").substr(0, 7), std::string("Final |"));
  CHECK_EQ(row(g), std::string(""));
  CHECK_EQ((int) line_score_text(g, 128).font, 0);
  // A regular-season game with no goal in overtime ends level: nobody wins it.
  GameSnapshot level = g;
  level.team_score = level.opp_score = 11;
  level.team_winner = false;
  GameSnapshot on = level;
  on.state = GameState::IN;
  on.completed = false;
  CHECK_EQ(decide_splash(on, level, true, true).text, std::string(""));

  // Between seasons there is no next game. ESPN's schedule calls the playoffs
  // the regular season, so its own record, without them, is the one to show.
  Schedule s;
  CHECK(parse_team_str(slurp("team_pll_arc.json"), s));
  CHECK_EQ(s.event_id, std::string(""));
  CHECK_EQ(s.team_record, std::string("7-5"));
  SeasonRead r;
  CHECK(parse_season_str(slurp("schedule_pll_arc.json"), kArchers, r));
  CHECK_EQ((int) r.finals(), 13);
  CHECK_EQ(season_record(r, Sport::LACROSSE, s.team_record), std::string("7-5"));
  CHECK_EQ(season_record(r, Sport::LACROSSE, ""), std::string("7-6"));

  // The championship's day, WAT 14, OUT 4
  FinalList finals;
  LiveList live;
  int64_t next = 0;
  std::string day = slurp("day_pll_20260920.json");
  CHECK(parse_live_games(day, live, &next, &finals));
  CHECK_EQ((int) finals.size(), 1);
  CHECK(live.empty() && next == 0);
}

#endif  // LEAGUE_PLL()

#if LEAGUE_MCLAX()

constexpr uint32_t kNotreDame = 87, kPrinceton = 163, kVirginia = 258;

static void test_mclax() {
  check_league(League::MCLAX, 34, "mclax", "NCAAMLAX", "mens-college-lacrosse", 77);
  CHECK_EQ(team_logo_url(League::MCLAX, kNotreDame, "ND"),
           std::string("https://a.espncdn.com/combiner/i?img=/i/teamlogos/ncaa/500-dark/87.png&w=64&h=64"));
  CHECK_EQ(scan_url(League::MCLAX, parse_iso8601_z("2026-03-28T20:00Z")),
           std::string("https://site.api.espn.com/apis/site/v2/sports/lacrosse/mens-college-lacrosse/"
                       "scoreboard?dates=20260328"));
  CHECK_EQ(game_progress(League::MCLAX, 3, 450), 625);  // 15-minute quarters

  // The season's first game has no time yet.
  Schedule s;
  CHECK(parse_team_str(slurp("team_mclax_nd.json"), s));
  CHECK_EQ(s.event_id, std::string("401947807"));
  CHECK_EQ(s.opp_abbr, std::string("UTAH"));
  CHECK(s.time_tbd);
  GameSnapshot g = event("event_mclax_pre.json", kNotreDame);
  CHECK(g.state == GameState::PRE && g.time_tbd && !g.two_point_goals);
  CHECK_EQ(g.team_abbr + " " + g.opp_abbr, std::string("ND UTAH"));

  // The 2026 final: both ranked, PRIN 16, ND 9.
  g = event("event_mclax_final.json", kPrinceton);
  CHECK(g.completed && g.team_winner);
  CHECK_EQ(g.game_name, std::string("NCAA Men's Lacrosse Championship - Final"));
  CHECK_EQ(status_text(g, TickerOptions(), ""),
           std::string("Final | NCAA Men's Lacrosse Championship - Final | #1 PRIN 17-2 | #2 ND 13-3"));
  CHECK_EQ(row(g), std::string("PRIN 3 8 2 3 | ND 3 0 4 2"));

  // Three overtimes are one column. ESPN leaves the clock where it stopped.
  g = event("event_mclax_3ot.json", kVirginia);
  CHECK(g.completed && g.period == 7);
  CHECK_EQ(status_text(g, TickerOptions(), "").substr(0, 11), std::string("Final/3OT |"));
  CHECK_EQ(row(g), std::string("UVA 2 3 3 4 0 | MD 4 3 4 1 1"));
  LineScoreText t = line_score_text(g, 128);
  CHECK_EQ(t.title, std::string("Final/3OT"));
  CHECK_EQ(t.body, std::string(" 2  3  3  4  0  12\n 4  3  4  1  1  13"));
  // Two goals between two reads are two goals here.
  const GameSnapshot a = playing(g, 4, 1, 0, "9:00", "9:00 - 4th"), b = playing(g, 4, 3, 0, "8:00", "8:00 - 4th");
  CHECK_EQ(decide_splash(a, b, true).text, std::string("GOAL!"));

  // With no record from ESPN between seasons, the schedule's count is it.
  SeasonRead r;
  CHECK(parse_season_str(slurp("schedule_mclax_nd.json"), kNotreDame, r));
  CHECK_EQ(season_record(r, Sport::LACROSSE, ""), std::string("13-3"));
}

#endif  // LEAGUE_MCLAX()

#if LEAGUE_WCLAX()

constexpr uint32_t kMaryland = 120, kSyracuse = 183;

static void test_wclax() {
  check_league(League::WCLAX, 35, "wclax", "NCAAWLAX", "womens-college-lacrosse", 133);
  CHECK_EQ(game_progress(League::WCLAX, 3, 450), 625);  // 15-minute quarters

  Schedule s;
  CHECK(parse_team_str(slurp("team_wclax_md.json"), s));
  CHECK_EQ(s.event_id, std::string("401946335"));
  CHECK_EQ(s.kickoff_epoch, parse_iso8601_z("2027-02-05T17:00Z"));
  CHECK_EQ(s.opp_abbr, std::string("UMBC"));
  GameSnapshot g = event("event_wclax_pre.json", kMaryland);
  CHECK(g.state == GameState::PRE && !g.time_tbd);
  TickerOptions o;
  o.league = "NCAAWLAX";
  CHECK_EQ(status_text(g, o, "Fri 11:00 AM"), std::string("NCAAWLAX | Fri 11:00 AM"));

  // SYR 10, ND 9 in four overtimes on 4/11/2026: the longest game ESPN has
  g = event("event_wclax_4ot.json", kSyracuse);
  CHECK(g.completed && g.team_winner && g.period == 8);
  CHECK_EQ(status_text(g, TickerOptions(), ""), std::string("Final/4OT | #3 SYR 12-3 | #15 ND 11-4"));
  CHECK_EQ(row(g), std::string("SYR 2 1 4 2 1 | ND 2 2 2 3 0"));
  CHECK_EQ(line_score_text(g, 128).title, std::string("Final/4OT"));
  const std::tm now = utc_tm(parse_iso8601_z("2026-04-11T20:00Z"));
  const Spot spot = spot_from(g, now, now);
  CHECK_EQ(std::string(spot.when) + " " + spot.clock, std::string("4OT FINAL"));

  SeasonRead r;
  CHECK(parse_season_str(slurp("schedule_wclax_md.json"), kMaryland, r));
  CHECK(r.finals() >= 15);

  // A day of the season's first week, before its games
  LiveList live;
  int64_t next = 0;
  std::string day = slurp("day_wclax_20270205.json");
  CHECK(parse_live_games(day, live, &next));
  CHECK(live.empty());
  CHECK_EQ(next, parse_iso8601_z("2027-02-05T17:00Z"));  // the ones with no time yet don't count
}

#endif  // LEAGUE_WCLAX()

int main() {
  test_off();
#if SPORT_LACROSSE()
  test_sport();
  test_goal_show();
  test_quarters_of("BUF", "HFX");
  test_grid();
#endif
#if LEAGUE_NLL()
  test_nll_league();
  test_nll_team_and_season();
  test_nll_pre();
  test_nll_finals();
  test_nll_live();
  test_nll_goals();
  test_nll_day();
#endif
#if LEAGUE_PLL()
  test_pll();
#endif
#if LEAGUE_MCLAX()
  test_mclax();
#endif
#if LEAGUE_WCLAX()
  test_wclax();
#endif
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
