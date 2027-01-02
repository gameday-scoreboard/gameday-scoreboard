// Host tests for the F1 page on a bigger screen (components/gameday/
// racing_big.h): the big track, the timing tower, the running order, the words and the
// messages at 128x128 and 256x64. The Qatar race replayed at those sizes is
// in test_racing.cpp. Build with `make` in tests/.
//
// Expected values are worked out by hand from the gaps each test sets.
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>

#include "f1_circuits.h"
#include "racing_big.h"

using namespace espn;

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
      std::ostringstream os;                                                   \
      os << va << " != " << vb;                                                \
      printf("FAIL %s:%d: %s: %s\n", __FILE__, __LINE__, #a, os.str().c_str()); \
    }                                                                          \
  } while (0)

#define CHECK_STR(a, b) CHECK_EQ(std::string(a), std::string(b))

// One screen of the page: the race, what is kept between frames, the frame.
struct Page {
  F1Race r;
  F1Weekend w;
  F1Director d;
  F1PageState ps;
  F1PageIn in;
  F1Frame f;
  uint16_t px[128 * 128]{};

  Page(int width, int height, uint8_t cars) {
    f.w = width;
    f.h = height;
    f.px = px;
    f1_begin(r, 1, F1Kind::RACE);
    r.state = F1State::IN;
    r.flag = F1Flag::GREEN;
    r.lap = 10;
    r.lap_ms = 1000;
    r.lap_len_ms = 90000;
    r.n = cars;
    for (uint8_t i = 0; i < cars; i++) {
      F1Car &c = r.car[i];
      c.id = 100 + i;
      c.order = c.place = i + 1;
      c.rgb = 0x400000u + i * 0x000808u;  // a colour of its own in RGB565 too
      c.gap_ms = -1;
      c.laps = 9;
      c.stat_ms = 1000;
      snprintf(c.code, sizeof(c.code), "C%02u", (unsigned) i);
    }
    snprintf(w.name, sizeof(w.name), "QATAR GRAND PRIX");
    d.scene = F1Scene::TRACK;
    in.race = &r;
    in.weekend = &w;
    in.dir = &d;
    in.outline = f1_generic_outline();
    in.live = true;
    in.session = "RACE";
    in.now_ms = 31000;
  }
  F1Screen draw() { return f1_page_draw(f, in, ps); }
  // This look from now, as if its turn had just come
  void look(F1Look l) {
    ps.look = (uint8_t) l;
    ps.look_ms = in.now_ms;
  }
  const F1Text *text(const char *s) const {
    for (uint8_t i = 0; i < f.nt; i++)
      if (strcmp(f.t[i].s, s) == 0)
        return &f.t[i];
    return nullptr;
  }
  bool has(const char *s) const { return text(s) != nullptr; }
  uint32_t rgb(const char *s) const { return has(s) ? text(s)->rgb : 0xFFFFFFFFu; }
  // Every text on the screen, none over another
  bool tidy() const {
    for (uint8_t i = 0; i < f.nt; i++) {
      const F1Text &t = f.t[i];
      const int tw = f1_text_w(t.s, t.font), th = f1_cell_h(t.font);
      bool ok = t.x >= 0 && t.y >= 0 && t.x + tw <= f.w && t.y + th <= f.h;
      for (uint8_t j = 0; j < i && ok; j++) {
        const F1Text &u = f.t[j];
        ok = t.x + tw <= u.x || u.x + f1_text_w(u.s, u.font) <= t.x || t.y + th <= u.y ||
             u.y + f1_cell_h(u.font) <= t.y;
      }
      if (!ok) {
        printf("  %dx%d: \"%s\" at %d,%d is off the screen or over another text\n", f.w, f.h, t.s, t.x, t.y);
        return false;
      }
    }
    return true;
  }
};

static const int kSizes[2][2] = {{128, 128}, {256, 64}};

static void gaps(F1Race &r, std::initializer_list<int32_t> ms) {
  uint8_t i = 1;
  for (int32_t g : ms)
    r.car[i++].gap_ms = g;
}

static void test_sizes() {
  F1Frame f;
  const int kSmall[2][2] = {{64, 64}, {128, 64}};
  for (auto &s : kSmall) {
    f.w = s[0];
    f.h = s[1];
    CHECK(!f1_big(f));
    // One and two modules get racing_page.h's frame, pixel for pixel
    Page a(s[0], s[1], 8), b(s[0], s[1], 8);
    for (uint8_t sc = 0; sc <= (uint8_t) F1Scene::COUNT; sc++) {
      a.d.scene = b.d.scene = (F1Scene) sc;
      CHECK(a.draw() == f1_draw(b.f, b.in, b.ps));
      CHECK(memcmp(a.px, b.px, sizeof(a.px)) == 0);
      CHECK_EQ((int) a.f.nt, (int) b.f.nt);
      for (uint8_t i = 0; i < a.f.nt; i++)
        CHECK_STR(a.f.t[i].s, b.f.t[i].s);
    }
  }
  for (auto &s : kSizes) {
    f.w = s[0];
    f.h = s[1];
    CHECK(f1_big(f));
  }
}

