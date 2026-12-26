// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// A win of the owner's team read while the board's own page isn't up: a golf
// round, a race or a bout has its turn (sport_turn.h), or two or four games
// are on the screen (games_feed.h). The win screen takes the whole screen for
// as long as it plays, then what was up comes back. Two wins close together
// play one after the other. Only wins: any other score stays where it is.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <array>
#include <cstdint>

#include "celeb_plan.h"
#include "sport_turn.h"

namespace espn {

struct WinTurns {
  std::array<CelebPlan, 4> next;  // the wins waiting, the first one first
  uint8_t n{0};
  bool on{false};  // a win has the screen, over whatever page has the turn
  uint32_t on_ms{0};
  uint32_t play_ms{0};
  uint32_t due_ms{0};  // when the first of them began to wait

  void add(const CelebPlan &win, uint32_t now) {
    if (win.kind == CelebKind::NONE || this->n >= this->next.size())
      return;
    if (this->n == 0)
      this->due_ms = now;
    this->next[this->n++] = win;
  }

  bool over(uint32_t now) const { return this->on && now - this->on_ms >= this->play_ms; }

  // One step. board: the Scoreboard is up on a lit screen; off it, a win is
  // one nobody would see, so none is kept. busy: the page up plays something
  // a win would cut off (kSportBusyMaxMs), which it waits for. True when a win
  // starts now, with its show in `win`.
  bool step(bool board, bool busy, uint32_t now, CelebPlan &win) {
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
