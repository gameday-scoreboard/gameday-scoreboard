// Host tests for the Score ticker page (score_ticker.h): a card's layout and
// colors, the crawl and its loop, new scores landing mid-lap, which leagues
// it reads and what it says with no games.
// Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "espn_parse.h"
#include "espn_parse_impl.h"
#include "score_ticker.h"
#include "scroll_speed.h"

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

constexpr uint8_t NFL = (uint8_t) League::NFL, NBA = (uint8_t) League::NBA, NHL = (uint8_t) League::NHL;
// The page's colors as RGB565, worked out by hand
constexpr uint16_t GOLD = 0xFE80, GRAY = 0x9492, BLUE = 0x759F, WHITE = 0xFFFF, DIM = 0x738E, BAR = 0x3186,
                   RED = 0xF800, GREEN = 0x07E0;

// Guard pixels round the picture: a draw past an edge shows up in them.
struct Screen {
  std::vector<uint16_t> px;
  TkrCanvas c;
  Screen(int w, int h) : px((size_t) (w + 8) * (h + 8), 0xABCD) {
    this->c.px = this->px.data() + 4 * (w + 8) + 4;
    this->c.w = w;
    this->c.h = h;
    this->c.stride = w + 8;
  }
  uint16_t at(int x, int y) const { return this->c.px[y * this->c.stride + x]; }
  bool guards() const {
    for (int y = -4; y < this->c.h + 4; y++)
      for (int x = -4; x < this->c.w + 4; x++)
        if ((x < 0 || y < 0 || x >= this->c.w || y >= this->c.h) && this->at(x, y) != 0xABCD)
          return false;
    return true;
  }
  // Pixels of one color inside a box
  int count(uint16_t v, int x0, int y0, int x1, int y1) const {
    int n = 0;
    for (int y = y0; y < y1; y++)
      for (int x = x0; x < x1; x++)
        n += this->at(x, y) == v ? 1 : 0;
    return n;
  }
  int count(uint16_t v) const { return this->count(v, 0, 0, this->c.w, this->c.h); }
  std::vector<uint16_t> column(int x) const {
    std::vector<uint16_t> out;
    for (int y = 0; y < this->c.h; y++)
      out.push_back(this->at(x, y));
    return out;
  }
};

static StripGame game(uint8_t league, StripState st, const char *away, int as, const char *home, int hs,
                      const char *status, uint32_t id = 1) {
  StripGame g;
  g.league = league;
  g.state = st;
  snprintf(g.away, sizeof g.away, "%s", away);
  snprintf(g.home, sizeof g.home, "%s", home);
  snprintf(g.status, sizeof g.status, "%s", status);
  g.away_score = (int16_t) as;
  g.home_score = (int16_t) hs;
  g.away_rgb = 0xFF0000;
  g.home_rgb = 0x00FF00;
  g.away_id = id;
  g.home_id = id + 1000;
  return g;
}

static void test_look() {
  CHECK(!tkr_look(64, 64).wide && tkr_look(64, 64).scale == 1 && tkr_look(64, 64).cell() == 5);
  CHECK(tkr_look(128, 64).wide && tkr_look(128, 64).scale == 1 && tkr_look(128, 64).cell() == 6);
  CHECK(tkr_look(256, 64).wide && tkr_look(256, 64).scale == 1);
  CHECK(!tkr_look(128, 128).wide && tkr_look(128, 128).scale == 2 && tkr_look(128, 128).cell() == 10);
}

