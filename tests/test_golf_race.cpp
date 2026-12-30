// Host tests for the golf leaderboard made big: the 23 s loop and the climb's
// lines (golf_race.h), the country flags (golf_flags.h) and the painted climb
// chart and movers (golf_race_draw.h). test_golf_page.cpp has the race.
#include <cmath>
#include <cstdio>
#include <cstring>

#include "golf_flags.h"
#include "golf_race.h"
#include "golf_race_draw.h"

using namespace golf;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

#define CHECK_EQ(a, b)                                                         \
  do {                                                                         \
    checks++;                                                                  \
    auto va = (a);                                                             \
    auto vb = (b);                                                             \
    if (!(va == vb)) {                                                         \
      failures++;                                                              \
      printf("FAIL %s:%d: %s == %s (%g vs %g)\n", __FILE__, __LINE__, #a, #b,  \
             (double) va, (double) vb);                                        \
    }                                                                          \
  } while (0)

#define CHECK_NEAR(a, b)                                                       \
  do {                                                                         \
    checks++;                                                                  \
    double va = (a);                                                           \
    double vb = (b);                                                           \
    if (std::fabs(va - vb) > 0.01) {                                           \
      failures++;                                                              \
      printf("FAIL %s:%d: %s ~= %s (%g vs %g)\n", __FILE__, __LINE__, #a, #b,  \
             va, vb);                                                          \
    }                                                                          \
  } while (0)

static void test_climb_y() {
  CHECK_NEAR(climb_y(1), 10);
  CHECK_NEAR(climb_y(2), 19);
  CHECK_NEAR(climb_y(5), 46);
  // 17th: 46 + 16 * ln(3.4) / ln(12) = 46 + 16 * 1.22378 / 2.48491 = 53.880
  CHECK_NEAR(climb_y(17), 53.880);
  CHECK_NEAR(climb_y(60), 62);
  CHECK_NEAR(climb_y(147), 62);  // the whole RSM field: capped at the bottom
  CHECK_NEAR(climb_y(0), 62);    // unknown sits with 60th
}

static void test_flags() {
  CHECK_EQ(kFlagCount, 31);
  const Flag *eng = find_flag("eng");
  CHECK(eng != nullptr);
  if (eng) {
    // St George's cross: red down column 3 and across row 2, white elsewhere.
    CHECK_EQ(flag_pixel(eng, 0, 0), kFlagWhite);
    CHECK_EQ(flag_pixel(eng, 3, 0), kFlagRed);
    CHECK_EQ(flag_pixel(eng, 0, 2), kFlagRed);
    CHECK_EQ(flag_pixel(eng, 6, 4), kFlagWhite);
    CHECK_EQ(flag_pixel(eng, 3, 4), kFlagRed);
    CHECK_EQ(flag_pixel(eng, 2, 1), kFlagWhite);
  }
  CHECK(find_flag("ENG") == eng);
  CHECK(find_flag("eng.png") == eng);
  const Flag *usa = find_flag("usa");
  CHECK(usa != nullptr);
  if (usa) {
    // Blue canton 3x3 with a white star in the middle, red and white stripes.
    CHECK_EQ(flag_pixel(usa, 0, 0), kFlagBlue);
    CHECK_EQ(flag_pixel(usa, 1, 1), kFlagWhite);
    CHECK_EQ(flag_pixel(usa, 6, 0), kFlagRed);
    CHECK_EQ(flag_pixel(usa, 6, 1), kFlagWhite);
    CHECK_EQ(flag_pixel(usa, 0, 4), kFlagRed);
  }
  CHECK(find_flag("sko") != nullptr);
  CHECK(find_flag("zzz") == nullptr);
  CHECK(find_flag("") == nullptr);
  CHECK(find_flag(nullptr) == nullptr);
  CHECK(find_flag("en") == nullptr);
  CHECK(find_flag("engl") == nullptr);
  // Unknown codes draw grey, and so does a pixel outside the flag.
  CHECK_EQ(flag_pixel(nullptr, 2, 2), kFlagGrey);
  if (eng) CHECK_EQ(flag_pixel(eng, 7, 0), kFlagGrey);
  CHECK_EQ(kFlagPalette[kFlagGrey].r, 70);

  // Every pixel of every flag is a real colour, and no code repeats.
  for (int i = 0; i < kFlagCount; i++) {
    CHECK_EQ(std::strlen(kFlags[i].code), (size_t) 3);
    CHECK(find_flag(kFlags[i].code) == &kFlags[i]);
    for (int y = 0; y < kFlagH; y++)
      for (int x = 0; x < kFlagW; x++) {
        int b = kFlags[i].px[(y * kFlagW + x) / 2];
        int v = ((y * kFlagW + x) % 2) ? (b >> 4) : (b & 0x0F);
        CHECK(v < kFlagColours);
      }
  }
}

