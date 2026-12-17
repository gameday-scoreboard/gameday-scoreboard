// Host tests for golf_card_look.h, the golf card's picture between games:
// each golfer's round as cells, whether the board moved since the last turn, and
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


// Round `rd` (1 to 4) from tee `start`: strokes[k] and pars[k] for the k-th
// hole played; a par of 0 leaves it unknown
static GolfRow play(GolfRow r, int rd, int start, std::vector<int> strokes, std::vector<int> pars) {
  r.scores.current_round = (uint8_t) rd;
  r.scores.start_hole = (uint8_t) start;
  for (size_t k = 0; k < strokes.size(); k++) {
    const int h = (start - 1 + (int) k) % espn::golf::kHoles;
    r.scores.strokes[rd - 1][h] = (uint8_t) strokes[k];
    const int bit = ((rd - 1) * espn::golf::kHoles + h) * 2;
    if (pars[k] >= 3)
      r.scores.hole_pars[bit >> 3] |= (uint8_t) ((pars[k] - 2) << (bit & 7));
  }
  r.thru = r.scores.thru = (uint8_t) strokes.size();
  return r;
}

static uint32_t cls_rgb(::golf::HoleClass c) { return golf_card_cell_rgb((uint8_t) c); }
static const uint32_t kBirdie = 0xC81414, kBogey = 0x1E46C8, kEagle = 0xFFBE00, kDouble = 0x5A148C;

static void test_cells() {
  GolfBoard b = board({});
  // Started on the 10th: birdie, par, bogey, eagle, double, then a hole with no par
  GolfRow r = play(row(1, "A", 1, false, "-1", 0, 0), 4, 10, {3, 4, 5, 3, 6, 4}, {4, 4, 4, 5, 4, 0});
  GolfCardRow o;
  golf_card_cells(b, r, o);
  CHECK(o.played == 6);
  CHECK(o.cell[0] == (uint8_t) ::golf::HoleClass::kBirdie);
  CHECK(o.cell[1] == (uint8_t) ::golf::HoleClass::kPar);
  CHECK(o.cell[2] == (uint8_t) ::golf::HoleClass::kBogey);
  CHECK(o.cell[3] == (uint8_t) ::golf::HoleClass::kEagle);
  CHECK(o.cell[4] == (uint8_t) ::golf::HoleClass::kDouble);
  CHECK(o.cell[5] == (uint8_t) ::golf::HoleClass::kNoPar);
  CHECK(o.on_course);
  CHECK(cls_rgb(::golf::HoleClass::kNoPar) == kGolfCardPar);
  CHECK(cls_rgb(::golf::HoleClass::kBirdie) == kBirdie);
  // Round the turn: 9 holes from the 10th, then the 1st
  GolfRow t = play(row(1, "A", 1, false, "-1", 0, 0), 4, 10, {4, 4, 4, 4, 4, 4, 4, 4, 4, 3}, {4, 4, 4, 4, 4, 4, 4, 4, 4, 4});
  GolfCardRow ot;
  golf_card_cells(b, t, ot);
  CHECK(ot.played == 10 && ot.cell[9] == (uint8_t) ::golf::HoleClass::kBirdie);
  // A tour that lists no holes: only how many are played
  GolfCardRow ol;
  golf_card_cells(b, row(1, "A", 1, false, "-1", 5, 0), ol);
  CHECK(ol.played == 5 && ol.cell[0] == 0 && ol.on_course);
  // Yesterday's round isn't today's: nothing played yet
  GolfRow y = play(row(1, "A", 1, false, "-1", 0, 0), 3, 1, {4, 4, 4}, {4, 4, 4});
  y.thru = 0;
  GolfCardRow oy;
  golf_card_cells(b, y, oy);
  CHECK(oy.played == 0);
  // A final has nobody on the course
  b.state = GolfState::POST;
  GolfCardRow of;
  golf_card_cells(b, r, of);
  CHECK(!of.on_course);
}

static GolfRow greyserman(int thru) {
  // Birdie on the 1st, then pars, a bogey on the 15th when he has played it
  std::vector<int> s, p;
  for (int k = 0; k < thru; k++) {
    s.push_back(k == 0 ? 3 : k == 14 ? 5 : 4);
    p.push_back(4);
  }
  return play(row(1, "Greyserman", 1, false, thru >= 15 ? "-15" : "-16", 0, 0), 4, 1, s, p);
}

