// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Game-day wake and After the game. Wake turns a panel that is off back on a
// set time before a game of the owner's team or one of their favorites
// starts, and for a race, golf round or bout they follow (SportsOn), with a
// team picked or not. After the game says what the panel does once that
// game's final has been up for the league's linger: stay on the scoreboard
// (as before), turn off, or show the clock until the next game is near. The night schedule
// (night.h) still has the last word on brightness, so a panel woken inside
// its hours stays dim until the game, race, round or bout is on, or dark until
// the hours end. Off out of the box.
// Pure, with no ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>

#include "clock_look.h"
#include "league_switches.h"
#include "night.h"
#include "showing.h"

namespace espn {

constexpr int kWakeLeadDefault = 15;
constexpr int kWakeLeadMin = 5;
constexpr int kWakeLeadMax = 120;
// Turn off waits this long after a race, round or bout that held it off: the
// result stays up a moment, and a read that misses it, or a restart, doesn't
// turn the panel off in the middle of it.
constexpr uint32_t kSportDoneS = 5 * 60;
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
  // 1 = Games take over off: a game of the owner's no longer takes the panel
  // from a Flights or Weather page picked under Showing (take_over_due). An
  // "off" byte, so a spare byte from before it reads as on.
  uint8_t notake;
  // The Clock page's look as clk_look_saved has it (clock_look.h). A spare byte
  // from before it reads as 0, none picked.
  uint8_t clock_look;
  // 1 = Digital's Show date off: the time alone fills the screen
  // (clock_digital.h). An "off" byte, so a spare byte from before it reads as
  // on.
  uint8_t clock_nodate;
  // 1 = the Clock's Weather switch on: the temperature and the sky's icon
  // beside the date on every look (clock_ink.h). The last spare byte, so one
  // from before it reads as off.
  uint8_t clock_wx;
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
  p.notake = p.notake ? 1 : 0;
  if (p.clock_look >= kClkLooks && p.clock_look != kClkDigitalSaved)
    p.clock_look = 0;
  p.clock_nodate = p.clock_nodate ? 1 : 0;
  p.clock_wx = p.clock_wx ? 1 : 0;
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
  uint16_t linger_s{0};
  // The sports (SportsOn's bits) the panel woke for, or was on for, and that
  // aren't over: one turned off by hand in the middle of a race isn't turned
  // back on for the rest of it. With linger_s, the four bytes linger_s had.
  uint8_t sport_woke{0};
  uint8_t spare{0};
  bool was_live{false};
  bool asleep{false};  // After the game turned the panel off and nothing has turned it on since
  // A remote button that follows something (a team, a playlist, Live games)
  // or asks for the Scoreboard ended this stretch between games: the clock
  // or Smart board stays down until a game of the owner's is live again,
  // so it comes back after that game's final.
  bool held{false};
  // The wake turned the panel on, for a game or a sport, and since then no
  // game of the owner's was live, nobody turned it off, went away (WakeInputs::away) or picked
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

// For the night schedule. Away, the game on the board counts until its final
// is read, so picking a page during a night game doesn't bring the night
// setting back early. A scan is too old to go by: no new one comes, so a game
// it had on would keep the panel bright all night.
inline bool owner_live_night(const OwnerGames &o) {
  return o.others ? o.board || (!o.away && (o.scan_board || o.scan_other)) : o.followed || (o.away && o.board);
}

// For Wake and After the game. Picking a page isn't the game ending, so away
// the game counts until its final is read (owner_live_night). In Live games
// another game of the owner's counts until the Scoreboard is back, since
// nothing reads its final.
inline bool owner_live_wake(const OwnerGames &o) {
  return owner_live_night(o) || (o.away && o.others && o.scan_other);
}

// The races, golf rounds and bouts the Scoreboard puts up by itself, a bit
// each (live_sports.h), as sport_up.cpp fills them in twice a second.
constexpr uint8_t kSportBits = LEAGUE_INDYCAR() ? 5 : 4;
struct SportsOn {
  bool look{false};  // sports are looked for now: never on a picked page, nor dark with Wake off or for the night
  uint8_t on{0};     // on now, so After the game waits for it
  uint8_t due{0};    // with a driver, golfer or fighter the owner follows, on or about to start: wakes the panel
  uint8_t mine{0};   // on, with one of them, by a recent read: a dimmed night goes to the normal brightness for it
  uint8_t old{0};    // on, but the last read is too old to hold an automatic update or the page for it
  uint8_t read{0};   // read lately enough to know that it is not on
  uint64_t event[kSportBits]{};  // for each bit of due, ESPN's id of that session or bout; 1 for golf
};

// The session or bout each sport was last due for, 0 for none since the
// restart. Kept beside WakeState, whose size in RTC memory is fixed.
struct SportEvents {
  uint64_t id[kSportBits]{};
};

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
  bool keep{false};    // people keep score of a game of their own on the lit panel
  bool message{false};  // a message card on Whenever no game is on has something to show (message.h, msg_covers)
  SportsOn sport;      // the races, golf rounds and bouts
};

