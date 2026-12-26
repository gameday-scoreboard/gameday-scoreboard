// Host tests for the Clock page's looks (components/gameday/clock_looks.h) at
// each screen size: nothing is drawn outside the picture, a look coming up
// covers every pixel another page left, a digit that has changed leaves
// nothing of the old one behind, and the hands, bulbs and bars are where the
// time puts them. Places and colors are worked out by hand from the dial's
// size and the clock. Build with `make` in tests/.
#include "clock_looks.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace espn;

static int failed = 0, checked = 0;
#define CHECK(cond, ...) \
  do { \
    checked++; \
    if (!(cond)) { \
      failed++; \
      printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      printf(__VA_ARGS__); \
      printf("\n"); \
    } \
  } while (0)

static const int kSizes[5][2] = {{64, 64}, {128, 64}, {128, 128}, {192, 64}, {256, 64}};
static const char *const kNames[kClkLooks] = {"digital", "nixie", "wall", "night", "flip", "bulbs", "sky"};

// A picture with a margin of marked pixels all round, so a write outside it
// shows, and rows longer than the picture, as LVGL's buffers can have.
constexpr int kMargin = 8;
constexpr uint16_t kMark = 0xBEEF;
struct Screen {
  std::vector<uint16_t> mem;
  ClkFrame f;
  ClkKeep k;
  Screen(int w, int h, uint16_t fill) : mem((size_t) (w + 2 * kMargin) * (size_t) (h + 2 * kMargin), kMark) {
    this->f.w = w;
    this->f.h = h;
    this->f.stride = w + 2 * kMargin;
    this->f.px = this->mem.data() + kMargin * this->f.stride + kMargin;
    this->fill(fill);
  }
  ~Screen() {
    psram_free(this->k.digits.d);
    psram_free(this->k.small.d);
    psram_free(this->k.back);
  }
  Screen(const Screen &) = delete;
  Screen &operator=(const Screen &) = delete;
  void fill(uint16_t v) {
    for (int y = 0; y < this->f.h; y++)
      for (int x = 0; x < this->f.w; x++)
        this->f.px[y * this->f.stride + x] = v;
  }
  uint16_t at(int x, int y) const { return this->f.px[y * this->f.stride + x]; }
  bool margin_kept() const {
    for (int y = -kMargin; y < this->f.h + kMargin; y++)
      for (int x = -kMargin; x < this->f.w + kMargin; x++)
        if ((x < 0 || y < 0 || x >= this->f.w || y >= this->f.h) && this->f.px[y * this->f.stride + x] != kMark)
          return false;
    return true;
  }
  // How many pixels differ, and the first
  int differs(const Screen &o, int &fx, int &fy) const {
    int n = 0;
    for (int y = 0; y < this->f.h; y++)
      for (int x = 0; x < this->f.w; x++)
        if (this->at(x, y) != o.at(x, y) && n++ == 0) {
          fx = x;
          fy = y;
        }
    return n;
  }
};
static int red(uint16_t c) { return (c >> 11) * 255 / 31; }
static int green(uint16_t c) { return (c >> 5 & 63) * 255 / 63; }
static int blue(uint16_t c) { return (c & 31) * 255 / 31; }

// Seconds into Wednesday, Dec 23, 2026, and how far into that second. The
// panel had been up 100 s at midnight.
static ClkNow when(int second, int into = 0) {
  ClkNow t;
  const int day = second / 86400;
  second %= 86400;
  t.hour = second / 3600;
  t.minute = second / 60 % 60;
  t.second = second % 60;
  t.sec_ms = 100000 + (uint32_t) (day * 86400 + second) * 1000;
  t.ms = t.sec_ms + (uint32_t) into;
  t.wday = (3 + day) % 7;
  t.month = 12;
  t.mday = 23 + day;
  return t;
}
static int hms(int h, int m, int s) { return h * 3600 + m * 60 + s; }

// Draws as the page does: when a look asked for its next frame, or when the
// second turned, on a 50 ms tick.
static void run(Screen &s, uint8_t look, int from, int ms) {
  uint32_t due = 0;
  int second = -1;
  for (int i = 0; i <= ms; i += 50) {
    ClkNow t = when(from + i / 1000, i % 1000);
    if (t.second == second && (int32_t) (t.ms - due) < 0)
      continue;
    second = t.second;
    due = t.ms + clk_draw(s.f, s.k, look, t);
  }
}

// ---- Every look, every size ------------------------------------------------

