// Host tests for Team up (team_up.h): the notes on the wire, who keeps a game
// two panels want, panels that leave, join late, lose Wi-Fi or run other
// firmware, and what a stranger's note can do. Build with `make` in tests/.
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "live_scan.h"
#include "sport_turn.h"
#include "team_up.h"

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

constexpr int64_t kNow = 1766360000;  // 2025-12-21
constexpr uint8_t NFL = (uint8_t) League::NFL, NHL = (uint8_t) League::NHL, NBA = (uint8_t) League::NBA;
constexpr uint32_t DAL = 6, PHI = 21;

static PanelId panel(uint8_t last) { return {{2, 0, 0, 0, 0, last}}; }
static GameClaim claim(uint64_t event, uint32_t since, ClaimRank rank = ClaimRank::PICK) {
  GameClaim c;
  c.rank = rank;
  c.league = NFL;
  c.event = event;
  c.since = since;
  return c;
}
static TeamNote beat(uint8_t from, uint32_t seq, const GameClaim &c, int64_t at = kNow, const char *name = "Den") {
  TeamNote t;
  t.from = panel(from);
  t.time = (uint32_t) at;
  t.seq = seq;
  t.claim = c;
  strncpy(t.name, name, kNickMax);
  return t;
}
static TeamScore touchdown(int us, int them) {
  return {CelebKind::TOUCHDOWN, NFL, DAL, 401772980, (uint16_t) us, (uint16_t) them, 0x003B75, PHI};
}

// The published SipHash-2-4 test vectors: key 00 to 0f, input 00, 01, 02...
static void test_siphash() {
  uint8_t in[15];
  for (int i = 0; i < 15; i++)
    in[i] = (uint8_t) i;
  const uint64_t k0 = 0x0706050403020100ull, k1 = 0x0f0e0d0c0b0a0908ull;
  CHECK(espn::detail::siphash24(k0, k1, in, 0) == 0x726fdb47dd0e0e31ull);
  CHECK(espn::detail::siphash24(k0, k1, in, 15) == 0xa129ca6149be45e5ull);
}

static void test_notes() {
  const TeamKey none = team_key(""), ours = team_key("sunday");
  uint8_t buf[kNoteMax];
  GameClaim c = claim(401772980, 1766350000, ClaimRank::FAVORITE);
  c.left = DAL;
  c.right = PHI;
  TeamNote out = beat(7, 42, c), in;
  out.ask = true;
  size_t n = note_write(out, ours, buf);
  // A note is one small packet: 24 of header, 22 of claim, the name, 10 of another panel, 8 of signature.
  CHECK(n == 24 + 22 + 1 + 3 + 10 + 8);
  CHECK(note_read(buf, n, ours, in) == NoteRead::OK);
  CHECK(in.kind == NoteKind::BEAT && in.from == panel(7) && in.time == (uint32_t) kNow && in.seq == 42 && in.ask);
  CHECK(in.claim == c && std::string(in.name) == "Den");
  // The longest name still leaves room for the signature.
  out = beat(7, 43, c, kNow, "abcdefghijklmnopqrstuvwxyzabcdefghijklmnop");
  n = note_write(out, ours, buf);
  CHECK(n <= kNoteMax && note_read(buf, n, ours, in) == NoteRead::OK && strlen(in.name) == kNickMax);

  TeamNote s;
  s.kind = NoteKind::SCORE;
  s.from = panel(7);
  s.score = touchdown(20, 14);
  s.age_ms = 700;
  s.ours = true;
  n = note_write(s, none, buf);
  CHECK(note_read(buf, n, none, in) == NoteRead::OK && in.kind == NoteKind::SCORE);
  CHECK(in.score.kind == CelebKind::TOUCHDOWN && in.score.team == DAL && in.score.event == 401772980 &&
        in.score.us == 20 && in.score.them == 14 && in.score.rgb == 0x003B75 &&
        in.score.other == PHI && in.age_ms == 700 && in.ours && !in.ask);

  // Another word, one changed byte, a note cut short at any length, noise.
  CHECK(note_read(buf, n, ours, in) == NoteRead::OTHER_WORD);
  for (size_t i = 4; i < n; i++) {
    buf[i] ^= 1;
    CHECK(note_read(buf, n, none, in) == NoteRead::OTHER_WORD);
    buf[i] ^= 1;
  }
  for (size_t len = 0; len < n; len++)
    CHECK(note_read(buf, len, none, in) != NoteRead::OK);
  uint8_t noise[200];
  for (size_t i = 0; i < sizeof(noise); i++)
    noise[i] = (uint8_t) (i * 37);
  CHECK(note_read(noise, sizeof(noise), none, in) == NoteRead::NOT_OURS);
}

// Signs a note again after the test changed it, as other firmware would send it.
static void sign(std::vector<uint8_t> &b, const TeamKey &k) {
  const uint64_t sig = espn::detail::siphash24(k.k0, k.k1, b.data(), b.size());
  for (int i = 0; i < 8; i++)
    b.push_back((uint8_t) (sig >> (8 * i)));
}

static void test_other_firmware() {
  const TeamKey none = team_key("");
  uint8_t buf[kNoteMax];
  TeamNote in;
  size_t n = note_write(beat(3, 1, claim(5, 100)), none, buf);
  // Later firmware adds a field at the end: this one reads the rest.
  std::vector<uint8_t> later(buf, buf + n - 8);
  later.insert(later.end(), {1, 2, 3, 4, 5});
  sign(later, none);
  CHECK(note_read(later.data(), later.size(), none, in) == NoteRead::OK && in.claim.event == 5);
  // One that says it can't be read this way is left alone.
  std::vector<uint8_t> v2(buf, buf + n - 8);
  v2[4] = kTeamVersion + 1;
  sign(v2, none);
  CHECK(note_read(v2.data(), v2.size(), none, in) == NoteRead::OTHER_VERSION);
  // A kind, a reason or a name length this firmware doesn't have.
  std::vector<uint8_t> kind(buf, buf + n - 8);
  kind[5] = 9;
  sign(kind, none);
  CHECK(note_read(kind.data(), kind.size(), none, in) == NoteRead::NOT_OURS);
  std::vector<uint8_t> rank(buf, buf + n - 8);
  rank[24] = 200;
  sign(rank, none);
  CHECK(note_read(rank.data(), rank.size(), none, in) == NoteRead::OK && !in.claim.on());
  std::vector<uint8_t> name(buf, buf + n - 8);
  name[24 + 22] = 250;
  sign(name, none);
  CHECK(note_read(name.data(), name.size(), none, in) == NoteRead::NOT_OURS);
}

