// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The media library on the board (media_lib.h, media_store.h): its pictures
// take the picture card's turns between games, as the four kept in the
// settings flash do on a panel without a storage area, and Show now puts
// one over whatever page is up for its time on screen. Both decode through
// the one PictureCard, so only one picture is decoded at a time: Show now
// takes it from the card. In a file of its own so gameday.cpp's literal
// pool stays in range.
#include "esphome/core/defines.h"  // USE_STORAGE_AREA
#include "gameday.h"
#include "picture_over.h"

#ifdef USE_STORAGE_AREA

#include <cstring>
#include <new>

#include <esp_timer.h>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::gameday {

static const char *const TAG = "gameday.library";

using ::espn::LibItem;

// Main loop only, in PSRAM: made with the store at boot (library_setup_).
struct GamedayComponent::LibView {
  uint32_t last_id{0};      // the picture whose turn came last
  uint32_t prev_id{0};      // the one before it, for a turn dropped before it loaded
  PictureOver over;         // Show now's box on LVGL's top layer
  uint32_t now_id{0};       // Show now's picture, 0 when none
  uint32_t now_ms{0};       // when it went up
  // now_id is up for a row of the owner's rotation (rotation_screen.cpp),
  // which takes it down itself; load_rot, the one being read is.
  bool now_rot{false};
  bool load_rot{false};
  // The picture whose file is being read, a piece each loop pass
  // (library_load_tick_), for Show now or else for the card's turn. One
  // at a time: a later ask takes the place of the one going.
  MediaStore::Load load;
  bool load_now{false};
  uint16_t load_pieces{0};
  uint32_t load_max_us{0};  // the longest piece, for the log
  ::espn::LibWin win;       // After your team wins: the win a picture waits to follow
  ::espn::LibTime time;     // A time of day: the minute whose pictures are next
  uint32_t pin_id{0};       // Pin as the idle screen: the pinned picture whose stint came last
  uint32_t pin_ms{0};       // when it was asked for
  bool pin_up{false};       // the picture card's picture is a pinned one, up as the idle screen
  uint8_t pin_tries{0};     // asks in a row that didn't bring it up (lib_pin_tries)
  uint32_t pin_version{0};  // the library's version when the tries last started again
};

namespace {

::espn::PicInfo pic_info(const LibItem &it) {
  ::espn::PicInfo p;
  p.kind = it.kind;
  p.w = it.w;
  p.h = it.h;
  p.frames = it.frames;
  p.bytes = it.bytes;
  p.loop_ms = it.loop_ms;
  p.id = it.id;
  return p;
}

int32_t screen_w() { return lv_display_get_horizontal_resolution(lv_display_get_default()); }
int32_t screen_h() { return lv_display_get_vertical_resolution(lv_display_get_default()); }

}  // namespace

void GamedayComponent::library_start_() {
  if (this->lib_view_ == nullptr)
    this->lib_view_ = new (::espn::psram_alloc(sizeof(LibView))) LibView();
}

// True while the library has pictures, and on until a library picture
// that is up has come down: the four slots' tick reads only slots 0 to 3.
bool GamedayComponent::library_playing_() const {
  if (this->media_ == nullptr || !this->media_->ready() || this->lib_view_ == nullptr)
    return false;
  return this->media_->count() > 0 || this->lib_view_->now_id != 0 ||
         this->pictures_.shown_slot() == ::espn::kPicSlots || this->lib_view_->load.active() ||
         this->now_want_.load(std::memory_order_relaxed) != 0;
}

// The file of a picture found in the list, into file in PSRAM, in one
// read: only for putting back a picture Show now took down when the new
// one didn't decode. Nothing on the board changes, so a file that won't
// read leaves up what is up.
static bool read_file(MediaStore *store, const LibItem &it, ::espn::PsBytes &file) {
  if (store->read(it, file))
    return true;
  ESP_LOGW(TAG, "Picture %u didn't load", (unsigned) it.id);
  return false;
}

// The file into PictureCard, which lets go of the picture it had first.
static bool decode(PictureCard &card, const LibItem &it, ::espn::PsBytes &file) {
  if (card.show_file(pic_info(it), file))
    return true;
  ESP_LOGW(TAG, "Picture %u didn't decode", (unsigned) it.id);
  return false;
}

