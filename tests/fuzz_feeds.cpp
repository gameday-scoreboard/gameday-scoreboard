// Fuzz target: one input goes through every reader the panel runs outside
// ESPN's game documents: F1 (the weekend, the running order, the status and
// a driver's statistics, racing.h), NASCAR's races and points where it is
// switched on (racing_board.h), the weather (the town lookup, the
// forecast and a kickoff hour, weather.h), flights (the planes around home
// and a callsign's route, flights.h) and UFC (the card and a bout's details,
// ufc.h, how it ended, ufc_result.h, and a fighter's height, reach and age,
// ufc_week.h). Each is read through ByteSource, as gameday.cpp reads the reply,
// and what it reads goes on to what the panel builds from it: the F1 race and
// every scene and moment of its page, the weather page and card, the flights
// page, every bout of the UFC card on its board, through its result's splash
// and on the countdown and the tale of the tape before it, and the UFC page's
// messages.
// Each page draws at both widths
// into a buffer of exactly its size, so a pixel or a letter past the edge is
// a sanitizer report. See fuzz_main.cpp and the fuzz targets in the Makefile.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "flights.h"
#include "flights_page.h"
#include "flights_trip.h"
#include "nws.h"
#include "pirate.h"
#include "tomorrow_io.h"
#include "racing.h"
#include "racing_big.h"
#include "racing_board.h"
#include "racing_page.h"
#include "racing_show.h"
#include "ufc.h"
#include "ufc_column.h"
#include "ufc_page.h"
#include "ufc_result.h"
#include "ufc_splash.h"
#include "ufc_week.h"
#include "weather.h"
#include "weather_station.h"
#include "weather_page.h"

using namespace espn;

namespace {

// The reply as gameday.cpp's ContainerReader hands it to a ByteSource: a byte
// or a block at a time. Small blocks put the block edges inside tokens.
class ChunkSource : public ByteSource {
 public:
  ChunkSource(const uint8_t *data, size_t size, size_t chunk) : data_(data), size_(size), chunk_(chunk) {}
  size_t next_block(char *dst, size_t n) override {
    size_t take = std::min(std::min(n, this->chunk_), this->size_ - this->pos_);
    memcpy(dst, this->data_ + this->pos_, take);
    this->pos_ += take;
    return take;
  }

 private:
  const uint8_t *data_;
  size_t size_, chunk_, pos_{0};
};

// Every text a view holds ends inside its buffer.
template<size_t N> void check_text(const char (&s)[N], const char *what) {
  if (strnlen(s, N) == N) {
    fprintf(stderr, "%s has no end inside its %zu bytes\n", what, N);
    abort();
  }
}

// ---- F1 --------------------------------------------------------------------

// A frame of the panel's size, in a buffer of exactly that many pixels.
struct Canvas {
  std::vector<uint16_t> px;
  F1Frame f;
  Canvas(int w, int h) : px((size_t) w * h) {
    this->f.w = w;
    this->f.h = h;
    this->f.px = this->px.data();
  }
};

size_t f1_frame_sum(const F1Frame &f) {
  size_t n = f.nt;
  if (f.nt > kF1Texts) {
    fprintf(stderr, "F1 frame has %u texts, room for %u\n", (unsigned) f.nt, (unsigned) kF1Texts);
    abort();
  }
  for (uint8_t i = 0; i < f.nt; i++) {
    check_text(f.t[i].s, "an F1 text");
    n += strlen(f.t[i].s) + (size_t) f1_text_w(f.t[i].s, f.t[i].font);
  }
  return n;
}

// The next session's words, the way GamedayComponent::f1_draw builds them,
// in UTC: "SAT 2:00 PM" within six days, else "SUN DEC 6".
void f1_when(char *out, size_t n, int64_t at, int64_t now) {
  struct tm lt {};
  const time_t t = (time_t) at;
  char raw[24] = "";
  if (gmtime_r(&t, &lt) != nullptr)
    strftime(raw, sizeof(raw), at - now < 6 * 86400 ? "%a %l:%M %p" : "%a %b %e", &lt);
  size_t o = 0;
  for (size_t i = 0; raw[i] != '\0' && o + 1 < n; i++) {
    const char c = (char) toupper((unsigned char) raw[i]);
    if (c == ' ' && (o == 0 || out[o - 1] == ' '))
      continue;
    out[o++] = c;
  }
  out[o] = '\0';
}

// Every screen of the F1 page at every size: each scene, each moment the
// race queued and each kind at a few ages, between sessions, and a message.
size_t f1_draw_all(F1Race &r, const F1Weekend &w, int follow, uint32_t now_ms, int64_t now) {
  size_t n = 0;
  static const int kSizes[5][2] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}, {192, 64}};
  for (const auto &size : kSizes) {
    Canvas c(size[0], size[1]);
    F1PageState ps;
    F1Director d;
    F1PageIn in;
    in.race = &r;
    in.weekend = &w;
    in.dir = &d;
    in.outline = f1_generic_outline();
    in.follow = follow;
    in.now_ms = now_ms;
    in.live = true;
    const int s = f1_active(w, now);
    in.session = s >= 0 ? f1_session_word(w.s[s]) : "RACE";
    for (uint8_t sc = 0; sc <= (uint8_t) F1Scene::COUNT; sc++) {
      d.scene = (F1Scene) sc;
      n += (size_t) f1_page_draw(c.f, in, ps) + f1_frame_sum(c.f);
    }
    // The track map again a moment later, so the cars glide on a frame.
    d.scene = F1Scene::TRACK;
    in.now_ms = now_ms + 700;
    n += (size_t) f1_page_draw(c.f, in, ps) + f1_frame_sum(c.f);
    // And each look the owner can pick, so a bigger screen draws the timing tower.
    for (uint8_t look = 1; look < kF1LookPicks; look++) {
      in.look = look;
      n += (size_t) f1_page_draw(c.f, in, ps) + f1_frame_sum(c.f);
    }
    in.look = 0;
    in.now_ms = now_ms;
    std::vector<F1Moment> moments(r.moment, r.moment + r.nm);
    for (F1MomentKind k : {F1MomentKind::LIGHTS, F1MomentKind::OVERTAKE, F1MomentKind::FINISH}) {
      F1Moment m;
      m.kind = k;
      m.pos = 3;
      m.a = r.n > 3 ? r.car[2].id : 0;
      m.b = r.n > 3 ? r.car[3].id : 0;
      for (int i = 0; i < 3 && i < r.n; i++)
        m.podium[i] = r.car[i].id;
      moments.push_back(m);
    }
    for (const F1Moment &m : moments)
      for (uint32_t age : {0u, 6000u}) {
        d.playing = m;
        d.play_ms = now_ms - age;
        n += (size_t) f1_page_draw(c.f, in, ps) + f1_frame_sum(c.f);
      }
    d.playing = F1Moment{};
    // Between sessions: each session still to come, then the next Grand Prix.
    char when[24];
    for (uint8_t k = 0; k <= w.ns; k++) {
      F1PageIn idle;
      if (k < w.ns) {
        f1_when(when, sizeof(when), w.s[k].start, now);
        idle.next_title = w.name;
        idle.next_what = f1_session_word(w.s[k]);
        idle.next_in_s = w.s[k].start - now;
      } else {
        f1_when(when, sizeof(when), w.next_race, now);
        idle.next_title = w.next_name;
        idle.next_what = "RACE WEEKEND";
      }
      idle.next_when = when;
      n += (size_t) f1_page_draw(c.f, idle, ps) + f1_frame_sum(c.f);
    }
    F1PageIn msg;
    msg.msg_title = s >= 0 ? f1_session_word(w.s[s]) : "F1";
    msg.msg_sub = "Waiting for timing";
    n += (size_t) f1_page_draw(c.f, msg, ps) + f1_frame_sum(c.f);
  }
  return n;
}

