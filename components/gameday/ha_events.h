// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// The game events the panel sends Home Assistant (esphome.gameday_*) and the
// owner's webhook: the reminder before the start, the start, every score, a
// change of lead, the end of each period and the final. They follow the game
// Home Assistant's Game Status follows, and fire for both sides whatever the
// board's splash settings: basketball only splashes the win, and the other
// side's splash can be off, but a light show in the living room is the
// owner's call in their own automation.
//
// Pure, no ESPHome includes, so the host tests drive it with snapshots.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "espn_parse.h"
#include "leagues.h"
#include "psram.h"

namespace espn {

// TEST is the device page's "Send a test event": a made-up score, so an
// automation can be tried without waiting for a game.
enum class HaKind : uint8_t { PREGAME, START, SCORE, LEAD, PERIOD, FINAL, TEST };

// The kind's word in the payload and in esphome.gameday_<word>.
inline const char *ha_kind_name(HaKind k) {
  switch (k) {
    case HaKind::PREGAME:
      return "pregame";
    case HaKind::START:
      return "start";
    case HaKind::SCORE:
      return "score";
    case HaKind::LEAD:
      return "lead_change";
    case HaKind::PERIOD:
      return "period";
    case HaKind::TEST:
      return "test";
    default:
      return "final";
  }
}

// One event. team is the side the event is about: the side that scored, the
// side that leads now, or the panel's own side (left on the board) for the
// rest, and the scores are team's first.
struct HaEvent {
  HaKind kind{HaKind::SCORE};
  std::string event_id;  // ESPN's id for the game
  std::string league;    // "nfl", "mlb"...; "" when the panel can't tell
  std::string team, opponent;
  uint32_t team_rgb{0xFFFFFF}, opponent_rgb{0xFFFFFF};  // ESPN's colors, white when it has none
  std::string play;  // a score: "touchdown", "field_goal", "run", "goal"...; "final" for a final
  int points{0};     // a score: the points between two reads
  int team_score{0}, opponent_score{0};
  std::string sport;   // "football", "baseball", "basketball", "hockey", "soccer", "volleyball", "lacrosse"
  std::string result;  // a final: "win", "loss" or "draw" for team
  std::string winner;  // a final: the winner's abbreviation, "" on a draw
  // A lead change: "took_lead" from a tie, "lead_change" from the other side,
  // "tied" when the scores come level. leader is "" when level.
  std::string change, leader, previous_leader;
  int period{0};            // a period: the one that ended
  std::string period_name;  // "1st quarter", "top of the 3rd"... the words for it
  int minutes{0};           // the reminder: minutes to the start
  // team is the owner's team (a score: the owner's team scored). Always
  // false in Live games, where neither side is the owner's.
  bool my_team{false};
};

inline const char *ha_sport(Sport s) {
  switch (s) {
    case Sport::BASEBALL:
      return "baseball";
    case Sport::BASKETBALL:
      return "basketball";
    case Sport::HOCKEY:
      return "hockey";
    case Sport::SOCCER:
      return "soccer";
    case Sport::VOLLEYBALL:
      return "volleyball";
    case Sport::GOLF:
      return "golf";
#if SPORT_LACROSSE()
    case Sport::LACROSSE:
      return "lacrosse";
#endif
    default:
      return "football";
  }
}

// What the points were. Football reads them like the splash does: 6 to 8 is a
// touchdown with or without the try, 2 is a two-point try or a safety.
// Basketball's points between two reads can be several baskets, so it says
// only "score".
inline const char *ha_play(const GameSnapshot &cur, int points) {
  switch (cur.sport) {
    case Sport::BASEBALL:
      return baseball_home_run(cur) ? "home_run" : "run";
    case Sport::HOCKEY:
    case Sport::SOCCER:
#if SPORT_LACROSSE()
    case Sport::LACROSSE:
#endif
      return "goal";
    case Sport::BASKETBALL:
      return "score";
    case Sport::VOLLEYBALL:
      return "set";
    default:
      break;
  }
  switch (football_points(cur, points)) {
    case 6:
    case 7:
    case 8:
      return "touchdown";
    case 3:
#if LEAGUE_UFL()
      if (cur.three_try)
        return "three_point";
#endif
      return "field_goal";
    case 1:
      return "extra_point";
    case 2:
      return "two_point";
    default:
      return "score";
  }
}

// ESPN's "002a5c" (a leading # allowed), white when it isn't six hex digits.
inline uint32_t ha_rgb(const std::string &hex) {
  size_t i = !hex.empty() && hex[0] == '#' ? 1 : 0;
  if (hex.size() != i + 6)
    return 0xFFFFFF;
  uint32_t v = 0;
  for (; i < hex.size(); i++) {
    char c = hex[i];
    int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d < 0)
      return 0xFFFFFF;
    v = v << 4 | (uint32_t) d;
  }
  return v;
}

