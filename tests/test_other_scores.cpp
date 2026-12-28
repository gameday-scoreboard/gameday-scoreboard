// Host tests for the other scores list (other_scores.h): each game's row,
// the order of the rows and which games are left out. The expected texts are
// written out by hand from ESPN's status forms and the December 2026
// calendar. Build with `make` in tests/.
#include <cstdio>
#include <cstring>

#include "big_board.h"
#include "other_scores.h"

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

#define CHECK_STR(a, b)                                                           \
  do {                                                                            \
    checks++;                                                                     \
    if (strcmp((a), (b)) != 0) {                                                  \
      failures++;                                                                 \
      printf("FAIL %s:%d: \"%s\" should be \"%s\"\n", __FILE__, __LINE__, a, b); \
    }                                                                             \
  } while (0)

// A local time in December 2026 (the 1st is a Tuesday, day 334 of the year)
// or, with a day past 31, January 2027.
static struct tm dec(int day, int hour, int min) {
  struct tm t {};
  t.tm_year = day > 31 ? 127 : 126;
  t.tm_mon = day > 31 ? 0 : 11;
  t.tm_mday = day > 31 ? day - 31 : day;
  t.tm_yday = day > 31 ? day - 32 : 333 + day;
  t.tm_wday = (2 + day - 1) % 7;
  t.tm_hour = hour;
  t.tm_min = min;
  return t;
}

static GameSnapshot game(const char *event, GameState state, int64_t kickoff, const char *team, const char *opp,
                         bool team_home) {
  GameSnapshot g;
  g.valid = true;
  g.event_id = event;
  g.state = state;
  g.kickoff_epoch = kickoff;
  g.team_abbr = team;
  g.opp_abbr = opp;
  g.team_home = team_home;
  return g;
}

static void test_live_status() {
  char b[kOtherStatusMax + 1];
  other_live_status(b, sizeof(b), "4:12 - 3rd");
  CHECK_STR(b, "4:12 3rd");
  other_live_status(b, sizeof(b), "End of 3rd");
  CHECK_STR(b, "End 3rd");
  other_live_status(b, sizeof(b), "8:22 - 2nd Half");
  CHECK_STR(b, "8:22 2nd");
  other_live_status(b, sizeof(b), "Halftime");
  CHECK_STR(b, "Halftime");
  other_live_status(b, sizeof(b), "Top 7th");
  CHECK_STR(b, "Top 7th");
  other_live_status(b, sizeof(b), "12:34 - 2nd");
  CHECK_STR(b, "12:34 2nd");
  // "of" inside a word stays
  other_live_status(b, sizeof(b), "Kickoff");
  CHECK_STR(b, "Kickoff");
  // Longer than the row has room for: cut, never past the buffer
  other_live_status(b, sizeof(b), "Delayed - Weather");
  CHECK_STR(b, "Delayed We");
  other_live_status(b, sizeof(b), "");
  CHECK_STR(b, "");
}

static void test_start_text() {
  char b[kOtherStatusMax + 1];
  const struct tm now = dec(8, 20, 15);  // Tuesday, December 8, 8:15 PM
  other_start_text(b, sizeof(b), dec(8, 19, 20), now, false);
  CHECK_STR(b, "7:20 PM");
  other_start_text(b, sizeof(b), dec(8, 12, 30), now, false);
  CHECK_STR(b, "12:30 PM");
  other_start_text(b, sizeof(b), dec(8, 0, 5), now, false);
  CHECK_STR(b, "12:05 AM");
  other_start_text(b, sizeof(b), dec(8, 12, 0), now, true);
  CHECK_STR(b, "TBD");
  // Saturday the 12th: the longest text a row takes
  other_start_text(b, sizeof(b), dec(12, 12, 30), now, false);
  CHECK_STR(b, "Sat 12:30P");
  CHECK(strlen(b) == kOtherStatusMax);
  other_start_text(b, sizeof(b), dec(9, 9, 5), now, false);
  CHECK_STR(b, "Wed 9:05A");
  other_start_text(b, sizeof(b), dec(12, 12, 0), now, true);
  CHECK_STR(b, "Sat TBD");
  // Six days out still has its day's name, seven is a date
  other_start_text(b, sizeof(b), dec(14, 19, 20), now, false);
  CHECK_STR(b, "Mon 7:20P");
  other_start_text(b, sizeof(b), dec(15, 19, 20), now, false);
  CHECK_STR(b, "12/15");
  // Across New Year: Friday, January 1 seen on Thursday, December 31
  other_start_text(b, sizeof(b), dec(32, 13, 0), dec(31, 22, 0), false);
  CHECK_STR(b, "Fri 1:00P");
  // A start on an earlier day (a game ESPN still lists as to come) is a date
  other_start_text(b, sizeof(b), dec(7, 19, 0), now, false);
  CHECK_STR(b, "12/7");
}