// The race the reads build: a round before the start, then rounds with the
// order read (and the order with pairs swapped by the input, so overtakes
// happen) and every car's statistics, then the page's choices and frames.
size_t f1_run(const F1Weekend &w, bool week_ok, const F1Order &o, const F1Status &st, bool st_ok, const F1Stat &sx,
              uint8_t knobs, int64_t now) {
  size_t n = 0;
  const F1Weekend *wp = week_ok ? &w : nullptr;
  const int s = f1_active(w, now);
  n += (size_t) (s + 1) + (size_t) (f1_next_session(w, now) + 1) + f1_weekend_every(w, now);
  for (uint8_t i = 0; i < w.ns; i++)
    n += strlen(f1_session_word(w.s[i]));
  check_text(w.name, "the weekend's name");
  check_text(w.next_name, "the next Grand Prix's name");
  for (uint8_t i = 0; i < w.nn; i++)
    check_text(w.names[i].code, "a driver's code");

  F1Race r;
  const uint32_t comp = s >= 0 ? w.s[s].comp : 1;
  f1_begin(r, comp, s >= 0 ? w.s[s].kind : (knobs & 1) ? F1Kind::RACE : F1Kind::SPRINT);
  F1Status pre;
  uint32_t t = 1000, last_ok = 0;
  n += f1_apply_round(r, pre, o, wp, t, last_ok);
  last_ok = t;
  F1Status running = st;
  if (!st_ok) {
    running.state = F1State::IN;
    running.lap = 2;
  }
  F1Order swapped = o;
  for (uint8_t i = 0; i + 1 < swapped.n; i += 2)
    if ((knobs >> (i % 7)) & 1)
      std::swap(swapped.e[i].order, swapped.e[i + 1].order);
  const F1Order *orders[] = {&o, &swapped, &o};
  for (const F1Order *ord : orders) {
    t += kF1RoundMs + 85000;  // a lap a round, so laps and lap times move
    running.lap = (uint8_t) (running.lap < 249 ? running.lap + 1 : running.lap);
    n += f1_apply_round(r, running, *ord, wp, t, last_ok, r.n > 1 ? r.car[1].id : 0);
    last_ok = t;
    // Every car's statistics: the read as it came, then spaced down the
    // order, so the gaps and the laps down have something to show.
    uint32_t ids[kF1StatReads];
    const uint8_t want = f1_pick_reads(r, kF1AllScenes, (int) (knobs % 4) - 1, t, ids, kF1StatReads);
    F1StatMask mask = 0;
    for (uint8_t i = 0; i < want; i++) {
      F1Stat each = sx;
      if (sx.gap_ms >= 0 && (knobs & 2)) {
        const int64_t gap = (int64_t) sx.gap_ms * (i + 1);
        each.gap_ms = (int32_t) std::min<int64_t>(gap, 24 * 3600 * 1000 - 1);
      }
      f1_apply_stat(r, ids[i], each, t);
      f1_stat_mark(mask, i);
    }
    n += f1_stat_count(mask, want);
    n += f1_round_failed(true, st_ok, false, want, f1_stat_count(mask, want)) ? 1 : 0;
  }
  // Running out of statistics: the retirements.
  if (knobs & 32) {
    t += 4 * (kF1RoundMs + 85000);
    running.lap = (uint8_t) (running.lap < 245 ? running.lap + 4 : running.lap);
    f1_apply_status(r, running, t);
    if (r.n > 0)
      f1_apply_stat(r, r.car[r.n - 1].id, sx, t);
  }
  for (uint8_t i = 0; i < r.n; i++) {
    n += (size_t) (f1_gap(r, i) + 1) + f1_laps_down(r, i);
    check_text(r.car[i].code, "a car's code");
    check_text(r.car[i].num, "a car's number");
  }
  n += f1_leader_laps(r);
  const int follow = r.n > 0 ? f1_index_of(r, r.car[knobs % r.n].code) : -1;
  n += (size_t) (f1_pick_battle(r, t) + 1);
  for (uint8_t sc = 0; sc < (uint8_t) F1Scene::COUNT; sc++)
    n += f1_scene_fits(r, (F1Scene) sc, follow) ? 1 : 0;
  n += f1_over(w, s, r, last_ok) + f1_fresh(f1_over(w, s, r, last_ok), last_ok, t);
  // The director over a few minutes, every scene picked, moments on.
  F1Director d;
  F1Race played = r;
  for (uint32_t k = 0; k < 24; k++) {
    f1_direct(d, played, kF1AllScenes, true, follow, t + k * 5000);
    n += (size_t) d.scene + (size_t) d.playing.kind;
  }
  // The race as it is, the moments still queued; then the result.
  n += f1_draw_all(r, w, follow, t, now);
  F1Status done = running;
  done.state = F1State::POST;
  done.flag = F1Flag::CHECKER;
  f1_apply_status(r, done, t + 60000);
  n += f1_draw_all(r, w, follow, t + 60000, now);
  return n;
}

