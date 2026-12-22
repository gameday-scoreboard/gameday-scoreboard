// The restart one minute into a Wi-Fi outage (offline_restart.h), as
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
    case OfflineStep::APP_HOLD:
      return "APP_HOLD";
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
static OfflineFacts outage() { return {false, true, true, false, false}; }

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
    OfflineFacts facts;  // connected, has_network, ever_connected, switching, app
    int seconds;
    OfflineStep step;
    int counted;
    int kept;
  };
  const Row rows[] = {
      {"off Wi-Fi: the first 10 s", {false, true, true, false, false}, 0, OfflineStep::COUNT, 10, 10},
      {"off Wi-Fi: 40 s on to 50", {false, true, true, false, false}, 40, OfflineStep::COUNT, 50, 50},
      {"off Wi-Fi: 50 s on to the minute restarts", {false, true, true, false, false}, 50, OfflineStep::RESTART, 60, 0},
      {"a count past the minute still restarts", {false, true, true, false, false}, 70, OfflineStep::RESTART, 80, 0},
      {"back on Wi-Fi starts over", {true, true, true, false, false}, 50, OfflineStep::CLEAR, 0, 0},
      {"on Wi-Fi wins over the app", {true, true, true, false, true}, 30, OfflineStep::CLEAR, 0, 0},
      {"no saved network never counts", {false, false, true, false, false}, 50, OfflineStep::CLEAR, 0, 0},
      {"no saved network and never on it", {false, false, false, false, false}, 0, OfflineStep::CLEAR, 0, 0},
      {"not on its network yet this boot never counts", {false, true, false, false, false}, 50, OfflineStep::CLEAR, 0, 0},
      {"not on it yet, with the app, is not an app hold", {false, true, false, false, true}, 30, OfflineStep::CLEAR, 0, 0},
      {"a network switch running holds it", {false, true, true, true, false}, 50, OfflineStep::CLEAR, 0, 0},
      {"a switch wins over the app", {false, true, true, true, true}, 50, OfflineStep::CLEAR, 0, 0},
      {"the app holds it and starts over", {false, true, true, false, true}, 50, OfflineStep::APP_HOLD, 0, 0},
      {"the app holds it from 0 too", {false, true, true, false, true}, 0, OfflineStep::APP_HOLD, 0, 0},
      {"a game being scored holds it", {false, true, true, false, false, true}, 50, OfflineStep::PLAY_HOLD, 0, 0},
      {"on Wi-Fi a game holds nothing", {true, true, true, false, false, true}, 0, OfflineStep::CLEAR, 0, 0},
      {"a game and no saved network", {false, false, true, false, false, true}, 50, OfflineStep::CLEAR, 0, 0},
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
    // A minute off Wi-Fi once on it this boot: five ticks count, the sixth
    // restarts, a minute after the drop.
    Panel p;
    for (int i = 1; i <= 5; i++)
      check(p.tick(outage()).step == OfflineStep::COUNT, "counting up to the minute");
    check(p.seconds == 50, "50 s after five ticks");
    check(p.tick(outage()).step == OfflineStep::RESTART, "the sixth tick, a minute in, restarts");
    check(p.restarts == 1 && p.seconds == 0, "one restart, the count back at 0");
  }
  {
    // One restart per outage: the flag that the panel was on its network this
    // boot isn't kept across the restart, so the panel that comes back with
    // the router still down waits on ESPHome's retry and never restarts again.
    Panel before;
    check(before.run(outage(), 60), "the first minute of the outage restarts");
    Panel after;  // a new boot: the count and the flag start fresh
    OfflineFacts f = outage();
    f.ever_connected = false;
    check(!after.run(f, 20 * 60), "20 more minutes off Wi-Fi after the restart: no second restart");
    check(after.restarts == 0 && after.seconds == 0, "and nothing counted");
    // The router comes back, the panel joins, and a later outage is a new one.
    after.tick({true, true, true, false, false});
    check(after.run(outage(), 60) && after.restarts == 1, "a new outage later this boot gets its own restart");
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
    check(!p.run({false, false, false, false, false}, 30 * 60), "setup mode with no saved network: no restart");
  }
  {
    // The app connects 40 s in: no restart while it stays, and the minute
    // starts over once it leaves.
    Panel p;
    p.run(outage(), 40);
    check(p.seconds == 40, "40 s counted before the app");
    OfflineFacts app = outage();
    app.app = true;
    check(!p.run(app, 10 * 60), "10 minutes with the app connected: no restart");
    check(p.seconds == 0, "the app left the count at 0");
    check(!p.run(outage(), 50), "50 s after the app leaves: not yet");
    check(p.tick(outage()).step == OfflineStep::RESTART, "a full minute after the app leaves: restart");
  }
  {
    // The router goes down during a cornhole game: no restart until the
    // people are done, then a minute later.
    Panel p;
    OfflineFacts game = outage();
    game.playing = true;
    check(!p.run(game, 45 * 60), "45 minutes keeping score with no Wi-Fi: no restart");
    check(!p.run(outage(), 50), "50 s after the game: not yet");
    check(p.run(outage(), 10), "a minute after the game: restart");
  }
  {
    // The app comes and goes: each visit starts the minute over.
    Panel p;
    OfflineFacts app = outage();
    app.app = true;
    bool restarted = false;
    for (int i = 0; i < 20; i++) {
      restarted |= p.run(outage(), 50);
      restarted |= p.run(app, 10);
    }
    check(!restarted, "50 s off, then the app, twenty times over: never a restart");
  }
  {
    // A switch to a network from the device page or the app holds it; once it
    // gives up and goes back, a minute still off restarts.
    Panel p;
    p.run(outage(), 30);
    OfflineFacts sw = outage();
    sw.switching = true;
    check(!p.run(sw, 5 * 60), "5 minutes switching networks: no restart");
    check(p.seconds == 0, "the switch left the count at 0");
    check(!p.run(outage(), 50), "50 s after the switch ends: not yet");
    check(p.run(outage(), 10), "a minute after the switch ends: restart");
  }
  {
    // Back on Wi-Fi resets it: a drop of 50 s, back on, another 50 s off.
    Panel p;
    check(!p.run(outage(), 50), "50 s off: not yet");
    p.tick({true, true, true, false, false});
    check(p.seconds == 0, "back on Wi-Fi: the count is 0");
    check(!p.run(outage(), 50), "another 50 s off counts from 0: no restart");
  }

  std::printf("offline restart: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
