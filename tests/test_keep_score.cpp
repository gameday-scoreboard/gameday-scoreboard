// Host tests for Keep score: the rules of each game, the remote's presses,
// the requests a phone sends (components/gameday/keep_score.h) and what is
// drawn on every screen size (keep_score_draw.h). The scores expected here
// are worked out by hand from each game's own rules.
// Build with `make` in tests/.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "ArduinoJson.h"
#include "keep_score.h"
#include "keep_score_draw.h"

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

// A game, its clock, and the presses as somebody makes them.
struct Panel {
  KeepGame g;
  KeepRun r;
  uint32_t now{10000};
  explicit Panel(const char *game = nullptr) {
    keep_defaults(this->g);
    if (game != nullptr)
      keep_start(this->g, this->r, (uint8_t) keep_game_index(game), this->now);
  }
  bool press(int button) {  // 1 to 4, or KEEP_OFF and KEEP_NIGHT as they are named
    this->now += 200;
    return keep_press(this->g, this->r, (uint8_t) button, this->now);
  }
  void one(int times = 1) { while (times-- > 0) this->press(16); }
  void two(int times = 1) { while (times-- > 0) this->press(17); }
  void three(int times = 1) { while (times-- > 0) this->press(18); }
  void four(int times = 1) { while (times-- > 0) this->press(19); }
  bool is(int left, int right) const { return this->g.score[0] == left && this->g.score[1] == right; }
  bool wait(uint32_t ms) {
    this->now += ms;
    return keep_tick(this->g, this->r, this->now);
  }
  const char *ask(KeepArgs a) { return keep_request(this->g, this->r, a, this->now); }
  std::string json() const {
    char out[kKeepJsonMax];
    keep_json(out, sizeof(out), this->g, this->r, this->now);
    return out;
  }
};

static KeepArgs act(const char *what) {
  KeepArgs a;
  a.act = what;
  return a;
}
static KeepArgs add(const char *side, const char *n) {
  KeepArgs a = act("add");
  a.side = side;
  a.n = n;
  return a;
}

// Cancellation scoring (American Cornhole Association): only the difference
// of a round counts, and the first to 21 at the end of a round wins.
static void test_cornhole() {
  Panel p("cornhole");
  CHECK(p.g.to == 21 && p.g.by == 1 && p.g.round_n == 1);
  p.one(5);  // one in the hole, two on the board
  p.two(3);  // one in the hole
  CHECK(p.is(0, 0) && p.g.round[0] == 5 && p.g.round[1] == 3);
  p.press(KEEP_NIGHT);
  CHECK(p.is(2, 0) && p.g.round[0] == 0 && p.g.round[1] == 0 && p.g.round_n == 2);
  p.one(4);
  p.two(4);
  p.press(KEEP_NIGHT);
  CHECK(p.is(2, 0) && p.g.round_n == 3);  // a wash
  p.press(KEEP_NIGHT);
  CHECK(p.is(2, 0) && p.g.round_n == 4);  // nobody on the board
  // Four bags in the hole is 12, the most a round can hold
  p.two(14);
  CHECK(p.g.round[1] == 12);
  p.press(KEEP_NIGHT);
  CHECK(p.is(2, 12));
  // Past 21 wins: no bust, and not before the round ends
  p.two(12);
  CHECK(!p.g.over);
  p.press(KEEP_NIGHT);
  CHECK(p.is(2, 24) && p.g.over && p.g.winner == 1 && p.g.wins[1] == 1 && p.g.wins[0] == 0);
  // The phone's Next round with the game won does nothing
  CHECK(p.ask(act("round")) == nullptr && p.is(2, 24) && p.g.round_n == 6);

  // Taking back: from the round first, then from the score
  Panel q("cornhole");
  q.one(3);
  q.three();
  CHECK(q.g.round[0] == 2 && q.is(0, 0));
  q.press(KEEP_NIGHT);
  q.three();
  CHECK(q.is(1, 0));
  q.three(5);
  CHECK(q.is(0, 0));  // never under 0
}