static void test_row() {
  const struct tm now = dec(8, 20, 15);
  OtherRow r;
  // The owner's team at home: the other side comes first
  GameSnapshot g = game("1", GameState::IN, 100, "PHI", "DAL", true);
  g.team_score = 17;
  g.opp_score = 21;
  g.short_detail = "4:12 - 3rd";
  g.team_color = "004C54";
  g.opp_color = "00205B";
  OtherGame in{&g, dec(8, 19, 20)};
  other_row(r, in, now);
  CHECK_STR(r.away, "DAL 21");
  CHECK_STR(r.home, "PHI 17");
  CHECK_STR(r.status, "4:12 3rd");
  CHECK(r.away_rgb == 0x2864FF);  // navy 00205B brought up, as story_rows.h says
  CHECK(r.status_rgb == 0xFFFFFF);
  // On the road: the owner's team first
  g.team_home = false;
  other_row(r, in, now);
  CHECK_STR(r.away, "PHI 17");
  CHECK_STR(r.home, "DAL 21");
  CHECK(r.home_rgb == 0x2864FF);
  // No color from ESPN is white
  g.team_color = "";
  other_row(r, in, now);
  CHECK(r.away_rgb == 0xFFFFFF);
  // Three digits and four letters fill the side
  g.team_abbr = "MICH";
  g.opp_abbr = "UCLA";
  g.team_score = 101;
  g.opp_score = 99;
  other_row(r, in, now);
  CHECK_STR(r.away, "MICH 101");
  CHECK_STR(r.home, "UCLA 99");
  CHECK(strlen(r.away) == kOtherSideMax);
  // A longer abbreviation gives up letters, the score keeps its digits
  g.team_abbr = "ABCDEFG";
  other_row(r, in, now);
  CHECK_STR(r.away, "ABCD 101");
  g.team_score = 7;
  other_row(r, in, now);
  CHECK_STR(r.away, "ABCDE 7");

  // To come: no scores, the start time
  GameSnapshot pre = game("2", GameState::PRE, 200, "KC", "BUF", false);
  OtherGame pin{&pre, dec(12, 12, 30)};
  other_row(r, pin, now);
  CHECK_STR(r.away, "KC");
  CHECK_STR(r.home, "BUF");
  CHECK_STR(r.status, "Sat 12:30P");

  // Finals as ESPN names them, "Final" when it names nothing
  GameSnapshot post = game("3", GameState::POST, 50, "BOS", "NYR", true);
  post.team_score = 3;
  post.opp_score = 2;
  post.short_detail = "Final/OT";
  OtherGame fin{&post, dec(8, 18, 0)};
  other_row(r, fin, now);
  CHECK_STR(r.away, "NYR 2");
  CHECK_STR(r.home, "BOS 3");
  CHECK_STR(r.status, "Final/OT");
  CHECK(r.status_rgb == 0x808080);
  post.short_detail = "";
  other_row(r, fin, now);
  CHECK_STR(r.status, "Final");
  post.short_detail = "Postponed";
  other_row(r, fin, now);
  CHECK_STR(r.status, "Postponed");
}

