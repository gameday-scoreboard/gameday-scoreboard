// Host tests for Sync with my TV (tv_delay.h): a read of the board's game
// waits out the delay and comes through whole, and My TV just showed it finds
// the delay. The reads are recorded ESPN documents. Build with `make` in
// tests/.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <new>
#include <sstream>
#include <string>
#include <vector>

#include "tv_delay.h"

using namespace espn;

// Bytes out of plain new, the panel's internal RAM. psram_alloc is malloc on
// the host, so what is in PSRAM on the panel doesn't count.
static size_t internal_bytes = 0;
void *operator new(size_t n) {
  size_t *p = static_cast<size_t *>(malloc(n + 16));
  if (p == nullptr)
    abort();
  *p = n;
  internal_bytes += n;
  return reinterpret_cast<char *>(p) + 16;
}
void operator delete(void *p) noexcept {
  if (p == nullptr)
    return;
  size_t *at = reinterpret_cast<size_t *>(static_cast<char *>(p) - 16);
  internal_bytes -= *at;
  free(at);
}
void operator delete(void *p, size_t) noexcept { operator delete(p); }

static int failures = 0, checks = 0;
#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

static GameSnapshot read_event(const char *file, Sport sport, uint32_t us) {
  std::ifstream f(std::string("fixtures/") + file, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  GameSnapshot g;
  const bool ok = parse_event_str(ss.str(), sport, us, g);
  CHECK(ok && g.valid);
  if (!ok)
    printf("  %s didn't parse\n", file);
  return g;
}

// A live game at a score, as a read of it comes in.
static GameSnapshot game(int us, int them, GameState state = GameState::IN, const char *event = "401772001",
                         uint32_t team = 6) {
  GameSnapshot g;
  g.valid = true;
  g.state = state;
  g.event_id = event;
  g.team_id = team;
  g.team_score = us;
  g.opp_score = them;
  g.team_abbr = "DAL";
  g.opp_abbr = "MTL";
  g.team_home = true;
  g.last_play = "Prescott pass complete to Lamb for 24 yards, TOUCHDOWN";
  return g;
}

// The board as the panel runs it: a read goes on at once or waits, and each
// loop pass takes what is due. `now` is the test's own clock.
struct Board {
  TvHold hold;
  GameSnapshot shown;
  uint32_t now;
  explicit Board(int delay, uint32_t start = 1000000) : now(start) { this->hold.set_delay((uint8_t) delay); }
  bool read(GameSnapshot g) {
    if (this->hold.read(this->shown, g, this->now))
      return true;
    this->shown = g;
    return false;
  }
  void loop() {
    this->hold.tick(this->shown, this->now);
    if (HeldRead *h = this->hold.due(this->now)) {
      this->shown = h->game;
      this->hold.pop();
    }
  }
  void wait(uint32_t ms) {
    for (const uint32_t end = this->now + ms; this->now != end;) {
      this->now += 100;
      this->loop();
    }
  }
};

// Every string a game has, listed apart from tv_delay.h's own list.
static std::string text_of(const GameSnapshot &g) {
  std::string t;
  for (const std::string *s :
       {&g.event_id, &g.short_detail, &g.display_clock, &g.team_abbr, &g.opp_abbr, &g.team_record, &g.opp_record,
        &g.team_color, &g.opp_color, &g.team_logo, &g.opp_logo, &g.last_play, &g.down_distance, &g.short_down_distance,
        &g.drive, &g.odds, &g.over_under, &g.tv, &g.venue, &g.play_type, &g.play_athlete, &g.headline, &g.team_leader,
        &g.opp_leader, &g.weather, &g.venue_place, &g.game_name, &g.mlb.batter, &g.mlb.pitcher, &g.mlb.team_probable,
        &g.mlb.opp_probable, &g.mlb.series, &g.mlb.play_type, &g.soc.status, &g.soc.last_event, &g.soc.team_form,
        &g.soc.opp_form, &g.soc.team_line, &g.soc.draw_line, &g.soc.opp_line, &g.soc.team_possession,
        &g.soc.opp_possession, &g.soc.note, &g.nba.series, &g.nba.team_scorer, &g.nba.opp_scorer, &g.nhl.series})
    t += *s + "|";
  for (const SoccerGoal &goal : g.soc.goals)
    t += goal.clock + "," + goal.name + "," + std::to_string(goal.player) + (goal.ours ? "+" : "-") + "|";
  return t;
}

static void test_whole() {
  // A read comes out of the hold as it went in, and takes no internal RAM
  // while it waits.
  static const struct {
    const char *file;
    Sport sport;
    uint32_t us;
  } kReads[] = {
      {"event_nfl_interception.json", Sport::FOOTBALL, 9}, {"event_mlb_slam.json", Sport::BASEBALL, 21},
      {"event_nba_live.json", Sport::BASKETBALL, 11},       {"event_mchk_live_2nd.json", Sport::HOCKEY, 127},
      {"event_epl_final.json", Sport::SOCCER, 359},          {"event_nfl_pre.json", Sport::FOOTBALL, 3},
  };
  for (const auto &r : kReads) {
    const GameSnapshot was = read_event(r.file, r.sport, r.us);
    CHECK(text_of(was).size() > 200);
    const size_t before = internal_bytes;
    PsVector<HeldRead> slot(1);
    {
      GameSnapshot g = was;
      slot[0].put(g);
    }
    CHECK(internal_bytes == before);
    if (internal_bytes != before)
      printf("  %s: %zu bytes of internal RAM while it waits\n", r.file, internal_bytes - before);
    slot[0].unpack();
    CHECK(internal_bytes > before);  // the count sees a game's strings
    CHECK(text_of(slot[0].game) == text_of(was));
    CHECK(slot[0].game.team_score == was.team_score && slot[0].game.state == was.state &&
          slot[0].game.yard_line == was.yard_line && slot[0].game.play_id == was.play_id);
  }
}

static void test_off() {
  // Delay 0: every read of a recorded game goes on at once, untouched, and
  // nothing is allocated.
  Board b(0);
  for (const char *file :
       {"event_mlb_walkoff_slam_before.json", "event_mlb_walkoff_slam.json", "event_mlb_walkoff_slam_final.json"}) {
    GameSnapshot g = read_event(file, Sport::BASEBALL, 19);
    const std::string was = text_of(g);
    CHECK(!b.hold.read(b.shown, g, b.now));
    CHECK(text_of(g) == was);
    b.shown = g;
    CHECK(b.hold.held() == 0);
    b.now += 10000;
    b.loop();
    CHECK(text_of(b.shown) == was);
  }
}

static void test_thirty() {
  // Delay 30, a read every 10 s: the clock keeps moving, 30 s late, and the
  // score comes 30 s after its read.
  Board b(30);
  CHECK(!b.read(game(7, 3)));  // turned on mid-game: the first read shows at once
  CHECK(b.shown.team_score == 7);
  std::vector<int> seen;
  for (int i = 1; i <= 12; i++) {
    b.wait(10000);
    seen.push_back(b.shown.period);
    GameSnapshot g = game(i >= 5 ? 14 : 7, 3);
    g.period = i;
    CHECK(b.read(g));
    CHECK(b.hold.held() <= 3);
  }
  // Pass i is i * 10 s in; the read shown then is the one 30 s before it.
  for (int i = 0; i < 12; i++)
    CHECK(seen[i] == (i < 3 ? 0 : i - 2));
  // The touchdown: read at 0, up at 30 s and not a tenth sooner.
  Board t(30);
  t.read(game(7, 3));
  t.wait(5000);
  CHECK(t.read(game(14, 3)));
  t.wait(29900);
  CHECK(t.shown.team_score == 7);
  t.wait(100);
  CHECK(t.shown.team_score == 14);
  CHECK(t.shown.last_play == game(0, 0).last_play);
  CHECK(t.hold.held() == 0);
}

static void test_edges() {
  // Kickoff and the final wait like any read; a game not on yet doesn't.
  Board b(20);
  b.read(game(0, 0, GameState::PRE));
  b.wait(10000);
  CHECK(!b.read(game(0, 0, GameState::PRE)));
  b.wait(10000);
  CHECK(b.read(game(0, 0)));
  CHECK(b.shown.state == GameState::PRE);
  CHECK(b.hold.newest(b.shown.state) == GameState::IN);  // read again in 10 s, not a minute
  b.wait(20000);
  CHECK(b.shown.state == GameState::IN);
  CHECK(b.read(game(3, 0, GameState::POST)));
  CHECK(b.hold.newest(b.shown.state) == GameState::POST);
  b.wait(20000);
  CHECK(b.shown.state == GameState::POST && b.shown.team_score == 3);
  CHECK(!b.read(game(3, 0, GameState::POST)));

  // The board moves to another game: what waited is gone, and the new game
  // shows at once, then builds the delay again.
  Board m(30);
  m.read(game(7, 3));
  m.wait(10000);
  m.read(game(14, 3));
  m.shown = GameSnapshot{};  // Live games clears the board for the next game
  m.loop();
  CHECK(m.hold.held() == 0);
  CHECK(!m.read(game(21, 20, GameState::IN, "401772002", 12)));
  CHECK(m.shown.team_score == 21);
  m.wait(10000);
  CHECK(m.read(game(28, 20, GameState::IN, "401772002", 12)));
  // Back on the first game from its last read: that is old, so the next read
  // shows at once.
  m.shown = game(7, 3);
  m.loop();
  CHECK(!m.read(game(14, 10)));
  CHECK(m.shown.team_score == 14);
  // The same game from the other favorite's side is another board.
  m.shown = game(10, 14, GameState::IN, "401772001", 21);
  m.loop();
  CHECK(!m.read(game(10, 14, GameState::IN, "401772001", 21)));

  // A shorter delay lets go of what is old enough at the next pass; off lets
  // go of all of it.
  Board s(60);
  s.read(game(0, 0));
  for (int i = 1; i <= 4; i++) {
    s.wait(10000);
    CHECK(s.read(game(i, 0)));
  }
  s.wait(5000);  // the reads are 35, 25, 15 and 5 s old
  CHECK(s.shown.team_score == 0 && s.hold.held() == 4);
  s.hold.set_delay(20);
  s.loop();
  CHECK(s.shown.team_score == 2 && s.hold.held() == 2);
  s.hold.set_delay(0);
  s.loop();
  CHECK(s.shown.team_score == 4 && s.hold.held() == 0);

  // More reads than fit (Refresh Now over and over): the newest still comes.
  Board r(90);
  r.read(game(0, 0));
  for (int i = 1; i <= 25; i++) {
    r.wait(1000);
    CHECK(r.read(game(i, 0)));
    CHECK(r.hold.held() <= kTvHeldMax);
  }
  r.wait(90000);
  CHECK(r.shown.team_score == 25);

  // The panel's millisecond clock starts over after 49 days.
  Board w(30, UINT32_MAX - 20000 + 1);
  w.read(game(0, 0));
  w.wait(10000);
  CHECK(w.read(game(7, 0)));
  w.wait(29900);
  CHECK(w.shown.team_score == 0);
  w.wait(100);
  CHECK(w.shown.team_score == 7);
}

static bool is(const TvScore &e, int away, int home, const char *kind, const char *team) {
  return e.away == away && e.home == home && std::string(e.kind) == kind && std::string(e.team) == team;
}

static void test_sync() {
  // One score in the 90 s before the press: the delay is the time since the
  // panel read it.
  Board b(0);
  b.read(game(7, 3));
  b.wait(10000);
  b.read(game(14, 3));
  b.wait(22400);
  CHECK(b.hold.sync() == TvSync::IDLE);
  b.hold.press(b.now);
  CHECK(b.hold.sync() == TvSync::SET && b.hold.delay() == 22 && b.hold.steps() == 1);
  CHECK(is(b.hold.matched(), 3, 14, "touchdown", "DAL") && b.hold.ago(b.hold.matched()) == 22);
  CHECK(std::string(b.hold.away()) == "MTL" && std::string(b.hold.home()) == "DAL");
  // Again 80 s later with that delay on: by the read, not by when the board
  // showed it.
  b.wait(80000);
  CHECK(b.read(game(14, 10)));
  b.wait(35000);
  b.hold.press(b.now);
  CHECK(b.hold.sync() == TvSync::SET && b.hold.delay() == 35 && is(b.hold.matched(), 10, 14, "touchdown", "MTL"));
  // A nudge keeps it synced; off doesn't.
  b.hold.set_delay(36);
  CHECK(b.hold.sync() == TvSync::SET);
  b.hold.set_delay(0);
  CHECK(b.hold.sync() == TvSync::IDLE);

  // Ahead: no score yet, then one within 90 s. The delay goes off, and that
  // score shows at once.
  Board a(30);
  a.read(game(7, 3));
  a.wait(10000);
  a.read(game(7, 3));
  a.hold.press(a.now);
  CHECK(a.hold.sync() == TvSync::WAITING);
  a.wait(10000);
  CHECK(a.read(game(7, 3)));
  CHECK(a.hold.sync() == TvSync::WAITING);
  a.wait(10000);
  CHECK(!a.read(game(7, 6)));
  CHECK(a.hold.sync() == TvSync::AHEAD && a.hold.delay() == 0 && a.shown.opp_score == 6 && a.hold.held() == 0);
  CHECK(is(a.hold.matched(), 6, 7, "field goal", "MTL") && a.hold.ago(a.hold.matched()) == -20);

  // None: 90 s with no score leaves the delay as it was.
  Board n(30);
  n.read(game(7, 3));
  n.hold.press(n.now);
  n.wait(89900);
  CHECK(n.hold.sync() == TvSync::WAITING);
  n.wait(100);
  CHECK(n.hold.sync() == TvSync::NONE && n.hold.delay() == 30);
  // A score 90 s old is too old to be the one on the TV.
  Board o(0);
  o.read(game(7, 3));
  o.read(game(14, 3));
  o.wait(90000);
  o.hold.press(o.now);
  CHECK(o.hold.sync() == TvSync::WAITING && o.hold.delay() == 0);
  o.hold.cancel();
  CHECK(o.hold.sync() == TvSync::IDLE);

  // None at once: no game, one not started, one over a while ago.
  Board e(0);
  e.hold.press(e.now);
  CHECK(e.hold.sync() == TvSync::NONE);
  e.read(game(0, 0, GameState::PRE));
  e.hold.press(e.now);
  CHECK(e.hold.sync() == TvSync::NONE && e.hold.steps() == 2);
  // The score that ended the game counts.
  Board f(0);
  f.read(game(3, 3));
  f.wait(10000);
  f.read(game(9, 3, GameState::POST));
  f.wait(40000);
  f.hold.press(f.now);
  CHECK(f.hold.sync() == TvSync::SET && f.hold.delay() == 40);

  // The board leaving the game ends a wait.
  Board l(0);
  l.read(game(7, 3));
  l.hold.press(l.now);
  l.shown = GameSnapshot{};
  l.loop();
  CHECK(l.hold.sync() == TvSync::NONE);

  // Pressed in the same second as the read: 1 s, since 0 is off.
  Board c(0);
  c.read(game(7, 3));
  c.wait(10000);
  c.read(game(10, 3));
  c.hold.press(c.now);
  CHECK(c.hold.sync() == TvSync::SET && c.hold.delay() == 1);
}

// 7-7, 13-7 and 14-7 for DAL, 81, 9 and 6 s before the press.
static Board three_scores() {
  Board b(5);
  b.read(game(0, 7));
  b.wait(1000);
  b.read(game(7, 7));
  b.wait(72000);
  b.read(game(13, 7));
  b.wait(3000);
  b.read(game(14, 7));
  b.wait(6000);
  b.hold.press(b.now);
  return b;
}

static void test_pick() {
  // Several scores: the owner says which, and the time counts from the press.
  Board b = three_scores();
  CHECK(b.hold.sync() == TvSync::PICK && b.hold.picks() == 3 && b.hold.delay() == 5);
  CHECK(is(b.hold.pick_at(0), 7, 14, "extra point", "DAL") && b.hold.ago(b.hold.pick_at(0)) == 6);
  CHECK(is(b.hold.pick_at(1), 7, 13, "touchdown", "DAL") && b.hold.ago(b.hold.pick_at(1)) == 9);
  CHECK(is(b.hold.pick_at(2), 7, 7, "touchdown", "DAL") && b.hold.ago(b.hold.pick_at(2)) == 81);
  b.wait(20000);
  b.hold.pick(3, b.now);  // not one of them
  CHECK(b.hold.sync() == TvSync::PICK);
  b.hold.pick(1, b.now);
  CHECK(b.hold.sync() == TvSync::SET && b.hold.delay() == 9 && b.hold.picks() == 0);
  b.hold.pick(0, b.now);  // answered already
  CHECK(b.hold.delay() == 9);
  // Not this one: the delay goes back to 5, and the 90 s count from the press.
  b.hold.reject(b.now);
  CHECK(b.hold.sync() == TvSync::WAITING && b.hold.delay() == 5);
  b.wait(69900);
  CHECK(b.hold.sync() == TvSync::WAITING);
  b.wait(100);
  CHECK(b.hold.sync() == TvSync::NONE && b.hold.delay() == 5);
  b.hold.reject(b.now);
  CHECK(b.hold.sync() == TvSync::NONE);

  // None of them, and the next one is here before the owner says so: ahead,
  // by the first score after the press.
  Board a = three_scores();
  a.wait(4000);
  a.read(game(14, 14));
  a.wait(10000);
  a.read(game(14, 17));
  CHECK(a.hold.sync() == TvSync::PICK && a.hold.picks() == 3);
  a.hold.pick(-1, a.now);
  CHECK(a.hold.sync() == TvSync::AHEAD && a.hold.delay() == 0);
  CHECK(is(a.hold.matched(), 14, 14, "touchdown", "MTL") && a.hold.ago(a.hold.matched()) == -4);
  // Or it isn't: wait for it.
  Board w = three_scores();
  w.hold.pick(-1, w.now);
  CHECK(w.hold.sync() == TvSync::WAITING);

  // The question goes when the board moves on, is canceled, or nobody answers
  // for five minutes. Its answer after that does nothing.
  Board m = three_scores();
  m.shown = game(0, 0, GameState::IN, "401772002", 12);
  m.loop();
  CHECK(m.hold.sync() == TvSync::NONE && m.hold.picks() == 0);
  m.hold.pick(0, m.now);
  CHECK(m.hold.sync() == TvSync::NONE && m.hold.delay() == 5);
  Board x = three_scores();
  x.hold.cancel();
  CHECK(x.hold.sync() == TvSync::IDLE && x.hold.delay() == 5);
  Board i = three_scores();
  i.wait(299900);
  CHECK(i.hold.sync() == TvSync::PICK);
  i.wait(100);
  CHECK(i.hold.sync() == TvSync::IDLE);
  // A no after the board moved on puts the delay back; there is no game to
  // wait for, whatever the board shows now.
  Board g = three_scores();
  g.hold.pick(1, g.now);
  g.shown = GameSnapshot{};
  g.loop();
  g.read(game(3, 0, GameState::IN, "401772002", 12));
  CHECK(g.hold.sync() == TvSync::SET && g.hold.delay() == 9);
  g.hold.reject(g.now);
  CHECK(g.hold.sync() == TvSync::NONE && g.hold.delay() == 5);

  // More scores than fit in 90 s: the newest 16. A score taken back isn't one,
  // and both sides scoring between two reads has no name.
  Board t(0);
  t.read(game(0, 0));
  for (int n = 1; n <= 20; n++) {
    t.wait(1000);
    t.read(game(2 * n, 0));
  }
  t.wait(1000);
  t.read(game(38, 0));
  t.wait(1000);
  t.read(game(40, 3));
  t.wait(1000);
  t.hold.press(t.now);
  CHECK(t.hold.picks() == kTvScoreMax && is(t.hold.pick_at(0), 3, 40, "", ""));
  CHECK(is(t.hold.pick_at(1), 0, 40, "", "DAL") && t.hold.pick_at(15).home == 12);
}

static void test_kinds() {
  const auto kind = [](Sport s, int points) { return std::string(tv_score_kind(s, points)); };
  CHECK(kind(Sport::FOOTBALL, 8) == "touchdown" && kind(Sport::FOOTBALL, 6) == "touchdown");
  CHECK(kind(Sport::FOOTBALL, 3) == "field goal" && kind(Sport::FOOTBALL, 1) == "extra point");
  CHECK(kind(Sport::FOOTBALL, 2).empty() && kind(Sport::FOOTBALL, 10).empty());
  CHECK(kind(Sport::BASEBALL, 4) == "run" && kind(Sport::BASKETBALL, 3) == "basket");
  CHECK(kind(Sport::HOCKEY, 1) == "goal" && kind(Sport::SOCCER, 1) == "goal" && kind(Sport::VOLLEYBALL, 1).empty());
}

int main() {
  test_whole();
  test_off();
  test_thirty();
  test_edges();
  test_sync();
  test_pick();
  test_kinds();
  printf("tv delay: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
