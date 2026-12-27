// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Team up: the panels on one network that share the games out and celebrate
// together. Each panel says what it shows in a small UDP broadcast every few
// seconds, and works out by itself what to do with what it hears. There is no
// leader and nothing to elect: the same rule on every panel says who keeps a
// game two of them picked, so a panel that drops off, joins late or was cut
// off for a while needs no special case.
//
// What a note from the network can do is small on purpose. It carries facts
// (who I am, which game I show, which team scored), never an instruction, and
// no words that reach the screen: a team is an ESPN id this panel looks up in
// its own table. The worst a made-up note does is send the panel to another
// live game or play a real team's celebration, at most one every
// kTeamCelebGapMs, or have it send one small packet a beat to an address on
// its own network (Teammates::hello). A Team word keeps other people's panels out: notes are
// signed with it and one signed with another word is dropped.
//
// Pure logic, no ESPHome includes, so the host tests cover all of it. The
// socket and the panel's side are team_up.cpp.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "celeb_plan.h"
#include "favorites.h"
#include "leagues.h"
#include "message.h"
#include "teams.h"

namespace espn {

// The setting. Split: panels never show the same live game. Same: each panel
// picks as it would alone, and they only celebrate together.
enum class TeamUp : uint8_t { OFF = 0, SPLIT = 1, SAME = 2 };
constexpr int kTeamUpCount = 3;

inline const char *team_up_word(TeamUp t) {
  switch (t) {
    case TeamUp::SPLIT:
      return "split";
    case TeamUp::SAME:
      return "same";
    default:
      return "off";
  }
}
// -1 for a word this firmware doesn't have.
inline int team_up_parse(const std::string &v) {
  for (int t = 0; t < kTeamUpCount; t++)
    if (v == team_up_word((TeamUp) t))
      return t;
  return -1;
}

// The Team word: up to this many bytes of printable ASCII, "" for none.
constexpr size_t kTeamWordMax = 32;
inline bool team_word_ok(const std::string &v) {
  if (v.size() > kTeamWordMax)
    return false;
  for (char c : v)
    if (c < ' ' || c > '~')
      return false;
  return true;
}

struct PrefsTeam {
  uint8_t mode;  // a TeamUp
  char word[kTeamWordMax + 1];
  uint8_t answered;  // 1 once the owner turned Team up on or said not now, so nothing offers it again
  uint8_t spare[5];
};
static_assert(sizeof(PrefsTeam) == 40,
              "PrefsTeam is saved: a new size needs a new preference key or a migration, not a new number");

// Whether Team up's offer counts as answered after a change: always once it has
// been on, by whatever way it was turned on, else as the owner said last.
// asked is -1 when the change says nothing about it.
inline uint8_t team_answered(const PrefsTeam &now, const PrefsTeam &before, int asked) {
  if (now.mode != (uint8_t) TeamUp::OFF || before.mode != (uint8_t) TeamUp::OFF)
    return 1;
  return asked >= 0 ? (uint8_t) (asked != 0) : now.answered;
}

constexpr uint16_t kTeamPort = 28412;
constexpr uint8_t kTeamVersion = 1;
constexpr size_t kTeamPeers = 15;             // other panels kept; one more is not heard
constexpr uint32_t kTeamBeatMs = 1500;        // how often a panel says what it shows
// No word for this long, ten beats, and a panel is gone. Broadcasts aren't
// sent again when Wi-Fi loses them: at five beats and three in ten lost, a bar
// of 12 took somebody for gone 17 times in five minutes. A panel shutting
// down says so and isn't waited for.
constexpr uint32_t kTeamGoneMs = 16000;
// Broadcasts aren't sent again when Wi-Fi loses them, and some access points
// don't pass them on at all: on 2026-12-22 three panels on one (a UniFi U7
// Pro XGS) never heard each other in an hour. So a note also goes straight to
// each panel heard: a beat to a third of them each time, news and scores to
// them all.
constexpr uint32_t kTeamDirectBeats = 3;
constexpr uint32_t kTeamSendGapMs = 200;      // never two notes closer than this
constexpr int64_t kTeamSkewS = 30;            // a note from further off this panel's clock is old, or a replay
constexpr uint32_t kTeamCelebGapMs = 8000;    // between two celebrations another panel asked for
// How long a celebrated score is remembered. Long enough for a panel that
// reads it late: three failed reads in a row, or the home's internet out for a
// few minutes. Its first read of the score is not a new one.
constexpr uint32_t kTeamCelebKeepMs = 15u * 60 * 1000;
// And by a panel on another game, which only hears of it and can't see one
// taken back on review and scored again to the same number. Past the longest
// TV delay: a panel that holds its game back tells it that much later.
constexpr uint32_t kTeamHeardKeepMs = 120000;
constexpr uint32_t kTeamBackHoldMs = 90000;   // a score gone from this panel's reads this long was taken back (celebrate.h)
constexpr uint32_t kTeamWaveMs = 350;         // a celebration reaches the next panel along this much later
constexpr uint32_t kTeamGrayMs = 5000;        // how long the other side's panel goes gray
constexpr uint32_t kTeamGray = 0x383838;

struct PanelId {
  uint8_t b[6]{};
  bool operator==(const PanelId &o) const { return memcmp(this->b, o.b, 6) == 0; }
  bool operator<(const PanelId &o) const { return memcmp(this->b, o.b, 6) < 0; }
};

// Why a panel is on its game, weakest first: it was picked from the live
// games, one of the owner's teams plays in it, or the owner put it up with
// the remote.
enum class ClaimRank : uint8_t { NONE = 0, PICK = 1, FAVORITE = 2, PINNED = 3 };

struct GameClaim {
  ClaimRank rank{ClaimRank::NONE};
  uint8_t league{0};
  uint64_t event{0};   // ESPN's id for the game
  uint32_t since{0};   // epoch seconds, when the panel put it up
  uint32_t left{0}, right{0};  // ESPN team ids, as the board has them
  bool on() const { return this->rank != ClaimRank::NONE && this->event != 0; }
  // This claim as one a panel would make now, for a game it isn't on yet: it
  // can only win with a better reason, never by being first.
  GameClaim later() const {
    GameClaim c = *this;
    c.since = UINT32_MAX;
    return c;
  }
  bool same_game(const GameClaim &o) const {
    return this->on() && o.on() && same_clubs(this->league, o.league) && this->event == o.event;
  }
  bool operator==(const GameClaim &o) const {
    return this->rank == o.rank && this->league == o.league && this->event == o.event && this->since == o.since &&
           this->left == o.left && this->right == o.right;
  }
};

// ESPN's game id as a number, 0 when it isn't one.
inline uint64_t event_number(const std::string &id) {
  if (id.empty() || id.size() > 18)
    return 0;
  uint64_t n = 0;
  for (char c : id) {
    if (c < '0' || c > '9')
      return 0;
    n = n * 10 + (uint64_t) (c - '0');
  }
  return n;
}

// Whether a's hold on a game beats b's: the better reason, then the panel
// that had it first, then the lower id. Every panel compares the same
// numbers, so two panels never both think they keep it.
inline bool claim_beats(const GameClaim &a, const PanelId &a_id, const GameClaim &b, const PanelId &b_id) {
  if (a.rank != b.rank)
    return a.rank > b.rank;
  if (a.since != b.since)
    return a.since < b.since;
  return a_id < b_id;
}

// A score for every panel to celebrate. The panel that read it says whose it
// was, what kind and the team's color as ESPN has it (every team's color is
// 18 KB of flash no release build carries); the words are the hearer's own.
struct TeamScore {
  CelebKind kind{CelebKind::NONE};
  uint8_t league{0};
  uint32_t team{0};
  uint64_t event{0};
  uint16_t us{0}, them{0};
  uint32_t rgb{0};
  uint32_t other{0};  // the team it was scored on
  uint8_t us_pens{0}, them_pens{0};  // WIN: a soccer shootout's score, level (0 and 0) for none
  // The same score as another panel read it. A touchdown's extra point can be
  // in one panel's read and not in the other's.
  bool same_score(const TeamScore &o) const {
    const int apart = this->us > o.us ? this->us - o.us : o.us - this->us;
    return this->kind == o.kind && same_clubs(this->league, o.league) && this->event == o.event &&
           this->team == o.team && this->them == o.them && apart <= (this->kind == CelebKind::TOUCHDOWN ? 2 : 0);
  }
};

// The scores worth interrupting every panel for. Not the ones that come all
// game long (a three, a run, an extra point).
inline bool team_celeb_kind(CelebKind k) {
  return k == CelebKind::TOUCHDOWN || k == CelebKind::HOME_RUN || k == CelebKind::GOAL_NET ||
         k == CelebKind::GOAL_LAMP || k == CelebKind::WIN;
}

enum class NoteKind : uint8_t { BEAT = 1, SCORE = 2, BYE = 3 };

struct TeamNote {
  NoteKind kind{NoteKind::BEAT};
  PanelId from;
  uint32_t time{0};  // the sender's clock, epoch seconds
  uint32_t seq{0};   // counts up while it runs; with time, says a note is newer
  bool ask{false};   // it just joined: answer now instead of at the next beat
  GameClaim claim;   // BEAT
  char name[kNickMax + 1]{};  // BEAT: for the device page, as it came (Teammates::name cleans it)
  // BEAT: another panel the sender hears, and where (IPv4, network order; 0
  // for none). An access point that passes no broadcast on keeps two panels
  // from ever hearing each other, and a third one that hears both tells them.
  PanelId other;
  uint32_t other_addr{0};
  TeamScore score;   // SCORE
  bool ours{false};    // SCORE: the owner's team, for every panel. Else only for one that follows it
  uint16_t age_ms{0};  // SCORE: how long ago the sender celebrated it, so a later copy starts nothing late
};

namespace detail {

// SipHash-2-4, the 64-bit keyed hash made for signing short messages
// (Aumasson and Bernstein, 2012).
inline uint64_t siphash24(uint64_t k0, uint64_t k1, const uint8_t *in, size_t len) {
  auto rotl = [](uint64_t x, int b) { return (x << b) | (x >> (64 - b)); };
  uint64_t v0 = 0x736f6d6570736575ull ^ k0, v1 = 0x646f72616e646f6dull ^ k1;
  uint64_t v2 = 0x6c7967656e657261ull ^ k0, v3 = 0x7465646279746573ull ^ k1;
  auto round = [&]() {
    v0 += v1; v1 = rotl(v1, 13); v1 ^= v0; v0 = rotl(v0, 32);
    v2 += v3; v3 = rotl(v3, 16); v3 ^= v2;
    v0 += v3; v3 = rotl(v3, 21); v3 ^= v0;
    v2 += v1; v1 = rotl(v1, 17); v1 ^= v2; v2 = rotl(v2, 32);
  };
  const size_t whole = len & ~(size_t) 7;
  uint64_t m;
  for (size_t i = 0; i < whole; i += 8) {
    m = 0;
    for (int b = 0; b < 8; b++)
      m |= (uint64_t) in[i + b] << (8 * b);
    v3 ^= m;
    round(); round();
    v0 ^= m;
  }
  m = (uint64_t) len << 56;
  for (size_t b = 0; b < (len & 7); b++)
    m |= (uint64_t) in[whole + b] << (8 * b);
  v3 ^= m;
  round(); round();
  v0 ^= m;
  v2 ^= 0xff;
  round(); round(); round(); round();
  return v0 ^ v1 ^ v2 ^ v3;
}

struct NoteWriter {
  uint8_t *p;
  size_t cap, n{0};
  void u(uint64_t v, int bytes) {
    for (int i = 0; i < bytes && this->n < this->cap; i++)
      this->p[this->n++] = (uint8_t) (v >> (8 * i));
  }
};
struct NoteReader {
  const uint8_t *p;
  size_t len, n{0};
  bool ok{true};
  uint64_t u(int bytes) {
    if (this->len - this->n < (size_t) bytes) {
      this->ok = false;
      return 0;
    }
    uint64_t v = 0;
    for (int i = 0; i < bytes; i++)
      v |= (uint64_t) this->p[this->n++] << (8 * i);
    return v;
  }
};

}  // namespace detail

// The key a Team word makes. No word is a word too: every panel without one
// signs alike.
struct TeamKey {
  uint64_t k0{0}, k1{0};
};
inline TeamKey team_key(const std::string &word) {
  const auto *w = (const uint8_t *) word.data();
  return {detail::siphash24(0x47616d6520446179ull, 0x53636f7265626f61ull, w, word.size()),
          detail::siphash24(0x7264205465616d20ull, 0x7570206b65792031ull, w, word.size())};
}

// A note on the wire: "GDTU", version, kind, flags, a zero, the panel's id,
// two zeros, its clock, its count, then the kind's own fields, and the
// signature over all of it in the last 8 bytes. Later firmware may add
// fields before the signature; this version reads past them. A change that
// can't be read that way takes a new version, which this one doesn't answer.
constexpr size_t kNoteMax = 104;
constexpr uint32_t kNoteMagic = 0x55544447;  // "GDTU"

inline size_t note_write(const TeamNote &t, const TeamKey &key, uint8_t (&out)[kNoteMax]) {
  detail::NoteWriter w{out, kNoteMax - 8};
  w.u(kNoteMagic, 4);
  w.u(kTeamVersion, 1);
  w.u((uint8_t) t.kind, 1);
  w.u((t.ask ? 1 : 0) | (t.ours ? 2 : 0), 2);
  for (uint8_t b : t.from.b)
    w.u(b, 1);
  w.u(0, 2);
  w.u(t.time, 4);
  w.u(t.seq, 4);
  if (t.kind == NoteKind::BEAT) {
    w.u((uint8_t) t.claim.rank, 1);
    w.u(t.claim.league, 1);
    w.u(t.claim.event, 8);
    w.u(t.claim.since, 4);
    w.u(t.claim.left, 4);
    w.u(t.claim.right, 4);
    const size_t n = strnlen(t.name, kNickMax);
    w.u(n, 1);
    for (size_t i = 0; i < n; i++)
      w.u((uint8_t) t.name[i], 1);
    for (uint8_t b : t.other.b)
      w.u(b, 1);
    w.u(t.other_addr, 4);
  } else if (t.kind == NoteKind::SCORE) {
    w.u((uint8_t) t.score.kind, 1);
    w.u(t.score.league, 1);
    w.u(t.score.team, 4);
    w.u(t.score.event, 8);
    w.u(t.score.us, 2);
    w.u(t.score.them, 2);
    w.u(t.score.rgb, 3);
    w.u(t.score.other, 4);
    w.u(t.age_ms, 2);
    w.u(t.score.us_pens, 1);
    w.u(t.score.them_pens, 1);
  }
  const uint64_t sig = detail::siphash24(key.k0, key.k1, out, w.n);
  w.cap = kNoteMax;
  w.u(sig, 8);
  return w.n;
}

enum class NoteRead : uint8_t { OK, NOT_OURS, OTHER_WORD, OTHER_VERSION };

inline NoteRead note_read(const uint8_t *in, size_t len, const TeamKey &key, TeamNote &t) {
  if (len < 24 + 8 || len > 512)
    return NoteRead::NOT_OURS;
  detail::NoteReader r{in, len - 8};
  if (r.u(4) != kNoteMagic)
    return NoteRead::NOT_OURS;
  const uint8_t version = (uint8_t) r.u(1);
  detail::NoteReader s{in + len - 8, 8};
  if (s.u(8) != detail::siphash24(key.k0, key.k1, in, len - 8))
    return NoteRead::OTHER_WORD;
  if (version != kTeamVersion)
    return NoteRead::OTHER_VERSION;
  const uint8_t kind = (uint8_t) r.u(1);
  t = TeamNote{};
  const uint64_t flags = r.u(2);
  t.ask = (flags & 1) != 0;
  t.ours = (flags & 2) != 0;
  for (uint8_t &b : t.from.b)
    b = (uint8_t) r.u(1);
  r.u(2);
  t.time = (uint32_t) r.u(4);
  t.seq = (uint32_t) r.u(4);
  if (kind == (uint8_t) NoteKind::BEAT) {
    t.kind = NoteKind::BEAT;
    const uint8_t rank = (uint8_t) r.u(1);
    t.claim.rank = rank <= (uint8_t) ClaimRank::PINNED ? (ClaimRank) rank : ClaimRank::NONE;
    t.claim.league = (uint8_t) r.u(1);
    t.claim.event = r.u(8);
    t.claim.since = (uint32_t) r.u(4);
    t.claim.left = (uint32_t) r.u(4);
    t.claim.right = (uint32_t) r.u(4);
    const size_t n = (size_t) r.u(1);
    if (n > kNickMax)
      return NoteRead::NOT_OURS;
    for (size_t i = 0; i < n; i++)
      t.name[i] = (char) r.u(1);
    for (uint8_t &b : t.other.b)
      b = (uint8_t) r.u(1);
    t.other_addr = (uint32_t) r.u(4);
  } else if (kind == (uint8_t) NoteKind::SCORE) {
    t.kind = NoteKind::SCORE;
    const uint8_t k = (uint8_t) r.u(1);
    t.score.kind = k <= (uint8_t) CelebKind::WIN ? (CelebKind) k : CelebKind::NONE;
    t.score.league = (uint8_t) r.u(1);
    t.score.team = (uint32_t) r.u(4);
    t.score.event = r.u(8);
    t.score.us = (uint16_t) r.u(2);
    t.score.them = (uint16_t) r.u(2);
    t.score.rgb = (uint32_t) r.u(3);
    t.score.other = (uint32_t) r.u(4);
    t.age_ms = (uint16_t) r.u(2);
    if (r.len - r.n >= 2) {  // not in a note from a build before them
      t.score.us_pens = (uint8_t) r.u(1);
      t.score.them_pens = (uint8_t) r.u(1);
    }
  } else if (kind == (uint8_t) NoteKind::BYE) {
    t.kind = NoteKind::BYE;
  } else {
    return NoteRead::NOT_OURS;
  }
  return r.ok ? NoteRead::OK : NoteRead::NOT_OURS;
}

// The panels in a row, by name, the way a person counts them: "Bar 2" before
// "Bar 10". Below 0 when a comes first, 0 for names that read the same.
inline int team_name_order(const char *a, const char *b) {
  auto digit = [](char c) { return c >= '0' && c <= '9'; };
  auto lower = [](char c) { return (int) (uint8_t) (c >= 'A' && c <= 'Z' ? c + 32 : c); };
  while (*a != '\0' && *b != '\0') {
    if (digit(*a) && digit(*b)) {
      while (*a == '0' && digit(a[1]))
        a++;
      while (*b == '0' && digit(b[1]))
        b++;
      size_t n = 0, m = 0;
      while (digit(a[n]))
        n++;
      while (digit(b[m]))
        m++;
      if (n != m)
        return n < m ? -1 : 1;
      const int d = memcmp(a, b, n);
      if (d != 0)
        return d;
      a += n;
      b += m;
    } else {
      if (lower(*a) != lower(*b))
        return lower(*a) - lower(*b);
      a++;
      b++;
    }
  }
  return (*a != '\0') - (*b != '\0');
}

// The other panels, and what this one makes of their notes. About 1.3 KB, in
// PSRAM. Main loop only.
class Teammates {
 public:
  struct Peer {
    PanelId id;
    uint32_t addr{0};  // where its last note came from (IPv4, network order), 0 for not known
    uint32_t heard_ms{0};
    uint32_t time{0}, seq{0};
    GameClaim claim;
    char name[kNickMax + 1]{};
  };
  enum class Heard : uint8_t {
    NOTHING,  // refused, or it says what it said before
    BEAT,     // the same panel, the same game
    CHANGED,  // a panel joined or left, or shows something else
  };

