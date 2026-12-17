// What the boot screen shows while the panel is off Wi-Fi (startup.h:
// off_wifi_screen, off_wifi_lines, BootQrTurns, boot_typed_network) and
// once it is on (on_wifi_screen, on_wifi_lines), run the way boot_refresh in
// firmware/pages/boot.yaml runs them: twice a second, the facts read from
// the Wi-Fi state, TypedJoin for a network typed by hand, and the turns kept
// from one poll to the next.
#include <cstdio>
#include <cstring>
#include <string>

#include "startup.h"

using espn::BootLines;
using espn::BootQrTurns;
using espn::BootAddress;
using espn::CantJoin;
using espn::OffWifi;
using espn::OffWifiFacts;
using espn::OffWifiScreen;
using espn::OnWifi;
using espn::OnWifiFacts;
using espn::OnWifiScreen;
using espn::TypedJoin;

static int checks = 0, failures = 0;

static void check(bool ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    std::printf("FAIL: %s\n", what);
  }
}

static const char *name_of(OffWifi w) {
  switch (w) {
    case OffWifi::TYPED_JOINING:
      return "TYPED_JOINING";
    case OffWifi::CANT_JOIN:
      return "CANT_JOIN";
    case OffWifi::WAITING:
      return "WAITING";
    case OffWifi::LOST:
      return "LOST";
    case OffWifi::SETUP:
      return "SETUP";
    case OffWifi::CONNECTING:
      return "CONNECTING";
  }
  return "?";
}

// One poll's picture: the screen, its turn and its four lines.
struct Shot {
  OffWifiScreen s;
  int frame;
  BootLines l;
  std::string line(int i) const { return l.line[i]; }
  bool says(const char *a, const char *b, const char *c, const char *d) const {
    return line(0) == a && line(1) == b && line(2) == c && line(3) == d;
  }
};

// A panel off Wi-Fi, with the facts boot_refresh reads. Every field is the
// state at the next poll; the test changes them as the story goes.
struct Panel {
  bool wide = false;
  uint32_t now = 0;
  // The Wi-Fi component: a network in memory (blank after "Reset Wi-Fi"),
  // its password, the hotspot.
  bool has_sta = false;
  std::string ssid, password;
  bool ap_active = false;
  // The saved list, and the network the panel last joined this boot.
  std::string saved;
  std::string joined;
  bool ever_connected = false;
  bool power_cut_grace = true;
  bool in_setup = false;
  bool was_setup = false;
  bool provisioning = false;
  uint32_t app_failed_ms = 0, switch_failed_ms = 0;
  std::string app_failed_ssid, switch_failed_ssid;
  const char *suffix = "2f6a70";

  bool had_creds = false;
  TypedJoin typed_join;
  BootQrTurns turns;

  Shot poll() {
    // The facts, as boot_refresh works them out.
    auto typed_show = TypedJoin::Show::NONE;
    const bool have_creds = this->has_sta && !this->ssid.empty();
    bool typed = false;
    if (this->provisioning) {
      this->typed_join.clear();
    } else {
      typed = espn::boot_typed_network(have_creds, this->was_setup, !this->saved.empty(), this->ssid == this->joined,
                                       [&]() { return this->ssid == this->saved; });
      typed_show = this->typed_join.update(this->now, this->has_sta, this->ssid.c_str(), this->password.c_str(), typed);
    }
    if (have_creds && !this->provisioning && !typed)
      this->had_creds = true;
    OffWifiFacts f{};
    f.now_ms = this->now;
    f.provisioning = this->provisioning;
    f.typed = typed_show;
    f.app_failed_ms = this->app_failed_ms;
    f.switch_failed_ms = this->switch_failed_ms;
    f.had_creds = this->had_creds;
    f.ever_connected = this->ever_connected;
    f.power_cut_grace = this->power_cut_grace;
    f.has_sta = this->has_sta;
    f.ap_active = this->ap_active;
    f.in_setup = this->in_setup;
    Shot shot{espn::off_wifi_screen(f, this->wide), 0, {}};
    if (shot.s.what == OffWifi::SETUP)
      this->was_setup = true;
    shot.frame = this->turns.frame(this->now, shot.s.owner, shot.s.extra);
    // The one network the screen names.
    std::string name;
    if (shot.s.what == OffWifi::TYPED_JOINING)
      name = this->typed_join.ssid();
    else if (shot.s.what == OffWifi::CANT_JOIN)
      name = shot.s.cant_join == CantJoin::SWITCH  ? this->switch_failed_ssid
             : shot.s.cant_join == CantJoin::TYPED ? std::string(this->typed_join.ssid())
                                                   : this->app_failed_ssid;
    else if (shot.s.joining)
      name = this->ssid;
    else if (shot.s.what == OffWifi::SETUP)
      name = shot.frame == 2 ? this->suffix : "";
    else
      name = this->saved.empty() ? this->ssid : this->saved;
    this->name_ = name;
    shot.l = espn::off_wifi_lines(shot.s, shot.frame, this->wide, this->now, this->name_.c_str());
    return shot;
  }

