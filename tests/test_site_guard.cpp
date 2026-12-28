// Host tests for site_guard.h: which Host headers the panel answers to. Every
// address an owner can use is one side, a website's own name the other.
// Build with `make` in tests/.
#include <cstdio>
#include <string>

#include "site_guard.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

static void check(bool ok, const std::string &what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL: %s\n", what.c_str());
  }
}

static const char NAME[] = "gameday-2f6a70";

int main() {
  for (const char *yes : {
           // The panel's own names, as a browser, an app and a full DNS name send them
           "gameday-2f6a70.local", "gameday-2f6a70", "GameDay-2F6A70.Local", "gameday-2f6a70.local:80",
           "gameday-2f6a70.local.", "gameday-2f6a70.local.:80",
           // Any address, on any network
           "10.10.10.204", "192.168.1.63:80", "192.168.4.1", "172.16.0.9", "169.254.10.2", "100.101.102.103",
           "[fe80::1]", "[fd00::22:ff:fe2f:6a70]:80", "[::ffff:10.0.0.5]",
           // A one-word name an owner gave it
           "scoreboard", "Scoreboard:80", "game_day", "den-tv", "localhost",
           // Nothing at all: no browser leaves it out
           ""})
    check(host_is_panel(yes, NAME), std::string("the panel's: ") + yes);
  check(host_is_panel(nullptr, NAME), "no Host");

  for (const char *no : {
           "example.com", "example.com:80", "www.example.com", "example.com.",
           // The panel's name inside somebody else's
           "gameday-2f6a70.example.com", "gameday-2f6a70.local.example.com", "gameday-2f6a70.localx",
           "gameday-2f6a70.loca", "x.gameday-2f6a70.local", "xgameday-2f6a70.local",
           // Another panel's, and any other .local
           "gameday-61dc8c.local", "scoreboard.local",
           // An address inside a name
           "10.10.10.204.example.com", "10-10-10-204.example.com", "192.168.1.63.example",
           // Names with a home ending
           "scoreboard.lan", "gameday-2f6a70.lan", "scoreboard.home.arpa",
           // Not a Host at all
           ".", ".local", ":80", "scoreboard:", "scoreboard:80x", "scoreboard:123456", "a b", "user@scoreboard",
           "scoreboard/x", "[", "[]", "[fe80::1", "[fe80::1]x", "[fe80::1]:", "[example.com]", "sc\xc3\xb6re"})
    check(!host_is_panel(no, NAME), std::string("somebody else's: ") + no);

  // The address its owner gave it (own_address.h), next to its own name.
  for (const char *yes : {"scoreboard.local", "Scoreboard.local:80", "scoreboard.local.", "gameday-2f6a70.local"})
    check(host_is_panel(yes, NAME, "scoreboard"), std::string("its owner's: ") + yes);
  for (const char *no : {"scoreboard.lan", "scoreboard.local.example.com", "score.local", "myscoreboard.local", ".local"})
    check(!host_is_panel(no, NAME, "scoreboard"), std::string("not its owner's: ") + no);
  check(!host_is_panel(".local", NAME, ""), "no address of its own is not an empty one");

  // Everything the panel answers to fits the buffer the header is read into.
  const std::string longest = std::string(63, 'a') + ":65535";
  check(host_is_panel(longest.c_str(), NAME) && longest.size() < kHostMax, "the longest one-word name fits");

  printf("site_guard: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
