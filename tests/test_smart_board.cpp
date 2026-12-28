// Host tests for the Smart board's rows (components/gameday/smart_board.h):
// color tags, the recolor text LVGL draws, the layout and the font pick.
// Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "favorites.h"
#include "showing.h"
#include "smart_board.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

static void test_plain_rows() {
  SbRow r = sb_parse("Front Door Locked");
  CHECK(r.text == "Front Door Locked");
  CHECK(r.plain == "Front Door Locked");
  CHECK(r.rgb == kSbWhite);
  CHECK(!r.recolor);
  CHECK(sb_parse("").empty());
  CHECK(sb_parse("   ").empty());
  // A row in one color keeps its own '#'
  CHECK(sb_parse("Room #2 open").text == "Room #2 open");
  // Trailing spaces go, inner ones stay
  CHECK(sb_parse("CO2  766  ").plain == "CO2  766");
}

static void test_leading_tag() {
  SbRow r = sb_parse("[red]Front Door Unlocked");
  CHECK(r.rgb == 0xFF2020);
  CHECK(r.text == "Front Door Unlocked");
  CHECK(!r.recolor);
  CHECK(sb_parse("[RED]x").rgb == 0xFF2020);  // any case
  CHECK(sb_parse("[Grey]x").rgb == 0x808080);
  CHECK(sb_parse("[#FF6400]Door").rgb == 0xFF6400);
  CHECK(sb_parse("[#ff6400]Door").rgb == 0xFF6400);
  // A space after the tag doesn't push the words over
  CHECK(sb_parse("[green] Locked").text == "Locked");
  // Two tags before any words: the last one wins
  SbRow two = sb_parse("[red][blue]Door");
  CHECK(two.rgb == 0x3070FF);
  CHECK(!two.recolor);
  // A tag with nothing after it is an empty row
  CHECK(sb_parse("[red]").empty());
  CHECK(sb_parse("[red]  ").empty());
}

static void test_not_tags() {
  // Brackets that aren't a color stay as written
  CHECK(sb_parse("[1] seed").text == "[1] seed");
  CHECK(sb_parse("[reddish]x").text == "[reddish]x");
  CHECK(sb_parse("[#12345]x").text == "[#12345]x");
  CHECK(sb_parse("[#GG0000]x").text == "[#GG0000]x");
  CHECK(sb_parse("[]x").text == "[]x");
  CHECK(sb_parse("x [red").text == "x [red");
  CHECK(sb_parse("a ] b").text == "a ] b");
  CHECK(!sb_parse("[1] seed").recolor);
}

static void test_mid_row_color() {
  SbRow r = sb_parse("CO2 766ppm [yellow]AQI 62");
  CHECK(r.recolor);
  CHECK(r.rgb == kSbWhite);
  CHECK(r.plain == "CO2 766ppm AQI 62");
  CHECK(r.text == "CO2 766ppm #ffd000 AQI 62#");
  // A leading tag colors the start, a later one the rest
  SbRow d = sb_parse("[green]Front Door [red]Unlocked");
  CHECK(d.rgb == 0x20E040);
  CHECK(d.text == "Front Door #ff2020 Unlocked#");
  // Back to the row's color: no command needed
  SbRow back = sb_parse("[blue]a [red]b [blue]c");
  CHECK(back.text == "a #ff2020 b #c");
  // A row that changes color drops its own '#', which LVGL would eat
  SbRow h = sb_parse("Room #2 [red]open");
  CHECK(h.text == "Room 2 #ff2020 open#");
  CHECK(h.plain == "Room #2 open");
  // A trailing tag with nothing after it changes nothing
  SbRow t = sb_parse("Door [red]");
  CHECK(!t.recolor);
  CHECK(t.text == "Door");
}

static void test_cleaning() {
  // Newlines and tabs become spaces, the row is one line
  CHECK(sb_parse("a\nb").text == "a b");
  // Cut at kSbRowMax bytes
  std::string longrow(400, 'x');
  CHECK(sb_parse(longrow).plain.size() == kSbRowMax);
}

