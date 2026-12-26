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
  CHECK(b.read(game(3, 0)));
  CHECK(!b.hold.final_waits(b.shown));  // a live game's reads wait: nothing to stay for
  CHECK(b.read(game(3, 0, GameState::POST)));
  CHECK(b.hold.newest(b.shown.state) == GameState::POST);
  CHECK(b.hold.final_waits(b.shown));  // Live games stays on it
  b.wait(20000);
  CHECK(!b.hold.final_waits(b.shown));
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

  // A game that took the board without a read here (Jump to the action, a
  // restart in Favorite teams): the next read waits like any other.
  Board j(30);
  j.shown = game(7, 3);
  CHECK(std::string(j.hold.event()).empty());
  j.hold.start(j.shown);
  CHECK(std::string(j.hold.event()) == "401772001");
  j.wait(10000);
  CHECK(j.read(game(14, 3)));
  j.wait(29900);
  CHECK(j.shown.team_score == 7);
  j.wait(100);
  CHECK(j.shown.team_score == 14);
  // It takes over from the game that waited there.
  CHECK(j.read(game(21, 3)));
  j.shown = game(0, 0, GameState::IN, "401772002", 12);
  j.hold.start(j.shown);
  CHECK(j.hold.held() == 0 && j.read(game(7, 0, GameState::IN, "401772002", 12)));

  // A Live games scan that doesn't list the board's game: stay once for the
  // read that says it's over, then for as long as that final waits.
  Board e(60);
  e.read(game(7, 3));
  e.wait(10000);
  CHECK(e.read(game(14, 3)));
  CHECK(e.hold.stay_for_end(e.shown, false, false));
  CHECK(!e.hold.stay_for_end(e.shown, false, false));
  CHECK(e.read(game(14, 3)));  // it reads as still on: Switch every may leave it
  CHECK(!e.hold.stay_for_end(e.shown, false, false));
  CHECK(e.read(game(14, 3, GameState::POST)));
  CHECK(e.hold.stay_for_end(e.shown, false, false) && e.hold.stay_for_end(e.shown, false, false));
  e.wait(60000);
  CHECK(e.shown.state == GameState::POST && !e.hold.stay_for_end(e.shown, false, false));
  // Another game gets its own look. None with nothing on the board, or with
  // no delay for a game that isn't a favorite's.
  e.shown = GameSnapshot{};
  e.loop();
  CHECK(!e.hold.stay_for_end(e.shown, false, false));
  e.read(game(0, 0, GameState::IN, "401772002", 12));
  CHECK(e.hold.stay_for_end(e.shown, false, false));
  Board z(0);
  z.read(game(7, 3));
  CHECK(!z.hold.stay_for_end(z.shown, false, false));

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

  // Refresh Now all through the wait: the board still moves once the first
  // of those reads is old enough.
  Board f(90);
  f.read(game(0, 0));
  for (int i = 1; i <= 100; i++) {
    f.wait(1000);
    CHECK(f.read(game(i, 0)));
    CHECK(f.hold.held() <= kTvHeldMax);
    CHECK(f.shown.team_score == (i <= 90 ? 0 : i - 90));
  }

  // A read every 5 s, twice as often as a live game gets: each score is up
  // 90 s after its read, all game long.
  Board l(90);
  l.read(game(0, 0));
  for (int i = 1; i <= 60; i++) {
    l.wait(5000);
    CHECK(l.read(game(i, 0)));
    CHECK(l.shown.team_score == (i <= 18 ? 0 : i - 18));
  }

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

// The next play of that live game: a clock, and ESPN's id and words.
static GameSnapshot play(int us, int them, int64_t id, const char *words, int value = 0) {
  GameSnapshot g = game(us, them);
  g.sport = Sport::FOOTBALL;
  g.period = 2;
  g.display_clock = "8:42";
  g.short_detail = "8:42 - 2nd";
  g.down_distance = "1st & 10 at NYG 34";
  g.play_id = id;
  g.last_play = words;
  g.play_value = (int8_t) value;
  return g;
}