static void test_names() {
  auto name = [](const char *gp, int most) {
    char t[32];
    espn::detail::f1_gp_short(t, sizeof(t), gp, most);
    return std::string(t);
  };
  CHECK_STR(name("SAUDI ARABIAN GRAND PRIX", 16), "SAUDI ARABIAN GP");
  CHECK_STR(name("SAUDI ARABIAN GRAND PRIX", 15), "SAUDI ARABIAN");
  CHECK_STR(name("SAUDI ARABIAN GRAND PRIX", 12), "SAUDI");
  CHECK_STR(name("SAUDI ARABIAN GRAND PRIX", 4), "");
  CHECK_STR(name("BARCELONA-CATALUNYA GRAND P", 12), "BARCELONA");  // cut to fit its field
  CHECK_STR(name("", 12), "");

  for (auto &s : kSizes) {
    Page p(s[0], s[1], 4);
    strcpy(p.w.name, "BARCELONA-CATALUNYA GP");
    const bool square = s[1] == 128;
    const char *header = square ? "BARCELONA-CATALUNYA" : "BARCELONA-CATALUNYA GP";
    CHECK(p.draw() == F1Screen::SCENE);
    CHECK(p.has(header) && p.tidy());
    if (square) {
      p.look(F1Look::TOWER);
      CHECK(p.draw() == F1Screen::SCENE);
      CHECK(p.has(header) && p.tidy());
    }
    p.d.scene = F1Scene::COUNT;
    CHECK(p.draw() == F1Screen::ORDER);
    CHECK(p.has(header) && p.tidy());
  }
}

// The scenes don't take turns: the track while the race runs, then the order.
static void test_director() {
  Page p(128, 128, 4);
  gaps(p.r, {2000, 3500, 10000});
  F1Director d;
  for (uint32_t now = 1000; now < 200000; now += 5000) {
    f1_direct(d, p.r, f1_big_scenes(p.r), true, 1, now);
    CHECK(d.scene == F1Scene::TRACK);
  }
  p.r.flag = F1Flag::CHECKER;
  f1_direct(d, p.r, f1_big_scenes(p.r), true, 1, 200000);
  CHECK(d.scene == F1Scene::COUNT);
  p.d = d;
  CHECK(p.draw() == F1Screen::ORDER);
  CHECK(p.has("FINISH"));
}

// The line about the followed driver: the gap to the car ahead, and whether
// the last lap took 0.1 s or more off it.
static void test_line() {
  for (auto &s : kSizes) {
    Page p(s[0], s[1], 4);
    const bool square = s[1] == 128;
    gaps(p.r, {2000, 3500, 10000});
    p.in.follow = 2;
    CHECK(p.draw() == F1Screen::SCENE);
    CHECK(p.tidy());
    CHECK(p.has("L10"));
    CHECK(p.has("QATAR GP"));
    CHECK(p.has("P3 C02"));
    CHECK_EQ(p.rgb("+1.50"), kF1White);
    CHECK(p.has("behind C01"));
    CHECK_EQ(p.has("+6.5"), square);  // the car behind, where there is room
    // A lap later, 0.1 s nearer
    p.r.lap = 11;
    p.r.car[2].gap_ms = 3400;
    p.draw();
    CHECK_EQ(p.rgb("+1.40"), kF1Green);
    CHECK(p.has("closing on C01"));
    // The words keep to the lap: a read in the middle of it moves the gap only
    p.r.car[2].gap_ms = 3450;
    p.draw();
    CHECK(p.has("+1.45") && p.has("closing on C01"));
    // The next lap took 0.05 s: not closing
    p.r.lap = 12;
    p.r.car[2].gap_ms = 3350;
    p.draw();
    CHECK_EQ(p.rgb("+1.35"), kF1White);
    CHECK(p.has("behind C01"));
    // Two laps at once (the page was away): 0.2 s over both says nothing of
    // the last one
    p.r.lap = 14;
    p.r.car[2].gap_ms = 3150;
    p.draw();
    CHECK(p.has("+1.15") && p.has("behind C01"));
    p.r.lap = 15;
    p.r.car[2].gap_ms = 3050;
    p.draw();
    CHECK(p.has("+1.05") && p.has("closing on C01"));
    // Another driver followed starts over, however much smaller the gap is
    p.in.follow = 1;
    p.r.lap = 16;
    p.r.car[1].gap_ms = 300;
    p.draw();
    CHECK(p.has("P2 C01") && p.has("+0.30") && p.has("behind C00"));
  }
}

static void test_line_without_gaps() {
  for (auto &s : kSizes) {
    // Nobody followed: the leader, with and without the second car's gap
    Page p(s[0], s[1], 4);
    p.draw();
    CHECK(p.has("P1 C00") && p.has("leads"));
    gaps(p.r, {2000, 3500, 10000});
    p.draw();
    CHECK(p.has("leads C01 by 2.00"));
    // No gap read for the car ahead: the words, no number
    p.in.follow = 2;
    p.r.car[1].gap_ms = p.r.car[2].gap_ms = -1;
    p.draw();
    CHECK(p.has("P3 C02") && p.has("behind C01"));
    for (uint8_t i = 0; i < p.f.nt; i++)
      CHECK(p.f.t[i].font != F1Font::F12 || p.f.t[i].s[0] != '+');
    // Out of the race: no place and no gap
    p.r.car[2].out = true;
    p.draw();
    CHECK(p.has("C02"));
    CHECK_EQ(p.rgb("OUT"), kF1Red);
    CHECK(!p.has("P3 C02") && !p.has("behind C01"));
    CHECK(p.tidy());
    // The last car has nobody behind it, and a field of one nobody at all
    p.in.follow = 3;
    p.draw();
    CHECK(p.has("P4 C03") && p.tidy());
    p.in.follow = -1;
    p.r.n = 1;
    p.draw();
    CHECK(p.has("P1 C00") && p.has("leads") && p.tidy());
  }
}

