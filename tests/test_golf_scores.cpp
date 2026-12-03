// Host tests for golf_scores.h on golfers cut from recorded ESPN golf
// scoreboards (tests/fixtures/golf_competitors.json). Every expected value
// below was typed by hand from that document. Build with `make` in tests/.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "ArduinoJson.h"
#include "golf_scores.h"
#include "golf_test_doc.h"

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

static void check_round(const GolfCompetitor &g, int round, const int (&want)[18], int line) {
  for (int h = 0; h < 18; h++) {
    checks++;
    if (g.strokes[round - 1][h] != want[h]) {
      failures++;
      printf("FAIL line %d: round %d hole %d: %d, want %d\n", line, round, h + 1, g.strokes[round - 1][h], want[h]);
    }
  }
}

static const std::string &doc() {
  static const std::string d = read_file("fixtures/golf_competitors.json");
  return d;
}

static GolfCompetitor find(const char *id, bool *found = nullptr) {
  GolfCompetitor g;
  bool ok = golf_test::find_golfer(doc().data(), doc().size(), id, g);
  if (found) *found = ok;
  return g;
}

// Marco Penge, winner of the 2026 RSM Classic: four rounds, round 1 from the
// 10th tee. The document also has a round 5 ("-") and a period 402 entry.
static void test_penge_final() {
  bool ok = false;
  GolfCompetitor g = find("4585549", &ok);
  CHECK(ok);
  CHECK(strcmp(g.id.data(), "4585549") == 0);
  CHECK(strcmp(g.country.data(), "eng") == 0);
  CHECK_EQ(g.round_to_par[0], -4);
  CHECK_EQ(g.round_to_par[1], -5);
  CHECK_EQ(g.round_to_par[2], -2);
  CHECK_EQ(g.round_to_par[3], -5);
  const int r1[18] = {4, 3, 3, 4, 4, 4, 2, 4, 4, 4, 3, 4, 4, 5, 4, 3, 5, 4};
  const int r2[18] = {3, 3, 3, 4, 3, 3, 4, 4, 4, 4, 5, 3, 4, 4, 5, 4, 2, 3};
  const int r3[18] = {4, 4, 3, 4, 4, 3, 5, 4, 4, 5, 3, 3, 4, 4, 4, 4, 3, 3};
  const int r4[18] = {4, 4, 3, 4, 4, 4, 4, 3, 4, 4, 3, 3, 4, 3, 4, 4, 3, 3};
  check_round(g, 1, r1, __LINE__);
  check_round(g, 2, r2, __LINE__);
  check_round(g, 3, r3, __LINE__);
  check_round(g, 4, r4, __LINE__);
  CHECK_EQ(g.current_round, 4);
  CHECK_EQ(g.thru, 18);
}

// Ben James, 2026 World Wide Technology Championship, round 2 in progress
// from the 10th tee: holes 10 to 18 played, 1 to 9 not yet.
static void test_tenth_tee_in_progress() {
  bool ok = false;
  GolfCompetitor g = find("5077389", &ok);
  CHECK(ok);
  CHECK(strcmp(g.country.data(), "usa") == 0);
  CHECK_EQ(g.round_to_par[0], -7);
  CHECK_EQ(g.round_to_par[1], -4);
  CHECK_EQ(g.round_to_par[2], kNotPlayed);
  CHECK_EQ(g.round_to_par[3], kNotPlayed);
  const int r2[18] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 3, 4, 4, 4, 4, 3, 3, 4};
  check_round(g, 2, r2, __LINE__);
  CHECK_EQ(g.current_round, 2);
  CHECK_EQ(g.thru, 9);
}

// Beau Hossler, same event: round 2 from the 1st tee, even par through 13,
// a 7 on the 6th.
static void test_even_round_in_progress() {
  GolfCompetitor g = find("6011");
  CHECK_EQ(g.round_to_par[0], -6);
  CHECK_EQ(g.round_to_par[1], 0);
  const int r1[18] = {5, 3, 3, 4, 4, 4, 4, 4, 3, 4, 3, 4, 3, 4, 3, 3, 4, 4};
  const int r2[18] = {4, 2, 4, 4, 4, 7, 4, 4, 3, 4, 3, 4, 4, 0, 0, 0, 0, 0};
  check_round(g, 1, r1, __LINE__);
  check_round(g, 2, r2, __LINE__);
  CHECK_EQ(g.current_round, 2);
  CHECK_EQ(g.thru, 13);
}

