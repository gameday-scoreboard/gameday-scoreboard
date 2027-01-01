// The settings backup (components/gameday/settings_doc.h): the document GET
// /gameday/settings writes from the state, and the checks POST
// /gameday/settings makes before it applies anything.
#include <ArduinoJson.h>

#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "fx_names_stub.h"
#include "owner_keys.h"
#include "settings_doc.h"

using namespace espn;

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

// A release build showing two panels wide in one row; gameday-common.yaml
// builds it to drive up to four wide and two rows. It is the panel the
// settings fixture was saved from.
SettingsTarget full_target() {
  SettingsTarget t;
  t.name = "gameday-a1b2c3";
  t.fav_max = 16;
  t.panels = 2;
  t.max_panels = 4;
  t.max_rows = 2;
  t.autoupd = true;
  t.beta = true;
  t.brightness = true;
  t.scroll = true;
  return t;
}

SettingsImport import(const std::string &json, const SettingsTarget &t = full_target()) {
  JsonDocument doc;
  SettingsImport in;
  if (deserializeJson(doc, json)) {
    in.error = "test: the JSON doesn't parse";
    return in;
  }
  parse_settings(doc.as<JsonVariantConst>(), t, in);
  return in;
}

const SetOp *find(const SettingsImport &in, SetKind kind) {
  for (const auto &op : in.ops)
    if (op.kind == kind)
      return &op;
  return nullptr;
}

bool skipped(const SettingsImport &in, const std::string &what) {
  for (const auto &s : in.skipped)
    if (s == what)
      return true;
  return false;
}

// Refused: an error, and nothing to apply.
void refused(const std::string &json, const char *why) {
  SettingsImport in = import(json);
  SCHECK(!in.error.empty() && in.ops.empty() && in.brightness < 0 && in.scroll < 0, "%s was accepted: %s", why,
         json.c_str());
}

// The export of the state fixture is the settings fixture, key for key, and
// every key in it is a set key or one of the backup's own.
void test_export() {
  JsonDocument state, fixture, out;
  SCHECK(!deserializeJson(state, slurp("fixtures/api/state.json")), "fixtures/api/state.json doesn't parse");
  SCHECK(!deserializeJson(fixture, slurp("fixtures/api/settings.json")), "fixtures/api/settings.json doesn't parse");
  settings_from_state(state.as<JsonObjectConst>(), 0, 128, 10, out);
  std::string got, want;
  serializeJson(out, got);
  serializeJson(fixture, want);
  SCHECK(got == want,
         "the export of fixtures/api/state.json isn't fixtures/api/settings.json (the companion apps read it):\n"
         "  got  %s\n  want %s",
         got.c_str(), want.c_str());

  std::set<std::string> set_keys(std::begin(kSetKeys), std::end(kSetKeys));
  for (JsonPairConst p : out.as<JsonObjectConst>()) {
    std::string k = p.key().c_str();
    bool own = k == "schema" || k == "version" || k == "name" || k == "brightness" || k == "speed";
    SCHECK(own || set_keys.count(k), "the export writes %s, which POST /gameday/set doesn't take", k.c_str());
  }
  // Every set key but the remote's four slots (favs has them) is exported,
  // and the ones that only do something once (set_key_once), like fxlist,
  // and the secrets (set_key_secret).
  for (const char *k : kSetKeys) {
    std::string key = k;
    bool slot = key.size() == 4 && key.compare(0, 3, "fav") == 0;
    SCHECK(slot || set_key_once(k) || set_key_secret(k) || !owner_key(k) || !out[k].isNull(),
           "the export leaves out %s; add it to settings_from_state", k);
    SCHECK(!set_key_secret(k) || out[k].isNull(), "the export writes the secret %s", k);
  }
  SCHECK(out["fxlist"].isNull(), "the export keeps which effect playlist plays");

  // An empty slot between two favorites, a live list of its own, and a build
  // without the numbers or a panel layout. With no favorite picked the
  // state's live list is every league; the backup keeps the panel's own.
  JsonDocument s2, out2;
  deserializeJson(s2, R"({"favs":[{"l":"nfl","id":6},{},{"l":"mlb","id":15},{},{}],
    "live":["nfl","ncaa","mlb","mls","epl","nba","wnba","mcbb","nhl"],"live_auto":false,"panels":0,
    "tz_name":"US Eastern","tz_auto":false})");
  LeagueMask mask = league_bit(League::MLB) | league_bit(League::NHL);
  settings_from_state(s2.as<JsonObjectConst>(), mask, -1, -1, out2);
  std::string got2;
  serializeJson(out2, got2);
  SCHECK(got2 ==
             R"({"schema":1,"favs":["nfl:6","","mlb:15"],"live":["mlb","nhl"],"tz":"US Eastern","tzauto":false})",
         "export with an empty slot: %s", got2.c_str());

  // A square says its rows; one row writes none, as before there were rows.
  for (int rows : {1, 2}) {
    JsonDocument s3, out3;
    s3["panels"] = 2;
    s3["rows"] = rows;
    settings_from_state(s3.as<JsonObjectConst>(), 0, -1, -1, out3);
    SCHECK(out3["panels"] == 2 && (rows == 2 ? out3["rows"] == 2 : out3["rows"].isNull()),
           "export of %d rows: panels %d, rows %d", rows, out3["panels"] | 0, out3["rows"] | 0);
  }
}

void test_types() {
  for (const char *k : kSetKeys)
    SCHECK(set_key_once(k) || set_key_secret(k) || setting_type(k) != SettingType::NONE,
           "set key %s has no type in settings_doc.h's setting_type", k);
  SCHECK(setting_type("brightness") == SettingType::NONE, "brightness is not a set key");
}

// The fixture comes back whole: nothing refused or left out, every set key
// in it an op, in kSetKeys order.
void test_round_trip() {
  SettingsImport in = import(slurp("fixtures/api/settings.json"));
  SCHECK(in.error.empty(), "the settings fixture was refused: %s", in.error.c_str());
  SCHECK(in.skipped.empty(), "the settings fixture left out %zu keys, the first %s", in.skipped.size(),
         in.skipped.empty() ? "" : in.skipped[0].c_str());
  // Every set key but fav1 to fav4, which favs covers, and the ones that
  // only do something once (set_key_once)
  size_t want = sizeof(kSetKeys) / sizeof(kSetKeys[0]) - 4;
  for (const char *k : kSetKeys)
    want -= set_key_once(k) || set_key_secret(k) || !owner_key(k) ? 1 : 0;
  SCHECK(in.ops.size() == want, "the fixture gives %zu ops, not %zu", in.ops.size(), want);
  SCHECK(in.brightness == 128 && in.scroll == 10, "brightness %d speed %d", in.brightness, in.scroll);
  SCHECK(!in.restart, "the same panel count restarts the panel");
  SCHECK(!in.ops.empty() && in.ops[0].kind == SetKind::MODE && in.ops[0].value == 4, "the first op isn't the mode");
  const SetOp *favs = find(in, SetKind::FAVS);
  SCHECK(favs != nullptr && favs->teams.size() == 3 && favs->teams[1].id == 251, "favs came back wrong");
  const SetOp *tz = find(in, SetKind::TZ);
  SCHECK(tz != nullptr && std::string(kTimezones[tz->value].name) == "US Central", "the time zone came back wrong");
  const SetOp *live = find(in, SetKind::LIVE);
  SCHECK(live != nullptr && live->mask == 0, "an empty live list isn't auto");
  const SetOp *start = find(in, SetKind::NIGHT_START);
  SCHECK(start != nullptr && start->value == 23 * 60, "nightstart came back wrong");
  const SetOp *url = find(in, SetKind::MSGURL);
  SCHECK(url != nullptr && url->text == "http://homeassistant.local:8123/local/gameday.txt", "msgurl came back wrong");

  // Every value, not only the ones above: each op is what POST /gameday/set
  // makes of the same value, and a switch is the fixture's own true or false.
  JsonDocument fx;
  deserializeJson(fx, slurp("fixtures/api/settings.json"));
  size_t j = 0;
  for (const char *key : kSetKeys) {
    std::string k = key;
    // fav1 to fav4: favs has them
    if ((k.size() == 4 && k.compare(0, 3, "fav") == 0 && k != "favs") || set_key_once(key) || set_key_secret(key) ||
        !owner_key(key))
      continue;
    JsonVariantConst v = fx[key];
    SCHECK(!v.isNull(), "the fixture has no %s", key);
    if (v.isNull() || j >= in.ops.size())
      continue;
    const SetOp &got = in.ops[j++];
    std::string text;
    switch (setting_type(key)) {
      case SettingType::BOOL:
        text = v.as<bool>() ? "1" : "0";
        SCHECK(got.on == v.as<bool>(), "%s came back %d, the fixture has %d", key, got.on, v.as<bool>());
        break;
      case SettingType::INT:
        text = std::to_string(v.as<int>());
        break;
      case SettingType::TEXT:
        text = v.as<const char *>();
        break;
      case SettingType::LIST: {
        for (JsonVariantConst e : v.as<JsonArrayConst>())
          text += (text.empty() ? "" : ",") + std::string(e.as<const char *>());
        break;
      }
      case SettingType::PLAYLISTS:
        text = "Sundays=nfl:6,@d:0,@t:11:00-23:00,@only,@today:0,@c:blue,@i:star,@lg:nfl;College=ncaa:251,ncaa:2294";
        break;
      case SettingType::CARDS:
        text = "next:1,clock:0,countdown:1,custom:1,message:1,picture:1,gameleaders:1,top25:1,schedule:1,"
               "seasonrecap:1,news:0,weather:1,gamedaycard:0,golf:1";
        break;
      case SettingType::FX_PLAYLISTS:
        text = "Party=Matrix|Party|200|100|30,Plasma Ball|Sunset|128|128|15,@shuffle;Calm=Drift|Ocean|64|128|300";
        break;
      case SettingType::NONE:
        break;
    }
    SetOp want;
    SCHECK(parse_set(k, text, want, 16), "%s=%s isn't a set request the panel takes", key, text.c_str());
    bool same = got.kind == want.kind && got.value == want.value && got.on == want.on && got.slot == want.slot &&
                got.mask == want.mask && got.team == want.team && got.teams == want.teams &&
                got.text == want.text && got.ymd == want.ymd;
    SCHECK(same, "%s came back as op %d (value %d, text '%s'), not as %s=%s makes it", key, (int) got.kind, got.value,
           got.text.c_str(), key, text.c_str());
  }
  SCHECK(j == in.ops.size(), "%zu ops checked of %zu", j, in.ops.size());
  // A few by what they mean, not by what the set request makes of them.
  const SetOp *night_end = find(in, SetKind::NIGHT_END);
  SCHECK(night_end != nullptr && night_end->value == 7 * 60, "nightend came back wrong");
  const SetOp *list = find(in, SetKind::LIST);
  SCHECK(list != nullptr && list->value == 2, "list came back wrong");
  const SetOp *celebrate = find(in, SetKind::CELEBRATE);
  SCHECK(celebrate != nullptr && celebrate->value == 2, "celebrate came back wrong");
  const SetOp *cddate = find(in, SetKind::CD_DATE);
  SCHECK(cddate != nullptr && cddate->ymd == 20261225u, "cddate came back as %u", cddate ? cddate->ymd : 0);
  const SetOp *nick = find(in, SetKind::NICK);
  SCHECK(nick != nullptr && nick->text == "Living room", "nick came back wrong");
  const SetOp *hook = find(in, SetKind::HOOK);
  SCHECK(hook != nullptr && hook->text == "http://192.168.1.20:1880/gameday", "hook came back wrong");
  int remotes = 0;
  for (const auto &op : in.ops)
    remotes += op.kind == SetKind::REMOTE;
  SCHECK(remotes == 4, "%d of the remote's 4 buttons came back", remotes);

  // The document's order doesn't matter.
  SettingsImport b = import(R"({"schema":1,"name":"gameday-a1b2c3","panels":1,"rotate":5,"mode":4})");
  SCHECK(b.error.empty() && b.ops.size() == 3 && b.ops[0].kind == SetKind::MODE && b.ops[1].kind == SetKind::ROTATE &&
             b.ops[2].kind == SetKind::PANELS,
         "ops aren't in kSetKeys order");
  SCHECK(b.restart, "two panels to one doesn't restart the panel");

  SettingsImport empty = import(R"({"schema":1})");
  SCHECK(empty.error.empty() && empty.ops.empty() && empty.skipped.empty(), "a document with only its schema");
}

