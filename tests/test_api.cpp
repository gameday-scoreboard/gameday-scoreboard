// The device API's shape against tests/fixtures/api/, which the companion
// app's tests read. Fails when the firmware sends a key, takes a set
// parameter or handles an action the fixtures lack, and when a fixture lists
// one the firmware no longer has, and when a value's JSON type isn't the
// one tests/fixtures/api/types.json gives it.
//
// rebuild_state_ and handle_wifi_ need the whole ESPHome component, so their
// keys come from gameday.cpp's source: every string-literal write
// (doc["key"], o["key"]) in the function, with the path each JsonObject and
// JsonArray variable stands for, and the keys of the static JsonObject
// helpers it calls (put_team). The health and wifi objects come from the real
// health.h, guard.h and wifi_history.h with every optional key on. The set
// parameters are set_request.h's kSetKeys. Paths read "game.s", "favs[].abbr"
// ([] is any element of an array).
#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>

#include "cert_trust.h"
#include "fx_names_stub.h"
#include "guard.h"
#include "health.h"
#include "keep_score.h"
#include "media_lib.h"
#include "owner_keys.h"
#include "preview.h"
#include "set_request.h"
#include "wifi_history.h"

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

const char *const kSource = "../components/gameday/gameday.cpp";
const char *const kHint = "(the companion app's tests read this file)";

std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// Line comments out, so a key named in a comment doesn't count. String
// literals are skipped over whole, for the "//" in a URL.
std::string strip_comments(const std::string &src) {
  std::string out;
  out.reserve(src.size());
  for (size_t i = 0; i < src.size(); i++) {
    char c = src[i];
    if (c == '"' || c == '\'') {
      size_t j = i + 1;
      while (j < src.size() && src[j] != c) {
        if (src[j] == '\\')
          j++;
        j++;
      }
      out.append(src, i, j - i + 1);
      i = j;
    } else if (c == '/' && i + 1 < src.size() && src[i + 1] == '/') {
      while (i < src.size() && src[i] != '\n')
        i++;
      out += '\n';
    } else {
      out += c;
    }
  }
  return out;
}

