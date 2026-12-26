// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Sync with my TV: the board's game held back by the owner's delay, for a
// stream that runs behind ESPN's scores. A read of the game on the board
// waits here until it is that old, then goes on to the board the way a fresh
// one does, so the score, its celebration, the last play and Home Assistant
// all move late together. Only the board's game waits: other games' scores
// never pass through here.
// Pure, with no ESPHome includes, so the host tests compile it. The panel's
// side is tv_delay.cpp. Main loop only, all of it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "espn_parse.h"
#include "ha_events.h"
#include "in_place.h"
#include "message.h"
#include "psram.h"

namespace espn {

// A live game is read every 10 s, so the longest delay (set_request.h
// kTvDelayMaxSeconds, 90 s) is about ten reads. Refresh Now and the end of a
// Live games turn add some between, and a read every 5 s still fits.
constexpr size_t kTvHeldMax = 20;
// The sync button goes by plays this recent, or waits this long for one.
constexpr uint32_t kTvSyncMs = 90 * 1000;
// Which play? stays up this long for an answer.
constexpr uint32_t kTvPickMs = 5 * 60 * 1000;
constexpr size_t kTvPlayMax = 16;   // set_request.h kTvPickMax
constexpr size_t kTvTextMax = 48;   // a play's words, cut to this

struct PrefsTv {
  uint8_t delay;  // seconds, 0 = off
  uint8_t spare[3];
} __attribute__((packed));
static_assert(sizeof(PrefsTv) == 4,
              "PrefsTv is saved: a new size needs a new preference key or a migration, not a new number");

// Where "My TV just showed it" stands.
enum class TvSync : uint8_t {
  IDLE,     // not pressed since the panel started, or canceled
  WAITING,  // no play to go by yet: the ones after the press are listed as they come, up to kTvSyncMs
  PICK,     // Wrong play?: the owner says which of the ones before the press it was
  SET,      // the delay is the time from the panel's read of that play to the press
  AHEAD,    // the play came after the press, so the TV is ahead: the delay is off
  NONE,     // nothing to go by
};

inline const char *tv_sync_word(TvSync s) {
  static constexpr const char *kWords[] = {"idle", "waiting", "pick", "set", "ahead", "none"};
  return kWords[(uint8_t) s];
}

// Something the TV shows that a read of the game brought, before any delay.
struct TvPlay {
  uint32_t ms;  // when it was read
  int16_t away, home;
  const char *kind;            // "play", "score" or "period"
  char text[kTvTextMax + 1];   // "D.Prescott pass short right to C.Lamb", "DAL field goal", "Halftime"
  char clock[16];              // "8:42 2nd", as the board writes it, "" when the words say it
  char down[28];               // a football play: "1st & 10 at NYG 34", where it left the ball
  char team[8];                // a score: who scored, "" when both did between two reads
};

// What the points between two reads were. Six to eight is a touchdown, with
// or without the try; two can be a try or a safety.
inline const char *tv_score_word(Sport sport, int points) {
  switch (sport) {
    case Sport::FOOTBALL:
      return points >= 6 && points <= 8 ? "touchdown" : points == 3 ? "field goal" : points == 1 ? "extra point" : "score";
    case Sport::BASEBALL:
      return points == 1 ? "run" : "runs";
    case Sport::BASKETBALL:
      return "basket";
    case Sport::HOCKEY:
    case Sport::SOCCER:
#if SPORT_LACROSSE()
    case Sport::LACROSSE:
#endif
      return "goal";
    default:
      return "score";
  }
}

// ESPN's words for a play, short enough for a list: no formation or game
// clock in front ("(Shotgun)", "(14:52)", "No Huddle-Shotgun"), one line, and
// cut between words.
inline std::string tv_play_text(const GameSnapshot &g) {
  std::string t = utf8_only(g.sport == Sport::BASKETBALL ? basketball_tidy_play(g, g.last_play) : g.last_play);
  for (char &c : t)
    if (c == '\n' || c == '\r' || c == '\t')
      c = ' ';
  size_t at = 0;
  for (;;) {
    at = t.find_first_not_of(' ', at);
    if (at == std::string::npos)
      return "";
    const size_t close = t[at] == '(' ? t.find(')', at) : std::string::npos;
    if (close != std::string::npos && t.find_first_not_of(' ', close + 1) != std::string::npos) {
      at = close + 1;
      continue;
    }
    size_t skip = 0;
    if (g.sport == Sport::FOOTBALL)
      for (const char *lead : {"No Huddle-Shotgun ", "No Huddle ", "Shotgun "})
        if (skip == 0 && t.compare(at, strlen(lead), lead) == 0)
          skip = strlen(lead);
    if (skip == 0)
      break;
    at += skip;
  }
  t.erase(0, at);
  if (t.size() > kTvTextMax) {
    size_t end = t.rfind(' ', kTvTextMax);
    if (end == std::string::npos || end == 0)
      for (end = kTvTextMax; end > 0 && ((uint8_t) t[end] & 0xC0) == 0x80;)
        end--;  // one long word: not in the middle of a letter
    t.resize(end);
    const size_t open = t.rfind('(');  // a name in brackets the cut went through
    if (open != std::string::npos && open > 0 && t.find(')', open) == std::string::npos)
      t.resize(open);
  }
  const size_t last = t.find_last_not_of(" .,;-");
  t.resize(last == std::string::npos ? 0 : last + 1);
  return t;
}

// One read waiting for its turn. Its text is packed into one block in PSRAM:
// a GameSnapshot's own strings come out of internal RAM, about 600 bytes a
// read, and twenty of them would sit there through a whole game.
class HeldRead {
 public:
  GameSnapshot game;
  uint32_t read_ms{0};
  // Favorite teams only: the read also asked ESPN for the team's game, and
  // what its look-ahead found (Job::lookahead).
  bool team_read{false};
  int8_t lookahead{0};

