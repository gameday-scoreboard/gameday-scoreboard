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

#include <cstdint>

#include "golf.h"
#include "racing.h"
#include "score_strip.h"
#include "ufc.h"

namespace espn {

// What the Scoreboard has up of the three: 0 the board itself. GAMES, two or
// four games at once (games_feed.h), goes up in the board's place, so it
// takes the board's turns and is never in SportTurn.
enum class SportUp : uint8_t { NONE = 0, F1 = 1, GOLF = 2, UFC = 3, GAMES = 4 };

inline const char *sport_up_word(SportUp s) {
  switch (s) {
    case SportUp::F1:
      return "F1";
    case SportUp::GOLF:
      return "Golf";
    case SportUp::UFC:
      return "UFC";
    case SportUp::GAMES:
      return "the games";
    default:
      return "the board";
  }
}

// F1: a race, a sprint or a qualifying session is on (f1_active: from just
// before its start to a while after the flag, for the podium) and the owner
// follows a driver. Practice isn't put up on its own.
inline bool f1_on_for(const F1Weekend &w, int64_t now, bool follows_driver) {
  if (!follows_driver)
    return false;
  const int s = f1_active(w, now);
  if (s < 0)
    return false;
  const F1Kind k = w.s[s].kind;
  return k == F1Kind::RACE || k == F1Kind::SPRINT || k == F1Kind::QUALI;
}

// Golf: a round is being played and a golfer the owner follows is on the
// course: started the round (thru 1 to 17) and not cut or out.
inline bool golf_on_for(const GolfBoard &b) {
  if (!b.valid || !b.round_live)
    return false;
  for (const GolfRow &r : b.rows)
    if (r.favorite && r.gone == GolfGone::NO && r.thru >= 1 && r.thru < 18)
      return true;
  return false;
}

// UFC: a fighter the owner follows is walking out, fighting, or in the bout
// that just ended (held: the caller keeps it ufc_hold_ms, as the page does).
// Only the fighters: Fight cards alone doesn't put the page up.
inline bool ufc_on_for(const UfcCard &c, const UfcFollow &f, uint32_t held) {
  if (!c.valid)
    return false;
  for (uint8_t i = 0; i < c.n; i++) {
    const UfcBout &b = c.bout[i];
    if (!ufc_mine(b, f))
      continue;
    if (ufc_on(b.state) || ufc_walking(b.state))
      return true;
    if (held != 0 && b.id == held && b.state == UfcState::FINAL)
      return true;
  }
  return false;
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

// Which of the three goes up: the one up stays while it is still on, else
// the shortest first (a bout, then a race, then a golf round), so the long
// one never keeps a short one off the board.
inline SportUp sport_want(SportUp cur, bool f1, bool golf, bool ufc) {
  if ((cur == SportUp::F1 && f1) || (cur == SportUp::GOLF && golf) || (cur == SportUp::UFC && ufc))
    return cur;
  if (ufc)
    return SportUp::UFC;
  if (f1)
    return SportUp::F1;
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

struct SportTurn {
  SportUp up{SportUp::NONE};
  uint32_t since_ms{0};  // millis() when `up` last changed
};

// One step: what the Scoreboard shows now. want: sport_want's pick.
// team_live: a game of the owner's teams is live on the board; the board and
// the sport then take turns, each switch_ms long, starting from when `up`
// last changed. True when `up` changed.
inline bool sport_step(SportTurn &t, SportUp want, bool team_live, uint32_t now, uint32_t switch_ms) {
  SportUp next = t.up;
  if (want == SportUp::NONE)
    next = SportUp::NONE;
  else if (!team_live)
    next = want;
  else if (t.up != SportUp::NONE && t.up != want)
    next = want;  // another sport took over the sport's turn: no new turn
  else if (now - t.since_ms >= switch_ms)
    next = t.up == SportUp::NONE ? want : SportUp::NONE;
  if (next == t.up)
    return false;
  const bool keep_turn = t.up != SportUp::NONE && next != SportUp::NONE;
  t.up = next;
  if (!keep_turn)
    t.since_ms = now;
  return true;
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

}  // namespace espn
