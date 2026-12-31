// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The problem report's pieces: the recent log ring (crash_report/log_ring.h)
// and the scrubbers, JSON escaper and writer (gameday/report.h). Expected
// text is written out by hand; the console lines are the shape ESPHome
// 2026.11's logger hands its listeners (log_buffer.h write_header). Build
// with `make` in tests/.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "hook.h"
#include "log_ring.h"
#include "message.h"
#include "report.h"

static int checks = 0;
static int failures = 0;

static void check(bool ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL: %s\n", what);
  }
}

static void check_eq(const std::string &got, const std::string &want, const char *what) {
  checks++;
  if (got != want) {
    failures++;
    printf("FAIL: %s\n  got:  [%s]\n  want: [%s]\n", what, got.c_str(), want.c_str());
  }
}

static std::string copy_all(const log_ring::LogRing &r, size_t cap = 4096) {
  std::string out(cap, '\0');
  out.resize(r.copy(&out[0], cap));
  return out;
}

static void add(log_ring::LogRing &r, uint32_t up, const char *line) { r.add(up, line, strlen(line)); }

static void ring_tests() {
  // Empty, and never attached.
  {
    log_ring::LogRing r;
    check(!r.ready(), "unattached ring is not ready");
    add(r, 1, "x");
    check_eq(copy_all(r), "", "unattached ring copies nothing");
    char buf[64];
    r.attach(buf, sizeof(buf));
    check_eq(copy_all(r), "", "empty ring copies nothing");
    r.attach(buf, 1);
    check(!r.ready(), "a 1-byte ring is refused");
  }
  // One real console line: color, header, thread name in its own color, reset.
  {
    char buf[256];
    log_ring::LogRing r;
    r.attach(buf, sizeof(buf));
    add(r, 5123, "\033[0;33m[W][gameday:4088]\033[1;31m[fetch]\033[0;33m: Request failed\033[0m");
    check_eq(copy_all(r), "5123 [W][gameday:4088][fetch]: Request failed\n", "color codes stripped");
    add(r, 5124, "[I][wifi:512]: plain line\r\n");
    check_eq(copy_all(r),
             "5123 [W][gameday:4088][fetch]: Request failed\n"
             "5124 [I][wifi:512]: plain line\n",
             "second line, CR and trailing newline dropped");
  }
  // Exactly full: 16 bytes holds two 8-byte lines ("1 abcde\n").
  {
    char buf[16];
    log_ring::LogRing r;
    r.attach(buf, sizeof(buf));
    add(r, 1, "abcde");
    add(r, 2, "fghij");
    check_eq(copy_all(r), "2 fghij\n", "exactly full: the wrap point is a line start but not known as one");
    add(r, 3, "klmno");
    check_eq(copy_all(r), "3 klmno\n", "wrapped: only whole lines");
  }
  // Wrapped many times: the output starts at a whole line, newest last.
  {
    char buf[64];
    log_ring::LogRing r;
    r.attach(buf, sizeof(buf));
    char line[32];
    for (int i = 0; i < 100; i++) {
      snprintf(line, sizeof(line), "line %02d", i);
      add(r, 7, line);
    }
    const std::string got = copy_all(r);
    // 64 bytes of "7 line NN\n" (10 bytes): six whole lines and part of one.
    check_eq(got, "7 line 94\n7 line 95\n7 line 96\n7 line 97\n7 line 98\n7 line 99\n", "wrapped many times");
  }
  // A line longer than MAX_LINE is cut.
  {
    static char buf[1024];
    log_ring::LogRing r;
    r.attach(buf, sizeof(buf));
    std::string longline(500, 'a');
    add(r, 9, longline.c_str());
    const std::string got = copy_all(r);
    check(got.size() == log_ring::MAX_LINE, "long line cut to MAX_LINE with its newline");
    check(got.compare(0, 2, "9 ") == 0 && got.back() == '\n', "cut line keeps its uptime and newline");
  }
  // A line longer than the whole ring is cut to fit, never covering itself.
  {
    char buf[24];
    log_ring::LogRing r;
    r.attach(buf, sizeof(buf));
    add(r, 4, "0123456789abcdefghijklmnopqrstuvwxyz");
    check_eq(copy_all(r), "", "a line as long as the ring has no whole line after the wrap");
    add(r, 5, "ok");
    check_eq(copy_all(r), "5 ok\n", "the next line copies whole");
  }
  // A copy into less room than the ring keeps the newest whole lines.
  {
    char buf[256];
    log_ring::LogRing r;
    r.attach(buf, sizeof(buf));
    add(r, 1, "first");
    add(r, 2, "second");
    add(r, 3, "third");
    check_eq(copy_all(r, 12), "3 third\n", "small copy keeps the newest whole line");
  }
}

