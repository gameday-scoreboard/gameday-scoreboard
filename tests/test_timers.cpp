// Host tests for Timers: where a timer, a workout and a poker night stand at
// any moment, what a press of the remote and a phone do, a power cut
// (components/gameday/timers.h) and what is drawn on every screen size
// (timers_draw.h). Build with `make` in tests/.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "ArduinoJson.h"
#include "timers.h"
#include "timers_draw.h"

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

static bool same(const char *a, const char *b) { return a != nullptr && strcmp(a, b) == 0; }
constexpr uint32_t kEpoch = 1790000000;

struct Rig {
  TimerSet t;
  TimerRun r;
  uint32_t now{5000}, epoch{kEpoch};
  void wait(uint32_t ms) {
    now += ms;
    if (epoch != 0)
      epoch = kEpoch + (now - 5000) / 1000;
    timer_tick(t, r, now);
  }
  const char *post(const TimerArgs &a) { return timer_request(t, r, a, now, epoch); }
  const char *act(const char *what) {
    TimerArgs a;
    a.act = what;
    return post(a);
  }
  const char *add(const char *n) {
    TimerArgs a;
    a.act = "add";
    a.n = n;
    return post(a);
  }
  TimerNow at() const { return timer_now(t, r, now); }
};

static TimerArgs start(const char *kind) {
  TimerArgs a;
  a.act = "start";
  a.kind = kind;
  return a;
}

static void test_timer() {
  Rig g;
  TimerArgs a = start("timer");
  a.secs = "90";
  a.name = "pizza";
  CHECK(g.post(a) == nullptr);
  CHECK(g.t.on && g.t.running && strcmp(g.t.name, "PIZZA") == 0);
  CHECK(g.at().phase == TimerPhase::COUNT && g.at().left_s() == 90);
  g.wait(1);
  CHECK(g.at().left_s() == 90);  // 1:30 stands for its whole second
  g.wait(999);
  CHECK(g.at().left_s() == 89);
  g.wait(88000);
  CHECK(g.at().left_s() == 1);
  g.wait(999);
  CHECK(g.at().left_s() == 1 && g.at().phase == TimerPhase::COUNT);
  g.wait(1);
  CHECK(g.at().phase == TimerPhase::DONE);
  // A minute more, eleven seconds after it was done, is a minute from now.
  g.wait(11000);
  CHECK(g.add("60") == nullptr);
  CHECK(g.at().phase == TimerPhase::COUNT && g.at().left_s() == 60);
  g.wait(60000);
  CHECK(g.at().phase == TimerPhase::DONE);
  g.wait(kTimerOverMs - 1);
  CHECK(g.t.on);
  g.wait(1);
  CHECK(!g.t.on && !g.t.running);
  // The next one starts at what was asked for, not with the minute added.
  CHECK(g.act("start") == nullptr);
  CHECK(g.at().left_s() == 90 && strcmp(g.t.name, "PIZZA") == 0);
  a = start(nullptr);
  a.name = "";
  CHECK(g.post(a) == nullptr && g.t.name[0] == '\0');
}

static void test_pause() {
  Rig g;
  TimerArgs a = start("timer");
  a.secs = "300";
  g.post(a);
  g.wait(100500);
  CHECK(g.act("pause") == nullptr);
  CHECK(!g.t.running && g.t.began == 0);
  g.wait(1000000);
  CHECK(g.at().left_s() == 200);
  CHECK(g.act("pause") == nullptr && g.at().left_s() == 200);  // twice is once
  CHECK(g.act("resume") == nullptr);
  g.wait(500);
  CHECK(g.at().left_s() == 199);
  CHECK(g.act("resume") == nullptr && g.at().left_s() == 199);
  CHECK(same(g.act("next"), "A timer has no rounds."));
  g.act("pause");
  g.wait(kTimerPausedMs - 1);
  CHECK(g.t.on);
  g.wait(1);
  CHECK(!g.t.on);  // paused and forgotten
}