static void test_bounds() {
  // The widest words and the narrowest: September's and May's days, one and
  // two digits, at each hour
  for (const auto &z : kSizes)
    for (uint8_t look = 0; look < kClkLooks; look++) {
      Screen a(z[0], z[1], 0x0000), b(z[0], z[1], 0xFFFF);
      for (int i = 0; i < 48; i++) {
        ClkNow t = when(i * 1800 + i, i * 37 % 1000);
        t.wday = i % 7;
        t.month = i % 12 + 1;
        t.mday = i % 31 + 1;
        a.fill(0x0000);
        b.fill(0xFFFF);
        a.k.fresh = b.k.fresh = true;
        const uint32_t next = clk_draw(a.f, a.k, look, t);
        clk_draw(b.f, b.k, look, t);
        CHECK(next >= 1 && next <= 1000, "%s %dx%d asks for a frame in %u ms", kNames[look], z[0], z[1], (unsigned) next);
        int x = 0, y = 0;
        const int n = a.differs(b, x, y);
        CHECK(n == 0, "%s %dx%d at %02d:%02d leaves %d pixels of the page before, first %d,%d", kNames[look], z[0], z[1],
              t.hour, t.minute, n, x, y);
      }
      CHECK(a.margin_kept() && b.margin_kept(), "%s %dx%d draws outside the picture", kNames[look], z[0], z[1]);
    }
}

// Through a change, then drawn afresh a few seconds later: the same picture
static void test_nothing_left() {
  static const struct {
    int from;
    const char *what;
  } kTurns[] = {{hms(9, 59, 56), "9:59 to 10:00"},
                {hms(12, 59, 56), "12:59 to 1:00"},
                {hms(11, 59, 56), "AM to PM"},
                {hms(23, 59, 56), "one day to the next"},
                {hms(15, 7, 56), "3:07 to 3:08"}};
  for (const auto &z : kSizes)
    for (uint8_t look = 0; look < kClkLooks; look++)
      for (const auto &turn : kTurns) {
        Screen s(z[0], z[1], 0x1234), fresh(z[0], z[1], 0x4321);
        run(s, look, turn.from, 7900);
        const ClkNow t = when(turn.from + 7, 900);
        clk_draw(s.f, s.k, look, t);
        clk_draw(fresh.f, fresh.k, look, t);
        int x = 0, y = 0;
        const int n = s.differs(fresh, x, y);
        CHECK(n == 0, "%s %dx%d, %s: %d pixels are not a fresh drawing's, first %d,%d", kNames[look], z[0], z[1],
              turn.what, n, x, y);
        CHECK(s.margin_kept(), "%s %dx%d, %s: drew outside the picture", kNames[look], z[0], z[1], turn.what);
      }
}

// The page's own timing (firmware/pages/clock_big.yaml): a second begins when
// the page sees it. No frame lands for gap ms from gap_from on, as when the
// panel is busy with something else.
static void run_paused(Screen &s, uint8_t look, int from, int ms, int gap_from, int gap) {
  uint32_t due = 0, sec_ms = 0;
  int second = -1;
  // Ticks 50 to 63 ms apart, as they come on a panel
  for (int i = 0, n = 0; i <= ms; i += 50 + n++ * 7 % 14) {
    if (i >= gap_from && i < gap_from + gap)
      continue;
    ClkNow t = when(from + i / 1000, i % 1000);
    if (t.second != second)
      sec_ms = t.ms;
    else if ((int32_t) (t.ms - due) < 0)
      continue;
    second = t.second;
    t.sec_ms = sec_ms;
    due = t.ms + clk_draw(s.f, s.k, look, t);
  }
}

// A pause anywhere in a change: once the panel draws again the change ends,
// and nothing of it is left on the screen
static void test_paused_change() {
  static const struct {
    int from;
    const char *what;
  } kTurns[] = {{hms(14, 59, 59), "2:59 to 3:00"},   {hms(15, 9, 59), "3:09 to 3:10"},
                {hms(9, 59, 59), "9:59 to 10:00"},   {hms(12, 59, 59), "12:59 to 1:00"},
                {hms(11, 59, 59), "11:59 to noon"},  {hms(23, 59, 59), "11:59 to midnight"}};
  for (const auto &z : kSizes)
    for (uint8_t look = 0; look < kClkLooks; look++)
      for (const auto &turn : kTurns)
        for (const int gap : {200, 2500}) {
          int stuck = 0, first = -1, most = 0;
          for (int at = 0; at <= 2200; at += 100) {
            Screen s(z[0], z[1], 0x1234), fresh(z[0], z[1], 0x4321);
            run_paused(s, look, turn.from, 1000 + at + gap + 3400, 900 + at, gap);
            const ClkNow t = when(turn.from + 9, 900);
            clk_draw(s.f, s.k, look, t);
            clk_draw(fresh.f, fresh.k, look, t);
            int x = 0, y = 0;
            const int n = s.differs(fresh, x, y);
            if (n > 0 && stuck++ == 0)
              first = at - 100;
            most = n > most ? n : most;
          }
          CHECK(stuck == 0, "%s %dx%d, %s: a %d ms pause at %d places leaves up to %d pixels stuck, first %d ms in",
                kNames[look], z[0], z[1], turn.what, gap, stuck, most, first);
        }
}