void test_favs() {
  // The remote's slots keep their teams: an empty slot stays empty.
  SettingsImport in = import(R"({"schema":1,"favs":["nfl:6","","mlb:15","none"]})");
  const SetOp *f = find(in, SetKind::FAVS);
  SCHECK(in.error.empty() && f != nullptr && f->teams.size() == 4 && f->teams[0].id == 6 && f->teams[1].id == 0 &&
             f->teams[2].id == 15 && f->teams[3].id == 0,
         "an empty favorite slot moved the teams after it");
  // A team this firmware doesn't have empties its slot and is listed.
  in = import(R"({"schema":1,"favs":["nfl:6","epl:999999","mlb:15"]})");
  f = find(in, SetKind::FAVS);
  SCHECK(in.error.empty() && f != nullptr && f->teams.size() == 3 && f->teams[1].id == 0 && f->teams[2].id == 15,
         "an unknown favorite wasn't left as an empty slot");
  SCHECK(skipped(in, "favs=epl:999999"), "the unknown favorite isn't listed");
  in = import(R"({"schema":1,"favs":["xfl:5"]})");
  SCHECK(in.error.empty() && skipped(in, "favs=xfl:5"), "a league this firmware doesn't know isn't listed");
  in = import(R"({"schema":1,"favs":[]})");
  f = find(in, SetKind::FAVS);
  SCHECK(in.error.empty() && f != nullptr && f->teams.empty(), "an empty list doesn't clear the favorites");
  // One team in two slots (older pages and fav1..fav4 allowed it): the
  // panel's own backup still restores, with the second slot empty.
  in = import(R"({"schema":1,"favs":["nfl:6","mlb:15","nfl:6"]})");
  f = find(in, SetKind::FAVS);
  SCHECK(in.error.empty() && f != nullptr && f->teams.size() == 3 && f->teams[0].id == 6 && f->teams[1].id == 15 &&
             f->teams[2].id == 0,
         "a favorite listed twice didn't restore with the second slot empty");
  refused(R"({"schema":1,"favs":["dallas"]})", "a favorite that isn't a team");
  refused(R"({"schema":1,"favs":"nfl:6"})", "favs as text");
  refused(R"({"schema":1,"favs":[6]})", "favs as numbers");
  // Past FAV_MAX: the first 16 come back, the rest are listed.
  std::string seventeen = R"({"schema":1,"favs":[)";
  for (int i = 0; i < 16; i++)
    seventeen += std::string(i ? "," : "") + "\"\"";
  in = import(seventeen + R"(,"nfl:6"]})");
  f = find(in, SetKind::FAVS);
  SCHECK(in.error.empty() && f != nullptr && f->teams.size() == 16 && skipped(in, "favs=nfl:6"),
         "a 17th favorite wasn't left out and listed");
}

void test_refused() {
  refused("[]", "a list");
  refused(R"("hello")", "text");
  refused(R"({"mode":4})", "no schema");
  refused(R"({"schema":"1","mode":4})", "schema as text");
  refused(R"({"schema":0})", "schema 0");
  SettingsImport newer = import(R"({"schema":2,"mode":4})");
  SCHECK(newer.error.find("newer firmware") != std::string::npos, "schema 2 says: %s", newer.error.c_str());

  // Wrong types
  refused(R"({"schema":1,"mode":"4"})", "mode as text");
  refused(R"({"schema":1,"down":1})", "a switch as a number");
  refused(R"({"schema":1,"down":"true"})", "a switch as text");
  refused(R"({"schema":1,"tz":1})", "tz as an index");
  refused(R"({"schema":1,"live":"nfl"})", "live as text");
  refused(R"({"schema":1,"rotate":2.5})", "a fraction");
  refused(R"({"schema":1,"brightness":"128"})", "brightness as text");

  // Out of range, where a single set would clamp: left out and listed, the
  // rest applied (newer firmware may take more).
  const char *const out_of_range[] = {
      R"({"schema":1,"mode":6,"down":false})",       R"({"schema":1,"mode":-1,"down":false})",
      R"({"schema":1,"rotate":0,"down":false})",     R"({"schema":1,"lockon":121,"down":false})",
      R"({"schema":1,"release":10,"down":false})",   R"({"schema":1,"msgevery":31,"down":false})",
      R"({"schema":1,"nightlevel":0,"down":false})", R"({"schema":1,"nightlevel":256,"down":false})",
      R"({"schema":1,"collide":2,"down":false})",    R"({"schema":1,"panels":5,"down":false})",
      R"({"schema":1,"panels":0,"down":false})",     R"({"schema":1,"brightness":0,"down":false})",
      R"({"schema":1,"brightness":256,"down":false})", R"({"schema":1,"speed":21,"down":false})",
      R"({"schema":1,"speed":0,"down":false})"};
  for (const char *doc : out_of_range) {
    SettingsImport in = import(doc);
    SCHECK(in.error.empty() && in.ops.size() == 1 && in.ops[0].kind == SetKind::DOWN && in.skipped.size() == 1 &&
               in.brightness < 0 && in.scroll < 0 && !in.restart,
           "out of range wasn't left out alone: %s (error '%s', %zu ops, %zu left out)", doc, in.error.c_str(),
           in.ops.size(), in.skipped.size());
  }
  SCHECK(skipped(import(R"({"schema":1,"mode":6})"), "mode=6"), "mode=6 isn't listed");
  SCHECK(skipped(import(R"({"schema":1,"speed":21})"), "speed=21"), "speed=21 isn't listed");
  {
    // A backup from the old 1 to 10 scale: its "scroll" is listed and left
    // out, so the panel keeps its own Scroll Speed (scroll_speed.h).
    SettingsImport old = import(R"({"schema":1,"version":"v2026.11.7","scroll":5,"down":false})");
    SCHECK(old.error.empty() && old.scroll < 0 && skipped(old, "scroll") && old.ops.size() == 1,
           "an old-scale scroll: error '%s', scroll %d, %zu ops", old.error.c_str(), old.scroll, old.ops.size());
    SettingsImport both = import(R"({"schema":1,"scroll":5,"speed":14})");
    SCHECK(both.error.empty() && both.scroll == 14, "speed with an old scroll beside it gave %d", both.scroll);
    SCHECK(import(R"({"schema":1,"speed":1})").scroll == 1 && import(R"({"schema":1,"speed":20})").scroll == 20,
           "the ends of the scale don't restore");
  }
  {
    // An After the game choice from newer firmware is left out, not a refusal;
    // a lead out of range is left out rather than clamped.
    SettingsImport in = import(R"({"schema":1,"after":"fireworks","wake":true,"wakelead":300})");
    SCHECK(in.error.empty() && skipped(in, "after=fireworks") && skipped(in, "wakelead=300") && in.ops.size() == 1 &&
               in.ops[0].kind == SetKind::WAKE && in.ops[0].on,
           "after=fireworks: error '%s', %zu ops", in.error.c_str(), in.ops.size());
    SettingsImport fx = import(R"({"schema":1,"after":"effects"})");
    const SetOp *fx_after = find(fx, SetKind::AFTER);
    SCHECK(fx_after != nullptr && fx_after->value == (int) After::EFFECTS, "after=effects restores");
    SettingsImport ok = import(R"({"schema":1,"after":"clock","wakelead":45})");
    const SetOp *after = find(ok, SetKind::AFTER);
    const SetOp *lead = find(ok, SetKind::WAKE_LEAD);
    SCHECK(after != nullptr && after->value == (int) After::CLOCK && lead != nullptr && lead->value == 45,
           "after=clock and wakelead=45 restore");
  }
  {
    // Team records during games: a word from newer firmware is left out and
    // listed, the rest of the file still restores.
    SettingsImport in = import(R"({"schema":1,"records":"dimmed","winbar":false})");
    SCHECK(in.error.empty() && skipped(in, "records=dimmed") && in.ops.size() == 1 &&
               in.ops[0].kind == SetKind::WINBAR,
           "records=dimmed: error '%s', %zu ops", in.error.c_str(), in.ops.size());
    SettingsImport ok = import(R"({"schema":1,"records":"never"})");
    const SetOp *never = find(ok, SetKind::RECORDS);
    SCHECK(never != nullptr && never->value == (int) RecordsLive::NEVER, "records=never restores");
  }
  {
    // Team up comes back; a word from newer firmware is left out and listed,
    // and so is a team word somebody wrote into the file.
    SettingsImport in = import(R"({"schema":1,"teamup":"split"})");
    const SetOp *split = find(in, SetKind::TEAM_UP);
    SCHECK(split != nullptr && split->value == (int) TeamUp::SPLIT, "teamup=split restores");
    SettingsImport odd = import(R"({"schema":1,"teamup":"wall","teamword":"upstairs"})");
    SCHECK(odd.error.empty() && skipped(odd, "teamup=wall") && skipped(odd, "teamword") && odd.ops.empty(),
           "teamup=wall: error '%s', %zu ops", odd.error.c_str(), odd.ops.size());
  }

  refused(R"({"schema":1,"brightness":40,"speed":"5"})", "a good brightness with a bad speed");

  // Values the panel doesn't take
  refused(R"({"schema":1,"fav2":"dallas"})", "a slot that isn't a team");
  refused(R"({"schema":1,"nightstart":"25:00"})", "nightstart 25:00");
  refused(R"({"schema":1,"nightend":"7am"})", "nightend 7am");

  // One bad key refuses the good ones with it.
  refused(R"({"schema":1,"mode":4,"favs":["nfl:6"],"down":"yes"})", "a document with one bad key");
}