static void test_who_keeps() {
  // For every pair of holds, exactly one of the two panels keeps the game.
  std::vector<GameClaim> holds;
  for (ClaimRank r : {ClaimRank::PICK, ClaimRank::FAVORITE, ClaimRank::PINNED})
    for (uint32_t since : {100u, 200u})
      holds.push_back(claim(9, since, r));
  for (const auto &a : holds)
    for (const auto &b : holds)
      CHECK(claim_beats(a, panel(1), b, panel(2)) != claim_beats(b, panel(2), a, panel(1)));
  CHECK(claim_beats(claim(9, 200, ClaimRank::FAVORITE), panel(2), claim(9, 100), panel(1)));  // whose team it is
  CHECK(claim_beats(claim(9, 100), panel(2), claim(9, 200), panel(1)));                       // had it first
  CHECK(claim_beats(claim(9, 100), panel(1), claim(9, 100), panel(2)));                       // the same second

  Teammates t;
  t.me = panel(2);
  CHECK(t.hear(beat(1, 1, claim(9, 100)), 1000, kNow) == Teammates::Heard::CHANGED);
  CHECK(t.taken(claim(9, 200)) && !t.taken(claim(9, 50)) && !t.taken(claim(8, 200)));
  CHECK(!t.taken(claim(9, 200, ClaimRank::FAVORITE)));
  // A game this panel isn't on yet: being first is no reason, a better one is.
  CHECK(t.taken(claim(9, 50).later()) && !t.taken(claim(9, 50, ClaimRank::FAVORITE).later()));
  // The same number in another league is another game.
  GameClaim nhl = claim(9, 200);
  nhl.league = NHL;
  CHECK(!t.taken(nhl));
  CHECK(!t.taken(GameClaim{}));
}

static void test_coming_and_going() {
  Teammates t;
  t.me = panel(2);
  t.hear(beat(1, 1, claim(9, 100)), 1000, kNow);
  t.hear(beat(3, 1, claim(8, 100)), 1000, kNow);
  CHECK(t.size() == 2);
  // The same again is nothing new; a new game is.
  CHECK(t.hear(beat(1, 2, claim(9, 100)), 4000, kNow + 3) == Teammates::Heard::BEAT);
  CHECK(t.hear(beat(1, 3, claim(7, 130)), 5000, kNow + 4) == Teammates::Heard::CHANGED);
  CHECK(t.taken(claim(7, 200)) && !t.taken(claim(9, 200)));
  // Panel 3 lost power at 1000: gone kTeamGoneMs later, and its game is free.
  CHECK(!t.forget(1000 + kTeamGoneMs - 1) && t.taken(claim(8, 200)));
  CHECK(t.forget(1000 + kTeamGoneMs) && t.size() == 1 && !t.taken(claim(8, 200)));
  // Panel 1 said goodbye: gone at once. A second goodbye says nothing.
  TeamNote bye;
  bye.kind = NoteKind::BYE;
  bye.from = panel(1);
  bye.time = (uint32_t) kNow + 5;
  bye.seq = 4;
  CHECK(t.hear(bye, 6000, kNow + 5) == Teammates::Heard::CHANGED && t.size() == 0);
  bye.seq = 5;
  CHECK(t.hear(bye, 6000, kNow + 5) == Teammates::Heard::NOTHING);
  // Back after a restart, its count starting over: the clock says it is new.
  CHECK(t.hear(beat(1, 1, claim(7, 140), kNow + 20), 21000, kNow + 20) == Teammates::Heard::CHANGED);
  // The clock running over 2^32 ms doesn't lose anyone.
  Teammates w;
  w.me = panel(2);
  w.hear(beat(1, 1, claim(9, 100)), 0xFFFFFF00u, kNow);
  CHECK(!w.forget(0x100) && w.size() == 1);
}

// A note also goes straight to each panel heard, at the address its last good one came from.
static void test_straight_to_a_panel() {
  Teammates t;
  t.me = panel(2);
  t.hear(beat(1, 1, claim(9, 100)), 1000, kNow, 0x0A01A8C0);
  t.hear(beat(3, 1, claim(8, 100)), 1000, kNow, 0x0B01A8C0);
  t.hear(beat(4, 1, claim(7, 100)), 1000, kNow);
  CHECK(t.at(0).addr == 0x0A01A8C0 && t.at(1).addr == 0x0B01A8C0 && t.at(2).addr == 0);
  // Each gets one in three beats, and never on the same beat with three or fewer; one with no address none.
  for (uint32_t n = 0; n < 6; n++) {
    CHECK(t.direct(0, n) == (n == 0 || n == 3));
    CHECK(t.direct(1, n) == (n == 2 || n == 5));
    CHECK(!t.direct(2, n));
  }
  // The same note again from somewhere else moves nothing; its next one does, after a new address from the router.
  CHECK(t.hear(beat(1, 1, claim(9, 100)), 1100, kNow, 0x6301A8C0) == Teammates::Heard::NOTHING);
  CHECK(t.at(0).addr == 0x0A01A8C0);
  t.hear(beat(1, 2, claim(9, 100)), 2500, kNow + 1, 0x0C01A8C0);
  CHECK(t.at(0).addr == 0x0C01A8C0);
}

// 192.168.1.<last> as a socket has it.
static uint32_t home(uint8_t last) {
  const uint8_t b[4] = {192, 168, 1, last};
  uint32_t a;
  memcpy(&a, b, 4);
  return a;
}

