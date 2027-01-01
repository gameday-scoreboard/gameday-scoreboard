// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The media library: the owner's own GIFs and pictures, kept as files in
// the "media" folder of the shared storage area on boards whose flash map
// has one (components/storage_area). Pure, with no ESPHome includes, so the host
// tests run it; media_store.h keeps the files.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "espn_parse.h"  // GameState, tbd_day_epoch

namespace espn {

constexpr int kLibMax = 200;                  // pictures kept, at most
constexpr int kLibRemoveBatch = 20;           // pictures one save of the list deletes
constexpr size_t kLibMaxBytes = 1024 * 1024;  // one file
// Read from the storage area in one main loop pass while a picture loads
// (MediaStore::load_piece), so no pass holds LittleFS's lock for a whole
// file of up to kLibMaxBytes.
constexpr size_t kLibLoadPiece = 32 * 1024;
constexpr uint32_t kLibMaxFrames = 1500;      // one GIF
constexpr int kLibNameLen = 32;               // with its terminating zero
// Left free in the storage area, so LittleFS always has blocks to move
// files around in (it writes a changed block somewhere new first), and the
// other features that keep files there have room to write.
constexpr size_t kLibReserve = 64 * 1024;

// When a picture plays: its rules, switches kept in LibItem::rules, so more
// than one may be on. A new picture takes turns between games. Each rule
// plays once this build has the code for it: kLibRulesPlayed.
enum LibRule : uint8_t {
  LIB_BETWEEN = 1,  // takes turns between games, as the picture card does
  LIB_WIN = 2,      // after the owner's team wins
  LIB_MORNING = 4,  // takes turns from 6 AM to noon on a day a favorite plays, before kickoff
  LIB_TIME = 8,     // at a time of day (tod), once a day
  LIB_DATE = 16,    // takes turns, first, all day on a date (month, day)
  LIB_PIN = 32,     // stays up between games, as the idle screen, in place of the cards and the turns
};

// The rules this build plays, the only ones a set may turn on. The list
// (GET /gameday/library) sends it as "rules", so a page or an app shows a
// switch only for a rule the panel plays.
constexpr uint8_t kLibRulesPlayed = LIB_BETWEEN | LIB_WIN | LIB_MORNING | LIB_TIME | LIB_DATE | LIB_PIN;

// One picture in the library, as kept in its index file (media_store.cpp).
struct LibItem {
  uint32_t id{0};  // never 0, never reused while the library lives
  uint8_t kind{0};  // PicKind
  uint8_t rules{LIB_BETWEEN};
  uint8_t keep{1};   // saved but never read: a factory reset erases every picture
  uint8_t month{0};  // LIB_DATE: 1 to 12
  uint8_t day{0};    // LIB_DATE: 1 to 31
  uint8_t spare{0};
  uint16_t tod{0};  // LIB_TIME: minute of the day, 0 to 1439
  uint16_t w{0}, h{0};
  uint16_t frames{0};
  uint16_t spare2{0};
  uint32_t bytes{0};
  uint32_t loop_ms{0};  // one pass of a GIF, 0 for a still picture
  char name[kLibNameLen]{};
};
static_assert(sizeof(LibItem) == 60, "LibItem is saved in the index file: a new size needs a new index version");

// The index file's header: magic, version, count, the next id.
constexpr uint32_t kLibIndexMagic = 0x4C424447;  // "GDBL"
// A new version needs a migration in MediaStore::setup, not only a new
// number: a build that can't read the index starts an empty list, and an
// owner's pictures then wait in the folder, unlisted, as index.bad says.
constexpr uint16_t kLibIndexVersion = 1;
struct LibIndexHead {
  uint32_t magic;
  uint16_t version;
  uint16_t count;
  uint32_t next_id;
  uint32_t spare;
};
static_assert(sizeof(LibIndexHead) == 16, "the index file's header is saved: a new size needs a new index version");

// A name as the owner gave it, cut to fit, with control characters, quotes,
// backslashes and broken UTF-8 dropped (the list goes out as JSON with no
// escaping, and the page shows it as text). A letter of several bytes goes
// in whole or not at all.
inline void lib_set_name(LibItem &it, const char *name) {
  size_t o = 0;
  for (size_t i = 0; name != nullptr && name[i] != '\0';) {
    const unsigned char c = (unsigned char) name[i];
    const size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 && c >= 0xC2 ? 2 : (c & 0xF0) == 0xE0 ? 3
                                  : (c & 0xF8) == 0xF0 && c <= 0xF4  ? 4
                                                                      : 0;
    size_t k = 1;
    while (k < len && ((unsigned char) name[i + k] & 0xC0) == 0x80)
      k++;
    if (len == 0 || k < len) {  // a stray or cut-short byte sequence
      i += k;
      continue;
    }
    if (o + len >= (size_t) kLibNameLen)
      break;
    if (len > 1 || (c >= 0x20 && c != '"' && c != '\\' && c != 0x7F))
      for (k = 0; k < len; k++)
        it.name[o++] = name[i + k];
    i += len;
  }
  it.name[o] = '\0';
  if (o == 0)
    std::strcpy(it.name, "Picture");
}

// What a file of `bytes` may need: LittleFS keeps a file in whole 4 KB
// blocks, plus its metadata pair.
inline size_t lib_need(size_t bytes) { return ((bytes + 4095) / 4096 + 2) * 4096; }

// Room for a file of `bytes` given what the storage area has free.
inline bool lib_fits(size_t bytes, size_t free_bytes) {
  const size_t need = lib_need(bytes);
  return free_bytes >= need && free_bytes - need >= kLibReserve;
}

// An upload that would leave less than this free past the reserve, by the
// library's kept figure, has the area's used space read afresh first. The
// kept figure can drift low between restarts (media_store.h), and this way
// the drift only ever costs a walk of the area, never a file let into an
// area that is full.
constexpr size_t kLibRecheck = 256 * 1024;
inline bool lib_tight(size_t bytes, size_t free_bytes) {
  return free_bytes < lib_need(bytes) + kLibReserve + kLibRecheck;
}

// The bytes of storage area a file of `bytes` takes, as LittleFS counts its
// used space (lfs_fs_size counts every block a walk of the files reaches).
// With this build's 512-byte cache (CONFIG_LITTLEFS_CACHE_SIZE), a file of
// up to 512 bytes is kept inside its folder's metadata and takes no block
// of its own. A bigger one is a chain of 4 KB blocks, and each block after
// the first gives up 4 bytes per pointer back along the chain: one, plus
// one more for each time its number divides by two (lfs_ctz_index in
// joltwallet/littlefs 1.20.3, the LittleFS the storage_area component builds).
constexpr size_t kLfsBlock = 4096;
constexpr size_t kLfsInlineMax = 512;
inline size_t lib_file_bytes(size_t bytes) {
  if (bytes <= kLfsInlineMax)
    return 0;
  // lfs_ctz_index for the file's last byte: the number of its last block.
  const size_t off = bytes - 1;
  const size_t b = kLfsBlock - 2 * 4;
  size_t i = off / b;
  if (i != 0)
    i = (off - 4 * ((size_t) __builtin_popcount((unsigned) (i - 1)) + 2)) / b;
  return (i + 1) * kLfsBlock;
}

// Each picture's share of its folder's metadata, which LittleFS keeps in
// pairs of blocks that split as the folder fills and go as it empties.
// Measured on a Waveshare panel (12/16): 160 pictures of 48 KB took 10
// blocks more than their files, about 256 bytes each.
constexpr size_t kLibMetaShare = 256;

// How long a library picture stays up: a still picture 10 s, a GIF whole
// passes until 10 s are up, and a long GIF one pass, up to a minute (the
// picture card's own cap is 30 s; the library takes longer GIFs).
constexpr uint32_t kLibPageMs = 10 * 1000;
constexpr uint32_t kLibMaxPageMs = 60 * 1000;
inline uint32_t lib_page_ms(uint32_t loop_ms) {
  if (loop_ms == 0)
    return kLibPageMs;
  uint32_t ms = loop_ms;
  while (ms < kLibPageMs)
    ms += loop_ms;
  return ms > kLibMaxPageMs ? kLibMaxPageMs : ms;
}

// What the panel knows right now, for the rules.
struct LibNow {
  bool clock_ok{false};  // the clock is set; the date rule needs it
  uint8_t month{0};      // the local date: 1 to 12
  uint8_t day{0};        // 1 to 31
  bool morning{false};   // game day morning: a favorite plays later today (lib_game_morning)
};

// Game day morning's hours, local: from 6 AM until noon.
constexpr int kLibMorningFrom = 6;
constexpr int kLibMorningUntil = 12;

// A favorite's next game, as the morning rule reads it.
struct LibGame {
  bool pre{false};          // not started yet
  bool tbd{false};          // no start time yet: kickoff is ESPN's midnight Eastern placeholder
  int64_t kickoff{0};       // epoch seconds, 0 when unknown
  uint8_t month{0}, day{0};  // the game's local date
};

// The rule's view of a favorite's game (a GameSnapshot). local(epoch) is the
// panel's local date at that moment, in month and day_of_month (ESPTime).
template<typename Game, typename Local> inline LibGame lib_game(const Game &s, Local local) {
  LibGame g;
  g.pre = s.state == GameState::PRE;
  g.tbd = s.time_tbd;
  g.kickoff = s.kickoff_epoch;
  const auto date = local(s.time_tbd ? tbd_day_epoch(s.kickoff_epoch) : s.kickoff_epoch);
  g.month = date.month;
  g.day = date.day_of_month;
  return g;
}

// Whether the game makes now a game day morning: the panel's clock is set,
// it is from 6 AM to noon, and the game kicks off later the same day. A
// game that is running, over, or past its kickoff and still not started
// (a delay) doesn't count. One with no start time yet counts all its
// morning, while it hasn't started: its kickoff is no real time to wait for.
inline bool lib_game_morning(const LibNow &now, int hour, int64_t now_epoch, const LibGame &g) {
  return now.clock_ok && hour >= kLibMorningFrom && hour < kLibMorningUntil && g.pre &&
         (g.tbd || g.kickoff > now_epoch) && g.month == now.month && g.day == now.day;
}

// The days a month can have: February's 29th is a date an owner may pick,
// and it comes round in a leap year.
inline uint8_t lib_month_days(uint8_t month) {
  static const uint8_t kDays[13] = {0, 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return month >= 1 && month <= 12 ? kDays[month] : 0;
}

// A picture whose date is today: it has every turn that day.
inline bool lib_date_today(const LibItem &it, const LibNow &now) {
  return (it.rules & LIB_DATE) && now.clock_ok && it.month == now.month && it.day == now.day;
}

// A picture that takes the picture card's turns right now.
inline bool lib_in_turns(const LibItem &it, const LibNow &now) {
  return (it.rules & LIB_BETWEEN) || ((it.rules & LIB_MORNING) && now.morning) || lib_date_today(it, now);
}

// Where the picture whose id is `after` is in the list, or -1: 0 is no
// picture, and one since deleted isn't there. The searches for the next
// picture start past it, so -1 starts them from the top.
inline int lib_index_of(const LibItem *items, int n, uint32_t after) {
  for (int i = 0; i < n && after != 0; i++)
    if (items[i].id == after)
      return i;
  return -1;
}

// The index of the next picture to take its turn between games after the
// one whose id is `after`, going round the end, or -1 when none takes
// turns. An `after` the list doesn't hold (0, or a picture since deleted)
// starts from the top. A picture whose date is today comes before every
// other: a birthday GIF has every turn that day, taking turns with any
// other picture dated today, and the rest wait for tomorrow. On a game
// day morning, the pictures with Game day morning on join the turns of the
// ones on Between games.
inline int lib_next_turn(const LibItem *items, int n, uint32_t after, const LibNow &now) {
  const int start = lib_index_of(items, n, after);
  for (int pass = 0; pass < 2; pass++)
    for (int k = 1; k <= n; k++) {
      const int j = (start + k) % n;
      if (pass == 0 ? lib_date_today(items[j], now) : lib_in_turns(items[j], now))
        return j;
    }
  return -1;
}

// The index of the next picture with `rule` on after the one whose id is
// `after`, going round the end, or -1 when none has it. An `after` the list
// doesn't hold (0, or a picture since deleted) starts from the top.
inline int lib_next_with(const LibItem *items, int n, uint32_t after, uint8_t rule) {
  const int start = lib_index_of(items, n, after);
  for (int k = 1; k <= n; k++) {
    const int j = (start + k) % n;
    if (items[j].rules & rule)
      return j;
  }
  return -1;
}

// After your team wins: whether a read is a win of the owner's. ended: the
// read ends the game that was on (ends_game). margin: the followed side's
// points less the other's (celeb_margin). On a neutral board, Live games
// with nobody's side, it is the winner being a favorite that counts
// (winner_fav), as for the win screen under a sport's page. On a board
// with a side, that side's win counts, and so does the other side's when
// it is a favorite too (rival in Favorite teams, winner_fav in Live games).
inline bool lib_win_ours(bool ended, bool neutral, bool rival, int margin, bool winner_fav) {
  if (!ended || margin == 0)
    return false;
  return neutral ? winner_fav : rival || margin > 0 || winner_fav;
}

// One picture for each win, the pictures with the rule on taking the wins
// in turn. A picture waits for the newest win's own show to end (busy),
// and a win that couldn't be followed within kLibWinGiveUpMs is let go: a
// picture long after the final would come from nowhere.
constexpr uint32_t kLibWinAfterMs = 3 * 1000;         // after the read that ended the game, at the soonest
constexpr uint32_t kLibWinGiveUpMs = 10 * 60 * 1000;  // of waiting past that
constexpr uint32_t kLibWinRetryMs = 5 * 1000;         // before a picture that didn't load is tried again
constexpr uint8_t kLibWinQueue = 4;                   // wins waiting at once, as WinTurns holds
struct LibWin {
  // The last finals taken, or passed over because nobody saw them, so each
  // counts once however often its final is read or drawn again.
  uint32_t seen[kLibWinQueue]{};
  uint8_t seen_at{0};
  uint8_t pending{0};            // wins whose picture hasn't come up yet
  uint32_t due[kLibWinQueue]{};  // when each one's picture may come up, the oldest first
  uint32_t last_id{0};           // the picture the last win had
  uint32_t taken_due{0};         // the due time of the win SHOW took, for put_back
  uint32_t hold_ms{0};           // no picture before this, after a put_back
  bool held{false};

  // The owner's team won the game `event_id` (ESPN's number; 0 is no game).
  // show: somebody could see the final; without it the win is only
  // remembered. False for a win already taken, or one with no picture due.
  bool won(uint32_t event_id, uint32_t now_ms, bool show = true, uint32_t after_ms = kLibWinAfterMs) {
    if (event_id == 0)
      return false;
    for (uint32_t e : this->seen)
      if (e == event_id)
        return false;
    this->seen[this->seen_at++ % kLibWinQueue] = event_id;
    if (!show)
      return false;
    if (this->pending < kLibWinQueue)
      this->due[this->pending++] = now_ms + after_ms;
    return true;
  }
  enum class Step : uint8_t { WAIT, SHOW, DROP };
  // What to do this tick. busy: the win's show, a live game or another
  // picture has the screen. SHOW takes the oldest win, once the newest
  // one's own show has had its start. DROP: wins past their limit were let
  // go, each by its own time, also when this tick finds the screen free.
  Step step(uint32_t now_ms, bool busy) {
    bool dropped = false;
    while (this->pending != 0 && (int32_t) (now_ms - this->due[0]) >= (int32_t) kLibWinGiveUpMs) {
      this->shift_();
      dropped = true;
    }
    if (dropped)
      return Step::DROP;
    if (this->pending == 0 || (int32_t) (now_ms - this->due[this->pending - 1]) < 0)
      return Step::WAIT;
    if (this->held && (int32_t) (now_ms - this->hold_ms) < 0)
      return Step::WAIT;
    this->held = false;
    if (busy)
      return Step::WAIT;
    this->taken_due = this->due[0];
    this->shift_();
    return Step::SHOW;
  }
  // The picture SHOW was for didn't start to load: its win waits again, by
  // its own limit, and is tried after retry_ms.
  void put_back(uint32_t now_ms, uint32_t retry_ms = kLibWinRetryMs) {
    if (this->pending < kLibWinQueue) {
      for (int i = this->pending; i > 0; i--)
        this->due[i] = this->due[i - 1];
      this->due[0] = this->taken_due;
      this->pending++;
    }
    this->hold_ms = now_ms + retry_ms;
    this->held = true;
  }
  void clear() {
    this->pending = 0;
    this->held = false;
  }

 protected:
  void shift_() {
    for (int i = 1; i < this->pending; i++)
      this->due[i - 1] = this->due[i];
    // No win left to try again: a hold kept past here would stop a win
    // weeks later, once the clock's wrap makes its time look ahead.
    if (--this->pending == 0)
      this->held = false;
  }
};

// Pin as the idle screen: what the picture card does this tick.
enum class LibPin : uint8_t {
  TURNS,  // nothing pinned: the pictures take their turns
  HOLD,   // one is pinned, and a game, a page, another card or a message that holds the board has the screen
  DOWN,   // the card's picture comes down: for one of those, or it isn't pinned any more
  KEEP,   // it stays up
  WAIT,   // one was asked for a moment ago and none is up: its file didn't load, and the next try waits
  LATER,  // none has loaded in a minute of tries: the turns and the cards go on until the next one
  AGAIN,  // the only one pinned: its time is up, and it stays for another
  SHOW,   // put next_id up
};
struct LibPinIn {
  bool pinned{false};   // a picture has the rule on
  bool on{false};       // Show between games
  bool idle{false};     // between games with no other card up
  bool up{false};       // the picture card's picture went up as the idle screen
  bool shown{false};    // the picture card is up
  uint32_t up_ms{0};    // for how long
  uint32_t page_ms{0};  // its time on screen (lib_page_ms)
  uint32_t next_id{0};  // the next pinned picture after the last one up (lib_next_with)
  uint32_t shown_id{0};
  bool shown_pinned{false};  // the picture that is up has the rule on
  uint32_t asked_ms{0};      // since a pinned picture was last asked for (SHOW)
  uint8_t tries{0};          // asks in a row with no pinned picture up (lib_pin_tries)
};
// Before a pinned picture that didn't load is tried again. Without it a file
// that won't load would be read again four times a second.
constexpr uint32_t kLibPinRetryMs = 10 * 1000;
// After this many tries in a row with no pinned picture up, a minute of
// them, the pinned pictures stop holding the board: the other pictures and the cards get their turns, and
// one is asked for every kLibPinSlowMs. That is longer than the wait between
// turns (kPicEveryMin), which each ask starts again.
constexpr uint8_t kLibPinTries = 6;
constexpr uint32_t kLibPinSlowMs = 5 * 60 * 1000;
// A pinned picture has the picture card for as long as the screen is idle,
// in place of the turns. Several pinned ones take turns, a stint each.
inline LibPin lib_pin_step(const LibPinIn &in) {
  if (!in.pinned || !in.on)
    return !in.up ? LibPin::TURNS : in.shown ? LibPin::DOWN : LibPin::HOLD;
  // A turn's picture still up comes down here too: nothing else takes it
  // down while one is pinned.
  if (!in.idle)
    return in.shown ? LibPin::DOWN : LibPin::HOLD;
  if (in.up && in.shown) {
    if (in.up_ms < in.page_ms)
      return LibPin::KEEP;
    if (in.next_id == in.shown_id)
      return LibPin::AGAIN;
  }
  if (in.tries >= kLibPinTries)
    return in.asked_ms < kLibPinSlowMs ? LibPin::LATER : LibPin::SHOW;
  if (!in.shown && in.asked_ms < kLibPinRetryMs)
    return LibPin::WAIT;
  return LibPin::SHOW;
}
// The pinned picture the next search starts after (lib_next_with) once the
// step is taken: the one asked for, or the one that stays for another stint.
// That one may still be up because the next one's file didn't load, and
// starting after it again gives the other its try.
inline uint32_t lib_pin_last(LibPin step, const LibPinIn &in, uint32_t last_id) {
  return step == LibPin::SHOW ? in.next_id : step == LibPin::AGAIN ? in.shown_id : last_id;
}
// in.tries once the step is taken: none while a pinned picture is up as the
// idle screen or nothing is pinned, and one more with each ask. So with one
// pinned picture up, the others can fail to load for as long as they like:
// it keeps the board. A turn's picture still up doesn't count as one.
inline uint8_t lib_pin_tries(LibPin step, const LibPinIn &in) {
  if (!in.pinned || !in.on)
    return 0;
  const uint8_t was = in.up && in.shown && in.shown_pinned ? 0 : in.tries;
  return step == LibPin::SHOW && was < UINT8_MAX ? was + 1 : was;
}

// A time of day: at its minute (LibItem::tod) the picture comes up once,
// each day. kLibMinutes is the minutes in a day.
constexpr uint16_t kLibMinutes = 24 * 60;

// The index of the first picture after the one whose id is `after` whose
// time of day is `minute`, or -1 past the last of them: two pictures on
// the same minute come up one after the other, in the list's order, and
// the minute's turn ends there. An `after` of 0, or of a picture since
// deleted, starts from the top.
inline int lib_time_next(const LibItem *items, int n, uint32_t after, uint16_t minute) {
  const int start = lib_index_of(items, n, after);
  for (int j = start + 1; j < n; j++)
    if ((items[j].rules & LIB_TIME) && items[j].tod == minute)
      return j;
  return -1;
}

// A minute of the day as a clock reads it, "5:00 PM", for the log.
inline void lib_clock_text(uint16_t minute, char *buf, size_t size) {
  const unsigned h = (minute / 60) % 24;
  snprintf(buf, size, "%u:%02u %s", h % 12 == 0 ? 12 : h % 12, (unsigned) (minute % 60), h < 12 ? "AM" : "PM");
}

// A day's number, one more at each midnight: the days from 1970-01-01 to
// the local date (the proleptic Gregorian count). month 1 to 12.
inline int32_t lib_day_number(int year, unsigned month, unsigned day) {
  year -= month <= 2 ? 1 : 0;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const unsigned yoe = (unsigned) (year - era * 400);
  const unsigned doy = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int32_t) era * 146097 + (int32_t) doe - 719468;
}

// A time of day: which minute's pictures are next. It walks the minutes of
// local time one by one and never passes one that has a picture still to
// come, so a minute that goes by under another picture, or with the board
// busy, is still there when the screen is free. A picture whose minute is
// kLibTimeLate old is let go instead: it waits a day and doesn't come up
// from nowhere. Main loop only; the list it reads is the store's, under
// its lock (MediaStore::try_time_turn).
constexpr int32_t kLibTimeLate = 5;  // minutes a picture has to come up in
// A picture whose file doesn't start to load at its turn (PSRAM short for a
// moment) is tried again kLibTimeRetryMs later, kLibTimeTries times in all:
// a minute, so the minute's next picture still has most of its own wait.
constexpr uint32_t kLibTimeRetryMs = 5 * 1000;
constexpr uint8_t kLibTimeTries = 12;
struct LibTime {
  // The minute being looked at, counted in local time from 1970:
  // lib_day_number() * kLibMinutes + the minute of the day. -1 until the
  // clock is first read.
  int32_t cur{-1};
  int32_t last{-1};   // the clock at the last step, counted the same way
  uint32_t after{0};  // the last of that minute's pictures dealt with, 0 before the first
  // For put_back(): after as it was ahead of the last SHOW, the picture that
  // SHOW gave and the tries it has had, and the hold before its next one.
  uint32_t before{0};
  uint32_t try_id{0};
  uint8_t tries{0};
  bool held{false};
  uint32_t hold_ms{0};