static void test_layout() {
  int32_t y[kSbRows], h[kSbRows];
  bool all[kSbRows] = {true, true, true, true};
  CHECK(sb_layout(all, 64, y, h) == 4);
  CHECK(y[0] == 0 && h[0] == 16 && y[3] == 48 && h[3] == 16);
  bool one[kSbRows] = {false, false, true, false};
  CHECK(sb_layout(one, 64, y, h) == 1);
  CHECK(y[2] == 0 && h[2] == 64 && h[0] == 0);
  bool three[kSbRows] = {true, false, true, true};
  CHECK(sb_layout(three, 64, y, h) == 3);
  CHECK(y[0] == 0 && h[0] == 21);
  CHECK(h[1] == 0);
  CHECK(y[2] == 21 && h[2] == 21);
  CHECK(y[3] == 42 && h[3] == 22);
  bool none[kSbRows] = {false, false, false, false};
  CHECK(sb_layout(none, 64, y, h) == 0);
}

static void test_font() {
  // 32, 16, 12, 8 px tall
  const int32_t heights[] = {32, 16, 12, 8};
  // Fits at 16 on a 128-wide panel
  const int32_t fits16[] = {256, 128, 96, 80};
  CHECK(sb_font(16, 128, heights, fits16, 4, 12) == 1);
  // Too wide at 16, fits at 12
  const int32_t fits12[] = {272, 136, 102, 85};
  CHECK(sb_font(16, 128, heights, fits12, 4, 12) == 2);
  // Too wide everywhere above 8: the biggest that fits the height, and it scrolls
  const int32_t wide[] = {800, 400, 300, 120};
  CHECK(sb_font(16, 128, heights, wide, 4, 12) == 1);
  // One row on the whole panel takes the 32
  const int32_t short_[] = {96, 48, 36, 30};
  CHECK(sb_font(64, 128, heights, short_, 4, 12) == 0);
  // A lone row too wide at 32 drops to 16, not further: past that it scrolls at 32
  const int32_t mid[] = {272, 136, 102, 85};
  CHECK(sb_font(64, 128, heights, mid, 4, 12) == 0);
  const int32_t mid16[] = {200, 100, 75, 60};
  CHECK(sb_font(64, 128, heights, mid16, 4, 12) == 1);
  // A row shorter than every readable font still gets one
  CHECK(sb_font(10, 128, heights, short_, 4, 12) == 3);
}

// What Showing has up (showing.h): the Scoreboard follows games, a page
// somebody picked reads nothing, a page After the game put up keeps its reads.
static void test_showing() {
  CHECK(showing_now("Scoreboard", false, false, true) == Showing::BOARD);
  CHECK(showing_now(nullptr, false, false, true) == Showing::BOARD);  // before the first page
  CHECK(showing_now("", true, true, true) == Showing::BOARD);
  CHECK(showing_now("Clock", false, false, true) == Showing::PICKED);
  CHECK(showing_now("Clock", true, true, true) == Showing::PICKED);
  CHECK(showing_now("Effects", false, false, true) == Showing::PICKED);
  CHECK(showing_now("Effects", true, false, true) == Showing::AUTO);
  CHECK(showing_now("Smart board", false, true, true) == Showing::PICKED);
  CHECK(showing_now("Smart board", false, false, true) == Showing::AUTO);
  CHECK(showing_now("Smart board", true, true, true) == Showing::PICKED);
  CHECK(showing_now("Flights", false, false, true) == Showing::PICKED);
  CHECK(showing_now("Flights", false, true, false) == Showing::AUTO);
  // Which of them keep a panel on that Game-day wake lit for a called-off game
  CHECK(picked_away(showing_now("Weather", false, false, false, true), true));
  CHECK(picked_away(showing_now("Clock", false, false, false), true));
  CHECK(!picked_away(showing_now("Weather", false, false, false, false), true));
  CHECK(!picked_away(showing_now("Scoreboard", false, false, false), true));
  CHECK(picked_away(showing_now("Scoreboard", false, false, false), false));
  CHECK(looking_for(true, "NFL ", "Dallas Cowboys") == "live NFL games");
  CHECK(looking_for(true, "", nullptr) == "live games");
  CHECK(looking_for(false, "", "Dallas Cowboys") == "Dallas Cowboys");
  CHECK(looking_for(false, "", nullptr) == "your teams");
  CHECK(looking_for(false, "", "") == "your teams");
}