  PanelId me;

  size_t size() const { return this->n_; }
  const Peer &at(size_t i) const { return this->peers_[i]; }
  // Its name for the device page: another panel wrote it, so it is cleaned
  // like any text from outside.
  std::string name(size_t i) const { return message_clean(utf8_only(this->peers_[i].name), kNickMax, false); }
  void clear() { this->n_ = 0; }

  // now_epoch is this panel's clock; a note is only read once it is set.
  Heard hear(const TeamNote &t, uint32_t now_ms, int64_t now_epoch, uint32_t addr = 0) {
    if (t.from == this->me)
      return Heard::NOTHING;  // our own broadcast, back
    const int64_t off = (int64_t) t.time - now_epoch;
    if (off > kTeamSkewS || off < -kTeamSkewS)
      return Heard::NOTHING;
    Peer *p = this->find_(t.from);
    // Newer than the last one from it, so a recorded note sent again is dropped.
    if (p != nullptr && (t.time < p->time || (t.time == p->time && t.seq <= p->seq)))
      return Heard::NOTHING;
    if (t.kind == NoteKind::BYE) {
      if (p == nullptr)
        return Heard::NOTHING;
      this->drop_((size_t) (p - this->peers_));
      return Heard::CHANGED;
    }
    const bool fresh = p == nullptr;
    if (fresh) {
      // A full table keeps the panels it has: a flood of new names can't
      // push out a real one.
      if (this->n_ >= kTeamPeers)
        return Heard::NOTHING;
      p = &this->peers_[this->n_++];
      *p = Peer{};
      p->id = t.from;
    }
    p->time = t.time;
    p->seq = t.seq;
    p->heard_ms = now_ms;
    if (addr != 0)
      p->addr = addr;  // only from a note that is signed and new
    if (t.kind != NoteKind::BEAT)
      return fresh ? Heard::CHANGED : Heard::BEAT;
    const bool same = !fresh && p->claim == t.claim && strcmp(p->name, t.name) == 0;
    p->claim = t.claim;
    memcpy(p->name, t.name, sizeof(p->name));
    return same ? Heard::BEAT : Heard::CHANGED;
  }

