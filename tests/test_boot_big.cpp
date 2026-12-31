// The start-up and setup screens on 128x128, 192x64 and 256x64
// (components/gameday/boot_big.h): the words of every screen, and that no
// line falls off the screen, meets another line, the bar or the QR code, or
// has to scroll with an ordinary network name. The words and places expected
// here are the ones of the approved drawings, not the header's.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "boot_big.h"

using namespace espn;

static int checks = 0, failures = 0;

static void check(bool ok, const std::string &what) {
  checks++;
  if (!ok) {
    failures++;
    std::printf("FAIL: %s\n", what.c_str());
  }
}

struct Size {
  int w, h;
  BootShape shape;
  const char *name;
};
static const Size SQUARE{128, 128, BootShape::SQUARE, "128x128"};
static const Size STRIP{256, 64, BootShape::STRIP, "256x64"};
static const Size THREE{192, 64, BootShape::STRIP, "192x64"};

// One screen as the panel draws it.
struct Drawn {
  std::string line[4];
  bool qr, bar;
  BootPlan p;
};

static int cell_w(int font) { return font == 8 ? 5 : font / 2; }  // Spleen: 5x8, 6x12, 8x16, 12x24, 16x32

// The width of the longest line and the number of lines, counted here apart
// from the header.
static void measure(const std::string &s, int *cols, int *lines) {
  *cols = 0;
  *lines = 1;
  int n = 0;
  for (unsigned char c : s) {
    if (c == '\n') {
      ++*lines;
      n = 0;
      continue;
    }
    if (c < 0x80 || c >= 0xC0)
      n++;
    if (n > *cols)
      *cols = n;
  }
}

static Drawn draw(const Size &z, const BootLines &l, int layout, bool fits, const std::string &what) {
  Drawn d;
  const char *words[4];
  for (int i = 0; i < 4; i++) {
    d.line[i] = boot_text(z.shape, layout, i, l.line[i]);
    words[i] = d.line[i].c_str();
  }
  d.qr = l.qr;
  // boot_refresh shows the bar moving, or still for the press's 3 minutes.
  d.p = boot_plan(z.shape, z.w, layout, words, l.busy);
  d.bar = (l.busy || l.left >= 0) && d.p.bar.h != 0;
  const std::string at = std::string(z.name) + " " + what;
  check(!(l.left >= 0) || d.p.bar.h != 0, at + ": the press's bar has a place");

  // Every box drawn, by its rows; nothing may share one.
  std::vector<std::pair<int, int>> rows;
  const int x0 = d.qr && z.h == 64 ? 64 : 0;
  check(d.p.x == x0 && d.p.x + d.p.w == z.w, at + ": the lines' column");
  if (d.qr && z.h == 128)
    rows.push_back({0, 99});
  if (d.p.title.h != 0) {
    check(d.p.title.x == x0 && d.p.title.x + d.p.title.w == z.w, at + ": the title is centered over the lines");
    rows.push_back({d.p.title.y, d.p.title.y + d.p.title.h});
  }
  if (d.p.rule.h != 0)
    rows.push_back({d.p.rule.y, d.p.rule.y + d.p.rule.h});
  if (d.bar)
    rows.push_back({d.p.bar.y, d.p.bar.y + d.p.bar.h});
  for (int i = 0; i < 4; i++) {
    check((d.p.row[i].font != 0) == !d.line[i].empty(), at + ": a line with words has a font");
    if (d.line[i].empty())
      continue;
    int cols, lines;
    measure(d.line[i], &cols, &lines);
    const int f = d.p.row[i].font;
    if (fits)
      check(cols * cell_w(f) <= d.p.w, at + ": \"" + d.line[i] + "\" fits its column");
    rows.push_back({d.p.row[i].y, d.p.row[i].y + f * lines});
  }
  for (size_t i = 0; i < rows.size(); i++) {
    check(rows[i].first >= 0 && rows[i].second <= z.h, at + ": on the screen");
    for (size_t j = i + 1; j < rows.size(); j++)
      check(rows[i].second <= rows[j].first || rows[j].second <= rows[i].first, at + ": nothing overlaps");
  }
  return d;
}

