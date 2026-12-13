// Host tests for the golf moment films: the pixel art (golf_sprites.h),
// each film's clock and geometry (golf_films.h) and their paint
// (golf_films_draw.h).
//
// Expected pixels come from the design mockup's ASCII art, copied into the
// comments beside each check, and the expected times and positions are
// worked out by hand from the numbers in the comments, not by calling the
// code under test.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "golf_films.h"
#include "golf_films_draw.h"
#include "golf_sprites.h"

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

// A w x h canvas inside a bigger buffer with a 40 px border all round, so
// a write outside the canvas would land in the border and show.
struct Guarded {
  static constexpr int kPad = 40;
  static constexpr uint16_t kBorder = 0xBEEF;
  int w, h, stride;
  std::vector<uint16_t> buf;
  RaceCanvas c;
  Guarded(int w_, int h_) : w(w_), h(h_), stride(w_ + 2 * kPad), buf((h_ + 2 * kPad) * (w_ + 2 * kPad), kBorder) {
    c = RaceCanvas{&buf[kPad * stride + kPad], w, h, stride};
    fill(0);
  }
  void fill(uint16_t v) {
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) c.px[y * stride + x] = v;
  }
  uint16_t at(int x, int y) const { return c.px[y * stride + x]; }
  bool border_clean() const {
    for (int y = 0; y < h + 2 * kPad; y++)
      for (int x = 0; x < stride; x++) {
        bool inside = y >= kPad && y < kPad + h && x >= kPad && x < kPad + w;
        if (!inside && buf[y * stride + x] != kBorder) return false;
      }
    return true;
  }
  int count_not(uint16_t v) const {
    int n = 0;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) n += at(x, y) != v;
    return n;
  }
};

static uint16_t c565(uint32_t rgb) { return race_565(rgb); }

// ---------------------------------------------------------------- sprites

static void test_body_art() {
  Sprite b = body_sprite();
  CHECK_EQ(b.w, 8);
  CHECK_EQ(b.h, 15);
  // Row 0 "..HHH...": cap from column 2 to 4.
  CHECK_EQ(sprite_index(b, 1, 0), 0);
  CHECK_EQ(sprite_index(b, 2, 0), kBodyCap);
  CHECK_EQ(sprite_index(b, 4, 0), kBodyCap);
  CHECK_EQ(sprite_index(b, 5, 0), 0);
  // Row 1 ".HHHHBB.": the brim at columns 5 and 6.
  CHECK_EQ(sprite_index(b, 4, 1), kBodyCap);
  CHECK_EQ(sprite_index(b, 5, 1), kBodyBrim);
  CHECK_EQ(sprite_index(b, 6, 1), kBodyBrim);
  CHECK_EQ(sprite_index(b, 7, 1), 0);
  // Row 2 "..SSS...", row 5 ".TTTTT..", row 10 "..P.P...".
  CHECK_EQ(sprite_index(b, 2, 2), kBodySkin);
  CHECK_EQ(sprite_index(b, 1, 5), kBodyShirt);
  CHECK_EQ(sprite_index(b, 2, 10), kBodyPants);
  CHECK_EQ(sprite_index(b, 3, 10), 0);
  // Row 14 "WW...WW.": shoes.
  CHECK_EQ(sprite_index(b, 0, 14), kBodyShoes);
  CHECK_EQ(sprite_index(b, 6, 14), kBodyShoes);
  CHECK_EQ(sprite_index(b, 3, 14), 0);
  // Column 7 is empty on every row.
  for (int y = 0; y < 15; y++) CHECK_EQ(sprite_index(b, 7, y), 0);
  // Outside the sprite is transparent.
  CHECK_EQ(sprite_index(b, -1, 0), 0);
  CHECK_EQ(sprite_index(b, 8, 0), 0);
  CHECK_EQ(sprite_index(b, 0, 15), 0);
  // The packing, 4 bits a pixel with the left one low: pixels 2 and 3 of
  // row 0 are both H (1), so byte 1 is 0x11; row 1's columns 4 and 5 are
  // H then B (2), byte 6 is 0x21.
  CHECK_EQ(kBodyPx[0], 0x00);
  CHECK_EQ(kBodyPx[1], 0x11);
  CHECK_EQ(kBodyPx[6], 0x21);
}

static void test_walk_bird_trophy_crown_art() {
  // Walk frame 0 row 5 "P....P..", frame 1 row 6 ".WW.WW..".
  CHECK_EQ(sprite_index(walk_sprite(0), 0, 5), 1);
  CHECK_EQ(sprite_index(walk_sprite(0), 1, 5), 0);
  CHECK_EQ(sprite_index(walk_sprite(1), 0, 6), 0);
  CHECK_EQ(sprite_index(walk_sprite(1), 1, 6), 2);
  // Bird frame 0: row 1 "W.........W", row 3 ".WWW.H.WWW.", row 4
  // "..WWWWWWWY.", row 6 ".....T....." (the tail, white like the head).
  Sprite b0 = bird_sprite(0);
  CHECK_EQ(sprite_index(b0, 0, 0), 0);
  CHECK_EQ(sprite_index(b0, 0, 1), 1);
  CHECK_EQ(sprite_index(b0, 10, 1), 1);
  CHECK_EQ(sprite_index(b0, 5, 3), 2);
  CHECK_EQ(sprite_index(b0, 4, 3), 0);
  CHECK_EQ(sprite_index(b0, 9, 4), 3);
  CHECK_EQ(sprite_index(b0, 5, 6), 2);
  // Frame 1: row 2 ".....H.....", row 3 "..WWWWWWWY.", row 6 "W.........W".
  Sprite b1 = bird_sprite(1);
  CHECK_EQ(sprite_index(b1, 5, 2), 2);
  CHECK_EQ(sprite_index(b1, 9, 3), 3);
  CHECK_EQ(sprite_index(b1, 0, 6), 1);
  CHECK_EQ(sprite_index(b1, 1, 6), 0);
  // Trophy: row 0 "G.GGGGG.G", row 1 "G.GYYYG.G", row 4 "....G....",
  // row 7 "..BBBBB..".
  Sprite t = trophy_sprite();
  CHECK_EQ(sprite_index(t, 0, 0), kTrophyGold);
  CHECK_EQ(sprite_index(t, 1, 0), 0);
  CHECK_EQ(sprite_index(t, 3, 1), kTrophyLight);
  CHECK_EQ(sprite_index(t, 4, 4), kTrophyGold);
  CHECK_EQ(sprite_index(t, 3, 4), 0);
  CHECK_EQ(sprite_index(t, 2, 7), kTrophyBase);
  CHECK_EQ(sprite_index(t, 8, 8), 0);
  // Crown: "G.G.G", "GGGGG", "GYGYG".
  Sprite cr = crown_sprite();
  CHECK_EQ(sprite_index(cr, 0, 0), 1);
  CHECK_EQ(sprite_index(cr, 1, 0), 0);
  CHECK_EQ(sprite_index(cr, 1, 1), 1);
  CHECK_EQ(sprite_index(cr, 1, 2), 2);
  CHECK_EQ(sprite_index(cr, 2, 2), 1);
  // 60 bytes of body at 4 bits, then 2 bits a pixel: 2 x 14 for the legs
  // (56 px), 2 x 20 for the bird (77 px), 21 for the trophy (81 px), 4 for
  // the crown (15 px).
  CHECK_EQ(sizeof(kBodyPx), 60u);
  CHECK_EQ(sizeof(kWalkPx), 28u);
  CHECK_EQ(sizeof(kBirdPx), 40u);
  CHECK_EQ(sizeof(kTrophyPx), 21u);
  CHECK_EQ(sizeof(kCrownPx), 4u);
  CHECK_EQ(kSpriteArtBytes, 153u);
}

static void test_body_paint() {
  Guarded g(64, 64);
  // Feet on row 40, left edge 10: the head's top is 40 - 15 + 1 = 26.
  int top = draw_body(g.c, 10, 40, 0xFF7800, 1);
  CHECK_EQ(top, 26);
  CHECK_EQ(g.at(12, 26), c565(0xFF7800));  // cap, the shirt's colour
  // The brim at 70%: (255, 120, 0) to (178, 84, 0).
  CHECK_EQ(g.at(15, 27), c565(0xB25400));
  CHECK_EQ(g.at(12, 28), c565(kSkin));
  CHECK_EQ(g.at(10, 40), c565(kShoes));
  CHECK_EQ(g.at(13, 36), 0);  // row 10 "..P.P...", column 3
  CHECK_EQ(g.at(12, 36), c565(kPants));
  // At scale 2, feet on 63: top 34, art pixel (2, 0) is the block 4..5 x
  // 34..35.
  Guarded s(64, 64);
  CHECK_EQ(draw_body(s.c, 0, 63, 0x00C8FF, 2), 34);
  CHECK_EQ(s.at(4, 34), c565(0x00C8FF));
  CHECK_EQ(s.at(5, 35), c565(0x00C8FF));
  CHECK_EQ(s.at(3, 34), 0);
  CHECK_EQ(s.at(0, 62), c565(kShoes));
}

