// What the boot screen shows while the panel is off Wi-Fi (startup.h:
// off_wifi_screen, off_wifi_lines, BootQrTurns, boot_typed_network) and
// once it is on (boot_join, on_wifi_screen, on_wifi_lines), run the way
// boot_refresh in firmware/pages/boot.yaml runs them: twice a second, the
// facts read from the Wi-Fi state, TypedJoin for a network typed by hand,
// the turns kept from one poll to the next, and boot_invited and
// boot_hotspot_setup kept through restarts.
#include <cstdio>
#include <cstring>
#include <string>

#include "fix_step.h"
#include "hotspot_use.h"
#include "startup.h"

using espn::BootLines;
using espn::BootQrTurns;
using espn::BootAddress;
using espn::CantJoin;
using espn::Join;
using espn::JoinFacts;
using espn::OffWifi;
using espn::OffWifiFacts;
using espn::OffWifiScreen;
using espn::OnWifi;
using espn::OnWifiFacts;
using espn::OnWifiScreen;
using espn::TypedJoin;

static_assert(espn::BOOT_BACK_ON_MS == wifi_list::FIX_BACK_ON_MS, "Back on shows as long as the step lasts");
static_assert(espn::BOOT_CANT_JOIN_MS == wifi_list::FIX_DIDNT_JOIN_MS, "Didn't join shows as long as the step lasts");
// A drop shows on the screen 10 s in (boot_wifi_lost_later in boot.yaml).
static const uint32_t LOST_SHOWS_MS = 10000;
static_assert(wifi_list::USE_HOTSPOT_MS <= LOST_SHOWS_MS + espn::FIX_NO_PHONE_MS, "a press when the screen asks has its join code on time");
static_assert(wifi_list::USE_HOTSPOT_MS >= espn::BOOT_GRACE_MS, "a press in a start never shows first setup");

static uint32_t later(uint32_t a, uint32_t b) { return a > b ? a : b; }

// The fix's step from the facts boot_refresh has, the way improv_ble's
// fix_step() gathers them: a join is the app's, a typed network's or a
// switch; a failed one is the app's or a switch's last failure, or a typed
// network's while it says so.
// A network handed over by hand, around the panel's own rule for it
// (wifi_list::HandTyped), the way improv_ble's set_trying_unsaved() and
// note_typed_join() call it.
struct Handover {
  bool unsaved = false;    // saved_networks still waits on it (60 s)
  wifi_list::HandTyped typed;
  uint32_t failed_ms = 0;  // its "didn't join" mark
  std::string tried;       // named at the start (unsaved_ssid_)
  // again: the name and password of the try still going (saved_networks).
  void start(const std::string &ssid, bool again = false) {
    this->unsaved = true;
    this->typed.start(again);
    this->tried = ssid;
  }
  // saved_networks gives up on it, off Wi-Fi.
  void over(uint32_t now) {
    if (this->unsaved && this->typed.over())
      this->failed_ms = now;
    this->unsaved = false;
  }
  void note(TypedJoin::Show show, uint32_t typed_failed_ms) {
    if (this->typed.note(show == TypedJoin::Show::JOINING, typed_failed_ms))
      this->failed_ms = later(this->failed_ms, typed_failed_ms);
  }
};

// What only the step's rule looks at: the button and the phones.
struct Around {
  bool pressed = false;         // the button was pressed: setup is open for a while
  bool app_linked = false;      // a phone is connected over Bluetooth
  bool hotspot_client = false;  // a phone is on the hotspot
  wifi_list::LostReason reason = wifi_list::LostReason::UNKNOWN;
};