  void put(GameSnapshot &g) {
    std::swap(this->game, g);
    std::vector<SoccerGoal> &goals = this->game.soc.goals;
    this->goals_.reserve(goals.size());
    for (SoccerGoal &goal : goals)
      this->goals_.push_back(std::move(goal));
    std::vector<SoccerGoal>().swap(goals);
    size_t bytes = 0;
    this->each_text_([&](std::string &s) { bytes += 2 + s.size(); });
    this->text_.reserve(bytes);
    this->each_text_([&](std::string &s) {
      const uint16_t n = (uint16_t) (s.size() < UINT16_MAX ? s.size() : UINT16_MAX);
      this->text_.push_back((char) (n & 0xFF));
      this->text_.push_back((char) (n >> 8));
      this->text_.append(s.data(), n);
      std::string().swap(s);  // gives its memory back; clear() would keep it
    });
  }
  // The game whole again, for the board.
  void unpack() {
    size_t at = 0;
    this->each_text_([&](std::string &s) {
      const size_t n = (uint8_t) this->text_[at] | (size_t) (uint8_t) this->text_[at + 1] << 8;
      s.assign(this->text_.data() + at + 2, n);
      at += 2 + n;
    });
    for (SoccerGoal &goal : this->goals_)
      this->game.soc.goals.push_back(std::move(goal));
    PsVector<SoccerGoal>().swap(this->goals_);
    PsString().swap(this->text_);
  }

