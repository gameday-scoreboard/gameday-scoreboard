// Host tests for golf_card_look.h, the golf card's picture between games:
// the hole a golfer is on, whether the board moved since the last turn, and
// frames at 128x64 and 64x64 checked pixel by pixel. The boards are typed
// in here; every expected place and colour below was worked out by hand
// from the card's layout. Build with `make` in tests/.
#include <cstdio>
#include <cstring>
#include <vector>

#include "golf_card_look.h"

using namespace espn;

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

static GolfRow row(uint32_t id, const char *last, uint16_t place, bool tied, const char *score, uint8_t thru,
                   uint8_t start, bool fav = false) {
  GolfRow r;
  r.id = id;
  snprintf(r.last, sizeof(r.last), "%s", last);
  snprintf(r.name, sizeof(r.name), "X. %s", last);
  r.place = place;
  r.pos = place;
  r.tied = tied;
  snprintf(r.score, sizeof(r.score), "%s", score);
  r.thru = thru;
  r.scores.thru = thru;
  r.scores.start_hole = start;
  r.scores.current_round = 4;  // board()'s round
  r.favorite = fav;
  return r;
}

static GolfBoard board(std::vector<GolfRow> rows) {
  GolfBoard b;
  b.valid = true;
  b.state = GolfState::IN;
  b.round = 4;
  b.event_id = 401;
  for (const GolfRow &r : rows)
    b.rows.push_back(r);
  return b;
}

// A canvas with a guard band after it, so a write past the picture shows.
struct Pic {
  int w, h;
  std::vector<uint16_t> px;
  GolfCardCanvas c;
  Pic(int w_, int h_) : w(w_), h(h_), px((size_t) w_ * h_ + 256, 0xBEEF) {
    c.px = px.data();
    c.w = w;
    c.h = h;
    c.stride = w;
  }
  uint16_t at(int x, int y) const { return px[(size_t) y * w + x]; }
  bool guard_ok() const {
    for (size_t i = (size_t) w * h; i < px.size(); i++)
      if (px[i] != 0xBEEF)
        return false;
    return true;
  }
  // Pixels of colour rgb inside x0..x1, y0..y1 (ends excluded)
  int count(int x0, int y0, int x1, int y1, uint32_t rgb) const {
    const uint16_t v = GolfCardCanvas::rgb565(rgb);
    int n = 0;
    for (int y = y0; y < y1; y++)
      for (int x = x0; x < x1; x++)
        n += at(x, y) == v ? 1 : 0;
    return n;
  }
};

static GolfCardTurn turn_of(const GolfBoard &now, const GolfBoard *was, bool wide, const uint32_t *follow = nullptr,
                            size_t nfollow = 0) {
  GolfCardTurn t;
  golf_card_rows(now, 0, wide, follow, nfollow, t.now, t.name_x);
  if (was != nullptr) {
    uint8_t nx = 0;
    golf_card_rows(*was, 0, wide, follow, nfollow, t.was, nx);
    t.changed = golf_card_changed(t.was, t.now);
    if (!t.changed)
      for (GolfCardRow &r : t.was)
        r = GolfCardRow{};
  }
  t.third = t.third_was = t.now[2];
  return t;
}