  // Whether beat number n goes straight to panel i as well.
  bool direct(size_t i, uint32_t n) const {
    return this->peers_[i].addr != 0 && (i + n) % kTeamDirectBeats == 0;
  }

  // Beat number n tells of one panel this one hears, each in turn.
  void tell(TeamNote &t, uint32_t n) const {
    if (this->n_ == 0)
      return;
    const Peer &p = this->peers_[n % this->n_];
    t.other = p.id;
    t.other_addr = p.addr;
  }
  // Where to say hello after a note from addr that told of another panel: 0
  // when this one hears it already. Only to an address beside the teller's
  // own, so a note can't have panels send anywhere else.
  uint32_t hello(const TeamNote &t, uint32_t addr) const {
    uint8_t to[4], from[4];
    memcpy(to, &t.other_addr, 4);
    memcpy(from, &addr, 4);
    if (t.other_addr == 0 || t.other == this->me || memcmp(to, from, 2) != 0 || to[3] == 0 || to[3] == 255)
      return 0;
    for (size_t i = 0; i < this->n_; i++)
      if (this->peers_[i].id == t.other)
        return 0;
    return t.other_addr;
  }

  // Panels not heard for kTeamGoneMs are gone. True when one was.
  bool forget(uint32_t now_ms) {
    bool gone = false;
    for (size_t i = 0; i < this->n_;) {
      if (now_ms - this->peers_[i].heard_ms >= kTeamGoneMs) {
        this->drop_(i);
        gone = true;
      } else {
        i++;
      }
    }
    return gone;
  }

