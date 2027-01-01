// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// F1, Golf and UFC on the Scoreboard: while a driver, golfer or fighter the
// owner follows is on, the Scoreboard puts that sport's own page up (the
// track map, the leaderboard, the fight board), the way it shows a favorite
// team's game, and goes back to the board when they're done. Showing stays
// on Scoreboard throughout. While a game of the owner's teams is live too,
// the two take turns, each for Switch every.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <array>
#include <cstdint>

#include "golf.h"
#include "league_switches.h"
#include "live_sports.h"
#include "racing.h"
#include "score_strip.h"
#include "showing.h"
#include "ufc.h"
#include "wake.h"

namespace espn {

// What the Scoreboard has up of the three: 0 the board itself. GAMES, two or
// four games at once (games_feed.h), goes up in the board's place, so it
// takes the board's turns and is never in SportTurn. NASCAR and each one
// after it is a race board (racing_board.h), on F1's page.
enum class SportUp : uint8_t { NONE = 0, F1 = 1, GOLF = 2, UFC = 3, GAMES = 4, NASCAR = 5, INDYCAR = 6 };

inline bool sport_is_race_board(SportUp s) { return kRacingBoards && s >= SportUp::NASCAR; }

// The page a sport is drawn on, as gameday-common.yaml counts them.
inline uint8_t sport_page_of(SportUp s) { return (uint8_t) (sport_is_race_board(s) ? SportUp::F1 : s); }

RACING_SHARED inline const char *sport_up_word(SportUp s) {
  switch (s) {
    case SportUp::F1:
      return "F1";
    case SportUp::GOLF:
      return "Golf";
    case SportUp::UFC:
      return "UFC";
    case SportUp::GAMES:
      return "the games";
#if LEAGUE_NASCAR()
    case SportUp::NASCAR:
      return "NASCAR";
#endif
#if LEAGUE_INDYCAR()
    case SportUp::INDYCAR:
      return "IndyCar";
#endif
    default:
      return "the board";
  }
}

// The sessions the Scoreboard puts up and wakes for: practice isn't one.
inline bool f1_counts(F1Kind k) { return k == F1Kind::RACE || k == F1Kind::SPRINT || k == F1Kind::QUALI; }

// F1: a race, a sprint or a qualifying session is on (f1_active: from just
// before its start to a while after the flag, for the podium) and the owner
// follows a driver. Practice isn't put up on its own.
inline bool f1_on_for(const F1Weekend &w, int64_t now, bool follows_driver) {
  if (!follows_driver)
    return false;
  const int s = f1_active(w, now);
  return s >= 0 && f1_counts(w.s[s].kind);
}

// Golf: a round is being played and a golfer the owner follows is seen on the
// course: started the round (thru 1 to 17) and not cut or out. This wakes the
// panel and keeps a dimmed night bright, so on a tour that lists no holes
// (golf_lists_holes) only a playoff does that.
inline bool golf_on_course(const GolfBoard &b) {
  if (!b.valid || !b.round_live)
    return false;
  // A playoff lists no holes on any tour: a golfer in it counts throughout
  for (const GolfRow &r : b.rows)
    if (r.favorite && r.gone == GolfGone::NO && (r.in_playoff || (r.thru >= 1 && r.thru < 18)))
      return true;
  return false;
}

// Whether the document says how far each golfer is. The PGA Tour's does, with
// nobody's first hole finished yet too. The LPGA's and the DP World Tour's
// have listed none in any read recorded up to December 2026; one that does
// goes by the holes like the PGA Tour's.
inline bool golf_lists_holes(const GolfBoard &b) {
  if (b.league == League::PGA)
    return true;
  for (const GolfRow &r : b.rows)
    if (r.thru != 0 || r.scores.current_round != 0)
      return true;
  return false;
}

// Golf's page for a golfer the owner follows: while they are on the course,
// or for the whole round where the tour lists no holes, since nothing says
// when they finish. A playoff there is only for the golfers in it.
inline bool golf_on_for(const GolfBoard &b) {
  if (golf_on_course(b))
    return true;
  if (!b.valid || !b.round_live || b.playoff || golf_lists_holes(b))
    return false;
  for (const GolfRow &r : b.rows)
    if (r.favorite && r.gone == GolfGone::NO)
      return true;
  return false;
}

// UFC: a fighter the owner follows is walking out, fighting, or in the bout
// that just ended (held: the caller keeps it ufc_hold_ms, as the page does).
// Only the fighters: Fight cards alone doesn't put the page up.
// A bout that is on comes before the held result of the one before it.
inline const UfcBout *ufc_on_bout(const UfcCard &c, const UfcFollow &f, uint32_t held) {
  if (!c.valid)
    return nullptr;
  const UfcBout *over = nullptr;
  for (uint8_t i = 0; i < c.n; i++) {
    const UfcBout &b = c.bout[i];
    if (!ufc_mine(b, f))
      continue;
    if (ufc_on(b.state) || ufc_walking(b.state))
      return &b;
    if (held != 0 && b.id == held && b.state == UfcState::FINAL)
      over = &b;
  }
  return over;
}
inline bool ufc_on_for(const UfcCard &c, const UfcFollow &f, uint32_t held) {
  return ufc_on_bout(c, f, held) != nullptr;
}

// A turn against a live game lasts Switch every, but never less than this:
// each time a page comes up it reads at once, and a few seconds is too short
// to follow a race or a bout anyway.
constexpr uint32_t kSportTurnMinS = 30;
inline uint32_t sport_turn_ms(int switch_s) {
  return (switch_s > (int) kSportTurnMinS ? (uint32_t) switch_s : kSportTurnMinS) * 1000u;
}

// Live games with the Golf chip: a round being played on the tour, whoever
// is out there.
inline bool golf_round_on(const GolfBoard &b) { return b.valid && b.round_live; }

// Golf stays on past its round, or past the followed golfer's 18th, until the
// films found while it was on have played: the read that ends the round is the
// one that finds the cut line and a playoff's winner. on: by golf_on_for or
// golf_round_on. was_on: this answer at the last look, so a film found with
// Golf off doesn't bring the page up. film: golf_film_on. other: a race
// (f1_holds, so not its result) or a bout is on, which doesn't wait for more
// than the film on the screen (kSportBusyMaxMs).
inline bool golf_stays(bool on, bool was_on, bool film, bool other) { return on || (was_on && film && !other); }

// Whether golf keeps a dimmed night bright (SportsOn::mine): a followed golfer
// is on the course (golf_on_course), or was at the last look (was) and the
// films found by then are still playing (film: Golf is up for them).
inline bool golf_brightens(bool on_course, bool was, bool film) { return on_course || (was && film); }

// Live games with the UFC chip: any bout walking out, fought, or just ended
// (held), whoever is in it.
inline bool ufc_any_on(const UfcCard &c, uint32_t held) {
  if (!c.valid)
    return false;
  for (uint8_t i = 0; i < c.n; i++) {
    const UfcBout &b = c.bout[i];
    if (ufc_on(b.state) || ufc_walking(b.state) || (held != 0 && b.id == held && b.state == UfcState::FINAL))
      return true;
  }
  return false;
}

// Whether F1, Golf and UFC go by the Live games chips (live_sports.h) or by
// the driver, golfers and fighters the owner follows. live: the panel runs
// Live games. Favorite teams runs as Live games in two cases: with no team
// picked (no_team), where the picks still count, since the driver, golfers
// and fighters aren't teams; and while a sport playlist plays (sport_list),
// which goes by the chips as Live games does.
inline bool sport_by_chips(bool live, bool no_team, bool sport_list) { return live && (!no_team || sport_list); }

// Whether F1 still holds off After the game: a session about to start or
// running. Its result stays on the Scoreboard for hours after (f1_active),
// and After the game doesn't wait for that. ESPN keeps a race "in" about 18
// minutes past the flag, so the podium is up first.
inline bool f1_holds(const F1Weekend &w, int64_t now, bool follows_driver) {
  return f1_on_for(w, now, follows_driver) && w.s[f1_active(w, now)].state != F1State::POST;
}

// Whether a race, F1's or a racing board's, goes to sport_want as on. Its
// result stays on the Scoreboard for hours after (f1_active), but not in front
// of a golf round being played: with one on (golf), only a session about to
// start or running counts.
inline bool f1_wants(const F1Weekend &w, int64_t now, bool follows_driver, bool golf) {
  return golf ? f1_holds(w, now, follows_driver) : f1_on_for(w, now, follows_driver);
}

// What a racing board (racing_board.h) has on: its race over and the result
// shown, or on the grid, under way or ended with the result still to show.
enum class BoardOn : uint8_t { NO, OVER, RACE };

// shown: the race whose result has had a run to itself (BoardClock). golf: as
// in f1_wants.
inline BoardOn board_on_for(const F1Weekend &w, RacingId shown, int64_t now, bool follows_driver, bool golf = false) {
  if (!f1_wants(w, now, follows_driver, golf))
    return BoardOn::NO;
  return shown == w.s[f1_active(w, now)].comp ? BoardOn::OVER : BoardOn::RACE;
}

// How long a board has the page while another has something to show: once
// through its three scenes, or a result's four screens.
constexpr uint32_t kBoardRunMs = 45000;

// Which of n boards goes up, -1 for none: one in the middle of its run, then
// a race before a result, and two the same take turns. A live game's turns cut
// a run short, so it goes on after them: without that the second of two races
// would never get to its result.
// cur: the one up now, -1 for none.
// away_ms: how long since each was last drawn, UINT32_MAX for never.
// run_ms: how much of its run each has drawn, over many turns if it takes them.
inline int board_turn(const BoardOn *on, const uint32_t *away_ms, const uint32_t *run_ms, int n, int cur) {
  if (cur >= 0 && on[cur] != BoardOn::NO && run_ms[cur] < kBoardRunMs)
    return cur;
  auto rank = [&](int i) { return run_ms[i] > 0 && run_ms[i] < kBoardRunMs ? 3 : (int) on[i]; };
  int best = -1;
  for (int i = 0; i < n; i++)
    if (on[i] != BoardOn::NO &&
        (best < 0 || rank(i) > rank(best) || (rank(i) == rank(best) && away_ms[i] > away_ms[best])))
      best = i;
  return best;
}

// Which of the three goes up: the shortest that is on (a bout, then a race,
// then a golf round), also over a longer one already up, so the long one
// never keeps a short one off the board. The longer one comes back after it.
// Of two races, F1's and a racing board's, the one up stays while it is still
// on. board: the racing board that is on (board_turn), which can change while
// one is up.
inline SportUp sport_want(SportUp cur, bool f1, bool golf, bool ufc, SportUp board = SportUp::NONE) {
  if (ufc)
    return SportUp::UFC;
  if (f1 && !(board != SportUp::NONE && sport_is_race_board(cur)))
    return SportUp::F1;
  if (kRacingBoards && board != SportUp::NONE)
    return board;
  if (golf)
    return SportUp::GOLF;
  return SportUp::NONE;
}

// Whether an F1 or UFC read may start now (gameday.cpp, the main loop's
// read gates). On a picked page, or with the screen dark, no board read is
// waiting (paused), so it goes at once. Off one, it waits while the board's
// reads go first after a settings change (side_wait) and then goes in a gap
// before the board's next poll, as the ticker's day reads do (quiet_ms,
// strip_quiet_ms_; kStripGapMs). The weather's 25 s gap (weather.h
// wx_gap_ok) never comes while a favorite is live or under Live games' 10 s
// poll, so with that gap F1 said "Waiting for timing" for a team's whole
// game and a followed fighter's bout dropped off the Scoreboard.
inline bool sport_read_may_start(bool paused, bool side_wait, uint32_t quiet_ms) {
  return paused || (!side_wait && quiet_ms >= kStripGapMs);
}

// The UFC page coming up again (ufc_tick_): whether the last failed read's
// wait is let go, so the page reads at once. The page is up only for a
// fighter followed, whose card is read with the page down too (ufc_watch_),
// so taking turns with a live game, each turn letting it go, would retry a
// failing read every turn. It goes only when the page was down longer than
// that wait (down_ms: millis() when it went down, 0 if it never was up), and
// never when ESPN refused reads (throttled): that wait stands.
inline bool ufc_up_clears_fail(bool throttled, uint32_t down_ms, uint32_t now, uint32_t backoff_ms) {
  return !throttled && down_ms != 0 && now - down_ms >= backoff_ms;
}

// Game-day wake's start for F1 and the race board: a race, sprint or qualifying
// session is lead minutes away or less, as a team's kickoff is. From its
// listed start on, f1_holds has it, late or not.
inline const F1Session *f1_near_session(const F1Weekend &w, int64_t now, uint8_t lead, bool follows_driver) {
  if (!follows_driver || !w.valid)
    return nullptr;
  for (uint8_t i = 0; i < w.ns; i++) {
    const F1Session &x = w.s[i];
    if (x.state == F1State::PRE && f1_counts(x.kind) && f1_timed(x) && x.start > now &&
        x.start - now <= (int64_t) lead * 60)
      return &x;
  }
  return nullptr;
}
inline bool f1_near(const F1Weekend &w, int64_t now, uint8_t lead, bool follows_driver) {
  return f1_near_session(w, now, lead, follows_driver) != nullptr;
}

// The session Game-day wake is for, by ESPN's id: the one on, else the one
// about to start. 0 for none.
inline uint64_t f1_due(const F1Weekend &w, int64_t now, uint8_t lead, bool follows_driver) {
  const F1Session *x = f1_holds(w, now, follows_driver) ? &w.s[f1_active(w, now)]
                                                         : f1_near_session(w, now, lead, follows_driver);
  return x == nullptr ? 0 : x->comp != 0 ? (uint64_t) x->comp : 1;
}

// And for UFC, where ESPN gives only the start of a bout's part of the card:
// a followed fighter's bout is the next to be fought, once the bout before it
// is over. For the night's first bout, that start is lead minutes away or
// less. A bout ESPN leaves on the card unfought isn't next for ever.
constexpr int64_t kUfcPartS = 6 * 3600;
inline const UfcBout *ufc_near_bout(const UfcCard &c, const UfcFollow &f, int64_t now, uint8_t lead) {
  if (!c.valid)
    return nullptr;
  for (uint8_t i = 0; i < c.n; i++) {
    const UfcBout &b = c.bout[i];
    if (b.state == UfcState::FINAL || b.state == UfcState::CANCELED)
      continue;
    if (b.state != UfcState::SCHEDULED || !ufc_mine(b, f) || b.start == 0 || now - b.start >= kUfcPartS)
      return nullptr;
    return (ufc_underway(c) || b.start - now <= (int64_t) lead * 60) ? &b : nullptr;
  }
  return nullptr;
}
inline bool ufc_near(const UfcCard &c, const UfcFollow &f, int64_t now, uint8_t lead) {
  return ufc_near_bout(c, f, now, lead) != nullptr;
}

// The bout Game-day wake is for, by ESPN's id: the next one, also while the
// result of the one before it is still up, else the one on. 0 for none.
inline uint64_t ufc_due(const UfcCard &c, const UfcFollow &f, uint32_t held, int64_t now, uint8_t lead) {
  const UfcBout *b = ufc_near_bout(c, f, now, lead);
  if (b == nullptr)
    b = ufc_on_bout(c, f, held);
  return b == nullptr ? 0 : b->id != 0 ? b->id : 1;
}

// Whether what a sport last read (valid) says what is on now. On a dark screen
// the read that got it (ok_ms, 0 for none) has to be recent: the panel may
// have stopped reading in the middle of a race days ago. The slowest reads
// on the day are UFC's and golf's, every 30 minutes. Lit, a page coming up
// clears ok_ms to read again and keeps what it has meanwhile.
constexpr uint32_t kSportFreshMs = 40 * 60 * 1000;
inline bool sport_fresh(uint32_t ok_ms, uint32_t now) { return ok_ms != 0 && now - ok_ms <= kSportFreshMs; }
inline bool sport_read_known(bool dark, bool valid, uint32_t ok_ms, uint32_t now) {
  return valid && (!dark || sport_fresh(ok_ms, now));
}

// The same for a race on a lit screen. Its live timing is read from another
// address than the weekend: while that still says the session on now is under
// way, the race counts with the weekend's reads failing.
inline bool race_fresh(const F1Weekend &w, const F1Race &r, uint32_t week_ok_ms, uint32_t round_ok_ms, uint32_t now_ms,
                       int64_t now) {
  if (sport_fresh(week_ok_ms, now_ms))
    return true;
  const int s = f1_active(w, now);
  return s >= 0 && r.state == F1State::IN && r.comp == w.s[s].comp && sport_fresh(round_ok_ms, now_ms);
}

// What the tours read say about golf, one golf_look for each.
struct GolfLook {
  bool on{false};     // a round is on
  bool due{false};    // and a followed golfer is on the course in it
  bool known{true};   // every tour was read lately enough to tell, on a dark screen
  bool fresh{false};  // on, by a leaderboard that isn't old (kGolfOldSecs)
  bool mine{false};   // due, by one that isn't

