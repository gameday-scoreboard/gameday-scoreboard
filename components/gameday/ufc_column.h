// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The UFC page's side column on three panels in a row (192x64): the card
// around the bout on the board, beside the 128x64 scene, the way the Golf
// page lists its leaders there. Three bouts, two lines each in the 8 px
// letters. A finished bout has its winner lit with the round it ended in, or
// both names grey with DRAW or NC. A bout to come has its corners' colours.
//
// Pure, with no ESPHome includes, so the host tests draw frames.
#pragma once

#include "ufc_page.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

constexpr int kUfcColumnBouts = 3;

inline bool ufc_side_column(const UfcCanvas &c) { return c.w >= 192 && !ufc_fills(c); }

// How the night's bouts ended, by the results read. The scoreboard names a
// winner but never says DRAW or NC, and the page keeps only the last result.
struct UfcMethods {
  uint32_t bout[kUfcBouts]{};
  UfcMethod method[kUfcBouts]{};
  uint8_t next{0};

  UfcMethod of(uint32_t id) const {
    for (uint8_t i = 0; i < kUfcBouts; i++)
      if (id != 0 && this->bout[i] == id)
        return this->method[i];
    return UfcMethod::NONE;
  }
  // A later read of the same bout replaces its method: ESPN corrects results
  void take(const UfcResult &r) {
    if (r.bout == 0 || r.method == UfcMethod::NONE)
      return;
    uint8_t at = 0;
    while (at < kUfcBouts && this->bout[at] != r.bout)
      at++;
    if (at == kUfcBouts) {
      at = this->next;
      this->next = (uint8_t) ((this->next + 1) % kUfcBouts);
    }
    this->bout[at] = r.bout;
    this->method[at] = r.method;
  }
};

// The bouts beside bout `at`, in the order fought: the one before it and the
// two after, or the nearest three at either end of the card. Canceled bouts
// are left out. Returns how many.
inline int ufc_column_pick(const UfcCard &c, int at, int (&out)[kUfcColumnBouts]) {
  int all[kUfcBouts], n = 0, before = 0;
  for (int i = 0; i < (int) c.n && i < (int) kUfcBouts; i++) {
    if (i == at || c.bout[i].state == UfcState::CANCELED)
      continue;
    all[n++] = i;
    before += i < at ? 1 : 0;
  }
  int from = before - 1;
  if (from > n - kUfcColumnBouts)
    from = n - kUfcColumnBouts;
  if (from < 0)
    from = 0;
  int k = 0;
  while (k < kUfcColumnBouts && from + k < n) {
    out[k] = all[from + k];
    k++;
  }
  return k;
}

// The short word at the right of a bout: R3 once it is over or
// while it is on, DRAW or NC with no winner, empty before it
inline const char *ufc_column_tag(char *out, size_t n, const UfcBout &b, UfcMethod m) {
  out[0] = '\0';
  if (b.state == UfcState::FINAL && ufc_no_winner(m))
    snprintf(out, n, "%s", m == UfcMethod::DRAW ? "DRAW" : "NC");
  else if ((b.state == UfcState::FINAL || ufc_on(b.state)) && b.round > 0)
    snprintf(out, n, "R%u", (unsigned) b.round);
  return out;
}

// Column x 0 is a dim rule and the names start at x 3, so 12 letters fit on a
// line. The red corner is on top. The tag is on the winner's line, else the
// first, and the name on that line gives way to it.
inline void ufc_column_draw(UfcCanvas &c, const UfcCard &card, int at, const UfcMethods &methods) {
  constexpr int kLeft = 3;
  ufc_fill(c, 0, 0, c.w - 1, c.h - 1, 0x000000);
  ufc_fill(c, 0, 0, 0, c.h - 1, kUfcOff);
  int show[kUfcColumnBouts];
  const int n = ufc_column_pick(card, at, show);
  for (int i = 0; i < n; i++) {
    const UfcBout &b = card.bout[show[i]];
    const UfcMethod m = methods.of(b.id);
    const bool over = b.state == UfcState::FINAL;
    const UfcFighter *won = over ? ufc_winner(b, m) : nullptr;
    const UfcFighter *line[2] = {&b.red, &b.blue};
    uint32_t rgb[2] = {kUfcRed, kUfcBlue};
    if (over)
      for (int k = 0; k < 2; k++)
        rgb[k] = line[k] == won ? kUfcWhite : kUfcGrey;
    const int tagged = won == &b.blue ? 1 : 0;
    char tag[8], name[16];
    ufc_column_tag(tag, sizeof(tag), b, m);
    const int y = 2 + i * 21, tag_w = ufc_text_w(tag, UfcFont::F8);
    for (int k = 0; k < 2; k++) {
      const int room = c.w - kLeft - (k == tagged && tag_w > 0 ? tag_w + 3 : 0);
      ufc_fit(name, sizeof(name), detail::ufc_name_or_tba(*line[k]), (size_t) (room / ufc_cell_w(UfcFont::F8)));
      ufc_text(c, kLeft, y + k * 9, name, rgb[k], UfcFont::F8);
    }
    ufc_text_r(c, c.w, y + tagged * 9, tag, ufc_on(b.state) ? kUfcGold : kUfcWhite, UfcFont::F8);
  }
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
