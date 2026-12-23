// More than 16 leagues: a made-up one at League value 40 (made_up_league.py)
// picked for Live games, in a playlist, in a backup, scanned and in the
// finals, and what the saved picks (league_prefs.h) become through an
// update, a step back to older firmware and a power cut at every write. The
// one at 36 is switched off.
#include <ArduinoJson.h>

#include <cstdio>
#include <string>
#include <vector>

#include "league_prefs.h"
#include "live_scan.h"
#include "recap.h"
#include "settings_doc.h"

using namespace espn;

static int failures = 0, checks = 0;
#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

// The bits by hand, as they are in flash.
constexpr LeagueMask NFL = 0x1, NBA = 0x4, NHL = 0x8, MLB = 0x10, PGA = 0x400, NWSL = 0x8000;
constexpr LeagueMask L40 = 0x10000000000;  // the made-up league
constexpr LeagueMask L41 = 0x20000000000;  // one this firmware has no row for
constexpr LeagueMask L36 = 0x1000000000;   // the made-up one that is off
constexpr uint8_t V40 = (uint8_t) League::MADEUP, V36 = (uint8_t) League::MADEOFF;
constexpr size_t kFavMax = 16;  // gameday.h FAV_MAX

// What flash holds: Prefs7 live_mask, the playlists' names (Prefs9), Prefs13
// and the new copy, all zero until it is first written.
struct Flash {
  uint16_t live7{0};
  char names[kListMax][kListNameMax]{};
  uint8_t count{0};
  uint16_t lists13[kListMax]{};
  uint32_t sum13{0};
  LeaguePrefs p{};

  void set_names(const std::vector<std::string> &to) {
    memset(this->names, 0, sizeof(this->names));
    this->count = (uint8_t) to.size();
    for (size_t n = 0; n < to.size(); n++)
      strncpy(this->names[n], to[n].c_str(), kListNameMax);
  }
  std::vector<std::string> name_list() const {
    std::vector<std::string> out;
    for (uint8_t n = 0; n < this->count; n++)
      out.emplace_back(this->names[n], strnlen(this->names[n], kListNameMax));
    return out;
  }
};

// Older firmware (v2026.12): 16 bits, and playlists whose sports drop when
// Prefs13 belongs to other names.
namespace old_fw {
constexpr LeagueMask kKnown = 0xE3FF;  // leagues 0 to 15 without golf's 10 to 12
uint16_t live(const Flash &f) { return f.live7 & kKnown; }
uint16_t list(const Flash &f, uint8_t n) {
  return f.sum13 == list_names_sum(f.names, f.count) ? f.lists13[n] : 0;
}
void set_lists(Flash &f, const std::string &text) {
  const std::vector<ListDef> defs = parse_lists(text, kFavMax);
  LeagueMask had[kListMax]{};
  for (uint8_t n = 0; n < f.count; n++)
    had[n] = list(f, n);
  const std::vector<std::string> old_names = f.name_list();
  std::vector<std::string> names;
  uint16_t to[kListMax]{};
  for (size_t n = 0; n < defs.size(); n++) {
    names.push_back(defs[n].name);
    to[n] = (uint16_t) (list_leagues_after(defs, n, old_names, had) & kKnown);
  }
  f.set_names(names);
  memcpy(f.lists13, to, sizeof(to));
  f.sum13 = list_names_sum(f.names, f.count);
}
}  // namespace old_fw