static void test_workout() {
  Rig g;
  TimerArgs a = start("workout");
  a.work = "40";
  a.rest = "20";
  a.rounds = "3";
  CHECK(g.post(a) == nullptr);
  // By hand: ready to 10, work to 50, rest to 70, work to 110, rest to 130, work to 170, done.
  struct Row {
    int s;
    TimerPhase p;
    int round, left;
  };
  const Row rows[] = {{0, TimerPhase::READY, 1, 10}, {9, TimerPhase::READY, 1, 1},   {10, TimerPhase::WORK, 1, 40},
                      {49, TimerPhase::WORK, 1, 1},  {50, TimerPhase::REST, 1, 20},  {69, TimerPhase::REST, 1, 1},
                      {70, TimerPhase::WORK, 2, 40}, {110, TimerPhase::REST, 2, 20}, {130, TimerPhase::WORK, 3, 40},
                      {169, TimerPhase::WORK, 3, 1}, {170, TimerPhase::DONE, 3, 0}};
  for (const Row &row : rows) {
    const TimerNow n = timer_at(g.t, row.s * 1000);
    CHECK(n.phase == row.p);
    CHECK(n.round == row.round);
    CHECK((int) n.left_s() == row.left);
  }
  // Next goes to the start of what comes, ready to done, running or not.
  const TimerPhase order[] = {TimerPhase::WORK, TimerPhase::REST, TimerPhase::WORK,
                              TimerPhase::REST, TimerPhase::WORK, TimerPhase::DONE};
  g.act("pause");
  for (TimerPhase p : order) {
    g.wait(700);
    CHECK(g.act("next") == nullptr);
    CHECK(g.at().phase == p && g.at().into_ms == 0 && !g.t.running);
  }
  CHECK(same(g.act("next"), "The timer is done."));
  CHECK(same(g.act("resume"), "The timer is done."));
  CHECK(same(g.add("60"), "Only a timer takes more time."));

  // No rest: work after work, a round at a time.
  a.rest = "0";
  g.post(a);
  CHECK(timer_at(g.t, 50000).phase == TimerPhase::WORK && timer_at(g.t, 50000).round == 2);
  CHECK(timer_at(g.t, 129999).phase == TimerPhase::WORK && timer_at(g.t, 130000).phase == TimerPhase::DONE);
}

static void test_poker() {
  Rig g;
  TimerArgs a = start("poker");
  a.mins = "20";
  a.chip = "25";
  CHECK(g.post(a) == nullptr);
  const uint32_t want[] = {25, 50, 75, 100, 150, 200, 300, 400, 500, 750, 1000, 1500, 2000, 3000, 4000, 5000};
  for (int i = 0; i < 16; i++) {
    const TimerNow n = timer_at(g.t, i * 20u * 60000u);
    CHECK(n.phase == TimerPhase::LEVEL && n.round == i + 1 && n.left_s() == 1200);
    CHECK(timer_blind(g.t, n.round) == want[i]);
  }
  // The last level stays, at 0:00.
  const TimerNow end = timer_at(g.t, 16 * 20 * 60000 + 5000);
  CHECK(end.phase == TimerPhase::LEVEL && end.round == 16 && end.left_s() == 0);
  for (int i = 0; i < 40; i++)
    CHECK(g.act("next") == nullptr);
  CHECK(g.at().round == 16);
  CHECK(timer_ran(g.t, g.r, g.now) == timer_total_ms(g.t));
}

static void test_press() {
  Rig g;
  g.t.secs = 60;
  timer_press(g.t, g.r, g.now, g.epoch);
  CHECK(g.t.on && g.t.running);
  g.wait(20000);
  timer_press(g.t, g.r, g.now, g.epoch);
  CHECK(!g.t.running && g.at().left_s() == 40);
  g.wait(5000);
  timer_press(g.t, g.r, g.now, g.epoch);
  CHECK(g.t.running && g.at().left_s() == 40);
  g.wait(41000);
  CHECK(g.at().phase == TimerPhase::DONE);
  timer_press(g.t, g.r, g.now, g.epoch);
  CHECK(!g.t.on);
  timer_press(g.t, g.r, g.now, g.epoch);
  CHECK(g.t.on && g.at().left_s() == 60);
}

// What flash holds, read by a panel that has just started.
static Rig cut(const Rig &g, uint32_t away_s, bool clock = true) {
  Rig n;
  n.t = g.t;
  n.now = 1234;
  n.epoch = clock ? g.epoch + away_s : 0;
  return n;
}

