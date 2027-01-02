// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The F1 page's settings (racing.h): which scenes the owner picked and the
// driver they follow. Apart from racing.h so the set request parser
// (set_request.h) reads them without the page's JSON parsers.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "scene_words.h"

namespace espn {

// The scenes, in the order Director takes them and the device page lists
// them. COUNT is none: the page shows the running order.
enum class F1Scene : uint8_t { TRACK, RIBBON, BATTLE, DRIVER, FLY, COUNT };
constexpr uint8_t kF1AllScenes = 0x1F;
// The scenes every panel had before Fly the track (load_f1_ adds it once to a panel that still has them all)
constexpr uint8_t kF1FirstScenes = 0x0F;
// The scenes a panel saved before Fly the track shows now: the scene joins
// a panel that still had every older one, once (`offered` is the saved mark
// that it has been), and a panel whose owner turned a scene off keeps its pick.
inline uint8_t f1_offer_fly(uint8_t scenes, uint8_t offered) {
  return offered != 1 && scenes == kF1FirstScenes ? kF1AllScenes : scenes;
}
constexpr uint32_t kF1FlyFrameMs = 66;  // Fly the track moves: 15 frames a second
inline constexpr const char *kF1SceneKeys[] = {"track", "ribbon", "battle", "driver", "fly"};

inline const char *f1_scene_key(F1Scene s) { return s < F1Scene::COUNT ? kF1SceneKeys[(uint8_t) s] : ""; }

// ---- Settings --------------------------------------------------------------

// "track,battle" to the scene bits, in any order; 0 for a list with an
// unknown word, a repeat or nothing in it.
inline uint8_t f1_scenes_from(const char *s) {
  return scene_bits_from(s, kF1SceneKeys, (uint8_t) F1Scene::COUNT);
}

// The scene bits as "track,ribbon,battle,driver,fly", in that order.
inline void f1_scenes_text(uint8_t bits, char *out, size_t n) {
  scene_bits_text(bits, kF1SceneKeys, (uint8_t) F1Scene::COUNT, out, n);
}

// The f1look setting, the look on a bigger screen while a race runs
// (racing_big.h): 0 the big track and the timing tower take turns, 1 the
// big track, 2 the timing tower. Saved in a byte that was spare, so a panel
// nobody picked a look on reads 0; a number this firmware doesn't know takes
// turns too.
constexpr uint8_t kF1LookPicks = 3;
inline uint8_t f1_look_from_stored(uint8_t v) { return v < kF1LookPicks ? v : 0; }

// A followed driver's code: two or three letters A to Z, or empty for none.
inline bool f1_code_ok(const char *s) {
  if (s == nullptr)
    return false;
  const size_t n = strlen(s);
  if (n == 0)
    return true;
  if (n < 2 || n > 3)
    return false;
  for (size_t i = 0; i < n; i++)
    if (s[i] < 'A' || s[i] > 'Z')
      return false;
  return true;
}

}  // namespace espn
