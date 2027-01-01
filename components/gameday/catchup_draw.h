// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// What did I miss (catchup.h), drawn: the game as a line from kickoff to the
// end, a marker running along it, and each score as it gets there, ours
// above the line and theirs below. One picture for every panel size.
//
// Pure, with no ESPHome includes, so the host tests draw frames
// (tests/test_catchup.cpp). Whole numbers only, and nothing allocates.
#pragma once

#include "catchup.h"
#include "games_canvas.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif

namespace espn {

// Where things go on one size of screen.
struct CatchPlace {
  int logo, logo_y;           // the logos' size and top; one at each edge
  int num_x, num_y;           // our score's middle and top, theirs mirrored
  GamesNum num;
  int clock_y;
  GamesFont clock;
  int plus_y;                 // "+7" between the scores, -1 for nowhere
  int line_y, line_x;         // the line's middle, and how far it stays off the edges
  int up;                     // a touchdown mark's height
  int text_y;
  GamesFont text;
  bool two;                   // the words on two lines
};

inline CatchPlace catch_place(int w, int h) {
  if (w >= 192)
    return {38, 2, 64, 4, {17, 28, 4, 4, 3}, 1, GamesFont::F16, 20, 43, 6, 6, 52, GamesFont::F12, false};
  if (h >= 128)
    return {40, 16, 24, 62, {17, 28, 4, 4, 2}, 0, GamesFont::F16, 70, 102, 4, 7, 115, GamesFont::F12, false};
  if (w >= 128)
    return {26, 12, 45, 13, {13, 21, 3, 3, 2}, 0, GamesFont::F12, 20, 45, 4, 5, 56, GamesFont::F8, false};
  // Logos of 11: at 13, "Q2 10:51" between them touched both
  return {11, 1, 15, 16, {11, 15, 3, 3, 1}, 3, GamesFont::F8, 20, 38, 2, 4, 47, GamesFont::F8, true};
}

// Drops letters before `end` until s is no wider than room, or none are
// left there.
inline void catch_cut(char *s, size_t end, GamesFont f, int room) {
  while (end > 1 && games_text_w(s, f) > room) {
    memmove(s + end - 1, s + end, strlen(s + end) + 1);
    end--;
  }
}

// Where the name ends in catch_text's words: before the yards, "TD", or two
// words like "pick six".
inline size_t catch_name_end(const char *s) {
  for (const char *q = s; *q != '\0'; q++)
    if (*q == ' ' && q[1] >= '0' && q[1] <= '9')
      return (size_t) (q - s);
  const char *last = strrchr(s, ' ');
  if (last == nullptr)
    return strlen(s);
  if (strcmp(last, " TD") != 0)
    for (const char *q = last - 1; q > s; q--)
      if (*q == ' ')
        return (size_t) (q - s);
  return (size_t) (last - s);
}

inline void catch_words(GamesCanvas &c, const CatchPlace &p, const char *s, uint32_t rgb) {
  char a[kMissedText];
  snprintf(a, sizeof(a), "%s", s);
  const int lh = p.text == GamesFont::F12 ? 12 : 9, room = c.w - 2;
  if (p.two && games_text_w(a, p.text) > room) {
    // Break at the space nearest the middle that lets both halves fit: "Fletcher Jr." over "57 yd run"
    char *best = nullptr;
    int least = INT_MAX;
    for (char *q = a; *q != '\0'; q++) {
      if (*q != ' ')
        continue;
      *q = '\0';
      const int l = games_text_w(a, p.text), r = games_text_w(q + 1, p.text), wide = l > r ? l : r;
      *q = ' ';
      if (wide < least) {
        least = wide;
        best = q;
      }
    }
    if (best != nullptr) {
      *best = '\0';
      // "Valdes-Scantling" is wider than the panel by itself
      catch_cut(a, strlen(a), p.text, room);
      catch_cut(best + 1, strlen(best + 1), p.text, room);
      games_text(c, c.w / 2, p.text_y, a, rgb, p.text);
      games_text(c, c.w / 2, p.text_y + lh - 1, best + 1, rgb, p.text);
      return;
    }
  }
  catch_cut(a, catch_name_end(a), p.text, room);
  games_text(c, c.w / 2, p.text_y + (p.two ? lh / 2 : 0), a, rgb, p.text);
}

// The words at the clock's place. With no logo yet a team's abbreviation is
// there and can be wider than one ("ARMY" on 64x64): then the clock goes
// without its quarter, which the line below shows, and the title goes.
inline void catch_top(GamesCanvas &c, const CatchPlace &p, const Spot &spot, const char *s, uint32_t rgb,
                      GamesFont f) {
  int room = c.w / 2;  // either side of the middle
  for (int i = 0; i < 2; i++)
    if (c.w < 128 && spot.side[i].pic.px == nullptr) {
      const int half = c.w / 2 - 1 - games_text_w(spot.side[i].abbr, GamesFont::F8);
      room = half < room ? half : room;
    }
  auto fits = [&](const char *t) { return (games_text_w(t, f) + 1) / 2 <= room; };
  if (!fits(s)) {
    const char *time = strchr(s, ' ');
    if (time == nullptr || !fits(time + 1))
      return;
    s = time + 1;
  }
  games_text(c, c.w / 2, p.clock_y, s, rgb, f);
}

// The replay ms into it. logo: ours and theirs, px null for one not here yet.
inline void catch_draw(GamesCanvas &c, const CatchUp &u, uint32_t ms, const SpotPic (&logo)[2]) {
  c.fill(0, 0, c.w, c.h, 0);
  const CatchPlace p = catch_place(c.w, c.h);
  const CatchAt at = catch_at(u.n, ms);
  Spot spot;  // for the two colors, told apart
  for (int i = 0; i < 2; i++) {
    snprintf(spot.side[i].abbr, sizeof(spot.side[i].abbr), "%s", u.side[i].abbr);
    spot.side[i].rgb = u.side[i].rgb;
    spot.side[i].alt = u.side[i].alt;
    spot.side[i].pic = logo[i];
  }
  const GamesColors col = games_colors(spot, 224);

  // The score so far, counting up as a mark is reached
  const MissedScore *last = at.done > 0 ? &u.score[at.done - 1] : nullptr;
  int us = last == nullptr ? u.from_us : last->us, them = last == nullptr ? u.from_them : last->them;
  const uint32_t count = catch_count_ms(u.n, at.done);
  const bool fresh = last != nullptr && at.since < count;
  if (fresh) {
    // From its own points, not the mark before: ESPN can leave one out between
    const int was_us = us - (last->ours ? last->points : 0), was_them = them - (last->ours ? 0 : last->points);
    us = was_us + (us - was_us) * (int) at.since / (int) count;
    them = was_them + (them - was_them) * (int) at.since / (int) count;
  }
  if (at.ending && at.move == 256) {
    us = u.us;
    them = u.them;
  }

  // The line: play so far bright, the rest of the game dim, a tick at each
  // quarter
  const int x0 = p.line_x, wide = c.w - 2 * p.line_x - 1, span = catch_span(u);
  auto along = [&](int secs) { return x0 + wide * (secs > span ? span : secs) / span; };
  const int start = last == nullptr ? 0 : catch_secs(last->period, last->left);
  int to = start;
  if (at.done < u.n)
    to = catch_secs(u.score[at.done].period, u.score[at.done].left);
  else
    to = catch_secs(u.period, u.left);
  if (to < start)
    to = start;
  const int head_s = start + (to - start) * at.move / 256;
  const int head = along(head_s);
  for (int x = x0; x <= x0 + wide; x++)
    c.put(x, p.line_y, x <= head && !at.opening ? kGamesSoft : 0x303030);
  for (int s = 0; s <= span; s += 900)
    for (int d = -1; d <= 1; d++)
      c.put(along(s), p.line_y + d, along(s) <= head && !at.opening ? kGamesSoft : 0x484848);
  for (int i = 0; i < at.done; i++) {
    const MissedScore &s = u.score[i];
    const int x = along(catch_secs(s.period, s.left)), tall = s.points >= 6 ? p.up : p.up - 2;
    const bool now = i == at.done - 1 && at.since < 400 && at.since / 100 % 2 == 0;
    for (int d = 2; d < 2 + tall; d++)
      for (int k = 0; k < 2; k++)
        c.put(x + k, s.ours ? p.line_y - d : p.line_y + d, now ? kGamesWhite : col.side[s.ours ? 0 : 1]);
  }
  if (!at.opening)
    for (int d = -1; d <= 1; d++) {
      c.put(head, p.line_y + d, kGamesGold);
      c.put(head + 1, p.line_y + d, kGamesGold);
    }

  games_logo(c, c.w >= 128 ? 2 : 0, p.logo_y, spot.side[0], p.logo);
  games_logo(c, c.w - p.logo - (c.w >= 128 ? 2 : 0), p.logo_y, spot.side[1], p.logo);
  const uint32_t us_rgb = last != nullptr && last->ours && !at.ending ? (fresh ? kGamesWhite : col.side[0]) : kGamesSoft;
  const uint32_t them_rgb =
      last != nullptr && !last->ours && !at.ending ? (fresh ? kGamesWhite : col.side[1]) : kGamesSoft;
  games_number(c, p.num_x, p.num_y, us, p.num, us_rgb);
  games_number(c, c.w - p.num_x, p.num_y, them, p.num, them_rgb);

  char s[12];
  if (at.opening) {
    // The title, where the clock and the words will be
    const char *top = c.w >= 128 ? "WHAT YOU MISSED" : "MISSED";
    catch_top(c, p, spot, top, kGamesGold, c.w >= 192 ? GamesFont::F12 : p.clock);
    snprintf(s, sizeof(s), "%d score%s", u.n, u.n == 1 ? "" : "s");
    catch_words(c, p, s, kGamesSoft);
    return;
  }
  if (at.ending) {
    catch_clock(s, u.period, u.left);
    catch_top(c, p, spot, s, kGamesWhite, p.clock);
    catch_words(c, p, "LIVE", kGamesRed);
    return;
  }
  // The clock runs with the marker, and stops where the score was
  const bool stopped = at.move == 0 && last != nullptr;
  if (stopped) {
    catch_clock(s, last->period, last->left);
  } else {
    const int q = head_s / 900, left = 900 - head_s % 900;
    catch_clock(s, q + 1, left == 900 && q > 0 ? 900 : left);
  }
  catch_top(c, p, spot, s, stopped ? kGamesGold : kGamesGrey, p.clock);
  if (last == nullptr)
    return;
  const uint32_t rgb = col.side[last->ours ? 0 : 1];
  if (p.plus_y >= 0 && stopped) {
    snprintf(s, sizeof(s), "+%d", last->points);
    games_text(c, c.w / 2, p.plus_y, s, rgb, c.h >= 128 ? GamesFont::F16 : c.w >= 192 ? GamesFont::F12 : GamesFont::F8);
  }
  catch_words(c, p, last->text, rgb);
}

}  // namespace espn

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