  // Polls every 500 ms until `until`, and checks each poll with ok().
  template <typename Ok> bool hold(uint32_t until, Ok ok) {
    bool all = true;
    for (; this->now < until; this->now += 500) {
      const Shot s = this->poll();
      if (!ok(s)) {
        if (all)
          std::printf("  at %u ms: %s frame %d [%s|%s|%s|%s]\n", this->now, name_of(s.s.what), s.frame, s.l.line[0],
                      s.l.line[1], s.l.line[2], s.l.line[3]);
        all = false;
      }
    }
    return all;
  }

 private:
  std::string name_;
};

static void turn_timing() {
  // The turns: text 5 s, QR 8 s, the extra 5 s, unplug 5 s.
  struct Row {
    const char *what;
    int owner;
    bool extra;
    uint32_t into_ms;
    int frame;
  };
  const Row rows[] = {
      {"setup opens on the text", espn::QR_SETUP, false, 0, 0},
      {"text for 5 s", espn::QR_SETUP, false, 4999, 0},
      {"then the QR", espn::QR_SETUP, false, 5000, 1},
      {"QR for 8 s", espn::QR_SETUP, false, 12999, 1},
      {"no hotspot yet: back to the text at 13 s", espn::QR_SETUP, false, 13000, 0},
      {"with the hotspot: its turn at 13 s", espn::QR_SETUP, true, 13000, 2},
      {"for 5 s", espn::QR_SETUP, true, 17999, 2},
      {"then the text again at 18 s", espn::QR_SETUP, true, 18000, 0},
      {"after Reset Wi-Fi: the unplug turn at 18 s", espn::QR_SETUP_RESET, true, 18000, 3},
      {"for 5 s", espn::QR_SETUP_RESET, true, 22999, 3},
      {"then the text at 23 s", espn::QR_SETUP_RESET, true, 23000, 0},
      {"after Reset Wi-Fi with no hotspot yet: unplug at 13 s", espn::QR_SETUP_RESET, false, 13000, 3},
      {"Lost: text, QR, round", espn::QR_LOST, false, 13000 + 5000, 1},
      {"no owner: always the text", espn::QR_NONE, false, 6000, 0},
  };
  for (const Row &r : rows) {
    BootQrTurns t;
    const uint32_t start = 100000;
    t.frame(start, r.owner, r.extra);
    const int got = t.frame(start + r.into_ms, r.owner, r.extra);
    if (got != r.frame)
      std::printf("  %s: frame %d, want %d\n", r.what, got, r.frame);
    check(got == r.frame, r.what);
  }
  {
    // A new owner, or the hotspot coming up, starts the run over at the text.
    BootQrTurns t;
    t.frame(1000, espn::QR_SETUP, false);
    check(t.frame(7000, espn::QR_SETUP, false) == 1, "6 s into setup: the QR");
    check(t.frame(7500, espn::QR_SETUP, true) == 0, "the hotspot comes up: the run starts over at the text");
    check(t.frame(7500 + 13000, espn::QR_SETUP, true) == 2, "and its hotspot turn comes 13 s later");
    check(t.frame(21000, espn::QR_LOST, false) == 0, "a new owner starts at the text too");
    check(t.frame(22000, espn::QR_NONE, false) == 0, "no owner: the text");
    check(t.frame(23000, espn::QR_LOST, false) == 0, "and the owner after it starts over");
  }
  {
    // millis() at 0 still starts a run, and the wrap doesn't break it.
    BootQrTurns t;
    // millis() reads 0 only in the first millisecond; the run counts from 1.
    check(t.frame(0, espn::QR_LOST, false) == 0, "a run started at 0 ms");
    check(t.frame(5000, espn::QR_LOST, false) == 0 && t.frame(5001, espn::QR_LOST, false) == 1,
          "its QR 5 s after the first millisecond");
    BootQrTurns w;
    w.frame(0xFFFFF000u, espn::QR_LOST, false);
    check(w.frame(0xFFFFF000u + 6000u, espn::QR_LOST, false) == 1, "the QR across the millis() wrap");
  }
}