// The panel's clock put right with a look up: once a change of digits has had
// its time, nothing of the wrong time or date is left
static void test_clock_corrected() {
  const ClkNow was = when(hms(14, 59, 30), 900);
  for (const auto &z : kSizes)
    for (uint8_t look = 0; look < kClkLooks; look++)
      for (int what = 0; what < 6; what++) {
        static const char *const kWhat[] = {"a month on",       "a year on",      "a second back",
                                            "three hours back", "nine hours on", "an hour and a minute on"};
        ClkNow t = when(hms(14, 59, 31), 0);
        if (what == 0) {
          t.month = 1;  // Saturday, Jan 23, 2027
          t.wday = 6;
        } else if (what == 1) {
          t.wday = 4;  // Thursday, Dec 23, 2027
        } else {
          static const int kTo[] = {hms(14, 59, 29), hms(11, 59, 31), hms(23, 59, 31), hms(16, 0, 31)};
          const ClkNow to = when(kTo[what - 2]);
          t.hour = to.hour;
          t.minute = to.minute;
          t.second = to.second;
        }
        Screen s(z[0], z[1], 0x1234), fresh(z[0], z[1], 0x4321);
        clk_draw(s.f, s.k, look, was);
        for (int i = 0; i <= 3900; i += 50) {
          t.ms += 50;
          if (i % 1000 == 950) {
            t.second++;
            t.sec_ms = t.ms;
          }
          clk_draw(s.f, s.k, look, t);
        }
        clk_draw(fresh.f, fresh.k, look, t);
        int x = 0, y = 0;
        const int n = s.differs(fresh, x, y);
        CHECK(n == 0, "%s %dx%d, the clock put %s: %d pixels off, first %d,%d", kNames[look], z[0], z[1], kWhat[what], n, x,
              y);
      }
}

// Picking one after another on the same page: each is the look it would be
// had it come up first
static void test_switching() {
  for (const auto &z : kSizes) {
    Screen s(z[0], z[1], 0);
    for (int i = 0; i < 40; i++) {
      const uint8_t look = (uint8_t) (i * 3 % kClkLooks);
      const ClkNow t = when(hms(10, 8, i), 700);
      clk_draw(s.f, s.k, look, t);
      Screen fresh(z[0], z[1], 0xFFFF);
      clk_draw(fresh.f, fresh.k, look, t);
      int x = 0, y = 0;
      const int n = s.differs(fresh, x, y);
      CHECK(n == 0, "%s %dx%d after another look: %d pixels off, first %d,%d", kNames[look], z[0], z[1], n, x, y);
    }
  }
}

// ---- The time each one shows -----------------------------------------------

static bool is_red(uint16_t c) { return red(c) > 120 && green(c) < 90 && blue(c) < 90; }
static bool is_ink(uint16_t c) { return red(c) < 90 && green(c) < 90 && blue(c) < 90; }

// The 128x64 dial's middle is 31.5,31.5 and its rim is 31.5 out. The second
// hand reaches 84% of the way, the minute hand 78%, the hour hand 50%.
static void test_wall_hands() {
  Screen s(128, 64, 0);
  // 6:00:15: the hour hand straight down, the minute hand straight up, the
  // second hand at three
  clk_draw(s.f, s.k, (uint8_t) ClkLook::WALL, when(hms(6, 0, 15), 900));
  CHECK(is_red(s.at(50, 31)), "the second hand is not at three: %04x", s.at(50, 31));
  CHECK(!is_red(s.at(13, 31)), "the second hand's tail reaches nine");
  CHECK(is_ink(s.at(31, 12)) || is_ink(s.at(32, 12)), "the minute hand is not at twelve");
  CHECK(is_ink(s.at(31, 44)), "the hour hand is not at six");
  // 9:30:45: the second hand at nine, the minute hand down, the hour hand
  // half way from nine to ten
  clk_draw(s.f, s.k, (uint8_t) ClkLook::WALL, when(hms(9, 30, 45), 900));
  CHECK(is_red(s.at(13, 31)), "the second hand is not at nine: %04x", s.at(13, 31));
  CHECK(!is_red(s.at(50, 31)), "the second hand is still at three");
  // Half past nine is 285 degrees round: 12 px out is 11.6 left and 3.1 up
  CHECK(is_ink(s.at(20, 28)), "the hour hand is not between nine and ten: %04x", s.at(20, 28));
  // 30.75 minutes is 184.5 degrees: 20 px out is 1.6 left and 19.9 down
  CHECK(is_ink(s.at(30, 51)), "the minute hand is not just past six: %04x", s.at(30, 51));
}

// The second hand leaves its old mark as the second turns and rests on the
// new one within the tick
static void test_second_hand_steps() {
  ClkNow t = when(hms(8, 20, 30), 0);
  CHECK(fabsf(clk_second_turn(t) * 60 - 29) < 0.01f, "at the turn the hand is on %f, not 29", (double) (clk_second_turn(t) * 60));
  t.ms += 200;
  CHECK(fabsf(clk_second_turn(t) * 60 - 30) < 0.01f, "200 ms on the hand is on %f, not 30", (double) (clk_second_turn(t) * 60));
  t.ms += 700;
  CHECK(fabsf(clk_second_turn(t) * 60 - 30) < 0.01f, "the hand moved between seconds");
}