// Panels 1 and 2 are on an access point that passes no broadcast on; panel 3
// hears both and tells each of the other.
static void test_introduced() {
  Teammates three;
  three.me = panel(3);
  three.hear(beat(1, 1, claim(9, 100)), 1000, kNow, home(11));
  three.hear(beat(2, 1, claim(8, 100)), 1000, kNow, home(12));
  TeamNote a = beat(3, 1, claim(7, 100)), b = beat(3, 2, claim(7, 100));
  three.tell(a, 0);
  three.tell(b, 1);
  CHECK(a.other == panel(1) && a.other_addr == home(11) && b.other == panel(2) && b.other_addr == home(12));
  uint8_t out[kNoteMax];
  TeamNote read;
  const TeamKey key = team_key("");
  CHECK(note_read(out, note_write(b, key, out), key, read) == NoteRead::OK);
  CHECK(read.other == panel(2) && read.other_addr == home(12));

  Teammates one;
  one.me = panel(1);
  CHECK(one.hello(a, home(13)) == 0);         // that's this panel
  CHECK(one.hello(b, home(13)) == home(12));  // says hello to panel 2
  one.hear(beat(2, 5, claim(8, 100)), 1000, kNow, home(12));
  CHECK(one.hello(b, home(13)) == 0);  // which answered
  // Nowhere but beside the teller: not on another network, not to every device at once.
  Teammates new_one;
  new_one.me = panel(4);
  TeamNote bad = b;
  const uint8_t away[4] = {8, 8, 8, 8};
  memcpy(&bad.other_addr, away, 4);
  CHECK(new_one.hello(bad, home(13)) == 0);
  bad.other_addr = home(255);
  CHECK(new_one.hello(bad, home(13)) == 0);
  bad.other_addr = 0xFFFFFFFFu;
  CHECK(new_one.hello(bad, home(13)) == 0);
  bad.other_addr = 0;
  CHECK(new_one.hello(bad, home(13)) == 0);
  // Alone there is nobody to tell of.
  Teammates alone;
  TeamNote c = beat(1, 1, claim(9, 100));
  alone.tell(c, 7);
  CHECK(c.other_addr == 0);
}

static void test_strangers() {
  Teammates t;
  t.me = panel(2);
  t.hear(beat(1, 10, claim(9, 100)), 1000, kNow);
  // A recorded note sent again, now or tomorrow, and a clock that is far off.
  CHECK(t.hear(beat(1, 10, claim(5, 1)), 1100, kNow) == Teammates::Heard::NOTHING);
  CHECK(t.hear(beat(1, 9, claim(5, 1)), 1100, kNow) == Teammates::Heard::NOTHING);
  CHECK(t.hear(beat(4, 1, claim(5, 1)), 1100, kNow + 86400) == Teammates::Heard::NOTHING);
  CHECK(t.hear(beat(4, 1, claim(5, 1), kNow + 3600), 1100, kNow) == Teammates::Heard::NOTHING);
  CHECK(t.hear(beat(2, 99, claim(5, 1)), 1100, kNow) == Teammates::Heard::NOTHING);  // says it is this panel
  CHECK(!t.taken(claim(5, 100)));
  // A thousand made-up panels fill the table and stop there; panel 1 stays.
  for (int i = 0; i < 1000; i++) {
    TeamNote n = beat(0, 1, claim(1000 + i, 1));
    n.from.b[1] = (uint8_t) (i >> 8);
    n.from.b[5] = (uint8_t) i;
    n.from.b[0] = 6;
    t.hear(n, 1200, kNow);
  }
  CHECK(t.size() == kTeamPeers && t.taken(claim(9, 200)));
  // A name that isn't text comes out clean.
  Teammates u;
  u.me = panel(2);
  u.hear(beat(1, 1, claim(9, 100), kNow, "D\x01" "en\xff\x1b[2J"), 1000, kNow);
  for (char c : u.name(0))
    CHECK((uint8_t) c >= ' ' && (uint8_t) c < 0x7f);
}

static void test_offer() {
  PrefsTeam off{}, split{};
  split.mode = (uint8_t) TeamUp::SPLIT;
  // A new panel may be offered it; Not now ends that, and 1 brings it back.
  CHECK(team_answered(off, off, -1) == 0 && team_answered(off, off, 1) == 1);
  PrefsTeam no = off;
  no.answered = 1;
  CHECK(team_answered(no, no, -1) == 1 && team_answered(no, no, 0) == 0);
  // Turned on, or off again, there's nothing left to offer.
  CHECK(team_answered(split, off, -1) == 1 && team_answered(off, split, -1) == 1 && team_answered(split, split, 0) == 1);
}

// Panel 1 reads a big score, then only redraws its board: every minute, or on
// each read ESPN doesn't answer. team_score_ runs on every draw, and panel 2
// celebrates what it is told. One score is one celebration, however long it lasts.
static void test_redraws() {
  TeamScores one, two;
  uint32_t ms = 1000000;
  auto draw = [&](const TeamScore &s) {
    if (!one.news(s) || one.seen(s, ms))
      return 0;
    one.keep(s, ms);
    return (int) two.take(s, ms);
  };
  const TeamScore quiet{};  // a read with nothing new in it
  TeamScore win = touchdown(23, 20);
  win.kind = CelebKind::WIN;
  int played = draw(win);
  for (int i = 0; i < 180; i++) {  // three hours with the clock up
    ms += 60000;
    played += draw(win);
  }
  CHECK(played == 1);
  // A touchdown, then no answer from ESPN for half an hour.
  ms += 600000;
  played = draw(quiet) + draw(touchdown(20, 14));
  for (uint32_t wait : {10000u, 20000u, 40000u, 80000u, 160000u, 300000u, 300000u, 300000u, 300000u, 300000u}) {
    ms += wait;
    played += draw(touchdown(20, 14));
  }
  CHECK(played == 1);
  // ESPN is back: the extra point is no news, the next touchdown is.
  ms += 10000;
  CHECK(draw(quiet) == 0);
  ms += 600000;
  CHECK(draw(touchdown(27, 14)) == 1);
  // Taken off after the review, and scored again two minutes later to the same number.
  ms += 30000;
  auto read = [&](int us) { one.board(NFL, touchdown(0, 0).event, DAL, (uint16_t) us, PHI, 14, false, ms); };
  read(27);
  ms += 10000;
  read(20);
  CHECK(draw(quiet) == 0);
  ms += 120000;
  read(20);
  CHECK(draw(touchdown(27, 14)) == 1 && draw(touchdown(27, 14)) == 0);
  // Smaller scores never are, and the same numbers in another game are another score.
  TeamScore kick = touchdown(30, 14);
  kick.kind = CelebKind::WAVE;
  CHECK(!one.news(kick));
  TeamScore other = touchdown(27, 14);
  CHECK(one.news(other));
  other.event++;
  CHECK(one.news(other) && !one.news(other));
}