// What the component knows at a tick, for the rules below: it fills these in
// (gameday.cpp follow_facts_, wake_facts_) and nothing else, so a host test
// can walk a day by setting them.
struct WakeFacts {
  bool clock_valid{false};
  int64_t now{0};
  int minute{0};          // the local minute of the day, for the night schedule
  bool has_team{false};   // a team or favorite is picked, and not the demo
  bool power_on{true};
  bool standby{false};    // the panel is dark, and its reads are seldom
  Showing showing{Showing::BOARD};
  bool weather{false};    // the picked page is Weather, which reads the owner's games
  bool favorites{false};  // Favorite teams
  bool live{false};       // Live games
  bool live_fallback{false};  // Live games with nothing on, showing favorite #1
  SportsOn sport;         // the races, golf rounds and bouts (gameday.h SportPick::on)
  uint32_t read_age_ms{0};    // since the game on the board was read
  bool board_in{false};   // the game on the board was in progress at that read
  bool board_owner{false};  // and one side of it is the owner's
  bool fav_in{false};     // Favorite teams: a favorite's game (not a held-off button-only team) is in progress
  bool awaits_read{false};  // Live games between a switch and the new game's first read
  bool scan_board{false};   // the last Live games scan had the owner's game on the board on
  bool scan_other{false};   // and another game of the owner's
  int64_t kick{0};          // the soonest start of a game of the owner's still ahead
  bool keep{false};         // Keep score is up on a lit panel (keep_score.h)
  bool off_board{false};    // the owner's list plays and never gets to the Scoreboard (rot_off_board)
};

// The picked Weather page reads the owner's games for its bottom row.
inline bool facts_watch(const WakeFacts &f) { return f.showing == Showing::PICKED && f.weather; }

// A game the panel follows is in progress: the one on the board, which
// covers the live modes and their fallback, or any favorite's in Favorite
// teams.
inline bool followed_live(const WakeFacts &f) {
  // A picked page reads nothing (showing.h), so a game it left live would
  // stay live forever: night mode lighting the panel all night for it, and
  // the automatic update waiting for its end. The picked Weather page is the
  // exception.
  const bool watch = facts_watch(f);
  if (f.showing == Showing::PICKED && !watch)
    return false;
  // Dark, a game read more than 5 minutes ago is no longer known to be on:
  // the owner turned the panel off during it, and the standby reads skip it.
  // The same on the Weather page, whose reads are as seldom.
  if ((f.standby || watch) && f.read_age_ms > 5u * 60u * 1000u)
    return false;
  return f.board_in || f.awaits_read || f.fav_in;
}

// What the automatic update waits for: a game the panel follows, a game
// somebody keeps score of on it, or a race, golf round or bout on a lit
// Scoreboard, unless its reads stopped. Those three only ever show there, so none counts while the
// owner's list has no turn for it.
inline bool update_waits(const WakeFacts &f) {
  return f.keep || ((f.sport.on & ~f.sport.old) != 0 && !f.standby && !f.off_board) || followed_live(f);
}