// The 23 s loop: race 0 to 8.5 s, climb to 16, movers to 23, then again.
static void test_board_part() {
  CHECK(board_part(0.0f).part == BoardPart::kRace);
  CHECK(board_part(8.4f).part == BoardPart::kRace);
  CHECK(board_part(8.5f).part == BoardPart::kClimb);
  CHECK_NEAR(board_part(8.5f).t, 0.0);
  CHECK_NEAR(board_part(10.0f).t, 1.5);
  CHECK(board_part(15.9f).part == BoardPart::kClimb);
  CHECK(board_part(16.0f).part == BoardPart::kMovers);
  CHECK_NEAR(board_part(20.0f).t, 4.0);
  CHECK(board_part(22.9f).part == BoardPart::kMovers);
  CHECK(board_part(23.0f).part == BoardPart::kRace);  // the loop again
  CHECK_NEAR(board_part(23.0f).t, 0.0);
  CHECK(board_part(23.0f + 9.0f).part == BoardPart::kClimb);
  CHECK_NEAR(board_part(23.0f + 9.0f).t, 0.5);
  CHECK(board_part(-3.0f).part == BoardPart::kRace);
  CHECK_NEAR(board_part(-3.0f).t, 0.0);
  CHECK(board_part(NAN).part == BoardPart::kRace);
}

// The climb chart, five golfers with made-up places after rounds 1 to 3
// (the first golfer 5th, 3rd, 1st, so every point of that line falls on a
// fixed row). RGB565 by hand: gold (255, 176, 0) 0xFD80, its line at 80%
// (204, 140, 0) 0xCC60, the guides (40, 40, 40) 0x2945.
static void test_draw_climb() {
  static uint16_t buf[128 * 64];
  RaceCanvas c{buf, 128, 64, 0};
  const ClimbRow rows[5] = {{{5, 3, 1}}, {{1, 2, 3}}, {{2, 1, 2}}, {{4, 4, 4}}, {{60, 30, 5}}};
  CHECK_EQ(climb_cols(128)[3], 66);
  CHECK_EQ(climb_cols(64)[1], 12);

  // s = 0.4: nothing grown yet, only the dotted guides at x 6, 26, 46, 66
  // on odd rows from 9.
  for (auto &p : buf) p = 0;
  draw_climb(c, rows, 5, 0.4f);
  CHECK_EQ(buf[61 * 128 + 6], 0x2945);
  CHECK_EQ(buf[62 * 128 + 6], 0);
  CHECK_EQ(buf[9 * 128 + 66], 0x2945);
  CHECK_EQ(buf[49 * 128 + 6], 0x2945);  // where the first dot will be

  // s = 1.1: the leader's line half grown, (1.1 - 0.4) / 1.4 = 0.5 of three
  // gaps. Points at y + 3: 5th (46) to 49, 3rd (28) to 31, 1st (10) to 13.
  // Gap 1 full: dot on (6, 49), line through (16, 40). Gap 2 half: dot on
  // (26, 31), line to (36, 22). Nothing past it, and the second golfer
  // hasn't started ((1.1 - 1.3) / 1.4 < 0).
  for (auto &p : buf) p = 0;
  draw_climb(c, rows, 5, 1.1f);
  CHECK_EQ(buf[49 * 128 + 6], 0xFD80);
  CHECK_EQ(buf[48 * 128 + 5], 0xFD80);
  CHECK_EQ(buf[40 * 128 + 16], 0xCC60);
  CHECK_EQ(buf[31 * 128 + 26], 0xFD80);
  CHECK_EQ(buf[22 * 128 + 36], 0xCC60);
  CHECK_EQ(buf[12 * 128 + 46], 0);  // no dot on (46, 13) yet; row 13 is a guide
  CHECK_EQ(buf[31 * 128 + 45], 0);  // golfer 2 (3rd after round 3): no dot on (46, 31) yet

  // s = 1.8: the leader's line done, (1.8 - 0.4) / 1.4 = 1. Dot on (46, 13),
  // line flat along y 13 to 66, and the marker for 1st now at x 65 to 67,
  // y 12 to 14.
  for (auto &p : buf) p = 0;
  draw_climb(c, rows, 5, 1.8f);
  CHECK_EQ(buf[13 * 128 + 46], 0xFD80);
  CHECK_EQ(buf[13 * 128 + 56], 0xCC60);
  CHECK_EQ(buf[12 * 128 + 65], 0xFD80);
  CHECK_EQ(buf[14 * 128 + 67], 0xFD80);

  // No golfers: the guides only.
  for (auto &p : buf) p = 0;
  draw_climb(c, nullptr, 0, 9.0f);
  CHECK_EQ(buf[61 * 128 + 6], 0x2945);
  CHECK_EQ(buf[13 * 128 + 46], 0x2945);
  CHECK_EQ(buf[12 * 128 + 46], 0);
}

