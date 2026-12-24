// Host tests for F1, Golf and UFC on the Scoreboard (components/gameday/
// sport_turn.h): when a driver, golfer or fighter the owner follows is on,
// which of the three goes up, the turns with a live game of the owner's, and
// the between-games cards that wait while another page has the screen.
// Build with `make` in tests/.
//
// Expected values are worked out by hand from the rules in the header's
// comments: a race, sprint or qualifying session; a golfer thru 1 to 17 of
// a live round; a fighter walking out, fighting or just done; turns of
// Switch every.
#include <cstdio>
#include <cstring>

#include "message.h"
#include "picture.h"
#include "sport_turn.h"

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

static const int64_t kNow = 1797000000;  // a Sunday afternoon in December 2026

static F1Weekend weekend(F1Kind kind, F1State state, int64_t start) {
  F1Weekend w;
  w.valid = true;
  w.ns = 1;
  w.s[0].comp = 1;
  w.s[0].kind = kind;
  w.s[0].state = state;
  w.s[0].start = start;
  return w;
}

static void test_f1() {
  // A race under way: on with a driver followed, not without one
  CHECK(f1_on_for(weekend(F1Kind::RACE, F1State::IN, kNow - 1800), kNow, true));
  CHECK(!f1_on_for(weekend(F1Kind::RACE, F1State::IN, kNow - 1800), kNow, false));
  // A sprint and qualifying count, practice doesn't
  CHECK(f1_on_for(weekend(F1Kind::SPRINT, F1State::IN, kNow - 600), kNow, true));
  CHECK(f1_on_for(weekend(F1Kind::QUALI, F1State::IN, kNow - 600), kNow, true));
  CHECK(!f1_on_for(weekend(F1Kind::PRACTICE, F1State::IN, kNow - 600), kNow, true));
  // A race tomorrow isn't on; no weekend read yet isn't either
  CHECK(!f1_on_for(weekend(F1Kind::RACE, F1State::PRE, kNow + 86400), kNow, true));
  CHECK(!f1_on_for(F1Weekend{}, kNow, true));
  // Ten minutes after the flag of a race that began 1 h 40 min ago: still up
  // for the podium (f1_active keeps a finished session up to two hours past
  // its start plus the after time)
  CHECK(f1_on_for(weekend(F1Kind::RACE, F1State::POST, kNow - 6000), kNow, true));
  // A day later it's over
  CHECK(!f1_on_for(weekend(F1Kind::RACE, F1State::POST, kNow - 86400), kNow, true));
}

static GolfBoard golf_board(bool live, bool favorite, uint8_t thru, GolfGone gone) {
  GolfBoard b;
  b.valid = true;
  b.round_live = live;
  GolfRow leader;
  leader.pos = 1;
  leader.id = 1;
  leader.thru = 9;
  b.rows.push_back(leader);
  GolfRow mine;
  mine.pos = 20;
  mine.id = 9478;
  mine.favorite = favorite;
  mine.thru = thru;
  mine.gone = gone;
  b.rows.push_back(mine);
  return b;
}

static void test_golf() {
  // The followed golfer on the 6th hole of a live round
  CHECK(golf_on_for(golf_board(true, true, 5, GolfGone::NO)));
  // On the 1st and the 18th tee too: thru 1 and thru 17
  CHECK(golf_on_for(golf_board(true, true, 1, GolfGone::NO)));
  CHECK(golf_on_for(golf_board(true, true, 17, GolfGone::NO)));
  // Not teed off yet, or done for the day
  CHECK(!golf_on_for(golf_board(true, true, 0, GolfGone::NO)));
  CHECK(!golf_on_for(golf_board(true, true, 18, GolfGone::NO)));
  // Cut, or out of the tournament
  CHECK(!golf_on_for(golf_board(true, true, 5, GolfGone::CUT)));
  CHECK(!golf_on_for(golf_board(true, true, 5, GolfGone::LEFT)));
  // Only the leader is out there: not a golfer the owner follows
  CHECK(!golf_on_for(golf_board(true, false, 5, GolfGone::NO)));
  // Overnight, or stopped for weather
  CHECK(!golf_on_for(golf_board(false, true, 5, GolfGone::NO)));
  CHECK(!golf_on_for(GolfBoard{}));
}