// Three panels on DAL's game. Two read the touchdown at once and the third
// late: from 60 seconds to 11 minutes, it is one celebration each. Then it is
// taken off on review and scored again.
static void test_late_read() {
  for (uint32_t late : {60000u, 100000u, 110000u, 300000u, 660000u}) {
    TeamScores p[3];
    int played[3] = {};
    int score[3] = {14, 14, 14};
    uint32_t ms = 5000000;
    // A read on panel i, as team_score_ and team_take_ go
    auto read = [&](int i, int now) {
      const TeamScore s = now > score[i] ? touchdown(now, 14) : TeamScore{};
      score[i] = now;
      p[i].board(NFL, touchdown(0, 0).event, 6, (uint16_t) now, 21, 14, false, ms);
      if (!p[i].news(s) || p[i].seen(s, ms))
        return;
      p[i].keep(s, ms, true);
      played[i]++;
      for (int k = 0; k < 3; k++)
        played[k] += k != i && p[k].take(s, ms) ? 1 : 0;
    };
    // Reads every 10 seconds, the third panel's old score up until its own
    auto until = [&](uint32_t end, int a, int c) {
      for (; ms < end; ms += 10000) {
        read(0, a);
        read(1, a);
        read(2, c);
      }
    };
    const uint32_t scored = ms;
    until(scored + late, 21, 14);
    until(scored + late + 60000, 21, 21);
    CHECK(played[0] == 1 && played[1] == 1 && played[2] == 1);
    // One old read from ESPN's cache is not a score taken back.
    read(0, 14);
    ms += 10000;
    until(ms + 200000, 21, 21);
    CHECK(played[0] == 1 && played[1] == 1 && played[2] == 1);
    // Off on review for two minutes, then another touchdown to the same 21.
    until(ms + 120000, 14, 14);
    until(ms + 60000, 21, 21);
    CHECK(played[0] == 2 && played[1] == 2 && played[2] == 2);
  }
  // A panel that had the touchdown and has another game on now can't see it
  // taken off: the next one to the same number plays there, told by the other.
  {
    TeamScores p;
    const uint64_t event = touchdown(0, 0).event;
    p.keep(touchdown(21, 14), 1000, true);
    p.board(NFL, event, DAL, 21, PHI, 14, false, 2000);
    CHECK(!p.take(touchdown(21, 14), 110000));  // on the game: told late, not new
    p.board(NFL, event + 1, 1, 0, 2, 0, false, 110000);
    CHECK(p.take(touchdown(21, 14), 180000));
  }
  // The extra point alone taken off is not the touchdown taken off.
  {
    TeamScores p;
    p.keep(touchdown(21, 14), 1000, true);
    for (uint32_t ms = 2000; ms < 200000; ms += 10000)
      p.board(NFL, touchdown(0, 0).event, DAL, 20, PHI, 14, false, ms);
    CHECK(p.seen(touchdown(20, 14), 200000, true));
  }
#if LEAGUE_EPL() && LEAGUE_UCL()
  // A goal another panel read in the league, taken off in this panel's own
  // read of the same game under the cup.
  {
    TeamScores p;
    TeamScore goal = touchdown(1, 0);
    goal.kind = CelebKind::GOAL_NET;
    goal.league = (uint8_t) League::EPL;
    p.keep(goal, 1000, true);
    CHECK(p.seen(goal, 2000));
    p.board((uint8_t) League::UCL, goal.event, DAL, 0, PHI, 0, false, 2000);
    p.board((uint8_t) League::UCL, goal.event, DAL, 0, PHI, 0, false, 2000 + kTeamBackHoldMs);
    CHECK(!p.seen(goal, 2000 + kTeamBackHoldMs));
  }
#endif
  // A win ESPN took back: the game goes on, and is won later at the same score.
  TeamScores t;
  TeamScore win = touchdown(21, 14);
  win.kind = CelebKind::WIN;
  t.keep(win, 1000);
  t.board(NFL, win.event, 21, 14, 6, 21, true, 2000);  // the board has DAL on the other side
  CHECK(t.seen(win, 3000));
  t.board(NFL, win.event, 21, 14, 6, 21, false, 10000);
  t.board(NFL, win.event, 21, 14, 6, 21, false, 99000);
  CHECK(t.seen(win, 99000));
  t.board(NFL, win.event, 21, 14, 6, 21, false, 100000);
  CHECK(!t.seen(win, 100000));
  // Another game's score says nothing about this one.
  t.keep(win, 200000);
  t.board(NFL, win.event, 6, 21, 21, 14, true, 200000);
  t.board(NFL, win.event + 1, 6, 0, 21, 0, false, 200000);
  t.board(NFL, win.event + 1, 6, 0, 21, 0, false, 400000);
  CHECK(t.seen(win, 400000));
}