// A function's text, from its signature to the closing brace in column 0.
std::string function_body(const std::string &src, const std::string &signature) {
  size_t start = src.find(signature);
  if (start == std::string::npos)
    return "";
  size_t end = src.find("\n}\n", start);
  return src.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

std::string join(const std::string &base, const std::string &key) { return base.empty() ? key : base + "." + key; }

// ["a"]["b"] to {"a", "b"}
std::vector<std::string> subscripts(const std::string &s) {
  std::vector<std::string> out;
  static const std::regex re(R"re(\["(\w+)"\])re");
  for (std::sregex_iterator it(s.begin(), s.end(), re), end; it != end; ++it)
    out.push_back((*it)[1]);
  return out;
}

using Helpers = std::map<std::string, std::set<std::string>>;

// The keys a function writes, as paths from `root` (the JsonDocument).
// unknown collects variables written with a key that the scan can't place.
std::set<std::string> written_keys(const std::string &body, const std::string &root, const Helpers &helpers,
                                   std::set<std::string> &unknown) {
  std::set<std::string> keys;
  std::map<std::string, std::string> vars{{root, ""}};
  std::string calls;
  for (const auto &h : helpers)
    calls += (calls.empty() ? "" : "|") + h.first;
  // 1-5: JsonObject x = y["a"].to<JsonArray>() or = y.add<JsonObject>()
  // 6-7: a write, y["a"] or y["a"]["b"]
  // 8-9: a helper call, put_team(y, ...)
  const std::regex re(R"re(\b(JsonObject|JsonArray)\s+(\w+)\s*=\s*(\w+)((?:\["\w+"\])*)\s*\.(to<(?:JsonObject|JsonArray)>|add<JsonObject>)\(\))re"
                      R"re(|\b(\w+)((?:\["\w+"\])+))re"
                      R"re(|\b()re" + (calls.empty() ? std::string("$^") : calls) + R"re()\(\s*(\w+)\s*,)re");
  for (std::sregex_iterator it(body.begin(), body.end(), re), end; it != end; ++it) {
    const std::smatch &m = *it;
    if (m[2].matched) {
      auto v = vars.find(m[3]);
      if (v == vars.end()) {
        unknown.insert(m[3]);
        continue;
      }
      std::string path = v->second;
      for (const auto &k : subscripts(m[4])) {
        path = join(path, k);
        keys.insert(path);
      }
      if (m[5] == "to<JsonArray>")
        path += "[]";
      vars[m[2]] = path;
    } else if (m[6].matched) {
      auto v = vars.find(m[6]);
      if (v == vars.end()) {
        unknown.insert(m[6]);
        continue;
      }
      std::string path = v->second;
      for (const auto &k : subscripts(m[7])) {
        path = join(path, k);
        keys.insert(path);
      }
    } else if (m[8].matched) {
      auto v = vars.find(m[9]);
      if (v == vars.end()) {
        unknown.insert(m[9]);
        continue;
      }
      for (const auto &k : helpers.at(m[8]))
        keys.insert(join(v->second, k));
    }
  }
  return keys;
}

// gameday.cpp's static helpers that fill a JsonObject, with the keys each writes.
Helpers object_helpers(const std::string &src) {
  Helpers out;
  static const std::regex re(R"re(\nstatic void (\w+)\(JsonObject (\w+)\b)re");
  for (std::sregex_iterator it(src.begin(), src.end(), re), end; it != end; ++it) {
    std::set<std::string> unknown;
    std::string body = function_body(src, (*it)[0].str().substr(1));
    out[(*it)[1]] = written_keys(body, (*it)[2], {}, unknown);
  }
  return out;
}

// Every key path in a JSON document, in the notation above.
void fixture_keys(JsonVariantConst v, const std::string &prefix, std::set<std::string> &out) {
  if (v.is<JsonObjectConst>()) {
    for (JsonPairConst p : v.as<JsonObjectConst>()) {
      std::string path = join(prefix, p.key().c_str());
      out.insert(path);
      if (p.value().is<JsonArrayConst>()) {
        for (JsonVariantConst e : p.value().as<JsonArrayConst>())
          fixture_keys(e, path + "[]", out);
      } else {
        fixture_keys(p.value(), path, out);
      }
    }
  }
}

bool load_fixture(const char *path, JsonDocument &doc) {
  std::string text = slurp(path);
  DeserializationError err = deserializeJson(doc, text);
  SCHECK(!text.empty() && !err, "%s doesn't read as JSON (%s)", path, err.c_str());
  return !text.empty() && !err;
}

std::set<std::string> string_array(const char *path) {
  std::set<std::string> out;
  JsonDocument doc;
  if (!load_fixture(path, doc))
    return out;
  SCHECK(doc.is<JsonArrayConst>(), "%s should be a JSON array of names", path);
  for (JsonVariantConst v : doc.as<JsonArrayConst>()) {
    SCHECK(v.is<const char *>(), "%s should hold only strings", path);
    if (v.is<const char *>())
      out.insert(v.as<const char *>());
  }
  return out;
}

// what: "key" or "set parameter"; firmware and fixture name the same things.
void compare(const char *fixture, const char *what, const std::set<std::string> &firmware,
             const std::set<std::string> &listed) {
  for (const auto &k : firmware)
    SCHECK(listed.count(k), "the firmware has %s %s, missing from the fixture: add it to %s %s", what, k.c_str(),
           fixture, kHint);
  for (const auto &k : listed)
    SCHECK(firmware.count(k), "%s lists %s %s, which the firmware no longer has: take it out %s", fixture, what,
           k.c_str(), kHint);
}

// The health object with every optional key: a fault with its age, Wi-Fi up,
// an ESPN read, a temperature. Spliced the way health_json_ does.
std::string full_health_json() {
  espn::Health h{};
  h.uptime_s = 3600;
  h.start = espn::Restart::RESTART;
  h.boots = 2;
  h.fault = espn::Restart::CRASH;
  h.fault_ago = 7200;
  h.heap_kb = 90.0f;
  h.block_kb = 30.0f;
  h.psram_kb = 5700.0f;
  h.wifi = true;
  h.rssi = -55;
  h.espn_status = 200;
  h.espn_ago = 5;
  h.version = "2026.10.0";
  h.built = 1792000000;
  h.channel = "stable";
  char buf[384];
  int n = espn::health_json(buf, sizeof(buf), h);
  char guard[96];
  int g = espn::guard_json_keys(guard, sizeof(guard), 41.5f, false, 0, false);
  SCHECK(n > 0 && n < (int) sizeof(buf) && g > 0 && g < (int) sizeof(guard), "health JSON didn't fit");
  std::string out(buf, n - 1);
  out.append(guard, g);
  out += '}';
  return out;
}

// The wifi object with every optional key: connected, a drop of each counted
// cause in the last day, the newest one over.
// The ages object, spliced the way ages_json_ does.
std::string full_ages_json() {
  char buf[152];
  espn::ages_json(buf, sizeof(buf), 312, 0, 20, 0, 4, 45);
  return buf;
}

// The preview object, spliced only while one plays (preview.h).
std::string full_preview_json() {
  char buf[40];
  espn::preview_json(buf, sizeof(buf), 22);
  return buf;
}

// The unverified list, spliced only when there is something in it (cert_trust.h).
std::string full_unverified_json() {
  char buf[espn::kUnverifiedJsonMax];
  espn::unverified_json(buf, {true, true, true, true, true});
  return buf;
}

std::string full_wifi_json() {
  static int8_t rssi[espn::kWifiMinutes];
  static espn::WifiDrop drops[espn::kWifiDrops];
  espn::WifiHistory w;
  w.attach(rssi, drops);
  uint32_t t = 0;
  w.up(t);
  const espn::WifiCause causes[] = {espn::WifiCause::SIGNAL, espn::WifiCause::ROUTER, espn::WifiCause::PASSWORD,
                                    espn::WifiCause::ROAM, espn::WifiCause::OTHER};
  for (espn::WifiCause c : causes) {
    for (int i = 0; i < 12; i++, t += 10)
      w.sample(t, true, -60);
    w.down(t, c);
    t += 30;
    w.up(t);
  }
  w.sample(t + 60, true, -60);
  espn::PsString out;
  w.json(out, t + 60, true, -60);
  return std::string(out.data(), out.size());
}

void test_state() {
  const std::string src = strip_comments(slurp(kSource));
  SCHECK(!src.empty(), "can't read %s", kSource);
  const Helpers helpers = object_helpers(src);
  SCHECK(helpers.count("put_team") && !helpers.at("put_team").empty(), "found no keys in put_team");

  std::set<std::string> unknown;
  const std::string body = function_body(src, "void GamedayComponent::rebuild_state_(");
  SCHECK(!body.empty(), "can't find rebuild_state_ in %s; update test_api.cpp", kSource);
  std::set<std::string> firmware = written_keys(body, "doc", helpers, unknown);
  for (const auto &v : unknown)
    SCHECK(false, "rebuild_state_ writes keys through %s, which test_api.cpp can't follow; teach written_keys it",
           v.c_str());

  // Team up's keys, which rebuild_state_ has team_up.cpp write.
  const char *const team = "../components/gameday/team_up.cpp";
  const std::string team_body = function_body(strip_comments(slurp(team)), "void GamedayComponent::team_state_(");
  SCHECK(!team_body.empty() && body.find("team_state_(doc") != std::string::npos,
         "can't find team_state_ in %s, or rebuild_state_ no longer calls it; update test_api.cpp", team);
  for (const auto &k : written_keys(team_body, "doc", helpers, unknown))
    firmware.insert(k);

  // GET /gameday/state appends objects to the cached document: ,"health":...
  size_t at = src.find("StringRef(\"/gameday/state\")");
  size_t next = src.find("StringRef(\"/gameday/", at + 1);
  SCHECK(at != std::string::npos, "can't find the /gameday/state route in %s; update test_api.cpp", kSource);
  std::set<std::string> appended;
  if (at != std::string::npos) {
    const std::string route = src.substr(at, next == std::string::npos ? std::string::npos : next - at);
    static const std::regex re(R"re(\\"(\w+)\\":)re");
    for (std::sregex_iterator it(route.begin(), route.end(), re), end; it != end; ++it)
      appended.insert((*it)[1]);
  }
  SCHECK(appended.count("health") && appended.count("wifi"), "the /gameday/state route no longer appends health and wifi");
  for (const auto &k : appended)
    firmware.insert(k);
  // Their contents, from the headers that write them
  const std::pair<const char *, std::string> parts[] = {{"health", full_health_json()}, {"wifi", full_wifi_json()}, {"ages", full_ages_json()}, {"preview", full_preview_json()}, {"keep", espn::keep_state_json(true)}, {"unverified", full_unverified_json()}};
  for (const auto &p : parts) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, p.second);
    SCHECK(!err, "the %s object doesn't read as JSON: %s", p.first, p.second.c_str());
    fixture_keys(doc.as<JsonVariantConst>(), p.first, firmware);
  }
  SCHECK(firmware.size() > 100 && firmware.count("game.s") && firmware.count("next[].t.abbr") &&
             firmware.count("health.fault_ago") && firmware.count("wifi.last_down"),
         "the source scan found only %zu keys; update test_api.cpp", firmware.size());

  JsonDocument doc;
  std::set<std::string> listed;
  if (load_fixture("fixtures/api/state.json", doc))
    fixture_keys(doc.as<JsonVariantConst>(), "", listed);
  // A key read from the source of a league that is off here
  for (auto k = firmware.begin(); k != firmware.end();)
    k = owner_key(k->c_str()) ? std::next(k) : firmware.erase(k);
  compare("tests/fixtures/api/state.json", "key", firmware, listed);
}

