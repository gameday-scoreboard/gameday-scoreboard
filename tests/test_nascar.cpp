// The board for a racing series whose feed has the order alone
// (racing_board.h), on NASCAR documents recorded in October to December 2026
// (fixtures/nascar/README.md), the Talladega race replayed from them.
#include "race_board_test.h"
#include "health.h"
#include "set_request.h"
#include "settings_doc.h"
#include "sport_turn.h"

#if LEAGUE_NASCAR()

static F1Weekend races(const std::string &doc, int64_t now) { return races(doc, now, kNascarSeries); }

static void test_urls() {
  char u[160];
  board_races_url(u, sizeof(u), kNascarSeries, utc("2026-12-23T18:00Z"));
  CHECK_STR(u, "https://site.api.espn.com/apis/site/v2/sports/racing/nascar-premier/scoreboard"
               "?dates=20261219-20270412&limit=4");
  // A night race is still in it hours after midnight UTC
  board_races_url(u, sizeof(u), kNascarSeries, utc("2027-02-19T04:30Z"));
  CHECK(strstr(u, "dates=20270215-") != nullptr);
  // So is one that rain stopped, days later: ESPN has it under the day it was
  // due in New York, as Texas 2020, begun on Sunday, October 25 and ended on
  // the Wednesday night
  board_races_url(u, sizeof(u), kNascarSeries, utc("2020-10-29T01:00Z"));
  CHECK(strstr(u, "dates=20201025-") != nullptr);
  board_points_url(u, sizeof(u), kNascarSeries);
  CHECK_STR(u, "https://site.api.espn.com/apis/v2/sports/racing/nascar-premier/standings");
  f1_url(u, sizeof(u), 1, 202702210001ULL, 202702210001ULL, 0, kNascarSeries);
  CHECK_STR(u, "https://sports.core.api.espn.com/v2/sports/racing/leagues/nascar-premier/events/202702210001/"
               "competitions/202702210001/status");
}

static void test_names() {
  char s[kRacerMax];
  const std::map<std::string, std::string> want = {{"Ricky Stenhouse Jr.", "STENHOUSE"},
                                                   {"Shane van Gisbergen", "VAN GISBERGEN"},
                                                   {"John Hunter Nemechek", "NEMECHEK"},
                                                   {"AJ Allmendinger", "ALLMENDINGER"},
                                                   {"Daniel Su\xC3\xA1rez", "SUAREZ"},
                                                   {"Corey LaJoie", "LAJOIE"},
                                                   {"B.J. McLeod", "MCLEOD"},
                                                   {"Cher", "CHER"},
                                                   {"", ""}};
  for (const auto &x : want) {
    board_surname(s, sizeof(s), x.first.c_str());
    CHECK_STR(s, x.second);
  }
  board_name(s, sizeof(s), "Zane Smith", true);
  CHECK_STR(s, "Z SMITH");
  board_name(s, sizeof(s), "Zane Smith", false);
  CHECK_STR(s, "SMITH");
  board_name(s, sizeof(s), "Shane van Gisbergen", true);  // cut to what a name holds
  CHECK_STR(s, "S VAN GISBERGEN");

  char f[26];
  board_fit(f, sizeof(f), "VAN GISBERGEN", 13, 0);
  CHECK_STR(f, "VAN GISBERGEN");
  for (uint32_t ms = 0; ms < 20000; ms += 200) {
    board_fit(f, sizeof(f), "VAN GISBERGEN", 9, ms);
    CHECK_STR(f, "GISBERGEN");
    board_fit(f, sizeof(f), "KESELOWSKI", 0, ms);
    CHECK_STR(f, "");
  }
  board_fit(f, sizeof(f), "KESELOWSKI", -1, 0);
  CHECK_STR(f, "");
  // Too long for its row: held at its start for two seconds, a letter at a
  // time to its end, held there, and back
  const std::string name = "KESELOWSKI";
  int at = 0, at_start = 0, at_end = 0;
  for (uint32_t k = 0; k < 2 * 18; k++) {
    board_fit(f, sizeof(f), name.c_str(), 6, k * 400);
    const int from = (int) name.find(f);
    CHECK_EQ((int) strlen(f), 6);
    CHECK(from >= 0 && std::abs(from - at) <= 1);
    at = from;
    if (k < 9) {
      at_start += from == 0;
      at_end += from == 4;
    }
  }
  CHECK_EQ(at_start, 5);
  CHECK_EQ(at_end, 1);
  board_fit(f, sizeof(f), name.c_str(), 6, 9 * 400);
  CHECK_STR(f, "LOWSKI");
  board_fit(f, sizeof(f), name.c_str(), 6, 13 * 400 + 399);
  CHECK_STR(f, "LOWSKI");
  board_fit(f, sizeof(f), name.c_str(), 6, 14 * 400);
  CHECK_STR(f, "ELOWSK");
  board_fit(f, sizeof(f), name.c_str(), 6, 18 * 400);  // round again
  CHECK_STR(f, "KESELO");

  char n[kF1NameMax];
  const std::map<std::string, std::string> say = {
      {"Daytona 500", "DAYTONA 500"},
      {"NASCAR Cup Series at Las Vegas", "LAS VEGAS"},
      {"NASCAR Cup Series at Circuit of the Americas", "COTA"},
      {"NASCAR Cup Series at World Wide Technology Raceway", "WWT RACEWAY"},
      {"NASCAR Cup Series All Star Race", "ALL STAR RACE"},
      {"Wheatley Vodka Clash", "CLASH"},
      {"Cook Out Clash at Bowman Gray", "BOWMAN GRAY"},
      {"Duel #1", "DUEL 1"},
      {"", ""}};
  for (const auto &x : say) {
    board_race_name(n, sizeof(n), x.first.c_str(), kNascarSeries);
    CHECK_STR(n, x.second);
  }
}