// This firmware, writing flash in the order of gameday.cpp's mark_leagues_,
// set_lists_ and save_leagues_. writes: the power goes after that many.
namespace new_fw {
constexpr int kAll = 99;
void save(Flash &f, LeaguePrefs p, int writes) {
  if (writes-- > 0)
    f.live7 = (uint16_t) p.live;
  if (writes-- > 0) {
    for (uint8_t n = 0; n < kListMax; n++)
      f.lists13[n] = (uint16_t) p.lists[n];
    f.sum13 = list_names_sum(f.names, f.count);
  }
  p.pending = 0;
  if (writes-- > 0)
    f.p = p;
}
LeaguePrefs boot(Flash &f, int writes = kAll) {
  LeaguePrefs p = f.p;
  league_prefs_load(p, f.live7, f.sum13 == list_names_sum(f.names, f.count) ? f.lists13 : nullptr, f.names, f.count);
  save(f, p, writes);
  return p;
}
void set_live(Flash &f, const std::string &keys, int writes = kAll) {
  LeaguePrefs p = boot(f);
  p.live = live_mask_after(p.live, live_mask_from_keys(keys));
  p.pending = 1;
  if (writes-- > 0)
    f.p = p;
  save(f, p, writes);
}
void set_lists(Flash &f, const std::string &text, int writes = kAll) {
  LeaguePrefs p = boot(f);
  const std::vector<ListDef> defs = parse_lists(text, kFavMax);
  const std::vector<std::string> old_names = f.name_list();
  std::vector<std::string> names;
  LeagueMask to[kListMax]{};
  for (size_t n = 0; n < defs.size(); n++) {
    names.push_back(defs[n].name);
    to[n] = list_leagues_after(defs, n, old_names, p.lists);
  }
  Flash after;
  after.set_names(names);
  memcpy(p.lists, to, sizeof(to));
  league_prefs_name(p, after.names, after.count);
  p.pending = 1;
  if (writes-- > 0)
    f.p = p;
  if (writes-- > 0)
    f.set_names(names);
  save(f, p, writes);
}
}  // namespace new_fw

// A panel on the release: Live games and three playlists with sports.
static Flash release_panel() {
  Flash f;
  f.live7 = (uint16_t) (NFL | NHL | NWSL);
  old_fw::set_lists(f, "Sunday=@lg:nfl;Hockey=@lg:nhl,@lg:nba;Teams=nfl:6;Soccer=@lg:nwsl");
  return f;
}

// Where every saved copy stands after a start.
static void check_settled(const Flash &f) {
  CHECK(f.p.pending == 0 && f.p.count == f.count);
  CHECK(f.live7 == (uint16_t) f.p.live);
  CHECK(f.sum13 == list_names_sum(f.names, f.count));
  for (uint8_t n = 0; n < kListMax; n++)
    CHECK(f.lists13[n] == (uint16_t) f.p.lists[n]);
}

static void test_update() {
  Flash f = release_panel();
  CHECK(f.lists13[0] == NFL && f.lists13[1] == (NHL | NBA) && f.lists13[2] == 0 && f.lists13[3] == NWSL);
  LeaguePrefs p = new_fw::boot(f);
  CHECK(p.live == (NFL | NHL | NWSL));
  CHECK(p.lists[0] == NFL && p.lists[1] == (NHL | NBA) && p.lists[2] == 0 && p.lists[3] == NWSL && p.lists[4] == 0);
  check_settled(f);
  // The older firmware reads what it wrote.
  CHECK(old_fw::live(f) == (NFL | NHL | NWSL) && old_fw::list(f, 1) == (NHL | NBA) && old_fw::list(f, 3) == NWSL);
  // A second start changes nothing.
  const Flash once = f;
  new_fw::boot(f);
  CHECK(memcmp(&once, &f, sizeof(f)) == 0);

  // A power cut anywhere in that first start: the next one ends the same.
  for (int writes = 0; writes <= 3; writes++) {
    Flash cut = release_panel();
    new_fw::boot(cut, writes);
    p = new_fw::boot(cut);
    CHECK(p.live == (NFL | NHL | NWSL) && p.lists[0] == NFL && p.lists[1] == (NHL | NBA) && p.lists[3] == NWSL);
    check_settled(cut);
  }

  // A panel that never picked anything, one with golf's bit from before golf
  // was left out, and playlists whose sports belong to other names.
  Flash none;
  p = new_fw::boot(none);
  CHECK(p.live == 0 && p.count == 0 && p.lists[0] == 0);
  Flash golf;
  golf.live7 = (uint16_t) (PGA | MLB);
  CHECK(new_fw::boot(golf).live == MLB);
  golf.live7 = (uint16_t) PGA;
  golf.p = LeaguePrefs{};
  CHECK(new_fw::boot(golf).live == 0);
  Flash other = release_panel();
  other.sum13++;
  p = new_fw::boot(other);
  CHECK(p.live == (NFL | NHL | NWSL) && p.lists[0] == 0 && p.lists[1] == 0);
}

