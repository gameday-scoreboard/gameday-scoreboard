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
#include "in_place.h"
#include "psram.h"

namespace espn {

// A live game is read every 10 s, so the longest delay (set_request.h
// kTvDelayMaxSeconds, 90 s) is nine reads.
constexpr size_t kTvHeldMax = 10;
// The sync button goes by scores this recent, or waits this long for one.
constexpr uint32_t kTvSyncMs = 90 * 1000;
// Which score? stays up this long for an answer.
constexpr uint32_t kTvPickMs = 5 * 60 * 1000;
constexpr size_t kTvScoreMax = 16;  // set_request.h kTvPickMax

struct PrefsTv {
  uint8_t delay;  // seconds, 0 = off
  uint8_t spare[3];
} __attribute__((packed));
static_assert(sizeof(PrefsTv) == 4,
              "PrefsTv is saved: a new size needs a new preference key or a migration, not a new number");

// Where "My TV just showed it" stands.
enum class TvSync : uint8_t {
  IDLE,     // not pressed since the panel started, or canceled
  WAITING,  // no score yet: up to kTvSyncMs from the press for one
  PICK,     // several scores came in before the press: the owner says which
  SET,      // the delay is the time from the panel's read of that score to the press
  AHEAD,    // the score came after the press, so the TV is ahead: the delay is off
  NONE,     // no score to go by
};

inline const char *tv_sync_word(TvSync s) {
  static constexpr const char *kWords[] = {"idle", "waiting", "pick", "set", "ahead", "none"};
  return kWords[(uint8_t) s];
}

// A score the panel read, before any delay.
struct TvScore {
  uint32_t ms;  // when it was read
  int16_t away, home;
  const char *kind;  // what the points were, "" when the feed can't say
  char team[8];      // who scored, "" when both did between two reads
};

// What the points between two reads were. Six to eight is a touchdown, with
// or without the try; two can be a try or a safety.
inline const char *tv_score_kind(Sport sport, int points) {
  switch (sport) {
    case Sport::FOOTBALL:
      return points >= 6 && points <= 8 ? "touchdown" : points == 3 ? "field goal" : points == 1 ? "extra point" : "";
    case Sport::BASEBALL:
      return "run";
    case Sport::BASKETBALL:
      return "basket";
    case Sport::HOCKEY:
    case Sport::SOCCER:
      return "goal";
    default:
      return "";
  }
}

// One read waiting for its turn. Its text is packed into one block in PSRAM:
// a GameSnapshot's own strings come out of internal RAM, about 600 bytes a
// read, and ten of them would sit there through a whole game.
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
  // PICK: the scores from the 90 s before the press, newest first.
  size_t picks() const { return this->sync_ == TvSync::PICK ? this->pick_n_ : 0; }
  const TvScore &pick_at(size_t i) const { return this->picks_[i]; }
  // SET and AHEAD: the score it went by.
  const TvScore &matched() const { return this->matched_; }
  // Whole seconds from a score's read to the press, less than 0 for a score
  // that came after it. Never 0, which as a delay is off.
  int ago(const TvScore &e) const {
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
      this->forget();
      this->event_ = g.event_id;
      this->team_ = g.team_id;
      this->saw_(g);
      return false;
    }
    const int ours = g.team_score - this->us_, theirs = g.opp_score - this->them_;
    if (ours > 0 || theirs > 0) {
      this->log_score_(g, ours, theirs, now);
      if (this->sync_ == TvSync::WAITING)
        this->ahead_(this->log_[this->log_n_ - 1]);
    }
    this->saw_(g);
    if (this->delay_ == 0) {
      this->drop_all_();
      return false;
    }
    if (this->count_ == 0 && board.state != GameState::IN && g.state != GameState::IN)
      return false;
    if (this->slots_.empty())
      this->slots_ = PsVector<HeldRead>(kTvHeldMax);
    // Full only when Refresh Now is tapped over and over: the oldest goes, so
    // the board waits for the next one and the newest is never lost.
    if (this->count_ == kTvHeldMax)
      this->pop();
    HeldRead &h = this->at_(this->count_++);
    h.put(g);
    h.read_ms = now;
    h.team_read = team_read;
    h.lookahead = (int8_t) lookahead;
    return true;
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
    if (this->sync_ == TvSync::WAITING || this->sync_ == TvSync::PICK)
      this->step_(TvSync::NONE);
  }

  // What the newest read said, for how soon to read again: a final waiting
  // here is read like a final, not every 10 s.
  GameState newest(GameState board) const { return this->count_ != 0 ? this->state_ : board; }
  // The game being held back, "" with the delay off.
  const char *event() const { return this->delay_ != 0 ? this->event_.c_str() : ""; }

  // "My TV just showed it".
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
    else if (this->pick_n_ == 1)
      this->set_(this->picks_[0]);
    else
      this->step_(TvSync::PICK);
  }
  // Which score? -1 for one the panel hasn't read yet.
  void pick(int i, uint32_t now) {
    if (this->sync_ != TvSync::PICK || i >= (int) this->pick_n_)
      return;
    if (i < 0)
      this->wait_(now);
    else
      this->set_(this->picks_[i]);
  }
  // Not this one? The delay goes back, and the wait counts from the press.
  void reject(uint32_t now) {
    if (this->sync_ != TvSync::SET)
      return;
    this->delay_ = this->before_;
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
    if (this->sync_ == TvSync::PICK && now - this->tap_ms_ >= kTvPickMs)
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
    snprintf(this->away_, sizeof(this->away_), "%s", (g.team_home ? g.opp_abbr : g.team_abbr).c_str());
    snprintf(this->home_, sizeof(this->home_), "%s", (g.team_home ? g.team_abbr : g.opp_abbr).c_str());
  }
  void log_score_(const GameSnapshot &g, int ours, int theirs, uint32_t now) {
    if (this->log_n_ == kTvScoreMax) {
      memmove(this->log_, this->log_ + 1, sizeof(TvScore) * (kTvScoreMax - 1));
      this->log_n_--;
    }
    TvScore &e = this->log_[this->log_n_++];
    e.ms = now;
    e.away = (int16_t) (g.team_home ? g.opp_score : g.team_score);
    e.home = (int16_t) (g.team_home ? g.team_score : g.opp_score);
    const bool both = ours > 0 && theirs > 0;
    e.kind = both ? "" : tv_score_kind(g.sport, ours > 0 ? ours : theirs);
    snprintf(e.team, sizeof(e.team), "%s", both ? "" : (ours > 0 ? g.team_abbr : g.opp_abbr).c_str());
  }
  void step_(TvSync to) {
    this->sync_ = to;
    this->steps_++;
  }
  void set_(const TvScore &e) {
    this->matched_ = e;
    this->delay_ = (uint8_t) this->ago(e);
    this->step_(TvSync::SET);
  }
  void ahead_(const TvScore &e) {
    this->matched_ = e;
    this->delay_ = 0;
    this->step_(TvSync::AHEAD);
  }
  // The score on the TV isn't one from before the press. The first one after
  // it may be here already, when the owner took a while to say so.
  void wait_(uint32_t now) {
    for (size_t i = 0; this->tap_here_ && i < this->log_n_; i++) {
      const int32_t after = (int32_t) (this->log_[i].ms - this->tap_ms_);
      if (after > 0 && after < (int32_t) kTvSyncMs)
        return this->ahead_(this->log_[i]);
    }
    const bool on = this->tap_here_ && this->state_ == GameState::IN && now - this->tap_ms_ < kTvSyncMs;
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
  int us_{0}, them_{0};  // its score in the newest read, held or not
  GameState state_{GameState::NOT_FOUND};
  char away_[8]{}, home_[8]{};
  TvScore log_[kTvScoreMax];  // its scores, oldest first
  size_t log_n_{0};
  TvScore picks_[kTvScoreMax];
  size_t pick_n_{0};
  TvScore matched_{};
  uint32_t tap_ms_{0};    // the press
  bool tap_here_{false};  // it was for the game the reads are of
  char tap_away_[8]{}, tap_home_[8]{};
  uint8_t before_{0};  // the delay before the press
  uint32_t steps_{0};
  TvSync sync_{TvSync::IDLE};
  uint8_t delay_{0};
};

}  // namespace espn
