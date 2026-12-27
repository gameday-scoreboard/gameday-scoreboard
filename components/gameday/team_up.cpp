// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// Team up on the panel (team_up.h has the rules): the socket, this panel's
// own claim, and what the picks and the celebrations do with the others'.
// Everything here runs on the main loop.
#include "gameday.h"

#include <cerrno>

#include "esphome/components/network/util.h"
#include "esphome/components/socket/socket.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

#include "team_up.h"

namespace esphome {
namespace gameday {

// A panel that holds its game for the TV tells of a score that much later.
static_assert(::espn::kTeamHeardKeepMs >= ::espn::kTvDelayMaxSeconds * 1000u + 20000u,
              "a score told after the longest TV delay is still one celebrated here");

static const char *const TAG = "gameday.team";

static constexpr uint32_t kTeamTickMs = 50;          // how often the socket is looked at
static constexpr int kTeamReads = 16;                // notes read in one look, so a flood can't hold the loop
static constexpr uint32_t kTeamRepickMs = 3000;      // between two tries at another game
static constexpr uint32_t kTeamStateMs = 1000;       // the state document follows the others at most this often
static constexpr uint32_t kTeamListMs = 60 * 1000;   // a scan's list of live games is picked from this long
static constexpr uint32_t kTeamSocketMs = 30 * 1000; // a socket that wouldn't open is tried again after this
// A note can be lost on Wi-Fi, so a score goes out five times: with three in ten
// lost, a panel misses all of them once in about 400 scores.
static constexpr uint32_t kTeamScoreAgainMs[] = {0, 250, 700, 1400, 2200};

// About 2 KB in PSRAM, made only once Team up is first on.
struct GamedayComponent::TeamRun {
  ::espn::TeamKey key;
  ::espn::Teammates mates;
  ::espn::TeamScores scores;
  ::espn::GameClaim claim;
  std::unique_ptr<socket::UDPSocket> sock;
  uint32_t sock_ms{0};    // when opening it last failed, 0 for never
  uint32_t tick_ms{0};
  uint32_t beat_ms{0};    // the last beat sent
  uint32_t sent_ms{0};    // the last note of any kind
  uint32_t seq{0};
  uint32_t beats{0};      // sent since boot, for whose turn it is to get one straight
  uint32_t hello{0};      // a panel another one told of: the next note goes there too
  bool ask{false};        // the next beat asks the others to answer
  bool news{false};       // something to say before the next beat is due
  bool extra{false};      // every live game is another panel's: this one shows finals
  bool repick{false};     // the next job picks again
  uint32_t repick_ms{0};
  bool dirty{false};      // the state document is behind
  uint32_t state_ms{0};
  ::espn::TeamScore out;  // the score being sent
  uint32_t out_ms{0};
  bool out_ours{false};
  uint8_t out_n{0xFF};    // how many times it went; past the list, nothing to send
  ::espn::TeamScore next; // another panel's score, waiting for its turn in the row
  uint32_t next_ms{0};    // when it plays
  int8_t next_sweep{0};   // the side it comes in from (CelebPlan::sweep)
  bool next_on{false};
  bool next_gray{false};  // it was scored on one of this panel's teams
  bool unsent{false};     // said once: a note this panel couldn't send
  bool other_word{false}; // said once: a panel here signs with another word
  bool changed{false};    // the others changed since the last look at the picks
  char host[::espn::kNickMax + 1]{};  // this panel's name while the owner gave it none
};

void GamedayComponent::load_team_() {
  this->team_.pref = global_preferences->make_preference<::espn::PrefsTeam>(fnv1_hash("gameday_team_v1"));
  ::espn::PrefsTeam p{};
  if (!this->team_.pref.load(&p) || p.mode >= ::espn::kTeamUpCount || strnlen(p.word, sizeof(p.word)) >= sizeof(p.word))
    p = ::espn::PrefsTeam{};
  this->team_.mode = (::espn::TeamUp) p.mode;
  this->team_.word_set = p.word[0] != '\0';
  this->team_.answered = p.answered == 1 || this->team_.mode != ::espn::TeamUp::OFF;
  if (this->team_.mode != ::espn::TeamUp::OFF)
    this->team_run_()->key = ::espn::team_key(p.word);
}

GamedayComponent::TeamRun *GamedayComponent::team_run_() {
  if (this->team_.run == nullptr) {
    this->team_.run = &psram_object<TeamRun>();
    get_mac_address_raw(this->team_.run->mates.me.b);
    strncpy(this->team_.run->host, this->hostname().c_str(), ::espn::kNickMax);
  }
  return this->team_.run;
}

void GamedayComponent::set_team_(int mode, const std::string *word, int answered) {
  ::espn::PrefsTeam p{};
  if (!this->team_.pref.load(&p))
    p = ::espn::PrefsTeam{};
  const ::espn::PrefsTeam before = p;
  if (mode >= 0)
    p.mode = (uint8_t) mode;
  if (word != nullptr) {
    memset(p.word, 0, sizeof(p.word));
    memcpy(p.word, word->data(), std::min(word->size(), sizeof(p.word) - 1));
  }
  p.answered = ::espn::team_answered(p, before, answered);
  if (memcmp(&p, &before, sizeof(p)) == 0)
    return;
  this->team_.answered = p.answered == 1;
  this->team_.pref.save(&p);
  this->sync_prefs_();  // written now, so a power cut within the minute keeps it
  if (p.mode == before.mode && memcmp(p.word, before.word, sizeof(p.word)) == 0)
    return;  // only that it was answered
  const ::espn::TeamUp was = this->team_.mode;
  this->team_.mode = (::espn::TeamUp) p.mode;
  this->team_.word_set = p.word[0] != '\0';
  ESP_LOGI(TAG, "Team up: %s%s", ::espn::team_up_word(this->team_.mode), this->team_.word_set ? ", with a team word" : "");
  if (this->team_.mode == ::espn::TeamUp::OFF && this->team_.run == nullptr)
    return;
  TeamRun *t = this->team_run_();
  if (this->team_.mode == ::espn::TeamUp::OFF || memcmp(p.word, before.word, sizeof(p.word)) != 0) {
    this->team_leave_();  // signed with the old word, so the panels that know it hear it
    t->other_word = false;
  }
  // Also with the word unchanged: one set while Team up was off has no key yet.
  t->key = ::espn::team_key(p.word);
  if (was == ::espn::TeamUp::SPLIT && this->team_.mode != ::espn::TeamUp::SPLIT && t->extra) {
    t->extra = false;
    t->repick = true;  // the live games are this panel's to pick again
    this->schedule_next_(0);
  }
  t->news = true;
}

// Off, a new word, a shutdown: the others take over at once instead of
// waiting for this one to go quiet.
void GamedayComponent::team_leave_() {
  TeamRun *t = this->team_.run;
  if (t == nullptr)
    return;
  if (t->sock != nullptr) {
    ::espn::TeamNote note;
    note.kind = ::espn::NoteKind::BYE;
    this->team_send_(note);
    t->sock.reset();
  }
  t->mates.clear();
  t->claim = {};
  t->next_on = false;
  t->dirty = true;
}

bool GamedayComponent::team_open_() {
  TeamRun *t = this->team_.run;
  t->sock = socket::socket_udp(AF_INET, IPPROTO_IP);
  int on = 1;
  struct sockaddr_storage any {};
  const socklen_t len = socket::set_sockaddr((struct sockaddr *) &any, sizeof(any), "0.0.0.0", ::espn::kTeamPort);
  if (t->sock == nullptr || t->sock->setblocking(false) != 0 ||
      t->sock->setsockopt(SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) != 0 ||
      t->sock->setsockopt(SOL_SOCKET, SO_BROADCAST, &on, sizeof(on)) != 0 || len == 0 ||
      t->sock->bind((struct sockaddr *) &any, len) != 0) {
    ESP_LOGW(TAG, "Team up: no socket (errno %d), trying again in %u s", errno, (unsigned) (kTeamSocketMs / 1000));
    t->sock.reset();
    t->sock_ms = ::espn::ms_stamp(millis());
    return false;
  }
  t->sock_ms = 0;
  t->ask = true;
  t->news = true;
  return true;
}

// To every panel by broadcast, and straight to those already heard: all of
// them, or with a quiet beat the ones whose turn it is.
void GamedayComponent::team_send_(::espn::TeamNote &note, bool all) {
  TeamRun *t = this->team_.run;
  note.from = t->mates.me;
  note.time = (uint32_t) this->time_->timestamp_now();
  note.seq = ++t->seq;
  uint8_t buf[::espn::kNoteMax];
  const size_t n = ::espn::note_write(note, t->key, buf);
  struct sockaddr_storage to {};
  const socklen_t len =
      socket::set_sockaddr((struct sockaddr *) &to, sizeof(to), "255.255.255.255", ::espn::kTeamPort);
  // One that doesn't go out is a lost note like any other; the first is said, since the panel is on its own if none do.
  if (t->sock->sendto(buf, n, 0, (struct sockaddr *) &to, len) < 0 && !t->unsent) {
    t->unsent = true;
    ESP_LOGW(TAG, "Team up: a note didn't go out (errno %d)", errno);
  }
  struct sockaddr_in one {};
  one.sin_family = AF_INET;
  one.sin_port = htons(::espn::kTeamPort);
  for (size_t i = 0; i < t->mates.size(); i++) {
    if (t->mates.at(i).addr == 0 || (!all && !t->mates.direct(i, t->beats)))
      continue;
    one.sin_addr.s_addr = t->mates.at(i).addr;
    t->sock->sendto(buf, n, 0, (struct sockaddr *) &one, sizeof(one));
  }
  if (t->hello != 0) {
    one.sin_addr.s_addr = t->hello;
    t->hello = 0;
    t->sock->sendto(buf, n, 0, (struct sockaddr *) &one, sizeof(one));
  }
  t->sent_ms = millis();
}

// The game this panel has on its board, and why. None while nobody can see
// it (team_has_board()).
::espn::GameClaim GamedayComponent::team_claim_() const {
  ::espn::GameClaim c;
  if (!::espn::team_has_board(this->standby_, this->showing_ == ::espn::Showing::BOARD, this->demo_playing_(),
                              this->keep_up()))
    return c;
  if (this->favorites_mode_()) {
    if (!this->fav_locked_ || this->fav_shown_ < 0 || this->fav_shown_ >= (int) this->fav_.size() ||
        !this->game_.valid)
      return c;
    c.league = (uint8_t) this->fav_[this->fav_shown_].team->league;
    c.event = ::espn::event_number(this->game_.event_id);
    c.rank = this->fav_shown_ == this->fav_pinned_ ? ::espn::ClaimRank::PINNED : ::espn::ClaimRank::FAVORITE;
  } else if (this->live_mode_() && this->schedule_.valid && !this->live_none_ && !this->live_fallback_ &&
             !this->recap_on_) {
    c.league = this->schedule_.league;
    c.event = ::espn::event_number(this->schedule_.event_id);
    c.rank = this->live_fav_ >= 0 ? ::espn::ClaimRank::FAVORITE : ::espn::ClaimRank::PICK;
  }
  if (c.event == 0)
    return {};
  if (this->game_.valid) {
    c.left = this->game_.team_id;
    c.right = this->game_.opp_id;
  }
  return c;
}

void GamedayComponent::team_hear_(uint32_t now, int64_t epoch) {
  TeamRun *t = this->team_.run;
  uint8_t buf[::espn::kNoteMax * 2];
  for (int i = 0; i < kTeamReads; i++) {
    struct sockaddr_in who {};
    socklen_t who_len = sizeof(who);
    const ssize_t n = t->sock->recvfrom(buf, sizeof(buf), (struct sockaddr *) &who, &who_len);
    if (n < 0)
      return;
    ::espn::TeamNote note;
    const ::espn::NoteRead read = ::espn::note_read(buf, (size_t) n, t->key, note);
    if (read == ::espn::NoteRead::OTHER_WORD && !t->other_word) {
      t->other_word = true;
      ESP_LOGI(TAG, "Team up: a panel here uses another team word; its notes are left alone");
    }
    if (read != ::espn::NoteRead::OK)
      continue;
    const size_t before = t->mates.size();
    const ::espn::Teammates::Heard heard = t->mates.hear(note, now, epoch, who.sin_addr.s_addr);
    if (heard == ::espn::Teammates::Heard::NOTHING)
      continue;
    if (note.ask)
      t->news = true;
    if (const uint32_t to = t->mates.hello(note, who.sin_addr.s_addr); to != 0)
      t->hello = to;
    if (heard == ::espn::Teammates::Heard::CHANGED)
      t->dirty = t->changed = true;
    if (t->mates.size() != before)
      ESP_LOGI(TAG, "Team up: a panel %s, %u with this one", t->mates.size() > before ? "joined" : "left",
               (unsigned) t->mates.size() + 1);
    if (note.kind == ::espn::NoteKind::SCORE)
      this->team_take_(note, now);
  }
}

const char *GamedayComponent::team_name_() const {
  return this->nick_.empty() ? this->team_.run->host : this->nick_.c_str();
}

bool GamedayComponent::team_can_play_(uint32_t now) {
  // Nor over a win that has the screen for its ten seconds (win_turn.h)
  return !this->sport_.wins.on &&
         ::espn::team_can_play(this->screen_dark(), this->board_page_up_(), this->splash_ms_, now);
}

bool GamedayComponent::team_follows_(uint8_t league, uint32_t id) const {
  for (const auto &e : this->fav_)
    if (!e.solo && ::espn::same_clubs((uint8_t) e.team->league, league) && e.team->espn_id == id)
      return true;
  return false;
}

// A score every panel should hear of.
void GamedayComponent::team_say_(const ::espn::TeamScore &s, bool ours, uint32_t now) {
  TeamRun *t = this->team_.run;
  t->out = s;
  t->out_ours = ours;
  t->out_ms = now;
  t->out_n = 0;
}

// Another panel's score. The celebration runs along the row of panels, so it
// waits for this one's turn. On a panel that follows the side it was scored
// on, and not the side that scored, the board goes gray instead, or with
// Opponent scores too off nothing happens. A score from a game nobody there
// follows starts here when this panel does: it passes it on as its own.
void GamedayComponent::team_take_(const ::espn::TeamNote &note, uint32_t now) {
  TeamRun *t = this->team_.run;
  const ::espn::TeamScore &s = note.score;
  // Sync with my TV holds this game back here: its score shows and
  // celebrates when the board gets to it, not when a panel without the delay does.
  if (s.event != 0 && s.event == ::espn::event_number(this->tv_.hold.event()))
    return;
  const bool mine = this->team_follows_(s.league, s.team);
  const bool gray = !mine && this->team_follows_(s.league, s.other);
  if ((!note.ours && !mine) || !this->team_can_play_(now) || (gray && !this->opponent_splashes()) ||
      (::espn::team_sample(s) && this->board_live_()) ||
      ::espn::team_celeb_plan(s, this->celebrations(), gray).kind == ::espn::CelebKind::NONE || !t->scores.take(s, now))
    return;
  t->next = s;
  t->next_gray = gray;
  const int apart = note.ours ? t->mates.apart(note.from, this->team_name_()) : 0;
  t->next_ms = now + ::espn::team_wave_wait(apart, note.age_ms);
  t->next_sweep = (int8_t) ((apart > 0) - (apart < 0));
  if (!note.ours)
    this->team_say_(s, true, now);
  t->next_on = true;
}

void GamedayComponent::team_play_(uint32_t now) {
  TeamRun *t = this->team_.run;
  if (!t->next_on || (int32_t) (now - t->next_ms) < 0)
    return;
  t->next_on = false;
  ::espn::CelebPlan plan = ::espn::team_celeb_plan(t->next, this->celebrations(), t->next_gray);
  plan.sweep = t->next_sweep;
  if (!this->team_can_play_(now) || plan.kind == ::espn::CelebKind::NONE)
    return;
  ESP_LOGI(TAG, "Team up: %s: %s", t->next_gray ? "gone gray for the other side" : "celebrating with the others",
           plan.text.c_str());
  this->play_plan_(plan);
}

// From emit_(): celeb is what this read plays here. The others hear of a big
// score of either side: every one of them celebrates a team followed here,
// and the other side's is for a panel that follows it. One this panel heard
// of first was celebrated already and isn't again. This runs for redraws too:
// only the first draw of a score tells the others (TeamScores::news).
void GamedayComponent::team_score_(::espn::CelebPlan &celeb) {
  TeamRun *t = this->team_.run;
  if (this->team_.mode == ::espn::TeamUp::OFF || t == nullptr || this->demo_playing_())
    return;
  const GameSnapshot &g = this->game_;
  // What it is for either side, on Full with no big plays, whatever this
  // panel's own settings.
  const ::espn::CelebPlan p = ::espn::decide_celebration(
      this->prev_, g, ::espn::decide_splash(this->prev_, g, true, true), ::espn::CelebLevel::FULL, true, true, false);
  const bool left = p.kind == ::espn::CelebKind::WIN ? ::espn::celeb_team_won(g) : g.team_score > this->prev_.team_score;
  const uint16_t us = (uint16_t) std::max(g.team_score, 0), them = (uint16_t) std::max(g.opp_score, 0);
  t->scores.board((uint8_t) this->board_league_(), ::espn::event_number(g.event_id), g.team_id, us, g.opp_id, them,
                  g.state == GameState::POST, millis());
  const ::espn::TeamScore s = {p.kind,
                               (uint8_t) this->board_league_(),
                               left ? g.team_id : g.opp_id,
                               ::espn::event_number(g.event_id),
                               left ? us : them,
                               left ? them : us,
                               ::espn::parse_color(left ? g.team_color : g.opp_color),
                               left ? g.opp_id : g.team_id};
  // Asked on every draw, so a score read on a dark screen isn't told as news
  // when the screen is lit again.
  if (!t->scores.news(s) || t->sock == nullptr || this->standby_)
    return;
  const uint32_t now = millis();
  if (t->scores.seen(s, now)) {
    celeb = ::espn::CelebPlan{};
    return;
  }
  t->scores.keep(s, now, true);
  this->team_say_(::espn::team_shootout(s, g, left), this->team_follows_(s.league, s.team), now);
}

// A celebration the owner asked to see (celebrate_now_): the others play it
// after this one, the way a real score runs along them.
void GamedayComponent::team_sample_(uint8_t league, uint32_t id, const ::espn::CelebPlan &plan) {
  TeamRun *t = this->team_.run;
  if (this->team_.mode == ::espn::TeamUp::OFF || t == nullptr || t->sock == nullptr ||
      !::espn::team_celeb_kind(plan.kind))
    return;
  const uint32_t now = millis();
  ::espn::TeamScore s;
  s.kind = plan.kind;
  s.league = league;
  s.team = id;
  s.event = ::espn::kTeamSampleEvent | now;
  s.rgb = plan.color;
  this->team_say_(s, true, now);
}

void GamedayComponent::team_tick_() {
  TeamRun *t = this->team_.run;
  const uint32_t now = millis();
  if (t == nullptr || now - t->tick_ms < kTeamTickMs)
    return;
  t->tick_ms = now;
  if (t->dirty && now - t->state_ms >= kTeamStateMs) {
    t->dirty = false;
    t->state_ms = now;
    this->rebuild_state_(&this->last_fields_);
  }
  if (this->team_.mode == ::espn::TeamUp::OFF)
    return;
  if (!network::is_connected() || !this->clock_set_()) {
    // Off Wi-Fi this panel is on its own, and picks as it would alone.
    if (t->sock != nullptr) {
      t->sock.reset();
      t->next_on = false;
      t->dirty = t->dirty || t->mates.size() != 0;
      t->mates.clear();
    }
    return;
  }
  if (t->sock == nullptr && ((t->sock_ms != 0 && now - t->sock_ms < kTeamSocketMs) || !this->team_open_()))
    return;
  const int64_t epoch = (int64_t) this->time_->timestamp_now();
  this->team_hear_(now, epoch);
  this->team_play_(now);
  if (t->mates.forget(now)) {
    t->dirty = t->changed = true;
    ESP_LOGI(TAG, "Team up: a panel went quiet, %u with this one", (unsigned) t->mates.size() + 1);
  }

  ::espn::GameClaim c = this->team_claim_();
  if (c.on())
    c.since = c.same_game(t->claim) ? t->claim.since : (uint32_t) epoch;
  if (!(c == t->claim)) {
    t->claim = c;
    t->news = true;
  }
  this->team_settle_(now, epoch);

  if (now - t->sent_ms < ::espn::kTeamSendGapMs)
    return;
  ::espn::TeamNote note;
  if (t->out_n < sizeof(kTeamScoreAgainMs) / sizeof(kTeamScoreAgainMs[0]) &&
      now - t->out_ms >= kTeamScoreAgainMs[t->out_n]) {
    t->out_n++;
    note.kind = ::espn::NoteKind::SCORE;
    note.score = t->out;
    note.ours = t->out_ours;
    note.age_ms = (uint16_t) std::min<uint32_t>(now - t->out_ms, UINT16_MAX);
    this->team_send_(note);
  } else if (t->news || now - t->beat_ms >= ::espn::kTeamBeatMs) {
    const bool all = t->news || t->ask;
    note.ask = t->ask;
    note.claim = t->claim;
    strncpy(note.name, this->team_name_(), ::espn::kNickMax);
    t->ask = t->news = false;
    t->beat_ms = now;
    t->mates.tell(note, t->beats++);
    this->team_send_(note, all);
  }
}

bool GamedayComponent::team_splits_() const {
  return this->team_.mode == ::espn::TeamUp::SPLIT && this->team_.run != nullptr && this->team_.run->mates.size() != 0;
}

// Split the games: a panel whose game another one keeps picks again, and one
// left without a game takes the first that comes free.
void GamedayComponent::team_settle_(uint32_t now, int64_t epoch) {
  TeamRun *t = this->team_.run;
  if (this->team_.mode != ::espn::TeamUp::SPLIT || this->busy_ || now - t->repick_ms < kTeamRepickMs)
    return;
  const bool lost = t->mates.taken(t->claim);
  if (this->favorites_mode_()) {
    // Here nothing has to be read: another favorite's card is already held.
    // The others changing also gives a favorite's game back.
    if (!lost && !t->changed)
      return;
    t->changed = false;
    t->repick_ms = now;
    if (this->fav_choose_(epoch))
      this->schedule_next_(0);
    return;
  }
  if (!this->live_mode_() || this->fail_run_.streak != 0 || (!lost && !(t->extra && this->team_free_() > 0)))
    return;
  if (lost)
    ESP_LOGI(TAG, "Team up: another panel has this game, picking another");
  else
    ESP_LOGI(TAG, "Team up: a game came free, taking it");
  t->repick_ms = now;
  t->repick = true;
  this->schedule_next_(0);
}

bool GamedayComponent::team_taken_(uint8_t league, const std::string &event, ::espn::ClaimRank rank) const {
  ::espn::GameClaim c;
  c.rank = rank;
  c.league = league;
  c.event = ::espn::event_number(event);
  const ::espn::GameClaim &mine = this->team_.run->claim;
  if (c.same_game(mine))
    c.since = mine.since;
  else
    c = c.later();
  return this->team_.run->mates.taken(c);
}

// The last scan's games no other panel has.
size_t GamedayComponent::team_free_() const {
  size_t n = 0;
  for (const auto &g : this->rot_.list)
    n += !this->team_taken_(g.league, g.event_id, ::espn::ClaimRank::PICK);
  return n;
}

// From start_job_(): the job for a new pick, from the last scan's games
// while they are fresh, else from a whole scan. False when none is asked for.
bool GamedayComponent::team_repick_(Job &j, uint32_t now) {
  TeamRun *t = this->team_.run;
  if (t == nullptr || !t->repick)
    return false;
  t->repick = false;
  if (!this->live_mode_())
    return false;
  j.need_scan = true;
  j.schedule = this->schedule_;
  j.scan_cached = this->rot_.list_ms != 0 && this->rot_.list_gen == this->generation_ &&
                  now - this->rot_.list_ms < kTeamListMs && this->team_free_() > 0;
  if (j.scan_cached) {
    j.scan_leagues.clear();
    j.live = this->rot_.list;
  }
  j.want_finals = !j.scan_cached;
  return true;
}

// From apply_job_(): leaves the games other panels have out of a scan's
// list. True when that was all of them, and this panel is an extra one.
bool GamedayComponent::team_filter_(::espn::LiveList &live, bool part) {
  if (this->team_.run == nullptr)
    return false;
  this->team_.run->extra = false;
  if (!this->team_splits_() || live.empty())
    return false;
  std::vector<::espn::FavRef> favs;
  if (this->take_over_())
    favs = this->fav_refs_();
  auto taken = [&](const ::espn::LiveGame &g) {
    return this->team_taken_(g.league, g.event_id,
                             ::espn::live_fav_rank(g, favs) >= 0 ? ::espn::ClaimRank::FAVORITE
                                                                 : ::espn::ClaimRank::PICK);
  };
  size_t free = 0;
  for (const auto &g : live)
    free += !taken(g);
  // The first leagues of a scan still going: a game somebody has is better
  // than an empty board, and the rest of the scan finds another.
  if (free == 0 && part)
    return false;
  live.erase(std::remove_if(live.begin(), live.end(), taken), live.end());
  if (free == 0) {
    ESP_LOGI(TAG, "Team up: every live game is on another panel, showing finals here");
    this->team_.run->extra = true;
  }
  return this->team_.run->extra;
}

// From fav_games_(): a favorite's game another panel keeps counts as one with
// no card, unless that would leave this panel with no game (team_split_favorites).
void GamedayComponent::team_favorites_(std::vector<::espn::FavGame> &games) const {
  if (!this->team_splits_())
    return;
  auto taken = [this](size_t i) {
    const FavEntry &e = this->fav_[i];
    return this->team_taken_((uint8_t) e.team->league, e.game.event_id,
                             (int) i == this->fav_pinned_ ? ::espn::ClaimRank::PINNED : ::espn::ClaimRank::FAVORITE);
  };
  ::espn::team_split_favorites(games, (int64_t) this->time_->timestamp_now(), this->fav_rules_(), taken);
}

bool GamedayComponent::team_extra_() const { return this->team_.run != nullptr && this->team_.run->extra; }

size_t GamedayComponent::team_card_() const {
  return ::espn::team_card((int64_t) this->time_->timestamp_now(), this->team_.run->mates.place(),
                           this->recap_cards_.size());
}

void GamedayComponent::team_state_(JsonObject doc) const {
  // Team up (team_up.h): "off", "split" (no two panels on one live game) or
  // "same" (they only celebrate together). teamword_set: a team word is set;
  // the word itself is never sent. team: the other panels heard now, each
  // with its name and the game it shows, "" for none. teamask: nobody has
  // answered here yet, so an app or a page may offer Team up once.
  doc["teamup"] = ::espn::team_up_word(this->team_.mode);
  doc["teamword_set"] = this->team_.word_set;
  doc["teamask"] = !this->team_.answered;
  JsonArray team = doc["team"].to<JsonArray>();
  if (this->team_.mode == ::espn::TeamUp::OFF || this->team_.run == nullptr)
    return;
  for (size_t i = 0; i < this->team_.run->mates.size(); i++) {
    const ::espn::GameClaim &c = this->team_.run->mates.at(i).claim;
    JsonObject o = team.add<JsonObject>();
    o["name"] = this->team_.run->mates.name(i);
    const ::espn::Team *l = c.on() ? ::espn::team_up_team(c.league, c.left) : nullptr;
    const ::espn::Team *r = c.on() ? ::espn::team_up_team(c.league, c.right) : nullptr;
    char game[24] = "";
    if (l != nullptr && r != nullptr)
      snprintf(game, sizeof(game), "%s vs %s", l->abbr, r->abbr);
    else if (l != nullptr || r != nullptr)  // the other side isn't in teams.h, a small college
      snprintf(game, sizeof(game), "%s", (l != nullptr ? l : r)->abbr);
    o["game"] = game;
  }
}

}  // namespace gameday
}  // namespace esphome
