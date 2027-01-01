// Host tests for What did I miss (catchup.h, catchup_read.cpp,
// catchup_draw.h): ESPN's scores as the replay says them, which ones the
// owner missed, when a replay is due and when it isn't, and its frames on
// every panel size. The scores are the 2026 college title game's, Miami at
// Indiana, 27-21, as ESPN listed them.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "catchup_draw.h"
#include "espn_parse.h"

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

static std::string slurp(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

struct StringSource : ByteSource {
  std::string s;
  size_t at{0};
  explicit StringSource(std::string str) : s(std::move(str)) {}
  size_t next_block(char *dst, size_t n) override {
    const size_t k = std::min(n, this->s.size() - this->at);
    memcpy(dst, this->s.data() + this->at, k);
    this->at += k;
    return k;
  }
};

static bool parse(const std::string &json, const char *event, bool home, CatchUp &out) {
  StringSource src(json);
  return parse_catchup_from(src, event, home, out);
}

static std::string title_game() { return slurp("fixtures/summary_ncaa_title.json"); }

// Indiana's side of it, as the panel had it at 24-21 with 5:10 left
static CatchUp indiana(int saw_us = 0, int saw_them = 0) {
  CatchUp c;
  CHECK(parse(title_game(), "401769076", true, c));
  c.event = 401769076;
  c.saw = {(int16_t) saw_us, (int16_t) saw_them};
  c.us = 24;
  c.them = 21;
  c.period = 4;
  c.left = 310;
  snprintf(c.side[0].abbr, sizeof(c.side[0].abbr), "IU");
  snprintf(c.side[1].abbr, sizeof(c.side[1].abbr), "MIA");
  c.side[0].rgb = 0x970310, c.side[0].alt = 0xFFFFFF;
  c.side[1].rgb = 0xF47423, c.side[1].alt = 0x035131;
  return c;
}

static std::string said(const char *text, int points) {
  char out[kMissedText];
  catch_text(out, text, points);
  return out;
}

static void test_words() {
  // ESPN's own wordings, from the title game and the 2025 season's playoffs
  CHECK(said("Nico Radicic 34 Yd Field Goal", 3) == "Radicic 34 yd FG");
  CHECK(said("Riley Nowakowski 1 Yd Run (Nico Radicic Kick)", 7) == "Nowakowski 1 yd run");
  CHECK(said("Mark Fletcher Jr. 57 Yd Run (Carter Davis Kick)", 7) == "Fletcher Jr. 57 yd run");
  CHECK(said("Malachi Toney 22 Yd pass from Carson Beck (Carter Davis Kick)", 7) == "Toney 22 yd pass");
  CHECK(said("Saquon Barkley 2 Yd Run (PAT blocked)", 6) == "Barkley 2 yd run");
  CHECK(said("Isaiah Jones 0 Yd Return of Blocked Punt (Nico Radicic Kick)", 7) == "Jones blocked punt");
  // Other ways to score, in the same shape
  CHECK(said("Kyle Brandt 45 Yd Interception Return (Joe Doe Kick)", 7) == "Brandt pick six");
  CHECK(said("Kyle Brandt 12 Yd Fumble Return (Joe Doe Kick)", 7) == "Brandt fumble return");
  CHECK(said("Kyle Brandt 88 Yd Kickoff Return (Joe Doe Kick)", 7) == "Brandt kick return");
  CHECK(said("Kyle Brandt 88 Yd Punt Return (Joe Doe Kick)", 7) == "Brandt punt return");
  CHECK(said("Kyle Brandt 3 Yd Something New", 6) == "Brandt TD");
  // One name
  CHECK(said("Neymar 3 Yd Run", 6) == "Neymar 3 yd run");
  // Nothing to read: the kind the points say
  CHECK(said("Team Safety", 2) == "Safety");
  CHECK(said("", 7) == "Touchdown");
  CHECK(said("", 3) == "Field goal");
  CHECK(said("", 2) == "2 points");
  CHECK(said("", 1) == "Extra point");
  CHECK(said(" 3 Yd Run", 6) == "Touchdown");
  CHECK(said("3 Yd Run", 6) == "Touchdown");
  // The yards are in the first play, not in the brackets
  CHECK(said("Defensive Touchdown (3 Yd Run)", 6) == "Touchdown");
  // A long name gives way to what happened, and never runs over
  // 27 letters is the most: 16 of the name, a space and "57 yd pass"
  CHECK(said("A Wolfeschlegelsteinhausenbergerdorff 57 Yd pass from B", 7) == "Wolfeschlegelste 57 yd pass");
  CHECK(said(std::string(500, 'x').c_str(), 7) == "Touchdown");

  char c[12];
  auto clock = [&](int period, int left) {
    catch_clock(c, period, left);
    return std::string(c);
  };
  CHECK(clock(1, 162) == "Q1 2:42");
  CHECK(clock(4, 900) == "Q4 15:00");
  CHECK(clock(5, 370) == "OT 6:10");
  CHECK(clock(5, 0) == "OT");
  CHECK(clock(6, 0) == "2OT");
  CHECK(clock(20, 0) == "9OT");
  CHECK(clock(0, 0) == "Q1 0:00");

  // Only the name gets shorter
  auto cut = [](const char *text, int room) {
    char s[kMissedText];
    snprintf(s, sizeof(s), "%s", text);
    catch_cut(s, catch_name_end(s), GamesFont::F8, room);
    return std::string(s);
  };
  CHECK(cut("Valdes-Scantling 57 yd pass", 500) == "Valdes-Scantling 57 yd pass");
  CHECK(cut("Valdes-Scantling 57 yd pass", 0) == "V 57 yd pass");
  CHECK(cut("St. Brown pick six", 0) == "S pick six");
  CHECK(cut("St. Brown TD", 0) == "S TD");
  CHECK(cut("Touchdown", 0) == "T");
}

static void test_read() {
  CatchUp c = indiana();
  CHECK(c.n == 8);
  CHECK(c.score[0].ours && c.score[0].us == 3 && c.score[0].them == 0 && c.score[0].points == 3);
  CHECK(c.score[0].period == 1 && c.score[0].left == 2 * 60 + 42);
  CHECK(std::string(c.score[1].text) == "Nowakowski 1 yd run" && c.score[1].points == 7);
  CHECK(!c.score[2].ours && c.score[2].us == 10 && c.score[2].them == 7);
  CHECK(c.score[7].us == 27 && c.score[7].them == 21 && c.score[7].left == 102);

  // From Miami's side the same scores swap
  CatchUp m;
  CHECK(parse(title_game(), "401769076", false, m) && m.n == 8);
  CHECK(!m.score[0].ours && m.score[0].us == 0 && m.score[0].them == 3);
  CHECK(m.score[2].ours && m.score[2].us == 7);

  // Another game, no game, and a reply cut anywhere
  const std::string json = title_game();
  CHECK(!parse(json, "401769077", true, c));
  CHECK(!parse("", "401769076", true, c));
  CHECK(!parse("{}", "401769076", true, c));
  CHECK(!parse("<html>", "401769076", true, c));
  for (size_t cut = 1; cut + 3 < json.size(); cut += 37)
    CHECK(!parse(json.substr(0, cut), "401769076", true, c));
  // No scores yet, or a game ESPN lists none for
  CHECK(parse(R"({"header":{"id":"5"}})", "5", true, c) && c.n == 0);
  CHECK(parse(R"({"header":{"id":"5"},"scoringPlays":[]})", "5", true, c) && c.n == 0);
  CHECK(parse(R"({"header":{"id":"5"},"scoringPlays":{"a":1}})", "5", true, c) && c.n == 0);

  // Fields missing or of another type, a score that goes down, both at once
  CHECK(parse(R"({"header":{"id":"5"},"scoringPlays":[
      {"awayScore":7,"homeScore":0},
      {"awayScore":7,"homeScore":0,"text":"again"},
      {"awayScore":0,"homeScore":3,"text":"down"},
      {"awayScore":14,"homeScore":7,"text":"both"},
      {"awayScore":"x","homeScore":[1]},
      {},
      {"awayScore":9999,"homeScore":0},
      {"awayScore":7,"homeScore":2,"text":"Team Safety","period":{"number":99},"clock":{"displayValue":"99:99"}}
    ]})",
              "5", true, c));
  // The 0 to 3 takes the 7 to 0 back and the 7 to 2 takes the rest, both sides up from nothing
  CHECK(c.n == 0);
  CHECK(parse(R"({"header":{"id":"5"},"scoringPlays":[
      {"awayScore":7,"homeScore":0},
      {"awayScore":"x","homeScore":[1]},
      {"awayScore":7,"homeScore":2,"text":"Team Safety","period":{"number":99},"clock":{"displayValue":"99:99"}}
    ]})",
              "5", true, c));
  CHECK(c.n == 2);
  CHECK(!c.score[0].ours && c.score[0].them == 7 && c.score[0].period == 1 && c.score[0].left == 0);
  CHECK(std::string(c.score[0].text) == "Touchdown");
  CHECK(c.score[1].ours && c.score[1].us == 2 && c.score[1].period == 13 && c.score[1].left == 0);
  // One entry missing, so both sides are up: the ones after it still play
  CHECK(parse(R"({"header":{"id":"5"},"scoringPlays":[{"awayScore":7,"homeScore":0},{"awayScore":13,"homeScore":2},
      {"awayScore":13,"homeScore":9},{"awayScore":20,"homeScore":9}]})",
              "5", true, c));
  CHECK(c.n == 3 && c.score[1].us == 9 && c.score[1].points == 7 && c.score[2].them == 20);
  // A touchdown taken back but still listed: it goes, the rest stays
  CHECK(parse(R"({"header":{"id":"5"},"scoringPlays":[{"awayScore":7,"homeScore":0},{"awayScore":14,"homeScore":0},
      {"awayScore":7,"homeScore":7},{"awayScore":10,"homeScore":7}]})",
              "5", true, c));
  CHECK(c.n == 3 && c.score[1].us == 7 && c.score[1].them == 7 && c.score[2].them == 10);

  // More scores than are kept: the last ones, from the score before them
  std::string many = R"({"header":{"id":"5"},"scoringPlays":[)";
  for (int i = 1; i <= 30; i++)
    many += (i > 1 ? "," : "") + std::string(R"({"awayScore":0,"homeScore":)") + std::to_string(i * 3) +
            R"(,"text":"Al Bo 30 Yd Field Goal","period":{"number":2},"clock":{"displayValue":"1:00"}})";
  many += "]}";
  CatchUp k;
  CHECK(parse(many, "5", true, k));
  CHECK(k.n == kMissedMax && k.score[0].us == 21 && k.score[kMissedMax - 1].us == 90);
  CHECK(k.from_us == 18 && k.from_them == 0);
  k.us = 90;
  CHECK(catch_trim(k) && k.from_us == 18);
}

