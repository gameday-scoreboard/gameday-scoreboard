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
  for (int i = 0; i < 10; i++) {
    s.run(10);
    s.feed->read_ok(103, Sunday::spot(s.at(103)), s.now);  // the board reads its own
  }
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

static void test_new_set() {
  // Volleyball: the point that ends a set 25 to 17 blinks gold, and five
  // seconds later the next set's 0 doesn't, nor a final's sets.
  for (TileState then : {TileState::LIVE, TileState::FINAL}) {
    Sunday s;
    s.run(2);
    Spot v = Sunday::spot(s.at(102));
    v.sport = Sport::VOLLEYBALL;
    std::array<Spot, kTilesMax> spots{};
    auto read = [&](int away, int home, TileState state) {
      s.now += 5000;
      v.state = state;
      v.side[0].score = (int16_t) away;
      v.side[1].score = (int16_t) home;
      s.feed->read_ok(102, v, s.now);
      s.feed->board(spots, s.now + 1000);
      for (const Spot &g : spots)
        if (g.event == 102)
          return g;
      return Spot{};
    };
    read(17, 24, TileState::LIVE);
    Spot g = read(17, 25, TileState::LIVE);
    CHECK(g.hit == 1 && g.hit_ms == 1000 && g.word[0] == '\0');
    g = then == TileState::LIVE ? read(0, 0, then) : read(1, 3, then);
    CHECK(g.event == 102 && g.hit_ms >= kGamesBlinkMs);
    CHECK(!s.feed->moving(s.now + 1000));
    if (then == TileState::LIVE) {
      g = read(1, 0, then);
      CHECK(g.hit == 0 && g.hit_ms == 1000);
    }
  }
}

// The visitors lose a set 1 to 25 and score first in the next: their 1 is a
// point, not the last set's 1 come back. Within a set an old copy still isn't.
static void test_first_point_of_a_set() {
  Sunday s;
  s.run(2);
  Spot v = Sunday::spot(s.at(102));
  v.sport = Sport::VOLLEYBALL;
  std::array<Spot, kTilesMax> spots{};
  auto read = [&](int set, int away, int home) {
    s.now += 5000;
    v.set = (uint8_t) set;
    v.side[0].score = (int16_t) away;
    v.side[1].score = (int16_t) home;
    s.feed->read_ok(102, v, s.now);
    s.feed->board(spots, s.now + 1000);
    for (const Spot &g : spots)
      if (g.event == 102)
        return g;
    return Spot{};
  };
  read(1, 1, 24);
  Spot g = read(1, 1, 25);
  CHECK(g.hit == 1 && g.hit_ms == 1000);
  g = read(2, 0, 0);
  CHECK(g.event == 102 && g.hit_ms >= kGamesBlinkMs);
  g = read(2, 1, 0);
  CHECK(g.hit == 0 && g.hit_ms == 1000);
  read(2, 0, 0);
  g = read(2, 1, 0);
  CHECK(g.hit == 0 && g.hit_ms > 1000);
  // ESPN's old copy of the first set, and back: no point either time
  g = read(1, 1, 25);
  CHECK(g.hit_ms >= kGamesBlinkMs);
  g = read(2, 1, 0);
  CHECK(g.hit_ms >= kGamesBlinkMs);
}

// A set won 25-0 and the next one's first point between two reads: the point
// blinks though no read had 0-0. ESPN's old copy of the first set, and the
// second one again after it, still don't.
static void test_first_point_unseen_start() {
  for (int side : {0, 1}) {
    Sunday s;
    s.run(2);
    Spot v = Sunday::spot(s.at(102));
    v.sport = Sport::VOLLEYBALL;
    std::array<Spot, kTilesMax> spots{};
    auto read = [&](int set, int winner, int other) {
      s.now += 5000;
      v.set = (uint8_t) set;
      v.side[side].score = (int16_t) winner;
      v.side[1 - side].score = (int16_t) other;
      s.feed->read_ok(102, v, s.now);
      s.feed->board(spots, s.now + 1000);
      for (const Spot &g : spots)
        if (g.event == 102)
          return g;
      return Spot{};
    };
    read(1, 24, 0);
    Spot g = read(1, 25, 0);
    CHECK(g.hit == side && g.hit_ms == 1000);
    g = read(2, 1, 0);
    CHECK(g.hit == side && g.hit_ms == 1000 && g.word[0] == '\0');
    // Five seconds on, inside the point's blink: the old copy's 25 isn't gold
    g = read(1, 25, 0);
    CHECK(g.event == 102 && g.hit_ms >= kGamesBlinkMs);
    g = read(2, 1, 0);
    CHECK(g.event == 102 && g.hit_ms >= kGamesBlinkMs);
    g = read(2, 1, 1);
    CHECK(g.hit == 1 - side && g.hit_ms == 1000);
    // No point yet in the third set: the last one's doesn't blink there
    g = read(3, 0, 0);
    CHECK(g.event == 102 && g.hit_ms >= kGamesBlinkMs);
  }
}

