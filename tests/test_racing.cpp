// Host tests for the F1 page's core (components/gameday/racing.h): the ESPN
// parsers on documents recorded at the 2026 Qatar Grand Prix, the race
// model over the whole race replayed from those recordings, and the
// Director, the read picks and the settings words. Build with `make` in tests/.
//
// Expected values come from the recordings read with Python's json module
// (fixtures/f1/README), not from the code under test.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "miniz.h"
#include "poll_timing.h"
#include "racing.h"
#include "racing_big.h"
#include "racing_page.h"
#include "read_pace.h"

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

// 2026-11-29 16:30 UTC: lap 20 or so of the Qatar race.
static const int64_t kRaceNow = 1795969800;
// 2026-05-02 16:30 UTC: the Miami sprint running.
static const int64_t kMiamiSprintNow = 1777739400;

static void test_names() {
  char c[4];
  f1_code(c, "K. Antonelli", "Kimi Antonelli");
  CHECK_STR(c, "ANT");
  f1_code(c, "N. H\xC3\xBClkenberg", nullptr);
  CHECK_STR(c, "HUL");
  f1_code(c, "R. C\xC3\xA2mara", nullptr);
  CHECK_STR(c, "CAM");
  f1_code(c, "S. P\xC3\xA9rez", nullptr);
  CHECK_STR(c, "PER");
  f1_code(c, nullptr, "Lando Norris");
  CHECK_STR(c, "NOR");
  f1_code(c, nullptr, nullptr);
  CHECK_STR(c, "");
  f1_code(c, "X. Li", nullptr);  // a short surname keeps what it has
  CHECK_STR(c, "LI");

  char n[kF1NameMax];
  f1_gp_name(n, sizeof(n), "Qatar Airways Qatar Grand Prix");
  CHECK_STR(n, "QATAR GRAND PRIX");
  f1_gp_name(n, sizeof(n), "Etihad Airways Abu Dhabi Grand Prix");
  CHECK_STR(n, "ABU DHABI GRAND PRIX");
  f1_gp_name(n, sizeof(n), "Heineken Las Vegas Grand Prix");
  CHECK_STR(n, "LAS VEGAS GRAND PRIX");
  f1_gp_name(n, sizeof(n), "Heineken Chinese Grand Prix");
  CHECK_STR(n, "CHINESE GRAND PRIX");
  f1_gp_name(n, sizeof(n), "Saudi Arabian Grand Prix");
  CHECK_STR(n, "SAUDI ARABIAN GRAND PRIX");
  f1_gp_name(n, sizeof(n), "Gulf Air Bahrain Grand Prix");
  CHECK_STR(n, "BAHRAIN GRAND PRIX");
  f1_gp_name(n, sizeof(n), "Gran Premio de S\xC3\xA3o Paulo");  // no "Grand Prix": the whole name
  CHECK_STR(n, "GRAN PREMIO DE SAO PAULO");
  f1_gp_name(n, sizeof(n), "AWS Hungarian GP");
  CHECK_STR(n, "AWS HUNGARIAN GP");
  f1_gp_name(n, sizeof(n), "");
  CHECK_STR(n, "");

  f1_gp_name(n, sizeof(n), "X Las Vegas Grand Prix");
  CHECK_STR(n, "LAS VEGAS GRAND PRIX");
  f1_gp_name(n, sizeof(n), "X Abu Dhabi Grand Prix");
  CHECK_STR(n, "ABU DHABI GRAND PRIX");
  f1_gp_name(n, sizeof(n), "X Mexico City Grand Prix");
  CHECK_STR(n, "MEXICO CITY GRAND PRIX");
  f1_gp_name(n, sizeof(n), "X United States Grand Prix");
  CHECK_STR(n, "UNITED STATES GRAND PRIX");
  f1_gp_name(n, sizeof(n), "X São Paulo Grand Prix");
  CHECK_STR(n, "SAO PAULO GRAND PRIX");
  f1_gp_name(n, sizeof(n), "X Saudi Arabian Grand Prix");
  CHECK_STR(n, "SAUDI ARABIAN GRAND PRIX");

  f1_gp_name(n, sizeof(n), "ABCDEFGHIJKLMNOP Grand Prix");
  CHECK_STR(n, "ABCDEFGHIJKLMNOP GRAND PRIX");
  f1_gp_name(n, sizeof(n), "ABCDEFGHIJKLMNOPQ Grand Prix");
  CHECK_STR(n, "ABCDEFGHIJKLMNOPQ GP");
  f1_gp_name(n, sizeof(n), "ABCDEFGHIJKLMNOPQRSTUVWX Grand Prix");
  CHECK_STR(n, "ABCDEFGHIJKLMNOPQRSTUVWX GP");
  f1_gp_name(n, sizeof(n), "ABCDEFGHIJKLMNOPQRSTUVWXY Grand Prix");
  CHECK_STR(n, "GP");

  CHECK(f1_kind("FP1", "Free Practice") == F1Kind::PRACTICE);
  CHECK(f1_kind("Qual", "Qualifying") == F1Kind::QUALI);
  CHECK(f1_kind("Race", "Race") == F1Kind::RACE);
  CHECK(f1_kind("SQ", "Sprint Qualifying") == F1Kind::QUALI);
  CHECK(f1_kind("SR", "") == F1Kind::SPRINT);  // ESPN's word for the sprint, with no text
  CHECK(f1_kind("", "") == F1Kind::OTHER);
  CHECK(f1_flag("GREEN") == F1Flag::GREEN);
  CHECK(f1_flag("CHECKER") == F1Flag::CHECKER);
  CHECK(f1_flag("") == F1Flag::NONE);
  CHECK(f1_flag("WHATEVER") == F1Flag::NONE);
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

static void test_parsers() {
  // The weekend, read during the race
  F1Weekend w;
  std::string doc = slurp("fixtures/f1/weekend_qatar_race.json");
  StrSource src(doc);
  CHECK(parse_f1_weekend_from(src, kRaceNow, w));
  CHECK(w.valid);
  CHECK_EQ(w.event, 600057450u);
  CHECK_EQ(w.circuit, 4211u);
  CHECK_STR(w.name, "QATAR GRAND PRIX");
  CHECK_EQ((int) w.ns, 5);
  CHECK_EQ(w.s[0].comp, 401839138u);
  CHECK_STR(w.s[0].abbr, "FP1");
  CHECK(w.s[0].kind == F1Kind::PRACTICE && w.s[0].state == F1State::POST);
  CHECK(w.s[3].kind == F1Kind::QUALI);
  CHECK_EQ(w.s[4].comp, 401839142u);
  CHECK(w.s[4].kind == F1Kind::RACE && w.s[4].state == F1State::IN);
  CHECK_EQ(w.s[4].start, (int64_t) 1795968000);  // 2026-11-29T16:00Z
  CHECK_EQ((int) w.nn, 23);  // the race's 22, and a reserve driver from FP1
  auto code_of = [&](uint32_t id) -> std::string {
    for (uint8_t i = 0; i < w.nn; i++)
      if (w.names[i].id == id)
        return w.names[i].code;
    return "?";
  };
  CHECK_STR(code_of(5503).c_str(), "RUS");
  CHECK_STR(code_of(5829).c_str(), "ANT");
  CHECK_STR(code_of(4396).c_str(), "HUL");
  CHECK_STR(code_of(5912).c_str(), "CAM");
  CHECK_STR(code_of(4472).c_str(), "PER");
  CHECK_STR(code_of(5855).c_str(), "LIN");
  // The calendar's next Grand Prix after this weekend: Abu Dhabi. The
  // calendar ends its weekend at 2026-12-06T16:00Z, 3 hours after lights out
  // (13:00Z, the race session's date in ESPN's Abu Dhabi scoreboard), and
  // the race day is lights out's: Sunday December 6 in Tokyo, where 16:00Z is
  // already Monday 1 AM
  CHECK_STR(w.next_name, "ABU DHABI GRAND PRIX");
  CHECK_EQ(w.next_race, (int64_t) 1796562000);
  {
    const char *tz = getenv("TZ");
    const std::string was = tz != nullptr ? tz : "";
    setenv("TZ", "JST-9", 1);
    tzset();
    const time_t at = (time_t) w.next_race;
    struct tm lt {};
    localtime_r(&at, &lt);
    CHECK_EQ(lt.tm_wday, 0);
    CHECK_EQ(lt.tm_mday, 6);
    if (tz != nullptr)
      setenv("TZ", was.c_str(), 1);
    else
      unsetenv("TZ");
    tzset();
  }
  // Still the next Grand Prix while its race runs: listed until the
  // calendar's own end
  {
    F1Weekend w3;
    StrSource s4(doc);
    CHECK(parse_f1_weekend_from(s4, 1796569200, w3));  // 2026-12-06T15:00Z
    CHECK_STR(w3.next_name, "ABU DHABI GRAND PRIX");
  }
  CHECK_EQ(f1_active(w, kRaceNow), 4);
  CHECK_EQ(f1_next_session(w, kRaceNow), -1);
  CHECK_EQ(f1_weekend_every(w, kRaceNow), kF1WeekendNearMs);

  // A sprint weekend (Miami 2026): ESPN lists the sprint's qualifying as
  // "SS" and the sprint as "SR", with no text
  {
    F1Weekend m;
    std::string md = slurp("fixtures/f1/weekend_miami_sprint.json");
    StrSource ms(md);
    CHECK(parse_f1_weekend_from(ms, kMiamiSprintNow, m));
    CHECK_EQ((int) m.ns, 5);
    CHECK(m.s[1].kind == F1Kind::QUALI);
    CHECK_STR(f1_session_word(m.s[1]), "SPRINT QUALI");
    CHECK_EQ(m.s[2].comp, 401839055u);
    CHECK(m.s[2].kind == F1Kind::SPRINT);
    CHECK_STR(f1_session_word(m.s[2]), "SPRINT");
    CHECK(m.s[3].kind == F1Kind::QUALI);
    CHECK(m.s[4].kind == F1Kind::RACE);
  }

  // A control character in a session's name is read as a space: the state
  // sends the name, and has to stay JSON
  {
    std::string cd = doc;
    const std::string fp1 = "\"abbreviation\":\"FP1\"";
    const size_t at = cd.find(fp1);
    CHECK(at != std::string::npos);
    cd.replace(at, fp1.size(), "\"abbreviation\":\"FP\\u000b1\"");
    F1Weekend c;
    StrSource cs(cd);
    CHECK(parse_f1_weekend_from(cs, kRaceNow, c));
    CHECK_STR(f1_session_word(c.s[0]), "FP 1");
  }

  // Not a scoreboard: false, the output untouched
  F1Weekend w2;
  std::string junk = "{\"hello\":1}";
  StrSource s2(junk);
  CHECK(!parse_f1_weekend_from(s2, kRaceNow, w2));
  CHECK(!w2.valid);
  std::string cut = doc.substr(0, doc.size() / 2);
  StrSource s3(cut);
  CHECK(!parse_f1_weekend_from(s3, kRaceNow, w2));

  // The order mid-race: Russell (63, Mercedes) leads from pole
  F1Order o;
  std::string od = slurp("fixtures/f1/order_qatar_mid.json");
  StrSource so(od);
  CHECK(parse_f1_order_from(so, o));
  CHECK_EQ((int) o.n, 22);
  CHECK_EQ(o.e[0].id, 5503u);
  CHECK_EQ((int) o.e[0].order, 1);
  CHECK_EQ((int) o.e[0].grid, 1);
  CHECK_STR(o.e[0].num, "63");
  CHECK_EQ(o.e[0].rgb, 0x00D2BEu);
  CHECK_EQ(o.e[2].id, 5752u);
  CHECK_EQ((int) o.e[2].grid, 4);
  CHECK_EQ(o.e[2].rgb, 0xFF8700u);

  // Before the start ESPN has no order at all: the grid instead
  F1Order pre;
  std::string pd = slurp("fixtures/f1/order_qatar_pre.json");
  StrSource sp(pd);
  CHECK(parse_f1_order_from(sp, pre));
  CHECK_EQ((int) pre.n, 22);
  F1Race r;
  f1_begin(r, 401839142, F1Kind::RACE);
  f1_apply_order(r, pre, &w, 1000);
  CHECK_EQ(r.car[0].id, 5503u);  // pole
  CHECK_EQ(r.car[1].id, 5829u);
  CHECK_EQ(r.car[2].id, 5579u);  // Norris, P3 on the grid
  CHECK_STR(r.car[2].code, "NOR");
  CHECK_EQ((int) r.car[0].order, 0);

  // Status
  F1Status st;
  std::string sd = slurp("fixtures/f1/status_qatar_in.json");
  StrSource ss(sd);
  CHECK(parse_f1_status_from(ss, st));
  CHECK_EQ((int) st.lap, 29);
  CHECK(st.flag == F1Flag::GREEN);
  CHECK(st.state == F1State::IN);
  std::string fd = slurp("fixtures/f1/status_qatar_final.json");
  StrSource sf(fd);
  CHECK(parse_f1_status_from(sf, st));
  CHECK_EQ((int) st.lap, 57);
  CHECK(st.flag == F1Flag::CHECKER);
  CHECK(st.state == F1State::POST);

  // Statistics: a gap, the leader (no gap), a lapped car (no gap, a lap less)
  F1Stat x;
  std::string g = slurp("fixtures/f1/stat_qatar_gap.json");
  StrSource sg(g);
  CHECK(parse_f1_stat_from(sg, x));
  CHECK_EQ(x.gap_ms, 4062);
  CHECK_EQ((int) x.place, 3);
  CHECK_EQ((int) x.laps, 5);
  CHECK_EQ((int) x.behind, -1);
  std::string l = slurp("fixtures/f1/stat_qatar_leader.json");
  StrSource sl(l);
  CHECK(parse_f1_stat_from(sl, x));
  CHECK_EQ(x.gap_ms, -1);
  CHECK_EQ((int) x.place, 1);
  CHECK_EQ((int) x.laps, 57);
  CHECK_EQ((int) x.pits, 2);
  CHECK_EQ((int) x.behind, -1);
  std::string lp = slurp("fixtures/f1/stat_qatar_lapped.json");
  StrSource slp(lp);
  CHECK(parse_f1_stat_from(slp, x));
  CHECK_EQ(x.gap_ms, -1);
  CHECK_EQ((int) x.place, 12);
  CHECK_EQ((int) x.laps, 56);
  CHECK_EQ((int) x.behind, 1);
  // Once a session is over ESPN drops gapToLeader and gives the gap as
  // behindTime (Abu Dhabi 2026, read after the race and qualifying): second
  // place 1.672 s behind in the race, 0.117 s in qualifying; a lapped car
  // has behindLaps and no time
  std::string rp = slurp("fixtures/f1/stat_abudhabi_race_post.json");
  StrSource srp(rp);
  CHECK(parse_f1_stat_from(srp, x));
  CHECK_EQ(x.gap_ms, 1672);
  CHECK_EQ((int) x.place, 2);
  CHECK_EQ((int) x.laps, 58);
  std::string qp = slurp("fixtures/f1/stat_abudhabi_qual_post.json");
  StrSource sqp(qp);
  CHECK(parse_f1_stat_from(sqp, x));
  CHECK_EQ(x.gap_ms, 117);
  CHECK_EQ((int) x.place, 2);
  std::string lpp = slurp("fixtures/f1/stat_abudhabi_lapped_post.json");
  StrSource slpp(lpp);
  CHECK(parse_f1_stat_from(slpp, x));
  CHECK_EQ(x.gap_ms, -1);
  CHECK_EQ((int) x.place, 15);
  CHECK_EQ((int) x.laps, 57);
  CHECK_EQ((int) x.behind, 1);
  // Both: the live gap wins
  std::string both =
      "{\"splits\":{\"categories\":[{\"stats\":[{\"name\":\"behindTime\",\"value\":900.0},"
      "{\"name\":\"gapToLeader\",\"value\":4062.0}]}]}}";
  StrSource sb(both);
  CHECK(parse_f1_stat_from(sb, x));
  CHECK_EQ(x.gap_ms, 4062);
  std::string empty = "{}";
  StrSource se(empty);
  CHECK(!parse_f1_stat_from(se, x));
}

// ---- Frames ------------------------------------------------------------------

static uint16_t g_px[128 * 128];
static int frames_drawn = 0;

// The panel's 5x8 font (firmware/fonts/spleen-5x8.bdf): each ASCII glyph's
// rows, bit 4 its left column.
static uint8_t g_f8[128][8];
static bool g_f8_loaded = false;

static void load_f8() {
  std::istringstream in(slurp("../firmware/fonts/spleen-5x8.bdf"));
  std::string line;
  int enc = -1, row = -1;
  while (std::getline(in, line)) {
    if (line.rfind("ENCODING ", 0) == 0) {
      enc = atoi(line.c_str() + 9);
      row = -1;
    } else if (line == "BITMAP") {
      row = 0;
    } else if (line == "ENDCHAR") {
      row = -1;
    } else if (row >= 0 && row < 8 && enc >= 0 && enc < 128) {
      g_f8[enc][row++] = (uint8_t) (strtoul(line.c_str(), nullptr, 16) >> 3);
      g_f8_loaded = true;
    }
  }
}

// Two 5x8 glyphs side by side, `space` pixels apart, have ink in
// neighbouring columns on some row.
static bool f8_touch(char a, char b, int space) {
  if (space > 0)
    return false;
  for (int y = 0; y < 8; y++)
    if ((g_f8[(uint8_t) a & 127][y] & 1) && (g_f8[(uint8_t) b & 127][y] & 16))
      return true;
  return false;
}

static int signs_drawn = 0;

// Every text on the panel, none clipped at an edge, none over another, and
// no 5x8 "+" run into the glyph after it.
static void check_frame(const F1Frame &f, const char *what) {
  frames_drawn++;
  for (uint8_t i = 0; i < f.nt; i++) {
    const F1Text &t = f.t[i];
    if (t.font == F1Font::F8)
      for (const char *p = t.s; p[0] != '\0' && p[1] != '\0'; p++)
        if (p[0] == '+') {
          signs_drawn++;
          if (f8_touch(p[0], p[1], t.space))
            printf("  %s %dx%d: \"%s\": its + touches the %c\n", what, f.w, f.h, t.s, p[1]);
          CHECK(!f8_touch(p[0], p[1], t.space));
        }
    const int w = f1_text_w(t.s, t.font), h = f1_cell_h(t.font);
    const bool inside = t.x >= 0 && t.y >= 0 && t.x + w <= f.w && t.y + h <= f.h;
    if (!inside)
      printf("  %s %dx%d: \"%s\" at %d,%d (w %d) is off the panel\n", what, f.w, f.h, t.s, t.x, t.y, w);
    CHECK(inside);
    for (uint8_t j = 0; j < i; j++) {
      const F1Text &u = f.t[j];
      const int uw = f1_text_w(u.s, u.font), uh = f1_cell_h(u.font);
      const bool apart = t.x + w <= u.x || u.x + uw <= t.x || t.y + h <= u.y || u.y + uh <= t.y;
      if (!apart)
        printf("  %s %dx%d: \"%s\" overlaps \"%s\"\n", what, f.w, f.h, t.s, u.s);
      CHECK(apart);
    }
  }
}

static void test_calendar_names() {
  static const char *const expected[] = {
      "AUSTRALIAN GRAND PRIX",    "CHINESE GRAND PRIX",       "JAPANESE GRAND PRIX",  "BAHRAIN GRAND PRIX",
      "SAUDI ARABIAN GRAND PRIX", "MIAMI GRAND PRIX",         "CANADIAN GRAND PRIX",  "MONACO GRAND PRIX",
      "BARCELONA-CATALUNYA GP",   "AUSTRIAN GRAND PRIX",      "BRITISH GRAND PRIX",   "BELGIAN GRAND PRIX",
      "HUNGARIAN GRAND PRIX",     "DUTCH GRAND PRIX",         "ITALIAN GRAND PRIX",   "SPANISH GRAND PRIX",
      "AZERBAIJAN GRAND PRIX",    "BAHRAIN GRAND PRIX",       "SINGAPORE GRAND PRIX", "UNITED STATES GRAND PRIX",
      "MEXICO CITY GRAND PRIX",   "SAO PAULO GRAND PRIX",     "LAS VEGAS GRAND PRIX", "QATAR GRAND PRIX",
      "ABU DHABI GRAND PRIX"};
  JsonDocument doc;
  CHECK(!deserializeJson(doc, slurp("fixtures/f1/weekend_qatar_race.json"), DeserializationOption::NestingLimit(20)));
  JsonArrayConst calendar = doc["leagues"][0]["calendar"];
  CHECK_EQ(calendar.size(), std::size(expected));
  for (size_t i = 0; i < std::size(expected); i++) {
    char name[kF1NameMax];
    f1_gp_name(name, sizeof(name), calendar[i]["label"] | "");
    CHECK_STR(name, expected[i]);

    static const int sizes[][2] = {{64, 64}, {128, 64}, {192, 64}, {256, 64}, {128, 128}};
    for (const auto &size : sizes) {
      F1Frame f;
      f.w = size[0];
      f.h = size[1];
      F1PageState ps;
      F1PageIn in;
      in.next_title = name;
      std::string want = expected[i];
      if (f.h == 64 && f.w <= 128) {
        if (want == "SAUDI ARABIAN GRAND PRIX")
          want = "SAUDI ARABIAN GP";
        if (want == "UNITED STATES GRAND PRIX")
          want = "UNITED STATES GP";
        if (f.w == 128 && want == "MEXICO CITY GRAND PRIX")
          want = "MEXICO CITY GP";
      }
      for (bool session : {true, false}) {
        in.next_what = session ? "SPRINT QUALI" : "RACE WEEKEND";
        in.next_when = session ? "FRI 12:30 PM" : "SUN DEC 6";
        in.next_in_s = session ? 180 : -1;
        CHECK(f1_page_draw(f, in, ps) == F1Screen::NEXT);
        check_frame(f, expected[i]);
        // Only a space or the hyphen can break the title across two lines.
        std::string title = f.t[1].s;
        if (strcmp(f.t[2].s, in.next_what) != 0) {
          if (title.empty() || title.back() != '-')
            title += ' ';
          title += f.t[2].s;
        }
        CHECK_EQ(title, want);
      }
    }
  }
}

// Every scene and moment at every size, at this point in the race.
static void draw_all(F1Race &r, const F1Weekend &w, int follow, uint32_t now_ms) {
  static F1PageState ps[5];
  static const int kSizes[5][2] = {{64, 64}, {128, 64}, {256, 64}, {128, 128}, {192, 64}};
  for (int z = 0; z < 5; z++) {
    F1Frame f;
    f.w = kSizes[z][0];
    f.h = kSizes[z][1];
    f.px = g_px;
    F1Director d;
    F1PageIn in;
    in.race = &r;
    in.weekend = &w;
    in.dir = &d;
    in.outline = f1_generic_outline();
    in.follow = follow;
    in.now_ms = now_ms;
    in.live = true;
    in.session = "RACE";
    static const char *const kNames[] = {"track", "ribbon", "battle", "driver", "fly", "order"};
    for (uint8_t s = 0; s <= (uint8_t) F1Scene::COUNT; s++) {
      d.scene = (F1Scene) s;
      f1_page_draw(f, in, ps[z]);
      check_frame(f, kNames[s]);
    }
    static const F1MomentKind kKinds[] = {F1MomentKind::LIGHTS, F1MomentKind::OVERTAKE, F1MomentKind::FINISH};
    for (F1MomentKind k : kKinds)
      for (uint32_t age : {0u, 2500u, 4000u, 6000u, 12000u}) {
        d.playing.kind = k;
        d.playing.pos = 3;
        d.playing.a = r.n > 3 ? r.car[2].id : 0;
        d.playing.b = r.n > 3 ? r.car[3].id : 0;
        for (int i = 0; i < 3 && i < r.n; i++)
          d.playing.podium[i] = r.car[i].id;
        d.play_ms = now_ms - age;
        CHECK(f1_page_draw(f, in, ps[z]) == F1Screen::MOMENT);
        check_frame(f, "moment");
      }
    d.playing = F1Moment{};
    // Between sessions, and a message
    F1PageIn idle;
    idle.next_title = "SAUDI ARABIAN GRAND PRIX";
    idle.next_what = "SPRINT QUALI";
    idle.next_when = "FRI 12:30 PM";
    idle.next_in_s = 3 * 86400 + 5 * 3600;
    CHECK(f1_page_draw(f, idle, ps[z]) == F1Screen::NEXT);
    check_frame(f, "next");
    idle.msg_title = "No race data right now";
    idle.msg_sub = "Trying again";
    CHECK(f1_page_draw(f, idle, ps[z]) == F1Screen::MESSAGE);
    check_frame(f, "message");
  }
}

// ---- The whole race, replayed ----------------------------------------------

struct TapeRow {
  double t;
  std::string kind, id, doc;
};

static std::vector<TapeRow> load_tape() {
  std::string z = slurp("fixtures/f1/qatar_race_tape.jsonl.z");
  size_t n = 0;
  void *p = tinfl_decompress_mem_to_heap(z.data(), z.size(), &n, TINFL_FLAG_PARSE_ZLIB_HEADER);
  std::vector<TapeRow> rows;
  if (p == nullptr)
    return rows;
  std::string all((const char *) p, n);
  free(p);
  size_t at = 0;
  while (at < all.size()) {
    size_t end = all.find('\n', at);
    if (end == std::string::npos)
      end = all.size();
    JsonDocument d;
    if (!deserializeJson(d, all.substr(at, end - at))) {
      TapeRow r;
      r.t = d["t"] | 0.0;
      r.kind = d["k"] | "";
      r.id = d["id"] | "";
      serializeJson(d["d"], r.doc);
      rows.push_back(r);
    }
    at = end + 1;
  }
  return rows;
}

static void test_replay() {
  std::vector<TapeRow> tape = load_tape();
  CHECK(tape.size() > 3000);
  if (tape.empty())
    return;
  F1Weekend w;
  std::string doc = slurp("fixtures/f1/weekend_qatar_race.json");
  StrSource src(doc);
  parse_f1_weekend_from(src, kRaceNow, w);

  // The latest document of each kind at the replay's time, as a panel's
  // round would read it.
  std::string order_doc, status_doc;
  std::vector<std::pair<uint32_t, std::string>> stats;
  auto stat_of = [&](uint32_t id) -> const std::string * {
    for (auto &s : stats)
      if (s.first == id)
        return &s.second;
    return nullptr;
  };
  F1Race r;
  f1_begin(r, 401839142, F1Kind::RACE);
  size_t k = 0;
  int lights = 0, finish = 0, overtakes = 0, gap_bad = 0, rounds = 0;
  // Lapped rows showing more laps down than a lapped row below them, and
  // reads whose laps down aren't ESPN's behindLaps from that read
  int down_bad = 0, down_rows = 0, behind_bad = 0, behind_reads = 0;
  uint32_t last_ok_ms = 0;
  uint32_t podium[3]{};
  int follow_idx = -1;
  const uint8_t scenes = kF1AllScenes;
  uint32_t first_lap_len = 0;
  for (double t = 0; t <= tape.back().t + 20; t += kF1RoundMs / 1000.0) {
    while (k < tape.size() && tape[k].t <= t) {
      const TapeRow &row = tape[k++];
      if (row.kind == "order")
        order_doc = row.doc;
      else if (row.kind == "status")
        status_doc = row.doc;
      else {
        const uint32_t id = (uint32_t) atol(row.id.c_str());
        bool had = false;
        for (auto &s : stats)
          if (s.first == id) {
            s.second = row.doc;
            had = true;
          }
        if (!had)
          stats.push_back({id, row.doc});
      }
    }
    if (order_doc.empty() || status_doc.empty())
      continue;
    const uint32_t now_ms = (uint32_t) (t * 1000) + 1;
    rounds++;
    F1Status st;
    StrSource ss(status_doc);
    CHECK(parse_f1_status_from(ss, st));
    F1Order o;
    StrSource so(order_doc);
    CHECK(parse_f1_order_from(so, o));
    const uint32_t follow = 5579;  // NOR
    // The panel's path: rounds 10 s apart never leave a moment out
    CHECK_EQ((int) f1_apply_round(r, st, o, &w, now_ms, last_ok_ms, follow), 0);
    last_ok_ms = now_ms;
    follow_idx = f1_index_of(r, "NOR");
    uint32_t ids[kF1StatReads];
    const uint8_t n = f1_pick_reads(r, scenes, follow_idx, now_ms, ids, kF1StatReads);
    CHECK(n <= kF1StatReads);
    for (uint8_t i = 0; i < n; i++) {
      const std::string *sd = stat_of(ids[i]);
      if (sd == nullptr)
        continue;
      F1Stat x;
      StrSource sx(*sd);
      if (parse_f1_stat_from(sx, x)) {
        f1_apply_stat(r, ids[i], x, now_ms);
        const F1Car *c = f1_find(r, ids[i]);
        if (x.behind >= 0 && x.gap_ms < 0 && c != nullptr && c != &r.car[0]) {
          behind_reads++;
          if ((int) f1_laps_down(r, (uint8_t) (c - r.car)) != x.behind)
            behind_bad++;
        }
      }
    }
    uint8_t most = 0, most_i = 0;
    for (uint8_t i = 1; i < r.n; i++) {
      const uint8_t down = f1_laps_down(r, i);
      if (r.car[i].out || down == 0)
        continue;
      down_rows++;
      if (down < most) {
        down_bad++;
        printf("replay: tape %.0f s, %s +%uL above %s +%uL\n", t, r.car[most_i].code, (unsigned) most, r.car[i].code,
               (unsigned) down);
      }
      if (down > most) {
        most = down;
        most_i = i;
      }
    }
    // No row shows a gap smaller than a row above it
    int32_t floor = 0;
    for (uint8_t i = 1; i < r.n; i++) {
      const int32_t g = f1_gap(r, i);
      if (g < 0)
        continue;
      if (g < floor)
        gap_bad++;
      floor = g;
    }
    if (rounds % 6 == 0)
      draw_all(r, w, follow_idx, now_ms);
    if (first_lap_len == 0 && r.lap >= 3)
      first_lap_len = r.lap_len_ms;
    while (r.nm > 0) {
      const F1Moment &m = r.moment[0];
      if (m.kind == F1MomentKind::LIGHTS)
        lights++;
      if (m.kind == F1MomentKind::FINISH) {
        finish++;
        memcpy(podium, m.podium, sizeof(podium));
      }
      if (m.kind == F1MomentKind::OVERTAKE) {
        overtakes++;
        CHECK(m.pos <= 5 || m.a == follow || m.b == follow);
        CHECK(m.a != m.b);
      }
      f1_pop_moment(r);
    }
  }
  printf("replay: %d rounds, %d overtakes told, %d frames drawn, %d 5x8 signs checked\n", rounds, overtakes, frames_drawn,
         signs_drawn);
  CHECK(signs_drawn > 0);
  CHECK_EQ(lights, 1);
  CHECK_EQ(finish, 1);
  // The result: Antonelli, Russell, Piastri (the recorded final order)
  CHECK_EQ(podium[0], 5829u);
  CHECK_EQ(podium[1], 5503u);
  CHECK_EQ(podium[2], 5752u);
  CHECK(overtakes >= 3);  // three lead changes alone, laps 33 to 39
  CHECK_EQ(gap_bad, 0);
  // No +2L above a +1L, the leader's new laps included (1,025 of the tape's
  // statistics carry behindLaps; a lapped row shows at almost every round)
  printf("replay: %d lapped rows, %d out of order; %d reads with behindLaps, %d shown otherwise\n", down_rows, down_bad,
         behind_reads, behind_bad);
  CHECK(down_rows > 2000);
  CHECK_EQ(down_bad, 0);
  CHECK(behind_reads > 1000);
  CHECK_EQ(behind_bad, 0);
  CHECK_EQ((int) r.lap, 57);
  CHECK(r.state == F1State::POST);
  // Qatar's laps ran 84 to 95 s; ESPN's lap number moves a round late at most.
  CHECK(r.lap_len_ms >= 70000 && r.lap_len_ms <= 110000);
  // The three retirements (recorded laps: Lindblad 12, Stroll 26, Alonso 36)
  // and nobody else.
  int outs = 0;
  for (uint8_t i = 0; i < r.n; i++)
    if (r.car[i].out) {
      outs++;
      CHECK(r.car[i].id == 5855 || r.car[i].id == 4775 || r.car[i].id == 348);
    }
  CHECK_EQ(outs, 3);
  // Every driver has been read
  for (uint8_t i = 0; i < r.n; i++)
    CHECK(r.car[i].stat_ms != 0);
}

// ---- Reads, battle, Director ------------------------------------------------

static F1Race field(uint8_t n) {
  F1Race r;
  f1_begin(r, 1, F1Kind::RACE);
  r.state = F1State::IN;
  r.lap = 10;
  r.n = n;
  for (uint8_t i = 0; i < n; i++) {
    F1Car &c = r.car[i];
    c.id = 100 + i;
    c.order = i + 1;
    snprintf(c.code, sizeof(c.code), "C%02u", (unsigned) i);
  }
  return r;
}

static void read_all(F1Race &r, uint32_t now_ms, const int32_t *gaps) {
  for (uint8_t i = 0; i < r.n; i++) {
    F1Stat s;
    s.gap_ms = gaps[i];
    s.place = r.car[i].order;
    s.laps = 9;
    f1_apply_stat(r, r.car[i].id, s, now_ms);
  }
}

static void test_reads() {
  F1Race r = field(20);
  uint32_t ids[kF1Cars];
  // Nothing read: running order first, the leader (gap always 0) last. A
  // round reads the whole 20-car field.
  uint8_t n = f1_pick_reads(r, kF1AllScenes, -1, 1000, ids, kF1StatReads);
  CHECK_EQ((int) n, 20);
  CHECK_EQ(ids[0], 101u);
  CHECK_EQ(ids[1], 102u);
  n = f1_pick_reads(r, kF1AllScenes, -1, 1000, ids, 20);
  CHECK_EQ(ids[19], 100u);
  // The driver whose reply was cut off last round goes last, after the
  // leader, so the next round starts with the one after it
  n = f1_pick_reads(r, kF1AllScenes, -1, 1000, ids, 20, 101);
  CHECK_EQ(ids[0], 102u);
  CHECK_EQ(ids[18], 100u);
  CHECK_EQ(ids[19], 101u);
  // The same for one stopped at the round's time limit, whose link still
  // trickled: 102's reply is too slow to finish in 90 s
  ReadPace pace(0);
  pace.set_limit(0, 90 * 1000);
  CHECK(pace.ask(90 * 1000, 1024) == 0);
  CHECK(f1_round_stops(false, 200, pace.cut()));
  n = f1_pick_reads(r, kF1AllScenes, -1, 1000, ids, 20, pace.cut() ? 102 : 0);
  CHECK_EQ(ids[0], 101u);
  CHECK_EQ(ids[1], 103u);
  CHECK_EQ(ids[19], 102u);
  // Your driver only: just the driver and the cars either side
  n = f1_pick_reads(r, 1 << (uint8_t) F1Scene::DRIVER, 8, 1000, ids, kF1StatReads);
  CHECK_EQ((int) n, 3);
  CHECK(ids[0] >= 107 && ids[0] <= 109 && ids[2] >= 107 && ids[2] <= 109);
  // Battle cam only: the top 10 at most
  n = f1_pick_reads(r, 1 << (uint8_t) F1Scene::BATTLE, -1, 1000, ids, 20);
  CHECK_EQ((int) n, 10);
  // Not a race: the battle cam reads nobody
  r.kind = F1Kind::QUALI;
  n = f1_pick_reads(r, 1 << (uint8_t) F1Scene::BATTLE, -1, 1000, ids, 20);
  CHECK_EQ((int) n, 0);
  r.kind = F1Kind::RACE;
  // Everyone read once; the oldest reads come back first, the followed
  // driver's three sooner than the rest
  int32_t gaps[20];
  for (int i = 0; i < 20; i++)
    gaps[i] = i == 0 ? -1 : i * 1500;
  read_all(r, 10000, gaps);
  for (uint8_t i = 0; i < 7; i++) {
    F1Stat s;
    s.gap_ms = gaps[i];
    s.place = r.car[i].order;
    s.laps = 9;
    f1_apply_stat(r, r.car[i].id, s, 40000);
  }
  n = f1_pick_reads(r, kF1AllScenes, 15, 50000, ids, 7);
  bool has_follow = false, has_fresh = false;
  for (uint8_t i = 0; i < n; i++) {
    has_follow = has_follow || ids[i] == 115;
    has_fresh = has_fresh || ids[i] < 107;
  }
  CHECK(has_follow);
  CHECK(!has_fresh);
  // An out car isn't read again within kF1OutReadMs of its last read (10 s
  // in), and is from then on
  r.car[19].out = true;
  n = f1_pick_reads(r, kF1AllScenes, -1, 10000 + kF1OutReadMs - 1, ids, 20);
  for (uint8_t i = 0; i < n; i++)
    CHECK(ids[i] != 119);

  // A car that stood in the garage three laps and goes back out: marked out
  // on lap 12, still read now and then, and racing again once its laps move
  {
    F1Race g = field(20);
    g.state = F1State::IN;
    g.lap = 9;
    F1Stat st;
    st.place = 20;
    st.laps = 8;
    f1_apply_stat(g, 119, st, 1000);
    CHECK(!g.car[19].out);
    g.lap = 12;
    f1_apply_stat(g, 119, st, 30000);
    CHECK(g.car[19].out);
    bool again = false;
    for (uint32_t t = 30000; t <= 30000 + 60000 && !again; t += kF1RoundMs) {
      const uint8_t k = f1_pick_reads(g, kF1AllScenes, -1, t, ids, kF1StatReads);
      for (uint8_t i = 0; i < k; i++)
        again = again || ids[i] == 119;
    }
    CHECK(again);
    g.lap = 13;
    st.laps = 9;
    f1_apply_stat(g, 119, st, 95000);
    CHECK(!g.car[19].out);
  }
}

// Every F1 read is under the site or core root, so a bench build that moves
// them at runtime moves F1 too, and ESPN's own roots give ESPN's URLs.
static void test_urls() {
  char url[160];
  f1_weekend_url(url, sizeof(url));
  CHECK_STR(url, "https://site.api.espn.com/apis/site/v2/sports/racing/f1/scoreboard");
  f1_url(url, sizeof(url), 0, 600057396, 401839142);
  CHECK_STR(url, "https://sports.core.api.espn.com/v2/sports/racing/leagues/f1/events/600057396/competitions/401839142");
  f1_url(url, sizeof(url), 1, 600057396, 401839142);
  CHECK_STR(url,
            "https://sports.core.api.espn.com/v2/sports/racing/leagues/f1/events/600057396/competitions/401839142/status");
  f1_url(url, sizeof(url), 2, 600057396, 401839142, 4665);
  CHECK_STR(url, "https://sports.core.api.espn.com/v2/sports/racing/leagues/f1/events/600057396/competitions/401839142/"
                 "competitors/4665/statistics");

  set_site_root("http://192.168.1.103:8743/apis/site/v2/sports/");
  set_core_root("http://192.168.1.103:8743/v2/sports/");
  f1_weekend_url(url, sizeof(url));
  CHECK_STR(url, "http://192.168.1.103:8743/apis/site/v2/sports/racing/f1/scoreboard");
  f1_url(url, sizeof(url), 0, 600057396, 401839142);
  CHECK_STR(url, "http://192.168.1.103:8743/v2/sports/racing/leagues/f1/events/600057396/competitions/401839142");
  f1_url(url, sizeof(url), 1, 600057396, 401839142);
  CHECK_STR(url, "http://192.168.1.103:8743/v2/sports/racing/leagues/f1/events/600057396/competitions/401839142/status");
  f1_url(url, sizeof(url), 2, 600057396, 401839142, 4665);
  CHECK_STR(url, "http://192.168.1.103:8743/v2/sports/racing/leagues/f1/events/600057396/competitions/401839142/"
                 "competitors/4665/statistics");

  // The longest read, with ids at their widest, fits the 160 bytes the
  // fetch task gives it under ESPN's core root.
  set_site_root("https://site.api.espn.com/apis/site/v2/sports/");
  set_core_root("https://sports.core.api.espn.com/v2/sports/");
  f1_url(url, sizeof(url), 2, 4294967295u, 4294967295u, 4294967295u);
  CHECK(strlen(url) < sizeof(url) - 1);
  CHECK(strstr(url, "/statistics") != nullptr);
}

// Orders at random, with cars that join, drop out and share a place: each
// car keeps what was read for it, and ties go by the document's order.
static void test_order_in_place() {
  uint32_t seed = 7;
  auto rnd = [&seed](uint32_t n) { return (seed = seed * 1103515245u + 12345u) / 65536u % n; };
  static F1Race r;
  f1_begin(r, 5, F1Kind::RACE);
  std::vector<uint32_t> field;
  for (int round = 0; round < 2000; round++) {
    F1Order o;
    std::vector<std::pair<int, uint32_t>> want;
    for (uint32_t id = 1; id <= 30 && o.n < kF1Cars; id++) {
      const uint32_t car = 1 + (id * 7 + (uint32_t) round / 50) % 30;
      if (rnd(8) == 0)
        continue;
      F1Entry &e = o.e[o.n++];
      e.id = car;
      e.order = (uint8_t) (round % 5 == 0 ? 0 : rnd(20));
      e.grid = (uint8_t) rnd(20);
      snprintf(e.num, sizeof(e.num), "%u", (unsigned) car);
      want.push_back({e.order != 0 ? e.order : 100 + (e.grid != 0 ? e.grid : 99), car});
    }
    std::stable_sort(want.begin(), want.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    std::vector<uint32_t> now;
    for (const auto &x : want)
      now.push_back(x.second);
    const bool moved = f1_apply_order(r, o, nullptr, 1000);
    CHECK_EQ(moved, now != field);
    CHECK_EQ((size_t) r.n, now.size());
    for (size_t i = 0; i < now.size(); i++) {
      F1Car &c = r.car[i];
      CHECK_EQ(c.id, now[i]);
      const bool had = std::find(field.begin(), field.end(), c.id) != field.end();
      CHECK_EQ(c.stat_ms, had ? c.id * 10 : 0u);  // what its own read left, or a new car's nothing
      c.stat_ms = c.id * 10;
      CHECK_STR(c.code, c.num);
    }
    for (size_t i = r.n; i < kF1Cars; i++)
      CHECK_EQ(r.car[i].id, 0u);
    field = now;
  }
}

// Another series is read at its own address, with ids too long for 32 bits,
// and one that sends no session types has a race, not a session it skips.
static void test_second_series() {
  static const RacingSeries kOther{"other-cup", "OTHER", false, false, 60000, 300000, 5 * 3600};
  char url[160];
  f1_weekend_url(url, sizeof(url), kOther);
  CHECK_STR(url, "https://site.api.espn.com/apis/site/v2/sports/racing/other-cup/scoreboard");
  f1_url(url, sizeof(url), 1, 202602150001ull, 202602150002ull, 0, kOther);
  CHECK_STR(url, "https://sports.core.api.espn.com/v2/sports/racing/leagues/other-cup/events/202602150001/competitions/"
                 "202602150002/status");

  const std::string doc =
      "{\"events\":[{\"id\":\"202602150001\",\"name\":\"Daytona 500\",\"competitions\":[{\"id\":\"202602150002\","
      "\"date\":\"2026-02-15T18:30Z\",\"status\":{\"type\":{\"state\":\"post\"}}}]}]}";
  const int64_t start = 1771180200;
  StrSource src(doc), f1(doc);
  F1Weekend w;
  CHECK(parse_f1_weekend_from(src, start, w, kOther));
  CHECK(w.series == &kOther);
  CHECK(w.event == 202602150001ull);
  CHECK(w.ns == 1 && w.s[0].comp == 202602150002ull && w.s[0].kind == F1Kind::RACE);
  CHECK_STR(w.name, "DAYTONA 500");
  // Its result stays up as long as the series says
  CHECK(f1_active(w, start + 5 * 3600 - 1) == 0);
  CHECK(f1_active(w, start + 5 * 3600) == -1);
  // F1 rules on the same document: no type is no race, and three hours
  F1Weekend v;
  CHECK(parse_f1_weekend_from(f1, start, v));
  CHECK(v.series == &kF1Series && v.s[0].kind == F1Kind::OTHER);
  CHECK(f1_active(v, start + 3 * 3600 - 1) == 0);
  CHECK(f1_active(v, start + 3 * 3600) == -1);
  // Its rounds and how old one may get
  CHECK_EQ(f1_round_every(false, kOther), 60000u);
  CHECK_EQ(f1_round_every(true, kOther), 60000u);  // its order can move after the finish
  CHECK(f1_fresh(false, 1000, 1000 + 299999, kOther) && !f1_fresh(false, 1000, 1000 + 300000, kOther));
  // A race of 267 laps
  const std::string late = "{\"period\":267,\"type\":{\"state\":\"in\"}}";
  StrSource ls(late);
  F1Status st;
  CHECK(parse_f1_status_from(ls, st) && st.lap == 267);
  // Its cars count laps past 250, and a car that stops there is out
  const std::string laps =
      "{\"splits\":{\"categories\":[{\"stats\":[{\"name\":\"lapsCompleted\",\"value\":266.0}]}]}}";
  StrSource lp(laps);
  F1Stat x;
  CHECK(parse_f1_stat_from(lp, x) && x.laps == 266);
  F1Race r;
  f1_begin(r, 1, F1Kind::RACE);
  F1Order o;
  o.n = 2;
  for (uint8_t i = 0; i < 2; i++) {
    o.e[i].id = i + 1;
    o.e[i].order = i + 1;
  }
  f1_apply_order(r, o, nullptr, 1000);
  r.state = F1State::IN;
  r.lap = 267;
  CHECK_EQ((int) f1_leader_laps(r), 266);
  f1_apply_stat(r, 1, x, 1000);
  f1_apply_stat(r, 2, x, 1000);
  CHECK_EQ((int) f1_leader_laps(r), 266);
  CHECK(!r.car[0].out && !r.car[1].out && r.car[1].down == 0);
  r.lap = 267 + kF1OutLaps;
  F1Stat lead = x;
  lead.laps = 266 + kF1OutLaps;
  f1_apply_stat(r, 1, lead, 2000);
  f1_apply_stat(r, 2, x, 2000);
  CHECK(!r.car[0].out && r.car[1].out && r.car[1].down == kF1OutLaps);
  // An id sent as a number keeps all twelve digits
  const std::string num = "{\"events\":[{\"id\":202602150001,\"name\":\"Daytona 500\",\"competitions\":[{\"id\":202602150002,"
                          "\"date\":\"2026-02-15T18:30Z\",\"status\":{\"type\":{\"state\":\"post\"}}}]}]}";
  StrSource ns(num);
  F1Weekend u;
  CHECK(parse_f1_weekend_from(ns, start, u, kOther));
  CHECK(u.event == 202602150001ull && u.s[0].comp == 202602150002ull);
}

// A round's 22 statistics reads each keep their own bit, so every one that
// read is applied (an 8-bit mask dropped the 9th onward).
static void test_stat_mask() {
  CHECK(kF1StatReads >= 22);
  F1StatMask m = 0;
  for (uint8_t i = 0; i < kF1StatReads; i++) {
    CHECK(!f1_stat_read(m, i));
    f1_stat_mark(m, i);
    CHECK(f1_stat_read(m, i));
    CHECK_EQ((int) f1_stat_count(m, kF1StatReads), (int) i + 1);
  }
  CHECK_EQ((int) f1_stat_count(m, kF1StatReads), (int) kF1StatReads);
  // Out of range marks nothing
  F1StatMask z = 0;
  f1_stat_mark(z, kF1StatReads);
  CHECK_EQ(z, 0u);
  CHECK(!f1_stat_read(m, kF1StatReads));
  // Only the reads that worked count: every other one of 22
  F1StatMask half = 0;
  for (uint8_t i = 0; i < kF1StatReads; i += 2)
    f1_stat_mark(half, i);
  CHECK_EQ((int) f1_stat_count(half, kF1StatReads), (int) (kF1StatReads + 1) / 2);
  CHECK(f1_stat_read(half, 20));
  CHECK(!f1_stat_read(half, 21));

  // A whole round on the 22-car Qatar field: every driver's statistics read
  // reaches the race, the 9th to the 22nd too.
  F1Race r = field(22);
  uint32_t ids[kF1StatReads];
  const uint8_t n = f1_pick_reads(r, kF1AllScenes, -1, 1000, ids, kF1StatReads);
  CHECK_EQ((int) n, 22);
  F1StatMask ok = 0;
  F1Stat st[kF1StatReads];
  for (uint8_t i = 0; i < n; i++) {
    st[i].gap_ms = 1000 * (int32_t) i + 500;
    st[i].laps = 9;
    f1_stat_mark(ok, i);
  }
  for (uint8_t i = 0; i < n; i++)
    if (f1_stat_read(ok, i))
      f1_apply_stat(r, ids[i], st[i], 2000);
  uint8_t fresh = 0;
  for (uint8_t i = 0; i < r.n; i++)
    fresh += r.car[i].stat_ms == 2000 ? 1 : 0;
  CHECK_EQ((int) fresh, 22);
}

// When a round slows the next one down (the panel's backoff), and when it
// stops reading.
static void test_round_rules() {
  // All read: no backoff
  CHECK(!f1_round_failed(true, true, false, 22, 22));
  // A few drivers missed: not a failure
  CHECK(!f1_round_failed(true, true, false, 22, 11));
  // ESPN refused driver reads: the order and status alone don't keep the
  // rounds coming every 10 s
  CHECK(f1_round_failed(true, true, false, 22, 0));
  CHECK(f1_round_failed(true, true, false, 22, 10));
  CHECK(f1_round_failed(true, true, false, 1, 0));
  // Any refusal in the round backs off, even with every read in
  CHECK(f1_round_failed(true, true, true, 22, 22));
  // The order or status failing, as before
  CHECK(f1_round_failed(false, true, false, 0, 0));
  CHECK(f1_round_failed(true, false, false, 22, 22));
  // A round with no drivers to read (none picked)
  CHECK(!f1_round_failed(true, true, false, 0, 0));

  // Stops after a refusal or no answer; goes on after a 404 or a 500
  CHECK(f1_round_stops(true, 429));
  CHECK(f1_round_stops(true, 403));
  CHECK(f1_round_stops(false, 0));
  CHECK(f1_round_stops(false, -1));
  CHECK(!f1_round_stops(false, 404));
  CHECK(!f1_round_stops(false, 500));
  CHECK(!f1_round_stops(false, 200));
  // A reply cut off (its timeout, a dropped connection) stops the round too
  CHECK(f1_round_stops(false, 200, true));
  CHECK(!f1_round_stops(false, 200, false));  // a whole reply that didn't parse

  // The backoff a refused round starts is the refusal's: 5 minutes at least
  Backoff b;
  const uint32_t wait = b.fail(true, 0, 12345);
  CHECK(wait >= kThrottleBaseMs / 2);
  CHECK(b.throttled);
}

static void test_gap_rules() {
  F1Race r = field(5);
  int32_t gaps[5] = {-1, 1000, 3000, 2500, 6000};
  read_all(r, 1000, gaps);
  CHECK_EQ(f1_gap(r, 0), 0);
  CHECK_EQ(f1_gap(r, 1), 1000);
  CHECK_EQ(f1_gap(r, 2), 3000);
  CHECK_EQ(f1_gap(r, 3), -1);  // smaller than the car ahead's: blank
  CHECK_EQ(f1_gap(r, 4), 6000);
  // The driver's own place disagrees with the order: blank
  r.car[4].place = 3;
  CHECK_EQ(f1_gap(r, 4), -1);
  // Never read: blank
  F1Race u = field(3);
  CHECK_EQ(f1_gap(u, 1), -1);
  CHECK_EQ(f1_gap(u, 9), -1);
  // Lapped: no gap, laps down from the leader's laps
  F1Race l = field(3);
  int32_t lg[3] = {-1, 2000, -1};
  read_all(l, 1000, lg);
  F1Stat s;
  s.laps = 7;
  s.place = 3;
  f1_apply_stat(l, 102, s, 2000);
  CHECK_EQ((int) f1_laps_down(l, 2), 2);
  CHECK_EQ((int) f1_laps_down(l, 1), 0);
}

// A lapped car's laps down are as of its own read: the leader's new lap
// can't add one before the car is read again.
static void test_laps_down_reads() {
  F1Race r = field(3);  // on lap 10: 9 laps done
  auto read = [&](uint8_t i, uint8_t laps, int32_t gap, int8_t behind, uint32_t now_ms) {
    F1Stat s;
    s.laps = laps;
    s.gap_ms = gap;
    s.behind = behind;
    s.place = r.car[i].order;
    f1_apply_stat(r, r.car[i].id, s, now_ms);
  };
  // A round reads the leader last. Car 2 is a lap down, and ESPN gives no
  // behindLaps: the leader's 9 laps (the race's lap less one) less its 8.
  read(2, 8, -1, -1, 1000);
  read(1, 9, 2000, -1, 1000);
  read(0, 9, -1, -1, 1000);
  CHECK_EQ((int) f1_laps_down(r, 2), 1);
  // The next round: the leader has started lap 11 (10 done), read after car
  // 2, which hasn't crossed the line yet. Still one lap down, not two.
  read(2, 8, -1, -1, 11000);
  read(1, 9, 2100, -1, 11000);
  read(0, 10, -1, -1, 11000);
  CHECK_EQ((int) f1_laps_down(r, 2), 1);
  // Car 2 crosses the line: 10 less 9
  read(2, 9, -1, -1, 21000);
  CHECK_EQ((int) f1_laps_down(r, 2), 1);
  // ESPN's own behindLaps wins over the leader's laps: one lap down with
  // two laps between the counts (the leader read since), and one lap down
  // on the leader's count just after car 2 crosses the line ahead of it on
  // the road (Qatar 2026, Albon on 31 laps to the leader's 31, behindLaps 1)
  read(0, 11, -1, -1, 31000);
  read(2, 9, -1, 1, 41000);
  CHECK_EQ((int) f1_laps_down(r, 2), 1);
  read(2, 11, -1, 1, 51000);
  CHECK_EQ((int) f1_laps_down(r, 2), 1);
  // Two laps down, as ESPN says
  read(2, 9, -1, 2, 61000);
  CHECK_EQ((int) f1_laps_down(r, 2), 2);
  // Back on the lead lap with a gap: none, whatever the last read said
  read(2, 11, 5000, -1, 71000);
  CHECK_EQ((int) f1_laps_down(r, 2), 0);
  // ESPN's figure past what a car can be: the leader's laps instead
  F1Stat odd;
  const std::string odd_doc = "{\"splits\":{\"categories\":[{\"stats\":[{\"name\":\"lapsCompleted\",\"value\":9.0},"
                              "{\"name\":\"behindLaps\",\"value\":120.0}]}]}}";
  StrSource so(odd_doc);
  CHECK(parse_f1_stat_from(so, odd));
  CHECK_EQ((int) odd.behind, -1);
  f1_apply_stat(r, r.car[2].id, odd, 81000);
  CHECK_EQ((int) f1_laps_down(r, 2), 2);
  // The leader itself: none
  CHECK_EQ((int) f1_laps_down(r, 0), 0);
}

static void test_battle() {
  F1Race r = field(12);
  int32_t gaps[12] = {-1, 5000, 5800, 9000, 9300, 20000, 21000, 30000, 31000, 40000, 40100, 50000};
  read_all(r, 1000, gaps);
  // 3 and 4 (0.3 s) are closest; 9 and 10 (0.1 s) are outside the top 10
  CHECK_EQ(f1_pick_battle(r, 1000), 3);
  // Kept while still a pair, even when another gets closer
  r.car[2].gap_ms = 5100;
  CHECK_EQ(f1_pick_battle(r, 5000), 3);
  // After the hold, the closer pair
  CHECK_EQ(f1_pick_battle(r, 1000 + kF1BattleHoldMs + 1), 1);
  // No gaps: none
  F1Race u = field(5);
  CHECK_EQ(f1_pick_battle(u, 0), -1);
}

// The track map outlines the cars its text names, the leader in gold and
// the followed driver in white, whatever is drawn around them: the leader's
// teammate right behind it in the same colour, a car close ahead of the
// followed one. Other cars get no outline. Following the leader, its
// outline stays gold.
static void test_track_outlines() {
  F1Race r = field(8);
  r.kind = F1Kind::RACE;
  r.lap_len_ms = 84000;
  r.lap_ms = 1000;
  // 0 and 1 are teammates 3 s apart; 4 is followed, with 3 half a second ahead
  int32_t gaps[8] = {-1, 3000, 12000, 20000, 20500, 30000, 40000, 50000};
  read_all(r, 1000, gaps);
  const uint32_t kTeam = 0x27F4D2;
  const uint32_t rgb[8] = {kTeam, kTeam, 0xE8002D, 0xFF8000, 0x3671C6, 0x229971, 0xB6BABD, 0x64C4FF};
  for (uint8_t i = 0; i < 8; i++)
    r.car[i].rgb = rgb[i];
  F1Weekend w;
  F1Director d;
  d.scene = F1Scene::TRACK;
  for (int wide = 0; wide < 2; wide++) {
    F1PageState ps;
    F1Frame f;
    f.w = wide ? 128 : 64;
    f.h = 64;
    f.px = g_px;
    F1PageIn in;
    in.race = &r;
    in.weekend = &w;
    in.dir = &d;
    in.outline = f1_generic_outline();
    in.follow = 4;
    in.now_ms = 30000;
    in.live = true;
    in.session = "RACE";
    CHECK(f1_draw(f, in, ps) == F1Screen::SCENE);
    auto at = [&](int x, int y) { return g_px[y * f.w + x]; };
    const F1PageState *cur = &ps;
    auto outlined = [&](uint8_t i, uint32_t rgb) {
      const uint16_t c = f1_565(rgb);
      int x, y;
      cur->fit.at(cur->car[i].frac, x, y);
      x += cur->car[i].dx;  // a car beside the one ahead is drawn off the line
      y += cur->car[i].dy;
      int n = 0;
      for (int k = -2; k <= 2; k++)
        n += (at(x + k, y - 2) == c) + (at(x + k, y + 2) == c) +
             (k > -2 && k < 2) * ((at(x - 2, y + k) == c) + (at(x + 2, y + k) == c));
      const bool dot = at(x, y) == f1_565(r.car[i].rgb);
      CHECK(dot);
      return n;
    };
    CHECK_EQ(outlined(0, kF1Gold), 16);   // the leader
    CHECK_EQ(outlined(0, kF1White), 0);
    CHECK_EQ(outlined(4, kF1White), 16);  // the followed driver, over the car ahead
    CHECK_EQ(outlined(4, kF1Gold), 0);
    CHECK_EQ(outlined(1, kF1White), 0);   // the leader's teammate
    CHECK_EQ(outlined(1, kF1Gold), 0);
    CHECK_EQ(outlined(2, kF1White), 0);
    // Following the leader: one outline, gold
    F1PageState ps2;
    in.follow = 0;
    CHECK(f1_draw(f, in, ps2) == F1Screen::SCENE);
    cur = &ps2;
    CHECK_EQ(outlined(0, kF1Gold), 16);
    CHECK_EQ(outlined(0, kF1White), 0);
  }
}

// A car on top of the car ahead steps 3 px off the racing line, stays off
// until the two are more than 5 px apart, and stays on the line when the
// step would land within 2 px of another stretch of the circuit. Spots
// below are worked out by hand from each outline fitted into the 128x64
// map's box (1, 1, 62 by 62).
static void test_track_split() {
  F1Weekend w;
  F1Director d;
  d.scene = F1Scene::TRACK;
  const uint32_t kTeam = 0x27F4D2, kOther = 0xE8002D;
  // Settle the glide on fixed gaps, then return the frame's state
  auto run = [&](F1Race &r, const F1Outline &o, uint32_t now, F1PageState &ps) {
    F1Frame f;
    f.w = 128;
    f.h = 64;
    f.px = g_px;
    F1PageIn in;
    in.race = &r;
    in.weekend = &w;
    in.dir = &d;
    in.outline = o;
    in.follow = -1;
    in.now_ms = now;
    in.live = true;
    in.session = "RACE";
    for (int k = 0; k < 40; k++)
      f1_draw(f, in, ps);
  };
  auto px = [](int x, int y) { return g_px[y * 128 + x]; };
  // A square, run clockwise on the panel from its top left corner: the top
  // straight is row 1, x 1 to 62, 244 px a lap. The leader an eighth of a
  // lap in sits at x 32 (31.5 rounded); its teammate 330 ms behind on an
  // 80 s lap is 1 px back, at x 30 (30.49).
  static const uint8_t kSquare[][2] = {{0, 0}, {255, 0}, {255, 255}, {0, 255}};
  F1Outline sq;
  sq.pt = kSquare;
  sq.n = 4;
  F1Race r = field(3);
  r.kind = F1Kind::RACE;
  r.lap_len_ms = 80000;
  r.lap_ms = 1000;
  r.car[0].rgb = kTeam;
  r.car[1].rgb = kTeam;
  r.car[2].rgb = kOther;
  const uint32_t now = 11000;  // the leader 10 s into the lap: an eighth
  int32_t near[3] = {-1, 330, 40000};
  read_all(r, 1000, near);
  F1PageState ps;
  run(r, sq, now, ps);
  // Outward is off the panel's map (row -2), so it steps inside, to row 4
  CHECK_EQ((int) ps.car[1].side, -1);
  CHECK_EQ((int) ps.car[1].dx, 0);
  CHECK_EQ((int) ps.car[1].dy, 3);
  CHECK_EQ(px(30, 4), f1_565(kTeam));  // two dots: the teammate's own
  CHECK_EQ(px(30, 5), f1_565(kTeam));
  CHECK_EQ(px(32, 1), f1_565(kTeam));  // and the leader's
  CHECK_EQ((int) ps.car[0].dx + ps.car[0].dy, 0);  // the leader never moves
  CHECK_EQ((int) ps.car[2].side, 0);
  // 1000 ms back (x 28, 4 px apart): still beside, the hold
  int32_t mid[3] = {-1, 1000, 40000};
  read_all(r, 2000, mid);
  run(r, sq, now, ps);
  CHECK_EQ((int) ps.car[1].dy, 3);
  // 2000 ms back (x 25, 7 px apart): back on the line
  int32_t far[3] = {-1, 2000, 40000};
  read_all(r, 3000, far);
  run(r, sq, now, ps);
  CHECK_EQ((int) ps.car[1].side, 0);
  CHECK_EQ((int) ps.car[1].dy, 0);
  // Closing to 4 px again from there: on the line, it splits only under 3
  read_all(r, 4000, mid);
  run(r, sq, now, ps);
  CHECK_EQ((int) ps.car[1].side, 0);
  CHECK_EQ((int) ps.car[1].dy, 0);
  // Three in a row: a third car 990 ms back (x 28) sits on the second (x 30).
  // Outside is off the map and inside (28, 4) is on the second car's dot,
  // so it stays on the line: three dots, (32, 1), (30, 4) and (28, 1).
  F1Race t3 = field(3);
  t3.kind = F1Kind::RACE;
  t3.lap_len_ms = 80000;
  t3.lap_ms = 1000;
  for (uint8_t i = 0; i < 3; i++)
    t3.car[i].rgb = kTeam;
  int32_t row3[3] = {-1, 330, 990};
  read_all(t3, 1000, row3);
  F1PageState ps3;
  run(t3, sq, now, ps3);
  CHECK_EQ((int) ps3.car[1].dy, 3);
  CHECK((int) ps3.car[2].side != 0);
  CHECK_EQ((int) ps3.car[2].dx, 0);
  CHECK_EQ((int) ps3.car[2].dy, 0);
  CHECK_EQ(px(28, 1), f1_565(kTeam));
  CHECK_EQ(px(30, 4), f1_565(kTeam));
  // Not a race (qualifying): never off the line
  F1Race q = r;
  q.kind = F1Kind::QUALI;
  read_all(q, 5000, near);
  F1PageState psq;
  run(q, sq, now, psq);
  CHECK_EQ((int) psq.car[1].side, 0);
  CHECK_EQ((int) psq.car[1].dy, 0);

  // The guard: a zigzag whose straights fit 0.239 px a unit, rows 27, 30,
  // 33 and 36. On the second (row 30, run right to left from x 62), the
  // leader at x 40 is 85.9 px into a 251.6 px lap; 3 px up is the row 27
  // straight and 3 px down the row 33 one, so its teammate 1 px back stays
  // on the line, still marked beside it.
  static const uint8_t kZig[][2] = {{0, 0}, {255, 0}, {255, 12}, {20, 12}, {20, 24}, {255, 24}, {255, 36}, {0, 36}};
  F1Outline zig;
  zig.pt = kZig;
  zig.n = 8;
  F1Race z = field(3);
  z.kind = F1Kind::RACE;
  z.lap_len_ms = 80000;
  z.lap_ms = 1000;
  for (uint8_t i = 0; i < 3; i++)
    z.car[i].rgb = i < 2 ? kTeam : kOther;
  int32_t zg[3] = {-1, 330, 40000};
  read_all(z, 1000, zg);
  F1PageState psz;
  run(z, zig, 1000 + 27304, psz);  // 85.9 / 251.6 of the lap
  int lx, ly;
  psz.fit.at(psz.car[0].frac, lx, ly);
  CHECK_EQ(lx, 40);
  CHECK_EQ(ly, 30);
  CHECK((int) psz.car[1].side != 0);
  CHECK_EQ((int) psz.car[1].dx, 0);
  CHECK_EQ((int) psz.car[1].dy, 0);
}

static void draw_track_frame(F1Race &r, F1PageState &ps, uint32_t now) {
  static const uint8_t kSquare[][2] = {{0, 0}, {255, 0}, {255, 255}, {0, 255}};
  F1Director d;
  d.scene = F1Scene::TRACK;
  F1Frame f;
  f.px = g_px;
  F1PageIn in;
  in.race = &r;
  in.dir = &d;
  in.outline = {kSquare, 4};
  in.live = true;
  in.now_ms = now;
  CHECK(f1_draw(f, in, ps) == F1Screen::SCENE);
}

static void test_track_swap() {
  F1Race r = field(2);
  r.lap_ms = 1000;
  r.lap_len_ms = 100000;
  r.car[0].rgb = 0xFF0000;
  r.car[1].rgb = 0x0000FF;
  const int32_t gaps[] = {-1, 4000};
  read_all(r, 1000, gaps);
  F1PageState ps;
  draw_track_frame(r, ps, 16000);
  draw_track_frame(r, ps, 16200);
  // On the 244 px square, x = 1 + 244 times the fraction of a lap.
  // The dots are at .1507 and .1107, still gliding toward .152 and .112.
  CHECK_EQ(ps.car[0].tx[0], 38);
  CHECK_EQ(ps.car[1].tx[0], 28);
  std::swap(r.car[0], r.car[1]);
  r.car[0].order = 1;
  r.car[1].order = 2;
  read_all(r, 16400, gaps);
  draw_track_frame(r, ps, 16400);
  // Each moves 35% toward its new target, to .125855 and .137855.
  // Blue goes from x 28 to 32 and red from 38 to 35, with both trails still visible.
  CHECK_EQ(g_px[128 + 32], 0x001F);
  CHECK_EQ(g_px[128 + 35], 0xF800);
  CHECK_EQ(g_px[128 + 28], 0x000D);
  CHECK_EQ(g_px[128 + 38], 0x6800);
}

static void test_track_back_to_front() {
  F1Race r = field(5);
  r.lap_ms = 1000;
  r.lap_len_ms = 100000;
  F1PageState ps;
  // Without gaps the cars start one second apart, at .20 through .16.
  draw_track_frame(r, ps, 21000);
  draw_track_frame(r, ps, 21000);
  std::rotate(r.car, r.car + 4, r.car + 5);
  draw_track_frame(r, ps, 21000);
  const uint32_t ids[] = {104, 100, 101, 102, 103};
  const float frac[] = {.174f, .1965f, .1865f, .1765f, .1665f};
  for (int i = 0; i < 5; i++) {
    CHECK_EQ(ps.car[i].id, ids[i]);
    CHECK(std::fabs(ps.car[i].frac - frac[i]) < 0.00001f);
    CHECK_EQ((int) ps.car[i].nt, 1);
  }

  // Car 102 leaves for a frame. The last car moves up to take its place.
  std::swap(r.car[3], r.car[4]);
  r.n = 4;
  draw_track_frame(r, ps, 21000);
  CHECK_EQ(ps.car[3].id, 103u);
  CHECK(std::fabs(ps.car[3].frac - .167725f) < 0.00001f);
  // Car 102 rejoins at the front with no old trail.
  r.n = 5;
  std::rotate(r.car, r.car + 4, r.car + 5);
  draw_track_frame(r, ps, 21000);
  CHECK_EQ(ps.car[0].id, 102u);
  CHECK_EQ(ps.car[0].frac, .20f);
  CHECK_EQ((int) ps.car[0].nt, 0);
  const uint32_t remaining[] = {104, 100, 101, 103};
  for (int i = 1; i < 5; i++) {
    CHECK_EQ(ps.car[i].id, remaining[i - 1]);
    CHECK(ps.car[i].nt > 0);
  }
}

// A dot that slips back over the start line keeps gliding.
static void test_track_start_line() {
  F1Race r = field(2);
  r.lap_ms = 1000;
  r.lap_len_ms = 100000;
  const int32_t gaps[] = {-1, 1000};
  read_all(r, 1000, gaps);
  F1PageState ps;
  draw_track_frame(r, ps, 3000);  // the leader at .02, the second at .01
  CHECK(std::fabs(ps.car[1].frac - .01f) < 0.00001f);
  const int32_t back[] = {-1, 7000};
  read_all(r, 3000, back);
  draw_track_frame(r, ps, 3000);  // toward -.05: 35% of the .06, to -.011
  CHECK(std::fabs(ps.car[1].frac - .989f) < 0.00001f);
  draw_track_frame(r, ps, 3000);  // 35% of the .039 left, not all of it
  CHECK(std::fabs(ps.car[1].frac - .97535f) < 0.00001f);
}

// The next session has the same drivers: no dot or trail comes along. The
// same session read again keeps them.
static void test_track_next_session() {
  F1Race r = field(3);
  r.comp = 7;
  r.lap_ms = 1000;
  r.lap_len_ms = 100000;
  F1PageState ps;
  draw_track_frame(r, ps, 21000);
  draw_track_frame(r, ps, 21000);
  f1_begin(r, ps, 7, F1Kind::RACE);
  CHECK_EQ((int) r.n, 3);
  CHECK(ps.car[0].id == 100 && ps.car[0].nt > 0);
  f1_begin(r, ps, 8, F1Kind::RACE);
  CHECK_EQ((int) r.n, 0);
  for (const F1Glide &g : ps.car)
    CHECK(g.id == 0 && g.frac < 0 && g.nt == 0);
}

static void test_director() {
  F1Race r = field(10);
  int32_t gaps[10] = {-1, 1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000};
  read_all(r, 1000, gaps);
  F1Director d;
  const uint8_t all = kF1AllScenes;
  // Two or more: in turn
  f1_direct(d, r, all, true, 4, 1000);
  CHECK(d.scene == F1Scene::TRACK);
  f1_direct(d, r, all, true, 4, 1000 + kF1SceneMs - 1);
  CHECK(d.scene == F1Scene::TRACK);
  f1_direct(d, r, all, true, 4, 1000 + kF1SceneMs);
  CHECK(d.scene == F1Scene::RIBBON);
  f1_direct(d, r, all, true, 4, 1000 + 2 * kF1SceneMs);
  CHECK(d.scene == F1Scene::BATTLE);
  f1_direct(d, r, all, true, 4, 1000 + 3 * kF1SceneMs);
  CHECK(d.scene == F1Scene::DRIVER);
  f1_direct(d, r, all, true, 4, 1000 + 4 * kF1SceneMs);
  CHECK(d.scene == F1Scene::FLY);
  f1_direct(d, r, all, true, 4, 1000 + 5 * kF1SceneMs);
  CHECK(d.scene == F1Scene::TRACK);
  // No followed driver: your driver is skipped
  F1Director d2;
  const uint8_t two = (1 << (uint8_t) F1Scene::BATTLE) | (1 << (uint8_t) F1Scene::DRIVER);
  f1_direct(d2, r, two, true, -1, 0);
  CHECK(d2.scene == F1Scene::BATTLE);
  f1_direct(d2, r, two, true, -1, kF1SceneMs * 3);
  CHECK(d2.scene == F1Scene::BATTLE);
  // One scene: stays, however long
  F1Director d3;
  const uint8_t one = 1 << (uint8_t) F1Scene::RIBBON;
  f1_direct(d3, r, one, true, 4, 0);
  CHECK(d3.scene == F1Scene::RIBBON);
  f1_direct(d3, r, one, true, 4, 10 * kF1SceneMs);
  CHECK(d3.scene == F1Scene::RIBBON);
  // A moment cuts in, plays its length, then the scene comes back
  F1Moment m;
  m.kind = F1MomentKind::OVERTAKE;
  m.at_ms = 10 * kF1SceneMs;
  f1_push_moment(r, m);
  f1_direct(d3, r, one, true, 4, 10 * kF1SceneMs + 100);
  CHECK(d3.playing.kind == F1MomentKind::OVERTAKE);
  CHECK_EQ((int) r.nm, 0);
  f1_direct(d3, r, one, true, 4, 10 * kF1SceneMs + 100 + f1_moment_ms(F1MomentKind::OVERTAKE));
  CHECK(d3.playing.kind == F1MomentKind::NONE);
  CHECK(d3.scene == F1Scene::RIBBON);
  // Moments off: they never play, and don't pile up
  f1_push_moment(r, m);
  F1Director d4;
  f1_direct(d4, r, one, false, 4, 10 * kF1SceneMs + 1);
  CHECK(d4.playing.kind == F1MomentKind::NONE);
  CHECK_EQ((int) r.nm, 0);
  // A stale moment is dropped
  m.at_ms = 0;
  f1_push_moment(r, m);
  F1Director d5;
  f1_direct(d5, r, one, true, 4, 2 * kF1SceneMs);
  CHECK(d5.playing.kind == F1MomentKind::NONE);
  // Practice: no track map or battle cam; a pick of only those shows the order
  F1Race p = field(10);
  p.kind = F1Kind::PRACTICE;
  F1Director d6;
  f1_direct(d6, p, (1 << (uint8_t) F1Scene::TRACK) | (1 << (uint8_t) F1Scene::BATTLE), true, 4, 0);
  CHECK(d6.scene == F1Scene::COUNT);
  // The queue keeps the newest kF1Moments
  F1Race q = field(3);
  for (uint32_t i = 0; i < 6; i++) {
    F1Moment x;
    x.kind = F1MomentKind::OVERTAKE;
    x.at_ms = i;
    f1_push_moment(q, x);
  }
  CHECK_EQ((int) q.nm, (int) kF1Moments);
  CHECK_EQ(q.moment[0].at_ms, 2u);
}

static void test_overtake_rules() {
  F1Weekend w;
  F1Race r;
  f1_begin(r, 7, F1Kind::RACE);
  F1Order o;
  o.n = 8;
  for (uint8_t i = 0; i < 8; i++) {
    o.e[i].id = 200 + i;
    o.e[i].order = i + 1;
  }
  F1Status st;
  st.state = F1State::IN;
  st.lap = 1;
  f1_apply_status(r, st, 1000);
  CHECK_EQ((int) r.nm, 1);  // lights out
  f1_pop_moment(r);
  f1_apply_order(r, o, &w, 1000);
  // Lap 1: a swap isn't told
  std::swap(o.e[0].order, o.e[1].order);
  f1_apply_order(r, o, &w, 2000);
  CHECK_EQ((int) r.nm, 0);
  st.lap = 5;
  f1_apply_status(r, st, 3000);
  // P2 passes P1
  std::swap(o.e[0].order, o.e[1].order);
  f1_apply_order(r, o, &w, 4000);
  CHECK_EQ((int) r.nm, 1);
  CHECK_EQ((int) r.moment[0].pos, 1);
  CHECK_EQ(r.moment[0].a, 200u);
  CHECK_EQ(r.moment[0].b, 201u);
  // And back within a minute: not told again
  std::swap(o.e[0].order, o.e[1].order);
  f1_apply_order(r, o, &w, 30000);
  CHECK_EQ((int) r.nm, 1);
  // P7 and P8 swap: outside the top 5, not told unless one is followed
  std::swap(o.e[6].order, o.e[7].order);
  f1_apply_order(r, o, &w, 100000);
  CHECK_EQ((int) r.nm, 1);
  std::swap(o.e[6].order, o.e[7].order);
  f1_apply_order(r, o, &w, 200000, 206);
  CHECK_EQ((int) r.nm, 2);
  // Not a race: never
  F1Race q;
  f1_begin(q, 8, F1Kind::QUALI);
  st.lap = 5;
  f1_apply_status(q, st, 0);
  f1_apply_order(q, o, &w, 0);
  std::swap(o.e[0].order, o.e[1].order);
  f1_apply_order(q, o, &w, 1000);
  CHECK_EQ((int) q.nm, 0);
  // A new competition starts over
  f1_begin(r, 9, F1Kind::RACE);
  CHECK_EQ((int) r.n, 0);
  CHECK_EQ((int) r.nm, 0);

  // A round after a gap tells nothing that already happened. Picked at lap
  // 34 (or a restart then): no lights out.
  for (uint8_t i = 0; i < 8; i++)
    o.e[i].order = i + 1;
  F1Race late;
  f1_begin(late, 10, F1Kind::RACE);
  st.state = F1State::IN;
  st.lap = 34;
  CHECK_EQ((int) f1_apply_round(late, st, o, &w, 500000, 0), 1);
  CHECK_EQ((int) late.nm, 0);
  CHECK_EQ((int) late.lap, 34);
  CHECK_EQ((int) late.n, 8);
  // The next round, 10 s on, tells a pass
  std::swap(o.e[0].order, o.e[1].order);
  CHECK_EQ((int) f1_apply_round(late, st, o, &w, 510000, 500000), 0);
  CHECK_EQ((int) late.nm, 1);
  f1_pop_moment(late);
  // Back after half an hour on another page: the passes meanwhile aren't told
  std::swap(o.e[2].order, o.e[3].order);
  CHECK_EQ((int) f1_apply_round(late, st, o, &w, 2310000, 510000), 1);
  CHECK_EQ((int) late.nm, 0);
  // Just inside kF1StaleMs is still the same watch
  std::swap(o.e[2].order, o.e[3].order);
  CHECK_EQ((int) f1_apply_round(late, st, o, &w, 2310000 + kF1StaleMs, 2310000), 0);
  CHECK_EQ((int) late.nm, 1);
  f1_pop_moment(late);
  // A series with slower rounds says how long that is
  std::swap(o.e[2].order, o.e[3].order);
  CHECK_EQ((int) f1_apply_round(late, st, o, &w, 5000000 + kF1StaleMs * 2, 5000000, 0, kF1StaleMs * 2), 0);
  CHECK_EQ((int) late.nm, 1);
  // On before the start, the page sees the lights go out
  F1Race early;
  f1_begin(early, 11, F1Kind::RACE);
  st.state = F1State::PRE;
  st.lap = 0;
  CHECK_EQ((int) f1_apply_round(early, st, o, &w, 1000, 0), 0);
  st.state = F1State::IN;
  st.lap = 1;
  CHECK_EQ((int) f1_apply_round(early, st, o, &w, 11000, 1000), 0);
  CHECK_EQ((int) early.nm, 1);
  CHECK(early.moment[0].kind == F1MomentKind::LIGHTS);
}

// After the flag, as the panel's main loop runs it: the weekend read once a
// minute, a round whenever f1_round_every says one is due, the page drawn
// every second. From the recording: the chequered flag at 6495 s, ESPN's
// status "post" from 7520 s, lights out at 1276 s, close to the weekend's
// listed race start (16:00 UTC). The docs page says the result stays up for
// an hour after the flag: the page draws it, not "Waiting for timing",
// every second it follows the race.
static void test_after_flag() {
  std::vector<TapeRow> tape = load_tape();
  CHECK(tape.size() > 3000);
  if (tape.empty())
    return;
  F1Weekend w;
  std::string wdoc = slurp("fixtures/f1/weekend_qatar_race.json");
  StrSource src(wdoc);
  CHECK(parse_f1_weekend_from(src, kRaceNow, w));
  int race = -1;
  for (uint8_t i = 0; i < w.ns; i++)
    if (w.s[i].comp == 401839142)
      race = i;
  CHECK(race >= 0);
  if (race < 0)
    return;
  const double kLights = 1276.3, kFlag = 6495.1, kPost = 7519.9;
  const int64_t start = w.s[race].start;
  CHECK_EQ(start, (int64_t) 1795968000);  // 2026-11-29 16:00 UTC

  F1Race r;
  f1_begin(r, 401839142, F1Kind::RACE);
  std::string order_doc, status_doc;
  size_t k = 0;
  uint32_t round_ms = 0, round_ok_ms = 0, week_ms = 0;
  int drawn = 0, waiting = 0, rounds_over = 0, first_waiting = -1;
  double followed_until = 0;
  // Up to 4 hours after lights out, past the end of the follow window
  for (double t = kFlag - 300; t < kLights + 4 * 3600; t += 1) {
    while (k < tape.size() && tape[k].t <= t) {
      const TapeRow &row = tape[k++];
      if (row.kind == "order")
        order_doc = row.doc;
      else if (row.kind == "status")
        status_doc = row.doc;
    }
    const uint32_t now_ms = (uint32_t) (t * 1000);
    const int64_t tnow = start + (int64_t) (t - kLights);
    // The weekend read, once a minute: the race's state as ESPN says it then
    if (week_ms == 0 || now_ms - week_ms >= kF1WeekendNearMs) {
      w.s[race].state = t < kPost ? F1State::IN : F1State::POST;
      week_ms = now_ms;
    }
    const int s = f1_active(w, tnow);
    if (s != race)
      break;
    followed_until = t;
    const bool over = f1_over(w, s, r, round_ok_ms);
    if (round_ms == 0 || now_ms - round_ms >= f1_round_every(over)) {
      round_ms = now_ms;
      F1Status st;
      StrSource ss(status_doc);
      CHECK(parse_f1_status_from(ss, st));
      F1Order o;
      StrSource so(order_doc);
      CHECK(parse_f1_order_from(so, o));
      f1_apply_round(r, st, o, &w, now_ms, round_ok_ms);
      round_ok_ms = now_ms;
      if (over)
        rounds_over++;
    }
    if (t < kFlag)
      continue;
    if (f1_fresh(f1_over(w, s, r, round_ok_ms), round_ok_ms, now_ms)) {
      drawn++;
    } else {
      waiting++;
      if (first_waiting < 0)
        first_waiting = (int) (t - kFlag);
    }
  }
  if (waiting > 0)
    printf("  after the flag: waiting for timing %d of %d s, first at flag + %d s\n", waiting, drawn + waiting,
           first_waiting);
  CHECK_EQ(waiting, 0);
  // The race is followed at least an hour past the flag
  CHECK(followed_until - kFlag >= 3600);
  CHECK(drawn >= 3600);
  CHECK(r.state == F1State::POST);
  // Once over, the result is read every 5 minutes, not every 10 s: the
  // follow window's time after "post" over 5 minutes, give or take one
  const int want = (int) ((followed_until - kPost) / 300);
  CHECK(rounds_over >= want - 1 && rounds_over <= want + 1);

  // A session still running is drawn only while its reads keep coming
  F1Race live;
  f1_begin(live, 401839142, F1Kind::RACE);
  live.state = F1State::IN;
  w.s[race].state = F1State::IN;
  CHECK(!f1_over(w, race, live, 1000));
  CHECK(f1_fresh(false, 1000, 1000 + kF1StaleMs - 1));
  CHECK(!f1_fresh(false, 1000, 1000 + kF1StaleMs));
  CHECK(!f1_fresh(false, 1000, 1000 + 150 * 1000));
  // Over only when the weekend and the session's status both say so, for
  // the session the race is, and a round with the cars known has read it
  live.state = F1State::POST;
  live.picked = true;
  CHECK(!f1_over(w, race, live, 1000));  // the weekend still says "in"
  w.s[race].state = F1State::POST;
  CHECK(f1_over(w, race, live, 1000));
  CHECK(!f1_over(w, race, live, 0));
  CHECK(!f1_over(w, -1, live, 1000));
  CHECK(!f1_over(w, race == 0 ? 1 : 0, live, 1000));
  // Opened after the flag: the first round starts with no cars, so it reads
  // the order and "post" but no driver's statistics. It isn't the result:
  // the next round comes kF1RoundMs later and reads every car.
  {
    F1Race late;
    f1_begin(late, 401839142, F1Kind::RACE);
    uint32_t ids[kF1Cars];
    CHECK_EQ((int) f1_pick_reads(late, kF1AllScenes, -1, 1000, ids, kF1StatReads), 0);
    F1Status fin;
    std::string fd = slurp("fixtures/f1/status_qatar_final.json");
    StrSource fs(fd);
    CHECK(parse_f1_status_from(fs, fin));
    F1Order fo;
    std::string od = slurp("fixtures/f1/order_qatar_mid.json");
    StrSource os(od);
    CHECK(parse_f1_order_from(os, fo));
    f1_apply_round(late, fin, fo, &w, 1000, 0);
    CHECK(late.state == F1State::POST);
    CHECK(!f1_over(w, race, late, 1000));
    CHECK_EQ(f1_round_every(f1_over(w, race, late, 1000)), kF1RoundMs);
    // The second round has the cars to read, and with it the result is read
    CHECK_EQ((int) f1_pick_reads(late, kF1AllScenes, -1, 1000 + kF1RoundMs, ids, kF1StatReads), (int) late.n);
    f1_apply_round(late, fin, fo, &w, 1000 + kF1RoundMs, 1000);
    CHECK(f1_over(w, race, late, 1000 + kF1RoundMs));
  }
  // Never read: never drawn, over or not
  CHECK(!f1_fresh(true, 0, 1000));
  CHECK(!f1_fresh(false, 0, 1000));
  // A finished session's result stays up between its 5-minute reads, and
  // past them when one fails
  CHECK(f1_fresh(true, 1000, 1000 + kF1OverMs - 1));
  CHECK(f1_fresh(true, 1000, 1000 + 3 * kF1OverMs));
}

// The flag's own round brings a pass for third: the podium is the order read
// with the flag, not the one read 10 s before it.
static void test_podium_at_flag() {
  F1Weekend w;
  std::string wdoc = slurp("fixtures/f1/weekend_qatar_race.json");
  StrSource src(wdoc);
  CHECK(parse_f1_weekend_from(src, kRaceNow, w));
  F1Order before;
  std::string od = slurp("fixtures/f1/order_qatar_mid.json");
  StrSource os(od);
  CHECK(parse_f1_order_from(os, before));
  F1Status running, flag;
  std::string sd = slurp("fixtures/f1/status_qatar_in.json");
  StrSource ss(sd);
  CHECK(parse_f1_status_from(ss, running));
  std::string fd = slurp("fixtures/f1/status_qatar_final.json");
  StrSource fs(fd);
  CHECK(parse_f1_status_from(fs, flag));
  // The same order with fourth past third
  F1Order after = before;
  uint32_t first = 0, second = 0, third = 0, fourth = 0;
  for (uint8_t i = 0; i < after.n; i++) {
    F1Entry &e = after.e[i];
    if (e.order == 1)
      first = e.id;
    else if (e.order == 2)
      second = e.id;
    else if (e.order == 3) {
      third = e.id;
      e.order = 4;
    } else if (e.order == 4) {
      fourth = e.id;
      e.order = 3;
    }
  }
  CHECK(first != 0 && second != 0 && third != 0 && fourth != 0);
  F1Race r;
  f1_begin(r, 401839142, F1Kind::RACE);
  f1_apply_round(r, running, before, &w, 1000, 0);
  while (r.nm > 0)
    f1_pop_moment(r);
  CHECK_EQ((int) f1_apply_round(r, flag, after, &w, 1000 + kF1RoundMs, 1000), 0);
  const F1Moment *fin = nullptr;
  for (uint8_t i = 0; i < r.nm; i++)
    if (r.moment[i].kind == F1MomentKind::FINISH)
      fin = &r.moment[i];
  CHECK(fin != nullptr);
  if (fin == nullptr)
    return;
  CHECK_EQ(fin->podium[0], first);
  CHECK_EQ(fin->podium[1], second);
  CHECK_EQ(fin->podium[2], fourth);
}

static void test_schedule() {
  F1Weekend w;
  w.valid = true;
  w.ns = 3;
  const int64_t t0 = 1800000000;
  w.s[0] = {1, t0, F1Kind::PRACTICE, F1State::POST, "FP3"};
  w.s[1] = {2, t0 + 3600 * 4, F1Kind::QUALI, F1State::PRE, "Qual"};
  w.s[2] = {3, t0 + 86400, F1Kind::RACE, F1State::PRE, "Race"};
  // An hour after FP3 began: its result still
  CHECK_EQ(f1_active(w, t0 + 3600), 0);
  CHECK_EQ(f1_next_session(w, t0 + 3600), 1);
  // FP3 long over, quali hours away: nothing
  CHECK_EQ(f1_active(w, t0 + 3600 * 3 + 60), -1);
  CHECK_EQ(f1_weekend_every(w, t0 + 3600 * 3 + 60), kF1WeekendMs);
  // Inside the lead: quali
  CHECK_EQ(f1_active(w, t0 + 3600 * 4 - 60), 1);
  CHECK_EQ(f1_weekend_every(w, t0 + 3600 * 4 - 600), kF1WeekendNearMs);
  // A session ESPN never moved past "pre" isn't followed forever
  CHECK_EQ(f1_active(w, t0 + 3600 * 9), -1);
  F1Weekend none;
  CHECK_EQ(f1_active(none, t0), -1);
  CHECK_EQ(f1_weekend_every(none, t0), kF1WeekendNearMs);
  CHECK_STR(f1_session_word(w.s[1]), "QUALIFYING");
  CHECK_STR(f1_session_word(w.s[0]), "FP3");
  CHECK_STR(f1_session_word(w.s[2]), "RACE");
}

// The weekend read with the page down (f1_watch_every): the Scoreboard
// only watches for a session, so with none within a day it waits for the
// next one it knows of. Times worked out by hand from the constants.
// The clock time of the weekend read after the one at read_at, found the way
// the main loop does (f1_due_): asking each minute whether it is due.
static int64_t next_week_read(const F1Weekend &w, bool page_up, int64_t read_at) {
  int64_t t = read_at;
  while (t - read_at < (int64_t) (f1_week_wait(w, page_up, read_at, t) / 1000))
    t += 60;
  return t;
}

static void test_watch() {
  const int64_t t0 = 1800000000;
  F1Weekend w;
  w.valid = true;
  w.ns = 3;
  w.s[0] = {1, t0, F1Kind::PRACTICE, F1State::POST, "FP3"};
  w.s[1] = {2, t0 + 3600 * 4, F1Kind::QUALI, F1State::PRE, "Qual"};
  w.s[2] = {3, t0 + 86400, F1Kind::RACE, F1State::PRE, "Race"};
  // Quali within a day: as with the page up
  CHECK_EQ(f1_watch_every(w, t0 + 3600 * 3 + 60), kF1WeekendMs);
  CHECK_EQ(f1_watch_every(w, t0 + 3600 * 4 - 600), kF1WeekendNearMs);
  // A session running: every minute
  w.s[1].state = F1State::IN;
  CHECK_EQ(f1_watch_every(w, t0 + 3600 * 4 + 60), kF1WeekendNearMs);
  w.s[1].state = F1State::POST;
  // Quali over, the race 20 h off: within a day, every 10 minutes
  CHECK_EQ(f1_watch_every(w, t0 + 3600 * 4), kF1WeekendMs);
  // The race 30 h off: it waits until a day before it, 6 h
  w.s[2].start = t0 + 3600 * 30;
  CHECK_EQ(f1_watch_every(w, t0), 6u * 3600u * 1000u);
  // 26 h off: 2 h
  CHECK_EQ(f1_watch_every(w, t0 + 3600 * 4), 2u * 3600u * 1000u);
  // A Tuesday night: FP1 60 h off, the longest wait
  F1Weekend tue;
  tue.valid = true;
  tue.ns = 1;
  tue.s[0] = {1, t0 + 3600 * 60, F1Kind::PRACTICE, F1State::PRE, "FP1"};
  CHECK_EQ(f1_watch_every(tue, t0), kF1WatchMaxMs);
  // 24 h 1 min off: the usual 10 minutes, not one minute
  CHECK_EQ(f1_watch_every(tue, t0 + 3600 * 36 - 60), kF1WeekendMs);
  // Within the day: every 10 minutes
  CHECK_EQ(f1_watch_every(tue, t0 + 3600 * 36 + 60), kF1WeekendMs);
  // From Tuesday night to a day before FP1: 6 waits of 6 h, then 10 minutes
  int reads = 0;
  for (int64_t t = t0; t < t0 + 3600 * 36; t += f1_watch_every(tue, t) / 1000)
    reads++;
  CHECK_EQ(reads, 6);
  // Between Grand Prix: this weekend over, the next race 13 days off on the
  // calendar. Wake 4 days before its race, 9 days off: the longest wait
  F1Weekend gap;
  gap.valid = true;
  gap.ns = 1;
  gap.s[0] = {1, t0 - 86400, F1Kind::RACE, F1State::POST, "Race"};
  gap.next_race = t0 + 13 * 86400;
  CHECK_EQ(f1_watch_every(gap, t0), kF1WatchMaxMs);
  // Four days and 2 h before the next race: 2 h to wait
  CHECK_EQ(f1_watch_every(gap, gap.next_race - kF1WatchNextGpS - 7200), 7200u * 1000u);
  // Inside four days of it, with this weekend still listed: every 10 minutes
  // until the scoreboard moves to the new weekend
  CHECK_EQ(f1_watch_every(gap, gap.next_race - kF1WatchNextGpS + 60), kF1WeekendMs);
  // A wake 5 minutes off waits the usual 10, not less
  CHECK_EQ(f1_watch_every(gap, gap.next_race - kF1WatchNextGpS - 300), kF1WeekendMs);
  // Off-season: a scoreboard with no event and nothing on the calendar
  F1Weekend off;
  off.valid = true;
  CHECK_EQ(f1_watch_every(off, t0), kF1WatchMaxMs);
  // A session ESPN never moved past "pre", hours ago: not waited on
  F1Weekend stuck;
  stuck.valid = true;
  stuck.ns = 1;
  stuck.s[0] = {1, t0 - 3600 * 5, F1Kind::RACE, F1State::PRE, "Race"};
  CHECK_EQ(f1_watch_every(stuck, t0), kF1WatchMaxMs);
  // No weekend read yet: every minute, as with the page up
  F1Weekend none;
  CHECK_EQ(f1_watch_every(none, t0), kF1WeekendNearMs);
  // Reads in an off-season day, page down: 4 where it was 144
  reads = 0;
  for (int64_t t = t0; t < t0 + 86400; t += f1_watch_every(off, t) / 1000)
    reads++;
  CHECK_EQ(reads, 4);
  // Reads in the 13 days between two Grand Prix, page down, until the
  // calendar's wake 4 days before the next race: 9 days at 6 h is 36
  reads = 0;
  int64_t t = t0;
  while (t < gap.next_race - kF1WatchNextGpS) {
    reads++;
    t = next_week_read(gap, false, t);
  }
  CHECK_EQ(reads, 36);
  // The wait is the one worked out at the read, not one that shrinks as the
  // wake nears: a read 5 h before the wake has the next 5 h later, not 2.5 h
  const int64_t wake = gap.next_race - kF1WatchNextGpS;
  CHECK_EQ(next_week_read(gap, false, wake - 5 * 3600) - (wake - 5 * 3600), (int64_t) 5 * 3600);
  // and the read after it comes 10 minutes on, inside four days of the race
  CHECK_EQ(next_week_read(gap, false, wake) - wake, (int64_t) (kF1WeekendMs / 1000));
  // A Tuesday night, 60 h before FP1: reads at 6 h, 12 h, 18 h, 24 h, 30 h,
  // then 36 h, a day before FP1, and every 10 minutes from there
  reads = 0;
  for (t = t0; t < t0 + 3600 * 36; t = next_week_read(tue, false, t))
    reads++;
  CHECK_EQ(reads, 6);
  CHECK_EQ(t, t0 + 3600 * 36);
  // With the page up the weekend is read every 10 minutes, whatever the wake
  CHECK_EQ(next_week_read(gap, true, t0) - t0, (int64_t) (kF1WeekendMs / 1000));
}

static void test_settings() {
  CHECK_EQ((int) f1_scenes_from("track"), 1);
  CHECK_EQ((int) f1_scenes_from("driver,track"), 9);
  CHECK_EQ((int) f1_scenes_from("track,ribbon,battle,driver"), 15);
  CHECK_EQ((int) f1_scenes_from(""), 0);
  CHECK_EQ((int) f1_scenes_from("track,track"), 0);
  CHECK_EQ((int) f1_scenes_from("track,"), 0);
  CHECK_EQ((int) f1_scenes_from("map"), 0);
  CHECK_EQ((int) f1_scenes_from(nullptr), 0);
  char t[48];
  f1_scenes_text(9, t, sizeof(t));
  CHECK_STR(t, "track,driver");
  f1_scenes_text(15, t, sizeof(t));
  CHECK_STR(t, "track,ribbon,battle,driver");
  f1_scenes_text(0, t, sizeof(t));
  CHECK_STR(t, "");
  CHECK(f1_code_ok("NOR"));
  CHECK(f1_code_ok(""));
  CHECK(f1_code_ok("LI"));
  CHECK(!f1_code_ok("nor"));
  CHECK(!f1_code_ok("NORR"));
  CHECK(!f1_code_ok("N"));
  CHECK(!f1_code_ok("N0R"));
  CHECK(!f1_code_ok(nullptr));
}

// The flag's wave stands in for sin: within 0.06 of the host's sin over
// several turns, both signs, and the same pixel offset nearly everywhere.
static void test_wave() {
  int same = 0, n = 0;
  for (int i = -2000; i <= 4000; i++) {
    const float a = i / 100.0f;
    CHECK(std::fabs(espn::f1_wave(a) - std::sin((double) a)) < 0.06);
    same += std::lround(3 * espn::f1_wave(a)) == std::lround(3 * std::sin((double) a));
    n++;
  }
  CHECK(same * 100 >= n * 90);
  CHECK(espn::f1_wave(0) == 0.0f);
  CHECK(std::fabs(espn::f1_wave(3.14159265f / 2) - 1.0f) < 1e-5f);
  CHECK(std::fabs(espn::f1_wave(-3.14159265f / 2) + 1.0f) < 1e-5f);
}

// A 5x8 line with a signed number gets a pixel between letters, and its
// width counts them as LVGL does: the cells, and one space fewer than letters.
static void test_letter_space() {
  CHECK(g_f8_loaded);
  // The font as the bug found it: "+" fills its cell and runs into 0, 4, 6, 8
  CHECK(f8_touch('+', '4', 0));
  CHECK(f8_touch('+', '0', 0));
  CHECK(!f8_touch('+', '1', 0));
  CHECK(!f8_touch('-', '4', 0));
  CHECK(!f8_touch('+', '4', 1));
  CHECK_EQ((int) f1_letter_space("+4.588", F1Font::F8), 1);
  CHECK_EQ((int) f1_letter_space("VER +4.588", F1Font::F8), 1);
  CHECK_EQ((int) f1_letter_space("+1L", F1Font::F8), 1);
  CHECK_EQ((int) f1_letter_space("+3 VS GRID", F1Font::F8), 1);
  CHECK_EQ((int) f1_letter_space("NOR -0.84", F1Font::F8), 1);
  CHECK_EQ((int) f1_letter_space("+4.588", F1Font::F12), 0);
  CHECK_EQ((int) f1_letter_space("L34", F1Font::F8), 0);
  CHECK_EQ((int) f1_letter_space("FOR P1", F1Font::F8), 0);
  CHECK_EQ((int) f1_letter_space("IN 3H 05M", F1Font::F8), 0);
  CHECK_EQ((int) f1_letter_space("= GRID", F1Font::F8), 0);
  CHECK_EQ((int) f1_letter_space("", F1Font::F8), 0);
  CHECK_EQ(f1_text_w("+4.588", F1Font::F8), 6 * 5 + 5);
  CHECK_EQ(f1_text_w("+", F1Font::F8), 5);
  CHECK_EQ(f1_text_w("VER", F1Font::F8), 15);
  CHECK_EQ(f1_text_w("+4.588", F1Font::F12), 36);
  // A label keeps the spacing it was measured with; right-aligned, it
  // still ends at the edge.
  F1Frame f;
  f1_text(f, 128, 0, "+4.588", kF1Grey, F1Font::F8, F1Align::RIGHT);
  f1_text(f, 0, 9, "VER", kF1White);
  CHECK_EQ((int) f.t[0].space, 1);
  CHECK_EQ((int) f.t[0].x, 128 - 35);
  CHECK_EQ((int) f.t[1].space, 0);
}

// Follow's drivers on a panel that has read nothing, and after a read.
static void test_follow_codes() {
  auto codes = [](const F1Weekend &w) {
    std::vector<std::string> v;
    f1_follow_codes(w, [&v](const char *c) { v.push_back(c); });
    return v;
  };
  const std::vector<std::string> fresh = codes(F1Weekend{});
  CHECK_EQ((int) fresh.size(), 22);
  for (const std::string &c : fresh)
    CHECK(f1_code_ok(c.c_str()) && c.size() == 3 && std::count(fresh.begin(), fresh.end(), c) == 1);

  // ESPN's names for the recorded Qatar race make the same 22 codes, so a
  // driver picked before any read is found in the race. The weekend adds one,
  // FP1's reserve driver, and nobody is listed twice.
  F1Weekend w;
  std::string doc = slurp("fixtures/f1/weekend_qatar_race.json");
  StrSource src(doc);
  CHECK(parse_f1_weekend_from(src, kRaceNow, w));
  const std::vector<std::string> read = codes(w);
  CHECK_EQ((int) read.size(), 23);
  for (const std::string &c : read)
    CHECK_EQ((int) std::count(read.begin(), read.end(), c), 1);
  for (const std::string &c : fresh)
    CHECK_EQ((int) std::count(read.begin(), read.end(), c), 1);

  // A driver new to the grid is listed once a read brings them.
  F1Weekend one;
  one.nn = 1;
  strcpy(one.names[0].code, "ZZZ");
  const std::vector<std::string> added = codes(one);
  CHECK_EQ((int) added.size(), 23);
  CHECK_STR(added[0], "ZZZ");
}

int main() {
  load_f8();
  test_follow_codes();
  test_letter_space();
  test_names();
  test_parsers();
  test_replay();
  test_calendar_names();
  test_reads();
  test_urls();
  test_order_in_place();
  test_second_series();
  test_stat_mask();
  test_round_rules();
  test_gap_rules();
  test_laps_down_reads();
  test_battle();
  test_track_outlines();
  test_track_split();
  test_track_swap();
  test_track_back_to_front();
  test_track_start_line();
  test_track_next_session();
  test_director();
  test_overtake_rules();
  test_schedule();
  test_watch();
  test_after_flag();
  test_podium_at_flag();
  test_settings();
  test_wave();
  printf("test_racing: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