static void test_poses() {
  // Standing, x 10, feet on 40: shoulders at (12, 31) and (15, 31), arms
  // 4 px down, the left one out a pixel: (13, 35) and (15, 35) are skin,
  // over the pants.
  Guarded g(64, 64);
  draw_posed(g.c, 10, 40, 0xFF7800, Pose::kStand, 0.0f);
  CHECK_EQ(g.at(12, 31), c565(kSkin));
  CHECK_EQ(g.at(13, 35), c565(kSkin));
  CHECK_EQ(g.at(15, 35), c565(kSkin));
  // Arms up at t 0 (no wave): the left hand at (10, 27), the right at
  // (17, 27) and the club from there to (20, 20).
  Guarded u(64, 64);
  draw_posed(u.c, 10, 40, 0xFF7800, Pose::kArmsUp, 0.0f);
  CHECK_EQ(u.at(10, 27), c565(kSkin));
  CHECK_EQ(u.at(17, 27), c565(kClub));  // the club starts on the hand
  CHECK_EQ(u.at(16, 29), c565(kSkin));
  CHECK_EQ(u.at(20, 20), c565(kClub));
  CHECK_EQ(u.at(13, 36), 0);
  // Walking at t 0 swaps in frame 0's legs: row 13 of the body is the
  // legs' row 5 "P....P..": (10, 39) pants, where standing has none.
  Guarded w(64, 64);
  draw_posed(w.c, 10, 40, 0xFF7800, Pose::kWalk, 0.0f);
  CHECK_EQ(w.at(10, 39), c565(kPants));
  CHECK_EQ(g.at(10, 39), 0);
  // At t 1/6 s it is frame 1: row 14 ".WW.WW..", shoes at (11, 40).
  Guarded w1(64, 64);
  draw_posed(w1.c, 10, 40, 0xFF7800, Pose::kWalk, 0.17f);
  CHECK_EQ(w1.at(11, 40), c565(kShoes));
  CHECK_EQ(w1.at(10, 40), 0);
}

static void test_swing() {
  // The swing's angle: still at address (78) to 12%, at the top (215) at
  // 50%, back at address on impact (62%), the finish (-115) from 82%.
  CHECK_NEAR(swing_angle(0.0f), 78.0);
  CHECK_NEAR(swing_angle(0.1f), 78.0);
  CHECK_NEAR(swing_angle(0.5f), 215.0);
  CHECK_NEAR(swing_angle(0.62f), 78.0);
  CHECK_NEAR(swing_angle(0.9f), -115.0);
  // Halfway down: 215 - 137 * 0.5 = 146.5.
  CHECK_NEAR(swing_angle(0.56f), 146.5);
  // The ball sits 6 px right of the golfer's left edge times the scale.
  Guarded g(128, 64);
  CHECK_EQ(draw_golfer_swing(g.c, 28, 59, 0xFF7800, 78.0f, 2, 7, 3), 40);
}

static void test_trophy_crown_bird_paint() {
  Guarded g(64, 64);
  // At t 0 the glint is on the gold where column + row is a multiple of 7:
  // (0, 0) glints, (2, 0) is plain gold.
  draw_trophy(g.c, 20, 5, 1, 0.0f);
  CHECK_EQ(g.at(20, 5), c565(kTrophyGlint));
  CHECK_EQ(g.at(22, 5), c565(0xFFB000));
  CHECK_EQ(g.at(21, 5), 0);
  CHECK_EQ(g.at(22, 12), c565(0x78461E));  // row 7 "..BBBBB.."
  // An eighth of a second on the glint has moved one step: (6, 0) glints.
  Guarded g2(64, 64);
  draw_trophy(g2.c, 20, 5, 1, 0.125f);
  CHECK_EQ(g2.at(20, 5), c565(0xFFB000));
  CHECK_EQ(g2.at(26, 5), c565(kTrophyGlint));
  // The crown at (3, 4): gold corner, a gap, a red jewel on its bottom row.
  draw_crown(g.c, 3, 4);
  CHECK_EQ(g.at(3, 4), c565(0xFFB000));
  CHECK_EQ(g.at(4, 4), 0);
  CHECK_EQ(g.at(4, 6), c565(0xFF3C3C));
  // The bird at scale 2 from (0, 30): frame 0's beak (9, 4) is the block
  // 18..19 x 38..39.
  draw_bird(g.c, 0, 30, 0, 2);
  CHECK_EQ(g.at(18, 38), c565(0xFFC800));
  CHECK_EQ(g.at(19, 39), c565(0xFFC800));
  CHECK_EQ(g.at(0, 32), c565(0x965A28));  // row 1 "W.........W"
  CHECK_EQ(g.at(0, 30), 0);
}

static void test_pin() {
  // The pin from (20, 30), 9 up: the pole on rows 21 to 30, the
  // flag 4 wide and 3 tall from row 21, the columns at wave 0 down a
  // pixel for (i + wave) % 4 of 2 or 3.
  Guarded g(64, 64);
  draw_pin(g.c, 20, 30, 9, 0);
  CHECK_EQ(g.at(20, 21), c565(kRacePole));
  CHECK_EQ(g.at(20, 30), c565(kRacePole));
  CHECK_EQ(g.at(21, 21), c565(kRaceFlag));
  CHECK_EQ(g.at(23, 21), 0);  // i 2 hangs a pixel lower
  CHECK_EQ(g.at(23, 22), c565(kRaceFlag));
  CHECK_EQ(g.at(24, 24), c565(kRaceFlag));
  CHECK_EQ(g.at(22, 24), 0);
}

// ---------------------------------------------------------------- seeded

static void test_crowd() {
  // The same seed paints the same pixels; another seed doesn't.
  Guarded a(128, 64), b(128, 64), d(128, 64);
  draw_crowd(a.c, 0, 128, 30, 1.3f, 1.0f, 3, 7);
  draw_crowd(b.c, 0, 128, 30, 1.3f, 1.0f, 3, 7);
  draw_crowd(d.c, 0, 128, 30, 1.3f, 1.0f, 3, 8);
  CHECK(a.buf == b.buf);
  CHECK(a.buf != d.buf);
  // Standing still, one row: a head on row 30 and a shirt on row 31 for
  // each person, 2 or 3 px apart, so 128 px hold 43 to 64 of them.
  Guarded s(128, 64);
  draw_crowd(s.c, 0, 128, 30, 0.0f, 0.0f, 1, 3);
  int heads = 0, shirts = 0, other = 0;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 128; x++) {
      uint16_t v = s.at(x, y);
      if (v == 0) continue;
      bool head = v == c565(kSkin) || v == c565(kSkinDark);
      bool shirt = false;
      for (uint32_t sh : kCrowdShirts) shirt = shirt || v == c565(sh);
      if (y == 30 && head)
        heads++;
      else if (y == 31 && shirt)
        shirts++;
      else
        other++;
    }
  CHECK(heads >= 43 && heads <= 64);
  CHECK_EQ(heads, shirts);
  CHECK_EQ(other, 0);
  // Excited, people leave the ground: something is painted above row 30.
  Guarded e(128, 64);
  draw_crowd(e.c, 0, 128, 30, 0.3f, 1.0f, 1, 3);
  int above = 0;
  for (int y = 0; y < 30; y++)
    for (int x = 0; x < 128; x++) above += e.at(x, y) != 0;
  CHECK(above > 0);
  // Nobody stands outside x0 to x1.
  Guarded n(128, 64);
  draw_crowd(n.c, 40, 60, 30, 0.0f, 0.0f, 2, 3);
  int out = 0;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 128; x++)
      if (x < 40 || x >= 60) out += n.at(x, y) != 0;
  CHECK_EQ(out, 0);
}

