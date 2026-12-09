// Host tests for golf_course.h and golf_status.h on golfers and courses cut
// from recorded ESPN golf leaderboard documents (tests/fixtures/golf_lb_*.json,
// see tests/fixtures/README.md). Every expected value below was typed by hand
// from those documents; tee times in UTC seconds were worked out with
// `date -u -d 2026-11-22T13:26:00Z +%s`. Build with `make` in tests/.
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "ArduinoJson.h"
#include "golf_course.h"
#include "golf_status.h"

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

static const std::string &rsm() {
  static const std::string d = read_file("fixtures/golf_lb_rsm.json");
  return d;
}
static const std::string &masters() {
  static const std::string d = read_file("fixtures/golf_lb_masters.json");
  return d;
}
static const std::string &aus() {
  static const std::string d = read_file("fixtures/golf_lb_aus.json");
  return d;
}

static const std::string &hero() {
  static const std::string d = read_file("fixtures/golf_lb_hero_live.json");
  return d;
}

static GolfTournament tournament(const std::string &doc, bool *ok = nullptr) {
  GolfTournament t;
  bool r = parse_golf_tournament(doc.data(), doc.size(), t);
  if (ok) *ok = r;
  return t;
}

static GolfStatus status(const std::string &doc, const char *id, bool *ok = nullptr) {
  GolfStatus s;
  bool r = parse_golf_status(doc.data(), doc.size(), id, s);
  if (ok) *ok = r;
  return s;
}

// ---- courses and the cut -----------------------------------------------------

// The RSM Classic, two courses: Seaside (host, par 70) and Plantation (par 72).
static void test_rsm_courses() {
  bool ok = false;
  GolfTournament t = tournament(rsm(), &ok);
  CHECK(ok);
  CHECK_EQ(t.n_courses, 2);
  const GolfCourse &sea = t.courses[0];
  CHECK(strcmp(sea.id.data(), "10586") == 0);
  CHECK(strcmp(sea.name.data(), "Sea Island Golf Club (Seaside Course)") == 0);
  CHECK_EQ(sea.par, 70);
  CHECK_EQ(sea.yards, 7157);
  CHECK(sea.host);
  CHECK_EQ(sea.holes, 18);
  // Holes 1 to 4: par 4 432, par 4 396, par 3 214, par 4 429.
  CHECK_EQ(sea.hole[0].par, 4);
  CHECK_EQ(sea.hole[0].yards, 432);
  CHECK_EQ(sea.hole[1].par, 4);
  CHECK_EQ(sea.hole[1].yards, 396);
  CHECK_EQ(sea.hole[2].par, 3);
  CHECK_EQ(sea.hole[2].yards, 214);
  CHECK_EQ(sea.hole[3].par, 4);
  CHECK_EQ(sea.hole[3].yards, 429);
  // Hole 7 is the par 5 of 581, hole 18 a par 4 of 470.
  CHECK_EQ(sea.hole[6].par, 5);
  CHECK_EQ(sea.hole[6].yards, 581);
  CHECK_EQ(sea.hole[17].par, 4);
  CHECK_EQ(sea.hole[17].yards, 470);
  int sum = 0;
  for (const GolfHole &h : sea.hole) {
    sum += h.par;
    CHECK(!h.yards_suspect);
  }
  CHECK_EQ(sum, 70);

  const GolfCourse &plant = t.courses[1];
  CHECK(strcmp(plant.id.data(), "10694") == 0);
  CHECK(strcmp(plant.name.data(), "Sea Island Golf Club (Plantation Course)") == 0);
  CHECK_EQ(plant.par, 72);
  CHECK_EQ(plant.yards, 7060);
  CHECK(!plant.host);
  CHECK_EQ(plant.hole[0].par, 4);
  CHECK_EQ(plant.hole[0].yards, 373);
  CHECK_EQ(plant.hole[3].par, 5);
  CHECK_EQ(plant.hole[3].yards, 623);

  // A round's courseId from the player summary (Penge's round 1 was 10694).
  CHECK(course_by_id(t, "10694") == &t.courses[1]);
  CHECK(course_by_id(t, "10586") == &t.courses[0]);
  CHECK(course_by_id(t, "21") == nullptr);
  CHECK(course_by_id(t, "") == nullptr);
  CHECK(course_by_id(t, nullptr) == nullptr);
}

static void test_rsm_cut() {
  GolfTournament t = tournament(rsm());
  CHECK(t.cut.made());
  CHECK_EQ(t.cut.round, 2);
  CHECK_EQ(t.cut.score, -2);
  CHECK_EQ(t.cut.count, 66);
  CHECK(!t.cut.projected);
  // The competition, final after the playoff (round 5).
  CHECK_EQ(t.round, 5);
  CHECK(t.round_state == GolfRoundState::FINAL);
  CHECK(t.round_over());
}

