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
// 128x128 and 256x64: bigger faces and the clock in a font twice the size
// (ufc_faces_square, ufc_faces_strip), the flags board's rows in bigger
// letters (ufc_rows_big) and Up next around the bigger faces (ufc_next_big).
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

// ---- Bigger screens --------------------------------------------------------

// The 256x64 strip and the 128x128 square get a canvas their own size and
// layouts of their own. Three panels in a row (192x64) keep the 128x64
// board in their left two, with the card beside it (ufc_column.h).
inline bool ufc_fills(const UfcCanvas &c) { return c.w >= 256 || c.h >= 128; }
inline bool ufc_square(const UfcCanvas &c) { return c.h >= 128; }

// The face the bout board draws, in pixels a side: 22 on one panel, 28 on
// two, 48 on the square, 56 on the strip (ufc_face_url asks ESPN for that size)
inline int ufc_face_side(const UfcCanvas &c) {
  if (ufc_fills(c))
    return ufc_square(c) ? 48 : 56;
  return c.w >= 128 ? 28 : 22;
}

// A w x h part of a canvas with its top left at (x, y), to draw a scene in:
// what the scene draws lands in the canvas, at the canvas's stride
inline UfcCanvas ufc_view(const UfcCanvas &c, int x, int y, int w, int h) {
  UfcCanvas v = c;
  const int stride = c.stride != 0 ? c.stride : c.w;
  v.px = c.px != nullptr ? c.px + (size_t) y * stride + x : nullptr;
  v.w = w, v.h = h, v.stride = stride;
  return v;
}

