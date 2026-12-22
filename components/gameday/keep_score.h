// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Keep score: the panel as a plain scoreboard for people's own games
// (cornhole, ping-pong, a backyard football game). Two sides, their points,
// games won, and a clock. It is run from a phone (POST /gameday/keep, the
// device page's Keep score card) or a paired WiZmote, and reads nothing from
// ESPN. keep_score_draw.h draws it.
//
// The rules it knows, one row a game in kKeepGames:
//   to, by    a game goes to `to` points and is won by `by` (0 to: no end)
//   round     cornhole and horseshoes score a round at a time, and only the
//             difference counts: 5 points against 3 is 2 for the first side.
//             Points go into the round, and ending the round (Next round, the
//             remote's NIGHT) adds the difference. The most one side can
//             make in a round caps it. The last round ended can be taken
//             back, which puts its points in the corners again.
//   serve     ping-pong's serve changes every two points, and every point
//             once both sides are a point from the end
//   clock     minutes to count down from, 0 for none
//
// Everything is one small struct with no pointers, so it is saved to flash as
// it is and a power cut in the garage doesn't lose the game (keep_score_screen.cpp
// does that, and puts it on the panel). Pure, with no
// ESPHome includes, so the host tests compile it directly.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace espn {

constexpr size_t kKeepNameMax = 10;  // letters in a side's name
constexpr int kKeepScoreMax = 199;
constexpr int kKeepToMax = 99;
constexpr int kKeepMinutesMax = 99;
constexpr uint32_t kKeepClockMaxS = 99 * 60 + 59;
// Nobody has touched it for this long: the panel goes back to what it was
// showing. A finished game goes sooner.
constexpr uint32_t kKeepIdleMs = 3u * 3600u * 1000u;
constexpr uint32_t kKeepOverMs = 10u * 60u * 1000u;
// After a win, a press this soon is the winning press pressed twice, not
// somebody asking for the next game.
constexpr uint32_t kKeepNewGuardMs = 3000;
// How long "End the game?" waits for the second OFF.
constexpr uint32_t kKeepAskMs = 5000;

struct KeepRules {
  const char *key;    // ?game=
  const char *name;   // the device page's, and the remote's card's
  const char *small;  // the card's on a 64 wide screen, 12 letters at most
  uint8_t to, by;
  uint8_t round;  // the most one side makes in a round, 0 for a game scored point by point
  bool serve;
  uint8_t minutes;
};
// The order is the device page's. A game saved in flash is kept by its place
// here, so a new one goes at the end.
// clang-format off
constexpr KeepRules kKeepGames[] = {
    {"score",      "Just keep score",  "Keep score", 0,  1, 0,  false, 0},
    {"cornhole",   "Cornhole",         "Cornhole",   21, 1, 12, false, 0},
    {"pingpong",   "Ping-pong",        "Ping-pong",  11, 2, 0,  true,  0},
    {"pickleball", "Pickleball",       "Pickleball", 11, 2, 0,  false, 0},
    {"horseshoes", "Horseshoes",       "Horseshoes", 21, 1, 6,  false, 0},
    {"volleyball", "Volleyball",       "Volleyball", 25, 2, 0,  false, 0},
    {"hoops",      "Basketball to 21", "Hoops to 21", 21, 1, 0, false, 0},
    {"timed",      "Timed game",       "Timed game", 0,  1, 0,  false, 10},
};
// clang-format on
constexpr uint8_t kKeepGameCount = sizeof(kKeepGames) / sizeof(kKeepGames[0]);

inline int keep_game_index(const char *key) {
  for (uint8_t i = 0; key != nullptr && i < kKeepGameCount; i++)
    if (strcmp(key, kKeepGames[i].key) == 0)
      return i;
  return -1;
}

enum class KeepClock : uint8_t { NONE = 0, UP, DOWN };