void test_wifi_route() {
  const std::string src = strip_comments(slurp(kSource));
  const std::string body = function_body(src, "void GamedayComponent::handle_wifi_(");
  SCHECK(!body.empty(), "can't find handle_wifi_ in %s; update test_api.cpp", kSource);
  std::set<std::string> unknown;
  std::set<std::string> firmware = written_keys(body, "doc", {}, unknown);
  for (const auto &v : unknown)
    SCHECK(false, "handle_wifi_ writes keys through %s, which test_api.cpp can't follow", v.c_str());
  SCHECK(firmware.count("networks[].ssid"), "the source scan found no network keys in handle_wifi_");
  JsonDocument doc;
  std::set<std::string> listed;
  if (load_fixture("fixtures/api/wifi.json", doc))
    fixture_keys(doc.as<JsonVariantConst>(), "", listed);
  compare("tests/fixtures/api/wifi.json", "key", firmware, listed);
}

std::set<std::string> owner_set_keys() {
  std::set<std::string> keys;
  for (const char *k : espn::kSetKeys)
    if (owner_key(k))
      keys.insert(k);
  return keys;
}

void test_set_params() {
  std::set<std::string> firmware = owner_set_keys();
  compare("tests/fixtures/api/set_params.json", "set parameter", firmware,
          string_array("fixtures/api/set_params.json"));
}

// The verbs the /gameday/action route compares `name` with, demo builds' too.
void test_actions() {
  const std::string src = strip_comments(slurp(kSource));
  size_t at = src.find("StringRef(\"/gameday/action\")");
  size_t next = src.find("StringRef(\"/gameday/", at + 1);
  SCHECK(at != std::string::npos, "can't find the /gameday/action route in %s; update test_api.cpp", kSource);
  std::set<std::string> firmware;
  if (at != std::string::npos) {
    const std::string route = src.substr(at, next == std::string::npos ? std::string::npos : next - at);
    static const std::regex re(R"re(\bname\s*==\s*"(\w+)")re");
    for (std::sregex_iterator it(route.begin(), route.end(), re), end; it != end; ++it)
      firmware.insert((*it)[1]);
  }
  SCHECK(firmware.count("refresh"), "the source scan found no action verbs; update test_api.cpp");
  compare("tests/fixtures/api/actions.json", "action", firmware, string_array("fixtures/api/actions.json"));
}

