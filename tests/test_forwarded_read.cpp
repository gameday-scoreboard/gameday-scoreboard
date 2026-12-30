// Host test for a read ESPN forwards to a new address (forwarded_read.h). The
// kept connection is the stand-in client in reply_stubs/, which follows
// nothing, as the panel's is set up. Build with `make` in tests/.
#include <cstdio>
#include <memory>
#include <string>
#include <utility>

#include "captive.h"
#include "cert_trust.h"
#include "forwarded_read.h"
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

static const std::string kScores = R"({"events":[{"id":"401772900"}]})";
static const std::string kMoved = "<html><body>301 Moved Permanently</body></html>";
static const std::string kLogin = "<html><body>Sign in to the hotel's Wi-Fi</body></html>";

struct Reply {
  int status_code;
  std::string body;
  FakeHttp *http;  // the kept client it reads from, nullptr for http_request's
  bool ended{false};
  Reply(int status, std::string text, FakeHttp *client) : status_code(status), body(std::move(text)), http(client) {}
  Reply(const Reply &) = delete;  // a copy's destructor would end the read early
  void end() {
    if (!this->ended && this->http != nullptr)
      espn::end_reply(this->http, true);
    this->ended = true;
  }
  ~Reply() { this->end(); }
};
using ReplyPtr = std::shared_ptr<Reply>;

// One read the way GamedayComponent::open_ makes it: on the kept connection,
// then, for a forward to follow, through http_request, which gets `beyond`.
struct Panel {
  std::unique_ptr<FakeHttp> kept;
  int followed{0};
  int open_at_follow{-1};  // kept clients alive when http_request started
  bool ended_first{false};

  ReplyPtr read(int status, const std::string &body, bool vouched, bool time_up, ReplyPtr beyond) {
    if (this->kept == nullptr)
      this->kept = std::make_unique<FakeHttp>();
    FakeHttp *http = this->kept.get();
    http->replies.push_back({body, ""});
    CHECK(esp_http_client_open(http, 0) == ESP_OK);
    CHECK(esp_http_client_fetch_headers(http) >= 0);
    auto first = std::make_shared<Reply>(status, body, http);
    std::weak_ptr<Reply> seen = first;
    const bool follow = espn::leave_for_forward(first, vouched, time_up, [&]() {
      this->ended_first = seen.expired();  // its destructor reads the client
      this->kept = nullptr;
    });
    if (!follow)
      return first;
    CHECK(first == nullptr);
    this->followed++;
    this->open_at_follow = this->kept != nullptr;
    return beyond;
  }
};

static ReplyPtr answer(int status, const std::string &body) {
  return std::make_shared<Reply>(status, body, nullptr);
}

int main() {
  // A live game's read, forwarded: the panel ends up with the scores, on one
  // connection at a time.
  for (int status : {301, 302, 303, 307, 308}) {
    Panel p;
    ReplyPtr got = p.read(status, kMoved, true, false, answer(200, kScores));
    CHECK(got != nullptr && got->status_code == 200 && got->body == kScores);
    CHECK(p.followed == 1 && p.open_at_follow == 0 && p.ended_first);
    // The next read opens the kept connection again and is forwarded again.
    got = p.read(status, kMoved, true, false, answer(200, kScores));
    CHECK(got != nullptr && got->body == kScores && p.followed == 2);
  }

  // Every other answer is handed on as it came, and the connection stays.
  for (int status : {200, 204, 300, 304, 400, 403, 404, 429, 500, 503}) {
    Panel p;
    ReplyPtr got = p.read(status, kScores, true, false, answer(200, "not this"));
    CHECK(got != nullptr && got->status_code == status && got->body == kScores && !got->ended);
    CHECK(p.followed == 0 && p.kept != nullptr);
    char buf[64] = {};
    CHECK(esp_http_client_read(p.kept.get(), buf, sizeof(buf)) == (int) kScores.size() && kScores == buf);
    got->end();
    got = p.read(200, kScores, true, false, nullptr);
    CHECK(got->status_code == 200 && p.kept->connects == 1);
  }

  // No answer at all, and a new address that doesn't answer or refuses.
  {
    bool touched = false;
    ReplyPtr none;
    CHECK(!espn::leave_for_forward(none, true, false, [&]() { touched = true; }) && !touched);
    Panel p;
    CHECK(p.read(301, kMoved, true, false, nullptr) == nullptr);
    ReplyPtr got = p.read(301, kMoved, true, false, answer(503, ""));
    CHECK(got != nullptr && got->status_code == 503);
  }

  // The job's time is up: no second read, and the forward is a failed one.
  {
    Panel p;
    ReplyPtr got = p.read(301, kMoved, true, true, answer(200, kScores));
    CHECK(got != nullptr && got->status_code == 301 && p.followed == 0);
  }

  // A sign-in network in ESPN's place. Its certificate has a root nobody
  // knows, which a scores read lets through, so its redirect comes back on
  // the kept connection. The login page never counts as ESPN answering, and
  // the Wi-Fi check, which reads over plain http, still sees a sign-in page.
  {
    espn::CertCheck portal;
    uint32_t flags = espn::kCertNotTrusted;
    CHECK(portal.step(espn::kCertVerifyFailed, 1, &flags, espn::Source::SCORES) == 0);
    flags = 0;
    CHECK(portal.step(0, 0, &flags, espn::Source::SCORES) == 0);
    CHECK(portal.unverified());
    Panel p;
    ReplyPtr got = p.read(302, "", !portal.unverified(), false, answer(200, kLogin));
    CHECK(got != nullptr && got->status_code == 302 && p.followed == 0);
    CHECK(espn::classify_probe(302, "https://login.hotel.example/?next=espn", "", "") == espn::Probe::CAPTIVE);
  }

  // The network takes ESPN's place after ESPN's own forward. The follow-up
  // read is made for no source, so the same certificate is refused, and the
  // scores read's scope puts back what was there before it.
  {
    const auto handshake = [](espn::CertCheck &check) {
      uint32_t flags = espn::kCertNotTrusted;
      return check.step(espn::kCertVerifyFailed, 1, &flags, espn::source_here());
    };
    espn::ReadFor outside(espn::Source::FORECAST);
    {
      espn::UnverifiedOk scores(espn::Source::SCORES);
      espn::CertCheck before, portal;
      CHECK(handshake(before) == 0);
      espn::source_here() = espn::Source::NONE;
      CHECK(handshake(portal) == espn::kCertVerifyFailed && portal.refused());
    }
    CHECK(espn::source_here() == espn::Source::FORECAST);
  }

  printf("forwarded read: %d checks, %d failures\n", checks, failures);
  return failures != 0;
}
