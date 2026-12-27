// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A win of the owner's team read while the board's own page isn't up: a golf
// round, a race or a bout has its turn (sport_turn.h), or two or four games
// are on the screen (games_feed.h). The win screen takes the whole screen for
// as long as it plays, then what was up comes back. Two wins close together
// play one after the other. A final with no celebration, a loss or a tie,
// takes the screen the same way as the plain board, and holds the board when a
// sport waits to take it over. Until its time is up no between-games card and
// no other favorite's game takes its place. Any other score stays where it is.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <array>
#include <cstdint>

#include "celebrate.h"
#include "sport_turn.h"

namespace espn {

constexpr uint32_t kPlainFinalMs = 10 * 1000;  // under kSportBusyMaxMs, so a waiting sport lets it finish

// Whether a read ends the game that was on.
inline bool ends_game(const GameSnapshot &prev, const GameSnapshot &cur) {
  return prev.valid && cur.valid && prev.event_id == cur.event_id && prev.state == GameState::IN &&
         cur.state == GameState::POST && cur.completed;
}

// Whether a read ends the game of the team the board follows with nothing to
// celebrate: a loss, a tie, or any final with Celebrations off. followed: the
// board has a side. rival: the other side is a favorite too, whose win is
// celebrated as big.
inline bool plain_final(const GameSnapshot &prev, const GameSnapshot &cur, bool followed, bool rival, bool off) {
  if (!followed || !ends_game(prev, cur))
    return false;
  const int margin = celeb_margin(cur);
  return off || margin == 0 || (margin < 0 && !rival);
}

struct WinTurns {
  std::array<CelebPlan, 4> next;  // the finals waiting, the first one first
  uint8_t n{0};
  bool on{false};  // a win has the screen, over whatever page has the turn
  bool plain_on{false};  // what has it, or had it last, is a plain final
  uint32_t on_ms{0};
  uint32_t play_ms{0};
  uint32_t due_ms{0};  // when the first of them began to wait
  uint32_t plain_event{0};  // the last game whose plain final was taken, once however often it is drawn
  uint32_t held_ms{0};      // when a plain final began to hold the board, 0 for none

  void add(const CelebPlan &win, uint32_t now) {
    if (win.duration_ms == 0 || this->n >= this->next.size())
      return;
    if (this->n == 0)
      this->due_ms = now;
    this->next[this->n++] = win;
  }

  // The plain final of the board's game (plain_final). Under a sport's page it
  // waits its turn as a win does, on the board it only holds a sport back, and
  // under two or four games it stays in its own spot.
  void add_plain(uint32_t event, SportUp turn, bool games, uint32_t now) {
    if (event == this->plain_event)
      return;
    this->plain_event = event;
    if (turn != SportUp::NONE) {
      CelebPlan plain;
      plain.duration_ms = kPlainFinalMs;
      this->add(plain, now);
    } else if (!games) {
      this->held_ms = now == 0 ? 1 : now;
    }
  }

  bool holds(uint32_t now) const { return this->held_ms != 0 && now - this->held_ms < kPlainFinalMs; }

  // A plain final waits for the screen, has it or holds the board: the cards
  // stay down, and Favorite teams stays on its game (keeps). Until step() has
  // taken it down, so no card flashes up before the page that comes next.
  bool plain_up() const {
    bool up = this->held_ms != 0 || (this->on && this->plain_on);
    for (uint8_t i = 0; i < this->n; i++)
      up = up || this->next[i].kind == CelebKind::NONE;
    return up;
  }

  // One is on the screen or about to be. The owner's list of screens stays on
  // the Scoreboard for it (rotation_screen.cpp): off it, step() drops them.
  bool showing() const { return this->on || this->n != 0 || this->held_ms != 0; }

  bool keeps(uint32_t event) const { return event == this->plain_event && this->plain_up(); }

  // The game on the board now. Another one, picked by the owner, has no use
  // for the plain final of the last.
  void board_game(uint32_t event) {
    if (event == this->plain_event)
      return;
    this->held_ms = 0;
    if (this->plain_on)
      this->play_ms = 0;
    uint8_t kept = 0;
    for (uint8_t i = 0; i < this->n; i++) {
      if (this->next[i].kind != CelebKind::NONE)
        this->next[kept++] = this->next[i];
    }
    this->n = kept;
  }

  bool over(uint32_t now) const { return this->on && now - this->on_ms >= this->play_ms; }

  // One step. board: the Scoreboard is up on a lit screen; off it, a win is
  // one nobody would see, so none is kept. busy: the page up plays something
  // a win would cut off (kSportBusyMaxMs), which it waits for. True when a win
  // starts now, with its show in `win`, of kind NONE for a plain final.
  bool step(bool board, bool busy, uint32_t now, CelebPlan &win) {
    if (this->held_ms != 0 && (!board || !this->holds(now)))
      this->held_ms = 0;
    if (!board) {
      this->n = 0;
      this->on = false;
      return false;
    }
    const bool ended = this->over(now);
    if (this->on && !ended)
      return false;
    this->on = false;
    if (this->n == 0 || (!ended && busy && now - this->due_ms < kSportBusyMaxMs))
      return false;
    win = this->next[0];
    for (uint8_t i = 1; i < this->n; i++)
      this->next[i - 1] = this->next[i];
    this->n--;
    this->on = true;
    this->on_ms = now;
    this->play_ms = win.duration_ms;
    this->plain_on = win.kind == CelebKind::NONE;
    return true;
  }
};

// The page on the screen: the board's own for a win, else a sport's in its
// turn, else two or four games, else the board's.
inline SportUp page_up(SportUp turn, bool games, bool win) {
  if (win)
    return SportUp::NONE;
  return turn == SportUp::NONE && games ? SportUp::GAMES : turn;
}

}  // namespace espn