static bool is(const TvPlay &e, const char *kind, const char *text, int away, int home, const char *team = "") {
  const bool ok = std::string(e.kind) == kind && std::string(e.text) == text && e.away == away && e.home == home &&
                  std::string(e.team) == team;
  if (!ok)
    printf("  got %s \"%s\" %d-%d \"%s\"\n", e.kind, e.text, e.away, e.home, e.team);
  return ok;
}

// A run at 10 s, a pass at 30 s and a touchdown at 50 s; the press at 72.4 s.
static Board three_plays(int delay) {
  Board b(delay);
  b.read(play(7, 3, 100, "Kickoff"));
  b.wait(10000);
  b.read(play(7, 3, 101, "R.Dowdle left tackle for 3 yards"));
  b.wait(20000);
  b.read(play(7, 3, 102, "D.Prescott pass to C.Lamb for 12 yards"));
  b.wait(20000);
  b.read(play(14, 3, 103, "D.Prescott pass to J.Ferguson, TOUCHDOWN", 7));
  b.wait(22400);
  b.hold.press(b.now);
  return b;
}

static void test_sync() {
  // One tap: the newest play, named, whatever kind it is.
  Board b(5);
  b.read(play(7, 3, 100, "Kickoff"));
  b.wait(10000);
  b.read(play(7, 3, 101, "R.Dowdle left tackle for 3 yards"));
  b.wait(10000);
  b.read(play(7, 3, 101, "R.Dowdle left tackle for 3 yards. ** Injury Update"));  // the same play, reworded
  b.wait(12400);
  CHECK(b.hold.sync() == TvSync::IDLE && b.hold.picks() == 0);
  b.hold.press(b.now);
  CHECK(b.hold.sync() == TvSync::SET && b.hold.delay() == 22 && b.hold.steps() == 1 && b.hold.picks() == 0);
  CHECK(is(b.hold.matched(), "play", "R.Dowdle left tackle for 3 yards", 3, 7) && b.hold.ago(b.hold.matched()) == 22);
  CHECK(std::string(b.hold.matched().clock) == "8:42 2nd" &&
        std::string(b.hold.matched().down) == "1st & 10 at NYG 34");
  CHECK(std::string(b.hold.away()) == "MTL" && std::string(b.hold.home()) == "DAL");
  // Again with that delay on: by the read, not by when the board showed it.
  b.wait(10000);
  CHECK(b.read(play(7, 10, 105, "Rushing touchdown for MTL", 7)));
  b.wait(35000);
  b.hold.press(b.now);
  CHECK(b.hold.sync() == TvSync::SET && b.hold.delay() == 35);
  CHECK(is(b.hold.matched(), "score", "Rushing touchdown for MTL", 10, 7, "MTL"));
  // A nudge keeps it synced; off doesn't.
  b.hold.set_delay(36);
  CHECK(b.hold.sync() == TvSync::SET);
  b.hold.set_delay(0);
  CHECK(b.hold.sync() == TvSync::IDLE);

  // Read in the same second as the press: 1 s, since 0 is off.
  Board c(0);
  c.read(play(7, 3, 100, "Kickoff"));
  c.wait(10000);
  c.read(play(7, 3, 101, "Timeout, Dallas"));
  c.hold.press(c.now);
  CHECK(c.hold.sync() == TvSync::SET && c.hold.delay() == 1);

  // 89.9 s ago still counts, 90 s ago is too old to be the one on the TV.
  for (const uint32_t age : {89900u, 90000u}) {
    Board o(30);
    o.read(play(7, 3, 100, "Kickoff"));
    o.read(play(7, 3, 101, "Timeout, Dallas"));
    o.wait(age);
    o.hold.press(o.now);
    CHECK(o.hold.sync() == (age < 90000 ? TvSync::SET : TvSync::WAITING));
    CHECK(o.hold.delay() == (age < 90000 ? 89 : 30));
  }

  // The play that ended the game counts.
  Board f(0);
  f.read(play(3, 3, 100, "Timeout, Dallas"));
  f.wait(10000);
  GameSnapshot end = play(6, 3, 101, "B.Aubrey 51 yard field goal is GOOD", 3);
  end.state = GameState::POST;
  f.read(end);
  f.wait(40000);
  f.hold.press(f.now);
  CHECK(f.hold.sync() == TvSync::SET && f.hold.delay() == 40);
}