// "Send a test event": a made-up score for the owner's side of game, or with
// no game (not valid, or no team in it) for favorite #1, first, whose color
// is what its team read gave ("" before that read). The play is the one the
// sport's owners wait for, so a light set to Goal flashes for a hockey team
// between seasons too. With a game, or no favorite, the caller adds the league.
inline HaEvent ha_test_event(const GameSnapshot &game, const Team *first, const std::string &first_color) {
  HaEvent e;
  e.kind = HaKind::TEST;
  Sport sport = Sport::FOOTBALL;
  if (game.valid && !game.team_abbr.empty()) {
    e.event_id = game.event_id;
    e.team = game.team_abbr;
    e.opponent = game.opp_abbr;
    e.team_rgb = ha_rgb(game.team_color);
    e.opponent_rgb = ha_rgb(game.opp_color);
    e.team_score = game.state == GameState::PRE ? 0 : game.team_score;
    e.opponent_score = game.state == GameState::PRE ? 0 : game.opp_score;
    sport = game.sport;
  } else {
    e.team = first != nullptr ? first->abbr : "HOME";
    e.opponent = "AWAY";
    e.team_rgb = ha_rgb(first_color);
    if (first != nullptr) {
      sport = league_sport(first->league);
      e.league = league_key(first->league);  // the same team's, whatever a playlist plays
    }
  }
  e.sport = ha_sport(sport);
  switch (sport) {
    case Sport::BASEBALL:
      e.play = "home_run";
      e.points = 1;
      break;
    case Sport::HOCKEY:
    case Sport::SOCCER:
#if SPORT_LACROSSE()
    case Sport::LACROSSE:
#endif
      e.play = "goal";
      e.points = 1;
      break;
    case Sport::BASKETBALL:
      e.play = "score";
      e.points = 3;
      break;
    case Sport::VOLLEYBALL:
      e.play = "set";
      e.points = 1;
      break;
    default:
      e.play = "touchdown";
      e.points = 7;
      break;
  }
  e.team_score += e.points;
  e.my_team = true;
  return e;
}

// "0,42,92", the form a Home Assistant template splits into rgb_color.
inline std::string ha_rgb_text(uint32_t rgb) {
  char b[16];
  snprintf(b, sizeof(b), "%u,%u,%u", (unsigned) (rgb >> 16 & 0xFF), (unsigned) (rgb >> 8 & 0xFF),
           (unsigned) (rgb & 0xFF));
  return b;
}

inline std::string ha_hex_text(uint32_t rgb) {
  char b[8];
  snprintf(b, sizeof(b), "#%06X", (unsigned) (rgb & 0xFFFFFF));
  return b;
}

inline std::string ha_ordinal(int n) {
  int t = n % 100;
  const char *suf = (t >= 11 && t <= 13) ? "th" : n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th";
  return std::to_string(n) + suf;
}

