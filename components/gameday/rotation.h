// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The owner's own rotation: the screens and pictures they picked, in their
// order, each up for its own time, round and round. A game of the owner's
// takes the panel near its start (wake.h take_game_time) and the rotation
// goes on with its next row after the final. "Show now" puts a row up at
// once, over a game too, and a row can be kept up until the owner presses
// play.
//
// Saved as one fixed-size blob, kept in PSRAM (rotation_screen.cpp). The
// blob has room for more rotations than are played today.
//
// In a set request, the state document and the settings backup it is one
// line of text, as effect playlists are:
//   My rotation=weather|60,lib:12|20,scoreboard|60
// A name, then its rows, each a screen's word (After the game's words,
// wake.h) or a picture and its seconds. pic:N is one of the four pictures
// kept in the settings flash and lib:N one in the picture library, by the
// number each picture's own list gives it.
// Pure, with no ESPHome includes, so the host tests cover it.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "playlists.h"

namespace espn {

constexpr int kRotStoreLists = 4;  // rotations the saved blob has room for
constexpr int kRotLists = 1;       // rotations this firmware takes and plays
constexpr int kRotRows = 16;       // rows in one
constexpr uint16_t kRotSecsMin = 5;
constexpr uint16_t kRotSecsMax = 3600;
constexpr uint16_t kRotSecsDefault = 30;

// What a row shows. Saved, so append only.
enum class RotKind : uint8_t {
  NONE = 0,
  BOARD = 1,
  CLOCK = 2,
  SMART = 3,
  EFFECTS = 4,
  FLIGHTS = 5,
  WEATHER = 6,
  PIC = 7,  // one of the four pictures (picture.h), by its PicInfo::id
  LIB = 8,  // a library picture (media_lib.h), by its LibItem::id
};

struct RotRow {
  uint8_t kind;   // RotKind
  uint8_t spare;
  uint16_t secs;  // time on screen
  uint32_t id;    // PIC and LIB: which picture
} __attribute__((packed));
static_assert(sizeof(RotRow) == 8, "RotRow is part of a saved blob");

struct RotList {
  char name[kListNameMax + 1];  // terminated
  uint8_t count;                // rows in it, 0 to kRotRows
  uint8_t spare[6];
  RotRow row[kRotRows];
} __attribute__((packed));

struct RotStore {
  uint8_t version;
  uint8_t count;    // rotations, 0 to kRotLists
  uint8_t playing;  // the one playing, 1-based; 0 off. Kept through a restart.
  uint8_t held;     // its row kept up until play is pressed, 1-based; 0 none. Kept too.
  uint8_t spare[4];
  RotList list[kRotStoreLists];
} __attribute__((packed));
static_assert(sizeof(RotStore) == 616,
              "RotStore is saved: a new size needs a new preference key or a migration, not a new number");
constexpr uint8_t kRotStoreVersion = 1;

// A screen's word in the text, and its option in "Select Page" (Showing).
struct RotPage {
  RotKind kind;
  const char *word;
  const char *option;
};
constexpr RotPage kRotPages[] = {
    {RotKind::BOARD, "scoreboard", "Scoreboard"}, {RotKind::CLOCK, "clock", "Clock"},
    {RotKind::SMART, "smartboard", "Smart board"}, {RotKind::EFFECTS, "effects", "Effects"},
    {RotKind::FLIGHTS, "flights", "Flights"},     {RotKind::WEATHER, "weather", "Weather"},
};

inline const RotPage *rot_page(uint8_t kind) {
  for (const auto &p : kRotPages)
    if ((uint8_t) p.kind == kind)
      return &p;
  return nullptr;
}

inline bool rot_is_picture(const RotRow &r) {
  return r.kind == (uint8_t) RotKind::PIC || r.kind == (uint8_t) RotKind::LIB;
}

inline bool rot_same(const RotRow &a, const RotRow &b) { return a.kind == b.kind && a.id == b.id; }

// Whether there is anything to play. The Scoreboard alone is the panel as it
// is with no rotation, so After the game and the picture card go on working.
inline bool rot_plays(const RotList &l) {
  return l.count > 1 || (l.count == 1 && l.row[0].kind != (uint8_t) RotKind::BOARD);
}

inline uint16_t rot_secs(long s) {
  return (uint16_t) (s < kRotSecsMin ? kRotSecsMin : s > kRotSecsMax ? kRotSecsMax : s);
}

// One row from "weather|60" or "lib:12|20". False for a word this firmware
// doesn't have or a picture with no number, which is left out. No seconds,
// or seconds that aren't a whole number, are the default.
inline bool rot_parse_row(const std::string &text, RotRow &r) {
  r = RotRow{};
  const size_t bar = text.find('|');
  const std::string what = text.substr(0, bar);
  int secs = 0;
  r.secs = bar != std::string::npos && parse_whole_int(text.substr(bar + 1), secs) ? rot_secs(secs) : kRotSecsDefault;
  for (const auto &p : kRotPages)
    if (what == p.word) {
      r.kind = (uint8_t) p.kind;
      return true;
    }
  const bool lib = what.compare(0, 4, "lib:") == 0;
  if (!lib && what.compare(0, 4, "pic:") != 0)
    return false;
  uint64_t id = 0;
  for (size_t i = 4; i < what.size(); i++) {
    if (what[i] < '0' || what[i] > '9')
      return false;
    id = id * 10 + (uint64_t) (what[i] - '0');
    if (id > UINT32_MAX)
      return false;
  }
  if (id == 0)
    return false;
  r.kind = (uint8_t) (lib ? RotKind::LIB : RotKind::PIC);
  r.id = (uint32_t) id;
  return true;
}

// The set text into the store's rotations: kRotLists of them at most, with
// kRotRows rows each. "" clears them. What is playing is the caller's, and
// so is the row kept up (rot_held_after).
inline void rot_parse(const std::string &v, RotStore &st) {
  const uint8_t playing = st.playing, held = st.held;
  memset(&st, 0, sizeof(st));
  st.version = kRotStoreVersion;
  st.playing = playing;
  st.held = held;
  size_t start = 0;
  while (start < v.size() && st.count < kRotLists) {
    size_t end = v.find(';', start);
    const std::string part = v.substr(start, end == std::string::npos ? std::string::npos : end - start);
    start = end == std::string::npos ? v.size() : end + 1;
    const size_t eq = part.find('=');
    const std::string name = list_name_clean(part.substr(0, eq));
    if (name.empty())
      continue;
    RotList &l = st.list[st.count++];
    memcpy(l.name, name.data(), name.size() < kListNameMax ? name.size() : kListNameMax);
    size_t p = eq == std::string::npos ? part.size() : eq + 1;
    while (p < part.size() && l.count < kRotRows) {
      size_t comma = part.find(',', p);
      RotRow r;
      if (rot_parse_row(part.substr(p, comma == std::string::npos ? std::string::npos : comma - p), r))
        l.row[l.count++] = r;
      p = comma == std::string::npos ? part.size() : comma + 1;
    }
  }
  if (st.playing > st.count || (st.playing != 0 && !rot_plays(st.list[st.playing - 1])))
    st.playing = 0;
  if (st.playing == 0)
    st.held = 0;
}

// What a set text or a backup holds that rot_parse leaves out, for the log
// and a restore's reply: a row this firmware can't show, a row past
// kRotRows, a rotation past kRotLists.
inline std::vector<std::string> rot_left_out(const std::string &v) {
  std::vector<std::string> out;
  int lists = 0;
  for (size_t start = 0; start < v.size();) {
    size_t end = v.find(';', start);
    end = end == std::string::npos ? v.size() : end;
    const std::string part = v.substr(start, end - start);
    start = end + 1;
    const size_t eq = part.find('=');
    if (list_name_clean(part.substr(0, eq)).empty())
      continue;
    if (++lists > kRotLists) {
      out.push_back(part.substr(0, eq));
      continue;
    }
    int rows = 0;
    for (size_t p = eq == std::string::npos ? part.size() : eq + 1; p < part.size();) {
      size_t comma = part.find(',', p);
      comma = comma == std::string::npos ? part.size() : comma;
      const std::string row = part.substr(p, comma - p);
      p = comma + 1;
      RotRow r;
      if (!row.empty() && (!rot_parse_row(row, r) || ++rows > kRotRows))
        out.push_back(row);
    }
  }
  return out;
}

// The longest text rot_text writes, with its terminator.
constexpr size_t kRotTextMax = (size_t) kRotLists * (kListNameMax + 2 + (size_t) kRotRows * 21) + 1;

// The store as set text into out (kRotTextMax bytes). No heap: the state
// document asks on every rebuild.
inline void rot_text(const RotStore &st, char *out, size_t cap) {
  size_t n = 0;
  out[0] = '\0';
  auto add = [&](int wrote) { n = wrote < 0 || n + (size_t) wrote >= cap ? cap - 1 : n + (size_t) wrote; };
  for (uint8_t i = 0; i < st.count && i < kRotLists; i++) {
    const RotList &l = st.list[i];
    add(snprintf(out + n, cap - n, "%s%s=", i > 0 ? ";" : "", l.name));
    for (uint8_t k = 0; k < l.count && k < kRotRows; k++) {
      const RotRow &r = l.row[k];
      const RotPage *p = rot_page(r.kind);
      if (p != nullptr)
        add(snprintf(out + n, cap - n, "%s%s|%u", k > 0 ? "," : "", p->word, (unsigned) r.secs));
      else
        add(snprintf(out + n, cap - n, "%s%s:%u|%u", k > 0 ? "," : "", r.kind == (uint8_t) RotKind::LIB ? "lib" : "pic",
                     (unsigned) r.id, (unsigned) r.secs));
    }
  }
}

// A blob from flash that can't be right goes back to no rotation. One a
// newer firmware saved keeps what this one can play: the first kRotLists
// rotations, without the rows it doesn't know.
inline void rot_sanitize(RotStore &st) {
  bool ok = st.version == kRotStoreVersion && st.count <= kRotStoreLists && st.playing <= st.count;
  if (ok && st.count > kRotLists)
    st.count = kRotLists;
  if (ok && st.playing > st.count)
    st.playing = 0;
  for (uint8_t i = 0; ok && i < st.count; i++) {
    RotList &l = st.list[i];
    l.name[kListNameMax] = '\0';
    ok = l.name[0] != '\0' && l.count <= kRotRows;
    const uint8_t held = i + 1 == st.playing ? st.held : 0;
    if (held != 0)
      st.held = 0;
    uint8_t kept = 0;
    for (uint8_t k = 0; ok && k < l.count; k++) {
      if (rot_page(l.row[k].kind) == nullptr && !(rot_is_picture(l.row[k]) && l.row[k].id != 0))
        continue;
      l.row[kept] = l.row[k];
      l.row[kept].secs = rot_secs(l.row[kept].secs);
      kept++;
      if (k + 1 == held)
        st.held = kept;
    }
    l.count = kept;
  }
  if (!ok) {
    memset(&st, 0, sizeof(st));
    st.version = kRotStoreVersion;
  }
  if (st.playing != 0 && !rot_plays(st.list[st.playing - 1]))
    st.playing = 0;
  if (st.playing == 0)
    st.held = 0;
}

inline bool rot_has_picture(const RotList &l) {
  for (uint8_t k = 0; k < l.count; k++)
    if (rot_is_picture(l.row[k]))
      return true;
  return false;
}

// ---- Playing it -------------------------------------------------------------

struct RotPlay {
  uint8_t row{0};       // the row up, or the one that was up last
  bool up{false};       // row is on the screen
  bool started{false};  // a row has been up since the rotation was turned on
  bool game{false};     // a game has the panel
  bool now{false};      // row is up because the owner asked for it, over a game
  bool left{false};     // what is on the screen was a row that has been taken out
  uint32_t left_ms{0};  // what is left of its time
  uint32_t tick_ms{0};  // the last step
};

struct RotIn {
  uint32_t now{0};    // millis()
  bool hold{false};   // the screen is dark or something else has it: time stands still
  bool game{false};   // a game of the owner's is near, on, or its final still up
  bool lost{false};   // the row up is no longer what the panel shows
  uint16_t can{0};    // a bit per row that can go up now
  uint8_t keep{0};    // RotStore::held: this row stays up, from 1; 0 none
};

enum class RotDo : uint8_t {
  NONE,
  SHOW,   // put RotPlay::row up
  BOARD,  // put the Scoreboard up: a game has the panel, or no row can go up
};

inline bool rot_can(const RotIn &in, uint8_t row) { return (in.can >> row) & 1u; }

inline RotDo rot_put(const RotList &l, RotPlay &p, uint8_t row) {
  p.row = row;
  p.up = p.started = true;
  p.left = false;
  p.left_ms = (uint32_t) l.row[row].secs * 1000u;
  return RotDo::SHOW;
}

// The next row that can go up, after the one up last (from the top the
// first time). With no row that can, the Scoreboard, once.
inline RotDo rot_next(const RotList &l, RotPlay &p, const RotIn &in) {
  const uint8_t from = p.started ? (uint8_t) (p.row + 1) : 0;
  for (uint8_t i = 0; i < l.count; i++) {
    const uint8_t row = (uint8_t) ((from + i) % l.count);
    if (!rot_can(in, row))
      continue;
    if (p.up && !in.lost && row == p.row) {
      rot_put(l, p, row);  // the only one: it stays up, with no page change
      return RotDo::NONE;
    }
    return rot_put(l, p, row);
  }
  const bool was = p.up || p.left || !p.started;
  p.up = p.left = false;
  p.started = true;
  return was ? RotDo::BOARD : RotDo::NONE;
}

// The next row up: the one kept up, or in turn while there is none or it
// can't go up (a picture that was deleted).
inline RotDo rot_go_on(const RotList &l, RotPlay &p, const RotIn &in, bool kept) {
  return kept ? rot_put(l, p, (uint8_t) (in.keep - 1)) : rot_next(l, p, in);
}

// Whether what is up is the row that is kept up: not while that one can't go
// up and the others have their turns. held is RotStore::held.
inline bool rot_kept_up(const RotPlay &p, uint8_t held) {
  return held != 0 && (!p.up || p.row + 1 == held);
}

// Whether the list l never gets to the Scoreboard as it plays now: another row
// is kept up, or no row is the Scoreboard. A game that has the panel is on it,
// and so is a list with no row that can go up (rot_next).
inline bool rot_off_board(const RotList &l, const RotPlay &p, uint8_t held) {
  if (!p.up && (p.game || (p.started && !p.left)))
    return false;
  if (held <= l.count && rot_kept_up(p, held))
    return l.row[held - 1].kind != (uint8_t) RotKind::BOARD;
  for (uint8_t k = 0; k < l.count; k++)
    if (l.row[k].kind == (uint8_t) RotKind::BOARD)
      return false;
  return true;
}

// A picture row that didn't come up is passed over this long. A bit and a time
// for each row: with one memory for all of them, two that never load would
// bring each other back, and the Scoreboard would never go up. Rows change
// places in an edit, so an edit forgets them.
constexpr uint32_t kRotBadMs = 60u * 1000u;
struct RotBad {
  uint16_t rows{0};
  uint32_t ms[kRotRows]{};
};

inline void rot_bad_set(RotBad &b, uint8_t row, uint32_t now) {
  if (row >= kRotRows)
    return;
  b.rows |= (uint16_t) (1u << row);
  b.ms[row] = now;
}

inline bool rot_bad(const RotBad &b, uint8_t row, uint32_t now) {
  return row < kRotRows && ((b.rows >> row) & 1u) && now - b.ms[row] < kRotBadMs;
}

// What the state says when the screen isn't what the list or a tap asked for:
// "loading" while the picture of the row up is still being read, "failed" when
// the row to keep up (held, RotStore::held) is a picture that wouldn't come up,
// "nothing" when no row can go up, else "".
inline const char *rot_wait_word(const RotPlay &p, uint8_t held, const RotBad &bad, uint32_t now, bool loading) {
  if (held != 0 && rot_bad(bad, (uint8_t) (held - 1), now))
    return "failed";
  if (p.up)
    return loading ? "loading" : "";
  return p.started && !p.left && !p.game ? "nothing" : "";
}

// One step, a few times a second.
inline RotDo rot_step(const RotList &l, RotPlay &p, const RotIn &in) {
  const uint32_t dt = in.now - p.tick_ms;
  p.tick_ms = in.now;
  if (in.hold || l.count == 0)
    return RotDo::NONE;
  if (p.row >= l.count)
    p.row = 0;
  const bool kept = in.keep != 0 && in.keep <= l.count && rot_can(in, (uint8_t) (in.keep - 1));
  const bool here = kept && p.row == in.keep - 1;  // its time stands still
  if (p.up && !here)
    p.left_ms = p.left_ms > dt ? p.left_ms - dt : 0;
  const bool good = p.up && !in.lost && rot_can(in, p.row) && (here || p.left_ms > 0);
  if (p.now) {
    if (good) {
      if (here && !in.game)
        p.now = p.game = false;  // that game is over: the next one has the panel as usual
      return RotDo::NONE;
    }
    p.now = false;
    if (in.game) {
      p.up = p.left = false;
      return RotDo::BOARD;
    }
  }
  if (in.game) {
    if (p.game)
      return RotDo::NONE;
    p.game = true;
    p.up = p.left = false;
    return RotDo::BOARD;
  }
  if (p.game) {
    p.game = false;
    return rot_go_on(l, p, in, kept);
  }
  if (good && (here || !kept))
    return RotDo::NONE;
  return rot_go_on(l, p, in, kept);
}

// Play pressed on a row that was kept up: it has its time from now and the
// rotation goes on, or the game it was up over comes back. game is as it is
// now: that one may have ended while something else had the screen.
inline void rot_release(const RotList &l, RotPlay &p, bool game) {
  if (!game)
    p.now = p.game = false;
  if (p.up && p.row < l.count)
    p.left_ms = p.now ? 0 : (uint32_t) l.row[p.row].secs * 1000u;
}

// Show now on a row: up at once for its time, and the rotation goes on from
// it. During a game it is up for its time and the game comes back. game is
// as it is now: the player may not have looked since the rotation went on.
inline RotDo rot_show_now(const RotList &l, RotPlay &p, uint8_t row, uint32_t now, bool game) {
  if (row >= l.count)
    return RotDo::NONE;
  p.tick_ms = now;
  p.game = p.now = game;
  return rot_put(l, p, row);
}

// The row up is to stay up: only its time stops. Over a game too, one the
// player may not have looked at yet.
inline void rot_keep_up(RotPlay &p, bool game) {
  if (game)
    p.now = p.game = true;
}

// The row a "Show now" means, from its place (from 1) and what the page
// drew there ("" for none said): the rows may have moved since. -1 when it
// is gone.
inline int rot_find(const RotList &l, int place, const std::string &what) {
  RotRow want;
  if (what.empty())
    return place >= 1 && place <= l.count ? place - 1 : -1;
  if (!rot_parse_row(what, want))
    return -1;
  if (place >= 1 && place <= l.count && rot_same(l.row[place - 1], want))
    return place - 1;
  for (uint8_t i = 0; i < l.count; i++)
    if (rot_same(l.row[i], want))
      return i;
  return -1;
}

// Where the row up (at in the old rows) is in the new ones, -1 when it was
// taken out. The same screen can be in more than one row: with only times
// changed it is in its old place; else it is the row with its time too, the
// same one of those from the top; else any row of it.
inline int rot_moved_to(const RotList &was, uint8_t at, const RotList &l) {
  const RotRow up = was.row[at];
  bool times = was.count == l.count;
  for (uint8_t i = 0; times && i < l.count; i++)
    times = rot_same(was.row[i], l.row[i]);
  if (times)
    return at;
  int nth = 0, found = -1;
  for (uint8_t i = 0; i < at; i++)
    nth += rot_same(was.row[i], up) && was.row[i].secs == up.secs;
  for (uint8_t i = 0; i < l.count && nth >= 0; i++)
    if (rot_same(l.row[i], up) && l.row[i].secs == up.secs) {
      found = i;
      nth--;
    }
  for (uint8_t i = 0; i < l.count && found < 0; i++)
    if (rot_same(l.row[i], up))
      found = i;
  return found;
}

// The row kept up (held, from 1), after an edit: where it is now, 0 when it
// was taken out, so the rest go on in turn.
inline uint8_t rot_held_after(const RotList &was, uint8_t held, const RotList &l) {
  return held == 0 || held > was.count ? 0 : (uint8_t) (rot_moved_to(was, (uint8_t) (held - 1), l) + 1);
}

// The rows changed while one was up: it stays up with the time it had left,
// no more than its new time, wherever it moved to. Taken out, the row now in
// its place is next, or the game it was up over comes back.
inline void rot_after_edit(const RotList &was, const RotList &l, RotPlay &p) {
  if (!p.started || p.row >= was.count)
    return;
  const int at = rot_moved_to(was, p.row, l);
  if (at >= 0) {
    p.row = (uint8_t) at;
    const uint32_t most = (uint32_t) l.row[at].secs * 1000u;
    if (p.left_ms > most)
      p.left_ms = most;
    return;
  }
  p.left = p.left || p.up;
  if (p.now)
    p.game = false;  // the next step sees the game start again
  p.up = p.now = false;
  if (p.row == 0 || l.count == 0)
    p.started = false;  // from the top
  else
    p.row = (uint8_t) ((p.row < l.count ? p.row : l.count) - 1);
}

}  // namespace espn
