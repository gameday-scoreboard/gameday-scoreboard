// More than 16 leagues: a made-up one at League value 40 (made_up_league.py)
// picked for Live games, in a playlist, in a backup, scanned and in the
// finals, and what the saved picks (league_prefs.h) become through an
// update, a step back to older firmware and a power cut at every write. The
// one at 36 is switched off.
#include <ArduinoJson.h>

#include <cstdio>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

#include "leaderboards.h"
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

// What flash holds: Prefs7 live_mask, the playlists' names and teams (Prefs9),
// Prefs13 and the new copy, all zero until a league past 15 is picked, and two
// more settings a restore changes: the favorites and one applied after the
// playlists.
struct Flash {
  uint16_t live7{0};
  char names[kListMax][kListNameMax]{};
  uint16_t teams[kListMax]{};
  uint8_t count{0};
  std::vector<TeamRef> favs;
  int later{0};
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
  // The playlists as parsed from a request, their teams as bits of favs.
  void set_playlists(const std::vector<ListDef> &defs) {
    std::vector<std::string> to;
    memset(this->teams, 0, sizeof(this->teams));
    for (size_t n = 0; n < defs.size(); n++) {
      to.push_back(defs[n].name);
      this->teams[n] = list_mask(defs[n].teams, this->favs);
    }
    this->set_names(to);
  }
  // The favorites, and the playlists' teams moved with them (remap_lists_).
  void set_favs(const std::vector<TeamRef> &to) {
    for (uint8_t n = 0; n < this->count; n++)
      this->teams[n] = remap_mask(this->teams[n], this->favs, to);
    this->favs = to;
  }
};

// What ESPHome's sync() writes: each saved setting in the order it was first
// saved, a later save of it in the same place.
enum class Pref { FAVS, LIVE7, LISTS9, LISTS13, LATER, NEW };
struct Writes {
  std::vector<std::pair<Pref, Flash>> items;
  void save(Pref what, const Flash &now) {
    for (auto &i : this->items)
      if (i.first == what) {
        i.second = now;
        return;
      }
    this->items.emplace_back(what, now);
  }
  // The first n of them reach flash. fail: that one doesn't.
  void run(Flash &f, size_t n, int fail = -1) const {
    for (size_t i = 0; i < std::min(n, this->items.size()); i++) {
      const Flash &from = this->items[i].second;
      if ((int) i == fail)
        continue;
      switch (this->items[i].first) {
        case Pref::FAVS:
          f.favs = from.favs;
          break;
        case Pref::LIVE7:
          f.live7 = from.live7;
          break;
        case Pref::LISTS9:
          memcpy(f.names, from.names, sizeof(f.names));
          memcpy(f.teams, from.teams, sizeof(f.teams));
          f.count = from.count;
          break;
        case Pref::LISTS13:
          memcpy(f.lists13, from.lists13, sizeof(f.lists13));
          f.sum13 = from.sum13;
          break;
        case Pref::LATER:
          f.later = from.later;
          break;
        case Pref::NEW:
          f.p = from.p;
          break;
      }
    }
  }
};

// One request or restore, its settings in the order they are applied. A
// nullptr, an empty favs or a 0 leaves that one alone.
struct Change {
  const char *what;
  std::vector<TeamRef> favs;
  const char *live;
  const char *lists;
  int later;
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
  f.set_playlists(defs);
  memcpy(f.lists13, to, sizeof(to));
  f.sum13 = list_names_sum(f.names, f.count);
}
// Its writes for a change, in the order set_favorites_, set_live_mask_ and
// set_lists_ have on dev.
Writes writes(Flash now, const Change &c) {
  Writes w;
  if (!c.favs.empty()) {
    now.set_favs(c.favs);
    w.save(Pref::FAVS, now);
    w.save(Pref::LIVE7, now);  // favorites 5 to 16 share it
    w.save(Pref::LISTS9, now);
  }
  if (c.live != nullptr) {
    now.live7 = (uint16_t) (live_mask_from_keys(c.live) & kKnown);
    w.save(Pref::LIVE7, now);
  }
  if (c.lists != nullptr) {
    set_lists(now, c.lists);
    w.save(Pref::LISTS9, now);
    w.save(Pref::LISTS13, now);
  }
  if (c.later != 0) {
    now.later = c.later;
    w.save(Pref::LATER, now);
  }
  return w;
}
}  // namespace old_fw