// What newer firmware or another build has is left out and listed; the rest
// is applied.
void test_left_out() {
  SettingsImport in = import(R"({"schema":1,"team":"nfl:999999","mode":1,"sparkle":true,"tz":"Mars/Olympus",
    "live":["nfl","xfl"],"fav1":"nba:999999","created":"2027-01-01"})");
  SCHECK(in.error.empty(), "refused: %s", in.error.c_str());
  SCHECK(skipped(in, "team"), "My team's team isn't listed as left out");
  SCHECK(skipped(in, "fav1=nba:999999") && find(in, SetKind::FAV_SLOT) == nullptr, "an unknown slot was applied");
  SCHECK(skipped(in, "sparkle") && skipped(in, "created"), "unknown keys aren't listed");
  SCHECK(skipped(in, "tz=Mars/Olympus") && find(in, SetKind::TZ) == nullptr, "an unknown time zone was applied");
  {
    const SettingsImport rots = import(R"({"schema":1,"rots":"A=clock|30,standings|30"})");
    SCHECK(rots.error.empty() && skipped(rots, "rots=standings|30") && rots.skipped.size() == 1 &&
               find(rots, SetKind::ROTS) != nullptr,
           "a row of the rotation this firmware can't show isn't listed");
  }
  const SetOp *live = find(in, SetKind::LIVE);
  SCHECK(skipped(in, "live=xfl") && live != nullptr && live->mask == (1u << (uint8_t) League::NFL),
         "live wasn't kept to the leagues this firmware has");
  SCHECK(find(in, SetKind::MODE) != nullptr && find(in, SetKind::MODE)->value == 1, "mode wasn't applied");

  // Leaderboards: a sport or league this firmware lacks is left out and
  // listed, and golf still restores. A golf tour never restores into Live games.
  in = import(R"({"schema":1,"leaderboards":"golf:pga,f1;racing:f1","live":["pga","nhl"]})");
  const SetOp *lb = find(in, SetKind::LEADERBOARDS);
  SCHECK(in.error.empty() && lb != nullptr && (uint32_t) lb->value == league_bit32(League::PGA) &&
             lb->named == leaderboard_sport_mask(Sport::GOLF) && lb->refused.empty(),
         "golf didn't restore beside a sport from newer firmware: '%s'", in.error.c_str());
  SCHECK(skipped(in, "leaderboards=racing") && skipped(in, "leaderboards=golf:f1"), "the unknown sport and league aren't listed");
  live = find(in, SetKind::LIVE);
  SCHECK(skipped(in, "live=pga") && live != nullptr && live->mask == (1u << (uint8_t) League::NHL),
         "a golf tour went into Live games");
  in = import(R"({"schema":1,"leaderboards":"racing:f1","down":false})");
  SCHECK(in.error.empty() && find(in, SetKind::LEADERBOARDS) == nullptr && skipped(in, "leaderboards=racing") &&
             find(in, SetKind::DOWN) != nullptr,
         "a backup naming only an unknown sport refused the rest: '%s'", in.error.c_str());
  refused(R"({"schema":1,"leaderboards":["golf:pga"]})", "leaderboards as a list");
  // A backup from a panel with golf off still turns golf off here.
  in = import(R"({"schema":1,"leaderboards":"golf:"})");
  lb = find(in, SetKind::LEADERBOARDS);
  SCHECK(lb != nullptr && lb->value == 0 && lb->named == leaderboard_sport_mask(Sport::GOLF), "golf: didn't turn golf off");

  // The F1 and golf pages' scenes: one this firmware lacks is left out and
  // listed, and the scenes it has and the rest of the backup restore.
  in = import(R"({"schema":1,"rotate":30,"f1scenes":"track,newscene,battle","golfscenes":"newscene,golfer"})");
  SCHECK(in.error.empty() && find(in, SetKind::ROTATE) != nullptr, "an unknown scene refused the backup: '%s'",
         in.error.c_str());
  const SetOp *scenes = find(in, SetKind::F1_SCENES);
  SCHECK(skipped(in, "f1scenes=newscene") && scenes != nullptr && scenes->mask == 0x05,
         "f1scenes wasn't kept to the track map and the battle cam");
  scenes = find(in, SetKind::GOLF_SCENES);
  SCHECK(skipped(in, "golfscenes=newscene") && scenes != nullptr && scenes->mask == 0x02,
         "golfscenes wasn't kept to your golfer");
  SCHECK(in.skipped.size() == 2, "%d left out, expected the two unknown scenes", (int) in.skipped.size());
  // Only unknown scenes: the panel keeps its own.
  in = import(R"({"schema":1,"rotate":30,"f1scenes":"newscene","golfscenes":"one,two"})");
  SCHECK(in.error.empty() && find(in, SetKind::ROTATE) != nullptr && find(in, SetKind::F1_SCENES) == nullptr &&
             find(in, SetKind::GOLF_SCENES) == nullptr && skipped(in, "f1scenes=newscene") &&
             skipped(in, "golfscenes=one") && skipped(in, "golfscenes=two"),
         "a backup with only unknown scenes: '%s'", in.error.c_str());
  // UFC: a Fight cards choice from newer firmware, and fighters past the
  // panel's 8 or that it can't read, are left out and listed.
  in = import(R"({"schema":1,"rotate":30,"ufccards":"title"})");
  SCHECK(in.error.empty() && find(in, SetKind::ROTATE) != nullptr && find(in, SetKind::UFC_CARDS) == nullptr &&
             skipped(in, "ufccards=title") && in.skipped.size() == 1,
         "ufccards=title: '%s'", in.error.c_str());
  in = import(R"({"schema":1,"rotate":30,"ufcfighters":"1:A,2:B,3:C,2:B,4:D,5:E,6:F,7:G,8:H,9:I"})");
  const SetOp *fighters = find(in, SetKind::UFC_FIGHTERS);
  SCHECK(in.error.empty() && find(in, SetKind::ROTATE) != nullptr && fighters != nullptr &&
             fighters->text == "1:A,2:B,3:C,4:D,5:E,6:F,7:G,8:H" && skipped(in, "ufcfighters=9:I") &&
             in.skipped.size() == 1,
         "a ninth fighter: '%s'", in.error.c_str());
  in = import(R"({"schema":1,"rotate":30,"ufcfighters":"4285679:Israel Adesanya,x9:Newer,"})");
  fighters = find(in, SetKind::UFC_FIGHTERS);
  SCHECK(in.error.empty() && fighters != nullptr && fighters->text == "4285679:Israel Adesanya" &&
             skipped(in, "ufcfighters=x9:Newer") && in.skipped.size() == 1,
         "a fighter it can't read: '%s'", in.error.c_str());
  // None it can read: the panel keeps its own. None at all: it follows nobody.
  in = import(R"({"schema":1,"rotate":30,"ufcfighters":"x9:Newer"})");
  SCHECK(in.error.empty() && find(in, SetKind::ROTATE) != nullptr && find(in, SetKind::UFC_FIGHTERS) == nullptr,
         "only a fighter it can't read: '%s'", in.error.c_str());
  in = import(R"({"schema":1,"ufcfighters":""})");
  fighters = find(in, SetKind::UFC_FIGHTERS);
  SCHECK(in.error.empty() && fighters != nullptr && fighters->text.empty(), "no fighters didn't restore");
  refused(R"({"schema":1,"ufccards":1})", "ufccards as a number");
  // Text that isn't a list of scenes still refuses the document.
  refused(R"({"schema":1,"f1scenes":""})", "no scenes");
  refused(R"({"schema":1,"f1scenes":"track,"})", "a scene missing after the comma");
  refused(R"({"schema":1,"golfscenes":"newscene,,board"})", "a scene missing between commas");
  refused(R"({"schema":1,"golfscenes":"board,newscene,board"})", "a scene twice");

  // A golfer comes back with the name the backup carries after the id.
  in = import(R"({"schema":1,"favs":["nfl:6","pga:9478:Scottie Scheffler","pga:46046"]})");
  const SetOp *favs = find(in, SetKind::FAVS);
  SCHECK(in.error.empty() && favs != nullptr && favs->teams.size() == 3 && favs->names.size() == 3 &&
             favs->names[1] == "Scottie Scheffler" && favs->names[0].empty() && favs->names[2].empty(),
         "a golfer's name didn't restore: '%s'", in.error.c_str());
  JsonDocument state, out;
  deserializeJson(state, R"({"favs":[{"l":"nfl","id":6,"abbr":"DAL","name":"Dallas Cowboys"},
    {"l":"pga","id":9478,"name":"Scottie Scheffler","abbr":"Scheffler"},{"l":"pga","id":46046}]})");
  settings_from_state(state.as<JsonObjectConst>(), 0, -1, -1, out);
  SCHECK(out["favs"][0] == "nfl:6" && out["favs"][1] == "pga:9478:Scottie Scheffler" && out["favs"][2] == "pga:46046",
         "the backup's favs don't carry the golfer's name alone");

  // A backup from when My team was a mode comes back as Favorites.
  SettingsImport old = import(R"({"schema":1,"mode":0,"team":"nfl:6"})");
  const SetOp *old_mode = find(old, SetKind::MODE);
  SCHECK(old_mode != nullptr && old_mode->value == 4 && skipped(old, "team"),
         "My team's mode 0 didn't restore as Favorites");

  // A message list address this firmware can't read (newer firmware may take
  // another scheme or a longer one) is left out like a time zone it lacks.
  in = import(R"({"schema":1,"msgurl":"ftp://example.com/list.txt","down":false})");
  SCHECK(in.error.empty() && skipped(in, "msgurl=ftp://example.com/list.txt") && find(in, SetKind::MSGURL) == nullptr &&
             find(in, SetKind::DOWN) != nullptr,
         "an address this firmware can't read wasn't left out alone: '%s'", in.error.c_str());
  refused(R"({"schema":1,"msgurl":7})", "msgurl as a number");

  // The Between games list: a card from newer firmware is left out and
  // listed, the rest applied; a card the backup doesn't name stays as it is.
  in = import(R"({"schema":1,"cards":{"next":false,"standings":true,"news":true}})");
  const SetOp *cards = find(in, SetKind::CARDS);
  SCHECK(in.error.empty() && skipped(in, "cards=standings") && cards != nullptr &&
             cards->mask == (card_bit(Card::NEXT) | card_bit(Card::NEWS)) && cards->value == card_bit(Card::NEWS),
         "the cards list didn't come back as next off, news on: '%s'", in.error.c_str());
  in = import(R"({"schema":1,"cards":{"standings":true},"down":false})");
  SCHECK(in.error.empty() && skipped(in, "cards=standings") && find(in, SetKind::CARDS) == nullptr &&
             find(in, SetKind::DOWN) != nullptr,
         "a list naming only a card this firmware lacks wasn't left out alone");
  // A backup from before the list: the countdown's own key still restores it.
  in = import(R"({"schema":1,"countdown":false})");
  SCHECK(in.error.empty() && find(in, SetKind::COUNTDOWN) != nullptr && find(in, SetKind::CARDS) == nullptr,
         "a backup from before the list didn't restore the countdown");
  refused(R"({"schema":1,"cards":["next"]})", "cards as a list");
  refused(R"({"schema":1,"cards":{"next":1}})", "a card as a number");

  // A bar or demo build: no update switches, no panel layout, no numbers.
  SettingsTarget bare;
  in = import(R"({"schema":1,"autoupd":true,"beta":true,"panels":2,"brightness":40,"speed":3,"down":false})", bare);
  SCHECK(in.error.empty() && in.ops.size() == 1 && find(in, SetKind::DOWN) != nullptr, "bare build applied %zu ops",
         in.ops.size());
  SCHECK(skipped(in, "autoupd") && skipped(in, "beta") && skipped(in, "panels") && skipped(in, "brightness=40") &&
             skipped(in, "speed=3"),
         "a bare build didn't list what it can't take");
  SCHECK(in.brightness < 0 && in.scroll < 0 && !in.restart, "a bare build kept numbers it can't set");
  // Still checked when the build can't take them.
  refused(R"({"schema":1,"brightness":"900"})", "brightness as text on any build");
}

