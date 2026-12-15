// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The path of a feature's folder in the storage area (storage.h), and the
// check that decides whether a failed mount may format the area. Plain C++
// with no ESPHome or ESP-IDF headers, so the host tests build it
// (tests/test_storage.cpp).

#include <cstddef>
#include <cstdio>
#include <cstring>

namespace esphome::storage {

// The longest feature name folder() takes. LittleFS keeps names up to 255
// bytes; this keeps paths short enough for a small stack buffer.
static constexpr size_t kMaxFeatureName = 24;

// True for a feature name made of lowercase letters, digits, '_' and '-',
// 1 to kMaxFeatureName long, not starting with '-'. Nothing that could
// climb out of the folder ("..", "/") or hide it (".") gets through.
inline bool feature_name_ok(const char *feature) {
  if (feature == nullptr || feature[0] == '\0' || feature[0] == '-')
    return false;
  size_t len = 0;
  for (const char *c = feature; *c != '\0'; c++, len++) {
    if (len >= kMaxFeatureName)
      return false;
    const bool ok = (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '_' || *c == '-';
    if (!ok)
      return false;
  }
  return true;
}

// Writes "<root>/<feature>" into out. False, with out set to "" when it has
// room, for a bad name or a path that doesn't fit in n bytes.
inline bool folder_path(const char *root, const char *feature, char *out, size_t n) {
  if (out == nullptr || n == 0)
    return false;
  out[0] = '\0';
  if (root == nullptr || !feature_name_ok(feature))
    return false;
  const int len = snprintf(out, n, "%s/%s", root, feature);
  if (len < 0 || static_cast<size_t>(len) >= n) {
    out[0] = '\0';
    return false;
  }
  return true;
}

// True when a LittleFS superblock's name is at the start of this block:
// "littlefs" at offset 8, after a 4-byte revision count and a 4-byte tag.
// LittleFS's SPEC.md fixes it there ("the magic string "littlefs" will always
// reside at offset=8 in a valid littlefs superblock"), in block 0 or block 1
// of the area. start holds the block's first n bytes.
inline bool has_littlefs_magic(const unsigned char *start, size_t n) {
  return start != nullptr && n >= 16 && std::memcmp(start + 8, "littlefs", 8) == 0;
}

}  // namespace esphome::storage
