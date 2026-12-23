// Host tests for panels_near.h: the table of the other panels on the network,
// the answer to GET /gameday/panels, and which web pages may ask for it. The
// expected answers are written out by hand; the private address ranges are
// RFC 1918's and RFC 3927's.
// Build with `make` in tests/.
#include <cstdio>
#include <cstring>
#include <string>

#include "ArduinoJson.h"
#include "panels_near.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

static void check(bool ok, const std::string &what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL: %s\n", what.c_str());
  }
}

static constexpr uint32_t ip4(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return a << 24 | b << 16 | c << 8 | d; }

static int count(const PanelTable &t) {
  int n = 0;
  for (const auto &r : t.rows)
    n += r.ip != 0;
  return n;
}
static const PanelRow *row(const PanelTable &t, const char *name) {
  for (const auto &r : t.rows)
    if (r.ip != 0 && strcmp(r.name, name) == 0)
      return &r;
  return nullptr;
}

static void test_table() {
  PanelTable t{};
  panel_heard(t, "gameday-61dd00", ip4(192, 168, 1, 20), 1000);
  panel_heard(t, "gameday-2f6a70", ip4(192, 168, 1, 21), 1000);
  check(count(t) == 2, "two panels heard");
  panel_heard(t, "gameday-61dd00", ip4(192, 168, 1, 30), 5000);
  check(count(t) == 2 && row(t, "gameday-61dd00")->ip == ip4(192, 168, 1, 30), "a panel at a new address keeps one row");
  check(row(t, "gameday-61dd00")->heard_ms == 5000, "and the time it was heard");
  panel_heard(t, "gameday-aba970", ip4(192, 168, 1, 21), 6000);
  check(count(t) == 2 && row(t, "gameday-2f6a70") == nullptr, "an address the router gave to another panel drops the old name");

  // Names that aren't a device name, and no address
  panel_heard(t, "", ip4(10, 0, 0, 1), 6000);
  panel_heard(t, nullptr, ip4(10, 0, 0, 1), 6000);
  panel_heard(t, "bad\"name", ip4(10, 0, 0, 1), 6000);
  panel_heard(t, "gameday-aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", ip4(10, 0, 0, 1), 6000);
  panel_heard(t, "gameday-000001", 0, 6000);
  check(count(t) == 2, "bad names and a missing address are left out");
  panel_heard(t, "gameday-aaaaaaaaaaaaaaaaaaaaaaa", ip4(10, 0, 0, 2), 6000);  // 31 characters
  check(count(t) == 3, "the longest name ESPHome allows fits");

  // A full table: the one heard longest ago gives up its row
  PanelTable full{};
  char name[kPanelName];
  for (int i = 0; i < kPanelsMax; i++) {
    snprintf(name, sizeof(name), "gameday-%06d", i);
    panel_heard(full, name, ip4(10, 0, 0, 10 + i), 1000 + i);
  }
  panel_heard(full, "gameday-000000", ip4(10, 0, 0, 10), 9000);  // heard again
  panel_heard(full, "gameday-new", ip4(10, 0, 0, 99), 9500);
  check(count(full) == kPanelsMax && row(full, "gameday-new") != nullptr, "a full table takes a new panel");
  check(row(full, "gameday-000001") == nullptr && row(full, "gameday-000000") != nullptr,
        "in the place of the one heard longest ago");
}

static void test_search() {
  PanelTable t{};
  check(!panels_search_due(t, 500000), "no search before a page asks");
  t.asked_ms = 500000;
  check(panels_search_due(t, 500000) && panels_looking(t, 500000), "the first ask starts one");
  t.searching = true;
  t.searched_ms = 500000;
  check(!panels_search_due(t, 501000) && panels_looking(t, 501000), "one at a time");
  t.searching = false;
  check(!panels_search_due(t, 503000) && !panels_looking(t, 503000), "and not again right after");
  t.asked_ms = 516000;
  check(panels_search_due(t, 516000), "a page still open gets the next one after 15 s");
  check(!panels_search_due(t, 536000), "with the page closed for 20 s, none");
  // millis() wraps after 49 days
  t.asked_ms = 0xFFFFFFF0u;
  t.searched_ms = 0xFFFFC000u;
  check(panels_search_due(t, 0x100), "across the clock's wrap");
}

