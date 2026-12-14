// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// The owner's pictures (picture.h) outside the card between games: Show now,
// over whatever page is up, for the picture's time on screen; and the
// Pictures page (pages/pictures.yaml), which keeps one picture on or shows
// each in turn, like a picture frame. Both point an LVGL image at the one
// canvas PictureCard decodes into, as the card does, so only one picture is
// decoded at a time: Show now first, then the page, then the card.
#include "gameday.h"

#include <cstring>
#include <new>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday.picture";

// Main loop only: made at boot in PSRAM (set_pics_page), read and written by
// the main loop's picture tick and the deferred web requests.
struct GamedayComponent::PicView {
  lv_obj_t *page{nullptr};      // the Pictures page
  lv_obj_t *page_img{nullptr};  // its picture
  lv_obj_t *page_lbl{nullptr};  // its words with no picture to show
  lv_obj_t *top{nullptr};       // Show now's black box on LVGL's top layer, made the first time
  lv_obj_t *top_img{nullptr};
  lv_image_dsc_t dsc{};         // the picture up now, whichever view shows it
  int now_slot{-1};             // Show now's picture, -1 when none
  uint32_t now_ms{0};           // when it went up
  bool page_on{false};          // the Pictures page is up on a lit screen
  int page_slot{-1};            // the picture on the page, -1 for none
  uint32_t page_ms{0};          // when it went up
};

namespace {

// img at the middle of a W x H space, showing the picture whole: smaller
// when it is bigger than the space, else pixel for pixel.
void pic_point(lv_obj_t *img, lv_image_dsc_t &dsc, uint16_t w, uint16_t h, const uint8_t *px, int32_t W, int32_t H) {
  memset(&dsc, 0, sizeof(dsc));
  dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  dsc.header.cf = LV_COLOR_FORMAT_RGB565;
  dsc.header.w = w;
  dsc.header.h = h;
  dsc.header.stride = w * 2;
  dsc.data = px;
  dsc.data_size = (uint32_t) w * h * 2;
  lv_image_set_src(img, &dsc);
  lv_obj_set_size(img, w, h);
  lv_image_set_pivot(img, w / 2, h / 2);
  lv_image_set_scale(img, ::espn::pic_scale(w, W, h, H));
  lv_obj_center(img);
  lv_obj_remove_flag(img, LV_OBJ_FLAG_HIDDEN);
}

void pic_unpoint(lv_obj_t *img) {
  if (img == nullptr)
    return;
  lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
  lv_image_set_src(img, nullptr);  // nothing points at a canvas PictureCard frees
}

int32_t screen_w() { return lv_display_get_horizontal_resolution(lv_display_get_default()); }
int32_t screen_h() { return lv_display_get_vertical_resolution(lv_display_get_default()); }

}  // namespace