// A lapped car has no gap to the leader, so none to the car ahead: the line
// says the laps it is down, never as a gap to the car ahead.
static void test_line_lapped() {
  for (auto &s : kSizes) {
    auto number = [](const Page &p) {
      for (uint8_t i = 0; i < p.f.nt; i++)
        if (p.f.t[i].font == F1Font::F12 && p.f.t[i].s[0] == '+')
          return true;
      return false;
    };
    // The car ahead on the lead lap
    Page p(s[0], s[1], 5);
    gaps(p.r, {2000, 80000, -1, -1});
    // Laps down as the cars' own reads left them (f1_apply_stat)
    p.r.car[3].laps = 8;
    p.r.car[3].down = 1;
    p.r.car[4].laps = 7;
    p.r.car[4].down = 2;
    p.in.follow = 3;
    p.draw();
    CHECK(p.has("P4 C03") && p.has("1 lap down"));
    CHECK(!number(p) && !p.has("behind C02") && p.tidy());
    // The car ahead lapped too
    p.in.follow = 4;
    p.draw();
    CHECK(p.has("P5 C04") && p.has("2 laps down"));
    CHECK(!number(p) && !p.has("behind C03") && p.tidy());
    p.r.car[4].laps = 8;
    p.r.car[4].down = 1;
    p.draw();
    CHECK(p.has("1 lap down") && !number(p));
    // On the lead lap, with a lapped car behind
    p.in.follow = 2;
    p.draw();
    CHECK(p.has("P3 C02") && p.has("+78.0") && p.has("behind C01") && p.tidy());
  }
}

// Four in a row: 10 s across the ribbon's 146 px, the leader at x 250.
static void test_ribbon() {
  Page p(256, 64, 5);
  gaps(p.r, {2000, 3500, 10000, 12000});
  p.r.car[4].out = true;
  p.r.car[4].gap_ms = -1;
  p.draw();
  const int kAt[4] = {250, 221, 199, 104};  // 250 - 146 * gap / 10 s
  for (int i = 0; i < 4; i++)
    CHECK_EQ(p.px[30 * 256 + kAt[i]], f1_565(p.r.car[i].rgb));
  // The car that is out isn't on it: nothing but the line between the others
  for (int x = 100; x < 255; x++) {
    bool car = false;
    for (int at : kAt)
      car = car || (x >= at - 1 && x <= at + 1);
    if (!car)
      CHECK_EQ(p.px[30 * 256 + x], f1_565(kF1Dim));
  }
}

static void test_order() {
  for (auto &s : kSizes) {
    Page p(s[0], s[1], 20);
    for (uint8_t i = 1; i < 20; i++)
      p.r.car[i].gap_ms = i * 5500;
    p.r.car[5].out = true;
    p.d.scene = F1Scene::COUNT;
    p.in.follow = 14;
    CHECK(p.draw() == F1Screen::ORDER);
    CHECK(p.tidy());
    CHECK(p.f.nt < kF1Texts);  // none left off for want of room
    // The top eleven, then the followed driver in the last row
    CHECK(p.has("1") && p.has("C00") && p.has("LEADER"));
    CHECK(p.has("11") && p.has("C10") && p.has("+55.000"));
    CHECK(p.has("OUT"));
    CHECK(!p.has("C11"));
    CHECK(p.has("15") && p.has("+77.000"));
    CHECK_EQ(p.rgb("C14"), kF1Yellow);
    // Followed inside the twelve: no row moves
    p.in.follow = 11;
    p.draw();
    CHECK(p.has("12") && !p.has("C14"));
    CHECK_EQ(p.rgb("C11"), kF1Yellow);
    // A short field
    p.in.follow = -1;
    p.r.n = 2;
    p.draw();
    CHECK(p.has("C01") && !p.has("C02"));
  }
}

// Every circuit, all the way round, with the followed driver anywhere: the
// map stays in its box and the codes beside the dots stay clear of the rest.
static void test_circuits() {
  static const uint32_t kIds[] = {601, 619,  618, 603, 4069, 4243, 608, 606, 5826, 779, 611,  616, 613, 1102,
                                  615, 605,  607, 602, 740,  609,  782, 617, 4250, 4211, 744, 1125, 614};
  int drawn = 0;
  for (auto &s : kSizes)
    for (uint32_t id : kIds) {
      Page p(s[0], s[1], 20);
      for (uint8_t i = 1; i < 20; i++)
        p.r.car[i].gap_ms = i * i * 220;
      p.in.outline = f1_circuit_outline(id);
      for (int k = 0; k < 40; k++) {
        p.in.follow = k % 20;
        p.in.now_ms = 1000 + k * 2200;
        // The tower: its map between its rules, over its battle
        p.look(F1Look::TOWER);
        p.draw();
        CHECK(p.tidy());
        bool boxed = true;
        if (s[1] == 128) {
          for (int x = 56; x < 128; x++)
            boxed = boxed && p.px[78 * 128 + x] == 0;
          for (int y = 12; y < 80; y++)
            boxed = boxed && p.px[y * 128 + 57] == 0;
        } else {
          for (int y = 0; y < 64; y++)
            boxed = boxed && p.px[y * 256 + 118] == 0 && p.px[y * 256 + 183] == 0;
        }
        CHECK(boxed);
        p.look(F1Look::TRACK);
        p.draw();
        drawn++;
        CHECK(p.tidy());
        // Nothing of the map reaches the rule over the driver line, or the
        // ribbon's side
        bool clear = true;
        if (s[1] == 128)
          for (int x = 0; x < 128; x++)
            clear = clear && p.px[102 * 128 + x] == 0;
        else
          for (int y = 0; y < 64; y++)
            clear = clear && p.px[y * 256 + 97] == 0;
        CHECK(clear);
      }
    }
  CHECK_EQ(drawn, 2 * 27 * 40);
}