// Whether a game of a favorite is in progress, for owner_live_night and
// owner_live_wake. Favorites only follows those, and Live games' fallback
// shows favorite #1, so a game on the board there is theirs. Live games
// follows anyone's: theirs if one side is the owner's, on the board or in
// the last scan.
inline OwnerGames owner_games(const WakeFacts &f) {
  OwnerGames o;
  o.away = f.showing == Showing::PICKED && !facts_watch(f);
  o.others = f.live && !f.live_fallback;
  o.followed = followed_live(f);
  o.board = f.board_in || f.fav_in;
  if (!o.others)
    return o;
  o.board = o.board && f.board_owner;
  o.scan_board = f.scan_board;
  o.scan_other = f.scan_other;
  return o;
}

// The wake's inputs, but for the lingers, which come from the component's
// league table. linger_s is the league of the owner's last live game, which
// the component notes while owner_live is true.
inline WakeInputs wake_inputs(const WakeFacts &f) {
  WakeInputs in;
  in.clock_valid = f.clock_valid;
  in.has_team = f.has_team;
  if (!in.clock_valid)
    return in;
  in.now = f.now;
  in.kick = f.kick;
  const OwnerGames games = owner_games(f);
  in.owner_live = owner_live_wake(games);
  in.power_on = f.power_on;
  in.away = picked_away(f.showing, f.favorites || f.live);
  in.others = games.others;
  in.keep = f.keep;
  in.sport = f.sport;
  return in;
}

// The night schedule's state now. A game of the owner's, or a race, round or
// bout of theirs, is only asked about inside the hours, where it matters.
// With a page picked no sport is looked for, so none counts, nor while the
// owner's list never gets to the Scoreboard. With the Scoreboard in the list it
// counts all along: the brightness doesn't change with each turn. A game people
// keep score of on the panel holds the night off until they are done, a
// screen-off night too: they are using the panel.
inline Night night_now(const NightPrefs &n, const WakeFacts &f, bool skipped) {
  const bool owner_live = n.on && f.clock_valid && night_window(n.start, n.end, f.minute) &&
                          ((f.sport.mine != 0 && !f.off_board) || owner_live_night(owner_games(f)));
  const Night night = night_state(n, f.clock_valid, f.minute, owner_live, skipped);
  return f.keep && night_holding(night) ? Night::GAME : night;
}

// Whether a panel somebody had off goes back off when the game kept on it ends
// (keep_score_screen.cpp). A live game of the owner's keeps it on, but not into
// a screen-off night: that goes dark over a live game too, and would take a lit
// panel's light for its own to turn on in the morning. skipped: the owner
// skipped the rest of the night, not the kept game's own lighting.
inline bool keep_back_off(const NightPrefs &n, const WakeInputs &in, int minute, bool skipped) {
  return !in.owner_live || night_state(n, in.clock_valid, minute, true, skipped) == Night::DARK;
}

enum class WakeStep : uint8_t { NONE, WAKE, SLEEP };

// The owner took the panel back from the wake (turned it off, picked a page,
// a team or a playlist): a game called off no longer turns it off.
inline void wake_unlit(WakeState &s) {
  if (!s.lit)
    return;
  s.lit = false;
  s.ended_at = 0;
}

// A game of the owner's is live: its final is what After the game waits for.
inline void wake_saw_live(WakeState &s) {
  s.lit = false;
  s.was_live = true;
  s.ended_at = 0;
  s.held = false;
}

// Before wake_step: a session or bout that is due as the one before it ends
// leaves no tick with the sport's bit off, so a new id lets it wake the panel.
inline void wake_next_event(WakeState &s, SportEvents &seen, const SportsOn &on) {
  for (uint8_t i = 0; i < kSportBits; i++) {
    const uint8_t bit = (uint8_t) (1u << i);
    if ((on.due & bit) == 0)
      continue;
    if (seen.id[i] != 0 && seen.id[i] != on.event[i])
      s.sport_woke &= (uint8_t) ~bit;
    seen.id[i] = on.event[i];
  }
}