static void test_missed() {
  // Turned on at 24-21: all seven, and not the field goal ESPN has already
  CatchUp c = indiana();
  CHECK(catch_trim(c));
  CHECK(c.n == 7 && c.from_us == 0 && c.score[6].them == 21);
  // Last seen at 10-7: from there
  c = indiana(10, 7);
  CHECK(catch_trim(c));
  CHECK(c.n == 4 && c.from_us == 10 && c.from_them == 7 && c.score[0].us == 17);
  // Nothing new
  c = indiana(24, 21);
  CHECK(!catch_trim(c) && c.n == 0);
  // Left at 6 to 0, back at 7 to 0: ESPN lists one touchdown for 7, and it was seen
  CatchUp t;
  CHECK(parse(R"({"header":{"id":"5"},"scoringPlays":[{"awayScore":0,"homeScore":7},{"awayScore":0,"homeScore":10}]})",
              "5", true, t));
  t.saw = {6, 0};
  t.us = 7;
  CHECK(!catch_trim(t));
  CHECK(parse(R"({"header":{"id":"5"},"scoringPlays":[{"awayScore":0,"homeScore":7},{"awayScore":0,"homeScore":10}]})",
              "5", true, t));
  t.saw = {6, 0};
  t.us = 10;
  CHECK(catch_trim(t) && t.n == 1 && t.score[0].us == 10 && t.from_us == 7);

  // Seen at 14 to 0, then the second touchdown was taken back and they scored:
  // the sum is the same, and theirs is news
  CHECK(parse(R"({"header":{"id":"5"},"scoringPlays":[{"awayScore":0,"homeScore":7},{"awayScore":7,"homeScore":7},
      {"awayScore":10,"homeScore":7}]})",
              "5", true, t));
  t.saw = {14, 0};
  t.us = 7;
  t.them = 10;
  CHECK(catch_trim(t) && t.n == 2 && t.score[0].them == 7 && t.from_us == 7 && t.from_them == 0);
  // Asked again, after the owner's text: the same scores
  CHECK(catch_trim(t) && t.n == 2 && t.from_us == 7);

  // The board is ahead of the summary: what the summary has
  c = indiana();
  c.us = 27;
  c.them = 28;
  CHECK(catch_trim(c) && c.n == 8);
}