static void test_scores() {
  TeamScores s;
  // This panel read it first: nothing the others say plays it again, with
  // the extra point or without.
  s.keep(touchdown(20, 14), 1000);
  CHECK(!s.take(touchdown(20, 14), 1200) && !s.take(touchdown(21, 14), 1300) && s.seen(touchdown(21, 14), 1300));
  // Nor from a panel that held it back 90 s for its TV, and read it later too.
  CHECK(!s.take(touchdown(20, 14), 1000 + 105000));
  // Another touchdown, and the win, are new.
  CHECK(!s.seen(touchdown(27, 14), 60000));
  TeamScore win = touchdown(21, 14);
  win.kind = CelebKind::WIN;
  CHECK(!s.seen(win, 2000) && s.take(win, 2000));
  // Three copies of one score play once.
  CHECK(s.take(touchdown(27, 14), 20000) && !s.take(touchdown(27, 14), 20250) && !s.take(touchdown(27, 14), 20700));
  // A flood of made-up scores plays one every kTeamCelebGapMs.
  int played = 0;
  for (uint32_t ms = 100000; ms < 160000; ms += 100)
    played += s.take(touchdown((int) (ms / 100), 0), ms);
  CHECK(played == 8);  // 60 s at one every 8 s
  // Only the big ones: a run, a basket or a kind that doesn't exist never does.
  TeamScore wave = touchdown(60, 0);
  wave.kind = CelebKind::WAVE;
  CHECK(!s.take(wave, 400000));
  for (CelebKind k :
       {CelebKind::TOUCHDOWN, CelebKind::HOME_RUN, CelebKind::GOAL_NET, CelebKind::GOAL_LAMP, CelebKind::WIN})
    CHECK(team_celeb_kind(k));
  for (CelebKind k : {CelebKind::THREE, CelebKind::WAVE, CelebKind::FLASH, CelebKind::NONE})
    CHECK(!team_celeb_kind(k));

  // One the owner asked to see isn't any real score, and the next isn't the last.
  TeamScores t;
  TeamScore sample = touchdown(0, 0);
  sample.event = kTeamSampleEvent | 5000;
  CHECK(team_sample(sample) && !team_sample(touchdown(0, 0)) && t.take(sample, 5000) && !t.take(sample, 5250));
  sample.event = kTeamSampleEvent | 20000;
  CHECK(t.take(sample, 20000));
  CHECK(team_celeb_plan(sample, CelebLevel::FULL).text == "DAL TOUCHDOWN!");

  // The words are this panel's own.
  CelebPlan p = team_celeb_plan(touchdown(20, 14), CelebLevel::FULL);
  CHECK(p.kind == CelebKind::TOUCHDOWN && p.text == "DAL TOUCHDOWN!" && p.line2.empty() && p.duration_ms > 0);
  p = team_celeb_plan(win, CelebLevel::FULL);
  CHECK(p.kind == CelebKind::WIN && p.text == "DAL WINS!" && p.line2 == "21-14");
  p = team_celeb_plan(win, CelebLevel::SUBTLE);
  CHECK(p.kind == CelebKind::FLASH && p.text == "DAL WINS!" && p.line2.empty());
  CHECK(team_celeb_plan(win, CelebLevel::OFF).kind == CelebKind::NONE);
  // A team or a score that doesn't exist: nothing plays.
  TeamScore odd = touchdown(20, 14);
  odd.team = 999999;
  CHECK(team_celeb_plan(odd, CelebLevel::FULL).kind == CelebKind::NONE);
  odd = touchdown(20, 14);
  odd.league = NBA;  // Dallas is team 6 there too, and basketball has no touchdowns
  CHECK(team_celeb_plan(odd, CelebLevel::FULL).kind == CelebKind::NONE);
}

// The other side's panel: gray and quiet about the numbers, at every level
// but Off.
static void test_other_side() {
  CelebPlan p = team_celeb_plan(touchdown(20, 14), CelebLevel::FULL, true);
  CHECK(p.kind == CelebKind::MUTED && p.color == 0x383838 && p.text == "DAL TOUCHDOWN!" && p.duration_ms == 5000);
  TeamScore win = touchdown(21, 14);
  win.kind = CelebKind::WIN;
  p = team_celeb_plan(win, CelebLevel::SUBTLE, true);
  CHECK(p.kind == CelebKind::MUTED && p.text == "DAL WINS!" && p.line2.empty() && p.duration_ms == 5000);
  CHECK(team_celeb_plan(win, CelebLevel::OFF, true).kind == CelebKind::NONE);
}

// A win on penalties, as the panel with the game tells it and the others show
// it: Chicago (182) and Atlanta (18418) in MLS, the ids and numbers by hand.
static void test_penalties() {
  const TeamKey none = team_key("");
  const uint8_t MLS = (uint8_t) League::MLS;
  auto told = [&](int us, int them, int our_pens, int their_pens, bool left, size_t cut = 0) {
    GameSnapshot g;
    g.sport = Sport::SOCCER;
    g.soc.team_shootout = our_pens;
    g.soc.opp_shootout = their_pens;
    TeamNote out, in;
    out.kind = NoteKind::SCORE;
    out.from = panel(7);
    out.age_ms = 700;
    out.score = {CelebKind::WIN, MLS, left ? 182u : 18418u, 401842600, (uint16_t) (left ? us : them),
                 (uint16_t) (left ? them : us), 0x102141, left ? 18418u : 182u};
    out.score = team_shootout(out.score, g, left);
    uint8_t buf[kNoteMax];
    std::vector<uint8_t> b(buf, buf + note_write(out, none, buf) - 8);
    b.resize(b.size() - cut);  // the shorter note firmware from before the shootout sends
    sign(b, none);
    CHECK(note_read(b.data(), b.size(), none, in) == NoteRead::OK && in.age_ms == 700 && in.score.other != 0);
    return in.score;
  };
  auto line = [](const TeamScore &s) { return team_celeb_plan(s, CelebLevel::FULL).line2; };
  // The winner's numbers first, whichever side of the board it is on
  CHECK(line(told(1, 1, 4, 3, true)) == "1-1 (4-3)");
  CHECK(line(told(1, 1, 3, 4, false)) == "1-1 (4-3)");
  // A second leg lost on the night
  CHECK(line(told(1, 2, 4, 3, true)) == "1-2 (4-3)");
  CHECK(line(told(0, 0, 11, 10, true)) == "0-0 (11-10)");
  // No shootout: the score alone, and a goal in one never has it
  CHECK(line(told(2, 1, -1, -1, true)) == "2-1");
  TeamScore goal = told(2, 1, 4, 3, true);
  goal.kind = CelebKind::GOAL_NET;
  CHECK(line(goal).empty());
  // From older firmware, two bytes shorter: a score that doesn't say who won is left out
  CHECK(line(told(1, 1, 4, 3, true, 2)).empty() && line(told(1, 2, 4, 3, true, 2)).empty());
  CHECK(line(told(2, 1, -1, -1, true, 2)) == "2-1");
  CHECK(team_celeb_plan(told(1, 1, 4, 3, true, 2), CelebLevel::FULL).text == "CHI WINS!");
  // One panel has the shootout in its read and the other doesn't yet: the same win
  CHECK(told(1, 1, 4, 3, true).same_score(told(1, 1, 4, 3, true, 2)));
}