// A JSON value's type in types.json's words.
const char *json_type(JsonVariantConst v) {
  if (v.is<bool>())
    return "bool";
  if (v.is<long long>() || v.is<unsigned long long>())
    return "int";
  if (v.is<double>())
    return "number";
  if (v.is<const char *>())
    return "string";
  if (v.is<JsonObjectConst>())
    return "object";
  if (v.is<JsonArrayConst>())
    return "array";
  return "null";
}

using TypedKeys = std::map<std::string, std::set<std::string>>;

void typed_keys(JsonVariantConst v, const std::string &prefix, TypedKeys &out);

// Every key path with the types its values have, "favs[]" for an array's elements.
void typed_value(JsonVariantConst v, const std::string &path, TypedKeys &out) {
  if (v.is<JsonArrayConst>()) {
    for (JsonVariantConst e : v.as<JsonArrayConst>()) {
      out[path + "[]"].insert(json_type(e));
      typed_value(e, path + "[]", out);
    }
  } else {
    typed_keys(v, path, out);
  }
}

void typed_keys(JsonVariantConst v, const std::string &prefix, TypedKeys &out) {
  if (!v.is<JsonObjectConst>())
    return;
  for (JsonPairConst p : v.as<JsonObjectConst>()) {
    std::string path = join(prefix, p.key().c_str());
    out[path].insert(json_type(p.value()));
    typed_value(p.value(), path, out);
  }
}

// "number" takes a whole number too; a list takes any of its types.
bool type_fits(JsonVariantConst want, const std::string &got) {
  if (want.is<JsonArrayConst>()) {
    for (JsonVariantConst w : want.as<JsonArrayConst>())
      if (type_fits(w, got))
        return true;
    return false;
  }
  std::string w = want | "";
  return w == got || (w == "number" && got == "int");
}

// Each value in doc has the type types.json gives its path. prefix is where
// doc sits: "health" for the health object inside the state.
void check_types(const std::string &what, JsonVariantConst doc, JsonObjectConst table, const std::string &prefix) {
  TypedKeys found;
  typed_value(doc, prefix, found);
  for (const auto &f : found) {
    JsonVariantConst want = table[f.first];
    SCHECK(!want.isNull(), "%s has %s, which tests/fixtures/api/types.json has no type for %s", what.c_str(),
           f.first.c_str(), kHint);
    if (want.isNull())
      continue;
    for (const auto &t : f.second)
      SCHECK(type_fits(want, t), "%s: %s is %s, not the type tests/fixtures/api/types.json gives it %s", what.c_str(),
             f.first.c_str(), t.c_str(), kHint);
  }
}

// types.json names the same keys as the fixtures, with the type each holds.
// The health and wifi objects come from the real headers, so a firmware
// change to one of their types fails here too.
std::string library_json();

void test_types() {
  JsonDocument types;
  if (!load_fixture("fixtures/api/types.json", types))
    return;
  const char *const docs[][2] = {{"state", "fixtures/api/state.json"},
                                 {"wifi", "fixtures/api/wifi.json"},
                                 {"settings", "fixtures/api/settings.json"},
                                 {"crash", "fixtures/api/crash.json"},
                                 {"library", "fixtures/api/library.json"}};
  for (const auto &d : docs) {
    JsonObjectConst table = types[d[0]];
    SCHECK(!table.isNull(), "tests/fixtures/api/types.json has no \"%s\" table", d[0]);
    JsonDocument doc;
    if (table.isNull() || !load_fixture(d[1], doc))
      continue;
    check_types(d[1], doc.as<JsonVariantConst>(), table, "");
    // And nothing the fixture lacks, but the elements of an array it has empty.
    TypedKeys found;
    typed_value(doc.as<JsonVariantConst>(), "", found);
    for (JsonPairConst p : table) {
      std::string path = p.key().c_str();
      bool element = path.size() > 2 && path.compare(path.size() - 2, 2, "[]") == 0 &&
                     found.count(path.substr(0, path.size() - 2));
      SCHECK(found.count(path) || element, "tests/fixtures/api/types.json types %s, which %s doesn't have %s",
             path.c_str(), d[1], kHint);
    }
  }
  JsonDocument lib;
  if (deserializeJson(lib, library_json()) == DeserializationError::Ok)
    check_types("the firmware's library list", lib.as<JsonVariantConst>(), types["library"], "");
  JsonObjectConst state = types["state"];
  const std::pair<const char *, std::string> parts[] = {{"health", full_health_json()}, {"wifi", full_wifi_json()}, {"ages", full_ages_json()}, {"preview", full_preview_json()}, {"keep", espn::keep_state_json(true)}, {"unverified", full_unverified_json()}};
  for (const auto &p : parts) {
    JsonDocument doc;
    if (deserializeJson(doc, p.second) == DeserializationError::Ok)
      check_types(std::string("the firmware's ") + p.first + " object", doc.as<JsonVariantConst>(), state, p.first);
  }
  // The check itself: a whole number where a fraction goes passes, the other
  // way round and a string for a number don't.
  JsonDocument probe_types, probe;
  deserializeJson(probe_types, R"({"a":"number","b":"int","c":["int","null"]})");
  SCHECK(type_fits(probe_types["a"], "int") && !type_fits(probe_types["b"], "number") &&
             !type_fits(probe_types["b"], "string") && type_fits(probe_types["c"], "null") &&
             !type_fits(probe_types["c"], "string"),
         "type_fits is wrong");
}