// NIGHT pressed too soon: the round comes back with the points it had, the
// winning one too, and only while the score is still what it left.
static void test_round_back() {
  Panel p("cornhole");
  CHECK(p.ask(act("back")) != nullptr);  // no round has ended
  p.one(4);
  p.two(1);
  p.press(KEEP_NIGHT);
  p.two(5);
  CHECK(p.ask(act("back")) != nullptr && p.is(3, 0) && p.g.round[1] == 5);  // the next one is under way
  p.four(5);
  CHECK(p.ask(act("back")) == nullptr);
  CHECK(p.is(0, 0) && p.g.round[0] == 4 && p.g.round[1] == 1 && p.g.round_n == 1);
  CHECK(p.ask(act("back")) != nullptr);  // one round, not all of them
  p.press(KEEP_NIGHT);
  p.three();  // a point taken off the score: that round is settled
  CHECK(p.is(2, 0) && p.ask(act("back")) != nullptr);

  // The remote's take back after a round that won, whichever side it is for
  for (int button : {18, 19}) {
    Panel w("cornhole");
    for (int i = 0; i < 2; i++) {
      w.one(12);
      w.press(KEEP_NIGHT);
    }
    CHECK(w.is(24, 0) && w.g.over && w.g.wins[0] == 1);
    w.press(button);
    CHECK(w.is(12, 0) && !w.g.over && w.g.wins[0] == 0 && w.g.round[0] == 12 && w.g.round_n == 2);
  }

  // Sides switched between the round and taking it back
  Panel s("horseshoes");
  s.one(6);
  s.two(1);
  s.press(KEEP_NIGHT);
  CHECK(s.ask(act("swap")) == nullptr && s.is(0, 5) && s.ask(act("back")) == nullptr);
  CHECK(s.is(0, 0) && s.g.round[0] == 1 && s.g.round[1] == 6);

  // An empty round has nothing to give back, and a new game none of the last one's
  Panel e("cornhole");
  e.press(KEEP_NIGHT);
  CHECK(e.g.round_n == 2 && e.ask(act("back")) != nullptr);
  e.one();
  e.press(KEEP_NIGHT);
  CHECK(e.ask(act("new")) == nullptr && e.ask(act("back")) != nullptr);
}

// The same button tapped on two phones at once does what one tap does.
static void test_two_phones() {
  Panel p("cornhole");
  p.one(3);
  KeepArgs round = act("round");
  round.at = "1";
  CHECK(p.ask(round) == nullptr && p.ask(round) == nullptr);
  CHECK(p.is(3, 0) && p.g.round_n == 2);
  p.two(2);  // the second phone still says round 1: round 2 goes on
  CHECK(p.ask(round) == nullptr && p.g.round[1] == 2);
  round.at = "0";
  CHECK(p.ask(round) != nullptr);

  Panel c("timed");
  KeepArgs clock = act("clock");
  clock.on = "1";
  CHECK(c.ask(clock) == nullptr && c.ask(clock) == nullptr && c.r.running);
  c.wait(5000);
  CHECK(c.ask(clock) == nullptr && keep_clock_s(c.g, c.r, c.now) == 595);  // still counting from the first tap
  clock.on = "0";
  CHECK(c.ask(clock) == nullptr && c.ask(clock) == nullptr && !c.r.running);
  clock.on = "2";
  CHECK(c.ask(clock) != nullptr && !c.r.running);

  Panel n("pingpong");
  n.one(11);
  CHECK(n.g.over && n.ask(act("new")) == nullptr && n.ask(act("new")) == nullptr);
  CHECK(keep_server(n.g) == 1 && n.g.wins[0] == 1);  // the serve changed once
}