// The looks take turns, the big track first, and neither leaves anything of
// its map on the other's.
static void test_turns() {
  for (auto &s : kSizes) {
    Page p(s[0], s[1], 12);
    gaps(p.r, {840, 4200, 6900, 11500, 14000, 21300, 30200, 33800, 41000, 44500, 47900});
    p.in.now_ms = 50000;
    p.draw();
    CHECK(!p.has("BATTLE FOR P1"));
    p.in.now_ms = 50000 + 23999;
    p.draw();
    CHECK(!p.has("BATTLE FOR P1"));
    p.in.now_ms = 50000 + 24000;
    p.draw();
    CHECK(p.has("BATTLE FOR P1"));
    for (const F1Glide &g : p.ps.car)
      CHECK(g.nt <= 1);  // the trails start over on the new map
    p.in.now_ms = 50000 + 48000;
    p.draw();
    CHECK(!p.has("BATTLE FOR P1"));
  }
}

// The owner's Look: one look all race, whatever the clock; 0 takes turns,
// and a number this firmware doesn't know does too.
static void test_look_pick() {
  CHECK_EQ((int) f1_look_from_stored(0), 0);
  CHECK_EQ((int) f1_look_from_stored(2), 2);
  CHECK_EQ((int) f1_look_from_stored(3), 0);
  CHECK_EQ((int) f1_look_from_stored(255), 0);
  for (auto &s : kSizes) {
    Page p(s[0], s[1], 12);
    gaps(p.r, {840, 4200, 6900, 11500, 14000, 21300, 30200, 33800, 41000, 44500, 47900});
    p.in.look = 2;
    for (uint32_t t : {50000u, 50000u + 24000u, 50000u + 48000u, 50000u + 600000u}) {
      p.in.now_ms = t;
      CHECK(p.draw() == F1Screen::SCENE);
      CHECK(p.has("BATTLE FOR P1"));
    }
    p.in.look = 1;
    for (uint32_t t : {50000u + 624000u, 50000u + 648000u}) {
      p.in.now_ms = t;
      p.draw();
      CHECK(!p.has("BATTLE FOR P1"));
    }
    // Back to turns: the look that was up has a whole turn, then the other
    p.in.now_ms = 50000 + 700000;
    p.draw();
    p.in.look = 0;
    p.in.now_ms += 1000;
    p.draw();
    CHECK(!p.has("BATTLE FOR P1"));
    p.in.now_ms += 22999;
    p.draw();
    CHECK(!p.has("BATTLE FOR P1"));
    p.in.now_ms += 1;
    p.draw();
    CHECK(p.has("BATTLE FOR P1"));
    // And from the tower the same way
    p.in.look = 2;
    p.draw();
    p.in.look = 0;
    p.in.now_ms += 23999;
    p.draw();
    CHECK(p.has("BATTLE FOR P1"));
    p.in.now_ms += 1;
    p.draw();
    CHECK(!p.has("BATTLE FOR P1"));
    // Moments and the running order don't change with the look
    p.in.look = 2;
    p.d.scene = F1Scene::COUNT;
    CHECK(p.draw() == F1Screen::ORDER);
  }
}

// A lapped car's row says how many laps down in place of a gap.
static void test_tower_lapped() {
  for (auto &s : kSizes) {
    Page p(s[0], s[1], 6);
    p.look(F1Look::TOWER);
    gaps(p.r, {840, 4200, 6900, -1, -1});
    p.r.car[4].laps = 8;
    p.r.car[4].down = 1;
    p.r.car[5].laps = 7;
    p.r.car[5].down = 2;
    p.draw();
    CHECK(p.has("+1L") && p.has("+2L"));
    CHECK(p.tidy());
  }
}

// "Closing on" comes from each lap's first gap, read while the tower is up
// too: the big track's line after the tower's turn knows the lap that went by.
static void test_trend_under_tower() {
  for (auto &s : kSizes) {
    Page p(s[0], s[1], 4);
    gaps(p.r, {2000, 3500, 10000});
    p.in.follow = 2;
    p.in.now_ms = 50000;
    p.draw();
    CHECK(p.has("behind C01"));
    // The tower's turn; the next lap starts 0.1 s nearer while it's up
    p.in.now_ms = 50000 + 24000;
    p.r.lap = 11;
    p.r.car[2].gap_ms = 3400;
    p.draw();
    CHECK(p.has("BATTLE FOR P2"));
    // The big track again, later in that lap
    p.in.now_ms = 50000 + 48000;
    p.r.car[2].gap_ms = 3450;
    p.draw();
    CHECK(!p.has("BATTLE FOR P2"));
    CHECK(p.has("+1.45") && p.has("closing on C01"));
  }
}

static void test_tower() {
  for (auto &s : kSizes) {
    Page p(s[0], s[1], 12);
    p.look(F1Look::TOWER);
    gaps(p.r, {840, 4200, 6900, 11500, 14000, 21300, 30200, 99949, 104000, 110000, 120000});
    CHECK(p.draw() == F1Screen::SCENE);
    CHECK(p.tidy());
    // The top ten, the leader with no gap, one decimal until 100 s
    CHECK(p.has("C00") && p.has("C09") && !p.has("C10"));
    CHECK(p.has("0.8") && p.has("4.2") && p.has("99.9") && p.has("104"));
    CHECK(!p.has("0.0"));
    // The battle: second on first, inside a second
    CHECK(p.has("BATTLE FOR P1"));
    CHECK_EQ(p.rgb("0.84"), kF1Green);
    // From twelfth, the followed driver takes the last row with their own place
    p.in.follow = 11;
    p.draw();
    CHECK(p.tidy());
    CHECK_EQ(p.rgb("C11"), kF1Yellow);
    CHECK(p.has("12") && p.has("120") && !p.has("C09") && p.has("C08"));
    // In the top ten they are marked where they run
    p.in.follow = 4;
    p.draw();
    CHECK_EQ(p.rgb("C04"), kF1Yellow);
    CHECK(p.has("C09") && !p.has("C11"));
    // Out: the word, in place of the gap
    p.r.car[6].out = true;
    p.draw();
    CHECK_EQ(p.rgb("OUT"), kF1Red);
    CHECK(!p.has("21.3"));
    CHECK(p.tidy());
  }
}