// ---- Weather ---------------------------------------------------------------

size_t wx_view_sum(const WxPageView &v, int w) {
  check_text(v.title, "the weather page's title");
  check_text(v.sub, "the weather page's line");
  check_text(v.temp, "the weather page's temperature");
  check_text(v.feels, "the weather page's feels like");
  check_text(v.words, "the weather page's words");
  check_text(v.line, "the weather page's line of facts");
  // Every fact fits the line; a live game is held to its own row, and the
  // high and low have a letter more on a 64 wide screen
  const size_t max = v.fact == WxFact::LIVE   ? (w >= 128 ? kWxRowWide : kWxRowNarrow)
                     : v.fact == WxFact::HILO ? wx_hilo_max(w)
                                              : wx_line_max(w);
  if (wx_letters(v.line) > max) {
    fprintf(stderr, "weather line too long for %d wide: %s\n", w, v.line);
    abort();
  }
  size_t n = (size_t) v.screen + (size_t) v.icon + v.night + strlen(v.title) + strlen(v.sub) + strlen(v.temp) +
             strlen(v.feels) + strlen(v.words) + strlen(v.line) + v.line_rgb + (size_t) v.fact + v.cols;
  for (const WxCol &c : v.col) {
    check_text(c.time, "a weather column's time");
    check_text(c.temp, "a weather column's temperature");
    check_text(c.pop, "a weather column's chance of rain");
    n += strlen(c.time) + strlen(c.temp) + strlen(c.pop) + c.on;
  }
  return n;
}

// The panel's clock for the page: now, then hours on either side of what the
// forecast holds (its first hour, its sunrise and sunset days), in local
// minutes as weather_view works them out. Those that don't fit an int32_t
// are left out: the panel's own clock never gets there.
std::vector<int32_t> wx_clocks(const WxForecast &f, int64_t now) {
  std::vector<int64_t> at = {now / 60, now / 60 + 18 * 60, now / 60 + 23 * 60 + 30};
  if (f.hour0 != 0)
    for (int64_t h : {-2, 0, 1, 5, 11, 30})
      at.push_back(((int64_t) f.hour0 + h) * 60 + 15);
  if (f.day0 != 0)
    for (int64_t m : {-60, 0, 7 * 60, 21 * 60 + 30, 1440 + 60})
      at.push_back((int64_t) f.day0 * 1440 + m);
  std::vector<int32_t> out;
  for (int64_t m : at)
    if (m > 0 && m < INT32_MAX)
      out.push_back((int32_t) m);
  return out;
}

constexpr int16_t kWxSizes[4][2] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}};

// The posters, whatever the readings, drawn inside the frame. They take far
// longer to draw than any other look, so each clock draws two frames, in F and
// C by turns: the next turn of the round, then its slide in or, two clocks in
// four, the poster at rest.
size_t wx_posters_run(const WxForecast &f, int64_t now, const int16_t (&size)[2], uint8_t knobs) {
  WxPageIn in;
  in.town = true;
  in.fresh = true;
  in.look = WxLook::POSTERS;
  in.w = size[0];
  in.h = size[1];
  in.fahrenheit = (knobs & 1) != 0;
  std::vector<uint16_t> px((size_t) in.w * in.h);
  F1Frame fr;
  fr.w = in.w;
  fr.h = in.h;
  fr.px = px.data();
  // From the first poster, whatever the input before this one left up
  WxpKeep &keep = wx_posters_keep(in.w, in.h);
  keep.up = false;
  keep.turns = 0;
  size_t n = 0;
  uint32_t at_ms = 0;
  unsigned clock = 0;
  for (int32_t now_min : wx_clocks(f, now)) {
    in.now_min = now_min;
    in.epoch = (int64_t) now_min * 60;
    in.fahrenheit = !in.fahrenheit;
    WxPageView v;
    wx_page_compose(in, f, v);
    if (v.screen != WxPageScreen::SKY)
      continue;
    WxsTexts out;
    wx_page_draw(fr, v, at_ms, out);
    // At rest from 900 ms on, when wxp_reading's `g` is 1
    wx_page_draw(fr, v, at_ms + ((clock++ & 2) != 0 ? kWxpSlideMs / 2 : 950), out);
    // Under kWxpAwayMs on, which would start the round over, with the turn up
    at_ms += 1000;
    keep.since = at_ms - kWxpTurnMs;
    n += px[0] + v.posters.have;
  }
  return n;
}

