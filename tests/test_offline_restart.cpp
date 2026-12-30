// The restart 90 seconds into a Wi-Fi outage (offline_restart.h), as
// gd_offline_count in gameday-common.yaml runs it: one tick every 10 s while
// the panel is off Wi-Fi, keeping what each tick says to keep.
#include <cstdio>

#include "offline_restart.h"

using espn::OfflineFacts;
using espn::OfflineStep;
using espn::OfflineTick;
using espn::offline_tick;

static int checks = 0, failures = 0;

static void check(bool ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    std::printf("FAIL: %s\n", what);
  }
}

static const char *name(OfflineStep s) {
  switch (s) {
    case OfflineStep::CLEAR:
      return "CLEAR";
    case OfflineStep::SETUP_HOLD:
      return "SETUP_HOLD";
    case OfflineStep::PLAY_HOLD:
      return "PLAY_HOLD";
    case OfflineStep::COUNT:
      return "COUNT";
    case OfflineStep::RESTART:
      return "RESTART";
  }
  return "?";
}

// Off Wi-Fi with a saved network, on it once this boot, nothing holding it.
static OfflineFacts outage() { return {false, true, true, false, false, false, false}; }

// A panel ticking along, the way the YAML keeps the count between ticks.
struct Panel {
  int seconds = 0;
  int restarts = 0;
  OfflineTick tick(const OfflineFacts &f) {
    const OfflineTick t = offline_tick(f, this->seconds);
    this->seconds = t.kept();
    if (t.step == OfflineStep::RESTART)
      this->restarts++;
    return t;
  }
  // Ticks for this many seconds; true when one of them restarts.
  bool run(const OfflineFacts &f, int for_s) {
    bool restarted = false;
    for (int s = 0; s < for_s; s += espn::OFFLINE_TICK_S)
      restarted |= this->tick(f).step == OfflineStep::RESTART;
    return restarted;
  }
};

