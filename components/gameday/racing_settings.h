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

namespace espn {

// The scenes, in the order Director takes them and the device page lists
// them. COUNT is none: the page shows the running order.
enum class F1Scene : uint8_t { TRACK, RIBBON, BATTLE, DRIVER, COUNT };
constexpr uint8_t kF1AllScenes = 0x0F;

inline const char *f1_scene_key(F1Scene s) {
  static const char *const kKeys[] = {"track", "ribbon", "battle", "driver"};
  return (uint8_t) s < 4 ? kKeys[(uint8_t) s] : "";
}

// ---- Settings --------------------------------------------------------------

// "track,battle" to the scene bits, in any order; 0 for a list with an
// unknown word, a repeat or nothing in it.
inline uint8_t f1_scenes_from(const char *s) {
  if (s == nullptr)
    return 0;
  uint8_t bits = 0;
  const char *p = s;
  while (*p != '\0') {
    const char *end = strchr(p, ',');
    const size_t len = end != nullptr ? (size_t) (end - p) : strlen(p);
    int hit = -1;
    for (uint8_t k = 0; k < (uint8_t) F1Scene::COUNT; k++) {
      const char *key = f1_scene_key((F1Scene) k);
      if (strlen(key) == len && strncmp(p, key, len) == 0)
        hit = k;
    }
    if (hit < 0 || (bits & (1 << hit)) != 0)
      return 0;
    bits |= (uint8_t) (1 << hit);
    if (end == nullptr)
      break;
    p = end + 1;
    if (*p == '\0')
      return 0;  // "track," has a word missing
  }
  return bits;
}

// The scene bits as "track,ribbon,battle,driver", in that order.
inline void f1_scenes_text(uint8_t bits, char *out, size_t n) {
  size_t o = 0;
  out[0] = '\0';
  for (uint8_t k = 0; k < (uint8_t) F1Scene::COUNT; k++) {
    if ((bits & (1 << k)) == 0)
      continue;
    const int w = snprintf(out + o, n - o, "%s%s", o == 0 ? "" : ",", f1_scene_key((F1Scene) k));
    if (w < 0 || (size_t) w >= n - o)
      break;
    o += (size_t) w;
  }
}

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