size_t wx_pages(const WxForecast &f, int64_t now, uint8_t knobs) {
  size_t n = 0;
  for (int32_t now_min : wx_clocks(f, now))
    for (int k = 0; k < 9; k++) {
      // Each screen size in F and C, then a message
      WxPageIn in;
      in.town = true;
      in.fresh = k < 8;
      in.trouble = (knobs & 8) != 0 ? Trouble::WEATHER : Trouble::NONE;
      in.fahrenheit = (k & 1) != 0;
      in.w = kWxSizes[(k >> 1) & 3][0];
      in.h = kWxSizes[(k >> 1) & 3][1];
      in.now_min = now_min;
      in.epoch = (int64_t) now_min * 60 + (knobs & 3) * 13;
      WxPageView v;
      wx_page_compose(in, f, v);
      n += wx_view_sum(v, in.w);
      // Held on each fact: it fits, and is never empty over the sky
      for (uint8_t hold = 1; hold < kWxHolds; hold++) {
        in.hold = (WxHold) hold;
        wx_page_compose(in, f, v);
        n += wx_view_sum(v, in.w);
        if (v.screen == WxPageScreen::SKY && v.line[0] == '\0') {
          fprintf(stderr, "weather line held on %d is empty\n", hold);
          abort();
        }
      }
      in.hold = WxHold::TURNS;
      // The big picture look: its feels like fits the 66 pixels beside the
      // picture on 128x64 and 256x64
      in.look = WxLook::BIG;
      wx_page_compose(in, f, v);
      n += wx_view_sum(v, in.w);
      if (v.screen == WxPageScreen::SKY && in.w >= 128 && in.h < 128 && wxs_text_w(v.feels, WxsFont::F12) > 66) {
        fprintf(stderr, "big picture feels like too wide: %s\n", v.feels);
        abort();
      }
      // The day ahead look: drawn whatever hours the read has, its labels
      // and the line inside the screen
      in.look = WxLook::DAY;
      wx_page_compose(in, f, v);
      n += wx_view_sum(v, in.w) + v.marks;
      if (v.screen == WxPageScreen::SKY && v.look == WxLook::DAY) {
        static uint16_t px[256 * 128];
        F1Frame fr;
        fr.w = in.w;
        fr.h = in.h;
        fr.px = px;
        WxsTexts out;
        wx_page_draw(fr, v, (uint32_t) (now_min & 0xFFFF) * 7u, out);
        for (uint8_t i = 0; i < out.n; i++)
          if (out.t[i].y < 0 || out.t[i].y + 8 > fr.h || out.t[i].x < 0 ||
              out.t[i].x + wxs_text_w(out.t[i].s, out.t[i].font) > fr.w) {
            fprintf(stderr, "day ahead text off the screen: %s at %d,%d\n", out.t[i].s, out.t[i].x, out.t[i].y);
            abort();
          }
        n += out.n;
      }
      in.look = WxLook::SKY;
      // Every fact the line takes turns on, not only the one up now
      const WxLine l = wx_line_facts(in, f);
      for (uint8_t i = 0; i < l.n; i++) {
        uint32_t rgb = 0;
        wx_fact_text(v.line, sizeof(v.line), rgb, l.fact[i], in, f);
        v.fact = l.fact[i];
        n += wx_view_sum(v, in.w) + rgb;
      }
    }
  return n;
}

size_t wx_run(const WxPlace &place, bool place_ok, const WxForecast &f, bool forecast_ok, const WxHour &h, bool hour_ok,
              uint8_t knobs, int64_t now) {
  size_t n = 0;
  const char *tz = (knobs & 4) ? "Europe/London" : "America/Chicago";
  if (place_ok) {
    n += place.name.size() + place.country.size();
    n += wx_card_text(true, "town", true, !place.name.empty()).size();
    n += forecast_url(place.lat, place.lon, tz).size() + hour_url(place.lat, place.lon, now).size();
    for (uint8_t unit = 0; unit < 3; unit++)
      n += wx_fahrenheit(unit, place.country, tz);
    n += wx_sun_down(now, place.lat, place.lon) + (size_t) (wx_venue_dark(now, place.name) + 1);
    float lat = 0, lon = 0;
    n += wx_state_spot(place.name, lat, lon);
  }
  if (hour_ok)
    for (bool fahrenheit : {false, true}) {
      const WxIcon icon = wx_icon(h.code, h.night);
      n += (size_t) icon + wx_ticker_text(h.t10, fahrenheit, wx_words(h.code, fahrenheit)).size();
      n += wx_ticker_temp(h.t10, fahrenheit).size();
    }
  if (!forecast_ok)
    return n;
  for (bool fahrenheit : {false, true}) {
    n += wx_temp_text(wx_deg(f.t10, fahrenheit)).size();
    n += wx_hilo_text(wx_deg(f.today.hi10, fahrenheit), wx_deg(f.today.lo10, fahrenheit)).size();
    for (const WxDay &d : f.next)
      n += strlen(weekday_text(d.wday)) + wx_hilo_text(wx_deg(d.hi10, fahrenheit), wx_deg(d.lo10, fahrenheit)).size();
    n += wx_ticker_text(f.t10, fahrenheit, wx_words(f.code, true)).size();
  }
  n += wx_pages(f, now, knobs);
  for (const auto &size : kWxSizes)
    n += wx_posters_run(f, now, size, knobs);
  // After midnight, until the next read: a day on, two, and one too many.
  for (int32_t ahead : {1, 2, 5}) {
    WxForecast rolled = f;
    const int64_t today = (int64_t) f.day0 + ahead;
    if (today > INT32_MAX)
      continue;
    n += wx_roll_day(rolled, (int32_t) today);
    if (rolled.valid)
      n += wx_pages(rolled, now + ahead * 86400, knobs);
  }
  return n;
}