// Nobody close, no gaps read, and a short field: still a whole screen.
static void test_tower_without_gaps() {
  for (auto &s : kSizes)
    for (uint8_t n : {(uint8_t) 1, (uint8_t) 3, (uint8_t) 20}) {
      Page p(s[0], s[1], n);
      p.look(F1Look::TOWER);
      CHECK(p.draw() == F1Screen::SCENE);
      CHECK(p.tidy());
      CHECK(p.has("C00") && p.has("NO BATTLE"));
    }
}

// A car right behind another keeps its whole dot: the trail of the car ahead
// goes under it.
static void test_trails() {
  for (auto &s : kSizes) {
    Page p(s[0], s[1], 8);
    int dots = 0;
    for (int k = 0; k < 400; k++) {
      p.in.now_ms = 1000 + k * 200;
      for (uint8_t i = 1; i < 8; i++)
        p.r.car[i].gap_ms = i * 1500;
      p.draw();
      for (uint8_t i = 1; i < 8; i++) {
        // The dot's middle is its own colour, or another dot's on top of it;
        // a trail's is dimmed, and no car's full colour
        const F1Glide &g = p.ps.car[i];
        int x, y;
        p.ps.fit.at(g.frac, x, y);
        const uint16_t at = p.px[(y + g.dy) * s[0] + x + g.dx];
        bool whole = at == f1_565(kF1Gold);  // the leader's outline
        for (uint8_t j = 0; j < 8; j++)
          whole = whole || at == f1_565(p.r.car[j].rgb);
        CHECK(whole);
        dots++;
      }
    }
    CHECK_EQ(dots, 2800);
  }
}

// The codes on the square's map stay off the other cars where there is a
// clear corner, and don't hop between corners from frame to frame.
static void test_tags() {
  Page p(128, 128, 2);
  gaps(p.r, {30000});
  p.in.follow = 1;
  int hops = 0, frames = 0;
  uint8_t was = 0;
  for (int k = 0; k < 440; k++) {  // a lap at the page's 200 ms
    p.in.now_ms = 1000 + k * 200;
    p.look(F1Look::TRACK);
    p.draw();
    CHECK(p.has("C00") && p.has("C01"));
    hops += k > 0 && p.ps.tag[1] != was;
    was = p.ps.tag[1];
    frames++;
  }
  CHECK_EQ(frames, 440);
  printf("tags: the leader's code changed corners %d times in a lap\n", hops);
  CHECK(hops <= 16);
  // Cars packed where the code would go: it takes another corner
  Page q(128, 128, 2);
  q.draw();
  const F1Text *t = q.text("C00");
  CHECK(t != nullptr);
  if (t == nullptr)
    return;
  int x, y;
  q.ps.fit.at(q.ps.car[0].frac, x, y);
  espn::detail::F1Named named[2];
  named[1].on = true;
  named[1].x = (int16_t) x;
  named[1].y = (int16_t) y;
  const int tx = t->x, ty = t->y;
  f1_rect(q.f, tx, ty, tx + 14, ty + 7, 0xFF0000);
  q.f.nt = 0;
  espn::detail::f1_big_tags(q.f, q.in, q.ps, named, 11, 101);
  CHECK(q.has("C00"));
  CHECK(q.f.t[0].x != tx || q.f.t[0].y != ty);
}

// The arrow after the battle's gap: only once the car behind has taken 0.05 s
// a lap off it, and clear of the gap's digits.
static void test_battle_arrow() {
  for (auto &s : kSizes) {
    Page p(s[0], s[1], 5);
    p.look(F1Look::TOWER);
    // The battle's own pixels in the gap's rows: text isn't in px
    auto arrow = [&p](const char *gap) {
      const F1Text *t = p.text(gap);
      if (t == nullptr)
        return -1;
      int n = 0;
      const int end = t->x + f1_text_w(t->s, t->font);
      for (int y = t->y; y < t->y + f1_cell_h(t->font); y++)
        for (int x = t->x; x < p.f.w; x++)
          if (p.px[y * p.f.w + x] == f1_565(t->rgb))
            n += x >= end ? 1 : 1000;
      return n;
    };
    gaps(p.r, {1840, 9000, 15000, 21000});
    p.draw();
    CHECK(p.has("BATTLE FOR P1"));
    CHECK_EQ(arrow("1.84"), 0);
    // A lap on, 0.04 s closer: not yet
    p.r.lap = 11;
    p.r.car[1].gap_ms = 1800;
    p.draw();
    CHECK_EQ(arrow("1.80"), 0);
    // Two laps on, 0.10 s closer: columns of 11, 9, 7, 5, 3 and 1
    p.r.lap = 12;
    p.r.car[1].gap_ms = 1740;
    p.draw();
    CHECK_EQ(arrow("1.74"), 36);
    CHECK(p.tidy());
    // Dropping back: gone
    p.r.lap = 13;
    p.r.car[1].gap_ms = 2300;
    p.draw();
    CHECK_EQ(arrow("2.30"), 0);
  }
}