int main() {
  // One tick: each set of facts and the count so far against what it gives.
  struct Row {
    const char *what;
    OfflineFacts facts;  // connected, has_network, ever_connected, switching, app, pressed, hotspot, playing, moving
    int seconds;
    OfflineStep step;
    int counted;
    int kept;
  };
  const Row rows[] = {
      {"off Wi-Fi: the first 10 s", {false, true, true, false, false, false, false}, 0, OfflineStep::COUNT, 10, 10},
      {"off Wi-Fi: 40 s on to 50", {false, true, true, false, false, false, false}, 40, OfflineStep::COUNT, 50, 50},
      {"off Wi-Fi: a minute in is not yet", {false, true, true, false, false, false, false}, 50, OfflineStep::COUNT, 60, 60},
      {"off Wi-Fi: 80 s on to 90 restarts", {false, true, true, false, false, false, false}, 80, OfflineStep::RESTART, 90, 0},
      {"a count past 90 s still restarts", {false, true, true, false, false, false, false}, 100, OfflineStep::RESTART, 110, 0},
      {"back on Wi-Fi starts over", {true, true, true, false, false, false, false}, 50, OfflineStep::CLEAR, 0, 0},
      {"on Wi-Fi wins over the app", {true, true, true, false, true, false, false}, 30, OfflineStep::CLEAR, 0, 0},
      {"no saved network never counts", {false, false, true, false, false, false, false}, 50, OfflineStep::CLEAR, 0, 0},
      {"no saved network and never on it", {false, false, false, false, false, false, false}, 0, OfflineStep::CLEAR, 0, 0},
      {"not on its network yet this boot never counts", {false, true, false, false, false, false, false}, 50, OfflineStep::CLEAR, 0, 0},
      {"not on it yet, with the app, is not an app hold", {false, true, false, false, true, false, false}, 30, OfflineStep::CLEAR, 0, 0},
      {"a network switch running holds it", {false, true, true, true, false, false, false}, 50, OfflineStep::CLEAR, 0, 0},
      {"a switch wins over the app", {false, true, true, true, true, false, false}, 50, OfflineStep::CLEAR, 0, 0},
      {"the app holds it and starts over", {false, true, true, false, true, false, false}, 50, OfflineStep::SETUP_HOLD, 0, 0},
      {"the app holds it from 0 too", {false, true, true, false, true, false, false}, 0, OfflineStep::SETUP_HOLD, 0, 0},
      {"a press holds it on the tick that would restart", {false, true, true, false, false, true, false}, 80, OfflineStep::SETUP_HOLD, 0, 0},
      {"a press and the app hold it", {false, true, true, false, true, true, false}, 40, OfflineStep::SETUP_HOLD, 0, 0},
      {"back on Wi-Fi wins over a press", {true, true, true, false, false, true, false}, 40, OfflineStep::CLEAR, 0, 0},
      {"a phone on the hotspot holds it on the tick that would restart", {false, true, true, false, false, false, true}, 80, OfflineStep::SETUP_HOLD, 0, 0},
      {"back on Wi-Fi wins over the hotspot", {true, true, true, false, false, false, true}, 40, OfflineStep::CLEAR, 0, 0},
      {"no saved network, with a phone on the hotspot, never counts", {false, false, true, false, false, false, true}, 50, OfflineStep::CLEAR, 0, 0},
      {"a press on a panel not on its network yet is not a hold", {false, true, false, false, false, true, false}, 0, OfflineStep::CLEAR, 0, 0},
      {"a game being scored holds it on the tick that would restart", {false, true, true, false, false, false, false, true}, 80, OfflineStep::PLAY_HOLD, 0, 0},
      {"on Wi-Fi a game holds nothing", {true, true, true, false, false, false, false, true}, 0, OfflineStep::CLEAR, 0, 0},
      {"a change of the flash map holds it on the tick that would restart", {false, true, true, false, false, false, false, false, true}, 80, OfflineStep::CLEAR, 0, 0},
      {"a game and no saved network", {false, false, true, false, false, false, false, true}, 50, OfflineStep::CLEAR, 0, 0},
  };
  for (const Row &r : rows) {
    const OfflineTick t = offline_tick(r.facts, r.seconds);
    const bool ok = t.step == r.step && t.counted == r.counted && t.kept() == r.kept;
    if (!ok)
      std::printf("  %s: got %s counted %d kept %d, want %s counted %d kept %d\n", r.what, name(t.step), t.counted,
                  t.kept(), name(r.step), r.counted, r.kept);
    check(ok, r.what);
  }

  {
    // 90 s off Wi-Fi once on it this boot: eight ticks count, the ninth
    // restarts.
    Panel p;
    for (int i = 1; i <= 8; i++)
      check(p.tick(outage()).step == OfflineStep::COUNT, "counting up to 90 s");
    check(p.seconds == 80, "80 s after eight ticks");
    check(p.tick(outage()).step == OfflineStep::RESTART, "the ninth tick, 90 s in, restarts");
    check(p.restarts == 1 && p.seconds == 0, "one restart, the count back at 0");
  }
  {
    // One restart per outage: the flag that the panel was on its network this
    // boot isn't kept across the restart, so the panel that comes back with
    // the router still down waits on ESPHome's retry and never restarts again.
    Panel before;
    check(before.run(outage(), 90), "the first 90 s of the outage restart it");
    Panel after;  // a new boot: the count and the flag start fresh
    OfflineFacts f = outage();
    f.ever_connected = false;
    check(!after.run(f, 20 * 60), "20 more minutes off Wi-Fi after the restart: no second restart");
    check(after.restarts == 0 && after.seconds == 0, "and nothing counted");
    // The router comes back, the panel joins, and a later outage is a new one.
    after.tick({true, true, true, false, false, false, false});
    check(after.run(outage(), 90) && after.restarts == 1, "a new outage later this boot gets its own restart");
  }
  {
    // A power cut: the panel boots before the router and never restarts on
    // its own while it waits.
    Panel p;
    OfflineFacts f = outage();
    f.ever_connected = false;
    check(!p.run(f, 30 * 60), "30 minutes waiting on the router after a power cut: no restart");
  }
  {
    // A fresh panel, or setup after "Reset Wi-Fi": no saved network, no restart.
    Panel p;
    check(!p.run({false, false, false, false, false, false, false}, 30 * 60), "setup mode with no saved network: no restart");
  }
  {
    // The app connects 40 s in: no restart while it stays, and the 90 s
    // start over once it leaves.
    Panel p;
    p.run(outage(), 40);
    check(p.seconds == 40, "40 s counted before the app");
    OfflineFacts app = outage();
    app.app = true;
    check(!p.run(app, 10 * 60), "10 minutes with the app connected: no restart");
    check(p.seconds == 0, "the app left the count at 0");
    check(!p.run(outage(), 80), "80 s after the app leaves: not yet");
    check(p.tick(outage()).step == OfflineStep::RESTART, "a full 90 s after the app leaves: restart");
  }
  {
    // The router goes down during a cornhole game: no restart until the
    // people are done, then 90 s later.
    Panel p;
    OfflineFacts game = outage();
    game.playing = true;
    check(!p.run(game, 45 * 60), "45 minutes keeping score with no Wi-Fi: no restart");
    check(!p.run(outage(), 80), "80 s after the game: not yet");
    check(p.run(outage(), 10), "90 s after the game: restart");
  }
  {
    // The app comes and goes: each visit starts the 90 s over.
    Panel p;
    OfflineFacts app = outage();
    app.app = true;
    bool restarted = false;
    for (int i = 0; i < 20; i++) {
      restarted |= p.run(outage(), 80);
      restarted |= p.run(app, 10);
    }
    check(!restarted, "80 s off, then the app, twenty times over: never a restart");
  }
  {
    // The router is back 45 s in: ESPHome's next try is at about 67 s (30 s
    // between rounds with Bluetooth on), and the panel is on by about 75 s.
    Panel p;
    check(!p.run(outage(), 70), "70 s off, waiting on ESPHome's next try: no restart");
    p.tick({true, true, true, false, false, false, false});
    check(p.restarts == 0 && p.seconds == 0, "back on at 80 s: no restart, the count at 0");
  }
  {
    // The top button pressed 80 s in, with nobody on Bluetooth yet: setup is
    // open for 3 minutes, so no restart inside them, then a full 90 s before
    // one. A second press starts the 3 minutes over.
    OfflineFacts press = outage();
    press.pressed = true;
    Panel p;
    check(!p.run(outage(), 80), "80 s off: not yet");
    check(!p.run(press, 180), "3 minutes with setup open from the press: no restart");
    check(!p.run(press, 180), "a second press, 3 more minutes: no restart");
    check(p.seconds == 0, "the press left the count at 0");
    check(!p.run(outage(), 80), "80 s after the press ran out: not yet");
    check(p.tick(outage()).step == OfflineStep::RESTART, "90 s after the press ran out: restart");
  }
  {
    // Without the app: pressed 50 s in, on the hotspot at about 100 s (it
    // comes up at 90) and still typing when the 3 minutes run out. No restart
    // until the phone has been gone a full 90 s.
    OfflineFacts press = outage(), both = outage(), phone = outage();
    press.pressed = true;
    both.pressed = both.hotspot = true;
    phone.hotspot = true;
    Panel p;
    p.run(outage(), 50);
    check(!p.run(press, 50) && !p.run(both, 130), "the 3 minutes, on the hotspot for most of them: no restart");
    check(!p.run(phone, 5 * 60), "5 more minutes on the hotspot after the press ran out: no restart");
    check(!p.run(outage(), 80), "80 s after the phone left: not yet");
    check(p.tick(outage()).step == OfflineStep::RESTART, "90 s after the phone left: restart");
  }
  {
    // Pressed, then the app connects and leaves after the 3 minutes: held
    // the whole way.
    OfflineFacts press = outage(), app = outage();
    press.pressed = true;
    app.app = true;
    Panel p;
    p.run(outage(), 50);
    check(!p.run(press, 60) && !p.run(app, 5 * 60), "a press, then 5 minutes with the app: no restart");
    check(p.run(outage(), 90) && p.restarts == 1, "90 s after both are gone: restart");
  }
  {
    // A switch to a network from the device page or the app holds it; once it
    // gives up and goes back, 90 s still off restart it.
    Panel p;
    p.run(outage(), 30);
    OfflineFacts sw = outage();
    sw.switching = true;
    check(!p.run(sw, 5 * 60), "5 minutes switching networks: no restart");
    check(p.seconds == 0, "the switch left the count at 0");
    check(!p.run(outage(), 80), "80 s after the switch ends: not yet");
    check(p.run(outage(), 10), "90 s after the switch ends: restart");
  }
  {
    // Back on Wi-Fi resets it: a drop of 80 s, back on, another 80 s off.
    Panel p;
    check(!p.run(outage(), 80), "80 s off: not yet");
    p.tick({true, true, true, false, false, false, false});
    check(p.seconds == 0, "back on Wi-Fi: the count is 0");
    check(!p.run(outage(), 80), "another 80 s off counts from 0: no restart");
  }

  std::printf("offline restart: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