// The movers. RGB565 by hand: green (60, 220, 90) 0x3EEB, red (255, 40, 40)
// 0xF945, dim (90, 90, 90) 0x5ACB, the gold bar (50, 34, 0) 0x3100, the
// sweep's middle (110, 80, 10) 0x6A81 and next to it (82, 60, 7) 0x51E0.
static void test_draw_movers() {
  static uint16_t buf[128 * 64];
  RaceCanvas c{buf, 128, 64, 0};
  const int8_t moved[5] = {0, 2, -1, 2, -2};
  const float third = 1.04719755f;  // pi / 3: sin(6 s) = sin(2 pi) = 0, no bob

  // s = pi / 3: every row in (the fifth by 0.48 + 0.5 s). The sweep's middle
  // at int(73.3 % 158 - 15) = 58.
  for (auto &p : buf) p = 0;
  draw_movers(c, moved, 5, third);
  CHECK_EQ(buf[9 * 128 + 0], 0x3100);
  CHECK_EQ(buf[16 * 128 + 127], 0x3100);
  CHECK_EQ(buf[9 * 128 + 58], 0x6A81);
  CHECK_EQ(buf[16 * 128 + 57], 0x51E0);
  CHECK_EQ(buf[17 * 128 + 0], 0);  // only the leader's row has the bar
  // Row 1, no move: a dash at x 70 to 74 on y 9 + 4.
  CHECK_EQ(buf[13 * 128 + 70], 0x5ACB);
  CHECK_EQ(buf[13 * 128 + 74], 0x5ACB);
  // Row 2 (y 17), up 2: tip (72, 19), then (71..73, 20), then (70..74, 21).
  CHECK_EQ(buf[19 * 128 + 72], 0x3EEB);
  CHECK_EQ(buf[20 * 128 + 71], 0x3EEB);
  CHECK_EQ(buf[21 * 128 + 74], 0x3EEB);
  CHECK_EQ(buf[19 * 128 + 71], 0);
  CHECK_EQ(buf[18 * 128 + 72], 0);
  // Row 3 (y 25), down 1: wide at y 29, tip at (72, 31).
  CHECK_EQ(buf[29 * 128 + 70], 0xF945);
  CHECK_EQ(buf[31 * 128 + 72], 0xF945);
  CHECK_EQ(buf[31 * 128 + 71], 0);
  CHECK_EQ(buf[28 * 128 + 72], 0);

  // s = 0.25: the leader's row is three quarters in, ease_out(0.5) = 0.75,
  // so 32 px still to come: the bar starts at x 32 and its dash at 102. The
  // sweep (int(17.5 - 15) = 2) is left of the bar, so not drawn.
  for (auto &p : buf) p = 0;
  draw_movers(c, moved, 5, 0.25f);
  CHECK_EQ(buf[9 * 128 + 31], 0);
  CHECK_EQ(buf[9 * 128 + 32], 0x3100);
  CHECK_EQ(buf[9 * 128 + 2], 0);
  CHECK_EQ(buf[13 * 128 + 102], 0x5ACB);

  // The bob: sin(6 s) = 1 at s = pi / 12 drops the up arrow 1 px, -1 at
  // pi / 4 lifts it. Down arrows stay put.
  for (auto &p : buf) p = 0;
  draw_mover_arrow(c, 10, 0, 3, 0.26179939f);
  CHECK_EQ(buf[3 * 128 + 12], 0x3EEB);
  CHECK_EQ(buf[2 * 128 + 12], 0);
  for (auto &p : buf) p = 0;
  draw_mover_arrow(c, 10, 0, 3, 0.78539816f);
  CHECK_EQ(buf[1 * 128 + 12], 0x3EEB);
  for (auto &p : buf) p = 0;
  draw_mover_arrow(c, 10, 0, -3, 0.26179939f);
  CHECK_EQ(buf[6 * 128 + 12], 0xF945);

  // 64 wide: arrows at x 37, row 2's tip at (39, 19).
  static uint16_t small[64 * 64];
  RaceCanvas s{small, 64, 64, 0};
  draw_movers(s, moved, 5, third);
  CHECK_EQ(small[19 * 64 + 39], 0x3EEB);

  // No rows: nothing drawn.
  for (auto &p : buf) p = 0;
  draw_movers(c, nullptr, 0, 2.0f);
  CHECK_EQ(buf[9 * 128 + 0], 0);
}

