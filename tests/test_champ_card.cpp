// Host tests for the Champions card (champ_card.h): which finals make a
// champion, the road there read from recorded postseason schedules (Indiana
// and Miami's 2025 College Football Playoff, Seattle's 2025 NFL playoffs),
// and frames at 64x64, 128x64 and 128x128. The scores and rounds expected
// below are the games as they were played, and the places on the screen come
// from the card's layout. Build with `make` in tests/.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "celebrate.h"
#include "champ_card.h"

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

static std::string slurp(const char *path) {
  std::ifstream in(path);
  CHECK(in.good());
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}

struct Text : ByteSource {
  std::string s;
  size_t at{0};
  explicit Text(std::string str) : s(std::move(str)) {}
  size_t next_block(char *dst, size_t n) override {
    const size_t k = std::min(n, this->s.size() - this->at);
    memcpy(dst, this->s.data() + this->at, k);
    this->at += k;
    return k;
  }
};
static bool road(Champ &c, const std::string &json) {
  Text t(json);
  return parse_champ_road(t, c);
}

// The two 2025 title games as recorded, read for the winner
static GameSnapshot cfp() {
  GameSnapshot g;
  CHECK(parse_scoreboard_str(slurp("fixtures/scoreboard_ncaa_cfp_final.json"), "401769076", 84, g));
  return g;
}
static GameSnapshot super_bowl(uint32_t team = 26) {
  GameSnapshot g;
  CHECK(parse_event_str(slurp("fixtures/event_nfl_super_bowl.json"), Sport::FOOTBALL, team, g, "401772988"));
  return g;
}

static bool is(const ChampGame &g, const char *round, int us, int them, const char *opp, uint32_t id) {
  return strcmp(g.round, round) == 0 && g.us == us && g.them == them && strcmp(g.opp, opp) == 0 && g.opp_id == id;
}

static void test_who() {
  // The names the board keeps for the two title games, from ESPN's headlines
  CHECK(tourney_title_named(short_game_name("College Football Playoff National Championship Presented by AT&T")) == 1);
  CHECK(tourney_title_named(short_game_name("Super Bowl LX")) == 2);
  CHECK(tourney_title_named(short_game_name("Super Bowl LXI")) == 2);
  for (const char *other : {"", "NFC Championship", "AFC Championship", "Pro Bowl", "NFC Wild Card Playoffs",
                            "College Football Playoff Semifinal at the Chick-fil-A Peach Bowl",
                            "College Football Playoff First Round Game", "Big Ten Championship",
                            "FCS Championship - Semifinals", "NCAA Women's Volleyball Championship"})
    CHECK(tourney_title_named(short_game_name(other)) == 0);

  const Champ iu = champ_from_final(cfp());
  CHECK(iu.tourney == 1 && iu.id == 84 && strcmp(iu.abbr, "IU") == 0);
  CHECK(iu.kickoff == 1768869000);  // Jan 20 2026 00:30 UTC
  CHECK(iu.n == 1 && !iu.road && is(iu.title(), "Title", 27, 21, "MIA", 2390));
  CHECK(iu.rgb == 0x970310);

  // The champion is the same whichever side the board follows
  const Champ sea = champ_from_final(super_bowl());
  const Champ from_ne = champ_from_final(super_bowl(17));
  CHECK(sea.tourney == 2 && sea.id == 26 && is(sea.title(), "SB", 29, 13, "NE", 17));
  CHECK(champ_same(sea, from_ne) && is(from_ne.title(), "SB", 29, 13, "NE", 17));
  CHECK(sea.rgb == from_ne.rgb && !champ_same(sea, iu));

  // ESPN corrects the final's score: the same title, with the new score, and
  // the road it already has kept
  GameSnapshot fixed = cfp();
  fixed.team_score = 28;
  Champ kept = iu;
  kept.game[1] = kept.game[0];
  kept.game[0].us = 38;
  kept.n = 2;
  const Champ again = champ_from_final(fixed);
  CHECK(champ_same(kept, again));
  champ_rescore(kept, again);
  CHECK(is(kept.title(), "Title", 28, 21, "MIA", 2390) && kept.n == 2 && kept.game[0].us == 38);

  // Not over, not played to the end, no winner, another game, another sport
  GameSnapshot g = cfp();
  g.state = GameState::IN;
  CHECK(champ_from_final(g).tourney == 0);
  g = cfp();
  g.completed = false;
  CHECK(champ_from_final(g).tourney == 0);
  g = cfp();
  g.team_score = g.opp_score;
  CHECK(champ_from_final(g).tourney == 0);
  g = cfp();
  g.game_name = "Peach Bowl";
  CHECK(champ_from_final(g).tourney == 0);
  g = cfp();
  g.sport = Sport::VOLLEYBALL;
  CHECK(champ_from_final(g).tourney == 0);
  CHECK(champ_from_final(GameSnapshot{}).tourney == 0);

  // Two days from the kickoff, as the tournament row
  CHECK(champ_on(iu, 1768869000 + 4 * 3600));
  CHECK(champ_on(iu, 1768869000 + 48 * 3600 - 1));
  CHECK(!champ_on(iu, 1768869000 + 48 * 3600));
  CHECK(!champ_on(iu, 1768869000 - 1));  // a clock set wrong
  CHECK(!champ_on(Champ{}, 1000));
}

