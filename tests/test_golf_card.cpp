// Host tests for golf_card_look.h, the golf card's flip board between
// games: the hole a golfer is on, whether the board moved since the last
// turn, frames at 128x64 and 64x64 checked pixel by pixel, and the light a
// turn gives. The boards are typed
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
}

static const uint32_t kOrange = kGolferColours[0];

static void test_frames_wide() {
  // Greyserman leads at -16 through 14, nothing to move from
  const GolfBoard now = board({row(1, "Greyserman", 1, false, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1),
                               row(3, "Smalley", 3, false, "-13", 18, 1)});
  GolfCardTurn t = turn_of(now, nullptr, true);
  CHECK(!t.changed);
  CHECK(strcmp(t.now[0].text.name, "GREYSER") == 0);
  Pic p(128, 64);
  golf_card_draw(p.c, t, 0, 0, true);
  CHECK(p.guard_ok());
  CHECK(p.at(0, 0) == GolfCardCanvas::rgb565(kGolfFlipBoard));
  CHECK(p.count(0, 0, 128, 9, kGolfFlipPlate) > 20);  // LEADERS
  CHECK(p.count(0, 0, 128, 9, kGolfGold) == 0);
  CHECK(p.count(0, 10, 18, 26, kGolfGold) > 5);         // 1, gold, on the board
  CHECK(p.count(20, 10, 78, 26, kGolfFlipPlate) > 500);  // the cream plate
  CHECK(p.count(20, 10, 78, 26, kGolfFlipInk) > 80);     // GREYSER on it
  CHECK(p.count(80, 10, 96, 26, kGolfFlipSlot) > 150);   // the slot
  CHECK(p.count(80, 10, 96, 26, kGolfFlipPlate) > 10);   // 14 in it
  CHECK(p.count(98, 10, 128, 26, kGolfFlipTile) > 300);  // the score's tile
  CHECK(p.count(98, 10, 128, 26, kGolfRed) > 30);        // 16, red, no minus
  CHECK(p.count(98, 28, 128, 44, kGolfRed) > 30);        // Li's 15
  CHECK(p.count(80, 46, 96, 62, kGolfFlipPlate) > 5);    // Smalley's F
  CHECK(p.count(98, 46, 128, 62, kGolfRed) > 30);
  CHECK(p.count(0, 26, 128, 28, kGolfFlipBoard) == 256);  // the board between rows
  CHECK(p.count(0, 62, 128, 64, kGolfFlipBoard) == 256);
  // No minus sign anywhere: the tile's text is two digits, 16 px wide
  int xs = 128, xe = 0;
  for (int x = 98; x < 128; x++)
    if (p.count(x, 10, x + 1, 26, kGolfRed) > 0) {
      xs = x < xs ? x : xs;
      xe = x;
    }
  CHECK(xe - xs < 16);
}

static void test_frames_change() {
  // At the last turn Greyserman led at -16 and Li, followed (orange), was
  // second at -15. Since then Greyserman bogeyed and Li birdied: Li leads
  // alone.
  const uint32_t follow[] = {2};
  const GolfBoard was = board({row(1, "Greyserman", 1, false, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1, true),
                               row(3, "Smalley", 3, false, "-13", 12, 1)});
  const GolfBoard now = board({row(2, "Li", 1, false, "-16", 16, 1, true), row(1, "Greyserman", 2, false, "-15", 15, 1),
                               row(3, "Smalley", 3, false, "-13", 13, 1)});
  GolfCardTurn t = turn_of(now, &was, true, follow, 1);
  CHECK(t.changed);
  Pic p(128, 64);
  // 0.3 s: the board as the last turn left it
  golf_card_draw(p.c, t, 300, 300, true);
  CHECK(p.count(20, 10, 78, 26, kGolfFlipPlate) > 500);
  CHECK(p.count(20, 28, 78, 44, kOrange) > 500);  // Li's plate, second
  CHECK(p.count(0, 0, 128, 9, kGolfGold) == 0);
  // 0.89 s: the top plate a quarter through its flip, the old face squashed
  // to 8 rows in the middle of its 16
  golf_card_draw(p.c, t, 890, 890, true);
  CHECK(p.count(20, 10, 78, 14, kGolfFlipPlate) == 0);
  CHECK(p.count(20, 14, 78, 22, kGolfFlipPlate) > 200);
  CHECK(p.count(20, 22, 78, 26, kGolfFlipPlate) == 0);
  CHECK(p.count(20, 10, 78, 14, kGolfFlipBoard) == 58 * 4);
  // 0.98 s: edge on, a dark line
  golf_card_draw(p.c, t, 980, 980, true);
  CHECK(p.count(20, 10, 78, 26, kGolfFlipPlate) == 0);
  CHECK(p.count(20, 10, 78, 26, kOrange) == 0);
  CHECK(p.count(20, 18, 78, 19, golf_card_mix(kOrange, 0, 0.6f)) == 58);
  // 1.07 s: the new face opening, Li's orange
  golf_card_draw(p.c, t, 1070, 1070, true);
  CHECK(p.count(20, 14, 78, 22, kOrange) > 200);
  CHECK(p.count(20, 10, 78, 14, kOrange) == 0);
  // 3.0 s: Li leads, Greyserman second, the header says so in gold
  golf_card_draw(p.c, t, 3000, 3000, true);
  CHECK(p.count(20, 10, 78, 26, kOrange) > 500);
  CHECK(p.count(20, 28, 78, 44, kGolfFlipPlate) > 500);
  CHECK(p.count(98, 28, 128, 44, kGolfRed) > 30);
  CHECK(p.count(39, 0, 89, 9, kGolfGold) > 20);  // NEW LEADER
  CHECK(p.count(27, 0, 38, 9, kGolfGold) == 0);  // not the longer TIED AT THE TOP
  // 4.0 s: back to LEADERS
  golf_card_draw(p.c, t, 4000, 4000, true);
  CHECK(p.count(0, 0, 128, 9, kGolfGold) == 0);
  CHECK(p.count(0, 0, 128, 9, kGolfFlipPlate) > 20);
  CHECK(p.guard_ok());
  // Li draws level instead: the same leader, and TIED AT THE TOP
  const GolfBoard level = board({row(1, "Greyserman", 1, true, "-16", 15, 1), row(2, "Li", 1, true, "-16", 16, 1, true),
                                 row(3, "Smalley", 3, false, "-13", 13, 1)});
  GolfCardTurn tie = turn_of(level, &was, true, follow, 1);
  golf_card_draw(p.c, tie, 3000, 3000, true);
  CHECK(p.count(27, 0, 38, 9, kGolfGold) > 0);
  CHECK(p.count(20, 10, 78, 26, kGolfFlipPlate) > 500);  // no flip on the top plate
}

