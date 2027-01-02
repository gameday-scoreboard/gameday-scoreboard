// Memory each ESPN read takes, for the CI budget (firmware/budget.json).
// Runs every parser the panel uses over a fixture like the read it stands for
// and prints, per case, as JSON:
//   json   the most bytes the JSON documents (filter and parse) held at once,
//          through the allocator the firmware points at PSRAM
//   heap   the most bytes everything else held at once through operator new
//          (the result vectors and strings), which on the panel come out of
//          internal RAM. Lists on PsramAllocator (a scan's) count in neither.
//   allocs how many blocks a repeat of the read takes through operator new. A
//          game poll runs every few seconds, so each one is asked for and
//          given back thousands of times a day; more than kMaxAllocs fails.
// These are host figures (64-bit pointers, glibc), larger than the panel's,
// and the same on every run of the same code, so CI can compare them with a
// budget and with the base branch. scripts/size_budget.py reads the output.
//   make -C tests heap
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <new>
#include <sstream>
#include <string>
#include <vector>

#include "catchup.h"
#include "champ_card.h"
#include "espn_parse.h"
#include "espn_parse_impl.h"
#include "flights.h"
#include "game_leaders.h"
#include "golf_course.h"
#include "golf_scores.h"
#include "golf_status.h"
#include "nws.h"
#include "pirate.h"
#include "tomorrow_io.h"
#include "racing.h"
#include "racing_board.h"
#include "ufc.h"
#include "ufc_result.h"
#include "ufc_week.h"
#include "weather.h"
#include "weather_station.h"

using namespace espn;

// ---- byte counting -------------------------------------------------------------

// Every block carries its size in front, so a free knows what it gives back.
static const size_t kHead = alignof(std::max_align_t);

struct Counter {
  size_t live = 0;
  size_t peak = 0;
  size_t allocs = 0;  // how many blocks were asked for
  void add(size_t n) {
    allocs++;
    live += n;
    if (live > peak)
      peak = live;
  }
  void sub(size_t n) { live -= n; }
  void reset() { peak = live; }
};

static Counter heap_count;  // operator new
static Counter json_count;  // the JSON allocator

static void *counted_alloc(Counter &c, size_t n) {
  char *p = static_cast<char *>(malloc(n + kHead));
  if (p == nullptr)
    return nullptr;
  *reinterpret_cast<size_t *>(p) = n;
  c.add(n);
  return p + kHead;
}

static void counted_free(Counter &c, void *ptr) {
  if (ptr == nullptr)
    return;
  char *p = static_cast<char *>(ptr) - kHead;
  c.sub(*reinterpret_cast<size_t *>(p));
  free(p);
}

static void *counted_realloc(Counter &c, void *ptr, size_t n) {
  if (ptr == nullptr)
    return counted_alloc(c, n);
  char *p = static_cast<char *>(ptr) - kHead;
  size_t old = *reinterpret_cast<size_t *>(p);
  char *q = static_cast<char *>(realloc(p, n + kHead));
  if (q == nullptr)
    return nullptr;
  *reinterpret_cast<size_t *>(q) = n;
  c.sub(old);
  c.add(n);
  return q + kHead;
}

void *operator new(size_t n) {
  void *p = counted_alloc(heap_count, n);
  if (p == nullptr)
    throw std::bad_alloc();
  return p;
}
void *operator new[](size_t n) { return operator new(n); }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return counted_alloc(heap_count, n); }
void *operator new[](size_t n, const std::nothrow_t &) noexcept { return counted_alloc(heap_count, n); }
void operator delete(void *p) noexcept { counted_free(heap_count, p); }
void operator delete[](void *p) noexcept { counted_free(heap_count, p); }
void operator delete(void *p, size_t) noexcept { counted_free(heap_count, p); }
void operator delete[](void *p, size_t) noexcept { counted_free(heap_count, p); }

struct JsonCounter : ArduinoJson::Allocator {
  void *allocate(size_t n) override { return counted_alloc(json_count, n); }
  void deallocate(void *p) override { counted_free(json_count, p); }
  void *reallocate(void *p, size_t n) override { return counted_realloc(json_count, p, n); }
};