  // Whether another panel keeps this game from mine: its hold on it beats
  // the one this panel has, or would have.
  bool taken(const GameClaim &mine) const {
    for (size_t i = 0; i < this->n_; i++)
      if (mine.same_game(this->peers_[i].claim) &&
          claim_beats(this->peers_[i].claim, this->peers_[i].id, mine, this->me))
        return true;
    return false;
  }

  // This panel's place among those with no live game, 0 first.
  size_t place() const {
    size_t n = 0;
    for (size_t i = 0; i < this->n_; i++)
      n += !this->peers_[i].claim.on() && this->peers_[i].id < this->me;
    return n;
  }

  // How many panels along the row from this one from is: 1 for the panel
  // before it, -1 for the one after. mine is this panel's name as it sends
  // it, so every panel sees one row.
  int apart(const PanelId &from, const char *mine) const {
    const char *name = nullptr;
    for (size_t i = 0; i < this->n_; i++)
      if (this->peers_[i].id == from)
        name = this->peers_[i].name;
    if (name == nullptr || name[0] == '\0')
      return 1;  // it scored before its first beat got here
    auto before = [](const char *a, const PanelId &a_id, const char *b, const PanelId &b_id) {
      const int d = team_name_order(a, b);
      return d != 0 ? d < 0 : a_id < b_id;
    };
    const bool up = before(name, from, mine, this->me);
    int n = 1;
    for (size_t i = 0; i < this->n_; i++) {
      const Peer &p = this->peers_[i];
      if (p.id == from || p.name[0] == '\0')
        continue;
      n += up ? before(name, from, p.name, p.id) && before(p.name, p.id, mine, this->me)
              : before(mine, this->me, p.name, p.id) && before(p.name, p.id, name, from);
    }
    return up ? n : -n;
  }