// Saved in flash (KeepState below): keep its size, use the spare bytes.
struct KeepGame {
  uint8_t on{0};    // the scoreboard is up
  uint8_t game{0};  // kKeepGames
  uint8_t to{0}, by{1};
  uint8_t score[2]{};
  uint8_t round[2]{};  // this round's points, not in the score yet
  uint8_t wins[2]{};   // games won since start
  uint8_t over{0};     // the game is won, waiting for the next one
  uint8_t winner{0};   // which side, while over
  uint8_t serve{0};    // the side that served first in this game
  uint8_t clock{0};    // KeepClock
  uint8_t minutes{0};  // DOWN: what it starts from
  uint8_t round_n{0};  // the round being played, from 1
  uint16_t clock_s{0};  // seconds on the clock when it last stopped
  char name[2][kKeepNameMax + 1]{};
  uint32_t rgb[2]{};
  uint8_t last[2]{};  // the points of the round that ended last
  uint8_t undo{0};    // and that round can still be taken back
  uint8_t spare[5]{};

  const KeepRules &rules() const { return kKeepGames[game < kKeepGameCount ? game : 0]; }
  bool rounds() const { return rules().round != 0; }
};
static_assert(sizeof(KeepGame) == 56,
              "KeepGame is saved in flash: a new size needs a new preference key or a migration, not a new number");

// What saving doesn't need: the clock's running start and the prompts.
struct KeepRun {
  bool running{false};
  uint32_t since_ms{0};    // running: when it started
  uint16_t part_ms{0};     // stopped: how far into the next second it was
  uint32_t touched_ms{0};  // the last press, from either
  uint32_t over_ms{0};     // when the game was won
  uint32_t ask_ms{0};      // "End the game?" went up, 0 when it isn't
  uint32_t help_ms{0};     // the remote's buttons card went up, 0 when it isn't
  uint32_t moved_ms{0};    // a score moved, for its flash of color
  uint8_t moved{0};        // and whose
};

constexpr uint32_t kKeepRgb[2] = {0xE8303A, 0x2F7BFF};  // red and blue, until somebody picks

inline void keep_defaults(KeepGame &g) {
  g = KeepGame{};
  g.by = 1;
  g.round_n = 1;
  snprintf(g.name[0], sizeof(g.name[0]), "HOME");
  snprintf(g.name[1], sizeof(g.name[1]), "AWAY");
  g.rgb[0] = kKeepRgb[0];
  g.rgb[1] = kKeepRgb[1];
}

// A game read from flash: true when every field makes sense.
inline bool keep_valid(const KeepGame &g) {
  return g.on <= 1 && g.game < kKeepGameCount && g.to <= kKeepToMax && (g.by == 1 || g.by == 2) &&
         g.score[0] <= kKeepScoreMax && g.score[1] <= kKeepScoreMax && g.over <= 1 && g.winner <= 1 && g.undo <= 1 && g.serve <= 1 &&
         g.clock <= (uint8_t) KeepClock::DOWN && g.minutes <= kKeepMinutesMax && g.clock_s <= kKeepClockMaxS &&
         g.name[0][kKeepNameMax] == '\0' && g.name[1][kKeepNameMax] == '\0';
}

// A side's name as the panel's fonts can draw it: printable ASCII in capitals,
// spaces trimmed, at most kKeepNameMax letters. Anything else in it is left
// out; a name with nothing left keeps the one it had.
inline void keep_name(char *out, const char *in) {
  char clean[kKeepNameMax + 1];
  size_t n = 0;
  for (; in != nullptr && *in != '\0' && n < kKeepNameMax; in++) {
    char c = *in;
    if (c < 0x20 || c > 0x7E || (c == ' ' && n == 0))
      continue;
    clean[n++] = c >= 'a' && c <= 'z' ? (char) (c - 'a' + 'A') : c;
  }
  while (n > 0 && clean[n - 1] == ' ')
    n--;
  if (n == 0)
    return;
  clean[n] = '\0';
  memcpy(out, clean, n + 1);
}

// "E8303A" or "#E8303A"; false for anything else.
inline bool keep_rgb(const char *in, uint32_t &out) {
  if (in != nullptr && *in == '#')
    in++;
  if (in == nullptr || strlen(in) != 6)
    return false;
  char *end = nullptr;
  const unsigned long v = strtoul(in, &end, 16);
  // strtoul takes a sign and spaces, which a color has none of
  if (*end != '\0' || strspn(in, "0123456789abcdefABCDEF") != 6)
    return false;
  out = (uint32_t) v;
  return true;
}