static uint8_t step_of(const OffWifiFacts &f, const Around &a = Around{}, const Handover &h = Handover{}) {
  wifi_list::FixFacts x;
  x.saved = f.had_creds;
  x.joining = wifi_list::fix_joining(f.provisioning, h.unsaved, h.typed.joining || f.typed == TypedJoin::Show::JOINING,
                                     h.typed.failed, false);
  x.pressed = a.pressed;
  x.ble_link = a.app_linked;
  x.hotspot_client = a.hotspot_client;
  x.reason = a.reason;
  x.now_ms = f.now_ms;
  x.failed_ms = later(later(f.app_failed_ms, f.switch_failed_ms), h.failed_ms);
  return wifi_list::fix_step(x);
}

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
    case OffWifi::FIX:
      return "FIX";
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
  // Bluetooth setup's button, and a phone connected over Bluetooth or on
  // the hotspot.
  bool pressed = false, app_linked = false, hotspot_client = false;
  wifi_list::LostReason reason = wifi_list::LostReason::UNKNOWN;
  std::string hotspot_pw = "K7MQ3XRD";
  uint32_t app_failed_ms = 0, switch_failed_ms = 0;
  std::string app_failed_ssid, switch_failed_ssid;
  // boot_app_ssid: the station's name when the app's handover starts
  // (on_provisioning), read once.
  std::string app_ssid;
  bool was_provisioning = false;
  const char *suffix = "2f6a70";

  bool had_creds = false;
  bool join_fails = false;
  std::string lost_name;     // boot_lost_name
  uint32_t lost_picked = 0;  // boot_lost_picked
  TypedJoin typed_join;
  Handover handover;
  BootQrTurns turns;
  // millis() of the latest accepted press (improv_ble's press_start_ms()):
  // set when pressed goes true, again by press_again(), 0 when not pressed.
  uint32_t press_at = 0;
  void press_again() { this->press_at = this->now == 0 ? 1 : this->now; }
  // saved_networks gives up on the network handed over; improv_ble named
  // it at the start (failed_ssid()). ESPHome's station list may be blank by now (a rescan),
  // which handover_over_rescan() stands in for.
  void handover_over() { this->handover.over(this->now); }
  void handover_over_rescan() {
    this->ssid = "";
    this->handover_over();
  }
  espn::FixText text;

  Shot poll() {
    // The facts, as boot_refresh works them out.
    auto typed_show = TypedJoin::Show::NONE;
    const bool have_creds = this->has_sta && !this->ssid.empty();
    if (this->provisioning && !this->was_provisioning)
      this->app_ssid = this->ssid;
    this->was_provisioning = this->provisioning;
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
    this->handover.note(typed_show, this->typed_join.failed_ms());
    f.step = step_of(f, {this->pressed, this->app_linked, this->hotspot_client, this->reason}, this->handover);
    this->join_fails = wifi_list::fix_wants_password(this->join_fails, this->reason);
    f.join_fails = this->join_fails;
    if (!this->pressed)
      this->press_at = 0;
    else if (this->press_at == 0)
      this->press_again();
    f.press_ms = this->pressed ? std::max<uint32_t>(f.now_ms - this->press_at, 1) : 0;
    Shot shot{espn::off_wifi_screen(f, this->wide), 0, {}};
    const bool fix = shot.s.what == OffWifi::FIX;
    if (shot.s.what == OffWifi::SETUP)
      this->was_setup = true;
    shot.frame = this->turns.frame(this->now, shot.s.owner, shot.s.extra);
    // The one network the screen names.
    std::string name;
    const bool joining = shot.s.joining || (fix && shot.s.step == 5);
    const bool cant_join = shot.s.what == OffWifi::CANT_JOIN || (fix && shot.s.step == 7);
    if (shot.s.what == OffWifi::TYPED_JOINING || (joining && shot.s.typed))
      name = this->typed_join.ssid();
    else if (cant_join)
      name = shot.s.cant_join == CantJoin::SWITCH  ? this->switch_failed_ssid
             : shot.s.cant_join == CantJoin::TYPED ? std::string(this->typed_join.ssid())
             : this->handover.typed.named          ? this->handover.tried
                                                   : this->app_failed_ssid;
    else if (joining && this->provisioning && !this->app_ssid.empty())
      name = this->app_ssid;
    else if (joining)
      name = this->handover.unsaved && !this->handover.tried.empty() && !this->provisioning ? this->handover.tried
                                                                                          : this->ssid;
    else if (shot.frame == 2 && shot.s.what == OffWifi::SETUP)
      name = this->suffix;
    else if (shot.s.what == OffWifi::SETUP)
      name = "";
    else if (fix)
      name = this->lost_network();
    else
      name = this->saved.empty() ? this->ssid : this->saved;
    this->name_ = name;
    shot.l = espn::off_wifi_lines(shot.s, shot.frame, this->wide, this->now, this->name_.c_str(), "top button",
                                  &this->text, this->suffix, this->hotspot_pw.c_str());
    return shot;
  }

  // The lost steps' name, kept between polls as boot_refresh keeps it.
  // SavedNetworks::lost_network() has its own tests: here the saved one, or
  // with none the one in memory, which is blank while ESPHome rescans.
  const std::string &lost_network() {
    const std::string &name = this->saved.empty() ? this->ssid : this->saved;
    const uint32_t picked = name.empty() ? 0 : (uint32_t) std::hash<std::string>{}(name) | 1;
    if (espn::boot_lost_renamed(this->lost_picked, picked))
      this->lost_name = name;
    return this->lost_name;
  }
  // A join, on which boot_refresh forgets that name.
  void lost_over() {
    this->lost_picked = 0;
    this->lost_name.clear();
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
    int step = 0;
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
       true, OffWifi::FIX, false, 0, false, false, 1},
      {"software restart at 31 s: lost, never waiting", {31000, false, S::NONE, 0, 0, true, false, false, true, false, false},
       false, OffWifi::FIX, false, 0, false, false, 1},
      {"a drop after joining: lost at once", {2000, false, S::NONE, 0, 0, true, true, true, true, false, false},
       true, OffWifi::FIX, false, 0, false, false, 1},
      {"lost with the hotspot up stays lost", {600000, false, S::NONE, 0, 0, true, true, true, true, true, false},
       true, OffWifi::FIX, false, 0, false, false, 1},
      {"the app handing over in an outage: Joining", {600000, true, S::NONE, 0, 0, true, true, true, true, true, false},
       true, OffWifi::FIX, false, 0, false, false, 5},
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
      {"typed in an outage: Joining", {600000, false, S::JOINING, 0, 0, true, true, true, true, true, false},
       true, OffWifi::FIX, false, 0, false, false, 5},
      {"a typed network failed", {1000, false, S::FAILED, 0, 0, false, false, true, true, true, false},
       true, OffWifi::CANT_JOIN, false, 0, false, false},
      {"the app's handover failed 29.5 s ago", {30500, false, S::NONE, 1000, 0, false, false, true, false, true, false},
       true, OffWifi::CANT_JOIN, false, 0, false, false},
      {"the app's handover failed 30 s ago: back to setup", {31000, false, S::NONE, 1000, 0, false, false, true, false, true, false},
       true, OffWifi::SETUP, false, espn::QR_SETUP, true, true},
      {"the app's network failed in an outage: Didn't join", {600000, false, S::NONE, 590000, 0, true, true, true, false, true, false},
       true, OffWifi::FIX, false, 0, false, false, 7},
      {"a failed switch in an outage: Didn't join", {600000, false, S::NONE, 0, 599000, true, true, true, true, false, false},
       true, OffWifi::FIX, false, 0, false, false, 7},
      {"not while the app is handing over again", {600000, true, S::NONE, 590000, 0, true, true, true, true, true, false},
       true, OffWifi::FIX, false, 0, false, false, 5},
      {"a saved network, before the grace runs out, hotspot up: setup", {20000, false, S::NONE, 0, 0, true, false, true, true, true, false},
       false, OffWifi::SETUP, false, espn::QR_SETUP, true, false},
  };
  for (const Row &r : rows) {
    OffWifiFacts f = r.f;
    f.step = step_of(f);
    const OffWifiScreen s = espn::off_wifi_screen(f, r.wide);
    const bool ok = s.what == r.screen && s.joining == r.joining && s.owner == r.owner && s.extra == r.extra &&
                    s.side == r.side && s.step == r.step;
    if (!ok)
      std::printf("  %s: got %s joining %d owner %d extra %d side %d step %d\n", r.what, name_of(s.what), s.joining,
                  s.owner, s.extra, s.side, s.step);
    check(ok, r.what);
  }
  {
    // Which network Can't join names, and how it says it.
    OffWifiFacts f{600000, false, TypedJoin::Show::FAILED, 590000, 599000, false, false, true, true, true, false};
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
      return s.s.what == OffWifi::FIX && s.says("Can't find", "Home", "Press the", "top button") && !s.l.qr;
    }), "then can't find it for the rest of the hour, no QR");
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
    check(p.hold(660000, [](const Shot &s) {
      return s.s.what == OffWifi::FIX && !s.l.qr && s.l.lead &&
             s.says("Can't find Home", "Still trying.", "New Wi-Fi? Press", "the top button");
    }), "a drop: can't find it at once, full width, no QR");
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
    check(r.hold(30 * 60000, [](const Shot &s) { return s.s.what == OffWifi::FIX && s.s.step == 1; }),
          "then lost for half an hour, never Waiting");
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
    check(p.hold(620000, [](const Shot &s) { return s.s.what == OffWifi::FIX && s.s.step == 1; }),
          "mid-outage handover: lost before the app starts");
    p.provisioning = true;
    p.ssid = "New router";
    check(p.hold(630000, [](const Shot &s) {
      return s.s.what == OffWifi::FIX && s.s.step == 5 && s.says("Joining", "New router", "", "") && s.l.busy;
    }), "the app hands over a new router's network: Joining");
    p.ssid = "";  // ESPHome rescans between tries: its station list reads blank
    check(p.hold(640000, [](const Shot &s) { return s.s.step == 5 && s.says("Joining", "New router", "", ""); }),
          "still Joining New router while ESPHome rescans");
    p.provisioning = false;
    p.has_sta = false;
    p.ssid.clear();
    p.app_failed_ms = p.now;
    p.app_failed_ssid = "New router";
    check(p.hold(670000, [](const Shot &s) {
      return s.s.step == 7 && s.says("Didn't join", "New router", "Check the", "password");
    }), "Didn't join for 30 s");
    check(p.hold(30 * 60000, [](const Shot &s) {
      return s.s.what == OffWifi::FIX && s.says("Can't find", "Home", "Press the", "top button");
    }), "then lost, naming the saved network, never setup");
  }
  {
    // Router off, 128 px, nobody with the app: press the button, the app's
    // link, then after 20 s the hotspot's join code and its name and
    // password, until the 3 minutes run out.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.reason = wifi_list::LostReason::NOT_SEEN;
    p.now = 600000;
    const auto shows_pw = [](const Shot &s) {
      for (int i = 0; i < 4; i++)
        if (s.line(i) == "K7MQ3XRD")
          return true;
      return false;
    };
    check(p.hold(630000, [](const Shot &s) {
      return s.s.step == 1 && s.says("Can't find Home", "Still trying.", "New Wi-Fi? Press", "the top button") &&
             !s.l.qr && s.l.lead && s.l.busy;
    }), "step 1: can't find it, no QR");
    p.ap_active = true;
    check(p.hold(700000, [&](const Shot &s) { return s.s.step == 1 && !shows_pw(s); }),
          "the hotspot is up and its password isn't shown before the press");
    p.pressed = true;
    check(p.hold(720000, [](const Shot &s) {
      return s.s.step == 3 && s.says("Got it!", "Now open", "the Game Day", "app") && s.l.qr &&
             s.l.code == espn::QR_CODE_LOST && s.s.side && !s.l.busy && s.l.left > 88;
    }), "step 3: the app's link beside Got it for 20 s, the 3 minutes as a bar");
    check(p.hold(725000, [](const Shot &s) {
      return s.s.owner == espn::QR_LOST_JOIN && s.l.side == 0 && !s.l.qr &&
             s.says("Wi-Fi name:", "Game Day 2f6a70", "Password:", "K7MQ3XRD");
    }), "then the hotspot's name and password, full width, 5 s");
    check(p.hold(733000, [](const Shot &s) {
      return s.says("No app?", "Scan to", "connect", "your phone") && s.l.qr && s.l.code == espn::QR_CODE_WIFI &&
             s.s.side && s.l.side < 0;
    }), "then the join code beside No app?, 8 s");
    check(p.hold(780000, [](const Shot &s) { return s.s.step == 3 && s.l.left >= 0 && s.l.left < 90; }),
          "the bar shrinks");
    p.hotspot_client = true;
    check(p.hold(800000, [&](const Shot &s) {
      return s.s.step == 4 && s.says("Phone connected", "Pick your Wi-Fi", "on your phone", "") && !s.l.qr &&
             !shows_pw(s) && s.l.left < 0;
    }), "a phone on the hotspot: step 4, pick a network, no code, no password");
    p.hotspot_client = false;
    p.pressed = false;
    check(p.hold(900000, [&](const Shot &s) { return s.s.step == 1 && !shows_pw(s); }),
          "the 3 minutes are up: press again");
    // Pressed again, but the hotspot isn't up: the app's link only.
    p.pressed = true;
    p.ap_active = false;
    check(p.hold(960000, [&](const Shot &s) { return s.s.owner == espn::QR_LOST && !shows_pw(s); }),
          "no hotspot, no join code");
  }
  {
    // The button pressed as soon as the screen asks, 10 s into a drop: the
    // hotspot is up in time for the join code 20 s later.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    const uint32_t drop = 600000;
    p.now = drop + LOST_SHOWS_MS;
    p.pressed = true;
    check(p.hold(drop + wifi_list::USE_HOTSPOT_MS, [](const Shot &s) { return s.s.owner == espn::QR_LOST; }),
          "an early press: the app's link for its 20 s");
    p.ap_active = true;
    check(p.hold(drop + 40000, [](const Shot &s) { return s.s.owner == espn::QR_LOST_JOIN; }),
          "then the hotspot's turns at once, not at 90 s into the drop");
  }
  {
    // The button pressed 5 s into a start that can't join: the hotspot comes
    // up on the poll that ends Connecting, and it never reads as setup.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = "Home";
    p.now = 5000;
    p.pressed = true;
    check(p.hold(wifi_list::USE_HOTSPOT_MS + 500, [](const Shot &s) { return s.s.what == OffWifi::CONNECTING; }),
          "a press in a start: Connecting for its 30 s");
    p.ap_active = true;
    check(p.hold(60000, [](const Shot &s) { return s.s.what == OffWifi::FIX && s.s.owner == espn::QR_LOST_JOIN; }),
          "then the hotspot's turns, never Scan to set up");
  }
  {
    // The same on 64 px: the link takes turns with Got it, then after 20 s
    // the name and the password take a turn each; never a join code.
    Panel p;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.ap_active = true;
    p.pressed = true;
    p.now = 600000;
    check(p.hold(605000, [](const Shot &s) { return s.says("Got it!", "Now open", "the Game Day", "app") && !s.l.qr; }),
          "64: Got it, 5 s");
    check(p.hold(613000, [](const Shot &s) { return s.l.qr && s.l.code == espn::QR_CODE_LOST; }), "64: the link, 8 s");
    check(p.hold(620000, [](const Shot &s) { return s.s.owner == espn::QR_LOST; }), "64: round, until 20 s");
    p.turns = BootQrTurns();
    bool name = false, pw = false, wifi_code = false;
    p.hold(660000, [&](const Shot &s) {
      name |= s.says("Wi-Fi name:", "Game Day", "2f6a70", "");
      pw |= s.says("Password:", "K7MQ3XRD", "", "");
      wifi_code |= s.l.qr && s.l.code == espn::QR_CODE_WIFI;
      return true;
    });
    check(name && pw && !wifi_code, "64: the name and the password take turns, no join code");
    p.app_linked = true;
    check(p.hold(680000, [](const Shot &s) { return s.says("Connected!", "Look at", "your phone", ""); }),
          "64: a phone on Bluetooth after the press");
  }
  {
    // Password changed, 128 px: two failed joins say so, the press, a phone
    // over Bluetooth, the app's network, back on.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.ap_active = true;
    p.now = 600000;
    check(p.hold(610000, [](const Shot &s) { return s.s.step == 1; }), "unknown at first: step 1");
    p.reason = wifi_list::LostReason::JOIN_FAILS;
    check(p.hold(640000, [](const Shot &s) {
      return s.s.step == 2 && s.says("Can't join Home", "Password changed?", "Press the top button", "") && s.l.lead;
    }), "step 2: can't join, password changed");
    p.app_linked = true;
    check(p.hold(650000, [](const Shot &s) { return s.s.step == 2; }), "a phone before the press: still press");
    p.pressed = true;
    check(p.hold(700000, [](const Shot &s) {
      return s.s.step == 4 && s.says("Phone connected", "Type the password", "for Home", "on your phone") && !s.l.qr;
    }), "step 4 from step 2: type the password");
    p.reason = wifi_list::LostReason::UNKNOWN;  // the handover starts the reason over
    p.provisioning = true;
    check(p.hold(710000, [](const Shot &s) { return s.s.step == 5 && s.says("", "Joining Home", "", "") && s.l.busy; }),
          "step 5: Joining on one line");
    p.provisioning = false;
    p.app_failed_ms = p.now;
    p.app_failed_ssid = "Home";
    check(p.hold(740000, [](const Shot &s) {
      return s.s.step == 7 && s.says("Didn't join Home", "Check the password", "on your phone", "") && s.l.lead;
    }), "step 7: didn't join, 30 s");
    check(p.hold(760000, [](const Shot &s) {
      return s.s.step == 4 && s.says("Phone connected", "Type the password", "for Home", "on your phone");
    }), "then step 4 again while the phone stays, still the password");
  }
  {
    // Router gone, 128 px: after the press a phone on the hotspot types a
    // new network on its page with the wrong password. saved_networks waits
    // 60 s on it, the screen calls it failed at 30 s: the step says didn't
    // join with the screen, once, for 30 s.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.ap_active = true;
    p.now = 600000;
    p.pressed = true;
    p.hotspot_client = true;
    check(p.hold(605000, [](const Shot &s) { return s.s.step == 4; }), "typed: a phone on the hotspot, step 4");
    p.handover.start("Newnet");
    p.ssid = "Newnet";
    p.password = "wrong-one";
    const uint32_t typed_at = p.now;
    check(p.hold(typed_at + TypedJoin::FAILED_MS, [](const Shot &s) {
      return s.s.step == 5 && s.says("", "Joining Newnet", "", "");
    }), "typed: Joining Newnet for 30 s");
    check(p.hold(typed_at + 2 * TypedJoin::FAILED_MS, [](const Shot &s) {
      return s.s.step == 7 && s.says("Didn't join Newnet", "Check the password", "on your phone", "");
    }), "typed: TypedJoin says failed, so the step is 7 while saved_networks still waits");
    p.handover_over();  // its 60 s are up: the saved network back in memory
    p.ssid = "Home";
    p.password = "";
    check(p.hold(typed_at + 3 * TypedJoin::FAILED_MS, [](const Shot &s) { return s.s.step == 4; }),
          "typed: then step 4 again, didn't join not started over");
  }
  {
    // Router gone, 128 px: the hotspot page's network didn't join, and the
    // owner saves the same name and password again (the router was only
    // restarting). TypedJoin sees nothing new and keeps its first failure,
    // which isn't this try's: the step joins again, and says didn't join
    // only when saved_networks gives up on the new try.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.ap_active = true;
    p.now = 600000;
    p.pressed = true;
    p.hotspot_client = true;
    check(p.hold(605000, [](const Shot &s) { return s.s.step == 4; }), "again: step 4");
    p.handover.start("Newnet");
    p.ssid = "Newnet";
    p.password = "pw1";
    const uint32_t typed_at = p.now;
    check(p.hold(typed_at + TypedJoin::FAILED_MS, [](const Shot &s) { return s.s.step == 5; }),
          "again: the first try joins for 30 s");
    check(p.hold(typed_at + 40000, [](const Shot &s) { return s.s.step == 7; }), "again: then Didn't join");
    p.handover.start("Newnet");  // Save again, same name and password
    const uint32_t again_at = p.now;
    check(p.hold(again_at + 60000, [](const Shot &s) {
      return s.s.step == 5 && s.says("", "Joining Newnet", "", "");
    }), "again: Joining Newnet for the whole of the new try's minute, not the first try's Didn't join");
    p.handover_over();
    check(p.hold(p.now + 20000, [](const Shot &s) {
      return s.s.step == 7 && s.says("Didn't join Newnet", "Check the password", "on your phone", "");
    }), "again: and its own Didn't join when that minute is up");
  }
  {
    // The same, 128 px, with the first try still going: the hotspot's Joining
    // page is reloaded 20 s in, which saves the same name and password again.
    // TypedJoin goes on counting from the first save and says failed at 30 s.
    // The new try joins for its own minute, and Didn't join shows at its end.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.ap_active = true;
    p.now = 600000;
    p.pressed = true;
    p.hotspot_client = true;
    check(p.hold(605000, [](const Shot &s) { return s.s.step == 4; }), "reload: step 4");
    auto joining = [](const Shot &s) { return s.s.step == 5 && s.says("", "Joining Newnet", "", ""); };
    auto didnt = [](const Shot &s) {
      return s.s.step == 7 && s.says("Didn't join Newnet", "Check the password", "on your phone", "");
    };
    p.handover.start("Newnet");
    p.ssid = "Newnet";
    p.password = "wrong-one";
    check(p.hold(p.now + 20000, joining), "reload: the first try joins");
    p.handover.start("Newnet", true);
    check(p.hold(p.now + 60000, joining), "reload: Joining for the whole minute of the second, no Didn't join from the first");
    p.handover_over();
    p.ssid = "Home";
    p.password = "";
    check(p.hold(p.now + 29500, didnt), "reload: Didn't join as the second try ends");
    check(p.hold(p.now + 5000, [](const Shot &s) { return s.s.step == 7 || s.s.step == 4; }), "reload: for 30 s");
    check(p.poll().s.step == 4, "reload: then step 4 again");
    // Another password is a try like any other: Didn't join at 30 s.
    p.handover.start("Newnet");
    p.ssid = "Newnet";
    p.password = "wrong-two";
    check(p.hold(p.now + TypedJoin::FAILED_MS, joining), "reload: a new password joins for 30 s");
    check(p.hold(p.now + 20000, didnt), "reload: and then says so, as before");
  }
  {
    // The router refuses the password twice, which ends the reloaded try
    // before its minute, 40 s after the first save. TypedJoin has said failed
    // since 30 s and stops at 60 s; Didn't join goes on to 70 s, named.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.ap_active = true;
    p.now = 600000;
    p.pressed = true;
    p.hotspot_client = true;
    p.had_creds = true;
    p.app_failed_ssid = "Hotel";  // an earlier setup from the app
    p.handover.start("Newnet");
    p.ssid = "Newnet";
    p.password = "wrong-one";
    auto joining = [](const Shot &s) { return s.s.step == 5 && s.says("", "Joining Newnet", "", ""); };
    check(p.hold(622000, joining), "refused: the first try joins");
    p.handover.start("Newnet", true);
    check(p.hold(640000, joining), "refused: and the reloaded one");
    p.handover_over();
    p.ssid = "Home";
    p.password = "";
    check(p.hold(669500, [](const Shot &s) {
      return s.s.step == 7 && s.says("Didn't join Newnet", "Check the password", "on your phone", "");
    }), "refused: Didn't join names the network for its whole 30 s");
    check(p.hold(675000, [](const Shot &s) { return s.s.step == 7 || s.s.step == 4; }), "refused: then step 4");
  }
  {
    // The only saved network was forgotten, then the router went off, 128 px,
    // and the first poll lands while ESPHome rescans, with no name to read.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.joined = "Home";
    p.had_creds = true;
    p.ever_connected = true;
    p.reason = wifi_list::LostReason::NOT_SEEN;
    p.now = 600000;
    p.ssid = "";
    check(p.poll().line(0) == "Can't find Wi-Fi", "forgotten: no name to read yet");
    p.ssid = "Home";
    check(p.hold(605000, [](const Shot &s) { return s.line(0) == "Can't find Home"; }), "forgotten: named on the next poll");
    p.ssid = "";
    check(p.hold(610000, [](const Shot &s) { return s.line(0) == "Can't find Home"; }),
          "forgotten: and still named through the next rescan");

    // A press, and a typo of that network on the hotspot page. Its try ends
    // after 60 s, and a press then has the hotspot's name and password again.
    p.ap_active = true;
    p.pressed = true;
    p.hotspot_client = true;
    p.handover.start("Home");
    p.ssid = "Home";
    p.password = "typo";
    check(p.hold(p.now + 60000, [](const Shot &s) { return s.s.step == 5 && s.line(1) == "Joining Home"; }),
          "forgotten: Joining for the try's minute");
    p.handover_over();
    p.hotspot_client = false;
    p.pressed = false;
    check(p.hold(p.now + 29500, [](const Shot &s) { return s.s.step == 7 && s.line(0) == "Didn't join Home"; }),
          "forgotten: then Didn't join");
    p.now += 1000;
    check(p.poll().s.step == 1, "forgotten: then press the top button");
    p.pressed = true;
    bool named = false, shown = false;
    check(p.hold(p.now + 60000,
                 [&](const Shot &s) {
                   named |= s.line(1).find("2f6a70") != std::string::npos;
                   for (int i = 0; i < 4; i++)
                     shown |= s.line(i).find("K7MQ") != std::string::npos;
                   return s.s.step == 3;
                 }),
          "forgotten: the hotspot's step for a minute after the press");
    check(named && shown, "forgotten: the press shows the hotspot's name and password");

    // Back on Wi-Fi, on another network, forgotten too. The next outage opens
    // in a rescan: it doesn't name the network of the last one.
    p.pressed = false;
    p.lost_over();
    p.joined = "Cabin";
    p.now += 600000;
    p.ssid = "";
    check(p.poll().line(0) == "Can't find Wi-Fi", "forgotten: the next outage doesn't name the last one's network");
    p.ssid = "Cabin";
    p.now += 500;
    check(p.poll().line(0) == "Can't find Cabin", "forgotten: and names its own on the next poll");
  }
  {
    // Password changed, 128 px, no app: after the press a phone on the
    // hotspot types the saved name with a new password that is wrong too.
    // A saved name is no TypedJoin, so the step joins until saved_networks
    // gives up at 60 s; Didn't join then names that network.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.ap_active = true;
    p.reason = wifi_list::LostReason::JOIN_FAILS;
    p.now = 600000;
    p.pressed = true;
    p.hotspot_client = true;
    check(p.hold(605000, [](const Shot &s) { return s.s.step == 4; }), "saved name typed: step 4");
    p.handover.start("Home");
    p.password = "still-wrong";
    check(p.hold(640000, [](const Shot &s) { return s.s.step == 5 && s.says("", "Joining Home", "", ""); }),
          "saved name typed: Joining Home until saved_networks gives up");
    // ESPHome rescans between tries, and its station list reads blank.
    p.ssid = "";
    check(p.hold(665000, [](const Shot &s) { return s.s.step == 5 && s.says("", "Joining Home", "", ""); }),
          "saved name typed: still Joining Home while ESPHome rescans");
    // The 60 s are up in a rescan: Didn't join still names the network.
    p.handover_over_rescan();
    check(p.hold(695000, [](const Shot &s) {
      return s.s.step == 7 && s.says("Didn't join Home", "Check the password", "on your phone", "");
    }), "saved name typed: Didn't join names it");
  }
  {
    // A second press while setup is open starts its 3 minutes again, and the
    // bar with it, 128 px.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.ap_active = true;
    p.now = 600000;
    p.pressed = true;
    check(p.hold(750000, [](const Shot &s) { return s.s.step == 3; }), "pressed: step 3 for 150 s");
    p.press_again();
    check(p.hold(780000, [](const Shot &s) { return s.l.left >= 83; }),
          "pressed again at 150 s: 30 s later the bar is still 5/6 full");
    check(p.hold(927000, [](const Shot &s) { return s.l.left > 0; }),
          "and it runs out 3 minutes after the second press, not the first");
  }
  {
    // The password changed and the power went out, 128 px: the panel waits
    // for the router, so the lost step never showed, and the press still
    // leads to the password, not to a network to pick.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = "Home";
    p.ap_active = true;
    p.now = 60000;
    p.reason = wifi_list::LostReason::JOIN_FAILS;
    check(p.hold(70000, [](const Shot &s) { return s.s.what == OffWifi::WAITING; }), "join fails in the wait: waiting");
    p.pressed = true;
    check(p.hold(75000, [](const Shot &s) { return s.s.step == 3; }), "join fails in the wait: the press");
    p.app_linked = true;
    check(p.hold(80000, [](const Shot &s) {
      return s.s.step == 4 && s.says("Phone connected", "Type the password", "for Home", "on your phone");
    }), "join fails in the wait: type the password");
  }
  {
    // Pressed on step 1, before the panel knew why: the reason turns up
    // while Got it is on the screen, and step 4 follows it. It follows the
    // other way too, when the network then goes away.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = p.joined = "Home";
    p.ever_connected = true;
    p.now = 600000;
    check(p.hold(605000, [](const Shot &s) { return s.s.step == 1; }), "pressed early: step 1");
    p.pressed = true;
    check(p.hold(610000, [](const Shot &s) { return s.s.step == 3; }), "pressed early: Got it");
    p.reason = wifi_list::LostReason::JOIN_FAILS;
    check(p.hold(615000, [](const Shot &s) { return s.s.step == 3; }), "pressed early: the reason turns up");
    p.app_linked = true;
    check(p.hold(620000, [](const Shot &s) { return s.s.step == 4 && s.line(1) == "Type the password"; }),
          "pressed early: type the password");
    p.reason = wifi_list::LostReason::NOT_SEEN;
    check(p.hold(625000, [](const Shot &s) { return s.s.step == 4 && s.line(1) == "Pick your Wi-Fi"; }),
          "the network is gone: pick one");
  }
  {
    // A press 5 s into a normal start, 128 px: Connecting stays up, with no
    // fix on the screen for a join to end in Back on. Still off Wi-Fi once
    // the 30 s are up, Got it shows, its bar counted from the press.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = "Home";
    p.now = 500;
    check(p.hold(5000, [](const Shot &s) { return s.s.what == OffWifi::CONNECTING; }), "pressed at 5 s: connecting");
    p.pressed = true;
    check(p.hold(30500, [](const Shot &s) { return s.s.what == OffWifi::CONNECTING; }),
          "pressed at 5 s: still connecting for the first 30 s");
    check(p.hold(35000, [](const Shot &s) { return s.s.step == 3 && s.line(0) == "Got it!" && s.l.left < 87; }),
          "pressed at 5 s, no Wi-Fi by 30 s: Got it");
  }
  {
    // A press in the power cut wait ends it (fix step 3), 128 px.
    Panel p;
    p.wide = true;
    p.has_sta = true;
    p.ssid = p.saved = "Home";
    p.ap_active = true;
    p.now = 100000;
    check(p.hold(101000, [](const Shot &s) { return s.s.what == OffWifi::WAITING; }), "waiting at 100 s");
    p.pressed = true;
    check(p.hold(110000, [](const Shot &s) { return s.s.step == 3 && s.says("Got it!", "Now open", "the Game Day", "app"); }),
          "the press ends the wait: Got it");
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

  // The hotspot's join code, written out by hand.
  check(espn::wifi_join_qr(url, sizeof(url), "2f6a70", "K7MQ3XRD") &&
            std::strcmp(url, "WIFI:T:WPA;S:Game Day 2f6a70;P:K7MQ3XRD;;") == 0,
        "the join code names the hotspot and its password");
  check(std::strlen(url) == 41, "and is 41 bytes, inside what a 2 px a module QR fits");
  std::strcpy(url, "untouched");
  check(!espn::wifi_join_qr(url, sizeof(url), "2f6a70", ""), "no password: no code");
  check(!espn::wifi_join_qr(url, sizeof(url), "2f6a70", "K7MQ3XR;"), "a character outside the alphabet");
  check(!espn::wifi_join_qr(url, sizeof(url), "2f6a7", "K7MQ3XRD"), "a short suffix");
  check(std::strcmp(url, "untouched") == 0, "a refusal writes nothing");
  check(!espn::wifi_join_qr(url, 41, "2f6a70", "K7MQ3XRD") && url[0] == '\0', "no room for the end byte");
  check(espn::wifi_join_qr(url, 42, "2f6a70", "K7MQ3XRD"), "exactly room");
}

