// The device page's set requests and Live mode's league pick
// (components/gameday/set_request.h). The table in fixtures/set_cases.json is
// the same one tests/web/mock_device.py checks itself against.
#include <ArduinoJson.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "celeb_now.h"
#include "sport_turn.h"
#include "fx_names_stub.h"
#include "fx_playlists.h"
#include "gameday_card.h"
#include "playlists.h"
#include "remote_mac.h"
#include "../components/panel_layout/panel_shape.h"
#include "rotation.h"
#include "set_request.h"
#include "walk.h"

using namespace espn;

static std::string abbr_of(const char *name) {
  char out[kAthleteAbbrMax + 1];
  athlete_abbr(name, out);
  return out;
}
static std::string boards_text(uint32_t mask) {
  char out[kLeaderboardsText];
  leaderboards_text(mask, out);
  return out;
}

namespace {

int checks = 0;
int failures = 0;

#define SCHECK(cond, ...)                         \
  do {                                            \
    checks++;                                     \
    if (!(cond)) {                                \
      failures++;                                 \
      printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      printf(__VA_ARGS__);                        \
      printf("\n");                               \
    }                                             \
  } while (0)

std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

std::string keys(const std::vector<League> &leagues) {
  std::string out;
  for (League l : leagues)
    out += (out.empty() ? "" : ",") + std::string(league_key(l));
  return out;
}

// What the firmware keeps for the settings a set request reaches, and what
// apply_set_'s setters store. PanelLayout's shape check (panel_shape.h, up to
// 4 wide and 2 rows in gameday-common.yaml) is the one refusal outside
// set_request.h.
struct Settings {
  int mode{4}, rotate{1}, lockon{15}, release{30}, tv_delay{0}, tz{1}, panels{1}, rows{1};
  int rotsec{0};  // Switch every under a minute, 0 when the minutes rule (PrefsRot)
  bool collide{false}, today{false}, tz_auto{true}, down{true}, count{true}, match{true}, play{true}, odds{true}, opp{true}, best{true};
  bool jump{false}, banner{true}, favtake{false};
  bool leaders{true};
  bool catchup{false};  // What did I miss, off out of the box
  bool scores{false};  // other games' scores on the ticker, off out of the box
  bool serpentine{false};  // two rows with one upside down, off out of the box
  int celebrate{2};  // celebrate.h CelebLevel
  bool walk{false};  // the setup screen is up (walk.h)
  int records{0};    // records.h RecordsLive, At breaks
  int teamup{0};     // team_up.h TeamUp, off out of the box
  std::string teamword;  // the state gives it back only as teamword_set
  bool teamask{true};    // Team up was never answered
  int big{0};        // panel_shape.h kBigGame
  bool bootaddr{true}, autoupd{false}, beta{false}, countdown{true}, top25{true}, news{false}, gameleaders{true};
  uint16_t cards_off{0};  // the Between games list's other cards (cards.h)
  bool field{true}, winbar{true}, spark{true}, bigplays{true};
  std::string cdname;
  uint32_t cdymd{0};
  TeamRef favs[16];
  FavNames names{};  // followed athletes' names (fav_names.h), kept by league and id
  // Playlists as the firmware keeps them: a name, a mask over favs and the
  // options (Prefs9 and Prefs10), its color and icon (Prefs12) and its
  // sports (Prefs13).
  struct List {
    std::string first;
    uint16_t second;
    ListOpt opt;
    uint8_t mark{0};
    LeagueMask leagues{0};
  };
  std::vector<List> lists;
  int list{0};
  int sport{0};  // the sport row playing, 1 + Sport; 0 = none
  // The tournament row playing (tourney.h), 1 up, 0 = none, and the rows
  // offered now as bits: the firmware works those out from the date.
  int tourney{0};
  uint8_t tourney_rows{0};
  // Button-only teams (playlists.h, Prefs11 solo): a bit per place in favs.
  uint16_t solo{0};
  RemoteTarget remote[4];  // the WizMote's buttons (Prefs11)
  LeagueMask live_mask{0};
  uint8_t live_sports{0};
  int games{1};
  int gameslook{0};
  std::string msg, msgurl, nick, addr, hook;
  std::string town;
  bool wxon{false};
  int wxunit{0};
  int wxline{0};
  int wxlook{kWxLookDefault};
  int wxsrc{0};
  int clklook{0};
  uint32_t leaderboards{0};  // the leaderboards blob, a bit per League (leaderboards.h)
  // The Flights page (flights.h): its distance step, facing, receiver and
  // adsb.lol key, which the state gives back only as flkey_set.
  int flrad{kFlRadiusDefault}, flface{0}, fllooks{kFlAllLooks}, flside{0}, flrare{0}, flkind{0}, flempty{0};
  bool fliss{true};
  int flevery{kFlEveryDefault};
  std::string flrx, flkey;
  std::string wxkeys[kWxSrcs];  // by source; as flkey, only wxkey_set comes back
  // The F1 page (racing_settings.h): its scenes as bits, moments, the
  // followed driver.
  int f1scenes{kF1AllScenes};
  bool f1moments{true};
  std::string f1driver;
  int f1look{0};
#if RACING_BOARDS()
  BoardDriver racer[kBoards];  // in kBoardSeries' order
#endif
  // The golf page (golf_settings.h): its scenes as bits.
  int golfscenes{kGolfAllScenes};
  int golflook{0};
  bool golfmoments{true};
  UfcFollow ufc{};
  int msgevery{kMsgEveryDefault};
  int pregame{kPregameDefault};
  NightPrefs night{night_defaults()};
  WakePrefs wake{wake_defaults()};
  // Effect playlists (fx_playlists.h) and the one playing.
  FxStore fx{};
  FxPlayer player;
  // The owner's rotation (rotation.h) and the row it has up.
  RotStore rots{};
  RotPlay rot{};
};
constexpr int kFavMax = 16;

constexpr int kMaxCols = 4;
constexpr int kMaxRows = 2;

TeamRef team_ref(const char *s) {
  TeamRef t;
  parse_team_ref(s == nullptr ? "" : s, t.league, t.id);
  return t;
}

std::string team_str(const TeamRef &t) {
  return t.id == 0 ? "" : std::string(league_key((League) t.league)) + ":" + std::to_string(t.id);
}

// GamedayComponent::card_on and set_card: a card that kept its own switch
// reads and writes that one.
bool *own_switch(Settings &s, Card c) {
  switch (c) {
    case Card::COUNTDOWN: return &s.countdown;
    case Card::TOP25: return &s.top25;
    case Card::NEWS: return &s.news;
    case Card::LEADERS: return &s.gameleaders;
    case Card::WEATHER: return &s.wxon;
    default: return nullptr;
  }
}

bool card_on(const Settings &s, Card c) {
  const bool *own = own_switch(const_cast<Settings &>(s), c);
  return own != nullptr ? *own : card_saved_on(c, s.cards_off);
}

void set_card(Settings &s, Card c, bool on) {
  if (bool *own = own_switch(s, c))
    *own = on;
  else
    s.cards_off = card_saved(c, s.cards_off, on);
}

// set_rotation_: with no rows it stays off; on, the first row goes up.
void rot_turn(Settings &s, bool on) {
  if (on == (s.rots.playing != 0) || (on && !rot_plays(s.rots.list[0])))
    return;
  s.rots.playing = on ? 1 : 0;
  s.rots.held = 0;
  s.rot = RotPlay{};
  RotIn in;
  in.can = 0xFFFF;
  if (on)
    rot_step(s.rots.list[0], s.rot, in);
}

void load(Settings &s, JsonObjectConst o) {
  if (o["favs"].is<JsonArrayConst>()) {
    int i = 0;
    for (auto f : o["favs"].as<JsonArrayConst>())
      if (i < kFavMax)
        s.favs[i++] = team_ref(f.as<const char *>());
    for (; i < kFavMax; i++)
      s.favs[i] = TeamRef{};
  }
  // A case's start may hold names already kept, {"pga:9478": "Scottie Scheffler"},
  // followed or not: flash keeps a dropped golfer's name until its entry is reused.
  if (o["favnames"].is<JsonObjectConst>()) {
    s.names = FavNames{};
    for (JsonPairConst p : o["favnames"].as<JsonObjectConst>()) {
      TeamRef t = team_ref(p.key().c_str());
      fav_name_put(s.names, t.league, t.id, p.value() | "", std::vector<std::pair<uint8_t, uint32_t>>{});
    }
  }
  if (o["lists"].is<JsonArrayConst>()) {
    s.lists.clear();
    for (JsonObjectConst l : o["lists"].as<JsonArrayConst>()) {
      uint16_t mask = 0;
      for (auto f : l["f"].as<JsonArrayConst>())
        mask |= (uint16_t) (1u << f.as<int>());
      ListOpt opt;
      if (l["days"].is<const char *>())
        list_opt_token("@d:" + std::string(l["days"].as<const char *>()), opt);
      if (l["start"].is<const char *>())
        list_opt_token("@t:" + std::string(l["start"].as<const char *>()) + "-" + (l["end"] | "00:00"), opt);
      if (l["only"] | false)
        opt.flags |= LISTOPT_ONLY;
      if (l["today"].is<bool>())
        list_opt_token(l["today"].as<bool>() ? "@today:1" : "@today:0", opt);
      uint8_t mark = 0;
      list_mark_token("@c:" + std::string(l["color"] | ""), mark);
      list_mark_token("@i:" + std::string(l["icon"] | ""), mark);
      LeagueMask leagues = 0;
      for (JsonVariantConst k : l["lg"].as<JsonArrayConst>())
        list_league_token("@lg:" + std::string(k | ""), leagues);
      s.lists.push_back({l["n"].as<const char *>(), mask, opt, mark, leagues});
    }
  }
  if (o["list"].is<int>())
    s.list = o["list"].as<int>();
  if (o["sport"].is<const char *>())
    s.sport = sport_row_from_key(o["sport"].as<const char *>());
  // As the state has them: tourneys [{"k": "bowls", ...}], tourney "bowls".
  if (o["tourneys"].is<JsonArrayConst>()) {
    s.tourney_rows = 0;
    for (JsonObjectConst t : o["tourneys"].as<JsonArrayConst>())
      if (uint8_t n = tourney_by_key(t["k"] | ""))
        s.tourney_rows |= (uint8_t) (1u << (n - 1));
  }
  if (o["tourney"].is<const char *>())
    s.tourney = tourney_by_key(o["tourney"].as<const char *>());
  // A case's start marks button-only teams by their place in favs: "favbtn": [4].
  if (o["favbtn"].is<JsonArrayConst>()) {
    s.solo = 0;
    for (JsonVariantConst i : o["favbtn"].as<JsonArrayConst>())
      s.solo |= (uint16_t) (1u << i.as<int>());
  }
  if (o["remote"].is<JsonArrayConst>()) {
    int b = 0;
    for (JsonObjectConst r : o["remote"].as<JsonArrayConst>())
      if (b < 4)
        remote_parse(r["v"] | "fav", s.remote[b++]);
  }
  if (o["live_auto"].is<bool>() || o["live"].is<JsonArrayConst>()) {
    std::string list;
    for (auto l : o["live"].as<JsonArrayConst>())
      list += std::string(l.as<const char *>()) + ",";
    s.live_mask = o["live_auto"].as<bool>() ? 0 : live_mask_from_keys(list);
  }
  if (o["livesp"].is<const char *>())
    s.live_sports = live_sports_from_keys(o["livesp"].as<const char *>());
  auto num = [&](const char *k, int &v) {
    if (o[k].is<int>())
      v = o[k].as<int>();
  };
  auto flag = [&](const char *k, bool &v) {
    if (o[k].is<bool>())
      v = o[k].as<bool>();
  };
  num("mode", s.mode);
  num("rotate", s.rotate);
  // The state's rotsec: under a minute it is the seconds, and rotate reads 1.
  if (o["rotsec"].is<int>() && o["rotsec"].as<int>() < 60) {
    s.rotsec = o["rotsec"].as<int>();
    s.rotate = 1;
  }
  num("lockon", s.lockon);
  num("release", s.release);
  num("tv_delay", s.tv_delay);
  num("tz", s.tz);
  num("panels", s.panels);
  num("rows", s.rows);
  num("msgevery", s.msgevery);
  num("pregame", s.pregame);
  num("wxunit", s.wxunit);
  num("wxline", s.wxline);
  num("wxlook", s.wxlook);
  num("wxsrc", s.wxsrc);
  num("clklook", s.clklook);
  num("flrad", s.flrad);
  num("flevery", s.flevery);
  num("flface", s.flface);
  if (o["fllook"].is<int>())
    s.fllooks = fl_looks_of_pick((uint8_t) o["fllook"].as<int>());
  if (o["fllooks"].is<const char *>())
    s.fllooks = fl_looks_from(o["fllooks"].as<const char *>());
  num("flside", s.flside);
  num("games", s.games);
  num("gameslook", s.gameslook);
  num("flrare", s.flrare);
  num("flkind", s.flkind);
  num("flempty", s.flempty);
  if (o["fliss"].is<bool>())
    s.fliss = o["fliss"].as<bool>();
  num("f1look", s.f1look);
  num("golflook", s.golflook);
  if (o["flrx"].is<const char *>())
    s.flrx = o["flrx"].as<const char *>();
  if (o["f1scenes"].is<const char *>())
    s.f1scenes = f1_scenes_from(o["f1scenes"].as<const char *>());
  if (o["golfmoments"].is<bool>())
    s.golfmoments = o["golfmoments"].as<bool>();
  if (o["ufccards"].is<const char *>())
    s.ufc.cards = (uint8_t) ufc_cards_from(o["ufccards"].as<const char *>());
#if LEAGUE_PFL()
  if (o["pflcards"].is<const char *>())
    pfl_cards_set(s.ufc, (uint8_t) ufc_cards_from(o["pflcards"].as<const char *>()));
#endif
  if (o["ufcfighters"].is<const char *>())
    ufc_fighters_from(o["ufcfighters"].as<const char *>(), s.ufc);
  if (o["golfscenes"].is<const char *>())
    s.golfscenes = golf_scenes_from(o["golfscenes"].as<const char *>());
  if (o["f1moments"].is<bool>())
    s.f1moments = o["f1moments"].as<bool>();
  if (o["f1driver"].is<const char *>())
    s.f1driver = o["f1driver"].as<const char *>();
#if RACING_BOARDS()
  for (uint8_t i = 0; i < kBoards; i++)
    board_driver_from(o[kBoardSeries[i]->driver] | "", s.racer[i]);
#endif
  // A case starts with a key set by its own value; the state has only flkey_set.
  if (o["flkey"].is<const char *>())
    s.flkey = o["flkey"].as<const char *>();
  if (o["wxkey"].is<const char *>())
    s.wxkeys[s.wxsrc] = o["wxkey"].as<const char *>();
  if (o["teamup"].is<const char *>())
    s.teamup = team_up_parse(o["teamup"].as<const char *>());
  if (o["teamword"].is<const char *>())
    s.teamword = o["teamword"].as<const char *>();
  if (o["teamask"].is<bool>())
    s.teamask = o["teamask"].as<bool>();
  if (o["hook"].is<const char *>())
    s.hook = o["hook"].as<const char *>();
  if (o["msg"].is<const char *>())
    s.msg = o["msg"].as<const char *>();
  if (o["msgurl"].is<const char *>())
    s.msgurl = o["msgurl"].as<const char *>();
  if (o["nick"].is<const char *>())
    s.nick = o["nick"].as<const char *>();
  if (o["addr"].is<const char *>())
    s.addr = o["addr"].as<const char *>();
  int collide = s.collide ? 1 : 0;
  num("collide", collide);
  s.collide = collide != 0;
  flag("today", s.today);
  flag("tz_auto", s.tz_auto);
  flag("down", s.down);
  flag("count", s.count);
  flag("match", s.match);
  flag("play", s.play);
  flag("odds", s.odds);
  flag("opp", s.opp);
  flag("best", s.best);
  flag("walk", s.walk);
  flag("jump", s.jump);
  flag("banner", s.banner);
  flag("favtake", s.favtake);
  flag("leaders", s.leaders);
  flag("scores", s.scores);
  flag("catchup", s.catchup);
  flag("serpentine", s.serpentine);
  flag("field", s.field);
  flag("winbar", s.winbar);
  flag("spark", s.spark);
  flag("bigplays", s.bigplays);
  flag("bootaddr", s.bootaddr);
  flag("autoupd", s.autoupd);
  flag("beta", s.beta);
  flag("countdown", s.countdown);
  flag("top25", s.top25);
  flag("news", s.news);
  flag("gameleaders", s.gameleaders);
  flag("wxon", s.wxon);
  if (o["town"].is<const char *>())
    s.town = o["town"].as<const char *>();
  if (o["leaderboards"].is<const char *>()) {
    LeaderboardsText t;
    parse_leaderboards(o["leaderboards"].as<const char *>(), t);
    s.leaderboards = leaderboards_apply(0, t);
  }
  // As the backup lists them: {"next": true, ...}.
  for (JsonPairConst p : o["cards"].as<JsonObjectConst>())
    if (const CardRow *r = card_row(p.key().c_str()))
      set_card(s, r->card, p.value().as<bool>());
  if (o["cdname"].is<const char *>())
    s.cdname = o["cdname"].as<const char *>();
  if (o["cddate"].is<const char *>())
    parse_countdown_date(o["cddate"].as<const char *>(), s.cdymd);
  bool on = s.night.on != 0, screen = s.night.screen_off == 0;
  flag("night", on);
  flag("nightscreen", screen);
  s.night.on = on ? 1 : 0;
  s.night.screen_off = screen ? 0 : 1;
  int level = s.night.level;
  num("nightlevel", level);
  num("celebrate", s.celebrate);
  s.night.level = (uint8_t) level;
  if (o["nightstart"].is<const char *>())
    s.night.start = (uint16_t) night_parse_time(o["nightstart"].as<const char *>());
  if (o["nightend"].is<const char *>())
    s.night.end = (uint16_t) night_parse_time(o["nightend"].as<const char *>());
  bool wake = s.wake.on != 0;
  flag("wake", wake);
  s.wake.on = wake ? 1 : 0;
  int lead = s.wake.lead;
  num("wakelead", lead);
  s.wake.lead = (uint8_t) lead;
  if (o["after"].is<const char *>())
    s.wake.after = (uint8_t) after_parse(o["after"].as<const char *>());
  if (o["records"].is<const char *>())
    s.records = records_live_parse(o["records"].as<const char *>());
  if (o["big"].is<const char *>())
    s.big = panel_shape::big_parse(o["big"].as<const char *>());
  bool holidayfx = s.wake.noholiday == 0;
  flag("holidayfx", holidayfx);
  s.wake.noholiday = holidayfx ? 0 : 1;
  bool clkdate = s.wake.clock_nodate == 0;
  flag("clkdate", clkdate);
  s.wake.clock_nodate = clkdate ? 0 : 1;
  bool clkwx = s.wake.clock_wx != 0;
  flag("clkwx", clkwx);
  s.wake.clock_wx = clkwx ? 1 : 0;
  bool takeover = s.wake.notake == 0;
  flag("takeover", takeover);
  s.wake.notake = takeover ? 0 : 1;
  // Effect playlists as the state has them, through their set text.
  if (o["fxlists"].is<JsonArrayConst>()) {
    std::string text;
    for (JsonObjectConst l : o["fxlists"].as<JsonArrayConst>()) {
      text += (text.empty() ? "" : ";") + std::string(l["n"] | "") + "=";
      std::string body;
      for (JsonObjectConst e : l["fx"].as<JsonArrayConst>())
        body += (body.empty() ? "" : ",") + std::string(e["e"] | "") + "|" + (e["p"] | "") + "|" +
                std::to_string(e["s"] | 128) + "|" + std::to_string(e["i"] | 128) + "|" + std::to_string(e["w"] | 15);
      if (l["shuffle"] | false)
        body += body.empty() ? "@shuffle" : ",@shuffle";
      text += body;
    }
    parse_fx_lists(text, fx_names(), s.fx);
  }
  if (o["rots"].is<const char *>())
    rot_parse(o["rots"].as<const char *>(), s.rots);
  rot_turn(s, o["rot"] | false);
  if (o["rothold"] | false)
    s.rots.held = s.rot.row + 1;  // the first row, up at the start
  if (o["fxlist"].is<int>() && !fx_start(s.fx, s.player, (uint8_t) o["fxlist"].as<int>(), 0))
    s.player = FxPlayer{};
}

std::vector<TeamRef> fav_refs(const Settings &s) { return std::vector<TeamRef>(s.favs, s.favs + kFavMax); }

// sport_rows_: the sport rows the favorites give Playing.
uint8_t rows(const Settings &s) {
  uint8_t sports = 0;
  for (const auto &f : s.favs)
    if (f.id != 0)
      sports |= sport_bit(f.league);
  return sport_rows(sports);
}

// remap_lists_: each playlist follows its teams through a favorites change,
// and a sport row the favorites have no row for stops.
void remap(Settings &s, const std::vector<TeamRef> &before) {
  for (auto &l : s.lists)
    l.second = remap_mask(l.second, before, fav_refs(s));
  if (!sport_row_has(rows(s), (uint8_t) s.sport))
    s.sport = 0;
}

void apply(Settings &s, const SetOp &op, bool with_lists, int keep_list, bool sport_pick) {
  std::vector<TeamRef> before = fav_refs(s);
  switch (op.kind) {
    case SetKind::MODE: s.mode = op.value; break;
    case SetKind::ROTATE:
      s.rotate = op.value;
      s.rotsec = 0;
      break;
    case SetKind::ROTSEC:
      // set_rotate_seconds: a minute or more is the minutes; under, the
      // seconds, and the minutes a 1 for firmware without them.
      if (op.value >= 60) {
        s.rotate = op.value / 60;
        s.rotsec = 0;
      } else {
        s.rotate = 1;
        s.rotsec = op.value;
      }
      break;
    case SetKind::LOCKON: s.lockon = op.value; break;
    case SetKind::RELEASE: s.release = op.value; break;
    case SetKind::TV_DELAY: s.tv_delay = op.value; break;
    case SetKind::COLLIDE: s.collide = op.on; break;
    case SetKind::TODAY: s.today = op.on; break;
    case SetKind::LIVE: s.live_mask = live_mask_after(s.live_mask, op.mask); break;
    case SetKind::LIVESP: s.live_sports = (uint8_t) op.mask; break;
    case SetKind::GAMES: s.games = op.value; break;
    case SetKind::GAMES_LOOK: s.gameslook = op.value; break;
    case SetKind::FAVS: {
      for (int i = 0; i < kFavMax; i++)
        s.favs[i] = i < (int) op.teams.size() ? op.teams[i] : TeamRef{};
      remap(s, before);
      // put_fav_names_: each name sent is kept; a ref sent alone keeps the name there is.
      std::vector<std::pair<uint8_t, uint32_t>> now;
      for (const auto &f : s.favs)
        if (f.id != 0)
          now.emplace_back(f.league, f.id);
      for (size_t i = 0; i < op.teams.size() && i < op.names.size(); i++)
        fav_name_put(s.names, op.teams[i].league, op.teams[i].id, op.names[i], now);
      break;
    }
    case SetKind::FAV_SLOT:
      s.favs[op.slot - 1] = op.team;
      remap(s, before);
      break;
    case SetKind::LISTS: {
      // set_lists_: the one being played stays chosen by its name, or by
      // list= in the same request.
      std::string active = s.list > 0 ? s.lists[s.list - 1].first : "";
      std::vector<ListDef> defs = parse_lists(op.text, kFavMax);
      // A WizMote button on a renamed playlist follows it.
      std::vector<std::string> old_names;
      std::vector<ListName> new_names;
      for (const auto &l : s.lists)
        old_names.push_back(l.first);
      for (const auto &d : defs)
        new_names.push_back(d.posted);
      for (auto &b : s.remote) {
        if (b.kind != (uint8_t) RemoteKind::LIST)
          continue;
        std::string to = list_renamed(old_names, new_names, remote_name(b));
        if (to.empty())
          continue;
        memset(b.name, 0, sizeof(b.name));
        memcpy(b.name, to.data(), std::min(to.size(), sizeof(b.name)));
      }
      LeagueMask old_leagues[kListMax] = {};
      for (size_t n = 0; n < s.lists.size() && n < (size_t) kListMax; n++)
        old_leagues[n] = s.lists[n].leagues;
      s.lists.clear();
      s.list = 0;
      for (size_t n = 0; n < defs.size(); n++) {
        const ListDef &d = defs[n];
        s.lists.push_back({d.name, list_mask(d.teams, before), d.opt, d.mark,
                           list_leagues_after(defs[n], old_names, lists_posted(defs), old_leagues)});
        if (!active.empty() && d.name == active)
          s.list = (int) s.lists.size();
      }
      if (keep_list >= 0 && keep_list <= (int) s.lists.size()) {
        s.list = keep_list;
        s.sport = 0;
        s.tourney = 0;
      }
      break;
    }
    case SetKind::REMOTE: {
      // set_remote_: a playlist's name as the playlists keep it.
      RemoteTarget t;
      remote_parse(op.text, t);
      if (t.kind == (uint8_t) RemoteKind::LIST || t.kind == (uint8_t) RemoteKind::FXLIST) {
        std::string name = list_name_clean(remote_name(t));
        memset(t.name, 0, sizeof(t.name));
        memcpy(t.name, name.data(), name.size());
        if (name.empty())
          t = RemoteTarget{};
      }
      s.remote[op.slot - 1] = t;
      break;
    }
    case SetKind::LIST:
      // set_active_list_ switches to Favorite teams; a number past the last
      // playlist is refused. With lists= set_lists_ took it, and with a
      // sport row picked, sport= does.
      if (!with_lists && !sport_pick && op.value <= (int) s.lists.size()) {
        s.list = op.value;
        s.sport = 0;
        s.tourney = 0;
        s.mode = (int) Mode::FAVORITES;
      }
      break;
    case SetKind::SPORT:
      // set_sport_row_ plays a row the favorites give; none stops the one
      // playing unless list= says what plays.
      if (op.value != 0 ? sport_row_has(rows(s), (uint8_t) op.value) : keep_list < 0 && s.sport != 0) {
        s.list = 0;
        s.sport = op.value;
        s.tourney = 0;
        s.mode = (int) Mode::FAVORITES;
      }
      break;
    case SetKind::TOURNEY:
      // set_tourney_row_ plays a row offered now in Favorite teams, in place
      // of a playlist or sport row; one not offered now is refused. none
      // stops the one playing unless list= says what plays.
      if (op.value != 0 ? ((s.tourney_rows >> (op.value - 1)) & 1u) != 0 : keep_list < 0 && s.tourney != 0) {
        s.list = 0;
        s.sport = 0;
        s.tourney = op.value;
        s.mode = (int) Mode::FAVORITES;
      }
      break;
    case SetKind::KEEPFAV:
      // keep_favorite_: a button-only team becomes a full favorite; any other
      // team changes nothing.
      for (int i = 0; i < kFavMax; i++)
        if (((s.solo >> i) & 1u) && s.favs[i] == op.team) {
          s.solo &= (uint16_t) ~(1u << i);
          break;
        }
      break;
    case SetKind::TV_SYNC:  // these need a game: test_tv_delay.cpp
    case SetKind::TV_PICK:
    case SetKind::TV_REJECT:
    case SetKind::HOMETEAMS:
    case SetKind::OFFER:
      break;  // walk_set_: the setup screen's Where's home, no setting
    case SetKind::TZ: s.tz = op.value; break;
    case SetKind::TZ_AUTO: s.tz_auto = op.on; break;
    case SetKind::DOWN: s.down = op.on; break;
    case SetKind::COUNT: s.count = op.on; break;
    case SetKind::MATCH: s.match = op.on; break;
    case SetKind::PLAY: s.play = op.on; break;
    case SetKind::ODDS: s.odds = op.on; break;
    case SetKind::OPP: s.opp = op.on; break;
    case SetKind::CELEBRATE: s.celebrate = op.value; break;
    case SetKind::BEST: s.best = op.on; break;
    case SetKind::JUMP: s.jump = op.on; break;
    case SetKind::BANNER: s.banner = op.on; break;
    case SetKind::FAVTAKE: s.favtake = op.on; break;
    case SetKind::LEADERS: s.leaders = op.on; break;
    case SetKind::SCORES: s.scores = op.on; break;
    case SetKind::CATCHUP: s.catchup = op.on; break;
    case SetKind::SERPENTINE: s.serpentine = op.on; break;
    case SetKind::FIELD: s.field = op.on; break;
    case SetKind::WINBAR: s.winbar = op.on; break;
    case SetKind::SPARK: s.spark = op.on; break;
    case SetKind::BIGPLAYS: s.bigplays = op.on; break;
    case SetKind::FX_LISTS: {
      // set_fx_lists_: the one playing follows fx_after_edit and keeps its place.
      FxList before{};
      if (s.player.list >= 1 && s.player.list <= s.fx.count)
        before = s.fx.list[s.player.list - 1];
      std::vector<std::string> old_names;
      std::vector<ListName> new_names;
      for (uint8_t n = 0; n < s.fx.count; n++)
        old_names.push_back(s.fx.list[n].name);
      parse_fx_lists(op.text, fx_names(), s.fx, &new_names);
      // A WizMote button on a renamed effect playlist follows it.
      for (auto &b : s.remote) {
        if (b.kind != (uint8_t) RemoteKind::FXLIST)
          continue;
        std::string to = list_renamed(old_names, new_names, remote_name(b));
        if (to.empty())
          continue;
        memset(b.name, 0, sizeof(b.name));
        memcpy(b.name, to.data(), std::min(to.size(), sizeof(b.name)));
      }
      fx_after_edit(s.fx, s.player, before);
      break;
    }
    case SetKind::FX_LIST:
      // play_fx_list_: past the last one is refused; 0 stops; an empty one doesn't start.
      if (op.value <= s.fx.count && !fx_start(s.fx, s.player, (uint8_t) op.value, 0))
        s.player = FxPlayer{};
      break;
    case SetKind::ROTS: {
      // set_rotations_: the row up stays up, wherever it moved to.
      const RotList was = s.rots.list[0];
      rot_parse(op.text, s.rots);
      s.rots.held = rot_held_after(was, s.rots.held, s.rots.list[0]);
      rot_after_edit(was, s.rots.list[0], s.rot);
      if (s.rots.playing == 0)
        s.rot = RotPlay{};
      break;
    }
    case SetKind::ROT:
      rot_turn(s, op.on);
      break;
    case SetKind::ROT_GO:
    case SetKind::ROT_HOLD: {
      // rot_show_now_ and rot_play_on_
      if (s.rots.playing == 0)
        break;
      if (op.kind == SetKind::ROT_HOLD && op.value == 0) {
        rot_release(s.rots.list[0], s.rot, s.rot.game);
        s.rots.held = 0;
        break;
      }
      const int row = rot_find(s.rots.list[0], op.value, op.text);
      if (row < 0)
        break;
      s.rots.held = op.kind == SetKind::ROT_HOLD ? (uint8_t) (row + 1) : 0;
      rot_show_now(s.rots.list[0], s.rot, (uint8_t) row, 0, s.rot.game);
      break;
    }
    case SetKind::BOOTADDR: s.bootaddr = op.on; break;
    case SetKind::AUTOUPD: s.autoupd = op.on; break;
    case SetKind::BETA: s.beta = op.on; break;
    case SetKind::COUNTDOWN: s.countdown = op.on; break;
    case SetKind::TOP25: s.top25 = op.on; break;
    case SetKind::NEWS: s.news = op.on; break;
    case SetKind::GAMELEADERS: s.gameleaders = op.on; break;
    case SetKind::CARDS:
      for (const auto &r : kCards)
        if (op.mask & card_bit(r.card))
          set_card(s, r.card, (op.value & card_bit(r.card)) != 0);
      break;
    case SetKind::CD_NAME: s.cdname = op.text; break;
    case SetKind::CD_DATE: s.cdymd = op.ymd; break;
    case SetKind::MSG: s.msg = op.text; break;
    case SetKind::MSGURL: s.msgurl = op.text; break;
    case SetKind::MSGEVERY: s.msgevery = op.value; break;
    case SetKind::NICK: s.nick = op.text; break;
    case SetKind::ADDR: s.addr = op.text; break;  // as if nothing else has the name
    case SetKind::HOOK: s.hook = op.text; break;
    case SetKind::PREGAME: s.pregame = op.value; break;
    // set_town(): a new town turns the card on, "" turns it off, the same
    // town again leaves the switch alone.
    case SetKind::TOWN:
      if (op.text != s.town) {
        s.town = op.text;
        s.wxon = !op.text.empty();
      }
      break;
    case SetKind::WXON: s.wxon = op.on; break;
    case SetKind::WXUNIT: s.wxunit = op.value; break;
    case SetKind::WXLINE: s.wxline = op.value; break;
    case SetKind::WXLOOK: s.wxlook = op.value; break;
    case SetKind::WXSRC: s.wxsrc = op.value; break;
    case SetKind::WXKEY:
      if (s.wxsrc != 0)
        s.wxkeys[s.wxsrc] = op.text;
      break;
    case SetKind::CLOCK_LOOK: s.clklook = op.value; break;
    case SetKind::LEADERBOARDS: {
      LeaderboardsText t;
      t.on = (uint32_t) op.value;
      t.named = op.named;
      s.leaderboards = leaderboards_apply(s.leaderboards, t);
      break;
    }
    case SetKind::FL_RADIUS: s.flrad = op.value; break;
    case SetKind::FL_FACE: s.flface = op.value; break;
    case SetKind::FL_LOOK: s.fllooks = fl_looks_of_pick((uint8_t) op.value); break;
    case SetKind::FL_LOOKS: s.fllooks = op.mask; break;
    case SetKind::FL_SIDE: s.flside = op.value; break;
    case SetKind::FL_RARE: s.flrare = op.value; break;
    case SetKind::FL_KIND: s.flkind = op.value; break;
    case SetKind::FL_EMPTY: s.flempty = op.value; break;
    case SetKind::FL_ISS: s.fliss = op.on; break;
    case SetKind::FL_EVERY: s.flevery = op.value; break;
    case SetKind::FL_RX: s.flrx = op.text; break;
    case SetKind::FL_KEY: s.flkey = op.text; break;
    case SetKind::F1_SCENES: s.f1scenes = op.mask; break;
    case SetKind::F1_MOMENTS: s.f1moments = op.on; break;
    case SetKind::F1_DRIVER: s.f1driver = op.text; break;
    case SetKind::F1_LOOK: s.f1look = op.value; break;
#if LEAGUE_NASCAR()
    case SetKind::NASCAR_DRIVER: board_driver_from(op.text, s.racer[board_at(SportUp::NASCAR)]); break;
#endif
#if LEAGUE_INDYCAR()
    case SetKind::INDYCAR_DRIVER: board_driver_from(op.text, s.racer[board_at(SportUp::INDYCAR)]); break;
#endif
#if LEAGUE_PFL()
    case SetKind::PFL_CARDS: pfl_cards_set(s.ufc, (uint8_t) op.value); break;
#endif
    case SetKind::GOLF_SCENES: s.golfscenes = op.mask; break;
    case SetKind::GOLF_LOOK: s.golflook = op.value; break;
    case SetKind::GOLF_MOMENTS: s.golfmoments = op.on; break;
    case SetKind::UFC_CARDS: s.ufc.cards = (uint8_t) op.value; break;
    case SetKind::UFC_FIGHTERS: ufc_fighters_from(op.text, s.ufc); break;
    case SetKind::NIGHT: s.night.on = op.on ? 1 : 0; break;
    case SetKind::NIGHT_START: s.night.start = (uint16_t) op.value; break;
    case SetKind::NIGHT_END: s.night.end = (uint16_t) op.value; break;
    case SetKind::NIGHT_SCREEN: s.night.screen_off = op.on ? 0 : 1; break;
    case SetKind::NIGHT_LEVEL: s.night.level = (uint8_t) op.value; break;
    case SetKind::WAKE: s.wake.on = op.on ? 1 : 0; break;
    case SetKind::WAKE_LEAD: s.wake.lead = (uint8_t) op.value; break;
    case SetKind::AFTER: s.wake.after = (uint8_t) op.value; break;
    case SetKind::RECORDS: s.records = op.value; break;
    case SetKind::TEAM_UP:
      s.teamask = s.teamask && op.value == 0;
      s.teamup = op.value;
      break;
    case SetKind::TEAM_ASK: s.teamask = op.on && s.teamup == 0; break;
    case SetKind::TEAM_WORD: s.teamword = op.text; break;
    case SetKind::BIG: s.big = op.value; break;
    case SetKind::HOLIDAYFX: s.wake.noholiday = op.on ? 0 : 1; break;
    case SetKind::CLOCK_DATE: s.wake.clock_nodate = op.on ? 0 : 1; break;
    case SetKind::CLOCK_WX: s.wake.clock_wx = op.on ? 1 : 0; break;
    case SetKind::TAKEOVER: s.wake.notake = op.on ? 0 : 1; break;
    case SetKind::CELEB_NOW: break;  // a show on the panel, no setting
    case SetKind::WALK: s.walk = op.on; break;
    case SetKind::PANELS:
      if (panel_shape::shape_ok(op.value, op.mask, kMaxCols, kMaxRows)) {
        s.panels = op.value;
        s.rows = op.mask;
      }
      break;
  }
}

// The settings keys of rebuild_state_'s document, teams as league:id.
void state_doc(const Settings &s, JsonDocument &doc) {
  doc["mode"] = s.mode;
  doc["rotate"] = s.rotate;
  doc["rotsec"] = s.rotsec != 0 ? s.rotsec : s.rotate * 60;
  doc["lockon"] = s.lockon;
  doc["release"] = s.release;
  doc["tv_delay"] = s.tv_delay;
  doc["collide"] = s.collide ? 1 : 0;
  int fav_n = 4;
  for (int i = 4; i < kFavMax; i++)
    if (s.favs[i].id != 0)
      fav_n = i + 1;
  JsonArray favs = doc["favs"].to<JsonArray>();
  for (int i = 0; i < fav_n; i++)
    favs.add(team_str(s.favs[i]));
  // put_team's name and abbr for each followed athlete with a kept name, by
  // league:id; set_cases.json compares favs as refs alone.
  JsonObject favnames = doc["favnames"].to<JsonObject>();
  for (int i = 0; i < fav_n; i++) {
    std::string name = fav_name_get(&s.names, s.favs[i].league, s.favs[i].id);
    if (!athlete_league(s.favs[i].league) || name.empty())
      continue;
    JsonObject n = favnames[team_str(s.favs[i])].to<JsonObject>();
    n["name"] = name;
    if (!abbr_of(name.c_str()).empty())
      n["abbr"] = abbr_of(name.c_str());
  }
  JsonArray lists = doc["lists"].to<JsonArray>();
  for (const auto &l : s.lists) {
    JsonObject o = lists.add<JsonObject>();
    o["n"] = l.first;
    JsonArray f = o["f"].to<JsonArray>();
    for (int i = 0; i < kFavMax; i++)
      if (s.favs[i].id != 0 && ((l.second >> i) & 1u))
        f.add(i);
    std::string days;
    for (int d = 0; d < 7; d++)
      if ((l.opt.days >> d) & 1u)
        days += (char) ('0' + d);
    o["days"] = days;
    o["start"] = list_time_text(l.opt.start);
    o["end"] = list_time_text(l.opt.end);
    o["only"] = (l.opt.flags & LISTOPT_ONLY) != 0;
    if (l.opt.flags & LISTOPT_TODAY_SET)
      o["today"] = (l.opt.flags & LISTOPT_TODAY) != 0;
    o["color"] = list_color_key(l.mark);
    o["icon"] = list_icon_key(l.mark);
    JsonArray lg = o["lg"].to<JsonArray>();
    for (const auto &info : kLeagues)
      if (l.leagues & league_bit(info.league))
        lg.add(info.key);
  }
  doc["list"] = s.list;
  // rebuild_state_'s effect playlists.
  FxNames fxn = fx_names();
  JsonArray fxl = doc["fxlists"].to<JsonArray>();
  for (uint8_t n = 0; n < s.fx.count; n++) {
    JsonObject o = fxl.add<JsonObject>();
    o["n"] = s.fx.list[n].name;
    o["shuffle"] = (s.fx.list[n].flags & FXLIST_SHUFFLE) != 0;
    JsonArray fx = o["fx"].to<JsonArray>();
    for (uint8_t i = 0; i < s.fx.list[n].count; i++) {
      const FxEntry &e = s.fx.list[n].fx[i];
      JsonObject x = fx.add<JsonObject>();
      x["e"] = e.effect;
      x["p"] = fxn.palette_name(e.palette);
      x["s"] = e.speed;
      x["i"] = e.intensity;
      x["w"] = kFxWaitSeconds[e.wait];
    }
  }
  doc["fxlist"] = s.player.list;
  char rots[kRotTextMax];
  rot_text(s.rots, rots, sizeof(rots));
  doc["rots"] = (char *) rots;
  doc["rot"] = s.rots.playing != 0;
  doc["rothold"] = s.rots.held != 0;
  doc["rotrow"] = s.rots.playing != 0 && s.rot.up ? s.rot.row + 1 : 0;
  std::vector<std::string> names, fx_lists;
  for (const auto &l : s.lists)
    names.push_back(l.first);
  for (uint8_t n = 0; n < s.fx.count; n++)
    fx_lists.push_back(s.fx.list[n].count > 0 ? s.fx.list[n].name : "");
  JsonArray remote = doc["remote"].to<JsonArray>();
  for (int b = 1; b <= 4; b++) {
    JsonObject o = remote.add<JsonObject>();
    o["v"] = remote_text(s.remote[b - 1]);
    o["gone"] = remote_resolve((uint8_t) b, s.remote[b - 1], fav_refs(s), names, 0, fx_lists).gone;
  }
  JsonArray sports = doc["sports"].to<JsonArray>();
  for (uint8_t row = 1; row <= kSportCount; row++)
    if (sport_row_has(rows(s), row))
      sports.add(kSportKeys[row - 1]);
  doc["sport"] = sport_row_has(rows(s), (uint8_t) s.sport) ? kSportKeys[s.sport - 1] : "";
  doc["tourney"] = tourney_key((uint8_t) s.tourney);
  // The places in favs whose team is button-only (the state's favs[].btn).
  JsonArray favbtn = doc["favbtn"].to<JsonArray>();
  for (int i = 0; i < fav_n; i++)
    if (s.favs[i].id != 0 && ((s.solo >> i) & 1u))
      favbtn.add(i);
  doc["today"] = s.today;
  std::vector<uint8_t> fav_leagues;
  bool team = false;  // a golfer is a favorite, not a team
  for (const auto &f : s.favs)
    if (f.id != 0) {
      fav_leagues.push_back(f.league);
      team = team || !leaderboard_league((League) f.league);
    }
  JsonArray live = doc["live"].to<JsonArray>();
  bool no_team = no_team_default((uint8_t) s.mode, team);
  for (League l : no_team ? no_team_leagues() : live_leagues(s.live_mask, fav_leagues))
    live.add(league_key(l));
  doc["live_auto"] = s.live_mask == 0;
  char sp[kLiveSportsText];
  live_sports_keys(s.live_sports, sp);
  doc["livesp"] = sp;
  doc["games"] = s.games;
  doc["gameslook"] = s.gameslook;
  doc["tz"] = s.tz;
  doc["tz_auto"] = s.tz_auto;
  doc["down"] = s.down;
  doc["count"] = s.count;
  doc["match"] = s.match;
  doc["play"] = s.play;
  doc["odds"] = s.odds;
  doc["opp"] = s.opp;
  doc["celebrate"] = s.celebrate;
  doc["walk"] = s.walk;
  doc["best"] = s.best;
  doc["jump"] = s.jump;
  doc["banner"] = s.banner;
  doc["favtake"] = s.favtake;
  doc["leaders"] = s.leaders;
  doc["scores"] = s.scores;
  doc["catchup"] = s.catchup;
  doc["serpentine"] = s.serpentine;
  doc["field"] = s.field;
  doc["winbar"] = s.winbar;
  doc["records"] = records_live_word((RecordsLive) s.records);
  doc["teamup"] = team_up_word((TeamUp) s.teamup);
  doc["teamword_set"] = !s.teamword.empty();
  doc["teamask"] = s.teamask;
  doc["spark"] = s.spark;
  doc["bigplays"] = s.bigplays;
  doc["bootaddr"] = s.bootaddr;
  doc["autoupd"] = s.autoupd;
  doc["beta"] = s.beta;
  doc["countdown"] = s.countdown;
  doc["top25"] = s.top25;
  doc["news"] = s.news;
  doc["gameleaders"] = s.gameleaders;
  // The state's list has names and more; the cases compare the switches.
  JsonObject cards = doc["cards"].to<JsonObject>();
  for (const auto &r : kCards)
    cards[r.id] = card_on(s, r.card);
  doc["cdname"] = s.cdname;
  doc["cddate"] = countdown_date_text(s.cdymd);
  doc["panels"] = s.panels;
  doc["rows"] = s.rows;
  doc["big"] = panel_shape::big_word((uint8_t) s.big);
  doc["msg"] = s.msg;
  doc["msgurl"] = s.msgurl;
  doc["msgevery"] = s.msgevery;
  doc["nick"] = s.nick;
  doc["addr"] = s.addr;
  doc["hook"] = s.hook;
  doc["pregame"] = s.pregame;
  doc["town"] = s.town;
  doc["wxon"] = s.wxon;
  doc["wxunit"] = s.wxunit;
  doc["wxline"] = s.wxline;
  doc["wxlook"] = s.wxlook;
  doc["wxsrc"] = s.wxsrc;
  doc["wxkey_set"] = !s.wxkeys[s.wxsrc].empty();
  doc["clklook"] = s.clklook;
  doc["clkdate"] = s.wake.clock_nodate == 0;
  doc["clkwx"] = s.wake.clock_wx != 0;
  doc["leaderboards"] = boards_text(s.leaderboards);
  doc["flrad"] = s.flrad;
  doc["flface"] = s.flface;
  doc["fllook"] = fl_pick_of_looks((uint8_t) s.fllooks);
  {
    char looks[kFlLooksText];
    fl_looks_text((uint8_t) s.fllooks, looks, sizeof(looks));
    doc["fllooks"] = looks;
  }
  doc["flside"] = s.flside;
  doc["flrare"] = s.flrare;
  doc["flkind"] = s.flkind;
  doc["flempty"] = s.flempty;
  doc["fliss"] = s.fliss;
  doc["flevery"] = s.flevery;
  doc["flrx"] = s.flrx;
  doc["flkey_set"] = !s.flkey.empty();
  {
    char scenes[40];
    f1_scenes_text((uint8_t) s.f1scenes, scenes, sizeof(scenes));
    doc["f1scenes"] = scenes;
  }
  doc["f1moments"] = s.f1moments;
  doc["f1driver"] = s.f1driver;
  doc["f1look"] = s.f1look;
#if RACING_BOARDS()
  for (uint8_t i = 0; i < kBoards; i++) {
    char driver[40];
    board_driver_text(s.racer[i], driver, sizeof(driver));
    doc[kBoardSeries[i]->driver] = driver;
  }
#endif
  {
    char scenes[48];
    golf_scenes_text((uint8_t) s.golfscenes, scenes, sizeof(scenes));
    doc["golfscenes"] = scenes;
    doc["golflook"] = s.golflook;
    doc["golfmoments"] = s.golfmoments;
    char fighters[kUfcFightersText];
    ufc_fighters_text(s.ufc, fighters, sizeof(fighters));
    doc["ufccards"] = ufc_cards_key(s.ufc.cards);
    doc["ufcfighters"] = fighters;
#if LEAGUE_PFL()
    doc["pflcards"] = ufc_cards_key(pfl_cards(s.ufc));
#endif
  }
  doc["night"] = s.night.on != 0;
  doc["nightstart"] = night_time_text(s.night.start);
  doc["nightend"] = night_time_text(s.night.end);
  doc["nightscreen"] = s.night.screen_off == 0;
  doc["nightlevel"] = s.night.level;
  doc["wake"] = s.wake.on != 0;
  doc["wakelead"] = s.wake.lead;
  doc["after"] = after_word(s.wake.after);
  doc["holidayfx"] = s.wake.noholiday == 0;
  doc["takeover"] = s.wake.notake == 0;
}

// A case with "if" is for a build with that league on.
bool case_on(JsonObjectConst c) {
  const std::string league = c["if"] | "";
  if (league == "NASCAR")
    return LEAGUE_NASCAR();
  if (league == "INDYCAR")
    return LEAGUE_INDYCAR();
  if (league == "PFL")
    return LEAGUE_PFL();
  SCHECK(league.empty(), "%s: no such league as %s", c["name"] | "?", league.c_str());
  return true;
}

// Read from the switches' own text, so a league that is on and has lost its
// row still counts as one the build should have.
bool switched_off(const std::string &key) {
  static const std::string switches = slurp("../components/gameday/league_switches.h");
  std::string name = key;
  for (char &c : name)
    c = (char) toupper((unsigned char) c);
  return switches.find("#define LEAGUE_" + name + "() 0") != std::string::npos;
}

// "up" in a case's panel: the page the Scoreboard has up in the board's place.
SportUp fixture_up(const std::string &word) {
  if (word == "f1")
    return SportUp::F1;
  if (word == "golf")
    return SportUp::GOLF;
  if (word == "ufc")
    return SportUp::UFC;
  if (word == "games")
    return SportUp::GAMES;
  SCHECK(word.empty(), "\"%s\" is no page the Scoreboard puts up", word.c_str());
  return SportUp::NONE;
}

void test_fixture_cases() {
  JsonDocument fx;
  DeserializationError err = deserializeJson(fx, slurp("fixtures/set_cases.json"));
  SCHECK(!err, "fixtures/set_cases.json: %s", err.c_str());
  int n = 0;
  for (JsonObjectConst c : fx["cases"].as<JsonArrayConst>()) {
    if (!case_on(c))
      continue;
    n++;
    const char *name = c["name"] | "?";
    Settings s;
    load(s, fx["base"].as<JsonObjectConst>());
    load(s, c["start"].as<JsonObjectConst>());
    // handle_set_: only kSetKeys, in that order; 400 when none are there.
    std::vector<std::pair<std::string, std::string>> kv;
    for (const char *key : kSetKeys)
      for (JsonArrayConst p : c["set"].as<JsonArrayConst>())
        if (std::string(p[0].as<const char *>()) == key)
          kv.emplace_back(key, p[1].as<const char *>());
    int status = kv.empty() ? 400 : 200;
    // celebnow the panel won't play now (celeb_now.h) refuses the whole
    // request with its why. "panel" says what the panel is doing.
    std::string why;
    for (const auto &p : kv)
      if (p.first == "celebnow") {
        JsonObjectConst panel = c["panel"];
        const Showing showing = panel["page"] | false ? Showing::PICKED : Showing::BOARD;
        CelebNowBlock b = celeb_now_block((CelebLevel) s.celebrate, panel["dark"] | false, panel["live"] | false,
                                          board_page_up(showing, fixture_up(panel["up"] | "")));
        if (b != CelebNowBlock::NONE) {
          status = 409;
          why = celeb_now_why(b);
          kv.clear();
        }
        break;
      }
    SCHECK(status == (c["status"] | 200), "%s: status %d", name, status);
    SCHECK(why == (c["why"] | ""), "%s: why is \"%s\"", name, why.c_str());
    std::vector<SetOp> ops;
    SetRequest request;
    for (const auto &p : kv) {
      SetOp op;
      if (request.take(p.first, p.second, op, kFavMax))
        ops.push_back(op);
    }
    // apply_ops_: list= with lists= names the playlist playing after the change.
    // A sport row picked takes over list= in the same request.
    bool with_lists = false, sport_pick = false;
    int keep_list = -1;
    for (const auto &op : ops) {
      with_lists = with_lists || op.kind == SetKind::LISTS;
      // A tournament row picked takes the place of a list the same way.
      sport_pick = sport_pick || ((op.kind == SetKind::SPORT || op.kind == SetKind::TOURNEY) && op.value != 0);
      if (op.kind == SetKind::LIST)
        keep_list = op.value;
    }
    for (const auto &op : ops)
      apply(s, op, with_lists, keep_list, sport_pick);
    JsonDocument got;
    state_doc(s, got);
    for (JsonPairConst e : c["expect"].as<JsonObjectConst>()) {
      std::string want, have;
      if (e.key() == "live" && e.value() == "every") {
        JsonDocument every;
        for (const char *key : fx["every"].as<JsonArrayConst>())
          if (!switched_off(key))
            every.add(key);
        serializeJson(every, want);
      } else {
        serializeJson(e.value(), want);
      }
      serializeJson(got[e.key().c_str()], have);
      SCHECK(want == have, "%s: %s is %s, expected %s", name, e.key().c_str(), have.c_str(), want.c_str());
    }
  }
  SCHECK(n >= 50, "only %d cases read from fixtures/set_cases.json", n);
}

// Every key the firmware takes has a "key=" line in fuzz_set.dict, so the
// fuzzer reaches its parser, and a row in set_cases.json, so the page's mock
// is checked against it. A key added to kSetKeys without them fails here.
void test_every_key_covered() {
  std::string dict = slurp("fuzz_set.dict");
  SCHECK(!dict.empty(), "fuzz_set.dict is missing or empty");
  std::vector<std::string> lines;
  std::stringstream in(dict);
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    lines.push_back(line);
  }
  JsonDocument fx;
  DeserializationError err = deserializeJson(fx, slurp("fixtures/set_cases.json"));
  SCHECK(!err, "fixtures/set_cases.json: %s", err.c_str());
  for (const char *key : kSetKeys) {
    const std::string want = "\"" + std::string(key) + "=\"";
    bool in_dict = false;
    for (const auto &line : lines)
      in_dict = in_dict || line == want;
    SCHECK(in_dict, "kSetKeys has %s but fuzz_set.dict has no %s line", key, want.c_str());
    bool row = false;
    for (JsonObjectConst c : fx["cases"].as<JsonArrayConst>())
      for (JsonArrayConst p : c["set"].as<JsonArrayConst>())
        row = row || strcmp(p[0] | "", key) == 0;
    SCHECK(row, "kSetKeys has %s but fixtures/set_cases.json has no case that sets it", key);
  }
}

