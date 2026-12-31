// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// The UFC page's part of GamedayComponent, in its own file as the golf
// page's is (golf_page.cpp says why). The read itself, run_ufc_job_, is in
// gameday.cpp with the other reads, beside the fetch task's reader.
#include "gameday.h"
#include "in_place.h"
#include "ufc_splash.h"

#include <cstring>
#include <new>

#include "esp_heap_caps.h"

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

// Built for size, as ufc_page.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace esphome {
namespace gameday {

static const char *const TAG = "gameday.ufc";

void GamedayComponent::load_ufc_() {
  UfcData &d = this->ufc_;
  d.pref = global_preferences->make_preference<PrefsUfc>(fnv1_hash("gameday_ufc_v1"));
  if (!d.pref.load(&d.prefs))
    d.prefs = PrefsUfc{};
  d.prefs.pinned = d.prefs.pinned != 0 ? 1 : 0;
  d.follow_pref = global_preferences->make_preference<::espn::UfcFollow>(fnv1_hash("gameday_ufcfollow_v1"));
  if (!d.follow_pref.load(&d.follow))
    d.follow = ::espn::UfcFollow{};
  ::espn::ufc_follow_check(d.follow);
  ::espn::ufc_fighters_text(d.follow, d.fighters, sizeof(d.fighters));
}

// The board moves to the bout now followed at once, from the card in hand,
// and reads that bout's details if the page doesn't have them.
void GamedayComponent::set_ufc_follow_(const ::espn::UfcFollow &follow) {
  UfcData &d = this->ufc_;
  if (memcmp(&follow, &d.follow, sizeof(follow)) == 0)
    return;
  this->sport_unhold_();
  d.follow = follow;
  d.follow_pref.save(&d.follow);
  ::espn::ufc_fighters_text(d.follow, d.fighters, sizeof(d.fighters));
  ESP_LOGI(TAG, "UFC: fight cards %s, fighters %s", ::espn::ufc_cards_key(d.follow.cards),
           d.fighters[0] != '\0' ? d.fighters : "none");
  const int pick = d.card.valid ? this->ufc_pick_() : -1;
  d.shown = pick >= 0 ? d.card.bout[pick].id : 0;
  if (d.shown != 0 && d.shown != d.info.bout)
    d.read_ms = 0;
  this->sync_prefs_();
  this->rebuild_state_(&this->last_fields_);
}

void GamedayComponent::set_ufc_pinned(bool pinned) {
  if (pinned == this->ufc_pinned())
    return;
  this->ufc_.prefs.pinned = pinned ? 1 : 0;
  this->ufc_.pref.save(&this->ufc_.prefs);
  ESP_LOGI(TAG, pinned ? "UFC picked under Showing" : "UFC no longer picked under Showing");
  this->sync_soon();
}

uint32_t GamedayComponent::ufc_held_() const {
  const UfcData &d = this->ufc_;
  return ::espn::ufc_still_held(d.card, d.held, d.held_ms, d.splash, millis()) ? d.held : 0;
}

int GamedayComponent::ufc_pick_() const {
  return ::espn::ufc_pick(this->ufc_.card, this->ufc_held_(), this->ufc_.follow, this->ufc_chip_());
}

// The page is playing a bout's result or a knockdown, or is about to
bool GamedayComponent::ufc_busy_(uint32_t now) const {
  const UfcData &d = this->ufc_;
  const int pick = d.card.valid ? this->ufc_pick_() : -1;
  if (pick < 0)
    return false;
  const ::espn::UfcBout &b = d.card.bout[pick];
  return (this->ufc_held_() == b.id && ::espn::ufc_splash_on(d.splash, b.id, now)) ||
         ::espn::ufc_moment_on(d.moment, b, now);
}

// Whether the page is up on a lit screen (only then does it read), and its
// frames: four a second, enough for the round clock's seconds, and twenty a
// second while a knockdown shakes a 256x64 or 128x128 screen.
void GamedayComponent::ufc_tick_() {
  UfcData &d = this->ufc_;
  const uint32_t now = millis();
  bool big = false;
  if (d.on && d.moment.knockdown) {
    lv_display_t *disp = lv_display_get_default();
    ::espn::UfcCanvas screen;
    screen.w = (int) lv_display_get_horizontal_resolution(disp);
    screen.h = (int) lv_display_get_vertical_resolution(disp);
    big = ::espn::ufc_fills(screen);
  }
  if (d.on && now - d.frame_ms >= ::espn::ufc_frame_every(d.moment, big, now)) {
    d.frame_ms = now;
    this->ufc_frame_();
  }
  if (now - d.tick_ms < 250)
    return;
  d.tick_ms = now;
  // Up only when the Scoreboard puts it up (sport_up.cpp): Showing has no
  // page of its own for it.
  const bool on = this->sport_up_(::espn::SportUp::UFC) && this->power_on_ && this->display_on() && this->guard_brightness(255) != 0;
  if (on == d.on)
    return;
  d.on = on;
  if (!on)
    d.down_ms = now == 0 ? 1 : now;
  // Up again: read at once, and a card older than its next read isn't drawn
  // as current while that read runs (up again hours later): the page and
  // /gameday/state say it is loading, and no bout that ended meanwhile is
  // held as if it just had. The last failure's wait is let go only when the
  // page was down longer than it, so a turn against a live game doesn't
  // retry a failing read every turn (ufc_up_clears_fail).
  if (on) {
    d.read_ms = 0;
    if (::espn::ufc_up_clears_fail(d.fail.b.throttled, d.down_ms, now, d.fail.backoff_ms)) {
      d.fail.ms = 0;
      d.fail.b.streak = 0;
    }
    const int64_t tnow = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
    if (d.card.valid && ::espn::ufc_stale(true, d.ok_ms, now, ::espn::ufc_every(d.card, tnow))) {
      d.card.valid = false;
      d.ok_ms = 0;
      d.held = 0;
      d.shown = 0;
    }
  }
  ESP_LOGI(TAG, on ? "UFC page: up" : "UFC page: down");
  this->rebuild_state_(&this->last_fields_);
}

// Main loop: a scoreboard read is due, as often as the card needs
// (ufc_read_every), and not while a failure's wait runs.
bool GamedayComponent::ufc_due_() {
  if (this->busy_ || this->demo_playing_())
    return false;
  const UfcData &d = this->ufc_;
  const uint32_t now = millis();
  if (d.fail.waiting(now))
    return false;
  const int64_t tnow = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
  uint32_t every =
      ::espn::ufc_read_every(d.card, tnow, this->ufc_held_() != 0, d.info_missed, d.info_wait.waiting(now));
  // Dark, only a walkout or the bout before it ending matters: once a minute,
  // as a dark panel reads a team's game near its start (standby_every_ms)
  if (this->standby_)
    every = std::max(every, ::espn::kUfcNearMs);
  return d.read_ms == 0 || now - d.read_ms >= every || ::espn::ufc_clock_came(d.no_clock, tnow);
}

void GamedayComponent::start_ufc_job_() {
  ::espn::reset_in_place(this->job_);
  Job &j = this->job_;
  j.generation = this->generation_;
  j.need_ufc = true;
  j.ufc_held = ::espn::ufc_read_held(this->ufc_.card, this->ufc_.shown, this->ufc_held_());
  j.ufc_have = this->ufc_.info.bout;
  j.ufc_follow = this->ufc_.follow;
  j.ufc_any = this->ufc_chip_();
  j.ufc_now = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
  this->ufc_.no_clock = j.ufc_now == 0;
  j.ufc_tape[0] = this->ufc_.tape[0];
  j.ufc_tape[1] = this->ufc_.tape[1];
  this->ufc_.read_ms = millis() == 0 ? 1 : millis();
  j.ufc_info_hold = this->ufc_.info_wait.waiting(this->ufc_.read_ms);
  this->start_worker_();
}

// A read failed or was given up on: the backoff's wait, then a read at once.
// While a bout is on, the first few waits stay short: a round moves on.
void GamedayComponent::ufc_fail_(uint32_t now, bool refused, uint32_t retry_after_ms) {
  UfcData &d = this->ufc_;
  d.fail.ms = now == 0 ? 1 : now;
  d.fail.backoff_ms = d.fail.b.fail(refused, retry_after_ms, random_uint32());
  if (d.fail.b.streak <= 3 && !d.fail.b.throttled && ::espn::ufc_every(d.card, 0) == ::espn::kUfcLiveMs)
    d.fail.backoff_ms = std::min<uint32_t>(d.fail.backoff_ms, ::espn::kUfcLiveMs * 2);
  d.read_ms = 0;
}

void GamedayComponent::apply_ufc_job_() {
  Job &j = this->job_;
  UfcData &d = this->ufc_;
  const uint32_t now = millis() == 0 ? 1 : millis();
  if (!j.ufc_ok) {
    this->ufc_fail_(now, ::espn::is_throttle_status(j.ufc_http), j.retry_after_ms);
    ESP_LOGW(TAG, "UFC: read failed, %u in a row (HTTP %d), next in %us", (unsigned) d.fail.b.streak, j.ufc_http,
             (unsigned) (d.fail.backoff_ms / 1000));
    this->rebuild_state_(&this->last_fields_);
    return;
  }
  d.fail.ms = 0;
  d.fail.b.clear();
  // The details, the result and the fighters keep their own wait: a refusal
  // holds off only those
  if (j.ufc_info_tried) {
    const bool waited = d.info_wait.ms != 0;
    if (d.info_wait.result(now, j.ufc_info_read, j.ufc_info_http, j.retry_after_ms, random_uint32()))
      ESP_LOGW(TAG,
               "UFC: ESPN refused a bout's or fighter's details (HTTP %d), %u in a row; next try in %us, the card "
               "reads go on",
               j.ufc_info_http, (unsigned) d.info_wait.b.streak, (unsigned) (d.info_wait.backoff_ms / 1000));
    else if (waited && d.info_wait.ms == 0)
      ESP_LOGI(TAG, "UFC: ESPN sends the details again");
  }
  // One of them missed or waited: the next read comes in minutes
  // (ufc_read_every), not when the card next needs one. While a refusal's
  // wait runs, its own line above says when.
  if (j.ufc_info_missed && !d.info_missed && !d.info_wait.waiting(now))
    ESP_LOGI(TAG, "UFC: a bout's or fighter's details are missing, reading again in %us",
             (unsigned) (::espn::kUfcMissMs / 1000));
  d.info_missed = j.ufc_info_missed;
  // The bout on the board ended since the last read: it stays a while
  const int was = ::espn::ufc_find(d.card, d.shown);
  const ::espn::UfcState before = was >= 0 ? d.card.bout[was].state : ::espn::UfcState::FINAL;
  const bool new_card = j.ufc_card.event != d.card.event || !d.card.valid;
  if (was >= 0 && before != ::espn::UfcState::FINAL) {
    memcpy(d.splash.red_before, d.card.bout[was].red.record, sizeof(d.splash.red_before));
    memcpy(d.splash.blue_before, d.card.bout[was].blue.record, sizeof(d.splash.blue_before));
  }
  // A knockdown or a submission attempt in the bout on, against the card before
  const bool fresh = !new_card && d.ok_ms != 0 && now - d.ok_ms <= ::espn::kUfcPlayFreshMs;
  // A round ESPN calls over while its clock runs is shown as fought
  ::espn::ufc_fix_rounds(j.ufc_card, fresh ? &d.card : nullptr);
  ::espn::ufc_clock_from(j.ufc_card, d.card, now);
  const int on = ::espn::ufc_find(j.ufc_card, d.shown);
  if (on >= 0 && j.ufc_card.bout[on].fought && (was < 0 || !d.card.bout[was].fought))
    ESP_LOGI(TAG, "UFC: ESPN says round %u is over but its clock runs (%u:%02u), showing it live",
             (unsigned) j.ufc_card.bout[on].round, (unsigned) (j.ufc_card.bout[on].clock_s / 60),
             (unsigned) (j.ufc_card.bout[on].clock_s % 60));
  if (::espn::ufc_moment_read(d.moment, j.ufc_card, fresh ? &d.card : nullptr, now)) {
    const ::espn::UfcBout &b = j.ufc_card.bout[::espn::ufc_find(j.ufc_card, d.moment.bout)];
    ESP_LOGI(TAG, "UFC: %s, %s vs %s, R%u %u:%02u, play %u", d.moment.knockdown ? "knockdown" : "submission attempt",
             b.red.name, b.blue.name, (unsigned) b.round, (unsigned) (b.clock_s / 60), (unsigned) (b.clock_s % 60),
             (unsigned) d.moment.play);
  }
  d.card = j.ufc_card;
  d.ok_ms = now;
  const int at = ::espn::ufc_find(d.card, d.shown);
  if (at >= 0 && before != ::espn::UfcState::FINAL && d.card.bout[at].state == ::espn::UfcState::FINAL) {
    d.held = d.shown;
    d.held_ms = now;
    const ::espn::UfcBout &b = d.card.bout[at];
    ESP_LOGI(TAG, "UFC: %s vs %s is over, %s won", b.red.name, b.blue.name,
             b.red.winner ? b.red.name : b.blue.winner ? b.blue.name : "nobody");
  }
  // The read picked its bout before this one held a bout that just ended, so
  // its details can be the next bout's: they don't replace the held bout's.
  // Its result can be another bout's the same way, after a follow change.
  const int board = this->ufc_pick_();
  const uint32_t on_board = board >= 0 ? d.card.bout[board].id : 0;
  if (j.ufc_info_ok && ::espn::ufc_take_info(j.ufc_info.bout, d.info.bout, on_board))
    d.info = j.ufc_info;
  if (j.ufc_result_ok && ::espn::ufc_take_result(d.result, j.ufc_result, on_board))
    d.result = j.ufc_result;
  if (j.ufc_result_ok)
    d.methods.take(j.ufc_result);
  // A bout that ended on the board gets its splash once ESPN has the result,
  // and another if ESPN changes who won or how
  if (board >= 0 && on_board == this->ufc_held_() && ::espn::ufc_splash_due(d.splash, d.card.bout[board], d.result)) {
    const ::espn::UfcBout &b = d.card.bout[board];
    const ::espn::UfcFighter *w = ::espn::ufc_winner(b, d.result.method);
    d.splash.bout = b.id;
    d.splash.waiting = true;
    d.splash.cards_ms = 0;
    d.splash.method = d.result.method;
    d.splash.winner = w != nullptr ? w->id : 0;
    ESP_LOGI(TAG, "UFC: splash %s, %s, %s R%u %u:%02u", ::espn::ufc_method_word(d.result.method),
             w != nullptr ? w->name : "no winner", d.result.how, (unsigned) b.round, (unsigned) (b.clock_s / 60),
             (unsigned) (b.clock_s % 60));
  }
  if (board >= 0)
    ::espn::ufc_splash_cards(d.splash, d.card.bout[board], ::espn::ufc_splash_at(d.splash, now));
  for (int i = 0; i < 2; i++) {
    const ::espn::UfcTape &t = j.ufc_tape[i];
    if (t.id == d.tape[i].id && t.event == d.tape[i].event)
      continue;
    d.tape[i] = t;
    ESP_LOGI(TAG, "UFC: fighter %u's tape: %u in tall, reach %u.%u in, age %u", (unsigned) t.id, (unsigned) t.height,
             (unsigned) (t.reach / 10), (unsigned) (t.reach % 10), (unsigned) t.age);
  }
  if (new_card) {
    ESP_LOGI(TAG, "UFC: %s, %u bouts", d.card.name[0] != '\0' ? d.card.name : "no card listed", (unsigned) d.card.n);
    if (d.card.dropped != 0)
      ESP_LOGW(TAG, "UFC: the card has %u more bouts than the panel keeps; the first %u are left off",
               (unsigned) d.card.dropped, (unsigned) d.card.dropped);
  }
  const int pick = board;
  const uint32_t id = on_board;
  if (id != d.shown) {
    d.shown = id;
    if (pick >= 0)
      ESP_LOGI(TAG, "UFC: on the board, %s vs %s, %s", d.card.bout[pick].red.name, d.card.bout[pick].blue.name,
               ::espn::ufc_state_key(d.card.bout[pick].state));
  }
  // The followed fighters or the chip changed while this read ran, so it read
  // the tape and details for a bout that may not be the board's: read again now
  if (memcmp(&j.ufc_follow, &d.follow, sizeof(d.follow)) != 0 || j.ufc_any != this->ufc_chip_()) {
    d.read_ms = 0;
    ESP_LOGI(TAG, "UFC: the follow changed during the read, reading again");
  }
  this->rebuild_state_(&this->last_fields_);
}

// The canvas to draw into. A screen bigger than 128x64 gets a picture its
// own size in PSRAM the first time the page draws, made once and kept, as
// the Golf page's: the size is set at start-up.
lv_draw_buf_t *GamedayComponent::ufc_canvas_(bool fills) {
  lv_obj_t *cv = this->ufc_.canvas;
  lv_draw_buf_t *buf = cv == nullptr ? nullptr : lv_canvas_get_draw_buf(cv);
  if (buf == nullptr || buf->data == nullptr)
    return nullptr;
  lv_display_t *disp = lv_display_get_default();
  const int32_t dw = lv_display_get_horizontal_resolution(disp), dh = lv_display_get_vertical_resolution(disp);
  if (fills && (dw > (int32_t) buf->header.w || dh > (int32_t) buf->header.h) && !this->ufc_.big_tried) {
    this->ufc_.big_tried = true;
    const uint32_t size = LV_DRAW_BUF_SIZE(dw, dh, LV_COLOR_FORMAT_RGB565);
    void *data = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    void *head = heap_caps_malloc(sizeof(lv_draw_buf_t), MALLOC_CAP_SPIRAM);
    if (data == nullptr || head == nullptr) {
      // Without it the page keeps its 128 x 64 picture
      ESP_LOGW(TAG, "UFC page: no room for a %dx%d picture", (int) dw, (int) dh);
      heap_caps_free(data);
      heap_caps_free(head);
    } else {
      lv_draw_buf_t *big = new (head) lv_draw_buf_t();
      lv_draw_buf_init(big, dw, dh, LV_COLOR_FORMAT_RGB565, 0, data, size);
      lv_draw_buf_set_flag(big, LV_IMAGE_FLAGS_MODIFIABLE);
      lv_canvas_set_draw_buf(cv, big);
      lv_obj_set_size(cv, dw, dh);  // the page's canvas was sized 128 x 64
      buf = big;
      ::espn::frame_rows_reset(this->ufc_.rows);
    }
  }
  return buf;
}

// Only the rows that changed go to the panel: between a bout's clock ticks
// most of the board stands still, and a frame the same as the last sends
// nothing
void GamedayComponent::ufc_send_(const lv_draw_buf_t *buf, int w, int h) {
  const ::espn::FrameBand band =
      ::espn::frame_rows_changed(this->ufc_.rows, (const uint16_t *) buf->data, (int) (buf->header.stride / 2), w, h);
  if (!band.any())
    return;
  lv_obj_t *cv = this->ufc_.canvas;
  lv_area_t a;
  lv_obj_get_coords(cv, &a);
  a.y2 = a.y1 + band.y1;
  a.y1 += band.y0;
  lv_obj_invalidate_area(cv, &a);
}

// One frame at the card's width (card_size.h): a single panel draws the left
// half.
void GamedayComponent::ufc_frame_() {
  lv_display_t *disp = lv_display_get_default();
  const int32_t dw = lv_display_get_horizontal_resolution(disp), dh = lv_display_get_vertical_resolution(disp);
  ::espn::UfcCanvas screen;
  screen.w = (int) dw;
  screen.h = (int) dh;
  const bool fills = ::espn::ufc_fills(screen) || ::espn::ufc_side_column(screen);
  lv_draw_buf_t *buf = this->ufc_canvas_(fills);
  if (buf == nullptr)
    return;
  ::espn::UfcCanvas c;
  c.px = (uint16_t *) buf->data;
  c.stride = (int) (buf->header.stride / 2);
  const int32_t w = fills ? dw : card_w(), h = fills ? dh : kCardH;
  c.w = w < (int32_t) buf->header.w ? (int) w : (int) buf->header.w;
  c.h = h < (int32_t) buf->header.h ? (int) h : (int) buf->header.h;
  this->ufc_draw(c);
  this->ufc_send_(buf, c.w, c.h);
}

// The bout's pictures from the logo cache at the size the board draws them
// (`face` pixels a side, the flags `flag`), asked for the first time it is
// drawn. Faces unless ESPN has no picture of one of them, then both flags.
// The cache asks again for a failed one, so a face missed over a bad
// connection comes up later.
void GamedayComponent::ufc_pictures_(const ::espn::UfcBout &b, int face, int flag, ::espn::UfcPageIn &in) {
  const ::espn::UfcFighter *corner[2] = {&b.red, &b.blue};
  char url[2][128];
  int none = -1;  // a corner with no face
  for (int i = 0; i < 2; i++) {
    ::espn::ufc_face_url(url[i], sizeof(url[i]), corner[i]->id, face);
    this->ufc_picture_(url[i], in.pic[i]);
    if (url[i][0] == '\0' || this->logos_.missing(url[i]))
      none = i;
  }
  in.faces = none < 0;
  if (!in.faces)
    for (int i = 0; i < 2; i++) {
      ::espn::ufc_flag_url(url[i], sizeof(url[i]), corner[i]->country, flag);
      this->ufc_picture_(url[i], in.pic[i]);
    }
  UfcData &d = this->ufc_;
  const uint8_t look = !in.faces ? 2 : in.pic[0].px != nullptr && in.pic[1].px != nullptr ? 1 : 0;
  if (look == d.look && b.id == d.look_bout)
    return;
  d.look = look;
  d.look_bout = b.id;
  if (look == 1)
    ESP_LOGI(TAG, "UFC: faces for %s vs %s", b.red.name, b.blue.name);
  else if (look == 2)
    ESP_LOGI(TAG, "UFC: flags for %s vs %s, no picture of %s", b.red.name, b.blue.name,
             corner[none]->name[0] != '\0' ? corner[none]->name : "a fighter not named yet");
}

// One picture at the size ESPN sent it, left empty until it is decoded. The
// pixels are read before ufc_draw returns, so the cache may drop it after.
void GamedayComponent::ufc_picture_(const char *url, ::espn::UfcPic &out) {
  out = ::espn::UfcPic{};
  const image::Image *im = this->logos_.get(url, true);
  if (im != nullptr)
    out = ::espn::UfcPic{im->get_data_start(), im->get_width(), im->get_height()};
}

void GamedayComponent::ufc_draw(const ::espn::UfcCanvas &screen) {
  UfcData &d = this->ufc_;
  ::espn::UfcCanvas c = screen;
  ::espn::UfcPageIn in;
  char when[24] = "";
  in.msg_title = "UFC";
  const int64_t tnow = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
  const bool failing = d.fail.ms != 0;
  if (!d.card.valid || ::espn::ufc_stale(failing, d.ok_ms, millis(), ::espn::ufc_every(d.card, tnow))) {
    in.msg_sub = failing ? "No fight data right now, trying again" : "Loading the fight card";
    ::espn::ufc_draw(c, in);
    return;
  }
  const int pick = this->ufc_pick_();
  if (pick < 0) {
    // Each fits a 64x64 panel's three lines of 12
    if (d.card.event == 0)
      in.msg_sub = "No fight card listed right now";
    else if (::espn::ufc_main(d.card) < 0)
      in.msg_sub = "The bouts aren't listed yet";
    else if (d.fighters[0] != '\0')
      in.msg_sub = "No fighter you follow on this card";
    else
      in.msg_sub = "Fight cards is off in UFC settings";
    ::espn::ufc_draw(c, in);
    return;
  }
  // Three panels in a row: the scene in the left two, the card beside it. A
  // message, above, has the whole width.
  if (::espn::ufc_side_column(screen)) {
    ::espn::UfcCanvas side = ::espn::ufc_view(screen, 128, 0, screen.w - 128, screen.h);
    ::espn::ufc_column_draw(side, d.card, pick, d.methods);
    c = ::espn::ufc_view(screen, 0, 0, 128, screen.h);
  }
  const ::espn::UfcBout &b = d.card.bout[pick];
  const ::espn::UfcBoutInfo *info = d.info.bout == b.id ? &d.info : nullptr;
  if (::espn::ufc_before(d.card, pick, tnow)) {
    // Days or hours to go: the countdown, and the tape on fight day
    ::espn::UfcWeekIn wk;
    wk.card = &d.card;
    wk.bout = pick;
    wk.info = info;
    wk.now = tnow;
    if (::espn::ufc_tape_for(d.tape[0], b.red.id, d.card.event) &&
        ::espn::ufc_tape_for(d.tape[1], b.blue.id, d.card.event)) {
      wk.red = &d.tape[0];
      wk.blue = &d.tape[1];
    }
    if (::espn::ufc_fills(c)) {
      // The faces (or flags) at the bout board's size
      ::espn::UfcPageIn pics;
      this->ufc_pictures_(b, ::espn::ufc_face_side(c), 28, pics);
      wk.pic[0] = pics.pic[0], wk.pic[1] = pics.pic[1];
      wk.faces = pics.faces;
    }
    ::espn::ufc_week_draw(c, wk);
    return;
  }
  in.card = &d.card;
  in.bout = pick;
  in.info = info;
  in.result = d.result.bout == b.id ? &d.result : nullptr;
  in.last = &d.result;
  // On a bigger screen the splash shows the faces too, so they're asked for
  // before it there
  const bool fills = ::espn::ufc_fills(c);
  if (fills)
    this->ufc_pictures_(b, ::espn::ufc_face_side(c), 28, in);
  if (in.result != nullptr && d.splash.bout == b.id && this->ufc_held_() == b.id) {
    ::espn::ufc_splash_seen(d.splash, millis());
    if (::espn::ufc_splash_draw(c, b, d.result, d.splash, millis() - d.splash.start_ms, &in))
      return;
  }
  in.clock_s = ::espn::ufc_clock_left(b, d.ok_ms, millis());
  if (tnow != 0 && b.start > tnow) {
    // Before its part of the card, with the card under way: when that starts
    ::espn::ufc_when_text(when, sizeof(when), b.start, tnow);
    in.when = when;
  }
  if (!fills)
    this->ufc_pictures_(b, ::espn::ufc_face_side(c), 14, in);
  ::espn::ufc_moment_seen(d.moment, b, millis());
  if (::espn::ufc_moment_draw(c, b, d.moment, in.clock_s, millis()))
    return;
  in.cue = ::espn::ufc_moment_cue(b, d.moment, millis());
  ::espn::ufc_draw(c, in);
}

}  // namespace gameday
}  // namespace esphome

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
