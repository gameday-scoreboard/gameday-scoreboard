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
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "best_game.h"
#include "favorites.h"
#include "golf_page.h"
#include "live_sports.h"
#include "message.h"
#include "picture.h"
#include "racing_board.h"
#include "rotation.h"
#include "sport_turn.h"
#include "ufc_moment.h"
#include "win_turn.h"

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
  // but its result alone doesn't hold off After the game: only a session
  // running, or about to start
  CHECK(!f1_holds(weekend(F1Kind::RACE, F1State::POST, kNow - 6000), kNow, true));
  CHECK(f1_holds(weekend(F1Kind::RACE, F1State::IN, kNow - 6000), kNow, true));
  CHECK(f1_holds(weekend(F1Kind::RACE, F1State::PRE, kNow + 60), kNow, true));
  CHECK(!f1_holds(weekend(F1Kind::RACE, F1State::IN, kNow - 6000), kNow, false));
  CHECK(!f1_holds(weekend(F1Kind::PRACTICE, F1State::IN, kNow - 600), kNow, true));
  CHECK(!f1_holds(F1Weekend{}, kNow, true));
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

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// Recorded documents, each with a golfer who has a score in the round and is
// still in the tournament. Each brings the page up (using/golf.md). Only the
// PGA Tour's lists the holes played, so only its golfer wakes the panel and
// brightens a dimmed night, as using/brightness-and-clock.md says. The LPGA's
// and the DP World Tour's were recorded after play ended for the day, so the
// round is set live by hand.
static void test_golf_tours() {
  const struct {
    const char *path;
    League league;
    uint32_t id;
    bool holes;
  } tours[] = {
      {"fixtures/scoreboard_pga_20261106.json", League::PGA, 5077389, true},
      {"fixtures/scoreboard_lpga_20261106.json", League::LPGA, 10484, false},
      {"fixtures/scoreboard_eur_20261106.json", League::EUR, 5553, false},
  };
  for (const auto &t : tours) {
    GolfBoard b;
    std::string json = slurp(t.path);
    CHECK(parse_golf(json, t.league, &t.id, 1, b));
    if (!t.holes) {
      CHECK(!b.round_live && !golf_on_for(b));  // between rounds, as recorded
      b.round_live = true;
    }
    bool found = false;
    for (const GolfRow &r : b.rows)
      found = found || (r.favorite && r.id == t.id && r.gone == GolfGone::NO && r.today[0] != '\0');
    CHECK(found);
    CHECK(golf_lists_holes(b) == t.holes);
    CHECK(golf_on_for(b));
    CHECK(golf_on_course(b) == t.holes);
    // The same round with them cut or out, not followed, or in a playoff
    // that may not be theirs
    for (int off = 0; off < 4; off++) {
      GolfBoard c = b;
      for (GolfRow &r : c.rows) {
        if (off == 0 && r.favorite)
          r.gone = GolfGone::CUT;
        if (off == 1 && r.favorite)
          r.gone = GolfGone::LEFT;
        if (off == 2)
          r.favorite = false;
      }
      c.playoff = off == 3;
      CHECK(golf_on_for(c) == (off == 3 && t.holes));
      CHECK(golf_on_course(c) == (off == 3 && t.holes));
    }
  }
}

// The page's answer for each of ids followed alone, "1" for up.
static std::string golf_up_for(const std::string &json, League league, const std::vector<uint32_t> &ids) {
  std::string up;
  for (const uint32_t id : ids) {
    GolfBoard b;
    std::string doc = json;
    CHECK(parse_golf(doc, league, &id, 1, b));
    bool found = false;
    for (const GolfRow &r : b.rows)
      found = found || (r.favorite && r.id == id);
    CHECK(found);
    // The night brightness and Turn on for the game go the same way
    CHECK(golf_on_course(b) == golf_on_for(b));
    up += golf_on_for(b) ? '1' : '0';
  }
  return up;
}

static int replace_all(std::string &s, const std::string &from, const std::string &to) {
  int n = 0;
  for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size()), n++)
    s.replace(at, from.size(), to);
  return n;
}

// A playoff brings the page up for a followed golfer who is in it. The RSM
// Classic's, recorded while it was played: Li, Penge, Greyserman and
// Thorbjornsen, tied at -16. Not for Koivun (5th), Dumont de Chassart (8th) or
// Koepka, who isn't in the top ten.
static void test_golf_playoff() {
  const std::vector<uint32_t> ids = {9221, 4585549, 11101, 4425904, 5215013, 5076011, 6798};
  const std::string on = slurp("fixtures/scoreboard_pga_20261123_playoff.json");
  CHECK(golf_up_for(on, League::PGA, ids) == "1111000");
  // Before it, with round 4 complete, and after Penge has won it
  CHECK(golf_up_for(slurp("fixtures/scoreboard_pga_20261123_r4_done.json"), League::PGA, ids) == "0000000");
  CHECK(golf_up_for(slurp("fixtures/scoreboard_pga_20261123_final.json"), League::PGA, ids) == "0000000");
  // No line for the playoff's round: the golfers tied for first
  std::string bare = on;
  CHECK(replace_all(bare, "\"-\",\"period\":5", "\"-\",\"period\":402") == 4);
  CHECK(golf_up_for(bare, League::PGA, ids) == "1111000");
  // Tied for first without a line for it, while the others have theirs: out
  std::string three = on;
  const std::string line = "\"-\",\"period\":5";
  three.replace(three.find(line), line.size(), "\"-\",\"period\":402");
  CHECK(golf_up_for(three, League::PGA, ids) == "0111000");
  // Round 4 still the current one, with a line for everybody
  std::string early = on;
  CHECK(replace_all(early, "\"status\":{\"period\":5", "\"status\":{\"period\":4") == 1);
  CHECK(golf_up_for(early, League::PGA, ids) == "1111000");
  // Stopped for the night or for weather: only the round's state goes to
  // post, the tournament's stays in
  std::string stopped = on;
  const std::string live = "\"state\":\"in\"";
  stopped.replace(stopped.find(live), live.size(), "\"state\":\"post\"");
  GolfBoard night;
  std::string doc = stopped;
  CHECK(parse_golf(doc, League::PGA, ids.data(), 1, night));
  CHECK(night.state == GolfState::IN && !night.round_live);
  CHECK(golf_up_for(stopped, League::PGA, ids) == "0000000");

  // The DP World Tour lists no holes in any round. The Omega European
  // Masters' final, wound back to its playoff: Lawrence and Casey at -18, not
  // Hall, third at -17.
  std::string eur = slurp("fixtures/scoreboard_eur_20260906_final.json");
  CHECK(golf_up_for(eur, League::EUR, {9240, 72, 4589438}) == "000");
  CHECK(replace_all(eur, "\"state\":\"post\"", "\"state\":\"in\"") > 0);
  CHECK(replace_all(eur, "\"Complete\"", "\"Playoff - In Progress\"") == 1);
  CHECK(golf_up_for(eur, League::EUR, {9240, 72, 4589438}) == "110");
}

// The FM Championship's recorded last round, wound back to being played: the
// page for the leader, not for a golfer 13 over who missed the cut.
static void test_golf_lpga_cut() {
  std::string json = slurp("fixtures/scoreboard_lpga_20260830_final.json");
  const std::string over = "\"state\":\"post\"";
  int n = 0;
  for (size_t at = json.find(over); at != std::string::npos; at = json.find(over, at), n++)
    json.replace(at, over.size(), "\"state\":\"in\"");
  CHECK(n > 0);
  for (const uint32_t id : {4592235u, 5406111u}) {
    GolfBoard b;
    CHECK(parse_golf(json, League::LPGA, &id, 1, b));
    CHECK(b.round_live && b.round == 4);
    const bool leads = id == 4592235u;
    bool found = false;
    for (const GolfRow &r : b.rows)
      found = found || (r.favorite && r.id == id && r.gone == (leads ? GolfGone::NO : GolfGone::CUT));
    CHECK(found);
    CHECK(golf_on_for(b) == leads);
    CHECK(!golf_on_course(b));
  }
}

// The PGA Tour before anybody has finished a hole of round 1 lists none
// either, and still waits for the followed golfer's first. An LPGA document
// that starts to list holes goes by them.
static void test_golf_no_holes_yet() {
  GolfBoard b = golf_board(true, true, 0, GolfGone::NO);
  b.rows[0].thru = 0;
  CHECK(golf_lists_holes(b) && !golf_on_for(b));
  b.league = League::LPGA;
  CHECK(!golf_lists_holes(b) && golf_on_for(b) && !golf_on_course(b));
  b.rows[0].thru = 3;
  CHECK(golf_lists_holes(b) && !golf_on_for(b));
  b.rows[1].thru = 1;
  CHECK(golf_on_for(b) && golf_on_course(b));
  b.rows[1].thru = 18;
  CHECK(!golf_on_for(b));
}

// A dimmed night: bright while a golfer is seen on the course and for the
// films after their 18th, never for a round that lists no holes or its films.
static void test_golf_brightens() {
  CHECK(golf_brightens(true, false, false));
  CHECK(golf_brightens(true, true, true));
  CHECK(golf_brightens(false, true, true));
  CHECK(!golf_brightens(false, true, false));
  CHECK(!golf_brightens(false, false, true));
  CHECK(!golf_brightens(false, false, false));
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
  // A shorter one takes over from the one up
  CHECK(sport_want(SportUp::GOLF, true, true, true) == SportUp::UFC);
  CHECK(sport_want(SportUp::GOLF, true, true, false) == SportUp::F1);
  CHECK(sport_want(SportUp::F1, true, true, true) == SportUp::UFC);
  // A longer one never does
  CHECK(sport_want(SportUp::UFC, true, true, true) == SportUp::UFC);
  CHECK(sport_want(SportUp::F1, true, true, false) == SportUp::F1);
  // The one up is over
  CHECK(sport_want(SportUp::F1, false, true, true) == SportUp::UFC);
  CHECK(sport_want(SportUp::UFC, false, true, false) == SportUp::GOLF);
}

// A golf round is up when a followed fighter walks out, then a race starts
// during the bout: the bout has the screen to its end, then the race, then the
// round is back. No game of the owner's is live.
static void test_shorter_takes_over() {
  SportTurn t;
  uint32_t bout_ms = 0, race_ms = 0, golf_ms = 0, changes = 0;
  for (uint32_t s = 0; s < 3 * 3600; s++) {
    const uint32_t min = s / 60;
    const bool bout = min >= 30 && min < 50, race = min >= 40 && min < 140;
    if (sport_step(t, sport_want(t.up, race, true, bout), false, s * 1000, 60000))
      changes++;
    bout_ms += t.up == SportUp::UFC ? 1000 : 0;
    race_ms += t.up == SportUp::F1 ? 1000 : 0;
    golf_ms += t.up == SportUp::GOLF ? 1000 : 0;
  }
  CHECK(bout_ms == 20u * 60000u);
  CHECK(race_ms == 90u * 60000u);
  CHECK(golf_ms == 70u * 60000u);
  CHECK(changes == 4u);
  CHECK(t.up == SportUp::GOLF);

  // A golf film on the screen plays out before the bout takes over
  SportTurn film;
  film.up = SportUp::GOLF;
  CHECK(!sport_step(film, sport_want(film.up, false, true, true), false, 1000, 60000, true));
  CHECK(film.up == SportUp::GOLF);
  CHECK(sport_step(film, sport_want(film.up, false, true, true), false, 5000, 60000, false));
  CHECK(film.up == SportUp::UFC);
}

// A race's result stays up for hours, but a golf round being played comes
// first: from the race that just ended, and with the round up already.
static void test_result_yields_to_golf() {
  const F1Weekend over = weekend(F1Kind::RACE, F1State::POST, kNow - 6000);
  const F1Weekend on = weekend(F1Kind::RACE, F1State::IN, kNow - 6000);
  const F1Weekend soon = weekend(F1Kind::RACE, F1State::PRE, kNow + 60);
  const auto want = [](SportUp cur, const F1Weekend &w, bool golf) {
    return sport_want(cur, f1_wants(w, kNow, true, golf), golf, false);
  };
  CHECK(want(SportUp::F1, over, true) == SportUp::GOLF);
  CHECK(want(SportUp::GOLF, over, true) == SportUp::GOLF);
  CHECK(want(SportUp::NONE, over, true) == SportUp::GOLF);
  // Running or about to start, it takes the screen from the round
  CHECK(want(SportUp::GOLF, on, true) == SportUp::F1);
  CHECK(want(SportUp::GOLF, soon, true) == SportUp::F1);
  // With no round on the result stays, and comes back after one
  CHECK(want(SportUp::F1, over, false) == SportUp::F1);
  CHECK(want(SportUp::GOLF, over, false) == SportUp::F1);
  CHECK(!f1_wants(on, kNow, false, true) && !f1_wants(on, kNow, false, false));
}

