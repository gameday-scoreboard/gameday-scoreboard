// Host tests for the board's cards at halftime and the final taking turns
// (components/gameday/board_turns.h): the 10 seconds each, and a game that
// carries on with its next card when it comes back to the board.
// Build with `make` in tests/.
//
// Expected cards are worked out by hand from the rules in the header.
#include <cstdio>
#include <cstdint>
#include <string>

#include "board_turns.h"
#include "game_leaders.h"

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

static const uint8_t kLine = 2, kLeaders = 4, kChart = 8, kAll = kLine | kLeaders | kChart;

// The panel's own calls: one a second for `s` seconds. Returns the cards that
// came up, in order, as a digit each.
struct Board {
  BoardTurns t;
  uint32_t now;
  explicit Board(uint32_t start = 1000) : now(start) {}
  std::string run(uint32_t event, int s, uint8_t ready = kAll, bool final = true, bool plain = false,
                  bool ending = false, bool covered = false) {
    std::string out;
    for (int i = 0; i < s; i++, now += 1000) {
      const char c = (char) ('0' + t.show(event, final, ready, plain, ending, covered, now));
      if (out.empty() || out.back() != c)
        out += c;
    }
    return out;
  }
};

static void test_one_game() {
  Board b;
  CHECK(b.run(7, 50) == "01230");
  Board c;
  CHECK(c.run(7, 10) == "0");  // ten seconds each
  CHECK(c.run(7, 10) == "1");
  CHECK(c.run(7, 10) == "2");
  CHECK(c.run(7, 10) == "3");
  Board d;
  CHECK(d.run(7, 40, kLine | kChart) == "0130");  // a card the game doesn't have is skipped
  Board e;
  CHECK(e.run(7, 60, 0) == "0");  // no cards
  // Then the board's own turn first, counted from the last look without any, a second before
  CHECK(e.run(7, 9) == "0");
  CHECK(e.run(7, 10) == "1");
}

static void test_two_finals() {
  // Two finals of ten seconds each: every card of both comes up
  for (uint32_t start : {1000u, 0xFFFFFFFFu - 25000u}) {  // and as millis() wraps
    Board b(start);
    std::string one, two;
    for (int i = 0; i < 5; i++) {
      one += b.run(7, 10);
      two += b.run(8, 10);
    }
    CHECK(one == "01230");
    CHECK(two == "01230");
  }
  // Turns of 25 seconds carry on too, and the card cut off after three seconds or more counts
  Board c;
  CHECK(c.run(7, 26) == "012");
  CHECK(c.run(8, 26) == "012");
  CHECK(c.run(7, 26) == "301");
  // One seen for a moment comes up again
  Board d;
  CHECK(d.run(7, 12) == "01");
  CHECK(d.run(8, 10) == "0");
  CHECK(d.run(7, 10) == "1");
  CHECK(d.run(8, 10) == "1");
  CHECK(d.run(7, 10) == "2");
  // The shortest Switch every is 5 seconds, and a late draw takes some of it
  for (int s : {5, 4}) {
    Board f;
    std::string one, two;
    for (int i = 0; i < 5; i++) {
      one += f.run(7, s);
      two += f.run(8, s);
    }
    CHECK(one == "01230");
    CHECK(two == "01230");
  }
  // The board is about to change: the card up stays
  Board e;
  CHECK(e.run(7, 9) == "0");
  CHECK(e.run(7, 4, kAll, true, false, true) == "0");
  CHECK(e.run(7, 1) == "1");
}