// The Masters: one course, Augusta National, par 72, cut +4 with 50 through.
static void test_masters_course() {
  GolfTournament t = tournament(masters());
  CHECK_EQ(t.n_courses, 1);
  const GolfCourse &c = t.courses[0];
  CHECK(strcmp(c.id.data(), "21") == 0);
  CHECK(strcmp(c.name.data(), "Augusta National Golf Club") == 0);
  CHECK_EQ(c.par, 72);
  CHECK_EQ(c.holes, 18);
  CHECK_EQ(c.hole[0].par, 4);
  CHECK_EQ(c.hole[0].yards, 445);
  CHECK_EQ(c.hole[1].par, 5);
  CHECK_EQ(c.hole[1].yards, 585);
  // The 11th, a par 4 of 520: the longest par 4 recorded, not flagged.
  CHECK_EQ(c.hole[10].par, 4);
  CHECK_EQ(c.hole[10].yards, 520);
  CHECK(!c.hole[10].yards_suspect);
  CHECK_EQ(display_yards(c.hole[10]), 520);
  // The 12th, a par 3 of 155.
  CHECK_EQ(c.hole[11].par, 3);
  CHECK_EQ(c.hole[11].yards, 155);
  CHECK(t.cut.made());
  CHECK_EQ(t.cut.score, 4);
  CHECK_EQ(t.cut.count, 50);
  CHECK_EQ(t.round, 4);
  CHECK(t.round_state == GolfRoundState::FINAL);
}

// The Australian Open before round 1: Kingston Heath's 15th says par 3,
// 492 yards. The cut round is set (2) but no cut is made yet.
static void test_bad_yards_flagged() {
  GolfTournament t = tournament(aus());
  CHECK_EQ(t.n_courses, 1);
  const GolfCourse &c = t.courses[0];
  CHECK(strcmp(c.name.data(), "Kingston Heath GC") == 0);
  CHECK_EQ(c.par, 71);
  CHECK_EQ(c.hole[14].par, 3);
  CHECK_EQ(c.hole[14].yards, 492);
  CHECK(c.hole[14].yards_suspect);
  CHECK_EQ(display_yards(c.hole[14]), 190);
  // The 4th, a par 4 of 294, and the 14th, a par 5 of 488: short, not flagged.
  CHECK_EQ(c.hole[3].yards, 294);
  CHECK(!c.hole[3].yards_suspect);
  CHECK_EQ(c.hole[13].par, 5);
  CHECK_EQ(c.hole[13].yards, 488);
  CHECK(!c.hole[13].yards_suspect);
  int flagged = 0;
  for (const GolfHole &h : c.hole) flagged += h.yards_suspect;
  CHECK_EQ(flagged, 1);
  CHECK(!t.cut.made());
  CHECK(!t.cut.projected);
  CHECK_EQ(t.cut.round, 2);
  CHECK_EQ(t.cut.score, 0);
  CHECK_EQ(t.round, 0);
  CHECK(t.round_state == GolfRoundState::SCHEDULED);
  CHECK(!t.round_over());
}

// A cut count counts as made only once the competition is past the cut
// round. No recorded document holds a count during the cut round, so these
// are edited: the RSM's cut (round 2, -2, 66) under each competition status.
static void test_cut_projected() {
  struct Case {
    const char *status;
    bool made;
    GolfRoundState state;
    int round;
  };
  const Case cases[] = {
      {"{\"period\":2,\"type\":{\"name\":\"STATUS_IN_PROGRESS\",\"state\":\"in\"}}", false,
       GolfRoundState::IN_PROGRESS, 2},
      {"{\"period\":1,\"type\":{\"name\":\"STATUS_PLAY_COMPLETE\",\"state\":\"post\"}}", false,
       GolfRoundState::PLAY_COMPLETE, 1},
      {"{\"period\":2,\"type\":{\"name\":\"STATUS_PLAY_COMPLETE\",\"state\":\"post\"}}", true,
       GolfRoundState::PLAY_COMPLETE, 2},
      {"{\"period\":3,\"type\":{\"name\":\"STATUS_IN_PROGRESS\",\"state\":\"in\"}}", true,
       GolfRoundState::IN_PROGRESS, 3},
      // A name not listed falls back on the state.
      {"{\"period\":2,\"type\":{\"name\":\"STATUS_SUSPENDED\",\"state\":\"in\"}}", false,
       GolfRoundState::IN_PROGRESS, 2},
      {"{\"period\":2,\"type\":{\"name\":\"STATUS_OTHER\",\"state\":\"post\"}}", true,
       GolfRoundState::PLAY_COMPLETE, 2},
      // Suspended for darkness as ESPN sent it on 2026-11-21 (state post,
      // not completed): play resumes, so the cut is still projected.
      {"{\"period\":2,\"type\":{\"name\":\"STATUS_SUSPENDED\",\"state\":\"post\",\"completed\":false}}",
       false, GolfRoundState::IN_PROGRESS, 2},
      {"{\"period\":2,\"type\":{\"name\":\"STATUS_OTHER\",\"state\":\"post\",\"completed\":false}}", false,
       GolfRoundState::IN_PROGRESS, 2},
      {"{\"period\":2,\"type\":{\"name\":\"STATUS_OTHER\",\"state\":\"post\",\"completed\":true}}", true,
       GolfRoundState::PLAY_COMPLETE, 2},
      // Round 3 under way, the usual state when the cut is read again.
      {"{\"period\":3,\"type\":{\"name\":\"STATUS_SUSPENDED\",\"state\":\"post\",\"completed\":false}}", true,
       GolfRoundState::IN_PROGRESS, 3},
      {"{}", false, GolfRoundState::UNKNOWN, 0},
  };
  for (const Case &k : cases) {
    std::string doc =
        std::string("{\"events\":[{\"tournament\":{\"cutRound\":2,\"cutScore\":-2,\"cutCount\":66},"
                    "\"competitions\":[{\"status\":") +
        k.status + "}]}]}";
    GolfTournament t;
    CHECK(parse_golf_tournament(doc.data(), doc.size(), t));
    CHECK_EQ(t.cut.made(), k.made);
    CHECK_EQ(t.cut.projected, !k.made);
    CHECK_EQ(t.cut.count, 66);
    CHECK_EQ(t.cut.score, -2);
    CHECK(t.round_state == k.state);
    CHECK_EQ(t.round, k.round);
  }
}