// Jeeno Thitikul, LPGA CME Group Tour Championship: ESPN sends each round's
// to-par but no holes.
static void test_rounds_without_holes() {
  GolfCompetitor g = find("10982");
  CHECK(strcmp(g.country.data(), "tha") == 0);
  CHECK_EQ(g.round_to_par[0], -7);
  CHECK_EQ(g.round_to_par[1], -5);
  CHECK_EQ(g.round_to_par[2], -5);
  CHECK_EQ(g.round_to_par[3], -7);
  const int none[18] = {0};
  for (int r = 1; r <= 4; r++) check_round(g, r, none, __LINE__);
  CHECK_EQ(g.current_round, 0);
  CHECK_EQ(g.thru, 0);
}

// Peter Lonard, DP World Australian Open before it starts: rounds with no
// displayValue at all.
static void test_scheduled() {
  bool ok = false;
  GolfCompetitor g = find("277", &ok);
  CHECK(ok);
  CHECK(strcmp(g.country.data(), "aus") == 0);
  for (int r = 0; r < 4; r++) CHECK_EQ(g.round_to_par[r], kNotPlayed);
  CHECK_EQ(g.thru, 0);
}

// An edited copy of Penge with `linescores: []`, as LPGA and DP World send.
static void test_empty_linescores() {
  bool ok = false;
  GolfCompetitor g = find("900001", &ok);
  CHECK(ok);
  CHECK(strcmp(g.country.data(), "eng") == 0);
  for (int r = 0; r < 4; r++) CHECK_EQ(g.round_to_par[r], kNotPlayed);
  const int none[18] = {0};
  for (int r = 1; r <= 4; r++) check_round(g, r, none, __LINE__);
  CHECK_EQ(g.current_round, 0);
  CHECK_EQ(g.thru, 0);
}

// An edited copy of Penge with no athlete.flag: the scores still parse.
static void test_missing_flag() {
  bool ok = false;
  GolfCompetitor g = find("900002", &ok);
  CHECK(ok);
  CHECK_EQ(g.country[0], '\0');
  CHECK_EQ(g.round_to_par[3], -5);
  CHECK_EQ(g.strokes[0][6], 2);  // round 1, hole 7
  CHECK_EQ(g.thru, 18);
}

static void test_not_found_and_bad_input() {
  using golf_test::find_golfer;
  bool ok = true;
  GolfCompetitor g = find("123", &ok);
  CHECK(!ok);
  CHECK_EQ(g.id[0], '\0');
  GolfCompetitor h;
  const char cut[] = "{\"events\":[{\"competitions\":[{\"competitors\":[{\"id\":\"1\",\"linescores\":[{\"period\":1,";
  CHECK(!find_golfer(cut, sizeof(cut) - 1, "1", h));
  CHECK(!find_golfer(nullptr, 0, "1", h));
  const char empty[] = "{}";
  CHECK(!find_golfer(empty, 2, "1", h));
  // An empty field, as ESPN sent for the Hero World Challenge before its
  // field was set: no golfer to find, and nothing breaks.
  const char no_field[] = "{\"events\":[{\"competitions\":[{\"competitors\":[]}]}]}";
  CHECK(!find_golfer(no_field, sizeof(no_field) - 1, "1", h));
  // A golfer with no id is not a golfer.
  JsonDocument d;
  deserializeJson(d, "{\"athlete\":{\"flag\":{\"href\":\"x/eng.png\"}},\"linescores\":[]}");
  CHECK(!parse_golf_competitor(d.as<JsonObjectConst>(), h));
  CHECK_EQ(h.country[0], '\0');
}