static bool says(const Drawn &d, const char *a, const char *b, const char *c, const char *e) {
  return d.line[0] == a && d.line[1] == b && d.line[2] == c && d.line[3] == e;
}

static FixText text;
static const char *button = "top button";

static Drawn off(const Size &z, const OffWifiScreen &s, int frame, const char *net, const std::string &what,
                 bool fits = true) {
  BootLines l = off_wifi_lines(s, frame, true, 40000, net, button, &text, "2f6a70", "K7MQ3XRD");
  const int layout = off_wifi_big(l, z.shape, s, frame, net, button, text, "2f6a70");
  return draw(z, l, layout, fits, what);
}

static OffWifiScreen screen(OffWifi what) {
  OffWifiScreen s{what, false, CantJoin::APP, QR_NONE, false, false};
  if (what == OffWifi::SETUP) {
    s.owner = QR_SETUP;
    s.side = true;
  }
  return s;
}

static OffWifiScreen fix(uint8_t step, bool join_fails = false, int owner = QR_NONE) {
  OffWifiScreen s = screen(OffWifi::FIX);
  s.step = step;
  s.join_fails = join_fails;
  s.owner = owner;
  s.side = step == 3;
  s.left = step == 3 ? 80 : -1;
  return s;
}

static Drawn on(const Size &z, OnWifi what, bool qr, int frame, const std::string &name, const char *net = "Home WiFi") {
  OnWifiScreen s{what, qr ? QR_BUTTON : QR_NONE, false, qr, false};
  BootAddress a;
  boot_address(a, "gameday-2f6a70", "192.168.100.163");
  BootLines l = what == OnWifi::BACK_ON ? back_on_lines(true, net, text) : on_wifi_lines(s, frame, true, a, "Dallas Cowboys");
  const int layout = on_wifi_big(l, z.shape, s, frame, a, net, text);
  return draw(z, l, layout, true, name);
}

static void test_shapes() {
  check(boot_shape(64, 64) == BootShape::CARD, "64x64 keeps its screens");
  check(boot_shape(128, 64) == BootShape::CARD, "128x64 keeps its screens");
  check(boot_shape(192, 64) == BootShape::STRIP, "192x64 is a strip");
  check(boot_shape(256, 64) == BootShape::STRIP, "256x64 is a strip");
  check(boot_shape(128, 128) == BootShape::SQUARE, "128x128 is a square");
}

static void test_setup() {
  Drawn d = off(SQUARE, screen(OffWifi::SETUP), 0, "", "setup");
  check(says(d, "Scan to set up", "or open the Game Day app", "", ""), "setup's words");
  check(d.qr && !d.bar && d.p.title.h == 0 && d.p.rule.h == 0, "the square's code has no title or bar");
  check(d.p.row[0].font == 16 && d.p.row[0].y == 101 && d.p.row[1].font == 8 && d.p.row[1].y == 119,
        "the words under the square's code");
  check(d.p.row[0].white && !d.p.row[1].white, "what to do is white");
  d = off(STRIP, screen(OffWifi::SETUP), 0, "", "setup");
  check(says(d, "Scan to set up", "or open the Game Day app", "", ""), "setup's words on a strip");
  check(d.qr && d.bar && d.p.title.h == 16 && d.p.title.y == 1 && d.p.rule.y == 18, "the strip keeps the title and bar");
  check(d.p.row[0].font == 16 && d.p.row[0].y == 22 && d.p.row[1].font == 12 && d.p.row[1].y == 42,
        "the words beside the strip's code");
  off(THREE, screen(OffWifi::SETUP), 0, "", "setup");
  for (const Size &z : {SQUARE, STRIP, THREE}) {
    // The hotspot's turn: its whole name on one line.
    d = off(z, screen(OffWifi::SETUP), 2, "2f6a70", "setup, the hotspot");
    check(says(d, "Game Day 2f6a70", "Join its Wi-Fi to set up", "", ""), "the hotspot's turn");
    d = off(z, screen(OffWifi::SETUP), 3, "", "setup after a reset");
    check(says(d, "Unplug it to use", "saved Wi-Fi again", "", ""), "the unplug turn");
    check(d.qr, "the code stays up through every turn");
  }
}

