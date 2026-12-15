// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The path of a feature's folder in the storage area (storage.h). Plain C++
// with no ESPHome or ESP-IDF headers, so the host tests build it
// (tests/test_storage.cpp).

#include <cstddef>
#include <cstdio>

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

}  // namespace esphome::storage
