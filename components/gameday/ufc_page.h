// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The UFC page's bout board (firmware/pages/ufc.yaml): one bout, drawn into
// the page's canvas at the panel's width, text and all, in the panel's
// Spleen fonts (pixel_font.h).
//
// Faces, the board for two fighters with pictures:
// 128x64, two panels: the surnames on top in their corners' colours, the
// faces at the sides with the records under them, the state of the bout (R3,
// END R2, FINAL R4) and the round clock in the middle with a pip per
// scheduled round under it, and at the bottom where the bout sits on the card
// and its weight class, gold for a title fight.
// 64x64, one panel: the faces in the top corners with the round and its pips
// between them, a name a line, the clock and the weight class.
//
// Flags and rows, when ESPN has no picture of one of them: a row per fighter
// with the corner's colour, the country's flag and the name, then the state,
// the clock, the pips and the weight class.
//
// Between bouts the board is the next one's (ufc_next_wide, ufc_next_faces,
// ufc_next_narrow): UP NEXT and where it sits on the card, the faces, the
// names, the records, WALKOUTS or how far through the card it is, and the
// last result on the bottom line. One panel with faces leaves out the
// records, the place on the card and the last result; without faces it has
// them.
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

// The 8x16 font at twice its size, centred on cx
inline void ufc_text_big(UfcCanvas &c, int cx, int y, const char *s, uint32_t rgb) {
  int x = cx - (int) strlen(s) * 8;
  for (; *s != '\0'; s++, x += 16) {
    if (*s < kPixelFontFirst || *s > kPixelFontLast)
      continue;
    const uint8_t *rows = kSpleen8x16[*s - kPixelFontFirst];
    for (int r = 0; r < 32; r++)
      for (int k = 0; k < 16; k++)
        if (rows[r / 2] & (0x80 >> (k / 2)))
          c.put(x + k, y + r, rgb);
  }
}

// A picture as the logo cache decodes it: w x h RGB565, low byte first, then
// an alpha byte a pixel. px is null for one that isn't here.
struct UfcPic {
  const uint8_t *px{nullptr};
  int w{0}, h{0};
};

// The side x side square from the top middle of a picture, at (x, y), as it
// is or mirrored. LEDs have no half-transparent edge, so a pixel is drawn
// whole when its alpha is over `cut`, or not at all.
inline void ufc_pic(UfcCanvas &c, int x, int y, const UfcPic &p, int side, bool mirror,
                    int cut = 110) {
  if (p.px == nullptr)
    return;
  const int x0 = (p.w - side) / 2;
  for (int r = 0; r < side && r < p.h; r++)
    for (int k = 0; k < side; k++) {
      const int sx = x0 + (mirror ? side - 1 - k : k);
      if (sx < 0 || sx >= p.w)
        continue;
      const size_t i = (size_t) r * p.w + sx;
      if (p.px[(size_t) p.w * p.h * 2 + i] <= cut)
        continue;
      const uint32_t v = p.px[i * 2] | ((uint32_t) p.px[i * 2 + 1] << 8);
      c.put(x + k, y + r, (v & 0xF800) << 8 | (v & 0x07E0) << 5 | (v & 0x001F) << 3);
    }
}

inline void ufc_fill(UfcCanvas &c, int x0, int y0, int x1, int y1, uint32_t rgb) {
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      c.put(x, y, rgb);
}

// ---- What a frame says -----------------------------------------------------