// Whole afternoons of anybody pressing anything: what is kept always makes
// sense, always reads as JSON, and a round ended and taken back is the round.
static void test_long_afternoons() {
  static const char *const kActs[] = {"add", "add", "add", "add", "round", "back", "clock", "reset", "new", "swap", "serve"};
  uint32_t seed = 12345;
  auto roll = [&seed](uint32_t n) {
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 16) % n;
  };
  int wins = 0, backs = 0;
  for (const KeepRules &rules : kKeepGames) {
    Panel p(rules.key);
    for (int i = 0; i < 20000; i++) {
      const bool was_over = p.g.over;
      if (roll(3) == 0) {
        p.press(roll(12) == 0 ? (int) KEEP_NIGHT : 16 + (int) roll(4));
      } else {
        KeepArgs a = act(kActs[roll(sizeof(kActs) / sizeof(kActs[0]))]);
        char n[4];
        snprintf(n, sizeof(n), "%d", (int) roll(12) - 2);
        a.side = roll(2) ? "1" : "0";
        a.n = n;
        p.ask(a);
      }
      p.wait(roll(20000));
      wins += p.g.over && !was_over;
      if (!keep_valid(p.g) || !p.g.on) {
        CHECK(!"a game that makes sense, still on");
        return;
      }
      if (i % 100 == 0) {
        JsonDocument doc;
        CHECK(!deserializeJson(doc, p.json()) && doc["undo"].is<bool>());
      }
      if (rules.round != 0 && !p.g.over && (p.g.round[0] | p.g.round[1]) != 0) {
        Panel q = p;
        q.press(KEEP_NIGHT);
        if (q.g.undo) {
          backs++;
          CHECK(q.ask(act("back")) == nullptr && q.is(p.g.score[0], p.g.score[1]) && q.g.round_n == p.g.round_n &&
                q.g.round[0] == p.g.round[0] && q.g.round[1] == p.g.round[1] && q.g.over == p.g.over &&
                q.g.wins[0] == p.g.wins[0] && q.g.wins[1] == p.g.wins[1]);
        }
      }
    }
  }
  CHECK(wins > 100 && backs > 1000);  // it was played, not idle
}

// Horseshoes: two ringers are 6, the most one side makes in an inning.
static void test_horseshoes() {
  Panel p("horseshoes");
  p.one(8);
  CHECK(p.g.round[0] == 6);
  p.two(3);
  p.press(KEEP_NIGHT);
  CHECK(p.is(3, 0));
}

// ITTF 2.11, 2.13.3 and 2.13.5: 11 points, ahead by 2; the serve changes
// every 2 points, and every point from 10-10; who served first receives
// first in the next game.
static void test_pingpong() {
  Panel p("pingpong");
  CHECK(keep_server(p.g) == 0);
  p.press(19);  // nothing scored yet: 4 gives the first serve to the right side
  CHECK(keep_server(p.g) == 1 && p.is(0, 0));
  p.press(18);
  CHECK(keep_server(p.g) == 0 && p.is(0, 0));
  // Serves of the first 24 points, by hand: two each to 10-10, then one each
  const int want[] = {0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 1};
  for (int i = 0; i < 24; i++) {
    CHECK(keep_server(p.g) == want[i]);
    i % 2 == 0 ? p.one() : p.two();
  }
  CHECK(p.is(12, 12) && !p.g.over);
  p.two();
  CHECK(!p.g.over);  // 12-13
  p.two();
  CHECK(p.is(12, 14) && p.g.over && p.g.winner == 1);

  // The winning press pressed twice doesn't clear the board
  p.two();
  CHECK(p.g.over && p.is(12, 14));
  p.now += 3000;
  p.one();
  CHECK(!p.g.over && p.is(0, 0) && p.g.wins[0] == 0 && p.g.wins[1] == 1);
  CHECK(keep_server(p.g) == 1);  // the other side starts

  // 11-9 wins at once; the winning point can be taken back
  Panel q("pingpong");
  q.one(9);
  q.two(9);
  q.one();
  CHECK(!q.g.over);
  q.one();
  CHECK(q.g.over && q.g.winner == 0 && q.g.wins[0] == 1);
  q.press(19);  // the loser's take back would change a won game's score too
  CHECK(q.is(11, 8) && q.g.over && q.g.wins[0] == 1);
  Panel w("pingpong");
  w.one(9);
  w.two(9);
  w.one(2);
  w.three();
  CHECK(!w.g.over && w.is(10, 9) && w.g.wins[0] == 0);
}

