// The boot screen's text and QR turns (startup.h: BootQrTurns), and which
// network in memory counts as typed by hand (boot_typed_network), as
// boot_qr_cycle and boot_refresh in firmware/pages/boot.yaml use them.
#include <cstdio>
#include <cstring>

#include "startup.h"

using espn::BootQrTurns;

static int checks = 0, failures = 0;

static void check(bool ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    std::printf("FAIL: %s\n", what);
  }
}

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

int main() {
  turn_timing();
  typed_rule();
  std::printf("boot screen: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