// A name in at most `max` letters: whole, else without its JR. or III, else
// its last word ("MACHADO GARRY" is GARRY), else cut.
inline void ufc_fit(char *out, size_t n, const char *name, size_t max) {
  const char *src = name;
  size_t k = strlen(src);
  if (k > max) {
    const size_t at = detail::ufc_last_word(src, k);
    if (at > 0 && detail::ufc_suffix(src + at))
      k = at - 1;
  }
  if (k > max) {
    const size_t at = detail::ufc_last_word(src, k);
    if (at < k) {
      src += at;
      k -= at;
    }
  }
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
  const UfcResult *last{nullptr};       // the last result read, whatever its bout: for Up next's LAST
  uint16_t clock_s{0};                  // the round clock now (ufc_clock_left)
  const char *when{nullptr};            // before its part of the card starts: "SAT 7:00 PM"
  const char *cue{nullptr};             // in place of the weight class for a moment: "SUB ATTEMPT"
  // The look: faces, or flags and rows. The red corner's picture then the
  // blue's, faces or flags; a spot stays dark until its picture is here.
  bool faces{true};
  UfcPic pic[2];
  // With no bout: a title and a line under it
  const char *msg_title{nullptr};
  const char *msg_sub{nullptr};
};

// The line over the clock: R3, WALKOUTS, KO R4 (FINAL R4 until its result
// is read), UP NEXT, or for a bout further off its start (`when`), then the
// bouts before it: IN 3 BOUTS.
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
  const unsigned ahead = ufc_ahead(c, ufc_find(c, b.id));
  if (when != nullptr && when[0] != '\0' && (ahead != 0 || !ufc_underway(c)))
    snprintf(out, n, "%s", when);
  else if (ahead != 0)
    snprintf(out, n, "IN %u BOUT%s", ahead, ahead == 1 ? "" : "S");
  else
    snprintf(out, n, "UP NEXT");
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

// A pip per scheduled round, `size` square with `gap` between, centred on cx:
// done white, the one on gold, the rest dark.
inline void ufc_pips(UfcCanvas &c, int cx, int y, const UfcBout &b, int size = 3, int gap = 2) {
  const int n = b.rounds, w = n * (size + gap) - gap;
  for (int r = 1; r <= n; r++) {
    uint32_t rgb = kUfcOff;
    if (b.state == UfcState::LIVE)
      rgb = r < b.round ? kUfcWhite : r == b.round ? kUfcGold : kUfcOff;
    else if (b.state == UfcState::BREAK || b.state == UfcState::END || b.state == UfcState::FINAL)
      rgb = r <= b.round ? kUfcWhite : kUfcOff;
    const int x = cx - w / 2 + (r - 1) * (size + gap);
    ufc_fill(c, x, y, x + size - 1, y + size - 1, rgb);
  }
}

// The bout's winner, by the result read when it is this bout's (`r`, null
// for none): none for a draw or a no contest, whose scoreboard can still
// name the winner it had before the result was corrected
inline const UfcFighter *ufc_won(const UfcBout &b, const UfcResult *r) {
  return ufc_winner(b, r != nullptr && r->bout == b.id ? r->method : UfcMethod::NONE);
}

