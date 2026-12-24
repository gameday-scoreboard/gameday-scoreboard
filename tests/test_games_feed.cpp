// Host tests for which games a two or four game screen has up, where, and
// when each is read (games_feed.h), over a made-up Sunday. Build with `make`
// in tests/.
#include <cstdio>
#include <memory>

#include "games_feed.h"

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

constexpr int64_t kNoon = 1798221600;  // Dec 26, 2026, noon Central

// A Sunday: games with a score, read when the feed asks for them.
struct Game {
  uint32_t event;
  TileState state;
  int away, home, interest;
  uint8_t fav;
  bool fails;
  int reads;
};

struct Sunday {
  std::unique_ptr<GamesFeed> feed{new GamesFeed()};
  std::array<Game, 7> g{{{101, TileState::LIVE, 7, 3, 60, kTileNotFav, false, 0},
                         {102, TileState::LIVE, 0, 0, 90, kTileNotFav, false, 0},
                         {103, TileState::LIVE, 14, 10, 50, 0, false, 0},
                         {104, TileState::LIVE, 21, 0, 10, kTileNotFav, false, 0},
                         {105, TileState::LIVE, 3, 3, 80, kTileNotFav, false, 0},
                         {106, TileState::PRE, 0, 0, 0, 1, false, 0},
                         {107, TileState::PRE, 0, 0, 0, kTileNotFav, false, 0}}};
  uint32_t now{1000000};
  uint32_t own{0};
  uint8_t spots{4};
  bool equal{false};

  Game &at(uint32_t event) { return this->g[event - 101]; }
  static Spot spot(const Game &x) {
    Spot s;
    s.event = x.event;
    s.state = x.state;
    s.side[0].score = (int16_t) x.away;
    s.side[1].score = (int16_t) x.home;
    return s;
  }
  // A quarter second: the list, one step and at most one read
  void tick() {
    this->now += 250;
    this->feed->clear();
    for (const Game &x : this->g) {
      GamesCand c;
      c.t.event = x.event;
      c.t.state = x.state;
      c.t.interest = x.interest;
      c.t.fav = x.fav;
      c.t.start = x.state == TileState::PRE ? kNoon + 3 * 3600 : kNoon;
      this->feed->add(c);
    }
    this->feed->step(this->spots, this->equal, this->now);
    if (GamesRead *r = this->feed->due(this->own, this->now, kNoon)) {
      Game &x = this->at(r->c.t.event);
      x.reads++;
      if (x.fails)
        this->feed->read_failed(x.event, this->now);
      else
        this->feed->read_ok(x.event, spot(x), this->now);
    }
  }
  void run(uint32_t seconds) {
    for (uint32_t i = 0; i < seconds * 4; i++)
      this->tick();
  }
};

using Place = std::array<uint32_t, kTilesMax>;

static void test_goes_up() {
  Sunday s;
  s.tick();
  CHECK(!s.feed->up);  // nothing read yet
  s.run(2);
  CHECK(s.feed->up && s.feed->n == 4);
  // The favorite's game, then the three most watchable; the blowout waits
  for (uint32_t e : {103u, 102u, 105u, 101u})
    CHECK(s.feed->shown(e));
  CHECK(!s.feed->shown(104));
}

static void test_one_game_is_the_boards() {
  Sunday s;
  for (uint32_t e : {101u, 102u, 104u, 105u})
    s.at(e).state = TileState::PRE;
  s.run(5);
  CHECK(!s.feed->up);
  s.at(102).state = TileState::LIVE;
  s.run(5);
  CHECK(s.feed->up);
  // The second one ends: its final stays up two minutes, then the board's back
  s.at(102).state = TileState::FINAL;
  s.run(60);
  CHECK(s.feed->up && s.feed->shown(102));
  s.run(75);
  CHECK(!s.feed->up);
  // Never with the setting at one
  Sunday one;
  one.spots = 1;
  one.run(5);
  CHECK(!one.feed->up);
}