// The night dial is for a dark room: little light in all, and none of it
// brighter than its marks
static float light(const Screen &s) {
  float sum = 0;
  for (int y = 0; y < s.f.h; y++)
    for (int x = 0; x < s.f.w; x++)
      sum += (float) (red(s.at(x, y)) + green(s.at(x, y)) + blue(s.at(x, y)));
  return sum / (float) (s.f.w * s.f.h) / 765.0f;
}
static void test_light() {
  for (const auto &z : kSizes) {
    float at[kClkLooks] = {};
    for (uint8_t look = 0; look < kClkLooks; look++) {
      Screen s(z[0], z[1], 0);
      clk_draw(s.f, s.k, look, when(hms(12, 38, 28), 900));
      at[look] = light(s);
      // A celebration's flash is near full white; a clock is up all day
      CHECK(at[look] < 0.65f, "%s %dx%d is %.0f%% of full white", kNames[look], z[0], z[1], (double) (at[look] * 100));
    }
    printf("light %dx%d, %% of full white:", z[0], z[1]);
    for (uint8_t look = 0; look < kClkLooks; look++)
      printf(" %s %.0f", kNames[look], (double) (at[look] * 100));
    printf("\n");
    CHECK(at[(int) ClkLook::NIGHT] < 0.15f, "the night dial is %.0f%% of full white", (double) (at[(int) ClkLook::NIGHT] * 100));
  }
}

// Digital at 128x64: digits 25 wide and 44 tall from row 2, bars 6 thick, 4 px
// between digits and 14 for the colon. 3:28 is 25 + 14 + 25 + 4 + 25 = 93 wide,
// so it starts at 17 and its digits at 17, 56 and 85.
static bool lit(const Screen &s, int x, int y) { return s.at(x, y) == 0xFFFF; }
static void test_digital() {
  Screen s(128, 64, 0);
  clk_draw(s.f, s.k, (uint8_t) ClkLook::DIGITAL, when(hms(15, 28, 0), 900));
  // Each digit's upper left, upper right, lower left and lower right bars
  static const struct {
    int x;
    bool ul, ur, ll, lr;
  } kDigits[] = {{17, false, true, false, true}, {56, false, true, true, false}, {85, true, true, true, true}};
  for (const auto &d : kDigits) {
    CHECK(lit(s, d.x + 2, 14) == d.ul && lit(s, d.x + 22, 14) == d.ur, "the digit at %d is wrong in its top half", d.x);
    CHECK(lit(s, d.x + 2, 34) == d.ll && lit(s, d.x + 22, 34) == d.lr, "the digit at %d is wrong in its bottom half", d.x);
    CHECK(lit(s, d.x + 12, 4) && lit(s, d.x + 12, 23) && lit(s, d.x + 12, 43), "the digit at %d is missing a bar across", d.x);
  }
  CHECK(!lit(s, 16, 4) && !lit(s, 110, 4) && lit(s, 109, 4), "3:28 is not from 17 to 109");
  CHECK(lit(s, 48, 15) && lit(s, 48, 32) && !lit(s, 48, 23), "the colon is not two squares");
  // Nothing on it moves inside a minute
  Screen later(128, 64, 0);
  clk_draw(later.f, later.k, (uint8_t) ClkLook::DIGITAL, when(hms(15, 28, 59), 300));
  int x = 0, y = 0;
  CHECK(s.differs(later, x, y) == 0, "the picture changes inside the minute, first %d,%d", x, y);
}

// Show date off, on every size: 12:58 has only digits and its colon, all white,
// in the rows and columns worked out by hand from the sizes on paper. Flipping
// the switch in the middle of a minute draws the other picture whole.
static void test_digital_alone() {
  static const int kBox[5][4] = {{3, 6, 60, 57}, {1, 2, 126, 61}, {1, 12, 126, 115}, {2, 2, 188, 61}, {7, 2, 248, 61}};
  for (int i = 0; i < 5; i++) {
    const int w = kSizes[i][0], h = kSizes[i][1];
    ClkNow t = when(hms(12, 58, 0), 900);
    Screen with(w, h, 0);
    clk_draw(with.f, with.k, (uint8_t) ClkLook::DIGITAL, t);
    t.date = false;
    Screen s(w, h, 0);
    clk_draw(s.f, s.k, (uint8_t) ClkLook::DIGITAL, t);
    int box[4] = {w, h, -1, -1}, other = 0;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        other += s.at(x, y) != 0 && !lit(s, x, y);
        if (lit(s, x, y)) {
          box[0] = x < box[0] ? x : box[0];
          box[1] = y < box[1] ? y : box[1];
          box[2] = x > box[2] ? x : box[2];
          box[3] = y > box[3] ? y : box[3];
        }
      }
    CHECK(other == 0, "%dx%d: %d pixels of a small line are left", w, h, other);
    for (int e = 0; e < 4; e++)
      CHECK(box[e] == kBox[i][e], "%dx%d: 12:58's edge %d is at %d, not %d", w, h, e, box[e], kBox[i][e]);
    CHECK(light(s) < 0.65f, "%dx%d: the digits alone are %.0f%% of full white", w, h, (double) (light(s) * 100));
    printf("digital alone %dx%d: %.0f%% of full white\n", w, h, (double) (light(s) * 100));
    int x = 0, y = 0;
    t.ms += 50;
    clk_draw(with.f, with.k, (uint8_t) ClkLook::DIGITAL, t);
    CHECK(with.differs(s, x, y) == 0, "%dx%d: switched off mid-minute, %d,%d is left over", w, h, x, y);
    t.date = true;
    clk_draw(s.f, s.k, (uint8_t) ClkLook::DIGITAL, t);
    Screen again(w, h, 0);
    clk_draw(again.f, again.k, (uint8_t) ClkLook::DIGITAL, t);
    CHECK(s.differs(again, x, y) == 0, "%dx%d: switched back on mid-minute, %d,%d is left over", w, h, x, y);
  }
}