// GET /gameday/library as the firmware writes it (lib_head_json,
// lib_item_json): two pictures, one with every rule field set.
std::string library_json() {
  char buf[256];
  std::string out;
  espn::lib_head_json(buf, sizeof(buf), true, 245760, 12058624, 128, 64);
  out += buf;
  espn::LibItem a, b;
  a.id = 1;
  espn::lib_set_name(a, "Fireworks");
  b.id = 2;
  b.rules = espn::LIB_DATE;
  b.month = 12;
  b.day = 25;
  espn::lib_set_name(b, "Christmas tree");
  espn::lib_item_json(buf, sizeof(buf), a, "gif", true);
  out += buf;
  espn::lib_item_json(buf, sizeof(buf), b, "png", false);
  out += buf;
  return out + "]}";
}

// The picture library's list and POST parameters, which the apps' Pictures
// tabs read and send: the list's keys against library.json, and the query
// keys handle_library_ reads (query.has, get and id) against
// library_params.json.
void test_library_route() {
  JsonDocument doc, fixture;
  const std::string json = library_json();
  SCHECK(deserializeJson(doc, json) == DeserializationError::Ok, "the library list isn't JSON: %s", json.c_str());
  std::set<std::string> firmware, listed;
  fixture_keys(doc.as<JsonVariantConst>(), "", firmware);
  if (load_fixture("fixtures/api/library.json", fixture))
    fixture_keys(fixture.as<JsonVariantConst>(), "", listed);
  compare("tests/fixtures/api/library.json", "key", firmware, listed);
  SCHECK(doc["rules"].as<int>() == espn::kLibRulesPlayed, "the list's rules isn't kLibRulesPlayed");
  const char *const path = "../components/gameday/media_http.cpp";
  const std::string body =
      function_body(strip_comments(slurp(path)), "void GamedayComponent::handle_library_(AsyncWebServerRequest *request) {");
  SCHECK(!body.empty(), "can't find handle_library_ in %s; update test_api.cpp", path);
  std::set<std::string> params;
  const std::regex re("query\\.(has|get|id)\\(\"([a-z]+)\"\\)");
  for (std::sregex_iterator m(body.begin(), body.end(), re), end; m != end; ++m)
    params.insert((*m)[2].str());
  SCHECK(params.count("set") && params.count("play"), "the source scan found no library parameters");
  compare("tests/fixtures/api/library_params.json", "library parameter", params,
          string_array("fixtures/api/library_params.json"));
}

// GET /gameday/crash, which scripts/crash_report.py and the help desk read:
// the keys CrashReport::json() writes.
void test_crash_route() {
  const char *const path = "../components/crash_report/crash_report.cpp";
  const std::string src = strip_comments(slurp(path));
  const std::string body = function_body(src, "std::string CrashReport::json(");
  SCHECK(!body.empty(), "can't find CrashReport::json in %s; update test_api.cpp", path);
  std::set<std::string> unknown;
  std::set<std::string> firmware = written_keys(body, "root", {}, unknown);
  for (const auto &v : unknown)
    SCHECK(false, "CrashReport::json writes keys through %s, which test_api.cpp can't follow", v.c_str());
  SCHECK(firmware.count("report") && firmware.count("count"), "the source scan found no crash report keys");
  JsonDocument doc;
  std::set<std::string> listed;
  if (load_fixture("fixtures/api/crash.json", doc))
    fixture_keys(doc.as<JsonVariantConst>(), "", listed);
  compare("tests/fixtures/api/crash.json", "key", firmware, listed);
}

// set_forms.json says, for every set parameter, the form its value takes and
// a few values the firmware takes or refuses; each is run through parse_set,
// so the apps can read the forms knowing the panel agrees.
void test_set_forms() {
  JsonDocument forms;
  if (!load_fixture("fixtures/api/set_forms.json", forms))
    return;
  std::set<std::string> firmware = owner_set_keys(), listed;
  for (JsonPairConst p : forms.as<JsonObjectConst>()) {
    const std::string k = p.key().c_str();
    listed.insert(k);
    JsonObjectConst f = p.value();
    SCHECK(f["form"].is<const char *>() && *(f["form"] | "") != '\0', "set_forms.json: %s has no form", k.c_str());
    SCHECK(f["ok"].is<JsonArrayConst>() && f["ok"].size() > 0, "set_forms.json: %s has no value the panel takes",
           k.c_str());
    for (JsonVariantConst v : f["ok"].as<JsonArrayConst>()) {
      espn::SetOp op;
      SCHECK(espn::parse_set(k, v | "", op, 16), "set_forms.json: the firmware refuses %s=%s, listed as taken %s",
             k.c_str(), v | "", kHint);
    }
    for (JsonVariantConst v : f["bad"].as<JsonArrayConst>()) {
      espn::SetOp op;
      SCHECK(!espn::parse_set(k, v | "", op, 16), "set_forms.json: the firmware takes %s=%s, listed as refused %s",
             k.c_str(), v | "", kHint);
    }
  }
  compare("tests/fixtures/api/set_forms.json", "set parameter", firmware, listed);
}

}  // namespace

