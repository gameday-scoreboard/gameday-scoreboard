// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <cstddef>
#include <cstdint>

// The screen shapes the firmware drives, counted in 64x64 modules (a 128x64
// panel is two of them): one, two, three or four side by side, or two rows
// of two. No ESPHome includes, so the host tests build it too.
namespace panel_shape {

struct Shape {
  uint8_t cols;
  uint8_t rows;
};

constexpr Shape kShapes[] = {{1, 1}, {2, 1}, {3, 1}, {4, 1}, {2, 2}};

// A shape from the list that also fits the build's limits.
inline bool shape_ok(int cols, int rows, int max_cols, int max_rows) {
  if (cols > max_cols || rows > max_rows)
    return false;
  for (const Shape &s : kShapes) {
    if (s.cols == cols && s.rows == rows)
      return true;
  }
  return false;
}

// The shape a ready-made unit was built as, written at the bench
// (scripts/factory_flash.py) and kept apart from its settings so Factory
// Reset can come back to it: one byte, modules wide in the high four bits
// and rows in the low four (0x21 is one 128x64 panel). 0 is none. Only the
// bench writes it: a panel built at home has none, and the firmware never
// fills one in, so a Factory Reset there comes back at the build's default.
inline uint8_t shape_byte(int cols, int rows) { return (uint8_t) (((cols & 0x0F) << 4) | (rows & 0x0F)); }
inline Shape shape_of_byte(uint8_t b) { return Shape{(uint8_t) (b >> 4), (uint8_t) (b & 0x0F)}; }

// The Panel size setting as saved: one record with the whole shape, so a
// change is saved in one write or not at all. Releases before it keep the
// width and the rows under two keys of their own; those are still written,
// after the record and width first, so a panel taken back to such a release
// starts at the same size. The record also holds what those two keys held
// just before it was written, which tells a copy that stopped partway apart
// from a change made later on an older release (saved_shape below).
struct SavedShape {
  uint8_t cols;
  uint8_t rows;
  uint8_t old_cols;  // the width key just before this save, 0 when it had none
  uint8_t old_rows;  // the rows key just before this save, 1 when it had none
};
static_assert(sizeof(SavedShape) == 4,
              "SavedShape is saved: a new size needs a new preference key or a migration, not a new number");

struct Saved {
  bool has;     // flash holds a shape
  Shape shape;  // that shape, when has
};

// The shape the setting holds, from the record and the two older keys (keys:
// the width, 0 when there is no width key, and the rows, 1 when there is no
// rows key):
//  - no record (saved by a release without it): the older keys, if there is
//    a width;
//  - the older keys hold the record's shape, what they held before it was
//    written, or its width with their old rows (the copy stopped after the
//    width), or no width at all: the record;
//  - anything else was saved by an older release after the record (a panel
//    taken back to one and resized there): the older keys. A resize there to
//    exactly one of the shapes above can't be told from a copy that stopped
//    partway, and the record wins.
inline Saved saved_shape(bool has_record, SavedShape record, Shape keys) {
  if (!has_record)
    return Saved{keys.cols != 0, keys};
  const Shape shape{record.cols, record.rows};
  const bool left_over = keys.cols == 0 || (keys.cols == record.cols && keys.rows == record.rows) ||
                         (keys.cols == record.old_cols && keys.rows == record.old_rows) ||
                         (keys.cols == record.cols && keys.rows == record.old_rows);
  return Saved{true, left_over ? shape : keys};
}

// Copies a shape to the older keys, width first, as saved_shape() expects.
// keys is what they hold and follows each write that worked;
// write_key(bool rows_key, uint8_t value) returns true when flash holds the
// value afterwards. A width that didn't save leaves the rows alone: rows
// written without their width would read as a change from an older release.
template<typename WriteKey> inline void copy_to_keys(Shape shape, Shape &keys, WriteKey write_key) {
  if (!write_key(false, shape.cols))
    return;
  keys.cols = shape.cols;
  if (write_key(true, shape.rows))
    keys.rows = shape.rows;
}

// Saves a shape: the record, then the older keys (copy_to_keys).
// write_record(const SavedShape &) returns true when flash holds it
// afterwards. True when the record holds the shape: the setting is saved,
// even if the older keys aren't.
template<typename WriteRecord, typename WriteKey>
inline bool save_shape(uint8_t cols, uint8_t rows, Shape &keys, WriteRecord write_record, WriteKey write_key) {
  if (!write_record(SavedShape{cols, rows, keys.cols, keys.rows}))
    return false;
  copy_to_keys(Shape{cols, rows}, keys, write_key);
  return true;
}

// At boot: the older keys lag the record they lost to (a copy that stopped
// partway), so a panel taken back to an older release would start at
// another shape. Copy the record's shape to them once more.
inline bool keys_lag(bool has_record, SavedShape record, Saved saved, Shape keys) {
  return has_record && saved.has && saved.shape.cols == record.cols && saved.shape.rows == record.rows &&
         (keys.cols != record.cols || keys.rows != record.rows);
}

// What a panel starts in, worked out at boot from what flash holds:
//  - its saved shape (the Panel size setting), when it has one this build
//    drives, so an update never changes the picture;
//  - else the built-as shape, when the byte holds one this build drives;
//  - else the build's default, one row of default_cols modules.
// No saved shape means a fresh install or a Factory Reset: the shape the
// panel starts in is saved as its setting.
struct BootShape {
  Shape shape;      // what the panel drives this boot
  bool save_shape;  // shape goes into the saved setting
  bool has_built;   // the byte holds a built-as shape this build drives
  Shape built;      // that shape, when has_built
};

inline BootShape boot_shape(bool has_saved, Shape saved, bool has_built, uint8_t built_byte, int default_cols,
                            int max_cols, int max_rows) {
  const bool saved_ok = has_saved && shape_ok(saved.cols, saved.rows, max_cols, max_rows);
  const Shape stored_built = shape_of_byte(built_byte);
  BootShape out{};
  out.has_built = has_built && shape_ok(stored_built.cols, stored_built.rows, max_cols, max_rows);
  if (out.has_built)
    out.built = stored_built;
  if (saved_ok) {
    out.shape = saved;
  } else {
    out.shape = out.has_built ? stored_built : Shape{(uint8_t) default_cols, 1};
    out.save_shape = true;
  }
  return out;
}

// What a screen bigger than the card (two rows of two, or four in a row)
// shows: one big game, or the card with the other scores beside or under it.
constexpr uint8_t kBigGame = 0;    // one game across the whole screen
constexpr uint8_t kBigScores = 1;  // the card, with the other scores in the room left
constexpr uint8_t kBigCount = 2;

inline const char *big_word(uint8_t big) { return big == kBigScores ? "scores" : "game"; }

// -1 for a word this firmware doesn't have.
inline int big_parse(const char *word) {
  for (uint8_t b = 0; b < kBigCount; b++) {
    const char *w = big_word(b);
    size_t i = 0;
    while (w[i] != 0 && w[i] == word[i])
      i++;
    if (w[i] == 0 && word[i] == 0)
      return b;
  }
  return -1;
}

// A screen bigger than one 128x64 card: four modules in a row, or two rows.
inline bool bigger(int cols, int rows) { return rows >= 2 || cols >= 4; }

// One big game: the choice, on a screen with the room for it. Two rows have
// the logos over the scores, four modules in a row have a logo at each end.
inline bool big_game(int cols, int rows, uint8_t big) { return bigger(cols, rows) && big == kBigGame; }

}  // namespace panel_shape
