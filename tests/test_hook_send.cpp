// Host test for one webhook post (hook_send.h): the status it reports, and
// that one time limit covers all of it, whatever the listener sends. The
// client, the socket and the clock are the stand-ins in hook_stubs/, so every
// time here is exact. Build with `make` in tests/.
#include <cstdio>
#include <string>

#include "hook_send.h"

static int failures = 0, checks = 0;
#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

static uint32_t now_ms() { return wire.clock; }

static const std::string kBody = "{\"event\":\"gameday_score\"}";
static const uint32_t kLimit = 300;

struct Listener {
  FakeHttp http;
  uint32_t took{0};  // from `since` to the end of the last post
  Listener() {
    wire = FakeWire();
    wire.clock = 0xFFFFFFFFu - 49;  // so the clock wraps 50 ms into the post
  }
  Listener &say(const std::string &bytes, uint32_t after = 0) {
    wire.steps.push_back({after, bytes});
    return *this;
  }
  Listener &hang_up(uint32_t after = 0) { return this->say("", after); }
  // `used`: what has passed since the event before the post starts.
  int post(uint32_t used = 0, uint32_t limit = kLimit) {
    const uint32_t since = wire.clock - used;
    const int status = espn::hook_send(&this->http, kBody.data(), (int) kBody.size(), since, limit, now_ms);
    this->took = wire.clock - since;
    CHECK(!wire.stuck);
    return status;
  }
};