static void test_confetti_and_fireworks() {
  // The same seed, piece and time give the same speck; another seed moves it.
  Speck a = confetti_speck(4, 17, 128, 64, 2.0f);
  Speck b = confetti_speck(4, 17, 128, 64, 2.0f);
  Speck c = confetti_speck(5, 17, 128, 64, 2.0f);
  CHECK(a.x == b.x && a.y == b.y && a.rgb == b.rgb);
  CHECK(a.x != c.x || a.y != c.y);
  // Every piece starts at or above the top edge and falls 6 to 18 px a
  // second, so at t 0 none shows and a second later each has fallen that
  // far (give or take the pixel rounding).
  int shown = 0;
  for (int i = 0; i < 110; i++) {
    Speck s0 = confetti_speck(4, i, 128, 64, 0.0f);
    Speck s1 = confetti_speck(4, i, 128, 64, 1.0f);
    shown += s0.visible;
    int dy = s1.y - s0.y;
    CHECK(dy >= 5 && dy <= 19);
    CHECK(s0.y <= 0);
  }
  CHECK(shown <= 1);
  // Two paints with one seed match.
  Guarded p(128, 64), q(128, 64);
  draw_confetti(p.c, 4, 110, 3.0f);
  draw_confetti(q.c, 4, 110, 3.0f);
  CHECK(p.buf == q.buf);
  CHECK(p.count_not(0) > 20);
  // Firework i goes off 0.45 s after the one before, give or take 0.2 s,
  // across the middle 76% of the width and in the top third.
  for (int i = 0; i < 6; i++) {
    Firework f = firework(6, i, 128, 64);
    CHECK(f.start >= i * 0.45f && f.start <= i * 0.45f + 0.2f);
    CHECK(f.cx >= 0.12f * 128 && f.cx <= 0.88f * 128);
    CHECK(f.cy >= 0.12f * 64 && f.cy <= 0.32f * 64);
  }
  // One burst at (30, 30), red, 4 sparks, 10 px, half way: 7.5 px out
  // (ease_out 0.75), 1.5 px down (0.25 x 6), at 60% brightness: the spark
  // to the right at (37, 31) is (153, 0, 0); the inner ring 5.25 px out
  // and 1 px down at half that, (76, 0, 0), at (35, 31); the one to the
  // left at (22, 31).
  Guarded f(64, 64);
  draw_burst(f.c, 30.0f, 30.0f, 0.5f, 0xFF0000, 4, 10.0f);
  CHECK_EQ(f.at(37, 31), c565(0x990000));
  CHECK_EQ(f.at(35, 31), c565(0x4C0000));
  CHECK_EQ(f.at(22, 31), c565(0x990000));
  // Not yet started or burnt out: nothing.
  Guarded z(64, 64);
  draw_burst(z.c, 30.0f, 30.0f, 0.0f, 0xFF0000, 4, 10.0f);
  draw_burst(z.c, 30.0f, 30.0f, 1.01f, 0xFF0000, 4, 10.0f);
  CHECK_EQ(z.count_not(0), 0);
}

// ---------------------------------------------------------------- the films' clocks

static void test_phases() {
  for (int f = 0; f < static_cast<int>(Film::kCount); f++) {
    float d = film_duration(static_cast<Film>(f));
    CHECK(d >= 7.0f && d <= 12.0f);
  }
  // Hole in one: tee to 1.8, tracer to 4.6, roll to 6.0, drop to 6.3,
  // flash to 6.45, party to 11.
  CHECK_EQ(film_time(Film::kHoleInOne, -1.0f).phase, kAceTee);
  CHECK_EQ(film_time(Film::kHoleInOne, 1.79f).phase, kAceTee);
  CHECK_EQ(film_time(Film::kHoleInOne, 1.8f).phase, kAceTracer);
  CHECK_NEAR(film_time(Film::kHoleInOne, 3.2f).k, 0.5);  // 1.4 of 2.8 s
  CHECK_EQ(film_time(Film::kHoleInOne, 5.0f).phase, kAceCupRoll);
  CHECK_EQ(film_time(Film::kHoleInOne, 6.1f).phase, kAceCupDrop);
  CHECK_EQ(film_time(Film::kHoleInOne, 6.35f).phase, kAceFlash);
  CHECK_EQ(film_time(Film::kHoleInOne, 6.5f).phase, kAceParty);
  CHECK(!film_time(Film::kHoleInOne, 10.9f).done);
  FilmTime end = film_time(Film::kHoleInOne, 11.0f);
  CHECK(end.done);
  CHECK_EQ(end.phase, kAceParty);
  CHECK_NEAR(end.k, 1.0);
  // New leader: board to 0.9, climb to 2.1, crown to 2.6, then the lead.
  CHECK_EQ(film_time(Film::kNewLeader, 0.5f).phase, kLeaderBoard);
  CHECK_EQ(film_time(Film::kNewLeader, 1.0f).phase, kLeaderClimb);
  CHECK_EQ(film_time(Film::kNewLeader, 2.3f).phase, kLeaderCrown);
  CHECK_EQ(film_time(Film::kNewLeader, 3.0f).phase, kLeaderLead);
  // Cut line: drop to 1, sway to 2.6, settle to 2.8, stamp to 3.4, weekend.
  CHECK_EQ(film_time(Film::kCutLine, 0.5f).phase, kCutDrop);
  CHECK_EQ(film_time(Film::kCutLine, 2.0f).phase, kCutSway);
  CHECK_EQ(film_time(Film::kCutLine, 2.7f).phase, kCutSettle);
  CHECK_EQ(film_time(Film::kCutLine, 3.0f).phase, kCutStamp);
  CHECK_EQ(film_time(Film::kCutLine, 4.0f).phase, kCutWeekend);
  // Playoff: walk to 4.4, practice to 7.5, trophy.
  CHECK_EQ(film_time(Film::kPlayoff, 2.0f).phase, kPlayoffWalk);
  CHECK_EQ(film_time(Film::kPlayoff, 5.0f).phase, kPlayoffPractice);
  CHECK_EQ(film_time(Film::kPlayoff, 8.0f).phase, kPlayoffTrophy);
  CHECK_NEAR(film_time(Film::kPlayoff, 8.0f).local, 0.5);
  // Eagle: swoop to 1.6, land to 2.6, tick to 3.8, hold.
  CHECK_EQ(film_time(Film::kEagle, 1.0f).phase, kEagleSwoop);
  CHECK_EQ(film_time(Film::kEagle, 2.0f).phase, kEagleLand);
  CHECK_EQ(film_time(Film::kEagle, 3.0f).phase, kEagleTick);
  CHECK_EQ(film_time(Film::kEagle, 5.0f).phase, kEagleHold);
  // Back nine: title to 2, flight to 9.5, race.
  CHECK_EQ(film_time(Film::kBackNine, 1.0f).phase, kNineTitle);
  CHECK_EQ(film_time(Film::kBackNine, 5.0f).phase, kNineFlight);
  CHECK_EQ(film_time(Film::kBackNine, 10.0f).phase, kNineRace);
  // Birdie putt: read to 2.2, stroke to 2.7, roll to 5.4, drop to 6.1,
  // cheer to 8.6.
  CHECK_EQ(film_time(Film::kBirdiePutt, 2.19f).phase, kPuttRead);
  CHECK_EQ(film_time(Film::kBirdiePutt, 2.2f).phase, kPuttStroke);
  CHECK_EQ(film_time(Film::kBirdiePutt, 2.7f).phase, kPuttRoll);
  CHECK_NEAR(film_time(Film::kBirdiePutt, 4.05f).k, 0.5);  // 1.35 of 2.7 s
  CHECK_EQ(film_time(Film::kBirdiePutt, 5.4f).phase, kPuttDrop);
  CHECK_EQ(film_time(Film::kBirdiePutt, 6.1f).phase, kPuttCheer);
  CHECK(!film_time(Film::kBirdiePutt, 8.59f).done);
  CHECK(film_time(Film::kBirdiePutt, 8.6f).done);
}

