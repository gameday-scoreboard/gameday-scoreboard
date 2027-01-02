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

  // A Save is taken from a page at the address it was sent to. Host and Referer
  // are written as Safari and Chrome send them from the hotspot page.
  struct Sent {
    const char *host, *referer;
  };
  for (const Sent &yes : {Sent{"192.168.4.1", "http://192.168.4.1/"},
                          Sent{"192.168.4.1", "http://192.168.4.1/wifi?list"},
                          Sent{"192.168.4.1", "http://192.168.4.1/wifisave?ssid=Home&psk=wrong"},
                          Sent{"gameday-2f6a70.local", "http://gameday-2f6a70.local/"},
                          Sent{"Gameday-2F6A70.local", "HTTP://gameday-2f6a70.LOCAL/wifi"},
                          Sent{"192.168.4.1:8080", "http://192.168.4.1:8080/"},
                          // The page's address alone, as a strict referrer policy sends it
                          Sent{"192.168.4.1", "http://192.168.4.1"}})
    check(sent_by_own_page(yes.host, yes.referer), std::string("the panel's own page: ") + yes.referer);
  for (const Sent &no : {Sent{"192.168.4.1", "http://example.com/"},
                         Sent{"192.168.4.1", "https://example.com/"},
                         // A link marked noreferrer, an https page, an address typed in
                         Sent{"192.168.4.1", ""},
                         // The panel's address inside somebody else's
                         Sent{"192.168.4.1", "http://192.168.4.1.example.com/"},
                         Sent{"192.168.4.1", "http://192.168.4.1@example.com/"},
                         Sent{"192.168.4.1", "http://192.168.4.10/"},
                         Sent{"192.168.4.1", "http://192.168.4.1:8080/"},
                         Sent{"192.168.4.1", "http://example.com/http://192.168.4.1/"},
                         Sent{"192.168.4.1", "http://192.168.4.1?x"},
                         Sent{"192.168.4.1", "https://192.168.4.1/"},
                         Sent{"192.168.4.1", "192.168.4.1/"},
                         // Another of the panel's addresses is still another page's
                         Sent{"192.168.4.1", "http://gameday-2f6a70.local/"},
                         // No Host: nothing to compare with
                         Sent{"", "http://192.168.4.1/"},
                         Sent{"", "http:///"}})
    check(!sent_by_own_page(no.host, no.referer), std::string("not the panel's own page: ") + no.referer);
  check(!sent_by_own_page("192.168.4.1", nullptr) && !sent_by_own_page(nullptr, "http://192.168.4.1/"),
        "no Referer, or no Host");
  // A Referer cut to the buffer it is read into still shows the character
  // after the widest Host the panel reads.
  const std::string widest(kHostMax - 1, 'a');
  const std::string cut = ("http://" + widest + "/wifisave?ssid=Home&psk=12345678").substr(0, kRefererMax - 1);
  check(cut.back() == '/' && sent_by_own_page(widest.c_str(), cut.c_str()), "a long Referer cut to fit");
  const std::string longer = ("http://" + widest + "a/wifisave").substr(0, kRefererMax - 1);
  check(!sent_by_own_page(widest.c_str(), longer.c_str()), "a longer name cut to fit is still another name");

  // The Save's path as ESPHome's web server reads one: %77 is 'w', %2F is
  // '/', %53 is 'S', %3F is '?', and the query starts at the first '?' that
  // is written out.
  for (const char *yes : {"/wifisave", "/wifisave?ssid=Home&psk=12345678", "/wifisave?", "/%77ifisave",
                          "/%77ifisave?ssid=Home", "%2Fwifisave", "%2fwifisave", "/wifi%73ave",
                          "/%77%69%66%69%73%61%76%65", "/wifisave?ssid=a%3Fb"})
    check(path_decodes_to(yes, "/wifisave"), std::string("the Save's path: ") + yes);
  for (const char *no : {"", "/", "/wifi", "/wifisav", "/wifisavee", "/wifisave/", "/Wifisave", "/wifi%53ave",
                         "//wifisave", "/wifisave%3Fssid=Home", "/wifisave%00", "/wifisave%", "/wifisave%7",
                         "/wifisav%6", "/wifisav%6?", "/wifi+save", "/%zzwifisave", "/x?/wifisave",
                         "http://192.168.4.1/wifisave"})
    check(!path_decodes_to(no, "/wifisave"), std::string("not the Save's path: ") + no);
  check(!path_decodes_to(nullptr, "/wifisave"), "no path");
  // A '+' is a space, and a '%' with no two hex digits after it is itself.
  check(path_decodes_to("/a+b", "/a b") && path_decodes_to("/a%20b", "/a b"), "a space, written both ways");
  check(path_decodes_to("/50%", "/50%") && path_decodes_to("/50%zz", "/50%zz") && path_decodes_to("/5%2", "/5%2"),
        "a '%' that starts no escape");
  check(path_decodes_to("/", "/") && path_decodes_to("/?x", "/") && !path_decodes_to("/x", "/"), "the front page");

  printf("site_guard: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
