// Host test for one webhook post (hook_send.h): the status it reports, and
// that one time limit covers all of it, whatever the listener sends. The
// client is the stand-in in hook_stubs/; the answer comes over a real
// socket. Build with `make` in tests/.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include <unistd.h>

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

static uint32_t g_skip = 0;  // time that passed without waiting for it
static uint32_t now_ms() {
  using namespace std::chrono;
  static const auto start = steady_clock::now();
  // Near the top, so the clock wraps during the test.
  return 0xFFFFFF00u + g_skip + (uint32_t) duration_cast<milliseconds>(steady_clock::now() - start).count();
}

static const std::string kBody = "{\"event\":\"gameday_score\"}";
static const uint32_t kLimit = 300;

struct Listener {
  int fd[2];
  FakeHttp http;
  Listener() {
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fd) != 0)
      perror("socketpair");
    http.fd = fd[0];
  }
  ~Listener() {
    ::close(fd[0]);
    ::close(fd[1]);
  }
  void say(const std::string &s) { CHECK(::send(fd[1], s.data(), s.size(), MSG_NOSIGNAL) == (ssize_t) s.size()); }
  void hang_up() { ::shutdown(fd[1], SHUT_WR); }
  int post(uint32_t since) {
    return espn::hook_send(&http, kBody.data(), (int) kBody.size(), since, kLimit, now_ms);
  }
};

// The answer, and how long the post took.
static int timed(Listener &l, uint32_t &took) {
  const uint32_t since = now_ms();
  const int status = l.post(since);
  took = now_ms() - since;
  return status;
}

// It took the whole limit and not much more.
static bool let_go(uint32_t took) { return took >= kLimit - 20 && took < kLimit + 200; }