static void test_step_back_live() {
  Flash f = release_panel();
  new_fw::set_live(f, "nfl,nhl,madeup");
  CHECK(f.p.live == (NFL | NHL | L40) && f.live7 == (NFL | NHL));
  // Back and forward with nothing touched.
  CHECK(old_fw::live(f) == (NFL | NHL));
  CHECK(new_fw::boot(f).live == (NFL | NHL | L40));
  // A pick changed back there: its leagues are as it says, league 40 stays.
  f.live7 = (uint16_t) (NFL | MLB);
  CHECK(new_fw::boot(f).live == (NFL | MLB | L40));
  check_settled(f);
  // "Leagues follow your favorites" back there clears every pick here too.
  f.live7 = 0;
  CHECK(new_fw::boot(f).live == 0);
  check_settled(f);
  // Only league 40 picked: the old copy is empty, and that is no change.
  new_fw::set_live(f, "madeup");
  CHECK(f.live7 == 0 && old_fw::live(f) == 0);
  CHECK(new_fw::boot(f).live == L40);
  // A first pick back there joins it.
  f.live7 = (uint16_t) NBA;
  CHECK(new_fw::boot(f).live == (NBA | L40));

  // Every cut in a pick: the one before it, or whole.
  for (int writes = 0; writes <= 4; writes++) {
    Flash cut = release_panel();
    new_fw::set_live(cut, "nba,madeup", writes);
    CHECK(new_fw::boot(cut).live == (writes == 0 ? (NFL | NHL | NWSL) : (NBA | L40)));
    check_settled(cut);
    cut = release_panel();
    new_fw::set_live(cut, "", writes);
    CHECK(new_fw::boot(cut).live == (writes == 0 ? (NFL | NHL | NWSL) : 0));
    check_settled(cut);
  }
}

static void test_step_back_lists() {
  Flash f = release_panel();
  new_fw::set_lists(f, "Sunday=@lg:nfl,@lg:madeup;Hockey=@lg:nhl;Teams=nfl:6,@lg:madeup;Soccer=@lg:nwsl");
  CHECK(f.p.lists[0] == (NFL | L40) && f.p.lists[1] == NHL && f.p.lists[2] == L40 && f.p.lists[3] == NWSL);
  CHECK(old_fw::list(f, 0) == NFL && old_fw::list(f, 1) == NHL && old_fw::list(f, 2) == 0);
  LeaguePrefs p = new_fw::boot(f);
  CHECK(p.lists[0] == (NFL | L40) && p.lists[1] == NHL && p.lists[2] == L40 && p.lists[3] == NWSL);

  // Back there: a sport added, the playlists moved around, one deleted and a
  // new one made.
  Flash moved = f;
  old_fw::set_lists(moved, "New=@lg:mlb;Teams=nfl:6;Sunday=@lg:nfl,@lg:nba");
  p = new_fw::boot(moved);
  CHECK(p.count == 3 && p.lists[0] == MLB && p.lists[1] == L40 && p.lists[2] == (NFL | NBA | L40) && p.lists[3] == 0);
  check_settled(moved);
  // One renamed in its place keeps league 40; one replaced by another name
  // while the old name is still there doesn't.
  Flash renamed = f;
  old_fw::set_lists(renamed, "Sundays=@lg:nfl;Hockey=@lg:nhl;Teams=nfl:6;Soccer=@lg:nwsl");
  p = new_fw::boot(renamed);
  CHECK(p.lists[0] == (NFL | L40) && p.lists[1] == NHL && p.lists[2] == L40 && p.lists[3] == NWSL);
  Flash swapped = f;
  old_fw::set_lists(swapped, "Fresh=@lg:nfl;Sunday=@lg:nhl;Teams=nfl:6;Soccer=@lg:nwsl");
  p = new_fw::boot(swapped);
  CHECK(p.lists[0] == NFL && p.lists[1] == (NHL | L40) && p.lists[2] == L40);
  // The old copy lost to a cut back there: every playlist finds its own by name.
  Flash lost = f;
  lost.set_names({"Hockey", "Sunday", "Teams"});
  p = new_fw::boot(lost);
  CHECK(p.lists[0] == NHL && p.lists[1] == (NFL | L40) && p.lists[2] == L40);
  check_settled(lost);

  // Every cut in an edit that changes sports alone: before it, or whole.
  for (int writes = 0; writes <= 5; writes++) {
    Flash cut = f;
    new_fw::set_lists(cut, "Sunday=@lg:nba;Hockey=@lg:nhl,@lg:madeup;Teams=nfl:6;Soccer=@lg:nwsl", writes);
    p = new_fw::boot(cut);
    CHECK(p.lists[0] == (writes == 0 ? (NFL | L40) : NBA) && p.lists[1] == (writes == 0 ? NHL : (NHL | L40)));
    CHECK(p.lists[2] == (writes == 0 ? L40 : 0) && p.lists[3] == NWSL);
    check_settled(cut);
  }
  // And in one that renames and drops playlists. The names are the second
  // write: with the new ones there the edit is whole. With the old ones still
  // there each has its leagues 0 to 15, but Sunday and Teams, which the edit
  // dropped, lose league 40: the loss league_prefs.h accepts.
  for (int writes = 0; writes <= 5; writes++) {
    Flash cut = f;
    new_fw::set_lists(cut, "Soccer=@lg;Sundown=@lg:nba,@lg:madeup", writes);
    p = new_fw::boot(cut);
    if (writes < 2)
      CHECK(p.count == 4 && p.lists[0] == (NFL | (writes == 0 ? L40 : 0)) && p.lists[1] == NHL &&
            p.lists[2] == (writes == 0 ? L40 : 0) && p.lists[3] == NWSL);
    else
      CHECK(p.count == 2 && p.lists[0] == NWSL && p.lists[1] == (NBA | L40) && p.lists[2] == 0);
    check_settled(cut);
  }
}

