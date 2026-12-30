// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The UFC page: a fight card from ESPN's public API, as the bouts the bout
// board draws (ufc_page.h).
//
// Where each fact comes from:
// - Every bout of the current card (the fighters, their records, the weight
//   class, the bout's state, round and clock, the winner): ESPN's site
//   scoreboard for mma/ufc, one read every kUfcLiveMs while a bout is on and
//   less often between bouts and between cards (ufc_every). It lists the
//   bouts in the order they are fought, so the main event is the last.
// - Whether the bout on the board is a title fight, and where it sits on the
//   card (main card, prelims): the bout's own competition document on ESPN's
//   core API, read once per bout shown. The site scoreboard has neither:
//   only the core document's `types` names a title ("UFC Flyweight Title",
//   UFC 323's two title fights).
// - The pictures: each fighter's headshot by athlete id, or the country's
//   flag, through ESPN's image resizer (ufc_face_url, ufc_flag_url). The
//   scoreboard doesn't say who has a headshot: ESPN answers 404 for one it
//   doesn't have.
//
// ESPN's live round clock counts down with the fight, but ESPN moves it only
// about every 40 seconds, so the page counts it down by itself from the read
// where it last moved (ufc_clock_from, ufc_clock_left). A finished bout's
// clock is when it ended in its round.
//
// Fixed-size throughout, so a read allocates nothing outside its JSON
// document. Pure, with no ESPHome includes, so the host tests compile it.
#pragma once

#include <ArduinoJson.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <strings.h>

#include "espn_parse.h"
#include "poll_timing.h"
#include "ufc_settings.h"
#include "weather.h"

// Runs a few times a second at most: built for size, as racing.h is.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// ---- Sizes and timing ------------------------------------------------------

constexpr uint8_t kUfcBouts = 16;        // 14 on the 12/5/2026 card, room for 16
constexpr size_t kUfcNameMax = 20;       // "MACHADO GARRY" and room
constexpr size_t kUfcRecordMax = 12;     // "20-13-1"
constexpr size_t kUfcWeightMax = 24;     // "LIGHT HEAVYWEIGHT", "W STRAWWEIGHT"
constexpr size_t kUfcEventMax = 40;      // "UFC 335: OLIVEIRA VS. LOPES"
constexpr size_t kUfcSegmentMax = 16;    // "EARLY PRELIMS"
constexpr uint8_t kUfcPlays = 4;         // knockdowns and submission attempts kept of a bout's last ten plays
// Scoreboard reads: while a bout is on or its fighters walk out; between
// bouts on fight night; in the hour before the first bout; once the card is
// over (ESPN lists it for about a day, then the next card); otherwise.
constexpr uint32_t kUfcLiveMs = 20 * 1000;
constexpr uint32_t kUfcCardMs = 30 * 1000;
constexpr uint32_t kUfcNearMs = 60 * 1000;
constexpr uint32_t kUfcDoneMs = 10 * 60 * 1000;
constexpr uint32_t kUfcIdleMs = 30 * 60 * 1000;
constexpr int64_t kUfcNearS = 60 * 60;
// A finished bout stays on the board this long, unless the next one starts
constexpr uint32_t kUfcHoldMs = 3 * 60 * 1000;
// The same for the night's last bout. ESPN took four minutes to correct a
// 12/5/2026 result (ufc_result.h).
constexpr uint32_t kUfcLastHoldMs = 15 * 60 * 1000;
// The round clock stops counting this long after the last read that worked,
// so failing reads don't run the clock out
constexpr uint32_t kUfcStaleMs = 60 * 1000;

// ESPN's play types, as a scoreboard's details[].type.id
constexpr uint32_t kUfcSubAttempt = 16, kUfcKnockdown = 17;

// ---- Where the reads go ----------------------------------------------------

// The site scoreboard (bout 0), or one bout's competition document on the
// core API. The site part follows set_site_root, so a bench build can point
// it at a recorded card. In espn_parse.cpp.
void ufc_url(char *out, size_t n, uint32_t event, uint32_t bout);
#if LEAGUE_PFL()
// One of the UFC's addresses as PFL's: the same documents, under mma/pfl
inline void ufc_url_pfl(char *url) {
  for (const char *part : {"mma/ufc/", "mma/leagues/ufc/"})
    if (char *at = strstr(url, part))
      memcpy(at + strlen(part) - 4, "pfl", 3);
}
#endif