// Two racing series with a race on one day.
static void test_boards() {
  constexpr BoardOn NO = BoardOn::NO, OVER = BoardOn::OVER, RACE = BoardOn::RACE;
  constexpr uint32_t DONE = kBoardRunMs, MID = kBoardRunMs - 1;
  auto turn = [](BoardOn a, BoardOn b, uint32_t away_a, uint32_t away_b, uint32_t run_a, uint32_t run_b, int cur) {
    const BoardOn on[2] = {a, b};
    const uint32_t away[2] = {away_a, away_b}, run[2] = {run_a, run_b};
    return board_turn(on, away, run, 2, cur);
  };
  CHECK(turn(NO, NO, 0, 0, 0, 0, -1) == -1);
  CHECK(turn(NO, NO, 0, 0, 0, MID, 1) == -1);  // the one up has ended
  CHECK(turn(NO, RACE, UINT32_MAX, 0, 0, 0, -1) == 1);
  // A race goes before a result that has been shown, once that one's run is out
  CHECK(turn(OVER, RACE, UINT32_MAX, 0, 0, 0, -1) == 1);
  CHECK(turn(RACE, OVER, 5000, 0, DONE, MID, 1) == 1);
  CHECK(turn(RACE, OVER, 5000, 0, DONE, DONE, 1) == 0);
  for (BoardOn on : {OVER, RACE}) {
    // Two alike: the one up keeps the page for its run, then the other
    CHECK(turn(on, on, 0, UINT32_MAX, 0, 0, 0) == 0);
    CHECK(turn(on, on, 0, UINT32_MAX, MID, 0, 0) == 0);
    CHECK(turn(on, on, 0, UINT32_MAX, DONE, 0, 0) == 1);
    CHECK(turn(on, on, 45000, 0, DONE, DONE, 1) == 0);
    // After a game's turn: the one it cut short, else the one away longer
    CHECK(turn(on, on, 60000, 75000, MID, DONE, -1) == 0);
    CHECK(turn(on, on, 75000, 60000, DONE, 1, -1) == 1);
    CHECK(turn(on, on, 60000, 15000, DONE, DONE, -1) == 0);
    CHECK(turn(on, on, 15000, 60000, DONE, DONE, -1) == 1);
  }
  CHECK(turn(NO, RACE, 0, 60000, MID, DONE, -1) == 1);          // cut short, but over now
  CHECK(turn(RACE, NO, 0, UINT32_MAX, 10 * DONE, 0, 0) == 0);  // alone, it stays
  CHECK(board_turn(nullptr, nullptr, nullptr, 0, -1) == -1);

  // What each has on: a result counts as over once it has had its run
  F1Weekend w = weekend(F1Kind::RACE, F1State::PRE, kNow + 60);
  CHECK(board_on_for(w, 0, kNow, false) == NO);
  CHECK(board_on_for(w, 0, kNow, true) == RACE);
  w = weekend(F1Kind::RACE, F1State::POST, kNow - 6000);
  CHECK(board_on_for(w, 0, kNow, true) == RACE);
  CHECK(board_on_for(w, 2, kNow, true) == RACE);  // the race before was shown
  CHECK(board_on_for(w, 1, kNow, true) == OVER);
  CHECK(board_on_for(w, 1, kNow + 86400, true) == NO);
  // With a golf round on, only a race about to start or under way
  CHECK(board_on_for(w, 0, kNow, true, true) == NO && board_on_for(w, 1, kNow, true, true) == NO);
  w = weekend(F1Kind::RACE, F1State::IN, kNow - 6000);
  CHECK(board_on_for(w, 0, kNow, true, true) == RACE);
}

#if RACING_BOARDS()
// Two races under way from the start, `first` ending `end` in and the other an
// hour later, a frame at a time as the panel goes: a round is read only with
// the page up, a minute after the last and `read_ms` in the reading. The
// scoreboard, read apart from it, has a race over `late` after it is. Then the
// points are read, with the page up, and the first `miss` reads fail. With
// game, a live game of the owner's takes turns with them, Switch every sw_s.
static void test_result_shown(int first, uint32_t end, uint32_t read_ms, uint32_t late, int miss, bool game,
                              int sw_s) {
  // The second is whichever series comes next: a build has only as many as are on
  constexpr SportUp kUp[2] = {SportUp::NASCAR, (SportUp) ((int) SportUp::NASCAR + 1)};
  constexpr uint32_t kFrame = 100, kHour = 3600000, kRetry = 30000;
  F1Weekend w[2] = {weekend(F1Kind::RACE, F1State::IN, kNow - 3600), weekend(F1Kind::RACE, F1State::IN, kNow - 3600)};
  w[0].series = w[1].series = kBoardSeries[0];
  static F1Race r[2];
  r[0] = r[1] = {};
  BoardClock clock[2];
  SportTurn turn;
  uint32_t asked[2] = {}, got[2] = {}, raced[2] = {}, result[2] = {}, full[2] = {}, early = 0;
  RacingId points_race[2] = {};
  uint32_t points_asked[2] = {}, points_wait[2] = {}, points_drawn[2] = {};
  int missed[2] = {};
  int was = -1;
  for (uint32_t t = kFrame; t < end + 2 * kHour; t += kFrame) {
    const F1State really[2] = {t >= end + (first == 0 ? 0 : kHour) ? F1State::POST : F1State::IN,
                               t >= end + (first == 1 ? 0 : kHour) ? F1State::POST : F1State::IN};
    if (t == end + late)
      w[first].s[0].state = F1State::POST;
    if (t == end + kHour + late)
      w[1 - first].s[0].state = F1State::POST;
    const auto at = [&turn, &kUp] { return turn.up == kUp[0] ? 0 : turn.up == kUp[1] ? 1 : -1; };
    if (t % 500 == 0) {
      BoardOn on[2];
      uint32_t away[2], run[2];
      for (int i = 0; i < 2; i++) {
        on[i] = board_on_for(w[i], clock[i].shown, kNow + t / 1000, true);
        away[i] = clock[i].drawn_ms == 0 ? UINT32_MAX : t - clock[i].drawn_ms;
        run[i] = clock[i].run_ms;
      }
      const int next = board_turn(on, away, run, 2, at());
      CHECK(next >= 0);
      if (next < 0)
        return;
      if (next != at())
        clock[next].pick();
      sport_step(turn, sport_want(turn.up, false, false, false, kUp[next]), game, t, sport_turn_ms(sw_s));
    }
    const int up = at();
    for (int i = 0; i < 2; i++)
      if (asked[i] != 0 && t - asked[i] == read_ms) {
        got[i] = t;
        r[i].comp = 1;
        r[i].state = really[i];
      }
    for (int i = 0; i < 2; i++)
      if (points_asked[i] != 0 && t - points_asked[i] == read_ms) {
        points_asked[i] = 0;
        if (missed[i] < miss) {
          missed[i]++;
          points_wait[i] = t + kRetry;
        } else {
          points_race[i] = board_last_over(w[i]);
        }
      }
    if (up >= 0) {
      // Up again: at once, unless it was up a moment ago
      if (asked[up] == 0 || t - asked[up] >= 60000 || (up != was && t - got[up] >= 120000))
        asked[up] = t;
      const bool over = f1_over(w[up], 0, r[up], got[up]);
      if (over && board_points_old(w[up], points_race[up]) && points_asked[up] == 0 && t >= points_wait[up])
        points_asked[up] = t;
      const bool live = got[up] != 0, points = board_points_shown(w[up], points_race[up], live, over);
      const bool before = clock[up].shown == 0;
      const uint32_t turn_ms = clock[up].tick(t, live, over && points, r[up]);
      if (board_view(live, r[up].state, points, true, turn_ms) == BoardView::POINTS)
        points_drawn[up] += kFrame;
      // A turn cut short by a game goes on to the next once half of it was seen
      if (before && clock[up].shown != 0)
        CHECK(points_drawn[up] >= (game ? kBoardViewMs / 2 : kBoardViewMs));
      full[up] += over && t < end + kHour ? kFrame : 0;
      (r[up].state == F1State::POST ? result : raced)[up] += t < end + kHour ? kFrame : 0;
      if (t < end)
        early = std::max(early, raced[0] > raced[1] ? raced[0] - raced[1] : raced[1] - raced[0]);
    }
    was = up;
    // The result has gone by, all of it and the points with it, soon after the race
    if (t == end + late + 10 * 60000)
      CHECK(full[first] >= kBoardRunMs);
  }
  // Until then the two had the page alike, and the result had it once its points were in
  const uint32_t reading = read_ms + miss * (kRetry + read_ms);
  CHECK(early <= 2 * kBoardRunMs);
  CHECK(full[first] >= kBoardRunMs && full[first] <= reading + kBoardRunMs + 1000);
  CHECK(result[first] <= reading + (late > 0 ? 2 : 1) * kBoardRunMs + 1000);
  CHECK(result[1 - first] == 0 && raced[1 - first] > raced[first]);
  CHECK(clock[first].shown == 1 && clock[1 - first].shown == 1);  // and later the other's
}
#endif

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

// The panel's own loop for the tests below: the turn is looked at twice a
// second, a page draws ten times a second. Switch every is a minute.
constexpr uint32_t kTick = 500, kFrame = 100, kEvery = 60000;

// A team's win, read during the board's turn with a followed golfer's round
// on. The final ends the turns with the game, so the round is due the screen
// at once; "DAL WINS!" has it for its 10 seconds first.
static void test_win_keeps_board() {
  const uint32_t final_ms = 25000, win_ms = 10000;
  SportTurn t;
  uint32_t up_ms = 0;
  for (uint32_t now = 0; now <= 60000 && up_ms == 0; now += kTick) {
    const bool splash = now >= final_ms && now - final_ms < win_ms;
    if (sport_step(t, SportUp::GOLF, now < final_ms, now, kEvery, splash))
      up_ms = now;
  }
  CHECK(t.up == SportUp::GOLF);
  CHECK(up_ms == 35000);

  // A touchdown 5 seconds before the board's turn ends, 5 seconds long: the
  // round goes up as it ends, and still gets its whole minute
  SportTurn td;
  up_ms = 0;
  uint32_t down_ms = 0;
  for (uint32_t now = 0; now <= 180000 && down_ms == 0; now += kTick) {
    const bool splash = now >= 57000 && now - 57000 < 5000;
    if (sport_step(td, SportUp::GOLF, true, now, kEvery, splash))
      (td.up == SportUp::GOLF ? up_ms : down_ms) = now;
  }
  CHECK(up_ms == 62000);
  CHECK(down_ms == 122000);

  // With nothing playing the switch is on time, and the wait is over: the
  // next one gets its own 15 seconds
  SportTurn cap;
  CHECK(!sport_step(cap, SportUp::GOLF, true, 60000, kEvery, true));
  CHECK(!sport_step(cap, SportUp::GOLF, true, 74500, kEvery, true));
  CHECK(sport_step(cap, SportUp::GOLF, true, 75000, kEvery, true));  // never longer
  CHECK(cap.up == SportUp::GOLF && cap.since_ms == 75000);
  CHECK(!sport_step(cap, SportUp::GOLF, true, 135000, kEvery, true));
  CHECK(!sport_step(cap, SportUp::GOLF, true, 149500, kEvery, true));
  CHECK(sport_step(cap, SportUp::GOLF, true, 150000, kEvery, true));
  CHECK(cap.up == SportUp::NONE);

  // The switch stops being due while it waits (the game ends, so the round
  // keeps the screen): a later one starts its own wait
  SportTurn off;
  off.up = SportUp::GOLF;
  CHECK(!sport_step(off, SportUp::GOLF, true, 60000, kEvery, true));
  CHECK(!sport_step(off, SportUp::GOLF, false, 61000, kEvery, true));
  CHECK(!sport_step(off, SportUp::NONE, false, 90000, kEvery, true));
  CHECK(sport_step(off, SportUp::NONE, false, 105000, kEvery, true));

  // The wait runs over the wrap of millis()
  SportTurn wrap;
  wrap.since_ms = 0xFFFFFFFFu - 64999;
  CHECK(!sport_step(wrap, SportUp::GOLF, true, 0xFFFFFFFFu - 4999, kEvery, true));
  CHECK(!sport_step(wrap, SportUp::GOLF, true, 9999, kEvery, true));
  CHECK(sport_step(wrap, SportUp::GOLF, true, 10000, kEvery, true));
}

