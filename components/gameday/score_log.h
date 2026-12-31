// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The scoring log for the halftime and final tickers: each score the panel
// saw, as it went by, "Q1 7:12 Lamb 12 yd pass, DAL 7-0". ESPN's event
// document carries only the last play, so a score is caught from the change
// in the score between two reads, and described from the last play when
// that play is the score. A read that missed the play still logs the score
// ("Q2 DAL TD, DAL 14-7"). Basketball (every basket scores) and soccer (the
// ticker already lists the goals) keep no log. Pure, for the host tests.

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "best_game.h"
#include "espn_parse.h"
#include "line_score.h"
#include "psram.h"

namespace espn {

namespace detail {

// "J. Grier" -> "Grier", "O. Mabson II" -> "Mabson II", "G.Kittle" -> "Kittle"
inline std::string last_name(const std::string &short_name) {
  size_t dot = short_name.find('.');
  std::string out = short_name;
  if (dot != std::string::npos && dot <= 2)
    out = short_name.substr(dot + 1);
  size_t start = out.find_first_not_of(' ');
  return start == std::string::npos ? "" : ascii_fold(out.substr(start));
}

// The receiver of a pass, from ESPN's play text: "B.Purdy pass short left to
// G.Kittle for 11 yards" or "#17 J.Kohl pass complete short right to #4
// J.Resar caught at ...". "" when the text has no "pass ... to".
inline std::string pass_target(const std::string &text) {
  size_t pass = text.find(" pass ");
  if (pass == std::string::npos)
    return "";
  size_t to = text.find(" to ", pass);
  if (to == std::string::npos)
    return "";
  size_t at = to + 4;
  if (at < text.size() && text[at] == '#') {
    at = text.find(' ', at);
    if (at == std::string::npos)
      return "";
    at++;
  }
  size_t end = text.find_first_of(" ,", at);
  std::string name = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
  // A "to the MNE00" yard line is not a name
  if (name.empty() || name == "the")
    return "";
  return last_name(name);
}

inline bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }

// Who ran a kick back and how far, "Davis 61 yd ", from ESPN's play text
// "Jordan Davis 61 Yd Return of Blocked Field Goal". "" for any other wording.
inline std::string returner(const std::string &text) {
  size_t yd = text.find(" Yd Return of ");
  if (yd == std::string::npos || yd == 0)
    return "";
  size_t first = text.find(' ');
  size_t yards = text.rfind(' ', yd - 1);
  if (yards == std::string::npos || first == yards)
    return "";
  return ascii_fold(text.substr(first + 1, yd - first - 1)) + " yd ";
}

// "Grier 28 yd run", "Kittle 11 yd pass", "Spetic 48 yd FG", "Safety",
// "Davis 61 yd blocked FG return", or "" when the last play does not say how
// the points came.
inline std::string football_score_play(const GameSnapshot &g) {
  const std::string &t = g.play_type;
  std::string who = last_name(g.play_athlete);
  std::string kind;
  if (has(t, "Field Goal") && g.play_value >= 6) {
    // Blocked, or short, and run back for a touchdown. The name comes from the
    // text alone, because play_athlete may be the kicker.
    return returner(g.last_play) + (has(t, "Blocked") ? "blocked FG return" : "missed FG return");
  } else if (has(t, "Field Goal")) {
    kind = "FG";
  } else if (has(t, "Safety")) {
    return "Safety";
  } else if (has(t, "Touchdown")) {
    if (has(t, "Passing")) {
      std::string to = pass_target(g.last_play);
      if (!to.empty())
        who = to;
      kind = "pass";
    } else if (has(t, "Rushing")) {
      kind = "run";
    } else if (has(t, "Interception")) {
      kind = "INT return";
    } else if (has(t, "Fumble")) {
      kind = "fumble return";
    } else if (has(t, "Punt")) {
      kind = "punt return";
    } else if (has(t, "Kickoff")) {
      kind = "kickoff return";
    } else {
      kind = "TD";
    }
  } else {
    return "";
  }
  if (who.empty())
    return kind == "FG" ? "FG" : "TD";
  if (g.play_yards > 0 && kind != "TD")
    return who + " " + std::to_string(g.play_yards) + " yd " + kind;
  return who + " " + kind;
}

// Whether two points on their own came from a two-point play and not a
// safety. From the third overtime on, college teams only trade two-point
// plays. Before that it takes a last play that is this score (play_is_it) and
// that ESPN calls no safety, in its type or its text ("... SAFETY."): the
// other side's try run back.
inline bool football_two_point(const GameSnapshot &g, bool play_is_it) {
  if (g.period >= 7)
    return true;
  return play_is_it && g.play_value == 2 && !g.play_type.empty() && !has(g.play_type, "Safety") &&
         !has(g.last_play, "SAFETY") && !has(g.last_play, "Safety") && !has(g.last_play, "safety");
}

// "Mesa Jr. homered to right center, Caminero scored": ESPN's play text
// without the distance in brackets or the closing full stop, at most 60
// characters.
inline std::string baseball_score_play(const GameSnapshot &g) {
  std::string out;
  int depth = 0;
  for (char c : g.last_play) {
    if (c == '(') {
      depth++;
      continue;
    }
    if (c == ')') {
      depth = std::max(0, depth - 1);
      continue;
    }
    if (depth > 0)
      continue;
    if (c == ' ' && (out.empty() || out.back() == ' '))
      continue;
    out += c;
  }
  // "right center , Caminero" after the brackets came out
  std::string tidy;
  for (size_t i = 0; i < out.size(); i++) {
    if (out[i] == ' ' && i + 1 < out.size() && (out[i + 1] == ',' || out[i + 1] == '.'))
      continue;
    tidy += out[i];
  }
  while (!tidy.empty() && (tidy.back() == '.' || tidy.back() == ' '))
    tidy.pop_back();
  tidy = ascii_fold(tidy);
  if (tidy.size() > 60)
    tidy = tidy.substr(0, 57) + "...";
  return tidy;
}

// "Q1", "OT", "2OT"; hockey "P1", "OT", "SO"; baseball "T6", "B6".
inline std::string score_period(const GameSnapshot &g) {
  int p = g.period;
  if (g.sport == Sport::BASEBALL) {
    // ESPN moves to "Mid 6th" as the third out is made; a run in that read
    // came in the top half.
    bool bottom = g.short_detail.rfind("Bot", 0) == 0 || g.short_detail.rfind("End", 0) == 0;
    return (bottom ? "B" : "T") + std::to_string(p);
  }
  uint8_t reg = g.sport == Sport::HOCKEY ? 3 : 4;
  if (p >= 1 && p <= reg)
    return (g.sport == Sport::HOCKEY ? "P" : "Q") + std::to_string(p);
  if (p == reg + 1)
    return "OT";
  if (g.sport == Sport::HOCKEY && !hockey_overtimes(g.nhl) && p == 5)
    return "SO";
  if (p > reg)
    return std::to_string(p - reg) + "OT";
  return "";
}

// How far the game was at this read, only for comparing two reads of one game:
// the period with the clock's seconds gone, or baseball's half inning and
// outs. A final is past them all. A read with no clock or outs is as early in
// its period as it can be, or with `latest` as late, so it proves nothing.
inline bool is_final(const GameSnapshot &g) { return g.state == GameState::POST && g.completed; }
inline uint32_t game_point(const GameSnapshot &g, bool latest = false) {
  constexpr uint32_t kPart = 1u << 14;  // more than a period's seconds, or a half inning's outs
  if (is_final(g))
    return UINT32_MAX;
  const uint32_t period = (uint32_t) std::clamp(g.period, 0, 1000) * kPart;
  if (g.sport == Sport::BASEBALL) {
    uint32_t half = 0;  // "Top 6th", "Mid 6th", "Bot 6th", "End 6th"
    switch (g.short_detail.empty() ? 'T' : g.short_detail[0]) {
      case 'M': half = 1; break;
      case 'B': half = 2; break;
      case 'E': half = 3; break;
      default: break;
    }
    return period + half * 8 + (uint32_t) (g.mlb.outs < 0 && latest ? 3 : std::clamp<int>(g.mlb.outs, 0, 3));
  }
  if (at_halftime(g))
    return period + kPart;
  const int left = clock_seconds(g.display_clock);
  return left < 0 && !latest ? period : period + kPart - 1 - (uint32_t) std::clamp<int>(left, 0, kPart - 1);
}

}  // namespace detail