static void test_win_words() {
  GameSnapshot g = cfp(), before = g;
  before.state = GameState::IN;
  before.completed = false;
  Splash win;
  win.text = "IU WINS!";
  win.color = 0x990000;
  g.team_alt = 0x0044FF;
  CelebPlan p = decide_celebration(before, g, win, CelebLevel::FULL, false);
  CHECK(p.kind == CelebKind::WIN && p.text == "CHAMPIONS!" && p.line2 == "27-21");
  CHECK(p.alt == celeb_bright(0x0044ff));
  p = decide_celebration(before, g, win, CelebLevel::SUBTLE, false);
  CHECK(p.kind == CelebKind::FLASH && p.text == "CHAMPIONS!");
  CHECK(decide_celebration(before, g, win, CelebLevel::OFF, false).kind == CelebKind::NONE);
  // The loser's panel says who won, and any other game's win is a win
  GameSnapshot lost = super_bowl(17), lost_before = lost;
  lost_before.state = GameState::IN;
  win.text = "SEA WINS!";
  p = decide_celebration(lost_before, lost, win, CelebLevel::FULL, false);
  CHECK(p.kind == CelebKind::MUTED && p.text == "SEA WINS!");
  // With no favorite in the game, or one on both sides, it says who won, at
  // full size, whichever side the board reads the game for
  p = decide_celebration(lost_before, lost, win, CelebLevel::FULL, true);
  CHECK(p.kind == CelebKind::WIN && p.text == "SEA WINS!" && p.line2 == "29-13");
  p = decide_celebration(lost_before, lost, win, CelebLevel::SUBTLE, true);
  CHECK(p.kind == CelebKind::FLASH && p.text == "SEA WINS!");
  win.text = "IU WINS!";
  p = decide_celebration(before, g, win, CelebLevel::FULL, true);
  CHECK(p.kind == CelebKind::WIN && p.text == "IU WINS!" && p.line2 == "27-21");
  CHECK(p.alt != celeb_bright(0x0044ff));  // one color's confetti, as any other win
  g.game_name = "Peach Bowl";
  win.text = "IU WINS!";
  p = decide_celebration(before, g, win, CelebLevel::FULL, false);
  CHECK(p.text == "IU WINS!" && p.alt == 0xFFFFFF);
}

