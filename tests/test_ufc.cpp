// Host tests for the UFC page (components/gameday/ufc.h, ufc_page.h): the
// scoreboard and bout parsers on ESPN documents recorded on fight night
// (UFC Fight Night: Adesanya vs Kopylov, 12/5/2026, and UFC 335, 12/12) and
// before UFC 335, which bout the board shows for each follow choice, how
// often it reads, the round clock and a round ESPN calls over while it's
// fought, the names and records, the fighters' pictures, the bout board
// drawn at both widths, and the knockdown flash (ufc_moment.h).
// Build with `make` in tests/.
//   ./build/test_ufc --frames DIR    also writes the frames as PPM pictures
//
// Expected values come from the recordings read with Python's json module
// (fixtures/ufc/README.md), not from the code under test.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ufc.h"
#include "ufc_column.h"
#include "ufc_moment.h"
#include "ufc_page.h"
#include "ufc_result.h"
#include "ufc_splash.h"
#include "ufc_week.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
    }                                                                          \
  } while (0)

#define CHECK_EQ(a, b)                                                         \
  do {                                                                         \
    checks++;                                                                  \
    auto va = (a);                                                             \
    auto vb = (b);                                                             \
    if (!(va == vb)) {                                                         \
      failures++;                                                              \
      std::ostringstream os;                                                   \
      os << va << " != " << vb;                                                \
      printf("FAIL %s:%d: %s: %s\n", __FILE__, __LINE__, #a, os.str().c_str()); \
    }                                                                          \
  } while (0)

#define CHECK_STR(a, b) CHECK_EQ(std::string(a), std::string(b))

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

struct StrSource : ByteSource {
  explicit StrSource(const std::string &s) : s(s) {}
  size_t next_block(char *dst, size_t n) override {
    size_t k = std::min(n, s.size() - i);
    memcpy(dst, s.data() + i, k);
    i += k;
    return k;
  }
  const std::string &s;
  size_t i{0};
};

static UfcCard card(const char *name) {
  std::string doc = slurp((std::string("fixtures/ufc/") + name).c_str());
  UfcCard c;
  StrSource src(doc);
  const bool ok = parse_ufc_card_from(src, c);
  if (!ok)
    printf("FAIL parse %s\n", name);
  checks++;
  failures += ok ? 0 : 1;
  return c;
}

static UfcResult result(const char *name, uint32_t bout) {
  std::string doc = slurp((std::string("fixtures/ufc/status_") + name + ".json").c_str());
  UfcResult r;
  StrSource src(doc);
  CHECK(parse_ufc_result_from(src, bout, r));
  CHECK_EQ(r.bout, bout);
  return r;
}

static UfcFollow follow(UfcCards cards, const char *fighters = "") {
  UfcFollow f{};
  f.cards = (uint8_t) cards;
  CHECK(ufc_fighters_from(fighters, f));
  return f;
}
static const UfcFollow kWhole = follow(UfcCards::ALL);

// Times worked out from the documents' dates by hand
static const int64_t kPrelims335 = 1797112800;  // 2026-12-12T22:00Z, UFC 335's first bout
static const int64_t kFightNight = 1796482200;  // 2026-12-05T14:50Z, the 12/5 card's prelims

static void test_words() {
  char b[32];
  ufc_surname(b, sizeof(b), "I. Machado Garry", "Ian Machado Garry");
  CHECK_STR(b, "MACHADO GARRY");
  ufc_surname(b, sizeof(b), "M. Rębecki", "Mateusz Rębecki");
  CHECK_STR(b, "REBECKI");  // ę is U+0119, Latin Extended-A
  ufc_surname(b, sizeof(b), "R. Conceição", "Roque Conceição");
  CHECK_STR(b, "CONCEICAO");
  ufc_surname(b, sizeof(b), "Mizuki", "Mizuki");  // one name, no initial
  CHECK_STR(b, "MIZUKI");
  ufc_surname(b, sizeof(b), nullptr, "Jon Jones");
  CHECK_STR(b, "JONES");
  ufc_surname(b, sizeof(b), nullptr, "Kai Kamaka III");
  CHECK_STR(b, "KAMAKA III");
  ufc_surname(b, sizeof(b), nullptr, "Carlos Rodrigues Jr.");
  CHECK_STR(b, "RODRIGUES JR.");
  ufc_surname(b, sizeof(b), nullptr, "Kamaka III");
  CHECK_STR(b, "KAMAKA III");
  ufc_surname(b, sizeof(b), nullptr, nullptr);
  CHECK_STR(b, "");
  ufc_surname(b, 8, "A. Abdurakhimov", nullptr);  // cut to the buffer
  CHECK_STR(b, "ABDURAK");

  ufc_record(b, sizeof(b), "24-6-0");
  CHECK_STR(b, "24-6");
  ufc_record(b, sizeof(b), "15-10-2");
  CHECK_STR(b, "15-10-2");
  ufc_record(b, sizeof(b), "36-18-1");
  CHECK_STR(b, "36-18-1");
  ufc_record(b, sizeof(b), "10-0-0");
  CHECK_STR(b, "10-0");
  ufc_record(b, sizeof(b), "");
  CHECK_STR(b, "");

  CHECK(ufc_state("STATUS_SCHEDULED", "pre") == UfcState::SCHEDULED);
  CHECK(ufc_state("STATUS_PRE_FIGHT", "in") == UfcState::PRE_FIGHT);
  CHECK(ufc_state("STATUS_FIGHTERS_WALKING", "in") == UfcState::WALKOUT);
  CHECK(ufc_state("STATUS_FIGHTERS_INTRODUCTION", "in") == UfcState::INTRO);
  CHECK(ufc_state("STATUS_IN_PROGRESS", "in") == UfcState::LIVE);
  CHECK(ufc_state("STATUS_IN_PROGRESS_2", "in") == UfcState::LIVE);
  CHECK(ufc_state("STATUS_END_OF_ROUND", "in") == UfcState::BREAK);
  CHECK(ufc_state("STATUS_END_OF_FIGHT", "in") == UfcState::END);
  CHECK(ufc_state("STATUS_FINAL", "post") == UfcState::FINAL);
  CHECK(ufc_state("STATUS_CANCELED", "post") == UfcState::CANCELED);
  CHECK(ufc_state("STATUS_POSTPONED", "post") == UfcState::CANCELED);
  CHECK(ufc_state("STATUS_SOMETHING_NEW", "in") == UfcState::LIVE);
  CHECK(ufc_state("", "") == UfcState::SCHEDULED);

  // The weight line at each width's room
  ufc_weight_text(b, sizeof(b), "W STRAWWEIGHT", false, 25);
  CHECK_STR(b, "WOMEN'S STRAWWEIGHT");
  ufc_weight_text(b, sizeof(b), "W STRAWWEIGHT", false, 12);
  CHECK_STR(b, "W STRAW");
  ufc_weight_text(b, sizeof(b), "LIGHT HEAVYWEIGHT", false, 12);
  CHECK_STR(b, "LIGHT HEAVY");
  ufc_weight_text(b, sizeof(b), "MIDDLEWEIGHT", false, 12);
  CHECK_STR(b, "MIDDLEWEIGHT");
  ufc_weight_text(b, sizeof(b), "FLYWEIGHT", true, 25);
  CHECK_STR(b, "FLYWEIGHT TITLE");
  ufc_weight_text(b, sizeof(b), "FLYWEIGHT", true, 12);
  CHECK_STR(b, "TITLE FIGHT");
  ufc_weight_text(b, sizeof(b), "W STRAWWEIGHT", true, 25);
  CHECK_STR(b, "WOMEN'S STRAWWEIGHT TITLE");
  ufc_weight_text(b, sizeof(b), "LIGHT HEAVYWEIGHT", true, 12);
  CHECK_STR(b, "TITLE FIGHT");
  ufc_weight_text(b, sizeof(b), "", false, 12);
  CHECK_STR(b, "");

  ufc_fit(b, sizeof(b), "MACHADO GARRY", 12);
  CHECK_STR(b, "GARRY");
  ufc_fit(b, sizeof(b), "ADESANYA", 5);
  CHECK_STR(b, "ADESA");
  // A JR. or a III comes off first, and is never the name
  ufc_fit(b, sizeof(b), "RODRIGUES JR.", 13);
  CHECK_STR(b, "RODRIGUES JR.");
  ufc_fit(b, sizeof(b), "RODRIGUES JR.", 12);
  CHECK_STR(b, "RODRIGUES");
  ufc_fit(b, sizeof(b), "RODRIGUES JR", 11);
  CHECK_STR(b, "RODRIGUES");
  ufc_fit(b, sizeof(b), "KAMAKA III", 9);
  CHECK_STR(b, "KAMAKA");
  ufc_fit(b, sizeof(b), "MACHADO GARRY JR.", 12);
  CHECK_STR(b, "GARRY");
  ufc_fit(b, sizeof(b), "RODRIGUES SR.", 5);
  CHECK_STR(b, "RODRI");
  ufc_fit(b, sizeof(b), "DE LA IVANOV", 9);  // only a whole word is one
  CHECK_STR(b, "IVANOV");
  ufc_fit(b, sizeof(b), "JR.", 2);
  CHECK_STR(b, "JR");
}

static void test_cards() {
  // The main event in round 3, 2:17 left (21:28 UTC)
  UfcCard c = card("card_main_r3.json");
  CHECK(c.valid);
  CHECK_EQ(c.event, 600062700u);
  CHECK_STR(c.name, "UFC FIGHT NIGHT: ADESANYA VS KOPYLOV");
  CHECK_EQ((int) c.n, 14);
  const UfcBout &m = c.bout[13];
  CHECK_EQ(m.id, 401938020u);
  CHECK(m.state == UfcState::LIVE);
  CHECK_EQ((int) m.round, 3);
  CHECK_EQ((int) m.rounds, 5);
  CHECK_EQ((int) m.clock_s, 137);
  CHECK_STR(m.weight, "MIDDLEWEIGHT");
  CHECK_STR(m.red.name, "ADESANYA");  // order 1
  CHECK_STR(m.red.record, "24-6");
  CHECK_STR(m.blue.name, "KOPYLOV");
  CHECK_STR(m.blue.record, "16-5");
  CHECK(!m.red.winner && !m.blue.winner);
  CHECK_EQ(m.start, (int64_t) 1796493600);  // the main card, 18:00Z
  // The co-main, listed blue corner first: corners by ESPN's order
  const UfcBout &co = c.bout[12];
  CHECK(co.state == UfcState::FINAL);
  CHECK_EQ((int) co.round, 4);
  CHECK_EQ((int) co.clock_s, 228);  // stopped at 3:48 of round 4
  CHECK_STR(co.red.name, "MACHADO GARRY");
  CHECK(co.red.winner);
  CHECK_STR(co.blue.name, "AMOSOV");
  CHECK_STR(co.blue.record, "30-2");
  CHECK(!co.blue.winner);
  CHECK_STR(c.bout[5].red.name, "REBECKI");
  CHECK_STR(c.bout[3].red.record, "15-10-2");
  CHECK_EQ(ufc_pick(c, 0, kWhole), 13);
  CHECK_EQ(ufc_main(c), 13);
  CHECK_EQ(ufc_every(c, 1796520480), kUfcLiveMs);

  // Before UFC 335: every bout scheduled
  UfcCard pre = card("card_pre.json");
  CHECK_EQ(pre.event, 600061401u);
  CHECK_EQ((int) pre.n, 13);
  CHECK_EQ(ufc_main(pre), 12);
  CHECK_EQ(ufc_pick(pre, 0, kWhole), 12);  // the main event, with its start
  CHECK_STR(pre.bout[12].red.name, "OLIVEIRA");
  CHECK_STR(pre.bout[12].blue.name, "LOPES");
  CHECK_STR(pre.bout[1].weight, "W STRAWWEIGHT");
  CHECK_STR(pre.bout[9].weight, "CATCH WEIGHT");
  CHECK_STR(pre.bout[0].red.name, "CONCEICAO");
  CHECK_EQ(pre.bout[0].start, kPrelims335);
  CHECK(pre.bout[12].state == UfcState::SCHEDULED);
  CHECK(!ufc_underway(pre));
  // Days out it reads every half hour, in the hour before every minute
  CHECK_EQ(ufc_every(pre, kPrelims335 - 2 * 86400), kUfcIdleMs);
  CHECK_EQ(ufc_every(pre, kPrelims335 - 30 * 60), kUfcNearMs);
  CHECK_EQ(ufc_every(pre, kPrelims335 + 5 * 60), kUfcNearMs);  // late: still close

  // Walkouts: the bout before final 4 minutes ago and held, then the walkout
  UfcCard w = card("card_walkout.json");
  CHECK(w.bout[1].state == UfcState::WALKOUT);
  CHECK_STR(w.bout[1].red.name, "TULIO");
  CHECK_STR(w.bout[1].blue.name, "PARK");
  CHECK_EQ(ufc_pick(w, w.bout[0].id, kWhole), 0);  // held
  CHECK_EQ(ufc_pick(w, 0, kWhole), 1);
  CHECK_EQ(ufc_every(w, kFightNight), kUfcLiveMs);

  // The bout before is final with no finish time yet, the next before its walkout
  UfcCard p = card("card_prefight.json");
  CHECK(p.bout[0].state == UfcState::FINAL);
  CHECK_EQ((int) p.bout[0].clock_s, 0);
  CHECK(p.bout[1].state == UfcState::PRE_FIGHT);
  CHECK_EQ(ufc_pick(p, 0, kWhole), 1);

  // Round 1, 3:32 left; the held bout gives way once the next one is on
  UfcCard l = card("card_live_r1.json");
  CHECK(l.bout[1].state == UfcState::LIVE);
  CHECK_EQ((int) l.bout[1].round, 1);
  CHECK_EQ((int) l.bout[1].clock_s, 212);
  CHECK_EQ(ufc_pick(l, l.bout[0].id, kWhole), 1);

  // The break after round 1, and the end of the fight before the result
  UfcCard br = card("card_break.json");
  CHECK(br.bout[1].state == UfcState::BREAK);
  CHECK_EQ((int) br.bout[1].round, 1);
  CHECK_EQ(ufc_pick(br, 0, kWhole), 1);
  UfcCard e = card("card_end.json");
  CHECK(e.bout[1].state == UfcState::END);
  CHECK_EQ((int) e.bout[1].round, 3);
  CHECK_EQ(ufc_pick(e, 0, kWhole), 1);

  // Every bout final: the main event's result, read every 10 minutes
  UfcCard d = card("card_done.json");
  CHECK_EQ(ufc_pick(d, 0, kWhole), 13);
  CHECK_EQ(ufc_every(d, kFightNight + 86400), kUfcDoneMs);
  CHECK(d.bout[13].state == UfcState::FINAL);
  // Held, the bout that ended stays until the caller lets it go
  CHECK_EQ(ufc_pick(d, d.bout[13].id, kWhole), 13);
  CHECK_EQ(ufc_pick(d, d.bout[2].id, kWhole), 2);
  CHECK_EQ(ufc_pick(d, 12345, kWhole), 13);  // a held bout ESPN dropped
  // Three minutes with bouts to come, 15 for the last one of the night
  CHECK_EQ(ufc_hold_ms(d, d.bout[13].id), 15u * 60 * 1000);
  CHECK_EQ(ufc_hold_ms(e, e.bout[1].id), 3u * 60 * 1000);
  UfcCard one = d;
  one.bout[13].state = UfcState::SCHEDULED;
  CHECK_EQ(ufc_hold_ms(one, one.bout[12].id), 3u * 60 * 1000);
  // An earlier bout keeps its three minutes once the main event is over: the
  // co-main, ended under 15 minutes before it, isn't held again
  CHECK_EQ(ufc_hold_ms(d, d.bout[12].id), 3u * 60 * 1000);
  CHECK_EQ(ufc_hold_ms(d, 0), 3u * 60 * 1000);
  // With the main event cancelled the co-main is the night's last
  UfcCard cut = d;
  cut.bout[13].state = UfcState::CANCELED;
  CHECK_EQ(ufc_hold_ms(cut, cut.bout[12].id), 15u * 60 * 1000);
  CHECK_EQ(ufc_hold_ms(cut, cut.bout[11].id), 3u * 60 * 1000);
}

// What the owner follows. ESPN's own card parts (its fightcenter document)
// put the 12/5 card's last six bouts, from index 8, on the main card, and
// its ids are 4275043 and 5138111 for the corners of bout 1 (Park, Tulio),
// 4285679 for Adesanya and 4300149 for Kopylov in the main event.
static void test_follow() {
  const UfcFollow kMain = follow(UfcCards::MAIN), kMainCard = follow(UfcCards::MAIN_CARD),
                  kOff = follow(UfcCards::OFF);
  const UfcFollow kPark = follow(UfcCards::OFF, "4275043:Park");
  const UfcFollow kMainPark = follow(UfcCards::MAIN, "4275043:Park");
  CHECK(follow(UfcCards::MAIN).cards == UfcFollow{}.cards);  // never saved: main events

  // A prelim (bout 1) in round 1
  UfcCard l = card("card_live_r1.json");
  for (int i = 0; i < l.n; i++) {
    CHECK_EQ(ufc_follows(l, i, kMain), i == 13);
    CHECK_EQ(ufc_follows(l, i, kMainCard), i >= 8);
    CHECK_EQ(ufc_follows(l, i, kWhole), true);
    CHECK_EQ(ufc_follows(l, i, kOff), false);
    CHECK_EQ(ufc_follows(l, i, kPark), i == 1);
    CHECK_EQ(ufc_follows(l, i, kMainPark), i == 1 || i == 13);
  }
  CHECK(!ufc_follows(l, -1, kWhole) && !ufc_follows(l, l.n, kWhole));
  CHECK_EQ(ufc_pick(l, 0, kMain), 13);
  CHECK_EQ(ufc_pick(l, 0, kMainCard), 8);
  CHECK_EQ(ufc_pick(l, 0, kWhole), 1);
  CHECK_EQ(ufc_pick(l, 0, kOff), -1);
  CHECK_EQ(ufc_pick(l, 0, kPark), 1);
  CHECK_EQ(ufc_pick(l, 0, kMainPark), 1);
  CHECK_EQ(ufc_pick(l, 0, follow(UfcCards::OFF, "5138111:Tulio")), 1);  // either corner
  CHECK_EQ(ufc_pick(l, 0, follow(UfcCards::OFF, "1:Nobody")), -1);      // not on this card
  // The bouts before each: the one on and the rest of the prelims
  CHECK_EQ((int) ufc_ahead(l, 1), 0);
  CHECK_EQ((int) ufc_ahead(l, 8), 7);
  CHECK_EQ((int) ufc_ahead(l, 13), 12);

  // A bout held after its result only for an owner who follows it
  UfcCard w = card("card_walkout.json");
  CHECK_EQ(ufc_pick(w, w.bout[0].id, kWhole), 0);
  CHECK_EQ(ufc_pick(w, w.bout[0].id, kMain), 13);
  CHECK_EQ(ufc_pick(w, w.bout[0].id, kPark), 1);

  // The main event on: a fighter whose bout is over keeps its result up
  // with Fight cards off, and gives way to the main event otherwise
  UfcCard c = card("card_main_r3.json");
  CHECK_EQ(ufc_pick(c, 0, kMain), 13);
  CHECK_EQ(ufc_pick(c, 0, kMainCard), 13);
  CHECK_EQ(ufc_pick(c, 0, kPark), 1);
  CHECK_EQ(ufc_pick(c, 0, kMainPark), 13);
  CHECK_EQ((int) ufc_ahead(c, 13), 0);
  UfcCard d = card("card_done.json");
  CHECK_EQ(ufc_pick(d, 0, kMainPark), 13);
  CHECK_EQ(ufc_pick(d, 0, kPark), 1);

  // Before the card: the fighter's bout, else the main event
  UfcCard pre = card("card_pre.json");
  const std::string first = std::to_string(pre.bout[0].red.id) + ":Conceicao";
  CHECK_EQ(ufc_pick(pre, 0, follow(UfcCards::MAIN, first.c_str())), 0);
  CHECK_EQ(ufc_pick(pre, 0, follow(UfcCards::OFF, first.c_str())), 0);
  CHECK_EQ(ufc_pick(pre, 0, kMain), 12);
  CHECK_EQ(ufc_pick(pre, 0, kMainCard), 12);
  CHECK_EQ(ufc_pick(pre, 0, kOff), -1);
  CHECK_EQ((int) ufc_ahead(pre, 12), 0);  // not begun

  // A fighter not named yet (id 0) is nobody's
  UfcCard m = card("card_missing_fighter.json");
  CHECK(!ufc_mine(m.bout[0], kPark));
  // A cancelled bout (index 3) is never shown, whoever is in it
  UfcCard x = card("card_canceled.json");
  const std::string out = std::to_string(x.bout[3].red.id) + ":Out";
  CHECK_EQ(ufc_pick(x, 0, follow(UfcCards::OFF, out.c_str())), -1);
  CHECK_EQ((int) ufc_ahead(x, 8), 6);
  // The main event off: the bout before it is the main event
  x.bout[13].state = UfcState::CANCELED;
  CHECK_EQ(ufc_pick(x, 0, kMain), 12);
}

// The UFC chip in Live games brings the page up for any bout, so the board
// shows that bout, not the one Fight cards waits for. The same recorded card:
// bout 1 is a prelim, 13 the main event.
static void test_chip_shows_the_bout_on() {
  const UfcFollow kMain = follow(UfcCards::MAIN), kMainCard = follow(UfcCards::MAIN_CARD),
                  kOff = follow(UfcCards::OFF);
  for (const char *name : {"card_live_r1.json", "card_break.json", "card_end.json", "card_walkout.json",
                           "card_prefight.json"}) {
    const UfcCard c = card(name);
    CHECK_EQ(ufc_pick(c, 0, kMain, true), 1);
    CHECK_EQ(ufc_pick(c, 0, kMainCard, true), 1);
    CHECK_EQ(ufc_pick(c, 0, kOff, true), 1);
    CHECK_EQ(ufc_pick(c, 0, follow(UfcCards::OFF, "4285679:Adesanya"), true), 1);
    CHECK_EQ(ufc_pick(c, 0, kMain), 13);  // Favorite teams: still Fight cards'
  }
  // The night's first bout
  UfcCard first = card("card_live_r1.json");
  first.bout[1].state = UfcState::SCHEDULED;
  first.bout[0].state = UfcState::LIVE;
  CHECK_EQ(ufc_pick(first, 0, kMain, true), 0);

  // The bout that just ended keeps the board through the next walkout, and
  // its result is read; it gives way once the next bout is on
  const UfcCard w = card("card_walkout.json");
  CHECK_EQ(ufc_pick(w, w.bout[0].id, kMain, true), 0);
  CHECK_EQ(ufc_result_for(w, ufc_pick(w, w.bout[0].id, kMain, true)), 0);
  const UfcCard l = card("card_live_r1.json");
  CHECK_EQ(ufc_pick(l, l.bout[0].id, kMain, true), 1);

  // None on: the next one Fight cards or a followed fighter picks
  UfcCard gap = l;
  gap.bout[1].state = UfcState::FINAL;
  CHECK_EQ(ufc_pick(gap, 0, kMain, true), 13);
  CHECK_EQ(ufc_pick(gap, 0, kMainCard, true), 8);
  CHECK_EQ(ufc_pick(gap, 0, kWhole, true), 2);
  CHECK_EQ(ufc_pick(gap, 0, kOff, true), -1);
  CHECK_EQ(ufc_pick(card("card_pre.json"), 0, kMain, true), 12);
  CHECK_EQ(ufc_pick(UfcCard{}, 0, kMain, true), -1);
}

static void test_follow_settings() {
  CHECK_EQ(ufc_cards_from("main"), 0);
  CHECK_EQ(ufc_cards_from("maincard"), 1);
  CHECK_EQ(ufc_cards_from("all"), 2);
  CHECK_EQ(ufc_cards_from("off"), 3);
  CHECK_EQ(ufc_cards_from(""), -1);
  CHECK_EQ(ufc_cards_from("title"), -1);

  char t[kUfcFightersText];
  UfcFollow f = follow(UfcCards::OFF, "4285679:Israel Adesanya,4300149:Roman Kopylov,4285679:Again");
  ufc_fighters_text(f, t, sizeof(t));
  CHECK_STR(t, "4285679:Israel Adesanya,4300149:Roman Kopylov");  // the repeat dropped
  CHECK(f.cards == (uint8_t) UfcCards::OFF);
  // Refused, with what was followed left alone
  for (const char *bad : {"Adesanya", "4285679", "4285679:", "0:Nobody", ":Israel", "4285679:A,,", ",4285679:A",
                          "99999999999:Long", "4294967296:Past 32 bits", "-5:Minus", "1:A;2:B,x"}) {
    CHECK(!ufc_fighters_from(bad, f));
    ufc_fighters_text(f, t, sizeof(t));
    CHECK_STR(t, "4285679:Israel Adesanya,4300149:Roman Kopylov");
  }
  // Eight with the longest ids and names fit the text; a ninth is refused
  std::string full;
  for (int i = 0; i < 8; i++)
    full += std::string(i ? "," : "") + std::to_string(4294967288u + (unsigned) i) + ":" + std::string(23, 'W');
  CHECK(ufc_fighters_from(full, f));
  ufc_fighters_text(f, t, sizeof(t));
  CHECK_STR(t, full);
  CHECK(!ufc_fighters_from(full + ",5:Ninth", f));
  // A long name is cut on a whole letter (the 23rd and 24th bytes are one)
  CHECK(ufc_fighters_from("7:" + std::string(22, 'a') + "\u00e9", f));
  CHECK_STR(f.fighter[0].name, std::string(22, 'a'));
  CHECK(ufc_fighters_from("", f));
  ufc_fighters_text(f, t, sizeof(t));
  CHECK_STR(t, "");

  // Flash that holds something else: the default, and names that end
  memset(&f, 0xFF, sizeof(f));
  ufc_follow_check(f);
  CHECK(f.cards == (uint8_t) UfcCards::MAIN);
  CHECK_EQ(strlen(f.fighter[7].name), kAthleteNameMax - 1);
}

static void test_failures() {
  // A cancelled bout (hand-edited: ESPN drops cancelled bouts instead) is
  // never next up or the main event
  UfcCard x = card("card_canceled.json");
  CHECK(x.bout[3].state == UfcState::CANCELED);
  CHECK(x.bout[1].state == UfcState::LIVE);
  x.bout[1].state = UfcState::FINAL;
  x.bout[2].state = UfcState::FINAL;
  CHECK_EQ(ufc_pick(x, 0, kWhole), 4);  // skips bout 3
  x.bout[13].state = UfcState::CANCELED;
  CHECK_EQ(ufc_main(x), 12);

  // A fighter not named yet (hand-edited: one competitor)
  UfcCard m = card("card_missing_fighter.json");
  CHECK_EQ((int) m.n, 13);
  CHECK_STR(m.bout[0].red.name, "CONCEICAO");
  CHECK_EQ(m.bout[0].blue.id, 0u);
  CHECK_STR(m.bout[0].blue.name, "");
  CHECK_STR(m.bout[0].blue.record, "");

  // A card with no bouts yet, and no card listed
  UfcCard nb = card("card_no_bouts.json");
  CHECK(nb.valid);
  CHECK_EQ(nb.event, 600061401u);
  CHECK_EQ((int) nb.n, 0);
  CHECK_EQ(ufc_pick(nb, 0, kWhole), -1);
  CHECK_EQ(ufc_main(nb), -1);
  CHECK_EQ(ufc_every(nb, kPrelims335), kUfcIdleMs);
  UfcCard ne = card("card_no_events.json");
  CHECK(ne.valid);
  CHECK_EQ((int) ne.n, 0);
  CHECK_EQ(ufc_pick(ne, 0, kWhole), -1);

  // Not a scoreboard: cut off, empty, another document
  UfcCard bad;
  std::string doc = slurp("fixtures/ufc/card_main_r3.json");
  std::string cut = doc.substr(0, doc.size() / 2);
  StrSource s1(cut);
  CHECK(!parse_ufc_card_from(s1, bad));
  CHECK(!bad.valid);
  std::string empty;
  StrSource s2(empty);
  CHECK(!parse_ufc_card_from(s2, bad));
  std::string other = "{\"leagues\":[]}";
  StrSource s3(other);
  CHECK(!parse_ufc_card_from(s3, bad));

  // More bouts than the card holds: the last kUfcBouts, since the main event
  // is fought last. Here every bout is final but the main event, which is on.
  std::string big = "{\"events\":[{\"id\":\"1\",\"name\":\"X\",\"competitions\":[";
  for (int i = 0; i < 20; i++)
    big += std::string(i ? "," : "") + "{\"id\":\"" + std::to_string(100 + i) + "\",\"status\":" +
           (i == 19 ? "{\"type\":{\"name\":\"STATUS_IN_PROGRESS\",\"state\":\"in\"},\"period\":2,\"clock\":150}"
                    : "{\"type\":{\"name\":\"STATUS_FINAL\",\"state\":\"post\"}}") +
           "}";
  big += "]}]}";
  UfcCard many;
  StrSource s4(big);
  CHECK(parse_ufc_card_from(s4, many));
  CHECK_EQ((int) many.n, (int) kUfcBouts);
  CHECK_EQ((int) many.dropped, 4);
  CHECK_EQ(many.bout[0].id, (uint32_t) 104);
  CHECK_EQ(many.bout[kUfcBouts - 1].id, (uint32_t) 119);
  CHECK_EQ((int) many.bout[0].rounds, 3);  // no format: three rounds
  CHECK_EQ(ufc_pick(many, 0, kWhole), (int) kUfcBouts - 1);
  CHECK_EQ(ufc_every(many, 0), kUfcLiveMs);
  // A card that fits drops nothing
  std::string few = "{\"events\":[{\"id\":\"1\",\"competitions\":[{\"id\":\"5\"},{\"id\":\"6\"}]}]}";
  UfcCard fits;
  StrSource s4b(few);
  CHECK(parse_ufc_card_from(s4b, fits));
  CHECK_EQ((int) fits.n, 2);
  CHECK_EQ((int) fits.dropped, 0);

  // Out of date: only while reads fail, and only a minute past the next read
  CHECK(!ufc_stale(false, 1000, 1000 + 10 * kUfcIdleMs, kUfcLiveMs));  // reads working: never
  CHECK(!ufc_stale(true, 1000, 1000 + kUfcLiveMs + kUfcStaleMs, kUfcLiveMs));
  CHECK(ufc_stale(true, 1000, 1000 + kUfcLiveMs + kUfcStaleMs + 1, kUfcLiveMs));
  CHECK(!ufc_stale(true, 1000, 1000 + kUfcIdleMs, kUfcIdleMs));  // one failure on a card days out
  CHECK(ufc_stale(true, 0, 5, kUfcLiveMs));                       // nothing ever read
  CHECK(ufc_stale(true, 0xFFFFF000u, 0xFFFFF000u + kUfcLiveMs + kUfcStaleMs + 1, kUfcLiveMs));  // millis() wraps

  // Bout details: a just-ended bout held on the board keeps its own (title,
  // CO-MAIN EVENT) when the read brought the next bout's
  CHECK(!ufc_take_info(200, 100, 100));  // held 100, read 200's: keep 100's
  CHECK(ufc_take_info(100, 200, 100));   // the board's own: take
  CHECK(ufc_take_info(200, 100, 200));   // the hold ended, board on 200: take
  CHECK(ufc_take_info(200, 0, 100));     // none in hand: take

  // A bout with no ESPN clock number reads its displayClock
  std::string dc = "{\"events\":[{\"id\":\"1\",\"competitions\":[{\"id\":\"7\",\"status\":{\"displayClock\":\"2:17\","
                   "\"period\":3,\"type\":{\"name\":\"STATUS_IN_PROGRESS\",\"state\":\"in\"}}}]}]}";
  UfcCard one;
  StrSource s5(dc);
  CHECK(parse_ufc_card_from(s5, one));
  CHECK_EQ((int) one.bout[0].clock_s, 137);
}

static void test_bouts() {
  UfcBoutInfo i;
  std::string t = slurp("fixtures/ufc/bout_title_401831049.json");
  StrSource s1(t);
  CHECK(parse_ufc_bout_from(s1, 401831049, i));
  CHECK(i.title);  // "UFC Flyweight Title"
  CHECK_EQ((int) i.match, 2);
  CHECK_STR(i.segment, "MAIN CARD");
  std::string mm = slurp("fixtures/ufc/bout_main_401938020.json");
  StrSource s2(mm);
  CHECK(parse_ufc_bout_from(s2, 401938020, i));
  CHECK(!i.title);
  CHECK_EQ((int) i.match, 1);
  std::string pr = slurp("fixtures/ufc/bout_prelim_401937586.json");
  StrSource s3(pr);
  CHECK(parse_ufc_bout_from(s3, 401937586, i));
  CHECK_EQ((int) i.match, 14);
  CHECK_STR(i.segment, "PRELIMS");
  // Another bout's document is refused, and leaves the info alone
  StrSource s4(pr);
  CHECK(!parse_ufc_bout_from(s4, 401938020, i));
  CHECK_EQ(i.bout, 401937586u);
  std::string cut = pr.substr(0, 100);
  StrSource s5(cut);
  CHECK(!parse_ufc_bout_from(s5, 401937586, i));
}

static void test_clock() {
  UfcBout b;
  b.state = UfcState::LIVE;
  b.clock_s = 137;
  CHECK_EQ((int) ufc_clock_left(b, 1000, 9000), 137);  // no count started
  b.clock_ms = 1000;
  CHECK_EQ((int) ufc_clock_left(b, 1000, 1000), 137);
  CHECK_EQ((int) ufc_clock_left(b, 1000, 11999), 127);
  CHECK_EQ((int) ufc_clock_left(b, 1000, 1000 + 200000), 137 - 60);  // stops at kUfcStaleMs
  // The same clock read again 20 s and 80 s on: the count goes on, and stops a minute after that read
  CHECK_EQ((int) ufc_clock_left(b, 21000, 21000), 137 - 20);
  CHECK_EQ((int) ufc_clock_left(b, 81000, 91000), 137 - 90);
  CHECK_EQ((int) ufc_clock_left(b, 21000, 21000 + 200000), 137 - 80);
  b.clock_s = 10;
  CHECK_EQ((int) ufc_clock_left(b, 1000, 1000 + 15000), 0);  // not below zero
  CHECK_EQ((int) ufc_clock_left(b, 0, 5000), 10);           // no read yet
  b.clock_ms = 0xFFFFF000u;
  CHECK_EQ((int) ufc_clock_left(b, 0xFFFFF000u, 0x1000u), 10 - 8);  // the millis wrap
  CHECK_EQ((int) ufc_clock_left(b, 0x400u, 0x1000u), 10 - 8);       // between the two reads
  b.clock_ms = 1000;
  b.state = UfcState::BREAK;
  CHECK_EQ((int) ufc_clock_left(b, 1000, 9000), 10);  // the clock stands
  char t[8];
  ufc_clock_text(t, sizeof(t), 137);
  CHECK_STR(t, "2:17");
  ufc_clock_text(t, sizeof(t), 300);
  CHECK_STR(t, "5:00");
  ufc_clock_text(t, sizeof(t), 0);
  CHECK_STR(t, "0:00");
}

// One scoreboard read as ESPN sends it, with one bout on
static UfcCard read_clock(int event, const char *state, int round, const char *clock) {
  char doc[256];
  snprintf(doc, sizeof(doc),
           "{\"events\":[{\"id\":\"%d\",\"competitions\":[{\"id\":\"401938971\",\"status\":{\"displayClock\":\"%s\","
           "\"period\":%d,\"type\":{\"name\":\"%s\",\"state\":\"in\"}}}]}]}",
           event, clock, round, state);
  const std::string text = doc;
  UfcCard c;
  StrSource s(text);
  CHECK(parse_ufc_card_from(s, c));
  CHECK_EQ((int) c.n, 1);
  return c;
}

// ESPN repeats its round clock while the fight goes on. Every read of UFC
// 335's Hill vs Dyer, round 2 (12/12/2026, recorded 22:56:46 to 23:01:25
// UTC): seconds after the first one, and ESPN's clock.
static void test_clock_repeats() {
  const char *kLive = "STATUS_IN_PROGRESS_2";
  struct {
    int at;
    const char *clock;
  } const reads[] = {{0, "4:28"},   {20, "4:28"},  {40, "4:28"},  {59, "4:28"},  {79, "4:28"},
                     {99, "4:28"},  {119, "4:28"}, {139, "4:28"}, {159, "1:59"}, {180, "1:59"},
                     {200, "1:20"}, {220, "1:20"}, {239, "0:35"}, {259, "0:35"}};
  const size_t n = sizeof(reads) / sizeof(reads[0]);
  const uint32_t t0 = 5000;
  // [0] counts from every read, as the panel once did; [1] from ESPN's last change
  int back[2] = {0, 0}, at_158[2] = {0, 0};
  for (int way = 0; way < 2; way++) {
    UfcCard have;
    int last = 0;
    for (size_t r = 0; r < n; r++) {
      const uint32_t ok = t0 + reads[r].at * 1000;
      UfcCard now = read_clock(600061401, kLive, 2, reads[r].clock);
      ufc_clock_from(now, way == 0 ? UfcCard{} : have, ok);
      const bool repeat = r > 0 && now.bout[0].clock_s == have.bout[0].clock_s;
      have = now;
      const int until = r + 1 < n ? reads[r + 1].at : 279;
      for (int s = reads[r].at; s < until; s++) {
        const int left = ufc_clock_left(have.bout[0], ok, t0 + s * 1000);
        if (s == reads[r].at && repeat && left > last)
          back[way]++;
        // Within a read it counts down a second a second
        if (s > reads[r].at)
          CHECK_EQ(left, last > 0 ? last - 1 : 0);
        if (s == 158)
          at_158[way] = left;
        // A clock ESPN moved is taken as it comes: 1:59, up from a count of 1:49
        if (way == 1 && s == 159)
          CHECK_EQ(left, 119);
        last = left;
      }
    }
  }
  CHECK_EQ(back[0], 10);  // each of the ten repeats put the clock back up
  CHECK_EQ(back[1], 0);
  // Just before ESPN said 1:59, 158 s into 4:28
  CHECK_EQ(at_158[0], 268 - 19);
  CHECK_EQ(at_158[1], 268 - 158);

  // The same clock in another state, round or card starts a count of its own
  UfcCard live = read_clock(1, kLive, 1, "0:30");
  ufc_clock_from(live, UfcCard{}, 1000);
  CHECK_EQ(live.bout[0].clock_ms, 1000u);
  UfcCard next = read_clock(1, kLive, 1, "0:30");
  ufc_clock_from(next, live, 21000);
  CHECK_EQ(next.bout[0].clock_ms, 1000u);
  next = read_clock(1, kLive, 2, "0:30");
  ufc_clock_from(next, live, 21000);
  CHECK_EQ(next.bout[0].clock_ms, 21000u);
  next = read_clock(1, "STATUS_END_OF_ROUND", 1, "0:30");
  ufc_clock_from(next, live, 21000);
  CHECK_EQ(next.bout[0].clock_ms, 21000u);
  next = read_clock(2, kLive, 1, "0:30");
  ufc_clock_from(next, live, 21000);
  CHECK_EQ(next.bout[0].clock_ms, 21000u);
  // A card let go (the page was down for long) isn't counted on from
  live.valid = false;
  next = read_clock(1, kLive, 1, "0:30");
  ufc_clock_from(next, live, 21000);
  CHECK_EQ(next.bout[0].clock_ms, 21000u);
}

// A round ESPN calls over while it is fought (ufc_fix_rounds), on the reads
// in fixtures/ufc/README.md, one after another as the panel gets them
static void test_rounds_said_over() {
  const uint32_t bout = 401936140;  // UFC 335's first bout, Conceicao vs Rojas
  UfcCard r1 = card("card_335_end_r1.json");
  UfcCard said = card("card_335_r2_said_end.json");
  UfcCard later = card("card_335_r2_said_end_later.json");
  UfcCard end2 = card("card_335_end_r2.json");
  const UfcCard said_raw = said;
  const int i = ufc_find(said, bout);
  CHECK_EQ(i, 0);
  CHECK_EQ(ufc_find(r1, bout), i);
  CHECK_EQ(ufc_find(later, bout), i);
  CHECK_EQ(ufc_find(end2, bout), i);
  if (i != 0)
    return;
  // As ESPN sent them: every one at END_OF_ROUND
  CHECK(r1.bout[i].state == UfcState::BREAK);
  CHECK_EQ((int) r1.bout[i].round, 1);
  CHECK_EQ((int) r1.bout[i].clock_s, 0);
  CHECK(said.bout[i].state == UfcState::BREAK);
  CHECK_EQ((int) said.bout[i].round, 2);
  CHECK_EQ((int) said.bout[i].clock_s, 147);
  CHECK_EQ((int) later.bout[i].clock_s, 107);
  CHECK(end2.bout[i].state == UfcState::BREAK);
  CHECK_EQ((int) end2.bout[i].clock_s, 0);

  // With no card before to compare with, "End R2" at 2:27 stays the break
  UfcCard alone = said_raw;
  ufc_fix_rounds(alone, nullptr);
  CHECK(alone.bout[i].state == UfcState::BREAK);
  CHECK(!alone.bout[i].fought);
  // "End R1" with no clock is the break whatever came before
  UfcCard r1_again = r1;
  ufc_fix_rounds(r1_again, &r1);
  CHECK(r1_again.bout[i].state == UfcState::BREAK);

  // After "End R1", "End R2" with a clock is round 2 being fought
  ufc_fix_rounds(said, &r1);
  CHECK(said.bout[i].state == UfcState::LIVE);
  CHECK(said.bout[i].fought);
  CHECK_EQ((int) said.bout[i].round, 2);
  CHECK_EQ((int) said.bout[i].clock_s, 147);
  CHECK_STR(ufc_state_key(said.bout[i].state), "live");
  // Every other bout is as ESPN sent it
  for (uint8_t k = 1; k < said.n; k++) {
    CHECK(said.bout[k].state == said_raw.bout[k].state);
    CHECK(!said.bout[k].fought);
  }
  // and the next read, 1:47, still "End R2": still fought, the clock running
  ufc_fix_rounds(later, &said);
  CHECK(later.bout[i].state == UfcState::LIVE);
  CHECK(later.bout[i].fought);
  char t[16];
  ufc_state_text(t, sizeof(t), later.bout[i], later, "");
  CHECK_STR(t, "R2");
  ufc_clock_from(said, r1, 1000);
  ufc_clock_from(later, said, 41000);
  CHECK_EQ((int) ufc_clock_left(later.bout[i], 41000, 51000), 107 - 10);
  // A panel that came on during round 2: two "End R2" reads with the clock
  // going down are the round too
  UfcCard joined = card("card_335_r2_said_end_later.json");
  ufc_fix_rounds(joined, &said_raw);
  CHECK(joined.bout[i].state == UfcState::LIVE);
  // ESPN moved the clock about every 40 s, so the read 20 s after 2:27 was
  // 2:27 again (the recorder's log, 22:23:45 and 22:24:05): still fought
  UfcCard stood = said_raw;
  ufc_fix_rounds(stood, &said);
  CHECK(stood.bout[i].state == UfcState::LIVE);
  CHECK(stood.bout[i].fought);
  ufc_clock_from(stood, said, 21000);
  CHECK_EQ((int) ufc_clock_left(stood.bout[i], 21000, 21000), 147 - 20);  // and its count goes on
  // but two "End R2" reads at the same time with nothing fought before
  // can't tell the round from a break
  UfcCard same = said_raw;
  ufc_fix_rounds(same, &said_raw);
  CHECK(same.bout[i].state == UfcState::BREAK);
  // The reads the panel got from 22:23 to 22:27, 20 s apart, each against
  // the one before: End R1 three times, 2:27 twice, 1:47 twice, then no clock
  const char *reads[] = {"card_335_end_r1.json",           "card_335_end_r1.json",
                         "card_335_end_r1.json",           "card_335_r2_said_end.json",
                         "card_335_r2_said_end.json",      "card_335_r2_said_end_later.json",
                         "card_335_r2_said_end_later.json", "card_335_end_r2.json"};
  const UfcState want[] = {UfcState::BREAK, UfcState::BREAK, UfcState::BREAK, UfcState::LIVE,
                           UfcState::LIVE,  UfcState::LIVE,  UfcState::LIVE,  UfcState::BREAK};
  UfcCard prev;
  for (size_t r = 0; r < sizeof(reads) / sizeof(reads[0]); r++) {
    UfcCard now = card(reads[r]);
    ufc_fix_rounds(now, r == 0 ? nullptr : &prev);
    if (now.bout[i].state != want[r])
      printf("FAIL read %u (%s): state %s\n", (unsigned) r, reads[r], ufc_state_key(now.bout[i].state));
    CHECK(now.bout[i].state == want[r]);
    prev = now;
  }
  // Round 2 really over, no clock: the break
  ufc_fix_rounds(end2, &later);
  CHECK(end2.bout[i].state == UfcState::BREAK);
  CHECK(!end2.bout[i].fought);
  ufc_state_text(t, sizeof(t), end2.bout[i], end2, "");
  CHECK_STR(t, "END R2");
  // Another card's read before isn't compared
  UfcCard other_card = card("card_break.json");
  UfcCard after_other = said_raw;
  ufc_fix_rounds(after_other, &other_card);
  CHECK(after_other.bout[i].state == UfcState::BREAK);

  // 12/5, bout 401937586: round 2 at 0:06, then a real "End R2" at 0:02,
  // then round 3. That one is the break.
  UfcCard late = card("card_r2_late.json");
  UfcCard late_end = card("card_r2_late_end.json");
  const int j = ufc_find(late_end, 401937586);
  CHECK(j >= 0);
  if (j < 0)
    return;
  CHECK_EQ(ufc_find(late, 401937586), j);
  CHECK(late.bout[j].state == UfcState::LIVE);
  CHECK_EQ((int) late.bout[j].round, 2);
  CHECK_EQ((int) late.bout[j].clock_s, 6);
  CHECK(late_end.bout[j].state == UfcState::BREAK);
  CHECK_EQ((int) late_end.bout[j].round, 2);
  CHECK_EQ((int) late_end.bout[j].clock_s, 2);
  const UfcCard late_end_raw = late_end;
  ufc_fix_rounds(late_end, &late);
  CHECK(late_end.bout[j].state == UfcState::BREAK);
  // and read again at the same 0:02
  UfcCard late_end_again = late_end_raw;
  ufc_fix_rounds(late_end_again, &late_end);
  CHECK(late_end_again.bout[j].state == UfcState::BREAK);
}

// ---- Frames ----------------------------------------------------------------

static const char *g_frames = nullptr;

struct Frame {
  int w, h;
  std::vector<uint16_t> px;
  UfcCanvas c;
  Frame(int w, int h) : w(w), h(h), px((size_t) w * h, 0) { c = UfcCanvas{px.data(), w, h, 0}; }
  static uint16_t c565(uint32_t rgb) {
    return (uint16_t) (((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
  }
  int count(uint32_t rgb, int x0 = 0, int y0 = 0, int x1 = -1, int y1 = -1) const {
    if (x1 < 0)
      x1 = w - 1;
    if (y1 < 0)
      y1 = h - 1;
    int n = 0;
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++)
        n += px[(size_t) y * w + x] == c565(rgb) ? 1 : 0;
    return n;
  }
  int lit(int x0, int y0, int x1, int y1) const {
    int n = 0;
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++)
        n += px[(size_t) y * w + x] != 0 ? 1 : 0;
    return n;
  }
  void save(const char *name) const {
    if (g_frames == nullptr)
      return;
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", g_frames, name);
    FILE *f = fopen(path, "wb");
    if (f == nullptr)
      return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (uint16_t p : px) {
      const unsigned char rgb[3] = {(unsigned char) ((p >> 11) << 3), (unsigned char) (((p >> 5) & 0x3F) << 2),
                                    (unsigned char) ((p & 0x1F) << 3)};
      fwrite(rgb, 1, 3, f);
    }
    fclose(f);
  }
};

// Each frame at 128x64 and 64x64, and for the pictures at 128x128 and 256x64 too
static void draw_both(const char *name, const UfcPageIn &in, Frame &wide, Frame &narrow) {
  ufc_draw(wide.c, in);
  ufc_draw(narrow.c, in);
  wide.save((std::string(name) + "-128").c_str());
  narrow.save((std::string(name) + "-64").c_str());
  Frame square(128, 128), strip(256, 64);
  ufc_draw(square.c, in);
  ufc_draw(strip.c, in);
  square.save((std::string(name) + "-square").c_str());
  strip.save((std::string(name) + "-strip").c_str());
}

static void test_frames() {
  char big[12];
  // The main event, round 3, 2:17
  UfcCard c = card("card_main_r3.json");
  UfcBoutInfo main_info;
  std::string mm = slurp("fixtures/ufc/bout_main_401938020.json");
  StrSource s(mm);
  CHECK(parse_ufc_bout_from(s, 401938020, main_info));
  UfcPageIn in;
  in.card = &c;
  in.bout = 13;
  in.info = &main_info;
  in.clock_s = 137;
  Frame wide(128, 64), narrow(64, 64);
  draw_both("live-r3", in, wide, narrow);
  CHECK(wide.count(kUfcRed, 0, 0, 63, 8) > 20);     // ADESANYA, left
  CHECK(wide.count(kUfcBlue, 64, 0, 127, 8) > 20);  // KOPYLOV, right
  CHECK_EQ(wide.count(kUfcRed, 64, 0, 127, 63), 0);
  CHECK_EQ(wide.count(kUfcGold, 0, 40, 127, 42), 9);  // round 3's pip lit gold
  CHECK_EQ(wide.count(kUfcWhite, 0, 40, 127, 42), 18); // rounds 1 and 2 done
  CHECK_EQ(wide.count(kUfcOff, 0, 40, 127, 42), 18);   // rounds 4 and 5 to come
  CHECK(wide.lit(48, 22, 80, 37) > 30);  // the clock
  CHECK_EQ(wide.count(kUfcGold, 0, 56, 127, 63), 0);  // not a title fight
  CHECK(narrow.count(kUfcRed, 0, 22, 63, 29) > 20);
  CHECK(narrow.count(kUfcBlue, 0, 30, 63, 37) > 20);
  CHECK_EQ(narrow.count(kUfcGold, 0, 12, 63, 13), 4);
  CHECK(narrow.lit(0, 39, 63, 54) > 30);
  // No pictures yet: their spots stay dark
  CHECK_EQ(wide.lit(0, 9, 28, 37), 0);
  CHECK_EQ(wide.lit(99, 9, 127, 37), 0);
  CHECK_EQ(narrow.lit(0, 0, 21, 21), 0);
  CHECK_EQ(narrow.lit(42, 0, 63, 21), 0);
  // The clock moves with the time given
  Frame w2(128, 64), n2(64, 64);
  in.clock_s = 136;
  draw_both("live-r3-later", in, w2, n2);
  CHECK(w2.px != wide.px);

  // A title fight: gold weight line
  UfcBoutInfo title;
  title.bout = c.bout[13].id;
  title.title = true;
  title.match = 1;
  in.info = &title;
  Frame tw(128, 64), tn(64, 64);
  draw_both("title", in, tw, tn);
  CHECK(tw.count(kUfcGold, 0, 56, 127, 63) > 30);
  CHECK(tn.count(kUfcGold, 0, 56, 63, 63) > 30);
  {
    // On the strip MIDDLEWEIGHT TITLE (18 letters, 90 pixels) is whole and
    // the place gives way to it; on the square it has the bottom line
    Frame ts(256, 64), tq(128, 128);
    ufc_draw(ts.c, in);
    ufc_draw(tq.c, in);
    int x0 = 256, x1 = -1;
    for (int x = 0; x < 256; x++)
      if (ts.count(kUfcGold, x, 56, x, 63) > 0) {
        x0 = x < x0 ? x : x0;
        x1 = x;
      }
    CHECK(x0 >= 83 && x0 <= 85);
    CHECK(x1 >= 170 && x1 <= 172);
    CHECK_EQ(ts.count(kUfcGrey, 56, 56, 199, 63), 0);  // no MAIN EVENT beside it
    CHECK(tq.count(kUfcGold, 0, 119, 127, 126) > 30);
    CHECK(tq.count(kUfcGrey, 0, 109, 127, 116) > 30);  // MAIN EVENT over it
  }

  // The co-main's result: the loser dimmed, and when in round 4 it ended
  in.bout = 12;
  in.info = nullptr;
  c.bout[12].clock_ms = 1000;
  in.clock_s = ufc_clock_left(c.bout[12], 1000, 50000);
  CHECK_EQ((int) in.clock_s, 228);
  const UfcResult co_ko = result("ko", c.bout[12].id);  // "Punches", R4 3:48
  in.result = &co_ko;
  Frame fw(128, 64), fn(64, 64);
  draw_both("final", in, fw, fn);
  in.result = nullptr;
  ufc_big_text(big, sizeof(big), c.bout[12], 0, &co_ko);
  CHECK_STR(big, "3:48");
  CHECK(fw.count(kUfcRed, 0, 0, 63, 8) > 20);  // MACHADO GARRY won, in red
  CHECK_EQ(fw.count(kUfcBlue, 64, 0, 127, 8), 0);
  CHECK(fw.count(kUfcDim, 64, 0, 127, 8) > 20);  // AMOSOV dimmed

  // Before the card: its start where the round goes
  UfcCard pre = card("card_pre.json");
  UfcPageIn pin;
  pin.card = &pre;
  pin.bout = 12;
  pin.when = "SAT 8:00 PM";
  Frame pw(128, 64), pn(64, 64);
  draw_both("pre", pin, pw, pn);
  CHECK(pw.lit(31, 10, 97, 21) > 30);
  CHECK(pn.lit(0, 41, 63, 52) > 20);
  CHECK_EQ(pw.count(kUfcGold, 0, 40, 127, 42), 0);  // no round on
  char st[24];
  ufc_state_text(st, sizeof(st), pre.bout[12], pre, pin.when);
  CHECK_STR(st, "SAT 8:00 PM");

  // A missing fighter shows TBA
  UfcCard m = card("card_missing_fighter.json");
  UfcPageIn min;
  min.card = &m;
  min.bout = 0;
  Frame mw(128, 64), mn(64, 64);
  draw_both("tba", min, mw, mn);
  CHECK(mw.count(kUfcBlue, 64, 0, 127, 8) > 10);

  // Walkouts, a break, the end of the fight
  UfcCard w = card("card_walkout.json");
  UfcPageIn win;
  win.card = &w;
  win.bout = 1;
  ufc_state_text(st, sizeof(st), w.bout[1], w, nullptr);
  CHECK_STR(st, "WALKOUTS");
  Frame ww(128, 64), wn(64, 64);
  draw_both("walkout", win, ww, wn);
  UfcCard br = card("card_break.json");
  ufc_state_text(st, sizeof(st), br.bout[1], br, nullptr);
  CHECK_STR(st, "END R1");
  UfcCard e = card("card_end.json");
  ufc_state_text(st, sizeof(st), e.bout[1], e, nullptr);
  CHECK_STR(st, "FIGHT OVER");
  // A followed bout further down the card: its part's start while that is
  // still to come, then the bouts before it, then up next
  ufc_state_text(st, sizeof(st), w.bout[13], w, "SAT 12:00 PM");
  CHECK_STR(st, "SAT 12:00 PM");
  ufc_state_text(st, sizeof(st), w.bout[13], w, nullptr);
  CHECK_STR(st, "IN 12 BOUTS");
  CHECK(ufc_text_w(st, UfcFont::F8) <= 64);
  ufc_state_text(st, sizeof(st), w.bout[2], w, nullptr);
  CHECK_STR(st, "IN 1 BOUT");
  UfcPageIn fin;
  fin.card = &w;
  fin.bout = 13;
  Frame aw(128, 64), an(64, 64);
  draw_both("ahead", fin, aw, an);
  CHECK(aw.lit(31, 10, 97, 21) > 30);
  UfcCard nx = w;
  nx.bout[1].state = UfcState::FINAL;
  ufc_state_text(st, sizeof(st), nx.bout[2], nx, "SAT 9:00 AM");
  CHECK_STR(st, "UP NEXT");
  // A final with no finish time: nothing where the clock goes
  UfcCard p = card("card_prefight.json");
  ufc_big_text(big, sizeof(big), p.bout[0], 0, nullptr);
  CHECK_STR(big, "");
  ufc_big_text(big, sizeof(big), w.bout[1], 0, nullptr);
  CHECK_STR(big, "VS");

  // No bouts: the message
  UfcPageIn none;
  none.msg_title = "UFC";
  none.msg_sub = "No fight card listed right now";
  Frame nw(128, 64), nn(64, 64);
  draw_both("none", none, nw, nn);
  CHECK(nw.count(kUfcGold) > 30);
  CHECK(nn.count(kUfcSoft) > 30);

  // Every bout of every card fits its width: names, records and weight lines
  const char *all[] = {"card_main_r3.json", "card_pre.json", "card_done.json"};
  for (const char *f : all) {
    UfcCard k = card(f);
    for (int i = 0; i < k.n; i++) {
      char t[48];
      ufc_weight_text(t, sizeof(t), k.bout[i].weight, true, 12);
      CHECK(ufc_text_w(t, UfcFont::F8) <= 64);
      ufc_weight_text(t, sizeof(t), k.bout[i].weight, true, 25);
      CHECK(ufc_text_w(t, UfcFont::F8) <= 128);
      CHECK(ufc_text_w(k.bout[i].red.record, UfcFont::F12) <= 44);
      CHECK(ufc_text_w(k.bout[i].blue.record, UfcFont::F12) <= 44);
    }
  }
}

// ---- Before the card (ufc_week.h) ------------------------------------------

static const int64_t kMain335 = 1797127200;  // 2026-12-13T02:00Z, UFC 335's main card: Sat 12/12, 8:00 PM Central
static const char *const kCentral = "CST6CDT,M3.2.0,M11.1.0";

static void zone(const char *tz) {
  setenv("TZ", tz, 1);
  tzset();
}

static UfcTape tape(const char *file, uint32_t id) {
  std::string j = slurp(file);
  StrSource s(j);
  UfcTape t;
  CHECK(parse_ufc_tape_from(s, id, t));
  return t;
}

static bool tape_of(const std::string &j, uint32_t id, UfcTape &t) {
  StrSource s(j);
  return parse_ufc_tape_from(s, id, t);
}

static void test_tape() {
  char url[160];
  ufc_fighter_url(url, sizeof(url), 2504169);
  CHECK_STR(url, "https://sports.core.api.espn.com/v2/sports/mma/athletes/2504169");
  UfcTape o = tape("fixtures/ufc/fighter_2504169.json", 2504169);
  CHECK_EQ((int) o.height, 70);
  CHECK_EQ((int) o.reach, 740);
  CHECK_EQ((int) o.age, 37);
  UfcTape l = tape("fixtures/ufc/fighter_4881999.json", 4881999);
  CHECK_EQ((int) l.height, 71);
  CHECK_EQ((int) l.reach, 725);
  CHECK_EQ((int) l.age, 31);
  // Another fighter's document, a cut-off one, an error page, none: no tape,
  // and the one in hand stays
  const std::string j = slurp("fixtures/ufc/fighter_4881999.json");
  CHECK(!tape_of(j, 2504169, l));
  CHECK(!tape_of(j, 0, l));
  CHECK(!tape_of(j.substr(0, j.size() / 2), 4881999, l));
  CHECK(!tape_of("{\"error\":{\"code\":404}}", 4881999, l));
  CHECK(!tape_of("", 4881999, l));
  CHECK_EQ((int) l.reach, 725);
  // Fields missing, null or out of range count as none
  UfcTape m;
  CHECK(tape_of("{\"id\":\"7\",\"height\":null,\"age\":0}", 7, m));
  CHECK_EQ(m.id, 7u);
  CHECK_EQ((int) m.height + m.reach + m.age, 0);
  CHECK(tape_of("{\"id\":\"7\",\"height\":6.1,\"reach\":740,\"age\":-3}", 7, m));
  CHECK_EQ((int) m.height + m.reach + m.age, 0);
  // A read leaves the card to the caller, who stamps it
  CHECK_EQ(o.event, 0u);
}

// A tape counts only for the fighter and the card it was read for: a
// champion back in the red corner on a later card is read again, as the age
// may have gone up a year since (made-up event ids 600001 and 600002)
static void test_tape_for() {
  UfcTape t = tape("fixtures/ufc/fighter_2504169.json", 2504169);
  t.event = 600001;
  CHECK(ufc_tape_for(t, 2504169, 600001));
  CHECK(!ufc_tape_for(t, 2504169, 600002));
  CHECK(!ufc_tape_for(t, 4881999, 600001));
  CHECK(!ufc_tape_for(t, 0, 600001));
  // Nothing read yet: no fighter's tape, on any card
  const UfcTape none;
  CHECK(!ufc_tape_for(none, 0, 0));
  CHECK(!ufc_tape_for(none, 2504169, 0));
  // A tape read before the scoreboard named a card (event 0) is no card's
  t.event = 0;
  CHECK(!ufc_tape_for(t, 2504169, 600001));
}

static std::string when_at(int64_t now) {
  char t[24];
  ufc_when_text(t, sizeof(t), kMain335, now);
  return t;
}
static std::string left_at(int64_t now) {
  char t[16];
  ufc_left_text(t, sizeof(t), kMain335, now);
  return t;
}

static void test_when() {
  const int64_t h = 3600, d = 86400;
  zone(kCentral);
  CHECK_STR(when_at(kMain335 - 4 * d), "SAT 8:00 PM");
  CHECK_STR(when_at(kMain335 - 6 * d), "SAT DEC 12");
  CHECK_STR(left_at(kMain335 - 9 * d), "9 DAYS");
  CHECK_STR(left_at(kMain335 - 4 * d), "4 DAYS");
  CHECK_STR(left_at(kMain335 - 2 * d), "2 DAYS");
  CHECK_STR(left_at(kMain335 - 44 * h + 60), "TOMORROW");    // Fri 12:01 AM
  CHECK_STR(left_at(kMain335 - 20 * h - 60), "TOMORROW");    // Fri 11:59 PM
  CHECK_STR(left_at(kMain335 - 20 * h), "20H 00M");          // Sat midnight
  CHECK_STR(left_at(kMain335 - 5 * h - 12 * 60), "5H 12M");
  CHECK_STR(left_at(kMain335 - h), "1H 00M");
  CHECK_STR(left_at(kMain335 - 42 * 60), "42 MIN");
  CHECK_STR(left_at(kMain335 - 1), "1 MIN");
  CHECK(!ufc_fight_day(kMain335, kMain335 - 20 * h - 60));
  CHECK(ufc_fight_day(kMain335, kMain335 - 20 * h));
  // London: Sunday 2:00 AM there, so Saturday evening is already fight day
  zone("GMT0BST,M3.5.0/1,M10.5.0");
  CHECK_STR(when_at(kMain335 - 4 * d), "SUN 2:00 AM");
  CHECK_STR(left_at(kMain335 - 15 * h), "TOMORROW");  // Sat 11 AM
  CHECK_STR(left_at(kMain335 - 4 * h), "4H 00M");     // Sat 10 PM
  // Over New Year: Jan 2 from Dec 31
  zone(kCentral);
  CHECK_EQ(ufc_days(1798941600, 1798768800), 2);  // 2027-01-03T02:00Z from 2027-01-01T02:00Z

  // The countdown is up until the bout's start or the card's first bout
  UfcCard c = card("card_pre.json");
  CHECK_EQ(c.bout[12].start, kMain335);
  CHECK(ufc_before(c, 12, kMain335 - 4 * d));
  CHECK(ufc_before(c, 12, kMain335 - 1));
  CHECK(!ufc_before(c, 12, kMain335));
  CHECK(!ufc_before(c, 12, 0));  // no clock yet
  // Following a fighter on the first bout: the countdown is to that one, whose
  // part of the card starts hours before the main card
  const std::string first = std::to_string(c.bout[0].red.id) + ":First";
  const int theirs = ufc_pick(c, 0, follow(UfcCards::MAIN, first.c_str()));
  CHECK_EQ(theirs, 0);
  CHECK(c.bout[0].start < kMain335);
  CHECK(ufc_before(c, theirs, c.bout[0].start - 1));
  CHECK(!ufc_before(c, theirs, c.bout[0].start));
  // A read with no clock is made again once it is set, and only then
  CHECK(!ufc_clock_came(true, 0));
  CHECK(ufc_clock_came(true, kMain335 - 5 * h));
  CHECK(!ufc_clock_came(false, kMain335 - 5 * h));
  CHECK(!ufc_before(c, -1, kMain335 - d));
  UfcCard on = card("card_walkout.json");
  CHECK(!ufc_before(on, 13, on.bout[13].start - 60));
  c.bout[12].state = UfcState::CANCELED;
  CHECK(!ufc_before(c, 12, kMain335 - d));

  char t[24];
  ufc_event_text(t, sizeof(t), c.name, 16);
  CHECK_STR(t, "UFC 335");
  ufc_event_text(t, sizeof(t), on.name, 16);
  CHECK_STR(t, "UFC FIGHT NIGHT");
  ufc_event_text(t, sizeof(t), on.name, 12);
  CHECK_STR(t, "FIGHT NIGHT");
  ufc_event_text(t, sizeof(t), "", 12);
  CHECK_STR(t, "");
}

// A picture as the logo cache holds one: RGB565 low byte first, then alpha.
// Clear until pixels are set.
struct Pic {
  int w, h;
  std::vector<uint8_t> data;
  Pic(int w, int h) : w(w), h(h), data((size_t) w * h * 3, 0) {}
  void set(int x, int y, uint32_t rgb, uint8_t alpha) {
    const size_t i = (size_t) y * w + x;
    const uint16_t v = Frame::c565(rgb);
    data[i * 2] = (uint8_t) (v & 0xFF);
    data[i * 2 + 1] = (uint8_t) (v >> 8);
    data[(size_t) w * h * 2 + i] = alpha;
  }
  void fill(uint32_t rgb) {
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
        set(x, y, rgb, 255);
  }
  UfcPic pic() const { return UfcPic{data.data(), w, h}; }
};

// The `small` frame is in `big` with its top left at (x, y), pixel for pixel
static bool same_part(const Frame &big, int x, int y, const Frame &small) {
  for (int r = 0; r < small.h; r++)
    for (int k = 0; k < small.w; k++)
      if (big.px[(size_t) (y + r) * big.w + x + k] != small.px[(size_t) r * small.w + k])
        return false;
  return true;
}

// Two colours no scene uses, for the pictures
constexpr uint32_t kFaceRed = 0x00FF00, kFaceBlue = 0x00FFFF;

// The square and the strip of a week frame
struct BigWeek {
  Frame square{128, 128}, strip{256, 64};
};

// A week frame at all four shapes. The square and the strip get solid faces
// at the bout board's sizes, and each is whole in its spot: the square's in
// its top corners (under the event on the countdown), the strip's at its ends.
static void draw_week(const char *name, const UfcWeekIn &in, Frame &wide, Frame &narrow, BigWeek *big = nullptr) {
  ufc_week_draw(wide.c, in);
  ufc_week_draw(narrow.c, in);
  wide.save((std::string(name) + "-128").c_str());
  narrow.save((std::string(name) + "-64").c_str());
  const uint32_t kA = 0x00FF00, kB = 0xFF00FF;
  Pic q0(87, 63), q1(87, 63), s0(102, 74), s1(102, 74);
  q0.fill(kA), q1.fill(kB), s0.fill(kA), s1.fill(kB);
  BigWeek own;
  BigWeek &b = big != nullptr ? *big : own;
  UfcWeekIn w = in;
  w.pic[0] = q0.pic(), w.pic[1] = q1.pic();
  ufc_week_draw(b.square.c, w);
  b.square.save((std::string(name) + "-square").c_str());
  w.pic[0] = s0.pic(), w.pic[1] = s1.pic();
  ufc_week_draw(b.strip.c, w);
  b.strip.save((std::string(name) + "-strip").c_str());
  const int top = ufc_tape_turn(in) ? 0 : 17;
  CHECK_EQ(b.square.count(kA), 48 * 48);
  CHECK_EQ(b.square.count(kA, 0, top, 47, top + 47), 48 * 48);
  CHECK_EQ(b.square.count(kB, 80, top, 127, top + 47), 48 * 48);
  CHECK_EQ(b.strip.count(kA), 56 * 56);
  CHECK_EQ(b.strip.count(kA, 0, 0, 55, 55), 56 * 56);
  CHECK_EQ(b.strip.count(kB, 200, 0, 255, 55), 56 * 56);
}

static void test_week_frames() {
  zone(kCentral);
  UfcCard c = card("card_pre.json");
  UfcTape red = tape("fixtures/ufc/fighter_2504169.json", 2504169);
  UfcTape blue = tape("fixtures/ufc/fighter_4881999.json", 4881999);
  CHECK_EQ(c.bout[12].red.id, red.id);
  CHECK_EQ(c.bout[12].blue.id, blue.id);
  UfcBoutInfo info;
  info.bout = c.bout[12].id;
  info.match = 1;
  snprintf(info.segment, sizeof(info.segment), "MAIN CARD");
  UfcWeekIn in;
  in.card = &c;
  in.bout = 12;
  in.info = &info;
  in.red = &red;
  in.blue = &blue;

  // Wednesday: the countdown only, whichever ten seconds it is
  in.now = kMain335 - 3 * 86400 - 3 * 3600;
  CHECK(!ufc_tape_turn(in));
  Frame ww(128, 64), wn(64, 64);
  BigWeek wb;
  draw_week("week-3-days", in, ww, wn, &wb);
  in.now += 10;
  CHECK(!ufc_tape_turn(in));
  CHECK(ww.count(kUfcGold, 36, 0, 92, 15) > 60);  // UFC 335
  CHECK(ww.count(kUfcRed, 0, 16, 63, 27) > 40);   // OLIVEIRA
  CHECK(ww.count(kUfcBlue, 64, 16, 127, 27) > 30);
  CHECK(ww.count(kUfcWhite, 0, 48, 127, 63) > 60);  // 3 DAYS
  CHECK(wn.count(kUfcRed, 0, 12, 63, 19) > 40);
  CHECK(wn.count(kUfcBlue, 0, 20, 63, 27) > 30);
  CHECK(wn.count(kUfcWhite, 0, 48, 63, 63) > 60);
  // The square: UFC 335 over the faces, the names under them, 3 DAYS in the
  // doubled letters at the bottom, across most of the width
  CHECK(wb.square.count(kUfcGold, 36, 0, 92, 15) > 60);
  CHECK(wb.square.count(kUfcRed, 0, 66, 63, 77) > 30);
  CHECK(wb.square.count(kUfcBlue, 64, 66, 127, 77) > 20);
  CHECK(wb.square.count(kUfcGrey, 48, 36, 79, 47) > 10);  // VS between the faces
  CHECK(wb.square.count(kUfcWhite, 0, 96, 127, 127) > 300);
  // 6 letters 16 wide, centred: x 16 to 111
  CHECK(wb.square.lit(16, 96, 23, 127) > 0);
  CHECK(wb.square.lit(104, 96, 111, 127) > 0);
  CHECK_EQ(wb.square.lit(0, 96, 15, 127) + wb.square.lit(112, 96, 127, 127), 0);
  // The strip: the two panel countdown between the faces, centred on the strip
  CHECK(wb.strip.count(kUfcGold, 100, 0, 156, 15) > 60);
  CHECK(wb.strip.count(kUfcRed, 56, 16, 127, 27) > 40);
  CHECK(wb.strip.count(kUfcBlue, 128, 16, 199, 27) > 30);
  CHECK(wb.strip.count(kUfcWhite, 56, 48, 199, 63) > 60);

  // Fight day: the countdown and the tape, ten seconds each
  in.now = kMain335 - 5 * 3600;  // an even ten seconds
  CHECK(!ufc_tape_turn(in));
  Frame dw(128, 64), dn(64, 64);
  draw_week("fight-day", in, dw, dn);
  in.now += 10;
  CHECK(ufc_tape_turn(in));
  Frame tw(128, 64), tn(64, 64);
  BigWeek tb;
  draw_week("tape", in, tw, tn, &tb);
  // The square's tape under the faces, the strip's between them: a value at
  // each side of every row
  for (int y : {69, 82, 95, 108}) {
    CHECK(tb.square.count(kUfcWhite, 0, y, 45, y + 11) > 10);
    CHECK(tb.square.count(kUfcWhite, 82, y, 127, y + 11) > 10);
  }
  CHECK(tb.square.count(kUfcRed, 0, 57, 63, 64) > 20);  // the names over the rows
  CHECK(tb.square.count(kUfcBlue, 64, 57, 127, 64) > 20);
  for (int y : {13, 26, 39, 52}) {
    CHECK(tb.strip.count(kUfcWhite, 56, y, 101, y + 11) > 10);
    CHECK(tb.strip.count(kUfcWhite, 154, y, 199, y + 11) > 10);
  }
  CHECK(tw.px != dw.px);
  for (int y : {13, 26, 39, 52}) {  // a value at each side of every row
    CHECK(tw.count(kUfcWhite, 0, y, 45, y + 11) > 10);
    CHECK(tw.count(kUfcWhite, 82, y, 127, y + 11) > 10);
  }
  for (int y : {22, 33, 44, 55}) {
    CHECK(tn.count(kUfcWhite, 0, y, 24, y + 7) > 8);
    CHECK(tn.count(kUfcWhite, 39, y, 63, y + 7) > 8);
  }
  in.now += 10;
  CHECK(!ufc_tape_turn(in));
  // One fighter not read: no tape
  in.now -= 10;
  in.blue = nullptr;
  CHECK(!ufc_tape_turn(in));
  // ESPN has none of it for one fighter: dashes on that side, not a zero
  UfcTape bare;
  bare.id = blue.id;
  in.blue = &bare;
  Frame bw(128, 64), bn(64, 64);
  draw_week("tape-missing", in, bw, bn);
  CHECK(bw.lit(114, 52, 127, 63) > 0);
  CHECK(bw.lit(114, 52, 127, 63) < tw.lit(114, 52, 127, 63));

  // Two records with draws don't fit one panel: Green's and Moreno's, both on
  // this card
  char l[kUfcRecordMax] = "36-18-1", r[kUfcRecordMax] = "24-10-2";
  espn::detail::ufc_tape_records(l, r);
  CHECK_STR(l, "36-18");
  CHECK_STR(r, "24-10");
  char l2[kUfcRecordMax] = "22-7-2", r2[kUfcRecordMax] = "18-6-1";
  espn::detail::ufc_tape_records(l2, r2);
  CHECK_STR(l2, "22-7-2");
  CHECK_STR(r2, "18-6-1");
  Frame rw(128, 64), rn(64, 64);
  in.blue = &blue;
  snprintf(c.bout[12].red.record, sizeof(c.bout[12].red.record), "36-18-1");
  snprintf(c.bout[12].blue.record, sizeof(c.bout[12].blue.record), "24-10-2");
  draw_week("tape-draws", in, rw, rn);
  CHECK_EQ(rn.lit(25, 22, 38, 29), 0);  // a gap between them, and no label in it

  // A title fight is gold on the countdown
  info.title = true;
  Frame gw(128, 64), gn(64, 64);
  in.now -= 10;
  draw_week("fight-day-title", in, gw, gn);
  CHECK(gw.count(kUfcGold, 0, 29, 127, 36) > 30);
  CHECK(gn.count(kUfcGold, 0, 30, 63, 37) > 30);

  // Every bout of both recorded cards, and a fighter not named yet: nothing
  // runs off a side (the outer columns of a centred line stay dark)
  info.title = false;
  snprintf(info.segment, sizeof(info.segment), "EARLY PRELIMS");
  for (const char *f : {"card_pre.json", "card_main_r3.json", "card_missing_fighter.json"}) {
    UfcCard k = card(f);
    in.card = &k;
    for (in.bout = 0; in.bout < k.n; in.bout++) {
      k.bout[in.bout].start = kMain335 + 2 * 3600;  // "SAT 10:00 PM", the longest time
      in.now = kMain335 - 86400 * 3;
      Frame w(128, 64), n(64, 64);
      draw_week("fit", in, w, n);
      CHECK_EQ(w.lit(0, 16, 0, 63) + w.lit(127, 16, 127, 63), 0);
      CHECK_EQ(n.lit(0, 28, 0, 47) + n.lit(63, 28, 63, 47), 0);
      // No face drawn over (draw_week) and, on the square, the names and
      // lines under the faces inside the screen's outer columns
      BigWeek fb;
      draw_week("fit", in, w, n, &fb);
      CHECK_EQ(fb.square.lit(0, 66, 0, 95) + fb.square.lit(127, 66, 127, 95), 0);
    }
  }
}

// ---- Results and their splash ----------------------------------------------

static void test_results() {
  // ESPN's status documents, one of each way a bout ended
  struct Want {
    const char *file;
    UfcMethod method;
    const char *word, *how;
  };
  const Want wants[] = {
      {"ko", UfcMethod::KO, "KO", "PUNCHES"},
      {"doctor", UfcMethod::KO, "KO", "DOCTOR'S STOPPAGE"},
      {"sub", UfcMethod::SUB, "SUB", "TRIANGLE CHOKE"},
      {"unanimous", UfcMethod::UNANIMOUS, "DEC", "UNANIMOUS"},
      {"split", UfcMethod::SPLIT, "SPLIT", "SPLIT"},
      {"majority", UfcMethod::MAJORITY, "DEC", "MAJORITY"},
      {"draw", UfcMethod::DRAW, "DRAW", ""},
      {"no_contest", UfcMethod::NO_CONTEST, "NO CONTEST", ""},
      {"dq", UfcMethod::DQ, "DQ", ""},
  };
  for (const Want &w : wants) {
    const UfcResult r = result(w.file, 7);
    CHECK(r.method == w.method);
    CHECK_STR(ufc_method_word(r.method), w.word);
    CHECK_STR(r.how, w.how);
  }
  CHECK(ufc_method("") == UfcMethod::NONE);
  CHECK(ufc_method(nullptr) == UfcMethod::NONE);
  CHECK(ufc_method("something-new") == UfcMethod::OTHER);
  CHECK_STR(ufc_method_word(UfcMethod::OTHER), "");

  // A bout still on has no result: read, with no method. Anything else that
  // isn't a status document is refused and leaves the result alone.
  UfcResult r = result("ko", 7);
  std::string live = "{\"clock\":137.0,\"period\":3,\"type\":{\"name\":\"STATUS_IN_PROGRESS\",\"state\":\"in\"}}";
  UfcResult none;
  StrSource s1(live);
  CHECK(parse_ufc_result_from(s1, 7, none));
  CHECK(none.method == UfcMethod::NONE);
  CHECK(!ufc_take_result(r, none, 7));  // the same bout: the KO in hand stays
  none.bout = 8;
  CHECK(ufc_take_result(r, none, 8));  // the board moved on to bout 8: take its
  CHECK(ufc_take_result(r, none, 0));  // nothing on the board: take
  // A finished card, KO on the board (bout 7). The follow choice changed to
  // bout 8 and back while a read ran, so the read brought bout 8's decision:
  // the board keeps its KO, not FINAL
  UfcResult other = result("unanimous", 8);
  CHECK(!ufc_take_result(r, other, 7));
  CHECK(ufc_take_result(r, other, 8));  // bout 8 is on the board now: take
  UfcResult fresh;                      // none in hand yet
  CHECK(ufc_take_result(fresh, r, 7));
  CHECK(ufc_take_result(fresh, other, 7));  // in hand is nobody's: take any
  UfcResult corrected = result("sub", 7);  // ESPN corrected the board's own
  CHECK(ufc_take_result(r, corrected, 7));
  // In hand is another bout's (the race above on old firmware): the board's own replaces it
  CHECK(ufc_take_result(other, r, 7));
  std::string doc = slurp("fixtures/ufc/status_ko.json");
  for (const std::string &bad : {doc.substr(0, doc.size() / 2), std::string(), std::string("{\"error\":{\"code\":404}}")}) {
    StrSource s(bad);
    CHECK(!parse_ufc_result_from(s, 9, r));
    CHECK_EQ(r.bout, 7u);
  }
  StrSource s2(doc);
  CHECK(!parse_ufc_result_from(s2, 0, r));

  char url[160];
  ufc_result_url(url, sizeof(url), 600062700, 401933596);
  CHECK(strstr(url, "/mma/leagues/ufc/events/600062700/competitions/401933596/status") != nullptr);

  // The judges' cards, from the scoreboard: the 12/5 main event at 21:46 UTC
  UfcCard d = card("card_done.json");
  const UfcBout &m = d.bout[13];
  CHECK(ufc_judged(m));
  const int red[3] = {47, 47, 46}, blue[3] = {48, 48, 49};
  for (int i = 0; i < 3; i++) {
    CHECK_EQ((int) m.red.judge[i], red[i]);
    CHECK_EQ((int) m.blue.judge[i], blue[i]);
  }
  CHECK(!ufc_judged(d.bout[12]));  // the co-main's KO
  UfcCard live_card = card("card_main_r3.json");
  CHECK(!ufc_judged(live_card.bout[13]));  // still on

  // Which bout's result is read: the board's, once it is final
  CHECK_EQ(ufc_result_for(d, 13), 13);
  CHECK_EQ(ufc_result_for(live_card, 13), -1);
  CHECK_EQ(ufc_result_for(d, -1), -1);
  CHECK_EQ(ufc_result_for(d, 99), -1);
  // The read that finds the board's bout over holds it, so it reads that
  // bout's result and not the next one's details
  UfcCard before = card("card_end.json");
  const uint32_t id = before.bout[1].id;
  CHECK_EQ(ufc_read_held(before, id, 0), id);
  UfcCard after = before;
  after.bout[1].state = UfcState::FINAL;
  after.bout[2].state = UfcState::PRE_FIGHT;
  CHECK_EQ(ufc_pick(after, ufc_read_held(before, id, 0), kWhole), 1);
  CHECK_EQ(ufc_pick(after, 0, kWhole), 2);
  // Following only the main event, a prelim that ended has no result read,
  // even when it was on the board until the owner changed Fight cards
  CHECK_EQ(ufc_result_for(after, ufc_pick(after, id, kWhole)), 1);
  CHECK_EQ(ufc_result_for(after, ufc_pick(after, id, follow(UfcCards::MAIN))), -1);
  CHECK_EQ(ufc_result_for(after, ufc_pick(after, id, follow(UfcCards::OFF, "4275043:Park"))), 1);  // their fighter's
  // Up next, the bout before it, for the LAST line: a panel switched to UFC
  // between bouts, or one whose last bout was never on its board
  UfcCard next = after;
  next.bout[2].state = UfcState::WALKOUT;
  CHECK_EQ(ufc_pick(next, 0, kWhole), 2);
  CHECK_EQ(ufc_result_for(next, 2), 1);
  next.bout[2].state = UfcState::LIVE;  // not while it is on
  CHECK_EQ(ufc_result_for(next, 2), -1);
  UfcCard mains = card("card_done.json");  // following the main event: the co-main's
  mains.bout[13].state = UfcState::PRE_FIGHT;
  CHECK_EQ(ufc_pick(mains, 0, follow(UfcCards::MAIN)), 13);
  CHECK_EQ(ufc_result_for(mains, 13), 12);
  CHECK_EQ(ufc_result_for(mains, -1), -1);
  CHECK_EQ(ufc_read_held(after, id, id), id);  // held: until the hold ends
  CHECK_EQ(ufc_read_held(after, id, 0), 0u);
  CHECK_EQ(ufc_read_held(after, 12345, 0), 0u);

  char rec[16];
  ufc_record_won(rec, sizeof(rec), "17-2");
  CHECK_STR(rec, "18-2");
  ufc_record_won(rec, sizeof(rec), "15-10-2");
  CHECK_STR(rec, "16-10-2");
  ufc_record_won(rec, sizeof(rec), "9-0");
  CHECK_STR(rec, "10-0");
  ufc_record_won(rec, sizeof(rec), "");
  CHECK_STR(rec, "");
}

// UFC 335's main event (Oliveira vs Lopes, 401913649) as ESPN sent it. At
// FINAL (04:55:05 UTC) the scoreboard's clock was 4:04, the clock left when
// the bout stopped, and the core status had "KO/TKO" with no description.
// At 04:58:25 both had the official R1 0:58, the status with "Punch".
static void test_finish_time() {
  UfcCard left = card("card_335_main_final_left.json"), official = card("card_335_main_final_official.json");
  const int i = ufc_find(left, 401913649);
  CHECK(i >= 0);
  CHECK_EQ(ufc_find(official, 401913649), i);
  const UfcBout &a = left.bout[i], &b = official.bout[i];
  CHECK(a.state == UfcState::FINAL);
  CHECK(b.state == UfcState::FINAL);
  CHECK_EQ((int) a.round, 1);
  CHECK_EQ((int) a.clock_s, 244);  // 4:04
  CHECK_EQ((int) b.clock_s, 58);   // 0:58
  const UfcResult early = result("335_ko_early", a.id), ko = result("335_ko", a.id);
  CHECK(early.method == UfcMethod::KO);
  CHECK_STR(early.how, "");
  CHECK(ko.method == UfcMethod::KO);
  CHECK_STR(ko.how, "PUNCH");

  // No time while the result has no description, or isn't read, or is
  // another bout's; the official time once it has one
  char big[12], st[24];
  CHECK(!ufc_finish_time_in(a, &early));
  ufc_big_text(big, sizeof(big), a, 0, &early);
  CHECK_STR(big, "");
  ufc_big_text(big, sizeof(big), a, 0, nullptr);
  CHECK_STR(big, "");
  UfcResult other = ko;
  other.bout = a.id + 1;
  ufc_big_text(big, sizeof(big), b, 0, &other);
  CHECK_STR(big, "");
  ufc_big_text(big, sizeof(big), b, 0, &ko);
  CHECK_STR(big, "0:58");
  ufc_state_text(st, sizeof(st), a, left, nullptr, &early);
  CHECK_STR(st, "KO R1");  // the line over it says how all along

  // Every look: nothing on the panel reads 4:04 before the description. The
  // frame with the early result matches the one with no clock at all.
  UfcPageIn in;
  in.bout = i;
  for (bool faces : {true, false})
    for (int w : {64, 128}) {
      in.faces = faces;
      in.card = &left;
      in.result = &early;
      Frame wait(w, 64), blank(w, 64), done(w, 64);
      ufc_draw(wait.c, in);
      UfcCard none = left;
      none.bout[i].clock_s = 0;  // ESPN's "-"
      in.card = &none;
      ufc_draw(blank.c, in);
      CHECK(wait.px == blank.px);
      in.card = &official;
      in.result = &ko;
      ufc_draw(done.c, in);
      CHECK(done.px != blank.px);
      if (faces && w == 128) {
        wait.save("final-335-wait-128");
        done.save("final-335-official-128");
      }
    }

  // The splash, which comes as soon as the KO is read: the round, no time
  UfcSplash s;
  s.bout = a.id;
  ufc_splash_cards(s, a, 0);
  Frame sw(128, 64), sb(128, 64), so(128, 64);
  CHECK(ufc_splash_draw(sw.c, a, early, s, 2000));
  UfcBout zero = a;
  zero.clock_s = 0;
  CHECK(ufc_splash_draw(sb.c, zero, early, s, 2000));
  CHECK(sw.px == sb.px);
  CHECK(ufc_splash_draw(so.c, b, ko, s, 2000));
  CHECK(so.px != sb.px);

  // A decision's 5:00, a no contest's, a could-not-continue's and a DQ's
  // time show at once: ESPN gives them no description, and on 12/12 the
  // time was already the official one (bout 7's no contest R2 1:28, bout
  // 10's could not continue R2 2:20)
  UfcBout t = b;
  t.clock_s = 300;
  UfcResult dec;
  dec.bout = t.id;
  dec.method = UfcMethod::UNANIMOUS;
  CHECK(ufc_finish_time_in(t, &dec));
  t.clock_s = 0;
  CHECK(!ufc_finish_time_in(t, &dec));  // "-" still
  t.clock_s = 140;
  const UfcResult cnc = result("cnc", t.id);
  CHECK(cnc.method == UfcMethod::OTHER);
  CHECK_STR(cnc.how, "");
  CHECK(ufc_finish_time_in(t, &cnc));
  const UfcResult nc = result("no_contest", t.id), dq = result("dq", t.id), sub = result("sub", t.id);
  CHECK(ufc_finish_time_in(t, &nc));
  CHECK(ufc_finish_time_in(t, &dq));
  CHECK(ufc_finish_time_in(t, &sub));  // "Triangle Choke"
  UfcResult sub_early = sub;
  sub_early.how[0] = '\0';
  CHECK(!ufc_finish_time_in(t, &sub_early));
  // Only a final bout has a finish time
  t.state = UfcState::END;
  CHECK(!ufc_finish_time_in(t, &dec));
}

// The co-main of 12/5 as ESPN sent it: Submission first, KO/TKO four minutes on
static void test_splash_due() {
  UfcCard c = card("card_main_r3.json");
  UfcBout b = c.bout[12];
  UfcResult sub = result("sub", b.id), ko = result("ko", b.id);
  UfcSplash s;
  auto play = [&s](const UfcBout &b, const UfcResult &r) {
    s.bout = b.id;
    s.method = r.method;
    s.winner = b.red.winner ? b.red.id : b.blue.winner ? b.blue.id : 0;
  };
  CHECK(ufc_splash_due(s, b, sub));
  play(b, sub);
  CHECK(!ufc_splash_due(s, b, sub));  // once
  CHECK(ufc_splash_due(s, b, ko));    // corrected: again
  play(b, ko);
  UfcBout t = b;
  t.clock_s = 72;  // only the time changed
  CHECK(!ufc_splash_due(s, t, ko));
  t.red.winner = false;
  CHECK(!ufc_splash_due(s, t, ko));  // no winner yet
  t.blue.winner = true;
  CHECK(ufc_splash_due(s, t, ko));  // the other fighter
  // Not for a bout that isn't over, another bout's result, or one with no word
  t = b;
  t.state = UfcState::END;
  CHECK(!ufc_splash_due(UfcSplash{}, t, ko));
  UfcResult other = ko;
  other.bout = 1;
  CHECK(!ufc_splash_due(UfcSplash{}, b, other));
  other = ko;
  other.method = UfcMethod::NONE;
  CHECK(!ufc_splash_due(UfcSplash{}, b, other));
  other.method = UfcMethod::OTHER;
  CHECK(!ufc_splash_due(UfcSplash{}, b, other));
  // A draw and a no contest have no winner to wait for
  UfcCard r = card("card_results.json");
  CHECK_EQ((int) r.n, 5);
  CHECK(ufc_splash_due(UfcSplash{}, r.bout[0], result("draw", r.bout[0].id)));
  CHECK(ufc_splash_due(UfcSplash{}, r.bout[1], result("no_contest", r.bout[1].id)));
}

// A splash plays from the first frame its page draws, and its bout is held
// for it
static void test_splash_waits() {
  UfcCard c = card("card_main_r3.json");
  const uint32_t id = c.bout[11].id;  // not the night's last, so held 3 minutes
  c.bout[11].state = UfcState::FINAL;
  UfcSplash s;
  CHECK(!ufc_splash_on(s, 0, 0));  // none yet
  CHECK(!ufc_still_held(c, 0, 0, s, 5000));
  CHECK(ufc_still_held(c, id, 1000, s, 1000 + kUfcHoldMs - 1));
  CHECK(!ufc_still_held(c, id, 1000, s, 1000 + kUfcHoldMs));
  s.bout = id;
  s.method = UfcMethod::KO;
  s.waiting = true;
  // Not drawn yet: it hasn't begun, and holds the bout past its 3 minutes,
  // but not past 35
  CHECK_EQ(ufc_splash_at(s, 900000), 0u);
  CHECK(ufc_splash_on(s, id, 900000));
  CHECK(!ufc_splash_on(s, id + 1, 900000));
  CHECK(ufc_still_held(c, id, 1000, s, 900000));
  CHECK(!ufc_still_held(c, id, 1000, s, 1000 + kUfcSplashWaitMs));
  // Drawn at 15 minutes: 10 seconds, then the bout is let go
  ufc_splash_seen(s, 900000);
  ufc_splash_seen(s, 900250);  // the next frame doesn't start it over
  CHECK_EQ(s.start_ms, 900000u);
  CHECK_EQ(ufc_splash_at(s, 903000), 3000u);
  CHECK(ufc_still_held(c, id, 1000, s, 909999));
  CHECK(!ufc_still_held(c, id, 1000, s, 910000));
  CHECK(!ufc_splash_on(s, id, 910000));
  // Judges' cards read while it waits come after the winner, as ever
  UfcSplash d;
  UfcBout dec = c.bout[11];
  d.bout = id;
  d.waiting = true;
  for (int i = 0; i < 3; i++)
    dec.red.judge[i] = 29, dec.blue.judge[i] = 28;
  ufc_splash_cards(d, dec, ufc_splash_at(d, 500000));
  CHECK_EQ(d.cards_ms, 8000u);
}

static void test_splash_frames() {
  UfcCard done = card("card_done.json"), past = card("card_results.json");
  struct Show {
    const char *name;
    const UfcBout &b;
    uint32_t rgb;
    bool judges;
    const char *state;  // the bout board's line once the splash is over
  };
  const Show shows[] = {
      {"ko", done.bout[12], kUfcRed, false, "KO R4"},
      {"sub", done.bout[3], kUfcYellow, false, "SUB R1"},
      {"unanimous", done.bout[13], kUfcWhite, true, "DEC R5"},
      {"split", done.bout[10], kUfcGrey, true, "SPLIT R3"},
      {"draw", past.bout[0], kUfcGrey, true, "DRAW R3"},
      {"no_contest", past.bout[1], kUfcGrey, false, "NC R1"},
      {"majority", past.bout[2], kUfcGrey, true, "DEC R3"},
      {"dq", past.bout[3], kUfcRed, false, "DQ R2"},
      {"doctor", past.bout[4], kUfcRed, false, "KO R2"},
  };
  for (const Show &x : shows) {
    const UfcResult r = result(x.name, x.b.id);
    CHECK_EQ(ufc_judged(x.b), x.judges);
    UfcSplash s;
    snprintf(s.red_before, sizeof(s.red_before), "17-2");
    snprintf(s.blue_before, sizeof(s.blue_before), "17-5");
    s.bout = x.b.id;
    ufc_splash_cards(s, x.b, 0);
    const uint32_t end = x.judges ? 14000 : 10000;
    CHECK_EQ(ufc_splash_ms(s), end);
    char st[24];
    ufc_state_text(st, sizeof(st), x.b, done, nullptr, &r);
    CHECK_STR(st, x.state);
    CHECK(ufc_text_w(st, UfcFont::F12) <= 64);
    for (int w : {128, 64}) {
      Frame on(w, 64), off(w, 64), how(w, 64), cards(w, 64), over(w, 64);
      CHECK(ufc_splash_draw(on.c, x.b, r, s, 0));
      CHECK(ufc_splash_draw(off.c, x.b, r, s, 500));
      CHECK(on.count(x.rgb) > 20);
      CHECK_EQ(on.count(x.rgb), on.lit(0, 0, w - 1, 63));  // the word and nothing else
      CHECK_EQ(off.count(x.rgb), 0);                       // it flashes ...
      CHECK_EQ(off.lit(0, 0, w - 1, 63), on.count(x.rgb)); // ... in place
      CHECK(ufc_splash_draw(how.c, x.b, r, s, 2000));
      CHECK(how.count(x.rgb, 0, 0, w - 1, w == 128 ? 31 : 15) > 20);
      const bool won = x.b.red.winner || x.b.blue.winner;
      CHECK_EQ(how.count(kUfcGold) > 20, won);  // the winner's name
      CHECK(how.lit(0, 16, w - 1, 50) > 20);    // both names when nobody won
      CHECK(ufc_splash_draw(cards.c, x.b, r, s, 8000));
      CHECK_EQ(cards.px != how.px, x.judges);  // the judges' cards took over
      CHECK(ufc_splash_draw(cards.c, x.b, r, s, end - 1));
      CHECK(!ufc_splash_draw(over.c, x.b, r, s, end));
      CHECK_EQ(over.lit(0, 0, w - 1, 63), 0);
      const std::string base = std::string("splash-") + x.name;
      const std::string tail = "-" + std::to_string(w);
      on.save((base + "-1on" + tail).c_str());
      off.save((base + "-2off" + tail).c_str());
      how.save((base + "-3how" + tail).c_str());
      cards.save((base + "-4cards" + tail).c_str());
      UfcCard one;
      one.valid = true;
      one.n = 1;
      one.bout[0] = x.b;
      UfcPageIn in;
      in.card = &one;
      in.bout = 0;
      // The final board says how, with faces and with flags: not what it
      // says before the result is read (FINAL R4)
      for (bool faces : {false, true}) {
        Frame plain(w, 64), board(w, 64);
        in.faces = faces;
        in.result = nullptr;
        ufc_draw(plain.c, in);
        in.result = &r;
        ufc_draw(board.c, in);
        CHECK(board.px != plain.px);
        if (faces)
          board.save((base + "-5board" + tail).c_str());
      }
    }
    // A 256x64 or 128x128 screen: the faces as the bout board has them, a
    // gold bar under the winner's once the word has flashed, and the two
    // panel splash (128x64 under the faces on the square, 144x64 between them
    // on the strip) and nothing else
    const bool won = x.b.red.winner || x.b.blue.winner;
    for (bool square : {true, false}) {
      const int fw = square ? 128 : 256, fh = square ? 128 : 64, face = square ? 48 : 56;
      const int vx = square ? 0 : face, vy = square ? 56 : 0, vw = square ? 128 : 144;
      Pic p0(square ? 87 : 102, square ? 63 : 74), p1(square ? 87 : 102, square ? 63 : 74);
      p0.fill(kFaceRed);
      p1.fill(kFaceBlue);
      UfcPageIn pics;
      pics.pic[0] = p0.pic();
      pics.pic[1] = p1.pic();
      const uint32_t at[3] = {0, 2000, 8000};
      const char *step[3] = {"-1on", "-3how", "-4cards"};
      for (int i = 0; i < 3; i++) {
        Frame f(fw, fh), part(vw, 64), bare(fw, fh);
        CHECK(ufc_splash_draw(f.c, x.b, r, s, at[i], &pics));
        CHECK(ufc_splash_draw(part.c, x.b, r, s, at[i]));
        CHECK(same_part(f, vx, vy, part));
        CHECK_EQ(f.count(kFaceRed, 0, 0, face - 1, face - 1), face * face);
        CHECK_EQ(f.count(kFaceBlue, fw - face, 0, fw - 1, face - 1), face * face);
        const int bar = won && at[i] >= kUfcFlashMs ? 2 * face : 0;
        CHECK_EQ(f.lit(0, 0, fw - 1, fh - 1), 2 * face * face + part.lit(0, 0, vw - 1, 63) + bar);
        if (bar != 0) {
          const int wx = x.b.red.winner ? 0 : fw - face;
          CHECK_EQ(f.count(kUfcGold, wx, face + 1, wx + face - 1, face + 2), bar);
        }
        // Before the pictures come, the spots are dark
        CHECK(ufc_splash_draw(bare.c, x.b, r, s, at[i]));
        CHECK_EQ(bare.lit(0, 0, fw - 1, fh - 1), part.lit(0, 0, vw - 1, 63) + bar);
        f.save((std::string("splash-") + x.name + step[i] + (square ? "-square" : "-strip")).c_str());
      }
    }
  }
  // With flags in place of the faces, each 28 pixels in the middle of its spot
  {
    const UfcBout &ko = done.bout[12];
    const UfcResult kr = result("ko", ko.id);
    UfcSplash ks;
    ks.bout = ko.id;
    Pic f0(28, 28), f1(28, 28);
    f0.fill(kFaceRed);
    f1.fill(kFaceBlue);
    UfcPageIn pics;
    pics.faces = false;
    pics.pic[0] = f0.pic();
    pics.pic[1] = f1.pic();
    Frame q(128, 128), t(256, 64);
    CHECK(ufc_splash_draw(q.c, ko, kr, ks, 2000, &pics));
    CHECK(ufc_splash_draw(t.c, ko, kr, ks, 2000, &pics));
    CHECK_EQ(q.count(kFaceRed, 10, 10, 37, 37), 28 * 28);
    CHECK_EQ(q.count(kFaceBlue, 90, 10, 117, 37), 28 * 28);
    CHECK_EQ(q.count(kFaceRed) + q.count(kFaceBlue), 2 * 28 * 28);
    CHECK_EQ(t.count(kFaceRed, 14, 14, 41, 41), 28 * 28);
    CHECK_EQ(t.count(kFaceBlue, 214, 14, 241, 41), 28 * 28);
    q.save("splash-ko-flags-square");
    t.save("splash-ko-flags-strip");
  }
  // The judges' cards a read or two after the decision: up for their six
  // seconds when they come, once, with the bout board back in between
  const UfcBout &dec = done.bout[13];
  const UfcResult dr = result("unanimous", dec.id);
  UfcBout bare = dec;
  bare.blue.judge[2] = 0;  // two of three in
  UfcSplash late;
  late.bout = dec.id;
  ufc_splash_cards(late, bare, 0);
  Frame lf(128, 64);
  CHECK(ufc_splash_draw(lf.c, bare, dr, late, 9999));
  CHECK(!ufc_splash_draw(lf.c, bare, dr, late, 10000));
  ufc_splash_cards(late, dec, 40000);
  CHECK(ufc_splash_draw(lf.c, dec, dr, late, 40000));
  UfcSplash prompt = late;
  prompt.cards_ms = 8000;
  Frame pf(128, 64);
  CHECK(ufc_splash_draw(pf.c, dec, dr, prompt, 8000));
  CHECK(lf.px == pf.px);
  ufc_splash_cards(late, dec, 70000);  // the next read doesn't play them again
  CHECK(ufc_splash_draw(lf.c, dec, dr, late, 45999));
  CHECK(!ufc_splash_draw(lf.c, dec, dr, late, 46000));
  late = UfcSplash{};
  late.bout = 1;  // another bout's splash
  ufc_splash_cards(late, dec, 0);
  CHECK_EQ(late.cards_ms, 0u);
  // Corrected to a no contest with the scoreboard's winner still set: it
  // plays, names both and has no winner, and again only for a new result
  const UfcBout &won = done.bout[12];
  CHECK(won.red.winner);
  const UfcResult nc = result("no_contest", won.id);
  UfcSplash ns;
  ns.bout = won.id;
  ns.method = UfcMethod::KO;
  ns.winner = won.red.id;
  snprintf(ns.red_before, sizeof(ns.red_before), "17-2");
  CHECK(ufc_splash_due(ns, won, nc));
  ns.method = nc.method;
  ns.winner = 0;
  CHECK(!ufc_splash_due(ns, won, nc));
  UfcBout cleared = won;
  cleared.red.winner = false;
  CHECK(!ufc_splash_due(ns, cleared, nc));
  for (int w : {128, 64}) {
    Frame stale(w, 64), fair(w, 64);
    CHECK(ufc_splash_draw(stale.c, won, nc, ns, 2000));
    CHECK(ufc_splash_draw(fair.c, cleared, nc, ns, 2000));
    CHECK_EQ(stale.count(kUfcGold), 0);
    CHECK(stale.px == fair.px);
  }
  // The board after the splash, and Up next's last result once the main
  // event walks out: drawn as for a scoreboard with no winner set, so no
  // name dimmed as the loser and none named as the winner
  UfcCard fixed = done;
  fixed.bout[12].red.winner = false;
  UfcCard walk = done, walk_fixed = fixed;
  walk.bout[13].state = walk_fixed.bout[13].state = UfcState::WALKOUT;
  CHECK(ufc_between(walk, walk.bout[13]));
  for (bool faces : {true, false}) {
    UfcPageIn st, fa;
    st.faces = fa.faces = faces;
    st.result = fa.result = st.last = fa.last = &nc;
    st.card = &done;
    fa.card = &fixed;
    st.bout = fa.bout = 12;
    Frame sw(128, 64), sn(64, 64), fw(128, 64), fn(64, 64);
    draw_both(faces ? "nc-board-faces" : "nc-board-flags", st, sw, sn);
    draw_both("nc-board-fair", fa, fw, fn);
    CHECK(sw.px == fw.px);
    CHECK(sn.px == fn.px);
    st.card = &walk;
    fa.card = &walk_fixed;
    st.bout = fa.bout = 13;
    st.result = fa.result = nullptr;
    draw_both(faces ? "nc-next-faces" : "nc-next-flags", st, sw, sn);
    draw_both("nc-next-fair", fa, fw, fn);
    CHECK(sw.px == fw.px);
    CHECK(sn.px == fn.px);
    // Without the result read it still names the scoreboard's winner
    st.last = nullptr;
    Frame ow(128, 64), on(64, 64);
    draw_both("nc-next-unread", st, ow, on);
    CHECK(ow.px != sw.px);
  }
  // Up next's last result says how, from the result read when it is that
  // bout's (MACHADO GARRY by KO in round 4, the 12/5 co-main)
  char last[32];
  const UfcResult ko = result("ko", won.id), other = result("no_contest", done.bout[11].id),
                  drawn = result("draw", won.id);
  for (size_t max : {19, 12}) {
    espn::detail::ufc_last_text(last, sizeof(last), done, 13, max, &ko);
    CHECK_STR(last, "GARRY KO R4");
    espn::detail::ufc_last_text(last, sizeof(last), done, 13, max, &nc);
    CHECK_STR(last, "NC R4");
    espn::detail::ufc_last_text(last, sizeof(last), done, 13, max, &drawn);
    CHECK_STR(last, "DRAW R4");
    espn::detail::ufc_last_text(last, sizeof(last), done, 13, max, nullptr);  // not read
    CHECK_STR(last, "GARRY R4");
    espn::detail::ufc_last_text(last, sizeof(last), done, 13, max, &other);  // another bout's
    CHECK_STR(last, "GARRY R4");
  }
  // A long name gives way to the method, then the round goes
  UfcCard longer = done;
  snprintf(longer.bout[12].red.name, sizeof(longer.bout[12].red.name), "DANIYALBEKOV");
  longer.bout[12].round = 3;
  const UfcResult split = result("split", won.id);
  espn::detail::ufc_last_text(last, sizeof(last), longer, 13, 19, &split);
  CHECK_STR(last, "DANIYALBEK SPLIT R3");
  espn::detail::ufc_last_text(last, sizeof(last), longer, 13, 12, &split);
  CHECK_STR(last, "DANIYA SPLIT");
  espn::detail::ufc_last_text(last, sizeof(last), longer, 13, 12, &ko);
  CHECK_STR(last, "DANIYA KO R3");
  CHECK_EQ(strlen(last), 12u);
  CHECK_EQ(espn::detail::ufc_corner_rgb(won, won.blue, kUfcBlue, &ko), kUfcDim);
  CHECK_EQ(espn::detail::ufc_corner_rgb(won, won.blue, kUfcBlue, &nc), kUfcBlue);
  CHECK_EQ(espn::detail::ufc_corner_rgb(won, won.red, kUfcRed, &ko), kUfcRed);
  // Until its result is read, and for one the panel has no word for
  char st[24];
  ufc_state_text(st, sizeof(st), done.bout[12], done, nullptr);
  CHECK_STR(st, "FINAL R4");
  UfcResult odd;
  odd.bout = done.bout[12].id;
  odd.method = UfcMethod::OTHER;
  ufc_state_text(st, sizeof(st), done.bout[12], done, nullptr, &odd);
  CHECK_STR(st, "FINAL R4");
  Frame f(64, 64);
  CHECK(!ufc_splash_draw(f.c, done.bout[12], odd, UfcSplash{}, 0));
  // The longest text ESPN could send stays on the panel: a name and a how
  // with no spaces, in a bout with no time
  UfcBout b = done.bout[12];
  memset(b.red.name, 'W', sizeof(b.red.name) - 1);
  b.clock_s = 0;
  UfcResult r = result("ko", b.id);
  memset(r.how, 'W', sizeof(r.how) - 1);
  for (int w : {128, 64}) {
    Frame big(w, 64);
    CHECK(ufc_splash_draw(big.c, b, r, UfcSplash{}, 2000));
    CHECK(big.count(kUfcGold) > 20);
  }
}

// Rodrigues vs Letho Duclos, bout 5 on 12/5: a knockdown (play 27421) with 2:22
// left in round 1, first in the 16:42 read
static void test_moments() {
  const uint32_t kBout = 401933605u, kPlay = 27421u;
  const UfcCard before = card("card_before_knockdown.json"), down = card("card_knockdown.json");
  CHECK_EQ(before.bout[4].id, kBout);
  CHECK_EQ(before.bout[4].play[0], 0u);
  CHECK(down.bout[4].state == UfcState::LIVE);
  CHECK_EQ((int) down.bout[4].round, 1);
  CHECK_EQ(down.bout[4].play[0], kPlay);
  CHECK_EQ((int) down.bout[4].knockdowns, 1);
  CHECK_EQ(down.bout[4].play[1], 0u);

  // New once: the same play in later reads doesn't flash again
  UfcMoment m;
  CHECK(!ufc_moment_read(m, before, nullptr, 1000));
  CHECK_EQ(m.bout, kBout);
  CHECK(ufc_moment_read(m, down, &before, 21000));
  CHECK_EQ(m.play, kPlay);
  CHECK(m.knockdown);
  CHECK_EQ(m.start_ms, 21000u);
  CHECK(!ufc_moment_read(m, down, &down, 41000));
  // ... nor when ESPN's list comes back empty and then whole
  UfcCard empty = down;
  empty.bout[4].play[0] = 0;
  empty.bout[4].knockdowns = 0;
  CHECK(!ufc_moment_read(m, empty, &down, 61000));
  CHECK(!ufc_moment_read(m, down, &empty, 81000));
  CHECK_EQ(m.start_ms, 21000u);
  // A second knockdown flashes, even with a lower id than the first
  UfcCard two = down;
  two.bout[4].play[0] = kPlay - 50;
  two.bout[4].play[1] = kPlay;
  two.bout[4].knockdowns = 3;
  CHECK(ufc_moment_read(m, two, &down, 101000));
  CHECK_EQ(m.play, kPlay - 50);
  CHECK(!ufc_moment_read(m, two, &two, 121000));

  // Already listed at the first read (the page just came up), or after a gap:
  // noted, not shown
  UfcMoment first;
  CHECK(!ufc_moment_read(first, down, nullptr, 1000));
  CHECK(!ufc_moment_read(first, down, &down, 21000));
  UfcMoment gap;
  ufc_moment_read(gap, before, nullptr, 1000);
  CHECK(!ufc_moment_read(gap, down, nullptr, 301000));
  CHECK(!ufc_moment_read(gap, down, &down, 321000));
  // In a bout's first seconds, when the read before had it walking out: shown
  UfcCard walk = before;
  walk.bout[4].state = UfcState::WALKOUT;
  UfcMoment early;
  CHECK(!ufc_moment_read(early, walk, nullptr, 1000));
  CHECK(ufc_moment_read(early, down, &walk, 21000));
  // Over by the read that has it: the result's, not a flash
  UfcCard over = down;
  over.bout[4].state = UfcState::FINAL;
  UfcMoment late;
  ufc_moment_read(late, before, nullptr, 1000);
  CHECK(!ufc_moment_read(late, over, &before, 21000));

  // A submission attempt is a line; a knockdown in the same read wins
  UfcCard sub = down;
  sub.bout[4].knockdowns = 0;
  UfcMoment s;
  ufc_moment_read(s, before, nullptr, 1000);
  CHECK(ufc_moment_read(s, sub, &before, 21000));
  CHECK(!s.knockdown);
  CHECK_STR(ufc_moment_cue(sub.bout[4], s, 21000), "SUB ATTEMPT");
  CHECK(ufc_moment_cue(sub.bout[4], s, 21000 + kUfcCueMs) == nullptr);
  CHECK(ufc_moment_cue(sub.bout[3], s, 21000) == nullptr);  // another bout on the board
  UfcCard both = down;
  both.bout[4].play[0] = kPlay + 1;
  both.bout[4].play[1] = kPlay;
  both.bout[4].knockdowns = 2;
  UfcMoment bm;
  ufc_moment_read(bm, before, nullptr, 1000);
  CHECK(ufc_moment_read(bm, both, &before, 21000));
  CHECK(bm.knockdown);
  CHECK_EQ(bm.play, kPlay);

  // Read while a team's game has the screen: the flash starts at the first
  // frame drawn, with the round and clock of the read, 2:22 in round 1
  {
    UfcMoment w;
    ufc_moment_read(w, before, nullptr, 1000);
    CHECK(ufc_moment_read(w, down, &before, 21000));
    CHECK(ufc_moment_on(w, down.bout[4], 80000));
    // A submission attempt read after it doesn't take its place
    UfcCard next = down;
    next.bout[4].play[0] = kPlay + 1;
    next.bout[4].play[1] = kPlay;
    next.bout[4].knockdowns = 2;
    CHECK(!ufc_moment_read(w, next, &down, 41000));
    CHECK_EQ(w.play, kPlay);
    UfcBout r2 = down.bout[4];  // a minute on, in round 2
    r2.round = 2;
    UfcMoment prompt = w;
    ufc_moment_seen(w, r2, 80000);
    ufc_moment_seen(w, r2, 80250);
    CHECK_EQ(w.start_ms, 80000u);
    CHECK(ufc_moment_on(w, r2, 80000 + kUfcDownMs - 1));
    CHECK(!ufc_moment_on(w, r2, 80000 + kUfcDownMs));
    Frame late(128, 64), at_read(128, 64), now(128, 64);
    CHECK(ufc_moment_draw(late.c, r2, w, 280, 80000));
    ufc_moment_seen(prompt, down.bout[4], 21250);
    CHECK(ufc_moment_draw(at_read.c, down.bout[4], prompt, 142, 21250));
    CHECK(late.px == at_read.px);
    CHECK(ufc_moment_draw(now.c, r2, prompt, 280, 21250));  // the bout's own clock when it didn't wait
    CHECK(now.px != at_read.px);
    // The bigger screens' burst shows the round and clock it was read at too
    for (int sq = 1; sq >= 0; sq--) {
      const int bw = sq ? 128 : 256, bh = sq ? 128 : 64;
      Frame big_late(bw, bh), big_read(bw, bh), big_now(bw, bh);
      CHECK(ufc_moment_draw(big_late.c, r2, w, 280, 80000));
      CHECK(ufc_moment_draw(big_read.c, down.bout[4], prompt, 142, 21250));
      CHECK(ufc_moment_draw(big_now.c, r2, prompt, 280, 21250));
      CHECK(big_late.px == big_read.px);
      CHECK(big_now.px != big_read.px);
    }
    CHECK_EQ(ufc_frame_every(w, true, 80000), kUfcFastFrameMs);  // and shakes from when it is drawn
    // Two minutes on it is let go, and nothing is left to hold the page up
    UfcMoment old;
    ufc_moment_read(old, before, nullptr, 1000);
    CHECK(ufc_moment_read(old, down, &before, 21000));
    CHECK(!ufc_moment_on(old, down.bout[4], 21000 + kUfcDownWaitMs));
    ufc_moment_seen(old, down.bout[4], 21000 + kUfcDownWaitMs);
    CHECK(!ufc_moment_draw(now.c, down.bout[4], old, 142, 21000 + kUfcDownWaitMs));
    CHECK(!ufc_moment_on(old, down.bout[4], 21000 + kUfcDownWaitMs));
    // The bout ends first: the result's, not a flash
    CHECK(!ufc_moment_on(prompt, over.bout[4], 22000));
  }

  // The parser: a play with no id, one with no type, other types, and more
  // than it keeps
  std::string doc = "{\"events\":[{\"id\":\"1\",\"competitions\":[{\"id\":\"7\",\"details\":["
                    "{\"type\":{\"id\":\"17\"}},{\"id\":\"9\",\"type\":{\"id\":\"13\"}},{\"id\":\"8\"},"
                    "{\"id\":\"6\",\"type\":{\"id\":\"16\"}},{\"id\":\"5\",\"type\":{\"id\":\"17\"}},"
                    "{\"id\":\"4\",\"type\":{\"id\":\"17\"}},{\"id\":\"3\",\"type\":{\"id\":\"16\"}},"
                    "{\"id\":\"2\",\"type\":{\"id\":\"17\"}}]}]}]}";
  UfcCard p;
  StrSource src(doc);
  CHECK(parse_ufc_card_from(src, p));
  CHECK_EQ(p.bout[0].play[0], 6u);
  CHECK_EQ(p.bout[0].play[3], 3u);
  CHECK_EQ((int) p.bout[0].knockdowns, 6);  // 5 and 4

  // The frames: lit, dark, lit, dark, then the word held, then the board
  const UfcBout &b = down.bout[4];
  UfcMoment f;
  f.bout = kBout;
  f.play = kPlay;
  f.knockdown = true;
  f.start_ms = 0xFFFFFF00u;  // across the millis wrap
  for (int w : {128, 64}) {
    const std::string tail = w == 128 ? "-128" : "-64";
    Frame lit(w, 64), dark(w, 64), held(w, 64), none(w, 64);
    CHECK(ufc_moment_draw(lit.c, b, f, 142, f.start_ms));
    CHECK(ufc_moment_draw(dark.c, b, f, 142, f.start_ms + kUfcDownStepMs));
    CHECK(ufc_moment_draw(held.c, b, f, 142, f.start_ms + kUfcDownMs - 1));
    CHECK(!ufc_moment_draw(none.c, b, f, 142, f.start_ms + kUfcDownMs));
    CHECK(!ufc_moment_draw(none.c, down.bout[3], f, 0, f.start_ms));  // another bout on the board
    CHECK(!ufc_moment_draw(none.c, over.bout[4], f, 0, f.start_ms));  // this one over
    CHECK_EQ(none.lit(0, 0, w - 1, 63), 0);
    lit.save(("knockdown-lit" + tail).c_str());
    dark.save(("knockdown-dark" + tail).c_str());
    CHECK(lit.count(kUfcGold) > w * 64 / 2);
    CHECK(dark.count(kUfcGold) > 100);
    CHECK(dark.count(kUfcGold) < w * 64 / 4);
    CHECK(dark.px == held.px);
    for (const Frame *fr : {&lit, &dark}) {
      CHECK(fr->count(kUfcRed, 0, 0, w - 1, 17) > 20);
      CHECK(fr->count(kUfcBlue, 0, 0, w - 1, 17) > 20);
    }
    CHECK(dark.count(kUfcWhite, 0, 46, w - 1, 63) > 20);  // the round and clock
    CHECK_EQ(dark.lit(0, 18, 1, 63), 0);                  // the word clears the edges
    CHECK_EQ(dark.lit(w - 2, 18, w - 1, 63), 0);
  }
  // A 256x64 or 128x128 screen: the knockdown hits. A gold and orange burst
  // behind the word with a white hot centre, the frame shaking for its first
  // 900 ms, then from 2000 ms the burst dims and the word turns gold. Settled,
  // KNOCK takes x 24 to 103 and DOWN 32 to 95 on the square, and KNOCKDOWN 56
  // to 199 on the strip.
  {
    auto light = [](const Frame &fr) {
      long sum = 0;
      for (uint16_t p : fr.px)
        sum += ((p >> 11) << 3) + (((p >> 5) & 0x3F) << 2) + ((p & 0x1F) << 3);
      return sum;
    };
    for (int sq = 1; sq >= 0; sq--) {
      const int w = sq ? 128 : 256, h = sq ? 128 : 64;
      const std::string tail = sq ? "-square" : "-strip";
      // No frame lights more than the smaller boards' flash: gold under the names
      Frame gold(w, h);
      ufc_fill(gold.c, 0, 9, w - 1, h - 1, kUfcGold);
      long brightest = 0;
      for (uint32_t ms = 0; ms < kUfcDownMs; ms += kUfcFastFrameMs) {
        Frame fr(w, h);
        CHECK(ufc_moment_draw(fr.c, b, f, 142, f.start_ms + ms));
        brightest = std::max(brightest, light(fr));
      }
      CHECK(brightest <= light(gold));
      CHECK(brightest * 10 > light(gold) * 6);  // and still a flash
      Frame hit(w, h), next(w, h), still(w, h), settled(w, h), held(w, h), none(w, h);
      CHECK(ufc_moment_draw(hit.c, b, f, 142, f.start_ms));
      CHECK(ufc_moment_draw(next.c, b, f, 142, f.start_ms + kUfcFastFrameMs));
      CHECK(ufc_moment_draw(still.c, b, f, 142, f.start_ms + kUfcShakeMs + 100));
      CHECK(ufc_moment_draw(settled.c, b, f, 142, f.start_ms + kUfcFadeMs + kUfcFadeLenMs));
      CHECK(ufc_moment_draw(held.c, b, f, 142, f.start_ms + kUfcDownMs - 1));
      CHECK(!ufc_moment_draw(none.c, b, f, 142, f.start_ms + kUfcDownMs));
      hit.save(("knockdown-hit" + tail).c_str());
      next.save(("knockdown-next" + tail).c_str());
      settled.save(("knockdown-settled" + tail).c_str());
      // The hit: white in the middle, both colours of ray round it, nothing
      // dark under the names but the word
      const int cx = w / 2, cy = sq ? 66 : 34;
      CHECK(hit.count(0xFFFFFF, cx - 12, cy - 12, cx + 12, cy + 12) > 400);
      CHECK(hit.count(kUfcGold) > w * h / 5);
      CHECK(hit.count(0x9A3C00) > w * h / 5);
      CHECK_EQ(hit.lit(0, 9, 3, h - 1), 4 * (h - 9));
      CHECK(hit.px != next.px);  // it moves
      // Settled: the word in gold and nothing else gold, the dim rays, the
      // round and the clock in white under it
      if (sq) {
        const int knock = settled.count(kUfcGold, 24, 24, 103, 55), down2 = settled.count(kUfcGold, 32, 60, 95, 91);
        CHECK(knock > 300);
        CHECK(down2 > 200);
        CHECK_EQ(settled.count(kUfcGold), knock + down2);
        CHECK(settled.count(kUfcWhite, 0, 100, 127, 115) > 100);
        CHECK_EQ(settled.count(kUfcWhite), settled.count(kUfcWhite, 0, 100, 127, 115));
      } else {
        const int word = settled.count(kUfcGold, 56, 13, 199, 44);
        CHECK(word > 500);
        CHECK_EQ(settled.count(kUfcGold), word);
        CHECK(settled.count(kUfcWhite, 0, 49, 255, 60) > 30);
        CHECK_EQ(settled.count(kUfcWhite), settled.count(kUfcWhite, 0, 49, 255, 60));
      }
      CHECK(settled.count(0x2A1600) > w * h / 5);
      CHECK_EQ(settled.count(0xFFFFFF), 0);
      // Once the page is back to four frames a second nothing turns or shakes:
      // every frame up to the fade is the same picture, and so is every one
      // after it. A ray still turning would jump from one to the next.
      Frame bright(w, h);
      CHECK(ufc_moment_draw(bright.c, b, f, 142, f.start_ms + kUfcFastMs));
      for (uint32_t ms = kUfcFastMs; ms < kUfcDownMs; ms += kUfcFrameMs) {
        if (ms > kUfcFadeMs && ms < kUfcFadeMs + kUfcFadeLenMs)
          continue;
        Frame fr(w, h);
        CHECK(ufc_moment_draw(fr.c, b, f, 142, f.start_ms + ms));
        CHECK(fr.px == (ms <= kUfcFadeMs ? bright.px : settled.px));
      }
      // The names in their corners' halves
      for (const Frame *fr : {&hit, &next, &settled, &held}) {
        CHECK(fr->count(kUfcRed, 0, 0, w / 2 - 1, 8) > 20);
        CHECK(fr->count(kUfcBlue, w / 2, 0, w - 1, 8) > 20);
        CHECK_EQ(fr->count(kUfcRed, w / 2, 0, w - 1, 8), 0);
      }
    }
    // The burst turns less each fast frame, under 2 degrees at the most, and
    // stops with the shake
    float last_turn = 0.035f;
    for (uint32_t ms = kUfcFastFrameMs; ms <= kUfcShakeMs; ms += kUfcFastFrameMs) {
      const float turn = espn::detail::ufc_burst_turn(ms) - espn::detail::ufc_burst_turn(ms - kUfcFastFrameMs);
      CHECK(turn > 0 && turn < last_turn);
      last_turn = turn;
    }
    CHECK(espn::detail::ufc_burst_turn(kUfcDownMs) == espn::detail::ufc_burst_turn(kUfcShakeMs));
    // The shake dies away, a new offset each fast frame
    CHECK(espn::detail::ufc_shake(0, 4, 0) == 4);
    CHECK(espn::detail::ufc_shake(kUfcFastFrameMs, 4, 0) < 0);
    CHECK_EQ(espn::detail::ufc_shake(kUfcShakeMs, 4, 0), 0);
    CHECK_EQ(espn::detail::ufc_shake(kUfcShakeMs + 400, 4, 1), 0);
    // Twenty frames a second for the knockdown's first second on the bigger
    // screens only, else four
    CHECK_EQ(ufc_frame_every(f, true, f.start_ms), kUfcFastFrameMs);
    CHECK_EQ(ufc_frame_every(f, true, f.start_ms + kUfcFastMs - 1), kUfcFastFrameMs);
    CHECK_EQ(ufc_frame_every(f, true, f.start_ms + kUfcFastMs), kUfcFrameMs);
    CHECK_EQ(ufc_frame_every(f, false, f.start_ms), kUfcFrameMs);
    UfcMoment sub_m = f, quiet;
    sub_m.knockdown = false;
    CHECK_EQ(ufc_frame_every(sub_m, true, f.start_ms), kUfcFrameMs);
    CHECK_EQ(ufc_frame_every(quiet, true, 0), kUfcFrameMs);
    // The quick atan2, and the rays drawn without one match rays drawn with it
    // but for a pixel on a line between two
    for (int i = 0; i < 3600; i++) {
      const float t = i * 0.00174533f - 3.14159f, x = cosf(t) * (1 + i % 7), y = sinf(t) * (1 + i % 7);
      CHECK(fabsf(espn::detail::ufc_atan2(y, x) - atan2f(y, x)) < 0.0003f);
    }
    Frame rays(128, 128);
    const float rcx = 66.5f, rcy = 61.f, rot = 0.7f;
    espn::detail::ufc_rays(rays.c, 0, rcx, rcy, rot, kUfcGold, 0x9A3C00);
    int off = 0;
    for (int y = 0; y < 128; y++)
      for (int x = 0; x < 128; x++) {
        const float a = atan2f(y + 0.5f - rcy, x + 0.5f - rcx) + rot;
        const int i = (int) floorf((a + 4 * 3.14159265f) / (2 * 3.14159265f / 16));
        off += rays.px[(size_t) y * 128 + x] != Frame::c565((i % 2) ? kUfcGold : 0x9A3C00);
      }
    CHECK(off < 20);
  }
  // The submission attempt's line takes the weight class's place
  UfcPageIn in;
  in.card = &down;
  in.bout = 4;
  in.clock_s = 142;
  in.cue = "SUB ATTEMPT";
  Frame w1(128, 64), n1(64, 64);
  draw_both("sub-attempt", in, w1, n1);
  CHECK(w1.count(kUfcWhite, 0, 56, 127, 63) > 30);
  CHECK_EQ(w1.count(kUfcDim, 0, 56, 127, 63), 0);
  CHECK(n1.count(kUfcWhite, 0, 56, 63, 63) > 30);
  CHECK_EQ(n1.count(kUfcDim, 0, 56, 63, 63), 0);
  // ... on the flag rows too, left of the two-panel board's big clock
  in.faces = false;
  Frame w2(128, 64), n2(64, 64);
  draw_both("sub-attempt-rows", in, w2, n2);
  CHECK(w2.count(kUfcWhite, 0, 56, 61, 63) > 30);
  CHECK_EQ(w2.count(kUfcDim, 0, 56, 61, 63), 0);
  CHECK(n2.count(kUfcWhite, 0, 56, 63, 63) > 30);
}

// ---- Pictures ---------------------------------------------------------------

static void test_pictures() {
  // Where they come from: the links opened by hand on 12/8/2026
  char url[128];
  ufc_face_url(url, sizeof(url), 4285679, 28);
  CHECK_STR(url, "https://a.espncdn.com/combiner/i?img=/i/headshots/mma/players/full/4285679.png&w=51&h=37");
  ufc_face_url(url, sizeof(url), 4294967295u, 22);
  CHECK_STR(url, "https://a.espncdn.com/combiner/i?img=/i/headshots/mma/players/full/4294967295.png&w=40&h=29");
  // The square's and the strip's: ESPN sent these sizes, opened by hand on 12/12/2026
  ufc_face_url(url, sizeof(url), 4285679, 48);
  CHECK_STR(url, "https://a.espncdn.com/combiner/i?img=/i/headshots/mma/players/full/4285679.png&w=87&h=63");
  ufc_face_url(url, sizeof(url), 4285679, 56);
  CHECK_STR(url, "https://a.espncdn.com/combiner/i?img=/i/headshots/mma/players/full/4285679.png&w=102&h=74");
  ufc_face_url(url, sizeof(url), 0, 28);
  CHECK_STR(url, "");
  ufc_flag_url(url, sizeof(url), "ngr");
  CHECK_STR(url, "https://a.espncdn.com/combiner/i?img=/i/teamlogos/countries/500/ngr.png&w=14&h=14");
  ufc_flag_url(url, sizeof(url), "ngr", 28);  // a bigger screen's flag
  CHECK_STR(url, "https://a.espncdn.com/combiner/i?img=/i/teamlogos/countries/500/ngr.png&w=28&h=28");
  ufc_flag_url(url, sizeof(url), "");
  CHECK_STR(url, "");

  // Each fighter's country, from the recording: Nigeria, Russia, Ireland, Ukraine
  UfcCard c = card("card_main_r3.json");
  CHECK_STR(c.bout[13].red.country, "ngr");
  CHECK_STR(c.bout[13].blue.country, "rus");
  CHECK_STR(c.bout[12].red.country, "irl");
  CHECK_STR(c.bout[12].blue.country, "ukr");
  CHECK_STR(card("card_walkout.json").bout[1].red.country, "");  // a document with no flags
  char code[4];
  for (const char *bad : {"", "ngr.png", "/500/.png", "/500/a.png", "/500/abcd.png", "/500/NGR.png", "/500/n&r.png",
                          "/500/ngr", "/500/ngr.png?x"}) {
    ufc_country(code, bad);
    CHECK_STR(code, "");
  }
  ufc_country(code, nullptr);
  CHECK_STR(code, "");

  // The cut: from a 51x37 headshot, columns 11 to 38 and rows 0 to 27
  const uint32_t kA = 0x00FF00, kB = 0xFF00FF, kOut = 0x00FFFF;
  Pic face(51, 37);
  face.set(11, 0, kA, 255);     // top left of the cut
  face.set(38, 27, kB, 255);    // bottom right
  face.set(10, 0, kOut, 255);   // just outside, each side
  face.set(39, 0, kOut, 255);
  face.set(20, 28, kOut, 255);
  face.set(20, 5, kOut, 110);   // a faint edge is off, a stronger one on
  face.set(21, 5, kA, 111);
  Frame f(64, 64);
  ufc_pic(f.c, 1, 9, face.pic(), 28, false);
  CHECK_EQ(f.px[9 * 64 + 1], Frame::c565(kA));
  CHECK_EQ(f.px[36 * 64 + 28], Frame::c565(kB));
  CHECK_EQ(f.px[14 * 64 + 11], Frame::c565(kA));
  CHECK_EQ(f.count(kOut), 0);
  CHECK_EQ(f.lit(0, 0, 63, 63), 3);
  // Mirrored for the blue corner
  Frame m(64, 64);
  ufc_pic(m.c, 1, 9, face.pic(), 28, true);
  CHECK_EQ(m.px[9 * 64 + 28], Frame::c565(kA));
  CHECK_EQ(m.px[36 * 64 + 1], Frame::c565(kB));
  CHECK_EQ(m.lit(0, 0, 63, 63), 3);
  // A picture smaller than its spot, and none
  Pic tiny(4, 3);
  tiny.fill(kA);
  Frame t(64, 64);
  ufc_pic(t.c, 0, 0, tiny.pic(), 28, false);
  CHECK_EQ(t.lit(0, 0, 63, 63), 12);
  ufc_pic(t.c, 30, 0, UfcPic{}, 28, false);
  CHECK_EQ(t.lit(0, 0, 63, 63), 12);

  // The boards: a solid picture fills its spot and no more, and no words run
  // into it, in every state a bout goes through
  struct Moment {
    const char *file;
    int bout;
    const char *when;
  };
  const Moment moments[] = {{"card_main_r3.json", 13, nullptr}, {"card_main_r3.json", 12, nullptr},
                            {"card_walkout.json", 1, nullptr},  {"card_break.json", 1, nullptr},
                            {"card_end.json", 1, nullptr},      {"card_pre.json", 12, "SAT 10:00 PM"},
                            {"card_missing_fighter.json", 0, "SAT 10:00 PM"}};
  for (const Moment &at : moments) {
    UfcCard k = card(at.file);
    UfcPageIn in;
    in.card = &k;
    in.bout = at.bout;
    in.when = at.when;
    in.clock_s = 137;
    const std::string name = std::string(at.file, strlen(at.file) - 5) + "-" + std::to_string(at.bout);
    Pic w0(51, 37), w1(51, 37), n0(40, 29), n1(40, 29);
    w0.fill(kA), n0.fill(kA), w1.fill(kB), n1.fill(kB);
    Frame wide(128, 64), narrow(64, 64);
    in.pic[0] = w0.pic(), in.pic[1] = w1.pic();
    ufc_draw(wide.c, in);
    wide.save((name + "-faces-128").c_str());
    CHECK_EQ(wide.count(kA), 28 * 28);
    CHECK_EQ(wide.count(kA, 1, 9, 28, 36), 28 * 28);
    CHECK_EQ(wide.count(kB, 99, 9, 126, 36), 28 * 28);
    in.pic[0] = n0.pic(), in.pic[1] = n1.pic();
    ufc_draw(narrow.c, in);
    narrow.save((name + "-faces-64").c_str());
    const bool next = ufc_between(k, k.bout[at.bout]);
    const int top = next ? 9 : 0;  // under UP NEXT
    CHECK_EQ(narrow.count(kA, 0, top, 21, top + 21), 22 * 22);
    CHECK_EQ(narrow.count(kB, 42, top, 63, top + 21), 22 * 22);

    // The square's 48 pixel faces in its top corners and the strip's 56 at
    // its ends, each whole. Up next has them too, the square's under its UP
    // NEXT line.
    Pic q0(87, 63), q1(87, 63), s0(102, 74), s1(102, 74);
    q0.fill(kA), q1.fill(kB), s0.fill(kA), s1.fill(kB);
    Frame square(128, 128), strip(256, 64);
    in.pic[0] = q0.pic(), in.pic[1] = q1.pic();
    ufc_draw(square.c, in);
    square.save((name + "-faces-square").c_str());
    in.pic[0] = s0.pic(), in.pic[1] = s1.pic();
    ufc_draw(strip.c, in);
    strip.save((name + "-faces-strip").c_str());
    if (next) {
      CHECK_EQ(square.count(kA), 48 * 48);
      CHECK_EQ(square.count(kA, 0, 10, 47, 57), 48 * 48);
      CHECK_EQ(square.count(kB, 80, 10, 127, 57), 48 * 48);
      CHECK(square.count(kUfcGold, 0, 0, 127, 7) > 30);  // UP NEXT
      CHECK(square.count(kUfcRed, 0, 58, 63, 73) > 20);           // the names under the faces
      CHECK(square.count(kUfcBlue, 64, 58, 127, 73) > 20);
      CHECK(square.lit(0, 86, 127, 127) > 80);  // the bout count, LAST and the weight class
      CHECK_EQ(strip.count(kA), 56 * 56);
      CHECK_EQ(strip.count(kA, 0, 0, 55, 55), 56 * 56);
      CHECK_EQ(strip.count(kB, 200, 0, 255, 55), 56 * 56);
      CHECK(strip.count(kUfcRed, 56, 10, 199, 21) > 20);  // the names between the faces
      CHECK(strip.count(kUfcBlue, 56, 32, 199, 43) > 20);
    } else {
      CHECK_EQ(square.count(kA), 48 * 48);
      CHECK_EQ(square.count(kA, 0, 0, 47, 47), 48 * 48);
      CHECK_EQ(square.count(kB, 80, 0, 127, 47), 48 * 48);
      CHECK(square.lit(0, 64, 127, 127) > 150);  // the bottom half has the record, the clock or VS, the weight
      CHECK_EQ(strip.count(kA), 56 * 56);
      CHECK_EQ(strip.count(kA, 0, 0, 55, 55), 56 * 56);
      CHECK_EQ(strip.count(kB, 200, 0, 255, 55), 56 * 56);
      CHECK(strip.lit(128, 0, 199, 63) > 100);  // the right half's name and clock
    }

    // Flags and rows: ESPN's 14x14 flag is solid in columns 2 to 13 of rows 4
    // to 11, with two pale columns (alpha 133 in a 12x12 one) that stay dark
    Pic flag(14, 14);
    for (int y = 4; y < 12; y++)
      for (int x = 0; x < 14; x++)
        flag.set(x, y, x < 2 ? kOut : kA, x < 2 ? 133 : 255);
    in.faces = false;
    in.pic[0] = in.pic[1] = flag.pic();
    Frame rw(128, 64), rn(64, 64);
    draw_both((name + "-rows").c_str(), in, rw, rn);
    // On the square and the strip: ESPN's 28x28 flag, solid in columns 4 to
    // 27 of rows 8 to 23, pale in the first four
    Pic flag28(28, 28);
    for (int y = 8; y < 24; y++)
      for (int x = 0; x < 28; x++)
        flag28.set(x, y, x < 4 ? kOut : kA, x < 4 ? 133 : 255);
    in.pic[0] = in.pic[1] = flag28.pic();
    Frame rq(128, 128), rs(256, 64);
    ufc_draw(rq.c, in);
    rq.save((name + "-rows-square").c_str());
    ufc_draw(rs.c, in);
    rs.save((name + "-rows-strip").c_str());
    for (Frame *r : {&rq, &rs}) {
      CHECK_EQ(r->count(kA), 2 * 24 * 16);
      CHECK_EQ(r->count(kOut), 0);
      if (next) {
        // Up next: each flag in the middle of a face's spot, 48 on the
        // square under UP NEXT (from 10, 20) and 56 on the strip (from 14, 14)
        const bool sq = r->h == 128;
        const int x = sq ? 10 : 14, y = sq ? 20 : 14, right = sq ? 80 + 10 : 200 + 14;
        CHECK_EQ(r->count(kA, x + 4, y + 8, x + 27, y + 23), 24 * 16);
        CHECK_EQ(r->count(kA, right + 4, y + 8, right + 27, y + 23), 24 * 16);
        CHECK(r->count(kUfcRed) > 20);
        CHECK(r->count(kUfcBlue) > 20);
        continue;
      }
      // The rows: the flag from x 3, the rows at y 0 and 29, 28 tall
      CHECK_EQ(r->count(kA, 7, 8, 30, 23), 24 * 16);
      CHECK_EQ(r->count(kA, 7, 37, 30, 52), 24 * 16);
      CHECK_EQ(r->count(kUfcRed, 0, 0, 2, 27), 3 * 28);  // the corner bars
      CHECK_EQ(r->count(kUfcBlue, 0, 29, 2, 56), 3 * 28);
      CHECK(r->lit(33, 1, 143 < r->w ? 143 : r->w - 1, 16) > 30);  // the names in the 8x16 letters
      CHECK(r->lit(33, 30, 143 < r->w ? 143 : r->w - 1, 45) > 20);
      CHECK(r->lit(33, 19, 80, 26) > 10);  // the records
    }
    if (!next) {
      // The square's state, clock, place and weight under the rows, the
      // strip's right of them
      CHECK(rq.lit(0, 58, 127, 127) > 150);
      CHECK_EQ(rq.lit(33, 0, 127, 0), 0);
      CHECK(rs.lit(146, 0, 255, 63) > 150);
      CHECK_EQ(rs.lit(0, 58, 145, 63), 0);  // nothing under the strip's rows
    }
    if (next) {
      // Up next has no flags at 128x64 and 64x64: the names and records stand alone
      CHECK_EQ(rw.count(kA) + rn.count(kA), 0);
      CHECK(rn.count(kUfcSoft, 32, 19, 63, 35) > 20);
      continue;
    }
    for (Frame *r : {&rw, &rn}) {
      CHECK_EQ(r->count(kA), 2 * 12 * 8);
      CHECK_EQ(r->count(kOut), 0);
      CHECK_EQ(r->count(kA, 4, 4, 15, 11), 12 * 8);
      CHECK_EQ(r->count(kA, 4, 19, 15, 26), 12 * 8);
      CHECK_EQ(r->count(kUfcRed), 2 * 13);   // the corner bars
      CHECK_EQ(r->count(kUfcBlue), 2 * 13);
      CHECK(r->lit(18, 1, 63, 13) > 20);     // the names
      CHECK(r->lit(18, 16, 63, 28) > 10);
      CHECK(r->lit(0, 32, r->w - 1, 55) > 30);
      CHECK(r->lit(0, 56, r->w - 1, 63) > 30);  // the weight class
    }
  }
  // The clock on the rows board is the time given
  UfcPageIn in;
  in.card = &c;
  in.bout = 13;
  in.faces = false;
  in.clock_s = 137;
  Frame a(128, 64), an(64, 64), b(128, 64), bn(64, 64);
  draw_both("rows-live", in, a, an);
  in.clock_s = 136;
  draw_both("rows-later", in, b, bn);
  CHECK(a.px != b.px);
  CHECK(an.px != bn.px);
}

// Between bouts: the next one's board, its place in the night and the last
// result. Winners and rounds as in the fixtures (README.md).
static void test_between() {
  char t[48];
  // Bout 1 over, bout 2 about to walk out, then walking
  UfcCard p = card("card_prefight.json");
  CHECK(ufc_between(p, p.bout[1]));
  CHECK_EQ(ufc_last_final(p, 1), 0);
  espn::detail::ufc_next_text(t, sizeof(t), p, 1);
  CHECK_STR(t, "BOUT 2/14");
  espn::detail::ufc_last_text(t, sizeof(t), p, 1, 19);
  CHECK_STR(t, "DANIYALBEKOV R3");
  espn::detail::ufc_last_text(t, sizeof(t), p, 1, 12);
  CHECK_STR(t, "DANIYALBE R3");
  UfcCard w = card("card_walkout.json");
  espn::detail::ufc_next_text(t, sizeof(t), w, 1);
  CHECK_STR(t, "WALKOUTS");
  w.bout[1].state = UfcState::INTRO;
  espn::detail::ufc_next_text(t, sizeof(t), w, 1);
  CHECK_STR(t, "INTROS");

  // Not between bouts: one on, one over, and a card that hasn't begun
  UfcCard m = card("card_main_r3.json");
  CHECK(!ufc_between(m, m.bout[13]));
  CHECK(!ufc_between(m, m.bout[12]));
  UfcCard pre = card("card_pre.json");
  CHECK(!ufc_between(pre, pre.bout[0]));
  CHECK_EQ(ufc_last_final(pre, 12), -1);

  // Nor the main event, followed while the prelims are on: the bout board,
  // with no gold UP NEXT along the top. It is up next once the rest are over.
  UfcCard far = p;
  CHECK(!ufc_between(far, far.bout[13]));
  CHECK(!ufc_between(far, far.bout[2]));
  UfcPageIn later;
  later.card = &far;
  later.bout = 13;
  Frame lw(128, 64), ln(64, 64);
  for (bool faces : {true, false}) {
    later.faces = faces;
    draw_both(faces ? "later-faces" : "later-flags", later, lw, ln);
    CHECK_EQ(lw.count(kUfcGold, 0, 0, 127, 7), 0);
    CHECK_EQ(ln.count(kUfcGold, 0, 0, 63, 7), 0);
  }
  for (int i = 0; i < 13; i++)
    far.bout[i].state = UfcState::FINAL;
  CHECK(ufc_between(far, far.bout[13]));
  draw_both("later-next", later, lw, ln);
  CHECK(lw.count(kUfcGold, 0, 0, 127, 7) > 60);
  CHECK(ln.count(kUfcGold, 0, 0, 63, 7) > 20);

  // The first bout of the night walks out: no result yet
  pre.bout[0].state = UfcState::WALKOUT;
  CHECK(ufc_between(pre, pre.bout[0]));
  espn::detail::ufc_last_text(t, sizeof(t), pre, 0, 12);
  CHECK_STR(t, "");
  // Final with no winner named yet, then with no round
  UfcCard q = p;
  q.bout[0].red.winner = false;
  espn::detail::ufc_last_text(t, sizeof(t), q, 1, 12);
  CHECK_STR(t, "");
  q = p;
  q.bout[0].round = 0;
  espn::detail::ufc_last_text(t, sizeof(t), q, 1, 12);
  CHECK_STR(t, "DANIYALBEKOV");

  // Bout 4 is cancelled: 13 bouts, and bout 5 is the fourth fought
  UfcCard x = card("card_canceled.json");
  unsigned nth = 0, of = 0;
  ufc_count(x, 4, &nth, &of);
  CHECK_EQ(nth, 4u);
  CHECK_EQ(of, 13u);
  // Two bouts left off a long card's front still count
  x = p;
  x.dropped = 2;
  ufc_count(x, 1, &nth, &of);
  CHECK_EQ(nth, 4u);
  CHECK_EQ(of, 16u);

  // The main event walks out after the co-main (12/5, 3:03 PM Central)
  m.bout[13].state = UfcState::WALKOUT;
  m.bout[13].round = 0;
  UfcPageIn in;
  in.card = &m;
  in.bout = 13;
  in.faces = false;  // no picture of one of them; with faces further down
  Frame wide(128, 64), narrow(64, 64);
  draw_both("next-main", in, wide, narrow);
  CHECK(wide.count(kUfcGold, 0, 0, 127, 7) > 60);  // UP NEXT: MAIN EVENT
  CHECK(wide.count(kUfcRed, 28, 11, 99, 22) > 40);
  CHECK(wide.count(kUfcBlue, 28, 30, 99, 41) > 40);
  CHECK(wide.count(kUfcGrey, 0, 56, 127, 63) > 60);  // LAST: MACHADO GARRY's
  espn::detail::ufc_last_text(t, sizeof(t), m, 13, 19);
  CHECK_STR(t, "GARRY R4");
  CHECK(narrow.count(kUfcRed, 0, 19, 63, 26) > 20);
  CHECK(narrow.count(kUfcBlue, 0, 28, 63, 35) > 20);
  CHECK(narrow.count(kUfcGrey, 0, 56, 63, 63) > 20);
  // A title fight says so in gold: "UP NEXT: TITLE FIGHT", and its own line at 64x64
  CHECK_STR(espn::detail::ufc_next_place(in), "MAIN EVENT");
  CHECK_EQ(narrow.count(kUfcGold, 0, 9, 63, 16), 0);
  UfcBoutInfo title;
  title.bout = m.bout[13].id;
  title.title = true;
  title.match = 1;
  in.info = &title;
  CHECK_STR(espn::detail::ufc_next_place(in), "TITLE FIGHT");
  draw_both("next-title", in, wide, narrow);
  CHECK(narrow.count(kUfcGold, 0, 9, 63, 16) > 30);
  in.info = nullptr;
  in.card = &p;
  in.bout = 1;
  draw_both("next-prefight", in, wide, narrow);
  in.card = &pre;
  in.bout = 0;
  draw_both("next-first", in, wide, narrow);

  // Every bout of the night as the next one, after each way a bout ends:
  // each line fits
  const char *const ways[] = {"ko", "sub", "unanimous", "split", "draw", "no_contest", "majority", "dq", "doctor"};
  for (int i = 1; i < m.n; i++) {
    for (const char *way : ways) {
      const UfcResult r = result(way, m.bout[ufc_last_final(m, i)].id);
      espn::detail::ufc_last_text(t, sizeof(t), m, i, 19, &r);
      CHECK(t[0] != '\0' && ufc_text_w("LAST: ", UfcFont::F8) + ufc_text_w(t, UfcFont::F8) <= 128);
      espn::detail::ufc_last_text(t, sizeof(t), m, i, 12, &r);
      CHECK(t[0] != '\0' && ufc_text_w(t, UfcFont::F8) <= 64);
    }
  }
  // ... and the place on the card over it at 64x64, whole: CO-MAIN EVENT's
  // T would lose its last column, EARLY PRELIMS ends on a blank one
  UfcBoutInfo where;
  in.card = &m;
  in.bout = 12;
  in.info = &where;
  for (int match : {1, 2, 3}) {
    for (const char *seg : {"MAIN CARD", "PRELIMS", "EARLY PRELIMS"}) {
      where.match = match;
      snprintf(where.segment, sizeof(where.segment), "%s", seg);
      const char *place = espn::detail::ufc_next_place(in, true);
      Frame room(80, 8);
      ufc_text_c(room.c, 32, 0, place, kUfcGrey, UfcFont::F8);
      CHECK(room.count(kUfcGrey) > 0);
      CHECK_EQ(room.count(kUfcGrey, 64, 0, 79, 7), 0);
    }
  }
  CHECK_STR(espn::detail::ufc_next_place(in, true), "EARLY PRELIMS");
  where.match = 2;
  CHECK_STR(espn::detail::ufc_next_place(in, true), "CO-MAIN");
  CHECK_STR(espn::detail::ufc_next_place(in), "CO-MAIN EVENT");
  in.info = nullptr;
  // The longest names and records clear each other at 128x64: CUTELABA's
  // 20-13-1 beside a 12 letter name
  m.bout[13].blue = m.bout[8].blue;
  snprintf(m.bout[13].blue.name, sizeof(m.bout[13].blue.name), "DANIYALBEKOV");
  in.card = &m;
  in.bout = 13;
  draw_both("next-long", in, wide, narrow);
  CHECK_EQ(wide.count(kUfcBlue, 0, 46, 127, 63), 0);
  // ... and its record clears the state line's widest text, "BOUT 14/14"
  CHECK_EQ(ufc_text_w(m.bout[13].blue.record, UfcFont::F8), 35);
  m.bout[13].state = UfcState::PRE_FIGHT;
  draw_both("next-long-count", in, wide, narrow);
  CHECK_EQ(wide.lit(90, 46, 92, 53), 0);

  // With faces, the same 12 letter name is drawn over the face's edge, not
  // under it: 72 wide, it starts in column 28, the red face's last
  const uint32_t kA = 0x00FF00, kB = 0xFF00FF;
  Pic w0(51, 37), w1(51, 37), n0(40, 29), n1(40, 29);
  w0.fill(kA), n0.fill(kA), w1.fill(kB), n1.fill(kB);
  in.faces = true;
  in.pic[0] = w0.pic(), in.pic[1] = w1.pic();
  Frame fw(128, 64), fn(64, 64);
  ufc_draw(fw.c, in);
  fw.save("next-long-faces-128");
  CHECK_EQ(fw.count(kUfcBlue), wide.count(kUfcBlue));
  CHECK_EQ(fw.count(kA, 1, 9, 27, 36), 27 * 28);
  CHECK_EQ(fw.count(kB, 100, 9, 126, 36), 27 * 28);
  // One panel: the names on their own lines under the faces, the count under
  // them, and a title fight in gold on top
  in.pic[0] = n0.pic(), in.pic[1] = n1.pic();
  ufc_draw(fn.c, in);
  fn.save("next-long-faces-64");
  CHECK_EQ(fn.count(kA, 0, 9, 21, 30), 22 * 22);
  CHECK_EQ(fn.count(kB, 42, 9, 63, 30), 22 * 22);
  CHECK(fn.count(kUfcRed, 0, 33, 63, 40) > 20);
  CHECK(fn.count(kUfcBlue, 0, 41, 63, 48) > 20);
  CHECK(fn.count(kUfcSoft, 0, 54, 63, 61) > 20);
  const int plain = fn.count(kUfcGold, 0, 0, 63, 7);
  in.info = &title;
  ufc_draw(fn.c, in);
  CHECK(fn.count(kUfcGold, 0, 0, 63, 7) > plain);  // NEXT: TITLE, not UP NEXT
  CHECK_EQ(fn.count(kA, 0, 9, 21, 30), 22 * 22);
}

// ufc_view: a part of a bigger canvas that a scene draws in as its own. What
// it draws lands in the canvas at the canvas's stride, and nowhere else.
static void test_view() {
  Frame t(256, 64);
  UfcCanvas v = ufc_view(t.c, 56, 0, 144, 64);
  CHECK_EQ(v.w, 144);
  CHECK_EQ(v.h, 64);
  CHECK_EQ(v.stride, 256);
  ufc_fill(v, 0, 0, 143, 63, kUfcGold);
  CHECK_EQ(t.count(kUfcGold, 56, 0, 199, 63), 144 * 64);
  CHECK_EQ(t.count(kUfcGold), 144 * 64);
  // A view of a view: x 64 to 73, rows 4 and 5 of the canvas
  UfcCanvas in = ufc_view(v, 8, 4, 10, 2);
  ufc_fill(in, 0, 0, 9, 1, kUfcRed);
  CHECK_EQ(t.count(kUfcRed, 64, 4, 73, 5), 20);
  CHECK_EQ(t.count(kUfcRed), 20);
  Frame q(128, 128);
  UfcCanvas u = ufc_view(q.c, 0, 56, 128, 64);
  ufc_fill(u, 0, 0, 127, 63, kUfcGold);
  CHECK_EQ(q.count(kUfcGold, 0, 56, 127, 119), 128 * 64);
  CHECK_EQ(q.count(kUfcGold), 128 * 64);
}

// The side column at 192x64 (ufc_column.h). The 12/5 card's bouts are numbered
// from 0 in the order fought, its winners and rounds read from the recording.
static std::string picked(const UfcCard &c, int at) {
  int out[kUfcColumnBouts];
  std::string s;
  for (int i = 0, n = ufc_column_pick(c, at, out); i < n; i++)
    s += (i ? "," : "") + std::to_string(out[i]);
  return s;
}

// What the text helpers draw for a word at a place, to compare a frame with
static bool says(const Frame &f, int x, int y, const char *s, uint32_t rgb) {
  Frame want(f.w, f.h);
  ufc_text(want.c, x, y, s, rgb, UfcFont::F8);
  const int w = ufc_text_w(s, UfcFont::F8);
  for (int r = y; r < y + 8; r++)
    for (int k = x; k < x + w && k < f.w; k++)
      if (f.px[(size_t) r * f.w + k] != want.px[(size_t) r * f.w + k])
        return false;
  return true;
}

static void test_column() {
  Frame at192(192, 64), at128(128, 64), at256(256, 64), square(128, 128), one(64, 64);
  CHECK(ufc_side_column(at192.c));
  CHECK(!ufc_side_column(at128.c));
  CHECK(!ufc_side_column(at256.c));
  CHECK(!ufc_side_column(square.c));
  CHECK(!ufc_side_column(one.c));

  UfcCard c = card("card_main_r3.json");
  CHECK_STR(picked(c, 5), "4,6,7");
  CHECK_STR(picked(c, 0), "1,2,3");
  CHECK_STR(picked(c, 1), "0,2,3");
  CHECK_STR(picked(c, 12), "10,11,13");
  CHECK_STR(picked(c, 13), "10,11,12");
  // Bout 3 is canceled on this one
  UfcCard x = card("card_canceled.json");
  CHECK_STR(picked(x, 2), "1,4,5");
  CHECK_STR(picked(x, 4), "2,5,6");
  UfcCard few = c;
  few.n = 1;
  CHECK_STR(picked(few, 0), "");
  few.n = 2;
  CHECK_STR(picked(few, 0), "1");
  CHECK_STR(picked(few, 1), "0");
  few.n = 0;
  CHECK_STR(picked(few, 0), "");

  // The main event on the board: bouts 10, 11 and 12 beside it. CHOKHELI
  // (red) in 3, RILEY (red) in 3, MACHADO GARRY (red) in 4. A name starts at
  // x 3 and the round's two letters end at the column's right edge, x 63.
  const UfcMethods none;
  Frame col(64, 64);
  ufc_column_draw(col.c, c, 13, none);
  CHECK_EQ(col.count(kUfcOff, 0, 0, 0, 63), 64);
  CHECK(says(col, 3, 2, "CHOKHELI", kUfcWhite));
  CHECK(says(col, 54, 2, "R3", kUfcWhite));
  CHECK(says(col, 3, 11, "DULATOV", kUfcGrey));
  CHECK(says(col, 3, 23, "RILEY", kUfcWhite));
  CHECK(says(col, 3, 32, "SANTOS", kUfcGrey));
  CHECK(says(col, 3, 44, "GARRY", kUfcWhite));  // 13 letters, so the last word
  CHECK(says(col, 54, 44, "R4", kUfcWhite));
  CHECK(says(col, 3, 53, "AMOSOV", kUfcGrey));

  // A blue corner winner has the round on its own line: PARK over TULIO
  ufc_column_draw(col.c, c, 0, none);
  CHECK(says(col, 3, 2, "TULIO", kUfcGrey));
  CHECK(says(col, 3, 11, "PARK", kUfcWhite));
  CHECK(says(col, 54, 11, "R3", kUfcWhite));
  CHECK_EQ(col.lit(48, 2, 63, 9), 0);

  // A long winner's name stops short of the round: 9 letters are 45 px, so
  // it ends by x 47 and the round starts at x 54. The loser's has the line.
  UfcCard k = c;
  snprintf(k.bout[10].red.name, sizeof(k.bout[10].red.name), "DVALISHVILI");
  snprintf(k.bout[10].blue.name, sizeof(k.bout[10].blue.name), "DVALISHVILI");
  ufc_column_draw(col.c, k, 13, none);
  CHECK(says(col, 3, 2, "DVALISHVI", kUfcWhite));
  CHECK_EQ(col.lit(48, 2, 53, 9), 0);
  CHECK(says(col, 54, 2, "R3", kUfcWhite));
  CHECK(says(col, 3, 11, "DVALISHVILI", kUfcGrey));

  // A draw and a no contest: both names grey, and the word in white. The
  // scoreboard still names a winner for the no contest (bout 11).
  UfcMethods m;
  k.bout[10].red.winner = k.bout[10].blue.winner = false;
  m.take(result("draw", k.bout[10].id));
  m.take(result("no_contest", k.bout[11].id));
  ufc_column_draw(col.c, k, 13, m);
  CHECK(says(col, 3, 2, "DVALISH", kUfcGrey));  // 7 letters end by x 37
  CHECK_EQ(col.lit(38, 2, 43, 9), 0);
  CHECK(says(col, 44, 2, "DRAW", kUfcWhite));
  CHECK(says(col, 3, 11, "DVALISHVILI", kUfcGrey));
  CHECK(says(col, 3, 23, "RILEY", kUfcGrey));
  CHECK(says(col, 54, 23, "NC", kUfcWhite));
  CHECK(says(col, 3, 32, "SANTOS", kUfcGrey));
  // Over with no winner named and no result read: the round, nobody lit
  ufc_column_draw(col.c, k, 13, none);
  CHECK(says(col, 3, 2, "DVALISHVI", kUfcGrey));
  CHECK(says(col, 54, 2, "R3", kUfcWhite));
  CHECK(says(col, 3, 23, "RILEY", kUfcWhite));

  // Bouts to come in their corners' colours, with no word. A bout on while
  // the board has another (a followed fighter's) has its round in gold.
  UfcCard p = card("card_prefight.json");
  ufc_column_draw(col.c, p, 1, none);
  CHECK(says(col, 3, 2, "DANIYALBE", kUfcWhite));
  CHECK(says(col, 3, 11, "BRYCZEK", kUfcGrey));
  CHECK(says(col, 3, 23, "ANDRUSCA", kUfcRed));
  CHECK(says(col, 3, 32, "OSMANLI", kUfcBlue));
  CHECK_EQ(col.count(kUfcWhite, 0, 21, 63, 63), 0);
  ufc_column_draw(col.c, x, 2, none);
  CHECK(says(col, 3, 2, "TULIO", kUfcRed));
  CHECK(says(col, 54, 2, "R1", kUfcGold));
  // Nobody named yet
  p.bout[2].red = p.bout[2].blue = UfcFighter{};
  ufc_column_draw(col.c, p, 1, none);
  CHECK(says(col, 3, 23, "TBA", kUfcRed));
  CHECK(says(col, 3, 32, "TBA", kUfcBlue));

  // Beside the board: the left 128 are the 128x64 board, pixel for pixel
  UfcPageIn in;
  in.card = &k;
  in.bout = 13;
  in.clock_s = 137;
  ufc_draw(at128.c, in);
  UfcCanvas left = ufc_view(at192.c, 0, 0, 128, 64), side = ufc_view(at192.c, 128, 0, 64, 64);
  ufc_column_draw(side, k, 13, m);
  ufc_draw(left, in);
  at192.save("column-192");
  int differ = 0;
  for (int y = 0; y < 64; y++)
    for (int px = 0; px < 128; px++)
      differ += at192.px[(size_t) y * 192 + px] != at128.px[(size_t) y * 128 + px];
  CHECK_EQ(differ, 0);
  CHECK(says(at192, 172, 2, "DRAW", kUfcWhite));

  // The results kept: a corrected one replaces the first, an unread one
  // changes nothing, and the oldest goes when a card has filled the list
  UfcMethods keep;
  UfcResult r;
  r.bout = 5, r.method = UfcMethod::KO;
  keep.take(r);
  r.method = UfcMethod::NO_CONTEST;
  keep.take(r);
  CHECK(keep.of(5) == UfcMethod::NO_CONTEST);
  r.method = UfcMethod::NONE;
  keep.take(r);
  CHECK(keep.of(5) == UfcMethod::NO_CONTEST);
  CHECK(keep.of(6) == UfcMethod::NONE);
  CHECK(keep.of(0) == UfcMethod::NONE);
  r.method = UfcMethod::DRAW;
  for (uint32_t id = 100; id < 100 + kUfcBouts; id++) {
    r.bout = id;
    keep.take(r);
  }
  CHECK(keep.of(5) == UfcMethod::NONE);
  CHECK(keep.of(100) == UfcMethod::DRAW);
  CHECK(keep.of(100 + kUfcBouts - 1) == UfcMethod::DRAW);
}

// The page's messages (GamedayComponent::ufc_draw) drawn whole at every
// shape: each frame differs from the same message without its last word,
// so the last line made it onto the panel. At 64 wide a line holds 12
// letters, so the stopped-reads message wraps to four: "No fight", "data
// right", "now, trying", "again" (worked out by hand). The strip holds 51
// letters a line, so each message is one line there.
static void test_messages() {
  const char *msgs[] = {"No fight data right now, trying again", "Loading the fight card",
                        "The bouts aren't listed yet", "No fight card listed right now",
                        "No fighter you follow on this card", "Fight cards is off in UFC settings"};
  const int shapes[][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
  for (const char *m : msgs) {
    const std::string full = m;
    const std::string cut = full.substr(0, full.rfind(' '));
    for (const auto &sh : shapes) {
      UfcPageIn a, b;
      a.msg_title = b.msg_title = "UFC";
      a.msg_sub = full.c_str();
      b.msg_sub = cut.c_str();
      Frame fa(sh[0], sh[1]), fb(sh[0], sh[1]);
      ufc_draw(fa.c, a);
      ufc_draw(fb.c, b);
      if (fa.px == fb.px)
        printf("FAIL: \"%s\" at %dx%d draws the same as without its last word\n", m, sh[0], sh[1]);
      CHECK(fa.px != fb.px);
    }
  }
  // On the strip each message is one line in the 5x8 letters, centred on
  // x 128: L letters start at 128 - 5L/2, so the last letter's cell is the
  // 5 columns before 128 + 5L/2 (the 37-letter stopped-reads message ends
  // at x 220, where a 31-letter line would end at x 205)
  for (const char *m : msgs) {
    UfcPageIn a;
    a.msg_title = "UFC";
    a.msg_sub = m;
    Frame fs(256, 64);
    ufc_draw(fs.c, a);
    const int n = (int) strlen(m), end = 128 - 5 * n / 2 + 5 * n;
    if (fs.count(kUfcSoft, end - 5, 36, end - 1, 43) == 0)
      printf("FAIL: \"%s\" on the strip has no last letter at x %d\n", m, end - 5);
    CHECK(fs.count(kUfcSoft, end - 5, 36, end - 1, 43) > 0);
    CHECK_EQ(fs.count(kUfcSoft, 0, 45, 255, 63), 0);  // one line only
  }
  // The four-line message at 64x64: the title lifts by the 7 rows the last
  // line would hang over (14 + 22 + 3 * 9 + 8 = 71 rows), so the lines sit
  // at 29, 38, 47 and 56 and "again" ends on the bottom row.
  UfcPageIn stop;
  stop.msg_title = "UFC";
  stop.msg_sub = msgs[0];
  Frame sn(64, 64), sw(128, 64);
  draw_both("stopped", stop, sw, sn);
  CHECK_EQ(sn.count(kUfcGold, 0, 0, 63, 6), 0);
  CHECK(sn.count(kUfcGold, 0, 7, 63, 22) > 30);
  CHECK(sn.count(kUfcSoft, 0, 56, 63, 63) > 10);  // "again"
  CHECK_EQ(sn.count(kUfcSoft, 0, 0, 63, 28), 0);
  // Two lines at 128 wide ("No fight data right now," and "trying again")
  // and three at 64 keep the title where it was, at 14
  CHECK_EQ(sw.count(kUfcGold, 0, 0, 127, 13), 0);
  CHECK(sw.count(kUfcSoft, 0, 45, 127, 52) > 10);
  CHECK_EQ(sw.count(kUfcSoft, 0, 54, 127, 63), 0);
  UfcPageIn three;
  three.msg_title = "UFC";
  three.msg_sub = msgs[3];
  Frame tn(64, 64), tw(128, 64);
  draw_both("none-listed", three, tw, tn);
  CHECK_EQ(tn.count(kUfcGold, 0, 0, 63, 13), 0);
  CHECK(tn.count(kUfcSoft, 0, 54, 63, 61) > 10);  // "right now"
  // A message too long for any panel stops at the bottom row
  UfcPageIn huge;
  huge.msg_sub = "one two three four five six seven eight nine ten eleven twelve thirteen fourteen";
  Frame hn(64, 64);
  ufc_draw(hn.c, huge);
  CHECK(hn.count(kUfcGold) > 30);
  CHECK(hn.count(kUfcSoft) > 30);
}

// The bout details read's wait after a refusal (UfcInfoWait). Expected waits
// worked out by hand from poll_timing.h: a refusal's first wait is the upper
// half of 5 minutes (rnd 0 gives 150 s), the second the upper half of 10
// (300 s), and a longer Retry-After stands.
static void test_info_wait() {
  const uint32_t t = 1000000;
  // Before the fix the details were asked for again on the next scoreboard
  // read, 20 s on while a bout is live (kUfcLiveMs) and 30 s between bouts
  UfcInfoWait w;
  CHECK(!w.waiting(t));
  CHECK(w.result(t, false, 429, 0, 0));
  CHECK(w.waiting(t + kUfcLiveMs));
  CHECK(w.waiting(t + kUfcCardMs));
  CHECK(w.waiting(t + 149999));
  CHECK(!w.waiting(t + 150000));
  CHECK_EQ(w.backoff_ms, 150000u);
  CHECK_EQ((int) w.b.streak, 1);
  // Refused again once the wait is over: twice as long
  CHECK(w.result(t + 150000, false, 403, 0, 0));
  CHECK(w.waiting(t + 150000 + 299999));
  CHECK(!w.waiting(t + 150000 + 300000));
  CHECK_EQ((int) w.b.streak, 2);
  // A details read that worked ends the wait and the run
  CHECK(!w.result(t + 500000, true, 0, 0, 0));
  CHECK(!w.waiting(t + 500001));
  CHECK_EQ((int) w.b.streak, 0);
  CHECK(!w.b.throttled);
  // No answer, a server error or a document that didn't parse: no wait, the
  // next scoreboard read asks again
  UfcInfoWait n;
  CHECK(!n.result(t, false, 0, 0, 0));
  CHECK(!n.result(t, false, 500, 0, 0));
  CHECK(!n.result(t, false, 404, 0, 0));
  CHECK(!n.waiting(t + 1));
  CHECK_EQ(n.ms, 0u);
  // Retry-After of 15 minutes, longer than the backoff: it stands
  UfcInfoWait r;
  CHECK(r.result(t, false, 429, 900000, 0));
  CHECK_EQ(r.backoff_ms, 900000u);
  CHECK(r.waiting(t + 899999));
  // The top of the random spread: the whole 5 minutes
  UfcInfoWait top;
  top.result(t, false, 429, 0, 150000);
  CHECK_EQ(top.backoff_ms, 300000u);
  // Across millis() wrapping, and a refusal at millis() 0 still counts
  UfcInfoWait wrap;
  wrap.result(0xFFFFF000u, false, 429, 0, 0);
  CHECK(wrap.waiting(0x00001000u));
  CHECK(!wrap.waiting(0xFFFFF000u + 150000u));
  UfcInfoWait zero;
  zero.result(0, false, 429, 0, 0);
  CHECK_EQ(zero.ms, 1u);
  CHECK(zero.waiting(100));
}

// How soon the next scoreboard read comes after a bout's or fighter's
// document missed (ufc_read_every). Before the fix a fight day card more than
// an hour out read again only on its half-hour read (kUfcIdleMs), so one
// missed fighter's document kept the tale of the tape off that long.
static void test_read_every() {
  UfcCard pre = card("card_pre.json");
  const int main_ev = ufc_pick(pre, 0, kWhole);
  CHECK_EQ(main_ev, 12);
  // 5 hours before the first bout: fight day, so the tape is read, and the
  // card still reads every half hour
  const int64_t out5 = kPrelims335 - 5 * 3600;
  CHECK(ufc_before(pre, main_ev, out5));
  CHECK(ufc_fight_day(pre.bout[main_ev].start, out5));
  CHECK_EQ(ufc_every(pre, out5), kUfcIdleMs);
  CHECK_EQ(ufc_read_every(pre, out5, false, false, false), kUfcIdleMs);
  // A fighter's document missed: in 3 minutes, never under a minute
  CHECK_EQ(ufc_read_every(pre, out5, false, true, false), kUfcMissMs);
  CHECK_EQ(kUfcMissMs, 180000u);
  CHECK(kUfcMissMs > 60000u);
  // ESPN refused it (429): the card reads go on as before while the wait
  // runs, then the next read comes once the wait is over
  const uint32_t t = 5000000;
  UfcInfoWait w;
  CHECK(w.result(t, false, 429, 0, 58000));  // 150 s + 58 s, the 208 s logged on 12/9
  CHECK_EQ(w.backoff_ms, 208000u);
  CHECK_EQ(ufc_read_every(pre, out5, false, true, w.waiting(t + 60000)), kUfcIdleMs);
  CHECK(!w.waiting(t + 208000));
  const uint32_t every = ufc_read_every(pre, out5, false, true, w.waiting(t + 208000));
  CHECK_EQ(every, kUfcMissMs);
  CHECK(208000u >= every);  // due as the wait ends, 208 s after the refused read
  // Read again and the documents came: back to every half hour
  CHECK(!w.result(t + 208000, true, 0, 0, 0));
  CHECK_EQ(ufc_read_every(pre, out5, false, false, w.waiting(t + 208001)), kUfcIdleMs);
  // In the hour before, a missed read is already asked for again each minute
  CHECK_EQ(ufc_read_every(pre, kPrelims335 - 30 * 60, false, true, false), kUfcNearMs);
  // While a bout is on, every 20 s whatever missed
  UfcCard c = card("card_main_r3.json");
  CHECK_EQ(ufc_read_every(c, 1796520480, false, true, false), kUfcLiveMs);
  CHECK_EQ(ufc_read_every(c, 1796520480, true, true, true), kUfcLiveMs);
  // A finished card reads every 10 minutes; a held bout's result every 30 s,
  // and a missed result in 3 minutes
  UfcCard d = card("card_done.json");
  CHECK_EQ(ufc_read_every(d, kFightNight + 86400, false, false, false), kUfcDoneMs);
  CHECK_EQ(ufc_read_every(d, kFightNight + 86400, true, false, false), kUfcCardMs);
  CHECK_EQ(ufc_read_every(d, kFightNight + 86400, false, true, false), kUfcMissMs);
  CHECK_EQ(ufc_read_every(d, kFightNight + 86400, true, true, false), kUfcCardMs);
  // No card yet: every half hour, or in 3 minutes after a miss
  UfcCard none;
  CHECK_EQ(ufc_read_every(none, out5, false, false, false), kUfcIdleMs);
  CHECK_EQ(ufc_read_every(none, out5, false, true, false), kUfcMissMs);
}

int main(int argc, char **argv) {
  if (argc == 3 && strcmp(argv[1], "--frames") == 0)
    g_frames = argv[2];
  test_messages();
  test_view();
  test_column();
  test_info_wait();
  test_read_every();
  test_words();
  test_cards();
  test_follow();
  test_chip_shows_the_bout_on();
  test_follow_settings();
  test_failures();
  test_bouts();
  test_clock();
  test_clock_repeats();
  test_rounds_said_over();
  test_frames();
  test_tape();
  test_tape_for();
  test_when();
  test_week_frames();
  test_results();
  test_finish_time();
  test_splash_due();
  test_splash_waits();
  test_splash_frames();
  test_moments();
  test_pictures();
  test_between();
  printf("test_ufc: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