// A lower score is usually an old copy of the document from ESPN's cache;
// counting from it would log the next read's score a second time. One is
// believed, a score taken off on review, when new reads still have it this
// long after the first and the game has gone on past the score. An old copy
// never gets past it, however long ESPN sends it.
constexpr uint32_t kScoreBackHoldMs = 90 * 1000;

class ScoreLog {
 public:
  // Takes one read of the board's game. A read repeats on every redraw, with
  // the same read_no; only a change in the score adds a line. The first read
  // of a game logs nothing: the panel just picked it up and did not see the
  // scores before. now_ms is millis(), for how long a lower score has held.
  void update(const GameSnapshot &cur, uint32_t now_ms = 0) {
    if (!cur.valid || cur.event_id.empty() || cur.sport == Sport::BASKETBALL || cur.sport == Sport::SOCCER ||
        cur.sport == Sport::VOLLEYBALL || is_lacrosse(cur.sport))
      return;
    if (cur.state != GameState::IN && cur.state != GameState::POST)
      return;
    Game *g = this->find_(cur.event_id);
    if (g == nullptr) {
      // A final read for the first time (the finals rotation, a game that
      // ended before the panel started) has no log to keep.
      if (cur.state != GameState::IN)
        return;
      auto fresh = std::make_unique<Game>();
      fresh->event_id = cur.event_id;
      fresh->now = std::make_unique<Board>();
      fresh->now->team_abbr = cur.team_abbr;
      fresh->now->team_score = cur.team_score;
      fresh->now->opp_score = cur.opp_score;
      fresh->now->rise = detail::game_point(cur, true);
      fresh->now->play = cur.play_id;
      fresh->last_read = cur.read_no;
      std::rotate(this->games_.begin(), this->games_.begin() + 1, this->games_.end());
      this->games_.back() = std::move(fresh);
      return;
    }
    const bool new_read = cur.read_no == 0 || cur.read_no != g->last_read;
    g->last_read = cur.read_no;
    if (!lower_(*g->now, cur)) {
      if (g->before_off(cur))
        return;
      if (g->back != nullptr) {
        if (older_(*g->back, cur))
          return;  // the score that came off, from before what was logged since
        if (scored_again_(*g, cur))
          g->now = std::move(g->back);
      }
      g->back.reset();
      take_(*g->now, cur);
      return;
    }
    if (older_(*g->now, cur))
      return;  // from before the score: an old copy
    const bool final = detail::is_final(cur);
    if (new_read) {
      if (g->back == nullptr) {
        g->back_since = now_ms;
        // Allocated here, not kept from setup: a game rarely has a lower
        // score, and this runs once for each one, not on every redraw.
        g->back = std::make_unique<Board>(*g->now);
      }
      // Older than what was logged since the score came off
      if (older_(*g->back, cur))
        return;
      take_(*g->back, cur);
    } else if (!final) {
      return;  // a redraw is no second read; a final needs none, it can't be an old copy
    }
    if (g->back == nullptr || now_ms - g->back_since < kScoreBackHoldMs ||
        !(final || detail::game_point(cur) > g->now->rise))
      return;
    g->now = std::move(g->back);
    g->off_point = detail::game_point(cur);
    g->off_play = cur.play_id;
  }