  enum class Do : uint8_t { NONE, WAIT, SHOW, LATE };
  struct Turn {
    Do what;
    int index;        // the picture in items, for all but NONE
    uint16_t minute;  // its minute of the day
  };
  // One step at the minute `now`, with the clock set. free: nothing else
  // has the screen. NONE: no picture is due. WAIT: one is, and the screen
  // isn't free. SHOW: put it up. LATE: its minute is kLibTimeLate old, it
  // was let go; ask again for the next one.
  // It starts at the minute the clock is first read, so nothing from
  // before a start plays. A clock that went back by more than kLibTimeLate
  // starts again from now (an hour that repeats plays twice), and one that
  // jumped ahead by more than twice that passes the gap over (an hour that
  // is skipped doesn't play).
  Turn turn(const LibItem *items, int n, int32_t now, bool free) {
    if (this->last < 0 || this->last - now > kLibTimeLate || now - this->last > 2 * kLibTimeLate) {
      this->cur = now;
      this->after = 0;
      this->try_id = 0;
      this->held = false;
    }
    this->last = now;
    for (; this->cur <= now; this->cur++, this->after = 0, this->try_id = 0) {
      const uint16_t minute = (uint16_t) (this->cur % kLibMinutes);
      const int k = lib_time_next(items, n, this->after, minute);
      if (k < 0)
        continue;  // none on this minute, or none left: on to the next
      if (now - this->cur >= kLibTimeLate) {
        this->after = items[k].id;
        // A put back picture let go takes its hold along: left standing
        // through weeks of a busy screen, with holding() never asked, it
        // would look ahead again once the millisecond clock wraps.
        this->held = false;
        return {Do::LATE, k, minute};
      }
      if (!free)
        return {Do::WAIT, k, minute};
      if (this->try_id != items[k].id) {
        this->try_id = items[k].id;
        this->tries = 0;
      }
      this->before = this->after;
      this->after = items[k].id;
      return {Do::SHOW, k, minute};
    }
    return {Do::NONE, -1, 0};
  }
  // The picture the last SHOW gave didn't start to load. True: it is due
  // again once holding() is over. False: it has had its kLibTimeTries, so it
  // waits a day and the minute's next picture is tried.
  bool put_back(uint32_t now_ms) {
    if (++this->tries >= kLibTimeTries)
      return false;
    this->after = this->before;
    this->held = true;
    this->hold_ms = now_ms + kLibTimeRetryMs;
    return true;
  }
  // Whether a put back picture's next try still waits: the screen isn't
  // free for turn() until then.
  bool holding(uint32_t now_ms) {
    if (this->held && (int32_t) (now_ms - this->hold_ms) >= 0)
      this->held = false;
    return this->held;
  }
};

// A change to a picture, from POST /gameday/library?set=ID: each field
// only when the request carries it.
struct LibChange {
  const char *name{nullptr};
  bool has_rules{false}, has_date{false}, has_tod{false};
  uint16_t tod{0};  // A time of day's minute of the day
  uint8_t rules{0}, month{0}, day{0};
};

// A set's r, m or d: a whole number from 0 to 255 in decimal digits, or
// false (an empty value, a sign, a letter, or past a byte).
inline bool lib_parse_byte(const char *s, uint8_t &out) {
  unsigned v = 0;
  int n = 0;
  for (; s[n] != '\0'; n++) {
    if (s[n] < '0' || s[n] > '9' || n == 3)
      return false;
    v = v * 10 + (unsigned) (s[n] - '0');
  }
  if (n == 0 || v > 255)
    return false;
  out = (uint8_t) v;
  return true;
}

// A set's t: a whole number in up to four decimal digits, or false. The
// minutes a day has are lib_change's to check.
inline bool lib_parse_minute(const char *s, uint16_t &out) {
  unsigned v = 0;
  int n = 0;
  for (; s[n] != '\0'; n++) {
    if (s[n] < '0' || s[n] > '9' || n == 4)
      return false;
    v = v * 10 + (unsigned) (s[n] - '0');
  }
  if (n == 0)
    return false;
  out = (uint16_t) v;
  return true;
}

// The change on it, or false with the reason for the owner and it as it
// was. A rule this build doesn't play is refused, and On a date needs a
// date that is one.
inline bool lib_change(LibItem &it, const LibChange &c, const char **why) {
  LibItem was = it;
  if (c.has_rules) {
    if ((c.rules & ~kLibRulesPlayed) != 0) {
      *why = "This panel's firmware doesn't play that rule. Update the panel first.";
      return false;
    }
    it.rules = c.rules;
  }
  if (c.has_date) {
    if (c.day < 1 || c.day > lib_month_days(c.month)) {
      it = was;
      *why = "That date isn't one. Pick a month and a day in it.";
      return false;
    }
    it.month = c.month;
    it.day = c.day;
  }
  if (c.has_tod) {
    if (c.tod >= kLibMinutes) {
      it = was;
      *why = "That time isn't one. Pick an hour and a minute.";
      return false;
    }
    it.tod = c.tod;
  }
  if ((it.rules & LIB_DATE) && it.day == 0) {
    it = was;
    *why = "Pick a date for On a date.";
    return false;
  }
  if (c.name != nullptr)
    lib_set_name(it, c.name);
  return true;
}

// The list's opening (GET /gameday/library), up to "items":[ . The keys are
// the API the apps read: tests/fixtures/api/library.json lists them.
inline int lib_head_json(char *buf, size_t size, bool present, size_t used, size_t total, int w, int h) {
  return snprintf(buf, size,
                  "{\"present\":%s,\"used\":%u,\"total\":%u,\"max\":%u,\"w\":%d,\"h\":%d,\"frames\":%u,"
                  "\"rules\":%u,\"items\":[",
                  present ? "true" : "false", (unsigned) used, (unsigned) total, (unsigned) kLibMaxBytes, w, h,
                  (unsigned) kLibMaxFrames, (unsigned) kLibRulesPlayed);
}

// One picture in the list, after a comma unless it is the first. kind is
// its kind's name (pic_kind_name). The name needs no escaping
// (lib_set_name).
inline int lib_item_json(char *buf, size_t size, const LibItem &it, const char *kind, bool first) {
  return snprintf(buf, size,
                  "%s{\"id\":%u,\"n\":\"%s\",\"k\":\"%s\",\"w\":%u,\"h\":%u,\"f\":%u,\"b\":%u,\"ms\":%u,\"r\":%u,"
                  "\"m\":%u,\"d\":%u,\"t\":%u}",
                  first ? "" : ",", (unsigned) it.id, it.name, kind, it.w, it.h, it.frames, (unsigned) it.bytes,
                  (unsigned) it.loop_ms, it.rules, it.month, it.day, it.tod);
}

}  // namespace espn