// A league picked on other firmware that this one has no row for.
static void test_missing_league() {
  CHECK(missing_leagues(NFL | PGA | L40 | L41) == L41 && game_leagues(NFL | PGA | L40 | L41) == (NFL | L40));
  Flash f = release_panel();
  new_fw::boot(f);
  f.p.live |= L41;
  f.p.lists[0] |= L41;
  new_fw::set_live(f, "nba");
  CHECK(f.p.live == (NBA | L41) && f.live7 == NBA);
  CHECK(live_mask_leagues(f.p.live, {}) == std::vector<League>{League::NBA});
  new_fw::set_lists(f, "Sunday=@lg:nhl;Hockey=@lg;Teams=nfl:6;Soccer=@lg");
  CHECK(f.p.lists[0] == (NHL | L41) && f.p.lists[1] == (NHL | NBA) && f.p.lists[3] == NWSL);
  CHECK(sport_list_playing(true, false, 1, f.p.count, f.p.lists) == NHL);
  CHECK(list_leagues_text(f.p.lists[0]) == ",@lg:nhl");
  // Alone it is no pick, so Live games follows the favorites; auto clears it.
  CHECK(live_leagues(L41, {(uint8_t) League::NHL}) == std::vector<League>{League::NHL});
  CHECK(live_leagues(L41, {}) == no_team_leagues() && live_every_league(L41, 0));
  new_fw::set_live(f, "");
  CHECK(f.p.live == 0);
}

static void test_scan() {
  CHECK((int) V40 == 40 && kLeagueCount == 41 && league_bit(V40) == L40);
  CHECK(live_mask_from_keys("nfl,madeup") == (NFL | L40));
  const std::vector<League> two = {League::NFL, League::MADEUP};
  CHECK(live_leagues(NFL | L40, {}) == two);
  CHECK(scan_leagues((uint8_t) Mode::LIVE, live_leagues(NFL | L40, {})) == two);
  CHECK(live_leagues(0, {V40}) == std::vector<League>{League::MADEUP});  // auto, a favorite's league
  CHECK(!live_every_league(L40, 0) && !live_every_league(0, L40));
  // The one with a game on is read first.
  LiveList on;
  LiveGame g;
  g.league = V40;
  on.push_back(g);
  CHECK(scan_live_leagues(on) == L40);
  CHECK(scan_live_after(NFL, L40, false) == (NFL | L40) && scan_live_after(NFL, L40, true) == L40);
  CHECK(scan_order(two, L40) == (std::vector<League>{League::MADEUP, League::NFL}));

  // A panel with nothing picked scans the same 13 as ever, in this order.
  std::string keys;
  for (League l : live_leagues(0, {}))
    keys += std::string(league_key(l)) + " ";
  CHECK(keys == "nfl ncaa mlb mls epl nwsl nba wnba mcbb wcbb nhl wcvb mchk ");
  CHECK(live_every_league(0, 0) && live_leagues(0, {}) == no_team_leagues());
}

