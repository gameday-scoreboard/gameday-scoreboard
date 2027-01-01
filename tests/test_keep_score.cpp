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
  KeepUndo u;
  uint32_t now{10000};
  explicit Panel(const char *game = nullptr) {
    keep_defaults(this->g);
    if (game != nullptr)
      keep_start(this->g, this->r, (uint8_t) keep_game_index(game), this->now);
  }
  bool press(int button) {  // 1 to 4, or KEEP_OFF and KEEP_NIGHT as they are named
    this->now += 200;
    return keep_press(this->g, this->r, this->u, (uint8_t) button, this->now);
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
  const char *ask(KeepArgs a) { return keep_request(this->g, this->r, this->u, a, this->now); }
  std::string json() const {
    char out[kKeepJsonMax];
    keep_json(out, sizeof(out), this->g, this->r, this->u, this->now);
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

static KeepArgs bag(const char *side, const char *hole, const char *n = "1") {
  KeepArgs a = add(side, n);
  a.act = "bag";
  a.hole = hole;
  return a;
}
static KeepArgs fix(const char *at, const char *l, const char *right) {
  KeepArgs a = act("fix");
  a.at = at;
  a.l = l;
  a.r = right;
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

  // Taking back: from the round, then the round before is open again
  Panel q("cornhole");
  q.one(3);
  q.three();
  CHECK(q.g.round[0] == 2 && q.is(0, 0));
  q.press(KEEP_NIGHT);
  CHECK(q.is(2, 0) && q.g.round_n == 2);
  q.three();
  CHECK(q.is(0, 0) && q.g.round_n == 1 && q.g.round[0] == 2);
  q.three(5);
  CHECK(q.is(0, 0) && q.g.round[0] == 0);  // never under 0
}

// The bags themselves: 3 in the hole, 1 on the board, four a side.
static void test_bags() {
  Panel p("cornhole");
  CHECK(p.ask(bag("0", "1")) == nullptr && p.ask(bag("0", "0")) == nullptr && p.ask(bag("0", "0")) == nullptr);
  CHECK(p.g.round[0] == 5 && p.g.hole[0] == 1 && keep_board(p.g, 0) == 2);
  CHECK(p.ask(bag("0", "1")) == nullptr && p.g.round[0] == 8);
  CHECK(p.ask(bag("0", "0")) != nullptr && p.ask(bag("0", "1")) != nullptr && p.g.round[0] == 8);  // all four
  CHECK(p.ask(bag("0", "0", "-1")) == nullptr && p.g.round[0] == 7 && p.g.hole[0] == 2);
  CHECK(p.ask(bag("1", "1", "-1")) == nullptr && p.g.round[1] == 0);  // none there: nothing happens
  CHECK(p.ask(bag("1", "2")) != nullptr && p.ask(bag("1", "1", "2")) != nullptr && p.ask(bag("2", "1")) != nullptr);
  p.press(KEEP_NIGHT);
  CHECK(p.is(7, 0) && p.g.hole[0] == 0);
  // The remote counts points: more than 4 of them can't all be on the board
  const int want[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 3, 4};  // bags in the hole after 1 to 12 presses
  for (int i = 0; i < 12; i++) {
    p.two();
    CHECK(p.g.round[1] == i + 1 && p.g.hole[1] == want[i]);
  }
  p.four(11);
  CHECK(p.g.round[1] == 1 && p.g.hole[1] == 0);
  // Other games have no bags, and a won game takes none
  Panel k("pingpong");
  CHECK(k.ask(bag("0", "1")) != nullptr && k.is(0, 0));
  Panel h("horseshoes");
  CHECK(h.ask(bag("0", "1")) == nullptr && h.ask(bag("0", "1")) == nullptr && h.ask(bag("0", "1")) != nullptr);
  CHECK(h.g.round[0] == 6);
}

// Undo takes back one tap at a time, the winning one and Start over too.
static void test_undo() {
  Panel p("cornhole");
  CHECK(p.ask(act("undo")) != nullptr);
  p.ask(bag("0", "1"));
  p.ask(bag("1", "0"));
  p.press(KEEP_NIGHT);
  CHECK(p.is(2, 0) && keep_undo_next(p.g, p.u) == KeepDid::ROUND);
  p.ask(bag("1", "1"));
  CHECK(p.ask(act("undo")) == nullptr && p.is(2, 0) && p.g.round[1] == 0 && p.g.round_n == 2);
  CHECK(p.ask(act("undo")) == nullptr && p.is(0, 0) && p.g.round[0] == 3 && p.g.hole[0] == 1 && p.g.round_n == 1);
  CHECK(p.ask(act("undo")) == nullptr && p.g.round[1] == 0 && p.g.round[0] == 3);
  CHECK(p.ask(act("undo")) == nullptr && p.g.round[0] == 0);
  CHECK(p.ask(act("undo")) != nullptr);

  // A name changed since stays changed, and sides switched in between are switched back first
  Panel s("cornhole");
  s.ask(bag("0", "1"));
  KeepArgs names = act("names");
  names.name[0] = "Sam";
  names.rgb[0] = "20C060";
  s.ask(names);
  s.ask(act("swap"));
  CHECK(s.g.round[1] == 3 && !strcmp(s.g.name[1], "Sam"));
  CHECK(s.ask(act("undo")) == nullptr && s.g.round[0] == 3 && !strcmp(s.g.name[0], "Sam"));
  CHECK(s.ask(act("undo")) == nullptr && s.g.round[0] == 0 && !strcmp(s.g.name[0], "Sam") && s.g.rgb[0] == 0x20C060);

  // Start over by mistake: the score and the time come back
  Panel t("timed");
  t.one(3);
  t.press(KEEP_NIGHT);
  t.wait(90000);
  CHECK(t.ask(act("new")) == nullptr && t.is(0, 0) && keep_clock_s(t.g, t.r, t.now) == 600);
  CHECK(t.ask(act("undo")) == nullptr && t.is(3, 0) && keep_clock_s(t.g, t.r, t.now) == 510 && !t.r.running);
  // A point taken back leaves the clock running where it is
  t.press(KEEP_NIGHT);
  t.two();
  t.wait(10000);
  CHECK(t.ask(act("undo")) == nullptr && t.is(3, 0) && t.r.running && keep_clock_s(t.g, t.r, t.now) == 500);

  // The next game started, then back to the win before it
  Panel w("hoops");
  w.one(21);
  w.now += 5000;
  w.one();
  CHECK(w.is(0, 0) && w.g.wins[0] == 1);
  CHECK(w.ask(act("undo")) == nullptr && w.is(21, 0) && w.g.over && w.g.wins[0] == 1);
  CHECK(w.ask(act("undo")) == nullptr && w.is(20, 0) && !w.g.over && w.g.wins[0] == 0);

  // After a power cut only the game is left (KeepGame): the last round, or the winning point
  Panel cut("cornhole");
  cut.one(12);
  cut.press(KEEP_NIGHT);
  cut.u = KeepUndo{};
  CHECK(cut.ask(act("undo")) == nullptr && cut.g.round[0] == 12 && cut.is(0, 0) && cut.ask(act("undo")) != nullptr);
  w.one();
  w.u = KeepUndo{};
  CHECK(w.g.over && w.ask(act("undo")) == nullptr && w.is(20, 0) && w.ask(act("undo")) != nullptr);

  // The last 24, and the ones before them stay as they were
  Panel l("score");
  for (int i = 0; i < 30; i++)
    l.ask(add("0", "1"));
  int back = 0;
  while (l.ask(act("undo")) == nullptr)
    back++;
  CHECK(back == 24 && l.is(6, 0));
  CHECK(l.ask(act("clock")) == nullptr && l.ask(act("undo")) != nullptr);  // the clock isn't something to undo
}

// A round written down wrong is put right later, and the score with it.
static void test_fix() {
  Panel p("cornhole");
  p.one(5), p.two(3), p.press(KEEP_NIGHT);   // 2 to 0
  p.two(6), p.press(KEEP_NIGHT);             // 2 to 6
  p.one(4), p.press(KEEP_NIGHT);             // 6 to 6
  CHECK(p.is(6, 6) && p.g.hist_n == 3);
  CHECK(p.ask(fix("1", "5,1", "6,2")) == nullptr && p.is(4, 7));  // round 1 was 5 to 6
  CHECK(p.g.round_n == 4 && keep_undo_next(p.g, p.u) == KeepDid::FIX);
  CHECK(p.ask(act("undo")) == nullptr && p.is(6, 6));
  for (const char *no : {"13,4", "5,0", "8,1", "5,2", "-1,0", "5", "5,1,", "5, 1x", "", "a,b"})
    CHECK(p.ask(fix("1", no, "0,0")) != nullptr && p.is(6, 6));
  CHECK(p.ask(fix("4", "1,0", "0,0")) != nullptr);  // the one being played
  CHECK(p.ask(fix("0", "1,0", "0,0")) != nullptr && p.ask(act("fix")) != nullptr);
  // It can win the game, and take a win back
  p.one(12), p.press(KEEP_NIGHT);
  CHECK(p.is(18, 6));
  CHECK(p.ask(fix("2", "0,0", "0,0")) == nullptr && p.is(18, 0));
  CHECK(p.ask(fix("2", "3,1", "0,0")) == nullptr && p.is(21, 0) && p.g.over && p.g.wins[0] == 1);
  CHECK(p.ask(fix("2", "0,0", "6,2")) == nullptr && p.is(18, 6) && !p.g.over && p.g.wins[0] == 0);
  // A game longer than the rounds kept: the first ones go, the rest keep their numbers
  Panel l("cornhole");
  KeepArgs a = act("start");
  a.game = "cornhole";
  a.to = "0";
  l.ask(a);
  for (int i = 0; i < 60; i++)
    (i % 2 ? l.one() : l.two()), l.press(KEEP_NIGHT);
  CHECK(l.is(30, 30) && l.g.round_n == 61 && l.g.hist_n == kKeepHistMax && keep_valid(l.g));
  CHECK(l.ask(fix("12", "1,0", "0,0")) != nullptr);
  CHECK(l.ask(fix("13", "1,0", "0,0")) == nullptr && l.is(31, 29));  // round 13 was the right side's
}

// NIGHT pressed too soon: Undo, or the remote's take back, opens the round
// again with the points it had, the winning one too.
static void test_round_back() {
  Panel p("cornhole");
  p.one(4);
  p.two(1);
  p.press(KEEP_NIGHT);
  p.two(5);
  p.four(5);
  p.four();
  CHECK(p.is(0, 0) && p.g.round[0] == 4 && p.g.round[1] == 1 && p.g.round_n == 1);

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
  CHECK(s.ask(act("swap")) == nullptr && s.is(0, 5));
  s.three();
  CHECK(s.is(0, 0) && s.g.round[0] == 1 && s.g.round[1] == 6 && s.g.hole[1] == 2);

  // A round nobody scored in comes back empty, and a new game has none of the last one's
  Panel e("cornhole");
  e.press(KEEP_NIGHT);
  CHECK(e.g.round_n == 2);
  e.three();
  CHECK(e.g.round_n == 1 && e.g.hist_n == 0);
  e.one();
  e.press(KEEP_NIGHT);
  CHECK(e.ask(act("new")) == nullptr && e.g.hist_n == 0 && e.g.round_n == 1);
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
// sense, always reads as JSON, and undoing a tap gives the game before it.
static void test_long_afternoons() {
  static const char *const kActs[] = {"add", "add", "bag", "bag", "round", "fix", "undo", "clock", "reset", "new", "swap", "serve"};
  uint32_t seed = 12345;
  auto roll = [&seed](uint32_t n) {
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 16) % n;
  };
  int wins = 0, undone = 0;
  for (const KeepRules &rules : kKeepGames) {
    Panel p(rules.key);
    for (int i = 0; i < 20000; i++) {
      const bool was_over = p.g.over;
      const KeepGame before = p.g;
      const bool full = p.u.n == kKeepUndoMax;
      const int had = p.u.n;
      bool undo = false;
      if (roll(3) == 0) {
        p.press(roll(12) == 0 ? (int) KEEP_NIGHT : 16 + (int) roll(4));
      } else {
        KeepArgs a = act(kActs[roll(sizeof(kActs) / sizeof(kActs[0]))]);
        char n[4];
        char at[4], l[8], rr[8];
        undo = !strcmp(a.act, "undo");
        snprintf(n, sizeof(n), "%d", !strcmp(a.act, "bag") ? (roll(4) ? 1 : -1) : (int) roll(12) - 2);
        a.side = roll(2) ? "1" : "0";
        a.n = n;
        a.hole = roll(2) ? "1" : "0";
        if (!strcmp(a.act, "fix")) {
          snprintf(at, sizeof(at), "%u", (unsigned) (p.g.round_n > 1 ? 1 + roll(p.g.round_n - 1) : 1));
          const unsigned hl = roll(3), hr = roll(3);
          snprintf(l, sizeof(l), "%u,%u", hl * 3 + (unsigned) roll(2), hl);
          snprintf(rr, sizeof(rr), "%u,%u", hr * 3 + (unsigned) roll(2), hr);
          a.at = at, a.l = l, a.r = rr;
        }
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
        CHECK(!deserializeJson(doc, p.json()) && doc["undo"].is<const char *>() && doc["hist"].size() == p.g.hist_n);
      }
      if (rules.bags != 0 && p.g.hist_n + 1 == p.g.round_n) {
        // Every round is here, so the score is what they add up to
        int sum[2]{};
        for (int k = 0; k < p.g.hist_n; k++) {
          const KeepRound x = keep_unpack(p.g.hist[k]);
          const int net = x.points[0] - x.points[1];
          sum[net > 0 ? 0 : 1] += net > 0 ? net : -net;
        }
        if (!p.is(sum[0], sum[1])) {
          CHECK(!"the rounds add up to the score");
          return;
        }
      }
      if (!undo && (full ? !keep_same_score(before, p.g) : p.u.n > had)) {
        Panel q = p;
        undone++;
        if (q.ask(act("undo")) != nullptr || !keep_same_score(before, q.g) || q.g.wins[0] != before.wins[0] ||
            q.g.wins[1] != before.wins[1] || keep_server(q.g) != keep_server(before) || strcmp(q.g.name[0], before.name[0])) {
          CHECK(!"undo gives the game before the tap");
          return;
        }
      }
    }
  }
  CHECK(wins > 100 && undone > 10000);  // it was played, not idle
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

// OFF twice with the clock running: the game is over and so is its clock.
static void test_remote_end() {
  Panel p("timed");
  p.press(KEEP_NIGHT);
  CHECK(p.r.running);
  p.wait(60000);
  p.press(KEEP_OFF);
  p.wait(1000);
  p.press(KEEP_OFF);
  CHECK(!p.g.on && !p.r.running && p.g.clock_s == 539);  // 10 minutes less 61 seconds
  p.wait(60000);
  JsonDocument doc;
  CHECK(!deserializeJson(doc, p.json()));
  CHECK(doc["on"] == false && doc["running"] == false && doc["clock"] == 539);
}

// What holds the restart of a Wi-Fi outage: a change in the last ten minutes,
// or the clock of a half nobody scores in.
static void test_in_play() {
  const uint32_t ten = 10u * 60u * 1000u;
  CHECK(keep_in_play(true, false, ten - 1) && !keep_in_play(true, false, ten));
  CHECK(keep_in_play(true, true, 2 * ten));
  CHECK(!keep_in_play(false, true, 0));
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
  CHECK(p.g.on && p.is(0, 0) && p.g.to == 21 && p.g.by == 2 && p.g.clock == 0 && !strcmp(p.g.name[0], "Sam"));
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
  // idle=1 starts a panel with no game on, and leaves one that has a game alone
  Panel i;
  KeepArgs first = act("start");
  first.game = "pingpong";
  first.idle = "1";
  first.name[0] = "Sam";
  CHECK(i.ask(first) == nullptr && i.g.on);
  i.one(3);
  const KeepGame going = i.g;
  first.name[0] = "Alex";
  CHECK(i.ask(first) != nullptr && memcmp(&i.g, &going, sizeof(going)) == 0);
  first.idle = "0";
  CHECK(i.ask(first) == nullptr && i.is(0, 0) && !strcmp(i.g.name[0], "Alex"));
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
  CHECK(p.g.on && p.g.to == 15 && p.g.rgb[1] == 0x20C060 && !strcmp(p.g.name[1], "Uncle Ray"));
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
  CHECK(s.is(1, 3) && !strcmp(s.g.name[0], "Alex") && s.g.rgb[0] == kKeepRgb[1] && keep_server(s.g) == 1 - serving);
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
  CHECK(!strcmp(name, "the bag bo"));
  keep_name(name, "Jos\xC3\xA9");
  CHECK(!strcmp(name, "Jos"));  // letters the panel's fonts don't have are left out
  keep_name(name, "\xF0\x9F\x8C\xBD");
  CHECK(!strcmp(name, "Jos"));  // nothing left: the one it had
  keep_name(name, "   ");
  CHECK(!strcmp(name, "Jos"));
  keep_name(name, nullptr);
  CHECK(!strcmp(name, "Jos"));
  keep_name(name, "Team A   x");
  CHECK(!strcmp(name, "Team A   x"));
  char caps[kKeepNameMax + 1];
  keep_caps(caps, sizeof(caps), "Uncle Ray!");
  CHECK(!strcmp(caps, "UNCLE RAY!"));  // as the panel draws it
  // A game of their own has a name to give, and - takes it away
  Panel p("score");
  KeepArgs a = act("names");
  a.title = "  Backyard darts ";
  CHECK(p.ask(a) == nullptr && !strcmp(p.g.called(), "Backyard dar"));
  char mid[16];
  keep_middle(mid, sizeof(mid), p.g, p.r, p.now, true);
  CHECK(!strcmp(mid, "BACKYARD DAR"));
  p.g.wins[0] = 1;
  keep_middle(mid, sizeof(mid), p.g, p.r, p.now, false);
  CHECK(mid[0] == '\0');  // no room beside the squares on a 64 wide screen
  a.title = "-";
  CHECK(p.ask(a) == nullptr && p.g.called()[0] == '\0');
  Panel other("cornhole");
  other.ask(a);
  memcpy(other.g.title, "Darts", 6);
  CHECK(other.g.called()[0] == '\0');  // cornhole is cornhole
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
  memset(p.g.title, '"', kKeepTitleMax);
  p.g.game = (uint8_t) keep_game_index("cornhole");  // the longest answer: every round kept, at its most
  p.g.to = p.g.minutes = p.g.round_n = 99;
  p.g.round[0] = p.g.round[1] = 12;
  p.g.hist_n = kKeepHistMax;
  for (uint16_t &x : p.g.hist)
    x = keep_pack({{12, 12}, {4, 4}});
  const std::string text = p.json();
  p.g.hist_n--;
  printf("the longest answer is %u bytes\n", (unsigned) text.size());
  CHECK(text.size() < kKeepJsonMax - 1);
  JsonDocument doc;
  CHECK(!deserializeJson(doc, text));
  CHECK(doc["on"] == true && doc["game"] == "cornhole" && doc["to"] == 99 && doc["by"] == 2 && doc["clock"] == 5999);
  CHECK(doc["sides"][0]["name"] == "\"\"\"\"\"\"\"\"\"\"" && doc["sides"][1]["name"] == "\\\\\\\\\\\\\\\\\\\\");
  CHECK(doc["hist"].size() == kKeepHistMax && doc["hist"][47][0] == 12 && doc["hist"][47][3] == 4 && doc["first"] == 51);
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
      const bool wait = post.compare(0, 5, "wait=") == 0;
      if (wait)
        p.wait((uint32_t) atoi(post.c_str() + 5) * 1000);
      std::string v[kKeepArgCount];
      const char *a[kKeepArgCount]{};
      for (size_t at = 0; at < post.size();) {
        const size_t end = std::min(post.find('&', at), post.size()), eq = post.find('=', at);
        for (size_t i = 0; i < kKeepArgCount; i++)
          if (post.compare(at, eq - at, kKeepArgNames[i]) == 0) {
            for (size_t k = eq + 1; k < end; k++) {
              const bool hash = post.compare(k, 3, "%23") == 0;
              v[i] += hash ? '#' : post[k] == '+' ? ' ' : post[k];
              k += hash ? 2 : 0;
            }
            a[i] = v[i].c_str();
          }
        at = end + 1;
      }
      const char *why = wait ? nullptr : p.ask(keep_args(a));
      JsonDocument doc;
      CHECK(!deserializeJson(doc, p.json()));
      JsonObjectConst want = step[1];
      bool ok = (why != nullptr) == (want["refused"] | false);
      for (JsonPairConst w : want) {
        const std::string key = w.key().c_str();
        if (key == "refused")
          continue;
        if (w.value().is<JsonArrayConst>() && key != "hist") {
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
  CHECK(steps == 166);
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
  CHECK(bad([](KeepGame &g) { g.hist_n = 49; }));
  CHECK(bad([](KeepGame &g) { g.round[0] = 13; }));
  CHECK(bad([](KeepGame &g) { g.round[0] = 5, g.hole[0] = 2; }));
  CHECK(bad([](KeepGame &g) { g.title[kKeepTitleMax] = 'X'; }));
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

// What a win puts up by the Celebrations setting: nothing on Off, the flash
// on Subtle for two and a half seconds, the confetti on Full for eight.
static void test_win_show() {
  Panel p("hoops");
  p.one(21);
  CHECK(p.g.over && p.g.winner == 0);
  CHECK(keep_win_show(keep_win_plan(p.g, CelebLevel::OFF)) == KeepWinShow::NONE);
  CHECK(keep_win_show(keep_win_plan(p.g, CelebLevel::SUBTLE)) == KeepWinShow::FLASH);
  CHECK(keep_win_show(keep_win_plan(p.g, CelebLevel::FULL)) == KeepWinShow::CONFETTI);
  CHECK(keep_win_plan(p.g, CelebLevel::FULL).duration_ms == 8000);
  CHECK(keep_flash_up(0) && keep_flash_up(2499));
  CHECK(!keep_flash_up(2500) && !keep_flash_up(60000));
}

// The win on the screen, pass by pass as the loop makes them: what starts,
// what is up and when it ends. The colors are the hand-worked ones of
// test_flash_picture: red stays FF0000, navy 002A5C is lifted to 0066E0.
static void test_win_on_screen() {
  for (uint32_t start : {0u, 10000u, 0xFFFFFF00u}) {  // the last runs over the clock's wrap
    Panel p("hoops");
    p.g.rgb[0] = 0xFF0000;
    p.g.rgb[1] = 0x002A5C;
    KeepWinFlash fl;
    // A game on: nothing to show.
    CHECK(keep_win_step(fl, p.g, 0, CelebLevel::SUBTLE, start) == KeepWinDo::END);
    CHECK(!keep_flash_now(fl, start));
    p.one(21);
    CHECK(p.g.over && p.g.winner == 0);
    // The pass that sees the win starts the flash in the winner's color.
    CHECK(keep_win_step(fl, p.g, 0, CelebLevel::SUBTLE, start) == KeepWinDo::FLASH);
    CHECK(fl.rgb == 0xFF0000);
    CHECK(keep_flash_now(fl, start));
    // Later passes change nothing, and it is up for 2,500 ms.
    CHECK(keep_win_step(fl, p.g, 1, CelebLevel::SUBTLE, start + 33) == KeepWinDo::SAME);
    CHECK(keep_flash_now(fl, start + 33));
    CHECK(keep_flash_now(fl, start + 2499));
    CHECK(!keep_flash_now(fl, start + 2500));
    // Over for good: not back when the clock comes round.
    CHECK(keep_win_step(fl, p.g, 1, CelebLevel::SUBTLE, start + 2600) == KeepWinDo::SAME);
    CHECK(!keep_flash_now(fl, start + 2600) && !keep_flash_now(fl, start));
    // Points at the buzzer hand the win to the other side: its flash, its color.
    p.g.winner = 1;
    CHECK(keep_win_step(fl, p.g, 1, CelebLevel::SUBTLE, start + 3000) == KeepWinDo::FLASH);
    CHECK(fl.rgb == 0x0066E0);
    CHECK(keep_flash_now(fl, start + 3100));
    // The winning point taken back in the middle of it: the flash goes.
    p.g.over = 0;
    CHECK(keep_win_step(fl, p.g, 2, CelebLevel::SUBTLE, start + 3200) == KeepWinDo::END);
    CHECK(!keep_flash_now(fl, start + 3200));
    // Off: a win shows nothing. Full: the confetti, and no flash.
    p.g.over = 1;
    CHECK(keep_win_step(fl, p.g, 0, CelebLevel::OFF, start + 4000) == KeepWinDo::END);
    CHECK(!keep_flash_now(fl, start + 4000));
    CHECK(keep_win_step(fl, p.g, 0, CelebLevel::FULL, start + 5000) == KeepWinDo::CONFETTI);
    CHECK(!keep_flash_now(fl, start + 5000));
    // A flash that is up ends when the setting is Full for the other side's win.
    p.g.winner = 0;
    CHECK(keep_win_step(fl, p.g, 2, CelebLevel::SUBTLE, start + 6000) == KeepWinDo::FLASH);
    p.g.winner = 1;
    CHECK(keep_win_step(fl, p.g, 1, CelebLevel::FULL, start + 6100) == KeepWinDo::CONFETTI);
    CHECK(!keep_flash_now(fl, start + 6100));
  }
}

// The flash's picture: the winner's color edge to edge with the win's words
// on it and nothing else. The colors are worked out by hand: red stays red
// (RGB565 F800) with white words, a dark navy 002A5C is lifted to 0066E0
// (033C) with white words, and yellow (FFE0) is too light for white, so black.
static void test_flash_picture() {
  struct {
    uint32_t rgb;
    uint16_t ground, ink;
  } const colors[] = {{0xFF0000, 0xF800, 0xFFFF}, {0x002A5C, 0x033C, 0xFFFF}, {0xFFFF00, 0xFFE0, 0x0000}};
  for (const auto &size : kSizes)
    for (const auto &c : colors)
      for (int winner = 0; winner < 2; winner++) {
        Panel p("hoops");
        memcpy(p.g.name[winner], "WWWWWWWWWW", 11);
        p.g.rgb[winner] = c.rgb;
        p.g.rgb[1 - winner] = 0x00FF00;
        if (winner == 0)
          p.one(21);
        else
          p.two(21);
        CHECK(p.g.over && p.g.winner == winner);
        const CelebPlan plan = keep_win_plan(p.g, CelebLevel::SUBTLE);
        Shot s(size[0], size[1]);
        keep_draw_flash(s.f, p.g, plan.color);
        CHECK(s.inside());
        int ground = 0, ink = 0, other = 0;
        for (int y = 0; y < size[1]; y++)
          for (int x = 0; x < size[0]; x++) {
            const uint16_t v = s.at(x, y);
            if (v == c.ground)
              ground++;
            else if (v == c.ink)
              ink++;
            else
              other++;
          }
        CHECK(other == 0);
        // Words are there, and the color is most of the screen.
        CHECK(ink > 100);
        CHECK(ground > size[0] * size[1] / 2);
        CHECK(s.at(0, 0) == c.ground && s.at(size[0] - 1, size[1] - 1) == c.ground);
        // Each line has its own words: the name with WINS! and the score on a
        // wide screen, the name, WINS! and the score on a 64 wide one. The
        // rows are the layout's, counted down from the middle 64.
        auto ink_in = [&](int y0, int y1) {
          for (int y = y0; y <= y1; y++)
            for (int x = 0; x < size[0]; x++)
              if (s.at(x, y) == c.ink)
                return true;
          return false;
        };
        const int top = (size[1] - 64) / 2;
        if (size[0] >= 128) {
          CHECK(ink_in(top + 8, top + 23));   // WWWWWWWWWW WINS!
          CHECK(!ink_in(top + 24, top + 27));
          CHECK(ink_in(top + 28, top + 59));  // 21-0, twice the size
        } else {
          CHECK(ink_in(top + 5, top + 16));   // the name
          CHECK(ink_in(top + 19, top + 30));  // WINS!
          CHECK(!ink_in(top + 31, top + 38));
          CHECK(ink_in(top + 39, top + 54));  // 21-0
        }
      }
  // The winner's points go first, whichever side won: the right side, 21 to 5,
  // reads 21-5. On 128x64 the score is 4 letters of 8x16 at twice the size, 64
  // wide, so it starts at column (128 + 2 - 64) / 2 = 33 on row 28.
  {
    Panel p("hoops");
    p.g.rgb[1] = 0xFF0000;
    p.one(5);
    p.two(21);
    CHECK(p.g.over && p.g.winner == 1 && p.is(5, 21));
    Shot s(128, 64), want(128, 64), wrong(128, 64);
    keep_draw_flash(s.f, p.g, keep_win_plan(p.g, CelebLevel::SUBTLE).color);
    want.f.clear(0xFF0000);
    keep_text(want.f, 33, 28, "21-5", kKeepF16, 0xFFFFFF, 2);
    wrong.f.clear(0xFF0000);
    keep_text(wrong.f, 33, 28, "5-21", kKeepF16, 0xFFFFFF, 2);
    bool same = true, reversed = true;
    for (int y = 28; y < 60; y++)
      for (int x = 0; x < 128; x++) {
        same = same && s.at(x, y) == want.at(x, y);
        reversed = reversed && s.at(x, y) == wrong.at(x, y);
      }
    CHECK(same);
    CHECK(!reversed);
  }
  // The confetti's words keep their white and gold with black round them.
  Panel p("hoops");
  p.one(21);
  Shot s(128, 64);
  s.f.clear(0xFF0000);
  keep_draw_win(s.f, p.g);
  int white = 0, gold = 0, black = 0;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 128; x++) {
      white += s.at(x, y) == 0xFFFF;
      gold += s.at(x, y) == 0xFD80;  // FFB000
      black += s.at(x, y) == 0x0000;
    }
  CHECK(white > 50 && gold > 50 && black > 50);
}

// A game started while the one before it is being saved: the loop still holds
// the ended one, and the panel lights for the new one on its next pass.
static void test_light_waits() {
  std::atomic<bool> asked{true};
  KeepGame g{};
  CHECK(!keep_light_due(asked, g));
  g.on = 1;
  CHECK(keep_light_due(asked, g));
  CHECK(!keep_light_due(asked, g));
}

// How a game found the panel, over a restart in the middle of it. The words are
// written out, so a change to their layout is a change here too.
static void test_found_over_restart() {
  // Dark for the night, off by hand in the night, off by hand in the day, and
  // off after the final.
  CHECK(keep_found_word({true, false, false}) == 0x4B464431);
  CHECK(keep_found_word({true, true, false}) == 0x4B464433);
  CHECK(keep_found_word({false, true, false}) == 0x4B464432);
  CHECK(keep_found_word({false, true, true}) == 0x4B464436);
  KeepFound f = keep_found(0x4B464431, true);
  CHECK(f.night && !f.lit && !f.asleep);
  f = keep_found(0x4B464433, true);
  CHECK(f.night && f.lit && !f.asleep);
  f = keep_found(0x4B464436, true);
  CHECK(!f.night && f.lit && f.asleep);

  // A panel that was on, or one somebody turned off and on during the game,
  // which leaves nothing found: it stays on after a restart.
  CHECK(keep_found_word({}) == 0);
  f = keep_found(0, true);
  CHECK(!f.night && !f.lit && !f.asleep);

  // The game didn't come back, or the memory is what a power cut left.
  f = keep_found(0x4B464433, false);
  CHECK(!f.night && !f.lit && !f.asleep);
  for (uint32_t word : {0xFFFFFFFFu, 0x00000007u, 0x4B46443Bu, 0xCB464433u, 0x4E534B31u}) {
    f = keep_found(word, true);
    CHECK(!f.night && !f.lit && !f.asleep);
  }
}

int main() {
  test_found_over_restart();
  test_cornhole();
  test_horseshoes();
  test_pingpong();
  test_other_games();
  test_clock();
  test_bags();
  test_undo();
  test_fix();
  test_round_back();
  test_two_phones();
  test_long_afternoons();
  test_off_and_leaving();
  test_remote_end();
  test_in_play();
  test_remote_start();
  test_light_waits();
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
  test_win_show();
  test_win_on_screen();
  test_flash_picture();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
