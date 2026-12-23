// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// The other Game Day panels on this network, for the device page's list
// (GET /gameday/panels, panels_near.cpp): the table of the ones that answered
// a search, this panel's own line for the list, and which web pages may ask
// for it. Pure, with no ESPHome includes, so the host tests compile it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "report.h"

namespace espn {

// Panels the table holds. One more takes the place of the one heard longest ago.
static constexpr int kPanelsMax = 24;
// ESPHome's longest device name, with its end. Names on the wire are letters,
// digits and hyphens (panel_name_ok).
static constexpr size_t kPanelName = 32;
// A search every kPanelsSearchMs while pages ask, which stops kPanelsAskMs
// after the last ask. Each is one question on the network and kPanelsWaitMs
// of listening.
static constexpr uint32_t kPanelsSearchMs = 15 * 1000;
static constexpr uint32_t kPanelsAskMs = 20 * 1000;
static constexpr uint32_t kPanelsWaitMs = 3 * 1000;
// The longest answer: this panel's texts at twice their size (json_escape),
// and kPanelsMax rows of about 80 bytes.
static constexpr size_t kPanelsJson = 3072;

struct PanelRow {
  char name[kPanelName];
  uint32_t ip;  // as four bytes, first one highest: 192.168.1.5 is 0xC0A80105. 0 for an empty row
  uint32_t heard_ms;
};

// This panel, as its own page and the other panels' pages show it.
struct PanelSelf {
  char name[kPanelName];
  char nick[33];      // "" until the owner names it
  char version[24];
  char update[24];    // the version ready to install, "" for none
  char page[24];      // what Showing has up: Scoreboard, Weather...
  char line[97];      // the game in a line, for the Scoreboard
  uint32_t ip;
  uint16_t w, h;
  bool on;            // Panel on
  bool dark;          // nothing on the screen: Panel on off, or the night's
  const char *teamup;  // Team up's choice (team_up_word), nullptr for off
  bool teamask;        // Team up was never answered here, so a page may offer it
};

struct PanelTable {
  PanelRow rows[kPanelsMax];
  uint32_t asked_ms;     // the last GET, 0 for none
  uint32_t searched_ms;  // the last search's start, 0 for none
  bool searching;
};

inline bool panel_name_ok(const char *s) {
  const size_t n = s == nullptr ? 0 : strnlen(s, kPanelName);
  if (n == 0 || n >= kPanelName)
    return false;
  for (size_t i = 0; i < n; i++) {
    const char c = s[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'))
      return false;
  }
  return true;
}

// A panel answered from ip. A known name moves to its new address, and a row
// that had the address under another name goes: the router gave it away.
inline void panel_heard(PanelTable &t, const char *name, uint32_t ip, uint32_t now) {
  if (!panel_name_ok(name) || ip == 0)
    return;
  PanelRow *into = nullptr;
  for (auto &r : t.rows) {
    if (r.ip == 0)
      continue;
    if (strcmp(r.name, name) == 0)
      into = &r;
    else if (r.ip == ip)
      r.ip = 0;
  }
  for (auto &r : t.rows)
    if (into == nullptr && r.ip == 0)
      into = &r;
  if (into == nullptr) {
    into = &t.rows[0];
    for (auto &r : t.rows)
      if (now - r.heard_ms > now - into->heard_ms)
        into = &r;
  }
  snprintf(into->name, sizeof(into->name), "%s", name);
  into->ip = ip;
  into->heard_ms = now;
}

// Whether to start a search now.
inline bool panels_search_due(const PanelTable &t, uint32_t now) {
  if (t.searching || t.asked_ms == 0 || now - t.asked_ms >= kPanelsAskMs)
    return false;
  return t.searched_ms == 0 || now - t.searched_ms >= kPanelsSearchMs;
}

// Whether a page should ask again soon: a search is on, or about to start.
inline bool panels_looking(const PanelTable &t, uint32_t now) { return t.searching || panels_search_due(t, now); }

// Copies text into a fixed field, cut between characters when it's too long.
inline void panel_text(char *out, size_t cap, const char *s) {
  size_t n = s == nullptr ? 0 : strlen(s);
  if (n >= cap) {
    n = cap - 1;
    while (n > 0 && ((unsigned char) s[n] & 0xC0) == 0x80)
      n--;
  }
  if (n > 0)
    memcpy(out, s, n);
  out[n] = '\0';
}

// The answer to GET /gameday/panels:
//   {"me":{"name","nick","ip","version","update","page","line","w","h","on","dark",
//          "teamup","teamask"},
//    "panels":[{"name","ip","age"}],"looking":true}
// age is the seconds since the panel last answered a search. Returns the
// length, or 0 when it doesn't fit cap.
inline size_t panels_json(char *out, size_t cap, const PanelSelf &me, const PanelTable &t, uint32_t now) {
  size_t w = 0;
  bool fits = true;
  auto put = [&](const char *s, size_t n) {
    if (w + n >= cap) {
      fits = false;
      return;
    }
    memcpy(out + w, s, n);
    w += n;
  };
  auto raw = [&](const char *s) { put(s, strlen(s)); };
  auto text = [&](const char *key, const char *s) {
    raw("\"");
    raw(key);
    raw("\":\"");
    if (w + 2 * strlen(s) >= cap)
      fits = false;
    else
      w += json_escape(out + w, cap - w, s, strlen(s));
    raw("\",");
  };
  char buf[104], addr[16];
  auto ip = [&](uint32_t a) {
    snprintf(addr, sizeof(addr), "%u.%u.%u.%u", (unsigned) (a >> 24), (unsigned) (a >> 16) & 255u,
             (unsigned) (a >> 8) & 255u, (unsigned) a & 255u);
  };
  raw("{\"me\":{");
  text("name", me.name);
  text("nick", me.nick);
  addr[0] = '\0';
  if (me.ip != 0)
    ip(me.ip);
  text("ip", addr);
  text("version", me.version);
  text("update", me.update);
  text("page", me.page);
  text("line", me.line);
  snprintf(buf, sizeof(buf), "\"w\":%u,\"h\":%u,\"on\":%s,\"dark\":%s,\"teamup\":\"%.5s\",\"teamask\":%s},\"panels\":[",
           (unsigned) me.w, (unsigned) me.h, me.on ? "true" : "false", me.dark ? "true" : "false",
           me.teamup != nullptr ? me.teamup : "off", me.teamask ? "true" : "false");
  raw(buf);
  bool first = true;
  for (const auto &r : t.rows) {
    if (r.ip == 0 || strcmp(r.name, me.name) == 0)
      continue;
    raw(first ? "{" : ",{");
    first = false;
    text("name", r.name);
    raw("\"ip\":\"");
    ip(r.ip);
    raw(addr);
    snprintf(buf, sizeof(buf), "\",\"age\":%u}", (unsigned) ((now - r.heard_ms) / 1000));
    raw(buf);
  }
  raw(panels_looking(t, now) ? "],\"looking\":true}" : "],\"looking\":false}");
  if (!fits)
    return 0;
  out[w] = '\0';
  return w;
}

// Whether a web page at this Origin is a page on the home network, so another
// panel's device page may read this one's line and switch it on or off, and a
// page on the internet may not. ESPHome refuses every other origin itself
// (web_server_base/origin.cpp, since 2026.12), so this is asked only for the
// routes in panels_near.cpp. At home: http:// at a private IPv4 address, a
// name with no dot, or a name under one of the home-only endings.
inline bool origin_at_home(const char *origin) {
  static const char kHttp[] = "http://";
  if (origin == nullptr || strncmp(origin, kHttp, sizeof(kHttp) - 1) != 0)
    return false;
  const char *host = origin + sizeof(kHttp) - 1;
  size_t n = strcspn(host, ":/?#@");
  if (n == 0 || (host[n] != '\0' && host[n] != ':'))
    return false;
  if (host[n] == ':') {  // a port, and nothing after it
    const char *port = host + n + 1;
    const size_t digits = strspn(port, "0123456789");
    if (digits == 0 || digits > 5 || port[digits] != '\0')
      return false;
  }
  for (size_t i = 0; i < n; i++) {
    const char c = host[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.'))
      return false;  // a browser sends the host in small letters
  }
  // Four numbers: an address, and it has to be a private one.
  unsigned part[4];
  int parts = 0;
  size_t i = 0;
  bool numbers = true;
  while (i < n && numbers) {
    const size_t d = strspn(host + i, "0123456789");
    if (d == 0 || d > 3 || parts == 4) {
      numbers = false;
      break;
    }
    unsigned v = 0;
    for (size_t k = 0; k < d; k++)
      v = v * 10 + (unsigned) (host[i + k] - '0');
    part[parts++] = v;
    i += d;
    if (i < n && host[i++] != '.')
      numbers = false;
  }
  if (numbers && parts == 4 && host[n - 1] != '.') {
    if (part[0] > 255 || part[1] > 255 || part[2] > 255 || part[3] > 255)
      return false;
    return part[0] == 10 || (part[0] == 172 && part[1] >= 16 && part[1] <= 31) ||
           (part[0] == 192 && part[1] == 168) || (part[0] == 169 && part[1] == 254) || part[0] == 127;
  }
  if (memchr(host, '.', n) == nullptr)
    return strspn(host, "0123456789") < n;  // "http://3232235777" is an address too
  static const char *const kHome[] = {".local", ".lan", ".home", ".home.arpa", ".internal"};
  for (const char *end : kHome) {
    const size_t e = strlen(end);
    if (n > e && strncmp(host + n - e, end, e) == 0)
      return true;
  }
  return false;
}

}  // namespace espn