// The nickname and the panel layout are the panel's own: a file saved from
// another panel leaves them as they are and says so, one from this panel
// (after a factory reset) brings them back.
void test_other_panel() {
  std::string other = slurp("fixtures/api/settings.json");
  size_t at = other.find("gameday-a1b2c3");
  SCHECK(at != std::string::npos, "the settings fixture has no name");
  if (at != std::string::npos)
    other.replace(at, 14, "gameday-ffffff");
  SettingsTarget t = full_target();
  SettingsImport in = import(other, t);
  SCHECK(in.error.empty() && in.skipped.empty(), "another panel's file: '%s', %zu left out", in.error.c_str(),
         in.skipped.size());
  SCHECK(find(in, SetKind::NICK) == nullptr && find(in, SetKind::PANELS) == nullptr && !in.restart,
         "another panel's nickname or layout was applied");
  SCHECK(find(in, SetKind::ADDR) == nullptr, "another panel's address was applied");
  // The same count of panels has nothing to keep, so only the nickname and
  // the address are listed.
  SCHECK(in.kept.size() == 2 && in.kept[0] == "nick" && in.kept[1] == "addr", "kept %zu, the first %s", in.kept.size(),
         in.kept.empty() ? "" : in.kept[0].c_str());
  SCHECK(find(in, SetKind::MODE) != nullptr && find(in, SetKind::FAVS) != nullptr, "the owner's settings didn't come");
  // A nickname and address the same as this panel's aren't listed.
  t.nick = "Living room";
  t.addr = "scoreboard";
  in = import(other, t);
  SCHECK(in.error.empty() && in.kept.empty(), "the same nickname was listed as kept");
  // A 64x64 panel's file onto a 128x64 one keeps its two panels.
  in = import(R"({"schema":1,"name":"gameday-ffffff","panels":1,"down":false})");
  SCHECK(in.error.empty() && in.kept.size() == 1 && in.kept[0] == "panels" && !in.restart &&
             find(in, SetKind::PANELS) == nullptr && in.ops.size() == 1,
         "another panel's layout: %zu kept, %zu ops", in.kept.size(), in.ops.size());
  // No name says nothing about where the file came from: kept too.
  in = import(R"({"schema":1,"panels":1,"nick":"Kitchen"})");
  SCHECK(in.error.empty() && in.kept.size() == 2 && in.ops.empty() && !in.restart, "a file with no name: %zu kept",
         in.kept.size());
  // This panel's own file, after a reset: both come back.
  in = import(R"({"schema":1,"name":"gameday-a1b2c3","panels":1,"nick":"Kitchen"})");
  SCHECK(in.error.empty() && in.kept.empty() && in.restart && find(in, SetKind::NICK) != nullptr &&
             find(in, SetKind::NICK)->text == "Kitchen" && find(in, SetKind::PANELS) != nullptr,
         "this panel's own file didn't restore its nickname and layout");
  in = import(R"({"schema":1,"name":"gameday-a1b2c3","addr":"Den.local"})");
  SCHECK(in.error.empty() && find(in, SetKind::ADDR) != nullptr && find(in, SetKind::ADDR)->text == "den",
         "this panel's own file didn't restore its address");
  in = import(R"({"schema":1,"name":"gameday-a1b2c3","addr":"den tv","down":false})");
  SCHECK(in.error.empty() && skipped(in, "addr=den tv") && find(in, SetKind::ADDR) == nullptr && in.ops.size() == 1,
         "an address the panel can't have wasn't left out");
  // Kept or not, a value of the wrong type still refuses the file, and a
  // layout out of range is still left out.
  refused(R"({"schema":1,"name":"gameday-ffffff","panels":"2"})", "another panel's layout as text");
  refused(R"({"schema":1,"name":"gameday-ffffff","nick":5})", "another panel's nickname as a number");
  in = import(R"({"schema":1,"name":"gameday-ffffff","panels":5})");
  SCHECK(in.error.empty() && skipped(in, "panels=5") && in.kept.empty(), "a fifth panel wasn't left out");

  // Shapes: "panels" wide by "rows", and no "rows" is one row. This panel
  // is two wide in one row.
  in = import(R"({"schema":1,"name":"gameday-a1b2c3","panels":2,"rows":2})");
  const SetOp *shape = find(in, SetKind::PANELS);
  SCHECK(in.error.empty() && in.skipped.empty() && shape != nullptr && shape->value == 2 && shape->mask == 2 &&
             in.restart,
         "this panel's own two rows of two didn't come back");
  in = import(R"({"schema":1,"name":"gameday-a1b2c3","panels":4})");
  shape = find(in, SetKind::PANELS);
  SCHECK(in.error.empty() && shape != nullptr && shape->value == 4 && shape->mask == 1 && in.restart,
         "this panel's own four wide didn't come back");
  in = import(R"({"schema":1,"name":"gameday-a1b2c3","panels":2,"rows":1})");
  SCHECK(in.error.empty() && in.skipped.empty() && !in.restart, "the shape it already has restarted the panel");
  // The same width in two rows is another panel's shape: kept, not applied.
  in = import(R"({"schema":1,"name":"gameday-ffffff","panels":2,"rows":2})");
  SCHECK(in.error.empty() && in.kept.size() == 1 && in.kept[0] == "panels" && find(in, SetKind::PANELS) == nullptr,
         "another panel's two rows: %zu kept", in.kept.size());
  // Not shapes: two rows of four, two rows of one, three rows.
  for (const char *bad : {R"({"schema":1,"name":"gameday-a1b2c3","panels":4,"rows":2})",
                          R"({"schema":1,"name":"gameday-a1b2c3","panels":1,"rows":2})",
                          R"({"schema":1,"name":"gameday-a1b2c3","panels":2,"rows":3})"}) {
    in = import(bad);
    SCHECK(in.error.empty() && in.skipped.size() == 1 && find(in, SetKind::PANELS) == nullptr && !in.restart,
           "%s: not left out", bad);
  }
  refused(R"({"schema":1,"name":"gameday-a1b2c3","panels":2,"rows":"2"})", "rows as text");

  // What a screen two rows tall shows: "game" or "scores". A change restarts
  // a screen that has two rows; one row keeps it for later and carries on.
  // A word from newer firmware is left out and listed.
  SettingsTarget square = full_target();
  square.rows = 2;
  in = import(R"({"schema":1,"big":"scores"})", square);
  SCHECK(in.error.empty() && in.restart && find(in, SetKind::BIG) != nullptr && find(in, SetKind::BIG)->value == 1,
         "big scores on two rows: %s, restart %d", in.error.c_str(), in.restart);
  in = import(R"({"schema":1,"big":"game"})", square);
  SCHECK(in.error.empty() && !in.restart && find(in, SetKind::BIG) != nullptr && find(in, SetKind::BIG)->value == 0,
         "big game where it is game already: %s, restart %d", in.error.c_str(), in.restart);
  in = import(R"({"schema":1,"big":"scores"})");
  SCHECK(in.error.empty() && !in.restart && find(in, SetKind::BIG) != nullptr, "big scores on one card: %s, restart %d",
         in.error.c_str(), in.restart);
  SettingsTarget strip = full_target();
  strip.panels = 4;
  in = import(R"({"schema":1,"big":"scores"})", strip);
  SCHECK(in.error.empty() && in.restart && find(in, SetKind::BIG) != nullptr, "big scores on four in a row: %s, restart %d",
         in.error.c_str(), in.restart);
  in = import(R"({"schema":1,"big":"wall","down":false})", square);
  SCHECK(in.error.empty() && skipped(in, "big=wall") && find(in, SetKind::BIG) == nullptr && !in.restart,
         "big with a word this firmware has no layout for: %s", in.error.c_str());
  refused(R"({"schema":1,"big":1})", "big as a number");

  // Serpentine is how this panel's rows are cabled, so it comes back like the
  // shape: from this panel's own file only, and a change restarts a screen of
  // two rows. Another panel's (or a file with no name) is kept out and listed
  // when it differs.
  in = import(R"({"schema":1,"name":"gameday-a1b2c3","serpentine":true})", square);
  SCHECK(in.error.empty() && in.restart && find(in, SetKind::SERPENTINE) != nullptr &&
             find(in, SetKind::SERPENTINE)->on && in.kept.empty(),
         "own serpentine on two rows: %s, restart %d", in.error.c_str(), in.restart);
  in = import(R"({"schema":1,"name":"gameday-a1b2c3","serpentine":true})");
  SCHECK(in.error.empty() && !in.restart && find(in, SetKind::SERPENTINE) != nullptr,
         "own serpentine on one row: %s, restart %d", in.error.c_str(), in.restart);
  SettingsTarget square_serp = square;
  square_serp.serpentine = true;
  in = import(R"({"schema":1,"name":"gameday-a1b2c3","serpentine":true})", square_serp);
  SCHECK(in.error.empty() && !in.restart && find(in, SetKind::SERPENTINE) != nullptr,
         "own serpentine where it is on already: restart %d", in.restart);
  in = import(R"({"schema":1,"name":"gameday-ffffff","serpentine":true,"down":false})", square);
  SCHECK(in.error.empty() && !in.restart && find(in, SetKind::SERPENTINE) == nullptr && in.kept.size() == 1 &&
             in.kept[0] == "serpentine" && find(in, SetKind::DOWN) != nullptr,
         "another panel's serpentine: %zu kept, restart %d", in.kept.size(), in.restart);
  in = import(R"({"schema":1,"serpentine":false})", square);
  SCHECK(in.error.empty() && in.kept.empty() && find(in, SetKind::SERPENTINE) == nullptr,
         "a file with no name and the same serpentine: %zu kept", in.kept.size());
  refused(R"({"schema":1,"name":"gameday-a1b2c3","serpentine":1})", "serpentine as a number");
  SettingsTarget no_layout = full_target();
  no_layout.panels = no_layout.max_panels = 0;
  in = import(R"({"schema":1,"name":"gameday-a1b2c3","serpentine":true})", no_layout);
  SCHECK(in.error.empty() && skipped(in, "serpentine") && find(in, SetKind::SERPENTINE) == nullptr,
         "serpentine on a build with no panel layout: %s", in.error.c_str());
  // A build that drives one row leaves a square's backup out.
  SettingsTarget row = full_target();
  row.max_rows = 1;
  in = import(R"({"schema":1,"name":"gameday-a1b2c3","panels":2,"rows":2})", row);
  SCHECK(in.error.empty() && skipped(in, "panels=2x2") && find(in, SetKind::PANELS) == nullptr,
         "two rows onto a one-row build wasn't left out");
}