void test_cards() {
  // Every card has its own id and bit, and the bits fit the saved mask.
  uint16_t seen = 0;
  for (const auto &r : kCards) {
    SCHECK(card_row(r.id) == &r, "card %s: its id is its own", r.id);
    SCHECK((seen & card_bit(r.card)) == 0, "card %s: its bit is its own", r.id);
    seen |= card_bit(r.card);
    // A card saved in cards_off keeps its bit through a load; the countdown and
    // news keep their own bytes.
    bool own = r.card == Card::COUNTDOWN || r.card == Card::NEWS || r.card == Card::WEATHER;
    SCHECK(((kCardsOffBits & card_bit(r.card)) != 0) == !own, "card %s: cards_off keeps its bit", r.id);
    // A saved 0 is the default for a card in cards_off: on, but the Game Day
    // card's, which is its build's.
    if (!own)
      SCHECK(r.on == card_saved_on(r.card, 0), "card %s: a saved 0 is its default", r.id);
  }
  // The Game Day card: off on a home panel, and its bit turns it on.
  SCHECK(card_row("gamedaycard") != nullptr && !card_row("gamedaycard")->on, "the Game Day card is off by default");
  SCHECK(!card_saved_on(Card::GAMEDAY, 0) && card_saved_on(Card::GAMEDAY, card_bit(Card::GAMEDAY)),
         "the Game Day card: its bit means on");
  SCHECK(card_saved(Card::GAMEDAY, 0, true) == card_bit(Card::GAMEDAY) &&
             card_saved(Card::GAMEDAY, card_bit(Card::GAMEDAY), false) == 0,
         "the Game Day card: on sets its bit, off clears it");
  SCHECK(card_saved(Card::CLOCK, 0, false) == card_bit(Card::CLOCK) && card_saved_on(Card::CLOCK, 0),
         "the other cards: their bit means off");
  // Its words: every wording fits the card's lines and its 64 px.
  for (int w = 0; w < kGamedayCardWordings; w++) {
    int n = 0;
    const GamedayCardLine *l = gameday_card_lines(w, n);
    SCHECK(n > 0 && n <= kGamedayCardLinesMax, "wording %d: %d lines", w, n);
    for (int i = 0; i < n; i++) {
      // spleen_8, _12 and _16 are 5, 6 and 8 px a letter.
      const size_t em = l[i].px >= 16 ? 8 : l[i].px >= 12 ? 6 : 5;
      SCHECK(strlen(l[i].s) * em <= 64, "wording %d line %d fits 64 px", w, i);
      SCHECK(l[i].y + l[i].px <= 64, "wording %d line %d fits the panel's height", w, i);
    }
  }
  // Bits the cards had before the list (game leaders 0, Top 25 5) keep their meaning.
  SCHECK(card_bit(Card::LEADERS) == 1u << 0 && card_bit(Card::TOP25) == 1u << 5, "saved bits kept");
  SCHECK(card_row("news") != nullptr && !card_row("news")->on, "news is off by default");

  // The board's base card. Next game on: the clock only between seasons, with Clock on.
  SCHECK(!clock_instead(true, true, true, false), "next game on, in season: the next game");
  SCHECK(clock_instead(true, true, true, true), "next game on, between seasons: the clock");
  SCHECK(!clock_instead(true, false, true, true), "clock off, between seasons: the next game stays");
  // Next game off: the clock between games whatever Clock says, never over a game or a final.
  SCHECK(clock_instead(false, true, true, false), "next game off: the clock");
  SCHECK(clock_instead(false, false, true, false), "next game and clock off: still the clock");
  SCHECK(!clock_instead(false, true, false, false), "next game off, a game on the board: the game");
  SCHECK(!clock_instead(false, false, false, false), "next game and clock off, a game on the board: the game");
}