// The card's turn: starts reading the picture's file, which
// library_load_tick_ puts up when it is in. A file that won't load waits
// for the next turn, which tries the next one.
bool GamedayComponent::library_show_(const LibItem &it) {
  LibView *v = this->lib_view_;
  this->pic_since_ms_ = millis();
  if (!v->pin_up) {  // a pinned picture leaves the turns where they were
    v->prev_id = v->last_id;
    v->last_id = it.id;
  }
  v->load_now = false;
  v->load_pieces = 0;
  v->load_max_us = 0;
  if (this->media_->load_start(it, v->load))
    return true;
  ESP_LOGW(TAG, "Picture %u didn't load", (unsigned) it.id);
  return false;
}

void GamedayComponent::library_show_in_() {
  LibView *v = this->lib_view_;
  const LibItem it = v->load.it;
  const bool was = this->pic_shown_;
  this->pic_since_ms_ = millis();  // its time on screen counts from when it is up
  this->pic_shown_ = decode(this->pictures_, it, v->load.file);
  v->load.clear();
  if (this->pic_shown_)
    ESP_LOGI(TAG, "Picture card: \"%s\" (%u), %ux%u, %u frames, up for %u s, read in %u pieces, longest %u ms",
             it.name, (unsigned) it.id, it.w, it.h, it.frames, (unsigned) (this->pictures_.page_ms() / 1000),
             (unsigned) v->load_pieces, (unsigned) ((v->load_max_us + 999) / 1000));
  if (this->pic_shown_ || was)
    this->fire_action_("picture");  // gd_picture_card in firmware/pages/gameday-live.yaml
}

void GamedayComponent::library_hide_() {
  this->pic_since_ms_ = millis();
  if (!this->pic_shown_)
    return;
  this->pictures_.hide();
  this->pic_shown_ = false;
  this->fire_action_("picture");
}

// The owner's team won the game on the board (emit_): a picture with After
// your team wins on comes up once the win's own show is over (library_tick_).
// seen: somebody could see the final. One read with the screen dark or a
// page picked is only remembered, so a later redraw of it brings no picture.
void GamedayComponent::library_won_(const std::string &event_id, bool seen) {
  LibView *v = this->lib_view_;
  if (v == nullptr)
    return;
  // With Celebrations off the plain final has the board first.
  const bool off = this->celebrations() == ::espn::CelebLevel::OFF;
  if (v->win.won(::espn::spot_event(event_id), millis(), seen && this->library_playing_(),
                 off ? ::espn::kPlainFinalMs : ::espn::kLibWinAfterMs))
    ESP_LOGI(TAG, "After your team wins: event %s, a win to follow", event_id.c_str());
}

bool GamedayComponent::show_now_up() const { return this->lib_view_ != nullptr && this->lib_view_->now_id != 0; }

// Show now takes the one decoded picture from whatever has it: the
// picture card, or an earlier Show now. Its file is read first, a piece a
// loop pass, with the screen as it is; when it doesn't decode the picture
// it took is put back, so a bad file leaves the screen as it was.
//
// Over the Effects page, "show_now" pauses the effect and "show_now_done"
// starts it again (pages/effects.yaml gd_fx_hold, gd_fx_unhold): the
// effect draws with LVGL paused, so the picture would play unseen.
// rot: for a row of the owner's rotation, which keeps it up for the row's
// time. A tap on the picture a row has up, or on its way, makes it Show
// now's own.
bool GamedayComponent::library_now_(uint32_t id, bool rot) {
  LibView *v = this->lib_view_;
  if (v == nullptr)
    return false;
  if (v->load.active() && v->load_now && v->load.it.id == id) {
    v->load_rot = rot;
    return true;  // another tap on the picture on its way
  }
  if (id == v->now_id) {
    // Up already: its time starts again, with no second read. Any other
    // picture on its way gives way to this tap.
    v->load.clear();
    v->now_ms = millis();
    v->now_rot = rot;
    v->over.front(!rot);
    ESP_LOGI(TAG, "Show now: %u again, for %u s", (unsigned) id, (unsigned) (this->pictures_.page_ms() / 1000));
    return true;
  }
  LibItem it;
  const int found = this->media_->try_find(id, it);
  if (found < 0) {
    // The web server task is saving the list (media_store.h): next pass,
    // unless a later tap has asked for another picture by then. The
    // rotation asks again itself.
    uint32_t none = 0;
    return !rot && this->now_want_.compare_exchange_strong(none, id);
  }
  if (found == 0) {
    ESP_LOGW(TAG, "Show now: picture %u is gone", (unsigned) id);
    return false;
  }
  // The last tap wins: a load going, Show now's or a turn's, gives way, and
  // its block is freed before this one is taken. A turn's picture keeps its
  // place: it has the next turn, as when its turn ends before it is in.
  if (v->load.active() && !v->load_now) {
    ESP_LOGI(TAG, "Picture %u: its turn gave way to Show now", (unsigned) v->load.it.id);
    if (!v->pin_up)  // a pinned picture never moved the turns on
      v->last_id = v->prev_id;
  }
  v->load.clear();
  v->load_now = true;
  v->load_rot = rot;
  v->load_pieces = 0;
  v->load_max_us = 0;
  if (this->media_->load_start(it, v->load))
    return true;
  ESP_LOGW(TAG, "Picture %u didn't load", (unsigned) id);
  return false;
}