// The same start and end would leave the schedule on and never running: the
// end is left out, and the panel keeps its own.
void test_night_hours() {
  SettingsImport in = import(R"({"schema":1,"night":true,"nightstart":"23:00","nightend":"23:00"})");
  SCHECK(in.error.empty() && skipped(in, "nightend=23:00") && find(in, SetKind::NIGHT_END) == nullptr &&
             find(in, SetKind::NIGHT_START) != nullptr && find(in, SetKind::NIGHT) != nullptr,
         "the same start and end wasn't left out: '%s'", in.error.c_str());
  in = import(R"({"schema":1,"nightstart":"22:00","nightend":"06:30"})");
  SCHECK(in.error.empty() && in.skipped.empty() && find(in, SetKind::NIGHT_END) != nullptr &&
             find(in, SetKind::NIGHT_END)->value == 6 * 60 + 30,
         "good hours didn't come back");
}

// Effect playlists come back as fxlists= text: the defaults filled in, the
// seconds snapped to a step, the extras, a separator in a name and the name
// "None" left out and listed, a wrong type refusing the document.
void test_fx_playlists() {
  SettingsImport in = import(R"({"schema":1,"fxlists":[
    {"n":"Party","shuffle":true,"fx":[{"e":"Matrix"},{"e":"Drift","p":"Sunset","s":1,"i":2,"w":50},{"e":"Bad|Name"}]},
    {"n":" ; "},{"n":"None"},{"n":"B","fx":[]},{"n":"C"},{"n":"D","shuffle":false},{"n":"E"}]})");
  SCHECK(in.error.empty(), "refused: %s", in.error.c_str());
  const SetOp *fx = find(in, SetKind::FX_LISTS);
  SCHECK(fx != nullptr && fx->text == "Party=Matrix||128|128|15,Drift|Sunset|1|2|45,@shuffle;B=;C=;D=",
         "fxlists came back as %s", fx != nullptr ? fx->text.c_str() : "nothing");
  std::string skipped;
  for (const auto &s : in.skipped)
    skipped += s + " ";
  SCHECK(skipped == "fxlists=Party:Bad|Name fxlists= fxlists=None fxlists=E ", "skipped: %s", skipped.c_str());
  std::string nine;
  for (int i = 0; i < 9; i++)
    nine += std::string(i ? "," : "") + "{\"e\":\"Matrix\"}";
  in = import(R"({"schema":1,"fxlists":[{"n":"Nine","fx":[)" + nine + "]}]}");
  SCHECK(in.skipped.size() == 1 && in.skipped[0] == "fxlists=Nine:Matrix", "the ninth effect isn't left out");
  refused(R"({"schema":1,"fxlists":{"n":"Party"}})", "effect playlists as an object");
  refused(R"({"schema":1,"fxlists":[{"n":"Party","fx":[{"e":5}]}]})", "an effect as a number");
  refused(R"({"schema":1,"fxlists":[{"n":"Party","fx":[{"e":"Matrix","s":"fast"}]}]})", "speed as text");
  refused(R"({"schema":1,"fxlists":[{"n":"Party","fx":[{"e":"Matrix","i":300}]}]})", "intensity past 255");
  refused(R"({"schema":1,"fxlists":[{"n":"Party","shuffle":1}]})", "shuffle as a number");
  in = import(R"({"schema":1,"fxlists":[{"n":"Disco","shuffle":true,"fx":[{"e":"Matrix"}],"was":"Party"},{"n":"New","was":""}]})");
  fx = find(in, SetKind::FX_LISTS);
  SCHECK(fx != nullptr && fx->text == "Disco=Matrix||128|128|15,@shuffle,@was:Party;New=,@was:", "was came back as %s",
         fx != nullptr ? fx->text.c_str() : "nothing");
  refused(R"({"schema":1,"fxlists":[{"n":"Party","was":1}]})", "was as a number");
  // Which one plays isn't a setting (set_key_once): a document naming one
  // plays nothing and lists it as left out.
  in = import(R"({"schema":1,"fxlist":2})");
  SCHECK(in.error.empty() && find(in, SetKind::FX_LIST) == nullptr && in.skipped.size() == 1 &&
             in.skipped[0] == "fxlist",
         "fxlist in a backup should be left out");
  // A secret written into a backup by hand is left out the same way.
  in = import(R"({"schema":1,"flkey":"abc123","flrad":3})");
  SCHECK(in.error.empty() && find(in, SetKind::FL_KEY) == nullptr && in.skipped.size() == 1 &&
             in.skipped[0] == "flkey" && find(in, SetKind::FL_RADIUS) != nullptr,
         "flkey in a backup should be left out");
  in = import(R"({"schema":1,"wxkey":"abc123","wxsrc":1})");
  SCHECK(in.error.empty() && find(in, SetKind::WXKEY) == nullptr && in.skipped.size() == 1 &&
             in.skipped[0] == "wxkey" && find(in, SetKind::WXSRC) != nullptr,
         "wxkey in a backup should be left out");
}