// ---- The clock ----

inline uint32_t keep_clock_s(const KeepGame &g, const KeepRun &r, uint32_t now) {
  const uint32_t ran = r.running ? (now - r.since_ms) / 1000 : 0;
  if (g.clock == (uint8_t) KeepClock::DOWN)
    return ran >= g.clock_s ? 0 : g.clock_s - ran;
  const uint32_t s = g.clock_s + ran;
  return s > kKeepClockMaxS ? kKeepClockMaxS : s;
}

inline void keep_clock_stop(KeepGame &g, KeepRun &r, uint32_t now) {
  if (!r.running)
    return;
  g.clock_s = (uint16_t) keep_clock_s(g, r, now);
  r.part_ms = (uint16_t) ((now - r.since_ms) % 1000);
  r.running = false;
}

// The clock ran out in this game. Read from what is saved, so a tie still goes
// to the next point after a power cut.
inline bool keep_buzzer(const KeepGame &g, const KeepRun &r) {
  return g.clock == (uint8_t) KeepClock::DOWN && g.clock_s == 0 && !r.running;
}

inline void keep_clock_reset(KeepGame &g, KeepRun &r) {
  r.running = false;
  r.part_ms = 0;
  g.clock_s = g.clock == (uint8_t) KeepClock::DOWN ? (uint16_t) (g.minutes * 60) : 0;
}

// Starts or stops it. A game with no clock gets one that counts up. One that
// ran out has nothing left to start.
inline void keep_clock_toggle(KeepGame &g, KeepRun &r, uint32_t now) {
  if (g.over)
    return;
  if (r.running) {
    keep_clock_stop(g, r, now);
    return;
  }
  if (g.clock == (uint8_t) KeepClock::NONE) {
    g.clock = (uint8_t) KeepClock::UP;
    g.clock_s = 0;
  }
  if (g.clock == (uint8_t) KeepClock::DOWN && g.clock_s == 0)
    return;
  r.running = true;
  r.since_ms = now - r.part_ms;
}

// ---- The score ----

inline uint8_t keep_clamp(int v, int most) { return (uint8_t) (v < 0 ? 0 : v > most ? most : v); }

// Which side serves (rules().serve): it changes every two points, then every
// point once both sides are a point from the end.
inline uint8_t keep_server(const KeepGame &g) {
  const int total = g.score[0] + g.score[1];
  const int close = g.to > 0 ? 2 * (g.to - 1) : 1 << 20;
  const bool deuce = g.to > 0 && g.score[0] >= g.to - 1 && g.score[1] >= g.to - 1;
  const int turns = deuce ? close / 2 + (total - close) : total / 2;
  return (uint8_t) ((g.serve + turns) & 1);
}

inline void keep_win(KeepGame &g, KeepRun &r, uint8_t side, uint32_t now) {
  if (r.running)
    keep_clock_stop(g, r, now);
  g.over = 1;
  g.winner = side;
  if (g.wins[side] < 99)
    g.wins[side]++;
  r.over_ms = now;
}

// The game is won by the score as it stands: at `to` or past it and ahead by
// `by`, or ahead once the clock has run out.
inline void keep_check(KeepGame &g, KeepRun &r, uint32_t now) {
  if (g.over || g.score[0] == g.score[1])
    return;
  const uint8_t lead = g.score[0] > g.score[1] ? 0 : 1;
  const int ahead = g.score[lead] - g.score[1 - lead];
  if ((g.to > 0 && g.score[lead] >= g.to && ahead >= g.by) || keep_buzzer(g, r))
    keep_win(g, r, lead, now);
}

inline void keep_moved(KeepRun &r, uint8_t side, uint32_t now) {
  r.moved = side;
  r.moved_ms = now == 0 ? 1 : now;
}

inline void keep_unwin(KeepGame &g) {
  g.over = 0;
  if (g.wins[g.winner] > 0)
    g.wins[g.winner]--;
}