// Show now's file is in v->load. False when the list is busy: the file
// waits there for the next pass.
bool GamedayComponent::library_now_in_() {
  LibView *v = this->lib_view_;
  const LibItem it = v->load.it;
  const uint32_t id = it.id;
  const uint32_t was_now = v->now_id, was_now_ms = v->now_ms;
  const int was_slot = was_now != 0 ? ::espn::kPicSlots : this->pic_shown_ ? this->pictures_.shown_slot() : -1;
  // The library picture up now, looked up before anything comes down, so
  // a busy list can't stop it going back up.
  LibItem back;
  if (was_slot == ::espn::kPicSlots) {
    const int got = this->media_->try_find(was_now != 0 ? was_now : this->pictures_.shown_id(), back);
    if (got < 0)
      return false;
    if (got == 0)
      back.id = 0;  // deleted since: the tick takes it down
  }
  ::espn::PsBytes file;
  file.swap(v->load.file);
  v->load.clear();
  this->rot_slot_down_();  // one of the four pictures up for the rotation: decode frees its canvas
  if (!decode(this->pictures_, it, file)) {
    // Until put back, the page and the top layer point at a canvas that
    // was freed; both are set again before LVGL next draws.
    if (was_now != 0) {
      if (this->library_reload_(was_slot, back)) {
        this->library_now_up_(back, was_now_ms, v->now_rot);
        ESP_LOGI(TAG, "Show now: kept \"%s\" (%u)", back.name, (unsigned) was_now);
      } else {
        this->library_now_end_();
      }
    } else if (was_slot >= 0) {
      if (this->library_reload_(was_slot, back)) {
        ESP_LOGI(TAG, "Show now: the picture card's picture stays");
      } else {
        this->pic_shown_ = false;
        this->pic_since_ms_ = millis();
      }
      this->fire_action_("picture");  // the page takes the new canvas, or comes down
    }
    return true;
  }
  if (was_now == 0 && was_slot >= 0) {
    // The card's picture is gone from PictureCard: its page comes down,
    // and its next turn counts from here.
    this->pic_shown_ = false;
    this->pic_since_ms_ = millis();
    this->fire_action_("picture");
  }
  this->library_now_up_(it, millis(), v->load_rot);
  ESP_LOGI(TAG, "%s: \"%s\" (%u), %ux%u on %dx%d, for %u s, read in %u pieces, longest %u ms",
           v->now_rot ? "Rotation" : "Show now", it.name, (unsigned) id, it.w, it.h, (int) screen_w(), (int) screen_h(),
           (unsigned) ((v->now_rot ? this->rot_left_ms_() : this->pictures_.page_ms()) / 1000),
           (unsigned) v->load_pieces, (unsigned) ((v->load_max_us + 999) / 1000));
  this->fire_action_("show_now");
  return true;
}

// Web server task: the size of the block the load going holds, which the
// main loop frees before a Show now's load takes its own.
size_t GamedayComponent::library_load_held_() const {
  return this->lib_view_ != nullptr ? this->lib_view_->load.held.load(std::memory_order_relaxed) : 0;
}

