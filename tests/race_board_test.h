// Shared by each racing series' test: reading its documents,
// and drawing its page (racing_board.h, racing_show.h) from a race's tape and
// at every screen size.
#pragma once

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "league_switches.h"
#include "miniz.h"
#include "racing_board.h"
#include "racing_show.h"

#if RACING_BOARDS()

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

#define CHECK_EQ(a, b)                                                          \
  do {                                                                          \
    checks++;                                                                   \
    auto va = (a);                                                              \
    auto vb = (b);                                                              \
    if (!(va == vb)) {                                                          \
      failures++;                                                               \
      std::ostringstream os;                                                    \
      os << va << " != " << vb;                                                 \
      printf("FAIL %s:%d: %s: %s\n", __FILE__, __LINE__, #a, os.str().c_str()); \
    }                                                                           \
  } while (0)

#define CHECK_STR(a, b) CHECK_EQ(std::string(a), std::string(b))

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

struct StrSource : ByteSource {
  explicit StrSource(const std::string &s) : s(s) {}
  size_t next_block(char *dst, size_t n) override {
    const size_t k = std::min(n, s.size() - i);
    memcpy(dst, s.data() + i, k);
    i += k;
    return k;
  }
  const std::string &s;
  size_t i{0};
};

static int64_t utc(const char *iso) { return espn::detail::f1_time(iso); }

static F1Weekend races(const std::string &doc, int64_t now, const BoardSeries &series) {
  StrSource s(doc);
  F1Weekend w;
  CHECK(parse_board_races_from(s, now, w, series));
  return w;
}

static F1Order order(const std::string &doc) {
  StrSource s(doc);
  F1Order o;
  CHECK(parse_f1_order_from(s, o));
  board_drop_unplaced(o);
  return o;
}

static BoardPoints points(const char *path, uint32_t follow) {
  const std::string doc = slurp(path);
  StrSource s(doc);
  BoardPoints p;
  CHECK(parse_board_points_from(s, follow, p));
  return p;
}

[[maybe_unused]] static const char *name_of(const F1Weekend &w, uint32_t id) {
  for (uint8_t i = 0; i < w.nn; i++)
    if (w.names[i].id == id)
      return w.names[i].code;
  return "";
}

// The page's turns: from the start when a race comes, goes green or ends, and
// on from where they were when the page comes back.
static void test_clock() {
  static F1Race r;
  r.comp = 7;
  r.state = F1State::IN;
  BoardClock c;
  uint32_t now = 500000, ms = 1;
  bool over = false;
  auto run = [&](uint32_t for_ms) {
    for (uint32_t t = 0; t < for_ms; t += 100)
      ms = c.tick(now += 100, true, over, r);
  };
  CHECK_EQ(c.tick(now, true, false, r), 0u);
  run(3000);
  CHECK_EQ(ms, 3000u);

  // Up for a time and away for a time, over and over: every scene is seen for
  // most of its turn, whatever the page's turn and a little either side of it
  for (uint32_t up : {8000u, 14900u, 15100u, 20000u, 29900u, 30000u, 30100u, 60000u}) {
    uint32_t seen[3] = {}, longest[3] = {};
    for (int visit = 0; visit < 12; visit++) {
      now += 45000;
      ShowScene was = ShowScene::FIELD;
      uint32_t held = 0;
      for (uint32_t t = 0; t < up; t += 100) {
        uint32_t into;
        const ShowScene s = show_scene(c.tick(now += 100, true, false, r), into);
        held = t != 0 && s == was ? held + 100 : 100;
        was = s;
        seen[(int) s] += 100;
        longest[(int) s] = std::max(longest[(int) s], held);
      }
    }
    for (int s = 0; s < 3; s++)
      CHECK(seen[s] > 0 && longest[s] >= 7500);
  }

  // The finish, seen or not while the page was away: the winner first
  run(20000);
  r.state = F1State::POST;
  CHECK_EQ(c.tick(now += 100, true, false, r), 0u);
  run(12000);
  CHECK(board_view(true, r.state, true, true, ms) == BoardView::ORDER);
  r.state = F1State::IN;
  c.tick(now += 100, true, false, r);
  run(20000);
  now += 600000;
  r.state = F1State::POST;
  CHECK_EQ(c.tick(now, true, false, r), 0u);
  // The winner again once the scoreboard has the race over, and the result
  // counts as shown only after a run from there
  run(50000);
  CHECK_EQ(c.shown, (RacingId) 0);
  CHECK_EQ(c.tick(now += 100, true, true, r), 0u);
  over = true;
  run(44000);
  CHECK_EQ(c.shown, (RacingId) 0);
  run(2000);
  CHECK_EQ(c.shown, (RacingId) 7);
  // After it each of the four turns comes round, half a minute at a time
  int n[4] = {};
  for (int visit = 0; visit < 4; visit++) {
    now += 30000;
    for (uint32_t t = 0; t < 30100; t += 100)
      n[(int) board_view(true, r.state, true, true, c.tick(now += 100, true, true, r))]++;
  }
  CHECK(n[0] >= 200 && n[1] >= 200 && n[2] >= 200 && n[3] >= 200);
  // The next race, a message in its place, and millis() starting over
  run(12000);
  over = false;
  r.comp = 8;
  CHECK_EQ(c.tick(now += 100, true, false, r), 0u);
  run(12000);
  CHECK_EQ(c.tick(now += 100, false, false, r), 0u);
  CHECK_EQ(c.tick(now += 100, true, false, r), 0u);
  BoardClock w;
  w.tick(0xFFFFFF80u, true, false, r);
  CHECK_EQ(w.tick(0x00000020u, true, false, r), 160u);

  // On the grid the camera gets to the last car it goes to, before the order
  r.state = F1State::PRE;
  uint32_t into, len;
  board_turn_at(true, r.state, 14999, into, len);
  CHECK(into == 14999 && len == 15000);
  CHECK(board_view(true, r.state, true, true, 14999) == BoardView::SCENE);
  CHECK(into / (espn::detail::kFieldHoldMs + espn::detail::kFieldGoMs) == espn::detail::kFieldStops - 1);
  board_turn_at(true, r.state, 26000 + 25000, into, len);
  CHECK(into == 1000 && len == 15000);
  board_turn_at(true, r.state, 17000, into, len);
  CHECK(into == 2000 && len == 10000);
}

struct Size {
  int w, h, rows;
};
static const Size kSizes[] = {{64, 64, 6}, {128, 64, 6}, {192, 64, 12}, {256, 64, 12}, {128, 128, 12}};

// Every label inside the screen, none over another, none left off for want of
// a label.
static void check_frame(const F1Frame &f, const char *what) {
  CHECK(f.nt < kF1Texts);
  for (uint8_t i = 0; i < f.nt; i++) {
    const F1Text &a = f.t[i];
    // A letter's last column is blank
    const int ar = a.x + f1_text_w(a.s, a.font) - 1, ab = a.y + f1_cell_h(a.font);
    if (a.x < 0 || a.y < 0 || ar > f.w || ab > f.h) {
      failures++;
      printf("FAIL %s %dx%d: \"%s\" at %d,%d runs off\n", what, f.w, f.h, a.s, a.x, a.y);
    }
    for (uint8_t k = 0; k < i; k++) {
      const F1Text &b = f.t[k];
      const int br = b.x + f1_text_w(b.s, b.font) - 1, bb = b.y + f1_cell_h(b.font);
      if (a.x < br && b.x < ar && a.y < bb && b.y < ab) {
        failures++;
        printf("FAIL %s %dx%d: \"%s\" over \"%s\"\n", what, f.w, f.h, a.s, b.s);
      }
    }
    checks++;
  }
}

[[maybe_unused]] static bool shows(const F1Frame &f, const char *s) {
  for (uint8_t i = 0; i < f.nt; i++)
    if (!strcmp(f.t[i].s, s))
      return true;
  return false;
}

// What a series' tests draw: one race from its tape, and one order for the
// screens between.
struct RaceCase {
  const BoardSeries &series;
  const char *tape;
  size_t records;
  int64_t t0;        // the tape's zero
  double from, to;   // from before the green flag until the page lets go
  int cars, laps;    // in the race, and the laps it shows
  uint32_t follow;   // a driver whose name is seven letters or more
  const char *name;
  const char *winner;
  const char *points;
  const char *races, *order;  // the other race, whose order the screens show
  int64_t now;
  const char *long_race;             // the longest name a race has on the board
  const char *leader, *leader_pts;   // of the season
  uint32_t leader_id, low_id;        // one of the first twelve, and one below them
  const char *low_rank;
};

// A whole race as a panel reads it: the races every minute, a
// round a minute, the board drawn at every size.
static void test_replay(const RaceCase &rc) {
  struct Rec {
    double t;
    std::string k, d;
  };
  std::vector<Rec> tape;
  {
    const std::string z = slurp(rc.tape);
    size_t n = 0;
    void *p = tinfl_decompress_mem_to_heap(z.data(), z.size(), &n, TINFL_FLAG_PARSE_ZLIB_HEADER);
    CHECK(p != nullptr);
    std::istringstream lines(std::string((const char *) p, n));
    free(p);
    for (std::string line; std::getline(lines, line);) {
      JsonDocument doc;
      CHECK(!deserializeJson(doc, line));
      Rec x;
      x.t = doc["t"];
      x.k = doc["k"] | "";
      serializeJson(doc["d"], x.d);
      tape.push_back(x);
    }
  }
  CHECK_EQ(tape.size(), rc.records);
  const uint32_t kBoot = 5000;
  F1Weekend w;
  F1Race r;
  F1PageState ps;
  const BoardPoints pts = points(rc.points, rc.follow);
  uint32_t ok_ms = 0, since = 0;
  uint16_t top_lap = 0;
  double moved_at = -1;  // when the recorder last saw the order or the lap move
  int laps = 0, laps_drawn = 0, aged = 0, finished = 0, frames = 0;
  std::string last_lap;
  static uint16_t px[256 * 128];
  static ShowState show;
  for (double t = rc.from; t < rc.to; t += 60) {
    const int64_t now = rc.t0 + (int64_t) t;
    const uint32_t ms = kBoot + (uint32_t) ((t - rc.from) * 1000);
    std::map<std::string, const Rec *> doc;
    for (const Rec &x : tape)
      if (x.t <= t)
        doc[x.k] = &x;
    for (const Rec &x : tape)
      if (x.t <= t && x.k == "status")
        moved_at = x.t;
    F1Weekend next = races(doc["races"]->d, now, rc.series);
    board_keep_ended(w, next, now, 60000);
    w = next;
    const int s = f1_active(w, now);
    if (s < 0 || doc["order"] == nullptr)
      continue;
    f1_begin(r, w.s[s].comp, w.s[s].kind);
    const uint32_t sum = board_sum(r);
    const uint8_t had = r.n;
    StrSource src(doc["status"]->d);
    F1Status st;
    CHECK(parse_f1_status_from(src, st));
    f1_apply_round(r, st, order(doc["order"]->d), &w, ms, ok_ms);
    since = board_since(since, top_lap, had, r.lap, board_sum(r) != sum, ok_ms, ms);
    ok_ms = ms;
    CHECK_EQ((int) r.n, rc.cars);
    char lap[12];
    snprintf(lap, sizeof(lap), "LAP %u", (unsigned) r.lap);
    if (r.state == F1State::IN && last_lap != lap) {
      last_lap = lap;
      laps++;
    }
    F1PageIn in;
    in.race = &r;
    in.weekend = &w;
    in.live = true;
    in.next_title = "NASHVILLE";
    in.next_what = rc.series.next_what;
    in.next_when = "SUN 3:30 PM";
    for (uint8_t i = 0; i < r.n; i++)
      if (r.car[i].id == rc.follow)
        in.follow = i;
    BoardIn b;
    b.series = &rc.series;
    b.race = w.s[s].name;
    b.points = &pts;
    b.since_ms = since;
    // Every second of the scenes on a new lap, else one frame in ten
    const bool fresh_lap = laps != laps_drawn;
    laps_drawn = laps;
    for (const Size &z : kSizes) {
      bool mine[3] = {};
      for (uint32_t k = fresh_lap ? 0 : (uint32_t) (t / 60) % 10; k < 45; k += fresh_lap ? 1 : 10) {
        F1Frame f;
        f.w = z.w;
        f.h = z.h;
        f.px = px;
        in.now_ms = ms + k * 1000;
        const F1Screen screen = board_page_draw(f, in, b, rc.follow, ps, show, k * 1000);
        frames++;
        check_frame(f, "race");
        if (r.state == F1State::IN) {
          CHECK(screen == F1Screen::SCENE);
          CHECK(!shows(f, "FINISH") && (r.lap == 0 || !shows(f, "GRID")));
          // The name, or as much of it as its place has room for
          for (uint8_t i = 0; i < f.nt; i++)
            mine[k / 15] |=
                f.t[i].rgb == kF1Yellow && strlen(f.t[i].s) >= 7 && strstr(rc.name, f.t[i].s) != nullptr;
        }
        // No age shown is less than the order's own
        for (uint8_t i = 0; i < f.nt; i++) {
          const char *ago = strstr(f.t[i].s, " MIN AGO");
          if (ago == nullptr)
            continue;
          const char *d = ago;
          while (d > f.t[i].s && d[-1] >= '0' && d[-1] <= '9')
            d--;
          CHECK(r.state == F1State::IN);
          CHECK(atoi(d) * 60.0 >= t + k - moved_at);
          CHECK(atoi(d) * 60.0 <= t + k - moved_at + 180);
          aged++;
        }
        finished += shows(f, "FINISH");
      }
      // The followed driver has a turn in every scene
      if (fresh_lap && r.state == F1State::IN)
        CHECK(mine[0] && mine[1] && mine[2]);
    }
  }
  CHECK_EQ(laps, rc.laps);
  CHECK(aged > 1000 && finished > 100);
  CHECK_STR(r.car[0].code, rc.winner);
  printf("replay: %d laps shown, %d frames, %d ages\n", laps, frames, aged);
}

// The rest of the page at every size: the grid, two-digit rows, the points,
// the next race and the messages.
static void test_screens(const RaceCase &rc) {
  const F1Weekend w = races(slurp(rc.races), rc.now, rc.series);
  static F1Race r;
  f1_begin(r, 1, F1Kind::RACE);
  f1_apply_order(r, order(slurp(rc.order)), &w, 1000);
  const BoardPoints pts = points(rc.points, rc.low_id);
  static ShowState show;
  F1PageState ps;
  for (const Size &z : kSizes) {
    F1Frame f;
    f.w = z.w;
    f.h = z.h;
    F1PageIn in;
    in.race = &r;
    in.live = true;
    in.now_ms = 0;
    BoardIn b;
    b.series = &rc.series;
    b.race = rc.long_race;
    b.points = &pts;
    // Every driver followed in turn, on the longest race name and header
    for (int i = -1; i < r.n; i++)
      for (uint16_t lap : {0, 9, 367})
        for (uint32_t t = 0; t < 45000; t += 4100) {
          in.follow = i;
          r.state = lap == 0 ? F1State::PRE : F1State::IN;
          r.lap = lap;
          in.now_ms = 98 * 60000 + t;
          b.since_ms = 1000;
          const bool scene = lap != 0 || t % 25000 < 15000;
          CHECK(board_page_draw(f, in, b, 0, ps, show, t) == (scene ? F1Screen::SCENE : F1Screen::ORDER));
          check_frame(f, scene ? "scene" : "order");
          CHECK(lap != 0 || (!shows(f, "LAP 0") && !shows(f, "LAP0")));
          CHECK(lap == 0 || !shows(f, "GRID"));
          if (scene)
            continue;
          int rows = 0;
          for (uint8_t k = 0; k < f.nt; k++)
            for (uint8_t c = 0; c < r.n; c++)
              rows += !strcmp(f.t[k].s, r.car[c].num) && f.t[k].rgb != kF1Grey;
          CHECK_EQ(rows, z.rows);
        }
    // The winner, then the result
    r.state = F1State::POST;
    in.follow = 7;
    CHECK(board_page_draw(f, in, b, 0, ps, show, 5000) == F1Screen::SCENE);
    check_frame(f, "winner");
    CHECK(shows(f, z.w < 128 ? "1" : "WIN"));
    CHECK(board_page_draw(f, in, b, 0, ps, show, 15000) == F1Screen::ORDER);
    CHECK(shows(f, "FINISH") || z.w < 128);
    in.live = false;
    in.next_title = "";
    for (uint32_t id : {0u, rc.low_id, rc.leader_id}) {
      board_page_draw(f, in, b, id, ps, show, 0);
      check_frame(f, "points");
      CHECK(shows(f, "2026 POINTS") && shows(f, rc.leader) && shows(f, rc.leader_pts));
      CHECK_EQ(shows(f, rc.low_rank), id == rc.low_id);
    }
    b.points = nullptr;
    in.next_title = rc.long_race;
    in.next_what = rc.series.next_what;
    in.next_when = "SUN 1:30 PM";
    in.next_in_s = 5 * 86400;
    CHECK(board_page_draw(f, in, b, 0, ps, show, 0) == F1Screen::NEXT);
    CHECK(shows(f, rc.long_race) && shows(f, rc.series.next_what));
    check_frame(f, "next");
    in.live = true;
    in.msg_title = "RACE";
    in.msg_sub = "Waiting for timing";
    CHECK(board_page_draw(f, in, b, 0, ps, show, 0) == F1Screen::MESSAGE);
  }
}

// The scenes' own parts: the line of cars the camera follows, the car and its
// number, the track in its box, and no pixel outside the screen.
static void test_show(const RaceCase &rc) {
  static F1Race r;
  F1PageIn in;
  in.race = &r;
  for (int n = 1; n <= 40; n++)
    for (int follow = -1; follow < n; follow++) {
      r.n = (uint8_t) n;
      in.follow = follow;
      int last = -1;
      for (int k = 0; k <= espn::detail::kFieldStops; k++) {
        const int i = espn::detail::field_car(in, espn::detail::field_stop(in, k));
        CHECK(i >= 0 && i < n && i >= last);
        last = i;
      }
      if (follow >= 0)
        CHECK(follow < 9 || last == follow);
      for (int slot = -9; slot < 30; slot++)
        CHECK(espn::detail::field_car(in, slot) < n);
    }

  // A number changes the car, and no two are the same
  static uint16_t px[260 * 130];
  F1Frame f;
  f.w = 120;
  f.h = 64;
  f.px = px;
  static PaintedCar paint;
  std::map<std::string, std::string> seen;
  const CarArt &art = *rc.series.art;
  for (const CarSprite *a : {art.near, art.far, art.side64, art.hero, art.hero64}) {
    seen.clear();
    for (int n = 0; n < 101; n++) {
      const std::string num = n == 100 ? "" : std::to_string(n);
      car_paint_table(paint, art, {0x0C46D7, 0xEBEBEB, 0xFFFFFF});
      memset(px, 0, sizeof(px));
      car_draw(f, *a, 4, 4, paint, num.c_str());
      const std::string look((const char *) px, 120 * 64 * 2);
      CHECK(seen.count(look) == 0);
      seen[look] = num;
    }
    memset(px, 0, sizeof(px));
    car_draw(f, *a, 4, 4, paint, "101");
    CHECK_STR(seen[std::string((const char *) px, 120 * 64 * 2)], "");
  }

  // Every frame of every scene inside a canvas wider than the screen
  const F1Weekend w = races(slurp(rc.races), rc.now, rc.series);
  static F1Race race;
  static ShowState show;
  F1PageState ps;
  f1_begin(race, 1, F1Kind::RACE);
  f1_apply_order(race, order(slurp(rc.order)), &w, 1000);
  race.state = F1State::IN;
  race.lap = 100;
  in = {};
  in.race = &race;
  in.live = true;
  in.follow = 30;
  BoardIn b;
  b.series = &rc.series;
  b.race = w.name;
  for (const Size &z : kSizes) {
    std::fill(px, px + 260 * 130, (uint16_t) 0xBEEF);
    f = {};
    f.w = z.w;
    f.h = z.h;
    f.px = px + 260;
    f.stride = 260;
    for (uint32_t t = 0; t < 45000; t += 198) {
      in.now_ms = 60000 + t;
      board_page_draw(f, in, b, 0, ps, show, t);
    }
    int out = 0;
    for (int y = 0; y < 130; y++)
      for (int x = 0; x < 260; x++)
        out += (y < 1 || y > z.h || x >= z.w) && px[y * 260 + x] != 0xBEEF;
    CHECK_EQ(out, 0);
    // Nothing of what was there before shows through
    static uint16_t first[260 * 130];
    for (uint32_t t = 500; t < 45000; t += 2900) {
      for (int pass = 0; pass < 2; pass++) {
        std::fill(px, px + 260 * 130, (uint16_t) (pass == 0 ? 0xF81F : 0x07E0));
        board_page_draw(f, in, b, 0, ps, show, t);
        if (pass == 0)
          memcpy(first, px, sizeof(px));
      }
      int left = 0;
      for (int y = 0; y < z.h; y++)
        for (int x = 0; x < z.w; x++)
          left += f.px[y * 260 + x] != first[(y + 1) * 260 + x];
      CHECK_EQ(left, 0);
    }
  }

  // Every car in a frame keeps its colors for the next one, and a number that
  // isn't one still has a place
  for (const Size &z : kSizes) {
    f = {};
    f.w = z.w;
    f.h = z.h;
    f.px = px;
    for (uint32_t t = 0; t < 45000; t += 330) {
      in.now_ms = 60000 + t;
      board_page_draw(f, in, b, 0, ps, show, t);
      uint32_t key[kShowPainted];
      for (int i = 0; i < kShowPainted; i++)
        key[i] = show.car[i].key;
      board_page_draw(f, in, b, 0, ps, show, t);
      for (int i = 0; i < kShowPainted; i++)
        CHECK_EQ(show.car[i].key, key[i]);
    }
  }
  for (const char *num : {"-5", "-99", "", "A1", "999"}) {
    F1Car car;
    snprintf(car.num, sizeof(car.num), "%s", num);
    const PaintedCar &p = espn::detail::show_painted(show, b, car);
    CHECK(&p >= show.car && &p < show.car + kShowPainted);
    CHECK(p.key != 0);
  }
  // No two paints share a key
  auto paint_at = [&rc](size_t i) {
    const int n = rc.series.paint[i].num;
    const std::string num = n > 100 ? "0" + std::to_string(n - 100) : std::to_string(n);
    return car_paint(rc.series.paint, rc.series.paints, num.c_str(), RaceMake::FORD);
  };
  for (size_t i = 0; i < rc.series.paints; i++)
    for (size_t k = 0; k < rc.series.paints; k++) {
      const CarPaint x = paint_at(i), y = paint_at(k);
      CHECK(car_paint_key(x) != 0);
      CHECK_EQ(car_paint_key(x) == car_paint_key(y), x.body == y.body && x.trim == y.trim && x.ink == y.ink);
    }

  // The speedway first on the page: a few rows a frame, and no row of
  // another track's in the meantime
  static ShowState fresh;
  std::fill(std::begin(fresh.track.ground), std::end(fresh.track.ground), (uint16_t) 0xF81F);
  f = {};
  f.w = 128;
  f.h = 64;
  f.px = px;
  for (int k = 1; k <= 20; k++) {
    board_page_draw(f, in, b, 0, ps, fresh, 15000 + k * 66);
    CHECK_EQ(fresh.track.row, std::min(k * kShowRows, fresh.track.h));
    CHECK(std::count(px, px + 128 * 64, (uint16_t) 0xF81F) == 0);
  }

  // Each track fits its box, the cars on it and in the race's direction
  const RaceTrack *track = rc.series.track;
  do {
    for (const Size &z : kSizes) {
      f = {};
      f.w = z.w;
      f.h = z.h;
      ShowTrack &t = show.track;
      b.race = track->word;
      espn::detail::show_track_fit(f, t, b);
      CHECK(t.src == (const void *) track->pt);
      CHECK(t.n > 3 && t.w * t.h <= kShowGround);
      for (float u = 0; u < 1; u += 0.01f)
        for (float side : {-1.0f, 1.0f}) {
          float x, y;
          espn::detail::track_spot(t, u, side, x, y);
          CHECK(x >= t.x0 && y >= t.y0 && x <= t.x0 + t.w - 1 && y <= t.y0 + t.h - 1);
        }
    }
  } while ((track++)->word[0] != '\0');
}

#endif  // RACING_BOARDS()