static void test_fix() {
  Drawn d = off(SQUARE, fix(1), 0, "Home WiFi", "step 1");
  check(says(d, "Can't find", "Home WiFi", "Still trying.", "New Wi-Fi? Press\nthe top button"), "step 1 on the square");
  check(d.p.row[0].font == 16 && d.p.row[1].font == 16 && d.p.row[2].font == 12 && d.p.row[3].font == 12,
        "step 1's sizes on the square");
  check(d.p.row[0].white && d.p.row[1].white && !d.p.row[2].white && !d.p.row[3].white, "step 1 leads with what happened");
  check(d.p.title.h == 24 && d.bar, "step 1 has the title and the bar on the square");
  d = off(STRIP, fix(1), 0, "Home WiFi", "step 1");
  check(says(d, "Can't find Home WiFi", "Still trying.", "New Wi-Fi? Press the top button", ""), "step 1 on the strip");
  check(d.p.title.h == 0 && d.p.row[0].y == 1 && d.p.row[1].y == 22 && d.p.row[2].y == 40, "step 1's rows on the strip");
  check(d.p.row[0].font == 16 && d.p.row[1].font == 16 && d.p.row[2].font == 16, "step 1 is all big on the strip");

  for (const Size &z : {SQUARE, STRIP, THREE}) {
    const bool sq = z.h == 128;
    d = off(z, fix(1), 0, "Home WiFi", "step 1");
    d = off(z, fix(2), 0, "Home WiFi", "step 2");
    check(sq ? says(d, "Can't join", "Home WiFi", "Password changed?", "Press the top button")
             : says(d, "Can't join Home WiFi", "Password changed?", "Press the top button", ""),
          "step 2");
    // The press: the app's link, then with no phone the join code taking
    // turns with the name and password.
    d = off(z, fix(3, false, QR_LOST), 0, "Home WiFi", "step 3");
    check(d.qr && says(d, "Got it! Now open", "the Game Day app", "", ""), "step 3");
    check(d.bar == !sq, "the 3 minutes show beside the code on a strip");
    d = off(z, fix(3, false, QR_LOST_JOIN), 1, "Home WiFi", "step 3, no phone");
    check(d.qr && says(d, "No app? Scan to", "connect your phone", "", ""), "step 3's join code");
    d = off(z, fix(3, false, QR_LOST_JOIN), 0, "Home WiFi", "step 3, the hotspot");
    check(!d.qr && says(d, "Wi-Fi name:", "Game Day 2f6a70", "Password:", "K7MQ3XRD"), "step 3's name and password");
    for (int i = 0; i < 4; i++)
      check(d.p.row[i].font == 16 && d.p.row[i].white == (i == 1 || i == 3), "the hotspot's name and password are big");
    check(d.bar == sq, "the 3 minutes show under the password on the square");
    d = off(z, fix(4), 0, "Home WiFi", "step 4");
    check(says(d, "Phone connected", "Pick your Wi-Fi", "on your phone", ""), "step 4 with a network to pick");
    d = off(z, fix(4, true), 0, "Home WiFi", "step 4, a password");
    check(sq ? says(d, "Phone connected", "Type the password", "for Home WiFi", "on your phone")
             : says(d, "Phone connected", "Type the password for Home WiFi", "on your phone", ""),
          "step 4 with a password to type");
    d = off(z, fix(5), 0, "Home WiFi", "step 5");
    check(sq ? says(d, "Joining", "Home WiFi", "", "") : says(d, "", "Joining Home WiFi", "", ""), "step 5");
    check(d.bar, "the bar moves while it joins");
    d = off(z, fix(7), 0, "Home WiFi", "step 7");
    check(sq ? says(d, "Didn't join", "Home WiFi", "Check the password", "on your phone")
             : says(d, "Didn't join Home WiFi", "Check the password", "on your phone", ""),
          "step 7");
  }
  // The MoonHub75's button has the longer name.
  button = "BOOT button";
  for (const Size &z : {SQUARE, STRIP, THREE}) {
    d = off(z, fix(1), 0, "Home WiFi", "step 1, BOOT button");
    check((d.line[2] + d.line[3]).find("the BOOT button") != std::string::npos, "the whole button's name");
    d = off(z, fix(2), 0, "Home WiFi", "step 2, BOOT button");
    check((d.line[2] + d.line[3]).find("Press the BOOT button") != std::string::npos, "the whole button's name in step 2");
  }
  button = "top button";
}