// ---- Flights ---------------------------------------------------------------

size_t fl_view_sum(const FlView &v) {
  check_text(v.title, "the flights page's title");
  check_text(v.sub, "the flights page's line");
  check_text(v.call, "the flights card's callsign");
  check_text(v.airline, "the flights card's airline");
  check_text(v.line2, "the flights card's route");
  check_text(v.type, "the flights card's type");
  check_text(v.alt, "the flights card's altitude");
  check_text(v.speed, "the flights card's speed");
  check_text(v.where, "the flights card's distance");
  size_t n = (size_t) v.screen + strlen(v.title) + strlen(v.sub) + strlen(v.call) + strlen(v.airline) +
             strlen(v.line2) + strlen(v.type) + strlen(v.alt) + strlen(v.speed) + strlen(v.where) + v.rows;
  if (v.rows > kFlListRows) {
    fprintf(stderr, "the flights list has %u rows, room for %u\n", (unsigned) v.rows, (unsigned) kFlListRows);
    abort();
  }
  for (uint8_t i = 0; i < kFlListRows; i++) {
    check_text(v.row[i], "a flights list row");
    check_text(v.row2[i], "a flights list row's second line");
    n += strlen(v.row[i]) + strlen(v.row2[i]);
  }
  return n;
}

size_t fl_run(const Sky &read, bool sky_ok, const Route &route, bool route_ok, float home_lat, float home_lon,
              float radius_km, uint8_t knobs) {
  size_t n = 0;
  if (route_ok) {
    check_text(route.call, "a route's callsign");
    check_text(route.from, "a route's origin");
    check_text(route.to, "a route's destination");
    n += route_url(route.call).size() + strlen(route.from) + strlen(route.to);
  }
  if (!sky_ok)
    return n;
  if (read.n > kSkyMax) {
    fprintf(stderr, "the read kept %u planes, room for %zu\n", (unsigned) read.n, kSkyMax);
    abort();
  }
  n += read.heard + read.airborne;
  for (uint8_t i = 0; i < read.n; i++) {
    const Plane &p = read.p[i];
    check_text(p.hex, "a plane's address");
    check_text(p.call, "a plane's callsign");
    check_text(p.reg, "a plane's registration");
    check_text(p.type, "a plane's type");
    const Cpa c = plane_cpa(p);
    n += cpa_overhead(c) + strlen(plane_label(p)) + route_url(p.call).size() + airline_call(p.call);
    n += strlen(compass8(p.brg_deg)) + (size_t) (vrate_dir(p.vrate_fpm) + 1);
    if (route_ok)
      n += route_fits(route, p);
  }
  const FlRareMode mode = (FlRareMode) (knobs % kFlRareModes);
  const FlRareKind kind = (FlRareKind) (knobs / kFlRareModes % kFlRareKinds);
  const int first = pick_card(read, nullptr, mode, kind);
  // The page a while after the read: the planes moved on, nearest first,
  // the card kept if it is still there, and the route when it fits.
  for (float secs : {0.0f, 30.0f, 240.0f}) {
    Sky sky;
    for (uint8_t i = 0; i < read.n; i++) {
      Plane p = read.p[i];
      plane_advance(p, secs, home_lat, home_lon);
      if (p.dist_km <= radius_km)
        espn::detail::sky_insert(sky, p);
    }
    int card = -1;
    for (uint8_t i = 0; i < sky.n && first >= 0; i++)
      if (strcmp(sky.p[i].hex, read.p[first].hex) == 0)
        card = i;
    if (card < 0)
      card = pick_card(sky, first >= 0 ? read.p[first].hex : nullptr, mode, kind);
    const Route *r = card >= 0 && route_ok && route_fits(route, sky.p[card]) ? &route : nullptr;
    for (int k = 0; k < 8; k++) {
      FlPageIn in;
      in.home = true;
      in.fresh = true;
      in.radius = "10 mi";
      in.metric = (k & 1) != 0;
      in.wide = (k & 2) != 0;
      in.list_turn = (k & 4) != 0;
      FlView v;
      fl_compose(in, sky, card, r, v);
      n += fl_view_sum(v);
    }
    // The trip look's words for the plane on its route
    if (r != nullptr) {
      const FlTrip t = fl_trip(*r, sky.p[card]);
      char text[32];
      for (bool narrow : {false, true}) {
        n += strlen(fl_phase_text(text, sizeof(text), t, *r, narrow));
        n += strlen(fl_trip_line(text, sizeof(text), t, *r, narrow));
      }
    }
  }
  return n;
}