// A fighter's headshot, 600x436 at ESPN, scaled so the board's `face` x face
// square is the middle of its top: 51x37 for a 28 pixel face (two panels),
// 40x29 for 22 (one), 87x63 for 48 (the 128x128 square), 102x74 for 56 (the
// 256x64 strip). ESPN's resizer can't cut to the face, so the page draws the
// middle of its top (ufc_pic), and every size frames the head alike. "" for
// no fighter.
inline void ufc_face_url(char *out, size_t n, uint32_t athlete, int face) {
  out[0] = '\0';
  if (athlete != 0)
    snprintf(out, n, "https://a.espncdn.com/combiner/i?img=/i/headshots/mma/players/full/%u.png&w=%d&h=%d",
             (unsigned) athlete, (face * 51 + 14) / 28, (face * 37 + 14) / 28);
}

// A country's flag in a 14x14 picture: solid in 12 columns from the third,
// with a half-transparent edge on the left. "" for no country.
// The flag at `side` pixels a side: 14 on one or two panels, 28 on a bigger screen
inline void ufc_flag_url(char *out, size_t n, const char *country, int side = 14) {
  out[0] = '\0';
  if (country[0] != '\0')
    snprintf(out, n, "https://a.espncdn.com/combiner/i?img=/i/teamlogos/countries/500/%s.png&w=%d&h=%d", country, side,
             side);
}

// ---- What a card is --------------------------------------------------------

// ESPN's bout states, in the order a bout goes through them
enum class UfcState : uint8_t {
  SCHEDULED,  // STATUS_SCHEDULED
  PRE_FIGHT,  // the bout before it ended
  WALKOUT,    // STATUS_FIGHTERS_WALKING
  INTRO,      // STATUS_FIGHTERS_INTRODUCTION
  LIVE,       // STATUS_IN_PROGRESS, STATUS_IN_PROGRESS_2
  BREAK,      // STATUS_END_OF_ROUND
  END,        // STATUS_END_OF_FIGHT, before the result
  FINAL,      // STATUS_FINAL
  CANCELED,   // cancelled or postponed (ESPN usually drops the bout instead)
};

struct UfcFighter {
  uint32_t id{0};               // ESPN's athlete id, 0 for none named yet
  char name[kUfcNameMax]{};     // the surname, capitals, accents folded: "MACHADO GARRY"
  char record[kUfcRecordMax]{}; // "24-6", draws only when there are any: "15-10-2"
  char country[4]{};            // ESPN's flag code, "ngr"; empty for none
  bool winner{false};
  uint8_t judge[3]{};           // the judges' totals once a decision is in, else 0
};

struct UfcBout {
  uint32_t id{0};    // ESPN's competition id
  // millis() at the read where the state, round or clock last changed, 0
  // before ufc_clock_from sets it
  uint32_t clock_ms{0};
  int64_t start{0};  // epoch seconds: its card part's start, not the bout's
  UfcState state{UfcState::SCHEDULED};
  uint8_t round{0};   // the round on, or the one it ended in
  uint8_t rounds{3};  // scheduled: 3, or 5 for main events and title fights
  // LIVE although ESPN said STATUS_END_OF_ROUND: its round is being fought
  // (ufc_fix_rounds)
  bool fought{false};
  // LIVE: seconds left in the round at clock_ms. FINAL: when in its round
  // it ended (5:00 for one that went the distance)
  uint16_t clock_s{0};
  char weight[kUfcWeightMax]{};  // ESPN's weight class in capitals: "W STRAWWEIGHT"
  // The knockdowns and submission attempts among ESPN's last ten plays, newest
  // first, as play ids (ufc_moment.h). A play names no fighter.
  uint32_t play[kUfcPlays]{};
  uint8_t knockdowns{0};  // bit i: play[i] is a knockdown
  UfcFighter red, blue;          // ESPN's order 1 and 2, the red and blue corners
};

struct UfcCard {
  bool valid{false};  // a scoreboard document was read
  uint32_t event{0};
  char name[kUfcEventMax]{};  // "UFC FIGHT NIGHT: ADESANYA VS KOPYLOV"
  UfcBout bout[kUfcBouts]{};  // in the order they are fought
  uint8_t n{0};
  uint8_t dropped{0};  // bouts past kUfcBouts left off the front, the main event kept
#if LEAGUE_PFL()
  bool pfl{false};  // PFL's card, set by whoever read it: the document doesn't say
#endif
};

// The bout on the board, from its core competition document
struct UfcBoutInfo {
  uint32_t bout{0};  // the competition it is about, 0 for none read
  bool title{false};
  uint8_t match{0};  // ESPN's matchNumber: 1 is the main event, 2 the co-main
  char segment[kUfcSegmentMax]{};  // "MAIN CARD", "PRELIMS", "EARLY PRELIMS"
};

