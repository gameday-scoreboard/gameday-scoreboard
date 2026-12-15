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

// ---- The saved setting: one record plus the two older keys ----------------
// What flash holds for the setting under its three keys. A key that was never
// written is missing.
struct Nvs {
  bool has_record{false};
  panel_shape::SavedShape record{0, 0, 0, 0};
  bool has_cols{false};
  uint8_t cols{0};
  bool has_rows{false};
  uint8_t rows{0};
};

// The older keys as setup() reads them: no width is 0, no rows is 1.
static Shape keys_of(const Nvs &n) { return Shape{(uint8_t) (n.has_cols ? n.cols : 0), (uint8_t) (n.has_rows ? n.rows : 1)}; }

// Writes 0 (the record), 1 (the width key) and 2 (the rows key) fail when
// their bit is set in fail; a failed write leaves flash as it was.
static bool save(Nvs &n, int cols, int rows, unsigned fail) {
  Shape keys = keys_of(n);
  return panel_shape::save_shape(
      (uint8_t) cols, (uint8_t) rows, keys,
      [&](const panel_shape::SavedShape &r) {
        if (fail & 1)
          return false;
        n.has_record = true;
        n.record = r;
        return true;
      },
      [&](bool rows_key, uint8_t v) {
        if (fail & (rows_key ? 4 : 2))
          return false;
        (rows_key ? n.has_rows : n.has_cols) = true;
        (rows_key ? n.rows : n.cols) = v;
        return true;
      });
}

// One boot of this firmware: the shape it starts in, saving the default on a
// fresh install, or copying the record to older keys that lag it, as setup()
// does. Key writes fail as in save() (2 the width, 4 the rows).
static Shape start(Nvs &n, int default_cols, unsigned fail = 0) {
  Shape keys = keys_of(n);
  const panel_shape::Saved s = panel_shape::saved_shape(n.has_record, n.record, keys);
  const BootShape b = boot_shape(s.has, s.shape, false, 0, default_cols, kMaxCols, kMaxRows);
  if (b.save_shape) {
    save(n, b.shape.cols, b.shape.rows, 0);
  } else if (panel_shape::keys_lag(n.has_record, n.record, s, keys)) {
    panel_shape::copy_to_keys(s.shape, keys, [&](bool rows_key, uint8_t v) {
      if (fail & (rows_key ? 4 : 2))
        return false;
      (rows_key ? n.has_rows : n.has_cols) = true;
      (rows_key ? n.rows : n.cols) = v;
      return true;
    });
  }
  return b.shape;
}

// A release from before the record: reads the older keys, and a Panel size
// change there writes both.
static void older_release_pick(Nvs &n, int cols, int rows) {
  n.has_cols = n.has_rows = true;
  n.cols = (uint8_t) cols;
  n.rows = (uint8_t) rows;
}

static bool same(Shape a, Shape b) { return a.cols == b.cols && a.rows == b.rows; }

// Every pair of shapes and every way the three writes can fail: the panel
// starts at the new shape when the record saved, at the old one when it
// didn't, whatever the older keys did. Panels that saved their shape on this
// firmware and panels updated from a release with only the older keys alike.
static void test_failed_writes() {
  int runs = 0;
  for (const Shape &from : panel_shape::kShapes) {
    for (const Shape &to : panel_shape::kShapes) {
      if (same(from, to))
        continue;
      for (int updated = 0; updated < 2; updated++) {
        for (unsigned fail = 0; fail < 8; fail++) {
          Nvs n;
          if (updated)
            older_release_pick(n, from.cols, from.rows);
          else
            save(n, from.cols, from.rows, 0);
          const bool saved = save(n, to.cols, to.rows, fail);
          CHECK(saved == !(fail & 1));
          const Shape want = (fail & 1) ? from : to;
          const Shape got = start(n, 2);
          CHECK_SHAPE(got, want.cols, want.rows);
          // After that boot a release without the record starts there too.
          CHECK_SHAPE(keys_of(n), want.cols, want.rows);
          // And again at the restart after that.
          CHECK_SHAPE(start(n, 2), want.cols, want.rows);
          runs++;
        }
      }
    }
  }
  CHECK(runs == 5 * 4 * 2 * 8);
}

// Two changes in a row, each with any writes failing: the panel starts at the
// last shape whose record saved. The older keys can lag two changes behind.
static void test_two_changes() {
  for (const Shape &a : panel_shape::kShapes) {
    for (const Shape &b : panel_shape::kShapes) {
      for (const Shape &c : panel_shape::kShapes) {
        if (same(a, b) || same(b, c))
          continue;
        for (unsigned f1 = 0; f1 < 8; f1++) {
          for (unsigned f2 = 0; f2 < 8; f2++) {
            Nvs n;
            save(n, a.cols, a.rows, 0);
            save(n, b.cols, b.rows, f1);
            // A failed change keeps the panel at a, so the second change is
            // from whatever it started at.
            const Shape mid = start(n, 2);
            if (same(mid, c))
              continue;
            save(n, c.cols, c.rows, f2);
            const Shape want = (f2 & 1) ? mid : c;
            CHECK_SHAPE(start(n, 2), want.cols, want.rows);
          }
        }
      }
    }
  }
}