// The words for period p of the game: "1st quarter", "2nd half", "3rd
// period", "5th inning", "4th set", "overtime", "2nd overtime", "shootout", "1st half
// of extra time", "penalties".
inline std::string ha_period_name(const GameSnapshot &g, int p) {
  int regulation = 4;
  const char *word = "quarter";
  switch (g.sport) {
    case Sport::BASEBALL:
      return ha_ordinal(p) + " inning";
    case Sport::VOLLEYBALL:
      return ha_ordinal(p) + " set";
    case Sport::HOCKEY:
      // Period 5 is the NHL's shootout outside the playoffs (espn_parse.h, Hockey)
      if (p == 5 && !hockey_overtimes(g.nhl))
        return "shootout";
      regulation = 3;
      word = "period";
      break;
    case Sport::SOCCER:
      // ESPN's periods 3 and 4 are the halves of extra time, 5 the shootout
      if (p == 3 || p == 4)
        return ha_ordinal(p - 2) + " half of extra time";
      if (p >= 5)
        return "penalties";
      regulation = 2;
      word = "half";
      break;
    case Sport::BASKETBALL:
      regulation = g.nba.regulation;
      word = regulation == 2 ? "half" : "quarter";
      break;
    default:
      break;
  }
  if (p <= regulation)
    return ha_ordinal(p) + " " + word;
  int ot = p - regulation;
  return ot == 1 ? "overtime" : ha_ordinal(ot) + " overtime";
}

// The game is between periods: halftime, an intermission, "End of 3rd", the
// end of an inning. The period the break follows is ha_periods_over(g).
inline bool ha_at_break(const GameSnapshot &g) {
  if (g.state != GameState::IN)
    return false;
  switch (g.sport) {
    case Sport::BASEBALL:
      return g.mlb.half == Half::END;
    case Sport::BASKETBALL:
      return g.nba.phase == Phase::END_PERIOD || g.nba.phase == Phase::HALFTIME;
    case Sport::SOCCER:
      return g.soc.status == "STATUS_HALFTIME" || g.soc.status == "STATUS_END_PERIOD";
    case Sport::HOCKEY:
      return !hockey_intermission_text(g).empty();
    case Sport::VOLLEYBALL:
      return volleyball_set_over(g);
    default:
      return g.short_detail.rfind("End of", 0) == 0 || g.short_detail.find("Halftime") != std::string::npos;
  }
}

// The periods over in a live game: the one a break follows, else the one
// before the period under way. Late in a hockey intermission ESPN already
// names the next period (hockey_late_intermission).
inline int ha_periods_over(const GameSnapshot &g) {
  return ha_at_break(g) && !hockey_late_intermission(g) ? g.period : g.period - 1;
}

// Home Assistant's Period sensor: where a live game is, in words. "3rd
// quarter", "Halftime", "End of 1st", "Top of the 5th", "Final"; "" before
// the start and with no game.
inline std::string ha_period_text(const GameSnapshot &g) {
  if (!g.valid)
    return "";
  if (g.state == GameState::POST)
    return g.completed ? "Final" : g.short_detail;
  if (g.state != GameState::IN || g.period <= 0)
    return "";
  if (g.sport == Sport::BASEBALL) {
    const char *half = g.mlb.half == Half::TOP      ? "Top"
                       : g.mlb.half == Half::BOTTOM ? "Bottom"
                       : g.mlb.half == Half::MID    ? "Middle"
                       : g.mlb.half == Half::END    ? "End"
                                                    : nullptr;
    return half != nullptr ? std::string(half) + " of the " + ha_ordinal(g.period) : ha_period_name(g, g.period);
  }
  if (g.sport == Sport::SOCCER && g.soc.status == "STATUS_HALFTIME")
    return "Halftime";
  if (g.sport == Sport::BASKETBALL && g.nba.phase == Phase::HALFTIME)
    return "Halftime";
  if (g.sport == Sport::HOCKEY && ha_at_break(g))
    return hockey_intermission_text(g);
  if (g.sport == Sport::VOLLEYBALL && ha_at_break(g))
    return "End of the " + ha_period_name(g, g.period);
  if (ha_at_break(g) && !g.short_detail.empty())
    return g.short_detail;
  return ha_period_name(g, g.period);
}

// The Game Clock sensor: ESPN's clock while the game is on ("4:32", soccer's
// "67'"), "" between periods, in baseball and volleyball and when it isn't live.
inline std::string ha_clock_text(const GameSnapshot &g) {
  if (!g.valid || g.state != GameState::IN || g.sport == Sport::BASEBALL || g.sport == Sport::VOLLEYBALL ||
      ha_at_break(g))
    return "";
  return g.display_clock;
}

// Each event's fields, the same for Home Assistant's event data and the
// webhook's JSON, in the order the docs list them. Every value is text, as
// Home Assistant's event data from ESPHome always is. In PSRAM, list and
// values both: each event of a game builds one, a play's text can be long,
// and the webhook's body below is held until its post is done.
using HaText = PsString;
using HaFields = PsVector<std::pair<const char *, HaText>>;