static void test_other_games() {
  Panel v("volleyball");
  v.one(24);
  v.two(24);
  v.one();
  CHECK(!v.g.over);
  v.one();
  CHECK(v.g.over && v.is(26, 24));
  Panel h("hoops");
  h.two(20);
  h.one(20);
  h.one();
  CHECK(h.g.over && h.is(21, 20));  // first to 21, by 1
  Panel k("pickleball");
  k.one(10);
  k.two(10);
  k.one();
  CHECK(!k.g.over);
  // No end: it goes on, to the most it can show
  Panel s("score");
  for (int i = 0; i < 25; i++)
    CHECK(s.ask(add("0", "9")) == nullptr);
  CHECK(s.is(199, 0) && !s.g.over);
}

static void test_clock() {
  Panel p("timed");
  CHECK(keep_clock_s(p.g, p.r, p.now) == 600 && !p.r.running);
  p.press(KEEP_NIGHT);
  CHECK(p.r.running);
  p.wait(90500);
  CHECK(keep_clock_s(p.g, p.r, p.now) == 510);  // 90 whole seconds gone
  p.press(KEEP_NIGHT);
  CHECK(!p.r.running);
  const uint32_t left = keep_clock_s(p.g, p.r, p.now);
  p.wait(60000);
  CHECK(keep_clock_s(p.g, p.r, p.now) == left);
  p.one(2);
  p.two();
  p.press(KEEP_NIGHT);
  CHECK(p.wait(601000));
  CHECK(keep_clock_s(p.g, p.r, p.now) == 0 && keep_buzzer(p.g, p.r) && p.g.over && p.g.winner == 0);

  // Tied when it runs out: the next point wins
  Panel t("timed");
  t.one(3);
  t.two(3);
  t.press(KEEP_NIGHT);
  t.wait(600000);
  CHECK(keep_buzzer(t.g, t.r) && !t.g.over && !t.r.running);
  // A power cut here keeps only the game (KeepGame): the next point still wins
  Panel cut;
  cut.g = t.g;
  cut.two();
  CHECK(cut.g.over && cut.g.winner == 1);
  t.press(KEEP_NIGHT);
  CHECK(!t.r.running);  // nothing left to run
  t.two();
  CHECK(t.g.over && t.g.winner == 1 && t.is(3, 4));
  t.now += 5000;
  t.one();
  CHECK(!t.g.over && keep_clock_s(t.g, t.r, t.now) == 600 && !keep_buzzer(t.g, t.r));

  // Stopping it ten times in the middle of a second gives nobody time back
  Panel s("timed");
  for (int i = 0; i < 10; i++) {
    s.press(KEEP_NIGHT);
    s.now += 1500 - 200;  // press() adds 200 ms
    s.press(KEEP_NIGHT);
  }
  CHECK(keep_clock_s(s.g, s.r, s.now) == 585);

  // A game with no clock gets one that counts up, over the 49.7 day wrap too
  Panel u("score");
  u.now = 0xFFFFF000u;
  u.press(KEEP_NIGHT);
  u.wait(65000);
  CHECK(u.r.running && keep_clock_s(u.g, u.r, u.now) == 65);
  CHECK(u.ask(act("reset")) == nullptr && keep_clock_s(u.g, u.r, u.now) == 0 && !u.r.running);
  u.press(KEEP_NIGHT);
  for (int i = 0; i < 60; i++)
    u.wait(100000), u.r.touched_ms = u.now;
  CHECK(keep_clock_s(u.g, u.r, u.now) == 99 * 60 + 59);  // as far as it shows
}

