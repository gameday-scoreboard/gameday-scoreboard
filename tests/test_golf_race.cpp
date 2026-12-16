// Host tests for the golf leaderboard made big: the race layout and the
// 23 s loop (golf_race.h), the country flags (golf_flags.h) and the painted
// race, climb chart and movers (golf_race_draw.h).
//
// The race data is the RSM Classic, round 4, as ESPN's leaderboard showed it
// before and after Hojgaard went clear: Greyserman, Thorbjornsen and Hojgaard
// T1 at -13 with Koivun, Neergaard and Li T4 at -12; then Hojgaard alone at
// -14, Koivun and Neergaard birdie to -13, Li stays at -12. Every expected
// value below is worked out by hand from those scores and the layout's
// numbers (128 wide: cup at x 104, 7 px a stroke; 64 wide: cup at 43, 4 px a
// stroke; lanes 9 px apart from y 9), not by calling the code under test.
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

// Row order is the board before the change. Ids are placeholders.
enum { GREYSERMAN, THORBJORNSEN, HOJGAARD, KOIVUN, NEERGAARD, LI, RSM_ROWS };
static const RaceRow kRsm[RSM_ROWS] = {
    // id, total, prev_total, place_before, place_now, thru
    {1, -13, -13, 1, 2, 9},  // Greyserman, T1 to T2
    {2, -13, -13, 1, 2, 8},  // Thorbjornsen, T1 to T2
    {3, -14, -13, 1, 1, 5},  // Hojgaard, birdie, alone at -14
    {4, -13, -12, 4, 2, 7},  // Koivun, birdie
    {5, -13, -12, 4, 2, 7},  // Neergaard, birdie
    {6, -12, -12, 4, 6, 6},  // Li, stays
};

static void test_rsm_order() {
  RaceOrder o = race_order(kRsm, RSM_ROWS);
  CHECK_EQ(o.n, 6);
  // Hojgaard leads; the four at -13 keep the old order (Greyserman,
  // Thorbjornsen ahead of Koivun, Neergaard); Li last.
  const int want[6] = {HOJGAARD, GREYSERMAN, THORBJORNSEN, KOIVUN, NEERGAARD, LI};
  for (int s = 0; s < 6; s++) CHECK_EQ(o.row_at_after[s], want[s]);
  CHECK_EQ(o.slot_after[HOJGAARD], 0);
  CHECK_EQ(o.slot_after[GREYSERMAN], 1);
  CHECK_EQ(o.slot_after[LI], 5);
  CHECK_EQ(o.slot_before[HOJGAARD], 2);
  CHECK_EQ(race_lead(kRsm, RSM_ROWS, false), -13);
  CHECK_EQ(race_lead(kRsm, RSM_ROWS, true), -14);
}

static void test_rsm_moved() {
  CHECK_EQ(places_moved(kRsm[HOJGAARD]), 0);    // T1 to 1
  CHECK_EQ(places_moved(kRsm[KOIVUN]), 2);      // T4 to T2
  CHECK_EQ(places_moved(kRsm[NEERGAARD]), 2);   // T4 to T2
  CHECK_EQ(places_moved(kRsm[LI]), -2);         // T4 to 6
  CHECK_EQ(places_moved(kRsm[GREYSERMAN]), -1); // T1 to T2
  RaceRow unknown = kRsm[LI];
  unknown.place_before = 0;
  CHECK_EQ(places_moved(unknown), 0);
}

// Six lanes of 9 px from y 9, the race's geometry before the top three:
// the change's timing and order, checked lane by lane.
static const RaceLayout kSixLanes{25, 62, 104, 7};

