// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
#pragma once

// What the hotspot setup page shows once Save is tapped (GET /wifisave,
// answered by GamedayComponent in place of ESPHome's bare "Saved.
// Connecting..."). It ends with one big button to the panel's own page, so
// nobody types the address.
//
// The button can only name the panel's .local address. The panel learns its
// IP on the home network as it joins, and ESPHome takes the hotspot down in
// that same moment, so the phone never hears the IP from here. The phone
// leaves the hotspot then and goes back to a Wi-Fi it knows. A tap before it
// is back on the home network gets the browser's own "can't open" page, so
// the page says to wait for that and names the panel's QR code (the panel's
// page by IP, pages/boot.yaml) as the other way in.
//
// No outside files: the phone has no internet on the hotspot.

#include <string>

namespace espn {

inline void hotspot_html_escape(std::string &out, const std::string &s) {
  for (char c : s) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c;
    }
  }
}

// ssid: the network just saved. host: the panel's hostname, gameday-2f6a70.
inline std::string hotspot_saved_page(const std::string &ssid, const std::string &host) {
  std::string net;
  hotspot_html_escape(net, ssid.empty() ? std::string("your Wi-Fi") : ssid);
  std::string h;
  hotspot_html_escape(h, host);
  std::string p;
  p.reserve(1400);
  p += "<!doctype html><html lang=en><head><meta charset=utf-8>"
       "<meta name=viewport content=\"width=device-width,initial-scale=1\"><title>Game Day</title><style>"
       "body{margin:0;padding:28px 18px;background:#0b0f14;color:#e8ecf1;font:17px/1.45 system-ui,sans-serif;"
       "text-align:center}h1{font-size:26px;margin:8px 0 12px}p{color:#b0b8c4;margin:0 auto 14px;max-width:340px}"
       "b{color:#e8ecf1}a.go{display:block;margin:26px auto;max-width:340px;padding:18px 12px;border-radius:14px;"
       "background:#ffd000;color:#000;font-size:21px;font-weight:700;text-decoration:none}"
       "</style></head><body><h1>Saved</h1><p>Your scoreboard is joining <b>";
  p += net;
  p += "</b>. It shows <b>Connected</b> when it's on.</p><a class=go href=\"http://";
  p += h;
  p += ".local/\">Open my scoreboard</a><p>If it doesn't open, wait until your phone is back on <b>";
  p += net;
  p += "</b> and tap it again. Or scan the code on the scoreboard with your phone's camera.</p></body></html>";
  return p;
}

}  // namespace espn