static void joins() {
  // A join's first poll: what it shows after the joined moment, and when the
  // screen hides.
  struct Row {
    const char *what;
    JoinFacts f;
    bool same, app, moment, hotspot_setup, save, invite, qr, addr;
    uint32_t hide_ms;
  };
  // ssid, joined, app, typed, was_setup, hotspot_setup, invited, setup_done, show_address
  const Row rows[] = {
      {"set up on the hotspot page", {"Home", "", "", "", true, false, false, false, false},
       false, false, true, true, true, true, true, false, 49000},
      {"typed on the hotspot page in an outage", {"Home", "Old", "", "Home", false, false, true, true, false},
       false, false, true, true, true, true, true, false, 49000},
      {"set up from the app: no QR", {"Home", "", "Home", "", true, false, false, false, false},
       false, true, true, false, false, true, false, false, 49000},
      {"the app clears a hotspot setup", {"Home", "", "Home", "", true, true, false, false, false},
       false, true, true, false, true, true, false, false, 49000},
      {"after a restart a put-off hotspot setup keeps its QR", {"Home", "", "", "", false, true, false, true, false},
       false, false, false, true, false, true, true, false, 45000},
      {"even when invited before", {"Home", "", "", "", false, true, true, true, false},
       false, false, false, true, false, true, true, false, 45000},
      {"a new panel's first boot on a saved network", {"Home", "", "", "", false, false, false, false, false},
       false, false, false, false, false, true, false, false, 45000},
      {"invited, with a team: the board", {"Home", "", "", "", false, false, true, true, false},
       false, false, false, false, false, false, false, false, 0},
      {"no team but invited: the board", {"Home", "", "", "", false, false, true, false, false},
       false, false, false, false, false, false, false, false, 0},
      {"Show address at boot", {"Home", "", "", "", false, false, true, true, true},
       false, false, false, false, false, false, false, true, 8000},
      {"back on the same network: no address", {"Home", "Home", "", "", false, false, true, true, true},
       true, false, false, false, false, false, false, false, 0},
      {"the same network handed over again: no moment", {"Home", "Home", "Home", "", true, false, true, true, false},
       true, true, false, false, false, false, false, false, 0},
      {"a fallback to another saved network: the address", {"Cabin", "Home", "", "", false, false, true, true, true},
       false, false, false, false, false, false, false, true, 8000},
      {"the app hands over a new router mid-outage", {"New", "Home", "New", "", false, false, true, true, true},
       false, true, true, false, false, false, false, true, 12000},
      {"a typed name matched only when on a network", {"", "", "", "", false, false, true, true, false},
       false, false, false, false, false, false, false, false, 0},
      {"back on after a fix the screen showed: Back on, 5 s", {"Home", "Home", "", "", false, false, true, true, true, true},
       true, false, false, false, false, false, false, false, 5000},
      {"the app's new router ends a fix: Back on, not the moment", {"New", "Home", "New", "", false, false, true, true, false, true},
       false, true, false, false, false, false, false, false, 5000},
      {"a fix on the hotspot page: Back on, then the panel's QR", {"Home", "Home", "", "Home", false, false, true, true, false, true},
       true, false, false, true, true, true, true, false, 50000},
  };
  for (const Row &r : rows) {
    const Join j = espn::boot_join(r.f);
    const uint32_t hide = espn::join_hide_ms(j);
    const bool ok = j.same == r.same && j.app == r.app && j.moment == r.moment && j.hotspot_setup == r.hotspot_setup &&
                    j.save == r.save && j.invite == r.invite && j.qr == r.qr && j.addr == r.addr && hide == r.hide_ms;
    if (!ok)
      std::printf("  %s: same %d app %d moment %d hotspot %d save %d invite %d qr %d addr %d hide %u\n", r.what, j.same,
                  j.app, j.moment, j.hotspot_setup, j.save, j.invite, j.qr, j.addr, hide);
    check(ok, r.what);
    check(j.back_on == r.f.fix, "Back on only after a fix the screen showed");
  }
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

// The two flags kept in flash through a restart.
struct Flash {
  bool invited = false, hotspot_setup = false;
  int writes = 0;
};

// A panel on Wi-Fi, as boot_refresh, boot_hide and the joined moment run
// it. A restart is a new OnPanel on the same Flash.
struct OnPanel {
  explicit OnPanel(Flash &flash) : flash(flash) {}
  Flash &flash;
  bool wide = false;
  uint32_t now = 1000;
  bool setup_done = true, show_address = false, captive = false, dark = false, board_ready = true;
  std::string app_ssid, typed_ssid;
  // In RAM, cleared by a restart.
  bool was_setup = false;
  std::string joined_ssid;
  uint32_t ip_shown_ms = 0, joined_until = 0, hide_at = 0, hold_since = 0;
  bool invite = false, qr = false, addr = false, hidden = false;
  // A step of the Wi-Fi fix showed off Wi-Fi, and when Back on ends.
  bool fix_shown = false;
  uint32_t back_on_until = 0;
  espn::FixText text;
  BootQrTurns turns;

  // Off Wi-Fi with the screen off_wifi_screen picks, and what that screen
  // changes (boot_wifi_lost clears the join; setup clears the hotspot flag).
  OffWifi off(const OffWifiFacts &f) {
    this->ip_shown_ms = this->hold_since = this->joined_until = this->hide_at = 0;
    this->hidden = false;
    const OffWifi what = espn::off_wifi_screen(f, this->wide).what;
    if (what == OffWifi::FIX)
      this->fix_shown = true;
    if (what == OffWifi::SETUP) {
      this->was_setup = true;
      if (this->flash.hotspot_setup) {
        this->flash.hotspot_setup = false;
        this->flash.writes++;
      }
    }
    return what;
  }

  void hide() {
    this->joined_until = 0;
    if (this->captive)
      return;
    if (this->hold_since == 0 && !this->board_ready)
      this->hold_since = this->now;
    if (!espn::boot_hold(this->board_ready, this->hold_since, this->now)) {
      this->hold_since = 0;
      this->hidden = true;
    }
  }

  BootAddress address;  // the lines point into it, so it outlives poll()

  // One poll on `ssid`. Returns false with the screen hidden.
  bool poll(const char *ssid, OnWifiScreen &s, BootLines &l, int &frame) {
    if (this->hide_at != 0 && this->now >= this->hide_at) {
      this->hide_at = 0;
      this->hide();
    }
    if (this->joined_until != 0 && this->now >= this->joined_until)
      this->joined_until = 0;
    if (this->hidden)
      return false;
    Join join{};
    if (this->ip_shown_ms == 0) {
      join = espn::boot_join({ssid, this->joined_ssid.c_str(), this->app_ssid.c_str(), this->typed_ssid.c_str(),
                              this->was_setup, this->flash.hotspot_setup, this->flash.invited, this->setup_done,
                              this->show_address, this->fix_shown});
      this->fix_shown = false;
      this->back_on_until = join.back_on ? this->now + espn::BOOT_BACK_ON_MS : 0;
      if (join.save) {
        this->flash.hotspot_setup = join.hotspot_setup;
        this->flash.writes++;
      }
      this->qr = join.qr;
      this->was_setup = false;
      this->app_ssid.clear();
      this->joined_ssid = ssid;
      this->invite = join.invite;
      this->addr = join.addr;
      if (join.moment)
        this->joined_until = this->now + espn::BOOT_JOINED_MS;
    }
    s = espn::on_wifi_screen({this->joined_until != 0, false, this->captive, this->hold_since != 0, this->invite,
                              this->qr, this->addr, this->flash.invited, this->flash.hotspot_setup,
                              this->invite && this->dark, this->now < this->back_on_until},
                             this->wide);
    if (s.mark_invited) {
      this->flash.invited = true;
      this->flash.hotspot_setup = false;
      this->flash.writes++;
    }
    frame = this->turns.frame(this->now, s.owner, s.extra);
    BootAddress &a = this->address;
    espn::boot_address(a, "gameday-2f6a70", "192.168.1.63");
    l = s.what == OnWifi::BACK_ON ? espn::back_on_lines(this->wide, ssid, this->text)
                                  : espn::on_wifi_lines(s, frame, this->wide, a, "Bears");
    if (this->ip_shown_ms == 0) {
      this->ip_shown_ms = this->now;
      const uint32_t ms = espn::join_hide_ms(join);
      if (ms == 0)
        this->hide();
      else
        this->hide_at = this->now + ms;
    }
    if (this->hold_since != 0 && !espn::boot_hold(this->board_ready, this->hold_since, this->now))
      this->hide();
    return true;
  }

  // Polls every 500 ms until `until`, and checks each poll with ok(); a
  // hidden screen is OnWifi::LOADING with every line null.
  template <typename Ok> bool hold(const char *ssid, uint32_t until, Ok ok) {
    bool all = true;
    for (; this->now < until; this->now += 500) {
      OnWifiScreen s{OnWifi::LOADING, 0, false, false, false};
      BootLines l{{nullptr, nullptr, nullptr, nullptr}, false, false};
      int frame = 0;
      const bool shown = this->poll(ssid, s, l, frame);
      if (!ok(shown, s, frame, l)) {
        if (all)
          std::printf("  at %u ms: shown %d screen %d frame %d [%s|%s|%s|%s]\n", this->now, shown, (int) s.what, frame,
                      shown ? l.line[0] : "", shown ? l.line[1] : "", shown ? l.line[2] : "", shown ? l.line[3] : "");
        all = false;
      }
    }
    return all;
  }
};

static bool says(const BootLines &l, const char *a, const char *b, const char *c, const char *d) {
  return !std::strcmp(l.line[0], a) && !std::strcmp(l.line[1], b) && !std::strcmp(l.line[2], c) &&
         !std::strcmp(l.line[3], d);
}

// The screen is hidden. A join with nothing to show draws one poll of
// Loading before its hide, as boot_refresh does.
static bool gone(bool shown, const OnWifiScreen &, int, const BootLines &) { return !shown; }
static bool flash_loading(bool shown, const OnWifiScreen &s, int, const BootLines &) {
  return shown && s.what == OnWifi::LOADING;
}

static void on_wifi_stories() {
  // now, provisioning, typed, app_failed, switch_failed, had_creds, ever, grace, has_sta, ap, in_setup
  const OffWifiFacts new_panel{1000, false, TypedJoin::Show::NONE, 0, 0, false, false, true, false, true, false};
  const OffWifiFacts dropped{3000, false, TypedJoin::Show::NONE, 0, 0, true, true, true, true, false, false};
  {
    // Set up on the hotspot page, 64 px, dropped during the joined moment,
    // so the invitation never drew. After a restart: the invitation with
    // its QR, once.
    Flash flash;
    OnPanel p(flash);
    p.setup_done = false;
    check(p.off(new_panel) == OffWifi::SETUP, "hotspot: setup before the network is typed");
    check(p.hold("Home", 3000, [](bool shown, const OnWifiScreen &s, int, const BootLines &l) {
      return shown && s.what == OnWifi::JOINED && says(l, "", "", "", "") && !l.qr;
    }), "hotspot: joined, the moment covers the lines");
    check(flash.hotspot_setup && !flash.invited && flash.writes == 1, "hotspot: the setup is saved at the join");
    check(p.off(dropped) == OffWifi::FIX, "hotspot: the drop is the fix's first step, not setup");
    check(flash.hotspot_setup && !flash.invited, "hotspot: the drop keeps the flag");
    OnPanel r(flash);
    r.setup_done = false;
    check(r.hold("Home", 6000, [](bool shown, const OnWifiScreen &s, int, const BootLines &l) {
      return shown && s.what == OnWifi::INVITE && says(l, "Scan to", "pick a team", "", "") && !l.qr;
    }), "after the restart: no moment, the invitation's words");
    check(flash.invited && !flash.hotspot_setup && flash.writes == 2, "the invitation is saved as drawn");
    check(r.hold("Home", 14000, [](bool shown, const OnWifiScreen &s, int, const BootLines &l) {
      return shown && s.what == OnWifi::INVITE && l.qr && says(l, "", "", "", "");
    }), "then the panel's QR for 8 s");
    check(r.hold("Home", 46000, [](bool shown, const OnWifiScreen &s, int, const BootLines &) {
      return shown && s.what == OnWifi::INVITE;
    }), "taking turns until 45 s");
    check(r.hold("Home", 47000, gone),
          "then the board");
    OnPanel again(flash);
    again.setup_done = false;
    check(again.hold("Home", 1500, flash_loading), "the next restart: one poll of Loading as it hides");
    check(again.hold("Home", 10000, gone), "then the board");
    check(flash.writes == 2, "nothing more written");
  }
  {
    // Set up from the app on a new panel, 128 px: the moment, then the
    // invitation with no QR.
    Flash flash;
    OnPanel p(flash);
    p.wide = true;
    p.setup_done = false;
    p.off(new_panel);
    p.app_ssid = "Home";
    check(p.hold("Home", 5000, [](bool shown, const OnWifiScreen &s, int, const BootLines &) {
      return shown && s.what == OnWifi::JOINED;
    }), "app: the joined moment for 4 s");
    check(p.hold("Home", 50000, [](bool shown, const OnWifiScreen &s, int, const BootLines &l) {
      return shown && s.what == OnWifi::INVITE && says(l, "Next:", "Pick a team", "in the Game Day app", "") && !l.qr;
    }), "app: Next, pick a team in the app, no QR, to 49 s");
    check(p.hold("Home", 51000, gone),
          "app: then the board");
    check(flash.invited && !flash.hotspot_setup, "app: invited, no hotspot flag");
  }
  {
    // The invitation while the screen is dark waits for a later boot.
    Flash flash;
    flash.hotspot_setup = true;
    OnPanel p(flash);
    p.dark = true;
    check(p.hold("Home", 47000, [](bool shown, const OnWifiScreen &s, int, const BootLines &) {
      return !shown || s.what == OnWifi::INVITE;
    }), "dark: the invitation runs unseen");
    check(!flash.invited && flash.hotspot_setup && flash.writes == 0, "dark: not marked, kept for the next boot");
  }
  {
    // "Show address at boot", 64 px: the address for 8 s; back on the same
    // network after a drop, straight to the board.
    Flash flash;
    flash.invited = true;
    OnPanel p(flash);
    p.show_address = true;
    check(p.hold("Home", 9000, [](bool shown, const OnWifiScreen &s, int, const BootLines &l) {
      return shown && s.what == OnWifi::ADDRESS && says(l, "Browser:", "gameday-", "2f6a70.local", "");
    }), "address for 8 s");
    check(p.hold("Home", 10000, gone),
          "then the board");
    p.off(dropped);
    p.now += 10000;
    check(p.hold("Home", p.now + 5000, [](bool shown, const OnWifiScreen &s, int, const BootLines &l) {
      return shown && s.what == OnWifi::BACK_ON && says(l, "Back on", "Home", "", "") && !l.qr && !l.busy;
    }), "back on the same network after the drop showed: Back on for 5 s");
    check(p.hold("Home", p.now + 10000, gone), "then the board");
    p.wide = true;
    p.off(dropped);
    p.now += 10000;
    check(p.hold("Home", p.now + 5000, [](bool shown, const OnWifiScreen &s, int, const BootLines &l) {
      return shown && s.what == OnWifi::BACK_ON && says(l, "", "Back on Home", "", "");
    }), "on 128 px: Back on <network> on one line");
    p.wide = false;
  }
  {
    // The board isn't ready when the screen would hide: Loading until it is,
    // or for 10 s at most.
    Flash flash;
    flash.invited = true;
    OnPanel p(flash);
    p.board_ready = false;
    check(p.hold("Home", 5000, [](bool shown, const OnWifiScreen &s, int, const BootLines &l) {
      return shown && s.what == OnWifi::LOADING && says(l, "", "Loading", "Bears", "") && l.busy;
    }), "Loading while the first scoreboard isn't ready");
    p.board_ready = true;
    check(p.hold("Home", 5500, flash_loading) && p.hold("Home", 6000, gone), "the board once it is");
    OnPanel slow(flash);
    slow.board_ready = false;
    check(slow.hold("Home", 11500, flash_loading), "a slow board: Loading for 10 s");
    check(slow.hold("Home", 12000, gone), "then the screen hides over whatever the board has");
  }
  {
    // A Wi-Fi that wants a sign-in, 64 px: its words and the app's QR take
    // turns, and no hide timer takes them down.
    Flash flash;
    flash.invited = true;
    OnPanel p(flash);
    p.captive = true;
    check(p.hold("Hotel", 6000, [](bool shown, const OnWifiScreen &s, int, const BootLines &l) {
      return shown && s.what == OnWifi::SIGN_IN && says(l, "Wi-Fi needs", "sign-in", "use home or", "a hotspot") && !l.qr;
    }), "sign-in: the words");
    check(p.hold("Hotel", 14000, [](bool shown, const OnWifiScreen &, int, const BootLines &l) { return shown && l.qr; }),
          "then the QR");
    check(p.hold("Hotel", 10 * 60000, [](bool shown, const OnWifiScreen &s, int, const BootLines &) {
      return shown && s.what == OnWifi::SIGN_IN;
    }), "sign-in stays up");
  }
}

int main() {
  turn_timing();
  typed_rule();
  screens();
  stories();
  qr_links();
  joins();
  on_wifi_screens();
  on_wifi_text();
  on_wifi_stories();
  std::printf("boot screen: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
