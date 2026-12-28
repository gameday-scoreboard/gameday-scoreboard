// Whose problem it is when reads fail (trouble.h): the words an owner reads,
// and what the panel may say of their internet.
#include <cstdio>
#include <cstring>
#include <string>

#include "trouble.h"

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

static std::string text(Trouble t, Net net, uint32_t wait_s = 0) {
  char out[kTroubleText];
  trouble_text(out, sizeof(out), t, net, wait_s);
  return out;
}

static void test_words() {
  CHECK(std::string(trouble_head(Trouble::OFFLINE)) == "Can't get online");
  CHECK(std::string(trouble_head(Trouble::ESPN)) == "Waiting on ESPN");
  CHECK(std::string(trouble_head(Trouble::WEATHER)) == "Waiting on the forecast");
  CHECK(text(Trouble::OFFLINE, Net::OFFLINE) == "No internet on this Wi-Fi. Try restarting the router.");
  CHECK(text(Trouble::ESPN, Net::ONLINE) == "Your internet is fine. Scores will be back soon.");
  CHECK(text(Trouble::WEATHER, Net::ONLINE, 300) == "Your internet is fine. Trying again in 5 minutes.");
  // The real number, rounded up, and never "0 minutes"
  CHECK(text(Trouble::WEATHER, Net::ONLINE, 241) == "Your internet is fine. Trying again in 5 minutes.");
  CHECK(text(Trouble::WEATHER, Net::ONLINE, 60) == "Your internet is fine. Trying again in 1 minute.");
  CHECK(text(Trouble::WEATHER, Net::ONLINE, 0) == "Your internet is fine. Trying again in 1 minute.");
  // An hour's wait with the quarter a Retry-After can add, whole in its buffer
  CHECK(text(Trouble::WEATHER, Net::ONLINE, 4500) == "Your internet is fine. Trying again in 75 minutes.");
  // Nothing is claimed about the internet before the check answers
  CHECK(text(Trouble::ESPN, Net::UNKNOWN).empty());
  CHECK(text(Trouble::WEATHER, Net::UNKNOWN, 300).empty());
  CHECK(text(Trouble::OFFLINE, Net::UNKNOWN).empty());
  CHECK(text(Trouble::NONE, Net::ONLINE).empty());
}

static void test_score_trouble() {
  CHECK(score_trouble(false, 0, Net::OFFLINE) == Trouble::NONE);
  CHECK(score_trouble(false, 1, Net::UNKNOWN) == Trouble::ESPN);
  CHECK(score_trouble(false, 9, Net::ONLINE) == Trouble::ESPN);
  CHECK(score_trouble(false, 2, Net::OFFLINE) == Trouble::OFFLINE);
  // No clock: a network that blocks the time servers while ESPN is out is still online
  CHECK(score_trouble(true, 0, Net::UNKNOWN) == Trouble::OFFLINE);
  CHECK(score_trouble(true, 0, Net::OFFLINE) == Trouble::OFFLINE);
  CHECK(score_trouble(true, 0, Net::ONLINE) == Trouble::ESPN);
}