// The row the panels hang in, from their names, and the celebration running
// along it: worked out by hand for a touchdown on Bar 5 of 12.
static void test_wave() {
  auto before = [](const char *a, const char *b) { return team_name_order(a, b) < 0 && team_name_order(b, a) > 0; };
  CHECK(before("Bar 2", "Bar 10") && before("bar 2", "Bar 10") && before("Bar", "Bar 1") && before("Den", "kitchen"));
  CHECK(before("Bar 9 left", "Bar 10") && before("Bar 199999999999999999998", "Bar 199999999999999999999"));
  CHECK(before("", "a") && team_name_order("Bar 02", "bar 2") == 0 && team_name_order("", "") == 0);

  // Ids run against the names, so an order by id would come out wrong.
  auto name = [](int n) { return "Bar " + std::to_string(n); };
  auto id = [](int n) { return panel((uint8_t) (100 - n)); };
  for (int me = 1; me <= 12; me++) {
    Teammates m;
    m.me = id(me);
    for (int o = 12; o >= 1; o--)
      if (o != me)
        m.hear(beat((uint8_t) (100 - o), 1, claim(0, 0), kNow, name(o).c_str()), 1000, kNow);
    CHECK(m.size() == 11);
    if (me == 5)
      continue;
    const int apart = m.apart(id(5), name(me).c_str());
    CHECK(apart == me - 5);  // right of it, it comes in from the left
    // The copy that got through first can be any of the five; each starts the
    // celebration at the same moment, or at once when that has passed.
    for (uint32_t age : {0u, 250u, 700u, 1400u, 2200u})
      CHECK(age + team_wave_wait(apart, age) == std::max<uint32_t>(age, (uint32_t) std::abs(apart) * 350));
  }

  // Three panels the owner never named, or gave one name: still one order.
  Teammates m;
  m.me = panel(2);
  m.hear(beat(1, 1, claim(0, 0), kNow, "Den"), 1000, kNow);
  m.hear(beat(3, 1, claim(0, 0), kNow, "Den"), 1000, kNow);
  CHECK(m.apart(panel(1), "Den") == 1 && m.apart(panel(3), "Den") == -1);
  m.me = panel(4);
  CHECK(m.apart(panel(1), "Den") == 2 && m.apart(panel(3), "Den") == 1);
  // One not heard from yet, and one whose name hasn't come.
  TeamNote s;
  s.kind = NoteKind::SCORE;
  s.from = panel(9);
  s.time = (uint32_t) kNow;
  s.seq = 1;
  CHECK(m.apart(panel(9), "Den") == 1);
  m.hear(s, 1000, kNow);
  CHECK(m.size() == 3 && m.apart(panel(9), "Den") == 1 && m.apart(panel(1), "Den") == 2);
  CHECK(team_wave_wait(9999, 0) == 15 * 350);
}

// Another panel's score, or its Show me a touchdown, plays only where it can
// be seen.
static void test_can_play() {
  const bool board = board_page_up(Showing::BOARD, SportUp::NONE);
  CHECK(team_can_play(false, board, 0, 1000));
  CHECK(!team_can_play(true, board, 0, 1000));
  // Golf, F1, UFC or two or four games in the board's place, or another page
  for (SportUp up : {SportUp::GOLF, SportUp::F1, SportUp::UFC, SportUp::GAMES})
    CHECK(!team_can_play(false, board_page_up(Showing::BOARD, up), 0, 1000));
  CHECK(!team_can_play(false, board_page_up(Showing::PICKED, SportUp::NONE), 0, 1000));
  // This panel's own celebration keeps its 5 seconds, over the clock's wrap too
  CHECK(!team_can_play(false, board, 1000, 5999));
  CHECK(team_can_play(false, board, 1000, 6000));
  CHECK(!team_can_play(false, board, 0xFFFFFF00u, 0x100));
  CHECK(team_can_play(false, board, 0xFFFFFF00u, 0x1400));
}

// Panel 1 has the only live game and starts keeping score over it. Panel 2 may
// have the game then, and panel 1 says it has it again once the score is off.
static void test_keep_score_frees_its_game() {
  CHECK(team_has_board(false, true, false, false));
  CHECK(!team_has_board(true, true, false, false));   // a dark screen
  CHECK(!team_has_board(false, false, false, false)); // another page
  CHECK(!team_has_board(false, true, true, false));   // a demo
  const GameClaim game = claim(9, 100), other = claim(9, 0).later();
  auto says = [&](bool keep) { return team_has_board(false, true, false, keep) ? game : GameClaim{}; };
  Teammates two;
  two.me = panel(2);
  two.hear(beat(1, 1, says(false)), 1000, kNow);
  CHECK(two.taken(other));
  CHECK(two.hear(beat(1, 2, says(true)), 2000, kNow) == Teammates::Heard::CHANGED);
  CHECK(two.size() == 1 && !two.at(0).claim.on() && !two.taken(other));
  CHECK(two.hear(beat(1, 3, says(false)), 3000, kNow) == Teammates::Heard::CHANGED);
  CHECK(two.taken(other));
}

static void test_settings() {
  CHECK(team_up_parse("off") == 0 && team_up_parse("split") == 1 && team_up_parse("same") == 2);
  CHECK(team_up_parse("") == -1 && team_up_parse("Split") == -1 && team_up_parse("1") == -1);
  CHECK(team_word_ok("") && team_word_ok("go cowboys 88!") && team_word_ok(std::string(32, 'a')));
  CHECK(!team_word_ok(std::string(33, 'a')) && !team_word_ok("caf\xc3\xa9") && !team_word_ok("a\nb"));
  CHECK(event_number("401772980") == 401772980 && event_number("") == 0 && event_number("40x") == 0 &&
        event_number("9999999999999999999") == 0);
}

// A room of panels on a network that loses some of the notes, each doing what
// team_up.cpp does: say what it shows, and pick again when another keeps its
// game. The rules have to settle on no game twice whoever comes and goes.
struct Room {
  struct Panel {
    Teammates mates;
    GameClaim show;
    uint32_t seq{0};
    bool on{true}, wifi{true};
    uint32_t next_ms{0};
  };
  std::map<uint8_t, Panel> panels;
  std::vector<uint64_t> live;
  uint32_t ms{0};
  uint32_t rnd{12345};
  int lose_pct{0};

