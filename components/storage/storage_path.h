// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The path of a feature's folder in the storage area (storage.h), and the
// checks that decide whether a failed mount may format the area. Plain C++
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

// What the start of the area holds, read after a mount failed.
enum class AreaRead : unsigned char {
  BLANK,        // both blocks read, and neither holds a superblock's name
  FILE_SYSTEM,  // block 0 or block 1 holds one
  UNREADABLE,   // no name seen, and a block couldn't be read: it may be there
};

// block0 and block1 hold the first n bytes of blocks 0 and 1, or are nullptr
// when that block's read failed. A failed read is never taken for blank:
// the superblock could be in the block that wasn't read.
inline AreaRead read_area(const unsigned char *block0, const unsigned char *block1, size_t n) {
  if (has_littlefs_magic(block0, n) || has_littlefs_magic(block1, n))
    return AreaRead::FILE_SYSTEM;
  if (block0 == nullptr || block1 == nullptr || n < 16)
    return AreaRead::UNREADABLE;
  return AreaRead::BLANK;
}

// Whether the area has mounted on this panel since its settings were last
// erased (a flag in NVS, storage.cpp). UNKNOWN when NVS couldn't say.
enum class MountedBefore : unsigned char { NO, YES, UNKNOWN };

// Whether a mount that just failed may format the area.
// - BLANK: yes. A new unit, a panel moved to this map, or an area whose
//   superblocks were erased has nothing a format could lose.
// - FILE_SYSTEM: only when it has never mounted here. A first boot's format
//   cut off by a power loss leaves a superblock's name with no file system
//   behind it, and nothing was ever kept there. Once it has mounted, owner
//   files may be in it (or a later build wrote it), so it is left as it is.
//   A Factory Reset while the area isn't mounted erases the flag, so it is
//   the way back for an area that still won't mount; a reset while it is
//   mounted keeps the flag, and the owner's files with it
//   (storage.cpp note_mounted_after_reset).
// - UNREADABLE: never. A format after a failed read could erase files.
inline bool format_after_failed_mount(AreaRead area, MountedBefore mounted) {
  switch (area) {
    case AreaRead::BLANK:
      return true;
    case AreaRead::FILE_SYSTEM:
      return mounted == MountedBefore::NO;
    case AreaRead::UNREADABLE:
      return false;
  }
  return false;
}

}  // namespace esphome::storage
