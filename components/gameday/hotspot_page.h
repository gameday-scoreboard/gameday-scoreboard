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

#include <cstdint>
#include <string>

namespace espn {

template<typename Str> inline void hotspot_html_escape(Str &out, const char *s) {
  for (; *s != '\0'; s++) {
    switch (*s) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += *s;
    }
  }
}

// It doesn't say the network is saved: a new panel keeps it only once it has
// joined it (saved_networks.cpp, hotspot_save()).
// ssid: the network typed. host: the panel's hostname, gameday-2f6a70.
inline std::string hotspot_saved_page(const std::string &ssid, const std::string &host) {
  std::string net;
  hotspot_html_escape(net, ssid.empty() ? "your Wi-Fi" : ssid.c_str());
  std::string h;
  hotspot_html_escape(h, host.c_str());
  std::string p;
  p.reserve(1400);
  p += "<!doctype html><html lang=en><head><meta charset=utf-8>"
       "<meta name=viewport content=\"width=device-width,initial-scale=1\"><title>Game Day</title><style>"
       "body{margin:0;padding:28px 18px;background:#0b0f14;color:#e8ecf1;font:17px/1.45 system-ui,sans-serif;"
       "text-align:center}h1{font-size:26px;margin:8px 0 12px}p{color:#b0b8c4;margin:0 auto 14px;max-width:340px}"
       "b{color:#e8ecf1}a.go{display:block;margin:26px auto;max-width:340px;padding:18px 12px;border-radius:14px;"
       "background:#ffd000;color:#000;font-size:21px;font-weight:700;text-decoration:none}"
       "</style></head><body><h1>Joining</h1><p>Your scoreboard is joining <b>";
  p += net;
  p += "</b>. Keep it plugged in until it shows <b>Connected</b>.</p><a class=go href=\"http://";
  p += h;
  p += ".local/\">Open my scoreboard</a><p>If it doesn't open, wait until your phone is back on <b>";
  p += net;
  p += "</b> and tap it again. Or scan the code on the scoreboard with your phone's camera.</p></body></html>";
  return p;
}

// Fix mode: the page a panel with a saved network shows on its hotspot while it
// can't get back on (hotspot_save.cpp). It asks for that network's password,
// then stays open while the panel tries it and ends on "Back on <network>", or
// comes back to the form with "Couldn't join <network>". The words are listed
// in docs/wiki/src/content/docs/help/panel-messages.md.
//
// Links and requests name the hotspot's own address. Save's is relative: the
// panel takes a Save only from a page at the address it was sent to
// (site_guard.h, sent_by_own_page).

enum class FixReason : uint8_t { UNKNOWN, NOT_SEEN, JOIN_FAILS, DIDNT_JOIN };

// What the hotspot's handler answers a request it took with. save: the
// request is the page's Save. portal: the captive portal is up. fix: the
// request is a page of a panel that lost its saved network. A Save never gets
// PORTAL_PAGE: the captive portal's own handler would save it without asking
// where it came from. With the portal closed a Save gets the page of a panel
// that just joined, else SAVE, which refuses it.
enum class HotspotAnswer : uint8_t { SAVE, FIX_PAGE, PORTAL_PAGE };
inline HotspotAnswer hotspot_answer(bool save, bool portal, bool fix) {
  if (save && (portal || !fix))
    return HotspotAnswer::SAVE;
  return fix ? HotspotAnswer::FIX_PAGE : HotspotAnswer::PORTAL_PAGE;
}

static constexpr char HOTSPOT_HOME_URL[] = "http://192.168.4.1/";
static constexpr char HOTSPOT_FORM_URL[] = "http://192.168.4.1/wifi";
static constexpr char HOTSPOT_LIST_URL[] = "http://192.168.4.1/wifi?list";
static constexpr char HOTSPOT_TRY_URL[] = "http://192.168.4.1/wifitry";

// Room for either page with the longest name escaped.
static constexpr size_t HOTSPOT_PAGE_MAX = 3584;

