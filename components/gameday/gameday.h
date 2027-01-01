// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <vector>

#include "esphome/components/http_request/http_request.h"
#include "esphome/components/light/light_state.h"
#include "esphome/components/number/number.h"
#include "esphome/components/panel_layout/panel_layout.h"
#include "esphome/components/select/select.h"
#include "esphome/components/time/real_time_clock.h"
#include "esphome/components/web_server_base/web_server_base.h"

#include "logo_cache.h"
#include "score_strip.h"
#include "picture_card.h"
#include "media_store.h"
#include "esphome/core/automation.h"
#include "esphome/core/helpers.h"
#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/preferences.h"
#include "esphome/core/static_task.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "area_map_keep.h"
#include "auto_update.h"
#include "badge.h"
#include "best_game.h"
#include "big_board.h"
#include "captive.h"
#include "cards.h"
#include "gameday_card.h"
#include "celeb_now.h"
#include "celebrate.h"
#include "celebrate_lvgl.h"
#include "champ_card.h"
#include "page_change.h"
#include "own_address.h"
#include "panels_near.h"
#include "screen_answer.h"
#include "screen_mirror.h"
#include "countdown.h"
#include "espn_parse.h"
#include "fav_names.h"
#include "favorites.h"
#include "flights.h"
#include "flights_empty.h"
#include "flights_looks.h"
#include "flights_page.h"
#include "frame_rows.h"
#include "racing_board.h"
#include "racing_page.h"
#include "golf_card_look.h"
#include "golf_page.h"
#include "games_feed.h"
#include "ufc_moment.h"
#include "ufc_column.h"
#include "ufc_page.h"
#include "ufc_week.h"
#include "fx_kept.h"
#include "fx_playlists.h"
#include "game_leaders.h"
#include "story_rows.h"
#include "board_turns.h"
#include "boot_button.h"
#include "guard.h"
#include "ha_events.h"
#include "read_pace.h"
#include "board_text.h"
#include "card_size.h"
#include "catchup_draw.h"
#include "screen_picture.h"
#include "other_scores.h"
#include "moved_settings.h"
#include "scroll_speed.h"
#include "health.h"
#include "hook.h"
#include "kept_rtc.h"
#include "last_live.h"
#include "leaderboards.h"
#include "keep_score.h"
#include "stadium_keep.h"
#include "league_prefs.h"
#include "line_score.h"
#include "live_scan.h"
#include "message.h"
#include "news.h"
#include "season.h"
#include "night.h"
#include "playlists.h"
#include "tourney.h"
#include "walk.h"
#include "win_chart.h"
#include "clock_looks.h"
#include "offseason.h"
#include "recap.h"
#include "records.h"
#include "regulatory.h"
#include "remote_mac.h"
#include "score_log.h"
#include "game_viz.h"
#include "poll_timing.h"
#include "prefs_sync.h"
#include "preview.h"
#include "set_request.h"
#include "settings_doc.h"
#include "settings_change.h"
#include "offline_restart.h"
#include "startup.h"
#include "rotation.h"
#include "typed_join.h"
#include "wake.h"
#include "fx_theme.h"
#include "smart_board.h"
#include "showing.h"
#include "update_nudge.h"
#include "nws.h"
#include "pirate.h"
#include "tomorrow_io.h"
#include "weather.h"
#include "sport_turn.h"
#include "win_turn.h"
#include "team_up.h"
#include "tv_delay.h"
#include "weather_page.h"
#include "weather_station.h"
#include "wifi_history.h"
#ifdef GAMEDAY_DEMO
#include "demo.h"
#endif
#ifdef GAMEDAY_BETA_CHANNEL
#include "esphome/components/http_request/update/http_request_update.h"
#endif

namespace espn {
class Celebration;  // celebrate_fx.h, which only a build with LVGL has here
}

namespace esphome {
namespace gameday {

using ::espn::GameSnapshot;
using ::espn::GameState;
using ::espn::League;
using ::espn::Mode;
using ::espn::Schedule;
using ::espn::Splash;
using ::espn::TickerOptions;

// Exactly the fields the Home Assistant blueprint used to push to the page.
struct UpdateFields {
  std::string game_state;
  std::string team_abbr;
  int team_score{0};
  std::string opponent_abbr;
  int opponent_score{0};
  std::string status_text;
  std::string team_logo;
  std::string opponent_logo;
  int possession{0};
  int team_timeouts{0};
  int opponent_timeouts{0};
  std::string team_record;
  std::string opponent_record;
  // The records show under the logos on a wide board (records.h
  // records_on_board, the owner's Team records during games applied).
  bool records{true};
  std::string splash_text;
  uint32_t splash_color{0};
  // The celebration for this splash (celebrate.h decide_celebration): the
  // kind, its second color, the win's second line and how long it holds.
  uint8_t celeb_kind{0};
  int8_t celeb_sweep{0};  // CelebPlan::sweep
  uint32_t celeb_alt{0xFFFFFF};
  std::string celeb_line2;
  uint32_t celeb_ms{0};
  std::string last_play;
  std::string clock_text;  // "5:36 - 3rd" while the game is live, else empty
  std::string down_distance;  // "3rd & 10" while live, else empty
  bool is_red_zone{false};
  // The picture on a wide board's situation row (game_viz.h): which the
  // page draws now (VIZ_* bits, the owner's switch already applied).
  uint8_t viz{0};
  // The text lines the situation row takes turns showing (row_text.h).
  ::espn::RowLines row;
  uint32_t team_color{0xFFFFFF};
  uint32_t opponent_color{0xFFFFFF};
  // A side with no logo shows its abbreviation in the logo slot, in this
  // color on black (badge.h, badge_text): a team ESPN has no logo for (small
  // schools), or the demo build's made-up teams.
  bool team_badge{false};
  bool opponent_badge{false};
  uint32_t team_badge_rgb{0xFFFFFF};
  uint32_t opponent_badge_rgb{0xFFFFFF};
  std::string kickoff;  // "Sun 3:25 PM" style label while PRE, else empty
  // One big game's clock row before the start ("Sat 7:20P") and after the
  // end ("Final"), empty otherwise (big_board.h).
  char board_word[11]{};
  // Other sports (football leaves these at their defaults).
  uint8_t sport{0};        // ::espn::Sport
  std::string situation;   // baseball: the count "2-1" while a half inning is on
  int outs{-1};            // baseball: outs in the half inning, -1 when none
  uint8_t bases{0};        // baseball: 1 first, 2 second, 4 third
  bool highlight{false};   // the situation row stands out (bases loaded)
  int team_marks{0};       // soccer: red cards, drawn under each side's logo
  int opp_marks{0};
  std::string message;  // the no-game screen's text; empty leaves the page's default
  // For Home Assistant's Game Status and Last Play. They follow one game and
  // leave out the ticker's per-play parts (espn::ha_status_text), so the
  // recorder isn't writing a row every poll or every playlist card.
  std::string ha_status_text;
  std::string ha_last_play;
  // Home Assistant's Game Live and the two score sensors, for the same game.
  // The scores are -1 with no game or before kickoff.
  bool ha_live{false};
  int ha_team_score{-1};
  int ha_opp_score{-1};
  // The same game's sides, colors ("0,42,92", for a light's rgb_color), the
  // period in words ("3rd quarter", "Halftime") and the clock ("4:32").
  // Empty with no game; the period and clock also before the start.
  std::string ha_team, ha_opponent;
  std::string ha_team_rgb, ha_opp_rgb;
  std::string ha_period, ha_clock;
  // Showing isn't on the Scoreboard (showing.h): none of the above goes to
  // Home Assistant, which keeps what it had.
  bool ha_quiet{false};
  // The off-season clock (offseason.h) on the no-game screen, in team_color.
  // next_line is the next game for a wide board, its kickoff on a second
  // line; empty when none is known, and the page shows the date instead.
  bool clock{false};
  std::string next_line;
  // The countdown card (countdown.h) on the same screen: big digits to
  // countdown_at, which the page counts down itself, and next_line under
  // them. countdown_end is when it stops: the kickoff, or the end of a
  // custom countdown's day. 0 when the board shows something else.
  int64_t countdown_at{0};
  int64_t countdown_end{0};
  // The weather card (weather.h) on the same screen: wx_card while it has
  // the board. wx_text is what it says when it has no forecast to draw ("Set
  // a town on the device page"); otherwise the temperature now, today's high
  // and low, the words and icon for the sky, and the next two days.
  bool wx_card{false};
  std::string wx_text;
  int wx_temp{0}, wx_hi{0}, wx_lo{0};
  uint8_t wx_icon{0};  // ::espn::WxIcon
  std::string wx_words;
  std::string wx_d1, wx_d2;            // "Thu"
  std::string wx_d1_hilo, wx_d2_hilo;  // "80/66"
  uint8_t wx_d1_icon{0}, wx_d2_icon{0};
  // The kickoff forecast on the next game's board (weather.h): "54°" and
  // "F", and its icon, with kick_temp "" when the board shows none (an
  // indoor game, no forecast yet, or the game under way).
  std::string kick_temp, kick_unit;
  uint8_t kick_icon{::espn::kWxIconNone};
};

enum class SelectType : uint8_t { TIMEZONE, MODE, PLAYLIST, FX_PLAYLIST };

// PSRAM text (psram.h): the message card's list, the state document.
using ::espn::PsString;

// One object for the component's whole life, put in PSRAM once at startup
// (internal RAM only if PSRAM is full) and never freed. Built in place, so
// it starts with the same values it would have as a plain member.
template<class T> T &psram_object() {
  T *p = RAMAllocator<T>().allocate(1);
  if (p == nullptr)
    abort();
  return *new (p) T();
}

// Favorite Teams mode holds up to this many teams. The WizMote's buttons 1-4
// jump to the first four.
static constexpr uint8_t FAV_MAX = 16;
// sync_pick(): past the 1 s poll that saves a restored YAML global.
static constexpr uint32_t PICK_SYNC_MS = 1100;

#ifdef USE_CAPTIVE_PORTAL
// Whether a request came in on the panel's own hotspot (hotspot_save.cpp).
bool on_hotspot(httpd_req_t *req);
#endif

class GamedayComponent;
class EspnFetch;
class EspnConn;

using ::espn::parse_team_ref;

class GamedaySelect : public select::Select, public Component {
 public:
  void set_type(SelectType type) { this->type_ = type; }
  void set_parent(GamedayComponent *parent) { this->parent_ = parent; }

 protected:
  void control(const std::string &value) override;
  SelectType type_{SelectType::MODE};
  GamedayComponent *parent_{nullptr};
};

// The component is also the web handler for /gameday/*: the device page reads
// one JSON document and posts settings there instead of driving entities.
//   GET  /gameday/state              full snapshot + settings, and "wifi" (wifi_history.h)
//   GET  /gameday/heap               free heap now: internal, least internal since boot, largest
//                                    internal block, PSRAM (KiB);
//                                    stack never touched since boot (bytes): loop, web server, fetch task
//   POST /gameday/set?key=value...   team=nfl:6|none mode=0-4 rotate=1-30 (min)
//                                    rotsec=5-1800 (s, onto Switch every's steps) fav1..fav4=nfl:6|none
//                                    tz=<name, IANA name or index> tzauto=0/1
//                                    down/count/match/play/odds/leaders/opp=0/1 panels=1/2
//                                    (down: football, count: baseball, match: soccer)
//                                    lockon=5-120 (min) release=30-3600 (s) collide=0 stick|1 alternate
//                                    autoupd=0/1 (install updates on its own, auto_update.h)
//                                    beta=0/1 (follow the beta channel; release builds only)
//                                    lists=Name=nfl:6,nba:6;Name2=... (every playlist, playlists.h)
//                                    list=0-16 (the playlist Favorite teams plays, 0 = every favorite)
//                                    sport=football|baseball|basketball|hockey|soccer|volleyball|lacrosse|none
//                                    (a sport row; lacrosse in a build with its leagues)
//                                    a playlist's teams may carry its options as @ tokens (playlists.h ListOpt)
//                                    fxlists=Name=Matrix|Party|128|128|15,...,@shuffle;Name2=... (every
//                                    effect playlist, fx_playlists.h) fxlist=0-4 (play one, 0 stops)
//                                    rots=Name=weather|60,lib:12|20,... (the rotation, rotation.h)
//                                    rot=0/1 (off, on) rotgo=2 or 2:lib:12 (that row now)
//                                    rothold=2 or 2:lib:12 (that row now, until rothold=0)
//                                    remote1..remote4=fav|team:nfl:6|list:Name|sport:football|all|none
//                                    (what a WizMote button does, set_request.h RemoteTarget)
//   POST /gameday/action?do=refresh|qc   (qc: the factory check, firmware/pages/qc.yaml)
//   POST /gameday/action?do=say&text=...&secs=N   the banner (message.h) for N s, 10 when left out;
//                                    no text takes it down
//   POST /gameday/action?do=regulatory   the FCC information on the panel's screen
//                                    (regulatory.h, firmware/pages/regulatory.yaml)
//   POST /gameday/set?msg=...&msgurl=...&msgevery=0-30   the message card (message.h)
//   GET  /gameday/settings           the settings backup, one JSON document (settings_doc.h)
//   POST /gameday/settings           a backup as a JSON body, checked whole, then applied;
//                                    400 with "error" when refused or past 4 KB
//   GET  /gameday/wifi               the saved Wi-Fi networks in the order they are tried,
//                                    names only (components/saved_networks), and "nearby":
//                                    the networks the last scan (scan=1) found, strongest first
//   POST /gameday/wifi?forget=<ssid> drops one saved network; 404 when it is not saved.
//                                    "moving": true when it was the one the panel is on and
//                                    the panel leaves it now for another saved network
//   GET  /gameday/crash              the last crash, watchdog or brownout restart and its
//                                    backtrace, kept in flash (components/crash_report)
//   POST /gameday/crash?clear=1      empties it
//   GET  /gameday/report             what a problem report sends: version, board, panels,
//                                    health, Wi-Fi, mode, favorites, the crash report and the
//                                    recent log, with network names, addresses and links taken
//                                    out (report.h). The panel never sends it anywhere itself
//   POST /gameday/preview?seconds=N  a GDPV body (preview.h) sent as Content-Type:
//                                    application/octet-stream (the web server keeps a form
//                                    body to itself), played over every page for 5 to 60 s
//                                    (30 when left out), then back; a new one replaces it.
//                                    400 with "error" when refused (preview.h gdpv_check)
//   POST /gameday/preview/stop       ends it now
//   GET, POST /gameday/keep          Keep score (keep_score.h): the game as it is, and
//                                    do=start, add, round, clock ... to change it
//   GET  /gameday/screen?seq=N       the screen as drawn (screen_mirror.h): RGB565 little-endian,
//                                    X-Frame-Size "WxH", X-Frame-Seq; 204 when seq is still the
//                                    latest, 409 while the copying starts (asking starts it, and
//                                    30 s with no ask stops it)
//   GET  /gameday/panels             this panel and the other Game Day panels it has heard from on the
//                                    network, for the device page's list (panels_near.h panels_json).
//                                    Asking starts a search, so ask again while "looking" is true;
//                                    with ?me=1 it doesn't.
//                                    A device page on another panel may ask too, and read /gameday/screen
//   POST /gameday/panels?on=1|0      Panel on, for a device page on any panel
// The demo build (firmware/gameday-demo.yaml) adds do=demo|demo_stop and
// GET/POST /gameday/demo (demo.cpp).
// Requests arrive on the HTTP task; settings are applied on the main loop.
class GamedayComponent : public Component, public AsyncWebHandler {
 public:
  void set_http(http_request::HttpRequestComponent *http) {
    this->http_ = http;
    this->logos_.set_http(http);
  }
  // Team logos for the board (gameday-common.yaml, gd_show_logos)
  LogoCache &logos() { return this->logos_; }
  // One big game: the board across a screen bigger than one card
  // (panel_shape.h).
  bool big_game() const { return this->panels_ != nullptr && this->panels_->big_game(); }
  // The size the cache keeps logos at: 64 px on a screen with the room for
  // one big game, 32 px on the rest. From the screen's shape and not the
  // cache, so a page that lays out before this component's setup has it.
  int logo_px() const { return this->panels_ != nullptr && this->panels_->bigger() ? 64 : 32; }
  // The setup screen (walk.h, walk_screen.cpp): up while a phone's setup
  // walkthrough is open. Main loop only.
  bool walk_open() const { return this->walk_.walk.open; }
  // Draws it on LVGL's top layer, from the "walk" action and, while it shows
  // a logo, "logo_ready" (logo true; gameday-common.yaml). The Spleen fonts
  // (8, 12, 16 and 32 px), the blank logo and whether the QC screen is up
  // come from the YAML.
  void walk_draw(bool logo, const lv_font_t *small, const lv_font_t *f12, const lv_font_t *mid,
                 const lv_font_t *big, image::Image *blank, bool qc);
  void set_time(time::RealTimeClock *time) { this->time_ = time; }
  void set_web_server_base(web_server_base::WebServerBase *base) {
    this->base_ = base;
    this->add_site_guard_();  // first: it turns away what no other handler should see
#ifdef USE_CAPTIVE_PORTAL
    this->add_hotspot_handler_();
#endif
  }
  void set_panel_layout(panel_layout::PanelLayout *p) { this->panels_ = p; }
  // The Display light, the panel's on/off and brightness in one entity
  // (gameday-common.yaml). Its brightness and Scroll Speed are kept in the
  // settings backup (settings_doc.h).
  void set_display_light(light::LightState *l) { this->display_ = l; }
  // Where the light is headed, not where a fade has it right now.
  bool display_on() const { return this->display_ != nullptr && this->display_->remote_values.is_on(); }
  // Its brightness on the panel's 1 to 255 scale, on or off.
  uint8_t display_level() const {
    if (this->display_ == nullptr)
      return 128;
    long v = lroundf(this->display_->remote_values.get_brightness() * 255.0f);
    return (uint8_t) (v < 1 ? 1 : v > 255 ? 255 : v);
  }
  // Sets the brightness and leaves on/off as it is, like the old slider.
  void set_display_level(int level) {
    if (this->display_ == nullptr)
      return;
    level = level < 1 ? 1 : level > 255 ? 255 : level;
    this->display_->make_call().set_brightness((float) level / 255.0f).set_transition_length(0).perform();
  }
  void set_scroll_number(number::Number *n) { this->scroll_number_ = n; }
  void add_on_action_callback(std::function<void(std::string)> &&cb) {
    this->action_callbacks_.push_back(std::move(cb));
  }
  void set_timezone_select(select::Select *s) { this->timezone_select_ = s; }
  void set_mode_select(select::Select *s) { this->mode_select_ = s; }
  void set_playlist_select(select::Select *s) { this->playlist_select_ = s; }
  // Effect playlists (fx_playlists.h). The Effects page (pages/effects.yaml)
  // hands over its four effect controls and the page select at boot; the
  // component writes the controls itself for each step and stops the
  // playlist when one changes outside a step, or the page leaves Effects.
  void set_fx_playlist_select(select::Select *s) { this->fx_().select = s; }
  void set_fx_controls(select::Select *effect, select::Select *palette, number::Number *speed,
                       number::Number *intensity, select::Select *page);
  // The Home Assistant select's option: a playlist's name, or "None" to stop.
  void select_fx_playlist(const std::string &option);
  void add_on_update_callback(std::function<void(const UpdateFields &)> &&cb) {
    this->callbacks_.push_back(std::move(cb));
  }
  // The game events of the game Home Assistant follows (ha_events.h).
  void add_on_ha_event_callback(std::function<void(const ::espn::HaEvent &)> &&cb) {
    this->ha_event_callbacks_.push_back(std::move(cb));
  }

  // Called by the selects and by template entities in YAML.
  void select_timezone(const std::string &option);
  void select_mode(const std::string &option);
  std::string hostname() const;  // the device name, with its MAC suffix
  // The owner's own name for it, "" for none (own_address.cpp). Any task.
  void own_address(char (&to)[::espn::kAddrMax + 1]);
  // Favorites: the first four slots are the remote's numbered buttons.
  // False for an empty slot, which does nothing.
  bool press_favorite(uint8_t slot);
  // Playlists (playlists.h): the Home Assistant select's option, a name or
  // "All favorites".
  void select_playlist(const std::string &option);
  void set_rotate_minutes(int minutes);
  // Switch every in seconds: a step under a minute (startup.h) or whole minutes.
  void set_rotate_seconds(int seconds);
  int rotate_minutes() const { return this->prefs2_.rotate_minutes; }
  int rotate_s() const { return ::espn::rotate_switch_s(this->prefs2_.rotate_minutes, this->rot_.prefs.seconds); }
  // Favorite Teams mode timing (see favorites.h for the rules).
  void set_lockon_minutes(int minutes);
  void set_release_seconds(int seconds);
  // Sync with my TV (tv_delay.h): seconds the board's game is held back for a
  // TV that runs behind, 0 = off, and My TV just showed it, which finds them.
  int tv_delay() const { return this->tv_.hold.delay(); }
  void set_tv_delay(int seconds);
  void tv_sync(bool on = true);  // false cancels
  void tv_pick(int which);  // -1: none of those
  void tv_reject();
  void set_collision_alternate(bool alternate);
  void set_today_only(bool on);
  // Jump to the action (off by default) and the banner when another favorite
  // scores (on by default); favorites.h has the rules.
  void set_jump_to_action(bool on) { this->set_fav7_(FAV7_JUMP, on); }
  void set_score_banner(bool on) { this->set_fav7_(FAV7_NO_BANNER, !on); }
  // Live games: a favorite's game takes the board while it is live (favorites.h).
  void set_favorites_take_over(bool on);
  // Live mode's leagues as keys ("nfl,mlb"); "" = the leagues you follow.
  void set_live_leagues(const std::string &keys);
  // The F1, Golf and UFC chips in Live games (live_sports.h), a bit each.
  void set_live_sports(uint8_t mask);
  uint8_t live_sports() const { return this->sport_.live.mask; }
  // Games at once: 1, 2 or 4 on one screen (games_feed.h). A single 64x64
  // panel keeps the setting and shows one.
  uint8_t games_at_once() const { return ::espn::games_at_once(this->sport_.live.games); }
  void set_games_at_once(int games);
  // How they are drawn (games_feed.h)
  ::espn::GamesLook games_look() const { return ::espn::games_look(this->sport_.live.look); }
  void set_games_look(int look);
  void set_live_mask_(::espn::LeagueMask mask);
  // The leagues Live mode scans: a league button's one while it is in use
  // (held_league_), else the owner's own (own_live_leagues_).
  std::vector<League> live_leagues_() const;
  std::vector<League> own_live_leagues_() const;
  // Live games over every league because nothing narrows it: no team picked
  // (no_team_default), or Live games' own list on auto with no favorites
  // (live_every_league). College basketball is the Top 25 slate then.
  bool every_league_() const;
  ::espn::LiveReads live_reads_() const { return {this->live_leagues_(), this->every_league_()}; }
  ::espn::LeagueMask fav_league_bits_() const;  // the favorites' leagues, a bit per League; builds no list
  bool today_only() const { return (this->prefs7_.flags & FAV7_TODAY) != 0; }
  bool jump_to_action() const { return (this->prefs7_.flags & FAV7_JUMP) != 0; }
  bool score_banner() const { return (this->prefs7_.flags & FAV7_NO_BANNER) == 0; }
  bool favorites_take_over() const { return (this->prefs7_.flags & FAV7_TAKEOVER) != 0; }
  // The banner the scoreboard page shows when another favorite scores
  // (pages/gameday-live.yaml, gd_fav_banner), in that team's color.
  const std::string &fav_banner_text() const { return this->fav_banner_text_; }
  // The ticker's label (pages/gameday-live.yaml): the board's own line, and
  // with other games' scores on, the next three other games after it,
  // taking turns each pass (score_strip.h). speed is the Scroll Speed.
  void ticker_draw(lv_obj_t *lbl, const std::string &own, float speed);
  // The Scroll Speed moved: the same text at the new pace.
  void ticker_speed(float speed);
  uint32_t fav_banner_color() const { return this->fav_banner_color_; }
  void refresh_now();
  // WizMote buttons 1-4: each does what the owner set it to (set_request.h
  // RemoteTarget), its own favorite until then. The demo build gives them to
  // the demo (demo.cpp).
  void remote_number(uint8_t n);
  // Whether that press does anything: not for Nothing, or for a favorite's
  // place with no team. pages/wizmote.yaml asks before it lights the panel.
  bool remote_does(uint8_t n) const;
  // The page the last button press asked Showing for (a RemoteKind:
  // SCOREBOARD, CLOCK, SMART or EFFECTS; NONE for none), read by
  // pages/wizmote.yaml on the "remote_page" action. A follow button asks
  // for the Scoreboard. An Effects button's setup comes with it: its effect,
  // palette (a WLED palette id), speed and intensity.
  uint8_t remote_page() const { return this->remote_page_; }
  std::string remote_fx_effect() const { return ::espn::remote_name(this->remote_fx_); }
  uint8_t remote_fx_palette() const { return this->remote_fx_.league; }
  uint8_t remote_fx_speed() const { return this->remote_fx_.sport; }
  uint8_t remote_fx_intensity() const { return (uint8_t) (this->remote_fx_.id & 0xFF); }
  // Favorites with no favorite set: the panel follows live games and the
  // finals rotation until a team is picked.
  bool no_team_default() const;
#ifdef GAMEDAY_DEMO
  // Loops a scripted game through the real splash and render path, for
  // showing the panel off without a live game, until stop_demo().
  // kind: 1 pro football, 2 college (espn::DemoKind).
  void start_demo(uint8_t kind);
  void stop_demo();
#endif