// The board's reads as the panel makes them
struct Panel {
  CatchWhen when;
  uint32_t now{1000};
  CatchSaw from;
  bool home{false};  // ours is the home side
  bool see(uint32_t event, int us, int them, bool live = true) {
    CatchLook l;
    l.event = event;
    l.football_live = live;
    l.home = this->home;
    l.us = (int16_t) us;
    l.them = (int16_t) them;
    this->from = {-1, -1};
    return this->when.read(l, this->now, this->from);
  }
  void on() { this->when.board(true, this->now); }
  void off(uint32_t ms) {
    this->when.board(false, this->now);
    this->now += ms;
  }
  void wait(uint32_t ms) { this->now += ms; }
};

static void test_when() {
  const uint32_t kMin = 60000;
  {
    // Turned on mid-game: once, then never for the scores that follow
    Panel p;
    p.on();
    CHECK(p.see(1, 24, 21) && p.from.us == 0 && p.from.them == 0);
    p.wait(10000);
    CHECK(!p.see(1, 24, 21));
    p.wait(10000);
    CHECK(!p.see(1, 31, 21));
  }
  {
    // Turned on at 0-0: the first score is one the owner sees
    Panel p;
    p.on();
    CHECK(!p.see(1, 0, 0));
    p.wait(20000);
    CHECK(!p.see(1, 7, 0));
  }
  {
    // Before the kickoff, a final, basketball: none
    Panel p;
    p.on();
    CHECK(!p.see(1, 0, 0, false));
    CHECK(!p.see(2, 30, 20, false));
    CHECK(!p.see(0, 30, 20));
  }
  {
    // Four minutes on the Clock is no reason, six is, and only for the rest
    Panel p;
    p.on();
    CHECK(p.see(1, 7, 0));
    p.off(4 * kMin);
    p.on();
    CHECK(!p.see(1, 14, 0));
    p.off(6 * kMin);
    p.on();
    CHECK(p.see(1, 14, 10) && p.from.us == 14 && p.from.them == 0);
    // Away again with nothing new
    p.off(6 * kMin);
    p.on();
    CHECK(!p.see(1, 14, 10));
    p.wait(15000);
    CHECK(!p.see(1, 21, 10));  // live, seen
  }
  {
    // A score taken back while away isn't one missed
    Panel p;
    p.on();
    CHECK(p.see(1, 14, 10));
    p.off(10 * kMin);
    p.on();
    CHECK(!p.see(1, 14, 3));
  }
  {
    // Several favorites: the first game on the board isn't live, the next is
    Panel p;
    p.on();
    CHECK(!p.see(1, 20, 3, false));
    p.wait(30000);
    CHECK(p.see(2, 10, 3));
    // One replay each time the panel comes up, not one a game
    p.wait(30000);
    CHECK(!p.see(3, 28, 27));
  }
  {
    // The board's own moves an hour later play nothing
    Panel p;
    p.on();
    CHECK(!p.see(1, 20, 3, false));
    p.wait(60 * kMin);
    CHECK(!p.see(2, 10, 3));
  }
  {
    // An afternoon of finals taking turns, none of them read here, and then a live game
    Panel p;
    p.on();
    p.wait(7 * 60 * kMin);
    CHECK(!p.see(1, 7, 0));
  }
  {
    // Another team picked on a panel that has been up a while: its game is
    // joined where it stands, and nothing plays (the owner's call)
    Panel p;
    p.on();
    CHECK(p.see(1, 7, 0));
    p.wait(kCatchArmMs + 1000);
    CHECK(!p.see(2, 21, 17));
    CHECK(!p.see(2, 28, 17));
  }
  {
    // Watched with another game beside it, then the Clock: nothing new, then one
    Panel p;
    p.on();
    p.when.see(catch_tile(1, 14, 7));
    p.off(15 * kMin);
    p.on();
    CHECK(!p.see(1, 14, 7));
    p.off(15 * kMin);
    p.on();
    CHECK(p.see(1, 21, 7) && p.from.us == 14 && p.from.them == 7);
  }
  for (const bool home : {false, true}) {
    // The same as the panel makes them, for a favorite away and at home: two
    // games at once list away first, the one-game board lists the favorite
    GameSnapshot g;
    g.valid = true;
    g.event_id = "401";
    g.state = GameState::IN;
    g.short_detail = "2:07 - 2nd";
    g.team_home = home;
    g.team_score = 10;
    g.opp_score = 0;
    const struct tm day {};
    const Spot t = spot_from(g, day, day);
    CHECK(t.side[home ? 1 : 0].score == 10 && t.side[home ? 0 : 1].score == 0);
    Panel p;
    p.home = home;
    p.on();
    p.when.see(catch_tile(t.event, t.side[0].score, t.side[1].score));
    p.off(6 * kMin);
    p.on();
    CHECK(!p.see(401, 10, 0));  // nothing missed
    p.off(6 * kMin);
    p.on();
    CHECK(p.see(401, 10, 7) && p.from.us == 10 && p.from.them == 0);
    // Two favorites in one game: the board turns to the other one's side
    p.home = !home;
    p.off(6 * kMin);
    p.on();
    CHECK(!p.see(401, 7, 10));
    p.off(6 * kMin);
    p.on();
    CHECK(p.see(401, 14, 10) && p.from.us == 7 && p.from.them == 10);
  }
  {
    // A read that lands with another page up isn't seen
    Panel p;
    p.on();
    CHECK(p.see(1, 7, 0));
    p.off(3 * kMin);
    CHECK(!p.see(1, 21, 0));
    p.wait(3 * kMin);
    p.on();
    CHECK(p.see(1, 21, 0) && p.from.us == 7 && p.from.them == 0);
  }
  {
    // Off before the first read, on again a minute later: still owed
    Panel p;
    p.on();
    p.off(kMin);
    p.on();
    CHECK(p.see(1, 7, 0));
  }
  {
    // The clock's 32 bits run out while the owner is away
    Panel p;
    p.now = 0xFFFFFFFFu - 2 * kMin;
    p.on();
    CHECK(p.see(1, 7, 0));
    p.off(6 * kMin);
    p.on();
    CHECK(p.see(1, 14, 0) && p.from.us == 7 && p.from.them == 0);
  }
  {
    // A touchdown taken back and one by the other side while the owner was
    // away: the same sum, and still a score missed. Only taken back: none
    Panel p;
    p.on();
    CHECK(p.see(1, 14, 0));
    p.off(6 * kMin);
    p.on();
    CHECK(p.see(1, 7, 7) && p.from.us == 14 && p.from.them == 0);
    p.off(6 * kMin);
    p.on();
    CHECK(!p.see(1, 0, 7));
  }
  {
    // Sixteen favorites, the most there are, one after another: coming back to
    // the first shows a score the owner saw, and only what's new since plays
    Panel p;
    p.on();
    CHECK(p.see(1, 7, 0));
    for (uint32_t e = 2; e <= 16; e++)
      CHECK(!p.see(e, 3, 0));
    p.off(6 * kMin);
    p.on();
    CHECK(!p.see(1, 7, 0));
    p.off(6 * kMin);
    p.on();
    CHECK(p.see(1, 14, 0) && p.from.us == 7 && p.from.them == 0);
  }
  {
    // More games than it keeps: a forgotten one counts from the start again
    Panel p;
    p.on();
    CHECK(p.see(1, 7, 0));
    for (uint32_t e = 2; e < 2 + (uint32_t) kCatchGames; e++)
      CHECK(!p.see(e, 3, 0));
    p.off(6 * kMin);
    p.on();
    CHECK(p.see(1, 14, 0) && p.from.us == 0 && p.from.them == 0);
  }
}

