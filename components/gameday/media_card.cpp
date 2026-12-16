// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The media library on the board (media_lib.h, media_store.h): its pictures
// take the picture card's turns between games, as the four kept in the
// settings flash do on a panel without a storage area, and Show now puts
// one over whatever page is up for its time on screen. Both decode through
// the one PictureCard, so only one picture is decoded at a time: Show now
// takes it from the card. In a file of its own so gameday.cpp's literal
// pool stays in range.
#include "esphome/core/defines.h"  // USE_STORAGE
#include "gameday.h"

#ifdef USE_STORAGE

#include <cstring>
#include <new>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::gameday {

static const char *const TAG = "gameday.library";

using ::espn::LibItem;

// Main loop only, in PSRAM: made with the store at boot (library_setup_).
struct GamedayComponent::LibView {
  uint32_t last_id{0};      // the picture whose turn came last
  lv_obj_t *top{nullptr};   // Show now's black box on LVGL's top layer, made the first time
  lv_obj_t *top_img{nullptr};
  lv_image_dsc_t dsc{};     // Show now's picture, pointing at PictureCard's canvas
  uint32_t now_id{0};       // Show now's picture, 0 when none
  uint32_t now_ms{0};       // when it went up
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
         this->pictures_.shown_slot() == ::espn::kPicSlots;
}

// The file into PictureCard, for the card or Show now. The card's own
// picture comes down first.
static bool load(MediaStore *store, PictureCard &card, uint32_t id, LibItem &it) {
  ::espn::PsVector<uint8_t> file;
  if (!store->find(id, it) || !store->read(id, file)) {
    ESP_LOGW(TAG, "Picture %u didn't load", (unsigned) id);
    return false;
  }
  if (!card.show_file(pic_info(it), file)) {
    ESP_LOGW(TAG, "Picture %u didn't decode", (unsigned) id);
    return false;
  }
  return true;
}

bool GamedayComponent::library_show_(uint32_t id) {
  this->pic_since_ms_ = millis();
  this->lib_view_->last_id = id;
  const bool was = this->pic_shown_;
  LibItem it;
  this->pic_shown_ = load(this->media_, this->pictures_, id, it);
  if (this->pic_shown_)
    ESP_LOGI(TAG, "Picture card: \"%s\" (%u), %ux%u, %u frames, up for %u s", it.name, (unsigned) id, it.w, it.h,
             it.frames, (unsigned) (this->pictures_.page_ms() / 1000));
  if (this->pic_shown_ || was)
    this->fire_action_("picture");  // gd_picture_card in firmware/pages/gameday-live.yaml
  return this->pic_shown_;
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

// Over the Effects page, "show_now" pauses the effect and "show_now_done"
// starts it again (pages/effects.yaml gd_fx_hold, gd_fx_unhold): the
// effect draws with LVGL paused, so the picture would play unseen.
void GamedayComponent::library_now_(uint32_t id) {
  LibView *v = this->lib_view_;
  if (v == nullptr)
    return;
  const bool was = v->now_id != 0;
  if (was)
    this->library_now_end_(false);  // the next picture follows: the effect stays paused
  this->library_hide_();            // one picture is decoded at a time
  LibItem it;
  if (!load(this->media_, this->pictures_, id, it)) {
    if (was)
      this->fire_action_("show_now_done");
    return;
  }
  if (v->top == nullptr) {
    v->top = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(v->top);
    lv_obj_set_style_bg_color(v->top, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(v->top, LV_OPA_COVER, 0);
    lv_obj_remove_flag(v->top, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(v->top, LV_OBJ_FLAG_CLICKABLE);
    v->top_img = lv_image_create(v->top);
  }
  // The whole screen, whatever its shape, with the picture in the middle:
  // pixel for pixel, or half size when it is wider than the screen.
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
  v->now_id = id;
  v->now_ms = millis();
  ESP_LOGI(TAG, "Show now: \"%s\" (%u), %ux%u on %dx%d, for %u s", it.name, (unsigned) id, w, h, (int) W, (int) H,
           (unsigned) (this->pictures_.page_ms() / 1000));
  this->fire_action_("show_now");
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
  if (tell)
    this->fire_action_("show_now_done");
}

void GamedayComponent::library_tick_() {
  LibView *v = this->lib_view_;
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
  LibItem next;
  const int any = this->media_->try_next_turn(v->last_id, next);
  if (any < 0)
    return;
  const bool on = any > 0 && this->card_on(::espn::Card::PICTURE);
  ::espn::MsgTurn turn = ::espn::msg_turn(on, between, this->pic_shown_, now - this->pic_since_ms_,
                                          ::espn::kPicEveryMin, this->pictures_.page_ms());
  if (turn == ::espn::MsgTurn::NONE)
    return;
  if (turn == ::espn::MsgTurn::SHOW) {
    // A file that won't load waits for the next turn, which tries the next one.
    this->library_show_(next.id);
  } else {
    this->library_hide_();
  }
}

}  // namespace esphome::gameday

#endif  // USE_STORAGE
