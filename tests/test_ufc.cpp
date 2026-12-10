// Host tests for the UFC page (components/gameday/ufc.h, ufc_page.h): the
// scoreboard and bout parsers on ESPN documents recorded on fight night
// (UFC Fight Night: Adesanya vs Kopylov, 12/5/2026) and before UFC 335,
// which bout the board shows, how often it reads, the round clock, the
// names and records, and the bout board drawn at both widths.
// Build with `make` in tests/.
//   ./build/test_ufc --frames DIR    also writes the frames as PPM pictures
//
// Expected values come from the recordings read with Python's json module
// (fixtures/ufc/README.md), not from the code under test.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ufc.h"
#include "ufc_page.h"
#include "ufc_result.h"
#include "ufc_splash.h"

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

struct StrSource : WxSource {
  explicit StrSource(const std::string &s) : s(s) {}
  int read() override { return i < s.size() ? (unsigned char) s[i++] : -1; }
  size_t readBytes(char *dst, size_t n) override {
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
  CHECK_EQ(ufc_pick(c, 0), 13);
  CHECK_EQ(ufc_main(c), 13);
  CHECK_EQ(ufc_every(c, 1796520480), kUfcLiveMs);

  // Before UFC 335: every bout scheduled
  UfcCard pre = card("card_pre.json");
  CHECK_EQ(pre.event, 600061401u);
  CHECK_EQ((int) pre.n, 13);
  CHECK_EQ(ufc_main(pre), 12);
  CHECK_EQ(ufc_pick(pre, 0), 12);  // the main event, with its start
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
  CHECK_EQ(ufc_pick(w, w.bout[0].id), 0);  // held
  CHECK_EQ(ufc_pick(w, 0), 1);
  CHECK_EQ(ufc_every(w, kFightNight), kUfcLiveMs);

  // The bout before is final with no finish time yet, the next before its walkout
  UfcCard p = card("card_prefight.json");
  CHECK(p.bout[0].state == UfcState::FINAL);
  CHECK_EQ((int) p.bout[0].clock_s, 0);
  CHECK(p.bout[1].state == UfcState::PRE_FIGHT);
  CHECK_EQ(ufc_pick(p, 0), 1);

  // Round 1, 3:32 left; the held bout gives way once the next one is on
  UfcCard l = card("card_live_r1.json");
  CHECK(l.bout[1].state == UfcState::LIVE);
  CHECK_EQ((int) l.bout[1].round, 1);
  CHECK_EQ((int) l.bout[1].clock_s, 212);
  CHECK_EQ(ufc_pick(l, l.bout[0].id), 1);

  // The break after round 1, and the end of the fight before the result
  UfcCard br = card("card_break.json");
  CHECK(br.bout[1].state == UfcState::BREAK);
  CHECK_EQ((int) br.bout[1].round, 1);
  CHECK_EQ(ufc_pick(br, 0), 1);
  UfcCard e = card("card_end.json");
  CHECK(e.bout[1].state == UfcState::END);
  CHECK_EQ((int) e.bout[1].round, 3);
  CHECK_EQ(ufc_pick(e, 0), 1);

  // Every bout final: the main event's result, read every 10 minutes
  UfcCard d = card("card_done.json");
  CHECK_EQ(ufc_pick(d, 0), 13);
  CHECK_EQ(ufc_every(d, kFightNight + 86400), kUfcDoneMs);
  CHECK(d.bout[13].state == UfcState::FINAL);
  // Held, the bout that ended stays until the caller lets it go
  CHECK_EQ(ufc_pick(d, d.bout[13].id), 13);
  CHECK_EQ(ufc_pick(d, d.bout[2].id), 2);
  CHECK_EQ(ufc_pick(d, 12345), 13);  // a held bout ESPN dropped
}

static void test_failures() {
  // A cancelled bout (hand-edited: ESPN drops cancelled bouts instead) is
  // never next up or the main event
  UfcCard x = card("card_canceled.json");
  CHECK(x.bout[3].state == UfcState::CANCELED);
  CHECK(x.bout[1].state == UfcState::LIVE);
  x.bout[1].state = UfcState::FINAL;
  x.bout[2].state = UfcState::FINAL;
  CHECK_EQ(ufc_pick(x, 0), 4);  // skips bout 3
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
  CHECK_EQ(ufc_pick(nb, 0), -1);
  CHECK_EQ(ufc_main(nb), -1);
  CHECK_EQ(ufc_every(nb, kPrelims335), kUfcIdleMs);
  UfcCard ne = card("card_no_events.json");
  CHECK(ne.valid);
  CHECK_EQ((int) ne.n, 0);
  CHECK_EQ(ufc_pick(ne, 0), -1);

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
  CHECK_EQ(ufc_pick(many, 0), (int) kUfcBouts - 1);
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
  CHECK_EQ((int) ufc_clock_left(b, 1000, 1000), 137);
  CHECK_EQ((int) ufc_clock_left(b, 1000, 11999), 127);
  CHECK_EQ((int) ufc_clock_left(b, 1000, 1000 + 200000), 137 - 60);  // stops at kUfcStaleMs
  b.clock_s = 10;
  CHECK_EQ((int) ufc_clock_left(b, 1000, 1000 + 15000), 0);  // not below zero
  CHECK_EQ((int) ufc_clock_left(b, 0, 5000), 10);           // no read yet
  CHECK_EQ((int) ufc_clock_left(b, 0xFFFFF000u, 0x1000u), 10 - 8);  // the millis wrap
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

static void draw_both(const char *name, const UfcPageIn &in, Frame &wide, Frame &narrow) {
  ufc_draw(wide.c, in);
  ufc_draw(narrow.c, in);
  wide.save((std::string(name) + "-128").c_str());
  narrow.save((std::string(name) + "-64").c_str());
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
  CHECK(narrow.count(kUfcRed, 0, 9, 63, 16) > 20);
  CHECK(narrow.count(kUfcBlue, 0, 18, 63, 25) > 20);
  CHECK_EQ(narrow.count(kUfcGold, 0, 41, 63, 43), 9);
  CHECK(narrow.lit(0, 46, 63, 61) > 30);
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
  CHECK(tn.count(kUfcGold, 0, 0, 63, 7) > 30);

  // The co-main's result: the loser dimmed, and when in round 4 it ended
  in.bout = 12;
  in.info = nullptr;
  in.clock_s = ufc_clock_left(c.bout[12], 1000, 50000);
  CHECK_EQ((int) in.clock_s, 228);
  Frame fw(128, 64), fn(64, 64);
  draw_both("final", in, fw, fn);
  ufc_big_text(big, sizeof(big), c.bout[12], 0);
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
  CHECK(pn.lit(0, 27, 63, 40) > 20);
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
  // Up next once the card is underway
  ufc_state_text(st, sizeof(st), w.bout[2], w, "SAT 9:00 AM");
  CHECK_STR(st, "UP NEXT");
  // A final with no finish time: nothing where the clock goes
  UfcCard p = card("card_prefight.json");
  ufc_big_text(big, sizeof(big), p.bout[0], 0);
  CHECK_STR(big, "");
  ufc_big_text(big, sizeof(big), w.bout[1], 0);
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

// ---- Results and their splash ----------------------------------------------

static UfcResult result(const char *name, uint32_t bout) {
  std::string doc = slurp((std::string("fixtures/ufc/status_") + name + ".json").c_str());
  UfcResult r;
  StrSource src(doc);
  CHECK(parse_ufc_result_from(src, bout, r));
  CHECK_EQ(r.bout, bout);
  return r;
}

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
  CHECK(!ufc_take_result(r, none));  // the same bout: the KO in hand stays
  none.bout = 8;
  CHECK(ufc_take_result(r, none));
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
  CHECK_EQ(ufc_pick(after, ufc_read_held(before, id, 0)), 1);
  CHECK_EQ(ufc_pick(after, 0), 2);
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

// The co-main of 12/5 as ESPN sent it: Submission first, KO/TKO four minutes on
static void test_splash_due() {
  UfcCard c = card("card_main_r3.json");
  UfcBout b = c.bout[12];
  UfcResult sub = result("sub", b.id), ko = result("ko", b.id);
  UfcSplash s;
  auto play = [&s](const UfcBout &b, const UfcResult &r) {
    s.bout = b.id;
    s.method = r.method;
    s.winner = ufc_winner(b) != nullptr ? ufc_winner(b)->id : 0;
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
      Frame board(w, 64);
      UfcCard one;
      one.valid = true;
      one.n = 1;
      one.bout[0] = x.b;
      UfcPageIn in;
      in.card = &one;
      in.bout = 0;
      in.result = &r;
      ufc_draw(board.c, in);
      board.save((base + "-5board" + tail).c_str());
    }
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
  espn::detail::ufc_last_text(t, sizeof(t), p, 1, 12);
  CHECK_STR(t, "DANIYALBEKOV R3");
  espn::detail::ufc_last_text(t, sizeof(t), p, 1, 9);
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
  Frame wide(128, 64), narrow(64, 64);
  draw_both("next-main", in, wide, narrow);
  CHECK(wide.count(kUfcGold, 0, 0, 127, 7) > 60);  // UP NEXT: MAIN EVENT
  CHECK(wide.count(kUfcRed, 28, 11, 99, 22) > 40);
  CHECK(wide.count(kUfcBlue, 28, 30, 99, 41) > 40);
  CHECK(wide.count(kUfcGrey, 0, 56, 127, 63) > 60);  // LAST: MACHADO GARRY's
  espn::detail::ufc_last_text(t, sizeof(t), m, 13, 12);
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

  // Every bout of the night as the next one: each line fits
  for (int i = 1; i < m.n; i++) {
    espn::detail::ufc_last_text(t, sizeof(t), m, i, 12);
    CHECK(t[0] != '\0' && ufc_text_w("LAST: ", UfcFont::F8) + ufc_text_w(t, UfcFont::F8) <= 128);
    espn::detail::ufc_last_text(t, sizeof(t), m, i, 9);
    CHECK(ufc_text_w(t, UfcFont::F8) <= 64);
  }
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
}

// The page's messages (GamedayComponent::ufc_draw) drawn whole at both
// widths: each frame differs from the same message without its last word,
// so the last line made it onto the panel. At 64 wide a line holds 12
// letters, so the stopped-reads message wraps to four: "No fight", "data
// right", "now, trying", "again" (worked out by hand).
static void test_messages() {
  const char *msgs[] = {"No fight data right now, trying again", "Loading the fight card",
                        "The bouts aren't listed yet", "No fight card listed right now"};
  for (const char *m : msgs) {
    const std::string full = m;
    const std::string cut = full.substr(0, full.rfind(' '));
    for (int w : {64, 128}) {
      UfcPageIn a, b;
      a.msg_title = b.msg_title = "UFC";
      a.msg_sub = full.c_str();
      b.msg_sub = cut.c_str();
      Frame fa(w, 64), fb(w, 64);
      ufc_draw(fa.c, a);
      ufc_draw(fb.c, b);
      if (fa.px == fb.px)
        printf("FAIL: \"%s\" at %d wide draws the same as without its last word\n", m, w);
      CHECK(fa.px != fb.px);
    }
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

int main(int argc, char **argv) {
  if (argc == 3 && strcmp(argv[1], "--frames") == 0)
    g_frames = argv[2];
  test_messages();
  test_info_wait();
  test_words();
  test_cards();
  test_failures();
  test_bouts();
  test_clock();
  test_frames();
  test_results();
  test_splash_due();
  test_splash_frames();
  test_between();
  printf("test_ufc: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