static void test_ace_geometry() {
  // 128 x 64: the green's edge at 64 - 14 = 50, the cup at int(128 x 0.62)
  // = 79. The ball rolls in from x -4 to 78 over 1.4 s.
  CHECK_EQ(ace_green_y(128, 64), 50);
  CHECK_EQ(ace_cup_x(128), 79);
  BallSpot b = ace_cup_ball(128, 64, 0.0f);
  CHECK_NEAR(b.x, -4.0);
  CHECK_NEAR(b.y, 48.0);
  // The first hop's top, q 0.225 (0.315 s): 14 px up, y 34, x -4 + 82 x
  // 0.225 = 14.45.
  b = ace_cup_ball(128, 64, 0.315f);
  CHECK_NEAR(b.y, 34.0);
  CHECK_NEAR(b.x, 14.45);
  // Down between hops at q 0.45, the second hop's top 5 px up at q 0.575,
  // rolling flat at q 0.8.
  CHECK_NEAR(ace_cup_ball(128, 64, 0.63f).y, 48.0);
  CHECK_NEAR(ace_cup_ball(128, 64, 0.805f).y, 43.0);
  CHECK_NEAR(ace_cup_ball(128, 64, 1.12f).y, 48.0);
  // The drop: from y 48 at 1.4 s, 7 px over 0.3 s, gone at the bottom.
  b = ace_cup_ball(128, 64, 1.55f);
  CHECK_NEAR(b.x, 78.0);
  CHECK_NEAR(b.y, 51.5);
  CHECK(b.visible);
  CHECK(!ace_cup_ball(128, 64, 1.75f).visible);
  // 64 x 64: the green at 52, so the first hop tops out at 36.
  CHECK_NEAR(ace_cup_ball(64, 64, 0.315f).y, 36.0);
  // The tracer at 128 x 64: the hole is int(281.6) = 281 px, the cup at
  // 281 - int(35.84) = 246, the ground at 56. The camera ends at 281 - 128.
  TracerView v = ace_tracer_view(128, 64, 0.0f);
  CHECK_EQ(v.world_w, 281);
  CHECK_EQ(v.cup, 246);
  CHECK_EQ(v.base, 56);
  CHECK_NEAR(v.camx, 0.0);
  CHECK_NEAR(ace_tracer_view(128, 64, 1.0f).camx, 153.0);
  // The arc's top, half way: x 6 + 234 / 2 = 123, y 55 - 39.68 = 15.32.
  BallSpot top = ace_tracer_ball(v, 64, 0.5f);
  CHECK_NEAR(top.x, 123.0);
  CHECK_NEAR(top.y, 15.32);
  BallSpot land = ace_tracer_ball(ace_tracer_view(128, 64, 1.0f), 64, 1.0f);
  CHECK_NEAR(land.x, 87.0);
  CHECK_NEAR(land.y, 55.0);
}

static void test_leader_geometry() {
  // The leader was third (j 2) at 128 wide: rows 12 px apart from 10. Half
  // way through the climb (1.5 s, smoothstep 0.5) the leader is at slot 1
  // (y 22), the first row at 0.5 (16), the second at 1.5 (28).
  CHECK_EQ(leader_row(2, 2, 128, 1.5f).y, 22);
  CHECK_EQ(leader_row(0, 2, 128, 1.5f).y, 16);
  CHECK_EQ(leader_row(1, 2, 128, 1.5f).y, 28);
  // Before: in place, the fourth row off the board.
  CHECK_EQ(leader_row(2, 2, 128, 0.0f).y, 34);
  CHECK(leader_row(2, 2, 128, 0.0f).visible);
  CHECK(!leader_row(3, 2, 128, 0.0f).visible);
  // After: on top; the second row has stepped down to the third slot.
  CHECK_EQ(leader_row(2, 2, 128, 2.1f).y, 10);
  CHECK_EQ(leader_row(1, 2, 128, 2.1f).y, 34);
  // From fourth (j 3), the third row is pushed off.
  CHECK(leader_row(2, 3, 128, 2.1f).visible == false);
  CHECK_EQ(leader_row(3, 3, 128, 2.1f).y, 10);
  // 64 wide: 10 px rows.
  CHECK_EQ(leader_row(2, 2, 64, 0.0f).y, 30);
  // The crown: 6 px up when the climb ends, 4 px 0.1 s later, down by 2.5 s.
  CHECK_EQ(leader_crown_drop(2.1f), 6);
  CHECK_EQ(leader_crown_drop(2.2f), 4);
  CHECK_EQ(leader_crown_drop(2.5f), 0);
  CHECK_EQ(leader_name_x(128, 2.0f), 20);
  CHECK_EQ(leader_name_x(128, 2.1f), 27);
  CHECK_EQ(leader_name_x(64, 3.0f), 20);
  // The sweep: -15 at 0, 45 a second later, and at 3 s 180 mod 158 - 15 = 7.
  CHECK_EQ(leader_sweep_x(128, 0.0f), -15);
  CHECK_EQ(leader_sweep_x(128, 1.0f), 45);
  CHECK_EQ(leader_sweep_x(128, 3.0f), 7);
}

// On a 128 x 128 screen the board films' rows are twice as tall: the new
// leader's and the back nine's 24 px apart from y 16, the cut line's 18 px
// apart from y 14 with the line 3 px over the row under it.
static void test_tall_geometry() {
  CHECK(film_tall(128) && !film_tall(64));
  CHECK_EQ(leader_row(2, 2, 128, 0.0f, 128).y, 16 + 48);
  CHECK_EQ(leader_row(2, 2, 128, 2.1f, 128).y, 16);
  CHECK_EQ(leader_row(1, 2, 128, 2.1f, 128).y, 16 + 48);
  CHECK_EQ(leader_name_x(128, 0.0f, 128), 22);
  CHECK_EQ(leader_name_x(128, 2.1f, 128), 31);
  // 64 tall keeps its own
  CHECK_EQ(leader_row(2, 2, 128, 0.0f, 64).y, 34);
  CHECK_EQ(leader_name_x(128, 2.1f, 64), 27);
  CHECK_EQ(cut_line_y(2.6f, 128), 14 + 54 - 3);
  CHECK_EQ(cut_line_y(0.0f, 128), 14 + 108 - 3);
  CHECK_EQ(cut_row_y(0, 0.0f, 128), 14 + 40);
  CHECK_EQ(cut_row_y(4, 1.0f, 128), 14 + 72);
  CHECK_EQ(cut_line_y(2.6f, 64), 36);
  CHECK_EQ(nine_row_y(3, 128), 16 + 72);
  CHECK_EQ(nine_row_y(3, 64), 46);
  // The settled line sits between the third and fourth rows' letters
  const int third_bottom = cut_row_y(2, 3.0f, 128) + 12, fourth_top = cut_row_y(3, 3.0f, 128);
  CHECK(cut_line_y(3.0f, 128) >= third_bottom && cut_line_y(3.0f, 128) < fourth_top);
  // The stamp on the third row
  const FilmTexts ft = film_texts(Film::kCutLine, 3.5f, 128, 128);
  const FilmText *stamp = ft.find(FilmTextId::kStamp);
  CHECK(stamp != nullptr);
  if (stamp != nullptr) CHECK_EQ(stamp->y, 14 + 36 + 2);
}

static void test_cut_geometry() {
  // Starts under row 6 (y 10 + 54 - 1 = 63), half way through the drop
  // (ease_out 0.75) at slot 3.75 (y 42), settled at slot 3 (y 36).
  CHECK_EQ(cut_line_y(0.0f), 63);
  CHECK_EQ(cut_line_y(0.5f), 42);
  CHECK_EQ(cut_line_y(2.6f), 36);
  CHECK_EQ(cut_line_y(7.0f), 36);
  // The first sway's peak, a quarter turn in (pi / 14 s): 3 + 0.9 x (1 -
  // 0.2244 / 1.6) = 3.774, y 10 + 33 - 1 = 42.
  CHECK_NEAR(cut_line_slot(1.0f + 3.14159265f / 14.0f), 3.774);
  CHECK_EQ(cut_line_y(1.0f + 3.14159265f / 14.0f), 42);
  // The rows slide up 20 px over 0.8 s: 15 for the first at 0.4 s.
  CHECK_EQ(cut_row_y(0, 0.0f), 30);
  CHECK_EQ(cut_row_y(0, 0.4f), 15);
  CHECK_EQ(cut_row_y(4, 1.0f), 46);
  // In or out: settled, rows 0 to 2 are in and 3 out; mid drop (slot
  // 3.75) row 3 is still above it.
  CHECK(cut_row_in(2, 3.0f));
  CHECK(!cut_row_in(3, 3.0f));
  CHECK(cut_row_in(3, 0.5f));
  CHECK_NEAR(cut_stamp_k(2.8f), 0.0);
  CHECK_NEAR(cut_stamp_k(2.925f), 0.5);
  CHECK_NEAR(cut_stamp_k(4.0f), 1.0);
}