// Every minute of half a day on every size, with the date and without: the
// time is in the middle, clear of the small line under it, and no two minutes
// look alike
static void test_digital_middle(bool date) {
  for (const auto &z : kSizes) {
    Screen s(z[0], z[1], 0), before(z[0], z[1], 0);
    for (int m = 0; m < 720; m++) {
      ClkNow t = when(m * 60);
      t.date = date;
      clk_draw(s.f, s.k, (uint8_t) ClkLook::DIGITAL, t);
      int left = z[0], right = -1, bottom = -1, small = z[1];
      for (int y = 0; y < z[1]; y++)
        for (int x = 0; x < z[0]; x++) {
          if (lit(s, x, y)) {
            left = x < left ? x : left;
            right = x > right ? x : right;
            bottom = y;
          } else if (s.at(x, y) != 0 && y < small) {
            small = y;
          }
        }
      const int off = left - (z[0] - 1 - right);
      CHECK(off >= -1 && off <= 1 && left >= 1, "%dx%d at %d:%02d: %d px free at the left, %d at the right", z[0], z[1],
            m / 60, m % 60, left, z[0] - 1 - right);
      CHECK(date ? small > bottom + 1 && small < z[1] : small == z[1], "%dx%d at %d:%02d: the small line starts on row %d, the digits end on %d", z[0],
            z[1], m / 60, m % 60, small, bottom);
      int x = 0, y = 0;
      CHECK(m == 0 || s.differs(before, x, y) > 0, "%dx%d: %d:%02d looks like the minute before", z[0], z[1], m / 60, m % 60);
      before.mem = s.mem;
    }
  }
}

// Old scoreboard at 128x64: bulbs 4 px apart, digits 7 bulbs apart, the first
// at 3,5. A 1 has bulbs at columns 2 and 3 of its third row down and none at
// column 5; a 7 has its whole top row.
static bool bulb_lit(const Screen &s, int digit, int col, int row) {
  const int x = 3 + (digit * 7 + (digit >= 2 ? 3 : 0) + col) * 4 + 1, y = 5 + row * 4 + 1;
  return red(s.at(x, y)) > 200;
}
// Old scoreboard at 128x128: the seconds go round the edge from the top left,
// fifteen bulbs a side and 8 px apart, so the first of each side is a corner.
static bool edge_lit(const Screen &s, int x, int y) { return red(s.at(x, y)) > 200; }
static void test_bulbs_edge() {
  Screen first(128, 128, 0), half(128, 128, 0), last(128, 128, 0);
  clk_draw(first.f, first.k, (uint8_t) ClkLook::BULBS, when(hms(12, 17, 0), 900));
  clk_draw(half.f, half.k, (uint8_t) ClkLook::BULBS, when(hms(12, 17, 30), 900));
  clk_draw(last.f, last.k, (uint8_t) ClkLook::BULBS, when(hms(12, 17, 59), 900));
  CHECK(edge_lit(first, 3, 3) && !edge_lit(first, 11, 3), "second 0 is not the top left bulb alone");
  CHECK(edge_lit(half, 123, 3) && edge_lit(half, 123, 123) && !edge_lit(half, 115, 123), "second 30 is not at the bottom right");
  CHECK(edge_lit(last, 3, 123) && edge_lit(last, 3, 11), "second 59 has bulbs out");
}

