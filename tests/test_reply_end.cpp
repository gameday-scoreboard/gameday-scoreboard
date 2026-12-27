// Host test for the end of a reply on a kept ESPN connection (reply_end.h):
// a read that stops early leaves nothing for the next one. It runs on the
// stand-in client in reply_stubs/. Build with `make` in tests/.
#include <algorithm>
#include <cstdio>
#include <string>

#include "reply_end.h"

static int failures = 0, checks = 0;
#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

static const std::string kOld = R"({"id":"OLD","start":"old-start","end":"old-end"})";
static const std::string kNew = R"({"id":"NEW","pad":""})";
static const std::string kNext = R"({"id":"NEXT"})";

static void send(FakeHttp &http) {
  CHECK(esp_http_client_open(&http, 0) == ESP_OK);
  CHECK(esp_http_client_fetch_headers(&http) >= 0);
}
// Up to `max` bytes of the body, in the 1, 2, 4... byte steps a read with a
// time limit takes (ReadPace::ask).
static std::string take(FakeHttp &http, size_t max) {
  std::string got;
  char buf[1024];
  for (size_t ask = 1; got.size() < max; ask = std::min(2 * ask, sizeof(buf))) {
    const int n = esp_http_client_read(&http, buf, (int) std::min(ask, max - got.size()));
    if (n <= 0)
      break;
    got.append(buf, (size_t) n);
  }
  return got;
}
static std::string next_body(FakeHttp &http) {
  send(http);
  return take(http, 4096);
}

int main() {
  // The first read is stopped with none, one, some or all but one of the
  // bytes that came with the headers read, and with the rest of the body
  // still to come or not. Each read after it gets its own body.
  for (size_t used : {(size_t) 0, (size_t) 1, (size_t) 31, kOld.size() - 1}) {
    for (const char *later : {"", "the rest of a long body"}) {
      FakeHttp http;
      http.replies = {{kOld, later}, {kNew, ""}, {kNext, ""}};
      send(http);
      CHECK(take(http, used) == kOld.substr(0, used));
      CHECK(!espn::end_reply(&http, false));
      CHECK(next_body(http) == kNew);
      CHECK(espn::end_reply(&http, true));
      CHECK(next_body(http) == kNext);
      CHECK(http.connects == 2 && http.asserts == 0);
    }
  }
  // The same when the next body comes after its headers.
  {
    FakeHttp http;
    http.replies = {{kOld, ""}, {"", kNew}};
    send(http);
    take(http, 31);
    espn::end_reply(&http, false);
    CHECK(next_body(http) == kNew);
  }
  // A chunked reply whose last chunk came with the headers is complete with
  // bytes unread (a 404's body, gzip's trailer): the connection stays open,
  // and the next read still gets its own body.
  for (size_t used : {(size_t) 0, kOld.size() - 8}) {
    FakeHttp http;
    http.replies = {{kOld, ""}, {kNew, ""}};
    send(http);
    take(http, used);
    CHECK(espn::end_reply(&http, true));
    CHECK(next_body(http) == kNew);
    CHECK(http.connects == 1 && http.asserts == 0);
  }
  // A reply read to its end keeps the connection, unless the server closes it.
  {
    FakeHttp http;
    http.replies = {{kOld, "", false}, {kNew, ""}};
    send(http);
    CHECK(take(http, 4096) == kOld);
    CHECK(!espn::end_reply(&http, true));
    CHECK(next_body(http) == kNew);
    CHECK(http.connects == 2);
  }
  // What the stand-in keeps through a close is what ESP-IDF's client keeps:
  // these bodies are the ones 5.5.6 and 6.1.1 gave for the same reads.
  {
    FakeHttp none, some, apart;
    none.replies = some.replies = {{kOld, ""}, {kNew, ""}};
    apart.replies = {{kOld, ""}, {"", kNew}};
    for (FakeHttp *http : {&none, &some, &apart}) {
      send(*http);
      take(*http, http == &none ? 0 : 31);
      esp_http_client_close(http);
    }
    CHECK(next_body(none) == kOld + kNew && none.asserts == 0);
    CHECK(next_body(some) == R"({"id":"OLD","star{"id":"NEW","pad":""})" && some.asserts == 1);
    CHECK(next_body(apart) == R"(,"end":"old-end"})" + kNew && apart.asserts == 0);
  }
  printf("reply end: %d checks, %d failures\n", checks, failures);
  return failures != 0;
}