// The filter helper only adds keys, so it can go into a golfer filter that
// already keeps other fields, including an empty object for each hole (a
// read that only counts holes keeps them that way).
static void test_filter_into_existing() {
  JsonDocument filter;
  JsonObject f = filter.to<JsonObject>();
  f["score"] = true;
  f["athlete"]["displayName"] = true;
  JsonObject ls = f["linescores"].add<JsonObject>();
  ls["period"] = true;
  ls["linescores"].add<JsonObject>();
  fill_golf_competitor_filter(f);
  CHECK(f["score"] == true);
  CHECK(f["athlete"]["displayName"] == true);
  CHECK(f["athlete"]["flag"]["href"] == true);
  CHECK_EQ(f["linescores"].size(), 1);
  CHECK(f["linescores"][0]["displayValue"] == true);
  CHECK_EQ(f["linescores"][0]["linescores"].size(), 1);
  CHECK(f["linescores"][0]["linescores"][0]["value"] == true);

  // Michael Thorbjornsen at the 2026 RSM Classic final, the biggest golfer
  // in that document (7,705 B), exactly as ESPN sent him: through that
  // filter he keeps the fields read here and loses his statistics.
  std::string one = read_file("fixtures/golf_competitor_rsm_raw.json");
  CHECK(!one.empty());
  JsonDocument golfer;
  CHECK(!deserializeJson(golfer, one, DeserializationOption::Filter(filter)));
  CHECK(golfer["statistics"].isNull());
  CHECK(golfer["athlete"]["displayName"] == "Michael Thorbjornsen");
  GolfCompetitor g;
  CHECK(parse_golf_competitor(golfer.as<JsonObjectConst>(), g));
  CHECK(strcmp(g.id.data(), "4425904") == 0);
  CHECK(strcmp(g.country.data(), "usa") == 0);
  CHECK_EQ(g.round_to_par[0], -6);
  CHECK_EQ(g.round_to_par[1], -3);
  CHECK_EQ(g.round_to_par[2], -4);
  CHECK_EQ(g.round_to_par[3], -3);
  // Round 2 from the 10th tee: 4, 3, 5, 4 on 10 to 13, then 4, 4, 3, 5 on 1 to 4.
  CHECK_EQ(g.strokes[1][9], 4);
  CHECK_EQ(g.strokes[1][10], 3);
  CHECK_EQ(g.strokes[1][11], 5);
  CHECK_EQ(g.strokes[1][12], 4);
  CHECK_EQ(g.strokes[1][0], 4);
  CHECK_EQ(g.strokes[1][1], 4);
  CHECK_EQ(g.strokes[1][2], 3);
  CHECK_EQ(g.strokes[1][3], 5);
  CHECK_EQ(g.strokes[3][16], 2);  // round 4, the 17th
  CHECK_EQ(g.current_round, 4);
  CHECK_EQ(g.thru, 18);
  // Each hole's par from strokes minus ESPN's to-par for the hole. Round 1
  // was on the Seaside course (par 70), round 2 on Plantation (par 72): the
  // 4th, 6th, 7th, 8th, 15th and 18th differ. Pars worked out from the
  // recording's own scoreType values by a separate script.
  CHECK(f["linescores"][0]["linescores"][0]["scoreType"]["displayValue"] == true);
  const int seaside[18] = {4, 4, 3, 4, 4, 3, 5, 4, 4, 4, 4, 3, 4, 4, 5, 4, 3, 4};
  const int plantation[18] = {4, 4, 3, 5, 4, 4, 3, 5, 4, 4, 3, 4, 4, 5, 4, 3, 4, 5};
  int sum1 = 0, sum2 = 0;
  for (int h = 0; h < 18; h++) {
    CHECK_EQ(hole_par(g, 0, h), seaside[h]);
    CHECK_EQ(hole_par(g, 1, h), plantation[h]);
    CHECK_EQ(hole_par(g, 3, h), seaside[h]);
    sum1 += hole_par(g, 0, h);
    sum2 += hole_par(g, 1, h);
  }
  CHECK_EQ(sum1, 70);
  CHECK_EQ(sum2, 72);

  // A filter that already keeps every hole field whole (`true`) keeps them
  // all: the helper doesn't cut it down to period and value.
  JsonDocument whole_holes;
  JsonObject w = whole_holes.to<JsonObject>();
  w["linescores"].to<JsonArray>().add<JsonObject>()["linescores"] = true;
  fill_golf_competitor_filter(w);
  CHECK(w["linescores"][0]["linescores"] == true);
  CHECK(w["linescores"][0]["displayValue"] == true);
  JsonDocument kept;
  CHECK(!deserializeJson(kept, one, DeserializationOption::Filter(whole_holes)));
  CHECK(kept["linescores"][0]["linescores"][0]["scoreType"]["displayValue"] == "E");
  CHECK(parse_golf_competitor(kept.as<JsonObjectConst>(), g));
  CHECK_EQ(g.thru, 18);

  // The same with the whole rounds list kept.
  JsonDocument whole_rounds;
  JsonObject wr = whole_rounds.to<JsonObject>();
  wr["linescores"] = true;
  fill_golf_competitor_filter(wr);
  CHECK(wr["linescores"] == true);
  CHECK(wr["id"] == true);
}

