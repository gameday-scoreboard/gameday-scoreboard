// Host tests for the golf page (golf_page.h): the scenes setting, the text
// it paints in the panel's fonts, Director, the race's change between two
// reads, the climb chart and movers when the read has what they need, your
// golfer with and without hole scores, and the messages. Boards are built
// by hand from the RSM Classic's round 4 (the race's change: Hojgaard goes
// clear at -14, Koivun and Neergaard birdie to -13), and one is parsed from
// the recorded RSM document; your golfer's holes come from
// fixtures/golf_competitors.json.
//
//   ./build/test_golf_page                 the checks
//   ./build/test_golf_page --frames DIR    also writes frames as PPM pictures
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "espn_parse.h"
#include "espn_parse_impl.h"
#include "golf_page.h"
#include "golf_settings.h"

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
      printf("FAIL %s:%d: %s == %s (%g vs %g)\n", __FILE__, __LINE__, #a, #b,  \
             (double) va, (double) vb);                                        \
    }                                                                          \
  } while (0)

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// ---- A canvas to draw into, and pictures of it ------------------------------

struct Pic {
  int w, h;
  std::vector<uint16_t> px;
  Pic(int w, int h) : w(w), h(h), px((size_t) w * h, 0) {}
  GolfCanvas canvas() { return GolfCanvas{px.data(), w, h, 0}; }
  uint16_t at(int x, int y) const { return px[(size_t) y * w + x]; }
  int lit(int x0, int y0, int x1, int y1) const {
    int n = 0;
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++)
        n += at(x, y) != 0;
    return n;
  }
  int count_in(uint32_t rgb, int x0, int y0, int x1, int y1) const {
    const uint16_t v = ::golf::race_565(rgb);
    int n = 0;
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++)
        n += at(x, y) == v;
    return n;
  }
  int count(uint32_t rgb) const {
    const uint16_t v = ::golf::race_565(rgb);
    int n = 0;
    for (uint16_t p : px)
      n += p == v;
    return n;
  }
};

static const char *g_frames = nullptr;

