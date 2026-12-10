// Team colors in the effects and the holiday effects
// (components/gameday/fx_theme.h): the color slots, the date table and the
// holiday's start, switch, end and hand pick. And the effect kept through a
// restart (components/gameday/fx_kept.h).
#include <cstdio>
#include <cstring>

#include "fx_kept.h"
#include "fx_theme.h"

using namespace espn;

namespace {

int checks = 0;
int failures = 0;

#define TCHECK(cond, ...)                         \
  do {                                            \
    checks++;                                     \
    if (!(cond)) {                                \
      failures++;                                 \
      printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      printf(__VA_ARGS__);                        \
      printf("\n");                               \
    }                                             \
  } while (0)

void test_lift() {
  TCHECK(fx_lift(0x000000) == 0xFFFFFF, "black draws white");
  TCHECK(fx_lift(0xE31837) == 0xE31837, "a bright color stays");
  // Navy 0x0B1C3A: blue 0x3A lifted to 0xC0, the rest in step.
  TCHECK(fx_lift(0x0B1C3A) == ((0x0B * 0xC0 / 0x3A) << 16 | (0x1C * 0xC0 / 0x3A) << 8 | 0xC0), "navy lifted");
  TCHECK(fx_second(0xE31837) == 0xFFFFFF, "white next to red");
  TCHECK(fx_second(0xF0F0F0) == 0xFFD000, "gold next to near white");
}

void test_slots() {
  // Between games: team, then white.
  FxSlots s = fx_team_slots(0xE31837, false, 0x002A5C, false);
  TCHECK(s.c[0] == 0xE31837 && s.c[1] == 0xFFFFFF && s.c[2] == 0, "between games %06X %06X %06X",
         (unsigned) s.c[0], (unsigned) s.c[1], (unsigned) s.c[2]);
  // Live: the opponent's color, lifted.
  s = fx_team_slots(0xE31837, true, 0x002A5C, false);
  TCHECK(s.c[0] == 0xE31837 && s.c[1] == fx_lift(0x002A5C) && s.c[2] == 0, "live has the opponent");
  // An effect with a background slot keeps it black.
  s = fx_team_slots(0xE31837, true, 0x002A5C, true);
  TCHECK(s.c[0] == 0xE31837 && s.c[1] == 0 && s.c[2] == fx_lift(0x002A5C), "background stays black");
  // Same colors on both sides: the second is white.
  s = fx_team_slots(0x002A5C, true, 0x002A5C, false);
  TCHECK(s.c[1] == 0xFFFFFF, "same color twice");
  // A black team draws white, and its second is then gold.
  s = fx_team_slots(0x000000, false, 0, false);
  TCHECK(s.c[0] == 0xFFFFFF && s.c[1] == 0xFFD000, "black team");
  TCHECK(fx_wled_slots().c[0] == 0xFFA000 && fx_wled_slots().c[1] == 0, "WLED's own");
}

void test_dates() {
  TCHECK(holiday_on(7, 4) >= 0 && strcmp(kHolidays[holiday_on(7, 4)].name, "July 4") == 0, "July 4");
  TCHECK(holiday_on(7, 3) < 0 && holiday_on(7, 5) < 0, "around July 4");
  TCHECK(holiday_on(10, 31) >= 0 && strcmp(kHolidays[holiday_on(10, 31)].effect, "PS Ghost Rider") == 0,
         "Halloween");
  TCHECK(holiday_on(10, 30) < 0 && holiday_on(11, 1) < 0, "around Halloween");
  for (int d = 24; d <= 26; d++)
    TCHECK(holiday_on(12, d) >= 0 && strcmp(kHolidays[holiday_on(12, d)].name, "Christmas") == 0, "Dec %d", d);
  TCHECK(holiday_on(12, 23) < 0 && holiday_on(12, 27) < 0, "around Christmas");
  TCHECK(holiday_on(0, 0) < 0, "no date");
  TCHECK(holiday_on(4, 31) < 0, "an ordinary day");
}

void test_steps() {
  const int xmas = holiday_on(12, 25), h = holiday_on(10, 31);
  HolState s;
  int to = 0;
  // No holiday, or the switch off, or the page not up: nothing.
  TCHECK(holiday_step(s, true, true, true, -1, to) == HolStep::NONE && to == -1, "no holiday");
  TCHECK(holiday_step(s, false, true, true, xmas, to) == HolStep::NONE, "switch off");
  TCHECK(holiday_step(s, true, false, false, xmas, to) == HolStep::NONE, "page down");
  // The page goes up on Christmas: start, once.
  TCHECK(holiday_step(s, true, true, true, xmas, to) == HolStep::START && to == xmas, "start");
  TCHECK(holiday_step(s, true, true, true, xmas, to) == HolStep::NONE, "once");
  // A made-up run from one holiday straight into another keeps the saved settings.
  TCHECK(holiday_step(s, true, true, true, h, to) == HolStep::SWITCH && to == h, "switch");
  // The day ends with the page up: the owner's settings come back.
  TCHECK(holiday_step(s, true, true, true, -1, to) == HolStep::END && s.up == -1, "day ends");
  TCHECK(holiday_step(s, true, true, true, -1, to) == HolStep::NONE, "ended once");
  // The switch turned off during it ends it too.
  TCHECK(holiday_step(s, true, true, true, xmas, to) == HolStep::START, "start again");
  TCHECK(holiday_step(s, false, true, true, xmas, to) == HolStep::END, "switch off ends it");
  // The page coming down ends it.
  TCHECK(holiday_step(s, true, true, true, xmas, to) == HolStep::START, "start for the page");
  TCHECK(holiday_step(s, true, false, false, xmas, to) == HolStep::END, "page down ends it");
  TCHECK(holiday_step(s, true, false, false, xmas, to) == HolStep::NONE, "page down once");
  // A hand pick: no restore, no holiday until the next stretch.
  TCHECK(!holiday_hand_pick(s), "no holiday up, not a holiday hand pick");
  TCHECK(holiday_step(s, true, true, true, xmas, to) == HolStep::START, "up for the pick");
  TCHECK(holiday_hand_pick(s) && s.up == -1 && s.dropped, "hand pick");
  TCHECK(holiday_step(s, true, true, true, xmas, to) == HolStep::NONE, "stays the owner's");
  TCHECK(holiday_step(s, true, false, false, xmas, to) == HolStep::NONE && !s.dropped,
         "stretch ends, nothing to put back");
  TCHECK(holiday_step(s, true, true, true, xmas, to) == HolStep::START, "next stretch has it again");
  // A card's turn takes the page down and back up inside one stretch: the
  // pick stays, as many times as a card comes by.
  TCHECK(holiday_hand_pick(s), "hand pick before the cards");
  for (int card = 0; card < 3; card++) {
    TCHECK(holiday_step(s, true, true, false, xmas, to) == HolStep::NONE, "card %d up", card);
    TCHECK(holiday_step(s, true, true, true, xmas, to) == HolStep::NONE && s.up == -1, "the pick after card %d", card);
  }
  // The stretch ends while a card is up, then the next one starts.
  TCHECK(holiday_step(s, true, true, false, xmas, to) == HolStep::NONE, "a last card");
  TCHECK(holiday_step(s, true, false, false, xmas, to) == HolStep::NONE, "the stretch ends under it");
  TCHECK(holiday_step(s, true, true, true, xmas, to) == HolStep::START, "the next stretch's holiday");
  // With no pick, the holiday goes down for a card and comes back after it.
  TCHECK(holiday_step(s, true, true, false, xmas, to) == HolStep::END, "a card over the holiday");
  TCHECK(holiday_step(s, true, true, true, xmas, to) == HolStep::START, "the holiday after the card");
  // A pick lasts for its own holiday: a baseball owner's one stretch runs from
  // Halloween past Christmas. The page is up or down when the day ends.
  for (int up = 0; up < 2; up++) {
    HolState o;
    TCHECK(holiday_step(o, true, true, true, h, to) == HolStep::START, "Halloween, page %d", up);
    TCHECK(holiday_hand_pick(o), "the Halloween pick, page %d", up);
    TCHECK(holiday_step(o, true, true, true, h, to) == HolStep::NONE, "stays on Halloween, page %d", up);
    TCHECK(holiday_step(o, true, true, up != 0, -1, to) == HolStep::NONE, "stays on November 1, page %d", up);
    TCHECK(holiday_step(o, true, true, true, -1, to) == HolStep::NONE, "stays in November, page %d", up);
    TCHECK(holiday_step(o, true, true, true, xmas, to) == HolStep::START && to == xmas, "Christmas, page %d", up);
  }
}

// A panel's effect controls, doing what wled_fx's engine does: every start is
// on Matrix, an effect brings its own speed and intensity, and one set by
// hand carries over to the next effect. The defaults are made up, and differ.
struct FakePanel {
  const char *effect = "Matrix";
  int speed = 10, intensity = 20;
  bool speed_set = false, intensity_set = false;
  FxKeeper keeper;
  uint32_t ms = 0;
  FxKept *flash;
  int writes = 0;

