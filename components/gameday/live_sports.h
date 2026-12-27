// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// F1, Golf and UFC as chips in Live games, beside the leagues: with one on,
// the Scoreboard puts that sport's page up while a race, a round or a bout is
// on (sport_turn.h), taking turns with the live game on the board.
// /gameday/set's livesp, the state's livesp and the settings backup's carry
// them as text: "f1,golf,ufc", any of them in any order, "" for none.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>

#include "league_switches.h"

namespace espn {

constexpr uint8_t kLiveF1 = 1;
constexpr uint8_t kLiveGolf = 2;
constexpr uint8_t kLiveUfc = 4;
constexpr uint8_t kLiveNascar = 8;
constexpr uint8_t kLiveIndycar = 16;
constexpr uint8_t kLiveSportsAll = kLiveF1 | kLiveGolf | kLiveUfc | (LEAGUE_NASCAR() ? kLiveNascar : 0) |
                                   (LEAGUE_INDYCAR() ? kLiveIndycar : 0);
constexpr size_t kLiveSportsText = LEAGUE_INDYCAR() ? 32 : LEAGUE_NASCAR() ? 24 : 16;

// "f1,ufc" to its bits. Unknown words and spaces are skipped, as live= skips
// a league it doesn't know.
inline uint8_t live_sports_from_keys(const std::string &keys) {
  uint8_t mask = 0;
  size_t start = 0;
  while (start <= keys.size()) {
    size_t comma = keys.find(',', start);
    if (comma == std::string::npos)
      comma = keys.size();
    std::string key = keys.substr(start, comma - start);
    while (!key.empty() && key.front() == ' ')
      key.erase(0, 1);
    while (!key.empty() && key.back() == ' ')
      key.pop_back();
    if (key == "f1")
      mask |= kLiveF1;
    else if (key == "golf")
      mask |= kLiveGolf;
    else if (key == "ufc")
      mask |= kLiveUfc;
#if LEAGUE_NASCAR()
    else if (key == "nascar")
      mask |= kLiveNascar;
#endif
#if LEAGUE_INDYCAR()
    else if (key == "indycar")
      mask |= kLiveIndycar;
#endif
    start = comma + 1;
  }
  return mask;
}

// The bits as text, in the chips' order: "f1,golf,ufc".
inline void live_sports_keys(uint8_t mask, char out[kLiveSportsText]) {
  out[0] = '\0';
  const char *const keys[] = {"f1", "golf", "ufc",
#if LEAGUE_NASCAR()
                              "nascar",
#endif
#if LEAGUE_INDYCAR()
                              "indycar",
#endif
  };
  const uint8_t bits[] = {kLiveF1, kLiveGolf, kLiveUfc,
#if LEAGUE_NASCAR()
                          kLiveNascar,
#endif
#if LEAGUE_INDYCAR()
                          kLiveIndycar,
#endif
  };
  for (size_t i = 0; i < sizeof(bits); i++) {
    if (!(mask & bits[i]))
      continue;
    if (out[0] != '\0')
      strcat(out, ",");
    strcat(out, keys[i]);
  }
}

// Looks for two or four games (games_feed.h GamesLook).
constexpr int kGamesLooks = 3;

// Saved under its own preference key (gameday.h SportPick).
struct PrefsLiveSports {
  uint8_t mask;
  uint8_t games;  // Games at once: 2 or 4, anything else one (games_feed.h games_at_once)
  uint8_t look;   // Games at once: how they are drawn, a GamesLook, 0 in one saved before it
  uint8_t spare;
};
static_assert(sizeof(PrefsLiveSports) == 4,
              "PrefsLiveSports is saved: a new size needs a new preference key or a migration, not a new number");

}  // namespace espn