static void test_yards_rule() {
  CHECK(yards_fit_par(3, 300));
  CHECK(!yards_fit_par(3, 301));
  CHECK(yards_fit_par(4, 250));
  CHECK(!yards_fit_par(4, 249));
  CHECK(yards_fit_par(4, 520));
  CHECK(!yards_fit_par(4, 521));
  CHECK(yards_fit_par(5, 440));
  CHECK(!yards_fit_par(5, 439));
  CHECK(yards_fit_par(5, 700));
  CHECK(!yards_fit_par(4, 0));
  CHECK(!yards_fit_par(0, 400));
  CHECK(!yards_fit_par(6, 650));
  CHECK_EQ(typical_yards(3), 190);
  CHECK_EQ(typical_yards(4), 430);
  CHECK_EQ(typical_yards(5), 570);
  CHECK_EQ(typical_yards(0), 0);
}

// Edited documents: what ESPN could leave out or get wrong.
static void test_course_edge_cases() {
  // No courses block: the cut still reads, no courses.
  const char no_courses[] =
      "{\"events\":[{\"tournament\":{\"cutRound\":2,\"cutScore\":-2,\"cutCount\":66},"
      "\"competitions\":[{\"competitors\":[]}]}]}";
  GolfTournament t;
  CHECK(parse_golf_tournament(no_courses, sizeof(no_courses) - 1, t));
  CHECK_EQ(t.n_courses, 0);
  CHECK_EQ(t.cut.score, -2);
  CHECK_EQ(t.cut.count, 66);
  CHECK(t.cut.projected);  // no competition status, so not known to be made
  CHECK(!t.cut.made());

  // An empty courses list and no tournament.
  const char empty[] = "{\"events\":[{\"courses\":[]}]}";
  CHECK(parse_golf_tournament(empty, sizeof(empty) - 1, t));
  CHECK_EQ(t.n_courses, 0);
  CHECK(!t.cut.made());
  CHECK_EQ(t.cut.round, 0);

  // A hole with bad yards, one with none, one with a par of 7, one numbered
  // 19, and a hole listed twice.
  const char odd[] =
      "{\"events\":[{\"courses\":[{\"id\":\"1\",\"name\":\"Test\",\"shotsToPar\":36,\"holes\":["
      "{\"number\":1,\"shotsToPar\":4,\"totalYards\":180},"
      "{\"number\":2,\"shotsToPar\":5},"
      "{\"number\":3,\"shotsToPar\":7,\"totalYards\":700},"
      "{\"number\":19,\"shotsToPar\":4,\"totalYards\":400},"
      "{\"number\":4,\"shotsToPar\":3,\"totalYards\":\"long\"},"
      "{\"number\":5,\"shotsToPar\":4,\"totalYards\":400},"
      "{\"number\":5,\"shotsToPar\":4,\"totalYards\":410}]}]}]}";
  CHECK(parse_golf_tournament(odd, sizeof(odd) - 1, t));
  CHECK_EQ(t.n_courses, 1);
  const GolfCourse &c = t.courses[0];
  CHECK_EQ(c.holes, 4);  // 1, 2, 4 and 5; 3 has no usable par
  CHECK_EQ(c.yards, 0);
  CHECK(c.hole[0].yards_suspect);  // par 4, 180 yards
  CHECK_EQ(display_yards(c.hole[0]), 430);
  CHECK(c.hole[1].yards_suspect);  // par 5, no yards
  CHECK_EQ(display_yards(c.hole[1]), 570);
  CHECK_EQ(c.hole[2].par, 0);
  CHECK(c.hole[2].yards_suspect);
  CHECK_EQ(display_yards(c.hole[2]), 0);
  CHECK_EQ(c.hole[3].yards, 0);  // yards as text
  CHECK(c.hole[3].yards_suspect);
  CHECK_EQ(c.hole[4].yards, 410);  // the later entry wins
  CHECK(!c.hole[4].yards_suspect);
  for (int h = 5; h < 18; h++) CHECK_EQ(c.hole[h].par, 0);

  // A hole listed twice whose later entry has no usable par: not counted.
  const char twice[] =
      "{\"events\":[{\"courses\":[{\"id\":\"1\",\"holes\":["
      "{\"number\":1,\"shotsToPar\":4,\"totalYards\":400},"
      "{\"number\":2,\"shotsToPar\":4,\"totalYards\":400},"
      "{\"number\":2,\"shotsToPar\":9,\"totalYards\":400}]}]}]}";
  CHECK(parse_golf_tournament(twice, sizeof(twice) - 1, t));
  CHECK_EQ(t.courses[0].holes, 1);
  CHECK_EQ(t.courses[0].hole[1].par, 0);

  // Three courses, the host listed last: it takes the second place.
  const char three[] =
      "{\"events\":[{\"courses\":[{\"id\":\"a\",\"shotsToPar\":72},{\"id\":\"b\",\"shotsToPar\":71},"
      "{\"id\":\"c\",\"shotsToPar\":70,\"host\":true}]}]}";
  CHECK(parse_golf_tournament(three, sizeof(three) - 1, t));
  CHECK_EQ(t.n_courses, 2);
  CHECK(strcmp(t.courses[0].id.data(), "a") == 0);
  CHECK(strcmp(t.courses[1].id.data(), "c") == 0);
  CHECK(t.courses[1].host);
  CHECK_EQ(t.courses[1].par, 70);

  // A name longer than the array, cut at a whole character: "é" is two
  // bytes and would straddle the 47-byte limit.
  const char longname[] =
      "{\"events\":[{\"courses\":[{\"id\":\"1\",\"name\":\"" "Club de Golf de la Tr\xc3\xa8s Longue et Belles Vall\xc3\xa9"
      "e du Nord\"}]}]}";
  CHECK(parse_golf_tournament(longname, sizeof(longname) - 1, t));
  CHECK_EQ(strlen(t.courses[0].name.data()), 46);
  CHECK(strcmp(t.courses[0].name.data(), "Club de Golf de la Tr\xc3\xa8s Longue et Belles Vall") == 0);

  // A cut count with a cut score no round can have.
  const char badcut[] = "{\"events\":[{\"tournament\":{\"cutRound\":2,\"cutScore\":400,\"cutCount\":66}}]}";
  CHECK(parse_golf_tournament(badcut, sizeof(badcut) - 1, t));
  CHECK(!t.cut.made());

  // Not a leaderboard.
  const char cut_short[] = "{\"events\":[{\"courses\":[{\"id\":\"1\",\"holes\":[{\"number\":1,";
  CHECK(!parse_golf_tournament(cut_short, sizeof(cut_short) - 1, t));
  CHECK_EQ(t.n_courses, 0);
  CHECK(!parse_golf_tournament("{}", 2, t));
  CHECK(!parse_golf_tournament("{\"events\":[]}", 13, t));
  CHECK(!parse_golf_tournament(nullptr, 0, t));
}