// ---- UFC -------------------------------------------------------------------

// The bout id a details document names, so parse_ufc_bout_from reads the
// fuzzed document as the board's bout (it refuses any other's): its "id",
// read the way ufc.h reads one.
uint32_t ufc_doc_id(const uint8_t *data, size_t size) {
  JsonDocument filter;
  filter["id"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, (const char *) data, size, DeserializationOption::Filter(filter),
                      DeserializationOption::NestingLimit(10)))
    return 0;
  return espn::detail::ufc_id(doc["id"]);
}

// A result's splash from start to end, then its line on the board
size_t ufc_splash(UfcCanvas &c, const UfcBout &b, const UfcResult &r) {
  UfcSplash s;
  s.bout = b.id;
  memcpy(s.red_before, b.red.record, sizeof(s.red_before));
  memcpy(s.blue_before, b.blue.record, sizeof(s.blue_before));
  size_t n = ufc_splash_due(UfcSplash{}, b, r);
  ufc_splash_cards(s, b, 0);
  for (uint32_t ms : {0u, 500u, 2000u, 8000u, 14000u})
    n += ufc_splash_draw(c, b, r, s, ms);
  UfcCard one;
  one.valid = true;
  one.n = 1;
  one.bout[0] = b;
  one.bout[0].state = UfcState::FINAL;
  UfcPageIn in;
  in.card = &one;
  in.bout = 0;
  in.result = &r;
  ufc_draw(c, in);
  return n;
}

// Every bout of the card on the board at both widths, in a buffer of exactly
// the panel's size, at the clocks around its start: with the details read
// for it, with the details of another bout, and with none. Then the page's
// messages, and what picks the bout and the reads.
size_t ufc_run(const UfcCard &card, bool card_ok, const UfcBoutInfo &info, bool info_ok, uint8_t knobs, int64_t now) {
  size_t n = 0;
  if (info_ok)
    check_text(info.segment, "a bout's card part");
  if (card_ok) {
    if (card.n > kUfcBouts) {
      fprintf(stderr, "the card kept %u bouts, room for %u\n", (unsigned) card.n, (unsigned) kUfcBouts);
      abort();
    }
    check_text(card.name, "the card's name");
    UfcFollow follow{};
    follow.cards = knobs % (uint8_t) UfcCards::COUNT;
    if (card.n > 0 && (knobs & 0x80) != 0)
      follow.fighter[0].id = card.bout[knobs % card.n].red.id;
    n += (size_t) (ufc_main(card) + 1) + (size_t) (ufc_pick(card, 0, follow) + 1) + ufc_underway(card) +
         ufc_every(card, now);
    if (card.n > 0)
      n += (size_t) (ufc_pick(card, card.bout[knobs % card.n].id, follow) + 1);
  }
  for (int w : {64, 128}) {
    std::vector<uint16_t> px((size_t) w * 64);
    UfcCanvas c{px.data(), w, 64, 0};
    for (uint8_t i = 0; card_ok && i < card.n; i++) {
      const UfcBout &b = card.bout[i];
      check_text(b.weight, "a bout's weight class");
      check_text(b.red.name, "a fighter's name");
      check_text(b.blue.name, "a fighter's name");
      check_text(b.red.record, "a fighter's record");
      check_text(b.blue.record, "a fighter's record");
      UfcBoutInfo own = info;
      own.bout = b.id;
      const UfcBoutInfo *infos[] = {info_ok ? &own : nullptr, info_ok ? &info : nullptr, nullptr};
      for (const UfcBoutInfo *in_info : infos) {
        UfcPageIn in;
        in.card = &card;
        in.bout = i;
        in.info = in_info;
        in.clock_s = ufc_clock_left(b, 1000, 1000 + (uint32_t) (knobs % 8) * 15000);
        in.when = (knobs & 1) ? "SAT 10:00 PM" : nullptr;
        ufc_draw(c, in);
        char t[48];
        ufc_state_text(t, sizeof(t), b, card, in.when);
        n += strlen(t) + strlen(ufc_place_text(card, i, in_info));
        ufc_big_text(t, sizeof(t), b, in.clock_s, in.result);
        n += strlen(t);
      }
    }
    // The 192x64 side column beside every bout, with a result for each
    UfcMethods how;
    for (uint8_t i = 0; card_ok && w == 64 && i < card.n; i++) {
      UfcResult r;
      r.bout = card.bout[i].id;
      r.method = (UfcMethod) ((knobs + i) % ((unsigned) UfcMethod::OTHER + 1));
      how.take(r);
      ufc_column_draw(c, card, i, how);
    }
    // The splash of every kind of result, on each of its screens
    for (uint8_t i = 0; card_ok && i < card.n; i++) {
      const UfcBout &b = card.bout[i];
      UfcResult r;
      r.bout = b.id;
      r.method = (UfcMethod) ((knobs + i) % ((unsigned) UfcMethod::OTHER + 1));
      memcpy(r.how, card.name, sizeof(r.how) < sizeof(card.name) ? sizeof(r.how) - 1 : sizeof(card.name) - 1);
      n += ufc_splash(c, b, r);
    }
    // The messages, and the canvas's own title when the card has a name
    UfcPageIn msg;
    msg.msg_title = "UFC";
    msg.msg_sub = card_ok && card.name[0] != '\0' ? card.name : "No fight data right now, trying again";
    ufc_draw(c, msg);
    msg.msg_sub = card_ok && card.n > 0 ? card.bout[0].weight : "";
    ufc_draw(c, msg);
    for (uint16_t p : px)
      n += p != 0;
  }
  return n;
}