  // The game's lines, oldest first: "Q1 7:12 Lamb 12 yd pass, DAL 7-0". A
  // goal whose score at the time isn't known (add_goals_) has none: "P2 DAL goal".
  std::vector<std::string> lines(const std::string &event_id) const {
    std::vector<std::string> out;
    for (const auto &g : this->games_) {
      if (g == nullptr || g->event_id != event_id)
        continue;
      for (const auto &e : g->now->entries) {
        out.push_back(e.what);
        if (e.unsure)
          continue;
        char score[28];
        snprintf(score, sizeof(score), " %d-%d", e.score, e.other);
        out.back().append(", ").append(e.abbr).append(score);
      }
    }
    return out;
  }

  static constexpr size_t kLines = 12;  // a game's lines kept, the latest
  static constexpr size_t kGames = 2;   // the board's game and the one before it

 private:
  struct Entry {
    std::string what;  // "Q1 7:12 Lamb 12 yd pass"
    std::string abbr;  // the side that scored
    int score{0}, other{0};
    int16_t points{0};    // what this line put on the side's score, the try included
    bool try_due{false};  // football: a touchdown whose extra point or two-point try is still to come
    bool unsure{false};   // hockey: other isn't known for this goal, so the line has no score
    uint32_t at{0};       // and the touchdown's detail::game_point, to tell when the try is past
  };
  struct Board {
    std::string team_abbr;  // the side team_score is
    int team_score{0}, opp_score{0};
    uint32_t rise{0};  // detail::game_point of the read that last raised a score
    int64_t play{0};   // and its last play, ESPN's id
    PsVector<Entry> entries;
  };
  struct Game {
    std::string event_id;
    std::unique_ptr<Board> now;  // the list, never null
    uint32_t last_read{0};  // its read_no
    // Reads have a lower score than ours, not believed yet: the list if they
    // are right, kept up with them, and now_ms of the first of them.
    std::unique_ptr<Board> back;
    uint32_t back_since{0};
    // Where the game was when a score was last taken off for good: its
    // detail::game_point, 0 for never, and last play. An old copy with that
    // score is from before it.
    uint32_t off_point{0};
    int64_t off_play{0};
    // A later football play isn't one, even with time put back (older_)
    bool before_off(const GameSnapshot &cur) const {
      return detail::game_point(cur) < this->off_point &&
             !(cur.sport == Sport::FOOTBALL && this->off_play > 0 && cur.play_id > this->off_play);
    }
  };