// Playlists come back by name and team, as lists= text in the order given.
void test_playlists() {
  SettingsImport in = import(R"({"schema":1,"lists":[{"n":"Pros","t":["nfl:6","mlb:999999"]},{"n":" ; ","t":["nfl:6"]},
    {"n":"Sun=day;s","t":[]}],"list":2})");
  SCHECK(in.error.empty(), "refused: %s", in.error.c_str());
  const SetOp *lists = find(in, SetKind::LISTS);
  SCHECK(lists != nullptr && lists->text == "Pros=nfl:6,@lg;Sundays=,@lg", "lists came back as %s",
         lists != nullptr ? lists->text.c_str() : "nothing");
  SCHECK(skipped(in, "lists=Pros:mlb:999999") && skipped(in, "lists="), "an unknown team or a nameless playlist isn't listed");
  SCHECK(find(in, SetKind::LIST) != nullptr && find(in, SetKind::LIST)->value == 2, "list wasn't applied");
  std::string many = R"({"schema":1,"lists":[)";
  for (int i = 0; i <= kListMax; i++)
    many += std::string(i ? "," : "") + R"({"n":"P)" + std::to_string(i) + R"(","t":[]})";
  in = import(many + "]}");
  SCHECK(in.error.empty() && skipped(in, "lists=P16"), "the playlist past kListMax isn't listed");
  in = import(R"({"schema":1,"list":17})");
  SCHECK(skipped(in, "list=17") && find(in, SetKind::LIST) == nullptr, "a list past 16 was applied");
  refused(R"({"schema":1,"lists":"Pros=nfl:6"})", "lists as text");
  refused(R"({"schema":1,"lists":[{"n":"Pros"}]})", "a playlist with no teams list");
  refused(R"({"schema":1,"lists":[{"n":"Pros","t":["cowboys"]}]})", "a playlist team that isn't a team");
  refused(R"({"schema":1,"lists":[{"n":"Pros","t":[6]}]})", "a playlist team as a number");

  // The sport row playing, by its word; one this firmware has no row for is listed.
  in = import(R"({"schema":1,"list":0,"sport":"basketball"})");
  SCHECK(in.error.empty() && find(in, SetKind::SPORT) != nullptr && find(in, SetKind::SPORT)->value == 3,
         "sport wasn't applied");
  in = import(R"({"schema":1,"sport":"racing"})");
  SCHECK(in.error.empty() && skipped(in, "sport=racing") && find(in, SetKind::SPORT) == nullptr,
         "a sport this firmware doesn't know wasn't listed");
  refused(R"({"schema":1,"sport":3})", "sport as a number");
  JsonDocument st, out;
  deserializeJson(st, R"({"sport":"hockey"})");
  settings_from_state(st.as<JsonObjectConst>(), 0, -1, -1, out);
  SCHECK(std::string(out["sport"] | "") == "hockey", "the export left the sport row out");
  // A sport row only plays in Favorite teams, and restoring one switches the
  // panel to that mode: a Live games backup has none, and an older Live games
  // backup that has one restores without it.
  JsonDocument live_st, live_out;
  deserializeJson(live_st, R"({"mode":5,"sport":"hockey"})");
  settings_from_state(live_st.as<JsonObjectConst>(), 0, -1, -1, live_out);
  SCHECK(live_out["sport"].isNull(), "a Live games export kept the sport row");
  in = import(R"({"schema":1,"mode":5,"sport":"hockey"})");
  SCHECK(in.error.empty() && find(in, SetKind::SPORT) == nullptr && find(in, SetKind::MODE) != nullptr &&
             find(in, SetKind::MODE)->value == 5,
         "a Live games backup's sport row would switch the mode");
  in = import(R"({"schema":1,"mode":4,"sport":"hockey"})");
  SCHECK(in.error.empty() && find(in, SetKind::SPORT) != nullptr, "a Favorite teams backup lost its sport row");
  // Saved during a schedule's hours, the backup has what the owner picked, not
  // the playlist the schedule put on. Modes: 4 Favorite teams, 5 Live games.
  auto during = [](const char *state, uint32_t sched) {
    JsonDocument s, o;
    deserializeJson(s, state);
    settings_from_state(s.as<JsonObjectConst>(), 0, -1, -1, o, sched);
    return std::to_string(o["mode"] | -1) + "," + std::to_string(o["list"] | -1) + "," + std::string(o["sport"] | "-");
  };
  const char *on = R"({"mode":4,"list":1,"sched":1,"sport":""})";
  std::string got = during(on, sched_backup(1, 1, false, 4, 5, {0, 0, 0}));
  SCHECK(got == "5,0,-", "Live games before the hours: saved %s", got.c_str());
  got = during(on, sched_backup(1, 1, false, 4, 4, {2, 0, 0}));
  SCHECK(got == "4,2,none", "another playlist before the hours: saved %s", got.c_str());
  got = during(on, sched_backup(1, 1, false, 4, 4, {0, 2, 0}));
  SCHECK(got == std::string("4,0,") + kSportKeys[1], "a sport row before the hours: saved %s", got.c_str());
  got = during(R"({"mode":5,"list":1,"sched":1,"sport":""})", sched_backup(1, 1, true, 5, 4, {2, 0, 0}));
  SCHECK(got == "5,2,-", "Live games picked during the hours: saved %s", got.c_str());
  got = during(R"({"mode":4,"list":2,"sched":1,"sport":""})", sched_backup(1, 2, false, 4, 5, {0, 0, 0}));
  SCHECK(got == "4,2,none", "another playlist picked during the hours: saved %s", got.c_str());
  got = during(R"({"mode":4,"list":1,"sched":0,"sport":""})", sched_backup(0, 1, false, 4, 5, {0, 0, 0}));
  SCHECK(got == "4,1,none", "no schedule on: saved %s", got.c_str());
  // A button-only team held in Favorite teams is the owner's pick during the
  // hours too (sched_other_): the backup keeps the mode and the playlist
  // Favorite teams goes back to, not the scheduled one.
  got = during(on, sched_backup(1, 1, true, 4, 5, {2, 0, 0}));
  SCHECK(got == "4,2,none", "a button-only team held during the hours: saved %s", got.c_str());
  // That backup restored on the same panel while the hours are still on: the
  // restored pick (2) lets go of the scheduled playlist (1). Kept on, the
  // tick reads 2 as picked during the hours and leaves the schedule off.
  in = import(R"({"schema":1,"mode":4,"list":2,"sport":"none"})");
  SCHECK(in.error.empty() && settings_picks(in), "a restored pick didn't count as one");
  SCHECK(sched_lets_go(settings_picks(in), 1, 2, false, 0, 0), "a restored playlist kept the schedule's marks");
  SCHECK(!schedule_step(1, 1, 2, false, false).start, "kept on, the hours would start again");
  SchedStep again = schedule_step(1, 0, 2, false, false);
  SCHECK(again.start && again.list == 1, "let go, the hours didn't start again");
  SCHECK(sched_lets_go(true, 1, 1, true, 0, 0), "Live games restored kept the schedule's marks");
  SCHECK(sched_lets_go(true, 1, 1, false, 3, 0), "a sport row restored kept the schedule's marks");
  SCHECK(sched_lets_go(true, 1, 1, false, 0, 2), "a tournament row restored kept the schedule's marks");
  // The device page renames the playlist picked by hand (3) while Weekend's
  // hours (2) are on: its post (app.js setRequest) sends every playlist and
  // list=3 to say which one plays now. That isn't a pick, so the schedule
  // keeps its marks, and the next tick in the hours leaves 3 on, as
  // favorites.md says ("What you pick yourself during the hours stays").
  in = import(R"({"schema":1,"lists":[{"n":"Every day","t":["nfl:6"],"lg":[]},)"
              R"({"n":"Weekend","t":["nfl:6"],"days":"06","lg":[]},{"n":"Sundays","t":["nfl:6"],"lg":[]}],"list":3})");
  SCHECK(in.error.empty() && find(in, SetKind::LIST) != nullptr, "the rename's list= was dropped: %s",
         in.error.c_str());
  SCHECK(!settings_picks(in), "a playlist rename counted as a pick");
  SCHECK(!sched_lets_go(settings_picks(in), 2, 3, false, 0, 0), "a playlist rename let go of the schedule");
  SchedSaved held{};
  held.applied = 2;
  SchedPanel hand{};
  hand.active = 3;
  hand.mode = (uint8_t) Mode::FAVORITES;
  SchedTick tick = schedule_tick(2, held, hand);
  SCHECK(tick.what == SchedDo::NOTHING, "kept, the hours took the hand pick back: %d", (int) tick.what);
  // What the bug did: with the marks cleared, the next tick starts Weekend over the hand pick.
  tick = schedule_tick(2, SchedSaved{}, hand);
  SCHECK(tick.what == SchedDo::START && tick.list == 2, "cleared marks didn't start the hours again");
  // Any other playlist edit (lists alone) isn't a pick either.
  in = import(R"({"schema":1,"lists":[{"n":"Weekend","t":["nfl:6"],"days":"06","lg":[]}]})");
  SCHECK(in.error.empty() && !settings_picks(in), "a playlist edit counted as a pick");
  // A backup has the playlists, list and the mode: restored during the
  // hours it is still the owner's pick and lets go.
  in = import(R"({"schema":1,"mode":4,"lists":[{"n":"Every day","t":["nfl:6"]},{"n":"Weekend","t":["nfl:6"],"days":"06"},)"
              R"({"n":"Sundays","t":["nfl:6"]}],"list":3,"sport":"none"})");
  SCHECK(in.error.empty() && settings_picks(in), "a backup with its playlists didn't count as a pick");
  SCHECK(sched_lets_go(settings_picks(in), 2, 3, false, 0, 0), "a restored backup kept the schedule's marks");
  // The export writes mode on every backup, so a restore always has it.
  JsonDocument bst, bout;
  deserializeJson(bst, R"({"mode":4,"list":3,"lists":[]})");
  settings_from_state(bst.as<JsonObjectConst>(), 0, -1, -1, bout);
  SCHECK(bout["mode"].is<int>(), "a backup left the mode out");
  in = import(R"({"schema":1,"rotate":3})");
  SCHECK(in.error.empty() && !settings_picks(in), "a backup that picks nothing counted as a pick");
  SCHECK(!sched_lets_go(settings_picks(in), 1, 2, false, 0, 0), "a backup that picks nothing let go of the schedule");
  // A backup from before backups kept the owner's pick, saved during the hours,
  // has the scheduled playlist (1) itself. Restored during them, the schedule
  // keeps what it goes back to (2): cleared, the next start would remember 1.
  in = import(R"({"schema":1,"mode":4,"list":1,"sport":"none"})");
  SCHECK(!sched_lets_go(settings_picks(in), 1, 1, false, 0, 0), "an older backup's scheduled playlist let go");
  SchedStep over = schedule_step(0, 1, 1, false, false);
  SCHECK(over.restore, "kept, the end of the hours didn't go back");
  SCHECK(!sched_lets_go(true, 0, 2, false, 0, 0), "nothing scheduled, nothing to let go");
  // The same older backup saved in Live games during the hours: Live games
  // with the scheduled playlist (1) under it. The schedule lets go, and
  // Favorite teams goes back to the earlier pick (2), so the next start
  // remembers 2, not the scheduled playlist.
  SCHECK(sched_lets_go(true, 1, 1, true, 0, 0), "Live games restored kept the schedule's marks");
  SchedBack keep = sched_let_go_playing(1, 1, 0, 0, {2, 0, 0});
  SCHECK(keep.list == 2 && keep.sport == 0, "Live games over the scheduled playlist kept it: %d", keep.list);
  keep = sched_let_go_playing(1, 1, 0, 0, {0, 3, 0});
  SCHECK(keep.list == 0 && keep.sport == 3, "the sport row before the hours was lost");
  keep = sched_let_go_playing(1, 2, 0, 0, {3, 0, 0});
  SCHECK(keep.list == 2, "a restored playlist gave way to the one before the hours");
  keep = sched_let_go_playing(1, 0, 3, 0, {2, 0, 0});
  SCHECK(keep.list == 0 && keep.sport == 3, "a restored sport row gave way");
  // Each playlist's options come back as their tokens (playlists.h ListOpt).
  in = import(R"({"schema":1,"lists":[{"n":"Sundays","t":["nfl:6"],"days":"0","start":"11:00","end":"23:00","only":true,"today":false},
    {"n":"Late","t":[],"days":"60","only":false},{"n":"Plain","t":["nfl:6"]}]})");
  SCHECK(in.error.empty(), "refused: %s", in.error.c_str());
  lists = find(in, SetKind::LISTS);
  SCHECK(lists != nullptr && lists->text == "Sundays=nfl:6,@d:0,@t:11:00-23:00,@only,@today:0,@lg;Late=,@d:06,@lg;Plain=nfl:6,@lg",
         "options came back as %s", lists != nullptr ? lists->text.c_str() : "nothing");
  in = import(R"({"schema":1,"lists":[{"n":"A","t":[],"days":"1","start":"25:00","end":"23:00"}]})");
  SCHECK(in.error.empty() && skipped(in, "lists=A:25:00-23:00") && find(in, SetKind::LISTS)->text == "A=,@d:1,@lg",
         "hours the panel can't read are left out and listed");
  refused(R"({"schema":1,"lists":[{"n":"A","t":[],"days":1}]})", "days as a number");
  refused(R"({"schema":1,"lists":[{"n":"A","t":[],"start":"11:00"}]})", "a start with no end");
  refused(R"({"schema":1,"lists":[{"n":"A","t":[],"only":"yes"}]})", "only as text");
  refused(R"({"schema":1,"lists":[{"n":"A","t":[],"today":1}]})", "today as a number");
  // Its color and icon (playlists.h kListColors, kListIcons) as their tokens.
  in = import(R"({"schema":1,"lists":[{"n":"A","t":["nfl:6"],"days":"0","color":"blue","icon":"star"},
    {"n":"B","t":[],"color":"plaid","icon":"heart"},{"n":"C","t":[],"color":"","icon":""}]})");
  SCHECK(in.error.empty(), "refused: %s", in.error.c_str());
  lists = find(in, SetKind::LISTS);
  SCHECK(lists != nullptr && lists->text == "A=nfl:6,@d:0,@c:blue,@i:star,@lg;B=,@i:heart,@lg;C=,@lg",
         "color and icon came back as %s", lists != nullptr ? lists->text.c_str() : "nothing");
  SCHECK(skipped(in, "lists=B:color=plaid"), "a color this firmware doesn't have isn't left out and listed");
  refused(R"({"schema":1,"lists":[{"n":"A","t":[],"color":3}]})", "color as a number");
  refused(R"({"schema":1,"lists":[{"n":"A","t":[],"icon":true}]})", "icon as true");
  // Its sports (playlists.h list_league_token) as their tokens, in kLeagues order.
  in = import(R"({"schema":1,"lists":[{"n":"Sunday","t":["nfl:6","nba:6"],"lg":["nba","nfl","xfl"],"color":"blue"},
    {"n":"Teams","t":["nfl:6"],"lg":[]}]})");
  SCHECK(in.error.empty(), "refused: %s", in.error.c_str());
  lists = find(in, SetKind::LISTS);
  SCHECK(lists != nullptr && lists->text == "Sunday=nfl:6,nba:6,@c:blue,@lg:nfl,@lg:nba;Teams=nfl:6",
         "sports came back as %s", lists != nullptr ? lists->text.c_str() : "nothing");
  SCHECK(skipped(in, "lists=Sunday:lg=xfl"), "a league this firmware doesn't have isn't left out and listed");
  in = import(R"({"schema":1,"lists":[{"n":"Sunday","t":["nfl:6"]}]})");
  lists = find(in, SetKind::LISTS);
  SCHECK(lists != nullptr && lists->text == "Sunday=nfl:6,@lg",
         "no lg keeps the playlist's sports: %s", lists != nullptr ? lists->text.c_str() : "nothing");
  refused(R"({"schema":1,"lists":[{"n":"A","t":[],"lg":"nfl"}]})", "lg as text");
  refused(R"({"schema":1,"lists":[{"n":"A","t":[],"lg":[2]}]})", "a league as a number");
  // What a renamed playlist was called, and a new one's "" (playlists.h ListName).
  in = import(R"({"schema":1,"lists":[{"n":"Sundays","t":["nfl:6"],"lg":[],"was":"Sun, late"},{"n":"New","t":[],"was":""},{"n":"Old","t":[],"lg":[]}]})");
  lists = find(in, SetKind::LISTS);
  SCHECK(lists != nullptr && lists->text == "Sundays=nfl:6,@was:Sun, late;New=,@lg,@was:;Old=",
         "was came back as %s", lists != nullptr ? lists->text.c_str() : "nothing");
  refused(R"({"schema":1,"lists":[{"n":"A","t":[],"was":1}]})", "was as a number");
  // The export writes only what is set, so a backup from firmware without
  // the options reads the same (settings_from_state).
  JsonDocument state, exported;
  deserializeJson(state, R"({"favs":[{"l":"nfl","id":6}],"lists":[{"n":"A","f":[0],"days":"0","start":"11:00","end":"23:00","only":true,"today":true},
    {"n":"B","f":[0],"days":"","start":"00:00","end":"00:00","only":false,"color":"","icon":"","lg":[]},{"n":"C","f":[],"days":"5","color":"pink","icon":"crown","lg":["nfl","nba"]}]})");
  settings_from_state(state.as<JsonObjectConst>(), 0, -1, -1, exported);
  std::string text;
  serializeJson(exported["lists"], text);
  SCHECK(text == R"([{"n":"A","t":["nfl:6"],"days":"0","start":"11:00","end":"23:00","only":true,"today":true},{"n":"B","t":["nfl:6"],"lg":[]},{"n":"C","t":[],"days":"5","color":"pink","icon":"crown","lg":["nfl","nba"]}])",
         "the export's options: %s", text.c_str());
}