static void test_card() {
  const TkrLook wide = tkr_look(128, 64), one = tkr_look(64, 64), big = tkr_look(128, 128);
  // Three letters (24), the gap (6), two digits (16), and 12 to the next
  const StripGame live = game(NFL, StripState::LIVE, "PHI", 7, "DAL", 14, "1st 6:43");
  CHECK(tkr_card_w(live, wide) == 8 * 6 + 12);  // the status is wider on two panels
  CHECK(tkr_card_w(live, one) == 24 + 6 + 16 + 12);
  CHECK(tkr_card_w(live, big) == 2 * (24 + 6 + 16 + 12));
  // Before its start a game has no scores, and needs no room for them
  const StripGame later = game(NFL, StripState::LATER, "KC", 0, "LV", 0, "4:25 PM");
  CHECK(tkr_card_w(later, one) == 7 * 5 + 12);
  {
    Screen s(128, 64);
    tkr_box(s.c, 0, 0, 128, 64, 0);
    tkr_card(s.c, 0, live, wide);
    CHECK(s.count(GOLD, 0, 3, 48, 15) == s.count(GOLD) && s.count(GOLD) > 0);
    CHECK(s.count(RED, 0, 19, 24, 35) == s.count(RED) && s.count(RED) > 0);
    CHECK(s.count(GREEN, 0, 40, 24, 56) == s.count(GREEN) && s.count(GREEN) > 0);
    // Scores to the card's right edge: 7 in one cell, 14 in two
    CHECK(s.count(WHITE, 40, 19, 48, 35) > 0 && s.count(WHITE, 24, 19, 40, 35) == 0);
    CHECK(s.count(WHITE, 32, 40, 40, 56) > 0 && s.count(WHITE, 40, 40, 48, 56) > 0);
    CHECK(s.count(DIM) == 0);  // nobody has lost yet
    CHECK(s.count(BAR) == 52 && s.count(BAR, 54, 6, 55, 58) == 52);
  }
  {
    Screen s(64, 64);
    tkr_box(s.c, 0, 0, 64, 64, 0);
    tkr_card(s.c, 0, game(NFL, StripState::FINAL, "PHI", 7, "DAL", 14, "Final"), one);
    CHECK(s.count(GRAY, 0, 4, 25, 12) == s.count(GRAY) && s.count(GRAY) > 0);
    CHECK(s.count(DIM, 30, 16, 46, 32) == s.count(DIM) && s.count(DIM) > 0);  // the loser's
    CHECK(s.count(WHITE, 30, 38, 46, 54) == s.count(WHITE) && s.count(WHITE) > 0);
  }
  {
    // A draw dims neither
    Screen s(64, 64);
    tkr_card(s.c, 0, game(NFL, StripState::FINAL, "PHI", 1, "DAL", 1, "Final"), one);
    CHECK(s.count(DIM) == 0);
  }
  {
    Screen s(64, 64);
    tkr_box(s.c, 0, 0, 64, 64, 0);
    tkr_card(s.c, 0, later, one);
    CHECK(s.count(BLUE) > 0 && s.count(WHITE) == 0 && s.count(GOLD) == 0);
  }
  {
    // Twice the size on a square of four: each pixel is a 2x2 block
    Screen a(64, 64), b(128, 128);
    tkr_box(a.c, 0, 0, 64, 64, 0);
    tkr_box(b.c, 0, 0, 128, 128, 0);
    tkr_card(a.c, 0, live, one);
    tkr_card(b.c, 0, live, big);
    bool same = true;
    for (int y = 0; y < 128; y++)
      for (int x = 0; x < 128; x++)
        same = same && a.at(x / 2, y / 2) == b.at(x, y);
    CHECK(same);
  }
  // Off every edge, and a letter the fonts don't have
  for (int x = -80; x < 140; x++) {
    Screen s(128, 64);
    tkr_card(s.c, x, game(NFL, StripState::LIVE, "\xC3\x89S", 100, "ABCDEFG", -1, "Final/12OT long"), wide);
    if (!s.guards()) {
      CHECK(false);
      break;
    }
  }
}

static void test_digits() {
  CHECK(tkr_digits(0) == 1 && tkr_digits(9) == 1 && tkr_digits(10) == 2 && tkr_digits(99) == 2);
  CHECK(tkr_digits(100) == 3 && tkr_digits(32767) == 5 && tkr_digits(-7) == 2 && tkr_digits(-10) == 3);
}

// 42.3 ms a pixel at the default speed on two panels: nothing lost between
// frames, whatever their length.
static void test_pace() {
  const uint32_t ms = scroll_ms_per_char(10);
  CHECK(ms == 254);
  for (uint32_t dt : {1u, 7u, 16u, 33u, 200u}) {
    uint32_t acc = 0;
    int px = 0;
    for (uint32_t t = 0; t < 254u * 200u; t += dt)
      px += tkr_step(acc, dt, 6, ms);
    CHECK(px >= 1200 && px <= 1205);  // 200 characters of 6 pixels
  }
  uint32_t acc = 0;
  CHECK(tkr_step(acc, 5000, 6, ms) == 4);  // a busy loop: 200 ms of it, no jump
}

