// Holding the panel's button (boot_button.h), the way firmware/pages/boot.yaml
// drives it: a press, a tick every 100 ms, a release. Letting go at 10 to 20 s
// resets Wi-Fi, at 20 to 30 s erases all, and any other time resets nothing.
// The stage only moves on a tick, so each edge is tried with a release on the
// tick just before it and the tick just after it.
#include <cstdio>
#include <string>

#include "boot_button.h"
#include "guard.h"

using namespace espn;

static int checks = 0, failures = 0;

static void check(bool ok, const std::string &what) {
  checks++;
  if (!ok) {
    failures++;
    std::printf("FAIL: %s\n", what.c_str());
  }
}

static const char *word(HoldRelease r) {
  switch (r) {
    case HoldRelease::IGNORED:
      return "ignored";
    case HoldRelease::NOTHING:
      return "nothing";
    case HoldRelease::BACK_OUT:
      return "back out";
    case HoldRelease::RESET_WIFI:
      return "reset Wi-Fi";
    case HoldRelease::ERASE_ALL:
      return "erase all";
  }
  return "?";
}

// Presses at press_ms, ticks every 100 ms from the next tick after the press
// (first_tick_ms) while held, and lets go at release_ms.
static HoldRelease hold_for(uint32_t press_ms, uint32_t first_tick_ms, uint32_t release_ms, BootHold &h) {
  h.press(press_ms);
  for (uint32_t t = first_tick_ms; t <= release_ms; t += 100)
    h.tick(t, false, true);
  return h.release();
}

static HoldRelease hold_for(uint32_t held_ms) {
  BootHold h;
  return hold_for(1000, 1100, 1000 + held_ms, h);
}

