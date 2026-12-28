// The board for a racing series whose feed has the order alone
// (racing_board.h), on ESPN's IndyCar documents of 2026
// (fixtures/indycar/README.md). What the board does for any series is
// test_nascar.cpp's.
#include "race_board_test.h"
#include "set_request.h"
#include "settings_doc.h"
#include "sport_turn.h"

#if LEAGUE_INDYCAR()

static F1Weekend races(const std::string &doc, int64_t now) { return races(doc, now, kIndycarSeries); }

static void test_urls() {
  char u[160];
  // The last race is 26 weeks before the next, and still asked for that long
  board_races_url(u, sizeof(u), kIndycarSeries, utc("2026-09-07T02:00Z"));
  CHECK_STR(u, "https://site.api.espn.com/apis/site/v2/sports/racing/irl/scoreboard?dates=20260903-20270326&limit=4");
  board_points_url(u, sizeof(u), kIndycarSeries);
  CHECK_STR(u, "https://site.api.espn.com/apis/v2/sports/racing/irl/standings");
  f1_url(u, sizeof(u), 1, 202703070104ULL, 202703070104ULL, 0, kIndycarSeries);
  CHECK_STR(u, "https://sports.core.api.espn.com/v2/sports/racing/leagues/irl/events/202703070104/"
               "competitions/202703070104/status");
}

static void test_names() {
  char s[kRacerMax];
  const std::map<std::string, std::string> want = {{"\xC3\x81lex Palou", "PALOU"},
                                                   {"Pato O'Ward", "O'WARD"},
                                                   {"Rinus VeeKay", "VEEKAY"},
                                                   {"Ryan Hunter-Reay", "HUNTER-REAY"},
                                                   {"Sting Ray Robb", "ROBB"},
                                                   {"Helio Castroneves", "CASTRONEVES"}};
  for (const auto &x : want) {
    board_surname(s, sizeof(s), x.first.c_str());
    CHECK_STR(s, x.second);
  }
}

// Every race of 2026 and 2027: its name on the board, a time that is set, and
// an outline of its own.
static void test_calendar() {
  const std::map<std::string, std::string> say = {
      {"Grand Prix of St. Petersburg", "ST. PETE"},
      {"Grand Prix of Phoenix", "PHOENIX"},
      {"Grand Prix of Arlington", "ARLINGTON"},
      {"Grand Prix of Alabama", "ALABAMA"},
      {"Grand Prix of Long Beach", "LONG BEACH"},
      {"Grand Prix of Indianapolis (Road Course)", "INDY GP"},
      {"Indianapolis 500", "INDY 500"},
      {"Grand Prix of Detroit", "DETROIT"},
      {"Grand Prix of Illinois", "ILLINOIS"},
      {"Grand Prix of Road America", "ROAD AMERICA"},
      {"Grand Prix of Mid-Ohio", "MID-OHIO"},
      {"Grand Prix of Nashville", "NASHVILLE"},
      {"Grand Prix of Portland", "PORTLAND"},
      {"Grand Prix of Ontario", "ONTARIO"},
      {"Grand Prix of Washington, D.C.", "WASHINGTON"},
      {"Grand Prix of Milwaukee Race 1", "MILWAUKEE 1"},
      {"Grand Prix of Milwaukee Race 2", "MILWAUKEE 2"},
      {"Grand Prix of Monterey", "MONTEREY"},
      {"Grand Prix of Kansas", "KANSAS"},
      {"Grand Prix of Barcelona", "BARCELONA"}};
  JsonDocument doc;
  CHECK(!deserializeJson(doc, slurp("fixtures/indycar/races_two_seasons.json")));
  std::map<const void *, std::string> of;  // the outline, and the first race on it
  int n = 0;
  for (JsonObjectConst e : doc["events"].as<JsonArrayConst>()) {
    n++;
    const std::string name = e["name"] | "";
    const auto want = say.find(name);
    CHECK(want != say.end());
    if (want == say.end())
      continue;
    char board[kF1NameMax];
    board_race_name(board, sizeof(board), name.c_str(), kIndycarSeries);
    CHECK_STR(board, want->second);
    CHECK(!board_no_time(utc(e["competitions"][0]["date"] | "")));
    const RaceTrack &t = race_track(kIndycarTracks, board);
    CHECK(t.word[0] != '\0');
    const auto seen = of.emplace(t.pt, want->second).first;
    CHECK(seen->second == want->second || !strncmp(board, "MILWAUKEE", 9));
  }
  CHECK_EQ(n, 36);
  CHECK_EQ(race_track(kIndycarTracks, "NOWHERE").word, std::string());
}