 private:
  // Every string of the game. One missing here still comes through whole,
  // only from internal RAM (test_tv_delay.cpp counts them).
  template<class F> void each_text_(F f) {
    GameSnapshot &g = this->game;
    std::string *const all[] = {
        &g.event_id,         &g.short_detail,     &g.display_clock,      &g.team_abbr,        &g.opp_abbr,
        &g.team_record,      &g.opp_record,       &g.team_color,         &g.opp_color,        &g.team_logo,
        &g.opp_logo,         &g.last_play,        &g.down_distance,      &g.short_down_distance, &g.drive,
        &g.odds,             &g.over_under,       &g.tv,                 &g.venue,            &g.play_type,
        &g.play_athlete,     &g.headline,         &g.team_leader,        &g.opp_leader,       &g.weather,
        &g.venue_place,      &g.game_name,        &g.mlb.batter,         &g.mlb.pitcher,      &g.mlb.team_probable,
        &g.mlb.opp_probable, &g.mlb.series,       &g.mlb.play_type,      &g.soc.status,       &g.soc.last_event,
        &g.soc.team_form,    &g.soc.opp_form,     &g.soc.team_line,      &g.soc.draw_line,    &g.soc.opp_line,
        &g.soc.team_possession, &g.soc.opp_possession, &g.soc.note,      &g.nba.series,       &g.nba.team_scorer,
        &g.nba.opp_scorer,   &g.nhl.series,
    };
    for (std::string *s : all)
      f(*s);
    for (SoccerGoal &goal : this->goals_) {
      f(goal.clock);
      f(goal.name);
    }
  }

  PsString text_;
  PsVector<SoccerGoal> goals_;
};

class TvHold {
 public:
  int delay() const { return this->delay_; }
  TvSync sync() const { return this->sync_; }
  // Goes up with each step of the sync, the same one again included.
  uint32_t steps() const { return this->steps_; }
  // What tv_pick chooses from. PICK: the plays from the 90 s before the
  // press, newest first. WAITING: the ones since, oldest first, so a play
  // keeps its number when the next one comes in.
  size_t picks() const {
    return this->sync_ == TvSync::PICK ? this->pick_n_ : this->sync_ == TvSync::WAITING ? this->since_() : 0;
  }
  const TvPlay &pick_at(size_t i) const {
    return this->sync_ == TvSync::WAITING ? this->log_[this->log_n_ - this->since_() + i] : this->picks_[i];
  }
  // SET and AHEAD: the play it went by.
  const TvPlay &matched() const { return this->matched_; }
  // Whole seconds from a play's read to the press, less than 0 for a play
  // that came after it. Never 0, which as a delay is off.
  int ago(const TvPlay &e) const {
    const int32_t ms = (int32_t) (this->tap_ms_ - e.ms);
    return ms < -1000 || ms >= 1000 ? (int) (ms / 1000) : ms < 0 ? -1 : 1;
  }
  // The two teams of the game at the press.
  const char *away() const { return this->tap_away_; }
  const char *home() const { return this->tap_home_; }
  size_t held() const { return this->count_; }

  // Takes effect at the next due(): a shorter delay lets go of what is old
  // enough now.
  void set_delay(uint8_t seconds) {
    this->delay_ = seconds;
    if (seconds == 0 && this->sync_ == TvSync::SET)
      this->step_(TvSync::IDLE);  // turned off: no longer synced to anything
  }

  // A read of the board's game, with the game the board shows now. True when
  // it was taken and waits its turn (g is then empty); false when it goes on
  // the board at once: no delay, the first read since the board changed
  // games, or a game that isn't on.
  bool read(const GameSnapshot &board, GameSnapshot &g, uint32_t now, bool team_read = false, int lookahead = 0) {
    if (!this->follows(board) || !this->same_(g)) {
      this->start(g);
      return false;
    }
    if (this->log_read_(g, now) && this->sync_ == TvSync::WAITING)
      this->step_(TvSync::WAITING);  // one more to pick from
    this->saw_(g);
    if (this->delay_ == 0) {
      this->drop_all_();
      return false;
    }
    if (this->count_ == 0 && board.state != GameState::IN && g.state != GameState::IN)
      return false;
    if (this->slots_.empty())
      this->slots_ = PsVector<HeldRead>(kTvHeldMax);
    // Full only when Refresh Now is tapped over and over. This read takes the
    // place of the newest one: were it the oldest that went, none would ever
    // get old enough and the board would stand still.
    if (this->count_ == kTvHeldMax)
      reset_in_place(this->at_(--this->count_));
    HeldRead &h = this->at_(this->count_++);
    h.put(g);
    h.read_ms = now;
    h.team_read = team_read;
    h.lookahead = (int8_t) lookahead;
    return true;
  }