static void test_hole() {
  GolfBoard b = board({});
  char h[3];
  golf_card_hole(b, row(1, "A", 1, false, "-3", 0, 1), h);
  CHECK(strcmp(h, "1") == 0);  // on the first tee
  golf_card_hole(b, row(1, "A", 1, false, "-3", 14, 1), h);
  CHECK(strcmp(h, "15") == 0);
  golf_card_hole(b, row(1, "A", 1, false, "-3", 9, 10), h);
  CHECK(strcmp(h, "1") == 0);  // started on 10, round the turn onto 1
  golf_card_hole(b, row(1, "A", 1, false, "-3", 4, 10), h);
  CHECK(strcmp(h, "14") == 0);
  golf_card_hole(b, row(1, "A", 1, false, "-3", 18, 10), h);
  CHECK(strcmp(h, "F") == 0);
  golf_card_hole(b, row(1, "A", 1, false, "-3", 5, 0), h);
  CHECK(h[0] == '\0');  // no holes in the read: the LPGA, the DP World Tour
  // Round 3 is on and the leader, who started round 2 on 10, hasn't teed
  // off: the read's latest holes are round 2's, the board's thru is 0
  GolfRow waiting = row(1, "A", 1, false, "-9", 0, 10);
  waiting.scores.current_round = 2;
  waiting.scores.thru = 18;
  b.round = 3;
  golf_card_hole(b, waiting, h);
  CHECK(h[0] == '\0');
  waiting.scores.current_round = 3;  // his first hole, off the 1st
  waiting.scores.start_hole = 1;
  waiting.thru = waiting.scores.thru = 1;
  golf_card_hole(b, waiting, h);
  CHECK(strcmp(h, "2") == 0);
  // A playoff is ESPN's round 5, with no holes: the latest are round 4's
  b.round = 5;
  b.playoff = true;
  golf_card_hole(b, row(1, "A", 1, true, "-16", 0, 1), h);
  CHECK(h[0] == '\0');
  b.round = 4;
  b.playoff = false;
  b.state = GolfState::POST;
  golf_card_hole(b, row(1, "A", 1, false, "-3", 18, 1), h);
  CHECK(h[0] == '\0');  // a final has nobody on the course
}

static void test_changed() {
  const GolfBoard a = board({row(1, "Greyserman", 1, false, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1),
                             row(3, "Smalley", 3, false, "-13", 12, 1)});
  GolfCardRow ra[3], rb[3], none[3];
  uint8_t nx;
  golf_card_rows(a, 0, true, nullptr, 0, ra, nx);
  CHECK(!golf_card_changed(none, ra));  // no last turn
  CHECK(!golf_card_changed(ra, ra));
  // Li birdies the 16th and ties Greyserman
  const GolfBoard b = board({row(1, "Greyserman", 1, true, "-16", 14, 1), row(2, "Li", 1, true, "-16", 16, 1),
                             row(3, "Smalley", 3, false, "-13", 12, 1)});
  golf_card_rows(b, 0, true, nullptr, 0, rb, nx);
  CHECK(golf_card_changed(ra, rb));
  // Only a hole played, at the same score
  GolfBoard c = board({row(1, "Greyserman", 1, false, "-16", 15, 1), row(2, "Li", 2, false, "-15", 15, 1),
                       row(3, "Smalley", 3, false, "-13", 12, 1)});
  golf_card_rows(c, 0, true, nullptr, 0, rb, nx);
  CHECK(golf_card_changed(ra, rb));
  // Fourth catches third: Smalley is T3 and nothing else moved. A single
  // panel shows no T in that row, so there is nothing to move there.
  const GolfBoard d = board({row(1, "Greyserman", 1, false, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1),
                             row(3, "Smalley", 3, true, "-13", 12, 1), row(4, "Penge", 3, true, "-13", 11, 1)});
  golf_card_rows(d, 0, true, nullptr, 0, rb, nx);
  CHECK(golf_card_changed(ra, rb));
  golf_card_rows(a, 0, false, nullptr, 0, ra, nx);
  golf_card_rows(d, 0, false, nullptr, 0, rb, nx);
  CHECK(!golf_card_changed(ra, rb));
  // The leader caught shows on both: the strip has the T
  const GolfBoard e = board({row(1, "Greyserman", 1, true, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1),
                             row(3, "Smalley", 3, false, "-13", 12, 1)});
  golf_card_rows(e, 0, false, nullptr, 0, rb, nx);
  CHECK(golf_card_changed(ra, rb));
}

