// Host tests for PFL on the UFC page (components/gameday/fight_night.h): its
// documents recorded at PFL Lyon (12/19/2026) through the UFC's readers, its
// Fight cards setting, a round whose clock ESPN left standing, the board
// without a weight class, and which of two cards has the page on one night.
// Empty while the league is off (league_switches.h).
//   ./build/test_pfl --frames DIR    also writes the frames as PPM pictures
//
// Expected values come from the recordings read with Python's json module
// (fixtures/pfl/README.md), and the turns from the rule as the owner is told it.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "fight_night.h"

#if LEAGUE_PFL()

#include "set_request.h"
#include "settings_doc.h"
#include "ufc_page.h"

using namespace espn;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    checks++;                                                \
    if (!(cond)) {                                           \
      failures++;                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                        \
  } while (0)

#define CHECK_STR(a, b)                                                                                   \
  do {                                                                                                    \
    checks++;                                                                                             \
    const std::string va = (a), vb = (b);                                                                 \
    if (va != vb) {                                                                                       \
      failures++;                                                                                         \
      printf("FAIL %s:%d: %s: '%s' != '%s'\n", __FILE__, __LINE__, #a, va.c_str(), vb.c_str());           \
    }                                                                                                     \
  } while (0)

static std::string slurp(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static UfcCard card(const char *file, bool pfl) {
  std::string doc = slurp(std::string("fixtures/") + file);
  UfcCard c;
  CHECK(parse_ufc_card(doc, c));
  c.pfl = pfl;
  return c;
}

static UfcFollow follow(UfcCards ufc, UfcCards pfl, const char *fighters = "") {
  UfcFollow f{};
  f.cards = (uint8_t) ufc;
  pfl_cards_set(f, (uint8_t) pfl);
  CHECK(ufc_fighters_from(fighters, f));
  return f;
}

static void test_urls() {
  char url[160];
  ufc_url(url, sizeof(url), 0, 0);
  ufc_url_pfl(url);
  CHECK(strstr(url, "mma/pfl/scoreboard") != nullptr);
  ufc_url(url, sizeof(url), 600061422, 401914116);
  ufc_url_pfl(url);
  CHECK(strstr(url, "mma/leagues/pfl/events/600061422/competitions/401914116") != nullptr);
  ufc_result_url(url, sizeof(url), 600061422, 401914116);
  ufc_url_pfl(url);
  CHECK(strstr(url, "mma/leagues/pfl/events/600061422/competitions/401914116/status") != nullptr);
  CHECK(strstr(url, "ufc") == nullptr);
}

static void test_card() {
  const UfcCard c = card("pfl/card_no_weight.json", true);
  CHECK(c.event == 600061422 && c.n == 14 && c.dropped == 0);
  CHECK_STR(c.name, "PFL LYON: LAPILUS VS. MCKEE");
  const int i = ufc_find(c, 401935637);
  CHECK(i == 5);
  const UfcBout &b = c.bout[i];
  CHECK(b.state == UfcState::LIVE && b.round == 1 && b.rounds == 3 && b.clock_s == 180);
  CHECK_STR(b.weight, "");
  // ESPN listed Pereira first; the corners go by its order
  CHECK_STR(b.red.name, "PARTIDA");
  CHECK_STR(b.blue.name, "PEREIRA");
  CHECK_STR(b.red.record, "11-0");
  CHECK_STR(b.blue.country, "uru");
  CHECK(b.play[0] == 0);
  // The main event is five rounds, and the 20:00Z bouts are the main card
  CHECK(ufc_main(c) == 13 && c.bout[13].rounds == 5);
  const UfcFollow f = follow(UfcCards::ALL, UfcCards::MAIN_CARD);
  for (int k = 0; k < 14; k++)
    CHECK(ufc_follows(c, k, f) == (k >= 9));
  CHECK(card("pfl/card_walkout.json", true).bout[8].state == UfcState::WALKOUT);
  const UfcCard done = card("pfl/card_done.json", true);
  for (int k = 0; k < done.n; k++)
    CHECK(done.bout[k].state == UfcState::FINAL && done.bout[k].red.winner != done.bout[k].blue.winner);
}

// Bout 9's knockout became "TKO - Injury", which has no description
static void test_result() {
  const UfcCard done = card("pfl/card_done.json", true);
  const UfcBout &b = done.bout[8];
  CHECK(b.id == 401914116 && b.round == 2 && b.clock_s == 126);
  auto read = [&b](const char *file) {
    std::string doc = slurp(std::string("fixtures/pfl/") + file);
    UfcResult r;
    CHECK(parse_ufc_result(doc, b.id, r) && r.method == UfcMethod::KO);
    return r;
  };
  UfcResult r = read("status_ko.json");
  CHECK_STR(r.how, "GROUND AND POUND");
  CHECK(ufc_finish_time_in(b, &r));
  r = read("status_tko_injury_early.json");
  CHECK_STR(r.how, "");
  CHECK(!ufc_finish_time_in(b, &r));
  r = read("status_tko_injury.json");
  CHECK_STR(r.how, "INJURY");
  CHECK(ufc_finish_time_in(b, &r));
}

static void test_setting() {
  // A panel that never saved it has PFL off, whatever it does with the UFC
  UfcFollow old{};
  ufc_follow_check(old);
  CHECK(pfl_cards(old) == (uint8_t) UfcCards::OFF);
  CHECK(!fight_card_read(true, old) && fight_card_read(false, old));
  for (UfcCards x : {UfcCards::MAIN, UfcCards::MAIN_CARD, UfcCards::ALL, UfcCards::OFF})
    CHECK(pfl_cards(follow(UfcCards::OFF, x)) == (uint8_t) x);
  old.pfl = 9;
  ufc_follow_check(old);
  CHECK(pfl_cards(old) == (uint8_t) UfcCards::OFF);
  // A fighter followed is looked for on both; with the UFC off and PFL on,
  // only PFL's card is read
  CHECK(fight_card_read(true, follow(UfcCards::MAIN, UfcCards::OFF, "7:Kim")));
  CHECK(!fight_card_read(false, follow(UfcCards::OFF, UfcCards::ALL)));
  CHECK(fight_card_read(false, follow(UfcCards::OFF, UfcCards::ALL, "7:Kim")));

  SetOp op;
  CHECK(parse_set("pflcards", "maincard", op, 8) && op.kind == SetKind::PFL_CARDS && op.value == 1);
  CHECK(!parse_set("pflcards", "title", op, 8) && !parse_set("pflcards", "", op, 8));
  CHECK(setting_type("pflcards") == SettingType::TEXT);
}

static void test_clock() {
  UfcCard c = card("pfl/card_clock_stands.json", true);
  ufc_clock_from(c, UfcCard{}, 1000);
  UfcBout &b = c.bout[9];
  CHECK(b.state == UfcState::LIVE && b.clock_s == 255);
  // The reads go on working, and 260 s later the clock has run out here
  CHECK(ufc_clock_left(b, 241000, 251000) == 5);
  CHECK(ufc_clock_left(b, 261000, 261000) == 0);
  char big[12];
  ufc_big_text(big, sizeof(big), b, 5, nullptr);
  CHECK_STR(big, "0:05");
  ufc_big_text(big, sizeof(big), b, kUfcNoClock, nullptr);
  CHECK_STR(big, "");
}

// ---- Two cards on one night -------------------------------------------------

constexpr uint32_t kMine = 7;

// A card of three bouts: one final, `state` with the fighter `red` in it, and
// one to come.
static UfcCard night(bool pfl, UfcState state, uint32_t red = 1) {
  UfcCard c;
  c.valid = true;
  c.pfl = pfl;
  c.event = pfl ? 2 : 1;
  c.n = 3;
  for (uint8_t i = 0; i < 3; i++) {
    c.bout[i].id = c.event * 100 + i;
    c.bout[i].start = 1000;
    c.bout[i].red.id = 10 + i;
    c.bout[i].blue.id = 20 + i;
  }
  c.bout[0].state = UfcState::FINAL;
  c.bout[1].state = state;
  c.bout[1].red.id = red;
  return c;
}

struct TwoCards {
  const char *what;
  bool pfl_up;
  UfcState ufc;
  bool ufc_mine;
  UfcState pfl;
  bool pfl_mine;
  bool want;  // PFL has the page after it
  int settling{0};  // the bout on that card is over with its result to show: 1 the UFC's, 2 PFL's
};

static void test_turns() {
  using S = UfcState;
  const TwoCards nights[] = {
      {"a live UFC fight stays while PFL's starts", false, S::LIVE, false, S::LIVE, false, false},
      {"a live PFL fight stays while the UFC's starts", true, S::LIVE, false, S::LIVE, false, true},
      {"and in its break", true, S::LIVE, false, S::BREAK, false, true},
      {"and until ESPN has the result", true, S::LIVE, false, S::END, false, true},
      {"your fighter starts on PFL", false, S::LIVE, false, S::LIVE, true, true},
      {"your fighter starts on the UFC", true, S::LIVE, true, S::LIVE, false, false},
      {"your fighter's walkout doesn't interrupt", false, S::LIVE, false, S::WALKOUT, true, false},
      {"nor on the UFC", true, S::INTRO, true, S::LIVE, false, true},
      {"yours on both: the UFC's was up", false, S::LIVE, true, S::LIVE, true, false},
      {"yours on both: PFL's was up", true, S::LIVE, true, S::LIVE, true, true},
      {"no fight on, yours walks out for PFL", false, S::WALKOUT, false, S::WALKOUT, true, true},
      {"yours walks out before a fight with nobody of yours", false, S::WALKOUT, true, S::LIVE, false, false},
      {"a fight before a walkout", false, S::WALKOUT, false, S::LIVE, false, true},
      {"a fight before a wait", false, S::SCHEDULED, false, S::LIVE, false, true},
      {"two walkouts: the UFC", true, S::WALKOUT, false, S::WALKOUT, false, false},
      {"two waits: the UFC", true, S::SCHEDULED, false, S::SCHEDULED, false, false},
      {"a result plays before the other fight", true, S::LIVE, false, S::FINAL, false, true, 2},
      {"but not before your fighter's", true, S::LIVE, true, S::FINAL, false, false, 2},
      {"your fighter's result plays before your other fighter's fight", true, S::LIVE, true, S::FINAL, true, true, 2},
      {"and once it has, the fight", true, S::LIVE, false, S::FINAL, false, false},
      {"your fighter's result on the other card", false, S::SCHEDULED, false, S::FINAL, true, true, 2},
  };
  const UfcFollow f = follow(UfcCards::ALL, UfcCards::ALL, "7:Kim");
  for (const TwoCards &n : nights) {
    const UfcCard u = night(false, n.ufc, n.ufc_mine ? kMine : 1), p = night(true, n.pfl, n.pfl_mine ? kMine : 2);
    FightSide us{&u, n.ufc == S::FINAL ? 101u : 0u, true, n.settling == 1};
    FightSide ps{&p, n.pfl == S::FINAL ? 201u : 0u, true, n.settling == 2};
    checks++;
    if (fight_pfl_up(n.pfl_up, us, ps, f) != n.want) {
      failures++;
      printf("FAIL %s: %s has the page\n", n.what, n.want ? "the UFC" : "PFL");
    }
  }

  // Two results held: the newer one, and the UFC's when they ended together
  const UfcCard ud = night(false, S::FINAL), pd = night(true, S::FINAL);
  FightSide uh{&ud, 101, true, false, true, 1000}, ph{&pd, 201, true, false, true, 5000};
  CHECK(fight_pfl_up(true, uh, ph, f) && fight_pfl_up(false, uh, ph, f));
  uh.held_ms = 9000;
  CHECK(!fight_pfl_up(true, uh, ph, f) && !fight_pfl_up(false, uh, ph, f));
  ph.held_ms = 9000;
  CHECK(!fight_pfl_up(true, uh, ph, f));
  uh.held_ms = 0xFFFFFF00u;  // across the 49 day wrap of millis()
  ph.held_ms = 500;
  CHECK(fight_pfl_up(false, uh, ph, f));

  // Favorite teams: the card without a followed fighter doesn't put the page
  // up, so its live fight doesn't get it either
  const UfcCard ul = night(false, S::LIVE), pw = night(true, S::WALKOUT, kMine);
  const UfcFollow mine = follow(UfcCards::ALL, UfcCards::OFF, "7:Kim");
  FightSide us{&ul, 0, true, false, fight_card_on(ul, mine, 0, false)};
  FightSide ps{&pw, 0, true, false, fight_card_on(pw, mine, 0, false)};
  CHECK(!us.raises && ps.raises);
  CHECK(fight_pfl_up(false, us, ps, mine));
  ps.raises = false;  // up for neither: as ever
  CHECK(!fight_pfl_up(false, us, ps, mine));

  // PFL's reads fail while the followed fighter's bout is on: the page is up
  // for it, so the UFC's fight still doesn't get it. The same the other way.
  FightSide old = ps;
  old.known = false;
  old.raises = true;
  CHECK(fight_pfl_up(true, us, old, mine) && fight_pfl_up(false, us, old, mine));
  const UfcCard uw = night(false, S::WALKOUT, kMine), pl = night(true, S::LIVE);
  CHECK(!fight_pfl_up(true, FightSide{&uw, 0, false, false, true}, FightSide{&pl, 0, true, false, false}, mine));

  // Two main events to come, prelims on both: the followed fighter's first
  UfcCard uq = night(false, S::LIVE), pq = night(true, S::LIVE);
  const UfcFollow mains = follow(UfcCards::MAIN, UfcCards::MAIN, "7:Kim");
  const FightSide uqs{&uq, 0, true, false}, pqs{&pq, 0, true, false};
  CHECK(!fight_pfl_up(false, uqs, pqs, mains) && !fight_pfl_up(true, uqs, pqs, mains));
  pq.bout[2].red.id = kMine;
  CHECK(fight_pfl_up(false, uqs, pqs, mains) && fight_pfl_up(true, uqs, pqs, mains));
  uq.bout[2].red.id = kMine;
  CHECK(!fight_pfl_up(true, uqs, pqs, mains));

  // The UFC chip in Live games: a prelim counts on a card Fight cards takes
  // in, also with Fight cards on the main event
  const UfcFollow both = follow(UfcCards::MAIN, UfcCards::MAIN);
  const UfcCard uwait = night(false, S::SCHEDULED), u2 = night(false, S::LIVE), p2 = night(true, S::LIVE);
  CHECK(fight_any(false, both, true) && fight_any(true, both, true));
  CHECK(!fight_any(false, both, false) && !fight_any(true, both, false));
  CHECK(!fight_any(true, follow(UfcCards::MAIN, UfcCards::OFF), true));
  CHECK(fight_any(false, follow(UfcCards::OFF, UfcCards::OFF), true));
  CHECK(!fight_any(false, follow(UfcCards::OFF, UfcCards::ALL), true));
  CHECK(fight_card_on(p2, both, 0, true) && !fight_card_on(p2, both, 0, false) && !fight_card_on(uwait, both, 0, true));
  FightSide un{&u2, 0, true, false, true, 0, true}, pn{&p2, 0, true, false, true, 0, true};
  CHECK(!fight_pfl_up(false, un, pn, both) && fight_pfl_up(true, un, pn, both));

  // A card out of date holds nothing, and neither does one that isn't followed
  const UfcCard u = night(false, S::LIVE), p = night(true, S::LIVE);
  CHECK(fight_pfl_up(false, FightSide{&u, 0, false, false}, FightSide{&p, 0, true, false}, f));
  CHECK(!fight_pfl_up(true, FightSide{&u, 0, true, false}, FightSide{&p, 0, true, false},
                      follow(UfcCards::ALL, UfcCards::OFF)));
  CHECK(fight_pfl_up(false, FightSide{&u, 0, true, false}, FightSide{&p, 0, true, false},
                     follow(UfcCards::OFF, UfcCards::ALL)));
  CHECK(!fight_pfl_up(false, FightSide{}, FightSide{}, f));
  // With Fight cards on the main event alone, a prelim being fought on either
  // card comes before the other's card days away
  UfcCard later = night(false, S::SCHEDULED);
  later.bout[0].state = S::SCHEDULED;
  CHECK(fight_pfl_up(false, FightSide{&later, 0, true, false}, FightSide{&p, 0, true, false},
                     follow(UfcCards::MAIN, UfcCards::MAIN)));
}

// Game-day wake with a followed fighter due on both cards. A new id wakes a
// panel they turned off; the same one doesn't.
static void test_due() {
  FightDue d;
  CHECK(d.step(0, 0) == 0);
  CHECK(d.step(101, 0) == 101);
  CHECK(d.step(101, 201) == 201);  // PFL's came due during the UFC's
  CHECK(d.step(101, 201) == 201);
  CHECK(d.step(0, 201) == 201);  // the UFC's ended
  CHECK(d.step(102, 201) == 102);  // the UFC's next one
  CHECK(d.step(0, 201) == 102);  // and it ended: PFL's isn't new
  CHECK(d.step(0, 202) == 202);
  CHECK(d.step(0, 0) == 0);
}

// A press on the remote takes down the bout that has the page, and only that
// one: the other card's comes up when it takes the page.
static void test_press() {
  CHECK(fight_held_id(false, 0, 0) == 0 && fight_held_id(true, 0, 0) == 0);
  CHECK(fight_held_id(false, 101, 201) == 101);
  CHECK(fight_held_id(true, 101, 201) != 201 && fight_held_id(true, 101, 201) != 0);
  CHECK(fight_held_id(true, 101, 101) != fight_held_id(false, 101, 101));  // the same number on both cards
  // The card with the page has nothing on for a moment: the other's stands in
  CHECK(fight_held_id(true, 101, 0) == 101);
  CHECK(fight_held_id(false, 0, 201) == fight_held_id(true, 0, 201) && fight_held_id(false, 0, 201) != 0);

  SportsOn on;
  sport_note(on, kLiveUfc, true, true, true, 0, false, true);
  SportHeld h;
  CHECK(sport_free(h, kHeldUfc, fight_held_id(false, 101, 201), on, kLiveUfc, 1000));
  h.press(2000, false, 0);
  CHECK(!sport_free(h, kHeldUfc, fight_held_id(false, 101, 201), on, kLiveUfc, 3000));
  // Still down after the look, and with the other card's bout going on beside it
  CHECK(!sport_free(h, kHeldUfc, fight_held_id(false, 101, 202), on, kLiveUfc, 3000 + kPressLookMs));
  // PFL's takes the page (a followed fighter started): it comes up
  CHECK(sport_free(h, kHeldUfc, fight_held_id(true, 101, 202), on, kLiveUfc, 4000 + kPressLookMs));
  // and so does the UFC's next bout
  CHECK(sport_free(h, kHeldUfc, fight_held_id(false, 102, 0), on, kLiveUfc, 5000 + kPressLookMs));
}

// The recorded cards on one night, UFC 335's first bout in its break
static void test_recorded_night() {
  const UfcCard u = card("ufc/card_335_end_r1.json", false), p = card("pfl/card_no_weight.json", true);
  const FightSide us{&u, 0, true, false}, ps{&p, 0, true, false};
  UfcFollow f = follow(UfcCards::ALL, UfcCards::ALL);
  CHECK(!fight_pfl_up(false, us, ps, f));
  CHECK(fight_pfl_up(true, us, ps, f));
  // Luciano Pereira, in the PFL bout being fought
  const std::string who = std::to_string(p.bout[5].blue.id) + ":Luciano Pereira";
  f = follow(UfcCards::ALL, UfcCards::OFF, who.c_str());
  CHECK(fight_pfl_up(false, us, ps, f));
}

static void test_settling() {
  UfcSplash s;
  // Each card has its own splash: one that played stays played
  UfcSplash ufc;
  ufc.bout = 101;
  ufc_splash_seen(ufc, 2000);
  CHECK(!fight_settling(101, 1000, ufc, 30000));
  CHECK(!fight_settling(0, 0, s, 5000));
  CHECK(fight_settling(201, 1000, s, 60999));  // no result yet
  CHECK(!fight_settling(201, 1000, s, 61000));
  s.bout = 201;
  s.waiting = true;
  CHECK(fight_settling(201, 1000, s, 90000));  // its splash waits for the page
  ufc_splash_seen(s, 90000);
  CHECK(fight_settling(201, 1000, s, 99999));  // and plays for 10 s
  CHECK(!fight_settling(201, 1000, s, 100000));
}

static void test_chip() {
  auto up = [](const UfcCard &c, const UfcFollow &f, bool chip) {
    return fight_card_on(c, f, 0, fight_any(c.pfl, f, chip));
  };
  const UfcCard u = night(false, UfcState::LIVE), p = night(true, UfcState::LIVE);
  // The chip brings up PFL's bouts too once its Fight cards is on
  CHECK(up(p, follow(UfcCards::MAIN, UfcCards::ALL), true));
  CHECK(!up(p, follow(UfcCards::MAIN, UfcCards::OFF), true));
  // and a followed fighter's with it off, by the chip or not
  const UfcCard mine = night(true, UfcState::LIVE, kMine);
  CHECK(up(mine, follow(UfcCards::MAIN, UfcCards::OFF, "7:Kim"), true));
  CHECK(up(mine, follow(UfcCards::MAIN, UfcCards::OFF, "7:Kim"), false));
  // With PFL off the UFC is as it was: any bout, Fight cards or not
  for (UfcCards x : {UfcCards::MAIN, UfcCards::MAIN_CARD, UfcCards::ALL, UfcCards::OFF})
    CHECK(up(u, follow(x, UfcCards::OFF), true) == ufc_any_on(u, 0));
  CHECK(!up(u, follow(UfcCards::OFF, UfcCards::ALL), true));
  // Without the chip, only a followed fighter's bout
  CHECK(!up(p, follow(UfcCards::ALL, UfcCards::ALL), false));
}

// ---- The board --------------------------------------------------------------

static const char *g_frames = nullptr;

struct Frame {
  std::vector<uint16_t> px;
  UfcCanvas c;
  Frame(int w, int h) : px((size_t) w * h, 0) { c = UfcCanvas{px.data(), w, h, 0}; }
  void save(const std::string &name) const {
    if (g_frames == nullptr)
      return;
    std::ofstream f(std::string(g_frames) + "/" + name + ".ppm", std::ios::binary);
    f << "P6\n" << this->c.w << " " << this->c.h << "\n255\n";
    for (uint16_t p : this->px)
      f << (char) ((p >> 11) << 3) << (char) (((p >> 5) & 0x3F) << 2) << (char) ((p & 0x1F) << 3);
  }
};

static void test_board() {
  const UfcCard c = card("pfl/card_no_weight.json", true);
  const int sizes[][2] = {{64, 64}, {128, 64}, {128, 128}, {256, 64}};
  for (const auto &s : sizes) {
    for (bool faces : {false, true}) {
      UfcPageIn in;
      in.card = &c;
      in.bout = 5;
      in.faces = faces;
      in.clock_s = 180;
      Frame timed(s[0], s[1]), bare(s[0], s[1]);
      ufc_draw(timed.c, in);
      in.clock_s = kUfcNoClock;
      ufc_draw(bare.c, in);
      const std::string name = std::string(faces ? "faces-" : "flags-") + std::to_string(s[0]) + "x" + std::to_string(s[1]);
      timed.save(name);
      bare.save(name + "-noclock");
      // The clock is all that goes: nothing new is lit
      int gone = 0, added = 0;
      for (size_t i = 0; i < timed.px.size(); i++) {
        gone += timed.px[i] != 0 && bare.px[i] == 0;
        added += timed.px[i] != bare.px[i] && bare.px[i] != 0;
      }
      CHECK(gone > 20 && added == 0);
    }
  }
}

int main(int argc, char **argv) {
  if (argc == 3 && strcmp(argv[1], "--frames") == 0)
    g_frames = argv[2];
  test_urls();
  test_card();
  test_result();
  test_setting();
  test_clock();
  test_turns();
  test_due();
  test_press();
  test_recorded_night();
  test_settling();
  test_chip();
  test_board();
  printf("test_pfl: %d checks, %d failures\n", checks, failures);
  return failures != 0;
}

#else

int main() {
  printf("test_pfl: PFL is off in this build\n");
  return 0;
}

#endif  // LEAGUE_PFL()