// `unit` over and over, one every 20 ms, until the post is over.
static int while_sending(const std::string &first, const std::string &unit, uint32_t &took) {
  Listener l;
  std::atomic<bool> stop{false};
  std::thread t([&]() {
    ::send(l.fd[1], first.data(), first.size(), MSG_NOSIGNAL);
    while (!stop) {
      ::send(l.fd[1], unit.data(), unit.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  });
  const int status = timed(l, took);
  stop = true;
  t.join();
  return status;
}

int main() {
  uint32_t took = 0;
  // Whatever status the listener gives is what the page shows, with or
  // without the rest of an answer behind it.
  for (const char *rest : {" OK\r\nContent-Length: 0\r\n\r\n", "\r\n\r\n", ""}) {
    for (int status : {200, 204, 302, 401, 404, 500}) {
      Listener l;
      l.say("HTTP/1.1 " + std::to_string(status) + rest);
      l.hang_up();
      CHECK(timed(l, took) == status && took < kLimit / 2);
      CHECK(l.http.sent == kBody && l.http.length == (int) kBody.size());
      CHECK(l.http.headers == "Connection: close\n");
    }
  }
  {
    Listener l;
    l.say("HTTP/1.0 200 OK\r\n\r\nok");
    l.hang_up();
    CHECK(timed(l, took) == 200 && took < kLimit / 2);
  }

  // A script that writes its answer bit by bit before it does its job: the
  // panel stays until it is done, and leaves nothing unread.
  {
    Listener l;
    std::atomic<bool> all_sent{false};
    std::thread t([&]() {
      bool ok = true;
      for (const char *part : {"HTTP/1.1 200 OK\r\n\r\n", "step 1\n", "step 2\n", "step 3\n"}) {
        ok = ok && ::send(l.fd[1], part, strlen(part), MSG_NOSIGNAL) == (ssize_t) strlen(part);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
      }
      all_sent = ok;
      l.hang_up();
    });
    CHECK(timed(l, took) == 200 && all_sent && took < kLimit);
    char more;
    CHECK(::recv(l.fd[0], &more, 1, MSG_DONTWAIT) == 0);
    t.join();
  }

  // Headers, one header line or a body that never end, or a listener that
  // doesn't hang up: its status, and it is let go at the limit.
  CHECK(while_sending("HTTP/1.1 200 OK\r\n", "X-More: 1\r\n", took) == 200 && let_go(took));
  CHECK(while_sending("HTTP/1.1 200 OK\r\nX-Long: ", "a", took) == 200 && let_go(took));
  CHECK(while_sending("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", "1\r\na\r\n", took) == 200 &&
        let_go(took));
  {
    Listener l;
    l.say("HTTP/1.1 200 OK\r\n\r\nok");
    CHECK(timed(l, took) == 200 && let_go(took));
  }

  // A listener that keeps the connection open anyway: the post is over as soon
  // as the answer is complete.
  for (const char *whole : {
           " OK\r\nContent-Length: 0\r\n\r\n",
           " OK\r\ncontent-length:5\r\nX-Long: 0123456789012345678901234567890123456789\r\n\r\nhello",
           " OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\n\r\n",
           " OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n",
           " OK\nContent-Length: 2\n\nok",
       }) {
    Listener l;
    l.say(std::string("HTTP/1.1 200") + whole);
    CHECK(timed(l, took) == 200 && took < kLimit / 2);
    char more;
    CHECK(::recv(l.fd[0], &more, 1, MSG_DONTWAIT) == -1);  // all of it was read
  }
  {
    Listener l;
    l.say("HTTP/1.1 204 No Content\r\n\r\n");
    CHECK(timed(l, took) == 204 && took < kLimit / 2);
  }
  // Less than it promised, or a chunk that only looks like the last: not over.
  for (const char *part : {" OK\r\nContent-Length: 100\r\n\r\nabcd",
                           " OK\r\nTransfer-Encoding: chunked\r\n\r\n10\r\n\r\nabcdefghijklmn\r\n",
                           " OK\r\nX: Content-Length: 0\r\n\r\n"}) {
    Listener l;
    l.say(std::string("HTTP/1.1 200") + part);
    CHECK(timed(l, took) == 200 && let_go(took));
  }

  // A listener that never gets to a status is let go at the limit.
  {
    Listener l;
    CHECK(timed(l, took) == 0 && let_go(took));
    l.say("HTTP/1.1 2");  // starts one and stops
    CHECK(timed(l, took) == 0 && let_go(took));
  }
  {
    // Starts late, then stops: the second wait gets only what is left.
    Listener l;
    std::thread t([&]() {
      std::this_thread::sleep_for(std::chrono::milliseconds(kLimit - 50));
      ::send(l.fd[1], "HTTP", 4, MSG_NOSIGNAL);
    });
    CHECK(timed(l, took) == 0 && let_go(took));
    t.join();
  }
  {
    // One byte every 100 ms: each wait is short, all of them together are not.
    Listener l;
    std::thread t([&]() {
      for (char c : std::string("HTTP/1.1 200")) {
        ::send(l.fd[1], &c, 1, MSG_NOSIGNAL);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
    });
    CHECK(timed(l, took) == 0 && let_go(took));
    t.join();
  }

  // The time spent before and while it connects counts too.
  {
    Listener l;
    l.say("HTTP/1.1 200 OK\r\n\r\n");
    CHECK(l.post(now_ms() - kLimit) == 0 && l.http.length == -1);  // used up by the name's lookup
    CHECK(l.post(now_ms() - kLimit + 100) == 200 && l.http.timeout <= 100 && l.http.timeout > 0);
  }
  {
    // Connecting has its own shorter limit, and never more than what is left.
    Listener l;
    l.say("HTTP/1.1 200 OK\r\n\r\n");
    l.hang_up();
    CHECK(espn::hook_send(&l.http, "{}", 2, now_ms(), espn::kHookLimitMs, now_ms) == 200);
    CHECK(l.http.connect_timeout == espn::kHookConnectMs && l.http.timeout > espn::kHookConnectMs);
  }
  {
    Listener l;
    l.say("HTTP/1.1 200 OK\r\n\r\n");
    l.http.connecting = []() { g_skip += kLimit; };
    CHECK(l.post(now_ms()) == 0 && l.http.sent.empty());
  }

  // No answer: nobody there, a connection lost in the request or before a
  // status, no socket, and something that isn't HTTP.
  {
    Listener gone, dropped, closed, none;
    gone.http.connects = false;
    CHECK(timed(gone, took) == 0 && gone.http.sent.empty());
    dropped.http.takes = 10;
    CHECK(timed(dropped, took) == 0);
    closed.say("HTTP/1.1");
    ::shutdown(closed.fd[1], SHUT_WR);
    CHECK(timed(closed, took) == 0 && took < kLimit / 2);
    none.http.fd = -1;
    CHECK(timed(none, took) == 0);
  }
  for (const char *bad : {"SSH-2.0-OpenSSH_9.6\r\n", "HTTP/1.1 2x0 OK\r\n", "HTTP/1.1-200 OK\r\n"}) {
    Listener l;
    l.say(bad);
    CHECK(timed(l, took) == 0 && took < kLimit / 2);
  }
  printf("hook send: %d checks, %d failures\n", checks, failures);
  return failures != 0;
}
