// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The UFC page: how a bout ended (KO, submission, the kind of decision, a
// draw, no contest), and when its splash plays (ufc_splash.h draws it).
//
// It comes from the bout's status document on ESPN's core API (about 450
// bytes), read after the card while the board shows a finished bout. The
// site scoreboard doesn't have it: its nearest thing, the "Unofficial
// Winner Submission" play, stayed up for a 12/5/2026 bout that ESPN's
// result had as a KO/TKO. ESPN corrects a result in the minutes after the
// bout (that one read Submission for its first four), so it is read again
// with each card.
//
// Pure, with no ESPHome includes, so the host tests compile it.
#pragma once

#include "ufc.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr size_t kUfcHowMax = 28;  // "REAR NAKED CHOKE", "DOCTOR'S STOPPAGE" and room

enum class UfcMethod : uint8_t { NONE, KO, SUB, UNANIMOUS, SPLIT, MAJORITY, DRAW, NO_CONTEST, DQ, OTHER };

struct UfcResult {
  uint32_t bout{0};  // the competition it is about, 0 for none read
  UfcMethod method{UfcMethod::NONE};
  char how[kUfcHowMax]{};  // "PUNCHES", "TRIANGLE CHOKE", "UNANIMOUS", "" for none given
};

// ESPN's result name: "kotko", "tko---doctors-stoppage", "submission",
// "decision---split", "draw"
inline UfcMethod ufc_method(const char *name) {
  if (name == nullptr || name[0] == '\0')
    return UfcMethod::NONE;
  auto has = [name](const char *s) { return strstr(name, s) != nullptr; };
  if (has("no-contest"))
    return UfcMethod::NO_CONTEST;
  if (has("draw"))
    return UfcMethod::DRAW;
  if (has("split"))
    return UfcMethod::SPLIT;
  if (has("majority"))
    return UfcMethod::MAJORITY;
  if (has("decision"))
    return UfcMethod::UNANIMOUS;
  if (has("submission"))
    return UfcMethod::SUB;
  if (has("ko"))
    return UfcMethod::KO;
  if (has("dq") || has("disqualif"))
    return UfcMethod::DQ;
  return UfcMethod::OTHER;
}

// The splash's big word. "" for a result ESPN hasn't sent before: no splash.
inline const char *ufc_method_word(UfcMethod m) {
  static const char *const kWords[] = {"", "KO", "SUB", "DEC", "SPLIT", "DEC", "DRAW", "NO CONTEST", "DQ", ""};
  const unsigned i = (unsigned) m;
  return i < sizeof(kWords) / sizeof(kWords[0]) ? kWords[i] : "";
}

inline bool ufc_no_winner(UfcMethod m) { return m == UfcMethod::DRAW || m == UfcMethod::NO_CONTEST; }

// Whether a final bout's clock is the time it ended, by the result read when
// it is this bout's (`r`, null for none). At a KO or a submission ESPN first
// leaves the round clock left when the bout stopped, then 2 to 4 minutes
// later puts in the official time, in the same read that gives the result its
// description: UFC 335's main event read "4:04" with "KO/TKO", then "0:58"
// with "Punch" (12/12). So a finish, or a result not read yet, has no time
// until `how` is in. A decision's 5:00, a no contest's and a could-not-continue's
// time were right at once (UFC 335 bouts 7 and 10), and a DQ never gets a
// description (a 2024 bout, tests/fixtures/ufc/status_dq.json). 0 is ESPN's "-": no time.
inline bool ufc_finish_time_in(const UfcBout &b, const UfcResult *r) {
  if (b.state != UfcState::FINAL || b.clock_s == 0 || r == nullptr || r->bout != b.id)
    return false;
  switch (r->method) {
    case UfcMethod::NONE:
      return false;
    case UfcMethod::KO:
    case UfcMethod::SUB:
      return r->how[0] != '\0';
    default:
      return true;
  }
}

namespace detail {

inline void fill_ufc_result_filter(JsonDocument &f) {
  JsonObject root = f.to<JsonObject>();
  keep(keep_in(root, "type"), {"name"});
  keep(keep_in(root, "result"), {"name", "displayName", "displayDescription"});
}

}  // namespace detail

// One bout's status document. The bout comes from the caller: the document
// names it only in its own address. True for a status document, with method
// NONE while ESPN hasn't put the result in.
template<typename TInput> bool parse_ufc_result(TInput &input, uint32_t bout, UfcResult &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_ufc_result_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(10));
  if (err || bout == 0 || !doc["type"]["name"].is<const char *>())
    return false;
  UfcResult r;
  r.bout = bout;
  r.method = ufc_method(doc["result"]["name"] | "");
  // How: "Punches", else what follows the dash in "Decision - Split"
  const char *how = doc["result"]["displayDescription"] | "";
  if (how[0] == '\0') {
    const char *dash = strstr(doc["result"]["displayName"] | "", " - ");
    how = dash != nullptr ? dash + 3 : "";
  }
  detail::ufc_upper(r.how, sizeof(r.how), how);
  out = r;
  return true;
}

// The parser over a read's stream, and the document's address, in espn_parse.cpp
bool parse_ufc_result_from(ByteSource &input, uint32_t bout, UfcResult &out);
void ufc_result_url(char *out, size_t n, uint32_t event, uint32_t bout);

// The bout whose result the read gets after the card: the board's (`pick`,
// from ufc_pick) once it is final, or while the board is up next the last
// one fought, for its LAST line. -1 for none.
inline int ufc_result_for(const UfcCard &c, int pick) {
  if (pick < 0 || pick >= c.n)
    return -1;
  if (c.bout[pick].state == UfcState::FINAL)
    return pick;
  return ufc_between(c, c.bout[pick]) ? ufc_last_final(c, pick) : -1;
}

