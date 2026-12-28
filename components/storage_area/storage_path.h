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

namespace esphome::storage_area {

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

// What the note in NVS says about the area (storage.cpp). The note is a
// byte written before the first format (0) and after the first mount (1),
// so formatting a file system needs the note to say so: a note that is
// missing proves nothing, because something other than the owner can erase
// NVS. ESPHome's preferences erase all of it at boot when it is damaged or
// out of pages (esp32/preferences.cpp open(), ESPHome 2026.11), before any
// setup() runs.
// - NO: the note is 0. A format began and the area hasn't mounted since.
// - YES: the note is 1. It has mounted here, so owner files may be in it.
// - NO_NOTE: no note at all. NVS was erased (by ESPHome's recovery, or a
//   Factory Reset cut off before it wrote the note back), or the area last
//   mounted under a build that wrote no note.
// - ERASE: the note is 2. A Factory Reset began and the area hasn't been
//   emptied at a start since, so the next start empties it before it mounts.
// - UNKNOWN: NVS couldn't be read.
enum class MountedBefore : unsigned char { NO, YES, UNKNOWN, NO_NOTE, ERASE };

// The note's values. Keep them: a later build that read another value would
// format an area this one filled.
static constexpr unsigned char kNoteMayFormat = 0;
static constexpr unsigned char kNoteMounted = 1;
static constexpr unsigned char kNoteErase = 2;

// How the read of the note went, for mounted_from_note.
enum class NoteRead : unsigned char {
  FOUND,    // the byte was read
  MISSING,  // its namespace or key isn't there
  FAILED,   // NVS answered with another error
};

inline MountedBefore mounted_from_note(NoteRead read, unsigned char value) {
  switch (read) {
    case NoteRead::FOUND:
      if (value == kNoteErase)
        return MountedBefore::ERASE;
      return value == kNoteMayFormat ? MountedBefore::NO : MountedBefore::YES;
    case NoteRead::MISSING:
      return MountedBefore::NO_NOTE;
    case NoteRead::FAILED:
      return MountedBefore::UNKNOWN;
  }
  return MountedBefore::UNKNOWN;
}

// Factory Reset empties the area in two halves, so a power cut anywhere in
// it never leaves the owner's files on a panel whose settings are gone.
// save_note(value) writes the note; erase_start() erases the superblocks
// (blocks 0 and 1) and says whether the area reads blank after. Both return
// false on a failure.
//
// The first half, while the settings are still there. The note goes down
// first: a cut between the two superblocks can leave one the area mounts
// from, and the note has the next start finish the job. Erasing NVS takes
// the note with it, so the superblocks go before that, with a second try:
// after the NVS erase only the note written again would have the next start
// try. True when they did.
template<typename SaveNote, typename EraseStart> bool erase_for_reset(SaveNote save_note, EraseStart erase_start) {
  save_note(kNoteErase);
  return erase_start() || erase_start();
}

// The second half, at the start after the reset, before the mount: does
// nothing unless the note says ERASE. False when the area couldn't be
// emptied or the note couldn't be changed: the caller then leaves the area
// absent, since it may hold the old owner's files, or the next start would
// empty it again with the new owner's in it. After true the note reads as
// NO, and the blank area is formatted like a new unit's.
template<typename SaveNote, typename EraseStart>
bool finish_reset(MountedBefore &note, SaveNote save_note, EraseStart erase_start) {
  if (note != MountedBefore::ERASE)
    return true;
  if (!erase_start() || !save_note(kNoteMayFormat))
    return false;
  note = MountedBefore::NO;
  return true;
}

// Whether a mount that just failed may format the area.
// - BLANK: yes. A new unit, a panel moved to this map, or an area whose
//   superblocks were erased has nothing a format could lose.
// - FILE_SYSTEM: only when the note says it hasn't mounted (NO). A first
//   format cut off by a power loss leaves a superblock's name with no file
//   system behind it, and nothing was ever kept there; storage.cpp writes
//   the note before that format starts. Any other answer leaves it as it
//   is: owner files may be in it, a later build may have written it, or the
//   note was erased along with the rest of NVS. A Factory Reset is the way
//   back: it erases the superblocks, so the area reads BLANK.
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

// Whether a mount that just succeeded writes the note of 1: when the note
// doesn't already say so, and after a format, which wrote 0 first even over
// a note of 1 (a blank area on a panel where it had mounted before).
inline bool note_after_mount(MountedBefore before, bool formatted) {
  return formatted || before != MountedBefore::YES;
}

// Whether the area's size and used figures (esp_littlefs_partition_info)
// count as read. That call works out used as MIN(total, block size times
// lfs_fs_size()), and when lfs_fs_size's walk of the area fails it returns
// a negative error, which the unsigned product wraps to more than total: a
// failed walk comes back as a full area. So used at or past total counts as
// not read. An area that really has every block in use reads the same way,
// and an upload then says to try again rather than that there is no room.
inline bool space_read(size_t total, size_t used) { return total > 0 && used < total; }

}  // namespace esphome::storage_area