// ---- each golfer's status ----------------------------------------------------

// Denny McCarthy, RSM round 4 from the 10th tee: thru 18, last hole the 9th.
static void test_tenth_tee_start() {
  bool ok = false;
  GolfStatus s = status(rsm(), "10054", &ok);
  CHECK(ok);
  CHECK(strcmp(s.id.data(), "10054") == 0);
  CHECK(s.state == GolfState::FINISHED);
  CHECK_EQ(s.round, 4);
  CHECK_EQ(s.start_hole, 10);
  CHECK_EQ(s.hole, 9);
  CHECK_EQ(s.thru, 18);
  CHECK_EQ(s.tee_time, 1795353960);  // 2026-11-22T13:26Z
  CHECK(!s.playoff);
  CHECK_EQ(s.place, 21);  // "T21"
  CHECK(s.tied);
  CHECK(!is_winner(s, tournament(rsm())));
}

// Nick Hardy, same round from the 1st tee.
static void test_first_tee_start() {
  GolfStatus s = status(rsm(), "10048");
  CHECK(s.state == GolfState::FINISHED);
  CHECK_EQ(s.round, 4);
  CHECK_EQ(s.start_hole, 1);
  CHECK_EQ(s.hole, 18);
  CHECK_EQ(s.thru, 18);
}

// Marco Penge in the RSM playoff: round 5, start hole 0, thru 0.
static void test_playoff() {
  GolfStatus s = status(rsm(), "4585549");
  CHECK(s.state == GolfState::FINISHED);
  CHECK(s.playoff);
  CHECK_EQ(s.round, 5);
  CHECK_EQ(s.start_hole, 0);
  CHECK_EQ(s.hole, 0);
  CHECK_EQ(s.thru, 0);
  CHECK_EQ(s.tee_time, 1795460940);  // 2026-11-23T19:09Z
  // He won the playoff: "1", not tied, and the competition is final.
  CHECK_EQ(s.place, 1);
  CHECK(!s.tied);
  CHECK(is_winner(s, tournament(rsm())));
  // The same place before the competition is final is not a win.
  GolfTournament t = tournament(rsm());
  t.round_state = GolfRoundState::PLAY_COMPLETE;
  CHECK(!is_winner(s, t));
}

