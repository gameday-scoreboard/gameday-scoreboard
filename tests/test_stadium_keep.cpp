// Host tests for which stadium's flyover file the panel reads and when the
// flyover is up (components/gameday/stadium_keep.h). Build with `make` in
// tests/. Times are worked out by hand from the file's three waits: the read
// 30 minutes before the listed kickoff, the flyover 5 minutes before, and
// both over 15 minutes after.
#include <cstdio>
#include <cstring>

#include "stadium_keep.h"

using namespace espn;

static int failures = 0;
#define CHECK(cond)                                          \
  do {                                                       \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

constexpr int64_t kKick = 1798999200;  // Sunday Jan 3 2027, 1:00 PM Eastern
constexpr uint32_t kAtt = 3687;        // ESPN's number for AT&T Stadium, read 12/31/2026

static FlyGame game() {
  FlyGame g;
  g.venue = kAtt;
  g.kickoff = kKick;
  g.nfl = true;
  g.pre = true;
  return g;
}

static void test_wanted() {
  const FlyGame g = game();
  CHECK(fly_wanted(true, true, g, kKick - 1801) == 0);
  CHECK(fly_wanted(true, true, g, kKick - 1800) == kAtt);
  CHECK(fly_wanted(true, true, g, kKick) == kAtt);
  CHECK(fly_wanted(true, true, g, kKick + 899) == kAtt);
  CHECK(fly_wanted(true, true, g, kKick + 900) == 0);
  CHECK(fly_wanted(true, true, g, kKick - 86400) == 0);
  // Switched off, a screen the files don't fit, no clock
  CHECK(fly_wanted(false, true, g, kKick - 60) == 0);
  CHECK(fly_wanted(true, false, g, kKick - 60) == 0);
  CHECK(fly_wanted(true, true, g, 0) == 0);
  FlyGame o = g;
  o.nfl = false;  // a college game in the same stadium
  CHECK(fly_wanted(true, true, o, kKick - 60) == 0);
  o = g;
  o.pre = false;  // started
  CHECK(fly_wanted(true, true, o, kKick - 60) == 0);
  o = g;
  o.venue = 0;  // ESPN named no stadium
  CHECK(fly_wanted(true, true, o, kKick - 60) == 0);
  o = g;
  o.kickoff = 0;  // no time set yet
  CHECK(fly_wanted(true, true, o, kKick - 60) == 0);
}

static void test_time() {
  FlyGame g = game();
  CHECK(!fly_time(g, kKick - 301));
  CHECK(fly_time(g, kKick - 300));
  CHECK(fly_time(g, kKick));
  CHECK(fly_time(g, kKick + 899));
  CHECK(!fly_time(g, kKick + 900));
  CHECK(!fly_time(g, 0));
  g.pre = false;
  CHECK(!fly_time(g, kKick - 10));
  g = game();
  g.kickoff = 0;
  CHECK(!fly_time(g, kKick - 10));
}

static void test_fits_and_name() {
  CHECK(fly_fits(128, 64));
  CHECK(!fly_fits(64, 64));
  CHECK(!fly_fits(192, 64));
  CHECK(!fly_fits(256, 64));
  CHECK(!fly_fits(128, 128));
  char name[kFlyNameMax];
  fly_name(kAtt, name, sizeof(name));
  CHECK(strcmp(name, "3687-128x64.gdfl") == 0);
  fly_name(999999999, name, sizeof(name));  // the biggest number the parser takes
  CHECK(strcmp(name, "999999999-128x64.gdfl") == 0);
}

// Colors as ESPN gave them for the NFL on 12/31/2026.
static void test_light() {
  CHECK(fly_light(0x002A5C, 0xB0B7BC) == 0xB0B7BC);  // Dallas: navy, so silver
  CHECK(fly_light(0xE31837, 0xFFB612) == 0xE31837);  // Kansas City: red
  CHECK(fly_light(0x4F2683, 0xFFC62F) == 0x4F2683);  // Minnesota: purple, brightness 60.8 of 255, just enough
  CHECK(fly_light(0x0B162A, 0xE64100) == 0xE64100);  // Chicago: navy, so orange
  CHECK(fly_light(0x000000, 0xA5ACAF) == 0xA5ACAF);  // Las Vegas: black, so silver
  CHECK(fly_light(0x000000, 0x000000) == 0xFFFFFF);
  CHECK(fly_light(0, 0) == 0xFFFFFF);  // no colors read
}

static void test_words() {
  char left[16], right[12];
  fly_words("NYG", "DAL", false, 299, left, sizeof(left), right, sizeof(right));
  CHECK(strcmp(left, "NYG @ DAL") == 0);
  CHECK(strcmp(right, "4:59") == 0);
  fly_words("KC", "PHI", true, 1800, left, sizeof(left), right, sizeof(right));
  CHECK(strcmp(left, "KC vs PHI") == 0);
  CHECK(strcmp(right, "30:00") == 0);
  fly_words("NYG", "DAL", false, 60, left, sizeof(left), right, sizeof(right));
  CHECK(strcmp(right, "1:00") == 0);
  fly_words("NYG", "DAL", false, 1, left, sizeof(left), right, sizeof(right));
  CHECK(strcmp(right, "0:01") == 0);
  fly_words("NYG", "DAL", false, 0, left, sizeof(left), right, sizeof(right));
  CHECK(strcmp(right, "KICKOFF") == 0);
  fly_words("NYG", "DAL", false, -600, left, sizeof(left), right, sizeof(right));
  CHECK(strcmp(right, "KICKOFF") == 0);
  // Names longer than any ESPN uses still fit the line, and so does a long wait
  fly_words("ABCDEFGH", "IJKLMNOP", true, 100 * 3600, left, sizeof(left), right, sizeof(right));
  CHECK(strcmp(left, "ABCD vs IJKL") == 0);
  CHECK(strcmp(right, "99:00") == 0);
  fly_words("", "", false, 5, left, sizeof(left), right, sizeof(right));
  CHECK(strcmp(left, " @ ") == 0);
}

// A stand-in for a file fly_open took: the keep only moves it about.
static FlyFile stand_in(PsBytes &b) {
  CHECK(b.alloc(64));
  FlyFile f;
  f.d = b.data();
  f.n = 64;
  f.frames = 2;
  return f;
}

static void test_keep_holds_one() {
  FlyKeep k;
  CHECK(k.held() == 0);
  CHECK(k.file(kAtt) == nullptr);
  CHECK(!k.due(0, 1000));
  CHECK(k.due(kAtt, 1000));
  PsBytes b;
  const FlyFile f = stand_in(b);
  const uint8_t *bytes = f.d;
  k.take(kAtt, kKick + 900, b, f);
  CHECK(b.empty());  // the keep has them now
  CHECK(k.held() == kAtt);
  CHECK(k.file(kAtt) != nullptr && k.file(kAtt)->d == bytes);
  CHECK(k.file(3874) == nullptr);
  CHECK(k.file(0) == nullptr);
  // Another game takes its turn on the board: the first stadium stays
  CHECK(!k.due(3874, 2000));
  CHECK(!k.due(kAtt, 2000));
  k.tick(true, kKick + 899);
  CHECK(k.held() == kAtt);
  k.tick(true, 0);  // the clock was lost: kept
  CHECK(k.held() == kAtt);
  k.tick(true, kKick + 900);
  CHECK(k.held() == 0);
  CHECK(k.file(kAtt) == nullptr);
  CHECK(k.due(3874, 3000));
  // Its game started: gone, whatever the clock says. Another stadium's game
  // starting leaves it.
  PsBytes b3;
  k.take(kAtt, kKick + 900, b3, stand_in(b3));
  k.tick(true, kKick - 30, 3874);
  CHECK(k.held() == kAtt);
  k.tick(true, kKick - 30, 0);
  CHECK(k.held() == kAtt);
  k.tick(true, kKick - 30, kAtt);
  CHECK(k.held() == 0);
  // A file that was whole and still wouldn't draw: not read again for six
  // hours, as a stadium with none. Another stadium is still asked for.
  {
    FlyKeep bad;
    PsBytes b4;
    bad.take(kAtt, kKick + 900, b4, stand_in(b4));
    bad.drop();
    CHECK(bad.none(kAtt, 5000) == kFlyNoneMs);
    CHECK(!bad.due(kAtt, 5000 + 60000));
    CHECK(!bad.due(kAtt, 5000 + kFlyNoneMs - 1));
    CHECK(bad.due(kAtt, 5000 + kFlyNoneMs));
    CHECK(bad.due(3874, 5000 + 60000));
  }
  // A run of failed reads ends when the server answers, even with "no file"
  // for another stadium: the next failure waits the shortest wait again.
  // (The first wait is 15 to 30 s; five failures in a row reach minutes.)
  {
    FlyKeep run;
    uint32_t last = 0;
    for (int i = 0; i < 5; i++)
      last = run.failed(kAtt, 500, false, 0, 1000, 77);
    CHECK(last >= 240000);
    run.failed(3798, 404, false, 0, 1000, 77);
    CHECK(run.due(kAtt, 1001));  // and the wait itself is over
    CHECK(run.failed(kAtt, 0, false, 0, 2000, 77) <= 30000);
  }
  // So does a run whose last wait ended over an hour ago, once age() has
  // looked; one that ended a minute ago goes on growing.
  {
    FlyKeep run;
    uint32_t last = 0;
    for (int i = 0; i < 5; i++)
      last = run.failed(kAtt, 500, false, 0, 1000, 77);
    run.age(1000 + last + 60000);
    CHECK(run.due(kAtt, 1000 + last + 60000));
    CHECK(run.failed(kAtt, 500, false, 0, 1000 + last + 60000, 77) > last);
    FlyKeep old;
    for (int i = 0; i < 5; i++)
      last = old.failed(kAtt, 500, false, 0, 1000, 77);
    old.age(1000 + last + kFlyFreshMs);
    CHECK(old.failed(kAtt, 500, false, 0, 1000 + last + kFlyFreshMs, 77) <= 30000);
  }
  // "No file" is forgotten after its six hours, so it can't come back when
  // millis() wraps: 4,000,000,000 ms plus 2^32 is the same number again.
  {
    FlyKeep wrap;
    wrap.none(kAtt, 4000000000u);
    CHECK(!wrap.due(kAtt, 4000000000u + 1000));
    wrap.age(4000000000u + kFlyNoneMs - 1);
    CHECK(!wrap.due(kAtt, 4000000000u + kFlyNoneMs - 1));
    wrap.age(4000000000u + kFlyNoneMs);
    CHECK(wrap.due(kAtt, 4000000000u + kFlyNoneMs));
    CHECK(wrap.due(kAtt, 4000000000u + 1000));  // 49.7 days later
  }
  // Switched off: gone at once
  PsBytes b2;
  k.take(kAtt, kKick + 900, b2, stand_in(b2));
  k.tick(false, kKick - 60);
  CHECK(k.held() == 0);
}

static void test_keep_waits() {
  constexpr uint32_t kSixHours = 6u * 60 * 60 * 1000;
  FlyKeep k;
  // The server has no file for the stadium: six hours, for that stadium only
  CHECK(k.failed(kAtt, 404, false, 0, 5000, 77) == kSixHours);
  CHECK(!k.due(kAtt, 5001));
  CHECK(!k.due(kAtt, 5000 + kSixHours - 1));
  CHECK(k.due(kAtt, 5000 + kSixHours));
  CHECK(k.due(3874, 5001));
  // It remembers the last four
  for (uint32_t v = 1; v <= 4; v++)
    k.failed(100 + v, 404, false, 0, 6000, 77);
  CHECK(k.due(kAtt, 6001));
  for (uint32_t v = 1; v <= 4; v++)
    CHECK(!k.due(100 + v, 6001));
  // No answer: every stadium waits, longer each time, and a file ends it
  FlyKeep n;
  const uint32_t first = n.failed(kAtt, 0, false, 0, 10000, 77);
  CHECK(first > 0 && first < kSixHours);
  CHECK(!n.due(kAtt, 10000 + first - 1));
  CHECK(!n.due(3874, 10000 + first - 1));
  CHECK(n.due(kAtt, 10000 + first));
  const uint32_t second = n.failed(kAtt, 500, false, 0, 20000, 77);
  CHECK(second > first);
  // The server asks for a longer wait
  const uint32_t asked = n.failed(kAtt, 429, true, 600000, 30000, 77);
  CHECK(asked >= 600000);
  PsBytes b;
  n.take(kAtt, kKick, b, stand_in(b));
  n.drop();
  CHECK(n.due(kAtt, 30001));
  // A failure at the moment millis() reads 0 still starts its wait
  FlyKeep z;
  const uint32_t w = z.failed(kAtt, 0, false, 0, 0, 77);
  CHECK(!z.due(kAtt, w - 1));
}

int main() {
  test_wanted();
  test_time();
  test_fits_and_name();
  test_light();
  test_words();
  test_keep_holds_one();
  test_keep_waits();
  if (failures != 0) {
    printf("%d FAILED\n", failures);
    return 1;
  }
  printf("stadium keep: all passed\n");
  return 0;
}