static void test_json() {
  PanelTable t{};
  PanelSelf me{};
  panel_text(me.name, sizeof(me.name), "gameday-61dd00");
  panel_text(me.nick, sizeof(me.nick), "Mom's \"den\"");
  panel_text(me.version, sizeof(me.version), "2026.12.2");
  panel_text(me.page, sizeof(me.page), "Scoreboard");
  panel_text(me.line, sizeof(me.line), "Live | DAL 21, NYG 14");
  me.ip = ip4(192, 168, 1, 20);
  me.w = 128;
  me.h = 64;
  me.on = true;
  me.teamup = "split";
  panel_heard(t, "gameday-61dd00", ip4(192, 168, 1, 20), 1000);  // this panel, heard too
  panel_heard(t, "gameday-2f6a70", ip4(10, 0, 0, 255), 1000);
  static char out[kPanelsJson];
  size_t n = panels_json(out, sizeof(out), me, t, 8500);
  const char *want = "{\"me\":{\"name\":\"gameday-61dd00\",\"nick\":\"Mom's \\\"den\\\"\",\"ip\":\"192.168.1.20\","
                     "\"version\":\"2026.12.2\",\"update\":\"\",\"page\":\"Scoreboard\","
                     "\"line\":\"Live | DAL 21, NYG 14\",\"w\":128,\"h\":64,\"on\":true,\"dark\":false,"
                     "\"teamup\":\"split\",\"teamask\":false},"
                     "\"panels\":[{\"name\":\"gameday-2f6a70\",\"ip\":\"10.0.0.255\",\"age\":7}],\"looking\":false}";
  check(std::string(out, n) == want, std::string("the answer: ") + out);

  me.ip = 0;
  me.teamup = nullptr;
  me.teamask = true;
  PanelTable none{};
  none.asked_ms = 1;
  n = panels_json(out, sizeof(out), me, none, 2);
  check(strstr(out, "\"ip\":\"\"") != nullptr && strstr(out, "\"panels\":[],\"looking\":true}") != nullptr,
        "no address and nobody else, still looking");
  check(strstr(out, "\"teamup\":\"off\",\"teamask\":true}") != nullptr, "Team up off, and never answered");

  // The most it can hold: every text full of characters that need an escape
  PanelSelf big{};
  memset(big.name, 'a', sizeof(big.name) - 1);
  memset(big.nick, '"', sizeof(big.nick) - 1);
  memset(big.version, '"', sizeof(big.version) - 1);
  memset(big.update, '"', sizeof(big.update) - 1);
  memset(big.page, '"', sizeof(big.page) - 1);
  memset(big.line, '"', sizeof(big.line) - 1);
  big.ip = 0xFFFFFFFFu;
  big.w = big.h = 65535;
  big.teamup = "split";
  PanelTable full{};
  char name[kPanelName];
  for (int i = 0; i < kPanelsMax; i++) {
    snprintf(name, sizeof(name), "gameday-aaaaaaaaaaaaaaaaaaaaa%02d", i);
    panel_heard(full, name, ip4(255, 255, 255, 100 + i), 1);
  }
  n = panels_json(out, sizeof(out), big, full, 0xFFFFFFFFu);
  JsonDocument doc;
  check(n > 0 && deserializeJson(doc, out) == DeserializationError::Ok, "the longest answer fits and reads back");
  check(doc["panels"].size() == (size_t) kPanelsMax, "with every panel");
  check(panels_json(out, n, big, full, 0xFFFFFFFFu) == 0, "a byte short is refused, not cut off");

  char cut[6];
  panel_text(cut, sizeof(cut), "abcd\xC3\xA9");
  check(strcmp(cut, "abcd") == 0, "text is cut between characters");
}

static void test_origin() {
  for (const char *ok : {"http://192.168.1.20", "http://192.168.1.20:8080", "http://10.0.0.5", "http://172.16.0.1",
                         "http://172.31.255.254", "http://169.254.3.4", "http://127.0.0.1:8765",
                         "http://gameday-2f6a70.local", "http://gameday-2f6a70", "http://gameday-2f6a70.lan",
                         "http://scoreboard.home.arpa", "http://panel.internal:80"})
    check(origin_at_home(ok), std::string("a page at home: ") + ok);
  for (const char *no : {"", "null", "https://example.com", "http://example.com", "https://192.168.1.20",
                         "http://8.8.8.8", "http://172.32.0.1", "http://172.15.0.1", "http://192.169.1.1",
                         "http://192.168.1.20.evil.com", "http://192.168.1.20@evil.com", "http://evil.com:80",
                         "http://.local", "http://evil.com/.local", "http://evil.com#.local",
                         "http://192.168.1.999", "http://3232235777", "http://192.168.1.20:", "http://192.168.1.20:80x",
                         "http://192.168.1.20:80/evil", "http://gameday.local.evil.com", "http://a b.local",
                         "http://notlocal.xlocal", "ftp://192.168.1.20", "http://192.168.1.", "http://[fd00::1]"})
    check(!origin_at_home(no), std::string("not a page at home: ") + no);
  check(!origin_at_home(nullptr), "no origin");
}

int main() {
  test_table();
  test_search();
  test_json();
  test_origin();
  printf("panels_near: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
