// Host tests for the golf leaderboard's race layout (golf_race.h) and its
// country flags (golf_flags.h).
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

static void test_rsm_frames_128() {
  RaceLayout l = race_layout(128);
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
  RaceLayout l = race_layout(128);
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

// One painted frame of the RSM race. RGB565 values worked out by hand:
// white 0xFFFF; Denmark's red (220, 30, 40) is 0xD8E5; the lighter fairway
// stripe at 70% (23, 89, 22) is 0x12C2; the green at 70% (42, 137, 44) is
// 0x2C45; the grey box (70, 70, 70) is 0x4228.
static void test_draw() {
  static uint16_t buf[128 * 64];
  RaceCanvas c{buf, 128, 64, 0};
  const Flag *fl[RSM_ROWS] = {find_flag("usa"), find_flag("nor"), find_flag("den"),
                              find_flag("fin"), find_flag("den"), find_flag("chn")};
  for (auto &p : buf) p = 0;
  CHECK_EQ(draw_race(c, kRsm, fl, RSM_ROWS, 10.0f), (size_t) 6);
  // Li two back at x 90 in lane 6 (y 54): the 2x2 ball at rows 57 and 58.
  CHECK_EQ(buf[57 * 128 + 90], 0xFFFF);
  CHECK_EQ(buf[58 * 128 + 91], 0xFFFF);
  // Koivun one back at x 97 in lane 4 (y 36).
  CHECK_EQ(buf[39 * 128 + 97], 0xFFFF);
  // Hojgaard's Danish flag in lane 1: top left (17, 10) red.
  CHECK_EQ(buf[10 * 128 + 17], 0xD8E5);
  // At t = 10 the stripes have moved 40 px: x 62 in lane 1 is the lighter one.
  CHECK_EQ(buf[9 * 128 + 62], 0x12C2);
  // Lane 2's green, 4 px before the cup.
  CHECK_EQ(buf[18 * 128 + 100], 0x2C45);
  // Left of the flags stays black: the page writes the places there.
  CHECK_EQ(buf[10 * 128 + 2], 0);

  // t = 0: no ball has rolled in; each waits as one dot at the lane start.
  for (auto &p : buf) p = 0;
  draw_race(c, kRsm, fl, RSM_ROWS, 0.0f);
  CHECK_EQ(buf[(9 + 4) * 128 + 62], 0xFFFF);
  CHECK(buf[(54 + 3) * 128 + 90] != 0xFFFF);

  // No golfers: lanes only, no ball, no crash.
  for (auto &p : buf) p = 0;
  CHECK_EQ(draw_race(c, nullptr, nullptr, 0, 10.0f), (size_t) 0);
  CHECK(buf[57 * 128 + 90] != 0xFFFF);
  CHECK_EQ(buf[9 * 128 + 62], 0x12C2);

  // 64 wide with no flags given (grey boxes): Li at 43 - 2 * 4 = 35.
  static uint16_t small[64 * 64];
  RaceCanvas s{small, 64, 64, 0};
  draw_race(s, kRsm, nullptr, RSM_ROWS, 10.0f);
  CHECK_EQ(small[57 * 64 + 35], 0xFFFF);
  CHECK_EQ(small[10 * 64 + 0], 0x4228);
}

int main() {
  test_rsm_order();
  test_rsm_moved();
  test_rsm_frames_128();
  test_rsm_frames_64();
  test_empty();
  test_full();
  test_climb_y();
  test_flags();
  test_draw();
  printf("golf race: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