  void add(const GolfLook &tour) {
    this->on = this->on || tour.on;
    this->due = this->due || tour.due;
    this->known = this->known && tour.known;
    this->fresh = this->fresh || tour.fresh;
    this->mine = this->mine || tour.mine;
  }
};
// live: by the Golf chip, not the followed golfers. ok_ms and now_ms: as for
// sport_read_known. now: the clock.
inline void golf_look(GolfLook &g, const GolfBoard &b, bool live, bool dark, uint32_t ok_ms, uint32_t now_ms,
                      int64_t now) {
  // One tour's old board doesn't hide another's
  if (!sport_read_known(dark, b.valid, ok_ms, now_ms)) {
    g.known = false;
    return;
  }
  const bool due = golf_on_course(b), on = live ? golf_round_on(b) : golf_on_for(b);
  const bool fresh = now - b.read_epoch <= kGolfOldSecs;
  g.on = g.on || on;
  g.due = g.due || due;
  g.fresh = g.fresh || (on && fresh);
  g.mine = g.mine || (due && fresh);
}

// One sport for After the game and Game-day wake. shown: the Scoreboard puts
// it up at all, by a pick or a chip. known: sport_read_known. due: the id of
// the session or bout, 0 for none due. Golf has no id to tell one golfer's
// round from another's, so 1. mine: the one on has a driver, golfer or fighter
// the owner follows, not only a chip. fresh: by a read recent enough to keep a
// dimmed night bright, an update waiting and the page up (sport_shows). After
// the game and the wake don't ask: a panel they turned off over failing reads
// wouldn't come back for the rest of the race.
static_assert(kLiveSportsAll < (1u << kSportBits), "a new sport needs a place in SportsOn::event");
inline void sport_note(SportsOn &s, uint8_t bit, bool shown, bool known, bool on, uint64_t due,
                       bool mine, bool fresh = true) {
  if (!shown || known)
    s.read |= bit;
  if (!shown || !known)
    return;
  if (on)
    s.on |= bit;
  if (on && !fresh)
    s.old |= bit;
  if (on && mine && fresh)
    s.mine |= bit;
  if (due == 0)
    return;
  s.due |= bit;
  for (uint8_t i = 0; i < kSportBits; i++)
    if (bit == (1u << i))
      s.event[i] = due;
}

// Whether the Scoreboard may have the sport's page up: not for a race or a bout
// whose last good read is too old, which would keep the owner's teams off with
// a page that has nothing to show. Its reads go on with the page down, and the
// first that works brings it back: for a race the weekend's, since its live
// timing is read only with the page up. A result the weekend has read isn't on,
// so it is never old. One that only the timing has goes with the weekend's old
// reads: nothing would say when its hours are over.
inline bool sport_shows(const SportsOn &s, uint8_t bit) { return (s.old & bit) == 0; }

// sport_note for golf, whose followed golfers can be on several tours. on:
// the page is up. known: every tour's read is recent. One tour's round can
// have the page up while another's reads fail, and that says nothing of the
// other's golfer: the wake keeps that they were turned off by hand.
inline void golf_note(SportsOn &s, bool shown, bool known, bool on, bool due, bool mine, bool fresh = true) {
  sport_note(s, kLiveGolf, shown, known || on, on, due ? 1 : 0, mine, fresh);
  if (shown && !known && !due)
    s.read &= (uint8_t) ~kLiveGolf;
}

// A switch waits while the page on the screen plays something it would cut
// off (busy: a team's celebration, a golf film, an F1 moment, a bout's
// result), but no longer than this from when it was due: the longest are an
// F1 podium and a decision's result with the judges' cards, 14 seconds each,
// and a walk-off with the win after it, 14.5.
constexpr uint32_t kSportBusyMaxMs = 15 * 1000;

struct SportTurn {
  SportUp up{SportUp::NONE};
  uint32_t since_ms{0};  // millis() when `up` last changed
  bool waiting{false};   // a switch is due and waits for the page on the screen
  uint32_t due_ms{0};    // millis() when that wait began
};

// One step: what the Scoreboard shows now. want: sport_want's pick.
// team_live: a game of the owner's teams is live on the board; the board and
// the sport then take turns, each switch_ms long, starting from when `up`
// last changed. busy: the page on the screen is in the middle of something
// (kSportBusyMaxMs). True when `up` changed.
inline bool sport_step(SportTurn &t, SportUp want, bool team_live, uint32_t now, uint32_t switch_ms,
                       bool busy = false) {
  SportUp next = t.up;
  if (want == SportUp::NONE)
    next = SportUp::NONE;
  else if (!team_live)
    next = want;
  else if (t.up != SportUp::NONE && t.up != want)
    next = want;  // another sport took over the sport's turn: no new turn
  else if (now - t.since_ms >= switch_ms)
    next = t.up == SportUp::NONE ? want : SportUp::NONE;
  if (next == t.up) {
    t.waiting = false;
    return false;
  }
  if (busy) {
    if (!t.waiting) {
      t.waiting = true;
      t.due_ms = now;
    }
    if (now - t.due_ms < kSportBusyMaxMs)
      return false;
  }
  t.waiting = false;
  const bool keep_turn = t.up != SportUp::NONE && next != SportUp::NONE;
  t.up = next;
  if (!keep_turn)
    t.since_ms = now;
  return true;
}

// A press on the remote while a race, a round or a bout is on: the button's
// own pick has the screen, and what was on doesn't take it back. A session, a
// round or a bout that starts later comes up as ever.
//
// What was on is what the panel finds on within this long of the press: from
// a picked page or a dark screen its last reads can be hours old, and the new
// ones take a while to come in.
constexpr uint32_t kPressLookMs = 2 * 60 * 1000;
enum : uint8_t { kHeldF1 = 0, kHeldUfc = 1, kHeldGolf = 2, kHeldBoards = kHeldGolf + kGolfSlots };
constexpr uint8_t kHeldMax = kHeldBoards + 2;  // F1, UFC, each golf tour, each racing board

struct SportHeld {
  std::array<uint64_t, kHeldMax> id{};  // what each place holds off, 0 for nothing
  uint32_t at_ms{0};
  bool look{false};   // inside kPressLookMs
  bool golf{false};   // the button is set to golf, which then isn't held off
  bool now{false};    // no switch has been made for the press yet: it waits for nothing
  uint8_t alone{0};   // the favorite whose game has the board to itself, 0 for none (games_page.cpp)