// What the ring keeps (log_ring::keep): warnings and errors from named
// components. The info lines below are the firmware's own (gameday.cpp's
// weather, kickoff forecast and banner lines) with a made-up town and text;
// none may reach the ring.
static void keep_tests() {
  using log_ring::keep;
  check(keep(1, "gameday"), "gameday error kept");
  check(keep(2, "gameday"), "gameday warning kept");
  check(keep(2, "wifi"), "wifi warning kept");
  check(keep(1, "esp32.crash"), "crash handler kept");
  check(keep(1, "http_request.ota"), "update install errors kept");
  check(keep(2, "gameday.media"), "picture library store warnings kept");
  check(keep(2, "gameday.library"), "picture library route warnings kept");
  check(keep(2, "storage"), "storage area warnings kept (a format at boot)");
  check(keep(2, "wifi_esp32"), "why a join failed kept");
  check(keep(2, "improv_ble.component"), "setup over Bluetooth refused kept");
  check(!keep(3, "wifi_esp32"), "a Wi-Fi info line left out");
  check(!keep(3, "gameday"), "info left out");
  check(!keep(4, "gameday"), "debug left out");
  check(!keep(0, "gameday"), "level 0 left out");
  check(!keep(2, "some_new_component"), "unnamed component left out");
  check(!keep(2, "gameday.weather"), "a tag that only starts like a named one is left out");
  check(!keep(2, nullptr), "no tag left out");

  struct Line {
    uint8_t level;
    const char *tag;
    const char *text;
  };
  const Line boot[] = {
      {3, "gameday", "[I][gameday:6112]: Weather town: Springfield, IL"},
      {3, "gameday", "[I][gameday:6298]: Weather: Springfield, IL is Springfield (39.7817, -89.6501)"},
      {3, "gameday", "[I][gameday:6479]: Kickoff forecast: Springfield is Springfield (39.7817, -89.6501)"},
      {3, "gameday", "[I][gameday:7853]: Banner for 10s: Happy birthday Sam"},
      {2, "gameday", "[W][gameday:4088]: Request failed: https://site.api.espn.com/apis/site/v2/x"},
  };
  char buf[1024];
  log_ring::LogRing r;
  r.attach(buf, sizeof(buf));
  for (const Line &l : boot)
    if (keep(l.level, l.tag))
      r.add(1, l.text, strlen(l.text));
  const std::string got = copy_all(r);
  check(got.find("Springfield") == std::string::npos, "the town never reaches the ring");
  check(got.find("39.78") == std::string::npos, "the coordinates never reach the ring");
  check(got.find("birthday") == std::string::npos, "the banner text never reaches the ring");
  check_eq(got, "1 [W][gameday:4088]: Request failed: https://site.api.espn.com/apis/site/v2/x\n",
           "only the warning is kept");
}

static std::string scrub(std::string s, const char *const *names = nullptr, size_t n_names = 0) {
  size_t n = espn::scrub_names(&s[0], s.size(), [&](auto name) {
    for (size_t i = 0; i < n_names; i++)
      name(names[i]);
  });
  n = espn::scrub_patterns(&s[0], n);
  check(n <= s.size(), "scrub never grows text");
  s.resize(n);
  return s;
}

// Two networks where one name starts with the other, listed either way round.
static void names_in_names_tests() {
  const char *const names[] = {"Home", "Home' bssid=Loft"};
  const char *const line = "Disconnected ssid='Home' bssid=Loft' bssid=aa:bb:cc:dd:ee:ff reason='x', then Home";
  for (int first : {0, 1}) {
    std::string s = line;
    size_t n = espn::scrub_names(&s[0], s.size(), [&](auto scrub) {
      scrub(names[first]);
      scrub(names[1 - first]);
    });
    n = espn::scrub_patterns(&s[0], n);
    s.resize(n);
    check_eq(s, "Disconnected ssid='<wifi>' bssid=<mac> reason='x', then ****", "the longer name goes whole");
  }
  // The longest name there is, and one too short to look for
  std::string longest(32, 'n'), s = "on " + longest + " ab";
  s.resize(espn::scrub_names(&s[0], s.size(), [&](auto scrub) {
    scrub("ab");
    scrub(longest.c_str());
  }));
  check_eq(s, "on <wifi> ab", "a 32 character name");
}