// A read's result replaces the one in hand, unless it is the same bout with
// no method in it, or the one in hand is the board's bout (`on_board`) and
// the read's isn't. A read picks its bout when it starts, so a follow choice
// changed and changed back while it runs can bring another bout's result,
// and the board's KO would read FINAL until the next read.
inline bool ufc_take_result(const UfcResult &have, const UfcResult &read, uint32_t on_board) {
  if (read.bout == have.bout)
    return read.method != UfcMethod::NONE;
  return read.bout == on_board || have.bout != on_board;
}

// The bout a read passes to ufc_pick as held: the one on the board at the
// last read while it wasn't over, so the read that finds it over gets its
// result and not the next bout's details; else the one held.
inline uint32_t ufc_read_held(const UfcCard &c, uint32_t shown, uint32_t held) {
  const int i = ufc_find(c, shown);
  return i >= 0 && c.bout[i].state != UfcState::FINAL ? shown : held;
}

// ---- The splash ------------------------------------------------------------

// The word flashes, then the winner and how; a decision with the judges'
// cards in turns to those.
constexpr uint32_t kUfcFlashMs = 2000;
constexpr uint32_t kUfcFlashStepMs = 500;
constexpr uint32_t kUfcResultMs = 8000;  // the winner and how, with no judges' cards to follow
constexpr uint32_t kUfcCardsMs = 6000;   // each of the two screens when there are

// The last splash, kept to see ESPN change the result after it. The bout is
// read during a team's turn too, with the UFC page down, so a splash waits for
// the first frame the page draws and plays from there.
struct UfcSplash {
  uint32_t bout{0};
  bool waiting{false};   // not drawn yet: start_ms isn't set
  uint32_t start_ms{0};
  uint32_t cards_ms{0};  // when the judges' cards go up, from start_ms; 0 for not in yet
  uint32_t winner{0};    // the winner's athlete id, 0 for none
  UfcMethod method{UfcMethod::NONE};
  // The two records as the bout ended: ESPN adds the result minutes later
  char red_before[kUfcRecordMax]{}, blue_before[kUfcRecordMax]{};
};

// The winner, none for a draw or a no contest: the scoreboard's winner can
// stay set after the result document has been corrected to one
inline const UfcFighter *ufc_winner(const UfcBout &b, UfcMethod m) {
  return ufc_no_winner(m) ? nullptr : b.red.winner ? &b.red : b.blue.winner ? &b.blue : nullptr;
}

// All three judges' totals are in for both fighters
inline bool ufc_judged(const UfcBout &b) {
  for (int i = 0; i < 3; i++)
    if (b.red.judge[i] == 0 || b.blue.judge[i] == 0)
      return false;
  return true;
}

// A splash starts now: the bout is over, ESPN has both how and who (the
// winner can come a read after FINAL), and this result hasn't had one. A
// corrected method or winner gets its own.
inline bool ufc_splash_due(const UfcSplash &s, const UfcBout &b, const UfcResult &r) {
  if (b.state != UfcState::FINAL || r.bout != b.id || ufc_method_word(r.method)[0] == '\0')
    return false;
  const UfcFighter *w = ufc_winner(b, r.method);
  if (w == nullptr && !ufc_no_winner(r.method))
    return false;
  return s.bout != b.id || s.method != r.method || s.winner != (w != nullptr ? w->id : 0);
}

// The judges' cards are in, `ms` into the splash: they follow the winner's
// screen, or go up now when ESPN sent them after it.
inline void ufc_splash_cards(UfcSplash &s, const UfcBout &b, uint32_t ms) {
  if (s.cards_ms == 0 && s.bout == b.id && ufc_judged(b))
    s.cards_ms = ms > kUfcFlashMs + kUfcCardsMs ? ms : kUfcFlashMs + kUfcCardsMs;
}

inline uint32_t ufc_splash_ms(const UfcSplash &s) {
  return s.cards_ms != 0 ? s.cards_ms + kUfcCardsMs : kUfcFlashMs + kUfcResultMs;
}

// How far into the splash it is, 0 while it waits for the page
inline uint32_t ufc_splash_at(const UfcSplash &s, uint32_t now_ms) { return s.waiting ? 0 : now_ms - s.start_ms; }

// The page draws a frame of the splash's bout: one that waited starts now
inline void ufc_splash_seen(UfcSplash &s, uint32_t now_ms) {
  if (!s.waiting)
    return;
  s.waiting = false;
  s.start_ms = now_ms;
}

// The bout's splash is still to play, or playing
inline bool ufc_splash_on(const UfcSplash &s, uint32_t bout, uint32_t now_ms) {
  return bout != 0 && s.bout == bout && (s.waiting || now_ms - s.start_ms < ufc_splash_ms(s));
}

// A splash waits this long at most after its bout ended: longer than a team's
// turn at the longest Switch every, 30 minutes.
constexpr uint32_t kUfcSplashWaitMs = 35 * 60 * 1000;

// Whether `held`, a bout that ended at held_ms, is still held on the board:
// ufc_hold_ms, or until its splash has played when the page was down for it.
inline bool ufc_still_held(const UfcCard &c, uint32_t held, uint32_t held_ms, const UfcSplash &s, uint32_t now_ms) {
  if (held == 0)
    return false;
  const uint32_t ms = now_ms - held_ms;
  return ms < ufc_hold_ms(c, held) || (ms < kUfcSplashWaitMs && ufc_splash_on(s, held, now_ms));
}

// A record with one more win: "17-2" is "18-2"
inline void ufc_record_won(char *out, size_t n, const char *before) {
  const char *dash = strchr(before, '-');
  if (dash == nullptr)
    out[0] = '\0';
  else
    snprintf(out, n, "%u%s", (unsigned) atoi(before) + 1, dash);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