  bool ticker_clock() const { return this->flag_(FLAG_CLOCK); }
  bool ticker_down_distance() const { return this->flag_(FLAG_DOWN); }
  bool ticker_baseball_count() const { return (this->prefs8_.ticker & TICK8_COUNT) != 0; }
  bool ticker_soccer_stats() const { return (this->prefs8_.ticker & TICK8_MATCH) != 0; }
  // The season leaders in the pre-game ticker (every sport but soccer). Stored as an "off"
  // bit so panels from before the setting keep showing them.
  bool ticker_leaders() const { return (this->prefs8_.ticker & TICK8_NOLEADERS) == 0; }
  // Other games' scores after the game's own line (score_strip.h), off by default.
  bool ticker_scores() const { return (this->prefs8_.ticker & TICK8_SCORES) != 0; }
  // What did I miss: the scores since the owner last looked, played over a
  // live football game (catchup.h), off by default.
  bool catchup_on() const { return (this->prefs8_.ticker & TICK8_CATCHUP) != 0; }
  // 3D stadium flyover (stadium_keep.h): the main switch, and Before kickoff
  // under it, which keeps its pick while the main one is off. Both on by
  // default, so a set bit is off.
  bool fly_on() const { return (this->prefs8_.ticker & TICK8_NOFLY) == 0; }
  bool fly_kickoff() const { return (this->prefs8_.ticker & TICK8_NOFLYKICK) == 0; }
  void set_fly(bool on) { this->set_ticker8_(TICK8_NOFLY, !on); }
  void set_fly_kickoff(bool on) { this->set_ticker8_(TICK8_NOFLYKICK, !on); }
  // The flyover is up (stadium_screen.cpp): not over the button's screens,
  // the FCC information or setup, as Keep score (gameday-common.yaml).
  void fly_busy(bool busy) { this->fly_.busy = busy; }
  // The flyover's picture is over the board, so what the board puts up
  // under it (a celebration, a card's turn, a rare plane) is seen by nobody.
  bool fly_covers() const { return this->fly_.up && this->fly_.box != nullptr; }
  // Live games follows the best game on (best_game.h) rather than a random one.
  bool best_game() const { return ::espn::best_game_on(this->prefs8_.live); }
  // Football's field strip (game_viz.h) and the win chance line on the
  // situation row (row_text.h), each on unless the owner turns it off.
  // Stored as "off" bits so panels from before them keep both.
  bool field_strip_on() const { return (this->prefs8_.viz & VIZ8_NOFIELD) == 0; }
  bool win_chance_on() const { return (this->prefs8_.viz & VIZ8_NOWIN) == 0; }
  void set_field_strip(bool on) { this->set_viz8_(VIZ8_NOFIELD, !on); }
  void set_win_chance(bool on) { this->set_viz8_(VIZ8_NOWIN, !on); }
  bool ticker_last_play() const { return this->flag_(FLAG_PLAY); }
  bool ticker_odds() const { return this->flag_(FLAG_ODDS); }
  bool opponent_splashes() const { return this->flag_(FLAG_OPP); }
  // Celebrations (celebrate.h): off, subtle or full. Full is the default.
  ::espn::CelebLevel celebrations() const { return ::espn::celeb_level_from_stored(this->prefs8_.celeb); }
  void set_celebrations(::espn::CelebLevel level);
  // Big plays (celeb_<sport>.h): a dunk or an alley-oop gets its own show on
  // Full. Stored as an "off" bit so panels from before it have it on.
  bool big_plays() const { return (this->prefs8_.viz & VIZ8_NOBIGPLAYS) == 0; }
  void set_big_plays(bool on) { this->set_viz8_(VIZ8_NOBIGPLAYS, !on); }
  // Team records during games (records.h): at breaks, always or never.
  // Two bits of the saved live-screen byte; zero, a panel from before it, is
  // At breaks.
  ::espn::RecordsLive records_live() const {
    return ::espn::records_live_from_stored((this->prefs8_.viz & VIZ8_RECORDS) >> VIZ8_RECORDS_SHIFT);
  }
  void set_records_live(::espn::RecordsLive r);
  bool setup_done() const { return this->flag_(FLAG_SETUP); }
  // The first real scoreboard since boot, or since the team last changed,
  // is on the board. The boot screen waits for it (boot.yaml, boot_hide).
  bool board_ready() const { return this->board_ready_; }
  // The Wi-Fi answered ESPN with a sign-in page (captive.h) and ESPN has not
  // answered since. The boot screen says so over the board (boot.yaml).
  bool captive() const { return this->captive_; }
  // Bench only: read some other address in place of captive.h's kProbeUrl,
  // such as a host on the LAN that answers like a portal. Pass a string
  // literal: only the pointer is kept, and the probe task reads it.
  void set_probe_url(const char *url) { this->probe_url_.store(url); }
  // What the panel has downloaded from ESPN since boot: reply bodies and
  // logos. Each request also spends about 6 KB on headers and the TLS
  // handshake, which this does not see.
  uint64_t espn_bytes() const { return this->espn_bytes_.load() + this->logos_.bytes_downloaded(); }
  uint32_t espn_requests() const { return this->espn_requests_.load(); }
  // True while a boot screen hold that started at since_ms should go on
  // (startup.h). 0 means no hold is running.
  // A picked page (showing.h) has no scoreboard to wait for.
  bool boot_hold(uint32_t since_ms) const {
    const bool picked = this->showing_ == ::espn::Showing::PICKED || this->showing_now_() == ::espn::Showing::PICKED;
    return !picked && ::espn::boot_hold(this->board_ready_, since_ms, millis());
  }
  // What the boot screen's hold says it is looking for (showing.h).
  std::string looking_for() const;
  // The screen shows nothing: the light is off, by hand or for the night.
  // pages/guard.yaml pauses LVGL on the "screen" action while it is.
  bool screen_dark() { return !(this->power_on_ && this->display_on()) || this->guard_brightness(255) == 0; }
#ifdef USE_LVGL
  // pages/guard.yaml, as it pauses LVGL for a dark screen (true) or resumes
  // it: GET /gameday/screen says the panel is dark in place of the last lit
  // picture while it is paused (screen_answer.h).
  void set_screen_paused_dark(bool dark) { this->mirror_.set_dark(dark); }
#endif
  // pages/smart_board.yaml's gd_sb_pinned, read for showing_now_().
  void set_sb_pinned_ref(const bool *pinned) { this->sb_pinned_ = pinned; }
  // The address at boot, off unless the owner turns it on (PrefsBoot).
  bool show_boot_address() const { return this->prefs_boot_.addr == 1; }
  void set_show_boot_address(bool on);
  // Stored inverted (a "manual" bit) so panels flashed before this existed
  // come up with auto on without touching their saved preferences.
  bool tz_auto() const { return !this->flag_(FLAG_TZMANUAL); }
  void set_tz_auto(bool on) { this->set_flag_(FLAG_TZMANUAL, !on); }
  void set_ticker_clock(bool on) { this->set_flag_(FLAG_CLOCK, on); }
  void set_ticker_down_distance(bool on) { this->set_flag_(FLAG_DOWN, on); }
  void set_ticker_baseball_count(bool on) { this->set_ticker8_(TICK8_COUNT, on); }
  void set_ticker_soccer_stats(bool on) { this->set_ticker8_(TICK8_MATCH, on); }
  void set_ticker_leaders(bool on) { this->set_ticker8_(TICK8_NOLEADERS, !on); }
  void set_ticker_scores(bool on);
  void set_catchup(bool on) { this->set_ticker8_(TICK8_CATCHUP, on); }
  void set_best_game(bool on);
  void set_ticker_last_play(bool on) { this->set_flag_(FLAG_PLAY, on); }
  void set_ticker_odds(bool on) { this->set_flag_(FLAG_ODDS, on); }
  void set_opponent_splashes(bool on) { this->set_flag_(FLAG_OPP, on); }
  // The between-games cards' switches (cards.h): the device page's list,
  // cards= and the backup. The countdown, the news card and the weather card
  // keep the switches they had before the list.
  bool card_on(::espn::Card c) const;
  void set_card(::espn::Card c, bool on);
  // The next game's countdown card, on unless the owner turns it off.
  bool countdown_on() const { return this->countdown_.off == 0; }
  void set_countdown(bool on);
  // Game leaders (game_leaders.h): the between-games card with this game's
  // leaders at halftime and the final, on by default.
  bool game_leaders_on() const { return this->card_on(::espn::Card::LEADERS); }
  void set_game_leaders(bool on);
  // The board's game just ended in a loss or a tie, and its plain final has
  // its ten seconds (win_turn.h): no card and no other game takes its place.
  bool final_up() const;
  // The card for the board's game, laid out for width_px; font 0 when none is
  // due (pages/gameday-live.yaml draws it in turns with the line score).
  ::espn::LeadersCardText leaders_card(int width_px) const;
  // Which of the board's cards is up (board_turns.h). ready: a board_bit for each
  // card pages/gameday-live.yaml has laid out for the game. It asks after each
  // update and once a second.
  ::espn::BoardCard board_card(uint8_t ready);
  // The win chance chart (win_chart.h) for the board's game, laid out w by
  // h: not ok when none is due, Win chance is off or the panel saw too
  // little of the game. pages/gameday-live.yaml draws it in turns with the
  // line score and the leaders; it draws again only when the version moves.
  ::espn::WinPlot win_chart(int w, int h) const;
  uint32_t win_chart_version() const { return this->win_charts_.version; }
  // The college Top 25 card (rankings.h), on unless the owner turns it off.
  // It only takes turns while the panel follows a college team.
  bool top25_on() const { return this->card_on(::espn::Card::TOP25); }
  void set_top25(bool on);
  // The custom countdown: a name and a day (YYYYMMDD, 0 clears it).
  void set_custom_countdown_name(const std::string &name);
  void set_custom_countdown_day(uint32_t ymd);
  // The news card (news.h), off unless the owner turns it on.
  bool news_on() const { return this->countdown_.news == 1; }
  void set_news(bool on);
  // The weather card (weather.h): off until a town is set, then on.
  bool weather_on() const { return this->wx_.on != 0; }
  void set_weather(bool on);
  // The owner's town. A new one is looked up with Open-Meteo on the fetch
  // task and turns the card on; "" clears the town and turns it off.
  void set_town(const std::string &town);
  // The weather's degrees: ::espn::kWxUnitAuto (the town's country, else the
  // time zone), kWxUnitF or kWxUnitC. The card and the kickoff forecast.
  void set_wx_unit(uint8_t unit);
  // The Weather page's bottom line: the facts take turns, or it stays on one.
  void set_wx_line(::espn::WxHold hold);
  // The Weather page's look: ::espn::kWxLookTurns, or a look's number.
  void set_wx_look(uint8_t pick);
  // What the panel has downloaded from Open-Meteo since boot, and the reads.
  uint64_t wx_bytes() const { return this->wx_bytes_.load(); }
  uint32_t wx_requests() const { return this->wx_requests_.load(); }
  // The board's last update, for gd_wx_card in firmware/pages/gameday-live.yaml.
  const UpdateFields &last_update() const { return this->last_fields_; }
  // last_update() isn't on the board yet: it waits for its logos
  // (hold_for_logos_), with the game before it still up. Main loop only.
  bool board_held() const { return this->logo_held_; }
  // "Install updates automatically", off unless the owner turns it on.
  bool auto_update() const { return this->prefs6_.auto_update != 0; }
  void set_auto_update(bool on);
  // Brightness and Scroll Speed (template numbers that save their own value
  // after their set_action runs) write flash on the next loop.
  // Back on the Scoreboard now, the board would be the one from before it
  // went away until a read lands (page_change.h holds the change for it).
  bool board_waits_read() const;
  void sync_soon() {
    this->defer("prefs_sync", [this]() { this->sync_prefs_(); });
  }
  // What Showing has up (the gd_*_pinned globals and gd_fx_list_at in the
  // page YAML), into flash at once like every other setting. A restored global
  // saves itself on a 1 s poll and ESPHome writes flash only every 60 s, so a
  // power cut in that minute brought the panel back on the page before. Waits
  // out the poll first. Another pick starts the wait over, and the one write
  // has both. Main loop only.
  void sync_pick() {
    this->set_timeout("pick_sync", PICK_SYNC_MS, [this]() { this->sync_prefs_(); });
  }
  // Heat and power marks (guard.h). guard_brightness() is what the display
  // gets for the owner's Brightness, after the night schedule (night.h)
  // unless night is false (the QC screen): the setting itself, or half of it
  // for the first kDipMs after a brownout restart. It runs from on_boot
  // before setup(), so it loads the power log itself the first time.
  uint8_t guard_brightness(uint8_t want, bool night = true);
  // The chip temperature sensor's readings (firmware/pages/guard.yaml).
  void set_chip_temp(float c);
  // What the panel's corner says: 0 nothing, 1 running warm, 2 power dipped.
  uint8_t guard_mark() const { return (uint8_t) ::espn::guard_mark(this->heat_.hot, this->power_dipped_); }
  // The night schedule (night.h). A remote press, a team pick or the light
  // turned on, from anywhere, skips the rest of a night the schedule has dim
  // or dark (false when it doesn't); the NIGHT button or the page goes back
  // to it.
  bool night_skip(const char *why);
  void night_resume();
  bool night_holding() const { return ::espn::night_holding(this->night_now_) || this->night_bye_up(); }
  ::espn::NightBorrow night_borrow() const { return ::espn::night_borrow(this->night_light_, this->night_now_); }
  // The screen is off for the night, or the goodnight before it is up: the
  // button lights the panel for the night in place of switching it off.
  bool night_screen_off() const { return this->night_now_ == ::espn::Night::DARK || this->night_bye_up(); }
  // The light is on, or off only for the night while a screen that lights the
  // panel past the night is up (night_rule false: boot_button.h night_rule_on).
  bool lit_past_night(bool night_rule) const { return this->display_on() || (this->night_light_.off && !night_rule); }
  // The goodnight screen (night_screen.cpp), on the "night_bye" action. busy:
  // QC, the FCC screen, a held button or setup has the panel.
  bool night_bye_up() const { return this->night_light_.bye_ms != 0; }
#ifdef USE_LVGL
  void night_bye_draw(const lv_font_t *small, const lv_font_t *f12, const lv_font_t *mid, bool busy);
#endif
  bool night_skipped() const { return this->night_now_ == ::espn::Night::SKIPPED; }
  // Game-day wake and After the game (wake.h). The Power switch tells the
  // component when it turns on or off; the component asks for a turn with
  // the "wake_on" and "wake_off" actions. A panel that is off, whoever
  // turned it off, stays off through a restart (the nightly update), not a
  // power cut: on_boot asks asleep_at_boot() before the panel lights. One
  // After the game turned off, or off in the night schedule's hours, stays off
  // through a crash too.
  void set_power(bool on);
  static bool asleep_at_boot();
  // Reset Wi-Fi and Factory Reset: the next start is setup, which needs the
  // screen, so it comes up lit whatever had the panel dark, and no wait after
  // a final turns it off halfway through. Call it last, right before the
  // restart: the checks every 10 seconds save both again.
  static void forget_dark();
  // "Follow beta": the update entity reads the beta manifest instead of the
  // release one. Off unless the owner turns it on; only in builds with
  // beta_channel (the release builds, gameday-common.yaml).
#ifdef GAMEDAY_BETA_CHANNEL
  // check_every_ms: how often the panel checks the manifest on its own; the
  // update entity has no interval of its own (update_check_due, auto_update.h).
  void set_beta_channel(http_request::HttpRequestUpdate *update, const char *stable, const char *beta,
                        uint32_t check_every_ms) {
    this->beta_update_ = update;
    this->stable_source_ = stable;
    this->beta_source_ = beta;
    this->update_every_ms_ = check_every_ms;
  }
  bool follow_beta() const { return this->follow_beta_ != 0; }
#else
  bool follow_beta() const { return false; }
#endif
  void set_follow_beta(bool on);
  // The "Check for Updates" button.
  void check_for_update();
  // The banner (message.h): text over everything for secs seconds (0 is
  // the default), from the device page, the app or Home Assistant. "" takes
  // it down. say_text() is what firmware/pages/message.yaml draws.
  // mark: a playlist's color and icon to show it in (playlists.h), 0 for
  // white and no icon.
  void say(const std::string &text, int secs, uint8_t mark = 0);
  const std::string &say_text() const { return this->say_text_; }
  // After the game is Smart board and it is between games: the Smart board
  // page goes up until the next game is near (pages/smart_board.yaml, on
  // the "smartboard" action, which fires each time this changes).
  bool smart_between() const { return this->wake_smart_; }
  // pages/flights.yaml's gd_fl_pinned, read for showing_now_().
  void set_fl_pinned_ref(const bool *pinned) { this->fl_pinned_ = pinned; }
  // The Spleen fonts at 8, 12, 16 and 32, for a rare plane over another page.
  void set_fl_fonts(const lv_font_t *f8, const lv_font_t *f12, const lv_font_t *f16, const lv_font_t *f32) {
    const lv_font_t *fonts[4] = {f8, f12, f16, f32};
    memcpy(this->fl_data_.fonts, fonts, sizeof(fonts));
  }
  // After the game is Flights and it is between games: the Flights page goes
  // up until the next game is near (pages/flights.yaml, on the "flights"
  // action, which fires each time this changes).
  bool flights_between() const { return this->wake_fl_; }
  // What the Flights page draws now. With a plane to show: the look
  // (flights_looks.h) into f, from the last read's planes moved on to where
  // they are now, and true. With none: the message into v (flights_page.h)
  // and false, f as it was. Main loop only.
  bool flights_draw(::espn::FlView &v, ::espn::F1Frame &f) const;
  // What the F1 page draws now (racing_big.h), into f: the scene Director
  // has up, or the next session, or a message. Main loop only.
  ::espn::F1Screen f1_draw(::espn::F1Frame &f);
  // What the golf page draws now (golf_page.h), into its canvas: the scene
  // Director has up, or a message. Main loop only.
  ::espn::GolfScene golf_page_draw(::espn::GolfCanvas &c);
  // The page's LVGL canvas (firmware/pages/golf.yaml), drawn from loop() ten
  // times a second while the page is up on a lit screen.
  void set_golf_canvas(lv_obj_t *canvas) { this->golf_page_.canvas = canvas; }
  // Golf picked under Showing, so it comes back after a restart. Saved at
  // once with the page's scenes.
  bool golf_pinned() const { return this->golf_page_.prefs.pinned != 0; }
  void set_golf_pinned(bool pinned);
  // The UFC page's canvas (firmware/pages/ufc.yaml), drawn from loop() while
  // the page is up on a lit screen, and UFC picked under Showing, so it
  // comes back after a restart.
  void set_ufc_canvas(lv_obj_t *canvas) { this->ufc_.canvas = canvas; }
  bool ufc_pinned() const { return this->ufc_.prefs.pinned != 0; }
  void set_ufc_pinned(bool pinned);
  // What the UFC page draws now (ufc_page.h), into its canvas. Main loop only.
  void ufc_draw(const ::espn::UfcCanvas &screen);
  // F1, Golf and UFC on the Scoreboard (sport_turn.h): gameday-common.yaml
  // hands over how to put a sport's page up, or the board's page back
  // (SportUp::NONE), and whether the board's page is the one on the screen.
  // Captureless, so plain pointers: no std::function here.
  void set_sport_show(void (*show)(uint8_t sport), bool (*board_shown)()) {
    this->sport_.show = show;
    this->sport_.board_shown = board_shown;
  }
  // The F1 page is up on a lit screen, picked or put up by the Scoreboard
  // (pages/f1.yaml draws it only then).
#if RACING_BOARDS()
  bool f1_up() const { return this->f1_data_.on || this->board_on_() != nullptr; }
  // How long until the page's next frame: a racing board's scene moves, the rest holds still or glides
  uint32_t f1_frame_ms() const {
    const BoardData *d = this->board_on_();
    return d != nullptr && d->moving ? ::espn::kBoardFrameMs : 200;
  }
#else
  bool f1_up() const { return this->f1_data_.on; }
#endif
  // pages/weather.yaml's gd_wxp_pinned, read for showing_now_().
  void set_wxp_pinned_ref(const bool *pinned) { this->wxp_pinned_ = pinned; }
  // After the game is Weather and it is between games: the Weather page goes
  // up until the next game is near (pages/weather.yaml, on the "weather"
  // action, which fires each time this changes).
  bool weather_between() const { return this->wake_wxp_; }
  // What the Weather page draws now (weather_page.h), for a w x h screen.
  // Main loop only.
  void weather_view(::espn::WxPageView &v, int w, int h) const;
  // The Clock page's look (clock_look.h), and the time for it
  // (firmware/pages/clock_big.yaml); false until the clock is set.
  uint8_t clock_look() const { return ::espn::clk_look_from_saved(this->wake_.clock_look); }
  bool clock_now(::espn::ClkNow &t) const;
  // The Weather page came up: with the looks taking turns, the next one.
  // Once until the page goes down again (pages/weather.yaml's on_load).
  void weather_page_up();
  // The other scores list for a bigger screen's second area (other_scores.h):
  // in Favorite teams, every favorite's game but the board's, or with
  // `games` but the ones up on the two and four game screens. Empty in the
  // other modes. Main loop only.
  void other_scores_view(::espn::OtherView &v, bool games = false) const;
  // After the game is Effects: the panel put the Effects page up itself,
  // between games, so the page's start doesn't count as somebody picking
  // it (no night skip, no lighting a dark panel). pages/effects.yaml.
  bool fx_between_up() const { return this->fx_ours_; }
  // pages/effects.yaml's gd_fx_yield and its refusals wrap their page change
  // in this: the panel taking the screen back is not the owner picking a
  // page, so the effect between games comes back when the reason ends.
  void set_fx_yielding(bool on) { this->fx_yielding_ = on; }
  // Whether a screen an effect would cover is up: the address and the reset
  // countdown, the QC screen, the FCC information (pages/effects.yaml).
  void set_fx_covers(bool (*covers)()) { this->fx_covers_ = covers; }
  // Show now over the Effects page (media_card.cpp, pages/effects.yaml): a
  // Show now picture is on the screen, and the effect is paused under it.
  // While held, LVGL draws the picture, the effect's loop is parked, Showing
  // stays Effects and the effect playlist's clock stops; at the end the
  // playlist's next effect is due as much later as the picture was up.
#ifdef USE_STORAGE_AREA
  bool show_now_up() const;
#else
  bool show_now_up() const { return false; }
#endif
  // Something is over the page that an effect must stay paused under: a Show
  // now picture, or a rare plane that took the panel (rare_take.cpp).
  bool over_page_up() const { return this->show_now_up() || this->rare_up_(); }
  // The owner's rotation (rotation_screen.cpp) is on; the page change going
  // on is its own, so no page is pinned for it (gameday-common.yaml).
  bool rotating() const;
  bool rotation_moving() const;
  bool fx_held() const { return this->fx_state_ != nullptr && this->fx_state_->held; }
  void set_fx_held(bool on);
  // How long the banner stays up. The page says how long its text rolls when
  // it goes up (firmware/pages/message.yaml).
  void set_say_roll_ms(uint32_t ms) { this->say_roll_ms_ = ms; }
  uint32_t say_hold_ms() const { return ::espn::say_hold_ms(this->say_secs_, this->say_roll_ms_); }
  // The banner's look: a playlist's color and icon (playlists.h ListColor,
  // ListIcon) while it shows that playlist's name, white and no icon for
  // anything else. say_icon() is 1 up, 0 none.
  uint32_t say_rgb() const { return ::espn::list_rgb(this->say_mark_); }
  int say_icon() const { return ::espn::list_icon(this->say_mark_); }
  // The message card's page on the scoreboard page now, "" while it is
  // down (gd_msg_card in firmware/pages/gameday-live.yaml). A page too tall
  // for the panel rolls up; the page says how long one pass takes, and the
  // card stays up at least that long.
  const std::string &msg_card() const { return this->msg_card_; }
  // The Game Day card (gameday_card.h): its wording while it is up, -1
  // while it is down (gd_gameday_card in firmware/pages/gameday-live.yaml).
  int gameday_card() const { return this->gdcard_shown_ ? this->gdcard_wording_ : -1; }
  // The board game's line score at halftime and the final, laid out for a
  // display width_px wide (line_score.h); font 0 the rest of the time. Read by
  // gd_update in firmware/pages/gameday-live.yaml.
  ::espn::LineScoreText line_score(int width_px) const { return ::espn::line_score_text(this->game_, width_px); }
  // Lacrosse's goals by quarter on a single panel, drawn on the field strip's
  // canvas (lacrosse_board.cpp). For gd_update in firmware/pages/gameday-live.yaml.
#if SPORT_LACROSSE()
  void lacrosse_grid(lv_obj_t *canvas);
#else
  void lacrosse_grid(lv_obj_t *) {}
#endif
  // The board game's field strip for a strip width_px wide (game_viz.h),
  // valid only while football is on. Read by gd_update in
  // firmware/pages/gameday-live.yaml.
  ::espn::FieldStrip field_strip(int width_px) const { return ::espn::field_strip(this->game_, width_px); }
  bool timeouts_known() const { return ::espn::timeouts_known(this->game_); }
  void set_msg_roll_ms(uint32_t ms) { this->msg_roll_ms_ = ms; }
  // The Top 25 card's page (gd_top25_card in firmware/pages/gameday-live.yaml):
  // its header, "" while the card is down, and up to two columns of rows,
  // each with its ranks. The page says how many columns the display has room
  // for, and top25_place where they go on one this wide.
  const std::string &top25_head() const { return this->top25_head_; }
  const std::string &top25_col(int i) const { return this->top25_col_[i == 1 ? 1 : 0]; }
  const std::string &top25_rank(int i) const { return this->top25_rank_[i == 1 ? 1 : 0]; }
  ::espn::Top25Place top25_place(int width) const {
    return ::espn::top25_place(this->top25_[this->top25_slot_ == 1 ? 1 : 0], this->top25_page_, this->top25_cols_, width);
  }
  void set_top25_cols(uint32_t cols) { this->top25_cols_ = cols >= 2 ? 2 : 1; }
  // The golf card's page (gd_golf_card in firmware/pages/gameday-live.yaml):
  // its header, "" while the card is down, and its rows. wide says the
  // display has room for today's score and thru.
  const char *golf_head() const { return this->golf_ != nullptr ? this->golf_->head : ""; }
  // Puts the card's picture (golf_card_look.h) in `box`, made at the first
  // turn, and draws its frame; golf_tick_ draws the rest while it is up.
  void golf_card_up(lv_obj_t *box);
  // Puts the Champions card's picture (champ_card.h) up where card_box, a
  // card's box on the scoreboard page, is; champ_tick_ draws and hides it.
  void champ_card_up(lv_obj_t *card_box);
  void set_golf_wide(bool wide) { this->golf_wide_ = wide; }
  bool golf_on() const { return this->card_on(::espn::Card::GOLF); }
  // The news card's headline on the scoreboard page now, "" while it is
  // down, and its top line ("DAL NEWS"); gd_news_card draws them and says
  // how long a headline too tall for the panel takes to roll.
  const std::string &news_card() const { return this->news_card_; }
  const std::string &news_head() const { return this->news_head_; }
  void set_news_roll_ms(uint32_t ms) { this->news_roll_ms_ = ms; }
  // The schedule or season recap card up now (season.h): its top line ("DAL
  // SCHEDULE", "DAL 2025"), "" while it is down, and the lines under it;
  // gd_season_card draws them and says how long they take to roll.
  const std::string &season_head() const { return this->season_head_; }
  const std::string &season_body() const { return this->season_body_; }
  void set_season_roll_ms(uint32_t ms) { this->season_roll_ms_ = ms; }
  // The picture card (picture.h): gd_picture_card draws the picture up now
  // (RGB565, picture_width() x picture_height()) or hides the card when none
  // is; "picture_frame" says a GIF's next frame is on the canvas.
  // The picture card is up (not Show now, which has its own box on LVGL's top layer).
  bool picture_shown() const { return this->pic_shown_; }
  uint16_t picture_width() const { return this->pictures_.width(); }
  uint16_t picture_height() const { return this->pictures_.height(); }
  const uint8_t *picture_pixels() const { return this->pictures_.pixels(); }
  // The preview (preview.h, pages/preview.yaml): gd_preview_show draws the
  // frame due now (RGB565, preview_width() x preview_height(), the panel's
  // own size) over every page, or hides it when none plays; "preview_frame"
  // says the next frame is due.
  bool preview_on() const { return this->preview_now_.data() != nullptr; }
  uint16_t preview_width() const { return this->preview_info_.w; }
  uint16_t preview_height() const { return this->preview_info_.h; }
  const uint8_t *preview_pixels() const {
    return this->preview_on() ? this->preview_now_.frame(this->preview_info_, this->preview_frame_) : nullptr;
  }
  // Keep score (keep_score.h): the panel as a scoreboard for people's own
  // games, over every page. keep_remote takes a press of the remote while it
  // is up, false for one that does what it always does; keep_busy says a
  // page somebody asked for by hand needs the screen, on the "keep" action.
  bool keep_up() const { return this->keep_.up.load(); }
  // offline_restart.h asks, on the main loop.
  bool keep_playing() const {
    return ::espn::keep_in_play(this->keep_up(), this->keep_.running, millis() - this->keep_.changed_ms.load());
  }
  // The factory check (pages/qc.yaml) or the FCC information (pages/regulatory.yaml)
  // covers the screen, banners too. Main loop only.
  void set_covered(bool covered) { this->covered_ = covered; }
  bool keep_remote(uint8_t button);
  void keep_busy(bool busy) { this->keep_.busy = busy; }
  // The controller the build is for (gameday-common.yaml, ${variant}):
  // waveshare or moonhub75. The state's "board".
  void set_board(const char *board) { this->board_ = board; }

  void setup() override;
  void loop() override;
  void dump_config() override;
  // Marks the restart as asked for, in the boot log (health.h).
  void on_shutdown() override;
  float get_setup_priority() const override { return setup_priority::LATE; }

  // AsyncWebHandler (HTTP task)
  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;
  // POST /gameday/settings's JSON body, before handleRequest.
  void handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) override;