inline HaText ha_text(const std::string &s) { return HaText(s.data(), s.size()); }
inline HaText ha_text(const char *s) { return HaText(s); }

inline HaFields ha_event_fields(const HaEvent &e) {
  HaFields f;
  f.reserve(21);  // the most an event has, plus the "panel" Home Assistant's copy adds
  f.emplace_back("kind", ha_text(ha_kind_name(e.kind)));
  f.emplace_back("league", ha_text(e.league));
  f.emplace_back("sport", ha_text(e.sport));
  f.emplace_back("team", ha_text(e.team));
  f.emplace_back("opponent", ha_text(e.opponent));
  f.emplace_back("team_score", ha_text(std::to_string(e.team_score)));
  f.emplace_back("opponent_score", ha_text(std::to_string(e.opponent_score)));
  f.emplace_back("my_team", ha_text(e.my_team ? "true" : "false"));
  f.emplace_back("team_color", ha_text(ha_hex_text(e.team_rgb)));
  f.emplace_back("team_rgb", ha_text(ha_rgb_text(e.team_rgb)));
  f.emplace_back("opponent_color", ha_text(ha_hex_text(e.opponent_rgb)));
  f.emplace_back("opponent_rgb", ha_text(ha_rgb_text(e.opponent_rgb)));
  f.emplace_back("game_id", ha_text(e.event_id));
  switch (e.kind) {
    case HaKind::PREGAME:
      f.emplace_back("minutes", ha_text(std::to_string(e.minutes)));
      break;
    case HaKind::SCORE:
    case HaKind::TEST:
      f.emplace_back("play", ha_text(e.play));
      f.emplace_back("points", ha_text(std::to_string(e.points)));
      break;
    case HaKind::LEAD:
      f.emplace_back("change", ha_text(e.change));
      f.emplace_back("leader", ha_text(e.leader));
      f.emplace_back("previous_leader", ha_text(e.previous_leader));
      break;
    case HaKind::PERIOD:
      f.emplace_back("period", ha_text(std::to_string(e.period)));
      f.emplace_back("period_name", ha_text(e.period_name));
      break;
    case HaKind::FINAL:
      f.emplace_back("result", ha_text(e.result));
      f.emplace_back("winner", ha_text(e.winner));
      break;
    default:
      break;
  }
  return f;
}

// A JSON string's contents: quotes, backslashes and control characters
// escaped. Team abbreviations and the panel's words are ASCII, but an
// owner's panel name may not be.
template<class Out, class In> void ha_json_escape(Out &out, const In &s) {
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += (char) c;
    } else if (c < 0x20) {
      char b[8];
      snprintf(b, sizeof(b), "\\u%04x", c);
      out += b;
    } else {
      out += (char) c;
    }
  }
}

// The webhook's body: {"event":"gameday_score","panel":"gameday-2f6a70",...}
// with the fields above, every value a string like Home Assistant's. Built
// in PSRAM in one block: it waits in the webhook queue, then for the post.
inline PsString ha_webhook_json(const HaEvent &e, const std::string &panel) {
  PsString out;
  out.reserve(512);  // a score is 336 bytes (host count), so one block in the usual case
  out += "{\"event\":\"gameday_";
  out += ha_kind_name(e.kind);
  out += "\",\"panel\":\"";
  ha_json_escape(out, panel);
  out += '"';
  for (const auto &kv : ha_event_fields(e)) {
    out += ",\"";
    out += kv.first;
    out += "\":\"";
    ha_json_escape(out, kv.second);
    out += '"';
  }
  out += '}';
  return out;
}

// What the tracker needs besides the game.
struct HaContext {
  bool neutral{false};        // Live games: neither side is the owner's
  bool both_ours{false};      // two favorites playing each other: both sides are
  std::string league;         // the game's league key, "" when unknown
  int64_t now_epoch{0};       // the wall clock, 0 before it is set (no reminder then)
  int pregame_minutes{0};     // the reminder's lead, 0 for none
  uint32_t mono_ms{0};        // millis(), for how long a read that went back has held
};