void test_parse_set() {
  SetOp op;
  SCHECK(!parse_set("bogus", "1", op, kFavMax), "unknown key");
  SCHECK(!parse_set("fav5", "nfl:6", op, kFavMax), "fav5 is not a remote slot");
  SCHECK(!parse_set("fav0", "nfl:6", op, kFavMax), "fav0 is not a remote slot");
  SCHECK(parse_set("fav4", "nfl:6", op, kFavMax) && op.kind == SetKind::FAV_SLOT && op.slot == 4 && op.team.id == 6,
         "fav4");
  SCHECK(parse_set("fav1", "none", op, kFavMax) && op.slot == 1 && op.team.id == 0, "fav1 none");
  SCHECK(!parse_set("fav1", "nfl:99999", op, kFavMax), "fav1 unknown team");
  SCHECK(!parse_set("team", "nfl:6", op, kFavMax), "team is not a setting");
  SCHECK(parse_set("sport", "basketball", op, kFavMax) && op.kind == SetKind::SPORT && op.value == 3, "sport row");
  SCHECK(parse_set("sport", "none", op, kFavMax) && op.kind == SetKind::SPORT && op.value == 0, "sport none");
  SCHECK(!parse_set("sport", "", op, kFavMax) && !parse_set("sport", "Football", op, kFavMax) &&
             !parse_set("sport", "racing", op, kFavMax),
         "a word that names no sport");

  SCHECK(parse_set("favs", "nfl:6,bogus,nfl:6,mlb:15", op, kFavMax), "favs");
  SCHECK(op.teams.size() == 2 && op.refused.size() == 1 && op.refused[0] == "bogus", "favs drops repeats, logs bad");
  SCHECK(parse_set("favs", "nfl:1,nfl:2,nfl:3", op, 2) && op.teams.size() == 2, "favs stops at fav_max");

  SCHECK(parse_set("rotate", "-5", op, kFavMax) && op.value == kRotateMinMinutes, "rotate -5");
  SCHECK(parse_set("rotate", "999", op, kFavMax) && op.value == kRotateMaxMinutes, "rotate 999");
  SCHECK(!parse_set("lockon", "", op, kFavMax), "lockon empty is refused");
  SCHECK(!parse_set("release", "60s", op, kFavMax), "release with trailing text is refused");
  SCHECK(!parse_set("mode", "abc", op, kFavMax), "mode text is refused, not Favorites");
  SCHECK(!parse_set("mode", "1.5", op, kFavMax), "mode 1.5 is refused");
  SCHECK(!parse_set("rotate", "9999999", op, kFavMax), "rotate past six digits is refused");
  SCHECK(parse_set("release", "100000", op, kFavMax) && op.value == kReleaseMaxSeconds, "release 100000");
  SCHECK(parse_set("tv_sync", "1", op, kFavMax) && op.kind == SetKind::TV_SYNC && op.on, "tv_sync 1");
  SCHECK(parse_set("tv_sync", "0", op, kFavMax) && op.kind == SetKind::TV_SYNC && !op.on, "tv_sync 0 cancels");
  SCHECK(!parse_set("tv_sync", "", op, kFavMax) && !parse_set("tv_sync", "2", op, kFavMax), "tv_sync takes 1 or 0");
  SCHECK(parse_set("tv_pick", "-1", op, kFavMax) && op.kind == SetKind::TV_PICK && op.value == -1, "tv_pick -1");
  SCHECK(parse_set("tv_pick", "15", op, kFavMax) && op.value == 15, "tv_pick 15");
  SCHECK(!parse_set("tv_pick", "-2", op, kFavMax) && !parse_set("tv_pick", "16", op, kFavMax), "tv_pick out of range");
  SCHECK(parse_set("tv_reject", "1", op, kFavMax) && op.kind == SetKind::TV_REJECT, "tv_reject 1");
  SCHECK(!parse_set("tv_reject", "0", op, kFavMax), "tv_reject takes 1 only");
  SCHECK(set_key_once("tv_pick") && set_key_once("tv_reject"), "the backup keeps neither answer");
  SCHECK(set_key_once("tv_sync") && !set_key_once("tv_delay"), "the backup keeps tv_delay, not tv_sync");
  SCHECK(parse_set("mode", "0", op, kFavMax) && op.value == (int) Mode::FAVORITES, "mode 0, My team before, is Favorites");
  SCHECK(parse_set("mode", "2", op, kFavMax) && op.value == 2, "an old live mode stays");
  SCHECK(read_mode(0) == 4 && read_mode(4) == 4 && read_mode(5) == 5 && read_mode(6) == -1 && read_mode(-1) == -1,
         "read_mode");
  SCHECK(parse_set("mode", "5", op, kFavMax) && op.value == 5, "mode 5");
  SCHECK(!parse_set("mode", "6", op, kFavMax), "mode 6");
  SCHECK(parse_set("panels", "7", op, kFavMax) && op.value == 7 && op.mask == 1,
         "panels passes the count through, one row");
  SCHECK(parse_set("panels", "2x2", op, kFavMax) && op.value == 2 && op.mask == 2, "panels 2x2 is two wide, two rows");
  SCHECK(parse_set("panels", "4x1", op, kFavMax) && op.value == 4 && op.mask == 1, "panels 4x1 is four wide, one row");
  SCHECK(!parse_set("panels", "2x", op, kFavMax), "panels 2x has no rows");
  SCHECK(!parse_set("panels", "x2", op, kFavMax), "panels x2 has no width");
  SCHECK(!parse_set("panels", "2x0", op, kFavMax), "panels 2x0 is refused");
  SCHECK(!parse_set("panels", "2x2x2", op, kFavMax), "panels 2x2x2 is refused");
  SCHECK(!parse_set("panels", "2x256", op, kFavMax), "panels 2x256 is refused");
  SCHECK(!parse_set("panels", "257", op, kFavMax), "panels 257 is refused, not 1");
  SCHECK(!parse_set("panels", "0", op, kFavMax), "panels 0 is refused");
  SCHECK(!parse_set("panels", "two", op, kFavMax), "panels text is refused");
  SCHECK(!parse_set("panels", "99999999999", op, kFavMax), "panels past int is refused");
  SCHECK(parse_set("nightlevel", "40", op, kFavMax) && op.value == 40, "nightlevel 40");
  SCHECK(parse_set("nightlevel", "0", op, kFavMax) && op.value == 1, "nightlevel 0 is held at 1");
  SCHECK(parse_set("nightlevel", "999", op, kFavMax) && op.value == 255, "nightlevel 999 is held at 255");
  SCHECK(!parse_set("nightlevel", "dim", op, kFavMax), "nightlevel text is refused");
  SCHECK(!parse_set("nightlevel", "99999999999", op, kFavMax), "nightlevel past int is refused");
  SCHECK(parse_set("tz", "America/Chicago", op, kFavMax) && op.value == 1, "tz IANA");
  SCHECK(!parse_set("tz", "-1", op, kFavMax), "tz -1");
  SCHECK(parse_set("down", "1", op, kFavMax) && op.on, "down 1");
  SCHECK(parse_set("down", "on", op, kFavMax) && !op.on, "down on is off");
  SCHECK(parse_set("countdown", "0", op, kFavMax) && op.kind == SetKind::COUNTDOWN && !op.on, "countdown 0");
  SCHECK(parse_set("top25", "0", op, kFavMax) && op.kind == SetKind::TOP25 && !op.on, "top25 0");
  SCHECK(parse_set("gameleaders", "0", op, kFavMax) && op.kind == SetKind::GAMELEADERS && !op.on, "gameleaders 0");
  SCHECK(parse_set("cards", "next:0,clock:1,standings:1", op, kFavMax) && op.kind == SetKind::CARDS &&
             op.mask == (card_bit(Card::NEXT) | card_bit(Card::CLOCK)) && op.value == card_bit(Card::CLOCK) &&
             op.refused.size() == 1 && op.refused[0] == "standings:1",
         "cards: two known, one left out");
  SCHECK(!parse_set("cards", "standings:1", op, kFavMax), "cards naming none it has");
  SCHECK(!parse_set("cards", "", op, kFavMax), "cards empty");
  SCHECK(!parse_set("cards", "next", op, kFavMax), "cards with no value");
  SCHECK(parse_set("cdname", "  Christmas \n", op, kFavMax) && op.kind == SetKind::CD_NAME && op.text == "Christmas",
         "cdname trims");
  SCHECK(parse_set("cddate", "2026-12-25", op, kFavMax) && op.kind == SetKind::CD_DATE && op.ymd == 20261225,
         "cddate");
  SCHECK(parse_set("cddate", "none", op, kFavMax) && op.ymd == 0, "cddate none clears");
  SCHECK(!parse_set("cddate", "12/25/2026", op, kFavMax), "cddate in another format");
  SCHECK(!parse_set("cddate", "2027-02-29", op, kFavMax), "cddate on a day that doesn't exist");
  SCHECK(parse_set("msg", "Happy birthday", op, kFavMax) && op.kind == SetKind::MSG && op.text == "Happy birthday",
         "msg");
  SCHECK(parse_set("msg", std::string(300, 'x'), op, kFavMax) && op.text.size() == kMsgTextMax, "msg is capped");
  SCHECK(parse_set("msg", "Caf\xE9 \xC3\xA9t\xC3", op, kFavMax) && op.text == "Caf \xC3\xA9t",
         "bytes that aren't UTF-8 are left out of a message");
  SCHECK(parse_set("addr", " Den.local", op, kFavMax) && op.kind == SetKind::ADDR && op.text == "den", "addr");
  SCHECK(parse_set("addr", "", op, kFavMax) && op.text.empty(), "an empty addr clears it");
  SCHECK(!parse_set("addr", "den tv", op, kFavMax) && !parse_set("addr", "gameday-2f6a70", op, kFavMax),
         "an address the panel can't have is refused");
  SCHECK(parse_set("nick", "Garage", op, kFavMax) && op.kind == SetKind::NICK && op.text == "Garage", "nick");
  SCHECK(parse_set("nick", std::string(100, 'x'), op, kFavMax) && op.text.size() == kNickMax, "nick is capped");
  SCHECK(parse_set("nick", "a\nb", op, kFavMax) && op.text == "a b", "nick is one line");
  SCHECK(parse_set("nick", "Caf\xE9 \xC3\xA9t\xC3", op, kFavMax) && op.text == "Caf \xC3\xA9t",
         "bytes that aren't UTF-8 are left out of a nickname");
  SCHECK(utf8_only("A\xE0\x81\x81" "B\xED\xA0\x80" "C\xF4\x90\x80\x80" "D\xC1\xBF" "E") == "ABCDE",
         "overlong forms, surrogates and code points past U+10FFFF are left out");
  SCHECK(utf8_only("\xC3\xA9\xE2\x80\x99\xF0\x9F\x8F\x88") == "\xC3\xA9\xE2\x80\x99\xF0\x9F\x8F\x88",
         "valid two, three and four byte characters stay");
  SCHECK(parse_set("msgurl", "https://example.com/names.txt", op, kFavMax) && op.kind == SetKind::MSGURL, "msgurl");
  SCHECK(!parse_set("msgurl", "ftp://example.com/names.txt", op, kFavMax), "msgurl ftp");
  SCHECK(!parse_set("msgurl", "https://exa mple.com", op, kFavMax), "msgurl with a space");
  SCHECK(!parse_set("msgurl", "https://" + std::string(kMsgUrlMax, 'a'), op, kFavMax), "msgurl too long");
  SCHECK(parse_set("msgevery", "0", op, kFavMax) && op.value == 0, "msgevery 0 holds the board");
  SCHECK(parse_set("msgevery", "99", op, kFavMax) && op.value == kMsgEveryMax, "msgevery 99");
  SCHECK(!parse_set("msgevery", "abc", op, kFavMax), "msgevery text is refused, not 0");
  SCHECK(!parse_set("msgevery", "-1", op, kFavMax), "msgevery -1");
  SCHECK(parse_set("wake", "1", op, kFavMax) && op.kind == SetKind::WAKE && op.on, "wake 1");
  SCHECK(parse_set("wakelead", "30", op, kFavMax) && op.kind == SetKind::WAKE_LEAD && op.value == 30, "wakelead 30");
  SCHECK(parse_set("wakelead", "1", op, kFavMax) && op.value == kWakeLeadMin, "wakelead is clamped up");
  SCHECK(parse_set("wakelead", "900", op, kFavMax) && op.value == kWakeLeadMax, "wakelead is clamped down");
  SCHECK(!parse_set("wakelead", "15m", op, kFavMax), "wakelead takes a whole number");
  SCHECK(parse_set("after", "clock", op, kFavMax) && op.kind == SetKind::AFTER && op.value == (int) After::CLOCK,
         "after clock");
  SCHECK(parse_set("after", "off", op, kFavMax) && op.value == (int) After::OFF, "after off");
  SCHECK(parse_set("after", "scoreboard", op, kFavMax) && op.value == (int) After::SCOREBOARD, "after scoreboard");
  SCHECK(parse_set("after", "effects", op, kFavMax) && op.value == (int) After::EFFECTS, "after effects");
  SCHECK(!parse_set("after", "fx", op, kFavMax), "after takes the word effects, not fx");
  SCHECK(parse_set("records", "never", op, kFavMax) && op.kind == SetKind::RECORDS &&
             op.value == (int) RecordsLive::NEVER,
         "records never");
  SCHECK(parse_set("records", "always", op, kFavMax) && op.value == (int) RecordsLive::ALWAYS, "records always");
  SCHECK(parse_set("records", "breaks", op, kFavMax) && op.value == (int) RecordsLive::BREAKS, "records breaks");
  SCHECK(!parse_set("records", "1", op, kFavMax), "records takes a word, not a number");
  SCHECK(!parse_set("records", "", op, kFavMax), "records refuses an empty value");
  SCHECK(parse_set("teamup", "split", op, kFavMax) && op.kind == SetKind::TEAM_UP && op.value == (int) TeamUp::SPLIT,
         "teamup split");
  SCHECK(parse_set("teamup", "same", op, kFavMax) && op.value == (int) TeamUp::SAME, "teamup same");
  SCHECK(parse_set("teamup", "off", op, kFavMax) && op.value == (int) TeamUp::OFF, "teamup off");
  SCHECK(!parse_set("teamup", "1", op, kFavMax) && !parse_set("teamup", "", op, kFavMax), "teamup takes its words");
  SCHECK(parse_set("teamword", "", op, kFavMax) && op.kind == SetKind::TEAM_WORD && op.text.empty(),
         "an empty team word clears it");
  SCHECK(parse_set("teamword", "back bar", op, kFavMax) && op.text == "back bar", "a team word can have a space");
  SCHECK(parse_set("teamword", std::string(32, 'a'), op, kFavMax), "a team word of 32 bytes");
  SCHECK(!parse_set("teamword", std::string(33, 'a'), op, kFavMax), "a team word past 32 bytes is refused");
  SCHECK(!parse_set("teamword", "a\nb", op, kFavMax), "a team word with a line break is refused");
  SCHECK(parse_set("teamask", "0", op, kFavMax) && op.kind == SetKind::TEAM_ASK && !op.on, "teamask 0");
  SCHECK(parse_set("teamask", "1", op, kFavMax) && op.on, "teamask 1");
  SCHECK(!parse_set("teamask", "", op, kFavMax) && !parse_set("teamask", "no", op, kFavMax), "teamask is 0 or 1");
  SCHECK(set_key_once("teamask"), "teamask is no setting to back up");
  SCHECK(parse_set("big", "scores", op, kFavMax) && op.kind == SetKind::BIG && op.value == 1, "big scores");
  SCHECK(parse_set("big", "game", op, kFavMax) && op.value == 0, "big game");
  SCHECK(!parse_set("big", "", op, kFavMax), "big refuses an empty value");
  SCHECK(!parse_set("big", "games", op, kFavMax), "big refuses a longer word");
  SCHECK(!parse_set("big", "gam", op, kFavMax), "big refuses a cut-off word");
  SCHECK(!parse_set("big", "1", op, kFavMax), "big takes a word, not a number");
  SCHECK(parse_set("serpentine", "1", op, kFavMax) && op.kind == SetKind::SERPENTINE && op.on, "serpentine on");
  SCHECK(parse_set("serpentine", "0", op, kFavMax) && op.kind == SetKind::SERPENTINE && !op.on, "serpentine off");
  // One big game needs a screen bigger than the card: two rows of two, or four in a row.
  SCHECK(panel_shape::big_game(2, 2, panel_shape::kBigGame), "two rows of two show one big game");
  SCHECK(panel_shape::big_game(4, 1, panel_shape::kBigGame), "four in a row show one big game");
  SCHECK(!panel_shape::big_game(2, 1, panel_shape::kBigGame), "two in a row have no room for one big game");
  SCHECK(!panel_shape::big_game(1, 1, panel_shape::kBigGame), "one module has no room for one big game");
  SCHECK(!panel_shape::big_game(2, 2, panel_shape::kBigScores), "scores keeps the card on two rows");
  SCHECK(!panel_shape::big_game(4, 1, panel_shape::kBigScores), "scores keeps the card on four in a row");

  // The F1 page's settings
  SCHECK(parse_set("f1scenes", "battle,track", op, kFavMax) && op.kind == SetKind::F1_SCENES && op.mask == 0x05,
         "f1scenes in any order");
  SCHECK(parse_set("f1scenes", "track,ribbon,battle,driver", op, kFavMax) && op.mask == 0x0F, "f1scenes the first four");
  SCHECK(parse_set("f1scenes", "fly,track,ribbon,battle,driver", op, kFavMax) && op.mask == 0x1F, "f1scenes all five");
  SCHECK(!parse_set("f1scenes", "", op, kFavMax), "f1scenes needs at least one scene");
  SCHECK(!parse_set("f1scenes", "track,track", op, kFavMax), "f1scenes refuses a repeat");
  SCHECK(!parse_set("f1scenes", "track,", op, kFavMax), "f1scenes refuses a missing word");
  SCHECK(!parse_set("f1scenes", "track,map", op, kFavMax), "f1scenes refuses an unknown scene");
  SCHECK(parse_set("f1moments", "0", op, kFavMax) && op.kind == SetKind::F1_MOMENTS && !op.on, "f1moments 0");
  SCHECK(parse_set("f1look", "2", op, kFavMax) && op.kind == SetKind::F1_LOOK && op.value == 2, "f1look 2 the tower");
  SCHECK(!parse_set("f1look", "3", op, kFavMax), "f1look past the last is refused");
  SCHECK(!parse_set("f1look", "tower", op, kFavMax), "f1look takes no name");
  SCHECK(parse_set("f1driver", "nor", op, kFavMax) && op.kind == SetKind::F1_DRIVER && op.text == "NOR",
         "f1driver reads lower case as upper");
  SCHECK(parse_set("f1driver", "", op, kFavMax) && op.text.empty(), "f1driver empty follows nobody");
  SCHECK(!parse_set("f1driver", "NORR", op, kFavMax), "f1driver is two or three letters");
  SCHECK(!parse_set("f1driver", "N0R", op, kFavMax), "f1driver is letters only");

  // The golf page's scenes
  SCHECK(parse_set("golfscenes", "golfer,board", op, kFavMax) && op.kind == SetKind::GOLF_SCENES && op.mask == 0x03,
         "golfscenes in any order");
  SCHECK(parse_set("golfscenes", "golfer", op, kFavMax) && op.mask == 0x02, "golfscenes your golfer alone");
  SCHECK(!parse_set("golfscenes", "", op, kFavMax), "golfscenes needs at least one scene");
  SCHECK(!parse_set("golfscenes", "board,board", op, kFavMax), "golfscenes refuses a repeat");
  SCHECK(!parse_set("golfscenes", "board,map", op, kFavMax), "golfscenes refuses an unknown scene");
  SCHECK(parse_set("golfscenes", "course,board", op, kFavMax) && op.mask == 0x05, "golfscenes the course map");
  SCHECK(parse_set("golfscenes", "holecam", op, kFavMax) && op.mask == 0x08, "golfscenes the hole cam alone");
  SCHECK(parse_set("golflook", "2", op, kFavMax) && op.kind == SetKind::GOLF_LOOK && op.value == 2, "golflook 2 Broadcast");
  SCHECK(parse_set("golflook", "0", op, kFavMax) && op.value == 0, "golflook 0 not picked");
  SCHECK(!parse_set("golflook", "3", op, kFavMax), "golflook past the last is refused");
  SCHECK(!parse_set("golflook", "spotlight", op, kFavMax), "golflook takes no name");
  SCHECK(parse_set("golfmoments", "0", op, kFavMax) && op.kind == SetKind::GOLF_MOMENTS && !op.on, "golfmoments 0");

  // What the UFC page follows
  SCHECK(parse_set("ufccards", "maincard", op, kFavMax) && op.kind == SetKind::UFC_CARDS && op.value == 1,
         "ufccards maincard");
  SCHECK(parse_set("ufccards", "off", op, kFavMax) && op.value == 3, "ufccards off");
  SCHECK(!parse_set("ufccards", "", op, kFavMax), "ufccards refuses an empty value");
  SCHECK(!parse_set("ufccards", "1", op, kFavMax), "ufccards takes a word, not a number");
  SCHECK(parse_set("ufcfighters", "", op, kFavMax) && op.kind == SetKind::UFC_FIGHTERS && op.text.empty(),
         "ufcfighters empty follows nobody");
  SCHECK(!parse_set("ufcfighters", "4285679", op, kFavMax), "ufcfighters needs the name with the id");

  // Every key handle_set_ forwards decodes to something.
  for (const char *key : kSetKeys) {
    bool known = parse_set(key, "1", op, kFavMax) || parse_set(key, "nfl:6", op, kFavMax) ||
                 parse_set(key, "", op, kFavMax) || parse_set(key, "07:00", op, kFavMax) ||
                 parse_set(key, "none", op, kFavMax) || parse_set(key, "next:1", op, kFavMax) ||
                 parse_set(key, "clock", op, kFavMax) || parse_set(key, "golf:", op, kFavMax) ||
                 parse_set(key, "track", op, kFavMax) || parse_set(key, "board", op, kFavMax) ||
                 parse_set(key, "breaks", op, kFavMax) || parse_set(key, "game", op, kFavMax) ||
                 parse_set(key, "fav", op, kFavMax) || parse_set(key, "maincard", op, kFavMax) ||
                 parse_set(key, "split", op, kFavMax) || parse_set(key, "3", op, kFavMax);
    SCHECK(known, "kSetKeys has %s but parse_set refuses every value", key);
  }
}