static void test_wrong_play() {
  Board b = three_plays(5);
  CHECK(b.hold.sync() == TvSync::SET && b.hold.delay() == 22);
  CHECK(is(b.hold.matched(), "score", "D.Prescott pass to J.Ferguson, TOUCHDOWN", 3, 14, "DAL"));
  // Wrong play?: the old delay back, and the list counts from the press.
  b.wait(20000);
  b.hold.reject(b.now);
  CHECK(b.hold.sync() == TvSync::PICK && b.hold.delay() == 5 && b.hold.picks() == 3);
  CHECK(is(b.hold.pick_at(0), "score", "D.Prescott pass to J.Ferguson, TOUCHDOWN", 3, 14, "DAL") &&
        b.hold.ago(b.hold.pick_at(0)) == 22);
  CHECK(is(b.hold.pick_at(1), "play", "D.Prescott pass to C.Lamb for 12 yards", 3, 7) &&
        b.hold.ago(b.hold.pick_at(1)) == 42);
  CHECK(is(b.hold.pick_at(2), "play", "R.Dowdle left tackle for 3 yards", 3, 7) &&
        b.hold.ago(b.hold.pick_at(2)) == 62);
  // A play that comes in now isn't in the list and moves nothing in it.
  b.read(play(14, 3, 104, "B.Aubrey extra point is GOOD"));
  CHECK(b.hold.picks() == 3 && b.hold.ago(b.hold.pick_at(0)) == 22);
  b.hold.pick(3, b.now);  // not one of them
  CHECK(b.hold.sync() == TvSync::PICK);
  b.hold.pick(1, b.now);
  CHECK(b.hold.sync() == TvSync::SET && b.hold.delay() == 42 && b.hold.picks() == 0);
  b.hold.pick(0, b.now);  // answered already
  CHECK(b.hold.sync() == TvSync::SET && b.hold.delay() == 42);
  // Wrong again: the same list, and still the delay from before the press.
  b.hold.reject(b.now);
  CHECK(b.hold.sync() == TvSync::PICK && b.hold.delay() == 5 && b.hold.picks() == 3);
  b.hold.cancel();
  CHECK(b.hold.sync() == TvSync::IDLE && b.hold.delay() == 5);
  b.hold.reject(b.now);
  CHECK(b.hold.sync() == TvSync::IDLE);

  // The board moving on (Live games' next game) leaves the question up, and
  // its answer still counts. There is no game to wait for, though.
  Board m = three_plays(5);
  m.shown = game(0, 0, GameState::IN, "401772002", 12);
  m.loop();
  m.read(game(3, 0, GameState::IN, "401772002", 12));
  m.hold.reject(m.now);
  CHECK(m.hold.sync() == TvSync::PICK && m.hold.picks() == 3 && std::string(m.hold.home()) == "DAL");
  m.hold.pick(2, m.now);
  CHECK(m.hold.sync() == TvSync::SET && m.hold.delay() == 62);
  m.hold.reject(m.now);
  m.hold.pick(-1, m.now);
  CHECK(m.hold.sync() == TvSync::NONE && m.hold.delay() == 5);

  // Wrong play? six minutes after the press still asks.
  Board l = three_plays(5);
  l.wait(360000);
  l.hold.reject(l.now);
  l.loop();
  CHECK(l.hold.sync() == TvSync::PICK && l.hold.picks() == 3 && l.hold.delay() == 5);

  // Nobody answers for five minutes.
  Board i = three_plays(5);
  i.hold.reject(i.now);
  i.wait(299900);
  CHECK(i.hold.sync() == TvSync::PICK);
  i.wait(100);
  CHECK(i.hold.sync() == TvSync::IDLE && i.hold.delay() == 5);
}