// ---- cases ---------------------------------------------------------------------

static std::string slurp(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static int failures = 0;
static bool first = true;

// The most blocks a repeat of a read may take, two or three over what each
// took on 2026-12-23. A read not listed here may take kFewAllocs.
static const size_t kFewAllocs = 2;
static const struct {
  const char *name;
  size_t max;
} kMaxAllocs[] = {
    {"scan_ncaa_live", 39}, {"scan_ncaa_day", 7},    {"scan_nba_day", 4},       {"scan_nhl_day", 6},
    {"poll_ncaa_scoreboard", 8}, {"poll_nfl_event", 11}, {"poll_mlb_event", 9}, {"poll_nba_event", 9},
    {"poll_nhl_event", 10}, {"poll_soccer_event", 17}, {"summary_nfl", 8},      {"summary_mlb", 228},
    {"poll_golf", 15},      {"poll_golf_field", 38}, {"schedule_nfl", 5},     {"champ_road", 9},       {"summary_scores", 18},  // two for each score, once for a replay
};

static size_t max_allocs(const char *name) {
  for (const auto &m : kMaxAllocs)
    if (strcmp(m.name, name) == 0)
      return m.max;
  return kFewAllocs;
}

// Runs one read with the input already in memory (the panel streams it, so
// the input is not counted) and prints its two peaks, then runs it again for
// the block count: a poll fills the same game every time, so its strings
// already have room by then.
template<typename F> static void measure(const char *name, F read) {
  heap_count.reset();
  json_count.reset();
  size_t heap_before = heap_count.live, json_before = json_count.live;
  bool ok = read();
  const size_t json = json_count.peak - json_before, heap = heap_count.peak - heap_before;
  const size_t allocs_before = heap_count.allocs;
  ok = read() && ok;
  const size_t allocs = heap_count.allocs - allocs_before;
  if (!ok) {
    fprintf(stderr, "heap_budget: %s did not parse\n", name);
    failures++;
  }
  if (allocs > max_allocs(name)) {
    fprintf(stderr, "heap_budget: %s took %zu blocks of internal RAM, over its %zu (kMaxAllocs)\n", name, allocs,
            max_allocs(name));
    failures++;
  }
  printf("%s\n  \"%s\": {\"json\": %zu, \"heap\": %zu, \"allocs\": %zu}", first ? "" : ",", name, json, heap, allocs);
  first = false;
}

// The live rotation's scan of one league's day: live games, finals and the
// games still to come, as GamedayComponent::scan_live_() reads it.
static void scan(const char *name, const std::string &file) {
  std::string json = slurp("fixtures/" + file);
  measure(name, [&] {
    LiveList live;
    FinalList finals;
    PendingList pending;
    int64_t next = 0;
    return parse_live_games(json, live, &next, &finals, &pending);
  });
}

// A single-event game poll. The tracked team is the event's first competitor.
static void event(const char *name, const std::string &file, Sport sport) {
  std::string json = slurp("fixtures/" + file);
  JsonDocument doc;
  deserializeJson(doc, json);
  std::string event_id = doc["id"] | "";
  uint32_t team = (uint32_t) atol(doc["competitions"][0]["competitors"][0]["id"] | "0");
  doc.clear();
  doc.shrinkToFit();
  GameSnapshot g;
  measure(name, [&] {
    return parse_event(json, sport, team, g, event_id);
  });
}

// The game summary read at halftime and the final. The tracked team is the
// header's first competitor.
static void summary(const char *name, const std::string &file, Sport sport) {
  std::string json = slurp("fixtures/" + file);
  JsonDocument doc;
  deserializeJson(doc, json, DeserializationOption::NestingLimit(40));  // the header nests past the default
  std::string event_id = doc["header"]["id"] | "";
  uint32_t team = (uint32_t) atol(doc["header"]["competitions"][0]["competitors"][0]["id"] | "0");
  doc.clear();
  doc.shrinkToFit();
  measure(name, [&] {
    GameLeaders l;
    return parse_summary(json, sport, team, event_id, LeadersStage::FINAL, l) && l.any();
  });
}

int main() {
  JsonCounter json_alloc;
  set_json_allocator(&json_alloc);
  printf("{");

  scan("scan_ncaa_live", "scoreboard_ncaa_live.json");
  scan("scan_ncaa_day", "day_ncaa_20261017.json");
  scan("scan_nba_day", "day_nba_20261015.json");
  scan("scan_mlb_day", "day_mlb_20261012.json");
  scan("scan_nhl_day", "day_nhl_20261009.json");
  scan("scan_soccer_day", "day_bra_20261012.json");

  // A college football game poll reads the whole day's scoreboard.
  {
    std::string json = slurp("fixtures/scoreboard_ncaa_live.json");
    measure("poll_ncaa_scoreboard", [&] {
      GameSnapshot g;
      return parse_scoreboard(json, std::string("401858433"), 68, g);
    });
  }
  event("poll_nfl_event", "event_nfl_pre.json", Sport::FOOTBALL);
  event("poll_mlb_event", "event_mlb_top.json", Sport::BASEBALL);
  event("poll_nba_event", "event_nba_live.json", Sport::BASKETBALL);
  event("poll_nhl_event", "event_nhl_live.json", Sport::HOCKEY);
  event("poll_soccer_event", "event_soccer_second_half.json", Sport::SOCCER);

  // The game summary at halftime and the final (game_leaders.h), 400 KB to
  // 1.2 MB on the wire; the fixtures keep its header, leaders and box score.
  summary("summary_nfl", "summary_nfl_final.json", Sport::FOOTBALL);
  summary("summary_nba", "summary_nba_final.json", Sport::BASKETBALL);
  summary("summary_nhl", "summary_nhl_final.json", Sport::HOCKEY);
  summary("summary_mlb", "summary_mlb_final.json", Sport::BASEBALL);
  {
    // The same document read for its scores, for What did I miss (catchup.h)
    struct StringSource : ByteSource {
      const std::string &s;
      size_t at{0};
      explicit StringSource(const std::string &str) : s(str) {}
      size_t next_block(char *dst, size_t n) override {
        const size_t k = std::min(n, this->s.size() - this->at);
        memcpy(dst, this->s.data() + this->at, k);
        this->at += k;
        return k;
      }
    };
    std::string json = slurp("fixtures/summary_ncaa_title.json");
    measure("summary_scores", [&] {
      CatchUp c;
      StringSource src(json);
      return parse_catchup_from(src, "401769076", true, c) && c.n == 8;
    });
  }

  {
    std::string json = slurp("fixtures/team_nfl_dal.json");
    measure("team_nfl", [&] {
      Schedule s;
      return parse_team(json, League::NFL, s);
    });
  }
  {
    std::string json = slurp("fixtures/day_ncaa_20261017.json");
    measure("team_day_ncaa", [&] {
      Schedule s;
      return parse_team_game(json, 251, std::string(), s) == 1;
    });
  }
  {
    std::string json = slurp("fixtures/rankings_cfb_20261025.json");
    measure("rankings_ncaa", [&] {
      Poll p;
      return parse_rankings(json, p);
    });
  }
  {
    // A golf tour's whole leaderboard document (golf.h): the PGA Tour's, the
    // biggest of the three, at its full 592 KB (The RSM Classic's 147-man
    // field on 2026-11-21), with two followed golfers pinned.
    std::string json = slurp("fixtures/scoreboard_pga_20261121_suspended.json");
    measure("poll_golf", [&] {
      GolfBoard b;
      const uint32_t favs[] = {5077389, 4426182};
      return parse_golf(json, League::PGA, favs, 2, b);
    });
    // The same read with Moments on keeps the whole field (in PSRAM) for
    // golf_moments.h.
    measure("poll_golf_field", [&] {
      GolfBoard b;
      const uint32_t favs[] = {5077389, 4426182};
      return parse_golf(json, League::PGA, favs, 2, b, true);
    });
  }
  // The weather card's reads from Open-Meteo (weather.h): the town's lookup,
  // once per town, and the forecast every half hour (with the Weather
  // page's next hours, suns, feels like, wind and humidity in it).
  {
    std::string json = slurp("fixtures/wx_geocode_paris.json");
    measure("weather_lookup", [&] {
      WxPlace p;
      return parse_geocode(json, p) && !p.name.empty();
    });
  }
  {
    std::string json = slurp("fixtures/wx_forecast_sky_coppell.json");
    measure("weather_forecast", [&] {
      WxForecast f;
      return parse_forecast(json, f);
    });
  }
  {
    // The weather stations' reports, every 15 minutes (weather_station.h)
    std::string json = slurp("fixtures/wx_stations_gulf.json");
    measure("weather_stations", [&] {
      WxStation s;
      return parse_stations(json, 29.99f, -90.24f, 1797999240, s) && s.valid;
    });
  }
  {
    std::string json = slurp("fixtures/nws_point_dallas.json");
    measure("weather_nws_grid", [&] {
      NwsGrid g;
      return parse_nws_grid(json, g);
    });
  }
  struct Source : ByteSource {
    explicit Source(const std::string &s) : s(s) {}
    size_t next_block(char *buf, size_t n) override {
      const size_t take = s.copy(buf, n, pos);
      pos += take;
      return take;
    }
    const std::string &s;
    size_t pos{0};
  };
  {
    // To its last hour, the longest read
    std::string json = slurp("fixtures/nws_hourly_dallas.json");
    measure("weather_nws_hour", [&] {
      Source source(json);
      WxHour h;
      return parse_nws_hour_from(source, 1797994800 + 155 * 3600, h);
    });
  }
  {
    std::string json = slurp("fixtures/nws_forecast_dallas.json");
    measure("weather_nws_days", [&] {
      Source source(json);
      NwsDays d;
      return parse_nws_days_from(source, d);
    });
  }
  {
    std::string json = slurp("fixtures/pirate_grand_junction.json");
    measure("weather_pirate", [&] {
      Source source(json);
      WxForecast f;
      return parse_pirate_from(source, 39.06f, -108.57f, 1694524740, f, [](int64_t) { return (int32_t) -6 * 3600; });
    });
  }
  {
    std::string json = slurp("fixtures/tomorrow_florida.json");
    measure("weather_tomorrow", [&] {
      Source source(json);
      WxForecast f;
      return parse_tomorrow_from(source, 25.77f, -80.19f, 1650161770, f, [](int64_t) { return (int32_t) -4 * 3600; });
    });
  }
  {
    std::string json = slurp("fixtures/wx_hour_greenbay.json");
    measure("weather_hour", [&] {
      WxHour h;
      return parse_hour(json, h);
    });
  }
  // The Flights page's reads (flights.h): adsb.lol's planes around home,
  // every 20 to 60 s while the page is on screen, and a callsign's route
  // from adsbdb.
  {
    std::string json = slurp("fixtures/flights_adsblol_point_dfw25.json");
    measure("flights_sky", [&] {
      Sky s;
      return parse_sky(json, 32.96, -96.99, 25 * 1.852f, s) && s.n > 0;
    });
  }
  // Looking farther out (an empty sky, flights_empty.h): the same read out
  // to 50 mi (43 nm), here over London Heathrow on a weekday morning, 97
  // planes against the 25 nm fixture's 69.
  {
    std::string json = slurp("fixtures/flights_adsblol_point_lhr43.json");
    measure("flights_sky_far", [&] {
      Sky s;
      return parse_sky(json, 51.47, -0.45, fl_far_km(kFlRadiusDefault, false), s) && s.n > 0;
    });
  }
  // The same far read over DFW at midday on a weekday (12:25 PM CT, the
  // busiest of 27 reads from 12:12 to 12:58 PM, 97 to 132 planes), 132 planes.
  {
    std::string json = slurp("fixtures/flights_adsblol_point_dfw43.json");
    measure("flights_sky_far_busy", [&] {
      Sky s;
      return parse_sky(json, 32.90, -97.04, fl_far_km(kFlRadiusDefault, false), s) && s.n > 0;
    });
  }
  {
    std::string json = slurp("fixtures/flights_adsbdb_aal2192.json");
    measure("flights_route", [&] {
      Route r;
      return parse_route(json, r) && r.found;
    });
  }
  // The F1 page's reads (racing.h), from the 2026 Qatar Grand Prix
  // (fixtures/f1/README.md): the weekend's sessions, then each 10 s round
  // during a session the running order, the race status and one statistics
  // read per driver shown.
  {
    std::string json = slurp("fixtures/f1/weekend_qatar_race.json");
    measure("f1_weekend", [&] {
      F1Weekend w;
      return parse_f1_weekend(json, 1795969800, w) && w.valid;  // lap 20 or so
    });
  }
  {
    std::string json = slurp("fixtures/f1/order_qatar_mid.json");
    measure("f1_order", [&] {
      F1Order o;
      return parse_f1_order(json, o);
    });
  }
  {
    std::string json = slurp("fixtures/f1/status_qatar_in.json");
    measure("f1_status", [&] {
      F1Status s;
      return parse_f1_status(json, s);
    });
  }
  {
    std::string json = slurp("fixtures/f1/stat_qatar_gap.json");
    measure("f1_stat", [&] {
      F1Stat x;
      return parse_f1_stat(json, x);
    });
  }
#if LEAGUE_NASCAR()
  // The same page's NASCAR reads (racing_board.h; fixtures/nascar/README.md):
  // four races with their entries, a round's order of 45 cars, the points.
  {
    std::string json = slurp("fixtures/nascar/races_daytona_2026.json");
    measure("nascar_races", [&] {
      F1Weekend w;
      return parse_board_races(json, 1771180200, w, kNascarSeries) && w.valid;  // 2026-02-15 18:30 UTC
    });
  }
  {
    std::string json = slurp("fixtures/nascar/order_daytona_2026.json");
    measure("nascar_order", [&] {
      F1Order o;
      return parse_f1_order(json, o) && o.n == 45;
    });
  }
  {
    std::string json = slurp("fixtures/nascar/points_2026.json");
    measure("nascar_points", [&] {
      BoardPoints p;
      return parse_board_points(json, 0, p) && p.n > 0;
    });
  }
#endif
#if LEAGUE_INDYCAR()
  // And IndyCar's: the Indianapolis 500 and the next two.
  {
    std::string json = slurp("fixtures/indycar/races_indy_500_2026.json");
    measure("indycar_races", [&] {
      F1Weekend w;
      return parse_board_races(json, 1779638400, w, kIndycarSeries) && w.valid;  // 2026-05-24 16:00 UTC
    });
  }
  {
    std::string json = slurp("fixtures/indycar/order_indy_500_2026.json");
    measure("indycar_order", [&] {
      F1Order o;
      return parse_f1_order(json, o) && o.n == 33;
    });
  }
  {
    std::string json = slurp("fixtures/indycar/points_2026.json");
    measure("indycar_points", [&] {
      BoardPoints p;
      return parse_board_points(json, 0, p) && p.n > 0;
    });
  }
#endif
  // The UFC page's reads (ufc.h): the card during the 12/5/2026 main event
  // (fixtures/ufc/README.md), every 20 s while a bout is on, and the bout on
  // the board's own document, once per bout.
  {
    std::string json = slurp("fixtures/ufc/card_main_r3.json");
    measure("ufc_card", [&] {
      UfcCard c;
      return parse_ufc_card(json, c) && c.n == 14;
    });
  }
#if LEAGUE_PFL()
  // And PFL's card (fixtures/pfl/README.md), as often
  {
    std::string json = slurp("fixtures/pfl/card_no_weight.json");
    measure("pfl_card", [&] {
      UfcCard c;
      return parse_ufc_card(json, c) && c.n == 14;
    });
  }
#endif
  {
    std::string json = slurp("fixtures/ufc/bout_title_401831049.json");
    measure("ufc_bout", [&] {
      UfcBoutInfo i;
      return parse_ufc_bout(json, 401831049, i) && i.title;
    });
  }
  {
    std::string json = slurp("fixtures/ufc/status_ko.json");
    measure("ufc_result", [&] {
      UfcResult r;
      return parse_ufc_result(json, 401933596, r) && r.method == UfcMethod::KO;
    });
  }
  // A fighter's height, reach and age (ufc_week.h), once each on fight day
  {
    std::string json = slurp("fixtures/ufc/fighter_4881999.json");
    measure("ufc_tape", [&] {
      UfcTape t;
      return parse_ufc_tape(json, 4881999, t) && t.reach == 725;
    });
  }
  // The golf leaderboard's reads (golf_course.h, golf_status.h) on the RSM
  // Classic cut to five golfers. The course read keeps both courses; the
  // status read holds one golfer at a time, so the whole 147-golfer
  // document (275 KB) peaks at the same figure as this cut.
  {
    std::string json = slurp("fixtures/golf_lb_rsm.json");
    measure("golf_course", [&] {
      golf::GolfTournament t;
      return golf::parse_golf_tournament(json.data(), json.size(), t) && t.n_courses == 2;
    });
  }
  {
    std::string json = slurp("fixtures/golf_lb_rsm.json");
    measure("golf_status", [&] {
      golf::GolfStatus s;
      return golf::parse_golf_status(json.data(), json.size(), "11098", s);  // the last golfer
    });
  }
  {
    std::string json = slurp("fixtures/schedule_nfl_dal.json");
    measure("schedule_nfl", [&] {
      std::vector<Upcoming> up;
      return parse_upcoming(json, League::NFL, 6, 4, up);
    });
  }
  {
    // The Champions card's road (champ_card.h): Indiana's 2025 postseason.
    std::string json = slurp("fixtures/schedule_ncaa_ind_2025_post.json");
    GameSnapshot title;
    if (!parse_scoreboard_str(slurp("fixtures/scoreboard_ncaa_cfp_final.json"), "401769076", 84, title))
      failures++;
    const Champ won = champ_from_final(title);
    struct Text : ByteSource {
      const std::string &s;
      size_t at{0};
      explicit Text(const std::string &str) : s(str) {}
      size_t next_block(char *dst, size_t n) override {
        const size_t k = std::min(n, s.size() - at);
        memcpy(dst, s.data() + at, k);
        at += k;
        return k;
      }
    };
    measure("champ_road", [&] {
      Champ c = won;
      Text src(json);
      return parse_champ_road(src, c) && c.n == 3;
    });
  }
  {
    // One golfer's hole scores (golf_scores.h), as the golf read takes them
    // from a scoreboard: that golfer alone through the filter. The fixture
    // is the biggest golfer of the 2026 RSM Classic's final (7,705 B as sent;
    // 147 golfers, 803,831 B in all), trimmed to the fields the panel reads.
    std::string json = slurp("fixtures/golf_competitor_rsm_raw.json");
    measure("golf_competitor", [&] {
      JsonDocument filter(espn::detail::json_allocator());
      golf::fill_golf_competitor_filter(filter.to<JsonObject>());
      JsonDocument doc(espn::detail::json_allocator());
      if (deserializeJson(doc, json, DeserializationOption::Filter(filter)))
        return false;
      golf::GolfCompetitor g;
      return golf::parse_golf_competitor(doc.as<JsonObjectConst>(), g) && g.thru == 18;
    });
  }
  {
    // The schedule and recap cards' read (season.h) at its biggest: a whole
    // NHL season, 82 finals (1.9 MB from ESPN, streamed through the filter).
    std::string json = slurp("fixtures/schedule_nhl_ana_2026.json");
    measure("season_nhl", [&] {
      SeasonRead r;
      return parse_season_str(json, 25, r);
    });
  }

  printf("\n}\n");
  set_json_allocator(nullptr);
  return failures == 0 ? 0 : 1;
}
