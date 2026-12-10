// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The UFC page's bout board (firmware/pages/ufc.yaml): one bout, drawn into
// the page's canvas at the panel's width, text and all, in the panel's
// Spleen fonts (pixel_font.h).
//
// 128x64, two panels: the surnames on top in their corners' colours, the
// state of the bout (R3, WALKOUTS, FINAL R4) and the round clock in the
// middle with a pip per scheduled round under it, the records at the sides,
// and at the bottom where the bout sits on the card and its weight class,
// gold for a title fight.
// 64x64, one panel: the weight class on top (gold, TITLE FIGHT, for a title
// fight), a row per fighter with name and record, the state, the pips and
// the clock.
//
// Between bouts the board is the next one's (ufc_next_wide, ufc_next_narrow):
// UP NEXT and where it sits on the card, the names, the records, WALKOUTS or
// how far through the card it is, and the last result on the bottom line.
//
// The sides of the two-panel board hold the records for now; the fighters'
// pictures go there once the page fetches them.
//
// Pure, with no ESPHome includes, so the host tests draw frames.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "pixel_font.h"
#include "ufc.h"
#include "ufc_result.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// ---- Pixels and words ------------------------------------------------------

// A w x h RGB565 buffer, `stride` pixels a row (0 means w). Writes outside
// it are dropped.
struct UfcCanvas {
  uint16_t *px{nullptr};
  int w{0}, h{0}, stride{0};
  void put(int x, int y, uint32_t rgb) {
    if (px == nullptr || x < 0 || y < 0 || x >= w || y >= h)
      return;
    px[y * (stride ? stride : w) + x] =
        (uint16_t) (((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
  }
};

enum class UfcFont : uint8_t { F8, F12, F16 };

// The corners' colours, as the golf page's red and blue; the rest as its
// whites and greys.
constexpr uint32_t kUfcRed = 0xFF2828, kUfcBlue = 0x468CFF, kUfcWhite = 0xE1E1E1, kUfcSoft = 0xB4B4B4,
                   kUfcGrey = 0x8C8C8C, kUfcDim = 0x5A5A5A, kUfcOff = 0x323232, kUfcGold = 0xFFB000, kUfcYellow = 0xFFDC00;

inline int ufc_cell_w(UfcFont f) { return f == UfcFont::F8 ? 5 : f == UfcFont::F12 ? 6 : 8; }
inline int ufc_text_w(const char *s, UfcFont f) { return (int) strlen(s) * ufc_cell_w(f); }

inline void ufc_glyph(UfcCanvas &c, int x, int y, char ch, uint32_t rgb, UfcFont f) {
  if (ch < kPixelFontFirst || ch > kPixelFontLast)
    ch = '?';
  const int i = ch - kPixelFontFirst;
  const uint8_t *rows = f == UfcFont::F8 ? kSpleen5x8[i] : f == UfcFont::F12 ? kSpleen6x12[i] : kSpleen8x16[i];
  const int h = f == UfcFont::F8 ? 8 : f == UfcFont::F12 ? 12 : 16;
  for (int r = 0; r < h; r++)
    for (int k = 0; k < 8; k++)
      if (rows[r] & (0x80 >> k))
        c.put(x + k, y + r, rgb);
}

// A line of text with its top left at (x, y)
inline void ufc_text(UfcCanvas &c, int x, int y, const char *s, uint32_t rgb, UfcFont f) {
  for (; *s != '\0'; s++, x += ufc_cell_w(f))
    ufc_glyph(c, x, y, *s, rgb, f);
}
// ... centred on cx
inline void ufc_text_c(UfcCanvas &c, int cx, int y, const char *s, uint32_t rgb, UfcFont f) {
  ufc_text(c, cx - ufc_text_w(s, f) / 2, y, s, rgb, f);
}
// ... ending at `right`
inline void ufc_text_r(UfcCanvas &c, int right, int y, const char *s, uint32_t rgb, UfcFont f) {
  ufc_text(c, right - ufc_text_w(s, f), y, s, rgb, f);
}

inline void ufc_fill(UfcCanvas &c, int x0, int y0, int x1, int y1, uint32_t rgb) {
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      c.put(x, y, rgb);
}

// ---- What a frame says -----------------------------------------------------

// A name in at most `max` letters: whole, else its last word ("MACHADO
// GARRY" is GARRY), else cut.
inline void ufc_fit(char *out, size_t n, const char *name, size_t max) {
  const char *src = name;
  if (strlen(src) > max) {
    const char *sp = strrchr(src, ' ');
    if (sp != nullptr && sp[1] != '\0')
      src = sp + 1;
  }
  size_t k = strlen(src);
  if (k > max)
    k = max;
  if (k + 1 > n)
    k = n - 1;
  memcpy(out, src, k);
  out[k] = '\0';
}

// The weight class in at most `max` letters, with TITLE for a title fight:
// ESPN's "W " is WOMEN'S where it fits, and "WEIGHT" comes off the end
// where it doesn't ("LIGHT HEAVY"). A title fight keeps its whole weight
// class or says TITLE FIGHT.
inline void ufc_weight_text(char *out, size_t n, const char *weight, bool title, size_t max) {
  const char *tail = title ? " TITLE" : "";
  const bool women = strncmp(weight, "W ", 2) == 0;
  char base[kUfcWeightMax];
  snprintf(base, sizeof(base), "%s", women ? weight + 2 : weight);
  char tries[3][48];
  snprintf(tries[0], sizeof(tries[0]), "%s%s%s", women ? "WOMEN'S " : "", base, tail);
  snprintf(tries[1], sizeof(tries[1]), "%s%s%s", women ? "W " : "", base, tail);
  const size_t bl = strlen(base);
  if (bl > 6 && strcmp(base + bl - 6, "WEIGHT") == 0) {
    base[bl - 6] = '\0';
    while (bl > 6 && base[0] != '\0' && base[strlen(base) - 1] == ' ')
      base[strlen(base) - 1] = '\0';
  }
  snprintf(tries[2], sizeof(tries[2]), "%s%s%s", women ? "W " : "", base, tail);
  for (int i = 0; i < (title ? 2 : 3); i++)
    if (strlen(tries[i]) <= max) {
      snprintf(out, n, "%s", tries[i]);
      return;
    }
  if (title) {
    snprintf(out, n, "%s", strlen("TITLE FIGHT") <= max ? "TITLE FIGHT" : "TITLE");
    return;
  }
  ufc_fit(out, n, tries[2], max);
}

// Where the bout sits on the card: MAIN EVENT, CO-MAIN EVENT, else its card
// part. The main event is the last bout when its document hasn't been read.
inline const char *ufc_place_text(const UfcCard &c, int bout, const UfcBoutInfo *info) {
  if (info != nullptr && info->match == 1)
    return "MAIN EVENT";
  if (info != nullptr && info->match == 2)
    return "CO-MAIN EVENT";
  if (info == nullptr && bout == ufc_main(c))
    return "MAIN EVENT";
  return info != nullptr ? info->segment : "";
}

inline void ufc_clock_text(char *out, size_t n, uint16_t secs) {
  snprintf(out, n, "%u:%02u", (unsigned) (secs / 60), (unsigned) (secs % 60));
}

// What the page draws, from the component (GamedayComponent::ufc_draw)
struct UfcPageIn {
  const UfcCard *card{nullptr};
  int bout{-1};                         // the bout on the board, -1 for a message
  const UfcBoutInfo *info{nullptr};     // its document, when read
  const UfcResult *result{nullptr};     // how it ended, when read
  uint16_t clock_s{0};                  // the round clock now (ufc_clock_left)
  const char *when{nullptr};            // before the card: "SAT 7:00 PM", when its part starts
  // With no bout: a title and a line under it
  const char *msg_title{nullptr};
  const char *msg_sub{nullptr};
};

// The line over the clock: R3, WALKOUTS, KO R4 (FINAL R4 until its result
// is read), UP NEXT, or before the card its start.
inline void ufc_state_text(char *out, size_t n, const UfcBout &b, const UfcCard &c, const char *when,
                           const UfcResult *result = nullptr) {
  switch (b.state) {
    case UfcState::LIVE:
      snprintf(out, n, "R%u", (unsigned) b.round);
      return;
    case UfcState::BREAK:
      snprintf(out, n, "END R%u", (unsigned) b.round);
      return;
    case UfcState::END:
      snprintf(out, n, "FIGHT OVER");
      return;
    case UfcState::FINAL: {
      const UfcMethod m = result != nullptr ? result->method : UfcMethod::NONE;
      const char *word = m == UfcMethod::NO_CONTEST ? "NC" : ufc_method_word(m);
      if (word[0] == '\0')
        word = "FINAL";
      if (b.round > 0)
        snprintf(out, n, "%s R%u", word, (unsigned) b.round);
      else
        snprintf(out, n, "%s", word);
      return;
    }
    case UfcState::CANCELED:
      snprintf(out, n, "CANCELED");
      return;
    case UfcState::WALKOUT:
      snprintf(out, n, "WALKOUTS");
      return;
    case UfcState::INTRO:
      snprintf(out, n, "INTROS");
      return;
    default:
      break;
  }
  if (ufc_underway(c) || when == nullptr || when[0] == '\0')
    snprintf(out, n, "UP NEXT");
  else
    snprintf(out, n, "%s", when);
}

// The big line: the round clock (`clock_s`, counted down since the read),
// where the round stopped, when the bout ended, or VS before it
inline void ufc_big_text(char *out, size_t n, const UfcBout &b, uint16_t clock_s) {
  if (b.state == UfcState::FINAL && b.clock_s == 0)
    out[0] = '\0';  // ESPN hasn't put the finish time in yet ("-")
  else if (ufc_on(b.state) || b.state == UfcState::FINAL)
    ufc_clock_text(out, n, b.state == UfcState::LIVE ? clock_s : b.clock_s);
  else if (b.state == UfcState::CANCELED)
    out[0] = '\0';
  else
    snprintf(out, n, "VS");
}

namespace detail {

// A pip per scheduled round, centred on cx: done white, the one on gold,
// the rest dark.
inline void ufc_pips(UfcCanvas &c, int cx, int y, const UfcBout &b) {
  const int n = b.rounds, w = n * 3 + (n - 1) * 2;
  for (int r = 1; r <= n; r++) {
    uint32_t rgb = kUfcOff;
    if (b.state == UfcState::LIVE)
      rgb = r < b.round ? kUfcWhite : r == b.round ? kUfcGold : kUfcOff;
    else if (b.state == UfcState::BREAK || b.state == UfcState::END || b.state == UfcState::FINAL)
      rgb = r <= b.round ? kUfcWhite : kUfcOff;
    const int x = cx - w / 2 + (r - 1) * 5;
    ufc_fill(c, x, y, x + 2, y + 2, rgb);
  }
}

// A corner's name colour: dim for the loser once the winner is known
inline uint32_t ufc_corner_rgb(const UfcBout &b, const UfcFighter &f, uint32_t own) {
  const bool decided = b.red.winner || b.blue.winner;
  return b.state == UfcState::FINAL && decided && !f.winner ? kUfcDim : own;
}

inline const char *ufc_name_or_tba(const UfcFighter &f) { return f.name[0] != '\0' ? f.name : "TBA"; }

// The title, and under it the line wrapped on words. Up to three lines sit
// under the title where it always is; a fourth ("No fight data right now,
// trying again" at 12 letters a line on one panel) lifts the title and the
// lines together so the last line still ends inside the panel.
inline void ufc_message(UfcCanvas &c, const UfcPageIn &in) {
  const int w = c.w;
  constexpr int kMaxLines = 5;
  const char *at[kMaxLines];
  size_t len[kMaxLines];
  int n = 0;
  const char *s = in.msg_sub != nullptr ? in.msg_sub : "";
  const size_t max = (size_t) (w / 5);
  while (n < kMaxLines) {
    while (*s == ' ')
      s++;
    if (*s == '\0')
      break;
    size_t rest = strlen(s), cut = rest;
    if (rest > max) {
      cut = max;
      while (cut > 0 && s[cut] != ' ')
        cut--;
      if (cut == 0)
        cut = max;
    }
    at[n] = s;
    len[n++] = cut;
    s += cut;
  }
  // The title's top: 14, or higher by what the last line would hang over
  // the bottom row (each line 8 rows, 9 apart, the first 22 under the title)
  int top = 14;
  const int over = top + 22 + (n > 0 ? (n - 1) * 9 + 8 : 0) - c.h;
  if (over > 0)
    top = over > top ? 0 : top - over;
  ufc_text_c(c, w / 2, top, in.msg_title != nullptr ? in.msg_title : "UFC", kUfcGold, UfcFont::F16);
  for (int i = 0; i < n; i++) {
    const int y = top + 22 + i * 9;
    if (y + 8 > c.h)
      break;
    char line[32];
    const size_t k = len[i] < sizeof(line) ? len[i] : sizeof(line) - 1;
    memcpy(line, at[i], k);
    line[k] = '\0';
    ufc_text_c(c, w / 2, y, line, kUfcSoft, UfcFont::F8);
  }
}

inline void ufc_board_wide(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  char name[16], text[48], big[12];
  // The surnames, each centred over its half
  ufc_fit(name, sizeof(name), ufc_name_or_tba(b.red), 12);
  ufc_text_c(c, 32, 1, name, ufc_corner_rgb(b, b.red, kUfcRed), UfcFont::F8);
  ufc_fit(name, sizeof(name), ufc_name_or_tba(b.blue), 12);
  ufc_text_c(c, 96, 1, name, ufc_corner_rgb(b, b.blue, kUfcBlue), UfcFont::F8);
  // The state and the clock
  ufc_state_text(text, sizeof(text), b, *in.card, in.when, in.result);
  ufc_text_c(c, 64, 10, text, kUfcWhite, UfcFont::F12);
  ufc_big_text(big, sizeof(big), b, in.clock_s);
  ufc_text_c(c, 64, 22, big, b.state == UfcState::LIVE ? kUfcWhite : kUfcGrey, UfcFont::F16);
  ufc_pips(c, 64, 40, b);
  // The records at the sides
  ufc_fit(name, sizeof(name), b.red.record, 7);
  ufc_text_c(c, 22, 24, name, kUfcSoft, UfcFont::F12);
  ufc_fit(name, sizeof(name), b.blue.record, 7);
  ufc_text_c(c, 106, 24, name, kUfcSoft, UfcFont::F12);
  // Where it sits on the card, and the weight class
  ufc_text_c(c, 64, 47, ufc_place_text(*in.card, in.bout, in.info), kUfcGrey, UfcFont::F8);
  const bool title = in.info != nullptr && in.info->title;
  ufc_weight_text(text, sizeof(text), b.weight, title, 25);
  ufc_text_c(c, 64, 56, text, title ? kUfcGold : kUfcDim, UfcFont::F8);
}

// A row per fighter: the name in the corner's colour, the record at the right
inline void ufc_corner_rows(UfcCanvas &c, const UfcBout &b, int top) {
  char name[16];
  const UfcFighter *corner[2] = {&b.red, &b.blue};
  for (int i = 0; i < 2; i++) {
    const UfcFighter &f = *corner[i];
    const int y = top + i * 9;
    ufc_fit(name, sizeof(name), f.record, 7);
    ufc_text_r(c, 64, y, name, kUfcSoft, UfcFont::F8);
    const int room = (64 - ufc_text_w(name, UfcFont::F8) - (name[0] != '\0' ? 3 : 0)) / 5;
    char who[16];
    ufc_fit(who, sizeof(who), ufc_name_or_tba(f), room > 0 ? (size_t) room : 1);
    ufc_text(c, 0, y, who, ufc_corner_rgb(b, f, i == 0 ? kUfcRed : kUfcBlue), UfcFont::F8);
  }
}

inline void ufc_board_narrow(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  char text[48], big[12];
  const bool title = in.info != nullptr && in.info->title;
  ufc_weight_text(text, sizeof(text), b.weight, title, 12);
  ufc_text_c(c, 32, 0, text, title ? kUfcGold : kUfcGrey, UfcFont::F8);
  ufc_corner_rows(c, b, 9);
  ufc_state_text(text, sizeof(text), b, *in.card, in.when, in.result);
  // A start time ("SAT 10:00 PM") is wider than the panel in the middle font
  if (ufc_text_w(text, UfcFont::F12) <= 64)
    ufc_text_c(c, 32, 27, text, kUfcWhite, UfcFont::F12);
  else
    ufc_text_c(c, 32, 29, text, kUfcWhite, UfcFont::F8);
  ufc_pips(c, 32, 41, b);
  ufc_big_text(big, sizeof(big), b, in.clock_s);
  ufc_text_c(c, 32, 46, big, b.state == UfcState::LIVE ? kUfcWhite : kUfcGrey, UfcFont::F16);
}

// Under the names: what its fighters are doing (yellow), or before that how
// far through the card the bout is
inline uint32_t ufc_next_text(char *out, size_t n, const UfcCard &c, int at) {
  const UfcState s = c.bout[at].state;
  if (s == UfcState::WALKOUT || s == UfcState::INTRO) {
    ufc_state_text(out, n, c.bout[at], c, nullptr);
    return kUfcYellow;
  }
  unsigned nth, of;
  ufc_count(c, at, &nth, &of);
  snprintf(out, n, "BOUT %u/%u", nth, of);
  return kUfcSoft;
}

// The latest result before bout `at`, the winner and the round: "GARRY R4",
// the name in at most `max` letters. Empty with no result yet, or one with no
// winner (ESPN names the winner a read after the bout is final).
inline void ufc_last_text(char *out, size_t n, const UfcCard &c, int at, size_t max) {
  out[0] = '\0';
  const int l = ufc_last_final(c, at);
  if (l < 0 || (!c.bout[l].red.winner && !c.bout[l].blue.winner))
    return;
  const UfcBout &b = c.bout[l];
  char who[16];
  ufc_fit(who, sizeof(who), ufc_name_or_tba(b.red.winner ? b.red : b.blue), max);
  if (b.round > 0)
    snprintf(out, n, "%s R%u", who, (unsigned) b.round);
  else
    snprintf(out, n, "%s", who);
}

inline const char *ufc_next_place(const UfcPageIn &in) {
  return in.info != nullptr && in.info->title ? "TITLE FIGHT" : ufc_place_text(*in.card, in.bout, in.info);
}

inline void ufc_next_wide(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  char name[16], text[48], last[32];
  const char *place = ufc_next_place(in);
  snprintf(text, sizeof(text), "UP NEXT%s%s", place[0] != '\0' ? ": " : "", place);
  ufc_text_c(c, 64, 0, text, kUfcGold, UfcFont::F8);
  ufc_fit(name, sizeof(name), ufc_name_or_tba(b.red), 12);
  ufc_text_c(c, 64, 11, name, kUfcRed, UfcFont::F12);
  ufc_text_c(c, 64, 22, "vs", kUfcGrey, UfcFont::F8);
  ufc_fit(name, sizeof(name), ufc_name_or_tba(b.blue), 12);
  ufc_text_c(c, 64, 30, name, kUfcBlue, UfcFont::F12);
  // The records at the sides, below the names, with the state between them
  ufc_fit(name, sizeof(name), b.red.record, 7);
  ufc_text(c, 1, 46, name, kUfcSoft, UfcFont::F8);
  ufc_fit(name, sizeof(name), b.blue.record, 7);
  ufc_text_r(c, 128, 46, name, kUfcSoft, UfcFont::F8);
  const uint32_t rgb = ufc_next_text(text, sizeof(text), *in.card, in.bout);
  ufc_text_c(c, 64, 46, text, rgb, UfcFont::F8);
  ufc_last_text(last, sizeof(last), *in.card, in.bout, 12);
  if (last[0] != '\0')
    snprintf(text, sizeof(text), "LAST: %s", last);
  else
    ufc_weight_text(text, sizeof(text), b.weight, false, 25);
  ufc_text_c(c, 64, 56, text, kUfcGrey, UfcFont::F8);
}

inline void ufc_next_narrow(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  char text[48];
  ufc_text_c(c, 32, 0, "UP NEXT", kUfcGold, UfcFont::F8);
  ufc_text_c(c, 32, 9, ufc_next_place(in), in.info != nullptr && in.info->title ? kUfcGold : kUfcGrey, UfcFont::F8);
  ufc_corner_rows(c, b, 19);
  const uint32_t rgb = ufc_next_text(text, sizeof(text), *in.card, in.bout);
  ufc_text_c(c, 32, 38, text, rgb, UfcFont::F8);
  ufc_last_text(text, sizeof(text), *in.card, in.bout, 9);
  if (text[0] != '\0')
    ufc_text_c(c, 32, 48, "LAST", kUfcDim, UfcFont::F8);
  else
    ufc_weight_text(text, sizeof(text), b.weight, false, 12);
  ufc_text_c(c, 32, 56, text, kUfcGrey, UfcFont::F8);
}

}  // namespace detail

// One frame: the bout on the board, or the message when there is none. The
// canvas's width picks the layout: 128 two panels, 64 one.
inline void ufc_draw(UfcCanvas &c, const UfcPageIn &in) {
  ufc_fill(c, 0, 0, c.w - 1, c.h - 1, 0x000000);
  if (in.card == nullptr || in.bout < 0 || in.bout >= in.card->n) {
    detail::ufc_message(c, in);
    return;
  }
  const UfcBout &b = in.card->bout[in.bout];
  if (ufc_between(*in.card, b)) {
    if (c.w >= 128)
      detail::ufc_next_wide(c, in, b);
    else
      detail::ufc_next_narrow(c, in, b);
    return;
  }
  if (c.w >= 128)
    detail::ufc_board_wide(c, in, b);
  else
    detail::ufc_board_narrow(c, in, b);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