// Third is T3 now that fourth caught them: the turn opens on the 3, the row
// rolls, and T3 is in after it. The T is drawn in the gold or dim place colour
// at x 0 to 4, left of where a plain 3 sits.
static void test_third_tied() {
  const std::vector<GolfRow> top = {row(1, "Greyserman", 1, false, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1)};
  std::vector<GolfRow> a = top, b = top;
  a.push_back(row(3, "Smalley", 3, false, "-13", 12, 1));
  b.push_back(row(3, "Smalley", 3, true, "-13", 12, 1));
  b.push_back(row(4, "Penge", 3, true, "-13", 11, 1));
  const GolfBoard was = board(a), now = board(b);
  const GolfCardTurn t = turn_of(now, &was, true);
  CHECK(t.changed);
  Pic p(128, 64), still(128, 64);
  golf_card_draw(p.c, t, 300, 300, true);  // the old board
  golf_card_draw(still.c, turn_of(was, nullptr, true), 300, 300, true);
  CHECK(p.count(0, 51, 128, 64, kGolfDim) == still.count(0, 51, 128, 64, kGolfDim));
  golf_card_draw(p.c, t, 1100, 1100, true);  // half way: on the move
  golf_card_draw(still.c, turn_of(now, nullptr, true), 1100, 1100, true);
  int differ = 0;
  for (int y = 51; y < 64; y++)
    for (int x = 0; x < 128; x++)
      differ += p.c.get(x, y) != still.c.get(x, y);
  CHECK(differ > 50);
  golf_card_draw(p.c, t, 3000, 3000, true);
  golf_card_draw(still.c, turn_of(now, nullptr, true), 3000, 3000, true);
  differ = 0;
  for (int y = 35; y < 64; y++)
    for (int x = 0; x < 128; x++)
      differ += p.c.get(x, y) != still.c.get(x, y);
  CHECK(differ == 0);
}

// A turn cut off in its first 0.7 s never left the last turn's board, so the
// next one moves from that again.
static void test_left() {
  const GolfBoard was = board({row(1, "Greyserman", 1, false, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1)});
  const GolfBoard now = board({row(2, "Li", 1, false, "-17", 16, 1), row(1, "Greyserman", 2, false, "-16", 14, 1)});
  const GolfCardTurn t = turn_of(now, &was, true);
  CHECK(golf_card_left(t, 400)[0].id == 1u);
  CHECK(golf_card_left(t, 700)[0].id == 2u);
  CHECK(golf_card_left(t, 6000)[0].id == 2u);
  // A turn with nothing to move opens on its own board
  CHECK(golf_card_left(turn_of(now, nullptr, true), 0)[0].id == 2u);
}

// +1 to +2 is blue already: it flashes white. E to +1 is blue only now, so
// that one flashes white too, and -2 to -1 blue.
static void test_flash_over_par() {
  const char *was_score[] = {"+1", "E", "-2"}, *now_score[] = {"+2", "+1", "-1"};
  const uint32_t flash[] = {kGolfWhite, kGolfWhite, kGolfBlue}, still[] = {kGolfBlue, kGolfBlue, kGolfRed};
  for (int i = 0; i < 3; i++) {
    const GolfBoard was = board({row(1, "Li", 1, false, "-9", 14, 1), row(2, "Penge", 2, false, was_score[i], 15, 1)});
    const GolfBoard now = board({row(1, "Li", 1, false, "-9", 14, 1), row(2, "Penge", 2, false, now_score[i], 16, 1)});
    const GolfCardTurn t = turn_of(now, &was, true);
    Pic p(128, 64);
    golf_card_draw(p.c, t, 1600, 1600, true);
    CHECK(p.count(100, 37, 128, 50, flash[i]) > 10);
    CHECK(p.count(100, 37, 128, 50, still[i]) == 0);
    golf_card_draw(p.c, t, 1900, 1900, true);
    CHECK(p.count(100, 37, 128, 50, still[i]) > 10);
  }
}