static void test_other_off_wifi() {
  for (const Size &z : {SQUARE, STRIP, THREE}) {
    const bool sq = z.h == 128;
    Drawn d = off(z, screen(OffWifi::CONNECTING), 0, "Home WiFi", "connecting");
    check(sq ? says(d, "Connecting to", "Home WiFi", "", "") : says(d, "", "Connecting to Home WiFi", "", ""), "connecting");
    check(d.p.title.h == 24 && d.bar, "connecting has the title and the bar");
    d = off(z, screen(OffWifi::WAITING), 0, "Home WiFi", "waiting");
    check(sq ? says(d, "Waiting for", "Home WiFi", "Power cut? Routers\ntake a few minutes\nto start", "")
             : says(d, "Waiting for Home WiFi", "Power cut? Routers take", "a few minutes to start", ""),
          "waiting for the router");
    d = off(z, screen(OffWifi::TYPED_JOINING), 0, "Newnet", "joining a typed one");
    check(sq ? says(d, "Joining", "Newnet", "", "") : says(d, "", "Joining Newnet", "", ""), "joining a typed one");
    OffWifiScreen s = screen(OffWifi::SETUP);
    s.joining = true;
    s.owner = QR_NONE;
    s.side = false;
    d = off(z, s, 0, "Newnet", "the app's handover");
    check(!d.qr && (sq ? says(d, "Joining", "Newnet", "", "") : says(d, "", "Joining Newnet", "", "")), "the app's handover");
    s = screen(OffWifi::CANT_JOIN);
    d = off(z, s, 0, "Newnet", "can't join");
    check(sq ? says(d, "Can't join", "Newnet", "Check the name and", "password in the app")
             : says(d, "Can't join Newnet", "Check the name and", "password in the app", ""),
          "can't join, from the app");
    s.cant_join = CantJoin::TYPED;
    d = off(z, s, 0, "Newnet", "can't join a typed one");
    check(d.line[sq ? 3 : 2] == "password", "can't join, typed");
  }
}