static void test_bulbs() {
  Screen s(128, 64, 0);
  clk_draw(s.f, s.k, (uint8_t) ClkLook::BULBS, when(hms(23, 17, 0), 900));  // 11:17 PM
  CHECK(bulb_lit(s, 0, 2, 3) && bulb_lit(s, 0, 3, 3) && !bulb_lit(s, 0, 5, 3), "the first digit is not a 1");
  CHECK(bulb_lit(s, 1, 2, 3) && !bulb_lit(s, 1, 0, 3), "the second digit is not a 1");
  bool top = true;
  for (int c = 0; c < 6; c++)
    top = top && bulb_lit(s, 3, c, 0);
  CHECK(top && !bulb_lit(s, 3, 0, 5), "the last digit is not a 7");
  // Before ten the first digit is dark
  clk_draw(s.f, s.k, (uint8_t) ClkLook::BULBS, when(hms(5, 17, 0), 900));
  Screen one(128, 64, 0);
  clk_draw(one.f, one.k, (uint8_t) ClkLook::BULBS, when(hms(5, 17, 0), 900));
  bool dark = true;
  for (int r = 0; r < 10; r++)
    for (int c = 0; c < 6; c++)
      dark = dark && !bulb_lit(one, 0, c, r);
  CHECK(dark, "5:17 has a digit in the tens");
  // A bulb that is off is the bare board: the tens' box is all one color
  int marks = 0;
  for (int y = 5; y < 44; y++)
    for (int x = 3; x < 26; x++)
      marks += one.at(x, y) != one.at(0, 0);
  CHECK(marks == 0, "%d pixels of unlit bulbs show on the board", marks);
}

// The forecast's sun as the looks get it. Fairbanks on June 21: up at 2:57 AM
// (177) and down at 12:47 AM the next day, which the forecast has as no sunset
static void test_sun() {
  static const struct {
    int rise, set, want_rise, want_set;
  } kSuns[] = {{445, 1045, 445, 1045}, {177, -1, 177, 1440}, {1439, -1, 1439, 1440}, {-1, -1, 390, 1110}, {-1, 47, 390, 1110}, {0, 0, 390, 1110}};
  for (const auto &z : kSuns) {
    ClkNow t;
    t.sun(z.rise, z.set);
    CHECK(t.sunrise == z.want_rise && t.sunset == z.want_set, "sunrise %d and sunset %d came out as %d and %d", z.rise,
          z.set, t.sunrise, t.sunset);
  }
  // 9 PM there is still day: the corner is as bright as at 5 PM, where a 6:30
  // sunset has it dark
  Screen day(128, 64, 0), dusk(128, 64, 0);
  ClkNow t = when(hms(21, 0, 0));
  t.sun(177, -1);
  clk_draw(day.f, day.k, (uint8_t) ClkLook::SKY, t);
  t.sun(-1, -1);
  clk_draw(dusk.f, dusk.k, (uint8_t) ClkLook::SKY, t);
  CHECK(blue(day.at(0, 0)) > 2 * blue(dusk.at(0, 0)), "9 PM under the midnight sun: blue %d, with a 6:30 sunset %d",
        blue(day.at(0, 0)), blue(dusk.at(0, 0)));
}

// Ballpark sky: bright at noon, dark at midnight, warm at sunset. The corner
// above the digits is sky on every size.
static void test_sky() {
  for (const auto &z : kSizes) {
    Screen s(z[0], z[1], 0);
    clk_draw(s.f, s.k, (uint8_t) ClkLook::SKY, when(hms(12, 38, 0)));
    const uint16_t noon = s.at(z[0] / 2 + 1, 0);
    clk_draw(s.f, s.k, (uint8_t) ClkLook::SKY, when(hms(23, 38, 0)));
    const uint16_t night = s.at(z[0] / 2 + 1, 0);
    CHECK(blue(noon) > 100, "%dx%d: noon's sky is %04x", z[0], z[1], noon);
    CHECK(blue(night) < 40, "%dx%d: midnight's sky is %04x", z[0], z[1], night);
  }
  // The day's own sunrise and sunset move it: 7:30 PM is night in December
  // (sunset 5:25 PM) and day in June (8:37 PM)
  Screen s(128, 64, 0);
  ClkNow t = when(hms(19, 30, 0));
  t.sunrise = 445;
  t.sunset = 1045;
  clk_draw(s.f, s.k, (uint8_t) ClkLook::SKY, t);
  const int december = blue(s.at(64, 0));
  s.k.fresh = true;
  t.sunrise = 380;
  t.sunset = 1237;
  clk_draw(s.f, s.k, (uint8_t) ClkLook::SKY, t);
  CHECK(december < 40 && blue(s.at(64, 0)) > 80, "7:30 PM is %d blue in December and %d in June", december, blue(s.at(64, 0)));
}

// The town's sunrise and sunset can come a moment after the look is up, or
// change with the time zone. The sky follows them at once, not at the next
// minute: at 7:09 AM, a sun up since 6:30 gives way to one due at 7:28.
static void test_sun_arrives() {
  for (const auto &z : kSizes) {
    Screen s(z[0], z[1], 0), want(z[0], z[1], 0);
    ClkNow t = when(hms(7, 9, 40));
    clk_draw(s.f, s.k, (uint8_t) ClkLook::SKY, t);
    t = when(hms(7, 9, 41));
    t.sun(448, 1047);
    clk_draw(s.f, s.k, (uint8_t) ClkLook::SKY, t);
    clk_draw(want.f, want.k, (uint8_t) ClkLook::SKY, t);
    int x = 0, y = 0;
    CHECK(s.differs(want, x, y) == 0, "%dx%d: %d pixels are still the old sunrise's, first at %d,%d", z[0], z[1],
          s.differs(want, x, y), x, y);
  }
}