static void test_rsm_frames_six() {
  const RaceLayout l = kSixLanes;
  CHECK_EQ(l.cup_x, 104);
  CHECK_EQ(l.step, 7);
  CHECK_EQ(l.track_x, 62);
  // Two strokes back on the 128 layout: 104 - 2 * 7.
  CHECK_NEAR(ball_x(l, 2), 90);

  std::array<LaneFrame, kRaceRows> f{};

  // t = 0: nothing has rolled in yet, every ball waits 2 px before the lane.
  CHECK_EQ(race_frame(kRsm, RSM_ROWS, l, 0.0f, f), (size_t) 6);
  CHECK_NEAR(f[GREYSERMAN].ball_x, 60);
  CHECK_NEAR(f[LI].ball_x, 60);

  // t = 3.0: all arrived (Li, lane 6: 0.3 + 5 * 0.18 + 1.2 = 2.4 s), change
  // not started. Lead -13: Hojgaard on the cup in lane 3, Li one back.
  race_frame(kRsm, RSM_ROWS, l, 3.0f, f);
  CHECK_NEAR(f[HOJGAARD].ball_x, 104);
  CHECK_EQ(f[HOJGAARD].y, 9 + 2 * 9);
  CHECK_NEAR(f[LI].ball_x, 97);
  CHECK_EQ(f[LI].place, 4);
  CHECK(!f[KOIVUN].lit);
  CHECK(!f[LI].rolling);

  // t = 4.5: halfway (smoothstep of 0.5 is 0.5). Lead -13.5, Li still -12,
  // so 1.5 back: 104 - 10.5. Hojgaard halfway from lane 3 to lane 1.
  race_frame(kRsm, RSM_ROWS, l, 4.5f, f);
  CHECK_NEAR(f[LI].ball_x, 93.5);
  CHECK_EQ(f[HOJGAARD].y, 18);
  CHECK_NEAR(f[KOIVUN].total, -12.5);
  CHECK(f[KOIVUN].lit);
  CHECK(f[KOIVUN].rolling);
  CHECK(!f[LI].lit);
  CHECK_EQ(f[LI].place, 6);  // past halfway the new place shows

  // t = 10: settled. Lead -14: Li two back at 90, Koivun one back at 97 in
  // lane 4, Hojgaard on the cup in lane 1.
  race_frame(kRsm, RSM_ROWS, l, 10.0f, f);
  CHECK_NEAR(f[LI].ball_x, 90);
  CHECK_EQ(f[LI].y, 9 + 5 * 9);
  CHECK_NEAR(f[KOIVUN].ball_x, 97);
  CHECK_EQ(f[KOIVUN].y, 9 + 3 * 9);
  CHECK_NEAR(f[HOJGAARD].ball_x, 104);
  CHECK_EQ(f[HOJGAARD].y, 9);
  CHECK_EQ(f[GREYSERMAN].y, 18);
  CHECK(!f[KOIVUN].lit);
  for (int i = 0; i < RSM_ROWS; i++) CHECK(f[i].visible);
}

static void test_rsm_frames_64() {
  RaceLayout l = race_layout(64);
  CHECK_EQ(l.cup_x, 43);
  CHECK_EQ(l.step, 4);
  std::array<LaneFrame, kRaceRows> f{};
  race_frame(kRsm, RSM_ROWS, l, 10.0f, f);
  CHECK_NEAR(f[LI].ball_x, 35);  // 43 - 2 * 4
  CHECK_NEAR(f[HOJGAARD].ball_x, 43);
  CHECK_EQ(race_layout(96).cup_x, 43);  // narrower than 128 takes the 64 layout
}