static void test_not_here_yet() {
  // Not here yet: plays from after the press, in order, until one is picked. The TV is ahead, so the delay goes off.
  Board b = three_plays(30);
  b.hold.reject(b.now);
  b.wait(4000);
  b.read(play(14, 3, 104, "D.Prescott incomplete to J.Ferguson"));  // here before the owner says so
  b.wait(3000);
  b.hold.pick(-1, b.now);
  CHECK(b.hold.sync() == TvSync::WAITING && b.hold.delay() == 30 && b.hold.picks() == 1);
  CHECK(is(b.hold.pick_at(0), "play", "D.Prescott incomplete to J.Ferguson", 3, 14) &&
        b.hold.ago(b.hold.pick_at(0)) == -4);
  const uint32_t steps = b.hold.steps();
  b.wait(3000);
  b.read(play(14, 3, 105, "D.Prescott sacked for -7 yards"));
  CHECK(b.hold.sync() == TvSync::WAITING && b.hold.steps() == steps + 1 && b.hold.picks() == 2);
  b.read(play(14, 3, 105, "D.Prescott sacked for -7 yards"));
  CHECK(b.hold.steps() == steps + 1);  // nothing new in that read
  CHECK(b.hold.ago(b.hold.pick_at(0)) == -4 && b.hold.ago(b.hold.pick_at(1)) == -10);  // the first keeps its number
  CHECK(b.shown.play_id != 105 && b.hold.held() > 0);
  b.hold.pick(2, b.now);
  b.hold.pick(-1, b.now);
  CHECK(b.hold.sync() == TvSync::WAITING);
  b.hold.pick(1, b.now);
  CHECK(b.hold.sync() == TvSync::AHEAD && b.hold.delay() == 0 && b.hold.picks() == 0);
  CHECK(is(b.hold.matched(), "play", "D.Prescott sacked for -7 yards", 3, 14) && b.hold.ago(b.hold.matched()) == -10);
  b.loop();
  CHECK(b.shown.play_id == 105 && b.hold.held() == 0);

  // Nothing in the log: straight to waiting. 90 s from the press with no pick
  // leaves the delay as it was, plays or not.
  for (const bool plays : {false, true}) {
    Board n(30);
    n.read(play(7, 3, 100, "Kickoff"));
    n.hold.press(n.now);
    CHECK(n.hold.sync() == TvSync::WAITING && n.hold.picks() == 0);
    n.wait(10000);
    if (plays)
      n.read(play(7, 3, 101, "Timeout, Dallas"));
    n.wait(79900);
    CHECK(n.hold.sync() == TvSync::WAITING && n.hold.picks() == (plays ? 1 : 0));
    n.wait(100);
    CHECK(n.hold.sync() == TvSync::NONE && n.hold.delay() == 30 && n.hold.picks() == 0);
  }
  // Said so after those 90 s: too late to wait.
  Board l = three_plays(30);
  l.hold.reject(l.now);
  l.wait(90000);
  l.hold.pick(-1, l.now);
  CHECK(l.hold.sync() == TvSync::NONE);

  // None at once: no game, one not started, one over.
  Board e(0);
  e.hold.press(e.now);
  CHECK(e.hold.sync() == TvSync::NONE);
  e.read(game(0, 0, GameState::PRE));
  e.hold.press(e.now);
  CHECK(e.hold.sync() == TvSync::NONE && e.hold.steps() == 2);
  Board p(0);
  p.read(game(9, 3, GameState::POST));
  p.hold.press(p.now);
  CHECK(p.hold.sync() == TvSync::NONE);
  // The board leaving the game ends a wait.
  Board w(0);
  w.read(play(7, 3, 100, "Kickoff"));
  w.hold.press(w.now);
  w.shown = GameSnapshot{};
  w.loop();
  CHECK(w.hold.sync() == TvSync::NONE);
  w.hold.pick(0, w.now);
  CHECK(w.hold.sync() == TvSync::NONE);
}

