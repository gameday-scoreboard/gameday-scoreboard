// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What did I miss: a panel turned on, or back on the Scoreboard, in the
// middle of a football game plays the scores it missed, one after the other
// along the length of the game, and goes back to the live board. Off until the
// owner turns it on.
//
// The scores come from the game's summary, read once (catchup_read.cpp).
// ESPN lists them for football only: a basketball summary has no
// scoringPlays (event 401856600, 12/16/26). The live board comes first and
// waits for none of this, so a read that fails or is slow just means no
// replay.
//
// Pure, with no ESPHome includes, so the host tests check when it plays, what
// it plays and every frame (tests/test_catchup.cpp). Nothing here allocates.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

namespace espn {

constexpr int kMissedMax = 24;       // scores kept; a longer game keeps its last ones
constexpr size_t kMissedText = 28;   // "Fletcher Jr. 57 yd run": 27 letters

// One score. us and them are the score after it.
struct MissedScore {
  uint8_t period{0};
  bool ours{false};
  int16_t left{0};  // seconds on the clock
  int16_t us{0}, them{0};
  int8_t points{0};
  char text[kMissedText]{};
};

// A side as the replay draws it.
struct CatchSide {
  char abbr[6]{};
  uint32_t rgb{0}, alt{0};  // ESPN's two colors, 0 for none
};

// A score the owner has seen, ours and theirs. Both, not their sum: a
// touchdown taken back and one by the other side leave the sum as it was.
struct CatchSaw {
  int16_t us{0}, them{0};
  // The same score as away and home, and back: home says ours is the home side
  CatchSaw turned(bool home) const { return home ? CatchSaw{this->them, this->us} : *this; }
};

struct CatchUp {
  uint32_t event{0};
  CatchSaw saw;  // the score when the owner last saw it; 0 to 0 for the whole game
  int16_t from_us{0}, from_them{0};  // that score, as the scores say it
  uint8_t n{0};
  // Past kMissedMax the oldest goes, and the replay starts from its score
  void add(const MissedScore &s) {
    if (this->n == kMissedMax) {
      this->from_us = this->score[0].us;
      this->from_them = this->score[0].them;
      for (int i = 1; i < kMissedMax; i++)
        this->score[i - 1] = this->score[i];
      this->n--;
    }
    this->score[this->n++] = s;
  }
  MissedScore score[kMissedMax];
  CatchSide side[2];  // ours, theirs
  // The live game as the replay starts, where it ends
  uint8_t period{0};
  int16_t left{0};
  int16_t us{0}, them{0};
};

// ---- Words -----------------------------------------------------------------

namespace detail {

inline bool catch_starts(const char *s, const char *word) { return strncasecmp(s, word, strlen(word)) == 0; }

inline bool catch_has(const char *s, const char *word) {
  for (; *s != '\0'; s++)
    if (catch_starts(s, word))
      return true;
  return false;
}

}  // namespace detail

// ESPN's words for a score as the replay says them: "Riley Nowakowski 1 Yd Run
// (Nico Radicic Kick)" is "Nowakowski 1 yd run", "Malachi Toney 22 Yd pass
// from Carson Beck (...)" is "Toney 22 yd pass", "Nico Radicic 34 Yd Field
// Goal" is "Radicic 34 yd FG". A text it can't read becomes the kind of score
// the points say. text is already in letters the panel's font has.
inline void catch_text(char (&out)[kMissedText], const char *text, int points) {
  const char *plain = points >= 6 ? "Touchdown" : points == 3 ? "Field goal" : points == 2 ? "2 points" : "Extra point";
  // "<name> <yards> Yd <what>"
  const char *yd = nullptr;
  for (const char *p = text; *p != '\0' && *p != '('; p++)
    if (detail::catch_starts(p, " yd ")) {
      yd = p;
      break;
    }
  if (yd == nullptr || yd == text) {
    snprintf(out, sizeof(out), "%s", detail::catch_has(text, "safety") ? "Safety" : plain);
    return;
  }
  const char *num = yd;
  while (num > text && num[-1] >= '0' && num[-1] <= '9')
    num--;
  const char *name_end = num > text && num[-1] == ' ' ? num - 1 : text;
  const char *first = static_cast<const char *>(memchr(text, ' ', (size_t) (name_end - text)));
  const char *name = first == nullptr ? text : first + 1;
  const int name_len = (int) (name_end - name);
  if (num == yd || name_len <= 0) {
    snprintf(out, sizeof(out), "%s", plain);
    return;
  }
  // Up to the kick's own words: "(PAT blocked)" is a run or a pass all the same
  char rest[64];
  size_t len = strcspn(yd + 4, "(");
  len = len < sizeof(rest) ? len : sizeof(rest) - 1;
  memcpy(rest, yd + 4, len);
  rest[len] = '\0';
  const int yards = atoi(num);
  char what[16];
  if (detail::catch_has(rest, "blocked"))
    snprintf(what, sizeof(what), "%s", detail::catch_has(rest, "punt") ? "blocked punt" : "blocked FG");
  else if (detail::catch_starts(rest, "pass"))
    snprintf(what, sizeof(what), "%d yd pass", yards);
  else if (detail::catch_starts(rest, "field goal"))
    snprintf(what, sizeof(what), "%d yd FG", yards);
  else if (detail::catch_has(rest, "interception"))
    snprintf(what, sizeof(what), "pick six");
  else if (detail::catch_has(rest, "fumble"))
    snprintf(what, sizeof(what), "fumble return");
  else if (detail::catch_has(rest, "punt"))
    snprintf(what, sizeof(what), "punt return");
  else if (detail::catch_has(rest, "kickoff"))
    snprintf(what, sizeof(what), "kick return");
  else if (detail::catch_starts(rest, "run") || detail::catch_starts(rest, "rush"))
    snprintf(what, sizeof(what), "%d yd run", yards);
  else
    snprintf(what, sizeof(what), "TD");
  // The name gives way first
  const int room = (int) sizeof(out) - 2 - (int) strlen(what);
  snprintf(out, sizeof(out), "%.*s %s", name_len < room ? name_len : room, name, what);
}

// "Q1 2:42", "OT 6:10", "2OT" (college football's overtime has no clock)
inline void catch_clock(char (&out)[12], int period, int left) {
  char p[6];
  if (period <= 4)
    snprintf(p, sizeof(p), "Q%d", period < 1 ? 1 : period);
  else if (period == 5)
    snprintf(p, sizeof(p), "OT");
  else
    snprintf(p, sizeof(p), "%dOT", period - 4 > 9 ? 9 : period - 4);
  if (period > 4 && left <= 0)
    snprintf(out, sizeof(out), "%s", p);
  else
    snprintf(out, sizeof(out), "%s %d:%02d", p, left <= 0 ? 0 : left / 60 % 60, left <= 0 ? 0 : left % 60);
}

// ---- What it plays -----------------------------------------------------------

// Drops the scores the owner had seen (saw), and any newer than the live score: those are the live board's to celebrate.
// False when nothing is left to play.
inline bool catch_trim(CatchUp &c) {
  int kept = 0;
  for (int i = 0; i < c.n; i++) {
    const MissedScore &s = c.score[i];
    // Up before it, or seen before ESPN folded the extra point into it
    const int us = s.us - (s.ours ? s.points : 0), them = s.them - (s.ours ? 0 : s.points);
    if ((s.us <= c.saw.us && s.them <= c.saw.them) ||
        (s.ours ? us < c.saw.us && s.them <= c.saw.them : them < c.saw.them && s.us <= c.saw.us)) {
      c.from_us = s.us;
      c.from_them = s.them;
      continue;
    }
    if (s.us > c.us || s.them > c.them)
      break;
    if (kept != i)
      c.score[kept] = s;
    kept++;
  }
  c.n = (uint8_t) kept;
  return kept > 0;
}

// ---- When it plays -------------------------------------------------------------

// Away from the board this long, and the owner has missed something. A look at
// the Clock and back isn't.
constexpr uint32_t kCatchAwayMs = 5u * 60u * 1000u;
// Its window from when the board comes up: long enough for a panel with several
// favorites to get to the one that is playing, too short for a move hours later.
// Picking another team on a panel that is up plays nothing: the owner's call.
constexpr uint32_t kCatchArmMs = 2u * 60u * 1000u;
// Games whose seen score is kept: at least every favorite at once (FAV_MAX), or a
// game goes back to 0 to 0 and scores the owner saw play again.
constexpr int kCatchGames = 16;

// The board's game as a read left it
struct CatchLook {
  uint32_t event{0};
  bool football_live{false};  // under way, not at a final
  bool home{false};           // ours is the home side
  int16_t us{0}, them{0};
};

// One of two or four games at once, which has no side of ours: away as ours
inline CatchLook catch_tile(uint32_t event, int away, int home) {
  CatchLook l;
  l.event = event;
  l.us = (int16_t) away;
  l.them = (int16_t) home;
  return l;
}

// Says when the owner has missed scores: once each time the board comes up
// after a restart or kCatchAwayMs away, for the first live football game it
// shows in the next kCatchArmMs with points the owner hasn't seen.
class CatchWhen {
 public:
  // Every tick: whether the board is what the panel shows now.
  void board(bool up, uint32_t now) {
    if (!up) {
      if (this->up_) {
        this->up_ = false;
        this->down_ms_ = now;
      }
      return;
    }
    if (!this->up_) {
      this->up_ = true;
      // A replay still owed from the last time stays owed through a short look away
      if (!this->been_up_ || now - this->down_ms_ >= kCatchAwayMs) {
        this->armed_ = true;
        this->armed_ms_ = now;
        this->arm_++;
      }
      this->been_up_ = true;
    }
  }
  // A read of the board's game that landed with the board up. True when a
  // replay is due: from is the score the owner had seen of this game.
  bool read(const CatchLook &g, uint32_t now, CatchSaw &from) {
    if (!this->up_)
      return false;
    if (this->armed_ && now - this->armed_ms_ > kCatchArmMs)
      this->armed_ = false;
    // The first look at this game since the board came up: a score after that
    // is one the owner saw
    const Seen *s = this->find_(g.event);
    const CatchSaw saw = s == nullptr ? CatchSaw{} : s->score.turned(g.home);
    const bool first = s == nullptr || s->arm != this->arm_;
    const bool due = this->armed_ && first && g.football_live && g.event != 0 &&
                     (g.us > saw.us || g.them > saw.them);
    if (due) {
      this->armed_ = false;
      from = saw;
    }
    this->see(g);
    return due;
  }
  // A game the owner is looking at some other way: two or four at once
  void see(const CatchLook &g) {
    if (g.event == 0)
      return;
    for (Seen &s : this->saw_)
      if (s.event == g.event) {
        s.score = CatchSaw{g.us, g.them}.turned(g.home);
        s.arm = this->arm_;
        return;
      }
    this->saw_[this->next_] = {g.event, CatchSaw{g.us, g.them}.turned(g.home), this->arm_};
    this->next_ = (uint8_t) ((this->next_ + 1) % kCatchGames);
  }
  bool armed() const { return this->armed_; }