// The scoreboard by date: which race the page follows as time goes by.
static void test_races() {
  // December: nothing on, the Clash next, its time known
  std::string doc = slurp("fixtures/nascar/races_off_season.json");
  F1Weekend w = races(doc, utc("2026-12-23T18:00Z"));
  CHECK_EQ((int) w.ns, 2);
  CHECK_STR(w.s[0].name, "MIAMI");
  CHECK_EQ(f1_active(w, utc("2026-12-23T18:00Z")), -1);
  CHECK_EQ(f1_next_session(w, utc("2026-12-23T18:00Z")), 1);
  CHECK_STR(w.name, "CLASH");
  CHECK_EQ(w.s[1].start, utc("2027-02-14T01:00Z"));
  CHECK(f1_timed(w.s[1]));
  // With the page down it reads four times a day until the day before
  CHECK_EQ(f1_watch_every(w, utc("2026-12-23T18:00Z")), kF1WatchMaxMs);
  CHECK_EQ(f1_watch_every(w, utc("2027-02-13T12:00Z")), kF1WeekendMs);
  // Right after the finale: its result, five hours from its start
  CHECK_EQ(f1_active(w, utc("2026-11-09T00:30Z")), 0);
  CHECK_EQ(f1_active(w, utc("2026-11-09T01:00Z")), -1);
  CHECK_EQ((int) w.nn, 40);
  CHECK_STR(name_of(w, 4351), "STENHOUSE");
  CHECK_STR(name_of(w, 5772), "VAN GISBERGEN");
  CHECK_STR(name_of(w, 4332), "A DILLON");

  // The two qualifiers in one night: the second takes over when it is near
  doc = slurp("fixtures/nascar/races_daytona_week.json");
  w = races(doc, utc("2027-02-18T23:50Z"));
  CHECK_EQ((int) w.ns, 3);
  CHECK_EQ(f1_active(w, utc("2027-02-18T23:50Z")), -1);
  CHECK_EQ(f1_active(w, utc("2027-02-18T23:58Z")), 1);
  CHECK_EQ(f1_weekend_every(w, utc("2027-02-18T23:50Z")), kF1WeekendNearMs);
  w.s[1].state = F1State::POST;
  CHECK_EQ(f1_active(w, utc("2027-02-19T00:50Z")), 1);
  CHECK_EQ(f1_active(w, utc("2027-02-19T00:58Z")), 2);
  w.s[2].state = F1State::IN;
  CHECK_EQ(f1_active(w, utc("2027-02-19T01:20Z")), 2);

  // The Daytona 500 has a time; the races after it have only a day yet
  const int64_t day = utc("2027-02-21T19:00Z");
  doc = slurp("fixtures/nascar/races_daytona_day.json");
  w = races(doc, day);
  CHECK_STR(w.name, "DAYTONA 500");
  CHECK_EQ(w.event, (RacingId) 202702210001ULL);
  CHECK(f1_timed(w.s[0]) && !f1_timed(w.s[1]));
  CHECK_STR(w.s[1].name, "ATLANTA");
  CHECK_EQ(w.s[1].start, utc("2027-02-28T17:00Z"));  // the 28th in every US time zone
  CHECK_EQ(f1_active(w, utc("2027-02-21T19:28Z")), 0);
  // A race with no time never counts as about to start
  w.s[0].state = F1State::POST;
  for (int64_t t = w.s[1].start - 86400; t < w.s[1].start + 86400; t += 600)
    CHECK_EQ(f1_active(w, t), -1);

  // A race rain stopped: over eight hours after it was due to start, its
  // result stays up an hour from then, however often it is read again
  F1Weekend was = races(doc, day), now = was;
  was.s[0].state = F1State::IN;
  now.s[0].state = F1State::POST;
  const int64_t end = was.s[0].start + 8 * 3600;
  CHECK_EQ(f1_active(now, end), -1);
  board_keep_ended(was, now, end, 60000);
  CHECK_EQ(f1_active(now, end), 0);
  F1Weekend again = now;
  again.s[0].ended_min = 0;
  board_keep_ended(now, again, end + 600, 600000);
  CHECK_EQ((int) again.s[0].ended_min, 480);
  CHECK_EQ(f1_active(again, end + kF1AfterS - 1), 0);
  CHECK_EQ(f1_active(again, end + kF1AfterS), -1);
  // A panel dark since the third hour didn't see it end: the result of a race
  // that could have been over for hours doesn't come up
  for (uint32_t ago : {kBoardSawEndMs, kBoardSawEndMs + 1, (uint32_t) (5 * 3600 * 1000)}) {
    F1Weekend dark = now;
    dark.s[0].ended_min = 0;
    board_keep_ended(was, dark, end, ago);
    CHECK_EQ(f1_active(dark, end), ago <= kBoardSawEndMs ? 0 : -1);
  }

  // The Daytona 500 rained out before its start. The page goes down four hours
  // after it, and the scoreboard is still read every ten minutes for four days,
  // so a start on Monday or Wednesday isn't missed; then only for the race a
  // week off.
  const int64_t start = w.s[0].start;
  F1Weekend wet = races(doc, day);
  for (int64_t t = start + 5 * 3600; t < start + kBoardRaceS; t += 3600) {
    CHECK_EQ(f1_active(wet, t), -1);
    CHECK_EQ(f1_watch_every(wet, t), kF1WeekendMs);
  }
  CHECK_EQ(f1_watch_every(wet, start + kBoardRaceS), kF1WatchMaxMs);
  wet.s[0].state = F1State::IN;
  CHECK_EQ(f1_active(wet, start + 25 * 3600), 0);
  // ESPN's "post" for a race that was put off isn't a finish, and the page
  // doesn't come up for it. It is looked for the same way, and is on again
  // when ESPN has it under way. One that is called off isn't there at all,
  // and the next race is.
  const std::string pre = "\"state\":\"pre\",\"name\":\"STATUS_SCHEDULED\"";
  const size_t at = doc.find(pre);
  CHECK(at != std::string::npos);
  auto status = [&](const char *name, const char *state = "post") {
    std::string d = doc;
    return d.replace(at, pre.size(), std::string("\"state\":\"") + state + "\",\"name\":\"" + name + "\"");
  };
  for (const char *state : {"pre", "post"})
    for (const char *name : {"STATUS_POSTPONED", "STATUS_SUSPENDED"}) {
      wet = races(status(name, state), start + 3600);
      CHECK_STR(wet.s[0].name, "DAYTONA 500");
      CHECK(wet.s[0].state == F1State::PRE && board_last_over(wet) == 0);
      // Suspended and still "pre" is only a late start
      const bool off = !strcmp(name, "STATUS_POSTPONED") || !strcmp(state, "post");
      CHECK_EQ(f1_active(wet, start + 3600), off ? -1 : 0);
      CHECK_EQ(f1_watch_every(wet, start + 24 * 3600), kF1WeekendMs);
    }
  wet = races(status("STATUS_IN_PROGRESS", "in"), start + 25 * 3600);
  CHECK_EQ(f1_active(wet, start + 25 * 3600), 0);
  // Its own status can say so minutes before the scoreboard is read again
  wet = races(doc, start + 3600);
  F1Race grid;
  grid.state = F1State::POST;
  CHECK(board_put_off(wet.s[0], grid));
  grid.state = F1State::PRE;
  CHECK(!board_put_off(wet.s[0], grid));
  wet = races(status("STATUS_CANCELED"), start + 3600);
  CHECK_EQ((int) wet.ns, (int) w.ns - 1);
  CHECK_STR(wet.s[0].name, "ATLANTA");
  CHECK_EQ(f1_active(wet, start + 3600), -1);
  wet = races(status("STATUS_FINAL"), start + 3600);
  CHECK(wet.s[0].state == F1State::POST);
  grid.state = F1State::POST;
  CHECK(!board_put_off(wet.s[0], grid));

  // One that began on Sunday and ends on Wednesday is on until then, and its
  // result an hour more
  was = now = races(doc, day);
  was.s[0].state = F1State::IN;
  now.s[0].state = F1State::POST;
  const int64_t wed = start + 78 * 3600;
  CHECK_EQ(f1_active(was, wed), 0);
  board_keep_ended(was, now, wed, 60000);
  CHECK_EQ(f1_active(now, wed + kF1AfterS - 60), 0);
  CHECK_EQ(f1_active(now, wed + kF1AfterS), -1);

  // A list with no race while one is on, near, late or just over is a bad
  // read; with the next one weeks off, or nothing read yet, it is the answer
  const F1Weekend none = races("{\"events\":[]}", day);
  F1Weekend held = races(doc, day);
  for (int64_t t : {start - 20 * 3600, start, start + 30 * 3600})
    CHECK(board_lost_races(held, none, t));
  CHECK(!board_lost_races(held, races(doc, day), start));
  CHECK(!board_lost_races(held, none, start - 9 * 86400));
  CHECK(!board_lost_races(F1Weekend{}, none, start));
  held.s[0].state = F1State::IN;
  CHECK(board_lost_races(held, none, wed));
  held.s[0].state = F1State::POST;
  CHECK(board_lost_races(held, none, start + 4 * 3600));
  CHECK(!board_lost_races(held, none, start + 6 * 3600));

  // Not a scoreboard, and one with no race
  for (const char *bad : {"", "{}", "[]", "{\"events\":5}", "{\"events\":[{\"id\":\"1\""}) {
    const std::string b = bad;
    StrSource s(b);
    F1Weekend x;
    CHECK(!parse_board_races_from(s, day, x, kNascarSeries) && !x.valid);
  }
  w = races("{\"events\":[]}", day);
  CHECK(w.valid && w.ns == 0 && w.nn == 0 && w.series == &kNascarSeries);
  w = races("{\"events\":[{\"name\":\"X\"},{\"name\":\"Y\",\"competitions\":[{\"id\":\"7\"}]}]}", day);
  CHECK_EQ((int) w.ns, 0);
}