// Each loop pass: a piece of the file loading (MediaStore::load_piece),
// and the picture up once it is in.
void GamedayComponent::library_load_tick_() {
  LibView *v = this->lib_view_;
  if (!v->load.active())
    return;
  if (v->load.done < v->load.file.size()) {
    const uint32_t id = v->load.it.id;
    const int64_t t0 = esp_timer_get_time();
    const int got = this->media_->load_piece(v->load, ::espn::kLibLoadPiece);
    const uint32_t us = (uint32_t) (esp_timer_get_time() - t0);
    v->load_pieces++;
    if (us > v->load_max_us)
      v->load_max_us = us;
    if (got < 0) {
      ESP_LOGW(TAG, "Picture %u didn't load", (unsigned) id);
      return;
    }
    if (got == 0)
      return;
  }
  if (v->load_now)
    this->library_now_in_();
  else if (this->card_between_(millis(), true))
    this->library_show_in_();
  // Else another page has the screen since the last check: library_tick_
  // drops the turn, and the picture keeps its place.
}

// The picture in PictureCard over the whole screen (picture_over.h).
// since_ms is when its time on screen started.
void GamedayComponent::library_now_up_(const LibItem &it, uint32_t since_ms, bool rot) {
  LibView *v = this->lib_view_;
  v->over.up(this->pictures_, !rot);
  v->now_rot = rot;
  v->now_id = it.id;
  v->now_ms = since_ms;
}

// Loads again the picture Show now took from PictureCard: a library
// picture (slot kPicSlots), it, or one of the four by its slot.
bool GamedayComponent::library_reload_(int slot, const LibItem &it) {
  if (slot < ::espn::kPicSlots)
    return this->pictures_.show(slot);
  ::espn::PsBytes file;
  return it.id != 0 && read_file(this->media_, it, file) && decode(this->pictures_, it, file);
}

void GamedayComponent::library_now_end_(bool tell) {
  LibView *v = this->lib_view_;
  if (v == nullptr || v->now_id == 0)
    return;
  v->over.down();  // nothing points at a canvas PictureCard frees
  const bool rot = v->now_rot;
  v->now_id = 0;
  v->now_rot = false;
  this->pictures_.hide();
  this->pic_since_ms_ = millis();  // the card's next turn counts from here
  if (!rot)
    ESP_LOGI(TAG, "Show now: done");
  if (tell && !this->keep_up() && !this->rare_up_())  // Keep score or a rare plane is still over it
    this->fire_action_("show_now_done");
}

// A time of day: at its minute by the panel's clock the picture comes up
// over the board like Show now, once. busy: a game is on, the screen is
// dark, another page or a card is up, Show between games is off, or
// (covered) another picture is over the screen or on its way. The picture
// waits for the screen up to kLibTimeLate minutes (LibTime::turn), then for
// the next day.
bool GamedayComponent::library_time_tick_(bool covered, bool busy) {
  LibView *v = this->lib_view_;
  if (this->time_ == nullptr)
    return false;
  const ESPTime t = this->time_->now();
  if (!t.is_valid())
    return false;
  const int32_t at = ::espn::lib_day_number(t.year, t.month, t.day_of_month) * ::espn::kLibMinutes + t.hour * 60 +
                     t.minute;
  // A few let go in one tick at the most; the rest at the next.
  for (int i = 0; i < 4; i++) {
    ::espn::LibTime::Turn turn;
    LibItem timed;
    const uint32_t now = millis();
    // Asked on every tick, busy or not, so a hold is over 5 s after it began.
    const bool holding = v->time.holding(now);
    if (!this->media_->try_time_turn(v->time, at, !busy && !holding, turn, timed))
      return false;  // the list is being saved: at the next tick
    char clock[12];
    ::espn::lib_clock_text(turn.minute, clock, sizeof(clock));
    if (turn.what == ::espn::LibTime::Do::SHOW) {
      // One whose file doesn't start to load is tried again for a minute,
      // then passed over: the minute's next picture is tried.
      if (this->library_now_(timed.id))
        ESP_LOGI(TAG, "A time of day: %s, \"%s\" (%u) is on its way", clock, timed.name, (unsigned) timed.id);
      else if (v->time.put_back(now))
        ESP_LOGW(TAG, "A time of day: %s, \"%s\" (%u) didn't load, trying again", clock, timed.name,
                 (unsigned) timed.id);
      else
        ESP_LOGW(TAG, "A time of day: %s, \"%s\" (%u) didn't load, it waits a day", clock, timed.name,
                 (unsigned) timed.id);
      return true;
    }
    if (turn.what != ::espn::LibTime::Do::LATE)
      return false;
    ESP_LOGI(TAG, "A time of day: %s had no free screen for %d minutes (%s), \"%s\" waits a day", clock,
             (int) ::espn::kLibTimeLate,
             covered ? "another picture was up" : "the board was busy or Show between games off", timed.name);
  }
  return false;
}

