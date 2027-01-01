// Host tests for the Smart board's rows (components/gameday/smart_board.h):
// color tags, the recolor text LVGL draws, the layout and the font pick.
// Build with `make` in tests/.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "favorites.h"
#include "poll_timing.h"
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
// looks: a look at one more favorite's start, which may have moved, due every
// half hour and read when no team is; gets the longest it waited, in minutes.
// refused: again's favorites fail each read, not answer with no game.
static std::vector<int> watch_day(const std::vector<bool> &again, int minutes, int &reads, int cups = 0,
                                  int *cups_at = nullptr, int *looks = nullptr, bool refused = false) {
  const uint32_t min = 60u * 1000u, six = 360u * min, boot = 20u * 1000u;
  const int64_t epoch = 1'800'000'000;
  std::vector<uint32_t> fetched(again.size(), 0);
  std::vector<int> first(again.size(), -1);
  std::vector<uint8_t> fails(again.size(), 0);
  uint32_t last = 0, look_at = boot + 30u * min;
  int left = 0;
  reads = 0;
  for (int m = 0; m <= minutes; m++) {
    const uint32_t now = boot + (uint32_t) m * min;
    bool owed = left > 0 || (looks != nullptr && now >= look_at);
    int due = -1;
    for (size_t i = 0; i < again.size(); i++) {
      const bool missing = again[i] || fetched[i] == 0;
      owed = owed || fav_read_due(missing, fetched[i], now, fav_retry_ms(false, true, min, fails[i]), six);
      if (fav_read_due(missing, fetched[i], now, fav_retry_ms(false, true, min, fails[i]), six) &&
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
    if (due < 0 && looks != nullptr && now >= look_at) {
      reads++;
      *looks = std::max(*looks, (int) ((now - look_at) / min));
      look_at = now + 30u * min;
    }
    if (due < 0)
      continue;
    reads++;
    fetched[due] = now;
    if (refused && again[due] && fails[due] < 255)
      fails[due]++;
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
  // A team ESPN never answers for, and another's start to look at again: the
  // look has the next minute.
  int waited = -1;
  watch_day({true, false}, 24 * 60, reads, 0, nullptr, &waited);
  CHECK(waited >= 0 && waited <= 2);
  // The same when its reads fail: two quick tries more, then every 15 minutes
  waited = -1;
  watch_day({true, false}, 24 * 60, reads, 0, nullptr, &waited, true);
  CHECK(waited >= 0 && waited <= 2);
  CHECK(reads <= 24 * 4 + 5 + 24 * 2 + 4);
  CHECK(fav_retry_ms(false, false, 60000, 0) == 60000);  // on the Scoreboard, every minute
  CHECK(fav_retry_ms(false, true, 60000, 0) == 15u * 60000);  // answered, with no game
  CHECK(fav_retry_ms(false, true, 60000, 1) == 60000);  // one dropped read
  CHECK(fav_retry_ms(false, true, 60000, 2) == 60000);
  CHECK(fav_retry_ms(false, true, 60000, 3) == 15u * 60000);
  CHECK(fav_retry_ms(true, true, 60000, 1) == 15u * 60000);  // dark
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
  // Nor the morning after, as long as the reads go on looking for its start
  for (const int hours : {25, 29}) {
    b.kickoff = now - hours * 3600;
    CHECK(!fav_known(b, 10 * min, now, six));
    CHECK(fav_look_every_ms(GameState::PRE, b.kickoff, true, now) != 0);
  }
  b.kickoff = now - 30 * 3600;
  CHECK(fav_known(b, 10 * min, now, six));
  CHECK(fav_look_every_ms(GameState::PRE, b.kickoff, true, now) == 0);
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

// The board's reads over weeks away, by the rules loop(), showing_tick_(),
// standby_tick_(), start_fav_job_() and start_job_() use. Every
// read works, and a team's next game is always days off. The order of the
// checks is copied from there, so a change to it goes here too.
enum class Play { FAVORITES, LIVE, LIVE_NO_TEAM };
struct Away {
  const char *page;
  Showing is;     // what the page counts as, written out here so showing_now is checked too
  bool pinned;    // somebody picked it, not After the game
  bool rotating;  // the owner's rotation has it up
  bool dark;
  bool wifi{true};
  bool wake{false};  // Game-day wake, off as it ships: a dark screen reads only with it on
  bool take{true};   // Games take over, on as it ships: a picked Flights page reads for the next start

  Showing showing() const {
    return showing_now(this->page, false, this->pinned, this->pinned, this->pinned, this->rotating);
  }
};

struct WeeksAway {
  static constexpr uint32_t kMin = 60u * 1000u, kSix = 360u * kMin;
  Play play;
  uint32_t next{3000};  // the first read's time, as at boot
  uint32_t read_ms[2]{}, scan_ms{0}, away_ms{0}, standby_ms{0}, tried_ms{0}, game_ms{0};
  bool ready{false}, picked{false}, dark{false};

  explicit WeeksAway(Play p) : play(p) {}

  void start_over() {
    this->read_ms[0] = this->read_ms[1] = this->scan_ms = 0;
    this->ready = false;
  }
  // The longest the mode leaves between reads with nothing live
  uint32_t every() const { return this->play == Play::FAVORITES ? kSix : this->play == Play::LIVE ? 2 * kMin : 180 * kMin; }
  // True when a read of the board's went out at `now`.
  bool loop(uint32_t now, const Away &a) {
    const Showing up = a.showing();
    const bool watch = up == Showing::PICKED && !a.dark &&
                       (strcmp(a.page, "Weather") == 0 || (strcmp(a.page, "Flights") == 0 && a.take));
    const bool was_away = this->picked || this->dark;
    if (a.dark && !this->dark)
      this->standby_ms = now;
    this->picked = up == Showing::PICKED;
    this->dark = a.dark;
    const bool away = this->picked || this->dark;
    if (away && this->away_ms == 0)
      this->away_ms = ms_stamp(now);
    if (was_away && !away) {
      const uint32_t gone = now - this->away_ms;
      this->away_ms = 0;
      if (up == Showing::BOARD && this->ready) {
        if (!board_resumes(gone, false))
          this->start_over();
        this->next = now;
      }
    }
    if (!board_read_due(now, this->next))
      return false;
    if (!a.wifi) {
      this->next = now + 500;
      return false;
    }
    if (away) {
      // A favorite not read yet doesn't wait behind the first one (standby_owed_)
      bool owed = false;
      for (uint32_t fetched : this->read_ms)
        owed = owed || (this->play == Play::FAVORITES && fav_read_due(fetched == 0, fetched, now, kFavDarkRetryMs, kSix));
      // A picked page that doesn't watch the games reads nothing, dark or lit
      const bool due = watch ? weather_watch_due(now, this->tried_ms, this->game_ms, false, kSix, false)
                             : !this->picked && standby_read_due(standby_every_ms(a.wake, 0, 0, 0),
                                                                 now - this->standby_ms, owed);
      if (!due)
        return false;
      this->standby_ms = this->tried_ms = now;
    }
    this->next = now + 1000;
    if (this->play == Play::FAVORITES) {
      for (uint32_t &r : this->read_ms) {
        if (!fav_read_due(r == 0, r, now, kMin, kSix))
          continue;
        r = ms_stamp(now);
        this->game_ms = r;
        this->ready = true;
        return true;
      }
      return false;
    }
    if (!live_rescan_due(now, this->scan_ms, this->every(), false))
      return false;
    this->scan_ms = this->game_ms = ms_stamp(now);
    this->ready = true;
    return true;
  }
};

// Weeks on any page, dark or off Wi-Fi, in any mode, from a restart there or
// put up later: back on the Scoreboard the panel reads within seconds. The
// long waits end past where a signed compare turns over (24.8 days) and past
// where millis() starts over (49.7), counted from a start near its end too.
static void test_reads_after_weeks_away() {
  const Showing kBoardUp = Showing::BOARD, kAuto = Showing::AUTO, kPicked = Showing::PICKED;
  const Away kAways[] = {
      {"Clock", kPicked, false, false, false},
      {"Effects", kPicked, false, false, false},
      {"Smart board", kPicked, true, false, false},
      {"Flights", kPicked, true, false, false},
      {"Flights", kPicked, true, false, false, true, false, false},
      {"Weather", kPicked, true, false, false},
      {"Smart board", kAuto, false, false, false},
      {"Clock", kAuto, false, true, false},
      {"Flights", kAuto, true, true, false},
      {"Scoreboard", kBoardUp, false, false, true},
      {"Scoreboard", kBoardUp, false, false, true, true, true},
      {"Clock", kPicked, false, false, true},
      {"Clock", kPicked, false, false, true, true, true},
      {"Scoreboard", kBoardUp, false, false, false, false},
      {"Clock", kPicked, false, false, false, false},
  };
  for (const Away &a : kAways)
    CHECK(a.showing() == a.is);
  const Away kBoard{"Scoreboard", kBoardUp, false, false, false};
  const uint64_t minute = 60u * 1000u, day = 24u * 60u * minute;
  for (Play play : {Play::FAVORITES, Play::LIVE, Play::LIVE_NO_TEAM})
    for (const Away &a : kAways)
      for (bool restarted : {true, false})
        for (uint64_t days : {1, 24, 25, 26, 40, 49, 50, 51, 60, 75, 100})
          for (uint64_t from : {(uint64_t) 0, (uint64_t) 0xFFFFFFFFu - 10 * minute}) {
            WeeksAway w(play);
            uint64_t now = from, last = from, gap = 0;
            w.next = (uint32_t) (from + 3000);
            const auto step = [&](const Away &on) {
              if (!w.loop((uint32_t) now, on))
                return false;
              gap = std::max(gap, now - last);
              last = now;
              return true;
            };
            if (!restarted)
              for (; now < from + 10 * minute; now += 1000)
                step(kBoard);
            const uint64_t stride = 5 * minute;
            for (const uint64_t end = now + days * day + 7 * minute; now < end; now += stride)
              step(a);
            // Dark with Wake on, every favorite had its turn in the last six hours
            bool turns = true;
            if (a.is == Showing::BOARD && a.dark && a.wake && play == Play::FAVORITES)
              for (uint32_t fetched : w.read_ms)
                turns = turns && fetched != 0 && (uint32_t) now - fetched <= WeeksAway::kSix + 2 * stride;
            // A page After the game or the rotation put up keeps the usual reads
            // going, so there no gap, from before it to after it, may pass the
            // mode's own wait. Any other page has a read within 5 s of going.
            const bool reads_on = !a.dark && a.wifi && a.is == Showing::AUTO;
            const uint64_t back = now, wait = reads_on ? w.every() + stride : 5000;
            bool read = false;
            for (; !read && now <= back + wait; now += 500)
              read = step(kBoard);
            read = read && turns && (!reads_on || gap <= w.every() + stride);
            checks++;
            if (!read) {
              failures++;
              printf("FAIL %s, %s%s%s, %s, back after %d days%s: no read\n", a.page,
                     a.dark ? (a.wake ? "dark, Wake on, " : "dark, ") : a.take ? "" : "Games take over off, ",
                     a.wifi ? "" : "no Wi-Fi, ", a.pinned ? "picked" : "up",
                     play == Play::FAVORITES ? "Favorite teams" : play == Play::LIVE ? "Live games" : "Live games, no team",
                     (int) days, restarted ? ", restarted there" : "");
            }
          }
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
  test_reads_after_weeks_away();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
