// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// ESPN sometimes calls a live game over, off or nothing at all for a while and
// then takes it back: a last play put back on the clock, a rain delay it words
// as suspended. The team's page and the day's list go on without the game, and
// the next read of those can be hours away. So the game last seen live gets a
// look of its own now and then after it stops being live. Pure, with no
// ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>

#include "espn_parse.h"

namespace espn {

// How long after the last look the next one is due, `age` after the game was
// last read live. 0 for never again. Close together at first, for a final
// taken back within minutes. A game ESPN didn't call completed (suspended,
// postponed) can go on later the same evening. At most 9 reads for a final
// and 51 for the others.
inline uint32_t last_live_every_ms(uint32_t age, bool completed) {
  const uint32_t minute = 60u * 1000u;
  if (age < 15 * minute)
    return 3 * minute;
  return age < (completed ? 60u : 8u * 60u) * minute ? 10 * minute : 0;
}

// The game last read live, by the board in Live games or by one favorite.
// Main loop only. Times are millis(); the ages are taken by subtraction, and
// an hour (or eight) after the last live read the record is forgotten, long
// before the counter comes round.
struct LastLive {
  Schedule game;
  uint32_t our_id{0};
  uint32_t live_ms{0};  // the last read that found it live
  uint32_t look_ms{0};  // the last look since, or live_ms
  bool completed{true};

  void live(const Schedule &s, uint32_t our, uint32_t now) {
    if (this->game.event_id != s.event_id)
      this->game = s;
    this->our_id = our;
    this->live_ms = this->look_ms = now;
    this->completed = true;
  }
  // A read of a game that isn't live now: what ESPN calls it.
  void read(const GameSnapshot &g) {
    if (g.valid && g.event_id == this->game.event_id && g.state == GameState::POST)
      this->completed = g.completed;
  }
  // Milliseconds until the next look, 0 when it is due, UINT32_MAX for none.
  uint32_t due_in(uint32_t now) const {
    if (this->game.event_id.empty())
      return UINT32_MAX;
    const uint32_t every = last_live_every_ms(now - this->live_ms, this->completed);
    if (every == 0)
      return UINT32_MAX;
    const uint32_t age = now - this->look_ms;
    return age >= every ? 0 : every - age;
  }
  // due_in, and forgets a game with no looks left.
  bool due(uint32_t now) {
    const uint32_t in = this->due_in(now);
    if (in == UINT32_MAX)
      this->game.event_id.clear();
    return in == 0;
  }
};

}  // namespace espn
