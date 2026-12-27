// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Which celebration a score or a big play gets. Pure, no ESPHome includes:
// the host tests run decide_celebration() over every sport and both sides.
// The kinds and the owner's setting are celeb_plan.h, each sport's big plays
// celeb_<sport>.h, the animations celebrate_fx.h.
#pragma once
#include <algorithm>
#include <cstring>
#include <cstdint>
#include <string>

#include "celeb_baseball.h"
#include "celeb_basketball.h"
#include "celeb_football.h"
#include "celeb_hockey.h"
#include "celeb_plan.h"
#include "celeb_soccer.h"
#include "espn_parse.h"

namespace espn {

// Whether a basketball read's last play was a made three by this side.
// A play's value is 3 only for a made three (the parser makes a miss 0), and
// its team says whose play it was; score_log.h reads the same pair. Only a document
// with no scoreValue falls back to the words, and then a make only: ESPN
// writes "misses 26-foot three point jumper" and "missed Three Point Jumper"
// with the same words as a make.
inline bool celeb_three_play(const GameSnapshot &cur, bool ours) {
  const uint32_t side = ours ? cur.team_id : cur.opp_id;
  if (cur.play_team != 0 && cur.play_team != side)
    return false;
  if (cur.play_value > 0)
    return cur.play_value == 3;
  auto has = celeb_has_word;
  const bool three = has(cur.last_play, "three point") || has(cur.last_play, "three-point") ||
                     has(cur.last_play, "3-pt") || has(cur.play_type, "three point") ||
                     has(cur.play_type, "three-point");
  const bool made = (has(cur.last_play, "make") || has(cur.last_play, "made")) && !has(cur.last_play, "miss");
  return three && made;
}

// Who won, the way each sport's splash decides it: more points, or in soccer
// a shootout (shootout_decides). Above 0 the board's own side, below 0 the
// other one, 0 level.
inline int celeb_margin(const GameSnapshot &cur) {
#if SOCCER_TWO_LEGS()
  if (tie_decides(cur))
    return cur.soc.through;
#endif
  if (shootout_decides(cur))
    return cur.soc.team_shootout - cur.soc.opp_shootout;
  return cur.team_score - cur.opp_score;
}
inline bool celeb_team_won(const GameSnapshot &cur) { return celeb_margin(cur) > 0; }

// Whether decide_splash's answer is a win.
inline bool splash_wins(const Splash &splash) { return splash.text.find("WINS") != std::string::npos; }

// The win's second line: the winner's points first, and a shootout in
// brackets after the score, "1-1 (4-3)", or "1-2 (4-3)" after a second leg.
inline std::string celeb_final_line(const GameSnapshot &cur, bool team_won) {
  int a = team_won ? cur.team_score : cur.opp_score, b = team_won ? cur.opp_score : cur.team_score;
#if SOCCER_TWO_LEGS()
  // A second leg's win is the tie's: "AGG 7-5", or "3-3 (5-4)" on penalties.
  if (tie_decides(cur)) {
    a = team_won ? cur.soc.team_total : cur.soc.opp_total;
    b = team_won ? cur.soc.opp_total : cur.soc.team_total;
    if (!shootout_decides(cur))
      return "AGG " + std::to_string(a) + "-" + std::to_string(b);
  }
#endif
  std::string line = std::to_string(a) + "-" + std::to_string(b);
  if (shootout_decides(cur)) {
    int sa = team_won ? cur.soc.team_shootout : cur.soc.opp_shootout;
    int sb = team_won ? cur.soc.opp_shootout : cur.soc.team_shootout;
    line += " (" + std::to_string(sa) + "-" + std::to_string(sb) + ")";
  }
  return line;
}

// The celebration for this poll. splash is decide_splash's answer for it,
// which already knows about Opponent scores too and the neutral modes; the
// one score decide_splash stays quiet on, a basketball basket, is read here:
// a three-point shot (the last play says so) that is the only change in the
// read. Opponent scores (not neutral) are always MUTED when they show at all,
// and opp_splashes is the Opponent scores too switch, which the other side's
// three obeys as its other scores do.
//
// big_plays is the Big plays switch: on Full, each sport's own big plays
// (celeb_<sport>.h) come first and take over the splash they land on. Off,
// every score and win keeps its show and only the big plays go.
inline CelebPlan decide_celebration(const GameSnapshot &prev, const GameSnapshot &cur, const Splash &splash,
                                    CelebLevel level, bool neutral, bool opp_splashes = true,
                                    bool big_plays = true) {
  CelebPlan none;
  if (level == CelebLevel::OFF)
    return none;
  const bool same = celeb_same_game(prev, cur);
  const int delta = same ? cur.team_score - prev.team_score : 0;
  const int odelta = same ? cur.opp_score - prev.opp_score : 0;
  const bool live = same && prev.state == GameState::IN && cur.state == GameState::IN;

  if (level == CelebLevel::FULL && big_plays && live) {
    CelebPlan big;
    switch (cur.sport) {
      case Sport::BASEBALL:
        big = big_play_baseball(prev, cur, splash, neutral, opp_splashes);
        break;
      case Sport::BASKETBALL:
        big = big_play_basketball(prev, cur, splash, neutral, opp_splashes);
        break;
      case Sport::FOOTBALL:
        big = big_play_football(prev, cur, splash, neutral, opp_splashes);
        break;
      case Sport::HOCKEY:
        big = big_play_hockey(prev, cur, splash, neutral, opp_splashes);
        break;
      case Sport::SOCCER:
        big = big_play_soccer(prev, cur, splash, neutral, opp_splashes);
        break;
      default:
        break;
    }
    if (big.kind != CelebKind::NONE)
      return big;
  }

  if (splash.text.empty()) {
    // Basketball's three. decide_splash leaves baskets alone; Full celebrates
    // a three-point shot read on its own for our side (either side when neutral).
    if (level != CelebLevel::FULL || !live || cur.sport != Sport::BASKETBALL)
      return none;
    bool ours = delta == 3 && odelta == 0;
    bool theirs = neutral && opp_splashes && odelta == 3 && delta == 0;
    if (!ours && !theirs)
      return none;
    // The three points have to be the last play, a made three by that side:
    // an and-one or a two plus a free throw ending on a missed three is not.
    if (!celeb_three_play(cur, ours))
      return none;
    CelebPlan p;
    p.kind = CelebKind::THREE;
    p.color = celeb_bright(parse_color(ours ? cur.team_color : cur.opp_color));
    p.alt = celeb_alt_for(p.color);
    p.text = neutral ? (ours ? cur.team_abbr : cur.opp_abbr) + " THREE!" : "THREE!";
    p.duration_ms = kCelebThreeMs;
    return p;
  }

  const bool win = splash_wins(splash);
  // Whose splash: a win is the winner's (the shootout decides a level soccer
  // final, as soccer_splash does); a score is the side whose points moved
  // (both can move in one read; the splash picked ours).
  bool ours;
  if (win)
    ours = celeb_team_won(cur);
  else
    ours = delta > 0 || odelta <= 0;
  CelebPlan p;
  p.text = splash.text;
  p.color = celeb_bright(splash.color);
  p.alt = celeb_alt_for(p.color);
  // A splash that is not a score (UPSET ALERT) gets the plain flash, never a
  // score's show, whatever moved in the same read.
  if (!win && splash.text.find("UPSET") != std::string::npos) {
    p.kind = CelebKind::FLASH;
    p.duration_ms = kCelebFlashMs;
    return p;
  }

  // The CFP title game or the Super Bowl, for the winner's fans: they're
  // champions, and the confetti falls in both of the team's colors. A panel
  // with neither team or both in its favorites (neutral) says who won.
  if (win && ours && !neutral && cur.sport == Sport::FOOTBALL && tourney_title_named(cur.game_name) != 0) {
    p.text = "CHAMPIONS!";
    if (cur.team_alt != 0 && cur.team_alt != splash.color)
      p.alt = celeb_bright(cur.team_alt);
  }

  if (!ours && !neutral) {
    p.kind = CelebKind::MUTED;
    p.color = celeb_dim(p.color);
    p.duration_ms = kCelebMutedMs;
    return p;
  }
  if (level == CelebLevel::SUBTLE) {
    p.kind = CelebKind::FLASH;
    p.duration_ms = kCelebFlashMs;
    return p;
  }
  if (win) {
    p.kind = CelebKind::WIN;
    p.line2 = celeb_final_line(cur, ours);
    p.duration_ms = kCelebWinMs;
    return p;
  }
  const int pts = football_points(cur, ours ? delta : odelta);
  switch (cur.sport) {
    case Sport::FOOTBALL:
      if (pts >= 6 && pts <= 8) {
        p.kind = CelebKind::TOUCHDOWN;
        p.duration_ms = kCelebTouchdownMs;
      } else {
        p.kind = CelebKind::WAVE;
        p.duration_ms = kCelebWaveMs;
      }
      return p;
    case Sport::BASEBALL:
      if (splash.text.find("HOME RUN") != std::string::npos) {
        p.kind = CelebKind::HOME_RUN;
        p.duration_ms = kCelebHomeRunMs;
      } else {
        p.kind = CelebKind::WAVE;
        p.duration_ms = kCelebWaveMs;
      }
      return p;
    case Sport::SOCCER:
      p.kind = CelebKind::GOAL_NET;
      p.duration_ms = kCelebGoalMs;
      return p;
    case Sport::HOCKEY:
      p.kind = CelebKind::GOAL_LAMP;
      p.duration_ms = kCelebGoalMs;
      return p;
    case Sport::VOLLEYBALL:  // a set
      p.kind = CelebKind::WAVE;
      p.duration_ms = kCelebWaveMs;
      return p;
#if SPORT_LACROSSE()
    case Sport::LACROSSE:
      p.kind = CelebKind::LAX_GOAL;
      p.duration_ms = kCelebLaxGoalMs;
      return p;
#endif
    case Sport::BASKETBALL:
    default:
      // Nothing but the win splashes here; a stray text gets the flash.
      p.kind = CelebKind::FLASH;
      p.duration_ms = kCelebFlashMs;
      return p;
  }
}

// The win screen of a final that isn't the board's game, one of two or four
// on the screen: the winner's name, whichever side it is. NONE for a tie, a
// game that was called off, or Celebrations off.
inline CelebPlan win_celebration(const GameSnapshot &g, CelebLevel level) {
  const int margin = celeb_margin(g);
  if (!g.valid || g.state != GameState::POST || !g.completed || margin == 0)
    return CelebPlan{};
  const Splash splash{(margin > 0 ? g.team_abbr : g.opp_abbr) + " WINS!",
                      parse_color(margin > 0 ? g.team_color : g.opp_color)};
  return decide_celebration(g, g, splash, level, true);
}

// A score that drops out of a read and comes back is one the board has
// celebrated already. Seen on a live game (PHI at BUF, 10/21/2026): 1-0 for
// two minutes, one read of 0-0 with the clock still moving on, then 1-0, and
// the goal played twice. So the hold goes by the score, not by how old the
// read looks. A lower score, or a final gone back to live, that stays this
// long is a real correction, as in score_log.h and ha_events.h.
constexpr uint32_t kCelebBackHoldMs = 90 * 1000;

// Call read() once for each read of the board's game, before decide_splash
// compares prev with cur. When what was taken back is there again, it puts it
// back on prev too, so the pair shows only what is new: 7-0, 0-0, 10-0 is a
// field goal. Main loop only.
struct CelebScoreHold {
  struct Held {
    int was{-1};  // what was taken back, -1 for nothing
    uint32_t since{0};
    // The value prev should have for this read.
    int read(int prev, int cur, uint32_t now) {
      if (this->was >= 0) {
        if (cur >= this->was) {
          prev = this->was;
          this->was = -1;
          return prev;
        }
        // A new score under the old one (a touchdown taken off, then the
        // field goal), or lower for long enough: the correction is real.
        if (cur > prev || now - this->since >= kCelebBackHoldMs)
          this->was = -1;
      }
      if (this->was < 0 && cur < prev) {
        this->was = prev;
        this->since = now;
      }
      return prev;
    }
  };
  Held team, opp, over;