static void test_caution() {
  for (auto &s : kSizes) {
    Page p(s[0], s[1], 4);
    p.draw();
    const int last = s[0] * s[1] - 1;
    CHECK(p.px[0] == 0 && p.px[last] == 0);
    p.r.flag = F1Flag::SC;
    p.draw();
    CHECK(p.has("SC"));
    CHECK(p.px[0] == f1_565(kF1Yellow) && p.px[last] == f1_565(kF1Yellow));
    p.look(F1Look::TOWER);
    p.draw();
    CHECK(p.has("SC"));
    CHECK(p.px[0] == f1_565(kF1Yellow) && p.px[last] == f1_565(kF1Yellow));
  }
}

// A message longer than one label holds is wrapped, not cut.
static void test_words() {
  for (auto &s : kSizes) {
    Page p(s[0], s[1], 4);
    p.in.msg_title = "F1";
    p.in.msg_sub = "No race data right now, trying again";
    CHECK(p.draw() == F1Screen::MESSAGE);
    CHECK(p.tidy());
    std::string all;
    for (uint8_t i = 1; i < p.f.nt; i++)
      all += (i > 1 ? " " : "") + std::string(p.f.t[i].s);
    CHECK_STR(all, "No race data right now, trying again");
    // The one Grand Prix whose name is cut in its field, and one that fits
    p.in = F1PageIn{};
    p.in.next_title = "BARCELONA-CATALUNYA GRAND P";
    p.draw();
    CHECK(p.has(s[1] == 128 ? "BARCELONA" : "BARCELONA-CATALUNYA GP") && p.tidy());
    p.in.next_title = "SAUDI ARABIAN GRAND PRIX";
    p.draw();
    CHECK(s[1] == 128 ? p.has("SAUDI ARABIAN") && p.has("GRAND PRIX") : p.has("SAUDI ARABIAN GRAND PRIX"));
    // Nothing read yet: the next session's screen, even with no words for it
    p.in = F1PageIn{};
    CHECK(p.draw() == F1Screen::NEXT);
    CHECK(p.tidy());
  }
}

// Three modules in a row (192x64): the 128x64 page's pixels and words on
// the left, a timing tower of six beside it, the next six beside the order.
static const F1Text *tower_text(const Page &p, const char *s) {
  for (uint8_t i = 0; i < p.f.nt; i++)
    if (p.f.t[i].x >= 133 && strcmp(p.f.t[i].s, s) == 0)
      return &p.f.t[i];
  return nullptr;
}

// The safety car border's pixels down the right edge of a 192x64 page.
static int side_yellow(const Page &p) {
  int n = 0;
  for (int y = 0; y < 64; y++)
    n += p.px[y * 192 + 191] == f1_565(kF1Yellow);
  return n;
}