// The Hero World Challenge during round 1 (recorded live, 2:01 PM CT on
// 12/3): Xander Schauffele and Tiger Woods on the course, Akshay Bhatia
// done for the day while the round goes on. One course, no cut.
static void test_live_round() {
  bool ok = false;
  GolfStatus s = status(hero(), "10140", &ok);
  CHECK(ok);
  CHECK(s.state == GolfState::IN_PROGRESS);
  CHECK_EQ(s.round, 1);
  CHECK_EQ(s.thru, 12);
  CHECK_EQ(s.hole, 12);
  CHECK_EQ(s.start_hole, 1);
  CHECK_EQ(s.tee_time, 1796318340);  // 2026-12-03T17:19Z
  CHECK(!s.playoff);
  CHECK_EQ(s.place, 4);  // "T4"
  CHECK(s.tied);

  s = status(hero(), "462");
  CHECK(s.state == GolfState::IN_PROGRESS);
  CHECK_EQ(s.thru, 13);
  CHECK_EQ(s.hole, 13);
  CHECK_EQ(s.tee_time, 1796317020);  // 2026-12-03T16:57Z
  CHECK_EQ(s.place, 20);  // "20"
  CHECK(!s.tied);

  s = status(hero(), "4419142");
  CHECK(s.state == GolfState::FINISHED);
  CHECK_EQ(s.round, 1);
  CHECK_EQ(s.thru, 18);
  CHECK_EQ(s.hole, 18);
  CHECK_EQ(s.tee_time, 1796313060);  // 2026-12-03T15:51Z

  GolfTournament t = tournament(hero(), &ok);
  CHECK(ok);
  CHECK_EQ(t.n_courses, 1);
  CHECK(strcmp(t.courses[0].name.data(), "Albany GC") == 0);
  CHECK_EQ(t.courses[0].par, 72);
  CHECK_EQ(t.courses[0].yards, 7449);
  CHECK_EQ(t.courses[0].hole[0].par, 4);
  CHECK_EQ(t.courses[0].hole[0].yards, 438);
  CHECK_EQ(t.courses[0].hole[1].par, 3);
  CHECK_EQ(t.courses[0].hole[1].yards, 193);
  CHECK_EQ(t.cut.round, 0);
  CHECK(!t.cut.made());
  CHECK_EQ(t.round, 1);
  CHECK(t.round_state == GolfRoundState::IN_PROGRESS);
  CHECK(!t.round_over());
}

// Zach Bauchou missed the cut (no thru, no tee time); Cameron Champ
// withdrew in round 1 (STATUS_CUT with "WD", no start hole).
static void test_cut_and_withdrawn() {
  GolfStatus s = status(rsm(), "10030");
  CHECK(s.state == GolfState::CUT);
  CHECK_EQ(s.round, 2);
  CHECK_EQ(s.thru, kThruUnknown);
  CHECK_EQ(s.hole, 9);
  CHECK_EQ(s.start_hole, 10);
  CHECK_EQ(s.tee_time, 0);
  CHECK(!s.playoff);
  CHECK_EQ(s.place, 0);  // "-"
  CHECK(!s.tied);

  GolfStatus w = status(rsm(), "11098");
  CHECK(w.state == GolfState::WITHDRAWN);
  CHECK_EQ(w.round, 1);
  CHECK_EQ(w.start_hole, 0);
  CHECK_EQ(w.hole, 0);
  CHECK_EQ(w.thru, kThruUnknown);
}

// The Masters: Schauffele finished, DeChambeau cut.
static void test_masters_status() {
  GolfStatus s = status(masters(), "10140");
  CHECK(s.state == GolfState::FINISHED);
  CHECK_EQ(s.round, 4);
  CHECK_EQ(s.thru, 18);
  CHECK_EQ(s.start_hole, 1);
  CHECK_EQ(s.tee_time, 1776013020);  // 2026-04-12T16:57Z
  GolfStatus d = status(masters(), "10046");
  CHECK(d.state == GolfState::CUT);
  CHECK_EQ(d.round, 2);
  CHECK_EQ(d.hole, 18);
  // "-" with isTie true: no place, so not tied either.
  CHECK_EQ(d.place, 0);
  CHECK(!d.tied);
  CHECK_EQ(s.place, 9);  // "T9"
  CHECK(s.tied);
  CHECK(!is_winner(s, tournament(masters())));
}

// James Marchesani before round 1 of the Australian Open: off the 10th tee
// at 8:55 PM UTC, thru 0.
static void test_scheduled() {
  GolfStatus s = status(aus(), "10067");
  CHECK(s.state == GolfState::SCHEDULED);
  CHECK_EQ(s.round, 1);
  CHECK_EQ(s.thru, 0);
  CHECK_EQ(s.start_hole, 10);
  CHECK_EQ(s.hole, 0);
  CHECK_EQ(s.tee_time, 1796244900);  // 2026-12-02T20:55Z
  CHECK_EQ(s.place, 0);  // "-" before round 1
}