// A read that goes back (a lower score, an earlier state or period) is
// usually an old copy of the document from ESPN's cache, and is ignored. One
// that holds this long is a real correction, like a score taken off on
// review, and becomes the new last read without an event. What happened since
// it (the field goal after it, the final) goes out then.
constexpr uint32_t kHaStepBackHoldS = 90;

// The most periods one read reports as over, the latest ones: a whole ball
// game's innings. Each is an event in internal RAM until it is sent.
constexpr int kHaPeriodsAtOnce = 9;

// Remembers the last read of the games Home Assistant followed most
// recently, so Favorites alternating between two live games, or Live games
// rotating, still sees each score once when its game comes back: late, if
// the score came while another game was up. Eight covers a full Sunday
// slot of NFL games. A game read for the first time fires nothing: the
// panel just started or picked it up, so nothing repeats after a restart.
class HaTracker {
 public:
  // The events since the last read of the same game, in the order they
  // happened, and remembers it. Call it with every read and every so often
  // with no new read: the reminder before the start goes by the clock.
  std::vector<HaEvent> update(const GameSnapshot &cur, const HaContext &ctx) {
    std::vector<HaEvent> out;
    if (!cur.valid || cur.event_id.empty() || cur.state == GameState::NOT_FOUND)
      return out;
    Seen *s = this->find_(cur.event_id);
    if (s == nullptr) {
      this->remember_(cur, ctx);
      return out;
    }
    // The same game read from the other side (two favorites playing each
    // other) keeps its scores straight.
    bool same_side = s->team_abbr == cur.team_abbr;
    int was_team = same_side ? s->team_score : s->opp_score;
    int was_opp = same_side ? s->opp_score : s->team_score;

    // An old copy of the game: hold everything until it either goes away
    // or has held long enough to be the truth.
    bool lower = cur.team_score < was_team || cur.opp_score < was_opp;
    bool back = lower || rank(cur.state) < rank(s->state) ||
                (cur.state == GameState::IN && s->state == GameState::IN && cur.period < s->period);
    // A lower read showing a play ESPN posted after the one that raised the
    // score is no old copy: an older document can't hold a later play. The
    // score really was taken off, so a new score back up to where it was is
    // new, and it waits out the hold with the rest instead of reading as the
    // old copy going away. Only football's play ids are in posting order.
    if (lower && s->rise_seq >= 0 && play_seq_(cur) > s->rise_seq)
      s->back_real = true;
    if (!back && s->back_since_set && s->back_real)
      back = true;
    if (back) {
      if (!s->back_since_set) {
        s->back_since_set = true;
        s->back_since = ctx.mono_ms;
        int team_now = same_side ? cur.team_score : cur.opp_score;
        int opp_now = same_side ? cur.opp_score : cur.team_score;
        s->back_team = back_base_(cur, s->team_score, s->team_before, team_now);
        s->back_opp = back_base_(cur, s->opp_score, s->opp_before, opp_now);
        s->back_done = -1;
      }
      // An old copy from before the stop can come first. The periods before
      // the one the game stopped in were over then too.
      if (s->back_done < 0 && cur.state == GameState::IN && cur.period > 0)
        s->back_done = std::max(ha_periods_over(cur), s->period - 1);
      if (ctx.mono_ms - s->back_since < kHaStepBackHoldS * 1000)
        return out;
      // Real: this read is compared with the first one that went back, not
      // with the score taken away. A live game stays live here even when that
      // read was already over, so its final still goes out.
      was_team = std::min<int>(same_side ? s->back_team : s->back_opp, cur.team_score);
      was_opp = std::min<int>(same_side ? s->back_opp : s->back_team, cur.opp_score);
      if (rank(cur.state) < rank(s->state))
        s->state = cur.state;
      // A resumed game counts from its first live read, so a period that ended
      // during the hold still goes out.
      if (s->period_done < 0)
        s->period_done = s->back_done;
      // A read with no period says nothing about the ones already reported.
      if (cur.period > 0)
        s->period_done = std::min<int>(s->period_done, cur.period);
    }
    s->back_since_set = false;  // the next step back waits its own 90 s
    s->back_real = false;

    if (cur.state == GameState::PRE) {
      if (!s->pregame_known) {
        pregame_decide_(*s, cur, ctx);  // the first read with a clock settles it, and fires nothing
      } else if (!s->pregame_done && ctx.pregame_minutes > 0) {
        int64_t left = minutes_left_(cur, ctx);
        if (left >= 0 && left <= ctx.pregame_minutes) {
          HaEvent e = base_(cur, true, ctx);
          e.kind = HaKind::PREGAME;
          e.minutes = (int) left;
          out.push_back(e);
          s->pregame_done = true;
        }
      }
      this->store_(*s, cur, same_side, was_team, was_opp);
      return out;
    }

    bool was_pre = s->state == GameState::PRE;
    bool was_live = s->state == GameState::IN || was_pre;
    if (was_pre && cur.state == GameState::IN) {
      HaEvent e = base_(cur, true, ctx);
      e.kind = HaKind::START;
      out.push_back(e);
    }
    // A score on the last play shows up with the final, so a game that went
    // from live to over still checks the scores first. A game first seen
    // before the start and next seen over (the panel was off) has no live
    // part to report.
    bool scored_live = was_live && !(was_pre && cur.state == GameState::POST);
    if (scored_live) {
      if (cur.team_score > was_team)
        out.push_back(score_(cur, true, cur.team_score - was_team, ctx));
      if (cur.opp_score > was_opp)
        out.push_back(score_(cur, false, cur.opp_score - was_opp, ctx));
      int lead_was = sign(was_team - was_opp), lead_now = sign(cur.team_score - cur.opp_score);
      if (lead_now != lead_was)
        out.push_back(lead_(cur, lead_was, lead_now, ctx));
    }
    // The end of a period: the break after it, or, when the panel missed a
    // break or two, every period over by the time the next is under way, in
    // order. A final ends the last one itself.
    if (cur.state == GameState::IN && !was_pre) {
      int last = ha_periods_over(cur);
      // The first read that has a period, in a game picked up without one.
      if (s->period_done < 0 && cur.period > 0)
        s->period_done = last;
      // A read with no period counts as before the 1st, which has no end.
      for (int ended = std::max({1, s->period_done + 1, last - kHaPeriodsAtOnce + 1}); ended <= last; ended++) {
        HaEvent e = base_(cur, true, ctx);
        e.kind = HaKind::PERIOD;
        e.period = ended;
        e.period_name = ha_period_name(cur, ended);
        out.push_back(e);
        s->period_done = ended;
      }
    }
    if (cur.state == GameState::IN && was_pre)
      s->period_done = std::max(0, ha_periods_over(cur));
    if (cur.state == GameState::POST && was_pre)
      s->period_done = -1;  // nobody saw it live, so should it resume, its old periods stay unsaid
    // ESPN also moves a suspended or canceled game to post, with completed
    // false. Only a completed game has a final.
    if (s->state == GameState::IN && cur.state == GameState::POST && cur.completed)
      out.push_back(final_(cur, ctx));
    this->store_(*s, cur, same_side, was_team, was_opp);
    return out;
  }