static void test_three_wide() {
  F1Frame probe;
  probe.w = 192;
  probe.h = 64;
  CHECK(!f1_big(probe));
  for (uint8_t sc = 0; sc <= (uint8_t) F1Scene::COUNT; sc++) {
    Page a(192, 64, 14), b(128, 64, 14);
    gaps(a.r, {800, 2400, 5100, 9000, 12300, 20000, 31000, 44000, 61000, 99000, 130000, 150000, 170000});
    gaps(b.r, {800, 2400, 5100, 9000, 12300, 20000, 31000, 44000, 61000, 99000, 130000, 150000, 170000});
    a.in.follow = b.in.follow = 2;
    a.d.scene = b.d.scene = (F1Scene) sc;
    const F1Screen s = a.draw();
    CHECK(s == f1_draw(b.f, b.in, b.ps));
    bool same = true;
    for (int y = 0; y < 64; y++)
      same = same && memcmp(&a.px[y * 192], &b.px[y * 128], 128 * sizeof(uint16_t)) == 0;
    CHECK(same);
    // Every 128x64 word in its place, then the tower's
    CHECK((int) a.f.nt > (int) b.f.nt);
    for (uint8_t i = 0; i < b.f.nt && i < a.f.nt; i++)
      CHECK(strcmp(a.f.t[i].s, b.f.t[i].s) == 0 && a.f.t[i].x == b.f.t[i].x && a.f.t[i].y == b.f.t[i].y);
    for (uint8_t i = b.f.nt; i < a.f.nt; i++)
      CHECK(a.f.t[i].x >= 133 && a.f.t[i].x + f1_text_w(a.f.t[i].s, a.f.t[i].font) <= 190);
    CHECK(a.px[30 * 192 + 129] == f1_565(kF1Dim));
    const bool order = s == F1Screen::ORDER;
    const char *first = order ? "C06" : "C00", *last = order ? "C11" : "C05";
    const F1Text *t0 = tower_text(a, first), *t5 = tower_text(a, last);
    CHECK(t0 != nullptr && t0->x == 148 && t0->y == (order ? 9 : 2));
    CHECK(t5 != nullptr && t5->y == (order ? 54 : 52));
    CHECK(a.tidy());

    for (F1Flag flag : {F1Flag::SC, F1Flag::VSC}) {
      a.r.flag = flag;
      CHECK(a.draw() == (sc == (uint8_t) F1Scene::COUNT ? F1Screen::ORDER : F1Screen::SCENE));
      const uint16_t yellow = f1_565(kF1Yellow);
      int top = 0, bottom = 0, left = 0, right = 0, inner = 0, divider = 0;
      for (int x = 0; x < 192; x++) {
        top += a.px[x] == yellow;
        bottom += a.px[63 * 192 + x] == yellow;
      }
      for (int y = 1; y < 63; y++) {
        left += a.px[y * 192] == yellow;
        right += a.px[y * 192 + 191] == yellow;
        inner += a.px[y * 192 + 127] == yellow;
        divider += a.px[y * 192 + 129] == f1_565(kF1Dim);
      }
      CHECK_EQ(top, 192);
      CHECK_EQ(bottom, 192);
      CHECK_EQ(left, 62);
      CHECK_EQ(right, 62);
      CHECK_EQ(inner, 0);
      CHECK_EQ(divider, 62);
      CHECK(tower_text(a, first) && tower_text(a, last));
      for (uint8_t i = 0; i < a.f.nt; i++) {
        const F1Text &t = a.f.t[i];
        if (t.x >= 133)
          CHECK(t.y >= 2 && t.y + f1_cell_h(t.font) <= 62 && t.x + f1_text_w(t.s, t.font) <= 190);
      }
    }
    a.r.flag = F1Flag::GREEN;
    a.draw();
    CHECK_EQ(side_yellow(a), 0);
  }
  // Your driver gains or loses a place: the two pixel flash goes around all
  // three panels, not around the scene's two: the top two rows and the
  // bottom two in full (2 x 192), two columns down each side (2 x 64), and
  // none at the scene's own right edge. No flag, so no flag box in its colours.
  for (int gain = 0; gain <= 1; gain++) {
    Page a(192, 64, 14);
    a.d.scene = F1Scene::DRIVER;
    a.in.follow = 2;
    a.r.flag = F1Flag::NONE;
    CHECK(a.draw() == F1Screen::SCENE);
    const uint16_t k = f1_565(gain ? kF1Green : kF1Red), yellow = f1_565(kF1Yellow);
    struct Edges {
      int top, bottom, left, right, inner, divider, outer_yellow;
    };
    auto edges = [&a, k, yellow]() {
      Edges e{};
      for (int x = 0; x < 192; x++) {
        e.top += (a.px[x] == k) + (a.px[192 + x] == k);
        e.bottom += (a.px[63 * 192 + x] == k) + (a.px[62 * 192 + x] == k);
        e.outer_yellow += (a.px[x] == yellow) + (a.px[63 * 192 + x] == yellow);
      }
      for (int y = 0; y < 64; y++) {
        e.left += (a.px[y * 192] == k) + (a.px[y * 192 + 1] == k);
        e.right += (a.px[y * 192 + 191] == k) + (a.px[y * 192 + 190] == k);
        if (y >= 2 && y < 62) {
          e.inner += (a.px[y * 192 + 127] == k) + (a.px[y * 192 + 126] == k);
          e.divider += a.px[y * 192 + 129] == f1_565(kF1Dim);
        }
      }
      return e;
    };
    Edges e = edges();
    CHECK_EQ(e.top + e.bottom + e.left + e.right, 0);
    // The car followed swaps with the one ahead (a gain) or behind (a loss)
    const int to = gain ? 1 : 3;
    std::swap(a.r.car[2], a.r.car[to]);
    a.in.follow = to;
    a.draw();
    e = edges();
    CHECK_EQ(e.top, 384);
    CHECK_EQ(e.bottom, 384);
    CHECK_EQ(e.left, 128);
    CHECK_EQ(e.right, 128);
    CHECK_EQ(e.inner, 0);
    CHECK_EQ(e.divider, 60);
    CHECK(a.has(gain ? "+1" : "-1"));
    CHECK(tower_text(a, "C00") && tower_text(a, "C05"));
    // Dark for the second half second, back for the third, gone after 3 s
    a.in.now_ms += 600;
    a.draw();
    e = edges();
    CHECK_EQ(e.top + e.bottom + e.left + e.right, 0);
    a.in.now_ms += 500;
    a.draw();
    e = edges();
    CHECK_EQ(e.top, 384);
    CHECK_EQ(e.right, 128);
    // Under a safety car the yellow line is outermost and the flash inside
    // it: 190 along the bottom, 62 down each side (the top has the SC box)
    a.r.flag = F1Flag::SC;
    a.draw();
    e = edges();
    CHECK_EQ(e.outer_yellow, 384);
    CHECK_EQ(side_yellow(a), 64);
    CHECK_EQ(e.bottom, 190);
    CHECK_EQ(e.left, 62);
    CHECK_EQ(e.right, 62);
    CHECK_EQ(e.inner, 0);
    a.r.flag = F1Flag::NONE;
    // A moment over Your driver while the flash is lit has none around it
    a.d.playing.kind = F1MomentKind::OVERTAKE;
    a.d.playing.a = a.r.car[2].id;
    a.d.playing.b = a.r.car[3].id;
    CHECK(a.draw() == F1Screen::MOMENT);
    e = edges();
    CHECK_EQ(e.top + e.bottom + e.left + e.right, 0);
    a.d.playing = F1Moment{};
    a.draw();
    e = edges();
    CHECK_EQ(e.top, 384);
    // Another scene in those 3 s has no flash, as on two panels
    a.d.scene = F1Scene::TRACK;
    a.draw();
    e = edges();
    CHECK_EQ(e.top + e.bottom + e.left + e.right, 0);
    a.d.scene = F1Scene::DRIVER;
    a.in.now_ms += 2000;
    a.draw();
    e = edges();
    CHECK_EQ(e.top + e.bottom + e.left + e.right, 0);
    // Two panels keep theirs
    Page b(128, 64, 14);
    b.d.scene = F1Scene::DRIVER;
    b.in.follow = 2;
    b.r.flag = F1Flag::NONE;
    b.draw();
    std::swap(b.r.car[2], b.r.car[to]);
    b.in.follow = to;
    b.draw();
    int top = 0, right = 0;
    for (int x = 0; x < 128; x++)
      top += (b.px[x] == k) + (b.px[128 + x] == k);
    for (int y = 0; y < 64; y++)
      right += (b.px[y * 128 + 127] == k) + (b.px[y * 128 + 126] == k);
    CHECK_EQ(top, 256);
    CHECK_EQ(right, 128);
  }

  // A moment under a safety car has no border at any size, this one included
  Page mo(192, 64, 14);
  mo.r.flag = F1Flag::SC;
  mo.d.playing.kind = F1MomentKind::OVERTAKE;
  mo.d.playing.a = mo.r.car[2].id;
  mo.d.playing.b = mo.r.car[3].id;
  CHECK(mo.draw() == F1Screen::MOMENT);
  CHECK_EQ(side_yellow(mo), 0);
  CHECK(mo.px[0] != f1_565(kF1Yellow));

  // The tower: place, colour bar, code (yours in yellow), gap in seconds
  Page p(192, 64, 14);
  gaps(p.r, {800, 2400, 5100, 9000, 12300, 20000});
  p.in.follow = 2;
  p.draw();
  CHECK(tower_text(p, "C02") != nullptr && tower_text(p, "C02")->rgb == kF1Yellow);
  CHECK(tower_text(p, "C01") != nullptr && tower_text(p, "C01")->rgb == kF1White);
  CHECK(tower_text(p, "0.8") && tower_text(p, "2.4") && tower_text(p, "12.3"));
  CHECK(tower_text(p, "12.3") && tower_text(p, "12.3")->x + f1_text_w("12.3", F1Font::F8) == 187);
  CHECK(p.px[3 * 192 + 145] == f1_565(p.r.car[0].rgb));

  // Your driver further back takes the order's last row, so the right
  // side starts at sixth
  Page o(192, 64, 14);
  o.in.follow = 9;
  o.d.scene = F1Scene::COUNT;
  CHECK(o.draw() == F1Screen::ORDER);
  CHECK(tower_text(o, "C05") != nullptr && tower_text(o, "C05")->x == 148 && tower_text(o, "C05")->y == 9);

  // Not racing: the words centre on the whole screen
  Page m(192, 64, 4);
  m.in.msg_title = "F1";
  m.in.msg_sub = "Loading the race weekend";
  CHECK(m.draw() == F1Screen::MESSAGE);
  CHECK(m.has("F1") && m.text("F1")->x + f1_text_w("F1", m.text("F1")->font) / 2 == 96);
  CHECK(m.tidy());
  Page n(192, 64, 4);
  n.in.live = false;
  n.in.next_what = "RACE";
  n.in.next_when = "SUN 10:00 AM";
  CHECK(n.draw() == F1Screen::NEXT);
  CHECK(n.has("NEXT") && n.text("NEXT")->x + f1_text_w("NEXT", F1Font::F8) / 2 == 96);
  CHECK(n.tidy());
}

