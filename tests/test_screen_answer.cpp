// Host tests for screen_answer.h: what GET /gameday/screen answers in place
// of a picture. The expected answers come from what the panel draws in each
// case, worked out by hand from pages/guard.yaml and pages/effects.yaml: a
// dark screen has LVGL paused, so the copy would be the last lit picture,
// unless QC, the FCC screen, a held button or setup draw on it; an effect
// draws outside LVGL.
// Build with `make` in tests/.
#include <cstdio>
#include <cstring>

#include "screen_answer.h"

using espn::screen_no_picture;
using espn::screen_paused_dark;

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL: %s\n", what);
  }
}

static bool says(const char *got, const char *want) {
  return got != nullptr && want != nullptr ? strcmp(got, want) == 0 : got == want;
}

int main() {
  // Which dark screens pause LVGL
  check(!screen_paused_dark(false, true, false), "a lit screen draws");
  check(screen_paused_dark(true, true, false), "Panel on off, or the night's screen-off, pauses drawing");
  check(!screen_paused_dark(true, false, false), "QC, the FCC screen, a held button or setup draw on a dark panel");
  check(!screen_paused_dark(true, true, true), "an effect has the screen and pauses LVGL itself");
  check(!screen_paused_dark(false, false, true), "a lit effect");

  // What the request gets
  check(says(screen_no_picture(false, false), nullptr), "a lit page sends its picture");
  check(says(screen_no_picture(true, false), "{\"drawn\":\"dark\"}"), "Clock with Panel on off says dark");
  check(says(screen_no_picture(false, true), "{\"drawn\":\"effects\"}"), "Effects says effects, as before");
  check(says(screen_no_picture(true, true), "{\"drawn\":\"dark\"}"), "dark wins over the page that is up");

  // Through both, as the firmware does: Clock picked, then Panel on off
  check(says(screen_no_picture(screen_paused_dark(true, true, false), false), "{\"drawn\":\"dark\"}"),
        "Clock, Panel on off: dark, not the last clock");
  check(says(screen_no_picture(screen_paused_dark(true, false, false), false), nullptr),
        "QC on a dark panel: the live picture of QC");

  printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