static void test_playoff_geometry() {
  // Four golfers on 128: 32 px each, standing at 12, 44, 76 and 108.
  PlayoffGolfer g = playoff_golfer(0, 4, 128, 0.45f);
  CHECK(g.state == OnTee::kWalking);
  CHECK_EQ(g.x, 1);  // half way from -10 to 12
  g = playoff_golfer(0, 4, 128, 1.0f);
  CHECK(g.state == OnTee::kStanding);
  CHECK_EQ(g.x, 12);
  CHECK(playoff_golfer(3, 4, 128, 2.6f).state == OnTee::kAbsent);
  g = playoff_golfer(3, 4, 128, 3.15f);
  CHECK(g.state == OnTee::kWalking);
  CHECK_EQ(g.x, 49);  // half way from -10 to 108
  // Practice swings: the first 4.4 to 5.4 s, the fourth 6.5 to 7.5 s.
  g = playoff_golfer(0, 4, 128, 4.9f);
  CHECK(g.state == OnTee::kSwinging);
  CHECK_NEAR(g.k, 0.5);
  CHECK(playoff_golfer(0, 4, 128, 5.5f).state == OnTee::kStanding);
  g = playoff_golfer(3, 4, 128, 7.0f);
  CHECK(g.state == OnTee::kSwinging);
  CHECK_NEAR(g.k, 0.5);
  // Two golfers on 64: 32 px each, the second stands at 44.
  CHECK_EQ(playoff_golfer(1, 2, 64, 5.0f).x, 44);
  // The name on 64 wide follows whoever is walking or swinging.
  CHECK_EQ(playoff_on_tee(4, 64, 3.15f), 3);
  CHECK_EQ(playoff_on_tee(4, 64, 4.0f), -1);
  CHECK_EQ(playoff_on_tee(4, 64, 5.0f), 0);
  FilmText name = playoff_name_spot(1, 4, 128, 64);
  CHECK_EQ(name.x, 48);
  CHECK_EQ(name.y, 56);
  CHECK_EQ(playoff_jump(3.14159265f / 12.0f), 4);
  CHECK_EQ(playoff_jump(0.0f), 0);
}

static void test_eagle_geometry() {
  // The cup at (90, 50) on 128: scale 2, the bird 14 px tall perched at
  // 50 - 14 - 14 = 22, the pole from 36, the bird's left edge 80.
  EaglePerch p = eagle_perch(128, 90, 50);
  CHECK_EQ(p.scale, 2);
  CHECK_EQ(p.top, 22);
  CHECK_EQ(p.pole_top, 36);
  CHECK_EQ(p.x, 80);
  BirdSpot b = eagle_bird(128, 90, 50, 0.0f);
  CHECK_NEAR(b.x, -30.0);
  CHECK_NEAR(b.y, -2.0);
  // Half way through the swoop: ease_out 0.75, x -30 + 110 x 0.75 = 52.5,
  // y 16 less the curve's sin(0.75 pi) x 8 = 5.657.
  b = eagle_bird(128, 90, 50, 0.8f);
  CHECK_NEAR(b.x, 52.5);
  CHECK_NEAR(b.y, 10.343);
  CHECK_EQ(b.frame, 0);  // int(6.4) is even
  b = eagle_bird(128, 90, 50, 1.6f);
  CHECK_NEAR(b.x, 80.0);
  CHECK_NEAR(b.y, 22.0);
  CHECK_EQ(b.frame, 1);
  CHECK_EQ(eagle_bird(128, 90, 50, 1.8f).frame, 1);
  CHECK_EQ(eagle_bird(128, 90, 50, 2.0f).frame, 0);
  CHECK_EQ(eagle_bird(128, 90, 50, 2.5f).frame, 1);
  // 64 wide, cup (40, 50): scale 1, perched at 29, the pole from 36.
  p = eagle_perch(64, 40, 50);
  CHECK_EQ(p.top, 29);
  CHECK_EQ(p.pole_top, 36);
  CHECK_EQ(p.x, 35);
  // The word: from -16 to 9 over 0.25 s from 1.6 s; shaking only 0.5 s.
  CHECK_EQ(eagle_word_y(1.6f), -16);
  CHECK_EQ(eagle_word_y(1.725f), -3);
  CHECK_EQ(eagle_word_y(2.0f), 9);
  CHECK_EQ(eagle_shake(1.6f), 0);
  CHECK_EQ(eagle_shake(2.0f), 1);  // sin(32) x 2 = 1.10
  CHECK_EQ(eagle_shake(2.2f), 0);
  // The tick from 2.6 s over 1.2 s.
  CHECK_EQ(eagle_tick(2.6f).strokes_off, 0);
  CHECK_EQ(eagle_tick(3.1f).strokes_off, 1);
  CHECK_EQ(eagle_tick(3.5f).strokes_off, 2);
  CHECK(!eagle_tick(3.5f).new_place);
  CHECK(eagle_tick(3.85f).new_place);
  CHECK_EQ(eagle_band_y(128, 64), 50);
  CHECK_EQ(eagle_band_y(64, 64), 55);
}

static void test_birdie_geometry() {
  // 128 x 64: the area is rows 8 to 63; the green's centre 0.62 x 128 =
  // 79.36 across and 8 + 0.55 x 56 = 38.8 down, half axes 70.4 and 26.88;
  // the cup at int(87.04) = 87, 8 + 28 = 36; the putt from 22 px left and
  // 1 px lower, (65, 37).
  PuttGreen g = birdie_green(128, 64);
  CHECK_EQ(g.ay, 8);
  CHECK_EQ(g.ah, 56);
  CHECK_NEAR(g.cx, 79.36);
  CHECK_NEAR(g.cy, 38.8);
  CHECK_NEAR(g.rx, 70.4);
  CHECK_NEAR(g.ry, 26.88);
  CHECK_EQ(g.cup_x, 87);
  CHECK_EQ(g.cup_y, 36);
  CHECK_NEAR(g.start_x, 65.0);
  CHECK_NEAR(g.start_y, 37.0);
  // 64 x 64 leaves the 8 px footer: area 48 tall, cup int(43.52) = 43,
  // 8 + 24 = 32, the putt 12 px left, (31, 33).
  PuttGreen s = birdie_green(64, 64);
  CHECK_EQ(s.ah, 48);
  CHECK_EQ(s.cup_x, 43);
  CHECK_EQ(s.cup_y, 32);
  CHECK_NEAR(s.start_x, 31.0);
  CHECK_NEAR(s.start_y, 33.0);
  // The curve's control point: the middle (76, 36.5) moved by the 12%
  // break, x 76 + (36 - 37) x 0.12 = 75.88, y 36.5 - 22 x 0.12 = 33.86.
  // Half way: 0.25 x start + 0.5 x control + 0.25 x cup = (75.94, 35.18).
  MapPoint m = birdie_path(g, 0.0f);
  CHECK_NEAR(m.x, 65.0);
  CHECK_NEAR(m.y, 37.0);
  m = birdie_path(g, 0.5f);
  CHECK_NEAR(m.x, 75.94);
  CHECK_NEAR(m.y, 35.18);
  m = birdie_path(g, 1.0f);
  CHECK_NEAR(m.x, 87.0);
  CHECK_NEAR(m.y, 36.0);
  // The roll: 0 until 2.7 s, 1 - 0.5^2.6 = 0.835062 half way (4.05 s), 1
  // at 5.4 s.
  CHECK_NEAR(birdie_roll(1.0f), 0.0);
  CHECK_NEAR(birdie_roll(2.7f), 0.0);
  CHECK_NEAR(birdie_roll(4.05f), 0.835062);
  CHECK_NEAR(birdie_roll(5.4f), 1.0);
  // The ball on its spot through the read and stroke, near the cup just
  // before the drop, gone from it.
  BallSpot b = birdie_ball(128, 64, 1.0f);
  CHECK(b.visible);
  CHECK_NEAR(b.x, 65.0);
  CHECK_NEAR(b.y, 37.0);
  b = birdie_ball(128, 64, 2.6f);
  CHECK_NEAR(b.x, 65.0);
  b = birdie_ball(128, 64, 5.39f);
  CHECK(b.visible);
  CHECK(std::fabs(b.x - 87.0) < 0.05);
  CHECK(!birdie_ball(128, 64, 5.4f).visible);
  CHECK(!birdie_ball(128, 64, 7.0f).visible);
  // The flag comes out for the roll.
  CHECK(birdie_flag_in(2.69f));
  CHECK(!birdie_flag_in(2.7f));
  // The read: none at 1 s; at 1.5 s half drawn, the even dots up to 15 of
  // 30 (2 to 14); all of them in the stroke; half way through the roll the
  // ball is 0.835 along, so only 26 and 28 are left; none from the drop.
  CHECK(!birdie_dot(2, 1.0f));
  CHECK(birdie_dot(2, 1.5f));
  CHECK(birdie_dot(14, 1.5f));
  CHECK(!birdie_dot(16, 1.5f));
  CHECK(!birdie_dot(13, 1.5f));
  CHECK(birdie_dot(28, 2.5f));
  CHECK(!birdie_dot(30, 2.5f));
  CHECK(!birdie_dot(24, 4.05f));
  CHECK(birdie_dot(26, 4.05f));
  CHECK(birdie_dot(28, 4.05f));
  CHECK(!birdie_dot(28, 5.4f));
  // The ring over the 0.7 s drop; the crowd up from it.
  CHECK_NEAR(birdie_ring_k(5.4f), 0.0);
  CHECK_NEAR(birdie_ring_k(5.75f), 0.5);
  CHECK_NEAR(birdie_ring_k(6.5f), 1.0);
  CHECK_NEAR(birdie_excite(5.39f), 0.15);
  CHECK_NEAR(birdie_excite(5.4f), 1.0);
  // The box: only in the stroke and the cheer, its top at 8 + 56 - 23 =
  // 41, 14 px higher for the cheer at 128; at 64 8 + 48 - 23 = 33.
  CHECK(!birdie_box(128, 64, 1.0f).visible);
  PuttBox bx = birdie_box(128, 64, 2.4f);
  CHECK(bx.visible);
  CHECK_EQ(bx.x, 1);
  CHECK_EQ(bx.y, 41);
  CHECK_EQ(bx.w, 20);
  CHECK_EQ(bx.h, 22);
  CHECK(!birdie_box(128, 64, 4.0f).visible);
  CHECK_EQ(birdie_box(128, 64, 7.0f).y, 27);
  CHECK_EQ(birdie_box(64, 64, 7.0f).y, 33);
  // The putter: 78 at address, back to 110 at 45%, half way through at
  // 52.5% (94), at the ball at 60% (78), 55 at the end.
  CHECK_NEAR(birdie_putter_angle(0.0f), 78.0);
  CHECK_NEAR(birdie_putter_angle(0.45f), 110.0);
  CHECK_NEAR(birdie_putter_angle(0.525f), 94.0);
  CHECK_NEAR(birdie_putter_angle(0.6f), 78.0);
  CHECK_NEAR(birdie_putter_angle(1.0f), 55.0);
  // The band: row 50 on 64 tall, a whole width off to the right as the
  // cheer starts, in place 0.15 s later.
  CHECK_EQ(birdie_band_y(64), 50);
  CHECK_EQ(birdie_band_dx(128, 6.1f), 128);
  CHECK_EQ(birdie_band_dx(128, 6.25f), 0);
}