static void test_road() {
  Champ iu = champ_from_final(cfp());
  const std::string json = slurp("fixtures/schedule_ncaa_ind_2025_post.json");
  CHECK(road(iu, json));
  CHECK(iu.road && iu.n == 3);
  CHECK(is(iu.game[0], "Rose", 38, 3, "ALA", 333));
  CHECK(is(iu.game[1], "Peach", 56, 22, "ORE", 2483));
  CHECK(is(iu.game[2], "Title", 27, 21, "MIA", 2390));
  // Read again, it doesn't add them twice
  CHECK(road(iu, json) && iu.n == 3 && is(iu.game[0], "Rose", 38, 3, "ALA", 333));

  Champ sea = champ_from_final(super_bowl());
  CHECK(road(sea, slurp("fixtures/schedule_nfl_sea_2025_post.json")));
  CHECK(sea.n == 3 && is(sea.game[0], "Div", 41, 6, "SF", 25) && is(sea.game[1], "NFC", 31, 27, "LAR", 14) &&
        is(sea.game[2], "SB", 29, 13, "NE", 17));

  // Miami played four. It lost this one: a champion's road is the same three
  // wins, and its title game comes from the final and not the schedule.
  GameSnapshot g = cfp();
  std::swap(g.team_score, g.opp_score);
  Champ mia = champ_from_final(g);
  CHECK(mia.id == 2390);
  CHECK(road(mia, slurp("fixtures/schedule_ncaa_mia_2025_post.json")));
  CHECK(mia.n == 4 && is(mia.game[0], "1st Rd", 10, 3, "TA&M", 245) && is(mia.game[1], "Cotton", 24, 14, "OSU", 194) &&
        is(mia.game[2], "Fiesta", 31, 27, "MISS", 145) && is(mia.game[3], "Title", 27, 21, "IU", 84));

  // A cut-off answer, no games yet, and last season's list leave the title alone
  Champ c = champ_from_final(cfp());
  CHECK(!road(c, json.substr(0, json.size() / 2)) && c.n == 1 && !c.road);
  CHECK(!road(c, "") && !road(c, "{}") && c.n == 1);
  CHECK(road(c, "{\"events\":[]}") && c.n == 1 && !c.road);
  c.kickoff += 370 * 86400;
  CHECK(road(c, json) && c.n == 1 && !c.road);
  // A score no game has: past an int16_t (70000 would wrap to 4464), past an
  // int, or below zero. It reads as 0, and the game keeps its place.
  for (const char *odd : {"70000", "4.29497e11", "-7", "1000"}) {
    std::string wild = json;
    const size_t at = wild.find("38.0");
    CHECK(at != std::string::npos);
    wild.replace(at, 4, odd);
    Champ w = champ_from_final(cfp());
    CHECK(road(w, wild) && w.n == 3 && is(w.game[0], "Rose", 0, 3, "ALA", 333));
  }
  Champ none;
  CHECK(!road(none, json) && none.n == 0);
}

static void test_rounds() {
  auto round = [](const char *headline, uint8_t n = 1) {
    char out[7];
    champ_round(headline, n, out);
    return std::string(out);
  };
  CHECK(round("College Football Playoff Quarterfinal at the Allstate Sugar Bowl") == "Sugar");
  CHECK(round("College Football Playoff Quarterfinal at the Goodyear Cotton Bowl Classic") == "Cotton");
  CHECK(round("College Football Playoff Semifinal at the Capital One Orange Bowl") == "Orange");
  CHECK(round("AFC Wild Card Playoffs") == "WC");
  CHECK(round("AFC Championship") == "AFC");
  CHECK(round("", 2) == "Rd 2");
  CHECK(round("College Football Playoff Semifinal", 3) == "Rd 3");
}