static UfcCard ufc_card(UfcState state, uint32_t red) {
  UfcCard c;
  c.valid = true;
  c.n = 2;
  c.bout[0].id = 501;
  c.bout[0].state = UfcState::FINAL;
  c.bout[0].red.id = 11;
  c.bout[0].blue.id = 12;
  c.bout[1].id = 502;
  c.bout[1].state = state;
  c.bout[1].red.id = red;
  c.bout[1].blue.id = 22;
  return c;
}

static void test_ufc() {
  UfcFollow f;
  memset(&f, 0, sizeof f);
  f.fighter[0].id = 21;  // follows the red corner of the second bout
  CHECK(ufc_on_for(ufc_card(UfcState::LIVE, 21), f, 0));
  CHECK(ufc_on_for(ufc_card(UfcState::BREAK, 21), f, 0));
  CHECK(ufc_on_for(ufc_card(UfcState::WALKOUT, 21), f, 0));
  CHECK(ufc_on_for(ufc_card(UfcState::INTRO, 21), f, 0));
  // Later on the card: not yet
  CHECK(!ufc_on_for(ufc_card(UfcState::SCHEDULED, 21), f, 0));
  // Just ended and still held by the page: up; once let go, down
  CHECK(ufc_on_for(ufc_card(UfcState::FINAL, 21), f, 502));
  CHECK(!ufc_on_for(ufc_card(UfcState::FINAL, 21), f, 0));
  // A bout of somebody else's, even live
  CHECK(!ufc_on_for(ufc_card(UfcState::LIVE, 31), f, 0));
  // Held is the first bout, which isn't the followed fighter's
  CHECK(!ufc_on_for(ufc_card(UfcState::SCHEDULED, 21), f, 501));
  // No fighter followed: nothing goes up, whatever is on
  UfcFollow none;
  memset(&none, 0, sizeof none);
  CHECK(!ufc_on_for(ufc_card(UfcState::LIVE, 21), none, 0));
  CHECK(!ufc_on_for(UfcCard{}, f, 0));
}

static void test_live_chips() {
  // The Golf chip: any round being played, no golfer needed
  CHECK(golf_round_on(golf_board(true, false, 5, GolfGone::NO)));
  CHECK(!golf_round_on(golf_board(false, false, 5, GolfGone::NO)));
  CHECK(!golf_round_on(GolfBoard{}));
  // The UFC chip: any bout walking out, fought or just held
  CHECK(ufc_any_on(ufc_card(UfcState::LIVE, 31), 0));
  CHECK(ufc_any_on(ufc_card(UfcState::WALKOUT, 31), 0));
  CHECK(ufc_any_on(ufc_card(UfcState::FINAL, 31), 502));
  CHECK(!ufc_any_on(ufc_card(UfcState::SCHEDULED, 31), 0));
  // Bout 501 ended earlier and isn't held: nothing on
  CHECK(!ufc_any_on(ufc_card(UfcState::SCHEDULED, 31), 0));
  CHECK(!ufc_any_on(UfcCard{}, 0));
  // The F1 chip: f1_on_for with "follows" true for any driver
  CHECK(f1_on_for(weekend(F1Kind::RACE, F1State::IN, kNow - 60), kNow, true));
}

// Chips or picks, by the mode the owner picked (sport_by_chips's cases)
static void test_by_chips() {
  // Live games: the chips
  CHECK(sport_by_chips(true, false, false));
  // Favorite teams with a team: the picks
  CHECK(!sport_by_chips(false, false, false));
  // Favorite teams with no team runs as Live games, but the picks count:
  // a fighter or driver followed alone still comes up
  CHECK(!sport_by_chips(true, true, false));
  // A sport playlist playing runs as Live games and goes by the chips,
  // with or without a team picked
  CHECK(sport_by_chips(true, false, true));
  CHECK(sport_by_chips(true, true, true));
}