  FakePanel(FxKept &f, Restart why) : flash(&f) {
    if (fx_kept_comes_back(f, why))
      fx_kept_restore(
          f, [this](const char *e) { return this->pick(e); }, [this]() { return this->speed; },
          [this](int v) { this->set_speed(v); }, [this]() { return this->intensity; },
          [this](int v) { this->set_intensity(v); });
    keeper.last = fx_kept(effect, speed, intensity);
  }
  bool pick(const char *name) {
    static const struct {
      const char *name;
      int speed, intensity;
    } kAll[] = {{"Matrix", 10, 20}, {"Plasma Ball", 30, 40}, {"Rain", 50, 60}};
    for (auto &e : kAll)
      if (strcmp(e.name, name) == 0) {
        effect = e.name;
        if (!speed_set)
          speed = e.speed;
        if (!intensity_set)
          intensity = e.intensity;
        return true;
      }
    return false;
  }
  void set_speed(int v) { speed = v, speed_set = true; }
  void set_intensity(int v) { intensity = v, intensity_set = true; }
  // The panel's check, four times a second
  void run(uint32_t for_ms, bool busy = false) {
    for (uint32_t end = ms + for_ms; ms != end; ms += 250) {
      FxKept now = fx_kept(effect, speed, intensity);
      if (fx_keep_step(keeper, now, busy, ms)) {
        *flash = now;
        writes++;
      }
    }
  }
  // Reboot or an update install: the firmware's last look on the way down
  void shutdown(bool busy = false) {
    FxKept now = fx_kept(effect, speed, intensity);
    if (fx_keep_flush(keeper, now, busy)) {
      *flash = now;
      writes++;
    }
  }
  bool is(const char *e, int s, int i) const { return strcmp(effect, e) == 0 && speed == s && intensity == i; }
};

void test_kept() {
  FxKept flash{};
  {
    FakePanel p(flash, Restart::POWER);
    TCHECK(p.is("Matrix", 10, 20), "a new panel starts on the firmware's effect");
    p.run(10000);
    TCHECK(p.writes == 0, "nothing picked, nothing written");
    p.pick("Plasma Ball");
    p.set_speed(200);
    p.set_intensity(90);
    p.run(5000);
    TCHECK(p.writes == 1, "one pick, %d writes", p.writes);
  }
  for (Restart why : {Restart::RESTART, Restart::UPDATE, Restart::POWER, Restart::BROWNOUT, Restart::USB}) {
    FakePanel p(flash, why);
    TCHECK(p.is("Plasma Ball", 200, 90), "after %s: %s %d %d", restart_key(why), p.effect, p.speed, p.intensity);
    p.run(10000);
    TCHECK(p.writes == 0, "coming back writes nothing");
  }
  // A crash or a freeze: the firmware's effect, and the pick is still there
  // for the start after.
  for (Restart why : {Restart::CRASH, Restart::WATCHDOG}) {
    FakePanel p(flash, why);
    TCHECK(p.is("Matrix", 10, 20), "after a %s", restart_key(why));
    p.run(10000);
    TCHECK(p.writes == 0 && strcmp(flash.effect, "Plasma Ball") == 0, "a %s keeps the pick", restart_key(why));
  }
  // A playlist or a holiday has the controls: not the owner's.
  {
    FakePanel p(flash, Restart::RESTART);
    p.pick("Rain");
    p.run(60000, true);
    TCHECK(p.writes == 0, "a playlist's effect isn't kept");
    // It stopped, and the panel stays on that effect.
    p.run(5000);
    TCHECK(p.writes == 1 && strcmp(flash.effect, "Rain") == 0, "the effect a stopped playlist left up is");
  }
  // A slider dragged for ten seconds is one write, of where it ended.
  {
    FakePanel p(flash, Restart::RESTART);
    for (int v = 100; v < 140; v++) {
      p.set_speed(v);
      p.run(250);
    }
    TCHECK(p.writes == 0, "still moving");
    p.run(5000);
    TCHECK(p.writes == 1 && flash.speed == 139, "%d writes, speed %d", p.writes, flash.speed);
    // Moved and put back: nothing to write.
    p.set_speed(7);
    p.run(500);
    p.set_speed(139);
    p.run(5000);
    TCHECK(p.writes == 1, "put back");
  }
  // An effect left on its own speed doesn't pass it on to the next one.
  {
    flash = fx_kept("Plasma Ball", 30, 40);
    FakePanel p(flash, Restart::RESTART);
    TCHECK(p.is("Plasma Ball", 30, 40), "its own settings");
    p.pick("Rain");
    TCHECK(p.is("Rain", 50, 60), "the next effect has its own: %d %d", p.speed, p.intensity);
  }
  // An effect a later firmware dropped: its speed isn't put on another.
  {
    flash = fx_kept("Gone", 255, 0);
    FakePanel p(flash, Restart::UPDATE);
    TCHECK(p.is("Matrix", 10, 20), "an effect this build lacks");
  }
  // The smallest and largest, over the millisecond counter's wrap
  {
    FakePanel p(flash, Restart::POWER);
    p.ms = 0u - 1000u;
    p.set_speed(0);
    p.set_intensity(255);
    p.run(5000);
    FakePanel q(flash, Restart::POWER);
    TCHECK(p.writes == 1 && q.is("Matrix", 0, 255), "0 and 255: %d %d", q.speed, q.intensity);
  }
  // Picked, then Reboot inside the 2 s: kept on the way down.
  {
    flash = fx_kept("Plasma Ball", 200, 90);
    FakePanel p(flash, Restart::RESTART);
    p.pick("Rain");
    p.run(500);
    TCHECK(p.writes == 0, "still waiting at the restart");
    p.shutdown();
    FakePanel q(flash, Restart::RESTART);
    TCHECK(p.writes == 1 && q.is("Rain", 200, 90), "after: %s %d %d", q.effect, q.speed, q.intensity);
  }
  // Picked and Reboot at once, before the first look.
  {
    flash = fx_kept("Plasma Ball", 200, 90);
    FakePanel p(flash, Restart::UPDATE);
    p.set_intensity(15);
    p.shutdown();
    FakePanel q(flash, Restart::UPDATE);
    TCHECK(q.is("Plasma Ball", 200, 15), "after: %s %d %d", q.effect, q.speed, q.intensity);
  }
  // Already saved, or nothing changed: no write on the way down.
  {
    flash = fx_kept("Plasma Ball", 200, 90);
    FakePanel p(flash, Restart::RESTART);
    p.shutdown();
    TCHECK(p.writes == 0, "nothing changed, %d writes", p.writes);
    p.pick("Rain");
    p.run(5000);
    p.shutdown();
    TCHECK(p.writes == 1 && strcmp(flash.effect, "Rain") == 0, "saved once, %d writes", p.writes);
  }
  // A playlist or a holiday has the controls at the restart: not the owner's.
  {
    flash = fx_kept("Plasma Ball", 200, 90);
    FakePanel p(flash, Restart::RESTART);
    p.pick("Rain");
    p.run(500, true);
    p.shutdown(true);
    TCHECK(p.writes == 0 && strcmp(flash.effect, "Plasma Ball") == 0, "a playlist's effect at the restart");
  }
  // Up on Matrix after a crash with nothing picked: Reboot leaves the owner's
  // effect saved for the next start.
  {
    flash = fx_kept("Plasma Ball", 200, 90);
    FakePanel p(flash, Restart::CRASH);
    p.run(500);
    p.shutdown();
    FakePanel q(flash, Restart::RESTART);
    TCHECK(p.writes == 0 && q.is("Plasma Ball", 200, 90), "after a crash: %s", q.effect);
  }
}

}  // namespace

int run_fx_theme_tests(int &total_checks) {
  test_lift();
  test_slots();
  test_dates();
  test_steps();
  test_kept();
  total_checks += checks;
  return failures;
}
