// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Grocery list: what the house is out of, typed on anybody's phone (POST
// /gameday/groceries, the device page's Grocery list card) or sent by Home
// Assistant, and shown on the panel between games or with a WiZmote button
// set to it. What is still to buy stands first and what is crossed off after
// it, in the order each was added. groceries_draw.h draws it and
// groceries_screen.cpp puts it on the panel. Pure, with no ESPHome includes,
// so the host tests compile it directly.
#pragma once

#include "keep_score.h"

namespace espn {

constexpr int kGroceryMax = 40;
constexpr size_t kGroceryTextMax = 20;  // letters in an item
constexpr uint32_t kGroceryPageMs = 5000;
constexpr uint32_t kGroceryShowMs = 10000;  // a press's, from the last one
constexpr int kGroceryEveryMin = 3;         // its turn between games

struct GroceryItem {
  uint16_t id{0};  // from 1, never used again while the list has anything on it
  uint8_t done{0};
  char text[kGroceryTextMax + 1]{};
};

// Saved in flash: keep its size, use the spare bytes.
struct Groceries {
  uint8_t count{0};
  uint8_t spare{0};
  uint16_t next_id{1};
  char title[kKeepNameMax + 1]{};
  uint8_t spare2[5]{};
  GroceryItem items[kGroceryMax]{};
};
static_assert(sizeof(GroceryItem) == 24, "GroceryItem is part of Groceries, which is saved in flash");
static_assert(sizeof(Groceries) == 980,
              "Groceries is saved in flash: a new size needs a new preference key or a migration, not a new number");

inline void grocery_defaults(Groceries &g) {
  g = Groceries{};
  snprintf(g.title, sizeof(g.title), "GROCERIES");
}

inline bool grocery_valid(const Groceries &g) {
  if (g.count > kGroceryMax || g.next_id == 0 || g.title[0] == '\0' || g.title[kKeepNameMax] != '\0')
    return false;
  for (int i = 0; i < g.count; i++)
    if (g.items[i].id == 0 || g.items[i].done > 1 || g.items[i].text[0] == '\0' || g.items[i].text[kGroceryTextMax] != '\0')
      return false;
  return true;
}

inline int grocery_left(const Groceries &g) {
  int n = 0;
  for (int i = 0; i < g.count; i++)
    n += !g.items[i].done;
  return n;
}

// The item in the place it shows: what is left first, then what is crossed off.
inline const GroceryItem *grocery_shown(const Groceries &g, int place) {
  for (int done = 0; done < 2; done++)
    for (int i = 0; i < g.count; i++)
      if (g.items[i].done == done && place-- == 0)
        return &g.items[i];
  return nullptr;
}

// Pages of `rows` it takes to show everything that is left, at least one.
inline int grocery_pages(const Groceries &g, int rows) {
  const int left = grocery_left(g);
  return left <= rows ? 1 : (left + rows - 1) / rows;
}

// ---- What a phone sends ----

// One item's text, from s to end, as the panel can draw it: its fonts have
// ASCII only, so an accented letter loses its accent, a phone's curly
// apostrophe is straight, and anything else is left out. Runs of spaces are
// one. Cut at kGroceryTextMax letters. False when nothing is left.
inline bool grocery_clean(char *out, const char *s, const char *end) {
  // U+00C0 to U+00FF
  static const char kLatin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
  size_t n = 0;
  for (; s < end && n < kGroceryTextMax; s++) {
    const uint8_t c = (uint8_t) *s;
    char put = 0;
    if (c >= 0x20 && c <= 0x7E) {
      put = (char) c;
    } else if (c == '\t') {
      put = ' ';
    } else if (c == 0xC3 && s + 1 < end && ((uint8_t) s[1] & 0xC0) == 0x80) {
      put = kLatin[(uint8_t) *++s & 0x3F];
    } else if (c == 0xE2 && s + 2 < end && (uint8_t) s[1] == 0x80 && ((uint8_t) s[2] == 0x98 || (uint8_t) s[2] == 0x99)) {
      put = '\'';
      s += 2;
    }
    if (put == 0 || (put == ' ' && (n == 0 || out[n - 1] == ' ')))
      continue;
    out[n++] = put;
  }
  while (n > 0 && out[n - 1] == ' ')
    n--;
  out[n] = '\0';
  return n > 0;
}

inline bool grocery_same(const char *a, const char *b) {
  auto low = [](char c) { return c >= 'A' && c <= 'Z' ? (char) (c + 32) : c; };
  for (; *a != '\0' && low(*a) == low(*b); a++, b++) {
  }
  return low(*a) == low(*b);
}

inline void grocery_remove(Groceries &g, int i) {
  memmove(&g.items[i], &g.items[i + 1], (size_t) (g.count - i - 1) * sizeof(GroceryItem));
  g.items[--g.count] = GroceryItem{};
}

// Adds each line of text, and each part of a line between commas. One that is
// on the list already isn't added twice: it comes back if it was crossed off.
// With no room for another, the oldest one crossed off makes way.
// Null when it did, else why not; what fit before that stays added.
inline const char *grocery_add(Groceries &g, const char *text) {
  bool any = false;
  for (const char *s = text; *s != '\0';) {
    const char *end = s + strcspn(s, ",\r\n");
    char item[kGroceryTextMax + 1];
    if (grocery_clean(item, s, end)) {
      any = true;
      int at = 0;
      while (at < g.count && !grocery_same(g.items[at].text, item))
        at++;
      if (at < g.count) {
        g.items[at].done = 0;
      } else {
        for (int i = 0; g.count == kGroceryMax && i < g.count; i++)
          if (g.items[i].done) {
            grocery_remove(g, i);
            break;
          }
        if (g.count == kGroceryMax)
          return "The list is full. It holds 40.";
        GroceryItem &n = g.items[g.count++];
        n = GroceryItem{};
        n.id = g.next_id;
        g.next_id = g.next_id == 0xFFFF ? 1 : (uint16_t) (g.next_id + 1);
        memcpy(n.text, item, strlen(item));  // over zeros, so equal lists are equal bytes
      }
    }
    s = *end == '\0' ? end : end + 1;
  }
  return any ? nullptr : "Type something to add.";
}

struct GroceryArgs {
  const char *act{nullptr};  // do=
  const char *text{nullptr}, *id{nullptr}, *title{nullptr};
};

// Does what a POST asks. Null when it did, else why not, in words the owner
// can be shown. A refused request changes nothing.
//   do=add     text=, one item or several by lines or commas
//   do=set     the whole list from text=, for a list kept somewhere else; one
//              that stays keeps its id, and an empty text= empties it
//   do=done, undo, remove   id=
//   do=clear   takes the crossed off ones away
//   do=title   title=, what the bar says
//   do=show    puts it on the panel (show comes back true)
inline const char *grocery_request(Groceries &g, const GroceryArgs &a, bool &show) {
  show = false;
  const char *act = a.act == nullptr ? "" : a.act;
  auto is = [act](const char *s) { return strcmp(act, s) == 0; };
  if (is("show")) {
    show = true;
    return nullptr;
  }
  if (is("clear")) {
    for (int i = g.count - 1; i >= 0; i--)
      if (g.items[i].done)
        grocery_remove(g, i);
    return nullptr;
  }
  if (is("title")) {
    if (a.title == nullptr)
      return "title is required";
    keep_name(g.title, a.title);
    return nullptr;
  }
  if (is("done") || is("undo") || is("remove")) {
    int id = 0, at = 0;
    if (!keep_int(a.id, 1, 0xFFFF, id))
      return "id is required";
    while (at < g.count && g.items[at].id != id)
      at++;
    if (at == g.count)
      return "That isn't on the list any more.";
    if (is("remove"))
      grocery_remove(g, at);
    else
      g.items[at].done = is("done") ? 1 : 0;
    return nullptr;
  }
  return act[0] == '\0' ? "do is required" : "unknown do";
}

// add and set work on a copy, which the caller keeps in PSRAM (it is about a
// kilobyte): now is the list as it is, and scratch what it becomes.
inline bool grocery_adds(const char *act) { return act != nullptr && (strcmp(act, "add") == 0 || strcmp(act, "set") == 0); }
inline const char *grocery_change(const Groceries &now, Groceries &scratch, const GroceryArgs &a) {
  scratch = now;
  const char *text = a.text == nullptr ? "" : a.text;
  if (strcmp(a.act, "add") == 0)
    return grocery_add(scratch, text);
  scratch.count = 0;
  for (GroceryItem &i : scratch.items)
    i = GroceryItem{};
  const char *why = grocery_add(scratch, text);
  if (why != nullptr && scratch.count != 0)
    return why;  // too many; nothing at all is an empty list
  for (int i = 0; i < scratch.count; i++)
    for (int j = 0; j < now.count; j++)
      if (grocery_same(scratch.items[i].text, now.items[j].text)) {
        scratch.items[i].id = now.items[j].id;
        scratch.items[i].done = now.items[j].done;
      }
  return nullptr;
}

// Changes when the list does, so a page knows when to read it again.
inline uint32_t grocery_rev(const Groceries &g) {
  uint32_t k = 2166136261u;
  const uint8_t *p = reinterpret_cast<const uint8_t *>(&g);
  for (size_t i = 0; i < sizeof(g); i++)
    k = (k ^ p[i]) * 16777619u;
  return k & 0x7FFFFFFF;
}

// "groceries" in /gameday/state: the list itself is /gameday/groceries's.
// The name is in it so the page needn't read an empty list to show one.
constexpr size_t kGroceryStateMax = 112;
inline void grocery_state_json(char *out, size_t size, const Groceries &g) {
  char name[2 * sizeof(g.title)];
  size_t n = 0;
  for (const char *s = g.title; *s != '\0'; s++) {
    if (*s == '"' || *s == '\\')
      name[n++] = '\\';
    name[n++] = *s;
  }
  name[n] = '\0';
  snprintf(out, size, "{\"title\":\"%s\",\"count\":%u,\"left\":%d,\"rev\":%u}", name, (unsigned) g.count,
           grocery_left(g), (unsigned) grocery_rev(g));
}

// GET /gameday/groceries and every POST's answer, in the order it shows. A
// text can hold a quote or a backslash, the only two of its letters JSON
// escapes. 81 bytes an item at most.
constexpr size_t kGroceryJsonMax = kGroceryMax * 84 + 160;
inline size_t grocery_json(char *out, size_t size, const Groceries &g) {
  size_t n = 0;
  auto put = [&](const char *s) {
    while (*s != '\0' && n + 1 < size)
      out[n++] = *s++;
  };
  auto text = [&](const char *s) {
    put("\"");
    for (; *s != '\0'; s++) {
      const char c[3] = {*s == '"' || *s == '\\' ? '\\' : *s, *s == '"' || *s == '\\' ? *s : '\0', '\0'};
      put(c);
    }
    put("\"");
  };
  char b[48];
  put("{\"title\":");
  text(g.title);
  snprintf(b, sizeof(b), ",\"left\":%d,\"max\":%d,\"rev\":%u,\"items\":[", grocery_left(g), kGroceryMax, (unsigned) grocery_rev(g));
  put(b);
  for (int i = 0; i < g.count; i++) {
    const GroceryItem *it = grocery_shown(g, i);
    snprintf(b, sizeof(b), "%s{\"id\":%u,\"done\":%s,\"text\":", i == 0 ? "" : ",", (unsigned) it->id, it->done ? "true" : "false");
    put(b);
    text(it->text);
    put("}");
  }
  put("]}");
  out[n] = '\0';
  return n;
}

}  // namespace espn
