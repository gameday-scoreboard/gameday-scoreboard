// What the start-up screen says about a network typed on the hotspot page or
// sent over USB (typed_join.h). Times are the ones the setup docs give: 30
// seconds of Joining at most, then Can't join for 30 seconds.
#include <cstdio>
#include <string>

#include "typed_join.h"

using espn::TypedJoin;
using Show = espn::TypedJoin::Show;

static int checks = 0, failures = 0;

static void check(bool ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    std::printf("FAIL: %s\n", what);
  }
}

int main() {
  {
    // A wrong password on the hotspot page of a new panel.
    TypedJoin j;
    check(j.update(39500, false, "", "", false) == Show::NONE, "no network: nothing to say");
    check(j.update(40000, true, "Home", "wrong", true) == Show::JOINING, "typed: Joining at once");
    check(std::string(j.ssid()) == "Home", "names the network typed");
    check(j.update(50000, true, "", "", false) == Show::JOINING, "still Joining while ESPHome rescans");
    check(std::string(j.ssid()) == "Home", "and still names it");
    check(j.update(69999, true, "Home", "wrong", true) == Show::JOINING, "Joining for 30 s");
    check(j.update(70000, true, "Home", "wrong", true) == Show::FAILED, "Can't join at 30 s");
    check(j.update(99999, true, "", "", false) == Show::FAILED, "for 30 s");
    check(j.failed_ms() == 70000, "failed at 70 s, for the fix's step");
    check(std::string(j.ssid()) == "Home", "Can't join names the network typed");
    check(j.update(100000, true, "Home", "wrong", true) == Show::NONE, "then back to the setup lines");
    check(j.failed_ms() == 0, "no failure once it stops saying so");
    check(j.update(900000, true, "Home", "wrong", true) == Show::NONE, "and it stays there while it keeps trying");
    check(j.update(900500, true, "Home", "right", true) == Show::JOINING, "a new password is a new try");
    j.clear();
    check(j.ssid()[0] == '\0', "nothing left after the join");
  }
  {
    // A second name typed while the first still shows Can't join.
    TypedJoin j;
    j.update(1000, true, "A longer network name", "pw", true);
    j.update(31000, true, "A longer network name", "pw", true);
    check(j.update(40000, true, "Short", "pw", true) == Show::JOINING, "a new name is a new try");
    check(std::string(j.ssid()) == "Short", "with none of the old name left");
    check(j.update(69999, true, "Short", "pw", true) == Show::JOINING, "and its own 30 s");
  }
  {
    // Over USB: improv_serial empties the list when it gives up.
    TypedJoin j;
    j.update(1000, true, "Home", "wrong", true);
    check(j.update(30900, false, "", "", false) == Show::FAILED, "USB gave up: Can't join at once");
    check(std::string(j.ssid()) == "Home", "names it with the list already empty");
    check(j.update(40000, true, "Home", "wrong", true) == Show::JOINING, "the same network sent again is a new try");
  }
  {
    // In an outage: the saved networks are not typed ones.
    TypedJoin j;
    check(j.update(1000, true, "Old router", "pw", false) == Show::NONE, "a saved network is never Joining");
    check(j.update(2000, true, "New router", "wrong", true) == Show::JOINING, "a new one is");
    check(j.update(12000, true, "Old router", "pw", false) == Show::FAILED, "the saved list is back: it didn't join");
    check(j.update(42000, true, "Old router", "pw", false) == Show::NONE, "for 30 s");
  }
  {
    // 32 characters is the longest name there is, and millis() wraps.
    TypedJoin j;
    const std::string longest(32, 'x');
    check(j.update(0xFFFFF000u, true, longest.c_str(), "", true) == Show::JOINING, "an open network, no password");
    check(longest == j.ssid(), "a 32 character name is whole");
    check(j.update(0x00000100u, true, longest.c_str(), "", true) == Show::JOINING, "the clock wrapping doesn't end it");
    check(j.update(0xFFFFF000u + 30000u, true, longest.c_str(), "", true) == Show::FAILED, "30 s across the wrap");
  }

  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