// The WizMote's buttons (remote1 to remote4): text the panel takes, and a
// team or sport it doesn't know left out and listed.
void test_remote() {
  SettingsImport in = import(R"({"schema":1,"remote1":"team:nfl:6","remote2":"list:Sundays","remote3":"sport:hockey","remote4":"none"})");
  SCHECK(in.error.empty() && in.ops.size() == 4 && in.ops[1].kind == SetKind::REMOTE && in.ops[1].slot == 2 &&
             in.ops[1].text == "list:Sundays",
         "remote keys came back wrong: %s", in.error.c_str());
  in = import(R"({"schema":1,"remote1":"team:xfl:5","remote2":"sport:curling","remote3":"fav"})");
  SCHECK(in.error.empty() && skipped(in, "remote1=team:xfl:5") && skipped(in, "remote2=sport:curling") &&
             in.ops.size() == 1,
         "an unknown team or sport isn't left out and listed");
  in = import(R"({"schema":1,"remote1":"clock","remote2":"fx:DNA,Ocean,40,200","remote3":"smartboard","remote4":"fx:Lava Lamp,Fire,1,2"})");
  SCHECK(in.error.empty() && in.ops.size() == 3 && in.ops[1].text == "fx:DNA,Ocean,40,200" &&
             skipped(in, "remote4=fx:Lava Lamp,Fire,1,2"),
         "pages come back, and an effect this panel lacks is left out and listed: %s", in.error.c_str());
  in = import(R"({"schema":1,"remote1":"fxlist:Party","remote2":"fxlist:"})");
  SCHECK(in.error.empty() && in.ops.size() == 1 && in.ops[0].text == "fxlist:Party" && skipped(in, "remote2=fxlist:"),
         "an effect playlist button comes back, one with no name is left out and listed: %s", in.error.c_str());
  refused(R"({"schema":1,"remote1":1})", "a remote button as a number");
  in = import(R"({"schema":1,"remote1":"league:nhl","keepfav":"nfl:21"})");
  SCHECK(in.error.empty() && in.ops.size() == 1 && in.ops[0].text == "league:nhl" && skipped(in, "keepfav"),
         "a league button comes back, and keepfav is no setting to restore");

  // A button-only team (btn) stays out of the backup's favs; its button's
  // team brings it back as one. The slots around it keep their places.
  JsonDocument s, out;
  deserializeJson(s, R"({"favs":[{"l":"nfl","id":6},{"l":"nfl","id":21,"btn":true},{"l":"mlb","id":15},
    {"l":"nba","id":6,"btn":true}],"remote":[{"v":"team:nfl:21"},{"v":"fav"},{"v":"fav"},{"v":"team:nba:6"}]})");
  settings_from_state(s.as<JsonObjectConst>(), 0, -1, -1, out);
  std::string got;
  serializeJson(out["favs"], got);
  SCHECK(got == R"(["nfl:6","","mlb:15"])", "button-only teams in the backup's favs: %s", got.c_str());
  SCHECK(std::string(out["remote1"] | "") == "team:nfl:21" && std::string(out["remote4"] | "") == "team:nba:6",
         "their buttons stay in the backup");
}

// The fullest export the panel can write comes back through its own import:
// 16 favorites with the longest league and team id, all of them in 16
// playlists, and every text at its cap in characters JSON escapes.
void test_fullest_fits() {
  JsonDocument state, out;
  SCHECK(!deserializeJson(state, slurp("fixtures/api/state.json")), "fixtures/api/state.json doesn't parse");
  // Sixteen followed golfers on the longest tour key, each with a kept name
  // at its cap made of the character JSON writes as two bytes.
  const std::string name(kAthleteNameMax - 1, '"');
  SCHECK(athlete_name_clean(name) == name, "a name of quotes is kept whole");
  JsonArray favs = state["favs"].to<JsonArray>();
  for (int i = 0; i < 16; i++) {
    JsonObject f = favs.add<JsonObject>();
    f["l"] = "lpga";
    f["id"] = 10000000 + i;
    f["name"] = name;
  }
  JsonArray lists = state["lists"].to<JsonArray>();
  for (int i = 0; i < kListMax; i++) {
    JsonObject l = lists.add<JsonObject>();
    l["n"] = std::string(kListNameMax, '"');
    JsonArray f = l["f"].to<JsonArray>();
    for (int j = 0; j < 16; j++)
      f.add(j);
    l["days"] = "0123456";
    l["start"] = "11:00";
    l["end"] = "23:00";
    l["only"] = true;
    l["today"] = true;
    l["color"] = "orange";  // the longest keys
    l["icon"] = "trophy";
    JsonArray lg = l["lg"].to<JsonArray>();  // every league a playlist can hold
    for (const auto &info : kLeagues)
      if (!leaderboard_sport(info.sport))  // never a golf tour (list_leagues_known)
        lg.add(info.key);
  }
  state["list"] = kListMax;
  // Four effect playlists of eight effects, every name at its cap.
  JsonArray fxl = state["fxlists"].to<JsonArray>();
  for (int i = 0; i < kFxListMax; i++) {
    JsonObject l = fxl.add<JsonObject>();
    l["n"] = std::string(kListNameMax, '"');
    l["shuffle"] = true;
    JsonArray fx = l["fx"].to<JsonArray>();
    for (int j = 0; j < kFxEntryMax; j++) {
      JsonObject e = fx.add<JsonObject>();
      e["e"] = std::string(kFxEffectNameMax, 'W');
      e["p"] = "* Color Gradient";  // the longest palette name
      e["s"] = 255;
      e["i"] = 255;
      e["w"] = 3600;
    }
  }
  std::string fighters;  // and eight fighters
  for (int i = 0; i < kUfcFightersMax; i++)
    fighters += (i ? "," : "") + std::to_string(4000000000u + i) + ":" + name;
  state["ufccards"] = "maincard";
  state["ufcfighters"] = fighters;
  state["msg"] = std::string(kMsgTextMax, '"');
  state["msgurl"] = "http://" + std::string(kMsgUrlMax - 7, 'a');
  state["nick"] = std::string(kNickMax, '"');
  state["addr"] = std::string(kAddrMax, 'a');
  settings_from_state(state.as<JsonObjectConst>(), 0, 255, 10, out);
  size_t bytes = measureJson(out);
  SCHECK(bytes <= kSettingsMaxBytes, "the fullest backup is %zu bytes, past kSettingsMaxBytes (%zu)", bytes,
         kSettingsMaxBytes);
}

// Counts what the reply allocates through the hook the firmware points at PSRAM.
struct CountingAllocator : ArduinoJson::Allocator {
  int calls = 0;
  int live = 0;
  void *allocate(size_t size) override {
    calls++;
    live++;
    return malloc(size);
  }
  void deallocate(void *ptr) override {
    if (ptr != nullptr)
      live--;
    free(ptr);
  }
  void *reallocate(void *ptr, size_t size) override {
    if (ptr == nullptr) {
      calls++;
      live++;
    }
    return realloc(ptr, size);
  }
};