static void test_back_nine_geometry() {
  // Three holes on a 300 x 200 map, a 128 x 56 view.
  const MapPoint holes[3] = {{50, 40}, {150, 40}, {150, 140}};
  NineView v = nine_view(holes, 3, 300, 200, 128, 56, 0.0f);
  CHECK_NEAR(v.x, 0.0);  // 50 - 64 is off the left, held at 0
  CHECK_NEAR(v.y, 12.0);
  CHECK_EQ(v.hole, 0);
  // A quarter of the flight (3.875 s) is half way between the first two:
  // centre x 100, view x 36, still named the first hole.
  v = nine_view(holes, 3, 300, 200, 128, 56, 3.875f);
  CHECK_NEAR(v.x, 36.0);
  CHECK_EQ(v.hole, 0);
  // Half the flight (5.75 s) is on the second.
  v = nine_view(holes, 3, 300, 200, 128, 56, 5.75f);
  CHECK_NEAR(v.x, 86.0);
  CHECK_NEAR(v.y, 12.0);
  CHECK_EQ(v.hole, 1);
  // The end, and the race after it, stay on the last.
  v = nine_view(holes, 3, 300, 200, 128, 56, 11.0f);
  CHECK_NEAR(v.x, 86.0);
  CHECK_NEAR(v.y, 112.0);
  CHECK_EQ(v.hole, 2);
  // A hole near the corner is kept inside the map: 300 - 128 = 172 and
  // 200 - 56 = 144.
  const MapPoint corner[1] = {{290, 190}};
  v = nine_view(corner, 1, 300, 200, 128, 56, 5.0f);
  CHECK_NEAR(v.x, 172.0);
  CHECK_NEAR(v.y, 144.0);
  CHECK_EQ(nine_view(nullptr, 0, 300, 200, 128, 56, 5.0f).hole, 0);
  // The title slides in from the right over 0.6 s.
  CHECK_EQ(nine_title_dx(128, 0.0f), 128);
  CHECK_EQ(nine_title_dx(128, 0.3f), 32);
  CHECK_EQ(nine_title_dx(128, 0.6f), 0);
  // The race bars: 124 px for the leader, 99 a stroke back, 24 at four or
  // more, three quarters grown 0.6 s in.
  CHECK_EQ(nine_bar_w(128, 0, 10.3f), 124);
  CHECK_EQ(nine_bar_w(128, 1, 10.3f), 99);
  CHECK_EQ(nine_bar_w(128, 4, 10.3f), 24);
  CHECK_EQ(nine_bar_w(128, 9, 10.3f), 24);
  CHECK_EQ(nine_bar_w(128, 0, 10.1f), 93);
  CHECK_EQ(nine_bar_w(128, 0, 9.5f), 1);
}