// This firmware, writing flash in the order of gameday.cpp's set_favorites_,
// set_live_mask_, set_lists_ and write_prefs_. writes: the power goes after
// that many.
namespace new_fw {
constexpr int kAll = 99;
void old_lists(Flash &now) {
  for (uint8_t n = 0; n < kListMax; n++)
    now.lists13[n] = (uint16_t) now.p.lists[n];
  now.sum13 = list_names_sum(now.names, now.count);
}
// write_prefs_: what w holds already, and with the mark the picks around it.
Writes write_prefs(const Writes &w, Flash now, bool mark) {
  if (!mark)
    return w;
  Writes out;
  now.p.pending = 1;
  out.items.emplace_back(Pref::NEW, now);
  Writes rest = w;
  now.live7 = (uint16_t) now.p.live;
  rest.save(Pref::LIVE7, now);
  old_lists(now);
  rest.save(Pref::LISTS13, now);
  now.p.pending = 0;
  rest.save(Pref::NEW, now);
  out.items.insert(out.items.end(), rest.items.begin(), rest.items.end());
  return out;
}
// load_leagues_: the picks in memory, and whether they have to be saved.
LeaguePrefs load(const Flash &f, bool *save = nullptr) {
  LeaguePrefs p = f.p;
  const bool todo = league_prefs_load(
      p, f.live7, f.sum13 == list_names_sum(f.names, f.count) ? f.lists13 : nullptr, f.names, f.count);
  if (save != nullptr)
    *save = todo;
  return p;
}
LeaguePrefs boot(Flash &f, int writes = kAll) {
  Flash now = f;
  bool save = false;
  now.p = load(f, &save);
  if (save)
    write_prefs({}, now, true).run(f, writes);
  return now.p;
}
Writes writes(Flash now, const Change &c) {
  now.p = load(now);
  Writes w;
  bool mark = false;
  if (!c.favs.empty()) {
    now.set_favs(c.favs);
    w.save(Pref::FAVS, now);
    w.save(Pref::LIVE7, now);
    w.save(Pref::LISTS9, now);
  }
  if (c.live != nullptr) {
    LeaguePrefs to = now.p;
    to.live = live_mask_after(to.live, live_mask_from_keys(c.live));
    mark = mark || league_prefs_mark(now.p, to);
    now.p = to;
    now.live7 = (uint16_t) now.p.live;
    w.save(Pref::LIVE7, now);
  }
  if (c.lists != nullptr) {
    const std::vector<ListDef> defs = parse_lists(c.lists, kFavMax);
    LeaguePrefs to = now.p;
    for (size_t n = 0; n < kListMax; n++)
      to.lists[n] = n < defs.size() ? list_leagues_after(defs, n, now.name_list(), now.p.lists) : 0;
    now.set_playlists(defs);
    league_prefs_name(to, now.names, now.count);
    mark = mark || league_prefs_mark(now.p, to);
    now.p = to;
    w.save(Pref::LISTS9, now);
    old_lists(now);
    w.save(Pref::LISTS13, now);
  }
  if (c.later != 0) {
    now.later = c.later;
    w.save(Pref::LATER, now);
  }
  return write_prefs(w, now, mark);
}
void set_live(Flash &f, const std::string &keys, int n = kAll) {
  boot(f);
  writes(f, {"", {}, keys.c_str(), nullptr, 0}).run(f, n);
}
void set_lists(Flash &f, const std::string &text, int n = kAll) {
  boot(f);
  writes(f, {"", {}, nullptr, text.c_str(), 0}).run(f, n);
}
}  // namespace new_fw

// A panel on the release: Live games and three playlists with sports.
static Flash release_panel() {
  Flash f;
  f.live7 = (uint16_t) (NFL | NHL | NWSL);
  old_fw::set_lists(f, "Sunday=@lg:nfl;Hockey=@lg:nhl,@lg:nba;Teams=nfl:6;Soccer=@lg:nwsl");
  return f;
}