  // The first read of a game, on the board already: the next ones wait. For
  // one that took the board without going through read().
  void start(const GameSnapshot &g) {
    this->forget();
    this->event_ = g.event_id;
    this->team_ = g.team_id;
    this->score_play_ = g.play_value > 0 ? play_key_(g) : 0;  // its points are in the score already
    this->saw_(g);
  }

  // The newest read that has waited out the delay, whole again, or null. The
  // older ones are gone. pop() after it is on the board.
  HeldRead *due(uint32_t now) {
    size_t n = 0;
    while (n < this->count_ && now - this->at_(n).read_ms >= (uint32_t) this->delay_ * 1000)
      n++;
    if (n == 0)
      return nullptr;
    while (n-- > 1)
      this->pop();
    this->at_(0).unpack();
    return &this->at_(0);
  }
  void pop() {
    if (this->count_ == 0)
      return;
    reset_in_place(this->at_(0));
    this->head_ = (this->head_ + 1) % kTvHeldMax;
    if (--this->count_ == 0 && this->delay_ == 0)
      this->drop_all_();
  }

  // Whether what waits here is for the game on the board. Not once the board
  // moved on: a rotation, another favorite, a new pick.
  bool follows(const GameSnapshot &board) const {
    return board.valid && !this->event_.empty() && this->same_(board);
  }
  // The board moved on: its reads are for a game that isn't up, and the next
  // game's first read shows at once.
  void forget() {
    this->drop_all_();
    this->event_.clear();
    this->log_n_ = 0;
    this->tap_here_ = false;
    this->end_asked_ = false;
    // Which play? can still be answered: its list is from before the press.
    if (this->sync_ == TvSync::WAITING)
      this->step_(TvSync::NONE);
  }

  // What the newest read said, for how soon to read again: a final waiting
  // here is read like a final, not every 10 s.
  GameState newest(GameState board) const { return this->count_ != 0 ? this->state_ : board; }
  // The game is over and the board doesn't show it yet: Live games stays on it
  // until it does (gameday.cpp start_job_).
  bool final_waits(const GameSnapshot &board) const {
    return this->count_ != 0 && this->state_ == GameState::POST && board.state != GameState::POST;
  }
  // A Live games scan is back. listed: the board's game is among the live
  // ones. True to stay on a game that isn't and read it, so one that ended
  // since its last read still gets its waiting scores, its final and its win
  // up. With a delay for any game, without one for a favorite's (fav), which
  // Favorites take over keeps up until it ends. Once until it is listed
  // again: a game that reads as still on is left out of the list for another
  // reason, and Switch every may leave it.
  bool stay_for_end(const GameSnapshot &board, bool fav, bool listed) {
    if (listed)
      this->end_asked_ = false;
    if (listed || (this->delay_ == 0 && !fav) || board.state != GameState::IN || !this->follows(board))
      return false;
    if (this->final_waits(board))
      return true;
    const bool first = !this->end_asked_;
    this->end_asked_ = true;
    return first;
  }
  // The game being held back, "" with the delay off.
  const char *event() const { return this->delay_ != 0 ? this->event_.c_str() : ""; }