static void test_frames_wide() {
  const GolfBoard now = board({greyserman(14), row(2, "Li", 2, false, "-15", 15, 1),
                               row(3, "Smalley", 3, false, "-13", 12, 1)});
  GolfCardTurn t = turn_of(now, nullptr, true);
  CHECK(!t.changed);
  CHECK(strcmp(t.now[0].text.name, "GREYSER") == 0);
  Pic p(128, 64);
  golf_card_draw(p.c, t, 1000, 1000, true);
  CHECK(p.guard_ok());
  CHECK(p.count(28, 1, 84, 17, kGolfWhite) > 80);    // GREYSER in 8x16
  CHECK(p.count(0, 1, 22, 17, kGolfGold) > 5);       // 1, gold
  CHECK(p.count(100, 1, 128, 17, kGolfRed) > 30);    // -16
  CHECK(p.count(28, 18, 32, 20, kBirdie) == 8);      // birdie on the 1st
  CHECK(p.count(33, 18, 37, 20, kGolfCardPar) == 8); // par on the 2nd
  CHECK(p.count(28, 20, 32, 21, kBirdie) == 0);      // cells are 2 px tall
  const int on = golf_card_cell_x(14, true);         // on the 15th: blinking, lit at 2.5 s
  CHECK(on == 101);
  CHECK(p.count(on, 18, on + 4, 20, kGolfWhite) == 8);
  CHECK(p.count(golf_card_cell_x(15, true), 18, golf_card_cell_x(15, true) + 4, 20, kGolfCardUnplayed) == 8);
  golf_card_draw(p.c, t, 1250, 1250, true);  // and dark at 2.75 s
  CHECK(p.count(on, 18, on + 4, 20, kGolfCardUnplayed) == 8);
  // Li's row is from a read with no holes: 15 grey cells, the 16th blinking
  CHECK(p.count(28, 39, 120, 41, kGolfCardPar) == 15 * 8);
  CHECK(p.count(28, 22, 84, 38, kGolfWhite) > 20);
  CHECK(p.count(100, 43, 128, 59, kGolfRed) > 30);  // -13 on the third
  // The stripes wipe in over the first half second
  golf_card_draw(p.c, t, 250, 250, true);
  CHECK(p.count(28, 18, 32, 20, kBirdie) == 8);
  CHECK(p.count(golf_card_cell_x(9, true), 18, golf_card_cell_x(9, true) + 4, 20, 0x000000) == 8);
  CHECK(p.guard_ok());
}