// Places after each round over the whole RSM Classic field (147 golfers,
// fixtures/golf_rsm_field.json). Expected places were counted from the
// recorded document by a separate Python script, not by this code: 1 +
// golfers with a lower total, among golfers with every round so far.
static void check_place(const GolfField &f, const GolfCompetitor &g, int round, int place, bool tied, int line) {
  GolfPlace p = f.place_after(g, round);
  checks++;
  if (p.place != place || p.tied != tied) {
    failures++;
    printf("FAIL line %d: %s after round %d: %s%d, want %s%d\n", line, g.id.data(), round, p.tied ? "T" : "",
           p.place, tied ? "T" : "", place);
  }
}

static void test_field_places() {
  std::string json = read_file("fixtures/golf_rsm_field.json");
  CHECK(!json.empty());
  static GolfField field;  // 1,282 B; static like the panel's, off the stack
  field.clear();
  CHECK(golf_test::each_golfer(json.data(), json.size(), [](const GolfCompetitor &g) { return field.add(g); }));
  CHECK_EQ(field.size(), 147);
  CHECK_EQ(sizeof(GolfField), 1282);
  GolfCompetitor g;

  CHECK(golf_test::find_golfer(json.data(), json.size(), "4585549", g));  // Marco Penge, won the playoff
  CHECK_EQ(total_after(g, 1), -4);
  CHECK_EQ(total_after(g, 2), -9);
  CHECK_EQ(total_after(g, 3), -11);
  CHECK_EQ(total_after(g, 4), -16);
  check_place(field, g, 1, 17, true, __LINE__);
  check_place(field, g, 2, 1, true, __LINE__);
  check_place(field, g, 3, 4, true, __LINE__);
  check_place(field, g, 4, 1, true, __LINE__);

  CHECK(golf_test::find_golfer(json.data(), json.size(), "11253", g));  // Rasmus Hojgaard
  check_place(field, g, 1, 17, true, __LINE__);
  check_place(field, g, 2, 4, true, __LINE__);
  check_place(field, g, 3, 1, true, __LINE__);
  check_place(field, g, 4, 5, true, __LINE__);

  CHECK(golf_test::find_golfer(json.data(), json.size(), "11101", g));  // Max Greyserman: 3rd alone after round 3
  check_place(field, g, 1, 2, true, __LINE__);
  check_place(field, g, 2, 10, true, __LINE__);
  check_place(field, g, 3, 3, false, __LINE__);
  check_place(field, g, 4, 1, true, __LINE__);

  CHECK(golf_test::find_golfer(json.data(), json.size(), "10030", g));  // Zach Bauchou, missed the cut
  check_place(field, g, 1, 90, true, __LINE__);
  check_place(field, g, 2, 76, true, __LINE__);
  check_place(field, g, 3, 0, false, __LINE__);
  CHECK_EQ(total_after(g, 3), kNoTotal);

  CHECK(golf_test::find_golfer(json.data(), json.size(), "11098", g));  // Cameron Champ, withdrew: round 1 only
  check_place(field, g, 1, 142, true, __LINE__);
  check_place(field, g, 2, 0, false, __LINE__);

  // A round still being played has no total yet: Hossler is even through 13
  // in round 2 (golf_competitors.json), so he has a place after round 1
  // but none after round 2 until his 18th hole is in.
  GolfCompetitor hossler = find("6011");
  CHECK_EQ(total_after(hossler, 1), -6);
  CHECK_EQ(total_after(hossler, 2), kNoTotal);
  GolfField live;
  CHECK(live.add(hossler));
  CHECK(golf_test::find_golfer(json.data(), json.size(), "4585549", g));
  CHECK(live.add(g));
  check_place(live, hossler, 1, 1, false, __LINE__);  // -6 against Penge's -4
  check_place(live, hossler, 2, 0, false, __LINE__);
  check_place(live, g, 2, 1, false, __LINE__);  // Penge alone has a round 2 total
  CHECK(golf_test::find_golfer(json.data(), json.size(), "11098", g));

  // Rounds outside 1 to 4 have no total.
  CHECK_EQ(total_after(g, 0), kNoTotal);
  CHECK_EQ(total_after(g, 5), kNoTotal);
  check_place(field, g, 5, 0, false, __LINE__);

  // A full field takes no more golfers.
  GolfField full;
  for (int i = 0; i < GolfField::kFieldMax; i++) CHECK(full.add(g));
  CHECK(!full.add(g));
  CHECK_EQ(full.size(), GolfField::kFieldMax);
  full.clear();
  CHECK_EQ(full.size(), 0);
}