 protected:
  Peer *find_(const PanelId &id) {
    for (size_t i = 0; i < this->n_; i++)
      if (this->peers_[i].id == id)
        return &this->peers_[i];
    return nullptr;
  }
  void drop_(size_t i) {
    for (; i + 1 < this->n_; i++)
      this->peers_[i] = this->peers_[i + 1];
    this->n_--;
  }
  Peer peers_[kTeamPeers];
  size_t n_{0};
};

// Split the games in Favorite teams: a favorite's game another panel keeps
// (taken, by slot) counts as one with no card, while another favorite's game
// has the board here (pick_favorite's locked). With none, the panel keeps them
// all, so a panel never gives up its last game for a card days ahead.
template<typename F>
inline void team_split_favorites(std::vector<FavGame> &games, int64_t now, const FavRules &r, F taken) {
  auto gone = [&](size_t i) { return games[i].valid && games[i].state != GameState::POST && taken(i); };
  bool left = false;
  for (size_t i = 0; i < games.size() && !left; i++)
    left = (!r.only_list || games[i].in_list) && fav_locked(games[i], now, r) && !gone(i);
  for (size_t i = 0; i < games.size() && left; i++)
    if (gone(i))
      games[i].valid = false;
}

// The finals card up on a panel with no live game: every panel turns to its
// next one on the same second, each a card on from the panel before it, so a
// row of them shows different finals and each final moves along the row.
constexpr int64_t kTeamCardS = 7;
inline size_t team_card(int64_t epoch, size_t place, size_t cards) {
  return cards == 0 ? 0 : (size_t) (epoch / kTeamCardS + (int64_t) place) % cards;
}

// A celebration runs along the row from the panel with the game: how long
// this one, apart panels away, still waits when a note that old comes in.
inline uint32_t team_wave_wait(int apart, uint32_t age_ms) {
  const uint32_t at = (uint32_t) std::min(std::abs(apart), (int) kTeamPeers) * kTeamWaveMs;
  return at > age_ms ? at - age_ms : 0;
}

// s with the shootout's score, the winner's first, when that is how g was
// won. left: g's own team is the one that won.
inline TeamScore team_shootout(TeamScore s, const GameSnapshot &g, bool left) {
  if (s.kind != CelebKind::WIN || !shootout_decides(g))
    return s;
  const int us = std::min(g.soc.team_shootout, 255), them = std::min(g.soc.opp_shootout, 255);
  s.us_pens = (uint8_t) (left ? us : them);
  s.them_pens = (uint8_t) (left ? them : us);
  return s;
}

// A celebration somebody asked to see (celebnow) goes from panel to panel too.
// Its event is a number ESPN never gives a game, new each time, so it's told
// from a real score: a panel with a live game up leaves it out.
constexpr uint64_t kTeamSampleEvent = 1ull << 63;
inline bool team_sample(const TeamScore &s) { return (s.event & kTeamSampleEvent) != 0; }

// The scores already celebrated here, whoever read them first, so a panel on
// the same game doesn't celebrate again when its own read comes in, and the
// limit on what other panels can set off.
class TeamScores {
 public:
  // The score this panel's board has, on every draw (CelebKind::NONE for
  // none). A redraw compares the same two reads again, also long after them
  // (ESPN not answering, another page up), so a score is news only on the
  // first one. A read with no score in it makes the next one news again.
  bool news(const TeamScore &s) {
    const bool big = team_celeb_kind(s.kind);
    const bool fresh = big && !this->board_.same_score(s);
    this->board_ = big ? s : TeamScore{};
    return fresh;
  }
  // This panel's read of a game, on every draw. A score it had that is gone
  // from it for kTeamBackHoldMs was taken back on review: forgotten, so the
  // next one like it is celebrated. One this panel never had is only late here.
  void board(uint8_t league, uint64_t event, uint32_t team, uint16_t us, uint32_t opp, uint16_t them, bool over,
             uint32_t now_ms) {
    this->on_ = event;
    for (auto &e : this->last_) {
      const TeamScore &s = e.score;
      if (e.ms == 0 || !same_clubs(s.league, league) || s.event != event || (s.team != team && s.team != opp))
        continue;
      // The extra point alone taken off leaves the touchdown (same_score).
      const int least = s.us - (s.kind == CelebKind::TOUCHDOWN ? 2 : 0);
      if ((s.team == team ? us : them) >= least && (over || s.kind != CelebKind::WIN)) {
        e.had = true;
        e.gone_ms = 0;
      } else if (e.had && e.gone_ms == 0) {
        e.gone_ms = now_ms == 0 ? 1 : now_ms;
      } else if (e.had && now_ms - e.gone_ms >= kTeamBackHoldMs) {
        e = Entry{};
      }
    }
  }
  // Whether this score was celebrated here already. told: another panel says
  // it, and this isn't the panel's own read.
  bool seen(const TeamScore &s, uint32_t now_ms, bool told = false) const {
    for (const auto &e : this->last_)
      if (e.ms != 0 && now_ms - e.ms < (told && !(e.had && e.score.event == this->on_) ? kTeamHeardKeepMs : kTeamCelebKeepMs) &&
          e.score.same_score(s))
        return true;
    return false;
  }
  // had: this panel's own read has it.
  void keep(const TeamScore &s, uint32_t now_ms, bool had = false) {
    this->last_[this->next_] = {s, now_ms == 0 ? 1 : now_ms, had, 0};
    this->next_ = (this->next_ + 1) % kKeep;
  }
  // Another panel's score: true to celebrate it now.
  bool take(const TeamScore &s, uint32_t now_ms) {
    if (!team_celeb_kind(s.kind) || this->seen(s, now_ms, true))
      return false;
    if (this->heard_ms_ != 0 && now_ms - this->heard_ms_ < kTeamCelebGapMs)
      return false;
    this->heard_ms_ = now_ms == 0 ? 1 : now_ms;
    this->keep(s, now_ms);
    return true;
  }