static CelebPlan a_win(const char *text, uint32_t ms = kCelebWinMs) {
  CelebPlan p;
  p.kind = CelebKind::WIN;
  p.text = text;
  p.duration_ms = ms;
  return p;
}

// The component's step (sport_up.cpp): the win first, then the turn.
struct WinRun {
  SportTurn t;
  WinTurns wins;
  bool games{false};
  std::string playing;  // the last win to go up
  SportUp page() const { return page_up(this->t.up, this->games, this->wins.on); }
  void tick(uint32_t now, SportUp want, bool team_live, bool busy = false, bool board = true) {
    CelebPlan win;
    if (this->wins.step(board, busy, now, win))
      this->playing = win.kind == CelebKind::NONE ? "plain" : win.text;
    const bool held = this->page() == SportUp::NONE && this->wins.holds(now);
    sport_step(this->t, want, team_live, now, kEvery, board && (busy || held || this->wins.on));
  }
};

// The team wins during a round's, a race's or a bout's turn: the final ends
// the turns, so without this the board never comes up again.
static void test_win_in_sports_turn() {
  for (const SportUp sport : {SportUp::GOLF, SportUp::F1, SportUp::UFC}) {
    WinRun r;
    uint32_t up_ms = 0, back_ms = 0;
    for (uint32_t now = 0; now <= 300000; now += kTick) {
      const uint32_t final_ms = 80000;
      if (now == final_ms) {
        CHECK(r.page() == sport);
        r.wins.add(a_win("DAL WINS!"), now);
      }
      r.tick(now, sport, now < final_ms);
      if (now >= final_ms && up_ms == 0 && r.page() == SportUp::NONE)
        up_ms = now;
      if (up_ms != 0 && back_ms == 0 && r.page() == sport)
        back_ms = now;
      if (back_ms != 0)
        CHECK(r.page() == sport);  // and the final doesn't come up after it
    }
    CHECK(r.playing == "DAL WINS!");
    CHECK(up_ms == 80000);
    CHECK(back_ms == 90000);
  }

  // A film, a podium or a bout's result on the screen plays out first, for 15
  // seconds at most
  WinRun film;
  film.t.up = SportUp::GOLF;
  film.wins.add(a_win("DAL WINS!"), 1000);
  film.tick(1000, SportUp::GOLF, false, true);
  film.tick(7000, SportUp::GOLF, false, true);
  CHECK(film.page() == SportUp::GOLF);
  film.tick(7500, SportUp::GOLF, false, false);
  CHECK(film.page() == SportUp::NONE);
  WinRun cap;
  cap.t.up = SportUp::UFC;
  cap.wins.add(a_win("DAL WINS!"), 1000);
  cap.tick(15500, SportUp::UFC, false, true);
  CHECK(cap.page() == SportUp::UFC);
  cap.tick(16000, SportUp::UFC, false, true);
  CHECK(cap.page() == SportUp::NONE);

  // The round ends under the win: the board has the screen after it
  WinRun done;
  done.t.up = SportUp::GOLF;
  done.wins.add(a_win("DAL WINS!"), 1000);
  for (uint32_t now = 1000; now <= 12000; now += kTick)
    done.tick(now, now < 5000 ? SportUp::GOLF : SportUp::NONE, false);
  CHECK(done.page() == SportUp::NONE && done.t.up == SportUp::NONE && !done.wins.on);
}

static GameSnapshot a_game(GameState state, int us, int them) {
  GameSnapshot g;
  g.valid = true;
  g.event_id = "401910011";
  g.sport = Sport::FOOTBALL;
  g.state = state;
  g.completed = state == GameState::POST;
  g.team_score = us;
  g.opp_score = them;
  return g;
}

// Which finals have nothing to celebrate, and so are shown plain.
static void test_plain_final() {
  const GameSnapshot live = a_game(GameState::IN, 7, 7);
  const auto plain = [&](int us, int them, bool followed = true, bool rival = false, bool off = false) {
    return plain_final(live, a_game(GameState::POST, us, them), followed, rival, off);
  };
  CHECK(plain(7, 14));
  CHECK(plain(7, 7));
  CHECK(!plain(14, 7));                       // a win has its own screen
  CHECK(plain(14, 7, true, false, true));     // but none with Celebrations off
  CHECK(!plain(7, 14, false));                // nobody's team on the board
  CHECK(!plain(7, 14, true, true));           // the other favorite won, and is celebrated
  CHECK(plain(7, 7, true, true));
  const GameSnapshot lost = a_game(GameState::POST, 7, 14);
  CHECK(!plain_final(lost, lost, true, false, false));  // it was over already
  CHECK(!plain_final(GameSnapshot{}, lost, true, false, false));
  CHECK(!plain_final(live, a_game(GameState::IN, 7, 14), true, false, false));
  GameSnapshot other = lost;
  other.event_id = "401910012";
  CHECK(!plain_final(live, other, true, false, false));
  GameSnapshot off = lost;
  off.completed = false;  // suspended
  CHECK(!plain_final(live, off, true, false, false));
}

// The team loses: the plain final has the board for ten seconds, whether the
// sport is up already or waits for the game to end.
static void test_loss_and_a_sport() {
  for (const SportUp sport : {SportUp::GOLF, SportUp::F1, SportUp::UFC}) {
    for (const uint32_t final_ms : {80000u, 30000u}) {  // in the sport's turn, in the board's
      WinRun r;
      uint32_t back_ms = 0;
      for (uint32_t now = 0; now <= 200000; now += kTick) {
        if (now >= final_ms) {  // the final is drawn again and again, and counts once
          if (now == final_ms)
            CHECK(r.page() == (final_ms == 80000 ? sport : SportUp::NONE));
          r.wins.add_plain(11, r.t.up, false, now);
        }
        r.tick(now, sport, now < final_ms);
        if (now >= final_ms && now < final_ms + 10000)
          CHECK(r.page() == SportUp::NONE);
        if (now >= final_ms + 10000 && back_ms == 0 && r.page() == sport)
          back_ms = now;
        if (back_ms != 0)
          CHECK(r.page() == sport);
      }
      CHECK(back_ms == final_ms + 10000);
      CHECK(r.playing == (final_ms == 80000 ? "plain" : ""));  // no celebration either way
    }
  }

  // With two or four games up and no sport's turn it stays in its own spot
  WinRun games;
  games.games = true;
  games.wins.add_plain(11, games.t.up, true, 1000);
  games.tick(1000, SportUp::NONE, true);
  CHECK(games.page() == SportUp::GAMES && !games.wins.holds(1000));

  // Another page picked on the panel ends the hold
  WinRun off;
  off.wins.add_plain(11, SportUp::NONE, false, 1000);
  CHECK(off.wins.holds(1000));
  off.tick(1500, SportUp::NONE, false, false, false);
  CHECK(!off.wins.holds(1500));

  // Over the wrap of millis()
  WinTurns wrap;
  wrap.add_plain(11, SportUp::NONE, false, 0xFFFFFFFFu - 4999);
  CHECK(wrap.holds(4999) && !wrap.holds(5000));
}

// A plain final comes with something else due at once: the turn of the other
// favorite's live game (Take turns) and a message card set to Whenever no game
// is on. Both wait until its ten seconds are up, on the board with a sport
// waiting, and in a sport's turn where a film holds the final back 5 s first.
static void test_final_and_what_is_due() {
  struct Case {
    SportUp up;
    uint32_t final_ms, film_ms, done_ms;
    int rotate_s;
    uint32_t next_ms, card_ms;
  };
  // next_ms: the other favorite's game waits for the final's fifteen seconds
  // too (kFinalFirstS), counted in whole seconds from second 29, and for the
  // final's own turn, a whole Switch every from its read. In the sport's turn
  // the final plays over the sport's page, which has the screen for its whole
  // minute, to 120: the final's turn on the board starts then, and ends with
  // After the final (60 s from its read) when that comes first. card_ms: once
  // the fifteen seconds are over and the board is up, though the final's turn
  // may have longer to go
  for (const Case &c : {Case{SportUp::NONE, 29500, 0, 39500, 5, 44000, 44000},
                        Case{SportUp::NONE, 29500, 0, 39500, 30, 59000, 44000},
                        Case{SportUp::UFC, 80000, 5000, 95000, 5, 125000, 120500},
                        Case{SportUp::UFC, 80000, 5000, 95000, 30, 140000, 120500}}) {
    WinRun r;
    FavRules rules;
    rules.alternate = true;
    rules.rotate_s = c.rotate_s;
    rules.release_s = 60;
    std::vector<FavGame> games(2);
    for (int i = 0; i < 2; i++) {
      games[i].valid = true;
      games[i].state = GameState::IN;
      games[i].event = 11 + i;
    }
    // The other game was due half a second after the final
    int64_t since = kNow + (c.final_ms + 500) / 1000 - c.rotate_s;
    // The turn stands still while a sport is over the board (fav_turn_since_)
    auto turn_so_far = [&](const SportTurn &t, uint32_t now) {
      return turn_since<int64_t>(since, sport_hid_ms(t, now) / 1000, kNow + now / 1000);
    };
    int shown = 0;
    uint32_t flip_ms = 0, card_ms = 0;
    bool card = false;
    for (uint32_t now = 0; now <= c.next_ms + 5000; now += kTick) {
      const GameState was = games[0].state;
      if (now == c.final_ms) {
        CHECK(r.page() == c.up);
        games[0].state = GameState::POST;
        games[0].final_epoch = kNow + now / 1000;
        r.wins.add_plain(11, r.t.up, false, now);
        CHECK(r.wins.keeps(11) && !r.wins.keeps(12));
      }
      // Read on every step: only the read that sees the end moves the turn
      since = fav_turn_after_read(since, games[0].state == GameState::POST && was != GameState::POST,
                                  kNow + now / 1000);
      if (now >= c.final_ms && flip_ms == 0 && !r.wins.keeps(11 + shown)) {
        shown = pick_favorite(games, kNow + now / 1000, rules, 0, turn_so_far(r.t, now), -1).index;
        if (shown == 1)
          flip_ms = now;
      }
      const bool cards = card_turns(Showing::BOARD, r.page(), false) == CardTurns::ALL;
      const bool between = now >= c.final_ms && cards && !r.wins.on && !r.wins.plain_up() &&
                           !(shown == 0 && fav_final_then_game(games[0], fav_locked(games[1], kNow + now / 1000, rules),
                                                               kNow + now / 1000, rules));
      if (msg_turn(true, between, card, now, 0, kMsgPageMs) == MsgTurn::SHOW && card_ms == 0) {
        card = true;
        card_ms = now;
      }
      r.wins.board_game(11 + shown);
      const int64_t so_far = turn_so_far(r.t, now);
      const bool hid = r.t.up != SportUp::NONE;
      r.tick(now, SportUp::UFC, true, now >= c.final_ms && now < c.final_ms + c.film_ms);
      if (hid && r.t.up == SportUp::NONE)
        since = so_far;  // sport_tick_
      if (now >= c.done_ms - 10000 && now < c.done_ms)
        CHECK(r.page() == SportUp::NONE);
    }
    // Only once the page's step has put up what comes next, and that step runs
    // after the picks here: a card before it would flash up in between
    CHECK(flip_ms == c.next_ms);
    // With that game right after the final, no card for the seconds in between
    CHECK(card_ms == c.card_ms);
  }

  // The owner picks another game: the last one's final has nothing left to show
  WinRun queued;
  queued.t.up = SportUp::GOLF;
  queued.wins.add(a_win("GB WINS!"), 1000);
  queued.wins.add_plain(11, SportUp::GOLF, false, 1000);
  queued.wins.board_game(11);
  CHECK(queued.wins.n == 2);
  queued.wins.board_game(12);
  CHECK(queued.wins.n == 1 && !queued.wins.plain_up());  // another favorite's win stays
  WinRun playing;
  playing.t.up = SportUp::GOLF;
  playing.wins.add_plain(11, SportUp::GOLF, false, 1000);
  playing.tick(1000, SportUp::GOLF, true);
  CHECK(playing.wins.plain_up() && !playing.wins.over(1500));
  playing.wins.board_game(12);
  CHECK(playing.wins.over(1500));
  WinTurns held;
  held.add_plain(11, SportUp::NONE, false, 1000);
  held.board_game(12);
  CHECK(!held.holds(1000));
  // but a win on the screen isn't cut off
  WinRun win;
  win.wins.add(a_win("GB WINS!"), 1000);
  win.tick(1000, SportUp::NONE, true);
  win.wins.board_game(12);
  CHECK(win.wins.on && !win.wins.over(1500) && !win.wins.plain_up());
}