// A fighter's picture in a spot `side` pixels a side: the face, red's facing
// right and blue's left, or the 28 pixel flag in the middle of the spot
inline void ufc_spot(UfcCanvas &c, int x, int y, int side, const UfcPic &pic, bool face, bool blue) {
  if (face)
    ufc_pic(c, x, y, pic, side, blue);
  else
    ufc_pic(c, x + (side - 28) / 2, y + (side - 28) / 2, pic, 28, false, 200);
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

#if LEAGUE_PFL()
// A clock that isn't known: the round shows without one
constexpr uint16_t kUfcNoClock = 0xFFFF;
#endif

// The big line: the round clock (`clock_s`, counted down since ESPN moved it),
// where the round stopped, when the bout ended (once ufc_finish_time_in says
// ESPN has put it in, by the result read `r`), or VS before it
inline void ufc_big_text(char *out, size_t n, const UfcBout &b, uint16_t clock_s, const UfcResult *r) {
  if (b.state == UfcState::FINAL && !ufc_finish_time_in(b, r))
    out[0] = '\0';
#if LEAGUE_PFL()
  else if (b.state == UfcState::LIVE && clock_s == kUfcNoClock)
    out[0] = '\0';
#endif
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
  // A line holds the letters that fit across, 51 on the strip, up to what
  // `line` below holds
  constexpr size_t kLineMax = 55;
  const size_t fit = (size_t) (w / 5), max = fit < kLineMax ? fit : kLineMax;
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
  // the bottom row (each line 8 rows, 9 apart, the first 22 under the title).
  // The square has it 32 lower, in the middle.
  int top = c.h >= 128 ? 46 : 14;
  const int over = top + 22 + (n > 0 ? (n - 1) * 9 + 8 : 0) - c.h;
  if (over > 0)
    top = over > top ? 0 : top - over;
  ufc_text_c(c, w / 2, top, in.msg_title != nullptr ? in.msg_title : "UFC", kUfcGold, UfcFont::F16);
  for (int i = 0; i < n; i++) {
    const int y = top + 22 + i * 9;
    if (y + 8 > c.h)
      break;
    char line[kLineMax + 1];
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
inline void ufc_weight_line(UfcCanvas &c, int cx, const UfcPageIn &in, const UfcBout &b, size_t max, int y = 56) {
  if (in.cue != nullptr) {
    ufc_text_c(c, cx, y, in.cue, kUfcWhite, UfcFont::F8);
    return;
  }
  char text[48];
  const bool title = in.info != nullptr && in.info->title;
  ufc_weight_text(text, sizeof(text), b.weight, title, max);
  ufc_text_c(c, cx, y, text, title ? kUfcGold : kUfcDim, UfcFont::F8);
}

// The big line is a time (ufc_big_text), not VS or nothing
inline bool ufc_has_clock(const UfcBout &b, const UfcResult *r) {
  return ufc_on(b.state) || ufc_finish_time_in(b, r);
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
  ufc_big_text(big, sizeof(big), b, in.clock_s, in.result);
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
  ufc_big_text(big, sizeof(big), b, in.clock_s, in.result);
  if (b.state == UfcState::LIVE) {
    ufc_text_c(c, 32, 2, text, kUfcWhite, UfcFont::F8);
    ufc_text_c(c, 32, 39, big, kUfcWhite, UfcFont::F16);
  } else if (ufc_has_clock(b, in.result)) {
    ufc_text_c(c, 32, 39, text, kUfcWhite, UfcFont::F8);
    ufc_text_c(c, 32, 47, big, kUfcGrey, UfcFont::F8);
  } else {
    ufc_text_c(c, 32, 2, big, kUfcGrey, UfcFont::F8);
    ufc_state_c(c, 32, 41, text, 64);
  }
  ufc_pips(c, 32, 12, b, 2, 1);
  ufc_weight_line(c, 32, in, b, 12);
}

// A name over `room` pixels centred on cx at y: the 6x12 font where it
// fits, else the 5x8 two rows lower
inline void ufc_name_c(UfcCanvas &c, int cx, int y, const char *s, uint32_t rgb, int room) {
  if (ufc_text_w(s, UfcFont::F12) <= room)
    ufc_text_c(c, cx, y, s, rgb, UfcFont::F12);
  else
    ufc_text_c(c, cx, y + 2, s, rgb, UfcFont::F8);
}

// The 128x128 square: the faces 48 pixels a side in the top corners with
// the round and its pips between them, each name and record under its
// face, the round clock across the middle in the 8x16 font doubled, then
// where the bout sits on the card and the weight class. A state too wide
// for the 32 pixels between the faces (FINAL R4, a start time) takes the
// place line.
inline void ufc_faces_square(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  constexpr int kFace = 48, kGap = 128 - 2 * kFace;
  char text[48], big[12];
  const UfcFighter *corner[2] = {&b.red, &b.blue};
  for (int i = 0; i < 2; i++) {
    const UfcFighter &f = *corner[i];
    ufc_pic(c, i == 0 ? 0 : 128 - kFace, 0, in.pic[i], kFace, i == 1);
    ufc_fit(text, sizeof(text), ufc_name_or_tba(f), 12);
    ufc_name_c(c, 32 + i * 64, 50, text, ufc_corner_rgb(b, f, i == 0 ? kUfcRed : kUfcBlue, in.result), 64);
    ufc_fit(text, sizeof(text), f.record, 7);
    ufc_text_c(c, 32 + i * 64, 64, text, kUfcSoft, UfcFont::F8);
  }
  ufc_state_text(text, sizeof(text), b, *in.card, in.when, in.result);
  const bool between = ufc_text_w(text, UfcFont::F8) <= kGap;
  if (ufc_text_w(text, UfcFont::F12) <= kGap)
    ufc_text_c(c, 64, 6, text, kUfcWhite, UfcFont::F12);
  else if (between)
    ufc_text_c(c, 64, 8, text, kUfcWhite, UfcFont::F8);
  ufc_pips(c, 64, 24, b, 4, 2);
  ufc_big_text(big, sizeof(big), b, in.clock_s, in.result);
  ufc_text_big(c, 64, 74, big, b.state == UfcState::LIVE ? kUfcWhite : kUfcGrey);
  if (between)
    ufc_text_c(c, 64, 109, ufc_place_text(*in.card, in.bout, in.info), kUfcGrey, UfcFont::F8);
  else
    ufc_state_c(c, 64, 106, text, 128);
  ufc_weight_line(c, 64, in, b, 25, 119);
}

// The 256x64 strip: the faces 56 pixels a side at the ends with the records
// under them, and between them the names over their halves, the state, the
// pips, the round clock in the 8x16 font doubled, and where the bout sits
// on the card beside the weight class.
inline void ufc_faces_strip(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  constexpr int kFace = 56, kMid = 256 - 2 * kFace;
  char text[48], big[12];
  const UfcFighter *corner[2] = {&b.red, &b.blue};
  for (int i = 0; i < 2; i++) {
    const UfcFighter &f = *corner[i];
    ufc_pic(c, i == 0 ? 0 : 256 - kFace, 0, in.pic[i], kFace, i == 1);
    ufc_fit(text, sizeof(text), f.record, 7);
    ufc_text_c(c, i == 0 ? kFace / 2 : 256 - kFace / 2, 56, text, kUfcSoft, UfcFont::F8);
    ufc_fit(text, sizeof(text), ufc_name_or_tba(f), 12);
    ufc_name_c(c, kFace + kMid / 4 + i * kMid / 2, 0, text,
               ufc_corner_rgb(b, f, i == 0 ? kUfcRed : kUfcBlue, in.result), kMid / 2 - 2);
  }
  ufc_state_text(text, sizeof(text), b, *in.card, in.when, in.result);
  ufc_text_c(c, 128, 13, text, kUfcWhite, UfcFont::F8);
  ufc_pips(c, 128, 22, b);
  ufc_big_text(big, sizeof(big), b, in.clock_s, in.result);
  ufc_text_big(c, 128, 25, big, b.state == UfcState::LIVE ? kUfcWhite : kUfcGrey);
  if (in.cue != nullptr) {
    ufc_text_c(c, 128, 56, in.cue, kUfcWhite, UfcFont::F8);
    return;
  }
  // The place and the weight class on one line where the place leaves room
  // for the weight class as the whole line would have it, else the weight
  // class alone ("MIDDLEWEIGHT TITLE" over "MAIN EVENT  TITLE FIGHT")
  const char *place = ufc_place_text(*in.card, in.bout, in.info);
  const bool title = in.info != nullptr && in.info->title;
  const int line = (kMid - 4) / 5, room = line - (int) strlen(place) - 2;
  char weight[48], whole[48];
  ufc_weight_text(whole, sizeof(whole), b.weight, title, (size_t) line);
  ufc_weight_text(weight, sizeof(weight), b.weight, title, room > 0 ? (size_t) room : 1);
  if (place[0] == '\0' || strcmp(weight, whole) != 0) {
    ufc_weight_line(c, 128, in, b, (size_t) line);
    return;
  }
  const int pw = ufc_text_w(place, UfcFont::F8) + 10, x = 128 - (pw + ufc_text_w(weight, UfcFont::F8)) / 2;
  ufc_text(c, x, 56, place, kUfcGrey, UfcFont::F8);
  ufc_text(c, x + pw, 56, weight, title ? kUfcGold : kUfcDim, UfcFont::F8);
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
  ufc_big_text(big, sizeof(big), b, in.clock_s, in.result);
  const uint32_t rgb = b.state == UfcState::LIVE ? kUfcWhite : kUfcGrey;
  if (!ufc_has_clock(b, in.result)) {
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

// The flags board on a bigger screen: a 28 pixel row per fighter, with the
// corner's stripe, the flag and the name in the 8x16 letters, the record
// under it. Under the rows on the square, and right of them on the strip: the
// state, the dots (square), the clock in letters twice the size, the place on
// the card and the weight class.
inline void ufc_rows_big(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  const bool square = ufc_square(c);
  const int rw = square ? c.w : 144, cx = square ? c.w / 2 : 200, room = square ? c.w : 112;
  char text[48], big[12];
  const UfcFighter *corner[2] = {&b.red, &b.blue};
  for (int i = 0; i < 2; i++) {
    const UfcFighter &f = *corner[i];
    const int y = i * 29;
    ufc_fill(c, 0, y, 2, y + 27, i == 0 ? kUfcRed : kUfcBlue);
    ufc_pic(c, 3, y, in.pic[i], 28, false, 200);
    ufc_fit(text, sizeof(text), ufc_name_or_tba(f), (size_t) ((rw - 33) / 8));
    ufc_text(c, 33, y + 1, text, ufc_corner_rgb(b, f, kUfcWhite, in.result), UfcFont::F16);
    ufc_fit(text, sizeof(text), f.record, 7);
    ufc_text(c, 33, y + 19, text, kUfcSoft, UfcFont::F8);
  }
  if (square)
    ufc_fill(c, 0, 57, c.w - 1, 57, kUfcOff);
  ufc_state_text(text, sizeof(text), b, *in.card, in.when, in.result);
  if (!ufc_has_clock(b, in.result)) {
    // A start time, CANCELED: no round or clock to put beside it
    ufc_state_c(c, cx, square ? 76 : 20, text, room);
  } else {
    ufc_big_text(big, sizeof(big), b, in.clock_s, in.result);
    ufc_state_c(c, cx, square ? 59 : 0, text, room);
    if (square)
      ufc_pips(c, cx, 72, b, 4, 2);
    ufc_text_big(c, cx, square ? 77 : 13, big, b.state == UfcState::LIVE ? kUfcWhite : kUfcGrey);
  }
  ufc_text_c(c, cx, square ? 110 : 47, ufc_place_text(*in.card, in.bout, in.info), kUfcGrey, UfcFont::F8);
  ufc_weight_line(c, cx, in, b, (size_t) (room / 5), square ? 119 : 56);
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

// Up next on a bigger screen: the faces as the bout board has them, or the
// flags in their place when ESPN has no face of one. The names go under the
// faces on the square and between them on the strip, then the records, how
// far through the card the bout is, and the last result.
inline void ufc_next_big(UfcCanvas &c, const UfcPageIn &in, const UfcBout &b) {
  const bool square = ufc_square(c);
  const int face = square ? 48 : 56, top = square ? 10 : 0, right = c.w - face;
  char text[48], last[40], name[16];
  const char *place = ufc_next_place(in);
  snprintf(text, sizeof(text), "UP NEXT%s%s", place[0] != '\0' ? ": " : "", place);
  ufc_text_c(c, c.w / 2, 0, text, kUfcGold, UfcFont::F8);
  const UfcFighter *corner[2] = {&b.red, &b.blue};
  for (int i = 0; i < 2; i++) {
    const int x = i == 0 ? 0 : right;
    if (in.faces)
      ufc_pic(c, x, top, in.pic[i], face, i == 1);
    else
      ufc_pic(c, x + (face - 28) / 2, top + (face - 28) / 2, in.pic[i], 28, false, 200);
    const uint32_t rgb = i == 0 ? kUfcRed : kUfcBlue;
    ufc_fit(name, sizeof(name), ufc_name_or_tba(*corner[i]), 12);
    if (square)
      ufc_name_c(c, 32 + i * 64, 60, name, rgb, 64);
    else
      ufc_text_c(c, 128, 10 + i * 22, name, rgb, UfcFont::F12);
    ufc_fit(name, sizeof(name), corner[i]->record, 7);
    ufc_text_c(c, square ? 32 + i * 64 : x + face / 2, square ? 74 : 56, name, kUfcSoft, UfcFont::F8);
  }
  ufc_text_c(c, c.w / 2, square ? 28 : 23, "vs", kUfcGrey, square ? UfcFont::F12 : UfcFont::F8);
  const uint32_t rgb = ufc_next_text(text, sizeof(text), *in.card, in.bout);
  ufc_text_c(c, c.w / 2, square ? 88 : 46, text, rgb, square ? UfcFont::F12 : UfcFont::F8);
  // 25 letters a line on the square, 28 between the strip's faces
  const size_t line = square ? 25 : 28;
  ufc_last_text(last, sizeof(last), *in.card, in.bout, line - 6, in.last);
  if (last[0] != '\0') {
    snprintf(text, sizeof(text), "LAST: %s", last);
    ufc_text_c(c, c.w / 2, square ? 106 : 56, text, kUfcGrey, UfcFont::F8);
  }
  if (square || last[0] == '\0') {
    ufc_weight_text(text, sizeof(text), b.weight, false, line);
    ufc_text_c(c, c.w / 2, square ? 117 : 56, text, square ? kUfcDim : kUfcGrey, UfcFont::F8);
  }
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
// canvas's size picks the layout: 128 wide two panels, 64 one, and the
// strip and the square their own for the faces and the message.
inline void ufc_draw(UfcCanvas &c, const UfcPageIn &in) {
  ufc_fill(c, 0, 0, c.w - 1, c.h - 1, 0x000000);
  if (in.card == nullptr || in.bout < 0 || in.bout >= in.card->n) {
    detail::ufc_message(c, in);
    return;
  }
  const UfcBout &b = in.card->bout[in.bout];
  if (ufc_between(*in.card, b)) {
    if (ufc_fills(c)) {
      detail::ufc_next_big(c, in, b);
    } else if (c.w >= 128) {
      detail::ufc_next_wide(c, in, b);
    } else if (in.faces) {
      detail::ufc_next_faces(c, in, b);
    } else {
      detail::ufc_next_narrow(c, in, b);
    }
    return;
  }
  if (!in.faces && ufc_fills(c))
    detail::ufc_rows_big(c, in, b);
  else if (!in.faces)
    detail::ufc_rows(c, in, b);
  else if (ufc_fills(c) && ufc_square(c))
    detail::ufc_faces_square(c, in, b);
  else if (ufc_fills(c))
    detail::ufc_faces_strip(c, in, b);
  else if (c.w >= 128)
    detail::ufc_faces_wide(c, in, b);
  else
    detail::ufc_faces_narrow(c, in, b);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