// Str is a string kept in PSRAM on the panel (PsString), std::string in the
// host tests.
template<typename Str> inline void hotspot_page_head(Str &p) {
  p += "<!doctype html><html lang=en><head><meta charset=utf-8>"
       "<meta name=viewport content=\"width=device-width,initial-scale=1\"><title>Game Day</title><style>"
       "body{margin:0;padding:28px 18px;background:#0b0f14;color:#e8ecf1;font:17px/1.45 system-ui,sans-serif;"
       "text-align:center}h1{font-size:26px;margin:8px 0 12px;overflow-wrap:anywhere}"
       "p{color:#b0b8c4;margin:0 auto 14px;max-width:340px}b,p.why{color:#e8ecf1}form,a.go{max-width:340px;"
       "margin:26px auto}input[name=psk],button,a.go{display:block;box-sizing:border-box;width:100%;"
       "padding:18px 12px;border-radius:14px;border:0;font:inherit}input[name=psk]{background:#1b222b;"
       "color:#e8ecf1;border:1px solid #4a5563}label{display:block;margin:14px 0 20px}"
       "button,a.go{background:#ffd000;color:#000;font-size:21px;font-weight:700;text-decoration:none}"
       "a.other{color:#ffd000}</style></head><body>";
}

template<typename Str> inline void hotspot_fix_form(Str &p, const char *ssid, FixReason why) {
  hotspot_page_head(p);
  if (why == FixReason::NOT_SEEN) {
    p += "<p class=why>Your router looks off, the panel rejoins by itself.</p>";
  } else if (why == FixReason::JOIN_FAILS) {
    p += "<p class=why>Wi-Fi password changed?</p>";
  } else if (why == FixReason::DIDNT_JOIN) {
    p += "<p class=why>Couldn't join <b>";
    hotspot_html_escape(p, ssid);
    p += "</b>. Check the password.</p>";
  }
  p += "<h1>Password for ";
  hotspot_html_escape(p, ssid);
  p += "</h1><form action=/wifisave><input type=hidden name=ssid value=\"";
  hotspot_html_escape(p, ssid);
  p += "\"><input type=password name=psk maxlength=64 aria-label=\"Wi-Fi password\" autocapitalize=none "
       "autocorrect=off autocomplete=off><label><input type=checkbox "
       "onclick=\"this.form.psk.type=this.checked?'text':'password'\"> Show password</label>"
       "<button>Save</button></form><p><a class=other href=\"";
  p += HOTSPOT_LIST_URL;
  p += "\">Use a different network</a></p></body></html>";
}

// The page after Save, and any page the phone opens until the try is over.
template<typename Str> inline void hotspot_joining_page(Str &p, const char *ssid, const char *host) {
  hotspot_page_head(p);
  // Each network name is a span.n, which the script fills in with the name
  // the panel answers.
  const auto name = [&p, ssid]() {
    p += "<span class=n>";
    hotspot_html_escape(p, ssid);
    p += "</span>";
  };
  const auto button = [&p, &name, host]() {
    p += "<a class=go href=\"http://";
    hotspot_html_escape(p, host);
    p += ".local/\">Open my scoreboard</a><p>If it doesn't open, wait until your phone is back on <b>";
    name();
    p += "</b> and tap it again.</p></div>";
  };
  p += "<div id=joining><h1>Joining ";
  name();
  p += "</h1><p>This can take a minute. Keep this page open.</p></div><div id=back hidden><h1>Back on ";
  name();
  p += "</h1>";
  button();
  p += "<div id=left hidden><h1>Look at your scoreboard</h1><p>Your phone left the scoreboard's Wi-Fi, so this page "
       "can't tell if it joined <b>";
  name();
  p += "</b>.</p>";
  button();
  p += "<script>var heard=Date.now(),$=function(i){return document.getElementById(i)};"
       "function show(i){['joining','back','left'].forEach(function(k){$(k).hidden=k!=i})}"
       "function ask(){var c=new AbortController(),t=setTimeout(function(){c.abort()},3000);fetch('";
  p += HOTSPOT_TRY_URL;
  p += "',{signal:c.signal,cache:'no-store'}).then(function(r){return r.text()}).then(function(x){"
       "clearTimeout(t);var i=x.indexOf(' '),s=x.slice(0,i);"
       "if(['none','joining','failed','back'].indexOf(s)<0)throw 0;heard=Date.now();"
       "if(s=='failed'||s=='none'){location.replace('";
  p += HOTSPOT_FORM_URL;
  p += "');return}"
       "document.querySelectorAll('.n').forEach(function(e){e.textContent=x.slice(i+1)});"
       "show(s);if(s!='back')setTimeout(ask,1000)}).catch(function(){clearTimeout(t);"
       "if(Date.now()-heard>20000)show('left');setTimeout(ask,1000)})}ask()</script></body></html>";
}

}  // namespace espn