  // "My TV just showed it": by the newest play. With none it waits for one.
  void press(uint32_t now) {
    this->before_ = this->delay_;
    this->tap_ms_ = now;
    this->tap_here_ = !this->event_.empty();
    memcpy(this->tap_away_, this->away_, sizeof(this->away_));
    memcpy(this->tap_home_, this->home_, sizeof(this->home_));
    this->pick_n_ = 0;
    for (size_t i = this->log_n_; i-- > 0 && now - this->log_[i].ms < kTvSyncMs;)
      this->picks_[this->pick_n_++] = this->log_[i];
    if (this->pick_n_ == 0)
      this->wait_(now);
    else
      this->set_(this->picks_[0]);
  }
  // Wrong play? The delay goes back, and the owner says which it was.
  void reject(uint32_t now) {
    if (this->sync_ != TvSync::SET)
      return;
    this->asked_ms_ = now;
    this->delay_ = this->before_;
    this->step_(TvSync::PICK);
  }
  // Which play, by its place in the list; -1 for one the panel hasn't read yet.
  void pick(int i, uint32_t now) {
    if (i >= (int) this->picks())
      return;
    if (this->sync_ == TvSync::WAITING && i >= 0)
      this->ahead_(this->pick_at(i));
    else if (this->sync_ == TvSync::PICK && i >= 0)
      this->set_(this->pick_at(i));
    else if (this->sync_ == TvSync::PICK)
      this->wait_(now);
  }
  // Stops asking or waiting. The delay stays as it is.
  void cancel() {
    if (this->sync_ != TvSync::IDLE)
      this->step_(TvSync::IDLE);
  }
  // Each loop pass, with the game on the board.
  void tick(const GameSnapshot &board, uint32_t now) {
    if (!this->event_.empty() && !this->follows(board))
      this->forget();
    if (this->sync_ == TvSync::WAITING && now - this->tap_ms_ >= kTvSyncMs)
      this->step_(TvSync::NONE);
    if (this->sync_ == TvSync::PICK && now - this->asked_ms_ >= kTvPickMs)
      this->step_(TvSync::IDLE);
  }

 private:
  HeldRead &at_(size_t i) { return this->slots_[(this->head_ + i) % kTvHeldMax]; }
  // The same game seen from the same side: two favorites can play each other.
  bool same_(const GameSnapshot &g) const { return g.event_id == this->event_ && g.team_id == this->team_; }
  void saw_(const GameSnapshot &g) {
    this->us_ = g.team_score;
    this->them_ = g.opp_score;
    this->state_ = g.state;
    this->period_ = g.period;
    this->break_ = ha_at_break(g);
    if (!g.last_play.empty())
      this->play_ = play_key_(g);
    snprintf(this->away_, sizeof(this->away_), "%s", (g.team_home ? g.opp_abbr : g.team_abbr).c_str());
    snprintf(this->home_, sizeof(this->home_), "%s", (g.team_home ? g.team_abbr : g.opp_abbr).c_str());
  }
  // ESPN's id, which stays when it rewrites the words; the words when it has none.
  static int64_t play_key_(const GameSnapshot &g) {
    if (g.play_id != 0)
      return g.play_id;
    uint32_t h = 2166136261u;
    for (char c : g.last_play)
      h = (h ^ (uint8_t) c) * 16777619u;
    return (int64_t) h + 1;
  }
  // Keeps what this read brought that the TV shows too, one line a read: a
  // score, else a break or the end, else a play, else a new period. False
  // when it brought none.
  bool log_read_(const GameSnapshot &g, uint32_t now) {
    const int ours = g.team_score - this->us_, theirs = g.opp_score - this->them_;
    const bool scored = ours > 0 || theirs > 0, both = ours > 0 && theirs > 0;
    // A substitution isn't what an owner taps on.
    const bool words = !g.last_play.empty() && !(g.sport == Sport::BASKETBALL && basketball_junk_play(g));
    const int64_t key = words ? play_key_(g) : 0;
    const bool over = this->state_ == GameState::IN && g.state == GameState::POST;
    if (!scored && !over && g.state != GameState::IN)
      return false;
    std::string text;
    const char *kind = "play";
    if (scored) {
      kind = "score";
      // The play's own words when it is the one that scored: ESPN's score can
      // come a read before or after its play.
      if (words && g.play_value > 0 && key != this->score_play_) {
        text = tv_play_text(g);
        this->score_play_ = key;
      }
#if LEAGUE_UFL()
      const std::string at = g.ufl ? clock_text(g) : std::string();
      if (text.empty() && ours + theirs == 3 && !at.empty() && at == this->td_at_)
        text = (ours > 0 ? g.team_abbr : g.opp_abbr) + " 3-point try";
      snprintf(this->td_at_, sizeof(this->td_at_), "%s", ours + theirs == 6 ? at.c_str() : "");
#endif
      if (text.empty())
        text = both ? "New score"
                    : (ours > 0 ? g.team_abbr : g.opp_abbr) + " " +
                          tv_score_word(g.sport, football_points(g, ours > 0 ? ours : theirs));
    } else if (over || (ha_at_break(g) && !this->break_)) {
      kind = "period";
      text = ha_period_text(g);
    } else if (words && key != this->play_) {
      text = tv_play_text(g);
    } else if (g.period > this->period_ && !ha_at_break(g)) {
      kind = "period";
      text = ha_period_text(g);
    }
    if (text.empty())
      return false;
    if (this->log_n_ == kTvPlayMax) {
      memmove(this->log_, this->log_ + 1, sizeof(TvPlay) * (kTvPlayMax - 1));
      this->log_n_--;
    }
    TvPlay &e = this->log_[this->log_n_++];
    e.ms = now;
    e.away = (int16_t) (g.team_home ? g.opp_score : g.team_score);
    e.home = (int16_t) (g.team_home ? g.team_score : g.opp_score);
    e.kind = kind;
    snprintf(e.text, sizeof(e.text), "%s", text.c_str());
    const std::string clock = clock_text(g);
    snprintf(e.clock, sizeof(e.clock), "%s", clock == text ? "" : clock.c_str());  // "Halftime" once
    snprintf(e.down, sizeof(e.down), "%s", !strcmp(kind, "play") ? g.down_distance.c_str() : "");
    snprintf(e.team, sizeof(e.team), "%s", scored && !both ? (ours > 0 ? g.team_abbr : g.opp_abbr).c_str() : "");
    return true;
  }
  // How many in the log came after the press.
  size_t since_() const {
    size_t n = 0;
    while (this->tap_here_ && n < this->log_n_ && (int32_t) (this->log_[this->log_n_ - 1 - n].ms - this->tap_ms_) > 0)
      n++;
    return n;
  }
  void step_(TvSync to) {
    this->sync_ = to;
    this->steps_++;
  }
  void set_(const TvPlay &e) {
    this->matched_ = e;
    this->delay_ = (uint8_t) this->ago(e);
    this->step_(TvSync::SET);
  }
  void ahead_(const TvPlay &e) {
    this->matched_ = e;
    this->delay_ = 0;
    this->step_(TvSync::AHEAD);
  }
  // The play on the TV isn't one from before the press: the ones after it
  // are listed until the owner picks one or kTvSyncMs is up.
  void wait_(uint32_t now) {
    const bool on = this->tap_here_ && now - this->tap_ms_ < kTvSyncMs &&
                    (this->state_ == GameState::IN || this->since_() != 0);
    this->step_(on ? TvSync::WAITING : TvSync::NONE);
  }
  void drop_all_() {
    if (this->slots_.empty())
      return;
    PsVector<HeldRead>().swap(this->slots_);
    this->head_ = this->count_ = 0;
  }

