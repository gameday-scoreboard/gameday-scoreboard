// Host tests for other games' scores on the ticker (score_strip.h and
// parse_strip_day): a day scoreboard read into the list, its order, the
// recolor text LVGL draws, the turns and the read timing.
// Build with `make` in tests/.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "best_game.h"
#include "espn_parse.h"
#include "game_tiles.h"
#include "games_list.h"
#include "espn_parse_impl.h"
#include "games_feed.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)
#define CHECK_STR(a, b)                                                     \
  do {                                                                      \
    checks++;                                                               \
    std::string av = (a), bv = (b);                                         \
    if (av != bv) {                                                         \
      failures++;                                                           \
      printf("FAIL %s:%d: %s\n  [%s]\n  [%s]\n", __FILE__, __LINE__, #a, av.c_str(), bv.c_str()); \
    }                                                                       \
  } while (0)

// The builders write into a buffer, as the ticker's draw does; these read
// it back for the checks.
static std::string game_text(const StripGame &g) {
  char b[kStripLine];
  StripBuf out(b, sizeof b);
  strip_game(g, out);
  return b;
}
static std::string pass_text(const StripList &v, uint32_t a, uint32_t h, uint32_t turn) {
  char b[kStripLine];
  StripBuf out(b, sizeof b);
  strip_pass(v, a, h, turn, out);
  return b;
}

// What LVGL 9.6.0 draws of a recolored label: lv_text_is_cmd's states
// (src/misc/lv_text.c), where every '#' opens or closes a color and the
// color's digits and the space after them draw nothing.
static std::string lvgl_draws(const std::string &s) {
  enum { WAIT, PAR, IN } st = WAIT;
  std::string out;
  for (char c : s) {
    bool cmd = false;
    if (c == '#' && st == WAIT) {
      st = PAR;
    } else if (c == '#' && st == IN) {
      st = WAIT;
      cmd = true;
    }
    if (st == PAR) {
      if (c == ' ')
        st = IN;
      cmd = true;
    }
    if (!cmd)
      out += c;
  }
  return out;
}

static std::string slurp(const std::string &path) {
  std::ifstream f("fixtures/" + path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static bool read_day(const char *file, League league, StripList &out) {
  std::string doc = slurp(file);
  return parse_strip_day(doc, (uint8_t) league, out);
}

static const StripGame *find(const StripList &v, const char *away) {
  for (const auto &g : v)
    if (strcmp(g.away, away) == 0)
      return &g;
  return nullptr;
}

// A college Saturday mid-afternoon: three live, the rest later today.
static void test_parse_college_saturday() {
  StripList v;
  CHECK(read_day("day_ncaa_20261017.json", League::NCAA, v));
  CHECK(v.size() == 8);
  const StripGame *fla = find(v, "FLA");
  CHECK(fla != nullptr);
  if (fla != nullptr) {
    CHECK(fla->state == StripState::LIVE);
    CHECK_STR(fla->status, "Half");
    CHECK_STR(fla->home, "TEX");
    CHECK(fla->away_score == 10 && fla->home_score == 17);
    CHECK(fla->rank == 7);
    CHECK(fla->away_id == 57 && fla->home_id == 251);
    CHECK(fla->league == (uint8_t) League::NCAA);
  }
  const StripGame *cit = find(v, "CIT");
  CHECK(cit != nullptr && strcmp(cit->status, "2nd 14:29") == 0);
  const StripGame *msst = find(v, "MSST");
  CHECK(msst != nullptr && strcmp(msst->status, "End 2nd") == 0);
  const StripGame *aub = find(v, "AUB");
  CHECK(aub != nullptr && aub->state == StripState::LATER && aub->kickoff > 0 && aub->status[0] == '\0');
  // Vanderbilt's black is lifted to white on the panel; Texas A&M's dark
  // maroon is lifted, keeping its hue.
  const StripGame *ark = find(v, "ARK");
  CHECK(ark != nullptr && ark->home_rgb == 0xFFFFFF);
  CHECK(strip_rgb("500000") == 0xC00000);
  CHECK(strip_rgb("") == 0xFFFFFF);
  CHECK(strip_rgb("ff8200") == 0xFF8200);
}

// An NFL day of finals, and a baseball and a soccer day for their wording.
static void test_parse_other_days() {
  StripList v;
  CHECK(read_day("day_nfl_20260104.json", League::NFL, v));
  CHECK(v.size() == 14);
  bool all_final = true;
  for (const auto &g : v)
    all_final = all_final && g.state == StripState::FINAL && strncmp(g.status, "Final", 5) == 0;
  CHECK(all_final);
  StripList b;
  CHECK(read_day("day_mlb_20261012.json", League::MLB, b));
  bool inning = false;
  for (const auto &g : b)
    inning = inning || (g.state == StripState::LIVE && (strncmp(g.status, "Top ", 4) == 0 ||
                                                       strncmp(g.status, "Bot ", 4) == 0 ||
                                                       strncmp(g.status, "Mid ", 4) == 0 ||
                                                       strncmp(g.status, "End ", 4) == 0));
  CHECK(inning);
  StripList s;
  CHECK(read_day("day_bra_20261012.json", League::EPL, s));
  CHECK(!s.empty());
  // Not a scoreboard at all.
  StripList bad;
  std::string junk = "{\"leagues\":[]}";
  CHECK(!parse_strip_day(junk, 0, bad));
  std::string cut = slurp("day_ncaa_20261017.json").substr(0, 5000);
  CHECK(!parse_strip_day(cut, 1, bad));
  CHECK(bad.empty());  // the games read before the cut are dropped with it
}

// The same Saturday for two or four games on one screen: the three live
// games, the closest first, then the next kickoff or a favorite's.
static std::vector<uint32_t> day_picks(const StripList &v, size_t spots, uint32_t fav) {
  std::vector<TileGame> all;
  for (const auto &g : v) {
    TileGame t;
    t.event = g.event;
    t.state = g.state == StripState::LIVE    ? TileState::LIVE
              : g.state == StripState::LATER ? TileState::PRE
                                             : TileState::FINAL;
    t.interest = g.interest;
    t.start = g.kickoff;
    t.fav = g.away_id == fav || g.home_id == fav ? 0 : kTileNotFav;
    t.ended_s = UINT32_MAX;
    all.push_back(t);
  }
  const TilePick p = pick_tiles(all.data(), all.size(), spots, {});
  std::vector<uint32_t> out;
  for (size_t i = 0; i < p.n; i++)
    out.push_back(all[p.at[i]].event);
  return out;
}

static void test_games_at_once() {
  StripList v;
  CHECK(read_day("day_ncaa_20261017.json", League::NCAA, v));
  const StripGame *fla = find(v, "FLA"), *cit = find(v, "CIT"), *msst = find(v, "MSST"), *aub = find(v, "AUB");
  CHECK(fla != nullptr && cit != nullptr && msst != nullptr && aub != nullptr);
  if (fla == nullptr || cit == nullptr || msst == nullptr || aub == nullptr)
    return;
  CHECK(fla->event == 401856724 && cit->event == 401856725 && aub->event == 401856719);
  // Texas is one score up at the half, LSU three
  CHECK(fla->interest > msst->interest && msst->interest > 0);
  CHECK(aub->interest == 0);
  const std::vector<uint32_t> four = day_picks(v, 4, 0);
  CHECK(four.size() == 4 && four[0] == 401856724);
  const std::vector<uint32_t> live = {401856720, 401856724, 401856725};
  for (uint32_t e : live)
    CHECK(std::count(four.begin(), four.begin() + 3, e) == 1);
  CHECK(four.size() == 4 && four[3] == 401856719);  // the first of three at 2:30 PM Central
  // Oklahoma's 6:30 PM game goes ahead of the 2:30 ones for its fan, and
  // LSU's goes first of all
  const std::vector<uint32_t> ou = day_picks(v, 4, 201);
  CHECK(ou.size() == 4 && ou[3] == 401856722);
  const std::vector<uint32_t> lsu = day_picks(v, 2, 99);
  CHECK(lsu.size() == 2 && lsu[0] == 401856720 && lsu[1] == 401856724);
}

// Two or four games in Favorite teams come from the leagues of the favorites
// alone. The ticker's days keep a league that was dropped, or that Live games
// went through, and its games on now don't take a place.
static void test_games_followed() {
  constexpr uint32_t kNow = 5000000;
  constexpr int64_t kClock = 1792267200;  // Oct 17, 2026, 3 PM Central
  const uint8_t ncaa = (uint8_t) League::NCAA, mlb = (uint8_t) League::MLB;
  for (bool ticker : {false, true}) {
    // Both leagues' days are read and kept, as apply_strip_job_ does
    StripReads reads{};
    StripList days;
    const uint8_t both[] = {ncaa, mlb};
    for (uint8_t lg : both) {
      StripList day;
      CHECK(read_day(lg == ncaa ? "day_ncaa_20261017.json" : "day_mlb_20261012.json", (League) lg, day));
      StripRead *r = strip_read_entry(reads, both, 2, lg, kNow);
      CHECK(r != nullptr);
      if (r == nullptr)
        return;
      strip_read_ok(*r, kNow);
      strip_drop_old(reads, days, lg);
      strip_add_day(days, day);
    }
    std::unique_ptr<GamesFeed> feed(new GamesFeed());
    uint32_t now = kNow;
    auto run = [&](LeagueMask followed, const uint8_t *lg, size_t n) {
      strip_show(reads, days, lg, ticker ? n : 0, now, kClock);  // ticker_put_
      for (int i = 0; i < 20; i++, now += 500) {
        feed->clear();
        games_from_days(days, followed, [&](GamesCand &c, int interest) {
          c.t.interest = interest;
          feed->add(c);
        });
        feed->step(4, true, now);
        if (GamesRead *r = feed->due(0, now, kClock)) {
          Spot s;
          s.event = r->c.t.event;
          s.state = r->c.t.state;
          feed->read_ok(s.event, s, now);
        }
      }
    };
    auto from = [&](uint8_t league) {
      int n = 0;
      for (size_t p = 0; p < feed->n; p++)
        n += feed->find(feed->place[p])->c.league == league ? 1 : 0;
      return n;
    };
    // The Saturday has three on, the baseball day has one
    run(league_bit(ncaa) | league_bit(mlb), both, 2);
    CHECK(feed->up && from(ncaa) == 3 && from(mlb) == 1);
    // The last baseball team comes off the favorites: the fourth place goes
    // to the next college kickoff
    run(league_bit(ncaa), &ncaa, 1);
    CHECK(feed->up && from(ncaa) == 4 && from(mlb) == 0);
    CHECK(!days.empty() && std::any_of(days.begin(), days.end(), [&](const StripGame &g) { return g.league == mlb; }));
    // From Live games to Favorite teams: the days it went through are kept,
    // and the screen starts from the favorites' leagues
    feed.reset(new GamesFeed());
    run(league_bit(ncaa), &ncaa, 1);
    CHECK(feed->up && from(ncaa) == 4 && from(mlb) == 0);
  }
}

// The volleyball tournament's first round, 12/3: most matches at a neutral
// site, some on a campus. ESPN still lists one side as home at each.
static void test_parse_neutral() {
  StripList v;
  CHECK(read_day("day_wcvb_20261203.json", League::WCVB, v));
  const StripGame *bgsu = find(v, "BGSU");  // vs Marquette, neutral
  CHECK(bgsu != nullptr && bgsu->state == StripState::LATER && bgsu->neutral);
  if (bgsu != nullptr)
    CHECK_STR(lvgl_draws(game_text(*bgsu)).substr(0, 12), "BGSU vs MARQ");
  const StripGame *semo = find(v, "SEMO");  // at Louisville
  CHECK(semo != nullptr && semo->state == StripState::LATER && !semo->neutral);
  if (semo != nullptr)
    CHECK_STR(lvgl_draws(game_text(*semo)).substr(0, 11), "SEMO @ LOU ");
}

// Men's college hockey, 12/5: Stonehill beat Yale 5-4. ESPN's day list spells
// it "STONEHILL", which the ticker cut to "STONEHI".
static void test_parse_long_name() {
  StripList v;
  CHECK(read_day("day_mchk_20261205.json", League::MCHK, v));
  const StripGame *yale = find(v, "YALE");
  CHECK(yale != nullptr && yale->home_score == 5 && yale->away_score == 4);
  if (yale != nullptr)
    CHECK_STR(yale->home, "STO");
}

#if LEAGUE_GLEAGUE()
// The G League, 12/13: seven finals, two in overtime. One of them put back
// in play by hand with ESPN's made-up overtime clock, which the strip drops.
static void test_parse_no_clock() {
  std::string doc = slurp("day_gleague_20261213.json");
  StripList v;
  CHECK(parse_strip_day(doc, (uint8_t) League::GLEAGUE, v) && v.size() == 7);
  const StripGame *mcc = find(v, "MCC");
  CHECK(mcc != nullptr && mcc->state == StripState::FINAL && mcc->away_score == 122 && mcc->home_score == 127);
  if (mcc != nullptr)
    CHECK_STR(mcc->status, "Final/OT");
  const StripGame *sto = find(v, "STO");
  CHECK(sto != nullptr && strcmp(sto->home, "VAL") == 0);

  JsonDocument live;
  CHECK(!deserializeJson(live, doc));
  JsonObject type = live["events"][0]["status"]["type"];
  type["state"] = "in";
  type["completed"] = false;
  type["shortDetail"] = "1:36:29 - OT";
  doc.clear();
  serializeJson(live, doc);
  v.clear();
  CHECK(parse_strip_day(doc, (uint8_t) League::GLEAGUE, v));
  mcc = find(v, "MCC");
  CHECK(mcc != nullptr && mcc->state == StripState::LIVE);
  if (mcc != nullptr)
    CHECK_STR(mcc->status, "OT");
}
#endif

static StripGame game(const char *away, const char *home, StripState st, int as, int hs, uint32_t aid, uint32_t hid,
                      const char *status, bool fav = false, uint8_t rank = 99, int64_t kick = 0) {
  StripGame g;
  snprintf(g.away, sizeof g.away, "%s", away);
  snprintf(g.home, sizeof g.home, "%s", home);
  g.state = st;
  g.away_score = (int16_t) as;
  g.home_score = (int16_t) hs;
  g.away_id = aid;
  g.home_id = hid;
  g.away_rgb = 0x00338D;
  g.home_rgb = 0xE31837;
  snprintf(g.status, sizeof g.status, "%s", status);
  g.fav = fav;
  g.rank = rank;
  g.kickoff = kick;
  return g;
}

static void test_order() {
  StripList v;
  v.push_back(game("CAR", "MIN", StripState::LATER, 0, 0, 1, 2, "4:25 PM", false, 99, 2000));
  v.push_back(game("LV", "DEN", StripState::LATER, 0, 0, 3, 4, "3:05 PM", false, 99, 1000));
  v.push_back(game("JAX", "CHI", StripState::FINAL, 20, 23, 5, 6, "Final"));
  v.push_back(game("TEN", "HOU", StripState::LIVE, 7, 3, 7, 8, "2nd 4:10"));
  v.push_back(game("DAL", "NYG", StripState::LATER, 0, 0, 9, 10, "7:20 PM", true, 99, 3000));
  v.push_back(game("OSU", "MICH", StripState::LIVE, 7, 3, 11, 12, "2nd 4:10", false, 2));
  strip_sort(v);
  CHECK_STR(v[0].away, "DAL");  // a favorite's game first, even later today
  CHECK_STR(v[1].away, "OSU");  // live, ranked first
  CHECK_STR(v[2].away, "TEN");
  CHECK_STR(v[3].away, "JAX");  // final
  CHECK_STR(v[4].away, "LV");   // later, by kickoff
  CHECK_STR(v[5].away, "CAR");
  // Ties (both live, neither ranked) go by kickoff, then the teams, so the
  // same games sort the same whatever order they came in.
  {
    StripList a, b;
    a.push_back(game("SEA", "LAR", StripState::LIVE, 3, 0, 21, 22, "1st 2:00", false, 99, 5000));
    a.push_back(game("BUF", "MIA", StripState::LIVE, 0, 7, 23, 24, "2nd 9:00", false, 99, 4000));
    a.push_back(game("GB", "DET", StripState::LIVE, 0, 0, 13, 14, "1st 8:00", false, 99, 5000));
    b.push_back(a[2]);
    b.push_back(a[0]);
    b.push_back(a[1]);
    strip_sort(a);
    strip_sort(b);
    CHECK_STR(a[0].away, "BUF");  // the earlier kickoff
    CHECK_STR(a[1].away, "GB");   // same kickoff: the lower team id
    CHECK_STR(a[2].away, "SEA");
    for (size_t i = 0; i < a.size(); i++)
      CHECK_STR(b[i].away, a[i].away);
  }
  // Two big days: each league keeps its own best, so neither crowds out the
  // other, and the ticker runs at most kStripMax of them.
  StripList big;
  for (uint8_t lg : {1, 2}) {
    StripList day;
    for (uint32_t i = 0; i < 40; i++) {
      day.push_back(game("A", "B", i < 30 ? StripState::FINAL : StripState::LIVE, 1, 0, 1000u * lg + 2 * i,
                         1001u * lg + 2 * i, "Final"));
      day.back().league = lg;
    }
    strip_add_day(big, day);
  }
  CHECK(big.size() == 2 * kStripMax);
  CHECK(std::count_if(big.begin(), big.end(), [](const StripGame &g) {
          return g.league == 1 && g.state == StripState::LIVE;
        }) == 10);
  CHECK(big[19].state == StripState::LIVE && big[20].state == StripState::FINAL);
  CHECK(strip_others(big, 0, 0) == kStripMax);
}

static void test_game_text() {
  StripGame live = game("PHI", "ARI", StripState::LIVE, 7, 14, 1, 2, "1st 6:43");
  CHECK_STR(game_text(live), "#00338d PHI# #ffffff 7# #e31837 ARI# #ffffff 14# #ffd000 1st 6:43#");
  // A final: the loser's score dimmed, either side.
  StripGame fin = game("JAX", "CHI", StripState::FINAL, 20, 23, 1, 2, "Final");
  CHECK_STR(game_text(fin), "#00338d JAX# #707070 20# #e31837 CHI# #ffffff 23# #909090 Final#");
  StripGame fin2 = game("JAX", "CHI", StripState::FINAL, 30, 23, 1, 2, "Final/OT");
  CHECK_STR(game_text(fin2), "#00338d JAX# #ffffff 30# #e31837 CHI# #707070 23# #909090 Final/OT#");
  // A tie (soccer) dims neither side.
  StripGame tie = game("MIA", "NYC", StripState::FINAL, 1, 1, 1, 2, "FT");
  CHECK(game_text(tie).find("707070") == std::string::npos);
  StripGame later = game("CAR", "MIN", StripState::LATER, 0, 0, 1, 2, "4:25 PM");
  CHECK_STR(game_text(later), "#00338d CAR# @ #e31837 MIN# #70b0ff 4:25 PM#");
  // At a neutral site (a bowl, a tournament) neither side is at home.
  later.neutral = true;
  CHECK_STR(game_text(later), "#00338d CAR# vs #e31837 MIN# #70b0ff 4:25 PM#");
  // A '#' in a name can't break the recolor: it goes in as U+FF03.
  StripGame hash = game("A#B", "C", StripState::LATER, 0, 0, 1, 2, "1 PM");
  CHECK_STR(game_text(hash), "#00338d A\xEF\xBC\x83" "B# @ #e31837 C# #70b0ff 1 PM#");
}

static void test_turns() {
  StripList v;
  const char *names[] = {"G0", "G1", "G2", "G3", "G4", "G5", "G6", "G7"};
  for (uint32_t i = 0; i < 7; i++)
    v.push_back(game(names[i], "H", StripState::FINAL, 1, 0, 10 + 2 * i, 11 + 2 * i, "Final"));
  // The board's game (G2, either way round) never shows on its own ticker.
  CHECK(strip_others(v, 15, 14) == 6);
  auto shown = [&](uint32_t turn) {
    std::string p = pass_text(v, 15, 14, turn), out;
    for (const char *n : names)
      if (p.find(std::string(" ") + n + "#") != std::string::npos)
        out += n;
    return out;
  };
  CHECK_STR(shown(0), "G0G1G3");
  CHECK_STR(shown(1), "G4G5G6");
  CHECK_STR(shown(2), "G0G1G3");
  // Seven others: every game comes round, three a pass, wrapping.
  v.push_back(game("G7", "H", StripState::FINAL, 1, 0, 50, 51, "Final"));
  CHECK_STR(shown(1), "G4G5G6");
  CHECK_STR(shown(2), "G0G1G7");  // G7, then wrapping to G0 and G1
  // Three a pass, joined with a middle dot.
  std::string p = pass_text(v, 15, 14, 0);
  size_t dots = 0;
  for (size_t at = p.find("\xC2\xB7"); at != std::string::npos; at = p.find("\xC2\xB7", at + 1))
    dots++;
  CHECK(dots == 2);
  // One other game: it alone, every pass. None: nothing.
  StripList one;
  one.push_back(game("MTL", "NYR", StripState::LIVE, 1, 2, 1, 2, "3rd 6:39"));
  one.push_back(game("VAN", "UTA", StripState::LIVE, 0, 0, 3, 4, "1st 2:00"));
  CHECK(pass_text(one, 3, 4, 0) == pass_text(one, 3, 4, 5));
  CHECK(pass_text(one, 3, 4, 0).find("MTL") != std::string::npos);
  StripList none;
  none.push_back(game("KC", "LAR", StripState::LIVE, 0, 0, 3, 4, "1st 2:00"));
  CHECK(pass_text(none, 4, 3, 0).empty());
  CHECK(pass_text(StripList(), 4, 3, 0).empty());
}

static void test_line() {
  StripList v;
  v.push_back(game("PHI", "ARI", StripState::LIVE, 7, 14, 1, 2, "1st 6:43"));
  v.push_back(game("KC", "DEN", StripState::LIVE, 0, 0, 3, 4, "1st 9:00"));  // the board's own
  const std::string pass = game_text(v[0]);
  char b[kStripLine];
  {
    // The board's own text keeps the label's color. A rank's '#' is written
    // as U+FF03, which LVGL draws where a plain '#' would open a color.
    StripBuf out(b, sizeof b);
    CHECK(strip_line("#8 ORE 6-1 | #19 ILL 7-0", v, 3, 4, 0, out));
    CHECK_STR(b, "\xEF\xBC\x83" "8 ORE 6-1 | \xEF\xBC\x83" "19 ILL 7-0 | " + pass);
    CHECK_STR(lvgl_draws(b),
              "\xEF\xBC\x83" "8 ORE 6-1 | \xEF\xBC\x83" "19 ILL 7-0 | PHI 7 ARI 14 1st 6:43");
    // One column of the scroll's pace each, like the '#' of the plain line.
    CHECK(strip_visible_len(b) == strlen("#8 ORE 6-1 | #19 ILL 7-0 | PHI 7 ARI 14 1st 6:43"));
    // The plain '#' is what LVGL swallows, with the rank after it.
    CHECK_STR(lvgl_draws("#19 ILL 7-0"), "ILL 7-0");
  }
  {
    StripBuf out(b, sizeof b);
    CHECK(strip_line("", v, 3, 4, 0, out));
    CHECK_STR(b, pass);
  }
  {
    // No other game: the own text alone, with no separator.
    StripList mine;
    mine.push_back(v[1]);
    StripBuf out(b, sizeof b);
    CHECK(!strip_line("KC ball", mine, 3, 4, 0, out));
    CHECK_STR(b, "KC ball");
  }
  {
    // The scroll's pace counts what is drawn: "KC 7 | PHI 7 ARI 14 1st 6:43".
    StripBuf out(b, sizeof b);
    strip_line("KC 7", v, 3, 4, 0, out);
    CHECK(strip_visible_len(b) == strlen("KC 7 | PHI 7 ARI 14 1st 6:43"));
  }
  {
    // A long own line: a game that doesn't fit whole is left off, never cut
    // inside a color command, and the buffer stays terminated.
    std::string own(kStripLine - 20, 'x');
    StripBuf out(b, sizeof b);
    CHECK(!strip_line(own.c_str(), v, 3, 4, 0, out));
    CHECK_STR(b, own);
    std::string longer(kStripLine + 50, 'y');
    StripBuf out2(b, sizeof b);
    CHECK(!strip_line(longer.c_str(), v, 3, 4, 0, out2));
    CHECK(strlen(b) == kStripLine - 1);
  }
  {
    // Room for one game of three: that one, whole.
    StripList three;
    three.push_back(game("PHI", "ARI", StripState::LIVE, 7, 14, 1, 2, "1st 6:43"));
    three.push_back(game("MIA", "NYJ", StripState::LIVE, 0, 3, 5, 6, "2nd 1:00"));
    three.push_back(game("SEA", "LAR", StripState::LIVE, 0, 0, 7, 8, "Half"));
    const std::string first = game_text(three[0]);
    char small[80];
    StripBuf out(small, sizeof small);
    CHECK(strip_line("KC", three, 3, 4, 0, out));
    CHECK_STR(small, "KC | " + first);
  }
  CHECK(strip_visible_len("Caf\xC3\xA9") == 4);
  CHECK(strip_visible_len("#12") == 2);  // not a command: the '#' draws nothing
}

// The 5x8 font's rows for one code point, as the file has them.
static std::string font_rows(int code) {
  std::ifstream f("../firmware/fonts/spleen-5x8.bdf");
  std::string line, rows;
  bool mine = false, bits = false;
  while (std::getline(f, line)) {
    if (line.rfind("ENCODING ", 0) == 0)
      mine = atoi(line.c_str() + 9) == code;
    else if (line == "BITMAP")
      bits = true;
    else if (line == "ENDCHAR")
      bits = false;
    else if (mine && bits)
      rows += line + " ";
  }
  return rows;
}

// A rank looks the same with the scores on as with them off.
static void test_hash_glyph() {
  CHECK_STR(font_rows('#'), "00 50 F8 50 50 F8 50 00 ");
  CHECK_STR(font_rows(0xFF03), font_rows('#'));
}

// ESPN has no start time yet for three of these six: the date it gives them
// is midnight Eastern, the first hour of their day.
static void test_no_start_time() {
  StripList day, v;
  CHECK(read_day("scoreboard_ncaa_tbd.json", League::NCAA, day));
  CHECK(day.size() == 6);
  strip_add_day(v, day);
  for (size_t i = 0; i < v.size(); i++)
    CHECK(v[i].tbd == (i >= 3));  // after the timed ones
  CHECK_STR(v[2].away, "USC");    // 7:30 PM Eastern, the last with a time
  const int64_t ten_am = 1792850400;  // Oct 24, 2026, 10:00 AM Eastern: two hours to the first kickoff
  CHECK(!strip_busy_day(v, (uint8_t) League::NCAA, ten_am));
  CHECK(strip_busy_day(v, (uint8_t) League::NCAA, ten_am + 2 * 3600 - 60));
}

static void test_read_due() {
  StripRead r;
  CHECK(strip_read_due(5000, r, false));
  r.read_ms = 5000;
  CHECK(!strip_read_due(5000 + kStripLiveMs - 1, r, true));
  CHECK(strip_read_due(5000 + kStripLiveMs, r, true));
  CHECK(!strip_read_due(5000 + kStripLiveMs, r, false));
  CHECK(strip_read_due(5000 + kStripIdleMs, r, false));
  CHECK(strip_failed(r, 8000, false, 0, 0) == kStripRetryMs);  // the first failure: a minute, not 15 s
  CHECK(!strip_read_due(9000, r, false));
  CHECK(strip_read_due(8000 + kStripRetryMs, r, false));
  StripList v;
  v.push_back(game("CAR", "MIN", StripState::LATER, 0, 0, 1, 2, "4:25 PM", false, 99, 10000));
  v[0].league = 0;
  CHECK(!strip_busy_day(v, 0, 10000 - 3600));
  CHECK(strip_busy_day(v, 0, 10000 - 60));
  CHECK(!strip_busy_day(v, 1, 10000 - 60));  // another league's game
  v[0].state = StripState::LIVE;
  CHECK(strip_busy_day(v, 0, 0));
  // Live games on the plain timer: at 5 s no day read ever has its gap. At
  // 10 s and up it does, and at 5 s off the timer (Pick the best game).
  CHECK(!strip_has_gap(true, 5));
  CHECK(strip_has_gap(true, 10));
  CHECK(strip_has_gap(true, 60));
  CHECK(strip_has_gap(false, 5));
  // A day read in flight stops for the board's read, and for Favorite teams'
  // Alternate flip when that comes first, so a 5 s switch isn't held to the
  // read's end (one 4,858 ms read pushed a 5 s switch to about 6 s).
  CHECK(strip_stop(4000, UINT32_MAX) == StripStop::NONE);
  CHECK(strip_stop(4000, 2000) == StripStop::NONE);
  CHECK(strip_stop(4000, 0) == StripStop::SWITCH);
  CHECK(strip_stop(0, 0) == StripStop::BOARD);  // the board's read: the next gap, as before
  CHECK(strip_stop(0, UINT32_MAX) == StripStop::BOARD);
}

// Day reads done from `from` to `to`, looking every second the way the main
// loop does, with the board's league changing every `turn_s` seconds through
// `boards`. `favs` are the favorites' leagues; the board's comes first on the
// list. Each read brings one final, so no day is busy, or one live game
// (live).
static int day_reads(StripReads &reads, StripList &games, const std::vector<uint8_t> &boards,
                     const std::vector<uint8_t> &favs, int turn_s, int from, int to, bool ok = true,
                     bool live = false) {
  int count = 0;
  for (int t = from; t < to; t++) {
    uint8_t lg[kStripLeagues];
    size_t n = 0;
    lg[n++] = boards[(size_t) (t / turn_s) % boards.size()];
    for (uint8_t f : favs)
      if (n < kStripLeagues && std::find(lg, lg + n, f) == lg + n)
        lg[n++] = f;
    const uint32_t now = (uint32_t) t * 1000u;
    strip_show(reads, games, lg, n, now, 1000000 + t);
    const int due = strip_due(reads, lg, n, games, now, 1000000 + t);
    if (due < 0)
      continue;
    count++;
    StripRead *r = strip_read_entry(reads, lg, n, (uint8_t) due, now);
    CHECK(r != nullptr);
    if (r == nullptr)
      return count;
    if (!ok) {
      strip_failed(*r, now, false, 0, (uint32_t) t * 2654435761u);
      continue;
    }
    strip_read_ok(*r, now);
    strip_drop_old(reads, games, (uint8_t) due);
    StripList day;
    day.push_back(game("AAA", "BBB", live ? StripState::LIVE : StripState::FINAL, 1, 2, 1, 2, "Final"));
    day.back().league = (uint8_t) due;
    strip_add_day(games, day);
  }
  return count;
}

static size_t shown_games(const StripList &v, uint8_t league) {
  return (size_t) std::count_if(v.begin(), v.end(), [&](const StripGame &g) { return g.league == league && g.on; });
}

static size_t league_games(const StripList &v, uint8_t league) {
  return (size_t) std::count_if(v.begin(), v.end(), [&](const StripGame &g) { return g.league == league; });
}

// ticker.md: each league's day is read every 15 minutes with no game on,
// whichever favorite's card is up.
static void test_reads_across_turns() {
  const uint8_t NFL = 0, NBA = 3, NHL = 5, MLS = 6;
  {
    // Two leagues, a card every 10 seconds, an hour: 4 reads of each.
    StripReads reads;
    StripList games;
    const int n = day_reads(reads, games, {NFL, NBA}, {NFL, NBA}, 10, 1, 3601);
    printf("two leagues, an hour of 10 s turns: %d day reads\n", n);
    CHECK(n == 8);
    CHECK(league_games(games, NFL) == 1 && league_games(games, NBA) == 1);
  }
  {
    // Four leagues, the most that are read.
    StripReads reads;
    StripList games;
    const int n = day_reads(reads, games, {NFL, NBA, NHL, MLS}, {NFL, NBA, NHL, MLS}, 20, 1, 3601);
    printf("four leagues, an hour of 20 s turns: %d day reads\n", n);
    CHECK(n == 16);
  }
  {
    // A failed read keeps its wait across turns, and the wait grows: two
    // leagues, ten minutes. Each tries at 0, 1 and 2 minutes, then waits 1 to
    // 2, then 2 to 4: 4 or 5 tries each, against 10 with a flat minute.
    StripReads reads;
    StripList games;
    const int n = day_reads(reads, games, {NFL, NBA}, {NFL, NBA}, 10, 1, 601, false);
    printf("two leagues, ten minutes of failed reads: %d tries\n", n);
    CHECK(n >= 8 && n <= 10);
  }
  {
    // Four leagues whose day reads all fail, an hour: the back-off reaches its
    // 5 to 10 minutes within the first quarter hour. Each tries 9 to 14
    // times; a flat minute was 60 each, 240 in all (234 on the host at
    // fd7b3ee3), against 16 an hour when they read.
    StripReads reads;
    StripList games;
    const int n = day_reads(reads, games, {NFL, NBA, NHL, MLS}, {NFL, NBA, NHL, MLS}, 20, 1, 3601, false);
    printf("four leagues, an hour of failed reads: %d tries\n", n);
    CHECK(n >= 36 && n <= 56);
  }
  {
    // The board moves to a league nobody follows and back (Live games): the
    // league it left is off the ticker, and kept for when it's back.
    StripReads reads;
    StripList games;
    CHECK(day_reads(reads, games, {NBA}, {NFL}, 10, 1, 11) == 2);
    CHECK(day_reads(reads, games, {NHL}, {NFL}, 10, 11, 21) == 1);
    CHECK(league_games(games, NBA) == 1 && shown_games(games, NBA) == 0 && shown_games(games, NHL) == 1);
    CHECK(day_reads(reads, games, {NBA}, {NFL}, 10, 21, 31) == 0);
    CHECK(shown_games(games, NBA) == 1 && shown_games(games, NFL) == 1 && shown_games(games, NHL) == 0);
  }
  {
    // Live games every 10 s across three leagues with games on, no
    // favorites, an hour: each league's day every 2 minutes, not at every
    // switch.
    StripReads reads;
    StripList games;
    const int n = day_reads(reads, games, {NFL, NBA, NHL}, {}, 10, 1, 3601, true, true);
    printf("three live leagues, an hour of 10 s switches: %d day reads\n", n);
    CHECK(n >= 81 && n <= 90);
  }
  {
    // A league back after its day came due again: its old scores never show,
    // and it is read at once.
    StripReads reads;
    StripList games;
    CHECK(day_reads(reads, games, {NBA}, {}, 10, 1, 11, true, true) == 1);
    CHECK(day_reads(reads, games, {NHL}, {}, 10, 11, 61, true, true) == 1);
    const uint8_t nba[] = {NBA};
    StripReads r2 = reads;
    StripList g2 = games;
    strip_show(r2, g2, nba, 1, 60 * 1000, 1000060);  // a minute away: still good
    CHECK(shown_games(g2, NBA) == 1);
    strip_show(reads, games, nba, 1, 300 * 1000, 1000300);  // five minutes: gone
    CHECK(league_games(games, NBA) == 0);
    CHECK(strip_due(reads, nba, 1, games, 300 * 1000, 1000300) == NBA);
  }
  {
    // No room for a day read (strip_has_gap): no league on the ticker, so
    // only the board's own line. Room again within two minutes: back up.
    StripReads reads;
    StripList games;
    CHECK(day_reads(reads, games, {NBA}, {}, 10, 1, 11, true, true) == 1);
    strip_show(reads, games, nullptr, 0, 20 * 1000, 1000020);
    CHECK(strip_others(games, 8, 9) == 0);
    CHECK(pass_text(games, 8, 9, 0).empty());
    CHECK(strip_due(reads, nullptr, 0, games, 900 * 1000, 1000900) == -1);
    const uint8_t nba[] = {NBA};
    strip_show(reads, games, nba, 1, 60 * 1000, 1000060);
    CHECK(strip_others(games, 8, 9) == 1);
  }
  {
    // More leagues than are kept: the one read longest ago gives up its
    // place and its games; a league on the ticker never does.
    StripReads reads;
    StripList games;
    for (uint8_t i = 0; i < kStripKept; i++)
      CHECK(day_reads(reads, games, {(uint8_t) (10 + i)}, {NFL}, 10, 1 + 10 * i, 11 + 10 * i) == (i == 0 ? 2 : 1));
    CHECK(league_games(games, 10) == 0 && league_games(games, 11) == 1 && league_games(games, NFL) == 1);
  }
  {
    // A read that comes in for a league since unfollowed has nowhere to go.
    StripReads reads;
    const uint8_t lg[] = {NFL};
    CHECK(strip_read_entry(reads, lg, 1, NBA, 1000) == nullptr);
  }
}

// A league ESPN refuses (403 or 429) waits from 5 minutes, or its
// Retry-After when that is longer; a good read puts it back on the usual
// clock.
static void test_read_back_off() {
  StripRead r;
  r.read_ms = 1000;
  uint32_t w = strip_failed(r, 10000, true, 0, 0);
  CHECK(w >= kThrottleBaseMs / 2 && w <= kThrottleBaseMs);
  CHECK(!strip_read_due(10000 + kStripRetryMs, r, true));
  CHECK(strip_read_due(10000 + w, r, true));
  // Retry-After 20 minutes: nothing sooner, and at most a quarter on top.
  w = strip_failed(r, 20000, true, 20u * 60u * 1000u, 12345);
  CHECK(w >= 20u * 60u * 1000u && w <= 25u * 60u * 1000u);
  CHECK(!strip_read_due(20000 + 20u * 60u * 1000u - 1, r, false));
  // A refusal keeps the longer schedule for the plain failures after it.
  w = strip_failed(r, 30000, false, 0, 0);
  CHECK(w >= kThrottleBaseMs);
  // An ordinary failure run tops out at ESPN's 10 minutes.
  StripRead p;
  for (int i = 0; i < 20; i++)
    w = strip_failed(p, 1000, false, 0, kBackoffCapMs / 2);
  CHECK(w == kBackoffCapMs);
  strip_read_ok(r, 40000);
  CHECK(r.fail_ms == 0 && r.fails.streak == 0 && !r.fails.throttled);
  CHECK(!strip_read_due(40000 + kStripLiveMs - 1, r, true));
  CHECK(strip_read_due(40000 + kStripLiveMs, r, true));
  // Day reads stopped for the board's own: the first kStripCutsMax are
  // tried at the next gap, the one after waits as a failure, and so on
  // until a read comes in.
  StripRead c;
  c.read_ms = 1000;
  for (uint8_t i = 1; i <= kStripCutsMax; i++) {
    CHECK(!strip_cut(c, 2000 + i, 0));
    CHECK(c.fail_ms == 0);
  }
  CHECK(strip_cut(c, 5000, 0));
  CHECK(c.fail_ms == 5000 && c.wait_ms >= kStripRetryMs);
  CHECK(!strip_read_due(5000 + kStripRetryMs - 1, c, true));
  CHECK(strip_cut(c, 70000, 0));
  CHECK(c.fails.streak == 2);
  strip_read_ok(c, 80000);
  CHECK(c.cuts == 0);
  CHECK(!strip_cut(c, 90000, 0));
}

// One live game of `league`, read in at `now` (strip_read_ok).
static void live_day(StripReads &reads, StripList &games, uint8_t league, uint32_t now) {
  const uint8_t lg[] = {league};
  StripRead *r = strip_read_entry(reads, lg, 1, league, now);
  CHECK(r != nullptr);
  strip_read_ok(*r, now);
  strip_drop_old(reads, games, league);
  StripList day;
  day.push_back(game("BUF", "MIA", StripState::LIVE, 21, 17, 1, 2, "3rd 4:12"));
  day.back().league = league;
  strip_add_day(games, day);
}

// The ticker never keeps a live score its league can't read again: reads
// that fail, or that the board's read stops on a slow link, leave the game
// up for three missed reads (6 minutes), then it goes. The review's host
// run at fd7b3ee3 still showed "BUF 21 MIA 17 3rd 4:12" in gold after six
// hours of each.
static void test_stale_drops() {
  const uint8_t NFL = 0;
  const uint8_t lg[] = {NFL};
  {
    // Every read fails after the one good one.
    StripReads reads;
    StripList games;
    live_day(reads, games, NFL, 1000);
    uint32_t last_seen = 0;
    int tries = 0;
    for (uint32_t t = 1; t <= 6 * 3600; t++) {
      const uint32_t now = 1000 + t * 1000;
      strip_show(reads, games, lg, 1, now, 1000000 + t);
      if (shown_games(games, NFL) > 0)
        last_seen = now;
      if (strip_due(reads, lg, 1, games, now, 1000000 + t) != (int) NFL)
        continue;
      tries++;
      strip_failed(*strip_read_entry(reads, lg, 1, NFL, now), now, false, 0, t * 2654435761u);
    }
    printf("live game, reads failing for six hours: shown until %u s, %d tries\n", (unsigned) (last_seen / 1000),
           tries);
    CHECK(last_seen >= 1000 + kStripStaleLiveMs - 1000 && last_seen < 1000 + kStripStaleLiveMs);
    CHECK(league_games(games, NFL) == 0);
    CHECK(pass_text(games, 8, 9, 0).empty());
    CHECK(tries <= 60);  // 5 to 10 minutes apart once backed off, against 360 at a flat minute
    // A read comes in again: the ticker has its games back.
    live_day(reads, games, NFL, 7u * 3600u * 1000u);
    strip_show(reads, games, lg, 1, 7u * 3600u * 1000u, 1000000 + 7 * 3600);
    CHECK(shown_games(games, NFL) == 1);
  }
  {
    // Every read is stopped for the board's (a slow link): after
    // kStripCutsMax in a row they back off, and the game goes at 6 minutes.
    StripReads reads;
    StripList games;
    live_day(reads, games, NFL, 1000);
    int tries = 0;
    for (uint32_t t = 1; t <= 6 * 3600; t++) {
      const uint32_t now = 1000 + t * 1000;
      strip_show(reads, games, lg, 1, now, 1000000 + t);
      if (now - 1000 < kStripStaleLiveMs)
        CHECK(shown_games(games, NFL) == 1);
      if (strip_due(reads, lg, 1, games, now, 1000000 + t) != (int) NFL)
        continue;
      tries++;
      strip_cut(*strip_read_entry(reads, lg, 1, NFL, now), now, t * 2654435761u);
    }
    printf("live game, reads stopped for six hours: %d tries\n", tries);
    CHECK(league_games(games, NFL) == 0);
    CHECK(tries <= 60);
  }
  {
    // A quiet day (finals only) keeps its games for 30 minutes of failures.
    StripReads reads;
    StripList games;
    live_day(reads, games, NFL, 1000);
    games[0].state = StripState::FINAL;
    strip_failed(*strip_read_entry(reads, lg, 1, NFL, 2000), 2000, false, 0, 0);
    strip_show(reads, games, lg, 1, 1000 + kStripStaleIdleMs - 1, 1000000);
    CHECK(shown_games(games, NFL) == 1);
    strip_show(reads, games, lg, 1, 1000 + kStripStaleIdleMs, 1000000);
    CHECK(league_games(games, NFL) == 0);
    // Dropping it keeps the back-off: the next try still waits it out.
    const StripRead *r = strip_read_entry(reads, lg, 1, NFL, 0);
    CHECK(r->read_ms == 0 && r->fail_ms == 2000 && r->fails.streak == 1);
  }
  {
    // Reads that work keep a live game up the whole time.
    StripReads reads;
    StripList games;
    live_day(reads, games, NFL, 1000);
    for (uint32_t t = 1; t <= 3600; t++) {
      const uint32_t now = 1000 + t * 1000;
      strip_show(reads, games, lg, 1, now, 1000000 + t);
      CHECK(shown_games(games, NFL) == 1);
      if (strip_due(reads, lg, 1, games, now, 1000000 + t) == (int) NFL)
        live_day(reads, games, NFL, now);
    }
  }
}

// Live games with four games on one screen, on a made-up clock: the board
// reads its own game every 10 s and looks at the leagues when a switch is due,
// the screen reads its games in the gaps (gameday.cpp's loop), and every read
// takes the 0.75 s it takes on a bench panel.
struct LivePanel {
  bool best;
  int switch_s;
  uint32_t on;  // games on, events 1 to on
  uint32_t break_at{UINT32_MAX};  // when the followed game's quarter ends
  std::unique_ptr<GamesFeed> feed{new GamesFeed()};
  uint32_t now{1000000}, start{now}, started{now}, next{now}, busy{now};
  uint32_t listed{0}, list_ms{0}, look_ms{0}, own{1}, looks{0};
  uint32_t oldest{0};
  uint32_t fail_ms{0};  // how long a look at the leagues takes to fail, 0 for one that works
  uint32_t own_ms{0};   // when the board read its own game
  bool hangs{false};    // a look's task hangs: given up on after 120 s, the next job a minute later (loop())
  bool own_first{false};

  void read(uint32_t event) {
    if (event == this->own)
      this->own_ms = this->now;
    Spot s;
    s.event = event;
    s.state = TileState::LIVE;
    this->busy = this->now + 750;
    this->feed->read_ok(event, s, this->now);
  }
  void look() {
    if (this->hangs) {
      this->looks++;
      const uint32_t gave_up = this->now + 120000;
      this->busy = gave_up + 60000;
      this->own_first = true;
      return games_look_over(false, gave_up, this->list_ms, this->look_ms);
    }
    if (this->fail_ms != 0) {
      this->looks++;
      this->busy = this->now + this->fail_ms;
      return games_look_over(false, this->busy, this->list_ms, this->look_ms);
    }
    this->listed = this->on;
    this->list_ms = this->now;
    this->looks++;
    this->busy = this->now + 750;
  }
  uint32_t switch_ms() const { return (uint32_t) games_switch_s(this->switch_s, this->listed > 1) * 1000; }
  void tick() {
    this->now += 250;
    const bool idle = this->now >= this->busy;
    if (idle && this->now >= this->next) {  // start_job_
      const bool brk = this->now >= this->break_at;
      if (rotate_due(this->now - this->started, this->switch_ms(), false, false, this->best, brk, false)) {
        // Under a minute a switch picks from the kept list while it is fresh
        if (!rotate_list_fresh(this->now, this->list_ms, this->switch_s, true))
          this->look();
        this->own = this->own * 7 % 31 % this->on + 1;
        this->started = this->now;
        this->next = this->busy;
      } else if (this->looks_alone()) {
        this->look_ms = this->now;
        this->look();
        this->next = this->busy;
      } else {
        this->own_first = false;
        this->read(this->own);
        this->next = this->busy + rotate_wait_ms(10000, this->busy - this->started, this->switch_ms(), false, false,
                                                 this->best);
      }
    }
    this->feed->clear();
    for (uint32_t e = 1; e <= this->listed; e++) {
      GamesCand c;
      c.t.event = e;
      c.t.interest = 100 - (int) e;
      this->feed->add(c);
    }
    this->feed->step(4, true, this->now);
    if (this->now >= this->busy && this->next >= this->now + kStripGapMs)
      if (GamesRead *r = this->feed->due(this->own, this->now, 0))
        this->read(r->c.t.event);
    for (size_t p = 0; this->feed->up && p < this->feed->n; p++)
      this->oldest = std::max(this->oldest, this->now - this->feed->find(this->feed->place[p])->read_ms);
  }
  bool looks_alone() const { return games_look_due(this->now, this->list_ms, this->look_ms, this->own_first); }
  void run(uint32_t seconds) {
    for (uint32_t i = 0; i < seconds * 4; i++)
      this->tick();
  }
};

static void test_live_games_at_once() {
  // Pick the best game on, back on its game after a restart with 20 minutes
  // left in the quarter. The four games don't wait for the quarter to end
  LivePanel p{true, 60, 4};
  p.break_at = p.now + 20 * 60000;
  p.run(60);
  CHECK(p.feed->up && p.feed->n == 4);
  CHECK(p.own == 1);  // the board is still on its game
  // Two more start mid quarter: found in three minutes, one look each time
  p.on = 6;
  p.run(200);
  CHECK(p.listed == 6 && p.own == 1);
  CHECK(p.looks <= 3);
  // Leagues that can't be read are asked again after a minute, not each time
  CHECK(!games_look_due(1030000, 0, 1000000, false) && games_look_due(1060000, 0, 1000000, false));
  // A look that takes over a minute to fail doesn't keep the board from its own game
  LivePanel slow{true, 60, 4};
  slow.break_at = slow.now + 120 * 60000;
  slow.fail_ms = 70000;
  uint32_t own_age = 0;
  slow.own_ms = slow.now;
  for (int i = 0; i < 1800 * 4; i++) {
    slow.tick();
    own_age = std::max(own_age, slow.now - slow.own_ms);
  }
  CHECK(slow.looks > 5 && own_age <= 85000);
  // Looks that hang are given up on, and the board's own game is read after each
  // one: 120 s to give up and a minute's wait, never two looks in a row
  LivePanel stuck{true, 60, 4};
  stuck.break_at = stuck.now + 120 * 60000;
  stuck.hangs = true;
  stuck.own_ms = stuck.now;
  own_age = 0;
  for (int i = 0; i < 3600 * 4; i++) {
    const uint32_t looks = stuck.looks;
    stuck.tick();
    own_age = std::max(own_age, stuck.now - stuck.own_ms);
    if (stuck.looks != looks)
      CHECK(looks == 0 || stuck.now - stuck.own_ms <= 11000);
  }
  CHECK(stuck.looks > 5 && own_age <= 195000);
  // A panel that looks at every switch, a minute apart, never needs one
  CHECK(!games_look_due(1060000, 1000000, 0, false) && games_look_due(1180000, 1000000, 0, false));
  CHECK(!games_look_due(60000, UINT32_MAX - 60000 + 1, 0, false));  // the clock turned over

  // Switch every 5 s on a busy Sunday: the scores are still read in turn
  // (every 20 s, and a read or a look can be ahead of one), not only when the
  // board happens to land on their game
  for (int s : {5, 10, 60}) {
    LivePanel q{false, s, 30};
    q.run(120);
    CHECK(q.feed->up && q.feed->n == 4);
    q.oldest = 0;
    q.run(3600);
    CHECK(q.feed->up && q.oldest <= 40000);
    printf("four games of 30, Switch every %d s: a score is %u s old at most\n", s, (unsigned) (q.oldest / 1000));
  }
  // One game at a time keeps the owner's 5 seconds, and longer ones are theirs
  CHECK(games_switch_s(5, false) == 5 && games_switch_s(5, true) == 10 && games_switch_s(15, true) == 15);
}

int main() {
  test_parse_college_saturday();
  test_parse_other_days();
  test_games_at_once();
  test_games_followed();
  test_parse_neutral();
  test_parse_long_name();
#if LEAGUE_GLEAGUE()
  test_parse_no_clock();
#endif
  test_order();
  test_game_text();
  test_turns();
  test_line();
  test_hash_glyph();
  test_no_start_time();
  test_read_due();
  test_read_back_off();
  test_stale_drops();
  test_reads_across_turns();
  test_live_games_at_once();
  printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