  uint32_t random() { return this->rnd = this->rnd * 1103515245u + 12345u, (this->rnd >> 16) & 0x7FFF; }
  void add(uint8_t id) {
    this->panels[id].mates.me = panel(id);
    this->panels[id].next_ms = this->ms + this->random() % 3000;
  }
  void pick(Panel &p) {
    std::vector<uint64_t> free;
    for (uint64_t g : this->live)
      if (g != p.show.event && !p.mates.taken(claim(g, 0).later()))
        free.push_back(g);
    p.show = free.empty() ? GameClaim{} : claim(free[this->random() % free.size()], (uint32_t) (kNow + this->ms / 1000));
  }
  void step() {
    this->ms += 100;
    const int64_t now = kNow + this->ms / 1000;
    for (auto &[id, p] : this->panels) {
      if (!p.on)
        continue;
      p.mates.forget(this->ms);
      if (!p.wifi)
        p.mates.clear();
      bool gone = p.show.on();
      for (uint64_t g : this->live)
        gone = gone && g != p.show.event;
      if (!p.show.on() || gone || p.mates.taken(p.show)) {
        const bool had = p.show.on();
        this->pick(p);
        if (had || p.show.on())
          p.next_ms = this->ms;
      }
      if (this->ms < p.next_ms || !p.wifi)
        continue;
      p.next_ms = this->ms + kTeamBeatMs;
      const TeamNote n = beat(id, ++p.seq, p.show, now);
      for (auto &[other, o] : this->panels)
        if (other != id && o.on && o.wifi && (int) (this->random() % 100) >= this->lose_pct)
          o.mates.hear(n, this->ms, now);
    }
  }
  void run(int seconds) {
    for (int i = 0; i < seconds * 10; i++)
      this->step();
  }
  // Panels on a game, and whether two are on the same one.
  int showing() const {
    int n = 0;
    for (const auto &[id, p] : this->panels)
      n += p.on && p.show.on();
    return n;
  }
  bool repeats() const {
    std::map<uint64_t, int> seen;
    for (const auto &[id, p] : this->panels)
      if (p.on && p.show.on() && ++seen[p.show.event] > 1)
        return true;
    return false;
  }
};

// 200 rooms, each through the same evening. Right: every live game that can
// be up is up, and none twice. Counted at every step once a change has had
// kSettle seconds to spread.
constexpr int kSettle = 20;
static double room_wrong(int lose_pct, bool &ends_right) {
  long wrong = 0, steps = 0;
  ends_right = true;
  for (uint32_t seed = 1; seed <= 200; seed++) {
    Room r;
    r.rnd = seed * 7919;
    r.lose_pct = lose_pct;
    auto settle = [&](int want) {
      r.run(kSettle);
      for (int i = 0; i < 300; i++) {
        r.step();
        steps++;
        wrong += r.showing() != want || r.repeats();
      }
    };
    r.live = {11, 12, 13, 14, 15, 16};
    for (uint8_t id = 1; id <= 4; id++)
      r.add(id);
    settle(4);
    // One loses power. Its game is free again; nobody has to move.
    std::map<uint8_t, uint64_t> was;
    for (const auto &[id, p] : r.panels)
      was[id] = p.show.event;
    r.panels[2].on = false;
    settle(3);
    if (lose_pct == 0)
      for (uint8_t id : {1, 3, 4})
        CHECK(r.panels[id].show.event == was[id]);
    // Two more join late, and there are fewer games than panels.
    r.live = {11, 12, 13, 14};
    r.add(5);
    r.add(6);
    settle(4);
    // One is off Wi-Fi for a minute, on its own the while, and comes back.
    r.panels[1].wifi = false;
    r.run(60);
    r.panels[1].wifi = true;
    settle(4);
    // A game ends and another starts.
    r.live = {12, 13, 14, 17};
    settle(4);
    r.lose_pct = 0;
    r.run(kSettle);
    ends_right = ends_right && r.showing() == 4 && !r.repeats();
  }
  return (double) wrong / (double) steps;
}
static void test_room() {
  bool right;
  CHECK(room_wrong(0, right) == 0 && right);
  const double lossy = room_wrong(20, right);
  printf("  one note in five lost: a game twice, or missing, %.2f%% of the time\n", 100 * lossy);
  CHECK(lossy < 0.01 && right);
}

// A bar on Wi-Fi that loses three notes in ten: 12 panels that never leave
// aren't taken for gone. At a note every three seconds it happened 17 times in
// five minutes in the simulator.
static void test_bar() {
  long gone = 0;
  for (uint32_t seed = 1; seed <= 20; seed++) {
    Room r;
    r.rnd = seed * 104729;
    r.lose_pct = 30;
    r.live = {11, 12, 13, 14, 15};
    for (uint8_t id = 1; id <= 12; id++)
      r.add(id);
    r.run(kSettle);
    for (int i = 0; i < 3000; i++) {
      r.step();
      for (const auto &[id, p] : r.panels)
        gone += p.mates.size() != 11;
    }
  }
  // Out of 720,000 looks, 20 bars for five minutes each.
  printf("  a bar on bad Wi-Fi: somebody missing in %ld of 720000 looks\n", gone);
  CHECK(gone < 720);
}

// Seven panels with nothing live, and 14 cards: at every second all seven
// differ, and each card moves one panel along at the next turn.
static void test_finals() {
  Room r;
  r.live = {11, 12, 13, 14, 15};
  for (uint8_t id = 1; id <= 12; id++)
    r.add(id);
  r.run(kSettle);
  std::vector<size_t> extras;
  for (const auto &[id, p] : r.panels)
    if (!p.show.on())
      extras.push_back(p.mates.place());
  CHECK(extras.size() == 7);
  for (int64_t t = kNow; t < kNow + 200; t++) {
    std::map<size_t, int> up;
    for (size_t place : extras)
      CHECK(++up[team_card(t, place, 14)] == 1);
  }
  CHECK(team_card(700, 0, 14) == 2 && team_card(706, 0, 14) == 2 && team_card(707, 0, 14) == 3);
  CHECK(team_card(700, 1, 14) == team_card(707, 0, 14));
  CHECK(team_card(700, 5, 0) == 0 && team_card(700, 5, 1) == 0);
}

