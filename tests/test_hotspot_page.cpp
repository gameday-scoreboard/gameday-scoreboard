// The hotspot page's last screen (hotspot_page.h): the button goes to the
// panel's .local page, the network's name is escaped, and nothing on it
// loads from outside (the phone has no internet on the hotspot).
#include <cstdio>
#include <string>

#include "hotspot_page.h"

static int checks = 0, failures = 0;

static void check(bool ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    std::printf("FAIL: %s\n", what);
  }
}

static bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }

int main() {
  const std::string p = espn::hotspot_saved_page("HarveyIoT", "gameday-2f6a70");
  check(has(p, "<a class=go href=\"http://gameday-2f6a70.local/\">Open my scoreboard</a>"), "button to the .local page");
  check(has(p, "joining <b>HarveyIoT</b>"), "names the network");
  // The word the panel puts up (boot_joined_show in firmware/pages/boot.yaml).
  check(has(p, "It shows <b>Connected</b> when it's on."), "says to look for the panel's own word");
  check(!has(p, "https://") && !has(p, "src="), "nothing loads from outside");

  const std::string evil = espn::hotspot_saved_page("<script>\"x\"&'", "gameday-2f6a70");
  check(!has(evil, "<script>"), "a network name can't add markup");
  check(has(evil, "&lt;script&gt;&quot;x&quot;&amp;&#39;"), "a network name is escaped");

  check(has(espn::hotspot_saved_page("", "gameday-2f6a70"), "joining <b>your Wi-Fi</b>"), "a blank name reads as your Wi-Fi");

  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
