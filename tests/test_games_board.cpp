// Host tests for the two and four game screens (games_board.h): each screen
// and number of games drawn whole, inside its own picture, with the right
// team where the layout says, and the sweep when two games trade places.
// Build with `make` in tests/.
#include <cstdio>
#include <cstring>
#include <vector>

#include "games_board.h"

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

constexpr uint16_t kPaint = 0xABCD;  // no color here comes out as this

// A screen with a margin around it, so a pixel drawn outside is seen.
struct Screen {
  static constexpr int kMargin = 8;
  int w, h, stride;
  std::vector<uint16_t> px;
  Screen(int sw, int sh) : w(sw), h(sh), stride(sw + 2 * kMargin), px((size_t) (sw + 16) * (sh + 16), kPaint) {}
  GamesCanvas canvas() {
    GamesCanvas c;
    c.px = this->px.data() + kMargin * this->stride + kMargin;
    c.w = this->w, c.h = this->h, c.stride = this->stride;
    return c;
  }
  uint16_t at(int x, int y) const { return this->px[(size_t) (y + kMargin) * this->stride + x + kMargin]; }
  bool margin_clean() const {
    for (int y = -kMargin; y < this->h + kMargin; y++)
      for (int x = -kMargin; x < this->w + kMargin; x++)
        if ((x < 0 || y < 0 || x >= this->w || y >= this->h) && this->at(x, y) != kPaint)
          return false;
    return true;
  }
  bool all_painted() const {
    for (int y = 0; y < this->h; y++)
      for (int x = 0; x < this->w; x++)
        if (this->at(x, y) == kPaint)
          return false;
    return true;
  }
  // Pixels in a box that are mostly the one color channel: 0 red, 1 green, 2 blue
  int mostly(int channel, int x0, int y0, int bw, int bh) const {
    int n = 0;
    for (int y = y0; y < y0 + bh; y++)
      for (int x = x0; x < x0 + bw; x++) {
        const int v = this->at(x, y), c[3] = {(v >> 11) * 2, v >> 5 & 63, (v & 31) * 2};
        n += c[channel] > 16 && c[channel] > 2 * c[(channel + 1) % 3] && c[channel] > 2 * c[(channel + 2) % 3] ? 1 : 0;
      }
    return n;
  }
};

struct Size {
  int w, h;
};
static const Size kSizes[] = {{128, 64}, {256, 64}, {128, 128}};

static Spot spot(uint32_t event, uint32_t away, uint32_t home) {
  Spot g;
  g.event = event;
  snprintf(g.side[0].abbr, sizeof(g.side[0].abbr), "HBR");
  snprintf(g.side[1].abbr, sizeof(g.side[1].abbr), "IRN");
  g.side[0].rgb = away, g.side[1].rgb = home;
  g.side[0].score = 24, g.side[1].score = 17;
  snprintf(g.when, sizeof(g.when), "Q4");
  snprintf(g.clock, sizeof(g.clock), "2:07");
  return g;
}

// Every state, sport and length of text, in every place on every screen.
static void test_every_board() {
  static const char *const kClocks[] = {"", "12.3", "FINAL", "90'+12'", "12/29", "HALF"};
  static const char *const kWords[] = {"", "TOUCHDOWN", "FIELD GOAL", "GOAL", "4 RUNS"};
  std::vector<uint8_t> logo(64 * 64 * 3, 0xFF);
  for (const Size &z : kSizes)
    for (int n = 0; n <= 4; n++)
      for (int k = 0; k < 360; k++) {
        Spot s[kTilesMax];
        for (int i = 0; i < (int) kTilesMax; i++) {
          s[i] = spot(i + 1, 0xC00000, 0x0000C0);
          const int v = k + i * 7;
          s[i].sport = (Sport) (v % 6);
          s[i].state = (TileState) (v / 2 % 3);
          snprintf(s[i].clock, sizeof(s[i].clock), "%s", kClocks[v % 6]);
          s[i].side[0].score = (int16_t) (v % 4 == 0 ? 0 : v % 4 == 1 ? 188 : v % 4 == 2 ? 11 : 9999);
          s[i].poss = (int8_t) (v % 3 - 1);
          s[i].ball = (int8_t) (v % 102 - 1);
          s[i].first = (int8_t) (v % 101);
          s[i].outs = (int8_t) (v % 5 - 1);
          s[i].bases = (uint8_t) (v % 8);
          s[i].threat = v % 2 != 0;
          s[i].hit = (int8_t) (v % 3 - 1);
          s[i].hit_ms = (uint32_t) (v * 97 % 4000);
          s[i].word = kWords[v % 5];
          if (v % 4 != 0)
            s[i].side[v % 2].pic = SpotPic{logo.data(), v % 8 < 4 ? 64 : 32, v % 8 < 4 ? 64 : 32};
        }
        GamesIn in;
        in.spot = s;
        in.n = (uint8_t) n;
        in.t = (uint32_t) k * 131;
        in.traded_ms = k % 5 == 0 ? (uint32_t) (k * 5 % 500) : UINT32_MAX;
        in.order = {1, 0, 2, 3};
        if (n < 2)
          in.order = in.was;
        Screen scr(z.w, z.h);
        GamesCanvas c = scr.canvas();
        games_board_draw(c, in);
        const bool ok = scr.margin_clean() && scr.all_painted();
        CHECK(ok);
        if (!ok)
          printf("  %dx%d, %d games, case %d\n", z.w, z.h, n, k);
      }
}

