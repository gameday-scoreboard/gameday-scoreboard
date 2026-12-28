// Host tests for two and four games on one screen (game_tiles.h): which games
// get a spot, that they stay put, and which one gets the big area. The slates
// are made up and the expected spots written out by hand from the rules on
// the docs page. Build with `make` in tests/.
#include <cstdio>
#include <string>
#include <vector>

#include "game_tiles.h"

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

// An event id that reads as a name: each name gets the next number.
static std::vector<std::string> names{""};
static uint32_t id(const std::string &name) {
  for (size_t i = 0; i < names.size(); i++)
    if (names[i] == name)
      return (uint32_t) i;
  names.push_back(name);
  return (uint32_t) names.size() - 1;
}
struct Shown {
  std::array<uint32_t, kTilesMax> v;
  Shown(const char *a, const char *b, const char *c, const char *d) : v{id(a), id(b), id(c), id(d)} {}
};
static const Shown kEmpty{"", "", "", ""};

static TileGame live(const char *event, int interest, uint8_t fav = kTileNotFav) {
  TileGame g;
  g.event = id(event);
  g.interest = interest;
  g.fav = fav;
  return g;
}
static TileGame pre(const char *event, int64_t start, uint8_t fav = kTileNotFav) {
  TileGame g = live(event, 0, fav);
  g.state = TileState::PRE;
  g.start = start;
  return g;
}
static TileGame fin(const char *event, uint32_t ended_s, int64_t start = 0, uint8_t fav = kTileNotFav) {
  TileGame g = pre(event, start, fav);
  g.state = TileState::FINAL;
  g.ended_s = ended_s;
  return g;
}

// The spots as text, "a b c d", "-" for an empty one.
static std::string spots(const std::vector<TileGame> &games, size_t n, const Shown &shown = kEmpty) {
  const TilePick p = pick_tiles(games.data(), games.size(), n, shown.v);
  std::string out;
  for (size_t i = 0; i < n; i++) {
    if (i)
      out += ' ';
    out += p.at[i] < 0 ? "-" : names[games[p.at[i]].event];
    CHECK((p.at[i] >= 0) == (i < p.n));
  }
  return out;
}

static void test_who_gets_in() {
  const std::vector<TileGame> sunday{live("blowout", 5), live("close", 200), live("fav2", 10, 1), live("fav1", 0, 0),
                                     live("good", 90), pre("tonight", 2000)};
  CHECK(spots(sunday, 4) == "fav1 fav2 close good");
  CHECK(spots(sunday, 2) == "fav1 fav2");
  // Not enough live games: the favorite's next game, the next kickoffs, then
  // the latest final.
  CHECK(spots({fin("early", 9000, 100), fin("late", 5000, 200), pre("sunday", 3000), pre("tonight", 2000),
               pre("mine", 9000, 0), live("one", 50)},
              4) == "one mine tonight sunday");
  CHECK(spots({fin("early", 9000, 100), fin("late", 5000, 200), live("one", 50)}, 4) == "one late early -");
  CHECK(spots({}, 4) == "- - - -");
  // Two favorites in one game take one spot, and a game with no id takes none
  CHECK(spots({live("same", 50, 0), live("same", 50, 1), live("", 900), live("other", 1)}, 4) == "same other - -");
}

static void test_games_stay_put() {
  // A better game starting doesn't push out a live one
  CHECK(spots({live("a", 10), live("b", 5), live("hot", 900)}, 2, {"a", "b", "", ""}) == "a b");
  // Order on the screen holds when the interest turns around
  CHECK(spots({live("a", 1), live("b", 500), live("c", 40), live("d", 90)}, 4, {"c", "a", "d", "b"}) == "c a d b");
  // A favorite's game going live takes the least interesting spot
  CHECK(spots({live("a", 10), live("b", 5), live("mine", 0, 0)}, 2, {"a", "b", "", ""}) == "a mine");
  // A final keeps its spot for two minutes, or half a minute with another
  // live game waiting, or not at all when that is a favorite's
  CHECK(spots({fin("a", 29), live("b", 5), live("c", 1)}, 2, {"a", "b", "", ""}) == "a b");
  CHECK(spots({fin("a", 5), live("b", 5), live("mine", 1, 0)}, 2, {"a", "b", "", ""}) == "mine b");
  CHECK(spots({fin("a", 60), live("b", 5), pre("next", 100, 0)}, 2, {"a", "b", "", ""}) == "a b");
  CHECK(spots({fin("a", 30), live("b", 5), live("c", 1)}, 2, {"a", "b", "", ""}) == "c b");
  CHECK(spots({fin("a", 120), live("b", 5), pre("next", 100, 0)}, 2, {"a", "b", "", ""}) == "next b");
  // Going from four games to two keeps the best two
  CHECK(spots({live("a", 10), live("b", 5), live("c", 90), live("d", 70)}, 2, {"a", "b", "c", "d"}) == "a b");
  // A game that dropped out of the list leaves no hole
  CHECK(spots({live("b", 5), live("c", 7)}, 4, {"a", "b", "", ""}) == "c b - -");
}

static int hot(std::vector<TileGame> games, int current, uint32_t held_ms) {
  const TilePick p = pick_tiles(games.data(), games.size(), 4, kEmpty.v);
  // Listed best first, so each game sits in the spot it is listed at
  for (size_t i = 0; i < p.n; i++)
    CHECK(p.at[i] == (int) i);
  return pick_hot(games.data(), p, current, held_ms);
}

static void test_big_spot() {
  CHECK(hot({}, -1, 0) == -1);
  CHECK(hot({}, 2, 0) == -1);
  CHECK(hot({live("a", 100), live("b", 50)}, -1, 0) == 0);
  CHECK(hot({live("a", 100), live("b", 50)}, 3, 0) == 0);  // its spot is gone
  TileGame redzone = live("b", 50);
  redzone.threat = true;
  // The red zone waits for the game up to have had its 30 seconds
  CHECK(hot({live("a", 100), redzone}, 0, 29999) == 0);
  CHECK(hot({live("a", 100), redzone}, 0, 30000) == 1);
  // A score goes up at once, and stays 15 s even past another score
  TileGame scored = live("c", 1);
  scored.scored_ms = 0;
  CHECK(hot({live("a", 100), redzone, scored}, 1, 1000) == 2);
  TileGame first = live("a", 100), second = live("b", 50);
  first.scored_ms = 0;
  second.scored_ms = 9000;
  CHECK(hot({first, second}, 1, 9000) == 1);
  second.scored_ms = 15000;
  CHECK(hot({first, second}, 1, 15000) == 0);
  // A game that ended gives the spot up to a live one at once
  CHECK(hot({live("a", 0), fin("b", 5)}, 1, 0) == 0);
  // A favorite wins a near tie
  CHECK(hot({live("mine", 50, 0), live("b", 100)}, -1, 0) == 0);
}

int main() {
  test_who_gets_in();
  test_games_stay_put();
  test_big_spot();
  printf("game tiles: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