// A race stopped at lap 100, over in its own status before the scoreboard has
// it so: no winner until ESPN calls it final.
static void test_stopped() {
  auto status = [](const char *doc) {
    const std::string d = doc;
    StrSource s(d);
    F1Status st;
    CHECK(parse_f1_status_from(s, st));
    board_stopped(st);
    return st;
  };
  auto lap = [&](const F1Status &st) {
    F1Race r;
    f1_begin(r, 202602150001ULL, F1Kind::RACE);
    f1_apply_round(r, st, order(slurp("fixtures/nascar/order_daytona_2026.json")), nullptr, 1000, 0);
    F1PageIn in;
    in.race = &r;
    char text[12], age[16];
    espn::detail::board_lap_text(text, age, in, BoardIn{});
    return std::string(text);
  };
  CHECK_STR(lap(status(R"({"period":100,"type":{"state":"post","name":"STATUS_SUSPENDED"}})")).c_str(), "LAP 100");
  CHECK_STR(lap(status(R"({"period":100,"type":{"state":"post","name":"STATUS_FINAL"}})")).c_str(), "FINISH");
  CHECK_STR(lap(status(R"({"period":100,"type":{"state":"post"}})")).c_str(), "FINISH");
  CHECK_STR(lap(status(R"({"period":100,"type":{"state":"in","name":"STATUS_IN_PROGRESS"}})")).c_str(), "LAP 100");
  // One put off before its start stays over, so its grid isn't drawn as a race
  CHECK(status(R"({"period":0,"type":{"state":"post","name":"STATUS_POSTPONED"}})").state == F1State::POST);
}