inline UfcState ufc_state(const char *name, const char *state) {
  auto is = [name](const char *s) { return name != nullptr && strcmp(name, s) == 0; };
  auto has = [name](const char *s) { return name != nullptr && strstr(name, s) != nullptr; };
  if (is("STATUS_SCHEDULED"))
    return UfcState::SCHEDULED;
  if (is("STATUS_PRE_FIGHT"))
    return UfcState::PRE_FIGHT;
  if (is("STATUS_FIGHTERS_WALKING"))
    return UfcState::WALKOUT;
  if (is("STATUS_FIGHTERS_INTRODUCTION"))
    return UfcState::INTRO;
  if (has("STATUS_IN_PROGRESS"))
    return UfcState::LIVE;
  if (is("STATUS_END_OF_ROUND"))
    return UfcState::BREAK;
  if (is("STATUS_END_OF_FIGHT"))
    return UfcState::END;
  if (has("STATUS_FINAL"))
    return UfcState::FINAL;
  if (has("CANCEL") || has("POSTPONE") || has("ABANDON") || has("FORFEIT"))
    return UfcState::CANCELED;
  // One ESPN hasn't sent yet: by its state
  if (state != nullptr && strcmp(state, "in") == 0)
    return UfcState::LIVE;
  if (state != nullptr && strcmp(state, "post") == 0)
    return UfcState::FINAL;
  return UfcState::SCHEDULED;
}

// The fight is on (a round, the break after one, or waiting on the result)
inline bool ufc_on(UfcState s) { return s == UfcState::LIVE || s == UfcState::BREAK || s == UfcState::END; }
// Its fighters are on their way: the bout before ended, walkouts, introductions
inline bool ufc_walking(UfcState s) { return s == UfcState::PRE_FIGHT || s == UfcState::WALKOUT || s == UfcState::INTRO; }

// The state's word in /gameday/state's ufc.state
inline const char *ufc_state_key(UfcState s) {
  static const char *const kKeys[] = {"scheduled", "prefight", "walkout", "intro", "live",
                                      "break",     "end",      "final",   "canceled"};
  const unsigned i = (unsigned) s;
  return i < sizeof(kKeys) / sizeof(kKeys[0]) ? kKeys[i] : "";
}

// ---- Names -----------------------------------------------------------------