// The round that ended last is on again, with the points it had. False when
// there is none, or the next one has points in it already.
inline bool keep_round_back(KeepGame &g, KeepRun &r, uint32_t now) {
  if (!g.rounds() || !g.undo || g.round[0] != 0 || g.round[1] != 0)
    return false;
  if (g.over)
    keep_unwin(g);
  const int net = (int) g.last[0] - (int) g.last[1];
  const uint8_t side = net > 0 ? 0 : 1;
  g.score[side] = keep_clamp(g.score[side] - (net > 0 ? net : -net), kKeepScoreMax);
  g.round[0] = g.last[0];
  g.round[1] = g.last[1];
  if (g.round_n > 1)
    g.round_n--;
  g.undo = 0;
  keep_moved(r, side, now);
  return true;
}

// n points to a side, or taken back when n is negative. In a game played in
// rounds they go to the round, and a take back with nothing in the round
// comes off the score. Taking back the winning point puts the game back on,
// and in a game won by a round it is that round that comes back.
inline void keep_add(KeepGame &g, KeepRun &r, uint8_t side, int n, uint32_t now) {
  side &= 1;
  if (g.over) {
    if (n >= 0)
      return;  // the next game starts with keep_new, not a stray point
    if (keep_round_back(g, r, now))
      return;
    keep_unwin(g);
  }
  const uint8_t was_score = g.score[side], was_round = g.round[side];
  if (g.rounds() && (n > 0 || g.round[side] > 0))
    g.round[side] = keep_clamp(g.round[side] + n, g.rules().round);
  else
    g.score[side] = keep_clamp(g.score[side] + n, kKeepScoreMax);
  if (g.score[side] != was_score)
    g.undo = 0;  // the score isn't what that round left any more
  if (g.score[side] != was_score || g.round[side] != was_round)
    keep_moved(r, side, now);
  keep_check(g, r, now);
}

// The round is done: the side that made more takes the difference.
inline void keep_round(KeepGame &g, KeepRun &r, uint32_t now) {
  if (!g.rounds() || g.over)
    return;
  const int net = (int) g.round[0] - (int) g.round[1];
  const uint8_t side = net > 0 ? 0 : 1;
  const int score = g.score[side] + (net > 0 ? net : -net);
  // At the most a score or the round's number can be, there is no way back.
  g.undo = score <= kKeepScoreMax && g.round_n < 99 && (g.round[0] | g.round[1]) != 0;
  g.last[0] = g.round[0];
  g.last[1] = g.round[1];
  g.round[0] = g.round[1] = 0;
  if (g.round_n < 99)
    g.round_n++;
  if (net != 0) {
    g.score[side] = keep_clamp(score, kKeepScoreMax);
    keep_moved(r, side, now);
  }
  keep_check(g, r, now);
}

// The next game between the same two: no points, the clock back at its start,
// the other side serving first. Games won stay.
inline void keep_new(KeepGame &g, KeepRun &r) {
  g.score[0] = g.score[1] = g.round[0] = g.round[1] = 0;
  g.round_n = 1;
  g.over = 0;
  g.undo = 0;
  g.serve ^= 1;
  r.moved_ms = 0;
  keep_clock_reset(g, r);
}

// Nobody has scored, ended a round or run the clock since the game began.
inline bool keep_fresh(const KeepGame &g, const KeepRun &r) {
  return !g.over && !r.running && g.round_n == 1 && (g.score[0] | g.score[1] | g.round[0] | g.round[1]) == 0 &&
         g.clock_s == (g.clock == (uint8_t) KeepClock::DOWN ? g.minutes * 60 : 0);
}

// The two sides change ends, everything with them.
inline void keep_swap(KeepGame &g) {
  const KeepGame was = g;
  for (int i = 0; i < 2; i++) {
    g.score[i] = was.score[1 - i];
    g.round[i] = was.round[1 - i];
    g.last[i] = was.last[1 - i];
    g.wins[i] = was.wins[1 - i];
    g.rgb[i] = was.rgb[1 - i];
    memcpy(g.name[i], was.name[1 - i], sizeof(g.name[i]));
  }
  g.winner = (uint8_t) (1 - was.winner);
  g.serve = (uint8_t) (1 - was.serve);
}