  PsVector<HeldRead> slots_;  // a ring, made with the first read held
  size_t head_{0}, count_{0};
  std::string event_;  // the game the reads are of, "" for none
  uint32_t team_{0};
  // What its newest read said, held or not.
  int us_{0}, them_{0};
  GameState state_{GameState::NOT_FOUND};
  int period_{0};
  bool break_{false};
  int64_t play_{0};
  int64_t score_play_{0};  // the play the latest score took its words from
#if LEAGUE_UFL()
  char td_at_[16]{};  // the clock at a touchdown that was the latest score, for its try (read_try)
#endif
  char away_[8]{}, home_[8]{};
  TvPlay log_[kTvPlayMax];  // its plays, oldest first
  size_t log_n_{0};
  TvPlay picks_[kTvPlayMax];  // the ones before the press, newest first
  size_t pick_n_{0};
  TvPlay matched_{};
  uint32_t tap_ms_{0};    // the press
  uint32_t asked_ms_{0};  // Wrong play?, which can come long after it
  bool tap_here_{false};  // it was for the game the reads are of
  bool end_asked_{false};  // stay_for_end() was true since a scan last listed this game
  char tap_away_[8]{}, tap_home_[8]{};
  uint8_t before_{0};  // the delay before the press
  uint32_t steps_{0};
  TvSync sync_{TvSync::IDLE};
  uint8_t delay_{0};
};

}  // namespace espn
