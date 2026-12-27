// The other Game Day panels on this network: how the page finds them, keeps
// up with them, switches them on or off and teams them up. No page elements in here; the
// list itself is drawn by app.js ("your panels"), which can change its looks
// without touching this. Bundled ahead of app.js by scripts/build_web.py.
//
// A panel is found in any of these ways, so no one of them has to work:
//   - this panel heard it: GET /gameday/panels has the panel search the
//     network over mDNS (components/gameday/panels_near.h)
//   - another panel heard it: each one found is asked for its own list
//   - this browser saw it before (localStorage), or came from its page: a
//     link to another panel carries the addresses known here
//   - scan() asked every address on the panel's network, for a Wi-Fi that
//     doesn't pass searches along
// A panel is told by its device name (gameday-61dd00), since a router can
// hand its address to another one.
const makePanelFinder = (changed) => {
  const WATCH_MS = 4000;     // each panel asked again while the list is open
  const IDLE_MS = 60000;     // and while it isn't
  const WAIT_MS = 4000;      // no answer by then is a miss
  const MISSES = 2;          // this many in a row and it's not answering
  const FRESH_S = 120;       // a panel another one heard this lately is asked
  const KEEP_MS = 30 * 86400e3;  // a panel not seen for this long is forgotten
  const MAX = 24;
  const SCAN_AT_ONCE = 32;
  const SCAN_MS = 1500;
  const READS_MS = 30000;    // an opening read that never answers holds the list this long
  const KEY = "panels";
  const REMOVED = "panelsremoved";
  // A panel answers a switch at once and rewrites the line it lists itself with
  // up to a second later (SELF_MS in panels_near.cpp), so a read sent this soon
  // after the answer may still have the old value.
  const HOLD_MS = 2000;
  // The panels all serve on the page's own port: 80, or the test server's.
  const base = (ip) => "http://" + ip + (location.port ? ":" + location.port : "");
  // Only addresses a home network uses, so a link can't point the page at the internet.
  const HOME_IP = /^(10|127|169\.254|192\.168|172\.(1[6-9]|2\d|3[01]))(\.(25[0-5]|2[0-4]\d|1?\d?\d)){1,3}$/;
  const okIp = (ip) => typeof ip === "string" && ip.split(".").length === 4 && HOME_IP.test(ip);
  const okName = (n) => typeof n === "string" && /^[A-Za-z0-9-]{1,31}$/.test(n);

  const rows = new Map();   // name -> {name, ip, nick, me, seen, misses, busy, self, holds}
  const maybe = new Set();  // addresses to try once, whose panel isn't known yet
  const removed = new Map();  // name -> when it was taken off the list, until it answers
  let self = "";            // this panel's name, once it has answered
  let watching = false;
  let looking = true;
  let timer = 0;
  let begun = false;        // a round has run, or is running
  let stopped = false;
  let scanning = null;      // {done, total, found, stop}

  // What this browser has kept, by this tab or another one.
  const stored = (key) => {
    let list = [];
    try { list = JSON.parse(localStorage.getItem(key)); } catch (_) {}
    return Array.isArray(list) ? list : [];
  };
  // Takes in what is kept: panels this tab doesn't have, and the ones another
  // tab took off the list. The later word counts, so one that answered since it
  // was taken off is back. Returns the panels to keep, by name.
  const merge = () => {
    for (const [name, at] of stored(REMOVED).filter(Array.isArray))
      if (okName(name) && at > (removed.get(name) || 0)) removed.set(name, Math.min(at, Date.now()));
    const all = new Map();
    for (const k of stored(KEY)) {
      if (!k || !okName(k.name) || !okIp(k.ip) || !(Date.now() - k.seen < KEEP_MS)) continue;
      all.set(k.name, { name: k.name, ip: k.ip, nick: String(k.nick || ""), seen: Math.min(k.seen, Date.now()) });
    }
    for (const r of rows.values())
      if (r.seen && !(r.seen < (all.get(r.name) || r).seen)) all.set(r.name, { name: r.name, ip: r.ip, nick: r.nick, seen: r.seen });
    const byIp = new Map();  // an address has one panel, the last that answered there
    for (const k of all.values()) if (k.ip && !(k.seen < (byIp.get(k.ip) || k).seen)) byIp.set(k.ip, k);
    for (const k of [...all.values()]) {
      if (k.seen > (removed.get(k.name) || 0)) removed.delete(k.name);
      else all.delete(k.name);
      if (k.ip && byIp.get(k.ip) !== k) all.delete(k.name);
    }
    for (const name of removed.keys()) rows.delete(name);
    for (const k of all.values()) if (!rows.has(k.name)) rows.set(k.name, { ...k, me: null, misses: 0 });
    return all;
  };
  const save = () => {
    const keep = [...merge().values()].sort((a, b) => b.seen - a.seen).slice(0, MAX);
    try {
      localStorage.setItem(KEY, JSON.stringify(keep));
      localStorage.setItem(REMOVED, JSON.stringify([...removed].sort((a, b) => a[1] - b[1]).slice(-MAX)));
    } catch (_) {}
  };

  const ask = async (url, ms = WAIT_MS, init, read = (r) => r.json()) => {
    const ctl = new AbortController();
    const kill = setTimeout(() => ctl.abort(), ms);
    try {
      const r = await fetch(url, Object.assign({ cache: "no-store", signal: ctl.signal }, init));
      return r.ok ? await read(r) : null;
    } catch (_) {
      return null;
    } finally {
      clearTimeout(kill);
    }
  };

  // What was switched here counts over the panel's own line until a read sent
  // HOLD_MS after it answered. until: when that is, never while it hasn't.
  const hold = (r, vals, until) => {
    const h = { vals, until };
    r.holds = (r.holds || []).concat(h);
    return h;
  };
  const held = (r, me) => Object.assign({}, me, ...(r.holds || []).map((h) => h.vals));

  // A panel's answer. ip is where it was asked, "" for this page's own panel.
  // left: when the read was sent.
  const got = (ip, doc, left) => {
    const me = doc && doc.me;
    if (!me || !okName(me.name)) return false;
    if (!ip) {
      self = me.name;
      looking = !!doc.looking;
      ip = okIp(me.ip) ? me.ip : "";
    } else if (me.name === self) {
      return true;  // this panel at its own address
    }
    for (const r of rows.values()) if (r.ip === ip && r.name !== me.name) rows.delete(r.name);  // the address changed hands
    const r = rows.get(me.name) || { name: me.name };
    r.holds = (r.holds || []).filter((h) => left < h.until);
    removed.delete(me.name);
    Object.assign(r, { ip, me: held(r, me), nick: String(me.nick || ""), seen: Date.now(), misses: 0, self: me.name === self });
    rows.set(r.name, r);
    for (const p of Array.isArray(doc.panels) ? doc.panels : []) {
      if (!p || !okName(p.name) || !okIp(p.ip) || p.name === self) continue;
      const known = rows.get(p.name);
      if (known ? known.misses > 0 && known.ip !== p.ip : p.age < FRESH_S) maybe.add(p.ip);
      // One taken off the list is only tried: its address answers, or it stays off
      if (!known && !removed.has(p.name) && p.age < FRESH_S && rows.size < MAX)
        rows.set(p.name, { name: p.name, ip: p.ip, nick: "", me: null, seen: 0, misses: 0 });
    }
    return true;
  };

  const askOne = async (r) => {
    if (r.busy) return;
    r.busy = true;
    const first = !r.me;  // its list of others once, then only its own line
    const left = Date.now();
    const doc = await ask(base(r.ip) + "/gameday/panels" + (first ? "" : "?me=1"));
    r.busy = false;
    if (doc && got(r.ip, doc, left)) {
      if (doc.me.name !== r.name) rows.delete(r.name);
    } else {
      r.misses++;
    }
    changed();
  };
  const tryIps = async () => {
    const ips = [...maybe].filter((ip) => ![...rows.values()].some((r) => r.ip === ip && r.me));
    maybe.clear();
    const left = Date.now();
    await Promise.all(ips.slice(0, MAX).map(async (ip) => got(ip, await ask(base(ip) + "/gameday/panels"), left)));
  };

  const round = async (everyone) => {
    clearTimeout(timer);
    if (stopped) return;
    begun = true;
    if (!document.hidden) {
      const mine = rows.get(self);
      const left = Date.now();
      if (!got("", await ask("/gameday/panels"), left) && mine) mine.misses++;
      changed();
      let next = [...rows.values()].filter((r) => !r.self && (everyone || watching || !r.me));
      // Each one's list may name others, asked in turn until there's nobody new.
      for (let pass = 0; pass < 6 && (next.length || maybe.size); pass++) {
        await Promise.all(next.map(askOne));
        await tryIps();
        next = [...rows.values()].filter((r) => !r.self && !r.me && !r.misses);
      }
      save();
      changed();
    }
    clearTimeout(timer);
    if (stopped) return;
    // The panel's search takes 3 seconds, so the answer after it has the rest.
    timer = setTimeout(() => round(looking), watching || looking ? WATCH_MS : IDLE_MS);
  };

  const stateOf = (r) => (r.misses >= MISSES || (!r.me && r.misses) ? "gone" : r.me ? "ok" : "wait");
  const label = (r) => r.nick || (/^gameday-[0-9a-f]{6}$/.test(r.name) ? "Game Day " + r.name.slice(8) : r.name);

  return {
    // from: the addresses a link from another panel's page carried.
    // reads: the page's own opening reads, as promises. The panel answers one
    // request at a time, so asking before they're in would stand in line ahead
    // of them, and of a save made as the page opens.
    start(from, reads) {
      merge();
      for (const ip of from) if (okIp(ip) && maybe.size < MAX) maybe.add(ip);
      const begin = () => { if (!begun) round(true); };  // opening the list may have come first
      timer = setTimeout(begin, READS_MS);
      Promise.allSettled(reads).then(begin);
    },
    // The panel is going into setup, so this page asks nobody any more.
    stop() {
      stopped = true;
      clearTimeout(timer);
    },
    // Asks everyone every few seconds while the list is open.
    watch(on) {
      watching = on;
      if (on) round(true);
      else if (scanning) scanning.stop = true;
    },
    // This panel first, then the ones that answer by name, then the rest.
    list() {
      const rank = (r) => (r.self ? 0 : stateOf(r) === "gone" ? 2 : 1);
      return [...rows.values()].filter((r) => r.self || r.ip)
        .map((r) => ({ name: r.name, label: label(r), ip: r.ip, self: !!r.self, state: stateOf(r), me: r.me, seen: r.seen, rank: rank(r) }))
        .sort((a, b) => a.rank - b.rank || a.label.localeCompare(b.label, undefined, { numeric: true }) || (a.name < b.name ? -1 : 1));
    },
    looking: () => looking,
    // Another panel's page on the same tab, with the addresses known here.
    link(p, tab) {
      const ips = [...rows.values()].filter((r) => r.ip && r.ip !== p.ip && r.me).map((r) => r.ip);
      return base(p.ip) + "/#" + tab + (ips.length ? ";p=" + ips.join(",") : "");
    },
    forget(name) {
      rows.delete(name);
      removed.set(name, Date.now());
      save();
      changed();
    },
    async power(name, on) {
      const r = rows.get(name);
      if (!r || !r.me) return false;
      const was = r.me;
      const h = hold(r, { on, dark: !on }, Infinity);
      r.me = held(r, was);
      changed();
      const url = (r.self ? "" : base(r.ip)) + "/gameday/panels?on=" + (on ? 1 : 0);
      const ok = await ask(url, 8000, { method: "POST" });
      if (ok) {
        h.until = Date.now() + HOLD_MS;
      } else {
        r.holds = r.holds.filter((x) => x !== h);
        r.me = held(r, was);
      }
      changed();
      return !!ok;
    },
    // Team up there: "off", "split" or "same", or nothing for Not now, which
    // only ends its offer.
    async team(name, teamup) {
      const r = rows.get(name);
      if (!r || !r.me) return false;
      const ok = await ask((r.self ? "" : base(r.ip)) + "/gameday/panels?" + (teamup ? "teamup=" + teamup : "teamask=0"), 8000, { method: "POST" });
      if (ok) {
        hold(r, Object.assign({ teamask: false }, teamup ? { teamup } : {}), Date.now() + HOLD_MS);
        r.me = held(r, r.me);
      }
      changed();
      return !!ok;
    },
    // The panel's screen as it's drawn (GET /gameday/screen): {buf, w, h, seq},
    // {drawn: "dark" | "effects"}, {same: true}, or null for no answer yet.
    async screen(name, seq) {
      const r = rows.get(name);
      if (!r || !r.me) return null;
      return ask((r.self ? "" : base(r.ip)) + "/gameday/screen?seq=" + encodeURIComponent(seq || ""), WAIT_MS, {}, async (res) => {
        if (res.status === 204) return { same: true };
        if ((res.headers.get("Content-Type") || "").startsWith("application/json")) return res.json();
        const m = /^(\d+)x(\d+)$/.exec(res.headers.get("X-Frame-Size") || "");
        const data = await res.arrayBuffer();
        if (!m || data.byteLength !== m[1] * m[2] * 2) return null;
        return { buf: new Uint16Array(data), w: +m[1], h: +m[2], seq: res.headers.get("X-Frame-Seq") || "" };
      });
    },
    scan: () => scanning,
    // Every address that shares this panel's first three numbers, a few at a
    // time, as the phone apps do. Only on a tap: it's 250 requests.
    async startScan() {
      const mine = rows.get(self);
      if (scanning || !mine || !mine.ip) return null;
      const net = mine.ip.slice(0, mine.ip.lastIndexOf(".") + 1);
      const had = new Set([...rows.values()].filter((r) => stateOf(r) === "ok").map((r) => r.name));
      const todo = [];
      for (let i = 1; i < 255; i++) if (net + i !== mine.ip) todo.push(net + i);
      const s = scanning = { done: 0, total: todo.length, found: 0, stop: false };
      const worker = async () => {
        while (todo.length && !s.stop) {
          const ip = todo.shift();
          const left = Date.now();
          const doc = await ask(base(ip) + "/gameday/panels?me=1", SCAN_MS);
          if (doc && got(ip, doc, left) && doc.me.name !== self && !had.has(doc.me.name)) {
            had.add(doc.me.name);
            s.found++;
          }
          s.done++;
          changed();
        }
      };
      await Promise.all(Array.from({ length: SCAN_AT_ONCE }, worker));
      scanning = null;
      save();
      changed();
      return s.stop ? null : s.found;
    },
  };
};