// How often a dark screen reads (showing.h): never with nothing to light it,
// a minute near the owner's start, an hour on a game day, else 6 hours.
static void test_standby_every() {
  const int64_t now = 1'800'000'000;
  CHECK(standby_every_ms(false, now, now + 600, 15) == 0);  // off by hand, Wake off
  CHECK(standby_every_ms(true, now, now + 3 * 86400, 15) == 6u * 3600u * 1000u);
  CHECK(standby_every_ms(true, now, now + 5 * 3600, 15) == 3600u * 1000u);  // game day
  CHECK(standby_every_ms(true, now, now + 21 * 60, 15) == 3600u * 1000u);  // just before the window
  CHECK(standby_every_ms(true, now, now + 20 * 60, 15) == 60u * 1000u);  // lead + 5 min
  CHECK(standby_every_ms(true, now, now - 600, 15) == 60u * 1000u);  // past the start, not live yet
  CHECK(standby_every_ms(true, now, now + 40 * 60, 30) == 3600u * 1000u);
  CHECK(standby_every_ms(true, now, now + 35 * 60, 30) == 60u * 1000u);  // a longer lead
  CHECK(standby_every_ms(true, now, now + 20 * 60, 5) == 60u * 1000u);  // never under 15
}

// Off for the night (showing.h): nothing is read unless the owner's game still
// counts as on and the board has no live game of its own to read.
static void test_night_dark_read() {
  const uint32_t min = 60u * 1000u;
  CHECK(!night_dark_read_due(false, false, 8u * 60u * min));  // no game of the owner's was on
  CHECK(!night_dark_read_due(true, true, 8u * 60u * min));    // the live game has its own read
  CHECK(!night_dark_read_due(true, false, min - 1));
  CHECK(night_dark_read_due(true, false, min));
}

// A dark screen with Wake on and no start known, one read a wait. Minutes
// until each favorite is read over a day; -1 for never. missing: it has no
// next game, and a read doesn't find one.
static std::vector<int> dark_day(const std::vector<bool> &missing, int &reads) {
  const uint32_t min = 60u * 1000u, six = 6u * 60u * min;
  const uint32_t dark_from = 10u * 60u * min;
  const int64_t epoch = 1'800'000'000;
  std::vector<uint32_t> fetched(missing.size(), dark_from - 30u * min);
  std::vector<int> first(missing.size(), -1);
  uint32_t last = dark_from;
  reads = 0;
  for (int m = 1; m <= 24 * 60; m++) {
    const uint32_t now = dark_from + (uint32_t) m * min;
    int due = -1;
    for (size_t i = 0; i < missing.size() && due < 0; i++)
      if (fav_read_due(missing[i], fetched[i], now, kFavDarkRetryMs, six))
        due = (int) i;
    if (!standby_read_due(standby_every_ms(true, epoch + m * 60, 0, 15), now - last, due >= 0))
      continue;
    last = now;
    if (due < 0)
      continue;
    reads++;
    fetched[due] = now;
    if (first[due] < 0)
      first[due] = m;
  }
  return first;
}