  Game *find_(const std::string &event_id) {
    for (size_t i = 0; i < this->games_.size(); i++) {
      if (this->games_[i] == nullptr || this->games_[i]->event_id != event_id)
        continue;
      std::rotate(this->games_.begin() + i, this->games_.begin() + i + 1, this->games_.end());
      return this->games_.back().get();
    }
    return nullptr;
  }

  // The scores as cur's sides have them: the same game read from the other
  // side (two favorites playing each other) keeps its scores straight.
  static std::pair<int, int> scores_(const Board &g, const GameSnapshot &cur) {
    return g.team_abbr == cur.team_abbr ? std::make_pair(g.team_score, g.opp_score)
                                        : std::make_pair(g.opp_score, g.team_score);
  }
  static bool lower_(const Board &g, const GameSnapshot &cur) {
    const auto [team, opp] = scores_(g, cur);
    return cur.team_score < team || cur.opp_score < opp;
  }

  // From before the last score on this list. The score's own play isn't, nor
  // in football a later one, even with time put back: its play ids run in
  // order, but for college's negative ones.
  static bool older_(const Board &g, const GameSnapshot &cur) {
    return detail::game_point(cur) < g.rise &&
           !(cur.sport == Sport::FOOTBALL && g.play != 0 &&
             (cur.play_id == g.play || (g.play > 0 && cur.play_id > g.play)));
  }

  // The score is back where it was, or past it, by a play of its own: a touchdown taken
  // off and another on the next snap. After an old copy the last play is the
  // one that was logged, one that didn't score, or the other side's score since.
  static bool scored_again_(const Game &g, const GameSnapshot &cur) {
    const auto [team, opp] = scores_(*g.back, cur);
    const bool ours = cur.team_score > team;
    if (ours == (cur.opp_score > opp))
      return false;  // one play scores for one side
    if (cur.play_id == g.back->play && !g.back->entries.empty() &&
        g.back->entries.back().abbr != (ours ? cur.team_abbr : cur.opp_abbr))
      return false;
    if (cur.play_team != 0 && cur.play_team == (ours ? cur.opp_id : cur.team_id))
      return false;
    const auto total = [](const auto &s) { return (int64_t) s.team_score + s.opp_score; };
    const int64_t up = total(cur) - total(*g.back);
    return total(cur) >= total(*g.now) && cur.play_id != 0 && cur.play_id != g.now->play && up > 0 &&
           up <= cur.play_value;
  }