int main() {
  // The table: how long the button was held, against what letting go does.
  struct Row {
    uint32_t held_ms;
    HoldRelease want;
  };
  const Row rows[] = {
      {100, HoldRelease::NOTHING},      // a click
      {1400, HoldRelease::NOTHING},     // under the address
      {1500, HoldRelease::NOTHING},     // the address
      {4900, HoldRelease::NOTHING},     // the tick before 5 s
      {5000, HoldRelease::BACK_OUT},    // the tick at 5 s: the warning is up
      {5100, HoldRelease::BACK_OUT},    // just after 5 s
      {9900, HoldRelease::BACK_OUT},    // the tick before 10 s
      {10000, HoldRelease::RESET_WIFI}, // the tick at 10 s
      {10100, HoldRelease::RESET_WIFI}, // just after 10 s
      {15000, HoldRelease::RESET_WIFI},
      {19900, HoldRelease::RESET_WIFI}, // the tick before 20 s
      {20000, HoldRelease::ERASE_ALL},  // the tick at 20 s
      {20100, HoldRelease::ERASE_ALL},  // just after 20 s
      {25000, HoldRelease::ERASE_ALL},
      {29900, HoldRelease::ERASE_ALL},  // the tick before 30 s
      {30000, HoldRelease::BACK_OUT},   // the tick at 30 s: cancel
      {30100, HoldRelease::BACK_OUT},   // just after 30 s
      {120000, HoldRelease::BACK_OUT},  // held for two minutes
  };
  for (const Row &r : rows) {
    const HoldRelease got = hold_for(r.held_ms);
    char what[96];
    std::snprintf(what, sizeof(what), "held %u ms: %s, wanted %s", (unsigned) r.held_ms, word(got), word(r.want));
    check(got == r.want, what);
  }

  {
    // A release between ticks does what the last tick showed: the screen said
    // "Keep holding" at 9.95 s, so letting go there resets nothing.
    BootHold h;
    h.press(1000);
    for (uint32_t t = 1100; t <= 10900; t += 100)
      h.tick(t, false, true);
    check(h.stage == HOLD_WARN, "9.9 s after the press: still the warning");
    check(h.release() == HoldRelease::BACK_OUT, "let go at 9.95 s, between ticks: nothing reset");
  }

  {
    // The stages and the countdown the screen reads along the way.
    BootHold z;
    z.press(0);  // millis() 0 is not "up"
    check(z.press_ms != 0, "a press at millis() 0 still counts");
    BootHold h;
    h.press(1);
    const HoldTick a = h.tick(1501, false, true);
    check(a.address && !a.turn_on && !a.night_lift && h.stage == HOLD_ADDRESS, "1.5 s: the address, nothing to light");
    check(!h.tick(1601, false, true).address, "the address once");
    const HoldTick w = h.tick(5001, false, true);
    check(w.countdown && w.new_stage && h.stage == HOLD_WARN, "5 s: the countdown takes the screen");
    check(hold_seconds_left(HOLD_WARN, 5000) == 5, "Keep holding: in 5s");
    check(hold_seconds_left(HOLD_WARN, 9900) == 1, "in 1s at 9.9 s");
    const HoldTick x = h.tick(5101, false, true);
    check(!x.countdown && !x.new_stage, "set up once, not every tick");
    h.tick(10001, false, true);
    check(h.stage == HOLD_WIFI && hold_seconds_left(HOLD_WIFI, 10000) == 10, "10 s: Hold 10s more to erase all");
    h.tick(20001, false, true);
    check(h.stage == HOLD_ERASE && hold_seconds_left(HOLD_ERASE, 29900) == 1, "20 s: erase all, Hold 1s more at 29.9 s");
    h.tick(30001, false, true);
    check(h.stage == HOLD_CANCEL && hold_seconds_left(HOLD_CANCEL, 30000) == 0, "30 s: cancel, no count");
  }

  {
    // A reset on its way ignores the button until the restart.
    BootHold h;
    check(hold_for(1000, 1100, 11000, h) == HoldRelease::RESET_WIFI, "let go at 10 s");
    check(h.stage == HOLD_RESETTING, "a reset is on its way");
    h.press(12000);
    check(h.press_ms == 0, "a press while it restarts is ignored");
    check(!h.tick(40000, false, true).new_stage && h.stage == HOLD_RESETTING, "and starts no countdown");
    check(h.release() == HoldRelease::IGNORED, "and its release erases nothing more");
  }

  {
    // After backing out, the next hold starts from the beginning: a second
    // press doesn't carry the old stage into a reset.
    BootHold h;
    check(hold_for(1000, 1100, 7000, h) == HoldRelease::BACK_OUT, "first hold: let go at 6 s");
    check(h.stage == HOLD_NONE && h.press_ms == 0, "back to nothing");
    check(hold_for(8000, 8100, 9000, h) == HoldRelease::NOTHING, "then a 1 s press resets nothing");
  }

  {
    // QC takes the press for itself: the hold never starts.
    BootHold h;
    h.press(1000);
    h.forget_press();
    for (uint32_t t = 1100; t <= 25000; t += 100)
      h.tick(t, false, true);
    check(h.release() == HoldRelease::NOTHING, "a 24 s press during QC resets nothing");
  }

  {
    // millis() wraps about every 49 days; a hold across it times the same.
    BootHold h;
    const uint32_t press = 0xFFFFFFFFu - 4000;
    h.press(press);
    for (uint32_t i = 1; i <= 120; i++)
      h.tick(press + i * 100, false, true);
    check(h.stage == HOLD_WIFI, "12 s across the wrap: Wi-Fi reset stage");
    check(h.release() == HoldRelease::RESET_WIFI, "and letting go resets Wi-Fi");
  }

  {
    // The night schedule on, with Screen at night off: the panel is dark.
    // Holding the button has to light it, or the countdown runs where nobody
    // can read it and a reset happens unseen.
    NightPrefs p = night_defaults();
    p.on = 1;
    p.screen_off = 1;
    const Night now = Night::DARK;
    BootHold h;
    auto level = [&](uint8_t want) { return guard_level(want, night_rule_on(false, false, h, false), now, p, false); };
    check(level(255) == 0, "before the press: dark for the night");
    h.press(1000);
    const bool night_dark = level(255) == 0;
    for (uint32_t t = 1100; t < 2500; t += 100) {
      const HoldTick k = h.tick(t, level(255) == 0, true);
      check(!k.address && level(200) == 0, "under 1.5 s: still dark");
    }
    const HoldTick lit = h.tick(2500, night_dark, true);
    check(lit.address, "1.5 s: the address");
    check(lit.night_lift && h.night_lit, "1.5 s: the hold lifts the night's dark screen");
    check(level(200) == 200, "the address shows at the owner's brightness");
    uint32_t t = 2600;
    for (; t <= 12000; t += 100) {
      h.tick(t, false, true);
      if (level(200) != 200)
        break;
    }
    check(t > 12000, "lit the whole way through the countdown");
    check(h.stage == HOLD_WIFI, "and the countdown reached Let go to reset Wi-Fi");
    check(h.release() == HoldRelease::RESET_WIFI, "letting go at 11 s resets Wi-Fi");
  }

  {
    // A short hold at night: lit for the address, dark again after it.
    NightPrefs p = night_defaults();
    p.on = 1;
    p.screen_off = 1;
    BootHold h;
    auto level = [&]() { return guard_level(128, night_rule_on(false, false, h, false), Night::DARK, p, false); };
    h.press(1000);
    for (uint32_t t = 1100; t <= 3000; t += 100)
      h.tick(t, level() == 0, true);
    check(level() == 128, "2 s hold at night: the address is lit");
    check(h.release() == HoldRelease::NOTHING, "and letting go resets nothing");
    check(level() == 128, "still lit while the address is up");
    check(h.address_done(), "the address ends: the night has the screen again");
    check(level() == 0, "dark again for the rest of the night");
    check(!h.address_done(), "only once");
  }

  {
    // Backing out of the warning at night keeps the screen lit: letting go
    // starts the address screen again, and only its end goes dark.
    NightPrefs p = night_defaults();
    p.on = 1;
    p.screen_off = 1;
    BootHold h;
    auto level = [&]() { return guard_level(128, night_rule_on(false, false, h, false), Night::DARK, p, false); };
    h.press(1000);
    for (uint32_t t = 1100; t <= 7000; t += 100) {
      h.tick(t, level() == 0, true);
      // The address screen started at 1.5 s ends 20 s later; mid-countdown
      // it doesn't take the light away.
      if (t == 6000)
        check(!h.address_done(), "an address ending mid-countdown leaves the screen lit");
    }
    check(level() == 128, "lit during the warning");
    check(h.release() == HoldRelease::BACK_OUT, "let go at 6 s: back out");
    check(level() == 128, "the address again, lit");
    check(h.address_done() && level() == 0, "dark once it ends");
  }

  {
    // A panel switched off with a click lights its Display for the hold.
    BootHold h;
    h.press(1000);
    const HoldTick k = h.tick(2500, false, false);
    check(k.address && k.turn_on && !k.night_lift, "off with a click: the hold turns the Display on");
    check(!h.address_done(), "nothing for the night to take back");
  }

  {
    // The others that light the panel at night, and the dim night level.
    BootHold h;
    NightPrefs p = night_defaults();
    p.on = 1;
    p.screen_off = 0;
    p.level = 20;
    check(!night_rule_on(true, false, h, false), "QC lights the panel at night");
    check(!night_rule_on(false, true, h, false), "so does the FCC screen");
    check(!night_rule_on(false, false, h, true), "and setup after Reset Wi-Fi");
    check(night_rule_on(false, false, h, false), "nothing else does");
    check(guard_level(128, true, Night::DIM, p, false) == 20, "a dim night: its level");
    check(guard_level(128, true, Night::DIM, p, true) == 10, "halved after a brownout");
    check(guard_level(128, false, Night::DIM, p, true) == 64, "no night rule: the owner's level, halved");
    check(guard_level(128, true, Night::DAY, p, false) == 128, "by day: the owner's level");
    check(guard_level(0, false, Night::DAY, p, false) == 0, "0 stays dark");
  }

  {
    // A game of Keep score on a lit panel, and the button.
    BootHold h;
    check(!keep_steps_aside(false, false, h, false, false), "nothing pressed: the game stays, Wi-Fi or not");
    h.press(1000);
    h.tick(1000 + kHoldAddressMs, false, true);
    check(!h.night_lit && keep_steps_aside(false, false, h, true, false), "the address screen, button still down");
    h.release();
    check(keep_steps_aside(false, false, h, true, false), "and let go, for as long as the address is up");
    check(!keep_steps_aside(false, false, h, false, false), "then the game is back");
    h.press(60000);
    h.tick(60000 + kHoldAddressMs, false, true);
    h.tick(60000 + kHoldWarnMs, false, true);
    check(keep_steps_aside(false, false, h, false, false), "a hold past the address's 20 seconds: the countdown");
    h.release();
    check(!keep_steps_aside(false, false, h, false, false), "backed out");
    check(keep_steps_aside(true, false, h, false, false) && keep_steps_aside(false, true, h, false, false) &&
              keep_steps_aside(false, false, h, false, true),
          "QC, the FCC screen and setup");
  }

  std::printf("test_boot_button: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