// leaderboards: a save names one sport, a backup every sport (leaderboards.h).
void test_leaderboards() {
  const uint32_t pga = league_bit32(League::PGA), lpga = league_bit32(League::LPGA), eur = league_bit32(League::EUR);
  LeaderboardsText t;
  SCHECK(parse_leaderboards("golf:eur,pga", t) && t.on == (pga | eur) && t.named == (pga | lpga | eur) && t.skipped.empty(),
         "one sport's leagues");
  SCHECK(boards_text(leaderboards_apply(lpga, t)) == "golf:pga,eur", "a save replaces golf, in kLeagues order");
  SCHECK(parse_leaderboards("golf:", t) && t.on == 0 && leaderboards_apply(pga | lpga, t) == 0, "golf: turns golf off");
  SCHECK(parse_leaderboards("golf:pga,nfl,f1", t) && t.on == pga && t.skipped.size() == 2 && t.skipped[0] == "golf:nfl" &&
             t.skipped[1] == "golf:f1",
         "a league of another sport, or one this firmware lacks, is skipped");
  SCHECK(parse_leaderboards("golf:lpga;racing:f1,nascar", t) && t.on == lpga && t.skipped.size() == 1 &&
             t.skipped[0] == "racing",
         "a backup's sport this firmware lacks is skipped whole");
  SCHECK(!parse_leaderboards("racing:f1", t) && t.named == 0, "only unknown sports changes nothing");
  SCHECK(!parse_leaderboards("football:nfl", t) && t.skipped.size() == 1, "a sport of games has no leaderboards");
  SCHECK(!parse_leaderboards("", t) && !parse_leaderboards("pga,lpga", t), "empty, or golftours' old form");
  SCHECK(parse_leaderboards("golf:pga;golf:eur", t) && t.on == eur, "a sport named twice takes its last part");
  SCHECK(boards_text(0) == "golf:", "every sport written out, even with none on");
  SCHECK(leaderboard_mask_all() == (pga | lpga | eur), "the leaderboard leagues");
  SetOp op;
  SCHECK(parse_set("leaderboards", "golf:pga;racing:", op, kFavMax) && op.kind == SetKind::LEADERBOARDS &&
             (uint32_t) op.value == pga && op.refused.size() == 1,
         "set takes a backup's value and logs the rest");
  SCHECK(!parse_set("leaderboards", "racing:f1", op, kFavMax), "set refuses a value with no sport it has");
}

// A followed golfer's name rides after the id in favs and is kept by league
// and id (fav_names.h).
void test_fav_names() {
  const uint8_t pga = (uint8_t) League::PGA, nfl = (uint8_t) League::NFL;
  SetOp op;
  SCHECK(parse_set("favs", "nfl:6:Cowboys,pga:9478:Scottie Scheffler,pga:46046", op, kFavMax) && op.teams.size() == 3 &&
             op.names.size() == 3,
         "favs with a name parses");
  SCHECK(op.teams[1].league == pga && op.teams[1].id == 9478 && op.names[1] == "Scottie Scheffler",
         "a golfer keeps the name after the id");
  SCHECK(op.names[0].empty() && op.names[2].empty(), "a team's text after the id is ignored; no name is \"\"");
  SCHECK(fav_ref_name("pga:1:  Ludvig \xc3\x85" "berg \xf0\x9f\x98\x80 ") == "Ludvig \xc3\x85" "berg", "a name is trimmed, emoji left out");
  SCHECK(fav_ref_name("pga:1:Christiaan Bezuidenhout Jr.") == "Christiaan Bezuidenhout", "cut to 23 bytes");
  SCHECK(fav_ref_name("pga:1:Christiaan Bezuidenhou\xc3\xb8x") == "Christiaan Bezuidenhou", "never cut inside a character");
  SCHECK(abbr_of("Scottie Scheffler") == "Scheffler" && abbr_of("Davis Love III") == "Love" &&
             abbr_of("Matt Fitzpatrick") == "" && abbr_of("Scheffler") == "",
         "the short form is the surname when it fits");
  SCHECK(abbr_of("") == "" && abbr_of("Jr.") == "" && abbr_of(" Harold  Varner III ") == "Varner" &&
             abbr_of("Ludvig \xc3\x85" "berg") == "\xc3\x85" "berg" && abbr_of("III III") == "",
         "odd names take no short form or the surname");

  FavNames n{};
  std::vector<std::pair<uint8_t, uint32_t>> favs = {{nfl, 6}, {pga, 9478}};
  SCHECK(fav_name_put(n, pga, 9478, "Scottie Scheffler", favs), "a new name is a change");
  SCHECK(!fav_name_put(n, pga, 9478, "Scottie Scheffler", favs), "the same name again writes nothing");
  SCHECK(!fav_name_put(n, pga, 9478, "", favs) && std::string(fav_name_get(&n, pga, 9478)) == "Scottie Scheffler",
         "no name keeps the one kept");
  SCHECK(fav_name_put(n, pga, 9478, "S. Scheffler", favs) && std::string(fav_name_get(&n, pga, 9478)) == "S. Scheffler",
         "a new name replaces it");
  SCHECK(!fav_name_put(n, nfl, 6, "Cowboys", favs) && std::string(fav_name_get(&n, nfl, 6)).empty(), "a team keeps no name");
  SCHECK(std::string(fav_name_get(nullptr, pga, 9478)).empty(), "none kept");
  // An app that sends refs alone: the name stays. Dropped and followed again
  // with no name, the golfer still has it, until another name needs the entry.
  std::vector<std::pair<uint8_t, uint32_t>> dropped = {{(uint8_t) League::NBA, 6}};
  SCHECK(!fav_name_put(n, pga, 9478, "", dropped) && std::string(fav_name_get(&n, pga, 9478)) == "S. Scheffler",
         "a drop forgets nothing");
  // Full: an athlete no longer followed gives up its entry.
  FavNames full{};
  std::vector<std::pair<uint8_t, uint32_t>> all;
  for (uint32_t id = 1; id <= kFavNamesMax; id++) {
    all.emplace_back(pga, id);
    fav_name_put(full, pga, id, "Golfer " + std::to_string(id), all);
  }
  SCHECK(!fav_name_put(full, pga, 999, "Seventeenth", all), "no room while all 16 are followed");
  all[4] = {pga, 999};
  SCHECK(fav_name_put(full, pga, 999, "Seventeenth", all) && std::string(fav_name_get(&full, pga, 999)) == "Seventeenth" &&
             std::string(fav_name_get(&full, pga, 5)).empty() && std::string(fav_name_get(&full, pga, 6)) == "Golfer 6",
         "the unfollowed golfer's entry is reused");
}

void test_live_leagues() {
  std::vector<uint8_t> none;
  SCHECK(keys(live_leagues(0, none)) == keys(no_team_leagues()), "auto, no favorites is every league, as with no team");
  SCHECK(live_every_league(0, 0), "auto with no favorites reads every league");
  SCHECK(!live_every_league(0, 1u << (uint8_t) League::NHL), "auto with a favorite reads its league");
  SCHECK(!live_every_league(1u << (uint8_t) League::MLB, 0), "a picked league reads that league");
  SCHECK(!live_every_league(1u << (uint8_t) League::MLB, 1u << (uint8_t) League::NHL), "a picked league over a favorite");
  // A golf tour's bit names no game league, and neither does one no row has.
  const LeagueMask golf = league_bit(League::PGA), gone = 1ull << 63;
  SCHECK(live_every_league(golf, 0), "a mask of only golf tours reads every league");
  SCHECK(live_every_league(gone, 0), "a mask of only a league this firmware lacks reads every league");
  // live_every_league and live_leagues agree on when the list is every league.
  for (LeagueMask mask : {(LeagueMask) 0, league_bit(League::NBA), golf, gone})
    for (LeagueMask fav : {(LeagueMask) 0, league_bit(League::NHL), golf, gone}) {
      std::vector<uint8_t> favs;
      for (uint8_t b = 0; b < 64; b++)
        if (fav & (1ull << b))
          favs.push_back(b);
      SCHECK(live_every_league(mask, fav) == live_mask_leagues(mask, favs).empty(),
             "every league agrees with the list, mask %llx favorites %llx", (unsigned long long) mask,
             (unsigned long long) fav);
    }
  SCHECK(keys(live_leagues(0, {(uint8_t) League::NHL, (uint8_t) League::NCAA})) == "ncaa,nhl",
         "auto, the favorites' leagues in league order");
  SCHECK(keys(live_leagues(0, {200})) == keys(no_team_leagues()), "auto, an unknown league falls back to every league");
  SCHECK(live_mask_leagues(0, {200}).empty(), "auto, only an unknown league names none");
  SCHECK(keys(live_leagues(0, {200, (uint8_t) League::EPL})) == "epl", "auto, an unknown league skipped");
  LeagueMask mlb_nba = league_bit(League::MLB) | league_bit(League::NBA);
  SCHECK(keys(live_leagues(mlb_nba, {(uint8_t) League::NHL})) == "mlb,nba", "an explicit mask ignores the favorites");
  SCHECK(keys(live_leagues(golf, none)) == keys(no_team_leagues()), "a mask of only golf tours is every league");

  // scan_league_bits names the leagues scan_leagues lists, for every saved
  // mode and every mask.
  for (int mode = 0; mode < kModeCount; mode++)
    for (LeagueMask mask = 0; mask <= 0xFFFF; mask++) {
      LeagueMask listed = 0;
      for (League l : scan_leagues((uint8_t) mode, live_mask_leagues(mask, none)))
        listed |= league_bit(l);
      if (scan_league_bits((uint8_t) mode, mask) != listed) {
        SCHECK(false, "mode %d, mask %04llx: bits %04llx, listed %04llx", mode, (unsigned long long) mask,
               (unsigned long long) scan_league_bits((uint8_t) mode, mask), (unsigned long long) listed);
        break;
      }
    }

  SCHECK(live_mask_from_keys("") == 0, "empty keys");
  SCHECK(live_mask_from_keys("xfl,MLB") == 0, "unknown and upper-case keys");
  SCHECK(live_mask_from_keys("mlb,,mlb") == (1u << (uint8_t) League::MLB), "repeats and empty items");
  SCHECK(live_mask_from_keys("nhl,") == (1u << (uint8_t) League::NHL), "trailing comma");

  // Leaderboard leagues have no games for Live games to follow.
  const uint8_t pga = (uint8_t) League::PGA;
  SCHECK(live_mask_from_keys("pga,lpga,eur") == 0, "live=pga is auto, not a list that scans nothing");
  SCHECK(live_mask_from_keys("pga,nhl") == (1u << (uint8_t) League::NHL), "a golf key beside a league is dropped");
  SCHECK(keys(live_leagues(0, {pga})) == keys(no_team_leagues()), "auto with only a golfer followed reads every league");
  SCHECK(live_every_league(0, league_bit(pga)), "a golfer's tour counts as no favorite's league");
  SCHECK(keys(live_leagues(0, {pga, (uint8_t) League::NBA})) == "nba", "auto skips a golfer's tour");
  SCHECK(!live_every_league(0, league_bit(pga) | league_bit(League::NBA)), "a team beside a golfer reads its league");
  SCHECK(keys(live_leagues(league_bit(pga), none)) == keys(no_team_leagues()),
         "a saved golf-only mask reads every league");
  SCHECK(keys(scan_leagues((uint8_t) Mode::LIVE, live_leagues(0, {pga}))) == keys(no_team_leagues()),
         "Live games following only a golfer scans every game league");
  SCHECK(live_mask_games(league_bit(pga) | league_bit(League::MLB)) == league_bit(League::MLB),
         "a saved mask loses its golf bits");
  RemoteTarget t;
  SCHECK(!remote_parse("league:pga", t), "a remote button can't hold Live games on a golf tour");
}