int main() {
  // Whatever status the listener gives is what the page shows, with or
  // without the rest of an answer behind it.
  for (const char *rest : {" OK\r\nContent-Length: 0\r\n\r\n", "\r\n\r\n", ""}) {
    for (int status : {200, 204, 302, 401, 404, 500}) {
      Listener l;
      l.say("HTTP/1.1 " + std::to_string(status) + rest).hang_up();
      CHECK(l.post() == status && l.took == 0);
      CHECK(l.http.sent == kBody && l.http.length == (int) kBody.size());
      CHECK(l.http.headers == "Connection: close\n");
    }
  }
  {
    Listener l;
    l.say("HTTP/1.0 200 OK\r\n\r\nok").hang_up();
    CHECK(l.post() == 200 && l.took == 0);
  }

  // A script that writes its answer bit by bit before it does its job: the
  // panel stays until it is done, and leaves nothing unread.
  {
    Listener l;
    l.say("HTTP/1.1 200 OK\r\n\r\n").say("step 1\n", 20).say("step 2\n", 20).say("step 3\n", 20).hang_up(20);
    CHECK(l.post() == 200 && l.took == 80);
    CHECK(wire.steps.size() == 1 && wire.steps[0].bytes.empty());  // only the hang-up is left
  }

  // Headers, one header line or a body that never end, or a listener that
  // doesn't hang up: its status, and it is let go at the limit.
  const char *endless[][2] = {
      {"HTTP/1.1 200 OK\r\n", "X-More: 1\r\n"},
      {"HTTP/1.1 200 OK\r\nX-Long: ", "a"},
      {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", "1\r\na\r\n"},
  };
  for (const auto &answer : endless) {
    Listener l;
    l.say(answer[0]);
    for (int i = 0; i < 100; i++)  // 2 s of it
      l.say(answer[1], 20);
    CHECK(l.post() == 200 && l.took == kLimit);
  }
  {
    Listener l;
    l.say("HTTP/1.1 200 OK\r\n\r\nok");
    CHECK(l.post() == 200 && l.took == kLimit);
  }

  // A listener that keeps the connection open anyway: the post is over as soon
  // as the answer is complete, all of it read.
  for (const char *whole : {
           " OK\r\nContent-Length: 0\r\n\r\n",
           " OK\r\ncontent-length:5\r\nX-Long: 0123456789012345678901234567890123456789\r\n\r\nhello",
           " OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\n\r\n",
           " OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n",
           " OK\nContent-Length: 2\n\nok",
       }) {
    Listener l;
    l.say(std::string("HTTP/1.1 200") + whole);
    CHECK(l.post() == 200 && l.took == 0 && wire.steps.empty());
  }
  {
    Listener l;
    l.say("HTTP/1.1 204 No Content\r\n\r\n");
    CHECK(l.post() == 204 && l.took == 0 && wire.steps.empty());
  }
  // Less than it promised, or a chunk that only looks like the last: not over.
  for (const char *part : {" OK\r\nContent-Length: 100\r\n\r\nabcd",
                           " OK\r\nTransfer-Encoding: chunked\r\n\r\n10\r\n\r\nabcdefghijklmn\r\n",
                           " OK\r\nX: Content-Length: 0\r\n\r\n"}) {
    Listener l;
    l.say(std::string("HTTP/1.1 200") + part);
    CHECK(l.post() == 200 && l.took == kLimit);
  }

  // A listener that never gets to a status is let go at the limit.
  {
    Listener l;
    CHECK(l.post() == 0 && l.took == kLimit);
  }
  {
    Listener l;
    CHECK(l.post(0, espn::kHookLimitMs) == 0 && l.took == espn::kHookLimitMs);
  }
  {
    Listener l;
    l.say("HTTP/1.1 2");  // starts one and stops
    CHECK(l.post() == 0 && l.took == kLimit);
  }
  {
    // Starts late, then stops: the second wait gets only what is left.
    Listener l;
    l.say("HTTP", kLimit - 50);
    CHECK(l.post() == 0 && l.took == kLimit && wire.wait_ms == 50);
  }
  {
    // One byte every 100 ms: each wait is short, all of them together are not.
    Listener l;
    for (char c : std::string("HTTP/1.1 200"))
      l.say(std::string(1, c), 100);
    CHECK(l.post() == 0 && l.took == kLimit);
  }

  // The time spent before and while it connects counts too.
  {
    Listener l;
    l.say("HTTP/1.1 200 OK\r\n\r\n");
    CHECK(l.post(kLimit) == 0 && l.http.length == -1);  // used up by the name's lookup
    CHECK(l.post(kLimit - 100) == 200 && l.took == kLimit);
    CHECK(l.http.connect_timeout == 100 && l.http.timeout == 100);
  }
  {
    // Connecting has its own shorter limit, and never more than what is left.
    Listener l;
    l.say("HTTP/1.1 200 OK\r\n\r\n").hang_up();
    CHECK(l.post(0, espn::kHookLimitMs) == 200);
    CHECK(l.http.connect_timeout == espn::kHookConnectMs && l.http.timeout == (int) espn::kHookLimitMs);
  }
  {
    Listener l;
    l.http.connecting = []() { wire.clock += 100; };
    CHECK(l.post() == 0 && l.took == kLimit && l.http.timeout == (int) kLimit - 100);
  }
  {
    Listener l;
    l.say("HTTP/1.1 200 OK\r\n\r\n");
    l.http.connecting = []() { wire.clock += kLimit; };
    CHECK(l.post() == 0 && l.http.sent.empty());
  }

  // No answer: nobody there, a connection lost in the request or before a
  // status, no socket, and something that isn't HTTP.
  {
    Listener gone;
    gone.http.connects = false;
    CHECK(gone.post() == 0 && gone.took == 0 && gone.http.sent.empty());
  }
  {
    Listener dropped;
    dropped.http.takes = 10;
    CHECK(dropped.post() == 0 && dropped.took == 0);
  }
  {
    Listener closed;
    closed.say("HTTP/1.1").hang_up();
    CHECK(closed.post() == 0 && closed.took == 0);
  }
  {
    Listener none;
    none.http.fd = -1;
    CHECK(none.post() == 0 && none.took == 0);
  }
  for (const char *bad : {"SSH-2.0-OpenSSH_9.6\r\n", "HTTP/1.1 2x0 OK\r\n", "HTTP/1.1-200 OK\r\n"}) {
    Listener l;
    l.say(bad);
    CHECK(l.post() == 0 && l.took == 0);
  }
  printf("hook send: %d checks, %d failures\n", checks, failures);
  return failures != 0;
}