static void test_power_cut() {
  Rig g;
  TimerArgs a = start("timer");
  a.secs = "7200";
  g.post(a);
  g.wait(600000);
  Rig n = cut(g, 300);
  CHECK(!timer_restore(n.t, n.r, n.now, 0));  // the clock isn't set yet
  CHECK(timer_restore(n.t, n.r, n.now, n.epoch));
  CHECK(n.t.running && n.at().left_s() == 7200 - 900);
  // Off for good: done, and it put itself away.
  n = cut(g, 30u * 86400u);
  CHECK(timer_restore(n.t, n.r, n.now, n.epoch));
  CHECK(timer_tick(n.t, n.r, n.now) && !n.t.on);
  // Done two minutes ago: says so.
  n = cut(g, 7200 - 600 + 120);
  timer_restore(n.t, n.r, n.now, n.epoch);
  CHECK(!timer_tick(n.t, n.r, n.now) && n.at().phase == TimerPhase::DONE && n.at().into_ms / 1000 == 120);
  // A clock that went back never gives time back past the last press.
  g.act("pause");
  g.act("resume");
  n = cut(g, 0);
  n.epoch = kEpoch - 1000;
  timer_restore(n.t, n.r, n.now, n.epoch);
  CHECK(n.at().left_s() == 6600);
  // Paused stays paused.
  g.act("pause");
  n = cut(g, 5000);
  CHECK(timer_restore(n.t, n.r, n.now, 0) && !n.t.running && n.at().left_s() == 6600);
  CHECK(!timer_tick(n.t, n.r, n.now));
  // Started while nobody knew the time: waits where it was last started.
  Rig b;
  b.epoch = 0;
  b.post(a);
  CHECK(b.t.began == 0);
  n = cut(b, 0, false);
  CHECK(timer_restore(n.t, n.r, n.now, 0) && !n.t.running && n.at().left_s() == 7200);
  // Everything running at once is what a new panel has: nothing.
  TimerSet none;
  TimerRun r;
  CHECK(timer_valid(none) && timer_restore(none, r, 5, 0) && !none.on);
}

static void test_shows() {
  Rig g;
  TimerArgs a = start("timer");
  a.secs = "600";
  a.quiet = "1";
  g.post(a);
  CHECK(timer_shows(g.t, g.r, g.now));
  g.wait(kTimerPeekMs);
  CHECK(!timer_shows(g.t, g.r, g.now));
  CHECK(g.add("60") == nullptr);
  CHECK(timer_shows(g.t, g.r, g.now));
  g.wait(660000 - kTimerPeekMs - kTimerLastMs - 1);
  CHECK(!timer_shows(g.t, g.r, g.now));
  g.wait(1);
  CHECK(timer_shows(g.t, g.r, g.now));
  g.wait(kTimerLastMs + 1000);
  CHECK(g.at().phase == TimerPhase::DONE && timer_shows(g.t, g.r, g.now));
  // quiet is the kitchen timer's only.
  g.post(start("workout"));
  g.wait(100000);
  CHECK(g.t.quiet && timer_shows(g.t, g.r, g.now));
  g.act("end");
  CHECK(!timer_shows(g.t, g.r, g.now));
}

static void test_refused() {
  Rig g;
  const TimerSet was = g.t;
  auto refused = [&](TimerArgs a, const char *why) {
    CHECK(same(g.post(a), why));
    CHECK(memcmp(&g.t, &was, sizeof(was)) == 0);
  };
  refused({}, "do is required");
  for (const char *d : {"pause", "resume", "next", "add"}) {
    TimerArgs a;
    a.act = d;
    a.n = "60";
    refused(a, "No timer is running.");
  }
  TimerArgs a;
  a.act = "Start";
  refused(a, "unknown do");
  refused(start("egg"), "kind is timer, workout or poker");
  const char *const over = "A timer runs from 1 second to 9 hours 59 minutes.";
  for (const char *s : {"0", "-5", "35941", "ten", "5.5", "99999999999999"}) {
    a = start("timer");
    a.secs = s;
    refused(a, over);
  }
  a = start("workout");
  a.work = "0";
  refused(a, "Work is 1 second to an hour.");
  a = start("workout");
  a.rest = "3601";
  refused(a, "Rest is up to an hour, or 0 for none.");
  a = start("workout");
  a.rounds = "51";
  refused(a, "1 to 50 rounds.");
  a = start("poker");
  a.mins = "0";
  refused(a, "A level is 1 to 60 minutes.");
  a = start("poker");
  a.chip = "20";
  refused(a, "The smallest chip is 1, 5, 10, 25, 50 or 100.");
  a = start("timer");
  a.quiet = "2";
  refused(a, "quiet is 0 or 1");
  // The last bad one of several still changes nothing.
  a = start("workout");
  a.work = "50";
  a.rounds = "0";
  refused(a, "1 to 50 rounds.");

  a = start("timer");
  a.secs = "35940";
  CHECK(g.post(a) == nullptr);
  CHECK(same(g.add("1"), "A timer runs up to 9 hours 59 minutes."));
  CHECK(same(g.add("0"), "n is 1 to 3600 seconds") && same(g.add(nullptr), "n is 1 to 3600 seconds"));
  CHECK(g.at().left_s() == 35940);
}