static void test_order() {
  const int64_t after = utc("2026-02-15T22:30Z");
  const F1Weekend w = races(slurp("fixtures/nascar/races_daytona_2026.json"), after);
  CHECK_EQ(f1_active(w, after), 0);
  // The race followed names its drivers first, all 45
  CHECK_STR(w.name, "DAYTONA 500");
  CHECK(w.nn >= 45);
  const F1Order o = order(slurp("fixtures/nascar/order_daytona_2026.json"));
  CHECK_EQ((int) o.n, 41);  // four entered that didn't race
  F1Race r;
  f1_begin(r, 202602150001ULL, F1Kind::RACE);
  F1Status st;
  st.lap = 200;
  st.state = F1State::POST;
  f1_apply_round(r, st, o, &w, 1000, 0);
  const char *want[6] = {"REDDICK", "STENHOUSE", "LOGANO", "ELLIOTT", "KESELOWSKI", "Z SMITH"};
  const char *nums[6] = {"45", "47", "22", "9", "6", "38"};
  for (int i = 0; i < 6; i++) {
    CHECK_STR(r.car[i].code, want[i]);
    CHECK_STR(r.car[i].num, nums[i]);
  }
  CHECK(r.car[0].make == RaceMake::TOYOTA && r.car[1].make == RaceMake::CHEVROLET && r.car[2].make == RaceMake::FORD);
  for (uint8_t i = 0; i < r.n; i++) {
    CHECK_EQ((int) r.car[i].order, i + 1);
    CHECK(strcmp(r.car[i].code, r.car[i].num) != 0);  // everyone has a name
  }
}