static void test_standby_reads_every_favorite() {
  int reads = 0;
  // The first has its next game, the second only a final.
  std::vector<int> first = dark_day({false, true}, reads);
  CHECK(first[0] > 0 && first[0] <= 6 * 60);
  CHECK(first[1] == 1);
  // The first stays on a final ESPN still calls its next game: the others
  // get their turns, and the panel doesn't read every minute.
  first = dark_day({true, false, false}, reads);
  CHECK(first[1] > 0 && first[1] <= 6 * 60);
  CHECK(first[2] > 0 && first[2] <= 6 * 60);
  CHECK(reads <= 24 * 4 + 2 * 4);
  // Every favorite has its game: four reads a day each.
  first = dark_day({false, false, false, false}, reads);
  CHECK(first[3] > 0 && first[3] <= 6 * 60);
  CHECK(reads <= 4 * 5);

  const uint32_t min = 60u * 1000u;
  CHECK(!standby_read_due(0, 24u * 60u * min, true));  // off by hand with Wake off: never
  CHECK(!standby_read_due(360u * min, min - 1, true));
  CHECK(standby_read_due(360u * min, min, true));
  CHECK(!standby_read_due(360u * min, 359u * min, false));
  CHECK(standby_read_due(360u * min, 360u * min, false));
}

// A picked page that watches the owner's games, for `minutes` after a restart
// with none of them read. Each read is one favorite, as start_fav_job_ picks
// it. again[i]: that favorite's answer never settles (no game, or its read
// fails), so it stays due. cups: the last favorite's, to read after its team.
// Returns the minute each was first read, -1 never, and in cups_at the last cup's.
static std::vector<int> watch_day(const std::vector<bool> &again, int minutes, int &reads, int cups = 0,
                                  int *cups_at = nullptr) {
  const uint32_t min = 60u * 1000u, six = 360u * min, boot = 20u * 1000u;
  const int64_t epoch = 1'800'000'000;
  std::vector<uint32_t> fetched(again.size(), 0);
  std::vector<int> first(again.size(), -1);
  uint32_t last = 0;
  int left = 0;
  reads = 0;
  for (int m = 0; m <= minutes; m++) {
    const uint32_t now = boot + (uint32_t) m * min;
    bool owed = left > 0;
    int due = -1;
    for (size_t i = 0; i < again.size(); i++) {
      const bool missing = again[i] || fetched[i] == 0;
      owed = owed || fav_read_due(missing, fetched[i], now, kFavDarkRetryMs, six);
      if (fav_read_due(missing, fetched[i], now, min, six) &&
          (due < 0 || fav_tried_before(fetched[i], fetched[due], now)))
        due = (int) i;
    }
    if (!weather_watch_due(now, last, last, false, weather_watch_every_ms(false, epoch + m * 60, 0, 15), owed))
      continue;
    last = now;
    if (left > 0 && (due < 0 || fav_cup_first(true, true, fetched[due], now))) {
      reads++;
      if (--left == 0 && cups_at != nullptr && *cups_at < 0)
        *cups_at = m;
      continue;
    }
    if (due < 0)
      continue;
    reads++;
    fetched[due] = now;
    if (due + 1 == (int) again.size())
      left = cups;
    if (first[due] < 0)
      first[due] = m;
  }
  return first;
}