// A setting changed with no game on the board still has to reach the state
// and the backups: every "redraw if there's a game" in gameday.cpp has an
// else that rebuilds the state. The field strip, win bar and spark switches
// once lacked it and flipped back in Home Assistant.
void test_setters_rebuild_state() {
  const std::string src = strip_comments(slurp(kSource));
  static const std::regex re(R"re(if \(this->game_\.valid\)\s*this->emit_\(\{\}\);\s*(else\s*this->rebuild_state_)?)re");
  int found = 0;
  for (std::sregex_iterator it(src.begin(), src.end(), re), end; it != end; ++it) {
    found++;
    size_t line = 1 + std::count(src.begin(), src.begin() + it->position(), '\n');
    SCHECK((*it)[1].matched, "%s:%zu redraws a game but never rebuilds the state when there is none", kSource, line);
  }
  SCHECK(found >= 3, "the source scan found no setters; update test_api.cpp");
}

// The arguments of each call to this->name( in a function's text, as written.
std::vector<std::vector<std::string>> calls_to(const std::string &body, const std::string &name) {
  std::vector<std::vector<std::string>> out;
  const std::string open = "this->" + name + "(";
  for (size_t at = body.find(open); at != std::string::npos; at = body.find(open, at + 1)) {
    std::vector<std::string> args(1);
    int depth = 1;
    for (size_t i = at + open.size(); i < body.size(); i++) {
      const char c = body[i];
      depth += c == '(' ? 1 : c == ')' ? -1 : 0;
      if (depth == 0)
        break;
      if (c == ',' && depth == 1)
        args.emplace_back();
      else if (!std::isspace((unsigned char) c))
        args.back() += c;
    }
    out.push_back(args);
  }
  return out;
}

// A playlist's schedule and a tournament row that ends change what the panel
// follows with nobody at it, so they leave a panel that is off dark. Each call
// on the way to restart_board_ has to carry owner_pick, or its default (true)
// fires user_pick, which turns the panel on (gameday-common.yaml). The
// schedule passes playlists.h's schedule_tick owner_pick, which
// test_schedule_walk checks is never true.
void test_timed_changes_leave_the_panel_off() {
  const std::string src = strip_comments(slurp(kSource));
  // The call, and how many arguments it has with owner_pick, the last one.
  const std::vector<std::pair<std::string, size_t>> steps = {
      {"set_active_list_", 3}, {"play_list_", 5}, {"set_mode_", 2}, {"restart_board_", 2}};
  auto check = [&](const std::string &fn, const std::string &want, size_t least) {
    const std::string body = function_body(src, "void GamedayComponent::" + fn + "(");
    size_t found = 0;
    for (const auto &[name, count] : steps)
      for (const auto &args : calls_to(body, name)) {
        found++;
        SCHECK(args.size() == count && args.back() == want, "%s: %s's %s call doesn't pass owner_pick %s", kSource,
               fn.c_str(), name.c_str(), want.c_str());
      }
    SCHECK(found >= least, "the source scan found %zu of %s's %zu calls; update test_api.cpp", found, fn.c_str(), least);
  };
  check("schedule_tick_", "t.owner_pick", 3);
  check("tourney_tick_", "false", 1);
  check("play_list_", "owner_pick", 2);
  check("set_mode_", "owner_pick", 1);
}

// Posting the playlists plays the one playing again, and each way there passes
// on whether that was an edit or a pick (playlists.h lists_pick, tested
// in test_set): an edit leaves a dark panel dark.
void test_playlist_edit_leaves_the_panel_off() {
  const std::string body = function_body(strip_comments(slurp(kSource)), "void GamedayComponent::set_lists_(");
  const std::vector<std::pair<std::string, size_t>> steps = {{"set_active_list_", 3}, {"restart_board_", 2}};
  size_t found = 0;
  for (const auto &[name, count] : steps)
    for (const auto &args : calls_to(body, name)) {
      found++;
      SCHECK(args.size() == count && args.back() == "pick", "set_lists_'s %s call doesn't pass owner_pick pick",
             name.c_str());
    }
  SCHECK(found >= 3, "the source scan found %zu of set_lists_'s 3 calls; update test_api.cpp", found);
  // And the answer is lists_pick's, about this request (line breaks and spaces aside)
  std::string packed;
  for (const char c : body)
    if (!std::isspace((unsigned char) c))
      packed += c;
  SCHECK(packed.find("pick=::espn::lists_pick(old_names,new_names,row_was?-1:active_was,keep,restore);") !=
             std::string::npos,
         "set_lists_ doesn't ask lists_pick about what played before and the request's list=");
}

// The schedule's flash writes in the order test_schedule_walk's power cuts
// model: the mark before anything plays, the schedule's fields after the
// last write that changes what plays (save_playing_, set_active_list_,
// play_list_, set_mode_), so a cut between them leaves the mark or a
// playlist that isn't playing, both of which the next tick finishes.
void test_schedule_writes_in_order() {
  const std::string body =
      function_body(strip_comments(slurp(kSource)), "void GamedayComponent::schedule_tick_(");
  const size_t mark = body.find("put_sched_(this->prefs10_, t.mark)");
  const size_t saved = body.find("put_sched_(this->prefs10_, t.saved)");
  SCHECK(mark != std::string::npos && saved != std::string::npos,
         "the source scan found no mark or saved fields in schedule_tick_; update test_api.cpp");
  SCHECK(body.find("put_sched_", saved + 1) == std::string::npos, "schedule_tick_ saves its fields more than twice");
  for (const char *call : {"this->save_playing_(", "this->set_active_list_(", "this->play_list_(", "this->set_mode_("}) {
    const size_t at = body.find(call);
    SCHECK(at != std::string::npos, "the source scan found no %s in schedule_tick_; update test_api.cpp", call);
    SCHECK(at > mark || std::string(call) == "this->save_playing_(", "schedule_tick_: %s comes before the mark", call);
    SCHECK(at < saved, "schedule_tick_: %s comes after the schedule's fields are saved", call);
  }
}