// The newest line after a read of `was`, then one of `now`; "" for none.
static std::string line_of(const GameSnapshot &was, const GameSnapshot &now) {
  Board b(0);
  b.read(was);
  b.wait(1000);
  b.read(now);
  b.hold.press(b.now);
  if (b.hold.sync() != TvSync::SET)
    return "";
  const TvPlay &m = b.hold.matched();
  return std::string(m.kind) + "|" + m.text + "|" + m.clock + "|" + m.down + "|" + m.team;
}

static void test_lines() {
  // Recorded reads.
  const GameSnapshot picked = read_event("event_nfl_interception.json", Sport::FOOTBALL, 9);
  GameSnapshot before = picked;
  before.play_id--;
  CHECK(line_of(before, picked) ==
        "play|D.Maye pass deep left intended for M.Hollins|14:14 1st|1st & 10 at NE 14|");
  GameSnapshot live = read_event("event_mlb_slam.json", Sport::BASEBALL, 21);
  before = live;
  before.play_id--;
  (live.play_team == live.team_id ? before.team_score : before.opp_score) -= 4;
  CHECK(line_of(before, live) == "score|J. Soto homered to right center (419 feet)|Top 4th||NYM");
  // Halftime, the end of a period and the end of an inning, once each, with
  // ESPN's words for the play giving way.
  const struct {
    const char *file;
    Sport sport;
    uint32_t us;
    const char *line;
  } kBreaks[] = {
      {"event_mchk_live_end1.json", Sport::HOCKEY, 127, "period|End of 1st|||"},
      {"event_soccer_halftime.json", Sport::SOCCER, 0, "period|Halftime|"},
      {"event_nba_end.json", Sport::BASKETBALL, 0, "period|End of 1st|"},
  };
  for (const auto &k : kBreaks) {
    GameSnapshot g;
    std::ifstream f(std::string("fixtures/") + k.file, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    uint32_t us = k.us;
    if (us == 0) {  // either side will do
      const std::string doc = ss.str();
      JsonDocument d;
      deserializeJson(d, doc);
      us = (uint32_t) atol((d["competitions"][0]["competitors"][0]["id"] | "0"));
    }
    CHECK(parse_event_str(ss.str(), k.sport, us, g));
    GameSnapshot was = g;
    was.short_detail = "0:09 - 1st";
    was.soc.status = "STATUS_FIRST_HALF";
    was.nba.phase = Phase::PLAY;
    const std::string got = line_of(was, g);
    CHECK(got.rfind(k.line, 0) == 0);
    if (got.rfind(k.line, 0) != 0)
      printf("  %s: %s\n", k.file, got.c_str());
    CHECK(line_of(g, g).empty());
  }

  // ESPN's score a read before its play, or after it.
  const char *const td = "J.Williams left end for 6 yards, TOUCHDOWN";
  CHECK(line_of(play(7, 3, 1, "Timeout"), play(13, 3, 1, "Timeout")) == "score|DAL touchdown|8:42 2nd||DAL");
  CHECK(line_of(play(7, 3, 2, "Timeout"), play(7, 3, 3, td, 6)) ==
        std::string("play|") + td + "|8:42 2nd|1st & 10 at NYG 34|");
  Board b(0);
  b.read(play(7, 3, 2, "Timeout"));
  b.read(play(7, 3, 3, td, 6));
  b.wait(5000);
  b.read(play(13, 3, 3, td, 6));
  b.wait(5000);
  b.read(play(14, 3, 3, td, 6));  // the try, with the touchdown still the last play
  b.hold.press(b.now);
  b.hold.reject(b.now);
  CHECK(b.hold.picks() == 3 && is(b.hold.pick_at(0), "score", "DAL extra point", 3, 14, "DAL"));
  CHECK(is(b.hold.pick_at(1), "score", td, 3, 13, "DAL") && is(b.hold.pick_at(2), "play", td, 3, 7));
  // Turned on right after a touchdown: the try isn't that touchdown either.
  CHECK(line_of(play(13, 3, 3, td, 6), play(14, 3, 3, td, 6)) == "score|DAL extra point|8:42 2nd||DAL");
#if LEAGUE_UFL()
  // The UFL's try from the 8, and a field goal from 60 yards
  const auto ufl = [](GameSnapshot g) {
    g.ufl = true;
    return g;
  };
  Board u(0);
  u.read(ufl(play(7, 3, 2, "")));
  u.read(ufl(play(13, 3, 3, td, 6)));
  u.wait(5000);
  u.read(ufl(play(16, 3, 3, td, 6)));
  u.hold.press(u.now);
  u.hold.reject(u.now);
  CHECK(is(u.hold.pick_at(0), "score", "DAL 3-point try", 3, 16, "DAL"));
  CHECK(line_of(ufl(play(7, 3, 1, "Timeout")), ufl(play(11, 3, 1, "Timeout"))) ==
        "score|DAL field goal|8:42 2nd||DAL");
#endif
  // Both sides between two reads; a score taken back; a play with no points
  // beside a score that is late.
  CHECK(line_of(play(7, 3, 1, "Timeout"), play(14, 10, 1, "Timeout")) == "score|New score|8:42 2nd||");
  CHECK(line_of(play(13, 3, 1, "Timeout"), play(7, 3, 1, "Timeout")).empty());
  CHECK(line_of(play(7, 3, 1, "Timeout"), play(10, 3, 2, "Kickoff")) == "score|DAL field goal|8:42 2nd||DAL");
  // A new quarter with no play yet, no words, and no change at all.
  GameSnapshot q = play(7, 3, 1, "Timeout");
  q.period = 3;
  CHECK(line_of(play(7, 3, 1, "Timeout"), q) == "period|3rd quarter|8:42 3rd||");
  CHECK(line_of(play(7, 3, 1, "Timeout"), play(7, 3, 2, "")).empty());
  CHECK(line_of(play(7, 3, 1, "Timeout"), play(7, 3, 1, "Timeout")).empty());
  // The end.
  GameSnapshot over = play(7, 3, 1, "Timeout");
  over.state = GameState::POST;
  over.completed = true;
  over.short_detail = "Final";
  CHECK(line_of(play(7, 3, 1, "Timeout"), over) == "period|Final|||");
  CHECK(line_of(over, over).empty());
  // A basketball substitution isn't a play to tap on.
  GameSnapshot sub = play(7, 3, 2, "Naz Reid enters the game for Rudy Gobert");
  sub.sport = Sport::BASKETBALL;
  GameSnapshot shot = play(7, 3, 1, "Naz Reid misses layup");
  shot.sport = Sport::BASKETBALL;
  CHECK(line_of(shot, sub).empty() && !line_of(sub, shot).empty());

  // More plays than fit: the newest 16.
  Board t(0);
  t.read(play(0, 0, 100, "Kickoff"));
  for (int n = 1; n <= 20; n++) {
    t.wait(1000);
    t.read(play(0, 0, 100 + n, ("Play " + std::to_string(n)).c_str()));
  }
  t.hold.press(t.now);
  t.hold.reject(t.now);
  CHECK(t.hold.picks() == kTvPlayMax && is(t.hold.pick_at(0), "play", "Play 20", 0, 0));
  CHECK(is(t.hold.pick_at(15), "play", "Play 5", 0, 0));
}

static void test_words() {
  const auto words = [](const char *raw, Sport sport = Sport::FOOTBALL) {
    GameSnapshot g = play(0, 0, 1, raw);
    g.sport = sport;
    const std::string t = tv_play_text(g);
    CHECK(t.size() <= kTvTextMax);
    return t;
  };
  // No formation or game clock in front; one line, cut between words.
  CHECK(words(" (Shotgun) G.Smith sacked at NYJ 14 for -6 yards (C.Jones).") == "G.Smith sacked at NYJ 14 for -6 yards (C.Jones)");
  CHECK(words(" (Shotgun) D.Jones pass incomplete short middle to A.Dulin.\nPENALTY on DAL") ==
        "D.Jones pass incomplete short middle to A.Dulin");
  CHECK(words("(00:38) No Huddle-Shotgun #17 J.Kohl pass complete short right to #4 J.Resar") ==
        "#17 J.Kohl pass complete short right to #4");
  CHECK(words("(14:52) (Shotgun) S.Darnold up the middle to SEA 40 for 4 (B.Urlacher-Smith)") ==
        "S.Darnold up the middle to SEA 40 for 4");
  // Brackets that are the play, or part of it.
  CHECK(words("(Official Timeout)") == "(Official Timeout)");
  CHECK(words("Morgan Geekie Goal (5) Slap Shot, assists: David Pastrnak (15)", Sport::HOCKEY) ==
        "Morgan Geekie Goal (5) Slap Shot, assists: David");
  CHECK(words("(").compare("(") == 0 && words(" . ").empty() && words("(Shotgun) ") == "(Shotgun)");
  // One long word is cut between letters: 47 bytes of "a", then two-byte letters.
  CHECK(words((std::string(47, 'a') + "\u00e9\u00e9").c_str()) == std::string(47, 'a'));
  CHECK(words("Jos\u00e9 Ram\u00edrez homered") == "Jos\u00e9 Ram\u00edrez homered");
  CHECK(words("cut \xC3") == "cut");  // half a letter would make the state unreadable
  const auto points = [](Sport s, int n) { return std::string(tv_score_word(s, n)); };
  CHECK(points(Sport::FOOTBALL, 8) == "touchdown" && points(Sport::FOOTBALL, 6) == "touchdown");
  CHECK(points(Sport::FOOTBALL, 3) == "field goal" && points(Sport::FOOTBALL, 1) == "extra point");
  CHECK(points(Sport::FOOTBALL, 2) == "score" && points(Sport::FOOTBALL, 10) == "score");
  CHECK(points(Sport::BASEBALL, 4) == "runs" && points(Sport::BASEBALL, 1) == "run");
  CHECK(points(Sport::BASKETBALL, 3) == "basket" && points(Sport::HOCKEY, 1) == "goal");
  CHECK(points(Sport::SOCCER, 1) == "goal" && points(Sport::VOLLEYBALL, 1) == "score");
}

// Favorites take over, no delay: the favorite's game ends between the board's
// last read and the next look for live games, which no longer lists it.
static void test_ended_before_the_look() {
  Board b(0);
  b.read(game(24, 21));
  b.wait(8000);
  const GameSnapshot last = b.shown;
  CHECK(last.state == GameState::IN);
  // Moving on here would leave the win unread. The board stays and reads.
  CHECK(b.hold.stay_for_end(b.shown, true, false));
  GameSnapshot over = game(24, 21, GameState::POST);
  over.completed = true;
  CHECK(!b.read(over));  // up at once
  CHECK(b.shown.state == GameState::POST);
  CHECK(decide_splash(last, b.shown, false, false).text == "DAL WINS!");
  CHECK(!b.hold.stay_for_end(b.shown, true, false));  // its final is up: the next look moves on

  // Nobody's favorite: the board moves on, as Switch every does.
  Board n(0);
  n.read(game(24, 21));
  CHECK(!n.hold.stay_for_end(n.shown, false, false));

  // ESPN still calls it in progress, or doesn't give it: once, then the next
  // look may leave it.
  Board s(0);
  s.read(game(24, 21));
  CHECK(s.hold.stay_for_end(s.shown, true, false));
  CHECK(!s.read(game(24, 21)));
  CHECK(!s.hold.stay_for_end(s.shown, true, false));
  Board f(0);
  f.read(game(24, 21));
  CHECK(f.hold.stay_for_end(f.shown, true, false));
  CHECK(!f.hold.stay_for_end(f.shown, true, false));

  // One look in the third quarter that missed the game doesn't use up its
  // final: the looks after it listed the game again.
  CHECK(!s.hold.stay_for_end(s.shown, true, true));
  CHECK(s.hold.stay_for_end(s.shown, true, false));
}

int main() {
  test_whole();
  test_off();
  test_thirty();
  test_edges();
  test_ended_before_the_look();
  test_sync();
  test_wrong_play();
  test_not_here_yet();
  test_lines();
  test_words();
  printf("tv delay: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