  void press(uint32_t ms, bool on_golf, uint8_t fav) {
    *this = SportHeld{};
    this->at_ms = ms;
    this->look = this->now = true;
    this->golf = on_golf;
    this->alone = fav;
  }
  bool any() const {
    for (uint64_t i : this->id)
      if (i != 0)
        return true;
    return this->look || this->alone != 0;
  }
  // The session, round or bout `on` (0 for none) stays off the screen. Asked
  // in five places a tick, so one copy of it in flash.
  __attribute__((noinline)) bool holds(uint8_t place, uint64_t on, uint32_t ms) {
    if (on == 0 || place >= kHeldMax)
      return false;
    if (this->look && ms - this->at_ms >= kPressLookMs)
      this->look = false;
    if (this->look && !(this->golf && place >= kHeldGolf && place < kHeldBoards))
      this->id[place] = on;
    return this->id[place] == on;
  }
};

// Whether a race or a bout may have the screen: one is on (id, 0 for none), no
// press took it down, and its reads haven't stopped. The press is asked first:
// it holds off what was on, also when its reads come back later.
inline bool sport_free(SportHeld &h, uint8_t place, uint64_t id, const SportsOn &s, uint8_t bit, uint32_t ms) {
  return id != 0 && !h.holds(place, id, ms) && sport_shows(s, bit);
}

// What tells one round from the next for SportHeld, a playoff being part of
// the round it follows.
inline uint64_t golf_round_id(const GolfBoard &b) {
  return ((uint64_t) b.event_id << 8) | (uint8_t) (b.playoff && b.round > 1 ? b.round - 1 : b.round) | (1ull << 63);
}
// sport_free for one tour's round. tour: that tour's own look, so one's failing
// reads don't take another's round down. held: the tours a press took down.
inline bool golf_free(SportHeld &h, uint8_t slot, const GolfBoard &b, const GolfLook &tour, uint32_t ms,
                      uint8_t &held) {
  if (!tour.on)
    return false;
  if (h.holds(kHeldGolf + slot, golf_round_id(b), ms)) {
    held |= (uint8_t) (1u << slot);
    return false;
  }
  return tour.fresh;
}
// And one race weekend's session from the next.
inline uint64_t f1_session_id(const F1Weekend &w, int64_t now, bool follows_driver) {
  if (!f1_on_for(w, now, follows_driver))
    return 0;
  const uint64_t comp = (uint64_t) w.s[f1_active(w, now)].comp;
  return comp != 0 ? comp : 1;
}
// In Live games the UFC chip is for the whole card, so the card is held; a
// followed fighter's bout is held on its own.
inline uint64_t ufc_held_id(const UfcCard &c, const UfcFollow &f, uint32_t held, bool chip) {
  if (chip)
    return ufc_any_on(c, held) ? (1ull << 63) | c.event : 0;
  const UfcBout *b = ufc_on_bout(c, f, held);
  return b == nullptr ? 0 : b->id != 0 ? b->id : 1;
}

// How long a sport has had the screen in the board's place so far, 0 with the
// board up.
inline uint32_t sport_hid_ms(const SportTurn &t, uint32_t now) {
  return t.up == SportUp::NONE ? 0 : now - t.since_ms;
}

// Two games taking turns on the board (Two games at once, Live games) and the
// board taking turns with a sport all run on Switch every. A game's turn
// stands still while a sport hides the board, or the same game tends to be up
// each time the board comes back and the other is hardly seen. since: when the
// game's turn began; hid: how long the board has been hidden, up to now. The
// answer is `since` moved on by the part of the turn nobody saw. In
// milliseconds or seconds, all three the same.
template<typename T> inline T turn_since(T since, T hid, T now) {
  const T age = now - since;
  return since + (age < hid ? age : hid);
}

// Whether a sport that is up needs its page put back: Showing is on the
// Scoreboard and the board's own page is on the screen. Picking Scoreboard
// again (Home Assistant's select, an app) makes the page manager load the
// board's page over the sport's, though nothing about the turn changed.
inline bool sport_reshow(SportUp up, bool on_board, bool board_page_shown) {
  return up != SportUp::NONE && on_board && board_page_shown;
}

// Whether the board's own page is the one on the screen, where a celebration
// plays. Showing stays on Scoreboard while a sport's page or two or four games
// are up in the board's place.
inline bool board_page_up(Showing showing, SportUp up) { return showing == Showing::BOARD && up == SportUp::NONE; }

// Whether the screen is the effect's that After the game puts up between
// games: it is up (ours), or has stepped aside for something that ends, when
// it isn't wanted. Wanted and not up, a one-off took it down (the boot button,
// an install, QC; pages/effects.yaml): the board then has the screen until the
// effect's next chance to come up. mark: the heat or power mark, which keeps
// it down.
inline bool fx_has_screen(bool between, bool want, bool ours, bool mark) { return between && !mark && (ours || !want); }

// Which between-games cards may take a turn. They draw on the board's own
// page, so a turn taken while another page has the screen is one nobody
// sees, and it uses up the message's place or a new picture's first showing.
// They wait instead, places kept. fx_between: After the game has an effect
// up, or its place on the board while the effect steps aside, which it does
// for the message card and the pictures of these (gameday.cpp,
// fx_between_check_). keep: Keep score has the screen, over all of them.
enum class CardTurns : uint8_t { NONE, OVER_EFFECT, ALL };
inline CardTurns card_turns(Showing showing, SportUp up, bool fx_between, bool keep = false) {
  if (keep || showing == Showing::PICKED || up != SportUp::NONE)
    return CardTurns::NONE;
  if (fx_between)
    return CardTurns::OVER_EFFECT;
  return showing == Showing::BOARD ? CardTurns::ALL : CardTurns::NONE;
}

}  // namespace espn