static void test_points() {
  const std::string doc = slurp("fixtures/nascar/points_2026.json");
  auto read = [&doc](uint32_t follow) {
    StrSource s(doc);
    BoardPoints p;
    CHECK(parse_board_points_from(s, follow, p));
    return p;
  };
  BoardPoints p = read(0);
  CHECK_EQ(p.season, 2026);
  CHECK_EQ((int) p.n, 12);
  CHECK_STR(p.row[0].name, "LARSON");
  CHECK_EQ(p.row[0].points, 2501);
  CHECK_STR(p.row[11].name, "ELLIOTT");
  CHECK_EQ((int) read(4539).n, 12);  // already in the twelve
  p = read(4351);
  CHECK_EQ((int) p.n, 13);
  CHECK_STR(p.row[12].name, "STENHOUSE");
  CHECK_EQ((int) p.row[12].rank, 28);
  CHECK_EQ((int) read(999999).n, 12);
  for (const char *bad : {"", "{}", "{\"children\":[{\"standings\":{\"entries\":[]}}]}"}) {
    const std::string b = bad;
    StrSource s(b);
    CHECK(!parse_board_points_from(s, 0, p));
  }
  CHECK_EQ((int) p.n, 13);  // a failed read leaves what there was

  // Points read before the race that is over now aren't the points after it
  F1Weekend w;
  CHECK_EQ(board_last_over(w), (RacingId) 0);
  CHECK(!board_points_old(w, 0) && !board_points_old(w, 7));
  w = races(slurp("fixtures/nascar/races_daytona_week.json"), utc("2027-02-18T23:50Z"));
  CHECK(!board_points_old(w, 7));  // last week's race is out of the read, and they are still the latest
  w.s[0].state = F1State::POST;
  CHECK(board_points_old(w, 0) && board_points_old(w, 7) && !board_points_old(w, w.s[0].comp));
  w.s[1].state = F1State::POST;
  CHECK_EQ(board_last_over(w), w.s[1].comp);
  CHECK(board_points_old(w, w.s[0].comp) && !board_points_old(w, w.s[1].comp));
  std::swap(w.s[0], w.s[1]);  // by its start, not its place in the read
  CHECK(board_points_old(w, w.s[1].comp) && !board_points_old(w, w.s[0].comp));

  // The race's own status can say it is over a minute before the scoreboard
  // does, with last week's race out of the read: last week's points wait
  w = races(slurp("fixtures/nascar/races_daytona_day.json"), utc("2027-02-21T19:00Z"));
  w.s[0].state = F1State::IN;
  F1Race r;
  r.comp = w.s[0].comp;
  r.state = F1State::POST;
  auto shown = [&](RacingId read_for) { return board_points_shown(w, read_for, true, f1_over(w, 0, r, 1000)); };
  CHECK(!board_points_old(w, 7) && !shown(7));
  w.s[0].state = F1State::POST;
  CHECK(!shown(7) && shown(w.s[0].comp));
  w.s[0].state = F1State::PRE;  // between races they are the latest there are
  CHECK(board_points_shown(w, 7, false, false));
}