static void test_text() {
  // Letters appear one at a time; the glint every 14 letters.
  CHECK_EQ(shimmer_letters(11, 0.0f), 0);
  CHECK_EQ(shimmer_letters(11, 0.5f), 6);
  CHECK_EQ(shimmer_letters(11, 1.0f), 11);
  CHECK_EQ(shimmer_letters(4, -1.0f), 0);
  CHECK(shimmer_glint(0, 0.0f));
  CHECK(shimmer_glint(1, 0.0f));
  CHECK(!shimmer_glint(2, 0.0f));
  CHECK(shimmer_glint(2, 1.0f / 12.0f));
  CHECK(!shimmer_glint(0, 1.0f / 12.0f));

  FilmTexts t = film_texts(Film::kHoleInOne, 0.5f, 128, 64);
  CHECK_EQ(t.n, 2u);
  CHECK(t.find(FilmTextId::kHeader) != nullptr);
  CHECK_EQ(t.find(FilmTextId::kName)->x, 128);
  CHECK(t.find(FilmTextId::kName)->align == FilmAlign::kRight);
  // At 64 the header alone.
  t = film_texts(Film::kHoleInOne, 0.5f, 64, 64);
  CHECK_EQ(t.n, 1u);
  CHECK(t.find(FilmTextId::kHeader) != nullptr);
  t = film_texts(Film::kHoleInOne, 6.1f, 128, 64);
  CHECK_EQ(t.find(FilmTextId::kTitle)->x, 64);
  CHECK(t.find(FilmTextId::kTitle)->font == FilmFont::k12);
  CHECK_EQ(film_texts(Film::kHoleInOne, 6.35f, 128, 64).n, 0u);
  // A second after the flash all 11 letters of HOLE IN ONE are up, the
  // name not yet; at 1.7 s the name and detail are under it.
  t = film_texts(Film::kHoleInOne, 7.3f, 128, 64);
  CHECK_EQ(t.find(FilmTextId::kTitle)->letters, 11);
  CHECK(t.find(FilmTextId::kName) == nullptr);
  t = film_texts(Film::kHoleInOne, 8.0f, 128, 64);
  CHECK_EQ(t.find(FilmTextId::kName)->y, 26);
  CHECK_EQ(t.find(FilmTextId::kDetail)->y, 40);
  // 64 wide, 0.3 s after the flash: "HOLE" half shown (2 letters), "IN
  // ONE" not started.
  t = film_texts(Film::kHoleInOne, 6.6f, 64, 64);
  CHECK_EQ(t.find(FilmTextId::kTitle)->letters, 2);
  CHECK_EQ(t.find(FilmTextId::kTitle2)->letters, 0);
  // The stamp, right-aligned 26 px in from the edge on the third row, its
  // outline dim until it has landed.
  t = film_texts(Film::kCutLine, 3.0f, 128, 64);
  const FilmText *stamp = t.find(FilmTextId::kStamp);
  CHECK(stamp != nullptr);
  CHECK_EQ(stamp->x, 102);
  CHECK_EQ(stamp->y, 28);
  CHECK(stamp->box);
  CHECK_EQ(stamp->outline, 0x14501Eu);
  CHECK_EQ(film_texts(Film::kCutLine, 3.1f, 128, 64).find(FilmTextId::kStamp)->outline, kTextGreen);
  CHECK(film_texts(Film::kCutLine, 2.0f, 128, 64).find(FilmTextId::kStamp) == nullptr);
  CHECK(film_texts(Film::kCutLine, 4.0f, 128, 64).find(FilmTextId::kFooter) != nullptr);
  // The eagle's word, landed and shaking 1 px right.
  t = film_texts(Film::kEagle, 2.0f, 128, 64);
  CHECK_EQ(t.find(FilmTextId::kTitle)->x, 3);
  CHECK_EQ(t.find(FilmTextId::kTitle)->y, 9);
  CHECK(film_texts(Film::kEagle, 1.0f, 128, 64).n == 0);
  CHECK_EQ(film_texts(Film::kEagle, 3.0f, 64, 64).find(FilmTextId::kScore)->y, 56);
  // 64 wide: the name on the top line from the start
  CHECK(film_texts(Film::kEagle, 0.0f, 64, 64).find(FilmTextId::kName) != nullptr);
  CHECK_EQ(film_texts(Film::kEagle, 0.0f, 64, 64).find(FilmTextId::kName)->y, 0);
  CHECK_EQ(film_texts(Film::kEagle, 3.0f, 64, 64).find(FilmTextId::kName)->x, 1);
  // The back nine's title, half slid in.
  CHECK_EQ(film_texts(Film::kBackNine, 0.3f, 128, 64).find(FilmTextId::kTitle)->x, 96);
  CHECK_EQ(film_texts(Film::kPlayoff, 5.0f, 128, 64).find(FilmTextId::kTitle)->y, 10);
  CHECK(film_texts(Film::kPlayoff, 5.0f, 64, 64).find(FilmTextId::kTitle) == nullptr);
  // The birdie putt at 128: the header and the name until the cheer, then
  // BIRDIE and the total on the band at 50 + 2 = 52, sliding in from the
  // right.
  t = film_texts(Film::kBirdiePutt, 1.0f, 128, 64);
  CHECK_EQ(t.n, 2u);
  CHECK_EQ(t.find(FilmTextId::kName)->x, 128);
  t = film_texts(Film::kBirdiePutt, 7.0f, 128, 64);
  CHECK_EQ(t.find(FilmTextId::kTitle)->x, 2);
  CHECK_EQ(t.find(FilmTextId::kTitle)->y, 52);
  CHECK(t.find(FilmTextId::kTitle)->rgb == kTextRed);
  CHECK_EQ(t.find(FilmTextId::kScore)->x, 126);
  CHECK(t.find(FilmTextId::kScore)->align == FilmAlign::kRight);
  CHECK_EQ(film_texts(Film::kBirdiePutt, 6.1f, 128, 64).find(FilmTextId::kTitle)->x, 130);
  // At 64: the name on the footer's left (row 64 - 8 = 56), the whole
  // word, then BIRDIE centred there.
  t = film_texts(Film::kBirdiePutt, 1.0f, 64, 64);
  CHECK_EQ(t.n, 2u);
  CHECK_EQ(t.find(FilmTextId::kName)->y, 56);
  CHECK_EQ(t.find(FilmTextId::kName)->letters, kAllLetters);
  t = film_texts(Film::kBirdiePutt, 7.0f, 64, 64);
  CHECK(t.find(FilmTextId::kName) == nullptr);
  CHECK_EQ(t.find(FilmTextId::kTitle)->x, 32);
  CHECK(t.find(FilmTextId::kTitle)->align == FilmAlign::kCentre);
  // Every text in every film fits the list.
  for (int f = 0; f < static_cast<int>(Film::kCount); f++)
    for (float s = 0.0f; s <= 12.0f; s += 0.05f) {
      CHECK(film_texts(static_cast<Film>(f), s, 128, 64).n <= kMaxFilmTexts);
      CHECK(film_texts(static_cast<Film>(f), s, 64, 64).n <= kMaxFilmTexts);
    }
}

// ---------------------------------------------------------------- the paint

static void paint(Film f, RaceCanvas &c, float t) {
  static const uint32_t shirts[4] = {0xFF7800, 0x00C8FF, 0xFF3CC8, 0x8CFF3C};
  static const int gaps[4] = {0, 1, 1, 3};
  switch (f) {
    case Film::kHoleInOne:
      draw_hole_in_one(c, t, shirts[0]);
      break;
    case Film::kNewLeader:
      draw_new_leader(c, t, 2);
      break;
    case Film::kCutLine:
      draw_cut_line(c, t);
      break;
    case Film::kPlayoff:
      draw_playoff(c, t, shirts, 4);
      break;
    case Film::kEagle:
      draw_eagle(c, t, c.w >= 128 ? 90 : 40, 50);
      break;
    case Film::kBackNine:
      draw_back_nine(c, t, gaps, shirts, 4);
      break;
    case Film::kBirdiePutt:
      draw_birdie_putt(c, t, shirts[0]);
      break;
    default:
      break;
  }
}

// Every film at 20 frames a second on both panels: nothing lands outside
// the canvas, and every frame paints something.
static void test_paint_in_bounds() {
  const int sizes[2][2] = {{128, 64}, {64, 64}};
  for (const auto &sz : sizes) {
    Guarded g(sz[0], sz[1]);
    for (int f = 0; f < static_cast<int>(Film::kCount); f++) {
      Film film = static_cast<Film>(f);
      int frames = 0, blank = 0;
      for (float t = 0.0f; t <= film_duration(film) + 0.5f; t += 0.05f) {
        g.fill(0x0841);
        paint(film, g.c, t);
        frames++;
        if (g.count_not(0x0841) == 0) blank++;
      }
      CHECK(frames >= 140);
      CHECK_EQ(blank, 0);
      if (blank) printf("  film %d at %dx%d: %d blank frames\n", f, sz[0], sz[1], blank);
    }
    CHECK(g.border_clean());
  }
}

static void test_birdie_paint() {
  // 128 x 64 at 1 s: the ball on its spot (65, 37), 2 px wide, its
  // highlight above and shade under; the cup black at (87, 36) inside its
  // lip, 2.5 px out at (85, 36); the flag's pole up to row 35 - 14 = 21.
  Guarded g(128, 64);
  draw_birdie_putt(g.c, 1.0f, 0xFF7800);
  CHECK_EQ(g.at(65, 37), c565(kFilmBall));
  CHECK_EQ(g.at(66, 37), c565(kFilmBall));
  CHECK_EQ(g.at(65, 36), c565(kFilmBallTop));
  CHECK_EQ(g.at(65, 38), c565(kFilmBallShade));
  CHECK_EQ(g.at(87, 36), 0);
  CHECK_EQ(g.at(85, 36), c565(kFilmCupLip));
  CHECK_EQ(g.at(87, 25), c565(kRacePole));
  CHECK_EQ(g.at(64, 3), 0);  // the header band
  // At 1.5 s, dot 14 of the read at 14/30 along: (75.21, 35.22) to
  // (75, 35); dot 16 at (76.67, 35.15) isn't drawn in yet, so (77, 35)
  // is the green's lighter stripe ((77 + 35) / 3 = 37, odd).
  draw_birdie_putt(g.c, 1.5f, 0xFF7800);
  CHECK_EQ(g.at(75, 35), c565(kFilmRead));
  CHECK_EQ(g.at(77, 35), c565(kFilmGreen2));
  // In the stroke the box's outline at (1, 41) and its fill at (2, 42).
  draw_birdie_putt(g.c, 2.4f, 0xFF7800);
  CHECK_EQ(g.at(1, 41), c565(kFilmBoxLine));
  CHECK_EQ(g.at(2, 42), c565(kFilmBoxFill));
  // Rolling, the flag is out: the pole's pixel is the green's stripe
  // ((87 + 25) / 3 = 37, odd), and the box is gone.
  draw_birdie_putt(g.c, 3.0f, 0xFF7800);
  CHECK_EQ(g.at(87, 25), c565(kFilmGreen2));
  CHECK(g.at(1, 41) != c565(kFilmBoxLine));
  // Half way through the drop the ring is 6 px out: at angle 0 it lands
  // on (lround(93.5), lround(36.5)) = (94, 37), white at half.
  draw_birdie_putt(g.c, 5.75f, 0xFF7800);
  CHECK_EQ(g.at(94, 37), c565(scale_rgb(kFilmWhite, 0.5f)));
  // The cheer: the band from row 50, its top line red at half, black
  // under it; the box 14 px higher.
  draw_birdie_putt(g.c, 7.0f, 0xFF7800);
  CHECK_EQ(g.at(64, 50), c565(scale_rgb(kFilmRed, 0.5f)));
  CHECK_EQ(g.at(64, 58), 0);
  CHECK_EQ(g.at(1, 27), c565(kFilmBoxLine));
  // 64 x 64 at 1 s: the ball (31, 33) one pixel with its shade under, the
  // footer band black.
  Guarded s(64, 64);
  draw_birdie_putt(s.c, 1.0f, 0xFF7800);
  CHECK_EQ(s.at(31, 33), c565(kFilmBall));
  CHECK_EQ(s.at(31, 34), c565(kFilmBallShade));
  CHECK_EQ(s.at(32, 60), 0);
  // In the stroke at 64 only every fourth dot: dot 4 at (32.57, 32.53)
  // to (33, 33) is drawn, dot 2 at (31.78, 32.75) to (32, 33) is not.
  draw_birdie_putt(s.c, 2.5f, 0xFF7800);
  CHECK_EQ(s.at(33, 33), c565(kFilmRead));
  CHECK(s.at(32, 33) != c565(kFilmRead));
}