static void typed_rule() {
  auto saved = []() { return true; };
  auto not_saved = []() { return false; };
  bool asked = false;
  auto ask = [&]() {
    asked = true;
    return false;
  };
  check(!espn::boot_typed_network(false, true, true, false, not_saved), "nothing in memory is not typed");
  check(espn::boot_typed_network(true, true, true, false, saved), "anything that turns up during setup is typed");
  check(espn::boot_typed_network(true, false, true, false, not_saved), "in an outage, a network not saved is typed");
  check(!espn::boot_typed_network(true, false, true, false, saved), "a saved one isn't");
  check(!espn::boot_typed_network(true, false, true, true, not_saved), "nor the one it was on this boot");
  check(!espn::boot_typed_network(true, false, false, false, ask) && !asked,
        "nothing saved yet: not typed, and the list isn't walked");
  asked = false;
  espn::boot_typed_network(true, true, true, false, ask);
  check(!asked, "during setup the list isn't walked");
}

static void screens() {
  // One poll: the facts against the screen, the turns' owner and the lines.
  struct Row {
    const char *what;
    OffWifiFacts f;
    bool wide;
    OffWifi screen;
    bool joining;
    int owner;
    bool extra;
    bool side;
  };
  using S = TypedJoin::Show;
  // now, provisioning, typed, app_failed, switch_failed, had_creds, ever, grace, has_sta, ap, in_setup
  const Row rows[] = {
      {"first seconds of a boot", {5000, false, S::NONE, 0, 0, true, false, true, true, false, false},
       false, OffWifi::CONNECTING, false, 0, false, false},
      {"power cut boot at 31 s: waiting", {31000, false, S::NONE, 0, 0, true, false, true, true, false, false},
       false, OffWifi::WAITING, false, 0, false, false},
      {"power cut boot at 3 min: still waiting", {180000, false, S::NONE, 0, 0, true, false, true, true, true, false},
       false, OffWifi::WAITING, false, 0, false, false},
      {"power cut boot past 3 min: lost", {180001, false, S::NONE, 0, 0, true, false, true, true, true, false},
       true, OffWifi::LOST, false, espn::QR_LOST, false, true},
      {"software restart at 31 s: lost, never waiting", {31000, false, S::NONE, 0, 0, true, false, false, true, false, false},
       false, OffWifi::LOST, false, espn::QR_LOST, false, false},
      {"a drop after joining: lost at once", {2000, false, S::NONE, 0, 0, true, true, true, true, false, false},
       true, OffWifi::LOST, false, espn::QR_LOST, false, true},
      {"lost with the hotspot up stays lost", {600000, false, S::NONE, 0, 0, true, true, true, true, true, false},
       true, OffWifi::LOST, false, espn::QR_LOST, false, true},
      {"the app handing over in an outage: Joining on lost", {600000, true, S::NONE, 0, 0, true, true, true, true, true, false},
       true, OffWifi::LOST, true, 0, false, false},
      {"a new panel: setup", {1000, false, S::NONE, 0, 0, false, false, true, false, false, false},
       true, OffWifi::SETUP, false, espn::QR_SETUP, false, true},
      {"a new panel with the hotspot up", {1000, false, S::NONE, 0, 0, false, false, true, false, true, false},
       false, OffWifi::SETUP, false, espn::QR_SETUP, true, false},
      {"after Reset Wi-Fi: the blank network is setup", {1000, false, S::NONE, 0, 0, false, false, false, true, true, true},
       false, OffWifi::SETUP, false, espn::QR_SETUP_RESET, true, false},
      {"after Reset Wi-Fi, 10 minutes in: still setup", {600000, false, S::NONE, 0, 0, false, false, false, true, true, true},
       false, OffWifi::SETUP, false, espn::QR_SETUP_RESET, true, false},
      {"setup while the app hands over: Joining", {1000, true, S::NONE, 0, 0, false, false, true, false, true, false},
       true, OffWifi::SETUP, true, 0, true, false},
      {"a network typed by hand", {1000, false, S::JOINING, 0, 0, false, false, true, true, true, false},
       true, OffWifi::TYPED_JOINING, false, 0, false, false},
      {"typed beats lost", {600000, false, S::JOINING, 0, 0, true, true, true, true, true, false},
       true, OffWifi::TYPED_JOINING, false, 0, false, false},
      {"a typed network failed", {1000, false, S::FAILED, 0, 0, false, false, true, true, true, false},
       true, OffWifi::CANT_JOIN, false, 0, false, false},
      {"the app's handover failed 29.5 s ago", {30500, false, S::NONE, 1000, 0, false, false, true, false, true, false},
       true, OffWifi::CANT_JOIN, false, 0, false, false},
      {"the app's handover failed 30 s ago: back to setup", {31000, false, S::NONE, 1000, 0, false, false, true, false, true, false},
       true, OffWifi::SETUP, false, espn::QR_SETUP, true, true},
      {"Can't join beats lost", {600000, false, S::NONE, 590000, 0, true, true, true, false, true, false},
       true, OffWifi::CANT_JOIN, false, 0, false, false},
      {"a failed switch says Can't join", {600000, false, S::NONE, 0, 599000, true, true, true, true, false, false},
       true, OffWifi::CANT_JOIN, false, 0, false, false},
      {"not while the app is handing over again", {600000, true, S::NONE, 590000, 0, true, true, true, true, true, false},
       true, OffWifi::LOST, true, 0, false, false},
      {"a saved network, before the grace runs out, hotspot up: setup", {20000, false, S::NONE, 0, 0, true, false, true, true, true, false},
       false, OffWifi::SETUP, false, espn::QR_SETUP, true, false},
  };
  for (const Row &r : rows) {
    const OffWifiScreen s = espn::off_wifi_screen(r.f, r.wide);
    const bool ok = s.what == r.screen && s.joining == r.joining && s.owner == r.owner && s.extra == r.extra &&
                    s.side == r.side;
    if (!ok)
      std::printf("  %s: got %s joining %d owner %d extra %d side %d\n", r.what, name_of(s.what), s.joining, s.owner,
                  s.extra, s.side);
    check(ok, r.what);
  }
  {
    // Which network Can't join names, and how it says it.
    OffWifiFacts f{600000, false, TypedJoin::Show::FAILED, 590000, 599000, true, true, true, true, true, false};
    check(espn::off_wifi_screen(f, true).cant_join == CantJoin::SWITCH, "a failed switch is named first");
    f.switch_failed_ms = 0;
    check(espn::off_wifi_screen(f, true).cant_join == CantJoin::TYPED, "then a network typed by hand");
    f.typed = TypedJoin::Show::NONE;
    const OffWifiScreen app = espn::off_wifi_screen(f, true);
    check(app.cant_join == CantJoin::APP, "then the app's");
    BootLines l = espn::off_wifi_lines(app, 0, true, 600000, "Home");
    check(!std::strcmp(l.line[3], "password in the app") && !l.busy && !l.qr, "the app's: check it in the app, no bar");
    l = espn::off_wifi_lines(app, 0, true, 600000, "");
    check(!std::strcmp(l.line[1], "Wi-Fi"), "a blank name reads Wi-Fi");
    l = espn::off_wifi_lines(app, 0, false, 600000, "Home");
    check(!std::strcmp(l.line[2], "Check name") && !std::strcmp(l.line[3], "and password"), "on 64 px");
  }
}