void GamedayComponent::set_pics_page(lv_obj_t *page, const lv_font_t *font) {
  if (this->pv_ == nullptr)
    this->pv_ = new (::espn::psram_alloc(sizeof(PicView))) PicView();
  PicView &v = *this->pv_;
  v.page = page;
  v.page_img = lv_image_create(page);
  lv_obj_add_flag(v.page_img, LV_OBJ_FLAG_HIDDEN);
  v.page_lbl = lv_label_create(page);
  lv_obj_set_style_text_font(v.page_lbl, font, 0);
  lv_obj_set_style_text_color(v.page_lbl, lv_color_hex(0xC0C0C0), 0);
  lv_obj_set_style_text_align(v.page_lbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(v.page_lbl, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(v.page_lbl, screen_w() < 128 ? screen_w() : 128);
  lv_label_set_text(v.page_lbl, "No pictures yet. Add them on the device page.");
  lv_obj_center(v.page_lbl);
  lv_obj_add_flag(v.page_lbl, LV_OBJ_FLAG_HIDDEN);
}

void GamedayComponent::set_pics_picked(bool picked) {
  ::espn::PicPrefs p = this->pictures_.prefs();
  const uint8_t page = picked ? 1 : 0;
  if (p.page == page)
    return;
  p.page = page;
  // Kept on until something else is picked: away from the page, the next
  // visit shows each picture in turn again.
  if (!picked)
    p.pinned = 0;
  this->pictures_.set_prefs(p);
  ESP_LOGI(TAG, picked ? "Pictures picked under Showing" : "Pictures no longer picked under Showing");
  this->sync_soon();
}

// Show now: the picture over whatever is up, for its time on screen.
void GamedayComponent::picture_now_(int slot) {
  if (this->pv_ == nullptr)
    return;
  PicView &v = *this->pv_;
  if (this->pic_shown_)
    this->picture_show_(-1);  // the card comes down first: one picture is decoded at a time
  if (!this->pictures_.show(slot)) {
    ESP_LOGW(TAG, "Show now: picture %d didn't load", slot + 1);
    return;
  }
  if (v.top == nullptr) {
    v.top = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(v.top);
    lv_obj_set_style_bg_color(v.top, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(v.top, LV_OPA_COVER, 0);
    lv_obj_remove_flag(v.top, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(v.top, LV_OBJ_FLAG_CLICKABLE);
    v.top_img = lv_image_create(v.top);
  }
  lv_obj_set_pos(v.top, 0, 0);
  lv_obj_set_size(v.top, screen_w(), screen_h());
  pic_point(v.top_img, v.dsc, this->pictures_.width(), this->pictures_.height(), this->pictures_.pixels(), screen_w(),
            screen_h());
  lv_obj_move_foreground(v.top);
  lv_obj_remove_flag(v.top, LV_OBJ_FLAG_HIDDEN);
  // The page's own image let go of the canvas it pointed at.
  pic_unpoint(v.page_img);
  v.page_slot = -1;
  v.now_slot = slot;
  v.now_ms = millis();
  ESP_LOGI(TAG, "Show now: picture %d, %ux%u, for %u s", slot + 1, this->pictures_.width(), this->pictures_.height(),
           (unsigned) (this->pictures_.page_ms() / 1000));
  this->rebuild_state_(&this->last_fields_);
}

// Keep it on: the Pictures page, with this picture on it until something else
// is picked. -1: the page shows each picture in turn.
void GamedayComponent::picture_keep_(int slot) {
  ::espn::PicPrefs p = this->pictures_.prefs();
  p.pinned = slot < 0 ? 0 : (uint8_t) (slot + 1);
  p.page = 1;
  this->pictures_.set_prefs(p);
  if (this->pv_ != nullptr)
    this->pv_->page_slot = -1;  // drawn again at the next tick
  ESP_LOGI(TAG, slot < 0 ? "Pictures page: each picture in turn" : "Pictures page: picture %d kept on", slot + 1);
  const FxState *f = this->fx_state_;
  if (f != nullptr && f->page != nullptr && !this->fx_page_is_("Pictures"))
    f->page->make_call().set_option("Pictures").perform();
  this->rebuild_state_(&this->last_fields_);
}

int GamedayComponent::picture_now_slot_() const { return this->pv_ != nullptr ? this->pv_->now_slot : -1; }

// A GIF's next frame on the canvas: the view showing it draws again.
void GamedayComponent::picture_view_frame_() {
  if (this->pv_ == nullptr)
    return;
  PicView &v = *this->pv_;
  if (v.now_slot >= 0 && v.top_img != nullptr)
    lv_obj_invalidate(v.top_img);
  else if (v.page_slot >= 0 && v.page_img != nullptr)
    lv_obj_invalidate(v.page_img);
}

bool GamedayComponent::picture_view_tick_(uint32_t now, const ::espn::PicInfo *slots) {
  if (this->pv_ == nullptr)
    return false;
  PicView &v = *this->pv_;
  // Deleted or replaced while it was up.
  const bool gone = this->pictures_.shown() && slots[this->pictures_.shown_slot()].id != this->pictures_.shown_id();
  if (v.now_slot >= 0) {
    if (!gone && now - v.now_ms < this->pictures_.page_ms())
      return true;
    lv_obj_add_flag(v.top, LV_OBJ_FLAG_HIDDEN);
    pic_unpoint(v.top_img);
    v.now_slot = -1;
    this->pictures_.hide();
    ESP_LOGI(TAG, "Show now: done");
    this->rebuild_state_(&this->last_fields_);
  }
  bool on = false;
  const FxState *f = this->fx_state_;
  if (f != nullptr && f->page != nullptr) {
    auto at = f->page->active_index();
    const char *page = at.has_value() ? f->page->option_at(*at) : nullptr;
    on = page != nullptr && strcmp(page, "Pictures") == 0;
  }
  on = on && v.page != nullptr && this->power_on_ && this->display_on() && this->guard_brightness(255) != 0;
  if (on != v.page_on) {
    v.page_on = on;
    ESP_LOGI(TAG, on ? "Pictures page: up" : "Pictures page: down");
    if (!on) {
      pic_unpoint(v.page_img);
      v.page_slot = -1;
      if (!this->pic_shown_)
        this->pictures_.hide();
    }
  }
  if (!v.page_on)
    return false;
  if (this->pic_shown_)
    this->picture_show_(-1);  // the card's picture makes way for the page's
  const ::espn::PicPrefs p = this->pictures_.prefs();
  const int pinned = p.pinned - 1;
  int want = v.page_slot;
  if (pinned >= 0 && slots[pinned].kind != (uint8_t) ::espn::PicKind::NONE) {
    want = pinned;
  } else if (v.page_slot < 0 || gone || slots[v.page_slot].kind == (uint8_t) ::espn::PicKind::NONE ||
             now - v.page_ms >= this->pictures_.page_ms()) {
    want = ::espn::pic_next_slot(slots, v.page_slot);
    // One picture alone: it stays, its GIF looping.
    if (want == v.page_slot && !gone && this->pictures_.shown())
      v.page_ms = now;
  }
  if (want == v.page_slot && !gone && (want < 0 || this->pictures_.shown())) {
    if (want < 0 && v.page_lbl != nullptr)
      lv_obj_remove_flag(v.page_lbl, LV_OBJ_FLAG_HIDDEN);  // no pictures: the page says where to add them
    return true;
  }
  v.page_slot = -1;
  if (want >= 0 && this->pictures_.show(want)) {
    v.page_slot = want;
    v.page_ms = now;
    pic_point(v.page_img, v.dsc, this->pictures_.width(), this->pictures_.height(), this->pictures_.pixels(),
              screen_w(), screen_h());
    ESP_LOGI(TAG, "Pictures page: picture %d, %ux%u", want + 1, this->pictures_.width(), this->pictures_.height());
  } else {
    pic_unpoint(v.page_img);
    this->pictures_.hide();
  }
  if (v.page_lbl != nullptr) {
    if (v.page_slot < 0)
      lv_obj_remove_flag(v.page_lbl, LV_OBJ_FLAG_HIDDEN);
    else
      lv_obj_add_flag(v.page_lbl, LV_OBJ_FLAG_HIDDEN);
  }
  return true;
}

}  // namespace gameday
}  // namespace esphome