// One big game's clock row before the start and after the end
// (big_board.h). Expected texts are ESPN's short details and the December
// 2026 calendar (the 16th is a Wednesday, the 19th a Saturday).
static void test_big_board_word() {
  char w[11];
  const struct tm now = dec(16, 18, 0);
  GameSnapshot g = game("1", GameState::PRE, 1, "DAL", "PHI", true);
  big_board_word(w, sizeof(w), g, dec(16, 19, 20), now);
  CHECK_STR(w, "7:20 PM");
  big_board_word(w, sizeof(w), g, dec(19, 12, 30), now);
  CHECK_STR(w, "Sat 12:30P");
  g.time_tbd = true;
  big_board_word(w, sizeof(w), g, dec(19, 0, 0), now);
  CHECK_STR(w, "Sat TBD");
  g.time_tbd = false;
  g.kickoff_epoch = 0;  // no start known: nothing to say
  big_board_word(w, sizeof(w), g, dec(19, 12, 30), now);
  CHECK_STR(w, "");
  g = game("2", GameState::POST, 1, "DAL", "PHI", true);
  g.short_detail = "Final";
  big_board_word(w, sizeof(w), g, dec(16, 12, 0), now);
  CHECK_STR(w, "Final");
  g.short_detail = "Final/OT";
  big_board_word(w, sizeof(w), g, dec(16, 12, 0), now);
  CHECK_STR(w, "Final/OT");
  g.short_detail = "FT";  // soccer
  big_board_word(w, sizeof(w), g, dec(16, 12, 0), now);
  CHECK_STR(w, "FT");
  g.short_detail = "";  // ESPN gave none
  big_board_word(w, sizeof(w), g, dec(16, 12, 0), now);
  CHECK_STR(w, "Final");
  g.short_detail = "Postponed";
  big_board_word(w, sizeof(w), g, dec(16, 12, 0), now);
  CHECK_STR(w, "Postponed");
  g.short_detail = "Final/2OT, Delayed";  // longer than the row: cut at ten
  big_board_word(w, sizeof(w), g, dec(16, 12, 0), now);
  CHECK(strlen(w) == 10);
  g = game("3", GameState::IN, 1, "DAL", "PHI", true);  // the clock has the row
  g.short_detail = "4:12 - 3rd";
  big_board_word(w, sizeof(w), g, dec(16, 12, 0), now);
  CHECK_STR(w, "");
  GameSnapshot none;  // no game
  big_board_word(w, sizeof(w), none, dec(16, 12, 0), now);
  CHECK_STR(w, "");
}