// A network nearby named like the log's own words, over the name after them:
// both are looked for in the line as it was logged.
static void names_over_words_tests() {
  const char *const line = "[W][wifi:1174]: Disconnected ssid='Attic Loft' bssid=aa:bb:cc:dd:ee:ff reason='x'";
  const char *const near[] = {"Disconnected ssid='A"};
  check_eq(scrub(line, near, 1), "[W][wifi:1174]: <wifi>' bssid=<mac> reason='x'", "over the marker, the name on no list");
  const char *const saved[] = {"Attic Loft", "Disconnected ssid='A"};
  check_eq(scrub(line, saved, 2), "[W][wifi:1174]: <wifi>' bssid=<mac> reason='x'", "over the marker, the name saved");
  // Each name overlaps the next, and none of them is whole in what the others leave
  const char *const chain[] = {"to Att", "Attic", "ic Loft", "Loft now"};
  check_eq(scrub("joined to Attic Loft now, ok", chain, 4), "joined <wifi>, ok", "names that overlap go as one");
  // An address a name runs into, at its start, inside it and past its end, goes whole
  const char *const mac[] = {"bssid=", "id=a"};
  check_eq(scrub(line, mac, 2), "[W][wifi:1174]: Disconnected ssid='<wifi>' <wifi> reason='x'", "a name over an address's start");
  const char *const inside[] = {"cc:dd"};
  check_eq(scrub("bssid=aa:bb:cc:dd:ee:ff reason", inside, 1), "bssid=<wifi> reason", "a name inside an address");
  const char *const past[] = {"ff rea"};
  check_eq(scrub("bssid=aa:bb:cc:dd:ee:ff reason", past, 1), "bssid=<wifi>son", "a name past an address's end");
  const char *const ip[] = {"IP 192", "168", "50 gate"};
  check_eq(scrub("Connected, IP 192.168.1.50 gateway 192.168.1.1, 10.0.0.7", ip, 3),
           "Connected, <wifi>way <wifi>, x.x.x.x", "names over IPv4 addresses");
  const char *const two[] = {"Attic", "Loft5"};
  check_eq(scrub("AtticLoft5 AtticAttic", two, 2), "********** **********", "names side by side");
  const char *const stand[] = {"Attic Loft", "wifi", "<wifi>"};
  check_eq(scrub("on Attic Loft", stand, 3), "on <wifi>", "a name like what stands for one");
}