static void test_want() {
  CHECK(sport_want(SportUp::NONE, false, false, false) == SportUp::NONE);
  CHECK(sport_want(SportUp::NONE, true, false, false) == SportUp::F1);
  CHECK(sport_want(SportUp::NONE, false, true, false) == SportUp::GOLF);
  // Shortest first: a bout before a race before a golf round
  CHECK(sport_want(SportUp::NONE, true, true, true) == SportUp::UFC);
  CHECK(sport_want(SportUp::NONE, true, true, false) == SportUp::F1);
  // The one up stays while it's on
  CHECK(sport_want(SportUp::GOLF, true, true, true) == SportUp::GOLF);
  CHECK(sport_want(SportUp::F1, false, true, true) == SportUp::UFC);
}

static void test_step() {
  const uint32_t sw = 60000;  // Switch every: one minute
  {
    // No game of the owner's live: the sport goes up at once and stays
    SportTurn t;
    CHECK(sport_step(t, SportUp::F1, false, 1000, sw));
    CHECK(t.up == SportUp::F1 && t.since_ms == 1000);
    CHECK(!sport_step(t, SportUp::F1, false, 1000 + 10 * sw, sw));
    CHECK(t.up == SportUp::F1);
    // The race is over: the board is back at once
    CHECK(sport_step(t, SportUp::NONE, false, 1000 + 11 * sw, sw));
    CHECK(t.up == SportUp::NONE && t.since_ms == 1000 + 11 * sw);
  }
  {
    // A favorite's game is live and has had the board 20 s: the race waits
    // out the game's minute, then they take turns a minute each
    SportTurn t;
    t.since_ms = 100000;
    CHECK(!sport_step(t, SportUp::F1, true, 120000, sw));
    CHECK(t.up == SportUp::NONE);
    CHECK(sport_step(t, SportUp::F1, true, 160000, sw));
    CHECK(t.up == SportUp::F1);
    CHECK(!sport_step(t, SportUp::F1, true, 219999, sw));
    CHECK(sport_step(t, SportUp::F1, true, 220000, sw));
    CHECK(t.up == SportUp::NONE);
    CHECK(sport_step(t, SportUp::F1, true, 280000, sw));
    CHECK(t.up == SportUp::F1);
    // The game ends: the race keeps the screen, no new turn
    CHECK(!sport_step(t, SportUp::F1, false, 300000, sw));
    CHECK(t.up == SportUp::F1 && t.since_ms == 280000);
  }
  {
    // A bout comes on during golf's turn: it takes the rest of that turn
    SportTurn t;
    CHECK(sport_step(t, SportUp::GOLF, true, 60000, sw));  // the game's minute is up
    CHECK(t.up == SportUp::GOLF && t.since_ms == 60000);
    CHECK(sport_step(t, SportUp::UFC, true, 90000, sw));
    CHECK(t.up == SportUp::UFC && t.since_ms == 60000);
    CHECK(sport_step(t, SportUp::UFC, true, 120000, sw));
    CHECK(t.up == SportUp::NONE);
  }
  {
    // millis() wraps during a turn: the turn still ends a minute in
    SportTurn t;
    t.up = SportUp::F1;
    t.since_ms = 0xFFFFFFFFu - 10000;
    CHECK(!sport_step(t, SportUp::F1, true, 20000, sw));
    CHECK(sport_step(t, SportUp::F1, true, 49999, sw));
    CHECK(t.up == SportUp::NONE);
  }
  {
    // An afternoon: a three-hour game from 1:00 with a two-hour race from
    // 2:00 and Switch every at 5 minutes. The race has the screen half of
    // its two hours during the game: 12 turns of 5 minutes, and the game's
    // turns in between.
    const uint32_t five = 5 * 60000;
    SportTurn t;
    uint32_t race_ms = 0, up_changes = 0;
    for (uint32_t s = 0; s < 4 * 3600; s++) {
      const uint32_t now = s * 1000;
      const bool game = s < 3 * 3600;
      const bool race = s >= 3600 && s < 3 * 3600;
      if (sport_step(t, race ? SportUp::F1 : SportUp::NONE, game, now, five))
        up_changes++;
      if (t.up == SportUp::F1)
        race_ms += 1000;
    }
    CHECK(race_ms == 60u * 60u * 1000u);
    CHECK(up_changes == 24);
  }
}