// A league comes off the favorites while the games to take its places can't
// be read: its game leaves at once, and the ones still followed stay.
static void test_unfollowed() {
  Sunday s;
  s.run(3);
  CHECK(s.feed->n == 4 && s.feed->shown(105));
  s.at(104).fails = true;
  s.at(105).event = 104;  // off the list
  s.at(105).state = TileState::PRE;
  auto followed = [](const GamesCand &c) { return c.t.event != 105; };
  s.tick();
  CHECK(s.feed->shown(105));  // as before: it waits for the next one's read
  s.feed->drop_unfollowed(s.now, followed);
  CHECK(!s.feed->shown(105) && s.feed->n == 3 && s.feed->place[3] == 0);
  s.run(3);
  CHECK(s.feed->up && s.feed->n == 3 && !s.feed->shown(105));
  for (uint32_t e : {101u, 102u, 103u})
    CHECK(s.feed->shown(e));
  // One that is listed stays, whatever is followed
  s.feed->drop_unfollowed(s.now, [](const GamesCand &) { return false; });
  CHECK(s.feed->n == 3);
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

// ESPN stops answering: a score from hours ago never stays up as a live one.
// The games leave for the board, whose ticker says how old its score is,
// about three minutes after the last good reads, and come back by themselves.
static void test_outage() {
  for (uint8_t spots : {(uint8_t) 2, (uint8_t) 4}) {
    for (bool equal : {false, true}) {
      Sunday s;
      s.spots = spots;
      s.equal = equal;
      s.run(60);
      CHECK(s.feed->up && s.feed->n == spots);
      for (Game &x : s.g)
        x.fails = true;
      bool kept = true;
      for (int i = 0; i < 150; i++) {
        s.run(1);
        kept = kept && s.feed->up && s.feed->n == spots;
      }
      CHECK(kept);  // a couple of minutes without a read isn't an old score
      s.run(60);
      CHECK(!s.feed->up && s.feed->n == 0);
      bool down = true;
      for (int i = 0; i < 3 * 3600; i++) {
        s.run(1);
        down = down && !s.feed->up;
      }
      CHECK(down);
      // Reads work again. The scores since then are old news
      for (Game &x : s.g) {
        x.fails = false;
        x.home += x.state == TileState::LIVE ? 7 : 0;
      }
      s.run(130);
      CHECK(s.feed->up && s.feed->n == spots);
      for (size_t p = 0; p < s.feed->n; p++) {
        const GamesRead *r = s.feed->find(s.feed->place[p]);
        CHECK(r->spot.side[1].score == s.at(r->c.t.event).home && r->scored_ms == 0);
      }
    }
  }
}

// Reads that fail now and then, up to three in a row, never take a game off.
static void test_no_flicker() {
  Sunday s;
  s.run(5);
  bool steady = true;
  for (int i = 0; i < 1800; i++) {
    for (Game &x : s.g)
      x.fails = x.reads % 4 != 0;
    s.run(1);
    steady = steady && s.feed->up && s.feed->n == 4;
  }
  CHECK(steady);
}

// One game that can't be read leaves alone, and the fifth live game has its
// place until it can be. With two up and no other live, the one left is the
// board's, and next games to come don't hold the page up for it.
static void test_one_stops_answering() {
  Sunday s;
  s.equal = true;
  s.run(5);
  const Place before = s.feed->place;
  s.at(102).fails = true;
  s.run(200);
  CHECK(s.feed->up && s.feed->n == 4 && !s.feed->shown(102) && s.feed->shown(104));
  for (size_t p = 0; p < 4; p++)
    CHECK(s.feed->place[p] == (before[p] == 102 ? 104 : before[p]));
  s.at(102).fails = false;
  s.run(130);
  CHECK(s.feed->n == 4 && s.feed->shown(102) && !s.feed->shown(104));
  CHECK(s.feed->place == before);

  Sunday two;
  for (uint32_t e : {101u, 104u, 105u})
    two.at(e).state = TileState::PRE;
  two.run(5);
  CHECK(two.feed->up && two.feed->n == 4);  // two on, two to come
  two.at(102).fails = true;
  two.run(200);
  CHECK(!two.feed->up);
}

// Two games up, 103 and 102, with 105, 101 and 104 live behind them, in that
// order. 102 can't be read: after three minutes 105 has its place, the page
// never comes down, and 102 has the place back with its first read that works.
static void test_stands_in() {
  for (bool equal : {false, true}) {
    Sunday s;
    s.spots = 2;
    s.equal = equal;
    s.run(5);
    CHECK(s.feed->up && s.feed->n == 2 && s.feed->shown(103) && s.feed->shown(102));
    const Place before = s.feed->place;
    for (Game &x : s.g)
      x.reads = 0;
    s.at(102).fails = true;
    // Its last read was at most 20 s before: up for 2:35 more at least, and
    // nothing else is read in the first minute
    bool stayed = true;
    for (int i = 0; i < 60; i++) {
      s.run(1);
      stayed = stayed && s.feed->up && s.feed->n == 2 && s.feed->shown(102);
    }
    CHECK(stayed && s.at(105).reads == 0);
    for (int i = 60; i < 155; i++) {
      s.run(1);
      stayed = stayed && s.feed->up && s.feed->n == 2 && s.feed->shown(102);
    }
    CHECK(stayed);
    CHECK(s.at(105).reads > 0);  // read ahead, so it is ready
    CHECK(s.at(101).reads == 0 && s.at(104).reads == 0);
    for (int i = 155; i < 185; i++) {
      s.run(1);
      stayed = stayed && s.feed->up && s.feed->n == 2 && s.feed->shown(103);
    }
    CHECK(stayed);
    CHECK(s.feed->shown(105) && !s.feed->shown(102));
    if (equal) {  // no trades: 103 didn't move
      for (size_t p = 0; p < 2; p++)
        CHECK(s.feed->place[p] == (before[p] == 102 ? 105 : before[p]));
    }
    // It stays 105 while a better game to watch comes along
    s.at(101).interest = 95;
    for (int i = 0; i < 600; i++) {
      s.run(1);
      stayed = stayed && s.feed->up && s.feed->n == 2 && s.feed->shown(103) && s.feed->shown(105);
    }
    CHECK(stayed);
    s.at(101).interest = 60;
    // 102 is tried every two minutes by now
    s.at(102).fails = false;
    for (int i = 0; i < 125; i++) {
      s.run(1);
      stayed = stayed && s.feed->up && s.feed->n == 2 && s.feed->shown(103);
    }
    CHECK(stayed);
    CHECK(s.feed->shown(102) && !s.feed->shown(105));
    if (equal)
      CHECK(s.feed->place == before);
    s.at(105).reads = 0;
    s.run(60);
    CHECK(s.at(105).reads == 0);  // and 105 is left alone again
  }

  // No third live game: the normal board comes back, as before
  Sunday none;
  none.spots = 2;
  for (uint32_t e : {101u, 104u, 105u})
    none.at(e).state = TileState::PRE;
  none.run(5);
  CHECK(none.feed->up && none.feed->n == 2);
  none.at(102).fails = true;
  none.run(200);
  CHECK(!none.feed->up);

  // The third can't be read either: the page comes down at three minutes, and
  // is back with the fourth, 101, once 105 has failed four times
  Sunday both;
  both.spots = 2;
  both.run(5);
  both.at(102).fails = both.at(105).fails = true;
  both.run(185);
  CHECK(!both.feed->up);
  both.run(75);
  CHECK(both.feed->up && both.feed->n == 2 && both.feed->shown(103) && both.feed->shown(101));
  both.at(102).fails = false;
  both.run(125);
  CHECK(both.feed->up && both.feed->shown(103) && both.feed->shown(102));

  // The owner's team, whose game only the board reads: the other two live
  // games are up while the board can't read it
  Sunday own;
  own.spots = 2;
  own.own = 103;
  own.tick();
  own.feed->read_ok(103, Sunday::spot(own.at(103)), own.now);
  own.run(5);
  CHECK(own.feed->up && own.feed->shown(103) && own.feed->shown(102));
  bool stayed = true;
  for (int i = 0; i < 185; i++) {
    own.run(1);
    stayed = stayed && own.feed->up && own.feed->n == 2 && own.feed->shown(102);
  }
  CHECK(stayed);
  CHECK(own.feed->shown(105) && !own.feed->shown(103));
  own.feed->read_ok(103, Sunday::spot(own.at(103)), own.now);
  own.tick();
  CHECK(own.feed->up && own.feed->shown(103) && own.feed->shown(102) && !own.feed->shown(105));
}

// More than one game going wrong at a time while a game stands in.
static void test_stands_in_more() {
  // Two of the games in line can't be read either: the third, 104, gets its
  // turn, the least of them to watch or not
  Sunday three;
  three.spots = 2;
  three.run(5);
  three.at(102).fails = three.at(105).fails = three.at(101).fails = true;
  three.run(450);
  CHECK(three.feed->up && three.feed->n == 2 && three.feed->shown(103) && three.feed->shown(104));
  // None of them can be read: each is tried again in its turn, so the one
  // that answers first is found
  Sunday all;
  all.spots = 2;
  all.run(5);
  for (uint32_t e : {102u, 105u, 101u, 104u})
    all.at(e).fails = true;
  all.run(600);
  CHECK(!all.feed->up);
  for (Game &x : all.g)
    x.reads = 0;
  all.run(400);
  CHECK(all.at(105).reads > 0 && all.at(101).reads > 0 && all.at(104).reads > 0);
  all.at(104).fails = false;
  all.run(400);
  CHECK(all.feed->up && all.feed->shown(103) && all.feed->shown(104));

  // The other game's reads stop too while 105 stands in: a second game is read
  // ahead, a better one to watch, and 105 keeps its place
  Sunday two;
  two.spots = 2;
  two.run(5);
  two.at(102).fails = true;
  two.run(185);
  CHECK(two.feed->up && two.feed->shown(103) && two.feed->shown(105));
  two.at(101).interest = 95;
  two.at(101).reads = 0;
  two.at(103).fails = true;
  bool stayed = true;
  for (int i = 0; i < 150; i++) {
    two.run(1);
    stayed = stayed && two.feed->up && two.feed->n == 2 && two.feed->shown(103) && two.feed->shown(105);
  }
  CHECK(stayed);
  CHECK(two.at(101).reads > 0);
  for (int i = 0; i < 40; i++) {
    two.run(1);
    stayed = stayed && two.feed->up && two.feed->n == 2 && two.feed->shown(105);
  }
  CHECK(stayed);
  CHECK(two.feed->shown(101) && !two.feed->shown(103));
  // 103 is back: 105, up first, is the one that stays
  two.at(103).fails = false;
  for (int i = 0; i < 125; i++) {
    two.run(1);
    stayed = stayed && two.feed->up && two.feed->n == 2 && two.feed->shown(105);
  }
  CHECK(stayed);
  CHECK(two.feed->shown(103) && !two.feed->shown(101));

  // The game standing in stops answering too: the one after it was read ahead
  // and takes the place, and the page never comes down
  Sunday stops;
  stops.spots = 2;
  stops.run(5);
  stops.at(102).fails = true;
  stops.run(185);
  CHECK(stops.feed->up && stops.feed->shown(103) && stops.feed->shown(105));
  stops.at(105).fails = true;
  stayed = true;
  for (int i = 0; i < 1600; i++) {  // every step: without the read ahead it is down for one read
    stops.tick();
    stayed = stayed && stops.feed->up && stops.feed->n == 2 && stops.feed->shown(103);
  }
  CHECK(stayed);
  CHECK(stops.feed->shown(101) && !stops.feed->shown(105));

  // Four games, and the one standing in ends with no other live game: its
  // final has its two minutes and goes, with three games left up
  Sunday four;
  four.run(5);
  CHECK(four.feed->up && four.feed->n == 4 && !four.feed->shown(104));
  four.at(102).fails = true;
  four.run(185);
  CHECK(four.feed->up && four.feed->n == 4 && four.feed->shown(104) && !four.feed->shown(102));
  four.at(104).state = TileState::FINAL;
  stayed = true;
  for (int i = 0; i < 100; i++) {
    four.run(1);
    stayed = stayed && four.feed->up && four.feed->n == 4 && four.feed->shown(104);
  }
  CHECK(stayed);
  four.run(100);
  CHECK(four.feed->up && four.feed->n == 3 && !four.feed->shown(104));

  // The game standing in ends: its final stays up, then the next live game
  // has the place, and the page never comes down
  Sunday ends;
  ends.spots = 2;
  ends.run(5);
  ends.at(102).fails = true;
  ends.run(185);
  CHECK(ends.feed->up && ends.feed->shown(103) && ends.feed->shown(105));
  ends.at(105).state = TileState::FINAL;
  stayed = true;
  for (int i = 0; i < 20; i++) {
    ends.run(1);
    stayed = stayed && ends.feed->up && ends.feed->n == 2 && ends.feed->shown(103) && ends.feed->shown(105);
  }
  CHECK(stayed);
  CHECK(ends.feed->find(105) != nullptr && ends.feed->find(105)->spot.state == TileState::FINAL);
  for (int i = 0; i < 45; i++) {  // half a minute with a live game waiting, as for a picked game
    ends.run(1);
    stayed = stayed && ends.feed->up && ends.feed->n == 2 && ends.feed->shown(103);
  }
  CHECK(stayed);
  CHECK(ends.feed->shown(101) && !ends.feed->shown(105));
  // With no other live game, its final has the same two minutes beside the
  // one game on, and then the normal board is back
  Sunday last;
  last.spots = 2;
  last.at(101).state = last.at(104).state = TileState::PRE;
  last.run(5);
  last.at(102).fails = true;
  last.run(185);
  CHECK(last.feed->up && last.feed->shown(103) && last.feed->shown(105));
  last.at(105).state = TileState::FINAL;
  stayed = true;
  for (int i = 0; i < 100; i++) {
    last.run(1);
    stayed = stayed && last.feed->up && last.feed->n == 2 && last.feed->shown(103) && last.feed->shown(105);
  }
  CHECK(stayed);
  last.run(60);
  CHECK(!last.feed->up);

  // The next live game was read before it started, when it was a picked game,
  // and can't be read now: what was read then doesn't go up as a game that is
  // on, and the one after it has the place
  Sunday pre;
  pre.spots = 2;
  for (uint32_t e : {101u, 102u, 104u, 105u})
    pre.at(e).state = TileState::PRE;
  pre.at(105).fav = 1;
  pre.at(106).fav = kTileNotFav;
  pre.run(5);
  CHECK(pre.feed->wanted(105) && pre.feed->find(105) != nullptr && pre.feed->find(105)->ok);
  pre.at(105).fav = kTileNotFav;
  pre.at(101).state = pre.at(102).state = TileState::LIVE;
  pre.run(5);
  pre.at(105).state = TileState::LIVE;
  pre.at(105).fails = true;
  pre.run(5);
  CHECK(pre.feed->up && pre.feed->shown(103) && pre.feed->shown(102));
  const GamesRead *old = pre.feed->find(105);
  CHECK(old != nullptr && old->ok && old->spot.state == TileState::PRE);
  pre.at(102).fails = true;
  bool never = true;
  for (int i = 0; i < 260; i++) {
    pre.run(1);
    never = never && !pre.feed->shown(105);
  }
  CHECK(never);
  CHECK(pre.feed->up && pre.feed->n == 2 && pre.feed->shown(103) && pre.feed->shown(101));
}

// The board's own game, which only the board reads: it leaves too when the
// board's reads stop, and the others don't wait for it to come back.
static void test_boards_own_stops() {
  Sunday s;
  s.own = 103;
  s.tick();
  s.feed->read_ok(103, Sunday::spot(s.at(103)), s.now);
  s.run(5);
  CHECK(s.feed->up && s.feed->shown(103));
  for (Game &x : s.g)
    x.fails = true;
  s.run(200);
  CHECK(!s.feed->up);
  for (Game &x : s.g)
    x.fails = false;
  s.run(130);
  // The fifth live game stands in until the board reads its own again
  CHECK(s.feed->up && s.feed->n == 4 && !s.feed->shown(103) && s.feed->shown(104));
  s.feed->read_ok(103, Sunday::spot(s.at(103)), s.now);
  s.tick();
  CHECK(s.feed->n == 4 && s.feed->shown(103) && !s.feed->shown(104));

  CHECK(games_board_read_counts(true, 10 * 1000));
  CHECK(games_board_read_counts(true, 179 * 1000));
  CHECK(!games_board_read_counts(true, 180 * 1000));
  CHECK(!games_board_read_counts(true, 10 * 60 * 1000));
  CHECK(games_board_read_counts(false, 10 * 60 * 1000));  // one to come is read every 15 minutes
}

// The board's copy of a game is as old as its own read (Alternate puts a
// favorite's game up as it was last read): taking it doesn't start the three
// minutes over, and it never goes over a newer read.
static void test_boards_old_copy() {
  Sunday s;
  s.own = 103;
  s.tick();
  s.feed->read_ok(103, Sunday::spot(s.at(103)), s.now, 150 * 1000);
  s.run(5);
  CHECK(s.feed->up && s.feed->shown(103));
  s.run(23);
  CHECK(s.feed->shown(103));  // 2:58 old
  s.run(4);
  CHECK(!s.feed->shown(103) && s.feed->n == 4 && s.feed->shown(104));  // 3:02

  s.feed->read_ok(103, Sunday::spot(s.at(103)), s.now);
  s.run(20);
  CHECK(s.feed->shown(103));
  Game old = s.at(103);
  old.home = 3;
  s.feed->read_ok(103, Sunday::spot(old), s.now, 60 * 1000);
  CHECK(s.feed->find(103)->spot.side[1].score == 10);  // read 20 s ago, that one 60
  s.run(155);
  CHECK(s.feed->shown(103));  // 2:55 after its own read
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

// Live games: the list is what the last look at the leagues found, and that
// has only games in progress. A game that ends is never listed as over.
struct LiveSunday : Sunday {
  std::array<uint32_t, 7> list{};
  void look() {
    for (size_t i = 0; i < this->g.size(); i++)
      this->list[i] = this->g[i].state == TileState::LIVE ? this->g[i].event : 0;
  }
  void tick() {
    this->now += 250;
    this->feed->clear();
    for (uint32_t e : this->list) {
      if (e == 0)
        continue;
      GamesCand c;
      c.t.event = e;
      c.t.interest = this->at(e).interest;
      c.t.fav = this->at(e).fav;
      c.t.start = kNoon;
      this->feed->add(c);
    }
    this->feed->add_left(this->now);
    this->feed->step(this->spots, this->equal, this->now);
    if (GamesRead *r = this->feed->due(this->own, this->now, kNoon)) {
      Game &x = this->at(r->c.t.event);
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
  // Its final is on the screen, with the score it ended on
  bool final_up(uint32_t event) const {
    const GamesRead *r = this->feed->find(event);
    return this->feed->up && this->feed->shown(event) && r->spot.state == TileState::FINAL &&
           r->spot.side[1].score == this->g[event - 101].home;
  }
};

// A game ends on a late score and the next look finds it gone, before its own
// read: its final is seen, for the time the docs give it.
static void test_live_final() {
  // Another live game waits for the place: 30 seconds
  LiveSunday s;
  s.look();
  s.run(10);
  CHECK(s.feed->up && s.feed->shown(102) && !s.feed->shown(104));
  const Place before = s.feed->place;
  s.at(102).home = 7;
  s.at(102).state = TileState::FINAL;
  s.look();
  s.tick();
  CHECK(s.feed->place == before);  // still up, and its own read is next
  int up = 0;
  for (int i = 0; i < 4 * 60; i++) {
    s.tick();
    up += s.final_up(102) ? 1 : 0;
  }
  CHECK(up >= 4 * 29 && up <= 4 * 32);
  CHECK(!s.feed->shown(102) && s.feed->shown(104) && s.feed->n == 4);

  // Nothing waits: two minutes, then three are left
  LiveSunday w;
  w.at(104).state = TileState::PRE;
  w.look();
  w.run(10);
  CHECK(w.feed->up && w.feed->n == 4);
  w.at(102).home = 7;
  w.at(102).state = TileState::FINAL;
  w.look();
  w.run(2);
  CHECK(w.final_up(102));
  w.run(115);
  CHECK(w.final_up(102));
  w.run(10);
  CHECK(w.feed->up && w.feed->n == 3 && !w.feed->shown(102));

  // One of two ends: its final keeps the page up, then the board is back
  LiveSunday two;
  for (uint32_t e : {101u, 104u, 105u})
    two.at(e).state = TileState::PRE;
  two.look();
  two.run(10);
  CHECK(two.feed->up);
  two.at(102).state = TileState::FINAL;
  two.look();
  two.run(100);
  CHECK(two.final_up(102));
  two.run(30);
  CHECK(!two.feed->up);

  // Its own read saw the end five minutes before the look: its time is over
  LiveSunday late;
  late.at(104).state = TileState::PRE;
  late.look();
  late.run(10);
  late.at(102).state = TileState::FINAL;
  late.run(300);
  CHECK(late.final_up(102));
  late.look();
  late.run(1);
  CHECK(!late.feed->shown(102) && late.feed->n == 3);
}

// Gone from the list and not over: it doesn't stay.
static void test_live_gone() {
  // ESPN stops serving it, or goes on calling it live
  for (bool fails : {true, false}) {
    LiveSunday s;
    s.look();
    s.run(10);
    s.at(102).fails = fails;
    for (uint32_t &e : s.list)
      e = e == 102 ? 0 : e;
    s.run(130);
    CHECK(s.feed->up && !s.feed->shown(102) && s.feed->shown(104));
    // Back on the list, it is a live game like the rest
    s.at(102).fails = false;
    s.at(104).state = TileState::FINAL;
    s.look();
    s.run(180);
    CHECK(s.feed->shown(102) && s.feed->find(102)->spot.state == TileState::LIVE);
  }
  // Missing from one look only: it never leaves
  LiveSunday once;
  once.look();
  once.run(10);
  for (uint32_t &e : once.list)
    e = e == 102 ? 0 : e;
  once.run(60);
  CHECK(once.feed->shown(102));
  once.look();
  once.run(200);
  CHECK(once.feed->shown(102));
  // The owner picked other leagues: the list starts over, and what was up goes
  LiveSunday other;
  other.look();
  other.run(10);
  other.list = {};
  other.tick();
  CHECK(!other.feed->up && other.feed->n == 0);
  other.list = {104, 105};
  other.run(10);
  CHECK(other.feed->up && other.feed->n == 2 && other.feed->shown(104) && other.feed->shown(105));
  // ESPN answers for the new pick before the empty list is seen: the same
  LiveSunday quick;
  quick.look();
  quick.run(10);
  CHECK(quick.feed->shown(101) && quick.feed->shown(102));
  quick.feed->start_over();
  quick.list = {104, 105};
  quick.tick();
  CHECK(!quick.feed->shown(101) && !quick.feed->shown(102));
  quick.run(10);
  CHECK(quick.feed->up && quick.feed->n == 2 && quick.feed->shown(104) && quick.feed->shown(105));
  // And a game that ends after that still gets its final
  quick.at(104).state = TileState::FINAL;
  quick.look();
  quick.run(2);
  CHECK(quick.final_up(104));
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

// A college Saturday with more games on than the feed keeps, in ESPN's order:
// the owner's team and the closest games get their places wherever they are in
// the list, and a game that is up stays up.
static void test_more_than_it_keeps() {
  constexpr uint32_t kOn = 60;
  for (uint32_t mine : {1u, 47u, 48u, 49u, 55u, 60u}) {
    std::unique_ptr<GamesFeed> f(new GamesFeed());
    uint32_t now = 1000000;
    int close = 900;  // the closest game's interest, the last but one of the list
    auto run = [&](int ticks) {
      for (int i = 0; i < ticks; i++, now += 500) {
        f->clear();
        for (uint32_t k = 1; k <= kOn; k++) {
          GamesCand c;
          c.t.event = 1000 + k;
          c.t.state = TileState::LIVE;
          c.t.start = kNoon;
          c.t.fav = k == mine ? 0 : kTileNotFav;
          c.t.interest = k == 59 ? close : k == 58 ? 800 : k == 57 ? 700 : 50;
          f->add(c);
        }
        CHECK(f->cands == kGamesCandMax);
        f->step(4, true, now);
        if (GamesRead *r = f->due(0, now, kNoon)) {
          Spot spot;
          spot.event = r->c.t.event;
          spot.state = TileState::LIVE;
          f->read_ok(spot.event, spot, now);
        }
      }
    };
    run(20);
    CHECK(f->up && f->n == 4);
    for (uint32_t k : {mine, 57u, 58u, 59u})
      CHECK(f->shown(1000 + k));
    // It turns into a blowout: it is up, so it stays
    close = 0;
    run(20);
    CHECK(f->shown(1059));
  }
}

#if LEAGUE_UFL()
static void test_ufl_try() {
  Sunday s;
  s.run(2);
  s.feed->find(102)->c.league = (uint8_t) League::UFL;
  const auto read = [&s](int away, const char *clock) {
    Spot x = Sunday::spot(s.at(102));
    x.side[0].score = (int16_t) away;
    snprintf(x.clock, sizeof(x.clock), "%s", clock);
    s.feed->read_ok(102, x, s.now += 10000);
    return std::string(s.feed->find(102)->spot.word);
  };
  read(0, "7:05");
  CHECK(read(6, "7:05") == "TOUCHDOWN" && read(9, "7:05") == "3-POINT");
  CHECK(read(13, "2:00") == "FIELD GOAL" && read(16, "1:00") == "FIELD GOAL");  // the first from 60 yards
  CHECK(read(25, "0:40") == "TOUCHDOWN" && read(28, "0:10") == "FIELD GOAL");
}
#endif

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

// A favorite's game ends with four up: its read says so once, for the win
// screen. Not at its first read, and not after a gap in the reads.
static void test_ended() {
  Sunday s;
  s.run(10);
  CHECK(s.feed->up && s.feed->shown(103));
  Spot live = Sunday::spot(s.at(103)), over = live;
  over.state = TileState::FINAL;
  CHECK(!s.feed->read_ok(103, live, s.now += 1000));
  CHECK(s.feed->read_ok(103, over, s.now += 20000));
  CHECK(!s.feed->read_ok(103, over, s.now += 20000));  // the same final again
  s.at(103).state = TileState::FINAL;
  s.tick();
  CHECK(s.feed->shown(103));  // still up, so the games come back with its final

  CHECK(!s.feed->find(103)->won);
  s.feed->find(103)->won = true;
  // Taken back and final again: the component goes by `won`
  s.feed->read_ok(103, live, s.now += 10000);
  CHECK(s.feed->read_ok(103, over, s.now += 10000));
  CHECK(s.feed->find(103)->won);

  Sunday old;
  old.run(10);
  CHECK(!old.feed->read_ok(103, over, old.now += kGamesFreshMs + 20000));
  CHECK(!old.feed->read_ok(999, over, old.now));  // not one it has

  Sunday first;  // over before it was ever read
  first.at(103).state = TileState::FINAL;
  first.tick();
  if (first.feed->find(103) != nullptr)
    CHECK(!first.feed->read_ok(103, over, first.now += 1000));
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
  test_new_set();
  test_first_point_of_a_set();
  test_first_point_unseen_start();
  test_unfollowed();
  test_replaced();
  test_outage();
  test_no_flicker();
  test_one_stops_answering();
  test_stands_in();
  test_stands_in_more();
  test_boards_own_stops();
  test_boards_old_copy();
  test_afternoon();
  test_live_final();
  test_live_gone();
  test_list();
  test_more_than_it_keeps();
  test_ended();
#if LEAGUE_UFL()
  test_ufl_try();
#endif
  printf("games feed: %d checks, %d failures (%u B in PSRAM)\n", checks, failures, (unsigned) sizeof(GamesFeed));
  return failures ? 1 : 0;
}