static void test_playlist() {
  const std::vector<ListDef> l = parse_lists("Sunday=nba:6,@lg:nfl,@lg:madeup", kFavMax);
  CHECK(l.size() == 1 && l[0].leagues == (NFL | L40));
  CHECK(list_leagues_text(l[0].leagues) == ",@lg:nfl,@lg:madeup");
  const LeagueMask lists[kListMax] = {l[0].leagues};
  const LeagueMask playing = sport_list_playing(true, false, 1, 1, lists);
  CHECK(playing == (NFL | L40));
  const std::vector<TeamRef> teams = {{(uint8_t) League::NBA, 6}};
  CHECK(sport_list_scan(playing, teams) == (std::vector<League>{League::NFL, League::MADEUP, League::NBA}));
  CHECK(sport_list_keeps(playing, teams, V40, 1, 2));
  CHECK(!sport_list_keeps(NFL, teams, V40, 6, 2));  // the Mavericks' id in another league
}

static void test_backup() {
  JsonDocument state, out;
  deserializeJson(state, R"({"favs":[{"l":"nfl","id":6}],"live":["nfl"],"live_auto":false,
    "lists":[{"n":"Sunday","f":[0],"lg":["nfl","madeup"]}]})");
  settings_from_state(state.as<JsonObjectConst>(), NFL | L40 | L41, -1, -1, out);
  std::string live, lg;
  serializeJson(out["live"], live);
  serializeJson(out["lists"][0]["lg"], lg);
  CHECK(live == R"(["nfl","madeup"])");
  CHECK(lg == R"(["nfl","madeup"])");
  SettingsTarget t;
  t.fav_max = kFavMax;
  // Restored here: both picks are back.
  SettingsImport in;
  CHECK(parse_settings(out.as<JsonObjectConst>(), t, in) && in.skipped.empty());
  LeagueMask got = 0, list = 0;
  for (const SetOp &op : in.ops) {
    if (op.kind == SetKind::LIVE)
      got = op.mask;
    if (op.kind == SetKind::LISTS)
      list = parse_lists(op.text, kFavMax)[0].leagues;
  }
  CHECK(got == (NFL | L40) && list == (NFL | L40));
  // A league the restoring firmware lacks is left out by its key and named,
  // as the release does with one of ours.
  JsonDocument newer;
  deserializeJson(newer, R"({"schema":1,"favs":["nfl:6"],"live":["nhl","curling"],
    "lists":[{"n":"Sunday","t":["nfl:6"],"lg":["nba","curling"]}]})");
  SettingsImport in2;
  CHECK(parse_settings(newer.as<JsonObjectConst>(), t, in2));
  CHECK(in2.skipped == (std::vector<std::string>{"live=curling", "lists=Sunday:lg=curling"}));
}

static void test_finals() {
  const int64_t noon = 1766422800;  // 2025-12-22, 12 PM Eastern
  Final f;
  f.league = V40;
  f.kickoff_epoch = noon - 3600;
  f.away_abbr = "AAA";
  Final n = f;
  n.league = (uint8_t) League::NFL;
  RecapDays days;
  recap_absorb(days, {f, n}, {}, noon);
  CHECK(recap_count(days, V40) == 1);
  const RecapCards cards = recap_cards(days, L40, false, noon);
  CHECK(cards.size() == 2 && cards[0].kind == RecapKind::HEADER && cards[1].kind == RecapKind::FINAL);
  CHECK(cards.size() == 2 && days[cards[1].day].league == V40);
  CHECK(recap_cards(days, L40 | NFL, false, noon).size() == 4);
  CHECK(recap_cards(days, NFL, false, noon).size() == 2);
  CHECK(game_league_slot(V40) == kGameLeagueCount - 1);  // its walks have a place
}