static void test_reshow() {
  // Scoreboard picked again while F1 is up: the board's page is on the
  // screen, so F1's page goes back up
  CHECK(sport_reshow(SportUp::F1, true, true));
  CHECK(sport_reshow(SportUp::GOLF, true, true));
  CHECK(sport_reshow(SportUp::UFC, true, true));
  // F1's own page still up: nothing to do
  CHECK(!sport_reshow(SportUp::F1, true, false));
  // The game's turn: the board's page is meant to be up
  CHECK(!sport_reshow(SportUp::NONE, true, true));
  // Showing on another page (Clock, Effects, a page After the game put
  // up): it keeps the screen
  CHECK(!sport_reshow(SportUp::F1, false, true));
  CHECK(!sport_reshow(SportUp::F1, false, false));
  // Driven through a turn: F1 up, then the select puts the board's page
  // back with nothing about the turn changed (sport_step says no change)
  SportTurn t;
  CHECK(sport_step(t, SportUp::F1, false, 1000, 300000));
  CHECK(!sport_step(t, SportUp::F1, false, 1500, 300000));
  CHECK(sport_reshow(t.up, true, true));
}

static void test_golf_gate() {
  // A followed golfer's tour during a team's live game, the Golf page down:
  // only with the ticker's gap (6 s) to go before the board's next read
  CHECK(!golf_read_may_start(false, false, false, 0));
  CHECK(!golf_read_may_start(false, false, false, 5999));
  CHECK(golf_read_may_start(false, false, false, 6000));
  CHECK(golf_read_may_start(false, false, false, 60000));
  // The board's own read goes first (side_wait), or a picked page or a
  // dark screen: no read off the board's gap
  CHECK(!golf_read_may_start(false, false, true, 60000));
  CHECK(!golf_read_may_start(false, true, false, 60000));
  // The Golf page's own rule lets it read
  CHECK(golf_read_may_start(true, false, false, 0));
  CHECK(golf_read_may_start(true, true, false, 0));
  // Stopped once the board's read is due, not before
  // golf_read_stop(decided, board_in_ms, page_read, cut_before, arriving),
  // called on each loop while a tour read runs
  {
    // The answer arriving when the board's read comes due: stopped, once
    bool d = false;
    CHECK(!golf_read_stop(d, 3000, false, false, true));
    CHECK(!golf_read_stop(d, 1, false, false, true));
    CHECK(golf_read_stop(d, 0, false, false, true));
    CHECK(!golf_read_stop(d, 0, false, false, true));
  }
  {
    // A server 12 s to its first byte, the board's read due at 9 s: the read
    // already holds the board, so it is not stopped when its answer starts
    // at 12 s, and is kept
    bool d = false;
    CHECK(!golf_read_stop(d, 0, false, false, false));
    CHECK(!golf_read_stop(d, 0, false, false, true));
  }
  {
    // The try after a stopped one runs to its end, even past the board's read
    bool d = false;
    CHECK(!golf_read_stop(d, 0, false, true, true));
  }
  {
    // The Golf page's own reads are never stopped for the board
    bool d = false;
    CHECK(!golf_read_stop(d, 0, true, false, true));
  }
  // A live game on a 10 s poll: the read may start from 10 s to 6 s before
  // the next poll, so it has at least 6 s before it is stopped
  uint32_t open_ms = 0;
  for (uint32_t ms = 0; ms < 10000; ms += 100)
    if (golf_read_may_start(false, false, false, 10000 - ms))
      open_ms += 100;
  CHECK(open_ms == 4100);
}

