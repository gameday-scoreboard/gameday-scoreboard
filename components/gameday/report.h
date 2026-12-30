// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// Pieces of the problem report (GET /gameday/report, gameday.cpp): the
// scrubbers that take what would name the owner's home out of the log lines
// before they leave the panel, the JSON string escaper, and the writer that
// fills the reply's fixed buffer. None of them allocate or make text longer
// than the room given. Pure, so the host tests build them
// (tests/test_report.cpp).
//
// The scrubbers work in place and never make the text longer:
//   - each Wi-Fi network name given: "<wifi>", or as many '*' as a name
//     under 6 bytes has; names under 3 bytes are left, since they would
//     match ordinary words
//   - any name in ESPHome's ssid='...': the same, whatever the name
//   - IPv4 addresses: "x.x.x.x"
//   - MAC and BSSID addresses (aa:bb:cc:dd:ee:ff): "<mac>"
//   - http and https links to any host but ESPN's (espn.com, espncdn.com
//     and their subdomains, nothing touching the name): "<url>". That covers the weather lookup with
//     the owner's town in it, the message list and the webhook. What touches
//     such a link, a closing quote say, goes with it.

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace espn {

namespace report_detail {

inline bool is_digit(char c) { return c >= '0' && c <= '9'; }
inline bool is_hex(char c) { return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
inline bool is_alnum(char c) { return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
inline char lower(char c) { return c >= 'A' && c <= 'Z' ? (char) (c - 'A' + 'a') : c; }

inline bool starts_with_ci(const char *s, size_t len, const char *prefix) {
  const size_t n = strlen(prefix);
  if (len < n)
    return false;
  for (size_t i = 0; i < n; i++)
    if (lower(s[i]) != prefix[i])
      return false;
  return true;
}

// host equals domain or ends with "." + domain, ignoring case.
inline bool host_is(const char *host, size_t n, const char *domain) {
  const size_t d = strlen(domain);
  if (n < d)
    return false;
  for (size_t i = 0; i < d; i++)
    if (lower(host[n - d + i]) != domain[i])
      return false;
  return n == d || host[n - d - 1] == '.';
}

// A link ends only at a byte no saved address can hold (msg_url_ok, hook_url_ok): a space or a control
// character. Quotes and < > are allowed in one, and scrub_name() writes "<wifi>" into one whose host is the
// network's name, so stopping there left the rest of the address, a sharing key too, in the report.
inline bool url_stop(char c) { return (unsigned char) c <= 0x20 || c == 0x7F; }
inline bool quote_mark(char c) { return c == '"' || c == '\'' || c == '<' || c == '>'; }

// Length of "http://" or "https://" at s, 0 for neither.
inline size_t scheme_at(const char *s, size_t len) {
  return starts_with_ci(s, len, "http://") ? 7 : starts_with_ci(s, len, "https://") ? 8 : 0;
}

// Length of the http or https link at s, 0 for none. *keep: an ESPN host.
inline size_t url_at(const char *s, size_t len, bool *keep) {
  const size_t scheme = scheme_at(s, len);
  if (scheme == 0)
    return 0;
  size_t end = scheme;
  while (end < len && !url_stop(s[end]))
    end++;
  size_t host_end = scheme;
  while (host_end < end && s[host_end] != '/' && s[host_end] != ':' && s[host_end] != '?' && s[host_end] != '#')
    host_end++;
  const char *host = s + scheme;
  const size_t hn = host_end - scheme;
  *keep = hn > 0 && (host_is(host, hn, "espn.com") || host_is(host, hn, "espncdn.com"));
  // Only a plain host counts, and not a login before the real one (http://espn.com:pw@example.net/)
  for (size_t i = 0; i < hn && *keep; i++)
    *keep = is_alnum(host[i]) || host[i] == '.' || host[i] == '-';
  for (size_t i = scheme; i < end && s[i] != '/' && *keep; i++)
    *keep = s[i] != '@';
  if (*keep) {
    // An ESPN link stays, so it ends at a quote: what follows is still looked at.
    for (size_t i = host_end; i < end; i++)
      if (quote_mark(s[i]))
        return i;
  }
  return end;
}

// Length of the IPv4 address at s, 0 for none. Each part 0 to 255, and not
// followed by more digits or another dotted part (a version like 2026.11.7
// has three parts; 1.2.3.4.5 is not an address).
inline size_t ipv4_at(const char *s, size_t len) {
  size_t i = 0;
  for (int part = 0; part < 4; part++) {
    if (part > 0) {
      if (i >= len || s[i] != '.')
        return 0;
      i++;
    }
    size_t digits = 0;
    unsigned v = 0;
    while (i < len && is_digit(s[i]) && digits < 4) {
      v = v * 10 + (unsigned) (s[i] - '0');
      i++;
      digits++;
    }
    if (digits == 0 || digits > 3 || v > 255)
      return 0;
  }
  if (i < len && (is_alnum(s[i]) || (s[i] == '.' && i + 1 < len && is_digit(s[i + 1]))))
    return 0;
  return i;
}

// Length of the MAC address at s (six hex pairs joined by ':'), 0 for none.
inline size_t mac_at(const char *s, size_t len) {
  if (len < 17)
    return 0;
  for (size_t i = 0; i < 17; i++) {
    if (i % 3 == 2) {
      if (s[i] != ':')
        return 0;
    } else if (!is_hex(s[i])) {
      return 0;
    }
  }
  if (len > 17 && (is_hex(s[17]) || s[17] == ':'))
    return 0;
  return 17;
}

// Nothing that could be the middle of a number, word or address before s[at].
inline bool starts_token(const char *s, size_t at) {
  if (at == 0)
    return true;
  const char c = s[at - 1];
  return !is_alnum(c) && c != '.' && c != ':';
}

// ESPHome's Wi-Fi warnings name the network as ssid='...' (wifi_component's
// "Disconnected ssid='%.*s' bssid=... reason='...'"), a network that may be
// neither saved nor seen lately, so no name list catches it. When s starts
// with ssid=' this is the length of the name after it, ending at "' bssid=",
// "' reason=" (a name can hold a quote), else the next quote or the line's end.
// *name_at is where the name starts. 0 when s isn't one.
inline size_t ssid_at(const char *s, size_t len, size_t *name_at) {
  static constexpr char KEY[] = "ssid='";
  static constexpr size_t K = sizeof(KEY) - 1;
  if (len < K || memcmp(s, KEY, K) != 0)
    return 0;
  size_t line = K;
  while (line < len && s[line] != '\n')
    line++;
  size_t quote = line;
  for (size_t i = K; i < line; i++) {
    if (s[i] != '\'')
      continue;
    if (quote == line)
      quote = i;
    if ((line - i >= 8 && memcmp(s + i, "' bssid=", 8) == 0) || (line - i >= 9 && memcmp(s + i, "' reason=", 9) == 0)) {
      quote = i;
      break;
    }
  }
  *name_at = K;
  return quote - K;
}

}  // namespace report_detail

// Replaces each copy of name in s[0, len), except one that runs into a link's
// "http://": scrub_patterns() finds the link by it, and takes it out whole.
// Right after ssid=' the name is a name whatever it looks like: one such as
// http://x' bssid=Home would otherwise be cut at its own "' bssid=".
// Returns the new length.
inline size_t scrub_name(char *s, size_t len, const char *name) {
  if (s == nullptr || name == nullptr)
    return len;
  const size_t n = strlen(name);
  if (n < 3 || n > len)
    return len;
  size_t w = 0, r = 0;
  while (r < len) {
    // What was copied last: s[r - 6] itself may be written over by now
    const bool named = w >= 6 && memcmp(s + w - 6, "ssid='", 6) == 0 && r + n <= len && memcmp(s + r, name, n) == 0 &&
                       (r + n == len || s[r + n] == '\'');
    const size_t scheme = named ? 0 : report_detail::scheme_at(s + r, len - r);
    if (scheme > 0) {
      memmove(s + w, s + r, scheme);
      w += scheme;
      r += scheme;
      continue;
    }
    bool found = named || (r + n <= len && memcmp(s + r, name, n) == 0);
    for (size_t i = 1; i < n && found && !named; i++)
      found = report_detail::scheme_at(s + r + i, len - r - i) == 0;
    if (found) {
      if (n >= 6) {
        memcpy(s + w, "<wifi>", 6);
        w += 6;
      } else {
        memset(s + w, '*', n);
        w += n;
      }
      r += n;
      continue;
    }
    s[w++] = s[r++];
  }
  return w;
}

// scrub_name() for each name in a list, the longest first: with "Home" taken out
// before "Home' bssid=Loft", the second one's end would stay. each(f) calls
// f(const char *) with every name, and is called once for each length.
template<typename F> inline size_t scrub_names(char *s, size_t len, F each) {
  for (size_t n = 32; n >= 3; n--) {  // an SSID is 32 bytes at most
    each([&](const char *name) {
      if (name != nullptr && strlen(name) == n)
        len = scrub_name(s, len, name);
    });
  }
  return len;
}

// Takes addresses and links out of s[0, len). Returns the new length.
inline size_t scrub_patterns(char *s, size_t len) {
  using namespace report_detail;
  if (s == nullptr)
    return 0;
  size_t w = 0, r = 0;
  while (r < len) {
    bool keep = false;
    size_t m = url_at(s + r, len - r, &keep);
    if (m > 0) {
      if (keep) {
        memmove(s + w, s + r, m);
        w += m;
      } else {
        memcpy(s + w, "<url>", 5);
        w += 5;
      }
      r += m;
      continue;
    }
    if (starts_token(s, r)) {
      size_t name_at = 0;
      if ((m = ssid_at(s + r, len - r, &name_at)) > 0) {
        memmove(s + w, s + r, name_at);
        w += name_at;
        if (m >= 6) {
          memcpy(s + w, "<wifi>", 6);
          w += 6;
        } else {
          memset(s + w, '*', m);
          w += m;
        }
        r += name_at + m;
        continue;
      }
      if ((m = mac_at(s + r, len - r)) > 0) {
        memcpy(s + w, "<mac>", 5);
        w += 5;
        r += m;
        continue;
      }
      if ((m = ipv4_at(s + r, len - r)) > 0) {
        memcpy(s + w, "x.x.x.x", 7);
        w += 7;
        r += m;
        continue;
      }
    }
    s[w++] = s[r++];
  }
  return w;
}

// Length of the valid UTF-8 sequence at s, 0 when it isn't one.
inline size_t utf8_at(const unsigned char *s, size_t len) {
  const unsigned char c = s[0];
  if (c < 0x80)
    return 1;
  size_t n;
  unsigned char lo = 0x80, hi = 0xBF;
  if (c >= 0xC2 && c <= 0xDF) {
    n = 2;
  } else if (c >= 0xE0 && c <= 0xEF) {
    n = 3;
    if (c == 0xE0)
      lo = 0xA0;
    if (c == 0xED)
      hi = 0x9F;  // no surrogates
  } else if (c >= 0xF0 && c <= 0xF4) {
    n = 4;
    if (c == 0xF0)
      lo = 0x90;
    if (c == 0xF4)
      hi = 0x8F;
  } else {
    return 0;
  }
  if (len < n || s[1] < lo || s[1] > hi)
    return 0;
  for (size_t i = 2; i < n; i++)
    if (s[i] < 0x80 || s[i] > 0xBF)
      return 0;
  return n;
}

// Writes s[0, len) as the inside of a JSON string to out, at most cap bytes,
// never splitting an escape or a character. '"', '\\', newline and tab are
// escaped; other control bytes and bytes that aren't UTF-8 become '?'. So the
// output is at most twice the input. Returns the bytes written.
inline size_t json_escape(char *out, size_t cap, const char *s, size_t len) {
  size_t w = 0, r = 0;
  const auto *u = reinterpret_cast<const unsigned char *>(s);
  while (r < len) {
    const unsigned char c = u[r];
    char esc = 0;
    if (c == '"' || c == '\\')
      esc = (char) c;
    else if (c == '\n')
      esc = 'n';
    else if (c == '\t')
      esc = 't';
    if (esc != 0) {
      if (w + 2 > cap)
        break;
      out[w++] = '\\';
      out[w++] = esc;
      r++;
      continue;
    }
    if (c < 0x20 || c == 0x7F) {
      if (w + 1 > cap)
        break;
      out[w++] = '?';
      r++;
      continue;
    }
    const size_t n = utf8_at(u + r, len - r);
    if (n == 0) {
      if (w + 1 > cap)
        break;
      out[w++] = '?';
      r++;
      continue;
    }
    if (w + n > cap)
      break;
    memcpy(out + w, s + r, n);
    w += n;
    r += n;
  }
  return w;
}

// Fills a fixed buffer, keeping one byte for the closing NUL. Once anything
// doesn't fit, ok() stays false and nothing more is written.
class ReportWriter {
 public:
  ReportWriter(char *buf, size_t cap) : buf_(buf), cap_(cap > 0 ? cap - 1 : 0) {
    if (cap > 0)
      buf[0] = '\0';
  }
  void add(const char *s, size_t n) {
    if (!this->ok_ || n > this->cap_ - this->len_) {
      this->ok_ = false;
      return;
    }
    memcpy(this->buf_ + this->len_, s, n);
    this->len_ += n;
    this->buf_[this->len_] = '\0';
  }
  void add(const char *s) { this->add(s, strlen(s)); }
  // s escaped for the inside of a JSON string.
  void add_escaped(const char *s, size_t n) {
    if (!this->ok_)
      return;
    if (escaped_size(s, n) > this->cap_ - this->len_) {
      this->ok_ = false;
      return;
    }
    this->len_ += json_escape(this->buf_ + this->len_, this->cap_ - this->len_, s, n);
    this->buf_[this->len_] = '\0';
  }
  void addf(const char *fmt, ...) __attribute__((format(printf, 2, 3))) {
    if (!this->ok_)
      return;
    const size_t room = this->cap_ - this->len_;
    va_list args;
    va_start(args, fmt);
    const int n = vsnprintf(this->buf_ + this->len_, room + 1, fmt, args);
    va_end(args);
    if (n < 0 || (size_t) n > room) {
      this->buf_[this->len_] = '\0';
      this->ok_ = false;
      return;
    }
    this->len_ += (size_t) n;
  }
  bool ok() const { return this->ok_; }
  size_t size() const { return this->len_; }
  const char *c_str() const { return this->buf_; }

  // What json_escape writes for s[0, len) given all the room it wants.
  static size_t escaped_size(const char *s, size_t len) {
    size_t n = 0, r = 0;
    const auto *u = reinterpret_cast<const unsigned char *>(s);
    while (r < len) {
      const unsigned char c = u[r];
      if (c == '"' || c == '\\' || c == '\n' || c == '\t') {
        n += 2;
        r++;
      } else if (c < 0x20 || c == 0x7F) {
        n++;
        r++;
      } else {
        const size_t k = utf8_at(u + r, len - r);
        n += k == 0 ? 1 : k;
        r += k == 0 ? 1 : k;
      }
    }
    return n;
  }

 private:
  char *buf_;
  size_t cap_;  // the room for text, the NUL not counted
  size_t len_{0};
  bool ok_{true};
};

}  // namespace espn