// What a panel keeps over its own restart (kept_rtc.h, tested in
// test_wake_day): setup() reads it back, and every place that changes it saves
// it, or the nightly update brings the old state back.
void test_kept_state_is_saved() {
  const std::string src = strip_comments(slurp(kSource));
  const std::string setup = function_body(src, "void GamedayComponent::setup(");
  size_t at = 0;
  for (const char *call : {"rtc_after_start(", "this->night_skip_until_ = ::espn::rtc_skip(", "rtc_load_light(",
                           "rtc_load_wake(", "this->wake_loaded_ = true"}) {
    const size_t found = setup.find(call, at);
    SCHECK(found != std::string::npos, "setup() has no %s after the calls before it", call);
    at = found == std::string::npos ? at : found;
  }
  // on_boot asks before setup() runs, and the resets light the panel.
  const std::string asleep = function_body(src, "bool GamedayComponent::asleep_at_boot(");
  const size_t after_start = asleep.find("rtc_after_start(");
  SCHECK(after_start != std::string::npos && asleep.find("return ::espn::rtc_asleep(") != std::string::npos &&
             after_start < asleep.find("return"),
         "asleep_at_boot() doesn't read what was kept, or doesn't drop it after a power cut first");
  SCHECK(function_body(src, "void GamedayComponent::forget_dark(").find("rtc_forget_dark(night_rtc, wake_rtc)") !=
             std::string::npos,
         "forget_dark() doesn't forget");
  struct Change {
    const char *what, *save;
    bool next;     // the save is the next statement, not just later in the function
    size_t least;  // so the scan can't pass by finding nothing
  };
  const std::string read_back = "this->night_skip_until_ = ::espn::rtc_skip(";  // setup()'s
  for (const Change &c : {Change{"this->night_skip_until_ =", "this->save_night_skip_();", true, 5},
                          Change{"this->wake_state_.asleep = ", "this->save_wake_state_();", true, 2},
                          Change{"::espn::wake_unlit(this->wake_state_)", "this->save_wake_state_();", true, 2},
                          Change{"::espn::wake_step(this->wake_, this->wake_state_", "this->save_wake_state_();", false, 1},
                          Change{"::espn::wake_light(", "this->save_night_light_();", false, 1},
                          Change{"::espn::night_boot_hand(this->night_boot_", "this->save_night_light_();", false, 1},
                          Change{"::espn::night_boot_step(this->night_boot_", "this->save_night_light_();", false, 1}}) {
    size_t found = 0;
    for (size_t p = src.find(c.what); p != std::string::npos; p = src.find(c.what, p + 1)) {
      if (src.compare(p, read_back.size(), read_back) == 0 || src[p + strlen(c.what)] == '=')  // or a ==
        continue;
      found++;
      const size_t save = src.find(c.save, p);
      const bool ok = c.next ? src.find_first_not_of(" \n", src.find(';', p) + 1) == save : save < src.find("\n}\n", p);
      SCHECK(ok, "%s: a change (%s) needs %s %s", kSource, c.what, c.save,
             c.next ? "as the next statement" : "later in its function");
    }
    SCHECK(found >= c.least, "the source scan found %zu of %zu changes (%s); update test_api.cpp", found, c.least,
           c.what);
  }
  for (const char *save : {"rtc_save_skip(night_rtc, this->night_skip_until_)", "rtc_save_wake(wake_rtc, this->wake_state_)",
                           "this->night_now_ != ::espn::Night::DAY && !this->display_on())"})
    SCHECK(src.find(save) != std::string::npos, "%s has no %s", kSource, save);
}

// A favorite's game with no start time, or one moved up, is looked at before
// it starts, on a dark screen too: gameday.cpp can't run here, so this checks
// that the rule test_parse.cpp covers is asked.
void test_start_is_looked_at() {
  const std::string src = strip_comments(slurp(kSource));
  for (const char *sig : {"void GamedayComponent::start_fav_job_(", "bool GamedayComponent::standby_owed_(",
                          "bool GamedayComponent::watch_owed_("}) {
    const std::string body = function_body(src, sig);
    SCHECK(!body.empty(), "the source scan found no %s; update test_api.cpp", sig);
    SCHECK(body.find("fav_look_due_(") != std::string::npos, "%s: %s waits six hours to see a start that moved", kSource,
           sig);
  }
}

// A remote button's team that isn't a favorite is read only while its button
// is in use, so the waits for a gap between the favorites' reads skip it.
// Counted, its read is due forever, and the weather, the kickoff forecast, the
// ticker's other scores and Flights never get their turn.
void test_button_team_leaves_gaps() {
  const std::string src = strip_comments(slurp(kSource));
  static const std::regex skip(R"re(if \(this->fav_off_\(e\)\)\s*continue;)re");
  for (const char *fn : {"espn_quiet_ms_", "strip_quiet_ms_"}) {
    const std::string body = function_body(src, std::string("uint32_t GamedayComponent::") + fn + "(");
    const size_t read = body.find("wx_fav_read_in_ms(");
    SCHECK(read != std::string::npos, "the source scan found no favorite's read in %s; update test_api.cpp", fn);
    SCHECK(std::regex_search(body.substr(0, read), skip), "%s: %s waits for a button-only team's read, which never comes",
           kSource, fn);
  }
}