// The card's case: 256x64 to 128x128 where only the width saves. The record
// says 128x128, the older keys 128x64.
static void test_width_only() {
  Nvs n;
  save(n, 4, 1, 0);
  CHECK(save(n, 2, 2, 4));  // the rows key fails
  CHECK(n.cols == 2 && n.rows == 1);
  CHECK_SHAPE(start(n, 2), 2, 2);

  // The next boot copies 128x128 to the older keys, so a release without the
  // record starts there too.
  CHECK(n.cols == 2 && n.rows == 2);

  // A copy at boot that fails leaves the keys as they were and the shape
  // alone, and the boot after that tries again.
  Nvs k;
  save(k, 4, 1, 0);
  save(k, 2, 2, 2 | 4);  // neither older key saves
  CHECK(k.cols == 4 && k.rows == 1);
  CHECK_SHAPE(start(k, 2, 2), 2, 2);
  CHECK(k.cols == 4 && k.rows == 1);
  CHECK_SHAPE(start(k, 2, 4), 2, 2);  // the width saves, the rows don't
  CHECK(k.cols == 2 && k.rows == 1);
  CHECK_SHAPE(start(k, 2), 2, 2);
  CHECK(k.cols == 2 && k.rows == 2);
  // Keys that agree with the record aren't written again.
  CHECK_SHAPE(start(k, 2, 2 | 4), 2, 2);
  CHECK(k.cols == 2 && k.rows == 2);

  // The record fails: nothing changes, and the older keys aren't touched.
  Nvs m;
  save(m, 4, 1, 0);
  CHECK(!save(m, 2, 2, 1));
  CHECK(m.cols == 4 && m.rows == 1);
  CHECK(m.record.cols == 4 && m.record.rows == 1);
  CHECK_SHAPE(start(m, 2), 4, 1);
}

// A panel taken back to a release without the record and resized there: the
// next update keeps that size. A resize there to the shape before the last
// change, or to that change's width with the old rows, reads as a copy that
// stopped partway, and the record's shape comes back.
static void test_older_release() {
  Nvs n;
  save(n, 4, 1, 0);
  save(n, 2, 2, 0);  // the record says 2x2, was 4x1
  older_release_pick(n, 3, 1);
  CHECK_SHAPE(start(n, 2), 3, 1);
  // A change on this firmware that doesn't save keeps 3x1.
  CHECK(!save(n, 1, 1, 1));
  CHECK_SHAPE(start(n, 2), 3, 1);
  // One that does saves 1x1, and the older keys follow.
  CHECK(save(n, 1, 1, 0));
  CHECK_SHAPE(start(n, 2), 1, 1);
  CHECK(n.cols == 1 && n.rows == 1);

  Nvs back;
  save(back, 4, 1, 0);
  save(back, 2, 2, 0);
  older_release_pick(back, 4, 1);
  CHECK_SHAPE(start(back, 2), 2, 2);
  older_release_pick(back, 2, 1);
  CHECK_SHAPE(start(back, 2), 2, 2);
  older_release_pick(back, 1, 1);
  CHECK_SHAPE(start(back, 2), 1, 1);
}

// No record and no width key: no saved shape, the default, saved as a record
// whose older keys were empty.
static void test_fresh_record() {
  Nvs n;
  CHECK(!panel_shape::saved_shape(false, n.record, keys_of(n)).has);
  CHECK_SHAPE(start(n, 1), 1, 1);
  CHECK(n.has_record && n.record.cols == 1 && n.record.rows == 1);
  CHECK(n.record.old_cols == 0 && n.record.old_rows == 1);
  CHECK(n.has_cols && n.cols == 1 && n.has_rows && n.rows == 1);
  // A record with no width key beside it (its copy failed at the first
  // write): the record.
  Nvs r;
  save(r, 2, 2, 2 | 4);
  CHECK(!r.has_cols);
  CHECK_SHAPE(start(r, 1), 2, 2);
}

int main() {
  test_byte();
  test_ready_made();
  test_home_updated();
  test_home_fresh();
  test_reset_lost_byte();
  test_bad_values();
  test_three_wide();
  test_failed_writes();
  test_two_changes();
  test_width_only();
  test_older_release();
  test_fresh_record();
  printf("panel shape: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
