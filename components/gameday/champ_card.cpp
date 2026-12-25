// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// The Champions card's turns between games, and its picture: a canvas over
// the board that champ_card.h draws into. Made here rather than as a YAML
// widget, as the golf card's is: every widget in YAML is an object in static
// internal RAM. The state and the picture are in PSRAM, made when a title
// game goes final and freed two days after its kickoff.
#include "gameday.h"

#include "in_place.h"
#include "team_rgb.h"

#include <esp_heap_caps.h>

namespace esphome::gameday {

static const char *const TAG = "gameday.champ";

// A final on the board: the CFP title game's or the Super Bowl's winner is
// kept, whoever the panel follows (champ_wanted_ says if they see it).
void GamedayComponent::champ_note_(const GameSnapshot &g) {
  if (g.state != GameState::POST || this->demo_playing_() || !this->clock_set_())
    return;
  const ::espn::Champ c = ::espn::champ_from_final(g);
  if (!::espn::champ_on(c, (int64_t) this->time_->now().timestamp))
    return;
  if (this->champ_ != nullptr && ::espn::champ_same(this->champ_->c, c)) {
    ::espn::champ_rescore(this->champ_->c, c);
    return;
  }
  this->champ_free_();
  this->champ_ = new (::espn::psram_alloc(sizeof(ChampCard))) ChampCard();
  ChampCard &card = *this->champ_;
  card.c = c;
  card.found_ms = ::espn::ms_stamp(millis());
  const League league = ::espn::champ_league(c.tourney);
  ::espn::champ_copy(card.logo[0], sizeof(card.logo[0]), ::espn::team_logo_url(league, c.id, c.abbr).c_str());
  this->logos_.prefetch(card.logo[0]);
  ESP_LOGI(TAG, "Champions: %s, %d-%d over %s", c.abbr, c.title().us, c.title().them, c.title().opp);
}

// The champion's own fans, and a panel playing the tournament's row, unless
// it follows the team that lost (champ_for). A team kept for a remote button only is no
// favorite, but while its button holds the panel (fav_off_).
bool GamedayComponent::champ_wanted_() const {
  if (this->celebrations() == ::espn::CelebLevel::OFF)
    return false;
  const ::espn::Champ &c = this->champ_->c;
  const uint8_t league = (uint8_t) ::espn::champ_league(c.tourney);
  const int held = this->held_fav_();
  // sport_list_ is 0 while a mode or a button has the row waiting
  const bool row = this->sport_list_() != 0 && this->prefs_tourney_.tourney == c.tourney;
  // A playlist leaves favorites out only while it plays: not in another mode,
  // on a button or in the tournament's row
  const bool all = row || held >= 0 || this->prefs2_.mode != (uint8_t) Mode::FAVORITES;
  ::espn::ChampFan fans[FAV_MAX];
  size_t n = 0;
  for (uint8_t i = 0; i < FAV_MAX; i++)
    if (this->fav_league_(i) == league && this->fav_id_(i) != 0 && (!this->fav_solo_(i) || held == (int) i))
      fans[n++] = {this->fav_id_(i), all || this->fav_in_list_(i)};
  return ::espn::champ_for(c, fans, n, row);
}

void GamedayComponent::champ_tick_() {
  if (this->champ_ == nullptr)
    return;
  const uint32_t now = millis();
  ChampCard &card = *this->champ_;
  if (card.shown && now - card.frame_ms >= ::espn::kChampFrameMs)
    this->champ_frame_();
  if (now - card.tick_ms < 250)
    return;
  card.tick_ms = now;
  if (!this->clock_set_())
    return;
  if (!::espn::champ_on(card.c, (int64_t) this->time_->now().timestamp)) {
    ESP_LOGI(TAG, "Champions: %s's two days are over", card.c.abbr);
    this->champ_free_();
    return;
  }
  const bool wanted = this->champ_wanted_();
  // The road there, read once
  if (wanted && !card.c.road && !card.read_due && !(this->busy_ && this->job_.need_champ) &&
      (card.fail_ms == 0 || now - card.fail_ms >= ::espn::kChampRetryMs))
    card.read_due = true;
  // Between games only, and not over another card
  const bool between = wanted && this->card_between_(now) && !this->msg_shown_ && !this->news_shown_ &&
                       !this->pic_shown_ && !this->season_shown_ && !this->top25_shown_ && !this->golf_shown_();
  if (card.shown) {
    if (!between || now - card.turn_ms >= card.up_ms)
      this->champ_hide_();
    return;
  }
  if (!between)
    return;
  // The first turn comes as soon as the road is read, or without it when
  // ESPN is slow with it
  if (card.since_ms == 0 ? !card.c.road && now - card.found_ms < ::espn::kChampRoadWaitMs
                         : now - card.since_ms < ::espn::kChampEveryMs)
    return;
  card.shown = true;
  card.turn_ms = now;
  card.up_ms = ::espn::champ_up_ms(card.c, card_w() >= ::espn::kChampWide);
  ESP_LOGI(TAG, "Champions: a turn, %s, %u game(s), %u s", card.c.abbr, (unsigned) card.c.n,
           (unsigned) (card.up_ms / 1000));
  this->fire_action_("champ");  // gameday-common.yaml, which calls champ_card_up
}

void GamedayComponent::champ_hide_() {
  if (this->champ_ == nullptr || !this->champ_->shown)
    return;
  this->champ_->shown = false;
  this->champ_->since_ms = ::espn::ms_stamp(millis());
  if (this->champ_->canvas != nullptr)
    lv_obj_set_hidden(this->champ_->canvas, true);
}

void GamedayComponent::champ_free_() {
  if (this->champ_ == nullptr)
    return;
  // The canvas first: nothing may point at its buffer once it is freed
  if (this->champ_->canvas != nullptr)
    lv_obj_delete(this->champ_->canvas);
  heap_caps_free(this->champ_->px);
  this->champ_->~ChampCard();
  ::espn::psram_free(this->champ_);
  this->champ_ = nullptr;
}

void GamedayComponent::champ_card_up(lv_obj_t *card_box) {
  if (this->champ_ == nullptr || !this->champ_->shown || card_box == nullptr)
    return;
  ChampCard &card = *this->champ_;
  if (card.canvas == nullptr) {
    // Two rows of two modules: the whole screen. Any other shape: the card's
    // own place on it.
    const int32_t w = card_w();
    const bool tall = w >= 128 && lv_display_get_vertical_resolution(lv_display_get_default()) >= 128;
    const int32_t h = tall ? 128 : kCardH;
    card.px = (uint16_t *) heap_caps_calloc((size_t) w * h, sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    if (card.px == nullptr) {
      ESP_LOGW(TAG, "Champions: no room for the picture");
      this->champ_hide_();
      return;
    }
    card.w = (int16_t) w;
    card.h = (int16_t) h;
    card.canvas = lv_canvas_create(lv_obj_get_parent(card_box));
    lv_canvas_set_buffer(card.canvas, card.px, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(card.canvas, tall ? 0 : lv_obj_get_style_x(card_box, LV_PART_MAIN),
                   tall ? 0 : lv_obj_get_style_y(card_box, LV_PART_MAIN));
  }
  this->champ_frame_();
  lv_obj_move_foreground(card.canvas);
  lv_obj_set_hidden(card.canvas, false);
}

void GamedayComponent::champ_frame_() {
  ChampCard &card = *this->champ_;
  card.frame_ms = millis();
  if (card.canvas == nullptr)
    return;
  ::espn::GamesCanvas cv;
  cv.px = card.px;
  cv.w = cv.stride = card.w;
  cv.h = card.h;
  // Read before the draw returns, so the cache may drop a logo after it.
  // Only the 128x128 picture has the opponents'.
  ::espn::SpotPic pics[1 + ::espn::kChampGames];
  const int n = card.h >= 128 && card.c.road ? 1 + card.c.n : 1;
  for (int i = 0; i < n; i++) {
    const image::Image *im = this->logos_.get(card.logo[i]);
    if (im != nullptr)
      pics[i] = ::espn::SpotPic{im->get_data_start(), im->get_width(), im->get_height()};
  }
  ::espn::champ_draw(cv, card.c, card.frame_ms - card.turn_ms, pics,
                     this->celebrations() == ::espn::CelebLevel::FULL);
  const ::espn::FrameBand band = ::espn::frame_rows_changed(card.rows, cv.px, cv.stride, cv.w, cv.h);
  if (band.any()) {
    lv_area_t a;
    lv_obj_get_coords(card.canvas, &a);
    a.y2 = a.y1 + band.y1;
    a.y1 += band.y0;
    lv_obj_invalidate_area(card.canvas, &a);
  }
}

void GamedayComponent::start_champ_job_() {
  this->champ_->read_due = false;
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_champ = true;
  this->job_.champ = this->champ_->c;
  this->start_worker_();
  if (!this->busy_)  // no task could start: the same wait as after a failed read
    this->champ_->fail_ms = ::espn::ms_stamp(millis());
}

void GamedayComponent::apply_champ_job_() {
  Job &j = this->job_;
  if (this->champ_ == nullptr || !::espn::champ_same(this->champ_->c, j.champ))
    return;  // its two days ran out, or another title came in, while it was read
  ChampCard &card = *this->champ_;
  if (!j.champ_ok || !j.champ.road) {
    // A schedule without the games before the title isn't the whole one yet
    card.fail_ms = ::espn::ms_stamp(millis());
    ESP_LOGW(TAG, "Champions: %s's playoff games %s, again in %u min", card.c.abbr,
             j.champ_ok ? "aren't listed yet" : "didn't come", (unsigned) (::espn::kChampRetryMs / 60000));
    return;
  }
  const League league = ::espn::champ_league(j.champ.tourney);
  for (uint8_t i = 0; i < j.champ.n; i++) {
    ::espn::ChampGame &g = j.champ.game[i];
    if (g.rgb == 0)
      g.rgb = ::espn::team_rgb(league, g.opp_id);
    ::espn::champ_copy(card.logo[1 + i], sizeof(card.logo[0]),
                       ::espn::team_logo_url(league, g.opp_id, g.opp).c_str());
    if (card_w() >= ::espn::kChampWide)
      this->logos_.prefetch(card.logo[1 + i]);
  }
  ::espn::champ_rescore(j.champ, card.c);  // the title's score may have changed during the read
  card.c = j.champ;
  if (card.shown) {
    // In time for a turn already up: its games start from the first one, and
    // the turn is long enough for them
    const uint32_t now = millis();
    const uint32_t open = this->celebrations() == ::espn::CelebLevel::FULL ? ::espn::kChampOpenMs : 0;
    if (now - card.turn_ms > open)
      card.turn_ms = now - open;
    card.up_ms = ::espn::champ_up_ms(card.c, card_w() >= ::espn::kChampWide);
  }
  char line[::espn::kChampLine];
  ::espn::champ_road_line(card.c, line);
  ESP_LOGI(TAG, "Champions: %s's road: %s", card.c.abbr, line);
}

}  // namespace esphome::gameday
