// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The owner's rotation on the panel (rotation.h): keeps it in flash, moves
// the page select from row to row and puts the picture rows up over the
// Scoreboard. Main loop only.
#include "gameday.h"
#include "flights_page.h"
#include "picture_over.h"
#include "rotation.h"
#include "smart_board.h"
#include "weather_page.h"

#include <cstring>
#include <new>
#include <utility>

#include "esphome/components/network/util.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome::gameday {

static const char *const TAG = "gameday.rotation";

using ::espn::RotDo;
using ::espn::RotKind;
using ::espn::RotList;
using ::espn::RotRow;

// How often the player looks: a row's time is right to this.
static const uint32_t kRotTickMs = 250;
// After a restart the rotation waits for the first scores, so a game on now
// has the panel first, but no longer than this.
static const uint32_t kRotBootMs = 60u * 1000u;
// Tries, a tick apart, to start a picture while the web server task saves
// the library's list.
static const uint8_t kRotTries = 40;

// In PSRAM, made at setup. Main loop only.
struct GamedayComponent::RotState {
  ::espn::RotStore store;
  ::espn::RotStore edit;  // where a set request's rows are read, before they count
  ESPPreferenceObject pref;
  ::espn::RotPlay play;
  PictureOver over;      // one of the four pictures; the library has its own (media_card.cpp)
  bool slot_up{false};   // over has one up
  bool moving{false};    // the page change going on is the rotation's own
  bool game{false};      // a game of the owner's has the panel (wake_tick_)
  bool tapped{false};    // a picture somebody tapped Show now on is up
  bool loading{false};   // the last look found the row up's picture not up yet
  uint8_t tries{0};      // left to start the library picture whose row is up
  ::espn::RotBad bad;    // the picture rows that wouldn't come up
  uint32_t tick_ms{0};
};

static RotRow row_of(const RotList &l, const ::espn::RotPlay &p) { return p.row < l.count ? l.row[p.row] : RotRow{}; }

void GamedayComponent::load_rotation_() {
  // PSRAM, zeroed by the value-initialization: no rotation yet.
  RotState *r = this->rotation_ = new (::espn::psram_alloc(sizeof(RotState))) RotState();
  r->pref = global_preferences->make_preference<::espn::RotStore>(fnv1_hash("gameday_rots_v1"));
  if (!r->pref.load(&r->store))
    r->store = ::espn::RotStore{};
  ::espn::rot_sanitize(r->store);
  if (r->store.playing != 0)
    ESP_LOGI(TAG, "Rotation on, %u rows, as before the restart", (unsigned) r->store.list[0].count);
}

bool GamedayComponent::rotating() const { return this->rotation_ != nullptr && this->rotation_->store.playing != 0; }

bool GamedayComponent::rotation_moving() const { return this->rotation_ != nullptr && this->rotation_->moving; }

// The rotation's own pictures are the owner's pick of when they show, so
// the picture card between games sits out.
bool GamedayComponent::rot_pictures_() const {
  return this->rotating() && ::espn::rot_has_picture(this->rotation_->store.list[this->rotation_->store.playing - 1]);
}

// For the night and the automatic update: a followed race, round or bout never
// comes up while the list plays.
bool GamedayComponent::rot_off_board_() const {
  return this->rotating() &&
         ::espn::rot_off_board(this->rotation_->store.list[this->rotation_->store.playing - 1], this->rotation_->play,
                               this->rotation_->store.held);
}

uint32_t GamedayComponent::rot_left_ms_() const { return this->rotation_ != nullptr ? this->rotation_->play.left_ms : 0; }

// From wake_tick_: a game of the owner's is near, on, or its final still up.
void GamedayComponent::rot_game_(bool game) {
  if (this->rotation_ != nullptr)
    this->rotation_->game = game;
}

// For the state document: the set text, and the row up, from 1.
void GamedayComponent::rot_state_(char *text, size_t cap, int &row, bool &game, bool &held,
                                  const char *&wait) const {
  const RotState *r = this->rotation_;
  text[0] = '\0';
  if (r != nullptr)
    ::espn::rot_text(r->store, text, cap);
  const bool on = this->rotating();
  row = on && r->play.up ? r->play.row + 1 : 0;
  game = on && r->play.game;
  held = on && ::espn::rot_kept_up(r->play, r->store.held);
  wait = on ? ::espn::rot_wait_word(r->play, r->store.held, r->bad, millis(), this->rot_loading_()) : "";
}