static void test_watch() {
  NetWatch n;
  CHECK(n.net() == Net::UNKNOWN && !n.due());
  // Scores come through, then one read is missed: no longer known, no check yet
  n.worked();
  CHECK(n.net() == Net::ONLINE);
  n.failed(false, false);
  CHECK(n.net() == Net::UNKNOWN && !n.due());
  // The second miss asks for the check, once
  n.failed(false, true);
  CHECK(n.due());
  n.started();
  CHECK(!n.due());
  n.checked(Net::OFFLINE);
  CHECK(n.net() == Net::OFFLINE && !n.due());
  // The next miss asks again and keeps the answer while the check runs
  n.failed(false, true);
  CHECK(n.net() == Net::OFFLINE && n.due());
  n.started();
  n.checked(Net::ONLINE);  // the internet is back, ESPN isn't
  CHECK(n.net() == Net::ONLINE);
  n.failed(false, true);
  CHECK(n.net() == Net::ONLINE);
  // A Wi-Fi check with nothing to say changes nothing
  n.started();
  n.checked(Net::UNKNOWN);
  CHECK(n.net() == Net::ONLINE);
  // An error page is an answer: online, with no check
  NetWatch e;
  e.failed(true, true);
  CHECK(e.net() == Net::ONLINE && !e.due());
  // A read that works while the check is out wins over its late answer
  NetWatch r;
  r.failed(false, true);
  r.started();
  r.worked();
  r.checked(Net::OFFLINE);
  CHECK(r.net() == Net::ONLINE);
  // Another Wi-Fi network starts from nothing
  n.reset();
  CHECK(n.net() == Net::UNKNOWN && !n.due());
  // Joined with all well before the drop: no check. With reads failing, at once
  n.joined(false);
  CHECK(!n.due());
  n.joined(true);
  CHECK(n.due());
  n.started();
  n.checked(Net::OFFLINE);
  CHECK(n.net() == Net::OFFLINE);
  // A check still out over a quick drop was of the connection before
  n.failed(false, true);
  n.started();
  n.reset();
  n.joined(true);
  n.checked(Net::OFFLINE);
  CHECK(n.net() == Net::UNKNOWN && n.due());
}

static void test_good_reads() {
  // A good answer seen only after the next read failed doesn't cancel its check
  NetWatch n;
  n.good_before_failure(1);
  n.failed(false, true);
  n.good_reads(1);
  CHECK(n.net() == Net::UNKNOWN && n.due());
  // A new one does, and the drop in between doesn't make an old one new
  n.good_reads(2);
  CHECK(n.net() == Net::ONLINE && !n.due());
  n.reset();
  n.good_reads(2);
  CHECK(n.net() == Net::UNKNOWN);
}

static void test_back() {
  // Said once, when the internet is back after there was none
  NetWatch n;
  n.failed(false, true);
  n.started();
  n.checked(Net::ONLINE);
  CHECK(!n.take_back());
  n.failed(false, true);
  n.started();
  n.checked(Net::OFFLINE);
  CHECK(!n.take_back());
  n.started();
  n.checked(Net::ONLINE);
  CHECK(n.take_back() && !n.take_back());
  // A read that worked says so too, and the next outage takes it back
  n.failed(false, true);
  n.started();
  n.checked(Net::OFFLINE);
  n.worked();
  CHECK(n.take_back());
  n.failed(false, true);
  n.started();
  n.checked(Net::OFFLINE);
  n.started();
  n.checked(Net::ONLINE);
  n.started();
  n.checked(Net::OFFLINE);
  CHECK(!n.take_back());
}

static void test_misses_now() {
  CHECK(misses_now(4, false, Net::ONLINE) == 4);
  CHECK(misses_now(4, false, Net::UNKNOWN) == 4);
  // A dark screen: no read is coming soon, so no scores are promised
  CHECK(misses_now(4, true, Net::ONLINE) == 0);
  CHECK(misses_now(4, true, Net::UNKNOWN) == 0);
  CHECK(misses_now(4, true, Net::OFFLINE) == 4);
  // On the Scoreboard a miss always counts
  CHECK(!misses_old(false, false, 0) && !misses_old(false, true, 0));
  // A picked page that reads nothing can't clear one
  CHECK(misses_old(true, false, 0) && misses_old(true, false, 4));
  // One that watches the owner's games: it counts while the reads fail, and
  // not once another favorite's read has worked
  CHECK(!misses_old(true, true, 1));
  CHECK(misses_old(true, true, 0));
}

