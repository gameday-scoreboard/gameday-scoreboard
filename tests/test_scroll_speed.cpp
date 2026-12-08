// The Scroll Speed scale (components/gameday/scroll_speed.h) against the
// numbers it was decided by, worked out by hand rather than from the code:
// 10 scrolls like the old scale's 1 and 20 like its 9 (the old scale gave a
// character 280 - 26 x speed ms), 1 about one character a second, 5 about
// two, 15 about nine, and every step about 19% faster than the one below.
#include <cmath>
#include <cstdio>

#include "scroll_speed.h"

using namespace espn;

namespace {

int checks = 0;
int failures = 0;

#define CHECK(cond, ...)                          \
  do {                                            \
    checks++;                                     \
    if (!(cond)) {                                \
      failures++;                                 \
      printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      printf(__VA_ARGS__);                        \
      printf("\n");                               \
    }                                             \
  } while (0)

double chars_per_s(float speed) { return 1000.0 / scroll_ms_per_char(speed); }

void test_table() {
  // The old scale's 1 was 280 - 26 = 254 ms a character, its 9 280 - 234 = 46.
  CHECK(scroll_ms_per_char(10) == 254, "10 is %u ms a character, not the old 1's 254", scroll_ms_per_char(10));
  CHECK(scroll_ms_per_char(20) == 46, "20 is %u ms a character, not the old 9's 46", scroll_ms_per_char(20));
  // The decision's table, within a character a second.
  const struct {
    int step;
    double cps;
  } table[] = {{1, 1.0}, {5, 2.0}, {10, 3.9}, {15, 9.0}, {20, 22.0}};
  for (const auto &row : table)
    CHECK(std::fabs(chars_per_s(row.step) - row.cps) < 1.0, "%d moves %.2f characters a second, not about %.1f",
          row.step, chars_per_s(row.step), row.cps);
  // Even to the eye: each step 16% to 22% faster than the one below, and
  // never slower.
  for (int s = 2; s <= kScrollMax; s++) {
    double r = chars_per_s(s) / chars_per_s(s - 1);
    CHECK(r > 1.16 && r < 1.22, "%d is %.3f times %d", s, r, s - 1);
  }
  CHECK(kScrollMin == 1 && kScrollMax == 20 && kScrollDefault == 10, "the scale is %d to %d, default %d", kScrollMin,
        kScrollMax, kScrollDefault);
}

void test_steps() {
  CHECK(scroll_step(NAN) == 10, "no value yet scrolls at %d", scroll_step(NAN));
  CHECK(scroll_step(0) == 1 && scroll_step(-3) == 1, "below the scale isn't 1");
  CHECK(scroll_step(21) == 20 && scroll_step(1e9f) == 20 && scroll_step(INFINITY) == 20, "above the scale isn't 20");
  CHECK(scroll_step(7.0f) == 7 && scroll_step(6.6f) == 7 && scroll_step(6.4f) == 6, "a value between steps");
  for (int s = 1; s <= 20; s++)
    CHECK(scroll_step((float) s) == s, "%d reads as %d", s, scroll_step((float) s));
}

void test_anim() {
  // 30 characters plus LVGL's three-space gap, 33 x 254 ms at the default.
  const char *line = "1st & 10 at KC 25, 2nd quarter";
  CHECK(utf8_chars(line) == 30, "the line counts %zu characters", utf8_chars(line));
  CHECK(ticker_anim_ms(line, 10) == 33 * 254, "a pass takes %u ms", ticker_anim_ms(line, 10));
  // A middle dot is two bytes and one character.
  CHECK(utf8_chars("Q2 \xC2\xB7 3:12") == 9, "the middle dot counts %zu", utf8_chars("Q2 \xC2\xB7 3:12"));
  CHECK(ticker_anim_ms("Q2 \xC2\xB7 3:12", 20) == 12 * 46, "a short line at 20 takes %u ms",
        ticker_anim_ms("Q2 \xC2\xB7 3:12", 20));
  // No floor: a short line keeps the pace of a long one.
  CHECK(ticker_anim_ms("FINAL", 20) == 8 * 46, "a short line is held to %u ms", ticker_anim_ms("FINAL", 20));
  CHECK(ticker_anim_ms(nullptr, 10) == 3 * 254 && ticker_anim_ms("", 10) == 3 * 254, "no text");
}

}  // namespace

int main() {
  test_table();
  test_steps();
  test_anim();
  printf("test_scroll_speed: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