static void test_paint_pixels() {
  // Hole in one at 128 x 64, t 0: the ball waits on the tee at x 28 + 12
  // + 4 = 44, on the two rows above the ground at 59.
  Guarded g(128, 64);
  draw_hole_in_one(g.c, 0.0f, 0xFF7800);
  CHECK_EQ(g.at(44, 58), c565(kFilmBall));
  CHECK_EQ(g.at(45, 59), c565(kFilmBall));
  CHECK_EQ(g.at(64, 3), 0);  // the header band
  // The drop, 0.15 s in (t 6.15): ball at (78, 51) over the black cup, the
  // top 12 rows cleared for "IN!".
  draw_hole_in_one(g.c, 6.15f, 0xFF7800);
  CHECK_EQ(g.at(78, 51), c565(kFilmBall));
  CHECK_EQ(g.at(77, 53), 0);
  CHECK_EQ(g.at(64, 11), 0);
  // The flash: all white.
  draw_hole_in_one(g.c, 6.35f, 0xFF7800);
  CHECK_EQ(g.at(0, 0), 0xFFFF);
  CHECK_EQ(g.at(127, 63), 0xFFFF);
  CHECK_EQ(g.count_not(0xFFFF), 0);

  // New leader, the leader third: before the climb its gold bar covers
  // rows 33 to 44 (row y 34), the light 15 px off the left.
  Guarded l(128, 64);
  draw_new_leader(l.c, 0.0f, 2);
  CHECK_EQ(l.at(64, 33), c565(kLeaderBarGold));
  CHECK_EQ(l.at(64, 44), c565(kLeaderBarGold));
  CHECK_EQ(l.at(64, 45), 0);
  // At 2.6 s it is on top (y 10, bar 9 to 20) with the crown landed at
  // (20, 8): gold corner, the gap above the bar black, the jewel at
  // (21, 10).
  draw_new_leader(l.c, 2.6f, 2);
  CHECK_EQ(l.at(20, 8), c565(0xFFB000));
  CHECK_EQ(l.at(21, 8), 0);
  CHECK_EQ(l.at(21, 10), c565(0xFF3C3C));
  CHECK_EQ(l.at(64, 20), c565(kLeaderBarGold));

  // Cut line settled: dashes 2 on, 2 off on row 36.
  Guarded cl(128, 64);
  draw_cut_line(cl.c, 3.0f);
  CHECK_EQ(cl.at(0, 36), c565(kFilmRed));
  CHECK_EQ(cl.at(1, 36), c565(kFilmRed));
  CHECK_EQ(cl.at(2, 36), 0);
  CHECK_EQ(cl.at(4, 36), c565(kFilmRed));
  CHECK_EQ(cl.at(4, 35), 0);
  // Mid drop the line is dimmer, at 80%: (204, 32, 32) on row 42.
  draw_cut_line(cl.c, 0.5f);
  CHECK_EQ(cl.at(0, 42), c565(0xCC2020));

  // Playoff: the first golfer half way in at 0.45 s, x 1, feet on 55: cap
  // at (3, 41).
  const uint32_t shirts[4] = {0xFF7800, 0x00C8FF, 0xFF3CC8, 0x8CFF3C};
  Guarded p(128, 64);
  draw_playoff(p.c, 0.45f, shirts, 4);
  CHECK_EQ(p.at(3, 41), c565(0xFF7800));
  CHECK_EQ(p.at(0, 37), c565(0xC8C8C8));  // the rope
  CHECK_EQ(p.at(1, 37), 0);  // between its dots
  CHECK_EQ(p.at(1, 36), c565(0x1E1E28));  // the stands
  // The trophy at 8 s (0.5 s in) at (4, 16), scale 3: art (4, 4) is the
  // block 16..18 x 28..30, plain gold (4 + 4 + 4 steps is not a multiple
  // of 7).
  draw_playoff(p.c, 8.0f, shirts, 4);
  CHECK_EQ(p.at(16, 28), c565(0xFFB000));
  CHECK_EQ(p.at(18, 30), c565(0xFFB000));
  CHECK_EQ(p.at(4, 16), c565(0xFFB000));

  // Eagle perched at 2.0 s over the cup (90, 50): wings up, the beak's
  // block at 98..99 x 30..31, the pole at (90, 40), the flag's third
  // column hanging a pixel (rows 39 to 43) at x 87. Not cleared first.
  Guarded e(128, 64);
  e.fill(0x0841);
  draw_eagle(e.c, 2.0f, 90, 50);
  CHECK_EQ(e.at(98, 30), c565(0xFFC800));
  CHECK_EQ(e.at(90, 40), c565(kRacePole));
  CHECK_EQ(e.at(87, 40), c565(kRaceFlag));
  CHECK_EQ(e.at(87, 38), 0x0841);
  CHECK_EQ(e.at(0, 0), 0x0841);
  // From the tick, the band at the bottom from row 50.
  draw_eagle(e.c, 3.0f, 90, 50);
  CHECK_EQ(e.at(0, 50), 0);
  CHECK_EQ(e.at(127, 63), 0);

  // Back nine race at 10.3 s: the leader's bar to x 124 on row 19 at 60%
  // of gold, (153, 105, 0); the next, a stroke back, to 99 on row 31.
  const int gaps[2] = {0, 1};
  const uint32_t cols[2] = {0xFFB000, 0xE1E1E1};
  Guarded n(128, 64);
  draw_back_nine(n.c, 10.3f, gaps, cols, 2);
  CHECK_EQ(n.at(124, 19), c565(0x996900));
  CHECK_EQ(n.at(125, 19), 0);
  CHECK_EQ(n.at(99, 31), c565(scale_rgb(0xE1E1E1, 0.6f)));
  CHECK_EQ(n.at(100, 31), 0);
  // Through the flight only the header band is touched.
  n.fill(0x0841);
  draw_back_nine(n.c, 5.0f, gaps, cols, 2);
  CHECK_EQ(n.at(0, 7), 0);
  CHECK_EQ(n.at(0, 8), 0x0841);
}

static void report_sizes() {
  size_t palettes = sizeof(kBirdPalette) + sizeof(kTrophyPalette) + sizeof(kCrownPalette) + sizeof(kCrowdShirts) +
                    sizeof(kPartyColours);
  printf("golf films: pixel art %zu bytes (body %zu, walk %zu, bird %zu, trophy %zu, crown %zu); palettes %zu bytes; "
         "film table %zu bytes\n",
         kSpriteArtBytes, sizeof(kBodyPx), sizeof(kWalkPx), sizeof(kBirdPx), sizeof(kTrophyPx), sizeof(kCrownPx),
         palettes, sizeof(kFilmSpecs));
}

int main() {
  test_body_art();
  test_walk_bird_trophy_crown_art();
  test_body_paint();
  test_poses();
  test_swing();
  test_trophy_crown_bird_paint();
  test_pin();
  test_crowd();
  test_confetti_and_fireworks();
  test_phases();
  test_ace_geometry();
  test_leader_geometry();
  test_cut_geometry();
  test_tall_geometry();
  test_playoff_geometry();
  test_eagle_geometry();
  test_back_nine_geometry();
  test_birdie_geometry();
  test_text();
  test_paint_in_bounds();
  test_paint_pixels();
  test_birdie_paint();
  report_sizes();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