 private:
  struct Seen {
    uint32_t event{0};
    CatchSaw score;  // away, home: the same however the board shows the game
    uint8_t arm{0};  // arm_ when it was last on the board
  };
  const Seen *find_(uint32_t event) const {
    for (const Seen &s : this->saw_)
      if (s.event == event && event != 0)
        return &s;
    return nullptr;
  }

  Seen saw_[kCatchGames];
  uint8_t next_{0}, arm_{0};
  bool up_{false}, been_up_{false}, armed_{false};
  uint32_t down_ms_{0}, armed_ms_{0};
};

// The live board stands this long first, so the score now is the first thing
// the owner sees.
constexpr uint32_t kCatchBoardMs = 4u * 1000u;
// Games taking turns on a shorter switch than this get none: the longest replay
// is 20 seconds, from 4 after the board comes up.
constexpr int kCatchTurnS = 30;
// Due and still not up this long after: the moment has passed.
constexpr uint32_t kCatchLateMs = 45u * 1000u;
// The board's own game waits while the summary is read, so one that takes longer
// than a live game goes between reads is cut.
constexpr uint32_t kCatchReadMs = 10u * 1000u;

// ---- Its pace ------------------------------------------------------------------

constexpr uint32_t kCatchFrameMs = 50;
constexpr uint32_t kCatchOpenMs = 1000;   // the title
constexpr uint32_t kCatchMoveMs = 350;    // from one score to the next
constexpr uint32_t kCatchHoldMs = 1400;   // on each one
constexpr uint32_t kCatchQuickMs = 220;   // a score that only ticks past
constexpr uint32_t kCatchEndMs = 1300;    // up to now
constexpr int kCatchNamed = 8;            // the last ones stop to say who; those before tick past

struct CatchAt {
  int done{0};       // scores reached
  int move{0};       // 0 to 256 of the way to the next one, or to now
  uint32_t since{0};  // ms since the last one was reached
  bool opening{false}, ending{false}, over{false};
};

inline uint32_t catch_ms(int n) {
  const int named = n > kCatchNamed ? kCatchNamed : n;
  return kCatchOpenMs + (uint32_t) (n - named) * kCatchQuickMs + (uint32_t) named * (kCatchMoveMs + kCatchHoldMs) +
         kCatchEndMs;
}

inline CatchAt catch_at(int n, uint32_t ms) {
  CatchAt a;
  if (ms < kCatchOpenMs) {
    a.opening = true;
    return a;
  }
  ms -= kCatchOpenMs;
  for (int i = 0; i < n; i++) {
    const bool named = i >= n - kCatchNamed;
    const uint32_t move = named ? kCatchMoveMs : kCatchQuickMs, all = move + (named ? kCatchHoldMs : 0);
    if (ms < move) {
      a.move = (int) (ms * 256 / move);
      a.since = i == 0 ? 0 : (i - 1 >= n - kCatchNamed ? kCatchHoldMs : 0) + ms;
      return a;
    }
    a.done = i + 1;
    if (ms < all) {
      a.since = ms - move;
      return a;
    }
    ms -= all;
  }
  a.ending = true;
  a.since = kCatchHoldMs + ms;
  a.move = ms >= kCatchMoveMs ? 256 : (int) (ms * 256 / kCatchMoveMs);
  a.over = ms >= kCatchEndMs;
  return a;
}

// How long the score takes to count up to the done-th of n scores: half the
// time a score that only ticks past has, so it gets there before the next.
inline uint32_t catch_count_ms(int n, int done) { return done > n - kCatchNamed ? 400 : kCatchQuickMs / 2; }

// Seconds of play gone, 15 minutes to a quarter and to an overtime. An overtime
// with no clock counts as its end.
inline int catch_secs(int period, int left) {
  if (period < 1)
    return 0;
  const int l = left < 0 ? 0 : left > 900 ? 900 : left;
  return (period - 1) * 900 + 900 - l;
}
inline int catch_span(const CatchUp &c) { return 900 * (c.period > 4 ? c.period : 4); }

class ByteSource;  // byte_source.h

// The scores in a football game's summary (summary_url), oldest first, into
// out.score with out.n; everything else in out is left alone. False on a
// document that doesn't parse, is cut short, or is some other game's than
// event. home: ours is the home side.
bool parse_catchup_from(ByteSource &in, const char *event, bool home, CatchUp &out);

}  // namespace espn
