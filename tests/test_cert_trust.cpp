// Host tests for cert_trust.h: which servers the panel reads from when it
// can't verify them. Build with `make` in tests/.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "cert_trust.h"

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

// mbedTLS's flag for a certificate made out to another name, and ESP-IDF's
// answer when it has no list at all.
static const uint32_t WRONG_NAME = 0x04;
static const int FATAL = -0x3000;

// How often a source file has some text.
static int count_in(const char *path, const std::string &what) {
  std::ifstream f(path, std::ios::binary);
  const std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  int n = 0;
  for (size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + what.size()))
    n++;
  return n;
}

int main() {
  const Source kinds[] = {Source::SCORES, Source::LOGOS, Source::FORECAST};

  // Two certificates, the upper one signed by a root the panel doesn't have
  for (Source kind : kinds) {
    for (uint32_t extra : {0u, kCertBadMd}) {
      CertCheck c;
      uint32_t flags = kCertNotTrusted | extra;
      CHECK(c.step(kCertVerifyFailed, 1, &flags, kind) == 0);
      CHECK(flags == 0);
      CHECK(!c.unverified());  // the server's own certificate is still to come
      CHECK(c.step(0, 0, &flags, kind) == 0);
      CHECK(c.unverified() && !c.refused());
    }
  }

  // A server that signed its own
  {
    CertCheck c;
    uint32_t flags = kCertNotTrusted;
    CHECK(c.step(kCertVerifyFailed, 0, &flags, Source::SCORES) == 0);
    CHECK(flags == 0 && c.unverified());
  }

  // A bad signature further down reads the same to mbedTLS, and stays refused:
  // under a root the panel knows, and under one it doesn't
  for (bool known_root : {true, false}) {
    for (uint32_t extra : {0u, kCertBadMd}) {
      CertCheck c;
      uint32_t flags = known_root ? 0 : kCertNotTrusted;
      CHECK(c.step(known_root ? 0 : kCertVerifyFailed, 1, &flags, Source::SCORES) == 0);
      flags = kCertNotTrusted | extra;
      CHECK(c.step(kCertVerifyFailed, 0, &flags, Source::SCORES) == kCertVerifyFailed);
      CHECK(flags == (kCertNotTrusted | extra));
      CHECK(!c.unverified() && !c.refused());
    }
  }

  // Any other read is refused: updates, keys, webhooks
  {
    CertCheck c;
    uint32_t flags = kCertNotTrusted;
    CHECK(c.step(kCertVerifyFailed, 1, &flags, Source::NONE) == kCertVerifyFailed);
    CHECK(flags == kCertNotTrusted);
    CHECK(c.refused() && !c.unverified());
  }

  // A certificate for another name stays refused, alone or under an unknown root
  {
    CertCheck c;
    uint32_t flags = kCertNotTrusted;
    CHECK(c.step(kCertVerifyFailed, 1, &flags, Source::SCORES) == 0);
    flags = WRONG_NAME;
    CHECK(c.step(0, 0, &flags, Source::SCORES) == 0);
    CHECK(flags == WRONG_NAME);  // mbedTLS ends the handshake on it
    CHECK(!c.unverified());
  }
  {
    CertCheck c;
    uint32_t flags = kCertNotTrusted | WRONG_NAME;
    CHECK(c.step(0, 0, &flags, Source::SCORES) == 0);
    CHECK(flags == (kCertNotTrusted | WRONG_NAME));
    CHECK(!c.unverified());
  }
  CHECK(!cert_unknown_root(kCertVerifyFailed, kCertNotTrusted | WRONG_NAME));

  // Any other failure stays one
  {
    CertCheck c;
    uint32_t flags = kCertNotTrusted;
    CHECK(c.step(FATAL, 0, &flags, Source::SCORES) == FATAL);
    CHECK(flags == kCertNotTrusted && !c.unverified() && !c.refused());
  }

  // The clock is never set from a server the panel can't verify: refused as for
  // no source at all, and seen as refused
  CHECK(may_go_unverified(Source::SCORES) && may_go_unverified(Source::LOGOS) && may_go_unverified(Source::FORECAST));
  CHECK(!may_go_unverified(Source::NONE) && !may_go_unverified(Source::CLOCK));
  {
    CertCheck c;
    uint32_t flags = kCertNotTrusted;
    CHECK(c.step(kCertVerifyFailed, 1, &flags, Source::CLOCK) == kCertVerifyFailed);
    CHECK(flags == kCertNotTrusted && c.refused() && !c.unverified());
  }

  // A server the panel can verify
  {
    CertCheck c;
    uint32_t flags = 0;
    CHECK(c.step(0, 1, &flags, Source::SCORES) == 0);
    CHECK(c.step(0, 0, &flags, Source::SCORES) == 0);
    CHECK(!c.unverified() && !c.refused());
  }

  // Only while the read runs, and back to what it was
  CHECK(source_here() == Source::NONE);
  {
    UnverifiedOk logos(Source::LOGOS);
    CHECK(source_here() == Source::LOGOS);
    {
      UnverifiedOk none(Source::NONE);
      CHECK(source_here() == Source::NONE);
    }
    CHECK(source_here() == Source::LOGOS);
  }
  CHECK(source_here() == Source::NONE);

  // The clock's refusal is the last read's: it stands while the next one runs,
  // and goes when that one fails for another reason, as in an outage
  CHECK(!clock_refusal.last_read());
  {
    ClockRead read;
    CHECK(source_here() == Source::CLOCK);
    CHECK(clock_refusal.refused() && clock_refusal.last_read());
  }
  CHECK(source_here() == Source::NONE && clock_refusal.last_read());
  {
    ClockRead read;
    CHECK(clock_refusal.last_read());
    CHECK(!clock_refusal.refused());  // not news
  }
  CHECK(clock_refusal.last_read());
  {
    ClockRead read;
    CHECK(clock_refusal.last_read());
  }
  CHECK(!clock_refusal.last_read());
  {
    ClockRead read;
    CHECK(clock_refusal.refused());
  }
  CHECK(clock_refusal.last_read());

  // It counts for a day
  CHECK(!unverified_lately(0, 5));
  CHECK(unverified_lately(5, 5));
  CHECK(unverified_lately(5, 5 + kUnverifiedForS - 1));
  CHECK(!unverified_lately(5, 5 + kUnverifiedForS));

  CHECK(std::string(source_word(Source::SCORES)) == "scores");
  CHECK(std::string(source_word(Source::LOGOS)) == "logos");
  CHECK(std::string(source_word(Source::FORECAST)) == "forecast");
  CHECK(std::string(source_word(Source::CLOCK)) == "clock");

  const char *const PANEL = "../components/gameday/gameday.cpp", *const LOGO_READS = "../components/gameday/logo_cache.cpp";

  // The state's list, left out when there is nothing in it. The widest fits.
  const auto listed = [](Unverified u) {
    char out[kUnverifiedJsonMax];
    unverified_json(out, u);
    return std::string(out);
  };
  CHECK(listed({}) == "");
  CHECK(listed({true, false, false, false, false}) == "[\"scores\"]");
  CHECK(listed({false, false, false, false, true}) == "[\"updates\"]");
  CHECK(listed({false, true, false, false, true}) == "[\"logos\",\"updates\"]");
  CHECK(listed({false, false, false, true, true}) == "[\"clock\",\"updates\"]");
  CHECK(listed({true, true, true, true, true}) == "[\"scores\",\"logos\",\"forecast\",\"clock\",\"updates\"]");
  // It goes in as each state is sent. A panel left on the Clock hardly ever
  // rebuilds the kept document, so one written there would be hours old.
  CHECK(count_in(PANEL, "unverified_json(unverified, ::espn::unverified_now(this->clock_set_()));") == 1);
  CHECK(count_in(PANEL, "doc[\"unverified\"]") == 0);

  // Only the reads of scores, logos and the forecast may go unverified. A new
  // one here must be public data, with no key or password in it.
  CHECK(count_in(PANEL, "UnverifiedOk ") == 2);
  CHECK(count_in(PANEL, "UnverifiedOk unverified_ok(::espn::Source::SCORES);") == 1);
  CHECK(count_in(PANEL, "UnverifiedOk unverified_ok(own || j.need_wx == 5 ? ::espn::Source::NONE : ::espn::Source::FORECAST);") == 1);
  // A read ESPN forwards goes on for no source, set last before http_request
  // makes it, so a sign-in network's login page can't answer for ESPN
  CHECK(count_in(PANEL, "::espn::source_here() = ::espn::Source::NONE;\n    }\n  }\n  if (alone) {\n") == 1);
  // The owner's weather key goes out in one place, on that read alone
  CHECK(count_in(PANEL, "const bool own = j.need_wx == 11;") == 1);
  CHECK(count_in(PANEL, "\"apikey\"") == 1);
  CHECK(count_in(PANEL, "j.wx_key") == 1);
  CHECK(count_in(PANEL, "if (own)\n    headers.push_back({\"apikey\", j.wx_key});") == 1);
  CHECK(count_in(LOGO_READS, "UnverifiedOk ") == 1);
  // The clock read names itself, and only it does
  CHECK(count_in(PANEL, "ClockRead clock_read;\n    auto container = this->http_->get(HTTP_CLOCK_URL") == 1);
  CHECK(count_in(PANEL, "ClockRead ") == 1 && count_in(PANEL, "Source::CLOCK") == 0);
  // A tapped check and a Follow beta switch forget how the last look for an
  // update went. The panel's own two don't: in an outage they learn nothing
  // about the server, and the notice stays up.
  CHECK(count_in(PANEL, "beta_update_->update()") == 4);
  CHECK(count_in(PANEL, "::espn::forget_update_refusal();\n  this->beta_update_->update();") == 1);
  CHECK(count_in(PANEL, "::espn::forget_update_refusal();\n    this->beta_update_->update();") == 1);
  CHECK(count_in(PANEL, "forget_update_refusal();") == 2);
  // Any look that reaches a server forgets it too, on its own
  CHECK(count_in("../components/gameday/cert_trust.cpp", "s_update_refused = false;") == 2);

  printf("cert trust: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