// Puts it up with a game's own rules, and no points or games won. The names
// and colors stay as they were last time.
inline void keep_start(KeepGame &g, KeepRun &r, uint8_t game, uint32_t now) {
  g.on = 1;
  g.game = game < kKeepGameCount ? game : 0;
  const KeepRules &k = g.rules();
  g.to = k.to;
  g.by = k.by;
  g.minutes = k.minutes;
  g.clock = (uint8_t) (k.minutes > 0 ? KeepClock::DOWN : KeepClock::NONE);
  g.wins[0] = g.wins[1] = 0;
  g.serve = 1;  // keep_new turns it to the first side
  r = KeepRun{};
  r.touched_ms = now;
  keep_new(g, r);
}

// The remote's start: the game as it was last set up, to a new score.
inline void keep_start_again(KeepGame &g, KeepRun &r, uint32_t now) {
  const uint8_t to = g.to, by = g.by, minutes = g.minutes;
  keep_start(g, r, g.game, now);
  g.to = to;
  g.by = by;
  g.minutes = minutes;
  g.clock = (uint8_t) (minutes > 0 ? KeepClock::DOWN : KeepClock::NONE);
  keep_clock_reset(g, r);
}

// Each loop: the clock running out, the prompts timing out, and nobody there
// any more. True when the picture changes; g.on goes to 0 when it is over.
inline bool keep_tick(KeepGame &g, KeepRun &r, uint32_t now) {
  if (!g.on)
    return false;
  bool changed = false;
  if (r.running && g.clock == (uint8_t) KeepClock::DOWN && keep_clock_s(g, r, now) == 0) {
    keep_clock_stop(g, r, now);
    r.touched_ms = now;
    keep_check(g, r, now);  // a tie plays on: the next point wins
    changed = true;
  }
  if (r.ask_ms != 0 && now - r.ask_ms >= kKeepAskMs) {
    r.ask_ms = 0;
    changed = true;
  }
  // A running clock is somebody playing, but one left running isn't.
  if (now - r.touched_ms >= (g.over ? kKeepOverMs : kKeepIdleMs)) {
    if (r.running)
      keep_clock_stop(g, r, now);
    g.on = 0;
    changed = true;
  }
  return changed;
}

// ---- The remote ----

// The WiZmote's codes (pages/wizmote.yaml)
enum KeepButton : uint8_t { KEEP_ON = 1, KEEP_OFF = 2, KEEP_NIGHT = 3, KEEP_ONE = 16, KEEP_FOUR = 19 };

// A press while Keep score is up on a lit panel. 1 and 2, the top pair, add a
// point to the left and the right side, and 3 and 4 under them take one back.
// NIGHT ends the round in a game played in rounds, else starts or stops the
// clock. OFF asks before it ends the game, and a second one ends it. The
// remote sends one message a press, however long it is held, so nothing here
// is a hold. False for a button that does what it always does (ON, brighter,
// dimmer).
inline bool keep_press(KeepGame &g, KeepRun &r, uint8_t button, uint32_t now) {
  const bool number = button >= KEEP_ONE && button <= KEEP_FOUR;
  if (!g.on)
    return false;
  if (!(number || button == KEEP_OFF || button == KEEP_NIGHT)) {
    r.ask_ms = 0;  // keeps playing, as any other button does
    return false;
  }
  r.touched_ms = now;
  r.help_ms = 0;
  if (button == KEEP_OFF) {
    if (r.ask_ms != 0 && now - r.ask_ms < kKeepAskMs)
      g.on = 0;
    else
      r.ask_ms = now == 0 ? 1 : now;
    return true;
  }
  if (r.ask_ms != 0) {
    r.ask_ms = 0;  // any other button keeps playing, and does nothing else
    return true;
  }
  if (button == KEEP_NIGHT) {
    if (g.rounds())
      keep_round(g, r, now);
    else
      keep_clock_toggle(g, r, now);
    return true;
  }
  const uint8_t n = (uint8_t) (button - KEEP_ONE);
  if (n < 2 && g.over) {
    if (now - r.over_ms >= kKeepNewGuardMs)
      keep_new(g, r);
    return true;
  }
  // Before the first point 3 and 4 have nothing to take back: they pick who
  // serves first.
  if (n >= 2 && g.rules().serve && !g.over && g.score[0] == 0 && g.score[1] == 0) {
    g.serve = (uint8_t) (n - 2);
    return true;
  }
  keep_add(g, r, (uint8_t) (n & 1), n < 2 ? 1 : -1, now);
  return true;
}