// How often each is read: the big one every 10 s, the rest every 20, the
// board's own not at all, one still to come every few minutes.
static void test_reads() {
  Sunday s;
  s.own = 103;
  s.feed->read_ok(103, Sunday::spot(s.at(103)), s.now);
  s.tick();
  s.feed->read_ok(103, Sunday::spot(s.at(103)), s.now);  // the board's read
  s.run(5);
  CHECK(s.feed->up);
  const uint32_t big = s.feed->place[0];
  for (Game &x : s.g)
    x.reads = 0;
  s.run(100);
  CHECK(s.feed->place[0] == big);
  for (uint32_t e : {101u, 102u, 105u})
    CHECK(s.at(e).reads == (e == big ? 10 : 5));
  CHECK(s.at(103).reads == 0 && s.at(104).reads == 0);

  Sunday later;
  for (uint32_t e : {104u, 105u, 101u})
    later.at(e).state = TileState::FINAL;
  later.run(5);
  CHECK(later.feed->up && later.feed->shown(106));  // the favorite's next game
  later.at(106).reads = later.at(105).reads = 0;
  later.run(600);
  CHECK(later.at(106).reads == 2);
  CHECK(later.at(105).reads == 0);  // over: nothing left to read
}

// A game that can't be read doesn't hold the rest up, is tried less often,
// and goes up when it can be.
static void test_failed_read() {
  Sunday s;
  s.at(102).fails = true;
  s.run(3);
  CHECK(s.feed->up && s.feed->n == 3 && !s.feed->shown(102));
  s.at(102).reads = 0;
  s.run(300);
  CHECK(s.at(102).reads >= 3 && s.at(102).reads <= 5);
  s.at(102).fails = false;
  s.run(121);
  CHECK(s.feed->n == 4 && s.feed->shown(102));
}

static void test_touchdown_takes_the_big_place() {
  Sunday s;
  s.run(3);
  const uint32_t big = s.feed->place[0], other = s.feed->place[2];
  s.run(5);
  const Place before = s.feed->place;
  s.at(other).away += 6;
  int waited = 0;
  while (s.feed->find(other)->scored_ms == 0 && waited++ < 100)
    s.tick();
  CHECK(waited <= 80);  // the next read of it, within 20 s
  CHECK(strcmp(s.feed->find(other)->spot.word, "TOUCHDOWN") == 0 && s.feed->find(other)->spot.hit == 0);
  s.run(1);
  CHECK(s.feed->place == before);  // its row's show first
  s.run(2);
  CHECK(s.feed->place[0] == other && s.feed->place[2] == big);
  CHECK(s.feed->place[1] == before[1] && s.feed->place[3] == before[3]);

  // The sweep shows where each was
  s.feed->traded_ms = s.now;
  std::array<Spot, kTilesMax> spots;
  GamesIn in = s.feed->board(spots, s.now + 100);
  CHECK(in.traded_ms == 100 && in.was[0] == 2 && in.was[2] == 0 && in.was[1] == 1);
  CHECK(spots[0].event == other && spots[0].hit == 0 && spots[0].hit_ms < 10000);
  in = s.feed->board(spots, s.now + kGamesSweepMs);
  CHECK(in.traded_ms == UINT32_MAX);

  // The extra point changes the score, not the show
  const uint32_t scored = s.feed->find(other)->scored_ms;
  s.at(other).away += 1;
  s.feed->read_ok(other, Sunday::spot(s.at(other)), scored + 2000);
  CHECK(s.feed->find(other)->scored_ms == scored && strcmp(s.feed->find(other)->spot.word, "TOUCHDOWN") == 0);
  CHECK(s.feed->find(other)->spot.side[0].score == s.at(other).away);

  // Two games side by side at one size never trade
  Sunday two;
  two.spots = 2;
  two.equal = true;
  two.run(3);
  const Place at = two.feed->place;
  two.at(at[1]).home += 7;
  two.run(30);
  CHECK(two.feed->find(at[1])->scored_ms != 0 && two.feed->place == at);
}