static void test_place_text() {
  using espn::golf::detail::place_number;
  CHECK_EQ(place_number("1"), 1);
  CHECK_EQ(place_number("T21"), 21);
  CHECK_EQ(place_number("150"), 150);
  CHECK_EQ(place_number("255"), 255);
  CHECK_EQ(place_number("256"), 0);
  CHECK_EQ(place_number("-"), 0);
  CHECK_EQ(place_number("T"), 0);
  CHECK_EQ(place_number(""), 0);
  CHECK_EQ(place_number("0"), 0);
  CHECK_EQ(place_number("T0"), 0);
  CHECK_EQ(place_number("CUT"), 0);
  CHECK_EQ(place_number("12a"), 0);
  CHECK_EQ(place_number(nullptr), 0);
}

static void test_status_edge_cases() {
  GolfStatus s;
  // A golfer with no status block: found, everything unknown.
  const char no_status[] = "{\"events\":[{\"competitions\":[{\"competitors\":[{\"id\":\"7\"}]}]}]}";
  CHECK(parse_golf_status(no_status, sizeof(no_status) - 1, "7", s));
  CHECK(strcmp(s.id.data(), "7") == 0);
  CHECK(s.state == GolfState::UNKNOWN);
  CHECK_EQ(s.round, 0);
  CHECK_EQ(s.thru, kThruUnknown);
  CHECK_EQ(s.start_hole, 0);
  CHECK_EQ(s.tee_time, 0);

  // A live round as the fields would read: type.state "in", thru 7 from
  // the 10th tee (holes 10 to 16 played).
  const char live[] =
      "{\"events\":[{\"competitions\":[{\"competitors\":[{\"id\":\"8\",\"status\":{\"period\":2,"
      "\"thru\":7,\"hole\":16,\"startHole\":10,\"teeTime\":\"2026-11-20T14:14Z\",\"playoff\":false,"
      "\"displayValue\":\"-3\",\"type\":{\"name\":\"STATUS_IN_PROGRESS\",\"state\":\"in\"}}}]}]}]}";
  CHECK(parse_golf_status(live, sizeof(live) - 1, "8", s));
  CHECK(s.state == GolfState::IN_PROGRESS);
  CHECK_EQ(s.round, 2);
  CHECK_EQ(s.thru, 7);
  CHECK_EQ(s.hole, 16);
  CHECK_EQ(s.start_hole, 10);

  // Values no round can have, and a DQ.
  const char odd[] =
      "{\"events\":[{\"competitions\":[{\"competitors\":[{\"id\":\"9\",\"status\":{\"period\":9,"
      "\"thru\":19,\"hole\":0,\"startHole\":\"10\",\"teeTime\":\"tomorrow\",\"displayValue\":\"DQ\","
      "\"type\":{\"name\":\"STATUS_CUT\",\"state\":\"post\"}}}]}]}]}";
  CHECK(parse_golf_status(odd, sizeof(odd) - 1, "9", s));
  CHECK(s.state == GolfState::DISQUALIFIED);
  CHECK_EQ(s.round, 0);
  CHECK_EQ(s.thru, kThruUnknown);
  CHECK_EQ(s.hole, 0);
  CHECK_EQ(s.start_hole, 0);
  CHECK_EQ(s.tee_time, 0);

  // Not in the field, a cut-off document, no document.
  bool ok = true;
  s = status(rsm(), "123", &ok);
  CHECK(!ok);
  CHECK_EQ(s.id[0], '\0');
  // read_ok tells a golfer not in the field from a read that broke off
  // before reaching them (the RSM cut inside Penge, the first golfer).
  bool read_ok = false;
  CHECK(!parse_golf_status(rsm().data(), rsm().size(), "123", s, &read_ok));
  CHECK(read_ok);
  size_t penge = rsm().find("\"4585549\"");
  CHECK(penge != std::string::npos);
  read_ok = true;
  CHECK(!parse_golf_status(rsm().data(), penge + 40, "11098", s, &read_ok));
  CHECK(!read_ok);
  CHECK(parse_golf_status(rsm().data(), rsm().size(), "11098", s, &read_ok));
  CHECK(read_ok);
  const char cut_short[] = "{\"events\":[{\"competitions\":[{\"competitors\":[{\"id\":\"1\",\"status\":{";
  CHECK(!parse_golf_status(cut_short, sizeof(cut_short) - 1, "1", s));
  CHECK(!parse_golf_status(nullptr, 0, "1", s));
  CHECK(!parse_golf_status(rsm().data(), rsm().size(), nullptr, s));
  CHECK(!parse_golf_status("{}", 2, "1", s));
}

