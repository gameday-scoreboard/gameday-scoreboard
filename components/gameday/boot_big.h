// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The start-up and setup screens (firmware/pages/boot.yaml) on a screen bigger
// than 128x64: a 128x128 square, and a 192 or 256 wide strip. startup.h
// decides which screen shows and its words on 64 and 128 px; this rewrites
// those words for the room a big screen has, and says where each line, the
// title, the bar and the QR code go. 64x64 and 128x64 never come here. Pure,
// with no ESPHome includes, so the host tests compile it directly
// (tests/test_boot_big.cpp).
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "panel_text.h"
#include "startup.h"

namespace espn {

enum class BootShape : uint8_t { CARD, STRIP, SQUARE };

inline BootShape boot_shape(int w, int h) {
  if (w >= 128 && h >= 128)
    return BootShape::SQUARE;
  return w >= 192 ? BootShape::STRIP : BootShape::CARD;
}

// The layout number boot_view passes on. The first three are boot_layout's in
// boot.yaml; the last two only a big screen has.
enum BootLayout : int {
  BOOT_FULL = 0,       // the second line white
  BOOT_SIDE = 1,       // beside or under the QR, the first line white
  BOOT_LEAD = 2,       // the first line white
  BOOT_LEAD_NAME = 3,  // the first two white: what happened, then the network
  BOOT_NAMES = 4,      // the hotspot's name and password: no title, the second and fourth white
};

// The QR code's box on the square. LVGL draws whole pixels a module, so the
// 29 modules of a 42 byte link (QR_LINK_MAX) come out 3 px each, 87 px, in a
// lit border of 6. On a strip the code stays 64: the screen is no taller.
static constexpr int BOOT_QR_SQUARE = 99;

// Spleen is 5, 6, 8, 12 or 16 px wide at 8, 12, 16, 24 or 32 tall.
inline int boot_font_w(int font) { return font >= 32 ? 16 : font >= 24 ? 12 : font >= 16 ? 8 : font >= 12 ? 6 : 5; }

// The characters in text's longest line, and its lines. UTF-8, one glyph a
// character.
inline int boot_text_cols(const char *text, int *lines) {
  int best = 0, n = 0;
  *lines = 1;
  for (const char *p = text; *p != '\0'; p++) {
    if (*p == '\n') {
      (*lines)++;
      n = 0;
    } else if (((uint8_t) *p & 0xC0) != 0x80 && ++n > best) {
      best = n;
    }
  }
  return best;
}

// Line i of a layout as the panel draws it, since a network name can hold
// characters the fonts lack, or a line break. The square's longer lines are
// split with \n, which stays: they are the ones under a big_headline() name.
inline std::string boot_text(BootShape shape, int layout, int i, const std::string &text) {
  const bool own_breaks = shape == BootShape::SQUARE && layout == BOOT_LEAD_NAME && i >= 2;
  return ::esphome::gameday::panel_text(text, own_breaks ? '\n' : ' ');
}

// The biggest font up to max that text fits w in; 8 when none does, and the
// line scrolls.
inline int boot_fit_font(const char *text, int w, int max) {
  int lines;
  const int cols = boot_text_cols(text, &lines);
  for (int font : {32, 16, 12})
    if (font <= max && cols * boot_font_w(font) <= w)
      return font;
  return 8;
}

struct BootBox {
  int16_t x, y, w, h;  // h 0: not drawn
};

struct BootRow {
  int16_t y;
  uint8_t font;  // 0: an empty line
  bool white;    // else grey
};

struct BootPlan {
  BootBox title;  // h is its font
  BootBox rule, bar;
  int16_t x, w;  // the column the lines are centered in
  BootRow row[4];
};

// Where everything goes for these four lines on a w px wide screen. busy: the
// bar shows.
inline BootPlan boot_plan(BootShape shape, int w, int layout, const char *const text[4], bool busy) {
  BootPlan p{};
  p.w = (int16_t) w;
  int lines[4], used = 0;
  for (int i = 0; i < 4; i++) {
    boot_text_cols(text[i], &lines[i]);
    used += text[i][0] != '\0';
    p.row[i].white = layout == BOOT_FULL         ? i == 1
                     : layout == BOOT_LEAD_NAME ? i < 2
                     : layout == BOOT_NAMES     ? (i & 1) != 0
                                                : i == 0;
  }
  const bool square = shape == BootShape::SQUARE;

  if (layout == BOOT_SIDE && square) {
    // The code over two lines, with no title and no bar: 29 rows are left.
    const int room = 128 - BOOT_QR_SQUARE;
    const int a = boot_fit_font(text[0], w, 16);
    const int b = text[1][0] == '\0' ? 0 : boot_fit_font(text[1], w, a == 16 ? 8 : 12);
    const int gap = b == 0 ? (room - a) / 2 : (room - a - b + 2) / 3;
    p.row[0].font = (uint8_t) a;
    p.row[0].y = (int16_t) (BOOT_QR_SQUARE + gap);
    p.row[1].font = (uint8_t) b;
    p.row[1].y = (int16_t) (p.row[0].y + a + gap);
    return p;
  }

  if (layout == BOOT_SIDE) {
    p.x = 64;
    p.w = (int16_t) (w - 64);
    p.title = {p.x, 1, p.w, 16};
    p.rule = {(int16_t) (p.x + 8), 18, (int16_t) (p.w - 16), 1};
    p.bar = {(int16_t) (p.x + 8), 60, (int16_t) (p.w - 16), 3};
    const int a = boot_fit_font(text[0], p.w, 16);
    const int b = text[1][0] == '\0' ? 0 : boot_fit_font(text[1], p.w, 12);
    p.row[0].font = (uint8_t) a;
    p.row[0].y = (int16_t) (b == 0 ? 39 - a / 2 : 22 + (16 - a) / 2);
    p.row[1].font = (uint8_t) b;
    p.row[1].y = (int16_t) (42 + (12 - b) / 2);
    return p;
  }

  if (square) {
    const bool names = layout == BOOT_NAMES;
    if (!names) {
      p.title = {0, 6, (int16_t) w, 24};
      p.rule = {4, 34, (int16_t) (w - 8), 2};
    }
    p.bar = {8, 121, (int16_t) (w - 16), 4};
    int tall = 0;
    for (int i = 0; i < 4; i++) {
      if (text[i][0] == '\0')
        continue;
      p.row[i].font = (uint8_t) boot_fit_font(text[i], w, names || p.row[i].white ? 16 : 12);
      tall += p.row[i].font * lines[i];
    }
    // Spread down the room between the rule and the bar, at most 6 px apart
    // under the title.
    const int top = names ? 2 : 38, bottom = busy || names ? 119 : 126;
    const int room = bottom - top - tall;
    int gap = used == 0 ? 0 : room / (used + (names ? 0 : 1));
    if (!names && gap > 6)
      gap = 6;
    int y = top + (used == 0 ? 0 : (room - gap * (used - 1)) / 2);
    for (int i = 0; i < 4; i++) {
      if (p.row[i].font == 0)
        continue;
      p.row[i].y = (int16_t) y;
      y += p.row[i].font * lines[i] + gap;
    }
    return p;
  }

  // The strip, 64 tall: one line big under a big title, two under a smaller
  // one, three with the first in the title's place, and four with neither the
  // title nor the bar.
  const int inset = 8;
  if (used <= 1) {
    p.title = {0, 1, (int16_t) w, 24};
    p.rule = {inset, 26, (int16_t) (w - 2 * inset), 1};
  } else if (used <= 3) {
    if (used == 2)
      p.title = {0, 1, (int16_t) w, 16};
    p.rule = {inset, 18, (int16_t) (w - 2 * inset), 1};
  }
  if (used <= 3)
    p.bar = {inset, 60, (int16_t) (w - 2 * inset), 3};
  static const uint8_t ROW_Y[4][4] = {{27}, {22, 40}, {1, 22, 40}, {0, 16, 32, 48}};
  int n = 0;
  for (int i = 0; i < 4; i++) {
    if (text[i][0] == '\0')
      continue;
    const int box = used == 1 ? 32 : 16;
    const int font = boot_fit_font(text[i], w, box);
    p.row[i].font = (uint8_t) font;
    p.row[i].y = (int16_t) (ROW_Y[used - 1][n++] + (box - font) / 2);
  }
  return p;
}

// What happened and to which network, then up to two lines more: stacked on
// the square, one line on a strip.
inline int big_headline(BootLines &l, bool square, const char *verb, const char *net, const char *a, const char *b,
                        FixText &t) {
  if (square) {
    l.line[0] = verb, l.line[1] = net, l.line[2] = a, l.line[3] = b;
    return BOOT_LEAD_NAME;
  }
  snprintf(t.lead, sizeof(t.lead), "%s %s", verb, net);
  l.line[0] = t.lead, l.line[1] = a, l.line[2] = b, l.line[3] = "";
  return BOOT_LEAD;
}

// The same with nothing under it, on the screens that only say what the panel
// is doing.
inline int big_doing(BootLines &l, bool square, const char *verb, const char *net, FixText &t) {
  l.line[2] = l.line[3] = "";
  if (square) {
    l.line[0] = verb, l.line[1] = net;
  } else {
    snprintf(t.lead, sizeof(t.lead), "%s %s", verb, net);
    l.line[0] = "", l.line[1] = t.lead;
  }
  return BOOT_FULL;
}

inline int big_code(BootLines &l, bool square, const char *a, const char *b) {
  l.line[0] = a, l.line[1] = b, l.line[2] = l.line[3] = "";
  // The square has no room for the bar under the code.
  if (square) {
    l.busy = false;
    l.left = -1;
  }
  return BOOT_SIDE;
}

// off_wifi_lines' answer for a 128 px screen (l), reworded for a big one. The
// arguments are off_wifi_lines'. Returns the BootLayout.
inline int off_wifi_big(BootLines &l, BootShape shape, const OffWifiScreen &s, int frame, const char *name,
                        const char *button, FixText &t, const char *suffix) {
  const bool sq = shape == BootShape::SQUARE;
  const char *net = name[0] != '\0' ? name : "Wi-Fi";
  if (s.what == OffWifi::FIX) {
    switch (s.step) {
      case 1:
        snprintf(t.tail, sizeof(t.tail), "New Wi-Fi? Press%cthe %s", sq ? '\n' : ' ', button);
        return big_headline(l, sq, "Can't find", net, "Still trying.", t.tail, t);
      case 2:
        snprintf(t.tail, sizeof(t.tail), "Press the %s", button);
        return big_headline(l, sq, "Can't join", net, "Password changed?", t.tail, t);
      case 3:
        if (!l.qr) {
          // The hotspot's name and password, as they are: four lines take
          // the whole strip, so its bar waits for the code's turn.
          if (!sq)
            l.left = -1;
          return BOOT_NAMES;
        }
        if (l.code == QR_CODE_WIFI)
          return big_code(l, sq, "No app? Scan to", "connect your phone");
        return big_code(l, sq, "Got it! Now open", "the Game Day app");
      case 4:
        if (s.join_fails && !sq) {
          snprintf(t.lead, sizeof(t.lead), "Type the password for %s", net);
          l.line[1] = t.lead, l.line[2] = "on your phone", l.line[3] = "";
        }
        return BOOT_LEAD;
      case 5:
        return big_doing(l, sq, "Joining", net, t);
      case 7:
        return big_headline(l, sq, "Didn't join", net, "Check the password", "on your phone", t);
      default:
        return BOOT_FULL;
    }
  }
  if (s.what == OffWifi::TYPED_JOINING || (s.joining && s.what != OffWifi::CANT_JOIN))
    return big_doing(l, sq, "Joining", net, t);
  switch (s.what) {
    case OffWifi::CANT_JOIN:
      return big_headline(l, sq, "Can't join", net, "Check the name and",
                          s.cant_join == CantJoin::TYPED ? "password" : "password in the app", t);
    case OffWifi::WAITING:
      if (sq)
        return big_headline(l, sq, "Waiting for", net, "Power cut? Routers\ntake a few minutes\nto start", "", t);
      return big_headline(l, sq, "Waiting for", net, "Power cut? Routers take", "a few minutes to start", t);
    case OffWifi::SETUP:
      if (frame == 3)
        return big_code(l, sq, "Unplug it to use", "saved Wi-Fi again");
      if (frame == 2) {
        snprintf(t.hotspot, sizeof(t.hotspot), "Game Day %s", suffix);
        return big_code(l, sq, t.hotspot, "Join its Wi-Fi to set up");
      }
      return big_code(l, sq, "Scan to set up", "or open the Game Day app");
    default:
      return big_doing(l, sq, "Connecting to", net, t);
  }
}

// on_wifi_lines' answer for a 128 px screen, and back_on_lines' (net is the
// network it is on), reworded the same way.
inline int on_wifi_big(BootLines &l, BootShape shape, const OnWifiScreen &s, int frame, const BootAddress &a,
                       const char *net, FixText &t) {
  const bool sq = shape == BootShape::SQUARE;
  switch (s.what) {
    case OnWifi::BACK_ON:
      return big_doing(l, sq, "Back on", net, t);
    case OnWifi::BUTTON:
      if (!l.qr)
        return BOOT_FULL;
      if (frame == 0)
        return big_code(l, sq, "Scan to open settings", "or type the address");
      return big_code(l, sq, a.host, a.ip);
    case OnWifi::SIGN_IN:
      return big_code(l, sq, "Wi-Fi needs sign-in", "use home or a hotspot");
    case OnWifi::INVITE:
      if (l.qr)
        return big_code(l, sq, "Scan to pick a team", "");
      if (!sq)
        l.line[0] = "", l.line[1] = "Next: Pick a team";
      return BOOT_FULL;
    default:
      return BOOT_FULL;
  }
}

// The joined moment: Connected over the network's name, the confetti's canvas
// the whole screen.
struct BootJoinedPlan {
  uint8_t font, net_font;
  int16_t y, net_y;
};

inline BootJoinedPlan boot_joined_plan(BootShape shape, int w, const char *net) {
  const uint8_t net_font = (uint8_t) boot_fit_font(net, w - 4, 16);
  if (shape == BootShape::SQUARE)
    return {24, net_font, 40, 70};
  return {32, net_font, 5, 39};
}

}  // namespace espn