void test_reply() {
  SettingsImport in = import(R"({"schema":1,"name":"gameday-a1b2c3","panels":1,"sparkle":1})");
  SCHECK(settings_reply(in) == R"({"ok":true,"restart":true,"skipped":["sparkle"],"kept":[]})", "reply: %s",
         settings_reply(in).c_str());
  in = import(R"({"schema":1,"name":"gameday-ffffff","panels":1,"nick":"Kitchen"})");
  SCHECK(settings_reply(in) == R"({"ok":true,"restart":false,"skipped":[],"kept":["panels","nick"]})", "reply: %s",
         settings_reply(in).c_str());
  CountingAllocator counting;
  set_json_allocator(&counting);
  std::string reply = settings_reply(in);
  set_json_allocator(nullptr);
  SCHECK(!reply.empty() && counting.calls > 0 && counting.live == 0,
         "the reply didn't use the PSRAM hook (%d calls, %d live)", counting.calls, counting.live);
  in = import(R"({"schema":1,"mode":"x"})");
  SCHECK(settings_reply(in) == R"({"error":"mode should be a whole number."})", "reply: %s",
         settings_reply(in).c_str());
}

}  // namespace

// "best": true in a backup from firmware that had Pick the best game on by
// default is the old default, not a choice, so a restore leaves it out
// (the panel keeps its own). false, and true from a later version, restore.
void test_best_default() {
  auto best = [](const std::string &version_field, bool on) {
    return import("{\"schema\":1," + version_field + "\"best\":" + (on ? "true" : "false") + "}");
  };
  struct Case {
    const char *version;  // the backup's "version" member, "" for none
    bool on;
    int want;  // -1 left out, 0 restored off, 1 restored on
  } cases[] = {
      {"\"version\":\"v2026.11.2\",", true, -1},        // the last release with it on
      {"\"version\":\"v2026.10.1\",", true, -1},        // older
      {"\"version\":\"v2026.11.2-beta.700\",", true, -1},  // a beta of that release
      {"", true, -1},                                     // no version
      {"\"version\":\"dev\",", true, -1},               // unreadable
      {"\"version\":42,", true, -1},                      // not text
      {"\"version\":\"v2026.11.2\",", false, 0},        // off restores from any version
      {"", false, 0},
      {"\"version\":\"v2026.11.3\",", true, 1},         // the release that starts it off
      {"\"version\":\"v2026.11.3-beta.900\",", true, 1},  // its beta
      {"\"version\":\"2026.12.0\",", true, 1},          // later, without the v
      {"\"version\":\"v2026.11.3\",", false, 0},
  };
  for (const auto &c : cases) {
    SettingsImport in = best(c.version, c.on);
    SCHECK(in.error.empty(), "best %s %d was refused: %s", c.version, c.on, in.error.c_str());
    SCHECK(in.skipped.empty(), "best %s %d was listed as left out", c.version, c.on);
    const SetOp *op = find(in, SetKind::BEST);
    int got = op == nullptr ? -1 : op->on ? 1 : 0;
    SCHECK(got == c.want, "best %s %d restored as %d, not %d", c.version, c.on, got, c.want);
  }
}

// A restore onto a panel that has a team on a remote button only, where the
// backup has it as a favorite: it comes back as a favorite, in its playlist.
// The panel's side as set_favorites_ and set_remote_ do it, with the
// firmware's own rules. nfl:21 the Eagles, nfl:6 the Cowboys, nba:6 the Mavericks.
void test_restore_over_button_only() {
  const TeamRef eagles{(uint8_t) League::NFL, 21}, cowboys{(uint8_t) League::NFL, 6}, mavs{(uint8_t) League::NBA, 6};
  for (const bool button_in_backup : {false, true}) {
    JsonDocument state, out;
    deserializeJson(state, R"({"mode":4,"favs":[{"l":"nfl","id":21},{"l":"nba","id":6},{"l":"nfl","id":6},null],)"
                           R"("lists":[{"n":"Football","f":[0,2]}],"list":0,"remote":[{"v":"fav"},{"v":"fav"},{"v":")" +
                               std::string(button_in_backup ? "team:nfl:6" : "fav") + R"("},{"v":"fav"}]})");
    settings_from_state(state.as<JsonObjectConst>(), 0, -1, -1, out);
    std::string file;
    serializeJson(out, file);
    SettingsImport in = import(file);
    SCHECK(in.error.empty() && in.skipped.empty() && in.backup, "refused, left out or not a backup: %s",
           file.c_str());
    // The panel now: the Eagles and the Mavericks, and the Cowboys on button 3 only.
    std::vector<TeamRef> favs(16);
    favs[0] = eagles;
    favs[1] = mavs;
    favs[2] = cowboys;
    uint16_t solo = 1u << 2, football = 0;
    RemoteTarget btn[4]{};
    remote_parse("team:nfl:6", btn[2]);
    for (const auto &op : in.ops) {
      if (op.kind == SetKind::FAVS) {
        std::vector<TeamRef> before = favs;
        favs = op.teams;
        favs.resize(16);
        solo = solo_after_favs(solo, before, favs, in.backup);
      } else if (op.kind == SetKind::LISTS) {
        football = list_mask(parse_lists(op.text, 16)[0].teams, favs);
      } else if (op.kind == SetKind::REMOTE) {
        remote_parse(op.text, btn[op.slot - 1]);
        const uint16_t gone = solo_unused(solo, favs, btn, 4);
        std::vector<TeamRef> before = favs;
        for (size_t i = 0; i < 16; i++)
          if ((gone >> i) & 1u)
            favs[i] = TeamRef{};
        solo &= (uint16_t) ~gone;
        football = remap_mask(football, before, favs);
      }
    }
    const char *how = button_in_backup ? "on a button in the backup" : "on no button in the backup";
    SCHECK(favs[0] == eagles && favs[1] == mavs && favs[2] == cowboys, "the Cowboys, %s, left the favorites", how);
    SCHECK(fav_counts(favs, solo, 2), "the Cowboys, %s, came back button-only", how);
    SCHECK(football == 0b101, "Football, the Cowboys %s, has teams %x", how, football);
  }
  // A mode this firmware doesn't know is left out, and it is a backup all the
  // same; the playlists as the page and the apps post them aren't one.
  SettingsImport newer = import(R"({"schema":1,"mode":6,"favs":["nfl:6"]})");
  SCHECK(newer.backup && skipped(newer, "mode=6"), "a later release's backup didn't count as one");
  SCHECK(!import(R"({"schema":1,"lists":[{"n":"Football","t":["nfl:6"]}],"list":1})").backup,
         "a playlist edit counted as a backup");
  // A favorites change that isn't a restore keeps the marks with their teams.
  std::vector<TeamRef> before{eagles, cowboys}, after{cowboys, eagles};
  SCHECK(solo_after_favs(0b10, before, after, false) == 0b01, "a move lost the button-only mark");
}

// Another panel's backup restored during a playlist's hours: its playlist in
// the same place is another playlist, not a rename, so the schedule lets go
// and the next tick leaves the restored pick on. "Kids" with hours was on
// this panel, "Football" with none is the backup's.
void test_restore_during_hours() {
  SettingsImport in = import(R"({"schema":1,"name":"gameday-ffffff","mode":4,)"
                             R"("lists":[{"n":"Football","t":["nfl:6"]}],"list":1,"sport":"none"})");
  SCHECK(in.error.empty() && in.backup, "another panel's backup didn't count as one");
  SchedSaved s{};
  s.applied = 1;
  s.mode = (uint8_t) Mode::LIVE;  // Live games before the hours
  s = sched_after_lists({"Kids"}, {"Football"}, s, in.backup);
  SCHECK(s.applied == 0, "the schedule took Football for Kids renamed");
  SchedPanel p{};
  p.active = 1;  // the restored pick, Football
  p.mode = (uint8_t) Mode::FAVORITES;
  SCHECK(schedule_tick(0, s, p).what == SchedDo::NOTHING, "the next tick took the restored pick off");
  // The same playlist name in both keeps its place; what the hours go back to
  // is found by name too.
  s.applied = 1;
  s.before = 2;
  s = sched_after_lists({"Kids", "Weekend"}, {"Weekend", "Kids"}, s, true);
  SCHECK(s.applied == 2 && s.before == 1, "a restore lost playlists it has: %d %d", s.applied, s.before);
  // Football on both, with hours here and none in the backup: it plays on as
  // the owner's pick, and not Live games from before the hours.
  s = SchedSaved{};
  s.applied = 1;
  s.mode = (uint8_t) Mode::LIVE;
  s = sched_after_lists({"Football"}, {"Football"}, s, true);
  SCHECK(s.applied == 1 && schedule_tick(0, s, p).what == SchedDo::GO_BACK, "the mark alone didn't end the hours");
  SCHECK(sched_lets_go(settings_picks(in), s.applied, 1, false, 0, 0, false), "hours that aren't there stayed on");
  SchedBack stays = sched_let_go_playing(s.applied, 1, 0, 0, {2, 0, 0}, false);
  SCHECK(stays.list == 1, "Football gave way to the playlist before the hours: %d", stays.list);
  // The page's own rename keeps the schedule, as before.
  in = import(R"({"schema":1,"lists":[{"n":"Football","t":["nfl:6"]}],"list":1})");
  s = SchedSaved{};
  s.applied = 1;
  SCHECK(sched_after_lists({"Kids"}, {"Football"}, s, in.backup).applied == 1, "a rename let go of the schedule");
  // A backup from firmware without sports in playlists: Football doesn't get Kids' sports.
  const LeagueMask kids_sports[kListMax] = {league_bit(League::NBA)};
  std::vector<ListDef> lists = parse_lists("Football=nfl:6,@lg", 16);
  SCHECK(lists[0].keep_leagues, "@lg isn't the token for the sports it had");
  SCHECK(list_leagues_after(lists[0], {"Kids"}, lists_posted(lists), kids_sports, true) == 0, "Football got Kids' sports");
  SCHECK(list_leagues_after(lists[0], {"Kids"}, lists_posted(lists), kids_sports) == kids_sports[0], "a rename lost its sports");
}

int main() {
  fx_stub::install();
  test_types();
  test_export();
  test_round_trip();
  test_best_default();
  test_favs();
  test_refused();
  test_left_out();
  test_other_panel();
  test_night_hours();
  test_playlists();
  test_fx_playlists();
  test_remote();
  test_restore_over_button_only();
  test_restore_during_hours();
  test_fullest_fits();
  test_reply();
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
