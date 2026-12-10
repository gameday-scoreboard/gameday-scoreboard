// Host tests for the UFC page (components/gameday/ufc.h, ufc_page.h): the
// scoreboard and bout parsers on ESPN documents recorded on fight night
// (UFC Fight Night: Adesanya vs Kopylov, 12/5/2026) and before UFC 335,
// which bout the board shows, how often it reads, the round clock, the
// names and records, the bout board drawn at both widths, and the knockdown
// flash (ufc_moment.h).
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
#include "ufc_moment.h"
#include "ufc_page.h"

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
  CHECK(n1.count(kUfcWhite, 0, 0, 63, 7) > 30);
  CHECK_EQ(n1.count(kUfcGrey, 0, 0, 63, 7), 0);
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
  test_moments();
  test_between();
  printf("test_ufc: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