// The top three at 128 x 64 and 64 x 64: three lanes 19 px apart from y 4.
// At t = 10 Hojgaard leads in lane 1, Greyserman and Thorbjornsen a stroke
// back in lanes 2 and 3, and Koivun, Neergaard and Li are below them.
static void test_rsm_frames_top_three() {
  RaceLayout l = race_layout(128);
  CHECK(l.top_three);
  CHECK_EQ((int) l.lanes, 3);
  CHECK_EQ(l.track_x, 38);
  CHECK_EQ(l.step, 8);
  std::array<LaneFrame, kRaceRows> f{};
  race_frame(kRsm, RSM_ROWS, l, 10.0f, f);
  CHECK_EQ(f[HOJGAARD].y, 4);
  CHECK_EQ(f[GREYSERMAN].y, 23);
  CHECK_EQ(f[THORBJORNSEN].y, 42);
  CHECK_NEAR(f[GREYSERMAN].ball_x, 96);  // 104 - 8
  CHECK(f[THORBJORNSEN].visible);
  CHECK(!f[KOIVUN].visible);
  CHECK(!f[LI].visible);
  // Before the change Hojgaard is third (T1 with the two ahead of him in
  // the read's order), in lane 3
  race_frame(kRsm, RSM_ROWS, l, 3.0f, f);
  CHECK_EQ(f[HOJGAARD].y, 42);
  CHECK(!f[KOIVUN].visible);
  l = race_layout(64);
  CHECK(l.top_three);
  CHECK_EQ(l.track_x, 17);
  race_frame(kRsm, RSM_ROWS, l, 10.0f, f);
  CHECK_NEAR(f[GREYSERMAN].ball_x, 39);  // 43 - 4
  CHECK_EQ(f[GREYSERMAN].y, 23);
  // The strip and the square keep six and four lanes' worth of their own
  CHECK(!race_layout(256).top_three);
  CHECK_EQ((int) race_layout(256).lanes, 6);
  CHECK(!race_layout(128, 128).top_three);
}

static void test_empty() {
  std::array<LaneFrame, kRaceRows> f{};
  RaceLayout l = race_layout(128);
  CHECK_EQ(race_frame(nullptr, 0, l, 5.0f, f), (size_t) 0);
  CHECK_EQ(race_frame(kRsm, 0, l, 5.0f, f), (size_t) 0);
  CHECK_EQ(race_frame(nullptr, 6, l, 5.0f, f), (size_t) 0);
  CHECK_EQ(race_order(nullptr, 3).n, 0);
  CHECK_EQ(race_lead(nullptr, 0, true), 0);
}

static void test_full() {
  // Twelve golfers at -10; the last one birdies to -11 and leads.
  RaceRow rows[14];
  for (int i = 0; i < 14; i++) {
    rows[i] = RaceRow{(uint32_t) (100 + i), -10, -10, 1, 2, 12};
  }
  rows[11].total = -11;
  rows[11].place_now = 1;
  // Rows 12 and 13 would lead by a mile but are past the twelve allowed.
  rows[12].total = -20;
  rows[13].total = -20;

  RaceOrder o = race_order(rows, 14);
  CHECK_EQ(o.n, kRaceRows);
  CHECK_EQ(o.row_at_after[0], 11);
  for (int s = 1; s < 12; s++) CHECK_EQ(o.row_at_after[s], s - 1);
  CHECK_EQ(race_lead(rows, 14, true), -11);

  std::array<LaneFrame, kRaceRows> f{};
  const RaceLayout l = kSixLanes;
  CHECK_EQ(race_frame(rows, 14, l, 10.0f, f), (size_t) 12);
  // The birdie climbs from lane 12, off the screen, to lane 1.
  CHECK(f[11].visible);
  CHECK_EQ(f[11].y, 9);
  CHECK_NEAR(f[11].ball_x, 104);
  // Everyone else drops a lane; lane 6 (row 4) is the last one on screen.
  CHECK(f[4].visible);
  CHECK_EQ(f[4].y, 9 + 5 * 9);
  CHECK_NEAR(f[4].ball_x, 97);
  CHECK(!f[5].visible);
  CHECK(!f[10].visible);
  // Before the change row 11 sits off the screen.
  race_frame(rows, 14, l, 3.0f, f);
  CHECK(!f[11].visible);
  CHECK(f[5].visible);

  // All tied, no change: the order never moves.
  for (int i = 0; i < 12; i++) rows[i].total = -10;
  o = race_order(rows, 12);
  for (int s = 0; s < 12; s++) CHECK_EQ(o.row_at_after[s], s);
}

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