// The scoreboard by date: which race the page follows as time goes by.
static void test_races() {
  // September: the last race's result, then the next one six months on
  F1Weekend w = races(slurp("fixtures/indycar/races_off_season.json"), utc("2026-09-06T23:00Z"));
  CHECK_EQ((int) w.ns, 3);
  CHECK_STR(w.name, "MONTEREY");
  CHECK_EQ(f1_active(w, utc("2026-09-06T23:00Z")), 0);
  CHECK_EQ(f1_active(w, utc("2026-09-06T23:30Z")), -1);
  w = races(slurp("fixtures/indycar/races_off_season.json"), utc("2026-12-23T18:00Z"));
  CHECK_STR(w.name, "ST. PETE");
  CHECK_EQ(f1_next_session(w, utc("2026-12-23T18:00Z")), 1);
  CHECK_EQ(w.s[1].start, utc("2027-03-07T17:00Z"));
  CHECK(f1_timed(w.s[1]));
  // Rained out, it is looked for until Thursday
  CHECK_EQ(f1_watch_every(w, utc("2027-03-11T16:50Z")), kF1WeekendMs);
  CHECK_EQ(f1_watch_every(w, utc("2027-03-11T17:00Z")), kF1WatchMaxMs);

  // Two races in two days on one track
  std::string doc = slurp("fixtures/indycar/races_milwaukee_2026.json");
  w = races(doc, utc("2026-08-29T19:00Z"));
  CHECK_STR(w.name, "MILWAUKEE 1");
  CHECK_STR(name_of(w, 5632), "PALOU");
  w = races(doc, utc("2026-08-30T17:00Z"));
  CHECK_STR(w.name, "MILWAUKEE 2");
  CHECK_EQ(f1_active(w, utc("2026-08-30T17:00Z")), 1);
}

static void test_order() {
  const int64_t after = utc("2026-05-24T20:30Z");
  const F1Weekend w = races(slurp("fixtures/indycar/races_indy_500_2026.json"), after);
  CHECK_EQ(f1_active(w, after), 0);
  CHECK_STR(w.name, "INDY 500");
  const F1Order o = order(slurp("fixtures/indycar/order_indy_500_2026.json"));
  CHECK_EQ((int) o.n, 33);
  F1Race r;
  f1_begin(r, 202605240106ULL, F1Kind::RACE);
  F1Status st;
  st.lap = 200;
  st.state = F1State::POST;
  f1_apply_round(r, st, o, &w, 1000, 0);
  const char *want[6] = {"ROSENQVIST", "MALUKAS", "MCLAUGHLIN", "O'WARD", "ARMSTRONG", "VEEKAY"};
  const char *nums[6] = {"60", "12", "3", "5", "66", "76"};
  for (int i = 0; i < 6; i++) {
    CHECK_STR(r.car[i].code, want[i]);
    CHECK_STR(r.car[i].num, nums[i]);
  }
  CHECK(r.car[0].make == RaceMake::HONDA && r.car[1].make == RaceMake::CHEVROLET);
  // The 06 and the 6 ran in one race, and every car in it is in the list
  std::map<std::string, std::string> who;
  for (uint8_t i = 0; i < r.n; i++) {
    CHECK_EQ((int) r.car[i].order, i + 1);
    who[r.car[i].num] = r.car[i].code;
    bool listed = false;
    for (const PaintRow &p : kIndycarPaint)
      listed = listed || p.num == car_key(r.car[i].num);
    CHECK(listed);
  }
  CHECK_EQ(who.size(), (size_t) 33);
  CHECK_STR(who["06"], "CASTRONEVES");
  CHECK_STR(who["6"], "SIEGEL");
}

// Each car once in the list. A car not in it wears its engine's colors.
static void test_paint() {
  auto paint = [](const char *num, RaceMake make) {
    return car_paint(kIndycarSeries.paint, kIndycarSeries.paints, num, make).body;
  };
  std::map<int, int> n;
  for (const PaintRow &p : kIndycarPaint)
    CHECK_EQ(++n[p.num], 1);
  CHECK(paint("06", RaceMake::HONDA) != paint("6", RaceMake::HONDA));
  CHECK(paint("98", RaceMake::HONDA) != paint("98", RaceMake::CHEVROLET));
}

