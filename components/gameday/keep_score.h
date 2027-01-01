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
//   bags      cornhole and horseshoes score a round at a time, and only the
//             difference counts: 5 points against 3 is 2 for the first side.
//             Each side throws this many bags (or shoes): 3 points in the
//             hole (a ringer), 1 on the board (the closest shoe). Ending the
//             round (the page's Round done, the remote's NIGHT) adds the
//             difference. Every round is kept, so one can be put right later.
//   serve     ping-pong's serve changes every two points, and every point
//             once both sides are a point from the end
//   clock     minutes to count down from, 0 for none
//
// Anything a tap or a press did to the score can be undone, one at a time, the
// last kKeepUndoMax of them (KeepUndo).
//
// Everything is one small struct with no pointers, so it is saved to flash as
// it is and a power cut in the garage doesn't lose the game (keep_score_screen.cpp
// does that, and puts it on the panel). Pure, with no
// ESPHome includes, so the host tests compile it directly.
#pragma once

#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace espn {

constexpr size_t kKeepNameMax = 10;   // letters in a side's name
constexpr size_t kKeepTitleMax = 12;  // and in the name of a game of their own
constexpr int kKeepHole = 3;          // points for a bag in the hole; one on the board is 1
constexpr size_t kKeepHistMax = 48;   // rounds kept; the first ones go when a game runs past it
constexpr size_t kKeepUndoMax = 24;   // taps that can be undone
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
  uint8_t bags;  // each side throws in a round, 0 for a game scored point by point
  bool serve;
  uint8_t minutes;
};
// The order is the device page's. A game saved in flash is kept by its place
// here, so a new one goes at the end.
// clang-format off
constexpr KeepRules kKeepGames[] = {
    {"score",      "Just keep score",  "Keep score", 0,  1, 0, false, 0},
    {"cornhole",   "Cornhole",         "Cornhole",   21, 1, 4, false, 0},
    {"pingpong",   "Ping-pong",        "Ping-pong",  11, 2, 0, true,  0},
    {"pickleball", "Pickleball",       "Pickleball", 11, 2, 0, false, 0},
    {"horseshoes", "Horseshoes",       "Horseshoes", 21, 1, 2, false, 0},
    {"volleyball", "Volleyball",       "Volleyball", 25, 2, 0, false, 0},
    {"hoops",      "Basketball",       "Basketball", 21, 1, 0, false, 0},
    {"timed",      "Timed game",       "Timed game", 0,  1, 0, false, 10},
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

// A round as it is kept: each side's points, and how many of its bags went in
// the hole. The rest of the points are bags on the board.
struct KeepRound {
  uint8_t points[2]{};
  uint8_t hole[2]{};
};
inline uint16_t keep_pack(const KeepRound &x) {
  return (uint16_t) (x.points[0] | x.points[1] << 4 | x.hole[0] << 8 | x.hole[1] << 11);
}
inline KeepRound keep_unpack(uint16_t v) {
  return {{(uint8_t) (v & 15), (uint8_t) (v >> 4 & 15)}, {(uint8_t) (v >> 8 & 7), (uint8_t) (v >> 11 & 7)}};
}

// Saved in flash: keep its size, use the spare bytes.
struct KeepGame {
  uint8_t on{0};    // the scoreboard is up
  uint8_t game{0};  // kKeepGames
  uint8_t to{0}, by{1};
  uint8_t score[2]{};
  uint8_t round[2]{};  // this round's points, not in the score yet
  uint8_t hole[2]{};   // this round's bags in the hole, of those points
  uint8_t wins[2]{};   // games won since start
  uint8_t over{0};     // the game is won, waiting for the next one
  uint8_t winner{0};   // which side, while over
  uint8_t serve{0};    // the side that served first in this game
  uint8_t clock{0};    // KeepClock
  uint8_t minutes{0};  // DOWN: what it starts from
  uint8_t round_n{0};  // the round being played, from 1
  uint16_t clock_s{0};  // seconds on the clock when it last stopped
  uint32_t rgb[2]{};
  char name[2][kKeepNameMax + 1]{};  // as typed; the panel draws capitals
  char title[kKeepTitleMax + 1]{};   // a game of their own ("score"), empty for none
  uint8_t hist_n{0};                 // rounds in hist: the last ones ended, round_n - 1 the newest
  uint16_t hist[kKeepHistMax]{};     // keep_pack
  uint8_t spare[8]{};

  const KeepRules &rules() const { return kKeepGames[game < kKeepGameCount ? game : 0]; }
  // What they call it: only the game with no rules of its own has a name to give.
  const char *called() const { return this->game == 0 ? this->title : ""; }
  bool rounds() const { return rules().bags != 0; }
  // The most one side makes in a round: all of them in the hole.
  int round_most() const { return rules().bags * kKeepHole; }
};
static_assert(sizeof(KeepGame) == 168,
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
  snprintf(g.name[0], sizeof(g.name[0]), "Home");
  snprintf(g.name[1], sizeof(g.name[1]), "Away");
  g.rgb[0] = kKeepRgb[0];
  g.rgb[1] = kKeepRgb[1];
}

// A game read from flash: true when every field makes sense.
inline bool keep_valid(const KeepGame &g) {
  if (g.hist_n > kKeepHistMax)
    return false;
  for (uint8_t i = 0; i < 2; i++)
    if (g.round[i] > g.round_most() || g.hole[i] * kKeepHole > g.round[i])
      return false;
  return g.on <= 1 && g.game < kKeepGameCount && g.to <= kKeepToMax && (g.by == 1 || g.by == 2) &&
         g.score[0] <= kKeepScoreMax && g.score[1] <= kKeepScoreMax && g.over <= 1 && g.winner <= 1 && g.serve <= 1 &&
         g.clock <= (uint8_t) KeepClock::DOWN && g.minutes <= kKeepMinutesMax && g.clock_s <= kKeepClockMaxS &&
         g.name[0][kKeepNameMax] == '\0' && g.name[1][kKeepNameMax] == '\0' && g.title[kKeepTitleMax] == '\0';
}

// A name with the letters the panel's fonts have: printable ASCII, spaces
// trimmed, at most `most` letters. Anything else in it is left out.
inline size_t keep_clean(char *out, const char *in, size_t most) {
  size_t n = 0;
  for (; in != nullptr && *in != '\0' && n < most; in++)
    if (*in >= 0x20 && *in <= 0x7E && !(*in == ' ' && n == 0))
      out[n++] = *in;
  while (n > 0 && out[n - 1] == ' ')
    n--;
  out[n] = '\0';
  return n;
}

// A side's name; one with nothing left keeps the one it had.
inline void keep_name(char *out, const char *in) {
  char clean[kKeepNameMax + 1];
  const size_t n = keep_clean(clean, in, kKeepNameMax);
  if (n > 0)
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
// `by`, or ahead once the clock has run out. A round with points in it when it
// did is finished first: they were thrown in time.
inline void keep_check(KeepGame &g, KeepRun &r, uint32_t now) {
  if (g.over || g.score[0] == g.score[1])
    return;
  const uint8_t lead = g.score[0] > g.score[1] ? 0 : 1;
  const int ahead = g.score[lead] - g.score[1 - lead];
  if ((g.to > 0 && g.score[lead] >= g.to && ahead >= g.by) ||
      (g.round[0] == 0 && g.round[1] == 0 && keep_buzzer(g, r)))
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

// The round that ended last is on again, with what it had. False when there is
// none, or the next one has points in it already.
inline bool keep_round_back(KeepGame &g, KeepRun &r, uint32_t now) {
  if (!g.rounds() || g.hist_n == 0 || g.round[0] != 0 || g.round[1] != 0)
    return false;
  if (g.over)
    keep_unwin(g);
  const KeepRound last = keep_unpack(g.hist[--g.hist_n]);
  const int net = (int) last.points[0] - (int) last.points[1];
  const uint8_t side = net > 0 ? 0 : 1;
  g.score[side] = keep_clamp(g.score[side] - (net > 0 ? net : -net), kKeepScoreMax);
  for (int i = 0; i < 2; i++) {
    g.round[i] = last.points[i];
    g.hole[i] = last.hole[i];
  }
  if (g.round_n > 1)
    g.round_n--;
  keep_moved(r, side, now);
  return true;
}

// The bags in the hole that this round's points must have in them: with 4
// bags, 5 points can't all be on the board.
inline void keep_bags_fit(KeepGame &g, uint8_t side) {
  const int bags = g.rules().bags, p = g.round[side];
  const int most = p / kKeepHole, least = p > bags ? (p - bags + 1) / 2 : 0;
  if (g.hole[side] < least)
    g.hole[side] = (uint8_t) least;
  if (g.hole[side] > most)
    g.hole[side] = (uint8_t) most;
}

// The clock ended this game, not a score, so a shot that beat it still counts.
// A game in rounds has its bags opened again with Undo instead.
inline bool keep_late(const KeepGame &g, const KeepRun &r) { return g.over && !g.rounds() && keep_buzzer(g, r); }

// n points to a side, or taken back when n is negative. In a game played in
// rounds they go to the round, and a take back with nothing in the round
// opens the last one again. Taking back the winning point puts the game back on.
inline void keep_add(KeepGame &g, KeepRun &r, uint8_t side, int n, uint32_t now) {
  side &= 1;
  if (g.over && n >= 0 && !keep_late(g, r))
    return;  // the next game starts with keep_new, not a stray point
  if (g.rounds()) {
    if (n < 0 && g.round[side] == 0) {
      keep_round_back(g, r, now);
      return;
    }
    const uint8_t was = g.round[side];
    g.round[side] = keep_clamp(was + n, g.round_most());
    keep_bags_fit(g, side);
    if (g.round[side] != was)
      keep_moved(r, side, now);
    return;
  }
  if (g.over)
    keep_unwin(g);
  const uint8_t was = g.score[side];
  g.score[side] = keep_clamp(was + n, kKeepScoreMax);
  if (g.score[side] != was)
    keep_moved(r, side, now);
  keep_check(g, r, now);
}

inline int keep_board(const KeepGame &g, uint8_t side) { return g.round[side] - g.hole[side] * kKeepHole; }

// A bag in the hole or on the board, or taken off it (n -1). False when that
// side has thrown them all, or has none there.
inline bool keep_bag(KeepGame &g, KeepRun &r, uint8_t side, bool hole, int n, uint32_t now) {
  const int board = keep_board(g, side);
  if (n > 0 ? g.hole[side] + board >= g.rules().bags : (hole ? g.hole[side] : board) == 0)
    return false;
  if (hole)
    g.hole[side] = (uint8_t) (g.hole[side] + n);
  g.round[side] = (uint8_t) (g.round[side] + n * (hole ? kKeepHole : 1));
  keep_moved(r, side, now);
  return true;
}

// The difference of a round goes to the side that made more.
inline void keep_net(KeepGame &g, const KeepRound &x, int sign) {
  const int net = (int) x.points[0] - (int) x.points[1];
  const uint8_t side = net > 0 ? 0 : 1;
  const int score = g.score[side] + sign * (net > 0 ? net : -net);
  g.score[side] = keep_clamp(score, kKeepScoreMax);
  // Past the most a score can be, the rounds no longer add up to it.
  if (score > kKeepScoreMax)
    g.hist_n = 0;
}

// The round is done.
inline void keep_round(KeepGame &g, KeepRun &r, uint32_t now) {
  if (!g.rounds() || g.over)
    return;
  const KeepRound x{{g.round[0], g.round[1]}, {g.hole[0], g.hole[1]}};
  if (g.hist_n == kKeepHistMax)
    memmove(g.hist, g.hist + 1, sizeof(g.hist[0]) * --g.hist_n);
  g.hist[g.hist_n++] = keep_pack(x);
  g.round[0] = g.round[1] = g.hole[0] = g.hole[1] = 0;
  if (g.round_n < 99)
    g.round_n++;
  else
    g.hist_n = 0;  // their numbers would be wrong from here
  keep_net(g, x, 1);
  if (x.points[0] != x.points[1])
    keep_moved(r, x.points[0] > x.points[1] ? 0 : 1, now);
  keep_check(g, r, now);
}

// Round `at` was something else. False for one that isn't kept.
inline bool keep_fix(KeepGame &g, KeepRun &r, int at, const KeepRound &x, uint32_t now) {
  const int i = at - (g.round_n - g.hist_n);
  if (i < 0 || i >= g.hist_n)
    return false;
  if (g.over)
    keep_unwin(g);
  keep_net(g, keep_unpack(g.hist[i]), -1);
  g.hist[i] = keep_pack(x);
  keep_net(g, x, 1);
  keep_check(g, r, now);
  return true;
}

// The next game between the same two: no points, the clock back at its start,
// the other side serving first. Games won stay.
inline void keep_new(KeepGame &g, KeepRun &r) {
  g.score[0] = g.score[1] = g.round[0] = g.round[1] = g.hole[0] = g.hole[1] = 0;
  g.round_n = 1;
  g.hist_n = 0;
  g.over = 0;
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
    g.hole[i] = was.hole[1 - i];
    g.wins[i] = was.wins[1 - i];
    g.rgb[i] = was.rgb[1 - i];
    memcpy(g.name[i], was.name[1 - i], sizeof(g.name[i]));
  }
  for (uint8_t i = 0; i < g.hist_n; i++) {
    const KeepRound x = keep_unpack(was.hist[i]);
    g.hist[i] = keep_pack({{x.points[1], x.points[0]}, {x.hole[1], x.hole[0]}});
  }
  g.winner = (uint8_t) (1 - was.winner);
  g.serve = (uint8_t) (1 - was.serve);
}

// ---- Undo ----

// What a tap did, for the page to say what came back.
enum class KeepDid : uint8_t { NONE = 0, POINT, BAG, ROUND, FIX, NEW, SWAP };
constexpr const char *kKeepDid[] = {"", "point", "bag", "round", "fix", "new", "swap"};

// The game before each of the last taps, newest last. It lives in PSRAM and
// isn't saved: after a restart the last round (or the winning point) can
// still be taken back, and no more.
struct KeepUndo {
  KeepGame was[kKeepUndoMax];
  KeepDid did[kKeepUndoMax]{};
  uint8_t n{0};
};

inline void keep_undo_push(KeepUndo &u, const KeepGame &was, KeepDid did) {
  if (u.n == kKeepUndoMax) {
    memmove((void *) &u.was[0], &u.was[1], sizeof(u.was[0]) * (kKeepUndoMax - 1));
    memmove(&u.did[0], &u.did[1], sizeof(u.did[0]) * (kKeepUndoMax - 1));
    u.n--;
  }
  u.was[u.n] = was;
  u.did[u.n++] = did;
}

// What Undo would take back now.
inline KeepDid keep_undo_next(const KeepGame &g, const KeepUndo &u) {
  if (u.n > 0)
    return u.did[u.n - 1];
  if (g.rounds() && g.hist_n > 0 && (g.round[0] | g.round[1]) == 0)
    return KeepDid::ROUND;
  return g.over && !g.rounds() ? KeepDid::POINT : KeepDid::NONE;
}

// The last tap never happened. Names, colors and the clock stay as they are
// now; a game started over gets the time it had, stopped.
inline bool keep_undo(KeepGame &g, KeepRun &r, KeepUndo &u, uint32_t now) {
  const KeepDid did = keep_undo_next(g, u);
  if (did == KeepDid::NONE)
    return false;
  if (u.n == 0) {
    if (did == KeepDid::ROUND)
      return keep_round_back(g, r, now);
    keep_add(g, r, g.winner, -1, now);
    return true;
  }
  const KeepGame &was = u.was[--u.n];
  if (did == KeepDid::SWAP) {
    keep_swap(g);
    return true;
  }
  if (did == KeepDid::NEW) {
    r.running = false;
    r.part_ms = 0;
    g.clock = was.clock;
    g.clock_s = was.clock_s;
  }
  for (int i = 0; i < 2; i++) {
    g.score[i] = was.score[i];
    g.round[i] = was.round[i];
    g.hole[i] = was.hole[i];
    g.wins[i] = was.wins[i];
  }
  g.over = was.over;
  g.winner = was.winner;
  g.serve = was.serve;
  g.round_n = was.round_n;
  g.hist_n = was.hist_n;
  memcpy(g.hist, was.hist, sizeof(g.hist));
  r.moved_ms = 0;
  if (g.over)
    r.over_ms = now;
  return true;
}

// Whether two games have a different score, which is what Undo is for.
inline bool keep_same_score(const KeepGame &a, const KeepGame &b) {
  return memcmp(a.score, b.score, sizeof(a.score)) == 0 && memcmp(a.round, b.round, sizeof(a.round)) == 0 &&
         memcmp(a.hole, b.hole, sizeof(a.hole)) == 0 && a.over == b.over && a.round_n == b.round_n && a.hist_n == b.hist_n &&
         memcmp(a.hist, b.hist, sizeof(a.hist)) == 0;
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

// The scoreboard is done, and its clock with it.
inline void keep_end(KeepGame &g, KeepRun &r, uint32_t now) {
  if (r.running)
    keep_clock_stop(g, r, now);
  g.on = 0;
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
    keep_check(g, r, now);  // a tie plays on: the next point, or round, wins
    changed = true;
  }
  if (r.ask_ms != 0 && now - r.ask_ms >= kKeepAskMs) {
    r.ask_ms = 0;
    changed = true;
  }
  // A running clock is somebody playing, but one left running isn't.
  if (now - r.touched_ms >= (g.over ? kKeepOverMs : kKeepIdleMs)) {
    keep_end(g, r, now);
    changed = true;
  }
  return changed;
}

// People are playing: a change in the last ten minutes, or a clock running (a
// half can go longer than that without a point). Holds the restart a Wi-Fi
// outage asks for (offline_restart.h).
inline bool keep_in_play(bool up, bool running, uint32_t since_change_ms) {
  return up && (running || since_change_ms < kKeepOverMs);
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
inline bool keep_press(KeepGame &g, KeepRun &r, KeepUndo &u, uint8_t button, uint32_t now) {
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
      keep_end(g, r, now);
    else
      r.ask_ms = now == 0 ? 1 : now;
    return true;
  }
  if (r.ask_ms != 0) {
    r.ask_ms = 0;  // any other button keeps playing, and does nothing else
    return true;
  }
  const KeepGame was = g;
  if (button == KEEP_NIGHT) {
    if (g.rounds())
      keep_round(g, r, now);
    else
      keep_clock_toggle(g, r, now);
    if (!keep_same_score(was, g))
      keep_undo_push(u, was, KeepDid::ROUND);
    return true;
  }
  const uint8_t n = (uint8_t) (button - KEEP_ONE);
  if (n < 2 && g.over) {
    if (now - r.over_ms >= kKeepNewGuardMs) {
      keep_new(g, r);
      keep_undo_push(u, was, KeepDid::NEW);
    }
    return true;
  }
  // Before the first point 3 and 4 have nothing to take back: they pick who
  // serves first.
  if (n >= 2 && g.rules().serve && !g.over && g.score[0] == 0 && g.score[1] == 0) {
    g.serve = (uint8_t) (n - 2);
    return true;
  }
  keep_add(g, r, (uint8_t) (n & 1), n < 2 ? 1 : -1, now);
  if (!keep_same_score(was, g))
    keep_undo_push(u, was, KeepDid::POINT);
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
  const char *hole{nullptr};  // a bag: in the hole or on the board
  const char *l{nullptr}, *r{nullptr};  // a round put right: "points,hole" a side
  const char *title{nullptr};
  const char *idle{nullptr};  // start only a panel with no game on
};
// The arguments' names in the request, in keep_args' order.
constexpr const char *kKeepArgNames[] = {"do", "game", "to", "by", "mins", "side", "n", "left", "right",
                                         "lc", "rc", "at", "on", "hole", "l", "r", "title", "idle"};
constexpr size_t kKeepArgCount = sizeof(kKeepArgNames) / sizeof(kKeepArgNames[0]);
inline KeepArgs keep_args(const char *const *v) {
  return {v[0], v[1], v[2], v[3], v[4], v[5], v[6], {v[7], v[8]}, {v[9], v[10]}, v[11], v[12], v[13], v[14], v[15], v[16], v[17]};
}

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

// "5,1": 5 points, 1 of its bags in the hole. False when no throw makes that.
inline bool keep_side_round(const char *v, const KeepGame &g, uint8_t &points, uint8_t &hole) {
  if (v == nullptr || strlen(v) > 4)
    return false;
  char *end = nullptr;
  const long p = strtol(v, &end, 10);
  if (end == v || *end != ',')
    return false;
  const char *in = end + 1;
  const long h = strtol(in, &end, 10);
  if (end == in || *end != '\0' || p < 0 || h < 0 || h * kKeepHole > p || h + (p - h * kKeepHole) > g.rules().bags)
    return false;
  points = (uint8_t) p;
  hole = (uint8_t) h;
  return true;
}

// Does what a POST asks. Null when it did, else why not, in words the owner
// can be shown; a refused request changes nothing.
//   do=start  game=, and optionally to=, by=, mins= (0 for no clock) in place
//             of that game's own. It clears the game that is on, unless
//             idle=1, which refuses then: another phone started one first
//   do=add    side=0 or 1, n=-9 to 9
//   do=round  at= is the round it ends: nothing when that one is over already
//   do=bag    side=, hole=1 or 0 (on the board), n=1 or -1: a game with bags
//   do=fix    at= is a round already ended, l= and r= what each side really
//             made in it: "5,1" is 5 points with 1 bag in the hole
//   do=undo   the last tap or press that changed the score never happened
//   do=clock  on=1 or 0, or left out to turn it over
//   do=reset (the clock back to its start), new, swap, end
// at= and on= are for two phones tapping the same button at once: the second
// tap finds it done. For the same reason new does nothing to a game nobody has
// scored in yet.
//   do=serve  side= serves first
//   do=names  (or with any other) left=, right=, lc=, rc= (RRGGBB), and
//             title=, what a game of their own is called, or - for nothing
inline const char *keep_request(KeepGame &g, KeepRun &r, KeepUndo &u, const KeepArgs &a, uint32_t now) {
  if (a.act == nullptr || *a.act == '\0')
    return "do is required";
  auto is = [&a](const char *w) { return strcmp(a.act, w) == 0; };
  const KeepGame was = g;
  uint32_t rgb[2]{};
  for (int i = 0; i < 2; i++)
    if (a.rgb[i] != nullptr && !keep_rgb(a.rgb[i], rgb[i]))
      return "A color is six hex digits, like E8303A.";
  if (is("start")) {
    if (g.on && a.idle != nullptr && strcmp(a.idle, "1") == 0)
      return "A game is on already.";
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
    u.n = 0;
    g.to = (uint8_t) to;
    g.by = (uint8_t) by;
    g.minutes = (uint8_t) mins;
    g.clock = (uint8_t) (mins > 0 ? KeepClock::DOWN : KeepClock::NONE);
    keep_clock_reset(g, r);
  } else if (!is("names")) {
    if (!g.on)
      return "Start a game first.";
    int side = 0, n = 0, at = g.round_n, on = !r.running;
    KeepDid did = KeepDid::NONE;
    if ((is("add") || is("serve") || is("bag")) && !keep_int(a.side, 0, 1, side))
      return "side is 0 or 1.";
    if (a.at != nullptr && !keep_int(a.at, 1, 99, at))
      return "at is a round, 1 to 99.";
    if (a.on != nullptr && !keep_int(a.on, 0, 1, on))
      return "on is 1 or 0.";
    if (is("add")) {
      if (!keep_int(a.n, -9, 9, n) || n == 0)
        return "n is 1 to 9, or -1 to -9 to take points back.";
      if (g.over && n > 0 && !keep_late(g, r))
        return "This game is over. Start the next one, or take the last point back.";
      keep_add(g, r, (uint8_t) side, n, now);
      did = KeepDid::POINT;
    } else if (is("bag")) {
      int hole = 0;
      if (!g.rounds() || !keep_int(a.hole, 0, 1, hole) || !keep_int(a.n, -1, 1, n) || n == 0)
        return "A bag is hole=1 or 0, and n=1 or -1.";
      if (g.over)
        return "This game is over. Start the next one, or undo the last round.";
      if (!keep_bag(g, r, (uint8_t) side, hole != 0, n, now) && n > 0)
        return g.rules().bags == 2 ? "That's both shoes." : "That's all 4 bags.";
      did = KeepDid::BAG;
    } else if (is("fix")) {
      KeepRound x;
      if (a.at == nullptr || !keep_side_round(a.l, g, x.points[0], x.hole[0]) ||
          !keep_side_round(a.r, g, x.points[1], x.hole[1]))
        return "That isn't a round this game can have.";
      if (!keep_fix(g, r, at, x, now))
        return "The panel doesn't have that round any more.";
      did = KeepDid::FIX;
    } else if (is("serve")) {
      // The side serving now, whatever the score: turn the first serve to match.
      if (keep_server(g) != side)
        g.serve ^= 1;
    } else if (is("round")) {
      if (at == g.round_n)
        keep_round(g, r, now);
      did = KeepDid::ROUND;
    } else if (is("undo")) {
      if (!keep_undo(g, r, u, now))
        return "There's nothing to undo.";
    } else if (is("clock")) {
      if ((on != 0) != r.running)
        keep_clock_toggle(g, r, now);
    } else if (is("reset")) {
      keep_clock_reset(g, r);
    } else if (is("new")) {
      if (!keep_fresh(g, r)) {
        // The time as it is now, for Undo to give back
        KeepGame before = was;
        before.clock_s = (uint16_t) keep_clock_s(g, r, now);
        keep_new(g, r);
        keep_undo_push(u, before, KeepDid::NEW);
      }
    } else if (is("swap")) {
      keep_swap(g);
      keep_undo_push(u, was, KeepDid::SWAP);
    } else if (is("end")) {
      keep_end(g, r, now);
    } else {
      return "unknown do";
    }
    if (did != KeepDid::NONE && !keep_same_score(was, g))
      keep_undo_push(u, was, did);
  }
  for (int i = 0; i < 2; i++) {
    if (a.name[i] != nullptr)
      keep_name(g.name[i], a.name[i]);
    if (a.rgb[i] != nullptr)
      g.rgb[i] = rgb[i];
  }
  if (a.title != nullptr) {
    // An empty argument reads as one left out (gameday.cpp), so - clears it.
    keep_clean(g.title, a.title, kKeepTitleMax);
    if (strcmp(g.title, "-") == 0)
      g.title[0] = '\0';
  }
  r.touched_ms = now;
  r.ask_ms = 0;
  r.help_ms = 0;
  return nullptr;
}

// "keep" in /gameday/state: only whether it is up. The game is /gameday/keep's.
inline const char *keep_state_json(bool up) { return up ? "{\"on\":true}" : "{\"on\":false}"; }

// A name's quotes and backslashes, the only two of its letters JSON escapes.
inline void keep_json_text(char *out, const char *in) {
  for (; *in != '\0'; in++) {
    if (*in == '"' || *in == '\\')
      *out++ = '\\';
    *out++ = *in;
  }
  *out = '\0';
}

// Text put together a piece at a time; past the end nothing more is written.
struct KeepOut {
  char *out;
  size_t size, at{0};
  __attribute__((format(printf, 2, 3))) void put(const char *format, ...) {
    va_list v;
    va_start(v, format);
    const int n = vsnprintf(this->out + this->at, this->size - this->at, format, v);
    va_end(v);
    if (n > 0)
      this->at = this->at + (size_t) n < this->size ? this->at + (size_t) n : this->size - 1;
  }
};

// GET /gameday/keep, and every POST's answer. hist is every round kept, each
// [left's points, right's, left's bags in the hole, right's], the first of
// them round `first`; undo is what Undo would take back (kKeepDid), "" for
// nothing. 968 bytes at most.
constexpr size_t kKeepJsonMax = 1024;
inline size_t keep_json(char *out, size_t size, const KeepGame &g, const KeepRun &r, const KeepUndo &u, uint32_t now) {
  char name[2][2 * kKeepNameMax + 1], title[2 * kKeepTitleMax + 1];
  keep_json_text(name[0], g.name[0]);
  keep_json_text(name[1], g.name[1]);
  keep_json_text(title, g.title);
  KeepOut o{out, size};
  o.put("{\"on\":%s,\"game\":\"%s\",\"title\":\"%s\",\"to\":%u,\"by\":%u,\"mins\":%u,\"bags\":%u,\"round\":%u,\"undo\":\"%s\"",
      g.on ? "true" : "false", g.rules().key, title, (unsigned) g.to, (unsigned) g.by, (unsigned) g.minutes,
      (unsigned) g.rules().bags, (unsigned) g.round_n, kKeepDid[(uint8_t) keep_undo_next(g, u)]);
  o.put(",\"over\":%s,\"winner\":%d,\"serve\":%d,\"clock\":%d,\"running\":%s,\"sides\":[", g.over ? "true" : "false",
      g.over ? (int) g.winner : -1, g.rules().serve && !g.over ? (int) keep_server(g) : -1,
      g.clock == (uint8_t) KeepClock::NONE ? -1 : (int) keep_clock_s(g, r, now), r.running ? "true" : "false");
  for (int i = 0; i < 2; i++)
    o.put("%s{\"name\":\"%s\",\"rgb\":\"%06X\",\"score\":%u,\"round\":%u,\"hole\":%u,\"wins\":%u}", i ? "," : "", name[i],
        (unsigned) (g.rgb[i] & 0xFFFFFF), (unsigned) g.score[i], (unsigned) g.round[i], (unsigned) g.hole[i],
        (unsigned) g.wins[i]);
  o.put("],\"first\":%u,\"hist\":[", (unsigned) (g.round_n - g.hist_n));
  for (uint8_t i = 0; i < g.hist_n; i++) {
    const KeepRound x = keep_unpack(g.hist[i]);
    o.put("%s[%u,%u,%u,%u]", i ? "," : "", (unsigned) x.points[0], (unsigned) x.points[1], (unsigned) x.hole[0],
        (unsigned) x.hole[1]);
  }
  o.put("%s", "]}");
  return o.at;
}

// Light a dark panel for this game? True once for each time it was asked for.
// Asked while the last game is still being put away, it waits for the new one.
inline bool keep_light_due(std::atomic<bool> &asked, const KeepGame &g) { return g.on && asked.exchange(false); }

// The win's flash with Celebrations on Subtle (keep_score_draw.h draws it
// and keep_win_step there runs it): whether one is up, when it began and
// its color. `on` says so by itself, so a flash may begin at millisecond 0.
struct KeepWinFlash {
  bool on{false};
  uint32_t start_ms{0};
  uint32_t rgb{0};
};

// How a game found the panel, so the panel is left that way when it ends.
struct KeepFound {
  bool night{false};   // lighting the panel skipped the rest of the night
  bool lit{false};     // it lit a panel that was off, and nobody has turned it off since
  bool asleep{false};  // and After the final had turned that one off
};

// The same in one word of RTC memory, so a restart during the game keeps it:
// a mark, which memory a power cut left random won't match, and a bit each.
constexpr uint32_t kKeepFoundMark = 0x4B464430;
inline uint32_t keep_found_word(const KeepFound &f) {
  if (!f.night && !f.lit)
    return 0;  // nothing to put back
  return kKeepFoundMark | (f.night ? 1u : 0u) | (f.lit ? 2u : 0u) | (f.asleep ? 4u : 0u);
}
// Only for a game that came back with the restart: with none on, nothing would
// put the panel back, and the next game would take these for its own.
inline KeepFound keep_found(uint32_t word, bool game_on) {
  KeepFound f;
  if (!game_on || (word & ~7u) != kKeepFoundMark)
    return f;
  f.night = word & 1u;
  f.lit = word & 2u;
  f.asleep = word & 4u;
  return f;
}

}  // namespace espn