// A league that is off, below one that is on: skipped everywhere, not
// counted, and its saved pick waits for a build that has it on.
static void test_switched_off() {
  CHECK((int) V36 == 36 && V36 < kLeagueCount && league_info(League::MADEOFF) == nullptr);
  CHECK(game_leagues(L36 | L40) == L40 && missing_leagues(L36 | L40) == L36);
  CHECK(game_league_slot(V36) == kGameLeagueCount && game_league_slot(V40) == kGameLeagueCount - 1);
  // Live games and the scan.
  const std::vector<League> up = {League::MADEUP};
  CHECK(live_mask_from_keys("madeoff,madeup") == L40 && live_mask_from_keys("madeoff") == 0);
  CHECK(live_leagues(L36 | L40, {}) == up && live_leagues(0, {V36, V40}) == up);
  CHECK(live_leagues(L36, {}) == no_team_leagues() && live_leagues(0, {V36}) == no_team_leagues());
  CHECK(live_every_league(L36, 0) && live_every_league(0, L36) && !live_every_league(L36, L40));
  CHECK(scan_order(live_leagues(NFL | L40, {}), L36 | L40) == (std::vector<League>{League::MADEUP, League::NFL}));
  // A playlist of it alone plays its teams, and a team of it adds no read.
  const std::vector<TeamRef> teams = {{V36, 6}, {V40, 6}};
  LeagueMask lists[kListMax] = {L36, L36 | L40};
  CHECK(sport_list_playing(true, false, 1, 2, lists) == 0 && sport_list_playing(true, false, 2, 2, lists) == L40);
  CHECK(sport_list_scan(L36 | NFL, teams) == (std::vector<League>{League::NFL, League::MADEUP}));
  CHECK(list_leagues_text(L36 | L40) == ",@lg:madeup" && parse_lists("A=@lg:madeoff,@lg:madeup", kFavMax)[0].leagues == L40);
  // A button for one of its teams is the button's default, though the team is still a saved favorite.
  RemoteTarget t{};
  t.kind = (uint8_t) RemoteKind::TEAM;
  t.league = V36;
  t.id = 6;
  RemoteAction a = remote_resolve(1, t, teams, {});
  CHECK(a.kind == RemoteKind::FAVORITE && a.gone);
  t.league = V40;
  a = remote_resolve(1, t, teams, {});
  CHECK(a.kind == RemoteKind::TEAM && a.fav_slot == 2);
  // Saved: other picks change around it, and a backup leaves it out.
  Flash f = release_panel();
  new_fw::boot(f);
  f.p.live |= L36;
  f.p.lists[0] |= L36;
  new_fw::set_live(f, "madeup");
  new_fw::set_lists(f, "Sunday=@lg:madeup;Hockey=@lg;Teams=nfl:6;Soccer=@lg");
  CHECK(f.p.live == (L36 | L40) && f.p.lists[0] == (L36 | L40) && new_fw::boot(f).live == (L36 | L40));
  JsonDocument state, out;
  deserializeJson(state, R"({"live":["madeup"],"live_auto":false})");
  settings_from_state(state.as<JsonObjectConst>(), f.p.live, -1, -1, out);
  CHECK(out["live"].size() == 1 && out["live"][0] == "madeup");
  // The finals: none of its own, and no share of the cards taken.
  const int64_t noon = 1766422800;
  Final fin;
  fin.league = V40;
  fin.kickoff_epoch = noon - 3600;
  RecapDays days;
  recap_absorb(days, {fin}, {}, noon);
  CHECK(recap_cards(days, L36 | L40, false, noon).size() == 2 && recap_cards(days, L36, false, noon).empty());
}

int main() {
  test_update();
  test_step_back_live();
  test_step_back_lists();
  test_missing_league();
  test_scan();
  test_playlist();
  test_backup();
  test_finals();
  test_switched_off();
  printf("many leagues: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