static void test_add() {
  Champ c = champ_from_final(cfp());
  auto at = [&](int days) {
    ChampGame g;
    g.at = c.kickoff - days * 86400;
    g.us = (int16_t) days;
    return g;
  };
  // Out of order, and one more than fits: the latest three stay
  for (int days : {10, 30, 20})
    champ_add(c, at(days));
  CHECK(c.n == 4 && c.game[0].us == 30 && c.game[1].us == 20 && c.game[2].us == 10 && c.title().us == 27);
  champ_add(c, at(40));
  CHECK(c.n == 4 && c.game[0].us == 30);
  champ_add(c, at(5));
  CHECK(c.game[0].us == 20 && c.game[1].us == 10 && c.game[2].us == 5 && c.title().us == 27);
}

// A canvas with a guard band after it, so a write past the picture shows
struct Pic {
  int w, h;
  std::vector<uint16_t> px;
  GamesCanvas c;
  Pic(int w_, int h_) : w(w_), h(h_), px((size_t) w_ * h_ + 256, 0xBEEF) {
    this->c.px = this->px.data();
    this->c.w = this->c.stride = w_;
    this->c.h = h_;
  }
  // The box holding every lit pixel of one color inside (x0, y0) to (x1, y1)
  struct Box {
    int x0{999}, y0{999}, x1{-1}, y1{-1}, n{0};
  };
  Box find(uint32_t rgb, int x0, int y0, int x1, int y1) const {
    GamesCanvas one = this->c;
    uint16_t px1 = 0;
    one.px = &px1, one.w = one.h = one.stride = 1;
    one.put(0, 0, rgb);
    Box b;
    for (int y = y0; y < y1; y++)
      for (int x = x0; x < x1; x++)
        if (this->px[(size_t) y * this->w + x] == px1) {
          b.x0 = std::min(b.x0, x), b.x1 = std::max(b.x1, x);
          b.y0 = std::min(b.y0, y), b.y1 = std::max(b.y1, y);
          b.n++;
        }
    return b;
  }
  bool guard() const {
    for (size_t i = (size_t) this->w * this->h; i < this->px.size(); i++)
      if (this->px[i] != 0xBEEF)
        return false;
    return true;
  }
  int lit() const {
    int n = 0;
    for (size_t i = 0; i < (size_t) this->w * this->h; i++)
      n += this->px[i] != 0;
    return n;
  }
};