static void test_other_boards() {
  // A game with no leaders skips them, whatever the other one has
  Board b;
  std::string one, two;
  for (int i = 0; i < 4; i++) {
    one += b.run(7, 10, kLine);
    two += b.run(8, 10);
  }
  CHECK(one == "0101");
  CHECK(two == "0123");
  // The card it was cut short on is gone when it comes back
  Board c;
  CHECK(c.run(7, 22) == "012");
  CHECK(c.run(8, 10) == "0");
  CHECK(c.run(7, 10, kLine) == "0");
  // Halftime's place isn't the final's
  Board d;
  CHECK(d.run(7, 10, kAll, false) == "0");
  CHECK(d.run(7, 10, kAll, false) == "1");
  CHECK(d.run(8, 10) == "0");
  CHECK(d.run(7, 10, kAll, true) == "0");
  // Play starts again with a card up
  Board e;
  CHECK(e.run(7, 12, kAll, false) == "01");
  CHECK(e.run(7, 5, 0, false) == "0");
  // A loss keeps its plain board first, also with a card remembered
  Board f;
  CHECK(f.run(7, 20, kAll, true, true) == "0");
  CHECK(f.run(7, 1) == "1");
  // No game (a message): the game before it carries on after
  Board g;
  CHECK(g.run(7, 10) == "0");
  CHECK(g.run(0, 10, 0, false) == "0");
  CHECK(g.run(7, 10) == "1");
  // The next game is being read, the last one still drawn: its card stays up,
  // and the game carries on when it comes back
  Board i;
  CHECK(i.run(7, 15) == "01");
  CHECK(i.run(0, 3, kAll, false) == "1");
  CHECK(i.run(8, 10) == "0");
  CHECK(i.run(7, 10) == "2");
  // The weather covers the board for ten seconds: the card's time stops, so it
  // has the rest of its turn after
  Board j;
  CHECK(j.run(7, 15) == "01");
  CHECK(j.run(7, 10, kAll, true, false, false, true) == "1");
  CHECK(j.run(7, 5) == "1");
  CHECK(j.run(7, 1) == "2");
  // A card up for a second before the weather comes up again next time, and
  // one that had its time doesn't
  Board k;
  CHECK(k.run(7, 12) == "01");
  CHECK(k.run(7, 10, kAll, true, false, false, true) == "1");
  CHECK(k.run(8, 10) == "0");
  CHECK(k.run(7, 10) == "1");
  CHECK(k.run(7, 10, kAll, true, false, false, true) == "1");
  CHECK(k.run(8, 10) == "1");
  CHECK(k.run(7, 10) == "2");
  // More games than places: the ones that left first start over
  Board h;
  for (uint32_t n = 1; n <= 17; n++)
    CHECK(h.run(n, 10) == "0");
  CHECK(h.run(2, 10) == "1");
  CHECK(h.run(1, 10) == "0");
}

static void test_leaders_turn() {
  // The game whose leaders card had its turn, also when another game cut it off
  Board b;
  b.run(7, 29, kAll, false);
  CHECK(b.t.up.card == CARD_LEADERS);
  CHECK(b.t.leaders == 0);
  b.run(8, 1, kAll, false);
  CHECK(b.t.leaders == 7);
  // Not one cut off after two seconds
  Board c;
  c.run(7, 22, kAll, false);
  CHECK(c.t.up.card == CARD_LEADERS);
  c.run(8, 1, kAll, false);
  CHECK(c.t.leaders == 0);

  // Nor after four: the game moves on, and the leaders come round again
  Board d;
  d.run(7, 24, kAll, false);
  CHECK(d.t.up.card == CARD_LEADERS);
  d.run(8, 1, kAll, false);
  CHECK(d.t.leaders == 0);
  CHECK(d.run(7, 1, kAll, false) == "3");

  static LeadersBook book;
  book.start("401910184", LeadersStage::HALF, 13, 1000);
  book.start("401910175", LeadersStage::FINAL, 2, 2000);
  book.turn_taken(card_event("401910175"));
  CHECK(!book.find("401910175")->half_shown);  // a final's card keeps its turns
  CHECK(!book.find("401910184")->half_shown);
  book.turn_taken(card_event("401910184"));
  CHECK(book.find("401910184")->half_shown);

  CHECK(card_event("") == 0);
  CHECK(card_event("401910184") != card_event("401910175"));
}

// The board at halftime, its line score up for five seconds, then something
// over it for a minute: the leaders card waits, and has its one turn after.
static void test_halftime_covered() {
  BoardOver none;
  CHECK(!board_covered(none));

  BoardOver by[16];
  int n = 0;
  by[n++].showing = Showing::PICKED;  // the Clock page
  by[n++].showing = Showing::AUTO;
  for (SportUp s : {SportUp::F1, SportUp::GOLF, SportUp::UFC, SportUp::GAMES, SportUp::NASCAR, SportUp::INDYCAR})
    by[n++].page = s;
  by[n++].dark = true;
  by[n++].keep = true;
  by[n++].leaving = true;
  by[n++].overlay = true;
  by[n++].card = true;
  CHECK(n == 13);
  for (int i = 0; i < n; i++) {
    Board b;
    CHECK(b.run(7, 15, kAll, false) == "01");
    CHECK(b.run(7, 60, kAll, false, false, false, board_covered(by[i])) == "1");
    CHECK(b.t.leaders == 0);
    CHECK(b.run(7, 5, kAll, false, false, false, board_covered(none)) == "1");
    CHECK(b.run(7, 10, kAll, false) == "2");
    CHECK(b.t.leaders == 0);
    CHECK(b.run(7, 1, kAll, false) == "3");
    CHECK(b.t.leaders == 7);

    // Covered two seconds into the leaders card: the other eight come after
    Board c;
    CHECK(c.run(7, 22, kAll, false) == "012");
    CHECK(c.run(7, 60, kAll, false, false, false, board_covered(by[i])) == "2");
    CHECK(c.t.leaders == 0);
    CHECK(c.run(7, 8, kAll, false) == "2");
    CHECK(c.run(7, 1, kAll, false) == "3");
    CHECK(c.t.leaders == 7);
  }
}

int main() {
  test_one_game();
  test_two_finals();
  test_other_boards();
  test_leaders_turn();
  test_halftime_covered();
  printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