// The bigger screens' climb and movers.
static void test_bigger_screens() {
  static uint16_t sbuf[128 * 128], wbuf[256 * 64];
  RaceCanvas s{sbuf, 128, 128, 0}, w{wbuf, 256, 64, 0};
  // How they got here on a tall screen: rows 20 px apart from 10, the log
  // scale from 90 down to 124.
  CHECK_NEAR(climb_y(1, 128), 10);
  CHECK_NEAR(climb_y(2, 128), 30);
  CHECK_NEAR(climb_y(5, 128), 90);
  CHECK_NEAR(climb_y(17, 128), 106.744);
  CHECK_NEAR(climb_y(60, 128), 124);
  CHECK_NEAR(climb_y(0, 128), 124);
  CHECK_NEAR(climb_y(2, 64), 19);  // 64 tall as it was
  CHECK_EQ(climb_cols(256)[1], 56);
  CHECK_EQ(climb_cols(256)[3], 156);

  // The movers on the strip: three rows 15 px apart from y 9 in a column
  // 130 px wide, then two in the next. pi / 3 again: everyone in, no bob.
  const int8_t moved[5] = {0, 2, -1, 2, -2};
  const float third = 1.04719755f;
  for (auto &p : wbuf) p = 0;
  draw_movers(w, moved, 5, third);
  // The leader's bar: x 0 to 123, rows 9 to 22 (the sweep is at 58).
  CHECK_EQ(wbuf[9 * 256 + 0], 0x3100);
  CHECK_EQ(wbuf[22 * 256 + 123], 0x3100);
  CHECK_EQ(wbuf[9 * 256 + 124], 0);
  CHECK_EQ(wbuf[23 * 256 + 0], 0);
  // The fourth golfer, up 2, heads the second column (x 130, y 9): the
  // arrow twice the size at (132, 8), its tip the 2 x 2 block at (136, 12).
  CHECK_EQ(wbuf[12 * 256 + 136], 0x3EEB);
  CHECK_EQ(wbuf[13 * 256 + 137], 0x3EEB);
  CHECK_EQ(wbuf[11 * 256 + 136], 0);
  CHECK_EQ(wbuf[9 * 256 + 130], 0);  // no bar in the second column

  // On the square: rows 21 px apart from y 10, the bar 20 tall.
  for (auto &p : sbuf) p = 0;
  draw_movers(s, moved, 5, third);
  CHECK_EQ(sbuf[29 * 128 + 127], 0x3100);
  CHECK_EQ(sbuf[30 * 128 + 0], 0);
  // The leader (y 10), no move: the dash twice the size on the bar, x 2 to
  // 11, rows 20 and 21.
  CHECK_EQ(sbuf[20 * 128 + 2], 0x5ACB);
  CHECK_EQ(sbuf[21 * 128 + 11], 0x5ACB);
  CHECK_EQ(sbuf[20 * 128 + 12], 0x3100);
}

int main() {
  test_climb_y();
  test_flags();
  test_board_part();
  test_draw_climb();
  test_draw_movers();
  test_bigger_screens();
  printf("golf race: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
