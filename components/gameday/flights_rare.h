// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The Flights page's rare plane look. For its first kFlRareBannerMs on the
// card, a rare plane (flights.h plane_rare) is drawn this way instead of in
// the owner's look: a banner across the top, "RARE PLANE  MILITARY" on red
// or "RARE PLANE  A380" on gold, over its name, its type, what makes it
// stand out, its height and where to look.
#pragma once

#include "flights_sky.h"  // fl_sky_tight

namespace espn {

constexpr uint32_t kFlRareBannerMs = 20000;
// The banner's colors, dark enough for white letters on them.
constexpr uint32_t kFlRareRed = 0x901010, kFlRareGold = 0x805800;

// Whether a rare card's banner is up: its first kFlRareBannerMs on the card
// (card_ms), counted from when the page came up (on_ms) if it took the card
// while another page showed. It compares how long ago each was, not the two
// times: on_ms can be months old, and past 24.8 days a signed difference
// between them turns negative.
inline bool fl_rare_banner_on(uint32_t now, uint32_t card_ms, uint32_t on_ms) {
  const uint32_t card = now - card_ms, up = now - on_ms;
  return (card < up ? card : up) < kFlRareBannerMs;
}

// The banner's word for why the plane is rare: "MILITARY", "NOTABLE", or its
// type's short name ("A380", "747-8"). Returns it.
inline const char *fl_rare_word(char *out, size_t n, const Plane &p, FlRare why) {
  if (why == FlRare::MILITARY)
    return "MILITARY";
  if (why == FlRare::TYPE)
    return plane_type_name(out, n, p.type, false);
  return "NOTABLE";
}

// t at x, y if it ends inside the frame; false when it wouldn't.
inline bool fl_rare_fits(F1Frame &f, int x, int y, const char *t, uint32_t rgb, F1Font font) {
  if (t[0] == '\0' || x + f1_text_w(t, font) > f.w)
    return false;
  f1_text(f, x, y, t, rgb, font);
  return true;
}

// The rare plane to take the panel with (wake.h rare_take_step): of the ones
// in the read within_km of home now, secs after it, the one the card would
// want most, leaving out those seen(hex) says had their turn. -1 for none.
template <typename Seen>
inline int fl_rare_near(const Sky &read, FlRareKind kind, float within_km, float secs, float lat, float lon,
                        Seen seen) {
  int best = -1;
  float best_score = 0;
  for (uint8_t i = 0; i < read.n; i++) {
    if (plane_rare(read.p[i], kind) == FlRare::NONE || seen(read.p[i].hex))
      continue;
    Plane p = read.p[i];
    plane_advance(p, secs, lat, lon);
    if (p.dist_km > within_km)
      continue;
    const float score = card_score(p, FlRareMode::TAKE, kind);
    if (best < 0 || score > best_score) {
      best = i;
      best_score = score;
    }
  }
  return best;
}

inline void fl_rare(F1Frame &f, const FlScene &s) {
  const Plane &p = s.sky->p[s.card];
  const bool square = f.h > 64, small = f.w < 128;
  fl_frame_clear(f);

  // The banner: the longest of its three wordings that fits.
  const F1Font bf = square ? F1Font::F12 : F1Font::F8;
  const int band = square ? 14 : 10;
  f1_rect(f, 0, 0, f.w - 1, band - 1, s.rare == FlRare::MILITARY ? kFlRareRed : kFlRareGold);
  char buf[24], top[40];
  const char *word = fl_rare_word(buf, sizeof(buf), p, s.rare);
  snprintf(top, sizeof(top), "RARE PLANE  %s", word);
  if (f1_text_w(top, bf) > f.w - 2)
    snprintf(top, sizeof(top), "RARE %s", word);
  if (f1_text_w(top, bf) > f.w - 2)
    snprintf(top, sizeof(top), "%s", word);
  f1_text(f, f.w / 2, (band - f1_cell_h(bf)) / 2, top, kFlWhite, bf, F1Align::CENTER);

  // Its name, then its type in gold: the maker's name with it where it fits.
  const char *label = plane_label(p);
  const int lx = 1 + f1_text_w(label, F1Font::F16) <= f.w ? 1 : 0;
  int y = band + (square ? 4 : 1);
  f1_text(f, lx, y, label, p.emergency ? kFlRed : kFlWhite, F1Font::F16);
  y += 17;
  const F1Font tf = square ? F1Font::F12 : F1Font::F8;
  char type[24];
  if (p.type[0] != '\0' && !fl_rare_fits(f, 1, y, plane_type_name(type, sizeof(type), p.type, true), kFlGold, tf))
    fl_rare_fits(f, 1, y, plane_type_name(type, sizeof(type), p.type, false), kFlGold, tf);
  y += f1_cell_h(tf) + (square ? 4 : 1);

  // What makes it stand out ("Biggest airliner") where it fits, else its
  // route or registration.
  const char *about = s.rare == FlRare::TYPE ? rare_type_line(p.type) : nullptr;
  if (about == nullptr || !fl_rare_fits(f, 1, y, about, kFlLight, F1Font::F8)) {
    char line[24];
    if (s.route != nullptr)
      snprintf(line, sizeof(line), "%.4s > %.4s", s.route->from, s.route->to);
    else
      snprintf(line, sizeof(line), "%s", strcmp(p.reg, label) != 0 ? p.reg : "");
    fl_rare_fits(f, 1, y, line, kFlLight, F1Font::F8);
  }

  // How high, and where to look: on two rows at 64 wide, else one, the words
  // in full where they fit.
  char alt[16], look[24], brief[12];
  alt_text(alt, sizeof(alt), p, s.metric);
  look_text(look, sizeof(look), p, true);
  look_text(brief, sizeof(brief), p, false);
  const int low = f.h - 9;
  if (small) {
    fl_sky_tight(alt);
    fl_rare_fits(f, 1, low - 9, alt, kFlWhite, F1Font::F8);
    fl_rare_fits(f, 1, low, brief, kFlCyan, F1Font::F8);
    return;
  }
  f1_text(f, 1, low, alt, kFlWhite);
  const int room = f.w - 2 - (1 + f1_text_w(alt, F1Font::F8) + 8);
  const char *where = f1_text_w(look, F1Font::F8) <= room ? look : brief;
  f1_text(f, f.w - 2, low, where, kFlCyan, F1Font::F8, F1Align::RIGHT);
}

}  // namespace espn