static void stories() {
  {
    // A boot with no network, 64 px: setup, then the hotspot turn once the
    // hotspot is up.
    Panel p;
    p.now = 1000;
    p.ap_active = false;
    check(p.hold(6000, [](const Shot &s) {
      return s.s.what == OffWifi::SETUP && s.says("Scan to", "set up", "or open the", "Game Day app") && !s.l.qr;
    }), "new panel: the setup text first");
    check(p.hold(14000, [](const Shot &s) { return s.s.what == OffWifi::SETUP && s.frame == 1 && s.l.qr; }),
          "then the QR for 8 s");
    check(p.hold(19000, [](const Shot &s) { return s.frame == 0; }), "no hotspot turn before the hotspot is up");
    p.ap_active = true;
    check(p.hold(24000, [](const Shot &s) { return s.frame == 0 && !s.l.qr; }), "the hotspot comes up: the text first");
    check(p.hold(32000, [](const Shot &s) { return s.frame == 1 && s.l.qr; }), "then the QR");
    check(p.hold(37000, [](const Shot &s) {
      return s.frame == 2 && s.says("Join Wi-Fi", "Game Day", "2f6a70", "to set up") && !s.l.qr;
    }), "then the hotspot by name for 5 s");
    check(p.hold(30 * 60000, [](const Shot &s) { return s.s.what == OffWifi::SETUP && s.frame != 3; }),
          "setup for half an hour, never Lost, never the unplug turn");
  }
  {
    // After "Reset Wi-Fi", 128 px: a blank network in memory, the hotspot
    // up, the QR beside the lines, and the unplug turn last.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ap_active = true;
    p.in_setup = true;
    p.saved = "Home";
    p.power_cut_grace = false;
    p.now = 1000;
    check(p.hold(6000, [](const Shot &s) { return s.frame == 0 && s.l.qr && s.s.side; }),
          "128 px: the QR stays beside the setup text");
    check(p.hold(19000, [](const Shot &s) { return s.frame != 3; }), "text, QR, hotspot");
    check(p.hold(24000, [](const Shot &s) {
      return s.frame == 3 && s.says("Unplug it to", "use saved", "Wi-Fi again", "") && s.l.qr;
    }), "then unplug it to use the saved Wi-Fi");
    check(p.hold(30 * 60000, [](const Shot &s) { return s.s.what == OffWifi::SETUP; }),
          "the blank network never reads as lost");
  }
  {
    // A wrong password typed on the hotspot page of a new panel, 128 px.
    Panel p;
    p.wide = true;
    p.ap_active = true;
    p.now = 1000;
    check(p.hold(40000, [](const Shot &s) { return s.s.what == OffWifi::SETUP; }),
          "typed: setup before a network is typed");
    p.has_sta = true;
    p.ssid = "Home";
    p.password = "wrong";
    check(p.hold(70000, [](const Shot &s) {
      return s.s.what == OffWifi::TYPED_JOINING && s.says("Joining", "Home", "", "") && s.l.busy && !s.l.qr;
    }), "typed: Joining for 30 s");
    check(p.hold(100000, [](const Shot &s) {
      return s.s.what == OffWifi::CANT_JOIN && s.says("Can't join", "Home", "Check the name and", "password");
    }), "then Can't join for 30 s");
    check(p.hold(10 * 60000, [](const Shot &s) { return s.s.what == OffWifi::SETUP; }),
          "then back to setup while it keeps trying, never Lost");
  }
  {
    // A wrong password from the app on a new panel, 64 px.
    Panel p;
    p.ap_active = true;
    p.now = 1000;
    check(p.hold(20000, [](const Shot &s) { return s.s.what == OffWifi::SETUP; }),
          "app: setup before the app hands a network over");
    p.provisioning = true;
    p.has_sta = true;
    p.ssid = "Home";
    check(p.hold(35000, [](const Shot &s) {
      return s.s.what == OffWifi::SETUP && s.s.joining && s.says("Joining", "Home", "", "") && !s.l.qr;
    }), "the app hands it over: Joining");
    // The handover fails: improv clears the network and says when.
    p.provisioning = false;
    p.has_sta = false;
    p.ssid.clear();
    p.app_failed_ms = p.now;
    p.app_failed_ssid = "Home";
    check(p.hold(65000, [](const Shot &s) {
      return s.s.what == OffWifi::CANT_JOIN && s.says("Can't join", "Home", "Check name", "and password") && !s.l.busy;
    }), "Can't join for 30 s");
    check(p.hold(5 * 60000, [](const Shot &s) { return s.s.what == OffWifi::SETUP; }), "then setup again");
  }
  {
    // A power cut: the panel is up before the router, 64 px.
    Panel p;
    p.has_sta = true;
    p.ssid = p.saved = "Home";
    p.power_cut_grace = true;
    p.now = 500;
    check(p.hold(30500, [](const Shot &s) {
      return s.s.what == OffWifi::CONNECTING && s.says("Connecting", "Home", "", "");
    }), "power cut: Connecting for 30 s");
    check(p.hold(35000, [](const Shot &s) { return s.says("Waiting for", "Home", "", ""); }),
          "then Waiting for the network");
    check(p.hold(40000, [](const Shot &s) { return s.says("Power cut?", "Routers take", "a few", "minutes"); }),
          "taking turns with the power cut");
    p.ap_active = true;  // the hotspot starts 90 s in
    check(p.hold(180500, [](const Shot &s) { return s.s.what == OffWifi::WAITING && !s.l.qr; }),
          "waiting to 3 minutes, the hotspot up or not, no QR");
    check(p.hold(60 * 60000, [](const Shot &s) {
      return s.s.what == OffWifi::LOST && s.says("Lost Wi-Fi", "Home", "Trying again", "Scan to fix");
    }), "then Lost for the rest of the hour");
  }
  {
    // The offline restart in between, 128 px: Lost, the restart, Connecting
    // for 30 s, then Lost again, never Waiting.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.now = 600000;
    check(p.hold(660000, [](const Shot &s) { return s.s.what == OffWifi::LOST && s.l.qr && s.s.side; }),
          "a drop: Lost at once, QR beside it");
    Panel r;  // the restart: a software one, so no power cut grace
    r.wide = true;
    r.has_sta = true;
    r.ssid = r.saved = "Home";
    r.power_cut_grace = false;
    r.now = 500;
    check(r.hold(30500, [](const Shot &s) {
      return s.s.what == OffWifi::CONNECTING && s.says("Connecting to", "Home", "", "");
    }), "after the restart: Connecting for 30 s");
    r.ap_active = true;
    check(r.hold(30 * 60000, [](const Shot &s) { return s.s.what == OffWifi::LOST; }),
          "then Lost for half an hour, never Waiting");
  }
  {
    // A failed app handover in the middle of an outage, 64 px: Can't join,
    // then Lost again, not setup, though the app cleared the network.
    Panel p;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.ap_active = true;
    p.now = 600000;
    check(p.hold(620000, [](const Shot &s) { return s.s.what == OffWifi::LOST; }),
          "mid-outage handover: Lost before the app starts");
    p.provisioning = true;
    p.ssid = "New router";
    check(p.hold(640000, [](const Shot &s) {
      return s.s.what == OffWifi::LOST && s.s.joining && s.says("Joining", "New router", "", "");
    }), "the app hands over a new router's network: Joining");
    p.provisioning = false;
    p.has_sta = false;
    p.ssid.clear();
    p.app_failed_ms = p.now;
    p.app_failed_ssid = "New router";
    check(p.hold(670000, [](const Shot &s) { return s.s.what == OffWifi::CANT_JOIN; }), "Can't join for 30 s");
    check(p.hold(30 * 60000, [](const Shot &s) {
      return s.s.what == OffWifi::LOST && s.says("Lost Wi-Fi", "Home", "Trying again", "Scan to fix");
    }), "then Lost, naming the saved network, never setup");
  }
}