static void test_wx_trouble() {
  CHECK(wx_trouble(true, false, false, Net::ONLINE) == Trouble::NONE);
  CHECK(wx_trouble(true, false, true, Net::UNKNOWN) == Trouble::WEATHER);
  CHECK(wx_trouble(true, false, true, Net::ONLINE) == Trouble::WEATHER);
  CHECK(wx_trouble(true, false, true, Net::OFFLINE) == Trouble::OFFLINE);
  // Dark, or nothing shows the weather: no retry is coming, so none is promised
  CHECK(wx_trouble(false, false, true, Net::ONLINE) == Trouble::NONE);
  CHECK(wx_trouble(false, true, true, Net::OFFLINE) == Trouble::NONE);
  // Power back before the internet: no clock, so no read is made that could fail
  CHECK(wx_trouble(true, true, false, Net::OFFLINE) == Trouble::OFFLINE);
  CHECK(wx_trouble(true, true, false, Net::UNKNOWN) == Trouble::OFFLINE);
  CHECK(wx_trouble(true, true, false, Net::ONLINE) == Trouble::WEATHER);
}

// The check with each address and name answering as told; asked has what was tried, in order.
static std::string asked;
static Net check_with(Try one, Try nine, Try name1, Try name2) {
  asked.clear();
  const auto say = [](const char *what, const char *first, Try a, Try b) {
    asked += std::string(what) + " ";
    return std::string(what) == first ? a : b;
  };
  return check_internet([&](const char *ip) { return say(ip, "1.1.1.1", one, nine); },
                        [&](const char *name) { return say(name, "pool.ntp.org", name1, name2); });
}

static void test_check() {
  const Try y = Try::YES, n = Try::NO, c = Try::COULDNT;
  CHECK(check_with(y, y, y, y) == Net::ONLINE);
  CHECK(asked == "1.1.1.1 pool.ntp.org ");
  // One address blocked or down, or one name blocked, sends nobody to the router
  CHECK(check_with(n, y, y, y) == Net::ONLINE);
  CHECK(asked == "1.1.1.1 9.9.9.9 pool.ntp.org ");
  CHECK(check_with(y, n, n, y) == Net::ONLINE);
  CHECK(asked == "1.1.1.1 pool.ntp.org api.open-meteo.com ");
  CHECK(check_with(n, n, y, y) == Net::OFFLINE);
  CHECK(asked == "1.1.1.1 9.9.9.9 ");
  CHECK(check_with(y, y, n, n) == Net::OFFLINE);
  // No socket or memory on the panel for a try: it says nothing of the internet
  CHECK(check_with(c, c, y, y) == Net::UNKNOWN);
  CHECK(check_with(c, n, y, y) == Net::UNKNOWN);
  CHECK(check_with(n, c, y, y) == Net::UNKNOWN);
  CHECK(check_with(y, y, c, n) == Net::UNKNOWN);
  CHECK(check_with(c, y, y, y) == Net::ONLINE);
  // A name nobody could look up after an address that couldn't be tried: no is no
  CHECK(check_with(c, y, n, n) == Net::OFFLINE);
}

static void test_after_probe() {
  int ran = 0;
  const auto check = [&ran]() {
    ran++;
    return Net::OFFLINE;
  };
  const char *json = "application/json", *html = "text/html";
  CHECK(net_after_probe(classify_probe(200, "", json, "{}"), true, check) == Net::ONLINE);
  // A sign-in page says nothing of the internet behind it
  CHECK(net_after_probe(classify_probe(200, "", html, "<html>"), true, check) == Net::UNKNOWN);
  CHECK(ran == 0);
  // A router's own error page or redirect in ESPN's place isn't the internet
  CHECK(net_after_probe(classify_probe(503, "", html, "<html>"), true, check) == Net::OFFLINE);
  CHECK(net_after_probe(classify_probe(302, "/offline", html, ""), true, check) == Net::OFFLINE);
  CHECK(net_after_probe(classify_probe(0, "", "", ""), true, check) == Net::OFFLINE);
  CHECK(ran == 3);
  // Nothing failed, so nothing is asked
  CHECK(net_after_probe(classify_probe(0, "", "", ""), false, check) == Net::UNKNOWN);
  CHECK(net_after_probe(classify_probe(503, "", html, "<html>"), false, check) == Net::UNKNOWN);
  CHECK(ran == 3);
}

int main() {
  test_words();
  test_wx_trouble();
  test_check();
  test_after_probe();
  test_score_trouble();
  test_watch();
  test_good_reads();
  test_back();
  test_misses_now();
  printf("trouble: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