static StripList list(int n, uint32_t first = 1) {
  StripList v;
  for (int i = 0; i < n; i++) {
    char name[8];
    snprintf(name, sizeof name, "T%u", (unsigned) i % 100);
    v.push_back(game(NFL, StripState::LIVE, name, i, "HOM", 2 * i, "1st 6:43", first + (uint32_t) i));
  }
  return v;
}

// Every pixel that comes in on the right goes out on the left unchanged, laps
// and all: no seam.
static void crawl_whole(int w, int h, int games, int step) {
  const TkrLook k = tkr_look(w, h);
  const StripList src = list(games);
  TkrCrawl c;
  c.cur = src;
  int takes = 0;
  auto take = [&](StripList &out) {
    out = src;
    takes++;
  };
  tkr_advance(c, 0, k, w, take);
  Screen was(w, h), now(w, h);
  tkr_draw(was.c, c, k);
  const int lap = tkr_lap_w(src, k, w);
  bool slides = true, bounds = true;
  int moved = 0;
  while (moved < 3 * lap + 7) {
    tkr_advance(c, step, k, w, take);
    moved += step;
    tkr_draw(now.c, c, k);
    for (int x = 0; x + step < w; x++)
      slides = slides && now.column(x) == was.column(x + step);
    bounds = bounds && c.x >= 0 && c.x < lap && now.guards();
    std::swap(was.px, now.px);
    was.c.px = was.px.data() + 4 * was.c.stride + 4;
    now.c.px = now.px.data() + 4 * now.c.stride + 4;
  }
  CHECK(slides);
  CHECK(bounds);
  CHECK(c.x == moved % lap);
  CHECK(takes >= 3 && takes <= 4);
}

static void test_crawl() {
  crawl_whole(128, 64, 6, 1);
  crawl_whole(128, 64, 6, 4);
  crawl_whole(64, 64, 6, 3);
  crawl_whole(64, 64, 1, 1);  // one game: a lap is the screen's width
  crawl_whole(128, 64, 1, 2);
  crawl_whole(256, 64, 2, 1);
  crawl_whole(128, 128, 3, 2);
  // The next lap has the games as they are then
  const TkrLook k = tkr_look(64, 64);
  TkrCrawl c;
  c.cur = list(2);
  StripList src = list(3, 50);
  auto take = [&](StripList &out) { out = src; };
  const int lap = tkr_lap_w(c.cur, k, 64);
  tkr_advance(c, lap - 64, k, 64, take);
  CHECK(!c.has_next);
  tkr_advance(c, 1, k, 64, take);
  CHECK(c.has_next && c.cur.size() == 2 && c.next.size() == 3);
  tkr_advance(c, 63, k, 64, take);
  CHECK(!c.has_next && c.x == 0 && c.cur.size() == 3 && c.cur[0].away_id == 50);
}