static void test_points() {
  BoardPoints p = points("fixtures/indycar/points_2026.json", 5632);
  CHECK_EQ(p.season, 2026);
  CHECK_EQ((int) p.n, 12);
  CHECK_STR(p.row[0].name, "PALOU");
  CHECK_EQ(p.row[0].points, 631);
}

// The driver followed, and the Scoreboard's turn beside the other series.
static void test_follow() {
  SetOp op;
  CHECK(parse_set("indycardriver", "5632:\xC3\x81lex Palou", op, 8) && op.kind == SetKind::INDYCAR_DRIVER);
  CHECK(!parse_set("indycardriver", "PAL", op, 8));
  JsonDocument state, backup;
  state["livesp"] = "f1,indycar";
  state["indycardriver"] = "5632:\xC3\x81lex Palou";
  settings_from_state(state.as<JsonObjectConst>(), 0, -1, -1, backup);
  CHECK_STR(backup["livesp"] | "", "f1,indycar");
  SettingsImport in;
  CHECK(parse_settings(backup.as<JsonVariantConst>(), SettingsTarget{}, in) && in.skipped.empty());
  int back = 0;
  for (const SetOp &o : in.ops)
    back += (o.kind == SetKind::INDYCAR_DRIVER && o.text == "5632:\xC3\x81lex Palou") || o.kind == SetKind::LIVESP;
  CHECK_EQ(back, 2);
  CHECK_EQ((int) live_sports_from_keys("indycar,f1"), kLiveIndycar | kLiveF1);

  CHECK(board_at(SportUp::INDYCAR) == kBoards - 1 && kBoardSeries[kBoards - 1] == &kIndycarSeries);
  CHECK(board_at(SportUp::F1) == -1 && board_at(SportUp::GAMES) == -1);
  CHECK(sport_want(SportUp::NONE, false, true, false, SportUp::INDYCAR) == SportUp::INDYCAR);
  CHECK(sport_want(SportUp::NONE, true, true, false, SportUp::INDYCAR) == SportUp::F1);
  CHECK_EQ((int) sport_page_of(SportUp::INDYCAR), 1);
#if LEAGUE_NASCAR()
  CHECK(kBoards == 2 && board_at(SportUp::NASCAR) == 0);
  // One hands the page to the other
  CHECK(sport_want(SportUp::NASCAR, true, true, false, SportUp::INDYCAR) == SportUp::INDYCAR);
  CHECK(sport_want(SportUp::NASCAR, true, true, true, SportUp::INDYCAR) == SportUp::UFC);
  CHECK(sport_want(SportUp::INDYCAR, false, false, false, SportUp::NASCAR) == SportUp::NASCAR);
  char keys[kLiveSportsText];
  live_sports_keys(kLiveSportsAll, keys);
  CHECK_STR(keys, "f1,golf,ufc,nascar,indycar");
#endif
}

// The 2026 Indianapolis 500, Castroneves dropping from the middle to 25th.
static const RaceCase kIndy500{kIndycarSeries,
                               "fixtures/indycar/indy_500_tape.jsonl.z",
                               31,
                               utc("2026-05-24T15:00Z"),
                               3300,
                               3600 + 5 * 3600 + 400,
                               33,
                               13,
                               33,
                               "CASTRONEVES",
                               "ROSENQVIST",
                               "fixtures/indycar/points_2026.json",
                               "fixtures/indycar/races_off_season.json",
                               "fixtures/indycar/order_monterey_2026.json",
                               utc("2026-09-06T18:28Z"),
                               "ROAD AMERICA",
                               "PALOU",
                               "631",
                               5632,
                               33,
                               "30"};

int main() {
  test_urls();
  test_names();
  test_calendar();
  test_races();
  test_order();
  test_paint();
  test_points();
  test_follow();
  test_clock();
  test_replay(kIndy500);
  test_screens(kIndy500);
  test_show(kIndy500);
  printf("test_indycar: %d checks, %d failures\n", checks, failures);
  return failures != 0;
}

#else

int main() {
  printf("test_indycar: IndyCar is off in this build\n");
  return 0;
}

#endif  // LEAGUE_INDYCAR()