  // Brings a list to this read's score: lines above it go, new points get theirs.
  static void take_(Board &g, const GameSnapshot &cur) {
    auto [was_team, was_opp] = scores_(g, cur);
    if (cur.team_score < was_team)
      was_team = take_back_(g, cur, cur.team_abbr, cur.team_score);
    if (cur.opp_score < was_opp)
      was_opp = take_back_(g, cur, cur.opp_abbr, cur.opp_score);
    const int team_from = was_team, opp_from = was_opp;
    const int64_t goals = (int64_t) cur.team_score - was_team + cur.opp_score - was_opp;
    if (cur.sport == Sport::HOCKEY && goals > 0 && goals <= (int) kLines) {
      add_goals_(g, cur, was_team, was_opp);
      was_team = cur.team_score;
      was_opp = cur.opp_score;
    }
    bool both = cur.team_score > was_team && cur.opp_score > was_opp;
    if (cur.team_score > was_team)
      add_(g, cur, true, cur.team_score - was_team, both);
    if (cur.opp_score > was_opp)
      add_(g, cur, false, cur.opp_score - was_opp, both);
    // The try comes with the clock stopped where the touchdown left it. A
    // read with the clock moved on is past it, so 1 or 2 points after that
    // (a safety the read missed) are a score of their own.
    if (cur.sport == Sport::FOOTBALL && !g.entries.empty()) {
      Entry &last = g.entries.back();
      const uint32_t at = detail::game_point(cur);
      if (last.try_due && at != last.at) {
        last.try_due = cur.play_id != 0 && cur.play_id == g.play;  // still on the touchdown: its clock was put right
        last.at = at;
      }
    }
    if (cur.team_score > team_from || cur.opp_score > opp_from) {
      g.rise = detail::game_point(cur, true);
      g.play = cur.play_id;
    }
    g.team_abbr = cur.team_abbr;
    g.team_score = cur.team_score;
    g.opp_score = cur.opp_score;
  }

  // A side's score went back to `score` for good. Its lines above that go. One
  // whose points partly stand (the extra point taken off a touchdown, one of
  // two runs) stays, with the score that's left; a touchdown needs its 6, so
  // with only 3 left it was overturned and a field goal came in the same
  // read. Returns the score to count the side's next points from.
  static int take_back_(Board &g, const GameSnapshot &cur, const std::string &abbr, int score) {
    for (size_t i = g.entries.size(); i-- > 0;) {
      Entry &e = g.entries[i];
      if (e.abbr != abbr || e.score <= score)
        continue;
      const int before = e.score - e.points, left = score - before;
      if (left >= (cur.sport == Sport::FOOTBALL ? 6 : 1)) {
        e.score = score;
        e.points = left;
        e.try_due = cur.sport == Sport::FOOTBALL && left == 6;  // the try may be taken again
        break;
      }
      g.entries.erase(g.entries.begin() + i);
      score = std::min(score, before);
    }
    return score;
  }

  // both: the two sides scored between reads, so the last play can only
  // describe one of them and describes neither.
  static void add_(Board &g, const GameSnapshot &cur, bool ours, int points, bool both) {
    const std::string &abbr = ours ? cur.team_abbr : cur.opp_abbr;
    int score = ours ? cur.team_score : cur.opp_score;
    int other = ours ? cur.opp_score : cur.team_score;
    uint32_t side_id = ours ? cur.team_id : cur.opp_id;
    // The last play is this score when it scored and, if ESPN says whose
    // play it was, it was this side's.
    bool play_is_it = !both && cur.play_value > 0 &&
                      (cur.play_team == 0 || cur.play_team == side_id ||
                       (cur.play_team != cur.team_id && cur.play_team != cur.opp_id));
    bool safety = play_is_it && detail::has(cur.play_type, "Safety");
    if (cur.sport == Sport::FOOTBALL && points >= 1 && points <= try_most(cur) && !safety && !g.entries.empty()) {
      // The try after a touchdown finishes that touchdown's line
      Entry &last = g.entries.back();
      if (last.try_due && last.abbr == abbr && last.other == other) {
        last.score = score;
        last.points += points;
        last.try_due = false;
        return;
      }
    }
    Entry e;
    e.abbr = abbr;
    e.score = score;
    e.other = other;
    e.points = points;
    std::string what;
    std::string clock;
    switch (cur.sport) {
      case Sport::FOOTBALL:
        if (play_is_it)
          what = detail::football_score_play(cur);
#if LEAGUE_UFL()
        // An overtime's last try can arrive with the final, so any state counts.
        if (what.empty() && cur.ufl && cur.period > 4)
          what = abbr + " try";
        else if (what.empty() && football_points(cur, points) == 3)
          what = abbr + " FG";
#endif
        if (what.empty())
          what = abbr + (points >= 6   ? " TD"
                         : points == 3 ? " FG"
                         : points != 2 ? " scores"
                         : detail::football_two_point(cur, play_is_it) ? " 2-pt play"
                                                                       : " safety");
        e.try_due = points == 6;
        e.at = detail::game_point(cur);
        clock = cur.display_clock;
        break;
      case Sport::BASEBALL:
        if (play_is_it)
          what = detail::baseball_score_play(cur);
        if (what.empty())
          what = abbr + " " + std::to_string(points) + (points == 1 ? " run" : " runs");
        break;
      default:
        what = abbr + " scores";
        break;
    }
    push_(g, std::move(e), detail::score_period(cur), clock, what);
  }