static void test_frames_change() {
  // At the last turn Greyserman led at -16 and Li, followed (orange), was
  // second at -15. Since then Greyserman bogeyed the 15th (-15) and Li
  // birdied the 16th to -16 and leads alone.
  const uint32_t follow[] = {2};
  std::vector<int> ls, lp;
  for (int k = 0; k < 16; k++) {
    ls.push_back(k == 15 ? 3 : 4);
    lp.push_back(4);
  }
  GolfRow li_now = play(row(2, "Li", 1, false, "-16", 0, 0, true), 4, 1, ls, lp);
  ls.pop_back();
  lp.pop_back();
  GolfRow li_was = play(row(2, "Li", 2, false, "-15", 0, 0, true), 4, 1, ls, lp);
  GolfRow g_now = greyserman(15);
  g_now.place = g_now.pos = 2;
  const GolfBoard was = board({greyserman(14), li_was, row(3, "Smalley", 3, false, "-13", 12, 1)});
  const GolfBoard now = board({li_now, g_now, row(3, "Smalley", 3, false, "-13", 13, 1)});
  GolfCardTurn t = turn_of(now, &was, true, follow, 1);
  CHECK(t.changed);
  CHECK(t.now[0].text.name_rgb == kGolferColours[0]);
  Pic p(128, 64);
  // 0.3 s: the last turn's board, Greyserman first
  golf_card_draw(p.c, t, 300, 300, true);
  CHECK(p.count(28, 1, 84, 17, kGolfWhite) > 80);
  CHECK(p.count(28, 22, 84, 38, kGolferColours[0]) > 10);
  // 0.75 s: Li's 16th flashes in white and taller, still in second
  const int x16 = golf_card_cell_x(15, true);
  golf_card_draw(p.c, t, 750, 750, true);
  CHECK(p.count(x16, 38, x16 + 4, 42, kGolfCardFresh) == 16);
  // and Greyserman's 15th, a bogey, in his row
  const int x15 = golf_card_cell_x(14, true);
  golf_card_draw(p.c, t, 1000, 1000, true);
  CHECK(p.count(x15, 18, x15 + 4, 20, kBogey) == 8);
  CHECK(p.count(x16, 39, x16 + 4, 41, kBirdie) == 8);
  CHECK(p.count(0, 22, 22, 38, kGolfGold) == 0);  // Li keeps the old place until the rows move
  // 1.3 s: Li on his way up over Greyserman
  golf_card_draw(p.c, t, 1300, 1300, true);
  CHECK(p.count(0, 1, 128, 21, kGolferColours[0]) > 0);
  CHECK(p.count(28, 12, 84, 28, kGolferColours[0]) > 30);
  // 3.0 s: Li leads, Greyserman second
  golf_card_draw(p.c, t, 3000, 3000, true);
  CHECK(p.count(28, 1, 84, 17, kGolferColours[0]) > 30);
  CHECK(p.count(28, 1, 84, 17, kGolfWhite) == 0);
  CHECK(p.count(28, 22, 84, 38, kGolfWhite) > 30);
  const int gold_settled = p.count(0, 1, 22, 17, kGolfGold);
  CHECK(gold_settled > 5);
  // 1.6 s: the glint lights Li's gold place
  golf_card_draw(p.c, t, 1600, 1600, true);
  CHECK(p.count(0, 1, 22, 17, kGolfGold) < gold_settled);
  CHECK(p.guard_ok());
  (void) kEagle;
  (void) kDouble;
}

static void test_frames_narrow_and_third() {
  // A followed golfer far down the board rolls up into the third row
  const uint32_t follow[] = {9};
  const GolfBoard now = board({greyserman(14), row(2, "Li", 2, false, "-15", 15, 1),
                               row(3, "Smalley", 3, false, "-13", 12, 1), row(9, "Koepka", 41, true, "-4", 11, 10, true)});
  GolfCardTurn t = turn_of(now, nullptr, false, follow, 1);
  CHECK(strcmp(t.now[0].text.name, "GREYS") == 0);
  Pic p(64, 64);
  golf_card_draw(p.c, t, 1000, 1000, false);
  CHECK(p.count(10, 15, 12, 17, kBirdie) == 4);              // birdie on the 1st, 2 px wide
  CHECK(p.count(golf_card_cell_x(17, false), 15, 64, 17, kGolfCardUnplayed) == 4);  // the 18th, last on the row
  CHECK(golf_card_cell_x(17, false) + 2 == 64);
  CHECK(p.count(40, 1, 64, 13, kGolfRed) > 20);             // -16 in 6x12
  CHECK(p.count(10, 57, 64, 59, kGolfCardPar) == 12 * 4);   // Smalley's 12 holes, no holes in the read
  uint8_t nx = 0;
  GolfCardRow step1[3];
  golf_card_rows(now, 1, false, follow, 1, step1, nx);
  t.third_was = t.third;
  t.third = step1[2];
  CHECK(t.third.id == 9u);
  golf_card_draw(p.c, t, 4000, 0, false);  // the roll starts: Smalley still there
  CHECK(p.count(0, 42, 64, 64, kGolferColours[0]) == 0);
  golf_card_draw(p.c, t, 5000, 1000, false);  // KOEPK in orange, 41st (no T on a single panel)
  CHECK(p.count(11, 43, 64, 56, kGolferColours[0]) > 30);
  CHECK(p.count(0, 45, 10, 53, kGolfDim) > 5);
  CHECK(p.guard_ok());
  // A board of one: the rows that aren't there stay dark
  const GolfBoard one = board({greyserman(14)});
  GolfCardTurn t1 = turn_of(one, nullptr, false);
  golf_card_draw(p.c, t1, 1000, 1000, false);
  CHECK(p.count(0, 21, 64, 64, 0x000000) == 64 * 43);
  CHECK(p.guard_ok());
}

int main() {
  test_cells();
  test_changed();
  test_frames_wide();
  test_frames_change();
  test_frames_narrow_and_third();
  printf("test_golf_card: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