static void test_turn_length() {
  // Switch every from 5 seconds up: a turn is never under 30 seconds
  CHECK(sport_turn_ms(5) == 30000);
  CHECK(sport_turn_ms(30) == 30000);
  CHECK(sport_turn_ms(45) == 45000);
  CHECK(sport_turn_ms(300) == 300000);
}

static void test_reads() {
  // A picked page or a dark screen: no board read is waiting, go now
  CHECK(sport_read_may_start(true, false, 0));
  CHECK(sport_read_may_start(true, true, 0));
  // A team's live game: the quiet is the time to the board's next poll.
  // Right after a 10 s poll there is room; with under 6 s left there isn't.
  CHECK(sport_read_may_start(false, false, 9000));
  CHECK(sport_read_may_start(false, false, kStripGapMs));
  CHECK(!sport_read_may_start(false, false, kStripGapMs - 1));
  CHECK(!sport_read_may_start(false, false, 0));
  // The weather's 25 s gap is not needed: 10 s is enough
  CHECK(kStripGapMs < 10000);
  // The board's reads go first after a settings change, whatever the gap
  CHECK(!sport_read_may_start(false, true, 60000));
  // No game near: a long quiet still lets it go
  CHECK(sport_read_may_start(false, false, 0xFFFFFFFFu));

  // UFC up again: the wait goes only when the page was down longer than it
  CHECK(ufc_up_clears_fail(false, 1000, 61000, 40000));   // down 60 s, wait 40 s
  CHECK(!ufc_up_clears_fail(false, 1000, 31000, 40000));  // down 30 s, wait 40 s
  CHECK(ufc_up_clears_fail(false, 1000, 41000, 40000));   // down exactly the wait
  // ESPN refused reads: that wait stands, however long the page was down
  CHECK(!ufc_up_clears_fail(true, 1000, 3600000, 40000));
  // Never up before (reads came from following the fighter): it stands
  CHECK(!ufc_up_clears_fail(false, 0, 3600000, 40000));
  // millis() wrapped while the page was down
  CHECK(ufc_up_clears_fail(false, 0xFFFFF000u, 60000, 40000));
}

static void test_card_turns() {
  // The Scoreboard's own page up: every card has its turns
  CHECK(card_turns(Showing::BOARD, SportUp::NONE, false) == CardTurns::ALL);
  // A sport's page or two or four games up in its place: none
  for (SportUp up : {SportUp::F1, SportUp::GOLF, SportUp::UFC, SportUp::GAMES})
    for (bool fx : {false, true})
      CHECK(card_turns(Showing::BOARD, up, fx) == CardTurns::NONE);
  // A page somebody picked: none
  CHECK(card_turns(Showing::PICKED, SportUp::NONE, false) == CardTurns::NONE);
  CHECK(card_turns(Showing::PICKED, SportUp::NONE, true) == CardTurns::NONE);
  // After the game's Flights, Weather or Smart board: none. Its effect: the
  // message card, while the effect is up and once it has stepped aside.
  CHECK(card_turns(Showing::AUTO, SportUp::NONE, false) == CardTurns::NONE);
  CHECK(card_turns(Showing::AUTO, SportUp::NONE, true) == CardTurns::MESSAGE);
  CHECK(card_turns(Showing::BOARD, SportUp::NONE, true) == CardTurns::MESSAGE);
}

// A message card of twelve entries, four a turn, every 2 minutes, and three
// pictures, every 3 minutes, on the component's 250 ms tick with its gates.
struct Cards {
  uint32_t now{0}, msg_since{0}, pic_since{0}, msg_pos{0};
  bool msg_up{false}, pic_up{false};
  int msg_turns{0}, pic_turns{0}, pic_last{-1};
  uint32_t first{99};  // the entry the last message turn began at
  PicInfo slots[kPicSlots]{};