// A Nixie tube with no digit is plain glass: at 5:17 the first one is a single
// color inside its edges, with no unlit digit in it.
static void test_nixie_empty() {
  Screen s(128, 64, 0);
  clk_draw(s.f, s.k, (uint8_t) ClkLook::NIXIE, when(hms(5, 17, 0), 900));
  int marks = 0;
  for (int y = 20; y < 56; y++)
    for (int x = 6; x < 24; x++)
      marks += s.at(x, y) != s.at(14, 24);
  CHECK(marks == 0, "%d pixels of an unlit digit show in an empty tube", marks);
}

// Nixie tubes run through their digits on the hour and rest by two seconds in
static void test_nixie_hour() {
  Screen s(128, 64, 0), rest(128, 64, 0);
  clk_draw(rest.f, rest.k, (uint8_t) ClkLook::NIXIE, when(hms(15, 0, 4), 900));
  clk_draw(s.f, s.k, (uint8_t) ClkLook::NIXIE, when(hms(14, 59, 59), 900));
  clk_draw(s.f, s.k, (uint8_t) ClkLook::NIXIE, when(hms(15, 0, 0), 0));
  clk_draw(s.f, s.k, (uint8_t) ClkLook::NIXIE, when(hms(15, 0, 0), 500));
  int x = 0, y = 0;
  CHECK(s.differs(rest, x, y) > 200, "the tubes don't run on the hour");
  Screen m(128, 64, 0);
  run(m, (uint8_t) ClkLook::NIXIE, hms(14, 59, 58), 6900);
  CHECK(m.differs(rest, x, y) == 0, "the tubes haven't settled by 3:00:04");
}

// The digit table: every digit's strokes stay inside their box, and no two
// digits are the same shape
static void test_digits() {
  ClkDigits g{};
  clk_digits_make(g, 24, 40, 3, 3);
  for (int a = 0; a < 10; a++) {
    const uint8_t *d = g.at(a);
    for (int x = 0; x < 24; x++)
      CHECK(d[x] > 16 && d[39 * 24 + x] > 16, "digit %d touches its box's edge", a);
    for (int b = a + 1; b < 10; b++) {
      int far = 0;
      for (int i = 0; i < 24 * 40; i++)
        far += (d[i] < 24) != (g.at(b)[i] < 24);
      CHECK(far > 40, "digits %d and %d are alike", a, b);
    }
  }
  psram_free(g.d);
}

// ---- Reading the time off the picture --------------------------------------

// The figures of a common 5x7 dot font, to tell what a drawn one is without
// asking the code that drew it. 1 isn't here: it is the narrow one.
static const char *const kFigures[10] = {
    ".###.#...##...##...##...##...#.###.", nullptr,
    ".###.#...#....#...#...#...#...#####", ".###.#...#....#..##.....##...#.###.",
    "...#...##..#.#.#..#.#####...#....#.", "######....####.....#....##...#.###.",
    ".###.#....#....####.#...##...#.###.", "#####....#...#...#....#...#....#...",
    ".###.#...##...#.###.#...##...#.###.", ".###.#...##...##...#.####....#.###.",
};

// What is written in a box of the picture, left to right, as "10:38". A
// figure is a run of columns with ink in them, `wide` pixels across; one much
// narrower is a 1, or the colon if its middle is empty.
template<typename Ink>
static std::string read_figures(const Screen &s, int x0, int y0, int x1, int y1, int wide, Ink ink) {
  std::string out;
  for (int x = x0; x <= x1; x++) {
    int top = 999, end = -1, last = x - 1;
    for (int c = x; c <= x1; c++) {
      bool any = false;
      for (int y = y0; y <= y1; y++)
        if (ink(s.at(c, y))) {
          any = true;
          top = y < top ? y : top;
          end = y > end ? y : end;
        }
      if (!any)
        break;
      last = c;
    }
    const int w = last - x + 1, h = end - top + 1;
    if (w <= 0 || h < 5)  // nothing, or a star or a lamp
      continue;
    if (w * 5 < wide * 3) {
      bool middle = false;
      for (int c = x; c <= last; c++)
        middle |= ink(s.at(c, top + h / 2));
      out += middle ? '1' : ':';
    } else {
      // How much of each of 5x7 cells is ink, set against each figure's dots
      // around its own average, so a thin 6 and a thick one read the same
      float cell[35] = {}, mean = 0, best = -1e9f;
      for (int y = 0; y < 7; y++)
        for (int c = 0; c < 5; c++) {
          int n = 0, of = 0;
          for (int j = y * h / 7; j < (y + 1) * h / 7; j++)
            for (int i = c * w / 5; i < (c + 1) * w / 5; i++, of++)
              n += ink(s.at(x + i, top + j));
          cell[y * 5 + c] = of > 0 ? (float) n / (float) of : 0;
          mean += cell[y * 5 + c] / 35;
        }
      char is = '?';
      for (int d = 0; d < 10; d++) {
        if (kFigures[d] == nullptr)
          continue;
        float dots = 0, score = 0;
        for (int i = 0; i < 35; i++)
          dots += kFigures[d][i] == '#' ? 1.0f / 35 : 0;
        for (int i = 0; i < 35; i++)
          score += ((kFigures[d][i] == '#' ? 1 : 0) - dots) * (cell[i] - mean);
        score /= sqrtf(dots * (1 - dots));
        if (score > best) {
          best = score;
          is = (char) ('0' + d);
        }
      }
      out += is;
    }
    x = last;
  }
  return out;
}