static void save(const Pic &p, const char *name) {
  if (g_frames == nullptr)
    return;
  char path[512];
  snprintf(path, sizeof(path), "%s/%s.ppm", g_frames, name);
  FILE *f = fopen(path, "wb");
  if (f == nullptr)
    return;
  fprintf(f, "P6\n%d %d\n255\n", p.w, p.h);
  for (uint16_t v : p.px) {
    const unsigned char rgb[3] = {(unsigned char) ((v >> 11) << 3), (unsigned char) (((v >> 5) & 0x3F) << 2),
                                  (unsigned char) ((v & 0x1F) << 3)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

// ---- Boards ------------------------------------------------------------------

enum : uint32_t {
  GREYSERMAN = 101,
  THORBJORNSEN,
  HOJGAARD,
  KOIVUN,
  NEERGAARD,
  LI,
  PENGE,
  VALIMAKI,
  KOEPKA,
};

static GolfRow row(uint16_t pos, uint16_t place, bool tied, uint32_t id, const char *last, const char *score,
                   const char *today, uint8_t thru, bool fav = false) {
  GolfRow r;
  r.pos = pos;
  r.place = place;
  r.tied = tied;
  r.id = id;
  snprintf(r.name, sizeof(r.name), "X. %s", last);
  snprintf(r.last, sizeof(r.last), "%s", last);
  snprintf(r.score, sizeof(r.score), "%s", score);
  snprintf(r.today, sizeof(r.today), "%s", today);
  r.thru = thru;
  r.favorite = fav;
  return r;
}

static GolfBoard rsm_board(bool after, int64_t epoch) {
  GolfBoard b;
  b.valid = true;
  b.league = League::PGA;
  b.state = GolfState::IN;
  b.round_live = true;
  b.round = 4;
  b.read_epoch = epoch;
  snprintf(b.event, sizeof(b.event), "The RSM Classic");
  b.field = 73;
  if (!after) {
    b.rows.push_back(row(1, 1, true, GREYSERMAN, "Greyserman", "-13", "-4", 9));
    b.rows.push_back(row(2, 1, true, THORBJORNSEN, "Thorbjornsen", "-13", "-3", 8));
    b.rows.push_back(row(3, 1, true, HOJGAARD, "Hojgaard", "-13", "-5", 5));
    b.rows.push_back(row(4, 4, true, KOIVUN, "Koivun", "-12", "-2", 6));
    b.rows.push_back(row(5, 4, true, NEERGAARD, "Neergaard-Petersen", "-12", "-1", 7));
    b.rows.push_back(row(6, 4, true, LI, "Li", "-12", "-3", 9));
    b.rows.push_back(row(7, 7, false, PENGE, "Penge", "-11", "-2", 4));
    b.rows.push_back(row(12, 12, true, VALIMAKI, "Valimaki", "-9", "-1", 6, true));
  } else {
    b.rows.push_back(row(1, 1, false, HOJGAARD, "Hojgaard", "-14", "-6", 6));
    b.rows.push_back(row(2, 2, true, GREYSERMAN, "Greyserman", "-13", "-4", 10));
    b.rows.push_back(row(3, 2, true, THORBJORNSEN, "Thorbjornsen", "-13", "-3", 9));
    b.rows.push_back(row(4, 2, true, KOIVUN, "Koivun", "-13", "-3", 7));
    b.rows.push_back(row(5, 2, true, NEERGAARD, "Neergaard-Petersen", "-13", "-2", 8));
    b.rows.push_back(row(6, 6, false, LI, "Li", "-12", "-3", 10));
    b.rows.push_back(row(7, 7, false, PENGE, "Penge", "-11", "-2", 5));
    b.rows.push_back(row(12, 12, true, VALIMAKI, "Valimaki", "-9", "-1", 7, true));
  }
  return b;
}

// Places after rounds 1 to 3, the place the round started in, and the
// rounds to par, as the read will give them (the RSM's real numbers for
// Hojgaard: 17th after round 1, climbing to win)
static std::vector<GolfExtra> rsm_extra() {
  std::vector<GolfExtra> v;
  auto add = [&](uint32_t id, const char *cc, uint8_t a1, uint8_t a2, uint8_t a3, int8_t r1, int8_t r2, int8_t r3) {
    GolfExtra e;
    e.id = id;
    snprintf(e.country, sizeof(e.country), "%s", cc);
    e.after[0] = a1;
    e.after[1] = a2;
    e.after[2] = a3;
    e.round_start = a3;
    e.rounds[0] = r1;
    e.rounds[1] = r2;
    e.rounds[2] = r3;
    v.push_back(e);
  };
  add(HOJGAARD, "den", 17, 8, 6, -3, -4, -1);
  add(GREYSERMAN, "usa", 3, 1, 1, -5, -3, -1);
  add(THORBJORNSEN, "usa", 9, 4, 2, -4, -3, -3);
  add(KOIVUN, "usa", 22, 11, 4, -2, -4, -4);
  add(NEERGAARD, "den", 30, 9, 3, -2, -5, -4);
  add(LI, "chn", 5, 3, 5, -4, -2, -3);
  add(PENGE, "eng", 2, 2, 7, -5, -3, -1);
  add(VALIMAKI, "fin", 40, 20, 14, -1, -3, -4);
  return v;
}

static const uint32_t kFollow[] = {VALIMAKI, KOEPKA};

// ---- Checks ------------------------------------------------------------------

static void test_scene_words() {
  CHECK_EQ(golf_scenes_from("board"), (uint8_t) 1);
  CHECK_EQ(golf_scenes_from("golfer,board"), (uint8_t) 3);
  CHECK_EQ(golf_scenes_from(""), (uint8_t) 0);
  CHECK_EQ(golf_scenes_from("board,board"), (uint8_t) 0);
  CHECK_EQ(golf_scenes_from("board,"), (uint8_t) 0);
  CHECK_EQ(golf_scenes_from("holecam"), (uint8_t) 8);
  CHECK_EQ(golf_scenes_from("map"), (uint8_t) 0);
  CHECK_EQ(golf_scenes_from(nullptr), (uint8_t) 0);
  char t[32];
  golf_scenes_text(3, t, sizeof(t));
  CHECK(strcmp(t, "board,golfer") == 0);
  golf_scenes_text(2, t, sizeof(t));
  CHECK(strcmp(t, "golfer") == 0);
  CHECK_EQ(golf_scenes_from("course,board"), (uint8_t) 5);
  golf_scenes_text(7, t, sizeof(t));
  CHECK(strcmp(t, "board,golfer,course") == 0);
  CHECK(strcmp(golf_scene_key(GolfScene::BOARD), "board") == 0);
  CHECK(strcmp(golf_scene_key(GolfScene::COUNT), "") == 0);
}

static void test_text() {
  // "A" in Spleen 5x8: rows 0x00 0x60 0x90 0x90 0xF0 0x90 0x90 0x00
  Pic p(16, 12);
  GolfCanvas c = p.canvas();
  golf_text(c, 2, 1, "A", 0xFFFFFF);
  CHECK(p.at(2, 1) == 0);     // row 0 empty
  CHECK(p.at(3, 2) != 0);     // .XX.. on row 1
  CHECK(p.at(4, 2) != 0);
  CHECK(p.at(2, 2) == 0);
  CHECK(p.at(2, 5) != 0);     // XXXX. on row 4
  CHECK(p.at(5, 5) != 0);
  CHECK(p.at(6, 5) == 0);
  CHECK_EQ(p.lit(0, 0, 15, 11), 14);
  CHECK_EQ(golf_text_w("-13"), 15);
  CHECK_EQ(golf_text_w("RSM", GolfFont::F12), 18);
  // Right aligned ends at the edge; off the canvas is dropped
  Pic q(16, 8);
  GolfCanvas d = q.canvas();
  golf_text_r(d, 16, 0, "E", 0xFFFFFF);
  CHECK(q.lit(11, 0, 15, 7) > 0);
  CHECK_EQ(q.lit(0, 0, 10, 7), 0);
  golf_text(d, -3, 0, "WW", 0xFFFFFF);  // half off the left edge: no crash
  char s[8];
  golf_par_text(s, sizeof(s), -11);
  CHECK(strcmp(s, "-11") == 0);
  golf_par_text(s, sizeof(s), 0);
  CHECK(strcmp(s, "E") == 0);
  golf_par_text(s, sizeof(s), 4);
  CHECK(strcmp(s, "+4") == 0);
  golf_place_text(s, sizeof(s), 3, true);
  CHECK(strcmp(s, "T3") == 0);
  golf_place_text(s, sizeof(s), 3, false, GolfGone::CUT);
  CHECK(strcmp(s, "CUT") == 0);
  golf_place_text(s, sizeof(s), 0, false);
  CHECK(strcmp(s, "-") == 0);
  CHECK_EQ(golf_score_rgb(-1), kGolfRed);
  CHECK_EQ(golf_score_rgb(0), kGolfWhite);
  CHECK_EQ(golf_score_rgb(2), kGolfBlue);
}

static void test_event_head() {
  GolfBoard b = rsm_board(false, 1);
  char h[32];
  espn::detail::golf_event_head(h, sizeof(h), b, 16);
  CHECK(strcmp(h, "RSM CLASSIC R4") == 0);
  espn::detail::golf_event_head(h, sizeof(h), b, 8);
  CHECK(strcmp(h, "RSM R4") == 0);  // cut, and the space before the cut dropped
  b.state = GolfState::POST;
  espn::detail::golf_event_head(h, sizeof(h), b, 25);
  CHECK(strcmp(h, "RSM CLASSIC FINAL") == 0);
  snprintf(b.event, sizeof(b.event), "Theodore Open");
  espn::detail::golf_event_head(h, sizeof(h), b, 25);
  CHECK(strcmp(h, "THEODORE OPEN FINAL") == 0);  // "The" only as its own word
}

static GolfPageIn page_in(const GolfBoard &b, const std::vector<GolfExtra> *extra, uint32_t now_ms,
                          uint8_t scenes = kGolfAllScenes) {
  GolfPageIn in;
  in.board = &b;
  if (extra != nullptr) {
    in.extra = extra->data();
    in.nextra = (uint8_t) extra->size();
  }
  in.follow = kFollow;
  in.nfollow = 2;
  in.scenes = scenes;
  in.now_ms = now_ms;
  return in;
}

static void test_director() {
  GolfBoard b = rsm_board(false, 100);
  GolfPageState ps;
  Pic p(128, 64);
  GolfCanvas c = p.canvas();
  // Both scenes: the board first, a short loop with no climb data
  GolfPageIn in = page_in(b, nullptr, 1000);
  CHECK(golf_draw(c, in, ps) == GolfScene::BOARD);
  CHECK(!ps.playing);  // the first read has nothing to compare with
  in.now_ms = 1000 + 15400;
  CHECK(golf_draw(c, in, ps) == GolfScene::BOARD);
  in.now_ms = 1000 + 15600;  // 15.5 s: race 8.5 and movers 7
  CHECK(golf_draw(c, in, ps) == GolfScene::GOLFER);
  in.now_ms = 1000 + 15600 + 7900;
  CHECK(golf_draw(c, in, ps) == GolfScene::GOLFER);
  in.now_ms = 1000 + 15600 + 8100;
  CHECK(golf_draw(c, in, ps) == GolfScene::BOARD);

  // With the climb chart's data the board's loop is the full 23 s
  std::vector<GolfExtra> ex = rsm_extra();
  GolfPageState ps2;
  GolfPageIn in2 = page_in(b, &ex, 5000);
  CHECK(golf_draw(c, in2, ps2) == GolfScene::BOARD);
  in2.now_ms = 5000 + 22900;
  CHECK(golf_draw(c, in2, ps2) == GolfScene::BOARD);
  in2.now_ms = 5000 + 23100;
  CHECK(golf_draw(c, in2, ps2) == GolfScene::GOLFER);

  // Your golfer alone with nobody followed on the board: the board instead
  GolfBoard nofav = rsm_board(false, 100);
  nofav.rows.pop_back();
  GolfPageState ps3;
  GolfPageIn in3 = page_in(nofav, nullptr, 1000, 1u << (uint8_t) GolfScene::GOLFER);
  CHECK(golf_draw(c, in3, ps3) == GolfScene::BOARD);
  // ... and once the golfer is back on the board, at the end of the turn
  in3.board = &b;
  in3.now_ms = 1000 + 16000;
  CHECK(golf_draw(c, in3, ps3) == GolfScene::GOLFER);
  in3.now_ms = 1000 + 16000 + 8100;
  CHECK(golf_draw(c, in3, ps3) == GolfScene::GOLFER);  // alone, its turn again

  // The LPGA and DP World Tour get the leaderboard only: no hole scores
  for (League l : {League::LPGA, League::EUR}) {
    GolfBoard other = rsm_board(false, 100);
    other.league = l;
    GolfPageState ps4;
    GolfPageIn in4 = page_in(other, nullptr, 1000);
    CHECK(golf_draw(c, in4, ps4) == GolfScene::BOARD);
    in4.now_ms = 1000 + 15600;
    CHECK(golf_draw(c, in4, ps4) == GolfScene::BOARD);
    GolfPageState ps5;
    GolfPageIn in5 = page_in(other, nullptr, 1000, 1u << (uint8_t) GolfScene::GOLFER);
    CHECK(golf_draw(c, in5, ps5) == GolfScene::BOARD);
  }

  // The board alone takes turn after turn
  GolfPageState ps4;
  GolfPageIn in4 = page_in(b, nullptr, 1000, 1u << (uint8_t) GolfScene::BOARD);
  CHECK(golf_draw(c, in4, ps4) == GolfScene::BOARD);
  in4.now_ms = 1000 + 15600;
  CHECK(golf_draw(c, in4, ps4) == GolfScene::BOARD);
  CHECK_EQ(ps4.since_ms, (uint32_t) (1000 + 15600));

  // No board scored yet: nothing to show
  GolfBoard empty;
  empty.valid = true;
  GolfPageState ps5;
  GolfPageIn in5 = page_in(empty, nullptr, 1000);
  CHECK(golf_draw(c, in5, ps5) == GolfScene::COUNT);
  CHECK(p.lit(0, 0, 127, 63) > 0);  // says so
}

static void test_race_change() {
  GolfBoard before = rsm_board(false, 100), after = rsm_board(true, 400);
  GolfPageState ps;
  Pic p(128, 64);
  GolfCanvas c = p.canvas();
  GolfPageIn in = page_in(before, nullptr, 1000, 1u << (uint8_t) GolfScene::BOARD);
  golf_draw(c, in, ps);
  CHECK_EQ((int) ps.nnow, 8);
  CHECK(!ps.change);
  // A new read mid-turn waits for the next turn of the board
  in.board = &after;
  in.now_ms = 3000;
  golf_draw(c, in, ps);
  CHECK(ps.change);
  CHECK(!ps.playing);
  CHECK_EQ((int) ps.nbefore, 8);
  CHECK_EQ(ps.now[0].id, (uint32_t) HOJGAARD);
  in.now_ms = 1000 + 15600;  // the next turn plays it
  golf_draw(c, in, ps);
  CHECK(ps.playing);
  CHECK(!ps.change);
  // The same read again changes nothing
  in.now_ms = 1000 + 15700;
  golf_draw(c, in, ps);
  CHECK(!ps.change);

  // Before the change (worked out from golf_spotlight.h's layout): Greyserman
  // on the strip, T1, his name white and -13 in red twice the size;
  // Thorbjornsen and Hojgaard level with him, so both balls are at the cup:
  // 3 x 3 at x 99, rows 41 and 55.
  const uint32_t turn = ps.since_ms;
  const uint16_t ball = ::golf::race_565(::golf::kRaceBall);
  in.now_ms = turn + 3000;
  golf_draw(c, in, ps);
  save(p, "race_before_128");
  CHECK_EQ(p.count_in(kGolfGold, 0, 34, 127, 34), 128);  // the gold line under the strip
  CHECK(p.count_in(kGolfWhite, 22, 2, 77, 17) > 80);     // GREYSER
  CHECK(p.count_in(kGolfGold, 22, 20, 33, 31) > 10);     // T1
  CHECK(p.count_in(kGolfRed, 80, 1, 127, 32) > 100);
  CHECK(p.at(99, 41) == ball && p.at(101, 43) == ball);
  CHECK(p.at(99, 55) == ball && p.at(101, 57) == ball);
  // At 4.0 s (int(4.0 * 4) = 16, even) Hojgaard, who birdied, is on his way
  // up with his name in gold, and the strip hasn't changed hands yet
  in.now_ms = turn + 4000;
  golf_draw(c, in, ps);
  save(p, "race_change_4000_128");
  CHECK(p.count_in(kGolfGold, 0, 35, 41, 63) > 20);
  // Half way (0.5 at 4.5 s) the strip has rolled 17 px: Greyserman's T1 is at
  // its top (y 3), Hojgaard's name coming in under it (y 19)
  in.now_ms = turn + 4500;
  golf_draw(c, in, ps);
  save(p, "race_change_4500_128");
  CHECK_EQ(p.count_in(kGolfGold, 0, 34, 127, 34), 128);
  CHECK(p.count_in(kGolfGold, 22, 3, 33, 14) > 10);
  CHECK(p.count_in(kGolfWhite, 22, 19, 77, 33) > 80);
  // After it Hojgaard has the strip, first alone, and the next two are a
  // stroke (6 px) back
  in.now_ms = turn + 8000;
  golf_draw(c, in, ps);
  save(p, "race_after_128");
  CHECK_EQ(p.count_in(kGolfGold, 28, 20, 40, 31), 0);  // "1" ends at x 27, "T1" would not
  CHECK(p.at(93, 41) == ball && p.at(93, 55) == ball);
  CHECK(p.at(99, 41) != ball && p.at(99, 55) != ball);
  CHECK(p.count_in(kGolfWhite, 0, 37, 41, 48) > 40);   // GREYSER
  CHECK(p.count_in(kGolfRed, 108, 37, 127, 48) > 15);  // -13
  // Valimaki is followed but 12th: not in the race
  CHECK_EQ(p.count(kGolferColours[0]), 0);

  // On a single panel: the words over each mowed lane, the ball 2 x 2 on
  // rows 43 and 59, a stroke back at x 50
  Pic s(64, 64);
  GolfCanvas sc = s.canvas();
  golf_draw(sc, in, ps);
  save(s, "race_after_64");
  CHECK_EQ(s.count_in(kGolfGold, 0, 30, 63, 30), 64);
  CHECK(s.at(50, 43) == ball && s.at(51, 44) == ball && s.at(50, 59) == ball);
  CHECK(s.at(56, 43) != ball);
  CHECK(s.count_in(kGolfWhite, 0, 31, 29, 42) > 30);  // GREYS
  CHECK(s.count_in(kGolfRed, 46, 31, 63, 42) > 15);
}

// A read that lands with the board up, on one panel and on 128 x 64: the
// pictures for the rest of the turn are the ones a panel that never got the
// read draws, the next turn plays the change, and the one after it doesn't.
static void test_change_seen_once() {
  const GolfBoard before = rsm_board(false, 100), after = rsm_board(true, 400);
  std::vector<GolfExtra> ex = rsm_extra();
  const uint8_t board = 1u << (uint8_t) GolfScene::BOARD;
  for (int w : {128, 64})
    for (const bool climb : {false, true}) {
      const std::vector<GolfExtra> *extra = climb ? &ex : nullptr;
      const uint32_t loop = climb ? 23000 : 15500;
      for (uint32_t lands : {200u, 2000u, 4500u, 8000u, 9000u, 12000u}) {
        GolfPageState ps, quiet;
        Pic p(w, 64), q(w, 64);
        GolfCanvas c = p.canvas(), qc = q.canvas();
        GolfPageIn in = page_in(before, extra, 1000, board), qin = in;
        golf_draw(c, in, ps);
        golf_draw(qc, qin, quiet);
        in.board = &after;
        int frames = 0, same = 0;
        for (uint32_t t = lands; t < loop; t += 100, frames++) {
          in.now_ms = qin.now_ms = 1000 + t;
          golf_draw(c, in, ps);
          golf_draw(qc, qin, quiet);
          // Movers today's bottom line is about the round, not the places
          const int rows = t >= loop - 7000 ? 55 : 64;
          same += std::equal(p.px.begin(), p.px.begin() + rows * w, q.px.begin());
        }
        CHECK(frames > 30);
        CHECK_EQ(same, frames);
        CHECK(!ps.playing);

        // The next turn opens on the old leader, tied, and ends on the new one
        // alone: gold in the strip past a "1" (x 27 on 128 wide, 21 on 64).
        const int x0 = w == 128 ? 28 : 22, x1 = w == 128 ? 40 : 26, y0 = w == 128 ? 20 : 17, y1 = w == 128 ? 31 : 24;
        const auto tied = [&](uint32_t ms) {
          in.now_ms = ms;
          golf_draw(c, in, ps);
          return p.count_in(kGolfGold, x0, y0, x1, y1) > 5;
        };
        const uint32_t next = 1000 + loop;
        CHECK(tied(next));
        CHECK(ps.playing && !ps.change);
        CHECK(tied(next + 3000));
        CHECK(!tied(next + 8000));
        for (uint32_t t = 0; t < 8500; t += 100)
          CHECK(!tied(next + loop + t));
        CHECK(!ps.playing);
      }
    }
}

// A film over the board has told the change: the scene comes back on the new
// leader and stays there.
static void test_change_after_film() {
  const GolfBoard before = rsm_board(false, 100), after = rsm_board(true, 400);
  for (int w : {128, 64}) {
    GolfPageState ps;
    Pic p(w, 64), fresh(w, 64);
    GolfCanvas c = p.canvas(), fc = fresh.canvas();
    GolfPageIn in = page_in(before, nullptr, 1000, 1u << (uint8_t) GolfScene::BOARD);
    in.moments = true;
    golf_draw(c, in, ps);
    in.board = &after;
    in.now_ms = 3000;
    GolfFilmCue lead;
    lead.film = ::golf::Film::kNewLeader;
    lead.league = League::PGA;
    lead.id = HOJGAARD;
    lead.total = -14;
    lead.at_ms = in.now_ms;
    lead.dur = ::golf::film_duration(::golf::Film::kNewLeader);
    golf_film_push(ps, lead);
    golf_draw(c, in, ps);
    CHECK(ps.film.film == ::golf::Film::kNewLeader);
    // What a panel that starts on the new read draws
    GolfPageState start;
    GolfPageIn fin = page_in(after, nullptr, 1000, 1u << (uint8_t) GolfScene::BOARD);
    golf_draw(fc, fin, start);
    const uint32_t back = 3000 + (uint32_t) (lead.dur * 1000) + 10;
    in.now_ms = back;
    golf_draw(c, in, ps);
    CHECK(ps.film.film == ::golf::Film::kCount);
    for (uint32_t t = 0; t < 2 * 15500; t += 500) {
      in.now_ms = back + t;
      fin.now_ms = 1000 + t;
      golf_draw(c, in, ps);
      golf_draw(fc, fin, start);
      if (t % 15500 < 8500)
        CHECK(p.px == fresh.px);
    }
  }
}

// Whether a film on scene `up` told the change: a new leader's or a playoff's
// anywhere, any other film only over the board. Every screen size.
static void test_which_films_tell_the_change() {
  const GolfBoard before = rsm_board(false, 100), after = rsm_board(true, 400);
  for (const auto &size : {std::pair<int, int>{64, 64}, {128, 64}, {128, 128}, {256, 64}})
    for (const GolfScene up : {GolfScene::BOARD, GolfScene::GOLFER})
      for (const ::golf::Film which : {::golf::Film::kNewLeader, ::golf::Film::kPlayoff, ::golf::Film::kEagle}) {
        GolfPageState ps;
        Pic p(size.first, size.second);
        GolfCanvas c = p.canvas();
        GolfPageIn in = page_in(before, nullptr, 1000, 1u << (uint8_t) up);
        in.moments = true;
        golf_draw(c, in, ps);
        CHECK(ps.scene == up);
        in.board = &after;
        in.now_ms = 3000;
        GolfFilmCue cue;
        cue.film = which;
        cue.league = League::PGA;
        cue.id = HOJGAARD;
        cue.total = -14;
        cue.at_ms = in.now_ms;
        cue.dur = ::golf::film_duration(which);
        golf_film_push(ps, cue);
        golf_draw(c, in, ps);
        CHECK(ps.film.film == which);
        CHECK(ps.change);
        in.now_ms += 100;
        golf_draw(c, in, ps);
        CHECK_EQ(ps.change, which == ::golf::Film::kEagle && up != GolfScene::BOARD);
      }
}

// The old leader is out of the new read: nothing can be kept, so the new rows
// go on at once and the next turn doesn't play them in again.
static void test_change_without_old_leader() {
  const GolfBoard before = rsm_board(false, 100);
  GolfBoard gone = rsm_board(true, 400), strangers = gone;
  gone.rows.erase(gone.rows.begin() + 1);  // Greyserman
  for (GolfRow &r : strangers.rows)
    r.id += 1000;
  for (int w : {128, 64})
    for (const GolfBoard *b : {&gone, &strangers}) {
      GolfPageState ps, start;
      Pic p(w, 64), fresh(w, 64);
      GolfCanvas c = p.canvas(), fc = fresh.canvas();
      GolfPageIn in = page_in(before, nullptr, 1000, 1u << (uint8_t) GolfScene::BOARD);
      golf_draw(c, in, ps);
      GolfPageIn fin = page_in(*b, nullptr, 1000, in.scenes);
      golf_draw(fc, fin, start);
      in.board = b;
      for (uint32_t t = 2000; t < 15500 + 8500; t += 500) {
        in.now_ms = fin.now_ms = 1000 + t;
        golf_draw(c, in, ps);
        golf_draw(fc, fin, start);
        CHECK(p.px == fresh.px);
        CHECK(!ps.playing && !ps.change);
      }
    }
}

// A second read while the rows are held, as a changed favorite asks for: the
// rows stay as they were, and the next turn plays the change from them. One
// that takes the change back leaves nothing to play.
static void test_second_read_while_held() {
  const GolfBoard before = rsm_board(false, 100), after = rsm_board(true, 400);
  const GolfBoard again = rsm_board(true, 430), back = rsm_board(false, 430);
  for (int w : {128, 64})
    for (const GolfBoard *second : {&again, &back}) {
      GolfPageState ps, quiet;
      Pic p(w, 64), q(w, 64);
      GolfCanvas c = p.canvas(), qc = q.canvas();
      GolfPageIn in = page_in(before, nullptr, 1000, 1u << (uint8_t) GolfScene::BOARD), qin = in;
      golf_draw(c, in, ps);
      golf_draw(qc, qin, quiet);
      for (uint32_t t = 2000; t < 15500; t += 500) {
        in.board = t < 4000 ? &after : second;
        in.now_ms = qin.now_ms = 1000 + t;
        golf_draw(c, in, ps);
        golf_draw(qc, qin, quiet);
        const int rows = t >= 8500 ? 55 : 64;  // the bottom line is the newest read's
        CHECK(std::equal(p.px.begin(), p.px.begin() + rows * w, q.px.begin()));
      }
      in.now_ms = 1000 + 15500;
      golf_draw(c, in, ps);
      CHECK_EQ(ps.playing, second == &again);
      CHECK_EQ(ps.before[ps.order_before[0]].id, (uint32_t) GREYSERMAN);
    }
}

// While the rows are held, the chart is judged by the golfers it draws. Fifth
// place changes hands, and one of the two has no places for rounds 1 to 3.
static void test_held_climb() {
  GolfBoard before = rsm_board(false, 100), after = rsm_board(false, 400);
  std::swap(after.rows[4], after.rows[5]);
  snprintf(after.rows[4].score, sizeof(after.rows[4].score), "-13");
  for (const uint32_t lacks : {(uint32_t) NEERGAARD, (uint32_t) LI}) {
    std::vector<GolfExtra> ex = rsm_extra();
    for (GolfExtra &e : ex)
      if (e.id == lacks)
        e.after[1] = 0;
    const bool climb = lacks == LI;  // Neergaard-Petersen is fifth until the change
    GolfPageState ps;
    Pic p(128, 64);
    GolfCanvas c = p.canvas();
    GolfPageIn in = page_in(before, &ex, 1000, 1u << (uint8_t) GolfScene::BOARD);
    golf_draw(c, in, ps);
    CHECK_EQ(espn::detail::golf_climb_ready(in, ps), climb);
    in.board = &after;
    in.now_ms = 3000;
    golf_draw(c, in, ps);
    CHECK(ps.held);
    CHECK_EQ(espn::detail::golf_climb_ready(in, ps), climb);
    in.now_ms = 1000 + (climb ? 23000 : 15500);
    golf_draw(c, in, ps);
    CHECK(ps.playing && !ps.held);
    CHECK_EQ(espn::detail::golf_climb_ready(in, ps), !climb);
  }
}

// Movers today while the rows are held: today's score is the one the read
// before gave, whatever the new read did to it, and the bottom line is the
// newest read's.
static void test_held_movers() {
  const GolfBoard before = rsm_board(false, 100);
  GolfBoard after = rsm_board(true, 400);
  after.rows[1].today[0] = '\0';                                         // Greyserman's round left out
  snprintf(after.rows[2].score, sizeof(after.rows[2].score), "-14");  // an earlier round put right
  GolfPageState ps, quiet, start;
  Pic p(128, 64), q(128, 64), fresh(128, 64);
  GolfCanvas c = p.canvas(), qc = q.canvas(), fc = fresh.canvas();
  GolfPageIn in = page_in(before, nullptr, 1000, 1u << (uint8_t) GolfScene::BOARD), qin = in;
  GolfPageIn fin = page_in(after, nullptr, 1000, in.scenes);
  golf_draw(c, in, ps);
  golf_draw(qc, qin, quiet);
  golf_draw(fc, fin, start);
  in.board = &after;
  for (uint32_t t = 3000; t < 15500; t += 500) {
    in.now_ms = qin.now_ms = fin.now_ms = 1000 + t;
    golf_draw(c, in, ps);
    golf_draw(qc, qin, quiet);
    golf_draw(fc, fin, start);
    CHECK(ps.held);
    CHECK(std::equal(p.px.begin(), p.px.begin() + 55 * 128, q.px.begin()));
    if (t >= 8500)
      CHECK(std::equal(p.px.begin() + 55 * 128, p.px.end(), fresh.px.begin() + 55 * 128));
  }
  // The leader's holes are the first of the bottom line's parts
  CHECK(!std::equal(p.px.begin() + 55 * 128, p.px.end(), q.px.begin() + 55 * 128));
}

// Three golfers and the read's round, for the Spotlight race
static GolfBoard spot_board(int64_t epoch, std::vector<GolfRow> rows) {
  GolfBoard b = rsm_board(false, epoch);
  b.rows.clear();
  for (GolfRow &r : rows) {
    r.scores.start_hole = 1;
    r.scores.current_round = 4;
    b.rows.push_back(r);
  }
  return b;
}

// Plays `reads` one after the other, the last one's change included, and
// returns the frame t seconds into the race that plays it.
static Pic spot_race(const std::vector<GolfBoard> &reads, float t, int w, const char *name = nullptr) {
  GolfPageState ps;
  Pic p(w, 64);
  GolfCanvas c = p.canvas();
  GolfPageIn in = page_in(reads[0], nullptr, 1000, 1u << (uint8_t) GolfScene::BOARD);
  for (const GolfBoard &b : reads) {
    in.board = &b;
    golf_draw(c, in, ps);
  }
  in.now_ms = 1000 + 15600;  // past the first turn: the next one plays the change
  golf_draw(c, in, ps);
  in.now_ms += (uint32_t) (t * 1000);
  golf_draw(c, in, ps);
  if (name != nullptr)
    save(p, name);
  return p;
}

static void test_spotlight_ties() {
  const GolfRow g17 = row(1, 1, false, GREYSERMAN, "Greyserman", "-17", "-4", 14),
                g16 = row(1, 1, true, GREYSERMAN, "Greyserman", "-16", "-3", 15),
                g16n = row(2, 1, true, GREYSERMAN, "Greyserman", "-16", "-3", 15),
                li2 = row(2, 2, false, LI, "Li", "-16", "-3", 15), li = row(2, 1, true, LI, "Li", "-16", "-3", 15),
                li1 = row(1, 1, true, LI, "Li", "-16", "-3", 15), p15 = row(3, 3, false, PENGE, "Penge", "-15", "-2", 12),
                p14 = row(3, 3, false, PENGE, "Penge", "-14", "-1", 13);
  // ESPN lists the tied leaders the other way round, and Penge bogeys so the
  // race has a change to play: nobody passed Greyserman, so he keeps the
  // strip all the way through, and the picture is the one ESPN's old order
  // gives.
  const GolfBoard tie = spot_board(100, {g16, li, p15});
  const GolfBoard same = spot_board(400, {g16, li, p14}), swapped = spot_board(400, {li1, g16n, p14});
  for (int w : {128, 64})
    for (float t : {3.0f, 4.0f, 4.5f, 5.0f, 5.7f, 8.0f})
      CHECK(spot_race({tie, same}, t, w).px == spot_race({tie, swapped}, t, w).px);
  // He still has it at the read after that one
  const GolfBoard later = spot_board(700, {li1, g16n, p15});
  CHECK(spot_race({tie, swapped, later}, 8.0f, 128).count_in(kGolfWhite, 40, 2, 77, 17) > 40);  // GREYSER is past x 40, LI isn't
  // Penge's bogey: his -14 flashes blue, lit at 6.1 s (int(6.1 * 4) = 24, even)
  // and not at 5.8 s (23)
  CHECK(spot_race({tie, same}, 5.8f, 128).count_in(kGolfBlue, 108, 51, 127, 63) == 0);
  CHECK(spot_race({tie, same}, 6.1f, 128).count_in(kGolfBlue, 108, 51, 127, 63) > 15);

  // Greyserman bogeys back to Li, who was there first: Li takes the strip,
  // whichever of them ESPN lists first
  const GolfBoard lead = spot_board(100, {g17, li2, p15});
  for (const GolfBoard &now : {tie, spot_board(400, {li1, g16n, p15})}) {
    GolfBoard b = now;
    b.read_epoch = 400;
    const Pic p = spot_race({lead, b}, 8.0f, 128, "race_level_128");
    CHECK_EQ(p.count_in(kGolfWhite, 40, 2, 77, 17), 0);
    CHECK(p.count_in(kGolfWhite, 22, 2, 37, 17) > 15);
    CHECK(p.count_in(kGolfWhite, 6, 3, 19, 14) > 5);  // the 16th on his flag
    CHECK(p.at(99, 41) == ::golf::race_565(::golf::kRaceBall));  // Greyserman level
    CHECK(p.at(93, 55) == ::golf::race_565(::golf::kRaceBall));  // Penge one back
    // A single panel says T1 too: the 1 is at x 22 to 26, after the T
    const Pic s = spot_race({lead, b}, 8.0f, 64, "race_level_64");
    CHECK(s.count_in(kGolfGold, 17, 17, 21, 24) > 5);
    CHECK(s.count_in(kGolfGold, 22, 17, 26, 24) > 5);
  }

  // A playoff's winner takes the strip, though the total is the same: they
  // roll up into it like any new leader
  const GolfBoard won = spot_board(400, {row(1, 1, false, LI, "Li", "-16", "-3", 18),
                                         row(2, 2, false, GREYSERMAN, "Greyserman", "-16", "-3", 18), p15});
  CHECK(spot_race({tie, won}, 3.0f, 128).count_in(kGolfWhite, 40, 2, 77, 17) > 40);
  CHECK_EQ(spot_race({tie, won}, 8.0f, 128).count_in(kGolfWhite, 40, 2, 77, 17), 0);
  // A read that only lists the tied leaders the other way round has no
  // change to play
  {
    GolfPageState ps;
    GolfBoard other = spot_board(400, {li1, g16n, p15});
    espn::detail::golf_take_read(ps, tie);
    espn::detail::golf_take_read(ps, other);
    CHECK(!ps.change);
    CHECK_EQ(ps.now[ps.order[0]].id, (uint32_t) GREYSERMAN);
  }

  // The leader withdraws: the next golfer has the strip and nobody is drawn
  // in their place
  GolfRow out = row(3, 0, false, GREYSERMAN, "Greyserman", "-17", "", 0);
  out.gone = GolfGone::LEFT;
  const Pic wd = spot_race({lead, spot_board(400, {li, p14, out})}, 3.0f, 128);
  CHECK_EQ(wd.count_in(kGolfWhite, 40, 2, 77, 17), 0);
  CHECK(wd.count_in(kGolfWhite, 22, 2, 37, 17) > 15);
  CHECK(wd.count_in(kGolfWhite, 0, 37, 29, 48) > 30);  // PENGE in the first lane
  CHECK_EQ(wd.lit(0, 50, 41, 63), 0);                  // the second lane's name: nobody

  // One golfer on the board, and one a long way back: the ball waits at the
  // lane's start (x 44), not over the name
  const Pic one = spot_race({spot_board(100, {g17})}, 8.0f, 128);
  CHECK_EQ(one.lit(0, 35, 127, 63), 0);
  const Pic far = spot_race({spot_board(100, {g17, row(2, 2, false, LI, "Li", "+2", "E", 3)})}, 8.0f, 128);
  CHECK(far.at(44, 41) == ::golf::race_565(::golf::kRaceBall));
  // Over par: the score is blue, so a bogey flashes it white
  const Pic over = spot_race({spot_board(100, {g17, row(2, 2, false, LI, "Li", "+1", "E", 3)}),
                              spot_board(400, {g17, row(2, 2, false, LI, "Li", "+2", "E", 4)})}, 6.1f, 128);
  CHECK(over.count_in(kGolfWhite, 108, 37, 127, 48) > 10);
  CHECK_EQ(over.count_in(kGolfBlue, 108, 37, 127, 48), 0);
}

// ---- The Broadcast table (golf_broadcast.h) ----------------------------------

// A board of these rows, a few of them with their countries; lead_n is ESPN's
// count of golfers in first place
static GolfBoard table_board(int64_t epoch, std::vector<GolfRow> rows, uint16_t lead_n = 0) {
  static const std::pair<uint32_t, const char *> kFrom[] = {{HOJGAARD, "den"}, {GREYSERMAN, "usa"}, {VALIMAKI, "fin"}};
  GolfBoard b = rsm_board(false, epoch);
  b.rows.clear();
  b.lead_n = lead_n;
  for (GolfRow &r : rows) {
    for (const auto &f : kFrom)
      if (f.first == r.id)
        snprintf(r.scores.country.data(), r.scores.country.size(), "%s", f.second);
    b.rows.push_back(r);
  }
  return b;
}

// The page over one read, then the ones read() lands on it. The page keeps a
// pointer to the board, so each has to outlive it.
struct TablePage {
  GolfPageState ps;
  Pic p;
  GolfCanvas c;
  GolfPageIn in;
  TablePage(bool square, GolfBoard &&first) = delete;
  TablePage(bool square, const GolfBoard &first) : p(square ? 128 : 256, square ? 128 : 64), c(p.canvas()) {
    this->in = page_in(first, nullptr, 1000, 1u << (uint8_t) GolfScene::BOARD);
    this->at(0);
  }
  // `s` seconds into this turn
  const Pic &at(float s) {
    this->in.now_ms = (this->ps.since_ms != 0 ? this->ps.since_ms : 1000) + (uint32_t) (s * 1000 + 0.5f);
    golf_draw(this->c, this->in, this->ps);
    return this->p;
  }
  const Pic &read(const GolfBoard &b, float s) {
    this->in.board = &b;
    return this->at(s);
  }
  void next_turn() { this->at(15.6f); }
};

// Whether `s` in the 8 px letters is painted in rgb with its top left at (x, y)
static bool reads8(const Pic &p, int x, int y, const char *s, uint32_t rgb) {
  Pic ref(p.w, p.h);
  GolfCanvas c = ref.canvas();
  golf_text(c, x, y, s, rgb);
  const uint16_t v = ::golf::race_565(rgb);
  for (int yy = y; yy < y + 8; yy++)
    for (int xx = x; xx < x + golf_text_w(s) - 1; xx++)
      if ((p.at(xx, yy) == v) != (ref.at(xx, yy) == v))
        return false;
  return true;
}

static void test_broadcast_change() {
  const uint16_t gold = ::golf::race_565(kGolfGold), gold_row = ::golf::race_565(kGolfTableGold),
                 plain = ::golf::race_565(kGolfTableRow), alt = ::golf::race_565(kGolfTableRowAlt),
                 red = ::golf::race_565(kGolfTableUnder);
  const GolfBoard tie = table_board(100, {row(1, 1, true, GREYSERMAN, "Greyserman", "-13", "-4", 9),
                                          row(2, 1, true, THORBJORNSEN, "Thorbjornsen", "-13", "-3", 8),
                                          row(3, 1, true, HOJGAARD, "Hojgaard", "-13", "-5", 5),
                                          row(4, 4, false, KOIVUN, "Koivun", "-12", "-2", 6),
                                          row(5, 5, false, VALIMAKI, "Valimaki", "-11", "-2", 18, true),
                                          row(6, 6, false, LI, "Li", "-10", "-3", 9),
                                          row(7, 7, false, PENGE, "Penge", "-9", "-2", 4)});
  // Hojgaard birdies to lead alone; Penge birdies past Li, who bogeys off the
  // board's rows
  const GolfBoard solo = table_board(400, {row(1, 1, false, HOJGAARD, "Hojgaard", "-14", "-6", 6),
                                           row(2, 2, true, GREYSERMAN, "Greyserman", "-13", "-4", 10),
                                           row(3, 2, true, THORBJORNSEN, "Thorbjornsen", "-13", "-3", 9),
                                           row(4, 4, false, KOIVUN, "Koivun", "-12", "-2", 7),
                                           row(5, 5, false, VALIMAKI, "Valimaki", "-11", "-2", 18, true),
                                           row(6, 6, false, PENGE, "Penge", "-10", "-3", 5)});
  {
    TablePage sq(true, tie);
    const Pic even = sq.at(1.0f);
    save(even, "table_tie_square");
    // Rows 16 px apart from y 33: three gold ones with a gold T1 at x 3, then
    // the plain and the lighter in turn. x 19 is between the place and the flag.
    for (int i = 0; i < 6; i++) {
      CHECK_EQ(even.at(19, 33 + i * 16), i < 3 ? gold_row : i % 2 ? alt : plain);
      CHECK_EQ(even.at(3, 34 + i * 16) == gold, i < 3);
      CHECK_EQ(even.at(107, 34 + i * 16), red);
      CHECK_EQ(even.at(19, 32 + i * 16), 0);  // the gap over it
    }
    CHECK(reads8(even, 4, 24, "POS", kGolfTableGrey));
    // Valimaki is followed: an edge and his name in his colour, F for a round done
    CHECK_EQ(even.count_in(kGolferColours[0], 0, 97, 1, 111), 30);
    CHECK(even.count_in(kGolferColours[0], 31, 97, 90, 111) > 60);
    // The read that breaks the tie lands with the table up: nothing moves
    CHECK(sq.read(solo, 3.0f).px == even.px);
    CHECK(sq.at(8.0f).px == even.px);
    // The next turn plays it: still at 3.6 s, moving at 3.85, done at 4.1
    sq.next_turn();
    CHECK(sq.at(3.6f).px == even.px);
    const Pic half = sq.at(3.85f);
    save(half, "table_opening_square");
    CHECK(half.px != even.px);
    CHECK(half.at(19, 28) != 0);  // half way from y 33 to y 23
    CHECK_EQ(half.at(19, 27), 0);
    const Pic after = sq.at(8.0f);
    save(after, "table_solo_square");
    // The taller row: y 23 to 50, a gold place 13 wide and a total 38 wide
    CHECK_EQ(after.at(1, 24), gold);
    CHECK_EQ(after.at(1, 49), gold);
    CHECK_EQ(after.at(89, 24), red);
    CHECK_EQ(after.at(126, 49), red);
    CHECK_EQ(after.lit(0, 51, 127, 52), 0);
    CHECK(reads8(after, 28, 40, "THRU 6", kGolfWhite));
    CHECK_EQ(after.at(3, 54), ::golf::race_565(kGolfTableLevel));  // T2 isn't gold
    // His total and Penge's changed: they blink until 7 s (int(6.0 * 4) = 24,
    // int(6.3 * 4) = 25), the ones who stood still don't
    const Pic lit = sq.at(6.0f);
    CHECK_EQ(lit.at(89, 24), ::golf::race_565(kGolfWhite));
    CHECK_EQ(lit.at(107, 54), red);
    CHECK_EQ(lit.at(107, 114), ::golf::race_565(kGolfWhite));  // Penge, seventh before
    CHECK_EQ(sq.at(6.3f).at(89, 24), red);
    // A tie again: the row closes
    const GolfBoard again = table_board(700, {row(1, 1, true, HOJGAARD, "Hojgaard", "-14", "-6", 7),
                                              row(2, 1, true, GREYSERMAN, "Greyserman", "-14", "-5", 11),
                                              row(3, 3, false, THORBJORNSEN, "Thorbjornsen", "-13", "-3", 10)});
    CHECK(sq.read(again, 8.2f).px == after.px);
    sq.next_turn();
    const Pic closing = sq.at(3.85f);
    save(closing, "table_closing_square");
    CHECK(closing.at(19, 28) != 0);
    CHECK_EQ(closing.at(19, 27), 0);
    CHECK_EQ(sq.at(8.0f).at(19, 49), gold_row);  // Greyserman level with him
    CHECK_EQ(sq.at(8.0f).at(19, 65), plain);
    CHECK_EQ(sq.at(8.0f).lit(0, 81, 127, 127), 0);  // three golfers, nobody under them
  }
  {
    // Another read with the same scores, before the turn that plays the change
    // or in the middle of it (a favorites edit asks for one): every frame is
    // the one the page draws without it.
    GolfBoard repeat = solo;
    repeat.read_epoch = 500;
    for (bool square : {true, false})
      for (float lands : {5.0f, 3.85f}) {
        const bool waiting = lands == 5.0f;
        TablePage once(square, tie), twice(square, tie);
        once.read(solo, 3.0f);
        twice.read(solo, 3.0f);
        if (waiting)
          CHECK(twice.read(repeat, lands).px == once.at(lands).px);
        once.next_turn();
        twice.next_turn();
        for (float t : {1.0f, 3.6f, 3.85f, 4.1f, 6.0f, 6.3f, 8.0f}) {
          const Pic want = once.at(t);
          if (!waiting && t == lands)
            twice.read(repeat, t);
          CHECK(twice.at(t).px == want.px);
        }
        once.next_turn();
        twice.next_turn();
        CHECK(twice.at(3.85f).px == once.at(3.85f).px);  // played once, not again
        const Pic still = twice.at(3.85f);
        CHECK(still.px == twice.at(8.0f).px);
      }
    // The same in the middle of the roll when the read brings a golfer from far
    // down, as following one does, and when the next read has let them go
    GolfBoard more = solo;
    more.read_epoch = 500;
    more.rows.push_back(row(30, 30, false, KOEPKA, "Koepka", "+2", "E", 9));
    for (bool square : {true, false}) {
      TablePage once(square, tie), twice(square, tie);
      once.read(solo, 3.0f);
      twice.read(solo, 3.0f);
      once.next_turn();
      twice.next_turn();
      twice.read(more, 3.85f);
      CHECK(twice.p.px == once.at(3.85f).px);
      GolfBoard less = solo;
      less.read_epoch = 600;
      twice.read(less, 3.9f);
      CHECK(twice.p.px == once.at(3.9f).px);
      CHECK(twice.at(6.0f).px == once.at(6.0f).px);
      // One who comes in on the table is a change of its own
      more.rows.back() = row(1, 1, false, KOEPKA, "Koepka", "-20", "-9", 9);
      more.read_epoch = 700;
      twice.read(more, 6.1f);
      CHECK(twice.ps.change);
      more.rows.back() = row(30, 30, false, KOEPKA, "Koepka", "+2", "E", 9);
      more.read_epoch = 500;
      twice.in.board = &solo;
    }
  }
  {
    // Two reads before the turn that plays them: Li gets to -11 first and Penge
    // joins at the next read, so Li keeps first place though Penge began ahead
    GolfPageState ps;
    const GolfBoard one = table_board(100, {row(1, 1, false, PENGE, "Penge", "-10", "-2", 5),
                                            row(2, 2, false, LI, "Li", "-9", "-1", 5)});
    const GolfBoard two = table_board(200, {row(1, 1, false, LI, "Li", "-11", "-3", 7),
                                            row(2, 2, false, PENGE, "Penge", "-10", "-2", 6)});
    const GolfBoard three = table_board(300, {row(1, 1, true, PENGE, "Penge", "-11", "-3", 7),
                                              row(2, 1, true, LI, "Li", "-11", "-3", 8)});
    for (const GolfBoard *b : {&one, &two, &three})
      espn::detail::golf_take_read(ps, *b);
    CHECK(ps.change);
    CHECK_EQ(ps.now[ps.order[0]].id, (uint32_t) LI);
    CHECK_EQ(ps.before[ps.order_before[0]].id, (uint32_t) PENGE);  // what the table still shows
  }
  {
    TablePage st(false, tie);
    const Pic even = st.at(1.0f);
    save(even, "table_tie_strip");
    // Two columns of three, 17 px apart from y 14, the second from x 129
    for (int i = 0; i < 6; i++)
      CHECK_EQ(even.at(19 + i / 3 * 129, 14 + i % 3 * 17), i < 3 ? gold_row : i % 2 ? alt : plain);
    CHECK(st.read(solo, 3.0f).px == even.px);
    st.next_turn();
    const Pic half = st.at(3.85f);
    save(half, "table_opening_strip");
    const Pic after = st.at(8.0f);
    save(after, "table_solo_strip");
    CHECK_EQ(after.at(1, 15), gold);
    CHECK_EQ(after.at(1, 45), gold);  // 33 tall, over the second cell
    CHECK_EQ(after.at(125, 45), red);
    CHECK_EQ(after.at(3, 49), ::golf::race_565(kGolfTableLevel));  // T2 under it
    // Five golfers: Valimaki, fifth, is the last at the right
    CHECK_EQ(after.count_in(kGolferColours[0], 129, 48, 130, 63), 32);
  }
}

static void test_broadcast_big_tie() {
  // Eight level after a first round: seven on the board's rows here, ESPN's
  // count says eight
  std::vector<GolfRow> rows;
  const char *names[] = {"Hojgaard", "Greyserman", "Thorbjornsen", "Koivun", "Valimaki", "Li", "Penge"};
  const uint32_t ids[] = {HOJGAARD, GREYSERMAN, THORBJORNSEN, KOIVUN, VALIMAKI, LI, PENGE};
  for (int i = 0; i < 7; i++)
    rows.push_back(row((uint16_t) (i + 1), 1, true, ids[i], names[i], "-6", "-6", 12, ids[i] == VALIMAKI));
  GolfBoard b = table_board(100, rows, 8);
  b.round = 1;
  for (bool square : {true, false}) {
    TablePage pg(square, b);
    const Pic &p = pg.at(1.0f);
    save(p, square ? "table_full_square" : "table_full_strip");
    // The places are gold, no row is, and the top says how many
    CHECK_EQ(p.count(kGolfTableGold), 0);
    CHECK_EQ(p.at(3, square ? 34 : 15), ::golf::race_565(kGolfGold));
    // "8 TIED AT -6" is 12 letters, 59 px: centred on the square from x 34
    // and on x 156 on the strip, from 127
    CHECK(reads8(p, square ? 34 : 127, square ? 24 : 2, "8 TIED AT -6", kGolfGold));
    // Five level, one row more than the tie: gold rows, no count
    GolfBoard five = b;
    five.read_epoch = 400;
    five.lead_n = 5;
    for (size_t i = 5; i < five.rows.size(); i++) {
      five.rows[i].place = 6;
      snprintf(five.rows[i].score, sizeof(five.rows[i].score), "-5");
    }
    pg.read(five, 2.0f);
    pg.next_turn();
    const Pic &q = pg.at(8.0f);
    CHECK_EQ(q.at(19, square ? 33 : 14), ::golf::race_565(kGolfTableGold));
    CHECK(!reads8(q, square ? 34 : 127, square ? 24 : 2, "8 TIED AT -6", kGolfGold));
  }
  // A tie that grows past the rows plays, though nobody on them moved; the
  // same tie listed in another order doesn't
  GolfPageState ps;
  espn::detail::golf_take_read(ps, b);
  GolfBoard nine = b;
  nine.read_epoch = 200;
  nine.lead_n = 9;
  espn::detail::golf_take_read(ps, nine);
  CHECK(ps.change);
  ps.change = false;  // its turn played it
  std::swap(nine.rows[0], nine.rows[4]);
  nine.read_epoch = 300;
  espn::detail::golf_take_read(ps, nine);
  CHECK(!ps.change);
  CHECK_EQ(ps.now[ps.order[0]].id, (uint32_t) HOJGAARD);
  // A golfer new to the board in the top six plays too
  nine.rows[6].id = KOEPKA;
  nine.rows[6].place = 1;
  nine.rows.erase(nine.rows.begin() + 1);
  nine.read_epoch = 400;
  espn::detail::golf_take_read(ps, nine);
  CHECK(ps.change);
}

// Reads that land in the middle of something: a film, a turn playing the last
// change, the end of a playoff, a withdrawal
static void test_broadcast_reads() {
  const uint16_t gold_row = ::golf::race_565(kGolfTableGold), gold = ::golf::race_565(kGolfGold);
  const GolfBoard tie = table_board(100, {row(1, 1, true, LI, "Li", "-16", "-3", 17),
                                          row(2, 1, true, PENGE, "Penge", "-16", "-4", 17),
                                          row(3, 3, false, KOIVUN, "Koivun", "-12", "-2", 17)});
  const GolfBoard solo = table_board(400, {row(1, 1, false, PENGE, "Penge", "-17", "-5", 18),
                                           row(2, 2, false, LI, "Li", "-16", "-3", 18),
                                           row(3, 3, false, KOIVUN, "Koivun", "-12", "-2", 18)});
  for (bool square : {true, false}) {
    const int low = square ? 49 : 45;  // the taller row's last line of gold
    // A new leader's film cuts in over the table: it comes back with the new
    // leader's row open, and the change isn't played again
    TablePage pg(square, tie);
    const uint32_t began = pg.ps.since_ms;
    CHECK_EQ(pg.at(1.0f).at(1, low) == gold, false);
    GolfFilmCue q;
    q.film = ::golf::Film::kNewLeader;
    q.dur = 7.0f;
    q.at_ms = pg.in.now_ms;
    q.id = PENGE;
    golf_film_push(pg.ps, q);
    pg.read(solo, 2.0f);
    CHECK(pg.ps.film.film == ::golf::Film::kNewLeader);
    pg.at(9.1f);
    CHECK(pg.ps.film.film == ::golf::Film::kCount);
    CHECK(pg.ps.since_ms != began);
    const Pic back = pg.at(0.5f);
    save(back, square ? "table_after_film_square" : "table_after_film_strip");
    CHECK_EQ(back.at(1, low), gold);
    CHECK(pg.at(8.0f).px == back.px);
    pg.next_turn();
    CHECK(pg.at(1.0f).px == back.px);

    // The same film over the scorecard: the table that follows has the new
    // leader on from the start. Another film there leaves the change to play.
    for (bool leader : {true, false}) {
      TablePage sc(square, tie);
      sc.ps.scene = GolfScene::GOLFER;
      GolfFilmCue g = q;
      g.film = leader ? ::golf::Film::kNewLeader : ::golf::Film::kEagle;
      g.at_ms = sc.in.now_ms;
      golf_film_push(sc.ps, g);
      sc.read(solo, 2.0f);
      CHECK(sc.ps.film.film == g.film);
      sc.at(9.1f);
      CHECK(sc.ps.film.film == ::golf::Film::kCount);
      CHECK(sc.ps.scene == GolfScene::BOARD);  // the only scene switched on here
      CHECK_EQ(sc.at(1.0f).at(1, low) == gold, leader);
      CHECK_EQ(sc.at(8.0f).at(1, low), gold);
    }

    // Another event in a turn that plays a change: its rows are on at once
    TablePage ev(square, tie);
    ev.read(solo, 2.0f);
    ev.next_turn();
    CHECK(ev.ps.playing);
    GolfBoard other = tie;
    other.read_epoch = 700;
    snprintf(other.event, sizeof(other.event), "Masters Tournament");
    TablePage fresh(square, other);
    CHECK(ev.read(other, 1.0f).px == fresh.at(1.0f).px);

    // The playoff's winner: the bar says PLAYOFF as long as the rows show the
    // tie, and FINAL with the winner's row
    GolfBoard po = tie, won = tie;
    po.playoff = true;
    won.read_epoch = 400;
    won.state = GolfState::POST;
    won.round_live = false;
    won.rows[0].tied = won.rows[1].tied = false;
    won.rows[1].place = 2;
    TablePage pl(square, po);
    const Pic level = pl.at(1.0f);
    CHECK_EQ(level.at(19, square ? 33 : 14), gold_row);
    CHECK(level.count(kGolfRed) > 0);  // LIVE
    CHECK(pl.read(won, 3.0f).px == level.px);
    pl.next_turn();
    CHECK(pl.at(3.6f).px == level.px);
    TablePage end(square, won);
    CHECK(pl.at(8.0f).px == end.at(8.0f).px);
    CHECK_EQ(pl.p.count(kGolfRed), 0);
  }
  // The golfer in third withdraws and the ones under him move up: a change,
  // though nobody is new to the read and no total moved
  std::vector<GolfRow> rows;
  const uint32_t ids[] = {HOJGAARD, GREYSERMAN, THORBJORNSEN, KOIVUN, VALIMAKI, LI, PENGE};
  const char *scores[] = {"-12", "-11", "-10", "-9", "-8", "-7", "-6"};
  for (int i = 0; i < 7; i++)
    rows.push_back(row((uint16_t) (i + 1), (uint16_t) (i + 1), false, ids[i], "Li", scores[i], "-2", 9));
  GolfBoard b = table_board(100, rows);
  GolfPageState ps;
  espn::detail::golf_take_read(ps, b);
  CHECK(!ps.change);
  b.read_epoch = 200;
  b.rows[2].gone = GolfGone::LEFT;
  espn::detail::golf_take_read(ps, b);
  CHECK(ps.change);
  // The same rows again: the change still waits, and once played doesn't come back
  b.read_epoch = 300;
  espn::detail::golf_take_read(ps, b);
  CHECK(ps.change);
  ps.change = false;
  b.read_epoch = 400;
  espn::detail::golf_take_read(ps, b);
  CHECK(!ps.change);
}

static void test_broadcast_words() {
  // The rows' names have 59 px with holes to show: ten letters of the 12 px
  // font, twelve of the 8 px one
  auto name = [](const char *s, int room, GolfCardFont big, const char *want, GolfCardFont font) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%s", s);
    const GolfCardFont f = golf_table_name(buf, room, big);
    CHECK(f == font);
    CHECK(strcmp(buf, want) == 0);
  };
  name("GREYSERMAN", 59, GolfCardFont::F12, "GREYSERMAN", GolfCardFont::F12);
  name("THORBJORNSEN", 59, GolfCardFont::F12, "THORBJORNSEN", GolfCardFont::F8);
  name("NEERGAARD-PETER", 59, GolfCardFont::F12, "NEERGAARD", GolfCardFont::F12);
  name("BEZUIDENHOUTVAN", 59, GolfCardFont::F12, "BEZUIDENHOUT", GolfCardFont::F8);
  name("SMALLEY/S", 73, GolfCardFont::F16, "SMALLEY/S", GolfCardFont::F16);
  auto event = [](const char *s, int room, GolfCardFont big, const char *want, GolfCardFont font) {
    char buf[48];
    snprintf(buf, sizeof(buf), "%s", s);
    const GolfCardFont f = golf_table_event(buf, room, big);
    CHECK(f == font);
    CHECK(strcmp(buf, want) == 0);
  };
  // The square's 85 px: ten letters of the 16 px font, fourteen of the 12
  event("MASTERS TOURNAMENT", 85, GolfCardFont::F16, "MASTERS", GolfCardFont::F16);
  event("RSM CLASSIC", 85, GolfCardFont::F16, "RSM CLASSIC", GolfCardFont::F12);
  event("WORLD WIDE TECHNOLOGY CHAMPIONSHIP", 85, GolfCardFont::F16, "WORLD WIDE", GolfCardFont::F16);
  event("", 85, GolfCardFont::F16, "", GolfCardFont::F16);
  // Over par, level and a big total in the leader's 12x24, and a tour that
  // sends no holes: the round's score in their place
  for (const char *score : {"+4", "E", "-28"}) {
    const GolfBoard b = table_board(100, {row(1, 1, false, LI, "Li", score, "-3", 0)});
    TablePage pg(true, b);
    const Pic &p = pg.at(1.0f);
    save(p, score[0] == '+' ? "table_over_square" : score[0] == 'E' ? "table_level_square" : "table_28_square");
    CHECK_EQ(p.at(89, 24), ::golf::race_565(score[0] == '+' ? kGolfTableOver : score[0] == 'E' ? kGolfTableLevel : kGolfTableUnder));
    CHECK(p.count_in(kGolfWhite, 89, 24, 126, 49) > 20);
    CHECK(reads8(p, 28, 40, "TODAY -3", kGolfWhite));
  }
  // A followed golfer alone in the lead: their edge at the left, the place beside it
  {
    const GolfBoard b = table_board(100, {row(1, 1, false, VALIMAKI, "Valimaki", "-9", "-3", 7, true)});
    for (bool square : {true, false}) {
      TablePage pg(square, b);
      const Pic &p = pg.at(1.0f);
      save(p, square ? "table_mine_square" : "table_mine_strip");
      const int y = square ? 23 : 14, h = square ? 28 : 33;
      CHECK_EQ(p.count_in(kGolferColours[0], 0, y, 1, y + h - 1), 2 * h);
      CHECK_EQ(p.at(3, y + 1), ::golf::race_565(kGolfGold));
    }
  }
  // Leaders tied who haven't teed off over a golfer who has: THR is there. A
  // tour that sends no holes has none.
  for (uint8_t thru : {5, 0}) {
    const GolfBoard b = table_board(100, {row(1, 1, true, LI, "Li", "-9", "E", 0), row(2, 1, true, KOIVUN, "Koivun", "-9", "E", 0),
                                          row(3, 3, false, PENGE, "Penge", "-7", "-2", thru)});
    TablePage pg(true, b);
    CHECK_EQ(pg.at(1.0f).count_in(kGolfTableGrey, 88, 24, 105, 31) > 0, thru > 0);
  }
  // Round over for the day, and the final after a playoff: no LIVE, and the
  // winner alone though the totals are level
  GolfBoard f = table_board(100, {row(1, 1, false, LI, "Li", "-16", "-3", 18), row(2, 2, false, PENGE, "Penge", "-16", "-4", 18)}, 1);
  f.state = GolfState::POST;
  f.round_live = false;
  for (bool square : {true, false}) {
    TablePage pg(square, f);
    const Pic &p = pg.at(1.0f);
    save(p, square ? "table_final_square" : "table_final_strip");
    CHECK_EQ(p.count(kGolfRed), 0);
    CHECK_EQ(p.at(1, square ? 24 : 15), ::golf::race_565(kGolfGold));
    CHECK(reads8(p, 28, square ? 40 : 36, "FINISHED", kGolfWhite));
  }
}

// ---- The Look setting (golf_settings.h golf_look_now) ------------------------

// A turn of the leaderboard alone in a look on a w x h screen
struct LookPage {
  GolfPageState ps;
  Pic p;
  GolfCanvas c;
  GolfPageIn in;
  LookPage(int w, int h, GolfPageLook look, GolfBoard &&first) = delete;
  LookPage(int w, int h, GolfPageLook look, const GolfBoard &first) : p(w, h), c(p.canvas()) {
    this->in = page_in(first, nullptr, 1000, 1u << (uint8_t) GolfScene::BOARD);
    this->in.look = (uint8_t) look;
    this->at(0);
  }
  const Pic &at(float s) {
    this->in.now_ms = (this->ps.since_ms != 0 ? this->ps.since_ms : 1000) + (uint32_t) (s * 1000 + 0.5f);
    golf_draw(this->c, this->in, this->ps);
    return this->p;
  }
  void play(const GolfBoard &b) {
    this->in.board = &b;
    this->at(9.0f);
    this->at(15.6f);
  }
};

// The top seven of a round, Hojgaard a stroke clear; Valimaki is followed
static std::vector<GolfRow> look_rows() {
  return {row(1, 1, false, HOJGAARD, "Hojgaard", "-14", "-6", 12), row(2, 2, true, GREYSERMAN, "Greyserman", "-13", "-4", 11),
          row(3, 2, true, THORBJORNSEN, "Thorbjornsen", "-13", "-3", 12), row(4, 4, false, KOIVUN, "Koivun", "-12", "-2", 10),
          row(5, 5, false, VALIMAKI, "Valimaki", "-11", "-2", 14, true), row(6, 6, false, LI, "Li", "-10", "-3", 9),
          row(7, 7, false, PENGE, "Penge", "-9", "-2", 4)};
}

static void test_look_pick() {
  const struct {
    int w, h;
    GolfPageLook start;
  } kScreens[] = {{64, 64, GolfPageLook::SPOTLIGHT},
                  {128, 64, GolfPageLook::SPOTLIGHT},
                  {192, 64, GolfPageLook::SPOTLIGHT},
                  {256, 64, GolfPageLook::BROADCAST},
                  {128, 128, GolfPageLook::BROADCAST}};
  const GolfBoard b = table_board(100, look_rows());
  for (const auto &s : kScreens) {
    CHECK(golf_look_now(0, s.w, s.h) == s.start);
    CHECK(golf_look_now(1, s.w, s.h) == GolfPageLook::SPOTLIGHT);
    CHECK(golf_look_now(2, s.w, s.h) == GolfPageLook::BROADCAST);
    CHECK(golf_look_now(3, s.w, s.h) == s.start);  // a byte no pick writes
    // Nobody picked: the page draws the start look, and the other one differs
    const GolfPageLook other =
        s.start == GolfPageLook::BROADCAST ? GolfPageLook::SPOTLIGHT : GolfPageLook::BROADCAST;
    LookPage none(s.w, s.h, GolfPageLook::AUTO, b), same(s.w, s.h, s.start, b), not_it(s.w, s.h, other, b);
    CHECK(none.at(3.0f).px == same.at(3.0f).px);
    CHECK(none.p.px != not_it.at(3.0f).px);
    // Picked while the movers are up: the leaderboard is back at its start at
    // the next frame, in the new look
    none.at(10.0f);
    none.in.look = (uint8_t) other;
    golf_draw(none.c, none.in, none.ps);
    CHECK_EQ(none.ps.since_ms, none.in.now_ms);
    CHECK(none.p.px == not_it.at(0.0f).px);
    CHECK(none.at(3.0f).px == not_it.at(3.0f).px);
  }
  // Picked over another scene with the leaderboard switched off: that scene stays
  LookPage golfer(128, 64, GolfPageLook::SPOTLIGHT, b);
  golfer.in.scenes = 1u << (uint8_t) GolfScene::GOLFER;
  golfer.at(16.0f);
  CHECK(golfer.ps.scene == GolfScene::GOLFER);
  const uint32_t began = golfer.ps.since_ms;
  golfer.in.look = (uint8_t) GolfPageLook::BROADCAST;
  golfer.at(2.0f);
  CHECK(golfer.ps.scene == GolfScene::GOLFER);
  CHECK_EQ(golfer.ps.since_ms, began);
  // A read that waits to be played in the look before isn't played in the new one
  GolfBoard later = table_board(400, look_rows());
  snprintf(later.rows[1].score, sizeof(later.rows[1].score), "-12");
  LookPage pend(128, 128, GolfPageLook::BROADCAST, b);
  pend.in.board = &later;
  pend.at(2.0f);
  CHECK(pend.ps.change);
  pend.in.look = (uint8_t) GolfPageLook::SPOTLIGHT;
  pend.at(3.0f);
  CHECK(!pend.ps.change && !pend.ps.playing);
}

// The table on a 128 x 64 screen and a single panel: four golfers
static void test_broadcast_small() {
  const uint16_t gold = ::golf::race_565(kGolfGold), gold_row = ::golf::race_565(kGolfTableGold),
                 red = ::golf::race_565(kGolfTableUnder), grey = ::golf::race_565(kGolfTableLevel);
  const GolfBoard solo = table_board(100, look_rows());
  std::vector<GolfRow> level = look_rows();
  for (int i = 0; i < 3; i++) {
    level[i].place = 1;
    level[i].tied = true;
    snprintf(level[i].score, sizeof(level[i].score), "-14");
  }
  const GolfBoard tie = table_board(400, level);
  std::vector<GolfRow> many = level;
  for (GolfRow &r : many) {
    r.place = 1;
    r.tied = true;
    snprintf(r.score, sizeof(r.score), "-6");
  }
  for (int w : {128, 64}) {
    const bool wide = w == 128;
    LookPage pg(w, 64, GolfPageLook::BROADCAST, solo);
    const Pic one = pg.at(1.0f);
    save(one, wide ? "table_solo_128" : "table_solo_64");
    CHECK_EQ(one.count(kGolfRed) > 0, wide);  // LIVE has no room on one panel
    // The taller row under the bar's gold line at y 10 or 9, then three rows
    CHECK_EQ(one.at(w - 1, wide ? 10 : 9), gold);
    CHECK_EQ(one.at(wide ? 1 : 0, wide ? 12 : 22), gold);
    CHECK_EQ(one.at(wide ? 13 : 11, wide ? 29 : 31), gold);
    CHECK_EQ(one.at(wide ? 100 : 37, wide ? 12 : 21), red);
    CHECK_EQ(one.at(wide ? 126 : 63, wide ? 29 : 31), red);
    for (int i = 0; i < 3; i++) {
      CHECK_EQ(one.at(wide ? 3 : 0, wide ? 33 + i * 11 : 34 + i * 10), grey);
      CHECK_EQ(one.at(wide ? 107 : 46, wide ? 33 + i * 11 : 34 + i * 10), red);
    }
    // Koivun, fourth, gives the last row to Valimaki, whom you follow, fifth
    CHECK(one.count_in(kGolferColours[0], wide ? 31 : 14, 53, wide ? 90 : 44, 63) > 30);
    CHECK_EQ(one.count_in(kGolferColours[0], 0, 54, 1, 63), wide ? 20 : 0);  // his edge
    if (!wide)
      CHECK(reads8(one, 15, 23, "TH12", kGolfWhite));
    // Three level: the row closes, half way at 3.85 s, and three gold rows
    pg.play(tie);
    CHECK_EQ(pg.at(3.6f).at(wide ? 1 : 0, wide ? 12 : 22), gold);
    save(pg.at(3.85f), wide ? "table_closing_128" : "table_closing_64");
    const Pic three = pg.at(8.0f);
    save(three, wide ? "table_tie_128" : "table_tie_64");
    for (int i = 0; i < 4; i++) {
      const int y = (wide ? 12 : 11) + i * 13, chip = wide ? 3 : 0;
      CHECK_EQ(three.at(chip, y + 1) == gold, i < 3);
      CHECK_EQ(three.at(chip + (wide ? 15 : 12), y) == gold_row, i < 3);
      CHECK_EQ(three.lit(0, y + 12, w - 1, y + 12), 0);  // a dark line under each
    }
    // Up when a read lands, it keeps its rows through all three parts, until its next turn
    LookPage wait(w, 64, GolfPageLook::BROADCAST, solo);
    LookPage still(w, 64, GolfPageLook::BROADCAST, solo);
    wait.at(6.0f);
    still.at(6.0f);
    wait.in.board = &tie;
    for (float t : {8.0f, 11.0f, 14.5f}) {
      CHECK(wait.at(t).px == still.at(t).px);
      CHECK(wait.ps.held);
    }
    // Eight and twelve level: gold places alone, and how many at the top
    for (int n : {8, 12}) {
      const GolfBoard full = table_board(100, many, (uint16_t) n);
      LookPage f(w, 64, GolfPageLook::BROADCAST, full);
      const Pic &p = f.at(1.0f);
      save(p, wide ? (n == 8 ? "table_full_128" : "table_full12_128") : n == 8 ? "table_full_64" : "table_full12_64");
      CHECK_EQ(p.count(kGolfTableGold), 0);
      CHECK_EQ(p.at(wide ? 3 : 0, wide ? 13 : 12), gold);
      const char *want = n == 8 ? "8 TIED AT -6" : "12 TIED AT -6";  // 59 and 64 px
      const int tw = golf_text_w(want) - 1;
      CHECK(reads8(p, wide ? 127 - tw : (64 - tw) / 2, wide ? 1 : 0, want, kGolfGold));
      CHECK_EQ(p.count(kGolfRed), 0);
    }
  }
  // Fourteen letters are too wide for one panel, so "AT" goes
  for (GolfRow &r : many)
    snprintf(r.score, sizeof(r.score), "-10");
  const GolfBoard ten = table_board(100, many, 12);
  LookPage narrow(64, 64, GolfPageLook::BROADCAST, ten);
  CHECK(reads8(narrow.at(1.0f), 5, 0, "12 TIED -10", kGolfGold));
  // One you follow second keeps the last row for fourth place, though another is
  // seventh. The followed one alone in the lead has his color.
  std::vector<GolfRow> two = look_rows();
  two[1] = row(2, 2, true, VALIMAKI, "Valimaki", "-13", "-4", 11, true);
  two[4] = row(5, 5, false, GREYSERMAN, "Greyserman", "-11", "-2", 14);
  two[6] = row(7, 7, false, KOEPKA, "Koepka", "-9", "-2", 4, true);
  const GolfBoard both = table_board(100, two);
  std::vector<GolfRow> top = look_rows();
  top[0] = row(1, 1, false, VALIMAKI, "Valimaki", "-14", "-6", 12, true);
  top[4] = row(5, 5, false, HOJGAARD, "Hojgaard", "-11", "-2", 14);
  const GolfBoard mine = table_board(100, top);
  for (int w : {128, 64}) {
    const bool wide = w == 128;
    LookPage pg(w, 64, GolfPageLook::BROADCAST, both);
    const Pic &p = pg.at(1.0f);
    save(p, wide ? "table_two_128" : "table_two_64");
    CHECK_EQ(p.count(kGolferColours[1]), 0);
    CHECK(p.count_in(kGolfWhite, wide ? 31 : 14, 53, wide ? 90 : 44, 63) > 30);  // KOIVUN
    CHECK(p.count_in(kGolferColours[0], wide ? 31 : 14, 31, wide ? 90 : 44, 42) > 30);
    LookPage lead(w, 64, GolfPageLook::BROADCAST, mine);
    const Pic &q = lead.at(1.0f);
    save(q, wide ? "table_mine_128" : "table_mine_64");
    if (wide)
      CHECK_EQ(q.count_in(kGolferColours[0], 0, 11, 1, 30), q.count(kGolferColours[0]));  // his edge
    CHECK(q.count_in(kGolferColours[0], 0, 11, wide ? 1 : 60, wide ? 30 : 21) > 30);
  }
  // A followed golfer far down has a wider place, clear of the name
  std::vector<GolfRow> down = look_rows();
  down[4] = row(5, 5, false, KOEPKA + 1, "Other", "-11", "-2", 14);
  down[6] = row(45, 105, true, VALIMAKI, "Valimaki", "+3", "+1", 14, true);
  const GolfBoard far = table_board(100, down);
  for (int w : {128, 64}) {
    LookPage pg(w, 64, GolfPageLook::BROADCAST, far);
    const Pic &p = pg.at(1.0f);
    save(p, w == 128 ? "table_t105_128" : "table_t105_64");
    CHECK(reads8(p, w == 128 ? 3 : 0, w == 128 ? 55 : 54, "T105", kGolfWhite));
    CHECK_EQ(p.count_in(kGolferColours[0], w == 128 ? 2 : 0, 54, w == 128 ? 23 : 20, 63), 0);
    CHECK_EQ(p.at(w - 2, 55), ::golf::race_565(kGolfTableOver));
  }
}

// The Spotlight on the square and the strip: the leader's strip of course and
// five lanes
static void test_spotlight_big() {
  const uint16_t ball = ::golf::race_565(::golf::kRaceBall);
  std::vector<GolfRow> rows = look_rows();
  for (GolfRow &r : rows) {
    r.scores.start_hole = 1;
    r.scores.current_round = 4;
  }
  const GolfBoard first = table_board(100, rows);
  // Greyserman birdies twice to lead, Hojgaard second; Penge passes Li
  std::vector<GolfRow> next = rows;
  std::swap(next[0], next[1]);
  next[0].place = 1;
  next[0].tied = false;
  snprintf(next[0].score, sizeof(next[0].score), "-15");
  next[1].place = 2;
  next[1].tied = false;
  std::swap(next[5], next[6]);
  snprintf(next[5].score, sizeof(next[5].score), "-11");
  const GolfBoard second = table_board(400, next);
  for (bool square : {true, false}) {
    const int w = square ? 128 : 256, h = square ? 128 : 64, hw = square ? 128 : 122, hh = square ? 56 : 64;
    const int x0 = square ? 0 : 124, y0 = square ? 59 : 3, pitch = square ? 14 : 12;
    const int cup = square ? 102 : 230, by = square ? 5 : 4;  // a level ball's left edge, and its top in the lane
    auto at_lane = [&](const Pic &p, int lane, int behind) {
      return p.at(cup - 5 * behind, y0 + lane * pitch + by) == ball && p.at(cup - 5 * behind + 2, y0 + lane * pitch + by + 2) == ball;
    };
    LookPage pg(w, h, GolfPageLook::SPOTLIGHT, first);
    const Pic one = pg.at(3.0f);
    save(one, square ? "spot_square" : "spot_strip");
    // The gold line under the leader, or beside
    CHECK_EQ(one.count_in(kGolfGold, square ? 0 : 122, square ? 56 : 0, square ? 127 : 122, square ? 56 : 63), square ? 128 : 64);
    CHECK_EQ(one.at(square ? 64 : 123, square ? 57 : 32), 0);
    // -14 in 16 x 32: its minus is two rows of 12, ten rows down
    CHECK_EQ(one.count_in(kGolfRed, hw - 49, hh - 14, hw - 34, hh - 13), 24);
    CHECK(reads8(one, 27, square ? 18 : 20, "THRU 12", kGolfTableGrey));
    CHECK(reads8(one, 27, square ? 26 : 29, "TODAY -6", kGolfWhite));
    CHECK(one.count_in(kGolfWhite, 8, 4, 20, 16) > 5);  // the 13th on the flag
    // Second to sixth: one, one, two, three and four strokes back
    const int back[] = {1, 1, 2, 3, 4};
    for (int i = 0; i < 5; i++) {
      CHECK(at_lane(one, i, back[i]));
      CHECK_EQ(one.lit(x0, y0 + i * pitch, x0 + 1, y0 + i * pitch + 10), 0);  // the places clear the edge
    }
    CHECK(one.count_in(kGolferColours[0], x0 + 15, y0 + 3 * pitch, x0 + 80, y0 + 4 * pitch - 1) > 40);  // Valimaki
    // The change: the old order to 3.6 s, both leaders at 4.5, the new one after
    pg.play(second);
    CHECK(at_lane(pg.at(3.5f), 0, 1));
    save(pg.at(4.5f), square ? "spot_square_change" : "spot_strip_change");
    save(pg.at(5.7f), square ? "spot_square_glint" : "spot_strip_glint");
    const Pic two = pg.at(8.0f);
    save(two, square ? "spot_square_after" : "spot_strip_after");
    // Hojgaard one back, Thorbjornsen two, Koivun three, Valimaki and Penge four
    const int after[] = {1, 2, 3, 4, 4};
    for (int i = 0; i < 5; i++)
      CHECK(at_lane(two, i, after[i]));
    CHECK(two.count_in(kGolfWhite, 27, 5, 105, 14) > one.count_in(kGolfWhite, 27, 5, 105, 14));  // GREYSERMAN is longer
    // Up when a read lands, it keeps its rows, the leader's strip too, until its next turn
    LookPage wait(w, h, GolfPageLook::SPOTLIGHT, first);
    wait.at(6.0f);
    wait.in.board = &second;
    LookPage still(w, h, GolfPageLook::SPOTLIGHT, first);
    CHECK(wait.at(8.0f).px == still.at(8.0f).px);
    CHECK(wait.ps.held);
    // A page that opens on the second read has the same picture
    LookPage fresh(w, h, GolfPageLook::SPOTLIGHT, second);
    CHECK(fresh.at(8.0f).px == two.px);
    // Nothing of the leader over the line at any moment of the change
    for (float t = 3.5f; t < 7.2f; t += 0.1f) {
      const Pic &p = pg.at(t);
      CHECK_EQ(p.count_in(kGolfGold, square ? 0 : 122, square ? 56 : 0, square ? 127 : 122, square ? 56 : 63), square ? 128 : 64);
      CHECK_EQ(p.lit(123, 0, square ? 0 : 123, 63), 0);
    }
  }
  // A tie at the top: T1 on the leader, and a golfer level at the pin. A tour
  // with no holes has no number on the flag and no THRU line.
  std::vector<GolfRow> tie = look_rows();
  tie[0].tied = tie[1].tied = true;
  tie[1].place = 1;
  snprintf(tie[1].score, sizeof(tie[1].score), "-14");
  for (GolfRow &r : tie)
    r.thru = 0;
  const GolfBoard level = table_board(100, tie);
  LookPage pg(128, 128, GolfPageLook::SPOTLIGHT, level);
  const Pic &p = pg.at(3.0f);
  save(p, "spot_square_tie");
  CHECK_EQ(p.count_in(kGolfGold, 28, 37, 37, 37), 10);  // the T's bar
  CHECK(p.count_in(kGolfGold, 39, 37, 50, 51) > 15);    // the 1
  CHECK_EQ(p.at(102, 64), ball);
  CHECK(reads8(p, 27, 18, "TODAY -6", kGolfWhite));
  CHECK_EQ(p.count_in(kGolfWhite, 6, 3, 22, 17), 0);
  // One golfer, and one too far back for the lane: the ball waits at its start
  const GolfBoard far = table_board(100, {row(1, 1, false, LI, "Li", "-14", "-6", 12), row(2, 2, false, PENGE, "Penge", "+2", "E", 3)});
  LookPage two(256, 64, GolfPageLook::SPOTLIGHT, far);
  CHECK_EQ(two.at(3.0f).at(206, 7), ball);
  CHECK_EQ(two.p.lit(124, 15, 255, 63), 0);
}

// How many share the lead, counted in ESPN's recorded documents: the final has
// four level, and the playoff's winner alone in first
static void test_lead_count() {
  const struct {
    const char *file;
    uint16_t n;
  } kLead[] = {{"scoreboard_pga_20261106.json", 1},
               {"scoreboard_pga_20261121_suspended.json", 3},
               {"scoreboard_pga_20261123_playoff.json", 4},
               {"scoreboard_pga_20261123_final.json", 1}};
  for (const auto &l : kLead) {
    std::string doc = slurp((std::string("fixtures/") + l.file).c_str());
    GolfBoard b;
    CHECK(parse_golf(doc, League::PGA, nullptr, 0, b));
    CHECK_EQ(b.lead_n, l.n);
  }
}

static void test_flags_and_climb() {
  GolfBoard b = rsm_board(true, 400);
  std::vector<GolfExtra> ex = rsm_extra();
  GolfPageState ps;
  Pic p(128, 64);
  GolfCanvas c = p.canvas();
  GolfPageIn in = page_in(b, &ex, 1000, 1u << (uint8_t) GolfScene::BOARD);
  CHECK(espn::detail::golf_climb_ready(in, ps) == false);  // nothing taken yet
  golf_draw(c, in, ps);
  CHECK(espn::detail::golf_climb_ready(in, ps));
  // A known country draws its flag: Denmark's red for Hojgaard in lane 0
  in.now_ms = 1000 + 2000;
  golf_draw(c, in, ps);
  save(p, "race_flags_128");
  CHECK(p.at(17, 9 + 1) != ::golf::race_565(0x464646));
  // How they got here, 1 + 8.5 + 7 s in: every line drawn, labels on
  in.now_ms = 1000 + 8500 + 7000;
  golf_draw(c, in, ps);
  save(p, "climb_128");
  CHECK(p.lit(80, 9, 127, 63) > 0);  // names and climbs
  // Hojgaard climbed 16 places since round 1: "+16" in green at the right
  CHECK(p.count(kGolfUp) > 0);
  // Places climbed count ties, from rsm_extra's places after round 1 to
  // the board's: Hojgaard 17th to 1st, then four tied 2nd from 3rd, 9th,
  // 22nd and 30th, on rows 2 to 5
  {
    const char *tags[5] = {"+16", "+1", "+7", "+20", "+28"};
    for (int i = 0; i < 5; i++) {
      const int y = (int) std::lround(::golf::climb_y(i + 1));
      Pic ref(128, 64);
      GolfCanvas rc = ref.canvas();
      golf_text_r(rc, 128, y, tags[i], kGolfUp);
      const uint16_t v = ::golf::race_565(kGolfUp);
      bool same = true;
      for (int yy = y; yy < y + 8; yy++)
        for (int x = 128 - golf_text_w(tags[i]); x < 128; x++)
          same = same && (p.at(x, yy) == v) == (ref.at(x, yy) == v);
      checks++;
      if (!same) {
        failures++;
        printf("FAIL %s:%d: climb row %d doesn't read %s\n", __FILE__, __LINE__, i + 1, tags[i]);
      }
    }
  }
  // Round 3 isn't the fourth round: no climb, the movers follow the race
  GolfBoard r3 = rsm_board(true, 500);
  r3.round = 3;
  GolfPageState ps3;
  GolfPageIn in3 = page_in(r3, &ex, 1000, 1u << (uint8_t) GolfScene::BOARD);
  golf_draw(c, in3, ps3);
  CHECK(!espn::detail::golf_climb_ready(in3, ps3));
  // A top-five golfer without places after each round: no climb either
  std::vector<GolfExtra> part = ex;
  part[0].after[1] = 0;
  GolfPageState ps4;
  GolfPageIn in4 = page_in(b, &part, 1000, 1u << (uint8_t) GolfScene::BOARD);
  golf_draw(c, in4, ps4);
  CHECK(!espn::detail::golf_climb_ready(in4, ps4));

  Pic s(64, 64);
  GolfCanvas sc = s.canvas();
  in.now_ms = 1000 + 8500 + 7000;
  golf_draw(sc, in, ps);
  save(s, "climb_64");
  CHECK(s.lit(1, 0, 30, 7) > 0);  // "CLIMB"
}

static void test_movers() {
  GolfBoard b = rsm_board(true, 400);
  std::vector<GolfExtra> ex = rsm_extra();
  GolfPageState ps;
  Pic p(128, 64);
  GolfCanvas c = p.canvas();
  GolfPageIn in = page_in(b, &ex, 1000, 1u << (uint8_t) GolfScene::BOARD);
  golf_draw(c, in, ps);
  // Places moved since the round started: Hojgaard 6th to 1st, Li 5th to 6th
  CHECK_EQ(espn::detail::golf_moved(in, ps.now[0]), 5);
  CHECK_EQ(espn::detail::golf_moved(in, ps.now[5]), -1);
  // Without a place for the round's start, the place after the round before
  std::vector<GolfExtra> ex2 = ex;
  ex2[0].round_start = 0;
  GolfPageIn in2 = in;
  in2.extra = ex2.data();
  CHECK_EQ(espn::detail::golf_moved(in2, ps.now[0]), 5);
  // Without either: no move shown
  ex2[0].after[2] = 0;
  CHECK_EQ(espn::detail::golf_moved(in2, ps.now[0]), 0);
  const GolfPageIn bare = page_in(b, nullptr, 1);
  CHECK_EQ(espn::detail::golf_moved(bare, ps.now[0]), 0);
  // The movers, after the race and the climb: rows slid in, the leader's
  // gold bar, the ticker under a rule
  in.now_ms = 1000 + 16000 + 2000;
  golf_draw(c, in, ps);
  save(p, "movers_128");
  CHECK(p.count(::golf::kLeaderBar) > 0);
  CHECK(p.at(0, 64 - 9) == ::golf::race_565(kGolfRule));
  CHECK(p.lit(0, 56, 127, 63) > 0);  // the ticker's words
  CHECK(p.count(kGolfUp) > 0);       // Hojgaard's arrow and his 5
  // Without the round places the movers still draw, with dashes
  GolfPageState ps2;
  GolfPageIn in3 = page_in(b, nullptr, 1000, 1u << (uint8_t) GolfScene::BOARD);
  golf_draw(c, in3, ps2);
  in3.now_ms = 1000 + 8500 + 2000;
  golf_draw(c, in3, ps2);
  save(p, "movers_noplaces_128");
  CHECK_EQ(p.count(::golf::kMoverUp), 0);
  CHECK(p.count(::golf::kMoverSame) > 0);
  Pic s(64, 64);
  GolfCanvas sc = s.canvas();
  golf_draw(sc, in, ps);
  save(s, "movers_64");
  CHECK(s.lit(0, 56, 63, 63) > 0);
}

// The ticker under the movers says three things about the board: the
// leader's holes, the best round today in the top ten and how many of them
// are under par. Worked out by hand from rsm_board(true): Hojgaard leads
// through 6 and shot -6 today, and all seven in the top ten are under par.
// Over three turns of the board each is on screen whole, at 64 and 128 wide:
// still, when it fits, and when it doesn't, both its start at the left edge
// and its end at the right.
static void test_movers_ticker() {
  GolfBoard b = rsm_board(true, 400);
  std::vector<GolfExtra> ex = rsm_extra();
  const char *parts[3] = {"LEADER THRU 6", "BEST ROUND IN THE TOP 7 HOJGAARD -6", "7 OF THE TOP 7 UNDER PAR"};
  for (int w : {128, 64}) {
    GolfPageState ps;
    Pic p(w, 64);
    GolfCanvas c = p.canvas();
    GolfPageIn in = page_in(b, &ex, 1000, 1u << (uint8_t) GolfScene::BOARD);
    // Each part's strip drawn alone at x
    auto strip = [&](int k, int x) {
      Pic ref(w, 64);
      GolfCanvas rc = ref.canvas();
      golf_text(rc, x, 56, parts[k], kGolfWhite);
      return ref;
    };
    auto same = [&](const Pic &ref) {
      for (int y = 56; y < 64; y++)
        for (int x = 0; x < w; x++)
          if (p.at(x, y) != ref.at(x, y))
            return false;
      return true;
    };
    bool start[3] = {false, false, false}, end[3] = {false, false, false};
    for (uint32_t ms = 1000; ms <= 1000 + 3 * 23000; ms += 100) {
      in.now_ms = ms;
      golf_draw(c, in, ps);
      if (p.lit(0, 56, w - 1, 63) == 0)
        continue;
      for (int k = 0; k < 3; k++) {
        const int tw = golf_text_w(parts[k]);
        if (tw <= w) {
          for (int x = 0; x <= w - tw && !start[k]; x++)
            start[k] = end[k] = same(strip(k, x));
        } else {
          start[k] = start[k] || same(strip(k, 0));
          end[k] = end[k] || same(strip(k, w - tw));
        }
      }
    }
    for (int k = 0; k < 3; k++) {
      checks++;
      if (!start[k] || !end[k]) {
        failures++;
        printf("FAIL %s:%d: %d wide, \"%s\" never whole (start %d, end %d)\n", __FILE__, __LINE__, w, parts[k],
               start[k], end[k]);
      }
    }
  }
}

// Your golfer: Penge's round 4 at the RSM from the recorded competitors,
// on the Seaside Course's pars, through 18.
static void test_golfer() {
  const std::string doc = slurp("fixtures/golf_competitors.json");
  CHECK(!doc.empty());
  JsonDocument d;
  CHECK(!deserializeJson(d, doc, DeserializationOption::NestingLimit(20)));
  ::espn::golf::GolfCompetitor penge{};
  bool found = false;
  JsonArrayConst field = d["events"][0]["competitions"][0]["competitors"].as<JsonArrayConst>();
  for (JsonObjectConst comp : field) {
    const char *id = comp["id"] | "";
    if (strcmp(id, "4585549") == 0)
      found = ::espn::golf::parse_golf_competitor(comp, penge);
  }
  CHECK(found);
  // The Seaside Course's pars, as test_golf_scorecard.cpp has them
  const ::golf::CoursePars pars = {4, 4, 3, 4, 4, 3, 5, 4, 4, 4, 4, 3, 4, 4, 5, 4, 3, 4};
  ::golf::CardRound card = ::golf::card_round(penge, pars);
  CHECK(card.round >= 1);
  CHECK(card.pars_fit);

  GolfBoard b = rsm_board(true, 400);
  b.rows.push_back(row(13, 1, true, PENGE + 1000, "Penge", "-16", "-3", 18, true));
  const uint32_t follow[] = {PENGE + 1000};
  GolfPageState ps;
  Pic p(128, 64);
  GolfCanvas c = p.canvas();
  GolfPageIn in = page_in(b, nullptr, 1000, 1u << (uint8_t) GolfScene::GOLFER);
  in.follow = follow;
  in.nfollow = 1;
  in.card = &card;
  in.card_strokes = penge.strokes[card.round - 1].data();
  in.card_id = PENGE + 1000;
  CHECK(golf_draw(c, in, ps) == GolfScene::GOLFER);
  in.now_ms = 1000 + 3000;  // every played cell lit
  golf_draw(c, in, ps);
  save(p, "golfer_card_128");
  CHECK(p.count(kGolferColours[0]) > 0);  // the name in his colour
  CHECK(p.lit(0, 29, 127, 60) > 0);       // the cells
  CHECK(p.count(kGolfNumber) > 0);        // the hole numbers
  CHECK(p.count(0xC81414) > 0);           // a birdie's red cell
  Pic s(64, 64);
  GolfCanvas sc = s.canvas();
  golf_draw(sc, in, ps);
  save(s, "golfer_card_64");
  CHECK(s.count(kGolferColours[0]) > 0);

  // Without hole scores: the four rounds, R4 from the board's today
  GolfPageState ps2;
  GolfPageIn in2 = in;
  in2.card = nullptr;
  in2.card_strokes = nullptr;
  golf_draw(c, in2, ps2);
  save(p, "golfer_rounds_128");
  const ::golf::CardRect r4 = ::golf::card_round_box(128, 4);
  CHECK(p.lit(r4.x + 1, r4.y + 1, r4.x + r4.w - 2, r4.y + r4.h - 2) > 0);  // "R4 -3"
  CHECK(p.count(kGolfRed) > 0);
  CHECK(p.count(::golf::kCardDot) > 0);  // the boxes' frames
  // A card for somebody else is not your golfer's
  GolfPageState ps3;
  GolfPageIn in3 = in;
  in3.card_id = 1;
  golf_draw(c, in3, ps3);
  CHECK_EQ(p.count(kGolfNumber), 0);
}

static void test_message() {
  GolfBoard b = rsm_board(false, 1);
  GolfPageState ps;
  Pic p(128, 64);
  GolfCanvas c = p.canvas();
  GolfPageIn in = page_in(b, nullptr, 1000);
  in.msg_title = "HERO WORLD CHALLENGE";
  in.msg_sub = "STARTS THU 11:00 AM";
  CHECK(golf_draw(c, in, ps) == GolfScene::COUNT);
  save(p, "message_128");
  CHECK(p.lit(0, 0, 127, 63) > 0);
  // A message wipes the frame before it: no lanes left
  CHECK_EQ(p.count(::golf::kRaceFairway), 0);
  GolfPageIn none;
  none.now_ms = 5;
  CHECK(golf_draw(c, none, ps) == GolfScene::COUNT);
}

// The day an event starts, in every time zone. ESPN dates an event at
// midnight Eastern: PGA Tour Q-School as read on 12/9/2026 is
// 2026-12-10T05:00Z, Thursday; The Open is 2026-07-16T04:00Z, Thursday.
static void starts_in(const char *tz, int64_t start, const char *want) {
  setenv("TZ", tz, 1);
  tzset();
  char out[32];
  golf_starts_text(out, sizeof(out), start);
  checks++;
  if (strcmp(out, want) != 0) {
    failures++;
    printf("FAIL %s:%d: TZ=%s start %lld gives \"%s\", want \"%s\"\n", __FILE__, __LINE__, tz, (long long) start,
           out, want);
  }
}

static void test_starts_day() {
  const char *saved = getenv("TZ");
  const std::string keep = saved != nullptr ? saved : "";
  const char *zones[] = {"EST5EDT,M3.2.0,M11.1.0", "CST6CDT,M3.2.0,M11.1.0", "MST7MDT,M3.2.0,M11.1.0",
                         "PST8PDT,M3.2.0,M11.1.0", "HST10", "UTC0", "AEST-10AEDT,M10.1.0,M4.1.0/3"};
  for (const char *tz : zones) {
    starts_in(tz, 1796878800, "STARTS THU DEC 10");  // winter, 05:00Z
    starts_in(tz, 1784174400, "STARTS THU JUL 16");  // summer, 04:00Z
    starts_in(tz, 1796274000, "STARTS THU DEC 3");   // the docs' example
  }
  if (saved != nullptr)
    setenv("TZ", keep.c_str(), 1);
  else
    unsetenv("TZ");
  tzset();
}

// What the page puts up: a board or which message. now is 12/7/2026 6:00 PM
// UTC; the four days after a final and the hour for scores in progress are
// golf.h's kGolfStaleSecs and kGolfOldSecs.
static GolfBoard pick_board(GolfState st, bool live, int64_t read, int64_t end, bool fav = false) {
  GolfBoard b;
  b.valid = true;
  b.state = st;
  b.round_live = live;
  b.read_epoch = read;
  b.end_epoch = end;
  snprintf(b.event, sizeof(b.event), "%s", "Hero World Challenge");
  GolfRow r;
  r.pos = 1;
  r.place = 1;
  snprintf(r.score, sizeof(r.score), "%s", st == GolfState::PRE ? "" : "-12");
  r.favorite = fav;
  b.rows.push_back(r);
  return b;
}

static void test_page_pick() {
  const int64_t now = 1796666400;  // 2026-12-07 18:00 UTC
  const int64_t day = 86400;
  const uint8_t pga = 1u << 0, lpga = 1u << 1, eur = 1u << 2;
  GolfBoard boards[kGolfSlots];
  bool failed[kGolfSlots] = {false, false, false};

  // No clock: nothing is fresh yet
  CHECK(golf_page_pick(boards, failed, pga, false, now).show == GolfPageShow::NO_CLOCK);
  // Nothing read yet
  GolfPagePick p = golf_page_pick(boards, failed, pga, true, now);
  CHECK(p.show == GolfPageShow::LOADING);
  CHECK_EQ(p.slot, -1);
  // The LPGA's read failed and it is the page's only tour: trying again, not loading
  failed[1] = true;
  CHECK(golf_page_pick(boards, failed, lpga, true, now).show == GolfPageShow::RETRYING);
  // A PGA failure left over while the page reads the DP World Tour: still loading
  failed[1] = false;
  failed[0] = true;
  CHECK(golf_page_pick(boards, failed, eur, true, now).show == GolfPageShow::LOADING);
  failed[0] = false;

  // A round in play read 10 minutes ago: the board
  boards[0] = pick_board(GolfState::IN, true, now - 600, now + day);
  p = golf_page_pick(boards, failed, pga, true, now);
  CHECK(p.show == GolfPageShow::BOARD);
  CHECK_EQ(p.slot, 0);
  // A reread failing keeps the board while it is under an hour old
  failed[0] = true;
  CHECK(golf_page_pick(boards, failed, pga, true, now).show == GolfPageShow::BOARD);
  failed[0] = false;
  // Its last good read 2 hours ago: no old scores, trying again
  boards[0].read_epoch = now - 2 * 3600;
  p = golf_page_pick(boards, failed, pga, true, now);
  CHECK(p.show == GolfPageShow::RETRYING);
  CHECK_EQ(p.slot, 0);
  // Read just now, but its last day was 13 days ago and ESPN still says
  // round 4 (the RSM Classic's 11/23 document read on 12/6): none this week
  boards[0].read_epoch = now - 600;
  boards[0].end_epoch = now - 13 * day;
  CHECK(golf_page_pick(boards, failed, pga, true, now).show == GolfPageShow::NONE);
  // 3 days past its last day, the last read 2 hours ago: still trying again
  boards[0].end_epoch = now - 3 * day;
  boards[0].read_epoch = now - 2 * 3600;
  CHECK(golf_page_pick(boards, failed, pga, true, now).show == GolfPageShow::RETRYING);

  // A final 2 days old: the board
  boards[0] = pick_board(GolfState::POST, false, now - 3600, now - 2 * day);
  CHECK(golf_page_pick(boards, failed, pga, true, now).show == GolfPageShow::BOARD);
  // 5 days old, the next event 3 days away: when it starts, no name
  boards[0].end_epoch = now - 5 * day;
  boards[0].next_epoch = now + 3 * day;
  p = golf_page_pick(boards, failed, pga, true, now);
  CHECK(p.show == GolfPageShow::STARTS);
  CHECK(p.name == nullptr);
  CHECK_EQ(p.start, now + 3 * day);
  // 5 days old and ESPN named no next event: none this week
  boards[0].next_epoch = 0;
  CHECK(golf_page_pick(boards, failed, pga, true, now).show == GolfPageShow::NONE);

  // Before the event: its name and start
  boards[0] = pick_board(GolfState::PRE, false, now - 600, now + 4 * day);
  boards[0].start_epoch = now + day;
  p = golf_page_pick(boards, failed, pga, true, now);
  CHECK(p.show == GolfPageShow::STARTS);
  CHECK(p.name != nullptr && strcmp(p.name, "Hero World Challenge") == 0);
  CHECK_EQ(p.start, now + day);
  // ... and with no name or date, none this week
  boards[0].event[0] = '\0';
  CHECK(golf_page_pick(boards, failed, pga, true, now).show == GolfPageShow::NONE);

  // Two tours: a round in play beats a fresh final, whichever slot it is in
  boards[0] = pick_board(GolfState::POST, false, now - 600, now - day);
  boards[1] = pick_board(GolfState::IN, true, now - 600, now + day);
  CHECK_EQ(golf_page_pick(boards, failed, pga | lpga, true, now).slot, 1);
  // A tour the page doesn't read is never picked
  CHECK_EQ(golf_page_pick(boards, failed, pga, true, now).slot, 0);
  // Two rounds in play: the one with a followed golfer, else the first
  boards[0] = pick_board(GolfState::IN, true, now - 600, now + day);
  CHECK_EQ(golf_page_pick(boards, failed, pga | lpga, true, now).slot, 0);
  boards[1] = pick_board(GolfState::IN, true, now - 600, now + day, true);
  CHECK_EQ(golf_page_pick(boards, failed, pga | lpga, true, now).slot, 1);
  // A followed golfer on both: the PGA Tour's while theirs is on the course,
  // the LPGA's, which lists no holes, once that one is done or was cut
  boards[1].league = League::LPGA;
  boards[0] = pick_board(GolfState::IN, true, now - 600, now + day, true);
  boards[0].league = League::PGA;
  boards[0].rows[0].thru = 17;
  CHECK_EQ(golf_page_pick(boards, failed, pga | lpga, true, now).slot, 0);
  boards[0].rows[0].thru = 18;
  CHECK_EQ(golf_page_pick(boards, failed, pga | lpga, true, now).slot, 1);
  boards[0].rows[0].thru = 5;
  boards[0].rows[0].gone = GolfGone::CUT;
  CHECK_EQ(golf_page_pick(boards, failed, pga | lpga, true, now).slot, 1);
  // The LPGA golfer cut too: neither is playing, so the tours' order
  boards[1].rows[0].gone = GolfGone::CUT;
  CHECK_EQ(golf_page_pick(boards, failed, pga | lpga, true, now).slot, 0);
  // A golfer done for the day still beats a tour with nobody followed
  boards[1].rows[0].favorite = false;
  boards[0].rows[0].gone = GolfGone::NO;
  boards[0].rows[0].thru = 18;
  CHECK_EQ(golf_page_pick(boards, failed, pga | lpga, true, now).slot, 0);
  // A fresh final beats scores in progress gone old
  boards[1] = pick_board(GolfState::IN, true, now - 2 * 3600, now + day, true);
  boards[0] = pick_board(GolfState::POST, false, now - 600, now - day);
  p = golf_page_pick(boards, failed, pga | lpga, true, now);
  CHECK(p.show == GolfPageShow::BOARD);
  CHECK_EQ(p.slot, 0);

  // A round in play whose reads have failed for 2 hours, beside the other
  // tour's final from 6 days ago: the page tries again for the round, never
  // "No tournament this week". With a followed golfer on the old final too.
  boards[0] = pick_board(GolfState::IN, true, now - 2 * 3600, now + day);
  failed[0] = true;
  boards[1] = pick_board(GolfState::POST, false, now - 600, now - 6 * day, true);
  p = golf_page_pick(boards, failed, pga | lpga, true, now);
  CHECK(p.show == GolfPageShow::RETRYING);
  CHECK_EQ(p.slot, 0);
  // ... and the same with the old final in the first slot, nobody followed
  boards[0] = pick_board(GolfState::POST, false, now - 600, now - 6 * day);
  failed[0] = false;
  boards[1] = pick_board(GolfState::IN, true, now - 2 * 3600, now + day);
  failed[1] = true;
  p = golf_page_pick(boards, failed, pga | lpga, true, now);
  CHECK(p.show == GolfPageShow::RETRYING);
  CHECK_EQ(p.slot, 1);
  failed[1] = false;
  // A round gone old still loses to a fresh final (the board beats a message)
  boards[0] = pick_board(GolfState::POST, false, now - 600, now - day);
  p = golf_page_pick(boards, failed, pga | lpga, true, now);
  CHECK(p.show == GolfPageShow::BOARD);
  CHECK_EQ(p.slot, 0);

  // An event due to start 3 hours ago, its board last read 2 hours ago
  // (before it started) and the reads failing since: the day on screen is
  // gone, so trying again, not "STARTS"
  boards[1] = GolfBoard();
  boards[0] = pick_board(GolfState::PRE, false, now - 2 * 3600, now + 3 * day);
  boards[0].start_epoch = now - 3 * 3600;
  failed[0] = true;
  p = golf_page_pick(boards, failed, pga, true, now);
  CHECK(p.show == GolfPageShow::RETRYING);
  CHECK_EQ(p.slot, 0);
  // Read 10 minutes ago and ESPN still has it to come (a late start): its
  // name and start, as ESPN says
  boards[0].read_epoch = now - 600;
  failed[0] = false;
  p = golf_page_pick(boards, failed, pga, true, now);
  CHECK(p.show == GolfPageShow::STARTS);
  CHECK_EQ(p.start, now - 3 * 3600);
  // Not started yet, its reads failing for 2 hours: still when it starts
  boards[0].start_epoch = now + 3600;
  boards[0].read_epoch = now - 2 * 3600;
  failed[0] = true;
  CHECK(golf_page_pick(boards, failed, pga, true, now).show == GolfPageShow::STARTS);
  // After a final, the next event due an hour ago and the reads failing for
  // 2 hours: trying again, not "STARTS"
  boards[0] = pick_board(GolfState::POST, false, now - 2 * 3600, now - 5 * day);
  boards[0].next_epoch = now - 3600;
  p = golf_page_pick(boards, failed, pga, true, now);
  CHECK(p.show == GolfPageShow::RETRYING);
  // ... and the next event 3 days away: when it starts, reads failing or not
  boards[0].next_epoch = now + 3 * day;
  CHECK(golf_page_pick(boards, failed, pga, true, now).show == GolfPageShow::STARTS);
  failed[0] = false;

  // ESPN's answers of 12/9/2026: the LPGA's is the CME final of 11/22 with
  // no next event, the DP World Tour's the Mauritius Open, starting the next
  // day. With both tours on: when the Mauritius Open starts, not "No
  // tournament this week", also with a followed golfer on the old final.
  boards[0] = GolfBoard();
  boards[1] = pick_board(GolfState::POST, false, now - 600, now - 17 * day);
  boards[2] = pick_board(GolfState::PRE, false, now - 600, now + 4 * day);
  snprintf(boards[2].event, sizeof(boards[2].event), "%s", "AfrAsia Bank Mauritius Open");
  boards[2].start_epoch = now + day;
  p = golf_page_pick(boards, failed, lpga | eur, true, now);
  CHECK(p.show == GolfPageShow::STARTS);
  CHECK_EQ(p.slot, 2);
  CHECK(p.name != nullptr && strcmp(p.name, "AfrAsia Bank Mauritius Open") == 0);
  CHECK_EQ(p.start, now + day);
  boards[1].rows[0].favorite = true;
  p = golf_page_pick(boards, failed, lpga | eur, true, now);
  CHECK(p.show == GolfPageShow::STARTS);
  CHECK_EQ(p.slot, 2);
  // Two events to come: the one that starts first, whichever tour it is on
  boards[0] = pick_board(GolfState::PRE, false, now - 600, now + 6 * day);
  boards[0].start_epoch = now + 3 * day;
  p = golf_page_pick(boards, failed, pga | lpga | eur, true, now);
  CHECK(p.show == GolfPageShow::STARTS);
  CHECK_EQ(p.slot, 2);
  boards[0].start_epoch = now + 3600;
  p = golf_page_pick(boards, failed, pga | lpga | eur, true, now);
  CHECK(p.show == GolfPageShow::STARTS);
  CHECK_EQ(p.slot, 0);
  // The next event after a kept final counts as one to come
  boards[0] = pick_board(GolfState::POST, false, now - 600, now - 5 * day);
  boards[0].next_epoch = now + 3600;
  p = golf_page_pick(boards, failed, pga | lpga | eur, true, now);
  CHECK(p.show == GolfPageShow::STARTS);
  CHECK_EQ(p.slot, 0);
  CHECK(p.name == nullptr);
  // A tour trying again still beats an event to come
  boards[1] = pick_board(GolfState::IN, true, now - 2 * 3600, now + day);
  p = golf_page_pick(boards, failed, pga | lpga | eur, true, now);
  CHECK(p.show == GolfPageShow::RETRYING);
  CHECK_EQ(p.slot, 1);
  boards[0] = boards[1] = boards[2] = GolfBoard();
}

// The recorded RSM document, round 4 done: parsed by the golf read, drawn
// by the page with no extra data (what the read gives today).
static void test_recorded() {
  const std::string doc = slurp("fixtures/scoreboard_pga_20261123_r4_done.json");
  CHECK(!doc.empty());
  GolfBoard b;
  std::string in_doc = doc;
  CHECK(parse_golf(in_doc, League::PGA, nullptr, 0, b));
  b.read_epoch = 1;
  GolfPageState ps;
  Pic p(128, 64);
  GolfCanvas c = p.canvas();
  GolfPageIn in = page_in(b, nullptr, 1000, kGolfAllScenes);
  CHECK(golf_draw(c, in, ps) == GolfScene::BOARD);
  CHECK(ps.nnow >= 6);
  in.now_ms = 1000 + 3000;
  golf_draw(c, in, ps);
  save(p, "recorded_race_128");
  CHECK(p.lit(0, 0, 127, 7) > 0);
  in.now_ms = 1000 + 8500 + 3000;
  golf_draw(c, in, ps);
  save(p, "recorded_movers_128");
  Pic s(64, 64);
  GolfCanvas sc = s.canvas();
  in.now_ms = 1000 + 3000 + 15500;
  golf_draw(sc, in, ps);
  save(s, "recorded_race_64");
}

// The same document on the bigger screens: the race and the movers fill the
// 128 x 128 square's bottom half and the 256 x 64 strip's right half.
static void test_recorded_bigger() {
  const std::string doc = slurp("fixtures/scoreboard_pga_20261123_r4_done.json");
  GolfBoard b;
  std::string in_doc = doc;
  CHECK(parse_golf(in_doc, League::PGA, nullptr, 0, b));
  b.read_epoch = 1;
  for (int k = 0; k < 2; k++) {
    GolfPageState ps;
    Pic p(k == 0 ? 128 : 256, k == 0 ? 128 : 64);
    GolfCanvas c = p.canvas();
    GolfPageIn in = page_in(b, nullptr, 1000, kGolfAllScenes);
    CHECK(golf_draw(c, in, ps) == GolfScene::BOARD);
    in.now_ms = 1000 + 3000;
    golf_draw(c, in, ps);
    save(p, k == 0 ? "recorded_race_square" : "recorded_race_strip");
    if (k == 0) {
      CHECK(p.lit(0, 64, 127, 127) > 500);  // three rows of the table
      CHECK(p.lit(0, 108, 127, 127) > 100);  // the sixth golfer at the bottom
    } else {
      CHECK(p.lit(128, 8, 255, 63) > 500);  // the second column of rows
      CHECK(p.lit(232, 9, 255, 63) > 20);   // the totals at the right edge
    }
    in.now_ms = 1000 + 8500 + 3000;
    golf_draw(c, in, ps);
    save(p, k == 0 ? "recorded_movers_square" : "recorded_movers_strip");
    if (k == 0)
      CHECK(p.lit(0, 94, 127, 113) > 50);  // the fifth row
    else
      CHECK(p.lit(130, 9, 255, 38) > 50);  // the second column
  }
}

// A message on the bigger screens sits in the middle, one font size up: on
// the square "GOLF" in the 16 px letters (the 8 px ones twice the size)
// and "Loading the leaderboard" in the 12 px ones on two lines, 18 + 6 +
// 26 = 50 rows tall from y 39; on the strip, 18 + 6 + 13 = 37 rows from y 13.
static void test_message_bigger() {
  GolfBoard b;
  GolfPageIn in;
  in.msg_title = "GOLF";
  in.msg_sub = "Loading the leaderboard";
  GolfPageState ps;
  Pic sq(128, 128);
  GolfCanvas c = sq.canvas();
  CHECK(golf_draw(c, in, ps) == GolfScene::COUNT);
  save(sq, "message_square");
  CHECK_EQ(sq.lit(0, 0, 127, 38), 0);
  CHECK(sq.lit(0, 39, 127, 56) > 60);  // GOLF, twice the size
  CHECK(sq.lit(0, 63, 127, 88) > 60);  // the two lines under it
  CHECK_EQ(sq.lit(0, 89, 127, 127), 0);
  Pic st(256, 64);
  GolfCanvas s2 = st.canvas();
  golf_draw(s2, in, ps);
  save(st, "message_strip");
  CHECK_EQ(st.lit(0, 0, 255, 12), 0);
  CHECK(st.lit(0, 13, 255, 30) > 60);
  CHECK(st.lit(0, 37, 255, 49) > 60);
  CHECK_EQ(st.lit(0, 50, 255, 63), 0);
}

// The strip, the square and three panels side by side get a screen-sized
// picture; 128 x 64 and 64 x 64 keep the 128 x 64 one. Only three in a row
// splits it into the scene and the side column.
static void test_fills_screen() {
  CHECK(golf_fills_screen(256, 64));
  CHECK(golf_fills_screen(128, 128));
  CHECK(golf_fills_screen(192, 64));
  CHECK(!golf_fills_screen(128, 64));
  CHECK(!golf_fills_screen(64, 64));
  CHECK(golf_side_column(192, 64));
  CHECK(!golf_side_column(256, 64));
  CHECK(!golf_side_column(128, 128));
  CHECK(!golf_side_column(128, 64));
  CHECK(!golf_side_column(64, 64));
}

// Three panels in a row (192 x 64): the scene draws its 128 x 64 picture on
// the left, the same pixels as on a 128 x 64 screen, and the column beside it
// lists the top of the board, seven golfers 9 px apart, the leader's name in
// gold and the totals in red. Valimaki (followed, 12th) isn't in the top
// seven, so he takes the seventh line in his colour in place of Penge. A
// message keeps the whole width.
static void test_three_wide() {
  GolfBoard b = rsm_board(false, 100);
  const std::vector<GolfExtra> extra = rsm_extra();
  GolfPageIn in = page_in(b, &extra, 1000 + 3000, kGolfAllScenes);
  GolfPageState ps3, ps2;
  Pic three(192, 64), two(128, 64);
  GolfCanvas c3 = three.canvas(), c2 = two.canvas();
  in.now_ms = 1000;
  CHECK(golf_draw(c3, in, ps3) == GolfScene::BOARD);
  CHECK(golf_draw(c2, in, ps2) == GolfScene::BOARD);
  in.now_ms = 1000 + 3000;
  golf_draw(c3, in, ps3);
  golf_draw(c2, in, ps2);
  save(three, "three_wide_race");
  int same = 0;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 128; x++)
      same += three.at(x, y) == two.at(x, y);
  CHECK_EQ(same, 128 * 64);
  // The rule at x 128, then seven lines of words, nothing under them
  CHECK_EQ(three.count_in(kGolfRule, 128, 0, 128, 63), 64);
  for (int i = 0; i < 7; i++)
    CHECK(three.lit(129, i * 9, 191, i * 9 + 7) > 20);
  CHECK_EQ(three.lit(129, 63, 191, 63), 0);
  CHECK(three.count_in(kGolfGold, 147, 0, 191, 7) > 5);     // GREYSERMAN, leader
  CHECK(three.count_in(kGolfRed, 170, 0, 191, 62) > 40);    // the totals
  CHECK(three.count_in(kGolferColours[0], 147, 54, 191, 61) > 5);  // VALIMAKI
  CHECK_EQ(three.count_in(kGolfWhite, 147, 54, 191, 61), 0);       // not PENGE
  // Names cut to fit: "-13" is 15 px, so 5 letters from x 148
  CHECK_EQ(three.lit(173, 0, 176, 7), 0);
  CHECK_EQ(three.lit(129, 0, 129, 63), 0);  // a pixel clear of the rule
  // A message keeps the whole width (no rule, words past x 128 for a long one)
  GolfPageIn msg;
  msg.msg_title = "GOLF";
  msg.msg_sub = "No scores right now, trying again";
  GolfPageState psm;
  Pic m(192, 64);
  GolfCanvas cm = m.canvas();
  CHECK(golf_draw(cm, msg, psm) == GolfScene::COUNT);
  save(m, "three_wide_message");
  CHECK_EQ(m.count_in(kGolfRule, 128, 0, 128, 63), 0);
  CHECK(m.lit(129, 0, 191, 63) > 0);
}

// The strip's round and hole lines start at x 168, after a place like T10
// (36 px from x 124), and move past a four-character place like T100 (48 px),
// still ending (40 px wide at most) before a total like -16 (36 px) at x 220.
// Under the square's course map: the name at x 22 after a place like T10,
// past a four-character one like T100, and a 12-letter name still ends
// before a total like -16 at the right edge.
static void test_line12_name_x() {
  CHECK_EQ(espn::detail::golf_line12_name_x(golf_text_w("T10", GolfFont::F12)), 22);
  CHECK_EQ(espn::detail::golf_line12_name_x(golf_text_w("T100", GolfFont::F12)), 28);
  CHECK(espn::detail::golf_line12_name_x(golf_text_w("T100", GolfFont::F12)) + golf_text_w("WWWWWWWWWWWW", GolfFont::F12) <
        128 - golf_text_w("-16", GolfFont::F12));
}

static void test_strip_round_x() {
  CHECK_EQ(golf_strip_round_x(golf_text_w("T10", GolfFont::F24)), 168);
  CHECK_EQ(golf_strip_round_x(golf_text_w("T100", GolfFont::F24)), 176);
  CHECK(golf_strip_round_x(golf_text_w("T100", GolfFont::F24)) + golf_text_w("THRU 14*", GolfFont::F8) <
        256 - golf_text_w("-16", GolfFont::F24));
}

static const GolfRow *row_id(const GolfBoard &b, uint32_t id) {
  for (const GolfRow &r : b.rows)
    if (r.id == id)
      return &r;
  return nullptr;
}

static const GolfExtra *extra_id(const GolfPageIn &in, uint32_t id) {
  for (uint8_t i = 0; i < in.nextra; i++)
    if (in.extra[i].id == id)
      return &in.extra[i];
  return nullptr;
}

// What the golf read keeps past each row and golf_page_feed() hands the
// page: country, rounds, places after each round (among the whole field)
// and your golfer's holes. Expected values worked out from the fixtures
// with a separate script: a place is 1 + the golfers with a lower total
// through that round, among those who finished it.
static void test_read_extras() {
  // Round 3 suspended before the leaders teed off, 147 golfers with flags
  // and holes. Followed: Ben James, then Steven Fisk.
  {
    std::string doc = slurp("fixtures/scoreboard_pga_20261121_suspended.json");
    CHECK(!doc.empty());
    GolfBoard b;
    const uint32_t favs[] = {5077389, 4426182};
    CHECK(parse_golf(doc, League::PGA, favs, 2, b));
    CHECK_EQ(b.round, 3);
    const GolfRow *penge = row_id(b, 4585549), *thor = row_id(b, 4425904), *li = row_id(b, 9221);
    const GolfRow *james = row_id(b, 5077389), *fisk = row_id(b, 4426182);
    CHECK(penge && thor && li && james && fisk);
    if (!(penge && thor && li && james && fisk))
      return;
    CHECK(strcmp(penge->scores.country.data(), "eng") == 0);
    CHECK(strcmp(li->scores.country.data(), "chn") == 0);
    CHECK_EQ(penge->after[0], 17);
    CHECK_EQ(penge->after[1], 1);
    CHECK_EQ(penge->after[2], 0);  // round 3 not played
    CHECK_EQ(thor->after[0], 4);
    CHECK_EQ(thor->after[1], 1);
    CHECK_EQ(li->after[0], 17);
    CHECK_EQ(li->after[1], 4);
    CHECK_EQ(fisk->after[0], 128);
    CHECK_EQ(fisk->after[1], 50);
    CHECK_EQ(james->after[0], 17);
    CHECK_EQ(james->after[1], 50);
    CHECK_EQ(penge->scores.round_to_par[0], -4);
    CHECK_EQ(penge->scores.round_to_par[1], -5);
    CHECK_EQ(penge->scores.round_to_par[2], ::espn::golf::kNotPlayed);
    GolfPageIn in;
    in.board = &b;
    in.follow = favs;
    in.nfollow = 2;
    GolfExtra extra[kGolfRowsMax];
    ::golf::CardRound card;
    golf_page_feed(in, extra, card);
    CHECK_EQ(in.nextra, b.rows.size());
    const GolfExtra *ep = extra_id(in, 4585549);
    CHECK(ep != nullptr && strcmp(ep->country, "eng") == 0 && ep->after[1] == 1 && ep->rounds[1] == -5);
    CHECK(ep != nullptr && ep->rounds[2] == ::golf::kNotPlayed);
    // Your golfer is the first followed one on the board: James, whose
    // latest round with holes is round 2 (4, 5, 3, 4 ... from the 1st).
    CHECK(in.card == &card);
    CHECK_EQ(in.card_id, 5077389u);
    CHECK_EQ(card.round, 2);
    CHECK_EQ(card.thru, 18);
    CHECK(card.today_known && card.today == 2);
    CHECK(in.card_strokes != nullptr && in.card_strokes[0] == 4 && in.card_strokes[1] == 5 &&
          in.card_strokes[2] == 3 && in.card_strokes[17] == 4);
    // His cells from ESPN's to-par for each hole: par on the 1st, a bogey
    // on the 2nd, a birdie on the 5th (worked out from the recording by a
    // separate script), adding up to his +2.
    CHECK(card.pars_fit);
    CHECK(card.cls[0] == ::golf::HoleClass::kPar);
    CHECK(card.cls[1] == ::golf::HoleClass::kBogey);
    CHECK(card.cls[4] == ::golf::HoleClass::kBirdie);
    Pic p(128, 64);
    GolfCanvas c = p.canvas();
    GolfPageState ps;
    in.now_ms = 1000;
    in.scenes = kGolfAllScenes;
    golf_draw(c, in, ps);
    in.now_ms = 1000 + 3000;
    golf_draw(c, in, ps);
    save(p, "read_race_flags_128");
  }
  // The RSM final's round 4 (no flags or holes in this cut of it): places
  // after rounds 1 to 3, so the climb chart has what it needs.
  {
    std::string doc = slurp("fixtures/scoreboard_pga_20261123_r4_done.json");
    GolfBoard b;
    CHECK(parse_golf(doc, League::PGA, nullptr, 0, b));
    b.read_epoch = 1;
    const GolfRow *li = row_id(b, 9221), *penge = row_id(b, 4585549), *grey = row_id(b, 11101);
    CHECK(li && penge && grey);
    if (!(li && penge && grey))
      return;
    CHECK(li->after[0] == 17 && li->after[1] == 4 && li->after[2] == 4);
    CHECK(penge->after[0] == 17 && penge->after[1] == 1 && penge->after[2] == 4);
    CHECK(grey->after[0] == 2 && grey->after[1] == 10 && grey->after[2] == 3);
    CHECK(li->scores.country[0] == '\0');
    GolfPageIn in;
    in.board = &b;
    in.follow = kFollow;
    in.nfollow = 2;
    in.scenes = kGolfAllScenes;
    GolfExtra extra[kGolfRowsMax];
    ::golf::CardRound card;
    golf_page_feed(in, extra, card);
    CHECK(in.card == nullptr);  // no holes in the document
    GolfPageState ps;
    Pic p(128, 64);
    GolfCanvas c = p.canvas();
    in.now_ms = 1000;
    golf_draw(c, in, ps);
    CHECK(espn::detail::golf_climb_ready(in, ps));
    in.now_ms = 1000 + 8500 + 7000;
    golf_draw(c, in, ps);
    save(p, "read_climb_128");
    CHECK(p.lit(80, 9, 127, 63) > 0);
  }
  // The final, after a playoff: ESPN's round is 5, with no score or holes.
  // Penge's card says his round 4, -5 in the document, and F.
  {
    std::string doc = slurp("fixtures/scoreboard_pga_20261123_final.json");
    GolfBoard b;
    CHECK(parse_golf(doc, League::PGA, nullptr, 0, b));
    CHECK(b.state == GolfState::POST);
    CHECK_EQ(b.round, 5);
    b.read_epoch = 1;
    const uint32_t follow[] = {4585549};
    GolfPageIn in;
    in.board = &b;
    in.follow = follow;
    in.nfollow = 1;
    in.scenes = 1u << (uint8_t) GolfScene::GOLFER;
    GolfExtra extra[kGolfRowsMax];
    ::golf::CardRound card;
    golf_page_feed(in, extra, card);
    CHECK(in.card == nullptr);
    GolfPageState ps;
    Pic p(128, 64);
    GolfCanvas c = p.canvas();
    in.now_ms = 1000;
    CHECK(golf_draw(c, in, ps) == GolfScene::GOLFER);
    save(p, "read_final_golfer_128");
    // The second line against the words drawn by hand on a blank canvas
    const ::golf::CardGeom &g = ::golf::card_geom(128);
    Pic want(128, 64);
    GolfCanvas wc = want.canvas();
    espn::golf_text(wc, 0, g.line2_y, "R4 -5", kGolfRed);
    espn::golf_text(wc, 36, g.line2_y, "F", kGolfDim);
    int differ = 0;
    for (int y = g.line2_y; y < g.line2_y + 8; y++)
      for (int x = 0; x < 128; x++)
        differ += p.at(x, y) != want.at(x, y);
    CHECK_EQ(differ, 0);
  }
}

// ---- The course map ----------------------------------------------------------

// A hole's par as ESPN scores it (golf_scores.h hole_par's 2-bit code)
static void set_par(::espn::golf::GolfCompetitor &g, int round, int hole, int par) {
  const int bit = ((round - 1) * ::golf::kHoles + (hole - 1)) * 2;
  g.hole_pars[bit >> 3] |= (uint8_t) ((par - 2) << (bit & 7));
}

// Round 4 holes `first` to `first + n - 1`, wrapping past the 18th, 4
// strokes each
static void play(GolfRow &r, int first, int n) {
  r.scores.current_round = 4;
  r.scores.thru = (uint8_t) n;
  for (int k = 0; k < n; k++)
    r.scores.strokes[3][(first - 1 + k) % ::golf::kHoles] = 4;
}

static void test_course() {
  GolfBoard b = rsm_board(true, 100);
  GolfRow *hoj = nullptr, *grey = nullptr, *vali = nullptr, *li = nullptr;
  for (GolfRow &r : b.rows) {
    if (r.id == HOJGAARD) hoj = &r;
    if (r.id == GREYSERMAN) grey = &r;
    if (r.id == VALIMAKI) vali = &r;
    if (r.id == LI) li = &r;
  }
  CHECK(hoj && grey && vali && li);
  if (!(hoj && grey && vali && li))
    return;
  play(*hoj, 1, 6);    // from the 1st, through 6: on the 7th
  play(*grey, 10, 11);  // from the 10th, through 11 (10 to 18, 1, 2): on the 3rd
  play(*vali, 1, 7);   // on the 8th
  play(*li, 1, 18);    // done for the day: no dot
  set_par(hoj->scores, 4, 7, 5);
  set_par(grey->scores, 4, 3, 3);
  CHECK_EQ(espn::detail::golf_on_hole(hoj->scores), 7);
  CHECK_EQ(espn::detail::golf_on_hole(grey->scores), 3);
  CHECK_EQ(espn::detail::golf_on_hole(vali->scores), 8);
  CHECK_EQ(espn::detail::golf_on_hole(li->scores), 0);
  ::espn::golf::GolfCompetitor none;
  CHECK_EQ(espn::detail::golf_on_hole(none), 0);
  uint8_t pars[::golf::kHoles];
  espn::detail::golf_course_pars(b, pars);
  CHECK_EQ(pars[6], 5);
  CHECK_EQ(pars[2], 3);
  CHECK_EQ(pars[0], 0);  // a 4 played with no to-par sent: not known
  CHECK(espn::detail::golf_packed_course(b) == nullptr);  // no course read yet

  // The course by ESPN's id from the leaderboard read (ids from the recorded
  // leaderboards in test_golf_leaderboard: Augusta 21, Albany 10697)
  {
    GolfBoard m;
    snprintf(m.event, sizeof(m.event), "Hero World Challenge");
    m.event_id = 401580344;
    m.course_event = m.event_id;
    m.course_id = 21;
    m.courses = 1;
    const ::golf::PackedCourse *aug = espn::detail::golf_packed_course(m);
    CHECK(aug != nullptr && strcmp(aug->key, "augusta") == 0);  // the id picks it, whatever the name
    const uint32_t key_real = espn::detail::golf_map_key(m, 128);
    m.courses = 2;  // a two-course week
    CHECK(espn::detail::golf_packed_course(m) == nullptr);
    m.courses = 1;
    m.course_event = 401580343;  // read for last week's event
    CHECK(espn::detail::golf_packed_course(m) == nullptr);
    m.course_event = 0;  // the read hasn't worked yet
    CHECK(espn::detail::golf_packed_course(m) == nullptr);
    const uint32_t key_made_up = espn::detail::golf_map_key(m, 128);
    CHECK(key_real != key_made_up);  // the map is painted again when the course lands
    m.course_event = m.event_id;
    m.course_id = 10697;  // Albany: no packed map
    CHECK(espn::detail::golf_packed_course(m) == nullptr);
    CHECK_EQ(espn::detail::golf_map_key(m, 128), key_made_up);  // no repaint for a course with no map
    m.course_id = 0;
    CHECK(espn::detail::golf_packed_course(m) == nullptr);
    m.event_id = 0;
    m.course_event = 0;
    m.course_id = 21;
    CHECK(espn::detail::golf_packed_course(m) == nullptr);  // no event id: nothing was read for it
  }

  // The course map alone, made-up tiles: three holes painted a frame, the
  // golfers' dots once all 18 are there
  static uint16_t bg[128 * 64];
  for (int w : {128, 64}) {
    Pic p(w, 64);
    GolfCanvas c = p.canvas();
    GolfPageState ps;
    GolfPageIn in = page_in(b, nullptr, 1000, 1u << (uint8_t) GolfScene::COURSE);
    in.map_bg = bg;
    CHECK(golf_draw(c, in, ps) == GolfScene::COURSE);
    CHECK_EQ(ps.map_painted, 3);
    CHECK_EQ(p.count_in(::golf::kMapGold, 0, 8, w - 1, 63), 0);  // no dots until the map is whole
    for (int f = 1; f < 6; f++) {
      in.now_ms = 1000 + 100 * f;
      golf_draw(c, in, ps);
    }
    CHECK_EQ(ps.map_painted, ::golf::kMapHoles + 1);
    CHECK_EQ(p.count_in(::golf::kMapGold, 0, 8, w - 1, 63), 4);  // the leader's 2x2, on the 7th
    const ::golf::TileLayout l = ::golf::tile_layout(w, 64);
    const ::golf::MapPx t7 = ::golf::tile_origin(l, 6);
    CHECK_EQ(p.count_in(::golf::kMapGold, t7.x, t7.y, t7.x + l.tile_w - 1, t7.y + l.tile_h - 1), 4);
    const ::golf::MapPx t8 = ::golf::tile_origin(l, 7);  // the followed golfer, in their colour
    CHECK(p.count_in(kGolferColours[0], t8.x, t8.y, t8.x + l.tile_w - 1, t8.y + l.tile_h - 1) +
              p.count_in(::golf::kMapBlinkOff, t8.x, t8.y, t8.x + l.tile_w - 1, t8.y + l.tile_h - 1) >=
          4);
    CHECK(p.lit(0, 0, w - 1, 7) > 0);  // the header
    save(p, w == 128 ? "course_tiles_128" : "course_tiles_64");
  }

  // The made-up tiles on a 256x64 screen: all 18 in one row under their
  // numbers, the leader's hole (the 7th) boxed in gold; on 128x128 two rows
  // of nine, each 60 tall
  {
    static uint16_t big_bg[256 * 128];
    const int sizes[2][2] = {{256, 64}, {128, 128}};
    for (const auto &sz : sizes) {
      const int w = sz[0], h = sz[1];
      Pic p(w, h);
      GolfCanvas c = p.canvas();
      GolfPageState ps;
      GolfPageIn in = page_in(b, nullptr, 1000, 1u << (uint8_t) GolfScene::COURSE);
      in.map_bg = big_bg;
      CHECK(golf_draw(c, in, ps) == GolfScene::COURSE);
      for (int f = 1; f < 7; f++) {
        in.now_ms = 1000 + 100 * f;
        golf_draw(c, in, ps);
      }
      CHECK_EQ(ps.map_painted, ::golf::kMapHoles + 1);
      const ::golf::TileLayout l = ::golf::tile_layout(w, h);
      const ::golf::MapPx t7 = ::golf::tile_origin(l, 6);
      CHECK_EQ(p.count_in(::golf::kMapGold, t7.x, t7.y, t7.x + l.tile_w - 1, t7.y + l.tile_h - 1), 4);
      const ::golf::MapPx t18 = ::golf::tile_origin(l, 17);
      CHECK(p.lit(t18.x, t18.y, t18.x + l.tile_w - 1, t18.y + l.tile_h - 1) > 20);  // the last tile is painted
      if (w == 256) {
        CHECK_EQ(l.per_row, 18);
        CHECK(p.count_in(kGolfGold, t7.x, 9, t7.x + l.tile_w - 2, 16) > 20);  // the 7th's number boxed in gold
      } else {
        CHECK_EQ(l.tile_h, 60);
      }
      save(p, w == 256 ? "course_tiles_strip" : "course_tiles_square");
    }
  }

  // A par learned after the map was painted: once Li finishes the 12th
  // (a par 3) and the 15th (a par 5), their tiles are painted again from
  // those pars with the same seed, and the rest are left as they were
  for (int w : {128, 64}) {
    GolfBoard lb = b;
    GolfRow *lr = nullptr;
    for (GolfRow &r : lb.rows)
      if (r.id == LI)
        lr = &r;
    Pic p(w, 64);
    GolfCanvas c = p.canvas();
    GolfPageState ps;
    GolfPageIn in = page_in(lb, nullptr, 1000, 1u << (uint8_t) GolfScene::COURSE);
    in.map_bg = bg;
    for (int f = 0; f < 7; f++) {
      in.now_ms = 1000 + 100 * f;
      golf_draw(c, in, ps);
    }
    CHECK_EQ(ps.map_painted, ::golf::kMapHoles + 1);
    std::vector<uint16_t> before(bg, bg + w * 64);
    set_par(lr->scores, 4, 12, 3);
    set_par(lr->scores, 4, 15, 5);
    for (int f = 7; f < 10; f++) {
      in.now_ms = 1000 + 100 * f;
      golf_draw(c, in, ps);
    }
    const ::golf::TileLayout l = ::golf::tile_layout(w, 64);
    const uint32_t key = espn::detail::golf_map_key(lb, w);
    auto tile_is = [&](int hole, int par, const uint16_t *px) {
      static uint16_t ref[128 * 64];
      memset(ref, 0, sizeof(ref));
      ::golf::MapCanvas mc;
      mc.px = ref;
      mc.w = w;
      mc.h = 64;
      const ::golf::MapPx o = ::golf::tile_origin(l, hole - 1);
      ::golf::paint_tile_gen(mc, o.x, o.y, l.tile_w - 1, l.tile_h - 1, ::golf::gen_hole((uint8_t) hole, par, 0, key));
      for (int y = o.y; y < o.y + l.tile_h - 1; y++)
        for (int x = o.x; x < o.x + l.tile_w - 1; x++)
          if (px[y * w + x] != ref[y * w + x])
            return false;
      return true;
    };
    CHECK(tile_is(12, 4, before.data()));  // painted as a par 4 while not known
    CHECK(!tile_is(12, 3, before.data()));
    CHECK(tile_is(12, 3, bg));
    CHECK(tile_is(15, 5, bg));
    CHECK(tile_is(7, 5, bg));  // known from the start, unchanged
    CHECK(tile_is(1, 4, bg));
  }

  // A one-course week: a hole's par from an earlier round when nobody has
  // played it in this one. Not with two courses, or before the course read.
  {
    GolfBoard cb = b;
    for (GolfRow &r : cb.rows)
      if (r.id == PENGE)
        set_par(r.scores, 3, 16, 3);
    uint8_t cp[::golf::kHoles];
    espn::detail::golf_course_pars(cb, cp);
    CHECK_EQ(cp[15], 0);  // no course read
    cb.event_id = 401703518;
    cb.course_event = cb.event_id;
    cb.courses = 1;
    espn::detail::golf_course_pars(cb, cp);
    CHECK_EQ(cp[15], 3);
    CHECK_EQ(cp[6], 5);  // this round's still
    cb.courses = 2;
    espn::detail::golf_course_pars(cb, cp);
    CHECK_EQ(cp[15], 0);
  }

  // Nobody out on a hole: the board instead
  GolfBoard done = rsm_board(true, 100);
  GolfPageState ps0;
  GolfPageIn in0 = page_in(done, nullptr, 1000, 1u << (uint8_t) GolfScene::COURSE);
  in0.map_bg = bg;
  Pic p0(128, 64);
  GolfCanvas c0 = p0.canvas();
  CHECK(golf_draw(c0, in0, ps0) == GolfScene::BOARD);

  // A major on a mapped course: Augusta from OpenStreetMap at once, the top
  // five beside it. The course is ESPN's id from the leaderboard read.
  snprintf(b.event, sizeof(b.event), "Masters Tournament");
  b.event_id = 401580344;
  b.course_event = b.event_id;
  b.course_id = 21;
  b.courses = 1;
  Pic p(128, 64);
  GolfCanvas c = p.canvas();
  GolfPageState ps;
  GolfPageIn in = page_in(b, nullptr, 1000, 1u << (uint8_t) GolfScene::COURSE);
  in.map_bg = bg;
  CHECK(golf_draw(c, in, ps) == GolfScene::COURSE);
  CHECK_EQ(ps.map_painted, ::golf::kMapHoles + 1);
  CHECK(p.count(::golf::kMapGreen2) > 0);
  const ::golf::MapBox box = ::golf::course_box(128, 64, ::golf::kCourses[1].aspect_milli);
  CHECK(p.lit(box.x + box.w + 1, 9, 127, 63) > 0);
  save(p, "course_real_128");
}

// ---- Your golfer when the first one followed is out --------------------------

// The RSM Classic's recorded round 4, wound back to Dumont de Chassart's
// 12th hole. ESPN's document has Hoey on 2 rounds of 4, so he missed the cut.
static void test_cut_gives_way() {
  constexpr uint32_t HOEY = 11385, CHASSART = 5076011, HAOTONG_LI = 9221;
  JsonDocument d;
  CHECK(!deserializeJson(d, slurp("fixtures/scoreboard_pga_20261123_r4_done.json"),
                         DeserializationOption::NestingLimit(20)));
  for (JsonObject g : d["events"][0]["competitions"][0]["competitors"].as<JsonArray>()) {
    if (strcmp(g["id"] | "", "5076011") != 0)
      continue;
    JsonArray holes = g["linescores"][3]["linescores"];
    CHECK_EQ(holes.size(), 18u);
    while (holes.size() > 12)
      holes.remove(holes.size() - 1);
  }
  std::string doc;
  serializeJson(d, doc);
  const uint32_t follow[] = {HOEY, CHASSART};
  GolfBoard b;
  CHECK(parse_golf(doc, League::PGA, follow, 2, b));
  b.read_epoch = 1;
  GolfRow *hoey = nullptr, *chas = nullptr;
  for (GolfRow &r : b.rows) {
    if (r.id == HOEY) hoey = &r;
    if (r.id == CHASSART) chas = &r;
  }
  CHECK(hoey && chas);
  if (!(hoey && chas))
    return;
  CHECK(hoey->gone == GolfGone::CUT);
  CHECK(chas->gone == GolfGone::NO);
  CHECK_EQ(chas->thru, 12);
  // This cut of the document has no strokes: 12 holes played, on the 13th
  play(*chas, 1, 12);

  auto feed = [&](const uint32_t *ids, uint8_t n, GolfPageIn &in, GolfExtra *extra, ::golf::CardRound &card) {
    in = GolfPageIn{};
    in.board = &b;
    in.follow = ids;
    in.nfollow = n;
    in.now_ms = 1000;
    golf_page_feed(in, extra, card);
  };
  GolfPageIn in;
  GolfExtra extra[kGolfRowsMax];
  ::golf::CardRound card;
  feed(follow, 2, in, extra, card);
  CHECK(espn::detail::golf_your_golfer(in) == chas);
  CHECK(in.card != nullptr);
  CHECK_EQ(in.card_id, CHASSART);

  // The scorecard: the name in the second golfer's colour, none of the first's
  {
    Pic p(128, 64);
    GolfCanvas c = p.canvas();
    GolfPageState ps;
    in.scenes = 1u << (uint8_t) GolfScene::GOLFER;
    CHECK(golf_draw(c, in, ps) == GolfScene::GOLFER);
    save(p, "golfer_cut_gives_way_128");
    CHECK(p.count(kGolferColours[1]) > 0);
    CHECK_EQ(p.count(kGolferColours[0]), 0);
  }
  // The course map's line for your golfer, at the right of the strip's top line
  {
    static uint16_t bg[256 * 64];
    Pic p(256, 64);
    GolfCanvas c = p.canvas();
    GolfPageState ps;
    in.scenes = 1u << (uint8_t) GolfScene::COURSE;
    in.map_bg = bg;
    CHECK(golf_draw(c, in, ps) == GolfScene::COURSE);
    save(p, "course_cut_gives_way_strip");
    CHECK(p.count_in(kGolferColours[1], 128, 0, 255, 7) > 0);
    CHECK_EQ(p.count_in(kGolferColours[0], 128, 0, 255, 7), 0);
  }

  // Finished for the day is still in
  play(*chas, 1, 18);
  chas->thru = 18;
  feed(follow, 2, in, extra, card);
  CHECK(espn::detail::golf_your_golfer(in) == chas);

  // Withdrawn gives way like the cut
  hoey->gone = GolfGone::LEFT;
  CHECK(espn::detail::golf_your_golfer(in) == chas);
  hoey->gone = GolfGone::CUT;

  // Two golfers still in: the first one followed, as before
  const uint32_t both_in[] = {HAOTONG_LI, CHASSART};
  feed(both_in, 2, in, extra, card);
  CHECK(espn::detail::golf_your_golfer(in) == row_id(b, HAOTONG_LI));

  // Everybody followed is out: the first one, marked CUT
  chas->gone = GolfGone::CUT;
  feed(follow, 2, in, extra, card);
  CHECK(espn::detail::golf_your_golfer(in) == hoey);
  {
    Pic p(128, 64);
    GolfCanvas c = p.canvas();
    GolfPageState ps;
    in.scenes = 1u << (uint8_t) GolfScene::GOLFER;
    CHECK(golf_draw(c, in, ps) == GolfScene::GOLFER);
    save(p, "golfer_all_cut_128");
    CHECK(p.count(kGolferColours[0]) > 0);
    CHECK_EQ(p.count(kGolferColours[1]), 0);
  }
}

// ---- The hole cam ------------------------------------------------------------

static void test_holecam() {
  GolfBoard b = rsm_board(true, 100);
  GolfRow *hoj = nullptr, *grey = nullptr;
  for (GolfRow &r : b.rows) {
    if (r.id == HOJGAARD) hoj = &r;
    if (r.id == GREYSERMAN) grey = &r;
  }
  CHECK(hoj && grey);
  if (!(hoj && grey))
    return;
  play(*hoj, 1, 6);  // last finished the 6th
  hoj->scores.strokes[3][5] = 3;
  set_par(hoj->scores, 4, 6, 4);  // a birdie 3 on a par 4
  play(*grey, 10, 11);
  CHECK_EQ(espn::detail::golf_last_hole(hoj->scores), 6);
  CHECK_EQ(espn::detail::golf_last_hole(grey->scores), 2);  // from the 10th: 10 to 18, 1, 2
  ::espn::golf::GolfCompetitor all18;
  all18.current_round = 1;
  for (int h = 0; h < 18; h++)
    all18.strokes[0][h] = 4;
  CHECK_EQ(espn::detail::golf_last_hole(all18), 18);  // start tee not known
  all18.start_hole = 1;
  CHECK_EQ(espn::detail::golf_last_hole(all18), 18);
  all18.start_hole = 10;  // a 10th-tee starter finishes on the 9th
  CHECK_EQ(espn::detail::golf_last_hole(all18), 9);
  all18.start_hole = 5;  // a shotgun start on the 5th finishes on the 4th
  CHECK_EQ(espn::detail::golf_last_hole(all18), 4);
  // Part way round, the hole before the one they're on, whatever the tee
  grey->scores.start_hole = 10;
  CHECK_EQ(espn::detail::golf_last_hole(grey->scores), 2);
  CHECK_EQ(espn::detail::golf_last_hole(::espn::golf::GolfCompetitor{}), 0);
  CHECK(strcmp(espn::detail::golf_result_word(3, 4), "BIRDIE") == 0);
  CHECK(strcmp(espn::detail::golf_result_word(1, 3), "HOLE IN ONE") == 0);
  CHECK(strcmp(espn::detail::golf_result_word(6, 4), "DOUBLE BOGEY") == 0);

  // The followed golfer (Valimaki) has no holes, so the cam takes the leader
  GolfPageIn in = page_in(b, nullptr, 1000, 1u << (uint8_t) GolfScene::HOLECAM);
  static uint16_t hole_bg[128 * 56], green_bg[128 * 56];
  in.cam_hole_bg = hole_bg;
  in.cam_green_bg = green_bg;
  CHECK(espn::detail::golf_cam_subject(in) == hoj);
  // The LPGA sends no holes: no hole cam there
  GolfBoard lpga = b;
  lpga.league = League::LPGA;
  GolfPageIn inl = in;
  inl.board = &lpga;
  CHECK(espn::detail::golf_cam_subject(inl) == nullptr);

  for (int w : {128, 64}) {
    Pic p(w, 64);
    GolfCanvas c = p.canvas();
    GolfPageState ps;
    in.now_ms = 1000;
    CHECK(golf_draw(c, in, ps) == GolfScene::HOLECAM);
    CHECK(!ps.cam_painted);
    CHECK(p.lit(0, 0, w - 1, 7) > 0);  // the header shows while the hole paints
    int frames = 1;
    while (!ps.cam_painted && frames < 40) {
      in.now_ms += 100;
      golf_draw(c, in, ps);
      frames++;
    }
    CHECK(ps.cam_painted);
    CHECK(frames <= 16);  // 8 rows a frame: 56 of hole, 56 of green, then the outlines
    CHECK_EQ(ps.cam.strokes, 3);
    CHECK_EQ(ps.cam.hole.par, 4);
    CHECK(ps.cam.tl.duration > 3.0f);
    const uint32_t t0 = in.now_ms;
    in.now_ms = t0 + 1500;
    golf_draw(c, in, ps);
    CHECK(p.lit(0, 8, w - 1, 55) > 200);  // the hole is drawn
    save(p, w == 128 ? "holecam_play_128" : "holecam_play_64");
    in.now_ms = t0 + (uint32_t) (ps.cam.tl.duration * 1000.0f) + 200;
    CHECK(golf_draw(c, in, ps) == GolfScene::HOLECAM);
    CHECK(p.count_in(kGolfRed, 0, 50, w - 1, 63) > 0);  // BIRDIE, in red
    save(p, w == 128 ? "holecam_result_128" : "holecam_result_64");
    // The turn ends after the result has held
    in.now_ms = ps.since_ms + (uint32_t) (espn::detail::golf_cam_turn(ps) * 1000.0f) + 100;
    golf_draw(c, in, ps);
    CHECK(ps.since_ms == in.now_ms);  // alone: a new turn, the same hole again
    in.now_ms += 100;
    golf_draw(c, in, ps);
    CHECK(ps.cam_t0 == ps.since_ms);
  }

  // A 256x64 and a 128x128 screen: the hole cam fills it, its backgrounds
  // the screen less the header (256x56, 128x120). The strip paints 4 rows of
  // 256 a frame, the square 8 of 128, so neither paints more a frame than
  // 128x64 does; both are painted in under 32 frames.
  {
    static uint16_t big_hole[256 * 120], big_green[256 * 120];
    GolfPageIn bin = in;
    bin.cam_hole_bg = big_hole;
    bin.cam_green_bg = big_green;
    const int sizes[2][2] = {{256, 64}, {128, 128}};
    for (const auto &sz : sizes) {
      const int w = sz[0], h = sz[1];
      Pic p(w, h);
      GolfCanvas c = p.canvas();
      GolfPageState ps;
      bin.now_ms = 1000;
      CHECK(golf_draw(c, bin, ps) == GolfScene::HOLECAM);
      CHECK_EQ(ps.cam.area.w, w);
      CHECK_EQ(ps.cam.area.h, h - 8);
      int frames = 1;
      while (!ps.cam_painted && frames < 60) {
        bin.now_ms += 100;
        golf_draw(c, bin, ps);
        frames++;
      }
      CHECK(ps.cam_painted);
      CHECK(frames <= 32);
      const uint32_t t0 = bin.now_ms;
      bin.now_ms = t0 + 1500;
      golf_draw(c, bin, ps);
      CHECK(p.lit(0, 8, w - 1, h - 9) > (w * h) / 4);  // the hole fills the screen
      save(p, w == 256 ? "holecam_play_strip" : "holecam_play_square");
      bin.now_ms = t0 + (uint32_t) (ps.cam.tl.duration * 1000.0f) + 200;
      golf_draw(c, bin, ps);
      CHECK(p.count_in(kGolfRed, 0, h - 14, w - 1, h - 1) > 0);  // BIRDIE in the band
      save(p, w == 256 ? "holecam_result_strip" : "holecam_result_square");
    }
  }

  // The event's course read lands mid-turn and names Augusta National (ESPN
  // course 21): the same golfer and hole are planned again on the real 6th,
  // a par 3 at Augusta, so the 3 is a par there, not a birdie
  {
    Pic p(128, 64);
    GolfCanvas c = p.canvas();
    GolfPageState ps;
    in.now_ms = 1000;
    golf_draw(c, in, ps);
    const uint32_t made_up = ps.cam_key;
    CHECK_EQ(ps.cam.hole.par, 4);
    b.event_id = 401580344;
    b.course_event = b.event_id;
    b.course_id = 21;
    b.courses = 1;
    in.now_ms += 100;
    CHECK(golf_draw(c, in, ps) == GolfScene::HOLECAM);
    CHECK(ps.cam_key != made_up);
    CHECK_EQ(ps.cam.hole.par, 3);
    CHECK_EQ(ps.cam.strokes, 3);
    b.course_id = 0;
    b.course_event = 0;
  }
}

// ---- The moments' films ----------------------------------------------------

static void test_films() {
  // A hole in one by Koepka on the 3rd (par 3) of the RSM's round 4: the
  // cue carries the hole and his name, cuts in over the scene for the
  // film's length and the scene comes back after it.
  GolfBoard b = rsm_board(true, 2000);
  ::espn::golf::GolfCompetitor k{};
  snprintf(k.id.data(), k.id.size(), "%u", (unsigned) KOEPKA);
  b.all.push_back(k);
  GolfBoard::Name kn{};
  snprintf(kn.last, sizeof(kn.last), "Koepka");
  b.all_names.push_back(kn);
  ::espn::golf::GolfMoment m;
  m.kind = ::espn::golf::GolfMomentKind::kHoleInOne;
  m.golfer = 0;
  m.round = 4;
  m.hole = 3;
  m.strokes = 1;
  m.par = 3;
  m.yards = 196;
  m.total_after = -12;
  m.place_after = 2;
  GolfFilmCue q;
  CHECK(golf_film_cue(m, b, 5000, q));
  CHECK(q.film == ::golf::Film::kHoleInOne);
  CHECK(q.id == KOEPKA);
  CHECK(strcmp(q.name, "Koepka") == 0);
  CHECK(q.hole == 3 && q.strokes == 1 && q.yards == 196);

  const std::vector<GolfExtra> extra = rsm_extra();
  Pic p(128, 64);
  GolfCanvas c = p.canvas();
  GolfPageState ps;
  GolfPageIn in = page_in(b, &extra, 5000);
  CHECK(golf_draw(c, in, ps) == GolfScene::BOARD);
  {
    // Only the tour on screen plays its films. The PGA board up: an LPGA
    // read's moment isn't queued; the PGA's own is.
    const int pga = golf_slot(League::PGA), lpga = golf_slot(League::LPGA);
    CHECK(q.league == League::PGA);  // from the board that found it
    GolfPagePick pick;
    pick.show = GolfPageShow::BOARD;
    pick.slot = pga;
    CHECK(!golf_film_for_shown(lpga, pick));
    CHECK(golf_film_for_shown(pga, pick));
    // No board up yet (the boards let go, a read failing): the read that
    // brings the board back keeps its moments.
    pick.show = GolfPageShow::LOADING;
    pick.slot = -1;
    CHECK(golf_film_for_shown(pga, pick));
    pick.show = GolfPageShow::RETRYING;
    CHECK(golf_film_for_shown(lpga, pick));
    // Queued while nothing was up, then the PGA board came up: the LPGA
    // film is dropped when it would start, the PGA's plays.
    GolfPageState other;
    GolfFilmCue l = q;
    l.league = League::LPGA;
    golf_film_push(other, l);
    CHECK(!espn::detail::golf_film_direct(other, in));
    CHECK_EQ((int) other.nfilm, 0);
    golf_film_push(other, q);
    CHECK(espn::detail::golf_film_direct(other, in));
    CHECK(other.film.film == ::golf::Film::kHoleInOne);
  }
  golf_film_push(ps, q);
  in.now_ms = 5100;
  golf_draw(c, in, ps);
  CHECK(ps.film.film == ::golf::Film::kHoleInOne);
  in.now_ms = 5100 + 500;
  golf_draw(c, in, ps);
  save(p, "film-ace-128-tee");
  CHECK(p.count(0xFFB000) > 0);  // the gold header, "3 PAR 3 196Y"
  {
    char head[24];
    GolfFilmCue h = q;
    h.hole = 3;
    h.par = 3;
    h.yards = 196;
    ::espn::detail::golf_film_hole_head(head, sizeof(head), h, true);
    CHECK(strcmp(head, "3 PAR 3 196Y") == 0);
    ::espn::detail::golf_film_hole_head(head, sizeof(head), h, false);
    CHECK(strcmp(head, "3 P3 196") == 0);
    h.yards = 0;  // a course read without yardage
    ::espn::detail::golf_film_hole_head(head, sizeof(head), h, true);
    CHECK(strcmp(head, "HOLE 3 PAR 3") == 0);
    ::espn::detail::golf_film_hole_head(head, sizeof(head), h, false);
    CHECK(strcmp(head, "3 P3") == 0);
  }
  in.now_ms = 5100 + 8000;
  golf_draw(c, in, ps);
  save(p, "film-ace-128-party");
  in.now_ms = 5100 + (uint32_t) (q.dur * 1000.0f) + 100;
  CHECK(golf_draw(c, in, ps) == GolfScene::BOARD);
  CHECK(ps.film.film == ::golf::Film::kCount);

  // On a 128x128 and a 256x64 screen the film draws on the whole screen:
  // the tee shot's ground runs along the bottom rows, under the 64th on the
  // square and past the 128th column on the strip
  {
    const int sizes[2][2] = {{128, 128}, {256, 64}};
    for (const auto &sz : sizes) {
      Pic bp(sz[0], sz[1]);
      GolfCanvas bc = bp.canvas();
      GolfPageState bps;
      GolfPageIn bin = page_in(b, &extra, 5000);
      golf_draw(bc, bin, bps);
      golf_film_push(bps, q);
      bin.now_ms = 5100;
      golf_draw(bc, bin, bps);
      CHECK(bps.film.film == ::golf::Film::kHoleInOne);
      bin.now_ms = 5600;
      golf_draw(bc, bin, bps);
      save(bp, sz[0] == 256 ? "film-ace-strip-tee" : "film-ace-square-tee");
      CHECK(bp.lit(0, sz[1] - 8, sz[0] - 1, sz[1] - 1) > sz[0]);  // the ground along the bottom
      if (sz[0] == 256)
        CHECK(bp.lit(128, 8, 255, 63) > 100);
      else
        CHECK(bp.lit(0, 64, 127, 127) > 100);
    }
  }

  // Moments off: a queued film never plays
  GolfPageState ps2;
  in.now_ms = 20000;
  golf_draw(c, in, ps2);
  golf_film_push(ps2, q);
  in.moments = false;
  in.now_ms = 20100;
  golf_draw(c, in, ps2);
  CHECK(ps2.film.film == ::golf::Film::kCount && ps2.nfilm == 0);
  in.moments = true;

  // A stale film is dropped: found more than 3 minutes before it could play
  GolfPageState ps3;
  in.now_ms = 300000;
  golf_draw(c, in, ps3);
  golf_film_push(ps3, q);  // found at 5 s
  in.now_ms = 300100;
  golf_draw(c, in, ps3);
  CHECK(ps3.film.film == ::golf::Film::kCount);

  // A full queue: the RSM replay's 15th found three eagles and then a new
  // leader in one read. The lead change takes the last eagle's place and
  // goes to the back; a back nine after it is dropped.
  {
    GolfPageState pq;
    GolfFilmCue e = q;
    e.film = ::golf::Film::kEagle;
    const char *who[] = {"KOIVUN", "KOEPKA", "HISATSUNE"};
    for (const char *n : who) {
      snprintf(e.name, sizeof(e.name), "%s", n);
      golf_film_push(pq, e);
    }
    GolfFilmCue lead = q;
    lead.film = ::golf::Film::kNewLeader;
    snprintf(lead.name, sizeof(lead.name), "LI");
    golf_film_push(pq, lead);
    CHECK(pq.nfilm == 3);
    CHECK(pq.film_q[0].film == ::golf::Film::kEagle && strcmp(pq.film_q[0].name, "KOIVUN") == 0);
    CHECK(pq.film_q[1].film == ::golf::Film::kEagle && strcmp(pq.film_q[1].name, "KOEPKA") == 0);
    CHECK(pq.film_q[2].film == ::golf::Film::kNewLeader && strcmp(pq.film_q[2].name, "LI") == 0);
    GolfFilmCue nine = q;
    nine.film = ::golf::Film::kBackNine;
    golf_film_push(pq, nine);
    CHECK(pq.nfilm == 3 && pq.film_q[2].film == ::golf::Film::kNewLeader);
    // An ace still gets in past a queue of lead changes
    GolfPageState pl;
    for (int i = 0; i < 3; i++)
      golf_film_push(pl, lead);
    golf_film_push(pl, q);
    CHECK(pl.film_q[2].film == ::golf::Film::kHoleInOne && pl.film_q[0].film == ::golf::Film::kNewLeader);
  }

  // The playoff winner: the RSM's final reads "Final", not "Playoff", so the
  // winner comes from the playoff the moments already saw.
  {
    GolfBoard fb;
    fb.state = GolfState::POST;
    fb.playoff = false;
    CHECK(golf_playoff_winner(fb, true) == nullptr);  // no field kept
    ::espn::golf::GolfCompetitor penge, li;
    snprintf(penge.id.data(), penge.id.size(), "4858859");
    snprintf(li.id.data(), li.id.size(), "9221");
    fb.all.push_back(penge);
    fb.all.push_back(li);
    CHECK(golf_playoff_winner(fb, false) == nullptr);  // no playoff, no winner moment
    CHECK(golf_playoff_winner(fb, true) != nullptr && strcmp(golf_playoff_winner(fb, true), "4858859") == 0);
    fb.state = GolfState::IN;
    fb.playoff = true;
    CHECK(golf_playoff_winner(fb, true) == nullptr);  // still playing
    // Through the moments: the playoff read, then the final
    ::espn::golf::GolfMomentState st;
    st.primed = true;
    ::espn::golf::GolfRead r;
    r.field = fb.all.data();
    r.count = (uint16_t) fb.all.size();
    r.round = 4;
    r.playoff = true;
    ::espn::golf::GolfMoments found;
    ::espn::golf::detect_golf_moments(r, st, found);
    CHECK(st.playoff_done);
    fb.state = GolfState::POST;
    fb.playoff = false;
    r.playoff = false;
    r.winner_id = golf_playoff_winner(fb, st.playoff_done);
    ::espn::golf::GolfMoments won;
    ::espn::golf::detect_golf_moments(r, st, won);
    bool winner = false;
    for (uint8_t i = 0; i < won.count; i++)
      winner = winner || won.list[i].kind == ::espn::golf::GolfMomentKind::kPlayoffWinner;
    CHECK(winner);
  }

  // The RSM ends and the next read is another event, already in round 3
  // (the panel was off between): its leader is no new leader, because the
  // memory starts over on the new event id and only learns the field.
  {
    auto golfer = [](const char *id, int rounds_done, int8_t to_par, int thru) {
      ::espn::golf::GolfCompetitor g;
      snprintf(g.id.data(), g.id.size(), "%s", id);
      for (int r = 0; r < rounds_done; r++) {
        g.round_to_par[r] = to_par;
        for (int h = 0; h < 18; h++)
          g.strokes[r][h] = 4;
      }
      g.round_to_par[rounds_done] = 0;
      for (int h = 0; h < thru; h++)
        g.strokes[rounds_done][h] = 4;
      g.current_round = (uint8_t) (rounds_done + 1);
      g.thru = (uint8_t) thru;
      return g;
    };
    std::vector<::espn::golf::GolfCompetitor> rsm = {golfer("4848", 3, -4, 18), golfer("9221", 3, -3, 18)};
    std::vector<::espn::golf::GolfCompetitor> next = {golfer("3470", 2, -5, 6), golfer("10140", 2, -2, 6)};
    ::espn::golf::GolfRead rr;
    rr.field = rsm.data();
    rr.count = (uint16_t) rsm.size();
    rr.round = 4;
    ::espn::golf::GolfRead nr;
    nr.field = next.data();
    nr.count = (uint16_t) next.size();
    nr.round = 3;
    auto leaders = [](const ::espn::golf::GolfMoments &m) {
      int n = 0;
      for (uint8_t i = 0; i < m.count; i++)
        n += m.list[i].kind == ::espn::golf::GolfMomentKind::kNewLeader;
      return n;
    };
    ::espn::golf::GolfMoments m;
    // Without the reset the next event's leader reads as a new leader, so
    // this test would catch the reset going missing
    ::espn::golf::GolfMomentState kept;
    ::espn::golf::detect_golf_moments(rr, kept, m);
    ::espn::golf::detect_golf_moments(rr, kept, m);
    ::espn::golf::detect_golf_moments(nr, kept, m);
    CHECK(leaders(m) > 0);
    // With it, nothing fires on the first read, and a real change after does
    ::espn::golf::GolfMomentState st;
    const uint32_t min = 60u * 1000;
    GolfMomentsSeen seen;
    CHECK(golf_moments_event(st, seen, 401703518, true, 1000));  // the RSM
    ::espn::golf::detect_golf_moments(rr, st, m);
    CHECK(!golf_moments_event(st, seen, 401703518, true, 1000 + 5 * min));  // a live read later
    ::espn::golf::detect_golf_moments(rr, st, m);
    CHECK_EQ(m.count, 0);
    CHECK(st.primed);
    CHECK(golf_moments_event(st, seen, 401811924, true, 1000 + 10 * min));  // another event
    CHECK(!st.primed);
    ::espn::golf::detect_golf_moments(nr, st, m);
    CHECK_EQ(m.count, 0);
    next[1].round_to_par[2] = -7;  // 10140: -4 after two rounds, -7 today, -11 past 3470 at -10
    for (int h = 6; h < 9; h++)
      next[1].strokes[2][h] = 4;
    next[1].thru = 9;
    // The lead change read late: `live0` and `live1` say whether a round was
    // being played at the read before the gap and at the one after it. The
    // new leader films it fires.
    auto after = [&](uint32_t gap_ms, bool live0, bool live1) {
      ::espn::golf::GolfMomentState late = st;
      GolfMomentsSeen s = seen;
      s.live = live0;
      const bool learn = golf_moments_event(late, s, 401811924, live1, seen.ms + gap_ms);
      CHECK_EQ(s.ms, seen.ms + gap_ms);
      CHECK_EQ((int) s.live, (int) live1);
      ::espn::golf::GolfMoments lm;
      ::espn::golf::detect_golf_moments(nr, late, lm);
      CHECK_EQ((int) lm.count, learn ? 0 : 1);  // the lead change is the only news
      // Learned or fired, the next read of the same scores has nothing new
      CHECK(!golf_moments_event(late, s, 401811924, live1, s.ms + 5 * min));
      ::espn::golf::GolfMoments again;
      ::espn::golf::detect_golf_moments(nr, late, again);
      CHECK_EQ(again.count, 0);
      return leaders(lm);
    };
    // Mid-round the reads come every 5 minutes. One or two that don't come
    // lose nothing; the screen dark for 30 minutes or the night does.
    CHECK_EQ(after(5 * min, true, true), 1);
    CHECK_EQ(after(15 * min, true, true), 1);
    CHECK_EQ(after(15 * min + 1, true, true), 0);
    CHECK_EQ(after(30 * min, true, true), 0);
    CHECK_EQ(after(9 * 60 * min, true, true), 0);
    // The round ended, or began, in the gap: the holes played in it are old
    CHECK_EQ(after(30 * min, true, false), 0);
    CHECK_EQ(after(30 * min, false, true), 0);
    // No round at either end: the reads come every 30 minutes
    CHECK_EQ(after(30 * min, false, false), 1);
    CHECK_EQ(after(60 * min, false, false), 1);
    CHECK_EQ(after(60 * min + 1, false, false), 0);
    // millis() wraps after 49 days: 5 minutes across the wrap is 5 minutes
    {
      ::espn::golf::GolfMomentState wrap = st;
      GolfMomentsSeen w{401811924, 0xFFFFFFFFu - min, true};
      CHECK(!golf_moments_event(wrap, w, 401811924, true, 4 * min));
    }
    // A gap keeps the memory: a playoff seen before it is still known at the
    // final, whose status no longer says so, and no cut plays twice
    {
      ::espn::golf::GolfMomentState late = st;
      late.playoff_done = late.cut_done = true;
      GolfMomentsSeen s = seen;
      CHECK(golf_moments_event(late, s, 401811924, true, seen.ms + 30 * min));
      CHECK(late.playoff_done && late.cut_done && !late.primed);
      CHECK(golf_moments_event(late, s, 401811925, true, s.ms + 5 * min));  // another event forgets both
      CHECK(!late.playoff_done && !late.cut_done);
    }
  }

  // A moment found as the Golf page's turn ends waits in the queue: it plays
  // when the page is back within 3 minutes, not later
  for (uint32_t away : {30u * 1000, 180u * 1000, 180u * 1000 + 1}) {
    GolfPageState turn;
    GolfPageIn tin = page_in(b, &extra, q.at_ms - 1000);
    golf_draw(c, tin, turn);  // the turn's last frame
    golf_film_push(turn, q);
    tin.now_ms = q.at_ms + away;
    golf_draw(c, tin, turn);
    CHECK((turn.film.film == ::golf::Film::kHoleInOne) == (away <= 180u * 1000));
    CHECK_EQ((int) turn.nfilm, 0);
  }

  // Films left waiting while the page was down don't keep a new one out: a
  // queue of old aces, then an eagle 10 minutes on
  {
    GolfPageState old;
    for (int i = 0; i < 3; i++)
      golf_film_push(old, q);
    CHECK_EQ((int) old.nfilm, 3);
    GolfFilmCue e = q;
    e.film = ::golf::Film::kEagle;
    e.at_ms = q.at_ms + 10u * 60 * 1000;
    golf_film_push(old, e);
    CHECK_EQ((int) old.nfilm, 1);
    CHECK(old.film_q[0].film == ::golf::Film::kEagle);
    // One old, two not: the two keep their order and the new one follows
    GolfPageState mix;
    GolfFilmCue m2 = e, m3 = e;
    m2.at_ms = e.at_ms - 60u * 1000;
    m2.hole = 7;
    m3.hole = 8;
    golf_film_push(mix, q);
    golf_film_push(mix, m2);
    golf_film_push(mix, m3);
    CHECK_EQ((int) mix.nfilm, 2);
    CHECK(mix.film_q[0].hole == 7 && mix.film_q[1].hole == 8);
  }

  // Every film draws something at both sizes, with its words
  const ::golf::Film films[] = {::golf::Film::kHoleInOne, ::golf::Film::kNewLeader, ::golf::Film::kPlayoff,
                                ::golf::Film::kEagle, ::golf::Film::kBackNine, ::golf::Film::kBirdiePutt};
  const char *names[] = {"ace", "leader", "playoff", "eagle", "nine", "birdie"};
  for (int w : {128, 64}) {
    for (size_t f = 0; f < sizeof(films) / sizeof(films[0]); f++) {
      GolfFilmCue fq = q;
      fq.film = films[f];
      fq.dur = ::golf::film_duration(films[f]);
      fq.at_ms = 1000;
      fq.ntop = 2;
      fq.top_id[0] = KOEPKA;
      snprintf(fq.top[0], sizeof(fq.top[0]), "Koepka");
      fq.top_id[1] = GREYSERMAN;
      snprintf(fq.top[1], sizeof(fq.top[1]), "Greyserman");
      fq.strokes = films[f] == ::golf::Film::kEagle ? 3 : films[f] == ::golf::Film::kBirdiePutt ? 4 : 1;
      fq.par = films[f] == ::golf::Film::kHoleInOne ? 3 : 5;
      fq.margin = 1;
      fq.thru = 14;
      snprintf(fq.event, sizeof(fq.event), "RSM Classic");
      Pic fp(w, 64);
      GolfCanvas fc = fp.canvas();
      GolfPageState fps;
      GolfPageIn fin = page_in(b, &extra, 1000);
      golf_draw(fc, fin, fps);
      golf_film_push(fps, fq);
      const float dur = fq.dur;
      for (int k = 1; k <= 4; k++) {
        fin.now_ms = 1100 + (uint32_t) (dur * 1000.0f * (float) k / 5.0f);
        golf_draw(fc, fin, fps);
        CHECK(fps.film.film == films[f]);
        int lit = 0;
        for (uint16_t v : fp.px)
          lit += v != 0;
        CHECK(lit > 50);
        char name[48];
        snprintf(name, sizeof(name), "film-%s-%d-%d", names[f], w, k);
        save(fp, name);
      }
    }
  }
}

// 64 wide: the eagle film says whose eagle on its top line, and a playoff
// golfer's 12 letter name is drawn whole (60 px of the 64).
static void test_film_names_64() {
  GolfPageIn in;
  GolfPageState ps;
  GolfFilmCue &q = ps.film;
  q.film = ::golf::Film::kEagle;
  snprintf(q.name, sizeof(q.name), "Koepka");
  q.par = 5;
  q.strokes = 3;
  q.total = -12;
  for (float t : {0.2f, 3.0f}) {
    Pic p(64, 64);
    GolfCanvas c = p.canvas();
    ::espn::detail::golf_film(c, in, ps, t);
    CHECK(p.count_in(kGolfWhite, 0, 0, 40, 7) > 20);  // KOEPKA, in white with nobody followed
  }
  {
    Pic p(64, 64);
    GolfCanvas c = p.canvas();
    ::espn::detail::golf_film(c, in, ps, 3.0f);
    save(p, "film-eagle-64-name");
    Pic wp(128, 64);
    GolfCanvas wc = wp.canvas();
    ::espn::detail::golf_film(wc, in, ps, 0.2f);
    CHECK_EQ(wp.count_in(kGolfWhite, 0, 0, 60, 7), 0);  // 128 wide: by the score, from the tick
  }

  q = GolfFilmCue{};
  q.film = ::golf::Film::kPlayoff;
  q.ntop = 2;
  q.top_id[0] = 1;
  q.top_id[1] = 2;
  snprintf(q.top[0], sizeof(q.top[0]), "Thorbjornsen");
  snprintf(q.top[1], sizeof(q.top[1]), "Greyserman");
  float on = -1;
  for (float t = 0; t < 7.5f && on < 0; t += 0.05f)
    if (::golf::playoff_on_tee(2, 64, t) == 0)
      on = t;
  CHECK(on >= 0);
  Pic p(64, 64);
  GolfCanvas c = p.canvas();
  ::espn::detail::golf_film(c, in, ps, on);
  save(p, "film-playoff-64-long-name");
  const ::golf::FilmText spot = ::golf::playoff_name_spot(0, 2, 64, 64);
  const uint32_t shirt = kGolferColours[1];
  // Centred on 32, THORBJORNSEN runs from x 2: its T is in the first four
  // columns. Cut to 11 letters it would start at x 5.
  CHECK(p.count_in(shirt, 0, spot.y, 3, spot.y + 7) > 0);
  CHECK(p.count_in(shirt, 60, spot.y, 63, spot.y + 7) > 0);
}

// The new leader film's board under the crown is this read's: the old
// leader dropped from -12 to -9 and the golfer at -11 leads, so no row reads
// -12 once the crown is on, and the rows are in this read's order.
static bool total_drawn(const Pic &p, int y, int total, uint32_t rgb) {
  char tot[8];
  golf_par_text(tot, sizeof(tot), total);
  Pic ref(p.w, p.h);
  GolfCanvas rc = ref.canvas();
  golf_text_r(rc, p.w - 1, y, tot, rgb);
  // The text's own pixels, whatever is behind them
  const uint16_t v = ::golf::race_565(rgb);
  for (int yy = y; yy < y + 8 && yy < p.h; yy++)
    for (int x = p.w - 1 - golf_text_w(tot); x < p.w; x++)
      if ((p.at(x, yy) == v) != (ref.at(x, yy) == v))
        return false;
  return true;
}

static void test_leader_film_board() {
  GolfBoard b;
  b.valid = true;
  b.state = GolfState::IN;
  b.rows.push_back(row(1, 1, false, GREYSERMAN, "Greyserman", "-11", "-1", 12));
  b.rows.push_back(row(2, 2, false, LI, "Li", "-10", "E", 12));
  b.rows.push_back(row(3, 3, false, HOJGAARD, "Hojgaard", "-9", "+2", 12));
  for (int w : {128, 64}) {
    GolfPageIn in;
    in.board = &b;
    GolfPageState ps;
    const uint32_t ids[3] = {HOJGAARD, GREYSERMAN, LI};
    const int16_t was[3] = {-12, -11, -10};
    for (int i = 0; i < 3; i++) {
      ps.before[i].id = ids[i];
      ps.before[i].total = was[i];
      ps.now[i].id = b.rows[i].id;
    }
    ps.now[0].total = -11;
    ps.now[1].total = -10;
    ps.now[2].total = -9;
    ps.nbefore = ps.nnow = 3;
    GolfFilmCue &q = ps.film;
    q.film = ::golf::Film::kNewLeader;
    q.id = GREYSERMAN;
    snprintf(q.name, sizeof(q.name), "Greyserman");
    q.total = -11;
    q.margin = 1;
    q.thru = 12;
    const ::golf::FilmSpec &spec = ::golf::film_spec(::golf::Film::kNewLeader);
    const int rh = w >= 128 ? 12 : 10;
    // At the opening the board is the read before: Hojgaard -12 on top
    {
      Pic p(w, 64);
      GolfCanvas c = p.canvas();
      ::espn::detail::golf_film(c, in, ps, 0.2f);
      CHECK(total_drawn(p, 10, -12, golf_score_rgb(-12)));
    }
    // Under the crown: 2 Li -10, 3 Hojgaard -9
    const float end = ::golf::film_duration(::golf::Film::kNewLeader);
    for (float t : {spec.start[::golf::kLeaderCrown] + 0.5f, end - 0.1f}) {
      Pic p(w, 64);
      GolfCanvas c = p.canvas();
      ::espn::detail::golf_film(c, in, ps, t);
      char name[48];
      snprintf(name, sizeof(name), "film-leader-board-%d-%d", w, (int) (t * 10));
      save(p, name);
      CHECK(total_drawn(p, 10, -11, golf_score_rgb(-11)));
      CHECK(total_drawn(p, 10 + rh, -10, golf_score_rgb(-10)));
      CHECK(total_drawn(p, 10 + 2 * rh, -9, golf_score_rgb(-9)));
    }
  }
}

// An eagle by a golfer whose total isn't known: after a weather delay they
// are still finishing round 1 while the read is in round 2. The film draws
// no score, as the birdie film does, rather than INT16_MIN's "-32766".
static void test_eagle_no_total() {
  ::golf::FilmText score{};
  score.id = ::golf::FilmTextId::kScore;
  ::golf::FilmText place{};
  place.id = ::golf::FilmTextId::kPlace;
  ::golf::FilmText title{};
  title.id = ::golf::FilmTextId::kTitle;
  const float end = ::golf::film_duration(::golf::Film::kEagle);
  char out[24];

  GolfFilmCue q;
  q.film = ::golf::Film::kEagle;
  snprintf(q.name, sizeof(q.name), "Koepka");
  q.par = 5;
  q.strokes = 3;
  q.total = ::espn::golf::kNoTotal;
  for (bool wide : {true, false}) {
    for (float t : {0.0f, 1.0f, end / 2, end}) {
      CHECK(!::espn::detail::golf_film_word(q, score, t, wide, out, sizeof(out)));
      CHECK(strchr(out, '3') == nullptr);  // no "-32766" to "-32768"
    }
    CHECK(!::espn::detail::golf_film_word(q, place, end, wide, out, sizeof(out)));
    CHECK(::espn::detail::golf_film_word(q, title, 1.0f, wide, out, sizeof(out)) && strcmp(out, "EAGLE") == 0);
  }

  // A known total still ticks: -4 before the eagle, -6 after
  q.total = -6;
  CHECK(::espn::detail::golf_film_word(q, score, 0.0f, true, out, sizeof(out)) && strcmp(out, "-4") == 0);
  CHECK(::espn::detail::golf_film_word(q, score, end, true, out, sizeof(out)) && strcmp(out, "-6") == 0);

  // Through the moments: the read is in round 2, the golfer is through 14
  // holes of round 1 (all 4s on par 4s), then makes a 3 on the par 5 15th
  ::espn::golf::GolfCompetitor late{}, ahead{};
  snprintf(late.id.data(), late.id.size(), "%u", (unsigned) KOEPKA);
  late.round_to_par[0] = 0;
  for (int h = 0; h < 14; h++) {
    late.strokes[0][h] = 4;
    set_par(late, 1, h + 1, 4);
  }
  late.current_round = 1;
  late.thru = 14;
  // Someone through round 1 and into round 2, so the field has a standing
  snprintf(ahead.id.data(), ahead.id.size(), "%u", (unsigned) GREYSERMAN);
  ahead.round_to_par[0] = -3;
  for (int h = 0; h < 18; h++)
    ahead.strokes[0][h] = 4;
  ahead.round_to_par[1] = 0;
  for (int h = 0; h < 5; h++)
    ahead.strokes[1][h] = 4;
  ahead.current_round = 2;
  ahead.thru = 5;
  ::espn::golf::GolfCompetitor field[2] = {late, ahead};
  ::espn::golf::GolfRead r;
  r.field = field;
  r.count = 2;
  r.round = 2;
  ::espn::golf::GolfMomentState st;
  ::espn::golf::GolfMoments m;
  ::espn::golf::detect_golf_moments(r, st, m);  // learns the field
  CHECK_EQ(m.count, 0);
  field[0].strokes[0][14] = 3;
  set_par(field[0], 1, 15, 5);
  field[0].round_to_par[0] = -2;
  field[0].thru = 15;
  ::espn::golf::detect_golf_moments(r, st, m);
  const ::espn::golf::GolfMoment *eagle = nullptr;
  for (uint8_t i = 0; i < m.count; i++)
    if (m.list[i].kind == ::espn::golf::GolfMomentKind::kEagle)
      eagle = &m.list[i];
  CHECK(eagle != nullptr);
  if (eagle == nullptr)
    return;
  CHECK_EQ(eagle->round, 1);
  CHECK_EQ(eagle->hole, 15);
  CHECK_EQ(eagle->par, 5);
  CHECK_EQ(eagle->total_after, ::espn::golf::kNoTotal);
  CHECK_EQ(eagle->place_after, 0);

  GolfBoard b = rsm_board(true, 2000);
  b.all.assign(field, field + 2);
  GolfBoard::Name kn{};
  snprintf(kn.last, sizeof(kn.last), "Koepka");
  b.all_names.push_back(kn);
  b.all_names.push_back(GolfBoard::Name{});
  GolfFilmCue cue;
  CHECK(golf_film_cue(*eagle, b, 5000, cue));
  CHECK(cue.film == ::golf::Film::kEagle);
  CHECK_EQ(cue.total, ::espn::golf::kNoTotal);
  for (float t : {1.0f, end})
    CHECK(!::espn::detail::golf_film_word(cue, score, t, true, out, sizeof(out)));

  // The film still plays at both sizes, its title up and no red score in
  // the band at the bottom; the same frame with a known total has one
  const std::vector<GolfExtra> extra = rsm_extra();
  for (int w : {128, 64}) {
    for (bool known : {false, true}) {
      GolfFilmCue fq = cue;
      if (known)
        fq.total = -6;
      Pic p(w, 64);
      GolfCanvas c = p.canvas();
      GolfPageState ps;
      GolfPageIn in = page_in(b, &extra, 5000);
      golf_draw(c, in, ps);
      golf_film_push(ps, fq);
      in.now_ms = 5100;
      golf_draw(c, in, ps);
      in.now_ms = 5100 + (uint32_t) (end * 1000.0f * 0.9f);
      golf_draw(c, in, ps);
      CHECK(ps.film.film == ::golf::Film::kEagle);
      CHECK(p.count(::golf::kTextGold) > 0);  // EAGLE
      const int red = p.count_in(::golf::kTextRed, 0, 64 - 14, w - 1, 63);
      CHECK(known ? red > 0 : red == 0);
      char name[40];
      snprintf(name, sizeof(name), "film-eagle-%s-%d", known ? "total" : "nototal", w);
      save(p, name);
    }
  }
}

// The cut line on a panel: the cut comes from the event's leaderboard, read
// in round 1 when there is none yet, so it is read again after round 2 and
// the moments get it from the board. Real documents: the RSM Classic's
// scoreboard in round 3 (66 golfers through, 81 out) and its leaderboard,
// whose cut ESPN sent as -2 with 66 through.
struct DocSource : espn::ByteSource {
  const std::string &s;
  size_t at{0};
  explicit DocSource(const std::string &str) : s(str) {}
  size_t next_block(char *dst, size_t n) override {
    size_t k = std::min(n, s.size() - at);
    memcpy(dst, s.data() + at, k);
    at += k;
    return k;
  }
};

static void test_cut_line() {
  // When the leaderboard is read again for the cut
  {
    GolfBoard b;
    b.event_id = 401850981;
    b.course_event = b.event_id;
    b.cut.round = 2;
    b.round = 1;
    b.state = GolfState::IN;
    CHECK(!golf_cut_read_due(b));  // round 1
    b.round = 2;
    CHECK(!golf_cut_read_due(b));  // round 2 under way
    b.round_done = true;
    CHECK(golf_cut_read_due(b));  // round 2 over
    b.round = 3;
    b.round_done = false;
    CHECK(golf_cut_read_due(b));  // round 3 under way, no cut read yet
    b.cut.tries = kGolfCutTries - 1;
    CHECK(golf_cut_read_due(b));
    b.cut.tries = kGolfCutTries;
    CHECK(!golf_cut_read_due(b));  // tried enough: an event whose cut never comes
    b.cut.tries = 0;
    b.cut.made = true;
    CHECK(!golf_cut_read_due(b));  // made: read once is enough
    b.cut.made = false;
    b.cut.round = 0;
    CHECK(!golf_cut_read_due(b));  // no cut this week (the Hero World Challenge)
    b.cut.round = 2;
    b.course_event = 0;
    CHECK(!golf_cut_read_due(b));  // the first course read hasn't worked: it reads the cut too
    b.course_event = 401850980;
    CHECK(!golf_cut_read_due(b));  // read for last week's event
    b.course_event = b.event_id;
    b.round = 0;
    b.state = GolfState::POST;
    CHECK(golf_cut_read_due(b));  // a final with no round: past the cut either way
    b.cut.round = 3;
    CHECK(!golf_cut_read_due(b));  // a 54 hole cut: the moments only use one after round 2
    b.cut.round = 2;
    b.event_id = 0;
    b.course_event = 0;
    CHECK(!golf_cut_read_due(b));
  }

  // A read the job has no time left for uses none of the tries: the read is
  // still due after any number of them. Reads that start stop at the cap.
  {
    GolfBoard b;
    b.event_id = 401850981;
    b.course_event = b.event_id;
    b.cut.round = 2;
    b.round = 3;
    b.state = GolfState::IN;
    for (int i = 0; i < kGolfCutTries + 2; i++)
      CHECK(!golf_cut_try(b, true));
    CHECK_EQ(b.cut.tries, 0);
    CHECK(golf_cut_read_due(b));
    CHECK(!golf_cut_gave_up(b));
    int sent = 0;
    while (golf_cut_read_due(b) && sent < 20) {
      CHECK(golf_cut_try(b, false));
      sent++;
    }
    CHECK_EQ(sent, (int) kGolfCutTries);
    CHECK(golf_cut_gave_up(b));
  }

  // A read again for the cut keeps what the first read found when the new
  // one comes back without a course or a cut round; the first read of an
  // event takes what it gets. Then the WARN once the tries are spent.
  {
    GolfBoard b;
    b.event_id = 401850981;
    golf_course_read_done(b, 10586, 2, GolfBoardCut{2, 0, false, 0});
    CHECK_EQ(b.course_event, b.event_id);
    CHECK_EQ(b.course_id, (uint32_t) 10586);
    CHECK_EQ(b.courses, 2);
    CHECK_EQ(b.cut.round, 2);
    CHECK(!golf_cut_gave_up(b));
    golf_course_read_done(b, 0, 0, GolfBoardCut{0, 0, false, 1});  // no courses, no tournament block
    CHECK_EQ(b.course_id, (uint32_t) 10586);
    CHECK_EQ(b.courses, 2);
    CHECK_EQ(b.cut.round, 2);
    CHECK_EQ(b.cut.tries, 1);
    golf_course_read_done(b, 10586, 2, GolfBoardCut{2, -2, true, 2});
    CHECK(b.cut.made);
    CHECK_EQ(b.cut.score, -2);
    CHECK(!golf_cut_gave_up(b));
    GolfBoard n;  // next week: a first read with no course stays empty
    n.event_id = 401850982;
    n.course_id = 10586;
    golf_course_read_done(n, 0, 0, GolfBoardCut{});
    CHECK_EQ(n.course_id, (uint32_t) 0);
    CHECK_EQ(n.cut.round, 0);
    CHECK(!golf_cut_gave_up(n));  // no cut this week isn't giving up
    n.cut = GolfBoardCut{2, 0, false, kGolfCutTries};
    CHECK(golf_cut_gave_up(n));
    n.cut.tries = kGolfCutTries - 1;
    CHECK(!golf_cut_gave_up(n));
  }

  // Only a cut made after round 2 reaches the moments; an even par cut is 0.
  {
    GolfBoard b;
    b.cut = GolfBoardCut{2, 0, true, 1};
    CHECK_EQ(golf_moments_cut(b), 0);
    b.cut.made = false;
    CHECK_EQ(golf_moments_cut(b), ::espn::golf::kNoCut);
    b.cut = GolfBoardCut{3, -1, true, 1};
    CHECK_EQ(golf_moments_cut(b), ::espn::golf::kNoCut);
  }

  const std::string sb = slurp("fixtures/scoreboard_pga_20261121_suspended.json");
  const std::string lb = slurp("fixtures/golf_lb_rsm.json");
  CHECK(!sb.empty() && !lb.empty());
  GolfBoard b;
  CHECK(parse_golf(sb, League::PGA, nullptr, 0, b, true));
  CHECK_EQ(b.round, 3);
  CHECK_EQ(b.all.size(), (size_t) 147);
  if (b.all.size() != 147)
    return;
  // The course read from round 1: the cut round is known, the cut isn't
  b.course_event = b.event_id;
  b.cut.round = 2;
  CHECK_EQ(golf_moments_cut(b), ::espn::golf::kNoCut);
  CHECK(golf_cut_read_due(b));

  std::vector<::espn::golf::GolfCompetitor> field(b.all.begin(), b.all.end());
  ::espn::golf::GolfRead r;
  r.field = field.data();
  r.count = (uint16_t) field.size();
  r.round = b.round;
  r.round_complete = b.round_done;
  r.gone = b.all_gone.data();
  r.cut = golf_moments_cut(b);
  static ::espn::golf::GolfMomentState st;
  ::espn::golf::reset_golf_moments(st);
  ::espn::golf::GolfMoments m;
  ::espn::golf::detect_golf_moments(r, st, m);  // learns the field
  CHECK_EQ(m.count, 0);
  ::espn::golf::detect_golf_moments(r, st, m);  // no cut yet: nothing to say
  CHECK_EQ(m.count, 0);

  // The leaderboard read again: ESPN's cut, made
  uint32_t id = 0;
  uint8_t courses = 0;
  b.cut.tries = 1;
  DocSource src(lb);
  CHECK(espn::parse_golf_courses_from(src, id, courses, b.cut));
  CHECK(b.cut.made);
  CHECK_EQ(b.cut.score, -2);
  CHECK_EQ(b.cut.round, 2);
  CHECK_EQ(b.cut.tries, 1);  // the read leaves the count to the caller
  CHECK(!golf_cut_read_due(b));
  r.cut = golf_moments_cut(b);
  CHECK_EQ(r.cut, -2);
  ::espn::golf::detect_golf_moments(r, st, m);
  CHECK_EQ(m.count, 1);
  if (m.count == 1) {
    const ::espn::golf::GolfMoment &c = m.list[0];
    CHECK(c.kind == ::espn::golf::GolfMomentKind::kCutLine);
    CHECK_EQ(c.cut, -2);
    CHECK_EQ(c.made, 66);  // ESPN's cutCount
    CHECK_EQ(c.inside_total, -2);
    // The film's rows, worked out by hand from the round 3 scoreboard's
    // order: the last three of the 66 on -2, Mitchell last on the number,
    // then the first two of those that missed on -1.
    GolfFilmCue q;
    CHECK(golf_film_cue(c, b, 5000, q));
    CHECK(q.film == ::golf::Film::kCutLine);
    const char *names[::espn::golf::kCutRows] = {"Silverman", "Putnam", "Mitchell", "Duncan", "Peterson"};
    const int totals[::espn::golf::kCutRows] = {-2, -2, -2, -1, -1};
    for (int i = 0; i < ::espn::golf::kCutRows; i++) {
      CHECK(strcmp(q.cut_name[i], names[i]) == 0);
      CHECK_EQ(q.cut_total[i], totals[i]);
    }
    // Settled, before the stamp: three white or gold rows above the line,
    // the one on the number gold, two dim under it. At both sizes.
    const float settled = ::golf::film_spec(::golf::Film::kCutLine).start[::golf::kCutStamp] - 0.1f;
    for (int w : {128, 64}) {
      Pic p(w, 64);
      GolfCanvas cv = p.canvas();
      GolfPageState ps;
      ps.film = q;
      GolfPageIn in = page_in(b, nullptr, 5000);
      ::espn::detail::golf_film(cv, in, ps, settled);
      save(p, w == 128 ? "film-cut-128-settled" : "film-cut-64-settled");
      const int top = 10;  // row i's top is 10 + 9 i
      CHECK(p.count_in(kGolfWhite, 0, top, w / 2, top + 16) > 20);       // two names
      CHECK_EQ(p.count_in(kGolfGold, 0, top, w / 2, top + 16), 0);
      CHECK(p.count_in(kGolfGold, 0, top + 18, w / 2, top + 25) > 10);   // the number
      CHECK(p.count_in(kGolfDim, 0, top + 27, w - 1, top + 43) > 20);        // two out
      CHECK_EQ(p.count_in(kGolfWhite, 0, top + 27, w - 1, top + 43), 0);
      CHECK(p.count_in(kGolfRed, w - 14, top, w - 1, top + 25) > 10);        // -2s in red
    }
    // A cut with only one golfer through and none out (the moments leave the
    // other rows empty): the empty rows draw nothing, no name and no total.
    GolfFilmCue one = q;
    for (int i = 0; i < ::espn::golf::kCutRows; i++)
      if (i != 2) {
        one.cut_name[i][0] = '\0';
        one.cut_total[i] = ::espn::golf::kNoTotal;
      }
    for (int w : {128, 64}) {
      Pic p(w, 64);
      GolfCanvas cv = p.canvas();
      GolfPageState ps;
      ps.film = one;
      GolfPageIn in = page_in(b, nullptr, 5000);
      ::espn::detail::golf_film(cv, in, ps, settled);
      const int top = 10;
      CHECK_EQ(p.count_in(kGolfWhite, 0, top, w - 1, top + 16), 0);
      CHECK_EQ(p.count_in(kGolfRed, 0, top, w - 1, top + 16), 0);
      CHECK(p.count_in(kGolfGold, 0, top + 18, w / 2, top + 25) > 10);  // Mitchell stays
      CHECK_EQ(p.count_in(kGolfDim, 0, top + 27, w - 1, top + 43), 0);
    }
  }
  ::espn::golf::detect_golf_moments(r, st, m);  // once
  CHECK_EQ(m.count, 0);
}

// Round 3 of the RSM (suspended before anyone teed off): 66 made the cut at
// -2 or better, 79 missed it with 36-hole totals from -1 to +13, and two
// withdrew after round 1. The read keeps the whole field for the moments and
// marks those 81 as gone, so a moment's place leaves them out as the board
// does. Kevin Mitchell (66th, -2) makes 7 on the 1st and 2 on the 2nd (all
// par 4s here): his eagle film says 66th, alone, from +1 to -1. Counting the
// missed cuts it said T93 before (27 of them at -1 or E, 13 more on +1) and
// T66 after (9 on -1).
static void test_missed_cut_place() {
  std::string doc = slurp("fixtures/scoreboard_pga_20261121_suspended.json");
  CHECK(!doc.empty());
  GolfBoard b;
  CHECK(parse_golf(doc, League::PGA, nullptr, 0, b, true));
  CHECK_EQ(b.round, 3);
  CHECK_EQ(b.all.size(), (size_t) 147);
  CHECK_EQ(b.all_gone.size(), b.all.size());
  if (b.all.size() != 147 || b.all_gone.size() != 147)
    return;
  int gone = 0;
  for (size_t i = 0; i < b.all_gone.size(); i++) {
    gone += b.all_gone[i];
    CHECK_EQ(b.all_gone[i], i < 66 ? 0 : 1);
  }
  CHECK_EQ(gone, 81);
  // The board's own rows agree: the top ten are all in
  for (const GolfRow &r : b.rows)
    CHECK(r.gone == GolfGone::NO);

  const int mitchell = 65;
  CHECK(strcmp(b.all[mitchell].id.data(), "8906") == 0);
  CHECK_EQ(b.all[mitchell].round_to_par[0] + b.all[mitchell].round_to_par[1], -2);
  std::vector<::espn::golf::GolfCompetitor> field(b.all.begin(), b.all.end());
  ::espn::golf::MomentCourse course;
  course.par.fill(4);

  for (bool flags : {true, false}) {
    ::espn::golf::GolfRead r;
    r.field = field.data();
    r.count = (uint16_t) field.size();
    r.round = 3;
    r.course = &course;
    r.gone = flags ? b.all_gone.data() : nullptr;
    static ::espn::golf::GolfMomentState st;
    ::espn::golf::reset_golf_moments(st);
    ::espn::golf::GolfMoments m;
    ::espn::golf::GolfCompetitor &k = field[mitchell];
    k = b.all[mitchell];
    ::espn::golf::detect_golf_moments(r, st, m);  // learns the field
    CHECK_EQ(m.count, 0);
    k.strokes[2][0] = 7;
    k.round_to_par[2] = 3;
    k.current_round = 3;
    k.thru = 1;
    ::espn::golf::detect_golf_moments(r, st, m);
    CHECK_EQ(m.count, 0);
    k.strokes[2][1] = 2;
    k.round_to_par[2] = 1;
    k.thru = 2;
    ::espn::golf::detect_golf_moments(r, st, m);
    CHECK_EQ(m.count, 1);
    if (m.count != 1)
      continue;
    const ::espn::golf::GolfMoment &e = m.list[0];
    CHECK(e.kind == ::espn::golf::GolfMomentKind::kEagle);
    CHECK_EQ(e.golfer, mitchell);
    CHECK_EQ(e.hole, 2);
    CHECK_EQ(e.total_before, 1);
    CHECK_EQ(e.total_after, -1);
    if (flags) {
      CHECK_EQ(e.place_before, 66);
      CHECK(!e.tied_before);
      CHECK_EQ(e.place_after, 66);
      CHECK(!e.tied_after);
    } else {
      // What dev showed: the missed cuts counted
      CHECK_EQ(e.place_before, 93);
      CHECK(e.tied_before);
      CHECK_EQ(e.place_after, 66);
      CHECK(e.tied_after);
    }
  }
}

// ---- Your golfer's cells in the mockup's colours -----------------------------

// A golfer from a recorded RSM Classic competitor (fixtures/golf_competitor_
// rsm_*.json, as ESPN sent him): rounds after `last` dropped, and in round
// `last` only the first `holes` holes ESPN lists kept. Hole `no_to_par` (1 to
// 18, 0 for none) of round `last` loses its to-par, as when ESPN writes
// "OTHER" for 4 or more over or sends none.
static ::espn::golf::GolfCompetitor rsm_golfer(const char *path, int last, int holes = 18, int no_to_par = 0) {
  ::espn::golf::GolfCompetitor g{};
  const std::string doc = slurp(path);
  JsonDocument d;
  CHECK(!doc.empty() && !deserializeJson(d, doc, DeserializationOption::NestingLimit(20)));
  JsonArray rounds = d["linescores"].as<JsonArray>();
  for (size_t i = rounds.size(); i-- > 0;) {
    const int p = rounds[i]["period"] | 0;
    if (p > last) {
      rounds.remove(i);
      continue;
    }
    if (p != last)
      continue;
    JsonArray hs = rounds[i]["linescores"].as<JsonArray>();
    while ((int) hs.size() > holes)
      hs.remove(hs.size() - 1);
    for (JsonObject h : hs)
      if ((h["period"] | 0) == no_to_par)
        h.remove("scoreType");
  }
  CHECK(::espn::golf::parse_golf_competitor(d.as<JsonObjectConst>(), g));
  return g;
}

static const char *kGreyserman = "fixtures/golf_competitor_rsm_greyserman_raw.json";
static const char *kThorbjornsen = "fixtures/golf_competitor_rsm_raw.json";
constexpr uint32_t kGreysermanId = 11101, kThorbjornsenId = 4425904;

// The RSM board with `you` followed and `field` (when not null) on it too,
// from a course read that found `courses` courses (0: none read yet).
static GolfBoard card_board(const ::espn::golf::GolfCompetitor &you, uint32_t you_id,
                            const ::espn::golf::GolfCompetitor *field, uint8_t courses, uint8_t round) {
  GolfBoard b = rsm_board(true, 400);
  b.round = round;
  b.event_id = 401703519;
  b.course_event = courses != 0 ? b.event_id : 0;
  b.courses = courses;
  GolfRow y = row(13, 2, true, you_id, "You", "-17", "-4", you.thru, true);
  y.scores = you;
  b.rows.push_back(y);
  if (field != nullptr) {
    GolfRow f = row(14, 2, true, 999, "Field", "-13", "-3", field->thru);
    f.scores = *field;
    b.rows.push_back(f);
  }
  return b;
}

static void feed_card(const GolfBoard &b, uint32_t you_id, GolfPageIn &in, GolfExtra *extra,
                      ::golf::CardRound &card) {
  static uint32_t follow[1];
  follow[0] = you_id;
  in = GolfPageIn{};
  in.board = &b;
  in.follow = follow;
  in.nfollow = 1;
  in.scenes = 1u << (uint8_t) GolfScene::GOLFER;
  golf_page_feed(in, extra, card);
}

// Each cell's fill against the classes worked out from the recording by a
// separate script (B birdie, b bogey, . par or no fill, - not checked): its
// top left pixel, which the strokes digit never covers.
static int cells_off(const Pic &p, const char *want) {
  int off = 0;
  for (int h = 1; h <= ::golf::kHoles; h++) {
    const ::golf::CardRect r = ::golf::card_cell(p.w, h, p.h);
    uint32_t rgb = 0;
    if (want[h - 1] == '-')
      continue;
    if (want[h - 1] == 'B')
      rgb = 0xC81414;  // the mockup's birdie red
    else if (want[h - 1] == 'b')
      rgb = 0x1E46C8;  // its bogey blue
    if (p.at(r.x, r.y) != ::golf::card_565(rgb)) {
      printf("  hole %d: 0x%04x\n", h, p.at(r.x, r.y));
      off++;
    }
  }
  return off;
}

static void test_card_colours() {
  // Round 4 of the RSM Classic, on the Seaside course in a week played on
  // two: Greyserman birdied the 4th, 6th, 7th, 8th and 13th and bogeyed the
  // 15th (6 on the par 5) for -4.
  {
    const auto grey = rsm_golfer(kGreyserman, 4);
    GolfBoard b = card_board(grey, kGreysermanId, nullptr, 2, 4);
    GolfPageIn in;
    GolfExtra extra[kGolfRowsMax];
    ::golf::CardRound card;
    feed_card(b, kGreysermanId, in, extra, card);
    CHECK(in.card == &card);
    CHECK_EQ(card.round, 4);
    CHECK_EQ(card.thru, 18);
    CHECK(card.pars_fit);
    CHECK(card.today_known && card.today == -4);
    const char *want = "...B.BBB....B.b...";
    for (int h = 0; h < ::golf::kHoles; h++) {
      const ::golf::HoleClass c = card.cls[h];
      CHECK(want[h] == 'B'   ? c == ::golf::HoleClass::kBirdie
            : want[h] == 'b' ? c == ::golf::HoleClass::kBogey
                             : c == ::golf::HoleClass::kPar);
    }
    // 128 x 64, 64 x 64, then the bigger screens: the 128 x 128 square and
    // the 256 x 64 strip, where the cells and their digits are bigger
    const int sizes[4][2] = {{128, 64}, {64, 64}, {128, 128}, {256, 64}};
    const char *names[4] = {"card_colours_r4_128", "card_colours_r4_64", "card_colours_r4_square",
                            "card_colours_r4_strip"};
    for (int k = 0; k < 4; k++) {
      const int w = sizes[k][0], h = sizes[k][1];
      Pic p(w, h);
      GolfCanvas c = p.canvas();
      GolfPageState ps;
      in.now_ms = 1000;
      CHECK(golf_draw(c, in, ps) == GolfScene::GOLFER);
      in.now_ms = 1000 + 3000;  // every cell lit
      golf_draw(c, in, ps);
      save(p, names[k]);
      CHECK_EQ(cells_off(p, want), 0);
      // White strokes digits on the coloured cells: the birdie 2 on the 6th
      const ::golf::CardRect r6 = ::golf::card_cell(w, 6, h);
      CHECK(p.count_in(0xFFFFFF, r6.x, r6.y, r6.x + r6.w - 1, r6.y + r6.h - 1) > (k >= 2 ? 20 : 0));
      if (k == 2)
        CHECK(p.lit(0, 105, 127, 127) > 200);  // the back nine at the bottom of the square
      if (k == 3)
        CHECK(p.lit(200, 0, 255, 23) > 30);  // the total at the strip's right end
    }
  }
  // Round 2, which Thorbjornsen played on the Plantation course: its pars
  // come from ESPN's to-par for each of his holes, so his 5 on the 4th (a par
  // 5 there, a par 4 on Seaside) is a par, not a bogey. Birdies on the 5th,
  // 8th, 15th and 18th, a bogey on the 12th, -3.
  {
    const auto thor = rsm_golfer(kThorbjornsen, 2);
    GolfBoard b = card_board(thor, kThorbjornsenId, nullptr, 2, 2);
    GolfPageIn in;
    GolfExtra extra[kGolfRowsMax];
    ::golf::CardRound card;
    feed_card(b, kThorbjornsenId, in, extra, card);
    CHECK_EQ(card.round, 2);
    CHECK(card.pars_fit);
    CHECK(card.today == -3);
    CHECK(card.cls[3] == ::golf::HoleClass::kPar);
    Pic p(128, 64);
    GolfCanvas c = p.canvas();
    GolfPageState ps;
    in.now_ms = 1000;
    golf_draw(c, in, ps);
    in.now_ms = 1000 + 3000;
    golf_draw(c, in, ps);
    save(p, "card_colours_plantation_128");
    CHECK_EQ(cells_off(p, "....B..B...b..B..B"), 0);
  }
  // The same round with no to-par on the 12th, on the two-course week: no
  // par for it is safe to take from the field, so the card stays plain and
  // today is ESPN's -3. The field's pars here are Greyserman's round 2, on
  // the other course.
  {
    const auto thor = rsm_golfer(kThorbjornsen, 2, 18, 12);
    const auto grey = rsm_golfer(kGreyserman, 2);
    GolfBoard b = card_board(thor, kThorbjornsenId, &grey, 2, 2);
    GolfPageIn in;
    GolfExtra extra[kGolfRowsMax];
    ::golf::CardRound card;
    feed_card(b, kThorbjornsenId, in, extra, card);
    CHECK(in.card == &card);
    CHECK(!card.pars_fit);
    CHECK(card.today_known && card.today == -3);
    for (int h = 0; h < ::golf::kHoles; h++)
      CHECK(card.cls[h] == ::golf::HoleClass::kNoPar);
    Pic p(128, 64);
    GolfCanvas c = p.canvas();
    GolfPageState ps;
    in.now_ms = 1000;
    golf_draw(c, in, ps);
    in.now_ms = 1000 + 3000;
    golf_draw(c, in, ps);
    save(p, "card_colours_plain_128");
    CHECK_EQ(p.count(0xC81414), 0);
    CHECK_EQ(p.count(0x1E46C8), 0);
  }
  // A week on one course: Greyserman's round 4 through 9, with no to-par on
  // the 4th (his birdie 3), and Thorbjornsen's whole round 4 on the board.
  // The field gives the 4th its par 4, so it's still a birdie, and the 10th,
  // the hole he's on, is a par 4 (Seaside's card).
  {
    const auto grey = rsm_golfer(kGreyserman, 4, 9, 4);
    const auto thor = rsm_golfer(kThorbjornsen, 4);
    for (uint8_t courses : {1, 2, 0}) {
      GolfBoard b = card_board(grey, kGreysermanId, &thor, courses, 4);
      GolfPageIn in;
      GolfExtra extra[kGolfRowsMax];
      ::golf::CardRound card;
      feed_card(b, kGreysermanId, in, extra, card);
      CHECK(in.card == &card);
      CHECK_EQ(card.thru, 9);
      CHECK_EQ(card.on_hole, 10);
      if (courses == 1) {
        CHECK(card.pars_fit);
        CHECK_EQ(card.on_par, 4);
        CHECK(card.cls[3] == ::golf::HoleClass::kBirdie);
        CHECK(card.cls[5] == ::golf::HoleClass::kBirdie);
        Pic p(64, 64);
        GolfCanvas c = p.canvas();
        GolfPageState ps;
        in.now_ms = 1000;
        golf_draw(c, in, ps);
        in.now_ms = 1000 + 3000;
        golf_draw(c, in, ps);
        save(p, "card_colours_thru9_64");
        CHECK_EQ(cells_off(p, "...B.BBB.---------"), 0);  // - for holes to play
      } else {
        // Two courses, or no course read yet: the field's pars aren't
        // trusted, so the 4th has none, the card is plain and no par is
        // shown for the 10th.
        CHECK(!card.pars_fit);
        CHECK_EQ(card.on_par, 0);
        CHECK(card.cls[5] == ::golf::HoleClass::kNoPar);
      }
    }
  }
}

int main(int argc, char **argv) {
  if (argc == 3 && strcmp(argv[1], "--frames") == 0)
    g_frames = argv[2];
  test_scene_words();
  test_text();
  test_event_head();
  test_director();
  test_race_change();
  test_change_seen_once();
  test_change_after_film();
  test_which_films_tell_the_change();
  test_change_without_old_leader();
  test_second_read_while_held();
  test_held_climb();
  test_held_movers();
  test_spotlight_ties();
  test_flags_and_climb();
  test_movers();
  test_movers_ticker();
  test_golfer();
  test_message();
  test_starts_day();
  test_page_pick();
  test_recorded();
  test_broadcast_change();
  test_broadcast_big_tie();
  test_look_pick();
  test_broadcast_small();
  test_spotlight_big();
  test_broadcast_reads();
  test_broadcast_words();
  test_lead_count();
  test_recorded_bigger();
  test_message_bigger();
  test_fills_screen();
  test_three_wide();
  test_strip_round_x();
  test_line12_name_x();
  test_read_extras();
  test_card_colours();
  test_course();
  test_cut_gives_way();
  test_holecam();
  test_films();
  test_eagle_no_total();
  test_leader_film_board();
  test_film_names_64();
  test_missed_cut_place();
  test_cut_line();
  printf("golf page: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