// The try after a touchdown comes in a later read, as points of its own: good
// for two is a 2-POINT, as on the one-game board, and a kick has no show.
static void test_try_after_a_touchdown() {
  for (int points : {1, 2}) {
    Sunday s;
    s.at(102).away = 0;
    s.run(3);
    const GamesRead *r = s.feed->find(102);
    CHECK(r != nullptr && r->spot.sport == Sport::FOOTBALL);
    s.at(102).away = 6;
    s.run(25);  // each game is read at least every 20 s
    CHECK(r->spot.side[0].score == 6 && strcmp(r->spot.word, "TOUCHDOWN") == 0);
    const uint32_t touchdown = r->scored_ms;
    CHECK(touchdown != 0);
    s.at(102).away += points;
    s.run(25);
    CHECK(r->spot.side[0].score == 6 + points && r->spot.hit == 0);
    CHECK(r->scored_ms != touchdown);
    CHECK(strcmp(r->spot.word, points == 2 ? "2-POINT" : "") == 0);
  }
}

// A score from while the page was down is old news.
static void test_old_score() {
  Sunday s;
  s.run(3);
  s.now += 10 * 60 * 1000;
  s.at(102).home += 7;
  s.run(3);
  CHECK(s.feed->find(102)->spot.side[1].score == 7 && s.feed->find(102)->scored_ms == 0);
}

// A game that ends leaves after its final has been up, the next one takes
// its place, and the others don't move.
static void test_replaced() {
  Sunday s;
  s.equal = true;  // no trades, to see who else moves
  s.run(3);
  const Place before = s.feed->place;
  const uint32_t gone = before[1];
  s.at(gone).state = TileState::FINAL;
  s.at(104).fails = true;  // the next in line can't be read yet
  s.run(40);
  CHECK(s.feed->shown(gone) && s.feed->find(gone)->spot.state == TileState::FINAL);
  s.run(60);
  CHECK(s.feed->n == 4 && s.feed->shown(gone) && !s.feed->shown(104));
  s.at(104).fails = false;
  s.run(121);
  CHECK(!s.feed->shown(gone) && s.feed->shown(104));
  size_t moved = 0;
  for (size_t p = 0; p < 4; p++)
    moved += s.feed->place[p] != before[p] && before[p] != gone && s.feed->place[p] != 104 ? 1 : 0;
  CHECK(moved == 0);
}

// Every quarter hour of an afternoon with scores, endings and starts at odd
// times: a game is up once, never two at one place, and never one not read.
static void test_afternoon() {
  Sunday s;
  uint32_t dice = 12345;
  auto roll = [&](uint32_t n) {
    dice = dice * 1103515245u + 12345u;
    return (dice >> 16) % n;
  };
  bool once = true, read = true, full = true;
  for (int i = 0; i < 3600; i++) {
    Game &x = s.g[roll(7)];
    switch (roll(60)) {
      case 0:
        x.state = x.state == TileState::PRE ? TileState::LIVE : TileState::FINAL;
        break;
      case 1:
        (roll(2) ? x.away : x.home) += x.state == TileState::LIVE ? 7 : 0;
        break;
      case 2:
        x.fails = !x.fails;
        break;
      case 3:
        x.interest = (int) roll(200);
        break;
      default:
        break;
    }
    s.spots = i < 1800 ? 4 : 2;
    s.run(1);
    for (size_t p = 0; p < kTilesMax; p++) {
      const uint32_t e = s.feed->place[p];
      full = full && (e != 0) == (p < s.feed->n);
      const GamesRead *r = s.feed->find(e);
      read = read && (e == 0 || (r != nullptr && r->ok));
      for (size_t q = 0; q < p; q++)
        once = once && (e == 0 || e != s.feed->place[q]);
    }
    if (i > 1800)
      full = full && s.feed->n <= 2;
  }
  CHECK(once);
  CHECK(read);
  CHECK(full);
}