// Values ESPN could send that a round can't hold.
// A hole's par needs ESPN's to-par for it: none for a hole sent without
// scoreType, past +3 ("OTHER"), or one that would make a par outside 3 to 5.
static void test_hole_par_unknown() {
  const char *json =
      "{\"id\":\"1\",\"linescores\":[{\"period\":1,\"displayValue\":\"+5\",\"linescores\":["
      "{\"period\":1,\"value\":4.0,\"scoreType\":{\"displayValue\":\"E\"}},"
      "{\"period\":2,\"value\":8.0,\"scoreType\":{\"displayValue\":\"OTHER\"}},"
      "{\"period\":3,\"value\":5.0},"
      "{\"period\":4,\"value\":1.0,\"scoreType\":{\"displayValue\":\"-1\"}},"
      "{\"period\":5,\"value\":3.0,\"scoreType\":{\"displayValue\":\"-2\"}},"
      "{\"period\":6,\"value\":2.0,\"scoreType\":{\"displayValue\":\"-1\"}}]}]}";
  JsonDocument doc;
  CHECK(!deserializeJson(doc, json));
  GolfCompetitor g;
  CHECK(parse_golf_competitor(doc.as<JsonObjectConst>(), g));
  CHECK_EQ(hole_par(g, 0, 0), 4);
  CHECK_EQ(hole_par(g, 0, 1), 0);  // OTHER
  CHECK_EQ(hole_par(g, 0, 2), 0);  // no scoreType
  CHECK_EQ(hole_par(g, 0, 3), 0);  // would be par 2
  CHECK_EQ(hole_par(g, 0, 4), 5);  // an eagle on a par 5
  CHECK_EQ(hole_par(g, 0, 5), 3);
  CHECK_EQ(hole_par(g, 0, 6), 0);  // not played
  CHECK_EQ(hole_par(g, 1, 0), 0);
  CHECK_EQ(g.thru, 6);
}

static void test_to_par_text() {
  using espn::golf::detail::to_par_value;
  CHECK_EQ(to_par_value("E"), 0);
  CHECK_EQ(to_par_value("-"), kNotPlayed);
  CHECK_EQ(to_par_value(""), kNotPlayed);
  CHECK_EQ(to_par_value(nullptr), kNotPlayed);
  CHECK_EQ(to_par_value("+12"), 12);
  CHECK_EQ(to_par_value("-13"), -13);
  CHECK_EQ(to_par_value("WD"), kNotPlayed);
  CHECK_EQ(to_par_value("-4x"), kNotPlayed);
  CHECK_EQ(to_par_value("+500"), kNotPlayed);
}

static void test_country_text() {
  std::array<char, 4> c;
  espn::golf::detail::country_from_flag("https://a.espncdn.com/i/teamlogos/countries/500/usa.png", c);
  CHECK(strcmp(c.data(), "usa") == 0);
  espn::golf::detail::country_from_flag("https://a.espncdn.com/x/toolong.png", c);
  CHECK_EQ(c[0], '\0');
  espn::golf::detail::country_from_flag("https://a.espncdn.com/x/", c);
  CHECK_EQ(c[0], '\0');
  espn::golf::detail::country_from_flag(nullptr, c);
  CHECK_EQ(c[0], '\0');
}

int main() {
  if (doc().empty()) {
    printf("FAIL: fixtures/golf_competitors.json not found (run from tests/)\n");
    return 1;
  }
  test_penge_final();
  test_tenth_tee_in_progress();
  test_even_round_in_progress();
  test_rounds_without_holes();
  test_scheduled();
  test_empty_linescores();
  test_missing_flag();
  test_not_found_and_bad_input();
  test_filter_into_existing();
  test_field_places();
  test_hole_par_unknown();
  test_to_par_text();
  test_country_text();
  printf("test_golf_scores: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