// The driver followed, the Live games chip and the Scoreboard's turn.
static void test_follow() {
  BoardDriver d;
  CHECK(board_driver_from("4480:Chris Buescher", d) && d.id == 4480);
  CHECK_STR(d.name, "Chris Buescher");
  char t[40];
  board_driver_text(d, t, sizeof(t));
  CHECK_STR(t, "4480:Chris Buescher");
  for (const char *bad : {"Buescher", "4480", "4480:", ":Chris", "0:Chris", "x4480:Chris", "44801234567:Chris"})
    CHECK(!board_driver_from(bad, d) && d.id == 4480);
  CHECK(board_driver_from("4351:Ricky Stenhouse Jr. of Olive Branch", d));  // cut to what is kept
  CHECK_STR(d.name, "Ricky Stenhouse Jr. of");
  CHECK(board_driver_from("", d) && d.id == 0);
  board_driver_text(d, t, sizeof(t));
  CHECK_STR(t, "");

  SetOp op;
  CHECK(parse_set("nascardriver", "4480:Chris Buescher", op, 8) && op.kind == SetKind::NASCAR_DRIVER);
  CHECK_STR(op.text, "4480:Chris Buescher");
  CHECK(!parse_set("nascardriver", "BUE", op, 8));
  CHECK(setting_type("nascardriver") == SettingType::TEXT);
  // Both settings go into a backup and come back from it
  JsonDocument state, backup;
  state["livesp"] = "f1,nascar";
  state["nascardriver"] = "4480:Chris Buescher";
  settings_from_state(state.as<JsonObjectConst>(), 0, -1, -1, backup);
  CHECK_STR(backup["livesp"] | "", "f1,nascar");
  CHECK_STR(backup["nascardriver"] | "", "4480:Chris Buescher");
  SettingsImport in;
  CHECK(parse_settings(backup.as<JsonVariantConst>(), SettingsTarget{}, in) && in.skipped.empty());
  int back = 0;
  for (const SetOp &o : in.ops)
    back += (o.kind == SetKind::NASCAR_DRIVER && o.text == "4480:Chris Buescher") || o.kind == SetKind::LIVESP;
  CHECK_EQ(back, 2);

  char keys[kLiveSportsText];
  live_sports_keys(kLiveSportsAll, keys);
  CHECK_STR(keys, LEAGUE_INDYCAR() ? "f1,golf,ufc,nascar,indycar" : "f1,golf,ufc,nascar");
  CHECK_EQ((int) live_sports_from_keys("nascar, f1"), kLiveNascar | kLiveF1);

  // NASCAR after a bout and F1, before a golf round; it is drawn on F1's page
  CHECK(sport_want(SportUp::NONE, false, true, false, SportUp::NASCAR) == SportUp::NASCAR);
  CHECK(sport_want(SportUp::NONE, true, true, false, SportUp::NASCAR) == SportUp::F1);
  // Of two races, the one up stays; a bout takes over from either
  CHECK(sport_want(SportUp::NASCAR, true, true, false, SportUp::NASCAR) == SportUp::NASCAR);
  CHECK(sport_want(SportUp::F1, true, true, false, SportUp::NASCAR) == SportUp::F1);
  CHECK(sport_want(SportUp::NASCAR, true, true, true, SportUp::NASCAR) == SportUp::UFC);
  CHECK(sport_want(SportUp::GOLF, false, true, false, SportUp::NASCAR) == SportUp::NASCAR);
  CHECK(sport_want(SportUp::NASCAR, true, false, false) == SportUp::F1);
  CHECK_EQ((int) sport_page_of(SportUp::NASCAR), 1);
  CHECK_EQ((int) sport_page_of(SportUp::GAMES), 4);
  const F1Weekend w = races(slurp("fixtures/nascar/races_daytona_day.json"), utc("2027-02-21T19:00Z"));
  CHECK(f1_on_for(w, utc("2027-02-21T19:29Z"), true) && !f1_on_for(w, utc("2027-02-21T19:29Z"), false));
  CHECK(!f1_on_for(w, utc("2027-02-21T19:00Z"), true));
}