static void test_frames_wide() {
  // Greyserman leads at -16 on the 15th (14 played from the 1st tee)
  const GolfBoard now = board({row(1, "Greyserman", 1, false, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1),
                               row(3, "Smalley", 3, false, "-13", 12, 1)});
  GolfCardTurn t = turn_of(now, nullptr, true);
  CHECK(!t.changed);
  CHECK(strcmp(t.now[0].hole, "15") == 0);
  CHECK(strcmp(t.now[0].text.name, "GREYSER") == 0);
  Pic p(128, 64);
  golf_card_draw(p.c, t, 0, 0, true);
  CHECK(p.guard_ok());
  CHECK(p.at(0, 0) == GolfCardCanvas::rgb565(kGolfCardGround));     // the strip
  CHECK(p.count(0, 34, 128, 35, kGolfGold) == 128);                 // the gold rule under it
  CHECK(p.count(4, 15, 5, 29, kGolfCardPin) == 14);                 // the pin below the flag
  CHECK(p.count(0, 29, 10, 33, kGolfCardGreen) > 20);               // the green
  CHECK(p.count(5, 2, 20, 15, kGolfCardFlag) > 100);                // the flag
  CHECK(p.count(5, 2, 20, 15, kGolfWhite) > 5);                     // 15 on it
  CHECK(p.count(22, 2, 78, 18, kGolfWhite) > 80);                   // GREYSER in 8x16
  CHECK(p.count(22, 20, 40, 32, kGolfGold) > 5);                    // his place, gold
  CHECK(p.count(80, 1, 128, 33, kGolfRed) > 150);                   // -16 twice the size, red
  CHECK(p.count(78, 1, 80, 33, kGolfWhite) == 0);                   // a gap between a 7 letter name and -16
  CHECK(p.count(78, 1, 80, 33, kGolfRed) == 0);
  CHECK(p.count(0, 37, 128, 50, kGolfWhite) > 10);                  // LI on the second row
  CHECK(p.count(100, 37, 128, 50, kGolfRed) > 15);                  // -15
  CHECK(p.count(100, 51, 128, 64, kGolfRed) > 15);                  // -13 on the third
  CHECK(p.count(0, 35, 128, 37, 0xFFFFFF) == 0);                    // nothing between strip and rows
}

static void test_frames_change() {
  // At the last turn Greyserman led at -16 and Li was second at -15. Since
  // then Greyserman bogeyed (-15) and Li, followed (orange), birdied to -16
  // and leads alone.
  const uint32_t follow[] = {2};
  const GolfBoard was = board({row(1, "Greyserman", 1, false, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1, true),
                               row(3, "Smalley", 3, false, "-13", 12, 1)});
  const GolfBoard now = board({row(2, "Li", 1, false, "-16", 16, 1, true), row(1, "Greyserman", 2, false, "-15", 15, 1),
                               row(3, "Smalley", 3, false, "-13", 13, 1)});
  GolfCardTurn t = turn_of(now, &was, true, follow, 1);
  CHECK(t.changed);
  CHECK(t.now[0].text.name_rgb == kGolferColours[0]);
  Pic p(128, 64);
  // 0.3 s: the board as the last turn left it, Greyserman in the strip
  golf_card_draw(p.c, t, 300, 300, true);
  CHECK(p.count(22, 2, 78, 18, kGolfWhite) > 80);
  CHECK(p.count(22, 2, 78, 18, kGolferColours[0]) == 0);
  CHECK(p.count(20, 37, 64, 50, kGolferColours[0]) > 10);  // Li second, in his colour
  // 1.1 s: half way, both leaders partly in the strip
  golf_card_draw(p.c, t, 1100, 1100, true);
  CHECK(p.count(0, 0, 128, 34, kGolferColours[0]) > 0);
  // 3.0 s: Li leads, the glint is gone, Greyserman second
  golf_card_draw(p.c, t, 3000, 3000, true);
  CHECK(p.count(22, 2, 78, 18, kGolferColours[0]) > 30);
  CHECK(p.count(22, 2, 78, 18, kGolfWhite) == 0);
  CHECK(p.count(20, 37, 64, 50, kGolfWhite) > 30);
  CHECK(p.count(100, 37, 128, 50, kGolfRed) > 15);
  // 1.69 s: the glint is over LI in the strip, and lights his orange name
  Pic still = p;
  golf_card_draw(p.c, t, 1686, 1686, true);
  CHECK(p.count(22, 2, 38, 18, kGolferColours[0]) < still.count(22, 2, 38, 18, kGolferColours[0]));
  // 1.6 s: Greyserman's score went up, so it flashes blue; the glint lights
  // part of the strip's text
  golf_card_draw(p.c, t, 1600, 1600, true);
  CHECK(p.count(100, 37, 128, 50, kGolfBlue) > 15);
  CHECK(p.count(100, 37, 128, 50, kGolfRed) == 0);
  golf_card_draw(p.c, t, 1900, 1900, true);  // off between flashes
  CHECK(p.count(100, 37, 128, 50, kGolfBlue) == 0);
  CHECK(p.guard_ok());
}

