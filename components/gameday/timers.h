// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Timers: a countdown as tall as the panel, for the kitchen, a workout or a
// poker night. Run from a phone (POST /gameday/timer, the device page's
// Timers card) or a WiZmote button set to Timer. timers_draw.h draws it and
// timers_screen.cpp puts it on the panel.
//
//   timer     counts down once, then flashes and counts how long ago that was
//   workout   ten seconds to get ready, then work and rest by turns for a
//             number of rounds, with no rest after the last
//   poker     blinds that go up by themselves every so many minutes
//
// What shows is worked out from one number, how long it has run, so the phone
// and the panel can't disagree and nothing drifts. While it runs, the time of
// day it stood at zero is saved, so a power cut doesn't stop it: the turkey
// is done when it is done. Pure, with no ESPHome includes, so the host tests
// compile it directly.
#pragma once

#include "keep_score.h"

namespace espn {

enum class TimerKind : uint8_t { TIMER = 0, WORKOUT, POKER };
constexpr const char *kTimerKinds[] = {"timer", "workout", "poker"};
constexpr uint8_t kTimerKindCount = 3;

constexpr int kTimerSecsMax = 10 * 3600 - 60;  // 9 hours 59 minutes
constexpr int kTimerSpanMax = 3600;            // a workout's work or rest
constexpr int kTimerRoundsMax = 50;
constexpr int kTimerLevelMax = 60;  // minutes a poker level
constexpr uint32_t kTimerReadyMs = 10000;
// Flashes this long once done, and goes away by itself after a while.
constexpr uint32_t kTimerFlashMs = 60000;
constexpr uint32_t kTimerOverMs = 5u * 60u * 1000u;
constexpr uint32_t kTimerPausedMs = 60u * 60u * 1000u;  // paused and forgotten
// One that leaves the scores up shows after a press, and for its last minute.
constexpr uint32_t kTimerPeekMs = 8000;
constexpr uint32_t kTimerLastMs = 60000;

// The small blind of each level, in the smallest chip; the big one is twice it.
constexpr uint8_t kTimerBlinds[] = {1, 2, 3, 4, 6, 8, 12, 16, 20, 30, 40, 60, 80, 120, 160, 200};
constexpr int kTimerLevels = sizeof(kTimerBlinds);
constexpr uint8_t kTimerChips[] = {1, 5, 10, 25, 50, 100};

// Saved in flash: keep its size, use the spare bytes.
struct TimerSet {
  uint8_t on{0}, kind{0}, running{0};
  uint8_t quiet{0};  // timer: the scores stay up until its last minute
  uint16_t secs{600};
  uint16_t extra{0};  // minutes added to this one, in seconds; the next starts without them
  uint16_t work{30}, rest{15};
  uint8_t rounds{8};
  uint8_t mins{15}, chip{25};  // poker
  char name[kKeepNameMax + 1]{};
  uint32_t ran_ms{0};  // how long it has run, as of the last start, pause or skip
  uint32_t began{0};   // running: the time of day (epoch seconds) it stood at zero, 0 when nobody knew the time
  uint8_t spare[4]{};
};
static_assert(sizeof(TimerSet) == 40,
              "TimerSet is saved in flash: a new size needs a new preference key or a migration, not a new number");

struct TimerRun {
  uint32_t since_ms{0};    // running: when ran_ms was true
  uint32_t touched_ms{0};  // the last press or request
};

inline bool timer_chip_ok(int v) {
  for (uint8_t c : kTimerChips)
    if (v == c)
      return true;
  return false;
}

inline bool timer_valid(const TimerSet &t) {
  return t.on <= 1 && t.kind < kTimerKindCount && t.running <= 1 && t.quiet <= 1 && t.secs >= 1 &&
         t.secs <= kTimerSecsMax && t.extra <= kTimerSecsMax && t.work >= 1 && t.work <= kTimerSpanMax &&
         t.rest <= kTimerSpanMax && t.rounds >= 1 && t.rounds <= kTimerRoundsMax && t.mins >= 1 &&
         t.mins <= kTimerLevelMax && timer_chip_ok(t.chip) && t.name[kKeepNameMax] == '\0';
}

// ---- Where it is ----

enum class TimerPhase : uint8_t { COUNT = 0, READY, WORK, REST, LEVEL, DONE };
constexpr const char *kTimerPhases[] = {"count", "ready", "work", "rest", "level", "done"};

struct TimerNow {
  TimerPhase phase{TimerPhase::COUNT};
  uint32_t into_ms{0};  // into this phase; DONE: since it finished
  uint32_t left_ms{0};  // of this phase
  uint32_t end_ms{0};   // ran_ms when this phase ends
  int round{0};         // from 1: the workout's round or the poker level
  // Seconds as a clock shows them: 0:01 until it is over.
  uint32_t left_s() const { return (left_ms + 999) / 1000; }
};

inline uint32_t timer_ran(const TimerSet &t, const TimerRun &r, uint32_t now) {
  return t.ran_ms + (t.running ? now - r.since_ms : 0);
}

inline uint32_t timer_total_ms(const TimerSet &t) {
  switch ((TimerKind) t.kind) {
    case TimerKind::WORKOUT:
      return kTimerReadyMs + ((uint32_t) t.rounds * (t.work + t.rest) - t.rest) * 1000u;
    case TimerKind::POKER:
      return kTimerLevels * t.mins * 60000u;
    default:
      return ((uint32_t) t.secs + t.extra) * 1000u;
  }
}

inline TimerNow timer_at(const TimerSet &t, uint32_t ran) {
  TimerNow n;
  const uint32_t total = timer_total_ms(t);
  auto phase = [&n, ran](TimerPhase p, uint32_t from, uint32_t to) {
    n.phase = p;
    n.into_ms = ran - from;
    n.left_ms = to - ran;
    n.end_ms = to;
  };
  if (t.kind == (uint8_t) TimerKind::POKER) {
    // The last level has no end: its clock stands at 0:00.
    const uint32_t span = t.mins * 60000u, at = ran < total ? ran : total;
    n.round = at < total ? (int) (at / span) + 1 : kTimerLevels;
    const uint32_t from = (n.round - 1) * span;
    n.phase = TimerPhase::LEVEL;
    n.into_ms = ran - from;
    n.left_ms = from + span - at;
    n.end_ms = from + span;
    return n;
  }
  if (ran >= total) {
    n.phase = TimerPhase::DONE;
    n.into_ms = ran - total;
    n.end_ms = total;
    n.round = t.kind == (uint8_t) TimerKind::WORKOUT ? t.rounds : 0;
    return n;
  }
  if (t.kind == (uint8_t) TimerKind::TIMER) {
    phase(TimerPhase::COUNT, 0, total);
    return n;
  }
  if (ran < kTimerReadyMs) {
    phase(TimerPhase::READY, 0, kTimerReadyMs);
    n.round = 1;
    return n;
  }
  const uint32_t work = t.work * 1000u, both = work + t.rest * 1000u;
  const uint32_t i = (ran - kTimerReadyMs) / both, from = kTimerReadyMs + i * both;
  n.round = (int) i + 1;
  if (ran - from < work)
    phase(TimerPhase::WORK, from, from + work);
  else
    phase(TimerPhase::REST, from + work, from + both);
  return n;
}

inline TimerNow timer_now(const TimerSet &t, const TimerRun &r, uint32_t now) { return timer_at(t, timer_ran(t, r, now)); }

inline uint32_t timer_blind(const TimerSet &t, int level) {
  return (uint32_t) kTimerBlinds[level < 1 ? 0 : level > kTimerLevels ? kTimerLevels - 1 : level - 1] * t.chip;
}

// ---- What a press or a phone does ----

// Everything that moves ran_ms ends here. epoch is the time of day in
// seconds, 0 while the panel doesn't know it.
inline void timer_put(TimerSet &t, TimerRun &r, uint32_t ran, bool run, uint32_t now, uint32_t epoch) {
  t.ran_ms = ran;
  t.running = run ? 1 : 0;
  t.began = run && epoch != 0 ? epoch - ran / 1000 : 0;
  r.since_ms = now;
  r.touched_ms = now;
}

inline void timer_start(TimerSet &t, TimerRun &r, uint32_t now, uint32_t epoch) {
  t.on = 1;
  t.extra = 0;
  timer_put(t, r, 0, true, now, epoch);
}

inline void timer_end(TimerSet &t, TimerRun &r) {
  t.on = t.running = 0;
  t.extra = 0;
  t.ran_ms = t.began = 0;
  r = TimerRun{};
}

// The remote's Timer button: starts the last one, then pauses it and goes on;
// once it is done, puts it away.
inline void timer_press(TimerSet &t, TimerRun &r, uint32_t now, uint32_t epoch) {
  if (!t.on)
    timer_start(t, r, now, epoch);
  else if (timer_now(t, r, now).phase == TimerPhase::DONE)
    timer_end(t, r);
  else
    timer_put(t, r, timer_ran(t, r, now), !t.running, now, epoch);
}

// Read from flash after a restart. A running one goes on by the time of day;
// with no time saved it waits, paused, where it was last started. True once
// it is settled: until the clock is set (epoch 0) a running one can't be.
inline bool timer_restore(TimerSet &t, TimerRun &r, uint32_t now, uint32_t epoch) {
  if (!t.on || !t.running) {
    r.since_ms = r.touched_ms = now;
    return true;
  }
  if (t.began == 0) {
    timer_put(t, r, t.ran_ms, false, now, epoch);
    return true;
  }
  if (epoch == 0)
    return false;
  // Never less than it had run, whatever the clock says, and no overflow
  // for a panel that sat in a drawer for a month.
  uint32_t ran_s = epoch > t.began ? epoch - t.began : 0;
  const uint32_t most = timer_total_ms(t) / 1000 + kTimerOverMs / 1000 + 1;
  if (ran_s > most)
    ran_s = most;
  const uint32_t ran = ran_s * 1000u > t.ran_ms ? ran_s * 1000u : t.ran_ms;
  timer_put(t, r, ran, true, now, epoch);
  r.touched_ms = now - kTimerPeekMs;
  return true;
}

// Each loop: true when it put itself away.
inline bool timer_tick(TimerSet &t, TimerRun &r, uint32_t now) {
  if (!t.on)
    return false;
  const uint32_t ran = timer_ran(t, r, now);
  bool gone = !t.running && now - r.touched_ms >= kTimerPausedMs;
  if (t.kind == (uint8_t) TimerKind::POKER)
    gone = gone || ran >= timer_total_ms(t) + kTimerPausedMs;
  else
    gone = gone || (ran >= timer_total_ms(t) && ran - timer_total_ms(t) >= kTimerOverMs);
  if (gone)
    timer_end(t, r);
  return gone;
}

// Whether it has the screen now.
inline bool timer_shows(const TimerSet &t, const TimerRun &r, uint32_t now) {
  if (!t.on)
    return false;
  if (t.kind != (uint8_t) TimerKind::TIMER || !t.quiet)
    return true;
  const TimerNow n = timer_now(t, r, now);
  return n.phase == TimerPhase::DONE || n.left_ms <= kTimerLastMs || now - r.touched_ms < kTimerPeekMs;
}

struct TimerArgs {
  const char *act{nullptr};  // do=
  const char *kind{nullptr}, *secs{nullptr}, *work{nullptr}, *rest{nullptr}, *rounds{nullptr}, *mins{nullptr},
      *chip{nullptr}, *quiet{nullptr}, *name{nullptr}, *n{nullptr};
};

// Does what a POST asks. Null when it did, else why not, in words the owner
// can be shown; a refused request changes nothing.
//   do=start   kind=, and what it needs: secs=, name=, quiet= for a timer;
//              work=, rest=, rounds=; mins=, chip=. Any left out is as last time.
//   do=pause, resume, end
//   do=add     n= seconds more, 1 to 3600, on a timer, also on one that is done
//   do=next    to the next round or level
inline const char *timer_request(TimerSet &t, TimerRun &r, const TimerArgs &a, uint32_t now, uint32_t epoch) {
  const char *act = a.act == nullptr ? "" : a.act;
  auto is = [act](const char *s) { return strcmp(act, s) == 0; };
  if (is("start")) {
    TimerSet s = t;
    if (a.kind != nullptr) {
      s.kind = kTimerKindCount;
      for (uint8_t i = 0; i < kTimerKindCount; i++)
        if (strcmp(a.kind, kTimerKinds[i]) == 0)
          s.kind = i;
      if (s.kind == kTimerKindCount)
        return "kind is timer, workout or poker";
    }
    int v = 0;
    auto bad = [&v](const char *in, int lo, int hi) { return in != nullptr && !keep_int(in, lo, hi, v); };
    if (bad(a.secs, 1, kTimerSecsMax))
      return "A timer runs from 1 second to 9 hours 59 minutes.";
    if (a.secs != nullptr)
      s.secs = (uint16_t) v;
    if (bad(a.work, 1, kTimerSpanMax))
      return "Work is 1 second to an hour.";
    if (a.work != nullptr)
      s.work = (uint16_t) v;
    if (bad(a.rest, 0, kTimerSpanMax))
      return "Rest is up to an hour, or 0 for none.";
    if (a.rest != nullptr)
      s.rest = (uint16_t) v;
    if (bad(a.rounds, 1, kTimerRoundsMax))
      return "1 to 50 rounds.";
    if (a.rounds != nullptr)
      s.rounds = (uint8_t) v;
    if (bad(a.mins, 1, kTimerLevelMax))
      return "A level is 1 to 60 minutes.";
    if (a.mins != nullptr)
      s.mins = (uint8_t) v;
    if (bad(a.chip, 1, 100) || (a.chip != nullptr && !timer_chip_ok(v)))
      return "The smallest chip is 1, 5, 10, 25, 50 or 100.";
    if (a.chip != nullptr)
      s.chip = (uint8_t) v;
    if (bad(a.quiet, 0, 1))
      return "quiet is 0 or 1";
    if (a.quiet != nullptr)
      s.quiet = (uint8_t) v;
    if (a.name != nullptr) {
      s.name[0] = '\0';  // sent empty: no name
      keep_name(s.name, a.name);
    }
    t = s;
    timer_start(t, r, now, epoch);
    return nullptr;
  }
  const bool known = is("pause") || is("resume") || is("end") || is("add") || is("next");
  if (!known)
    return act[0] == '\0' ? "do is required" : "unknown do";
  if (is("end")) {
    timer_end(t, r);
    return nullptr;
  }
  if (!t.on)
    return "No timer is running.";
  const uint32_t ran = timer_ran(t, r, now);
  const TimerNow n = timer_at(t, ran);
  if (is("add")) {
    int s = 0;
    if (!keep_int(a.n, 1, 3600, s))
      return "n is 1 to 3600 seconds";
    if (t.kind != (uint8_t) TimerKind::TIMER)
      return "Only a timer takes more time.";
    // One that is done gets the whole of it from now.
    const uint32_t extra = t.extra + s + (n.phase == TimerPhase::DONE ? n.into_ms / 1000 : 0);
    if (t.secs + extra > (uint32_t) kTimerSecsMax)
      return "A timer runs up to 9 hours 59 minutes.";
    t.extra = (uint16_t) extra;
    r.touched_ms = now;
    return nullptr;
  }
  if (n.phase == TimerPhase::DONE)
    return "The timer is done.";
  if (is("next")) {
    if (t.kind == (uint8_t) TimerKind::TIMER)
      return "A timer has no rounds.";
    if (n.left_ms > 0)
      timer_put(t, r, n.end_ms, t.running, now, epoch);
    return nullptr;
  }
  timer_put(t, r, ran, is("resume"), now, epoch);
  return nullptr;
}

// "timer" in /gameday/state, GET /gameday/timer and every POST's answer. left
// is in seconds, and ago how many have gone since it was done. 290 bytes at most.
constexpr size_t kTimerJsonMax = 320;
inline size_t timer_json(char *out, size_t size, const TimerSet &t, const TimerRun &r, uint32_t now) {
  const TimerNow n = timer_now(t, r, now);
  char name[2 * kKeepNameMax + 1];
  size_t c = 0;
  for (const char *p = t.name; *p != '\0'; p++) {
    if (*p == '"' || *p == '\\')
      name[c++] = '\\';
    name[c++] = *p;
  }
  name[c] = '\0';
  const int len = snprintf(out, size,
                           "{\"on\":%s,\"kind\":\"%s\",\"running\":%s,\"phase\":\"%s\",\"left\":%u,\"ago\":%u,\"round\":%d,"
                           "\"blind\":%u,\"name\":\"%s\",\"quiet\":%s,\"secs\":%u,\"work\":%u,\"rest\":%u,\"rounds\":%u,"
                           "\"mins\":%u,\"chip\":%u}",
                           t.on ? "true" : "false", kTimerKinds[t.kind], t.running ? "true" : "false",
                           t.on ? kTimerPhases[(int) n.phase] : "", t.on ? (unsigned) n.left_s() : 0u,
                           t.on && n.phase == TimerPhase::DONE ? (unsigned) (n.into_ms / 1000) : 0u, t.on ? n.round : 0,
                           t.on && n.phase == TimerPhase::LEVEL ? (unsigned) timer_blind(t, n.round) : 0u, name,
                           t.quiet ? "true" : "false", (unsigned) t.secs, (unsigned) t.work, (unsigned) t.rest,
                           (unsigned) t.rounds, (unsigned) t.mins, (unsigned) t.chip);
  return len < 0 ? 0 : (size_t) len >= size ? size - 1 : (size_t) len;
}

}  // namespace espn