 protected:
  static constexpr size_t kKeep = 16;
  struct Entry {
    TeamScore score;
    uint32_t ms{0};
    bool had{false};      // this panel's own read had it too
    uint32_t gone_ms{0};  // when that read lost it, 0 if it didn't
  };
  Entry last_[kKeep];
  size_t next_{0};
  uint32_t heard_ms_{0};
  TeamScore board_;  // what the last draw said to news()
  uint64_t on_{0};   // the game this panel's board has
};

constexpr uint32_t kTeamSplashMs = 5000;  // a celebration of this panel's own isn't cut short

// Whether another panel's score would show here: not over a celebration of
// this panel's own (splash_ms, 0 for none yet), on a dark screen or with the
// board's page down (board_page_up(), sport_turn.h).
inline bool team_can_play(bool dark, bool board_up, uint32_t splash_ms, uint32_t now_ms) {
  return !dark && board_up && (splash_ms == 0 || now_ms - splash_ms >= kTeamSplashMs);
}

// Whether the board's game is this panel's to say it has: not with nobody able
// to see it, on a dark screen (standby), with another page picked, in a demo
// or under a kept score, so another panel may have it. A sport's page or two
// or four games in the board's place still count with the board's game.
inline bool team_has_board(bool standby, bool board_picked, bool demo, bool keep) {
  return !standby && board_picked && !demo && !keep;
}

inline const Team *team_up_team(uint8_t league, uint32_t id) {
  for (size_t i = 0; i < kTeamCount; i++)
    if ((uint8_t) kTeams[i].league == league && kTeams[i].espn_id == id)
      return &kTeams[i];
  return nullptr;
}

// What this panel plays for another's score: the team's name first, since
// the board under it is on another game. NONE for a team it doesn't know, a
// score the team's sport doesn't have, or Celebrations off. gray: this panel
// roots for the side it was scored on, so it says so in gray.
inline CelebPlan team_celeb_plan(const TeamScore &s, CelebLevel level, bool gray = false) {
  CelebPlan p;
  const Team *t = team_up_team(s.league, s.team);
  if (t == nullptr || level == CelebLevel::OFF)
    return p;
  const Sport sport = league_sport(t->league);
  const char *what = nullptr;
  switch (s.kind) {
    case CelebKind::TOUCHDOWN:
      what = sport == Sport::FOOTBALL ? " TOUCHDOWN!" : nullptr;
      p.duration_ms = kCelebTouchdownMs;
      break;
    case CelebKind::HOME_RUN:
      what = sport == Sport::BASEBALL ? " HOME RUN!" : nullptr;
      p.duration_ms = kCelebHomeRunMs;
      break;
    case CelebKind::GOAL_NET:
      what = sport == Sport::SOCCER ? " GOAL!" : nullptr;
      p.duration_ms = kCelebGoalMs;
      break;
    case CelebKind::GOAL_LAMP:
      what = sport == Sport::HOCKEY ? " GOAL!" : nullptr;
      p.duration_ms = kCelebGoalMs;
      break;
    case CelebKind::WIN:
      what = " WINS!";
      p.duration_ms = kCelebTouchdownMs;  // shorter than on the game's own board
      // As celeb_final_line has it: "1-1 (4-3)". A score that doesn't say who
      // won is left out: a panel on an older build sent it without the shootout.
      if (s.us > s.them || s.us_pens > s.them_pens)
        p.line2 = std::to_string(s.us) + "-" + std::to_string(s.them);
      if (s.us_pens > s.them_pens)
        p.line2 += " (" + std::to_string(s.us_pens) + "-" + std::to_string(s.them_pens) + ")";
      break;
    default:
      break;
  }
  if (what == nullptr)
    return CelebPlan{};
  p.kind = s.kind;
  p.text = std::string(t->abbr) + what;
  p.color = celeb_bright(s.rgb);
  p.alt = celeb_alt_for(p.color);
  if (gray) {
    p.kind = CelebKind::MUTED;
    p.color = p.alt = kTeamGray;
    p.line2.clear();
    p.duration_ms = kTeamGrayMs;
  } else if (level == CelebLevel::SUBTLE) {
    p.kind = CelebKind::FLASH;
    p.line2.clear();
    p.duration_ms = kCelebFlashMs;
  }
  return p;
}

}  // namespace espn