// Every bout still to come on the countdown and the tape (ufc_week.h), at both
// widths: as far out as the clock says, days before it, on fight day in each
// scene's turn, and in its last second
size_t ufc_week_run(const UfcCard &card, const UfcBoutInfo *info, const UfcTape &red, const UfcTape &blue,
                    int64_t now) {
  size_t n = 0;
  for (int w : {64, 128}) {
    std::vector<uint16_t> px((size_t) w * 64);
    UfcCanvas c{px.data(), w, 64, 0};
    for (uint8_t i = 0; i < card.n; i++) {
      const int64_t at = card.bout[i].start;
      for (int64_t t : {now, at - 3 * 86400, at - 5 * 3600, at - 5 * 3600 + kUfcSceneS, at - 1}) {
        if (!ufc_before(card, i, t))
          continue;
        UfcWeekIn in;
        in.card = &card;
        in.bout = i;
        in.info = info;
        in.red = &red;
        in.blue = &blue;
        in.now = t;
        ufc_week_draw(c, in);
      }
    }
    for (uint16_t p : px)
      n += p != 0;
  }
  return n;
}

#if RACING_BOARDS()
// The page at every size: with the race the scoreboard has on, or one made of
// the order alone, partway through every scene of a race and each thing that
// takes turns once it is over.
size_t board_run(const BoardSeries &series, const F1Weekend &w, bool week_ok, F1Order o, F1Status st,
                 const BoardPoints &pts, uint8_t knobs, int64_t now) {
  static const int kSizes[5][2] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}, {192, 64}};
  size_t n = (size_t) board_last_over(w) + (size_t) board_points_old(w, 1);
  check_text(w.name, "the race's name");
  for (uint8_t i = 0; i < w.nn; i++)
    check_text(w.names[i].code, "a driver's name");
  for (const BoardPoint &p : pts.row)
    check_text(p.name, "a name in the points");
  F1Weekend later = w;
  for (F1Session &x : later.s)
    x.state = F1State::POST;
  board_keep_ended(w, later, now, knobs * 10000u);
  n += board_lost_races(w, F1Weekend{}, now);
  const int s = f1_active(w, now);
  F1Race r;
  f1_begin(r, s >= 0 ? w.s[s].comp : 1, F1Kind::RACE);
  board_drop_unplaced(o);
  board_stopped(st);
  f1_apply_round(r, st, o, week_ok ? &w : nullptr, 1000, 0);
  uint16_t top = 0;
  BoardIn b;
  b.series = &series;
  b.race = s >= 0 ? w.s[s].name : "";
  b.points = &pts;
  b.since_ms = board_since(1000, top, knobs & 1, r.lap, true, 1000, knobs * 100000u);
  F1PageIn in;
  in.race = &r;
  in.weekend = &w;
  in.follow = r.n > 0 ? knobs % r.n : -1;
  const int next = f1_next_session(w, now);
  if (next >= 0) {
    in.next_title = w.s[next].name;
    in.next_in_s = w.s[next].start - now;
  }
  F1PageState ps;
  const auto show = std::make_unique<ShowState>();  // one for every size, on the heap, where a write past it shows
  for (const auto &size : kSizes) {
    Canvas c(size[0], size[1]);
    for (bool live : {true, false})
      for (uint32_t ms = 100u * (knobs % 90); ms < 45000; ms += 9000) {
        in.live = live;
        in.now_ms = ms;
        board_page_draw(c.f, in, b, r.n > 0 ? r.car[0].id : 0, ps, *show, ms);
        n += f1_frame_sum(c.f);
      }
  }
  return n;
}
#endif

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  // The clock the readers run on: 2026-11-29 16:41 UTC, when the F1 seed's
  // weekend was recorded, with its race running.
  const int64_t now = 1795970460;
  volatile size_t sink = 0;
  const size_t chunk = size > 0 ? 1 + data[0] % 64 : 1;
  const uint8_t knobs = size > 1 ? data[size - 1] : 0;

  // F1
  F1Weekend week;
  F1Order order;
  F1Status status;
  F1Stat stat;
  bool week_ok, order_ok, status_ok, stat_ok;
  {
    ChunkSource s(data, size, chunk);
    week_ok = parse_f1_weekend_from(s, now, week);
  }
  {
    ChunkSource s(data, size, chunk);
    order_ok = parse_f1_order_from(s, order);
  }
  {
    ChunkSource s(data, size, chunk);
    status_ok = parse_f1_status_from(s, status);
  }
  {
    ChunkSource s(data, size, chunk);
    stat_ok = parse_f1_stat_from(s, stat);
  }
  // The race and its page, when any of them read: the weather's and the
  // flights' documents read as none of these, and drawing every frame of an
  // empty race for each would only slow the fuzzer down.
  if (week_ok || order_ok || status_ok || stat_ok)
    sink = sink + f1_run(week, week_ok, order, status, status_ok, stat, knobs, now);

#if RACING_BOARDS()
  // Each series, on the afternoon of a race the seeds have
  for (const BoardSeries *series : kBoardSeries) {
    const int64_t then = series->up == SportUp::NASCAR ? 1803238080 : 1779645600;
    F1Weekend races;
    BoardPoints points;
    ChunkSource a(data, size, chunk), b(data, size, chunk);
    const bool races_ok = parse_board_races_from(a, then, races, *series);
    if (parse_board_points_from(b, 4351, points) || races_ok || order_ok || status_ok)
      sink = sink + board_run(*series, races, races_ok, order, status, points, knobs, then);
  }