// Every minute of half a day, read off the looks whose figures are strokes,
// and every day of the month off Wall clock's calendar. 128x64.
static void test_reads() {
  Screen s(128, 64, 0);
  for (int m = 0; m < 720; m++) {
    char want[8], flip[8];
    snprintf(want, sizeof(want), "%d:%02d", (m / 60 + 11) % 12 + 1, m % 60);
    snprintf(flip, sizeof(flip), "%d%02d", (m / 60 + 11) % 12 + 1, m % 60);  // two cards, no colon
    const ClkNow t = when(m * 60 + 30, 900);
    auto draw = [&](ClkLook look) {
      s.k.fresh = true;
      clk_draw(s.f, s.k, (uint8_t) look, t);
    };
    draw(ClkLook::NIXIE);
    std::string got = read_figures(s, 0, 4, 127, 52, 15, [](uint16_t c) { return red(c) > 235 && green(c) > 130; });
    CHECK(got == want, "nixie shows %s at %s", got.c_str(), want);
    draw(ClkLook::FLIP);
    got = read_figures(s, 0, 2, 127, 48, 24, [](uint16_t c) { return blue(c) > 150; });
    CHECK(got == flip, "flip shows %s at %s", got.c_str(), want);
    draw(ClkLook::NIGHT);
    got = read_figures(s, 66, 6, 127, 34, 9, [](uint16_t c) { return green(c) > 170; });
    CHECK(got == want, "night shows %s at %s", got.c_str(), want);
    draw(ClkLook::SKY);
    got = read_figures(s, 0, 0, 127, 38, 17, [](uint16_t c) { return c == 0xFFFF; });
    CHECK(got == want, "sky shows %s at %s", got.c_str(), want);
  }
  for (int d = 1; d <= 31; d++) {
    ClkNow t = when(hms(10, 10, 30), 900);
    t.mday = d;
    s.k.fresh = true;
    clk_draw(s.f, s.k, (uint8_t) ClkLook::WALL, t);
    const std::string got = read_figures(s, 76, 19, 115, 48, 15, [](uint16_t c) { return green(c) < 120; });
    CHECK(got == std::to_string(d), "the calendar shows %s on the %d", got.c_str(), d);
  }
}

// The sun goes from left to right by day and the moon by night, from 6% of the
// width to 94%. With the sun up at 6:30 and down at 6:30, 8 AM is an eighth of
// the way over and 5 PM seven eighths: columns 22 and 106 of 128. 11 PM is
// three eighths of the night and 2 AM five eighths: 50 and 78, where neither
// the digits nor the stadium's lights cover the whole moon.
static void test_sun_path() {
  Screen s(128, 64, 0);
  static const struct {
    int hour, x;
    uint32_t rgb;
  } kAt[] = {{8, 22, 0xFFF6C8}, {17, 106, 0xFFF6C8}, {23, 50, 0xE6E4D4}, {2, 78, 0xE6E4D4}};
  for (const auto &z : kAt) {
    s.k.fresh = true;
    clk_draw(s.f, s.k, (uint8_t) ClkLook::SKY, when(hms(z.hour, 0, 0)));
    const uint16_t c = clk_565(z.rgb);
    int n = 0, sum = 0;
    for (int y = 0; y < 46; y++)
      for (int x = 0; x < 128; x++)
        if (s.at(x, y) == c) {
          n++;
          sum += x;
        }
    CHECK(n >= 8 && abs(sum / (n > 0 ? n : 1) - z.x) <= 5, "at %d:00 the %s is %d pixels near column %d, not %d", z.hour,
          z.rgb == 0xFFF6C8 ? "sun" : "moon", n, n > 0 ? sum / n : -1, z.x);
  }
}

int main() {
  test_bounds();
  test_nothing_left();
  test_paused_change();
  test_clock_corrected();
  test_switching();
  test_wall_hands();
  test_second_hand_steps();
  test_light();
  test_digital();
  test_digital_alone();
  test_digital_middle(true);
  test_digital_middle(false);
  test_bulbs();
  test_bulbs_edge();
  test_sky();
  test_sun();
  test_sun_arrives();
  test_nixie_empty();
  test_nixie_hour();
  test_digits();
  test_reads();
  test_sun_path();
  printf("clock looks: %d checks, %d failed\n", checked, failed);
  return failed == 0 ? 0 : 1;
}