static void test_frames_narrow_and_third() {
  // A followed golfer far down the board slides into the third row
  const uint32_t follow[] = {9};
  const GolfBoard now = board({row(1, "Greyserman", 1, false, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1),
                               row(3, "Smalley", 3, false, "-13", 12, 1), row(9, "Koepka", 41, true, "-4", 11, 10, true)});
  GolfCardTurn t = turn_of(now, nullptr, false, follow, 1);
  CHECK(strcmp(t.now[0].text.name, "GREYS") == 0);
  uint8_t nx = 0;
  GolfCardRow step1[3];
  golf_card_rows(now, 1, false, follow, 1, step1, nx);
  t.third_was = t.third;
  t.third = step1[2];
  CHECK(t.third.id == 9u);
  Pic p(64, 64);
  golf_card_draw(p.c, t, 4000, 0, false);  // the slide starts: Smalley still there
  CHECK(p.count(0, 48, 64, 61, kGolferColours[0]) == 0);
  golf_card_draw(p.c, t, 5000, 1000, false);  // KOEPK in orange, 41st (no T on a single panel)
  CHECK(p.count(11, 48, 64, 61, kGolferColours[0]) > 30);
  CHECK(p.count(0, 50, 10, 58, kGolfDim) > 5);
  CHECK(p.count(0, 30, 64, 31, kGolfGold) == 64);  // the rule under a 30 px strip
  CHECK(p.count(40, 12, 64, 28, kGolfRed) > 40);    // -16 in 8x16
  CHECK(p.guard_ok());
  // A board of one: the rows that aren't there stay dark
  const GolfBoard one = board({row(1, "Greyserman", 1, false, "-16", 14, 1)});
  GolfCardTurn t1 = turn_of(one, nullptr, false);
  golf_card_draw(p.c, t1, 0, 0, false);
  CHECK(p.count(0, 31, 64, 64, 0x000000) == 64 * 33);
  CHECK(p.guard_ok());
}

static void test_place_past_100() {
  // Tied 100th, followed: "100" ends at x = 16 with no T cut off at the left
  // edge, so the row is the one an untied 100th has.
  const uint32_t follow[] = {9};
  Pic tied(128, 64), alone(128, 64);
  for (Pic *p : {&tied, &alone}) {
    const GolfBoard b = board({row(1, "Greyserman", 1, false, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1),
                               row(3, "Smalley", 3, false, "-13", 12, 1),
                               row(9, "Koepka", 100, p == &tied, "+4", 11, 10, true)});
    GolfCardTurn t = turn_of(b, nullptr, true, follow, 1);
    GolfCardRow step1[3];
    uint8_t nx = 0;
    golf_card_rows(b, 1, true, follow, 1, step1, nx);
    t.third_was = t.third = step1[2];
    golf_card_draw(p->c, t, 5000, 1000, true);
  }
  CHECK(tied.count(0, 51, 17, 64, kGolfDim) > 15);
  CHECK(tied.px == alone.px);
}

int main() {
  test_hole();
  test_changed();
  test_third_tied();
  test_left();
  test_flash_over_par();
  test_frames_wide();
  test_frames_change();
  test_frames_narrow_and_third();
  test_place_past_100();
  printf("test_golf_card: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