static bool same(const LeaguePrefs &a, const LeaguePrefs &b) { return memcmp(&a, &b, sizeof(a)) == 0; }
static bool wide(const LeaguePrefs &p) { return league_prefs_mark(p, p); }

// Where every saved copy stands after a start: the next one has nothing to
// save, and the old copies have what they can hold of the picks.
static void check_settled(const Flash &f) {
  bool save = true;
  const LeaguePrefs p = new_fw::load(f, &save);
  CHECK(!save && f.p.pending == 0 && p.count == f.count);
  CHECK(f.live7 == (uint16_t) p.live);
  const bool names = f.sum13 == list_names_sum(f.names, f.count);
  for (uint8_t n = 0; n < kListMax; n++)
    CHECK((names ? f.lists13[n] : 0) == (uint16_t) p.lists[n]);
  CHECK(wide(p) == wide(f.p));
  if (wide(p))
    CHECK(names && same(p, f.p));
}

static void test_update() {
  Flash f = release_panel();
  CHECK(f.lists13[0] == NFL && f.lists13[1] == (NHL | NBA) && f.lists13[2] == 0 && f.lists13[3] == NWSL);
  LeaguePrefs p = new_fw::boot(f);
  CHECK(p.live == (NFL | NHL | NWSL));
  CHECK(p.lists[0] == NFL && p.lists[1] == (NHL | NBA) && p.lists[2] == 0 && p.lists[3] == NWSL && p.lists[4] == 0);
  // From the old copies, which hold it all: nothing is written.
  const Flash was = release_panel();
  CHECK(same(f.p, LeaguePrefs{}) && f.live7 == was.live7 && f.sum13 == was.sum13);
  CHECK(memcmp(f.lists13, was.lists13, sizeof(f.lists13)) == 0);
  check_settled(f);
  CHECK(old_fw::live(f) == (NFL | NHL | NWSL) && old_fw::list(f, 1) == (NHL | NBA) && old_fw::list(f, 3) == NWSL);

  // A panel that never picked anything, one with golf's bit from before golf
  // was left out, and playlists whose sports belong to other names.
  Flash none;
  p = new_fw::boot(none);
  CHECK(p.live == 0 && p.count == 0 && p.lists[0] == 0);
  Flash golf;
  golf.live7 = (uint16_t) (PGA | MLB);
  CHECK(new_fw::boot(golf).live == MLB);
  golf.live7 = (uint16_t) PGA;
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
  // The power goes during that start's own writes: the next one ends the same.
  for (int writes = 0; writes <= 4; writes++) {
    Flash cut = f;
    cut.live7 = (uint16_t) MLB;
    old_fw::set_lists(cut, "New=@lg:mlb;Teams=nfl:6;Sunday=@lg:nfl,@lg:nba");
    Flash whole = cut;
    const LeaguePrefs want = new_fw::boot(whole);
    new_fw::boot(cut, writes);
    CHECK(same(new_fw::boot(cut), want) && want.live == MLB && want.lists[1] == L40);
    check_settled(cut);
  }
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

// Two playlists of one name: after a change on older firmware neither gets
// league 40 back, since it could be the other's. With no change both keep theirs.
static void test_shared_name() {
  Flash f = release_panel();
  new_fw::set_lists(f, "Sunday=@lg:nfl,@lg:madeup;Sunday=@lg:nhl;Soccer=@lg:nwsl,@lg:madeup");
  LeaguePrefs p = new_fw::boot(f);
  CHECK(p.lists[0] == (NFL | L40) && p.lists[1] == NHL && p.lists[2] == (NWSL | L40));
  check_settled(f);
  struct { const char *lists; LeagueMask want[3]; } cases[] = {
      {"Sunday=@lg:nhl;Soccer=@lg:nwsl", {NHL, NWSL | L40, 0}},                       // the first one deleted
      {"Sunday=@lg:nhl;Sunday=@lg:nfl;Soccer=@lg:nwsl", {NHL, NFL, NWSL | L40}},       // traded places
      {"Soccer=@lg:nwsl;Sunday=@lg:nhl;Sunday=@lg:nfl", {NWSL | L40, NHL, NFL}},       // moved
  };
  for (const auto &c : cases) {
    Flash back = f;
    old_fw::set_lists(back, c.lists);
    p = new_fw::boot(back);
    CHECK(p.lists[0] == c.want[0] && p.lists[1] == c.want[1] && p.lists[2] == c.want[2]);
    check_settled(back);
  }
  // A change to Live games alone leaves the playlists as they were.
  Flash live = f;
  live.live7 = (uint16_t) MLB;
  p = new_fw::boot(live);
  CHECK(p.lists[0] == (NFL | L40) && p.lists[1] == NHL && p.lists[2] == (NWSL | L40));
}

// The new copy is written only for a league past 15, in any pick before or
// after the change.
static void test_mark() {
  LeaguePrefs none{}, low{};
  low.live = 0xFFFF;
  for (LeagueMask &l : low.lists)
    l = 0xFFFF;
  CHECK(!league_prefs_mark(none, none) && !league_prefs_mark(none, low) && !league_prefs_mark(low, low));
  for (const LeagueMask high : {(LeagueMask) 0x10000, L40, (LeagueMask) 0x8000000000000000}) {
    LeaguePrefs p = low;
    p.live |= high;
    CHECK(league_prefs_mark(p, low) && league_prefs_mark(low, p));
    for (uint8_t n = 0; n < kListMax; n++) {
      p = low;
      p.lists[n] = high;
      CHECK(league_prefs_mark(p, none) && league_prefs_mark(none, p));
    }
  }
}

// The power goes after each write of a change. With leagues 0 to 15 alone the
// writes are dev's, and so is what the next start has after each of them.
static void test_power_cuts() {
  const std::vector<TeamRef> favs = {{0, 6}, {4, 13}, {3, 9}, {2, 7}};
  const std::string lists = "Sunday=nfl:6,@lg:nfl;Hockey=nhl:9,@lg:nhl,@lg:nba;Teams=mlb:13;Soccer=@lg:nwsl";
  Flash start;
  start.favs = favs;
  start.live7 = (uint16_t) (NFL | NHL | NWSL);
  start.later = 1;
  old_fw::set_lists(start, lists);
  CHECK(start.teams[0] == 1 && start.teams[1] == 4 && start.teams[2] == 2 && start.teams[3] == 0);
  // The same picks on a panel that had league 40 once: the new copy it left
  // behind, with other sports for the same playlists, is not read.
  Flash left = start;
  new_fw::set_live(left, "mlb,madeup");
  new_fw::set_lists(left, "Sunday=@lg:mlb;Hockey=@lg:mlb;Teams=@lg:mlb;Soccer=@lg:mlb");
  new_fw::set_live(left, "mlb");
  new_fw::set_live(left, "nfl,nhl,nwsl");
  new_fw::set_lists(left, lists);
  CHECK(left.p.live == MLB && left.p.lists[0] == MLB && left.p.lists[3] == MLB && left.p.pending == 0);
  CHECK(left.live7 == start.live7 && memcmp(left.lists13, start.lists13, sizeof(left.lists13)) == 0);

  const std::vector<TeamRef> other = {{2, 7}, {4, 13}, {0, 12}};
  const std::vector<Change> today = {
      {"live", {}, "nba,mlb", nullptr, 0},
      {"live, auto", {}, "", nullptr, 0},
      {"teams and sports under the same name", {}, nullptr,
       "Sunday=mlb:13,@lg:mlb;Hockey=nhl:9,@lg:nhl,@lg:nba;Teams=mlb:13;Soccer=@lg:nwsl", 0},
      {"rename", {}, nullptr, "Sundays=nfl:6,@lg:nfl;Hockey=nhl:9,@lg:nhl,@lg:nba;Teams=mlb:13;Soccer=@lg:nwsl", 0},
      {"delete", {}, nullptr, "Hockey=nhl:9,@lg:nhl,@lg:nba;Teams=mlb:13;Soccer=@lg:nwsl", 0},
      {"add", {}, nullptr,
       "Sunday=nfl:6,@lg:nfl;Hockey=nhl:9,@lg:nhl,@lg:nba;Teams=mlb:13;Soccer=@lg:nwsl;Night=@lg:mlb", 0},
      {"move", {}, nullptr, "Hockey=nhl:9,@lg:nhl,@lg:nba;Sunday=nfl:6,@lg:nfl;Teams=mlb:13;Soccer=@lg:nwsl", 0},
      {"restore, other playlists", other, "nba", "Hockey=nba:7,@lg:nba;Night=mlb:13,@lg:mlb,@lg:nhl", 5},
      {"restore, the same names", other, "nba",
       "Sunday=nfl:12,@lg:nfl,@lg:mlb;Hockey=nba:7,@lg:nba;Teams=mlb:13;Soccer=@lg:nwsl,@lg:nba", 5},
  };
  for (const Flash &from : {start, left}) {
    for (const Change &c : today) {
      const Writes dev = old_fw::writes(from, c), ours = new_fw::writes(from, c);
      CHECK(ours.items.size() == dev.items.size());
      for (size_t i = 0; i < std::min(ours.items.size(), dev.items.size()); i++)
        CHECK(ours.items[i].first == dev.items[i].first);
      for (size_t n = 0; n <= ours.items.size(); n++) {
        Flash there = from, here = from;
        dev.run(there, n);
        ours.run(here, n);
        const LeaguePrefs p = new_fw::boot(here);
        CHECK(here.favs == there.favs && here.later == there.later && here.count == there.count);
        CHECK(memcmp(here.names, there.names, sizeof(here.names)) == 0);
        CHECK(memcmp(here.teams, there.teams, sizeof(here.teams)) == 0);
        CHECK(here.live7 == there.live7 && here.sum13 == there.sum13);
        CHECK(memcmp(here.lists13, there.lists13, sizeof(here.lists13)) == 0);
        CHECK(p.live == old_fw::live(there) && same(here.p, from.p));
        for (uint8_t k = 0; k < kListMax; k++)
          CHECK(p.lists[k] == old_fw::list(there, k));
        check_settled(here);
      }
    }
  }

  // With league 40 in it, before or after: marked first, and from there on
  // Live games' picks are whole. The favorites never go to flash before it.
  Flash with = start;
  new_fw::set_lists(with, "Sunday=nfl:6,@lg:nfl,@lg:madeup;Hockey=nhl:9,@lg:nhl;Teams=mlb:13;Soccer=@lg:nwsl");
  const Change in = {"restore", other, "nba,madeup", "Hockey=nba:7,@lg:nba;Night=mlb:13,@lg:mlb,@lg:madeup", 5};
  const Change out = {"restore", other, "nba", "Hockey=nba:7,@lg:nba;Night=mlb:13,@lg:mlb", 5};
  for (const auto &[from, c] : {std::pair<Flash, Change>{start, in}, {with, out}, {with, in}}) {
    const Writes w = new_fw::writes(from, c);
    const LeaguePrefs before = new_fw::load(from);
    CHECK(w.items.size() == 7 && w.items[0].first == Pref::NEW && w.items.back().first == Pref::NEW);
    Flash whole = from;
    w.run(whole, new_fw::kAll);
    for (size_t n = 0; n <= w.items.size(); n++) {
      Flash cut = from;
      w.run(cut, n);
      const LeaguePrefs p = new_fw::boot(cut);
      CHECK(p.live == (n == 0 ? before.live : whole.p.live));
      CHECK((cut.favs == other) == (n >= 2));
      // The playlists are the fourth write: with the new ones there, so are their sports.
      if (n == 0 || n >= 4)
        CHECK(memcmp(p.lists, n == 0 ? before.lists : whole.p.lists, sizeof(p.lists)) == 0);
      check_settled(cut);
    }
  }
}

// The way out: the last league past 15 goes, from Live games, from a playlist
// or with its playlist. Marked, old copies, final write, and a cut after each
// loads right. The next save is dev's own again.
static void test_last_one_gone() {
  const std::string lists = "Sunday=@lg:nfl;Hockey=@lg:nhl,@lg:nba;Teams=nfl:6;Soccer=@lg:nwsl";
  struct Way {
    const char *live, *had;  // the picks with league 40 in them
    Change out;
  };
  const std::vector<Way> ways = {
      {"nfl,madeup", nullptr, {"live", {}, "nba", nullptr, 0}},
      {"madeup", nullptr, {"live, to auto", {}, "", nullptr, 0}},
      {nullptr,
       "Sunday=@lg:nfl,@lg:madeup;Hockey=@lg:nhl;Teams=nfl:6;Soccer=@lg:nwsl",
       {"sport", {}, nullptr, "Sunday=@lg:mlb;Hockey=@lg:nhl;Teams=nfl:6;Soccer=@lg:nwsl", 0}},
      {nullptr,
       "Hockey=@lg:nhl;Soccer=@lg:nwsl;Sunday=@lg:madeup",
       {"its playlist", {}, nullptr, "Hockey=@lg:mlb;Soccer=@lg:nwsl", 0}},
      {"nfl,madeup",
       "Sunday=@lg:nfl,@lg:madeup;Hockey=@lg:nhl",
       {"restore", {{2, 7}}, "nba", "Night=@lg:mlb;Hockey=@lg:nba", 5}},
  };
  for (const Way &way : ways) {
    Flash f = release_panel();
    if (way.live != nullptr)
      new_fw::set_live(f, way.live);
    if (way.had != nullptr)
      new_fw::set_lists(f, way.had);
    const LeaguePrefs before = new_fw::load(f);
    CHECK(wide(before) && same(before, f.p));
    const Writes w = new_fw::writes(f, way.out);
    // The mark, what the change saved with both old copies among it, the final write.
    size_t old = 0;
    for (size_t i = 0; i < w.items.size(); i++) {
      old += w.items[i].first == Pref::LIVE7 || w.items[i].first == Pref::LISTS13;
      const bool ends = i == 0 || i + 1 == w.items.size();
      CHECK((w.items[i].first == Pref::NEW) == ends && (!ends || w.items[i].second.p.pending == (i == 0)));
    }
    CHECK(old == 2);
    Flash gone = f;
    w.run(gone, new_fw::kAll);
    const LeaguePrefs after = new_fw::load(gone);
    CHECK(!wide(after) && !wide(gone.p) && gone.p.pending == 0);
    check_settled(gone);
    size_t named = 0;  // the writes until the playlists have their new names
    for (size_t i = 0; i < w.items.size(); i++)
      if (w.items[i].first == Pref::LISTS9)
        named = i + 1;
    for (size_t n = 0; n <= w.items.size(); n++) {
      Flash cut = f;
      w.run(cut, n);
      const LeaguePrefs p = new_fw::boot(cut);
      CHECK(p.live == (n == 0 ? before.live : after.live));
      if (n == 0 || n >= named)
        CHECK(same(p, n == 0 ? before : after));
      CHECK(n == 0 || !wide(p));
      check_settled(cut);
      // Two cuts in a row: during the start after the first one, too.
      for (int m = 0; m <= 4; m++) {
        Flash twice = f;
        w.run(twice, n);
        new_fw::boot(twice, m);
        CHECK(same(new_fw::boot(twice), p));
        check_settled(twice);
      }
    }
    // From there on a save is dev's, and leaves the new copy alone.
    for (const Change &next : {Change{"", {}, "mls,nhl", nullptr, 0}, Change{"", {}, nullptr, lists.c_str(), 0},
                               Change{"", {{4, 13}}, "nfl", lists.c_str(), 7}}) {
      const Writes ours = new_fw::writes(gone, next), dev = old_fw::writes(gone, next);
      CHECK(ours.items.size() == dev.items.size());
      for (size_t i = 0; i < std::min(ours.items.size(), dev.items.size()); i++)
        CHECK(ours.items[i].first == dev.items[i].first);
      Flash there = gone, here = gone;
      dev.run(there, new_fw::kAll);
      ours.run(here, new_fw::kAll);
      const LeaguePrefs p = new_fw::boot(here);
      CHECK(same(here.p, gone.p) && p.live == old_fw::live(there));
      for (uint8_t k = 0; k < kListMax; k++)
        CHECK(p.lists[k] == old_fw::list(there, k));
      check_settled(here);
    }
  }
}

// A write that fails with the rest written: the new copy is saved marked
// after it, and the next start keeps the change.
static void test_failed_write() {
  for (const char *live : {"nba", "nba,madeup", ""}) {
    Flash f = release_panel();
    new_fw::boot(f);
    const Change c = {"", {}, live, "Sunday=@lg:mlb;Hockey=@lg:nhl;Teams=nfl:6;Soccer=@lg:nwsl", 0};
    const Writes w = new_fw::writes(f, c);
    for (size_t i = 0; i < w.items.size(); i++) {
      if (w.items[i].first != Pref::LIVE7 && w.items[i].first != Pref::LISTS13)
        continue;
      Flash failed = f;
      w.run(failed, new_fw::kAll, (int) i);
      failed.p = w.items.back().second.p;
      failed.p.pending = 1;
      const LeaguePrefs p = new_fw::boot(failed);
      CHECK(p.live == live_mask_from_keys(live) && p.lists[0] == MLB && p.lists[1] == NHL && p.lists[3] == NWSL);
      check_settled(failed);
    }
  }
}

// The leaderboards keep 32 bits. A league past them has none.
static void test_leaderboards() {
  CHECK(league_bit32(League::PGA) == PGA && league_bit32(League::MADEUP) == 0 && league_bit32(League::MADEOFF) == 0);
  CHECK(league_bit32((League) 31) == 0x80000000 && league_bit32((League) 32) == 0 && league_bit32((League) 42) == 0);
  LeaderboardsText t;
  CHECK(parse_leaderboards("golf:pga,madeup", t) && t.on == PGA);
  CHECK(t.skipped == std::vector<std::string>{"golf:madeup"});
}

// A league picked on other firmware that this one has no row for.
static void test_missing_league() {
  CHECK(missing_leagues(NFL | PGA | L40 | L41) == L41 && game_leagues(NFL | PGA | L40 | L41) == (NFL | L40));
  Flash f = release_panel();
  f.p = new_fw::boot(f);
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
  CHECK(scan_league_bits((uint8_t) Mode::LIVE, NFL | L40 | L41) == (NFL | L40));  // 41 has no row here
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
  CHECK(!sport_list_teams_only(playing, V40));  // read whole
  CHECK(sport_list_teams_only(NFL, V40));       // read for its teams alone
  // A team in it moves the finals rotation's key only when it is read for that team.
  const std::vector<TeamRef> madeup = {{V40, 6}};
  CHECK(sport_list_finals_key(0, playing, madeup) == 0 && sport_list_finals_key(0, NFL, madeup) != 0);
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

// The panel's clock for recap.h, here UTC.
static struct tm utc_tm(int64_t epoch) {
  time_t t = (time_t) epoch;
  struct tm tm {};
  gmtime_r(&t, &tm);
  return tm;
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
  recap_absorb(days, {f, n}, {}, 0, noon);
  CHECK(recap_count(days, V40) == 1);
  const RecapCards cards = recap_cards(days, L40, false, noon, utc_tm);
  CHECK(cards.size() == 2 && cards[0].kind == RecapKind::HEADER && cards[1].kind == RecapKind::FINAL);
  CHECK(cards.size() == 2 && days[cards[1].day].league == V40);
  CHECK(recap_cards(days, L40 | NFL, false, noon, utc_tm).size() == 4);
  CHECK(recap_cards(days, NFL, false, noon, utc_tm).size() == 2);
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
  f.p = new_fw::boot(f);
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
  recap_absorb(days, {fin}, {}, 0, noon);
  CHECK(recap_cards(days, L36 | L40, false, noon, utc_tm).size() == 2);
  CHECK(recap_cards(days, L36, false, noon, utc_tm).empty());
}

int main() {
  test_update();
  test_step_back_live();
  test_step_back_lists();
  test_shared_name();
  test_mark();
  test_power_cuts();
  test_last_one_gone();
  test_failed_write();
  test_leaderboards();
  test_missing_league();
  test_scan();
  test_playlist();
  test_backup();
  test_finals();
  test_switched_off();
  printf("many leagues: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