static void test_pace() {
  // Worked out by hand: 1000 + 7 * (350 + 1400) + 1300
  CHECK(catch_ms(7) == 14550);
  // Ten: two tick past at 220 each, eight stop
  CHECK(catch_ms(10) == 1000 + 440 + 8 * 1750 + 1300);
  for (int n = 1; n <= kMissedMax; n++) {
    CHECK(catch_at(n, 0).opening && !catch_at(n, kCatchOpenMs).opening);
    CHECK(!catch_at(n, catch_ms(n) - 1).over && catch_at(n, catch_ms(n)).over);
    int done = 0;
    for (uint32_t ms = 0; ms <= catch_ms(n) + 100; ms += 10) {
      const CatchAt a = catch_at(n, ms);
      CHECK(a.done >= done && a.done <= n && a.move >= 0 && a.move <= 256);
      CHECK(!a.ending || a.done == n);
      done = a.done;
    }
    CHECK(done == n);
    CHECK(catch_ms(n) <= 1000 + 16 * 220 + 8 * 1750 + 1300);  // never over 20 seconds
  }
  CHECK(catch_secs(1, 900) == 0 && catch_secs(4, 0) == 3600 && catch_secs(5, 0) == 4500);
  CHECK(catch_secs(0, 0) == 0 && catch_secs(2, 5000) == 900 && catch_secs(2, -5) == 1800);
}