// The walk over the field: every golfer in ESPN's order, a stop when asked,
// and inputs that break off.
static void test_each_golfer() {
  const char *want[] = {"4585549", "10054", "10048", "10030", "11098"};
  int n = 0;
  espn::golf::detail::TextReader in{rsm().data(), rsm().data() + rsm().size()};
  bool ok = each_golf_status(in, [&](const GolfStatus &s) {
    if (n < 5) CHECK(strcmp(s.id.data(), want[n]) == 0);
    n++;
    return true;
  });
  CHECK(ok);
  CHECK_EQ(n, 5);

  n = 0;
  espn::golf::detail::TextReader again{rsm().data(), rsm().data() + rsm().size()};
  CHECK(each_golf_status(again, [&](const GolfStatus &) { return ++n < 2; }));
  CHECK_EQ(n, 2);

  auto count = [](const char *text, int *golfers) {
    espn::golf::detail::TextReader r{text, text + strlen(text)};
    *golfers = 0;
    return each_golf_status(r, [&](const GolfStatus &) {
      (*golfers)++;
      return true;
    });
  };
  int g = 0;
  CHECK(count("{\"events\":[{\"competitions\":[{\"competitors\":[]}]}]}", &g));
  CHECK_EQ(g, 0);
  CHECK(count("{\"competitors\" : [ {\"id\":\"1\"} , {\"id\":\"2\",\"status\":{\"thru\":4}} ]}", &g));
  CHECK_EQ(g, 2);
  // The word in a string, escaped, is not the key.
  CHECK(!count("{\"note\":\"no \\\"competitors\\\": [ here\"}", &g));
  CHECK(!count("{\"events\":[]}", &g));
  // Cut off after the first golfer, and inside the second.
  CHECK(!count("{\"competitors\":[{\"id\":\"1\"},", &g));
  CHECK_EQ(g, 1);
  CHECK(!count("{\"competitors\":[{\"id\":\"1\"},{\"id\":\"2\",\"sta", &g));
  CHECK_EQ(g, 1);
  // Not an object where a golfer should be.
  CHECK(!count("{\"competitors\":[{\"id\":\"1\"},7]}", &g));
  CHECK(!count("{\"competitors\":{\"id\":\"1\"}}", &g));
}

static void test_tee_time_text() {
  using espn::golf::detail::tee_time_utc;
  CHECK_EQ(tee_time_utc("2026-11-22T13:26Z"), 1795353960);
  CHECK_EQ(tee_time_utc("2026-11-22T13:26:00Z"), 1795353960);
  CHECK_EQ(tee_time_utc("2024-02-29T00:00Z"), 1709164800);
  CHECK_EQ(tee_time_utc("2026-13-01T00:00Z"), 0);
  CHECK_EQ(tee_time_utc("2026-11-22"), 0);
  CHECK_EQ(tee_time_utc(""), 0);
  CHECK_EQ(tee_time_utc(nullptr), 0);
}


// ---- the panel's course read (espn_parse.cpp) --------------------------------

// A stream that hands out at most `chunk` bytes a call, as the panel's
// reader does at a buffer's edge.
struct ChunkSource : espn::ByteSource {
  const std::string &s;
  size_t at{0};
  size_t chunk;
  ChunkSource(const std::string &str, size_t n) : s(str), chunk(n) {}
  int read() override { return at < s.size() ? (unsigned char) s[at++] : -1; }
  size_t readBytes(char *dst, size_t n) override {
    size_t k = std::min(std::min(n, chunk), s.size() - at);
    memcpy(dst, s.data() + at, k);
    at += k;
    return k;
  }
};

static bool course_read(const std::string &doc, uint32_t &id, uint8_t &n, size_t chunk = 7,
                        espn::GolfBoardCut *cut = nullptr) {
  ChunkSource src(doc, chunk);
  espn::GolfBoardCut c;
  c.tries = 3;
  const bool ok = espn::parse_golf_courses_from(src, id, n, c);
  CHECK_EQ(c.tries, 3);  // left as it was
  if (cut != nullptr)
    *cut = c;
  return ok;
}