static void test_frames_narrow_and_third() {
  // A followed golfer far down the board flips into the third row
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
  golf_card_draw(p.c, t, 4000, 0, false);  // the flip starts: Smalley still there
  CHECK(p.count(10, 46, 44, 60, kGolfFlipPlate) > 200);
  CHECK(p.count(10, 46, 44, 60, kOrange) == 0);
  golf_card_draw(p.c, t, 5000, 1000, false);  // KOEPK's orange plate, 41st
  CHECK(p.count(10, 46, 44, 60, kOrange) > 200);
  CHECK(p.count(0, 46, 9, 60, kGolfFlipPlate) > 5);
  CHECK(p.count(46, 46, 64, 60, kGolfFlipTile) > 100);
  CHECK(p.count(46, 46, 64, 60, kGolfRed) > 5);
  CHECK(p.count(0, 0, 64, 9, kGolfFlipPlate) > 20);  // LEADERS fits
  CHECK(p.guard_ok());
  // A board of one: the rows that aren't there are bare board
  const GolfBoard one = board({row(1, "Greyserman", 1, false, "-16", 14, 1)});
  GolfCardTurn t1 = turn_of(one, nullptr, false);
  golf_card_draw(p.c, t1, 0, 0, false);
  CHECK(p.count(0, 28, 64, 64, kGolfFlipBoard) == 64 * 36);
  CHECK(p.guard_ok());
}

// The light a turn gives, in full-white pixel equivalents (r + g + b over
// 765, summed over the picture), averaged over the 8 s turn, and its
// brightest frame of the change
// above. Printed for the power check; the bound keeps a change that lights
// far more from going by unseen.
static double light(int w, bool wide, double &peak) {
  const uint32_t follow[] = {2};
  const GolfBoard was = board({row(1, "Greyserman", 1, false, "-16", 14, 1), row(2, "Li", 2, false, "-15", 15, 1, true),
                               row(3, "Smalley", 3, false, "-13", 12, 1)});
  const GolfBoard now = board({row(2, "Li", 1, true, "-16", 16, 1, true), row(1, "Greyserman", 1, true, "-16", 15, 1),
                               row(3, "Smalley", 3, false, "-13", 13, 1)});
  GolfCardTurn t = turn_of(now, &was, wide, follow, 1);
  Pic p(w, 64);
  double sum = 0;
  int frames = 0;
  peak = 0;
  for (uint32_t ms = 0; ms < 8000; ms += 50, frames++) {
    golf_card_draw(p.c, t, ms, ms, wide);
    double f = 0;
    for (int i = 0; i < w * 64; i++) {
      const uint32_t v = GolfCardCanvas::rgb888(p.px[i]);
      f += (((v >> 16) & 255) + ((v >> 8) & 255) + (v & 255)) / 765.0;
    }
    sum += f;
    peak = f > peak ? f : peak;
  }
  return sum / frames;
}

static void test_light() {
  double wide_peak = 0, narrow_peak = 0;
  const double wide = light(128, true, wide_peak), narrow = light(64, false, narrow_peak);
  printf("light over a turn, full-white pixel equivalents: 128x64 %.0f (brightest frame %.0f), 64x64 %.0f (%.0f)\n",
         wide, wide_peak, narrow, narrow_peak);
  CHECK(wide > 1500 && wide < 3600);
  CHECK(narrow > 700 && narrow < 1900);
}

int main() {
  test_hole();
  test_changed();
  test_frames_wide();
  test_frames_change();
  test_frames_narrow_and_third();
  test_light();
  printf("test_golf_card: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