static void test_json() {
  Rig g;
  g.t.kind = (uint8_t) TimerKind::POKER;
  g.t.mins = 60;
  g.t.chip = 100;
  snprintf(g.t.name, sizeof(g.t.name), "\"\"\"\"\"\"\"\"\"\"");
  g.t.secs = g.t.extra = 35940;
  g.t.work = g.t.rest = 3600;
  g.t.rounds = 50;
  timer_start(g.t, g.r, g.now, g.epoch);
  timer_put(g.t, g.r, 15u * 3600000u, true, g.now, g.epoch);
  char out[kTimerJsonMax];
  const size_t n = timer_json(out, sizeof(out), g.t, g.r, g.now);
  CHECK(n < 290);
  JsonDocument doc;
  CHECK(deserializeJson(doc, out) == DeserializationError::Ok);
  CHECK(doc["blind"] == 20000 && doc["round"] == 16 && doc["phase"] == "level" && doc["left"] == 3600);
  CHECK(strlen(doc["name"]) == 10);
  g.act("end");
  timer_json(out, sizeof(out), g.t, g.r, g.now);
  CHECK(deserializeJson(doc, out) == DeserializationError::Ok);
  CHECK(doc["on"] == false && doc["left"] == 0 && doc["phase"] == "" && doc["rounds"] == 50);
}

static void test_text() {
  auto text = [](uint32_t s) {
    char b[12];
    timer_text(b, sizeof(b), s);
    return std::string(b);
  };
  CHECK(text(0) == "0:00" && text(59) == "0:59" && text(60) == "1:00" && text(5999) == "99:59");
  CHECK(text(6000) == "1:40" && text(6001) == "1:41" && text(35940) == "9:59" && text(9000) == "2:30");
}

// Every picture, on every size: nothing outside the frame, ink where there
// should be some, and the time clear of what is over and under it.
static void test_draw() {
  const int sizes[][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
  for (const auto &s : sizes) {
    const int w = s[0], h = s[1], stride = w + 3, guard = 4;
    for (int kind = 0; kind < 3; kind++)
      for (int chip : {1, 25, 100})
        for (int named = 0; named < 2; named++)
          for (int run = 0; run < 2; run++) {
            TimerSet t;
            t.on = 1;
            t.running = (uint8_t) run;
            t.kind = (uint8_t) kind;
            t.chip = (uint8_t) chip;
            t.secs = 35940;
            t.rounds = chip == 1 ? 1 : chip == 25 ? 8 : 50;
            if (named)
              snprintf(t.name, sizeof(t.name), "WWWWWWWWWW");
            const uint32_t total = timer_total_ms(t);
            for (uint32_t ran : {0u, 300u, 9000u, 15000u, 45000u, 60000u, total / 2, total - 6000000u, total - 5000000u,
                                 total - 700000u, total - 2000u, total, total + 300u, total + 200000u}) {
              if (ran > total + 200000u)
                continue;  // shorter than that
              std::vector<uint16_t> px((size_t) stride * (h + 2 * guard), 0xBEEF);
              CelebFrame f;
              f.px = px.data() + guard * stride;
              f.w = w;
              f.h = h;
              f.stride = stride;
              timer_draw(f, t, timer_at(t, ran));
              bool out = false;
              int ink = 0;
              for (int y = 0; y < h + 2 * guard; y++)
                for (int x = 0; x < stride; x++) {
                  const uint16_t p = px[y * stride + x];
                  if (y < guard || y >= h + guard || x >= w)
                    out = out || p != 0xBEEF;
                  else
                    ink += p != 0;
                }
              CHECK(!out);
              CHECK(ink > w * 11);
              // The row under the bar is empty
              const int bar = h >= 128 ? 20 : w >= 128 ? 15 : 11;
              int under = 0;
              for (int x = 0; x < w; x++)
                under += f.px[bar * f.stride + x] != 0;
              CHECK(under == 0);
            }
          }
  }
  // The picture changes once a second, and with the blink, and no more.
  Rig g;
  g.t.secs = 60;
  timer_start(g.t, g.r, g.now, g.epoch);
  int changes = 0;
  uint32_t last = 0;
  for (int i = 0; i < 1000; i++) {
    const uint32_t key = timer_picture_key(g.t, g.at());
    CHECK(key != 0);
    changes += key != last;
    last = key;
    g.now += 10;
  }
  CHECK(changes == 10 || changes == 11);
}

int main() {
  test_timer();
  test_pause();
  test_workout();
  test_poker();
  test_press();
  test_power_cut();
  test_shows();
  test_refused();
  test_json();
  test_text();
  test_draw();
  printf("timers: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
