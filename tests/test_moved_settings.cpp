// Host tests for which copy of a moved setting wins (moved_settings.h). The
// version strings are the ones the two builds carry: v2026.12.1 was built on
// ESP-IDF 5.5.6 and the 2027.1.0 betas on 6.1.1. Build with `make` in tests/.
#include <cstdio>
#include <cstring>

#include "moved_settings.h"

using namespace espn;

static int failures = 0;
#define CHECK(cond) \
  do { \
    if (!(cond)) { \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++; \
    } \
  } while (0)

int main() {
  // The other slot's ESP-IDF version: 5.x and older saved under the old keys.
  CHECK(saved_under_old_keys("v5.5.6"));
  CHECK(saved_under_old_keys("5.5.6"));
  CHECK(saved_under_old_keys("v4.4.8-dirty"));
  CHECK(!saved_under_old_keys("v6.1.1"));
  CHECK(!saved_under_old_keys("6.1.1"));
  CHECK(!saved_under_old_keys("v10.0.0"));
  // No version to read: an empty slot, garbage, a number with no dot.
  CHECK(!saved_under_old_keys(nullptr));
  CHECK(!saved_under_old_keys(""));
  CHECK(!saved_under_old_keys("v"));
  CHECK(!saved_under_old_keys("\xff\xff\xff\xff"));
  CHECK(!saved_under_old_keys("5"));
  CHECK(!saved_under_old_keys("0.9"));
  CHECK(!saved_under_old_keys("55555.1"));

  // The mark: FNV-1a, whose value for "a" is 0xE40C292C and for nothing is
  // the offset basis 0x811C9DC5 (the published test vectors). Never 0.
  const uint8_t a[] = {'a'};
  CHECK(moved_mark(a, 1) == 0xE40C292Cu);
  CHECK(moved_mark(a, 0) == 0x811C9DC5u);
  // Scroll Speed 6 and 10 as the floats a number saves.
  const uint8_t six[] = {0x00, 0x00, 0xC0, 0x40}, ten[] = {0x00, 0x00, 0x20, 0x41};
  const uint32_t m6 = moved_mark(six, 4), m10 = moved_mark(ten, 4);
  CHECK(m6 != m10 && m6 != 0 && m10 != 0);

  // No old copy: nothing to take, whatever else is true.
  CHECK(!old_copy_wins(false, 0, 0, true));
  CHECK(!old_copy_wins(true, m10, 0, true));
  CHECK(!old_copy_wins(true, 0, 0, false));

  // The card's case. The newer build saw the old copy at 10. The panel went
  // back to the older release, was set to 6 there, and updated again.
  CHECK(old_copy_wins(true, m10, m6, false));
  CHECK(old_copy_wins(true, m10, m6, true));
  // Back to the older release and nothing changed there: the newer build's
  // own value stays.
  CHECK(!old_copy_wins(true, m10, m10, true));
  CHECK(!old_copy_wins(true, m10, m10, false));
  // The newer build never saw an old copy (a panel new on it), and the older
  // release saved one.
  CHECK(old_copy_wins(true, 0, m6, false));

  // First start with no marks. From a release that saved under the old keys,
  // the old copy is what the panel was showing.
  CHECK(old_copy_wins(false, 0, m6, true));
  // From a beta that already saved under the new keys, the old copy is the
  // stale one.
  CHECK(!old_copy_wins(false, 0, m6, false));
  // With no record the mark passed in isn't read: one that differs from the
  // old copy doesn't make it win, and one that matches doesn't stop it.
  CHECK(!old_copy_wins(false, m6, m10, false));
  CHECK(old_copy_wins(false, m10, m10, true));

  if (failures == 0)
    printf("test_moved_settings: all passed\n");
  return failures == 0 ? 0 : 1;
}
