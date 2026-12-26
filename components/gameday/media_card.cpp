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
  lv_obj_t *top{nullptr};   // Show now's black box on LVGL's top layer, made the first time
  lv_obj_t *top_img{nullptr};
  lv_image_dsc_t dsc{};     // Show now's picture, pointing at PictureCard's canvas
  uint32_t now_id{0};       // Show now's picture, 0 when none
  uint32_t now_ms{0};       // when it went up
  // The picture whose file is being read, a piece each loop pass
  // (library_load_tick_), for Show now or else for the card's turn. One
  // at a time: a later ask takes the place of the one going.
  MediaStore::Load load;
  bool load_now{false};
  uint16_t load_pieces{0};
  uint32_t load_max_us{0};  // the longest piece, for the log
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
  v->prev_id = v->last_id;
  v->last_id = it.id;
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

bool GamedayComponent::show_now_up() const { return this->lib_view_ != nullptr && this->lib_view_->now_id != 0; }

// Show now takes the one decoded picture from whatever has it: the
// picture card, or an earlier Show now. Its file is read first, a piece a
// loop pass, with the screen as it is; when it doesn't decode the picture
// it took is put back, so a bad file leaves the screen as it was.
//
// Over the Effects page, "show_now" pauses the effect and "show_now_done"
// starts it again (pages/effects.yaml gd_fx_hold, gd_fx_unhold): the
// effect draws with LVGL paused, so the picture would play unseen.
void GamedayComponent::library_now_(uint32_t id) {
  LibView *v = this->lib_view_;
  if (v == nullptr)
    return;
  if (v->load.active() && v->load_now && v->load.it.id == id)
    return;  // another tap on the picture on its way
  if (id == v->now_id) {
    // Up already: its time starts again, with no second read. Any other
    // picture on its way gives way to this tap.
    v->load.clear();
    v->now_ms = millis();
    ESP_LOGI(TAG, "Show now: %u again, for %u s", (unsigned) id, (unsigned) (this->pictures_.page_ms() / 1000));
    return;
  }
  LibItem it;
  const int found = this->media_->try_find(id, it);
  if (found < 0) {
    // The web server task is saving the list (media_store.h): next pass,
    // unless a later tap has asked for another picture by then.
    uint32_t none = 0;
    this->now_want_.compare_exchange_strong(none, id);
    return;
  }
  if (found == 0) {
    ESP_LOGW(TAG, "Show now: picture %u is gone", (unsigned) id);
    return;
  }
  // The last tap wins: a load going, Show now's or a turn's, gives way, and
  // its block is freed before this one is taken. A turn's picture keeps its
  // place: it has the next turn, as when its turn ends before it is in.
  if (v->load.active() && !v->load_now) {
    ESP_LOGI(TAG, "Picture %u: its turn gave way to Show now", (unsigned) v->load.it.id);
    v->last_id = v->prev_id;
  }
  v->load.clear();
  v->load_now = true;
  v->load_pieces = 0;
  v->load_max_us = 0;
  if (!this->media_->load_start(it, v->load))
    ESP_LOGW(TAG, "Picture %u didn't load", (unsigned) id);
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
  if (!decode(this->pictures_, it, file)) {
    // Until put back, the page and the top layer point at a canvas that
    // was freed; both are set again before LVGL next draws.
    if (was_now != 0) {
      if (this->library_reload_(was_slot, back)) {
        this->library_now_up_(back, was_now_ms);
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
  this->library_now_up_(it, millis());
  ESP_LOGI(TAG, "Show now: \"%s\" (%u), %ux%u on %dx%d, for %u s, read in %u pieces, longest %u ms", it.name,
           (unsigned) id, it.w, it.h, (int) screen_w(), (int) screen_h(), (unsigned) (this->pictures_.page_ms() / 1000),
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
  else if (this->card_between_(millis()))
    this->library_show_in_();
  // Else another page has the screen since the last check: library_tick_
  // drops the turn, and the picture keeps its place.
}

// The picture in PictureCard over the whole screen, whatever its shape,
// with the picture in the middle: pixel for pixel, or half size when it is
// wider than the screen. since_ms is when its time on screen started.
void GamedayComponent::library_now_up_(const LibItem &it, uint32_t since_ms) {
  LibView *v = this->lib_view_;
  if (v->top == nullptr) {
    v->top = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(v->top);
    lv_obj_set_style_bg_color(v->top, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(v->top, LV_OPA_COVER, 0);
    lv_obj_remove_flag(v->top, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(v->top, LV_OBJ_FLAG_CLICKABLE);
    v->top_img = lv_image_create(v->top);
  }
  const int32_t W = screen_w(), H = screen_h();
  const uint16_t w = this->pictures_.width(), h = this->pictures_.height();
  lv_obj_set_pos(v->top, 0, 0);
  lv_obj_set_size(v->top, W, H);
  memset(&v->dsc, 0, sizeof(v->dsc));
  v->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  v->dsc.header.cf = LV_COLOR_FORMAT_RGB565;
  v->dsc.header.w = w;
  v->dsc.header.h = h;
  v->dsc.header.stride = w * 2;
  v->dsc.data = this->pictures_.pixels();
  v->dsc.data_size = (uint32_t) w * h * 2;
  lv_image_set_src(v->top_img, &v->dsc);
  lv_obj_set_size(v->top_img, w, h);
  lv_image_set_pivot(v->top_img, w / 2, h / 2);
  lv_image_set_scale(v->top_img, ::espn::pic_scale(w, W));
  lv_obj_center(v->top_img);
  lv_obj_move_foreground(v->top);
  lv_obj_remove_flag(v->top, LV_OBJ_FLAG_HIDDEN);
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
  lv_obj_add_flag(v->top, LV_OBJ_FLAG_HIDDEN);
  lv_image_set_src(v->top_img, nullptr);  // nothing points at a canvas PictureCard frees
  v->now_id = 0;
  this->pictures_.hide();
  this->pic_since_ms_ = millis();  // the card's next turn counts from here
  ESP_LOGI(TAG, "Show now: done");
  if (tell && !this->keep_up())  // Keep score is still over it
    this->fire_action_("show_now_done");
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
      lv_obj_invalidate(v->top_img);  // the build keeps no image cache: a redraw reads the canvas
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
    // Show now stays for its time, unless its picture was deleted.
    const int found = this->media_->try_find(v->now_id, it);
    if (found == 0 || now - v->now_ms >= this->pictures_.page_ms())
      this->library_now_end_();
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
  const bool between = this->card_between_(now) && !this->msg_shown_ &&
                       now - this->msg_since_ms_ >= ::espn::kMsgPageMs && !this->news_shown_ &&
                       now - this->news_since_ms_ >= ::espn::kMsgPageMs && !this->list_card_up_() &&
                       !this->season_shown_;
  if (v->load.active()) {
    // A turn's picture on its way is dropped when the card's time ends
    // before it is in, and has the next turn; Show now's comes up over any
    // page.
    if (!v->load_now && !(between && this->card_on(::espn::Card::PICTURE))) {
      ESP_LOGI(TAG, "Picture %u: its turn ended before it loaded", (unsigned) v->load.it.id);
      v->load.clear();
      v->last_id = v->prev_id;
    }
    return;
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
        ::espn::LibGame g;
        g.pre = e.game.state == GameState::PRE;
        g.kickoff = e.game.kickoff_epoch;
        const ESPTime k = ESPTime::from_epoch_local((time_t) g.kickoff);
        g.month = k.month;
        g.day = k.day_of_month;
        if (::espn::lib_game_morning(ln, t.hour, (int64_t) t.timestamp, g)) {
          ln.morning = true;
          break;
        }
      }
  }
  LibItem next;
  const int any = this->media_->try_next_turn(v->last_id, ln, next);
  if (any < 0)
    return;
  const bool on = any > 0 && this->card_on(::espn::Card::PICTURE);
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

}  // namespace esphome::gameday

#endif  // USE_STORAGE_AREA