  // Shorthand for the tests and for reads with nothing but the side.
  std::vector<HaEvent> update(const GameSnapshot &cur, bool neutral) {
    HaContext ctx;
    ctx.neutral = neutral;
    return this->update(cur, ctx);
  }

  // Forgets every game, so the next read of each fires nothing: what
  // happened while nobody was following (showing.h) stays unreported.
  void clear() { this->seen_.clear(); }

  // The same for one game (favorites.h, fav_old_news).
  void forget(const std::string &event_id) {
    if (this->find_(event_id) != nullptr)
      this->seen_.pop_back();  // find_ moved it there
  }

 private:
  struct Seen {
    std::string event_id;
    std::string team_abbr;  // the side team_score is
    GameState state{GameState::NOT_FOUND};
    int team_score{0}, opp_score{0};
    int period{0};
    int period_done{0};  // the last period whose end has been reported, -1 until a live read says how many were over
    bool pregame_done{false};
    bool pregame_known{false};  // whether pregame_done has been settled by a read with the clock
    // Each side's score before its last rise, team_abbr's side first: what a
    // touchdown taken off goes back to.
    int16_t team_before{0}, opp_before{0};
    int32_t rise_seq{-1};  // play_seq_ of the read the score last rose in
    bool back_since_set{false};
    bool back_real{false};   // a lower read showed a play after rise_seq: the step back is a real one
    uint32_t back_since{0};  // mono_ms when reads started going back
    int back_team{0}, back_opp{0};  // what each side counts from once the step back holds, team_abbr's side first
    int back_done{-1};  // the periods over at the first live read of the step back, -1 before one
  };
  static constexpr size_t kGames = 8;