// Pin as the idle screen: a pinned picture has the picture card for as
// long as it is between games, in place of the turns, and the other cards
// wait for the picture card as they always do. Several pinned ones take
// turns, a stint each. A message that holds the board keeps it, and Show
// now, a win's picture or a timed one goes over the pin and it comes back.
// True when the tick is the pin's; false leaves it to the turns.
bool GamedayComponent::library_pin_tick_(uint32_t now, bool between) {
  LibView *v = this->lib_view_;
  LibItem pin;
  uint32_t version = 0;
  const int pinned = this->media_->try_next_with(v->pin_id, ::espn::LIB_PIN, pin, &version);
  if (pinned < 0)
    return true;
  // A change to the library starts the tries again: the owner may have
  // pinned another picture, or made room for this one.
  if (version != v->pin_version) {
    v->pin_version = version;
    v->pin_tries = 0;
  }
  ::espn::LibPinIn pi;
  pi.pinned = pinned > 0;
  pi.on = this->card_on(::espn::Card::PICTURE) && !this->rot_pictures_();
  pi.idle = between && !this->msg_covers_();
  pi.up = v->pin_up;
  pi.shown = this->pic_shown_;
  pi.up_ms = now - this->pic_since_ms_;
  pi.page_ms = this->pictures_.page_ms();
  pi.next_id = pin.id;
  pi.shown_id = this->pic_shown_ ? this->pictures_.shown_id() : 0;
  if (pi.shown_id != 0) {
    LibItem shown;
    const int found = this->media_->try_find(pi.shown_id, shown);
    if (found < 0)
      return true;
    pi.shown_pinned = found > 0 && (shown.rules & ::espn::LIB_PIN) != 0;
  }
  pi.asked_ms = now - v->pin_ms;
  pi.tries = v->pin_tries;
  const ::espn::LibPin step = ::espn::lib_pin_step(pi);
  v->pin_tries = ::espn::lib_pin_tries(step, pi);
  v->pin_id = ::espn::lib_pin_last(step, pi, v->pin_id);
  switch (step) {
    case ::espn::LibPin::TURNS:
      return false;
    case ::espn::LibPin::KEEP:
    case ::espn::LibPin::WAIT:
      return true;
    case ::espn::LibPin::LATER:
      if (v->pin_up)
        ESP_LOGW(TAG, "Idle screen: no pinned picture loaded in %u tries, the turns go on and the next try is in %u min",
                 (unsigned) pi.tries, (unsigned) (::espn::kLibPinSlowMs / 60000));
      v->pin_up = false;
      return false;
    case ::espn::LibPin::AGAIN:
      this->pic_since_ms_ = now;
      return true;
    case ::espn::LibPin::HOLD:
      v->pin_up = false;
      return true;
    case ::espn::LibPin::DOWN:
      if (v->pin_up)  // else a turn's picture, up when one was pinned with the board busy
        ESP_LOGI(TAG, "Idle screen: down, %s",
                 !pi.pinned ? "nothing pinned now"
                 : !pi.on   ? "Show between games is off or your list has its own pictures"
                            : "something else has the board");
      v->pin_up = false;
      this->library_hide_();
      return true;
    case ::espn::LibPin::SHOW:
      v->pin_up = true;
      v->pin_ms = now;
      ESP_LOGI(TAG, "Idle screen: \"%s\" (%u)", pin.name, (unsigned) pin.id);
      this->library_show_(pin);
      return true;
  }
  return false;
}

