// Host tests for what one spot of a two or four game screen says
// (games_view.h), on games recorded from ESPN. The expected words are read by
// hand off the recordings' own status, score and situation. Build with `make`
// in tests/.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

#include "games_field.h"
#include "games_view.h"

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

static std::string slurp(const std::string &name) {
  std::ifstream f("fixtures/event_" + name + ".json");
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

// A local time in 2026: month from 1, weekday from 0 for Sunday.
static struct tm at(int mon, int day, int wday, int hour, int min) {
  static const int kBefore[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
  struct tm t {};
  t.tm_year = 126;
  t.tm_mon = mon - 1;
  t.tm_mday = day;
  t.tm_yday = kBefore[mon - 1] + day - 1;
  t.tm_wday = wday;
  t.tm_hour = hour;
  t.tm_min = min;
  return t;
}

struct Want {
  const char *file;
  Sport sport;
  uint32_t away, home, event;
  TileState state;
  const char *away_abbr, *home_abbr;
  int away_score, home_score;
  const char *when, *clock, *note;
};

// Each recording read from both sides: the spot is the same, the away side on
// the left, whichever team the panel follows.
static void test_recorded() {
  const TileState L = TileState::LIVE, F = TileState::FINAL;
  const Want all[] = {
      {"ncaa_live", Sport::FOOTBALL, 2229, 55, 401871053, L, "FIU", "JXST", 24, 27, "Q4", "0:33", "3&4"},
      {"ncaa_live_field", Sport::FOOTBALL, 48, 98, 401871071, L, "DEL", "WKU", 35, 21, "Q3", "0:25", "4&11"},
      {"nfl_sack", Sport::FOOTBALL, 20, 12, 401873045, L, "NYJ", "KC", 12, 28, "Q4", "7:20", "4&16"},
      {"nfl_ot", Sport::FOOTBALL, 19, 6, 401772834, F, "NYG", "DAL", 37, 40, "OT", "FINAL", ""},
      {"mlb_bottom", Sport::BASEBALL, 19, 15, 401908016, L, "LAD", "ATL", 1, 1, "BOT", "6TH", "1 OUT"},
      {"mlb_top", Sport::BASEBALL, 19, 15, 401908016, L, "LAD", "ATL", 1, 1, "TOP", "7TH", "2 OUT"},
      {"mlb_end", Sport::BASEBALL, 19, 15, 401908016, L, "LAD", "ATL", 1, 1, "END", "5TH", ""},
      {"mlb_final_12", Sport::BASEBALL, 8, 30, 401908045, F, "MIL", "TB", 3, 4, "12", "FINAL", ""},
      {"mlb_postponed", Sport::BASEBALL, 16, 5, 401814798, F, "CHC", "CLE", 0, 0, "", "PPD", ""},
      {"nba_live", Sport::BASKETBALL, 16, 11, 401914123, L, "MIN", "IND", 73, 74, "Q3", "8:27", ""},
      {"nba_clock", Sport::BASKETBALL, 15, 25, 401908620, L, "MIL", "OKC", 35, 44, "Q1", "12.3", ""},
      {"nba_end", Sport::BASKETBALL, 15, 25, 401908620, L, "MIL", "OKC", 35, 44, "END", "Q1", ""},
      {"wnba_half", Sport::BASKETBALL, 9, 20, 401918297, L, "NY", "ATL", 54, 56, "", "HALF", ""},
      {"nhl_live", Sport::HOCKEY, 17, 28, 401892455, L, "COL", "WPG", 0, 0, "1ST", "3:21", ""},
      {"nhl_final_so", Sport::HOCKEY, 16, 7, 401803369, F, "PIT", "CAR", 4, 5, "SO", "FINAL", ""},
      {"nhl_final_2ot", Sport::HOCKEY, 14, 7, 401869781, F, "OTT", "CAR", 2, 3, "2OT", "FINAL", ""},
      {"mchk_live_ot", Sport::HOCKEY, 127, 194, 401923165, L, "MSU", "OSU", 3, 3, "OT", "0:18", ""},
      {"soccer_first_half", Sport::SOCCER, 2026, 2022, 401841249, L, "SAO", "CRU", 0, 0, "", "25'", ""},
      {"soccer_halftime", Sport::SOCCER, 3454, 6086, 401841257, L, "VAS", "BOT", 1, 0, "", "HALF", ""},
      {"soccer_stoppage", Sport::SOCCER, 874, 1936, 401841255, L, "COR", "INT", 1, 2, "", "90'+2'", ""},
      {"soccer_full_time", Sport::SOCCER, 874, 1936, 401841255, F, "COR", "INT", 1, 2, "", "FINAL", ""},
      {"soccer_aet", Sport::SOCCER, 2597, 202, 760500, F, "CPV", "ARG", 2, 3, "AET", "FINAL", ""},
      {"soccer_pens", Sport::SOCCER, 359, 160, 401862897, F, "ARS", "PSG", 1, 1, "PENS", "FINAL", ""},
      // The points of the set being played, and the sets won in the note
      {"wcvb_live", Sport::VOLLEYBALL, 2641, 2132, 401887147, L, "TTU", "CIN", 19, 24, "SET", "3RD", "0-2"},
      {"wcvb_setend", Sport::VOLLEYBALL, 2641, 2132, 401887147, L, "TTU", "CIN", 11, 25, "END", "2ND", "0-2"},
      // ESPN's "End of 3rd" ten seconds before the third set's first point
      {"wcvb_endglitch", Sport::VOLLEYBALL, 275, 158, 401931745, L, "WIS", "NEB", 0, 0, "SET", "3RD", "0-2"},
      {"wcvb_final5", Sport::VOLLEYBALL, 61, 344, 401931873, F, "UGA", "MSST", 3, 2, "", "FINAL", ""},
  };
  const struct tm now = at(12, 22, 2, 12, 0);
  for (const Want &w : all) {
    const std::string json = slurp(w.file);
    char id[16];
    snprintf(id, sizeof(id), "%u", (unsigned) w.event);
    for (uint32_t us : {w.away, w.home}) {
      GameSnapshot g;
      CHECK(parse_event_str(json, w.sport, us, g, id));
      const Spot t = spot_from(g, now, now);
      const bool ok = t.event == w.event && t.state == w.state && strcmp(t.side[0].abbr, w.away_abbr) == 0 &&
                      strcmp(t.side[1].abbr, w.home_abbr) == 0 && t.side[0].score == w.away_score &&
                      t.side[1].score == w.home_score && strcmp(t.when, w.when) == 0 &&
                      strcmp(t.clock, w.clock) == 0 && strcmp(t.note, w.note) == 0;
      CHECK(ok);
      if (!ok)
        printf("  %s from %u: event %u state %d %s %d %s %d \"%s\" \"%s\" \"%s\"\n", w.file, (unsigned) us,
               (unsigned) t.event, (int) t.state, t.side[0].abbr, t.side[0].score, t.side[1].abbr, t.side[1].score,
               t.when, t.clock, t.note);
    }
  }
}

static Spot live(const char *file, Sport sport, uint32_t us, const char *id) {
  GameSnapshot g;
  CHECK(parse_event_str(slurp(file), sport, us, g, id));
  const struct tm now = at(12, 22, 2, 12, 0);
  return spot_from(g, now, now);
}

// Where the ball is, counted from the left side's goal line. ESPN counts from
// the home side's, and the home side is on the right.
static void test_field() {
  // FIU, away, 3rd and 4 on its own 31: it drives left to right, to its 35.
  Spot t = live("ncaa_live", Sport::FOOTBALL, 55, "401871053");
  CHECK(t.poss == 0 && t.ball == 31 && t.first == 35 && !t.threat);
  CHECK(t.side[0].rgb == 0x091F3F && t.side[0].alt == 0xC3993F && t.side[1].rgb == 0xCC0000);
  // Western Kentucky, home, 4th and 11 on Delaware's 45: right to left, to
  // the 34.
  t = live("ncaa_live_field", Sport::FOOTBALL, 48, "401871071");
  CHECK(t.poss == 1 && t.ball == 45 && t.first == 34);
  // The Dodgers, away, bat in the top half, the Braves in the bottom; a
  // runner on second is a threat.
  t = live("mlb_top", Sport::BASEBALL, 15, "401908016");
  CHECK(t.poss == 0 && t.bases == Baseball::SECOND && t.outs == 2 && t.threat);
  t = live("mlb_bottom", Sport::BASEBALL, 15, "401908016");
  CHECK(t.poss == 1 && t.outs == 1);
  // Between innings nobody bats
  t = live("mlb_end", Sport::BASEBALL, 15, "401908016");
  CHECK(t.outs == -1 && t.bases == 0 && !t.threat);

  // First and goal has no line to gain, and the red zone is a threat
  GameSnapshot g;
  g.state = GameState::IN;
  g.event_id = "7";
  g.short_detail = "2:07 - 4th";
  g.team_home = true;
  g.possession = 2;
  g.down = 3;
  g.distance = 6;
  g.yard_line = 6;
  g.short_down_distance = "3rd & Goal";
  g.is_red_zone = true;
  const struct tm now = at(12, 22, 2, 12, 0);
  t = spot_from(g, now, now);
  CHECK(t.poss == 0 && t.ball == 94 && t.first == -1 && t.threat && strcmp(t.note, "3&GOAL") == 0);

  // The G League's overtime, played to a score, on two short lines
  g = GameSnapshot();
  g.state = GameState::IN;
  g.event_id = "8";
  g.sport = Sport::BASKETBALL;
  g.short_detail = "OT to 122";
  t = spot_from(g, now, now);
  CHECK(strcmp(t.when, "OT") == 0 && strcmp(t.clock, "TO 122") == 0);
}

// A final that penalties decided: the side that lost them is the one shown as
// the loser (games_lost), whatever the goals say.
static void test_penalties() {
  using espn::detail::games_lost;
  auto away_lost = [](const Spot &t) { return games_lost(t, 0) && !games_lost(t, 1); };
  const struct tm now = at(12, 22, 2, 12, 0);
  // Arsenal 1, Paris 1: Paris, at home, won 4-3 on penalties
  for (uint32_t us : {359u, 160u}) {
    GameSnapshot g;
    CHECK(parse_event_str(slurp("soccer_pens"), Sport::SOCCER, us, g, "401862897"));
    CHECK(away_lost(spot_from(g, now, now)));
    // The second leg of a tie, lost 1-2 on the night and won on penalties
    (g.team_home ? g.opp_score : g.team_score) = 2;
    CHECK(away_lost(spot_from(g, now, now)));
    // The shootout still on: nobody has lost
    g.state = GameState::IN;
    const Spot on = spot_from(g, now, now);
    CHECK(!games_lost(on, 0) && !games_lost(on, 1));
  }
  // No shootout: the fewer goals, and in a draw nobody
  CHECK(away_lost(live("soccer_aet", Sport::SOCCER, 202, "760500")));
  Spot draw = live("soccer_full_time", Sport::SOCCER, 1936, "401841255");
  CHECK(away_lost(draw));
  draw.side[0].score = draw.side[1].score;
  CHECK(!games_lost(draw, 0) && !games_lost(draw, 1));

  // Drawn: in every look and size the final looks different from a draw with
  // the same words
  const Spot won = live("soccer_pens", Sport::SOCCER, 160, "401862897");
  Spot level = draw;
  for (int i = 0; i < 2; i++)
    level.side[i] = won.side[i];
  snprintf(level.when, sizeof(level.when), "%s", won.when);
  const int sizes[][2] = {{128, 64}, {256, 64}, {128, 128}};
  for (auto look : {games_board_draw, games_wall_draw, games_field_draw})
    for (const auto &z : sizes)
      for (uint8_t n : {(uint8_t) 2, (uint8_t) 4}) {
        std::vector<uint16_t> px[2];
        for (int k = 0; k < 2; k++) {
          const Spot spots[kTilesMax] = {k ? won : level, k ? won : level, k ? won : level, k ? won : level};
          px[k].assign((size_t) z[0] * z[1], 0);
          GamesCanvas c;
          c.px = px[k].data();
          c.w = z[0], c.h = z[1], c.stride = z[0];
          GamesIn in;
          in.spot = spots;
          in.n = n;
          look(c, in);
        }
        CHECK(px[0] != px[1]);
      }
}

static void test_start() {
  const struct tm now = at(12, 22, 2, 12, 0);  // a Tuesday
  auto words = [&](const struct tm &kick, bool tbd, const char *when, const char *clock) {
    Spot t;
    spot_start_words(t, kick, now, tbd);
    CHECK(strcmp(t.when, when) == 0 && strcmp(t.clock, clock) == 0);
  };
  words(at(12, 22, 2, 19, 20), false, "PM", "7:20");
  words(at(12, 22, 2, 0, 5), false, "AM", "12:05");
  words(at(12, 22, 2, 12, 30), false, "PM", "12:30");
  words(at(12, 23, 3, 13, 0), false, "WED", "1:00");
  words(at(12, 28, 1, 19, 15), false, "MON", "7:15");
  words(at(12, 29, 2, 19, 0), false, "", "12/29");
  words(at(12, 26, 6, 12, 0), true, "SAT", "TBD");
  words(at(12, 22, 2, 12, 0), true, "", "TBD");
  words(at(12, 21, 1, 12, 0), false, "", "12/21");

  GameSnapshot g;
  CHECK(parse_event_str(slurp("nfl_pre"), Sport::FOOTBALL, 3, g, "401872999"));
  const struct tm kick = at(10, 18, 0, 12, 0), then = at(10, 14, 3, 9, 0);
  const Spot t = spot_from(g, kick, then);
  CHECK(t.state == TileState::PRE && strcmp(t.when, "SUN") == 0 && strcmp(t.clock, "12:00") == 0);
  CHECK(strcmp(t.side[0].abbr, "CHI") == 0 && strcmp(t.side[1].abbr, "ATL") == 0);
}

static void test_scored() {
  Spot a = live("mlb_bottom", Sport::BASEBALL, 15, "401908016"), b = a;
  CHECK(spot_scored(a, b) == -1);
  b.side[1].score = 3;
  CHECK(spot_scored(a, b) == 1);
  CHECK(spot_scored(b, a) == -1);  // taken back
  b.side[1].score = 1;
  b.side[0].score = 2;
  CHECK(spot_scored(a, b) == 0);
  b.state = TileState::FINAL;  // the last run ends it
  CHECK(spot_scored(a, b) == 0);
  b.event++;
  CHECK(spot_scored(a, b) == -1);  // another game took the spot
  CHECK(spot_scored(Spot{}, a) == -1);

  // A new volleyball set starts at 0, and a final's numbers are the sets: no
  // side scored. A point is one, with no show.
  const Spot end = live("wcvb_setend", Sport::VOLLEYBALL, 2132, "401887147");
  const Spot third = live("wcvb_live", Sport::VOLLEYBALL, 2132, "401887147");
  CHECK(end.set == 2 && third.set == 3);
  Spot next = end;
  next.side[0].score = next.side[1].score = 0;
  CHECK(end.side[1].score == 25 && spot_scored(end, next) == -1);
  Spot point = third;
  point.side[0].score = 20;
  CHECK(spot_scored(third, point) == 0 && spot_score_word(Sport::VOLLEYBALL, 1)[0] == '\0');
  Spot over = third;
  over.state = TileState::FINAL;
  over.side[0].score = 0;
  over.side[1].score = 3;
  CHECK(spot_scored(third, over) == -1);

  CHECK(strcmp(spot_score_word(Sport::FOOTBALL, 6), "TOUCHDOWN") == 0);
  CHECK(strcmp(spot_score_word(Sport::FOOTBALL, 7), "TOUCHDOWN") == 0);
  CHECK(strcmp(spot_score_word(Sport::FOOTBALL, 3), "FIELD GOAL") == 0);
  CHECK(strcmp(spot_score_word(Sport::FOOTBALL, 2), "2-POINT") == 0);
  CHECK(strcmp(spot_score_word(Sport::FOOTBALL, 1), "") == 0);
  CHECK(strcmp(spot_score_word(Sport::HOCKEY, 1), "GOAL") == 0);
  CHECK(strcmp(spot_score_word(Sport::BASEBALL, 2), "2 RUNS") == 0);
  CHECK(strcmp(spot_score_word(Sport::BASKETBALL, 3), "") == 0);
}

// A game that stopped has a word that fits between two scores.
static void test_stopped_words() {
  const struct tm now = at(12, 22, 2, 12, 0);
  const char *const words[][2] = {{"Postponed", "PPD"}, {"Canceled", "CANC"}, {"Suspended", "SUSP"},
                                  {"Abandoned", "ABAN"}, {"Forfeit", "FORF"}, {"Final", "FINAL"}};
  for (const auto &w : words) {
    GameSnapshot g;
    g.state = GameState::POST;
    g.event_id = "7";
    g.short_detail = w[0];
    const Spot t = spot_from(g, now, now);
    CHECK(t.state == TileState::FINAL && t.when[0] == '\0' && strcmp(t.clock, w[1]) == 0);
  }
}

// The break after an overtime is the overtime's, never the quarter with its
// number. ESPN words it "End of 2nd OT" for some games and "End of 2OT" for
// others.
static void test_overtime_words() {
  const struct tm now = at(12, 22, 2, 12, 0);
  auto words = [&](Sport sport, int regulation, const char *detail, const char *when, const char *clock) {
    GameSnapshot g;
    g.state = GameState::IN;
    g.event_id = "7";
    g.sport = sport;
    g.nba.regulation = (uint8_t) regulation;
    g.short_detail = detail;
    const Spot t = spot_from(g, now, now);
    const bool ok = strcmp(t.when, when) == 0 && strcmp(t.clock, clock) == 0;
    CHECK(ok);
    if (!ok)
      printf("  \"%s\": \"%s\" \"%s\"\n", detail, t.when, t.clock);
  };
  struct {
    Sport sport;
    int regulation;
    const char *fourth;
  } const kinds[] = {{Sport::FOOTBALL, 4, "Q4"},
                     {Sport::BASKETBALL, 4, "Q4"},
                     {Sport::BASKETBALL, 2, "4TH"},
                     {Sport::LACROSSE, 4, SPORT_LACROSSE() ? "Q4" : "4TH"},
                     {Sport::HOCKEY, 4, "4TH"}};
  for (const auto &k : kinds) {
    words(k.sport, k.regulation, "End of 1st OT", "END", "OT");
    words(k.sport, k.regulation, "End of 2nd OT", "END", "2OT");
    words(k.sport, k.regulation, "End of 3rd OT", "END", "3OT");
    words(k.sport, k.regulation, "End of 4th OT", "END", "4OT");
    words(k.sport, k.regulation, "End of 5th OT", "END", "5OT");
    words(k.sport, k.regulation, "End of OT", "END", "OT");
    words(k.sport, k.regulation, "End of 2OT", "END", "2OT");
    words(k.sport, k.regulation, "1:12 - OT", "OT", "1:12");
    words(k.sport, k.regulation, "1:12 - 2OT", "2OT", "1:12");
    words(k.sport, k.regulation, "1:12 - 2nd OT", "2OT", "1:12");
    words(k.sport, k.regulation, "End of 4th", "END", k.fourth);
    words(k.sport, k.regulation, "1:12 - 4th", k.fourth, "1:12");
  }
}

static void test_event_ids() {
  CHECK(spot_event("401871053") == 401871053u);
  CHECK(spot_event("") == 0 && spot_event("40x") == 0);
}

int main() {
  test_recorded();
  test_field();
  test_penalties();
  test_start();
  test_scored();
  test_stopped_words();
  test_overtime_words();
  test_event_ids();
  printf("games view: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