static void test_update() {
  const TkrLook k = tkr_look(64, 64);
  TkrCrawl c;
  c.cur = list(5);  // one digit each: 24 + 6 + 8 (the status is 40), 52 with the gap
  for (auto &g : c.cur)
    g.home_score = 9;
  const int cw = tkr_card_w(c.cur[0], k);
  CHECK(cw == 52);
  c.x = 2 * cw + 10;  // two cards gone, the third going
  StripList src = c.cur;
  Screen before(64, 64), after(64, 64);
  tkr_draw(before.c, c, k);
  // The first two reach 100: 24 + 6 + 24 + 12 = 66 wide now. Off the screen,
  // so nothing on it moves.
  src[0].home_score = src[1].home_score = 100;
  tkr_update(c, src, NFL, k);
  CHECK(c.cur[0].home_score == 100 && c.x == 2 * 66 + 10);
  tkr_draw(after.c, c, k);
  CHECK(before.px == after.px);
  // One on the screen takes its score where it is
  src[2].away_score = 8;
  tkr_update(c, src, NFL, k);
  CHECK(c.cur[2].away_score == 8 && c.x == 2 * 66 + 10);
  // Another league's read leaves these alone, as does a game gone from the day
  src[3].away_score = 7;
  tkr_update(c, src, NBA, k);
  CHECK(c.cur[3].away_score == 3);
  src.erase(src.begin() + 4);
  tkr_update(c, src, NFL, k);
  CHECK(c.cur.size() == 5 && c.cur[4].away_score == 4 && c.cur[3].away_score == 7);
  // The lap coming in gets them too, and a doubleheader's games keep apart
  StripGame g1 = game(NFL, StripState::FINAL, "A", 3, "B", 1, "Final"), g2 = g1;
  g1.kickoff = 100;
  g2.kickoff = 200;
  g2.state = StripState::LATER;
  c.next = {g1, g2};
  c.has_next = true;
  g2.state = StripState::LIVE;
  g2.away_score = 5;
  tkr_update(c, {g1, g2}, NFL, k);
  CHECK(c.next[0].away_score == 3 && c.next[1].away_score == 5 && c.next[1].state == StripState::LIVE);
}

static void test_leagues() {
  const uint16_t nfl = 1u << NFL, nba = 1u << NBA, nhl = 1u << NHL, pga = 1u << (int) League::PGA;
  uint8_t lg[kStripKept];
  CHECK(tkr_leagues(nhl, 0) == nhl);          // Favorite teams
  CHECK(tkr_leagues(nhl | pga, 0) == nhl);    // a golf tour has no games
  CHECK(tkr_leagues(nhl, nfl | nba) == (nfl | nba | nhl));
  CHECK(tkr_league_list(nfl | nba | nhl, nhl, lg) == 3);
  CHECK(lg[0] == NHL && lg[1] == NFL && lg[2] == NBA);  // the favorites' first
  // Nothing followed, or only golf: every league with games, the three tours out
  CHECK(tkr_leagues(0, 0) == 0xE3FF);
  CHECK(tkr_leagues(pga, 0) == 0xE3FF);
  CHECK(tkr_league_list(0xE3FF, 0, lg) == 13);
}

