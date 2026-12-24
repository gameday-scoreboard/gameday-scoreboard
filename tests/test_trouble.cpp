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
}

int main() {
  test_words();
  test_score_trouble();
  test_watch();
  printf("trouble: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