// What each mode's scan reads is what its finals rotation walks.
void test_scan_leagues() {
  std::vector<League> live = {League::MLB, League::NBA, League::NHL};
  SCHECK(keys(scan_leagues((uint8_t) Mode::LIVE_NFL, live)) == "nfl", "Live NFL");
  SCHECK(keys(scan_leagues((uint8_t) Mode::LIVE_NCAA, live)) == "ncaa", "Live college");
  SCHECK(keys(scan_leagues((uint8_t) Mode::LIVE_ANY, live)) == "nfl,ncaa", "Live anything");
  SCHECK(keys(scan_leagues((uint8_t) Mode::FAVORITES, live)) == "", "Favorites scans none");
  SCHECK(keys(scan_leagues((uint8_t) Mode::LIVE, live)) == "mlb,nba,nhl", "Live games, its own leagues");
  SCHECK(keys(scan_leagues((uint8_t) Mode::LIVE, live_leagues(0, {(uint8_t) League::EPL}))) == "epl",
         "Live games, auto from a favorite's league");
  SCHECK(keys(scan_leagues(kModeCount, live)) == "", "an unknown mode scans none");
}

// A panel in Favorites with none set runs Live games over kNoTeamLeagues.
void test_no_team() {
  // By hand: a league added to kLeagues must not join them.
  std::string want;
  for (const char *key :
       {"nfl", "ncaa", "mlb", "mls", "epl", "nwsl", "nba", "wnba", "mcbb", "wcbb", "nhl", "wcvb", "mchk"})
    if (!switched_off(key))
      want += (want.empty() ? "" : ",") + std::string(key);
  SCHECK(keys(no_team_leagues()) == want, "the no-team leagues, kLeagues order");
  SCHECK(keys(scan_leagues((uint8_t) Mode::LIVE, no_team_leagues())) == keys(no_team_leagues()),
         "the no-team default's scan reads all of them");
  // game_league_slot numbers the game leagues 0 to kGameLeagueCount - 1, once each.
  bool seen[kGameLeagueCount] = {};
  for (const auto &l : kLeagues) {
    size_t s = game_league_slot((uint8_t) l.league);
    if (leaderboard_sport(l.sport)) {
      SCHECK(s == kGameLeagueCount, "%s has no game slot", l.key);
    } else {
      SCHECK(s < kGameLeagueCount && !seen[s], "%s has its own game slot", l.key);
      if (s < kGameLeagueCount)
        seen[s] = true;
    }
  }
  SCHECK(game_league_slot(200) == kGameLeagueCount, "an unknown league has no game slot");
#if !LEAGUE_WCLAX()
  // The highest number handed out ahead of its row (leagues.h).
  SCHECK(league_info(League::WCLAX) == nullptr && (size_t) League::WCLAX >= kLeagueCount,
         "a number with no row is no league and doesn't raise kLeagueCount");
#endif
  SCHECK(keys(scan_leagues((uint8_t) Mode::LIVE, live_leagues(0, {}))) == keys(no_team_leagues()),
         "Live games with nothing picked reads what the no-team default reads");
  const uint8_t favs = (uint8_t) Mode::FAVORITES;
  SCHECK(no_team_default(favs, false), "Favorites with none set");
  SCHECK(!no_team_default(favs, true), "Favorites with one set");
  for (uint8_t m : {(uint8_t) Mode::LIVE_NFL, (uint8_t) Mode::LIVE_NCAA, (uint8_t) Mode::LIVE_ANY, (uint8_t) Mode::LIVE})
    SCHECK(!no_team_default(m, false), "mode %u is a choice", (unsigned) m);
}

// What Live games reads with this list and these favorites.
static LiveReads live_reads(LeagueMask mask, const std::vector<uint8_t> &fav_leagues) {
  LeagueMask favs = 0;
  for (uint8_t l : fav_leagues)
    favs |= league_bit(l);
  return {live_leagues(mask, fav_leagues), live_every_league(mask, favs)};
}

// A change to Live games' leagues restarts the scan only when it changes what
// the scan reads.
void test_live_scan_changed() {
  const uint8_t live = (uint8_t) Mode::LIVE;
  const uint8_t nfl = (uint8_t) League::NFL;
  std::vector<uint8_t> none;
  uint16_t ncaa = (uint16_t) (1u << (uint8_t) League::NCAA);
  uint16_t nfl_only = (uint16_t) (1u << nfl);
  // No favorites, list on auto (every league), then set to college only.
  SCHECK(live_scan_changed(live, live_reads(0, none), live_reads(ncaa, none)), "auto every league to college");
  SCHECK(live_scan_changed(live, live_reads(0, none), live_reads(nfl_only, none)),
         "auto every league to an explicit NFL");
  // An NFL favorite, list on auto (NFL), then set to NFL by hand.
  SCHECK(!live_scan_changed(live, live_reads(0, {nfl}), live_reads(nfl_only, none)),
         "auto NFL to an explicit NFL reads the same league");
  // A new panel tapped over to Live games reads what it was reading.
  SCHECK(!live_scan_changed(live, LiveReads{no_team_leagues(), true}, live_reads(0, none)),
         "no team picked to Live games with nothing picked");
  SCHECK(!live_scan_changed(live, live_reads(ncaa, none), live_reads(ncaa, none)), "same list");
  // On auto a new favorite in another league adds that league.
  SCHECK(live_scan_changed(live, live_reads(0, {nfl}), live_reads(0, {nfl, (uint8_t) League::NHL})),
         "auto, a favorite added in a new league");
  SCHECK(!live_scan_changed(live, live_reads(0, {nfl}), live_reads(0, {nfl, nfl})),
         "auto, a favorite added in a league already followed");
  SCHECK(!live_scan_changed(live, live_reads(ncaa, none), live_reads(ncaa, {(uint8_t) League::NHL})),
         "an explicit list ignores a new favorite");
  // The leagues automatic reads with no favorites, picked by hand: the same
  // list, but college basketball goes from the Top 25 to all of Division I.
  const LeagueMask by_hand = live_mask_from_keys("nfl,ncaa,mlb,mls,epl,nwsl,nba,wnba,mcbb,wcbb,nhl,wcvb,mchk");
  SCHECK(live_leagues(by_hand, none) == live_leagues(0, none), "picked by hand, the same leagues as automatic");
  SCHECK(live_scan_changed(live, live_reads(by_hand, none), live_reads(0, none)), "back to automatic, the Top 25");
  SCHECK(live_scan_changed(live, live_reads(0, none), live_reads(by_hand, none)), "picked by hand, all of Division I");
  // With favorites automatic reads all of Division I too.
  SCHECK(!live_scan_changed(live, live_reads(league_bit(League::MCBB), none), live_reads(0, {(uint8_t) League::MCBB})),
         "back to automatic with a college basketball favorite reads the same games");
  // Either list is the same read when no college basketball is in it.
  SCHECK(!live_scan_changed(live, LiveReads{{League::NFL}, true}, LiveReads{{League::NFL}, false}),
         "no college basketball, no other list");
  // Modes that don't read the list never restart for it.
  for (uint8_t m : {(uint8_t) Mode::LIVE_NFL, (uint8_t) Mode::LIVE_NCAA, (uint8_t) Mode::LIVE_ANY,
                    (uint8_t) Mode::FAVORITES})
    SCHECK(!live_scan_changed(m, live_reads(0, none), live_reads(ncaa, none)) &&
               !live_scan_changed(m, live_reads(by_hand, none), live_reads(0, none)),
           "mode %u ignores Live games' list", (unsigned) m);
}

// Playlists (playlists.h): parsing a set request's lists, and the masks that
// keep them over the favorites list.
void test_playlists() {
  std::vector<ListDef> l = parse_lists("Football=nfl:6,ncaa:251;Hoops=nba:6", kFavMax);
  SCHECK(l.size() == 2 && l[0].name == "Football" && l[0].teams.size() == 2 && l[1].name == "Hoops" &&
             l[1].teams.size() == 1,
         "two playlists in order");
  SCHECK(parse_lists("", kFavMax).empty(), "\"\" clears them");
  l = parse_lists("=nfl:6;  ;Dallas=nfl:6,nfl:6,nfl:99999,bogus", kFavMax);
  SCHECK(l.size() == 1 && l[0].name == "Dallas" && l[0].teams.size() == 1, "no name drops it; repeats, unknown teams go");
  l = parse_lists("Empty", kFavMax);
  SCHECK(l.size() == 1 && l[0].teams.empty(), "a playlist with no teams is kept");
  std::string many;
  for (int i = 0; i < kListMax + 3; i++)
    many += "P" + std::to_string(i) + "=nfl:6;";
  SCHECK(parse_lists(many, kFavMax).size() == (size_t) kListMax, "at most kListMax playlists");
  SCHECK(parse_lists("A=nfl:1,nfl:2,nfl:3", 2)[0].teams.size() == 2, "no more teams than favorites");
  // Home Assistant's select plays the row of a name the owner also gave a
  // playlist, so that playlist is listed under another one.
  const uint8_t hockey = 1u << (uint8_t) Sport::HOCKEY, bowls = 1;
  SCHECK(list_option_name("All favorites", 0, 0) == "All favorites playlist", "a playlist named like the first row");
  SCHECK(list_option_name("All hockey", hockey, 0) == "All hockey playlist", "one named like a sport's row");
  SCHECK(list_option_name("Bowl season", 0, bowls) == "Bowl season playlist", "one named like a tournament's");
  SCHECK(list_option_name("All football", hockey, 0) == "All football" &&
             list_option_name("Bowl season", 0xFF, 0) == "Bowl season" &&
             list_option_name("NFL playoffs", 0, bowls) == "NFL playoffs",
         "its own name while that row isn't on offer");
  SCHECK(list_option_name("Sundays", 0xFF, 0xFF) == "Sundays" &&
             list_option_name("all favorites", 0xFF, 0xFF) == "all favorites" &&
             list_option_name("Bowl", 0xFF, 0xFF) == "Bowl",
         "any other name as it is");
  SCHECK(list_is_option("Bowl season", "Bowl season playlist") && list_is_option("Bowl season", "Bowl season"),
         "picked by either name");
  SCHECK(!list_is_option("Sunday", "Sunday playlist") && list_is_option("Sunday playlist", "Sunday playlist"),
         "another playlist's own name isn't this one's");
  for (const char *n : kSportRowNames)
    SCHECK(list_option_name(n, 0xFF, 0).size() > kListNameMax, "%s: no playlist can have that name", n);
  for (const auto &t : kTourneys)
    SCHECK(list_option_name(t.name, 0, 0xFF).size() > kListNameMax, "%s: no playlist can have that name", t.name);
  SCHECK(parse_lists("All favorites=nfl:6", kFavMax).size() == 1, "and the playlist itself is kept");
  // WizMote MAC Address (remote_mac.h).
  SCHECK(remote_mac("a8:bb:50:01:02:0f") == "a8:bb:50:01:02:0f", "an address as the panel writes it");
  SCHECK(remote_mac("A8-BB-50-01-02-0F") == "a8:bb:50:01:02:0f", "dashes and capitals");
  SCHECK(remote_mac("00:00:00:00:00:00") == "00:00:00:00:00:00", "all zeros, which unpairs");
  SCHECK(remote_mac("a8:bb:50:01:02:0g").empty() && remote_mac("a8bb.5001.020f...").empty() &&
             remote_mac("a8:bb:50:01:02").empty() && remote_mac("a8:bb:50:01:02:0f0").empty() &&
             remote_mac("not a mac address").empty() && remote_mac("").empty(),
         "anything else isn't one");
  SCHECK(remote_mac_after("not a mac address", "a8:bb:50:01:02:0f") == "a8:bb:50:01:02:0f", "a typo keeps the remote");
  SCHECK(remote_mac_after("not a mac address", "") == "00:00:00:00:00:00", "with none paired, none");
  SCHECK(remote_mac_after("A8-BB-50-01-02-10", "a8:bb:50:01:02:0f") == "a8:bb:50:01:02:10", "a new one takes over");
  SCHECK(list_name_clean("  Sunday   Football Crew  ") == "Sunday Football", "cut to 16 bytes, spaces squeezed");
  SCHECK(list_name_clean("a\tb\x01" "c") == "a bc", "tabs to spaces, control characters out");
  SCHECK(list_name_clean("ÉÉÉÉÉÉÉÉÉ").size() == 16, "cut at a character boundary");
  SCHECK(list_renamed({"A", "B"}, {"A", "C"}, "B") == "C", "a rename in place carries the name");
  SCHECK(list_renamed({"A", "B"}, {"A", "C"}, "A").empty(), "a kept playlist is not renamed");
  SCHECK(list_renamed({"A", "B"}, {"B", "A"}, "A").empty(), "a move is not a rename");
  SCHECK(list_renamed({"A", "B"}, {"A"}, "B").empty(), "a removed playlist is gone, not renamed");
  SCHECK(list_renamed({"A", "B"}, {"A", "B", "C"}, "B").empty(), "an added one renames nothing");
  SCHECK(list_renamed({"A", "B"}, {"B", "C"}, "A").empty(), "a name taken from another playlist is not a rename");
  // A playlist that says what it was called ('@was:', ListName's second name)
  const ListName fresh("D", ""), c_now_d("D", "C");
  SCHECK(list_renamed({"A", "B", "C"}, {"A", "B", fresh}, "C").empty(), "a new playlist in a removed one's place");
  SCHECK(list_place_after({"A", "B", "C"}, {"A", "B", fresh}, 3) == 0, "its schedule doesn't move to the new one");
  SCHECK(list_renamed({"A", "B", "C"}, {"A", "B", c_now_d}, "C") == "D", "a rename that says so");
  SCHECK(list_renamed({"A", "B", "C"}, {c_now_d, "A"}, "C") == "D", "moved, with another one removed");
  SCHECK(list_place_after({"A", "B", "C"}, {c_now_d, "A"}, 3) == 1, "its schedule goes with it");
  SCHECK(list_renamed({"A", "B", "C"}, {c_now_d, "A"}, "B").empty(), "the removed one is gone");
  SCHECK(list_renamed({"B", "C"}, {c_now_d, "A"}, "B").empty(), "in B's place, but it says it was C");
  SCHECK(list_renamed({"A", "C"}, {"A", "C", c_now_d}, "C").empty(), "still there under its own name");
  SCHECK(list_renamed({"A", "C"}, {"A", ListName("E", "D")}, "C") == "E", "the rename to D before it never arrived");
  SCHECK(list_renamed({"A", "C"}, {"A", ListName("E", "E")}, "C").empty(), "it says its name didn't change");
  // Off the end of the text, a comma in the name and all
  std::vector<ListDef> said = parse_lists("Late=nfl:6,@d:0,@was:Sun, nfl:21;New=@was:;Old=nfl:6;Bad=nfl:6@was:X", 16);
  SCHECK(said.size() == 4 && said[0].posted.told && said[0].posted.was == "Sun, nfl:21" && said[0].teams.size() == 1 &&
             said[0].opt.days == 1,
         "@was: takes the rest of the playlist's text");
  SCHECK(said[1].posted.told && said[1].posted.was.empty() && !said[2].posted.told && !said[3].posted.told,
         "new, not said, and not a token of its own");
  // What a schedule put on, and what it goes back to
  SCHECK(list_place_after({"A", "B"}, {"A", "C"}, 2) == 2, "a renamed playlist keeps its place");
  SCHECK(list_place_after({"A", "B"}, {"C", "B"}, 1) == 1, "the first one renamed");
  SCHECK(list_place_after({"A", "B"}, {"A", "C"}, 1) == 1, "another one renamed");
  SCHECK(list_place_after({"A", "B"}, {"B", "A"}, 2) == 1, "a moved one is found by its name");
  SCHECK(list_place_after({"A", "B"}, {"A"}, 2) == 0, "a deleted one is gone");
  SCHECK(list_place_after({"A", "B", "C"}, {"B", "C"}, 3) == 2, "one before it deleted");
  SCHECK(list_place_after({"A", "B"}, {"A", "B"}, 0) == 0 && list_place_after({"A"}, {"A"}, 2) == 0 &&
             list_place_after({"A"}, {"A"}, -1) == 0 && list_place_after({}, {}, 1) == 0,
         "none, and numbers that aren't a playlist");
  // Posting the playlists again: an edit of the one playing, or a pick
  SCHECK(!lists_pick({"A", "B"}, {"A", "B"}, 1, -1), "its teams or sports changed");
  SCHECK(!lists_pick({"A", "B", "C"}, {"A", "B", c_now_d}, 3, 3), "renamed, with list= naming it again");
  SCHECK(!lists_pick({"A", "B", "C"}, {"A", "B", c_now_d}, 3, -1), "renamed, with no list=");
  SCHECK(!lists_pick({"A", "B"}, {"A", "C"}, 2, -1), "renamed by an app that doesn't say so, with no list=");
  SCHECK(!lists_pick({"A", "B"}, {"B", "A"}, 1, 2), "moved, with list= following it");
  SCHECK(!lists_pick({"A", "B"}, {"B"}, 1, -1) && !lists_pick({"A", "B"}, {"B"}, 1, 0), "deleted while it played");
  SCHECK(!lists_pick({"A"}, {"A", "B"}, 0, 0) && !lists_pick({"A"}, {"A", "B"}, 0, -1), "every favorite goes on playing");
  SCHECK(!lists_pick({"A", "B"}, {"A"}, 1, 2), "list= names no playlist, so A goes on playing");
  SCHECK(!lists_pick({"A"}, {"A"}, -1, -1), "a sport row goes on playing");
  SCHECK(lists_pick({"A", "B"}, {"A", "B"}, 1, 2), "list= names another one");
  SCHECK(lists_pick({"A", "B"}, {"A", "B"}, 1, 0), "list=0 picks every favorite");
  SCHECK(lists_pick({"A"}, {"A"}, 0, 1), "every favorite played, and list= starts one");
  SCHECK(lists_pick({"A"}, {"A"}, -1, 0) && lists_pick({"A"}, {"A"}, -1, 1), "from a sport row to list=");
  SCHECK(lists_pick({"A"}, {"B"}, 1, 1, true), "a backup's playlist in the same place is another one");
  SCHECK(list_name_clean("Hoops\xff\xc3") == "Hoops", "bytes that aren't UTF-8 go");

  std::vector<TeamRef> favs = {{(uint8_t) League::NFL, 6}, {(uint8_t) League::NBA, 6}, {(uint8_t) League::NHL, 25}};
  SCHECK(list_mask({{(uint8_t) League::NHL, 25}, {(uint8_t) League::NFL, 6}}, favs) == 0b101, "mask by favorite");
  SCHECK(list_mask({{(uint8_t) League::MLB, 15}}, favs) == 0, "a team that isn't a favorite has no bit");
  std::vector<TeamRef> moved = {{(uint8_t) League::NHL, 25}, {(uint8_t) League::NFL, 6}};
  SCHECK(remap_mask(0b011, favs, moved) == 0b10, "reordered: Dallas moves, the Mavericks left");
  SCHECK(remap_mask(0b001, favs, favs) == 0b001, "unchanged list, same mask");
  SCHECK(list_has(0, false, 7) && list_has(0, true, 7), "no playlist, or an empty one: every favorite");
  SCHECK(list_has(0b10, true, 1) && !list_has(0b10, true, 0), "a playlist: its own favorites");

  // Sport rows.
  SCHECK(sport_row_from_key("football") == 1 && sport_row_from_key("soccer") == 5 && sport_row_from_key("volleyball") == 6 && sport_row_from_key("") == 0 &&
             sport_row_from_key("Football") == 0 && sport_row_from_key("racing") == 0,
         "sport keys to rows");
  SCHECK(sport_bit((uint8_t) League::NCAA) == sport_bit((uint8_t) League::NFL) &&
             sport_bit((uint8_t) League::MCBB) == 1u << (uint8_t) Sport::BASKETBALL && sport_bit(200) == 0,
         "a bit per sport, none for an unknown league");
  SCHECK(sport_bit((uint8_t) League::PGA) == 0 && sport_bit((uint8_t) League::EUR) == 0, "no sport row for a golfer");
  LeagueMask lgs = 0;
  SCHECK(list_league_token("@lg:pga", lgs) && lgs == 0 && list_league_token("@lg:nfl", lgs) &&
             lgs == league_bit(League::NFL) && (game_leagues(~0ull) & (0x7ull << (uint8_t) League::PGA)) == 0,
         "a playlist takes no golf tour");
  uint8_t football = sport_bit((uint8_t) League::NFL), hoops = sport_bit((uint8_t) League::NBA);
  SCHECK(sport_rows(0) == 0 && sport_rows(football) == 0, "one sport or none: no rows");
  SCHECK(sport_rows(football | hoops) == (football | hoops), "two sports: a row each");
  SCHECK(sport_row_has(football | hoops, 1) && sport_row_has(football | hoops, 3) &&
             !sport_row_has(football | hoops, 2) && !sport_row_has(0xff, 0) && sport_row_has(0xff, 7) &&
             !sport_row_has(0xff, kSportCount + 1),
         "rows by number");
  for (int s = 0; s < kSportCount; s++)
    SCHECK(std::string(kSportRowNames[s]).size() <= kListNameMax, "%s is longer than a playlist name", kSportRowNames[s]);
}

