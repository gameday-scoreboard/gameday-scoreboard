// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
//
// The 3D stadium flyover on the panel: reads the file of the stadium the
// board's game is played in, on the fetch task like every other read, and
// puts the flyover over the board for the last minutes before kickoff
// (stadium_keep.h says when, stadium_fly.h draws it). With no file, no
// internet or a screen the files don't fit, the board stays as it is.
#include "gameday.h"

namespace esphome::gameday {

static const char *const TAG = "gameday.stadium";

#ifdef ESPHOME_PROJECT_VERSION
static const char *const USER_AGENT = "GameDayScoreboard/" ESPHOME_PROJECT_VERSION;
#else
static const char *const USER_AGENT = "GameDayScoreboard";
#endif

// How often the game on the board is looked at, the pages are asked whether
// something else has the screen, and a parked camera's picture is drawn again
// (the cars move). The fly-in's pictures come every kFlyFrameMs.
static constexpr uint32_t kLookMs = 250;
static constexpr uint32_t kAskMs = 500;
static constexpr uint32_t kParkedMs = 120;

// Main loop, every pass.
void GamedayComponent::fly_tick_() {
  FlyScreen &s = this->fly_;
  const uint32_t now = millis();
  const GameSnapshot &g = this->game_;
  // A look at once when the board turns to another game while the stadium is
  // up, so no picture is drawn with one game's stadium and the other's words.
  const bool turned = s.up && (!g.valid || g.venue_id != s.game.venue || g.kickoff_epoch != s.game.kickoff);
  if (turned || now - s.look_ms >= kLookMs) {
    s.look_ms = now;
    s.game.venue = g.valid ? g.venue_id : 0;
    s.game.kickoff = g.valid && !g.time_tbd ? g.kickoff_epoch : 0;
    s.game.nfl = g.valid && this->board_league_() == League::NFL;
    s.game.pre = g.valid && g.state == GameState::PRE;
    s.epoch = this->clock_set_() ? (int64_t) this->time_->timestamp_now() : 0;
    const bool on = this->fly_on() && this->fly_kickoff();
#ifdef USE_LVGL
    lv_display_t *disp = lv_display_get_default();
    const bool fits = ::espn::fly_fits(lv_display_get_horizontal_resolution(disp),
                                       lv_display_get_vertical_resolution(disp));
#else
    const bool fits = false;
#endif
    const uint32_t held = s.keep.held();
    s.keep.age(now);
    s.keep.tick(on, s.epoch, s.game.nfl && !s.game.pre ? s.game.venue : 0);
    if (held != 0 && s.keep.held() == 0)
      ESP_LOGI(TAG, "Stadium %u: its file is let go", (unsigned) held);
    s.want = ::espn::fly_wanted(on, fits, s.game, s.epoch);
    // Over the board's own page only, and not over a game of two or four,
    // Keep score, a picture somebody asked for, the demo, the setup
    // walkthrough or a preview. Not while reads fail either: the game would
    // stay "before kickoff" under the picture, and the board's line says why.
    const bool trouble = ::espn::msg_trouble(this->misses_, this->captive_,
                                             ::espn::clock_late(this->clock_set_(), this->since_join_ms_()));
    s.up = !trouble && on && s.keep.file(s.game.venue) != nullptr && ::espn::fly_time(s.game, s.epoch) &&
           this->board_page_up_() && !this->fx_has_screen_() && !this->keep_up() && !this->show_now_up() &&
           !this->standby_ && !this->demo_playing_() && !this->walk_open() && !this->preview_on();
    if (!s.up && s.box != nullptr) {
      ESP_LOGI(TAG, "Stadium flyover: down, the board is back");
      this->fly_down_();
    }
  }
  if (s.up)
    this->fly_draw_(now);
  // /gameday/state says which stadium is held and whether its picture is on
  // the screen: not while something else has it, or the screen is dark.
  s.shown = s.up && s.box != nullptr && !s.busy && !this->screen_dark();
  const uint32_t stated = s.keep.held() * 2 + (s.shown ? 1 : 0);
  if (stated != s.stated) {
    s.stated = stated;
    this->rebuild_state_(&this->last_fields_);
  }
}

void GamedayComponent::start_fly_job_() {
  FlyScreen &s = this->fly_;
  ::espn::reset_in_place(this->job_);
  this->job_.generation = this->generation_;
  this->job_.need_fly = true;
  s.read.bytes.reset();
  s.read.file = ::espn::FlyFile{};
  s.read.ok = false;
  s.read.bad = false;
  s.read.status = 0;
  s.read.wait_ms = 0;
  s.read.venue = s.want;
  s.read.until = s.game.kickoff + ::espn::kFlyLateS;
  this->start_worker_();
  if (!this->busy_)  // no task could start: wait as after a failed read
    this->fly_failed_();
}

// Worker task.
void GamedayComponent::run_fly_job_() {
  FlyScreen::Read &r = this->fly_.read;
  char name[::espn::kFlyNameMax];
  ::espn::fly_name(r.venue, name, sizeof(name));
  const std::vector<http_request::Header> headers{{"User-Agent", USER_AGENT}};
  auto container = this->http_->get(std::string(::espn::fly_root()) + name, headers, {"retry-after"});
  if (container == nullptr) {
    ESP_LOGW(TAG, "No answer for stadium %u's file", (unsigned) r.venue);
    return;
  }
  // The loop gave up on this task while it waited for the server, and may
  // have started another read into fly_.read since: nothing is written there.
  const FetchSlot *slot = this->my_slot_();
  if (slot != nullptr && slot->abort.load()) {
    container->end();
    return;
  }
  r.status = container->status_code;
  const size_t size = container->content_length;
  if (container->status_code != 200) {
    if (::espn::is_throttle_status(container->status_code))
      r.wait_ms = ::espn::parse_retry_after_ms(container->get_response_header("retry-after"));
  } else if (size < (size_t) ::espn::kFlyHead + 4 || size > ::espn::kFlyMaxBytes) {
    ESP_LOGW(TAG, "Not a stadium file: %u bytes", (unsigned) size);
    r.bad = size != 0;  // no length given is the server's answer this time, not the file
  } else if (!r.bytes.alloc(size)) {
    ESP_LOGW(TAG, "No memory for a stadium file of %u bytes", (unsigned) size);
  } else {
    ::espn::ReadPace pace(millis());
    this->bound_read_(pace);
    pace.tighten_limit(millis(), ::espn::kFlyReadLimitMs);
    size_t got = 0;
    while (got < size) {
      const size_t ask = pace.ask(millis(), std::min<size_t>(size - got, 4096));
      const int n = ask == 0 ? 0 : container->read(r.bytes.data() + got, ask);
      if (n <= 0)
        break;
      pace.got(n, millis());
      got += (size_t) n;
    }
    if (pace.aborted())
      r.bytes.reset();
    else if (got != size)
      ESP_LOGW(TAG, "The stadium file stopped at %u of %u bytes", (unsigned) got, (unsigned) size);
    else if (!::espn::fly_open(r.file, r.bytes.data(), (uint32_t) size)) {  // the checksum: here, not on the main loop
      ESP_LOGW(TAG, "The stadium file of %u bytes is damaged, or not for this screen", (unsigned) size);
      r.bad = true;
    } else
      r.ok = true;
  }
  container->end();
}

void GamedayComponent::apply_fly_job_() {
  FlyScreen &s = this->fly_;
  FlyScreen::Read &r = s.read;
  if (!r.ok) {
    r.bytes.reset();
    if (r.bad) {
      // The server's file itself is wrong, and another read wouldn't mend it
      ESP_LOGW(TAG, "Stadium %u: its file can't be used, the board as always", (unsigned) r.venue);
      s.keep.none(r.venue, millis());
    } else {
      this->fly_failed_();
    }
    return;
  }
  // The game moved on, or the flyover was switched off, while it was read
  if (s.want != r.venue) {
    r.file = ::espn::FlyFile{};
    r.bytes.reset();
    return;
  }
  ESP_LOGI(TAG, "Stadium %u: %u bytes, %d pictures, %d roads", (unsigned) r.venue, (unsigned) r.bytes.size(),
           r.file.frames, r.file.roads);
  s.keep.take(r.venue, r.until, r.bytes, r.file);
  r.file = ::espn::FlyFile{};
}

void GamedayComponent::fly_failed_() {
  const FlyScreen::Read &r = this->fly_.read;
  const uint32_t wait = this->fly_.keep.failed(r.venue, r.status, ::espn::is_throttle_status(r.status), r.wait_ms,
                                               millis(), random_uint32());
  if (r.status == 404)
    ESP_LOGI(TAG, "No flyover made for stadium %u: the board as always", (unsigned) r.venue);
  else
    ESP_LOGW(TAG, "No stadium file yet (HTTP %d), next try in %us", r.status, (unsigned) (wait / 1000));
}

#ifdef USE_LVGL
void GamedayComponent::fly_down_() {
  FlyScreen &s = this->fly_;
  if (s.box != nullptr)
    lv_obj_delete(s.box);  // and its canvas
  s.box = s.canvas = nullptr;
  heap_caps_free(s.px);
  s.px = nullptr;
  heap_caps_free(s.work);
  s.work = nullptr;
}

void GamedayComponent::fly_draw_(uint32_t now) {
  FlyScreen &s = this->fly_;
  const ::espn::FlyFile *file = s.keep.file(s.game.venue);
  if (file == nullptr)
    return;
  lv_display_t *disp = lv_display_get_default();
  const int w = lv_display_get_horizontal_resolution(disp), h = lv_display_get_vertical_resolution(disp);
  if (s.box == nullptr) {
    // Tried again each second while PSRAM has no room; the board stays up.
    if (s.px_tried_ms != 0 && now - s.px_tried_ms < 1000)
      return;
    s.px_tried_ms = now == 0 ? 1 : now;
    s.px = (uint16_t *) heap_caps_calloc((size_t) w * h, sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    s.work = (::espn::FlyWork *) heap_caps_malloc(sizeof(::espn::FlyWork), MALLOC_CAP_SPIRAM);
    if (s.px == nullptr || s.work == nullptr) {
      ESP_LOGW(TAG, "Stadium flyover: no room for a %dx%d picture", w, h);
      this->fly_down_();
      return;
    }
    s.px_tried_ms = 0;
    s.work->frame = -1;
    s.box = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s.box);
    lv_obj_set_size(s.box, w, h);
    lv_obj_set_scrollable(s.box, false);
    // Under the rest of the top layer, so a banner sent to the panel and the
    // heat and power marks show over the stadium as they do over the board.
    lv_obj_move_background(s.box);
    s.canvas = lv_canvas_create(s.box);
    lv_canvas_set_buffer(s.canvas, s.px, w, h, LV_COLOR_FORMAT_RGB565);
    if (s.flown_venue != s.game.venue || s.flown_kick != s.game.kickoff) {
      s.flown_venue = s.game.venue;
      s.flown_kick = s.game.kickoff;
      s.start_ms = now;
      ESP_LOGI(TAG, "Stadium flyover: flying in to stadium %u", (unsigned) s.game.venue);
    } else {
      s.start_ms = now - ::espn::fly_ms(*file) - ::espn::kFlyFrameMs;  // the camera is there already
      ESP_LOGI(TAG, "Stadium flyover: back at stadium %u", (unsigned) s.game.venue);
    }
    s.frame_ms = now - 1000;
    s.asked_ms = now - kAskMs;
  }
  // What the pages put up because somebody asked (gameday-common.yaml).
  if (s.ask || now - s.asked_ms >= kAskMs) {
    s.ask = false;
    s.asked_ms = now;
    this->fire_action_("fly");
    if (s.busy != lv_obj_is_hidden(s.box))
      lv_obj_set_hidden(s.box, s.busy);
  }
  if (s.busy || this->screen_dark())
    return;
  const uint32_t ms = now - s.start_ms;
  const bool flying = ms <= ::espn::fly_ms(*file);
  if (now - s.frame_ms < (flying ? ::espn::kFlyFrameMs : kParkedMs))
    return;
  s.frame_ms = now;

  const GameSnapshot &g = this->game_;
  ::espn::F1Frame &f = s.frame;
  f.px = s.px;
  f.w = w;
  f.h = h;
  f.stride = (int) (lv_canvas_get_draw_buf(s.canvas)->header.stride / 2);
  char left[16], right[12];
  ::espn::fly_words(g.team_home ? g.opp_abbr.c_str() : g.team_abbr.c_str(),
                    g.team_home ? g.team_abbr.c_str() : g.opp_abbr.c_str(), g.neutral_site, s.game.kickoff - s.epoch,
                    left, sizeof(left), right, sizeof(right));
  ::espn::FlyShow show;
  show.ms = ms;
  show.now = now;
  const std::string &home = g.team_home ? g.team_color : g.opp_color;
  show.light = ::espn::fly_light(home.empty() ? 0 : ::espn::parse_color(home), g.team_home ? g.team_alt : g.opp_alt);
  show.left = left;
  show.right = right;
  show.left_rgb = 0xE1E1E1;
  show.right_rgb = 0xFFB000;
  if (!::espn::fly_draw(*s.work, *file, f, show)) {
    // A picture that doesn't unpack in a file whose checksum was right: the
    // file goes, and it isn't read again for hours, as a stadium with none.
    ESP_LOGW(TAG, "Stadium %u: a picture in its file doesn't unpack, the board is back", (unsigned) s.game.venue);
    s.keep.drop();
    s.keep.none(s.game.venue, now);
    s.up = false;
    this->fly_down_();
    return;
  }
  lv_obj_invalidate(s.canvas);
}
#else
void GamedayComponent::fly_down_() {}
void GamedayComponent::fly_draw_(uint32_t) {}
#endif

}  // namespace esphome::gameday
