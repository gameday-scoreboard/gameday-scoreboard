// Fuzz target: Team up's notes (team_up.h), what any device on the network can
// send a panel. The input is a run of packets, each a length byte and its
// bytes. An odd length byte has the target sign the packet as a panel with
// the team word would, so the parser behind the signature is reached too.
// Checks what team_up.cpp relies on: a note that reads as OK has a kind, a
// rank, leagues and a name it can use, reads the same written out again, and
// the list of panels stays inside its size and only holds signed ones.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "team_up.h"

using namespace espn;

namespace {

void require(bool ok, const char *what) {
  if (ok)
    return;
  fprintf(stderr, "team up: %s\n", what);
  abort();
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  static const TeamKey key = team_key("back bar");
  Teammates mates;
  TeamScores scores;
  uint32_t now = 1000;
  size_t at = 0;
  while (at < size) {
    const uint8_t head = data[at++];
    size_t len = std::min<size_t>(head >> 1, size - at);
    uint8_t packet[128];
    memcpy(packet, data + at, len);
    at += len;
    if ((head & 1) != 0 && len > 8) {
      const uint64_t mac = espn::detail::siphash24(key.k0, key.k1, packet, len - 8);
      for (int i = 0; i < 8; i++)
        packet[len - 8 + i] = (uint8_t) (mac >> (8 * i));
    }
    now += 700;
    TeamNote n;
    const NoteRead read = note_read(packet, len, key, n);
    if (read != NoteRead::OK)
      continue;
    require(strnlen(n.name, sizeof(n.name)) < sizeof(n.name), "a name with no end");
    require(n.claim.rank <= ClaimRank::PINNED, "a rank that isn't one");
    team_up_team(n.claim.league, n.claim.left);
    team_up_team(n.claim.league, n.claim.right);
    uint8_t again[kNoteMax];
    const size_t wrote = note_write(n, key, again);
    TeamNote back;
    require(note_read(again, wrote, key, back) == NoteRead::OK && back.claim == n.claim && back.kind == n.kind &&
                back.score.other == n.score.other && back.score.us_pens == n.score.us_pens &&
                back.score.them_pens == n.score.them_pens && back.age_ms == n.age_ms && back.ours == n.ours &&
                back.other == n.other && back.other_addr == n.other_addr,
            "a note that doesn't read back");
    const uint32_t from = 0x0A01A8C0;
    const uint32_t to = mates.hello(n, from);
    require(to == 0 || (to & 0xFFFF) == (from & 0xFFFF), "a hello to another network");
    mates.hear(n, now, (int64_t) n.time, from);
    require(mates.size() <= kTeamPeers, "more panels than the list holds");
    for (size_t i = 0; i < mates.size(); i++)
      for (char c : std::string(mates.name(i)))
        require((unsigned char) c >= ' ', "a control character in a name");
    mates.taken(n.claim);
    if (n.kind == NoteKind::SCORE) {
      team_celeb_plan(n.score, CelebLevel::FULL);
      team_celeb_plan(n.score, CelebLevel::FULL, true);
      scores.take(n.score, now);
      const int apart = mates.apart(n.from, "Bar 7");
      require(apart != 0 && std::abs(apart) <= (int) kTeamPeers, "a place outside the row");
      require(team_wave_wait(apart, n.age_ms) <= kTeamPeers * kTeamWaveMs, "a celebration that waits too long");
    }
    mates.forget(now);
  }
  return 0;
}