// Live games on a favorite's game, two teams taking turns, and the favorite
// loses just before Switch every runs out. The read of the final asks for the
// next one when the switch is due, and a scan then finds this game over and
// puts another up.
static void test_final_and_a_scan() {
  struct Case {
    uint32_t switch_ms, final_ms, film_ms, scan_ms;
  };
  // Worked out by hand: a final on the board has 10 s from its read, one read
  // during a film 10 s from the film's end, or from 15 s in when that is longer
  for (const Case &c : {Case{60000, 57000, 0, 67000}, Case{60000, 57000, 8000, 75000}, Case{60000, 57000, 30000, 82000},
                        Case{5000, 4000, 0, 14000}}) {
    WinRun r;
    if (c.film_ms != 0)
      r.t.up = SportUp::GOLF;
    // The next read after the final's, held or not (POST_INTERVAL is a minute)
    uint32_t read_ms = c.final_ms + rotate_wait_ms(60000, c.final_ms, c.switch_ms, false, true, false);
    CHECK(read_ms == c.switch_ms);
    uint32_t scan_ms = 0, seen = 0;
    int shown = 11;
    for (uint32_t now = 0; now <= c.scan_ms + 5000; now += kTick) {
      if (now == c.final_ms)
        r.wins.add_plain(11, r.t.up, false, now);
      if (now >= read_ms && scan_ms == 0) {
        CHECK(rotate_due(now, c.switch_ms, false, true, false, false, false));
        if (r.wins.keeps(shown)) {
          read_ms = now + kTick;
        } else {
          scan_ms = now;
          shown = 12;
        }
      }
      r.wins.board_game(shown);
      r.tick(now, SportUp::GOLF, now < c.final_ms, now >= c.final_ms && now < c.final_ms + c.film_ms);
      if (now >= c.final_ms && r.page() == SportUp::NONE && shown == 11)
        seen += kTick;
    }
    CHECK(scan_ms == c.scan_ms + kTick);  // the step that takes the final down comes after the reads
    CHECK(seen == 10000);
  }
}

// A favorite wins with two or four games up, and a second one right after it.
static void test_win_over_games() {
  WinRun r;
  r.games = true;
  CHECK(r.page() == SportUp::GAMES);
  r.wins.add(a_win("DAL WINS!"), 1000);
  r.tick(1000, SportUp::NONE, true);
  CHECK(r.page() == SportUp::NONE && r.playing == "DAL WINS!");
  r.wins.add(a_win("KC WINS!"), 4000);
  r.tick(10500, SportUp::NONE, true);
  CHECK(r.playing == "DAL WINS!");
  CHECK(!r.wins.over(10999) && r.wins.over(11000));
  r.tick(11000, SportUp::NONE, true);  // the second goes up with nothing in between
  CHECK(r.page() == SportUp::NONE && r.playing == "KC WINS!");
  r.tick(20500, SportUp::NONE, true);
  CHECK(r.page() == SportUp::NONE);
  r.tick(21000, SportUp::NONE, true);
  CHECK(r.page() == SportUp::GAMES);  // the games come back

  // Off the Scoreboard or dark, nobody would see it: not kept for later
  r.wins.add(a_win("PHI WINS!"), 30000);
  r.tick(30000, SportUp::NONE, true, false, false);
  r.tick(30500, SportUp::NONE, true);
  CHECK(r.page() == SportUp::GAMES && r.playing == "KC WINS!");
  // Another page picked under a win ends it
  r.wins.add(a_win("PHI WINS!"), 31000);
  r.tick(31000, SportUp::NONE, true);
  CHECK(r.wins.on);
  r.tick(31500, SportUp::NONE, true, false, false);
  CHECK(!r.wins.on);

  // Celebrations off has no show, and a fifth win at once has no room
  WinTurns w;
  w.add(CelebPlan{}, 0);
  CHECK(w.n == 0);
  for (int i = 0; i < 6; i++)
    w.add(a_win("DAL WINS!"), 0);
  CHECK(w.n == 4);

  // Over the wrap of millis()
  WinRun wrap;
  wrap.games = true;
  wrap.wins.add(a_win("DAL WINS!"), 0xFFFFFFFFu - 4999);
  wrap.tick(0xFFFFFFFFu - 4999, SportUp::NONE, true);
  wrap.tick(4999, SportUp::NONE, true);
  CHECK(wrap.page() == SportUp::NONE);
  wrap.tick(5000, SportUp::NONE, true);
  CHECK(wrap.page() == SportUp::GAMES);
}

// The owner's list of screens goes on while a game is live (Games take over
// off), and the game ends 3 s before the Scoreboard's row does, in a bout's
// turn. The win, or a loss's plain final, has its ten seconds, then the list
// goes on (rotation_screen.cpp).
static void test_win_in_a_list() {
  for (const bool won : {true, false}) {
    RotStore st;
    rot_parse("Mine=scoreboard|60,weather|15", st);
    const RotList &l = st.list[0];
    CHECK(l.count == 2);
    RotPlay p;
    WinRun r;
    r.t.up = SportUp::UFC;
    uint32_t seen = 0, next_ms = 0;
    for (uint32_t now = kTick; now <= 90000 && next_ms == 0; now += kTick) {
      RotIn in;
      in.now = now;
      in.can = 3;
      in.hold = p.up && p.row == 0 && r.wins.showing();
      rot_step(l, p, in);
      const bool board = p.up && p.row == 0;
      if (now == 57000 && won)
        r.wins.add(a_win("DAL WINS!"), now);
      if (now >= 57000 && !won)
        r.wins.add_plain(11, SportUp::UFC, false, now);
      r.tick(now, SportUp::UFC, false, false, board);
      if (r.wins.on)
        seen += kTick;
      if (!board && now >= 57000)
        next_ms = now;
    }
    CHECK(r.playing == (won ? "DAL WINS!" : "plain"));
    CHECK(seen == 10000);
    CHECK(next_ms > 67000 && next_ms <= 71500);  // the row's last seconds come after it
  }
}

// A golf film that starts 4 seconds before Golf's turn ends plays to its end,
// and one found by the read that says the round is over plays too.
static GolfPagePick golf_shown(League l = League::PGA) {
  GolfPagePick p;
  p.show = GolfPageShow::BOARD;
  p.slot = golf_slot(l);
  return p;
}
static void test_film_ends_turn() {
  for (const bool round_over : {false, true}) {
    SportTurn t;
    t.up = SportUp::GOLF;
    GolfPageState ps;
    GolfPageIn in;
    in.moments = true;
    GolfFilmCue q;
    q.film = ::golf::Film::kEagle;
    q.dur = 9;
    q.at_ms = 56000;
    uint32_t down_ms = 0, played = 0;
    for (uint32_t now = kFrame; now <= 90000 && down_ms == 0; now += kFrame) {
      if (now == q.at_ms)
        golf_film_push(ps, q);
      const bool over = round_over && now >= q.at_ms;
      if (now % kTick == 0 &&
          sport_step(t, over ? SportUp::NONE : SportUp::GOLF, true, now, kEvery,
                     golf_film_on(ps, now, golf_shown())))
        down_ms = now;
      in.now_ms = now;
      if (down_ms == 0 && espn::detail::golf_film_direct(ps, in))
        played += kFrame;
    }
    CHECK(played == 9000);
    CHECK(down_ms == 65000);
  }
}

// The Golf page as the panel runs it (sport_tick_): the board read before
// over_ms has the followed golfer on 18, the one at over_ms has the round
// over, with these films found in it.
struct GolfNight {
  uint32_t over_ms{20000};
  uint32_t every{kEvery};
  uint32_t game_until{0};       // a team's game is live until then
  uint32_t bout_from{UINT32_MAX};  // a followed fighter's bout is on from then
  bool chip{false};             // Live games' Golf chip, not a followed golfer
  bool was_on{true};            // the round had Golf on before the read
  GolfPagePick pick{golf_shown()};
  SportTurn t;
  uint32_t up_ms{0}, down_ms{0}, bout_ms{0};       // the page's last changes
  uint32_t played[(int) ::golf::Film::kCount]{};  // ms of each film drawn

  void run(std::initializer_list<::golf::Film> films, uint32_t until_ms = 600000) {
    GolfPageState ps;
    GolfPageIn in;
    in.moments = true;
    bool golf_on = false;
    for (uint32_t now = kFrame; now <= until_ms; now += kFrame) {
      const bool over = now >= over_ms;
      if (now == over_ms)
        for (const ::golf::Film f : films) {
          GolfFilmCue q;
          q.film = f;
          q.dur = ::golf::film_duration(f);
          q.at_ms = now;
          golf_film_push(ps, q);
        }
      if (now % kTick == 0) {
        const GolfBoard b = golf_board(!over && was_on, !chip, over ? 18 : 17, GolfGone::NO);
        const bool bout = now >= bout_from;
        golf_on = golf_stays(chip ? golf_round_on(b) : golf_on_for(b), golf_on, golf_film_on(ps, now, pick), bout);
        const SportUp was = t.up;
        const bool busy = t.up == SportUp::GOLF && golf_film_on(ps, now, pick);
        if (sport_step(t, sport_want(t.up, false, golf_on, bout), now < game_until, now, every, busy)) {
          if (t.up == SportUp::GOLF)
            up_ms = now;
          if (was == SportUp::GOLF)
            down_ms = now;
          if (t.up == SportUp::UFC)
            bout_ms = now;
        }
      }
      in.now_ms = now;
      if (t.up == SportUp::GOLF && espn::detail::golf_film_direct(ps, in))
        played[(int) ps.film.film] += kFrame;
    }
  }
  uint32_t of(::golf::Film f) const { return played[(int) f]; }
};

// The read that ends a round is the one that finds the cut line, a playoff's
// winner and a birdie on 18: each plays to its end (golf_films.h: the cut line
// 7.5 s, the winner 12, a birdie 8.6, an eagle 7, a new leader 7), then the
// board comes back within a tick.
static void test_films_after_round() {
  using ::golf::Film;
  for (const bool chip : {false, true}) {
    // Friday: 23.1 seconds of films, more than a switch waits (15)
    GolfNight cut;
    cut.chip = chip;
    cut.run({Film::kBirdiePutt, Film::kEagle, Film::kCutLine});
    CHECK(cut.of(Film::kBirdiePutt) == 8600);
    CHECK(cut.of(Film::kEagle) == 7000);
    CHECK(cut.of(Film::kCutLine) == 7500);
    CHECK(cut.t.up == SportUp::NONE && cut.down_ms == 43500);

    // Sunday: the winner's trophy is 7.5 seconds into the second film
    GolfNight win;
    win.chip = chip;
    win.run({Film::kNewLeader, Film::kPlayoff});
    CHECK(win.of(Film::kNewLeader) == 7000);
    CHECK(win.of(Film::kPlayoff) == 12000);
    CHECK(win.t.up == SportUp::NONE && win.down_ms == 39000);

    // Found 20 seconds into a team's turn: it waits for Golf's, a minute in
    GolfNight turn;
    turn.chip = chip;
    turn.game_until = UINT32_MAX;
    turn.run({Film::kCutLine});
    CHECK(turn.of(Film::kCutLine) == 7500);
    CHECK(turn.up_ms == 60000);
    CHECK(turn.t.up == SportUp::NONE && turn.down_ms == 67500);
  }

  // The team's game ends at 0:40, still in its turn: the film goes up then
  GolfNight end;
  end.game_until = 40000;
  end.run({Film::kPlayoff});
  CHECK(end.up_ms == 40000 && end.of(Film::kPlayoff) == 12000);
  CHECK(end.t.up == SportUp::NONE && end.down_ms == 52000);

  // A 5 minute turn: the film is over 3 minutes old by then and is dropped,
  // and the page stays down
  GolfNight late;
  late.every = 300000;
  late.game_until = UINT32_MAX;
  late.run({Film::kCutLine});
  CHECK(late.up_ms == 0 && late.of(Film::kCutLine) == 0);

  // Golf wasn't on when the read came: nothing brings the page up
  GolfNight off;
  off.was_on = false;
  off.run({Film::kCutLine});
  CHECK(off.up_ms == 0 && off.of(Film::kCutLine) == 0);

  // Nor does a film from a tour the page doesn't show
  GolfNight other;
  other.game_until = UINT32_MAX;
  other.pick = golf_shown(League::LPGA);
  other.run({Film::kCutLine});
  CHECK(other.up_ms == 0);

  // A followed fighter walks out as the round ends: the bout waits the 15
  // seconds a switch does, not for every film
  GolfNight bout;
  bout.bout_from = 20000;
  bout.run({Film::kBirdiePutt, Film::kEagle, Film::kCutLine}, 60000);
  CHECK(bout.bout_ms == 35000 && bout.t.up == SportUp::UFC);
  CHECK(bout.of(Film::kBirdiePutt) == 8600);
}

