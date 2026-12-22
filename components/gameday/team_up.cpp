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

static const char *const TAG = "gameday.team";

static constexpr uint32_t kTeamTickMs = 50;          // how often the socket is looked at
static constexpr int kTeamReads = 16;                // notes read in one look, so a flood can't hold the loop
static constexpr uint32_t kTeamRepickMs = 3000;      // between two tries at another game
static constexpr uint32_t kTeamStateMs = 1000;       // the state document follows the others at most this often
static constexpr uint32_t kTeamListMs = 60 * 1000;   // a scan's list of live games is picked from this long
static constexpr uint32_t kTeamSocketMs = 30 * 1000; // a socket that wouldn't open is tried again after this
static constexpr uint32_t kTeamSplashMs = 5000;      // a celebration of this panel's own isn't cut short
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
  bool ask{false};        // the next beat asks the others to answer
  bool news{false};       // something to say before the next beat is due
  bool extra{false};      // every live game is another panel's: this one shows finals
  bool repick{false};     // the next job picks again
  uint32_t repick_ms{0};
  bool dirty{false};      // the state document is behind
  uint32_t state_ms{0};
  ::espn::TeamScore out;  // the score being sent
  uint32_t out_ms{0};
  uint8_t out_n{0xFF};    // how many times it went; past the list, nothing to send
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

void GamedayComponent::set_team_(int mode, const std::string *word) {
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
  if (memcmp(&p, &before, sizeof(p)) == 0)
    return;
  this->team_.pref.save(&p);
  this->sync_prefs_();  // written now, so a power cut within the minute keeps it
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

void GamedayComponent::team_send_(::espn::TeamNote &note) {
  TeamRun *t = this->team_.run;
  note.from = t->mates.me;
  note.time = (uint32_t) this->time_->timestamp_now();
  note.seq = ++t->seq;
  uint8_t buf[::espn::kNoteMax];
  const size_t n = ::espn::note_write(note, t->key, buf);
  struct sockaddr_storage to {};
  const socklen_t len =
      socket::set_sockaddr((struct sockaddr *) &to, sizeof(to), "255.255.255.255", ::espn::kTeamPort);
  // One that doesn't go out is a lost note like any other.
  t->sock->sendto(buf, n, 0, (struct sockaddr *) &to, len);
  t->sent_ms = millis();
}

// The game this panel has on its board, and why. None while nobody can see
// it (a dark screen, another page under Showing), so another panel may have it.
::espn::GameClaim GamedayComponent::team_claim_() const {
  ::espn::GameClaim c;
  if (this->standby_ || this->showing_ != ::espn::Showing::BOARD || this->demo_playing_())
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
    const ssize_t n = t->sock->read(buf, sizeof(buf));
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
    const ::espn::Teammates::Heard heard = t->mates.hear(note, now, epoch);
    if (heard == ::espn::Teammates::Heard::NOTHING)
      continue;
    if (note.ask)
      t->news = true;
    if (heard == ::espn::Teammates::Heard::CHANGED)
      t->dirty = t->changed = true;
    if (t->mates.size() != before)
      ESP_LOGI(TAG, "Team up: a panel %s, %u with this one", t->mates.size() > before ? "joined" : "left",
               (unsigned) t->mates.size() + 1);
    if (note.kind == ::espn::NoteKind::SCORE)
      this->team_play_(note.score, now);
  }
}

// Another panel's score. Not over a celebration of this panel's own, a dark
// screen or another page.
void GamedayComponent::team_play_(const ::espn::TeamScore &s, uint32_t now) {
  if (this->screen_dark() || this->showing_ != ::espn::Showing::BOARD ||
      (this->splash_ms_ != 0 && now - this->splash_ms_ < kTeamSplashMs))
    return;
  const ::espn::CelebPlan plan = ::espn::team_celeb_plan(s, this->celebrations());
  if (plan.kind == ::espn::CelebKind::NONE || !this->team_.run->scores.take(s, now))
    return;
  ESP_LOGI(TAG, "Team up: celebrating with the others: %s", plan.text.c_str());
  this->play_plan_(plan);
}

// From emit_(): celeb is what this read plays here. One of the owner's teams
// scored on this panel's board, so the others hear of it; one they told this
// panel of first was celebrated already and isn't again.
void GamedayComponent::team_score_(const ::espn::Splash &splash, bool neutral, ::espn::CelebPlan &celeb) {
  TeamRun *t = this->team_.run;
  if (this->team_.mode == ::espn::TeamUp::OFF || t == nullptr || t->sock == nullptr || neutral ||
      splash.text.empty() || this->demo_playing_() || this->standby_)
    return;
  const GameSnapshot &g = this->game_;
  // What it is on Full with no big plays, whatever this panel's own settings.
  const ::espn::CelebPlan p =
      ::espn::decide_celebration(this->prev_, g, splash, ::espn::CelebLevel::FULL, false, false, false);
  if (!::espn::team_celeb_kind(p.kind))
    return;
  const ::espn::TeamScore s = {p.kind,
                               (uint8_t) this->board_league_(),
                               g.team_id,
                               ::espn::event_number(g.event_id),
                               (uint16_t) std::max(g.team_score, 0),
                               (uint16_t) std::max(g.opp_score, 0),
                               ::espn::parse_color(g.team_color)};
  if (t->scores.seen(s, millis())) {
    celeb = ::espn::CelebPlan{};
    return;
  }
  t->scores.keep(s, millis());
  t->out = s;
  t->out_ms = millis();
  t->out_n = 0;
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
      t->dirty = t->dirty || t->mates.size() != 0;
      t->mates.clear();
    }
    return;
  }
  if (t->sock == nullptr && ((t->sock_ms != 0 && now - t->sock_ms < kTeamSocketMs) || !this->team_open_()))
    return;
  const int64_t epoch = (int64_t) this->time_->timestamp_now();
  this->team_hear_(now, epoch);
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
    this->team_send_(note);
  } else if (t->news || now - t->beat_ms >= ::espn::kTeamBeatMs) {
    note.ask = t->ask;
    note.claim = t->claim;
    strncpy(note.name, this->nick_.empty() ? t->host : this->nick_.c_str(), ::espn::kNickMax);
    t->ask = t->news = false;
    t->beat_ms = now;
    this->team_send_(note);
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
// no card, unless that would leave this panel with none.
void GamedayComponent::team_favorites_(std::vector<::espn::FavGame> &games) const {
  if (!this->team_splits_())
    return;
  const std::vector<::espn::FavGame> alone = games;
  bool any = false;
  for (size_t i = 0; i < games.size() && i < this->fav_.size(); i++) {
    const FavEntry &e = this->fav_[i];
    if (games[i].valid && games[i].state != GameState::POST &&
        this->team_taken_((uint8_t) e.team->league, e.game.event_id,
                          (int) i == this->fav_pinned_ ? ::espn::ClaimRank::PINNED : ::espn::ClaimRank::FAVORITE))
      games[i].valid = false;
    any = any || (games[i].valid && games[i].in_list);
  }
  if (!any)
    games = alone;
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
  // with its name and the game it shows, "" for none.
  doc["teamup"] = ::espn::team_up_word(this->team_.mode);
  doc["teamword_set"] = this->team_.word_set;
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
