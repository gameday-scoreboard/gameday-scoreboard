// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The checks before a panel on the older flash map moves to the one with the
// storage area (storage_move.cpp does the flash work). Plain C++ with no
// ESPHome or ESP-IDF headers, so the host tests build it
// (tests/test_storage.cpp). Both tables are in ESP-IDF's binary format:
// 32-byte entries, then an MD5 entry, then 0xFF.

#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace esphome::storage_area {

static constexpr size_t kTableBytes = 0xC00;   // ESP_PARTITION_TABLE_MAX_LEN
static constexpr size_t kTableEntry = 32;      // sizeof(esp_partition_info_t)
static constexpr uint32_t kFlashSector = 4096;  // the least flash can erase

struct TableEntry {
  uint8_t type;     // 0 app, 1 data
  uint8_t subtype;  // app: 0x10 + slot. data: 0 otadata, 1 phy, 2 nvs, 0x83 littlefs
  uint32_t offset;
  uint32_t size;
};

inline uint32_t table_u32(const uint8_t *p) {
  return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

// The i-th entry; false past the last one.
inline bool table_entry(const uint8_t *table, size_t i, TableEntry &out) {
  if ((i + 1) * kTableEntry > kTableBytes)
    return false;
  const uint8_t *e = table + i * kTableEntry;
  if (e[0] != 0xAA || e[1] != 0x50)
    return false;
  out = {e[2], e[3], table_u32(e + 4), table_u32(e + 8)};
  return true;
}

inline bool table_find(const uint8_t *table, uint8_t type, uint8_t subtype, TableEntry &out) {
  for (size_t i = 0; table_entry(table, i, out); i++) {
    if (out.type == type && out.subtype == subtype)
      return true;
  }
  return false;
}

// The bytes of the table that aren't 0xFF: what has to be programmed after
// the sector is erased. A shorter write leaves a shorter time in which a
// power cut costs the table.
inline size_t table_used(const uint8_t *table) {
  size_t n = kTableBytes;
  while (n > 0 && table[n - 1] == 0xFF)
    n--;
  return n;
}

// True when the table's entries end in their MD5 entry. ESP-IDF's
// esp_partition_table_verify() checks that MD5 only where there is one, so it
// takes a table whose write stopped between two entries for a whole one.
inline bool table_has_md5(const uint8_t *table) {
  TableEntry e;
  size_t n = 0;
  while (table_entry(table, n, e))
    n++;
  const uint8_t *end = table + n * kTableEntry;
  return n > 0 && (n + 1) * kTableEntry <= kTableBytes && end[0] == 0xEB && end[1] == 0xEB;
}

enum class MovePlan : uint8_t {
  WRITE,    // the firmware runs from the new map's first slot: write the table
  COPY,     // it runs from another slot: copy it to the first one, restart, then write
  REFUSED,  // this panel's map or firmware doesn't fit the move
};

// now: the table in flash. to: the one this build was made with. The running
// firmware is run_len bytes at run_offset; flash is the chip's size.
inline MovePlan plan_move(const uint8_t *now, const uint8_t *to, uint32_t run_offset, uint32_t run_len,
                          uint32_t flash) {
  TableEntry a, b;
  // Only the partitions of ESPHome's own map, one of each. Another one (a
  // firmware built with a map of its own) may hold files or settings, and the
  // new map would lay the storage area or a slot over them.
  for (size_t i = 0; table_entry(now, i, a); i++) {
    const bool known = a.type == 0 ? a.subtype == 0x10 || a.subtype == 0x11 : a.type == 1 && a.subtype <= 2;
    if (!known || (table_find(now, a.type, a.subtype, b) && b.offset != a.offset))
      return MovePlan::REFUSED;
  }
  // Which slot starts, the settings and the radio calibration stay where
  // they are, so the new table finds them as they were.
  for (const uint8_t subtype : {uint8_t{0}, uint8_t{1}, uint8_t{2}}) {
    if (!table_find(now, 1, subtype, a) || !table_find(to, 1, subtype, b) || a.offset != b.offset || a.size != b.size)
      return MovePlan::REFUSED;
  }
  for (size_t i = 0; table_entry(to, i, b); i++) {
    if (b.size > flash || b.offset > flash - b.size)
      return MovePlan::REFUSED;
  }
  // The first slot (ota_0) starts at the same place in both. otadata names
  // slots by number, so the panel starts the same slot after the table
  // changes and otadata needs no write.
  if (!table_find(now, 0, 0x10, a) || !table_find(to, 0, 0x10, b) || a.offset != b.offset)
    return MovePlan::REFUSED;
  if (run_len == 0 || run_len > a.size || run_len > b.size)
    return MovePlan::REFUSED;
  if (run_offset == b.offset)
    return MovePlan::WRITE;
  if (run_offset < b.offset + run_len)  // the copy would write over the running firmware
    return MovePlan::REFUSED;
  return MovePlan::COPY;
}

// Whether this start is known to be good, up_ms after it. ESPHome's safe mode
// marks it good after a minute; until then a restart goes back to the firmware
// in the other slot, which the move writes over. read: flash said whether the
// mark is still to come (pending). A panel with no such note, put on over USB,
// answers the same as a read that failed, so the time says it instead.
static constexpr uint32_t kGoodStartMs = 3 * 60 * 1000;
inline bool start_good(bool read, bool pending, uint32_t up_ms) { return read ? !pending : up_ms >= kGoodStartMs; }

// Which of the two it would be, by the running slot alone: for a start that
// couldn't read the map in flash. to is part of the firmware, so it's there.
inline MovePlan plan_by_slot(const uint8_t *to, uint32_t run_offset) {
  TableEntry first;
  if (!table_find(to, 0, 0x10, first))
    return MovePlan::REFUSED;
  return run_offset == first.offset ? MovePlan::WRITE : MovePlan::COPY;
}

// The note in NVS that counts this build's tries at the move: the build in
// the upper 24 bits, the tries it has begun in the lower 8. A move that keeps
// failing or losing its power stops after kMoveTries, and the next firmware
// starts over. From the second slot a move that works takes two: the copy,
// then the table.
static constexpr uint8_t kMoveTries = 6;
// One more for the table, so a copy that took the last try isn't wasted.
inline uint8_t move_limit(MovePlan p) { return p == MovePlan::WRITE ? kMoveTries + 1 : kMoveTries; }

inline uint8_t move_tries(uint32_t note, uint32_t build) {
  return (note >> 8) == (build & 0xFFFFFF) ? (uint8_t) (note & 0xFF) : 0;
}
inline uint32_t move_note(uint32_t build, uint8_t tries) { return (build & 0xFFFFFF) << 8 | tries; }
// Whether a start of this build may still try p; false leaves it to the next firmware.
inline bool move_may_try(uint32_t note, uint32_t build, MovePlan p) { return move_tries(note, build) < move_limit(p); }

}  // namespace esphome::storage_area