static void test_off_and_leaving() {
  Panel p("cornhole");
  p.one(2);
  CHECK(p.press(KEEP_OFF) && p.g.on && p.r.ask_ms != 0);
  p.one();
  CHECK(p.g.on && p.r.ask_ms == 0 && p.g.round[0] == 2);  // keeps playing, scores nothing
  p.press(KEEP_OFF);
  p.wait(5000);
  CHECK(p.r.ask_ms == 0 && p.g.on);
  p.press(KEEP_OFF);
  CHECK(p.g.on);  // too late for a second one: asks again
  p.press(KEEP_OFF);
  CHECK(!p.g.on);
  CHECK(!p.press(16) && !p.press(KEEP_OFF));  // down: the remote is the panel's again

  // Brighter after OFF keeps playing too: the next OFF asks again
  Panel b("score");
  b.press(KEEP_OFF);
  CHECK(!b.press(9) && b.r.ask_ms == 0);
  b.press(KEEP_OFF);
  CHECK(b.g.on);

  // Buttons it leaves alone while it is up: ON, dimmer, brighter
  Panel q("score");
  CHECK(!q.press(KEEP_ON) && !q.press(8) && !q.press(9) && !q.press(20));

  // Nobody there: three hours, ten minutes after a win
  Panel n("score");
  n.wait(3u * 3600u * 1000u - 1);
  CHECK(n.g.on);
  n.wait(1);
  CHECK(!n.g.on);
  Panel o("hoops");
  o.one(21);
  o.wait(10u * 60u * 1000u - 1);
  CHECK(o.g.on);
  o.wait(1);
  CHECK(!o.g.on);
}

static void test_remote_start() {
  Panel p("pingpong");
  KeepArgs a = act("start");
  a.game = "pingpong";
  a.to = "21";
  a.name[0] = "Sam";
  CHECK(p.ask(a) == nullptr);
  p.one(5);
  p.press(KEEP_OFF);
  p.press(KEEP_OFF);
  keep_start_again(p.g, p.r, p.now);
  // The same game to the same points with the same names, from nothing
  CHECK(p.g.on && p.is(0, 0) && p.g.to == 21 && p.g.by == 2 && p.g.clock == 0 && !strcmp(p.g.name[0], "SAM"));
  Panel t;
  keep_start_again(t.g, t.r, t.now);  // a panel that never played: just keep score
  CHECK(t.g.on && t.g.game == 0 && t.g.to == 0 && keep_valid(t.g));
}

static void test_requests() {
  Panel p;
  const KeepGame before = p.g;
  auto refused = [&p, &before](const KeepArgs &a) {
    return p.ask(a) != nullptr && memcmp(&p.g, &before, sizeof(before)) == 0;
  };
  CHECK(refused(KeepArgs{}));
  CHECK(refused(act("")));
  CHECK(refused(add("0", "1")));  // nothing started
  CHECK(refused(act("round")) && refused(act("end")) && refused(act("dance")));
  KeepArgs a = act("start");
  a.game = "curling";
  CHECK(refused(a));
  a.game = "cornhole";
  for (const char *to : {"100", "-1", "ten", "21 ", "1e1", ""}) {
    a.to = to;
    CHECK(refused(a));
  }
  a.to = nullptr;
  for (const char *by : {"0", "3", "x"}) {
    a.by = by;
    CHECK(refused(a));
  }
  a.by = nullptr;
  a.mins = "100";
  CHECK(refused(a));
  a.mins = nullptr;
  for (const char *rgb : {"red", "12345", "1234567", "-12345", " 12345", "0x1234", "GG0000"}) {
    a.rgb[1] = rgb;
    CHECK(refused(a));
  }
  a.rgb[1] = "#20c060";
  a.name[1] = "Uncle Ray";
  a.to = "15";
  a.mins = "5";
  CHECK(p.ask(a) == nullptr);
  CHECK(p.g.on && p.g.to == 15 && p.g.rgb[1] == 0x20C060 && !strcmp(p.g.name[1], "UNCLE RAY"));
  CHECK(keep_clock_s(p.g, p.r, p.now) == 300);

  for (const char *n : {"0", "10", "-10", "", "one", "99999999999999999999"})
    CHECK(p.ask(add("0", n)) != nullptr);
  CHECK(p.ask(add("2", "1")) != nullptr && p.ask(add("", "1")) != nullptr);
  CHECK(p.g.round[0] == 0 && p.g.round[1] == 0);
  CHECK(p.ask(add("1", "3")) == nullptr && p.g.round[1] == 3);

  // Over: a point is refused in words, the winner's take back isn't
  Panel w("hoops");
  for (int i = 0; i < 7; i++)
    w.ask(add("0", "3"));
  CHECK(w.g.over && w.is(21, 0));
  CHECK(w.ask(add("1", "2")) != nullptr && w.is(21, 0));
  CHECK(w.ask(add("0", "-1")) == nullptr && !w.g.over && w.is(20, 0) && w.g.wins[0] == 0);

  // Switching sides takes everything along
  Panel s("pingpong");
  KeepArgs names = act("names");
  names.name[0] = "Sam";
  names.name[1] = "Alex";
  CHECK(s.ask(names) == nullptr);
  s.one(3);
  s.two();
  const int serving = keep_server(s.g);
  CHECK(s.ask(act("swap")) == nullptr);
  CHECK(s.is(1, 3) && !strcmp(s.g.name[0], "ALEX") && s.g.rgb[0] == kKeepRgb[1] && keep_server(s.g) == 1 - serving);
  KeepArgs serve = act("serve");
  for (const char *side : {"0", "1"}) {
    serve.side = side;
    CHECK(s.ask(serve) == nullptr && keep_server(s.g) == atoi(side) && s.is(1, 3));
  }
  CHECK(s.ask(act("end")) == nullptr && !s.g.on);
}

