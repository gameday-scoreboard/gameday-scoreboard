// The owner's rotation (components/gameday/rotation.h): the set text and the
// saved blob, then the player, driven with a clock the test sets: the order
// and each row's time, a game taking the panel, Show now, rows that can't go
// up, and edits while it plays.
#include <cstdio>
#include <cstring>
#include <string>

#include "rotation.h"
#include "settings_doc.h"
#include "showing.h"

using namespace espn;

static int checks = 0, failures = 0;
#define CHECK(cond)                                         \
  do {                                                      \
    checks++;                                               \
    if (!(cond)) {                                          \
      failures++;                                           \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                       \
  } while (0)
#define CHECK_TEXT(got, want)                                                                       \
  do {                                                                                              \
    checks++;                                                                                       \
    if (std::string(got) != (want)) {                                                               \
      failures++;                                                                                   \
      printf("FAIL %s:%d: got  %s\n       want %s\n", __FILE__, __LINE__, std::string(got).c_str(), \
             std::string(want).c_str());                                                            \
    }                                                                                               \
  } while (0)

static std::string text_of(const RotStore &st) {
  char out[kRotTextMax];
  rot_text(st, out, sizeof(out));
  return out;
}

static RotStore from(const std::string &text) {
  RotStore st{};
  rot_parse(text, st);
  return st;
}

static void test_text() {
  const char *full = "My rotation=weather|60,lib:12|20,pic:3|15,scoreboard|120,clock|30,smartboard|45,effects|300,flights|10";
  RotStore st = from(full);
  CHECK(st.count == 1 && st.list[0].count == 8);
  CHECK(st.list[0].row[0].kind == 6 && st.list[0].row[0].secs == 60);
  CHECK(st.list[0].row[1].kind == 8 && st.list[0].row[1].id == 12);
  CHECK(st.list[0].row[2].kind == 7 && st.list[0].row[2].id == 3);
  CHECK_TEXT(text_of(st), full);

  // Seconds: 5 to 3600, 30 when left out or not a number
  CHECK_TEXT(text_of(from("A=clock|1,weather|9999,flights,scoreboard|x,effects|-5")),
             "A=clock|5,weather|3600,flights|30,scoreboard|30,effects|5");
  // What this firmware can't show is left out; the rest stays
  CHECK_TEXT(text_of(from("A=standings|30,clock|30,lib:|20,lib:0|20,lib:4294967296|20,pic:1x|20,lib:4294967295|20,,|9")),
             "A=clock|30,lib:4294967295|20");
  auto left_out = [](const std::string &v) {
    std::string all;
    for (const auto &row : rot_left_out(v))
      all += row + "/";
    return all;
  };
  CHECK_TEXT(left_out("A=standings|30,clock|30,lib:0|20,;=x|1;B=clock|30"), "standings|30/lib:0|20/B/");
  CHECK_TEXT(left_out("Mine=wether|60,clock|30"), "wether|60/");
  CHECK_TEXT(left_out(full), "");
  CHECK_TEXT(left_out(""), "");
  CHECK_TEXT(text_of(from("")), "");
  CHECK_TEXT(text_of(from("=clock|30")), "");
  CHECK_TEXT(text_of(from("A=")), "A=");
  CHECK_TEXT(text_of(from("A")), "A=");
  // One rotation in this firmware
  CHECK_TEXT(text_of(from("A=clock|30;B=weather|30")), "A=clock|30");

  // 16 rows and no more, and the longest text there can be fits
  std::string many = "ABCDEFGHIJKLMNOP=", want;
  for (int i = 0; i < 20; i++) {
    many += (i ? ",lib:429496729" : "lib:429496729") + std::to_string(i % 6) + "|3600";
    if (i == 15)
      want = many;
  }
  CHECK_TEXT(text_of(from(many)), want);
  CHECK(rot_left_out(many).size() == 4);
  CHECK(want.size() < kRotTextMax);
  // A short buffer is cut off, never run past
  char small[12];
  memset(small, 'z', sizeof(small));
  rot_text(from(full), small, 11);
  CHECK(strlen(small) <= 10 && small[11] == 'z');
}

static void test_saved() {
  // What plays is kept through an edit, unless nothing is left to play
  RotStore st = from("A=clock|30");
  st.playing = 1;
  rot_parse("A=weather|30", st);
  CHECK(st.playing == 1);
  rot_parse("A=", st);
  CHECK(st.playing == 0);

  st = from("A=clock|30,weather|60");
  st.playing = 1;
  RotStore ok = st;
  rot_sanitize(ok);
  CHECK(memcmp(&ok, &st, sizeof(st)) == 0);
  RotStore empty{};
  rot_sanitize(empty);  // nothing saved yet
  CHECK(empty.count == 0 && empty.playing == 0 && empty.version == kRotStoreVersion);
  RotStore junk;
  memset(&junk, 0xA5, sizeof(junk));
  rot_sanitize(junk);
  CHECK(junk.count == 0 && junk.playing == 0);
  // Newer firmware's blob: four rotations, a row kind this one doesn't know
  RotStore newer = st;
  newer.count = 4;
  newer.playing = 3;
  newer.list[0].row[0].kind = 40;
  rot_sanitize(newer);
  CHECK(newer.count == 1 && newer.playing == 0);
  CHECK_TEXT(text_of(newer), "A=weather|60");
  // A name with no end in the blob
  RotStore named = st;
  memset(named.list[0].name, 'N', sizeof(named.list[0].name));
  rot_sanitize(named);
  CHECK(strlen(named.list[0].name) == kListNameMax);
}

// A panel with a clock the test moves: what is on it, from the player's steps.
struct Panel {
  RotStore st;
  RotPlay p;
  RotIn in;
  int on{-1};  // the row on the screen, -1 the Scoreboard for a game or for want of a row
  int moves{0};

  explicit Panel(const std::string &text) : st(from(text)) {
    in.now = 4294960000u;  // millis() wraps 7 s in
    in.can = 0xFFFF;
    p.tick_ms = in.now;
  }
  RotList &l() { return st.list[0]; }
  void act(RotDo d) {
    if (d == RotDo::NONE)
      return;
    moves++;
    on = d == RotDo::SHOW ? p.row : -1;
    in.lost = false;
  }
  void run(int secs) {
    for (int i = 0; i < secs * 4; i++) {
      in.now += 250;
      act(rot_step(l(), p, in));
    }
  }
  void now(uint8_t row) { act(rot_show_now(l(), p, row, in.now, in.game)); }
  void keep(uint8_t row) {
    in.keep = row + 1;
    now(row);
  }
  void play() {
    in.keep = 0;
    rot_release(l(), p, in.game);
  }
  void edit(const std::string &text) {
    const RotList was = l();
    rot_parse(text, st);
    in.keep = rot_held_after(was, in.keep, l());
    rot_after_edit(was, l(), p);
  }
};

static void test_order() {
  Panel a("A=weather|60,lib:12|20,scoreboard|30");
  a.run(1);
  CHECK(a.on == 0);
  a.run(58);
  CHECK(a.on == 0);
  a.run(2);
  CHECK(a.on == 1);
  a.run(20);
  CHECK(a.on == 2);
  a.run(30);
  CHECK(a.on == 0);  // round again
  CHECK(a.moves == 4);
  // One row stays up with no page change
  Panel one("A=clock|5");
  one.run(60);
  CHECK(one.on == 0 && one.moves == 1);
  // The same screen twice is two rows
  Panel twice("A=clock|10,weather|10,clock|10");
  twice.run(25);
  CHECK(twice.on == 2);
}

// Two pictures, and neither file loads: each is tried once, then the
// Scoreboard is up and stays up until they can be tried again.
static void test_bad() {
  Panel a("A=lib:1|20,lib:2|20");
  RotBad bad;
  int boards = 0, tries = 0;
  auto run = [&](int ticks) {
    for (int i = 0; i < ticks; i++) {
      a.in.now += 250;
      a.in.can = 0;
      for (uint8_t k = 0; k < 2; k++)
        if (!rot_bad(bad, k, a.in.now))
          a.in.can |= (uint16_t) (1u << k);
      const RotDo d = rot_step(a.l(), a.p, a.in);
      a.act(d);
      boards += d == RotDo::BOARD;
      if (d == RotDo::SHOW) {
        tries++;
        rot_bad_set(bad, a.p.row, a.in.now);
        a.in.lost = true;
      }
    }
  };
  run(4);
  CHECK(tries == 2 && boards == 1 && a.on == -1);
  run(59 * 4 - 4);
  CHECK(tries == 2 && boards == 1 && a.on == -1);
  run(3 * 4);
  CHECK(tries == 4 && boards == 2 && a.on == -1);
  CHECK(!rot_bad(RotBad{}, 0, 5));  // nothing failed in the first minute
  rot_bad_set(bad, kRotRows, 0);    // no such row
  CHECK(!rot_bad(bad, kRotRows, 0));
}

// What the state says while a tapped picture loads, when it won't, and when
// nothing in the list can go up.
static void test_wait_word() {
  Panel a("A=lib:1|20,weather|10");
  RotBad bad;
  auto word = [&](bool loading) { return rot_wait_word(a.p, a.in.keep, bad, a.in.now, loading); };
  CHECK_TEXT(word(false), "");  // before the first row
  a.keep(0);
  CHECK_TEXT(word(true), "loading");
  CHECK_TEXT(word(false), "");
  // It won't load: said at once, and while the others take turns
  rot_bad_set(bad, 0, a.in.now);
  CHECK_TEXT(word(false), "failed");
  a.in.can = 0b10;
  a.run(1);
  CHECK(a.on == 1);
  CHECK_TEXT(word(false), "failed");
  a.in.now += 60 * 1000;  // tried again after a minute
  CHECK_TEXT(word(true), "loading");
  // One nobody asked to keep up is passed over without a word
  rot_bad_set(bad, 0, a.in.now);
  a.play();
  CHECK_TEXT(word(false), "");
  // Every picture deleted, kept up or not
  Panel b("A=lib:1|20,lib:2|20");
  auto none = [&]() { return std::string(rot_wait_word(b.p, b.in.keep, RotBad{}, b.in.now, false)); };
  b.in.can = 0;
  b.run(1);
  CHECK(b.on == -1);
  CHECK_TEXT(none(), "nothing");
  b.in.keep = 1;
  b.run(1);
  CHECK_TEXT(none(), "nothing");
  // A game that has the panel isn't that
  b.in.game = true;
  b.run(1);
  CHECK_TEXT(none(), "");
  // Nor is the moment after the row up is taken out
  Panel c("A=weather|10,clock|10,flights|10");
  c.run(1);
  c.edit("A=clock|10,flights|10");
  CHECK_TEXT(rot_wait_word(c.p, 0, RotBad{}, c.in.now, false), "");
}

static void test_hold() {
  Panel a("A=weather|60,clock|60");
  a.run(30);
  a.in.hold = true;  // the screen is dark for ten minutes
  a.run(600);
  CHECK(a.on == 0 && a.moves == 1);
  a.in.hold = false;
  a.run(28);
  CHECK(a.on == 0);
  a.run(4);
  CHECK(a.on == 1);
  // Held before the first row: nothing goes up
  Panel b("A=weather|60");
  b.in.hold = true;
  b.run(30);
  CHECK(b.moves == 0);
  b.in.hold = false;
  b.run(1);
  CHECK(b.on == 0);
  // Keep score covers the list for an hour, and a team's game starts under it:
  // the game has the panel once the score is put away, the next row after it
  Panel c("A=weather|60,clock|60");
  c.run(10);
  c.in.hold = true;
  c.run(1800);
  c.in.game = true;
  c.run(1800);
  CHECK(c.on == 0 && c.moves == 1);
  c.in.hold = false;
  c.run(1);
  CHECK(c.on == -1 && c.moves == 2);
  c.in.game = false;
  c.run(1);
  CHECK(c.on == 1);
  // One that starts and ends under it costs the row up nothing
  Panel d("A=weather|60,clock|60");
  d.run(10);
  d.in.hold = d.in.game = true;
  d.run(3600);
  d.in.hold = d.in.game = false;
  d.run(48);
  CHECK(d.on == 0 && d.moves == 1);
  d.run(4);
  CHECK(d.on == 1);
}

static void test_game() {
  Panel a("A=weather|60,lib:12|20,clock|30");
  a.run(10);
  a.in.game = true;
  a.run(1);
  CHECK(a.on == -1 && a.moves == 2);
  a.run(3 * 3600);
  CHECK(a.on == -1 && a.moves == 2);  // three hours of game, the Scoreboard put up once
  a.in.game = false;
  a.run(1);
  CHECK(a.on == 1);  // on with the next row
  // On at the start of the rotation: the game has the panel, then the top row
  Panel b("A=weather|60,clock|30");
  b.in.game = true;
  b.run(5);
  CHECK(b.on == -1 && b.moves == 1);
  b.in.game = false;
  b.run(1);
  CHECK(b.on == 0);
}

static void test_show_now() {
  Panel a("A=weather|60,lib:12|20,clock|30");
  a.run(10);
  a.now(1);
  CHECK(a.on == 1);
  a.run(19);
  CHECK(a.on == 1);
  a.run(2);
  CHECK(a.on == 2);  // goes on from there
  // Over a game: its own time, then the game again
  a.in.game = true;
  a.run(10);
  a.now(1);
  CHECK(a.on == 1);
  a.run(19);
  CHECK(a.on == 1);
  a.run(2);
  CHECK(a.on == -1);
  // A second tap during the first
  a.now(1);
  a.run(5);
  a.now(0);
  CHECK(a.on == 0);
  a.run(61);
  CHECK(a.on == -1);
  // The final comes while one is up: it has its time, then the next row
  a.now(1);
  a.in.game = false;
  a.run(19);
  CHECK(a.on == 1);
  a.run(2);
  CHECK(a.on == 2);
  // A game starts while one is up outside a game: the game doesn't wait
  a.now(0);
  a.in.game = true;
  a.run(1);
  CHECK(a.on == -1);
  // Turned on during a game with Show now in the same request, before the
  // player's first look: up for its time all the same, then the game
  Panel b("A=clock|30,weather|10");
  b.in.game = true;
  b.now(0);
  b.run(29);
  CHECK(b.on == 0);
  b.run(2);
  CHECK(b.on == -1 && b.p.game);
  // No such row
  const int moves = a.moves;
  a.now(3);
  CHECK(a.moves == moves);
}

static void test_keep() {
  // Kept up for as long as it takes, then its own time and the rest
  Panel a("A=weather|10,lib:12|20,clock|10");
  a.run(1);
  a.keep(1);
  a.run(3600);
  CHECK(a.on == 1 && a.moves == 2);
  a.play();
  a.run(19);
  CHECK(a.on == 1);
  a.run(2);
  CHECK(a.on == 2);
  // A game takes the panel and the same row is back after the final
  a.keep(1);
  a.in.game = true;
  a.run(600);
  CHECK(a.on == -1);
  a.in.game = false;
  a.run(600);
  CHECK(a.on == 1);
  // Put up over a game it stays, past the final too, and the next game has
  // the panel as usual
  a.in.game = true;
  a.run(1);
  CHECK(a.on == -1);
  a.keep(2);
  a.run(600);
  CHECK(a.on == 2);
  a.in.game = false;
  a.run(600);
  CHECK(a.on == 2);
  a.in.game = true;
  a.run(1);
  CHECK(a.on == -1);
  // Play over a game: the game is back at once
  a.keep(0);
  a.run(60);
  CHECK(a.on == 0);
  a.play();
  a.run(1);
  CHECK(a.on == -1 && a.p.game);
  // The game ends while something else has the screen: play gives the row its time
  Panel d("A=weather|10,clock|10");
  d.in.game = true;
  d.run(1);
  d.keep(1);
  d.in.hold = true;
  d.in.game = false;
  d.run(5);
  d.play();
  d.in.hold = false;
  d.run(9);
  CHECK(d.on == 1);
  d.run(2);
  CHECK(d.on == 0);
  // Kept as a game comes near, before the player has looked: it stays over it
  d.in.game = true;
  d.in.keep = 1;
  rot_keep_up(d.p, true);
  d.run(60);
  CHECK(d.on == 0 && d.p.now);
  d.play();
  d.run(1);
  CHECK(d.on == -1);
  // After a restart it is the first row up, whatever its place
  Panel b("A=weather|10,clock|10");
  b.in.keep = 2;
  b.run(1);
  CHECK(b.on == 1);
  // Its page taken for a moment: back, with no other row in between
  b.in.lost = true;
  b.run(1);
  CHECK(b.on == 1 && b.moves == 2);
  // Its picture deleted: the others take turns, and it has the panel again if it's back
  Panel c("A=lib:3|20,weather|10,clock|10");
  c.keep(0);
  CHECK(rot_kept_up(c.p, c.in.keep));
  c.in.can = 0b110;
  c.run(1);
  CHECK(c.on == 1);
  CHECK(!rot_kept_up(c.p, c.in.keep));  // what is up now is having its turn
  c.run(10);
  CHECK(c.on == 2);
  c.in.can = 0b111;
  c.run(1);
  CHECK(c.on == 0);
  CHECK(rot_kept_up(c.p, c.in.keep));
  CHECK(!rot_kept_up(c.p, 0));
  CHECK(rot_kept_up(RotPlay{}, 2));  // before the first row, or under a game
  // Moved: still kept. Taken out: the row in its place, in turn
  c.edit("A=weather|10,clock|10,lib:3|20");
  CHECK(c.in.keep == 3);
  c.run(600);
  CHECK(c.p.row == 2 && c.p.up);
  c.edit("A=weather|10,clock|10");
  CHECK(c.in.keep == 0);
  c.run(1);
  CHECK(c.on == 0);
  c.run(10);
  CHECK(c.on == 1);
}

static void test_keep_saved() {
  // Kept with the blob; none in one from before it, whose spare bytes are 0
  RotStore st = from("A=weather|60,lib:12|20,clock|30");
  st.playing = 1;
  st.held = 3;
  rot_sanitize(st);
  CHECK(st.held == 3);
  // A row from a newer firmware goes from above it: it is found in its new place
  st.list[0].row[0].kind = 99;
  rot_sanitize(st);
  CHECK(st.held == 2 && st.list[0].row[1].kind == (uint8_t) RotKind::CLOCK);
  // ... and when it is that row itself, or past the last, nothing is kept
  st.list[0].row[1].kind = 99;
  rot_sanitize(st);
  CHECK(st.held == 0 && st.playing == 1);
  st.held = 9;
  rot_sanitize(st);
  CHECK(st.held == 0);
  // Off: nothing is kept
  st.playing = 0;
  st.held = 1;
  rot_sanitize(st);
  CHECK(st.held == 0);
}

static void test_plays() {
  CHECK(!rot_plays(RotList{}) && !rot_plays(from("A=scoreboard|60").list[0]));
  CHECK(rot_plays(from("A=clock|60").list[0]) && rot_plays(from("A=lib:3|20").list[0]));
  CHECK(rot_plays(from("A=scoreboard|60,scoreboard|60").list[0]));
  RotStore st = from("A=scoreboard|60,clock|30");
  st.playing = 1;
  rot_parse("A=scoreboard|60", st);
  CHECK(st.playing == 0 && st.count == 1 && st.list[0].count == 1);
  // From flash, its other row one this firmware doesn't have
  RotStore old = from("A=scoreboard|60,clock|30");
  old.playing = 1;
  old.list[0].row[1].kind = 99;
  rot_sanitize(old);
  CHECK(old.playing == 0 && old.list[0].count == 1);
}

static void test_skips() {
  // A deleted picture is passed over, and one that comes back has its turn
  Panel a("A=weather|10,lib:12|10,clock|10");
  a.in.can = 0b101;
  a.run(11);
  CHECK(a.on == 2);
  a.in.can = 0b111;
  a.run(20);
  CHECK(a.on == 1);
  // Deleted while it is up
  a.in.can = 0b101;
  a.run(1);
  CHECK(a.on == 2);
  // The page was taken (a banner over Effects): on to the next row at once
  a.in.lost = true;
  a.run(1);
  CHECK(a.on == 0);
  // Nothing can go up: the Scoreboard, once
  a.in.can = 0;
  const int moves = a.moves;
  a.run(60);
  CHECK(a.on == -1 && a.moves == moves + 1);
  a.in.can = 0b111;
  a.run(1);
  CHECK(a.on == 1);
  // Nothing from the start
  Panel b("A=lib:9|10");
  b.in.can = 0;
  b.run(30);
  CHECK(b.on == -1 && b.moves == 1);
  // The only row, taken and back
  Panel c("A=effects|30");
  c.run(5);
  c.in.can = 0;
  c.in.lost = true;
  c.run(5);
  CHECK(c.on == -1);
  c.in.can = 1;
  c.run(1);
  CHECK(c.on == 0);
}

static void test_edit() {
  // The row up moves in the order and keeps the time it had left
  Panel a("A=weather|60,lib:12|60,clock|60");
  a.run(10);
  a.edit("A=clock|60,weather|60,lib:12|60");
  CHECK(a.p.row == 1 && a.p.up);
  a.run(48);
  CHECK(a.p.row == 1 && a.moves == 1);
  a.run(4);
  CHECK(a.p.row == 2 && a.moves == 2);
  // Its time cut short counts now
  a.edit("A=clock|60,weather|60,lib:12|5");
  a.run(6);
  CHECK(a.p.row == 0);
  // Taken out while it is up: the row now in its place is next
  a.edit("A=weather|60,lib:12|5");
  a.run(1);
  CHECK(a.on == 0 && a.l().row[0].kind == (uint8_t) RotKind::WEATHER);
  a.run(60);
  CHECK(a.on == 1);
  a.edit("A=weather|60");  // the last row, up, taken out
  a.run(1);
  CHECK(a.on == 0);
  // The same screen twice: the one up stays the one up
  Panel t("A=clock|10,weather|10,clock|60");
  t.run(25);
  CHECK(t.on == 2);
  t.edit("A=clock|10,weather|10,clock|60,flights|10");
  CHECK(t.p.row == 2);
  // ... with only its time changed, with a row like it taken out above it,
  // and with one like it, time and all, still above it
  t.edit("A=clock|10,weather|10,clock|45,flights|10");
  CHECK(t.p.row == 2 && t.moves == 3);
  t.edit("A=weather|10,clock|45,flights|10");
  CHECK(t.p.row == 1);
  Panel d("A=clock|10,weather|10,clock|10,flights|10");
  d.run(25);
  d.edit("A=flights|10,clock|10,weather|10,clock|10");
  CHECK(d.p.row == 3 && d.p.up && d.moves == 3);
  // Taken out with no other row that can go up: its picture comes down
  Panel only("A=lib:3|20,lib:4|20");
  only.in.can = 0b01;
  only.run(2);
  CHECK(only.on == 0);
  only.edit("A=lib:4|20");
  only.in.can = 0;
  only.run(1);
  CHECK(only.on == -1);
  // Taken out while Show now had it up over a game: the game comes back
  Panel g("A=weather|60,lib:12|20,clock|30");
  g.run(1);
  g.in.game = true;
  g.run(1);
  g.now(1);
  CHECK(g.on == 1);
  g.edit("A=weather|60,clock|30");
  g.run(1);
  CHECK(g.on == -1 && g.moves == 4);
  g.run(600);
  CHECK(g.moves == 4);
  g.in.game = false;
  g.run(1);
  CHECK(g.on == 1);
}

static void test_find() {
  const RotStore st = from("A=weather|60,lib:12|20,clock|30,lib:12|10");
  const RotList &l = st.list[0];
  CHECK(rot_find(l, 2, "") == 1 && rot_find(l, 5, "") == -1 && rot_find(l, 0, "") == -1);
  CHECK(rot_find(l, 4, "lib:12") == 3);  // the one tapped, of two the same
  CHECK(rot_find(l, 1, "lib:12") == 1);  // moved since the page drew it
  CHECK(rot_find(l, 9, "clock") == 2);
  CHECK(rot_find(l, 2, "lib:13") == -1);  // gone: not the row in its place
  CHECK(rot_find(l, 2, "standings") == -1);
}

static void test_showing() {
  // A screen the rotation puts up keeps the reads that see the next game
  // coming; the same screen picked by hand doesn't.
  for (const auto &p : kRotPages) {
    const Showing on = showing_now(p.option, false, false, false, false, true);
    CHECK(on == (p.kind == RotKind::BOARD ? Showing::BOARD : Showing::AUTO));
  }
  CHECK(showing_now("Clock", false, false, false, false, false) == Showing::PICKED);
  CHECK(showing_now("Weather", false, false, false, true, true) == Showing::AUTO);
}

static void test_set() {
  SetOp op;
  CHECK(parse_set("rots", "A=clock|30", op, 16) && op.kind == SetKind::ROTS && op.text == "A=clock|30");
  CHECK(parse_set("rots", "", op, 16) && op.kind == SetKind::ROTS);
  CHECK(parse_set("rot", "1", op, 16) && op.kind == SetKind::ROT && op.on);
  CHECK(parse_set("rot", "0", op, 16) && !op.on);
  CHECK(parse_set("rotgo", "1", op, 16) && op.kind == SetKind::ROT_GO && op.value == 1);
  CHECK(parse_set("rotgo", "16", op, 16) && op.value == kRotRows && op.text.empty());
  CHECK(parse_set("rotgo", "3:lib:12", op, 16) && op.value == 3 && op.text == "lib:12");
  for (const char *bad : {"0", "17", "-1", "", "x", "1.5", "17:clock", ":clock"})
    CHECK(!parse_set("rotgo", bad, op, 16));
  // Kept in the settings backup: the rows. Whether it plays isn't.
  CHECK(!set_key_once("rots") && setting_type("rots") == SettingType::TEXT);
  CHECK(parse_set("rothold", "0", op, 16) && op.kind == SetKind::ROT_HOLD && op.value == 0);
  CHECK(parse_set("rothold", "3:lib:12", op, 16) && op.kind == SetKind::ROT_HOLD && op.value == 3 && op.text == "lib:12");
  for (const char *bad : {"17", "-1", "", "x", "0:clock", ":clock"})
    CHECK(!parse_set("rothold", bad, op, 16));
  CHECK(set_key_once("rot") && set_key_once("rotgo") && set_key_once("rothold"));
}

// Whether the list ever gets to the Scoreboard, where a followed race would be
static void test_off_board() {
  const auto list = [](const char *text) {
    RotStore st{};
    rot_parse(text, st);
    return st.list[0];
  };
  const RotList both = list("A=clock|10,scoreboard|10,lib:3|20"), none = list("A=clock|10,weather|10");
  RotPlay p;
  p.up = true;
  CHECK(!rot_off_board(both, p, 0));  // on the clock now, the Scoreboard still to come
  CHECK(rot_off_board(none, p, 0));
  // The clock kept up, then the Scoreboard
  CHECK(rot_off_board(both, p, 1));
  p.row = 1;
  CHECK(!rot_off_board(both, p, 2));
  // The kept picture is gone and the others have their turns
  CHECK(!rot_off_board(both, p, 3));
  // A game has the panel, then a row asked for over it
  p.row = 0;
  p.up = false;
  p.game = true;
  CHECK(!rot_off_board(none, p, 1));
  p.up = p.now = true;
  CHECK(rot_off_board(none, p, 1));

  // Its only picture is gone: the Scoreboard is up in its place, with the
  // picture kept up too, until the picture can go up again
  for (uint8_t keep : {0, 1}) {
    Panel a("A=lib:3|20");
    a.in.keep = keep;
    CHECK(rot_off_board(a.l(), a.p, keep));  // turned on, nothing up yet
    a.run(5);
    CHECK(a.on == 0 && rot_off_board(a.l(), a.p, keep));
    a.in.can = 0;
    a.in.lost = true;
    a.run(1);
    CHECK(a.on == -1 && a.moves == 2);
    CHECK(!rot_off_board(a.l(), a.p, keep));
    a.run(600);
    CHECK(!rot_off_board(a.l(), a.p, keep));
    a.in.can = 1;
    a.run(1);
    CHECK(a.on == 0 && rot_off_board(a.l(), a.p, keep));
  }
  // The row up is taken out: it is on the screen until the next step
  Panel c("A=clock|30,weather|30");
  c.run(35);
  c.edit("A=clock|30");
  CHECK(c.p.left && rot_off_board(c.l(), c.p, 0));
}

int main() {
  test_off_board();
  test_text();
  test_saved();
  test_order();
  test_bad();
  test_wait_word();
  test_hold();
  test_game();
  test_show_now();
  test_keep();
  test_plays();
  test_keep_saved();
  test_skips();
  test_edit();
  test_find();
  test_showing();
  test_set();
  printf("rotation: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