// The row up is a library picture that isn't on the screen yet. Not while one
// somebody tapped Show now on is up in its place.
bool GamedayComponent::rot_loading_() const {
#ifdef USE_STORAGE_AREA
  if (!this->rotating() || !this->rotation_->play.up || this->library_tapped_())
    return false;
  const RotRow row = row_of(this->rotation_->store.list[this->rotation_->store.playing - 1], this->rotation_->play);
  return row.kind == (uint8_t) RotKind::LIB && !this->library_rot_up_(row.id);
#else
  return false;
#endif
}

void GamedayComponent::rot_save_() {
  if (!this->rotation_->pref.save(&this->rotation_->store))
    ESP_LOGW(TAG, "The rotation wasn't saved: it is as it was before after a restart");
  this->sync_prefs_();
}

void GamedayComponent::set_rotations_(const std::string &text) {
  RotState *r = this->rotation_;
  if (r == nullptr)
    return;
  r->edit = r->store;
  ::espn::rot_parse(text, r->edit);
  for (const auto &row : ::espn::rot_left_out(text))
    ESP_LOGW(TAG, "Rotation: \"%s\" is left out", row.c_str());
  if (memcmp(&r->edit, &r->store, sizeof(r->store)) == 0)
    return;
  const bool was_on = this->rotating();
  std::swap(r->store, r->edit);  // edit has the old rows now
  r->bad = ::espn::RotBad{};
  if (was_on && !this->rotating()) {
    this->rot_store_off_("nothing but the Scoreboard is left", true);
    return;
  }
  if (was_on) {
    const RotList &was = r->edit.list[r->store.playing - 1];
    const RotList &now = r->store.list[r->store.playing - 1];
    r->store.held = ::espn::rot_held_after(was, r->edit.held, now);
    ::espn::rot_after_edit(was, now, r->play);
  }
  ESP_LOGI(TAG, "Rotation saved, %u rows", (unsigned) r->store.list[0].count);
  this->rot_save_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_rotation_(bool on) {
  RotState *r = this->rotation_;
  if (r != nullptr && on)
    this->sport_unhold_();
  if (r == nullptr || on == this->rotating())
    return;
  if (!on) {
    this->rot_store_off_("turned off", true);
    return;
  }
  if (r->store.count == 0 || r->store.list[0].count == 0) {
    ESP_LOGW(TAG, "The rotation has no rows");
    return;
  }
  if (!::espn::rot_plays(r->store.list[0])) {  // the Scoreboard alone: just put it up
    this->rot_page_("Scoreboard");
    this->defer([this]() { this->wake_tick_(); });
    return;
  }
  ESP_LOGI(TAG, "Rotation on, %u rows", (unsigned) r->store.list[0].count);
  r->store.playing = 1;
  r->store.held = 0;
  r->play = ::espn::RotPlay{};
  r->bad = ::espn::RotBad{};
  this->rot_save_();
  // After the game's page comes down now, and a game on now has the panel
  // before the first row would.
  this->wake_tick_();
  r->tick_ms = millis();
  this->rebuild_state_(&this->last_fields_);
}

// Off: its picture comes down, and with board the Scoreboard goes up. A
// page somebody picked is up already.
void GamedayComponent::rot_store_off_(const char *why, bool board) {
  RotState *r = this->rotation_;
  ESP_LOGI(TAG, "Rotation off: %s", why);
  r->store.playing = r->store.held = 0;
  r->play = ::espn::RotPlay{};
  if (board)
    this->rot_page_("Scoreboard");
  this->rot_picture_down_();
  this->rot_save_();
  // After the game may have a page of its own to put up.
  this->defer([this]() {
    this->wake_tick_();
    this->rebuild_state_(&this->last_fields_);
  });
}

void GamedayComponent::rot_moving_(bool on) {
  if (this->rotation_ != nullptr)
    this->rotation_->moving = on;
}

// Somebody picked a page: under Showing, in Home Assistant, on the remote.
void GamedayComponent::rot_hand_pick_(const char *who, bool board, bool page_change) {
  if (!this->rotating() || this->rotation_->moving)
    return;
  // In the first seconds, before a row is up, a page going up can be one from
  // before the restart. A remote button or an effect playlist is a pick then too.
  if (page_change && !this->rotation_->play.started && millis() <= 10000)
    return;
  // After the game's page would go up over the Scoreboard they picked. The
  // Clock there is part of the Scoreboard, so it can.
  if (board && this->wake_.after != (uint8_t)::espn::After::CLOCK &&
      ::espn::wake_page_due(this->wake_, this->wake_state_, this->wake_inputs_())) {
    ESP_LOGI(TAG, "After the game: the Scoreboard was picked, so no %s until the next game's final",
             ::espn::after_word(this->wake_.after));
    this->wake_state_.held = true;
  }
  this->fx_ours_ = false;  // an effect up now is theirs
  this->rot_store_off_(who, false);
}

// With keep the row stays up until play is pressed (rot_play_on_).
void GamedayComponent::rot_show_now_(int place, const std::string &what, bool keep) {
  RotState *r = this->rotation_;
  const int row = this->rotating() ? ::espn::rot_find(r->store.list[r->store.playing - 1], place, what) : -1;
  if (row < 0) {
    ESP_LOGW(TAG, "Show now: no row %d playing", place);
    return;
  }
  if (this->screen_dark()) {
    ESP_LOGI(TAG, "Show now: the screen is dark");
    return;
  }
  this->sport_unhold_();
  const RotList &l = r->store.list[r->store.playing - 1];
  const uint8_t held = keep ? (uint8_t) (row + 1) : 0;
  if (r->store.held != held) {
    r->store.held = held;
    this->rot_save_();
  }
  bool covered = false;
#ifdef USE_STORAGE_AREA
  covered = this->library_tapped_();  // a picture's own Show now is over it
#endif
  if (keep && r->play.up && r->play.row == row && !covered) {
    ::espn::rot_keep_up(r->play, r->game);
    this->rebuild_state_(&this->last_fields_);
    return;
  }
  r->bad.rows &= (uint16_t) ~(1u << row);  // asked for: try it again
#ifdef USE_STORAGE_AREA
  this->library_untap_();  // the last tap wins, over a picture's own Show now too
#endif
  this->rot_do_(::espn::rot_show_now(l, r->play, (uint8_t) row, millis(), r->game));
}

// Play: the row that was kept up has its time, then the rest go on.
void GamedayComponent::rot_play_on_() {
  RotState *r = this->rotation_;
  if (!this->rotating() || r->store.held == 0)
    return;
  ESP_LOGI(TAG, "Playing on from row %u", (unsigned) r->store.held);
  r->store.held = 0;
  ::espn::rot_release(r->store.list[r->store.playing - 1], r->play, r->game);
  this->rot_save_();
  this->rebuild_state_(&this->last_fields_);
}

// The page select to a page of the rotation's, as the panel's own change:
// a page's callback sets no pick for it. One picked before the rotation
// started has its flag left alone, so leaving it lets the pick go.
void GamedayComponent::rot_page_(const char *option) {
  if (this->fx_state_ == nullptr || this->fx_state_->page == nullptr || this->fx_page_is_(option))
    return;
  RotState *r = this->rotation_;
  ::espn::sb_flags().own_change = this->sb_pinned_ == nullptr || !*this->sb_pinned_;
  ::espn::fl_flags().own_change = this->fl_pinned_ == nullptr || !*this->fl_pinned_;
  ::espn::wxp_flags().own_change = this->wxp_pinned_ == nullptr || !*this->wxp_pinned_;
  // Up as After the game's effect is: it doesn't light a dark panel or
  // stand down the night (pages/effects.yaml).
  this->fx_ours_ = strcmp(option, "Effects") == 0;
  r->moving = true;
  this->fx_set_page_(option);
  r->moving = false;
  ::espn::sb_flags().own_change = false;
  ::espn::fl_flags().own_change = false;
  ::espn::wxp_flags().own_change = false;
}

bool GamedayComponent::rot_slot_up_() const { return this->rotation_ != nullptr && this->rotation_->slot_up; }

// One of the four pictures comes down. Also from media_card.cpp, when a
// library picture takes PictureCard from it.
void GamedayComponent::rot_slot_down_() {
  RotState *r = this->rotation_;
  if (r == nullptr || !r->slot_up)
    return;
  r->over.down();
  r->slot_up = false;
  this->pictures_.hide();
  this->pic_since_ms_ = millis();
}

// A rare plane is going up at the bottom of the top layer (rare_take.cpp): a
// picture row goes under it.
void GamedayComponent::rot_picture_back_() {
  if (this->rot_slot_up_())
    this->rotation_->over.front(false);
#ifdef USE_STORAGE_AREA
  this->library_rot_back_();
#endif
}

void GamedayComponent::rot_picture_down_() {
  this->rot_slot_down_();
#ifdef USE_STORAGE_AREA
  this->library_rot_end_();
#endif
}

// The row up, a picture, didn't come up.
void GamedayComponent::rot_bad_(uint32_t id) {
  ::espn::rot_bad_set(this->rotation_->bad, this->rotation_->play.row, millis());
  ESP_LOGW(TAG, "Picture %u didn't come up, so the next row", (unsigned) id);
}

void GamedayComponent::rot_do_(RotDo what) {
  RotState *r = this->rotation_;
  if (what == RotDo::NONE)
    return;
  const RotRow row = row_of(r->store.list[r->store.playing - 1], r->play);
  r->tries = 0;
  if (what == RotDo::BOARD) {
    ESP_LOGI(TAG, r->play.game ? "The Scoreboard until the game is over" : "Nothing in it can show now: the Scoreboard");
    this->rot_page_("Scoreboard");
    this->rot_picture_down_();
  } else if (const auto *page = ::espn::rot_page(row.kind)) {
    ESP_LOGI(TAG, "Row %u: %s, %u s", (unsigned) (r->play.row + 1), page->option, (unsigned) row.secs);
    // The page first, then the picture off it.
    this->rot_page_(page->option);
    this->rot_picture_down_();
  } else if (row.kind == (uint8_t) RotKind::PIC) {
    ESP_LOGI(TAG, "Row %u: picture %u, %u s", (unsigned) (r->play.row + 1), (unsigned) row.id, (unsigned) row.secs);
    this->picture_show_(-1);  // the picture card's, if it has one up
#ifdef USE_STORAGE_AREA
    this->library_rot_end_();
#endif
    const int slot = this->rot_slot_(row.id);
    r->slot_up = slot >= 0 && this->pictures_.show(slot);
    if (r->slot_up) {
      r->over.up(this->pictures_, false);
      this->rot_page_("Scoreboard");  // under it
    } else {
      r->over.down();  // show() freed the canvas of the one before
      this->rot_bad_(row.id);
    }
  } else {
    // A library picture: what is up stays until its file is read.
    ESP_LOGI(TAG, "Row %u: library picture %u, %u s", (unsigned) (r->play.row + 1), (unsigned) row.id,
             (unsigned) row.secs);
#ifdef USE_STORAGE_AREA
    this->library_rot_only_(row.id);
#endif
    r->tries = kRotTries;
  }
  this->rebuild_state_(&this->last_fields_);
}

// The slot of one of the four pictures by its id, -1 when it is gone or the
// library has taken over from the four (picture_tick_).
int GamedayComponent::rot_slot_(uint32_t id) const {
#ifdef USE_STORAGE_AREA
  if (this->library_playing_())
    return -1;
#endif
  ::espn::PicInfo slots[::espn::kPicSlots];
  this->pictures_.slots(slots);
  for (int i = 0; i < ::espn::kPicSlots; i++)
    if (slots[i].kind != (uint8_t)::espn::PicKind::NONE && slots[i].id == id)
      return i;
  return -1;
}

// Whether a row can go up now. A picture that was deleted, and Effects while
// something keeps the page off (pages/effects.yaml gd_fx_yield), are skipped:
// an effect draws over everything, so what the panel has to say would be lost.
bool GamedayComponent::rot_can_(uint8_t at, uint32_t now) {
  const RotState *r = this->rotation_;
  const RotRow &row = r->store.list[r->store.playing - 1].row[at];
  if (::espn::rot_bad(r->bad, at, now))
    return false;
  switch ((RotKind) row.kind) {
    case RotKind::EFFECTS:
      return this->guard_mark() == 0 && network::is_connected() && !this->say_up_(now) && !this->night_bye_up() &&
             !::espn::msg_trouble(this->misses_, this->captive_,
                                  ::espn::clock_late(this->clock_set_(), this->since_join_ms_())) &&
             (this->fx_covers_ == nullptr || !this->fx_covers_());
    case RotKind::PIC:
      return this->rot_slot_(row.id) >= 0;
    case RotKind::LIB:
#ifdef USE_STORAGE_AREA
      return this->library_rot_has_(row.id) != 0;
#else
      return false;
#endif
    default:
      return true;
  }
}

// From loop(), after the pictures' own ticks.
void GamedayComponent::rotation_tick_() {
  RotState *r = this->rotation_;
  if (r == nullptr || r->store.playing == 0)
    return;
  const uint32_t now = millis();
  // A GIF's frames keep their own time, checked every loop.
  if (r->slot_up && this->pictures_.tick(now))
    r->over.frame();
  if (now - r->tick_ms < kRotTickMs)
    return;
  r->tick_ms = now;
  if (this->fx_state_ == nullptr || this->fx_state_->page == nullptr)
    return;
  const RotList &l = r->store.list[r->store.playing - 1];
  ::espn::RotPlay &p = r->play;
  ::espn::RotIn in;
  in.now = now;
  in.game = r->game;
  in.keep = r->store.held;
  // Keep score and a rare plane cover every page, so the row under keeps its time.
  in.hold = this->screen_dark() || this->keep_up() || this->rare_up_() || this->demo_playing_() || this->preview_on() ||
            this->walk_open() ||
            (!p.started && !this->board_ready_ && now < kRotBootMs);
  const RotRow row = row_of(l, p);
  const auto *page = ::espn::rot_page(row.kind);
  // On the Scoreboard's turn, a win, a final's ten seconds or a celebration
  // ends before the next row goes up.
  in.hold = in.hold ||
            (p.up && row.kind == (uint8_t) RotKind::BOARD &&
             (this->sport_.wins.showing() ||
              (this->sport_page_() == ::espn::SportUp::NONE && this->sport_busy_(now))));
#ifdef USE_STORAGE_AREA
  // A picture somebody tapped Show now on has the screen for its time. One
  // that took a library row's place ends that row.
  const bool tapped = this->library_tapped_();
  const bool was_tapped = r->tapped;
  r->tapped = tapped;
  in.hold = in.hold || tapped;
#endif
  if (p.up && page != nullptr) {
    // Something took the page: a banner or the heat mark over Effects.
    in.lost = !this->fx_page_is_(page->option);
  } else if (p.up && row.kind == (uint8_t) RotKind::PIC) {
    in.lost = !r->slot_up;
  } else if (p.up) {
#ifdef USE_STORAGE_AREA
    if (this->library_rot_up_(row.id)) {
      r->tries = 0;
      this->rot_page_("Scoreboard");  // under it
    } else if (this->library_rot_loading_(row.id)) {
      r->tries = 0;
      in.hold = true;
    } else if (r->tries > 0 && !in.hold) {
      r->tries--;
      this->library_now_(row.id, true);
      if (!this->library_rot_loading_(row.id) && this->library_rot_has_(row.id) >= 0)
        r->tries = 0;  // it won't load, or was deleted: the next look moves on
      in.hold = true;
    } else if (!in.hold) {
      in.lost = true;
      if (!was_tapped && this->library_rot_has_(row.id) > 0)  // not one just deleted
        this->rot_bad_(row.id);
    }
#else
    in.lost = true;
#endif
  }
  for (uint8_t k = 0; k < l.count; k++)
    if (this->rot_can_(k, now))
      in.can |= (uint16_t) (1u << k);
  const RotDo what = ::espn::rot_step(l, p, in);
  this->rot_do_(what);
  // rot_do_ tells the page about a new row; this, that its picture is up.
  const bool loading = this->rot_loading_();
  if (what == RotDo::NONE && r->loading && !loading)
    this->rebuild_state_(&this->last_fields_);
  r->loading = loading;
}

}  // namespace esphome::gameday