static void test_names() {
  char name[kKeepNameMax + 1] = "HOME";
  keep_name(name, "  the bag boys  ");
  CHECK(!strcmp(name, "THE BAG BO"));
  keep_name(name, "Jos\xC3\xA9");
  CHECK(!strcmp(name, "JOS"));  // letters the panel's fonts don't have are left out
  keep_name(name, "\xF0\x9F\x8C\xBD");
  CHECK(!strcmp(name, "JOS"));  // nothing left: the one it had
  keep_name(name, "   ");
  CHECK(!strcmp(name, "JOS"));
  keep_name(name, nullptr);
  CHECK(!strcmp(name, "JOS"));
  keep_name(name, "Team A   x");
  CHECK(!strcmp(name, "TEAM A   X"));
}

static void test_json() {
  Panel p("pingpong");
  KeepArgs names = act("names");
  names.name[0] = "\"\"\"\"\"\"\"\"\"\"";
  names.name[1] = "\\\\\\\\\\\\\\\\\\\\";
  CHECK(p.ask(names) == nullptr);
  p.g.score[0] = p.g.score[1] = 199;
  p.g.wins[0] = p.g.wins[1] = 99;
  p.g.clock = (uint8_t) KeepClock::UP;
  p.g.clock_s = 5999;
  const std::string text = p.json();
  CHECK(text.size() < kKeepJsonMax - 1);
  JsonDocument doc;
  CHECK(!deserializeJson(doc, text));
  CHECK(doc["on"] == true && doc["game"] == "pingpong" && doc["to"] == 11 && doc["by"] == 2 && doc["clock"] == 5999);
  CHECK(doc["sides"][0]["name"] == "\"\"\"\"\"\"\"\"\"\"" && doc["sides"][1]["name"] == "\\\\\\\\\\\\\\\\\\\\");
  CHECK(doc["sides"][0]["rgb"] == "E8303A" && doc["sides"][1]["score"] == 199 && doc["winner"] == -1);
  Panel q;
  JsonDocument off;
  CHECK(!deserializeJson(off, q.json()));
  CHECK(off["on"] == false && off["clock"] == -1 && off["serve"] == -1 && off["game"] == "score");
}