// ---- /gameday/keep ----

// The request's arguments, null for one left out.
struct KeepArgs {
  const char *act{nullptr};  // do=
  const char *game{nullptr};
  const char *to{nullptr}, *by{nullptr}, *mins{nullptr};
  const char *side{nullptr}, *n{nullptr};
  const char *name[2]{}, *rgb[2]{};
  const char *at{nullptr}, *on{nullptr};
};

// A whole number from lo to hi; false for anything else.
inline bool keep_int(const char *v, int lo, int hi, int &out) {
  if (v == nullptr || *v == '\0')
    return false;
  char *end = nullptr;
  const long n = strtol(v, &end, 10);
  if (*end != '\0' || n < lo || n > hi)
    return false;
  out = (int) n;
  return true;
}

// Does what a POST asks. Null when it did, else why not, in words the owner
// can be shown; a refused request changes nothing.
//   do=start  game=, and optionally to=, by=, mins= (0 for no clock) in place
//             of that game's own
//   do=add    side=0 or 1, n=-9 to 9
//   do=round  at= is the round it ends: nothing when that one is over already
//   do=back   the round that ended last is on again
//   do=clock  on=1 or 0, or left out to turn it over
//   do=reset (the clock back to its start), new, swap, end
// at= and on= are for two phones tapping the same button at once: the second
// tap finds it done. For the same reason new does nothing to a game nobody has
// scored in yet.
//   do=serve  side= serves first
//   do=names  (or with any other) left=, right=, lc=, rc= (RRGGBB)
inline const char *keep_request(KeepGame &g, KeepRun &r, const KeepArgs &a, uint32_t now) {
  if (a.act == nullptr || *a.act == '\0')
    return "do is required";
  auto is = [&a](const char *w) { return strcmp(a.act, w) == 0; };
  uint32_t rgb[2]{};
  for (int i = 0; i < 2; i++)
    if (a.rgb[i] != nullptr && !keep_rgb(a.rgb[i], rgb[i]))
      return "A color is six hex digits, like E8303A.";
  if (is("start")) {
    const int game = a.game != nullptr ? keep_game_index(a.game) : g.game;
    if (game < 0)
      return "This panel doesn't know that game.";
    int to = kKeepGames[game].to, by = kKeepGames[game].by, mins = kKeepGames[game].minutes;
    if (a.to != nullptr && !keep_int(a.to, 0, kKeepToMax, to))
      return "A game goes to 1 to 99 points, or 0 for no end.";
    if (a.by != nullptr && !keep_int(a.by, 1, 2, by))
      return "Win by 1 or 2.";
    if (a.mins != nullptr && !keep_int(a.mins, 0, kKeepMinutesMax, mins))
      return "The clock counts down from 1 to 99 minutes, or 0 for no clock.";
    keep_start(g, r, (uint8_t) game, now);
    g.to = (uint8_t) to;
    g.by = (uint8_t) by;
    g.minutes = (uint8_t) mins;
    g.clock = (uint8_t) (mins > 0 ? KeepClock::DOWN : KeepClock::NONE);
    keep_clock_reset(g, r);
  } else if (!is("names")) {
    if (!g.on)
      return "Start a game first.";
    int side = 0, n = 0, at = g.round_n, on = !r.running;
    if ((is("add") || is("serve")) && !keep_int(a.side, 0, 1, side))
      return "side is 0 or 1.";
    if (a.at != nullptr && !keep_int(a.at, 1, 99, at))
      return "at is the round to end, 1 to 99.";
    if (a.on != nullptr && !keep_int(a.on, 0, 1, on))
      return "on is 1 or 0.";
    if (is("add")) {
      if (!keep_int(a.n, -9, 9, n) || n == 0)
        return "n is 1 to 9, or -1 to -9 to take points back.";
      if (g.over && n > 0)
        return "This game is over. Start the next one, or take the last point back.";
      keep_add(g, r, (uint8_t) side, n, now);
    } else if (is("serve")) {
      // The side serving now, whatever the score: turn the first serve to match.
      if (keep_server(g) != side)
        g.serve ^= 1;
    } else if (is("round")) {
      if (at == g.round_n)
        keep_round(g, r, now);
    } else if (is("back")) {
      if (!keep_round_back(g, r, now))
        return "There's no round to take back.";
    } else if (is("clock")) {
      if ((on != 0) != r.running)
        keep_clock_toggle(g, r, now);
    } else if (is("reset")) {
      keep_clock_reset(g, r);
    } else if (is("new")) {
      if (!keep_fresh(g, r))
        keep_new(g, r);
    } else if (is("swap")) {
      keep_swap(g);
    } else if (is("end")) {
      if (r.running)
        keep_clock_stop(g, r, now);
      g.on = 0;
    } else {
      return "unknown do";
    }
  }
  for (int i = 0; i < 2; i++) {
    if (a.name[i] != nullptr)
      keep_name(g.name[i], a.name[i]);
    if (a.rgb[i] != nullptr)
      g.rgb[i] = rgb[i];
  }
  r.touched_ms = now;
  r.ask_ms = 0;
  r.help_ms = 0;
  return nullptr;
}

