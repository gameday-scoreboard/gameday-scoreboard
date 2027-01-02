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
  const std::string p = espn::hotspot_saved_page("Home", "gameday-2f6a70");
  check(has(p, "<a class=go href=\"http://gameday-2f6a70.local/\">Open my scoreboard</a>"), "button to the .local page");
  check(has(p, "joining <b>Home</b>"), "names the network");
  // The word the panel puts up (boot_joined_show in firmware/pages/boot.yaml).
  check(has(p, "Keep it plugged in until it shows <b>Connected</b>."), "says to look for the panel's own word");
  // A new panel keeps the network only once it has joined it.
  check(!has(p, "Saved") && !has(p, "saved"), "doesn't say it's saved");
  check(!has(p, "https://") && !has(p, "src="), "nothing loads from outside");

  const std::string evil = espn::hotspot_saved_page("<script>\"x\"&'", "gameday-2f6a70");
  check(!has(evil, "<script>"), "a network name can't add markup");
  check(has(evil, "&lt;script&gt;&quot;x&quot;&amp;&#39;"), "a network name is escaped");

  check(has(espn::hotspot_saved_page("", "gameday-2f6a70"), "joining <b>your Wi-Fi</b>"), "a blank name reads as your Wi-Fi");

  // Fix mode's form.
  const auto form = [](const char *ssid, espn::FixReason why) {
    std::string f;
    espn::hotspot_fix_form(f, ssid, why);
    return f;
  };
  using Why = espn::FixReason;
  const std::string off = form("Home", Why::NOT_SEEN), pw = form("Home", Why::JOIN_FAILS),
                    no = form("Home", Why::DIDNT_JOIN), unknown = form("Home", Why::UNKNOWN);
  check(has(off, "Your router looks off, the panel rejoins by itself."), "router off: says so");
  check(has(pw, "Wi-Fi password changed?"), "join fails: asks about the password");
  check(has(no, "Couldn't join <b>Home</b>. Check the password."), "a failed try names the network");
  check(!has(unknown, "class=why"), "no reason yet: none given");
  for (const auto &f : {off, pw, no, unknown}) {
    check(has(f, "<h1>Password for Home</h1>"), "asks for the saved network's password");
    check(has(f, "name=ssid value=\"Home\""), "sends that network's name");
    // The panel takes a Save only from a page at the address it was sent to.
    check(has(f, "<form action=/wifisave>"), "Save goes to the page's own address");
    check(has(f, "href=\"http://192.168.4.1/wifi?list\">Use a different network</a>"), "links to the list");
    check(!has(f, "https://") && !has(f, "src="), "the form loads nothing from outside");
  }
  const std::string evil_form = form("\"><script>&", Why::DIDNT_JOIN);
  check(!has(evil_form, "<script>") && !has(evil_form, "value=\"\">"), "a network name can't break the form");

  // The page that waits for the join.
  std::string wait;
  espn::hotspot_joining_page(wait, "<i>", "gameday-2f6a70");
  check(has(wait, "Joining <span class=n>&lt;i&gt;</span>"), "names the network, escaped");
  check(has(wait, "<div id=back hidden><h1>Back on <span class=n>"), "Back on waits for the panel's word");
  check(has(wait, "<a class=go href=\"http://gameday-2f6a70.local/\">Open my scoreboard</a>"), "same button");
  check(!has(wait, "https://") && !has(wait, "src=") && !has(wait, "<i>"), "loads nothing, adds no markup");

  // The longest name, every character escaped, fits what the handler reserves.
  std::string longest;
  espn::hotspot_joining_page(longest, std::string(32, '"').c_str(), "gameday-2f6a70");
  check(longest.size() <= espn::HOTSPOT_PAGE_MAX, "the joining page fits its buffer");
  check(form(std::string(32, '"').c_str(), Why::DIDNT_JOIN).size() <= espn::HOTSPOT_PAGE_MAX, "so does the form");

  // What the handler answers with: save, portal up, a page of a panel that
  // lost its network. A Save goes to the Save's own check, or with the portal
  // closed to the page of a panel that just joined, and never to the captive
  // portal's page, whose handler saves unasked.
  using espn::HotspotAnswer;
  using espn::hotspot_answer;
  check(hotspot_answer(true, true, false) == HotspotAnswer::SAVE, "a Save on a new panel's hotspot");
  check(hotspot_answer(true, true, true) == HotspotAnswer::SAVE, "a Save in an outage");
  check(hotspot_answer(true, false, true) == HotspotAnswer::FIX_PAGE, "a Save once the panel has joined");
  check(hotspot_answer(true, false, false) == HotspotAnswer::SAVE, "a Save as the portal closes is refused there");
  check(hotspot_answer(false, true, true) == HotspotAnswer::FIX_PAGE, "a page in an outage");
  check(hotspot_answer(false, false, true) == HotspotAnswer::FIX_PAGE, "a page once the panel has joined");
  check(hotspot_answer(false, true, false) == HotspotAnswer::PORTAL_PAGE, "a page on a new panel's hotspot");
  check(hotspot_answer(false, false, false) == HotspotAnswer::PORTAL_PAGE, "a page as the portal closes");

  std::printf("%zu bytes at most\n%d checks, %d failed\n", longest.size(), checks, failures);
  return failures == 0 ? 0 : 1;
}