void GamedayComponent::library_tick_() {
  LibView *v = this->lib_view_;
  // Both before now is read: a picture the load puts up takes millis() as
  // its start, and an earlier now would make its time on screen look over
  // at once. A piece of the file loading, then Show now asked for since the
  // last pass (the last tap wins), whose block of up to 1 MB is taken a
  // pass before its first piece is read.
  this->library_load_tick_();
  const uint32_t want = this->now_want_.exchange(0);
  if (want != 0)
    this->library_now_(want);
  const uint32_t now = millis();
  // A GIF's frames keep their own time, checked every loop.
  if (this->pictures_.shown() && this->pictures_.tick(now)) {
    if (v->now_id != 0)
      v->over.frame();
    else if (this->pic_shown_)
      this->fire_action_("picture_frame");
  }
  if (now - this->pic_tick_ms_ < 250)
    return;
  this->pic_tick_ms_ = now;
  // The try_ lookups skip this tick while the web server task saves the
  // list, rather than wait on it (media_store.h).
  LibItem it;
  if (v->now_id != 0) {
    // Show now stays for its time, unless its picture was deleted. The
    // rotation takes its own down.
    const int found = this->media_->try_find(v->now_id, it);
    if (found == 0 || (!v->now_rot && now - v->now_ms >= this->pictures_.page_ms()))
      this->library_now_end_();
    else
      this->library_time_tick_(true, true);  // the minutes go by under it all the same
    return;
  }
  // Deleted while it was up.
  if (this->pic_shown_) {
    const int found = this->media_->try_find(this->pictures_.shown_id(), it);
    if (found < 0)
      return;
    if (found == 0) {
      this->library_hide_();
      return;
    }
  }
  // Nor over the message or news card (or 10 s after either), the Top 25
  // card or the season card, as with the four pictures (picture_tick_).
  const bool between = this->card_between_(now, true) && !this->msg_shown_ &&
                       now - this->msg_since_ms_ >= ::espn::kMsgPageMs && !this->news_shown_ &&
                       now - this->news_since_ms_ >= ::espn::kMsgPageMs && !this->list_card_up_() &&
                       !this->season_shown_;
  if (v->load.active()) {
    // A turn's picture on its way is dropped when the card's time ends
    // before it is in, and has the next turn; Show now's comes up over any
    // page.
    if (!v->load_now && !(between && this->card_on(::espn::Card::PICTURE) && !this->rot_pictures_())) {
      ESP_LOGI(TAG, "Picture %u: its turn ended before it loaded", (unsigned) v->load.it.id);
      v->load.clear();
      if (!v->pin_up)
        v->last_id = v->prev_id;
    }
    this->library_time_tick_(true, true);
    return;
  }
  // What keeps a picture from coming up over the board by a rule: a game
  // on, the screen dark or a page picked, or a win whose show is waiting or
  // up.
  auto over_busy = [this, now]() {
    return !this->card_between_(now, true) || this->sport_.wins.n != 0 || this->walk_off_win_ms_ != 0;
  };
  // After your team wins: over the board like Show now, for the picture's
  // time, once the win's show is over and no game is on. It plays in the
  // picture card's place, so Show between games has to be on.
  if (v->win.pending != 0) {
    const bool busy = over_busy();
    LibItem won;
    const int any = busy ? 0 : this->media_->try_next_with(v->win.last_id, ::espn::LIB_WIN, won);
    if (any < 0)
      return;
    switch (v->win.step(now, busy)) {
      case ::espn::LibWin::Step::SHOW:
        if (any == 0 || !this->card_on(::espn::Card::PICTURE)) {
          ESP_LOGI(TAG, "After your team wins: %s", any == 0 ? "no picture has it on" : "Show between games is off");
          v->win.clear();  // nor for any other win waiting
          break;
        }
        if (!this->library_now_(won.id)) {
          // Its file didn't start to load: the win waits and tries again,
          // within its own limit, with the same picture.
          v->win.put_back(now);
          ESP_LOGW(TAG, "After your team wins: \"%s\" (%u) didn't load, trying again", won.name, (unsigned) won.id);
          break;
        }
        v->win.last_id = won.id;
        ESP_LOGI(TAG, "After your team wins: \"%s\" (%u)", won.name, (unsigned) won.id);
        return;
      case ::espn::LibWin::Step::DROP:
        ESP_LOGI(TAG, "After your team wins: no picture within 10 minutes of the win, the screen was busy or it didn't load");
        break;
      default:
        break;
    }
  }
  // The date and morning rules play by the panel's local time, once the
  // clock is set.
  ::espn::LibNow ln;
  if (this->time_ != nullptr) {
    const ESPTime t = this->time_->now();
    ln.clock_ok = t.is_valid();
    ln.month = t.month;
    ln.day = t.day_of_month;
    // Game day morning follows the favorites: their entries are the main
    // loop's (favorites.h), and a button-only team counts only while its
    // button is in use.
    if (ln.clock_ok && t.hour >= ::espn::kLibMorningFrom && t.hour < ::espn::kLibMorningUntil &&
        this->favorites_mode_())
      for (const auto &e : this->fav_) {
        if (this->fav_off_(e) || !e.game.valid || e.game.kickoff_epoch <= 0)
          continue;
        const ::espn::LibGame g =
            ::espn::lib_game(e.game, [](int64_t at) { return ESPTime::from_epoch_local((time_t) at); });
        if (::espn::lib_game_morning(ln, t.hour, (int64_t) t.timestamp, g)) {
          ln.morning = true;
          break;
        }
      }
  }
  if (this->library_time_tick_(false, !this->card_on(::espn::Card::PICTURE) || over_busy()))
    return;
  if (this->library_pin_tick_(now, between))
    return;
  LibItem next;
  const int any = this->media_->try_next_turn(v->last_id, ln, next);
  if (any < 0)
    return;
  const bool on = any > 0 && this->card_on(::espn::Card::PICTURE) && !this->rot_pictures_();
  ::espn::MsgTurn turn = ::espn::msg_turn(on, between, this->pic_shown_, now - this->pic_since_ms_,
                                          ::espn::kPicEveryMin, this->pictures_.page_ms());
  if (turn == ::espn::MsgTurn::NONE)
    return;
  if (turn == ::espn::MsgTurn::SHOW) {
    // A file that won't load waits for the next turn, which tries the next one.
    this->library_show_(next);
  } else {
    this->library_hide_();
  }
}