// ---- Frames ----------------------------------------------------------------

constexpr uint16_t kPaint = 0xABCD;  // no color here comes out as this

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
  int lit(int x0, int y0, int bw, int bh) const {
    int n = 0;
    for (int y = y0; y < y0 + bh; y++)
      for (int x = x0; x < x0 + bw; x++)
        n += this->at(x, y) != 0 ? 1 : 0;
    return n;
  }
};

struct Size {
  int w, h;
};
static const Size kSizes[] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};

// The first moment a score is up, and still
static uint32_t stop_ms(int n, int score) {
  uint32_t ms = kCatchOpenMs;
  for (int i = 0; i <= score; i++)
    ms += i < n - kCatchNamed ? kCatchQuickMs : kCatchMoveMs + (i == score ? 500 : kCatchHoldMs);
  return ms;
}

static void test_frames() {
  const SpotPic none[2] = {};
  for (const Size &z : kSizes) {
    CatchUp c = indiana();
    CHECK(catch_trim(c));
    for (uint32_t ms = 0; ms <= catch_ms(c.n) + 200; ms += 50) {
      Screen s(z.w, z.h);
      GamesCanvas cv = s.canvas();
      catch_draw(cv, c, ms, none);
      CHECK(s.margin_clean() && s.all_painted());
    }
    const CatchPlace p = catch_place(z.w, z.h);
    // At the last score every mark is on the line's own side: Indiana's four
    // above, Miami's three below, each where its clock says
    Screen s(z.w, z.h);
    GamesCanvas cv = s.canvas();
    catch_draw(cv, c, stop_ms(c.n, c.n - 1), none);
    for (int i = 0; i < c.n; i++) {
      const MissedScore &m = c.score[i];
      const int x = p.line_x + (z.w - 2 * p.line_x - 1) * ((m.period - 1) * 900 + 900 - m.left) / 3600;
      CHECK(s.at(x, p.line_y + (m.ours ? -2 : 2)) != 0);
      CHECK(s.at(x, p.line_y + (m.ours ? 2 : -2)) == 0);
    }
    // Every clock to the end of the first overtime stands clear of the logos:
    // above them, or two dark columns or more from each
    const int inner = (z.w >= 128 ? 2 : 0) + p.logo;
    const int tall = p.clock == GamesFont::F16 ? 16 : p.clock == GamesFont::F12 ? 12 : 8;
    for (int q = 1; q <= 5 && p.clock_y + tall > p.logo_y; q++)
      for (int left = 0; left <= 900; left++) {
        char clock[12];
        catch_clock(clock, q, left);
        const int tw = games_text_w(clock, p.clock), x = z.w / 2 - tw / 2;
        CHECK(x - inner >= 2 && z.w - inner - (x + tw) >= 2);
      }
    // With no logos yet their abbreviations are there: the words between are
    // clear of both, and the clock still has its time
    for (const char *abbr : {"IU", "MIA", "ARMY", "WWWW"}) {
      Spot spot;
      for (SpotSide &side : spot.side)
        snprintf(side.abbr, sizeof(side.abbr), "%s", abbr);
      Screen names(z.w, z.h);
      GamesCanvas nc = names.canvas();
      nc.fill(0, 0, z.w, z.h, 0);
      games_logo(nc, z.w >= 128 ? 2 : 0, p.logo_y, spot.side[0], p.logo);
      games_logo(nc, z.w - p.logo - (z.w >= 128 ? 2 : 0), p.logo_y, spot.side[1], p.logo);
      for (const char *top : {"MISSED", "Q2 10:51", "Q4 0:00", "OT 6:10", "2OT"}) {
        Screen words(z.w, z.h);
        GamesCanvas wc = words.canvas();
        wc.fill(0, 0, z.w, z.h, 0);
        catch_top(wc, p, spot, top, kGamesWhite, p.clock);
        int both = 0;
        for (int y = 0; y < z.h; y++)
          for (int x = 1; x < z.w; x++)
            both += words.at(x, y) != 0 && (names.at(x, y) != 0 || names.at(x - 1, y) != 0) ? 1 : 0;
        CHECK(both == 0);
        CHECK(words.lit(0, 0, z.w, z.h) > 0 || strcmp(top, "MISSED") == 0 || strcmp(abbr, "WWWW") == 0);
      }
    }
    // The longest names give way to the panel's edges, and the play stays whole
    for (const char *text : {"Valdes-Scantling 57 yd pass", "Wolfeschlegelste 57 yd pass", "Valdes-Scantling TD",
                             "Valdes-Scantling pick six", "WWWWWWWWWWWWWWWWWWWWWWWWWWW", "Fletcher Jr. 57 yd run"}) {
      Screen f(z.w, z.h);
      GamesCanvas fc = f.canvas();
      fc.fill(0, 0, z.w, z.h, 0);
      catch_words(fc, p, text, kGamesWhite);
      CHECK(f.lit(0, 0, 1, z.h) == 0 && f.lit(z.w - 1, 0, 1, z.h) == 0 && f.lit(0, 0, z.w, z.h) > 20);
    }
    // A score ESPN left out before this one: the number counts this one's own
    // points, as it does with that score there
    CatchUp gap = indiana(), whole = indiana();
    gap.n = whole.n = 2;
    gap.score[0].us = 0, gap.score[0].them = 7;
    whole.score[0].us = 2, whole.score[0].them = 13;
    for (CatchUp *u : {&gap, &whole})
      u->score[1].ours = true, u->score[1].us = 9, u->score[1].them = 13, u->score[1].points = 7;
    for (uint32_t since = 0; since < 400; since += 50) {
      const uint32_t ms = kCatchOpenMs + 2 * kCatchMoveMs + kCatchHoldMs + since;
      Screen a(z.w, z.h), b(z.w, z.h);
      GamesCanvas ac = a.canvas(), bc = b.canvas();
      catch_draw(ac, gap, ms, none);
      catch_draw(bc, whole, ms, none);
      bool same = true;
      for (int y = p.num_y; y < p.num_y + p.num.h; y++)
        for (int x = 0; x < z.w; x++)
          same = same && a.at(x, y) == b.at(x, y);
      CHECK(same);
    }
    // Ten or more scores: the first ones only tick past, and each still
    // counts to its own score before the next takes over
    CatchUp many = c;
    many.n = 0;
    for (int i = 0; i < kCatchNamed + 3; i++) {
      MissedScore &m = many.score[many.n++];
      m = c.score[0];
      m.period = 1;
      m.left = 800 - i * 40;
      m.ours = true;
      m.points = 7;
      m.us = many.from_us + 7 * (i + 1);
      m.them = many.from_them;
    }
    for (int i = 0; i < 3; i++) {
      // The panel's last frame of it at the latest, and the same score still
      // up from a list where nothing has to count
      const uint32_t ms = kCatchOpenMs + (i + 2) * kCatchQuickMs - kCatchFrameMs;
      CatchUp still = many;
      still.score[i].points = 0;
      CHECK(catch_at(many.n, ms).done == i + 1);
      Screen a(z.w, z.h), b(z.w, z.h);
      GamesCanvas ac = a.canvas(), bc = b.canvas();
      catch_draw(ac, many, ms, none);
      catch_draw(bc, still, ms, none);
      bool same = true;
      for (int y = p.num_y; y < p.num_y + p.num.h; y++)
        for (int x = 0; x < z.w; x++)
          same = same && a.at(x, y) == b.at(x, y);
      CHECK(same);
    }
    // The words fit: nothing touches the edges of their row
    for (int i = 0; i < c.n; i++) {
      Screen f(z.w, z.h);
      GamesCanvas fc = f.canvas();
      catch_draw(fc, c, stop_ms(c.n, i), none);
      const int text_h = z.h - p.text_y;
      CHECK(f.lit(0, p.text_y, z.w, text_h) > 20);
      if (z.w >= 128)
        CHECK(f.lit(0, p.text_y, 1, text_h) == 0 && f.lit(z.w - 1, p.text_y, 1, text_h) == 0);
    }
    // The widest there is: overtime, three digits, 24 scores with full text
    CatchUp big = indiana();
    big.n = 0;
    for (int i = 0; i < kMissedMax; i++) {
      MissedScore m;
      m.period = (uint8_t) (1 + i / 2);
      m.ours = i % 2 == 0;
      m.us = (int16_t) (100 + i);
      m.them = (int16_t) (120 + i);
      m.points = 8;
      memset(m.text, 'W', sizeof(m.text) - 1);
      big.add(m);
    }
    big.us = 255, big.them = 255, big.period = 13;
    snprintf(big.side[0].abbr, sizeof(big.side[0].abbr), "WWWWW");
    for (uint32_t ms = 0; ms <= catch_ms(big.n) + 200; ms += 90) {
      Screen b(z.w, z.h);
      GamesCanvas bc = b.canvas();
      catch_draw(bc, big, ms, none);
      CHECK(b.margin_clean() && b.all_painted());
    }
    // Nothing at all to draw is still a whole picture
    CatchUp empty;
    Screen e(z.w, z.h);
    GamesCanvas ec = e.canvas();
    catch_draw(ec, empty, 1200, none);
    CHECK(e.margin_clean() && e.all_painted());
  }
}

int main() {
  test_words();
  test_read();
  test_missed();
  test_when();
  test_pace();
  test_frames();
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
