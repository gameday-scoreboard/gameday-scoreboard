// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Game-day wake and After the game. Wake turns a panel that is off back on a
// set time before a game of the owner's team or one of their favorites
// starts. After the game says what the panel does once that game's final has
// been up for the league's linger: stay on the scoreboard (as before), turn
// off, or show the clock until the next game is near. The night schedule
// (night.h) still has the last word on brightness, so a panel woken inside
// its hours stays dim or dark until the game is live. Off out of the box.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <string>

namespace espn {

constexpr int kWakeLeadDefault = 15;
constexpr int kWakeLeadMin = 5;
constexpr int kWakeLeadMax = 120;
// ESPN can keep a game "pre" well past its listed start (a rain delay), so a
// kickoff stays the one the wake is for this long after it.
static const int64_t kWakeLateS = 3 * 3600;

// What the panel does between games. SCOREBOARD is 0 so a saved spare byte
// keeps today's behavior; the page and the apps list only the ones this
// firmware has. SMART is the Smart board page (firmware/pages/smart_board.yaml),
// EFFECTS the Effects page (firmware/pages/effects.yaml) and FLIGHTS the
// Flights page (firmware/pages/flights.yaml) and WEATHER the Weather page
// (firmware/pages/weather.yaml) until the next game is near.
enum class After : uint8_t { SCOREBOARD = 0, OFF = 1, CLOCK = 2, SMART = 3, EFFECTS = 4, FLIGHTS = 5, WEATHER = 6 };
static const uint8_t kAfterCount = 7;

inline const char *after_word(uint8_t a) {
  switch ((After) a) {
    case After::OFF:
      return "off";
    case After::CLOCK:
      return "clock";
    case After::SMART:
      return "smartboard";
    case After::EFFECTS:
      return "effects";
    case After::FLIGHTS:
      return "flights";
    case After::WEATHER:
      return "weather";
    default:
      return "scoreboard";
  }
}

// "off" -> 1; -1 for a word this firmware doesn't have
inline int after_parse(const std::string &v) {
  for (uint8_t a = 0; a < kAfterCount; a++)
    if (v == after_word(a))
      return a;
  return -1;
}

inline int clamp_wake_lead(int minutes) {
  return minutes < kWakeLeadMin ? kWakeLeadMin : minutes > kWakeLeadMax ? kWakeLeadMax : minutes;
}

// Kept in flash. Its size is fixed: a blob that changes size fails to load
// and resets every setting in it, so later settings take the spare bytes.
struct WakePrefs {
  uint8_t on;     // 1 = wake before a game
  uint8_t lead;   // minutes before the start
  uint8_t after;  // After
  // 1 = Holiday effects off (fx_theme.h). An "off" byte, so a spare byte
  // from before it reads as on.
  uint8_t noholiday;
  uint8_t spare[4];
} __attribute__((packed));
static_assert(sizeof(WakePrefs) == 8,
              "WakePrefs is saved: a new size needs a new preference key or a migration, not a new number");

inline WakePrefs wake_defaults() {
  WakePrefs p{};
  p.lead = kWakeLeadDefault;
  return p;
}

// A blob from flash that can't be right (a later firmware's, or damage)
// goes back to the defaults field by field.
inline void wake_sanitize(WakePrefs &p) {
  p.on = p.on ? 1 : 0;
  if (p.lead < kWakeLeadMin || p.lead > kWakeLeadMax)
    p.lead = kWakeLeadDefault;
  if (p.after >= kAfterCount)
    p.after = (uint8_t) After::SCOREBOARD;
  p.noholiday = p.noholiday ? 1 : 0;
}

// True from lead minutes before the kickoff until kWakeLateS after it.
inline bool wake_window(int64_t kick, int64_t now, uint8_t lead) {
  return kick > 0 && now >= kick - (int64_t) lead * 60 && now < kick + kWakeLateS;
}

// What the wake remembers between ticks. Kept in RTC memory by the
// component, so a restart (the nightly update) doesn't light a panel that
// After the game turned off, or wake it twice for one game.
struct WakeState {
  int64_t woke_for{0};   // the kickoff the panel last woke for
  int64_t ended_at{0};   // when the owner's game stopped being live, 0 when none is ending
  // How long that final stays up. While lit, the wait for the game the
  // panel woke for, in that game's league, set at the wake.
  uint32_t linger_s{0};
  bool was_live{false};
  bool asleep{false};  // After the game turned the panel off and nothing has turned it on since
  // A remote button that follows something (a team, a playlist, Live games)
  // or asks for the Scoreboard ended this stretch between games: the clock
  // or Smart board stays down until a game of the owner's is live again,
  // so it comes back after that game's final.
  bool held{false};
  // The wake turned the panel on, and since then no game of the owner's was
  // live, nobody turned it off, went away (WakeInputs::away) or picked
  // another team or playlist, and, unless After the game is Turn off, no
  // start has stopped being near.
  bool lit{false};
};

// What the panel knows about the owner's games being on.
struct OwnerGames {
  bool away{false};        // a page other than the Scoreboard or Weather is picked
  bool others{false};      // Live games on a live game, which can be anyone's
  bool followed{false};    // a game the panel follows is on (never while away)
  bool board{false};       // the owner's game on the board was on at its last read, once a minute while away
  bool scan_board{false};  // the last Live games scan had that game on
  bool scan_other{false};  // and another game of the owner's, which nothing reads while away
};

// For the night schedule. Away, a scan is too old to go by: no new one comes,
// so a game it had on would keep the panel bright all night.
inline bool owner_live_night(const OwnerGames &o) {
  return o.others ? o.board || (!o.away && (o.scan_board || o.scan_other)) : o.followed;
}

// For Wake and After the game. Picking a page isn't the game ending, so away
// the game counts until its final is read. Another game of the owner's counts
// until the Scoreboard is back, since nothing reads its final.
inline bool owner_live_wake(const OwnerGames &o) {
  return owner_live_night(o) || (o.away && (o.others ? o.scan_other : o.board));
}

struct WakeInputs {
  bool clock_valid{false};
  bool has_team{false};  // a team or favorite is picked
  int64_t now{0};
  int64_t kick{0};  // the soonest start of a game of the owner's still ahead, 0 for none
  bool owner_live{false};
  uint32_t linger_s{0};  // the league's linger, for a game that ends now
  uint32_t kick_linger_s{0};  // the linger of kick's own league, for a wake that finds it called off
  bool power_on{true};
  bool away{false};    // any page picked, Weather too, or a mode that isn't about the owner's teams
  bool others{false};  // Live games on somebody else's game, where kick can miss the owner's
};

enum class WakeStep : uint8_t { NONE, WAKE, SLEEP };

// The owner took the panel back from the wake (turned it off, picked a page,
// a team or a playlist): a game called off no longer turns it off.
inline void wake_unlit(WakeState &s) {
  if (!s.lit)
    return;
  s.lit = false;
  s.ended_at = 0;
}

// One tick. WAKE turns Power on (the panel only does it when Power is off),
// SLEEP turns it off. Each fires once: once per kickoff, once per final.
inline WakeStep wake_step(const WakePrefs &p, WakeState &s, const WakeInputs &in) {
  if (!in.clock_valid || !in.has_team) {
    s.was_live = false;
    s.ended_at = 0;
    return WakeStep::NONE;
  }
  if (!in.power_on || in.away)
    wake_unlit(s);
  if (in.owner_live) {
    s.lit = false;
    s.was_live = true;
    s.ended_at = 0;
    s.held = false;
    // A panel After the game put to sleep comes back for a game that went
    // live with no start time to wake for (a TBD start, a restart mid-game).
    if (p.on && s.asleep) {
      s.asleep = false;
      return WakeStep::WAKE;
    }
    return WakeStep::NONE;
  }
  if (s.was_live) {
    s.was_live = false;
    s.ended_at = in.now;
    s.linger_s = in.linger_s;
  }
  const bool near = wake_window(in.kick, in.now, p.lead);
  if (p.on && near && s.woke_for != in.kick) {
    s.woke_for = in.kick;
    s.asleep = false;
    if (!in.power_on)
      s.lit = true;
    if (s.lit)
      s.linger_s = in.kick_linger_s;  // that game's league, kept for a called-off game's wait
    return WakeStep::WAKE;
  }
  // Lit for a game that was called off: no final comes, so the wait starts
  // when no start is near. Only Turn off waits; with the other choices the
  // panel stays on, and is no longer lit, so Turn off picked days later
  // doesn't turn it off over this game.
  if (s.lit) {
    if (p.after != (uint8_t) After::OFF) {
      if (!near && !in.others)
        s.lit = false;
    } else if (near || in.others) {
      s.ended_at = 0;
    } else if (s.ended_at == 0) {
      s.ended_at = in.now;
    }
  }
  if (s.ended_at != 0 && in.now - s.ended_at >= (int64_t) s.linger_s) {
    s.ended_at = 0;
    s.lit = false;
    // The next game is already near: that is game time, not between games.
    if (!near && p.after == (uint8_t) After::OFF && !s.asleep) {
      s.asleep = true;
      return WakeStep::SLEEP;
    }
  }
  return WakeStep::NONE;
}

// Between games: no game of the owner's live, no final still up, and the
// next start not near.
inline bool wake_between(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return in.clock_valid && in.has_team && !in.owner_live && !s.was_live && s.ended_at == 0 &&
         !wake_window(in.kick, in.now, p.lead);
}

// The clock, Smart board or an effect between games, unless a remote press
// or a pick ended it.
inline bool wake_page_between(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return !s.held && wake_between(p, s, in);
}

// After the game is Clock and it is between games.
inline bool wake_clock(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return p.after == (uint8_t) After::CLOCK && wake_page_between(p, s, in);
}

// After the game is Smart board and it is between games.
inline bool wake_smart(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return p.after == (uint8_t) After::SMART && wake_page_between(p, s, in);
}

// After the game is Effects and it is between games.
inline bool wake_effects(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return p.after == (uint8_t) After::EFFECTS && wake_page_between(p, s, in);
}

// After the game is Flights and it is between games.
inline bool wake_flights(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return p.after == (uint8_t) After::FLIGHTS && wake_page_between(p, s, in);
}

// After the game is Weather and it is between games.
inline bool wake_weather(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return p.after == (uint8_t) After::WEATHER && wake_page_between(p, s, in);
}

// For the state document's wake_now and the log: "asleep" (After the game
// turned the panel off), "clock" (the clock between games), "smartboard"
// (the Smart board between games), "effects" (an effect between games),
// "flights" (the Flights page between games), "weather" (the Weather page
// between games), else "".
inline const char *wake_word(bool asleep, bool clock, bool smart = false, bool effects = false,
                             bool flights = false, bool weather = false) {
  return asleep    ? "asleep"
         : clock   ? "clock"
         : smart   ? "smartboard"
         : effects ? "effects"
         : flights ? "flights"
         : weather ? "weather"
                   : "";
}

// Effects between games: whether the effect should be up now. Each of these
// takes the screen from it, and the effect comes back when it ends: the
// panel off, the night schedule's screen-off, Wi-Fi lost or wanting a
// sign-in, the board's trouble line (no internet, ESPN not answering), the
// heat or power mark, a banner, and a turn of the message card or of the
// countdown screen (the owner's own countdown, the weather).
struct FxBetween {
  bool between{false};      // wake_effects, and not a Live games board on another game
  bool board_ready{false};  // the first scoreboard since the start is up
  bool power_on{false};
  bool screen_on{false};  // not the night schedule's screen-off
  bool wifi{false};
  bool trouble{false};    // a Wi-Fi sign-in, no internet, ESPN misses
  bool mark{false};       // the heat or power mark
  bool banner{false};
  bool card_turn{false};  // the message card or the countdown screen has the board
};

inline bool fx_between_want(const FxBetween &f) {
  return f.between && f.board_ready && f.power_on && f.screen_on && f.wifi && !f.trouble && !f.mark && !f.banner &&
         !f.card_turn;
}

}  // namespace espn