static void test_list() {
  const struct tm now = dec(8, 20, 15);
  GameSnapshot fin_old = game("f1", GameState::POST, 50, "A", "B", false);
  GameSnapshot pre_late = game("p2", GameState::PRE, 300, "C", "D", false);
  GameSnapshot live = game("l1", GameState::IN, 100, "E", "F", false);
  GameSnapshot board = game("board", GameState::IN, 90, "G", "H", false);
  GameSnapshot pre_soon = game("p1", GameState::PRE, 200, "I", "J", false);
  GameSnapshot fin_new = game("f2", GameState::POST, 80, "K", "L", false);
  GameSnapshot none = game("x", GameState::NOT_FOUND, 10, "M", "N", false);
  GameSnapshot invalid = game("y", GameState::IN, 10, "O", "P", false);
  invalid.valid = false;
  // The same game from its other side: two of the owner's teams meeting
  GameSnapshot live_again = game("l1", GameState::IN, 100, "F", "E", true);
  const struct tm k = dec(8, 19, 0);
  const OtherGame in[] = {{&fin_old, k}, {&pre_late, k}, {&live, k},    {&board, k},     {&pre_soon, k},
                          {&fin_new, k}, {&none, k},     {&invalid, k}, {nullptr, k},    {&live_again, k}};
  OtherView v;
  other_scores(v, in, sizeof(in) / sizeof(in[0]), "board", now);
  CHECK(v.n == 5);
  CHECK_STR(v.rows[0].away, "E 0");  // live
  CHECK_STR(v.rows[1].away, "I");    // to come, soonest
  CHECK_STR(v.rows[2].away, "C");
  CHECK_STR(v.rows[3].away, "K 0");  // finals, latest
  CHECK_STR(v.rows[4].away, "A 0");

  // With nothing on the board its game is one of the rows, ahead of the later live one
  other_scores(v, in, sizeof(in) / sizeof(in[0]), "", now);
  CHECK(v.n == 6);
  CHECK_STR(v.rows[0].away, "G 0");
  CHECK_STR(v.rows[1].away, "E 0");

  // More games than rows: the first six in order, and no more than kOtherGames read
  GameSnapshot many[kOtherGames + 4];
  OtherGame min[kOtherGames + 4];
  char id[8];
  for (size_t i = 0; i < kOtherGames + 4; i++) {
    snprintf(id, sizeof(id), "m%u", (unsigned) i);
    // The latest start is first in the array, so order has work to do
    many[i] = game(id, GameState::PRE, 1000 - (int64_t) i, "T", "U", false);
    many[i].team_abbr = id;
    min[i] = {&many[i], k};
  }
  other_scores(v, min, kOtherGames + 4, "", now);
  CHECK(v.n == kOtherRows);
  CHECK_STR(v.rows[0].away, "m15");  // the soonest of the sixteen read: 1000 - 15
  CHECK_STR(v.rows[5].away, "m10");

  // Nothing to list
  other_scores(v, in, 0, "board", now);
  CHECK(v.n == 0);
  const OtherGame only[] = {{&board, k}};
  other_scores(v, only, 1, "board", now);
  CHECK(v.n == 0);
}

// The clock an empty list shows. Expected texts are from the December 2026
// calendar (the 16th is a Wednesday, the 20th a Sunday) and the 12-hour clock.
static void test_clock() {
  OtherClock c;
  other_clock(c, dec(16, 21, 43));
  CHECK_STR(c.time, "9:43");
  CHECK_STR(c.ampm, "PM");
  CHECK_STR(c.date, "Wednesday, Dec 16");
  other_clock(c, dec(20, 0, 5));  // just past midnight is 12, AM
  CHECK_STR(c.time, "12:05");
  CHECK_STR(c.ampm, "AM");
  CHECK_STR(c.date, "Sunday, Dec 20");
  other_clock(c, dec(19, 12, 0));  // noon is 12, PM
  CHECK_STR(c.time, "12:00");
  CHECK_STR(c.ampm, "PM");
  CHECK_STR(c.date, "Saturday, Dec 19");
  other_clock(c, dec(31, 23, 59));
  CHECK_STR(c.time, "11:59");
  CHECK_STR(c.date, "Thursday, Dec 31");
  other_clock(c, dec(32, 9, 7));  // January 1, 2027, a Friday
  CHECK_STR(c.time, "9:07");
  CHECK_STR(c.ampm, "AM");
  CHECK_STR(c.date, "Friday, Jan 1");
  // The longest date line fits the area's 128 px in 6 px letters.
  struct tm longest = dec(30, 10, 0);
  longest.tm_wday = 3;  // a Wednesday the 30th, as in September 2026
  longest.tm_mon = 8;
  other_clock(c, longest);
  CHECK_STR(c.date, "Wednesday, Sep 30");
  CHECK(strlen(c.date) * 6 <= 128);
  // The 64 px column has the day and the date on two lines, 54 and 36 px
  other_clock(c, longest, true);
  CHECK_STR(c.time, "10:00");
  CHECK_STR(c.date, "Wednesday\nSep 30");
}

int main() {
  test_clock();
  test_live_status();
  test_start_text();
  test_row();
  test_list();
  test_big_board_word();
  printf("other scores: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