// Favorite teams on two panels with the same list, panel 2 seen from here:
// panel 1 has the first favorite's game, on since a minute ago. What panel 2
// shows for each second favorite, from docs/using/team-up.md: "when more than
// one of those teams is playing", a different game; "only one game to show,
// both show it".
static void test_same_favorites() {
  Teammates t;
  t.me = panel(2);
  t.hear(beat(1, 1, claim(401772980, (uint32_t) kNow - 60, ClaimRank::FAVORITE)), 1000, kNow);
  const FavRules usual;  // a game takes the board 15 minutes before kickoff and keeps it 30 s after the final
  auto game = [](GameState s, int64_t kickoff) {
    FavGame g;
    g.valid = true;
    g.state = s;
    g.kickoff_epoch = kickoff;
    return g;
  };
  // Both games as panel 2 has them, the second one's id free; split, then picked as fav_choose_ does.
  auto shows = [&](const FavGame &first, const FavGame &second, const FavRules &r, int pinned = -1) {
    std::vector<FavGame> games = {first, second};
    team_split_favorites(games, kNow, r, [&](size_t i) {
      return t.taken(claim(i == 0 ? 401772980 : 401800001, 0, ClaimRank::FAVORITE).later());
    });
    return pick_favorite(games, kNow, r, 0, kNow, pinned);
  };
  const FavGame live = game(GameState::IN, kNow - 1800);

  // The second plays tomorrow, next week, is off the air or was never read: one game to show.
  FavChoice c = shows(live, game(GameState::PRE, kNow + 26 * 3600), usual);
  CHECK(c.index == 0 && c.locked);
  c = shows(live, game(GameState::PRE, kNow + 7 * 86400), usual);
  CHECK(c.index == 0 && c.locked);
  c = shows(live, FavGame{}, usual);
  CHECK(c.index == 0 && c.locked);
  // Its game ended yesterday, or later today with no time set yet.
  c = shows(live, game(GameState::POST, kNow - 86400), usual);
  CHECK(c.index == 0 && c.locked);
  FavGame tbd = game(GameState::PRE, kNow);
  tbd.time_tbd = true;
  c = shows(live, tbd, usual);
  CHECK(c.index == 0 && c.locked);
  // A remote press on that card doesn't leave the live game for it either.
  c = shows(live, game(GameState::PRE, kNow + 26 * 3600), usual, 1);
  CHECK(c.index == 0 && c.locked);

  // The second is on too, or 15 minutes from its kickoff but not 16: a game each.
  c = shows(live, game(GameState::IN, kNow - 600), usual);
  CHECK(c.index == 1 && c.locked);
  c = shows(live, game(GameState::PRE, kNow + 15 * 60), usual);
  CHECK(c.index == 1 && c.locked);
  c = shows(live, game(GameState::PRE, kNow + 16 * 60), usual);
  CHECK(c.index == 0 && c.locked);
  // Its final stays up 30 s, then it is back to the one game left.
  FavGame over = game(GameState::POST, kNow - 3 * 3600);
  over.final_epoch = kNow - 29;
  CHECK(shows(live, over, usual).index == 1);
  over.final_epoch = kNow - 30;
  CHECK(shows(live, over, usual).index == 0);
  // Alternate has nothing to flip to while the first is panel 1's.
  FavRules flip = usual;
  flip.alternate = true;
  CHECK(shows(live, game(GameState::IN, kNow - 600), flip).index == 1);
  CHECK(shows(live, game(GameState::PRE, kNow + 26 * 3600), flip).index == 0);

  // A playlist without the second team: on, it still counts, but not with Only this list's games.
  FavGame out = game(GameState::IN, kNow - 600);
  out.in_list = false;
  CHECK(shows(live, out, usual).index == 1);
  FavRules only = usual;
  only.only_list = true;
  c = shows(live, out, only);
  CHECK(c.index == 0 && c.locked);
  // Nothing on: the cards go round as they do alone, and a list of none stays one.
  c = shows(game(GameState::PRE, kNow + 86400), game(GameState::PRE, kNow + 26 * 3600), usual);
  CHECK(c.index == 0 && !c.locked);
  std::vector<FavGame> none;
  team_split_favorites(none, kNow, usual, [](size_t) { return true; });
  CHECK(none.empty());
}

// A panel left over shows finals and scans every league again every two
// minutes, the ones with a game first. How often such a scan has it put up a
// game another panel has, before it reads on: never, over a three hour game.
static int finals_left(bool split, const std::vector<std::pair<League, uint64_t>> &live, const Teammates &mates,
                       int scans) {
  int left = 0;
  uint16_t last = 0;
  for (int s = 0; s < scans; s++) {
    LiveList found;
    const std::vector<League> order = scan_order({League::NFL, League::NBA, League::NHL, League::MCBB}, last);
    for (size_t li = 0; li < order.size(); li++) {
      for (const auto &[league, event] : live)
        if (league == order[li]) {
          LiveGame g;
          g.league = (uint8_t) league;
          g.event_id = std::to_string(event);
          found.push_back(g);
        }
      if (!scan_show_now(finals_may_show_early(split), found.size(), order.size() - li - 1))
        continue;
      // The board takes one of these now: another panel's when it has them all (team_filter_).
      bool free = false;
      for (const auto &g : found) {
        GameClaim c = claim(event_number(g.event_id), 0);
        c.league = g.league;
        free = free || !mates.taken(c.later());
      }
      left += !free;
      break;
    }
    last = scan_live_leagues(found);
  }
  return left;
}
static void test_finals_stay_up() {
  Teammates t;
  t.me = panel(2);
  t.hear(beat(1, 1, claim(401772980, 100)), 1000, kNow);
  CHECK(finals_left(true, {{League::NFL, 401772980}}, t, 90) == 0);
  // A second game is on in another league, and only the whole scan finds it.
  CHECK(finals_left(true, {{League::NFL, 401772980}, {League::MCBB, 401800001}}, t, 90) == 0);
  // With nobody to split with, the first game found goes up at once, as before.
  CHECK(finals_may_show_early(false) && scan_show_now(finals_may_show_early(false), 1, 3));
}

int main() {
  test_siphash();
  test_notes();
  test_other_firmware();
  test_who_keeps();
  test_coming_and_going();
  test_straight_to_a_panel();
  test_introduced();
  test_strangers();
  test_offer();
  test_scores();
  test_late_read();
  test_redraws();
  test_other_side();
  test_penalties();
  test_wave();
  test_can_play();
  test_keep_score_frees_its_game();
  test_settings();
  test_room();
  test_bar();
  test_finals();
  test_same_favorites();
  test_finals_stay_up();
  printf("test_team_up: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