// The QR links off Wi-Fi, written out by hand.
static void qr_links() {
  char url[48];
  check(espn::lost_wifi_link(url, sizeof(url), "gameday-2f6a70") &&
            std::strcmp(url, "https://app.gameday-scoreboard.com/w2f6a70") == 0,
        "Lost Wi-Fi's link names the panel by its suffix");
  check(std::strlen(url) == 42, "and is 42 bytes, the most a 2 px a module QR fits");
  check(std::strlen(espn::QR_APP_LINK) == 40, "the setup link stays 40 bytes");
  check(espn::lost_wifi_link(url, sizeof(url), "gameday-000000") &&
            std::strcmp(url, "https://app.gameday-scoreboard.com/w000000") == 0,
        "an all-digit suffix");
  check(espn::lost_wifi_link(url, sizeof(url), "a-abcdef"), "any name ending in a suffix");
  // Names that don't end in a panel suffix keep the app link.
  std::strcpy(url, "untouched");
  check(!espn::lost_wifi_link(url, sizeof(url), "gameday-2F6A70"), "uppercase is not a suffix");
  check(!espn::lost_wifi_link(url, sizeof(url), "gameday-2f6a7"), "five characters");
  check(!espn::lost_wifi_link(url, sizeof(url), "gameday-2f6a700"), "seven characters");
  check(!espn::lost_wifi_link(url, sizeof(url), "gameday_2f6a70"), "no dash");
  check(!espn::lost_wifi_link(url, sizeof(url), "-2f6a7g"), "not hex");
  check(!espn::lost_wifi_link(url, sizeof(url), "2f6a70"), "nothing before the suffix");
  check(!espn::lost_wifi_link(url, sizeof(url), ""), "empty");
  check(!espn::lost_wifi_link(url, sizeof(url), nullptr), "null");
  check(!espn::lost_wifi_link(url, 42, "gameday-2f6a70"), "no room for the end byte");
  check(std::strcmp(url, "untouched") == 0, "a refusal writes nothing");
  check(espn::lost_wifi_link(url, 43, "gameday-2f6a70"), "exactly room");

  // The QR's owner is whoever the last turn was for, which is how the QR
  // knows it is Lost Wi-Fi's.
  BootQrTurns t;
  check(t.owner() == espn::QR_NONE, "no run yet");
  t.frame(1000, espn::QR_LOST, false);
  check(t.owner() == espn::QR_LOST, "Lost Wi-Fi's run");
  t.frame(1500, espn::QR_SETUP, true);
  check(t.owner() == espn::QR_SETUP, "setup's run, with the hotspot turn");
  t.frame(2000, espn::QR_NONE, false);
  check(t.owner() == espn::QR_NONE, "no run");
}