// A network's name is up to 32 characters. The longest may scroll; nothing
// else moves for it, and its words aren't cut.
static void test_long_names() {
  const char *longest = "The Harrison Family Guest Wi-Fi1";
  const std::string twenty = "Upstairs Guest WiFi1";
  check(strlen(longest) == 32 && twenty.size() == 20, "the names under test");
  for (const Size &z : {SQUARE, STRIP, THREE}) {
    for (uint8_t step : {1, 2, 4, 5, 7}) {
      Drawn d = off(z, fix(step, true), 0, longest, "step " + std::to_string(step) + ", the longest name", false);
      std::string all;
      for (const auto &l : d.line)
        all += l + "|";
      check(all.find(longest) != std::string::npos, "the whole name is written");
      // Three panels wide, step 4's line with the name in it has room for 16.
      const std::string name = z.w == 192 && step == 4 ? twenty.substr(0, 16) : twenty;
      off(z, fix(step, true), 0, name.c_str(), "step " + std::to_string(step) + ", an ordinary long name");
    }
    off(z, screen(OffWifi::CONNECTING), 0, longest, "connecting, the longest name", false);
    off(z, screen(OffWifi::WAITING), 0, longest, "waiting, the longest name", false);
  }
  // A line break in a name is a space, as on 128x64: every screen reads as it
  // does with the space, whatever the panel's own longer lines do.
  for (const Size &z : {SQUARE, STRIP, THREE}) {
    std::vector<std::pair<OffWifiScreen, std::string>> screens;
    for (uint8_t step : {1, 2, 4, 5, 7})
      screens.push_back({fix(step, true), "step " + std::to_string(step)});
    for (OffWifi what : {OffWifi::CONNECTING, OffWifi::WAITING, OffWifi::TYPED_JOINING, OffWifi::CANT_JOIN})
      screens.push_back({screen(what), "screen " + std::to_string((int) what)});
    for (const auto &s : screens) {
      const std::string what = s.second + ", a line break in the name";
      const Drawn plain = off(z, s.first, 0, "Home WiFi", what), broken = off(z, s.first, 0, "Home\nWiFi", what);
      for (int i = 0; i < 4; i++)
        check(broken.line[i] == plain.line[i], std::string(z.name) + " " + what);
    }
    const Drawn back = on(z, OnWifi::BACK_ON, false, 0, "back on, a line break in the name", "Home\nWiFi");
    check(back.line[1] == (z.h == 128 ? "Home WiFi" : "Back on Home WiFi"), "back on, a line break in the name");
  }
  // Two bytes a letter in UTF-8, one on the screen.
  int lines;
  check(boot_text_cols("Caf\xC3\xA9 Ni\xC3\xB1o", &lines) == 9 && lines == 1, "accented letters count once");
  check(boot_fit_font("Sixteen letters!", 128, 32) == 16, "16 letters fill the square at 16");
  check(boot_fit_font("Seventeen letters", 128, 32) == 12, "17 take the next size down");
}

static void test_on_wifi() {
  for (const Size &z : {SQUARE, STRIP, THREE}) {
    const bool sq = z.h == 128;
    Drawn d = on(z, OnWifi::BACK_ON, false, 0, "back on");
    check(sq ? says(d, "Back on", "Home WiFi", "", "") : says(d, "", "Back on Home WiFi", "", ""), "back on");
    d = on(z, OnWifi::BUTTON, true, 0, "button");
    check(d.qr && says(d, "Scan to open settings", "or type the address", "", ""), "the button's words");
    d = on(z, OnWifi::BUTTON, true, 1, "button, the address");
    check(d.qr && says(d, "gameday-2f6a70.local", "192.168.100.163", "", ""), "the button's address, whole");
    d = on(z, OnWifi::BUTTON, false, 0, "button on a sign-in Wi-Fi");
    check(says(d, "In a browser, open", "gameday-2f6a70.local", "or 192.168.100.163", ""), "the address alone");
    d = on(z, OnWifi::SIGN_IN, true, 0, "sign-in");
    check(d.qr && says(d, "Wi-Fi needs sign-in", "use home or a hotspot", "", ""), "sign-in");
    d = on(z, OnWifi::INVITE, true, 0, "invited, with the code");
    check(d.qr && says(d, "Scan to pick a team", "", "", ""), "invited, with the code");
    d = on(z, OnWifi::INVITE, false, 0, "invited from the app");
    check(sq ? says(d, "Next:", "Pick a team", "in the Game Day app", "")
             : says(d, "", "Next: Pick a team", "in the Game Day app", ""),
          "invited from the app");
    d = on(z, OnWifi::ADDRESS, false, 0, "the address");
    check(says(d, "Open in a browser", "gameday-2f6a70.local", "", ""), "the address");
    d = draw(z, loading_lines(true, "Dallas Cowboys"), BOOT_FULL, true, "loading");
    check(says(d, "", "Loading scores", "Dallas Cowboys", ""), "loading");
  }
}