// The chequered flag read in F1's last seconds: the podium has its 14
static void test_podium_ends_turn() {
  SportTurn t;
  t.up = SportUp::F1;
  F1Director d;
  F1Race r;
  F1Moment m;
  m.kind = F1MomentKind::FINISH;
  m.at_ms = 58000;
  uint32_t down_ms = 0, played = 0;
  for (uint32_t now = 250; now <= 90000 && down_ms == 0; now += 250) {
    if (now == m.at_ms)
      f1_push_moment(r, m);
    if (now % kTick == 0 && sport_step(t, SportUp::F1, true, now, kEvery, f1_moment_on(d, r, true, now)))
      down_ms = now;
    if (down_ms == 0) {
      f1_direct(d, r, 0, true, -1, now);
      played += d.playing.kind == F1MomentKind::FINISH ? 250 : 0;
    }
  }
  CHECK(played == 14000);
  CHECK(down_ms == 72000);
  // Moments off: one still in the queue holds nothing up
  F1Race off;
  f1_push_moment(off, m);
  CHECK(!f1_moment_on(F1Director{}, off, false, 58000));
}

// A followed fighter's knockout read during a team's turn, as the panel runs
// it: the UFC page draws only in its own turn. The result waits for that turn,
// however long Switch every is, and plays whole; the knockdown before it waits
// up to two minutes.
static void test_result_waits_for_page() {
  UfcFollow f;
  memset(&f, 0, sizeof f);
  f.fighter[0].id = 21;
  for (const uint32_t every : {60000u, 300000u, 1800000u}) {
    UfcCard c = ufc_card(UfcState::LIVE, 21);
    c.n = 3;  // one still to come, so this one is held 3 minutes
    c.bout[2].id = 503;
    SportTurn t;  // the board's turn began at 0
    UfcSplash s;
    UfcResult r;
    r.bout = 502;
    r.method = UfcMethod::KO;
    uint32_t held = 0, held_ms = 0, up_ms = 0, seen = 0, hidden = 0, down_ms = 0;
    const uint32_t ko_ms = 20000;
    for (uint32_t now = 0; now <= 2 * every + 60000 && down_ms == 0; now += kFrame) {
      if (now == ko_ms) {
        c.bout[1].state = UfcState::FINAL;
        c.bout[1].red.winner = true;
        held = 502;
        held_ms = now;
        CHECK(ufc_splash_due(s, c.bout[1], r));
        s.bout = 502;
        s.method = r.method;
        s.winner = 21;
        s.waiting = true;
      }
      const uint32_t h = ufc_still_held(c, held, held_ms, s, now) ? held : 0;
      const SportUp want = sport_want(t.up, false, false, ufc_on_for(c, f, h));
      const bool busy = t.up == SportUp::UFC && h == 502 && ufc_splash_on(s, 502, now);
      if (now % kTick == 0 && sport_step(t, want, true, now, every, busy))
        (t.up == SportUp::UFC ? up_ms : down_ms) = now;
      const bool due = s.bout == 502;
      if (t.up == SportUp::UFC && h == 502)
        ufc_splash_seen(s, now);
      if (due && !s.waiting && now - s.start_ms < ufc_splash_ms(s))
        (t.up == SportUp::UFC ? seen : hidden) += kFrame;
    }
    CHECK(up_ms == every);
    CHECK(seen == 10000);  // the word 2 s, the winner 8
    CHECK(hidden == 0);
    // Then the page goes: at its turn's end, or once the result has played
    // when that came after the bout's three minutes were up
    CHECK(down_ms == (every == 60000 ? 2 * every : every + 10000));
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

static void test_board_page_up() {
  CHECK(board_page_up(Showing::BOARD, SportUp::NONE));
  // Showing stays on Scoreboard with these up in the board's place
  for (SportUp up : {SportUp::F1, SportUp::GOLF, SportUp::UFC, SportUp::GAMES})
    CHECK(!board_page_up(Showing::BOARD, up));
  CHECK(!board_page_up(Showing::PICKED, SportUp::NONE));
  CHECK(!board_page_up(Showing::AUTO, SportUp::NONE));
  // Through a turn: the board's, Golf's, the board's again
  SportTurn t;
  CHECK(!sport_step(t, SportUp::GOLF, true, 59999, 60000));
  CHECK(board_page_up(Showing::BOARD, t.up));
  CHECK(sport_step(t, SportUp::GOLF, true, 60000, 60000));
  CHECK(!board_page_up(Showing::BOARD, t.up));
  CHECK(sport_step(t, SportUp::GOLF, true, 120000, 60000));
  CHECK(board_page_up(Showing::BOARD, t.up));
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

// How long before a sport Game-day wake turns the panel on.
static void test_wake_near() {
  // A race in 15 minutes with a lead of 15, not in 16. The same start, as a
  // team's kickoff is.
  const F1Weekend soon = weekend(F1Kind::RACE, F1State::PRE, kNow + 15 * 60);
  CHECK(f1_near(soon, kNow, 15, true));
  CHECK(!f1_near(soon, kNow - 60, 15, true));
  CHECK(!f1_near(soon, kNow, 15, false));
  CHECK(f1_near(weekend(F1Kind::QUALI, F1State::PRE, kNow + 600), kNow, 15, true));
  CHECK(!f1_near(weekend(F1Kind::PRACTICE, F1State::PRE, kNow + 600), kNow, 15, true));
  // From its start on it is f1_holds's, a late start too
  CHECK(!f1_near(weekend(F1Kind::RACE, F1State::PRE, kNow - 60), kNow, 15, true));
  CHECK(f1_holds(weekend(F1Kind::RACE, F1State::PRE, kNow - 60), kNow, true));
  CHECK(!f1_near(F1Weekend{}, kNow, 15, true));

  UfcFollow f;
  memset(&f, 0, sizeof f);
  f.fighter[0].id = 21;
  // The bout before theirs is over: theirs is next
  UfcCard c = ufc_card(UfcState::SCHEDULED, 21);
  c.bout[0].start = c.bout[1].start = kNow - 3600;
  CHECK(ufc_near(c, f, kNow, 15));
  // Still being fought: not yet. Somebody else's bout next: no.
  c.bout[0].state = UfcState::LIVE;
  CHECK(!ufc_near(c, f, kNow, 15));
  c.bout[0].state = UfcState::FINAL;
  c.bout[1].red.id = 23;
  CHECK(!ufc_near(c, f, kNow, 15));
  // The first bout of the night goes by the card's start
  c = ufc_card(UfcState::SCHEDULED, 21);
  c.bout[0].state = UfcState::CANCELED;
  c.bout[1].start = kNow + 15 * 60;
  CHECK(ufc_near(c, f, kNow, 15));
  CHECK(!ufc_near(c, f, kNow - 60, 15));
  // Left on the card unfought, six hours on
  c.bout[1].start = kNow - 6 * 3600;
  CHECK(!ufc_near(c, f, kNow, 15));
  CHECK(!ufc_near(UfcCard{}, f, kNow, 15));

  // On a dark screen only a recent read tells
  CHECK(sport_read_known(true, true, 1000, 1000 + kSportFreshMs));
  CHECK(!sport_read_known(true, true, 1000, 1001 + kSportFreshMs));
  CHECK(!sport_read_known(true, true, 0, 1000));
  CHECK(sport_read_known(false, true, 0, 1000));
  CHECK(!sport_read_known(false, false, 1000, 1000));
}

// What a lit panel's dimmed night and automatic update make of it.
static void check_lit(const SportsOn &s, bool bright, bool waits) {
  WakeFacts f;
  f.clock_valid = true;
  f.now = kNow;
  f.minute = 60;
  f.sport = s;
  NightPrefs n{};
  n.on = 1;
  n.start = 0;
  n.end = 1439;
  CHECK((night_now(n, f, false) == Night::GAME) == bright);
  CHECK(update_waits(f) == waits);
}

// The reads stop on a lit panel with a followed golfer thru 9, or a followed
// fighter's bout or driver's race on. An hour on for golf and 40 minutes for
// the others, none of them brightens a dimmed night or holds an update.
static void test_reads_stop() {
  const uint32_t ms = 5000000;
  auto note = [](const GolfLook &g) {
    SportsOn s;
    golf_note(s, true, g.known, g.on, g.due, g.mine, g.fresh);
    return s;
  };
  for (bool live : {false, true}) {
    GolfBoard b = golf_board(true, true, 9, GolfGone::NO);
    b.read_epoch = kNow - kGolfOldSecs;
    GolfLook g;
    golf_look(g, b, live, false, ms, ms, kNow);
    CHECK(g.on && g.due && g.known);
    check_lit(note(g), true, true);
    // A second later: still up and due, for the page and the wake
    b.read_epoch--;
    g = GolfLook{};
    golf_look(g, b, live, false, ms, ms, kNow);
    CHECK(g.on && g.due && g.known);
    check_lit(note(g), false, false);
    // Another tour's fresh round counts, and with nobody followed in it only
    // for the update
    GolfBoard other = golf_board(true, false, 9, GolfGone::NO);
    other.read_epoch = kNow - 300;
    golf_look(g, other, live, false, ms, ms, kNow);
    check_lit(note(g), false, live);
    other = golf_board(true, true, 9, GolfGone::NO);
    other.read_epoch = kNow - 300;
    golf_look(g, other, live, false, ms, ms, kNow);
    check_lit(note(g), true, true);
  }
  // A tour that lists no holes has the page up without brightening the night,
  // and holds an update only while its leaderboard isn't old
  GolfBoard lpga = golf_board(true, true, 0, GolfGone::NO);
  lpga.league = League::LPGA;
  lpga.rows[0].thru = 0;
  for (bool fresh : {true, false}) {
    lpga.read_epoch = kNow - kGolfOldSecs - (fresh ? 0 : 1);
    GolfLook g;
    golf_look(g, lpga, false, false, ms, ms, kNow);
    CHECK(g.on && !g.due && !g.mine && g.fresh == fresh);
    check_lit(note(g), false, fresh);
  }
  // Dark, a tour read longer ago than 40 minutes tells nothing
  GolfLook dark, none;
  golf_look(dark, golf_board(true, true, 9, GolfGone::NO), false, true, ms, ms + kSportFreshMs + 1, kNow);
  CHECK(!dark.on && !dark.due && !dark.known);
  golf_look(none, GolfBoard{}, false, false, 0, ms, kNow);
  CHECK(!none.on && !none.known);
  // Two tours together (sport_up.cpp): what either one has, and known only
  // when both are
  GolfLook all, one;
  golf_look(one, golf_board(true, true, 9, GolfGone::NO), false, false, ms, ms, kNow);
  CHECK(one.on && one.due && one.known);
  all.add(one);
  CHECK(all.on && all.due && all.known && all.fresh == one.fresh && all.mine == one.mine);
  all.add(none);
  CHECK(all.on && all.due && !all.known && all.fresh == one.fresh && all.mine == one.mine);

  UfcFollow f;
  memset(&f, 0, sizeof f);
  f.fighter[0].id = 21;
  const UfcCard c = ufc_card(UfcState::LIVE, 21);
  F1Weekend w = weekend(F1Kind::RACE, F1State::IN, kNow - 6000);
  auto race = std::make_unique<F1Race>();
  auto racing = [&](uint32_t now, uint32_t round_ok) {
    SportsOn s;
    sport_note(s, kLiveF1, true, sport_read_known(false, true, ms, now), f1_holds(w, kNow, true),
               f1_due(w, kNow, 15, true), true, race_fresh(w, *race, ms, round_ok, now, kNow));
    return s;
  };
  for (uint32_t mins : {40, 41}) {
    const uint32_t now = ms + mins * 60000;
    SportsOn s;
    sport_note(s, kLiveUfc, true, sport_read_known(false, true, ms, now), ufc_on_for(c, f, 0),
               ufc_due(c, f, 0, kNow, 15), true, sport_fresh(ms, now));
    check_lit(s, mins == 40, mins == 40);
    check_lit(racing(now, 0), mins == 40, mins == 40);
  }
  // Only the weekend's reads fail: the live timing keeps the race on, while it
  // is this race's, under way and read lately itself
  const uint32_t later = ms + 90 * 60000;
  race->comp = 1;
  race->state = F1State::IN;
  check_lit(racing(later, later - 5000), true, true);
  check_lit(racing(later, later - kSportFreshMs - 1), false, false);
  race->state = F1State::POST;
  check_lit(racing(later, later - 5000), false, false);
  race->state = F1State::IN;
  race->comp = 2;
  check_lit(racing(later, later - 5000), false, false);
}

// The Scoreboard through reads that stop and come back, as sport_tick_ steps
// it: the sport's page goes down once its last good read is over an hour old
// for golf and over 40 minutes for a race or a bout, and is back with the
// first read that works. A live game of the owner's then has the board alone.
// No bout with a game: ufc_tick_ drops a card that old sooner, when the page
// comes up for its next turn.
static void test_reads_stop_page() {
  UfcFollow f;
  memset(&f, 0, sizeof f);
  f.fighter[0].id = 21;
  const UfcCard bout = ufc_card(UfcState::LIVE, 21);
  const F1Weekend race = weekend(F1Kind::RACE, F1State::IN, kNow - 600);
  const F1Race no_round;
  constexpr int kCut = 5, kBack = 90;  // minutes: the last good read, and the next
  auto ms = [](int64_t s) { return 5000000 + (uint32_t) s * 1000; };
  struct Case {
    SportUp sport;
    int limit;  // minutes
  };
  for (const Case &c : {Case{SportUp::GOLF, 60}, Case{SportUp::F1, 40}, Case{SportUp::UFC, 40}})
    for (bool game : {false, true}) {
      if (game && c.sport == SportUp::UFC)
        continue;
      SportTurn t;
      t.since_ms = ms(0);
      SportHeld held;
      uint8_t golf_held = 0;
      int up_fresh = 0, up_old = 0, up_back = 0;
      for (int s = 0; s < 100 * 60; s++) {
        const int64_t read = s < kBack * 60 ? std::min(s, kCut * 60) : s;
        const int64_t now = kNow + s;
        SportsOn on;
        SportUp want = SportUp::NONE;
        if (c.sport == SportUp::GOLF) {
          GolfBoard b = golf_board(true, true, 9, GolfGone::NO);
          b.read_epoch = kNow + read;
          GolfLook g;
          golf_look(g, b, false, false, ms(read), ms(s), now);
          golf_note(on, true, g.known, g.on, g.due, g.mine, g.fresh);
          CHECK(g.on);  // After the game still waits for it
          const bool free = golf_free(held, 0, b, g, ms(s), golf_held);
          want = sport_want(t.up, false, golf_stays(free, t.up == SportUp::GOLF, false, false), false);
        } else if (c.sport == SportUp::F1) {
          sport_note(on, kLiveF1, true, true, f1_holds(race, now, true), f1_due(race, now, 15, true), true,
                     race_fresh(race, no_round, ms(read), 0, ms(s), now));
          CHECK((on.on & kLiveF1) != 0);
          want = sport_want(t.up, sport_free(held, kHeldF1, f1_session_id(race, now, true), on, kLiveF1, ms(s)), false,
                            false);
        } else {
          sport_note(on, kLiveUfc, true, true, ufc_on_for(bout, f, 0), ufc_due(bout, f, 0, now, 15), true,
                     sport_fresh(ms(read), ms(s)));
          CHECK((on.on & kLiveUfc) != 0);
          want = sport_want(t.up, false, false,
                            sport_free(held, kHeldUfc, ufc_held_id(bout, f, 0, false), on, kLiveUfc, ms(s)));
        }
        sport_step(t, want, game, ms(s), sport_turn_ms(60));
        const bool up = t.up == c.sport;
        (s <= (kCut + c.limit) * 60 ? up_fresh : s < kBack * 60 ? up_old : up_back) += up;
      }
      const int fresh_s = (kCut + c.limit) * 60 + 1, back_s = 100 * 60 - kBack * 60;
      CHECK(up_old == 0);
      if (game) {
        // Turns of a minute each, the game first
        CHECK(std::abs(up_fresh - fresh_s / 2) <= 60);
        CHECK(up_back == back_s / 2);
      } else {
        CHECK(up_fresh == fresh_s);
        CHECK(up_back == back_s);
      }
    }
  // A race that is over keeps its result up, however old the read
  const F1Weekend over = weekend(F1Kind::RACE, F1State::POST, kNow - 6000);
  SportsOn on;
  sport_note(on, kLiveF1, true, true, f1_holds(over, kNow, true), 0, true, false);
  SportHeld none;
  CHECK(sport_free(none, kHeldF1, f1_session_id(over, kNow, true), on, kLiveF1, 1));
  // One tour's failing reads leave another's round up, and only that one
  GolfBoard old = golf_board(true, true, 9, GolfGone::NO), other = old;
  old.read_epoch = kNow - kGolfOldSecs - 1;
  other.read_epoch = kNow - 60;
  GolfLook a, b;
  golf_look(a, old, false, false, 1, 1, kNow);
  golf_look(b, other, false, false, 1, 1, kNow);
  uint8_t taken = 0;
  CHECK(!golf_free(none, 0, old, a, 1, taken) && golf_free(none, 1, other, b, 1, taken) && taken == 0);
  // A press while the reads have stopped still holds the round and the race
  // off once they work again
  SportHeld press;
  press.press(1, false, 0);
  CHECK(!golf_free(press, 0, old, a, 2, taken) && taken == 1);
  const uint64_t id = f1_session_id(race, kNow, true);
  SportsOn stopped;
  stopped.on = stopped.old = kLiveF1;
  CHECK(!sport_free(press, kHeldF1, id, stopped, kLiveF1, 2));
  const uint32_t later = 2 + kPressLookMs;
  taken = 0;
  CHECK(!golf_free(press, 0, other, b, later, taken) && taken == 1);
  CHECK(!sport_free(press, kHeldF1, id, SportsOn{}, kLiveF1, later));
  CHECK(sport_free(none, kHeldF1, id, SportsOn{}, kLiveF1, later));
}

// A panel the wake lit for a followed golfer, with After the game on Turn off:
// it stays on through 70 minutes of failing reads and after them, and goes off
// once a read says the round is over.
static void test_wake_reads_stop() {
  WakePrefs p = wake_defaults();
  p.on = 1;
  p.after = (uint8_t) After::OFF;
  WakeState s;
  SportEvents seen;
  bool power = false;
  auto ms = [](int64_t t) { return 5000000 + (uint32_t) (t - kNow) * 1000; };
  auto minute = [&](int64_t now, int64_t read, bool live) {
    GolfBoard b = golf_board(live, true, 9, GolfGone::NO);
    b.read_epoch = read;
    GolfLook g;
    golf_look(g, b, false, !power, ms(read), ms(now), now);
    WakeInputs in;
    in.clock_valid = true;
    in.now = now;
    in.power_on = power;
    in.sport.look = true;
    sport_note(in.sport, kLiveGolf, true, g.known || g.on, g.on, g.due ? 1 : 0, g.mine, g.fresh);
    wake_next_event(s, seen, in.sport);
    const WakeStep step = wake_step(p, s, in);
    if (step != WakeStep::NONE)
      power = step == WakeStep::WAKE;
    return step;
  };
  CHECK(minute(kNow, kNow, true) == WakeStep::WAKE);
  for (int m = 1; m <= 70; m++)
    CHECK(minute(kNow + m * 60, kNow, true) == WakeStep::NONE && power);
  for (int m = 71; m <= 80; m++)
    CHECK(minute(kNow + m * 60, kNow + m * 60, true) == WakeStep::NONE && power);
  int off = 0;
  for (int m = 81; m <= 100; m++)
    off += minute(kNow + m * 60, kNow + m * 60, false) == WakeStep::SLEEP;
  CHECK(off == 1 && !power);
}

// One look at the sports, then one at the wake, as sport_tick_ and wake_tick_
// run them.
static WakeStep look(uint8_t bit, uint64_t due, bool power_on, WakeState &s, SportEvents &seen) {
  WakePrefs p = wake_defaults();
  p.on = 1;
  WakeInputs in;
  in.clock_valid = true;
  in.now = kNow;
  in.power_on = power_on;
  in.sport.look = true;
  sport_note(in.sport, bit, true, true, due != 0, due, true);
  wake_next_event(s, seen, in.sport);
  return wake_step(p, s, in);
}

// A golfer followed on each of two tours, the panel turned off by hand while
// the PGA Tour's is on the course. That tour's reads fail for a while with the
// LPGA's round still read: the panel stays off once they are back.
static void test_golf_off_two_tours() {
  WakePrefs p = wake_defaults();
  p.on = 1;
  WakeState s;
  SportEvents seen;
  const GolfBoard pga = golf_board(true, true, 5, GolfGone::NO);
  GolfBoard lpga = golf_board(true, true, 0, GolfGone::NO);
  lpga.league = League::LPGA;
  lpga.rows[0].thru = 0;
  const auto facts = [&](bool pga_read, const GolfBoard &other) {
    SportsOn o;
    o.look = true;
    const bool due = pga_read && golf_on_course(pga);
    golf_note(o, true, pga_read, due || golf_on_for(other), due, due);
    return o;
  };
  const auto tick = [&](const SportsOn &o, bool power_on) {
    WakeInputs in;
    in.clock_valid = true;
    in.now = kNow;
    in.power_on = power_on;
    in.sport = o;
    wake_next_event(s, seen, in.sport);
    return wake_step(p, s, in);
  };
  CHECK(tick(facts(true, lpga), true) == WakeStep::NONE);
  wake_sport_off(p, s, seen, facts(true, lpga));
  CHECK(tick(facts(true, lpga), false) == WakeStep::NONE);
  const SportsOn stale = facts(false, lpga);
  CHECK((stale.on & kLiveGolf) != 0);  // the LPGA's round still has the page
  CHECK((stale.read & kLiveGolf) == 0 && (stale.due & kLiveGolf) == 0);
  CHECK(tick(stale, false) == WakeStep::NONE);
  CHECK(tick(facts(true, lpga), false) == WakeStep::NONE);
  // Both read and nobody on the course: the next one out wakes the panel
  SportsOn over;
  over.look = true;
  golf_note(over, true, true, false, false, false);
  CHECK(tick(over, false) == WakeStep::NONE);
  CHECK(tick(facts(true, lpga), false) == WakeStep::WAKE);
  // No tour followed is known to be off, read or not
  SportsOn none;
  golf_note(none, false, false, false, false, false);
  CHECK((none.read & kLiveGolf) != 0 && none.on == 0);
}

// Two that follow each other with no gap: a panel turned off by hand in the
// first stays off for the rest of it and comes on for the second.
static void test_back_to_back() {
  // Both fighters are followed, in bouts 501 and 502
  UfcFollow f;
  memset(&f, 0, sizeof f);
  f.fighter[0].id = 11;
  f.fighter[1].id = 21;
  UfcCard c = ufc_card(UfcState::SCHEDULED, 21);
  c.bout[0].start = c.bout[1].start = kNow - 3600;
  WakeState s;
  SportEvents seen;
  auto ufc = [&](uint32_t held, bool power_on) {
    return look(kLiveUfc, ufc_due(c, f, held, kNow, 15), power_on, s, seen);
  };
  c.bout[0].state = UfcState::SCHEDULED;
  CHECK(ufc(0, false) == WakeStep::WAKE);
  for (UfcState st : {UfcState::WALKOUT, UfcState::LIVE, UfcState::BREAK, UfcState::LIVE}) {
    c.bout[0].state = st;
    CHECK(ufc_due(c, f, 0, kNow, 15) == 501);
    CHECK(ufc(0, false) == WakeStep::NONE);
  }
  // Its result is still held when the next one is due
  c.bout[0].state = UfcState::FINAL;
  CHECK(ufc_due(c, f, 501, kNow, 15) == 502);
  CHECK(ufc(501, false) == WakeStep::WAKE);
  for (UfcState st : {UfcState::SCHEDULED, UfcState::WALKOUT, UfcState::LIVE, UfcState::FINAL}) {
    c.bout[1].state = st;
    CHECK(ufc(st == UfcState::FINAL ? 502 : 501, false) == WakeStep::NONE);
  }
  CHECK(ufc_due(c, f, 0, kNow, 15) == 0);

  // A sprint, and qualifying 90 minutes after it with Turns on at 2 hours
  F1Weekend w = weekend(F1Kind::SPRINT, F1State::PRE, kNow + 600);
  w.ns = 2;
  w.s[1].comp = 2;
  w.s[1].kind = F1Kind::QUALI;
  w.s[1].start = kNow + 90 * 60;
  for (uint8_t bit : {kLiveF1, kLiveNascar, kLiveIndycar}) {
    if ((kLiveSportsAll & bit) == 0)
      continue;  // switched off in this build
    s = WakeState{};
    seen = SportEvents{};
    auto race = [&]() { return look(bit, f1_due(w, kNow, 120, true), false, s, seen); };
    w.s[0].state = F1State::PRE;
    w.s[0].start = kNow + 600;
    CHECK(race() == WakeStep::WAKE);
    w.s[0].state = F1State::IN;
    w.s[0].start = kNow - 600;
    CHECK(f1_due(w, kNow, 120, true) == 1 && race() == WakeStep::NONE);
    w.s[0].state = F1State::POST;
    CHECK(f1_due(w, kNow, 120, true) == 2 && race() == WakeStep::WAKE);
    CHECK(race() == WakeStep::NONE);
  }
  CHECK(f1_due(w, kNow, 120, false) == 0);

  // A playoff after a round the panel was turned off in wakes it once a read
  // has shown the round over. Straight after the round it's the same event.
  for (const bool gap : {true, false}) {
    s = WakeState{};
    seen = SportEvents{};
    CHECK(look(kLiveGolf, 1, false, s, seen) == WakeStep::WAKE);
    CHECK(look(kLiveGolf, 1, false, s, seen) == WakeStep::NONE);
    if (gap)
      CHECK(look(kLiveGolf, 0, false, s, seen) == WakeStep::NONE);
    CHECK(look(kLiveGolf, 1, false, s, seen) == (gap ? WakeStep::WAKE : WakeStep::NONE));
    CHECK(look(kLiveGolf, 1, false, s, seen) == WakeStep::NONE);
  }
}

// One sport's facts, on or over, as sport_up.cpp fills them in. shown: the
// Scoreboard puts it up, by a pick or a Live games chip. picked: a driver,
// golfer or fighter is followed. False for a sport this table doesn't know.
static bool sport_facts(uint8_t bit, bool on, bool shown, bool picked, SportsOn &s) {
  switch (bit) {
    case kLiveF1:
    case kLiveNascar:
    case kLiveIndycar:
    {
      const F1Weekend w = weekend(F1Kind::RACE, on ? F1State::IN : F1State::POST, kNow - 6000);
      sport_note(s, bit, shown, true, f1_holds(w, kNow, shown), f1_holds(w, kNow, picked), picked);
      return true;
    }
    case kLiveGolf: {
      const GolfBoard b = golf_board(on, picked, 5, GolfGone::NO);
      golf_note(s, shown, true, picked ? golf_on_for(b) : golf_round_on(b), golf_on_course(b), golf_on_course(b));
      return true;
    }
    case kLiveUfc: {
      const UfcCard c = ufc_card(on ? UfcState::LIVE : UfcState::FINAL, 21);
      UfcFollow f;
      memset(&f, 0, sizeof f);
      f.fighter[0].id = picked ? 21 : 0;
      sport_note(s, bit, shown, true, picked ? ufc_on_for(c, f, 0) : ufc_any_on(c, 0), ufc_on_for(c, f, 0),
                 ufc_on_for(c, f, 0));
      return true;
    }
    default:
      return false;
  }
}

// Which ones brighten a dimmed night (SportsOn::mine): on, and followed by the
// owner. A chip with nobody followed doesn't, nor a pick whose chip is off.
static void test_mine() {
  for (uint8_t i = 0; i < kSportBits; i++) {
    const uint8_t bit = (uint8_t) (1u << i);
    if ((kLiveSportsAll & bit) == 0)
      continue;
    for (int k = 0; k < 8; k++) {
      const bool on = k & 1, shown = k & 2, picked = k & 4;
      SportsOn s;
      CHECK(sport_facts(bit, on, shown, picked, s));
      CHECK((s.mine != 0) == (on && shown && picked));
      CHECK((s.mine & ~bit) == 0);
    }
  }
  // Due but not on yet, a race 10 minutes off: Game-day wake's, still dimmed
  SportsOn s;
  const F1Weekend w = weekend(F1Kind::RACE, F1State::PRE, kNow + 600);
  sport_note(s, kLiveF1, true, true, f1_holds(w, kNow, true), f1_due(w, kNow, 15, true), true);
  CHECK(s.due == kLiveF1 && s.on == 0 && s.mine == 0);
}

// The pages After the game puts up. A choice added to After has to say here
// what it does.
static bool page_up(uint8_t after, const WakePrefs &p, const WakeState &s, const WakeInputs &in, bool &has_page) {
  has_page = true;
  switch ((After) after) {
    case After::CLOCK:
      return wake_clock(p, s, in);
    case After::SMART:
      return wake_smart(p, s, in);
    case After::EFFECTS:
      return wake_effects(p, s, in);
    case After::FLIGHTS:
      return wake_flights(p, s, in);
    case After::WEATHER:
      return wake_weather(p, s, in);
    case After::SCOREBOARD:
    case After::OFF:
      has_page = false;
      return false;
  }
  CHECK(!"an After the game choice with no row here");
  return false;
}

// Every After the game choice, with every sport the Scoreboard puts up, in
// Favorite teams and Live games: a sport on past the final keeps the panel as
// it is, and one that starts later takes the page down, or wakes a panel that
// is off with Game-day wake on.
static void test_every_sport_and_page() {
  for (uint8_t bit = 1; bit != 0; bit <<= 1) {
    if ((kLiveSportsAll & bit) == 0)
      continue;
    for (bool live : {false, true}) {
      // Favorite teams goes by the pick. Live games by the chip, with a pick
      // (it wakes the panel) or without one (it doesn't).
      for (bool picked : {true, false}) {
        if (!live && !picked)
          continue;
        for (uint8_t after = 0; after < kAfterCount; after++) {
          SportsOn on, over;
          on.look = over.look = true;
          CHECK(sport_facts(bit, true, true, picked, on));
          CHECK(sport_facts(bit, false, true, picked, over));
          CHECK(on.on == bit && over.on == 0 && over.due == 0 && over.read == bit);
          CHECK(on.due == (picked ? bit : 0));

          for (bool wake : {false, true}) {
            WakePrefs p = wake_defaults();
            p.on = wake;
            p.after = after;
            WakeState s;
            WakeInputs in;
            in.clock_valid = in.has_team = true;
            in.now = kNow;
            in.linger_s = 1800;
            in.owner_live = true;
            in.sport = on;
            wake_step(p, s, in);
            // The final, and an hour later with the sport still on
            in.owner_live = false;
            bool slept = false, has_page = false;
            for (int m = 0; m < 60; m++, in.now += 60)
              slept = slept || wake_step(p, s, in) == WakeStep::SLEEP;
            CHECK(!slept);
            CHECK(!page_up(after, p, s, in, has_page));
            // Over: the page comes up, or the panel goes off
            in.sport = over;
            for (int m = 0; m < 6; m++, in.now += 60)
              slept = slept || wake_step(p, s, in) == WakeStep::SLEEP;
            CHECK(slept == (after == (uint8_t) After::OFF));
            CHECK(page_up(after, p, s, in, has_page) == has_page);
            // Another one starts later
            in.power_on = !slept;
            in.sport = on;
            if (slept && !wake)
              in.sport = SportsOn{};  // dark with Game-day wake off, nothing is looked for
            const WakeStep step = wake_step(p, s, in);
            CHECK(step == (slept && wake && picked ? WakeStep::WAKE : WakeStep::NONE));
            CHECK(slept || !page_up(after, p, s, in, has_page));
          }
        }
      }
    }
  }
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
  // message card and the pictures, while the effect is up and once it has
  // stepped aside.
  CHECK(card_turns(Showing::AUTO, SportUp::NONE, false) == CardTurns::NONE);
  CHECK(card_turns(Showing::AUTO, SportUp::NONE, true) == CardTurns::OVER_EFFECT);
  CHECK(card_turns(Showing::BOARD, SportUp::NONE, true) == CardTurns::OVER_EFFECT);
  // Keep score is over the board: every card waits, the message with them
  for (Showing showing : {Showing::BOARD, Showing::AUTO, Showing::PICKED})
    for (bool fx : {false, true})
      CHECK(card_turns(showing, SportUp::NONE, fx, true) == CardTurns::NONE);
}

static void test_fx_has_screen() {
  // No effect between games, whatever the last check left behind
  for (bool want : {false, true})
    for (bool ours : {false, true})
      CHECK(!fx_has_screen(false, want, ours, false));
  // Up, and stepped aside for a card's turn or a banner: the screen is its own
  CHECK(fx_has_screen(true, true, true, false));
  CHECK(fx_has_screen(true, false, false, false));
  // The boot button took it down, and nothing puts it back up until the next
  // card's turn: the board has the screen, so a race can come up and every
  // card has its turns
  const bool fx = fx_has_screen(true, true, false, false);
  CHECK(!fx);
  CHECK(card_turns(Showing::BOARD, SportUp::NONE, fx) == CardTurns::ALL);
  // The heat or power mark keeps it down
  CHECK(!fx_has_screen(true, false, false, true));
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
      switch (msg_turn(true, t != CardTurns::NONE && !msg_up && now - msg_since >= kMsgPageMs, pic_up,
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
  // and 10 seconds, so nine in 20 minutes at most, and so do the pictures, one
  // every 3 minutes and 10 seconds, so six. They go round: three more after
  // the four there bring slot 0 up again.
  const int turns = c.msg_turns;
  c.run(20 * kMin, Showing::AUTO, SportUp::NONE, true);
  CHECK(c.msg_turns >= turns + 8 && c.msg_turns <= turns + 10);
  CHECK(c.pic_turns >= 1 + 5 && c.pic_turns <= 1 + 7);

  // A card up as the sport comes up goes down with the board
  Cards d;
  d.run(2 * kMin + 1000, Showing::BOARD, SportUp::NONE, false);
  CHECK(d.msg_up && d.msg_pos == 4);
  d.run(1000, Showing::BOARD, SportUp::GOLF, false);
  CHECK(!d.msg_up && d.msg_pos == 4);
}

// A press on the remote with a race, a round and a bout on.
static void test_press_holds() {
  constexpr uint32_t t0 = 0xFFFFFFFFu - 60000u;  // millis() wraps a minute in
  const uint8_t eur = kHeldGolf + 2;
  // No press yet: nothing is held off
  SportHeld h;
  CHECK(!h.any() && !h.holds(kHeldF1, 401, t0) && !h.holds(kHeldGolf, 900, t0));

  // Pressed: what is on stays off, the round behind the race too, and what is
  // found on in the next two minutes, from reads the picked page held up
  h.press(t0, false, 0);
  CHECK(h.any() && h.now);
  CHECK(h.holds(kHeldF1, 401, t0) && h.holds(kHeldGolf, 900, t0 + 500));
  CHECK(h.holds(kHeldUfc, 77, t0 + 119000));
  // Three hours on they are still off, the race's result with it
  const uint32_t later = t0 + 3u * 3600000u;
  CHECK(h.holds(kHeldF1, 401, later) && h.holds(kHeldGolf, 900, later) && h.holds(kHeldUfc, 77, later));
  // The next session, the next round and the next bout come up, and a tour
  // with nothing on at the press
  CHECK(!h.holds(kHeldF1, 402, later) && !h.holds(kHeldGolf, 901, later) && !h.holds(kHeldUfc, 78, later));
  CHECK(!h.holds(eur, 950, later));
  // and that doesn't let go of the one held: a read that misses the race for
  // a moment doesn't bring it back
  CHECK(!h.holds(kHeldF1, 0, later) && h.holds(kHeldF1, 401, later + 500));

  // A second press starts over, from what is on then
  h.press(later, false, 3);
  CHECK(h.alone == 3);
  CHECK(h.holds(kHeldF1, 402, later) && !h.holds(kHeldF1, 401, later + kPressLookMs));

  // A golfer's button leaves golf up and holds the race off
  h.press(t0, true, 0);
  CHECK(!h.holds(kHeldGolf, 900, t0) && !h.holds(eur, 950, t0));
  CHECK(h.holds(kHeldF1, 401, t0) && h.holds(kHeldUfc, 77, t0) && h.holds(kHeldBoards, 11, t0));

  // A place past the last is nothing
  CHECK(!h.holds(kHeldMax, 5, t0));

  // With a team's game live too, the press ends the sport's turn at once and
  // it gets no other
  SportTurn t;
  t.up = SportUp::F1;
  t.since_ms = 1000;
  CHECK(sport_step(t, SportUp::NONE, true, 2000, 60000));
  for (uint32_t ms = 2500; ms < 600000; ms += 500)
    CHECK(!sport_step(t, SportUp::NONE, true, ms, 60000) && t.up == SportUp::NONE);

  // The rounds: the third isn't the second, another event's third isn't this
  // one's, and a playoff ESPN counts as round 5 is still the fourth
  GolfBoard b;
  b.event_id = 401811;
  b.round = 2;
  const uint64_t second = golf_round_id(b);
  b.round = 3;
  const uint64_t third = golf_round_id(b);
  CHECK(second != 0 && third != 0 && second != third);
  b.event_id = 401812;
  CHECK(golf_round_id(b) != third);
  b.round = 4;
  const uint64_t fourth = golf_round_id(b);
  b.round = 5;
  b.playoff = true;
  CHECK(golf_round_id(b) == fourth);

  // A followed fighter's bout on its own; with the chip, the whole card
  UfcCard c;
  c.valid = true;
  c.event = 600;
  c.n = 2;
  c.bout[0].id = 71;
  c.bout[1].id = 72;
  c.bout[0].red.id = 5;
  c.bout[1].blue.id = 6;
  UfcFollow f;
  f.fighter[0].id = 5;
  f.fighter[1].id = 6;
  CHECK(ufc_held_id(c, f, 0, false) == 0 && ufc_held_id(c, f, 0, true) == 0);
  c.bout[0].state = UfcState::LIVE;
  const uint64_t card = ufc_held_id(c, f, 0, true);
  CHECK(ufc_held_id(c, f, 0, false) == 71 && card != 0);
  c.bout[0].state = UfcState::FINAL;
  c.bout[1].state = UfcState::LIVE;
  CHECK(ufc_held_id(c, f, 0, false) == 72 && ufc_held_id(c, f, 0, true) == card);
}

// A message card on Whenever no game is on against After the game's pages.
static void test_message_covers() {
  WakePrefs p = wake_defaults();
  WakeState s;
  WakeInputs in;
  in.clock_valid = in.has_team = true;
  in.now = kNow;
  auto up = [&](After a) {
    p.after = (uint8_t) a;
    return a == After::FLIGHTS ? wake_flights(p, s, in) : a == After::WEATHER ? wake_weather(p, s, in)
           : a == After::SMART ? wake_smart(p, s, in)   : a == After::EFFECTS ? wake_effects(p, s, in)
                                                                              : wake_clock(p, s, in);
  };
  for (After a : {After::FLIGHTS, After::WEATHER, After::SMART}) {
    in.message = false;
    CHECK(up(a));
    in.message = true;
    CHECK(!up(a));
  }
  // The clock is part of the Scoreboard, where the card draws anyway, and an
  // effect steps aside by itself (fx_between_want)
  CHECK(up(After::EFFECTS) && up(After::CLOCK));

  // The owner's own text, or a list on hand. Not with turns, not before the
  // list has loaded, not when it can't be read or is empty
  CHECK(msg_covers(0, 0, 3, false));
  CHECK(!msg_covers(2, 0, 3, false));
  CHECK(!msg_covers(0, 0, 0, false) && !msg_covers(0, 0, 0, true));
  // A list already on hand stays when reading it again fails
  CHECK(msg_covers(0, 0, 100, true));
  // 100 entries exactly: the read after them finds the end, and the top comes
  // next. If that read fails there is nothing to show.
  CHECK(msg_covers(0, 100, 0, false) && !msg_covers(0, 100, 0, true));

  // Read behind the page: at once, 5 minutes after a failed read, 10 after an
  // empty one, and never for a card with turns or one that is up
  constexpr uint32_t never = UINT32_MAX;
  CHECK(msg_read_behind(0, false, never, never));
  CHECK(!msg_read_behind(0, false, 299999, never) && msg_read_behind(0, false, 300000, never));
  CHECK(!msg_read_behind(0, false, never, 599999) && msg_read_behind(0, false, never, 600000));
  CHECK(!msg_read_behind(2, false, never, never) && !msg_read_behind(0, true, never, never));
}

// The part of a game's turn a sport hid doesn't count.
static void test_turn_since() {
  // Began at 100 s, the board hidden for the last 15 s, 40 s in: 25 s seen
  CHECK(turn_since<int64_t>(100, 15, 140) == 115);
  // Began while the board was hidden: nothing seen yet
  CHECK(turn_since<int64_t>(135, 15, 140) == 140);
  // The board up: as it was
  CHECK(turn_since<int64_t>(100, 0, 140) == 100);
  // millis() wrapped in between: began 5 s before the wrap, hidden for the
  // last 8 of 15 s, so 7 s seen
  CHECK((uint32_t) (10000u - turn_since<uint32_t>(0xFFFFFFFFu - 4999u, 8000, 10000u)) == 7000);

  SportTurn t;
  t.since_ms = 1000;
  CHECK(sport_hid_ms(t, 61000) == 0);  // the board is up
  CHECK(sport_step(t, SportUp::GOLF, true, 61000, 60000));
  CHECK(sport_hid_ms(t, 71000) == 10000);
  // A bout takes over the round's turn: the board has been hidden all along
  CHECK(sport_step(t, SportUp::UFC, true, 81000, 60000));
  CHECK(sport_hid_ms(t, 91000) == 30000);
  CHECK(sport_step(t, SportUp::UFC, true, 121000, 60000));
  CHECK(t.up == SportUp::NONE && sport_hid_ms(t, 131000) == 0);
}

// Two games on at once and a sport on too, from many different starts. The
// board's time is the two games' to share, so each is due half of it; a read
// that holds up a switch by a few seconds can't move that far. As the panel
// runs it: no switch while a read runs (0.5 to 3 s, the live game's every
// 10 s), the sport's turn looked at twice a second. live: Live games, whose
// switch is rotate_due and picks the other game of the two; else Favorite
// teams on Alternate, pick_favorite.
static void both_games_seen(bool live, int switch_s) {
  std::mt19937 rng(7);
  double least = 1;
  for (int run = 0; run < 100; run++) {
    std::uniform_int_distribution<int> read(500, 3000), off(0, switch_s * 1000 - 1);
    FavRules r;
    r.alternate = true;
    r.rotate_s = switch_s;
    std::vector<FavGame> g(2);
    for (int i = 0; i < 2; i++) {
      g[i].valid = true;
      g[i].state = GameState::IN;
      g[i].kickoff_epoch = kNow - 600;
      g[i].event = 100 + i;
    }
    const uint32_t start = 0xFFFFFFFFu - 1800000u;  // millis() wraps half an hour in
    SportTurn turn;
    turn.since_ms = start - off(rng);
    int up = 0;
    int64_t fav_since = kNow;
    uint32_t live_since = start;
    uint32_t busy = 0, polled = 0;
    double seen[2] = {0, 0};
    for (uint32_t t = 0; t < 3u * 3600000u; t += 100) {
      const uint32_t ms = start + t;
      const int64_t now = kNow + t / 1000;
      if (t >= busy) {
        const uint32_t hid = sport_hid_ms(turn, ms);
        const int was = up;
        if (live)
          up = rotate_due(ms - turn_since(live_since, hid, ms), switch_s * 1000u, false, false, false, false, false)
                   ? 1 - up
                   : up;
        else
          up = pick_favorite(g, now, r, up, turn_since<int64_t>(fav_since, hid / 1000, now), -1).index;
        if (up != was) {
          fav_since = now;
          live_since = ms;
        }
        if (up != was || t - polled >= 10000) {
          polled = t;
          busy = t + read(rng);
        }
      }
      if (t % 500 == 0) {
        const uint32_t hid = sport_hid_ms(turn, ms);
        sport_step(turn, SportUp::GOLF, true, ms, sport_turn_ms(switch_s));
        if (hid != 0 && turn.up == SportUp::NONE) {
          fav_since = turn_since<int64_t>(fav_since, hid / 1000, now);
          live_since = turn_since(live_since, hid, ms);
        }
      }
      if (turn.up == SportUp::NONE)
        seen[up]++;
    }
    CHECK(seen[0] + seen[1] > 0.4 * 3 * 36000);  // the board had its half, so the walk ran
    least = std::min(least, std::min(seen[0], seen[1]) / (seen[0] + seen[1]));
  }
  printf("%s, Switch every %d s, a round on: the game seen less had %.0f%% of the board's time at worst\n",
         live ? "Live games" : "Two favorites", switch_s, 100 * least);
  CHECK(least > 0.4);
}

// Jump to the action with a sport on: the pick stands still while the sport
// has the screen, and the other game's big moment is still what the board
// comes back to.
static void test_jump() {
  std::vector<FavGame> g(2);
  for (int i = 0; i < 2; i++) {
    g[i].valid = true;
    g[i].state = GameState::IN;
    g[i].kickoff_epoch = kNow - 600;
    g[i].event = 100 + i;
  }
  g[1].action = true;
  FavRules r;
  r.alternate = true;
  r.rotate_s = 60;
  // Game 0 was 20 s into its turn when the sport came up, 60 s ago
  const FavChoice c = pick_favorite(g, kNow, r, 0, turn_since<int64_t>(kNow - 80, 60, kNow), -1);
  CHECK(c.index == 0 && c.locked);
  CHECK(action_favorite(g, c.index, 0) == 1);
  // A game picked with the remote holds, sport or not
  CHECK(pick_favorite(g, kNow, r, 0, turn_since<int64_t>(kNow - 80, 60, kNow), 1).index == 1);
}

int main() {
  test_wake_near();
  test_reads_stop();
  test_reads_stop_page();
  test_wake_reads_stop();
  test_back_to_back();
  test_every_sport_and_page();
  test_turn_since();
  test_jump();
  for (int switch_s : {5, 30, 60, 120, 300}) {
    both_games_seen(false, switch_s);
    both_games_seen(true, switch_s);
  }
  test_turn_length();
  test_f1();
  test_golf();
  test_golf_tours();
  test_golf_playoff();
  test_golf_lpga_cut();
  test_golf_no_holes_yet();
  test_golf_off_two_tours();
  test_golf_brightens();
  test_ufc();
  test_live_chips();
  test_by_chips();
  test_mine();
  test_want();
  test_shorter_takes_over();
  test_result_yields_to_golf();
  test_boards();
#if RACING_BOARDS()
  for (int first : {0, 1})
    for (uint32_t end = 1200000; end < 1320000; end += 7100)
      for (uint32_t read_ms : {100u, 4000u, 12000u})
        for (uint32_t late : {0u, 30000u, 50000u}) {
          for (int miss : {0, 1})
            test_result_shown(first, end, read_ms, late, miss, false, 60);
          for (int sw_s : {10, 30, 45, 60, 120})
            test_result_shown(first, end, read_ms, late, 1, true, sw_s);
        }
#endif
  test_step();
  test_win_keeps_board();
  test_film_ends_turn();
  test_films_after_round();
  test_podium_ends_turn();
  test_result_waits_for_page();
  test_reads();
  test_reshow();
  test_board_page_up();
  test_win_in_sports_turn();
  test_win_over_games();
  test_plain_final();
  test_loss_and_a_sport();
  test_final_and_what_is_due();
  test_final_and_a_scan();
  test_win_in_a_list();
  test_golf_gate();
  test_card_turns();
  test_fx_has_screen();
  test_cards_wait();
  test_press_holds();
  test_message_covers();
  printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