  // One read's hockey goals, a line each. Several can arrive together (a slow
  // read, a goal ESPN posts late). The latest is the shootout winner's, the
  // side ESPN's last play names, or the only side that scored; it gets the
  // read's clock and the scorer. With goals from both sides before it the
  // order isn't known, so only the last of those has a score.
  static void add_goals_(Board &g, const GameSnapshot &cur, int team, int opp) {
    const int ours = cur.team_score - team, theirs = cur.opp_score - opp;
    const std::string period = detail::score_period(cur);
    const bool so = period == "SO";
    const bool play = cur.play_value > 0;
    enum { NOBODY, OURS, THEIRS } last = NOBODY;
    if (ours == 0 || theirs == 0)
      last = ours > 0 ? OURS : THEIRS;
    else if (so && cur.team_score != cur.opp_score)
      last = cur.team_score > cur.opp_score ? OURS : THEIRS;
    else if (!so && play && cur.play_team != 0 && cur.play_team == cur.team_id)
      last = OURS;
    else if (!so && play && cur.play_team != 0 && cur.play_team == cur.opp_id)
      last = THEIRS;

    auto goal = [&](bool our, bool unsure, bool latest) {
      Entry e;
      e.abbr = our ? cur.team_abbr : cur.opp_abbr;
      e.score = our ? ++team : ++opp;
      e.other = our ? opp : team;
      e.points = 1;
      e.unsure = unsure;
      if (latest && so && e.score > e.other) {
        const std::string what = e.abbr + " wins shootout";
        push_(g, std::move(e), period, "", what);
        return;
      }
      std::string who;
      if (latest && play && !so &&
          (cur.play_team == (our ? cur.team_id : cur.opp_id) ||
           (cur.play_team != cur.team_id && cur.play_team != cur.opp_id)))
        who = detail::last_name(cur.play_athlete);
      const std::string what = (who.empty() ? e.abbr : who) + " goal";
      // A goal read once the shootout is on went in before it.
      push_(g, std::move(e), so ? "" : period, latest && !so ? cur.display_clock : "", what);
    };
    const int our_first = ours - (last == OURS), their_first = theirs - (last == THEIRS);
    for (int i = 0; i < our_first; i++)
      goal(true, their_first > 0, false);
    for (int i = 0; i < their_first; i++)
      goal(false, our_first > 0 && i + 1 < their_first, false);
    if (last != NOBODY)
      goal(last == OURS, false, true);
  }

  static void push_(Board &g, Entry &&e, const std::string &period, const std::string &clock, const std::string &what) {
    e.what = period;
    if (!clock.empty() && clock != "0:00" && clock != "0.0")
      e.what += (e.what.empty() ? "" : " ") + clock;
    e.what += (e.what.empty() ? "" : " ") + what;
    g.entries.reserve(kLines + 1);
    g.entries.push_back(std::move(e));
    if (g.entries.size() > kLines)
      g.entries.erase(g.entries.begin());
  }

  std::array<std::unique_ptr<Game>, kGames> games_;  // followed least recently first, null until used
};

// The halftime or final ticker with the headline (a final only) and the
// scoring log after its first part: "Final | <headline> | Q1 ... | records".
inline std::string with_score_log(const std::string &status, const std::string &headline,
                                  const std::vector<std::string> &log) {
  std::string extra;
  if (!headline.empty())
    detail::add_part(extra, ascii_fold(headline));
  for (const auto &l : log)
    detail::add_part(extra, l);
  if (extra.empty())
    return status;
  size_t bar = status.find(" | ");
  if (bar == std::string::npos)
    return status.empty() ? extra : status + " | " + extra;
  return status.substr(0, bar) + " | " + extra + status.substr(bar);
}

}  // namespace espn
