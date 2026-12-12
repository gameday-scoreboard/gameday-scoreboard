// Host tests for the shape a panel starts in (panel_shape.h boot_shape) on
// the three kinds of unit: a ready-made unit, whose built-as byte the bench
// wrote and Factory Reset keeps; a panel built at home that updated from
// firmware without the byte; and a fresh install at home. Only the bench
// writes the byte, so a panel built at home comes back at its build's
// default after a reset, and an update never changes any panel's picture.
// The expected shapes are worked out by hand: Waveshare builds start at 2
// modules wide, MoonHub75 at 1.
// Build with `make` in tests/.
#include <cstdio>

#include "../components/panel_layout/panel_shape.h"

using panel_shape::boot_shape;
using panel_shape::BootShape;
using panel_shape::Shape;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

#define CHECK_SHAPE(s, c, r)                                                                           \
  do {                                                                                                 \
    checks++;                                                                                          \
    if ((s).cols != (c) || (s).rows != (r)) {                                                          \
      failures++;                                                                                      \
      printf("FAIL %s:%d: %ux%u should be %ux%u\n", __FILE__, __LINE__, (s).cols, (s).rows, c, r); \
    }                                                                                                  \
  } while (0)

// This firmware's limits (gameday-common.yaml panel_layout: max_cols 4, max_rows 2).
static const int kMaxCols = 4;
static const int kMaxRows = 2;

// What a panel's flash holds, as far as its shape goes: the Panel size
// setting (ESPHome's settings, erased by Factory Reset) and the built-as byte
// (written by the bench, kept by Factory Reset). A missing value is false in
// has_*.
struct Flash {
  bool has_saved{false};
  Shape saved{0, 0};
  bool has_built{false};
  uint8_t built{0};
};

// One boot of this firmware: what setup() reads and writes back. It never
// writes the built-as byte.
static BootShape boot(Flash &f, int default_cols) {
  const uint8_t before = f.built;
  const bool had = f.has_built;
  const BootShape b = boot_shape(f.has_saved, f.saved, f.has_built, f.built, default_cols, kMaxCols, kMaxRows);
  if (b.save_shape) {
    f.has_saved = true;
    f.saved = b.shape;
  }
  CHECK(f.has_built == had && f.built == before);
  return b;
}

// The bench: full erase, then the NVS page with the QC flag and the byte.
static Flash bench(uint8_t built) {
  Flash f;
  f.has_built = true;
  f.built = built;
  return f;
}

// One boot of firmware from before the built-as shape (v2026.11.7): the
// default saved on first boot, the setting kept after that.
static void old_boot(Flash &f, int default_cols) {
  if (!f.has_saved) {
    f.has_saved = true;
    f.saved = Shape{(uint8_t) default_cols, 1};
  }
}

// Factory Reset: every setting erased, the built-as byte written back if
// there was one.
static void factory_reset(Flash &f) {
  f.has_saved = false;
  f.saved = Shape{0, 0};
}

// The Panel size setting changed on the device page or in setup.
static void pick(Flash &f, int cols, int rows) {
  f.has_saved = true;
  f.saved = Shape{(uint8_t) cols, (uint8_t) rows};
}

static void test_byte() {
  CHECK(panel_shape::shape_byte(2, 1) == 0x21);
  CHECK(panel_shape::shape_byte(1, 1) == 0x11);
  CHECK(panel_shape::shape_byte(4, 1) == 0x41);
  CHECK(panel_shape::shape_byte(2, 2) == 0x22);
  CHECK_SHAPE(panel_shape::shape_of_byte(0x22), 2, 2);
  CHECK_SHAPE(panel_shape::shape_of_byte(0x41), 4, 1);
  CHECK_SHAPE(panel_shape::shape_of_byte(0), 0, 0);
}

// A ready-made unit: the bench wrote 128x64. Its first boot starts there, and
// a reset comes back there whatever Panel size was set to.
static void test_ready_made() {
  Flash w = bench(0x21);
  BootShape b = boot(w, 2);
  CHECK_SHAPE(b.shape, 2, 1);
  CHECK(b.has_built);
  CHECK_SHAPE(b.built, 2, 1);
  CHECK(w.has_saved);
  CHECK_SHAPE(w.saved, 2, 1);

  pick(w, 1, 1);
  CHECK_SHAPE(boot(w, 2).shape, 1, 1);
  factory_reset(w);
  CHECK_SHAPE(boot(w, 2).shape, 2, 1);

  // A 64x64 unit on the Waveshare build (default 128x64) comes back at 64x64.
  Flash s = bench(0x11);
  pick(s, 2, 2);
  CHECK_SHAPE(boot(s, 2).shape, 2, 2);
  factory_reset(s);
  b = boot(s, 2);
  CHECK_SHAPE(b.shape, 1, 1);
  CHECK_SHAPE(s.saved, 1, 1);

  // Two resets in a row land the same.
  factory_reset(s);
  CHECK_SHAPE(boot(s, 2).shape, 1, 1);
  factory_reset(s);
  CHECK_SHAPE(boot(s, 2).shape, 1, 1);

  // A ready-made unit flashed before the byte existed updates with its
  // picture kept, and has no built-as shape.
  Flash old;
  old_boot(old, 2);
  b = boot(old, 2);
  CHECK_SHAPE(b.shape, 2, 1);
  CHECK(!b.has_built);
}

