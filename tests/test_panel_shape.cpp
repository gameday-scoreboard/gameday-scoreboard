// Host tests for the shape a panel starts in (panel_shape.h boot_shape): the
// one-time fill of the built-as shape on a panel updating from firmware
// without one, and Factory Reset coming back to it. The expected shapes are
// worked out by hand from the cases the card names: a Waveshare panel (built
// with 2 modules wide), a DIY MoonHub75 panel (1 wide) and one installed
// from the two-panel build (2 wide), each updated, reset and changed in turn.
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
// (kept by Factory Reset). A missing value is false in has_*.
struct Flash {
  bool has_saved{false};
  Shape saved{0, 0};
  bool has_built{false};
  uint8_t built{0};
};

// One boot of this firmware: what setup() reads and writes back.
static Shape boot(Flash &f, int default_cols) {
  const BootShape b = boot_shape(f.has_saved, f.saved, f.has_built, f.built, default_cols, kMaxCols, kMaxRows);
  if (b.save_built) {
    f.has_built = true;
    f.built = panel_shape::shape_byte(b.built.cols, b.built.rows);
  }
  if (b.save_shape) {
    f.has_saved = true;
    f.saved = b.shape;
  }
  return b.shape;
}

// One boot of firmware from before the built-as shape (v2026.11.7): the
// default saved on first boot, the setting kept after that. No built-as byte.
static void old_boot(Flash &f, int default_cols) {
  if (!f.has_saved) {
    f.has_saved = true;
    f.saved = Shape{(uint8_t) default_cols, 1};
  }
}

// Factory Reset: every setting erased, the built-as byte written back.
static void factory_reset(Flash &f) {
  f.has_saved = false;
  f.saved = Shape{0, 0};
}

// The Panel size setting changed on the device page.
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

// A fresh install (erased flash) starts in the build's default and keeps it
// as the built-as shape.
static void test_fresh_install() {
  Flash w;
  CHECK_SHAPE(boot(w, 2), 2, 1);
  CHECK(w.has_built && w.built == 0x21);
  CHECK(w.has_saved);
  CHECK_SHAPE(w.saved, 2, 1);

  Flash m;
  CHECK_SHAPE(boot(m, 1), 1, 1);
  CHECK(m.built == 0x11);

  // A second boot writes nothing new.
  const BootShape again = boot_shape(w.has_saved, w.saved, w.has_built, w.built, 2, kMaxCols, kMaxRows);
  CHECK(!again.save_built);
  CHECK(!again.save_shape);
}

// An update from v2026.11.7 keeps the picture: the built-as shape is filled
// once from the setting the panel is on, whatever the build's default.
static void test_update_fills_once() {
  // A Waveshare panel switched to one 64x64 panel before the update.
  Flash f;
  old_boot(f, 2);
  pick(f, 1, 1);
  CHECK_SHAPE(boot(f, 2), 1, 1);
  CHECK(f.built == 0x11);

  // A panel from the two-panel build updating to the MoonHub75 build (default 1).
  Flash two;
  old_boot(two, 2);
  CHECK_SHAPE(boot(two, 1), 2, 1);
  CHECK(two.built == 0x21);

  // A DIY panel on two rows of two.
  Flash sq;
  old_boot(sq, 1);
  pick(sq, 2, 2);
  CHECK_SHAPE(boot(sq, 1), 2, 2);
  CHECK(sq.built == 0x22);
  CHECK(sq.saved.cols == 2 && sq.saved.rows == 2);

  // Once: a later change of the setting doesn't move the built-as shape.
  pick(f, 4, 1);
  CHECK_SHAPE(boot(f, 2), 4, 1);
  CHECK(f.built == 0x11);
}

// Factory Reset comes back to the built-as shape, not the build's default.
static void test_factory_reset() {
  // Updated as 64x64 on the Waveshare build (default 2): reset gives 64x64.
  Flash f;
  old_boot(f, 2);
  pick(f, 1, 1);
  boot(f, 2);
  pick(f, 2, 2);
  CHECK_SHAPE(boot(f, 2), 2, 2);
  factory_reset(f);
  CHECK_SHAPE(boot(f, 2), 1, 1);
  CHECK(f.has_saved);
  CHECK_SHAPE(f.saved, 1, 1);
  CHECK(f.built == 0x11);

  // The two-panel build's panel on the one MoonHub75 build: reset gives 2 wide.
  Flash two;
  old_boot(two, 2);
  boot(two, 1);
  factory_reset(two);
  CHECK_SHAPE(boot(two, 1), 2, 1);

  // Two resets in a row land the same.
  factory_reset(two);
  CHECK_SHAPE(boot(two, 1), 2, 1);
  factory_reset(two);
  CHECK_SHAPE(boot(two, 1), 2, 1);
}

// A power cut between the erase and the write-back leaves no built-as shape:
// the panel starts as a fresh install does, in the build's default.
static void test_reset_lost_byte() {
  Flash f;
  old_boot(f, 2);
  pick(f, 2, 2);
  boot(f, 2);
  f = Flash{};
  CHECK_SHAPE(boot(f, 2), 2, 1);
  CHECK(f.built == 0x21);
}

// A byte or a setting this build can't drive counts as none.
static void test_bad_values() {
  // Built-as byte for 3 wide (not a shape), setting fine: filled again from the setting.
  Flash f;
  pick(f, 2, 1);
  f.has_built = true;
  f.built = 0x31;
  CHECK_SHAPE(boot(f, 1), 2, 1);
  CHECK(f.built == 0x21);

  // Built-as 0 (erased value) after a reset: the default.
  Flash z;
  z.has_built = true;
  z.built = 0;
  CHECK_SHAPE(boot(z, 2), 2, 1);
  CHECK(z.built == 0x21);

  // A saved 2x2 on a build with one row: the built-as shape, and it is saved.
  const BootShape one_row = boot_shape(true, Shape{2, 2}, true, 0x11, 1, 2, 1);
  CHECK_SHAPE(one_row.shape, 1, 1);
  CHECK(one_row.save_shape);
  CHECK(!one_row.save_built);

  // Built-as 2x2 on a build with one row, and no setting: the default, and
  // the built-as shape is filled with it.
  const BootShape no_room = boot_shape(false, Shape{0, 0}, true, 0x22, 2, 2, 1);
  CHECK_SHAPE(no_room.shape, 2, 1);
  CHECK_SHAPE(no_room.built, 2, 1);
  CHECK(no_room.save_built && no_room.save_shape);

  // The largest and smallest shapes this firmware drives round trip.
  CHECK_SHAPE(boot_shape(false, Shape{0, 0}, true, 0x41, 1, kMaxCols, kMaxRows).shape, 4, 1);
  CHECK_SHAPE(boot_shape(false, Shape{0, 0}, true, 0x11, 2, kMaxCols, kMaxRows).shape, 1, 1);
  // 0x12 is one wide and two rows: not a shape.
  CHECK_SHAPE(boot_shape(false, Shape{0, 0}, true, 0x12, 2, kMaxCols, kMaxRows).shape, 2, 1);
}

int main() {
  test_byte();
  test_fresh_install();
  test_update_fills_once();
  test_factory_reset();
  test_reset_lost_byte();
  test_bad_values();
  printf("panel shape: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