// tests/fixtures/keep_cases.json, which the device page's mock runs too.
static void test_cases() {
  FILE *file = fopen("fixtures/keep_cases.json", "rb");
  CHECK(file != nullptr);
  if (file == nullptr)
    return;
  std::string text;
  char buf[4096];
  for (size_t n; (n = fread(buf, 1, sizeof(buf), file)) > 0;)
    text.append(buf, n);
  fclose(file);
  JsonDocument table;
  CHECK(!deserializeJson(table, text));
  int steps = 0;
  for (JsonObjectConst c : table["cases"].as<JsonArrayConst>()) {
    Panel p;
    for (JsonArrayConst step : c["steps"].as<JsonArrayConst>()) {
      steps++;
      // A form body: + for a space, %23 the only escape used
      const std::string post = step[0].as<const char *>();
      static const char *const kNames[] = {"do", "game", "to", "by", "mins", "side", "n", "left", "right", "lc", "rc", "at", "on"};
      std::string v[13];
      const char *a[13]{};
      for (size_t at = 0; at < post.size();) {
        const size_t end = std::min(post.find('&', at), post.size()), eq = post.find('=', at);
        for (int i = 0; i < 13; i++)
          if (post.compare(at, eq - at, kNames[i]) == 0) {
            for (size_t k = eq + 1; k < end; k++) {
              const bool hash = post.compare(k, 3, "%23") == 0;
              v[i] += hash ? '#' : post[k] == '+' ? ' ' : post[k];
              k += hash ? 2 : 0;
            }
            a[i] = v[i].c_str();
          }
        at = end + 1;
      }
      const char *why = p.ask({a[0], a[1], a[2], a[3], a[4], a[5], a[6], {a[7], a[8]}, {a[9], a[10]}, a[11], a[12]});
      JsonDocument doc;
      CHECK(!deserializeJson(doc, p.json()));
      JsonObjectConst want = step[1];
      bool ok = (why != nullptr) == (want["refused"] | false);
      for (JsonPairConst w : want) {
        const std::string key = w.key().c_str();
        if (key == "refused")
          continue;
        if (w.value().is<JsonArrayConst>()) {
          const char *field = key == "points" ? "round" : w.key().c_str();
          ok = ok && doc["sides"][0][field] == w.value()[0] && doc["sides"][1][field] == w.value()[1];
        } else {
          ok = ok && doc[key] == w.value();
        }
      }
      if (!ok)
        printf("%s: after %s the panel says %s\n", c["name"].as<const char *>(), post.c_str(), p.json().c_str());
      CHECK(ok);
    }
  }
  CHECK(steps == 82);
}

// A game read from flash that a build never wrote is refused.
static void test_saved() {
  Panel p("cornhole");
  CHECK(keep_valid(p.g));
  auto bad = [&p](void (*spoil)(KeepGame &)) {
    KeepGame g = p.g;
    spoil(g);
    return !keep_valid(g);
  };
  CHECK(bad([](KeepGame &g) { g.game = kKeepGameCount; }));
  CHECK(bad([](KeepGame &g) { g.to = 100; }));
  CHECK(bad([](KeepGame &g) { g.by = 0; }));
  CHECK(bad([](KeepGame &g) { g.score[1] = 200; }));
  CHECK(bad([](KeepGame &g) { g.winner = 2; }));
  CHECK(bad([](KeepGame &g) { g.clock = 3; }));
  CHECK(bad([](KeepGame &g) { g.clock_s = 6000; }));
  CHECK(bad([](KeepGame &g) { g.name[1][kKeepNameMax] = 'X'; }));
  CHECK(bad([](KeepGame &g) { memset((void *) &g, 0xFF, sizeof(g)); }));
}

// ---- The picture ----

struct Shot {
  int w, h;
  std::vector<uint16_t> px;
  CelebFrame f;
  // Rows past each edge that nothing may write
  Shot(int w, int h) : w(w), h(h), px((size_t) (w + 8) * (h + 16), 0xABCD) {
    this->f.px = this->px.data() + 8 * (w + 8);
    this->f.w = w;
    this->f.h = h;
    this->f.stride = w + 8;
  }
  bool inside() const {
    for (int y = 0; y < this->h + 16; y++)
      for (int x = 0; x < this->w + 8; x++)
        if ((y < 8 || y >= this->h + 8 || x >= this->w) && this->px[(size_t) y * (this->w + 8) + x] != 0xABCD)
          return false;
    return true;
  }
  uint16_t at(int x, int y) const { return this->f.px[y * this->f.stride + x]; }
  // Whether a column, top to bottom of the numbers, has anything lit
  bool lit(int x, int y0, int y1) const {
    for (int y = y0; y <= y1; y++)
      if (this->at(x, y) != 0)
        return true;
    return false;
  }
};

static const int kSizes[][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};