static void scrub_tests() {
  // ESPHome's Wi-Fi lines at INFO, written out the way 2026.11 logs them.
  const char *names[] = {"Maple Street 5G", "abc", "ab"};
  check_eq(scrub("[I][wifi:625]: Connecting to 'Maple Street 5G' (aa:BB:cc:01:02:03) ch 6", names, 3),
           "[I][wifi:625]: Connecting to '<wifi>' (<mac>) ch 6", "network name and BSSID");
  check_eq(scrub("[I][wifi:1102]: Connected, IP 192.168.1.50 gateway 192.168.1.1", names, 3),
           "[I][wifi:1102]: Connected, IP x.x.x.x gateway x.x.x.x", "addresses");
  check_eq(scrub("joined abc, then abc again", names, 3), "joined ***, then *** again", "short name starred");
  check_eq(scrub("the cab ran", names, 3), "the cab ran", "a 2-byte name is left alone");
  check_eq(scrub("Weather: no answer from https://geocoding-api.open-meteo.com/v1/search?name=Springfield,IL&count=1"),
           "Weather: no answer from <url>", "weather lookup with the town");
  check_eq(scrub("Webhook: no answer from http://homeassistant.local:8123/api/webhook/abc (12 bytes)"),
           "Webhook: no answer from <url> (12 bytes)", "webhook URL");
  check_eq(scrub("HTTP 503 for https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard"),
           "HTTP 503 for https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard", "ESPN kept");
  check_eq(scrub("logo https://a.espncdn.com/i/teamlogos/nfl/500/dal.png"),
           "logo https://a.espncdn.com/i/teamlogos/nfl/500/dal.png", "ESPN CDN kept");
  check_eq(scrub("bad http://notespn.com/x and https://espn.com.evil.io/y"), "bad <url> and <url>",
           "lookalike hosts scrubbed");
  // An address can hold a quote or < >, and what follows it is as private.
  for (const char *address : {"https://lists.example.com/bob's-list.txt?key=SECRET", "http://lists.example.com/a\"b?key=SECRET",
                              "http://lists.example.com/a<b?key=SECRET", "http://lists.example.com/a>b?key=SECRET",
                              "http://o'brien.local:8123/api/webhook/SECRET"}) {
    check(espn::msg_url_ok(address), "the panel takes this list address");
    check_eq(scrub("HTTP Request failed; URL: " + std::string(address) + "; Code: 403"), "HTTP Request failed; URL: <url> Code: 403",
             "a list address with a mark in it goes whole");
    if (espn::hook_url_ok(address))
      check_eq(scrub("Webhook: no answer from " + std::string(address) + " (12 bytes)"), "Webhook: no answer from <url> (12 bytes)",
               "a webhook address with a mark in it goes whole");
  }
  check(espn::hook_url_ok("http://o'brien.local:8123/api/webhook/SECRET"), "the panel takes this webhook address");
  // A network's name in the address is replaced first, and leaves < > there.
  const char *const home[] = {"smithhome"};
  check_eq(scrub("no answer from http://smithhome.example.net/list?key=SECRET now", home, 1), "no answer from <url> now",
           "an address that holds the network's name goes whole");
  for (const char *network : {"http", "https", "ttp", "://", "from http"}) {
    const char *const near[] = {network};
    check_eq(scrub("no answer from https://lists.example.com/a?key=SECRET now", near, 1), "no answer from <url> now",
             "a network named like the start of a link");
  }
  check_eq(scrub("http://espn.com:pw@lists.example.com/a?key=SECRET"), "<url>", "a login that looks like ESPN");
  check_eq(scrub("http://lists.example.com\\.espn.com/a?key=SECRET"), "<url>", "a host that only ends like ESPN");
  check_eq(scrub("https://site.api.espn.com/x?user=a@b"), "https://site.api.espn.com/x?user=a@b", "an @ after the host");
  check_eq(scrub("logo 'https://a.espncdn.com/i/dal.png' then \"http://10.0.0.7/x\" end"),
           "logo 'https://a.espncdn.com/i/dal.png' then \"<url> end", "an ESPN link in quotes, then another link");
  check_eq(scrub("https://espn.com/x'http://lists.example.com/k"), "https://espn.com/x'<url>", "a link stuck to an ESPN one");
  check_eq(scrub("version 2026.11.7 on 1.2.3.4.5 at 300.1.1.1"), "version 2026.11.7 on 1.2.3.4.5 at 300.1.1.1",
           "versions and non-addresses kept");
  check_eq(scrub("at 10.0.0.7:6053."), "at x.x.x.x:6053.", "address with a port, sentence end");
  check_eq(scrub("hash deadbeef:00:11:22:33:44:55"), "hash deadbeef:00:11:22:33:44:55", "not a MAC mid token");
  // ESPHome's own disconnect warning, for a network on no list given.
  check_eq(scrub("[W][wifi:1174]: Disconnected ssid='Old Router 5G' bssid=aa:bb:cc:dd:ee:ff reason='Auth Expired'"),
           "[W][wifi:1174]: Disconnected ssid='<wifi>' bssid=<mac> reason='Auth Expired'", "ssid= name, unlisted");
  check_eq(scrub("[W][wifi:1174]: Disconnected ssid='Bob's Net' bssid=aa:bb:cc:dd:ee:ff reason='x'"),
           "[W][wifi:1174]: Disconnected ssid='<wifi>' bssid=<mac> reason='x'", "ssid= name with a quote in it");
  check_eq(scrub("[W][wifi:1168]: Disconnected ssid='Ann' reason='Probe Request Unsuccessful'"),
           "[W][wifi:1168]: Disconnected ssid='***' reason='Probe Request Unsuccessful'", "short ssid= name");
  const char *link_names[] = {"http://x' bssid=SmithHome", "http://wifi"};
  check_eq(scrub("Disconnected ssid='http://x' bssid=SmithHome' bssid=aa:bb:cc:dd:ee:ff reason='x'", link_names, 2),
           "Disconnected ssid='<wifi>' bssid=<mac> reason='x'", "a name that looks like a link, with ' bssid= in it");
  check_eq(scrub("two SmithHomes: ssid='http://wifi' reason='x' and http://wifi.example.com/x?key=SECRET", link_names, 2),
           "two SmithHomes: ssid='<wifi>' reason='x' and <url>", "a link that starts with the name still goes whole");
  check_eq(scrub("a ssid='' b"), "a ssid='' b", "empty ssid= name");
  check_eq(scrub("ssid='cut off\nnext line"), "ssid='<wifi>\nnext line", "ssid= name to the line's end");
  check_eq(scrub("ssid='x' then ssid='Y2' then ssid='Home'"), "ssid='*' then ssid='**' then ssid='****'",
           "every ssid= name");
  check_eq(scrub(""), "", "empty");
}