static void test_age() {
  char t[16];
  board_age_text(t, sizeof(t), 0, 50000);
  CHECK_STR(t, "");
  board_age_text(t, sizeof(t), 1000, 1000);
  CHECK_STR(t, "1 MIN AGO");
  board_age_text(t, sizeof(t), 1000, 61000);
  CHECK_STR(t, "1 MIN AGO");
  board_age_text(t, sizeof(t), 1000, 61001);
  CHECK_STR(t, "2 MIN AGO");
  board_age_text(t, sizeof(t), 1000, 1000 + 99 * 60000);
  CHECK_STR(t, "99 MIN AGO");
  board_age_text(t, sizeof(t), 1000, 1001 + 99 * 60000);
  CHECK_STR(t, "2 HR AGO");
  board_age_text(t, sizeof(t), 0xFFFFFF00u, 0x0000EA60u);  // across millis() starting over
  CHECK_STR(t, "2 MIN AGO");
  uint16_t top = 0;
  CHECK_EQ(board_since(500, top, 0, 141, true, 9000, 69000), 0u);  // first read
  CHECK_EQ((int) top, 141);
  CHECK_EQ(board_since(0, top, 40, 141, false, 9000, 69000), 0u);
  CHECK_EQ(board_since(0, top, 40, 150, true, 9000, 69000), 9000u);
  CHECK_EQ(board_since(9000, top, 40, 150, false, 69000, 129000), 9000u);
  // An old copy, then the same order as before it: lap 150 is no newer for
  // having been away
  uint32_t since = board_since(9000, top, 40, 141, true, 909000, 969000);
  CHECK_EQ(since, 0u);
  since = board_since(since, top, 40, 150, true, 969000, 1029000);
  CHECK_EQ(since, 0u);
  CHECK_EQ((int) top, 150);
  // An order that changed with the lap as it was could be an old copy too
  CHECK_EQ(board_since(9000, top, 40, 150, true, 969000, 1029000), 0u);
  CHECK_EQ(board_since(0, top, 40, 151, true, 969000, 1029000), 969000u);
  CHECK_EQ(board_since(969000, top, 0, 3, true, 999000, 1059000), 0u);  // the next race
  CHECK_EQ(board_since(0, top, 40, 4, true, 999000, 1059000), 999000u);
  // The first round in an hour, or since last night: no "20 HR AGO" on an
  // order just in, and the next lap has an age again
  CHECK_EQ(board_since(999000, top, 40, 5, true, 1000000, 1000000 + kBoardGapMs - 1), 1000000u);
  CHECK_EQ(board_since(999000, top, 40, 6, true, 1000000, 1000000 + kBoardGapMs), 0u);
  CHECK_EQ(board_since(0, top, 40, 7, true, 80000000, 80060000), 80000000u);

  // Its part of the state's ages, at its widest too: 57 characters more
  char buf[144 + 57 + 1];
  CHECK_EQ(ages_json(buf, sizeof(buf), INT32_MIN, UINT32_MAX, INT32_MIN, UINT32_MAX, INT32_MIN, INT32_MIN), 144);
  board_ages_add(buf, sizeof(buf), "nascar", INT32_MIN, INT32_MIN);
  CHECK_EQ((int) strlen(buf), 144 + 57);
  JsonDocument ages;
  CHECK(!deserializeJson(ages, (const char *) buf) && ages["nascar_moved_s"] == INT32_MIN);
  ages_json(buf, sizeof(buf), 1, 2, 3, 4, 5, 45);
  board_ages_add(buf, sizeof(buf), "nascar", 12, -1);
  CHECK(!deserializeJson(ages, (const char *) buf));
  CHECK(ages["ufc_read_s"] == 45 && ages["nascar_read_s"] == 12 && ages["nascar_moved_s"] == -1);

  // A race that was over before the panel came on is over at its first round
  F1Weekend w;
  w.series = &kNascarSeries;
  w.ns = 1;
  w.s[0].comp = 7;
  w.s[0].state = F1State::POST;
  F1Race r;
  r.comp = 7;
  F1Status st;
  st.state = F1State::POST;
  f1_apply_round(r, st, F1Order{}, &w, 5000, 0);
  CHECK(!f1_over(w, 0, r, 0));  // the round hasn't been counted
  CHECK(f1_over(w, 0, r, 5000));
  w.series = &kF1Series;
  CHECK(!f1_over(w, 0, r, 5000));  // F1's next round asks for the gaps

  // The order under a finished race is read after its status
  CHECK(f1_round_read(kNascarSeries, 0) == 1 && f1_round_read(kNascarSeries, 1) == 0);
  CHECK(f1_round_read(kF1Series, 0) == 0 && f1_round_read(kF1Series, 1) == 1);

  // What takes turns
  for (uint32_t ms = 0; ms < 200000; ms += 500) {
    CHECK(board_view(true, F1State::IN, true, true, ms) == BoardView::SCENE);
    CHECK(board_view(false, F1State::PRE, false, true, ms) == BoardView::NEXT);
    CHECK(board_view(false, F1State::PRE, true, false, ms) == BoardView::POINTS);
    CHECK(board_view(false, F1State::PRE, false, false, ms) == BoardView::NEXT);
    CHECK(board_view(true, F1State::PRE, true, true, ms) ==
          (ms % 25000 < 15000 ? BoardView::SCENE : BoardView::ORDER));
    CHECK(board_view(true, F1State::POST, false, false, ms) ==
          (ms / 10000 % 2 == 0 ? BoardView::SCENE : BoardView::ORDER));
  }
  int n[4] = {};
  for (uint32_t ms = 0; ms < 40000; ms += 1000)
    n[(int) board_view(true, F1State::POST, true, true, ms)]++;
  CHECK(n[0] == 10 && n[1] == 10 && n[2] == 10 && n[3] == 10);
  uint32_t into = 0;
  CHECK(show_scene(0, into) == ShowScene::FIELD && into == 0);
  CHECK(show_scene(15000, into) == ShowScene::SPEEDWAY && into == 0);
  CHECK(show_scene(44999, into) == ShowScene::CAR && into == 14999);
  CHECK(show_scene(45000, into) == ShowScene::FIELD);
}