static void test_pictures_stay_inside() {
  for (const auto &size : kSizes)
    for (const KeepRules &rules : kKeepGames)
      for (int score : {0, 7, 88, 199}) {
        Panel p(rules.key);
        memcpy(p.g.name[0], "WWWWWWWWWW", 11);
        p.g.score[0] = p.g.score[1] = (uint8_t) score;
        p.g.wins[0] = p.g.wins[1] = 99;
        p.g.clock = (uint8_t) KeepClock::UP;
        p.g.clock_s = 5999;
        for (int what = 0; what < 5; what++) {
          Shot s(size[0], size[1]);
          p.r.ask_ms = what == 1 ? p.now : 0;
          p.r.help_ms = what == 2 ? p.now : 0;
          p.g.over = what == 3;
          p.g.clock = (uint8_t) (what == 4 ? KeepClock::DOWN : KeepClock::UP);
          p.g.clock_s = what == 4 ? 0 : 5999;
          p.r.touched_ms = p.now;
          keep_draw(s.f, p.g, p.r, p.now);
          CHECK(s.inside());
          if (what == 3) {
            keep_draw_win(s.f, p.g);
            CHECK(s.inside());
          }
        }
      }
}

// Every word on the two cards fits its line whole on every screen.
static void test_words_fit() {
  for (const KeepRules &rules : kKeepGames) {
    CHECK(keep_text_w(rules.small, kKeepF8) <= 64);
    CHECK(keep_text_w(rules.name, kKeepF12) <= 128);
  }
}

// 27 and 30 must not read as 2730: a gap of black columns between the two
// numbers, wider than the one inside a number.
static void test_numbers_stand_apart() {
  for (const auto &size : kSizes) {
    Panel p("score");
    p.g.score[0] = 27;
    p.g.score[1] = 30;
    Shot s(size[0], size[1]);
    keep_draw(s.f, p.g, p.r, p.now);
    const KeepLayout l = keep_layout(size[0], size[1]);
    int gaps[4]{}, n = 0, run = 0;
    bool seen = false;
    for (int x = 0; x < size[0]; x++) {
      if (s.lit(x, l.num_y, l.num_y + l.num_h - 1)) {
        if (seen && run > 0 && n < 4)
          gaps[n++] = run;
        seen = true;
        run = 0;
      } else {
        run++;
      }
    }
    // The column in the middle of a 256 wide screen has words of its own
    if (!l.column) {
      CHECK(n == 3);
      CHECK(gaps[1] >= 2 * gaps[0] && gaps[1] >= 2 * gaps[2]);
    }
    // Readable across a yard: digits at least half a 64 high screen
    CHECK(l.num_h * 2 >= 64);
  }
}

// The picture is drawn again when it would look different, and only then.
static void test_picture_key() {
  Panel p("timed");
  const uint32_t still = keep_picture_key(p.g, p.r, p.now);
  CHECK(still != 0 && still == keep_picture_key(p.g, p.r, p.now + 5000));
  p.press(KEEP_NIGHT);
  const uint32_t a = keep_picture_key(p.g, p.r, p.now + 100);
  CHECK(a == keep_picture_key(p.g, p.r, p.now + 900));
  CHECK(a != keep_picture_key(p.g, p.r, p.now + 1100));
  p.press(KEEP_OFF);
  CHECK(a != keep_picture_key(p.g, p.r, p.now));
}

static void test_win_plan() {
  Panel p("hoops");
  p.one(21);
  CHECK(!celeb_animated(keep_win_plan(p.g, CelebLevel::OFF).kind));
  CHECK(keep_win_plan(p.g, CelebLevel::FULL).kind == CelebKind::WIN);
  CHECK(keep_win_plan(p.g, CelebLevel::SUBTLE).kind == CelebKind::FLASH);
}

int main() {
  test_cornhole();
  test_horseshoes();
  test_pingpong();
  test_other_games();
  test_clock();
  test_round_back();
  test_two_phones();
  test_long_afternoons();
  test_off_and_leaving();
  test_remote_start();
  test_requests();
  test_names();
  test_json();
  test_cases();
  test_saved();
  test_pictures_stay_inside();
  test_words_fit();
  test_numbers_stand_apart();
  test_picture_key();
  test_win_plan();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