// Somebody turned the panel off. What is due now doesn't turn it back on,
// also when the wake hasn't had a tick since it became due.
inline void wake_sport_off(const WakePrefs &p, WakeState &s, SportEvents &seen, const SportsOn &on) {
  if (!p.on)
    return;
  wake_next_event(s, seen, on);
  s.sport_woke |= on.due;
}

// One tick. WAKE turns Power on (the panel only does it when Power is off),
// SLEEP turns it off. Each fires once: once per kickoff, race, round or bout,
// once per final. A sport wakes a panel with no team picked too; After the
// game then only turns off again what the sport turned on.
inline WakeStep wake_step(const WakePrefs &p, WakeState &s, const WakeInputs &in) {
  if (!in.power_on || in.away)
    wake_unlit(s);
  if (!in.clock_valid || (!in.has_team && !in.sport.look)) {
    s.was_live = false;
    s.ended_at = 0;
    return WakeStep::NONE;
  }
  s.sport_woke &= (uint8_t) (in.sport.due | ~in.sport.read);
  // After the game waits until they are done keeping score, and knows then
  // that a game of the owner's was on meanwhile. A race, round or bout that
  // came due is looked at then too, in case the panel goes back off.
  if (in.keep) {
    if (in.owner_live)
      wake_saw_live(s);
    return WakeStep::NONE;
  }
  if (p.on && (in.sport.due & ~s.sport_woke) != 0) {
    // On a lit panel there is nothing to turn on, and the rest of the tick
    // still has the owner's games to look at.
    s.sport_woke |= in.sport.due;
    if (!in.power_on) {
      s.asleep = false;
      s.lit = true;
      s.ended_at = 0;
      s.linger_s = kSportDoneS;
      return WakeStep::WAKE;
    }
  }
  if (!in.has_team) {
    s.was_live = false;
    if (!s.lit)
      s.ended_at = 0;
  } else if (in.owner_live) {
    wake_saw_live(s);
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
  // Somebody else's live game keeps the panel on only while it can stand in
  // for one of the owner's teams.
  const bool others = in.others && in.has_team;
  const bool sport = (in.sport.on | in.sport.due) != 0;
  // Lit for a sport, or for a game that was called off: no final comes, so
  // the wait starts when no start is near. Only Turn off waits; with the other
  // choices the panel stays on, and is no longer lit, so Turn off picked days
  // later doesn't turn it off over this game.
  if (s.lit) {
    if (p.after != (uint8_t) After::OFF) {
      if (!near && !others && !sport)
        s.lit = false;
    } else if (near || others) {
      s.ended_at = 0;
    } else if (s.ended_at == 0) {
      s.ended_at = in.now;
    }
  }
  // Turn off waits for a race, round or bout that is on or about to start,
  // and kSportDoneS after it, by moving the final it counts from.
  if (sport && s.ended_at != 0 && p.after == (uint8_t) After::OFF) {
    const int64_t from = in.now + (int64_t) kSportDoneS - (int64_t) s.linger_s;
    if (s.ended_at < from)
      s.ended_at = from;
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

// What a step does to the panel's light, on or off now. A light the night
// schedule switched off (NightLight) counts as on for the wake: the schedule
// lights it at the end of the night. Off for another reason inside a screen-off
// night (night_dark), a wake hands it to the schedule, still dark. SLEEP takes
// it from the schedule, so the morning leaves it off.
enum class WakeLight : uint8_t { NONE, ON, OFF };
inline WakeLight wake_light(WakeStep step, WakeState &s, NightLight &n, bool light_on, bool night_dark) {
  if (step == WakeStep::WAKE) {
    if (light_on || n.off)
      return WakeLight::NONE;
    n.off = night_dark;
    return night_dark ? WakeLight::NONE : WakeLight::ON;
  }
  if (step == WakeStep::SLEEP) {
    if (light_on)
      return WakeLight::OFF;
    if (!n.off)
      s.asleep = false;  // the owner turned it off already: nothing to undo later
    n.off = false;
  }
  return WakeLight::NONE;
}

// Between games: no game of the owner's live, no final still up, and the
// next start not near.
inline bool wake_between(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return in.clock_valid && in.has_team && !in.owner_live && !s.was_live && s.ended_at == 0 &&
         !wake_window(in.kick, in.now, p.lead);
}

// The clock, Smart board or an effect between games, unless a remote press
// or a pick ended it, or a race, round or bout is on: that page waits for it,
// and gives the Scoreboard back to one that starts later. wake_between leaves
// the sport out for Games take over, whose picked page comes back at the
// final as before.
inline bool wake_page_between(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return !s.held && in.sport.on == 0 && wake_between(p, s, in);
}

// Whether that page waits for a race, round or bout only. A remote press for
// the Scoreboard meanwhile ends it for this stretch, as one over the page does.
inline bool wake_page_waits(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return in.sport.on != 0 && !in.others && !s.held && p.after != (uint8_t) After::SCOREBOARD &&
         p.after != (uint8_t) After::OFF && wake_between(p, s, in);
}

// After the game has a page of its own to put over the Scoreboard now, or
// once a race, round or bout is over. While the owner's rotation plays none of
// its pages are up, so this says whether a pick has one to end.
inline bool wake_page_due(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return p.after != (uint8_t) After::SCOREBOARD && p.after != (uint8_t) After::OFF &&
         (wake_page_between(p, s, in) || wake_page_waits(p, s, in));
}

// After the game is Clock and it is between games.
inline bool wake_clock(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return p.after == (uint8_t) After::CLOCK && wake_page_between(p, s, in);
}

// After the game is Smart board and it is between games, with no message card that
// holds the board: it wins over the page.
inline bool wake_smart(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return p.after == (uint8_t) After::SMART && !in.message && wake_page_between(p, s, in);
}

// After the game is Effects and it is between games.
inline bool wake_effects(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return p.after == (uint8_t) After::EFFECTS && wake_page_between(p, s, in);
}

// After the game is Flights and it is between games, with no message card that
// holds the board: it wins over the page.
inline bool wake_flights(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return p.after == (uint8_t) After::FLIGHTS && !in.message && wake_page_between(p, s, in);
}

// After the game is Weather and it is between games, with no message card that
// holds the board: it wins over the page.
inline bool wake_weather(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return p.after == (uint8_t) After::WEATHER && !in.message && wake_page_between(p, s, in);
}

// Games take over: a game of the owner's own teams (the panel's team, or a
// favorite) takes the panel from a Flights or Weather page somebody picked
// under Showing, from when its start is near (the wake's lead) until its
// final has lingered, and that page comes back after. Only the owner's
// games: another team's live game never takes it. Only as game time starts:
// a page picked once a game is near or on stays up for that game. take_from
// is the page taken from, kept by the component: 0 none, 1 Flights, 2
// Weather; was_game is game_time at the last step (false at start, so a
// restart in a game the page was taken for takes it again).
enum class TakeStep : uint8_t { NONE, TAKE, GIVE_BACK, DROP };
struct TakeInputs {
  bool on{true};          // Games take over (WakePrefs::notake == 0)
  bool game_time{false};  // a game of the owner's is near, on, or its final still up
  uint8_t picked{0};      // the page up, picked under Showing: 1 Flights, 2 Weather, else 0
  bool on_board{false};   // the Scoreboard is up
  bool still_picked{false};  // the page taken from is still the owner's pick
};
// TAKE: put the Scoreboard up; GIVE_BACK: put back the page `back` names;
// DROP: somebody picked a page meanwhile, which stays.
inline TakeStep take_over_step(uint8_t &take_from, bool &was_game, const TakeInputs &in, uint8_t &back) {
  back = 0;
  const bool rose = in.game_time && !was_game;
  was_game = in.game_time;
  if (take_from == 0) {
    if (!in.on || !rose || in.picked == 0)
      return TakeStep::NONE;
    take_from = in.picked;
    return TakeStep::TAKE;
  }
  if (!in.on_board || !in.still_picked) {
    take_from = 0;
    return TakeStep::DROP;
  }
  if (in.game_time && in.on)
    return TakeStep::NONE;
  back = take_from;
  take_from = 0;
  return TakeStep::GIVE_BACK;
}

// Game time for Games take over: the clock and a team, and not between games.
inline bool take_game_time(const WakePrefs &p, const WakeState &s, const WakeInputs &in) {
  return in.clock_valid && in.has_team && !wake_between(p, s, in);
}

// A rare plane takes over (flights.h FlRareMode::TAKE): one near home goes
// over whatever page is up for kRareUpMs, and that page is there again after,
// since nothing under it changed. Each plane once in kRareAgainMs, so one that
// circles or flies home the same day doesn't come back, and a daily flight
// does. At most kRarePerHour in any hour: near an airport with jumbo jets
// there can be several more.
constexpr uint32_t kRareUpMs = 20 * 1000;
constexpr uint8_t kRarePerHour = 3;
constexpr uint64_t kRareHourMs = 3600ull * 1000;
constexpr uint64_t kRareAgainMs = 12 * kRareHourMs;
// So the last 12 hours have at most this many take-overs.
constexpr uint8_t kRareTookKept = 12 * kRarePerHour;
// And of the planes the Flights page showed, this many are remembered. Past
// it the oldest is forgotten.
constexpr uint8_t kRareShownKept = 48;

// The last N planes and when each had its turn. Times are 64-bit
// milliseconds since the start, 0 for none. Not kept through a restart.
template<uint8_t N> struct RarePlanes {
  struct Seen {
    char hex[8]{};
    uint64_t at{0};
  };
  Seen seen[N];
  uint8_t next{0};
  bool has(const char *hex, uint64_t now) const {
    for (const auto &s : this->seen)
      if (s.at != 0 && now - s.at < kRareAgainMs && strcmp(s.hex, hex) == 0)
        return true;
    return false;
  }
  void add(const char *hex, uint64_t now) {
    Seen &s = this->seen[this->next];
    this->next = (uint8_t) ((this->next + 1) % N);
    strncpy(s.hex, hex, sizeof(s.hex) - 1);
    s.at = now;
  }
};

// Two lists, so a day of rare planes on the Flights page can't push out one
// that took the panel.
struct RareTake {
  RarePlanes<kRareTookKept> took;
  RarePlanes<kRareShownKept> shown;
  bool up{false};
  uint64_t up_at{0};
};

inline bool rare_seen(const RareTake &t, const char *hex, uint64_t now) {
  return t.took.has(hex, now) || t.shown.has(hex, now);
}

// The Flights page showed the plane with its banner: that was its turn.
inline void rare_saw(RareTake &t, const char *hex, uint64_t now) {
  if (!rare_seen(t, hex, now))
    t.shown.add(hex, now);
}

// The third take-over back is still inside the hour.
inline bool rare_hour_full(const RareTake &t, uint64_t now) {
  const uint64_t third = t.took.seen[(t.took.next + kRareTookKept - kRarePerHour) % kRareTookKept].at;
  return third != 0 && now - third < kRareHourMs;
}

// Why no rare plane takes over now, which the Flights settings say. DARK: the
// panel is off, or dark for the night. LIVE: Live games (or a sport playlist,
// which runs as it) with a favorite team. It reads whole leagues, not the
// owner's teams, so it can't tell when one of them plays. GAME: a game of
// the owner's is near, on, or its final still up. UNREAD: the panel can't say
// yet when their teams play.
enum class RareHold : uint8_t { NONE, DARK, LIVE, GAME, UNREAD };
struct RareHoldInputs {
  bool live{false};  // runs as Live games
  bool team{false};  // a favorite team is picked; a golfer, driver or fighter isn't one
  bool dark{false};
  bool game{false};
  bool known{false};
};
inline RareHold rare_hold(const RareHoldInputs &in) {
  if (in.dark)
    return RareHold::DARK;
  if (in.live && in.team)
    return RareHold::LIVE;
  if (in.game)
    return RareHold::GAME;
  return in.known ? RareHold::NONE : RareHold::UNREAD;
}
inline const char *rare_hold_word(RareHold h) {
  switch (h) {
    case RareHold::LIVE:
      return "live";
    case RareHold::DARK:
      return "dark";
    case RareHold::GAME:
      return "game";
    case RareHold::UNREAD:
      return "unread";
    default:
      return "none";
  }
}

struct RareTakeInputs {
  bool on{false};      // Rare planes is on Take the panel, and home is known
  RareHold hold{RareHold::UNREAD};
  bool message{false};  // the message card
  bool banner{false};   // words from the owner over the page, or the night's goodnight
  bool wifi{false};     // Wi-Fi lost, wanting a sign-in or being set up, or no internet
  bool busy{false};     // Flights itself, or another picture somebody asked for
  const char *plane{nullptr};  // a rare plane near home now that hasn't had its turn
};

inline bool rare_blocked(const RareTakeInputs &in) {
  return !in.on || in.hold != RareHold::NONE || in.message || in.banner || in.wifi || in.busy;
}

// TAKE: draw in.plane over the page; GIVE_BACK: take it down, after its time
// or as soon as something above needs the screen.
enum class RareStep : uint8_t { NONE, TAKE, GIVE_BACK };
inline RareStep rare_take_step(RareTake &t, const RareTakeInputs &in, uint64_t now) {
  if (t.up) {
    if (!rare_blocked(in) && now - t.up_at < kRareUpMs)
      return RareStep::NONE;
    t.up = false;
    return RareStep::GIVE_BACK;
  }
  if (rare_blocked(in) || in.plane == nullptr || rare_seen(t, in.plane, now) || rare_hour_full(t, now))
    return RareStep::NONE;
  t.took.add(in.plane, now);
  t.up = true;
  t.up_at = now;
  return RareStep::TAKE;
}

// What After the game's Smart board, Flights or Weather does to the page up
// when its time between games starts or ends (pages/smart_board.yaml,
// flights.yaml, weather.yaml). UP: its page goes up, only over the
// Scoreboard, so a page somebody picked stays. DOWN: back to the Scoreboard,
// only from its own page and only when nobody picked that page since.
enum class AfterMove : uint8_t { NONE, UP, DOWN };
inline AfterMove after_game_move(bool between, bool on_board, bool on_own, bool own_picked) {
  if (between)
    return on_board ? AfterMove::UP : AfterMove::NONE;
  return on_own && !own_picked ? AfterMove::DOWN : AfterMove::NONE;
}

// A wake tick's page moves run in this order. Games take over goes first,
// so at the final the Flights or Weather page it took comes back before
// After the game looks, and After the game then finds a page off the
// Scoreboard and leaves it (after_game_move). The other way round, After
// the game's page went over the Scoreboard first, that page change cleared
// the taken page's pick, and Games take over dropped it: the picked page
// never came back.
template <typename TakeOver, typename AfterGame> inline void wake_page_moves(TakeOver take_over, AfterGame after_game) {
  take_over();
  after_game();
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
// heat or power mark, a banner, and a turn of the message card, a picture or
// the countdown screen (the owner's own countdown, the weather).
struct FxBetween {
  bool between{false};      // wake_effects, and not a Live games board on another game
  bool board_ready{false};  // the first scoreboard since the start is up
  bool power_on{false};
  bool screen_on{false};  // not the night schedule's screen-off
  bool wifi{false};
  bool trouble{false};    // a Wi-Fi sign-in, no internet, ESPN misses
  bool mark{false};       // the heat or power mark
  bool banner{false};
  bool card_turn{false};  // the message card, a picture or the countdown screen has the board
};

inline bool fx_between_want(const FxBetween &f) {
  return f.between && f.board_ready && f.power_on && f.screen_on && f.wifi && !f.trouble && !f.mark && !f.banner &&
         !f.card_turn;
}

}  // namespace espn
