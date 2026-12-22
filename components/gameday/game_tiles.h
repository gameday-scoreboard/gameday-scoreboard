// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Two or four games on one screen: which games get a spot, and which of them
// gets the big one. A live game keeps its spot until it ends, so scores
// don't jump around; only the big spot trades places.
//
// No ESPHome includes, so the host tests compile it directly
// (tests/test_game_tiles.cpp). Nothing here allocates.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace espn {

constexpr size_t kTilesMax = 4;
constexpr uint8_t kTileNotFav = 255;
// A game that just ended keeps its spot this long, so the final is seen.
constexpr uint32_t kTileFinalHoldS = 120;
// The big spot stays put this long, unless another game scores.
constexpr uint32_t kHotDwellMs = 30u * 1000;
// After a score takes the big spot, it stays at least this long.
constexpr uint32_t kHotScoreMs = 15u * 1000;

enum class TileState : uint8_t { LIVE, PRE, FINAL };

// One game that could take a spot. event points at the caller's text.
struct TileGame {
  const char *event{""};
  TileState state{TileState::LIVE};
  uint8_t fav{kTileNotFav};  // the owner's place for it, 0 first
  int interest{0};           // live_interest (best_game.h), live games only
  int64_t start{0};          // kickoff, epoch seconds
  uint32_t ended_s{0};       // seconds since it was first seen final
  bool threat{false};        // the red zone, or runners in scoring position
  uint32_t scored_ms{UINT32_MAX};  // since its last score, UINT32_MAX for none
};

// The spots: an index into the games for each, -1 for an empty one.
struct TilePick {
  std::array<int8_t, kTilesMax> at{-1, -1, -1, -1};
  uint8_t n{0};  // spots filled, always the first n
};

namespace detail {

inline bool same_event(const char *a, const char *b) { return a[0] != '\0' && strcmp(a, b) == 0; }

// Lower goes first: a favorite's live game, any live game, a final still
// held, a favorite's next or finished game, the next kickoffs, old finals.
inline int tile_group(const TileGame &g) {
  const bool fav = g.fav != kTileNotFav;
  if (g.state == TileState::LIVE)
    return fav ? 0 : 1;
  if (fav)
    return 3;
  return g.state == TileState::PRE ? 4 : 5;
}

inline bool tile_before(const TileGame &a, const TileGame &b) {
  const int ga = tile_group(a), gb = tile_group(b);
  if (ga != gb)
    return ga < gb;
  if (a.fav != b.fav)
    return a.fav < b.fav;
  if (a.state == TileState::LIVE && a.interest != b.interest)
    return a.interest > b.interest;
  if (a.start != b.start)
    return a.state == TileState::FINAL ? a.start > b.start : a.start < b.start;
  return strcmp(a.event, b.event) < 0;
}

}  // namespace detail

// Fill up to spots tiles from count games. shown holds the event ids on the
// screen now, "" for an empty spot. The same game listed twice (two
// favorites playing each other) takes one spot, at its better place.
inline TilePick pick_tiles(const TileGame *games, size_t count, size_t spots,
                           const std::array<const char *, kTilesMax> &shown) {
  TilePick out;
  if (spots > kTilesMax)
    spots = kTilesMax;
  if (count > 127)
    count = 127;
  auto on_screen = [&](const char *event) {
    for (size_t i = 0; i < spots; i++) {
      if (detail::same_event(shown[i], event))
        return true;
    }
    return false;
  };
  // A game on the screen goes ahead of its equals, and a new final ahead of
  // everything that isn't live.
  auto rank = [&](const TileGame &g) {
    if (g.state == TileState::FINAL && g.ended_s < kTileFinalHoldS && on_screen(g.event))
      return 4;
    return detail::tile_group(g) * 2 + (on_screen(g.event) ? 0 : 1);
  };
  auto before = [&](const TileGame &a, const TileGame &b) {
    const int ra = rank(a), rb = rank(b);
    return ra != rb ? ra < rb : detail::tile_before(a, b);
  };

  std::array<int8_t, kTilesMax> best{-1, -1, -1, -1};
  size_t n = 0;
  while (n < spots) {
    int next = -1;
    for (size_t i = 0; i < count; i++) {
      bool taken = games[i].event[0] == '\0';
      for (size_t k = 0; k < n && !taken; k++)
        taken = detail::same_event(games[best[k]].event, games[i].event);
      if (!taken && (next < 0 || before(games[i], games[next])))
        next = (int) i;
    }
    if (next < 0)
      break;
    best[n++] = (int8_t) next;
  }

  // Games already on the screen keep their places; the rest fill the gaps.
  std::array<bool, kTilesMax> placed{};
  for (size_t s = 0; s < n; s++) {
    for (size_t k = 0; k < n; k++) {
      if (!placed[k] && detail::same_event(shown[s], games[best[k]].event)) {
        out.at[s] = best[k];
        placed[k] = true;
      }
    }
  }
  size_t k = 0;
  for (size_t s = 0; s < n; s++) {
    if (out.at[s] >= 0)
      continue;
    while (placed[k])
      k++;
    out.at[s] = best[k];
    placed[k] = true;
  }
  out.n = (uint8_t) n;
  return out;
}

// Which spot gets the big area: a game that just scored, then one about to,
// then the most watchable live one, favorites winning ties. current is the
// spot that has it (-1 for none) and held_ms how long it has had it.
inline int pick_hot(const TileGame *games, const TilePick &tiles, int current, uint32_t held_ms) {
  auto heat = [&](int s) {
    const TileGame &g = games[tiles.at[s]];
    if (g.state != TileState::LIVE)
      return -1 - detail::tile_group(g);
    int h = g.interest;
    if (g.fav != kTileNotFav)
      h += 60;
    if (g.threat)
      h += 1000;
    if (g.scored_ms < kHotScoreMs)
      h += 2000;
    return h;
  };
  if (tiles.n == 0)
    return -1;
  const bool valid = current >= 0 && current < tiles.n;
  int best = valid ? current : 0;
  for (int s = 0; s < tiles.n; s++) {
    if (heat(s) > heat(best))
      best = s;
  }
  if (!valid || best == current)
    return best;
  const TileGame &now = games[tiles.at[current]];
  if (now.state != TileState::LIVE)
    return best;
  // A score takes the spot at once, but never from a score still up.
  if (games[tiles.at[best]].scored_ms < kHotScoreMs)
    return now.scored_ms < kHotScoreMs && held_ms < kHotScoreMs ? current : best;
  return held_ms < kHotDwellMs ? current : best;
}

}  // namespace espn