namespace detail {

// One UTF-8 letter as its plain capital: Latin-1 and Latin Extended-A, so
// "ç" is C and "ę" is E ("Rębecki", 12/5). Returns the bytes used; *out is 0
// for anything else.
inline size_t ufc_fold(const char *p, char *out) {
  const unsigned char c = (unsigned char) p[0];
  if (c < 0x80) {
    *out = (char) ((c >= 'a' && c <= 'z') ? c - 32 : c);
    return 1;
  }
  const unsigned char d = (unsigned char) p[1];
  if (c >= 0xC3 && c <= 0xC5 && d >= 0x80 && d <= 0xBF) {
    // U+00C0 to U+00FF, then U+0100 to U+017F: the plain letter each is built on
    static const char kBase[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTSAAAAAAACEEEEIIIIDNOOOOOxOUUUUYTY"
                                "AAAAAACCCCCCCCDDDDEEEEEEEEEEGGGGGGGGHHHHIIIIIIIIIIIIJJKKKLLLLLLL"
                                "LLLNNNNNNNNNOOOOOOOORRRRRRSSSSSSSSTTTTTTUUUUUUUUUUUUWWYYYZZZZZZS";
    static_assert(sizeof(kBase) == 0x180 - 0xC0 + 1, "one letter per code point from U+00C0 to U+017F");
    const unsigned cp = ((c & 0x1Fu) << 6) | (d & 0x3Fu);
    *out = cp >= 0xC0 ? kBase[cp - 0xC0] : 0;
    if (*out == 'x')
      *out = 0;  // the multiplication and division signs
    return 2;
  }
  *out = 0;
  size_t n = 1;
  while ((((unsigned char) p[n]) & 0xC0) == 0x80)
    n++;
  return n;
}

// Upper case, accents folded, letters, digits, spaces, hyphens, dots, colons and
// apostrophes kept, single spaces.
inline void ufc_upper(char *dst, size_t n, const char *src) {
  size_t o = 0;
  for (const char *p = src; p != nullptr && *p != '\0' && o + 1 < n;) {
    char c;
    p += ufc_fold(p, &c);
    if (c == ' ' && (o == 0 || dst[o - 1] == ' '))
      continue;
    if (c != 0 && (c == ' ' || c == '-' || c == '.' || c == ':' || c == '\'' || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
      dst[o++] = c;
  }
  while (o > 0 && dst[o - 1] == ' ')
    o--;
  dst[o] = '\0';
}

inline uint32_t ufc_id(JsonVariantConst v) {
  if (v.is<const char *>())
    return (uint32_t) strtoul(v.as<const char *>(), nullptr, 10);
  return v | 0u;
}

inline int64_t ufc_time(const char *iso) { return parse_iso8601_z(iso); }

// Where the last word of s[0..len) starts, 0 when it is the only one.
inline size_t ufc_last_word(const char *s, size_t len) {
  while (len > 0 && s[len - 1] != ' ')
    len--;
  return len;
}

// A last word that isn't a name by itself: "Jr.", "SR", "III".
inline bool ufc_suffix(const char *word) {
  for (const char *s : {"JR", "JR.", "SR", "SR.", "II", "III", "IV"})
    if (strcasecmp(word, s) == 0)
      return true;
  return false;
}

}  // namespace detail

// The surname, as the board names a fighter: what follows the initial in
// ESPN's shortName ("I. Machado Garry"), else the last word of displayName,
// with the word before it when that is a "Jr." or a "III".
inline void ufc_surname(char *out, size_t n, const char *short_name, const char *display_name) {
  const char *src = nullptr;
  if (short_name != nullptr) {
    const char *dot = strstr(short_name, ". ");
    if (dot != nullptr && dot[2] != '\0')
      src = dot + 2;
  }
  if (src == nullptr && display_name != nullptr && display_name[0] != '\0') {
    size_t at = detail::ufc_last_word(display_name, strlen(display_name));
    if (at > 0 && detail::ufc_suffix(display_name + at))
      at = detail::ufc_last_word(display_name, at - 1);
    src = display_name[at] != '\0' ? display_name + at : display_name;
  }
  if (src == nullptr)
    src = short_name;
  detail::ufc_upper(out, n, src != nullptr ? src : "");
}

// ESPN's "24-6-0" as "24-6"; a record with draws keeps them ("15-10-2").
// Anything that isn't digits and hyphens is dropped.
inline void ufc_record(char *out, size_t n, const char *summary) {
  size_t o = 0;
  for (const char *p = summary; p != nullptr && *p != '\0' && o + 1 < n; p++)
    if ((*p >= '0' && *p <= '9') || *p == '-')
      out[o++] = *p;
  out[o] = '\0';
  // Wins, losses and draws: a third part of 0 goes
  const char *first = strchr(out, '-');
  const char *second = first != nullptr ? strchr(first + 1, '-') : nullptr;
  if (second != nullptr && strcmp(second, "-0") == 0)
    out[second - out] = '\0';
}

// The code in a flag's link: ".../countries/500/ngr.png" is "ngr". Anything
// but two or three lower case letters is dropped, as it goes into a link.
inline void ufc_country(char (&out)[4], const char *href) {
  out[0] = '\0';
  const char *slash = href != nullptr ? strrchr(href, '/') : nullptr;
  if (slash == nullptr)
    return;
  size_t k = 0;
  while (slash[1 + k] >= 'a' && slash[1 + k] <= 'z')
    k++;
  if (k < 2 || k > 3 || strcmp(slash + 1 + k, ".png") != 0)
    return;
  memcpy(out, slash + 1, k);
  out[k] = '\0';
}

// ---- The reads -------------------------------------------------------------

namespace detail {

inline void fill_ufc_card_filter(JsonDocument &f) {
  JsonObject ev = keep_each(f.to<JsonObject>(), "events");
  keep(ev, {"id", "name"});
  JsonObject c = keep_each(ev, "competitions");
  keep(c, {"id", "date"});
  keep(keep_in(c, "type"), {"abbreviation"});
  keep(keep_in(keep_in(c, "format"), "regulation"), {"periods"});
  JsonObject st = keep_in(c, "status");
  keep(st, {"clock", "displayClock", "period"});
  keep(keep_in(st, "type"), {"name", "state"});
  JsonObject d = keep_each(c, "details");
  keep(d, {"id"});
  keep(keep_in(d, "type"), {"id"});
  JsonObject a = keep_each(c, "competitors");
  keep(a, {"id", "order", "winner"});
  JsonObject who = keep_in(a, "athlete");
  keep(who, {"shortName", "displayName"});
  keep(keep_in(who, "flag"), {"href"});
  keep(keep_each(a, "records"), {"summary"});
  keep(keep_each(keep_each(a, "linescores"), "linescores"), {"value"});
}

}  // namespace detail

// ESPN's site scoreboard for mma/ufc: every bout of the card it lists, the
// first event with a bout on when it lists more than one. True for a
// scoreboard document, even one with no event or no bouts yet.
template<typename TInput> bool parse_ufc_card(TInput &input, UfcCard &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_ufc_card_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(20));
  if (err || !doc["events"].is<JsonArrayConst>())
    return false;
  JsonArrayConst events = doc["events"].as<JsonArrayConst>();
  // The event to show: one with a bout on, else the first
  JsonObjectConst e = events[0];
  for (JsonObjectConst x : events) {
    bool on = false;
    for (JsonObjectConst b : x["competitions"].as<JsonArrayConst>()) {
      const UfcState s = ufc_state(b["status"]["type"]["name"] | "", b["status"]["type"]["state"] | "");
      on = on || ufc_on(s) || ufc_walking(s);
    }
    if (on) {
      e = x;
      break;
    }
  }
  UfcCard card;
  card.valid = true;
  if (!e.isNull()) {
    card.event = detail::ufc_id(e["id"]);
    detail::ufc_upper(card.name, sizeof(card.name), e["name"] | "");
    // The main event is fought last, so a card longer than kUfcBouts keeps
    // its last bouts and drops the earliest
    for (JsonObjectConst b : e["competitions"].as<JsonArrayConst>()) {
      UfcBout x;
      x.id = detail::ufc_id(b["id"]);
      if (x.id == 0)
        continue;
      x.start = detail::ufc_time(b["date"] | (const char *) nullptr);
      x.state = ufc_state(b["status"]["type"]["name"] | "", b["status"]["type"]["state"] | "");
      const int period = b["status"]["period"] | 0;
      x.round = (uint8_t) (period > 0 && period <= 9 ? period : 0);
      const int rounds = b["format"]["regulation"]["periods"] | 3;
      x.rounds = (uint8_t) (rounds >= 1 && rounds <= 5 ? rounds : 3);
      // The clock in seconds; ESPN's displayClock ("2:17") when it has no number
      float secs = b["status"]["clock"] | -1.0f;
      if (secs < 0) {
        const char *dc = b["status"]["displayClock"] | "";
        const char *colon = strchr(dc, ':');
        secs = colon != nullptr ? (float) (atoi(dc) * 60 + atoi(colon + 1)) : 0.0f;
      }
      x.clock_s = (uint16_t) (secs > 0 && secs < 3600 ? secs + 0.5f : 0);
      detail::ufc_upper(x.weight, sizeof(x.weight), b["type"]["abbreviation"] | "");
      uint8_t plays = 0;
      for (JsonObjectConst p : b["details"].as<JsonArrayConst>()) {
        const uint32_t type = detail::ufc_id(p["type"]["id"]), id = detail::ufc_id(p["id"]);
        if (id == 0 || (type != kUfcKnockdown && type != kUfcSubAttempt) || plays == kUfcPlays)
          continue;
        if (type == kUfcKnockdown)
          x.knockdowns |= (uint8_t) (1u << plays);
        x.play[plays++] = id;
      }
      // The corners by ESPN's order, which isn't always the list's
      uint8_t k = 0;
      for (JsonObjectConst f : b["competitors"].as<JsonArrayConst>()) {
        const int order = f["order"] | 0;
        UfcFighter &to = order == 2 ? x.blue : order == 1 ? x.red : (k == 0 ? x.red : x.blue);
        k++;
        to = UfcFighter{};
        to.id = detail::ufc_id(f["id"]);
        ufc_surname(to.name, sizeof(to.name), f["athlete"]["shortName"] | (const char *) nullptr,
                    f["athlete"]["displayName"] | (const char *) nullptr);
        ufc_record(to.record, sizeof(to.record), f["records"][0]["summary"] | "");
        ufc_country(to.country, f["athlete"]["flag"]["href"] | (const char *) nullptr);
        to.winner = f["winner"] | false;
        // A decision's scores: one entry, the total, with each judge's inside it
        uint8_t q = 0;
        for (JsonObjectConst s : f["linescores"][0]["linescores"].as<JsonArrayConst>()) {
          const float v = s["value"] | 0.0f;
          if (q < 3)
            to.judge[q++] = (uint8_t) (v > 0 && v < 100 ? v : 0);
        }
      }
      if (card.n == kUfcBouts) {
        for (uint8_t i = 1; i < kUfcBouts; i++)
          card.bout[i - 1] = card.bout[i];
        card.n--;
        card.dropped++;
      }
      card.bout[card.n++] = x;
    }
  }
  out = card;
  return true;
}

namespace detail {

inline void fill_ufc_bout_filter(JsonDocument &f) {
  JsonObject root = f.to<JsonObject>();
  keep(root, {"id", "matchNumber"});
  keep(keep_each(root, "types"), {"text"});
  keep(keep_in(root, "cardSegment"), {"description"});
}

}  // namespace detail

// One bout's competition document on ESPN's core API: whether it is a title
// fight, its place on the card and its card part. False for another bout's
// document or none.
template<typename TInput> bool parse_ufc_bout(TInput &input, uint32_t bout, UfcBoutInfo &out) {
  JsonDocument filter(detail::json_allocator());
  detail::fill_ufc_bout_filter(filter);
  JsonDocument doc(detail::json_allocator());
  DeserializationError err = deserializeJson(doc, input, DeserializationOption::Filter(filter),
                                             DeserializationOption::NestingLimit(10));
  if (err || detail::ufc_id(doc["id"]) != bout || bout == 0)
    return false;
  UfcBoutInfo info;
  info.bout = bout;
  const int match = doc["matchNumber"] | 0;
  info.match = (uint8_t) (match > 0 && match < 100 ? match : 0);
  for (JsonObjectConst t : doc["types"].as<JsonArrayConst>()) {
    const char *text = t["text"] | "";
    info.title = info.title || strstr(text, "Title") != nullptr || strstr(text, "TITLE") != nullptr;
  }
  detail::ufc_upper(info.segment, sizeof(info.segment), doc["cardSegment"]["description"] | "");
  out = info;
  return true;
}

// The parsers over a read's stream, in espn_parse.cpp
bool parse_ufc_card_from(ByteSource &input, UfcCard &out);
bool parse_ufc_bout_from(ByteSource &input, uint32_t bout, UfcBoutInfo &out);

// ---- Which bout, and when to read ------------------------------------------

// The main event: the last bout fought that isn't cancelled. -1 for none.
inline int ufc_main(const UfcCard &c) {
  for (int i = (int) c.n - 1; i >= 0; i--)
    if (c.bout[i].state != UfcState::CANCELED)
      return i;
  return -1;
}

// Fight night has begun: a bout is past its schedule
inline bool ufc_underway(const UfcCard &c) {
  for (uint8_t i = 0; i < c.n; i++)
    if (c.bout[i].state != UfcState::SCHEDULED && c.bout[i].state != UfcState::CANCELED)
      return true;
  return false;
}

inline int ufc_find(const UfcCard &c, uint32_t id) {
  for (uint8_t i = 0; i < c.n; i++)
    if (id != 0 && c.bout[i].id == id)
      return i;
  return -1;
}

// A followed fighter is in the bout
inline bool ufc_mine(const UfcBout &b, const UfcFollow &f) {
  return ufc_follows_fighter(f, b.red.id) || ufc_follows_fighter(f, b.blue.id);
}

// The owner follows bout i: one of their fighters is in it, or Fight cards
// takes it in. The scoreboard doesn't name a card's parts, but gives each
// bout its part's start, so the main card is the bouts that start with the
// main event (checked against ESPN's own card parts on the 11/21 and
// 12/5/2026 cards).
inline bool ufc_follows(const UfcCard &c, int i, const UfcFollow &f) {
  if (i < 0 || i >= (int) c.n)
    return false;
  if (ufc_mine(c.bout[i], f))
    return true;
  const int m = ufc_main(c);
#if LEAGUE_PFL()
  switch ((UfcCards) (c.pfl ? pfl_cards(f) : f.cards)) {
#else
  switch ((UfcCards) f.cards) {
#endif
    case UfcCards::MAIN:
      return i == m;
    case UfcCards::MAIN_CARD:
      return m >= 0 && c.bout[i].start == c.bout[m].start;
    case UfcCards::ALL:
      return true;
    default:
      return false;
  }
}

// The bouts on or still to be fought before bout i, 0 until the card begins
inline uint8_t ufc_ahead(const UfcCard &c, int i) {
  uint8_t n = 0;
  if (ufc_underway(c))
    for (int k = 0; k < i && k < (int) c.n; k++)
      if (c.bout[k].state != UfcState::FINAL && c.bout[k].state != UfcState::CANCELED)
        n++;
  return n;
}

// The latest result of the night before bout `at`: the last one fought that is
// final. -1 for none yet.
inline int ufc_last_final(const UfcCard &c, int at) {
  for (int i = (at < (int) c.n ? at : (int) c.n) - 1; i >= 0; i--)
    if (c.bout[i].state == UfcState::FINAL)
      return i;
  return -1;
}

// Bout `at`'s number in the order fought and how many the card has, the
// cancelled ones left out and the ones dropped off the front counted
inline void ufc_count(const UfcCard &c, int at, unsigned *nth, unsigned *of) {
  *nth = *of = c.dropped;
  for (int i = 0; i < (int) c.n; i++) {
    if (c.bout[i].state == UfcState::CANCELED)
      continue;
    (*of)++;
    if (i <= at)
      (*nth)++;
  }
}

// The gap before a bout on fight night: the card is underway, `b` isn't and
// it is the next to fight. One further off (the owner follows the main event
// and the prelims are on) isn't up next: the bout board says how far off.
inline bool ufc_between(const UfcCard &c, const UfcBout &b) {
  return ufc_walking(b.state) ||
         (b.state == UfcState::SCHEDULED && ufc_underway(c) && ufc_ahead(c, ufc_find(c, b.id)) == 0);
}

// The bout the board shows, of the ones the owner follows: the one on, else
// `held` (a bout that just ended, kept ufc_hold_ms by the caller; 0 for none)
// while it is still listed, else the one walking out, else during the card
// the next to fight, else before it the first with a fighter they follow,
// else the last of them (the main event, before the card and once it is
// over, unless Fight cards is off). -1 for a card with none.
// any: the UFC chip in Live games brings the page up for every bout
// (ufc_any_on), so the one on, held or walking out counts whoever is in it.
inline int ufc_pick(const UfcCard &c, uint32_t held, const UfcFollow &f, bool any = false) {
  for (uint8_t i = 0; i < c.n; i++)
    if (ufc_on(c.bout[i].state) && (any || ufc_follows(c, i, f)))
      return i;
  const int h = ufc_find(c, held);
  if (h >= 0 && c.bout[h].state == UfcState::FINAL && (any || ufc_follows(c, h, f)))
    return h;
  for (uint8_t i = 0; i < c.n; i++)
    if (ufc_walking(c.bout[i].state) && (any || ufc_follows(c, i, f)))
      return i;
  const bool underway = ufc_underway(c);
  for (uint8_t i = 0; i < c.n; i++)
    if (c.bout[i].state == UfcState::SCHEDULED && (underway ? ufc_follows(c, i, f) : ufc_mine(c.bout[i], f)))
      return i;
  for (int i = (int) c.n - 1; i >= 0; i--)
    if (c.bout[i].state != UfcState::CANCELED && ufc_follows(c, i, f))
      return i;
  return -1;
}

// The wait before the next scoreboard read, by what the card is doing
inline uint32_t ufc_every(const UfcCard &c, int64_t now) {
  if (!c.valid || c.n == 0)
    return kUfcIdleMs;
  bool left = false;
  int64_t first = 0;
  for (uint8_t i = 0; i < c.n; i++) {
    const UfcBout &b = c.bout[i];
    if (ufc_on(b.state) || ufc_walking(b.state))
      return kUfcLiveMs;
    if (b.state == UfcState::SCHEDULED) {
      left = true;
      if (b.start != 0 && (first == 0 || b.start < first))
        first = b.start;
    }
  }
  if (ufc_underway(c))
    return left ? kUfcCardMs : kUfcDoneMs;
  return first != 0 && first - now <= kUfcNearS ? kUfcNearMs : kUfcIdleMs;
}

// After a bout's document, its result or a fighter's document missed (no
// answer, an error, or held back by UfcInfoWait), the next scoreboard read
// comes this soon instead of half an hour on, so a missed tale of the tape
// comes back in minutes. Above a minute, so a document that always answers
// 404 isn't asked for constantly.
constexpr uint32_t kUfcMissMs = 3 * 60 * 1000;

// The wait before the next scoreboard read: ufc_every, shorter while a bout
// that just ended is held (`held`: its winner and how are still coming in),
// and after a detail read missed (`missed`) once ESPN's refusal wait, if one
// runs (`info_waiting`), is over.
inline uint32_t ufc_read_every(const UfcCard &c, int64_t now, bool held, bool missed, bool info_waiting) {
  uint32_t every = ufc_every(c, now);
  if (held && every > kUfcCardMs)
    every = kUfcCardMs;
  if (missed && !info_waiting && every > kUfcMissMs)
    every = kUfcMissMs;
  return every;
}

// How long `held`, a bout that just ended, is held on the board. The night's
// last one has nothing waiting behind it, so it is held, and read every
// kUfcCardMs, until ESPN has settled its result. An earlier bout keeps its
// three minutes once the card is over, or one whose hold had run out would
// be held again when the main event ends.
inline uint32_t ufc_hold_ms(const UfcCard &c, uint32_t held) {
  const int last = ufc_main(c);
  return last >= 0 && c.bout[last].id == held && ufc_every(c, 0) == kUfcDoneMs ? kUfcLastHoldMs : kUfcHoldMs;
}

// ESPN can say a round is over for the whole of the next one. On UFC 335's
// first bout (12/12/2026) its scoreboard and the bout's core status both went
// from "End R1" (round 1, no clock) straight to "End R2" with round 2's clock
// running, 2:27, 1:47, 1:08, 0:30, until round 2 really ended (no clock), and
// then to round 3 in progress. A round ESPN ends late isn't that: on 12/5 it
// sent round 2 at 0:06, then "End R2" at 0:02, then round 3. So an
// END_OF_ROUND is the round being fought, and the bout LIVE, when the read
// before had the bout on in an earlier round, or had it at END_OF_ROUND in
// this round with more on the clock. ESPN moved that clock about every 40
// seconds, so two reads 20 seconds apart can have the same time: a round
// already shown as fought stays so while its clock stands or runs down. No
// clock is the break again. `before` is the card read just before, null when
// there was none or it was too old to compare with.
inline void ufc_fix_rounds(UfcCard &card, const UfcCard *before) {
  if (before == nullptr || before->event != card.event)
    return;
  for (uint8_t i = 0; i < card.n; i++) {
    UfcBout &b = card.bout[i];
    if (b.state != UfcState::BREAK || b.clock_s == 0)
      continue;
    const int k = ufc_find(*before, b.id);
    if (k < 0)
      continue;
    const UfcBout &was = before->bout[k];
    const bool next_round = ufc_on(was.state) && was.round != 0 && was.round < b.round;
    const bool same_round = was.round == b.round;
    const bool running = same_round && ((was.fought && was.clock_s >= b.clock_s) ||
                                        (was.state == UfcState::BREAK && was.clock_s > b.clock_s));
    if (next_round || running) {
      b.state = UfcState::LIVE;
      b.fought = true;
    }
  }
}

// Sets when each bout's clock started counting, for a card read at now_ms
// (never 0). A clock ESPN repeats keeps the count it had: on UFC 335
// (12/12/2026) about half came back the same in the next read, 20 seconds on,
// and one stood at 4:28 for 140 seconds of fighting, then went to 1:59. Any
// other clock, a correction up included, counts from this read. `before` is
// the card in hand, after ufc_fix_rounds has settled the new one's states.
inline void ufc_clock_from(UfcCard &card, const UfcCard &before, uint32_t now_ms) {
  const bool same_card = before.valid && before.event == card.event;
  for (uint8_t i = 0; i < card.n; i++) {
    UfcBout &b = card.bout[i];
    b.clock_ms = now_ms;
    const int k = same_card ? ufc_find(before, b.id) : -1;
    if (k < 0)
      continue;
    const UfcBout &was = before.bout[k];
    if (was.clock_ms != 0 && was.state == b.state && was.round == b.round && was.clock_s == b.clock_s)
      b.clock_ms = was.clock_ms;
  }
}

// Seconds left in the round now, counted down from clock_ms while the round
// is on, until kUfcStaleMs after the last read that worked (ok_ms). ESPN
// doesn't say when the referee stops the clock, so the count runs on then.
inline uint16_t ufc_clock_left(const UfcBout &b, uint32_t ok_ms, uint32_t now_ms) {
  if (b.state != UfcState::LIVE || b.clock_ms == 0 || ok_ms == 0)
    return b.clock_s;
  const uint32_t since = now_ms - ok_ms;
  const uint32_t s = (ok_ms - b.clock_ms + (since > kUfcStaleMs ? kUfcStaleMs : since)) / 1000;
  return (uint16_t) (s >= b.clock_s ? 0 : b.clock_s - s);
}

// The card on the board is out of date: no read has worked for a minute past
// when the next was due (every, from ufc_every), and the last one failed.
// The page then says it's trying again instead of drawing old bouts as live.
inline bool ufc_stale(bool failing, uint32_t ok_ms, uint32_t now_ms, uint32_t every) {
  return failing && (ok_ms == 0 || now_ms - ok_ms > every + kUfcStaleMs);
}

// A read's bout details (title, place on the card) replace the ones in hand
// unless those are the board's bout and the read's aren't: a read picks its
// bout before a bout that just ended is held, so it can bring the next one's.
inline bool ufc_take_info(uint32_t read_for, uint32_t have, uint32_t on_board) {
  return read_for == on_board || have != on_board;
}

// The bout details read's own wait after ESPN refused it (HTTP 403 or 429).
// The scoreboard reads go on as the card needs (ufc_every) and the board
// keeps its bout, round and clock; only the details wait out the refusal
// backoff (poll_timing.h: 2.5 to 5 minutes for the first, doubling up to an
// hour, longer when ESPN says Retry-After). A details read that got no
// answer or didn't parse tries again on the next scoreboard read, which
// comes within kUfcMissMs (ufc_read_every), as does the first after a wait.
// The fighters' documents (ufc_week.h) are read with them and share the wait.
struct UfcInfoWait {
  uint32_t ms{0};          // millis() of the last refusal, 0 = none since a details read worked
  uint32_t backoff_ms{0};  // the wait it started
  Backoff b;
  bool waiting(uint32_t now) const { return this->ms != 0 && now - this->ms < this->backoff_ms; }
  // A details read came back: read (answered and parsed), else its HTTP
  // status (0 for no answer). `rnd` is any random number. True when it was
  // refused and started a wait.
  bool result(uint32_t now, bool read, int http, uint32_t retry_after_ms, uint32_t rnd) {
    if (read) {
      this->ms = 0;
      this->b.clear();
      return false;
    }
    if (!is_throttle_status(http))
      return false;
    this->ms = now == 0 ? 1 : now;
    this->backoff_ms = this->b.fail(true, retry_after_ms, rnd);
    return true;
  }
};

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