// A playlist's color and icon (playlists.h): their tokens in the lists=
// text, both ways, and the panel's color for each.
void test_list_marks() {
  std::vector<ListDef> l =
      parse_lists("Sundays=nfl:6,@c:blue,@i:star,@d:0;Hoops=nba:6,@i:heart;Red=@c:red;Plain=nba:6", kFavMax);
  SCHECK(l.size() == 4 && l[0].teams.size() == 1 && l[0].opt.days == 1, "marks sit beside teams and options");
  SCHECK(list_color(l[0].mark) == 6 && list_icon(l[0].mark) == 1, "blue and star read: %02x", l[0].mark);
  SCHECK(std::string(list_color_key(l[0].mark)) == "blue" && std::string(list_icon_key(l[0].mark)) == "star",
         "keys back");
  SCHECK(list_color(l[1].mark) == 0 && std::string(list_icon_key(l[1].mark)) == "heart", "an icon alone");
  SCHECK(std::string(list_color_key(l[2].mark)) == "red" && list_icon(l[2].mark) == 0, "a color alone");
  SCHECK(l[3].mark == 0 && list_mark_text(0).empty(), "no tokens, no mark");
  SCHECK(list_mark_text(l[0].mark) == ",@c:blue,@i:star", "tokens back: %s", list_mark_text(l[0].mark).c_str());
  SCHECK(list_rgb(l[0].mark) == 0x3070FF && list_rgb(l[1].mark) == 0xFFFFFF, "blue, else white");
  l = parse_lists("A=@c:plaid,@i:unicorn;B=@c:red,@c:green;C=@c:red,@c:", kFavMax);
  SCHECK(l[0].mark == 0 && l[0].opt == ListOpt{}, "a color or icon it doesn't know is none, not an option");
  SCHECK(std::string(list_color_key(l[1].mark)) == "green", "the last color wins");
  SCHECK(l[2].mark == 0, "an empty color clears it");
  // Every key is lower case and unique, so the tokens read back.
  for (int i = 0; i < kListColorCount; i++) {
    uint8_t m = 0;
    SCHECK(list_mark_token(std::string("@c:") + kListColors[i].key, m) && list_color(m) == i + 1, "color %d",
           i);
  }
  for (int i = 0; i < kListIconCount; i++) {
    uint8_t m = 0;
    SCHECK(list_mark_token(std::string("@i:") + kListIcons[i].key, m) && list_icon(m) == i + 1, "icon %d", i);
    bool any = false;
    for (uint16_t r : kListIcons[i].rows)
      any = any || r != 0;
    SCHECK(any && (kListIcons[i].rows[0] >> 11) == 0, "icon %s drawn inside 11 columns", kListIcons[i].key);
  }
  SCHECK(list_color(0x0F) == 0 && list_icon(0xF0) == 0, "a saved byte past the sets is none");
  // A full list of teams keeps the tokens after it.
  std::string full = "Full=";
  for (int i = 1; i <= (int) kFavMax + 2; i++)
    full += "nfl:" + std::to_string(i) + ",";
  l = parse_lists(full + "@d:0,@c:teal,@i:bolt", kFavMax);
  SCHECK(l[0].teams.size() == (size_t) kFavMax && l[0].opt.days == 1 && list_mark_text(l[0].mark) == ",@c:teal,@i:bolt",
         "tokens after a full list: %zu teams, %s", l[0].teams.size(), list_mark_text(l[0].mark).c_str());
}

// A playlist's sports (playlists.h): @lg tokens both ways, which playlist
// plays as Live games, what its scan reads and keeps, and whose games take
// the panel.
void test_list_sports() {
  const LeagueMask NFL = league_bit(League::NFL), NBA = league_bit(League::NBA), NHL = league_bit(League::NHL);
  std::vector<ListDef> l = parse_lists("Sunday=nfl:6,nba:6,@lg:nfl,@c:blue,@d:0;Teams=nfl:6;Hockey=@lg:nhl", kFavMax);
  SCHECK(l.size() == 3 && l[0].teams.size() == 2 && l[0].leagues == NFL, "a sport beside teams");
  SCHECK(l[0].opt.days == 1 && list_color(l[0].mark) == 6, "options and look still read beside it");
  SCHECK(l[1].leagues == 0 && list_leagues_text(0).empty(), "a playlist of teams has no sports, no tokens");
  SCHECK(l[2].teams.empty() && l[2].leagues == NHL, "sports alone");
  SCHECK(list_leagues_text(NBA | NFL) == ",@lg:nfl,@lg:nba", "tokens back in kLeagues order: %s",
         list_leagues_text(NBA | NFL).c_str());
  l = parse_lists("A=@lg:curling,@lg:,@lg:nfl,@lg:nfl;B=@lgx", kFavMax);
  SCHECK(l[0].leagues == NFL && l[0].opt == ListOpt{} && l[0].mark == 0,
         "a league it doesn't know drops, and isn't an option; a repeat is one");
  SCHECK(l[1].leagues == 0, "@lgx isn't a sport");
  for (const auto &lg : kLeagues) {
    if (leaderboard_sport(lg.sport))
      continue;
    LeagueMask m = 0;
    SCHECK(list_league_token(std::string("@lg:") + lg.key, m) && m == league_bit(lg.league), "%s reads", lg.key);
    SCHECK(list_leagues_text(m) == std::string(",@lg:") + lg.key, "%s back", lg.key);
  }
  SCHECK(game_leagues(league_bit(League::PGA) | NFL) == NFL, "a golf tour's bit is dropped");
  // A full list of teams keeps the sport after it.
  std::string full = "Full=";
  for (int i = 1; i <= (int) kFavMax + 2; i++)
    full += "nfl:" + std::to_string(i) + ",";
  SCHECK(parse_lists(full + "@lg:nba", kFavMax)[0].leagues == NBA, "a sport after a full list of teams");

  // Which playlist plays as Live games.
  LeagueMask lg[kListMax] = {NFL, 0, NHL | league_bit(League::PGA)};
  SCHECK(sport_list_playing(true, false, 1, 3, lg) == NFL, "playlist 1 has a sport");
  SCHECK(sport_list_playing(true, false, 2, 3, lg) == 0, "playlist 2 is teams only: Favorite teams as ever");
  SCHECK(sport_list_playing(true, false, 3, 3, lg) == NHL, "only leagues with games");
  SCHECK(sport_list_playing(true, false, 0, 3, lg) == 0, "every favorite");
  SCHECK(sport_list_playing(false, false, 1, 3, lg) == 0, "Live games picked: the playlist isn't playing");
  SCHECK(sport_list_playing(true, true, 1, 3, lg) == 0, "a button-only team holds the panel");
  SCHECK(sport_list_playing(true, false, 4, 3, lg) == 0, "past the playlists");

  // NFL + Cowboys + Mavericks: the scan reads NFL and the NBA for the Mavericks alone.
  std::vector<TeamRef> favs = {{(uint8_t) League::NFL, 6}, {(uint8_t) League::NBA, 6}, {(uint8_t) League::NHL, 25}};
  std::vector<TeamRef> teams = sport_list_teams(0b011, favs, 0);
  SCHECK(teams.size() == 2 && teams[0] == favs[0] && teams[1] == favs[1], "the playlist's own teams");
  SCHECK(sport_list_teams(0, favs, 0).empty(), "sports alone: no team takes the panel, not every favorite");
  SCHECK(sport_list_teams(0b011, favs, 0b010).size() == 1, "a button-only team never takes it");
  std::vector<League> scan = sport_list_scan(NFL, teams);
  SCHECK(scan.size() == 2 && scan[0] == League::NFL && scan[1] == League::NBA, "NFL, then the NBA: %zu",
         scan.size());
  SCHECK(sport_list_scan(NFL | NBA, teams).size() == 2, "a team's league that is a sport already: read once");
  SCHECK(sport_list_scan(NHL, {}).size() == 1, "sports alone");
  const uint8_t nfl = (uint8_t) League::NFL, nba = (uint8_t) League::NBA;
  SCHECK(!sport_list_teams_only(NFL, nfl), "every NFL game");
  SCHECK(sport_list_teams_only(NFL, nba), "the NBA for the Mavericks alone");
  SCHECK(!sport_list_teams_only(0, nba), "no sport playlist: every game");
  // The finals rotation's days are read again when the games they leave out
  // change, and only then.
  const std::vector<TeamRef> mavs = {{nba, 6}}, spurs = {{nba, 24}}, wnba = {{(uint8_t) League::WNBA, 6}};
  const uint32_t key = sport_list_finals_key(0, NFL, teams);
  SCHECK(sport_list_finals_key(0, 0, {}) == 0, "Live games: every game");
  SCHECK(sport_list_finals_key(0, NFL | NBA, teams) == 0, "both teams' leagues read whole: every game");
  SCHECK(sport_list_finals_key(0, NFL, {{nba, 0}}) == 0, "an empty slot is no team");
  SCHECK(key != 0 && key == sport_list_finals_key(0, NFL, mavs), "the Cowboys' league is read whole anyway");
  SCHECK(key == sport_list_finals_key(0, NFL, {teams[1], teams[0]}), "the order changes nothing");
  SCHECK(key != sport_list_finals_key(0, NFL, spurs), "another team");
  SCHECK(key != sport_list_finals_key(0, NFL, wnba), "the same id in another league");
  SCHECK(sport_list_finals_key(1, NFL, mavs) != key, "a tournament row");
  SCHECK(sport_list_finals_key(1, NFL, {}) != sport_list_finals_key(2, NFL, {}), "another tournament row");

  // '@lg' alone (the settings import, for a playlist sent without sports)
  // keeps the sports the playlist of that name has.
  const std::vector<std::string> old_names = {"Sunday", "Hockey", "Teams"};
  const LeagueMask old_lg[] = {NFL, NHL, 0};
  l = parse_lists("Teams=nfl:6,@lg;Sunday=nfl:6,@lg;New=@lg;Hockey=@lg:nba", kFavMax);
  SCHECK(l[1].keep_leagues && l[1].leagues == 0 && !l[3].keep_leagues, "@lg reads as keep");
  SCHECK(list_leagues_after(l[1], old_names, lists_posted(l), old_lg) == NFL, "Sunday keeps NFL through a move");
  SCHECK(list_leagues_after(l[0], old_names, lists_posted(l), old_lg) == 0, "Teams keeps having none");
  SCHECK(list_leagues_after(l[2], old_names, lists_posted(l), old_lg) == 0, "a new name has none to keep");
  SCHECK(list_leagues_after(l[3], old_names, lists_posted(l), old_lg) == NBA, "sports sent are the sports");
  l = parse_lists("Sundays=@lg;Hockey=@lg;Teams=", kFavMax);
  SCHECK(list_leagues_after(l[0], old_names, lists_posted(l), old_lg) == NFL, "a rename keeps them: Sunday is Sundays now");
  SCHECK(list_leagues_text(l[0].leagues).empty(), "keep writes no token back of its own");

  // The names' sum: the same playlists give the same number, a rename, a
  // move, one more or one less a different one.
  char names[kListMax][kListNameMax] = {};
  strncpy(names[0], "Sunday", kListNameMax);
  strncpy(names[1], "Hockey", kListNameMax);
  const uint32_t two = list_names_sum(names, 2);
  SCHECK(two == list_names_sum(names, 2), "the same playlists, the same sum");
  SCHECK(two != list_names_sum(names, 1) && two != list_names_sum(names, 3), "a playlist more or less");
  strncpy(names[1], "Sunday", kListNameMax);
  strncpy(names[0], "Hockey", kListNameMax);
  SCHECK(two != list_names_sum(names, 2), "a move");
  strncpy(names[0], "Hockeys", kListNameMax);
  SCHECK(two != list_names_sum(names, 2), "a rename");
  SCHECK(list_names_sum(names, 0) != two, "no playlists");
}

// Local day of the week (0 Sunday) and minute after midnight of an epoch in
// a POSIX timezone, as the panel's clock gives them.
std::pair<int, int> local_dm(int64_t epoch, const char *tz) {
  setenv("TZ", tz, 1);
  tzset();
  time_t t = (time_t) epoch;
  struct tm lt;
  localtime_r(&t, &lt);
  return {lt.tm_wday, lt.tm_hour * 60 + lt.tm_min};
}

// Playlist options (playlists.h): the tokens in the lists= text, the
// schedule across midnight and through daylight saving, the tick's steps.
void test_list_options() {
  std::vector<ListDef> l = parse_lists("Sundays=nfl:6,@d:0,@t:11:00-23:00,@only,@today:1;Plain=nba:6", kFavMax);
  SCHECK(l.size() == 2 && l[0].teams.size() == 1 && l[1].teams.size() == 1, "tokens aren't teams");
  SCHECK(l[0].opt.days == 1 && l[0].opt.start == 11 * 60 && l[0].opt.end == 23 * 60, "days and hours read");
  SCHECK(l[0].opt.flags == (LISTOPT_ONLY | LISTOPT_TODAY_SET | LISTOPT_TODAY), "only and today read");
  SCHECK(l[1].opt == ListOpt{}, "no tokens, no options");
  SCHECK(list_opt_text(l[0].opt) == ",@d:0,@t:11:00-23:00,@only,@today:1", "options back as tokens: %s",
         list_opt_text(l[0].opt).c_str());
  SCHECK(list_opt_text(ListOpt{}).empty(), "no options, no tokens");
  l = parse_lists("A=@d:6530x,@t:7:05-6:30,@today:0", kFavMax);
  SCHECK(l[0].opt.days == 0b1101001 && l[0].opt.start == 7 * 60 + 5 && l[0].opt.end == 6 * 60 + 30,
         "days in any order, odd characters dropped, hours past midnight");
  SCHECK(l[0].opt.flags == LISTOPT_TODAY_SET, "today:0 is set and off");
  SCHECK(list_opt_text(l[0].opt) == ",@d:0356,@t:07:05-06:30,@today:0", "days sorted, hours zero padded: %s",
         list_opt_text(l[0].opt).c_str());
  l = parse_lists("A=@t:11:00-23:00;B=@d:1,@t:25:00-23:00;C=@d:1,@t:11:00;D=@t:9:00-9:00,@d:2", kFavMax);
  SCHECK(l[0].opt.days == 0 && list_opt_text(l[0].opt).empty(), "hours with no days are no schedule");
  SCHECK(l[1].opt.start == 0 && l[1].opt.end == 0 && l[2].opt.start == 0, "bad hours dropped");
  SCHECK(l[3].opt.days == 4 && list_opt_text(l[3].opt) == ",@d:2", "the same start and end is all day");
  SCHECK(list_parse_time("00:00") == 0 && list_parse_time("23:59") == 23 * 60 + 59 && list_parse_time("24:00") < 0 &&
             list_parse_time("12:60") < 0 && list_parse_time("noon") < 0 && list_parse_time("1:5") < 0,
         "time parsing");
  SCHECK(list_today(ListOpt{}, true) && !list_today(ListOpt{}, false), "no setting follows the switch");
  SCHECK(list_today(l[0].opt, true), "A: switch");
  ListOpt off;
  list_opt_token("@today:0", off);
  SCHECK(!list_today(off, true), "today off beats the switch");

  // Sundays 11:00 to 23:00
  ListOpt sun;
  list_opt_token("@d:0", sun);
  list_opt_token("@t:11:00-23:00", sun);
  SCHECK(list_scheduled(sun, 0, 11 * 60) && list_scheduled(sun, 0, 22 * 60 + 59), "inside the hours");
  SCHECK(!list_scheduled(sun, 0, 10 * 60 + 59) && !list_scheduled(sun, 0, 23 * 60), "outside the hours");
  SCHECK(!list_scheduled(sun, 1, 12 * 60) && !list_scheduled(sun, 6, 12 * 60), "other days");
  // Saturdays 20:00 to 02:00: into Sunday morning, not from Friday night
  ListOpt late;
  list_opt_token("@d:6", late);
  list_opt_token("@t:20:00-02:00", late);
  SCHECK(list_scheduled(late, 6, 20 * 60) && list_scheduled(late, 6, 23 * 60 + 59), "Saturday evening");
  SCHECK(list_scheduled(late, 0, 0) && list_scheduled(late, 0, 1 * 60 + 59), "Sunday small hours");
  SCHECK(!list_scheduled(late, 0, 2 * 60) && !list_scheduled(late, 0, 20 * 60), "Sunday 2 AM is over; Sunday night isn't a Saturday");
  SCHECK(!list_scheduled(late, 6, 1 * 60), "Saturday 1 AM is Friday's night, not scheduled");
  // Every day all day
  ListOpt all;
  list_opt_token("@d:0123456", all);
  SCHECK(list_scheduled(all, 3, 0) && list_scheduled(all, 3, 23 * 60 + 59), "all day");
  SCHECK(!list_scheduled(ListOpt{}, 0, 12 * 60), "no schedule");
  // Overlaps: the list higher in the order wins
  ListOpt opts[3] = {ListOpt{}, sun, all};
  SCHECK(scheduled_list(opts, 3, 0, 12 * 60) == 2, "Sunday noon: the Sundays list, above the every-day one");
  SCHECK(scheduled_list(opts, 3, 2, 12 * 60) == 3, "Tuesday: the every-day list");
  SCHECK(scheduled_list(opts, 2, 2, 12 * 60) == 0, "without it, nothing");
  SCHECK(scheduled_list(opts, 0, 0, 12 * 60) == 0, "no lists");

  // Through daylight saving in US Central: the hours follow the local
  // clock. Fall back 2026-11-01: 1:30 AM CDT (06:30Z) and 1:30 AM CST
  // (07:30Z) are both inside a Saturday-night window that ends at 2 AM, and
  // 2:30 AM CST (08:30Z) is past it. Spring forward 2026-03-08: 1:59 AM CST
  // (07:59Z) is inside, the next minute is 3:00 AM CDT and outside.
  const char *central = "CST6CDT,M3.2.0,M11.1.0";
  auto at = [&](int64_t epoch) { return local_dm(epoch, central); };
  std::pair<int, int> dm = at(1793514600);  // 2026-11-01 06:30Z, 1:30 AM CDT Sunday
  SCHECK(dm.first == 0 && dm.second == 90 && list_scheduled(late, dm.first, dm.second), "1:30 AM CDT inside");
  dm = at(1793518200);  // 07:30Z, 1:30 AM CST (the hour again)
  SCHECK(dm.first == 0 && dm.second == 90 && list_scheduled(late, dm.first, dm.second), "1:30 AM CST inside too");
  dm = at(1793521800);  // 08:30Z, 2:30 AM CST
  SCHECK(dm.first == 0 && dm.second == 150 && !list_scheduled(late, dm.first, dm.second), "2:30 AM CST over");
  dm = at(1772956740);  // 2026-03-08 07:59Z, 1:59 AM CST Sunday
  SCHECK(dm.first == 0 && dm.second == 119 && list_scheduled(late, dm.first, dm.second), "1:59 AM CST inside");
  dm = at(1772956800);  // 08:00Z, 3:00 AM CDT
  SCHECK(dm.first == 0 && dm.second == 180 && !list_scheduled(late, dm.first, dm.second), "3:00 AM CDT over");
  // A Sunday 11 AM start lands an hour later in UTC after the fall back
  dm = at(1793466000);  // 2026-10-31 17:00Z, Saturday noon CDT: not Sunday
  SCHECK(dm.first == 6 && !list_scheduled(sun, dm.first, dm.second), "Saturday noon");
  dm = at(1793552400);  // 2026-11-01 17:00Z, 11:00 AM CST Sunday
  SCHECK(dm.first == 0 && dm.second == 11 * 60 && list_scheduled(sun, dm.first, dm.second), "11 AM CST Sunday starts it");
  dm = at(1793548800);  // 16:00Z, 10:00 AM CST
  SCHECK(dm.second == 10 * 60 && !list_scheduled(sun, dm.first, dm.second), "10 AM CST, not yet");

  // The tick's steps (schedule_step)
  SchedStep st = schedule_step(2, 0, 0, false, false);
  SCHECK(st.start && st.list == 2 && !st.restore, "a schedule starts");
  st = schedule_step(2, 2, 2, false, false);
  SCHECK(!st.start && !st.restore, "under way: nothing");
  st = schedule_step(2, 0, 0, true, false);
  SCHECK(!st.start && !st.restore, "a locked game finishes first");
  st = schedule_step(0, 2, 2, false, false);
  SCHECK(st.restore && !st.start, "over: back to what played");
  st = schedule_step(0, 2, 1, false, false);
  SCHECK(!st.restore && !st.start, "over, but the owner picked another list: it stays");
  st = schedule_step(3, 2, 2, false, false);
  SCHECK(st.start && st.list == 3, "a higher list's schedule takes over");
  st = schedule_step(0, 2, 2, true, false);
  SCHECK(!st.restore, "over, but locked: wait");
  st = schedule_step(0, 2, 2, false, true);
  SCHECK(!st.restore && !st.start, "over, but the owner picked Live games or a remote button: it stays");
  SCHECK(st.settle, "and Favorite teams is back on what it played before");
  st = schedule_step(0, 2, 1, false, true);
  SCHECK(!st.restore && !st.settle, "another list, then Live games: both stay");
  st = schedule_step(0, 2, 2, false, false);
  SCHECK(st.restore && !st.settle, "nothing picked: back to what played, on the panel too");
  st = schedule_step(2, 2, 2, false, true);
  SCHECK(!st.start && !st.restore && !st.settle, "Live games picked during the hours: the schedule doesn't take it back");
  st = schedule_step(2, 0, 0, false, true);
  SCHECK(st.start && st.list == 2, "a start still switches from Live games");

  // What plays after the hours (schedule_back). Rows: football is sport row
  // 1, bit 0; tournament row 3 is bit 2.
  auto back = [](uint8_t list, uint8_t sport, uint8_t tourney, uint8_t sport_rows, uint8_t tourney_rows) {
    SchedBack b = schedule_back({list, sport, tourney}, sport_rows, tourney_rows);
    return b.list * 100 + b.sport * 10 + b.tourney;
  };
  SCHECK(back(0, 0, 0, 1, 4) == 0, "every favorite again");
  SCHECK(back(2, 0, 0, 1, 4) == 200, "the playlist again");
  SCHECK(back(0, 1, 0, 1, 4) == 10, "the sport row again");
  SCHECK(back(0, 1, 0, 0, 4) == 0, "a sport row the favorites no longer make: every favorite");
  SCHECK(back(0, 0, 3, 1, 4) == 3, "the tournament row again");
  SCHECK(back(0, 0, 3, 1, 5) == 3, "with another tournament on too");
  SCHECK(back(0, 0, 3, 1, 3) == 0, "a tournament that ended during the hours: every favorite");
  SCHECK(back(0, 0, 3, 1, 0) == 0, "no tournament on offer");
  SCHECK(back(0, 0, 9, 1, 255) == 0 && back(0, 0, 255, 1, 255) == 0, "a row past the last bit is no row");
}