// "keep" in /gameday/state: only whether it is up. The game is /gameday/keep's.
inline const char *keep_state_json(bool up) { return up ? "{\"on\":true}" : "{\"on\":false}"; }

// GET /gameday/keep, and every POST's answer. A name can hold a quote or a
// backslash, the only two of its letters JSON escapes. 435 bytes at most.
constexpr size_t kKeepJsonMax = 464;
inline size_t keep_json(char *out, size_t size, const KeepGame &g, const KeepRun &r, uint32_t now) {
  char name[2][2 * kKeepNameMax + 1];
  for (int i = 0; i < 2; i++) {
    size_t n = 0;
    for (const char *c = g.name[i]; *c != '\0'; c++) {
      if (*c == '"' || *c == '\\')
        name[i][n++] = '\\';
      name[i][n++] = *c;
    }
    name[i][n] = '\0';
  }
  const int serve = g.rules().serve && !g.over ? keep_server(g) : -1;
  const int n = snprintf(
      out, size,
      "{\"on\":%s,\"game\":\"%s\",\"to\":%u,\"by\":%u,\"mins\":%u,\"rounds\":%s,\"round\":%u,\"undo\":%s,\"over\":%s,"
      "\"winner\":%d,\"serve\":%d,\"clock\":%d,\"running\":%s,\"sides\":["
      "{\"name\":\"%s\",\"rgb\":\"%06X\",\"score\":%u,\"round\":%u,\"wins\":%u},"
      "{\"name\":\"%s\",\"rgb\":\"%06X\",\"score\":%u,\"round\":%u,\"wins\":%u}]}",
      g.on ? "true" : "false", g.rules().key, (unsigned) g.to, (unsigned) g.by, (unsigned) g.minutes,
      g.rounds() ? "true" : "false", (unsigned) g.round_n,
      g.undo && (g.round[0] | g.round[1]) == 0 ? "true" : "false", g.over ? "true" : "false", g.over ? (int) g.winner : -1,
      serve, g.clock == (uint8_t) KeepClock::NONE ? -1 : (int) keep_clock_s(g, r, now), r.running ? "true" : "false",
      name[0], (unsigned) (g.rgb[0] & 0xFFFFFF), (unsigned) g.score[0], (unsigned) g.round[0], (unsigned) g.wins[0],
      name[1], (unsigned) (g.rgb[1] & 0xFFFFFF), (unsigned) g.score[1], (unsigned) g.round[1], (unsigned) g.wins[1]);
  return n < 0 ? 0 : (size_t) n < size ? (size_t) n : size - 1;
}

}  // namespace espn