 protected:
  bool mark_setup_done_();
  // Every mode change lands here: the page, the apps, Home Assistant, a
  // playlist and the remote. m is a Mode. owner_pick as for restart_board_.
  void set_mode_(uint8_t m, bool owner_pick = true);
  void fire_action_(const std::string &name);
  void set_favorite_(uint8_t slot, uint8_t league, uint32_t id);
  // The whole list at once, in priority order (the page's favs= key).
  // restore: the list is a backup's, with no button-only team in it (solo_after_favs).
  void set_favorites_(const std::vector<std::pair<uint8_t, uint32_t>> &list, bool restore = false);
  // live_before: live_reads_() from before the change.
  void favorites_changed_(bool first_pick, const ::espn::LiveReads &live_before);
  // The favorites in list order, empty slots included, for playlists.h.
  std::vector<::espn::TeamRef> fav_refs_all_() const;
  // Moves each playlist's teams to where the favorites list put them (before:
  // fav_refs_all_() from before the change), and drops a sport row the new
  // list has no row for.
  void remap_lists_(const std::vector<::espn::TeamRef> &before, bool restore = false);
  // keep: the playlist playing after the change (list= sent with lists=), or
  // -1 to keep the one playing by its name.
  // restore: a backup's playlists, where a new name is a new playlist, never a rename.
  void set_lists_(const std::vector<::espn::ListDef> &lists, int keep = -1, bool restore = false);
  // n: 1 to the playlist count, 0 = every favorite.
  void set_active_list_(uint8_t n, bool announce, bool owner_pick = true) {
    this->play_list_(n, 0, announce, 0, owner_pick);
  }
  // row: 1 + Sport, one of sport_rows_(); 0 = every favorite.
  void set_sport_row_(uint8_t row, bool announce);
  void stop_sport_row_();
  // What Favorite teams plays next (a playlist, a sport row or a tournament
  // row, 1 up; all 0 every favorite), with the board left as it is.
  void save_playing_(uint8_t n, uint8_t row, uint8_t tourney);
  // Plays playlist n, sport row or tournament row tourney (one of them, or
  // none for every favorite). owner_pick as for restart_board_: false when a
  // schedule, the end of a tournament row or an edit of the playlist playing
  // changes it.
  void play_list_(uint8_t n, uint8_t row, bool announce, uint8_t tourney = 0, bool owner_pick = true);
  // t: 1 up, one of tourney_rows_(); refused (and logged) when not offered now.
  void set_tourney_row_(uint8_t t, bool announce);
  // The tournament rows Playing offers now, a bit per row (tourney.h
  // tourney_rows); 0 before the clock is set.
  uint8_t tourney_rows_() const;
  // Once a minute: a row whose time is over stops, and Playing's rows follow the date.
  void tourney_tick_();
  // When each row's title game ended it (tourney.h kTourneyLinger after its
  // kickoff), 0 while none has been read final. Main loop only; loaded
  // from and saved to PrefsTourney::ended, so a restart keeps it.
  int64_t tourney_end_[::espn::kTourneyCount]{};
  uint8_t tourney_rows_was_{0};  // tourney_rows_() at the last tick
  std::string list_name_(uint8_t n) const;  // n = 1..count
  bool fav_in_list_(size_t i) const;        // favorite i plays in the chosen playlist or sport row
  // The sport rows Playing offers now (playlists.h sport_rows), a bit per Sport.
  uint8_t sport_rows_() const;
  // The sport row playing, 1 + Sport, or 0 when none is (or its row is gone).
  uint8_t sport_playing_() const;
  void publish_playlist_select_();
  uint8_t fav_league_(uint8_t i) const;  // i = 0..FAV_MAX-1
  uint32_t fav_id_(uint8_t i) const;     // 0 = empty
  void put_fav_(uint8_t i, uint8_t league, uint32_t id);  // no save
  void handle_set_(AsyncWebServerRequest *request);
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  void handle_wifi_(AsyncWebServerRequest *request);
#endif
  // Refuses requests sent under another website's name (site_guard.cpp).
  void add_site_guard_();
#ifdef USE_CAPTIVE_PORTAL
  // The hotspot page's Save (GET /wifisave) and its address (GET /) while it
  // is up, answered in the captive portal's and the web server's place
  // (hotspot_save.cpp).
  friend class HotspotHandler;
  void add_hotspot_handler_();
  void handle_hotspot_save_(AsyncWebServerRequest *request);
#ifdef USE_GAMEDAY_SAVED_NETWORKS
  // On a panel with a saved network it can't get back on, the portal's own
  // page becomes the fix form or the joining page, and /wifitry tells that
  // page how the join is going.
  void handle_hotspot_fix_(AsyncWebServerRequest *request);
#endif
#endif
  // The other panels on the network, for the device page's list, and the two
  // routes a page on another panel may use (panels_near.cpp).
  friend class PanelsHandler;
  void add_panels_handler_();
  void handle_panels_(AsyncWebServerRequest *request);
  void panels_tick_();  // every loop: announces this panel, runs the searches
  void panels_self_();
  struct PanelsNear {
    // Written by the main loop, read by the web server task (which writes
    // table.asked_ms), both under state_mutex_.
    ::espn::PanelTable table;
    ::espn::PanelSelf self;
    char json[::espn::kPanelsJson];  // the answer. Web server task only.
    // Main loop only.
    void *search{nullptr};  // the search under way (mdns_search_once_t)
    bool announced{false};
    uint32_t announce_ms{0};
    uint32_t self_ms{0};
  };
  PanelsNear &near_{psram_object<PanelsNear>()};
  // The owner's own address, scoreboard.local (own_address.h, own_address.cpp).
  struct PrefsAddr {
    char text[::espn::kAddrMax + 1];
  } __attribute__((packed));
  static_assert(sizeof(PrefsAddr) == 32,
                "PrefsAddr is saved: a new size needs a new preference key or a migration, not a new number");
  struct OwnAddr {
    // Main loop only.
    ::espn::OwnAddress a;
    ESPPreferenceObject pref;
    ESPPreferenceObject try_pref;  // a name still being checked at a restart, else ""
    void *search{nullptr};         // the search under way (mdns_search_once_t)
    uint32_t asked_ms{0};          // when it began, 0 for never
    uint32_t ip{0};                // the panel's IP address, 0 while it is on no network
    bool void_search{false};       // the panel left the network the search was on
    // a.saved for SiteGuard, which reads it on the web server task.
    std::mutex shown_lock;
    char shown[::espn::kAddrMax + 1]{};
  };
  OwnAddr &own_addr_{psram_object<OwnAddr>()};
  void load_addr_();
  void set_addr_(const std::string &name);  // from /gameday/set; "" removes it
  bool save_addr_(const char *name);
  void use_addr_(const char *name);
  bool keep_addr_try_();  // for on_shutdown: true when there is one to write
  void addr_show_();
  void addr_tick_();  // every loop: asks whether the name is free, answers to it
#ifdef USE_GAMEDAY_CRASH_REPORT
  void handle_report_(AsyncWebServerRequest *request);
  // The report's reply and its copy of the log, in PSRAM, allocated on the
  // first GET /gameday/report and kept. Only the HTTP task touches them, and
  // ESP-IDF's server runs one handler at a time.
  char *report_buf_{nullptr};
  char *report_log_{nullptr};
#endif
  void apply_set_(const std::vector<std::pair<std::string, std::string>> &kv);
  // announce: a playlist or sport row picked goes up on the board by name.
  // restore: the settings are a backup's (apply_settings_).
  void apply_ops_(const std::vector<::espn::SetOp> &ops, bool announce = false, bool restore = false);
  // GET and POST /gameday/settings, the backup (settings_doc.h).
  void handle_settings_(AsyncWebServerRequest *request);
  // Main loop: an import checked by handle_settings_.
  void apply_settings_(const ::espn::SettingsImport &in);
  void rebuild_state_(const UpdateFields *f);  // main loop only; inside a batch, once at its end
  // The state document; sched_backup, when given, gets the sched_backup_ built with it.
  PsString current_state_json_(uint32_t *sched_backup = nullptr);
  // The "health" object, read live on each GET /gameday/state (HTTP task).
  // This, wifi_json_ and ages_json_ append to the reply, in PSRAM.
  void health_json_(PsString &out);
  ::espn::Restart start_reason_{::espn::Restart::NONE};
  bool boot_clock_noted_{false};  // boot_log_clock() ran
  // guard.h. heat_, power_log_ and power_dip_ are main loop only; the HTTP
  // task reads their small fields for the health block.
  void load_power_log_();
  void save_power_log_();
  // The banner and the message card (message.h). The card's settings are
  // their own blob, its text and address kept here only as long as they are.
  struct PrefsMsg {
    char text[::espn::kMsgTextMax + 1];
    char url[::espn::kMsgUrlMax + 1];
    uint8_t every;
    uint8_t spare[3];
  } __attribute__((packed));
  static_assert(sizeof(PrefsMsg) == 366,
                "PrefsMsg is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject msg_pref_;
  std::string msg_text_, msg_url_;
  uint8_t msg_every_{::espn::kMsgEveryDefault};
  void load_msg_();
  void set_msg_(const std::string *text, const std::string *url, int every);
  void msg_reset_();    // a new text or address: back to the top, up soon
  void msg_tick_();     // main loop: the card's turns and the reads they need
  // The card has the board between games, over Flights, Weather and the Smart board
  bool msg_covers_() const;
  // Whether a card may be up now; over_fx: the message card or a picture, which
  // an effect between games steps aside for (sport_turn.h, card_turns).
  bool card_between_(uint32_t now, bool over_fx = false) const;
  bool board_between_(uint32_t now, bool over_fx = false) const;  // card_between_, the Game Day card aside
  void msg_show_(const std::string &page);
  std::string say_text_;
  int say_secs_{::espn::kSayDefaultSecs};
  uint32_t say_roll_ms_{0};  // one pass of a rolling text, 0 when it stands still
  // When the banner went up. say_text_ keeps its words after
  // firmware/pages/message.yaml takes it down, so this says whether it is
  // still up (say_up_). say_on_ is false once its time (say_hold_ms) has passed.
  uint32_t say_ms_{0};
  bool say_on_{false};
  bool say_up_(uint32_t now) { return ::espn::say_up(this->say_on_, now, this->say_ms_, this->say_hold_ms()); }
  uint8_t say_mark_{0};
  // The entries on hand, [msg_from_, msg_from_ + msg_n_), one per line:
  // the saved text, or one read's window of the list (PSRAM).
  PsString msg_list_;
  uint32_t msg_from_{0}, msg_n_{0};
  bool msg_eof_{false};
  uint32_t msg_list_ms_{0};  // millis() of the read, 0 = none
  uint32_t msg_pos_{0};      // the entry the next page starts at
  bool msg_read_due_{false};
  uint32_t msg_read_from_{0};
  uint32_t msg_fail_ms_{0};  // millis() of the last failed read, 0 = none since
  int msg_status_{-1};       // the last read's HTTP status, 0 no answer or a web page, -1 none yet
  bool msg_web_page_{false};  // the last read's address opened a web page
  uint32_t msg_total_{0};    // entries in the file, once a read got to its end
  std::string msg_card_;
  bool msg_shown_{false};
  uint32_t msg_since_ms_{0};  // when the card last went up or down
  uint32_t msg_tick_ms_{0};
  // The Game Day card (gameday_card.h). Its first turn is a full wait after
  // the start, so a panel that starts doesn't open on it.
  bool gdcard_shown_{false};
  int gdcard_wording_{0};       // the wording up, or the next one while down
  uint32_t gdcard_since_ms_{0};  // when the card last went up or down
  uint32_t gdcard_tick_ms_{0};
  void gdcard_tick_();
  void gdcard_show_(bool up);
  uint32_t msg_roll_ms_{0};
  uint32_t splash_ms_{0};  // the last splash, so the card never covers one
  uint32_t splash_hold_ms_{::espn::kMsgSplashGapMs};  // how long after it the cards wait
  uint32_t splash_play_ms_{0};  // how long it plays (sport_busy_)
  ::espn::CelebScoreHold celeb_hold_;  // a score or a final ESPN took back, so its return is not celebrated again
  ::espn::CelebLatch celeb_latch_;  // the read a THREE or a big play was shown for, so a redraw never repeats it
  // A walk-off ESPN posts with the final plays first; the win screen waits
  // here for its show to end (loop()).
  ::espn::CelebPlan walk_off_win_;
  std::string walk_off_event_;
  uint32_t walk_off_win_ms_{0};  // when the win goes up, 0 for none
  bool walk_off_release_{false};
  // A splash went up: the message card makes way, and the cards wait out
  // celeb_ms and a gap after it.
  void splash_up_(uint32_t celeb_ms);
  // celebnow (celeb_now.h): why the panel won't play one now, as loop() last
  // found it, for the web server task to answer with (CelebNowBlock).
  std::atomic<uint8_t> celeb_now_block_{0};
  ::espn::CelebNowBlock celeb_now_block_now_();
  // Plays the team's score celebration over the board now; league 0 for the
  // panel's own.
  void celebrate_now_(uint8_t league, uint32_t id);
  // The setup screen (walk.h, walk_screen.cpp), in PSRAM: only the
  // reference is in internal RAM, whose static budget has no room for more.
  // The main loop's only.
  struct WalkScreen {
    ::espn::Walk walk;
    // The row: the favorites, oldest first, button-only teams left out, each
    // logo URL made once a team so redraws allocate nothing.
    std::array<::espn::TeamRef, FAV_MAX> teams{};
    std::array<PsString, FAV_MAX> urls;
    uint8_t n{0};
    // The row's last change while open: a kTeams name, nullptr for none;
    // added is false for a team taken off; newest is its place, -1 if none.
    const char *changed{nullptr};
    bool added{false};
    int newest{-1};
    uint8_t added_n{0};  // how many it added: several at once say the number
    uint8_t level{0};       // the light as it last saw it, to tell a brightness move
    uint32_t touch_ms{0};   // the row's logos last kept fresh in the cache
    // The Celebrations sample, or You're all set's confetti: the show as a
    // real score of the first team plays it (celeb_now_plan), kind NONE for
    // Nothing's "No celebrations". started: the view_ms it began for, so a
    // redraw doesn't start it over.
    ::espn::CelebPlan plan;
    uint32_t started{0};
    // The next game, for You're all set: `next` is its place in the row, -1
    // when no favorite has one ahead.
    int next{-1};
    int64_t kick{0};
    bool tbd{false};
    bool neutral{false};  // at a neutral site (a bowl, a tournament): "vs" whatever home says
    int8_t home{-1};  // the first team at home 1, away 0, -1 not known
    char opp[8]{};
    // Where's home: the home teams setup's Add all offers (hometeams=), -1
    // until the walkthrough says.
    int8_t home_n{-1};
    // Where's home's offer: the home teams a phone's Use my location found
    // (offer=), shown dim until the owner adds them, each logo URL made once,
    // and gone once the screen leaves Where's home (walk_offer_drop_).
    // slide_ms: when they were added, so the row slides them in from the
    // offer for kWalkSlideMs; 0 when not sliding. The main loop only.
    std::array<::espn::TeamRef, FAV_MAX> offer{};
    std::array<PsString, FAV_MAX> offer_urls;
    uint8_t offer_n{0};
    uint32_t slide_ms{0};
    // The LVGL objects, made at the first draw on the top layer. The canvas
    // and its buffer (W x 64 RGB565 in PSRAM) are under everything else.
    lv_obj_t *box{nullptr}, *head{nullptr}, *rule{nullptr}, *body{nullptr};
    lv_obj_t *bar_bg{nullptr}, *bar{nullptr}, *mark{nullptr}, *line{nullptr};
    lv_obj_t *canvas{nullptr}, *words{nullptr}, *one{nullptr}, *when{nullptr};
    uint16_t *px{nullptr};
    std::array<lv_obj_t *, FAV_MAX> imgs{};
  };
  WalkScreen &walk_{psram_object<WalkScreen>()};
  // Keep score (keep_score.h, keep_score_screen.cpp), in PSRAM like the
  // setup screen: only the reference is in internal RAM.
  struct KeepScreen {
    // g, run and undo: the web server task (handle_keep_) and the main loop (the
    // remote, the clock) both read and change them, under mutex. The atomics
    // are set by either. Everything else is the main loop's only.
    std::mutex mutex;
    ::espn::KeepGame g;
    ::espn::KeepRun run;
    ::espn::KeepUndo undo;
    // The answer being sent: the web server task's only, and too big for its stack.
    char json[::espn::kKeepJsonMax];
    std::atomic<bool> changed{false};  // somebody changed it: draw, and save soon
    std::atomic<uint32_t> changed_ms{0};
    std::atomic<bool> light{false};  // light a dark panel for it
    std::atomic<bool> up{false};     // on the panel, for the web server task and the pages to ask
    ::espn::KeepGame saved;  // as in flash
    ESPPreferenceObject pref;
    bool unsaved{false};
    bool running{false};  // the clock, as of the last loop
    ::espn::KeepFound found;  // how it found the panel; every change goes through keep_found_set_
    bool busy{false};  // a held button, the FCC information or setup has the screen
    uint8_t was_won{0};  // the winner's side + 1 as last drawn, 0 while a game is on
    uint32_t saved_ms{0};  // save_keep_ last looked
    uint32_t asked_ms{0};
    uint32_t px_tried_ms{0};
    uint32_t drawn{0};  // keep_picture_key of the picture on the canvas, 0 for none
    uint32_t frame_ms{0};
    lv_obj_t *box{nullptr}, *canvas{nullptr};
    uint16_t *px{nullptr};
    ::espn::Celebration *show{nullptr};  // the win's confetti, while it plays
  };
  KeepScreen &keep_{psram_object<KeepScreen>()};
  // The 3D stadium flyover (stadium_keep.h, stadium_screen.cpp), in PSRAM
  // like the setup screen: only the reference is in internal RAM.
  struct FlyScreen {
    ::espn::FlyKeep keep;  // the main loop's only
    // One read of a stadium's file. The main loop fills venue and until and
    // starts the job; the fetch task writes the rest while the job runs; the
    // main loop reads it once the job is done (job_done_), as it does job_.
    struct Read {
      uint32_t venue{0};
      int64_t until{0};
      ::espn::PsBytes bytes;
      ::espn::FlyFile file;  // of bytes, when ok
      bool ok{false};
      bool bad{false};  // it came whole and isn't a file this screen can use
      int status{0};
      uint32_t wait_ms{0};  // the server's Retry-After
    } read;
    // Everything below is the main loop's only.
    ::espn::FlyGame game;  // the board's game at the last look
    int64_t epoch{0};      // the time then, 0 with no clock
    uint32_t want{0};      // the stadium to hold now (fly_wanted)
    bool up{false};        // the flyover has the screen
    bool shown{false};     // and its picture is on it (stadium_up in the state)
    uint32_t stated{0};    // held and up as /gameday/state last said them
    bool busy{false};      // a held button, the FCC information, setup, the Wi-Fi screen or a Score banner has it
    bool ask{false};       // a Score banner just went up: ask the pages now, not at the next half second
    uint32_t look_ms{0}, asked_ms{0}, frame_ms{0}, px_tried_ms{0};
    // The game the camera has flown in for, so it flies in once a game: the
    // board coming back to it finds the camera already there.
    uint32_t flown_venue{0};
    int64_t flown_kick{0};
    uint32_t start_ms{0};  // when the fly-in began
    ::espn::F1Frame frame;  // too big for the loop task's stack
    ::espn::FlyWork *work{nullptr};
    lv_obj_t *box{nullptr}, *canvas{nullptr};
    uint16_t *px{nullptr};
  };
  FlyScreen &fly_{psram_object<FlyScreen>()};
  void fly_tick_();
  void fly_draw_(uint32_t now);
  void fly_down_();
  void start_fly_job_();
  void run_fly_job_();
  void apply_fly_job_();
  void fly_failed_();
  void load_keep_();
  void save_keep_();
  void keep_found_set_(const ::espn::KeepFound &f);  // and into RTC memory, for a restart during the game
  void keep_changed_();
  void handle_keep_(AsyncWebServerRequest *request);
  void keep_start_remote_();
  void keep_end_();
  void keep_tick_();
  void keep_draw_(const ::espn::KeepGame &g, const ::espn::KeepRun &r, uint32_t now, bool changed);
  void keep_down_();
  void keep_show_end_();
  // The favorites as fav_refs_all_() gives them, on the stack: the set
  // request path keeps them without a heap allocation.
  using FavRefs = std::array<::espn::TeamRef, FAV_MAX>;
  FavRefs fav_refs_fixed_() const;
  // walk=1 or walk=0, the rest of the request, and the favorites before it.
  void walk_set_(const std::vector<::espn::SetOp> &ops, const FavRefs &before);
  // The row from the favorites; with before, the team the change added or took off.
  void walk_row_build_(const FavRefs *before);
  // Where's home's offer from offer=: the teams the panel knows, in order.
  void walk_offer_set_(const std::vector<::espn::TeamRef> &teams);
  // The offer off once the screen has left Where's home without adding it
  // (walk.h walk_offer_stays), after each setup post and each loop.
  void walk_offer_drop_();
  void walk_loop_();
  // The soonest game ahead of a team in the row into walk_ (next, kick, opp).
  void walk_next_();
  // Whether Between games is Nothing, dark until a game, and it is between
  // games now: You're all set then ends with the panel going dark.
  bool walk_dark_end_();
  // A Celebrations tap's sample into walk_.plan, and how long it lasts.
  uint32_t walk_sample_();
  // Where's home is on the setup screen: the forecast is read for it with the
  // Weather card off, and a read or lookup that lands redraws it.
  void walk_home_draw_(bool wide, int32_t W, const lv_font_t *small, const lv_font_t *f12, const lv_font_t *mid,
                       image::Image *blank);
  bool walk_home_up_() const {
    return ::espn::walk_shown(this->walk_.walk) && this->walk_.walk.view == ::espn::WalkView::HOME;
  }
  // A favorite's color as the panel last read it (its game, else its
  // schedule), 0 when it hasn't read one: what a score of theirs plays in.
  uint32_t fav_color_(uint8_t league, uint32_t id) const;
  void play_plan_(const ::espn::CelebPlan &plan);  // a celebration over the board as it is
  // The Top 25 card: football's poll and basketball's (rankings.h slots),
  // each read once a day while the panel follows that league.
  ::espn::Poll top25_[2];
  uint32_t top25_read_ms_[2]{};  // millis() of the last good read, 0 = none
  uint32_t top25_fail_ms_[2]{};  // millis() of the last failed read, 0 = none since
  bool top25_read_due_{false};
  uint8_t top25_read_slot_{0};
  int top25_slot_{-1};  // the poll up now, or the last one shown
  uint32_t top25_page_{0};
  uint32_t top25_pages_{0};
  uint32_t top25_cols_{1};
  bool top25_shown_{false};
  uint32_t top25_since_ms_{0};  // when the page went up, or the card last came down
  uint32_t top25_tick_ms_{0};
  std::string top25_head_, top25_col_[2], top25_rank_[2];
  uint8_t top25_slots_() const;  // bit per slot: the college leagues the panel follows
  void top25_tick_();
  void top25_show_();
  void top25_hide_();
  // The golf card: one leaderboard per tour (golf.h slots), read while the
  // panel follows a golfer in that tour or the leaderboards setting picks
  // it. The boards and the card's turns live in PSRAM, made when a tour is
  // first on and freed once none is, so a panel without golf keeps none.
  struct GolfCard {
    ::espn::GolfBoard board[::espn::kGolfSlots];
    uint32_t read_ms[::espn::kGolfSlots]{};    // millis() of the last good read, 0 = none
    uint32_t fail_ms[::espn::kGolfSlots]{};    // millis() of the last failed read, 0 = none since
    uint8_t read_slot{0};
    int slot{-1};  // the tour up now, or the last one shown
    uint32_t step{0};  // golf.h golf_card_steps: the third row's turns
    uint32_t steps{0};
    bool shown{false};
    uint32_t since_ms{0};  // when the step went up, or the card last came down
    char head[::espn::kGolfHead]{};  // "PGA R2" for the log; "" while the card is down
    // The picture's rows this turn, and each tour's top three as its last
    // turn left them (of the event last_event), to move from.
    ::espn::GolfCardTurn turn;
    ::espn::GolfCardRow last[::espn::kGolfSlots][::espn::kGolfCardLines];
    uint32_t last_event[::espn::kGolfSlots]{};
    uint32_t turn_ms{0};   // millis() when the turn began
    uint32_t frame_ms{0};  // millis() of the last frame
    // The picture: a canvas in gd_golf_card's box and its W x 64 buffer in
    // PSRAM, made at the first turn and kept (the width is set at
    // start-up). Main loop only.
    lv_obj_t *canvas{nullptr};
    uint16_t *px{nullptr};
    int16_t px_w{0};
    ::espn::FrameRows rows;
  };
  GolfCard *golf_{nullptr};
  GolfCard &golf_card_();
  void golf_free_();
  bool golf_read_due_{false};
  // The last tour read was stopped (golf_read_stop, or a board change made the
  // job moot): either way the next one runs to its end. Main loop only.
  bool golf_cut_{false};
  // A tour read's answer is arriving. Written by the fetch task
  // (run_golf_job_), cleared by the main loop when it starts the job; the
  // main loop reads it to stop the read only then (golf_read_stop).
  std::atomic<bool> golf_body_{false};
  bool golf_stop_decided_{false};  // golf_read_stop has decided for the tour read running. Main loop only.
  bool golf_wide_{false};
  uint32_t golf_tick_ms_{0};
  uint8_t golf_slots_() const;  // bit per slot: the tours with a followed golfer
  bool golf_shown_() const { return this->golf_ != nullptr && this->golf_->shown; }
  // The Champions card (champ_card.h, champ_card.cpp): the last title game's
  // winner, in PSRAM from its final until two days after its kickoff. Main
  // loop only; the road there is read into the job and copied over.
  struct ChampCard {
    ::espn::Champ c;
    char logo[1 + ::espn::kChampGames][96]{};  // the winner's address, then each game's opponent's
    bool shown{false};
    bool read_due{false};
    uint32_t found_ms{0};
    uint32_t tick_ms{0};
    uint32_t turn_ms{0}, up_ms{0};  // when the turn began, and how long it is
    uint32_t since_ms{0};           // when the last turn ended, 0 before the first
    uint32_t frame_ms{0};
    uint32_t fail_ms{0};  // the last road read that failed, 0 for none
    lv_obj_t *canvas{nullptr};
    uint16_t *px{nullptr};
    int16_t w{0}, h{0};
    ::espn::FrameRows rows;
  };
  ChampCard *champ_{nullptr};
  void champ_note_(const GameSnapshot &g);
  bool champ_wanted_() const;
  bool champ_shown_() const { return this->champ_ != nullptr && this->champ_->shown; }
  void champ_tick_();
  void champ_hide_();
  void champ_free_();
  void champ_frame_();
  void start_champ_job_();
  void run_champ_job_();  // gameday.cpp, on the fetch task
  void apply_champ_job_();
  // The Top 25, golf or Champions card is up: no other card takes its turn
  // over it.
  bool list_card_up_() const { return this->top25_shown_ || this->golf_shown_() || this->champ_shown_(); }
  void golf_tick_();
  void golf_show_();
  void golf_hide_();
  void golf_card_frame_();
  bool golf_card_room_();
  void golf_card_free_();
  // The news card (news.h): the last read's headlines, one per line (PSRAM),
  // where they came from, and the card's turns. It and the message card take
  // turns with the board, never both up at once.
  PsString news_list_;
  uint32_t news_n_{0};
  ::espn::NewsSource news_src_;
  std::string news_src_head_;  // "DAL NEWS" for the headlines on hand
  uint32_t news_list_ms_{0};   // millis() of the read, 0 = none
  uint32_t news_fail_ms_{0};   // millis() of the last failed read, 0 = none since
  uint32_t news_reads_{0};     // reads started: which source the next one takes
  uint32_t news_pos_{0};       // the headline the next turn shows
  bool news_read_due_{false};
  std::string news_card_, news_head_;
  bool news_shown_{false};
  uint32_t news_since_ms_{0};  // when the card last went up or down
  uint32_t news_tick_ms_{0};
  uint32_t news_roll_ms_{0};
  // The sources the panel follows now: Favorite teams' teams in the playlist
  // playing, else the leagues the Live games scan reads.
  std::vector<::espn::NewsSource> news_sources_() const;
  void news_tick_();
  void news_show_(const std::string &headline);
  void news_reset_();
  // The schedule and season recap cards (season.h): each team's last season
  // read (PSRAM), and the cards' one turn, which walks the teams.
  struct SeasonEntry {
    League league{League::NFL};
    uint32_t id{0};
    bool off{false};      // read between seasons (a soccer team's results, not its fixtures)
    uint32_t read_ms{0};  // millis() of the last good read, 0 = none
    uint32_t fail_ms{0};  // millis() of the last failed read, 0 = none since
    uint16_t reads{0};    // good reads since boot, for the log
    ::espn::SeasonRead read;
  };
  std::vector<SeasonEntry, PsramAllocator<SeasonEntry>> season_;
  // A team the cards follow now: Favorite teams' teams in the playlist
  // playing, MLB's aside (season_cards), and whether each is between seasons.
  struct SeasonTeam {
    const ::espn::Team *team;
    bool off_season;
    std::string record;  // the team read's, for a schedule of the playoffs alone
  };
  std::vector<SeasonTeam> season_teams_() const;
  bool season_any_() const;  // season_teams_() has one, without building the list
  SeasonEntry *season_entry_(League league, uint32_t id, bool add = false);
  uint32_t season_pos_{0};  // the team the next turn starts from
  bool season_read_due_{false};
  League season_read_league_{League::NFL};
  uint32_t season_read_id_{0};
  bool season_read_results_{false};
  bool season_read_off_{false};
  std::string season_head_, season_body_;
  bool season_shown_{false};
  uint32_t season_since_ms_{0};  // when the card last went up or down
  uint32_t season_tick_ms_{0};
  uint32_t season_roll_ms_{0};
  void season_tick_();
  void season_show_(const std::string &head, const std::string &body);
  // The picture card (picture.h, picture_card.h): the owner's pictures,
  // shown in turn between games like the news card.
  PictureCard pictures_;
  int pic_last_{-1};           // the slot shown last, so the next turn shows the next one
  bool pic_shown_{false};
  uint32_t pic_since_ms_{0};   // when the card last went up or down
  uint32_t pic_tick_ms_{0};
  void picture_tick_();
  void picture_show_(int slot);
  void handle_picture_(AsyncWebServerRequest *request);
  PsString picture_body_;  // an upload's body, gathered by handleBody
  // The media library (media_lib.h, media_store.h, media_http.cpp): the
  // owner's pictures in the storage area's media folder, on a board whose
  // flash map has one. Made in PSRAM at setup when the area is there, else
  // null; it has its own lock.
#ifdef USE_STORAGE_AREA
  MediaStore *media_{nullptr};
  // The library on the board (media_card.cpp): the picture card's turns
  // between games, and Show now on LVGL's top layer over any page. Made in
  // PSRAM with media_; main loop only.
  struct LibView;
  LibView *lib_view_{nullptr};
  void library_start_();          // makes lib_view_, once the store is ready
  bool library_playing_() const;  // the library, not the four slots, has the picture card
  void library_tick_();
  bool library_show_(const ::espn::LibItem &it);  // the picture card: starts reading its file
  void library_show_in_();                        // the card's file is in: puts it up
  void library_hide_();
  void library_won_(const std::string &event_id, bool seen);  // the owner's team won: After your team wins
  // Show now, or a row of the rotation: starts reading its file. False when
  // nothing is on its way: the picture is gone, or its file didn't start to load.
  bool library_now_(uint32_t id, bool rot = false);
  bool library_now_in_();           // Show now's file is in: puts it up
  void library_load_tick_();        // a piece of the file loading, each loop pass
  size_t library_load_held_() const;  // web server task: the block that load holds
  // Show now's picture: written by the web server task (media_http.cpp),
  // taken by the main loop (library_tick_) with exchange, so the last tap
  // wins and taps before the loop takes one make one load. 0 when none waits.
  std::atomic<uint32_t> now_want_{0};
  void library_now_up_(const ::espn::LibItem &it, uint32_t since_ms, bool rot);
  bool library_reload_(int slot, const ::espn::LibItem &it);  // a picture Show now took down
  void library_now_end_(bool tell = true);  // tell: fire "show_now_done" for pages/effects.yaml
  // A library picture as a row of the rotation (rotation_screen.cpp)
  int library_rot_has_(uint32_t id) const;
  bool library_rot_up_(uint32_t id) const;
  bool library_rot_loading_(uint32_t id) const;
  bool library_tapped_() const;  // one somebody tapped Show now on has the screen, or will
  void library_untap_();
  void library_rot_only_(uint32_t id);  // drops a row's load that isn't this picture's
  void library_rot_back_();
  void library_rot_end_();
#endif
  void library_setup_();
  void handle_library_(AsyncWebServerRequest *request);
  void library_body_(const uint8_t *data, size_t len, size_t index, size_t total);
  // The preview mode (preview.h, POST /gameday/preview). handleBody fills
  // preview_in_ on the web server task; handleRequest checks it and hands it
  // over in preview_next_ under preview_mutex_; the main loop takes it into
  // preview_now_ (main loop only) and plays it. preview_end_ms_ is written by
  // the main loop and read by the web server task for the state's "preview",
  // 0 while none plays. preview_dark_ is the main loop's screen_dark(), read
  // by the web server task to refuse a preview nobody would see.
  ::espn::PreviewBody preview_in_;
#ifdef USE_LVGL
  // GET /gameday/screen: the screen as drawn, for the device page and the apps.
  ScreenMirror mirror_;
#endif
  std::mutex preview_mutex_;
  ::espn::PreviewBody preview_next_;
  ::espn::GdpvInfo preview_next_info_;
  int preview_next_secs_{0};
  ::espn::PreviewBody preview_now_;
  ::espn::GdpvInfo preview_info_;
  uint32_t preview_start_ms_{0};
  uint32_t preview_dark_ms_{0};
  uint16_t preview_frame_{0};
  std::atomic<uint32_t> preview_end_ms_{0};
  std::atomic<bool> preview_dark_{false};
  void handle_preview_(AsyncWebServerRequest *request, bool stop);
  void preview_take_();
  void preview_stop_(const char *why);
  void preview_tick_();
  const char *board_{""};
  // The panel's nickname ("Living room"), shown by the device page and the
  // apps. The hostname, Wi-Fi hotspot and Home Assistant name stay as they are.
  struct PrefsNick {
    char text[::espn::kNickMax + 1];
  } __attribute__((packed));
  static_assert(sizeof(PrefsNick) == 33,
                "PrefsNick is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject nick_pref_;
  std::string nick_;
  void load_nick_();
  void set_nick_(const std::string &nick);
  ::espn::HeatGuard heat_;
  ::espn::PowerLog power_log_{};
  ::espn::PowerDip power_dip_;
  ESPPreferenceObject power_pref_;
  bool power_loaded_{false};
  bool power_dipped_{false};   // this start was a brownout: the plug shows
  bool power_settled_{false};  // ran kPowerSettledMs without a brownout
  // Wi-Fi history (wifi_history.h): sampled and fed link changes on the main
  // loop, read as the "wifi" object of GET /gameday/state on the HTTP task.
  void wifi_tick_();
  void wifi_json_(PsString &out);
  // Seconds since the weather and plane reads, and the flights wait left,
  // worked out per request because the cached state document goes stale
  void ages_json_(PsString &out) const;
  ::espn::WifiHistory wifi_hist_;
  std::mutex wifi_mutex_;
  uint32_t wifi_sample_ms_{0};
  bool wifi_up_{false};  // under wifi_mutex_, as is wifi_rssi_
  int8_t wifi_rssi_{0};  // the last sample
  uint32_t wifi_reason_seen_{0};  // wifi_reason_seq when the link last came up
  std::mutex state_mutex_;
  // GET /gameday/state, in PSRAM like each request's copy of it: with 16
  // favorites it is 6 KB or more, and a copy in internal RAM grown for the
  // health numbers needed a block twice that while the favorites were read.
  PsString state_json_{"{}"};
  // What a backup keeps during a schedule's hours (playlists.h sched_backup),
  // built with state_json_ and stored beside it under state_mutex_, so an
  // export never pairs one moment's document with another's number.
  uint32_t sched_backup_{0};
  // Live games' picks for a backup, stored under state_mutex_: the web
  // server's task can't read the 64 bits of leagues_.live in one go.
  ::espn::LeagueMask live_backup_{0};
  // The large plain data below lives in PSRAM (psram_object): read once
  // per update, it has no need of the internal RAM Wi-Fi and TLS run on.
  UpdateFields &last_fields_{psram_object<UpdateFields>()};
  web_server_base::WebServerBase *base_{nullptr};
  panel_layout::PanelLayout *panels_{nullptr};
  light::LightState *display_{nullptr};
  number::Number *scroll_number_{nullptr};
  // An import's body as it arrives (HTTP task only), freed once handled.
  PsString settings_body_;
  std::vector<std::function<void(std::string)>> action_callbacks_;
  Splash last_splash_;  // for the page: the splash goes out once per emit
  static constexpr uint8_t FLAG_CLOCK = 1;
  static constexpr uint8_t FLAG_DOWN = 2;
  static constexpr uint8_t FLAG_PLAY = 4;
  static constexpr uint8_t FLAG_ODDS = 8;
  static constexpr uint8_t FLAG_OPP = 16;
  static constexpr uint8_t FLAG_TZMANUAL = 32;  // timezone was picked by hand; page must not override
  static constexpr uint8_t FLAG_SETUP = 64;     // a team, mode or favorite has been picked at least once
  // Was the boot address's "off". Kept in step with PrefsBoot for older
  // firmware after a rollback; nothing here reads it.
  static constexpr uint8_t FLAG_NOBOOTADDR = 128;
  static constexpr uint8_t FLAGS_DEFAULT = FLAG_DOWN | FLAG_PLAY | FLAG_ODDS | FLAG_OPP;

  // old_league and old_team_id were My team's team. Nothing reads them; they
  // stay so the blob keeps its size and the timezone and flags still load.
  struct Prefs {
    uint8_t old_league;
    uint32_t old_team_id;
    uint8_t tz_index;  // a position in kTimezones, which only ever grows at the end (timezones.h)
    uint8_t flags;
  } __attribute__((packed));
  static_assert(sizeof(Prefs) == 7,
                "Prefs is saved: a new size needs a new preference key or a migration, not a new number");
  // Kept separate so adding fields never invalidates the original blob.
  struct Prefs2 {
    uint8_t mode;
    uint8_t rotate_minutes;
  } __attribute__((packed));
  static_assert(sizeof(Prefs2) == 2,
                "Prefs2 is saved: a new size needs a new preference key or a migration, not a new number");
  struct Prefs3 {
    uint8_t fav_league[4];
    uint32_t fav_id[4];  // 0 = slot empty
  } __attribute__((packed));
  static_assert(sizeof(Prefs3) == 20,
                "Prefs3 is saved: a new size needs a new preference key or a migration, not a new number");
  struct Prefs4 {
    uint8_t lockon_minutes;
    uint16_t release_seconds;
    uint8_t collide;  // 0 = stick with the higher slot, 1 = alternate on the rotate timer
  } __attribute__((packed));
  static_assert(sizeof(Prefs4) == 4,
                "Prefs4 is saved: a new size needs a new preference key or a migration, not a new number");
  // The address at boot (pages/boot.yaml), its own blob because Prefs::flags
  // is full. Off by default: the old switch saved only "off"
  // (FLAG_NOBOOTADDR), so a panel that never touched it can't be told from
  // one switched back on, and both start off here.
  struct PrefsBoot {
    uint8_t addr;  // 1 = show the address for 8 s on a new join
    uint8_t spare[3];
  } __attribute__((packed));
  static_assert(sizeof(PrefsBoot) == 4,
                "PrefsBoot is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject pref_boot_;
  PrefsBoot prefs_boot_{};
  struct Prefs6 {
    uint8_t auto_update;  // 1 = install new releases on its own
    int32_t tried_day;    // espn::auto_update_day() of the last install try, 0 = never
  } __attribute__((packed));
  static_assert(sizeof(Prefs6) == 5,
                "Prefs6 is saved: a new size needs a new preference key or a migration, not a new number");
  // Favorites 5-16 (1-4 stay in Prefs3, so older panels keep theirs) and the
  // settings that came with the longer list.
  // Its size is fixed: a blob that changes size fails to load and resets every
  // setting in it. More favorites would need a new blob, not a bigger one.
  static constexpr uint8_t PREFS7_FAVS = 12;
  static_assert(FAV_MAX == 4 + PREFS7_FAVS, "Prefs7 holds favorites 5-16; grow the list with a new blob");
  struct Prefs7 {
    uint8_t fav_league[PREFS7_FAVS];
    uint32_t fav_id[PREFS7_FAVS];  // 0 = empty
    uint8_t flags;                 // FAV7_*
    uint16_t live_mask;            // LeaguePrefs live for firmware before it: leagues 0 to 15
  } __attribute__((packed));
  static_assert(sizeof(Prefs7) == 63,
                "Prefs7 is saved: a new size needs a new preference key or a migration, not a new number");
  static constexpr uint8_t FAV7_TODAY = 1;  // idle playlist shows only today's games
  static constexpr uint8_t FAV7_JUMP = 2;   // Jump to the action
  // The score banner is on by default, and a saved spare bit is 0: set means off.
  static constexpr uint8_t FAV7_NO_BANNER = 4;
  static constexpr uint8_t FAV7_TAKEOVER = 8;  // Live games: Favorites take over
  void set_fav7_(uint8_t f, bool set);
  // The ticker's situation line per sport. Football's stays FLAG_DOWN in
  // Prefs; Prefs::flags is full. The spare bits are for later settings,
  // since a blob that changes size fails to load and resets.
  struct Prefs8 {
    uint8_t ticker;  // TICK8_*
    uint8_t live;    // Pick the best game, best_game.h kLiveRandom and kLiveBest
    uint8_t celeb;   // byte 2, celebrate.h celeb_level_from_stored: 0 is Full, so a saved spare byte stays Full
    uint8_t viz;     // byte 3, VIZ8_*: set bits turn a picture off, so a saved spare byte is 0
  } __attribute__((packed));
  static_assert(sizeof(Prefs8) == 4,
                "Prefs8 is saved: a new size needs a new preference key or a migration, not a new number");
  static_assert(offsetof(Prefs8, viz) == 3, "the pictures' bits live in Prefs8's last byte");
  static constexpr uint8_t VIZ8_NOFIELD = 1;   // football's field strip off
  static constexpr uint8_t VIZ8_NOWIN = 2;     // the win chance line off (was the win bar's)
  // 4 was the score margin chart's, now gone; a panel may still have it set.
  static constexpr uint8_t VIZ8_NOBIGPLAYS = 8;  // the big plays' shows off (a celebration, not a picture)
  // Bits 4 and 5: Team records during games, a RecordsLive (records.h).
  static constexpr uint8_t VIZ8_RECORDS_SHIFT = 4;
  static constexpr uint8_t VIZ8_RECORDS = 0x30;
  void set_viz8_(uint8_t f, bool set);
  void store_viz8_(uint8_t next);
  static constexpr uint8_t TICK8_COUNT = 1;  // baseball count, outs, pitcher and batter
  static constexpr uint8_t TICK8_MATCH = 2;  // soccer goals, cards, possession and shots
  // Season leaders before the start, on by default: set means off.
  static constexpr uint8_t TICK8_NOLEADERS = 4;
  static constexpr uint8_t TICK8_SCORES = 8;  // other games' scores on the ticker, off by default
  static constexpr uint8_t TICK8_CATCHUP = 16;  // What did I miss, off by default
  // 3D stadium flyover and its Before kickoff, on by default: set means off.
  static constexpr uint8_t TICK8_NOFLY = 32;
  static constexpr uint8_t TICK8_NOFLYKICK = 64;
  void set_ticker8_(uint8_t f, bool on);
  // The countdown card's settings (countdown.h), in their own blob. A panel
  // without it has the next game's countdown on and no custom one.
  struct CountdownPrefs {
    uint8_t off;  // 1 = no countdown to the next game
    uint32_t ymd;  // the custom countdown's day, 0 = none
    char name[::espn::kCountdownNameMax + 1];
    // Between-games cards the owner turned off, a bit each (cards.h,
    // card_bit), so a saved 0 is every card on. Was spare.
    uint16_t cards_off;
    // 1 = the news card on (news.h), off by default unlike the cards above.
    // Was spare, so older firmware has it off. The blob has no spare left.
    uint8_t news;
  } __attribute__((packed));
  static_assert(sizeof(CountdownPrefs) == 29,
                "CountdownPrefs is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject countdown_pref_;
  CountdownPrefs countdown_{};
  void save_countdown_();
  // The weather card's settings (weather.h), in their own blob: the town as
  // typed, the place the geocoder found and its coordinates, the switch. The
  // forecast itself is read again at boot. Fixed size, like the night blob.
  // unit and country took the blob's spare bytes, zero in a blob saved
  // before them: auto, and no country (the time zone decides).
  struct PrefsWx {
    char town[::espn::kTownMax + 1];
    char place[::espn::kPlaceMax + 1];
    float lat, lon;
    uint8_t on;
    uint8_t unit;        // ::espn::kWxUnit*
    char country[2];     // the place's, "US", from the lookup; zeros for none
  } __attribute__((packed));
  static_assert(sizeof(PrefsWx) == 94,
                "PrefsWx is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject wx_pref_;
  PrefsWx wx_{};
  // The Weather page's own settings. PrefsWx has no spare byte left, so they
  // have their own blob; a panel without one has zeros, the line in turns
  // and the look the default.
  struct PrefsWxPage {
    uint8_t line;  // ::espn::WxHold
    uint8_t look;  // the wxlook pick plus one, 0 never picked (::espn::wx_look_from_stored)
    uint8_t turn;  // taking turns, the look the page comes up in (::espn::wx_look_now)
    // Who set the town: kTownBy*. 0 in a blob saved before it, where a town
    // there, or an empty one in a saved weather blob, is the owner's.
    uint8_t town_by;
  } __attribute__((packed));
  static_assert(sizeof(PrefsWxPage) == 4,
                "PrefsWxPage is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject wx_page_pref_;
  PrefsWxPage wx_page_{};
  // The owner's own weather source and its key, in their own blob: PrefsWx is
  // full. A panel without one has zeros, the usual sources. Each source keeps
  // a key of its own, so none is ever sent to another service.
  struct PrefsWxSrc {
    uint8_t src;  // ::espn::WxSrc
    uint8_t spare[3];
    char keys[2][::espn::kFlTextMax + 1];  // by source, from kWxSrcPirate; never sent back
    // The picked source's; nullptr with the usual ones.
    char *key() { return this->src == 0 ? nullptr : this->keys[this->src - 1]; }
    bool has_key() const { return this->src != 0 && this->keys[this->src - 1][0] != '\0'; }
  } __attribute__((packed));
  static_assert(sizeof(PrefsWxSrc) == 132,
                "PrefsWxSrc is saved: a new size needs a new preference key or a migration, not a new number");
  static_assert(::espn::kWxSrcs - 1 <= 2, "a key for each source");
  struct WxOwn {
    PrefsWxSrc saved{};
    ESPPreferenceObject pref;
    ::espn::WxOwnReads reads;
  };
  WxOwn &wx_own_{psram_object<WxOwn>()};  // main loop only
  void load_wx_src_();
  void set_wx_src_(const PrefsWxSrc &p);
  // The next forecast read is the owner's source's: picked, with a key, and
  // not waiting after a failed read.
  bool wx_own_ready_() const { return this->wx_own_.saved.has_key() && this->wx_own_.reads.ready(millis()); }
  void wx_own_failed_(int status, uint32_t retry_after_ms, uint32_t now);
  void load_wx_();
  void save_wx_();
  bool wx_place_known_() const { return this->wx_.place[0] != '\0'; }
  static constexpr uint8_t kTownByOwner = 2;  // typed, cleared, or the guess said yes to
  static constexpr uint8_t kTownByGuess = 1;  // from the panel's internet address, not yet said yes to
  static_assert(kTownByOwner == 2 && kTownByGuess == 1, "weather.h town_guess_at_boot reads the same numbers");
  // A panel nobody gave a town looks its internet address up once a boot
  // (weather.h where_url), so Weather and Flights have a place from the start.
  bool wx_where_due_{false};
  uint8_t wx_where_tries_{0};  // this boot's; three failed and it waits for the next
  bool town_guessed_() const { return this->wx_page_.town_by == kTownByGuess && this->wx_.town[0] != '\0'; }
  void apply_where_job_();
  ::espn::WxForecast &wx_forecast_{psram_object<::espn::WxForecast>()};  // main loop only, in PSRAM
  bool wx_lookup_due_{false};       // a town waits for its lookup
  int wx_lookup_status_{-1};  // the last lookup's HTTP status, 0 no answer, -1 waiting or none yet
  int wx_status_{-1};         // the last forecast read's status, 0 no answer, -1 none yet
  // millis() of the last good forecast read, 0 = none this boot. Written by
  // the main loop; the web server task reads it for the ages (ages_json_).
  uint32_t wx_read_ms_{0};
  bool wx_reread_{false};     // read the forecast again now: a new day, or a new time zone
  // Written by the main loop; the web server task reads both for the ages
  // (ages_json_, wx_wait_s_).
  uint32_t wx_fail_ms_{0};    // millis() of the last failed read or lookup, 0 = none since
  uint32_t wx_backoff_ms_{0}; // the wait that failure started (poll_timing.h, the weather's own run)
  ::espn::Backoff wx_fail_;
  // A weather read no task could start for, and the wait before the next one of
  // any kind (0 = none). Apart from wx_fail_ms_, which says the weather
  // service didn't answer. Main loop only.
  uint32_t wx_unstarted_ms_{0};
  uint32_t wx_unstarted_wait_ms_{0};
  uint32_t wx_wait_s_() const;  // left on the weather's wait, 0 for none
  bool wx_fresh_() const;  // the forecast is new enough to show
  // A weather read or lookup failed at `at` (millis()): start the wait.
  // status is its HTTP status, 0 for no answer.
  void wx_failed_(uint32_t at, int status, uint32_t retry_after_ms);
  bool wx_due_() const;      // a lookup, a forecast read or a station read is due now
  bool wx_wanted_() const;   // something shows the town's forecast, and it may be read now
  bool wx_height_asked_{false};  // Open-Meteo answered for the town's height alone (weather_own.h)
  bool wx_height_due_() const {
    return ::espn::wx_height_due(this->wx_forecast_, this->fl_on_, this->fl_home_known_(), this->wx_height_asked_,
                                 this->wx_waiting_());
  }
  bool wx_shown_() const;    // the same, with the clock set or not
  bool wx_waiting_() const;  // a failed lookup or forecast read waits to try again
  bool wx_forecast_due_() const;
  // The weather stations' reports (weather_station.h), read between
  // forecasts for the weather now. Main loop only.
  ::espn::WxStationReads &wx_station_{psram_object<::espn::WxStationReads>()};
  bool wx_station_due_() const {
    return this->wx_forecast_.valid && this->wx_forecast_.own == 0 && this->wx_station_.due(millis());
  }
  ::espn::WxPressure &wx_pressure_{psram_object<::espn::WxPressure>()};
  // The forecast to show: with the nearest station's report as the weather
  // now, when there is a fresh one.
  ::espn::WxForecast wx_now_() const;
  // The job's read is for the town set now, not the one before.
  bool wx_job_current_() const { return this->job_.wx_lat == this->wx_.lat && this->job_.wx_lon == this->wx_.lon; }
  // And, for the owner's source, for the key set now.
  bool wx_own_job_current_() const {
    return this->wx_job_current_() && this->wx_own_.saved.has_key() &&
           this->job_.wx_own == this->wx_own_.saved.src &&
           strcmp(this->job_.wx_key, this->wx_own_.saved.key()) == 0;
  }
  void apply_station_job_();
  void wx_redraw_();  // the state document and whatever shows the weather
  // A new town's reads, which go between two live polls (wx_read_may_start):
  // its lookup, or the first forecast for the place it found.
  bool wx_new_town_due_() const {
    return this->wx_where_due_ || this->wx_lookup_due_ || (this->wx_place_known_() && this->wx_read_ms_ == 0);
  }
  bool wx_card_ready_() const;  // the card has a turn (weather.h)
  void start_wx_job_();
  bool wx_start_worker_();  // false when no task could start
  void run_wx_job_();
  void apply_wx_job_();
  // The National Weather Service's days for a town in the US (nws.h), on top
  // of Open-Meteo's. Read before it when both are due, so the card changes once.
  ::espn::NwsTown &nws_{psram_object<::espn::NwsTown>()};
  // nws_ is about the town set now, not the one before it.
  bool nws_here_() const { return this->nws_.lat == this->wx_.lat && this->nws_.lon == this->wx_.lon; }
  uint8_t nws_due_();  // 1 the location lookup, 2 the forecast, 0 nothing
  void start_nws_job_(uint8_t kind);
  void apply_nws_job_();
  void nws_failed_(int status, uint32_t retry_after_ms);
  void wx_use_nws_();  // the Weather Service's days onto wx_forecast_, while they are fresh
  void wx_fields_(UpdateFields &f);
  void wx_day_tick_();
  bool wx_fahrenheit_() const;
  std::string wx_country_() const;
  // The kickoff forecast (weather.h): the board's next game's, when ESPN's
  // event has none, for the hour of the kickoff at the
  // venue's city. The forecasts and venues read lately are kept (WxKicks, in
  // PSRAM, main loop only), so Favorite teams' cards don't each read again as
  // they turn. One backoff for all of them.
  static_assert(::espn::kWxKickCache >= FAV_MAX, "a kickoff forecast per favorite");
  ::espn::WxKicks &kicks_{psram_object<::espn::WxKicks>()};
  const ::espn::WxKicks::Slot *kick_slot_(const GameSnapshot &g) const {
    return this->kicks_.slot(g.event_id, g.kickoff_epoch, g.venue_place);
  }
  uint32_t kick_fail_ms_{0};   // millis() of the last failure, 0 = none since
  uint32_t kick_backoff_ms_{0};
  ::espn::Backoff kick_fail_;
  int kick_status_{-1};        // the last read's HTTP status, 0 no answer, -1 none yet
  uint8_t kick_due_();  // the Job's need_wx: 3, 4, 9 or 10 (WxKicks::due), 0 nothing due
  void start_kick_job_(uint8_t kind);
  void apply_kick_job_();
  // The board's forecast for the next game: f's kick_ fields and the
  // ticker's words in o.
  void kick_fields_(UpdateFields &f, ::espn::TickerOptions &o) const;
  // The ms until the next ESPN read is due, as far as the panel can tell: 0
  // when one is due now or could come at any moment (a live favorite, a
  // refresh asked for). A weather read starts only with kWxEspnGapMs of it.
  uint32_t espn_quiet_ms_() const;
  // The same for the ticker's day reads (score_strip.h), which also fit
  // between a live favorite's polls: espn_quiet_ms_() says 0 the whole game.
  uint32_t strip_quiet_ms_() const;
  // Favorite teams on Alternate: ms to the next flip, UINT32_MAX for none.
  uint32_t alt_flip_in_ms_() const;
  bool fav_turn_ending_() const;
  // The day read in flight was stopped for Alternate's flip (strip_stop), so
  // it waits kStripRetryMs. Main loop only: set in loop(), read when the job
  // is applied, cleared when a day read starts.
  bool strip_cut_switch_{false};
  std::atomic<uint64_t> wx_bytes_{0};
  std::atomic<uint32_t> wx_requests_{0};
  // The Flights page (flights.h, flights_page.h, pages/flights.yaml): its
  // settings in their own blob, fixed size with spare bytes like the wake's.
  struct PrefsFl {
    uint8_t rad;   // the distance step, 0 to kFlRadiusSteps - 1
    uint8_t face;  // kept and ignored: the way the owner's window faced, 0 any, 1 to 8 for N to NW
    char rx[::espn::kFlTextMax + 1];   // the owner's receiver, "" for none
    char key[::espn::kFlTextMax + 1];  // the owner's adsb.lol key, never sent back
    uint8_t look;  // the one look picked, 0 for more: what firmware from before fl_looks_ reads
    uint8_t rare;  // what rare planes do, a FlRareMode (flights.h): 0, an older blob's spare, On Flights
    uint8_t kind;  // which planes are rare, a FlRareKind: 0 Notable
    uint8_t empty;   // flempty, when the sky is empty: 0 look farther out, 1 the weather, 2 the clock
    uint8_t no_iss;  // fliss off: 1 leaves the Space Station out (0, on, is what older blobs hold)
    uint8_t every;   // flevery, minutes between reads of adsb.lol: 0, an older blob's spare, is the default
  } __attribute__((packed));
  static_assert(sizeof(PrefsFl) == 136,
                "PrefsFl is saved: a new size needs a new preference key or a migration, not a new number");
  // Which looks take turns, in a blob of its own: PrefsFl is full.
  struct PrefsFlLooks {
    uint8_t looks;  // a bit per ::espn::FlLook, at least one
    uint8_t side;   // flside, 0 to kFlSides - 1
    uint8_t spare[6];
  } __attribute__((packed));
  static_assert(sizeof(PrefsFlLooks) == 8,
                "PrefsFlLooks is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject fl_pref_, fl_looks_pref_;
  PrefsFl fl_{};
  PrefsFlLooks fl_looks_{};
  void load_fl_();
  void set_fl_(const PrefsFl &p);
  void set_fl_looks_(const PrefsFlLooks &p);
  bool fl_home_known_() const;    // home's height is the town's set now
  void keep_home_(int16_t elev_m);  // from the town's forecast
  int16_t fl_home_ft_() const { return this->fl_home_known_() ? ::espn::fl_home_ft(this->fl_data_.home.elev_m) : 0; }
  // Flights is up and needs the forecast: the owner picked the weather for
  // an empty sky, or the town's height isn't known yet.
  bool fl_wants_wx_() const { return this->fl_on_ && (this->fl_.empty == 1 || !this->fl_home_known_()); }
  // The Clock page's Ballpark sky is up with no forecast to take today's
  // sunrise and sunset from: one read gives it two days of them.
  bool clock_wants_wx_() const;
  // The town's height above sea level, from its forecast, for how high a
  // plane is in the owner's sky. Saved with the coordinates it is for, so a
  // new town's is not the old one's, and with the Weather card off one read
  // of the forecast is enough.
  struct PrefsHome {
    float lat, lon;
    int16_t elev_m;  // ::espn::kWxNoFact for not known
  } __attribute__((packed));
  static_assert(sizeof(PrefsHome) == 10,
                "PrefsHome is saved: a new size needs a new preference key or a migration, not a new number");
  // A route adsbdb answered, kept for kFlRouteHitMs (kFlRouteMissMs when it
  // knew none); call "" for an empty slot.
  struct FlRouteSlot {
    char call[9]{};
    uint32_t at_ms{0};
    ::espn::Route route;
  };
  struct RareView;  // a rare plane over the page (rare_take.cpp)
  // The last read's planes and the routes: in PSRAM, read only on the main loop.
  struct FlData {
    ::espn::Sky sky;
    FlRouteSlot routes[::espn::kFlRouteCache];
    uint8_t route_next{0};
    // The Space Station (flights_iss.h): the last two good reads, the
    // newest second, and when it came; the last try, and the wait after a
    // failure.
    ::espn::Iss iss[2];
    uint32_t iss_ms{0}, iss_try_ms{0};
    uint32_t iss_gap_ms{0};  // the wait for the next read, from where the last one put the station
    uint32_t iss_fail_ms{0}, iss_backoff_ms{0};
    ::espn::Backoff iss_fail;
    char card[8]{};      // the card's plane, by its address; "" for none
    uint32_t card_ms{0};  // when that plane took the card, for a rare one's banner (flights_rare.h)
    // Looking farther out (flempty 0): the last read found no plane within
    // the distance, so the reads go out to fl_far_km until one is.
    bool far{false};
    float read_far_km{0};  // how far out the read in sky went
    // Rare planes take the panel: made the first time that is on, null until then
    RareView *rare{nullptr};
    bool watch{false};       // reading for it with Flights down (rare_takes_(), with no hold)
    ::espn::RareHold hold{::espn::RareHold::NONE};  // why none does now (rare_hold_())
    uint64_t reads_ms{0};    // millis_64() when Flights or that last could read
    const lv_font_t *fonts[4]{};  // Spleen 8, 12, 16 and 32 (pages/flights.yaml)
    ESPPreferenceObject home_pref;
    PrefsHome home{0, 0, ::espn::kWxNoFact};
  };
  FlData &fl_data_{psram_object<FlData>()};
  bool fl_on_{false};      // the Flights page is up on a lit screen
  uint32_t fl_on_ms_{0};   // when it came up, for the card's and the list's turns
  uint64_t fl_down_ms_{0};  // millis_64() when it last went down, 0 before the first time
  uint32_t fl_tick_ms_{0};
  // The map of the owner's area (area_map_keep.h), read once there is Wi-Fi
  // and a town. area_map_load.cpp has the reads.
  ::espn::AreaKeep &area_{psram_object<::espn::AreaKeep>()};
  uint32_t area_tick_ms_{0};
  bool area_ready_{false};
  const ::espn::AreaMap *area_map_() const { return this->area_.map(); }  // nullptr while there is none
  void area_tick_();
  bool area_due_() const;
  void start_area_job_();
  void run_area_job_();
  void apply_area_job_();
  void area_failed_();
  // millis() of the last good read of the planes, 0 = none. Written by the
  // main loop, as fl_fail_ms_ and fl_backoff_ms_ are; the web server task
  // reads all three for the ages (ages_json_).
  uint32_t fl_read_ms_{0};
  uint32_t fl_rx_ms_{0};    // millis() of the last try of the receiver, 0 = none
  // millis_64() of the last try of adsb.lol, 0 = none. Kept while the page is
  // down, so coming back up doesn't read sooner than the time between reads.
  uint64_t fl_lol_at_{0};
  uint8_t fl_rx_fails_{0};  // the receiver's failed reads in a row
  ::espn::FlErr fl_err_{::espn::FlErr::NONE};  // the last read's
  uint32_t fl_fail_ms_{0};     // millis() of adsb.lol's last failure, 0 = none since it answered
  uint32_t fl_backoff_ms_{0};  // the wait that failure started
  ::espn::Backoff fl_fail_;
  uint32_t fl_route_ms_{0};       // millis() of the last route lookup, 0 = none
  uint32_t fl_route_fail_ms_{0};  // and of the last that failed, 0 = none since one answered
  uint32_t fl_route_backoff_ms_{0};
  ::espn::Backoff fl_route_fail_;
  std::atomic<uint64_t> fl_bytes_{0};
  void fl_new_home_();  // the town's place was just stored
  void fl_tick_();      // from loop(): whether the page is up, and its turn
  void rare_tick_();    // from fl_tick_(): a rare plane over the page, or down again
  void rare_draw_();
  ::espn::RareHold rare_hold_();  // why none may take over now
  bool rare_up_() const;
  // Rare planes is on Take the panel, and home is known.
  bool rare_takes_() const { return this->fl_.rare == (uint8_t) ::espn::FlRareMode::TAKE && this->wx_place_known_(); }
  uint8_t fl_due_();    // the Job's need_fl for a read due now, 0 for none
  void start_fl_job_(uint8_t kind);
  void run_fl_job_();
  void apply_fl_job_();
  bool fl_metric_() const { return !this->wx_fahrenheit_(); }
  float fl_radius_km_() const { return ::espn::fl_radius_km(this->fl_.rad, this->fl_metric_()); }
  // How far the reads go now: the distance, or farther while the sky is empty.
  float fl_read_km_() const {
    const bool far = this->fl_data_.far && (this->fl_on_ || !this->rare_takes_());
    return far ? ::espn::fl_far_km(this->fl_.rad, this->fl_metric_()) : this->fl_radius_km_();
  }
  // Where the Space Station is from home now, moved on from the last read;
  // up_deg -90 with none fresh, or fliss off.
  ::espn::IssLook fl_iss_now_(uint32_t now) const;
  void fl_radius_text_(char *out, size_t n) const;
  bool fl_receiver_() const { return this->fl_.rx[0] != '\0' && this->fl_rx_fails_ < ::espn::kFlReceiverFails; }
  uint32_t fl_wait_s_() const;  // left on adsb.lol's wait, 0 for none
  uint32_t fl_stale_ms_() const;  // how old a read may be and still be drawn (flights_page.h fl_stale_ms)
  int fl_card_index_() const;   // the card's plane in fl_data_.sky, -1 for none
  int fl_route_index_() const;  // the plane whose route is looked up (flights_empty.h fl_route_plane)
  const FlRouteSlot *fl_route_slot_(const char *call) const;  // a cached answer still good, or nullptr
  // The F1 page (racing.h, racing_page.h, pages/f1.yaml): its settings in
  // their own blob, fixed size with spare bytes like the Flights page's.
  struct PrefsF1 {
    uint8_t scenes;    // the scenes picked, a bit per ::espn::F1Scene, at least one
    uint8_t moments;   // 1: lights out, overtakes and the flag cut in
    char driver[4];    // the followed driver's code, "NOR"; "" for none
    uint8_t look;      // f1look, the look on a bigger screen during races (racing_settings.h); 0 turns
    uint8_t spare[9];
  } __attribute__((packed));
  static_assert(sizeof(PrefsF1) == 16,
                "PrefsF1 is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject f1_pref_;
  void load_f1_();
  void set_f1_(const PrefsF1 &p);
  // The weekend, the race the scenes draw, Director and what the page keeps
  // between frames: in PSRAM, read and written only on the main loop.
  struct F1Data {
    ::espn::F1Weekend week;
    ::espn::F1Race race;
    ::espn::F1Director dir;
    ::espn::F1PageState ps;
    // The saved settings and the read timers, here so a panel that never
    // shows F1 keeps them out of internal RAM
    PrefsF1 prefs{};
    bool on{false};          // the F1 page is up on a lit screen
    bool big{false};         // that screen is a bigger one (f1_big), known from its first frame
    bool every{false};       // and shows every car's gap (f1_reads_every_car), so a round reads them all
    uint32_t tick_ms{0};
    uint32_t week_ms{0};     // millis() of the last weekend read's start, 0 = none
    int64_t week_t{0};       // and its clock time, for the wait with the page down (f1_week_wait)
    uint32_t week_ok_ms{0};  // and of the last that worked
    uint32_t round_ms{0};    // millis() of the last round's start, 0 = none
    // and of the last whose order and status both read. Written by the main
    // loop; the web server task reads it for the ages (ages_json_).
    uint32_t round_ok_ms{0};
    // The driver whose statistics reply was cut off in the last round, read
    // last in the next (f1_pick_reads), 0 = none. Main loop only.
    uint32_t cut_id{0};
    // Each read's failures: the rounds' and the weekend read's own, so one
    // that works mid-session doesn't reset a failing round's wait, nor a
    // failing one hold the rounds back
    struct Fail {
      uint32_t ms{0};          // millis() of the last failure, 0 = none since one worked
      uint32_t backoff_ms{0};  // the wait that failure started
      ::espn::Backoff b;
      bool waiting(uint32_t now) const { return this->ms != 0 && now - this->ms < this->backoff_ms; }
    } fail, week_fail;
  };
  F1Data &f1_data_{psram_object<F1Data>()};
  std::atomic<uint64_t> f1_bytes_{0};
  // Each works on one series' data; which one is its weekend's `series`.
  void f1_tick_(F1Data &d, ::espn::SportUp page);  // from loop(): whether the page is up, and Director
#if RACING_BOARDS()
  // NASCAR and IndyCar on the same page as a board (racing_board.h,
  // racing_board.cpp): a race is an F1Data like F1's, with what the board adds.
  struct BoardData : F1Data {
    const ::espn::BoardSeries &series() const { return *static_cast<const ::espn::BoardSeries *>(this->week.series); }
    ::espn::BoardDriver driver;  // followed, saved
    ESPPreferenceObject driver_pref;
    uint32_t since_ms{0};  // board_since
    uint16_t top_lap{0};   // and the furthest lap read of this race
    ::espn::BoardPoints points;
    ::espn::RacingId points_race{0};  // the last race over when they were read
    uint32_t points_ms{0};   // millis() of the last points read's start, 0 = none
    uint32_t points_for{0};  // and the driver followed then
    Fail points_fail;
    ::espn::ShowState *show{nullptr};  // the scenes' own (racing_show.h), made the first time the page is up
    ::espn::BoardClock clock;          // and how long the page's turns have run
    bool moving{false};                // that frame was a scene's
  };
  static_assert(sizeof(::espn::BoardDriver) == 28,
                "BoardDriver is saved: a new size needs a new preference key or a migration, not a new number");
  struct Boards {
    BoardData of[::espn::kBoards];  // in kBoardSeries' order
  };
  Boards &boards_{psram_object<Boards>()};
  void load_boards_();
  void set_board_driver_(BoardData &d, const ::espn::BoardDriver &driver);
  bool board_follows_(const BoardData &d) const;  // the series is followed in this mode
  bool board_watch_(const BoardData &d);          // and its races are read with the page down
  const BoardData *board_on_() const;             // the one on the page, nullptr for none
  // board_turn's pick. golf: a round is on, which goes before a result (f1_wants).
  ::espn::SportUp board_up_next_(::espn::SportUp cur, int64_t tnow, bool golf);
  bool board_points_due_(const BoardData &d, int s) const;
  void apply_board_points_(BoardData &d);
  ::espn::F1Screen board_draw_(BoardData &d, ::espn::F1Frame &f);
  void board_state_(const BoardData &d, JsonDocument &doc) const;
  bool start_board_job_();
#endif
  uint8_t f1_due_(const F1Data &d);  // the Job's need_f1 for a read due now, 0 for none
  void start_f1_job_(F1Data &d, uint8_t kind);
  void run_f1_job_();
  void apply_f1_job_();
  int f1_session_(const F1Data &d) const;  // the session followed now (racing.h f1_active), -1 none
  int f1_follow_(const F1Data &d) const;   // the followed driver's index in the race, -1 none
  // The golf page (golf_page.h, pages/golf.yaml): the scenes picked in their
  // own blob, and while the page is up what its frames keep, in PSRAM. Its
  // boards are the golf card's (golf_), read for the page's tours too while
  // it is up.
  struct PrefsGolfPage {
    uint8_t scenes;  // a bit per ::espn::GolfScene, at least one
    uint8_t pinned;  // 1: Golf picked under Showing
    uint8_t moments_off;  // 1: the moments don't cut in. 0 (a spare byte before) is on
    uint8_t look;  // golflook, a ::espn::GolfPageLook. 0 (a spare byte before) is not picked
    uint8_t spare[4];
  } __attribute__((packed));
  static_assert(sizeof(PrefsGolfPage) == 8,
                "PrefsGolfPage is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject golf_page_pref_;
  void load_golf_page_();
  void set_golf_scenes_(uint8_t scenes);
  void set_golf_look_(uint8_t look);
  ::espn::GolfPageLook golf_look_() const;  // the look on this screen: the pick, or the size's
  void set_golf_moments_(bool on);
  void golf_find_moments_(uint8_t slot, ::espn::GolfBoard &read);
  struct GolfPage {
    ::espn::GolfPageState ps;
    PrefsGolfPage prefs{};
    bool on{false};  // the page is up on a lit screen
    bool state_due{false};  // the scene changed: the state is rebuilt from loop(), not the draw
    uint32_t tick_ms{0};
    uint32_t frame_ms{0};
    lv_obj_t *canvas{nullptr};
    bool big_tried{false};  // a screen bigger than the canvas asked for its own picture once
    // Each row's hash of the last frame, so only the rows that changed are
    // sent to the panel (frame_rows.h). Main loop only.
    ::espn::FrameRows rows;
    // The course map's painted holes, the screen's size in RGB565 (16 KB of
    // PSRAM at 128x64, 32 KB on a 256x64 or 128x128 screen), made the first
    // time the map shows and kept. Only the main loop's page drawing
    // touches it.
    uint16_t *map_bg{nullptr};
    // The hole cam's hole and green, the screen less its 8 px header in
    // RGB565 each (28 KB of PSRAM together at 128x64, 56 KB on a 256x64
    // screen, 60 KB on 128x128), made the first time the hole cam is picked
    // and kept. Main loop only.
    uint16_t *cam_hole_bg{nullptr};
    uint16_t *cam_green_bg{nullptr};
    // The golf moments (golf_moments.h): what each tour's last read looked
    // like, made on the first read with Moments on (3.2 KB each, PSRAM). Here
    // rather than on the component so they add no static RAM. Only the main
    // loop's apply_golf_job_ touches them.
    ::espn::golf::GolfMomentState *moment_state[::espn::kGolfSlots]{};
    ::espn::GolfMomentsSeen moment_seen[::espn::kGolfSlots]{};  // the last read each state learned from
  };
  GolfPage &golf_page_{psram_object<GolfPage>()};
  // The UFC page (ufc.h, ufc_page.h, pages/ufc.yaml): the card ESPN lists,
  // the bout on the board and what the page keeps between frames. All in
  // PSRAM, the saved pick and the read timers too, so the page adds no
  // static RAM but this reference. Read and written only on the main loop
  // (ok_ms is also read for the ages, below); the fetch task fills Job's
  // ufc_ fields, which apply_ufc_job_ copies in.
  struct PrefsUfc {
    uint8_t pinned;  // 1: UFC picked under Showing
    uint8_t spare[7];
  } __attribute__((packed));
  static_assert(sizeof(PrefsUfc) == 8,
                "PrefsUfc is saved: a new size needs a new preference key or a migration, not a new number");
  struct UfcData {
    // What the owner follows (ufc_settings.h), in its own blob, and the
    // fighters as the state document has them, made again when they change
    ::espn::UfcFollow follow{};
    ESPPreferenceObject follow_pref;
    char fighters[::espn::kUfcFightersText]{};
    ::espn::UfcCard card;
    ::espn::UfcBoutInfo info;  // the bout on the board's title and place, once read
    ::espn::UfcTape tape[2];   // red's and blue's, read on fight day (ufc_week.h)
    ::espn::UfcResult result;  // how a bout ended, the last one read
    ::espn::UfcSplash splash;  // and the last splash played
    ::espn::UfcMethods methods;  // how each bout read so far ended, for the side column
    PrefsUfc prefs{};
    ESPPreferenceObject pref;
    lv_obj_t *canvas{nullptr};
    bool big_tried{false};  // a screen-sized picture was asked for (ufc_canvas_)
    // Each row's hash of the last frame, so only the rows that changed are
    // sent to the panel (frame_rows.h). Main loop only.
    ::espn::FrameRows rows;
    bool on{false};  // the page is up on a lit screen
    uint32_t tick_ms{0};
    uint32_t frame_ms{0};
    uint32_t down_ms{0};  // millis() when the page last went down, 0 = never up (ufc_up_clears_fail)
    bool no_clock{false};  // the last read started before the clock was set
    uint32_t read_ms{0};  // millis() of the last read's start, 0 = none
    // and of the last that worked: the round clock counts from it. The web
    // server task reads it too, for /gameday/state's ages (ages_json_): one
    // aligned 32-bit word, so it reads whole, at worst one read old.
    uint32_t ok_ms{0};
    // A bout that just ended, kept on the board for ufc_hold_ms from held_ms
    uint32_t held{0};
    uint32_t held_ms{0};
    uint32_t shown{0};  // the bout on the board at the last read, to see one end
    ::espn::UfcMoment moment;  // the last knockdown or submission attempt, and the plays seen
    // The look last logged and its bout: 0 pictures on their way, 1 faces, 2 flags
    uint8_t look{0};
    uint32_t look_bout{0};
    F1Data::Fail fail;  // the wait after a failed read, as the F1 page's
    ::espn::UfcInfoWait info_wait;  // the bout details' and fighters' own wait after a refusal
    bool info_missed{false};  // the last read missed one of those or held them back (ufc_read_every)
    std::atomic<uint64_t> bytes{0};  // bytes read, for the fetch task's count
  };
  UfcData &ufc_{psram_object<UfcData>()};
  void load_ufc_();
  void ufc_tick_();   // from loop(): whether the page is up, and its frames
  // F1, Golf and UFC on the Scoreboard (sport_turn.h), in PSRAM: what the
  // Scoreboard has up of the three, and how to put a page up.
  struct SportPick {
    ::espn::SportTurn turn;
    ::espn::SportHeld held;  // what a press on the remote keeps off the screen. Main loop only.
    uint32_t tick_ms{0};
    bool golf_on{false};  // Golf was on at the last look (golf_stays)
    bool golf_mine{false};  // and kept a dimmed night bright (golf_brightens). Main loop only.
    uint8_t golf_held{0};      // tours whose round a press took down, left out of the page while another's is up
    bool after_moving{false};  // After the game is changing the page itself. Main loop only.
    void (*show)(uint8_t sport){nullptr};
    bool (*board_shown)(){nullptr};
    ::espn::PrefsLiveSports live{};  // the chips in Live games, saved
    ESPPreferenceObject live_pref;
    ::espn::SportsOn on;  // for After the game and Game-day wake (wake.h). Main loop only.
    ::espn::SportEvents seen;  // what the wake last saw due there. Main loop only.
    ::espn::WinTurns wins;  // the owner's team won under a sport's page or the games. Main loop only.
    // Two or four games on the board's turn (games_page.cpp). Main loop only.
    struct Games {
      ::espn::GamesFeed feed;
      ::espn::LiveList live;  // Live games: the games its last look found
      uint32_t live_ms{0};    // when, 0 for no look yet
      uint32_t look_ms{0};    // when a look for this list alone last started (games_look_due)
      bool own_first{false};  // one was given up on: the board's own read goes before the next
      std::array<::espn::Spot, ::espn::kTilesMax> spots;  // the frame being drawn
      bool page{false};       // its page is the one put up
      uint32_t frame_ms{0};
      uint32_t board_ms{0};   // when the board's read taken in was made
      F1Data::Fail refused;   // the wait after ESPN refused a read
    } games;
  };
  SportPick &sport_{psram_object<SportPick>()};
  void sport_tick_();          // from loop()
  void load_sport_();
  bool sport_lit_();           // the panel's screen is lit
  bool sport_look_();          // a sport is looked for: sport_board_, a page After the game put up, or dark with Wake on
  bool sport_board_();         // the Scoreboard is up on a lit screen and can put a sport up (guard_brightness isn't const)
  bool sport_up_(::espn::SportUp s) const;  // the Scoreboard has this one up now
  bool f1_watch_();      // a driver followed: the weekend is read with the page down
  bool ufc_watch_();     // a fighter followed: the card is read with the page down
  uint8_t golf_fav_slots_() const;  // the tours of the golfers followed
  uint8_t golf_watch_slots_();  // the tours read to find a round on (sport_up.cpp)
  bool sport_live_() const;    // Live games: the chips decide, not the followed driver, golfers and fighters
  bool sport_busy_(uint32_t now) const;  // the page up is playing something a switch waits for
  bool f1_follows_() const;    // F1 is followed in this mode
  bool ufc_follows_() const;   // UFC is followed in this mode
  bool ufc_chip_() const;      // by the Live games chip, so every bout counts
  void sport_press_(bool golf, uint8_t fav);  // the remote put the Scoreboard up for its button
  void sport_unhold_();        // a pick anywhere else: what the press held off can come back
  bool press_alone_();         // the pressed favorite's game has the board to itself
  void sport_put_(::espn::SportUp was);  // the page of what is up now, after `was`
  // fav_base_since_ and live_started_ms_ less the time a sport hid the board (turn_since)
  int64_t fav_turn_since_(int64_t now_epoch) const;
  uint32_t live_turn_since_(uint32_t now) const;
  ::espn::SportUp sport_page_() const;   // which page that is
  bool board_page_up_() const;  // the board's own page is up, where a celebration plays
  bool games_step_(uint32_t now);  // two or four games: which are up; true when the page goes up or down
  void games_list_(uint32_t now);
  void games_take_board_(uint32_t now);
  void games_took_(::espn::GamesRead &r, const GameSnapshot &g, uint32_t now, uint32_t age_ms = 0);
  void games_frame_();
  void start_games_job_(const ::espn::GamesRead &r);
  void run_games_job_();
  void apply_games_job_();
  uint8_t games_spots_() const;  // how many this screen shows, 1 for the board alone
  // What did I miss (catchup.h, catchup_page.cpp). Main loop only: the summary
  // is read into the job and copied over.
  struct CatchPage {
    ::espn::CatchWhen when;
    ::espn::CatchUp up;    // what is asked for, then what plays
    enum class Step : uint8_t { IDLE, READ, READING, PLAY } step{Step::IDLE};
    bool home{false};      // ours was the home side when it was read
    uint32_t board_ms{0};  // when the board's game last came from a read (Sync with my TV holds them back)
    uint32_t good_ms{0};   // board_ms of the read taken in
    uint32_t due_ms{0};    // when it was asked for, while step isn't IDLE
    uint32_t splash_ms{0};  // a celebration has the board until then, 0 for none
    uint32_t start_ms{0};  // when the replay began, 0 while none plays
    uint32_t frame_ms{0};
    char logo[2][160]{};
    lv_obj_t *canvas{nullptr};  // made for the replay, deleted after it
    uint16_t *px{nullptr};
    int16_t w{0}, h{0};
    ::espn::FrameRows rows;
  };
  CatchPage &catch_{psram_object<CatchPage>()};
  bool catchup_board_();
  ::espn::CatchLook catchup_look_() const;
  bool catchup_brief_() const;
  void catchup_tick_();
  void catchup_games_();
  void catchup_splash_(uint32_t ms);
  void catchup_stop_();
  void catchup_play_();
  bool catchup_canvas_();
  void catchup_frame_();
  void start_catchup_job_();
  void run_catchup_job_();  // gameday.cpp, on the fetch task
  void apply_catchup_job_();
  // The owner's place for a game, kTileNotFav for nobody's.
  int games_fav_(uint8_t league, uint32_t away_id, uint32_t home_id) const;
  // The UFC page's canvas at the size `fills` says: its own screen-sized
  // picture on a bigger screen. Null when there is none. Two or four games
  // are drawn into it too, since both are never up at once.
  lv_draw_buf_t *ufc_canvas_(bool fills);
  void ufc_send_(const lv_draw_buf_t *buf, int w, int h);
  void ufc_frame_();
  void ufc_pictures_(const ::espn::UfcBout &b, int face, int flag, ::espn::UfcPageIn &in);
  void ufc_picture_(const char *url, ::espn::UfcPic &out);
  bool ufc_due_();    // a read due now
  void start_ufc_job_();
  void run_ufc_job_();
  void apply_ufc_job_();
  void ufc_fail_(uint32_t now, bool refused, uint32_t retry_after_ms);
  uint32_t ufc_held_() const;  // the bout held on the board now, 0 for none
  bool ufc_busy_(uint32_t now) const;  // the page is playing a result or a knockdown
  int ufc_pick_() const;       // the bout on the board now (ufc_pick), -1 for none
  void set_ufc_follow_(const ::espn::UfcFollow &follow);
  void golf_page_tick_();             // from loop(): whether the page is up, and its frames
  void golf_page_frame_();
  uint8_t golf_page_slots_() const;   // the tours the page reads: the card's, or the PGA Tour's
  ::espn::GolfPagePick golf_page_pick_() const;  // the board or message the page puts up
  // Playlists (playlists.h): a name and a mask over the favorites each. Its
  // size is fixed for the same reason as Prefs7's.
  struct Prefs9 {
    uint8_t active;  // the playlist Favorite teams plays, 1..count; 0 = every favorite
    uint8_t count;
    uint16_t mask[::espn::kListMax];                       // bit i = favorite i
    char name[::espn::kListMax][::espn::kListNameMax];  // no terminator when full
    // The sport row playing instead (active is then 0), 1 + Sport; 0 = none.
    // Was spare, so older firmware plays every favorite.
    uint8_t sport;
    uint8_t spare[1];
  } __attribute__((packed));
  static_assert(sizeof(Prefs9) == 292,
                "Prefs9 is saved: a new size needs a new preference key or a migration, not a new number");
  // The tournament row playing instead of a playlist or a sport row
  // (tourney.h), 1 up; 0 = none, and Prefs9's active and sport are 0 while
  // one plays. Its own key, so Prefs9 keeps its last spare byte; older
  // firmware doesn't read it and plays every favorite. ended: when each
  // row's title game ended it (unix seconds, 0 none; tourney_end_), so a
  // restart doesn't offer a finished row again.
  struct PrefsTourney {
    uint8_t tourney;
    uint8_t spare[3];
    uint32_t ended[::espn::kTourneySlots];
  } __attribute__((packed));
  static_assert(sizeof(PrefsTourney) == 36,
                "PrefsTourney is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject pref_tourney_;
  PrefsTourney prefs_tourney_{};
  void save_tourney_(uint8_t t);  // sets and saves it, when it changed

  // Each playlist's options (playlists.h ListOpt) and the schedule's state,
  // in their own fixed-size blob: opt[n] belongs to playlist n + 1 and is
  // rewritten with the playlists. sched_applied is the playlist a schedule
  // put on (0 none), sched_before, sched_sport and sched_tourney what played
  // before it (a playlist, a sport row, a tournament row or none of them) and
  // sched_mode the mode then, kept in flash so a restart inside the hours
  // knows to put them back.
  struct Prefs10 {
    ::espn::ListOpt opt[::espn::kListMax];
    int8_t sched_applied;
    int8_t sched_before;
    uint8_t sched_mode;
    uint8_t sched_sport;  // the sport row playing before, 1 + Sport; 0 = none
    // Test builds kept the Golf card's tours here, a bit per tour (PGA,
    // LPGA, DP World Tour). The first boot with the leaderboards blob moves
    // them there and zeroes this byte, so it is spare again.
    uint8_t old_golf_tours;
    uint8_t sched_tourney;  // the tournament row playing before (tourney.h), 1 up; 0 = none, as older firmware saved
    // A start or end of the hours saved but not done yet (a SchedDo, 0 none),
    // left by a power cut halfway through. Was spare: 0 from older firmware.
    uint8_t sched_pending;
    uint8_t spare[1];
  } __attribute__((packed));
  static_assert(sizeof(Prefs10) == 104,
                "Prefs10 is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject pref10_;
  Prefs10 prefs10_{};
  // The schedule's fields of a Prefs10, to and from playlists.h's SchedSaved.
  static ::espn::SchedSaved sched_saved_(const Prefs10 &p) {
    return {p.sched_applied, p.sched_before, p.sched_sport, p.sched_tourney, p.sched_mode, p.sched_pending};
  }
  static void put_sched_(Prefs10 &p, const ::espn::SchedSaved &s) {
    p.sched_applied = (int8_t) s.applied;
    p.sched_before = (int8_t) s.before;
    p.sched_sport = s.sport;
    p.sched_tourney = s.tourney;
    p.sched_mode = s.mode;
    p.sched_pending = s.pending;
  }
  // Live games or a remote button's team or league is up, not a playlist.
  bool sched_other_() const { return this->prefs2_.mode != (uint8_t) Mode::FAVORITES || this->held_fav_() >= 0; }
  // The leaderboards setting (leaderboards.h): a bit per League, in its own blob.
  ESPPreferenceObject lb_pref_;
  uint32_t leaderboards_{0};
  void load_leaderboards_();
  void set_leaderboards_(uint32_t mask);
  // Followed athletes' names (fav_names.h), in their own blob. The copy in
  // RAM is PSRAM, made when the blob loads or the first name comes in.
  static_assert(FAV_MAX == ::espn::kFavNamesMax, "a kept name per favorite");
  ESPPreferenceObject fav_names_pref_;
  ::espn::FavNames *fav_names_{nullptr};
  void load_fav_names_();
  // Keeps each athlete's name from names (parallel to the favorites list
  // just set), saving only what changed.
  void put_fav_names_(const std::vector<::espn::TeamRef> &teams, const std::vector<std::string> &names);
  bool put_fav_name_(uint8_t league, uint32_t id, const std::string &name);  // no save
  const char *fav_name_(uint8_t league, uint32_t id) const {
    return ::espn::fav_name_get(this->fav_names_, league, id);
  }
  // The options of playlist n (1..count); every other list has none.
  ::espn::ListOpt list_opt_(uint8_t n) const;
  // Every 10 s from loop(): a schedule that starts puts its playlist on, one
  // that ends puts back what played before (playlists.h schedule_step).
  void schedule_tick_();
  int scheduled_now_() const;  // the playlist whose hours are on, 1 up, 0 none (scheduled_list)

  // The four WizMote buttons' targets (set_request.h RemoteTarget), in
  // their own fixed-size blob. A panel without it has each button on its
  // own favorite, as before. solo and held took its spare bytes, zero in a
  // blob saved before them: no button-only teams, no button in use.
  struct Prefs11 {
    ::espn::RemoteTarget btn[4];
    // The favorites a button added (playlists.h, button-only teams), bit i =
    // favorite i, moved with the list like a playlist's mask.
    uint16_t solo;
    // The button in use, 1-4, 0 none: its league (league:) or its
    // button-only team holds the panel until a mode, a playlist or another
    // button is picked, through a restart too.
    uint8_t held;
    uint8_t spare[1];
  } __attribute__((packed));
  static_assert(sizeof(Prefs11) == 96,
                "Prefs11 is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject pref11_;
  Prefs11 prefs11_{};
  bool fav_solo_(uint8_t i) const { return i < 16 && ((this->prefs11_.solo >> i) & 1u) != 0; }
  // Favorite i is there and not button-only: a favorite everywhere.
  bool fav_counts_(uint8_t i) const { return this->fav_id_(i) != 0 && !this->fav_solo_(i); }
  // While its button is in use: the button-only favorite playing on its own
  // in Favorite teams (0-based), or the league Live games reads; -1 for none.
  int held_fav_() const;
  int held_league_() const;
  // A mode, a playlist or another button was picked: the button in use lets
  // go. refresh: the board picks or scans again for what it held.
  void clear_held_(bool refresh);
  void clear_held_gone_();  // its team is no button-only team any more (held_team_gone)
  // Plays what Favorite teams plays now from its first card, as a playlist pick does.
  void repick_favorites_();

  // Each playlist's color and icon (playlists.h list_color, list_icon), a
  // byte per playlist in their own fixed-size blob: mark[n] belongs to
  // playlist n + 1 and is rewritten with the playlists. Firmware without it
  // leaves it alone, so playlists edited there and then upgraded can show
  // the old marks by position until the owner sets them again.
  struct Prefs12 {
    uint8_t mark[::espn::kListMax];
  } __attribute__((packed));
  static_assert(sizeof(Prefs12) == 16,
                "Prefs12 is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject pref12_;
  Prefs12 prefs12_{};

  // Each playlist's sports for firmware before LeaguePrefs: leagues 0 to 15
  // of leagues_.lists. That firmware drops the blob on load when names isn't
  // its playlists' list_names_sum.
  struct Prefs13 {
    uint16_t leagues[::espn::kListMax];
    uint32_t names;
  };  // no padding to pack, and a pointer to the masks stays aligned
  static_assert(sizeof(Prefs13) == 36,
                "Prefs13 is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject pref13_;
  // Live games' picks and each playlist's sports (league_prefs.h), main loop
  // only. In PSRAM, as last_fields_.
  ESPPreferenceObject league_pref_;
  ::espn::LeaguePrefs &leagues_{psram_object<::espn::LeaguePrefs>()};
  void load_leagues_();
  // A change to leagues_. The caller saves its old copy, where firmware
  // before leagues_ saved it; write_prefs_ saves the new one when it is needed.
  void change_leagues_(const ::espn::LeaguePrefs &to);
  void save_old_live_();
  void save_old_lists_();
  // Writes what was saved to flash, leagues_ too when its change is marked.
  void write_prefs_();
  bool leagues_changed_{false};
  bool leagues_mark_{false};  // that change has a league past 15 (league_prefs_mark)
  // The playing playlist's sports, 0 when Favorite teams plays its teams as
  // ever (playlists.h sport_list_playing). Not 0: the panel runs Live games
  // over them, and the playlist's own teams take over.
  ::espn::LeagueMask sport_list_() const {
    // A tournament row plays as a sport playlist of its league, every
    // favorite its team (sport_list_teams_).
    const ::espn::TourneyInfo *t = ::espn::tourney_info(this->prefs_tourney_.tourney);
    if (t != nullptr)
      return this->prefs2_.mode == (uint8_t) Mode::FAVORITES && this->held_fav_() < 0
                 ? ::espn::league_bit(t->league)
                 : 0;
    return ::espn::sport_list_playing(this->prefs2_.mode == (uint8_t) Mode::FAVORITES, this->held_fav_() >= 0,
                                      this->prefs9_.active, this->prefs9_.count, this->leagues_.lists);
  }
  // The playing sport playlist's own teams (sport_list_teams), none without one.
  std::vector<::espn::TeamRef> sport_list_teams_() const;

  // Effect playlists (fx_playlists.h): the saved playlists, their flash
  // blob and the entities they drive, in PSRAM, made on first use. Only
  // the player (8 bytes) is internal RAM.
  struct FxState {
    ::espn::FxStore store;
    ESPPreferenceObject pref;
    select::Select *select{nullptr};  // Home Assistant's "Effect playlist"
    select::Select *effect{nullptr};
    select::Select *palette{nullptr};
    number::Number *speed{nullptr};
    number::Number *intensity{nullptr};
    select::Select *page{nullptr};  // "Select Page" (Showing)
    // The effect, speed and intensity kept through a restart (fx_kept.h)
    ::espn::FxKeeper keeper;
    ESPPreferenceObject kept_pref;
    bool held{false};     // the playlist's clock is stopped (set_fx_held). Main loop only.
    uint32_t held_ms{0};  // when the hold began
  };
  FxState *fx_state_{nullptr};
  ::espn::FxPlayer fx_player_;
  // The owner's rotation (rotation.h, rotation_screen.cpp): in PSRAM, made
  // at setup, main loop only.
  struct RotState;
  RotState *rotation_{nullptr};
  void load_rotation_();
  void rotation_tick_();
  void set_rotations_(const std::string &text);
  void set_rotation_(bool on);
  void rot_show_now_(int place, const std::string &what, bool keep);  // set_request.h ROT_GO, ROT_HOLD
  void rot_play_on_();
  // board: they picked the Scoreboard. page_change: from the page select's callback.
  void rot_hand_pick_(const char *who, bool board = false, bool page_change = false);
  void rot_moving_(bool on);
  void rot_game_(bool game);
  void rot_state_(char *text, size_t cap, int &row, bool &game, bool &held, const char *&wait) const;
  bool rot_loading_() const;
  bool rot_pictures_() const;  // on, with a picture in it
  bool rot_off_board_() const;  // on, with no turn for the Scoreboard
  uint32_t rot_left_ms_() const;
  bool rot_slot_up_() const;  // one of the four pictures is up, over every page
  void rot_slot_down_();
  void rot_picture_back_();
  void rot_picture_down_();
  void rot_store_off_(const char *why, bool board);
  void rot_save_();
  void rot_page_(const char *option);
  void rot_bad_(uint32_t id);
  void rot_do_(::espn::RotDo what);
  int rot_slot_(uint32_t id) const;
  bool rot_can_(uint8_t at, uint32_t now);  // at: a row of the one playing, from 0
  FxState &fx_();
  void load_fx_();
  // Plays effect playlist n (1..count) from the top, putting the panel on
  // its Effects page; 0 stops the one playing.
  void play_fx_list_(uint8_t n);
  void stop_fx_list_(const char *why);
  void set_fx_lists_(const std::string &text, bool restore = false);  // restore: as set_lists_
  void fx_tick_();
  void fx_show_();
  void fx_changed_();
  ::espn::FxKept fx_now_() const;  // what the effect controls say
  void fx_kept_back_();            // at boot, before anything watches the controls
  void fx_keep_tick_(uint32_t now);
  // After the game is Effects (wake.h): the Effects page between games.
  // fx_want_ is what the last check asked for; fx_ours_ says the page is up
  // because of it (only an effect the panel put up comes down by itself);
  // fx_own_change_ marks the panel's own page change, fx_yielding_ a yield,
  // so the page callback tells both from somebody picking a page.
  bool fx_want_{false};
  bool fx_ours_{false};
  bool fx_own_change_{false};
  bool (*fx_covers_)(){nullptr};
  bool fx_yielding_{false};
  uint32_t fx_between_ms_{0};
  void fx_between_tick_();  // from loop(), four times a second
  void fx_between_check_(uint32_t now);
  bool fx_has_screen_() const {  // sport_turn.h, fx_has_screen
    return this->fx_state_ != nullptr && this->fx_state_->page != nullptr &&
           ::espn::fx_has_screen(this->wake_fx_, this->fx_want_, this->fx_ours_, this->guard_mark() != 0);
  }
  // A message card on Whenever no game is on keeps the effect down for good,
  // so the Scoreboard still puts a sport up then, and the card waits for it.
  bool msg_holds_() const { return this->msg_shown_ && this->msg_every_ == 0; }
  // Team colors and holiday effects (fx_theme.h), ticked with the effect
  // between games. fx_slots_ is what the color slots were last loaded with;
  // fx_pal_auto_ stays true until somebody picks a palette, fx_pal_set_
  // says the team palette is on; fx_theme_writing_ marks the panel's own
  // writes, which aren't a pick. fx_saved_* is the owner's effect, palette,
  // speed and intensity while a holiday has them.
  ::espn::FxSlots fx_slots_{::espn::fx_wled_slots()};
  bool fx_pal_auto_{true};
  bool fx_pal_set_{false};
  bool fx_theme_writing_{false};
  ::espn::HolState fx_hol_{};
  char fx_saved_effect_[40]{};  // the longest effect name is 16 letters
  int fx_saved_palette_{-1};
  int fx_saved_speed_{-1};
  int fx_saved_intensity_{-1};
  void fx_theme_tick_();
  void fx_theme_write_(const char *effect, const char *palette, int palette_index, int speed, int intensity);
  bool fx_page_is_(const char *name) const;
  void fx_set_page_(const char *name);
  // What Showing has up (showing.h). showing_ is what loop() last acted on;
  // showing_now_() reads the page select itself.
  const bool *sb_pinned_{nullptr};
  const bool *fl_pinned_{nullptr};
  const bool *wxp_pinned_{nullptr};
  // The Weather page (weather_page.h): wxp_on_ while it is up on a lit
  // screen, so the forecast is read for it even with the card off or a game
  // live. Picked under Showing it also reads the owner's games for its
  // bottom row (wxp_watch_(), weather_watch_every_ms).
  bool wxp_on_{false};
  bool wxp_turned_{false};  // weather_page_up() moved the turn on since the page last went down
  uint32_t wxp_tick_ms_{0};
  void wxp_tick_();  // from loop()
  bool wxp_watch_() const { return this->showing_ == ::espn::Showing::PICKED && this->wxp_on_; }
  // Games take over (wake.h, take_over_step): the picked page a game of the
  // owner's took the panel from, 1 Flights, 2 Weather, 0 none. Not kept
  // through a restart: the picked page comes back up and is taken again.
  uint8_t take_from_{0};
  bool take_was_game_{false};
  void take_tick_(const ::espn::WakeInputs &in);  // from wake_tick_()
  // A picked Flights page with Games take over on reads the owner's games
  // as the picked Weather page does, so their next start is known.
  bool fl_watch_() const {
    return this->showing_ == ::espn::Showing::PICKED && this->fl_on_ && this->wake_.notake == 0 &&
           this->fl_pinned_ != nullptr && *this->fl_pinned_;
  }
  // Any picked page does while rare planes take the panel, which they never
  // do during a game of the owner's. Live games needs no reads for it (rare_hold).
  bool rare_games_() const {
    return this->showing_ == ::espn::Showing::PICKED && this->rare_takes_() && this->favorites_mode_();
  }
  bool games_watch_() const { return this->wxp_watch_() || this->fl_watch_() || this->rare_games_(); }
  ::espn::Showing showing_{::espn::Showing::BOARD};
  ::espn::Showing showing_now_() const;
  void showing_tick_();  // from loop(): a picked page stops the reads, the Scoreboard brings them back
  // A dark screen (screen_dark()): no card turns, no side reads, nothing to
  // Home Assistant, and only the game reads that could light it again
  // (standby_read_due_()). standby_ms_ is millis() of the last of those.
  bool standby_{false};
  // A picked page or a dark screen: only the few reads that say so go out.
  bool reads_paused_() const { return this->showing_ == ::espn::Showing::PICKED || this->standby_; }
  uint32_t standby_ms_{0};
  uint32_t standby_tick_ms_{0};
  uint32_t game_read_ms_{0};  // millis() of the last board or favorite game read applied
  void standby_tick_();
  bool standby_read_due_() const;
  bool standby_owed_(int64_t now_epoch) const;
  bool watch_owed_(int64_t now_epoch) const;
  bool favs_known_(int64_t now_epoch) const;
  // Away from the Scoreboard, a dark screen or a picked page (showing.h,
  // kAwayWatchMs): away_ms_ is millis() it went away, 0 while it is on the
  // Scoreboard; away_read_ms_ the last read while away. job_away_ marks the
  // job in flight as only that watch, which doesn't count as a game read for
  // night mode or the automatic update (game_read_ms_), unless the night
  // schedule has the light off. All main loop only.
  uint32_t away_ms_{0};
  uint32_t away_read_ms_{0};
  bool job_away_{false};
  bool game_read_failed_{false};  // the read at game_read_ms_, for the Weather page's retry (weather_watch_due)
  bool board_live_() const;      // the game the board follows was live at its last read
  bool away_watch_due_() const;  // away, that game live, and a minute since the last read
  void back_on_board_(const char *from);  // keep the board, or start over (board_resumes)
  // Live games: the followed game kept across a restart (startup.h,
  // LiveCache). live_restored_ until the first read of it says if it's on.
  ESPPreferenceObject live_cache_pref_;
  ::espn::LiveCache live_saved_{};
  bool live_cache_tried_{false};
  bool live_restored_{false};
  void save_live_cache_();
  // Somebody picked a team, a mode or the favorites: the effect between
  // games ends until after the next game's final, as a remote press does.
  void fx_between_end_(const char *why);
  // The color and icon of playlist n (1..count); 0 for anything else.
  uint8_t list_mark_(uint8_t n) const {
    return n >= 1 && n <= this->prefs9_.count ? this->prefs12_.mark[n - 1] : 0;
  }
  void set_remote_(uint8_t button, const ::espn::RemoteTarget &t);
  // keepfav: a button-only team becomes a full favorite.
  void keep_favorite_(uint8_t league, uint32_t id);
  // What the buttons' targets are looked up in, each list built only when a
  // button is set to something in it.
  struct RemoteNames {
    std::vector<::espn::TeamRef> favs;
    std::vector<std::string> lists, fx_lists;
  };
  RemoteNames remote_names_() const;
  // What button n does now (playlists.h remote_resolve).
  ::espn::RemoteAction remote_action_(uint8_t button, const RemoteNames &names) const;
  // Ask pages/wizmote.yaml to put Showing on a page (remote_page()). For the
  // Scoreboard this also ends After the game's clock or Smart board until
  // the next game's final (wake.h WakeState held).
  void remote_show_(::espn::RemoteKind page, const ::espn::RemoteTarget &fx = {});
  uint8_t remote_page_{(uint8_t) ::espn::RemoteKind::NONE};
  ::espn::RemoteTarget remote_fx_{};
  std::vector<std::string> list_names_() const;
  std::vector<std::string> fx_list_names_() const;

  bool flag_(uint8_t f) const { return (this->prefs_.flags & f) != 0; }
  void set_flag_(uint8_t f, bool on);
  void save_prefs_();
  // Writes every saved setting to flash now, unless a batch (apply_ops_, a
  // settings restore) is still applying its keys (prefs_sync.h). Call after
  // an owner's change.
  void sync_prefs_();
  // Around several changes applied together: ending the outermost batch builds
  // the state document once and writes flash once, each only if it was asked for.
  void begin_batch_();
  void end_batch_();
  ::espn::PrefsSyncGate sync_gate_;   // the flash write (sync_prefs_)
  ::espn::PrefsSyncGate state_gate_;  // the state document (rebuild_state_)
  void publish_selects_();
  void apply_timezone_();
  // The team Live games shows when nothing is live: favorite #1, the first
  // team in the list. nullptr with no favorites.
  // Favorite #1, the first that isn't button-only.
  const ::espn::Team *fallback_team_() const {
    for (const auto &e : this->fav_)
      if (!e.solo)
        return e.team;
    return nullptr;
  }
  // The team Live games shows when nothing is live: fallback_team_(), or
  // with a sport playlist playing its first team (nullptr with none: the
  // finals of its sports instead).
  const ::espn::Team *live_team_() const;
  // A favorite that counts (not button-only), or the button-only one in use.
  bool fav_any_() const { return this->fallback_team_() != nullptr || this->held_fav_() >= 0; }

  // One fetch cycle runs on its own FreeRTOS task so the display loop never
  // waits on the network. The main loop fills a Job, the worker performs the
  // HTTP requests and parsing into it, and the main loop applies the result.
  struct Job {
    uint32_t generation{0};
    uint32_t take_asks{0};  // take_asks_ when the job started (take_scan_now_after_job)
    // The board's game was live when the job started: the fetch task keeps
    // its ESPN connection open after the job for the next read (worker_).
    bool keep_conn{false};
    const ::espn::Team *team{nullptr};
    uint8_t mode{0};  // effective_mode_() when the job was made; the worker reads this, not the prefs
    // live-game modes: scan the day's games first, then follow one
    bool need_scan{false};
    bool rotate{false};  // the scan is the Switch every look, not a kickoff or a game that ended
    bool scan_lost{false};  // the scan looks for a game in place of one ESPN stopped serving
    // Switch every under a minute: live is the last scan's list (rot_.list)
    // and no league is read; the pick moves to another of its games.
    bool scan_cached{false};
    // A scan for the two or four games' list alone: the board keeps its game.
    bool scan_look{false};
    std::vector<League> scan_leagues;
    // The board has no game on it: stop at the first league with one, leave
    // the leagues not read yet in scan_rest, and the main loop shows a game
    // while a second job (scan_cont) reads them (live_scan.h).
    bool scan_early{false};
    bool scan_cont{false};
    std::vector<League> scan_rest;
    ::espn::LeagueMask scan_read{0};  // the leagues ESPN answered for in full (recap_absorb)
    int64_t recap_now{0};             // when the job started: the day a scan's finals are of
    bool top25{false};  // no team picked: college basketball's Top 25 slate (scan_url)
    ::espn::LiveList live;
    bool scan_ok{false};
    int64_t next_kickoff{0};  // earliest kickoff not started yet, 0 for none
    // Favorites take over: the favorites to look for, and the earliest
    // kickoff not started yet of a game one plays, 0 for none.
    std::vector<::espn::FavRef> fav_watch;
    int64_t fav_kickoff{0};
    uint8_t fav_kick_league{0};  // fav_kickoff's League
    // A sport playlist playing: its sports. A league the scan reads only for
    // the playlist's teams (fav_watch) keeps only their games (playlists.h
    // sport_list_teams_only). 0: every game stays.
    ::espn::LeagueMask sport_lg{0};
    // A tournament row playing (tourney.h), 1 up, 0 none: the scan and the
    // finals rotation's reads keep only its games (parse_live_games), and
    // tourney_title is the latest kickoff of its title game read final.
    uint8_t tourney{0};
    int64_t tourney_title{0};
    bool need_schedule{false};
    Schedule schedule;
    bool schedule_ok{false};
    // the "Up next" list rides along with the schedule refresh
    bool need_upcoming{false};
    std::vector<::espn::Upcoming> upcoming;
    bool upcoming_ok{false};
    bool upcoming_stopped{false};  // the time limit ended that read
    bool no_event{false};
    GameSnapshot game;
    bool game_ok{false};
    // The poll reached ESPN, which didn't serve this game: a 404, or a
    // whole document for another game or without our team (poll_says_gone).
    bool game_gone{false};
    // The poll's reply came back cut short or broken: the game may still
    // be there. Live games' kept list drops it like a gone one; nothing
    // reads the team again over it.
    bool game_cut{false};
    // Favorite Teams mode: which cached entry this cycle refreshes or polls
    int fav_index{-1};
    bool fav_side{false};  // a poll of a live favorite another favorite's game has the board over
    bool last_live{false};  // a look at a game that was live a while ago (last_live.h)
    uint32_t our_id{0};
    // Soccer: the team's reads per competition (comps[0] the league's, then
    // its kCups in order), and the one cup this cycle reads (1.., -1 none).
    std::vector<Schedule> comps;
    int comp{-1};
    bool need_game{false};   // the board has no game for the current schedule yet
    bool cup_ok{false};      // the cup's team read answered
    bool polled{false};      // a cup read polled the game it picked
    std::string done_event;  // a game seen to finish, passed over by the pick
    bool no_lookahead{false};  // the fallback team: a final is still lingering on the board
    int8_t lookahead{0};       // 0 not run, 1 found the next game, 2 nothing ahead, -1 a read failed
    // The finals rotation. A scan keeps the day's finals and the games still
    // to come too when asked, and a recap job reads one other day's
    // scoreboard for one league.
    bool want_finals{false};
    ::espn::FinalList finals;
    ::espn::PendingList pending;
    // This game's leaders (game_leaders.h): one summary read at halftime or
    // the final, for the board's game.
    bool need_leaders{false};
    uint8_t leaders_league{0};
    ::espn::Sport leaders_sport{::espn::Sport::FOOTBALL};
    std::string leaders_event;
    uint32_t leaders_our_id{0};
    ::espn::LeadersStage leaders_stage{::espn::LeadersStage::NONE};
    ::espn::GameLeaders leaders;
    bool leaders_ok{false};
    bool need_recap{false};
    bool recap_forward{false};  // looking for the next kickoff, not for finals
    uint8_t recap_league{0};
    int32_t recap_day{0};
    bool recap_ok{false};
    // ESPN answered 403 or 429 to a request in this job (set by open_)
    bool throttled{false};
    uint32_t retry_after_ms{0};
    // No time server answer yet: read only the Date header of an ESPN reply.
    bool need_clock{false};
    int64_t clock_epoch{0};    // 0 when there was no reply or no usable date
    uint32_t clock_got_ms{0};  // millis() when the reply's headers arrived
    // The message card's list (message.h): kMsgChunkLines entries from
    // msg_from, read on this task so it never runs alongside an ESPN read.
    bool need_msg{false};
    std::string msg_url;
    uint32_t msg_from{0};
    PsString msg_list;
    uint32_t msg_n{0};
    uint32_t msg_seen{0};  // entries in the file up to where the read stopped
    bool msg_eof{false};
    bool msg_ok{false};
    int msg_status{0};  // HTTP status, 0 for no answer or a web page
    bool msg_page{false};  // the address opened a web page (msg_web_page)
    // The Top 25 card's poll for one league (rankings.h), on this task too.
    bool need_top25{false};
    uint8_t top25_slot{0};
    ::espn::Poll top25_poll;
    bool top25_ok{false};
    uint32_t top25_bytes{0};
    // A followed league's day for the ticker's other games (score_strip.h),
    // on this task too.
    bool need_strip{false};
    uint8_t strip_league{0};
    ::espn::StripList strip_games;
    bool strip_ok{false};
    uint32_t strip_bytes{0};
    uint32_t strip_ms{0};  // how long the read took
    // The golf card's leaderboard for one tour (golf.h), on this task too.
    // golf_favs is the tour's followed golfers, by ESPN athlete id.
    bool need_golf{false};
    uint8_t golf_slot{0};
    std::array<uint32_t, FAV_MAX> golf_favs{};
    uint8_t golf_fav_n{0};
    bool golf_keep_field{false};  // the golf moments are on: keep every golfer (GolfBoard::all)
    ::espn::GolfBoard golf_board;
    bool golf_ok{false};
    uint32_t golf_bytes{0};
    uint32_t golf_ms{0};  // how long the read took
    bool golf_page{false};     // started by the Golf page's own rule: never stopped for the board
    bool golf_stopped{false};  // the read was stopped before the end of the answer
    // The kept board's course and cut (GolfBoard::course_event and on), so
    // the event's leaderboard is read only when the event is new or the cut
    // is due (golf_cut_read_due).
    uint32_t golf_course_event{0};
    uint32_t golf_course_id{0};
    uint8_t golf_courses{0};
    ::espn::GolfBoardCut golf_cut{};
    // The news card's headlines (news.h), from news_src, read on this task
    // like the message list.
    bool need_news{false};
    ::espn::NewsSource news_src;
    std::string news_head;
    PsString news_list;
    int news_n{-1};  // headlines read, -1 for a failed read
    uint32_t news_bytes{0};
    // A team's season schedule for the schedule and recap cards (season.h).
    bool need_season{false};
    League season_league{League::NFL};
    uint32_t season_id{0};
    bool season_results{false};
    bool season_off{false};
    ::espn::SeasonRead season_read;
    bool season_ok{false};
    uint32_t season_bytes{0};
    uint32_t season_ms{0};  // how long the read took
    bool season_cut{false};  // a settings change stopped it (settings_change.h)
    // A champion's playoff games for the Champions card (champ_card.h), read
    // into champ on this task.
    bool need_champ{false};
    bool champ_ok{false};
    ::espn::Champ champ;
    // The weather (weather.h): 1 looks the town up, 2 reads the forecast,
    // 3 looks the next game's venue up, 4 reads its kickoff hour, 5 guesses
    // the town from the panel's internet address, 6 reads the weather
    // stations' reports, 7 looks the town up with the National Weather
    // Service, 8 reads its forecast (nws.h), 9 and 10 the same for a kickoff
    // hour at the venue, 11 reads the owner's own source (pirate.h), on this
    // task so it never runs alongside an ESPN read.
    uint8_t need_wx{0};
    bool wx_height{false};  // a forecast read (2) for the town's height alone (weather_own.h)
    std::string wx_url;
    char wx_key[::espn::kFlTextMax + 1]{};  // the owner's key for a read of their source
    uint8_t wx_own{0};    // that source, a ::espn::WxSrc
    std::string wx_town;  // the town the lookup is for
    float wx_lat{0}, wx_lon{0};  // the place the forecast is for
    ::espn::WxPlace wx_place;
    ::espn::WxForecast wx_forecast;
    std::string wx_event;  // the game a kickoff read is for, and its kickoff
    int64_t wx_at{0};  // for a station read, the time it started
    ::espn::WxHour wx_hour;
    ::espn::WxStation wx_station;
    ::espn::NwsGrid nws_grid;
    ::espn::NwsDays nws_days;
    bool wx_ok{false};
    int wx_status{0};  // HTTP status, 0 for no answer
    uint32_t wx_retry_after_ms{0};
    // The Flights page (flights.h): 1 reads the planes near home from the
    // owner's receiver, 2 from adsb.lol, 3 looks the card's plane's route up
    // on adsbdb, 4 reads where the Space Station is from wheretheiss.at, on
    // this task like the weather.
    uint8_t need_fl{0};
    std::string fl_url;
    std::string fl_key;  // the owner's adsb.lol key, "" for none
    float fl_lat{0}, fl_lon{0};
    float fl_radius_km{0};
    ::espn::Sky fl_sky;
    char fl_call[9]{};  // the callsign a route lookup is for
    ::espn::Route fl_route;
    ::espn::Iss fl_iss;
    bool fl_ok{false};
    int fl_status{0};        // HTTP status, 0 for no answer
    uint32_t fl_wait_ms{0};  // a refusal's Retry-After, else its x-ratelimit-reset; 0 for none
    // The map of the owner's area (area_map_keep.h).
    bool need_area{false};
    ::espn::AreaId area;
    ::espn::PsBytes area_bytes;
    bool area_ok{false};  // the whole file is in area_bytes
    int area_status{0};   // HTTP status, 0 for no answer
    uint32_t area_wait_ms{0};
    // The F1 page (racing.h): 3 reads a board's points (racing_board.h),
    // 1 reads the weekend from the site scoreboard,
    // 2 a round of the session's reads (its order, its status and the
    // statistics of the drivers in f1_ids), on this task like the weather.
    uint8_t need_f1{0};
    F1Data *f1_data{nullptr};  // the series read, for the main loop: the worker goes by f1_week.series
    int64_t f1_now{0};         // epoch seconds when the job started
    ::espn::RacingId f1_event{0}, f1_comp{0};
    uint32_t f1_ids[::espn::kF1StatReads]{};
    uint8_t f1_nids{0};
    ::espn::F1Weekend f1_week;
    ::espn::F1Order f1_order;
    ::espn::F1Status f1_status;
    ::espn::F1Stat f1_stat[::espn::kF1StatReads];
    bool f1_week_ok{false}, f1_order_ok{false}, f1_status_ok{false};
    ::espn::F1StatMask f1_stat_ok{0};  // a bit per f1_ids that read (f1_stat_mark)
    int f1_http{0};                    // the last failed read's HTTP status, 0 for no answer
    uint32_t f1_ms{0};                 // how long the round's reads took
    uint8_t f1_conns{0};               // connections the round opened (1 when every read rode the first)
    uint32_t f1_cut{0};                // the driver whose statistics reply was cut off, 0 = none
#if RACING_BOARDS()
    uint32_t board_follow{0};  // the followed driver, read past the points' first twelve
    ::espn::BoardPoints board_points;
    bool board_points_ok{false};
#endif
    // One of two or four games on one screen (games_feed.h), read into game
    bool need_games{false};
    uint32_t games_event{0};
    uint32_t games_away{0};
    uint8_t games_league{0};
    const char *games_comp{nullptr};
    // A stadium's flyover file (stadium_screen.cpp), read into fly_.read
    bool need_fly{false};
    // A football game's scores for What did I miss (catchup.h), read into catchup
    bool need_catchup{false};
    bool catchup_ok{false};
    bool catch_home{false};
    uint8_t catch_league{0};
    std::string catch_event;
    ::espn::CatchUp catchup;
    // The UFC page (ufc.h): the card from the site scoreboard, then the
    // document of the bout the board will show when ufc_have isn't it, and
    // how that bout ended once it is final (ufc_result.h).
    bool need_ufc{false};
    uint32_t ufc_held{0};  // the bout to hold on the board, for ufc_pick (ufc_read_held)
    uint32_t ufc_have{0};  // the bout whose document the page has
    ::espn::UfcFollow ufc_follow{};  // what the owner follows, for ufc_pick
    bool ufc_any{false};  // the UFC chip shows every bout, for ufc_pick (ufc_chip_)
    ::espn::UfcCard ufc_card;
    ::espn::UfcBoutInfo ufc_info;
    ::espn::UfcResult ufc_result;
    // On fight day before the card, its two fighters' documents as well.
    // ufc_tape starts as the ones the page has, and only others, or ones
    // read for another card (ufc_tape_for), are read.
    int64_t ufc_now{0};  // epoch seconds when the job started, 0 with no clock
    ::espn::UfcTape ufc_tape[2];
    bool ufc_ok{false}, ufc_info_ok{false}, ufc_result_ok{false};
    int ufc_http{0};  // the card read's HTTP status when it failed, 0 for no answer
    bool ufc_info_hold{false};   // ESPN refused the details lately: read only the card (UfcInfoWait)
    bool ufc_info_tried{false};  // the details or a fighter's document were asked for
    bool ufc_info_read{false};   // the last of those asked for was read
    int ufc_info_http{0};        // its HTTP status when it failed, 0 for no answer
    bool ufc_info_missed{false};  // one of those failed, or the hold kept the bout's from being asked for
  };
  void start_job_();
  void start_worker_();
  // ESPN's reads run on a fetch task whose stack is in PSRAM, which is safe
  // because nothing a job runs reads or writes flash (an NVS read counts:
  // it turns the cache off, and IDF aborts a task whose stack is in PSRAM
  // when it tries). The task stays up after its job and waits for the next,
  // like the logo and webhook tasks, so a job allocates no internal RAM.
  // A job the loop gave up on keeps its task until it ends, and the next job
  // waits for it (hold_for_written_off); one stuck past that wait leaves the
  // next job to another task. Three tasks at most, each made only when needed.
  struct FetchSlot {
    StaticTask task;
    GamedayComponent *owner{nullptr};
    std::atomic<bool> idle{false};  // its job ended and it waits for the next
    // Its kept ESPN connection (kept_conn_()), on the task's own stack. Set
    // once by the task as it starts; only that task uses it.
    EspnConn *conn{nullptr};
    // The job's reads stop limit_ms after since_ms (read_pace.h). The loop
    // sets both in start_worker_ before it hands the task the job; the task
    // reads them during the job.
    uint32_t since_ms{0};
    uint32_t limit_ms{0};
    // Set by the loop when it writes this task's job off, cleared by
    // start_worker_ with the next job; its reads stop when it is set.
    std::atomic<bool> abort{false};
  };
  static constexpr size_t kFetchSlots = 3;
  FetchSlot fetch_slots_[kFetchSlots];
  static void worker_(void *arg);
  // The calling fetch task's kept connection, for the scoreboard, schedule
  // and game reads; nullptr off a fetch task.
  EspnConn *kept_conn_();
  // The calling fetch task's slot; nullptr off a fetch task.
  const FetchSlot *my_slot_();
  // Fetch task: adds the job's time limit and the slot's abort to a read.
  void bound_read_(::espn::ReadPace &pace);
  // Fetch task: the job's stop, where its slot keeps it (empty off a fetch
  // task).
  ::espn::ReadStop read_stop_();
  // Fetch task: the job's reads are over (past its limit, or written off),
  // so it asks for nothing more.
  bool read_time_up_();
  // How long the loop waits on the current job before writing it off.
  uint32_t job_deadline_ms_();
  // Main loop, with no job running: a task written off earlier still runs.
  bool written_off_running_() const;
  // Main loop: idle fetch tasks close their kept connections now.
  void drop_kept_conns_();
  void run_job_();
  void apply_job_();
  void take_board_read_(GameSnapshot &g, bool fresh);
  void start_clock_job_();
  void apply_clock_job_();
  void start_msg_job_();
  void run_msg_job_();
  void apply_msg_job_();
  void start_top25_job_();
  void run_top25_job_();
  void apply_top25_job_();
  void start_golf_job_(bool page_read);  // page_read: started by the Golf page's own rule
  void read_golf_courses_();
  size_t golf_fav_ids_(League league, uint32_t *ids) const;
  void run_golf_job_();
  void apply_golf_job_();
  void start_news_job_();
  void run_news_job_();
  void apply_news_job_();
  void start_season_job_();
  void run_season_job_();
  void apply_season_job_();
  bool fetch_schedule_(const ::espn::Team *team, Schedule &out, const char *comp_slug = nullptr);
  void run_cup_job_();
  void apply_cup_job_(uint32_t now);
  bool fetch_upcoming_(const ::espn::Team *team, std::vector<::espn::Upcoming> &out);
  bool fetch_game_(const ::espn::Team *team, const Schedule &schedule, GameSnapshot &out);
  uint32_t reads_taken_{0};  // game reads that came through, for GameSnapshot::read_no; worker task only
  // The game summary for the board's game (game_leaders.h), into j.leaders.
  bool fetch_leaders_(Job &j);
  // A summary read is due: the board's game is at a stage the card reads at,
  // that stage hasn't been read for it, and a failed read's minute is up.
  bool leaders_due_() const;
  const ::espn::GameLeaders *leaders_card_() const;
  // And it fits before a Live games switch on the plain timer.
  bool leaders_fit_(uint32_t now) const;
  // The league of the game on the board: the followed live game's, the shown
  // favorite's, else favorite #1's.
  League board_league_() const;
  // epoch picks the day (now when 0); finals and pending, when given, also
  // get that day's finished games and the ones not started yet.
  bool fetch_live_games_(League league, ::espn::LiveList &out, int64_t &next_kickoff,
                         ::espn::FinalList *finals = nullptr, ::espn::PendingList *pending = nullptr,
                         int64_t epoch = 0, bool top25 = false,
                         const std::vector<uint32_t> *watch = nullptr, int64_t *watch_kickoff = nullptr,
                         uint32_t fcs_group = 0);  // scan_url's group: 81 is Bowl season's FCS read
  // The games after midnight Eastern that a scan's day leaves out
  // (late_start_day), added to out. False when that read failed.
  bool fetch_late_starts_(League league, ::espn::LiveList &out, bool top25, const std::vector<uint32_t> &watch,
                          int64_t &watch_kickoff);
  // Each league's last such read. The scan's worker writes it; the main loop
  // reads it only while it applies that scan. A worker given up on can still
  // be running then, as with job_: a wrong value mistimes one look. In PSRAM.
  std::array<::espn::LateDay, ::espn::kLeagueCount> &late_day_{
      psram_object<std::array<::espn::LateDay, ::espn::kLeagueCount>>()};
  // The mode the panel runs: the saved one, except that Favorites with none
  // set runs as Live games over every league (live_leagues_).
  // A sport playlist plays as Live games over its sports (sport_list_).
  uint8_t effective_mode_() const {
    return this->no_team_default() || this->sport_list_() != 0 ? (uint8_t) Mode::LIVE : this->prefs2_.mode;
  }
  static bool is_live_mode_(uint8_t m) {
    return (m >= (uint8_t) Mode::LIVE_NFL && m <= (uint8_t) Mode::LIVE_ANY) || m == (uint8_t) Mode::LIVE;
  }
  bool live_mode_() const { return is_live_mode_(this->effective_mode_()); }
  // The leagues the scan reads (set_request.h). The finals rotation covers
  // the same ones, so it never walks a league the scan skips.
  std::vector<League> scan_leagues_() const {
    uint8_t m = this->effective_mode_();
    return ::espn::scan_leagues(m, m == (uint8_t) Mode::LIVE ? this->live_leagues_() : std::vector<League>{});
  }
  ::espn::LeagueMask recap_leagues_() const {
    ::espn::LeagueMask mask = 0;
    for (League l : this->scan_leagues_())
      mask |= ::espn::league_bit(l);
    return mask;
  }
  // Mode 4 with at least one favorite set; with none it runs as Live games
  // (no_team_default).
  // A sport playlist playing runs as Live games instead.
  bool favorites_mode_() const {
    return this->prefs2_.mode == (uint8_t) Mode::FAVORITES && this->fav_any_() && this->sport_list_() == 0;
  }
  uint32_t our_id_() const;     // worker: the job's team id the snapshot is oriented around
  uint32_t orient_id_() const;  // main loop: works that id out for start_job_
  // Sends the request; on a 200, returns the reply to read. With a fetch whose
  // PSRAM came through, it asks ESPN for gzip. With a conn, the request goes
  // over that kept connection instead of a new one; a refusal (403 or 429)
  // is caught the same way either way.
  std::shared_ptr<http_request::HttpContainer> open_(const std::string &url, const EspnFetch *fetch = nullptr,
                                                     EspnConn *conn = nullptr);
  void schedule_next_(uint32_t ms) { this->next_fetch_ms_ = millis() + ms; }
  uint32_t interval_for_phase_() const;
  uint32_t linger_ms_() const;  // how long a final stays up before the next game
  std::string lingered_event_;  // the final the last linger ended on (Live games' fallback team)
  uint32_t linger_backoff_ms_{0};  // a longer linger on that final when no next game turned up
  // Non-football leagues without a season list find the next game in the
  // coming days' scoreboards when the team endpoint names a finished one.
  bool needs_lookahead_(League league) const;
  // 1 found the next game, 0 the team is off that day, -1 the read failed.
  int fetch_team_day_(const ::espn::Team *team, uint32_t group, int64_t day_epoch, const std::string &skip_event,
                      Schedule &out, const char *comp_slug = nullptr);
  // A team read that names a game not started yet: swap in the team's game on
  // now from today's scoreboard (the league's, or the cup's), if it has one.
  // False when that read failed: the team read fails with it.
  bool take_game_on_now_(const ::espn::Team *team, Schedule &s, const std::string &done_event,
                         const char *comp_slug = nullptr);
  void emit_(const ::espn::Splash &splash);
  bool hold_for_logos_(const UpdateFields &f);
  bool logo_hold_done_();
  void draw_(const UpdateFields &f);
  // The logos on the board, and an update with new ones waiting for them
  // (hold_for_logos_) since logo_hold_ms_.
  std::string shown_team_logo_, shown_opp_logo_;
  uint32_t logo_hold_ms_{0};
  bool logo_held_{false};
  // Turns f into the clock card when the board has nothing to show for
  // months (offseason.h), or between games with Next game off (cards.h,
  // clock_instead); leaves it alone otherwise.
  void clock_fields_(UpdateFields &f);
  // Whether a between-games card has something to show now: the custom
  // countdown a day, the message card its text or list, Top 25 a college
  // team to follow. The page greys the others' rows with their hint.
  bool card_ok_(::espn::Card c) const;
  // Draws the board again after a change in what it shows between games.
  void redraw_board_();
  void clock_next_line_(UpdateFields &f, const GameSnapshot &g);
  // The countdown card (countdown.h): which one has the board now, the
  // fields that draw it, and the once-a-second check that turns the card.
  ::espn::CountdownCard countdown_card_(int64_t now) const;
  void countdown_fields_(UpdateFields &f);
  void countdown_tick_();
  // The custom countdown's day: the local midnights it starts and ends at.
  // Only with a day set (countdown_.ymd not 0).
  int64_t custom_start_() const;
  int64_t custom_end_() const;
  ::espn::CountdownCard countdown_shown_{::espn::CountdownCard::NONE};
  uint32_t countdown_tick_ms_{0};
  // A new local day redraws the board, whose kickoff labels ("Tomorrow 1:30
  // PM") count from the day it was drawn on (espn_parse.h, local_day).
  void day_tick_();
  int64_t drawn_day_{0};
  void reset_game_();
  // Clears the board and scans again now, for a change in what the mode
  // follows. The caller starts the boot screen hold first. keep_cards false
  // drops the favorites' cards too, so nothing old shows. owner_pick false
  // is the panel's own restart, or an edit of what plays: no lighting a dark panel, no ending effects
  // between games.
  void restart_board_(bool keep_cards = true, bool owner_pick = true);
  // Live games starting over: favorite #1's card the panel already read goes
  // up while the scan runs (live_scan.h, kept_card_now). True when it did.
  bool show_kept_card_();
  // Leaving Live games: the favorite #1 card it showed goes to that
  // favorite, so Favorite teams has it up at once instead of reading it again.
  void keep_fallback_card_();
  // A settings change: the board's reads go first, and the job in flight
  // stops if the change makes it useless (settings_change.h).
  void board_changed_(bool board_cleared);
  ::espn::JobKind job_kind_() const;
  bool fav_listed_(const ::espn::Team *team) const;  // a favorite, on Favorite teams
  // Restarts the board when Live games now scans other games than before.
  bool live_leagues_changed_(const ::espn::LiveReads &before);
  // A game poll came back clean: clear the miss count and start the clock over.
  void mark_good_poll_() {
    this->misses_ = 0;
    this->last_good_ms_ = millis() == 0 ? 1 : millis();
    this->clear_backoff_();
  }
  // This many failed reads in a row, and the ticker says "no update for".
  static constexpr uint8_t kMissesShown = 3;
  // A read failed: one more in the run the ticker and the page report.
  void count_miss_() { this->misses_ = ::espn::miss_count_after(this->misses_); }
  // A read failed: start the next, longer wait (poll_timing.h) and return it.
  uint32_t back_off_();
  // ESPN answered: the next failure starts the backoff over.
  void clear_backoff_() {
    this->fail_run_.clear();
    this->backoff_ms_ = 0;
  }
  // Inside a wait back_off_ started. Only Favorite Teams mode needs to ask:
  // it ticks every second for the playlist and must not read ESPN on each one.
  bool backing_off_() const {
    return this->backoff_ms_ != 0 && (millis() - this->backoff_since_ms_) < this->backoff_ms_;
  }
  // Someone asked for fresh data (Refresh Now, a new team, mode or favorite):
  // read now, but keep the failure count so another failure waits longer.
  void end_backoff_wait_() { this->backoff_ms_ = 0; }
  // True once a poll has actually put game data on the board this boot.
  bool ever_polled_good_() const { return this->last_good_ms_ != 0; }
  // Seconds since the last good poll. With nothing ever polled, report the
  // time since boot rather than 0: the board has had no update for its whole
  // uptime, and 0 would read to the app as "fresh". Callers that need to
  // phrase it for a person test ever_polled_good_() first.
  uint32_t stale_seconds_() const {
    if (this->last_good_ms_ == 0)
      return millis() / 1000;
    return (millis() - this->last_good_ms_) / 1000;
  }

  http_request::HttpRequestComponent *http_{nullptr};
  LogoCache logos_;
  time::RealTimeClock *time_{nullptr};
  select::Select *timezone_select_{nullptr};
  std::vector<std::function<void(const UpdateFields &)>> callbacks_;
  std::vector<std::function<void(const ::espn::HaEvent &)>> ha_event_callbacks_;
  ::espn::HaTracker ha_tracker_;
  // The game events (ha_events.h): Home Assistant's esphome.gameday_* and
  // the owner's webhook (hook.h), with the reminder's lead, saved together.
  struct PrefsHook {
    char url[::espn::kHookUrlMax + 1];
    uint8_t pregame;
    uint8_t spare[3];
  } __attribute__((packed));
  static_assert(sizeof(PrefsHook) == 165,
                "PrefsHook is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject hook_pref_;
  std::string hook_url_;
  uint8_t pregame_min_{(uint8_t) ::espn::kPregameDefault};
  void load_hook_();
  // Either; a null url or a negative pregame leaves that one as it is.
  void set_hook_(const std::string *url, int pregame);
  // Writes both to flash now. False in hook_saved_ when the write failed:
  // the page says so, and write_prefs_ tries again with the next setting.
  void save_hook_();
  bool hook_saved_{true};
  std::string ha_league_() const;  // the league key of the game Home Assistant follows
  void ha_track_();                // reads ha_game_() for new events and sends them
  // True when a connected Home Assistant was sent the event.
  bool send_game_event_(const ::espn::HaEvent &e);
  void send_test_event_();  // the "event_test" action
  uint32_t event_tests_{0};     // test events since boot, so the page knows its own was sent
  bool event_test_ha_{false};  // the last one went to Home Assistant
  uint32_t ha_tick_ms_{0};
  // The webhook's posts, one at a time on a task of their own, so a slow or
  // missing listener never holds up the board or ESPN's reads. One try each,
  // a few seconds at most; a full queue drops the oldest. The task starts
  // with the first post and then waits for the next: a task started and
  // ended per post kept about 42 bytes of internal RAM each time.
  static constexpr size_t kHookQueueMax = 6;
  ::espn::PsVector<PsString> hook_queue_;  // main loop only; bodies in PSRAM (ha_webhook_json)
  StaticTask hook_task_;  // stack in PSRAM
  std::string hook_task_url_;  // set before the task is woken, read only by it
  PsString hook_task_body_;    // the same
  std::atomic<bool> hook_running_{false};
  std::atomic<bool> hook_task_done_{false};
  std::atomic<int> hook_task_status_{0};
  std::atomic<uint32_t> hook_task_stack_{0};  // bytes of the task's stack it never used
  ::espn::HookPosts hook_posts_;  // main loop only
  void queue_hook_(PsString body);
  void hook_tick_();  // main loop: starts the next post, collects the last
  static void hook_task_fn_(void *arg);
  void hook_post_();  // on the hook task: one post
  // The board game's scores as they went by, for the halftime and final
  // tickers (score_log.h). The lists are in PSRAM, their text in internal RAM: up to
  // about 1 KB a game, and that again while ESPN has a lower score than the list.
  ::espn::ScoreLog score_log_;
  // The board game's win chance over game time, for the chart at halftime
  // and the final (win_chart.h): about 3 KB for four games, in PSRAM.
  ::espn::WinCharts &win_charts_{psram_object<::espn::WinCharts>()};
  // The board game's last play worth reading (row_text.h), and the row's
  // news so far: the page jumps to the news when it changes.
  ::espn::RowHold row_hold_;
  // What is happening in each basketball game on the board or among the
  // favorites (story.h), in PSRAM.
  ::espn::StoryBook stories_;
  // When the board game's win chance shows (row_text.h WinSwing): after a
  // score, a turnover or a big move, not on every turn of the row. In PSRAM.
  ::espn::WinSwing &win_swing_{psram_object<::espn::WinSwing>()};
  std::string row_news_;
  uint32_t row_news_n_{0};
  uint32_t row_story_n_{0}, row_play_n_{0};
  uint8_t row_jump_{0};
  // Hockey's latest goal per game, for the row under the clock: four games,
  // about 200 bytes, in PSRAM (sport_hockey.cpp).
  ::espn::GoalHolds &goal_holds_{psram_object<::espn::GoalHolds>()};

  ESPPreferenceObject pref_;
  Prefs prefs_{};
  ESPPreferenceObject pref2_;
  Prefs2 prefs2_{};
  // Switch every under a minute (startup.h kRotateSecondSteps), in a blob of
  // its own so Prefs2 keeps its size: seconds is 0 when the minutes in
  // Prefs2 rule, and Prefs2 holds a 1 while it is set, so firmware without
  // it switches every minute.
  struct PrefsRot {
    uint8_t seconds;
    uint8_t spare[3];
  } __attribute__((packed));
  static_assert(sizeof(PrefsRot) == 4,
                "PrefsRot is saved: a new size needs a new preference key or a migration, not a new number");
  // Switch every's own state, in PSRAM (psram_object) so the component in
  // internal RAM grows by one reference.
  struct RotateState {
    ESPPreferenceObject pref;
    PrefsRot prefs{};
    // Live games with Switch every under a minute: the games the last full
    // scan found, for the switches until the next one (best_game.h
    // rotate_list_fresh). Main loop only: copied into the job, never read by
    // the worker.
    ::espn::LiveList list;
    uint32_t list_ms{0};   // when that scan was applied, 0 for none
    uint32_t list_gen{0};  // generation_ then: a change of what the panel follows drops it
    // A switch under a minute that reads every league: when it started, and
    // how long the last one took (capped at 10 s). The next such switch
    // starts that much early (rotate_switch_ms_, best_game.h rotate_lead_ms).
    uint32_t scan_start_ms{0};
    uint32_t scan_ms{0};
    // A switch from that list reads no league first, so it keeps the board
    // it left until the new game's first read lands: that read failing (a
    // dropout) puts it back, as a failed league read keeps it at 1 minute.
    // Swapped in and out, so the game's strings move rather than copy.
    bool back{false};
    uint32_t back_gen{0};
    Schedule back_schedule;
    GameSnapshot back_game;
    uint32_t back_away_id{0};
    uint8_t back_away_rank{99}, back_home_rank{99};
    int back_fav{-1};
    // Live games: the game the board last read live, looked at now and then
    // once nothing is live (last_live.h).
    ::espn::LastLive last;
  };
  RotateState &rot_{psram_object<RotateState>()};
  // Team up (team_up.h, team_up.cpp): the panels on this network that share
  // the live games out and celebrate together. In PSRAM; TeamRun is made
  // when it is first turned on. Main loop only, all of it.
  struct TeamRun;
  struct TeamKeep {
    TeamRun *run{nullptr};
    ESPPreferenceObject pref;
    ::espn::TeamUp mode{::espn::TeamUp::OFF};
    bool word_set{false};
    bool answered{false};  // turned on, or Not now said (PrefsTeam)
  };
  TeamKeep &team_{psram_object<TeamKeep>()};
  // Sync with my TV (tv_delay.h, tv_delay.cpp). In PSRAM. Main loop only.
  struct TvKeep {
    ESPPreferenceObject pref;
    ::espn::TvHold hold;
    uint8_t saved{0};     // the delay in flash
    uint32_t steps{0};    // hold.steps() as last told
    int64_t tap{0};       // when the sync was last pressed, 0 for never or no clock then
    int64_t at{0};        // when its result came, the same way
  };
  TvKeep &tv_{psram_object<TvKeep>()};
  void load_tv_();
  void tv_tick_();  // from loop()
  bool tv_between_picks_() const;
  void tv_read_good_();
  void tv_changed_();
  void load_team_();
  void set_team_(int mode, const std::string *word, int answered = -1);  // -1 or null leaves that one as it is
  void team_tick_();   // from loop()
  void team_leave_();  // says goodbye to the others
  TeamRun *team_run_();
  bool team_open_();
  void team_hear_(uint32_t now, int64_t epoch);
  void team_settle_(uint32_t now, int64_t epoch);
  void team_send_(::espn::TeamNote &note, bool all = true);
  const char *team_name_() const;
  bool team_can_play_(uint32_t now);
  void team_take_(const ::espn::TeamNote &note, uint32_t now);
  void team_play_(uint32_t now);
  void team_score_(::espn::CelebPlan &celeb);
  void team_sample_(uint8_t league, uint32_t id, const ::espn::CelebPlan &plan);
  void team_say_(const ::espn::TeamScore &s, bool ours, uint32_t now);
  bool team_follows_(uint8_t league, uint32_t id) const;
  ::espn::GameClaim team_claim_() const;
  bool team_splits_() const;  // Split the games, with other panels here
  bool team_extra_() const;   // every live game is on another panel
  size_t team_card_() const;  // then the finals card this one shows now
  bool team_taken_(uint8_t league, const std::string &event, ::espn::ClaimRank rank) const;
  size_t team_free_() const;
  bool team_repick_(Job &j, uint32_t now);
  bool team_filter_(::espn::LiveList &live, bool part);
  void team_favorites_(std::vector<::espn::FavGame> &games) const;
  void team_state_(JsonObject doc) const;
  select::Select *mode_select_{nullptr};
  select::Select *playlist_select_{nullptr};
  ESPPreferenceObject pref3_;
  Prefs3 prefs3_{};
  ESPPreferenceObject pref4_;
  Prefs4 prefs4_{};
  ESPPreferenceObject pref6_;
  Prefs6 prefs6_{};
  // Install updates automatically (auto_update.h), run from loop().
  uint32_t auto_update_ms_{0};        // last look
  int64_t auto_update_check_s_{0};    // when it last asked for a read (clock seconds), 0 = not since boot
  int32_t auto_update_check_day_{0};  // the night of that read, for the log
  // When the updater last published an answer from the server with no error,
  // from any check (clock seconds), 0 = none since boot or since Follow beta
  // switched. Main loop only: the updater publishes from a defer.
  int64_t update_answered_s_{0};
  bool auto_update_waiting_{false};  // logged "waiting for the game" tonight
  int32_t auto_update_skipped_{0};   // the night it last logged skipping a rolled-back release
  // The install under way and the release that rolled back here, in its own
  // blob so Prefs6 keeps its size (auto_update.h, UpdateMark).
  ESPPreferenceObject update_mark_pref_;
  ::espn::UpdateMark update_mark_{};
  bool update_installing_{false};  // the update entity is installing, mark written
  bool covered_{false};            // set_covered()
  bool storage_move_said_{false};  // the screen says the storage area is being added
  uint32_t storage_move_ms_{0};    // say_ms_ of that banner
  // "Update ready" on the ticker (update_nudge.h), looked at with the above.
  ::espn::UpdateNudgeDay nudge_day_{};
  bool nudge_on_{false};         // the line is in the ticker
  bool update_important_{false};  // the release waiting is marked important
  void update_nudge_tick_();
  void settle_update_mark_();
  void move_scroll_scale_();
  void update_state_changed_();
  // The list the message card reads: the panel's own address.
  const std::string &msg_src_() const {
    return this->msg_url_;
  }
#ifdef GAMEDAY_BETA_CHANNEL
  http_request::HttpRequestUpdate *beta_update_{nullptr};
  const char *stable_source_{nullptr};
  const char *beta_source_{nullptr};
  ESPPreferenceObject beta_pref_;
  uint8_t follow_beta_{0};  // 1 = read the beta manifest
  bool channel_switched_{false};  // Follow beta switched; no manifest result since
  void apply_channel_();
  void forget_update_();
  void check_channel_result_();
  ::espn::UpdateCheck update_check_{::espn::UpdateCheck::DONE};  // auto_update.h; main loop only
  uint32_t update_check_ms_{0};                                  // when it started
  void set_update_check_(::espn::UpdateCheck c);
  // The panel's own manifest checks (update_check_due); main loop only.
  uint32_t update_every_ms_{0};
  uint32_t update_auto_ms_{0};          // millis() of the last one, 0 = none yet this boot
  bool update_auto_no_clock_{false};    // the first one ran before the clock was set
  void update_schedule_tick_();
#endif
  void auto_update_tick_();
  bool followed_game_live_() const;
  // The night schedule (night.h), its own blob. Loaded on first use, like
  // the power log, since guard_brightness() runs before setup().
  ESPPreferenceObject night_pref_;
  ::espn::NightPrefs night_{};
  bool night_loaded_{false};
  ::espn::Night night_now_{::espn::Night::DAY};
  int64_t night_skip_until_{0};  // night_skip_until(), 0 when no night is skipped
  void save_night_skip_();
  ::espn::NightLight night_light_;
  bool night_clock_seen_{false};  // night_tick_ has had a set clock
  bool night_turning_{false};     // the schedule or the wake is turning the light, for set_power()
  void save_night_light_();
  ::espn::NightBoot night_boot_;  // the light as the last run left it, until the time is known
  void night_hand_(bool on);
  void night_turn_(::espn::Night next);
  void night_turn_light_(bool on);
#ifdef USE_LVGL
  lv_obj_t *night_bye_box_{nullptr};
#endif
  // Live games: both sides of every game in progress at the last scan, so
  // a team or favorite changed between scans counts at once. A game of the
  // owner's that ends between scans keeps the panel lit until the next one,
  // which errs toward lit. A full college football Saturday is a few
  // hundred entries: PSRAM.
  struct LiveSide {
    uint32_t id;
    uint8_t league;
  };
  std::vector<LiveSide, PsramAllocator<LiveSide>> scan_live_sides_;
  // The leagues with a game on at the last scan, read first by the next one
  // (live_scan.h). Kept across a settings change: the games are still on.
  ::espn::LeagueMask scan_live_leagues_{0};
  // A scan that showed its first game early: what it had read, kept while
  // that game's own read runs, then handed to the job that reads the rest.
  struct ScanRest {
    uint8_t stage{0};  // 0 none, 1 the shown game's read is next, 2 the rest of the scan is next
    uint32_t generation{0};
    std::vector<League> leagues;
    ::espn::LiveList live;
    ::espn::FinalList finals;
    ::espn::PendingList pending;
    ::espn::LeagueMask scan_read{0};
    int64_t recap_now{0};
    int64_t next_kickoff{0};
    int64_t fav_kickoff{0};
    uint8_t fav_kick_league{0};
    bool scan_ok{false};
    bool want_finals{false};
  };
  ScanRest scan_rest_;
  // How long a game's turn lasts, in Live games and Alternate: Switch every,
  // and the owner's TV delay on top. A game's updates wait that long before
  // the first is up, so without it a turn no longer than the delay would end
  // with the game never having moved.
  int turn_s_() const { return this->rotate_s() + this->tv_delay(); }
  int live_switch_s_() const;  // the same as Live games keeps it (games_switch_s)
  // A Live games turn in ms on the plain timer, less the lead above.
  uint32_t rotate_switch_ms_(bool held, bool on_fav) const;
  // A switch from the kept list: the board it leaves, in rot_.back_*, and fav,
  // the fav_ entry whose game it was (-1 for none).
  void rotate_keep_back_(int fav);
  bool rotate_put_back_();   // its new game's first read failed: that board again
  void rotate_drop_back_();
  void keep_scan_rest_();         // main loop, after a job's answer was applied
  bool start_scan_rest_(Job &j);  // start_job_: the shown game's read, then the rest
  void load_night_();
  void set_night_(const ::espn::NightPrefs &p);
  void night_tick_();  // from loop(), every AUTO_UPDATE_TICK
  // Game-day wake (wake.h), its own blob, and its state, kept in RTC memory
  // through a restart. wake_clock_ is the clock between games, on the board
  // now (clock_fields_); wake_smart_ the Smart board between games, which
  // pages/smart_board.yaml puts up on the "smartboard" action; wake_fx_ an
  // effect between games, which fx_between_tick_ puts up; wake_fl_ the
  // Flights page between games, which pages/flights.yaml puts up on the
  // "flights" action; wake_wxp_ the Weather page between games, which
  // pages/weather.yaml puts up on the "weather" action.
  ESPPreferenceObject wake_pref_;
  ::espn::WakePrefs wake_{};
  ::espn::WakeState wake_state_{};
  bool wake_loaded_{false};
  bool wake_clock_{false};
  bool wake_smart_{false};
  bool wake_fx_{false};
  bool wake_fl_{false};
  bool wake_wxp_{false};
  bool power_on_{true};
  // Live games with Favorites take over: the next start of a favorite's
  // game from the last scan, 0 for none.
  int64_t take_kick_{0};
  uint8_t take_league_{0};  // take_kick_'s League
  void load_wake_();
  void set_wake_(const ::espn::WakePrefs &p);
  // The league of the owner's game while it is live, for its final's linger.
  League wake_league_{League::NFL};
  ::espn::WakeInputs wake_inputs_();
  void wake_tick_();  // from loop(), every AUTO_UPDATE_TICK
  void save_wake_state_();
  // The soonest start of a game of the owner's still ahead, 0 for none, and
  // into league, when one is found, that game's league.
  int64_t owner_next_kick_(int64_t now, League *league = nullptr) const;
  // The owner picked a team, a playlist or a mode: a game the wake lit the
  // panel for no longer turns it off if it is called off.
  void wake_owner_pick_();
  void wake_clock_fields_(UpdateFields &f);
  bool owner_team_(uint8_t league, uint32_t id) const;
  // What the wake and night rules read (wake.h WakeFacts): follow_facts_
  // fills what followed_live needs, wake_facts_ the rest but the next start.
  void follow_facts_(::espn::WakeFacts &f) const;
  ::espn::WakeFacts wake_facts_() const;
  ESPPreferenceObject pref7_;
  Prefs7 prefs7_{};
  ESPPreferenceObject pref8_;
  Prefs8 prefs8_{};
  ESPPreferenceObject pref9_;
  Prefs9 &prefs9_{psram_object<Prefs9>()};  // 292 bytes, in PSRAM
  // The select's options point into these, so they live as long as it does.
  std::vector<std::string> playlist_options_;
  // The team endpoint's answer for the fallback team (startup.h), so a boot can
  // skip that read and go straight to the scoreboard.
  ESPPreferenceObject team_cache_pref_;
  bool team_cache_tried_{false};     // one look per boot
  bool cache_unconfirmed_{false};    // schedule_ came from the cache and no poll has confirmed it
  std::string gone_event_;           // the last game ESPN didn't serve that the team was read again for
  bool load_team_cache_(const ::espn::Team *team);
  void save_team_cache_(const ::espn::Team *team);
  // Boot, before the first fetch: Wi-Fi is up but the clock is not set yet.
  void wait_for_clock_();
  // The epoch alone, not now().is_valid(): the loop asks several times a
  // pass, and now() works out the whole local time.
  bool clock_set_() const {
    return this->time_ != nullptr && (int64_t) this->time_->timestamp_now() >= ::espn::kClockSetEpoch;
  }
  uint32_t wifi_up_ms_{0};      // millis() when the loop first saw Wi-Fi this boot, 0 = not yet
  uint32_t sntp_asked_ms_{0};   // millis() of the last nudge to the time server, 0 = none since Wi-Fi came up
  uint32_t http_clock_ms_{0};   // millis() of the last Date header read, 0 = none since Wi-Fi came up
  bool clock_approx_{false};    // the clock came from ESPN's Date header and no time server has answered since
  bool time_server_answered_{false};  // a time server has set the clock this boot (on_time_sync)
  uint32_t clock_read_ms_{0};   // millis() when the Date header last set the clock, 0 = not this boot
  uint32_t clock_reread_ms_{0};  // millis() of the last read of it once the clock was set, 0 = none
  bool clock_reread_due_() const;
  bool clock_check_{false};     // the clock job running is clock_reread_due_()'s, not the boot's
  bool clock_wait_shown_{false};
  bool clock_late_shown_{false};  // the board has said why there is no clock since Wi-Fi came up
  // millis() since the loop saw Wi-Fi come up with no clock, 0 off Wi-Fi.
  uint32_t since_join_ms_() const;
  bool board_ready_{false};
  uint32_t board_pending_ms_{0};  // millis() of the last team change, 0 = waiting since boot
  void mark_board_ready_();
  std::string favorite_option_(uint8_t slot) const;
  // No team in that place, for a remote button. A button-only team is no
  // favorite of its own: its place counts as empty.
  bool fav_empty_(uint8_t slot) const {
    return this->fav_solo_(slot - 1) || this->favorite_option_(slot) == "None";
  }
  // Favorite Teams mode: one cached next-game card per set slot, in slot
  // order. The worker refreshes one entry per cycle; the main loop picks
  // which one the panel shows (favorites.h) and polls only that game.
  struct FavEntry {
    const ::espn::Team *team{nullptr};
    uint8_t slot{0};  // 1-4, the remote button
    Schedule sched;
    GameSnapshot game;
    uint32_t fetched_ms{0};  // last schedule attempt
    int64_t final_epoch{0};  // when the panel saw the game go final (fav_final_epoch), 0 if it was fetched final
    bool final_new{false};   // it went final off the board and hasn't been on it since (favorites.h)
    bool stale{false};       // released after a final: fetch the next game
    std::string stuck_event;  // a final the team endpoint kept naming: no minute-by-minute retries
    uint32_t stuck_ms{0};      // millis() when that back-off started
    uint32_t stuck_for_ms{0};  // and how long it lasts
    std::vector<Schedule> comps;  // soccer: reads per competition, as Job::comps
    int comp_next{-1};            // the cup read due next, -1 when none
    int64_t action_epoch{0};  // the last poll that found the game at its action, 0 = none
    uint32_t side_ms{0};      // the last poll while another favorite had the board, or look at its start
    uint32_t read_ms{0};      // when game was last read, on the board or off it (fav_old_news)
    uint8_t side_fails{0};    // those polls failed in a row (poll_timing.h, side_poll_wait_ms)
    uint8_t team_fails{0};    // team reads, or the read of the game they named, failed in a row (fav_retry_ms)
    uint8_t poll_fails{0};    // this game's polls failed in a row, with the board or without it
    bool gone{false};         // ESPN didn't serve this game and the team was read again for it, once
    uint32_t answered_ms{0};  // the last team read that worked, whatever it named, 0 for none
    // millis() a read of it didn't say everything, 0 once one does: the
    // look-ahead or a cup read failed, it hung, or the card is one Live games
    // kept. Rare planes wait for the next.
    uint32_t part_ms{0};
    bool solo{false};         // a button-only team (playlists.h): plays only while its button is in use
    ::espn::LastLive last;    // its game last read live, looked at now and then once it isn't
    // The next read is a short retry, not the six-hour refresh. A team read
    // that worked with a game read that failed leaves a schedule but no game
    // for it. Nothing else reads that game again (side polls skip a favorite
    // with no game, and the board's own poll needs it locked), so it counts
    // as missing too.
    bool missing() const {
      return !this->sched.valid || this->stale ||
             (!this->sched.event_id.empty() && this->game.event_id != this->sched.event_id);
    }
  };
  // A button-only entry that isn't the one in use: no favorite anywhere.
  bool fav_off_(const FavEntry &e) const { return e.solo && this->held_fav_() != (int) e.slot - 1; }
  // The favorite cards are ~1 KB each and internal heap is the panel's
  // scarcest resource: PSRAM (psram.h).
  using FavList = std::vector<FavEntry, PsramAllocator<FavEntry>>;
  FavList fav_;
  int fav_shown_{-1};
  // The ticker's other games (Strip, below), declared here because the
  // padding after fav_shown_ holds its pointer: the component is in
  // internal RAM, and every byte of it counts against the static budget.
  struct Strip;
  Strip &strip_{psram_object<Strip>()};
  int64_t fav_shown_since_{0};  // epoch seconds
  // What pick_favorite chose, and since when. The board shows it unless Jump
  // to the action put another favorite up for its action.
  int fav_base_{-1};
  int64_t fav_base_since_{0};
  std::string fav_banner_text_;
  uint32_t fav_banner_color_{0};
  // Other games' scores on the ticker (score_strip.h), in PSRAM. Main loop
  // only: the worker parses a day into job_.strip_games, and apply_strip_job_
  // copies it in here.
  struct Strip {
    ::espn::StripReads reads{};  // each followed league's day read
    ::espn::StripList games;
    uint32_t turn{0};       // the pass the ticker shows
    int32_t act{-1};        // the scroll's time into its lap at the last look; a drop is a lap's end
    uint32_t still_ms{0};   // a line that fits doesn't scroll: it turns on this clock
    uint32_t a{0}, b{0};    // the board's game's teams, which the strip leaves out
    bool board{false};      // the board shows a game, so the strip goes after its line
    uint32_t cuts{0};       // day reads stopped for the board's read, since boot
    lv_obj_t *lbl{nullptr};
    bool covered{false};  // the ticker is hidden for what covers the middle of the screen (ticker_cover_)
    float speed{NAN};
    PsString own;  // the board's own line as last drawn
    char line[::espn::kStripLine]{};  // the line with this pass's games, reused for each draw
  };
  size_t strip_leagues_(uint8_t out[::espn::kStripKept]) const;
  int strip_due_() const;  // a league whose day read is due, -1 for none
  void start_strip_job_(uint8_t league);
  void run_strip_job_();
  void apply_strip_job_();
  void strip_mark_(::espn::StripList &v) const;  // whose game is a favorite's, and the local start times
  void strip_remark_();                          // the favorites or the timezone changed
  void strip_board_(const GameSnapshot &g, bool shows_game);
  void ticker_put_();
  void strip_tick_();
  void ticker_cover_();
  // While a favorite has the board, the others that are live get a slower
  // poll of their own for the action, the score banner and a delayed start.
  // -1 when none is due.
  int fav_side_due_(uint32_t now, int64_t now_epoch) const;
  int fav_look_due_(uint32_t now, int64_t now_epoch) const;  // a game not started, due a look at its start
  ::espn::Splash fav_final_up_(int64_t now_epoch);  // a final that waited for its turn is up
  bool fav_released_(const FavEntry &e, uint32_t now, int64_t now_epoch) const;
  // Its team read is due. released: count it as missing its next game.
  bool fav_team_due_(const FavEntry &e, uint32_t now, bool released) const;
  bool fav_picked_() const;
  bool fav_part_due_(const FavEntry &e, uint32_t now) const;
  void fav_read_lost_();
  int fav_pinned_{-1};
  bool fav_locked_{false};
  uint32_t fav_poll_ms_{0};
  bool fav_polled_last_{false};  // the board's poll went after the last team read (team_read_first)
  void rebuild_favorites_(bool keep_cards);
  ::espn::FavRules fav_rules_() const;
  bool fav_final_then_game_() const;  // no card yet: a final, then another favorite's game
  std::vector<::espn::FavGame> fav_games_() const;
  const ::espn::LeagueInfo *season_league_(const FavEntry &e) const;  // null for one the season cards leave out
  ::espn::FavGame fav_game_(const FavEntry &e, int64_t now) const;
  // The other side of e's game is a favorite too.
  bool fav_rival_(const FavEntry &e) const;
  // Both sides of the board's game are favorites, and this read is the final
  // or the one on the left didn't score in it: whatever it shows celebrates
  // for either side.
  bool fav_rival_news_() const;
  bool fav_choose_(int64_t now_epoch);  // true when the shown entry changed
  void fav_no_event_(FavEntry &e, bool shown, int64_t now_epoch);
  const GameSnapshot &ha_game_() const;  // the game Home Assistant's sensors follow
  void start_fav_job_(uint32_t now);
  void apply_fav_job_(uint32_t now);
  int fav_last_live_due_(uint32_t now);  // the favorite whose last live game is due a look, -1 for none
  void take_fav_read_(int index, GameSnapshot &g, bool team_read, int lookahead, const ::espn::FavPollEffect &fx);
  // The followed live game's away team, or with Favorites take over the
  // favorite's side, so the favorite is the board's own team.
  uint32_t live_away_id_{0};
  // The followed live game's AP ranks from the scan (99 unranked), for the
  // upset alert between scans, and the game it last went up for. Away is the
  // side live_away_id_ names.
  uint8_t live_away_rank_{99}, live_home_rank_{99};
  std::string upset_event_;
  uint32_t live_started_ms_{0};   // when the current live game was picked,
                                  // or, in the fallback, when the last scan ran
  bool live_none_{false};         // last scan found nothing in progress
  // With nothing live, the wait until the next scan: up to the next kickoff.
  uint32_t live_rescan_ms_{2 * 60 * 1000};
  // A live mode with nothing live: the board shows favorite #1's card and
  // keeps scanning. The mode the owner picked does not change.
  bool live_fallback_{false};
  // That card went up from the panel's last read before a scan had answered
  // (show_kept_card_). Main loop only.
  bool live_kept_{false};
  // Favorites take over: on, with favorites to look for, in a live mode.
  // A sport playlist has it on for its own teams, whatever the switch says.
  bool take_over_() const {
    return (this->favorites_take_over() || this->sport_list_() != 0) && this->live_mode_() && !this->fav_.empty();
  }
  std::vector<::espn::FavRef> fav_refs_() const;
  int live_fav_{-1};          // the fav_ entry whose game took the board, -1 for none
  bool break_looked_{false};  // Pick the best game looked at this break and kept the game (rotate_due)
  int64_t take_scan_at_{0};   // epoch: scan then for a favorite's kickoff, 0 for none

  // The finals rotation (recap.h): a live mode with nothing live on a panel
  // with no team. Finals are kept across live spells and only re-read for a
  // day the panel has not seen; the cards are rebuilt from them.
  bool recap_on_{false};
  ::espn::RecapDays recap_days_;    // every league seen, newest day first
  ::espn::RecapCards recap_cards_;  // the leagues this mode reads; index into recap_days_
  size_t recap_step_{0};
  uint32_t recap_step_ms_{0};  // when the card on the board went up, 0 = none yet
  std::string recap_message_, recap_ticker_;
  int64_t recap_scan_next_{0};  // the last scan's next kickoff today, 0 for none
  // Per league with games, at its game_league_slot (leagues.h): the walks
  // back and forward (recap.h, RecapWalk), the kickoff the forward walk
  // found (0 for none) and its fwd_match: "BOS at NYR", the first game on
  // that day. A leaderboard league has no finals to walk. Main loop only.
  // In PSRAM: in the component each league with games took 48 bytes of
  // internal RAM.
  struct RecapLeague {
    ::espn::RecapWalk back, fwd;
    int64_t fwd_next{0};
    std::string fwd_match;
    // That game's round with a tournament row playing ("Rose Bowl"), "" for
    // none. Per league: a row reads the favorites' leagues too.
    char fwd_round[::espn::kTourneyRoundMax + 1]{};
  };
  using RecapLeagues = std::array<RecapLeague, ::espn::kGameLeagueCount>;
  RecapLeagues &recap_walks_{psram_object<RecapLeagues>()};
  uint32_t recap_key_{0};  // which games the finals and walks were read for (sport_list_finals_key)
  bool recap_top25_{false};  // college basketball's finals and walks are the Top 25's (every_league_)
  void recap_follow_list_();  // before each job: drops them when that changes
  bool recap_job_(Job &j, int64_t tnow);  // fills j with the next walk step, if any
  void apply_recap_job_();
  void recap_absorb_(const Job &j);  // a scan's finals, games to come and next kickoff
  // The next kickoff after today's games, and its matchup when known.
  int64_t recap_next_kickoff_(std::string *matchup = nullptr, const char **round = nullptr) const;
  // "college ", "NHL ", or "" when the mode reads several leagues: the word
  // in "No live NHL games".
  std::string live_word_() const;
  void recap_rebuild_();
  void recap_tick_();
  void recap_show_();

  // The board's games' leaders (game_leaders.h): each one's summary as read
  // at halftime or the final, and the tries for it.
  ::espn::LeadersBook &leaders_{psram_object<::espn::LeadersBook>()};
  ::espn::BoardTurns &board_turns_{psram_object<::espn::BoardTurns>()};  // main loop only
  Schedule &schedule_{psram_object<Schedule>()};  // in PSRAM
  uint32_t schedule_fetched_ms_{0};
  // Soccer: the fallback team's reads per competition (as Job::comps), the cup
  // read due next (-1 when none) and the last game seen to finish.
  std::vector<Schedule> comps_;
  int comp_next_{-1};
  std::string done_event_;
  // Refresh Now: re-read the team endpoint on the next cycle, whatever
  // the timestamp says. Cleared once that read succeeds, so a refresh
  // that fails on a flaky network is retried rather than dropped.
  bool force_schedule_{false};
  std::vector<::espn::Upcoming> upcoming_;  // next games after the one on the board
  ::espn::UpcomingDue upcoming_due_;  // when to read that list
  void upcoming_ended_(bool stopped, uint32_t now);  // a read of it ended, or was written off
  // The wait before the board's next cycle: the list's, or the game's own.
  uint32_t board_wait_() const;
  // Live games with nothing live: until the next look at the game last read
  // live, UINT32_MAX for none.
  uint32_t last_live_in_(uint32_t now) const;
  void apply_last_live_(uint32_t now);
  // True while the demo build's scripted game owns the board. Always false
  // in release firmware, so the checks on it compile away.
  bool demo_playing_() const {
#ifdef GAMEDAY_DEMO
    return this->demo_kind_ != 0 && !this->demo_gap_;
#else
    return false;
#endif
  }
#ifdef GAMEDAY_DEMO
  // demo.cpp
  struct DemoPrefs {
    uint32_t pro_home, pro_away;          // NFL ESPN ids, 0 = the default pick
    uint32_t college_home, college_away;  // NCAA ESPN ids, 0 = the default pick
    uint8_t madeup;                       // 1 = made-up teams, no logos
    uint8_t running;                      // the demo playing at power off, 0 = none
  } __attribute__((packed));
  static_assert(sizeof(DemoPrefs) == 18,
                "DemoPrefs is saved: a new size needs a new preference key or a migration, not a new number");
  ESPPreferenceObject demo_pref_;
  DemoPrefs demo_prefs_{};
  uint8_t demo_kind_{0};    // what is playing, 0 = off
  bool demo_gap_{false};    // between runs: the normal board's turn
  uint8_t demo_resume_{0};  // a demo to pick back up after boot
  uint8_t demo_step_{0};
  uint16_t demo_run_{0};  // runs started since boot, for the run's event id
  uint32_t demo_next_ms_{0};
  GameSnapshot demo_saved_game_, demo_saved_prev_;
  std::string demo_json_{"{}"};  // GET /gameday/demo, under state_mutex_
  void demo_setup_();
  bool demo_loop_();  // true while the scripted game owns the board
  void demo_tick_();
  void demo_show_step_(bool splash);
  void demo_badges_(UpdateFields &f) const;  // made-up teams: badges in the logo slots
  ::espn::DemoMatchup demo_matchup_(uint8_t kind) const;
  uint8_t demo_league_() const;
  void rebuild_demo_json_();
  void handle_demo_(AsyncWebServerRequest *request);
  void apply_demo_(const std::vector<std::pair<std::string, std::string>> &kv);
#endif
  GameSnapshot &game_{psram_object<GameSnapshot>()};  // PSRAM, as last_fields_
  GameSnapshot &prev_{psram_object<GameSnapshot>()};
  uint32_t post_since_ms_{0};
  uint32_t next_fetch_ms_{0};
  uint8_t misses_{0};
  ::espn::Backoff fail_run_;
  uint32_t backoff_since_ms_{0};
  uint32_t backoff_ms_{0};      // 0 = no wait running
  uint32_t last_good_ms_{0};  // millis() of the last successful game poll, 0 = never
  // ESPN itself answered that the team on the board has no game. Until it
  // has, an empty board after a failed read means ESPN could not be reached.
  bool no_game_confirmed_{false};
  // What an empty board says in place of "No upcoming game" (no_game_text),
  // for the board and for the page and the app. Empty when the board shows
  // a game, or its default or a live mode's words.
  std::string no_game_why_() const;
  // Whose problem it is when reads fail (trouble.h): what stands in the way
  // of the scores, and of the forecast while there is none to show.
  ::espn::Trouble score_trouble_() const;
  ::espn::Trouble wx_trouble_() const;
  // Says it again when the check's answer or the minutes left change it.
  void trouble_tick_();
  uint32_t trouble_said_() const;
  uint32_t trouble_shown_{0};
  ::espn::NetWatch net_;
  void net_failed_(bool enough);  // an ESPN read failed (NetWatch::failed)
  bool net_no_clock_{false};  // checked for having no clock since Wi-Fi came up
  uint32_t busy_since_ms_{0};  // millis() when the worker task was started
  uint32_t gave_up_ms_{0};     // millis() when the loop last wrote a worker off, 0 = never
  uint32_t deadline_ms_{0};    // the running job's job_deadline_ms_(), set as it starts
  uint32_t hold_logged_{0};    // the gave_up_ms_ whose hold (hold_for_written_off) was logged
  uint32_t worker_seq_{0};     // bumped when a worker is abandoned
  Job &job_{psram_object<Job>()};  // PSRAM, as last_fields_
  // Bumped by the main loop when what the board follows changes. Atomic, so
  // a worker in the middle of a many-read job can see it and stop early.
  std::atomic<uint32_t> generation_{0};
  // Set by the main loop when a settings change makes the job in flight
  // useless (job_moot_after_change); the worker stops at its next request,
  // and the season read mid-body. Cleared when a worker starts.
  std::atomic<bool> job_moot_{false};
  // millis() of the last change that cleared the board or asked for a
  // take-over scan, 0 for none: the board's reads go first (board_first).
  uint32_t board_first_ms_{0};
  // Bumped when take-over or the favorites change in Live games, so a job
  // that was running then ends in the scan they asked for.
  uint32_t take_asks_{0};
  bool busy_{false};
  bool selects_published_{false};
  // Set by the fetch task once its Job is filled in. Atomic, so the main
  // loop that sees it set also sees the Job.
  std::atomic<bool> job_done_{false};
  // Written by the fetch task, read by the main loop.
  std::atomic<uint64_t> espn_bytes_{0};
  std::atomic<uint32_t> espn_requests_{0};
  std::atomic<uint32_t> espn_conns_{0};  // connections those reads opened (/gameday/heap)
  // The last ESPN read through open_() (every read but logos and the probe).
  ::espn::ReadStatus espn_status_;

  // Sign-in Wi-Fi (captive.h). The probe runs on its own task, since it is
  // needed before the clock is set, when no fetch job runs. The task starts
  // with the first probe and then waits for the next, its stack in PSRAM: a
  // probe is one plain HTTP read and never touches flash.
  void captive_tick_();
  void set_captive_(bool on);
  void start_probe_();
  void run_probe_();
  static void probe_task_fn_(void *arg);
  StaticTask probe_task_;
  bool captive_{false};
  // The probe saw a sign-in page while ESPN reads were still fine: ESPN is
  // asked at once, and captive_ is set only if that read fails.
  bool captive_suspect_{false};
  uint32_t read_fails_{0};        // back_off_() calls this boot, main loop only
  uint32_t suspect_fails_mark_{0};
  bool probe_running_{false};     // main loop: a probe task is out
  bool probe_net_{false};         // that one checks the internet too (trouble.h); set before it starts
  bool probe_join_done_{false};   // probed since Wi-Fi last came up
  uint32_t probe_ms_{0};          // millis() the last probe started
  uint32_t probe_join_ms_{0};     // millis() Wi-Fi came up, 0 while it is down
  uint32_t probe_ok_mark_{0};     // espn_ok_reads_ when the last probe started
  std::atomic<const char *> probe_url_{::espn::kProbeUrl};
  // Written by the probe task, read by the main loop once probe_done_ is set.
  std::atomic<bool> probe_done_{false};
  std::atomic<uint8_t> probe_result_{0};
  std::atomic<bool> probe_heard_{false};  // anything answered the probe, even an error page
  std::atomic<uint8_t> probe_online_{0};   // ::espn::Net
  // Joined Wi-Fi that carries nothing: leave it once (captive.h, DeadLink).
  // Main loop only.
  ::espn::DeadLink dead_link_;
  bool dead_link_blocked_() const;
  bool reads_failing_(uint32_t now) const;
  // ESPN answered 200 over HTTPS (open_), from any task: the network is open,
  // whatever the probe said.
  std::atomic<uint32_t> espn_ok_reads_{0};
  // ESPN answered with any HTTP status (open_), from any task: the link
  // carries traffic. The dead-link check's mark (captive.h, DeadLink).
  std::atomic<uint32_t> espn_answers_{0};
  // The loop task, for its stack reading in /gameday/heap (set in setup()).
  TaskHandle_t loop_task_{nullptr};
  // The least stack any fetch task left untouched, read as each job ends; UINT32_MAX
  // until one has run.
  std::atomic<uint32_t> fetch_stack_low_{UINT32_MAX};
  // The same for the Wi-Fi check: written by the probe task after each
  // check, read by the web server task.
  std::atomic<uint32_t> probe_stack_low_{UINT32_MAX};
};

class UpdateTrigger : public Trigger<const UpdateFields &> {
 public:
  explicit UpdateTrigger(GamedayComponent *parent) {
    parent->add_on_update_callback([this](const UpdateFields &f) { this->trigger(f); });
  }
};

// Fire on the main loop when the game Home Assistant follows scores or ends
// (on_score, on_final), or on any of its events (on_game_event). The panel
// sends Home Assistant and the webhook these itself; the triggers are for a
// build's own YAML.
class ScoreTrigger : public Trigger<const ::espn::HaEvent &> {
 public:
  explicit ScoreTrigger(GamedayComponent *parent) {
    parent->add_on_ha_event_callback([this](const ::espn::HaEvent &e) {
      if (e.kind == ::espn::HaKind::SCORE)
        this->trigger(e);
    });
  }
};

class FinalTrigger : public Trigger<const ::espn::HaEvent &> {
 public:
  explicit FinalTrigger(GamedayComponent *parent) {
    parent->add_on_ha_event_callback([this](const ::espn::HaEvent &e) {
      if (e.kind == ::espn::HaKind::FINAL)
        this->trigger(e);
    });
  }
};

class GameEventTrigger : public Trigger<const ::espn::HaEvent &> {
 public:
  explicit GameEventTrigger(GamedayComponent *parent) {
    parent->add_on_ha_event_callback([this](const ::espn::HaEvent &e) { this->trigger(e); });
  }
};

// Fires on the main loop for POST /gameday/action?do=<name>.
class ActionTrigger : public Trigger<std::string> {
 public:
  explicit ActionTrigger(GamedayComponent *parent) {
    parent->add_on_action_callback([this](std::string name) { this->trigger(std::move(name)); });
  }
};

}  // namespace gameday
}  // namespace esphome