// Live games back after a restart looks for the favorites' next kickoff:
// test_parse.cpp covers the answer (live_back), and this that the panel takes
// both halves of it: gameday.cpp can't run here.
void test_back_after_restart_looks_for_kickoffs() {
  const std::string body = function_body(strip_comments(slurp(kSource)), "void GamedayComponent::apply_job_(");
  SCHECK(body.find("= ::espn::live_back(this->take_over_(), ") != std::string::npos &&
             body.find("this->live_fav_ = back.live_fav;") != std::string::npos &&
             body.find("this->take_scan_at_ = back.scan_at;") != std::string::npos,
         "%s: back on a favorite's game after a restart, apply_job_ doesn't look for a higher favorite's kickoff", kSource);
}

// A game ESPN stopped serving is let go in both modes: gameday.cpp can't run
// here, so this checks that the rules test_parse.cpp covers are asked.
void test_gone_game_is_let_go() {
  const std::string src = strip_comments(slurp(kSource));
  const std::vector<std::vector<std::string>> asks = {
      {"apply_fav_job_", "reread_fav_after_poll(j.game_gone"},
      {"start_fav_job_", "team_read_first("},
      {"start_job_", "scan_for_gone_game("},
  };
  for (const auto &a : asks) {
    const std::string body = function_body(src, "void GamedayComponent::" + a[0] + "(");
    SCHECK(!body.empty(), "the source scan found no %s; update test_api.cpp", a[0].c_str());
    SCHECK(body.find(a[1]) != std::string::npos, "%s: %s keeps a game ESPN stopped serving (no %s)", kSource,
           a[0].c_str(), a[1].c_str());
  }
  // The two polls in a row are that favorite's own, not the board's count,
  // which another favorite's failed read adds to.
  const std::string fav = function_body(src, "void GamedayComponent::apply_fav_job_(");
  SCHECK(std::regex_search(fav, std::regex(R"(reread_fav_after_poll\([^;{]*e\.poll_fails\))")),
         "%s: apply_fav_job_ counts other reads as failed polls of this game", kSource);
  // A look for another game that failed is asked for again: the gone game's
  // polls ask only once.
  SCHECK(std::regex_search(src, std::regex(R"(if \(!j\.scan_ok && j\.live\.empty\(\)\) \{[^}]*gone_event_[^}]*force_schedule_ = true;)")),
         "%s: a failed scan forgets that ESPN stopped serving the board's game", kSource);
  // That look waits out the back-off, and one that worked doesn't end the run
  // of failures: with two games listed that ESPN won't serve, the panel would
  // read every league nonstop.
  const std::string apply = function_body(src, "void GamedayComponent::apply_job_(");
  SCHECK(std::regex_search(apply, std::regex(R"(if \(!::espn::gone_game_waits\([^{;]*this->misses_\)\) \{\s*this->schedule_next_\(0\);\s*return;\s*\}\s*\}\s*this->emit_\(\{\}\);\s*this->schedule_next_\(this->back_off_\(\)\);)")),
         "%s: a look for another game doesn't wait out the back-off", kSource);
  SCHECK(std::regex_search(apply, std::regex(R"(if \(!j\.scan_cached && !j\.scan_lost\)\s*this->clear_backoff_\(\);)")),
         "%s: a look for another game starts the back-off over", kSource);
  // Favorite teams: whose turn it is comes from who went last, and a team
  // read whose game was refused doesn't start the wait over.
  const std::string start = function_body(src, "void GamedayComponent::start_fav_job_(");
  SCHECK(start.find("team_read_first(this->fail_run_.streak, this->fav_polled_last_)") != std::string::npos &&
             start.find("this->fav_polled_last_ = refresh < 0;") != std::string::npos,
         "%s: start_fav_job_ doesn't keep whose turn was last", kSource);
  SCHECK(std::regex_search(fav, std::regex(R"(if \(::espn::team_read_ends_run\([^;{]*j\.throttled\)\)\s*this->clear_backoff_\(\);)")),
         "%s: a team read ends the run of failures though its game was refused", kSource);
  // A favorite's refresh is asked for again whichever of its two reads failed.
  // Left alone, a team with its game waits six hours.
  SCHECK(std::regex_search(fav, std::regex(R"(if \(!j\.schedule_ok\) \{[^}]*e\.fetched_ms =\s*::espn::fav_stamp_after_fail\()")),
         "%s: a favorite's failed team read isn't tried again for six hours", kSource);
  SCHECK(std::regex_search(fav, std::regex(R"(if \(!j\.game_ok\) \{\s*if \(j\.need_schedule\)\s*e\.fetched_ms =\s*::espn::fav_stamp_after_fail\()")),
         "%s: a favorite's game read that failed after its team's isn't tried again for six hours", kSource);
}

int main() {
  fx_stub::install();
  test_state();
  test_setters_rebuild_state();
  test_timed_changes_leave_the_panel_off();
  test_playlist_edit_leaves_the_panel_off();
  test_schedule_writes_in_order();
  test_kept_state_is_saved();
  test_start_is_looked_at();
  test_button_team_leaves_gaps();
  test_back_after_restart_looks_for_kickoffs();
  test_gone_game_is_let_go();
  test_wifi_route();
  test_set_params();
  test_actions();
  test_types();
  test_set_forms();
  test_crash_route();
  test_library_route();
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