// A corner's name colour: dim for the loser once the winner is known
inline uint32_t ufc_corner_rgb(const UfcBout &b, const UfcFighter &f, uint32_t own, const UfcResult *r = nullptr) {
  const UfcFighter *w = ufc_won(b, r);
  return b.state == UfcState::FINAL && w != nullptr && w != &f ? kUfcDim : own;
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

// The state in the 6x12 font, or the 5x8 where that is wider than `room`
inline void ufc_state_c(UfcCanvas &c, int cx, int y, const char *s, int room) {
  if (ufc_text_w(s, UfcFont::F12) <= room)
    ufc_text_c(c, cx, y, s, kUfcWhite, UfcFont::F12);
  else
    ufc_text_c(c, cx, y + 2, s, kUfcWhite, UfcFont::F8);
}

// The weight class on the bottom line, gold for a title fight, or the cue in white
inline void ufc_weight_line(UfcCanvas &c, int cx, const UfcPageIn &in, const UfcBout &b, size_t max) {
  if (in.cue != nullptr) {
    ufc_text_c(c, cx, 56, in.cue, kUfcWhite, UfcFont::F8);
    return;
  }
  char text[48];
  const bool title = in.info != nullptr && in.info->title;
  ufc_weight_text(text, sizeof(text), b.weight, title, max);
  ufc_text_c(c, cx, 56, text, title ? kUfcGold : kUfcDim, UfcFont::F8);
}

// The big line is a time (ufc_big_text), not VS or nothing
inline bool ufc_has_clock(const UfcBout &b) {
  return ufc_on(b.state) || (b.state == UfcState::FINAL && b.clock_s != 0);
}

inline void ufc_faces_wide(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  constexpr int kFace = 28;
  char text[48], big[12];
  const UfcFighter *corner[2] = {&b.red, &b.blue};
  for (int i = 0; i < 2; i++) {
    // The surname centred over its half, the face at the side and the record
    // under it, kept on the panel when it is wider than the face
    const UfcFighter &f = *corner[i];
    ufc_fit(text, sizeof(text), ufc_name_or_tba(f), 12);
    ufc_text_c(c, 32 + i * 64, 0, text, ufc_corner_rgb(b, f, i == 0 ? kUfcRed : kUfcBlue, in.result), UfcFont::F8);
    ufc_pic(c, i == 0 ? 1 : 127 - kFace, 9, in.pic[i], kFace, i == 1);
    ufc_fit(text, sizeof(text), f.record, 7);
    const int w = ufc_text_w(text, UfcFont::F8), x = w < 30 ? 15 - w / 2 : 0;
    ufc_text(c, i == 0 ? x : 128 - x - w, 38, text, kUfcSoft, UfcFont::F8);
  }
  ufc_state_text(text, sizeof(text), b, *in.card, in.when, in.result);
  ufc_state_c(c, 64, 10, text, 126 - 2 * kFace);
  ufc_big_text(big, sizeof(big), b, in.clock_s);
  ufc_text_c(c, 64, 22, big, b.state == UfcState::LIVE ? kUfcWhite : kUfcGrey, UfcFont::F16);
  ufc_pips(c, 64, 40, b);
  ufc_text_c(c, 64, 47, ufc_place_text(*in.card, in.bout, in.info), kUfcGrey, UfcFont::F8);
  ufc_weight_line(c, 64, in, b, 25);
}

inline void ufc_faces_narrow(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  constexpr int kFace = 22;
  char text[48], big[12];
  ufc_pic(c, 0, 0, in.pic[0], kFace, false);
  ufc_pic(c, 64 - kFace, 0, in.pic[1], kFace, true);
  ufc_fit(text, sizeof(text), ufc_name_or_tba(b.red), 12);
  ufc_text(c, 0, 22, text, ufc_corner_rgb(b, b.red, kUfcRed, in.result), UfcFont::F8);
  ufc_fit(text, sizeof(text), ufc_name_or_tba(b.blue), 12);
  ufc_text_r(c, 64, 30, text, ufc_corner_rgb(b, b.blue, kUfcBlue, in.result), UfcFont::F8);
  // Between the faces: the round on, or VS before the bout, over the pips. A
  // longer state (FINAL R4, a start time) goes under the names.
  ufc_state_text(text, sizeof(text), b, *in.card, in.when, in.result);
  ufc_big_text(big, sizeof(big), b, in.clock_s);
  if (b.state == UfcState::LIVE) {
    ufc_text_c(c, 32, 2, text, kUfcWhite, UfcFont::F8);
    ufc_text_c(c, 32, 39, big, kUfcWhite, UfcFont::F16);
  } else if (ufc_has_clock(b)) {
    ufc_text_c(c, 32, 39, text, kUfcWhite, UfcFont::F8);
    ufc_text_c(c, 32, 47, big, kUfcGrey, UfcFont::F8);
  } else {
    ufc_text_c(c, 32, 2, big, kUfcGrey, UfcFont::F8);
    ufc_state_c(c, 32, 41, text, 64);
  }
  ufc_pips(c, 32, 12, b, 2, 1);
  ufc_weight_line(c, 32, in, b, 12);
}

inline void ufc_rows(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  const bool wide = c.w >= 128;
  char text[48], big[12];
  const UfcFighter *corner[2] = {&b.red, &b.blue};
  for (int i = 0; i < 2; i++) {
    const UfcFighter &f = *corner[i];
    const int y = 1 + i * 15;
    ufc_fill(c, 0, y, 1, y + 12, i == 0 ? kUfcRed : kUfcBlue);
    ufc_pic(c, 2, y - 1, in.pic[i], 14, false, 200);  // the flag itself lands on x 4 to 15
    ufc_fit(text, sizeof(text), ufc_name_or_tba(f), wide ? 12 : 9);
    ufc_text(c, 18, wide ? y + 1 : y + 3, text, ufc_corner_rgb(b, f, kUfcWhite, in.result), wide ? UfcFont::F12 : UfcFont::F8);
    if (wide) {
      ufc_fit(text, sizeof(text), f.record, 7);
      ufc_text_r(c, 128, y + 3, text, kUfcSoft, UfcFont::F8);
    }
  }
  ufc_fill(c, 0, 31, c.w - 1, 31, kUfcOff);
  ufc_state_text(text, sizeof(text), b, *in.card, in.when, in.result);
  ufc_big_text(big, sizeof(big), b, in.clock_s);
  const uint32_t rgb = b.state == UfcState::LIVE ? kUfcWhite : kUfcGrey;
  if (!ufc_has_clock(b)) {
    // A start time, CANCELED: no round or clock to put beside it
    ufc_state_c(c, c.w / 2, 38, text, c.w);
    ufc_weight_line(c, c.w / 2, in, b, wide ? 25 : 12);
    return;
  }
  if (wide) {
    if (b.state == UfcState::LIVE)
      ufc_text_c(c, 31, 33, text, kUfcWhite, UfcFont::F16);
    else
      ufc_state_c(c, 31, 35, text, 62);
    ufc_text_big(c, 96, 33, big, rgb);
  } else if (b.state == UfcState::LIVE) {
    ufc_text(c, 1, 33, text, kUfcWhite, UfcFont::F16);
    ufc_text_r(c, 64, 33, big, rgb, UfcFont::F16);
  } else {
    ufc_text_c(c, 32, 33, text, kUfcWhite, UfcFont::F8);
    ufc_text_c(c, 32, 41, big, rgb, UfcFont::F8);
  }
  ufc_pips(c, wide ? 31 : 32, 51, b);
  ufc_weight_line(c, wide ? 31 : 32, in, b, 12);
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

// The latest result before bout `at`, in at most `max` letters: the winner,
// how and the round, "GARRY KO R4", or "DRAW R3" and "NC R1" with no winner.
// How comes from `r`, the last result read, when it is that bout's; without
// it "GARRY R4". The name takes at most 12 letters, as under the faces, and
// gives way to the rest down to 4, then the round goes ("DANIYA SPLIT" in
// 12). Empty with no result yet: ESPN names the winner a read after the bout
// is final.
inline void ufc_last_text(char *out, size_t n, const UfcCard &c, int at, size_t max, const UfcResult *r = nullptr) {
  out[0] = '\0';
  const int l = ufc_last_final(c, at);
  if (l < 0)
    return;
  const UfcBout &b = c.bout[l];
  const UfcMethod m = r != nullptr && r->bout == b.id ? r->method : UfcMethod::NONE;
  char round[8] = "";
  if (b.round > 0)
    snprintf(round, sizeof(round), " R%u", (unsigned) b.round);
  const UfcFighter *w = ufc_winner(b, m);
  if (w == nullptr) {
    if (ufc_no_winner(m))
      snprintf(out, n, "%s%s", m == UfcMethod::DRAW ? "DRAW" : "NC", round);
    return;
  }
  const char *word = ufc_method_word(m);
  char how[24];
  snprintf(how, sizeof(how), "%s%s%s", word[0] != '\0' ? " " : "", word, round);
  if (word[0] != '\0' && strlen(how) + 4 > max)
    snprintf(how, sizeof(how), " %s", word);
  const size_t len = strlen(how), room = max > len ? max - len : 1;
  char who[16];
  ufc_fit(who, sizeof(who), ufc_name_or_tba(*w), room < 12 ? room : 12);
  snprintf(out, n, "%s%s", who, how);
}

// Where the bout sits on the card, over Up next. One panel says CO-MAIN:
// CO-MAIN EVENT is 65 pixels, and its T's last column would be cut off.
inline const char *ufc_next_place(const UfcPageIn &in, bool narrow = false) {
  if (in.info != nullptr && in.info->title)
    return "TITLE FIGHT";
  if (narrow && in.info != nullptr && in.info->match == 2)
    return "CO-MAIN";
  return ufc_place_text(*in.card, in.bout, in.info);
}

inline void ufc_next_wide(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  char name[16], text[48], last[32];
  if (in.faces) {
    // Under the names: a 12 letter one reaches a face's edge
    ufc_pic(c, 1, 9, in.pic[0], 28, false);
    ufc_pic(c, 99, 9, in.pic[1], 28, true);
  }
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
  ufc_last_text(last, sizeof(last), *in.card, in.bout, 19, in.last);  // 25 with "LAST: "
  if (last[0] != '\0')
    snprintf(text, sizeof(text), "LAST: %s", last);
  else
    ufc_weight_text(text, sizeof(text), b.weight, false, 25);
  ufc_text_c(c, 64, 56, text, kUfcGrey, UfcFont::F8);
}

// One panel with both faces: the names under them, then the state. No room
// for the records or the last result.
inline void ufc_next_faces(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  constexpr int kFace = 22;
  char text[48];
  ufc_text_c(c, 32, 0, in.info != nullptr && in.info->title ? "NEXT: TITLE" : "UP NEXT", kUfcGold, UfcFont::F8);
  ufc_pic(c, 0, 9, in.pic[0], kFace, false);
  ufc_pic(c, 64 - kFace, 9, in.pic[1], kFace, true);
  ufc_text_c(c, 32, 16, "vs", kUfcGrey, UfcFont::F8);
  ufc_fit(text, sizeof(text), ufc_name_or_tba(b.red), 12);
  ufc_text(c, 0, 33, text, kUfcRed, UfcFont::F8);
  ufc_fit(text, sizeof(text), ufc_name_or_tba(b.blue), 12);
  ufc_text_r(c, 64, 41, text, kUfcBlue, UfcFont::F8);
  const uint32_t rgb = ufc_next_text(text, sizeof(text), *in.card, in.bout);
  ufc_text_c(c, 32, 54, text, rgb, UfcFont::F8);
}

// One panel with no picture of one of them
inline void ufc_next_narrow(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  char text[48];
  ufc_text_c(c, 32, 0, "UP NEXT", kUfcGold, UfcFont::F8);
  ufc_text_c(c, 32, 9, ufc_next_place(in, true), in.info != nullptr && in.info->title ? kUfcGold : kUfcGrey, UfcFont::F8);
  ufc_corner_rows(c, b, 19);
  const uint32_t rgb = ufc_next_text(text, sizeof(text), *in.card, in.bout);
  ufc_text_c(c, 32, 38, text, rgb, UfcFont::F8);
  ufc_last_text(text, sizeof(text), *in.card, in.bout, 12, in.last);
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
    else if (in.faces)
      detail::ufc_next_faces(c, in, b);
    else
      detail::ufc_next_narrow(c, in, b);
    return;
  }
  if (!in.faces)
    detail::ufc_rows(c, in, b);
  else if (c.w >= 128)
    detail::ufc_faces_wide(c, in, b);
  else
    detail::ufc_faces_narrow(c, in, b);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