// A panel built at home that updated from v2026.11.7: the picture stays,
// nothing is filled in, and a reset comes back at the build's default, not
// at the size it was set to.
static void test_home_updated() {
  // A Waveshare build set to one 64x64 panel.
  Flash f;
  old_boot(f, 2);
  pick(f, 1, 1);
  BootShape b = boot(f, 2);
  CHECK_SHAPE(b.shape, 1, 1);
  CHECK(!b.has_built);
  CHECK(!b.save_shape);
  factory_reset(f);
  CHECK_SHAPE(boot(f, 2).shape, 2, 1);

  // A panel from the two-panel build moving to the MoonHub75 build (default
  // 1): two wide at the update, one wide after a reset.
  Flash two;
  old_boot(two, 2);
  CHECK_SHAPE(boot(two, 1).shape, 2, 1);
  factory_reset(two);
  CHECK_SHAPE(boot(two, 1).shape, 1, 1);

  // Two rows of two on the MoonHub75 build.
  Flash sq;
  old_boot(sq, 1);
  pick(sq, 2, 2);
  CHECK_SHAPE(boot(sq, 1).shape, 2, 2);
  CHECK_SHAPE(sq.saved, 2, 2);
  factory_reset(sq);
  CHECK_SHAPE(boot(sq, 1).shape, 1, 1);
}

// A fresh install at home: the build's default, saved as the setting, and a
// size picked later doesn't change what a reset comes back to.
static void test_home_fresh() {
  Flash m;
  BootShape b = boot(m, 1);
  CHECK_SHAPE(b.shape, 1, 1);
  CHECK(b.save_shape && !b.has_built);
  CHECK_SHAPE(m.saved, 1, 1);
  pick(m, 4, 1);
  CHECK_SHAPE(boot(m, 1).shape, 4, 1);
  factory_reset(m);
  CHECK_SHAPE(boot(m, 1).shape, 1, 1);

  Flash w;
  CHECK_SHAPE(boot(w, 2).shape, 2, 1);
  // A second boot writes nothing new.
  CHECK(!boot(w, 2).save_shape);
}

// A power cut between the erase and the write-back loses the byte: the unit
// starts as one built at home does, in the build's default.
static void test_reset_lost_byte() {
  Flash f = bench(0x11);
  boot(f, 2);
  f = Flash{};
  const BootShape b = boot(f, 2);
  CHECK_SHAPE(b.shape, 2, 1);
  CHECK(!b.has_built);
}

// A byte or a setting this build can't drive counts as none.
static void test_bad_values() {
  // Built-as byte for 5 wide (not a shape), no setting: the default.
  Flash f = bench(0x51);
  BootShape b = boot(f, 1);
  CHECK_SHAPE(b.shape, 1, 1);
  CHECK(!b.has_built);

  // Built-as 0 (erased value): the default.
  Flash z = bench(0);
  CHECK_SHAPE(boot(z, 2).shape, 2, 1);

  // A saved 2x2 on a build with one row: the built-as shape, and it is saved.
  const BootShape one_row = boot_shape(true, Shape{2, 2}, true, 0x11, 1, 2, 1);
  CHECK_SHAPE(one_row.shape, 1, 1);
  CHECK(one_row.save_shape);
  CHECK(one_row.has_built);

  // Built-as 2x2 on a build with one row, and no setting: the default.
  const BootShape no_room = boot_shape(false, Shape{0, 0}, true, 0x22, 2, 2, 1);
  CHECK_SHAPE(no_room.shape, 2, 1);
  CHECK(!no_room.has_built);
  CHECK(no_room.save_shape);

  // The largest and smallest shapes this firmware drives.
  CHECK_SHAPE(boot_shape(false, Shape{0, 0}, true, 0x41, 1, kMaxCols, kMaxRows).shape, 4, 1);
  CHECK_SHAPE(boot_shape(false, Shape{0, 0}, true, 0x11, 2, kMaxCols, kMaxRows).shape, 1, 1);
  // 0x12 is one wide and two rows: not a shape.
  CHECK_SHAPE(boot_shape(false, Shape{0, 0}, true, 0x12, 2, kMaxCols, kMaxRows).shape, 2, 1);
}

// Three modules side by side (192x64) is a shape: a home build of three
// 64x64 panels keeps it through an update, and it is not a bigger screen
// (no big game), only the card with a narrow second area beside it.
static void test_three_wide() {
  CHECK(panel_shape::shape_ok(3, 1, kMaxCols, kMaxRows));
  CHECK(!panel_shape::shape_ok(3, 2, kMaxCols, kMaxRows));
  CHECK(!panel_shape::shape_ok(3, 1, 2, 1));  // a build that drives two at most
  Flash f;
  f.has_saved = true;
  f.saved = Shape{3, 1};
  const BootShape b = boot(f, 1);
  CHECK_SHAPE(b.shape, 3, 1);
  CHECK(!b.save_shape);
  CHECK(!panel_shape::bigger(3, 1));
  CHECK(!panel_shape::big_game(3, 1, panel_shape::kBigGame));
  // A unit built at the bench as three wide.
  Flash g = bench(0x31);
  const BootShape bb = boot(g, 1);
  CHECK_SHAPE(bb.shape, 3, 1);
  CHECK(bb.has_built);
}

int main() {
  test_byte();
  test_ready_made();
  test_home_updated();
  test_home_fresh();
  test_reset_lost_byte();
  test_bad_values();
  test_three_wide();
  printf("panel shape: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