static std::string esc(const std::string &s) {
  std::string out(2 * s.size(), '\0');
  out.resize(espn::json_escape(&out[0], out.size(), s.data(), s.size()));
  check(out.size() == espn::ReportWriter::escaped_size(s.data(), s.size()), "escaped_size matches");
  return out;
}

// A join that failed, from the logger's own lines (ESPHome 2026.12.2 wifi_component_esp_idf.cpp and
// improv_ble_component.cpp, colors and all) to what the report sends: the reason, and no name or address.
static void failed_join_tests() {
  struct Line {
    uint8_t level;
    const char *tag;
    const char *text;
  };
  const Line lines[] = {
      {3, "wifi_esp32", "\033[0;32m[I][wifi_esp32:1173]: Disconnected ssid='Roamer Net' reason='Station Roaming'\033[0m"},
      {2, "wifi_esp32",
       "\033[0;33m[W][wifi_esp32:1190]: Disconnected ssid='O'Brien Home' bssid=\033[8mAA:BB:CC:01:02:03\033[28m "
       "reason='4-Way Handshake Timeout'\033[0m"},
      {2, "wifi_esp32", "\033[0;33m[W][wifi_esp32:1184]: Disconnected ssid='Attic' reason='Probe Request Unsuccessful'\033[0m"},
      {2, "improv_ble.component", "\033[0;33m[W][improv_ble.component:542]: Settings received, but not authorized\033[0m"},
      {4, "improv_ble.component", "[D][improv_ble.component:597]: Received Improv Wi-Fi settings ssid=Attic"},
  };
  char buf[1024];
  log_ring::LogRing r;
  r.attach(buf, sizeof(buf));
  for (const Line &l : lines)
    if (log_ring::keep(l.level, l.tag))
      r.add(9, l.text, strlen(l.text));
  check_eq(scrub(copy_all(r)),
           "9 [W][wifi_esp32:1190]: Disconnected ssid='<wifi>' bssid=<mac> reason='4-Way Handshake Timeout'\n"
           "9 [W][wifi_esp32:1184]: Disconnected ssid='*****' reason='Probe Request Unsuccessful'\n"
           "9 [W][improv_ble.component:542]: Settings received, but not authorized\n",
           "a failed join says why, with no name or address");
}

// An hour off Wi-Fi: five networks, each tried every 30 seconds.
static void repeat_tests() {
  std::vector<char> buf(16 * 1024);
  log_ring::LogRing r;
  r.attach(buf.data(), buf.size());
  log_ring::Repeats seen;
  int kept = 0;
  for (uint32_t t = 0; t < 3600; t += 30)
    for (int net = 0; net < 5; net++) {
      const std::string line = "[W][wifi_esp32:1190]: Disconnected ssid='Net " + std::to_string(net) + "' reason='Auth Expired'";
      if (seen.skip(r, t, "wifi_esp32", line.data(), line.size()))
        continue;
      r.add(t, line.data(), line.size());
      kept++;
    }
  check(kept == 30, "five networks, six lines each in an hour, not 120 each");
  check(!seen.skip(r, 3600, "wifi_esp32", "other", 5), "a new reason is kept at once");
  check(seen.skip(r, 3601, "wifi_esp32", "other", 5), "and not again a second later");
  check(!seen.skip(r, 3602, "gameday", "same", 4) && !seen.skip(r, 3603, "gameday", "same", 4), "other components' lines all stay");
  check(!seen.skip(r, 3604, "wifi_esp32", nullptr, 0), "no text");
}