// One painted frame of the RSM race at 128 x 64, the top three. RGB565
// values worked out by hand: white 0xFFFF; the lighter fairway stripe at
// 70% (23, 89, 22) is 0x12C2; the green at 70% (42, 137, 44) is 0x2C45.
static void test_draw() {
  static uint16_t buf[128 * 64];
  RaceCanvas c{buf, 128, 64, 0};
  const Flag *fl[RSM_ROWS] = {find_flag("usa"), find_flag("nor"), find_flag("den"),
                              find_flag("fin"), find_flag("den"), find_flag("chn")};
  for (auto &p : buf) p = 0;
  CHECK_EQ(draw_race(c, kRsm, fl, RSM_ROWS, 10.0f), (size_t) 6);
  // Three lanes from y 4, 19 px apart, the mowed lane on rows y+1 to y+17,
  // the 2x2 ball on rows y+8 and y+9. Hojgaard on the cup in lane 1 (rows
  // 12, 13), Greyserman a stroke back at 104 - 8 = 96 in lane 2 (y 23).
  CHECK_EQ(buf[12 * 128 + 104], 0xFFFF);
  CHECK_EQ(buf[13 * 128 + 105], 0xFFFF);
  CHECK_EQ(buf[31 * 128 + 96], 0xFFFF);
  CHECK_EQ(buf[32 * 128 + 97], 0xFFFF);
  // No flags: left of the lanes (x 38) stays black for the page's names.
  CHECK_EQ(buf[10 * 128 + 17], 0);
  CHECK_EQ(buf[10 * 128 + 2], 0);
  // At t = 10 the stripes have moved 40 px: x 62 in lane 1 is the lighter one.
  CHECK_EQ(buf[5 * 128 + 62], 0x12C2);
  // Lane 2's green, 4 px before the cup.
  CHECK_EQ(buf[24 * 128 + 100], 0x2C45);
  // The lane's top and bottom rows stay black; nothing under lane 3.
  CHECK_EQ(buf[23 * 128 + 62], 0);
  CHECK_EQ(buf[41 * 128 + 62], 0);
  CHECK_EQ(buf[61 * 128 + 62], 0);
  // The pole is 7 px from the top lane's top (y 5 to 11), not the lane's height.
  CHECK_EQ(buf[11 * 128 + 104], race_565(kRacePole));
  CHECK_EQ(buf[14 * 128 + 104], race_565(kRaceGreen2));  // under the ball, green

  // t = 0: no ball has rolled in; each waits as one dot at the lane start.
  for (auto &p : buf) p = 0;
  draw_race(c, kRsm, fl, RSM_ROWS, 0.0f);
  CHECK_EQ(buf[(4 + 9) * 128 + 38], 0xFFFF);
  CHECK(buf[(23 + 8) * 128 + 96] != 0xFFFF);

  // No golfers: lanes only, no ball, no crash.
  for (auto &p : buf) p = 0;
  CHECK_EQ(draw_race(c, nullptr, nullptr, 0, 10.0f), (size_t) 0);
  CHECK(buf[31 * 128 + 96] != 0xFFFF);
  CHECK_EQ(buf[5 * 128 + 62], 0x12C2);

  // 64 wide: Greyserman at 43 - 4 = 39 in lane 2, no flag at the left.
  static uint16_t small[64 * 64];
  RaceCanvas s{small, 64, 64, 0};
  for (auto &p : small) p = 0;
  draw_race(s, kRsm, nullptr, RSM_ROWS, 10.0f);
  CHECK_EQ(small[31 * 64 + 39], 0xFFFF);
  CHECK_EQ(small[10 * 64 + 0], 0);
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

// The bigger screens. The square (128 x 128): lanes 20 px apart from y 8,
// the words on each lane's top 12 rows and its mowed lane on the 7 under
// them, x 0 to 127, the cup at 118, 14 px a stroke, a 3 px ball. The strip
// (256 x 64): lanes as at 128 x 64, the mowed lane from x 90 to 231, the cup
// at 226, 14 px a stroke. Worked out from the RSM rows at t = 10 (the change
// done: Hojgaard leads at -14, Koivun one back, Li two back, in lane 6).
static void test_bigger_screens() {
  RaceLayout sq = race_layout(128, 128);
  CHECK_EQ(sq.lane_top, 8);
  CHECK_EQ(sq.lane_h, 20);
  CHECK_EQ(sq.cup_x, 118);
  CHECK(sq.big);
  RaceLayout st = race_layout(256, 64);
  CHECK_EQ(st.cup_x, 226);
  CHECK_EQ(st.lane_h, kLaneH);
  CHECK_EQ(st.name_chars, 12);
  CHECK_EQ(race_layout(128).name_chars, 7);  // 128 x 64 as it was
  CHECK_EQ(race_layout(128, 64).track_end, 0);

  static uint16_t sbuf[128 * 128];
  RaceCanvas s{sbuf, 128, 128, 0};
  const Flag *fl[RSM_ROWS] = {find_flag("usa"), find_flag("nor"), find_flag("den"),
                              find_flag("fin"), find_flag("den"), find_flag("chn")};
  for (auto &p : sbuf) p = 0;
  CHECK_EQ(draw_race(s, kRsm, fl, RSM_ROWS, 10.0f), (size_t) 6);
  // Li at 118 - 2 * 14 = 90 in lane 6 (y 108): the ball's rows 108 + 12 + 2
  // to + 4, x 90 to 92.
  CHECK_EQ(sbuf[122 * 128 + 90], 0xFFFF);
  CHECK_EQ(sbuf[124 * 128 + 92], 0xFFFF);
  CHECK(sbuf[121 * 128 + 90] != 0xFFFF);
  // Koivun one back, at 104, lane 4 (y 68): rows 82 to 84.
  CHECK_EQ(sbuf[82 * 128 + 104], 0xFFFF);
  // Hojgaard's flag in lane 1 beside the words: top left (20, 12), red.
  CHECK_EQ(sbuf[12 * 128 + 20], 0xD8E5);
  // Lane 1's mowed lane is rows 20 to 26 across the whole width; the
  // words' rows above it stay black.
  CHECK(sbuf[20 * 128 + 0] != 0);
  CHECK(sbuf[26 * 128 + 127] != 0);
  CHECK_EQ(sbuf[19 * 128 + 0], 0);
  CHECK_EQ(sbuf[27 * 128 + 0], 0);
  // Lane 2's green reaches 5 px before the cup (x 113), not 6.
  CHECK_EQ(sbuf[40 * 128 + 113], 0x2C45);
  CHECK(sbuf[40 * 128 + 112] != 0x2C45);
  // The pin over the leader's ball: x 118, rows 20 to 25.
  CHECK_EQ(sbuf[25 * 128 + 118], 0xCE59);
  CHECK(sbuf[26 * 128 + 118] != 0xCE59);

  static uint16_t wbuf[256 * 64];
  RaceCanvas w{wbuf, 256, 64, 0};
  for (auto &p : wbuf) p = 0;
  draw_race(w, kRsm, fl, RSM_ROWS, 10.0f);
  // Li at 226 - 28 = 198 in lane 6 (y 54): rows 57 and 58.
  CHECK_EQ(wbuf[57 * 256 + 198], 0xFFFF);
  CHECK_EQ(wbuf[58 * 256 + 199], 0xFFFF);
  CHECK_EQ(wbuf[10 * 256 + 17], 0xD8E5);
  CHECK(wbuf[9 * 256 + 231] != 0);
  CHECK_EQ(wbuf[9 * 256 + 232], 0);  // the totals' room
  CHECK_EQ(wbuf[9 * 256 + 89], 0);   // the names' room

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
  test_rsm_order();
  test_rsm_moved();
  test_rsm_frames_six();
  test_rsm_frames_top_three();
  test_rsm_frames_64();
  test_empty();
  test_full();
  test_climb_y();
  test_flags();
  test_draw();
  test_board_part();
  test_draw_climb();
  test_draw_movers();
  test_bigger_screens();
  printf("golf race: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
