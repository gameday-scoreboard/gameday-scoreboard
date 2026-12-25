// Host tests for golf_moments.h on the 2026 RSM Classic as ESPN recorded it
// (tests/fixtures/golf_rsm_2026.json: every golfer's rounds to par, and hole
// by hole strokes for the top 40). The tournament is replayed one hole per
// read. ESPN sends no tee times, so the order is made up: groups of three, 11
// minutes apart, 14 minutes a hole, rounds 1 and 2 in the fixture's order,
// rounds 3 and 4 leaders last. The RSM plays two courses in rounds 1 and 2
// and the fixture has the Seaside course's pars only, so a round on the
// other course (its strokes don't add up to its to-par on Seaside's pars)
// comes in whole when it ends, as do the rounds of golfers without holes.
//
// Expected values were worked out from the fixture apart from this code:
// totals and counts by hand, places and leaders by a separate replay script
// of the same order. Build with `make` in tests/.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ArduinoJson.h"
#include "golf_moments.h"

using namespace espn::golf;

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
#define CHECK_EQ(a, b)                                                              \
  do {                                                                              \
    checks++;                                                                       \
    long long va_ = (long long)(a), vb_ = (long long)(b);                           \
    if (va_ != vb_) {                                                               \
      failures++;                                                                   \
      printf("FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, va_, vb_); \
    }                                                                               \
  } while (0)

static std::string read_file(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// ESPN athlete ids in the fixture.
static const char *const kPenge = "4585549";
static const char *const kLi = "9221";
static const char *const kGreyserman = "11101";
static const char *const kThorbjornsen = "4425904";
static const char *const kHojgaard = "11253";
static const char *const kKoepka = "6798";
static const char *const kValimaki = "4585548";
// Withdrew after round 1 (one round in the fixture's field).
static const char *const kWithdrawn1 = "11098";
static const char *const kWithdrawn2 = "1264";

struct Golfer {
  std::string id;
  int rounds = 0;
  int to_par[4] = {0, 0, 0, 0};
  bool holes = false;  // hole by hole strokes in the fixture
  int strokes[4][18] = {};
};

struct Rsm {
  MomentCourse course;
  int cut = 0;
  std::vector<Golfer> field;
};

static int to_par_text(const char *s) { return strcmp(s, "E") == 0 ? 0 : atoi(s); }

static Rsm load_rsm() {
  Rsm t;
  std::string text = read_file("fixtures/golf_rsm_2026.json");
  JsonDocument doc;
  if (deserializeJson(doc, text)) return t;
  int h = 0;
  for (JsonArrayConst hole : doc["holes"].as<JsonArrayConst>()) {
    t.course.par[h] = hole[0].as<uint8_t>();
    t.course.yards[h] = hole[1].as<uint16_t>();
    h++;
  }
  t.cut = doc["cut"].as<int>();
  for (JsonObjectConst f : doc["field"].as<JsonArrayConst>()) {
    Golfer g;
    g.id = f["id"].as<const char *>();
    for (JsonVariantConst v : f["to_par"].as<JsonArrayConst>()) g.to_par[g.rounds++] = v.as<int>();
    t.field.push_back(g);
  }
  for (JsonObjectConst c : doc["golfers"].as<JsonArrayConst>()) {
    for (Golfer &g : t.field) {
      if (g.id != c["id"].as<const char *>()) continue;
      g.holes = true;
      int r = 0;
      for (JsonObjectConst round : c["rounds"].as<JsonArrayConst>()) {
        CHECK_EQ(to_par_text(round["to_par"].as<const char *>()), g.to_par[r]);
        int k = 0;
        for (JsonVariantConst s : round["holes"].as<JsonArrayConst>()) g.strokes[r][k++] = s.as<int>();
        r++;
      }
    }
  }
  return t;
}

static int index_of(const Rsm &t, const char *id) {
  for (size_t i = 0; i < t.field.size(); i++) {
    if (t.field[i].id == id) return static_cast<int>(i);
  }
  return -1;
}

// True when the round's strokes add up to its to-par on the Seaside pars.
static bool on_seaside(const Rsm &t, const Golfer &g, int r) {
  if (!g.holes) return false;
  int over = 0;
  for (int h = 0; h < 18; h++) over += g.strokes[r][h] - t.course.par[h];
  return over == g.to_par[r];
}

struct Event {
  int time, pos, golfer, round, hole;  // hole 0: the whole round at once
  bool operator<(const Event &o) const {
    if (time != o.time) return time < o.time;
    return pos < o.pos;
  }
};

static std::vector<Event> schedule(const Rsm &t, bool holes) {
  std::vector<Event> all;
  for (int r = 1; r <= 4; r++) {
    std::vector<int> order;
    for (size_t i = 0; i < t.field.size(); i++) {
      const Golfer &g = t.field[i];
      if (g.rounds < r) continue;
      if (r >= 3 && g.to_par[0] + g.to_par[1] > t.cut) continue;
      order.push_back(static_cast<int>(i));
    }
    if (r >= 3) {
      std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        int ta = 0, tb = 0;
        for (int k = 0; k < r - 1; k++) {
          ta += t.field[a].to_par[k];
          tb += t.field[b].to_par[k];
        }
        if (ta != tb) return ta > tb;
        return a > b;
      });
    }
    std::vector<Event> round;
    for (size_t pos = 0; pos < order.size(); pos++) {
      int tee = static_cast<int>(pos / 3) * 11;
      const Golfer &g = t.field[order[pos]];
      if (holes && on_seaside(t, g, r - 1)) {
        for (int h = 1; h <= 18; h++) round.push_back({tee + h * 14, static_cast<int>(pos), order[pos], r, h});
      } else {
        round.push_back({tee + 18 * 14, static_cast<int>(pos), order[pos], r, 0});
      }
    }
    std::sort(round.begin(), round.end());
    all.insert(all.end(), round.begin(), round.end());
  }
  return all;
}

static void apply(const Rsm &t, const Event &e, bool holes, std::vector<GolfCompetitor> &cur) {
  const Golfer &g = t.field[e.golfer];
  GolfCompetitor &c = cur[e.golfer];
  const int r = e.round - 1;
  if (e.hole == 0) {
    c.round_to_par[r] = static_cast<int8_t>(g.to_par[r]);
    if (holes && g.holes) {
      for (int h = 0; h < 18; h++) c.strokes[r][h] = static_cast<uint8_t>(g.strokes[r][h]);
      c.current_round = static_cast<uint8_t>(e.round);
      c.thru = 18;
    }
    return;
  }
  c.strokes[r][e.hole - 1] = static_cast<uint8_t>(g.strokes[r][e.hole - 1]);
  int over = 0;
  for (int h = 0; h < e.hole; h++) over += g.strokes[r][h] - t.course.par[h];
  c.round_to_par[r] = static_cast<int8_t>(over);
  c.current_round = static_cast<uint8_t>(e.round);
  c.thru = static_cast<uint8_t>(e.hole);
}

struct Fired {
  int read;
  int round;  // the status round of the read
  GolfMoment m;
};

struct Replay {
  std::vector<Fired> fired;
  int reads = 0;
  int resent_fired = 0;  // moments fired by a read sent a second time
  int dropped = 0;
  int cut_read = -1;     // the read where round 2 ends
};

static const char *const kFollowed[] = {kKoepka, kValimaki};

static Replay replay(const Rsm &t, bool holes, bool follow = true) {
  Replay out;
  std::vector<GolfCompetitor> cur(t.field.size());
  for (size_t i = 0; i < t.field.size(); i++) strncpy(cur[i].id.data(), t.field[i].id.c_str(), 11);
  static GolfMomentState state;
  reset_golf_moments(state);
  GolfMoments moments;
  std::vector<Event> events = schedule(t, holes);
  auto send = [&](GolfRead &read) {
    detect_golf_moments(read, state, moments);
    for (int k = 0; k < moments.count; k++) out.fired.push_back({out.reads, read.round, moments.list[k]});
    out.dropped += moments.dropped;
    detect_golf_moments(read, state, moments);
    out.resent_fired += moments.count;
    out.reads++;
  };
  for (size_t k = 0; k < events.size(); k++) {
    const Event &e = events[k];
    apply(t, e, holes, cur);
    GolfRead read;
    read.field = cur.data();
    read.count = static_cast<uint16_t>(cur.size());
    read.round = static_cast<uint8_t>(e.round);
    read.round_complete = k + 1 == events.size() || events[k + 1].round != e.round;
    if (e.round >= 3 || (e.round == 2 && read.round_complete)) read.cut = static_cast<int8_t>(t.cut);
    if (e.round == 2 && read.round_complete) out.cut_read = out.reads;
    read.course = &t.course;
    read.followed = follow ? kFollowed : nullptr;
    read.followed_count = follow ? 2 : 0;
    send(read);
  }
  // After 72 holes the status says playoff, and then names the winner.
  GolfRead read;
  read.field = cur.data();
  read.count = static_cast<uint16_t>(cur.size());
  read.round = 4;
  read.round_complete = true;
  read.cut = static_cast<int8_t>(t.cut);
  read.course = &t.course;
  read.playoff = true;
  send(read);
  read.winner_id = kPenge;
  send(read);
  return out;
}

static std::vector<Fired> of_kind(const Replay &r, GolfMomentKind kind) {
  std::vector<Fired> v;
  for (const Fired &f : r.fired) {
    if (f.m.kind == kind) v.push_back(f);
  }
  return v;
}

static bool top_is(const Rsm &t, const GolfMoment &m, std::vector<const char *> ids) {
  if (m.top_count != ids.size()) return false;
  for (const char *id : ids) {
    bool found = false;
    for (int k = 0; k < m.top_count && k < kMaxTop; k++) found |= m.top[k] >= 0 && t.field[m.top[k]].id == id;
    if (!found) return false;
  }
  return true;
}

static bool names(const Rsm &t, const GolfMoment &m, const char *id) {
  auto is = [&](int16_t i) { return i >= 0 && t.field[i].id == id; };
  if (is(m.golfer) || is(m.inside) || is(m.outside)) return true;
  for (int k = 0; k < kMaxTop; k++) {
    if (is(m.top[k])) return true;
  }
  return false;
}

static void test_rsm_replay(const Rsm &t) {
  Replay r = replay(t, true);
  CHECK_EQ(r.reads, 2466);  // 2464 holes and whole rounds, then the playoff and the winner
  CHECK_EQ(r.resent_fired, 0);
  CHECK_EQ(r.dropped, 0);
  // How often each film would play over the week, for whoever tunes them.
  int per_round[4] = {0, 0, 0, 0};
  for (const Fired &f : r.fired) {
    if (f.m.kind == GolfMomentKind::kNewLeader && f.round >= 1 && f.round <= 4) per_round[f.round - 1]++;
  }
  printf("RSM replay: %u moments; new leader by round %d, %d, %d, %d\n", (unsigned)r.fired.size(), per_round[0],
         per_round[1], per_round[2], per_round[3]);
  // New leaders fire in rounds 3 and 4 (the RSM changed leader 12 and 8
  // times), and in rounds 1 and 2 only with a followed golfer in the new
  // top. With nobody followed, rounds 1 and 2 (19 and 10 changes) fire none.
  CHECK_EQ(per_round[2], 12);
  CHECK_EQ(per_round[3], 8);
  for (const Fired &f : of_kind(r, GolfMomentKind::kNewLeader)) {
    if (f.round >= 3) continue;
    CHECK(names(t, f.m, kKoepka) || names(t, f.m, kValimaki));
  }
  {
    Replay quiet = replay(t, true, false);
    int by_round[4] = {0, 0, 0, 0};
    for (const Fired &f : of_kind(quiet, GolfMomentKind::kNewLeader)) {
      if (f.round >= 1 && f.round <= 4) by_round[f.round - 1]++;
    }
    CHECK_EQ(by_round[0], 0);
    CHECK_EQ(by_round[1], 0);
    CHECK_EQ(by_round[2], 12);
    CHECK_EQ(by_round[3], 8);
    CHECK_EQ(quiet.resent_fired, 0);
  }

  // No ace in the fixture (its hole scores are the Seaside rounds only; the
  // week's one ace, Jackson Suber's 1 on Plantation's 7th in round 1, isn't in it).
  CHECK_EQ(of_kind(r, GolfMomentKind::kHoleInOne).size(), 0);

  // Seven eagles on Seaside rounds, counted by hand from the fixture. The
  // other course's rounds (Penge's 2 on its 7th in round 1, say) fire none.
  std::vector<Fired> eagles = of_kind(r, GolfMomentKind::kEagle);
  CHECK_EQ(eagles.size(), 7);
  int koepka = 0;
  for (const Fired &f : eagles) {
    CHECK(f.m.par >= f.m.strokes + 2);
    CHECK(!(t.field[f.m.golfer].id == kPenge && f.m.round == 1));
    if (t.field[f.m.golfer].id != kKoepka || f.m.round != 4) continue;
    koepka++;
    // Koepka: -8 after three rounds, -2 over holes 1 to 14 of round 4, then
    // a 3 on the par 5 15th (565 yards).
    CHECK_EQ(f.m.hole, 15);
    CHECK_EQ(f.m.strokes, 3);
    CHECK_EQ(f.m.par, 5);
    CHECK_EQ(f.m.yards, 565);
    CHECK_EQ(f.m.total_before, -10);
    CHECK_EQ(f.m.total_after, -12);
    CHECK_EQ(f.m.place_before, 12);
    CHECK(f.m.tied_before);
    CHECK_EQ(f.m.place_after, 7);
    CHECK(f.m.tied_after);
  }
  CHECK_EQ(koepka, 1);

  // Birdies only for the golfers followed, on Seaside rounds: Koepka 14,
  // Valimaki 10.
  int birdies_koepka = 0, birdies_valimaki = 0;
  for (const Fired &f : of_kind(r, GolfMomentKind::kBirdiePutt)) {
    const std::string &id = t.field[f.m.golfer].id;
    CHECK(id == kKoepka || id == kValimaki);
    CHECK_EQ(f.m.strokes + 1, f.m.par);
    birdies_koepka += id == kKoepka;
    birdies_valimaki += id == kValimaki;
  }
  CHECK_EQ(birdies_koepka, 14);
  CHECK_EQ(birdies_valimaki, 10);

  // The cut, once, when round 2 ends: -2, and 66 of the 147 at -2 or
  // better after 36 holes (17 of them on -2; the best that missed were 9
  // on -1).
  std::vector<Fired> cut = of_kind(r, GolfMomentKind::kCutLine);
  CHECK_EQ(cut.size(), 1);
  if (cut.size() == 1) {
    const GolfMoment &m = cut[0].m;
    CHECK_EQ(cut[0].read, r.cut_read);
    CHECK_EQ(m.cut, -2);
    CHECK_EQ(m.made, 66);
    CHECK_EQ(m.inside_total, -2);
    CHECK_EQ(m.at_inside, 17);
    CHECK_EQ(m.outside_total, -1);
    CHECK_EQ(m.at_outside, 9);
    const Golfer &in = t.field[m.inside];
    const Golfer &outside = t.field[m.outside];
    CHECK_EQ(in.to_par[0] + in.to_par[1], -2);
    CHECK_EQ(outside.to_par[0] + outside.to_par[1], -1);
    // The film's rows, worked out from the fixture's field order (the
    // final's): the last three on -2, Silverman last on the number, then
    // the first two on -1.
    const char *rows[kCutRows] = {"9040", "2283", "8910", "9569", "9600"};
    const int totals[kCutRows] = {-2, -2, -2, -1, -1};
    for (int i = 0; i < kCutRows; i++) {
      CHECK(m.rows[i] >= 0);
      if (m.rows[i] >= 0) CHECK(t.field[m.rows[i]].id == rows[i]);
      CHECK_EQ(m.row_total[i], totals[i]);
    }
  }

  // Round 4 at the top, in this order: Greyserman joins Thorbjornsen and
  // Hojgaard at -13; Hojgaard alone at -14 through 5, one clear; Greyserman
  // ties him; Greyserman alone at -15; Hojgaard ties him; then the -16s
  // gather: Li and Greyserman, Thorbjornsen, and Penge last.
  std::vector<Fired> r4;
  for (const Fired &f : of_kind(r, GolfMomentKind::kNewLeader)) {
    if (f.round == 4) r4.push_back(f);
  }
  CHECK_EQ(r4.size(), 8);
  if (r4.size() == 8) {
    CHECK(top_is(t, r4[0].m, {kGreyserman, kThorbjornsen, kHojgaard}));
    CHECK_EQ(r4[0].m.total, -13);
    CHECK_EQ(r4[0].m.margin, 0);
    CHECK(top_is(t, r4[1].m, {kHojgaard}));
    CHECK_EQ(r4[1].m.total, -14);
    CHECK_EQ(r4[1].m.thru, 5);
    CHECK_EQ(r4[1].m.margin, 1);
    CHECK(top_is(t, r4[2].m, {kGreyserman, kHojgaard}));
    CHECK_EQ(r4[2].m.total, -14);
    CHECK(top_is(t, r4[3].m, {kGreyserman}));
    CHECK_EQ(r4[3].m.total, -15);
    CHECK_EQ(r4[3].m.thru, 7);
    CHECK(top_is(t, r4[4].m, {kGreyserman, kHojgaard}));
    CHECK_EQ(r4[4].m.total, -15);
    CHECK(top_is(t, r4[5].m, {kLi, kGreyserman}));
    CHECK(top_is(t, r4[6].m, {kLi, kGreyserman, kThorbjornsen}));
    CHECK(top_is(t, r4[7].m, {kPenge, kLi, kGreyserman, kThorbjornsen}));
    CHECK_EQ(r4[7].m.total, -16);
    // In a tie the film crowns the golfer who caught up, not the one who led.
    CHECK(t.field[r4[2].m.top[0]].id == std::string(kGreyserman));
    CHECK(t.field[r4[4].m.top[0]].id == std::string(kHojgaard));
    CHECK(t.field[r4[7].m.top[0]].id == std::string(kPenge));
  }
  int hojgaard_alone = 0;
  for (const Fired &f : of_kind(r, GolfMomentKind::kNewLeader)) {
    hojgaard_alone += f.m.top_count == 1 && t.field[f.m.top[0]].id == kHojgaard && f.m.total == -14;
  }
  CHECK_EQ(hojgaard_alone, 1);

  // Sunday back nine, once: Greyserman through 9 at -16, one clear.
  std::vector<Fired> back = of_kind(r, GolfMomentKind::kBackNine);
  CHECK_EQ(back.size(), 1);
  if (back.size() == 1) {
    CHECK_EQ(back[0].round, 4);
    CHECK(top_is(t, back[0].m, {kGreyserman}));
    CHECK_EQ(back[0].m.total, -16);
    CHECK_EQ(back[0].m.thru, 9);
    CHECK_EQ(back[0].m.margin, 1);
  }

  // Four tied at -16 after 72 holes: the playoff, then Penge wins it.
  std::vector<Fired> playoff = of_kind(r, GolfMomentKind::kPlayoff);
  CHECK_EQ(playoff.size(), 1);
  if (playoff.size() == 1) {
    CHECK(top_is(t, playoff[0].m, {kPenge, kLi, kGreyserman, kThorbjornsen}));
    CHECK_EQ(playoff[0].m.total, -16);
    CHECK_EQ(playoff[0].read, r.reads - 2);
  }
  std::vector<Fired> winner = of_kind(r, GolfMomentKind::kPlayoffWinner);
  CHECK_EQ(winner.size(), 1);
  if (winner.size() == 1) {
    CHECK(t.field[winner[0].m.golfer].id == kPenge);
    CHECK_EQ(winner[0].m.total, -16);
    CHECK_EQ(winner[0].read, r.reads - 1);
  }

  // The two who withdrew after round 1 are never in a moment.
  for (const Fired &f : r.fired) {
    CHECK(!names(t, f.m, kWithdrawn1));
    CHECK(!names(t, f.m, kWithdrawn2));
  }
}

// Edited: Valimaki's 3 on the 17th in round 4 made a 1 (his round becomes
// -4). The fixture has no ace of its own.
static void test_ace_edited(Rsm t) {
  Golfer &v = t.field[index_of(t, kValimaki)];
  CHECK_EQ(v.strokes[3][16], 3);
  v.strokes[3][16] = 1;
  v.to_par[3] -= 2;
  Replay r = replay(t, true);
  CHECK_EQ(r.resent_fired, 0);
  std::vector<Fired> aces = of_kind(r, GolfMomentKind::kHoleInOne);
  CHECK_EQ(aces.size(), 1);
  if (aces.size() == 1) {
    const GolfMoment &m = aces[0].m;
    CHECK(t.field[m.golfer].id == kValimaki);
    CHECK_EQ(m.round, 4);
    CHECK_EQ(m.hole, 17);
    CHECK_EQ(m.strokes, 1);
    CHECK_EQ(m.par, 3);
    CHECK_EQ(m.yards, 196);
    CHECK_EQ(m.total_after - m.total_before, -2);
  }
  // The ace is not also an eagle.
  CHECK_EQ(of_kind(r, GolfMomentKind::kEagle).size(), 7);
}

// LPGA and DP World send rounds without holes: the same tournament with
// whole rounds only fires the leader, the cut and the playoff.
static void test_without_holes(const Rsm &t) {
  Replay r = replay(t, false);
  CHECK_EQ(r.resent_fired, 0);
  CHECK_EQ(of_kind(r, GolfMomentKind::kHoleInOne).size(), 0);
  CHECK_EQ(of_kind(r, GolfMomentKind::kEagle).size(), 0);
  CHECK_EQ(of_kind(r, GolfMomentKind::kBirdiePutt).size(), 0);
  CHECK_EQ(of_kind(r, GolfMomentKind::kBackNine).size(), 0);
  std::vector<Fired> cut = of_kind(r, GolfMomentKind::kCutLine);
  CHECK_EQ(cut.size(), 1);
  if (cut.size() == 1) {
    CHECK_EQ(cut[0].m.cut, -2);
    CHECK_EQ(cut[0].m.made, 66);
  }
  std::vector<Fired> leaders = of_kind(r, GolfMomentKind::kNewLeader);
  CHECK(!leaders.empty());
  if (!leaders.empty()) CHECK(top_is(t, leaders.back().m, {kPenge, kLi, kGreyserman, kThorbjornsen}));
  CHECK_EQ(of_kind(r, GolfMomentKind::kPlayoff).size(), 1);
  CHECK_EQ(of_kind(r, GolfMomentKind::kPlayoffWinner).size(), 1);
}

// Koepka alone, through `thru` holes of round 4.
static GolfCompetitor koepka_through(const Rsm &t, int thru) {
  const Golfer &g = t.field[index_of(t, kKoepka)];
  GolfCompetitor c;
  strncpy(c.id.data(), kKoepka, 11);
  for (int r = 0; r < 3; r++) {
    c.round_to_par[r] = static_cast<int8_t>(g.to_par[r]);
  }
  int over = 0;
  for (int h = 0; h < thru; h++) {
    c.strokes[3][h] = static_cast<uint8_t>(g.strokes[3][h]);
    over += g.strokes[3][h] - t.course.par[h];
  }
  c.round_to_par[3] = static_cast<int8_t>(over);
  c.current_round = 4;
  c.thru = static_cast<uint8_t>(thru);
  return c;
}

// An empty read (ESPN answered with no golfers) fires nothing and changes
// nothing, so the next read still sees what's new since the last good one.
static void test_empty_read(const Rsm &t) {
  static GolfMomentState state;
  reset_golf_moments(state);
  GolfMoments out;
  GolfCompetitor before = koepka_through(t, 14);
  GolfCompetitor after = koepka_through(t, 15);
  GolfRead read;
  read.round = 4;
  read.cut = -2;
  read.course = &t.course;
  read.field = &before;
  read.count = 1;
  detect_golf_moments(read, state, out);
  CHECK_EQ(out.count, 0);  // the first read only learns the field

  static GolfMomentState kept;
  kept = state;
  GolfRead empty = read;
  empty.count = 0;
  detect_golf_moments(empty, state, out);
  CHECK_EQ(out.count, 0);
  empty.field = nullptr;
  empty.count = 5;
  detect_golf_moments(empty, state, out);
  CHECK_EQ(out.count, 0);
  CHECK(memcmp(&kept, &state, sizeof(state)) == 0);

  read.field = &after;
  detect_golf_moments(read, state, out);
  CHECK_EQ(out.count, 1);
  CHECK(out.list[0].kind == GolfMomentKind::kEagle);
  CHECK_EQ(out.list[0].hole, 15);
  CHECK_EQ(out.list[0].total_before, -10);
  CHECK_EQ(out.list[0].total_after, -12);
  CHECK_EQ(out.list[0].place_before, 1);
  CHECK_EQ(out.list[0].place_after, 1);
  // The same read again.
  detect_golf_moments(read, state, out);
  CHECK_EQ(out.count, 0);
}

// The first read fires nothing even with eagles on the board: a panel that
// starts in round 4 doesn't replay the week.
static void test_first_read(const Rsm &t) {
  static GolfMomentState state;
  reset_golf_moments(state);
  GolfMoments out;
  GolfCompetitor c = koepka_through(t, 15);
  GolfRead read;
  read.round = 4;
  read.cut = -2;
  read.playoff = true;
  read.winner_id = kKoepka;
  read.course = &t.course;
  read.field = &c;
  read.count = 1;
  detect_golf_moments(read, state, out);
  CHECK_EQ(out.count, 0);
  CHECK(state.cut_done);
  CHECK(state.playoff_done);
  CHECK(state.winner_done);
  detect_golf_moments(read, state, out);
  CHECK_EQ(out.count, 0);
}

// Withdrawals: two golfers in the fixture stopped after round 1, and an
// edited Koepka stops after 9 holes of round 2. Once round 2 is over none of
// them is in the standings or through the cut.
static void test_withdrawn(const Rsm &t) {
  const Golfer &penge = t.field[index_of(t, kPenge)];
  const Golfer &wd = t.field[index_of(t, kWithdrawn1)];
  const Golfer &koepka = t.field[index_of(t, kKoepka)];
  CHECK_EQ(wd.rounds, 1);
  CHECK_EQ(wd.to_par[0], 5);
  GolfCompetitor field[3];
  strncpy(field[0].id.data(), kPenge, 11);
  field[0].round_to_par[0] = static_cast<int8_t>(penge.to_par[0]);
  field[0].round_to_par[1] = static_cast<int8_t>(penge.to_par[1]);
  strncpy(field[1].id.data(), kWithdrawn1, 11);
  field[1].round_to_par[0] = static_cast<int8_t>(wd.to_par[0]);
  strncpy(field[2].id.data(), kKoepka, 11);
  field[2].round_to_par[0] = static_cast<int8_t>(koepka.to_par[0]);
  int over = 0;
  for (int h = 0; h < 9; h++) {
    field[2].strokes[1][h] = static_cast<uint8_t>(koepka.strokes[1][h]);
    over += koepka.strokes[1][h] - t.course.par[h];
  }
  field[2].round_to_par[1] = static_cast<int8_t>(over);
  field[2].current_round = 2;
  field[2].thru = 9;

  static GolfMomentState state;
  reset_golf_moments(state);
  GolfMoments out;
  GolfRead read;
  read.field = field;
  read.count = 3;
  read.round = 2;
  read.course = &t.course;
  detect_golf_moments(read, state, out);
  CHECK_EQ(out.count, 0);

  // Round 2 over, the cut at -2: only Penge (-9) is through.
  read.round_complete = true;
  read.cut = -2;
  detect_golf_moments(read, state, out);
  CHECK_EQ(out.count, 1);
  if (out.count == 1) {
    CHECK(out.list[0].kind == GolfMomentKind::kCutLine);
    CHECK_EQ(out.list[0].made, 1);
    CHECK_EQ(out.list[0].inside, 0);
    CHECK_EQ(out.list[0].inside_total, -9);
    CHECK_EQ(out.list[0].outside, -1);
    // One through and nobody else finished 36 holes: Penge goes third, on
    // the number, and the other rows are empty.
    CHECK_EQ(out.list[0].rows[0], -1);
    CHECK_EQ(out.list[0].rows[1], -1);
    CHECK_EQ(out.list[0].rows[2], 0);
    CHECK_EQ(out.list[0].row_total[2], -9);
    CHECK_EQ(out.list[0].rows[3], -1);
    CHECK_EQ(out.list[0].rows[4], -1);
    CHECK_EQ(out.list[0].row_total[4], kNoTotal);
  }

  read.round = 3;
  read.round_complete = false;
  CHECK_EQ(espn::golf::detail::standing_total(read, field[0]), -9);
  CHECK_EQ(espn::golf::detail::standing_total(read, field[1]), kNoTotal);
  CHECK_EQ(espn::golf::detail::standing_total(read, field[2]), kNoTotal);
  detect_golf_moments(read, state, out);
  CHECK_EQ(out.count, 0);
}

// More moments in one read than it can carry: the least important go.
static void test_too_many(const Rsm &t) {
  static GolfMomentState state;
  reset_golf_moments(state);
  GolfMoments out;
  GolfCompetitor field[14];
  for (int i = 0; i < 14; i++) {
    snprintf(field[i].id.data(), field[i].id.size(), "%d", 100 + i);
    field[i].round_to_par[0] = 0;
  }
  GolfRead read;
  read.field = field;
  read.count = 14;
  read.round = 1;
  read.course = &t.course;
  detect_golf_moments(read, state, out);
  CHECK_EQ(out.count, 0);
  for (int i = 0; i < 14; i++) {
    field[i].strokes[0][14] = 3;  // the par 5 15th
    field[i].round_to_par[0] = -2;
    field[i].current_round = 1;
    field[i].thru = 1;
  }
  read.playoff = true;  // not a real case: something more important than an eagle
  detect_golf_moments(read, state, out);
  CHECK_EQ(out.count, kMaxMoments);
  CHECK_EQ(out.dropped, 3);  // 14 eagles and the playoff; a 14-way tie names no leader
  int playoff = 0, eagles = 0;
  for (int k = 0; k < out.count; k++) {
    playoff += out.list[k].kind == GolfMomentKind::kPlayoff;
    eagles += out.list[k].kind == GolfMomentKind::kEagle;
  }
  CHECK_EQ(playoff, 1);
  CHECK_EQ(eagles, kMaxMoments - 1);
}

// Max Greyserman's real eagle in round 1 of the RSM: a 3 on the par 5 18th
// of the Plantation course (scoreType "-2" in the recording, 11/23). The
// read's course is Seaside, whose pars don't fit that round, so the eagle
// can only come from ESPN's own par for the hole. Read through the golfer
// filter exactly as a panel would.
static void test_other_course_eagle(const Rsm &t) {
  std::string raw = read_file("fixtures/golf_competitor_rsm_greyserman_raw.json");
  CHECK(!raw.empty());
  JsonDocument filter;
  fill_golf_competitor_filter(filter.to<JsonObject>());
  JsonDocument doc;
  CHECK(!deserializeJson(doc, raw, DeserializationOption::Filter(filter)));
  GolfCompetitor after;
  CHECK(parse_golf_competitor(doc.as<JsonObjectConst>(), after));
  CHECK_EQ(after.round_to_par[0], -7);
  CHECK_EQ(after.strokes[0][17], 3);
  CHECK_EQ(hole_par(after, 0, 17), 5);
  CHECK_EQ(t.course.par[17], 4);  // Seaside's 18th
  // Only round 1 in this test: through 17 before (-5), all 18 after (-7).
  for (int r = 1; r < kRounds; r++) {
    after.round_to_par[r] = kNotPlayed;
    after.strokes[r] = {};
  }
  after.current_round = 1;
  after.thru = 18;
  GolfCompetitor before = after;
  before.strokes[0][17] = 0;
  before.round_to_par[0] = -5;
  before.thru = 17;

  auto run = [&](const GolfCompetitor &second, GolfMoments &out) {
    static GolfMomentState state;
    reset_golf_moments(state);
    GolfRead read;
    read.count = 1;
    read.round = 1;
    read.course = &t.course;
    read.field = &before;
    detect_golf_moments(read, state, out);
    read.field = &second;
    detect_golf_moments(read, state, out);
  };
  GolfMoments out;
  run(after, out);
  CHECK_EQ(out.count, 1);
  if (out.count == 1) {
    const GolfMoment &m = out.list[0];
    CHECK(m.kind == GolfMomentKind::kEagle);
    CHECK_EQ(m.round, 1);
    CHECK_EQ(m.hole, 18);
    CHECK_EQ(m.strokes, 3);
    CHECK_EQ(m.par, 5);
    CHECK_EQ(m.yards, 0);  // Seaside's yards don't belong to this round
    CHECK_EQ(m.total_before, -5);
    CHECK_EQ(m.total_after, -7);
  }
  // Without ESPN's hole to-par only the course's pars are left, and they
  // don't fit: no eagle, rather than a wrong one.
  GolfCompetitor no_type = after;
  no_type.hole_pars = {};
  run(no_type, out);
  CHECK_EQ(out.count, 0);
}

static void test_athlete_number() {
  CHECK_EQ(espn::golf::detail::athlete_number("4585549"), 4585549);
  CHECK_EQ(espn::golf::detail::athlete_number(""), 0);
  CHECK_EQ(espn::golf::detail::athlete_number(nullptr), 0);
  CHECK_EQ(espn::golf::detail::athlete_number("12a"), 0);
  CHECK_EQ(espn::golf::detail::athlete_number("-4"), 0);
}

// Three golfers in round 3, listed A, B, C, with these totals over rounds 1
// to 3 (no holes, so each round counts as finished).
static void set_three(GolfCompetitor *f, int a, int b, int c) {
  const char *ids[3] = {"9001", "9002", "9003"};
  const int totals[3] = {a, b, c};
  for (int i = 0; i < 3; i++) {
    f[i] = GolfCompetitor{};
    strncpy(f[i].id.data(), ids[i], 11);
    f[i].round_to_par[0] = -5;
    f[i].round_to_par[1] = -5;
    f[i].round_to_par[2] = static_cast<int8_t>(totals[i] + 10);
    f[i].current_round = 3;
  }
}

// A tie at the top crowns the golfer who caught up, whoever ESPN lists
// first, and a tie that only loses a golfer is no new leader.
static void test_leader_ties() {
  static GolfMomentState state;
  reset_golf_moments(state);
  GolfMoments out;
  GolfCompetitor f[3];
  GolfRead read;
  read.round = 3;
  read.field = f;
  read.count = 3;
  auto leaders = [&]() {
    std::vector<GolfMoment> v;
    for (int i = 0; i < out.count; i++)
      if (out.list[i].kind == GolfMomentKind::kNewLeader) v.push_back(out.list[i]);
    return v;
  };
  set_three(f, -12, -11, -10);
  detect_golf_moments(read, state, out);  // learns the field
  // B birdies to -12 beside A, who is listed first: B is crowned
  set_three(f, -12, -12, -10);
  detect_golf_moments(read, state, out);
  std::vector<GolfMoment> v = leaders();
  CHECK_EQ(v.size(), 1);
  if (v.size() == 1) {
    CHECK_EQ(v[0].top_count, 2);
    CHECK_EQ(v[0].top[0], 1);
    CHECK_EQ(v[0].total, -12);
    CHECK_EQ(v[0].margin, 0);
  }
  // C joins them: C is crowned
  set_three(f, -12, -12, -12);
  detect_golf_moments(read, state, out);
  v = leaders();
  CHECK_EQ(v.size(), 1);
  if (v.size() == 1) CHECK_EQ(v[0].top[0], 2);
  // C drops a shot: A and B were on top already, so no film
  set_three(f, -12, -12, -11);
  detect_golf_moments(read, state, out);
  CHECK_EQ(leaders().size(), 0);
  // B drops one too: A, who led alone before the ties, goes clear again,
  // which is no new leader either
  set_three(f, -12, -11, -11);
  detect_golf_moments(read, state, out);
  CHECK_EQ(leaders().size(), 0);
  // C birdies twice to lead alone: a new leader
  set_three(f, -12, -11, -13);
  detect_golf_moments(read, state, out);
  v = leaders();
  CHECK_EQ(v.size(), 1);
  if (v.size() == 1) {
    CHECK_EQ(v[0].top_count, 1);
    CHECK_EQ(v[0].top[0], 2);
    CHECK_EQ(v[0].margin, 1);
  }
}

// Six golfers in round 3 at the given totals to par, listed in that order.
static void set_six(GolfCompetitor (&f)[6], const std::array<int, 6> &totals) {
  static const char *const ids[6] = {"101", "102", "103", "104", "105", "106"};
  for (int i = 0; i < 6; i++) {
    f[i] = GolfCompetitor{};
    strncpy(f[i].id.data(), ids[i], 11);
    f[i].round_to_par[0] = -5;
    f[i].round_to_par[1] = -5;
    f[i].round_to_par[2] = static_cast<int8_t>(totals[i] + 10);
    f[i].current_round = 3;
  }
}

// A tie of five is one more than a film can name (kMaxTop). When it shrinks,
// the golfers still in it all shared the lead already, the fifth one listed
// too, so only a golfer who wasn't in it is crowned.
static void test_leader_big_tie() {
  static GolfMomentState state;
  GolfMoments out;
  GolfCompetitor f[6];
  GolfRead read;
  read.round = 3;
  read.field = f;
  read.count = 6;
  // The new leader films for a read at `after`, after one with A to E tied
  // at -10 and F two back.
  auto from_five = [&](const std::array<int, 6> &after) {
    reset_golf_moments(state);
    set_six(f, {-10, -10, -10, -10, -10, -8});
    detect_golf_moments(read, state, out);  // learns the field
    set_six(f, after);
    detect_golf_moments(read, state, out);
    std::vector<GolfMoment> v;
    for (int i = 0; i < out.count; i++)
      if (out.list[i].kind == GolfMomentKind::kNewLeader) v.push_back(out.list[i]);
    return v;
  };
  // B bogeys: A, C, D and E are left
  CHECK_EQ(from_five({-10, -9, -10, -10, -10, -8}).size(), 0);
  // the next read of the same standings has none either
  detect_golf_moments(read, state, out);
  CHECK_EQ(out.count, 0);
  // A, B and C bogey: D and E are left
  CHECK_EQ(from_five({-9, -9, -9, -10, -10, -8}).size(), 0);
  // B and C bogey as F makes two birdies: F is the one who caught up, though
  // E is listed first
  std::vector<GolfMoment> v = from_five({-10, -9, -9, -10, -10, -10});
  CHECK_EQ(v.size(), 1);
  if (v.size() == 1) {
    CHECK_EQ(v[0].top_count, 4);
    CHECK_EQ(v[0].top[0], 5);
    CHECK_EQ(v[0].total, -10);
  }
  // E birdies to lead alone: a new leader, as after any tie
  v = from_five({-10, -10, -10, -10, -11, -8});
  CHECK_EQ(v.size(), 1);
  if (v.size() == 1) {
    CHECK_EQ(v[0].top_count, 1);
    CHECK_EQ(v[0].top[0], 4);
    CHECK_EQ(v[0].margin, 1);
  }
}

// reset_golf_moments, field by field, leaves what a fresh state has: a
// state with every field set, then reset, matches a new one.
static void test_reset_matches_fresh() {
  static GolfMomentState used;
  static GolfMomentState fresh;
  used.golfers[0].id = 1;
  used.golfers[0].seen[0] = 0xFF;
  used.golfers[0].total = -5;
  used.golfers[0].place = 2;
  used.golfers[0].flags = 3;
  used.top[0] = 7;
  used.top_count = 1;
  used.last_sole_leader = 7;
  used.primed = used.cut_done = used.back_nine_done = used.playoff_done = used.winner_done = true;
  reset_golf_moments(used);
  bool same = used.top == fresh.top && used.top_count == fresh.top_count &&
              used.last_sole_leader == fresh.last_sole_leader && used.primed == fresh.primed &&
              used.cut_done == fresh.cut_done && used.back_nine_done == fresh.back_nine_done &&
              used.playoff_done == fresh.playoff_done && used.winner_done == fresh.winner_done;
  for (size_t i = 0; i < used.golfers.size(); i++) {
    const GolferMemo &a = used.golfers[i], &b = fresh.golfers[i];
    same = same && a.id == b.id && a.seen == b.seen && a.total == b.total && a.place == b.place && a.flags == b.flags;
  }
  CHECK(same);
}

int main() {
  Rsm t = load_rsm();
  if (t.field.size() != 147) {
    printf("FAIL: fixtures/golf_rsm_2026.json not found or short (run from tests/)\n");
    return 1;
  }
  int with_holes = 0;
  for (const Golfer &g : t.field) with_holes += g.holes;
  CHECK_EQ(with_holes, 40);
  test_rsm_replay(t);
  test_ace_edited(t);
  test_without_holes(t);
  test_empty_read(t);
  test_first_read(t);
  test_withdrawn(t);
  test_too_many(t);
  test_other_course_eagle(t);
  test_athlete_number();
  test_reset_matches_fresh();
  test_leader_ties();
  test_leader_big_tie();
  printf("sizeof(GolfMomentState) = %u, sizeof(GolfMoments) = %u\n", (unsigned)sizeof(GolfMomentState),
         (unsigned)sizeof(GolfMoments));
  printf("test_golf_moments: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