static void test_course_read() {
  // Each recorded week's host course, typed from the documents: Seaside at
  // the RSM (with Plantation, two courses), Augusta National, Kingston
  // Heath, Albany.
  uint32_t id = 99;
  uint8_t n = 99;
  CHECK(course_read(rsm(), id, n));
  CHECK_EQ(id, 10586);
  CHECK_EQ(n, 2);
  CHECK(course_read(rsm(), id, n, 1));  // a byte at a time reads the same
  CHECK_EQ(id, 10586);
  CHECK_EQ(n, 2);
  CHECK(course_read(masters(), id, n));
  CHECK_EQ(id, 21);
  CHECK_EQ(n, 1);
  CHECK(course_read(aus(), id, n));
  CHECK_EQ(id, 11193);
  CHECK_EQ(n, 1);
  CHECK(course_read(hero(), id, n));
  CHECK_EQ(id, 10697);
  CHECK_EQ(n, 1);

  // The cut, as each leaderboard sent it: the RSM's -2 after round 2 and
  // the Masters' +4, both made; Australia before round 1 has the round but
  // no cut; the Hero World Challenge has no cut.
  espn::GolfBoardCut cut;
  CHECK(course_read(rsm(), id, n, 7, &cut));
  CHECK(cut.made && cut.round == 2 && cut.score == -2);
  CHECK(course_read(masters(), id, n, 7, &cut));
  CHECK(cut.made && cut.round == 2 && cut.score == 4);
  CHECK(course_read(aus(), id, n, 7, &cut));
  CHECK(!cut.made && cut.round == 2 && cut.score == 0);
  CHECK(course_read(hero(), id, n, 7, &cut));
  CHECK(!cut.made && cut.round == 0);
  // A count sent while round 2 is still being played is a projection, not
  // the cut
  const std::string projected =
      "{\"events\":[{\"tournament\":{\"cutRound\":2,\"cutScore\":1,\"cutCount\":70},"
      "\"competitions\":[{\"status\":{\"period\":2,\"type\":{\"name\":\"STATUS_IN_PROGRESS\","
      "\"state\":\"in\"}}}]}]}";
  CHECK(course_read(projected, id, n, 7, &cut));
  CHECK(!cut.made && cut.round == 2 && cut.score == 0);
  const std::string over =
      "{\"events\":[{\"tournament\":{\"cutRound\":2,\"cutScore\":1,\"cutCount\":70},"
      "\"competitions\":[{\"status\":{\"period\":2,\"type\":{\"name\":\"STATUS_PLAY_COMPLETE\","
      "\"state\":\"post\"}}}]}]}";
  CHECK(course_read(over, id, n, 7, &cut));
  CHECK(cut.made && cut.round == 2 && cut.score == 1);

  // The host listed second wins over the first.
  const std::string second =
      "{\"events\":[{\"courses\":[{\"id\":\"10694\",\"host\":false},{\"id\":\"10586\",\"host\":true}]}]}";
  CHECK(course_read(second, id, n));
  CHECK_EQ(id, 10586);
  CHECK_EQ(n, 2);
  // With no host flag, the first course listed.
  const std::string unflagged = "{\"events\":[{\"courses\":[{\"id\":\"37\"},{\"id\":\"38\"}]}]}";
  CHECK(course_read(unflagged, id, n));
  CHECK_EQ(id, 37);
  CHECK_EQ(n, 2);
  // An event with no courses reads, with no course.
  const std::string none = "{\"events\":[{\"name\":\"Team Cup\"}]}";
  id = 99;
  n = 99;
  CHECK(course_read(none, id, n));
  CHECK_EQ(id, 0);
  CHECK_EQ(n, 0);
  // Ids that aren't a 32-bit number give no course, the course still counts.
  for (const char *bad : {"abc", "12a", "", "4294967296", "-1"}) {
    const std::string doc = std::string("{\"events\":[{\"courses\":[{\"id\":\"") + bad + "\",\"host\":true}]}]}";
    id = 99;
    CHECK(course_read(doc, id, n));
    CHECK_EQ(id, 0);
    CHECK_EQ(n, 1);
  }
  const std::string top = "{\"events\":[{\"courses\":[{\"id\":\"4294967295\",\"host\":true}]}]}";
  CHECK(course_read(top, id, n));
  CHECK_EQ(id, 4294967295u);

  // A document cut off part way, one with no event, and nothing at all.
  id = 99;
  n = 99;
  CHECK(!course_read(rsm().substr(0, rsm().size() / 2), id, n));
  CHECK_EQ(id, 0);
  CHECK_EQ(n, 0);
  CHECK(!course_read("{\"events\":[]}", id, n));
  CHECK(!course_read("{}", id, n));
  CHECK(!course_read("", id, n));
  CHECK(!course_read("<html>Service Unavailable</html>", id, n));

  // The URL each tour's read goes to, the form ESPN answered with the Hero
  // World Challenge's courses on 2026-12-07.
  CHECK(espn::golf_leaderboard_url(espn::League::PGA, 401850982) ==
        "https://site.api.espn.com/apis/site/v2/sports/golf/leaderboard?league=pga&event=401850982");
  CHECK(espn::golf_leaderboard_url(espn::League::LPGA, 401835175) ==
        "https://site.api.espn.com/apis/site/v2/sports/golf/leaderboard?league=lpga&event=401835175");
  CHECK(espn::golf_leaderboard_url(espn::League::EUR, 401822708) ==
        "https://site.api.espn.com/apis/site/v2/sports/golf/leaderboard?league=eur&event=401822708");
}

int main() {
  if (rsm().empty() || masters().empty() || aus().empty()) {
    printf("FAIL: fixtures/golf_lb_*.json not found (run from tests/)\n");
    return 1;
  }
  test_rsm_courses();
  test_rsm_cut();
  test_cut_projected();
  test_masters_course();
  test_bad_yards_flagged();
  test_yards_rule();
  test_course_edge_cases();
  test_course_read();
  test_tenth_tee_start();
  test_first_tee_start();
  test_playoff();
  test_cut_and_withdrawn();
  test_live_round();
  test_masters_status();
  test_scheduled();
  test_place_text();
  test_status_edge_cases();
  test_each_golfer();
  test_tee_time_text();
  printf("test_golf_leaderboard: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