static void test_frames() {
  Champ iu = champ_from_final(cfp());
  CHECK(road(iu, slurp("fixtures/schedule_ncaa_ind_2025_post.json")));
  Champ mia = iu;  // four games
  ChampGame first;
  first.at = iu.kickoff - 30 * 86400;
  champ_copy(first.round, sizeof(first.round), "1st Rd");
  champ_copy(first.opp, sizeof(first.opp), "TA&M");
  first.us = 10, first.them = 3;
  champ_add(mia, first);
  // A flat 32 px logo in a color nothing else has
  std::vector<uint8_t> logo(32 * 32 * 3, 0xFF);
  for (size_t i = 0; i < 32 * 32; i++)
    logo[i * 2] = 0x1F, logo[i * 2 + 1] = 0x00;  // RGB565 blue
  const uint32_t blue = 0x0000F8;
  SpotPic pics[1 + kChampGames], none[1 + kChampGames];
  for (SpotPic &p : pics)
    p = SpotPic{logo.data(), 32, 32};

  // No confetti, the road all in: the layout by itself
  Pic wide(128, 64);
  champ_draw(wide.c, iu, 10000, pics, false);
  Pic::Box b = wide.find(blue, 0, 0, 128, 64);
  CHECK(b.x0 == 2 && b.y0 == 2 && b.x1 == 33 && b.y1 == 33);
  b = wide.find(kGamesGold, 0, 0, 128, 64);  // two gold lines centered on 82
  CHECK(b.n > 0 && b.y0 >= 3 && b.y1 < 27 && b.x0 + b.x1 >= 160 && b.x0 + b.x1 <= 168);
  for (int row = 0; row < 3; row++) {
    b = wide.find(kGamesGrey, 0, 38 + row * 9, 128, 46 + row * 9);  // "Rose", "Peach", "Title"
    CHECK(b.n > 0 && b.x0 >= 6 && b.x1 < 36);
    b = wide.find(kGamesWhite, 0, 38 + row * 9, 128, 46 + row * 9);  // "W 38-3"
    CHECK(b.n > 0 && b.x0 >= 40 && b.x1 < 84);
  }
  CHECK(wide.guard());
  // The first row slides in alone; the second is not there yet
  champ_draw(wide.c, iu, 100, pics, false);
  CHECK(wide.find(kGamesWhite, 0, 38, 80, 64).n == 0 && wide.find(kGamesWhite, 80, 38, 128, 46).n > 0);
  champ_draw(wide.c, iu, 700, pics, false);
  CHECK(wide.find(kGamesWhite, 40, 38, 84, 46).n > 0 && wide.find(kGamesWhite, 0, 47, 128, 64).n == 0);
  // No road read: the champion and the score alone
  Champ bare = champ_from_final(cfp());
  champ_draw(wide.c, bare, 10000, pics, false);
  CHECK(wide.find(kGamesGrey, 0, 36, 128, 64).n == 0 && wide.find(kGamesGold, 0, 0, 128, 64).n > 0);

  // 128x128: the logo at 64 px, the opponents' at 16 in a row under it
  Pic tall(128, 128);
  champ_draw(tall.c, iu, 10000, pics, false);
  b = tall.find(blue, 0, 0, 128, 64);
  CHECK(b.x0 == 32 && b.y0 == 0 && b.x1 == 95 && b.y1 == 63);
  for (int i = 0; i < 3; i++) {
    b = tall.find(blue, 1 + i * 42, 92, 43 + i * 42, 108);
    CHECK(b.x0 == 14 + i * 42 && b.x1 == 29 + i * 42 && b.y0 == 92 && b.y1 == 107);
  }
  CHECK(tall.guard());
  // Miami's orange at half brightness; New England's navy would be too dark
  CHECK(games_peak(champ_look(iu).them) >= 100 && champ_look(iu).them != kGamesGrey);
  CHECK(champ_look(champ_from_final(super_bowl())).them == kGamesGrey);
  // Four columns, none running into the next
  champ_draw(tall.c, mia, 10000, pics, false);
  for (int i = 0; i < 4; i++) {
    b = tall.find(blue, i * 32, 92, 32 + i * 32, 108);
    CHECK(b.x0 == 8 + i * 32 && b.x1 == 23 + i * 32);
    CHECK(tall.find(kGamesWhite, i * 32, 118, i * 32 + 1, 128).n == 0);
  }

  // One module: the road rolls past under the score, gone when the turn ends
  Pic one(64, 64);
  champ_draw(one.c, iu, 0, pics, false);
  CHECK(one.find(kGamesWhite, 0, 56, 64, 64).n == 0);
  champ_draw(one.c, iu, 3000, pics, false);  // 60 frames in, it starts at x 4
  b = one.find(kGamesWhite, 0, 56, 64, 64);
  CHECK(b.n > 0 && b.x0 == 4);
  champ_draw(one.c, iu, champ_up_ms(iu, false) - kChampOpenMs - 50, pics, false);
  CHECK(one.find(kGamesWhite, 0, 56, 60, 64).n == 0);
  b = one.find(kGamesGold, 0, 33, 64, 41);
  CHECK(b.n > 0 && b.x0 > 5 && b.x1 < 58);
  CHECK(one.guard());

  // The opening fades to black behind the word, and confetti follows it
  champ_draw(wide.c, iu, 0, none, true);
  CHECK(wide.find(kGamesWhite, 0, 24, 128, 40).n > 0);
  CHECK(wide.px[0] != 0);
  champ_draw(wide.c, iu, 500, none, true);
  CHECK(wide.px[0] == 0 && wide.find(kGamesGold, 0, 24, 128, 40).n > 0);
  champ_draw(wide.c, iu, 10000, pics, false);
  const std::vector<uint16_t> still = wide.px;
  const int plain = wide.lit();
  int fewest = 999;
  for (uint32_t ms = 10000; ms < 20000; ms += 50) {
    champ_draw(wide.c, iu, ms + kChampOpenMs, pics, true);
    fewest = std::min(fewest, wide.lit() - plain);
    for (size_t i = 0; i < 128 * 64; i++)
      if (still[i] != 0 && wide.px[i] != still[i]) {
        CHECK(false);  // a flake landed on the card's own words
        ms = 20000;
        break;
      }
  }
  CHECK(fewest >= 8);
  CHECK(wide.guard());
}