  static int rank(GameState s) { return s == GameState::PRE ? 0 : s == GameState::IN ? 1 : 2; }
  static int sign(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

  // Minutes to the start, rounded up; -1 when the start is unknown or past.
  static int64_t minutes_left_(const GameSnapshot &cur, const HaContext &ctx) {
    if (ctx.now_epoch <= 0 || cur.kickoff_epoch <= 0 || cur.time_tbd)
      return -1;
    int64_t s = cur.kickoff_epoch - ctx.now_epoch;
    if (s < 0)
      return -1;
    return (s + 59) / 60;
  }

  // Moves the game to the back, so the one forgotten first is the one
  // followed least recently.
  Seen *find_(const std::string &event_id) {
    for (size_t i = 0; i < this->seen_.size(); i++) {
      if (this->seen_[i].event_id != event_id)
        continue;
      std::rotate(this->seen_.begin() + i, this->seen_.begin() + i + 1, this->seen_.end());
      return &this->seen_.back();
    }
    return nullptr;
  }

  static void store_(Seen &s, const GameSnapshot &cur) {
    s.team_abbr = cur.team_abbr;
    s.state = cur.state;
    s.team_score = cur.team_score;
    s.opp_score = cur.opp_score;
    s.period = cur.period;
  }

  // Where the last play comes in ESPN's posting order: a football play's id
  // is the game's id followed by a running number ("401873040" then
  // "3926"). -1 for other sports and any id not made that way (college
  // games sometimes have a negative one).
  static int32_t play_seq_(const GameSnapshot &cur) {
    if (cur.sport != Sport::FOOTBALL || cur.play_id <= 0 || cur.event_id.empty())
      return -1;
    char id[24];
    int n = snprintf(id, sizeof(id), "%lld", (long long) cur.play_id);
    size_t len = cur.event_id.size();
    if (n <= (int) len || n - (int) len > 6 || cur.event_id.compare(0, len, id, len) != 0)
      return -1;
    return (int32_t) strtol(id + len, nullptr, 10);
  }

  // The same for a read compared with was_team and was_opp (cur's sides),
  // keeping each side's score before its last rise and the play it rose on.
  static void store_(Seen &s, const GameSnapshot &cur, bool same_side, int was_team, int was_opp) {
    int before_team = same_side ? s.team_before : s.opp_before;
    int before_opp = same_side ? s.opp_before : s.team_before;
    bool rose = cur.team_score > was_team || cur.opp_score > was_opp;
    if (rose)
      s.rise_seq = play_seq_(cur);
    store_(s, cur);
    s.team_before = (int16_t) (cur.team_score > was_team ? was_team : std::min(before_team, cur.team_score));
    s.opp_before = (int16_t) (cur.opp_score > was_opp ? was_opp : std::min(before_opp, cur.opp_score));
  }

  // What a side counts from once its step back holds: the lower of the read
  // before it and the first lower one. A football touchdown taken off with a
  // field goal in the same read (6-7 straight to 3-7) counts from the score
  // before the touchdown instead, so the field goal goes out: a correction
  // to the touchdown's own play takes off the try or all of it, never
  // leaves three. Two field goals the panel saw as one rise of 6 and an old
  // copy at the first that holds the whole 90 s would send the first again;
  // that needs ESPN to serve the old copy for a minute and a half.
  static int back_base_(const GameSnapshot &cur, int stored, int before, int now) {
    int td = football_points(cur, stored - before);
    if (cur.sport == Sport::FOOTBALL && td >= 6 && td <= 8 && now - before == 3)
      return before;
    return std::min(stored, now);
  }

  void remember_(const GameSnapshot &cur, const HaContext &ctx) {
    if (this->seen_.size() >= kGames)
      this->seen_.erase(this->seen_.begin());
    Seen s;
    s.event_id = cur.event_id;
    store_(s, cur);
    s.team_before = (int16_t) cur.team_score;
    s.opp_before = (int16_t) cur.opp_score;
    // Whatever already happened stays unreported: a period already over, a
    // reminder already due.
    // A game first seen over may be a suspended one that resumes.
    s.period_done = cur.state == GameState::PRE ? 0 : -1;
    if (cur.state == GameState::IN && cur.period > 0)
      s.period_done = ha_periods_over(cur);
    s.pregame_done = s.pregame_known = cur.state != GameState::PRE;
    if (!s.pregame_known)
      pregame_decide_(s, cur, ctx);
    this->seen_.push_back(s);
  }

  // Whether the reminder is still to come, settled once by the first read
  // with the clock: a game already inside its window when the panel picks
  // it up has had its reminder (before a restart, say) and gets no other.
  // Before the clock is set there is no telling, so the decision waits: a
  // panel turned on ten minutes before the start must not send one when
  // its clock arrives a tick later.
  static void pregame_decide_(Seen &s, const GameSnapshot &cur, const HaContext &ctx) {
    if (ctx.now_epoch <= 0)
      return;
    int64_t left = minutes_left_(cur, ctx);
    s.pregame_done = left >= 0 && left <= ctx.pregame_minutes;
    s.pregame_known = true;
  }

  // An event about one side of the game, ours (left on the board) or theirs.
  static HaEvent base_(const GameSnapshot &cur, bool ours, const HaContext &ctx) {
    HaEvent e;
    e.event_id = cur.event_id;
    e.league = ctx.league;
    e.sport = ha_sport(cur.sport);
    e.team = ours ? cur.team_abbr : cur.opp_abbr;
    e.opponent = ours ? cur.opp_abbr : cur.team_abbr;
    e.team_rgb = ha_rgb(ours ? cur.team_color : cur.opp_color);
    e.opponent_rgb = ha_rgb(ours ? cur.opp_color : cur.team_color);
    e.team_score = ours ? cur.team_score : cur.opp_score;
    e.opponent_score = ours ? cur.opp_score : cur.team_score;
    e.my_team = (ours || ctx.both_ours) && !ctx.neutral;
    return e;
  }

  static HaEvent score_(const GameSnapshot &cur, bool ours, int points, const HaContext &ctx) {
    HaEvent e = base_(cur, ours, ctx);
    e.kind = HaKind::SCORE;
    e.play = ha_play(cur, points);
    e.points = points;
    return e;
  }

  // lead_was and lead_now: 1 we lead, -1 they lead, 0 level.
  static HaEvent lead_(const GameSnapshot &cur, int lead_was, int lead_now, const HaContext &ctx) {
    HaEvent e = base_(cur, lead_now >= 0, ctx);
    e.kind = HaKind::LEAD;
    e.leader = lead_now > 0 ? cur.team_abbr : lead_now < 0 ? cur.opp_abbr : "";
    e.previous_leader = lead_was > 0 ? cur.team_abbr : lead_was < 0 ? cur.opp_abbr : "";
    e.change = lead_now == 0 ? "tied" : lead_was == 0 ? "took_lead" : "lead_change";
    return e;
  }

  static HaEvent final_(const GameSnapshot &cur, const HaContext &ctx) {
    HaEvent e = base_(cur, true, ctx);
    e.kind = HaKind::FINAL;
    e.play = "final";
    e.my_team = !ctx.neutral;
    // A shootout decides a soccer game, as on the board (shootout_decides).
    int us = cur.team_score, them = cur.opp_score;
    if (shootout_decides(cur)) {
      us = cur.soc.team_shootout;
      them = cur.soc.opp_shootout;
    }
#if SOCCER_TWO_LEGS()
    if (tie_decides(cur)) {
      us = cur.soc.through;
      them = 0;
    }
#endif
    e.result = us > them ? "win" : us < them ? "loss" : "draw";
    e.winner = us > them ? cur.team_abbr : us < them ? cur.opp_abbr : "";
    return e;
  }

  std::vector<Seen> seen_;  // followed least recently first
};

}  // namespace espn