// A car not in the list wears its maker's colors, and "05" isn't the 5.
static void test_paint() {
  auto body = [](const char *num, RaceMake make) {
    return car_paint(kNascarSeries.paint, kNascarSeries.paints, num, make).body;
  };
  CHECK(body("199", RaceMake::FORD) != body("199", RaceMake::TOYOTA));
  CHECK(body("05", RaceMake::FORD) == body("199", RaceMake::FORD));
}

// The Talladega race, Stenhouse running all over the field.
static const RaceCase kTalladega{kNascarSeries,
                                 "fixtures/nascar/talladega_race_tape.jsonl.z",
                                 52,
                                 utc("2026-10-25T10:01Z") + 18,
                                 28400,
                                 43200 + 3900,
                                 40,
                                 16,
                                 4351,
                                 "STENHOUSE",
                                 "LARSON",
                                 "fixtures/nascar/points_2026.json",
                                 "fixtures/nascar/races_daytona_2026.json",
                                 "fixtures/nascar/order_daytona_2026.json",
                                 utc("2026-02-15T18:28Z"),
                                 "INDIANAPOLIS",
                                 "LARSON",
                                 "2501",
                                 4539,
                                 4351,
                                 "28"};

int main() {
  test_urls();
  test_names();
  test_races();
  test_stopped();
  test_order();
  test_points();
  test_age();
  test_follow();
  test_clock();
  test_paint();
  test_replay(kTalladega);
  test_screens(kTalladega);
  test_show(kTalladega);
  printf("test_nascar: %d checks, %d failures\n", checks, failures);
  return failures != 0;
}

#else

int main() {
  printf("test_nascar: NASCAR is off in this build\n");
  return 0;
}

#endif  // LEAGUE_NASCAR()