// The big place and a row show the game the order says: a red game big and a
// blue one in a row, then the other way around once they traded.
static void test_places() {
  Spot s[kTilesMax] = {spot(1, 0xE00000, 0xE00000), spot(2, 0x0000E0, 0x0000E0), spot(3, 0x0000E0, 0x0000E0),
                       spot(4, 0x0000E0, 0x0000E0)};
  for (Spot &g : s) {
    g.sport = Sport::HOCKEY;
    g.side[1].alt = 0;
  }
  // Which box holds the big game with four on, and the third row's
  struct Box {
    int x, y, w, h;
  };
  const Box big[] = {{0, 0, 79, 64}, {0, 0, 127, 64}, {0, 0, 128, 64}};
  const Box row[] = {{80, 0, 48, 20}, {129, 0, 127, 20}, {0, 65, 128, 20}};
  for (int z = 0; z < 3; z++) {
    GamesIn in;
    in.spot = s;
    in.n = 4;
    const Box &b = big[z], &r = row[z];
    Screen a(kSizes[z].w, kSizes[z].h);
    GamesCanvas c = a.canvas();
    games_board_draw(c, in);
    CHECK(a.mostly(0, b.x, b.y, b.w, b.h) > b.w * b.h / 8);
    CHECK(a.mostly(2, b.x, b.y, b.w, b.h) == 0);
    CHECK(a.mostly(2, r.x, r.y, r.w, r.h) > r.w * r.h / 16);
    CHECK(a.mostly(0, r.x, r.y, r.w, r.h) == 0);

    in.order = {1, 0, 2, 3};
    in.traded_ms = 0;  // the sweep hasn't started: still the board from before
    Screen before(kSizes[z].w, kSizes[z].h);
    c = before.canvas();
    games_board_draw(c, in);
    CHECK(before.px == a.px);

    in.traded_ms = kGamesSweepMs;
    Screen after(kSizes[z].w, kSizes[z].h);
    c = after.canvas();
    games_board_draw(c, in);
    CHECK(after.mostly(2, b.x, b.y, b.w, b.h) > b.w * b.h / 8);
    CHECK(after.mostly(0, r.x, r.y, r.w, r.h) > r.w * r.h / 16);

    // Half way: the new board at the bottom left, the old one at the top right
    in.traded_ms = kGamesSweepMs / 2;
    Screen half(kSizes[z].w, kSizes[z].h);
    c = half.canvas();
    games_board_draw(c, in);
    bool left = true, right = true;
    for (int y = 0; y < half.h; y++)
      for (int x = 0; x < half.w; x++) {
        const int along = (x - y + half.h) * 100 / (half.w + half.h);
        left = left && (along > 40 || half.at(x, y) == after.at(x, y));
        right = right && (along < 60 || half.at(x, y) == a.at(x, y));
      }
    CHECK(left);
    CHECK(right);
  }
}

// Fewer games than places leaves no stale one behind: two games on 128x64
// are one above the other.
static void test_two_games() {
  Spot s[kTilesMax] = {spot(1, 0xE00000, 0xE00000), spot(2, 0x0000E0, 0x0000E0)};
  s[0].sport = s[1].sport = Sport::HOCKEY;
  GamesIn in;
  in.spot = s;
  in.n = 2;
  Screen a(128, 64);
  GamesCanvas c = a.canvas();
  games_board_draw(c, in);
  CHECK(a.mostly(0, 0, 0, 128, 42) > 500 && a.mostly(2, 0, 0, 128, 42) == 0);
  CHECK(a.mostly(2, 0, 43, 128, 20) > 300 && a.mostly(0, 0, 43, 128, 20) == 0);
  // Both big on the bigger screens
  Screen strip(256, 64), square(128, 128);
  c = strip.canvas();
  games_board_draw(c, in);
  CHECK(strip.mostly(0, 0, 0, 127, 64) > 800 && strip.mostly(2, 128, 0, 128, 64) > 800);
  c = square.canvas();
  games_board_draw(c, in);
  CHECK(square.mostly(0, 0, 0, 128, 63) > 800 && square.mostly(2, 0, 65, 128, 63) > 800);
}

// A team in near black shows its second color, and two sides in one color
// don't look alike.
static void test_colors() {
  Spot g = spot(1, 0x000000, 0x101010);
  g.side[0].alt = 0xFFB612;
  CHECK(games_colors(g, 200).side[0] == 0xFFB612);
  CHECK(games_peak(games_colors(g, 200).side[1]) >= 120);  // no second color: gray, not black
  g = spot(1, 0x0C2340, 0x0C2340);
  g.side[1].alt = 0xFFD520;
  CHECK(games_colors(g, 200).side[0] != games_colors(g, 200).side[1]);
  CHECK(games_colors(g, 200).side[1] == 0xFFD520);
  CHECK(games_dark_ink(0xFFD520) && !games_dark_ink(0x0C2340));
}

// No two digits look alike at any size the boards use.
static void test_digits() {
  const GamesNum sizes[] = {{16, 26, 4, 4, 2}, {13, 24, 3, 3, 2}, {11, 23, 4, 3, 1}, {11, 17, 3, 3, 2},
                            {10, 18, 4, 3, 1}, {9, 14, 3, 2, 2},  {8, 18, 3, 3, 1},  {8, 14, 3, 2, 2}};
  for (const GamesNum &n : sizes)
    for (int a = 0; a < 10; a++)
      for (int b = a + 1; b < 10; b++) {
        int differ = 0;
        for (int y = 0; y < n.h; y++)
          for (int x = 0; x < n.w; x++)
            differ += games_digit_on(a, x, y, n) != games_digit_on(b, x, y, n) ? 1 : 0;
        CHECK(differ >= n.tx * 2);
      }
}

int main() {
  test_every_board();
  test_places();
  test_two_games();
  test_colors();
  test_digits();
  printf("games board: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