// Who gets the card: Indiana (84) beat Miami (2390)
static void test_fans() {
  const Champ c = champ_from_final(cfp());
  const ChampFan iu{84, true}, iu_out{84, false}, mia{2390, true}, mia_out{2390, false}, other{194, true};
  auto got = [&](std::vector<ChampFan> f, bool row) { return champ_for(c, f.data(), f.size(), row); };
  CHECK(!got({}, false) && !got({other}, false));  // follows neither team, no row
  CHECK(got({}, true) && got({other}, true));      // the row plays
  CHECK(got({iu}, false) && got({other, iu}, false));
  CHECK(got({mia, iu}, false) && got({mia, iu}, true));  // follows both
  CHECK(!got({mia}, false) && !got({mia}, true));        // follows the team that lost
  // A playlist plays without them
  CHECK(!got({iu_out}, false) && !got({other, iu_out}, false) && !got({mia_out}, true));
}

// Every size and team name the card may get writes nothing past the picture,
// from the first frame to the last, and its lines fit across it: text cut off
// by an edge would light the edge's column
static void test_all_fit() {
  for (const char *abbr : {"IU", "TA&M", "MINNX"})
    for (int n = 1; n <= 4; n++) {
      Champ c = champ_from_final(cfp());
      champ_copy(c.abbr, sizeof(c.abbr), abbr);
      champ_copy(c.game[0].opp, sizeof(c.game[0].opp), abbr);
      c.game[0].us = 100, c.game[0].them = 99;
      for (int i = 1; i < n; i++) {
        ChampGame g;
        g.at = c.kickoff - i * 86400;
        champ_copy(g.round, sizeof(g.round), "Orange");
        champ_copy(g.opp, sizeof(g.opp), abbr);
        g.us = 100, g.them = 99;
        champ_add(c, g);
      }
      c.road = n > 1;
      char line[kChampLine];
      champ_road_line(c, line);
      CHECK(strlen(line) + 1 < sizeof(line));
      CHECK(champ_up_ms(c, true) == kChampUpMs && champ_up_ms(c, false) >= kChampUpMs / 2 &&
            champ_up_ms(c, false) <= 40000);
      const SpotPic none[1 + kChampGames];
      for (int size = 0; size < 3; size++) {
        Pic p(size == 0 ? 64 : 128, size == 2 ? 128 : 64);
        for (uint32_t ms = 0; ms < 30000; ms += 350)
          champ_draw(p.c, c, ms, none, true);
        CHECK(p.guard() && p.lit() > 100);
        if (size != 0 || n == 1) {  // the road rolls across one module
          champ_draw(p.c, c, 20000, none, false);
          for (int y = 0; y < p.c.h; y++)
            CHECK(p.px[y * p.c.w] == 0 && p.px[y * p.c.w + p.c.w - 1] == 0);
        }
      }
    }
  Pic p(128, 64);
  const SpotPic none[1 + kChampGames];
  champ_draw(p.c, Champ{}, 5000, none, true);
  CHECK(p.lit() == 0);
}

int main() {
  test_who();
  test_win_words();
  test_road();
  test_rounds();
  test_add();
  test_frames();
  test_fans();
  test_all_fit();
  printf("champ_card: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