static void on_wifi_screens() {
  struct Row {
    const char *what;
    OnWifiFacts f;
    bool wide;
    OnWifi screen;
    int owner;
    bool extra, side, mark;
  };
  // joined_on, button, captive, holding, invite, qr, addr, invited, hotspot_setup, screen_dark
  const Row rows[] = {
      {"the joined moment covers the invitation", {true, false, false, false, true, true, false, false, true, false},
       true, OnWifi::JOINED, 0, false, false, false},
      {"the boot button ends it", {true, true, false, false, true, true, false, false, true, false},
       true, OnWifi::BUTTON, espn::QR_BUTTON, true, true, false},
      {"the button on a sign-in Wi-Fi: no QR", {false, true, true, false, false, false, false, true, false, false},
       true, OnWifi::BUTTON, 0, false, false, false},
      {"a sign-in page beats the invitation", {false, false, true, false, true, true, false, false, true, false},
       true, OnWifi::SIGN_IN, espn::QR_SIGN_IN, false, true, false},
      {"sign-in on 64 px", {false, false, true, false, false, false, false, true, false, false},
       false, OnWifi::SIGN_IN, espn::QR_SIGN_IN, false, false, false},
      {"holding for the first scoreboard", {false, false, false, true, true, true, false, false, true, false},
       true, OnWifi::LOADING, 0, false, false, false},
      {"the invitation with its QR, marked", {false, false, false, false, true, true, false, true, true, false},
       true, OnWifi::INVITE, espn::QR_INVITED, false, true, true},
      {"the invitation from the app, marked", {false, false, false, false, true, false, false, false, false, false},
       true, OnWifi::INVITE, 0, false, false, true},
      {"shown again this join: not marked twice", {false, false, false, false, true, true, false, true, false, false},
       false, OnWifi::INVITE, espn::QR_INVITED, false, false, false},
      {"a dark screen: not marked", {false, false, false, false, true, true, false, false, true, true},
       false, OnWifi::INVITE, espn::QR_INVITED, false, false, false},
      {"the address", {false, false, false, false, false, false, true, true, false, false},
       true, OnWifi::ADDRESS, 0, false, false, false},
      {"nothing to show: Loading", {false, false, false, false, false, false, false, true, false, false},
       true, OnWifi::LOADING, 0, false, false, false},
  };
  for (const Row &r : rows) {
    const OnWifiScreen s = espn::on_wifi_screen(r.f, r.wide);
    const bool ok = s.what == r.screen && s.owner == r.owner && s.extra == r.extra && s.side == r.side &&
                    s.mark_invited == r.mark;
    if (!ok)
      std::printf("  %s: got %d owner %d extra %d side %d mark %d\n", r.what, (int) s.what, s.owner, s.extra, s.side,
                  s.mark_invited);
    check(ok, r.what);
  }
}