// ---- A library picture as a row of the owner's rotation (rotation_screen.cpp) ----

// Whether the library has the picture: 1 yes, 0 no, -1 while the web server
// task saves the list.
int GamedayComponent::library_rot_has_(uint32_t id) const {
  if (this->media_ == nullptr || !this->media_->ready() || this->lib_view_ == nullptr)
    return 0;
  LibItem it;
  return this->media_->try_find(id, it);
}

bool GamedayComponent::library_rot_up_(uint32_t id) const {
  const LibView *v = this->lib_view_;
  return v != nullptr && v->now_id == id && v->now_rot;
}

bool GamedayComponent::library_rot_loading_(uint32_t id) const {
  const LibView *v = this->lib_view_;
  return v != nullptr && v->load.active() && v->load_now && v->load_rot && v->load.it.id == id;
}

// A picture somebody tapped Show now on is up or on its way.
bool GamedayComponent::library_tapped_() const {
  const LibView *v = this->lib_view_;
  return v != nullptr && ((v->now_id != 0 && !v->now_rot) || (v->load.active() && v->load_now && !v->load_rot) ||
                          this->now_want_.load(std::memory_order_relaxed) != 0);
}

// The rotation's Show now takes over from one tapped on a picture: that one
// is let go, up, on its way or waiting.
void GamedayComponent::library_untap_() {
  LibView *v = this->lib_view_;
  this->now_want_.store(0);
  if (v == nullptr)
    return;
  if (v->load.active() && v->load_now && !v->load_rot)
    v->load.clear();
  if (!v->now_rot)
    this->library_now_end_();
}

// The rotation moved to the library picture id. Another of its rows still
// loading is dropped, or it would come up over this one when it was in.
void GamedayComponent::library_rot_only_(uint32_t id) {
  LibView *v = this->lib_view_;
  if (v != nullptr && v->load.active() && v->load_now && v->load_rot && v->load.it.id != id)
    v->load.clear();
}

// The rotation's picture, under everything else on the top layer again.
void GamedayComponent::library_rot_back_() {
  if (this->lib_view_ != nullptr && this->lib_view_->now_rot)
    this->lib_view_->over.front(false);
}

void GamedayComponent::library_rot_end_() {
  LibView *v = this->lib_view_;
  if (v == nullptr)
    return;
  if (v->load.active() && v->load_now && v->load_rot)
    v->load.clear();
  if (v->now_rot)
    this->library_now_end_();
}

}  // namespace esphome::gameday

#endif  // USE_STORAGE_AREA