// The same outage with the board trying for team logos all along, as a panel logged it: about 95 bytes a second, which
// fills the ring in three minutes. The reason is in the report at every moment, not only for three minutes in ten.
static void repeat_busy_tests() {
  std::vector<char> buf(16 * 1024);
  log_ring::LogRing r;
  r.attach(buf.data(), buf.size());
  log_ring::Repeats seen;
  const std::string why = "[W][wifi_esp32:1190]: Disconnected ssid='Attic' reason='4-Way Handshake Timeout'";
  const std::string logo(190, 'x');
  int missing = 0, kept = 0;
  for (uint32_t t = 0; t < 3600; t += 2) {
    if (t % 30 == 0 && !seen.skip(r, t, "wifi_esp32", why.data(), why.size())) {
      r.add(t, why.data(), why.size());
      kept++;
    }
    r.add(t, logo.data(), logo.size());
    missing += copy_all(r, buf.size()).find("4-Way Handshake Timeout") == std::string::npos;
  }
  check(missing == 0, "a busy outage never pushes the reason out");
  check(kept < 60, "and it still doesn't go in on every try");
}

static void escape_tests() {
  check_eq(esc("a \"b\" \\ c\n\td"), "a \\\"b\\\" \\\\ c\\n\\td", "quotes, backslash, newline, tab");
  check_eq(esc(std::string("x\x01y\x7fz", 5)), "x?y?z", "control bytes");
  check_eq(esc("caf\xc3\xa9 \xe2\x9c\x93"), "caf\xc3\xa9 \xe2\x9c\x93", "valid UTF-8 kept");
  check_eq(esc("bad \xc3 end \xff \xed\xa0\x80 \xe2\x9c"), "bad ? end ? ??? ??", "invalid UTF-8 becomes ?");
  // Never splits an escape or a character at the end of the room.
  {
    char out[4];
    check(espn::json_escape(out, 3, "ab\n", 3) == 2, "escape not split");
    check(espn::json_escape(out, 4, "a\xe2\x9c\x93", 4) == 4, "character fits exactly");
    check(espn::json_escape(out, 3, "a\xe2\x9c\x93", 4) == 1, "character not split");
  }
}

static void writer_tests() {
  {
    char buf[32];
    espn::ReportWriter w(buf, sizeof(buf));
    w.add("{\"a\":\"");
    w.add_escaped("x\"y", 3);
    w.addf("\",\"n\":%d}", 42);
    check(w.ok(), "writer fits");
    check_eq(w.c_str(), "{\"a\":\"x\\\"y\",\"n\":42}", "writer output");
  }
  {
    char buf[8];
    espn::ReportWriter w(buf, sizeof(buf));
    w.add("1234567");
    check(w.ok(), "7 bytes and the NUL fit in 8");
    w.add("8");
    check(!w.ok(), "one more doesn't");
    check_eq(w.c_str(), "1234567", "nothing written past the room");
  }
  {
    char buf[8];
    espn::ReportWriter w(buf, sizeof(buf));
    w.addf("%s", "123456789");
    check(!w.ok(), "addf too long fails");
    check_eq(w.c_str(), "", "and leaves the text as it was");
    w.add("x");
    check_eq(w.c_str(), "", "nothing after a failure");
  }
  {
    char buf[8];
    espn::ReportWriter w(buf, sizeof(buf));
    w.add_escaped("\n\n\n\n", 4);
    check(!w.ok(), "escaped text too long fails whole");
    check_eq(w.c_str(), "", "with nothing half written");
  }
}

int main() {
  ring_tests();
  keep_tests();
  scrub_tests();
  names_in_names_tests();
  names_over_words_tests();
  failed_join_tests();
  repeat_tests();
  repeat_busy_tests();
  escape_tests();
  writer_tests();
  printf("test_report: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
