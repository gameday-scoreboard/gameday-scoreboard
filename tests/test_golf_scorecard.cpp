// Host tests for the golf scorecard (golf_scorecard.h, golf_scorecard_draw.h)
// on recorded rounds. Golfers come from tests/fixtures/golf_competitors.json
// and, for the triple bogey and the eagle, from ESPN's RSM Classic 2026
// scoreboard (strokes typed here by hand). The Seaside Course's pars are
// from ESPN's RSM leaderboard. Every expected colour class and today's total
// below was worked out by hand from those strokes and pars, and each today
// matches the to-par ESPN sent for that round. Build with `make` in tests/.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ArduinoJson.h"
#include "golf_test_doc.h"
#include "golf_scorecard.h"
#include "golf_scorecard_draw.h"
#include "golf_test_doc.h"

using namespace golf;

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
#define CHECK_EQ(a, b)                                                                     \
  do {                                                                                     \
    checks++;                                                                              \
    long long va_ = (long long)(a), vb_ = (long long)(b);                                  \
    if (va_ != vb_) {                                                                      \
      failures++;                                                                          \
      printf("FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, va_, vb_); \
    }                                                                                      \
  } while (0)

// Sea Island Golf Club, Seaside Course, par 70 (35 out, 35 in).
static const CoursePars kSeaside = {4, 4, 3, 4, 4, 3, 5, 4, 4, 4, 4, 3, 4, 4, 5, 4, 3, 4};
static const CoursePars kNoPars = {};

static std::string read_file(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static const std::string &doc() {
  static const std::string d = read_file("fixtures/golf_competitors.json");
  return d;
}

static GolfCompetitor find(const char *id) {
  GolfCompetitor g;
  bool ok = golf_test::find_golfer(doc().data(), doc().size(), id, g);
  CHECK(ok);
  return g;
}

// A golfer with one round, for rounds typed from the recording.
static GolfCompetitor one_round(int round, const int (&strokes)[18], int to_par) {
  GolfCompetitor g;
  int played = 0;
  for (int h = 0; h < 18; h++) {
    g.strokes[round - 1][h] = static_cast<uint8_t>(strokes[h]);
    played += strokes[h] ? 1 : 0;
  }
  g.round_to_par[round - 1] = static_cast<int8_t>(to_par);
  g.current_round = static_cast<uint8_t>(round);
  g.thru = static_cast<uint8_t>(played);
  return g;
}

// Short names for the expected classes.
constexpr HoleClass N = HoleClass::kNotPlayed, Q = HoleClass::kNoPar, A = HoleClass::kAce, E = HoleClass::kEagle,
                    B = HoleClass::kBirdie, P = HoleClass::kPar, O = HoleClass::kBogey, D = HoleClass::kDouble;

static void check_classes(const CardRound &c, const HoleClass (&want)[18], int line) {
  for (int h = 0; h < 18; h++) {
    checks++;
    if (c.cls[h] != want[h]) {
      failures++;
      printf("FAIL line %d: hole %d class %d, want %d\n", line, h + 1, (int)c.cls[h], (int)want[h]);
    }
  }
}

static void check_order(const CardRound &c, const int (&want)[18], int line) {
  for (int k = 0; k < 18; k++) {
    checks++;
    if (c.play_order[k] != want[k]) {
      failures++;
      printf("FAIL line %d: play_order[%d] = %d, want %d\n", line, k, c.play_order[k], want[k]);
    }
  }
}

// ------------------------------------------------------------------- layout

static void test_hole_class() {
  // Strokes against par, one of each, worked out by hand.
  CHECK(hole_class(0, 4) == HoleClass::kNotPlayed);
  CHECK(hole_class(1, 3) == HoleClass::kAce);
  CHECK(hole_class(1, 4) == HoleClass::kAce);  // an ace on a par 4 is still an ace
  CHECK(hole_class(1, 0) == HoleClass::kAce);  // and needs no par
  CHECK(hole_class(2, 5) == HoleClass::kEagle);  // albatross: gold too
  CHECK(hole_class(3, 5) == HoleClass::kEagle);
  CHECK(hole_class(3, 4) == HoleClass::kBirdie);
  CHECK(hole_class(4, 4) == HoleClass::kPar);
  CHECK(hole_class(5, 4) == HoleClass::kBogey);
  CHECK(hole_class(6, 4) == HoleClass::kDouble);
  CHECK(hole_class(7, 4) == HoleClass::kDouble);
  CHECK(hole_class(20, 3) == HoleClass::kDouble);
  CHECK(hole_class(4, 0) == HoleClass::kNoPar);
  // The mockup's colours.
  CHECK_EQ(hole_colours(HoleClass::kBirdie).fill, 0xC81414);
  CHECK_EQ(hole_colours(HoleClass::kBogey).fill, 0x1E46C8);
  CHECK_EQ(hole_colours(HoleClass::kEagle).fill, 0xFFBE00);
  CHECK_EQ(hole_colours(HoleClass::kAce).fill, 0xFFBE00);
  CHECK_EQ(hole_colours(HoleClass::kDouble).fill, 0x5A148C);
  CHECK(!hole_colours(HoleClass::kPar).has_fill);
  CHECK(!hole_colours(HoleClass::kNoPar).has_fill);
  CHECK_EQ(hole_colours(HoleClass::kEagle).text, 0x000000);
  CHECK_EQ(hole_colours(HoleClass::kPar).text, 0xE1E1E1);
}

// The mockup's cells: 128 wide at x = 1 + 14c, rows at y 29 and 50, 13 x 11;
// 64 wide at x = 1 + 7c, rows at y 20 and 32, 6 x 10.
static void test_geometry() {
  CardRect r = card_cell(128, 1);
  CHECK_EQ(r.x, 1);
  CHECK_EQ(r.y, 29);
  CHECK_EQ(r.w, 13);
  CHECK_EQ(r.h, 11);
  r = card_cell(128, 9);
  CHECK_EQ(r.x, 113);
  CHECK_EQ(r.y, 29);
  r = card_cell(128, 10);
  CHECK_EQ(r.x, 1);
  CHECK_EQ(r.y, 50);
  r = card_cell(128, 18);
  CHECK_EQ(r.x, 113);
  CHECK_EQ(r.x + r.w - 1, 125);
  CHECK_EQ(r.y + r.h - 1, 60);
  r = card_cell(64, 1);
  CHECK_EQ(r.x, 1);
  CHECK_EQ(r.y, 20);
  CHECK_EQ(r.w, 6);
  CHECK_EQ(r.h, 10);
  r = card_cell(64, 18);
  CHECK_EQ(r.x, 57);
  CHECK_EQ(r.y, 32);
  CHECK_EQ(r.x + r.w - 1, 62);
  CHECK_EQ(card_geom(128).number_y[1], 42);
  CHECK_EQ(card_geom(64).today_y, 46);
  CHECK_EQ(card_geom(64).on_y, 55);
  CHECK_EQ(card_geom(96).cell_pitch, 7);  // narrower than 128 gets the 64 layout

  // Every cell on the panel and none overlapping, both widths.
  for (int w : {128, 64}) {
    for (int a = 1; a <= 18; a++) {
      CardRect ra = card_cell(w, a);
      CHECK(ra.x >= 0 && ra.y >= 0 && ra.x + ra.w <= w && ra.y + ra.h <= 64);
      for (int b = a + 1; b <= 18; b++) {
        CardRect rb = card_cell(w, b);
        bool apart = ra.x + ra.w <= rb.x || rb.x + rb.w <= ra.x || ra.y + ra.h <= rb.y || rb.y + rb.h <= ra.y;
        CHECK(apart);
      }
    }
  }

  // The strokes digit sits where the mockup put it: 4 px in on a 13 wide
  // cell, 1 px on a 6 wide one, 1 px down on both.
  int x, y;
  card_digit_xy(card_cell(128, 1), x, y);
  CHECK_EQ(x, 5);
  CHECK_EQ(y, 30);
  card_digit_xy(card_cell(64, 1), x, y);
  CHECK_EQ(x, 2);
  CHECK_EQ(y, 21);

  // Rounds-only boxes: two a row on the rows of cells.
  r = card_round_box(128, 1);
  CHECK_EQ(r.x, 1);
  CHECK_EQ(r.w, 62);
  CHECK_EQ(r.y, 29);
  r = card_round_box(128, 4);
  CHECK_EQ(r.x, 64);
  CHECK_EQ(r.x + r.w - 1, 125);
  CHECK_EQ(r.y, 50);
  r = card_round_box(64, 2);
  CHECK_EQ(r.x, 32);
  CHECK_EQ(r.x + r.w - 1, 61);
}

// Marco Penge's final round at the RSM Classic, Seaside, from the 1st tee:
// 65, five under. Bogey on 6, birdies on 7, 8, 11, 14, 15 and 18.
static void test_penge_round4() {
  GolfCompetitor g = find("4585549");
  CHECK_EQ(card_total(g), -16);  // ESPN's score: "-16"
  CardRound c = card_round(g, kSeaside);
  CHECK_EQ(c.round, 4);
  CHECK_EQ(c.thru, 18);
  CHECK_EQ(c.start_hole, 1);
  CHECK_EQ(c.on_hole, 0);
  CHECK_EQ(c.on_par, 0);
  CHECK(c.pars_fit);
  CHECK(c.today_known);
  CHECK_EQ(c.today, -5);
  CHECK(!card_thru_starred(c));
  const HoleClass want[18] = {P, P, P, P, P, O, B, B, P, P, B, P, P, B, B, P, P, B};
  check_classes(c, want, __LINE__);
  const int order[18] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18};
  check_order(c, order, __LINE__);
}

// Penge's round 3, Seaside: 68, two under. Bogey on 10, birdies on 11, 15
// and 18, the front nine all pars.
static void test_penge_round3() {
  GolfCompetitor g = find("4585549");
  g.current_round = 3;
  CardRound c = card_round(g, kSeaside);
  CHECK(c.pars_fit);
  CHECK_EQ(c.today, -2);
  const HoleClass want[18] = {P, P, P, P, P, P, P, P, P, O, B, P, P, P, B, P, P, B};
  check_classes(c, want, __LINE__);
}

// Penge's round 1 was on the Plantation Course (68 was four under, so par
// 72). The Seaside pars add up to two under, not ESPN's four, so the card
// keeps the cells plain and shows ESPN's -4. Without the check his 2 on the
// 7th would show as an albatross.
static void test_round_on_another_course() {
  GolfCompetitor g = find("4585549");
  g.current_round = 1;
  CardRound c = card_round(g, kSeaside);
  CHECK(!c.pars_fit);
  CHECK(c.today_known);
  CHECK_EQ(c.today, -4);
  for (int h = 0; h < 18; h++) CHECK(c.cls[h] == HoleClass::kNoPar);
}

// Brooks Koepka, RSM round 3, Seaside: 67, three under, with a 7 on the par
// 4 4th (a triple bogey).
static const int kKoepkaR3[18] = {4, 4, 3, 7, 4, 3, 4, 3, 3, 4, 3, 3, 5, 4, 4, 4, 2, 3};

static void test_triple_bogey() {
  CardRound c = card_round(one_round(3, kKoepkaR3, -3), kSeaside);
  CHECK(c.pars_fit);
  CHECK_EQ(c.today, -3);
  const HoleClass want[18] = {P, P, P, D, P, P, B, B, B, P, B, P, O, P, B, P, B, B};
  check_classes(c, want, __LINE__);
  CHECK_EQ(hole_colours(c.cls[3]).fill, 0x5A148C);  // purple
}

// The same round with the 2 on the par 3 17th made an ace (edited): four
// under, and the 17th gold.
static void test_ace() {
  int s[18];
  memcpy(s, kKoepkaR3, sizeof(s));
  s[16] = 1;
  CardRound c = card_round(one_round(3, s, -4), kSeaside);
  CHECK(c.pars_fit);
  CHECK_EQ(c.today, -4);
  CHECK(c.cls[16] == HoleClass::kAce);
  CHECK_EQ(hole_colours(c.cls[16]).fill, 0xFFBE00);
}

// Emiliano Grillo, RSM round 3, Seaside: 68, two under, with every colour:
// an eagle 3 on the par 5 15th, a double on 11, bogeys on 8 and 18.
static void test_every_colour() {
  const int s[18] = {4, 3, 3, 4, 4, 3, 5, 5, 4, 3, 6, 2, 4, 3, 3, 4, 3, 5};
  CardRound c = card_round(one_round(3, s, -2), kSeaside);
  CHECK(c.pars_fit);
  CHECK_EQ(c.today, -2);
  const HoleClass want[18] = {P, B, P, P, P, P, P, O, P, B, D, B, P, B, E, P, P, O};
  check_classes(c, want, __LINE__);
}

// Ben James, World Wide Technology Championship round 2, from the 10th tee,
// thru 9 at four under. No pars for that course here, so cells are plain
// and today is ESPN's.
static void test_tenth_tee_in_progress() {
  GolfCompetitor g = find("5077389");
  CHECK_EQ(card_total(g), -11);  // ESPN's score: "-11"
  CardRound c = card_round(g, kNoPars);
  CHECK_EQ(c.round, 2);
  CHECK_EQ(c.thru, 9);
  CHECK_EQ(c.start_hole, 10);
  CHECK_EQ(c.on_hole, 1);  // the back nine done, on to the 1st
  CHECK_EQ(c.on_par, 0);
  CHECK(card_thru_starred(c));
  CHECK(!c.pars_fit);
  CHECK(c.today_known);
  CHECK_EQ(c.today, -4);
  const HoleClass want[18] = {N, N, N, N, N, N, N, N, N, Q, Q, Q, Q, Q, Q, Q, Q, Q};
  check_classes(c, want, __LINE__);
  const int order[18] = {10, 11, 12, 13, 14, 15, 16, 17, 18, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  check_order(c, order, __LINE__);
}

// Penge's Seaside round 3 cut to holes 10 to 18, as if he'd started on the
// 10th tee and was thru 9 (edited): two under (bogey 10, birdies 11, 15,
// 18), on the par 4 1st.
static GolfCompetitor penge_r3_back_nine() {
  GolfCompetitor g = find("4585549");
  for (int h = 0; h < 9; h++) g.strokes[2][h] = 0;
  g.strokes[3] = {};
  g.round_to_par[2] = -2;
  g.round_to_par[3] = kNotPlayed;
  g.current_round = 3;
  g.thru = 9;
  return g;
}

static void test_tenth_tee_with_pars() {
  CardRound c = card_round(penge_r3_back_nine(), kSeaside);
  CHECK_EQ(c.start_hole, 10);
  CHECK_EQ(c.thru, 9);
  CHECK_EQ(c.on_hole, 1);
  CHECK_EQ(c.on_par, 4);
  CHECK(card_thru_starred(c));
  CHECK(c.pars_fit);
  CHECK_EQ(c.today, -2);
  const HoleClass want[18] = {N, N, N, N, N, N, N, N, N, O, B, P, P, P, B, P, P, B};
  check_classes(c, want, __LINE__);
}

// Beau Hossler, WWT round 2 from the 1st tee, even thru 13: on the 14th.
static void test_first_tee_in_progress() {
  GolfCompetitor g = find("6011");
  CHECK_EQ(card_total(g), -6);  // ESPN's score: "-6"
  CardRound c = card_round(g, kNoPars);
  CHECK_EQ(c.start_hole, 1);
  CHECK_EQ(c.thru, 13);
  CHECK_EQ(c.on_hole, 14);
  CHECK(!card_thru_starred(c));
  CHECK_EQ(c.today, 0);
  CHECK(c.today_known);
}

// Jeeno Thitikul, LPGA CME Group Tour Championship: rounds but no holes.
// The card shows the rounds only.
static void test_rounds_only() {
  GolfCompetitor g = find("10982");
  CHECK_EQ(card_total(g), -24);  // ESPN's score: "-24"
  CardRound c = card_round(g, kSeaside);
  CHECK_EQ(c.round, 0);
  CHECK_EQ(c.thru, 0);
  CHECK_EQ(c.on_hole, 0);
  CHECK(!c.today_known);
  CHECK_EQ(card_lit(c, 5.0f), 0);
}

// Peter Lonard before the DP World Australian Open starts: nothing played.
static void test_not_started() {
  GolfCompetitor g = find("277");
  CHECK_EQ(card_total(g), 0);
  CardRound c = card_round(g, kSeaside);
  CHECK_EQ(c.round, 0);
}

// Odd shapes ESPN could send.
static void test_odd_rounds() {
  // A score missing on the 6th, 1 to 9 otherwise played: reads from the 1st,
  // thru counts 8 and the hole they're on is the gap.
  const int gap[18] = {4, 4, 3, 4, 4, 0, 5, 4, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  CardRound c = card_round(one_round(2, gap, 0), kSeaside);
  CHECK_EQ(c.start_hole, 1);
  CHECK_EQ(c.thru, 8);
  CHECK_EQ(c.on_hole, 6);
  CHECK(c.pars_fit);
  CHECK_EQ(c.today, 0);

  // A shotgun start on the 5th, thru 8: on the 13th.
  const int shotgun[18] = {0, 0, 0, 0, 4, 3, 5, 4, 4, 4, 4, 3, 0, 0, 0, 0, 0, 0};
  c = card_round(one_round(1, shotgun, 0), kSeaside);
  CHECK_EQ(c.start_hole, 5);
  CHECK_EQ(c.thru, 8);
  CHECK_EQ(c.on_hole, 13);
  CHECK(card_thru_starred(c));

  // A round started from the 10th that has come round to the 3rd.
  const int wrap[18] = {4, 4, 3, 0, 0, 0, 0, 0, 0, 4, 4, 3, 4, 4, 5, 4, 3, 4};
  c = card_round(one_round(1, wrap, 0), kSeaside);
  CHECK_EQ(c.start_hole, 10);
  CHECK_EQ(c.thru, 12);
  CHECK_EQ(c.on_hole, 4);

  // No ESPN to-par for the round: the pars are taken as they are.
  const int nopar[18] = {3, 4, 3, 4, 4, 3, 5, 4, 4, 4, 4, 3, 4, 4, 5, 4, 3, 4};
  GolfCompetitor g = one_round(4, nopar, 0);
  g.round_to_par[3] = kNotPlayed;
  c = card_round(g, kSeaside);
  CHECK(c.pars_fit);
  CHECK_EQ(c.today, -1);

  // A round number out of range is a rounds-only card.
  g.current_round = 5;
  CHECK_EQ(card_round(g, kSeaside).round, 0);
}

static void test_timing() {
  CardRound c = card_round(find("4585549"), kSeaside);
  CHECK_EQ(card_lit(c, -1.0f), 0);
  CHECK_EQ(card_lit(c, 0.0f), 1);
  CHECK_EQ(card_lit(c, 0.05f), 1);
  CHECK_EQ(card_lit(c, 0.5f), 6);   // 0.5 / 0.09 = 5.6
  CHECK_EQ(card_lit(c, 1.6f), 18);  // 17.8
  CHECK_EQ(card_lit(c, 7.9f), 18);
  CHECK(card_hole_lit(c, 6, 0.5f));
  CHECK(!card_hole_lit(c, 7, 0.5f));
  // Thru 9 from the 10th: holes 10, 11, 12 at 0.2 s, never the 1st.
  CardRound b = card_round(penge_r3_back_nine(), kSeaside);
  CHECK_EQ(card_lit(b, 0.2f), 3);
  CHECK(card_hole_lit(b, 12, 0.2f));
  CHECK(!card_hole_lit(b, 13, 0.2f));
  CHECK_EQ(card_lit(b, 5.0f), 9);
  CHECK(!card_hole_lit(b, 1, 5.0f));
  // The blink: on for the first half second, off for the next.
  CHECK(card_on_blink(0.0f));
  CHECK(card_on_blink(0.4f));
  CHECK(!card_on_blink(0.6f));
  CHECK(card_on_blink(1.1f));
}

// -------------------------------------------------------------------- draw

struct Frame {
  int w, h;
  std::vector<uint16_t> px;
  CardCanvas canvas;
  Frame(int w_, int h_) : w(w_), h(h_), px(static_cast<size_t>(w_) * h_, 0) {
    canvas.px = px.data();
    canvas.w = w;
    canvas.h = h;
  }
  uint16_t at(int x, int y) const { return px[static_cast<size_t>(y) * w + x]; }
  int count(uint16_t v) const {
    int n = 0;
    for (uint16_t p : px) n += p == v ? 1 : 0;
    return n;
  }
};

// RGB565 of the mockup's colours, worked out by hand.
constexpr uint16_t kRed565 = 0xC8A2;     // (200, 20, 20)
constexpr uint16_t kBlue565 = 0x1A39;    // (30, 70, 200)
constexpr uint16_t kGold565 = 0xFDE0;    // (255, 190, 0)
constexpr uint16_t kPurple565 = 0x58B1;  // (90, 20, 140)
constexpr uint16_t kDot565 = 0x39E7;     // (60, 60, 60)
constexpr uint16_t kOutline565 = 0x7BCF;  // (120, 120, 120)

static uint16_t cell_centre(const Frame &f, int hole) {
  CardRect r = card_cell(f.w, hole);
  return f.at(r.x + r.w / 2, r.y + r.h / 2);
}

static void test_draw_finished_round() {
  CardRound c = card_round(find("4585549"), kSeaside);
  // Half a second in, holes 1 to 6: the bogey on 6 is blue, 7 not yet lit.
  Frame f(128, 64);
  CHECK_EQ(draw_scorecard(f.canvas, c, 0.5f), 6);
  CHECK_EQ(cell_centre(f, 6), kBlue565);
  CHECK_EQ(cell_centre(f, 7), 0);
  CHECK_EQ(cell_centre(f, 1), 0);  // par: plain
  CHECK_EQ(f.count(kBlue565), 13 * 11);
  CHECK_EQ(f.count(kRed565), 0);

  // All lit: six red birdie cells, one blue, no dots, no outline.
  Frame g(128, 64);
  CHECK_EQ(draw_scorecard(g.canvas, c, 4.0f), 18);
  for (int h : {7, 8, 11, 14, 15, 18}) CHECK_EQ(cell_centre(g, h), kRed565);
  CHECK_EQ(g.count(kRed565), 6 * 13 * 11);
  CHECK_EQ(g.count(kBlue565), 13 * 11);
  CHECK_EQ(g.count(kDot565), 0);
  CHECK_EQ(g.count(kOutline565), 0);
  // The cell's corners are filled and the pixel past it isn't.
  CardRect r = card_cell(128, 18);
  CHECK_EQ(g.at(r.x, r.y), kRed565);
  CHECK_EQ(g.at(r.x + r.w - 1, r.y + r.h - 1), kRed565);
  CHECK_EQ(g.at(r.x + r.w, r.y), 0);

  // The same on 64 x 64: 6 x 10 cells, the 18th inside the panel.
  Frame s(64, 64);
  draw_scorecard(s.canvas, c, 4.0f);
  CHECK_EQ(s.count(kRed565), 6 * 6 * 10);
  CHECK_EQ(cell_centre(s, 18), kRed565);
}

static void test_draw_colours() {
  int ace[18];
  memcpy(ace, kKoepkaR3, sizeof(ace));
  ace[16] = 1;
  Frame f(128, 64);
  draw_scorecard(f.canvas, card_round(one_round(3, ace, -4), kSeaside), 4.0f);
  CHECK_EQ(cell_centre(f, 4), kPurple565);  // the triple bogey
  CHECK_EQ(cell_centre(f, 17), kGold565);   // the ace
  CHECK_EQ(cell_centre(f, 13), kBlue565);
  const int grillo[18] = {4, 3, 3, 4, 4, 3, 5, 5, 4, 3, 6, 2, 4, 3, 3, 4, 3, 5};
  Frame g(64, 64);
  draw_scorecard(g.canvas, card_round(one_round(3, grillo, -2), kSeaside), 4.0f);
  CHECK_EQ(cell_centre(g, 15), kGold565);  // the eagle
  CHECK_EQ(cell_centre(g, 11), kPurple565);
}

static void test_draw_tenth_tee() {
  CardRound c = card_round(penge_r3_back_nine(), kSeaside);
  // At 0.2 s: 10 (bogey) and 11 (birdie) lit, 15 not yet; dots on 1 to 9,
  // and the 1st outlined.
  Frame f(128, 64);
  CHECK_EQ(draw_scorecard(f.canvas, c, 0.2f), 3);
  CHECK_EQ(cell_centre(f, 10), kBlue565);
  CHECK_EQ(cell_centre(f, 11), kRed565);
  CHECK_EQ(cell_centre(f, 15), 0);
  for (int h = 1; h <= 9; h++) CHECK_EQ(cell_centre(f, h), kDot565);
  CardRect r = card_cell(128, 1);
  CHECK_EQ(f.at(r.x, r.y), kOutline565);
  CHECK_EQ(f.count(kOutline565), 2 * 13 + 2 * 9);
  CHECK_EQ(f.at(card_cell(128, 2).x, card_cell(128, 2).y), 0);
  // At 0.7 s the outline is off; by 1 s all nine are lit.
  Frame g(128, 64);
  CHECK_EQ(draw_scorecard(g.canvas, c, 1.0f), 9);
  CHECK_EQ(cell_centre(g, 15), kRed565);
  CHECK_EQ(cell_centre(g, 18), kRed565);
  Frame k(128, 64);
  draw_scorecard(k.canvas, c, 0.7f);
  CHECK_EQ(k.count(kOutline565), 0);
  CHECK_EQ(k.count(kDot565), 9);
}

static void test_draw_rounds_only() {
  CardRound c = card_round(find("10982"), kSeaside);
  Frame f(128, 64);
  CHECK_EQ(draw_scorecard(f.canvas, c, 4.0f), 0);
  // Four frames of 62 x 11, no cell colours.
  CHECK_EQ(f.count(kDot565), 4 * (2 * 62 + 2 * 9));
  CHECK_EQ(f.count(kRed565), 0);
  CHECK_EQ(f.at(1, 29), kDot565);
  Frame s(64, 64);
  draw_scorecard(s.canvas, c, 4.0f);
  CHECK_EQ(s.count(kDot565), 4 * (2 * 30 + 2 * 8));
}

// A canvas smaller than the card, and none at all: writes off the edge are
// dropped.
static void test_draw_clipped() {
  CardRound c = card_round(find("4585549"), kSeaside);
  Frame f(40, 40);
  draw_scorecard(f.canvas, c, 4.0f);
  CHECK(f.count(kRed565) > 0);
  CardCanvas none;
  CHECK_EQ(draw_scorecard(none, c, 4.0f), 18);
}

// A round set as the current one before any hole of it is played (a golfer
// between rounds, or a page that sets the round itself): nothing lit, no
// start tee, on the 1st, and the holes in order from 1.
static void test_round_not_started() {
  GolfCompetitor g;
  g.strokes[0] = {4, 4, 3, 4, 4, 3, 5, 4, 4, 4, 4, 3, 4, 4, 5, 4, 3, 4};
  g.round_to_par[0] = 0;
  g.current_round = 2;
  CardRound c = card_round(g, kSeaside);
  CHECK_EQ(c.round, 2);
  CHECK_EQ(c.start_hole, 0);
  CHECK_EQ(c.thru, 0);
  CHECK_EQ(c.on_hole, 1);
  for (int k = 0; k < 18; k++) CHECK_EQ(c.play_order[k], k + 1);
  CHECK(!card_thru_starred(c));
}

// The bigger screens. The 128 x 128 square: the two rows of nine at x =
// 1 + 14c, y 65 and 105, 13 x 22. The 256 x 64 strip: all 18 in one row at
// x = 2 + 14c, y 38, 13 x 24. The strokes twice the size, centred.
static void test_geometry_bigger() {
  CardRect r = card_cell(128, 1, 128);
  CHECK_EQ(r.x, 1);
  CHECK_EQ(r.y, 65);
  CHECK_EQ(r.h, 22);
  r = card_cell(128, 18, 128);
  CHECK_EQ(r.x, 113);
  CHECK_EQ(r.y, 105);
  CHECK_EQ(r.y + r.h - 1, 126);
  r = card_cell(256, 10, 64);
  CHECK_EQ(r.x, 128);
  CHECK_EQ(r.y, 38);
  r = card_cell(256, 18, 64);
  CHECK_EQ(r.x, 240);
  CHECK_EQ(r.x + r.w - 1, 252);
  CHECK_EQ(r.y + r.h - 1, 61);
  CHECK(card_geom(256, 64).big);
  CHECK(!card_geom(128, 64).big);
  CHECK_EQ(card_geom(128, 128).number_y[1], 96);
  for (int k = 0; k < 2; k++) {
    const int w = k == 0 ? 128 : 256, h = k == 0 ? 128 : 64;
    for (int a = 1; a <= 18; a++) {
      CardRect ra = card_cell(w, a, h);
      CHECK(ra.x >= 0 && ra.y >= 0 && ra.x + ra.w <= w && ra.y + ra.h <= h);
      for (int b = a + 1; b <= 18; b++) {
        CardRect rb = card_cell(w, b, h);
        bool apart = ra.x + ra.w <= rb.x || rb.x + rb.w <= ra.x || ra.y + ra.h <= rb.y || rb.y + rb.h <= ra.y;
        CHECK(apart);
      }
    }
  }
  int x, y;
  card_digit_xy(card_cell(128, 1, 128), x, y, true);
  CHECK_EQ(x, 3);
  CHECK_EQ(y, 68);
  card_digit_xy(card_cell(256, 1, 64), x, y, true);
  CHECK_EQ(x, 4);
  CHECK_EQ(y, 42);
  // Rounds only: on the strip four boxes in the one row, 62 wide.
  r = card_round_box(256, 4, 64);
  CHECK_EQ(r.x, 191);
  CHECK_EQ(r.x + r.w - 1, 252);
  CHECK_EQ(r.y, 38);
  r = card_round_box(128, 4, 128);
  CHECK_EQ(r.x, 64);
  CHECK_EQ(r.y, 105);
}

int main() {
  if (doc().empty()) {
    printf("FAIL: fixtures/golf_competitors.json not found (run from tests/)\n");
    return 1;
  }
  test_hole_class();
  test_geometry();
  test_geometry_bigger();
  test_penge_round4();
  test_penge_round3();
  test_round_on_another_course();
  test_triple_bogey();
  test_ace();
  test_every_colour();
  test_tenth_tee_in_progress();
  test_tenth_tee_with_pars();
  test_first_tee_in_progress();
  test_rounds_only();
  test_not_started();
  test_odd_rounds();
  test_timing();
  test_draw_finished_round();
  test_draw_colours();
  test_draw_tenth_tee();
  test_draw_rounds_only();
  test_draw_clipped();
  test_round_not_started();
  printf("golf scorecard static tables: kHoleColours %u bytes, kCardGeom %u bytes; CardRound %u bytes\n",
         (unsigned)sizeof(kHoleColours), (unsigned)sizeof(kCardGeom), (unsigned)sizeof(CardRound));
  printf("test_golf_scorecard: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