  void read(GameSnapshot &prev, GameSnapshot &cur, uint32_t now) {
    read_try(prev, cur);
    if (!celeb_same_game(prev, cur) || prev.team_id != cur.team_id) {
      *this = CelebScoreHold{};
      return;
    }
    const bool team_back = this->team.was >= 0 && cur.team_score == this->team.was;
    const bool opp_back = this->opp.was >= 0 && cur.opp_score == this->opp.was;
    prev.team_score = this->team.read(prev.team_score, cur.team_score, now);
    prev.opp_score = this->opp.read(prev.opp_score, cur.opp_score, now);
    // Hockey's hat trick goes by the scorer's count, which came back with the goal.
    if (team_back)
      prev.nhl.team_scorer_count = 0;
    if (opp_back)
      prev.nhl.opp_scorer_count = 0;
    auto is_over = [](const GameSnapshot &g) { return g.state == GameState::POST && g.completed ? 1 : 0; };
    if (this->over.read(is_over(prev), is_over(cur), now) == 1)
      prev.state = GameState::POST;
  }
};

// The three and the big plays are read from the scores and the last play,
// not from a poll's arrival, and the component redraws the board for many
// reasons between polls (a failed poll's back-off, a setting change, a card
// coming or going). This remembers the read one was shown for, so the same
// (game, scores, last play) never shows twice; a stale ESPN read that steps
// back and forward again is the same read and stays quiet too. With ESPN's
// play id the key is the play itself, so rewriting its words ("...
// Touchback.", then "** Injury Update") doesn't show it again; one
// interception played four times in 90 seconds on 11/12 before this.
// Without an id, the play's words are in the key for the plays that score
// nothing (a sack): a new one at the same score is a new play. And in case
// ESPN ever gives a rewritten play a new id, the same turnover doesn't show
// twice within kTurnoverGapMs for a game (two of a kind that close is all
// but unheard of; two sacks in a row are not, so sacks don't count).
// Soccer's reads have neither a play id nor a last play, so the newest goal
// stands in for them: a winner at 90'+4' after VAR took off the one at 87'
// is a new goal at the same score.
struct CelebLatch {
  static constexpr uint32_t kTurnoverGapMs = 90 * 1000;
  std::string event, play;
  int team{-1}, opp{-1};
  int64_t id{0};
  CelebKind turnover{CelebKind::NONE};
  uint32_t turnover_ms{0};
  // True the first time this read of this game asks; false after that.
  bool take(const GameSnapshot &cur) { return this->take(cur, CelebKind::NONE, 0); }
  bool take(const GameSnapshot &cur, CelebKind kind, uint32_t now) {
    const bool same_game = cur.event_id == event;
    const std::string words = play_words(cur);
    if (same_game && (cur.play_id != 0 ? cur.play_id == id
                                        : cur.team_score == team && cur.opp_score == opp && words == play))
      return false;
    const bool is_turnover =
        kind == CelebKind::INTERCEPTION || kind == CelebKind::PICK_SIX || kind == CelebKind::FUMBLE;
    if (same_game && is_turnover && kind == turnover && now - turnover_ms < kTurnoverGapMs)
      return false;
    event = cur.event_id;
    team = cur.team_score;
    opp = cur.opp_score;
    play = words;
    id = cur.play_id;
    if (is_turnover) {
      turnover = kind;
      turnover_ms = now;
    }
    return true;
  }
  static std::string play_words(const GameSnapshot &cur) {
    if (cur.sport != Sport::SOCCER || cur.soc.goals.empty())
      return cur.last_play;
    const SoccerGoal &g = cur.soc.goals.back();
    return g.clock + " " + g.name;
  }
};
// Which kinds the latch guards: the ones read from a play, not a splash.
inline bool celeb_latched(CelebKind k) { return k == CelebKind::THREE || celeb_is_art(k); }

// Where the words go, so the animation leaves them room. The page uses the
// same answer for its label; the host renderer for its own text.
struct CelebTextPlace {
  int y;         // top of the first line
  int font;      // 24, 16, 12 or 8: the Spleen size
  int line2_y;   // top of the second part (the win's score), -1 when none
};

// A screen two modules tall (128x128): the celebration fills all of it, and
// the words get bigger letters and lines of their own (celeb_label).
inline bool celeb_tall(int w, int h) { return w >= 128 && h >= 128; }

// lines and lines2 are how many lines the words and the second part take
// (celeb_label counts them). font is the size celeb_label picked for a tall
// screen; the others have one size each.
inline CelebTextPlace celeb_text_place(CelebKind kind, int w, int h, int font = 24, int lines = 1, int lines2 = 0) {
  if (celeb_tall(w, h)) {
    // Spleen's line height equals its size; the label adds 2 between lines.
    const int lh = font, block = (lines + lines2) * (lh + 2) - 2;
    CelebTextPlace t{(h - block) / 2, font, -1};
    switch (kind) {
      case CelebKind::TOUCHDOWN:
        t.y = (h - 22 - block) / 2;  // in the middle of the sky over the goalposts (22 rows)
        break;
      case CelebKind::HOME_RUN:
        t.y = (h * 7 / 16 - block) / 2;  // over the top of the ball's flight
        break;
      case CelebKind::THREE:
        t.y = h - block - 14;  // the ball flies over it to the hoop
        break;
#if SPORT_LACROSSE()
      case CelebKind::LAX_GOAL:
        t.y = (h * 5 / 16 - block) / 2;  // over the goal
        break;
#endif
      default:
        if (celeb_is_art(kind))
          t.y = h + 4;  // the art draws its own title; the words sit off the board
        break;
    }
    if (lines2 > 0 && !celeb_is_art(kind))
      t.line2_y = t.y + lines * (lh + 2);
    return t;
  }
  const bool wide = w >= 128;
  CelebTextPlace t{0, wide ? 16 : 12, -1};
  const int lh = t.font;  // Spleen's line height equals its size
  const int block = lines * (lh + 2) - 2;  // the label adds 2 between lines
  switch (kind) {
    case CelebKind::WIN:
      t.y = h / 2 - lh - 1;
      t.line2_y = h / 2 + 1;
      break;
    case CelebKind::TOUCHDOWN:
      t.y = wide ? 10 : 8;  // the goalposts stand under it
      break;
    case CelebKind::HOME_RUN:
      t.y = wide ? 4 : 2;  // the ball peaks under it and leaves high on the right
      break;
    case CelebKind::THREE:
      // The ball flies over it to the hoop. Two lines keep 4 rows under them.
      t.y = h - block - (wide ? 14 : lines > 1 ? 4 : 10);
      break;
#if SPORT_LACROSSE()
    case CelebKind::LAX_GOAL:
      t.y = wide ? 2 : 5;  // over the goal
      break;
#endif
    default:
      if (celeb_is_art(kind)) {
        t.y = h + 4;  // the art draws its own title; the words sit off the board
        t.line2_y = -1;
        break;
      }
      t.y = (h - block) / 2;
      break;
  }
  return t;
}

namespace detail {
// Letters in s: UTF-8 lead bytes, so an accented letter counts once.
inline int celeb_letters(const std::string &s, size_t from = 0, size_t to = std::string::npos) {
  int n = 0;
  for (size_t i = from; i < s.size() && i < to; i++)
    n += ((uint8_t) s[i] & 0xC0) != 0x80;
  return n;
}
// The longest word in s, in letters.
inline int celeb_longest_word(const std::string &s) {
  int most = 0;
  size_t i = 0;
  while (i < s.size()) {
    size_t sp = s.find(' ', i);
    size_t e = sp == std::string::npos ? s.size() : sp;
    int n = celeb_letters(s, i, e);
    most = n > most ? n : most;
    i = e + 1;
  }
  return most;
}
// s broken at spaces into lines of at most per letters, onto out; returns
// how many lines. A word longer than a line keeps a line to itself.
inline int celeb_break(const std::string &s, int per, std::string &out) {
  int lines = 0, used = 0;
  size_t i = 0;
  while (i < s.size()) {
    size_t sp = s.find(' ', i);
    size_t e = sp == std::string::npos ? s.size() : sp;
    const int n = celeb_letters(s, i, e);
    if (e > i) {
      if (lines > 0 && used + 1 + n <= per) {
        out += ' ';
        used += 1 + n;
      } else {
        if (lines > 0)
          out += '\n';
        lines++;
        used = n;
      }
      out.append(s, i, e - i);
    }
    i = e + 1;
  }
  return lines;
}

// The glyphs spleen_24 carries (gameday-common.yaml lists the same ones):
// upper case, digits and the marks in a celebration's words and score, as
// ESPN abbreviations ("TA&M", "M-OH") and the fixed words use them. Text
// with any other letter takes 8x16, which has every panel glyph.
inline constexpr const char *kCelebBigGlyphs = " !&'()+-.0123456789:?ABCDEFGHIJKLMNOPQRSTUVWXYZ";
inline bool celeb_big_glyphs(const std::string &s) {
  for (char c : s)
    if (c == '\0' || !std::strchr(kCelebBigGlyphs, c))
      return false;
  return true;
}
}  // namespace detail

// The label's words and where they go. On a tall screen the words and the
// second part are broken into lines here, in Spleen 12x24 when every word
// fits the width and 8x16 when one doesn't ("INTERCEPTION!" is 13 letters,
// and 12x24 fits 10 across 128) or has a letter 12x24 doesn't carry;
// elsewhere the label wraps them itself.
struct CelebLabel {
  std::string words;  // "\n" between lines
  CelebTextPlace place;
};
inline CelebLabel celeb_label(CelebKind kind, const std::string &text, const std::string &line2, int w, int h) {
  CelebLabel l;
  if (!celeb_tall(w, h)) {
    l.words = line2.empty() ? text : text + "\n" + line2;
    // One size of letters, half as wide as they are tall: the label breaks
    // words that don't fit a line itself, so only their place needs the count.
    std::string broken;
    const int font = w >= 128 ? 16 : 12;
    const int lines = detail::celeb_break(text, w / (font / 2), broken);
    l.place = celeb_text_place(kind, w, h, font, lines > 0 ? lines : 1);
    return l;
  }
  const int longest = std::max(detail::celeb_longest_word(text), detail::celeb_longest_word(line2));
  const bool big = longest * 12 <= w && detail::celeb_big_glyphs(text) && detail::celeb_big_glyphs(line2);
  const int font = big ? 24 : 16;
  const int per = w / (font / 2);  // Spleen is half as wide as it is tall
  const int lines = detail::celeb_break(text, per, l.words);
  int lines2 = 0;
  if (!line2.empty()) {
    l.words += '\n';
    lines2 = detail::celeb_break(line2, per, l.words);
  }
  l.place = celeb_text_place(kind, w, h, font, lines > 0 ? lines : 1, lines2);
  return l;
}

}  // namespace espn
