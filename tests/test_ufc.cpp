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

  char st[24];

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
  ufc_state_text(st, sizeof(st), w.bout[1]);
  CHECK_STR(st, "WALKOUTS");
  Frame ww(128, 64), wn(64, 64);
  draw_both("walkout", win, ww, wn);
  UfcCard br = card("card_break.json");
  ufc_state_text(st, sizeof(st), br.bout[1]);
  CHECK_STR(st, "END R1");
  UfcCard e = card("card_end.json");
  ufc_state_text(st, sizeof(st), e.bout[1]);
  CHECK_STR(st, "FIGHT OVER");
  // A bout still to come
  ufc_state_text(st, sizeof(st), w.bout[2]);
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

static void draw_week(const char *name, const UfcWeekIn &in, Frame &wide, Frame &narrow) {
  ufc_week_draw(wide.c, in);
  ufc_week_draw(narrow.c, in);
  wide.save((std::string(name) + "-128").c_str());
  narrow.save((std::string(name) + "-64").c_str());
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
  draw_week("week-3-days", in, ww, wn);
  in.now += 10;
  CHECK(!ufc_tape_turn(in));
  CHECK(ww.count(kUfcGold, 36, 0, 92, 15) > 60);  // UFC 335
  CHECK(ww.count(kUfcRed, 0, 16, 63, 27) > 40);   // OLIVEIRA
  CHECK(ww.count(kUfcBlue, 64, 16, 127, 27) > 30);
  CHECK(ww.count(kUfcWhite, 0, 48, 127, 63) > 60);  // 3 DAYS
  CHECK(wn.count(kUfcRed, 0, 12, 63, 19) > 40);
  CHECK(wn.count(kUfcBlue, 0, 20, 63, 27) > 30);
  CHECK(wn.count(kUfcWhite, 0, 48, 63, 63) > 60);

  // Fight day: the countdown and the tape, ten seconds each
  in.now = kMain335 - 5 * 3600;  // an even ten seconds
  CHECK(!ufc_tape_turn(in));
  Frame dw(128, 64), dn(64, 64);
  draw_week("fight-day", in, dw, dn);
  in.now += 10;
  CHECK(ufc_tape_turn(in));
  Frame tw(128, 64), tn(64, 64);
  draw_week("tape", in, tw, tn);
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
    }
  }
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
  test_tape();
  test_when();
  test_week_frames();
  printf("test_ufc: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
