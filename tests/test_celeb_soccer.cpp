// Host tests for soccer's big plays (celeb_soccer.h): a brace, a hat trick,
// a penalty and a late goal, read from recorded ESPN games one goal at a
// time, the way the panel's reads see them. Build with `make` in tests/.
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "celeb_soccer.h"
#include "celebrate.h"
#include "celebrate_fx.h"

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

#define CHECK_EQ(a, b)                                                                         \
  do {                                                                                         \
    checks++;                                                                                  \
    if (!((a) == (b))) {                                                                       \
      failures++;                                                                              \
      printf("FAIL %s:%d: %s != %s\n", __FILE__, __LINE__, #a, #b);                            \
    }                                                                                          \
  } while (0)

static std::string slurp(const char *path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static std::string root_id(const std::string &json) {
  size_t k = json.find("\"id\"");
  size_t a = json.find('"', json.find(':', k) + 1), b = json.find('"', a + 1);
  return json.substr(a + 1, b - a - 1);
}

static GameSnapshot recorded(const char *file, uint32_t team) {
  GameSnapshot s;
  std::string json = slurp(file);
  CHECK(parse_event_str(json, Sport::SOCCER, team, s, root_id(json)));
  return s;
}

// The live read just after the game's first n goals: the goal list cut
// there and the score counted from it, in the given period.
static GameSnapshot after_goals(const GameSnapshot &full, size_t n, int period) {
  GameSnapshot s = full;
  s.state = GameState::IN;
  s.completed = false;
  s.period = period;
  s.soc.goals.resize(n);
  s.team_score = soccer_side_goals(s.soc, true);
  s.opp_score = soccer_side_goals(s.soc, false);
  s.soc.team_shootout = s.soc.opp_shootout = -1;
  return s;
}

// What goal n (1 is the first) brings, read by the panel in that period.
static SoccerBigPlay goal_play(const GameSnapshot &full, size_t n, int period, bool neutral = false,
                               bool opp = true) {
  GameSnapshot prev = after_goals(full, n - 1, period), cur = after_goals(full, n, period);
  return soccer_big_play(prev, cur, neutral, opp);
}

static void test_minutes() {
  CHECK_EQ(soccer_goal_minute("89'"), 89);
  CHECK_EQ(soccer_goal_minute("90'+7'"), 97);
  CHECK_EQ(soccer_goal_minute("45'+3'"), 48);
  CHECK_EQ(soccer_goal_minute("120'+1'"), 121);
  CHECK_EQ(soccer_goal_minute(""), 0);
  CHECK_EQ(soccer_minute_words("89'"), std::string("89'"));
  CHECK_EQ(soccer_minute_words("90'+3'"), std::string("90+3'"));
  CHECK_EQ(soccer_minute_words("120'+1'"), std::string("120+1'"));
  CHECK_EQ(soccer_minute_words(""), std::string(""));
  CHECK(soccer_late_minute(85, 2));
  CHECK(soccer_late_minute(97, 2));
  CHECK(!soccer_late_minute(84, 2));
  CHECK(!soccer_late_minute(48, 1));  // first-half stoppage
  CHECK(!soccer_late_minute(103, 3));
  CHECK(!soccer_late_minute(111, 4));
  CHECK(soccer_late_minute(118, 4));
  // No period in the read: the minute alone, as normal time.
  CHECK(soccer_late_minute(89, 0));
  CHECK(!soccer_late_minute(70, 0));
  CHECK(!soccer_late_minute(118, 0));
  CHECK_EQ(soccer_caption_name("Dreyer", 12), std::string("DREYER"));
  CHECK_EQ(soccer_caption_name("Lopes Cabral", 8), std::string("CABRAL"));
  CHECK_EQ(soccer_caption_name("Alan Patrick", 12), std::string("ALAN PATRICK"));
}

// MLS, San Diego at Miami: Dreyer scores at 12' and again at 82'.
static void test_brace() {
  const uint32_t sd = 22529, mia = 20232;
  GameSnapshot g = recorded("fixtures/event_mls_final.json", sd);
  CHECK_EQ(g.soc.goals.size(), (size_t) 4);
  CHECK(goal_play(g, 1, 1).play == SoccerPlay::NONE);  // his first
  CHECK(goal_play(g, 2, 1).play == SoccerPlay::NONE);  // Miami's
  CHECK(goal_play(g, 3, 2).play == SoccerPlay::NONE);
  SoccerBigPlay b = goal_play(g, 4, 2);
  CHECK(b.play == SoccerPlay::BRACE);
  CHECK(b.ours);
  CHECK_EQ(b.words, std::string("DREYER"));
  // Miami's panel: the other side's brace is theirs, so nothing extra (the
  // muted goal flash, as before); in a neutral mode it is shown.
  GameSnapshot m = recorded("fixtures/event_mls_final.json", mia);
  CHECK(goal_play(m, 4, 2).play == SoccerPlay::NONE);
  CHECK(goal_play(m, 4, 2, true).play == SoccerPlay::BRACE);
  CHECK(!goal_play(m, 4, 2, true).ours);
  CHECK(goal_play(m, 4, 2, true, false).play == SoccerPlay::NONE);  // Opponent scores too off
}

// Premier League, Arsenal at Sunderland: a 90'+7' penalty to make it 2-0.
// Late, but not a go-ahead goal, so it is the penalty.
static void test_penalty() {
  GameSnapshot a = recorded("fixtures/event_epl_final.json", 359);
  CHECK(goal_play(a, 1, 2).play == SoccerPlay::NONE);
  SoccerBigPlay p = goal_play(a, 2, 2);
  CHECK(p.play == SoccerPlay::PENALTY);
  CHECK(p.words.empty());
  // PSG v Arsenal: Dembele's 65' penalty; the shootout kicks are not goals.
  GameSnapshot psg = recorded("fixtures/event_soccer_pens.json", 160);
  CHECK_EQ(psg.soc.goals.size(), (size_t) 2);
  CHECK(goal_play(psg, 2, 2).play == SoccerPlay::PENALTY);
  GameSnapshot ars = recorded("fixtures/event_soccer_pens.json", 359);
  CHECK(goal_play(ars, 2, 2).play == SoccerPlay::NONE);
  CHECK(goal_play(ars, 2, 2, true).play == SoccerPlay::PENALTY);
  // A read in the shootout never shows one, whatever it holds.
  GameSnapshot prev = after_goals(psg, 1, 5), cur = after_goals(psg, 2, 5);
  CHECK(soccer_big_play(prev, cur, false, true).play == SoccerPlay::NONE);
}

// Argentina v Cape Verde: Martinez's 92' winner at 1-1 is a late goal;
// Cape Verde's 103' equalizer and the 111' own goal in extra time are not.
static void test_late_goal() {
  GameSnapshot arg = recorded("fixtures/event_soccer_aet.json", 202);
  CHECK_EQ(arg.soc.goals.size(), (size_t) 5);
  CHECK(goal_play(arg, 1, 1).play == SoccerPlay::NONE);
  CHECK(goal_play(arg, 2, 2).play == SoccerPlay::NONE);
  SoccerBigPlay l = goal_play(arg, 3, 2);
  CHECK(l.play == SoccerPlay::LATE_GOAL);
  CHECK_EQ(l.words, std::string("92'"));
  CHECK(goal_play(arg, 4, 3, true).play == SoccerPlay::NONE);  // a level 2-2, not ahead
  CHECK(goal_play(arg, 5, 4).play == SoccerPlay::NONE);        // 111' is not the last five of extra time
  // The same goal in extra time's last minutes would be.
  GameSnapshot late = arg;
  late.soc.goals[4].clock = "118'";
  CHECK(goal_play(late, 5, 4).play == SoccerPlay::LATE_GOAL);
}

// The same game with Dreyer's two goals given to these two scorers. ESPN's
// details carry each player's id beside the short name.
static GameSnapshot two_scorers(const char *first, const char *second) {
  std::string json = slurp("fixtures/event_mls_final.json");
  const std::string was = "\"athletesInvolved\":[{\"shortName\":\"A. Dreyer\"}]";
  size_t at = 0;
  for (const char *who : {first, second}) {
    at = json.find(was, at);
    CHECK(at != std::string::npos);
    if (at == std::string::npos)
      return {};
    const std::string now = std::string("\"athletesInvolved\":[{") + who + "}]";
    json.replace(at, was.size(), now);
    at += now.size();
  }
  GameSnapshot s;
  CHECK(parse_event_str(json, Sport::SOCCER, 22529, s, root_id(json)));
  CHECK_EQ(s.soc.goals.size(), (size_t) 4);
  return s;
}

// Two teammates with one last name are two scorers; one player is one
// scorer however ESPN writes the name.
static void test_same_name() {
  GameSnapshot two = two_scorers(R"("id":"301","shortName":"A. Dreyer")", R"("id":"302","shortName":"T. Dreyer")");
  CHECK(goal_play(two, 4, 2).play == SoccerPlay::NONE);
  CHECK_EQ(two.soc.goals.back().name, std::string("Dreyer"));  // the board's name is as before
  GameSnapshot same_initial =
      two_scorers(R"("id":"301","shortName":"A. Dreyer")", R"("id":"302","shortName":"A. Dreyer")");
  CHECK(goal_play(same_initial, 4, 2).play == SoccerPlay::NONE);
  GameSnapshot one = two_scorers(R"("id":"301","shortName":"A. Dreyer")", R"("id":"301","shortName":"Anders Dreyer")");
  CHECK(goal_play(one, 4, 2).play == SoccerPlay::BRACE);
  // No id on one of them: the names decide.
  GameSnapshot no_id = two_scorers(R"("id":"301","shortName":"A. Dreyer")", R"("shortName":"A. Dreyer")");
  CHECK(goal_play(no_id, 4, 2).play == SoccerPlay::BRACE);
}

static GameSnapshot made_up(std::vector<SoccerGoal> goals, int period) {
  GameSnapshot s;
  s.valid = true;
  s.state = GameState::IN;
  s.sport = Sport::SOCCER;
  s.event_id = "7";
  s.team_abbr = "ARS";
  s.opp_abbr = "CHE";
  s.team_color = "EF0107";
  s.opp_color = "034694";
  s.period = period;
  s.soc.goals = std::move(goals);
  s.team_score = soccer_side_goals(s.soc, true);
  s.opp_score = soccer_side_goals(s.soc, false);
  return s;
}

static SoccerGoal goal(const char *clock, const char *name, bool ours, bool pen = false, bool og = false) {
  SoccerGoal g;
  g.clock = clock;
  g.name = name;
  g.ours = ours;
  g.penalty = pen;
  g.own_goal = og;
  return g;
}

static void test_made_up() {
  // A hat trick, its third a penalty: the hat trick wins.
  std::vector<SoccerGoal> gs = {goal("10'", "Saka", true), goal("30'", "Saka", true),
                                goal("50'", "Saka", true, true)};
  GameSnapshot two = made_up({gs[0], gs[1]}, 2), three = made_up(gs, 2);
  SoccerBigPlay h = soccer_big_play(two, three, false, true);
  CHECK(h.play == SoccerPlay::HAT_TRICK);
  CHECK_EQ(h.words, std::string("SAKA"));
  // A fourth goal is not a second hat trick.
  std::vector<SoccerGoal> g4 = gs;
  g4.push_back(goal("60'", "Saka", true));
  CHECK(soccer_big_play(three, made_up(g4, 2), false, true).play == SoccerPlay::NONE);
  // A late penalty that wins it at 1-1: the late goal wins.
  GameSnapshot level = made_up({goal("20'", "Saka", true), goal("40'", "Palmer", false)}, 2);
  GameSnapshot pen = made_up({goal("20'", "Saka", true), goal("40'", "Palmer", false),
                              goal("88'", "Odegaard", true, true)},
                             2);
  SoccerBigPlay lp = soccer_big_play(level, pen, false, true);
  CHECK(lp.play == SoccerPlay::LATE_GOAL);
  CHECK_EQ(lp.words, std::string("88'"));
  // An own goal never makes a brace for the player who put it in, and is
  // never a penalty; a late own goal that wins it still is a late goal.
  GameSnapshot og1 = made_up({goal("20'", "Saka", true)}, 2);
  GameSnapshot og2 = made_up({goal("20'", "Saka", true), goal("70'", "Saka", true, true, true)}, 2);
  CHECK(soccer_big_play(og1, og2, false, true).play == SoccerPlay::NONE);
  GameSnapshot ogl = made_up({goal("20'", "Saka", true), goal("40'", "Palmer", false),
                              goal("90'+2'", "James", true, false, true)},
                             2);
  CHECK(soccer_big_play(level, ogl, false, true).play == SoccerPlay::LATE_GOAL);
  CHECK_EQ(soccer_big_play(level, ogl, false, true).words, std::string("90+2'"));
  // A goal at 45'+3' in the first half is not late.
  GameSnapshot fh0 = made_up({goal("20'", "Palmer", false)}, 1);
  GameSnapshot fh1 = made_up({goal("20'", "Palmer", false), goal("45'+3'", "Saka", true)}, 1);
  CHECK(soccer_big_play(fh0, fh1, false, true).play == SoccerPlay::NONE);
  // ESPN's goal list a read behind the score: a plain goal now, and no
  // big play later when the list catches up with the score unchanged.
  GameSnapshot lag = two;
  lag.team_score = 3;
  CHECK(soccer_big_play(two, lag, false, true).play == SoccerPlay::NONE);
  CHECK(soccer_big_play(lag, three, false, true).play == SoccerPlay::NONE);
  // Another game, a break or the final: nothing.
  GameSnapshot other = three;
  other.event_id = "8";
  CHECK(soccer_big_play(two, other, false, true).play == SoccerPlay::NONE);
  GameSnapshot ft = three;
  ft.state = GameState::POST;
  CHECK(soccer_big_play(two, ft, false, true).play == SoccerPlay::NONE);
  // The plan: the play's kind, the team's color and the caption in line2.
  CelebPlan p = big_play_soccer(two, three, Splash{}, false, true);
  CHECK(p.kind == CelebKind::SOCCER_HAT_TRICK);
  CHECK_EQ(p.text, std::string("HAT TRICK!"));
  CHECK_EQ(p.line2, std::string("SAKA"));
  CHECK_EQ(p.color, celeb_bright(parse_color("EF0107")));
  CHECK(p.duration_ms > 0);
  CHECK(big_play_soccer(og1, og2, Splash{}, false, true).kind == CelebKind::NONE);
}

// What the firmware does for one read: decide_splash, then the celebration.
static CelebPlan plan(const GameSnapshot &prev, const GameSnapshot &cur, CelebLevel level, bool neutral = false,
                      bool opp = true, bool big = true) {
  Splash s = decide_splash(prev, cur, opp, neutral);
  return decide_celebration(prev, cur, s, level, neutral, opp, big);
}

// The setting and the switch: Full shows the big play in place of the net
// ripple's GOAL!; Subtle keeps the goal's flash, Off nothing, and Big plays
// off keeps the net ripple. The other side's big play stays the muted flash
// unless the panel follows a game with no side.
static void test_levels() {
  GameSnapshot g = recorded("fixtures/event_mls_final.json", 22529);
  GameSnapshot prev = after_goals(g, 3, 2), cur = after_goals(g, 4, 2);
  CelebPlan p = plan(prev, cur, CelebLevel::FULL);
  CHECK(p.kind == CelebKind::BRACE);
  CHECK(celeb_is_art(p.kind));
  CHECK_EQ(p.text, std::string("BRACE!"));
  CHECK_EQ(p.line2, std::string("DREYER"));
  CHECK_EQ(p.duration_ms, kCelebBraceMs);
  CHECK(plan(prev, cur, CelebLevel::SUBTLE).kind == CelebKind::FLASH);
  CHECK_EQ(plan(prev, cur, CelebLevel::SUBTLE).text, std::string("GOAL!"));
  CHECK(plan(prev, cur, CelebLevel::OFF).kind == CelebKind::NONE);
  CHECK(plan(prev, cur, CelebLevel::FULL, false, true, false).kind == CelebKind::GOAL_NET);
  // Miami's panel: San Diego's brace is the muted goal flash, as before.
  GameSnapshot m = recorded("fixtures/event_mls_final.json", 20232);
  GameSnapshot mp = after_goals(m, 3, 2), mc = after_goals(m, 4, 2);
  CHECK(plan(mp, mc, CelebLevel::FULL).kind == CelebKind::MUTED);
  CelebPlan n = plan(mp, mc, CelebLevel::FULL, true);
  CHECK(n.kind == CelebKind::BRACE);
  CHECK_EQ(n.color, celeb_bright(parse_color(m.opp_color)));
  CHECK(plan(mp, mc, CelebLevel::FULL, true, false).kind == CelebKind::NONE);
  // A plain goal keeps the net ripple.
  CHECK(plan(after_goals(g, 0, 1), after_goals(g, 1, 1), CelebLevel::FULL).kind == CelebKind::GOAL_NET);
  // The penalty and the late goal from the recorded games, on Full.
  GameSnapshot a = recorded("fixtures/event_epl_final.json", 359);
  CHECK(plan(after_goals(a, 1, 2), after_goals(a, 2, 2), CelebLevel::FULL).kind == CelebKind::PENALTY);
  GameSnapshot arg = recorded("fixtures/event_soccer_aet.json", 202);
  CelebPlan l = plan(after_goals(arg, 2, 2), after_goals(arg, 3, 2), CelebLevel::FULL);
  CHECK(l.kind == CelebKind::LATE_GOAL);
  CHECK_EQ(l.line2, std::string("92'"));
}

// The latch, as the component asks it: one show for a goal however often the
// board redraws, and one for the next goal at the same score.
static void test_latch() {
  const GameSnapshot level = made_up({}, 2);
  const GameSnapshot first = made_up({goal("87'", "Saka", true)}, 2);
  const GameSnapshot winner = made_up({goal("90'+4'", "Odegaard", true)}, 2);
  CelebLatch latch;
  auto shows = [&](const GameSnapshot &prev, const GameSnapshot &cur) {
    const CelebPlan p = plan(prev, cur, CelebLevel::FULL);
    return celeb_latched(p.kind) && !latch.take(cur, p.kind, 0) ? CelebKind::NONE : p.kind;
  };
  CHECK(shows(level, first) == CelebKind::LATE_GOAL);
  CHECK(shows(level, first) == CelebKind::NONE);  // a redraw
  CHECK(shows(first, level) == CelebKind::NONE);  // VAR takes it off
  CHECK(shows(level, first) == CelebKind::NONE);  // the same goal again
  CHECK(shows(level, winner) == CelebKind::LATE_GOAL);
  CHECK(shows(level, winner) == CelebKind::NONE);
  // The same player again, later.
  const GameSnapshot again = made_up({goal("90'+6'", "Odegaard", true)}, 2);
  CHECK(shows(level, again) == CelebKind::LATE_GOAL);
  // A brace taken off, then another one at the same score.
  const GameSnapshot one = made_up({goal("20'", "Saka", true)}, 2);
  const GameSnapshot brace = made_up({goal("20'", "Saka", true), goal("50'", "Saka", true)}, 2);
  const GameSnapshot brace2 = made_up({goal("20'", "Saka", true), goal("61'", "Saka", true)}, 2);
  CHECK(shows(one, brace) == CelebKind::BRACE);
  CHECK(shows(one, brace) == CelebKind::NONE);
  CHECK(shows(one, brace2) == CelebKind::BRACE);
}

static int lit(const std::vector<uint16_t> &buf) {
  int n = 0;
  for (uint16_t v : buf)
    n += v != 0;
  return n;
}

// Every letter comes out as firmware/fonts/spleen-5x8.bdf draws it, a
// character at a time, read here from the font file itself.
static void test_caption_font() {
  std::ifstream bdf("../firmware/fonts/spleen-5x8.bdf");
  CHECK(bdf.good());
  std::string line;
  int code = -1, row = -1, letters = 0, wrong = 0;
  std::vector<uint16_t> buf;
  while (std::getline(bdf, line)) {
    if (line.rfind("ENCODING ", 0) == 0) {
      code = std::stoi(line.substr(9));
    } else if (line.rfind("BITMAP", 0) == 0) {
      row = 0;
      buf.assign(16 * 16, 0);
      if (code >= 32 && code <= 126)
        celeb_caption_draw(buf.data(), 16, 16, 16, CelebCaption{4, 0, 1, false}, std::string(1, (char) code), 0, 0, 0,
                           0, 1.0f);
    } else if (line.rfind("ENDCHAR", 0) == 0) {
      if (code >= 32 && code <= 126) {
        CHECK_EQ(row, 8);
        letters++;
      }
      row = -1;
    } else if (row >= 0 && code >= 32 && code <= 126) {
      // A caption 4 wide starts at (16 - 4) / 2; the outline's team color is black here
      const int bits = std::stoi(line, nullptr, 16);
      for (int x = 0; x < 5; x++)
        wrong += (buf[(size_t) (4 + row) * 16 + 6 + x] == 0xFFFF) != ((bits & (0x80 >> x)) != 0);
      row++;
    }
  }
  CHECK_EQ(letters, 95);
  CHECK_EQ(wrong, 0);
}

// The caption: it fits the board, waits for its frame, blinks, and stays
// in its own rows.
static void test_caption() {
  CHECK_EQ(celeb_caption_width("DREYER", 2), 58);
  auto fit = [](const char *words, int scale, int fw) {
    CelebCaptionFit f = celeb_caption_fit(words, scale, fw);
    return f.words + "@" + std::to_string(f.scale);
  };
  CHECK_EQ(fit("DREYER", 2, 64), std::string("DREYER@2"));
  CHECK_EQ(fit("ALAN PATRICK", 2, 128), std::string("ALAN PATRICK@2"));
  CHECK_EQ(fit("ALAN PATRICK", 2, 64), std::string("ALAN PATRICK@1"));
  CHECK_EQ(fit("LOPES CABRAL", 2, 64), std::string("CABRAL@2"));
  CHECK_EQ(fit("HAALAND", 2, 64), std::string("HAALAND@1"));
  CHECK_EQ(fit("ALEXANDER-ARNOLD", 2, 128), std::string("ALEXANDER-ARNOLD@1"));
  CHECK_EQ(fit("TRENT ALEXANDER-ARNOLD", 1, 64), std::string("ALEXANDER-AR@1"));
  CHECK_EQ(fit("89'", 3, 128), std::string("89'@3"));
  const int w = 64, h = 64;
  std::vector<uint16_t> buf((size_t) w * h, 0);
  CelebCaption c{21, 27, 2, false};
  celeb_caption_draw(buf.data(), w, h, w, c, "DREYER", 26, 2.0f, 0xEF0107, 0xFFFFFF, 1.0f);
  CHECK_EQ(lit(buf), 0);  // before its frame
  celeb_caption_draw(buf.data(), w, h, w, c, "DREYER", 27, 2.3f, 0xEF0107, 0xFFFFFF, 1.0f);
  CHECK(lit(buf) > 100);
  int outside = 0;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      if (buf[y * w + x] && (y < 20 || y > 21 + 16))
        outside++;
  CHECK_EQ(outside, 0);
  // Blinking: off half the time.
  CelebCaption b{38, 27, 2, true};
  int on = 0;
  for (int k = 0; k < 12; k++) {
    std::fill(buf.begin(), buf.end(), 0);
    celeb_caption_draw(buf.data(), w, h, w, b, "89'", 30, 2.5f + k / 12.0f, 0xEF0107, 0xFFFFFF, 1.0f);
    on += lit(buf) > 0;
  }
  CHECK(on >= 4 && on <= 8);
}

// Every pixel of the caption, against the outline worked out the slow way: a
// 3x3 square of the team's color stamped round each lit pixel, then the lit
// pixels in white. At every scale, with the words running off the top and the
// bottom of the board, and part way through a fade. '+' and 'T' fill the
// column that is blank in the other letters; at the end of the words their
// outline stops a pixel past them, as it always has.
static void test_caption_outline() {
  const int stride = 131;  // wider than the board, so a pixel past a row's end shows
  const uint32_t team = 0xEF0107;
  int captions = 0, wrong = 0;
  for (const char *words : {"SAKA", "ALAN PATRICK", "O'NEILL-J.", "89'", "90'+4'", "A", "+"}) {
    for (int fw : {64, 128}) {
      for (uint8_t scale = 1; scale <= 3; scale++) {
        for (int16_t top : {-20, -5, 0, 1, 21, 39, 55, 62, 63, 64, 66}) {
          for (float fade : {1.0f, 0.4f}) {
            const int fh = 64;
            const CelebCaption c{top, 0, scale, false};
            const std::vector<uint16_t> art((size_t) stride * fh, 0x1234);
            std::vector<uint16_t> want = art, got = art;
            const CelebCaptionFit fit = celeb_caption_fit(words, scale, fw);
            const int left = (fw - celeb_caption_width(fit.words, fit.scale)) / 2;
            const int y0 = top + (scale - fit.scale) * 4, k = (int) (fade * 256);
            const int last = left + celeb_caption_width(fit.words, fit.scale);
            auto put = [&](int x, int y, uint16_t color) {
              if (x >= 0 && x < fw && x <= last && y >= 0 && y < fh)
                want[(size_t) y * stride + x] = color;
            };
            for (bool white : {false, true})
              for (int y = 0; y < 8 * fit.scale; y++)
                for (int x = 0; x < celeb_caption_width(fit.words, fit.scale) + fit.scale; x++) {
                  if (!espn::detail::caption_on(fit.words, fit.scale, x, y))
                    continue;
                  if (white) {
                    put(left + x, y0 + y, espn::detail::caption565(0xFFFFFF, k));
                    continue;
                  }
                  for (int oy = -1; oy <= 1; oy++)
                    for (int ox = -1; ox <= 1; ox++)
                      put(left + x + ox, y0 + y + oy, espn::detail::caption565(team, k));
                }
            celeb_caption_draw(got.data(), fw, fh, stride, c, words, 0, 0, team, 0, fade);
            captions++;
            if (got != want && wrong++ < 5)
              printf("caption \"%s\" %d wide, scale %d, top %d, fade %.1f differs\n", words, fw, scale, top, fade);
          }
        }
      }
    }
  }
  CHECK_EQ(captions, 7 * 2 * 3 * 11 * 2);
  CHECK_EQ(wrong, 0);
}

// Every soccer show plays at both widths, draws on every frame, puts its
// caption over the art, and comes in under a few ms a frame on the host.
static void test_shows() {
  const CelebKind kinds[] = {CelebKind::BRACE, CelebKind::SOCCER_HAT_TRICK, CelebKind::PENALTY, CelebKind::LATE_GOAL};
  for (int w : {128, 64}) {
    for (CelebKind k : kinds) {
      const CelebArt *art = celeb_art_for(k, w);
      CHECK(art != nullptr);
      if (art == nullptr)
        continue;
      CHECK_EQ((int) art->w, w);
      CHECK_EQ((int) art->h, 64);
      CHECK_EQ((int) art->frames, 60);
      // The show lasts the frames, and each frame's runs cover the board
      // exactly; the first draws every pixel.
      const uint32_t ms = (uint32_t) art->frames * 1000 / art->fps;
      const uint32_t want_ms = k == CelebKind::PENALTY     ? kCelebPenaltyMs
                            : k == CelebKind::LATE_GOAL ? kCelebLateGoalMs
                                                        : kCelebBraceMs;
      CHECK(ms <= want_ms && ms + 1000 / art->fps >= want_ms);
      for (int n = 0; n < art->frames; n++) {
        const uint8_t *q = art->data + art->offsets[n], *end = art->data + art->offsets[n + 1];
        int px = 0;
        bool keeps = false;
        while (q < end) {
          keeps |= (*q >> 4) == kArtKeep;
          int len = (*q & 0x0F) + 1;
          q++;
          if (len == 16)
            len = 16 + *q++;
          px += len;
        }
        CHECK_EQ(px, (int) art->w * art->h);
        CHECK(q == end);
        if (n == 0)
          CHECK(!keeps);
      }
      CelebPlan p;
      p.kind = k;
      p.color = 0xEF0107;
      p.alt = 0xFFFFFF;
      p.line2 = k == CelebKind::LATE_GOAL ? "89'" : k == CelebKind::PENALTY ? "" : "SAKA";
      p.duration_ms = 5000;
      static Celebration show;
      std::vector<uint16_t> buf((size_t) w * 64, 0);
      CelebFrame f;
      f.px = buf.data();
      f.w = w;
      f.h = 64;
      f.stride = w;
      show.start(p, w, 64, 7);
      int frames = 0, dark = 0, white_late = 0;
      while (show.step(1.0f / 30)) {
        show.render(f);
        frames++;
        if (lit(buf) == 0)
          dark++;
        // The caption's rows after its frame: some white (0xFFFF) there.
        if (const CelebCaption *c = celeb_caption_for(k, w))
          if (frames > 30 * 3 && frames < 30 * 4)
            for (int y = c->y; y < c->y + 8 * c->scale; y++)
              for (int x = 0; x < w; x++)
                white_late += buf[y * w + x] == 0xFFFF;
      }
      CHECK(frames >= 140);
      CHECK(dark <= 2);  // the fade's very end may be black
      if (celeb_caption_for(k, w) != nullptr)
        CHECK(white_late > 0);
    }
  }
  CHECK(celeb_caption_for(CelebKind::PENALTY, 128) == nullptr);
  CHECK(celeb_caption_for(CelebKind::GOAL_NET, 64) == nullptr);
}

int main() {
  test_levels();
  test_latch();
  test_caption_font();
  test_caption();
  test_caption_outline();
  test_shows();
  test_minutes();
  test_brace();
  test_same_name();
  test_penalty();
  test_late_goal();
  test_made_up();
  printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