static void on_wifi_text() {
  BootAddress a, odd, short_name;
  espn::boot_address(a, "gameday-2f6a70", "192.168.1.63");
  espn::boot_address(odd, "scoreboard-in-the-garage", "10.0.0.7");
  espn::boot_address(short_name, "den", "10.0.0.8");
  check(!std::strcmp(a.h1, "gameday-") && !std::strcmp(a.h2, "2f6a70.local") && !std::strcmp(a.or_ip, "or 192.168.1.63"),
        "the address splits after its dash");
  check(!std::strcmp(odd.h1, "scoreboard-in-the-garage.local") && odd.h2[0] == '\0',
        "a name that won't split stays on one line");
  check(!std::strcmp(short_name.h1, "den.local") && short_name.h2[0] == '\0', "a short name isn't split");
  struct Row {
    const char *what;
    OnWifi screen;
    int owner;
    int frame;
    bool wide;
    const BootAddress *a;
    const char *l0, *l1, *l2, *l3;
    bool qr, busy;
  };
  const Row rows[] = {
      {"joined: blank under the moment", OnWifi::JOINED, 0, 0, true, &a, "", "", "", "", false, false},
      {"button 64: the words", OnWifi::BUTTON, espn::QR_BUTTON, 0, false, &a, "Scan to open", "settings", "or type the",
       "address", false, false},
      {"button 64: the QR alone", OnWifi::BUTTON, espn::QR_BUTTON, 1, false, &a, "", "", "", "", true, false},
      {"button 64: the address", OnWifi::BUTTON, espn::QR_BUTTON, 2, false, &a, "gameday-", "2f6a70.local",
       "192.168.1.63", "", false, false},
      {"button 128: the address beside the QR", OnWifi::BUTTON, espn::QR_BUTTON, 1, true, &a, "gameday-",
       "2f6a70.local", "192.168.1.63", "", true, false},
      {"button 128, a name that won't split", OnWifi::BUTTON, espn::QR_BUTTON, 2, true, &odd,
       "scoreboard-in-the-garage.local", "10.0.0.7", "", "", true, false},
      {"button on sign-in, 128", OnWifi::BUTTON, 0, 0, true, &a, "In a browser, open", "gameday-2f6a70.local",
       "or 192.168.1.63", "", false, false},
      {"button on sign-in, 64", OnWifi::BUTTON, 0, 0, false, &a, "gameday-", "2f6a70.local", "192.168.1.63", "", false,
       false},
      {"button on sign-in, 64, a short name", OnWifi::BUTTON, 0, 0, false, &short_name, "Open", "den.local", "10.0.0.8",
       "", false, false},
      {"sign-in 64: the words", OnWifi::SIGN_IN, espn::QR_SIGN_IN, 0, false, &a, "Wi-Fi needs", "sign-in",
       "use home or", "a hotspot", false, false},
      {"sign-in 64: the QR", OnWifi::SIGN_IN, espn::QR_SIGN_IN, 1, false, &a, "Wi-Fi needs", "sign-in", "use home or",
       "a hotspot", true, false},
      {"invitation 64: the words", OnWifi::INVITE, espn::QR_INVITED, 0, false, &a, "Scan to", "pick a team", "", "",
       false, false},
      {"invitation 64: the QR", OnWifi::INVITE, espn::QR_INVITED, 1, false, &a, "", "", "", "", true, false},
      {"invitation 128: the QR beside", OnWifi::INVITE, espn::QR_INVITED, 0, true, &a, "Scan to", "pick a team", "", "",
       true, false},
      {"from the app, 64", OnWifi::INVITE, 0, 0, false, &a, "Next:", "Pick a team", "in the app", "", false, false},
      {"from the app, 128", OnWifi::INVITE, 0, 0, true, &a, "Next:", "Pick a team", "in the Game Day app", "", false,
       false},
      {"address 64", OnWifi::ADDRESS, 0, 0, false, &a, "Browser:", "gameday-", "2f6a70.local", "", false, false},
      {"address 128", OnWifi::ADDRESS, 0, 0, true, &a, "Open in a browser", "gameday-2f6a70.local", "", "", false,
       false},
      {"Loading 64", OnWifi::LOADING, 0, 0, false, &a, "", "Loading", "Bears", "", false, true},
      {"Loading 128", OnWifi::LOADING, 0, 0, true, &a, "", "Loading scores", "Bears", "", false, true},
  };
  for (const Row &r : rows) {
    const OnWifiScreen s{r.screen, r.owner, r.owner == espn::QR_BUTTON, false, false};
    const BootLines l = espn::on_wifi_lines(s, r.frame, r.wide, *r.a, "Bears");
    const bool ok = !std::strcmp(l.line[0], r.l0) && !std::strcmp(l.line[1], r.l1) && !std::strcmp(l.line[2], r.l2) &&
                    !std::strcmp(l.line[3], r.l3) && l.qr == r.qr && l.busy == r.busy;
    if (!ok)
      std::printf("  %s: [%s|%s|%s|%s] qr %d busy %d\n", r.what, l.line[0], l.line[1], l.line[2], l.line[3], l.qr,
                  l.busy);
    check(ok, r.what);
  }
}

int main() {
  turn_timing();
  typed_rule();
  screens();
  stories();
  qr_links();
  on_wifi_screens();
  on_wifi_text();
  std::printf("boot screen: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