#endif

  // Weather
  WxPlace place;
  WxForecast forecast;
  WxHour hour;
  bool place_ok, forecast_ok, hour_ok;
  {
    ChunkSource s(data, size, chunk);
    place_ok = parse_geocode_from(s, place);
  }
  {
    ChunkSource s(data, size, chunk);
    forecast_ok = parse_forecast_from(s, forecast);
  }
  {
    ChunkSource s(data, size, chunk);
    hour_ok = parse_hour_from(s, hour);
  }
  {
    // The clock the seed's reports were recorded at
    ChunkSource s(data, size, chunk);
    WxStation station;
    const int64_t then = 1797999240;
    if (parse_stations_from(s, 29.99f, -90.24f, then, station) && station.valid && forecast_ok)
      forecast = wx_with_station(forecast, station, then);
    sink = sink + station.code + (size_t) station.km;
  }
  // Pirate Weather's, all of it, in place of Open-Meteo's
  {
    ChunkSource s(data, size, chunk);
    if (parse_pirate_from(s, 39.06f, -108.57f, 1694524740, forecast, [](int64_t) { return (int32_t) -6 * 3600; }))
      forecast_ok = true;
  }
  {
    ChunkSource s(data, size, chunk);
    if (parse_tomorrow_from(s, 25.77f, -80.19f, 1650161770, forecast, [](int64_t) { return (int32_t) -4 * 3600; }))
      forecast_ok = true;
  }
  // The National Weather Service's days, over the forecast's own
  NwsGrid grid;
  NwsDays days;
  {
    ChunkSource s(data, size, chunk);
    if (parse_nws_grid_from(s, grid))
      sink = sink + nws_days_url(grid).size();
  }
  {
    ChunkSource s(data, size, chunk);
    if (parse_nws_days_from(s, days)) {
      nws_keep_today(days, days);
      forecast.day0 = days.day0 + (knobs & 3);
      wx_use_nws(forecast, days);
    }
  }
  {
    ChunkSource s(data, size, chunk);
    if (parse_nws_hour_from(s, now, hour))
      hour_ok = true;
  }
  sink = sink + wx_run(place, place_ok, forecast, forecast_ok, hour, hour_ok, knobs, now);

  // Flights, around the town the lookup found, else the seed's home (DFW).
  const bool found = place_ok && !place.name.empty();
  const float home_lat = found ? place.lat : 32.96f, home_lon = found ? place.lon : -96.99f;
  const float radius_km = fl_radius_km((uint8_t) (knobs % kFlRadiusSteps), (knobs & 16) != 0);
  Sky sky;
  Route route;
  bool sky_ok, route_ok;
  {
    ChunkSource s(data, size, chunk);
    sky_ok = parse_sky_from(s, home_lat, home_lon, radius_km, sky);
  }
  {
    ChunkSource s(data, size, chunk);
    route_ok = parse_route_from(s, route);
  }
  sink = sink + fl_run(sky, sky_ok, route, route_ok, home_lat, home_lon, radius_km, knobs);

  // UFC: the card, a bout's details and a fighter's tape
  UfcCard card;
  UfcBoutInfo info;
  bool card_ok, info_ok;
  {
    ChunkSource s(data, size, chunk);
    card_ok = parse_ufc_card_from(s, card);
  }
  {
    ChunkSource s(data, size, chunk);
    info_ok = parse_ufc_bout_from(s, ufc_doc_id(data, size), info);
  }
  if (card_ok)
    ufc_clock_from(card, UfcCard{}, 1000);
  if (card_ok || info_ok)
    sink = sink + ufc_run(card, card_ok, info, info_ok, knobs, now);
  UfcTape tape;
  bool tape_ok;
  {
    ChunkSource s(data, size, chunk);
    tape_ok = parse_ufc_tape_from(s, ufc_doc_id(data, size), tape);
  }
  // A fuzzed card with the widest tape the reader lets through, and a fuzzed
  // tape on a card of one bout
  if (card_ok) {
    const UfcTape widest{1, 989, 95, 99};
    sink = sink + ufc_week_run(card, info_ok ? &info : nullptr, (knobs & 1) ? widest : tape, widest, now);
  }
  if (tape_ok) {
    UfcCard one;
    one.n = 1;
    one.bout[0].start = now + 4 * 3600;
    sink = sink + ufc_week_run(one, nullptr, tape, tape, now);
  }

  // And how a bout ended, on the splash of one that went to the judges
  UfcResult result;
  bool result_ok;
  {
    ChunkSource s(data, size, chunk);
    result_ok = parse_ufc_result_from(s, 7, result);
  }
  if (result_ok) {
    check_text(result.how, "how a bout ended");
    UfcBout b;
    b.id = 7;
    b.state = UfcState::FINAL;
    b.round = 1 + knobs % 5;
    b.clock_s = 300;
    strcpy(b.red.name, "MACHADO GARRY");
    strcpy(b.red.record, "15-10-2");
    b.red.winner = (knobs & 8) != 0;
    for (int i = 0; i < 3; i++)
      b.red.judge[i] = b.blue.judge[i] = 48;
    for (int w : {64, 128}) {
      std::vector<uint16_t> px((size_t) w * 64);
      UfcCanvas c{px.data(), w, 64, 0};
      sink = sink + ufc_splash(c, b, result);
    }
  }
  (void) sink;
  return 0;
}
