// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The golf page's settings (golf_page.h): which scenes the owner picked.
// Apart from the page so the set request parser (set_request.h) reads them
// without the drawing code.
#pragma once

#include <cstddef>
#include <cstdint>

#include "scene_words.h"

namespace espn {

// The scenes, in the order Director takes them and the device page lists
// them: the leaderboard made big (the race, how they got here, movers
// today), your golfer's scorecard, the course map (every golfer on the
// hole they're on) and the hole cam (a golfer's last hole replayed from
// their real score).
enum class GolfScene : uint8_t { BOARD, GOLFER, COURSE, HOLECAM, COUNT };
constexpr uint8_t kGolfAllScenes = 0x0F;
inline constexpr const char *kGolfSceneKeys[] = {"board", "golfer", "course", "holecam"};

inline const char *golf_scene_key(GolfScene s) {
  return (uint8_t) s < (uint8_t) GolfScene::COUNT ? kGolfSceneKeys[(uint8_t) s] : "";
}

// "golfer,board" to the scene bits; 0 for a list with an unknown word, a
// repeat or nothing in it.
inline uint8_t golf_scenes_from(const char *s) {
  return scene_bits_from(s, kGolfSceneKeys, (uint8_t) GolfScene::COUNT);
}

// The scene bits as "board,golfer,course,holecam", in that order.
inline void golf_scenes_text(uint8_t bits, char *out, size_t n) {
  scene_bits_text(bits, kGolfSceneKeys, (uint8_t) GolfScene::COUNT, out, n);
}

}  // namespace espn
