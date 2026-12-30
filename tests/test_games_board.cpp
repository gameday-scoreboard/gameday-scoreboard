// Host tests for the two and four game screens (games_board.h, games_wall.h,
// games_field.h, games_ground.h): each screen
// and number of games drawn whole, inside its own picture, with the right
// team where the layout says, and the sweep when two games trade places.
// Build with `make` in tests/.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

#include "games_column.h"
#include "games_field.h"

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

using Draw = void (*)(GamesCanvas &, const GamesIn &);
static const Draw kLooks[] = {games_board_draw, games_wall_draw, games_field_draw};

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
        for (int look = 0; look < 3; look++) {
          Screen scr(z.w, z.h);
          GamesCanvas c = scr.canvas();
          kLooks[look](c, in);
          const bool ok = scr.margin_clean() && scr.all_painted();
          CHECK(ok);
          if (!ok)
            printf("  look %d, %dx%d, %d games, case %d\n", look, z.w, z.h, n, k);
        }
      }
}

// The big place and a row show the game the order says: a red game big and a
// blue one in a row, then the other way around once they traded.
static void test_places() {
  Spot s[kTilesMax] = {spot(1, 0xE00000, 0xE00000), spot(2, 0x0000E0, 0x0000E0), spot(3, 0x0000E0, 0x0000E0),
                       spot(4, 0x0000E0, 0x0000E0)};
  for (Spot &g : s) {
    g.sport = Sport::VOLLEYBALL;  // no color on its court but the sides'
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

// The even looks give every game the same room, in the order's places: one red
// game among blue ones is red in its own part of the screen and nowhere else.
static void test_even_places() {
  struct Even {
    int w, h, n, cols;
  };
  const Even all[] = {{128, 64, 2, 1}, {128, 64, 4, 2}, {256, 64, 2, 2}, {256, 64, 4, 2}, {128, 128, 2, 1}, {128, 128, 4, 1}};
  for (const Even &e : all)
    for (int look = 1; look < 3; look++)
      for (int red = 0; red < e.n; red++) {
        Spot s[kTilesMax];
        for (int i = 0; i < (int) kTilesMax; i++) {
          s[i] = spot(i + 1, i == red ? 0xE00000 : 0x0000E0, i == red ? 0xE00000 : 0x0000E0);
          s[i].side[1].alt = 0;
          s[i].sport = Sport::VOLLEYBALL;  // the ground around the court is the sides' colors
        }
        GamesIn in;
        in.spot = s;
        in.n = (uint8_t) e.n;
        Screen a(e.w, e.h);
        GamesCanvas c = a.canvas();
        kLooks[look](c, in);
        // Every field's four on 128x64 are lines (test_lines)
        const int cols = look == 2 && e.w == 128 && e.h == 64 ? 1 : e.cols;
        const int w = e.w / cols, h = e.h / (e.n / cols);
        for (int i = 0; i < e.n; i++) {
          const int n = a.mostly(0, i % cols * w, i / cols * h, w, h);
          CHECK(i == red ? n > w * h / 20 : n == 0);
        }
      }
}

static bool gold_px(uint16_t v) { return (v >> 11) == 0xFF >> 3 && (v >> 5 & 63) == 0xC4 >> 2 && (v & 31) == 0; }

// Each sport's ground, on a tile with no other color of its own: grass for
// football, baseball and soccer, wood for the courts, ice for hockey.
static void test_grounds() {
  for (int sp = 0; sp < 6; sp++) {
    Spot g = spot(1, 0x202020, 0x202020);
    g.sport = (Sport) sp;
    Screen a(128, 64);
    GamesCanvas c = a.canvas();
    c.fill(0, 0, 128, 64, 0);
    espn::detail::games_ground(c, 40, 63, g, games_colors(g, 40), 0, 16);
    int green = 0, wood = 0, ice = 0;
    for (int y = 40; y < 64; y++)
      for (int x = 0; x < 128; x++) {
        const int v = a.at(x, y), r8 = (v >> 11) * 8, g8 = (v >> 5 & 63) * 4, b8 = (v & 31) * 8;
        green += g8 > 2 * r8 && g8 > 2 * b8 ? 1 : 0;
        wood += r8 > g8 && g8 > b8 + 16 && r8 > 60 ? 1 : 0;
        ice += b8 >= r8 && r8 > 90 && g8 > 90 ? 1 : 0;
      }
    const bool grass = sp == 0 || sp == 1 || sp == 4, court = sp == 2 || sp == 5;
    CHECK((green > 1000) == grass);
    CHECK((wood > 1000) == court);
    CHECK((ice > 1000) == (sp == 3));
  }
  // A runner on second is gold there, and the bag is white without one
  Spot g = spot(1, 0x202020, 0x202020);
  g.sport = Sport::BASEBALL;
  int gold[2] = {};
  for (int on = 0; on < 2; on++) {
    g.bases = on != 0 ? Baseball::SECOND : 0;
    Screen a(128, 64);
    GamesCanvas c = a.canvas();
    espn::detail::games_ground(c, 40, 63, g, games_colors(g, 40), 0, 16);
    for (int y = 36; y < 46; y++)
      for (int x = 60; x < 69; x++)
        gold[on] += gold_px(a.at(x, y)) ? 1 : 0;
  }
  CHECK(gold[0] == 0 && gold[1] >= 6);
}

// Fewer games than places leaves no stale one behind: two games on 128x64
// are one above the other.
static void test_two_games() {
  Spot s[kTilesMax] = {spot(1, 0xE00000, 0xE00000), spot(2, 0x0000E0, 0x0000E0)};
  s[0].sport = s[1].sport = Sport::VOLLEYBALL;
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

  // Pairs of teams and what each side ends up in, the first five with ESPN's
  // colors. The right one's second color comes first, then the left one's.
  struct Pair {
    uint32_t rgb[2], alt[2], shown[2];
  };
  static const Pair kPairs[] = {
      {{0xE31837, 0x00338D}, {0xFFB612, 0xD50A0A}, {0xE31837, 0x00338D}},  // Kansas City at Buffalo: both their own
      {{0xCE0E2D, 0xC8102E}, {0x000000, 0xFDB927}, {0xCE0E2D, 0xFDB927}},  // Houston (its second is black) at Atlanta
      {{0xC8102E, 0xCE0E2D}, {0xFDB927, 0x000000}, {0xFDB927, 0xCE0E2D}},  // Atlanta at Houston: Atlanta is gold here too
      {{0xE31837, 0xA71930}, {0xFFB612, 0x000000}, {0xFFB612, 0xA71930}},  // Kansas City at Atlanta
      {{0xCE1141, 0xCE0E2D}, {0x000000, 0x000000}, {0xCE1141, 0xCE0E2D}},  // Chicago at Houston: nothing else to show
      {{0x003B75, 0x005A8A}, {0xFFFFFF, 0x000000}, {0x003B75, 0x005A8A}},  // two blues, not a white score on white
      {{0xC8102E, 0xD91244}, {0xFDB927, 0xCE1141}, {0xFDB927, 0xD91244}},  // the right one's second is alike too
  };
  for (const Pair &p : kPairs) {
    g = spot(1, p.rgb[0], p.rgb[1]);
    g.side[0].alt = p.alt[0], g.side[1].alt = p.alt[1];
    const GamesColors c = games_colors(g, 1);  // as they are, no brighter
    CHECK(c.side[0] == p.shown[0]);
    CHECK(c.side[1] == p.shown[1]);
  }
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

// No two scores from 100 to 199 look alike, in any place of any look on any
// screen.
static void test_hundreds() {
  for (const Size &z : kSizes)
    for (int look = 0; look < 3; look++)
      for (int n = 2; n <= 4; n++)
        for (int place = 0; place < n; place++) {
          std::vector<std::vector<uint16_t>> seen;
          for (int v = 100; v < 200; v++) {
            Spot s[kTilesMax];
            for (int i = 0; i < (int) kTilesMax; i++) {
              s[i] = spot(i + 1, 0xC00000, 0x0000C0);
              s[i].sport = Sport::BASKETBALL;
            }
            s[place].side[place % 2].score = (int16_t) v;
            GamesIn in;
            in.spot = s;
            in.n = (uint8_t) n;
            Screen scr(z.w, z.h);
            GamesCanvas c = scr.canvas();
            kLooks[look](c, in);
            seen.push_back(std::move(scr.px));
          }
          std::sort(seen.begin(), seen.end());
          const int same = (int) (seen.end() - std::unique(seen.begin(), seen.end()));
          CHECK(same == 0);
          if (same != 0)
            printf("  look %d, %dx%d, %d games, place %d: %d scores look like another\n", look, z.w, z.h, n, place + 1,
                   same);
        }
}

// The small letters in bold keep their holes: a 0 isn't an 8, and a 4 is open.
static void test_bold_digits() {
  bool px[10][8][8] = {};
  for (int d = 0; d < 10; d++) {
    Screen a(8, 8);
    GamesCanvas c = a.canvas();
    c.fill(0, 0, 8, 8, 0);
    games_letter(c, 0, 0, (char) ('0' + d), 0xFFFFFF, GamesFont::F8, true);
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 8; x++)
        px[d][y][x] = a.at(x, y) != 0;
  }
  for (int a = 0; a < 10; a++)
    for (int b = a + 1; b < 10; b++) {
      int differ = 0;
      for (int i = 0; i < 64; i++)
        differ += px[a][i / 8][i % 8] != px[b][i / 8][i % 8] ? 1 : 0;
      CHECK(differ >= 2);
    }
  for (int y = 2; y < 6; y++)  // the 0 is open all the way down
    CHECK(px[0][y][1] && !px[0][y][2] && px[0][y][3]);
  bool open = false;  // dark with the 4 lit on both sides of it
  for (int y = 0; y < 8; y++)
    for (int x = 1; x < 7; x++)
      open |= !px[4][y][x] && px[4][y][x - 1] && px[4][y][x + 1];
  CHECK(open);
}

// How many pixels of `word` the screen lacks where it shows it best, in any of
// the panel's fonts, white.
static int word_missing(const Screen &a, const char *word) {
  int best = 999;
  for (GamesFont f : {GamesFont::F8, GamesFont::F12, GamesFont::F16}) {
    Screen b(48, 16);
    GamesCanvas c = b.canvas();
    c.fill(0, 0, b.w, b.h, 0);
    int at = 0;
    for (const char *p = word; *p != '\0'; at += games_letter_w(*p, f, GAMES_PLAIN), p++)
      games_letter(c, at, 0, *p, 0xFFFFFF, f, false);
    std::vector<std::pair<int, int>> lit;
    for (int y = 0; y < b.h; y++)
      for (int x = 0; x < b.w; x++)
        if (b.at(x, y) != 0)
          lit.push_back({x, y});
    for (int y = -4; y < a.h; y++)
      for (int x = 0; x < a.w; x++) {
        int missing = 0;
        for (size_t i = 0; i < lit.size() && missing < best; i++) {
          const int px = x + lit[i].first, py = y + lit[i].second;
          missing += px < a.w && py >= 0 && py < a.h && a.at(px, py) == 0xF7BE ? 0 : 1;
        }
        best = missing < best ? missing : best;
      }
  }
  return best;
}

// A team with no logo keeps every pixel of its letters, four of them too,
// beside any score and before the start: "SEMO" read "SEM" with a score over
// its O. The score blinks gold, so only the letters are the white looked for.
static void test_letters_whole() {
  std::vector<uint8_t> logo(64 * 64 * 3, 0x40);
  struct Say {
    TileState state;
    const char *when, *clock;
  };
  static const Say kSay[] = {{TileState::LIVE, "Q4", "12:00"}, {TileState::PRE, "SUN", "12:30"}, {TileState::FINAL, "OT", "FINAL"}};
  for (const Size &z : kSizes)
    for (int look = 0; look < 3; look++)
      for (int n : {2, 4})
        for (const char *word : {"SEMO", "MTSU", "WUUT", "WSH"})
          for (int side = 0; side < 2; side++)
            for (const Say &say : kSay)
              for (int16_t score : {7, 24, 108}) {
                if (say.state == TileState::PRE && score != 7)
                  continue;
                Spot s[kTilesMax];
                for (int i = 0; i < (int) kTilesMax; i++) {
                  s[i] = spot(i + 1, 0x600000, 0x000060);
                  s[i].sport = Sport::BASKETBALL;
                  for (SpotSide &d : s[i].side) {
                    d.abbr[0] = '\0';
                    d.pic = SpotPic{logo.data(), 64, 64};
                  }
                }
                Spot &g = s[0];
                g.state = say.state;
                snprintf(g.when, sizeof(g.when), "%s", say.when);
                snprintf(g.clock, sizeof(g.clock), "%s", say.clock);
                snprintf(g.side[side].abbr, sizeof(g.side[side].abbr), "%s", word);
                g.side[side].pic = SpotPic{};
                g.side[side].score = score, g.side[1 - side].score = (int16_t) (score - 1);
                g.hit = (int8_t) side, g.hit_ms = 5000;
                GamesIn in;
                in.spot = s;
                in.n = (uint8_t) n;
                Screen a(z.w, z.h);
                GamesCanvas c = a.canvas();
                kLooks[look](c, in);
                const int missing = word_missing(a, word);
                CHECK(missing == 0);
                if (missing != 0)
                  printf("  look %d, %dx%d, %d games: %s on the %s, %s %s, score %d, lacks %d pixels\n", look, z.w, z.h, n,
                         word, side == 0 ? "left" : "right", say.when, say.clock, score, missing);
              }
}

// Color wall's bases cover none of the visitors' score, whatever it is. The
// score blinks gold and there's no runner, so it is all the gold there is.
static void test_wall_score_whole() {
  for (const Size &z : {Size{256, 64}, Size{128, 128}})
    for (int16_t score = 0; score <= 29; score++) {
      int gold[2] = {};
      for (int on = 0; on < 2; on++) {
        Spot s[kTilesMax];
        for (int i = 0; i < 2; i++) {
          s[i] = spot(i + 1, 0x600000, 0x000060);
          s[i].sport = Sport::BASEBALL;
          s[i].outs = on != 0 ? 1 : -1;
          s[i].side[0].score = score;
          s[i].hit = 0, s[i].hit_ms = 5000;
        }
        GamesIn in;
        in.spot = s;
        in.n = 2;
        Screen a(z.w, z.h);
        GamesCanvas c = a.canvas();
        games_wall_draw(c, in);
        for (int y = 0; y < z.h; y++)
          for (int x = 0; x < z.w; x++)
            gold[on] += gold_px(a.at(x, y)) ? 1 : 0;
      }
      CHECK(gold[0] > 100 && gold[1] == gold[0]);
      if (gold[1] != gold[0])
        printf("  %dx%d: a score of %d loses %d of %d pixels\n", z.w, z.h, score, gold[0] - gold[1], gold[0]);
    }
}

// Hot seat's rows say who has the ball: gold on that side of the clock, and
// none with nobody on it.
static void test_row_ball() {
  Spot s[kTilesMax] = {spot(1, 0xE00000, 0xE00000), spot(2, 0x0000E0, 0x0000E0)};
  auto red_px = [](uint16_t v) { return v == 0xFA08; };
  for (int k = 0; k < 6; k++) {
    const int poss = k % 3 - 1;
    const bool near = k > 2;  // ... and red in the red zone
    s[1].poss = (int8_t) poss;
    s[1].threat = near;
    GamesIn in;
    in.spot = s;
    in.n = 2;
    Screen a(128, 64);
    GamesCanvas c = a.canvas();
    games_board_draw(c, in);
    int gold[2] = {};
    for (int y = 43; y < 53; y++)
      for (int x = 48; x < 80; x++)
        gold[x < 64 ? 0 : 1] += (near ? red_px(a.at(x, y)) : gold_px(a.at(x, y))) ? 1 : 0;
    CHECK((gold[0] >= 10) == (poss == 0) && (gold[1] >= 10) == (poss == 1));
  }
}

// Every field's clock keeps two columns clear of the scores beside it, with a
// down under it and without: "Q1 15:00" ran into them on a real panel. What the words
// lit is found by drawing the same games without them.
static void test_field_clock_clear() {
  static const char *const kText[][3] = {{"1st", "15:00", "1&10"}, {"Q1", "15:00", ""}, {"Q1", "15:00", "4&GOAL"},
                                         {"2OT", "10:00", "3&12"}, {"Q4", "2:07", "3&7"}, {"B10", "", "2 OUT"}};
  static const int16_t kScores[][2] = {{0, 0}, {24, 17}, {88, 88}, {108, 111}};
  struct Even {
    int w, h, n;
  };
  const Even all[] = {{128, 64, 2}, {128, 64, 4}, {256, 64, 2}, {256, 64, 4}, {128, 128, 2}, {128, 128, 4}};
  for (const Even &e : all)
    for (const auto &text : kText)
      for (const auto &score : kScores)
        for (uint32_t t : {0u, 3000u}) {
          const auto draw = [&](bool words, int away, int home) {
            Spot s[kTilesMax];
            for (int i = 0; i < (int) kTilesMax; i++) {
              s[i] = spot(i + 1, 0xC00000, 0x0000C0);
              s[i].side[0].score = (int16_t) away, s[i].side[1].score = (int16_t) home;
              snprintf(s[i].when, sizeof(s[i].when), "%s", words ? text[0] : "");
              snprintf(s[i].clock, sizeof(s[i].clock), "%s", words ? text[1] : "");
              snprintf(s[i].note, sizeof(s[i].note), "%s", words ? text[2] : "");
            }
            GamesIn in;
            in.spot = s;
            in.n = (uint8_t) e.n;
            in.t = t;
            Screen scr(e.w, e.h);
            GamesCanvas c = scr.canvas();
            games_field_draw(c, in);
            return scr;
          };
          // A score's pixels change with the score: against all ones and all sevens
          const auto same = [](int v, int digit) { return v > 99 ? 100 + digit * 11 : digit * 11; };
          const Screen on = draw(true, score[0], score[1]), off = draw(false, score[0], score[1]);
          const Screen ones = draw(false, same(score[0], 1), same(score[1], 1));
          const Screen sevens = draw(false, same(score[0], 7), same(score[1], 7));
          int lit = 0, touching = 0;
          for (int y = 0; y < e.h; y++)
            for (int x = 2; x < e.w - 2; x++) {
              if (on.at(x, y) == off.at(x, y))
                continue;
              lit++;
              for (int k = x - 2; k <= x + 2; k++)
                touching += off.at(k, y) != 0 && (off.at(k, y) != ones.at(k, y) || off.at(k, y) != sevens.at(k, y));
            }
          CHECK(lit > 0);
          CHECK(touching == 0);
          if (touching != 0)
            printf("  %dx%d, %d games, %s %s %s, %d to %d, at %u ms\n", e.w, e.h, e.n, text[0], text[1], text[2], score[0],
                   score[1], (unsigned) t);
        }
}

// Every field's three or four games on 128x64 are a line each.
static void test_lines() {
  for (int n = 3; n <= 4; n++) {
    const int top = n == 4 ? 0 : 8;  // three sit in the middle
    for (int red = 0; red < n; red++) {
      Spot s[kTilesMax];
      for (int i = 0; i < (int) kTilesMax; i++)
        s[i] = spot(i + 1, i == red ? 0xE00000 : 0x0000E0, i == red ? 0xE00000 : 0x0000E0);
      GamesIn in;
      in.spot = s;
      in.n = (uint8_t) n;
      Screen a(128, 64);
      GamesCanvas c = a.canvas();
      games_field_draw(c, in);
      for (int i = 0; i < n; i++) {
        const int y = top + i * 16;
        // Both ends of its line are its color, and the line under it black
        const int left = a.mostly(i == red ? 0 : 2, 0, y, 27, 15), right = a.mostly(i == red ? 0 : 2, 101, y, 27, 15);
        CHECK(left > 27 * 15 / 2 && right > 27 * 15 / 2);
        CHECK(a.mostly(i == red ? 2 : 0, 0, y, 128, 15) == 0);
        bool black = true;
        for (int x = 0; x < 128; x++)
          black = black && a.at(x, y + 15) == 0;
        CHECK(black);
      }
    }
  }
}

// A line's middle: who has the ball, red near the goal, a long clock clear of
// two and three digit scores, no score before the start, and a score's show.
static void test_line_words() {
  auto draw = [](const Spot &g) {
    Spot s[kTilesMax] = {g, spot(2, 0, 0), spot(3, 0, 0), spot(4, 0, 0)};
    GamesIn in;
    in.spot = s;
    in.n = 4;
    Screen a(128, 64);
    GamesCanvas c = a.canvas();
    games_field_draw(c, in);
    return a;
  };
  auto lit = [](const Screen &a, int x0, int x1) {
    int n = 0;
    for (int y = 0; y < 15; y++)
      for (int x = x0; x < x1; x++)
        n += a.at(x, y) != 0 ? 1 : 0;
    return n;
  };
  Spot g = spot(1, 0xE00000, 0x0000E0);
  const Screen none = draw(g);
  for (int poss = 0; poss < 2; poss++)
    for (bool near : {false, true}) {
      g.poss = (int8_t) poss, g.threat = near;
      const Screen a = draw(g);
      const int left = lit(a, 49, 64) - lit(none, 49, 64), right = lit(a, 64, 79) - lit(none, 64, 79);
      CHECK((poss == 0 ? left : right) >= 8 && (poss == 0 ? right : left) == 0);
      int red = 0;
      for (int y = 0; y < 8; y++)
        for (int x = 49; x < 79; x++)
          red += a.at(x, y) == 0xFA08 ? 1 : 0;
      CHECK((red > 10) == near);
    }
  static const char *const kLong[][2] = {{"2OT", "15:00"}, {"", "90'+12'"}, {"SET", "5TH"}, {"BOT", "12TH"},
                                           {"", "HALF"},   {"", "SUSPENDE"}, {"", "DELAYED"}, {"", "CANCELED"}};
  static const int16_t kScores[] = {17, 88, 108, 188};
  for (const auto &text : kLong)
    for (int16_t score : kScores) {
      Spot w = spot(1, 0xE00000, 0x0000E0);
      w.side[0].score = w.side[1].score = score;
      snprintf(w.when, sizeof(w.when), "%s", text[0]);
      snprintf(w.clock, sizeof(w.clock), "%s", text[1]);
      const Screen a = draw(w);
      CHECK(lit(a, 49, 79) > 10);
      CHECK(lit(a, 48, 49) == 0 && lit(a, 79, 80) == 0);  // a clear column each side
    }
  Spot end = spot(1, 0xE00000, 0x0000E0);
  snprintf(end.when, sizeof(end.when), "END");
  snprintf(end.clock, sizeof(end.clock), "Q1");
  bool tail = false;
  for (int x = 49; x < 79; x++)
    tail = tail || draw(end).at(x, 15) != 0;
  CHECK(tail);  // the Q is whole
  Spot pre = spot(1, 0xE00000, 0x0000E0);
  pre.state = TileState::PRE;
  CHECK(lit(draw(pre), 28, 49) == 0 && lit(draw(pre), 79, 100) == 0 && lit(draw(pre), 49, 79) > 10);
  Spot hit = spot(1, 0xE00000, 0x0000E0);
  hit.hit = 1, hit.word = "TOUCHDOWN", hit.hit_ms = 1000;
  for (uint32_t ms : {1000u, kGamesRowShowMs - 1}) {
    hit.hit_ms = ms;
    const Screen a = draw(hit);
    int white = 0;
    for (int y = 0; y < 15; y++)
      for (int x = 0; x < 128; x++)
        white += (a.at(x, y) >> 11) > 24 && (a.at(x, y) & 31) > 24 ? 1 : 0;
    CHECK(a.mostly(2, 0, 0, 128, 15) > 800 && a.mostly(0, 0, 0, 128, 15) == 0 && white > 200);
  }
  hit.hit_ms = kGamesRowShowMs;
  CHECK(draw(hit).mostly(0, 0, 0, 27, 15) > 200);
}

// `word` stands somewhere on the screen with every pixel of it lit in one color
// and none of that color between its letters, in one of the boards' fonts.
static bool reads_whole(const Screen &a, const char *word, uint32_t rgb) {
  Screen ink(1, 1);
  GamesCanvas one = ink.canvas();
  one.put(0, 0, rgb);
  const uint16_t lit = ink.at(0, 0);
  for (GamesFont f : {GamesFont::F8, GamesFont::F12, GamesFont::F16}) {
    const int w = games_text_w(word, f, GAMES_BOLD), h = f == GamesFont::F8 ? 8 : f == GamesFont::F12 ? 12 : 16;
    Screen m(w + 2, h);
    GamesCanvas c = m.canvas();
    c.fill(0, 0, c.w, c.h, 0);
    games_text(c, c.w / 2, 0, word, rgb, f, GAMES_BOLD);
    for (int oy = 0; oy + m.h <= a.h; oy++)
      for (int ox = -1; ox + m.w <= a.w + 1; ox++) {  // its empty columns may be off the screen
        bool same = true;
        for (int y = 0; y < m.h && same; y++)
          for (int x = 0; x < m.w && same; x++)
            same = (m.at(x, y) == lit) == (a.at(ox + x, oy + y) == lit);
        if (same)
          return true;
      }
  }
  return false;
}

// A two-point score's word has room in every place of every look, for either
// side. In Hot seat's narrow rows on 128x64, 48 wide, two letters more wouldn't.
static void test_two_point_fits() {
  std::vector<uint8_t> logo(64 * 64 * 3, 0x40);
  for (const Size &z : kSizes)
    for (int look = 0; look < 3; look++)
      for (int n = 2; n <= 4; n++)
        for (int place = 0; place < n; place++)
          for (int side = 0; side < 2; side++) {
            const auto draw = [&](const char *word) {
              Spot s[kTilesMax];
              for (int i = 0; i < (int) kTilesMax; i++) {
                s[i] = spot(i + 1, 0xC00000, 0x0000C0);
                s[i].side[0].pic = s[i].side[1].pic = SpotPic{logo.data(), 64, 64};
              }
              s[place].side[side].score = 108;
              s[place].hit = (int8_t) side, s[place].word = word, s[place].hit_ms = 1000;
              GamesIn in;
              in.spot = s;
              in.n = (uint8_t) n;
              Screen scr(z.w, z.h);
              GamesCanvas c = scr.canvas();
              kLooks[look](c, in);
              return scr;
            };
            const char *word = spot_score_word(Sport::FOOTBALL, 2);
            const Screen a = draw(word);
            const bool ok = reads_whole(a, word, kGamesWhite) || reads_whole(a, word, kGamesGold);
            CHECK(ok);
            if (!ok)
              printf("  look %d, %dx%d, %d games, place %d, side %d\n", look, z.w, z.h, n, place, side);
            if (look == 0 && z.w == 128 && z.h == 64 && n > 2 && place > 0)
              CHECK(!reads_whole(draw("2-POINTER"), "2-POINTER", kGamesGold));  // cut off, and seen to be
          }
}

// The narrow row of Hot seat on 128x64 is 48 wide with its scores up to 31.
// Drawn on a wider screen, nothing of it is past its edge, and the word in the
// last columns leaves the scores as they are.
static void test_narrow_row_words() {
  const auto draw = [](TileState state, const char *when, const char *clock, int poss) {
    Spot g = spot(1, 0xC00000, 0x0000C0);
    g.state = state;
    g.poss = (int8_t) poss;
    g.side[0].score = 108, g.side[1].score = 28;
    snprintf(g.when, sizeof(g.when), "%s", when);
    snprintf(g.clock, sizeof(g.clock), "%s", clock);
    Screen scr(80, 21);
    GamesCanvas c = scr.canvas();
    c.fill(0, 0, c.w, c.h, 0);
    espn::detail::games_row_narrow(c, g, 0);
    return scr;
  };
  const auto lit = [](const Screen &a, int x0, int x1) {
    int n = 0;
    for (int y = 0; y < a.h; y++)
      for (int x = x0; x < x1; x++)
        n += a.at(x, y) != 0 ? 1 : 0;
    return n;
  };
  struct {
    TileState state;
    const char *when, *clock;
  } const words[] = {
      {TileState::FINAL, "", "FINAL"},  {TileState::FINAL, "OT", "FINAL"}, {TileState::FINAL, "", "PPD"},
      {TileState::FINAL, "", "CANC"},   {TileState::FINAL, "", "SUSP"},    {TileState::FINAL, "", "CANCELED"},
      {TileState::FINAL, "", "FORF"},   {TileState::LIVE, "Q4", "2:07"},   {TileState::LIVE, "4OT", "2:07"},
      {TileState::LIVE, "BOT", "9TH"},  {TileState::LIVE, "TOP", "10TH"},  {TileState::LIVE, "MID", "5TH"},
      {TileState::LIVE, "END", "2OT"},  {TileState::LIVE, "1ST", "19:58"}, {TileState::LIVE, "2ND", "8:22"},
      {TileState::LIVE, "", "HALF"},    {TileState::LIVE, "", "90'+12'"},  {TileState::LIVE, "SET", "5TH"},
      {TileState::LIVE, "", "DELAYED"},
  };
  for (const auto &w : words)
    for (int poss = w.state == TileState::LIVE ? 0 : -1; poss < (w.state == TileState::LIVE ? 2 : 0); poss++) {
      const Screen a = draw(w.state, w.when, w.clock, poss), bare = draw(w.state, "", "", poss);
      bool scores = true;
      for (int y = 0; y < a.h; y++)
        for (int x = 0; x < 32; x++)
          scores = scores && a.at(x, y) == bare.at(x, y);
      const bool ok = lit(a, 48, 80) == 0 && scores && lit(a, 32, 48) > lit(bare, 32, 48);
      CHECK(ok);
      if (!ok)
        printf("  \"%s\" \"%s\": %d past the edge, scores %s\n", w.when, w.clock, lit(a, 48, 80), scores ? "clear" : "covered");
    }
}

// Three in a row: the two modules on the left draw as a 128x64 screen does,
// and the third has the next two games, or the time and date.
static void test_column() {
  CHECK(games_column(192, 64));
  for (const Size &z : kSizes)
    CHECK(!games_column(z.w, z.h));
  CHECK(!games_column(64, 64));

  OtherView games{}, none{};
  games.n = 3;  // more than fit: the third isn't drawn
  for (size_t i = 0; i < 3; i++) {
    OtherRow &r = games.rows[i];
    // The longest each line gets
    snprintf(r.away, sizeof(r.away), "MMMM 188");
    snprintf(r.home, sizeof(r.home), "WWWWW 88");
    snprintf(r.status, sizeof(r.status), "Wed 12:30P");
    r.away_rgb = 0xFF0000, r.home_rgb = 0x0000FF, r.status_rgb = i == 2 ? 0x00FF00 : 0xFFFFFF;
  }
  OtherClock clock;
  struct tm now {};
  now.tm_hour = 12, now.tm_min = 59, now.tm_mon = 8, now.tm_mday = 30, now.tm_wday = 3;
  other_clock(clock, now, true);

  Spot s[kTilesMax] = {spot(1, 0xE00000, 0x0000E0), spot(2, 0xE00000, 0x0000E0), spot(3, 0xE00000, 0x0000E0),
                       spot(4, 0xE00000, 0x0000E0)};
  for (int n = 2; n <= 4; n += 2)
    for (int look = 0; look < 3; look++)
      for (int k = 0; k < 3; k++) {
        GamesIn in;
        in.spot = s;
        in.n = (uint8_t) n;
        Screen two(128, 64), three(192, 64);
        GamesCanvas c = two.canvas();
        kLooks[look](c, in);
        c = three.canvas();
        c.w = 128;
        kLooks[look](c, in);
        c.w = 192;
        games_column_draw(c.tile(128, 0, 64, 64), k == 0 ? games : none, k == 2 ? nullptr : &clock);
        CHECK(three.margin_clean() && three.all_painted());
        bool same = true;
        int lit = 0, edge = 0;
        for (int y = 0; y < 64; y++) {
          for (int x = 0; x < 128; x++)
            same = same && three.at(x, y) == two.at(x, y);
          for (int x = 128; x < 192; x++)
            lit += three.at(x, y) != 0 ? 1 : 0;
          // Clear of the picture beside it, and of the screen's end
          for (int x : {128, 129, 190, 191})
            edge += three.at(x, y) != 0 ? 1 : 0;
        }
        CHECK(same);
        CHECK(edge == 0);
        CHECK(k == 2 ? lit == 0 : lit > 150);
        if (k != 0)
          continue;
        for (int i = 0; i < 2; i++) {
          CHECK(three.mostly(0, 128, 2 + 32 * i, 64, 8) > 50);
          CHECK(three.mostly(2, 128, 12 + 32 * i, 64, 8) > 50);
        }
        CHECK(three.mostly(1, 128, 0, 64, 64) == 0);
      }
}

int main() {
  test_column();
  test_every_board();
  test_bold_digits();
  test_letters_whole();
  test_wall_score_whole();
  test_row_ball();
  test_field_clock_clear();
  test_places();
  test_lines();
  test_line_words();
  test_narrow_row_words();
  test_two_games();
  test_two_point_fits();
  test_even_places();
  test_grounds();
  test_colors();
  test_digits();
  test_hundreds();
  printf("games board: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