static void test_says() {
  const uint8_t lg[] = {NFL, NBA};
  const uint32_t min = 60 * 1000, t0 = 100 * min;
  StripReads reads;
  StripList games;
  auto fresh = [&](uint32_t now) { return tkr_fresh(reads, games, lg, 2, now); };
  auto says = [&](uint32_t now, bool held = false) { return tkr_says(reads, games, lg, 2, fresh(now), held); };
  CHECK(says(t0) == TkrSays::LOADING);
  CHECK(says(t0, true) == TkrSays::FAILED);  // nothing is on its way: no internet, or a wait
  reads[0] = {NFL, t0, 0};
  CHECK(says(t0) == TkrSays::LOADING);  // one day in with no games, one to come
  reads[1] = {NBA, 0, t0};
  CHECK(says(t0) == TkrSays::FAILED);  // ESPN didn't answer for it
  reads[1] = {NBA, t0, 0};
  CHECK(says(t0) == TkrSays::NONE);
  CHECK(says(t0 + 19 * min) == TkrSays::NONE);
  CHECK(says(t0 + 19 * min, true) == TkrSays::NONE);  // both days are in
  CHECK(says(t0 + 20 * min) == TkrSays::FAILED);  // yesterday's answer isn't today's
  // Picked again an hour later: nothing has failed, its reads are to come
  {
    const StripReads kept = reads;
    tkr_start_over(reads, games, lg, 2, t0 + 19 * min);
    CHECK(reads[0].read_ms == t0 && says(t0 + 19 * min) == TkrSays::NONE);  // still current
    tkr_start_over(reads, games, lg, 2, t0 + 60 * min);
    CHECK(says(t0 + 60 * min) == TkrSays::LOADING);
    reads[0] = {NFL, t0, t0 + 60 * min - 5000};  // failed 5 s ago
    reads[1] = {NBA, t0, t0 + 30 * min};
    tkr_start_over(reads, games, lg, 2, t0 + 60 * min);
    CHECK(reads[0].fail_ms == t0 + 60 * min - 5000 && reads[1].fail_ms == 0);
    CHECK(says(t0 + 60 * min) == TkrSays::FAILED);
    reads = kept;
    reads[2] = {NHL, t0, 0};
    tkr_start_over(reads, games, lg, 2, t0 + 60 * min);
    CHECK(reads[2].read_ms == t0);  // not the page's league: the board's ticker times it
    reads = kept;
    // Alternate's flip stopped the NFL's first read 5 s ago: nothing failed,
    // and it doesn't sit out the wait. The NBA's did fail.
    const uint32_t at = t0 + 60 * min;
    reads[0] = {NFL, 0, at - 5000};
    reads[1] = {NBA, at - 1000, 0};
    CHECK(strip_due(reads, lg, 2, games, at, 0) == -1);
    tkr_start_over(reads, games, lg, 2, at, 1u << NFL);
    CHECK(says(at) == TkrSays::LOADING && strip_due(reads, lg, 2, games, at, 0) == NFL);
    reads[0] = {NFL, 0, at - 5000};
    reads[1] = {NBA, 0, at - 5000};
    tkr_start_over(reads, games, lg, 2, at, 1u << NFL);
    CHECK(reads[0].fail_ms == 0 && reads[1].fail_ms == at - 5000 && says(at) == TkrSays::FAILED);
    reads = kept;
  }
  games.push_back(game(NFL, StripState::LIVE, "PHI", 7, "DAL", 14, "1st 6:43"));
  games.push_back(game(NBA, StripState::FINAL, "LAL", 99, "BOS", 101, "Final"));
  games.push_back(game(NHL, StripState::FINAL, "DAL", 1, "STL", 2, "Final"));
  StripList lap;
  tkr_take(lap, games, fresh(t0));
  CHECK(lap.size() == 2 && lap[0].league == NFL && lap[1].league == NBA);  // the NHL isn't followed
  // No read for six minutes: the live clock comes off, the finals stay
  CHECK(fresh(t0 + 6 * min - 1) == ((1u << NFL) | (1u << NBA)));
  tkr_take(lap, games, fresh(t0 + 6 * min));
  CHECK(lap.size() == 1 && lap[0].league == NBA);
  CHECK(says(t0 + 6 * min) == TkrSays::CARDS);
  tkr_take(lap, games, fresh(t0 + 20 * min));
  CHECK(lap.empty() && says(t0 + 20 * min) == TkrSays::FAILED);
}

// Each message is whole on each screen: the same ink as with room to spare.
static void test_messages() {
  const int sizes[][2] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}};
  for (const auto &z : sizes)
    for (TkrSays m : {TkrSays::LOADING, TkrSays::NONE, TkrSays::FAILED}) {
      Screen s(z[0], z[1]);
      tkr_message(s.c, m, tkr_look(z[0], z[1]));
      Screen roomy(z[0] + 64, z[1] + 64);
      tkr_message(roomy.c, m, tkr_look(z[0], z[1]));
      CHECK(s.guards() && s.count(GRAY) > 100 && s.count(GRAY) == roomy.count(GRAY));
    }
}

// A recorded NFL Sunday through the parser, the shared list and one lap.
static void test_recorded_day() {
  std::ifstream f("fixtures/day_nfl_20260104.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  const std::string doc = ss.str();
  StripList day, games;
  CHECK(parse_strip_day(doc, NFL, day));
  for (auto &g : day)
    g.fav = g.home_id == 23;  // Pittsburgh, the night game
  strip_add_day(games, day);
  StripList lap;
  tkr_take(lap, games, 1u << NFL);
  CHECK(lap.size() == 14);
  CHECK(strcmp(lap[0].away, "BAL") == 0 && lap[0].away_score == 24 && lap[0].home_score == 26);
  const TkrLook k = tkr_look(128, 64);
  // "BAL 24": 24 + 6 + 16, and 12 to the next
  CHECK(tkr_card_w(lap[0], k) == 58);
}

int main() {
  test_look();
  test_card();
  test_digits();
  test_pace();
  test_crawl();
  test_update();
  test_leagues();
  test_says();
  test_messages();
  test_recorded_day();
  printf("score ticker: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