// The start of a boot and the button's countdown write their own lines
// (boot.yaml).
static void test_plain_lines() {
  const Size sizes[] = {SQUARE, STRIP, THREE};
  for (const Size &z : sizes) {
    Drawn d = draw(z, BootLines{{"", "Starting up", "", ""}, false, true}, BOOT_FULL, true, "starting up");
    check(d.p.title.h == 24 && d.bar && d.p.row[1].white, "starting up");
    check(d.p.row[1].font == (z.h == 128 ? 16 : 32), "starting up's size");
    draw(z, BootLines{{"Keep holding to", "reset Wi-Fi", "in 5s", ""}, false, true}, BOOT_FULL, true, "hold");
    draw(z, BootLines{{"Let go to", "reset Wi-Fi", "Hold 10s more", "to erase all"}, false, false}, BOOT_FULL, true, "hold 3");
    draw(z, BootLines{{"Let go to", "cancel", "", ""}, false, false}, BOOT_FULL, true, "hold 5");
    draw(z, BootLines{{"", "", "", ""}, false, false}, BOOT_FULL, true, "no lines");
    const BootJoinedPlan j = boot_joined_plan(z.shape, z.w, "Home WiFi");
    check(9 * cell_w(j.font) <= z.w && j.y + j.font <= j.net_y && j.net_y + j.net_font <= z.h, "Connected fits");
    check(j.net_font == 16, "the network's name under Connected");
    check(boot_joined_plan(z.shape, z.w, "The Harrison Family Guest Wi-Fi1").net_font == (z.w == 256 ? 12 : 8),
          "a long name under Connected");
  }
}

// boot_refresh runs twice a second and writes the lines only when this says
// the screen doesn't show them yet.
static void test_drawn() {
  const BootLines l{{"Scan to set up", "or open the Game Day app", "", ""}, true, true};
  const char *const same[4] = {"Scan to set up", "or open the Game Day app", "", ""};
  const uint8_t key = boot_drawn_key(BOOT_SIDE, true);
  check(boot_lines_drawn(same, key, l, BOOT_SIDE), "the same screen isn't written again");
  check(!boot_lines_drawn(same, 0, l, BOOT_SIDE), "the first lines after a start are written");
  check(!boot_lines_drawn(same, key, l, BOOT_FULL), "another layout is");
  BootLines still = l;
  still.busy = false;
  check(!boot_lines_drawn(same, key, still, BOOT_SIDE), "a bar that stops moving is");
  check(boot_lines_drawn(same, boot_drawn_key(BOOT_SIDE, false), still, BOOT_SIDE), "once");
  for (int i = 0; i < 4; i++) {
    BootLines other = l;
    other.line[i] = "Unplug it to use";
    check(!boot_lines_drawn(same, key, other, BOOT_SIDE), "a new line " + std::to_string(i + 1) + " is");
  }
  for (int a = BOOT_FULL; a <= BOOT_NAMES; a++) {
    check(boot_drawn_key(a, false) != 0 && boot_drawn_key(a, true) != 0, "a drawn screen's key is never 0");
    for (int b = BOOT_FULL; b <= BOOT_NAMES; b++)
      check(boot_drawn_key(a, true) != boot_drawn_key(b, false) &&
                (a == b || boot_drawn_key(a, true) != boot_drawn_key(b, true)),
            "every layout has its own key");
  }
}

int main() {
  test_shapes();
  test_setup();
  test_fix();
  test_other_off_wifi();
  test_long_names();
  test_on_wifi();
  test_plain_lines();
  test_drawn();
  std::printf("test_boot_big: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