  Cards() {
    for (int i = 0; i < 3; i++)
      slots[i].kind = (uint8_t) PicKind::PNG;
  }
  void run(uint32_t ms, Showing showing, SportUp up, bool fx) {
    for (const uint32_t end = now + ms; now < end; now += 250) {
      const CardTurns t = card_turns(showing, up, fx);
      switch (msg_turn(true, t != CardTurns::NONE && !pic_up && now - pic_since >= kMsgPageMs, msg_up,
                       now - msg_since, 2, kMsgPageMs)) {
        case MsgTurn::SHOW: {
          const MsgPage page = msg_next_page(msg_pos, 0, 12, true, false, 4);
          first = page.first;
          msg_pos = page.next;
          msg_turns++;
          msg_up = true;
          msg_since = now;
          break;
        }
        case MsgTurn::HIDE:
          msg_up = false;
          msg_since = now;
          break;
        default:
          break;
      }
      switch (msg_turn(true, t == CardTurns::ALL && !msg_up && now - msg_since >= kMsgPageMs, pic_up,
                       now - pic_since, kPicEveryMin, 10000)) {
        case MsgTurn::SHOW:
          pic_last = pic_next_slot(slots, pic_last);
          pic_turns++;
          pic_up = true;
          pic_since = now;
          break;
        case MsgTurn::HIDE:
          pic_up = false;
          pic_since = now;
          break;
        default:
          break;
      }
    }
  }
};

static const uint32_t kMin = 60000;

static void test_cards_wait() {
  // Two and a half minutes of board: the message's first turn, entries 0 to 3
  Cards c;
  c.run(150000, Showing::BOARD, SportUp::NONE, false);
  CHECK(c.msg_turns == 1 && c.first == 0 && c.msg_pos == 4 && !c.msg_up);
  CHECK(c.pic_turns == 0);
  // A picture added now is up next: slot 3, after the three there
  c.slots[3].kind = (uint8_t) PicKind::PNG;
  c.pic_last = 2;
  c.pic_since = c.now - kPicEveryMin * kMin;

  // Four hours of golf use up neither, nor do a race, a bout or the games
  for (SportUp up : {SportUp::GOLF, SportUp::F1, SportUp::UFC, SportUp::GAMES}) {
    c.run(240 * kMin, Showing::BOARD, up, false);
    CHECK(c.msg_turns == 1 && c.msg_pos == 4 && !c.msg_up);
    CHECK(c.pic_turns == 0 && c.pic_last == 2 && !c.pic_up);
  }
  // Nor does a night of Flights, the Weather page or the Smart board
  c.run(600 * kMin, Showing::AUTO, SportUp::NONE, false);
  CHECK(c.msg_turns == 1 && c.msg_pos == 4 && c.pic_turns == 0 && c.pic_last == 2);

  // The board back: within a minute the message carries on at entry 4 and
  // the new picture has its first showing
  c.run(kMin, Showing::BOARD, SportUp::NONE, false);
  CHECK(c.msg_turns == 2 && c.first == 4 && c.msg_pos == 8);
  CHECK(c.pic_turns == 1 && c.pic_last == 3);

  // An effect between games: the message has its turns, one every 2 minutes
  // and 10 seconds, so nine in 20 minutes at most; the pictures wait
  const int turns = c.msg_turns;
  c.run(20 * kMin, Showing::AUTO, SportUp::NONE, true);
  CHECK(c.msg_turns >= turns + 8 && c.msg_turns <= turns + 10);
  CHECK(c.pic_turns == 1 && c.pic_last == 3);

  // A card up as the sport comes up goes down with the board
  Cards d;
  d.run(2 * kMin + 1000, Showing::BOARD, SportUp::NONE, false);
  CHECK(d.msg_up && d.msg_pos == 4);
  d.run(1000, Showing::BOARD, SportUp::GOLF, false);
  CHECK(!d.msg_up && d.msg_pos == 4);
}

int main() {
  test_turn_length();
  test_f1();
  test_golf();
  test_ufc();
  test_live_chips();
  test_by_chips();
  test_want();
  test_step();
  test_reads();
  test_reshow();
  test_golf_gate();
  test_card_turns();
  test_cards_wait();
  printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