static void test_watch_reads_every_favorite() {
  int reads = 0;
  // Four favorites with days to their next games: one a minute, not one
  // every six hours.
  std::vector<int> first = watch_day({false, false, false, false}, 24 * 60, reads);
  CHECK(first[0] == 0 && first[1] == 1 && first[2] == 2 && first[3] == 3);
  CHECK(reads <= 4 * 5);
  // The first two never settle: the others still get their turns, and the
  // panel doesn't read every minute for them.
  first = watch_day({true, true, false, false}, 24 * 60, reads);
  CHECK(first[2] == 2 && first[3] == 3);
  CHECK(reads <= 2 * 24 * 4 + 2 * 5 + 2);
  // A football final ESPN keeps naming, and a club with three cups: the
  // cups are read in the minutes between the football team's tries.
  int cups_at = -1;
  first = watch_day({true, false}, 24 * 60, reads, 3, &cups_at);
  CHECK(first[1] == 1);
  CHECK(cups_at == 4);
  CHECK(reads <= 24 * 4 + 5 * 4 + 2);
  // Never on the Scoreboard, nor before a team that hasn't been tried
  CHECK(!fav_cup_first(false, true, 60000, 120000));
  CHECK(!fav_cup_first(true, true, 0, 120000));
  // Tried order, never first, across millis()'s wrap
  CHECK(fav_tried_before(0, 5, 10));
  CHECK(!fav_tried_before(5, 0, 10));
  CHECK(!fav_tried_before(0, 0, 10));
  CHECK(fav_tried_before(0u - 5, 3, 10));
  CHECK(!fav_tried_before(3, 0u - 5, 10));
}

// The same page with every favorite's next game 20 hours off, up to an hour
// before the starts: the longest a favorite goes without a read, in minutes,
// so how late a start that moved up can be seen.
static int longest_unread(int favorites, int &reads) {
  const uint32_t min = 60u * 1000u, six = 360u * min, boot = 20u * 1000u;
  const int64_t epoch = 1'800'000'000, kick = epoch + 20 * 3600;
  std::vector<uint32_t> fetched(favorites, 0), looked(favorites, 0);
  uint32_t last = 0;
  int worst = 0;
  reads = 0;
  for (int m = 0; m <= 19 * 60; m++) {
    const uint32_t now = boot + (uint32_t) m * min;
    const int64_t at = epoch + m * 60;
    int team = -1, look = -1;
    uint32_t oldest = 0;
    for (int i = 0; i < favorites; i++) {
      const uint32_t age = now - std::max(fetched[i], looked[i]);
      if (fetched[i] != 0)
        worst = std::max(worst, (int) (age / min));
      if (fav_read_due(fetched[i] == 0, fetched[i], now, min, six) &&
          (team < 0 || fav_tried_before(fetched[i], fetched[team], now)))
        team = i;
      if (fetched[i] != 0 && age >= fav_look_every_ms(GameState::PRE, kick, false, at) && (look < 0 || age > oldest)) {
        look = i;
        oldest = age;
      }
    }
    if (!weather_watch_due(now, last, last, false, weather_watch_every_ms(false, at, kick, 15), team >= 0 || look >= 0))
      continue;
    last = now;
    if (team < 0 && look < 0)
      continue;
    reads++;
    (team >= 0 ? fetched[team] : looked[look]) = now;
  }
  return worst;
}

static void test_watch_sees_a_moved_start() {
  int reads = 0;
  for (int favorites = 1; favorites <= 8; favorites++) {
    CHECK(longest_unread(favorites, reads) <= 65);
    CHECK(reads <= favorites * 22);  // about one an hour each
  }
}

// Whether the last reads say if a favorite plays now or soon, which a rare
// plane over the panel waits for.
static void test_favorite_known() {
  const uint32_t min = 60u * 1000u, six = 360u * min;
  const int64_t now = 1'800'000'000;
  FavRead r;
  CHECK(!fav_known(r, 10 * min, now, six));  // just restarted
  r.answered = true;
  r.answered_ms = 9 * min;
  CHECK(fav_known(r, 10 * min, now, six));
  // Its answer is over half an hour past the next read, late or failed
  CHECK(fav_known(r, 9 * min + six + 29 * min, now, six));
  CHECK(!fav_known(r, 9 * min + six + 30 * min, now, six));
  FavRead b = r;
  b.over = true;
  CHECK(!fav_known(b, 10 * min, now, six));
  // ESPN still names Sunday's football final: nothing is on, while that
  // answer is no older than a team read may be
  b.same_final = true;
  CHECK(fav_known(b, 10 * min, now, six));
  CHECK(fav_known(b, 9 * min + six + 29 * min, now, six));
  CHECK(!fav_known(b, 9 * min + six + 30 * min, now, six));
  b = r;
  b.no_game = true;
  CHECK(!fav_known(b, 10 * min, now, six));
  b = r;
  b.part = true;  // a cup, or the look at the coming days, unread or failed
  CHECK(!fav_known(b, 10 * min, now, six));
  // No start time: not on its day
  b = r;
  b.tbd = true;
  b.kickoff = now + 3 * 86400;
  CHECK(fav_known(b, 10 * min, now, six));
  b.kickoff = now + 5 * 3600;
  CHECK(!fav_known(b, 10 * min, now, six));
  b.kickoff = now - 5 * 3600;
  CHECK(!fav_known(b, 10 * min, now, six));
}