static void test_list() {
  GamesFeed &f = *std::unique_ptr<GamesFeed>(new GamesFeed()).release();
  GamesCand c;
  f.add(c);
  CHECK(f.cands == 0);  // no event
  c.t.event = 5;
  c.t.state = TileState::LIVE;
  f.add(c);
  c.t.state = TileState::PRE;  // an older list of the same game
  c.t.fav = 2;
  f.add(c);
  CHECK(f.cands == 1 && f.cand[0].t.state == TileState::LIVE && f.cand[0].t.fav == 2);
  for (uint32_t e = 10; e < 100; e++) {
    c.t.event = e;
    f.add(c);
  }
  CHECK(f.cands == kGamesCandMax);
  CHECK(games_at_once(2) == 2 && games_at_once(4) == 4 && games_at_once(3) == 1 && games_at_once(-1) == 1);
  delete &f;
}

// One old read from ESPN's cache, as in PHI at BUF on October 21, 2026: 1-0,
// 0-0, 1-0 is one goal. The shows started, counted from the reads.
static int shows(std::initializer_list<std::array<int, 2>> reads, Sport sport, uint32_t every = 20000, int gap_before = -1) {
  GamesFeed feed;
  GamesCand c;
  c.t.event = 7;
  c.t.state = TileState::LIVE;
  GamesCand other = c;
  other.t.event = 8;
  feed.add(c);
  feed.add(other);
  uint32_t now = 1000000, last = 0;
  feed.step(2, false, now);
  int n = 0;
  int at = 0;
  for (const auto &r : reads) {
    if (at++ == gap_before)
      now += 120000;
    Spot s;
    s.event = 7;
    s.sport = sport;
    s.state = TileState::LIVE;
    s.side[0].score = (int16_t) r[0], s.side[1].score = (int16_t) r[1];
    feed.read_ok(7, s, now);
    const GamesRead *g = feed.find(7);
    CHECK(g != nullptr && g->spot.side[0].score == r[0] && g->spot.side[1].score == r[1]);
    if (g != nullptr && g->scored_ms != last)
      last = g->scored_ms, n++;
    now += every;
  }
  return n;
}

static void test_old_read() {
  CHECK(shows({{0, 0}, {0, 0}, {1, 0}, {1, 0}}, Sport::HOCKEY) == 1);
  CHECK(shows({{0, 0}, {0, 0}, {1, 0}, {0, 0}, {1, 0}, {1, 0}}, Sport::HOCKEY) == 1);
  CHECK(shows({{0, 0}, {0, 0}, {0, 1}, {0, 0}, {0, 0}, {0, 1}}, Sport::HOCKEY) == 1);
  CHECK(shows({{0, 7}, {7, 7}, {0, 7}, {7, 7}}, Sport::FOOTBALL) == 1);
  // The old read is the first one after two minutes of failed ones.
  CHECK(shows({{0, 0}, {1, 0}, {0, 0}, {1, 0}}, Sport::HOCKEY, 20000, 2) == 1);
  // The other side scored for real in the read that brings it back.
  CHECK(shows({{0, 0}, {1, 0}, {0, 0}, {1, 1}}, Sport::HOCKEY) == 2);
  // The old read, then more than there was: the field goal is new.
  CHECK(shows({{0, 0}, {7, 0}, {0, 0}, {10, 0}}, Sport::FOOTBALL) == 2);
  // Taken off for good: a touchdown on review and the field goal after it, and
  // a goal waved off, then scored minutes later.
  CHECK(shows({{0, 0}, {6, 0}, {0, 0}, {3, 0}}, Sport::FOOTBALL) == 2);
  CHECK(shows({{0, 0}, {1, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {1, 0}}, Sport::HOCKEY) == 2);
}

int main() {
  test_old_read();
  test_goes_up();
  test_one_game_is_the_boards();
  test_reads();
  test_failed_read();
  test_touchdown_takes_the_big_place();
  test_try_after_a_touchdown();
  test_old_score();
  test_replaced();
  test_afternoon();
  test_list();
  printf("games feed: %d checks, %d failures (%u B in PSRAM)\n", checks, failures, (unsigned) sizeof(GamesFeed));
  return failures ? 1 : 0;
}