// Three in a row reads every car, as the bigger screens do: the tower
// beside the race shows the top six's gaps also when the owner's scenes
// need only a few cars read, here Your driver alone with a driver in 15th.
// Each round reads what f1_pick_reads picks for the scenes gameday.cpp
// passes it, and every car read gets a gap of 1.1 s a place.
static void read_round(Page &p, uint8_t scenes, uint32_t now_ms) {
  uint32_t ids[kF1StatReads];
  const uint8_t n = f1_pick_reads(p.r, scenes, p.in.follow, now_ms, ids, kF1StatReads);
  for (uint8_t k = 0; k < n; k++) {
    const F1Car *c = f1_find(p.r, ids[k]);
    F1Stat st;
    st.place = c->order;
    st.laps = 9;
    st.gap_ms = c->order == 1 ? -1 : (int32_t) (c->order - 1) * 1100;
    f1_apply_stat(p.r, ids[k], st, now_ms);
  }
}

static void test_three_wide_reads() {
  F1Frame f;
  const int kEvery[5][3] = {{64, 64, 0}, {128, 64, 0}, {192, 64, 1}, {256, 64, 1}, {128, 128, 1}};
  for (auto &s : kEvery) {
    f.w = s[0];
    f.h = s[1];
    CHECK_EQ(f1_reads_every_car(f), s[2] == 1);
    CHECK_EQ(f1_tower_beside(f), s[0] == 192);
  }
  const uint8_t driver = 1 << (uint8_t) F1Scene::DRIVER;
  for (int every = 0; every < 2; every++) {
    Page p(192, 64, 20);
    for (uint8_t i = 0; i < p.r.n; i++)
      p.r.car[i].stat_ms = 0;  // nothing read yet
    p.in.follow = 14;
    p.d.scene = F1Scene::DRIVER;
    // every = 0 is the scenes the owner picked, as before the fix
    const uint8_t scenes = every ? (f1_reads_every_car(p.f) ? kF1AllScenes : driver) : driver;
    read_round(p, scenes, 2000);
    p.in.now_ms = 3000;
    CHECK(p.draw() == F1Screen::SCENE);
    // Your driver and the cars either side are read either way
    CHECK(f1_gap(p.r, 14) == 14 * 1100 && f1_gap(p.r, 13) == 13 * 1100 && f1_gap(p.r, 15) == 15 * 1100);
    // The tower's six: the leader, then 1.1 s a place
    CHECK(tower_text(p, "C00") != nullptr && tower_text(p, "C05") != nullptr);
    const char *gap[5] = {"1.1", "2.2", "3.3", "4.4", "5.5"};
    for (const char *g : gap) {
      if (every)
        CHECK(tower_text(p, g) != nullptr);
      else
        CHECK(tower_text(p, g) == nullptr);
    }
  }
}

int main() {
  test_sizes();
  test_names();
  test_director();
  test_line();
  test_line_without_gaps();
  test_line_lapped();
  test_ribbon();
  test_order();
  test_circuits();
  test_turns();
  test_tower();
  test_look_pick();
  test_tower_lapped();
  test_trend_under_tower();
  test_tower_without_gaps();
  test_trails();
  test_tags();
  test_battle_arrow();
  test_caution();
  test_words();
  test_three_wide();
  test_three_wide_reads();
  printf("test_racing_big: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