// The buttons that pick a page under Showing: Scoreboard, Clock, Smart
// board, and Effects with an effect of its own (fx_names_stub.h names them).
void test_remote_pages() {
  RemoteTarget t;
  SCHECK(remote_parse("scoreboard", t) && t.kind == (uint8_t) RemoteKind::SCOREBOARD && remote_text(t) == "scoreboard" &&
             remote_parse("clock", t) && t.kind == (uint8_t) RemoteKind::CLOCK && remote_text(t) == "clock" &&
             remote_parse("smartboard", t) && t.kind == (uint8_t) RemoteKind::SMART && remote_text(t) == "smartboard",
         "the three plain pages");
  SCHECK(!remote_parse("Clock", t) && !remote_parse("smart board", t) && !remote_parse("effects", t) &&
             !remote_parse("page:clock", t),
         "a page by any other word is refused");
  SCHECK(remote_is_page((uint8_t) RemoteKind::SCOREBOARD) && remote_is_page((uint8_t) RemoteKind::EFFECTS) &&
             !remote_is_page((uint8_t) RemoteKind::LIVE) && !remote_is_page((uint8_t) RemoteKind::NONE),
         "which kinds pick a page");
  SCHECK(remote_parse("fx:DNA,Ocean,40,200", t) && t.kind == (uint8_t) RemoteKind::EFFECTS && remote_name(t) == "DNA" &&
             t.league == 2 && t.sport == 40 && t.id == 200 && remote_text(t) == "fx:DNA,Ocean,40,200",
         "an effect with its palette, speed and intensity");
  SCHECK(remote_parse("fx:snow fall,red & blue,0,255", t) && remote_text(t) == "fx:Snow Fall,Red & Blue,0,255",
         "names in any case come back in the panel's spelling");
  SCHECK(remote_parse("fx:Fireworks", t) && remote_text(t) == "fx:Fireworks,Default,128,128" &&
             remote_parse("fx:Fireworks,,,", t) && remote_text(t) == "fx:Fireworks,Default,128,128" &&
             remote_parse("fx:Fireworks,Fire", t) && remote_text(t) == "fx:Fireworks,Fire,128,128",
         "left out: the Default palette, speed and intensity 128");
  SCHECK(remote_parse("fx:Distortion Waves,Fire,1,2", t) && remote_name(t) == "Distortion Waves" &&
             remote_text(t) == "fx:Distortion Waves,Fire,1,2",
         "a 16-letter effect fills the name with no terminator");
  SCHECK(!remote_parse("fx:", t) && !remote_parse("fx:Lava Lamp", t) && !remote_parse("fx:DNA,Lava", t) &&
             !remote_parse("fx:DNA,Ocean,256", t) && !remote_parse("fx:DNA,Ocean,-1", t) &&
             !remote_parse("fx:DNA,Ocean,1,2,3", t) && !remote_parse("fx:DNA,Ocean,fast", t) &&
             !remote_parse("fx:DNA,Ocean, 40", t),
         "an effect or palette this panel lacks, or a speed outside 0 to 255, is refused");
  SCHECK(t.kind == (uint8_t) RemoteKind::FAVORITE, "a refused fx: leaves the target cleared");
  SetOp op;
  SCHECK(parse_set("remote3", "fx:dna,ocean,40,200", op, kFavMax) && op.kind == SetKind::REMOTE && op.slot == 3 &&
             op.text == "fx:DNA,Ocean,40,200",
         "remote3=fx: comes back in the panel's spelling");
  SCHECK(parse_set("remote1", "smartboard", op, kFavMax) && op.text == "smartboard", "remote1=smartboard");

  const uint8_t NFL = (uint8_t) League::NFL;
  RemoteAction a;
  for (const char *v : {"scoreboard", "clock", "smartboard", "fx:Matrix"}) {
    remote_parse(v, t);
    a = remote_resolve(2, t, {{NFL, 6}}, {});
    SCHECK(a.kind == (RemoteKind) t.kind && !a.gone, "%s does what it says", v);
  }
  // A saved button whose effect this build doesn't offer: its default.
  remote_parse("fx:Matrix", t);
  memcpy(t.name, "Lava Lamp\0", 10);
  a = remote_resolve(2, t, {{NFL, 6}}, {});
  SCHECK(a.kind == RemoteKind::FAVORITE && a.fav_slot == 2 && a.gone, "an effect the build lacks is gone");
  // A build without the names yet (before the effects package sets them) refuses fx: and keeps a saved one.
  FxNames saved = fx_names();
  fx_names() = FxNames{};
  SCHECK(!remote_parse("fx:Matrix", t), "fx: is refused before the panel knows its effects");
  RemoteTarget kept{};
  kept.kind = (uint8_t) RemoteKind::EFFECTS;
  memcpy(kept.name, "Matrix", 6);
  kept.league = 3;
  a = remote_resolve(1, kept, {}, {});
  SCHECK(a.kind == RemoteKind::EFFECTS && !a.gone && remote_text(kept) == "fx:Matrix,3,0,0",
         "a saved Effects button with no names yet: kept, its palette by id");
  fx_names() = saved;
}

// A button set to an effect playlist (fxlist:<name>): Showing goes to
// Effects and the playlist plays; one gone or emptied is its default.
void test_remote_fx_playlist() {
  RemoteTarget t;
  SCHECK(remote_parse("fxlist:Party", t) && t.kind == (uint8_t) RemoteKind::FXLIST && remote_name(t) == "Party" &&
             remote_text(t) == "fxlist:Party",
         "fxlist:Party both ways");
  SCHECK(remote_parse("fxlist:ABCDEFGHIJKLMNOPQRST", t) && remote_name(t) == "ABCDEFGHIJKLMNOP" &&
             remote_text(t) == "fxlist:ABCDEFGHIJKLMNOP",
         "a name is cut to 16 bytes and fills the field");
  SCHECK(!remote_parse("fxlist:", t) && !remote_parse("fxlist", t) && !remote_parse("FXLIST:Party", t),
         "an effect playlist with no name, or by another word, is refused");
  SCHECK(remote_is_page((uint8_t) RemoteKind::FXLIST), "an effect playlist picks a page");
  SCHECK((uint8_t) RemoteKind::FXLIST <= kRemoteKindLast, "a saved effect playlist button survives a restart");
  SetOp op;
  SCHECK(parse_set("remote2", "fxlist:Calm", op, kFavMax) && op.kind == SetKind::REMOTE && op.slot == 2 &&
             op.text == "fxlist:Calm",
         "remote2=fxlist:Calm");

  const uint8_t NFL = (uint8_t) League::NFL;
  remote_parse("fxlist:Calm", t);
  RemoteAction a = remote_resolve(3, t, {{NFL, 6}}, {"Calm"}, 0, {"Party", "Calm"});
  SCHECK(a.kind == RemoteKind::FXLIST && a.list == 2 && !a.gone, "plays the second effect playlist");
  a = remote_resolve(3, t, {{NFL, 6}}, {"Calm"}, 0, {"Party"});
  SCHECK(a.kind == RemoteKind::FAVORITE && a.fav_slot == 3 && a.gone,
         "a deleted effect playlist is gone: its own favorite, not the team playlist of that name");
  a = remote_resolve(3, t, {{NFL, 6}}, {}, 0, {"Party", ""});
  SCHECK(a.kind == RemoteKind::FAVORITE && a.gone, "an emptied effect playlist is gone too");
  a = remote_resolve(3, t, {{NFL, 6}}, {});
  SCHECK(a.gone, "with no effect playlists, gone");
}

// The WizMote's buttons (set_request.h RemoteTarget, playlists.h
// remote_resolve): the text both ways and what a button does now.
void test_remote() {
  RemoteTarget t;
  SCHECK(remote_parse("fav", t) && t.kind == (uint8_t) RemoteKind::FAVORITE && remote_text(t) == "fav", "fav");
  SCHECK(remote_parse("team:nfl:6", t) && t.kind == (uint8_t) RemoteKind::TEAM && t.league == (uint8_t) League::NFL &&
             t.id == 6 && remote_text(t) == "team:nfl:6",
         "a team");
  SCHECK(!remote_parse("team:nfl:99999", t) && !remote_parse("team:dallas", t) && !remote_parse("team:", t),
         "a team the panel doesn't know is refused");
  SCHECK(remote_parse("list:Sunday Football", t) && t.kind == (uint8_t) RemoteKind::LIST &&
             remote_name(t) == "Sunday Football" && remote_text(t) == "list:Sunday Football",
         "a playlist by name");
  SCHECK(remote_parse("list:ABCDEFGHIJKLMNOPQRST", t) && remote_name(t) == "ABCDEFGHIJKLMNOP", "a name is cut to 16 bytes");
  SCHECK(!remote_parse("list:", t), "a playlist with no name is refused");
  SCHECK(remote_parse("sport:hockey", t) && t.kind == (uint8_t) RemoteKind::SPORT && t.sport == (uint8_t) Sport::HOCKEY &&
             remote_text(t) == "sport:hockey",
         "a sport row");
  SCHECK(remote_parse("sport:volleyball", t) && t.kind == (uint8_t) RemoteKind::SPORT &&
             t.sport == (uint8_t) Sport::VOLLEYBALL && remote_text(t) == "sport:volleyball",
         "the volleyball row, the last sport with games");
  SCHECK(!remote_parse("sport:Hockey", t) && !remote_parse("sport:curling", t), "an unknown sport is refused");
  SCHECK(!remote_parse("sport:golf", t) && !remote_parse("sport:", t), "golf has no row, and a sport has to be named");
  SCHECK(remote_parse("all", t) && remote_text(t) == "all" && remote_parse("none", t) && remote_text(t) == "none", "all, none");
  SCHECK(remote_parse("live", t) && t.kind == (uint8_t) RemoteKind::LIVE && remote_text(t) == "live", "live");
  SCHECK(!remote_parse("Live", t) && !remote_parse("live:nfl", t), "live takes no leagues");
  SCHECK(!remote_parse("", t) && !remote_parse("nfl:6", t) && !remote_parse("favorite", t), "anything else is refused");
  SetOp op;
  SCHECK(parse_set("remote2", "team:nfl:6", op, kFavMax) && op.kind == SetKind::REMOTE && op.slot == 2 &&
             op.text == "team:nfl:6",
         "remote2 set key");
  SCHECK(!parse_set("remote5", "fav", op, kFavMax) && !parse_set("remote0", "fav", op, kFavMax) &&
             !parse_set("remote1", "team:dallas", op, kFavMax),
         "remote keys are 1 to 4, values checked");

  const uint8_t NFL = (uint8_t) League::NFL, NBA = (uint8_t) League::NBA, NHL = (uint8_t) League::NHL;
  std::vector<TeamRef> favs = {{NFL, 6}, {NBA, 6}, {}, {NHL, 25}};
  std::vector<std::string> names = {"Sundays", "Hoops"};
  RemoteAction a = remote_resolve(2, RemoteTarget{}, favs, names);
  SCHECK(a.kind == RemoteKind::FAVORITE && a.fav_slot == 2 && !a.gone, "the default is favorite n");
  remote_parse("team:nhl:25", t);
  a = remote_resolve(1, t, favs, names);
  SCHECK(a.kind == RemoteKind::TEAM && a.fav_slot == 4 && !a.gone, "a team is followed to its slot");
  remote_parse("team:mlb:15", t);
  a = remote_resolve(3, t, favs, names);
  SCHECK(a.kind == RemoteKind::FAVORITE && a.fav_slot == 3 && a.gone, "a team that isn't a favorite: the default, gone");
  remote_parse("list:Hoops", t);
  a = remote_resolve(1, t, favs, names);
  SCHECK(a.kind == RemoteKind::LIST && a.list == 2 && !a.gone, "a playlist by name");
  remote_parse("list:Gone", t);
  a = remote_resolve(4, t, favs, names);
  SCHECK(a.kind == RemoteKind::FAVORITE && a.fav_slot == 4 && a.gone, "a playlist that is gone: the default");
  remote_parse("sport:basketball", t);
  a = remote_resolve(1, t, favs, names);
  SCHECK(a.kind == RemoteKind::SPORT && a.sport_row == 1 + (uint8_t) Sport::BASKETBALL && !a.gone, "a sport row");
  remote_parse("sport:baseball", t);
  a = remote_resolve(1, t, favs, names);
  SCHECK(a.kind == RemoteKind::FAVORITE && a.gone, "a sport with no favorites: the default");
  a = remote_resolve(1, t, {{NFL, 6}}, names);
  SCHECK(a.gone, "no rows with one sport");
  remote_parse("all", t);
  a = remote_resolve(3, t, favs, names);
  SCHECK(a.kind == RemoteKind::ALL && a.list == 0 && !a.gone, "all favorites");
  remote_parse("none", t);
  a = remote_resolve(3, t, favs, names);
  SCHECK(a.kind == RemoteKind::NONE && !a.gone, "nothing");
  remote_parse("live", t);
  a = remote_resolve(2, t, {}, {});
  SCHECK(a.kind == RemoteKind::LIVE && !a.gone, "Live games, with no favorites or playlists at all");

  // league:<key>, Live games in that league only.
  SCHECK(remote_parse("league:nfl", t) && t.kind == (uint8_t) RemoteKind::LEAGUE && t.league == NFL &&
             remote_text(t) == "league:nfl",
         "league:nfl both ways");
  SCHECK(remote_parse("league:mcbb", t) && t.league == (uint8_t) League::MCBB && remote_text(t) == "league:mcbb",
         "every league the panel knows");
  SCHECK(!remote_parse("league:", t) && !remote_parse("league:NFL", t) && !remote_parse("league:curling", t),
         "an unknown league is refused");
  remote_parse("league:nhl", t);
  a = remote_resolve(3, t, {}, {});
  SCHECK(a.kind == RemoteKind::LEAGUE && a.league == NHL && !a.gone, "a league needs no favorites");
  RemoteTarget future;
  future.kind = (uint8_t) RemoteKind::LEAGUE;
  future.league = 200;
  a = remote_resolve(2, future, favs, names);
  SCHECK(a.kind == RemoteKind::FAVORITE && a.gone, "a league this firmware doesn't know: the default");
  future.kind = (uint8_t) RemoteKind::TEAM;
  future.id = 21422;
  std::vector<TeamRef> kept = {{NFL, 6}, {200, 21422}};
  a = remote_resolve(1, future, kept, names);
  SCHECK(a.kind == RemoteKind::FAVORITE && a.fav_slot == 1 && a.gone,
         "a saved favorite from a league this firmware doesn't know: the default");
  a = remote_resolve(1, future, kept, names, 1u << 1);
  SCHECK(a.kind == RemoteKind::FAVORITE && !a.solo && a.gone, "a button-only one too");

  // keep, a game people keep score of themselves.
  SCHECK(remote_parse("keep", t) && t.kind == 13 && remote_text(t) == "keep", "keep both ways");
  SCHECK(!remote_parse("Keep", t) && !remote_parse("keep:", t) && !remote_parse("keepscore", t), "only the word itself");
  remote_parse("keep", t);
  a = remote_resolve(4, t, {}, {});
  SCHECK(a.kind == RemoteKind::KEEP && !a.gone && !remote_is_page((uint8_t) a.kind),
         "Keep score needs no favorites, and Showing stays as it is");
  SCHECK(kRemoteKindLast == (uint8_t) RemoteKind::KEEP, "KEEP is the last kind a saved button can hold");

  // Button-only teams: the solo mask marks them among the favorites.
  const uint16_t solo = 1u << 3;  // favs[3], NHL 25
  remote_parse("team:nhl:25", t);
  a = remote_resolve(1, t, favs, names, solo);
  SCHECK(a.kind == RemoteKind::TEAM && a.fav_slot == 4 && a.solo, "a button-only team resolves as solo");
  remote_parse("team:nfl:6", t);
  a = remote_resolve(1, t, favs, names, solo);
  SCHECK(a.kind == RemoteKind::TEAM && !a.solo, "a full favorite is not solo");
  remote_parse("sport:hockey", t);
  SCHECK(!remote_resolve(1, t, favs, names).gone, "hockey has a row while the NHL team counts");
  SCHECK(remote_resolve(1, t, favs, names, solo).gone, "a button-only team makes no sport row");
  SCHECK(fav_counts(favs, solo, 0) && !fav_counts(favs, solo, 2) && !fav_counts(favs, solo, 3) &&
             !fav_counts(favs, solo, 20),
         "fav_counts: there and not button-only");

  // Where a button-only team goes, and when it leaves.
  std::vector<TeamRef> sixteen(16);
  SCHECK(solo_slot(sixteen) == 0, "an empty list: the first place");
  sixteen[0] = {NFL, 6};
  sixteen[2] = {NBA, 6};
  SCHECK(solo_slot(sixteen) == 3, "after the last team, not in the gap");
  sixteen[15] = {NHL, 25};
  SCHECK(solo_slot(sixteen) == 1, "the last place taken: the first gap");
  for (size_t i = 0; i < 16; i++)
    sixteen[i] = {NBA, (uint32_t) (i + 1)};
  SCHECK(solo_slot(sixteen) == -1, "16 teams: no room");
  RemoteTarget btn[4];
  remote_parse("team:nhl:25", btn[1]);
  remote_parse("league:nfl", btn[2]);
  SCHECK(solo_unused(solo, favs, btn, 4) == 0, "a team a button is set to stays");
  btn[1] = RemoteTarget{};
  SCHECK(solo_unused(solo, favs, btn, 4) == solo, "set to nothing now: it leaves");
  SCHECK(solo_unused(1u << 2, favs, btn, 4) == 0, "an empty place is nothing to take out");
  SCHECK(solo_unused(1u << 0, favs, btn, 4) == 1, "the mark alone decides, not where it is");
  remote_parse("team:nhl:25", btn[3]);
  SCHECK(solo_unused(solo, favs, btn, 4) == 0, "any of the four buttons keeps it");
  // Button 4's team is up on its own. Its mark goes once the team is no
  // button-only team any more, and stays while it only moves.
  SCHECK(!held_team_gone(4, btn, 4, favs, solo), "a button-only team up lost its mark");
  SCHECK(!held_team_gone(0, btn, 4, favs, solo) && !held_team_gone(5, btn, 4, favs, solo), "no such button is held");
  SCHECK(!held_team_gone(3, btn, 4, favs, solo), "a league button's mark is not a team's");
  SCHECK(held_team_gone(4, btn, 4, favs, 0), "a full favorite now, still marked as held");
  std::vector<TeamRef> left = favs, moved_to(favs.rbegin(), favs.rend());
  for (auto &f : left)
    if (f == TeamRef{NHL, 25})
      f = TeamRef{};
  SCHECK(held_team_gone(4, btn, 4, left, remap_mask(solo, favs, left)), "out of the favorites, still marked as held");
  SCHECK(!held_team_gone(4, btn, 4, moved_to, remap_mask(solo, favs, moved_to)), "a move lost the held mark");

  SCHECK(parse_set("keepfav", "nfl:21", op, kFavMax) && op.kind == SetKind::KEEPFAV && op.team.league == NFL &&
             op.team.id == 21,
         "keepfav names a team");
  SCHECK(!parse_set("keepfav", "eagles", op, kFavMax) && !parse_set("keepfav", "nfl:99999", op, kFavMax),
         "keepfav refuses a team it doesn't know");
  SCHECK(parse_set("celebnow", "nfl:6", op, kFavMax) && op.kind == SetKind::CELEB_NOW && op.team.league == NFL &&
             op.team.id == 6,
         "celebnow names a team");
  op = SetOp{};
  SCHECK(parse_set("celebnow", "panel", op, kFavMax) && op.kind == SetKind::CELEB_NOW && op.team.id == 0,
         "celebnow panel is the panel's own");
  SCHECK(!parse_set("celebnow", "", op, kFavMax) && !parse_set("celebnow", "cowboys", op, kFavMax) &&
             !parse_set("celebnow", "nfl:99999", op, kFavMax),
         "celebnow refuses a team it doesn't know");
  SCHECK(set_key_once("celebnow"), "celebnow is no setting to back up");
  op = SetOp{};
  SCHECK(parse_set("walk", "1", op, kFavMax) && op.kind == SetKind::WALK && op.on, "walk 1 opens the setup screen");
  SCHECK(parse_set("walk", "0", op, kFavMax) && op.kind == SetKind::WALK && !op.on && op.value == 0,
         "walk 0 closes it");
  SCHECK(parse_set("walk", "1", op, kFavMax) && op.value == 1, "walk 1 is value 1");
  SCHECK(parse_set("walk", "2", op, kFavMax) && op.kind == SetKind::WALK && op.on && op.value == 2,
         "walk 2 is You're all set");
  SCHECK(!parse_set("walk", "", op, kFavMax) && !parse_set("walk", "3", op, kFavMax) &&
             !parse_set("walk", "true", op, kFavMax),
         "walk takes only 1, 0 and 2");
  SCHECK(set_key_once("walk"), "walk is no setting to back up");
  SCHECK(parse_set("remote1", "league:wnba", op, kFavMax) && op.kind == SetKind::REMOTE && op.text == "league:wnba",
         "remote1 takes a league");
  test_remote_pages();
  test_remote_fx_playlist();
}