// Live games on a dark screen: a scan with only other teams' games on.
static void test_dark_scan() {
  CHECK(dark_scan_shows_team(true, true, false, false, false));
  CHECK(!dark_scan_shows_team(false, true, false, false, false));  // lit: the live game
  CHECK(!dark_scan_shows_team(true, false, false, false, false));  // no team to show
  CHECK(!dark_scan_shows_team(true, true, true, false, false));    // a live game it follows stays
  CHECK(!dark_scan_shows_team(true, true, false, true, false));    // the owner's game is on
  CHECK(!dark_scan_shows_team(true, true, false, false, true));    // more leagues to read
}

// Back on the Scoreboard (showing.h, board_resumes): the same board after a
// short time away or with a game that was live, a fresh start after an hour
// away with nothing live.
static void test_board_resumes() {
  const uint32_t min = 60u * 1000u;
  CHECK(board_resumes(0, false));         // off and straight back on
  CHECK(board_resumes(20u * 1000u, true));  // the bench's 20 s off during a game
  CHECK(board_resumes(59 * min, false));  // a pregame card, under the hour
  CHECK(!board_resumes(60 * min, false));  // an hour on the Clock page, nothing live
  CHECK(!board_resumes(9 * 60 * min, false));  // the night's screen-off
  CHECK(board_resumes(3 * 60 * min, true));  // a long game the watch kept reading
  CHECK(board_resumes(0xFFFFFFFFu, true));  // the longest millis() span still keeps a live game
  CHECK(kAwayWatchMs == 60u * 1000u);
}

// A read due when the panel left the Scoreboard is still due however long
// nothing takes it (showing.h, board_read_due): weeks on the Clock page, or a
// screen off all summer. millis() starts over every 49.7 days.
static void test_board_read_due() {
  const uint64_t minute = 60u * 1000u, day = 24u * 60u * minute;
  // Set 3 s ahead, as at boot: not due before, due at that moment.
  uint32_t next = 3000;
  CHECK(!board_read_due(0, next));
  CHECK(!board_read_due(2999, next));
  CHECK(next == 3000);  // one still to come keeps its time
  CHECK(board_read_due(3000, next));
  // Asked about for 100 days with nobody taking the read, as loop() does.
  bool always = true;
  for (uint64_t up = 3000; up < 100 * day; up += minute)
    always = board_read_due((uint32_t) up, next) && always;
  CHECK(always);
  // Taken, the next one is set ahead again, across millis() starting over too.
  const uint32_t late = 0xFFFFFFFFu - 1000u;
  next = late + 60000u;
  CHECK(!board_read_due(late, next));
  CHECK(!board_read_due(late + 59999u, next));
  CHECK(board_read_due(late + 60000u, next));
}

int main() {
  test_plain_rows();
  test_leading_tag();
  test_not_tags();
  test_mid_row_color();
  test_cleaning();
  test_layout();
  test_font();
  test_showing();
  test_standby_every();
  test_night_dark_read();
  test_standby_reads_every_favorite();
  test_watch_reads_every_favorite();
  test_watch_sees_a_moved_start();
  test_favorite_known();
  test_dark_scan();
  test_board_resumes();
  test_board_read_due();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