// The setup screen (walk.h), on a clock the test sets.
void test_walk() {
  Walk w;
  walk_post(w, 1000);
  walk_show(w, WalkView::TEAMS, 1000);
  SCHECK(!w.open && !walk_shown(w), "a post or a team with no walkthrough open shows nothing");
  walk_show(w, WalkView::BRIGHT, 1000);
  SCHECK(!walk_shown(w) && !walk_tick(w, 999999), "a brightness change with it closed shows nothing");

  walk_open(w, 1000);
  SCHECK(w.open && w.view == WalkView::START && walk_shown(w), "walk=1 puts it up, nothing answered yet");
  walk_show(w, WalkView::TEAMS, 5000);
  walk_open(w, 9000);
  SCHECK(w.view == WalkView::TEAMS && w.last_ms == 9000, "walk=1 again keeps the latest answer up");
  SCHECK(!walk_tick(w, 9000 + kWalkGiveUpMs - 1) && w.open, "still up a moment short of 2 minutes");
  SCHECK(walk_tick(w, 9000 + kWalkGiveUpMs) && !w.open && !walk_shown(w), "gives up 2 minutes after the last post");

  walk_open(w, 0);
  SCHECK(w.view == WalkView::START, "opened again, it starts over");
  walk_show(w, WalkView::TEAMS, 100);
  walk_show(w, WalkView::BRIGHT, 200);
  walk_show(w, WalkView::BRIGHT, 1200);  // the slider still moving
  SCHECK(!walk_tick(w, 1200 + kWalkBrightMs - 1) && w.view == WalkView::BRIGHT, "brightness stays while it moves");
  SCHECK(walk_tick(w, 1200 + kWalkBrightMs) && w.view == WalkView::TEAMS,
         "3 s after the last move, back to the row it covered");
  walk_show(w, WalkView::ASIDE, 5000);
  SCHECK(w.open && !walk_shown(w), "a mode picked steps it aside for the real screen");
  walk_show(w, WalkView::BRIGHT, 6000);
  SCHECK(walk_shown(w), "a brightness move shows over the real screen");
  SCHECK(walk_tick(w, 6000 + kWalkBrightMs) && !walk_shown(w) && w.open, "and goes back to it");
  walk_post(w, 7000);
  SCHECK(!walk_tick(w, 7000 + kWalkGiveUpMs - 1), "any setup post keeps it open");
  walk_close(w);
  SCHECK(!w.open && !walk_tick(w, 0xFFFFFFFFu), "walk=0 takes it down");

  // Each Celebrations tap: a sample for its length, then back.
  walk_open(w, 0);
  walk_show(w, WalkView::TEAMS, 100);
  walk_show(w, WalkView::SAMPLE, 1000, kWalkSampleMs);
  SCHECK(w.view == WalkView::SAMPLE && !walk_tick(w, 1000 + kWalkSampleMs - 1), "the sample plays");
  walk_show(w, WalkView::SAMPLE, 2000, kWalkNoCelebMs);  // a second tap starts it over
  SCHECK(!walk_tick(w, 2000 + kWalkNoCelebMs - 1) && w.view == WalkView::SAMPLE, "a second tap starts over");
  SCHECK(walk_tick(w, 2000 + kWalkNoCelebMs) && w.view == WalkView::TEAMS, "and goes back to what was under it");
  // A brightness move during a sample goes back to what was under both.
  walk_show(w, WalkView::SAMPLE, 3000, kWalkSampleMs);
  walk_show(w, WalkView::BRIGHT, 3500);
  SCHECK(w.under == WalkView::TEAMS && walk_tick(w, 3500 + kWalkBrightMs) && w.view == WalkView::TEAMS,
         "brightness over a sample goes back under both");
  SCHECK(kWalkSampleMs <= 4000, "a sample is at most 4 s");
  // Nothing, dark until a game: the setup screen says it and stays, like any
  // answer; a sample over it goes back to it.
  walk_show(w, WalkView::DARK, 5000);
  SCHECK(walk_shown(w) && !walk_tick(w, 5000 + kWalkGiveUpMs - 1) && w.view == WalkView::DARK,
         "dark until a game stays up like any answer");
  walk_show(w, WalkView::SAMPLE, 6000, kWalkNoCelebMs);
  SCHECK(walk_tick(w, 6000 + kWalkNoCelebMs) && w.view == WalkView::DARK, "a sample over it goes back to it");

  // You're all set: ALL SET, then the next game, then the screen goes.
  walk_end(w, 10000, WalkView::NEXT);
  SCHECK(w.open && w.ending && w.view == WalkView::ALLSET && walk_shown(w), "walk=2 puts ALL SET up");
  walk_show(w, WalkView::BRIGHT, 11000);
  walk_show(w, WalkView::TEAMS, 11000);
  walk_post(w, 11000);
  SCHECK(w.view == WalkView::ALLSET && w.last_ms == 10000, "nothing changes it while it plays");
  SCHECK(!walk_tick(w, 10000 + kWalkAllSetMs - 1) && w.view == WalkView::ALLSET, "ALL SET for its time");
  SCHECK(walk_tick(w, 10000 + kWalkAllSetMs) && w.view == WalkView::NEXT && w.open, "then the next game");
  SCHECK(!walk_tick(w, 10000 + kWalkAllSetMs + kWalkThenMs - 1) && w.open, "the next game for its time");
  SCHECK(walk_tick(w, 10000 + kWalkAllSetMs + kWalkThenMs) && !w.open && !walk_shown(w),
         "then the screen goes by itself");
  SCHECK(kWalkAllSetMs + kWalkThenMs >= 6000 && kWalkAllSetMs + kWalkThenMs <= 8000, "6 to 8 s in all");
  // With no next game known, ALL SET alone.
  walk_end(w, 0, WalkView::ALLSET);
  SCHECK(!walk_tick(w, kWalkAllSetMs - 1) && walk_tick(w, kWalkAllSetMs) && !w.open,
         "no next game: ALL SET, then the screen goes");
  // Going dark: ALL SET, then dark until a game once more, then the screen
  // goes (and the panel fades out, walk_loop_).
  walk_end(w, 0, WalkView::DARK);
  SCHECK(walk_tick(w, kWalkAllSetMs) && w.view == WalkView::DARK && w.open, "going dark: says it once more");
  SCHECK(!walk_tick(w, kWalkAllSetMs + kWalkThenMs - 1) && w.open, "for its time");
  SCHECK(walk_tick(w, kWalkAllSetMs + kWalkThenMs) && !w.open, "then goes");
  // walk=2 with setup closed plays it too.
  walk_close(w);
  walk_end(w, 0, WalkView::NEXT);
  SCHECK(w.open && w.view == WalkView::ALLSET, "walk=2 with setup closed plays it");
  // Back from You're all set while it plays: the walkthrough's screen again.
  walk_open(w, 1000);
  SCHECK(w.open && !w.ending && w.view == WalkView::START, "walk=1 during You're all set starts over");
  walk_close(w);
  walk_open(w, 0xFFFFF000u);
  SCHECK(!walk_tick(w, 0x1000u), "millis wrapping is no give-up");

  // Where's home's offer, as walk_set_ and walk_loop_ keep it: six home
  // teams from Use my location, then the owner goes on without adding them.
  // hometeams= brings Where's home back with the town and the count only.
  {
    uint8_t offer = 0;
    bool sliding = false;
    auto after = [&]() {  // walk_offer_drop_, after each post and each loop
      if (!walk_offer_stays(w, sliding))
        offer = 0;
    };
    walk_close(w);
    walk_open(w, 0);
    walk_show(w, WalkView::HOME, 1000);  // town= and hometeams=6&offer=...
    offer = 6;
    after();
    SCHECK(offer == 6, "the offer shows on Where's home");
    walk_post(w, 2000);
    walk_open(w, 3000);
    after();
    SCHECK(offer == 6, "and stays while the walkthrough is still on Where's home");
    // The panel's name (Back to Where is this scoreboard?), then Where's home again.
    walk_show(w, WalkView::NAME, 4000);
    after();
    walk_show(w, WalkView::HOME, 5000);  // hometeams=6, no offer=
    after();
    SCHECK(w.view == WalkView::HOME && offer == 0, "left for the name: Where's home again shows no old offer");
    // A brightness move over it: back to Where's home 3 s later, without it.
    offer = 6;
    walk_show(w, WalkView::BRIGHT, 6000);
    after();
    SCHECK(offer == 0, "a brightness move takes the offer off");
    SCHECK(walk_tick(w, 6000 + kWalkBrightMs) && w.view == WalkView::HOME && offer == 0,
           "and Where's home comes back without it");
    // A Celebrations sample, a pick that steps aside, the screen giving up.
    offer = 6;
    walk_show(w, WalkView::SAMPLE, 10000, kWalkSampleMs);
    after();
    SCHECK(offer == 0, "a sample takes it off");
    walk_show(w, WalkView::HOME, 11000);
    offer = 6;
    walk_show(w, WalkView::ASIDE, 12000);
    after();
    SCHECK(offer == 0, "a pick of what the panel runs takes it off");
    walk_show(w, WalkView::HOME, 13000);
    offer = 6;
    SCHECK(walk_tick(w, 13000 + kWalkGiveUpMs) && !w.open, "the screen gives up");
    after();
    SCHECK(offer == 0, "and the offer goes with it");
    // An offer posted while the screen isn't on Where's home (no town yet).
    walk_open(w, 0);
    offer = 6;
    after();
    SCHECK(offer == 0, "an offer with Where's home not up isn't kept for later");
    // Add all: the teams slide into the row from the offer, so it stays
    // until the slide is over (walk_loop_ then spends it).
    walk_show(w, WalkView::HOME, 1000);
    offer = 6;
    walk_show(w, WalkView::TEAMS, 2000);  // favs=... adds the six
    sliding = true;
    after();
    SCHECK(offer == 6, "adding them keeps the offer for the slide");
    sliding = false;
    after();
    SCHECK(offer == 0, "and it's spent once the slide is over");
    walk_close(w);
  }

  // The slider's words: 1 is 0%, 255 is 100%, as the device page says them.
  SCHECK(walk_bright_pct(1) == 0 && walk_bright_pct(255) == 100 && walk_bright_pct(128) == 50 &&
             walk_bright_pct(103) == 40 && walk_bright_pct(0) == 0 && walk_bright_pct(300) == 100,
         "brightness as the slider says it");

  // The row, under the heading: 128 wide, 64 wide, 37 px tall.
  WalkGrid g = walk_grid(1, 126, 37);
  SCHECK(g.size == 32 && g.rows == 1 && g.first == 0, "one team: the logo at full size");
  g = walk_grid(5, 126, 37);
  SCHECK(g.size == 23 && g.rows == 1 && g.per_row == 5, "five on 128: one row of 23 px (%d, %d rows)", g.size, g.rows);
  g = walk_grid(5, 62, 37);
  SCHECK(g.size == 17 && g.rows == 2 && g.per_row == 3, "five on 64: two rows, three and two (%d, %d rows)", g.size,
         g.rows);
  g = walk_grid(16, 126, 37);
  SCHECK(g.first == 0 && g.size >= kWalkLogoMin, "sixteen fit on 128 (%d px, %d rows)", g.size, g.rows);
  g = walk_grid(16, 62, 37);
  SCHECK(g.first > 0 && g.size >= kWalkLogoMin && 16 - g.first <= g.rows * g.per_row,
         "sixteen on 64: the oldest drop out, the newest stays (%d from %d)", 16 - g.first, g.first);
  g = walk_grid(0, 62, 37);
  SCHECK(g.size == 0, "no teams, no row");

  // Where is this scoreboard?: the names as drawn, at both sizes.
  char out[48];
  WalkName nm = walk_name("Living room", 128, out, sizeof(out));
  SCHECK(nm.lead && nm.fit.px == 16 && nm.fit.lines == 1 && strcmp(out, "Living room") == 0,
         "Living room on 128: one line of 16 px under This panel is (%d px, %d lines, %s)", nm.fit.px, nm.fit.lines,
         out);
  SCHECK(nm.lead_y >= 12 && nm.name_y == nm.lead_y + 10 && nm.name_y + 16 <= 64, "Living room on 128: under the rule");
  nm = walk_name("Living room", 64, out, sizeof(out));
  SCHECK(nm.lead && nm.fit.px == 16 && nm.fit.lines == 2 && strcmp(out, "Living\nroom") == 0,
         "Living room on 64: This is, two lines of 16 px (%s)", out);
  nm = walk_name("Basement Man Cave TV", 128, out, sizeof(out));
  SCHECK(nm.lead && nm.fit.px == 16 && strcmp(out, "Basement Man\nCave TV") == 0,
         "Basement Man Cave TV on 128: two lines of 16 px (%s)", out);
  nm = walk_name("Basement Man Cave TV", 64, out, sizeof(out));
  SCHECK(!nm.lead && nm.fit.px == 12 && nm.fit.lines == 3 && strcmp(out, "Basement\nMan Cave\nTV") == 0,
         "Basement Man Cave TV on 64: This is drops, three lines of 12 px (%d px, %s)", nm.fit.px, out);
  nm = walk_name("Upstairs bonus room by the bar", 128, out, sizeof(out));
  SCHECK(nm.lead && nm.fit.px == 16 && strcmp(out, "Upstairs bonus\nroom by the bar") == 0,
         "a 30-letter name on 128: two lines of 16 px (%s)", out);
  nm = walk_name("Upstairs bonus room by the bar", 64, out, sizeof(out));
  SCHECK(!nm.lead && nm.fit.px == 12 && strcmp(out, "Upstairs\nbonus room\nby the bar") == 0,
         "a 30-letter name on 64: three lines of 12 px (%s)", out);
  // 32 bytes with no space at all still fits, cut across lines.
  const char *run = "Abcdefghijklmnopqrstuvwxyz012345";
  nm = walk_name(run, 128, out, sizeof(out));
  SCHECK(nm.fit.px != 0 && nm.fit.lines <= 2 && nm.name_y + nm.fit.lines * (nm.fit.px + 1) <= 65,
         "32 letters, no space, on 128 (%d px, %d lines)", nm.fit.px, nm.fit.lines);
  nm = walk_name(run, 64, out, sizeof(out));
  SCHECK(!nm.lead && nm.fit.px != 0 && nm.fit.lines <= 4 && nm.name_y + nm.fit.lines * (nm.fit.px + 1) <= 65,
         "32 letters, no space, on 64 (%d px, %d lines)", nm.fit.px, nm.fit.lines);
  // Accented letters count once: "Café" is 4 letters, 5 bytes.
  nm = walk_name("Café room", 64, out, sizeof(out));
  SCHECK(nm.lead && nm.fit.px == 16 && strcmp(out, "Café\nroom") == 0, "an accented name on 64 (%s)", out);
  // Where's home: the towns as drawn, at both sizes.
  char town[56], wxl[56], cnt[32];
  WalkHome hm = walk_home("Coppell, TX", "54\xC2\xB0 Cloudy", 128, town, sizeof(town), wxl, sizeof(wxl));
  SCHECK(hm.town.px == 16 && hm.town.lines == 1 && hm.town_y == 13 && hm.wx_y == 34 && hm.count_y == 47 &&
             strcmp(town, "Coppell, TX") == 0,
         "Coppell, TX on 128: one line of 16 px, the weather at 34, the count at 47 (%d px, %d)", hm.town.px, hm.wx_y);
  hm = walk_home("Rancho Cucamonga, CA", "71\xC2\xB0 Clear", 128, town, sizeof(town), wxl, sizeof(wxl));
  SCHECK(hm.town.px == 12 && hm.town.lines == 1 && hm.town_y == 15, "Rancho Cucamonga, CA on 128: 12 px (%d px)",
         hm.town.px);
  hm = walk_home("Coppell", "54\xC2\xB0 Cloudy", 64, town, sizeof(town), wxl, sizeof(wxl));
  SCHECK(hm.town.px == 12 && hm.town.lines == 1 && hm.town_y == 13 && hm.wx_y == 30 && hm.count_y == 41 &&
             hm.nearby_y == 50,
         "Coppell on 64: 12 px, weather, count, nearby (%d, %d, %d)", hm.wx_y, hm.count_y, hm.nearby_y);
  hm = walk_home("Rancho Cucamonga", "71\xC2\xB0 Clear", 64, town, sizeof(town), wxl, sizeof(wxl));
  SCHECK(hm.town.px == 12 && hm.town.lines == 2 && strcmp(town, "Rancho\nCucamonga") == 0 && hm.nearby_y == -1 &&
             hm.count_y + 8 <= 64,
         "Rancho Cucamonga on 64: two lines, nearby drops (%s, count at %d)", town, hm.count_y);
  // A weather line too long for 64 px: two lines under a one-line town, the
  // temperature alone under a two-line one; the count fits either way.
  hm = walk_home("Coppell", "54\xC2\xB0 Mostly clear", 64, town, sizeof(town), wxl, sizeof(wxl));
  SCHECK(hm.wx_lines == 2 && strcmp(wxl, "54\xC2\xB0 Mostly\nclear") == 0 && hm.count_y + 8 <= 64,
         "a long condition on 64 takes two lines (%s)", wxl);
  hm = walk_home("Rancho Cucamonga", "71\xC2\xB0 Snow showers", 64, town, sizeof(town), wxl, sizeof(wxl));
  SCHECK(hm.wx_lines == 1 && strcmp(wxl, "71\xC2\xB0") == 0 && hm.count_y + 8 <= 64,
         "a long town and condition on 64: the temperature alone (%s)", wxl);
  // A 30-letter town with no space on 64: 12 letters a line at 8 px would
  // take three lines; it keeps the first two.
  hm = walk_home("Llanfairpwllgwyngyllgogerychwy", "54\xC2\xB0 Cloudy", 64, town, sizeof(town), wxl, sizeof(wxl));
  SCHECK(hm.town.px == 8 && hm.town.lines == 2 && strcmp(town, "Llanfairpwll\ngwyngyllgoge") == 0 &&
             hm.count_y + 8 <= 64,
         "a town too long for two lines on 64 keeps two (%s)", town);
  walk_home_count(5, cnt, sizeof(cnt));
  SCHECK(strcmp(cnt, "5 home teams") == 0, "five home teams");
  walk_home_count(1, cnt, sizeof(cnt));
  SCHECK(strcmp(cnt, "1 home team") == 0, "one home team, singular");
  walk_home_count(0, cnt, sizeof(cnt));
  SCHECK(strcmp(cnt, "No home teams") == 0, "none");
  // You're all set's next game: "vs" at home or at a neutral site (a bowl,
  // a tournament), "at" away, nothing when the team endpoint didn't say.
  SCHECK(strcmp(walk_next_vs(1, false), "vs ") == 0, "next game at home says vs");
  SCHECK(strcmp(walk_next_vs(0, false), "at ") == 0, "next game away says at");
  SCHECK(strcmp(walk_next_vs(0, true), "vs ") == 0, "next game at a neutral site, listed away, says vs");
  SCHECK(strcmp(walk_next_vs(1, true), "vs ") == 0, "next game at a neutral site, listed home, says vs");
  SCHECK(strcmp(walk_next_vs(-1, false), "") == 0, "next game with no side says neither");
  SetOp op;
  SCHECK(parse_set("hometeams", "5", op, kFavMax) && op.kind == SetKind::HOMETEAMS && op.value == 5 &&
             parse_set("hometeams", "0", op, kFavMax) && op.value == 0 && !parse_set("hometeams", "-1", op, kFavMax) &&
             !parse_set("hometeams", "100", op, kFavMax) && !parse_set("hometeams", "five", op, kFavMax) &&
             !parse_set("hometeams", "", op, kFavMax),
         "hometeams takes 0 to 99");
  SCHECK(set_key_once("hometeams"), "hometeams isn't a setting the backup keeps");
  // Use my location's offer, as drawn: the town on one
  // line of 12 px, five Dallas logos (22 px in one row on 128, 11 px in rows
  // of three and two on 64), the weather and the phone's question.
  WalkOffer of = walk_offer("Coppell, TX", "54\xC2\xB0 Cloudy", 128, town, sizeof(town), wxl, sizeof(wxl));
  SCHECK(of.town.px == 12 && of.town_y == 11 && of.logo_y == 23 && of.logo_h == 22 && of.wx_y == 46 &&
             of.ask_y == 55 && strcmp(town, "Coppell, TX") == 0 && strcmp(wxl, "54\xC2\xB0 Cloudy") == 0,
         "the offer on 128 (%d px at %d, weather at %d)", of.town.px, of.town_y, of.wx_y);
  WalkGrid og = walk_offer_grid(5, 128, of);
  WalkAt at0 = walk_grid_at(og, 0, 5, 128, of.logo_y, of.logo_h), at4 = walk_grid_at(og, 4, 5, 128, of.logo_y, of.logo_h);
  SCHECK(og.size == 22 && og.rows == 1 && at0.x == 5 && at0.y == 23 && at4.x == 101 && at4.y == 23,
         "five offered logos on 128: 22 px, one row from x 5 (%d px, %d rows, %d..%d)", og.size, og.rows, at0.x, at4.x);
  of = walk_offer("Coppell", "54\xC2\xB0 Cloudy", 64, town, sizeof(town), wxl, sizeof(wxl));
  og = walk_offer_grid(5, 64, of);
  at0 = walk_grid_at(og, 0, 5, 64, of.logo_y, of.logo_h);
  WalkAt at3 = walk_grid_at(og, 3, 5, 64, of.logo_y, of.logo_h);
  SCHECK(of.town.px == 12 && of.wx_y == 47 && of.ask_y == 56 && og.size == 11 && og.rows == 2 && at0.x == 13 &&
             at0.y == 23 && at3.x == 20 && at3.y == 36 && of.wx_y >= at3.y + og.size,
         "five offered logos on 64: rows of three and two, 11 px, above the weather (%d px, %d rows)", og.size, og.rows);
  // Eleven (Los Angeles) all show, however small.
  og = walk_offer_grid(11, 64, of);
  SCHECK(og.size > 0 && og.rows * og.per_row >= 11, "eleven offered logos on 64 all show (%d px)", og.size);
  of = walk_offer("Coppell", "54\xC2\xB0 Partly cloudy", 64, town, sizeof(town), wxl, sizeof(wxl));
  SCHECK(strcmp(wxl, "54\xC2\xB0") == 0, "a long condition under the offer on 64: the temperature alone (%s)", wxl);
  of = walk_offer("Truth or Consequences, NM", "60\xC2\xB0 Clear", 128, town, sizeof(town), wxl, sizeof(wxl));
  SCHECK(of.town.px == 8 && of.town_y == 13 && strcmp(town, "Truth or Consequences, NM") == 0,
         "a long town over the offer on 128: 8 px (%d px)", of.town.px);
  of = walk_offer("Llanfairpwllgwyngyll Village, XX", "60\xC2\xB0 Clear", 128, town, sizeof(town), wxl, sizeof(wxl));
  SCHECK(of.town.px == 8 && strlen(town) == 25, "a town too long even at 8 px: its first 25 letters (%s)", town);
  walk_offer_ask(5, 128, cnt, sizeof(cnt));
  SCHECK(strcmp(cnt, "Add all 5 on your phone") == 0, "the question on 128");
  walk_offer_ask(5, 64, cnt, sizeof(cnt));
  SCHECK(strcmp(cnt, "Add all 5?") == 0, "the question on 64");
  walk_added_n(5, 128, cnt, sizeof(cnt));
  SCHECK(strcmp(cnt, "5 teams added") == 0, "five added at once on 128");
  walk_added_n(5, 64, cnt, sizeof(cnt));
  SCHECK(strcmp(cnt, "+5 teams") == 0, "five added at once on 64");
  // The slide: from the offer at 0, in place at kWalkSlideMs and after,
  // three quarters of the way at half time (easing out).
  SCHECK(walk_slide(0, 100, 0) == 0 && walk_slide(0, 100, kWalkSlideMs) == 100 &&
             walk_slide(0, 100, kWalkSlideMs * 3) == 100 && walk_slide(0, 100, kWalkSlideMs / 2) == 75 &&
             walk_slide(100, 0, kWalkSlideMs / 2) == 25,
         "the slide eases out from the offer into place");
  // The row's places, worked by hand: seven teams on 128 under YOUR TEAMS are
  // two rows of 17 px, the second row's first logo at 36, 31.
  WalkGrid rg = walk_grid(7, 126, 37);
  WalkAt r4 = walk_grid_at(rg, 4, 7, 128, 12, 37);
  SCHECK(rg.size == 17 && rg.rows == 2 && rg.per_row == 4 && r4.x == 36 && r4.y == 31,
         "the row's second line starts where it did (%d px, %d, %d)", rg.size, r4.x, r4.y);
  SCHECK(parse_set("offer", "nfl:6,nba:6,nfl:6,xyz,nhl:9", op, kFavMax) && op.kind == SetKind::OFFER &&
             op.teams.size() == 3 && op.teams[1] == (TeamRef{op.teams[1].league, 6}) && op.refused.size() == 1,
         "offer keeps the known teams in order, once each (%d)", (int) op.teams.size());
  SCHECK(parse_set("offer", "", op, kFavMax) && op.kind == SetKind::OFFER && op.teams.empty(),
         "an empty offer takes it off");
  SCHECK(set_key_once("offer"), "offer isn't a setting the backup keeps");

  static const int k16[] = {16};
  SCHECK(walk_fit("Bar", 62, k16, 1, 1, false, out, sizeof(out)).px == 16 && strcmp(out, "Bar") == 0,
         "a short name on one line");
}

}  // namespace

int run_set_tests(int &total_checks) {
  fx_stub::install();
  test_walk();
  test_remote();
  test_list_options();
  test_list_marks();
  test_list_sports();
  test_playlists();
  test_parse_set();
  test_cards();
  test_leaderboards();
  test_fav_names();
  test_live_leagues();
  test_scan_leagues();
  test_no_team();
  test_live_scan_changed();
  test_fixture_cases();
  test_every_key_covered();
  total_checks += checks;
  return failures;
}
