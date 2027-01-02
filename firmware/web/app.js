// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Game Day Scoreboard device page.
// Scores and settings come from the gameday component's own routes:
//   GET  /gameday/state           one JSON document with the game and every setting
//   POST /gameday/set?key=value   change settings (mode=4, favs=nfl:6,ncaa:333, tz=3 ...)
//   POST /gameday/settings        a settings document as JSON; the playlists go this way
//   GET, POST /gameday/keep       Keep score: do=start, bag, round, undo ... (keep_score.h)
//   POST /gameday/action?do=name  refresh, say with text=...&secs=N as a form body (the banner), regulatory
//                                 (the FCC information on the panel),
//                                 night_skip / night_resume (the rest of tonight)
// The ESPHome event stream (/events) still carries the entities that stay
// for Home Assistant (Power, Brightness, Firmware, WizMote...) and its
// "Game Status" event, sent on every board update, is the cue to re-read the
// state document.
// Bundled with panels.js, which finds the other panels on the network, and
// the team table by scripts/build_web.py, which defines
// TEAMS = [[league, espnId, abbr, name], ...], TZS = [[name, iana], ...] and
// HOME, the home teams table (firmware/web/home_teams.json without its about).

// The home teams lookup, as home_teams.json's about describes it. The phone
// apps keep their own copy, and all of them run tests/fixtures/home_cases.json
// (tests/web/home.spec.js here). homeMetro: the metro nearest a point, or null
// past HOME.max_km. homeColleges: a state's schools, by its code or name.
const homeKm = (lat1, lon1, lat2, lon2) => {
  const rad = Math.PI / 180;
  const dp = (lat2 - lat1) * rad;
  const dl = (lon2 - lon1) * rad;
  const a = Math.sin(dp / 2) ** 2 + Math.cos(lat1 * rad) * Math.cos(lat2 * rad) * Math.sin(dl / 2) ** 2;
  return 2 * 6371 * Math.asin(Math.min(1, Math.sqrt(a)));
};
const homeMetro = (lat, lon) => {
  let best = null;
  let bestKm = Infinity;
  for (const m of HOME.metros) {
    const km = homeKm(lat, lon, m.lat, m.lon);
    if (km < bestKm) { best = m; bestKm = km; }
  }
  return bestKm <= HOME.max_km ? best : null;
};
const homeColleges = (state) => {
  const want = String(state || "").trim().toLowerCase();
  return (want && HOME.states.find((s) => s.code.toLowerCase() === want || s.name.toLowerCase() === want)) || null;
};

(() => {
  "use strict";

  const $ = (sel, root = document) => root.querySelector(sel);
  const el = (tag, cls, text) => {
    const n = document.createElement(tag);
    if (cls) n.className = cls;
    if (text !== undefined) n.textContent = text;
    return n;
  };
  // A button whose state is a CSS class also says it to screen readers:
  // switches with aria-checked, the other on/off buttons with aria-pressed.
  const setOn = (n, on, attr) => {
    n.classList.toggle("on", on);
    n.setAttribute(attr, String(on));
  };

  // The leagues the firmware knows (components/gameday/leagues.h), in tab
  // order. prefix: team list label; tab: picker tab; name: the long name;
  // path: ESPN's; byId: logo files named by team id; scan: extra query for
  // today's scoreboard; months: when it plays, 1 to 12, roughly.
  // scripts/build_web.py checks prefix, path, logo and byId against leagues.h,
  // stops the build when they differ, and drops the row of a league that is off.
  const LEAGUES = {
    nfl: { prefix: "NFL", tab: "NFL", name: "NFL", path: "football/nfl", logo: "nfl", byId: false, scan: "", months: [9, 10, 11, 12, 1, 2] },
    ncaa: { prefix: "NCAAF", tab: "NCAAF", name: "College football", path: "football/college-football", logo: "ncaa", byId: true, scan: "groups=80&limit=300&", months: [8, 9, 10, 11, 12, 1] },
    ufl: { prefix: "UFL", tab: "UFL", name: "UFL", path: "football/ufl", logo: "ufl", byId: false, scan: "", months: [3, 4, 5, 6] },
    mlb: { prefix: "MLB", tab: "MLB", name: "MLB", path: "baseball/mlb", logo: "mlb", byId: false, scan: "", months: [3, 4, 5, 6, 7, 8, 9, 10] },
    mls: { prefix: "MLS", tab: "MLS", name: "MLS", path: "soccer/usa.1", logo: "soccer", byId: true, scan: "", months: [2, 3, 4, 5, 6, 7, 8, 9, 10, 11] },
    epl: { prefix: "EPL", tab: "EPL", name: "Premier League", path: "soccer/eng.1", logo: "soccer", byId: true, scan: "", months: [8, 9, 10, 11, 12, 1, 2, 3, 4, 5] },
    nwsl: { prefix: "NWSL", tab: "NWSL", name: "NWSL", path: "soccer/usa.nwsl", logo: "soccer", byId: true, scan: "", months: [3, 4, 5, 6, 7, 8, 9, 10, 11] },
    laliga: { prefix: "La Liga", tab: "La Liga", name: "La Liga", path: "soccer/esp.1", logo: "soccer", byId: true, scan: "", months: [8, 9, 10, 11, 12, 1, 2, 3, 4, 5] },
    bundesliga: { prefix: "Bundesliga", tab: "Bundesliga", name: "Bundesliga", path: "soccer/ger.1", logo: "soccer", byId: true, scan: "", months: [8, 9, 10, 11, 12, 1, 2, 3, 4, 5] },
    seriea: { prefix: "Serie A", tab: "Serie A", name: "Serie A", path: "soccer/ita.1", logo: "soccer", byId: true, scan: "", months: [8, 9, 10, 11, 12, 1, 2, 3, 4, 5] },
    ligue1: { prefix: "Ligue 1", tab: "Ligue 1", name: "Ligue 1", path: "soccer/fra.1", logo: "soccer", byId: true, scan: "", months: [8, 9, 10, 11, 12, 1, 2, 3, 4, 5] },
    ligamx: { prefix: "Liga MX", tab: "Liga MX", name: "Liga MX", path: "soccer/mex.1", logo: "soccer", byId: true, scan: "", months: [1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 12] },
    ucl: { prefix: "Champions League", tab: "Champions League", name: "Champions League", path: "soccer/uefa.champions", logo: "soccer", byId: true, scan: "", months: [9, 10, 11, 12, 1, 2, 3, 4, 5, 6] },
    uel: { prefix: "Europa League", tab: "Europa League", name: "Europa League", path: "soccer/uefa.europa", logo: "soccer", byId: true, scan: "", months: [9, 10, 11, 12, 1, 2, 3, 4, 5] },
    eflc: { prefix: "Championship", tab: "Championship", name: "Championship", path: "soccer/eng.2", logo: "soccer", byId: true, scan: "", months: [8, 9, 10, 11, 12, 1, 2, 3, 4, 5] },
    wsl: { prefix: "WSL", tab: "WSL", name: "Women's Super League", path: "soccer/eng.w.1", logo: "soccer", byId: true, scan: "", months: [9, 10, 11, 12, 1, 2, 3, 4, 5] },
    nba: { prefix: "NBA", tab: "NBA", name: "NBA", path: "basketball/nba", logo: "nba", byId: false, scan: "", months: [10, 11, 12, 1, 2, 3, 4, 5, 6] },
    wnba: { prefix: "WNBA", tab: "WNBA", name: "WNBA", path: "basketball/wnba", logo: "wnba", byId: false, scan: "", months: [5, 6, 7, 8, 9, 10] },
    mcbb: { prefix: "NCAAM", tab: "NCAAM", name: "Men's college basketball", path: "basketball/mens-college-basketball", logo: "ncaa", byId: true, scan: "groups=50&limit=300&", months: [11, 12, 1, 2, 3, 4] },
    wcbb: { prefix: "NCAAW", tab: "NCAAW", name: "Women's college basketball", path: "basketball/womens-college-basketball", logo: "ncaa", byId: true, scan: "groups=50&limit=300&", months: [11, 12, 1, 2, 3, 4] },
    gleague: { prefix: "G League", tab: "G League", name: "G League", path: "basketball/nba-development", logo: "nba-development", byId: false, scan: "", months: [11, 12, 1, 2, 3, 4] },
    nhl: { prefix: "NHL", tab: "NHL", name: "NHL", path: "hockey/nhl", logo: "nhl", byId: false, scan: "", months: [10, 11, 12, 1, 2, 3, 4, 5, 6] },
    pwhl: { prefix: "PWHL", tab: "PWHL", name: "PWHL", path: "hockey/pwhl", logo: "pwhl", byId: true, scan: "", months: [11, 12, 1, 2, 3, 4, 5] },
    wcvb: { prefix: "NCAAVB", tab: "NCAAVB", name: "Women's college volleyball", path: "volleyball/womens-college-volleyball", logo: "ncaa", byId: true, scan: "", months: [8, 9, 10, 11, 12] },
    mcvb: { prefix: "NCAAMVB", tab: "NCAAMVB", name: "Men's college volleyball", path: "volleyball/mens-college-volleyball", logo: "ncaa", byId: true, scan: "", months: [1, 2, 3, 4, 5] },
    mchk: { prefix: "NCAAH", tab: "NCAAH", name: "Men's college hockey", path: "hockey/mens-college-hockey", logo: "ncaa", byId: true, scan: "", months: [10, 11, 12, 1, 2, 3, 4] },
    wchk: { prefix: "NCAAWH", tab: "NCAAWH", name: "Women's college hockey", path: "hockey/womens-college-hockey", logo: "ncaa", byId: true, scan: "", months: [9, 10, 11, 12, 1, 2, 3] },
    cbase: { prefix: "NCAABSB", tab: "NCAABSB", name: "College baseball", path: "baseball/college-baseball", logo: "ncaa", byId: true, scan: "", months: [2, 3, 4, 5, 6] },
    csoft: { prefix: "NCAASB", tab: "NCAASB", name: "College softball", path: "baseball/college-softball", logo: "ncaa", byId: true, scan: "", months: [2, 3, 4, 5, 6] },
    pll: { prefix: "PLL", tab: "PLL", name: "PLL", path: "lacrosse/pll", logo: "pll", byId: true, scan: "", months: [5, 6, 7, 8, 9] },
    nll: { prefix: "NLL", tab: "NLL", name: "NLL", path: "lacrosse/nll", logo: "nll", byId: true, scan: "", months: [11, 12, 1, 2, 3, 4, 5] },
    mclax: { prefix: "NCAAMLAX", tab: "NCAAMLAX", name: "Men's college lacrosse", path: "lacrosse/mens-college-lacrosse", logo: "ncaa", byId: true, scan: "", months: [2, 3, 4, 5] },
    wclax: { prefix: "NCAAWLAX", tab: "NCAAWLAX", name: "Women's college lacrosse", path: "lacrosse/womens-college-lacrosse", logo: "ncaa", byId: true, scan: "", months: [2, 3, 4, 5] },
    // Golf has no teams: a favorite is a golfer, by ESPN athlete id. The
    // picker searches golfers by name instead of showing team tiles, and the
    // On now list skips these leagues: a tournament is not a game.
    pga: { prefix: "PGA", tab: "PGA", name: "PGA Tour", path: "golf/pga", logo: "golf", byId: true, scan: "", golf: true },
    lpga: { prefix: "LPGA", tab: "LPGA", name: "LPGA", path: "golf/lpga", logo: "golf", byId: true, scan: "", golf: true },
    eur: { prefix: "DPWT", tab: "DPWT", name: "DP World Tour", path: "golf/eur", logo: "golf", byId: true, scan: "", golf: true },
  };
  const lgInfo = (lg) => LEAGUES[lg] || LEAGUES.nfl;
  const isGolf = (lg) => !!(LEAGUES[lg] && LEAGUES[lg].golf);
  const sportOf = (lg) => lgInfo(lg).path.split("/")[0];
  // The sports in the order the page lists them: the first part of a league's
  // path, its name and its emoji. One with no league in this build shows nowhere.
  const SPORTS = [["football", "Football", "🏈"], ["basketball", "Basketball", "🏀"], ["baseball", "Baseball", "⚾"], ["hockey", "Hockey", "🏒"],
    ["soccer", "Soccer", "⚽"], ["volleyball", "Volleyball", "🏐"], ["lacrosse", "Lacrosse", "🥍"], ["golf", "Golf", "⛳"], ["racing", "Racing", "🏎️"],
    ["mma", "Fighting", "🥊"]];
  // What a team, or a golfer, can be picked from: [key, name, sport].
  const pickLeagues = Object.keys(LEAGUES).filter((lg) => isGolf(lg) || TEAMS.some((t) => t[0] === lg))
    .map((lg) => [lg, LEAGUES[lg].name, sportOf(lg)]);
  // For Find a setting: every one by name.
  const leagueWords = pickLeagues.map((it) => it[1]).join(" ").toLowerCase();
  // The ones with games to play or show: a golf tour has none.
  const gameItems = pickLeagues.filter((it) => !isGolf(it[0]));
  const gameLeagues = gameItems.map((it) => it[0]);
  // A row that opens to show body.
  const foldRow = (title, small, body) => {
    const row = el("div", "xrow");
    const b = el("button", "xbtn");
    b.innerHTML = '<span class="xname"><span></span><small></small></span><svg class="chev" viewBox="0 0 24 24" aria-hidden="true"><path d="M9 6l6 6-6 6"/></svg>';
    $(".xname span", b).textContent = title;
    $("small", b).textContent = small;
    b.setAttribute("aria-expanded", "false");
    b.onclick = () => {
      body.hidden = !body.hidden;
      b.setAttribute("aria-expanded", String(!body.hidden));
    };
    body.classList.add("xbody");
    body.hidden = true;
    row.append(b, body);
    return row;
  };
  // Leagues in small text under their sport's name: "Men's college" is enough
  // under Basketball, and a lone league named like its sport adds nothing.
  const sportSmall = (title, names) => {
    const small = names.map((n) => n.replace(/( college) \w+$/, "$1")).join(", ");
    return small === title ? "" : small;
  };
  // The list of sports: a row each, opening to its leagues. chip makes the
  // button for one of items, which are like pickLeagues.
  const sportList = (items, chip) => {
    const list = el("div", "sports");
    for (const [sp, title, emoji] of SPORTS) {
      const mine = items.filter((it) => it[2] === sp);
      if (!mine.length) continue;
      const name = sp === "baseball" && mine.some((it) => /softball/i.test(it[1])) ? "Baseball and softball" : title;
      const body = el("div", "chips");
      body.setAttribute("role", "group");
      body.setAttribute("aria-label", name);
      body.append(...mine.map(chip));
      const row = foldRow(name, sportSmall(name, mine.map((it) => it[1])), body);
      const icon = el("span", "emoji", emoji);
      icon.setAttribute("aria-hidden", "true");
      $(".xbtn", row).prepend(icon);
      list.appendChild(row);
    }
    return list;
  };
  // Marks the leagues in on, and names them under their sport in place of all it has.
  const markSports = (list, on) => {
    for (const row of list.children) {
      const chips = [...row.querySelectorAll(".chip")];
      chips.forEach((c) => setOn(c, on.includes(c.dataset.lg), "aria-pressed"));
      const lit = chips.filter((c) => on.includes(c.dataset.lg)).map((c) => c.textContent);
      $("small", row).textContent = lit.length ? sportSmall($(".xname span", row).textContent, lit) : "Off";
    }
  };
  // The leaderboards setting, "golf:pga,lpga;racing:" (leaderboards.h), as a
  // Map of sport to its league keys and back. A save names one sport; the
  // panel keeps the others as they are.
  const lbParse = (v) => new Map(String(v || "").split(";").filter(Boolean).map((p) => {
    const i = p.indexOf(":");
    return [i < 0 ? p : p.slice(0, i), i < 0 ? [] : p.slice(i + 1).split(",").filter(Boolean)];
  }));
  const lbText = (m) => [...m].map(([sport, keys]) => sport + ":" + keys.join(",")).join(";");
  const isCollege = (lg) => lgInfo(lg).logo === "ncaa";
  // The league's name in "All NFL live games": its short name, or the long one
  // where the short one is an abbreviation owners don't use.
  const liveName = (lg) => { const n = lgInfo(lg).name; return isCollege(lg) ? n[0].toLowerCase() + n.slice(1) : n; };
  // "NFL", "NFL and NHL", "NFL, NBA and NHL".
  const andJoin = (a, and = " and ") => (a.length > 1 ? a.slice(0, -1).join(", ") + and + a[a.length - 1] : a[0] || "");
  // #if CBASE || CSOFT
  // A college row with no name, [league, espnId, school], has the letters and
  // name of the school's men's basketball team (build_web.py leaves them out).
  for (const t of TEAMS) if (t.length === 3) t.splice(2, 0, ...TEAMS.find((m) => m[0] === "mcbb" && m[1] === t[2]).slice(2, 4));
  // #endif
  // ESPN draws each logo twice: for a dark background, and for a light one,
  // where a white logo would be lost. black: it sits on the drawn panel.
  const lightLook = () => document.documentElement.classList.contains("light");
  const logoUrl = (league, id, abbr, black) => {
    const l = lgInfo(league);
    // #if CBASE || CSOFT
    // Logo files go by the school's number there, the last in a team's row;
    // an opponent with no row shows none.
    if (l.byId && sportOf(league) === "baseball") {
      id = (TEAMS.find((t) => t[0] === league && t[1] === Number(id)) || [])[4];
      if (!id) return "";
    }
    // #endif
    return `https://a.espncdn.com/i/teamlogos/${l.logo}/${lightLook() && !black ? "500" : "500-dark"}/${l.byId ? id : String(abbr).toLowerCase()}.png`;
  };
  const keyOf = (t) => t[0] + ":" + t[1];
  // "Cowboys" for "Dallas Cowboys"; a college keeps its whole name.
  const shortTeam = (t) => (!isCollege(t[0]) && sportOf(t[0]) !== "soccer" ? (t[3].match(/(Red|White) Sox$|Blue Jays$|Trail Blazers$|Maple Leafs$|Blue Jackets$|Red Wings$|Golden Knights$|Hockey Club$|\S+$/) || [t[3]])[0] : t[3]);
  const teamByKey = (key) => TEAMS.find((t) => keyOf(t) === key);
  const refKey = (r) => (r && r.id ? r.l + ":" + r.id : "");

  // ---- state -----------------------------------------------------------
  const ents = {};       // id -> last event payload ({id, name, state, value, option...})
  const byName = {};     // name -> id
  let D = null;          // /gameday/state document as the device last sent it
  let S = null;          // D with the page's unconfirmed posts on top; every render reads this
  let game = null;       // S.game
  let connected = false;
  let downSince = 0;     // page clock when the panel stopped answering, 0 while it answers
  let restart = "";      // what the board says while a reboot or reset runs
  let stopped = false;   // reset into setup: the panel won't be back on this network

  // ==== The page's setup: names, order, icons, sizes and colors ==============
  // Everything here is safe to change in place. Move a row or a group by
  // moving its line. scripts/build_web.py then rebuilds the bundle.
  const PAGE = {
    // The tabs, in order. The first part is the address (#display).
    tabs: [["board", "Home"], ["teams", "Teams"], ["pictures", "Pictures"], ["display", "Display"], ["device", "Device"]],
    // Sizes, as the page's own CSS variables.
    size: {
      "row-h": "56px", "row-h-wide": "50px", "row-icon": "22px", "row-text": "16px", "row-value": "15px",
      "row-gap": "12px", "row-pad": "8px 14px", radius: "16px", "group-gap": "22px", "group-text": "15px",
      "list-w": "400px", "page-w": "1100px", "title-text": "22px", "button-h": "48px",
    },
    // Colors that differ from app.css, by look. Any variable at its top works here.
    color: { light: {}, dark: {} },
    // Home, top to bottom. A phone shows the left column, then the right one.
    // teamOffer comes up seconds after the page does, so it goes under the
    // picture: above it, it would move the picture from under a finger.
    home: {
      left: ["trouble", "keepBar", "guard", "trust", "noStore", "boardBox", "teamOffer", "nightbar", "showCard"],
      right: ["doCard", "followCard", "upBox"],
    },
    // Home's buttons: name, icon and the line under it.
    doNow: [
      { id: "keepOpen", name: "Keep score", icon: "keep", say: "Cornhole and more" },
      { id: "doMsg", name: "Show a message", icon: "msg", say: "For as long as you pick" },
      { id: "doPic", name: "Show a picture", icon: "pic", say: "A photo or GIF" },
      { id: "doCeleb", name: "Celebrate", icon: "star", say: "Fireworks, right now" },
    ],
    // The live picture on Home. How often it is read, in milliseconds: the
    // Scoreboard's own less often, since its bottom line never stops moving.
    live: { page: 500, scoreboard: 2000 },
    picture: 384,  // the tallest it gets, in pixels
    // What a tap on each part of it opens, by what is up: the address, the
    // name under the picture ("" for the row's own) and its areas below.
    parts: {
      game: [["mine", "", "teams"], ["display/games", "", "score"], ["display/field", "Clock and field", "clock field"], ["display/line", "", "line"]],
      games: [["mine", "", ""], ["display/games", "", "top"], ["display/line", "", "line"]],
      // The next game takes turns with a clock, the weather and so on, and the panel doesn't say which is up.
      next: [["mine", "", ""], ["display/turns", "", "top"], ["display/line", "", "line"]],
      none: [["mine", "", ""], ["display/turns", "", "all"]],
      race: [["teams/f1", "", "all"]],
      golf: [["teams/golf", "", "all"]],
      fight: [["teams/ufc", "", "all"]],
      Clock: [["display/clock", "", "all"], ["device/time", "", ""]],
      Weather: [["display/weather", "", "all"]],
      Flights: [["display/flights", "", "all"]],
      Effects: [["display/effects", "", "all"]],
      "Smart board": [["display/board", "", "all"]],
      message: [["board/message", "", "all"]],
      picture: [["display/pictures", "", "all"]],
      keep: [["keep", "Keep score", "all"]],
      off: [["display/night", "", "all"]],
    },
    // Where those areas are, in percent from the top left: [left, top, width,
    // height], by the panel's size (firmware/pages/gameday-live.yaml). A size
    // not here has 128x64's.
    areas: {
      "64x64": { teams: [[0, 0, 50, 51], [50, 0, 50, 51]], clock: [[0, 51, 100, 14]], score: [[0, 65, 100, 22]], line: [[0, 87, 100, 13]], top: [[0, 0, 100, 87]] },
      "128x64": { teams: [[0, 0, 28, 72], [72, 0, 28, 72]], score: [[28, 0, 44, 54]], clock: [[28, 54, 44, 18]], field: [[0, 72, 100, 15]], line: [[0, 87, 100, 13]], top: [[0, 0, 100, 87]] },
      // The 128x64 game on the left two thirds, your other teams' games beside it
      "192x64": { teams: [[0, 0, 18.7, 72], [48, 0, 18.7, 72], [66.7, 0, 33.3, 100]], score: [[18.7, 0, 29.3, 54]], clock: [[18.7, 54, 29.3, 18]], field: [[0, 72, 66.7, 15]], line: [[0, 87, 66.7, 13]], top: [[0, 0, 66.7, 87], [66.7, 0, 33.3, 100]] },
      "256x64": { teams: [[0, 0, 25, 87], [75, 0, 25, 87]], score: [[25, 0, 50, 54]], clock: [[25, 54, 50, 18]], field: [[25, 72, 50, 15]], line: [[0, 87, 100, 13]], top: [[0, 0, 100, 87]] },
      "128x128": { teams: [[0, 0, 50, 50], [50, 0, 50, 50]], score: [[0, 50, 100, 27]], clock: [[0, 77, 100, 9]], field: [[0, 86, 100, 7.5]], line: [[0, 93.5, 100, 6.5]], top: [[0, 0, 100, 93.5]] },
    },
    // Dropdowns drawn as buttons.
    buttons: ["games", "gamesLook", "records", "celebrate", "collide", "teamUp", "ufcCards", "f1Look"],
    // Each tab's list: a group, then its rows. A row has its address (id), its
    // name, icon, one line at the top of its page (say), other words that find
    // it in the search (words) and the parts its page shows (cards). What it
    // is set to now comes from NOW, under this block.
    lists: {
      board: [
        { name: "", rows: [
          { id: "message", name: "Show a message", icon: "msg", say: "Your words fill the panel, then it goes back.", words: "banner text words pizza announce now", cards: ["sayCard"] },
        ] },
      ],
      teams: [
        { name: "Your teams", rows: [
          { id: "favorites", name: "Favorites", icon: "teams", say: "The panel puts their games up when they play.", words: "team teams golfer follow order priority", cards: ["favCard"] },
          { id: "add", name: "Add a team", icon: "plus", words: "favorite new pick follow golfer " + leagueWords, go: true },
          { id: "playlists", name: "Playlists", icon: "list", say: "Groups of teams to switch between, like Sunday football.", words: "list group schedule tournament", cards: ["listsCard"] },
        ] },
        { name: "When they play", rows: [
          { id: "play", name: "Before and after a game", icon: "clock", say: "How early their game comes up, and how long it stays.", words: "take over kickoff minutes final lock today release stays weather flights early", cards: ["playCard"] },
          { id: "two", name: "Two teams at once", icon: "two", say: "When two of your teams play at the same time.", words: "collide both turns switch jump action score banner higher alternate favorites", cards: ["twoCard"] },
          { id: "tv", name: "Sync with my TV", icon: "tv", say: "Scores showing up before your TV? Hold them back to match.", words: "delay stream streaming behind late early spoiler seconds wait play youtube cable", cards: ["tvCard"] },
        ] },
        { name: "Other games", rows: [
          { id: "live", name: "Live games", icon: "live", say: "What the panel shows when Home is set to Live games.", words: "leagues sport random best game any switch rotate " + leagueWords, cards: ["liveCard"] },
          { id: "f1", name: "F1", icon: "flag", say: "What the panel shows on race weekends.", words: "formula race track driver", cards: ["f1Card"] },
          { id: "golf", name: "Golf", icon: "golf", say: "What the panel shows during a tournament.", words: "pga lpga leaderboard course look spotlight broadcast", cards: ["golfpCard"] },
          { id: "ufc", name: "UFC", icon: "ufc", say: "Fight cards and the fighters you follow.", words: "fight fighter bout mma", cards: ["ufcCard"] },
        ] },
        { name: "More than one panel", rows: [
          { id: "teamup", name: "Link scoreboards", icon: "two", say: "Use two or more scoreboards together.", words: "team up panels multiple split same games word sync together", cards: ["teamCard"] },
        ] },
      ],
      display: [
        { name: "Before a game", rows: [
          { id: "wake", name: "Turn on for the game", icon: "sun", say: "Lights the panel before your team plays.", words: "game-day wake start kickoff early automatic race golf round fight bout", cards: ["wakeCtls"] },
        ] },
        { name: "During a game", rows: [
          { id: "games", name: "Games at once", icon: "four", say: "Shows more than one game while more than one is on.", words: "two four multi split screen many look hot seat color wall", cards: ["gamesCard"] },
          { id: "line", name: "Line at the bottom", icon: "tick", say: "What scrolls along the bottom of the panel.", words: "ticker scroll words speed odds play down count", cards: ["tickCard"] },
          { id: "field", name: "Field and win chance", icon: "field", say: "A picture of the game, under the clock.", words: "live pictures strip chart graph", cards: ["vizCard"] },
          { id: "missed", name: "What did I miss?", icon: "clock", say: "Catches you up when you turn the panel on mid-game.", words: "replay catch up missed scores late fast forward football", cards: ["missCard"] },
          { id: "records", name: "Team records", icon: "rec", say: "Wins and losses under the logos.", words: "wins losses standings", cards: ["recCard"] },
          { id: "celebrations", name: "Celebrations", icon: "star", say: "Fireworks and confetti when your team scores or wins.", words: "confetti fireworks touchdown goal animation flash big plays", cards: ["celebCard"] },
        ] },
        { name: "Between games", rows: [
          { id: "after", name: "After the final", icon: "field", say: "What the panel does until your next game.", words: "turn off clock end over holiday", cards: ["afterCard"] },
          { id: "turns", name: "What takes turns", icon: "cards", say: "Turn on what you'd like to see. They play in this order.", words: "cards news clock countdown weather top 25 leaders golf", cards: ["cdCard"] },
          { id: "message", name: "Message between games", icon: "msg", say: "Shown in turn with the rest, or all the time.", words: "message card words text list web sign", cards: ["msgCard"] },
          { id: "pictures", name: "Pictures", icon: "pic", say: "Photos and GIFs, in turn with the rest.", words: "photo gif image logo upload", cards: ["picCard"], to: "pictures" },
          { id: "countdown", name: "Countdown to a day", icon: "cal", say: "Counts the days to a birthday, a trip or Christmas.", words: "birthday christmas date custom event", cards: ["cdOwnCard"] },
        ] },
        { name: "At night", rows: [
          { id: "night", name: "Night schedule", icon: "moon", say: "Dims the panel or turns it off overnight.", words: "dark bedtime sleep dim bright hours turn off overnight", cards: ["nightCtls"] },
        ] },
        { name: "The other screens", rows: [
          { id: "clock", name: "Clock", icon: "clock", say: "How the time is drawn.", words: "look face nixie tubes wall dial flip cards ballpark sky digital date", cards: ["clkCtls"] },
          { id: "weather", name: "Weather", icon: "cloud", say: "For your town.", words: "forecast temperature degrees town zip celsius rain location pirate tomorrow.io key source", cards: ["wxCard", "wxpSet", "wxSrcCard"] },
          { id: "flights", name: "Flights", icon: "plane", say: "The planes near your home.", words: "airplane ads-b receiver radar rare take the panel space station", cards: ["flCtls", "flCard"] },
          { id: "effects", name: "Effects", icon: "fx", say: "Moving patterns in place of the scoreboard.", words: "wled fire patterns palette playlist lights", cards: ["fxNow", "fxCard"] },
          { id: "board", name: "Smart board", icon: "board", say: "Four rows of text, often from Home Assistant.", words: "rows text home assistant", cards: ["sbCard"] },
        ] },
      ],
      device: [
        { name: "This panel", rows: [
          { id: "name", name: "Name and address", icon: "tag", say: "What this panel is called on your network.", words: "nickname ip host rename start own custom local address url", cards: ["nameCard", "addrHelp"] },
          { id: "updates", name: "Updates", icon: "down", say: "New versions of the panel's software.", words: "firmware version install beta upgrade", cards: ["fwCard"] },
          { id: "wifi", name: "Wi-Fi", icon: "wifi", say: "Where the panel gets its scores and updates.", words: "network password internet router ssid change", cards: ["netsCard"] },
          { id: "panels", name: "Other panels", icon: "two", say: "Every Game Day panel on this network.", words: "multiple switch search list", cards: ["pansRow"] },
        ] },
        { name: "Control it", rows: [
          { id: "remote", name: "Remote", icon: "remote", say: "What each button shows.", words: "wizmote buttons pair unpair", cards: ["remoteCard"] },
          { id: "addremote", name: "Add a remote", icon: "remote", say: "Works with the WiZmote.", words: "wizmote buttons pair", cards: ["remoteAdd"] },
          { id: "events", name: "Home Assistant and webhooks", icon: "home", say: "The panel tells Home Assistant about scores and starts by itself.", words: "event node-red automation tv heads-up", cards: ["evCard"] },
          { id: "look", name: "Light or dark page", icon: "moon", say: "How this page looks.", words: "theme appearance look", cards: ["lookCard"] },
        ] },
        { name: "Set up", rows: [
          { id: "time", name: "Time zone", icon: "clock", say: "Sets the clock and game times.", words: "timezone hour", cards: ["tzCard"] },
          { id: "backup", name: "Copy of your settings", icon: "save", say: "Save them to a file, or load them on another panel.", words: "backup export import restore", cards: ["bkCard"] },
          { id: "setup", name: "Run setup again", icon: "redo", words: "wizard start over begin", go: true },
          { id: "size", name: "Panel size", icon: "board", say: "Only change this if you built your own panel.", words: "64x64 128x64 192x64 256x64 128x128 layout wiring matrix", cards: ["matrixCard"] },
        ] },
        { name: "Help", rows: [
          { id: "check", name: "Is everything working?", icon: "check", say: "What the panel can reach right now.", words: "no scores stopped wrong old internet espn offline connection problem status", cards: ["checkCard"] },
          { id: "report", name: "Report a problem", icon: "msg", words: "support bug broken contact", go: true },
          { id: "idea", name: "Suggest an idea", icon: "plus", words: "feedback feature request", go: true },
          { id: "diagnostics", name: "Diagnostics", icon: "tick", say: "Numbers support may ask you for.", words: "log memory signal temperature debug", cards: ["diagCard"] },
          { id: "reset", name: "Restart or reset", icon: "power", say: "Try Reboot first.", words: "reboot factory erase off", cards: ["resetCard"] },
          { id: "fcc", name: "FCC information", icon: "tag", say: "The legal label, on the panel.", words: "legal label id certification", cards: ["fccCard"] },
        ] },
      ],
    },
    // More the search finds: a name, other words, and the place it opens. The
    // third part is an address, with the part to point at after a space.
    // Parts of a page the search leaves out: the saved networks, and the
    // message's own buttons.
    unlisted: "#nets, #sayCard .actions",
    // Words the search leaves out.
    skip: ["a", "at", "the", "my", "to", "is", "in", "on", "of", "too", "how", "do", "i", "for", "and"],
    find: [
      ["Panel on or off", "power turn off light", "board .c-power"],
      ["Brightness", "dim bright light", "board .c-sun"],
      ["Refresh scores", "update now", "board #quickActions"],
      ["Show the weather", "forecast put on screen", "board #showCard"],
      ["Show the clock", "time put on screen", "board #showCard"],
      ["Show flights, effects or the Smart board", "planes screen put on", "board #showCard"],
      ["Your list of screens and pictures", "showing choose what to show rotation rotate slideshow cycle order turns add how long each", "board #rotDeck"],
      ["Keep score", "cornhole darts pool ping pong scorekeeper own game", "board #keepOpen"],
      ["Favorite teams or Live games", "mode scoreboard follows", "board #followCard"],
      ["Reset Wi-Fi", "forget network", "device/reset #resetActions"],
    ],
  };
  // The row icons, on a 24x24 grid.
  const ICON = {
    home: '<path d="M3 11l9-8 9 8v10h-6v-6H9v6H3z"/>',
    teams: '<path d="M8 3l-5 3 2 5 2-1v11h10V10l2 1 2-5-5-3a4 4 0 0 1-8 0z"/>',
    find: '<circle cx="11" cy="11" r="7"/><path d="M16 16l5 5"/>',
    sun: '<circle cx="12" cy="12" r="4"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M5 5l2 2M17 17l2 2M19 5l-2 2M7 17l-2 2"/>',
    four: '<rect x="3" y="4" width="8" height="7" rx="1"/><rect x="13" y="4" width="8" height="7" rx="1"/><rect x="3" y="13" width="8" height="7" rx="1"/><rect x="13" y="13" width="8" height="7" rx="1"/>',
    tick: '<path d="M3 17h18M3 12h12M3 7h18"/>',
    field: '<rect x="3" y="7" width="18" height="10" rx="1"/><path d="M8 7v10M12 7v10M16 7v10"/>',
    rec: '<path d="M4 19V9M10 19V5M16 19v-7M21 19H2"/>',
    star: '<path d="M12 3l2.7 5.8 6.3.7-4.7 4.3 1.3 6.2L12 17l-5.6 3 1.3-6.2L3 9.5l6.3-.7z"/>',
    cards: '<rect x="3" y="7" width="14" height="13" rx="2"/><path d="M7 7V4h14v13h-4"/>',
    msg: '<path d="M4 4h16v12H10l-5 4v-4H4z"/>',
    pic: '<rect x="3" y="4" width="18" height="16" rx="2"/><path d="M3 17l6-6 5 5 3-3 4 4"/><circle cx="16" cy="9" r="1.5"/>',
    cal: '<rect x="3" y="5" width="18" height="16" rx="2"/><path d="M3 10h18M8 2v5M16 2v5"/>',
    flag: '<path d="M6 22V3h12l-3 5 3 5H6"/>',
    moon: '<path d="M20 14A8 8 0 1 1 10 4a7 7 0 0 0 10 10z"/>',
    cloud: '<path d="M7 19a5 5 0 1 1 1-9.9A6 6 0 0 1 19 11a4 4 0 0 1 0 8z"/>',
    plane: '<path d="M3 13l18-9-6 17-3-7z"/>',
    fx: '<path d="M4 20L15 9M14 4v3M20 10h-3M18 5l-2 2M10 5l1 2M19 15l-2-1"/>',
    keep: '<rect x="3" y="5" width="18" height="14" rx="2"/><path d="M12 5v14M7 10v4M17 10v4"/>',
    plus: '<path d="M12 5v14M5 12h14"/>',
    list: '<path d="M8 6h13M8 12h13M8 18h13M3 6h1M3 12h1M3 18h1"/>',
    clock: '<circle cx="12" cy="12" r="9"/><path d="M12 7v5l3 2"/>',
    two: '<rect x="2" y="6" width="9" height="12" rx="1.5"/><rect x="13" y="6" width="9" height="12" rx="1.5"/>',
    tv: '<rect x="3" y="5" width="18" height="12" rx="2"/><path d="M9 21h6"/>',
    live: '<circle cx="12" cy="12" r="2"/><path d="M8 8a6 6 0 0 0 0 8M16 8a6 6 0 0 1 0 8M5 5a10 10 0 0 0 0 14M19 5a10 10 0 0 1 0 14"/>',
    golf: '<path d="M8 21V3l9 4-9 4M4 21h12"/>',
    ufc: '<path d="M7 3h10l4 5v8l-4 5H7l-4-5V8z"/><path d="M9 9l6 6M15 9l-6 6"/>',
    board: '<rect x="3" y="5" width="18" height="14" rx="2"/><path d="M7 9h10M7 12h7M7 15h10"/>',
    tag: '<path d="M3 4h9l9 9-8 8-10-10z"/><circle cx="8" cy="9" r="1"/>',
    down: '<path d="M12 3v12M7 10l5 5 5-5M4 20h16"/>',
    wifi: '<path d="M2 9a15 15 0 0 1 20 0M5 13a10 10 0 0 1 14 0M8.5 16.5a5 5 0 0 1 7 0"/><circle cx="12" cy="20" r="1"/>',
    remote: '<rect x="7" y="2" width="10" height="20" rx="3"/><circle cx="12" cy="7" r="1.5"/><path d="M10 13h4M10 17h4"/>',
    save: '<path d="M12 15V3M8 7l4-4 4 4M4 14v6h16v-6"/>',
    redo: '<path d="M20 12a8 8 0 1 1-2.4-5.7M20 3v5h-5"/>',
    check: '<circle cx="12" cy="12" r="9"/><path d="M8 12l3 3 5-6"/>',
    power: '<path d="M12 3v9M6.3 6.8a8 8 0 1 0 11.4 0"/>',
  };
  const ico = (k, cls) => `<svg class="${cls || "rico"}" viewBox="0 0 24 24" aria-hidden="true">${ICON[k] || ""}</svg>`;
  const CHEV = '<svg class="chev" viewBox="0 0 24 24" aria-hidden="true"><path d="M9 6l6 6-6 6"/></svg>';

  // What each row is set to now, in words, by its address. "" shows nothing.
  const onOff = (v) => (v ? "On" : "Off");
  const some = (names) => names.slice(0, 2).join(", ") + (names.length > 2 ? " +" + (names.length - 2) : "");
  const picked = (id) => { const o = $(id).selectedOptions[0]; return o ? o.textContent : ""; };
  const setNames = (host) => some([...document.querySelectorAll(host + " .sw.on")].map((b) => b.getAttribute("aria-label")));
  // How many of a page's switches are on: a name when it is one. The page
  // itself is hidden while the list is up, so only what's hidden on it is out.
  const howMany = (host) => {
    const box = $(host), out = (b) => { const h = b.closest("[hidden]"); return h && h !== box && box.contains(h); };
    const all = [...box.querySelectorAll(".sw")].filter((b) => !out(b)), on = all.filter((b) => b.classList.contains("on"));
    return !on.length ? "Off" : on.length === all.length ? "On" : on.length === 1 ? on[0].getAttribute("aria-label") : on.length + " on";
  };
  const NOW = {
    "teams/favorites": () => some(favKeys.map((k) => { const t = teamByKey(k); return t ? shortTeam(t) : golferName(k); })) || "None yet",
    "teams/playlists": () => { const p = playingList(); return p ? p.n + " playing" : lists().length ? lists().length + " saved" : "None yet"; },
    "teams/play": () => (S.lockon || 15) + " min before",
    "teams/two": () => (S.collide ? "Take turns" : "The higher team"),
    "teams/tv": () => (S.tv_delay ? S.tv_delay + " s" : "Off"),
    "teams/live": () => (everyAuto() ? leagueCount(liveKeys()) : liveAuto() ? "Follows your teams" : some(liveKeys().map(liveName))),
    "teams/f1": () => ($("#f1LookRow").hidden ? howMany("#f1Card") : picked("#f1Look")),
    "teams/golf": () => howMany("#golfpCard"),
    "teams/ufc": () => picked("#ufcCards"),
    "teams/teamup": () => picked("#teamUp"),
    "display/wake": () => (S.wake ? picked("#wakeLead") : "Off"),
    "display/games": () => picked("#games"),
    "display/line": () => howMany("#tickerCtls"),
    "display/field": () => howMany("#vizCtls"),
    "display/missed": () => onOff(S.catchup),
    "display/records": () => picked("#records"),
    "display/celebrations": () => picked("#celebrate"),
    "display/after": () => picked("#afterGame"),
    "display/turns": () => { const on = (S.cards || []).filter((c) => c.on && !OWN_CARDS[c.id]); return S.cards ? some(on.map((c) => c.name)) || "Nothing" : setNames("#cardsOld") || "Nothing"; },
    "display/message": () => cardNow("message", S.msg || (S.msgurl ? "A web list" : "")),
    "display/pictures": () => { const n = libOn() ? (L.items || []).length : (S.pics || []).length; return cardNow("picture", n ? n + (n === 1 ? " picture" : " pictures") : ""); },
    "display/countdown": () => cardNow("custom", S.cddate ? S.cdname || "On" : ""),
    "display/night": () => (S.night ? clock12(S.nightstart) + " to " + clock12(S.nightend) + (S.nightscreen ? ", dim" : ", dark") : "Off"),
    "display/clock": () => { const c = $("#clkLookChips .on"); return c ? c.textContent : ""; },
    "display/weather": () => (S.wx && S.wx.place) || S.town || "Needs your town",
    "display/flights": () => (S.fl && !S.fl.place ? "Needs your town" : S.fl ? "Within " + S.fl.radius : ""),
    "display/effects": () => entValue("Effect"),
    "device/name": () => S.nick || S.name || "",
    "device/updates": () => (fwWaiting ? "Update ready" : S.version || ""),
    "device/wifi": () => ((netsDoc.networks || []).find((n) => n.connected) || { ssid: "" }).ssid + (S.wifi && S.wifi.weak ? ", weak signal" : ""),
    "device/panels": () => $("#pansHint").dataset.n || "",
    "device/remote": () => (remotePaired ? "Paired" : ""),
    "device/look": () => ({ phone: "Like this phone", light: "Light", dark: "Dark" })[look],
    "device/time": () => (S.tz_name || "").replace(/^.*\//, "").replace(/_/g, " "),
    "device/size": () => 64 * (S.panels || 2) + "x" + 64 * (S.rows || 1),
    "device/check": () => (checks().some((c) => c.ok === false) ? "Something's wrong" : noneYet() ? "Still checking" : "All good"),
  };
  // A card of the owner's that takes turns: what it holds, or why it's quiet.
  const cardNow = (id, what) => {
    const c = (S.cards || []).find((x) => x.id === id);
    return !what ? "None yet" : c && !c.on ? "Off" : what;
  };
  // A row that does something right away.
  const DO = {
    "teams/add": () => openPicker(),
    "device/setup": () => $("#wizRun").click(),
    "device/report": () => $("#reportOpen").click(),
    "device/idea": () => $("#ideasOpen").click(),
  };
  // ==== end of the page's setup ==============================================

  // ---- DOM -------------------------------------------------------------
  document.body.innerHTML = `
  <div class="minibar" id="minibar" aria-hidden="true"></div>
  <div class="wrap">
    <header class="top">
      <h1 id="devname">connecting</h1>
      <div class="topend">
        <button class="findopen" id="findOpen" aria-expanded="false" aria-controls="finder" aria-label="Find a setting" title="Find a setting">${ico("find")}<span>Find a setting</span></button>
        <div class="gonepill" id="gonePill" hidden>Not answering</div>
        <button class="panspill" id="pansPill" aria-haspopup="dialog" hidden><svg class="cico" viewBox="0 0 24 24" aria-hidden="true"><rect x="3" y="4" width="8" height="6" rx="1.5"/><rect x="13" y="4" width="8" height="6" rx="1.5"/><rect x="3" y="14" width="8" height="6" rx="1.5"/><rect x="13" y="14" width="8" height="6" rx="1.5"/></svg><span></span></button>
      </div>
    </header>
    <nav class="tabbar" role="tablist" aria-label="Sections">
      <button role="tab" id="tab-board" data-tab="board" aria-controls="pane-board" aria-selected="false"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M3.5 11 12 4l8.5 7"/><path d="M5.5 9.5V20h5v-5.5h3V20h5V9.5"/></svg><span>Home</span></button>
      <button role="tab" id="tab-teams" data-tab="teams" aria-controls="pane-teams" aria-selected="false"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M8.5 3.5L3 6.5l2 4 2-1V20h10V9.5l2 1 2-4-5.5-3c-.6 1.6-2 2.6-3.5 2.6S9.1 5.1 8.5 3.5z"/></svg><span>Teams</span></button>
      <button role="tab" id="tab-pictures" data-tab="pictures" aria-controls="pane-pictures" aria-selected="false" hidden><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="3" y="4.5" width="18" height="15" rx="2"/><circle cx="9" cy="10" r="1.6"/><path d="M4 18l5-5 3.5 3.5L15 14l5 4.5"/></svg><span>Pictures</span></button>
      <button role="tab" id="tab-display" data-tab="display" aria-controls="pane-display" aria-selected="false"><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="3" y="4" width="18" height="14" rx="2"/><g class="dots"><circle cx="7" cy="8" r="1.1"/><circle cx="7" cy="11" r="1.1"/><circle cx="7" cy="14" r="1.1"/><circle cx="12" cy="8" r="1.1"/><circle cx="12" cy="11" r="1.1"/><circle cx="12" cy="14" r="1.1"/><circle cx="17" cy="8" r="1.1"/><circle cx="17" cy="11" r="1.1"/><circle cx="17" cy="14" r="1.1"/></g></svg><span>Display</span></button>
      <button role="tab" id="tab-device" data-tab="device" aria-controls="pane-device" aria-selected="false"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M19.15 10.55 21.52 10.76 21.52 13.24 19.15 13.45 18.08 16.03 19.61 17.85 17.85 19.61 16.03 18.08 13.45 19.15 13.24 21.52 10.76 21.52 10.55 19.15 7.97 18.08 6.15 19.61 4.39 17.85 5.92 16.03 4.85 13.45 2.48 13.24 2.48 10.76 4.85 10.55 5.92 7.97 4.39 6.15 6.15 4.39 7.97 5.92 10.55 4.85 10.76 2.48 13.24 2.48 13.45 4.85 16.03 5.92 17.85 4.39 19.61 6.15 18.08 7.97z"/><circle cx="12" cy="12" r="3"/></svg><span>Device</span></button>
    </nav>

    <main class="panes" id="panes">
    <section class="pane" id="pane-board" data-tab="board" role="tabpanel" aria-labelledby="tab-board"><div class="home" id="home"></div><div class="det" id="det-board"></div></section>
    <section class="pane two" id="pane-teams" data-tab="teams" role="tabpanel" aria-labelledby="tab-teams" hidden><div class="rows" id="list-teams"></div><div class="det" id="det-teams"></div></section>
    <section class="pane" id="pane-pictures" data-tab="pictures" role="tabpanel" aria-labelledby="tab-pictures" hidden>
      <div class="card libcard">
        <div class="libhead"><h2 id="libCount">Yours</h2><div class="actions"><button class="btn" id="libSelect">Select</button><button class="btn primary" id="libAdd">+ Add</button></div></div>
        <div class="cbody">
          <div class="ctl cardsw" data-card="picture" hidden><label>Show between games<small class="card-hint"></small></label><button class="sw" aria-label="Show your pictures between games"></button></div>
          <div class="libspace"><span id="libSpace"></span><div class="meter"><i id="libMeter"></i></div></div>
          <button class="libempty" id="libEmpty" hidden>Add your first picture<small>Or drop a GIF, picture or video clip here. GIF, PNG, JPEG, WebP or a video, made into a GIF.</small></button>
          <div class="libgrid" id="libGrid"></div>
          <div class="actions libselbar" id="libSelBar" hidden><button class="btn danger" id="libDel" disabled>Delete 0</button><button class="btn" id="libAll">Select all</button><button class="btn" id="libSelDone">Done</button></div>
          <p class="hint" id="libNote" hidden></p>
          <input type="file" id="libFile" accept="image/gif,image/png,image/jpeg,image/webp,video/*" hidden>
        </div>
      </div>
      <div class="card" id="whenGroup" hidden>
        <h2>When they play</h2>
        <div class="cbody"><div id="whenList"></div></div>
      </div>
    </section>
    <section class="pane two" id="pane-display" data-tab="display" role="tabpanel" aria-labelledby="tab-display" hidden><div class="rows" id="list-display"></div><div class="det" id="det-display"></div></section>
    <section class="pane two" id="pane-device" data-tab="device" role="tabpanel" aria-labelledby="tab-device" hidden><div class="rows" id="list-device"></div><div class="det" id="det-device"></div></section>
    </main>
    <section class="finder" id="finder" aria-label="Find a setting" hidden>
      <div class="findbar"><input type="search" id="findBox" class="field" placeholder="Find a setting" aria-label="Find a setting" autocomplete="off" autocapitalize="none" spellcheck="false" enterkeyhint="search"><button class="btn" id="findClose">Close</button></div>
      <p class="hint" id="findNote" role="status"></p>
      <div class="rlist" id="findList"></div>
    </section>

    <!-- Every part of the page. PAGE puts each one on Home or in a row's page. -->
    <div id="store" hidden>
    <div id="boardBox">
    <section class="board empty" id="board">
      <div class="state" id="gstate">WAITING</div>
      <div class="stale" id="stale">data stale</div>
      <div class="row">
        <div class="team" id="tA"><img alt=""><div class="abbr">---</div><div class="rec"></div><div class="pips"><i></i><i></i><i></i></div></div>
        <div class="mid">
          <div class="score"><span id="sA">0</span><span class="dash">-</span><span id="sB">0</span></div>
          <div class="clock" id="clock">&nbsp;</div>
          <div class="down" id="down"></div>
        </div>
        <div class="team" id="tB"><img alt=""><div class="abbr">---</div><div class="rec"></div><div class="pips"><i></i><i></i><i></i></div></div>
      </div>
      <div class="sbview" id="sbView" hidden><div class="sbrow"></div><div class="sbrow"></div><div class="sbrow"></div><div class="sbrow"></div><div class="sbhint">Send rows from Home Assistant</div></div>
      <div class="pageview" id="pageView" hidden></div>
      <div id="glass"><canvas class="mirror" id="mirror" role="img" hidden aria-label="What the panel shows now"></canvas><div id="parts" class="intro" aria-hidden="true"></div></div>
      <div class="mirrortag" id="mirrorTag" hidden><i></i><span>Live from your panel</span></div>
      <div class="gname" id="gname" hidden></div>
      <div class="msg" id="msg" hidden></div>
      <div class="msgtext" id="msgWhy" hidden></div>
      <div class="ticker" id="ticker">Waiting for the device</div>
      <div class="gone" id="gone" hidden></div>
      <div class="offtag" id="offTag" hidden>The panel's screen is off</div>
      <div class="play" id="play"></div>
      <div class="splash" id="splash"></div>
    </section>
    <div class="pagestatus" id="pageStatus" hidden><i></i><span></span></div>
    <div id="partbar" role="group" aria-label="Change what's on the panel"></div>
    <div class="boardctl">
      <div id="quickCtls"></div>
      <div class="actions" id="quickActions"></div>
    </div>
    <div class="nightoff" id="nightOff" role="status" hidden><span id="nightOffText"></span><button class="btn" id="nightOn">Turn on for tonight</button></div>
    </div>
    <section class="teamoffer" id="teamOffer" aria-labelledby="toTitle" hidden>
      <div class="toshots" id="toShots"></div>
      <h2 id="toTitle"></h2>
      <p class="hint" id="toText" role="status"></p>
      <div id="toPicks"></div>
      <div class="actions" id="toActs"></div>
    </section>
    <div class="teambar trouble" id="trouble" role="status" hidden>
      <div class="cur"><div><div class="name" id="troubleName"></div><div class="lg" id="troubleText"></div></div></div>
      <button class="btn" id="troubleGo">Check the connection</button>
    </div>
    <div class="teambar" id="keepBar" hidden>
      <div class="cur"><div><div class="name">Keeping score</div><div class="lg" id="keepNow"></div></div></div>
      <button class="btn primary" id="keepBack">Back to the game</button>
    </div>
    <div class="teambar guardbar" id="guard" role="status" hidden>
      <div class="cur"><div><div class="name" id="guardName"></div><div class="lg" id="guardText"></div></div></div>
    </div>
    <div class="teambar guardbar" id="trust" role="status" hidden>
      <div class="cur"><div><div class="name" id="trustName"></div><div class="lg"><span id="trustText"></span>
        <a href="https://docs.gameday-scoreboard.com/help/troubleshooting/#the-device-page-says-it-couldnt-verify-a-server" target="_blank" rel="noopener">What to do</a></div></div></div>
    </div>
    <div class="teambar guardbar" id="noStore" role="status" hidden>
      <div class="cur"><div><div class="name">Picture storage wasn't added</div><div class="lg" id="noStoreText"></div></div></div>
    </div>
    <div class="teambar nightbar" id="nightbar" role="status" hidden>
      <div class="cur"><div><div class="name" id="nightName"></div><div class="lg" id="nightText"></div></div></div>
      <button class="btn" id="nightBtn" hidden></button>
    </div>
    <div class="card showcard" id="showCard">
      <div class="cbody">
        <div class="rotdeck" id="rotDeck" hidden>
          <div><span class="pgsub">Choose what to show</span><b id="rotWhat"></b><small id="rotNext"></small></div>
          <button class="rotplay" id="rotPlay" hidden></button>
        </div>
        <div id="rotBox" hidden>
          <div id="rotRows" role="list" aria-label="Your list"></div>
          <button class="rotadd" id="rotAdd">+ Add</button>
        </div>
        <div id="showCtls" hidden></div>
        <div class="pgask" id="takeBack" hidden><div><b>Your game has the panel</b><small></small></div>
          <div class="pgbtns"><button class="btn" id="takeBackNow"></button></div></div>
        <div id="pageTown" hidden>
          <div class="pgplace" id="ptPlace" hidden><div><b></b><small></small></div><button class="linkbtn" id="ptChange">Change</button></div>
          <div class="pgask" id="ptGuess" hidden><div><b></b><small>Your panel found it from its internet address. Weather, Flights and your home teams use the same town.</small></div>
            <div class="pgbtns"><button class="btn primary" id="ptYes">Yes</button><button class="btn" id="ptNo">Change</button></div></div>
          <div class="pgask col" id="ptAsk" hidden><div><b>Where's the panel?</b><small></small></div>
            <div class="pgrow"><input type="text" id="ptTown" maxlength="40" placeholder="ZIP code or town" autocomplete="off" aria-label="Town or ZIP code"><button class="btn primary" id="ptGo">Show weather</button></div></div>
        </div>
        <div id="showMore"></div>
      </div>
    </div>
    <div class="card" id="doCard"><h2>Do something now</h2><div class="dogrid" id="doGrid"></div></div>
    <div class="card" id="followCard">
      <h2>The Scoreboard follows</h2>
      <div class="cbody">
      <div id="sportsHome">
        <div class="modes" id="modes" role="group" aria-label="Mode">
          <button data-mode="4" aria-pressed="false">Favorite teams<small>Only the teams you pick</small></button>
          <button data-mode="5" aria-pressed="false">Live games<small>Games on right now, in leagues you pick</small></button>
        </div>
        <div id="livebar" hidden><p class="name" id="liveName">Showing a random live game.</p></div>
        <div id="favbar" hidden>
          <p class="name" id="favName">None of your teams are playing. Showing their next games.</p>
          <button class="linkbtn" id="favStart" hidden>Add a team</button>
          <div class="ctl" id="favListRow" hidden><label for="favList">Playing</label><span id="favListMark" hidden></span><select id="favList"></select></div>
        </div>
      </div>
      <div id="sportsFold" hidden>
        <p class="name" id="sportsFoldText"></p>
        <button class="linkbtn" id="sportsBack">Back to scores</button>
      </div>
      <div id="followMore"></div>
      </div>
    </div>
    <div class="card" id="upBox">
    <section class="upnext" id="upnext" hidden>
      <h2>Up next</h2>
      <div class="ul" id="upnextList"></div>
    </section>
    </div>
    <div class="card" id="sayCard" hidden>
      <div class="cbody">
        <textarea id="sayText" class="field" rows="2" placeholder="Pizza's here!" aria-label="Message" aria-describedby="sayLeft"></textarea>
        <p class="hint textleft" id="sayLeft" role="status" hidden></p>
        <div class="ctl"><label for="saySecs">Seconds on screen</label><input type="number" id="saySecs" class="num" min="1" max="600" step="1" value="10"></div>
        <div class="actions"><button class="btn primary" id="sayGo">Show</button><button class="btn" id="sayStop">Take down</button></div>
      </div>
    </div>

      <div class="card" id="favCard">
        <div class="cbody">
          <p class="hint" id="favHint">Up to 16 teams. The order sets the priority.</p>
          <div id="favCtls"></div>
          <button class="btn" id="favAdd" disabled>Add a favorite</button>
        </div>
      </div>
      <div class="card" id="listsCard">
        <div class="cbody">
          <div id="listCtls"></div>
          <div class="actions" id="listActions"><button class="btn" id="listAdd" disabled>New playlist</button></div>
        </div>
      </div>
      <div class="card" id="playCard">
        <div class="cbody">
          <div class="ctl"><label for="lockon">Game comes up before the start<small>In minutes. The panel has to be on already.</small></label><input type="number" id="lockon" class="num" min="5" max="120" step="1"></div>
          <div class="ctl"><label for="release">Stays after the final</label><select id="release">
            <option value="30">30 s</option><option value="60">1 min</option><option value="120">2 min</option><option value="300">5 min</option>
            <option value="600">10 min</option><option value="900">15 min</option><option value="1800">30 min</option><option value="3600">60 min</option>
          </select></div>
          <div class="ctl"><label>Only today's games<small>Skips favorites with no game today.</small></label><button class="sw" data-set="today" aria-label="Only today's games"></button></div>
          <div class="ctl" id="takeRow" hidden><label>Games take over<small>Brings the game up over the weather or flights, then goes back.</small></label><button class="sw" data-set="takeover" aria-label="Games take over"></button></div>
          <button class="linkbtn" id="playWake">Turn the panel on for games</button>
        </div>
      </div>
      <div class="card" id="twoCard">
        <div class="cbody">
          <div class="ctl"><label for="collide">The panel should</label><select id="collide">
            <option value="0">Stay with the higher team</option><option value="1">Take turns</option>
          </select></div>
          <div class="ctl" id="favRotRow" hidden><label for="favrotate">Switch every</label><select id="favrotate"></select></div>
          <div class="ctl"><label>Jump to the action<small>Jumps to the big moments in either game.</small></label><button class="sw" data-set="jump" aria-label="Jump to the action"></button></div>
          <div class="ctl"><label>Score banner<small>Shows scores from your other favorites along the bottom.</small></label><button class="sw" data-set="banner" aria-label="Score banner"></button></div>
        </div>
      </div>
      <div class="card" id="liveCard">
        <div class="cbody">
          <div class="pgsub">Leagues</div>
          <div class="chips pgchips" id="liveChips" role="group" aria-label="Your leagues"></div>
          <div class="leaguefold" id="liveMore"></div>
          <p class="hint" id="liveLg" hidden></p>
          <button class="linkbtn" id="liveAuto" hidden>Back to automatic</button>
          <div class="ctl"><label>Pick the best game<small>Shows the closest game with the least time left. Moves only at a break in play.</small></label><button class="sw" data-set="best" aria-label="Pick the best game"></button></div>
          <div class="ctl"><label for="rotate">Switch every<small>A new game this often, while Pick the best game is off.</small></label><select id="rotate"></select></div>
          <div class="ctl"><label>Favorites take over<small>Keeps the panel on your team's game until it ends.</small></label><button class="sw" data-set="favtake" aria-label="Favorites take over"></button></div>
        </div>
      </div>
      <div class="card" id="tvCard" hidden>
        <div class="cbody">
          <div id="tvMain">
            <button class="tvgo" id="tvGo"><i class="tvicon"><svg viewBox="0 0 24 24" aria-hidden="true"><g class="tvfirst"><rect x="3.5" y="5" width="17" height="11.5" rx="2"/><path d="M9 20h6"/></g><path class="tvagain" d="M19.5 12a7.5 7.5 0 1 1-2.2-5.3L19.5 9M19.5 4v5h-5"/></svg></i><span><b>My TV just showed it</b><small id="tvGoHint"></small></span></button>
            <div class="tvnote" id="tvNote" role="status" hidden><svg viewBox="0 0 24 24" aria-hidden="true"><path class="tvbad" d="M12 4 2.8 19.5h18.4zM12 10v4.5M12 17v.1"/><path class="tvgood" d="M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18M8 12.2l2.8 2.8L16 9.5"/></svg><div><span id="tvNoteText"></span><small id="tvNoteMore" hidden><span id="tvNoteWait"></span> <button class="linkbtn" id="tvWrong">Wrong play?</button></small></div></div>
            <div class="tvwait"><label for="tvDelay">Scores wait</label><output id="tvDelayVal" for="tvDelay"></output></div>
            <div class="tvslide">
              <button class="btn" id="tvLess" aria-label="Wait 1 second less">\u2212</button>
              <input type="range" id="tvDelay" min="0" max="90" step="1">
              <button class="btn" id="tvMore" aria-label="Wait 1 second more">+</button>
            </div>
            <div class="tvticks" aria-hidden="true"><span>Off</span><span>30 s</span><span>60 s</span><span>90 s</span></div>
            <div class="tvoff" id="tvOffRow"><span>Clock keeps running the whole time</span><button class="btn danger" id="tvOff"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3.5V12M7 6.5a8 8 0 1 0 10 0"/></svg>Turn off</button></div>
          </div>
          <div id="tvAsk" hidden>
            <div id="tvWhich"><b>Which play did your TV just show?</b><p class="hint">The wait counts from your tap, so there's no rush.</p></div>
            <div class="tvcatch" id="tvCatch"><i class="tvicon"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3.5a8.5 8.5 0 1 0 0 17 8.5 8.5 0 0 0 0-17M12 7.5V12l3 2"/></svg></i><div><b>Waiting for the panel to catch up...</b><small>New plays show up below.<span id="tvLeft"></span></small></div><i id="tvBar"></i></div>
            <div id="tvPlays"></div>
            <button class="tvplay later" id="tvLater"><b>Not here yet</b><span>My TV is ahead</span></button>
            <div class="actions"><button class="btn" id="tvCancel">Cancel</button></div>
          </div>
        </div>
      </div>
      <div class="card" id="teamCard" hidden>
        <div class="cbody">
          <div class="ctl"><label for="teamUp">Together, they<small>Turn it on at each panel. Split the games shows a different live game on each. Same games lets each pick alone. Your team's big plays run across them all.</small></label><select id="teamUp">
            <option value="off">Off</option><option value="split">Split the games</option><option value="same">Same games</option>
          </select></div>
          <div id="teamOn" hidden>
            <p class="hint" id="teamNone">No other panel heard yet. Turn Link scoreboards on there too, with the same Link word or none. If they match, the Wi-Fi may be keeping them apart.</p>
            <div id="teamList" aria-live="off"></div>
            <label class="fl" for="teamWord">Link word<small>Optional, for Wi-Fi you share with neighbors or other bars. Only panels with the same word link up.</small></label>
            <div id="teamWordNew">
              <input type="text" id="teamWord" class="field" maxlength="32" autocomplete="off" autocapitalize="off" spellcheck="false">
              <div class="actions"><button class="btn primary" id="teamWordSave">Save</button></div>
            </div>
            <div class="ctl" id="teamWordSet" hidden><label>Link word saved</label><button class="btn" id="teamWordClear">Clear</button></div>
          </div>
        </div>
      </div>
      <div class="card" id="f1Card" hidden>
        <div class="cbody">
          <p class="hint" id="f1ScenesHint">Pick the scenes the F1 page shows. One stays on screen; two or more take turns.</p>
          <div class="ctl" id="f1LookRow" hidden><label for="f1Look">Look<small>During races and sprints. The rest of the weekend shows the running order either way.</small></label><select id="f1Look">
            <option value="0">Take turns</option><option value="1">Big track</option><option value="2">Timing tower</option>
          </select></div>
          <div class="ctl"><label>Track map<small>Every car as a dot in its team's color, going round the circuit.</small></label><button class="sw" data-f1="track" aria-label="Track map"></button></div>
          <div class="ctl"><label>Gap ribbon<small>The whole field on one line, spaced by the gap to the leader.</small></label><button class="sw" data-f1="ribbon" aria-label="Gap ribbon"></button></div>
          <div class="ctl"><label>Battle cam<small>The closest fight in the top 10, and whether the gap is closing.</small></label><button class="sw" data-f1="battle" aria-label="Battle cam"></button></div>
          <div class="ctl"><label>Your driver<small>Your driver's place and the cars either side, with the gap to each.</small></label><button class="sw" data-f1="driver" aria-label="Your driver"></button></div>
          <div class="ctl"><label>Moments<small>Lights out, overtakes at the front and the checkered flag with the podium cut in when they happen.</small></label><button class="sw" data-set="f1moments" aria-label="Moments"></button></div>
          <div class="ctl"><label for="f1Driver">Follow<small id="f1DriverHint">The driver Your driver shows and overtakes are told for.</small></label><select id="f1Driver"></select></div>
          <p class="hint" id="f1Status"></p>
        </div>
      </div>
      <div class="card" id="golfpCard" hidden>
        <div class="cbody">
          <div id="golfLookRow">
            <div class="pgsub">Look</div>
            <div class="looktiles" id="golfLookChips" role="group" aria-label="Golf look"></div>
            <p class="hint" id="golfLookHint"></p>
          </div>
          <div class="pgsub">Scenes</div>
          <p class="hint">Pick the scenes the Golf page shows. One stays on screen; more take turns.</p>
          <div class="ctl"><label>Leaderboard<small>Who leads and who's close behind, then the day's movers.</small></label><button class="sw" data-golfp="board" aria-label="Leaderboard"></button></div>
          <div class="ctl"><label>Your golfer<small>The first golfer you follow, while they are on the PGA Tour leaderboard: their place, score and today's round.</small></label><button class="sw" data-golfp="golfer" aria-label="Your golfer"></button></div>
          <div class="ctl"><label>Course map<small>All 18 holes, with every golfer on the board as a dot on the hole they're playing, while a round is on. On the courses the panel has a map of, it's the real course: map data © OpenStreetMap contributors.</small></label><button class="sw" data-golfp="course" aria-label="Course map"></button></div>
          <div class="ctl"><label>Hole cam<small>The last hole your golfer (or the leader) finished, replayed from above with their real score on it. ESPN sends the strokes, not the shots, so where each shot lands is drawn to fit.</small></label><button class="sw" data-golfp="holecam" aria-label="Hole cam"></button></div>
          <div class="ctl"><label>Moments<small>A hole in one, an eagle, your golfer's birdie, a new leader, the Sunday back nine and a playoff cut in as short films when a read shows them. ESPN sends the scores, not the shots, so the shots are drawn to fit them.</small></label><button class="sw" data-set="golfmoments" aria-label="Moments"></button></div>
        </div>
      </div>
      <div class="card" id="ufcCard" hidden>
        <div class="cbody">
          <div class="ctl"><label for="ufcCards">Fight cards<small>The bouts that can take over from your fighter's result in Favorite teams. The UFC chip in Live games shows every bout.</small></label><select id="ufcCards">
            <option value="main">Main event</option><option value="maincard">Main card</option><option value="all">Whole card</option><option value="off">Off</option>
          </select></div>
          <div class="sub">Fighters</div>
          <p class="hint">A fighter you follow shows wherever their bout is on the card, with Fight cards off too.</p>
          <div id="ufcMine"></div>
          <input type="search" id="ufcQ" class="field" maxlength="40" placeholder="Search fighters" aria-label="Search fighters" autocomplete="off" spellcheck="false">
          <div class="tiles" id="ufcFound"></div>
          <p class="hint" id="ufcStatus"></p>
        </div>
      </div>

      <div class="card" id="gamesCard" hidden>
        <div class="cbody">
          <div class="ctl"><label for="games">How many games<small>Your favorites first, then the closest games.</small></label><select id="games">
            <option value="1">One game</option><option value="2">Two games</option><option value="4">Four games</option>
          </select></div>
          <div class="ctl" id="gamesLookRow" hidden><label for="gamesLook">Look<small id="gamesLookHint"></small></label><select id="gamesLook">
            <option value="0">Hot seat</option><option value="1">Color wall</option><option value="2">Every field</option>
          </select></div>
        </div>
      </div>
      <div class="card" id="tickCard">
        <div class="cbody">
          <div id="panelCtls"></div>
          <div id="tickerCtls">
            <div class="ctl" data-sport="football"><label>Down and distance<small>Football: the down, yards to go and where the ball is.</small></label><button class="sw" data-set="down" aria-label="Down and distance"></button></div>
            <div class="ctl" data-sport="baseball"><label>Count and at-bat<small>Baseball: the count, outs, pitcher and batter.</small></label><button class="sw" data-set="count" aria-label="Count and at-bat"></button></div>
            <div class="ctl" data-sport="soccer"><label>Match stats<small>Soccer: goals, cards, possession and shots.</small></label><button class="sw" data-set="match" aria-label="Match stats"></button></div>
            <div class="ctl"><label>Last play<small>Shows the latest play.</small></label><button class="sw" data-set="play" aria-label="Last play"></button></div>
            <div class="ctl"><label>Odds, TV and win chance<small>Shows the betting line and TV channel before games.</small></label><button class="sw" data-set="odds" aria-label="Odds, TV and win chance"></button></div>
            <div class="ctl" data-sport="football baseball basketball hockey"><label>Pre-game season leaders<small>Shows each team's season leaders before games.</small></label><button class="sw" data-set="leaders" aria-label="Pre-game season leaders"></button></div>
            <div class="ctl"><label>Other games' scores<small>Shows today's other scores in the leagues you follow.</small></label><button class="sw" data-set="scores" aria-label="Other games' scores"></button></div>
          </div>
        </div>
      </div>
      <div class="card" id="vizCard">
        <div class="cbody">
        <p class="hint only64" hidden>On a single 64x64 panel, only the win chance chart shows, at halftime and the final.</p>
        <div id="vizCtls">
          <div class="ctl" data-sport="football"><label>Field strip<small>Football: where the ball is and the line to gain.</small></label><button class="sw" data-set="field" aria-label="Field strip"></button></div>
          <div class="ctl" data-sport="football basketball"><label>Win chance<small>Football and basketball: ESPN's favorite after a score or a big swing, with a chart at halftime and the final.</small></label><button class="sw" data-set="winbar" aria-label="Win chance"></button></div>
        </div>
        </div>
      </div>
      <div class="card" id="missCard">
        <div class="cbody">
          <div class="ctl"><label>Play the scores you missed<small>Football, with one game on the screen: the live score, then the scores since you last looked, then the live game again. Also after 5 minutes on another screen. A new score ends it at once.</small></label><button class="sw" data-set="catchup" aria-label="Play the scores you missed"></button></div>
        </div>
      </div>
      <div class="card" id="recCard">
        <div class="cbody">
        <p class="hint only64" hidden>Not on a single 64x64 panel.</p>
        <div class="ctl"><label for="records">During games<small>At breaks hides them while the clock runs. They always show before and after a game.</small></label><select id="records">
          <option value="breaks">At breaks</option><option value="always">Always</option><option value="never">Never</option>
        </select></div>
        </div>
      </div>
      <div class="card" id="celebCard">
        <div class="cbody">
          <div id="celebCtls">
            <div class="ctl"><label for="celebrate">Celebrations<small>Subtle is a quick flash in your team's color.</small></label><select id="celebrate">
              <option value="2">Full</option><option value="1">Subtle</option><option value="0">Off</option>
            </select></div>
            <div id="celebMore">
            <div class="ctl"><label>Big plays<small>Adds animations for plays like a grand slam, a dunk or a hat trick.</small></label><button class="sw" data-set="bigplays" aria-label="Big plays"></button></div>
            <div class="ctl"><label>Opponent scores too<small>Shows a dim flash when the other team scores.</small></label><button class="sw" data-set="opp" aria-label="Opponent scores too"></button></div>
            <div class="ctl"><label>Try it<small>Plays one for your first favorite now.</small></label><button class="btn" id="celebTry">Play</button></div>
            </div>
          </div>
        </div>
      </div>
      <div class="card" id="cdCard" hidden>
        <div class="cbody">
          <div id="cardList"></div>
          <div id="cardsOld">
            <div class="ctl"><label>Countdown to the next game<small>Counts down to the next game, like 2d 14h.</small></label><button class="sw" data-set="countdown" aria-label="Countdown to the next game"></button></div>
            <div class="ctl" id="glRow"><label>Game leaders<small>Shows top players at halftime and after the final.</small></label><button class="sw" data-set="gameleaders" aria-label="Game leaders"></button></div>
            <div class="ctl" id="top25Row"><label>College Top 25<small>Shows the AP poll when you follow a college team.</small></label><button class="sw" data-set="top25" aria-label="College Top 25"></button></div>
            <div class="ctl" id="newsRow"><label>News headlines<small>Shows ESPN headlines about your teams.</small></label><button class="sw" data-set="news" aria-label="News headlines"></button></div>
          </div>
          <div id="cardPark" hidden></div>
          <div id="golfBox" hidden>
            <div class="chips" id="golfChips" role="group" aria-label="Tours"></div>
          </div>
        </div>
      </div>
      <div class="card" id="msgCard" hidden>
        <div class="cbody">
          <div class="ctl cardsw" data-card="message" hidden><label>Show between games<small class="card-hint"></small></label><button class="sw" aria-label="Show the message card between games"></button></div>
          <textarea id="msgText" class="field" rows="3" placeholder="One per line, like Wings $5 till 7" aria-label="Message card text" aria-describedby="msgLeft"></textarea>
          <p class="hint textleft" id="msgLeft" role="status" hidden></p>
          <label class="fl" for="msgUrl">Or a list from a web address<small>Shows each line of a text file from the web.</small></label>
          <input type="url" id="msgUrl" class="field" maxlength="160" placeholder="https://" autocomplete="off">
          <p class="hint" id="msgRead" hidden></p>
          <div class="ctl longpick"><label for="msgEvery">Show it</label><select id="msgEvery">
            <option value="0">Whenever no game is on</option><option value="1">Every minute</option><option value="2">Every 2 minutes</option>
            <option value="5">Every 5 minutes</option><option value="10">Every 10 minutes</option><option value="15">Every 15 minutes</option><option value="30">Every 30 minutes</option>
          </select></div>
          <div class="actions"><button class="btn primary" id="msgSave">Save</button><button class="btn" id="msgClear">Clear</button></div>
        </div>
      </div>
      <div class="card" id="picCard" hidden>
        <div class="cbody">
          <div class="ctl cardsw" data-card="picture" hidden><label>Show between games<small class="card-hint"></small></label><button class="sw" aria-label="Show your pictures between games"></button></div>
          <div id="picList"></div>
          <p class="hint" id="picNote" hidden></p>
          <div class="actions"><button class="btn primary" id="picAdd">Add a picture</button></div>
          <input type="file" id="picFile" accept="image/png,image/gif,image/jpeg,image/webp" hidden>
        </div>
      </div>
      <div class="card" id="cdOwnCard" hidden>
        <div class="cbody">
          <div class="ctl cardsw" data-card="custom" hidden><label>Show between games<small class="card-hint"></small></label><button class="sw" aria-label="Show the date countdown between games"></button></div>
          <div class="ctl"><label for="cdname">Name</label><input type="text" id="cdname" placeholder="Christmas" autocomplete="off"></div>
          <div class="ctl"><label for="cddate">Day</label><input type="date" id="cddate" min="2020-01-01" max="2099-12-31"></div>
          <button class="btn" id="cdClear" hidden>Clear the countdown</button>
        </div>
      </div>
      <div class="card" id="afterCard" hidden>
        <div class="cbody">
            <div class="ctl longpick"><label for="afterGame">The panel should</label><select id="afterGame">
              <option value="scoreboard">Stay on the scoreboard</option><option value="off">Turn off</option><option value="clock">Show the clock</option><option value="smartboard">Show the Smart board</option><option value="effects">Show effects</option><option value="flights">Show flights</option><option value="weather">Show the weather</option>
            </select></div>
            <p class="hint" id="afterHint"></p>
            <div class="ctl" id="holidayRow" hidden><label>Holiday effects<small>Plays fireworks on July 4, ghosts on Halloween and snow at Christmas.</small></label><button class="sw" data-set="holidayfx" aria-label="Holiday effects"></button></div>
        </div>
      </div>
      <div class="card" id="wakeCtls" hidden>
        <div class="cbody">
            <div class="ctl"><label>Turn on for the game<small>Turns the panel on before your team plays, and for a race, golf round or bout you follow.</small></label><button class="sw" data-set="wake" aria-label="Turn on for the game"></button></div>
            <div class="ctl" id="wakeLeadRow" hidden><label for="wakeLead">Turns on</label><select id="wakeLead">
              <option value="5">5 minutes before</option><option value="10">10 minutes before</option><option value="15">15 minutes before</option>
              <option value="30">30 minutes before</option><option value="60">1 hour before</option><option value="120">2 hours before</option>
            </select></div>
        </div>
      </div>
      <div class="card" id="nightCtls" hidden>
        <div class="cbody">
            <div class="ctl segrow"><label id="nightPickLabel">Overnight, the panel should<small id="nightHint"></small></label><div class="seg" id="nightPick" role="group" aria-labelledby="nightPickLabel"></div></div>
            <div id="nightSet" hidden>
              <div class="ctl"><label for="nightStart">Starts at</label><input type="time" id="nightStart" class="num time" required></div>
              <div class="ctl"><label for="nightEnd">Ends at</label><input type="time" id="nightEnd" class="num time" required></div>
              <div class="ctl" id="nightLevelRow"><label for="nightLevel">Night brightness</label><input type="range" id="nightLevel" min="1" max="255" step="1"><span class="val" id="nightLevelVal" aria-hidden="true"></span></div>
            </div>
        </div>
      </div>
      <div class="card" id="clkCtls" hidden>
        <div class="cbody">
          <div class="pgsub">Look</div>
          <div class="chips pgchips" id="clkLookChips" role="group" aria-label="Clock look"></div>
          <div class="ctl" id="clkDateRow"><label>Show date<small>The date and AM or PM under the time. Off, the numbers fill the screen.</small></label><button class="sw" data-set="clkdate" aria-label="Show date"></button></div>
          <div class="ctl" id="clkWxRow"><label>Weather<small>The temperature and the sky beside the date.</small></label><button class="sw" data-set="clkwx" aria-label="Weather on the clock"></button></div>
          <button class="linkbtn" id="clkTown" hidden>Set your town in Weather first</button>
        </div>
      </div>
      <div class="card" id="wxCard" hidden>
        <div class="cbody">
            <div class="ctl"><label for="town">Town or ZIP code</label><input type="text" id="town" maxlength="40" placeholder="Coppell, TX" autocomplete="off"></div>
            <div class="actions"><button class="btn" id="townGo">Look up</button></div>
            <p class="hint" id="wxPlace" hidden></p>
            <p class="hint" id="wxRead" hidden></p>
            <div class="ctl" id="wxOnRow"><label>Weather card</label><button class="sw" data-set="wxon" aria-label="Weather card"></button></div>
            <p class="hint" id="wxGoes">Your town goes to Open-Meteo for the forecast, and its place on the map to the Aviation Weather Center for the weather now and, in the US, to the National Weather Service for the days ahead.</p>
        </div>
      </div>
      <div class="card" id="wxpSet" hidden>
        <div class="cbody">
            <div class="pgsub" id="wxpLookSub">Look</div>
            <div class="looktiles" id="wxpLookChips" role="group" aria-label="Weather look"></div>
            <div class="pgsub" id="wxpUnitSub">Degrees</div>
            <div class="chips pgchips" id="wxpUnitChips" role="group" aria-label="Degrees"></div>
            <div class="pgsub" id="wxpLineSub">Bottom line</div>
            <div class="chips pgchips" id="wxpLineChips" role="group" aria-label="Bottom line"></div>
        </div>
      </div>
      <div class="card" id="wxSrcCard" hidden>
        <h3>Weather from</h3>
        <div class="cbody">
          <div class="chips pgchips" id="wxSrcChips" role="group" aria-label="Weather from"></div>
          <p class="hint">Pirate Weather and Tomorrow.io each need a key from a free account of your own.</p>
          <div id="wxKeyBox" hidden>
            <div id="wxKeyNew">
              <label class="fl" for="wxKey"><span id="wxKeyName"></span> key<small><a id="wxKeyGet" target="_blank" rel="noopener">Get a free key</a>.<span id="wxKeySlow"> A new key can take 20 minutes to start working.</span></small></label>
              <input type="password" id="wxKey" class="field" maxlength="63" autocomplete="off" autocapitalize="off" spellcheck="false">
              <div class="actions"><button class="btn primary" id="wxKeySave">Save</button></div>
            </div>
            <div class="ctl" id="wxKeySet" hidden><label>Key saved</label><button class="btn" id="wxKeyClear">Clear</button></div>
            <p class="hint" id="wxOwn" hidden></p>
          </div>
        </div>
      </div>
      <div class="card" id="flCtls" hidden>
        <div class="cbody">
          <p class="hint" id="flHome"></p>
          <button class="linkbtn" id="flTown" hidden>Set your town in Weather first</button>
          <p class="hint" id="flStatus"></p>
          <div class="pgsub" id="flLookSub">Looks</div>
          <p class="hint" id="flLookHint">Leave one on to keep it on screen, or more to take turns. The trip waits until the plane's route is known, and Night map until the panel has the map of your area.</p>
          <div class="looktiles" id="flLookChips" role="group" aria-label="Flights looks"></div>
          <div class="pgsub" id="flSideSub">Beside the radar</div>
          <div class="chips pgchips" id="flSideChips" role="group" aria-label="Beside the radar"></div>
          <div class="pgsub" id="flRadSub">Within</div>
          <div class="chips pgchips" id="flRadChips" role="group" aria-label="Within"></div>
          <div class="pgsub" id="flRareSub">Rare planes</div>
          <div class="chips pgchips" id="flRareChips" role="group" aria-label="Rare planes"></div>
          <p class="hint" id="flTakeHint" hidden>Shows a rare plane over any screen for 20 seconds, up to 3 times an hour. Never during your teams' games, and never in Live games or a sport playlist while you have a favorite team. To spot one, the panel reads your own receiver every 10 seconds, or adsb.lol every 5 minutes without one, or as often as <b>Read adsb.lol every</b> says when that is longer.</p>
          <div class="pgsub" id="flKindSub">Which planes</div>
          <div class="chips pgchips" id="flKindChips" role="group" aria-label="Which planes"></div>
          <p class="hint" id="flRareHint">Notable adds NASA and government planes and standouts like the A380 and 747.</p>
          <div class="pgsub" id="flEmptySub">When the sky is empty</div>
          <div class="chips pgchips" id="flEmptyChips" role="group" aria-label="When the sky is empty"></div>
          <div class="ctl" id="flIssRow"><label>Show the Space Station passing over<small>Says where to look and whether it's bright enough to see.</small></label><button class="sw" data-set="fliss" aria-label="Show the Space Station passing over"></button></div>
        </div>
      </div>
      <div class="card" id="flCard" hidden>
        <h3>Where the planes come from</h3>
        <div class="cbody">
          <label class="fl" for="flRx">ADS-B receiver<small>Optional. A tar1090 or readsb address on your network, like 192.168.1.50, or a full aircraft.json address.</small></label>
          <input type="text" id="flRx" class="field" maxlength="63" placeholder="192.168.1.50" autocomplete="off" autocapitalize="off" spellcheck="false">
          <div class="actions"><button class="btn primary" id="flRxSave">Save</button><button class="btn" id="flRxClear">Clear</button></div>
          <label class="fl" for="flKey">adsb.lol key<small>Optional. A free key doubles adsb.lol's daily limit to 1,000 reads, so the panel reads twice as often. <a href="https://www.adsb.lol/request" target="_blank" rel="noopener">Request a free key</a></small></label>
          <div id="flKeyNew">
            <input type="password" id="flKey" class="field" maxlength="63" autocomplete="off" autocapitalize="off" spellcheck="false">
            <div class="actions"><button class="btn primary" id="flKeySave">Save</button></div>
          </div>
          <div class="ctl" id="flKeySet" hidden><label>Key saved</label><button class="btn" id="flKeyClear">Clear</button></div>
          <div class="pgsub" id="flEverySub">Read adsb.lol every</div>
          <div class="chips pgchips" id="flEveryChips" role="group" aria-label="Read adsb.lol every"></div>
          <p class="hint" id="flEveryHint">adsb.lol gives your home 500 free reads a day, shared by every panel on Flights. One panel: 3 minutes lasts all day. Two panels: 6 minutes on each. Three: 9. With a key, the panel reads twice as often as you pick here. Planes keep moving between reads, and a new one shows at the next read.</p>
          <p class="hint">Map data in Night map, Ride along and All around you: <a href="https://www.openstreetmap.org/copyright" target="_blank" rel="noopener">© OpenStreetMap contributors</a>.</p>
          <p class="hint">Plane data from adsb.lol (ODbL) and routes from adsbdb, both free community services. If you enjoy this, please support them:</p>
          <p class="hint"><a href="https://www.adsb.lol/sponsor" target="_blank" rel="noopener">Sponsor adsb.lol</a> &middot; <a href="https://www.adsb.lol/docs/get-started/introduction" target="_blank" rel="noopener">Share your receiver</a></p>
        </div>
      </div>
      <div class="card" id="fxNow" hidden>
        <div class="cbody"><div id="fxCtls">
          <div class="ctl" id="fxPickRow" hidden><label for="fxPick">Effect playlist</label><select id="fxPick"></select></div>
        </div></div>
      </div>
      <div class="card" id="fxCard" hidden>
        <h3>Effect playlists</h3>
        <div class="cbody">
          <p class="hint">Steps through effects, each for as long as you pick.</p>
          <div id="fxListCtls"></div>
          <div class="actions" id="fxListActions"><button class="btn" id="fxListAdd">New effect playlist</button></div>
        </div>
      </div>
      <div class="card" id="sbCard" hidden>
        <div class="cbody">
          <p class="hint">Home Assistant usually fills these rows, and writes over a row you change here at its next update.</p>
          <div class="sbrows" id="sbRows"></div>
        </div>
      </div>

      <div class="card" id="nameCard">
        <div class="cbody">
          <div id="nickRow" hidden>
            <label class="fl" for="nick">Nickname<small>A name for this panel, like Living room.</small></label>
            <div class="named"><input type="text" id="nick" class="field" placeholder="Living room" autocomplete="off" enterkeyhint="done"><svg class="ico" viewBox="0 0 24 24" aria-hidden="true"><path d="M4 20l1-4L16.500 4.500l3 3L8 19z"/><path d="M14 7l3 3"/></svg></div>
          </div>
          <div id="ownRow" hidden>
            <label class="fl" for="ownAddr">Your own address<small>Optional. Pick a name and open this page at it in a browser on your Wi-Fi.</small></label>
            <div class="ownline"><div class="ownbox"><input type="text" id="ownAddr" class="field" placeholder="my-scoreboard" autocomplete="off" autocapitalize="none" autocorrect="off" spellcheck="false" enterkeyhint="done"><span>.local</span></div><button class="btn primary" id="ownSave">Save</button></div>
            <div class="ownnote" id="ownNote" role="status" hidden></div>
          </div>
          <div class="ctl" id="ownIs" hidden><label>Your address</label><span class="val" id="ownName"></span></div>
          <div class="ctl"><label>Original address</label><span class="val" id="hostname"></span></div>
          <div class="ctl"><label>IP address</label><span class="val" id="ip"></span></div>
          <div class="ctl"><label>Show how to connect when the panel starts<small>Holding the panel's button always shows it, with a code to scan.</small></label>
            <button class="sw" data-set="bootaddr" aria-label="Show how to connect when the panel starts"></button></div>
        </div>
      </div>
      <div class="card" id="addrHelp">
        <div class="cbody">
          <h3>Address not opening?</h3>
          <p class="hint">Some phones can't open addresses that end in .local, and a VPN can block them. Use the IP address there.</p>
          <p class="hint">If your router lets you name the panel, one word like scoreboard works in a browser too, at http://scoreboard.</p>
        </div>
      </div>
      <div class="card" id="pansRow" hidden><p id="pansHint"></p><button class="btn" id="pansOpen" aria-haspopup="dialog">See the panels</button></div>
      <div class="card" id="fwCard">
        <div class="cbody">
          <div class="fw" id="fw" hidden>
            <div class="fwline"><span id="fwText">Firmware</span><button class="btn primary" id="fwInstall" hidden>Install</button></div>
            <div class="fwsub" id="fwSub"></div>
          </div>
          <div class="actions" id="actions"></div>
          <div class="ctl" id="autoupdRow" hidden>
            <label>Install updates automatically<small>Auto-installs new updates overnight.</small></label>
            <button class="sw" data-set="autoupd" aria-label="Install updates automatically"></button>
          </div>
          <div class="ctl" id="betaRow" hidden>
            <label>Follow beta<small>Switches to beta firmware for new features early. It may have bugs.</small></label>
            <button class="sw" data-set="beta" aria-label="Follow beta"></button>
          </div>
        </div>
      </div>
      <div class="card" id="lookCard">
        <div class="cbody">
          <div class="ctl"><label>Look<small>Saved on this phone or computer only.</small></label>
            <div class="seg3" role="radiogroup" aria-label="Look"><button role="radio" data-look="phone">Phone</button><button role="radio" data-look="light">Light</button><button role="radio" data-look="dark">Dark</button></div>
          </div>
        </div>
      </div>
      <button id="wizRun">Run setup</button>
      <div class="card" id="tzCard">
        <div class="cbody">
          <div class="tzline" id="tzline">Timezone not known yet</div>
          <div class="ctl" id="tzpick" hidden><label for="tzsel">Timezone</label><select id="tzsel"></select></div>
        </div>
      </div>
      <div class="card" id="bkCard">
        <div class="cbody" id="backup">
            <p class="hint">Your pictures aren't in the file.</p>
            <div class="actions"><button class="btn" id="bkExport">Export settings</button><button class="btn" id="bkImport">Import settings</button></div>
            <input type="file" id="bkFile" accept=".json,application/json" hidden>
            <p class="hint" id="bkNote" role="status" hidden></p>
        </div>
      </div>
      <div class="card" id="evCard" hidden>
        <div class="cbody">
          <div class="ctl"><label for="evPregame">Heads-up before the start<small>Sends an event before your game, to turn on the TV.</small></label><select id="evPregame">
            <option value="0">Off</option><option value="5">5 minutes</option><option value="10">10 minutes</option><option value="15">15 minutes</option>
            <option value="30">30 minutes</option><option value="60">1 hour</option><option value="120">2 hours</option>
          </select></div>
          <label class="fl" for="evHook">Also post them to a web address<small>Sends events to Node-RED or a script. http:// only.</small></label>
          <input type="url" id="evHook" class="field" maxlength="160" placeholder="http://192.168.1.20:1880/gameday" autocomplete="off">
          <p class="hint" id="evHookRead" hidden></p>
          <div class="actions"><button class="btn primary" id="evSave">Save</button><button class="btn" id="evTest">Send a test event</button></div>
        </div>
      </div>
      <div class="card" id="netsCard" hidden>
        <div class="cbody">
          <p class="hint">The networks this panel knows.</p>
          <div id="nets"></div>
          <p class="hint" id="netsEmpty" hidden>No saved networks.</p>
          <p class="hint" id="netMsg" role="status" hidden></p>
          <div class="actions" id="netAddRow"><button class="btn" id="netAdd">Join another network</button></div>
          <div id="netForm" hidden>
            <div id="netScan">
              <div class="nethead"><span class="fl">Networks nearby<small>The 2.4 GHz networks the panel can see, strongest first. Tap one to use it.</small></span><button class="btn" id="netRescan">Look again</button></div>
              <p class="hint" id="netScanMsg" role="status" hidden></p>
              <div id="netNearby"></div>
            </div>
            <label class="fl" for="netName">Network name<small>Or type it, for a hidden network. 2.4 GHz only. The panel saves it, then offers to switch if it can see it.</small></label>
            <input type="text" id="netName" class="field" maxlength="32" autocomplete="off" autocapitalize="none" spellcheck="false" enterkeyhint="next">
            <label class="fl" for="netPass">Password<small>Blank for an open network.</small></label>
            <input type="password" id="netPass" class="field" maxlength="64" autocomplete="new-password" enterkeyhint="done">
            <button class="linkbtn" id="netSee" aria-pressed="false">Show password</button>
            <div class="actions"><button class="btn primary" id="netSave">Save</button><button class="btn" id="netCancel">Cancel</button></div>
          </div>
        </div>
      </div>
      <div class="card remoteadd" id="remoteAdd" hidden>
        <div class="cbody">
        <button class="raddbtn" id="remoteAddBtn" aria-expanded="false"><span class="xname"><span>Add a remote</span></span><svg class="chev" viewBox="0 0 24 24" aria-hidden="true"><path d="M9 6l6 6-6 6"/></svg></button>
        <small class="raddsub">Works with the WiZmote · <a href="https://docs.gameday-scoreboard.com/using/remote/" target="_blank" rel="noopener" id="remoteGetOne">Get one</a></small>
        <div id="remotePair" hidden>
          <p class="hint" id="remotePairMsg" role="status"></p>
          <div class="actions" id="remotePairActs"></div>
        </div>
        </div>
      </div>
      <div class="card" id="remoteCard" hidden>
        <div class="cbody">
          <div class="ctl"><label>Status</label><span class="val" id="wizStatus"></span></div>
          <p class="hint" id="remoteSwapMsg" role="status" hidden></p>
          <div class="actions" id="remoteActions"><button class="btn" id="remoteSwap">Pair a different remote</button></div>
          <p class="hint" id="remoteBtnHint">Choose what remote buttons 1 to 4 show. A button that picks teams, a playlist or Live games also brings the panel back to the scoreboard.</p>
          <div id="remoteBtns"></div>
        </div>
      </div>
      <div class="card" id="matrixCard">
        <div class="cbody">
          <div class="panels" id="panels">
            <button class="panelpick" data-cols="2">
              <svg viewBox="0 0 96 48" aria-hidden="true"><rect x="12" y="6" width="72" height="36" rx="3"/></svg>
              <span>128x64</span>
            </button>
            <button class="panelpick" data-cols="1">
              <svg viewBox="0 0 96 48" aria-hidden="true"><rect x="30" y="6" width="36" height="36" rx="3"/></svg>
              <span>64x64</span>
            </button>
            <button class="panelpick" data-cols="3">
              <svg viewBox="0 0 96 48" aria-hidden="true"><rect x="9" y="10" width="78" height="26" rx="3"/></svg>
              <span>192x64</span>
            </button>
            <button class="panelpick" data-cols="4">
              <svg viewBox="0 0 96 48" aria-hidden="true"><rect x="4" y="14" width="88" height="22" rx="3"/><line x1="48" y1="14" x2="48" y2="36"/></svg>
              <span>256x64</span>
            </button>
            <button class="panelpick" data-cols="2x2">
              <svg viewBox="0 0 96 48" aria-hidden="true"><rect x="26" y="2" width="44" height="44" rx="3"/><line x1="26" y1="24" x2="70" y2="24"/></svg>
              <span>128x128</span>
            </button>
          </div>
          <div id="bigRows" hidden>
            <div class="bigrow" id="bigShowsRow">
              <label id="bigShowsLabel">Layout</label>
              <div class="panels" role="radiogroup" aria-labelledby="bigShowsLabel">
                <button class="panelpick bigpick" role="radio" data-big="game">One game, full screen</button>
                <button class="panelpick bigpick" role="radio" data-big="scores">Game + other scores</button>
              </div>
            </div>
            <div class="ctl bigrow" id="serpRow" hidden><label>Serpentine<small>Turn on if one panel is mounted upside down because the HUB75 cable between them is short.</small></label><button class="sw" id="serpSw" role="switch" aria-label="Serpentine"></button></div>
          </div>
          <p class="hint" id="panelsHint">Two 64x64 side by side count as 128x64. Changing it restarts the panel.</p>
        </div>
      </div>
      <div class="card" id="checkCard">
        <div class="cbody" id="checkList"></div>
      </div>
      <div class="card" id="diagCard">
        <div class="cbody">
          <div id="health" hidden>
            <div class="ctl"><label>Last restart<small id="hBoots"></small></label><span class="val" id="hStart"></span></div>
            <div class="ctl"><label>Trouble since power on<small>Crashes, freezes and power dips</small></label><span class="val" id="hFault"></span></div>
            <div class="ctl"><label>Free memory</label><span class="val" id="hHeap"></span></div>
            <div class="ctl" id="hTempRow" hidden><label>Chip temperature<small>At 75 C the panel shows a thermometer until it cools</small></label><span class="val" id="hTemp"></span></div>
            <div class="ctl" id="hPowerRow" hidden><label>Power dips<small>Brownout restarts since the panel was made</small></label><span class="val" id="hPower"></span></div>
            <div class="ctl"><label>Last ESPN read</label><span class="val" id="hEspn"></span></div>
            <div class="ctl" id="hNudgeRow" hidden><label>Update ready on the ticker<small>An hour a day from 5 PM while a release waits, never during a live game</small></label><span class="val" id="hNudge"></span></div>
            <div class="ctl"><label>Firmware</label><span class="val" id="hFw"></span></div>
          </div>
          <div class="ctl"><label>Signal</label><span class="val" id="rssi"></span></div>
          <div id="diagCtls"></div>
          <div id="wifiDiag" hidden>
            <p class="weak" id="wifiWeak" role="status" hidden>Weak signal. Move the panel closer to the router, or the router closer to the panel.</p>
            <div class="spark" id="wifiSparkBox" hidden>
              <svg id="wifiSpark" viewBox="0 0 288 48" preserveAspectRatio="none" role="img"></svg>
              <div class="sparklbl"><span id="wifiFrom"></span><span>Dashed: weak below -75 dBm</span><span>Now</span></div>
            </div>
            <div class="ctl"><label>Wi-Fi drops<small id="wifiLast"></small></label><span class="val" id="wifiDrops"></span></div>
          </div>
          <div class="ctl"><label>Free PSRAM</label><span class="val" id="psram"></span></div>
          <div class="ctl"><label>ESPN data<small>Scores and logos since the panel started</small></label><span class="val" id="espnData"></span></div>
        </div>
      </div>
      <div class="card" id="helpCard"><button id="reportOpen">Report a problem</button></div>
      <div class="card dangercard" id="resetCard">
        <div class="cbody">
          <div id="resetActions"></div>
        </div>
      </div>
      <div class="card" id="fccCard">
        <div class="cbody">
          <div class="ctl"><label>FCC ID<small>Shows it on the panel for about 80 seconds.</small></label><button class="btn" id="fccShow">Show on panel</button></div>
        </div>
      </div>
      <p id="ideasLink" hidden><a href="#" id="ideasOpen">Suggest an idea</a></p>
    </div>

    <p class="foot">
      <span id="ver"></span><span>·</span>
      <a href="https://github.com/gameday-scoreboard/gameday-scoreboard" target="_blank" rel="noopener">gameday-scoreboard</a>
      <span>·</span><span>scores from ESPN</span>
      <br><span id="credit">© 2026 Brandon Harvey</span><span>·</span>
      <a href="https://github.com/gameday-scoreboard/gameday-scoreboard/blob/main/NOTICE.md" target="_blank" rel="noopener">GPLv3</a>
    </p>
  </div>

  <div class="modal" id="modal">
    <div class="sheet">
      <div class="head">
        <input type="search" id="q" autocomplete="off">
        <div class="tabs" role="tablist" aria-label="Leagues"></div>
        <button class="btn" id="close">Done</button>
      </div>
      <div class="favcount" id="favCount" role="status" hidden></div>
      <div class="tiles" id="tiles" role="tabpanel"></div>
    </div>
  </div>
  <div class="modal" id="pansModal" role="dialog" aria-modal="true" aria-labelledby="pansTitle">
    <div class="sheet pans-sheet">
      <div class="panshead">
        <div><h2 id="pansTitle">Your panels</h2><p class="hint" id="pansSub"></p></div>
        <button class="btn" id="pansAll" hidden></button>
        <button class="btn primary" id="pansClose">Done</button>
      </div>
      <div class="pans" id="pansList" role="list"></div>
      <div class="ctl" id="pansTeam" hidden><label>Link scoreboards<small>Each shows a different live game, and they celebrate together. More on the Teams tab.</small></label><button class="sw" id="pansTeamSw" aria-label="Link scoreboards"></button></div>
      <div class="pansfoot">
        <p class="hint" id="pansStatus" role="status"></p>
        <button class="btn" id="pansScan">Search the whole network</button>
      </div>
    </div>
  </div>
  <div class="modal" id="ideasModal" role="dialog" aria-modal="true" aria-labelledby="ideasTitle">
    <div class="sheet ideas-sheet">
      <h2 id="ideasTitle">Help shape Game Day</h2>
      <p class="hint">Suggest an idea or a change</p>
      <form id="ideasForm" novalidate>
        <label class="ifield"><span>Your idea</span><textarea class="field" id="ideaText" maxlength="2000" rows="4"></textarea></label>
        <label class="ifield" id="ideaAboutRow" hidden><span>About <small>(optional)</small></span><select class="field" id="ideaAbout"><option value="">Choose one</option></select></label>
        <label class="ifield"><span>Email <small>(optional)</small></span><input class="field" type="email" id="ideaEmail" autocomplete="email"><small>So we can ask you about it, and tell you if it happens.</small></label>
        <label class="icheck"><input type="checkbox" id="ideaInvite"> Invite me to try ideas before they ship</label>
        <label class="icheck"><input type="checkbox" id="ideaDetails" checked> Include my panel details</label>
        <p class="hint ideadetails" id="ideaDetailsList"></p>
        <p class="ideamsg" id="ideaMsg" role="status"></p>
        <div class="actions"><button type="button" class="btn" id="ideaCancel">Close</button><button type="submit" class="btn primary" id="ideaSend">Send</button></div>
      </form>
      <p class="hint">Or try what's coming next in the <a href="https://lab.gameday-scoreboard.com" target="_blank" rel="noopener">Beta Lab</a>.</p>
    </div>
  </div>
  <div class="modal" id="reportModal" role="dialog" aria-modal="true" aria-labelledby="reportTitle">
    <div class="sheet ideas-sheet">
      <h2 id="reportTitle">Report a problem</h2>
      <p class="hint">Goes to Game Day support when you press Send. Nothing is sent before that, and closing this sends nothing. <a href="https://install.gameday-scoreboard.com/privacy/#problem-reports" target="_blank" rel="noopener">What a report holds</a></p>
      <form id="reportForm" novalidate>
        <label class="ifield"><span>Email</span><input class="field" type="email" id="reportEmail" autocomplete="email" maxlength="200"><small>Where we reply.</small></label>
        <label class="ifield"><span>What happened</span><textarea class="field" id="reportText" maxlength="4000" rows="4"></textarea><small>What the panel did or showed, and when.</small></label>
        <label class="icheck"><input type="checkbox" id="reportLog" checked> Include recent log</label>
        <p class="hint ideadetails">The panel's recent warnings and errors. We'll help you either way.</p>
        <details class="rsent" id="reportSent">
          <summary>What gets sent</summary>
          <p class="hint" id="reportStatus" role="status"></p>
          <dl class="rfacts" id="reportFacts"></dl>
          <button type="button" class="linkbtn" id="reportRawBtn" aria-expanded="false">Show the raw report</button>
          <pre class="rraw" id="reportRaw" hidden></pre>
        </details>
        <p class="ideamsg" id="reportMsg" role="status"></p>
        <div class="actions"><button type="button" class="btn" id="reportCancel">Close</button><button type="submit" class="btn primary" id="reportSend">Send</button></div>
      </form>
    </div>
  </div>
  <div class="modal" id="betaModal" role="dialog" aria-modal="true" aria-labelledby="betaTitle">
    <div class="sheet ideas-sheet beta-sheet">
      <h2 id="betaTitle"></h2>
      <p class="hint">Your panel just updated. Thanks for testing.</p>
      <div id="betaBody"></div>
      <div class="actions"><button type="button" class="btn primary" id="betaDone">Got it</button><button type="button" class="linkbtn" id="betaBroken">Something's broken</button></div>
    </div>
  </div>
  <div class="wiz" id="wiz" role="dialog" aria-modal="true" aria-labelledby="wizTitle" hidden>
    <div class="wizsheet">
      <div class="wizhead"><button class="linkbtn" id="wizBack">Back</button><span class="wizstep" id="wizStep"></span><button class="wizx" id="wizClose" aria-label="Close setup">✕</button></div>
      <h2 id="wizTitle"></h2>
      <div id="wizBody"></div>
      <div class="wizfoot"><button class="btn" id="wizSkip">Skip</button><button class="btn primary" id="wizNext">Next</button></div>
    </div>
  </div>
  <div class="keeper" id="keeper" role="dialog" aria-modal="true" aria-label="Keep score" hidden>
    <div class="kapp" id="kApp"></div>
    <div class="ksheet" id="kSheet" hidden><div></div></div>
  </div>
  <div class="toast" id="toast" role="status"></div>`;

  // The panel's own page has no viewport tag, so a phone would lay this out
  // as a zoomed-out desktop page.
  if (!document.querySelector("meta[name=viewport]")) {
    const m = document.createElement("meta");
    m.name = "viewport";
    m.content = "width=device-width, initial-scale=1, viewport-fit=cover";
    document.head.appendChild(m);
  }
  // ---- look: Phone (the system's light or dark), Light or Dark --------------
  // Kept in this browser only; the panel has no say in how its page looks.
  const sysLight = matchMedia("(prefers-color-scheme: light)");
  let look = "phone";
  try { look = localStorage.getItem("look") || "phone"; } catch (_) {}
  const lookButtons = Array.from(document.querySelectorAll(".seg3 [data-look]"));
  const applyLook = () => {
    document.documentElement.classList.toggle("light", look === "light" || (look === "phone" && sysLight.matches));
    for (const b of lookButtons) b.setAttribute("aria-checked", String(b.dataset.look === look));
    for (const img of document.querySelectorAll('img[src*="/teamlogos/"]')) {
      if (!img.closest("#board")) img.src = img.src.replace(/\/500(-dark)?\//, lightLook() ? "/500/" : "/500-dark/");
    }
  };
  sysLight.addEventListener("change", applyLook);
  for (const b of lookButtons) {
    b.onclick = () => {
      look = b.dataset.look;
      try { localStorage.setItem("look", look); } catch (_) {}
      applyLook();
      rowsSoon();
    };
  }
  applyLook();

  // The name stays in a slim bar along the top once the big one scrolls away.
  new IntersectionObserver(([e]) => document.body.classList.toggle("scrolled", !e.isIntersecting && e.boundingClientRect.top < 0))
    .observe($("#devname"));

  // ---- the lists and their pages ----------------------------------------
  // Home, Teams, Pictures (only on a panel with a picture library), Display
  // and Device, the apps' tabs. Teams, Display and Device are lists of rows
  // (PAGE.lists), and each row opens its own page. The one open is in the
  // address (#display/night), so a reload stays on it and the phone's Back
  // goes back to the list. On a computer the list stays beside the page.
  const styleVars = (o) => Object.entries(o).map(([k, v]) => `--${k}:${v}`).join(";");
  document.head.appendChild(el("style", null, `:root{${styleVars(PAGE.size)}}:root:not(.light){${styleVars(PAGE.color.dark)}}:root.light{${styleVars(PAGE.color.light)}}`));
  for (const [k, name] of PAGE.tabs) {
    const b = $("#tab-" + k);
    b.querySelector("span").textContent = name;
    b.parentElement.appendChild(b);
  }
  const paneTabs = Array.from(document.querySelectorAll(".tabbar [role=tab]"));
  const wide = matchMedia("(min-width: 900px)");
  let curPane = "";
  let curRow = "";  // the row whose page is open, "" for the list
  // What a tab does when it opens: the Pictures tab builds its grid then.
  const paneOpens = {};
  let mirrorBack = null;  // draws the live picture when Home comes back, once the page is set up
  let offerLeft = null;  // Team up's card goes once it has said its piece
  const tabName = (k) => (PAGE.tabs.find((t) => t[0] === k) || ["", ""])[1];
  const ROWS = {};  // by address: the row, its button, its page
  const store = $("#store");
  const LISTS = {};
  for (const tab of Object.keys(PAGE.lists)) {
    LISTS[tab] = [];
    const host = $("#list-" + tab);
    for (const g of PAGE.lists[tab]) {
      const group = el("section", "rgroup");
      if (g.name) group.appendChild(el("h2", "rgh", g.name));
      const box = el("div", "rlist");
      group.appendChild(box);
      for (const r of g.rows) {
        const at = tab + "/" + r.id;
        const b = el("button", "row");
        b.innerHTML = ico(r.icon) + '<span class="rn"></span><span class="rv"></span>' + CHEV;
        b.querySelector(".rn").textContent = r.name;
        b.id = "row-" + tab + "-" + r.id;
        b.onclick = () => (byRow(DO, at) ? byRow(DO, at)() : go(at));
        box.appendChild(b);
        const x = (ROWS[at] = { at, tab, r, btn: b, group, cards: [], page: null });
        LISTS[tab].push(x);
        if (!r.cards) continue;
        const page = (x.page = el("section", "rowpage"));
        page.id = "page-" + tab + "-" + r.id;
        page.hidden = true;
        const back = el("button", "back");
        back.onclick = () => goBack();
        const h = el("h2", "rowtitle", r.name);
        h.tabIndex = -1;
        h.id = page.id + "-t";
        page.setAttribute("aria-labelledby", h.id);
        page.append(back, h);
        if (r.say) page.appendChild(el("p", "say", r.say));
        x.none = el("p", "say", "Nothing to set here on this panel.");
        x.none.hidden = true;
        page.appendChild(x.none);
        for (const id of r.cards) {
          const c = document.getElementById(id);
          x.cards.push(c);
          page.appendChild(c);
        }
        $("#det-" + tab).appendChild(page);
      }
      if (host) host.appendChild(group);
    }
  }
  // Home, in PAGE's order.
  const doGrid = $("#doGrid");
  for (const d of PAGE.doNow) {
    const b = el("button", "dobtn");
    b.id = d.id;
    b.innerHTML = ico(d.icon) + "<b></b><small></small>";
    b.querySelector("b").textContent = d.name;
    b.querySelector("small").textContent = d.say;
    doGrid.appendChild(b);
  }
  for (const side of ["left", "right"]) {
    const col = el("div", "hcol");
    for (const id of PAGE.home[side]) col.appendChild(document.getElementById(id));
    $("#home").appendChild(col);
  }
  // A row on Home that opens another tab's page.
  const jumpRow = (host, name, at, now) => {
    const b = el("button", "row");
    b.innerHTML = '<span class="rn"></span><span class="rv"></span>' + CHEV;
    b.querySelector(".rn").textContent = name;
    b.onclick = () => go(at);
    host.appendChild(b);
    return { b, at, now };
  };

  // A row moved to another tab keeps its links, its value and its old address.
  const rowId = (at) => at.slice(at.indexOf("/") + 1);
  const movedTo = (at) => {
    if (ROWS[at] || !at.includes("/")) return at;
    const x = Object.values(ROWS).find((y) => y.r.id === rowId(at));
    return x ? x.at : at;
  };
  const byRow = (map, at) => map[at] || (at.startsWith("board/") ? null : map[Object.keys(map).find((k) => rowId(k) === rowId(at))]);
  const rowUp = (x) => !x.r.cards ? x.r.id !== "idea" || !$("#ideasLink").hidden
    : !!x.r.to && !!S && x.away ? true : x.cards.some((c) => !c.hidden);
  // Picked once the settings are in, and kept while the panel has it: a page
  // that changed as the rest came in would move under a tap.
  const firsts = {};
  const firstRow = (tab) => {
    if (S && !(firsts[tab] && rowUp(firsts[tab]))) firsts[tab] = (LISTS[tab] || []).find((x) => x.page && rowUp(x));
    return firsts[tab];
  };
  // The page on screen: the one opened, or a computer's first one.
  const openPage = () => {
    if (curRow) return ROWS[curPane + "/" + curRow];
    return wide.matches && $("#list-" + curPane) ? firstRow(curPane) : undefined;
  };
  // Rows show what they are set to. One whose parts this panel lacks goes,
  // and so does a group with no rows left.
  const drawRows = () => {
    for (const x of Object.values(ROWS)) {
      x.away = !!x.r.to && !!S && S.pics !== undefined && x.cards.every((c) => c.hidden);
      x.btn.hidden = !rowUp(x);
      const now = byRow(NOW, x.at), v = S && now ? now() : "";
      const val = x.btn.querySelector(".rv");
      if (val.textContent !== v) val.textContent = v;
    }
    for (const x of Object.values(ROWS)) x.group.hidden = ![...x.group.querySelectorAll(".row")].some((b) => !b.hidden);
    const up = openPage();
    // The parts of this one are on a tab of their own here.
    if (curRow && up && up.away) {
      history.replaceState(history.state, "", hashOf(up.r.to));
      return route(up.r.to);
    }
    for (const x of LISTS[curPane] || []) {
      if (x.page) x.page.hidden = x !== up;
      if (x === up) x.btn.setAttribute("aria-current", "page");
      else x.btn.removeAttribute("aria-current");
    }
    // Opened by its address, on a panel without it.
    if (up && S) up.none.hidden = rowUp(up);
    const pane = $("#pane-" + curPane);
    if (pane) pane.classList.toggle("open", !!curRow);
    $("#home").hidden = curPane === "board" && !!curRow;
  };
  let rowsDue = 0;
  const rowsSoon = () => { if (!rowsDue) rowsDue = requestAnimationFrame(() => { rowsDue = 0; drawHome(); drawRows(); if (finding) freshFind(); }); };

  // Where each list was scrolled to, for the way back.
  const listScroll = {};
  const cameFrom = () => (history.state && history.state.from) || "";
  // The tab lit in the bar. On a phone a page keeps the tab it was opened
  // from, where Back goes; on a computer its own tab's list is beside it.
  const litTab = () => {
    const root = !wide.matches && curRow && history.state && history.state.root;
    return paneTabs.some((b) => b.dataset.tab === root && !b.hidden) ? root : curPane;
  };
  const paintTabs = () => {
    const lit = litTab();
    for (const b of paneTabs) {
      const on = b.dataset.tab === lit;
      b.setAttribute("aria-selected", String(on));
      b.tabIndex = on ? 0 : -1;
    }
  };
  const paintBack = () => {
    // A tab's first page can still have the way back of when it was opened.
    for (const b of document.querySelectorAll(".back.must")) b.classList.remove("must");
    const x = curRow && ROWS[curPane + "/" + curRow];
    if (!x) return;
    const b = x.page.querySelector(".back");
    b.innerHTML = '<svg class="chev" viewBox="0 0 24 24" aria-hidden="true"><path d="M15 6l-6 6 6 6"/></svg><span></span>';
    const from = cameFrom();
    b.lastChild.textContent = tabName(from.split("/")[0] || curPane);
    // On a computer the list is beside it, unless the way in was another tab.
    b.classList.toggle("must", curPane === "board" || (!!from && from.split("/")[0] !== curPane));
  };
  const here = () => curPane + (curRow ? "/" + curRow : "");
  const hashOf = (at) => (at === "board" ? location.pathname + location.search : "#" + at);
  // Show an address. The history is the caller's.
  const route = (at) => {
    let [tab, row = ""] = movedTo(String(at || "board").replace(/^customize/, "display")).split("/");
    if (tab === "home") tab = "board";
    if (!paneTabs.some((b) => b.dataset.tab === tab && !b.hidden)) { tab = "board"; row = ""; }
    if (!(ROWS[tab + "/" + row] || {}).page) row = "";
    const was = curPane;
    const left = here();
    curRow = row;
    if (tab !== was) {
      curPane = tab;
      if (offerLeft) offerLeft();
      for (const p of document.querySelectorAll(".pane")) p.hidden = p.dataset.tab !== tab;
      if (paneOpens[tab]) paneOpens[tab]();
    }
    if (left === "teams/live" && here() !== left) leaveLive();
    if (left === "teams/playlists" && here() !== left) leaveLists();
    drawRows();
    if (mirrorBack) mirrorBack();
    paintBack();
    paintTabs();
  };
  // Open a tab or a row's page from inside the page. A phone gets a step to
  // go Back over; so does a jump to another tab.
  const go = (at, hit) => {
    at = movedTo(at);
    if (ROWS[at] && ROWS[at].away) at = ROWS[at].r.to;
    const old = here();
    if (at === old && !hit) return finding ? leaveFind() : undefined;
    const [tab] = at.split("/");
    const list = old === curPane;
    if (list) listScroll[curPane] = finding ? { y: finding.y, id: "findOpen" } : { y: scrollY, id: document.activeElement && document.activeElement.id };
    const step = finding || tab !== curPane || !wide.matches || !$("#list-" + tab);
    const root = litTab();
    if (finding) {
      // The search's own step in the history becomes the page it opened.
      const from = finding.from;
      closeFind();
      history.replaceState({ row: true, from, root }, "", hashOf(at));
    } else history[step ? "pushState" : "replaceState"](step ? { row: true, from: old, root } : history.state, "", hashOf(at));
    route(at);
    const x = ROWS[curPane + "/" + curRow];
    if (x) {
      if (step) scrollTo(0, 0);
      else if (x.page.getBoundingClientRect().top < 0) scrollTo(0, 0);
      x.page.querySelector(".rowtitle").focus({ preventScroll: true });
    } else scrollTo(0, 0);
    if (hit) point(hit);
  };
  const goBack = () => {
    if (history.state && history.state.row) return history.back();
    history.replaceState(null, "", hashOf(curPane));
    backTo(curPane);
  };
  // Back on a list: where it was, with the row that was open in focus.
  const backTo = (at) => {
    const was = curRow ? "row-" + curPane + "-" + curRow : "";
    route(at);
    if (curRow) return scrollTo(0, 0);
    const s = listScroll[curPane];
    scrollTo(0, s ? s.y : 0);
    const b = document.getElementById((s && s.id) || was);
    if (b && !b.hidden) b.focus({ preventScroll: true });
  };
  // Mark the part a search or a link was after.
  const point = (hit) => {
    const n = typeof hit === "string" ? document.querySelector(hit) : hit;
    if (!n) return;
    n.scrollIntoView({ block: "center" });
    n.classList.add("hit");
    setTimeout(() => n.classList.remove("hit"), 2600);
    const f = n.matches("button, input, select, textarea") ? n : n.querySelector("button:not([hidden]), input, select, textarea");
    if (f && f.offsetParent) f.focus({ preventScroll: true });
  };
  // A tab by itself: its list, or Home. The first tab after Home is a step, so
  // Back goes Home and then away. A tap on Home from there leaves a second
  // Home in the history, which Back steps over.
  const twinState = () => !!(history.state && history.state.twin);
  let twin = twinState();
  const showPane = (k) => {
    if (finding) closeFind();
    const was = here();
    route(k);
    const step = was === "board" && here() !== was && !twin;
    twin = here() === "board" && (twin || !!(history.state && history.state.tab));
    history[step ? "pushState" : "replaceState"]({ twin, tab: here() !== "board" && (step || was === "board" || !!(history.state && history.state.tab)) }, "", hashOf(here()));
  };
  paneTabs.forEach((b) => {
    b.onclick = () => {
      showPane(b.dataset.tab);
      window.scrollTo(0, 0);
    };
    b.onkeydown = (ev) => {
      const step = ev.key === "ArrowRight" ? 1 : ev.key === "ArrowLeft" ? -1 : 0;
      if (!step) return;
      let next = b;
      do next = paneTabs[(paneTabs.indexOf(next) + step + paneTabs.length) % paneTabs.length]; while (next.hidden);
      next.focus();
      next.click();
    };
  });
  addEventListener("popstate", () => {
    const at = location.hash.slice(1).split(";p=")[0];
    if (at === "keep") return;
    if (at === "find") return openFind();
    if (finding) {
      closeFind();
      // Back where the search was opened, which hasn't moved under it.
      if (hashOf(here()) === (at ? "#" + at : hashOf("board"))) {
        twin = twinState();
        $("#findOpen").focus({ preventScroll: true });
        return;
      }
    }
    const over = twin && !twinState() && !at;
    twin = twinState();
    backTo(at);
    if (over) history.back();
  });
  wide.addEventListener("change", () => { drawRows(); paintBack(); paintTabs(); });

  // ---- Back and the boxes over the page ----------------------------------
  // An open box (the team picker, a picture's sheet) is a step in the history,
  // so a phone's Back closes it and stays on the page under it.
  const topBox = () => [...document.querySelectorAll(".lsheet, .modal.open")].filter((n) => !n.hidden).pop();
  let boxStep = false, boxBack = false;
  const boxSync = () => {
    const open = !!topBox();
    if (open === boxStep) return;
    boxStep = open;
    if (open) history.pushState({ ...history.state, box: true }, "", location.href);
    else if (history.state && history.state.box) { boxBack = true; history.back(); }
  };
  if (history.state && history.state.box) history.replaceState({ ...history.state, box: false }, "", location.href);
  // This must run before the page's own Back, so it takes the event first.
  addEventListener("popstate", (ev) => {
    const box = topBox();
    if (boxBack) boxBack = false;
    else if (box && boxStep) {
      boxStep = false;
      // Each box closes on a tap beside it.
      box.click();
      boxSync();
    } else if (history.state && history.state.box) history.back();
    else return;
    ev.stopImmediatePropagation();
  }, true);
  const boxes = new MutationObserver(boxSync);
  boxes.observe(document.body, { childList: true });
  document.querySelectorAll(".modal").forEach((n) => boxes.observe(n, { attributes: true, attributeFilter: ["class"] }));

  // ---- the search --------------------------------------------------------
  // Finds a row by its name or by other words for it, and any setting by the
  // text on its own page. Read from the page as it is, so a setting this
  // panel lacks never comes up.
  let finding = null;
  const ownText = (n) => [...n.childNodes].filter((c) => c.nodeType === 3 || (c.nodeType === 1 && !c.matches("small, svg, select, input, .chev"))).map((c) => c.textContent).join(" ").replace(/\s+/g, " ").trim();
  const partUp = (n, page) => { for (let p = n; p && p !== page; p = p.parentElement) if (p.hidden) return false; return true; };
  const findIndex = () => {
    const out = [];
    for (const x of Object.values(ROWS)) {
      if (x.btn.hidden) continue;
      const now = x.btn.querySelector(".rv").textContent;
      const words = [x.r.words, x.r.say].join(" ");
      const top = { name: x.r.name, words, now, place: tabName(x.tab), icon: x.r.icon, rank: 0, open: () => x.btn.click() };
      out.push(top);
      if (!x.page || x.away) continue;
      const first = out.length;
      for (const n of x.page.querySelectorAll(".card .ctl > label, .card label.fl, .card .pgsub, .card h3, .card .actions > .btn, .card .xname")) {
        if (!partUp(n, x.page) || n.closest(PAGE.unlisted)) continue;
        const name = ownText(n);
        const small = n.querySelector("small");
        if (!name || name === x.r.name) continue;
        const box = n.closest(".ctl") || (n.matches(".fl, .pgsub, h3") ? n : n.closest(".xrow") || n);
        out.push({ name, words: (small ? small.textContent : "") + " " + x.r.name, now: "", place: tabName(x.tab) + ", " + x.r.name, icon: x.r.icon, rank: 1, open: () => go(x.at, box) });
      }
      // A page with one setting is its row, so the two don't list twice.
      if (out.length === first + 1) top.words += " " + out.pop().name;
    }
    for (const [name, words, to] of PAGE.find) {
      const cut = to.indexOf(" ");
      const at = to.slice(0, cut), hit = to.slice(cut + 1);
      const n = document.querySelector(hit);
      if (n && partUp(n, n.closest(".rowpage") || $("#home"))) out.push({ name, words, now: "", place: tabName(at.split("/")[0]), icon: "home", rank: 0, open: () => go(at, hit) });
    }
    return out;
  };
  const DIGITS = { 1: "one", 2: "two", 4: "four" };
  const findWords = (t) => searchText(t).replace(/\bwi fi\b/g, "wifi").split(/[^a-z0-9°]+/).filter(Boolean).map((w) => DIGITS[w] || w);
  // The team a search names, when it isn't a favorite yet.
  const teamAsked = (ask) => TEAMS.find((t) => {
    const nick = findWords(shortTeam(t)), name = findWords(t[3]);
    return ask.join(" ").length > 3 && ask.every((w) => name.some((n) => n === w || (w.length > 4 && n.startsWith(w)))) && ask.some((w) => nick.includes(w)) && !favKeys.includes(keyOf(t));
  });
  const drawFind = () => {
    const typed = findWords($("#findBox").value);
    const ask = typed.filter((w) => !PAGE.skip.includes(w));
    if (!ask.length) ask.push(...typed);
    const host = $("#findList");
    host.textContent = "";
    finding.shown = [];
    const note = $("#findNote");
    if (!ask.length) return (note.textContent = "Type what you want to change, like night, confetti or town.");
    // Every word has to fit. When nothing fits them all, the closest come up.
    let found = finding.index.map((e) => {
      const name = findWords(e.name), all = name.concat(findWords(e.words));
      const fit = ask.filter((w) => all.some((a) => (w.length < 3 && w !== ask[ask.length - 1] ? a === w : a.startsWith(w) || (w.length > 3 && a.includes(w))))).length;
      const hits = ask.filter((w) => name.some((a) => a.startsWith(w))).length;
      return { e, fit, hits, score: hits * 10 + (name[0] || "").startsWith(ask[0]) * 5 - e.rank * 4 };
    });
    const best = Math.max(...found.map((f) => f.fit));
    // A favorite is already in the list by name.
    const team = found.some((f) => f.hits === ask.length) ? null : teamAsked(ask);
    found = found.filter((f) => best && f.fit === (team ? ask.length : best)).sort((a, b) => b.score - a.score).slice(0, 12);
    if (team) found.unshift({ e: { name: "Add " + team[3], now: "", place: tabName("teams") + ", Add a team", icon: "plus", open: () => { ROWS[movedTo("teams/add")].btn.click(); $("#q").value = team[3]; $("#q").oninput(); } } });
    note.textContent = !S ? "Still loading your panel's settings." : found.length ? found.length + (found.length === 1 ? " setting" : " settings") : "Nothing found. Try another word, like dark, town or logo.";
    finding.shown = found.map((f) => f.e);
    for (const { e } of found) {
      const b = el("button", "row");
      b.innerHTML = ico(e.icon) + '<span class="rn"><span></span><small></small></span><span class="rv"></span>' + CHEV;
      b.querySelector(".rn span").textContent = e.name;
      b.querySelector("small").textContent = e.place;
      b.querySelector(".rv").textContent = e.now;
      b.onclick = e.open;
      host.appendChild(b);
    }
  };
  // The settings came in, or a part of the page came or went, with the search
  // open: what it looks through is read again.
  const freshFind = () => {
    const index = findIndex(), names = (list) => list.map((e) => e.place + e.name).join();
    // The same settings: what each is set to is written over the old, in place.
    if (names(index) === names(finding.index)) {
      finding.index.forEach((e, i) => { e.now = index[i].now; });
      finding.shown.forEach((e, i) => $("#findList").children[i].querySelector(".rv").textContent = e.now);
    }
    if ((finding.ready === !!S && names(index) === names(finding.index)) || $("#findList").contains(document.activeElement)) return;
    finding.ready = !!S;
    finding.index = index;
    drawFind();
  };
  const openFind = () => {
    if (finding) return;
    finding = { from: here(), index: findIndex(), y: scrollY, ready: !!S };
    $("#panes").hidden = true;
    $("#finder").hidden = false;
    $("#findOpen").setAttribute("aria-expanded", "true");
    $("#findBox").value = "";
    drawFind();
    scrollTo(0, 0);
    $("#findBox").focus();
  };
  const closeFind = () => {
    const y = finding.y;
    finding = null;
    $("#panes").hidden = false;
    $("#finder").hidden = true;
    if (mirrorBack) mirrorBack();
    $("#findOpen").setAttribute("aria-expanded", "false");
    scrollTo(0, y);
  };
  const askFind = () => {
    if (finding) return $("#findBox").focus();
    history.pushState({ find: true, from: here() }, "", "#find");
    openFind();
  };
  const leaveFind = () => {
    if (history.state && history.state.find) history.back();
    else { closeFind(); history.replaceState(null, "", hashOf(here())); }
    $("#findOpen").focus({ preventScroll: true });
  };
  $("#findOpen").onclick = () => (finding ? leaveFind() : askFind());
  $("#findClose").onclick = leaveFind;
  $("#findBox").oninput = drawFind;
  $("#finder").onkeydown = (ev) => {
    if (ev.key === "Escape") { ev.preventDefault(); leaveFind(); }
    const all = [$("#findBox"), ...$("#findList").children];
    const step = ev.key === "ArrowDown" ? 1 : ev.key === "ArrowUp" ? -1 : 0;
    if (step) { ev.preventDefault(); (all[all.indexOf(document.activeElement) + step] || all[0]).focus(); }
    if (ev.key === "Enter" && ev.target === $("#findBox") && all[1]) all[1].click();
  };
  addEventListener("keydown", (ev) => {
    if (ev.key !== "/" || ev.metaKey || ev.ctrlKey || ev.target.closest("input, textarea, select, [aria-modal]")) return;
    ev.preventDefault();
    askFind();
  });

  // ---- dropdowns drawn as buttons ----------------------------------------
  // The dropdown stays and keeps the value; the buttons set it.
  const segs = PAGE.buttons.map((id) => {
    const sel = document.getElementById(id);
    const box = el("div", "seg");
    const label = document.querySelector(`label[for="${id}"]`);
    box.setAttribute("role", "radiogroup");
    box.setAttribute("aria-label", ownText(label));
    label.removeAttribute("for");
    sel.classList.add("segged");
    sel.after(box);
    sel.closest(".ctl").classList.add("segrow");
    const btns = [...sel.options].map((o) => {
      const b = el("button", null, o.textContent);
      b.type = "button";
      b.setAttribute("role", "radio");
      b.dataset.v = o.value;
      b.onclick = () => {
        if (sel.value === o.value) return;
        sel.value = o.value;
        sel.dispatchEvent(new Event("change"));
        paint();
      };
      b.onkeydown = (ev) => {
        const step = { ArrowRight: 1, ArrowDown: 1, ArrowLeft: -1, ArrowUp: -1 }[ev.key];
        if (!step) return;
        ev.preventDefault();
        const n = btns[(btns.indexOf(b) + step + btns.length) % btns.length];
        n.focus();
        n.click();
      };
      box.appendChild(b);
      return b;
    });
    const paint = () => btns.forEach((b) => {
      const on = b.dataset.v === sel.value;
      b.setAttribute("aria-checked", String(on));
      b.tabIndex = on || (!sel.value && b === btns[0]) ? 0 : -1;
    });
    paint();
    return paint;
  });

  // The Pictures tab shows once the library answers, so the address keeps the ask.
  // A link from another panel's page carries the panels it knows after the
  // tab, "#device;p=192.168.1.20,192.168.1.21" (panels.js link).
  const [askedTab, askedPans] = location.hash.slice(1).split(";p=");
  let askedPane = askedTab;
  let askedKeep = askedPane === "keep";  // the scorekeeper's address: it opens once the panel says it has one
  showPane(askedPane);

  // ---- helpers ---------------------------------------------------------
  let toastTimer;
  const toast = (t) => {
    const n = $("#toast");
    n.textContent = t;
    n.classList.add("on");
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => n.classList.remove("on"), 1800);
  };

  // Entity ids come as "domain/Name" (ESPHome 2026.x) or "domain-object_id"
  // (older builds). Control URLs are /{domain}/{entity name}/{action}, matched
  // against the entity's name, so the name is what goes in the URL.
  const domainOf = (e) => e.domain || String(e.id || "").split(/[\/-]/)[0];
  // A panel that lost power takes the connection and never answers, so every
  // post to it gives up after 8 seconds: a tap, the toast after it and the
  // settings posts queued behind it all wait on the answer. read(r) runs
  // inside the limit, for an answer whose body is read too.
  const ANSWER_MS = 8000;
  const fetchIn = async (url, init, read = (r) => r, ms = ANSWER_MS) => {
    const ctl = new AbortController();
    const timer = setTimeout(() => ctl.abort(), ms);
    try {
      const got = await read(await fetch(url, Object.assign({}, init, { signal: ctl.signal })));
      // An answer the limit cut off partway is no answer, whatever read made of it.
      if (ctl.signal.aborted) throw new DOMException("no answer", "AbortError");
      return got;
    } finally {
      clearTimeout(timer);
    }
  };
  // A post that takes the panel longer gets 30 seconds, and one with a file a
  // second more for each 8 KB: a panel on good Wi-Fi takes a 1 MB GIF at
  // about 50 KB a second, so weak Wi-Fi has room to finish.
  const SLOW_MS = 30000;
  const sendMs = (bytes) => SLOW_MS + bytes / 8;
  // An answer's JSON; {} for a refusal without one. A 200 whose body never
  // arrives throws as no answer does: the panel took that post, so nothing
  // sends it again by itself.
  const jsonOf = (r) => r.json().catch(() => { if (r.ok) throw new DOMException("no answer", "AbortError"); return {}; });
  // For fetchIn's read: the answer with its JSON.
  const withJson = async (r) => ({ ok: r.ok, status: r.status, j: await jsonOf(r) });
  // The panel takes one request at a time, so one the page gave up on may
  // still go through: the owner looks before doing it again.
  const LATE = "The panel didn't answer. Check the list before you try again.";
  const whyNot = (e) => (e.name === "AbortError" ? "no answer" : e.message || "network");
  const post = async (id, action, params, attempt = 0) => {
    const e = ents[id] || { id };
    const domain = domainOf(e);
    const target = e.name || String(id).split("/")[1] || String(id).split("-").slice(1).join("-");
    const qs = params
      ? "?" + Object.entries(params).map(([k, v]) => k + "=" + encodeURIComponent(v)).join("&")
      : "";
    try {
      const r = await fetchIn(`/${domain}/${encodeURIComponent(target)}/${action}${qs}`, { method: "POST" });
      if (!r.ok) throw new Error("HTTP " + r.status);
      return true;
    } catch (e) {
      const why = whyNot(e);
      // The device only has a handful of sockets; a busy moment is normal.
      // 8 seconds of silence isn't, and gets no second try.
      if (attempt < 1 && why !== "no answer") {
        await new Promise((res) => setTimeout(res, 500));
        return post(id, action, params, attempt + 1);
      }
      toast("Device did not respond (" + why + "). Try again.");
      return false;
    }
  };

  // ---- gameday routes ----------------------------------------------------
  const qs = (params) => Object.entries(params).map(([k, v]) => k + "=" + encodeURIComponent(v)).join("&");
  // A tap redraws from what it posted, not from the device's last answer: a
  // state read that left before the device applied the post still carries
  // the old value. Each posted setting is held here until a read shows it,
  // or a read that left after the device answered the post (APPLY_MS for
  // its main loop to apply it) comes back. Then the device's value wins.
  const APPLY_MS = 300;
  const held = {};       // key -> {v: the value as the state document has it, ack: when the post was answered}
  const ref = (key) => ({ l: key.split(":")[0], id: Number(key.split(":")[1]) });
  const stateForm = {
    mode: Number, rotate: Number, rotsec: Number, lockon: Number, release: Number, collide: Number,
    down: (v) => v === "1", count: (v) => v === "1", match: (v) => v === "1", play: (v) => v === "1", odds: (v) => v === "1", leaders: (v) => v === "1", scores: (v) => v === "1", catchup: (v) => v === "1", opp: (v) => v === "1",
    celebrate: Number, tv_delay: Number, bigplays: (v) => v === "1",
    best: (v) => v === "1",
    bootaddr: (v) => v === "1", today: (v) => v === "1", jump: (v) => v === "1", banner: (v) => v === "1", favtake: (v) => v === "1",
    countdown: (v) => v === "1", top25: (v) => v === "1", news: (v) => v === "1", gameleaders: (v) => v === "1",
    field: (v) => v === "1", winbar: (v) => v === "1", records: String, teamup: String, teamask: (v) => v === "1", autoupd: (v) => v === "1", beta: (v) => v === "1",
    // "next:0,clock:1" onto the list the page shows: the cards named change, the rest stay.
    cards: (v) => {
      const pairs = new Map(v.split(",").map((p) => p.split(":")));
      return ((S && S.cards) || []).map((c) => (pairs.has(c.id) ? Object.assign({}, c, { on: pairs.get(c.id) === "1" }) : c));
    },
    cdname: String, cddate: (v) => (v === "none" ? "" : v),
    town: String, wxon: (v) => v === "1", wxunit: Number, wxline: Number, wxlook: Number, wxsrc: Number, clklook: Number, clkdate: (v) => v === "1", clkwx: (v) => v === "1",
    leaderboards: (v) => {
      const m = lbParse(S && S.leaderboards);
      for (const [sport, keys] of lbParse(v)) m.set(sport, keys);
      return lbText(m);
    },
    // The adsb.lol key (flkey) and the weather's (wxkey) aren't here: the state only says whether one is set.
    flrad: Number, flface: Number, fllook: Number, fllooks: String, flside: Number, flempty: Number, fliss: (v) => v === "1", flevery: Number, flrx: String,
    flrare: Number, flkind: Number,
    golfscenes: String, golflook: Number, golfmoments: (v) => v === "1",
    ufccards: String, ufcfighters: String,
    f1scenes: String, f1moments: (v) => v === "1", f1driver: (v) => v.toUpperCase(), f1look: Number,
    live: (v) => v.split(",").filter(Boolean),
    livesp: String, games: Number, gameslook: Number,
    // An athlete's name rides after the id; a list sent without one keeps the name the panel has.
    favs: (v) => v.split(",").filter(Boolean).map((k) => {
      const r = ref(k);
      const was = ((S && S.favs) || []).find((f) => f && f.l === r.l && f.id === r.id);
      const name = k.split(":").slice(2).join(":") || (was && !teamByKey(r.l + ":" + r.id) && was.name);
      return name ? Object.assign(r, { name }) : r;
    }),
    // Teams as places in favs, which is how the state document lists them.
    lists: (v, slots = favSlots) => v.split(";").filter(Boolean).map((p) => {
      const [n, refs] = p.split("=");
      const keys = listToks(refs);
      return Object.assign({ n, f: slots.map((k, i) => (k && keys.includes(k) ? i : -1)).filter((i) => i >= 0) }, listOpts(keys));
    }),
    list: Number,
    // Effect playlists (fx_playlists.h) from their set text, as the state lists them.
    fxlists: (v) => fxFromText(v),
    fxlist: Number,
    rots: String, rot: (v) => v === "1", rotrow: Number, rothold: (v) => v !== "0",
    sport: (v) => (v === "none" ? "" : v),
    tourney: (v) => (v === "none" ? "" : v),
    remote1: String, remote2: String, remote3: String, remote4: String,
    msg: String, msgurl: String, msgevery: Number, nick: String,
    hook: String, pregame: Number,
    night: (v) => v === "1", nightscreen: (v) => v === "1", nightstart: String, nightend: String, nightlevel: Number,
    wake: (v) => v === "1", wakelead: Number, after: String, holidayfx: (v) => v === "1", takeover: (v) => v === "1",
  };
  const sameForm = {
    mode: (a, b) => (a || 0) === (b || 0),
    live: (a, b) => (a || []).slice().sort().join(",") === (b || []).slice().sort().join(","),
    favs: (a, b) => (a || []).map(refKey).filter(Boolean).join(",") === (b || []).map(refKey).filter(Boolean).join(","),
    lists: (a, b) => JSON.stringify(a || []) === JSON.stringify(b || []),
    list: (a, b) => (a || 0) === (b || 0),
    fxlists: (a, b) => JSON.stringify(a || []) === JSON.stringify(b || []),
    fxlist: (a, b) => (a || 0) === (b || 0),
    cards: (a, b) => (a || []).map((c) => c.id + ":" + c.on).join() === (b || []).map((c) => c.id + ":" + c.on).join(),
  };
  const same = (k, a, b) => (sameForm[k] ? sameForm[k](a, b) : a === b);
  // A playlist's teams are places in one list of favorites: the panel's
  // (D.favs) for its playlists, the page's at the tap for held ones. While
  // a moved or removed favorite is held, those places name other teams in
  // S.favs, so each team is found again by key there. The places are sorted,
  // as the panel and stateForm.lists list them.
  const replaceLists = (ls, from, to) => ls.map((l) => Object.assign({}, l, {
    f: l.f.map((i) => (from[i] ? to.indexOf(from[i]) : -1)).filter((i) => i >= 0).sort((a, b) => a - b),
  }));
  const overlay = () => {
    if (!D) return;
    S = Object.assign({}, D);
    for (const k of Object.keys(held)) S[k] = held[k].v;
    const from = held.lists ? held.lists.slots : (D.favs || []).map(refKey);
    const to = (S.favs || []).map(refKey);
    if (S.lists && from.join() !== to.join()) S.lists = replaceLists(S.lists, from, to);
    game = S.game || null;
  };

  // Each read is a copy of the whole document on the panel's one web server
  // task, the one that also takes saves, so the page reads only when it needs
  // to. The board's events ask for most reads; the poll is the fallback for a
  // missed one, so it runs only after 15 s with no read. A hidden tab reads
  // nothing and catches up once when it's shown again.
  const POLL_MS = 15000;
  let stateTimer = null;
  let stateTimerPost = false;
  let pollTimer = null;
  let stateInflight = false;
  let stateAgain = false;
  let stateLanded = 0;
  let stateMissed = false;
  // post: this read is to read back a post the panel answered.
  const fetchState = async (post = false) => {
    if (stopped) return;
    if (document.hidden) { stateMissed = true; return; }
    // A read asked for during another one runs after it only to read back a
    // post: the one in flight may have left before the panel applied it.
    // Anything else gets what the read in flight brings back.
    if (stateInflight) { if (post) stateAgain = true; return; }
    stateInflight = true;
    clearTimeout(pollTimer);
    const left = Date.now();
    // A panel that lost power never closes the connection, so give up on it.
    const ctl = new AbortController();
    const timer = setTimeout(() => ctl.abort(), 8000);
    let reached = false;
    try {
      const r = await fetch("/gameday/state?_=" + left, { cache: "no-store", signal: ctl.signal });
      reached = true;
      answered();
      // The event stream retries every 30 seconds, and never after an HTTP
      // error. The panel is back, so reopen it now.
      if (!connected && !restart && Date.now() - streamAt > 10000) connect();
      // The address this page is open at was taken away from another page.
      if (r.status === 403 && ownHere() && !stopped && !ownBusy && !ownLeaving) {
        stopped = true;
        location.replace(ownUrl(S.name) + "/" + location.hash);
      }
      if (r.ok) {
        D = await r.json();
        // The panel caches the rest of the document, so the live ages win
        const ages = D.ages;
        if (ages) {
          if (D.wx && D.wx.read_s !== undefined && ages.wx_read_s !== undefined) D.wx.read_s = ages.wx_read_s;
          if (D.wx && ages.wx_wait_s !== undefined) D.wx.wait_s = ages.wx_wait_s;
          if (D.fl && ages.fl_read_s !== undefined) {
            D.fl.read_s = ages.fl_read_s;
            D.fl.wait_s = ages.fl_wait_s;
          }
          if (D.f1 && ages.f1_read_s !== undefined) D.f1.read_s = ages.f1_read_s;
          if (D.ufc && ages.ufc_read_s !== undefined) D.ufc.read_s = ages.ufc_read_s;
        }
        for (const k of Object.keys(held)) {
          const h = held[k];
          if (h.ack && (same(k, D[k], h.v) || left > h.ack + APPLY_MS)) delete held[k];
        }
        overlay();
        renderAll();
        // A follow-up read already on its way (stateAgain) left after the post too.
        if (Object.values(held).some((h) => h.ack)) { if (!stateAgain) scheduleState(APPLY_MS + 100); }
        // A panel just started answers before its first build, without the
        // settings, and the board may say nothing new for a while.
        else if (D.mode === undefined) scheduleState(1000, false);
      }
    } catch (_) {
      // The poll comes back around.
      if (!reached) unanswered();
    }
    clearTimeout(timer);
    stateInflight = false;
    stateLanded = Date.now();
    pollTimer = setTimeout(fetchState, POLL_MS);
    if (stateAgain) { stateAgain = false; fetchState(true); }
  };
  // A read in ms. Every call reads back a post except the board's events,
  // which pass post false. A post's read-back survives an event read
  // scheduled over it.
  const scheduleState = (ms, post = true) => {
    clearTimeout(stateTimer);
    stateTimerPost = stateTimerPost || post;
    stateTimer = setTimeout(() => {
      const p = stateTimerPost;
      stateTimerPost = false;
      fetchState(p);
    }, ms);
  };
  document.addEventListener("visibilitychange", () => {
    if (document.hidden || !stateMissed) return;
    stateMissed = false;
    fetchState();
  });
  // Playlists run to about 5 KB, past the 512 bytes the panel takes in a URL
  // (and ESPHome reads a form body in one piece, so a long one can arrive cut
  // short). They go to the settings import instead, which reads a JSON body
  // whole, as {"schema": 1, "lists": [{"n": "Football", "t": ["nfl:6"]}], "list": 2}.
  const setRequest = (params) => {
    // Effect playlists run to about 3 KB, so they go the same way, as
    // {"schema": 1, "fxlists": [{"n": "Party", "shuffle": true, "fx": [...]}]}.
    if (params.fxlists !== undefined) {
      const doc = { schema: 1, fxlists: fxFromText(String(params.fxlists), true) };
      return ["/gameday/settings", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(doc) }];
    }
    if (params.lists === undefined) {
      const url = "/gameday/set?" + qs(params);
      // A long message and its list's address can pass the 512 bytes together,
      // and so can a rotation full of pictures.
      if (url.length < 500 || (params.msg === undefined && params.rots === undefined)) return [url, { method: "POST" }];
      const doc = Object.assign({ schema: 1 }, params);
      if (doc.msgevery !== undefined) doc.msgevery = Number(doc.msgevery);
      return ["/gameday/settings", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(doc) }];
    }
    const doc = {
      schema: 1,
      lists: String(params.lists).split(";").filter(Boolean).map((p) => {
        const [n, refs] = p.split("=");
        const toks = listToks(refs);
        const o = listOpts(toks);
        const e = { n, t: toks.filter((t) => t[0] !== "@") };
        if (o.days) { e.days = o.days; if (o.start !== o.end) { e.start = o.start; e.end = o.end; } }
        if (o.only) e.only = true;
        if ("today" in o) e.today = o.today;
        if (o.color) e.color = o.color;
        if (o.icon) e.icon = o.icon;
        // Always, [] for none: a playlist sent without lg keeps the sports it had.
        e.lg = o.lg;
        return sayWas(e, toks);
      }),
    };
    if (params.list !== undefined) doc.list = Number(params.list);
    return ["/gameday/settings", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(doc) }];
  };
  // What the settings import left out, from its "skipped" list: "lists=Football",
  // "lists=" for a playlist with no name left, "lists=Football:nfl:99" for one
  // team of a playlist it kept, or another setting's key and value.
  const LEFT_OUT = { lists: "playlist", fxlists: "effect playlist" };
  const leftOut = (skipped) => {
    const [, key, name = "", part] = /^(\w+)=?([^]*?)(:(?! )[^]*)?$/.exec(skipped[0]) || [];
    const what = !LEFT_OUT[key] ? "a setting (" + (key || skipped[0]) + ")"
      : !name ? "a playlist"
      : (part ? "part of " : "") + "the " + LEFT_OUT[key] + " " + name;
    return "The panel didn't keep " + what + (skipped.length > 1 ? " and " + (skipped.length - 1) + " more" : "");
  };
  let savedAt = 0;  // when the panel last answered a save
  // again: what the second try does, null when this is it. True once saved,
  // false when it isn't, null when the panel took it but the rest of its
  // answer got lost.
  const postSet = async (params, again = () => postSet(params, null)) => {
    let why = "", took = false;
    try {
      const [url, opts] = setRequest(params);
      const r = await fetchIn(url, opts, async (r) => {
        if (r.ok) { took = true; savedAt = Date.now(); }
        return {
          ok: r.ok,
          status: r.status,
          no: r.status === 409 && (await r.json().catch(() => ({}))),
          skipped: r.ok && url === "/gameday/settings" ? (await jsonOf(r)).skipped || [] : [],
        };
      });
      // False shows the panel's own values again and keeps a "saved" toast away.
      if (r.skipped.length) {
        toast(leftOut(r.skipped));
        return false;
      }
      if (r.ok) return true;
      // The panel said no and why (celebnow): its words, and no second try.
      if (r.no) {
        toast(r.no.error || "The panel can't do that now.");
        return false;
      }
      why = "HTTP " + r.status;
    } catch (e) {
      why = whyNot(e);
    }
    // A busy moment gets one more try; 8 seconds of silence doesn't.
    if (again && why !== "no answer") {
      await new Promise((res) => setTimeout(res, 500));
      return again();
    }
    toast("Device did not respond (" + why + "). Try again.");
    return took ? null : false;
  };
  // Settings post. Posts go one at a time, in tap order, so a slow one (or its
  // retry) never lands after a later one. The device applies them on its main
  // loop, so re-read shortly after.
  let setQueue = Promise.resolve();
  // A redraw that throws still reports the error, after the post and its
  // answer have gone through.
  const redraw = () => {
    try {
      overlay();
      renderAll();
    } catch (e) {
      setTimeout(() => { throw e; });
    }
  };
  // The panel's last answer carried its settings: false until the first one,
  // and for one from a panel that just started (fetchState).
  const settingsRead = () => !!D && D.mode !== undefined;
  // A dropdown, number, slider, time or day box with the focus, which a
  // redraw skips; null for anything else.
  const focusedBox = () => {
    const a = document.activeElement;
    return a && a.matches("select, input[type=number], input[type=range], input[type=time], input[type=date]") ? a : null;
  };
  // Favorites, playlists, effect playlists, Live games' leagues and the list
  // under Showing post whole, and another phone, the app or Home Assistant may
  // have changed them since this page's last read. So a tap on one is a function, change(doc): the
  // params with that one change made to the state document it gets, null when
  // the document has it already, or a text that says why it can't be made.
  // changeNow reads the panel right before the save, and again before a
  // second try, and makes the change to that.
  const WHOLE = ["favs", "lists", "fxlists", "live", "livesp", "rots", "fllooks"];
  const WHOLE_READ = WHOLE.concat(["list", "fxlist", "live_auto", "rot", "rotrow", "rothold", "rotgame"]);
  let lastWhole = null;  // the last such save: {k, was: the panel's list before it}
  const favRefs = (doc) => (doc.favs || []).map(refKey);
  const pause = (ms) => new Promise((res) => setTimeout(res, ms));
  // The panel's state now, null if it doesn't answer or has just started. It
  // answers a save before its main loop applies it, so a read waits APPLY_MS
  // after one, and for APPLY_MAX_MS a read that still has the list from before the
  // last tap is taken again: made from that, this tap would undo it.
  const APPLY_MAX_MS = 6000;
  const panelNow = async (attempt = 0) => {
    const wait = savedAt + APPLY_MS - Date.now();
    if (wait > 0) await pause(wait);
    const asked = Date.now();
    const doc = await fetchIn("/gameday/state?_=" + asked, { cache: "no-store" }, (r) => (r.ok ? r.json() : null))
      .catch((e) => (whyNot(e) === "no answer" ? undefined : null));
    // Later than fetchIn waits: the phone slept on this answer, so it's old.
    if (doc && Date.now() - asked > ANSWER_MS + 1000) return panelNow(attempt);
    if (doc && doc.mode !== undefined) {
      if (!lastWhole || Date.now() - savedAt > APPLY_MAX_MS || !same(lastWhole.k, doc[lastWhole.k], lastWhole.was)) return doc;
      await pause(APPLY_MS);
      return panelNow(attempt);
    }
    // As in postSet, a busy moment gets one more try and 8 seconds of silence doesn't.
    if (attempt || doc === undefined) return null;
    await pause(500);
    return panelNow(1);
  };
  // tried: what the first try posted, on the second. also: as in setGD.
  const changeNow = async (change, mine, also, tried) => {
    const doc = await panelNow();
    if (!doc) {
      toast("Couldn't read the panel's list, so nothing was saved. Try again.");
      return false;
    }
    const whole = (p) => WHOLE.find((w) => p[w] !== undefined);
    // The first try can have landed with only its answer lost: made again, a
    // new playlist would be there twice.
    const t = tried && whole(tried);
    const landed = t && same(t, doc[t], stateForm[t](String(tried[t]), favRefs(doc)));
    const params = landed ? null : change(doc);
    const go = !!params && typeof params === "object";
    let twice = false;
    const again = tried ? null : () => { twice = true; return changeNow(change, mine, also, params); };
    const sent = go && postSet(params, again);  // before the drawing, so nothing sits between the read and the save
    for (const k of WHOLE_READ) if (doc[k] !== undefined) D[k] = doc[k];
    // The tap was drawn on the page's older list, so draw it on this one. A
    // later tap's stays until its own turn.
    for (const k of Object.keys(mine)) if (held[k] === mine[k]) delete held[k];
    overlay();
    for (const k of go ? Object.keys(params) : []) {
      if (!stateForm[k] || held[k]) continue;
      mine[k] = held[k] = { v: stateForm[k](String(params[k]), favRefs(doc)), ack: 0 };
      if (k === "lists") held[k].slots = favRefs(doc);
      if (k === "live") mine.live_auto = held.live_auto = { v: false, ack: 0 };  // picked by hand (setGD)
    }
    const more = go && typeof also === "function" ? also(doc) : {};
    for (const k of Object.keys(more)) if (!held[k]) mine[k] = held[k] = { v: stateForm[k](String(more[k])), ack: 0 };
    redraw();
    if (!go) {
      if (params) toast(params);
      return !params;
    }
    const ok = await sent;
    const k = whole(params);
    if (ok !== false && k && !twice) lastWhole = { k, was: doc[k] };  // a second try noted its own
    return ok;
  };
  const stillReading = () => toast("Still reading the panel's settings. Try again in a moment.");
  // also: settings the panel changes by itself for this post, held the same
  // way but not posted; a function(doc) with a change that made one. params can
  // be a change(doc), above.
  const setGD = (params, also) => {
    // The page has no settings yet: nothing to draw the tap on.
    if (!settingsRead()) {
      stillReading();
      // The box gives up the focus, so the read puts the panel's value in it.
      // The cards with a signature forget it, or they'd skip that redraw.
      const box = focusedBox();
      if (box) box.blur();
      listSig = fxSig = remoteSig = "";
      return Promise.resolve(false);
    }
    const from = document.activeElement;
    const change = typeof params === "function" ? params : null;
    if (change) {
      params = change(S);
      // Not on this page's list; the panel's decides.
      if (!params || typeof params === "string") params = {};
    }
    const mine = {};
    const hold = Object.assign({}, typeof also === "function" ? (Object.keys(params).length ? also(S) : {}) : also, params);
    for (const k of Object.keys(hold)) {
      if (!stateForm[k]) continue;
      mine[k] = held[k] = { v: stateForm[k](String(hold[k])), ack: 0 };
    }
    // The favorites its places count in (overlay).
    if (mine.lists) mine.lists.slots = favSlots.slice();
    // A league list turns automatic off and an empty one turns it back on.
    // The automatic list itself is the device's to work out, so hold only the flag.
    if (mine.live) {
      mine.live_auto = held.live_auto = { v: !mine.live.v.length, ack: 0 };
      if (!mine.live.v.length) { delete mine.live; delete held.live; }
    }
    // The post is queued before the redraw, so a drawing bug can't stop a save.
    // Nor can one in changeNow stop the saves queued after it.
    const oops = (e) => { setTimeout(() => { throw e; }); return false; };
    const run = setQueue.then(() => (change ? changeNow(change, mine, also).catch(oops) : postSet(params))).then((ok) => {
      for (const k of Object.keys(mine)) {
        if (held[k] !== mine[k]) continue;  // a later tap posted this key again
        if (ok) held[k].ack = Date.now();
        else delete held[k];
      }
      if (!ok) {
        // A redraw skips the box with the focus, and a dropdown keeps it after
        // a choice (a number box after Enter, a slider, time or day box after
        // a change). So the box this came from gives it up for the redraw, or
        // it would keep what the panel never got.
        const box = from === document.activeElement && focusedBox();
        if (box) box.blur();
        // The playlist, effect playlist and remote cards redraw only when
        // their signature changes, and they skipped the redraw the tap made
        // (the focus was in them). Back on the panel's value, the signature
        // matches again, so forget it or they'd keep the tapped choice.
        listSig = fxSig = remoteSig = "";
        redraw();
        if (box && box.isConnected) box.focus({ preventScroll: true });
      }
      scheduleState(APPLY_MS + 100);
      return ok;
    });
    setQueue = run;
    if (Object.keys(mine).length) redraw();
    return run;
  };
  // The rest of an action's params go as a form body: a banner can pass the
  // 512 bytes the panel takes in an address, and the panel reads a body first.
  // true once the panel has answered, so a toast that says it happened waits for that.
  const doAction = async (name, params) => {
    let why;
    try {
      const init = { method: "POST" };
      if (params) Object.assign(init, { headers: { "Content-Type": "application/x-www-form-urlencoded" }, body: qs(params) });
      const r = await fetchIn("/gameday/action?do=" + encodeURIComponent(name), init);
      if (r.ok) return true;
      why = "HTTP " + r.status;
    } catch (e) {
      why = whyNot(e);
    }
    toast("Device did not respond (" + why + ")");
    return false;
  };

  // Every ping calls this. A panel that stops answering says so on the board.
  const setConn = (on) => {
    connected = on;
  };

  // The panel's own miss count can't say it has gone, so the page keeps its
  // own: a state read that gets no answer while the stream is down, or two in
  // a row while the stream still looks open (a panel that lost power).
  let readFails = 0;
  let firstFailAt = 0;
  const renderGone = () => {
    const line = $("#gone");
    line.textContent = restart
      || (downSince ? "Panel not answering since " + new Date(downSince).toLocaleTimeString([], { hour: "numeric", minute: "2-digit" }) : "");
    line.hidden = !line.textContent;
    $("#gonePill").hidden = !downSince || !!restart;
    $("#board").classList.toggle("dim", !line.hidden);
  };
  const answered = () => {
    readFails = 0;
    if (downSince) { downSince = 0; renderGone(); }
  };
  const unanswered = () => {
    if (!readFails++) firstFailAt = Date.now();
    if (downSince || (connected && readFails < 2)) return;
    downSince = firstFailAt;
    setConn(false);
    renderGone();
  };

  // ---- board rendering ---------------------------------------------------
  // ESPN also ends a postponed, suspended or canceled game in POST, without
  // marking it done; its detail says which.
  const endedAs = (g) => (g.done === false && g.detail ? g.detail : "Final");

  // A dark team color, lifted until its letters read on the black board.
  const onBlack = (hex) => {
    const c = [0, 2, 4].map((i) => parseInt(hex.slice(i, i + 2), 16) || 0);
    const lit = (0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]) / 255;
    const k = lit < 0.45 ? (0.45 - lit) / (1 - lit) : 0;
    return "rgb(" + c.map((v) => Math.round(v + (255 - v) * k)).join(",") + ")";
  };
  const renderTeam = (node, league, id, abbr, rec, timeouts, poss, color) => {
    const img = node.querySelector("img");
    // No id: a side with no team yet, or the demo build's made-up teams.
    const src = id ? logoUrl(league, id, abbr, true) : "";
    if (img.getAttribute("src") !== src) img.src = src;
    img.style.visibility = src ? "visible" : "hidden";
    const a = node.querySelector(".abbr");
    a.textContent = abbr || "---";
    a.classList.toggle("poss", !!poss);
    a.style.color = onBlack(color || "ffffff");
    // Each side of the board glows its team's color (alpha 61 is about 38%).
    $("#board").style.setProperty(node.id === "tA" ? "--ga" : "--gb", /^[0-9a-f]{6}$/i.test(color || "") ? "#" + color + "61" : "transparent");
    node.querySelector(".rec").textContent = rec || "";
    // Timeout pips are football's (other sports send no timeouts).
    node.querySelector(".pips").style.display = timeouts === null ? "none" : "";
    node.querySelectorAll(".pips i").forEach((p, i) => p.classList.toggle("on", i < (timeouts || 0)));
  };
  // The situation line under the clock: down and distance for football, the
  // count and outs for baseball, the latest goal or a playoff series otherwise.
  const situation = (g) => {
    if (!g.sport) return g.d || "";
    if (g.sport === 1 && g.outs >= 0) return (g.sit ? g.sit + ", " : "") + g.outs + (g.outs === 1 ? " out" : " outs");
    return g.sit || "";
  };

  // The Smart board (firmware/pages/smart_board.yaml): while the panel shows
  // it, so does the board here, from the four row entities. Tags parse as in
  // sb_parse (components/gameday/smart_board.h): [name] or [#RRGGBB] sets
  // the color of what follows, anything else in brackets is text.
  const SB_COLORS = { red: "ff2020", orange: "ff8000", yellow: "ffd000", green: "20e040", cyan: "00e0e0",
    blue: "3070ff", purple: "a040ff", pink: "ff60c0", white: "ffffff", gray: "808080", grey: "808080" };
  const sbParse = (raw) => {
    const s = String(raw || "").slice(0, 255);
    const segs = [{ c: "ffffff", t: "" }];
    for (let i = 0; i < s.length;) {
      const m = s[i] === "[" ? /^\[(#[0-9a-fA-F]{6}|[A-Za-z]{1,7})\]/.exec(s.slice(i)) : null;
      const c = m && (m[1][0] === "#" ? m[1].slice(1).toLowerCase() : SB_COLORS[m[1].toLowerCase()]);
      if (!c) {
        // Spaces before the first word don't count, so "[red] Door" lines up.
        if (!(s[i] === " " && segs.length === 1 && !segs[0].t)) segs[segs.length - 1].t += s[i];
        i++;
        continue;
      }
      if (!segs[segs.length - 1].t) segs[segs.length - 1].c = c;  // a tag at the start, or two in a row
      else segs.push({ c, t: "" });
      i += m[0].length;
    }
    while (segs.length > 1 && !segs[segs.length - 1].t) segs.pop();
    segs[segs.length - 1].t = segs[segs.length - 1].t.replace(/ +$/, "");
    return segs.some((g) => g.t) ? segs : null;
  };
  const entValue = (name) => {
    const e = ents[byName[name]];
    return e ? (e.value ?? e.state ?? "") : "";
  };
  // What the board says while the panel shows a page other than the
  // Scoreboard, by the page's name in Select Page. A page without a line here
  // reads "Showing <its name>".
  const PAGE_WORDS = { Clock: "Showing the clock", Effects: "Showing effects", Flights: "Showing flights", Weather: "Showing the weather" };
  // The board stands in for the panel's screen: its game on the Scoreboard,
  // the Smart board's rows on that page, and the page's name on any other.
  // Before the entity arrives (or on the Scoreboard) it draws the game.
  // ---- the panel's screen, live (GET /gameday/screen, screen_mirror.h) ----
  // Home shows the panel's own pixels while it is in view, so a message, a
  // photo or a game you keep shows as itself. Until the first picture is in,
  // the board draws the game or names the page. The answer is
  // RGB565, little-endian, X-Frame-Size "WxH"; ?seq= with the last
  // X-Frame-Seq gets 204 when nothing changed. Firmware from before the
  // route answers 404, and the board keeps the page's name. Effects is drawn
  // outside the panel's own pages, so there is no picture of it to read: the
  // board says which effect is playing instead. A dark panel (Panel on off,
  // or the night's screen-off) draws nothing, and the answer is
  // {"drawn":"dark"} in place of the last lit picture: the board says so.
  const mirror = { want: false, ms: PAGE.live.page, seq: "", timer: 0, busy: false, gone: false, lost: 0, shown: false, stale: false, due: false, dark: false, since: 0, buf: null, w: 0, h: 0 };
  // A change on its way to the panel, or not read back yet.
  const saving = () => stateTimerPost || stateAgain || Object.keys(held).length > 0;
  const mirrorDark = (dark) => {
    if (dark === mirror.dark) return;
    mirror.dark = dark;
    if (dark) {
      mirrorShow(false);
      mirror.buf = null;
      mirror.seq = "";
    }
    renderPage();
  };
  const mirrorCanvas = $("#mirror");
  const mirrorShow = (on) => {
    mirror.shown = on;
    mirrorCanvas.hidden = !on;
    $("#mirrorTag").hidden = !on;
    $("#board").classList.toggle("mirrored", on);
    rowsSoon();
  };
  // Each pixel a round LED, the size the board's width allows, no taller
  // than 384 CSS pixels for a square screen.
  const mirrorDraw = () => {
    const { buf, w, h } = mirror;
    // With another page open the board has no width to size the picture by,
    // so it is drawn when Home comes back (mirrorBack).
    mirror.due = !!buf && !$("#board").clientWidth;
    if (!buf || mirror.due) return;
    // An LED is a whole number of the screen's own pixels, so they all match.
    // One with no room for that (a 256 wide panel on a phone) shrinks to fit.
    const room = Math.max(160, $("#board").clientWidth - 16);
    const dpr = window.devicePixelRatio || 1;
    const fit = Math.min(room / w, PAGE.picture / h, 8);
    const p = Math.floor(fit * dpr) >= 2 ? Math.floor(fit * dpr) / dpr : fit;
    const cw = w * p, ch = h * p;
    if (mirrorCanvas.width !== Math.round(cw * dpr) || mirrorCanvas.height !== Math.round(ch * dpr)) {
      mirrorCanvas.width = Math.round(cw * dpr);
      mirrorCanvas.height = Math.round(ch * dpr);
      mirrorCanvas.style.width = cw + "px";
      mirrorCanvas.style.height = ch + "px";
    }
    const g = mirrorCanvas.getContext("2d");
    g.setTransform(dpr, 0, 0, dpr, 0, 0);
    g.fillStyle = "#000";
    g.fillRect(0, 0, cw, ch);
    const lit = (v) => `rgb(${((v >> 11) * 255 / 31) | 0},${(((v >> 5) & 63) * 255 / 63) | 0},${((v & 31) * 255 / 31) | 0})`;
    // A round LED under 6 of the screen's pixels loses half its light to the
    // gap around it, so those fill their square.
    if (p * dpr < 6) {
      for (let i = 0; i < w * h; i++) {
        if (!buf[i]) continue;
        g.fillStyle = lit(buf[i]);
        g.fillRect((i % w) * p, Math.floor(i / w) * p, p, p);
      }
      return;
    }
    const r = p * 0.46;
    // The dark LEDs first, in one path, then each lit one in its color.
    g.fillStyle = "#0d1015";
    g.beginPath();
    for (let y = 0; y < h; y++) {
      for (let x = 0; x < w; x++) {
        if (buf[y * w + x]) continue;
        g.moveTo(x * p + p / 2 + r, y * p + p / 2);
        g.arc(x * p + p / 2, y * p + p / 2, r, 0, 2 * Math.PI);
      }
    }
    g.fill();
    for (let y = 0; y < h; y++) {
      for (let x = 0; x < w; x++) {
        const v = buf[y * w + x];
        if (!v) continue;
        g.fillStyle = lit(v);
        g.beginPath();
        g.arc(x * p + p / 2, y * p + p / 2, r, 0, 2 * Math.PI);
        g.fill();
      }
    }
  };
  // Home is back: a picture that came meanwhile, or a new window size, is drawn
  // before a finger can land on the old one.
  mirrorBack = () => { if (mirror.due) mirrorDraw(); };
  // Two reads in a row with no answer: the picture is an old one, and says so.
  // A live picture's score is only as new as the panel's last read of it.
  const mirrorSay = () => {
    const old = !!S && !$("#board").classList.contains("away") && (S.captive || (S.misses || 0) >= 3);
    $("#mirrorTag").classList.toggle("old", mirror.lost > 1 || old);
    $("#mirrorTag span").textContent = mirror.lost > 1 ? "Not live: waiting for your panel" : old ? "On your panel now, with an old score" : "Live from your panel";
  };
  const mirrorLost = (n) => {
    mirror.lost = n;
    mirrorSay();
  };
  const mirrorNext = (ms) => {
    clearTimeout(mirror.timer);
    mirror.timer = mirror.want && !mirror.gone ? setTimeout(mirrorRead, ms) : 0;
  };
  const mirrorRead = async () => {
    if (!mirror.want || mirror.gone || mirror.busy) return;
    if (restart) {  // told to restart: it is left alone, and the picture isn't live
      mirrorLost(2);
      return mirrorNext(2000);
    }
    // Nobody sees it under the scorekeeper or setup, or with another page open.
    if (document.hidden || keepScreen || !$("#wiz").hidden || !$("#board").offsetParent) return mirrorNext(mirror.ms);
    // A panel answers one request at a time, so the picture waits for the
    // page's opening reads and for a change to be saved and read back, up to
    // 6 seconds.
    if (!D || saving()) {
      if (!mirror.since) mirror.since = Date.now();
      if (Date.now() - mirror.since < 6000) return mirrorNext(200);
    }
    mirror.since = 0;
    mirror.busy = true;
    let wait = mirror.ms;
    const ctl = new AbortController();
    const kill = setTimeout(() => ctl.abort(), 4000);
    try {
      const r = await fetch("/gameday/screen?seq=" + encodeURIComponent(mirror.seq), { cache: "no-store", signal: ctl.signal });
      if (r.status === 404) {
        mirror.gone = true;
        mirrorShow(false);
      } else if (r.status === 409) {
        wait = 300;  // the panel starts copying on its next loop
        if (mirror.stale) mirrorShow(false);  // the last picture is of another page
      } else if (r.ok && (r.headers.get("Content-Type") || "").startsWith("application/json")) {
        const doc = await r.json().catch(() => ({}));
        if (mirror.want) mirrorDark(doc.drawn === "dark");
        wait = Math.max(wait, 2000);  // nothing is drawn: the light's own event says when that ends
      } else if (r.ok && r.status !== 204) {
        if (mirror.want) mirrorDark(false);
        const size = /^(\d+)x(\d+)$/.exec(r.headers.get("X-Frame-Size") || "");
        const data = await r.arrayBuffer();
        const w = size ? +size[1] : 0, h = size ? +size[2] : 0;
        if (w > 0 && h > 0 && data.byteLength === w * h * 2) {
          mirror.buf = new Uint16Array(data);  // little-endian, as the panel keeps it
          mirror.w = w;
          mirror.h = h;
          mirror.seq = r.headers.get("X-Frame-Seq") || "";
          mirror.stale = false;
          if (mirror.want) {
            mirrorShow(true);
            mirrorDraw();
          }
        }
      }
      mirrorLost(0);
    } catch (e) {
      wait = 2000;
      mirrorLost(mirror.lost + 1);
    }
    clearTimeout(kill);
    mirror.busy = false;
    mirrorNext(wait);
  };
  const mirrorWant = (on, away) => {
    const ms = away ? PAGE.live.page : PAGE.live.scoreboard;
    if (ms !== mirror.ms) {
      mirror.ms = ms;
      mirror.stale = true;
      if (mirror.want && !mirror.busy) mirrorNext(100);
    }
    if (on === mirror.want) return;
    mirror.want = on;
    mirror.seq = "";
    if (!on) {
      mirrorShow(false);
      mirror.buf = null;
      mirror.dark = false;
    }
    mirrorNext(0);
  };
  document.addEventListener("visibilitychange", () => { if (!document.hidden) mirrorNext(0); });
  window.addEventListener("resize", () => { if (mirror.shown) mirrorDraw(); });

  // How the fold line under Showing names a page other than the Scoreboard.
  const PAGE_UP = { Clock: "the clock", Effects: "an effect", "Smart board": "the Smart board" };
  const renderPage = () => {
    const pic = rotPicUp();  // a picture of the rotation, over the Scoreboard
    const page = pic || entValue("Select Page");
    const away = !!pic || (!!page && page !== "Scoreboard");
    const on = !pic && page === "Smart board";
    const fx = !pic && page === "Effects";
    // A game you keep draws over an effect too.
    mirrorWant(!fx || !!(S && S.keep && S.keep.on), away);
    mirrorSay();
    // Up next, the mode buttons and their bars are about the Scoreboard: on
    // another page they fold into one line with the way back. Not for the
    // rotation, whose Scoreboard is never long gone.
    const fold = away && !rotOn();
    $("#sportsHome").hidden = fold;
    $("#sportsFold").hidden = !fold;
    $("#sportsFoldText").textContent = away ? "Your teams and Live games wait down here while " + (PAGE_UP[page] || page) + " is up." : "";
    $("#board").classList.toggle("away", away);
    const effect = fx && entValue("Effect");
    const dark = away && !fx && mirror.dark;
    $("#pageView").hidden = !away || (on && !dark);
    $("#pageView").textContent = !away || (on && !dark) ? ""
      : dark ? "The panel's screen is off"
      : effect ? "Playing the " + effect + " effect" : PAGE_WORDS[page] || "Showing " + page;
    $("#sbView").hidden = !on || dark;
    if (!on) return;
    let any = false;
    $("#sbView").querySelectorAll(".sbrow").forEach((row, i) => {
      const segs = sbParse(entValue("Smart board row " + (i + 1)));
      row.hidden = !segs;
      row.textContent = "";
      (segs || []).forEach((g) => {
        const span = el("span", null, g.t);
        span.style.color = "#" + g.c;
        row.appendChild(span);
      });
      any = any || !!segs;
    });
    $("#sbView .sbhint").hidden = any;
  };

  // Whose problem it is when reads stop, in the panel's own words (trouble.h):
  // S.trouble for the scores, S.wx.trouble for the forecast.
  const troubleLine = (t) => t.head + "." + (t.text ? " " + t.text : "");

  const renderBoard = () => {
    const b = $("#board");
    renderPage();
    const g = game;
    const st = $("#gstate");
    const msg = $("#msg");
    // misses is top level in the state document, not in game. Three in a row is
    // where the firmware adds "no update" to the ticker, with or without a game.
    // captive: the panel's Wi-Fi answered with a sign-in page, which the
    // panel can't get past, so say how to fix it.
    const captive = !!(S && S.captive);
    const trouble = (S && S.trouble) || null;
    const said = !!(trouble && g && g.s === "NOT_FOUND" && g.why === trouble.head);  // in the middle, not the corner
    const stale = $("#stale");
    stale.textContent = captive ? "Wi-Fi needs a sign-in" : trouble ? trouble.head : "data stale";
    stale.classList.toggle("on", captive || (((S && S.misses) || 0) >= 3 && !said));
    msg.classList.toggle("trouble", said);
    $("#msgWhy").textContent = (said && trouble.text) || "";
    $("#msgWhy").hidden = !$("#msgWhy").textContent;
    // Bowl or playoff name, when ESPN gives the game one
    const gname = $("#gname");
    gname.textContent = (g && g.s !== "NOT_FOUND" && g.gn) || "";
    gname.hidden = !gname.textContent;
    if (!g || g.s === "NOT_FOUND") {
      b.classList.add("empty");
      st.textContent = g ? "NO GAME" : "WAITING";
      st.classList.remove("live");
      msg.hidden = false;
      // Favorites with no team set runs the live board.
      const favMode = S && String(S.mode) === "4" && (S.favs || []).some(refKey);
      // why is the panel's own reason ("Waiting on ESPN", "Getting ready"),
      // sent only when its board says something other than its default.
      msg.textContent = !g ? "Waiting for the first fetch"
        : captive ? "This Wi-Fi needs a sign-in. Use a home network or a hotspot."
        : g.why ? g.why
        : favMode ? "None of your favorites has a game coming up" : "No live games right now";
      $("#clock").innerHTML = "&nbsp;";
      $("#down").textContent = "";
      return;
    }
    b.classList.remove("empty");
    msg.hidden = true;
    st.classList.toggle("live", g.s === "IN");
    st.textContent = g.s === "IN" ? "LIVE" : g.s === "POST" ? endedAs(g).toUpperCase() : "UPCOMING";
    const football = !g.sport;
    renderTeam($("#tA"), g.l, g.ti, g.ta, g.tr, football ? g.tt : null, g.p === 1, g.tc);
    renderTeam($("#tB"), g.l, g.oi, g.oa, g.or, football ? g.ot : null, g.p === 2, g.oc);
    $("#sA").textContent = g.ts;
    $("#sB").textContent = g.os;
    const clock = $("#clock");
    if (g.s === "IN") clock.textContent = g.c || "In progress";
    else if (g.s === "POST") clock.textContent = endedAs(g);
    else clock.textContent = g.k || "Upcoming";
    const d = $("#down");
    d.textContent = g.s === "IN" ? situation(g) : g.s === "PRE" && g.tv ? "on " + g.tv : "";
    d.classList.toggle("rz", g.s === "IN" && !!g.rz);
  };

  // ---- mode pills ----------------------------------------------------------------
  // Device modes: 4 favorite teams, 5 live games in the chosen leagues. 1-3
  // are the older football-only live modes; the page shows them as Live
  // games and a chip tap moves the panel to mode 5.
  const isLive = (m) => m === "1" || m === "2" || m === "3" || m === "5";
  const modeButtons = Array.from(document.querySelectorAll("#modes button"));
  modeButtons.forEach((b) => {
    b.onclick = () => {
      const cur = S ? String(S.mode || 0) : "";
      if (cur === b.dataset.mode || (b.dataset.mode === "5" && isLive(cur))) return;
      const name = b.firstChild.textContent;  // not its line underneath
      setGD({ mode: b.dataset.mode }).then((ok) => { if (ok) toast(name); });
    };
  });
  // Switch every's steps, in seconds (startup.h kRotateSecondSteps, then 1 to 30 minutes).
  const ROTATE_STEPS = [5, 10, 15, 30, 45].concat(Array.from({ length: 30 }, (_, i) => (i + 1) * 60));
  const rotateLabel = (s) => (s < 60 ? s + " s" : s / 60 + " min");
  const rotateSecs = () => Number(S.rotsec) || (Number(S.rotate) || 1) * 60;
  const fillRotate = (sel) => {
    sel.innerHTML = ROTATE_STEPS.map((s) => '<option value="' + s + '">' + rotateLabel(s) + "</option>").join("");
  };
  const rotateInput = $("#rotate");
  fillRotate(rotateInput);
  rotateInput.onchange = () => setGD({ rotsec: rotateInput.value });
  // Favorite teams mode settings (mode 4).
  const lockonInput = $("#lockon");
  lockonInput.onchange = () => {
    // Too low is the least there is (0 gives 5); blank or not a number keeps the default.
    const n = Math.round(Number(lockonInput.value));
    const v = lockonInput.value.trim() === "" || !Number.isFinite(n) ? 15 : Math.min(120, Math.max(5, n));
    lockonInput.value = v;
    setGD({ lockon: v });
  };
  $("#playWake").onclick = () => go("display/wake");
  const releaseSelect = $("#release");
  releaseSelect.onchange = () => setGD({ release: releaseSelect.value });
  const celebrateSelect = $("#celebrate");
  celebrateSelect.onchange = () => setGD({ celebrate: celebrateSelect.value });
  const recordsSelect = $("#records");
  recordsSelect.onchange = () => setGD({ records: recordsSelect.value });
  // Team up (components/gameday/team_up.h). The word goes to the panel and
  // nowhere else: the state only says whether one is set.
  const teamUp = $("#teamUp");
  const teamWordBox = $("#teamWord");
  teamUp.onchange = () => setGD({ teamup: teamUp.value });
  const postTeamWord = () => {
    const v = teamWordBox.value.trim();
    if (!v) return;
    if (!/^[ -~]*$/.test(v)) return toast("The link word can only have plain letters, numbers and signs.");
    setGD({ teamword: v }).then((ok) => {
      if (!ok) return;  // the word stays in its box to try again
      if (teamWordBox.value.trim() === v) teamWordBox.value = "";
      toast("Link word saved");
    });
  };
  $("#teamWordSave").onclick = postTeamWord;
  teamWordBox.onkeydown = (e) => { if (e.key === "Enter") postTeamWord(); };
  $("#teamWordClear").onclick = () => setGD({ teamword: "" }).then((ok) => { if (ok) toast("Link word cleared"); });
  const renderTeamUp = () => {
    // Firmware without Team up sends no teamup key.
    $("#teamCard").hidden = S.teamup === undefined;
    if (S.teamup === undefined) return;
    if (document.activeElement !== teamUp) teamUp.value = S.teamup;
    const team = S.team || [];
    $("#teamOn").hidden = S.teamup === "off";
    $("#teamNone").hidden = team.length > 0;
    const list = $("#teamList");
    list.textContent = "";
    for (const p of team) {
      const row = el("div", "ctl");
      row.append(el("label", null, p.name), el("span", "teamgame", p.game || "No live game"));
      list.append(row);
    }
    $("#teamWordNew").hidden = !!S.teamword_set;
    $("#teamWordSet").hidden = !S.teamword_set;
    renderOffer();
  };
  // Sync with my TV (components/gameday/tv_delay.h). The panel matches the tap
  // to a play; the page shows what it answered and asks when that was wrong.
  const TV_SYNC_S = 90;  // kTvSyncMs
  const tvDelay = $("#tvDelay");
  let tvDragging = false;
  let tvTapped = 0;  // when this page sent the tap; 0 for one from somewhere else
  let tvSent = false;  // sent, and the panel hasn't told of it yet
  let tvOwed = false;  // tapped here, or this page asked about it: it says how that ended
  let tvTap = 0;  // the panel's time for the last tap it told of
  let tvTimer = 0;
  let tvSig = "";
  const tvSeconds = (n) => n + (n === 1 ? " second" : " seconds");
  const showTvDelay = (n) => {
    const text = n ? n + " s" : "Off";
    $("#tvDelayVal").textContent = text;
    tvDelay.setAttribute("aria-valuetext", n ? tvSeconds(n) : "Off");
    tvDelay.style.setProperty("--at", n / 90);
    tvDelay.classList.toggle("on", n > 0);
  };
  const setTvDelay = (n) => {
    tvOwed = false;  // set by hand, so what came of the last tap is old news
    setGD({ tv_delay: Math.min(90, Math.max(0, n)) });
  };
  // While a finger or the mouse holds the thumb the panel's value waits. A drag
  // that ends where it began may send no change (Firefox), so the pointer ends
  // it. The change comes after the pointerup and reads the slider, so the
  // panel's value goes back in it only once that has had its turn.
  tvDelay.onpointerdown = () => {
    tvDragging = true;
    const end = () => {
      window.removeEventListener("pointerup", end);
      window.removeEventListener("pointercancel", end);
      setTimeout(() => { tvDragging = false; renderTvSync(); }, 0);
    };
    window.addEventListener("pointerup", end);
    window.addEventListener("pointercancel", end);
  };
  tvDelay.oninput = () => showTvDelay(Number(tvDelay.value));
  tvDelay.onchange = () => { tvDragging = false; setTvDelay(Number(tvDelay.value)); };
  $("#tvLess").onclick = () => setTvDelay(S.tv_delay - 1);
  $("#tvMore").onclick = () => setTvDelay(S.tv_delay + 1);
  $("#tvOff").onclick = () => setTvDelay(0);
  $("#tvGo").onclick = async () => {
    const before = [tvTapped, tvOwed];
    const now = tvTapped = Date.now();
    tvSent = tvOwed = true;
    if ((await setGD({ tv_sync: 1 })) || tvTapped !== now) return;
    // No answer to it, so the next tap the panel tells of isn't taken for it.
    tvSent = false;
    [tvTapped, tvOwed] = before;
    renderTvSync();
  };
  const tvAnswer = (params) => { tvOwed = true; setGD(params); };
  $("#tvWrong").onclick = () => tvAnswer({ tv_reject: 1 });
  $("#tvLater").onclick = () => tvAnswer({ tv_pick: -1 });
  $("#tvCancel").onclick = () => setGD({ tv_sync: 0 });
  // Seconds since the tap: this page's own clock when it sent it, else the
  // panel's time for it, which is 0 before the panel has the time.
  const tvSince = () => {
    const from = tvTapped || (S.tv_sync.tap || 0) * 1000;
    return from ? Math.max(0, (Date.now() - from) / 1000) : null;
  };
  const tvRow = (e, i, waiting) => {
    const row = el("button", "tvplay");
    const what = el("b", null, e.text);
    if (e.kind === "score") what.prepend(el("i", "tvscore", "Score"), " ");
    const sync = S.tv_sync;
    const under = [e.kind === "score" ? sync.away + " " + e.away + " \u2013 " + sync.home + " " + e.home : e.down, e.clock];
    const words = el("span");
    words.append(what, el("small", null, under.filter(Boolean).join(" \u00b7 ")));
    row.append(words, el("span", null, waiting ? -e.ago + " s after" : e.ago + " s ago"));
    row.onclick = () => tvAnswer({ tv_pick: i });
    return row;
  };
  const renderTvPlays = () => {
    const sync = S.tv_sync;
    const waiting = sync.result === "waiting";
    const since = waiting ? tvSince() : null;
    // tv_pick goes by a play's place in the panel's list, which is oldest
    // first while waiting; the newest is on top here either way.
    let plays = (sync.scores || []).map((e, i) => [e, i]);
    if (waiting) plays = plays.reverse();
    const sig = JSON.stringify([sync.result, sync.scores]);
    if (sig !== tvSig) {
      tvSig = sig;
      $("#tvPlays").replaceChildren(...plays.map(([e, i]) => tvRow(e, i, waiting)));
    }
    if (!waiting || !plays.length) return;
    // In place, or the row a keyboard is on would lose it as the play ages.
    const top = $("#tvPlays").firstElementChild, ago = plays[0][0].ago;
    const fresh = since !== null && since + ago < 10;
    top.classList.toggle("fresh", fresh);
    top.lastElementChild.textContent = fresh ? "just now" : -ago + " s after";
  };
  const tvTick = () => {
    // Asked here only if it's on screen: from Home, nobody saw the question.
    if ($("#tvAsk").offsetParent) tvOwed = true;
    const since = tvSince();
    const left = since === null ? null : Math.max(0, Math.ceil(TV_SYNC_S - since));
    $("#tvLeft").textContent = left === null ? "" : " " + left + " s left";
    $("#tvBar").style.width = left === null ? "0" : (left / TV_SYNC_S) * 100 + "%";
    renderTvPlays();
  };
  const renderTvSync = () => {
    const sync = S.tv_sync;
    // Firmware without it sends neither key.
    $("#tvCard").hidden = S.tv_delay === undefined || !sync;
    const waiting = !!sync && sync.result === "waiting";
    if (waiting && !tvTimer) {
      let n = 0;
      tvTimer = setInterval(() => {
        tvTick();
        // The next play, sooner than the poll. The panel gives up at 90 s; a
        // few more catch its answer, and one that dropped off isn't asked on.
        const since = tvSince();
        if (++n % 3 === 0 && !document.hidden && (since === null ? n : since) < TV_SYNC_S + 6) scheduleState(0, false);
      }, 1000);
    } else if (!waiting && tvTimer) {
      clearInterval(tvTimer);
      tvTimer = 0;
    }
    if ($("#tvCard").hidden) return;
    if (sync.tap && sync.tap !== tvTap) {
      // Home Assistant's button, or another page. Not the second of two quick taps here.
      // The panel's time for a tap is whole seconds, so two in one second read
      // as one and the second's answer never shows here: tvSent runs out too.
      if (Date.now() - tvTapped > (tvSent ? 15000 : 5000)) { tvTapped = 0; tvOwed = false; }
      tvSent = false;
      tvTap = sync.tap;
    }
    const asking = waiting || sync.result === "pick";
    $("#tvMain").hidden = asking;
    $("#tvAsk").hidden = !asking;
    if (asking) {
      $("#tvWhich").hidden = waiting;
      $("#tvLater").hidden = waiting;
      $("#tvCatch").hidden = !waiting;
      tvTick();
      return;
    }
    const n = S.tv_delay;
    const synced = sync.result === "set" && n > 0 && sync.matched;
    $("#tvGo").classList.toggle("again", !!synced);
    $("#tvGoHint").textContent = synced ? "Tap again to re-sync" : "Tap right after any play on your TV";
    // What came of a tap somewhere else, or before the page opened, is old news.
    const note = synced ? 'Synced to "' + sync.matched.text + '".'
      : tvOwed && sync.result === "ahead" ? "Your TV is already ahead, so there's nothing to sync."
        : tvOwed && sync.result === "none" ? "Nothing new came in. Try again after the next play." : "";
    $("#tvNote").hidden = !note;
    $("#tvNote").classList.toggle("ok", !!synced);
    $("#tvNoteText").textContent = note;
    $("#tvNoteMore").hidden = !synced;
    $("#tvNoteWait").textContent = "Scores wait " + tvSeconds(n) + ".";
    if (!tvDragging) {
      tvDelay.value = n;
      showTvDelay(n);
    }
    $("#tvLess").disabled = n <= 0;
    $("#tvMore").disabled = n >= 90;
    $("#tvOffRow").hidden = n <= 0;
  };
  // The first favorite's score show, or the panel's own with none; a no comes back as a toast.
  $("#celebTry").onclick = () => {
    const first = ((S && S.favs) || []).find((f) => f && f.id && !f.btn);
    setGD({ celebnow: first ? refKey(first) : "panel" });
  };
  const collideSelect = $("#collide");
  const favRotate = $("#favrotate");
  const showFavRotate = () => {
    const alt = collideSelect.value === "1";
    $("#favRotRow").hidden = !alt;
  };
  collideSelect.onchange = () => {
    showFavRotate();
    setGD({ collide: collideSelect.value });
  };
  const gamesSelect = $("#games");
  gamesSelect.onchange = () => setGD({ games: gamesSelect.value });
  const gamesLook = $("#gamesLook");
  gamesLook.onchange = () => setGD({ gameslook: gamesLook.value });
  // games_feed.h GamesLook, in its order
  const GAMES_LOOKS = [
    "The game to watch is big and has the full board. A game that scores takes its place.",
    "Every game the same size, in its teams' colors with big scores.",
    "Every game the same size, over its own field, court or rink.",
  ];
  fillRotate(favRotate);
  favRotate.onchange = () => setGD({ rotsec: favRotate.value });
  // Leagues Live mode follows. An old football live mode reads as its leagues.
  // Each of these reads the page's state, or another document (liveTap).
  const liveKeys = (doc = S) => {
    const m = String(doc.mode || 0);
    if (m === "1") return ["nfl"];
    if (m === "2") return ["ncaa"];
    if (m === "3") return ["nfl", "ncaa"];
    return doc.live || [];
  };
  // No leagues picked: the device follows the favorites' leagues, and that
  // list changes by itself when a favorite is added.
  const liveAuto = (doc = S) => String(doc.mode || 0) === "5" && !!doc.live_auto;
  // Automatic with no favorites, or only golfers, is the panel's own list
  // (live_leagues), so the first tap picks that one league instead of turning
  // it off out of all of them.
  const noFavs = (doc = S) => !(doc.favs || []).some((t) => t && t.id && !t.btn && !isGolf(t.l));
  const everyAuto = (doc = S) => liveAuto(doc) && noFavs(doc);
  // "Every league", or "13 of 33 leagues" when the panel reads only some.
  const leagueCount = (lgs) => {
    const n = gameLeagues.filter((lg) => lgs.includes(lg)).length;
    return n < gameLeagues.length ? n + " of " + gameLeagues.length + " leagues" : "Every league";
  };
  // Turned off on top: the chip stays there with the focus, so a second tap
  // puts it back, until the page closes. Added before the tap: a tap redraws
  // the chips right away.
  const liveKept = new Set();
  const leaveLive = () => {
    liveKept.clear();
    if (S) renderLiveChips();
  };
  $("#liveAuto").onclick = () => {
    liveKept.clear();
    setGD({ live: "" }).then((ok) => { if (ok) toast(noFavs() ? "Back to a new panel's leagues until you add a team" : "Leagues follow your favorites"); });
  };
  const everyText = (s) => (s < 60 ? s + " seconds" : s > 60 ? s / 60 + " minutes" : "minute");
  const renderLiveBar = () => {
    const auto = liveAuto();
    // With nothing live the device shows the first favorite's card, or with
    // no favorites a rotation of recent finals, and keeps scanning.
    // Favorites take over: a favorite's game in progress has the panel.
    const lock = S.favlock && S.favlock.id ? S.favlock : null;
    $("#liveName").textContent = lock ? (lock.name || lock.abbr) + " are on, so the panel stays on the game until it ends"
      : S.fallback ? "Nothing live right now. Showing your team until a game starts."
        : S.recap ? "Nothing live right now. Showing recent finals."
          : S.best ? "Showing the best game on. It moves only at a break in play."
            : "Showing a random live game. A new one every " + everyText(rotateSecs()) + ", or when it ends.";
    // A league button in use: its one league, the owner's own chips stay as they are.
    const only = S.live_only ? "Remote button " + S.held + ": " + liveName(S.live_only) + " games only, until you pick a mode, a playlist or another button." : "";
    $("#liveLg").textContent = only || (auto ? (noFavs() ? leagueCount(liveKeys()) + " until you add a team. Pick one under More leagues to follow only that league."
      : "Leagues follow your favorites. Tap one to choose by hand.") : "");
    $("#liveLg").hidden = !only && !auto;
    $("#liveCard").classList.toggle("auto", auto);
    $("#liveAuto").hidden = auto;
    renderLiveChips();
  };
  // F1, Golf and UFC (livesp), in the panel's order: with one on, the board
  // puts that sport up while a race, a round or a bout is on, taking turns
  // with the live game.
  const LIVE_SPORTS = [["f1", "F1", "racing", true], ["golf", "Golf", "golf", true], ["ufc", "UFC", "mma", true]]
    .filter((it) => it[0] !== "golf" || pickLeagues.some((lg) => isGolf(lg[0])));
  const liveSp = (doc = S) => String(doc.livesp || "").split(",").filter(Boolean);
  // On or off is from the lists as they are now, not as they were when the
  // chips were drawn: a second tap can come before the redraw. The one change
  // is made to the panel's list (changeNow).
  const liveTap = (key, sp) => {
    const want = sp ? !liveSp().includes(key) : everyAuto() || !liveKeys().includes(key);
    const mode = isLive(String(S.mode || 0)) && String(S.mode) !== "5" ? { mode: 5 } : null;
    setGD((doc) => {
      const cur = sp ? liveSp(doc) : liveKeys(doc);
      const every = !sp && everyAuto(doc);
      if (!(want && every) && cur.includes(key) === want) return mode;
      const next = !want ? cur.filter((k) => k !== key) : every ? [key] : cur.concat([key]);
      if (!sp && !next.length) return "Pick at least one league";
      return Object.assign(sp ? { livesp: LIVE_SPORTS.map((it) => it[0]).filter((k) => next.includes(k)).join(",") } : { live: next.join(",") }, mode);
    });
  };
  const liveChip = ([key, name, , sp]) => {
    const b = el("button", "chip", name);
    b.dataset[sp ? "sp" : "lg"] = key;
    b.onclick = () => { liveKept.add(b); liveTap(key, sp); };
    return b;
  };
  // What's on, as chips on top, and every league by sport under More leagues.
  // Built once and updated in place: every state read redraws the bar, and a
  // rebuilt chip would take keyboard and screen reader focus with it.
  const renderLiveChips = () => {
    const host = $("#liveChips");
    if (!host.children.length) {
      const items = gameItems.concat(S.livesp === undefined ? [] : LIVE_SPORTS);
      for (const it of items) host.appendChild(liveChip(it));
      $("#liveMore").appendChild(foldRow("More leagues", "All " + items.length + ", by sport", sportList(items, liveChip)));
    }
    const on = liveKeys();
    const sp = liveSp();
    // The panel's own list is no pick of the owner's: none of it on top.
    const every = everyAuto();
    for (const b of document.querySelectorAll("#liveCard .chip")) {
      const lit = b.dataset.sp ? sp.includes(b.dataset.sp) : on.includes(b.dataset.lg);
      setOn(b, lit, "aria-pressed");
      if (b.parentNode === host) b.hidden = !liveKept.has(b) && (!lit || (every && !b.dataset.sp));
    }
    host.hidden = !$(".chip:not([hidden])", host);
  };
  const renderMode = () => {
    if (!S) return;
    const mode = String(S.mode || 0);
    modeButtons.forEach((b) => setOn(b, b.dataset.mode === mode || (b.dataset.mode === "5" && isLive(mode)), "aria-pressed"));
    const live = isLive(mode);
    renderLiveBar();
    const favs = !live;
    $("#livebar").hidden = !live;
    $("#favbar").hidden = !favs;
    if (document.activeElement !== rotateInput) rotateInput.value = String(rotateSecs());
    if (document.activeElement !== favRotate) favRotate.value = String(rotateSecs());
    if (document.activeElement !== lockonInput) lockonInput.value = S.lockon || 15;
    if (document.activeElement !== releaseSelect) {
      // The app, a backup or a request can save any time from 30 s to an
      // hour (45, 240): shown as its own choice, in order, not as a blank.
      const v = String(S.release || 30);
      if (!Array.from(releaseSelect.options).some((o) => o.value === v)) {
        const w = Number(v);
        const o = el("option", null, w < 60 ? w + " s" : Math.floor(w / 60) + " min" + (w % 60 ? " " + (w % 60) + " s" : ""));
        o.value = v;
        releaseSelect.insertBefore(o, Array.from(releaseSelect.options).find((x) => Number(x.value) > w) || null);
      }
      releaseSelect.value = v;
    }
    // Firmware without the setting sends no celebrate key: it celebrates in full.
    if (document.activeElement !== celebrateSelect) celebrateSelect.value = String(S.celebrate === undefined ? 2 : S.celebrate);
    // Firmware without the setting sends no records key: it shows them always.
    // Firmware without the setting always shows them, so there is nothing to pick.
    $("#recCard").hidden = S.records === undefined;
    $("#missCard").hidden = S.catchup === undefined;  // firmware from before the setting
    if (document.activeElement !== recordsSelect) recordsSelect.value = S.records || "always";
    renderTvSync();
    renderTeamUp();
    if (document.activeElement !== collideSelect) {
      collideSelect.value = String(S.collide || 0);
      showFavRotate();
    }
    // A single 64x64 panel has room for one game, and firmware without the
    // setting sends no games key.
    $("#gamesCard").hidden = S.games === undefined || (S.panels || 1) < 2;
    if (document.activeElement !== gamesSelect) gamesSelect.value = String(S.games || 1);
    $("#gamesLookRow").hidden = S.gameslook === undefined || (S.games || 1) < 2;
    if (document.activeElement !== gamesLook) gamesLook.value = String(S.gameslook || 0);
    // On 128x64 Every field has room for two (games_field.h games_field_draw)
    $("#gamesLookHint").textContent = S.gameslook === 2 && (S.panels || 1) < 4 && (S.rows || 1) < 2
      ? "Two games over their own field, court or rink. Three or four get a line each, with big scores."
      : GAMES_LOOKS[S.gameslook || 0] || "";
    if (favs) {
      const set = (S.next || []).filter((n) => n.t && n.t.id).length;
      // Only a favorite's row: the team's upcoming games ride in next too,
      // with no slot, and shown is left out outside Favorite teams.
      const shown = (S.next || []).find((n) => n.t && n.slot === S.shown);
      const playing = playingList();
      // Says why the board shows what it does. Locked covers the lead-in
      // before kickoff and the stretch after the final, not only the game.
      const team = shown ? shown.t.name || shown.t.abbr : "";
      // A button-only team on its own while its button is in use.
      const heldV = S.held && !S.live_only && S.remote && S.remote[S.held - 1] ? S.remote[S.held - 1].v : "";
      const held = heldV.startsWith("team:") ? teamByKey(heldV.slice(5)) : null;
      const sportList = !held && playing && (playing.lg || []).length ? playing : null;
      const tourney = !held && playingTourney();
      $("#favName").textContent = held && !S.locked
        ? "Showing the " + held[3] + " from remote button " + S.held + ", until you pick a mode, a playlist or another button"
        : tourney
        ? "Playing " + tourney.n + (tourneyWhat[tourney.k] ? ": " + tourneyWhat[tourney.k] : "") +
          (set ? ", and your teams while they play" : "")
        : sportList
        ? "Playing your " + sportList.n + " playlist: live " + andJoin(sportList.lg.map(liveName)) + " games" +
          (sportList.f.length ? ", and its teams while they play" : "") + (S.sched && S.sched === S.list ? ", on its schedule" : "")
        : !set
        ? "Add a team to get started"
        : S.locked && shown
          ? team + (shown.s === "PRE" ? " play soon" : shown.s === "POST" ? " just finished" : " are on")
          : playingSport() ? "None of your " + playingSport() + " teams are playing. Showing their next games."
            : playing ? "Playing your " + playing.n + " playlist" + (S.sched && S.sched === S.list ? ", on its schedule" : "")
              : "None of your teams are playing. Showing their next games.";
      $("#favStart").hidden = !!set;
    }
    renderListPick();
  };

  // ---- toggles and favorites (static controls on the state document) --------
  document.querySelectorAll(".sw[data-set]").forEach((sw) => {
    sw.setAttribute("role", "switch");
    setOn(sw, false, "aria-checked");
    sw.onclick = () => setGD({ [sw.dataset.set]: S && S[sw.dataset.set] ? 0 : 1 });
  });
  // The Between games list: the cards that are on, in the state's order (the
  // order the panel shows them), and the rest behind Add a card. A card newer
  // firmware adds shows with no change here. A card with nothing to show yet
  // is greyed with what it needs. The cards you make (the date countdown, the
  // message card, pictures) are switched on their own cards below the list,
  // where they are made, and only named here.
  const cardAbout = {
    next: "The next game's board: the teams, the day and the time.",
    clock: "The time in your team's colors, when no game is coming up for weeks. With Next game off, the clock shows instead of the next game.",
    countdown: "Big digits to the start, \"2d 14h\", taking turns with the next game every 10 seconds.",
    gameleaders: "At halftime and the final, each team's top players from the box score: passing, rushing and receiving in football, points and rebounds in basketball, goals and assists in hockey, the starting pitcher and top hitter in baseball.",
    top25: "The AP poll, a page at a time, every 10 minutes.",
    news: "ESPN's latest headlines for your teams, or your leagues on Live games, one every 3 minutes. Read once an hour.",
    weather: "Your town's forecast for 10 seconds every minute: the temperature now, today's high and low, and the next two days.",
    gamedaycard: "A QR code for gameday-scoreboard.com with a few words on getting a scoreboard, for 10 seconds every 20 minutes. For a panel that other people see, like one in a shop or an office.",
    golf: "The tournament leaderboard between games: the top ten and the golfers you follow, a page every 5 seconds, every 10 minutes. Pick the tours here; following a golfer adds their tour too.",
  };
  const OWN_CARDS = { custom: "the date countdown", message: "the message card", picture: "your pictures" };
  const OWN_CARD_EL = { custom: "#cdOwnCard", message: "#msgCard", picture: "#picCard" };
  const CARD_GROUPS = [["Game info", ["next", "countdown", "clock", "gameleaders"]], ["Sports news", ["top25", "news", "golf"]]];
  const CARD_ICONS = {
    next: '<rect x="3.5" y="5" width="17" height="15" rx="2"/><path d="M3.5 10h17M8 3v4M16 3v4"/>',
    countdown: '<path d="M7 3h10M7 21h10M8 3c0 5 8 5 8 9s-8 4-8 9M16 3c0 5-8 5-8 9s8 4 8 9"/>',
    clock: '<circle cx="12" cy="12" r="8.5"/><path d="M12 7v5l3 2"/>',
    gameleaders: '<path d="M8 4h8v5a4 4 0 0 1-8 0zM8 6H5a3 3 0 0 0 3 4M16 6h3a3 3 0 0 1-3 4M12 13v4M8 20h8"/>',
    top25: '<path d="M9 6h11M9 12h11M9 18h11M4 6h.01M4 12h.01M4 18h.01"/>',
    news: '<rect x="3.5" y="4.5" width="17" height="15" rx="2"/><path d="M7 9h10M7 12.5h10M7 16h6"/>',
    gamedaycard: '<rect x="4" y="4" width="6" height="6"/><rect x="14" y="4" width="6" height="6"/><rect x="4" y="14" width="6" height="6"/><path d="M14 14h2v2h-2zM18 18h2v2h-2zM14 18h2M18 14h2"/>',
    golf: '<path d="M8 21V3l9 4-9 4M4 21h8"/>',
    weather: '<circle cx="9" cy="9" r="3.5"/><path d="M9 2.5v1.5M2.5 9H4M4.4 4.4l1 1M13.6 4.4l-1 1M8 20h9a3.5 3.5 0 0 0 0-7 5 5 0 0 0-9.6 1.4A2.8 2.8 0 0 0 8 20z"/>',
  };
  const cardIcon = (id) => '<svg class="ico" viewBox="0 0 24 24" aria-hidden="true">' + (CARD_ICONS[id] || '<circle cx="12" cy="12" r="8"/>') + "</svg>";
  // The firmware's hints point at where things used to be on this page.
  const cardHint = (c) => (c.ok ? "" : (c.hint || "").replace(/ below first$/, " first").replace(" in the Pictures card", "").replace(" in the Message card", ""));
  const groupCards = (cards) => {
    const seen = new Set();
    const groups = CARD_GROUPS.map(([name, ids]) => [name, cards.filter((c) => ids.includes(c.id) && seen.add(c.id))]);
    groups.push(["More", cards.filter((c) => !seen.has(c.id))]);
    return groups.filter((g) => g[1].length);
  };
  const toggleCard = (id) => {
    const now = (S.cards || []).find((x) => x.id === id);
    const set = { cards: id + ":" + (now && now.on ? 0 : 1) };
    // On with no tour and no golfer: it would have nothing to show, so it starts with the PGA Tour.
    const bare = !(lbParse(S.leaderboards).get("golf") || []).length && !favKeys.some((k) => (LEAGUES[k.split(":")[0]] || {}).golf);
    if (id === "golf" && now && !now.on && bare && golfTours().includes("pga")) set.leaderboards = "golf:pga";
    setGD(set);
  };
  // A card's own settings go inside its row; while it is off they wait here,
  // still in the page, since the renders look their fields up by id.
  const cardExtras = () => ({ golf: $("#golfBox") });
  // The Golf leaderboard card's tours: the panel's golf leaderboard leagues
  // (state lbleagues), saved as leaderboards=golf:... Built once and updated
  // in place, as the Live games chips are.
  const golfTours = () => (S.lbleagues || []).filter((l) => l.sport === "golf").map((l) => l.key);
  const renderGolfChips = () => {
    $("#golfBox").hidden = !Array.isArray(S.lbleagues);  // firmware from before the setting
    if (!Array.isArray(S.lbleagues)) return;
    const host = $("#golfChips");
    const on = lbParse(S.leaderboards).get("golf") || [];
    if (host.children.length) {
      for (const b of host.children) setOn(b, on.includes(b.dataset.lg), "aria-pressed");
      return;
    }
    for (const l of S.lbleagues.filter((x) => x.sport === "golf")) {
      const b = el("button", "chip", l.name);
      b.dataset.lg = l.key;
      setOn(b, on.includes(l.key), "aria-pressed");
      b.onclick = () => {
        const cur = lbParse(S.leaderboards).get("golf") || [];
        const next = cur.includes(l.key) ? cur.filter((k) => k !== l.key) : cur.concat([l.key]);
        setGD({ leaderboards: "golf:" + golfTours().filter((k) => next.includes(k)).join(",") });
      };
      host.appendChild(b);
    }
  };
  const cardsOpen = new Set();
  let cardsKey = "";
  let addSheet = null;
  const renderAddSheet = () => {
    if (!addSheet || addSheet.hidden) return;
    const list = addSheet.querySelector(".llist");
    list.textContent = "";
    const off = (S.cards || []).filter((c) => !c.on && !OWN_CARDS[c.id]);
    if (!off.length) list.appendChild(el("p", "hint", "Every card is on."));
    for (const [gname, cards] of groupCards(off)) {
      list.appendChild(el("div", "sub", gname));
      for (const c of cards) {
        const row = el("div", "laddrow");
        row.innerHTML = cardIcon(c.id);
        const txt = el("div", "ltxt");
        txt.append(el("div", "ln", c.name), el("small", null, cardAbout[c.id] || ""));
        const add = el("button", "btn primary", "Add");
        add.setAttribute("aria-label", "Add " + c.name);
        add.onclick = () => toggleCard(c.id);
        row.append(txt, add);
        list.appendChild(row);
      }
    }
  };
  const openAddSheet = () => {
    if (!addSheet) {
      addSheet = el("div", "lsheet");
      addSheet.innerHTML = '<div class="lpanel" role="dialog" aria-modal="true" aria-label="Add a card"><div class="lhead"><h3>Add a card</h3><button class="btn">Done</button></div><div class="llist"></div></div>';
      addSheet.querySelector(".lhead .btn").onclick = () => { addSheet.hidden = true; $("#cardAdd").focus(); };
      addSheet.onclick = (ev) => { if (ev.target === addSheet) addSheet.hidden = true; };
      addSheet.onkeydown = (ev) => { if (ev.key === "Escape") addSheet.hidden = true; };
      document.body.appendChild(addSheet);
      boxes.observe(addSheet, { attributes: true, attributeFilter: ["hidden"] });
    }
    addSheet.hidden = false;
    renderAddSheet();
    addSheet.querySelector(".lhead .btn").focus();
  };
  const renderCards = () => {
    const host = $("#cardList");
    if (!S.cards) {
      // A panel that just started answers without its cards. Park their
      // settings first, because the renders need them once the cards are back.
      for (const box of Object.values(cardExtras())) $("#cardPark").appendChild(box);
      host.textContent = "";
      cardsKey = "";
      return renderOwnCards([]);
    }
    const cards = S.cards;
    renderOwnCards(cards);
    renderGolfChips();
    // The library's answer moves the pictures' switch to its own tab.
    const key = libOn() + "|" + cards.map((c) => [c.id, c.on, c.ok, c.hint].join(":")).join();
    if (key === cardsKey) return renderAddSheet();
    cardsKey = key;
    // Moving a card's controls takes the focus off them (the town being
    // typed while its lookup changes the card's hint), so it is put back.
    const had = document.activeElement;
    const sel = had && typeof had.selectionStart === "number" ? [had.selectionStart, had.selectionEnd] : null;
    const ex = cardExtras();
    for (const c of cards) if (!c.on && ex[c.id]) $("#cardPark").appendChild(ex[c.id]);
    host.textContent = "";
    const on = cards.filter((c) => c.on && !OWN_CARDS[c.id]);
    host.appendChild(el("div", "sub", "Showing now, in this order"));
    if (!on.length) host.appendChild(el("p", "hint", "No cards on. Add one below."));
    for (const c of on) {
      const open = cardsOpen.has(c.id);
      const row = el("div", "xrow" + (open ? " open" : "") + (c.ok ? "" : " waiting"));
      row.dataset.card = c.id;
      const head = el("div", "xhead");
      const b = el("button", "xbtn");
      b.setAttribute("aria-expanded", String(open));
      b.innerHTML = cardIcon(c.id) + '<span class="xname"><span></span><small class="card-hint"></small></span><svg class="chev" viewBox="0 0 24 24" aria-hidden="true"><path d="M9 6l6 6-6 6"/></svg>';
      b.querySelector(".xname span").textContent = c.name;
      const hint = b.querySelector(".card-hint");
      hint.textContent = cardHint(c);
      hint.hidden = !hint.textContent;
      const rm = el("button", "lrm");
      rm.setAttribute("aria-label", "Remove " + c.name);
      rm.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M7 7l10 10M17 7L7 17"/></svg>';
      rm.onclick = () => toggleCard(c.id);
      head.append(b, rm);
      const body = el("div", "xbody");
      body.hidden = !open;
      body.appendChild(el("p", "hint", cardAbout[c.id] || ""));
      if (ex[c.id]) body.appendChild(ex[c.id]);
      b.onclick = () => {
        if (cardsOpen.has(c.id)) cardsOpen.delete(c.id); else cardsOpen.add(c.id);
        body.hidden = !cardsOpen.has(c.id);
        b.setAttribute("aria-expanded", String(!body.hidden));
        row.classList.toggle("open", !body.hidden);
      };
      row.append(head, body);
      host.appendChild(row);
    }
    const own = cards.filter((c) => c.on && OWN_CARDS[c.id]).map((c) => OWN_CARDS[c.id]);
    if (own.length) {
      const also = el("p", "hint also", "Also taking turns: ");
      cards.filter((c) => c.on && OWN_CARDS[c.id]).forEach((c, i) => {
        if (i) also.append(", ");
        const jump = el("button", "linkbtn", { message: "your message", picture: "your pictures", custom: "the countdown to a day" }[c.id]);
        jump.onclick = () => (c.id === "picture" && libOn() ? go("pictures") : ROWS[movedTo("display/" + { message: "message", picture: "pictures", custom: "countdown" }[c.id])].btn.click());
        also.appendChild(jump);
      });
      host.appendChild(also);
    }
    const off = cards.filter((c) => !c.on && !OWN_CARDS[c.id]).length;
    const bar = el("div", "actions ladd");
    const add = el("button", "btn", off ? "Add a card (" + off + " more)" : "Every card is on");
    add.id = "cardAdd";
    add.disabled = !off;
    add.onclick = openAddSheet;
    bar.appendChild(add);
    host.appendChild(bar);
    renderAddSheet();
    if (had && had !== document.activeElement && !had.closest("#cardPark") && document.body.contains(had)) {
      had.focus({ preventScroll: true });
      if (sel) had.setSelectionRange(sel[0], sel[1]);
    }
  };
  // The Show between games switch on the cards you make.
  const renderOwnCards = (cards) => {
    for (const row of document.querySelectorAll(".cardsw")) {
      const c = cards.find((x) => x.id === row.dataset.card);
      row.hidden = !c;
      if (!c) continue;
      setOn(row.querySelector(".sw"), !!c.on, "aria-checked");
      const hint = row.querySelector(".card-hint");
      // The library's pictures count too, and the panel's own hint knows only the four.
      const kept = c.id === "picture" && libOn() && (L.items || []).length;
      hint.textContent = c.on && !kept ? cardHint(c) : "";
      hint.hidden = !hint.textContent;
    }
  };
  document.querySelectorAll(".cardsw .sw").forEach((sw) => {
    sw.setAttribute("role", "switch");
    sw.onclick = () => toggleCard(sw.closest(".cardsw").dataset.card);
  });
  // ---- boxes with text to save ----------------------------------------------
  // The one rule for the text boxes a redraw fills in: a box follows the panel
  // until someone types in it. What they typed then stays, with the focus or
  // without, until it is saved or is what the panel has. An emptied box stays
  // empty the same way, as empty is a value to save too; one where it isn't
  // (needed) goes back to the panel's.
  const boxHad = new WeakMap();     // box -> the panel's text for it, at the last redraw or save
  const boxSaving = new WeakMap();  // box -> its saves the panel hasn't answered
  const boxUnsent = new WeakMap();  // box -> the text of a save that failed
  const setBox = (box, v) => {
    box.value = v;
    boxHad.set(box, box.value);  // as the box has it: it can change line ends
  };
  const fillBox = (box, v, needed) => {
    if (document.activeElement === box || boxSaving.get(box)) return;
    const had = boxHad.get(box) || "", now = box.value.trim();
    const typed = box.value !== had && (box.value || !needed);
    // The panel drops spaces at the ends, so text that differs from it only
    // there follows it. The space itself stays until the panel's text changes,
    // as someone may come back to type on.
    if (!typed || (now === had.trim() && now !== v.trim())) setBox(box, v);
    else boxHad.set(box, v);  // so text typed back to an older one stays too
  };
  // Posts the boxes' settings. No redraw touches a box until the panel has
  // answered: the page shows the new value before that, and a save the panel
  // never got has to leave what was typed.
  const saveBoxes = async (boxes, params) => {
    const sent = boxes.map((b) => b.value);
    boxes.forEach((b) => { boxSaving.set(b, (boxSaving.get(b) || 0) + 1); boxUnsent.delete(b); });
    const ok = await setGD(params);
    boxes.forEach((b, i) => {
      boxSaving.set(b, boxSaving.get(b) - 1);
      if (!ok) boxUnsent.set(b, sent[i]);
      else if (b.value === sent[i]) boxHad.set(b, sent[i]);  // not typed in since
    });
    return ok;
  };
  // A box without a Save button saves on its change event. After a failed save
  // the text hasn't changed again, so Enter sends it.
  const enterResends = (box) => box.addEventListener("keydown", (e) => {
    if (e.key === "Enter" && boxUnsent.get(box) === box.value) box.onchange();
  });
  // ---- text as the panel keeps it (components/gameday/message.h message_clean) ----
  const NOT_KEPT = /[\u{1F000}-\u{1FAFF}\u{2600}-\u{27BF}\u{2B00}-\u{2BFF}\u{FE00}-\u{FE0F}\u{200D}\u{20E3}\u{E0000}-\u{E007F}\0-\x08\x0b-\x1f\x7f]/gu;
  const panelText = (v) => v.replace(NOT_KEPT, "").replace(/\t/g, " ").split("\n")
    .map((l) => l.replace(/^ +| +$/g, "")).filter(Boolean).join("\n").replace(/ +/g, " ");
  const textBytes = (v) => new TextEncoder().encode(v).length;
  // The start of v whose name fits in max bytes. What the panel drops takes no
  // room: emoji, and the spaces around them past one between words.
  const fitBytes = (v, max) => {
    let out = "", bytes = 0, gap = 0;
    for (const ch of v) {
      const kept = ch.replace(NOT_KEPT, "");
      if (/\s/.test(kept)) gap = bytes ? 1 : 0;
      else if (kept) {
        bytes += gap + textBytes(kept);
        gap = 0;
      }
      if (bytes > max) break;
      out += ch;
    }
    return out;
  };
  // Holds a box to max bytes as it's typed in, so what shows is what's saved.
  // What was just typed goes first: the letters before the cursor.
  const fitBox = (input, max) => {
    const fits = (v) => fitBytes(v, max) === v;
    if (fits(input.value)) return;
    const at = input.selectionStart;
    const after = input.value.slice(at);
    const before = [...fitBytes(input.value.slice(0, at), max)];
    while (before.length && !fits(before.join("") + after)) before.pop();
    const head = before.join("");
    input.value = fitBytes(head + after, max);
    input.setSelectionRange(head.length, head.length);
  };
  // A name on one line, at most max bytes.
  const panelName = (v, max) => panelText(fitBytes(v, max).replace(/\s+/g, " "));
  const nothingKept = (v) => !!v.trim() && !panelText(v.replace(/\s+/g, " "));
  const NO_EMOJI = "The panel can't show emoji. Type some words";
  // The custom countdown: the name and the day post on their own, as they change.
  const cdName = $("#cdname");
  const cdDate = $("#cddate");
  const CD_NAME_MAX = 20;  // countdown.h kCountdownNameMax
  cdName.oninput = () => fitBox(cdName, CD_NAME_MAX);
  cdName.onchange = () => {
    if (nothingKept(cdName.value)) {
      setBox(cdName, S.cdname || "");
      return toast(NO_EMOJI);
    }
    cdName.value = panelName(cdName.value, CD_NAME_MAX);
    saveBoxes([cdName], { cdname: cdName.value });
  };
  enterResends(cdName);
  cdDate.onchange = () => setGD({ cddate: cdDate.value || "none" });
  $("#cdClear").onclick = () => { setBox(cdName, ""); setGD({ cdname: "", cddate: "none" }); };
  // The weather card's town: Look up (or Enter) posts it; the same town again
  // retries a lookup that found nothing.
  const town = $("#town");
  const postTown = () => saveBoxes([town], { town: town.value.trim() });
  $("#townGo").onclick = postTown;
  town.onkeydown = (e) => { if (e.key === "Enter") postTown(); };
  // The key for the weather's source (wxSrcPick). It goes to the panel and
  // nowhere else, as the adsb.lol key does (postKey below).
  const WX_OWN = { 1: ["Pirate Weather", "https://pirateweather.net/"], 2: ["Tomorrow.io", "https://www.tomorrow.io/weather-api/"] };
  const wxOwnName = () => (WX_OWN[S.wxsrc] || ["Your source"])[0];
  const wxKey = $("#wxKey");
  let wxKeyFor;  // the source the box is showing for
  const postWxKey = () => {
    const v = wxKey.value.trim();
    if (!v) return;
    if (!flTextOk(v)) return toast("The key can't have spaces.");
    wxKey.value = "";
    setGD({ wxsrc: S.wxsrc, wxkey: v }).then((ok) => { if (ok) toast("Key saved"); });
  };
  $("#wxKeySave").onclick = postWxKey;
  wxKey.onkeydown = (e) => { if (e.key === "Enter") postWxKey(); };
  $("#wxKeyClear").onclick = () => setGD({ wxsrc: S.wxsrc, wxkey: "" }).then((ok) => { if (ok) toast("Key cleared"); });
  // How the owner's source is doing: "" while it works or hasn't been asked.
  const wxGoesUsual = $("#wxGoes").textContent;
  const wxOwnText = () => {
    if (!S.wxkey_set) return "Until you save a key, the weather is from the usual sources.";
    const w = S.wx || {};
    const st = w.own;
    if (st === undefined || st === 200) return "";
    const src = w.trouble ? undefined : w.src;  // whose forecast is up; with trouble, none is
    return (st === 401 || st === 403 ? wxOwnName() + " didn't take the key." : st === 429 ? "This key's free calls are used up for now."
      : wxOwnName() + " didn't answer.")
      + (src === undefined ? " There's no forecast until a source answers." : src === "pirate" || src === "tomorrow" ? " The panel shows its last forecast until a source answers."
        : " The weather is from the usual sources until it works.") + " The panel keeps trying.";
  };
  // The weather block: the place the lookup found and how the reads go.
  const mins = (s) => Math.max(1, Math.round(s / 60));
  const ago = (s) => (s < 60 ? "just now" : mins(s) === 1 ? "a minute ago" : `${mins(s)} minutes ago`);
  const renderWeather = () => {
    $("#wxCard").hidden = S.town === undefined;  // firmware from before the card
    if (S.town === undefined) return;
    fillBox(town, S.town || "");
    $("#wxSrcCard").hidden = S.wxsrc === undefined;  // firmware from before the setting
    wxSrcPick();
    $("#wxKeyBox").hidden = !S.wxsrc;
    // One box for both: a key typed for one never goes to the other, whoever
    // changed the source, this page, another or the app
    if (S.wxsrc !== wxKeyFor) wxKey.value = "";
    wxKeyFor = S.wxsrc;
    $("#wxKeyNew").hidden = !!S.wxkey_set;
    $("#wxKeySet").hidden = !S.wxkey_set;
    $("#wxKeyName").textContent = wxOwnName();
    $("#wxKeyGet").href = (WX_OWN[S.wxsrc] || ["", ""])[1];
    $("#wxKeySlow").hidden = S.wxsrc !== 1;
    const own = S.wxsrc ? wxOwnText() : "";
    $("#wxOwn").hidden = !own;
    $("#wxOwn").textContent = own;
    $("#wxGoes").textContent = S.wxsrc && S.wxkey_set
      ? `Your town's place on the map and your key go to ${wxOwnName()} for the forecast. Open-Meteo finds the town, and the usual sources fill in when ${wxOwnName()} can't be used.`
      : wxGoesUsual;
    const w = S.wx;
    const place = $("#wxPlace");
    const read = $("#wxRead");
    const retry = w && w.wait_s > 0 ? `, tries again in ${mins(w.wait_s)} minute${mins(w.wait_s) === 1 ? "" : "s"}` : "";
    place.hidden = !w;
    read.hidden = true;
    if (!w) return;
    if (w.place) place.textContent = `Found: ${w.place}`;
    else if (w.lookup === -1) place.textContent = "Looking up...";
    else if (w.lookup === 200) place.textContent = `No place found for "${S.town}". Try the town and state, or a ZIP code.`;
    else place.textContent = w.trouble ? troubleLine(w.trouble) : `Couldn't reach Open-Meteo${retry}.`;
    if (!w.place) return;
    read.hidden = false;
    if (w.read_s !== undefined) {
      read.textContent = `Read ${ago(w.read_s)}: ${w.temp}°${w.unit || "F"}, ${w.cond ? w.cond.toLowerCase() + ", " : ""}high ${w.hi}, low ${w.lo}.${wxFrom(w)}`;
      if (w.held) read.textContent += " The next read waits for the game to end.";
      else if (w.trouble) read.textContent += " " + troubleLine(w.trouble);
      else if (w.read !== 200 && w.read !== -1) read.textContent += ` The last read failed${retry}.`;
      const credit = wxCredit(w);
      if (credit) read.append(" ", credit, ".");
    } else if (w.held) {
      read.textContent = "Not read yet: waiting for the game to end.";
    } else if (w.read !== -1 || w.trouble) {
      read.textContent = w.trouble ? troubleLine(w.trouble) : `Couldn't reach Open-Meteo${retry}.`;
    } else {
      read.textContent = "Not read yet.";
    }
  };
  // ---- the Flights page (components/gameday/flights.h) ------------------
  // Its distance steps (flights.h kFlRadiusMi, kFlRadiusKm), in the unit the
  // state's radius is said in, which follows the weather's degrees.
  const FL_MI = [5, 10, 15, 25, 50];
  const FL_KM = [10, 15, 25, 40, 80];
  const flRx = $("#flRx");
  const flKey = $("#flKey");
  // A receiver address or key the panel takes: printable, no spaces, 63 at most.
  const flTextOk = (v) => v.length <= 63 && /^[!-~]*$/.test(v);
  const postRx = () => {
    const v = flRx.value.trim();
    if (!flTextOk(v)) return toast("The receiver address can't have spaces.");
    saveBoxes([flRx], { flrx: v });
  };
  $("#flRxSave").onclick = postRx;
  flRx.onkeydown = (e) => { if (e.key === "Enter") postRx(); };
  $("#flRxClear").onclick = () => { setBox(flRx, ""); setGD({ flrx: "" }); };
  // The key goes to the panel and nowhere else: the box empties once it is
  // sent, and the state only ever says whether one is set.
  const postKey = () => {
    const v = flKey.value.trim();
    if (!v) return;
    if (!flTextOk(v)) return toast("The key can't have spaces.");
    flKey.value = "";
    setGD({ flkey: v }).then((ok) => { if (ok) toast("Key saved"); });
  };
  $("#flKeySave").onclick = postKey;
  flKey.onkeydown = (e) => { if (e.key === "Enter") postKey(); };
  $("#flKeyClear").onclick = () => setGD({ flkey: "" }).then((ok) => { if (ok) toast("Key cleared"); });
  const openTown = () => {
    go("display/weather");
    $("#town").focus();
  };
  $("#flTown").onclick = openTown;
  $("#clkTown").onclick = openTown;
  $("#sportsBack").onclick = () => post(byName["Select Page"], "set", { option: "Scoreboard" });

  // ---- Weather and Flights set up under Showing ---------------------------
  // The page picked is set up where it was picked: its town (found by the
  // panel from its internet address, townguess, or asked for here) and its
  // settings as chips that post as they're tapped, the panel redrawing at
  // once. The same settings stay in their cards under Display.
  // A row of chips for one setting: opts [value, label]; get reads the
  // state's value, post sends a new one.
  const chipRow = (host, opts, get, post) => {
    host.textContent = "";
    const chips = opts.map(([v, label]) => {
      const c = el("button", "chip", label);
      c.type = "button";
      c.onclick = () => { post(v); paint(); };
      host.appendChild(c);
      return [String(v), c];
    });
    const paint = () => {
      const now = String(get());
      chips.forEach(([v, c]) => { c.classList.toggle("on", v === now); c.setAttribute("aria-pressed", v === now ? "true" : "false"); });
    };
    return paint;
  };
  // Each look as the panel draws it on 128x64, read from a test panel's own
  // screen (GET /gameday/screen): what a tap on the tile puts up.
  const LOOK_PICS = {
    wx1: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAMAAADlCI9NAAAAkFBMVEX////Nys3/vlpqnuNzfZRZhLxicYtRdahaZXtGaZpJWXRCUGVBTGpBTGI5TGI5SGI5RF4xRFoxQFoxPFoxPFIpPFIpOFIpOEopNFIpNEogNFIgNEogMEogMEEgLEogLEEYLEoYLEEYKEoYKEEYKDkGKg8VITwAIggAHBgAHAgQGDEQGCkAGAgAEQQACAAABBCSMD2hAAAGOElEQVR42sVYiXbiOBCUaYSDJw7YSZyYeAjM8ZZlduP//7tVHzp9BJJ5O/XAklrdqrLUwsLq10Uop/Drs/Fqxj9o930fhm0I0woG8QmCeFWmTqG741dK9RsbtnEIaebiPekgngT0yQ32EZDfFE5BCEcyt0Ih/SBelefz2dxgLEAF6M8zAswQZ8TkGnPnZhoKR5gXUFoBNWGzqR2sgpk1dvw+Jor3AoI1wraAeygH6hGwAEu6NBjkyLkM6QfxarPBKeb5RUYqXcpJrTYdk0MsGbZcJjlynqZHqHpTfnECEiHWQp73Al/Der0cIsmR+XhVb29vkWZrGljW262Xt7U99cM4xviXSx+/NaPPxtfq4eH2DmmwaUuHXiyPU0C6FcOWK2NyA1S3d7dz8Y+PqnngiR4TQPzG0iBeBL728uLpLbUUBDMCJuBMvDGrptnSRKOPLQXMv9lWTRgUYhmzD2CWYDsXbxSYXbDltTdNLH0n89cVLmEXA2y5Wt0whFF7cmAFYTwMBug6VUvy3bdti2VrIfyYtI/5Q9e9CrAGUoeEn1nDKsc/JvG+Xinsdj88VHZ7BDdMljzcN41umtcRLAHJi6IQztUKlj4taTY4vhmPf32t75WsffDTy13Eb7MB2naEfrkidhIgiQBBUgAlRo7x7Vi8ASZh2z49TQnAlXh62u06I6D9Lnh95RI5iL8s470QClgtNcZ3I/EIFNDRcvfBErAD1jtKhpevBl33I4Hw48898d+kMOtjBMBUvIHJ9E6ZRDwc1h3pQlIrjgRgp+TMVwnSP9bCj8vPD78xeoaZhyQ+BCpT3w7H41EfD4cRAYcDdh4O376ZrBQ7fM95BXD8sszxcWD5zYTYspD6Ko0Pgcmujggw3xEBxxBOAFB5w/OvjQDmLzy0LXmDRvEh0KxkVEe6DgREzqkAyr8aatoMIX0goLjRtBWC+HRMFRqQNJ8QkIImoK5haTcDJySVwKlRgKnyz/T0OLEAAwjqcwKQLa9bzn9htwBbWgGrNHo9EGAtOXy/EIZAt638GnjyPD4dAm2FgYLcC5AU01LC8UKsyVnyT9hMQpaaSwOSUsh2dDEpjUosMEcYQrMAzn/LaQCuhhukLEMBekzAmp88iH2ApLnfa7FggV/YY+SN7MY6/CdDDZFSyi8CjQH7IZSmQRcGsYBFIgDEggV+Ya9JAO9GGoGHMUWPl9Y8QKyAYkYA8KADEF0wM+At4g/cS7uRLAu58oeeI7gIpROg3xOwcLfBAqKZEQELngHmwl5KOtHcpwLamnZGUawnZwAfOI4zugu005B8diJLRx3eq0cBdY1PVJp2UUF1BgrQZaHjgxhizUcyGbvvxwTwyoYCOhaAVi+AT3B41z0x42D2ZIeJCGXCTdAsgI6fi56uNBELOx10LpWKc6LCyiRPOcD2tkeOtOvg7AvrNfiW7WGT2hmYML76lfR5SX22Wwq7zj2Zds66c947vQugw5atA13Vs4EJw2uUhL2vPhPIgr4uW7jbdaJnL+3nZ3gOAGEr6nnmQykfP8NdGDT8/xSsD/p9Zw+Nd4fgH04DYcvW6bjaqOaPQbOAsT+M+eN1uNafAfzndKxLXzmU/pAkEWBeE+T3CeD+KuTkH42i3w+SEv8ban6GMbAG9VXQYJ+++fChPBnkXtEYb3oHJSp6V7sY4K76cgHWQ1VVBUiqev9ujPRUFwPcFa4NqioUUIkAp4I+1QcAVX5tiAigm5frJwRUlR61njysySo1b0g2J2aky8YJoJdsLm5zIWBoOiVgq7avatHkckD1J1wDamJHMQwcQz4t4DSKwJEFePg6duSJhrtxaPPN7wYepxncgTip2A5xU5OGcCpGBcDJ+l2O4jQq4DTQo0+naPhiQM+y9ZUCcrkfNSvSzslP/dMiN98vDpNz986oXvCoAKb661Kw++lD+KkcX8z4N+KfS0CeQz3jioZUKmL0lP8i3qaRuRp5zugZImJSEeOAMsuydwRk3oUqWSZ6jN1c6JMgYlJvb+/dZ4afTEbP+BKwhs4ZX97CsGyW4R0BdFN+YK8nmgGvI6j+JgEhdyZ6siwUEEyCTFKoLPH8tAA3DWMCssGKfF6AX/k0Edyd+iXIJDmy3yjgf8AfF/AfHuJSxiZjCmkAAAAASUVORK5CYII=",
    wx2: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABABAMAAAAg+GJMAAAAMFBMVEX////Nys3/vlqsts17sv+UobRSqv+DkaRqmd5zfZRSgb1ibYNBaZRKWXM5SGIAAADlFXK6AAAC4UlEQVR42sWXzW7aQBSFPzuRKouQuih7RsO+ZsE2EuoL5BWyqpfxNk/Asmx5jz5ApG4jFXXvyOqq6iIKhuK0ItwujI1tsDHQn1lYM2Pf43vOHN8ZG8JxzeRfA0yMIwHaYufGp7sCjJVI8Ys3FSsCzPqc3e2TkSGZUM4+9iGPkGYg8WViy3aAWX89eV8BULoKmfhcP+Ff5pdEg1kCqFgGswM06GEqWH5VwDLIqGBIJvNyCjNMFb+/yhuT1+VOjENXTZcA2E+lGvR1jsJF7QQSALMOBVvKPyaVp2DWTiBdRpWjoHr3ORMYUpbAKoNekYLu7VUPZnqDgk7cKCJCRdk6BXinihQeuNgjg7naWAVdu9LEz22hwHU9gFPg2mSTgvpePwPz71DITEhJPUwoKBMUhg0ysQF5Ug+ob3tSMGyILxiHUDCy1f5NgcIuAGVCfrewqRufUCjsV2sK00531UluTTt0Ol06GYBrtF0sw4mRLv1xAfvS7zZ9pn4387FUNEck1E6onVAk1E4y54QS96UI8Lkw1loccRxxQklCtEgoolcPFFcrAMhk3fTX/U8xb7/LJfgl23sA4xiFjGrTTgzW3X3AuIOgAND0x82MlEWQTd0+yNUWEUWL1iIioU7VEBHZ3Kx+NDjkfPBycuQha5lXf3wIQFb9YG+ARV79YD8NXk6An6/W8u0hpJkKsKCRcl/Ht1S88dUAaGxzMudfaEEQtioBFlVO5lGFikdVBdAod3L4lhbnVSIUjfwss+ywPZlIW9oTaZcUjI3iu6CwAuctCHda+WAnJ0Y62MkZgMOcnIh4Jb/kOSNk/WbIcU7edvr9kz9dkRfV1GDV5u9FRObp+CbXF5H3N/O4U2akkRd5WLgeEHmA5+F6kQvgAdYAdwcFa4CLNQCsQRQxHEYjboe1NXCHkccwEcCyAFywgCgColtGlb99ozSc9L0jvNUtsIbRrlUYeDHbuIflWq73H31Qo/0GXwEwRzCNTl0AAAAASUVORK5CYII=",
    wx3: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAMAAADlCI9NAAAAkFBMVEX////Nys3/vlqgq8CUkZRUmdAIsOIIquYIo+oAvtkAtuUAsuZndpBKWXMIUnkAanQAZXMAYXEAXXcAWXUAW2QAUm0AUlwATF8sR2QASGAARF4ARU4AQFYAPFUAPkYAN0wANUEANjgAMD8AMDEALDkAKDQAKSkAJC4AICoAISAAHCMAGB0AFCAAFBgAFBAAAAAaQTNXAAADJElEQVR42tWZDVvaMBCA0whPFQsioGN2fkzZUDaX///vltzl4/LRktpKt/ep12spvTeXgDzAxMiw/Et5wyHvKcC0A0Mg0Xfm/KgAjwXUszg+N3I7O4MAu1hAB6bbwp0FBl+KdoCTB+CQu71X3uELGAlBO8Cj23lD4na05HG/Ny31rUFCwLXS9JLTDsRTwIXtuWioHddPC9D6tgN0SOTOPGy4PyMiKTCZQIBdQsCrH60Bgb3wFhuc89eASC8/KSDrVhUEtSMCevUH9QdGDbwimB7QoX+mgOp8VSUMTiaA45/PIcAOZ6FFoCgKl/cVgKmfE2A1tL8VF7gVCZ/u4PDn2y0EtVNncgSsRdGrD6r+1mN+XACGrGNfAWmwjQRERgd02f4CH/h3bNYA9mEwgQq2j3we6F8YmMI2gsDUF6hGEwgOTycg/gGByl8NpxfQcz8dRaDSAsEaPJ3A1N9PRxMQYwmEi0+M/TLsJjCzwe5OLTDTQccRBQbvAMv5KDqTYBh+DUguFB1WQRslxtLluQKG3gKlsFuOAbtCMhyyMFXL7A4skatGkW7vFGWp2l+W+Wtgs7lWEAtvRi5gimadeiDKLotwg1xrrhzGQP7NLHkCZX4LjMDGiSyDWZE4gUvLUC/DW8R3cLMiIemSCFyWhkEEbmORlePaSZlTRKCZbIG6TipQlzWwStAicG5pFqh9pMEXjaku0xvD2mKdklJa7TzBEQGJEXAqjpsE60acynmjCntAYo/6ziFL26RVJqkms9VqoQkt2HfJg0ddNzpRqbuvGtShuTlOSS0WvgoIGJ6enh4a+BaiFFyWRhsSWZBaUNgLEGiESINHwBndW1CD5ubY1w29PAHLbrdrVbE8ZnCfwPmhDfuJvMTsWnm2oBDNzXGOlBEg/IiROpjsOvGcIBRibz6v7ewt0sZlafY5euyA6PqHtySvfdknQEv2HnE4/AK02gFTes5k/nUR5JFmNfYHeT8VvwPYf/Sz3XgC6icWAd9t49Z8oQ4513YSUBsG/Iq9UVSHjGu7TkGWgOvA4AKZbf2sKYAbkdHldGAUARz4ZDK8wGfyF/Co2Evee40OAAAAAElFTkSuQmCC",
    wx4: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAMAAADlCI9NAAAAkFBMVEX//////+7/99P/8rT/7bz/6qX/3YT/0k3/yVTI1Vj4sUfynzfbrXD8lh/2kSDomDjiiDDbfSzVeTHNdTHNcTm7e1K4dU7EcTa+bT+9aTm0ZT17Z2ulWkqcUEqUSlKJTFqFRFV+PF5zMGZqMGpqK2phKXFfI3ZTGYNaHHtSFItKFItKGHNKEH4sEkkYBDEABAgYfpT9AAAG+0lEQVR42r2ZDVfiOhCG6y4NvSHSFgVUQFHUXcGE///v7nwlTb+gcHZ3jqVYynmfzkySyZDs++zr6+sX2m+wz4+PTzje3993b2CvLy8vW7Ln5+fNZrNeL+bzxcPT0+Pj4xLs7u5uBqZUCVYURZ5mRUkG12bwKd4E9z49PSySEwC/PACIf0YAqB8AWH8R6Yt8WepUF3k+AUuzSZ4XBV4y8BEjMMEwgOCA9z4HoP5TpI+PnqdqQqYBAC0v0CkRAXznLEA7Aq8BINJfVPr8+PjsKq0DTDKKxYwQhKALwIJ9NyPwQQCdDsAEiPQLQ4/PepPJdDqFWEwJQCnwQilOYIKkS3+1su67BdBKwXoAKAHw+U1qSB5jr6ZkWk7kibwIBPCdpEP/R5LcfNiuFKinIAHUAsDhV+JxUNS3lU2nSkkqlKUphKAFcHDmBsy4r8gBHqAZgZoDJAHKMlfi+inq6gyNSeAiEcAdRoLQArA71L8ZuaERYAeEAGD4tUo1y2fqpzeVkReQAD43pQShCWDdiABWdkAEGg7gAGD8tVIkn/6MLWUE1IfBIGnQAPh2qx9oqTt0AHQ7YE4OWM59AHjkge/r8oQAl6cTjFBelp0AkIFkO3s2BaoUJAeYVOUUAE4/eHyvOkLz/4ATtNJwSyEESTMDSd/4UXgyBXwEKAPuTZoqw+M/0h/9uGH7MQoElAc5B6EBYHekP7L2qwegOQaiDJgZlaqsph/kI4RAwC5I6hmYkr9W7qtvGuoYA1EKakIAAE1asTwh0FVduSA3KqlnIOkbd+hciXpSwI9ByoAMECa3t2mXvhCk3gWAm9YArOWE2dn9pQDLaghoJQFo6wtBhgAZqps8DgFkILlo7qxz9nAWoB0BGgKYAeiA0U2XjdgFOgV5jUkQAdjXlAzWwtV8xRPBBQB+DAJArwOCCzRmK43EJMpAQ/orR29W7tJBIJMQOED1OoBdoHA6knGQRBlI+sZZeqPQBWcGQSsHBaDfAeKCLgBrFQHs7BUA9RSgMXjTZ9FILCKAg5srtLn7tit6dzGAMbTucgqMegFGfhzUAewrqSpr99cCsAdhvbkGADKQVFdufzXADFJA66EegDshCTwAZCCJwhx4OASAw+G6HBgCoNldSgAgA8l2Du2FAcDsXwOYUqVmDAP4DGwazIn/ZhTYXdZtc/dv5gG77gHQ7vBPZkK77fXA4dK1IFN6wFogEfAAkAPdDrD2stUQV3gsPM+uhiEFZDW0zm4jG4NlcIZF+YJ6AMqbVAqic/XALdalXJPJRHSwkRHA2FmoCQZXRPekrvOoIDhREU2wdCvKRj0QliUBOFxSEyosb2ahKD5bE2LppltFqQBshgA0kuB+Xm1LhlXFiGBm/QC6G6B3X0DjYHbRvgCjZnpDEAMM2RmFrSltPvWJnRHvkCkDYJfc6QGNdr4orO0No8I4g8p82rs31NwjkJ3ZvNMDqD/pABi2OwZ9PZn27o4VDcG+3TFPSyXcuHVX9gdMSpvP3v6AxtHqt6YdDQqalrYb6w7XdUhwl5zzDnly2+iQTKk/AR4Km/NuAJqWvq/sEWGPTHpU0KWYRj0iKJam0qxTVZcqGdooHd4lm4Umna71yHzXMC8M9kt7u2S9AEP7hNImnUhPjLqE7HrfpPM9sp4+4R/qlGZVe1T7riF2jAd0Sv9Mr1gpSYUAoNKqTTq8V3xtt9ykGlv1Oc5L3BssNF7ix787glXdcqh/91QP0zu58uVq9unfvHHlDMfJ3wvghwH+iQBiAZ36Ixuo42l5PCbJ8Rh+L3CJw4NfGWAMAnDQskgv9B6vvcHBn3b8YhGckNMPA8Rg0rJEwQQ1ZyS9PMLb5Aj6816AMf3R045rBwHQnwB0ESxVOqNsxGAoeGwU9y8BAPRPAIwjgN9wfMLxEQDGAiAuqBNA1zI1d3fy0wkaapPzyRPHR4bBr/SHYOy88xngQ46d/8xtuwnICeaec0GMH/54TOG5EeAJ/8EvrE/nQOwBD/Bey4EmwUIIOBBLT8EpkIgPjnjTgvQbAC4CYC/AOOwEeIXjpUWAM9JDQAgMy2XIgcdHBnige9frjQdAaQeMrgHQTkL2DGbCSxdBHcFTkHYF8MA3gr4AoLQA7GOA9jCUKwLQIuAwMELFwKry7Pgq7gd9BthHE85+X5uagv1uT0cvnQQxQqCIhiG/LkR/0z8Vx7+exnVJtSxXa0KYDzwCBiIwgIWJyGejyD8/nwaIF4R4RagKgxZBhIAQD4GAbCHnI8mDvgD8xxbOY7a91DK/ZM/2Ied3Ob/6vZycn+W8ljNBRDZnrrU8PupfBvDZAHjrAdjImRQjW8TqJP+8/asA64YH1uum/HZ7JgeqLKjyME4DzoOQCJQJnAqcDU3zH3n57fZ/3AAeViVdhqAAAAAASUVORK5CYII=",
    fl1: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAMAAADlCI9NAAAAkFBMVEX///////b/y1nY5/DAwMDuuEKgxNxbz5z/sACDn7tPltk5lf85nVI5h+QljlljYU4vVXogSnQgOFogOFIzLyEJVVwKSloMQVMIPT4LNkMULkQAMDkELiolKC0YKEEYKDkgHxMLHCgAJisAICAAHB8AGBcAFBULDAsAEBIADBIADAcACAgIBAAABAgABAAAAAAoiBI2AAAFnUlEQVR42sWZC3uiOhCGYxOVixUEuypVqVZd0Wr+/787ud9VdOlzsltACHxvMpPJEAD+nwu4cf4v+9eipOnvAJRxjOJSlkcAEStkx47Vnp/Ht/e3AYhovLJ+lncA5MNcgEf7WwBcDQbPPgCIPAFzHzoPAvLnmEhtIOmBVfYQoXMAKpIhFMcQxQhl/sUgQKR6V9teGhurvQlwwweEwhfRhgihlX31er16CI4PRKGWq70CU2cdAP101gNuawnA5Vzed8LoHoDpqQEAs3VZCbMspH8+253wEoDWNwGsB28IwCoMcLIqhoah63TthqFj3RUsb+ifGrNqOBDdD0CR9gUN4HkX9D1A6B+PRuXOQrE3wMIGYPqEoHOA8mFN0QFM/3AoOwbw9Iv396RwOsDQ3+/LXwbA1XvudIDUp/L7XbcAIQMMMK55UQYw9HffpQEAAOCPAuwYBAa5OM12wLgEQiOgyBsyCooaN1v6kzLQDlD6O6L/LW6iAPyBehtKN8yrPoCIfrJynSTJOySbtJJnaqnPm/+93W4LHwB4kwtoAyDakiF1W0O04SBNGuUBl/os9Kk81d8WpQMAQGB6BTaAaSwNwA/Rm7qrxpMUJu+WB9Zaf8vKsmzRAy6AOAY+wHTa63/9SH08mcCdHgbUAY5rW365LB77wA0TGI4KZAdkWS+KfqQ+3lWw2WgDEP3jYb2X8kT9k5TyVSektnAAplG/14+UPk3JjBjA9Pe7tZT/5KV8ehgGnZA8Ztrv9996UT/TAMZcIPW/17rxn5/zxaLoJhCVVD/L3hChyKT+ushzaYLL+Xjkvb8W6kR8sZjPuwGQQSgmg4ASiA7I04nqANZ82vqKqjPt+Xwxm83KTgA2GgD/TCWAzgeIPpWnba+4+EyWbgCqGT34eZsqF9zshBMeSCS6HPdcnvT7vJpZpezIBBPqhlE0VQAiFKcp6Z3jjqoveLs1wB9augJoauJO0y9jDPBQTCIROm6JuBKtmO6fD1EkAHmFoFt2gPjmuR5ISyzjvvJBOKD6AH2YpbJ+fRQcgMtRVfYfvTAKBnE6tQAmG5jnGLsPq7H7IsMAeIsFB36mAyRAAuXMKyQODSw3fnUF0FgAYjYzKZ4CyKnJK0cCrvBtgA2+AWCyPBWIinxgaZBIOFl7tS98N6tsE/BOR8IJXjIBeSFu7Ebmm9yvXZFKBRu2NsC/zgV8Vcrp5UGg9iQhf3ljvsx0BvBj2JlHwhWPhKYHFMkBx+nkdQDg5UzAz8lrOxKaVy7EWTN7OcEG0MkAz7/VxsgPHgJQI+Q8KXXONzQ8YR8g5QWbSaHUsnIkIJMX+1SQgEi9e2cTQpXurPdZpiv1jQZKHWAohvLmIADNiic8Eprtxzms8iJJKg8Ae/p25nXfBKG1r/pQOZGQtP+a4bO3oiOUbX21BbgNQOjVsC6sSMhfEGeBFS1nFGhp1d1ekmo5Abix/Efy9LpW6vKoaWh0nJhLKqFhCP797fgklWutzuIjGRjrxLzncRxAr6wP7MO18zxZHdLcvEPMBWoyQt0A4OWN+hsyEDcugMhEZEIiZZExST29RnTCyyDDgcaHg1Gfm8BPBXhyJhIk9Pwq2XI4DAGwzCE3awsfQK4JngcwCfbD8ejD8Ea9clGQUARXzjohUgDItDxSKUIbAJvguh+xSWc0CiQldeyulCKZh+iEWKenbQGcaDDqfeFT2A7eWvGLI/Duajk+QTQeDkeP9Dv+amY8+msIh8NhSD/w1cwItuDmCg1o89mOte4wHhFtCjB+0Hy9QgKwP/84Ib8VAFM4Mf3hAI7GuNU3I+CuxegVEfA0gPg2tiQO0FuNT62+mlk5h7My6uVqLSYuJnQdfyPY8rsh9iZ+1eSXALjaHA97f9t9ORXttlaoJAB42gQaYg7bfjv+hY/XPBhl+NfLfwvI+hOIt0/7AAAAAElFTkSuQmCC",
    fl2: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAMAAADlCI9NAAAAkFBMVEX///////b/+e7w9/776cfd6vzx0Iv/wjat0POOvvV4vv9Q2XRA4P8x0lr/txX/sACktsbjmgGYm5a6fwJgqvg3m95Hh9Mgikp0dXxbZXosbbdTUVA8SWUiT4AiPWQzMjQdJz0PK1MQGEEIGDYIFDkIFDEIEDEIECkIDCkIDCAADCAACCAACBgABBgABAgAAABNcHO6AAADdUlEQVR42uWUiZaiMBBF0+0CIjYCEgEhgIM9zob//3eTDRJ2UFqcM+/YRQik3k1VaPBnZoH/GsAjAL9n1mgAb26AZ1Tg9FSAX3PIE0MwQY471wWjAIIRs6M0TwteCuDnzHoOgNcB8GNmges4efnAMIyrgS8s4NtrESw+GqRBAEF9ymAQV5miEiYEaBApgASQE10L70EA7gMALDAM4yoTGMbkLegGqBUej4LrxABBYw+YrXz+eDCMwSUA32dWCcCqPg2eAPB5r0zT/nxAHr/eD2CbZtT2DA1Pcz/AyTRNOojySiSF/x7Vtzo5AO4Ba0LEKxE6YXMFgobRRADmiQwMxSL7hzAZsAqFkwHYhCCKgkBZr9euu9/vXaa2BZQPwqkAIuVDUZbv72/L5VtFy6BxBaT+fgXgMk7nGAsFWHvFtE2y+bWyrMmVlgRMnna4XEIIw2KeRgZwjGtOEHWThBqWZZvGx4ep1CXsF4VWi4XqOBBPEjvXYgDpMU2PuziVhPAfPlFptxLkE3kn2zbtiqLirVDdEGkkOIeDEyYpqR5CnuWdv+EXwPaYxrsdzlesccI09SHs8ffxW9BHKElwV9Iosk/cO4rKnCHlpDG0eClWK3Jk6XOAC6PutngkWhWm+JNqA3AtKnVjudBxxPzlEhHFzcXCnPi6IlJVar/3qB0C2912h7ewX8i9WmmHQ7O/uuJSVXWDAWgSlMQxrWePAtfiX6qH8jlwpMz0SGnagQbcKj9JGnMnDhGEJPhJOl5xtUigOHk+6xUW6jl9+I17vJsF5Mz4QJ3TJwukMwucRyg7T68xAFk2FUTGQyYBZO1b5pErf/MREpaH/DKQSbs7F2BZJsaFdVUiG99SCa5eLvFQSgLoquwsMuZoxWyH8qUUOAfJ2gGyekqQfalEw9sq+cUA/QK3mQVunrhpHjZOa/TXvbAvHc3RVgGvB7wMcGcO7ZUBbr2LNe3R9msE4d8FGNCCQTle4DN8NQC9+319MmPAzEE1pS6PSs90OqGPcwFAGonANi4DkOzcIveoAOjlGUajN/I4TNQBSJWmt6C45yS6SMeCfusAKN/qLT3h/lKP81IAbgtAuQISgNhjZX/l206AW9VfFLyoRCuAqABz1JtPYFcLCIHsX7atArAs7WdAlw9hpSD6sI+sXHMglQL0/x/QH/8oOz3+Apot57XTIvL5AAAAAElFTkSuQmCC",
    fl3: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABABAMAAAAg+GJMAAAAJFBMVEX////u6vb/sACsqrSUkZSQkJD/gUFiYWIpPFoAedXFABgAAABzOIUxAAACqElEQVR42u2WrXLcMBSFv3g27jhGfYU8SUHFhQI2xMiiYo1ZQGfcMlEbmTRgQ8z9Lp28hKrEIFMge1feZP9ikEynGtmy/q6uzr3n7J5VzCsRsw045dDaodDu4HKltXNop1E4jYIFReU04Cp9+DhXoQCK0lWa0lXaRDh9gsPKN6ZInIEEiEgMpR8uD5uqSHSioCTRpUaZEcSyABJznBsVGgeJcRVElIoESJRRxaGtidIYp0xZJMq4AqU5e/c8mF3OVjMNLD6/PxfmXuHIdc8PXO5ko0LhtFNqkspKKZxSWo1sedjhgfZsRG+nVOW0q0b+RPA8G4Pf+zDQlQpGbfra2put/iowoJLpnGzHcbNjN3DFan2FakvN7IjDlOH606R+u8rWGBiPtHnCPGFABjq2+Rymx/qTP9t5oH21tOFYAjTZ0L0M8VztikIIoofnYhWEbYjoxQoWGEWlAKMCTWuBYRzjig3o3ACL7wGdu9NS//EWFl++ns6FsdwC32ew8RH4MYfOt9v7T8bgAyrSR9BEAWkLCEjt8LSvrhWkLaLzbeBBN/S6dvO8VmzaWezQBh5s4jja3eFA2gJye3oXBjUN3N/ft3toSj8YGPRLCP8tBPQ5/jgZ3kGkXidCyVysux1Wtjb1LfT9yzt0YlDMjj5u+nhZ50QbAQ3FtGniGM45fx1NoCZekje76JzFe0Ivu5cgWolYRztYOoFArh0QkNPfTaPQCu//2C6bbQisSBEIrD8jzgI6izewusn+68HHMeCjatf5I/1LHm3gupMwvMefxTdcYc1oK+dgkKYyPWZXX9NT133dEPFrwGDq+n4/7nIa4ow8IyLtAK6nKW3tfg8aMjKoX4Sx5SgoPRHv4rwhwooWiRUy/IOWHgFFP4ONfZPX8TLum/xfoPNfnZj/v7GbghEAAAAASUVORK5CYII=",
    fl4: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABABAMAAAAg+GJMAAAAGFBMVEX////AwMBA4P//sgCUkZSQkJBBQEEAAACyr5fCAAACaklEQVR42u2XsY6bQBCGvyPG2+YRkJ8kvRsamlRXIbmItN0+w3Z0SFSurqHZ5vo8Qp4AoXuCtMNKKMViG+6EDbGiJJKR1oJl559//p0dxk+G+67oTns2WNCltrrU1liUHo8lDESZcxSijIzHnFFV0dFVVVdVbIJleKE0Z7dX3Hc5HHPyjvz3NXhmexJRLKgCJRbEKsSqU0CzIRwBeKE6EqEGCYwBZQRlRIkFitkg8meA7nmbfz2FcJiuMOYagYV5UOg1AMGbFKOhsDM226rieAS66oWNEosOxkqJPQ/EznrNIYct2xye/vpZeAD8CwAbLOoQqhELc8KCkQIlRkq9EaVtOLx6sVcjhRhCqq8MQeY0WHh2ZU5EWXh2KS5CFGMApQtWIhh92oWAMJD7fisEKb59mkS0ma74cgPgx2SvCtTqRJpopYBIDWVcibVL7e2gudarK9LH7V4ZgnrUgz9SUH7eC/D5IeIFwE/m/WIAf8WodtTOeQA3zAxv3ISBd77GO+JgAdQ4B8R7n6VhXeprwGcOPG54PAHEezL3mlIT730GkLk0nUbkyBzEA43h8cJg8HLhPrrzjpMl1GFNPBXxdeQtrlMINADIpkSyD3NRXLu9A/YuSJM5iGviGvCvQJyOBK7de73flzTvsvsSKc4eFen/AujbHqJzpxAaDaGYbdP7poW+aZumb1rgLQEiMVoslkKA8gCUs5/LHcAuiRJ2CQBtSwSUWkwhAxGrb4TbkEAD9D1JQoSdfjLNlWanTyDatbxFuxaiKKCam380z9cbtAPOO1pqIH4ogcPVRqNvkuEHiJq1DUb/Ydt/Ad4k+8eRWajHAAAAAElFTkSuQmCC",
    fl5: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAMAAADlCI9NAAAAkFBMVEXv8Ofp05bAwMD/viyWzNb/tQ3/sADEs4rCkSdyqORJmsdmcGkqaJw/S1IgP1ggOFogOFIQVYMIVWIYTIMKTkwJRVEQPlUIOjoyLBgYLkIYKEEYKDkHMz0QKUIQKxYALTEAKCwEJCwRFxgAHiEAHBMAGBgAFBUAEBEJCQYADBAADAgACBAACAgABAgABAAAAABdEg/uAAAEqUlEQVR42u2Y25aaMBSGM4Ei4dwyVWgKU8fRolXz/m/XnIAEAkE7Lm+6V8sgkHz/PiQhAHKHNeTzDNzT6P3ZAvCzBTw5BWUYhvFTI9DA+nkRODIB4F2ePUCALbYruIpDEMYhDB8jANj6fYcQAvofPyYFK+Bbm4Qr8FnuDwQ0BQELBMQxiB8zCgq/AS+FX9jaFCB+zCjwfR84jV0AWT1kIip8x3GA43j2ee7y+QI43XFewBd6tIQgW2+32ZTdKaCgXJ9lAHhMh6kQFcYeTXNulgK01YXWYMGDMe6z+xlltFGWW3teKEObB+ggEMPR95VOBi32EXJRsGQeulKzqtAFvPi6A+Y2EYjIQv71ermcz3MqFAGN73i953NduzfhuZ1OE30Che/TQvxSEHvmRPyxarP40+l0PB5//zb1rERgd2mKpi7m6QxWVemIqWsReJ0ubKRBq4EibfYHdrKdQAtqhbBNI8YdvqcfqO33e12CKiBrjglK6UkQGPpsz/OM1sDMMJTesyYKXcKp7XY7VQJQyr4haZi7mERoO6BrwzCgwzDaz/Ev0neMf2jwXWe9BNDh+XTk0zGGEJqki2HoRjP4li5c/1GWOnsrLck0Aa0iKgC5bpB2eBMlBakFL+nC8bLk5MNZkH9xe3uTCoSANiA4oO4jAKsZPB+G2GQCL+kcHjFyci3LddWTO8s6AV1C8jg8bKMcwLn9Dx2H2Og+E8HpHM7YKKEuB+tjWqrgn61lUsBgZJ7JEcVTfFYT6yoz4JnvMudtrn8h9PMtRyg6v5UtdtPSN9Qyo4Bqev8nkoLHSxHFU/qBs8ty24aaZtQFCYeWAsnse2cJFzB0p5rn03kADeaBK6Uf9sxrDi5L4ek5ChBwKwkrvxssu1GAnAcQCrp5AJLr8bDbMjCDcv9aVuSyMR1IAa/S7heADfMA3aR8G1vJjxGAX6N1HqB1f21giUFAWqWzESDkpExUBE4/x3Yvh/mPCsYI2GqQfFwtq7XSuNrZBdyuoA7rhXyaz2rNL2GyOxj40wJm5oH6la6WH+Hk/UFBpccc7ehVlEwJuEkBvZ5WdHMe1MYXAWKo6DyKaKUEyMQfrAUzseztNQwD4L6O1wLTuiUqGgd0PAYm/nA1XCShjkMXbpZ/U6OdJHRGCqLBvmH0PrAkp8I+NqBcSsfkT87WWFdfxLNs/EZElmuo63ghnU1cQZ5cosoF7wYYMIgi9vKql8DxoBrz0AACprzMvOwuEGCuyGoCAsZbSmJ/58b1/L7AYNVE/8C4rbUGuLbsjMzj0bIzukXDHZ9KrXtD0/Z+6uam3tzIXrI7vlXFP7OXfiu+8+PPPV9I7P1Z+7zzG9Edrn3uV7In2n8BjxUAFwnwPI949I840J9kdGj7g1D0CtkZFD/FjRYH4YSA/obyCGQCOIBr6FUMDlp3rD3/p/UD9RtQiFUkdmr6R2QEWAAUARLokY7t6QFodSi9y2vKDTjkQKIJhlJfHwEiZPTE9qeSAmiAqffaFJgEED1fsMumJmAUeI9444zCgZbOPdiLa1Mw1EjUR6QApQgN9ed5agi6vELNJ1FXXWH2FaJFgKgF3MULPHEEcvsLivotebbUks8AAAAASUVORK5CYII=",
    fl6: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAMAAADlCI9NAAAAkFBMVEX////OyNH/sADZmFyqqK+emp6ElK+Qh4mTcFxsanFzSCtfRjVHRkleNCNBLRpBKEFBGCA5NDg5JEA5GBgxLzUxIDgxHDknHxopGDEgGDEhGB8YGBhSExcgFBsYFDEYECkYFBgYEBgYEBAQFBgQECkQEBgQEBA1BwsQDCkQDBAIDCAIDBAICCAICBAICAgAAADjTDCMAAAFGklEQVR42s1WiWLiNhAVYKPDsrtqvPVikt0cxcQlwP//XUenRz4ITrOhL6BY0mjem8M25O0C+NsHkLy9yRnm5O0TQT9w5lMFfATkn9+L5D2DKQHysxTQcLWeJeDLQF5f6atHd8Vfvwrk708Hn2VNfnnQXzcB+TkO+vOLQDY3BvlxY5C/bgzy/cYgf94Y5I8bgzzdGP8HAQr+Ar6jPa6HqkQrJfPL3oCbw9JMs6cnoY2Qh6JHl1kKbaK3qkEGRDQrJ1Tza0LLVDbuKEOqqkEJfDzy2hQW1xqOeWQ6A9xHJOyKS1RIiYoPRHOlVyjeX7vTHKUTnVgPe4DtLMRuFLnYWQvEWqOoJVedNoCxrWt3utbA7jL3HwnYTQGo8xzLMs5ij2WyWKSy44rgTnlbCpGYWHzI9ty4ALYTdlv11YNf3rGli8Ui4T/qXcxb9/0pxqbinMgAx1KnkRgB5UQKIwmuzOIqAczJ7i0P22QxFKCia2ZDMTHpCiQDd6SxYE1AkTcxuPt6U6hGA0cbL0DZSdMlrbmMDDkkbR95Dh+LlRnDFC5hpQC0hYXLQDuGCl1b61GzToAyIzcKAlZtmDCzHXnZuAwI8J6yrBhH66mLpChWhR4Tv5e2pDNc6UHk7TgMf57ZS85N2KURQFVTtCWlHEIQ6ISJ6AE+PUxlwJNAzLn1lHlPmb7OWq73KUxzTrnctK0EfpJQuW1XXAtoxrV3vCMiyNiJnOWtyCMIBpWpAC2rKh0u5zRNbQakTJM0BQEMSjaJh3GQQwzTcyh631FVC3sHpyajFNgBSRCgARokbshD5r3y4P/BDJGAYC8AeaQGdXTo6VpyS44F0CQgTRmTJRxWzsn+MAWUAc0twsa6011Z2PkPJTtuLEAhAU4GZWJlvOb8+XAJJOYO8MyrvUskDjzA9gBXPBmDrsjj/T4XNsBxIjJB7Wf3JoMKsVPfAFYATYMAs0Xt6JuE5q4Eoku1YEgKFnA8auqjg6vgvuLUg3P7DQqAX4jUCUgxe1CR7W0PckTEjsfcVUiQKPAjgl1+3ispIf3cEHMMcL9YQDCUl6Xk0oJzM3TIn9FtcOzBZ6DPfSw9Pwgwbp17pUrAZnvY1kAqOQi4v6eybLb1dvvSHA7Ni3Z3cCWE1ccmLrD2LjAVwQUfQftgKJvRTZks2P4blbWbh/u+1CIY965PEaAEuAmP4wjmw6112NskC7Hfc/l4nISO72T7GvlCnskl/gILUEMrRiEDd1wd34H7AV8MfsJrAaf/AgkC9rKM1mDGpuxNHk7PGJGAVXcprhJQOgHZ9ZqNhFMnY5gBbsZrXG7g/tcCpCpfZqSt6kQAJkrQS6KKFBpxpX04Qg+4W7Qs61l50OH3BeSXCx4Sj98L93f+CaTX+Iw82Eg/0ISb6H2Uf1PSCLKvg+3Vbu7u2IUSTMAEqNwbyb4d9JvAvx9g2M5pBt0L5B22sdbn/sksZa0Sui1LpZR5Ukt1mJfN6vSR58D2BTVL7ykwG5cFFO825PUYv7H5vAzkVz4h5mTgfCX4+feAnG8EQiw5fJfL5XkJ/+wA0/NgiM7oTzhO/EjGgiF23191g7W1AgyB0dCp6A0hWSQMYcFPsYC1BV4k2MMZqScmAUiAI1yeA3csgCAmMiHg7PhRjX0qvAdCehk4Wxkdo592JRhkIEydS1SCPn+XcCx2IGCQ+OV5GTm4VIJIwDnij2n7AlATjvTfcolSMNGEwxL0brI45wSlgnzJbXiR419f9jKiJyryJwAAAABJRU5ErkJggg==",
    fl7: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAMAAADlCI9NAAAAkFBMVEX////l6vH/wzr/sACnyOzKkBK0aRhrpOhClvisaxhGebGnYxicXhiRWxiDUBd7SBhrSB1lQBVcOhUzSl5KMA85KQ9BJAg5JBA5JAg5IAgvIxAxHAgpHBApHAgpGAggHA8gGBAgGAggGAAgFAUQLEoIJEoLJD0OGCAYFAgOEBAIDBAICBAACBAACAgABAMAAAD6L176AAAIn0lEQVR42sWZaZuiuBaAQa0ohn2pRhGVbhdg0s3//3dzspKE4Nz5cidPFSUI5M3ZT8p7vV9PGOTTGE762ft42Bficxeky9tRb5w2tfn1noxoPvNeb8IIJMLkAOhL6xVyftLVyLq3bfLYvNK1HwH4H0VQVC6Axjz3Z4Braoqgq2s0EJL+GwA2uQTwvj4CTEz6APAojvT82hE6nybvPrMEAJDGaQoEtgSeaqT/AAD8MHx6YFJoO1JFhgBGNFpPp83SShYq4Ay/nzs3wKnt6WCyfHAAbisAQEKutdNpGLuaRNh+uCb/M0Dw2vm5wwzbum7oqNlaioO/P8hvACBHGTX1Gn7aIUkWLmQAYGQNb57+2X+9PD//yhwA4kNNR1H4x6MGAAsaridqCT2Jl145agAjwuc7DHS532BcLpdSl0D99eVtyq+f0iVVcPgl7Xik4/3wi1fXawAlyvn3Ue7QnwYQC/loduLN335/bTbeZrP9KXxyDk6tEYjIyy+YKOr22jRX+uE7YpaIS1cYqzv56S51r3mOAsg2dADAJuNx6bmmRkJ2bGVj39HJm2HoqRBKgipnHK2VG0blKgCfHgC2kkAHILXpSdPCOOjbV+YntZT3JSBrAFMUBNE5L32fAmwiIYOZ4dQ4ALpT3WjizVDqTCQKEldLgKtnxlj/+1mAKXzJwCQtAd6ire8tljaQmpvnUAVUvQk6LwEamZqq0JGuahPA2/QwaxFv8t+S4Kkm06yQTZqV4u13hEL+8luQrHshuiwBhtpLbroENmLe/qkNJu7GBggQwiUFyHXlLwxBeWGihWx0V3HESyAaqS82EeFp6WkOupC6adu6lwGiouHvR4RwEhjJZwgtXxzy2+V8riqkVwkSYKhHUMEt5uH7/LXZBpUWmU0htH0Hbsdc6kFCzE37GwcRMdNfGZVjGZ1hlGUWs9AbYBwGczacAcC2mQ0kzHyjTbANt5UKjcTSghZVSuxOtdxiYEY+oiSv7sThneimIrk3O8g0TfkUl2p+QxDy0R8I7nv/HNcA4E7uER8HiiyAHIIztaw/0sefS03wKzcE2fCwl8nougAA60yz5MPkeyrBwAKASMq8u1ysxwY4w6Px4aXiSEcWBFGoe5ybIOPGNgMws3gtcsmSoMIkS3ZzmuoWj8DL2Xo+Aoi6RQNIwKtexfJtGgULwkV4xi//AZ5QTE4A6gZgVOE/AJSRBXChzNXDLMvFqnUJHKEaoxXRnpvBGoDdGyytwAYgkE4ZgJZunqYmuLmeRVH6IGsACZXuJzt0A1QIE5pK9tTACpclsMCKMQhBrwl3yxIIseLrsxVkgQ0AeguS6feRaWhvK0IADDXkuwIqIlUT7rwlAaIiwPG/BgCxoMOR1vucYmmPY02fe7z9ojAlYCk8AFEOn6MRV5EMxWLcyBlVBSxPxRkLoCY5NlszagOjqMxGVWmy5SVx27bXayfGL9ZZXFt676lpwqyhye1kANAMESZHf7cvnABQW/GiYjfpAPV1pMoRo6nbpkTf8Am1MO/12vLR8M6i6wcYfY9+9JDcoKTSAVjNke73nksCvCYBAJTdZ77m2umlyjgO/anry5BKI/9gBUJBbWdURPDQi/r5zn+8Vkor8J5Lgn5ml7lT6clic0E0a+j2IR0NDiOEdECbzkOx89LEbjG4x8dMBZDvBAFriIi1wZEizRQcg1UEuQRoT0xFObOWP/RAjtB74QBho7DilRXGvCQrRW8D8oca0gIQBQ7IeV0EWAUiqKzZUNbStn/a1w660RBpxiEqOwkAQohUrWoU8HoUZLEgNUtJCZmLZOqtEP6BgltfgCiuMZrrnnEulk0rSOSc5u7JmzgAzt6HYKEV8nKPArFpHyrnGNU60TLrnJbk8k27FgBX8gmgD7BV3tNSPJxEsqJ1nBMASxVUmDjlr2yg+wQwQEgJ5r0CAAgRhgYwuk2vaRS9bu3KuqoFE90w0D6ezlD8CaCn777MjXx9wUFOYvDf4CD2CTGqnBIIZGU1stseE3kYc5d5loRBmoRhlpdrAKIHgbI+SfOyynOMflDVsT04WRPewyBZdoNaJmagh7dufhkKojjJcpSmURSFgRtgkJsK0NBkSRyFSOxtMACyU31wkmAUWrWHtm2237M9pbfKHTeU3DU9wRaiE6CTLT2yS7v+WLAdkhQ9jhP3zhEgo1zzWC2I0uR+3B334ySMEuWGEbgBBrWlES3SSVywmnB3EPuEPDwMZUwh7qLCn1shuHvnCSVVMQq1JumG1gBqZVgJtjYPqAperCjdHx4RzQeq+Yf9ZICIy3s0L5I8Docdqx0uGWgqN82FdrcOgFrbjUkyB8BIjmKfsILNgMZww3seAoQCmIpiB6wpXEyScRHmIhdAfxo1IdFX+fReBZBQALVPmKG8N9+JslsO2ohLNgqobWh+HV2GRp1lCVBr9555C+nrEkjgqQfdJ/RFrOwND+MB4FziiA6YH6rX19Fd31A/WAD8kvKveOAnOoEE8B9Ur77oahPVBtruOIHHdG/w52iarGpA+sECoDaEhSqDQAHwfUJ2dSxzhpnSetZaIZ0Vdc1qrIdmzAaw/rWABiFT3wTw3+oqzVGY7pZkgVPRaKw/lGW9nQtMAdC6LUpmghlg4td8kSQrVOKVTgwAhlWAOLfSsf2/FRp2s9ABIKF88lfNzTVeaUOQs3tUccaqiCwB8MqVt/q+E4BnaZJCwHLvkgJAt66DEtGacPqPx38G4Hl8cvjdbrfTFv7wA5xOi4PxDP1Rj3vy6LkW4/Hv5af5wO/lAGwCxjBTWAclLE8d1AV5qgMc+NAvevobJo3eYwLQAMSE20nNbQJ42kzeCsAk5td0LEUh3+B5lgQmjjHPKE9nFSwkoE7FKzUV2PPPAtdhFwALwW+nrfGCTyowACZjfnNaG0AzQof9bbeaCFaMcKkCy8lMmXuaKLz/ixt+nONvEf2lGuLH3n4AAAAASUVORK5CYII=",
    fl8: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAMAAADlCI9NAAAAkFBMVEX//////lan/732xlP/sACWkohA4P8xvkExukFMuzcrrz8glT8zgzc9RD8YbEAQSjYIOKwIOKQIOWwINJwINJQIMJQIMIsnMjEIMGoIMhoALIMALHsAKHsAKHMAJGwdKD0IJlMcJicIJhEAIV4OGzcAG0wAGDEAFDkAEDkAEDEBGiIAECgADCkADB0ACB8AAABqAiM+AAAGJ0lEQVR42r2ZC3uiOhCGYbnYasGKKKC1RrlYUZb//+/OzCQhAUHrKd3ZfVgu+/i9+WYSQmLUPwin/nkYA/c9PFQFRtX7bKwYAiiKWI+iqH8pegEKBppZVh55lFkG1+wegw1R23gijnin7jt+AwDazrJjNzKAGkSwBYUCGDo+BgD5LCHJQxQdDtfyei0PdJ1kgwi3ANrdmzv3ACoWi8aDfBSBOAAAweFYYkKymFWDGSApJccN5/e/DVDEjLc+iUj/gnEtrghBFZGwXhNUW21Jo4sKvsc10DT/CO5fZBR4eqWoSjRhGKDuSncS8QCAxWWjj8pnGdwItAH7BCdw7gPYN9l/CFDFjf4x8rJ9I59F0X6/B4Qjz0QZx9W9bjjQAW27NwcKgDHq8yUWgJedtfAooktSUhqqI2O/MBAJ/6+gDxWoye89EfszT0QlszDKyGyIX4DqhqaV10uZQHQBIgRISklQlTEb2YEqLis0+FISgbfPdAAqBC9JzhpBNS5AzKC4QP+Y8Gj0oRoh8AzBSkQgAhaPCsDiv6Zp2pdLWaIS/Mm4arbPMl4E9IT3SSIYKwkGTwAUwPVqmrLrQ2tB8+vrC8T3CJBR688awFhJMHgPRH0YeE1TAKDfWHmovveiBG+c2wR6XzTwLz8Yxk0H4/fwaNy+/QxlAA19hFAmMmBIpn/LrwQTowjaFgjtui1hdPDqIQCoAG4A/rplWudT0o3TqeAnZWPBX60KDGpeF0CePQSI88aA8/l0Ms183o08b6BKaUEed1Ng3APAPBhahtT/KZQBp9MphzDNeZoyXwVc5kCF8olmQXEfoCcFvQC8BEGf1NM0/fy0zN3uI/BnFG8Y/pzN/fk8OyWnpgpUGX6jCO+kgGeA5FEcpLebjWmu19VsOp15R44x8/039GKen063OfhJN8Q+cL0IeRRfr1dhuFyaVmVNp1N7ykOYMWeQDEDAHBRjDAUGlQDqkzyog/aCIvKsl8nEen3BkBDB7hPrAQn0IvgZAOhD8z930HhQl/rVwbadiW29Tl4UwtTffBACEMBwPA5AXpE+tJ6slwCLYBFYhmW9TXSCYLUGBEGQjwIQ52fwf7ddrzsA7+/vM8swPU8QEMAyDFfrLZgABKNUIQKQPtbeivQ1AAvCeNMBgmW4AhOI4KoAHMfhE1UHzxx++X0A9F8BLCTAAuTtVwcIFIBPAJAGIDg3AI6g4AxPfbYDAAMDegHQ/Mlh8uodGoDZUgBsdmCBAuAtFhz1EwYQAPW/3hTMJjwMCeA3AFCJeceBukXxPwBui3AhAF7+/JEAWIQSgPUAOPWzAAWTA2AHAAmEPsQfAPD9qS8AtjAc5GrJgEx3RBE8mYIi5gCbGwAk8CfNMOCD/wEH2BBAOtZI2AVoEUxmXP8lXNCzwPdnAQeYjwNQxWm66y0CilAATBcLLu8H6ECw89l8nJdRHcfdKmwR+IQwnXIDwtDHEvBnOEUY53UMU0KVgz6CGRDgILxcUglCCfj4YgYr2DgAVAQdC1oEwEA9EPpAEHJ9AoAScJpJz/dW//q/C+IeC9oEoZyVTP3VOuBTEz0DRnsC+uyHCeVgt5UW9BEssfgCHAfWYmoEBrA+ADH7fQbAw34gLdAIGgZ5CU+CGScgA7Q+0MxFxbzXePLTTFZBl6AVoRgE+0uwnQLj2Y9TpiwYIhD6vAt0DFCeSwDj2c/zVCfoQQh5BwQDbivgp93QkR2hTaAx0JXQ34gExGMv0aSSQEdQIeU3AenPx1ui8WotCYoAEFaaOsmj/vYjIH32C8t0ioAjIAOPtZTHl+Bu/rS+q526rcvWQqUk0BC0IHnU/0xBv7s26LqDkq0r9+Zha6mWE3ATNjfy0HzSZ9pSrdP8rntzpqDc5tptP7hZrBZfx8KFVmy5PHyW9fuvZN3GaFd7Rpdc272zXK8hbFvqSr5Xv2mU22h0ARoH7gDgfk3KEYABIXh8oDrJp/27Nq0kDwA8rAG5ZZNKBE5B2lI+HdiycZu8NnnWAXhKVAfQi6Bv04ojSAgSF/Jx8S/2DWnLMpUUQjul7ctf2Dsd3rhMOQSJp482Lsfeuo2+v3XrOb+zd1zf2byu/8Xm9W/v2jfxHwFeqf2M/g9PAAAAAElFTkSuQmCC",
    // Golf's two are drawn with the panel's own code and made-up golfers.
    golf1: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABABAMAAAAg+GJMAAAAJ1BMVEX////m4ub/sgDNys20trQ5xkEpiSkQWRD/KCn2HBgQTBAAGAgAAACHhywtAAABpElEQVR42u3WPW7DIBQAYF/hjRZMWXOODlW7eutWyVOGTo3UEzB48YjaE2QjK5O3DByq/Ab8kxhMGmcowsayxBd4vJek4JmtuBVA6XLgmar5SwUNmMaBM8QAkB85l6N+Hw2orkY12VwMDQFC3M0BLW3LEECpANCypd+xAJlaAS1DgOkYpAFtuAWmJrhVDAHiAXVZoNQAc0GEPsDmAChNEOXRTQLqvQf4GHDHiOB8jD0ARQAyGXuJJD9VJRGaSqQh8JJaCGMgcpoN32rAaAsGXA9wD7cFtpnAcXuXFfjjXAsYf6k+EHDcLAGq6qmqcn4b84G311xA5AHZ/w82ma0Qme2vgP3X4bCfun3Wdf1e/wQAFrgDASCwEB1grMY5gBqgESeiAdeF7tHAqZFEswzY2RXIqwDwgN7IVeCj0DE4A2YLzrBhiAIIaewKBlsQaStIBuwxOsAHUe5eLl52+RALyDNUx7gokXZ5mVhHAOsX0yrV6EsxrRqhCxMpBbDVGBZTNNBLZWwBvZE54GI16gyOiMG1akwDJqoxCrhYjaYg04D/anTtF1xTLAjZ9yMpAAAAAElFTkSuQmCC",
    golf2: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABACAMAAADlCI9NAAAAXVBMVEXm5ubm4ub/ygD/sgB7eXtBQEr/KClKNABBNABBMABBLAAQMKw5LAA5KAAxKAAxJADeHCkxIAApIAAYGCAIIFIIHEoIGEGsFBAIFDkIEBgAEDEAECkADCkADCAAAADzq4Z5AAADUElEQVR42u2YfXviIAzAw+h8q85tvem0d37/j3mEhJdQWltrj/1xEQKhPk9+Ekizwa/CAl+FBQG0xq6/SKNBz5RSRj3R2Yr0aoWzFc3gdNLYnDIDj6eTwoaf2WI8rXBgi5s14ftbYyOlcbAGisKGn9mCADiwxc0uegDrGx/jnAGUskotBYAGXK8am1FXp7Qdr1dlm+0zBQFwYMuusAlt22ptetvamW690SrbbH+SGA6v2ITfhQX+FBbQhQXWhQXWgmcZJ+d+WcNGAGwWkQGADWwFwHYRGQDY/hiA240BLARN7ELW3m7Zjr4/FkAppwhgx/4JYLfDTiqaGkVLOzm6dbfYI9K/ANjBnv0TwH6PnZSb0iIt7eXo1t1ij0j/DsBO9gyg/xnAOQughwD25CV+/jjAuQNwEACHA3ZSfqrZJiNMg+0We4S3ngIvAQ45AJ0AHPQwgB4B0NkBBjrAmwB4Y9NMcMqKbWtEU7b993ulC+Anb3AUAEc0bT/iVCgaoynb/vu9MgBwJIDbjS9i5JDAYkea555UfH8cQDgLAsDLcREZSMVH+BAAH4vIAMAHfAqAz0VkAODzBwAUFrgVFmgKCwK8ShHPFXVzd61StNKwwU9HSu4MOACbHoxmAAB4N90DpLqJ9D2Ayqv4pewyYtgB5dqTAarKqUZkY2oS4NUDvJPwTmcBfDge3YFzdwcGQpBgyJMwAcBVZB4jDcHEM9A8vgO5ENiDmL0FMwAqjL9VjayM00M4eA1DIEL4bVDuR2DMNSybiIqn4kthQYDkDIjnirqJtVXWxIHXJ0nuDDiAOBWblbquMRFZbxfvLujLBIAKeyUBQioOOxBSMQJAbdIA8M+dBYC+qV1yqVgAvAaAsAP8CQAhHON3IAGIUrEE8CEAEv9LeR+8T/VoCDqpOA0BA/DLKAAkTicCVOkh7AkBp+LMLZgBYLIw9uQMqO4hHLyGQtMZeOY1LJuI/lfF917H/hWclGHPfB1HiYgB6vrF5KK6tyBR06riKgXI14RqNICaWBVXTbcqzpTlEcALSR4gLovG7sCYqpiyUGcHfPRVcBp2YMQZoJKw6lbFnZqwNwTN3DMw6u8CAdAkNe8MAPrx6RlQ7p/Go6riHMBT/zgtKn8BKDIYzHvRh4sAAAAASUVORK5CYII=",
  };
  // A row of looks as pictures: opts [value, label, pictures]; more than one
  // picture (Take turns) shows them in turn while the tile is on screen.
  const lookTiles = (host, opts, get, post) => {
    host.textContent = "";
    const tiles = opts.map(([v, label, pics]) => {
      const t = el("button", "looktile");
      t.type = "button";
      const img = el("img");
      img.alt = "";
      img.src = pics[0];
      img.dataset.pics = pics.join(" ");
      t.append(img, el("span", null, label));
      t.onclick = () => { post(v); paint(); };
      host.appendChild(t);
      return [String(v), t];
    });
    const paint = () => {
      const now = [].concat(get()).map(String);  // a list where several can be on
      tiles.forEach(([v, t]) => { const on = now.includes(v); t.classList.toggle("on", on); t.setAttribute("aria-pressed", on ? "true" : "false"); });
    };
    return paint;
  };
  let lookTurn = 0;
  setInterval(() => {
    if (document.hidden) return;
    lookTurn++;
    document.querySelectorAll(".looktile img").forEach((img) => {
      const pics = img.dataset.pics.split(" ");
      if (pics.length > 1 && img.offsetParent) img.src = pics[lookTurn % pics.length];
    });
  }, 2000);
  // Each page under Showing as the panel draws it on 128x64, read from a test
  // panel's screen like the looks above: the Scoreboard is the demo build's
  // made-up teams (no real team's logo) and Smart board four example rows.
  // Weather and Flights use their first look's picture.
  const PAGE_PICS = {
    "Weather": LOOK_PICS.wx2,
    "Flights": LOOK_PICS.fl1,
    "Scoreboard": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABABAMAAAAg+GJMAAAAJFBMVEX///+9yr3/0gC9vr05iUopaTEgZcUYWawIOBDNECm0DCAAAABtKEqUAAACJ0lEQVR42u2VMW7rMAyGNRbQpM1z1zdq1AV6hJ4gV8jwlqehgK9g9AbtItRDYOty7ydlyZJjJ1bykIcCJQSFosRPJMXAwt8p4gewDjj50+n4GyMsPz5HDD/WAXiEJfmO4+dDAccjpVACxvoIYg3gjhqM96bgPx4MyGrAb1j1jI/vxEXnXZPufcDwQwnIiua/nif5tQog32F4/6eAsvOuSQAM5xHsrQHcUYPhQgpkF0KmhZPeCbGIwHeXAeSVFrJYrwPOajA7uAWA37B4xlXJAI4AWUr7OlEULOFqAVkJGCBcJUCUMCHvBfj/CUATybyRfj6u3wPg2Cqj4qZDcjdAxlmyKmdDHcDNrmijjb/jKoC6ThIgBS95VEQg8wiAuQmAf0CswW0A7/ytACfCI041CKHUFPHxnYiPqceXlH52SHn6/ggOh0PL8krTWzvPbGhfosFitskc5q7rZsBSrLKqbSwASrWkMSRJswn48xSP2LZRls9Ca8hDNUARp6ELtgBiCVBE4Cvt5Is92r0KQOCqDZFzBgkA5AVAnsIEoCvtXkBWRAC4iE0sYqtSDdQZ4MozNqV5fsZ97dKfWQxshjvR9BqqNl5DDUZ20RcApgCwyr6YTAIAB6hhECbSgs5+vAFPHQB6FeBhCxHFXVrhcG94iZXpiwi0BmFOge71bMCupt0J4BNA620AuYVUQwQc8BTaHIEXequIdBfnntUg5haWiI5qUCH9iu0v9IhsOX6yDsgAAAAASUVORK5CYII=",
    "Clock": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABAAgMAAACvuJfsAAAACVBMVEX////Gw8YAAABEc3clAAAA50lEQVR42u2SsQ3CMBBFn8EVooCCKbICRQagoHLNKIghmAFFFJZwR4ELZsgSaSjoYmGKxMJIEURIoETiGlvn77t//77IeB2DN+9IQI22K4DBDvI1QJR4W6ELAFmfGeSbwFxFiV+TvKl1J4VqrWSFzsi/3CIOVf/un1BxfGa5v2F+QTI4jJvqoeVE1gOSLQHOFUeN3xdHjdcFUGprozEd5znSSTtHOs6kOA7TtLmFxFdVn9ddAENdApixBJg+kbQzQCxm3sDiCngjY4C/BOWXwCRcogrpg4NrGlNMkpOhNImFoUnSjm3zDjV3Qu28tJVoAAAAAElFTkSuQmCC",
    "Smart board": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAIAAAABABAMAAAAg+GJMAAAAElBMVEX///8A4uYg4kH/0gD/ICAAAAAacL+0AAAB3UlEQVR42uWXXZKDIAzHefEAPHgBZzwB4w3cd6zN/a+yBAiEL4tru9vpMqKWIT//CQSogItFPAUghCiIvI3KfV0bANBDAWBtVFa4f70OoI1kUwfhEazNthNgNW4YV+wzi4Ee8C78h4X9HWsAsJorcAABFUB0oQmgjl0AdKEJqLqQK4gBLQEsiP0AH2kXBydBxBEIQ4sTKYwCB5wp69Vc+HsAvCuA0qVWbtM0w1S0zgngSMgUbq8G6Dgfw7zkAOOKdYdqCtDYmTI/XQUIYMznCehZKIgrAmXEaUDMR/+euYBG6MZk5PcBsiA6o6jiuYC4GkAyEmEi3ewIoHyojkJZ9HAxFy4Cajvjm6dzd1FLG5CsCTaGMZBKGcsdLwW74hTRCHwOQGvlAKrpQjFyvGFfdvywqYcA2qPAXHxNsIB98WqOAJQD4Z1UKGT4eCw/AKBxrwJMpAAgFxT0A+wLV/NrgLAWWhfSldnG0EdPfejm+gGA2nk9lG2ETcrk9zmAHEFyq7OATY65VR0Q/jFk54NtiwA5SqcouJQoyPdGr8raOgOJtI27VDkf5Jur7ev7twHaGbmjtVsHEoBX3AaEczrf5tkwjo8AwzGADCQ8ioF3QTMXzCQaTdQZQJaAf52N39/xm3FGjF34AAAAAElFTkSuQmCC",
  };
  // A 128x64 picture drawn here: Effects draws past the panel's screen copy,
  // so its tile is a wave pattern like its Distortion Waves effect, and a
  // page with no picture yet shows its name.
  const drawnPic = (draw) => {
    const c = document.createElement("canvas");
    c.width = 128;
    c.height = 64;
    const g = c.getContext("2d");
    g.fillStyle = "#000";
    g.fillRect(0, 0, 128, 64);
    draw(g);
    return c.toDataURL();
  };
  const pagePics = {};
  const pagePic = (page) => {
    if (PAGE_PICS[page]) return PAGE_PICS[page];
    if (!pagePics[page]) {
      pagePics[page] = drawnPic((g) => {
        if (page === "Effects") {
          for (let y = 0; y < 64; y++) {
            for (let x = 0; x < 128; x++) {
              const v = Math.sin(x / 9) + Math.sin(y / 7) + Math.sin((x + y) / 13) + Math.sin(Math.hypot(x - 64, y - 32) / 8);
              g.fillStyle = `hsl(${Math.round((v + 4) * 45)},100%,50%)`;
              g.fillRect(x, y, 1, 1);
            }
          }
          return;
        }
        g.fillStyle = "#fff";
        g.font = "12px monospace";
        g.textAlign = "center";
        g.textBaseline = "middle";
        g.fillText(page, 64, 32);
      });
    }
    return pagePics[page];
  };
  const WX_LOOKS = [LOOK_PICS.wx1, LOOK_PICS.wx2, LOOK_PICS.wx3, LOOK_PICS.wx4];
  // The Flights looks in the panel's order (flights_settings.h kFlLookKeys)
  const FL_LOOKS = [["radar", "Radar", LOOK_PICS.fl1], ["around", "All around you", LOOK_PICS.fl2], ["board", "Flight board", LOOK_PICS.fl3], ["trip", "The trip", LOOK_PICS.fl4],
    ["tilted", "Tilted radar", LOOK_PICS.fl5], ["ride", "Ride along", LOOK_PICS.fl6], ["night", "Night map", LOOK_PICS.fl7], ["globe", "Globe", LOOK_PICS.fl8]];
  const wxpLook = lookTiles($("#wxpLookChips"),
    [[1, "Sky", [WX_LOOKS[0]]], [2, "Big picture", [WX_LOOKS[1]]], [3, "Day ahead", [WX_LOOKS[2]]], [4, "Posters", [WX_LOOKS[3]]], [0, "Take turns", WX_LOOKS]],
    () => S.wxlook || 0, (v) => setGD({ wxlook: v }));
  const wxpUnit = chipRow($("#wxpUnitChips"), [[0, "Auto"], [1, "°F"], [2, "°C"]],
    () => S.wxunit || 0, (v) => setGD({ wxunit: v }));
  const wxpLine = chipRow($("#wxpLineChips"), [[0, "Takes turns"], [1, "High and low"], [2, "Rain and wind"], [3, "Next hours"], [4, "Humidity"], [5, "Sunset"]],
    () => S.wxline || 0, (v) => setGD({ wxline: v }));
  const wxSrcPick = chipRow($("#wxSrcChips"), [[0, "The usual sources"], [1, "Pirate Weather"], [2, "Tomorrow.io"]],
    () => S.wxsrc || 0, (v) => setGD({ wxsrc: v }));
  const flLookHome = lookTiles($("#flLookChips"),
    FL_LOOKS.map(([k, label, pic]) => [k, label, [pic]]),
    () => (S.fllooks || "").split(","), (k) => {
      const list = (doc) => (doc.fllooks || "").split(",").filter(Boolean);
      const want = !list(S).includes(k);
      setGD((doc) => {
        const on = new Set(list(doc));
        if (on.has(k) === want) return null;
        if (want) on.add(k);
        else on.delete(k);
        if (!on.size) return "Keep at least one look on.";
        return { fllooks: FL_LOOKS.map((l) => l[0]).filter((l) => on.has(l)).join(",") };
      });
    });
  const flSideHome = chipRow($("#flSideChips"), [[0, "One plane"], [1, "Closest planes"]], () => S.flside || 0, (v) => setGD({ flside: v }));
  // clock_look.h's numbers
  const clkLook = chipRow($("#clkLookChips"),
    [[0, "Digital"], [1, "Nixie tubes"], [2, "Wall clock"], [3, "Night dial"], [4, "Flip cards"], [5, "Old scoreboard"], [6, "Ballpark sky"]],
    () => S.clklook || 0, (v) => setGD({ clklook: v }));
  const flEmptyHome = chipRow($("#flEmptyChips"), [[0, "Look farther out"], [1, "Show the weather"], [2, "Show the clock"]],
    () => S.flempty || 0, (v) => setGD({ flempty: v }));
  // The panel takes any minutes from 3 to 30 (the local API, a restored
  // backup): one that isn't a choice here gets its own chip, so the row
  // always shows what is set.
  let flEveryList = "", flEveryPaint = () => {};
  const flEveryHome = () => {
    const now = S.flevery || 3, base = [3, 6, 9, 12, 15];
    const list = base.includes(now) ? base : base.concat(now).sort((a, b) => a - b);
    if (list.join() !== flEveryList) {
      flEveryList = list.join();
      flEveryPaint = chipRow($("#flEveryChips"), list.map((m) => [m, m + " min"]), () => S.flevery || 3, (v) => setGD({ flevery: v }));
    }
    flEveryPaint();
  };
  let flRadHome = null, flRadUnit = "";
  let flRareHome = null, flRareTake;
  const flKindHome = chipRow($("#flKindChips"), [[1, "Military"], [0, "Notable"]], () => S.flkind || 0, (v) => setGD({ flkind: v }));
  // The town: asked for when there is none, or when its lookup found nothing;
  // a guess asks whether it's right; otherwise the place with Change.
  let townEdit = false;      // Change was tapped or a town typed: the box is open
  let townSaidYes = "";      // the guess said yes to, until the state stops asking
  const ptTown = $("#ptTown");
  // A phone's keyboard closing takes the focus away before Show weather is
  // tapped; the box stays open through the state reads until then.
  ptTown.oninput = () => { townEdit = true; };
  const postPageTown = async () => {
    const v = ptTown.value.trim();
    if (!v) return ptTown.focus();
    townEdit = false;
    // A town the panel never got opens the box again with what was typed.
    if (!(await saveBoxes([ptTown], { town: v }))) townEdit = true;
    renderPageSetup();
  };
  $("#ptGo").onclick = postPageTown;
  ptTown.onkeydown = (e) => { if (e.key === "Enter") postPageTown(); };
  const openTownBox = () => {
    townEdit = true;
    setBox(ptTown, S.town || "");
    renderPageSetup();
    ptTown.focus();
    ptTown.select();
  };
  $("#ptChange").onclick = openTownBox;
  $("#ptNo").onclick = openTownBox;
  $("#ptYes").onclick = async () => {
    // The same town again: the owner's from now on. Asked again if the panel never got it.
    const town = S.town;
    if (await setGD({ town })) townSaidYes = town;
    renderPageSetup();
  };
  // Whose forecast days they are; "" on firmware from before it said.
  // Tomorrow.io's own words are a link beside it (wxCredit).
  const wxFrom = (w) => w.src === "pirate" ? " Forecast from Pirate Weather."
    : w.src === "nws" ? " Forecast from the National Weather Service."
    : w.src !== "open-meteo" ? ""
    : w.nws === undefined || w.nws === 200 || w.nws === 404 ? " Forecast from Open-Meteo."
    : " Forecast from Open-Meteo, since the National Weather Service didn't answer.";
  // Tomorrow.io's terms want its name, linked, wherever its weather is shown.
  const wxCredit = (w) => {
    if (!w || w.src !== "tomorrow") return "";
    const a = el("a", null, "Powered by Tomorrow.io");
    a.href = "https://www.tomorrow.io/";
    a.target = "_blank";
    a.rel = "noopener";
    return a;
  };
  // The page's town line and the strip under the board, in words.
  const wxAgo = (s) => (s < 60 ? "just now" : mins(s) === 1 ? "1 min ago" : mins(s) + " min ago");
  // A town with no place yet, in the town box's own tests: -1 is a lookup
  // on its way, 200 an answer that found no such place, anything else no answer.
  const townLookText = () => {
    if (!S.town) return "waiting for your town";
    const look = (S.wx || {}).lookup;
    if (look === -1) return "looking up " + S.town;
    if (look === 200) return "no place found for " + S.town;
    return "couldn't reach Open-Meteo";
  };
  const pageStatusText = (page) => {
    if (page === "Flights" && S.fl) {
      const f = S.fl;
      if (!f.place) return townLookText();
      return flStatus(f).replace(/^Not reading: /, "") + (f.place ? " · near " + f.place : "");
    }
    if (page === "Weather") {
      const w = S.wx;
      if (!S.town || !w || !w.place) return townLookText();
      if (w.read_s === undefined) return w.place + " · reading the forecast";
      return w.place + " · " + w.temp + "°" + (w.unit || "F") + (w.cond ? " and " + w.cond.toLowerCase() : "") + " · updated " + wxAgo(w.read_s);
    }
    return "";
  };
  const renderPageSetup = () => {
    if (!S) return;
    const page = entValue("Select Page");
    const wx = page === "Weather", fl = page === "Flights" && !!S.fl;
    const status = $("#pageStatus");
    // Flights only borrows the weather's town, so of the weather's troubles it has just the internet.
    const wt = (S.wx || {}).trouble;
    const trouble = S.captive && (wx || fl) ? { head: "Wi-Fi needs a sign-in", text: "Use a home network or a hotspot." }
      : wt && (wx || (fl && !S.wx.place && wt.s === "offline")) ? wt : null;
    // The line above the picture says it then (renderTrouble).
    const words = trouble ? "" : pageStatusText(page);
    status.hidden = !words;
    if (words) {
      const span = status.querySelector("span");
      span.textContent = " · " + words;
      span.prepend(el("b", null, page));
      const credit = page === "Weather" ? wxCredit(S.wx) : "";
      if (credit) span.append(" · ", credit);
    }
    // Games take over (wake.h): its switch on Weather and Flights, and while
    // a game of the owner's has the panel, the page that comes back after
    $("#takeRow").hidden = S.takeover === undefined;
    $("#takeRow small").textContent = rotOn()
      ? "When one of your teams plays, the game takes the panel near its start, and your list goes on after the final."
      : "Brings the game up over the weather or flights, then goes back.";
    renderRotation();
    renderLooks();
    const back = { flights: "Flights", weather: "Weather" }[S.takeback] || "";
    $("#takeBack").hidden = !back || page !== "Scoreboard";
    if (back) {
      $("#takeBack small").textContent = back + " comes back after the final.";
      $("#takeBackNow").textContent = "Back to " + back + " now";
      $("#takeBackNow").onclick = () => post(byName["Select Page"] || "select/Select Page", "set", { option: back });
    }
    $("#clkCtls").hidden = S.clklook === undefined;  // firmware from before the looks
    clkLook();
    $("#clkDateRow").hidden = S.clkdate === undefined || S.clklook !== 0;  // Digital's own
    $("#clkWxRow").hidden = S.clkwx === undefined;  // firmware from before the switch
    $("#clkTown").hidden = !S.clkwx || !!(S.wx && S.wx.place);  // on with no town found, the looks have no weather to show
    // While the list goes round, the box is there only to ask: for a list
    // with the Weather or Flights in it and no town, or one the panel guessed.
    const turns = $(".showcard").classList.contains("turns");
    const box = $("#pageTown");
    const uses = turns ? rotSaved().some((r) => r.k === "weather" || (r.k === "flights" && !!S.fl)) : wx || fl;
    box.hidden = S.town === undefined || !uses;  // firmware from before the town
    if (box.hidden) return;
    const w = S.wx || {};
    const guess = !!S.townguess && S.town !== townSaidYes;
    if (!S.townguess) townSaidYes = "";
    const notFound = !!S.town && !w.place && w.lookup === 200;
    const ask = townEdit || !S.town || notFound;
    $("#ptAsk").hidden = !ask;
    $("#ptGuess").hidden = ask || !guess;
    $("#ptPlace").hidden = ask || guess;
    if (turns && !ask && !guess) return void (box.hidden = true);
    $("#ptGo").textContent = turns ? "Save town" : fl ? "Show planes" : "Show weather";
    if (ask) {
      $("#ptAsk b").textContent = S.town && !notFound ? "Your town" : "Where's the panel?";
      $("#ptAsk small").textContent = notFound
        ? `No place found for "${S.town}". Try the town and state, or a ZIP code.`
        : "A ZIP code is enough. Weather, Flights and your home teams all use it.";
      fillBox(ptTown, S.town || "", true);
    } else if (guess) {
      $("#ptGuess b").textContent = "Is this your town? " + (w.place || S.town);
    } else {
      const retry = w.wait_s > 0 ? `, tries again in ${mins(w.wait_s)} min` : "";
      $("#ptPlace b").textContent = w.place ? (fl ? "Planes near " : "Weather for ") + w.place
        : w.lookup === -1 ? "Looking up " + S.town + "..." : trouble ? trouble.head : "Couldn't reach Open-Meteo" + retry;
      $("#ptPlace small").textContent = w.place ? "The same town as " + (fl ? "Weather" : "Flights") + " and your home teams."
        : (trouble && trouble.text) || "";
      $("#ptPlace small").hidden = !$("#ptPlace small").textContent;
    }
  };
  // Weather's and Flights' looks and choices, on their own pages.
  const renderLooks = () => {
    $("#wxpSet").hidden = S.wxlook === undefined && S.wxunit === undefined && S.wxline === undefined;
    $("#flCtls").hidden = !S.fl;
    {
      $("#wxpLookSub").hidden = $("#wxpLookChips").hidden = S.wxlook === undefined;
      $("#wxpUnitSub").hidden = $("#wxpUnitChips").hidden = S.wxunit === undefined;
      $("#wxpLineSub").hidden = $("#wxpLineChips").hidden = S.wxline === undefined;
      wxpLook(); wxpUnit(); wxpLine();
    }
    if (S.fl) {
      // A panel from before the eight looks sends no fllooks
      $("#flLookSub").hidden = $("#flLookHint").hidden = $("#flLookChips").hidden = S.fllooks === undefined;
      $("#flSideSub").hidden = $("#flSideChips").hidden = S.flside === undefined || !(S.fllooks || "").split(",").includes("radar");
      flLookHome(); flSideHome();
      const unit = /km$/.test(S.fl.radius || "") ? "km" : "mi";
      if (unit !== flRadUnit) {
        flRadUnit = unit;
        flRadHome = chipRow($("#flRadChips"), (unit === "km" ? FL_KM : FL_MI).map((d, i) => [i, d + " " + unit]),
          () => S.flrad || 0, (v) => setGD({ flrad: v }));
      }
      flRadHome();
      // A panel from before rare planes sends no flrare: no rows for them.
      const rare = S.flrare !== undefined;
      $("#flRareSub").hidden = $("#flRareChips").hidden = !rare;
      $("#flKindSub").hidden = $("#flKindChips").hidden = $("#flRareHint").hidden = !rare || S.flrare === 1;
      // Firmware that can put a rare plane over any screen says whether it is watching.
      const take = !!S.fl && S.fl.watch !== undefined;
      if (take !== flRareTake) {
        flRareTake = take;
        flRareHome = chipRow($("#flRareChips"), [[1, "Off"], [0, "On Flights"]].concat(take ? [[2, "Take the panel"]] : []),
          () => S.flrare || 0, (v) => setGD({ flrare: v }));
      }
      $("#flTakeHint").hidden = S.flrare !== 2;
      flRareHome(); flKindHome();
      // Firmware without them leaves them out of its state
      $("#flEmptySub").hidden = $("#flEmptyChips").hidden = S.flempty === undefined;
      $("#flIssRow").hidden = S.fliss === undefined;
      flEmptyHome();
    }
  };

  // ---- The rotation (rotation.h) -------------------------------------------
  // What the panel shows, as one list: the owner's screens and pictures in
  // their order, each up for its own time. A tap on one's picture keeps it up
  // until play. The state has the rows as the set text:
  // "My rotation=weather|60,lib:12|20,scoreboard|60".
  const ROT_WORDS = { scoreboard: "Scoreboard", clock: "Clock", weather: "Weather", flights: "Flights", effects: "Effects", smartboard: "Smart board" };
  const ROT_SECS = [5, 10, 15, 20, 30, 45, 60, 120, 300, 600, 900, 1800, 3600];
  const rotOn = () => !!(S && S.rot);
  const rotSaved = (doc = S) => {
    const t = (doc && doc.rots) || "";
    return t.slice(t.indexOf("=") + 1).split(",").filter(Boolean).map((r) => {
      const [k, s] = r.split("|");
      return { k, s: Number(s) || 30 };
    });
  };
  // Nothing saved yet: the page the panel is on is the whole list.
  const rotRows = (doc = S) => {
    const rows = rotSaved(doc);
    if (rows.length) return rows;
    const page = entValue("Select Page");
    return [{ k: Object.keys(ROT_WORDS).find((k) => ROT_WORDS[k] === page) || "scoreboard", s: 60 }];
  };
  // One thing in the list and the panel is on it. The Scoreboard alone never
  // plays (rotation.h rot_plays): it is the panel as it is without a list.
  const rotAlone = (rows) => rows.length === 1 && (rotOn() || ROT_WORDS[rows[0].k] === entValue("Select Page"));
  const rotText = (rows, doc = S) => {
    const t = (doc && doc.rots) || "";
    return (t.slice(0, t.indexOf("=")) || "My rotation") + "=" + rows.map((r) => r.k + "|" + r.s).join(",");
  };
  // The panel's own pictures: the library's, or the four slots without one.
  const rotPics = () => {
    if (libOn() && (L.items || []).length) return L.items.map((it) => ({ k: "lib:" + it.id, n: it.n, src: "/gameday/library?file=" + it.id }));
    return ((S && S.pics) || []).map((p) => ({ k: "pic:" + p.id, n: "Picture " + p.s, src: "/gameday/picture?slot=" + p.s + "&id=" + p.id }));
  };
  const rotTime = (s) => (s < 60 ? s + " sec" : s < 3600 ? Math.floor(s / 60) + " min" + (s % 60 ? " " + (s % 60) + " sec" : "") : Math.floor(s / 3600) + " h" + (s % 3600 ? " " + rotTime(s % 3600) : ""));
  const rotPic = (k) => rotPics().find((p) => p.k === k);
  // A library row before the library was read: nobody knows yet if it's there.
  const rotUnread = (k) => k.startsWith("lib:") && !libKnown;
  const rotGone = (k) => !ROT_WORDS[k] && !rotPic(k) && !rotUnread(k);
  const rotName = (k) => ROT_WORDS[k] || (rotPic(k) || { n: rotUnread(k) ? "A picture" : "A picture that was deleted" }).n;
  // The name of the picture the rotation has up now, "" for none.
  const rotPicUp = () => {
    const up = rotOn() && S.rotrow ? rotRows()[S.rotrow - 1] : null;
    if (!up || ROT_WORDS[up.k]) return "";
    return (rotPic(up.k) || { n: "a picture" }).n;
  };
  // No picture comes up between games: the list has its own, or never has the
  // Scoreboard up.
  const rotNoCard = () => rotOn() && (rotRows().some((r) => !ROT_WORDS[r.k]) || !rotRows().some((r) => r.k === "scoreboard"));
  const rotMax = () => (S && S.rotrows) || 16;
  let rotSig = "";
  let rotGoes = null;  // the place a pressed arrow moves its row to
  let rotTimer = null;
  let rotSeen = 0;   // the row up at the last read, 0 before the first
  let rotEnd = 0;    // when its time is over, 0 when this page didn't see it go up
  const rotAdd = (k) => {
    const full = "Your list is full. Take one out first.";
    if (rotRows().length >= rotMax()) return toast(full);
    return setGD((doc) => {
      const rows = rotRows(doc);
      if (rows.length >= rotMax()) return full;
      // The first one added starts it (a list already playing stays as it is).
      return Object.assign({ rots: rotText(rows.concat([{ k, s: ROT_WORDS[k] ? 60 : 20 }]), doc) }, rotSaved(doc).length > 1 ? {} : { rot: 1 });
    });
  };
  // How often, and how many times, a tapped picture still loading is looked at.
  const ROT_LOOK_MS = 700;
  const ROT_LOOKS = 12;
  let rotTap = 0;  // the last tap on a row, or on play: only that one's answer is told
  let rotTapped = "";  // what that row shows
  // A row up at once, until play.
  const rotKeep = async (i, k) => {
    const mine = ++rotTap;
    rotTapped = k;
    // The only one stays up anyway, but for a game that has the panel.
    if (rotRows().length < 2 && !(rotOn() && S.rotgame && !S.rotrow)) return rotSaved().length && !rotOn() ? setGD({ rot: 1 }, { rotrow: 1 }) : undefined;
    rotSeen = 0;
    const ok = await setGD(Object.assign(rotOn() ? {} : { rot: 1 }, { rothold: i + 1 + ":" + k }), { rotrow: i + 1 });
    if (!ok) return;
    // The panel answers before it does it, and leaves it undone when the row
    // was taken out, or the list stopped, since this page's last read.
    const kept = (doc) => doc.rothold && doc.rotwait !== "failed" && (rotSaved(doc)[doc.rotrow - 1] || {}).k === k;
    let doc = await panelNow();
    if (doc && !kept(doc)) {  // a busy panel gets a second look
      await pause(1500);
      doc = await panelNow();
    }
    // Keep score is over the list, and the picture is read once it's put away.
    const scoring = (doc) => !!doc.keep && doc.keep.on;
    // A library picture is read first, and one that can't be is passed over.
    for (let n = 0; doc && kept(doc) && doc.rotwait === "loading" && !scoring(doc) && mine === rotTap && n < ROT_LOOKS; n++) {
      await pause(ROT_LOOK_MS);
      doc = await panelNow();
    }
    if (!doc || mine !== rotTap) return;
    toast(kept(doc) && scoring(doc) ? rotName(k) + " is up once the game you're keeping score of is over"
      : kept(doc) ? rotName(k) + (doc.rotwait === "loading" ? " is still loading. It stays up once it's there, until you press play." : " stays up until you press play")
      : doc.rotwait === "failed" ? rotName(k) + " couldn't be loaded, so it isn't up. Try again, or upload it again."
      : doc.rothold && doc.rotgame && !doc.rotrow ? "Your game has the panel. " + rotName(k) + " is back after the final."
      : "Your list just changed, so " + rotName(k) + " isn't kept up. Try again.");
  };
  $("#rotPlay").onclick = () => {
    rotTap++;
    if (!rotOn()) return setGD({ rot: 1 }, { rotrow: 1 });
    if (S.rothold) {
      rotSeen = -1;  // its time starts now
      return setGD({ rothold: 0 }, S.rotgame ? { rotrow: 0 } : {});  // the game is back
    }
    const up = rotRows()[S.rotrow - 1];
    return up && setGD({ rothold: S.rotrow + ":" + up.k });
  };
  $("#rotAdd").onclick = () => {
    const [, close, q] = libLayer("Add to your list", `<div class="lhead"><h3>Add to your list</h3><button class="btn primary" data-x>Done</button></div>
      <div data-pics><div class="sub">Your pictures</div><div class="libgrid" data-pgrid></div></div>
      <div class="sub">Screens</div><div class="libgrid" data-sgrid></div>`, () => $("#rotAdd").focus());
    q("pgrid").style.setProperty("--ar", $("#libGrid").style.getPropertyValue("--ar"));
    const marks = [];
    const mark = () => marks.forEach(([k, t, m, name]) => {
      const n = rotRows().filter((r) => r.k === k).length;
      t.classList.toggle("on", n > 0);
      m.textContent = n > 1 ? n + "× ✓" : n ? "✓" : "+";
      t.setAttribute("aria-label", "Add " + name + (n > 1 ? ", in your list " + n + " times" : n ? ", in your list" : ""));
    });
    const tile = (grid, k, name, src) => {
      const t = el("button", "libtile rotpick");
      const pic = el("span", "libimg");
      const img = el("img");
      img.loading = "lazy";
      img.src = src;
      img.alt = "";
      pic.appendChild(img);
      const line = el("span", "rotline");
      const m = el("i");
      line.append(el("span", "libname", name), m);
      t.append(pic, line);
      t.onclick = async () => {
        const sent = rotAdd(k);
        mark();
        await sent;
        mark();  // one the panel didn't take is out again
      };
      grid.appendChild(t);
      marks.push([k, t, m, name]);
    };
    const pics = rotPics();
    q("pics").hidden = !pics.length;
    pics.forEach((p) => tile(q("pgrid"), p.k, p.n, p.src));
    Object.keys(ROT_WORDS).forEach((k) => tile(q("sgrid"), k, ROT_WORDS[k], pagePic(ROT_WORDS[k])));
    mark();
    q("x").onclick = close;
    q("x").focus();
  };
  // The panel is off or dark, and time stands still (rotation_screen.cpp).
  const rotDark = () => $("#board").classList.contains("asleep") || mirror.dark || S.night_now === "off";
  let rotWasDark = false;
  // Under the name of what is up: how long it has, and what is next.
  const rotNext = () => {
    const rows = rotRows();
    if (S.keep && S.keep.on) return rotOn() && rows.length > 1 ? "Waits until the game you're keeping score of is over" : "The game you're keeping score of has the panel";
    // No row can go up: every picture in it was deleted, or won't load. Effects
    // is only off for as long as the panel has something to say.
    if (rotOn() && !S.rotrow && !S.rotgame && (S.rotwait === "nothing" || S.rotwait === "failed")) return rows.some((r) => r.k === "effects") ? "Effects comes back in a moment" : "Nothing in your list can show. Add something else.";
    // One that wouldn't load is tried again each minute.
    if (rotAlone(rows) && S.rotwait === "loading") return "Loading the picture";
    if (rotAlone(rows) && !S.rothold && !(S.rotgame && !S.rotrow)) return "The only one in your list, so it stays up";
    if (!rotOn()) return "Your list isn't playing. Press play to start it.";
    if (S.rotgame && !S.rotrow) return "Your list goes on after the final";
    if (!S.rotrow) return "Your list starts in a moment";
    if (S.rothold) return "Stays up until you press play";
    if (rotDark()) return "Goes on when the screen is back on";
    let n = S.rotrow % rows.length;
    while (n !== S.rotrow - 1 && rotGone(rows[n].k)) n = (n + 1) % rows.length;
    const left = rotEnd ? Math.ceil((rotEnd - Date.now()) / 1000) : 0;
    if (S.rotgame) return "Your game comes back after this";
    return (left > 0 ? rotTime(left) + " left, then " : "Then ") + rotName(rows[n].k);
  };
  setInterval(() => {
    if (!settingsRead() || document.hidden || $("#rotDeck").hidden) return;
    if (rotDark() !== rotWasDark) return renderRotation();
    $("#rotNext").textContent = rotNext();
  }, 1000);
  const renderRotation = () => {
    // Before the settings are read, as after a restart, a panel with the list
    // looks like one without: what was drawn stays.
    if (!settingsRead()) return;
    const has = S.rots !== undefined;  // firmware from before the rotation
    $("#rotDeck").hidden = $("#rotBox").hidden = !has;
    $("#showCtls").hidden = has;
    if (!has) return $(".showcard").classList.remove("turns");
    const on = rotOn();
    const rows = rotRows();
    const turns = on && rows.length > 1 && !S.rothold;
    // A screen's own settings are under the list while it stays up.
    $(".showcard").classList.toggle("turns", turns);
    const up = on ? S.rotrow : rotAlone(rows) ? 1 : 0;
    // Picture rows change nothing the page hears about: read again when the
    // row up should be over.
    rotWasDark = rotDark();
    if (!turns || !up) {
      rotSeen = rotEnd = 0;
      clearTimeout(rotTimer);
    } else if (rotWasDark) {
      // How long it was dark for isn't known here, so neither is what is left.
      rotSeen = up;
      rotEnd = 0;
      clearTimeout(rotTimer);
    } else {
      // Its time changed while it is up: what is left stays, cut to the new
      // time (rotation.h rot_after_edit).
      const most = rows[up - 1] ? Date.now() + rows[up - 1].s * 1000 : 0;
      const fresh = up !== rotSeen;
      if (fresh || rotEnd > most) {
        rotEnd = fresh && !rotSeen ? 0 : most;
        rotSeen = up;
        clearTimeout(rotTimer);
        if (most) rotTimer = setTimeout(() => scheduleState(0, false), most - Date.now() + 700);
      }
    }
    $("#rotWhat").textContent = on && S.rotgame && !up ? "Your game has the panel" : on && up && rows[up - 1] ? rotName(rows[up - 1].k) : entValue("Select Page") || "Scoreboard";
    $("#rotNext").textContent = rotNext();
    const play = $("#rotPlay");
    const go = !on || !!S.rothold;  // what a press does: play, or keep this one up
    play.hidden = on ? !up || (rows.length < 2 && !S.rothold) : rotAlone(rows);
    if (play.dataset.go !== String(go)) {
      play.dataset.go = String(go);
      play.innerHTML = `<svg viewBox="0 0 24 24" aria-hidden="true"><path d="${go ? "M7 4v16l13-8z" : "M6 4h4v16H6zM14 4h4v16h-4z"}"/></svg>`;
      play.setAttribute("aria-label", go ? "Play the list" : "Keep this one up");
      play.title = go ? "Play the list" : "Keep this one up";
    }
    $("#rotAdd").disabled = rows.length >= rotMax();
    const pics = rotPics();
    const sig = JSON.stringify([rows, pics.map((p) => [p.k, p.n]), libKnown, S.panels, S.rows]);
    const host = $("#rotRows");
    const mark = () => host.querySelectorAll(".rotrow").forEach((r, i) => {
      const mine = i + 1 === up;
      r.classList.toggle("on", mine);
      if (mine) r.setAttribute("aria-current", "true");
      else r.removeAttribute("aria-current");
      // How far along it is, when this page saw it start.
      const bar = r.querySelector("u");
      const run = mine && turns && rotEnd ? String(rotEnd) : "";
      if (bar.dataset.run === run) return;
      bar.dataset.run = run;
      bar.style.animation = "none";
      void bar.offsetWidth;
      bar.style.animation = run ? `rotbar ${rows[i].s}s linear ${(rotEnd - Date.now()) / 1000 - rows[i].s}s both` : "";
    });
    if (sig === rotSig || (document.activeElement && document.activeElement.tagName === "SELECT" && host.contains(document.activeElement))) return mark();
    // The arrow that was pressed keeps the focus on the row it moved, or the
    // row's other one at either end of the list.
    const had = host.contains(document.activeElement) && document.activeElement.closest(".rotrow");
    const at = had ? [rotGoes !== null ? rotGoes : [...host.children].indexOf(had), [...had.querySelectorAll("button")].indexOf(document.activeElement)] : null;
    rotGoes = null;
    rotSig = sig;
    host.textContent = "";
    // A row's controls know its place as drawn. The rows can change on another
    // phone while a dropdown here has the focus, which keeps the old ones.
    const drawn = rotText(rows);
    // to: where the row up is after it, by its place before (from 0). The
    // panel follows it there; -1 when it is the one taken out.
    const edit = (fn, to) => {
      const box = document.activeElement;
      if (box && host.contains(box) && box.tagName === "SELECT") box.blur();
      const upAt = (doc) => (doc.rot && doc.rotrow && to ? to(doc.rotrow - 1) : null);
      const at = upAt(S);
      if (rotSeen > 0 && at !== null && at >= 0) rotSeen = at + 1;  // the same one, moved
      rotSig = "";  // a box here shows the choice, taken or not
      return setGD((doc) => {
        if (rotText(rotRows(doc), doc) !== drawn) return "Your list just changed, so nothing was saved. Try again.";
        // The one kept up taken out: play on, also when it is in the list twice.
        return Object.assign({ rots: rotText(fn(rotRows(doc)), doc) }, upAt(doc) === -1 && doc.rothold ? { rothold: 0 } : {});
      }, (doc) => {
        const now = upAt(doc);
        const left = fn(rotRows(doc)).length;
        return now === null ? {} : now >= 0 ? { rotrow: now + 1 } : { rotrow: doc.rotrow > left ? 1 : doc.rotrow, rothold: 0 };
      });
    };
    rows.forEach((r, i) => {
      const pic = pics.find((p) => p.k === r.k);
      const name = rotName(r.k);
      const gone = rotGone(r.k);
      // The same one twice: its place tells them apart.
      const said = name + (rows.filter((x) => x.k === r.k).length > 1 ? ", " + (i + 1) + " of " + rows.length : "");
      const row = el("div", "rotrow");
      row.setAttribute("role", "listitem");
      const shot = el("button", "rotshot");
      shot.setAttribute("aria-label", "Keep " + name + " up" + said.slice(name.length));
      shot.title = "Keep it up";
      shot.disabled = gone;
      const img = el("img");
      img.alt = "";
      if (pic) { img.loading = "lazy"; img.src = pic.src; } else if (ROT_WORDS[r.k]) img.src = pagePic(ROT_WORDS[r.k]);
      shot.appendChild(img);
      shot.onclick = () => rotKeep(i, r.k);
      const what = el("div", "rotwhat");
      what.append(el("b", null, name));
      if (gone) what.append(el("small", null, "Passed over"));
      const time = el("select");
      time.setAttribute("aria-label", "How long " + name + " stays up" + said.slice(name.length));
      ROT_SECS.concat(ROT_SECS.includes(r.s) ? [] : [r.s]).sort((a, b) => a - b).forEach((s) => {
        const o = el("option", null, rotTime(s));
        o.value = s;
        o.selected = s === r.s;
        time.appendChild(o);
      });
      time.onchange = () => {
        const s = Number(time.value);
        edit((all) => all.map((x, k) => (k === i ? { k: x.k, s } : x)));
      };
      what.appendChild(time);
      const mv = el("span", "rotmove");
      const mk = (label, title, fn, off) => {
        const b = el("button", null, label);
        b.title = title;
        b.setAttribute("aria-label", title + " " + said);
        b.disabled = off;
        b.onclick = fn;
        mv.appendChild(b);
      };
      const swap = (j) => {
        // The same screen in both rows: the panel sees only their times change and
        // keeps the place that is up (rotation.h rot_moved_to).
        const twins = rows[j].k === r.k;
        // Only for the redraw inside edit, which runs its function again at the save.
        rotGoes = j;
        edit((all) => {
          [all[i], all[j]] = [all[j], all[i]];
          return all;
        }, (at) => (twins ? at : at === i ? j : at === j ? i : at));
        rotGoes = null;
      };
      mk("▲", "Move up", () => swap(i - 1), i === 0);
      mk("▼", "Move down", () => swap(i + 1), i === rows.length - 1);
      mk("✕", "Take out", () => (r.k === rotTapped && rotTap++, edit((all) => all.filter((_, k) => k !== i), (at) => (at === i ? -1 : at > i ? at - 1 : at))), rows.length === 1);
      row.append(shot, what, mv, el("u"));
      host.appendChild(row);
    });
    mark();
    if (at) {
      const bs = [...host.children[Math.min(at[0], rows.length - 1)].querySelectorAll("button")];
      const again = [bs[at[1]], bs[at[1] === 1 ? 2 : 1], $("#rotAdd")].find((b) => b && !b.disabled);
      if (again) again.focus({ preventScroll: true });
    }
  };
  const flAgo = (s) => (s < 60 ? s + " s ago" : mins(s) + " min ago");
  const flWait = (s) => (s < 3600 ? mins(s) + " min" : Math.round(s / 3600) + " h");
  // Why no rare plane takes over any screen now (components/gameday/wake.h rare_hold).
  const FL_HOLD = {
    live: "no rare plane takes over in Live games or a sport playlist while you have a favorite team",
    dark: "the screen is dark",
    game: "a game, race, round or bout of yours is near, on or just over",
    unread: "still finding out when your teams play",
  };
  // What the page is doing, for the card and under Showing.
  const flStatus = (f) => {
    if (!f.place && (f.on || S.flrare === 2)) return "Not reading: set your town in Weather first";
    if (!f.on && !f.watch) return "Not reading: " + (FL_HOLD[f.hold] || "Flights isn't on screen");
    if (f.err === "limit") return "Paused: adsb.lol's daily limit" + (f.wait_s > 0 ? ", back in " + flWait(f.wait_s) : "");
    if (f.err === "net" || f.err === "http") {
      return (f.src === "receiver" ? "Can't reach your receiver" : "Can't reach flight data")
        + (f.wait_s > 0 ? ", tries again in " + flWait(f.wait_s) : "");
    }
    if (f.read_s < 0) return "Looking for planes";
    if (!f.on) return "Watching for rare planes, from " + (f.src === "receiver" ? "your receiver" : "adsb.lol") + ", read " + flAgo(f.read_s);
    const n = f.n ? f.n + (f.n === 1 ? " plane nearby" : " planes nearby") : "No planes nearby";
    return n + ", from " + (f.src === "receiver" ? "your receiver" : "adsb.lol") + ", read " + flAgo(f.read_s);
  };
  const renderFlights = () => {
    const f = S.fl;
    $("#flCard").hidden = !f;  // firmware from before the Flights page
    if (!f) return;
    $("#flHome").textContent = f.place ? "Planes near " + f.place : "";
    $("#flHome").hidden = !f.place;
    $("#flTown").hidden = !!f.place;
    const unit = /km$/.test(f.radius || "") ? "km" : "mi";
    fillBox(flRx, S.flrx || "");
    $("#flRxClear").hidden = !S.flrx;
    $("#flKeyNew").hidden = !!S.flkey_set;
    $("#flKeySet").hidden = !S.flkey_set;
    // Firmware from before the setting leaves it out of its state
    $("#flEverySub").hidden = $("#flEveryChips").hidden = $("#flEveryHint").hidden = S.flevery === undefined;
    flEveryHome();
    $("#flStatus").textContent = flStatus(f);
  };
  // ---- the F1 page (components/gameday/racing.h) ------------------------
  // The scenes in the panel's order (racing_settings.h f1_scenes_text), so
  // what is posted reads back the same.
  const F1_SCENES = ["track", "ribbon", "battle", "driver"];
  const f1Picked = () => (S && S.f1scenes ? S.f1scenes.split(",").filter(Boolean) : []);
  document.querySelectorAll(".sw[data-f1]").forEach((sw) => {
    sw.setAttribute("role", "switch");
    sw.onclick = () => {
      const on = new Set(f1Picked());
      if (on.has(sw.dataset.f1)) on.delete(sw.dataset.f1);
      else on.add(sw.dataset.f1);
      if (!on.size) return toast("Keep at least one scene on.");
      setGD({ f1scenes: F1_SCENES.filter((k) => on.has(k)).join(",") });
    };
  });
  // Follow, on the card.
  const f1Drivers = [$("#f1Driver")];
  f1Drivers.forEach((s) => { s.onchange = () => setGD({ f1driver: s.value }); });
  const f1Look = $("#f1Look");
  f1Look.onchange = () => setGD({ f1look: f1Look.value });
  // A 256x64 or 128x128 screen (racing_page.h f1_big) has the looks in
  // place of the scenes; firmware from before Look has no f1look.
  const f1Big = () => S.f1look !== undefined && (64 * (S.panels || 1) >= 256 || (S.rows || 1) > 1);
  // What the page is doing, for the card and the strip under the board.
  const f1Status = (f) => {
    if (!f.on) return "Not reading: F1 isn't on screen";
    if (f.fails > 0 && f.read_s < 0) return "No race data right now, trying again";
    if (!f.gp) return "Loading the race weekend";
    if (!f.session) return f.gp + ": between sessions";
    // A session that is over keeps its result up: read every 5 minutes, not every 10 s
    if (f.over) return f.gp + ", " + f.session.toLowerCase() + " over" + (f.lap ? " after lap " + f.lap : "") + ", result read " + f.read_s + " s ago";
    if (f.read_s < 0 || f.read_s > 120) return f.gp + ", " + f.session.toLowerCase() + ": waiting for timing";
    return f.gp + ", " + f.session.toLowerCase() + (f.lap ? ", lap " + f.lap : "") + ", read " + f.read_s + " s ago";
  };
  let f1DriverSig = null;
  const renderF1 = () => {
    const f = S.f1;
    $("#f1Card").hidden = !f;  // firmware from before the F1 page
    if (!f) return;
    const picked = f1Picked();
    const big = f1Big();
    $("#f1LookRow").hidden = !big;
    $("#f1ScenesHint").textContent = big ? "Pick how the F1 page looks on this screen." : "Pick the scenes the F1 page shows. One stays on screen; two or more take turns.";
    if (big && document.activeElement !== f1Look) f1Look.value = String(S.f1look || 0);
    $("#f1DriverHint").textContent = big
      ? "The driver the big track's line is about and overtakes are told for." : "The driver Your driver shows and overtakes are told for.";
    document.querySelectorAll(".sw[data-f1]").forEach((sw) => {
      setOn(sw, picked.includes(sw.dataset.f1), "aria-checked");
      sw.closest(".ctl").hidden = big;
    });
    // The drivers the panel lists, and the one followed even when it isn't among them
    const codes = (f.drivers || []).slice().sort();
    if (S.f1driver && !codes.includes(S.f1driver)) codes.unshift(S.f1driver);
    const sig = codes.join(",");
    if (sig !== f1DriverSig) {
      f1DriverSig = sig;
      f1Drivers.forEach((s) => {
        s.textContent = "";
        s.add(new Option("Nobody", ""));
        codes.forEach((c) => s.add(new Option(c, c)));
      });
    }
    f1Drivers.forEach((s) => { if (document.activeElement !== s) s.value = S.f1driver || ""; });
    $("#f1Status").textContent = f1Status(f);
  };
  // ---- the UFC page (components/gameday/ufc.h) ------------------------
  // What the page is doing, for the strip under the board.
  const UFC_STATE = { scheduled: "up next", prefight: "up next", walkout: "walkouts", intro: "introductions",
                      break: "between rounds", end: "fight over", final: "final", canceled: "cancelled" };
  const ufcStatus = (u) => {
    if (!u.on) return "Not reading: UFC isn't on screen";
    if (u.fails > 0)
      return "No fight data right now, trying again" + (u.read_s >= 0 ? ", last read " + u.read_s + " s ago" : "");
    if (u.read_s < 0) return "Loading the fight card";
    if (!u.card) return "No fight card listed right now";
    if (u.bouts && !u.state && S.ufccards === "off")
      return u.card + ": " + (S.ufcfighters ? "no fighter you follow is on this card" : "Fight cards is off and you follow no fighters");
    if (!u.red && !u.blue) return u.card + ": the bouts aren't listed yet";
    const bout = (u.red || "TBA") + " vs " + (u.blue || "TBA") + (u.title ? ", title fight" : "");
    const clock = Math.floor(u.clock / 60) + ":" + String(u.clock % 60).padStart(2, "0");
    const now = u.state === "live" ? "round " + u.round + ", " + clock + " left"
      : u.state === "scheduled" && u.ahead ? "in " + u.ahead + (u.ahead === 1 ? " bout" : " bouts")
      : UFC_STATE[u.state] || u.state;
    return u.card + ": " + bout + ", " + now + ", read " + u.read_s + " s ago";
  };
  // The fighters followed, "4285679:Israel Adesanya,..." (ufc_settings.h).
  const UFC_FIGHTERS_MAX = 8;
  const ufcMine = () => ((S && S.ufcfighters) || "").split(",").filter(Boolean).map((t) => {
    const at = t.indexOf(":");
    return { id: t.slice(0, at), name: t.slice(at + 1) };
  });
  const ufcToggle = (id, name) => {
    const mine = ufcMine();
    const on = mine.some((f) => f.id === id);
    if (!on && mine.length >= UFC_FIGHTERS_MAX) return toast("That's the most fighters the panel follows");
    const next = on ? mine.filter((f) => f.id !== id) : mine.concat([{ id, name: name.replace(/[,;]/g, "") }]);
    setGD({ ufcfighters: next.map((f) => f.id + ":" + f.name).join(",") })
      .then((ok) => { if (ok) toast((on ? "Stopped following " : "Following ") + name); });
  };
  // ESPN's search covers every sport unless asked for one; its fighters have
  // sport "mma". Two can share a name, so a tile has the fighter's picture
  // where ESPN has one. ESPN sends at most SEARCH_MAX: a full page says to
  // type more of the name, since the one wanted may be past it.
  const SEARCH_MAX = 25;
  // The fighters followed with a search box, on the card and under Showing
  // while UFC is up: each place keeps its own search. Returns its redraw.
  const ufcFinder = (mineBox, q, foundBox) => {
    let found = [];
    let note = "";
    let seq = 0;
    let timer = 0;
    let sig = null;
    const renderFound = () => {
      const mine = ufcMine();
      foundBox.textContent = "";
      if (note) foundBox.appendChild(el("p", "hint", note));
      for (const it of found) {
        const on = mine.some((f) => f.id === it.id);
        const tile = el("button", "tile" + (on ? " on" : ""));
        tile.setAttribute("aria-pressed", String(on));
        if (it.img) {
          const img = el("img");
          img.alt = "";
          img.onerror = () => img.remove();
          img.src = it.img;
          tile.appendChild(img);
        }
        tile.appendChild(el("div", "n", it.name));
        tile.onclick = () => ufcToggle(it.id, it.name);
        foundBox.appendChild(tile);
      }
    };
    const show = (n, f) => { note = n; found = f || []; renderFound(); };
    q.oninput = () => {
      const text = q.value.trim();
      clearTimeout(timer);
      const mySeq = ++seq;
      if (text.length < 3) return show("");
      show("Searching ESPN...");
      timer = setTimeout(() => {
        fetch(ESPN_COMMON + "search?type=player&sport=mma&limit=" + SEARCH_MAX + "&query=" + encodeURIComponent(text))
          .then((r) => (r.ok ? r.json() : Promise.reject(new Error(String(r.status)))))
          .then((j) => {
            if (mySeq !== seq) return;
            const items = j.items || [];
            const fighters = items.filter((it) => it.sport === "mma" && Number(it.id) > 0 && it.displayName)
              .map((it) => ({ id: String(Number(it.id)), name: it.displayName, img: it.headshot && it.headshot.href }));
            show(items.length >= SEARCH_MAX ? "More fighters match than ESPN sends at once. Type more of the name to find others."
              : fighters.length ? "" : "No fighter matches", fighters);
          })
          .catch(() => { if (mySeq === seq) show("Couldn't reach ESPN's search. Try again in a moment."); });
      }, 300);
    };
    return () => {
      if (S.ufcfighters === sig) return;
      sig = S.ufcfighters;
      mineBox.textContent = "";
      for (const f of ufcMine()) {
        const row = el("div", "ctl");
        row.appendChild(el("label", null, f.name));
        const ctl = el("span", "favmove");
        const b = el("button", null, "✕");
        b.title = "Stop following";
        b.setAttribute("aria-label", "Stop following " + f.name);
        b.onclick = () => ufcToggle(f.id, f.name);
        ctl.appendChild(b);
        row.appendChild(ctl);
        mineBox.appendChild(row);
      }
      renderFound();
    };
  };
  const ufcFighters = [ufcFinder($("#ufcMine"), $("#ufcQ"), $("#ufcFound"))];
  $("#ufcCards").onchange = (e) => setGD({ ufccards: e.target.value });
  const renderUfc = () => {
    // firmware from before the UFC page's settings
    $("#ufcCard").hidden = !S.ufccards;
    if (!S.ufccards) return;
    $("#ufcCards").value = S.ufccards;
    $("#ufcStatus").textContent = S.ufc ? ufcStatus(S.ufc) : "";
    ufcFighters.forEach((r) => r());
  };
  // ---- the golf page (components/gameday/golf_page.h) -----------------
  // The scenes in the panel's order (golf_settings.h golf_scenes_text).
  const GOLF_SCENES = ["board", "golfer", "course", "holecam"];
  const golfPicked = () => (S && S.golfscenes ? S.golfscenes.split(",").filter(Boolean) : []);
  document.querySelectorAll(".sw[data-golfp]").forEach((sw) => {
    sw.setAttribute("role", "switch");
    sw.onclick = () => {
      const on = new Set(golfPicked());
      if (on.has(sw.dataset.golfp)) on.delete(sw.dataset.golfp);
      else on.add(sw.dataset.golfp);
      if (!on.size) return toast("Keep at least one scene on.");
      setGD({ golfscenes: GOLF_SCENES.filter((k) => on.has(k)).join(",") });
    };
  });
  // The leaderboard's look. golflook is 0 until somebody picks one, and the
  // panel says in golfpage.look which it draws meanwhile.
  const GOLF_LOOKS = ["", "The leader stands out and the rest race for the pin.", "A table like a golf broadcast's."];
  const golfLookNow = () => S.golflook || (S.golfpage && S.golfpage.look) || 0;
  const golfLook = lookTiles($("#golfLookChips"),
    [[1, "Spotlight", [LOOK_PICS.golf1]], [2, "Broadcast", [LOOK_PICS.golf2]]],
    golfLookNow, (v) => setGD({ golflook: v }));
  const renderGolfPage = () => {
    // firmware from before the golf page
    $("#golfpCard").hidden = !S.golfscenes;
    if (!S.golfscenes) return;
    // firmware from before the look
    $("#golfLookRow").hidden = S.golflook === undefined;
    if (S.golflook !== undefined) {
      golfLook();
      $("#golfLookHint").textContent = GOLF_LOOKS[golfLookNow()] || "";
    }
    const picked = golfPicked();
    document.querySelectorAll(".sw[data-golfp]").forEach((sw) => setOn(sw, picked.includes(sw.dataset.golfp), "aria-checked"));
  };
  // Favorites: one row per team in priority order. Every change posts the
  // whole list (favs=), the panel's own with that one change made (changeNow).
  let favKeys = [];
  // A golfer has no team table: the panel keeps the name sent with the
  // follow (favs= "pga:9478:Scottie Scheffler") and reports it in the state.
  // Until it has one, the ESPN id stands in.
  const ESPN_COMMON = "https://site.web.api.espn.com/apis/common/v3/";
  const golferName = (key) => {
    const f = ((S && S.favs) || []).find((x) => refKey(x) === key);
    return (f && f.name) || "Golfer " + key.split(":")[1];
  };
  // The state's favorite slots as keys, "" for an empty one. Playlists and
  // the remote's buttons count places in this list, gaps and all.
  let favSlots = [];
  // The button-only teams among them (state favs[].btn): a remote button
  // added each, it counts toward the 16 but plays only on its button.
  let btnKeys = [];
  const realFavKeys = () => favKeys.filter((k) => !btnKeys.includes(k));
  // From the WizMote Status entity. Without a paired remote the favorite
  // rows leave out which button lands on them.
  let remotePaired = false;
  // Remote, Device tab: one "Add a remote" row until a remote is paired, the
  // full card after. The panel listens for a new remote only while WizMote
  // Auto-Discovery is on, which this page turns on when asked and the panel
  // turns off by itself after REMOTE_WINDOW_S (pages/wizmote.yaml).
  const REMOTE_WINDOW_S = 30;
  let remoteKnown = false;      // a WizMote Status has come in
  let remoteListening = false;  // the panel's pairing window is open
  // The window this page asked for: the status before it ("from"), and
  // whether the panel has said it's listening yet ("open"). What the status
  // reads once that window closes says whether a remote paired.
  let remoteAsked = null;
  let remoteMissed = false;     // the window this page opened closed with no new remote
  const renderRemoteState = () => {
    if (!remoteKnown) return;
    const status = $("#wizStatus").textContent;
    if (remoteAsked && remoteListening) remoteAsked.open = true;
    // The switch goes off before the status catches up, so this waits for
    // the status to stop saying Listening.
    if (remoteAsked && remoteAsked.open && !remoteListening && !/^Listening/.test(status)) {
      const fresh = /^Paired/.test(status) && status !== remoteAsked.from;
      remoteAsked = null;
      remoteMissed = !fresh;
      if (fresh) {
        toast("Remote paired");
      }
    }
    $("#remoteAdd").hidden = remotePaired;
    $("#remoteCard").hidden = !remotePaired;
    const step = remoteListening ? "listen" : remoteMissed ? "missed" : "";
    const listenText = "The panel listens for " + REMOTE_WINDOW_S + " seconds.";
    if (!remotePaired) {
      $("#remoteAdd").classList.toggle("open", !!step);
      $("#remoteAddBtn").setAttribute("aria-expanded", String(!!step));
      $("#remotePair").hidden = !step;
      $("#remotePairMsg").textContent = step === "listen"
        ? "Press any button on your WiZmote. " + listenText
        : step === "missed" ? "No remote heard. Hold the WiZmote near the panel and try again." : "";
      const acts = $("#remotePairActs");
      const want = step === "listen" ? "Cancel" : step === "missed" ? "Try again" : "";
      if ((acts.textContent || "") !== want) {
        acts.textContent = "";
        if (want) {
          const b = el("button", "btn" + (step === "missed" ? " primary" : ""), want);
          b.id = "remotePairBtn";
          b.onclick = () => remoteListen(step !== "listen");
          acts.appendChild(b);
        }
      }
      return;
    }
    $("#remoteSwap").textContent = remoteListening ? "Stop listening" : "Pair a different remote";
    const msg = $("#remoteSwapMsg");
    msg.textContent = step === "listen" ? "Press any button on the new WiZmote. " + listenText
      : step === "missed" ? "No new remote heard. This one stays paired." : "";
    msg.hidden = !step;
  };
  const remoteListen = async (on) => {
    const id = byName["WizMote Auto-Discovery"];
    if (!id) return;
    remoteMissed = false;
    remoteAsked = on ? { from: $("#wizStatus").textContent, open: false } : null;
    if (!(await post(id, on ? "turn_on" : "turn_off"))) remoteAsked = null;
    renderRemoteState();
  };
  $("#remoteAddBtn").onclick = () => { if (!remoteListening) remoteListen(true); };
  $("#remoteSwap").onclick = () => remoteListen(!remoteListening);
  let lastFavSig = null;
  const favMax = () => (S && S.favmax) || 4;
  // renderSettings() redraws the list from S, which already carries the post.
  // change(keys, doc) gives the new list of keys, or what setGD's change can.
  const postFavs = (change) => setGD((doc) => {
    const r = change(favRefs(doc).filter(Boolean), doc);
    return Array.isArray(r) ? { favs: r.join(",") } : r;
  });
  const FAVS_FULL = "That's the most favorites the panel holds";
  const dropFav = (key) => postFavs((keys) => (keys.includes(key) ? keys.filter((k) => k !== key) : null));
  // name: a golfer's, which goes with the follow; the panel keeps it (fav_names.h).
  const addFav = (key, name) => postFavs((keys, doc) => {
    if ((doc.favs || []).some((f) => f && f.btn && refKey(f) === key)) return { keepfav: key };
    if (keys.includes(key)) return null;
    if (keys.length >= (doc.favmax || 4)) return FAVS_FULL;
    return keys.concat([name ? key + ":" + name : key]);
  });
  // list with the item at place at moved up (d -1) or down (1) past the one at
  // place past, its neighbor on the page. With that one gone (-1) it moves one
  // place. null when it is there already.
  const moved = (list, at, past, d) => {
    const to = past < 0 ? at + d : past;
    if (to < 0 || to >= list.length || (to - at) * d <= 0) return null;
    const out = list.slice();
    out.splice(at, 1);
    out.splice(to, 0, list[at]);
    return out;
  };
  // The WizMote's buttons (state remote, set remote1 to remote4): what each is
  // set to, as text: fav (its own favorite), team:nfl:6, list:Name,
  // sport:football, all, live, league:nfl, none, or a page under Showing:
  // scoreboard, clock, smartboard, fx:Effect,Palette,speed,intensity. A held
  // post stands in until the panel answers.
  const remoteTargets = () => [1, 2, 3, 4].map((b) => {
    const h = S && S["remote" + b];
    const r = (S && S.remote && S.remote[b - 1]) || { v: "fav", gone: false };
    return h !== undefined ? { v: h, gone: false } : r;
  });
  // The buttons whose press lands on favorite i (key), as "1, 3": its own
  // favorite by default, or the team it was set to. Buttons whose target is
  // gone are on their own favorite for now.
  const remoteButtonFor = (key, i) => remoteTargets()
    .map((r, b) => ((r.v === "fav" || r.gone ? b === i && !btnKeys.includes(key) : r.v === "team:" + key) ? b + 1 : 0))
    .filter(Boolean).join(", ");
  const renderFavs = () => {
    const host = $("#favCtls");
    host.innerHTML = "";
    favKeys.forEach((key, i) => {
      const t = teamByKey(key);
      const row = el("div", "ctl fav");
      const img = el("img");
      img.loading = "lazy";
      img.alt = "";
      if (t) img.src = logoUrl(t[0], t[1], t[2]);
      row.appendChild(img);
      const golf = !t && LEAGUES[key.split(":")[0]] && LEAGUES[key.split(":")[0]].golf;
      const name = el("label", null, (i + 1) + ". " + (t ? t[3] : golf ? golferName(key) : key));
      const btn = remoteButtonFor(key, favSlots.indexOf(key));
      if (btnKeys.includes(key)) {
        // Added by a remote button: shown, marked, and no favorite anywhere else.
        row.classList.add("btnonly");
        name.appendChild(el("small", null, (t ? lgInfo(t[0]).name + " · " : "") + "Button only" + (btn ? " (button " + btn + ")" : "")));
      } else if (t) name.appendChild(el("small", null, lgInfo(t[0]).name + (btn && remotePaired ? " · remote button " + btn : "")));
      else if (golf) name.appendChild(el("small", null, lgInfo(key.split(":")[0]).name + " golfer"));
      row.appendChild(name);
      const ctl = el("span", "favmove");
      const mk = (label, title, fn, off) => {
        const b = el("button", null, label);
        b.title = title;
        b.setAttribute("aria-label", title);
        b.disabled = !!off;
        b.onclick = fn;
        ctl.appendChild(b);
      };
      const swap = (j) => {
        const past = favKeys[j];
        if (!past) return;
        postFavs((keys) => (keys.includes(key) ? moved(keys, keys.indexOf(key), keys.indexOf(past), j - i)
          : "That one isn't in your favorites anymore"));
      };
      mk("\u25B2", "Move up", () => swap(i - 1), i === 0);
      mk("\u25BC", "Move down", () => swap(i + 1), i === favKeys.length - 1);
      mk("\u2715", "Remove", () => dropFav(key));
      row.appendChild(ctl);
      host.appendChild(row);
    });
    if (!favKeys.length) host.appendChild(el("p", "hint", "No favorites yet."));
    $("#favAdd").hidden = favKeys.length >= favMax();
  };
  // The favorites picker stays open: a tap adds a team, or takes out one
  // already in the list (checked).
  const toggleFav = (t) => {
    const key = keyOf(t);
    if (btnKeys.includes(key)) {
      addFav(key).then((ok) => { if (ok) toast("The " + t[3] + " are a favorite now"); });
      return;
    }
    if (favKeys.includes(key)) {
      dropFav(key).then((ok) => { if (ok) toast("Removed the " + t[3]); });
      return;
    }
    addFav(key).then((ok) => { if (ok) toast("Added the " + t[3]); });
  };
  // A playlist's color and icon (playlists.h kListColors, kListIcons, copied
  // into the bundle as LIST_LOOKS by scripts/build_web.py): the panel shows
  // its name in the color, the 11 by 11 icon above it, and so does this page.
  const LOOKS = typeof LIST_LOOKS !== "undefined" ? LIST_LOOKS : { colors: [], icons: [] };
  const lookColor = (k) => (LOOKS.colors.find((c) => c[0] === k) || [])[1] || "";
  const lookIcon = (k) => (LOOKS.icons.find((c) => c[0] === k) || [])[1] || null;
  const SVG = "http://www.w3.org/2000/svg";
  // The icon as the panel's pixels, in the list's color (white with none,
  // as on the panel's black); a color with no icon is a dot of that color.
  const lookMark = (l, cls) => {
    const rows = l && lookIcon(l.icon), color = l && lookColor(l.color);
    const n = el("span", "pmark" + (cls ? " " + cls : ""));
    n.setAttribute("aria-hidden", "true");
    if (rows) {
      const svg = document.createElementNS(SVG, "svg");
      svg.setAttribute("viewBox", "0 0 11 11");
      const path = document.createElementNS(SVG, "path");
      let d = "";
      rows.forEach((r, y) => r.split("").forEach((c, x) => { if (c === "#") d += "M" + x + " " + y + "h1v1h-1z"; }));
      path.setAttribute("d", d);
      path.setAttribute("fill", color || "#ffffff");
      svg.appendChild(path);
      n.appendChild(svg);
    } else if (color) {
      n.classList.add("dot");
      n.style.background = color;
    } else {
      n.hidden = true;
    }
    return n;
  };
  // The names owners read, as the docs give them.
  const lookName = (k) => ({ bolt: "Lightning bolt" }[k] || k.charAt(0).toUpperCase() + k.slice(1));
  // Playlists (components/gameday/playlists.h): named groups of favorites.
  // Every change posts them all (lists=Name=nfl:6,nba:6;...), teams by key:
  // the panel's own with that one change made (changeNow).
  const lists = () => (S && S.lists) || [];
  const playingList = () => (S && S.list ? lists()[S.list - 1] : null);
  // Sport rows: one per sport among the favorites, worked out by the panel
  // (state sports, in its order) and never edited here. sport is the one playing.
  const sportRows = () => (S && S.sports) || [];
  const playingSport = () => (S && S.sport && sportRows().includes(S.sport) ? S.sport : "");
  // Tournament rows: the ones the panel offers now, each inside its own dates
  // (state tourneys, {k, n}, none most of the year); tourney is the one playing.
  const tourneyRows = () => (S && S.tourneys) || [];
  const playingTourney = () => (S && S.tourney ? tourneyRows().find((t) => t.k === S.tourney) || null : null);
  // What each one plays, for the bar (tourney.h kTourneys what).
  const tourneyWhat = { bowls: "bowl games and the CFP", nfl_playoffs: "the NFL playoffs", ncaa_volleyball: "the NCAA volleyball tournament" };
  // A playlist's options (playlists.h ListOpt) ride in its lists= text as @
  // tokens among its teams: @d:06 the schedule's days (0 Sunday), @t:11:00-23:00
  // its hours, @only, @today:1 or @today:0, its look, @c:blue and @i:star, and
  // its sports, @lg:nfl. The state carries them as fields.
  // A renamed playlist also says what it was called, @was:Football, and a new
  // one says @was: alone, so the panel never takes one for the other
  // (list_renamed). It goes last, as a name can hold a comma.
  const listToks = (refs = "") => {
    const at = refs.indexOf("@was:");
    return (at < 0 ? refs : refs.slice(0, at)).split(",").concat(at < 0 ? [] : refs.slice(at)).filter(Boolean);
  };
  const sayWas = (e, toks) => {
    const t = toks.find((x) => x.startsWith("@was:"));
    return t === undefined ? e : Object.assign(e, { was: t.slice(5) });
  };
  const wasToken = (l) => ("was" in l ? ",@was:" + l.was : "");
  const listOpts = (toks) => {
    const o = { days: "", start: "00:00", end: "00:00", only: false };
    let color = "", icon = "";
    for (const t of toks) {
      if (t.startsWith("@d:")) o.days = "0123456".split("").filter((d) => t.slice(3).includes(d)).join("");
      else if (t.startsWith("@t:")) { const [a, b] = t.slice(3).split("-"); if (a && b) { o.start = a; o.end = b; } }
      else if (t === "@only") o.only = true;
      else if (t === "@today:1" || t === "@today:0") o.today = t === "@today:1";
      else if (t.startsWith("@c:")) color = lookColor(t.slice(3)) ? t.slice(3) : "";
      else if (t.startsWith("@i:")) icon = lookIcon(t.slice(3)) ? t.slice(3) : "";
    }
    if (!o.days) { o.start = "00:00"; o.end = "00:00"; }
    o.color = color;
    o.icon = icon;
    o.lg = Object.keys(LEAGUES).filter((lg) => toks.includes("@lg:" + lg));
    return o;
  };
  const optTokens = (l) => (l.days ? ",@d:" + l.days + (l.start !== l.end ? ",@t:" + l.start + "-" + l.end : "") : "")
    + (l.only ? ",@only" : "") + ("today" in l ? (l.today ? ",@today:1" : ",@today:0") : "")
    + (l.color ? ",@c:" + l.color : "") + (l.icon ? ",@i:" + l.icon : "")
    + (l.lg || []).map((lg) => ",@lg:" + lg).join("") + wasToken(l);
  const listsParam = (ls, slots) => ls.map((l) => l.n + "=" + l.f.map((i) => slots[i]).filter(Boolean).join(",") + optTokens(l)).join(";");
  // change(ls, slots, doc) gives the new playlists, or what setGD's change can.
  const postLists = (change) => setGD((doc) => {
    const slots = favRefs(doc);
    const r = change(doc.lists || [], slots, doc);
    return Array.isArray(r) ? { lists: listsParam(r, slots) } : r;
  });
  const LISTS_FULL = "That's the most playlists the panel holds";
  // Where the playlist the page shows at place i as n is in ls: by its name,
  // as another phone may have moved it. -1 when it's gone.
  const listAt = (ls, i, n) => (ls[i] && ls[i].n === n ? i : ls.findIndex((l) => l.n === n));
  const listGone = (n) => "The playlist " + n + " isn't on the panel anymore";
  // ls with fn's fields set in that playlist, or fn's text; a field set to undefined goes.
  const listEdit = (ls, i, n, fn) => {
    const at = listAt(ls, i, n);
    if (at < 0) return listGone(n);
    const patch = fn(ls[at]);
    if (typeof patch === "string") return patch;
    const next = Object.assign({}, ls[at], patch);
    for (const k of Object.keys(patch)) if (patch[k] === undefined) delete next[k];
    return JSON.stringify(next) === JSON.stringify(ls[at]) ? null : ls.map((l, k) => (k === at ? next : l));
  };
  const listMove = (ls, i, n, j, past) => {
    const at = listAt(ls, i, n);
    return at < 0 ? listGone(n) : moved(ls, at, listAt(ls, j, past), j - i);
  };
  const listDrop = (ls, i, n) => {
    const at = listAt(ls, i, n);
    return at < 0 ? null : ls.filter((_, k) => k !== at);
  };
  // A playlist's name as the panel keeps it (playlists.h list_name_clean).
  const LIST_NAME_MAX = 16;  // kListNameMax, bytes
  const listName = (v) => v.replace(/[;=]/g, "");
  const cleanName = (v) => panelName(listName(v), LIST_NAME_MAX);
  const listMax = () => (S && S.listmax) || 16;
  // A playlist card isn't redrawn while a field in it has the focus, and Safari
  // leaves the focus there when a button is tapped. Move and Remove let go of
  // it first, so the next tap finds each playlist in its new place.
  const leaveField = () => {
    const a = document.activeElement;
    if (a && a.matches("input, select")) a.blur();
  };
  let listSig = "";
  // A league turned off on top of a playlist: its chip stays there with the
  // focus, so a second tap puts it back, until a playlist is removed (a new
  // one can take its name) or Playlists closes.
  const listKept = new Set();
  const leaveLists = () => {
    if (!listKept.size) return;
    listKept.clear();
    renderLists();
  };
  // What a redraw would lose of each playlist's sports: the rows that are open
  // and the league with the focus.
  const rowTitle = (b) => $(".xname span", b).textContent;
  const sportsHeld = () => new Map([...document.querySelectorAll("#listCtls .psports")].map((box) => {
    const at = $("[data-lg]:focus", box);
    return [box.dataset.n, { open: [...box.querySelectorAll('.xbtn[aria-expanded="true"]')].map(rowTitle),
      at: at && (at.closest(".ptop") ? ".ptop" : ".sports") + ' [data-lg="' + at.dataset.lg + '"]' }];
  }));
  const renderLists = () => {
    const host = $("#listCtls");
    const held = sportsHeld();
    host.innerHTML = "";
    const ls = lists();
    ls.forEach((l, i) => {
      // The playlist as it is now: the card isn't redrawn while a field in it
      // has focus, so this row can be behind the last post. named: what it's
      // called since a rename from here.
      let named = l.n;
      const cur = () => lists()[listAt(lists(), i, named)] || l;
      // fn(o, slots) gives the fields to set from the panel's own playlist.
      const put = (fn) => postLists((ls, slots) => listEdit(ls, i, named, (o) => fn(o, slots)));
      const box = el("div", "plist");
      const row = el("div", "ctl");
      const name = el("input", "field pname");
      name.value = l.n;
      name.oninput = () => fitBox(name, LIST_NAME_MAX);
      name.setAttribute("aria-label", "Playlist name");
      row.appendChild(lookMark(l));
      name.onchange = () => {
        const n = cleanName(name.value);
        const emoji = nothingKept(listName(name.value));
        if (!n || n === cur().n) { name.value = cur().n; return emoji && toast(NO_EMOJI); }
        if (lists().some((o, k) => k !== i && o.n === n)) { name.value = cur().n; return toast("Another playlist has that name"); }
        // Done typing: let the card redraw under its new name.
        name.blur();
        const was = named;
        postLists((ls, slots, doc) => {
          if (ls.some((o) => o.n === n)) return "Another playlist has that name";
          const next = listEdit(ls, i, was, () => ({ n, was }));
          // set_lists_ keeps the playing playlist by name, so a rename of it says again which one it is.
          const at = listAt(ls, i, was) + 1;
          return Array.isArray(next) && doc.list === at ? { lists: listsParam(next, slots), list: at } : next;
        }).then((ok) => { if (!ok) named = was; });
        named = n;
      };
      row.appendChild(name);
      const btns = remotePaired ? remoteTargets().map((r, b) => (r.v === "list:" + l.n ? b + 1 : 0)).filter(Boolean) : [];
      if (btns.length) row.appendChild(el("small", "pbtn", (btns.length > 1 ? "Buttons " : "Button ") + btns.join(", ")));
      const ctl = el("span", "favmove");
      const mk = (label, title, fn) => {
        const b = el("button", null, label);
        b.title = title;
        b.setAttribute("aria-label", title + " " + l.n);
        b.onclick = fn;
        ctl.appendChild(b);
      };
      const swap = (j) => {
        leaveField();
        const past = ls[j];  // as drawn, like i
        if (past) postLists((now) => listMove(now, i, named, j, past.n));
      };
      mk("\u25B2", "Move up", () => swap(i - 1));
      mk("\u25BC", "Move down", () => swap(i + 1));
      mk("\u2715", "Remove", () => { leaveField(); listKept.clear(); postLists((ls) => listDrop(ls, i, named)); });
      row.appendChild(ctl);
      box.appendChild(row);
      const chips = el("div", "chips pteams");
      chips.setAttribute("role", "group");
      chips.setAttribute("aria-label", "Teams in " + l.n);
      favSlots.forEach((key, fi) => {
        // A golfer has no games to play in a playlist.
        if (!key || btnKeys.includes(key) || (LEAGUES[key.split(":")[0]] || {}).golf) return;
        const t = teamByKey(key);
        const on = l.f.includes(fi);
        const c = el("button", "chip", t ? t[2] : key);
        c.title = t ? t[3] : key;
        setOn(c, on, "aria-pressed");
        c.onclick = () => {
          const want = !cur().f.includes(favSlots.indexOf(key));
          put((o, slots) => {
            const at = slots.indexOf(key);
            if (at < 0 && want) return "That one isn't in your favorites anymore";
            return { f: o.f.filter((x) => x !== at).concat(want ? [at] : []).sort((a, b) => a - b) };
          });
        };
        chips.appendChild(c);
      });
      box.appendChild(chips);
      // Its sports (playlists.h list_league_token): with one, the playlist
      // plays as Live games over its sports and its teams take over.
      const lgs = l.lg || [];
      const sports = el("div", "psports");
      sports.dataset.n = l.n;
      sports.setAttribute("role", "group");
      sports.setAttribute("aria-label", "Sports in " + l.n);
      sports.appendChild(el("span", "plabel", "Sports"));
      const sportChip = (top) => ([lg, title]) => {
        const c = el("button", "chip", title);
        c.dataset.lg = lg;
        c.title = "All " + liveName(lg) + " live games";
        setOn(c, lgs.includes(lg), "aria-pressed");
        c.onclick = () => {
          const want = !(cur().lg || []).includes(lg);
          if (top) listKept.add(l.n + ":" + lg);
          put((o) => ({ lg: Object.keys(LEAGUES).filter((k) => (k === lg ? want : (o.lg || []).includes(k))) }));
        };
        return c;
      };
      // As under Live games: the ones it plays on top, every league by sport under More leagues.
      const top = el("span", "chips ptop");
      top.append(...gameItems.filter(([lg]) => lgs.includes(lg) || listKept.has(l.n + ":" + lg)).map(sportChip(true)));
      if (top.firstChild) sports.appendChild(top);
      if (lgs.length) {
        sports.appendChild(el("small", "phint", "Plays live " + andJoin(lgs.map(liveName)) + " games. " +
          (l.f.length ? "Its teams take over while their game is on." : "Add teams to have them take over while they play.")));
      }
      const more = el("div", "leaguefold");
      const bySport = sportList(gameItems, sportChip(false));
      markSports(bySport, lgs);
      more.appendChild(foldRow("More leagues", "All " + gameItems.length + ", by sport", bySport));
      sports.appendChild(more);
      box.appendChild(sports);
      // Its options: the schedule's days and hours, Only this list's games,
      // its own Only today's games.
      const opts = el("div", "popts");
      const sched = el("div", "psched");
      sched.appendChild(el("span", "plabel", "Plays on"));
      const days = el("span", "chips pdays");
      days.setAttribute("role", "group");
      days.setAttribute("aria-label", "Days " + l.n + " plays");
      ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"].forEach((day, d) => {
        const c = el("button", "chip", day[0]);
        c.title = day;
        c.setAttribute("aria-label", day);
        const on = (l.days || "").includes(String(d));
        setOn(c, on, "aria-pressed");
        c.onclick = () => {
          const want = !(cur().days || "").includes(String(d));
          put((o) => {
            const next = "0123456".split("").filter((x) => (x === String(d) ? want : (o.days || "").includes(x))).join("");
            return next ? { days: next } : { days: "", start: "00:00", end: "00:00" };
          });
        };
        days.appendChild(c);
      });
      sched.appendChild(days);
      opts.appendChild(sched);
      if (l.days) {
        const hours = el("div", "phours");
        const hint = el("small");
        const hintFor = (o) => (o.start === o.end ? "all day" : o.end < o.start ? "into the next morning" : "");
        const mk = (label, key) => {
          const t = el("input", "num time");
          t.type = "time";
          t.value = l[key] || "00:00";
          t.setAttribute("aria-label", label + " " + l.n);
          t.onchange = () => {
            if (!t.value) return;
            const v = t.value;
            put(() => ({ [key]: v }));
            hint.textContent = hintFor(Object.assign({}, cur(), { [key]: t.value }));
          };
          hours.appendChild(el("span", "plabel", label));
          hours.appendChild(t);
        };
        mk("from", "start");
        mk("to", "end");
        hint.textContent = hintFor(l);
        hours.appendChild(hint);
        opts.appendChild(hours);
      }
      const only = el("div", "ctl");
      only.appendChild(el("label", null, "Only this list's games"));
      const sw = el("button", "sw");
      sw.setAttribute("role", "switch");
      sw.setAttribute("aria-label", "Only this list's games " + l.n);
      setOn(sw, !!l.only, "aria-checked");
      sw.onclick = () => { const only = !cur().only; put(() => ({ only })); };
      only.appendChild(sw);
      // A sport playlist plays live games: Favorite teams' own rules don't apply.
      if (!lgs.length) opts.appendChild(only);
      const today = el("div", "ctl");
      const tl = el("label", null, "Only today's games");
      const ts = el("select");
      ts.setAttribute("aria-label", "Only today's games " + l.n);
      [["", "Same as Favorites"], ["1", "On"], ["0", "Off"]].forEach(([v, t]) => { const o = el("option", null, t); o.value = v; ts.appendChild(o); });
      ts.value = "today" in l ? (l.today ? "1" : "0") : "";
      ts.onchange = () => {
        const today = ts.value === "" ? undefined : ts.value === "1";
        put(() => ({ today }));
      };
      today.appendChild(tl);
      today.appendChild(ts);
      if (!lgs.length) opts.appendChild(today);
      // Its look: a color and an icon, each with None, for its name on the
      // panel and in Playing.
      const look = (label, key, items, draw) => {
        const r = el("div", "plook");
        r.appendChild(el("span", "plabel", label));
        const g = el("span", "chips");
        g.setAttribute("role", "group");
        g.setAttribute("aria-label", label + " of " + l.n);
        [["", "None"]].concat(items).forEach(([k]) => {
          const c = el("button", "chip look");
          if (k) c.appendChild(draw(k)); else c.textContent = "None";
          c.title = k ? lookName(k) : "None";
          c.setAttribute("aria-label", c.title);
          setOn(c, (l[key] || "") === k, "aria-pressed");
          c.onclick = () => put(() => ({ [key]: k }));
          g.appendChild(c);
        });
        r.appendChild(g);
        opts.appendChild(r);
      };
      look("Color", "color", LOOKS.colors, (k) => lookMark({ color: k }));
      look("Icon", "icon", LOOKS.icons, (k) => lookMark({ icon: k, color: l.color }));
      box.appendChild(opts);
      host.appendChild(box);
      const was = held.get(l.n);
      if (!was) return;
      sports.querySelectorAll(".xbtn").forEach((b) => { if (was.open.includes(rowTitle(b))) b.click(); });
      const at = was.at && $(was.at, sports);
      if (at) at.focus({ preventScroll: true });
    });
    if (!ls.length) host.appendChild(el("p", "hint", "No playlists yet."));
    $("#listActions").hidden = false;
    $("#listAdd").hidden = ls.length >= listMax();
  };
  // ls and a new one, named by the first free number.
  const listNew = (ls, word, rest) => {
    let n = ls.length + 1;
    while (ls.some((l) => l.n === word + n)) n++;
    return ls.concat([Object.assign({ n: word + n, was: "" }, rest)]);
  };
  $("#listAdd").onclick = () => postLists((ls, _, doc) =>
    (ls.length >= (doc.listmax || 16) ? LISTS_FULL : listNew(ls, "Playlist ", { f: [] })));
  // ---- effect playlists ------------------------------------------------------
  // Effect playlists (components/gameday/fx_playlists.h): named lists of
  // effects the panel steps through on its Effects page. The state lists
  // them as [{n, shuffle, fx: [{e, p, s, i, w}]}], an effect and a palette
  // by name, w in seconds; fxlist is the one playing (0 none). Every change
  // posts them all, the panel's own with that one change made, as set text:
  // Name=effect|palette|speed|intensity|seconds,...,@shuffle;Name2=...
  const fxLists = () => (S && S.fxlists) || [];
  const fxWaits = () => (S && S.fxwaits) || [1, 2, 3, 5, 10, 15, 20, 30, 45, 60, 120, 300, 600, 900, 1800, 3600];
  const FX_WAIT_NEW = 15;  // fx_playlists.h kFxWaitDefault
  const fxListsText = (ls) => ls.map((l) => l.n + "=" + l.fx.map((e) => [e.e, e.p, e.s, e.i, e.w].join("|"))
    .concat(l.shuffle ? ["@shuffle"] : []).join(",") + wasToken(l)).join(";");
  // post: for the panel, so with what a renamed or new one was called.
  function fxFromText(v, post) {
    return v.split(";").filter(Boolean).map((p) => {
      const at = p.indexOf("=");
      const toks = listToks(at < 0 ? "" : p.slice(at + 1));
      const l = {
        n: at < 0 ? p : p.slice(0, at),
        shuffle: toks.includes("@shuffle"),
        fx: toks.filter((t) => t[0] !== "@").map((t) => {
          const [e, pal, s, i, w] = t.split("|");
          return { e, p: pal || "", s: Number(s), i: Number(i), w: Number(w) };
        }),
      };
      return post ? sayWas(l, toks) : l;
    });
  }
  const postFx = (change) => setGD((doc) => {
    const r = change(doc.fxlists || [], doc);
    return Array.isArray(r) ? { fxlists: fxListsText(r) } : r;
  });
  // Where the effect at place j of shown, the page's list, is in fx, which
  // another phone may have changed: there, moved, or, with none added or taken
  // out, there with other settings. -1 when it's gone.
  const fxAt = (fx, shown, j) => {
    const text = (x) => (x ? fxListsText([{ n: "", fx: [x] }]) : "");
    const is = (x) => text(x) === text(shown[j]);
    if (fx[j] && is(fx[j])) return j;
    const at = fx.findIndex(is);
    return at < 0 && fx.length === shown.length && fx[j] && fx[j].e === shown[j].e ? j : at;
  };
  // "1 s", "45 s", "1 min", "1 hour"
  const waitText = (w) => (w < 60 ? w + " s" : w < 3600 ? w / 60 + " min" : w / 3600 + (w === 3600 ? " hour" : " hours"));
  const fxOptions = (name) => { const e = ents[byName[name]]; return (e && e.option) || []; };
  const fxMade = () => S && S.fxlists !== undefined;
  // The panel sends its effect and palette names after the settings, so a card
  // drawn before them has only the picked one in each dropdown. Adds the rest
  // around it, in the panel's order, and keeps the pick.
  const fxFill = (host) => host.querySelectorAll("select[data-names]").forEach((s) => {
    const names = fxOptions(s.dataset.names);
    if (s.options.length > 1 || !names.length) return;
    const v = s.value, held = s.options[0] || null, at = names.indexOf(v);
    names.forEach((o, k) => { if (k !== at) s.insertBefore(el("option", null, o), k < at ? held : null); });
    s.value = v;
  });
  let fxSig = "";
  const renderFxLists = () => {
    $("#fxCard").hidden = !fxMade();
    const pick = $("#fxPick");
    $("#fxPickRow").hidden = !fxMade() || !fxLists().length;
    if (!fxMade()) return;
    // The Home tab's picker: None, then the playlists, as Home Assistant's
    // Effect playlist select lists them.
    const opts = [["0", "None"]].concat(fxLists().map((l, i) => [String(i + 1), l.n]));
    if (opts.map((o) => o.join("=")).join("\n") !== Array.from(pick.options).map((o) => o.value + "=" + o.text).join("\n")) {
      pick.innerHTML = "";
      opts.forEach(([v, t]) => { const o = el("option", null, t); o.value = v; pick.appendChild(o); });
    }
    if (document.activeElement !== pick) pick.value = String(S.fxlist || 0);
    // Redrawn only when something changed, so a name being typed keeps its place.
    const sig = JSON.stringify(fxLists()) + "|" + (S.fxlist || 0) + "|" + fxOptions("Effect").length + "|" +
      fxOptions("Effect Palette").length + "|" + JSON.stringify(remoteTargets()) + "|" + remotePaired;
    const host = $("#fxListCtls");
    if (sig === fxSig) return;
    if (document.activeElement && host.contains(document.activeElement) &&
        document.activeElement.matches("input, select")) return fxFill(host);
    fxSig = sig;
    host.innerHTML = "";
    const ls = fxLists();
    const effects = fxOptions("Effect"), palettes = fxOptions("Effect Palette");
    ls.forEach((l, i) => {
      // As for a playlist: this one now, and fn(o) with the fields to set in the panel's.
      let named = l.n;
      const cur = () => fxLists()[listAt(fxLists(), i, named)] || l;
      const put = (fn) => postFx((ls) => listEdit(ls, i, named, fn));
      const box = el("div", "plist fxlist");
      const row = el("div", "ctl");
      const name = el("input", "field pname");
      name.value = l.n;
      name.oninput = () => fitBox(name, LIST_NAME_MAX);
      name.setAttribute("aria-label", "Effect playlist name");
      name.onchange = () => {
        const n = cleanName(name.value);
        const emoji = nothingKept(listName(name.value));
        if (!n || n === cur().n) { name.value = cur().n; return emoji && toast(NO_EMOJI); }
        if (fxLists().some((o, k) => k !== i && o.n === n)) { name.value = cur().n; return toast("Another effect playlist has that name"); }
        // "None" is Home Assistant's choice to stop a playlist.
        if (n === "None") { name.value = cur().n; return toast("That name is taken"); }
        // Done typing: let the card redraw under its new name.
        name.blur();
        const was = named;
        postFx((ls) => (ls.some((o) => o.n === n) ? "Another effect playlist has that name" : listEdit(ls, i, was, () => ({ n, was }))))
          .then((ok) => { if (!ok) named = was; });
        named = n;
      };
      row.appendChild(name);
      const btns = remotePaired ? remoteTargets().map((r, b) => (r.v === "fxlist:" + l.n ? b + 1 : 0)).filter(Boolean) : [];
      if (btns.length) row.appendChild(el("small", "pbtn", (btns.length > 1 ? "Buttons " : "Button ") + btns.join(", ")));
      const playing = S.fxlist === i + 1;
      const play = el("button", "btn" + (playing ? "" : " primary"), playing ? "Stop" : "Play");
      play.setAttribute("aria-label", (playing ? "Stop " : "Play ") + l.n);
      play.disabled = !l.fx.length;
      play.onclick = () => {
        const at = listAt(fxLists(), i, named);
        if (at < 0 && !playing) return toast(listGone(named));
        setGD({ fxlist: playing ? 0 : at + 1 });
      };
      row.appendChild(play);
      const ctl = el("span", "favmove");
      const mk = (label, title, fn) => {
        const b = el("button", null, label);
        b.title = title;
        b.setAttribute("aria-label", title + " " + l.n);
        b.onclick = fn;
        ctl.appendChild(b);
      };
      const swap = (j) => {
        leaveField();
        const past = ls[j];
        if (past) postFx((now) => listMove(now, i, named, j, past.n));
      };
      mk("▲", "Move up", () => swap(i - 1));
      mk("▼", "Move down", () => swap(i + 1));
      mk("✕", "Delete", () => {
        if (!confirm("Delete the effect playlist " + cur().n + "?")) return;
        leaveField();
        postFx((ls) => listDrop(ls, i, named));
      });
      row.appendChild(ctl);
      box.appendChild(row);
      if (playing) box.appendChild(el("p", "hint fxplaying", "Playing now"));
      // Its effects: each one's effect, palette, speed, intensity and how
      // long it stays up, in order.
      const list = el("div", "fxentries");
      list.setAttribute("role", "group");
      list.setAttribute("aria-label", "Effects in " + l.n);
      let shown = l.fx;  // the effects as the rows show them, with what was set here since
      l.fx.forEach((e, j) => {
        // fn(fx, at, seen) gives the effects from the panel's own, this one at place at.
        const putFx = (fn) => {
          const seen = shown;
          put((o) => {
            const at = fxAt(o.fx, seen, j);
            return at < 0 ? "That effect isn't in " + named + " anymore" : { fx: fn(o.fx, at, seen) || o.fx };
          });
        };
        const r = el("div", "fxentry");
        const sel = (label, items, value, onSet) => {
          const s = el("select");
          s.setAttribute("aria-label", label + " " + (j + 1) + " in " + l.n);
          // One the panel no longer offers stays listed, so the row says what it holds.
          (items.includes(value) || !value ? items : [value].concat(items)).forEach((o) => s.appendChild(el("option", null, o)));
          s.value = value;
          s.onchange = () => onSet(s.value);
          return s;
        };
        const set = (patch) => {
          putFx((fx, at) => fx.map((x, k) => (k === at ? Object.assign({}, x, patch) : x)));
          shown = shown.map((x, k) => (k === j ? Object.assign({}, x, patch) : x));
        };
        const top = el("div", "fxrow");
        top.appendChild(el("span", "fxnum", String(j + 1)));
        const names = (s, entity) => { s.dataset.names = entity; return s; };
        top.appendChild(names(sel("Effect", effects, e.e, (v) => set({ e: v })), "Effect"));
        top.appendChild(names(sel("Palette", palettes, e.p, (v) => set({ p: v })), "Effect Palette"));
        r.appendChild(top);
        // Speed and intensity are sliders, as on the Home tab; a change saves
        // when the slider is let go.
        const slide = (label, key) => {
          const row = el("div", "fxrow fxslide");
          row.appendChild(el("span", null, label));
          const rng = el("input");
          rng.type = "range";
          rng.min = 0;
          rng.max = 255;
          rng.step = 1;
          rng.value = e[key];
          rng.setAttribute("aria-label", label + " " + (j + 1) + " in " + l.n);
          const val = el("span", "val", String(e[key]));
          val.setAttribute("aria-hidden", "true");
          rng.oninput = () => { val.textContent = rng.value; };
          rng.onchange = () => set({ [key]: Number(rng.value) });
          row.appendChild(rng);
          row.appendChild(val);
          return row;
        };
        r.appendChild(slide("Speed", "s"));
        r.appendChild(slide("Intensity", "i"));
        const bottom = el("div", "fxrow");
        const wait = el("label", "fxval");
        wait.appendChild(el("span", null, "For"));
        const ws = el("select");
        ws.setAttribute("aria-label", "Time " + (j + 1) + " in " + l.n);
        fxWaits().forEach((w) => { const o = el("option", null, waitText(w)); o.value = String(w); ws.appendChild(o); });
        ws.value = String(e.w);
        ws.onchange = () => set({ w: Number(ws.value) });
        wait.appendChild(ws);
        bottom.appendChild(wait);
        const mv = el("span", "favmove");
        const mkFx = (label, title, fn) => {
          const b = el("button", null, label);
          b.title = title;
          b.setAttribute("aria-label", title + " effect " + (j + 1) + " in " + l.n);
          b.onclick = () => { leaveField(); fn(); };
          mv.appendChild(b);
        };
        const swapFx = (k) => {
          if (shown[k]) putFx((fx, at, seen) => moved(fx, at, fxAt(fx, seen, k), k - j));
        };
        mkFx("▲", "Move up", () => swapFx(j - 1));
        mkFx("▼", "Move down", () => swapFx(j + 1));
        mkFx("✕", "Remove", () => putFx((fx, at) => fx.filter((_, k) => k !== at)));
        bottom.appendChild(mv);
        r.appendChild(bottom);
        list.appendChild(r);
      });
      if (!l.fx.length) list.appendChild(el("p", "hint", "No effects yet."));
      box.appendChild(list);
      const acts = el("div", "fxacts");
      // A new effect starts as what the panel shows now, for 15 seconds.
      const add = el("button", "btn", "Add an effect");
      add.setAttribute("aria-label", "Add an effect to " + l.n);
      add.hidden = l.fx.length >= ((S && S.fxmax) || 8) || !effects.length;
      add.onclick = () => {
        leaveField();
        const now = (name, dflt) => { const v = entValue(name); return v === "" ? dflt : v; };
        const e = now("Effect", effects[0]);
        const one = {
          e: effects.includes(e) ? e : effects[0], p: now("Effect Palette", palettes[0] || ""),
          s: Number(now("Effect Speed", 128)), i: Number(now("Effect Intensity", 128)), w: FX_WAIT_NEW,
        };
        put((o) => (o.fx.length >= ((S && S.fxmax) || 8) ? "That's the most effects " + l.n + " holds" : { fx: o.fx.concat([one]) }));
      };
      acts.appendChild(add);
      box.appendChild(acts);
      const shuffle = el("div", "ctl");
      shuffle.appendChild(el("label", null, "Shuffle"));
      const sw = el("button", "sw");
      sw.setAttribute("role", "switch");
      sw.setAttribute("aria-label", "Shuffle " + l.n);
      setOn(sw, !!l.shuffle, "aria-checked");
      sw.onclick = () => { const on = !cur().shuffle; put(() => ({ shuffle: on })); };
      shuffle.appendChild(sw);
      box.appendChild(shuffle);
      host.appendChild(box);
    });
    if (!ls.length) host.appendChild(el("p", "hint", "No effect playlists yet."));
    $("#fxListAdd").hidden = ls.length >= ((S && S.fxlistmax) || 4);
  };
  $("#fxListAdd").onclick = () => postFx((ls, doc) => (ls.length >= (doc.fxlistmax || 4)
    ? "That's the most effect playlists the panel holds" : listNew(ls, "Effects ", { shuffle: false, fx: [] })));
  $("#fxPick").onchange = () => setGD({ fxlist: Number($("#fxPick").value) });

  const listPick = $("#favList");
  // All favorites, the sport rows, the tournament rows offered now in a group
  // of their own, then the owner's playlists, as the panel's Home Assistant
  // select lists them. A sport row's value is "s:" + its sport, a tournament
  // row's "t:" + its key.
  const renderListPick = () => {
    const ls = lists();
    const sp = sportRows();
    const tr = tourneyRows();
    $("#favListRow").hidden = !ls.length && !sp.length && !tr.length;
    if (document.activeElement === listPick) return;
    const opts = [["0", "All favorites", ""]].concat(sp.map((k) => ["s:" + k, "All " + k, ""]),
      tr.map((t) => ["t:" + t.k, t.n, "Tournaments"]), ls.map((l, i) => [String(i + 1), l.n, ""]));
    const groupOf = (o) => (o.parentNode.tagName === "OPTGROUP" ? o.parentNode.label : "");
    if (opts.map((o) => o.join("=")).join("\n") !== Array.from(listPick.options).map((o) => o.value + "=" + o.text + "=" + groupOf(o)).join("\n")) {
      listPick.innerHTML = "";
      let group = null;
      opts.forEach(([v, t, g]) => {
        if (!g) group = null;
        else if (!group || group.label !== g) {
          group = el("optgroup");
          group.label = g;
          listPick.appendChild(group);
        }
        const o = el("option", null, t);
        o.value = v;
        (group || listPick).appendChild(o);
      });
    }
    const tourney = playingTourney();
    listPick.value = tourney ? "t:" + tourney.k : playingSport() ? "s:" + playingSport() : String(S.list || 0);
    Array.from(listPick.options).forEach((o) => { const l = ls[Number(o.value) - 1]; o.style.color = (l && lookColor(l.color)) || ""; });
    const mark = lookMark(tourney || playingSport() ? null : playingList(), "playing");
    mark.id = "favListMark";
    $("#favListMark").replaceWith(mark);
  };
  // Both keys each time, so the one not picked shows as off while the panel
  // answers. A tournament row posts alone: the panel switches to Favorite
  // teams and stops the sport row or playlist for it, and stops it when
  // another row is picked, so those changes are only held.
  listPick.onchange = () => {
    const v = listPick.value;
    if (v.startsWith("t:")) return setGD({ tourney: v.slice(2) }, { mode: 4, list: 0, sport: "none" });
    setGD(v.startsWith("s:") ? { mode: 4, list: 0, sport: v.slice(2) } : { mode: 4, list: v, sport: "none" },
      playingTourney() ? { tourney: "none" } : undefined);
  };
  // The Remote card's four pickers, one per button: its own favorite and the
  // playlists, then a group per sport, every league: its leagues' live
  // games, the sport row (My football teams), its favorites and "Another
  // NFL team", which opens a second list with every team in that league.
  // Then All favorites, Live games, Nothing, and the pages under Showing. A
  // team that isn't a favorite joins the favorites as a button-only team
  // (playlists.h), so 16 saved already leave no room for one. An Effects button keeps an
  // effect of its own (fx:Effect,Palette,speed,intensity): picking Effects
  // saves what Effects is set to now, and Change opens its own controls,
  // which change the button, not what the panel is playing.
  let remoteSig = "";
  // A team's league, from a target or key ("team:nfl:6", "nfl:6").
  const keyLeague = (k) => k.replace(/^team:/, "").split(":")[0];
  // Which league's team list a button shows ("" for none): one picked with
  // Another NFL team, kept while the page is open, or the league of the
  // button's own team when that team is button-only.
  const remotePick = ["", "", "", ""];
  const remoteGroups = () => {
    const real = realFavKeys();
    const rows = sportRows();
    const groups = [["", [["fav", "Its own favorite"]]], ["Your playlists", lists().map((l) => ["list:" + l.n, l.n])]];
    for (const [sp, title] of SPORTS) {
      const lgs = Object.keys(LEAGUES).filter((lg) => sportOf(lg) === sp && TEAMS.some((t) => t[0] === lg));
      if (!lgs.length) continue;
      const opts = lgs.map((lg) => ["league:" + lg, "All " + liveName(lg) + " live games"]);
      const mine = real.filter((k) => lgs.includes(keyLeague(k)));
      if (rows.includes(sp) && mine.length >= 2) opts.push(["sport:" + sp, "My " + sp + " teams"]);
      for (const k of mine) { const t = teamByKey(k); opts.push(["team:" + k, t ? t[3] : k]); }
      for (const lg of lgs) opts.push(["pick:" + lg, "Another " + liveName(lg) + " team..."]);
      groups.push([title, opts]);
    }
    groups.push(["", [["all", "All favorites"], ["live", "Live games"], ["none", "Nothing"]]]);
    if (S.keep) groups.push(["Your own games", [["keep", "Keep score"]]]);
    // Effect playlists, in full so they never read as a team playlist; one
    // with no effects can't play, so it isn't offered.
    groups.push(["Choose what to show", [["scoreboard", "Scoreboard"], ["clock", "Clock"], ["smartboard", "Smart board"], ["fx", "Effects"]]
      .concat(fxLists().filter((l) => l.fx.length).map((l) => ["fxlist:" + l.n, "Effect playlist: " + l.n]))]);
    return groups;
  };
  const setRemoteTeam = (b, key) => {
    const t = teamByKey(key);
    if (favKeys.includes(key)) {
      setGD({ ["remote" + (b + 1)]: "team:" + key });
      return;
    }
    if (favKeys.length >= favMax()) {
      toast("Your favorites are full (" + favMax() + "). Remove one to put another team on a button.");
      remotePick[b] = "";
      remoteSig = "";
      if (document.activeElement) document.activeElement.blur();
      return renderRemote();
    }
    // Said once the panel has it; a failed post has its own toast.
    setGD({ ["remote" + (b + 1)]: "team:" + key }).then((ok) => {
      if (ok) toast("The " + (t ? t[3] : key) + " are on button " + (b + 1) + " only, not in your favorites elsewhere");
    });
  };
  const fxOpen = new Set();  // buttons whose Change controls are open
  const fxParse = (v) => {
    const [e, p, sp, it] = v.slice(3).split(",");
    return { e: e || "", p: p || "Default", sp: Number(sp || 128), it: Number(it || 128) };
  };
  const fxText = (f) => "fx:" + [f.e, f.p, f.sp, f.it].join(",");
  // What the Effects page is set to now, from its own entities.
  const fxNow = () => ({ e: entValue("Effect") || "Matrix", p: entValue("Effect Palette") || "Default",
    sp: Math.round(Number(entValue("Effect Speed") || 128)), it: Math.round(Number(entValue("Effect Intensity") || 128)) });
  const entOptions = (name) => { const e = ents[byName[name]]; return (e && e.option) || []; };
  // sel: the button's picker, whose Effects choice follows each change.
  const renderFxEdit = (host, b, f, sel) => {
    const save = (part) => {
      // From what the button holds now: the controls aren't redrawn while one has focus.
      const v = fxText(Object.assign(fxParse(remoteTargets()[b].v), part));
      const o = sel.querySelector("option[data-fx]");
      if (o) {
        const g = fxParse(v);
        o.value = v;
        o.textContent = "Effects: " + g.e + ", " + g.p;
        sel.value = v;
      }
      setGD({ ["remote" + (b + 1)]: v });
    };
    const pick = (label, name, key) => {
      const row = el("div", "ctl");
      row.appendChild(el("label", null, label));
      const sel = el("select");
      sel.setAttribute("aria-label", "Button " + (b + 1) + " " + label.toLowerCase());
      const opts = entOptions(name);
      for (const o of opts.includes(f[key]) ? opts : [f[key], ...opts]) {
        const x = el("option", null, o);
        x.value = o;
        sel.appendChild(x);
      }
      sel.value = f[key];
      sel.onchange = () => save({ [key]: sel.value });
      row.appendChild(sel);
      host.appendChild(row);
    };
    const slide = (label, key) => {
      const row = el("div", "ctl");
      row.appendChild(el("label", null, label));
      const r = el("input");
      r.type = "range";
      r.min = 0;
      r.max = 255;
      r.step = 1;
      r.value = f[key];
      r.setAttribute("aria-label", "Button " + (b + 1) + " " + label.toLowerCase());
      const val = el("span", "val", String(f[key]));
      val.setAttribute("aria-hidden", "true");
      r.oninput = () => { val.textContent = r.value; };
      r.onchange = () => save({ [key]: Number(r.value) });
      row.appendChild(r);
      row.appendChild(val);
      host.appendChild(row);
    };
    pick("Effect", "Effect", "e");
    pick("Palette", "Effect Palette", "p");
    slide("Speed", "sp");
    slide("Intensity", "it");
  };
  // force: redraw even with focus in the card (its own Change link).
  const renderRemote = (force) => {
    const host = $("#remoteBtns");
    const targets = remoteTargets();
    const groups = remoteGroups();
    const sig = JSON.stringify([groups, targets, favSlots, btnKeys, remotePick, S.held || 0, [...fxOpen],
      entOptions("Effect").length, entOptions("Effect Palette").length]);
    if (!force && (sig === remoteSig || (document.activeElement && host.contains(document.activeElement)))) return;
    remoteSig = sig;
    host.innerHTML = "";
    targets.forEach((r, b) => {
      const isFx = r.v.startsWith("fx:");
      const f = isFx ? fxParse(r.v) : null;
      const row = el("div", "ctl rbtn");
      const label = el("label", null, "Button " + (b + 1));
      // A button-only team's place counts as empty for its own favorite.
      const ownKey = favSlots[b] && !btnKeys.includes(favSlots[b]) ? favSlots[b] : "";
      const t = teamByKey(ownKey);
      const own = "Favorite " + (b + 1) + (t ? ": " + t[3] : ownKey ? "" : " (empty)");
      const solo = r.v.startsWith("team:") && btnKeys.includes(r.v.slice(5));
      const inUse = S.held === b + 1 ? " In use now." : "";
      const note = r.gone ? (r.v.startsWith("list:") ? "That playlist is gone" : r.v.startsWith("sport:") ? "No favorites in that sport now"
        : r.v.startsWith("fxlist:") ? "That effect playlist is gone or has no effects"
        : isFx ? "This panel doesn't have that effect" : "That team left your favorites")
        + ", so it is " + own.toLowerCase() + " for now." : r.v === "fav" ? own + "."
          : solo ? "Button only: not in All favorites, playlists or take over." + inUse
            : r.v === "keep" ? "Starts a new game of the last kind you played. Until it ends, 1 and 2 add a point, 3 and 4 take one back, NIGHT ends the round or runs the clock, and OFF twice ends it."
            : r.v.startsWith("league:") ? "Leaves your own Live games leagues as they are." + inUse : "";
      if (note) label.appendChild(el("small", null, note));
      row.appendChild(label);
      // A button-only team shows as Another NFL team with the team picked in
      // the second list; a favorite shows in its sport.
      const pickLg = remotePick[b] || (solo ? keyLeague(r.v) : "");
      const shown = pickLg ? "pick:" + pickLg : r.v;
      const sel = el("select");
      sel.setAttribute("aria-label", "Remote button " + (b + 1));
      let found = false;
      for (const [g, opts] of groups) {
        if (!opts.length) continue;
        const into = g ? el("optgroup") : sel;
        if (g) { into.label = g; sel.appendChild(into); }
        for (const [v0, text] of opts) {
          // The Effects choice stands for this button's own effect.
          const v = v0 === "fx" && isFx ? r.v : v0;
          const o = el("option", null, v0 === "fx" && isFx ? "Effects: " + f.e + ", " + f.p : text);
          o.value = v;
          if (v0 === "fx") o.dataset.fx = "";
          found = found || v === shown;
          into.appendChild(o);
        }
      }
      if (!found) {
        // Set to something that is gone: shown as it is, so it comes back when its target does.
        const o = el("option", null, r.v.replace(/^team:/, "").replace(/^list:/, "Playlist ").replace(/^fxlist:/, "Effect playlist: ")
          .replace(/^sport:/, "") + " (gone)");
        o.value = r.v;
        sel.appendChild(o);
      }
      sel.value = shown;
      sel.onchange = () => {
        if (sel.value.startsWith("pick:")) {
          // Opens the league's team list; nothing changes until a team is picked.
          remotePick[b] = sel.value.slice(5);
          remoteSig = "";
          sel.blur();  // a redraw waits while focus is in the card
          renderRemote();
          const next = $("#rteam" + b);
          if (next) next.focus();
          return;
        }
        remotePick[b] = "";
        if (sel.value === "fx") {
          fxOpen.delete(b);
          setGD({ ["remote" + (b + 1)]: fxText(fxNow()) });
        } else {
          setGD({ ["remote" + (b + 1)]: sel.value });
        }
      };
      const pickers = el("span", "rpick");
      pickers.appendChild(sel);
      if (pickLg) {
        const team = el("select", "rteam");
        team.id = "rteam" + b;
        team.setAttribute("aria-label", "Remote button " + (b + 1) + " team");
        const first = el("option", null, "Pick a team");
        first.value = "";
        team.appendChild(first);
        for (const tm of TEAMS.filter((x) => x[0] === pickLg).slice().sort((x, y) => x[3].localeCompare(y[3]))) {
          const o = el("option", null, tm[3]);
          o.value = keyOf(tm);
          team.appendChild(o);
        }
        team.value = r.v.startsWith("team:") && keyLeague(r.v) === pickLg ? r.v.slice(5) : "";
        // The league's list stays open with the pick, also while the panel answers.
        team.onchange = () => {
          if (!team.value) return;
          team.blur();  // so the card redraws with the panel's answer
          setRemoteTeam(b, team.value);
        };
        pickers.appendChild(team);
      }
      row.appendChild(pickers);
      host.appendChild(row);
      if (!isFx) return;
      const more = el("div", "rfx");
      const change = el("button", "linkbtn", fxOpen.has(b) ? "Done" : "Change");
      change.type = "button";
      change.dataset.b = b;
      change.setAttribute("aria-expanded", fxOpen.has(b) ? "true" : "false");
      change.onclick = () => {
        if (fxOpen.has(b)) fxOpen.delete(b); else fxOpen.add(b);
        renderRemote(true);
        const again = host.querySelector('.rfx .linkbtn[data-b="' + b + '"]');
        if (again) again.focus();
      };
      more.appendChild(change);
      host.appendChild(more);
      if (fxOpen.has(b)) {
        const edit = el("div", "rfxedit");
        edit.appendChild(el("p", "hint", "Button " + (b + 1) + "'s own effect. Changing it here doesn't change what the panel is playing."));
        renderFxEdit(edit, b, f, sel);
        host.appendChild(edit);
      }
    });
  };
  const renderSettings = () => {
    if (!S) return;
    $("#favAdd").disabled = $("#listAdd").disabled = !settingsRead();
    document.querySelectorAll(".sw[data-set]").forEach((sw) => setOn(sw, !!S[sw.dataset.set], "aria-checked"));
    favSlots = (S.favs || []).map(refKey);
    btnKeys = (S.favs || []).filter((f) => f && f.id && f.btn).map(refKey);
    const keys = favSlots.filter(Boolean);
    // Redrawn when the list changes, or the remote's marks on it do.
    const favSig = favSlots.join(",") + "|" + btnKeys.join(",") + "|" + JSON.stringify(remoteTargets()) + "|" +
      (S.favs || []).map((f) => (f && f.name) || "").join(",");
    if (favSig !== lastFavSig) {
      lastFavSig = favSig;
      favKeys = keys;
      renderFavs();
      if ($("#modal").classList.contains("open")) markPicked();
    } else {
      $("#favAdd").hidden = favKeys.length >= favMax();
    }
    // Redrawn only when something changed, so a name being typed keeps its place.
    const sig = favSlots.join(",") + "|" + JSON.stringify(lists()) + "|" + JSON.stringify(remoteTargets()) + "|" + remotePaired;
    if (sig !== listSig && !(document.activeElement && $("#listCtls").contains(document.activeElement) &&
        document.activeElement.matches("input, select"))) {
      listSig = sig;
      renderLists();
    }
    renderRemote();
    // A situation switch for each sport the panel follows (favorites, Live
    // games leagues picked by hand), all of them before anything is
    // picked. The automatic Live list is no help here: it never comes back
    // empty (every league on a new panel). Hockey and basketball have no situation
    // line, so no switch of their own; a switch for several sports lists them.
    const sports = new Set((S.favs || []).filter((t) => t && t.id).map((t) => t.l)
      .concat(S.live_auto ? [] : S.live || []).map((lg) => lgInfo(lg).path.split("/")[0]));
    document.querySelectorAll("#tickerCtls .ctl[data-sport], #vizCtls .ctl[data-sport]").forEach((row) => {
      row.hidden = sports.size > 0 && !row.dataset.sport.split(" ").some((sp) => sports.has(sp));
    });
    // Hockey, baseball or soccer alone: nothing here to turn off.
    $("#vizCard").hidden = [...document.querySelectorAll("#vizCtls .ctl")].every((row) => row.hidden);
    // Firmware from before the countdown card leaves these out.
    $("#cdCard").hidden = $("#cdOwnCard").hidden = S.countdown === undefined;
    // The Between games list; firmware from before it has a switch per card.
    $("#cardsOld").hidden = !!S.cards;
    $("#wxOnRow").hidden = !!S.cards;  // the list's Weather row is the same switch
    renderCards();
    $("#glRow").hidden = S.gameleaders === undefined;  // firmware from before the card
    $("#top25Row").hidden = S.top25 === undefined;
    $("#newsRow").hidden = S.news === undefined;  // and before the news card
    fillBox(cdName, S.cdname || "");
    if (document.activeElement !== cdDate) cdDate.value = S.cddate || "";
    $("#cdClear").hidden = !S.cdname && !S.cddate;
    renderWeather();
    renderFlights();
    renderF1();
    renderUfc();
    renderGolfPage();
    renderPageSetup();
    // Firmware that can't install updates (older, or the demo build) leaves it out.
    $("#autoupdRow").hidden = S.autoupd === undefined;
    // Older firmware and the demo build have no beta to follow.
    $("#betaRow").hidden = S.beta === undefined;
    betaNews();
    // The rollback line and the important mark in the firmware box read this
    // document, which can land after the update entity does.
    if (((S.update_failed || "") !== fwFailed || !!S.update_important !== fwImportant ||
        (S.update_check === "failed") !== fwUnreached || unverified("updates") !== fwUnverified || (S.version || "") !== fwStateVer) && ents[byName["Firmware"]])
      renderUpdate(ents[byName["Firmware"]]);
    renderTrust();
    // An older Waveshare panel couldn't make room for the picture library:
    // "restart" tries again, or only the next "update" does.
    $("#noStore").hidden = !S.storage_move;
    $("#noStoreText").textContent = "The panel works as before, without a Pictures tab. " + (S.storage_move === "restart"
      ? "Tap Reboot under Restart or reset on the Device tab, or unplug the panel and plug it back in. It tries again about a minute later."
      : "It tries again after its next update.");
    $("#ticker").textContent = S.status || "";
    $("#play").textContent = game && game.lp && !playSaid(game, S.status) ? "Last play: " + game.lp : "";
    renderMsg();
    renderKeep();
    renderPics();
    renderEvents();
  };

  // Whether the panel's line already has the play, as it does with Last play on: whole, or cut
  // short with "...". Basketball's and hockey's lines tidy ESPN's words first, and basketball
  // writes "Team rebound" as "BOS rebound" (basketball_tidy_play in sport_basketball.cpp).
  const playSaid = (g, line) => {
    const tidy = (s) => s.trim().replace(/\s+/g, " ").replace(/^, /, "").replace(/([^.]\.)\.$/, "$1");
    const play = tidy(g.lp);
    const says = [play];
    if (g.sport === 2 && /^team /i.test(play)) says.push(g.ta + play.slice(4), g.oa + play.slice(4));
    return (line || "").split(" | ").map(tidy).some((part) => says.some((p) => part === p ||
      (part.endsWith("...") && part !== "..." && p.startsWith(part.slice(0, -3)))));
  };

  // ---- night schedule (components/gameday/night.h) ---------------------------
  // Times come as "23:00". 12-hour for people: "11 PM", "7:30 AM", and with
  // full set the minutes always show, "7:00 AM".
  const clock12 = (hhmm, full) => {
    const [h, m] = String(hhmm || "0:0").split(":").map(Number);
    const mm = String(m || 0).padStart(2, "0");
    return ((h % 12) || 12) + (full || m ? ":" + mm : "") + (h < 12 ? " AM" : " PM");
  };
  const nightStart = $("#nightStart");
  const nightEnd = $("#nightEnd");
  const nightLevel = $("#nightLevel");
  const nightTime = (input, key, other) => {
    input.onchange = () => {
      if (!input.value) { input.value = S[key]; return; }
      if (input.value === S[key]) return;
      if (input.value === other.value) {
        toast("The night has to end at a different time than it starts");
        input.value = S[key];
        return;
      }
      setGD({ [key]: input.value });
    };
  };
  nightTime(nightStart, "nightstart", nightEnd);
  nightTime(nightEnd, "nightend", nightStart);
  nightLevel.oninput = () => ($("#nightLevelVal").textContent = nightLevel.value);
  nightLevel.onchange = () => setGD({ nightlevel: nightLevel.value });
  [["Stay on", { night: 0 }], ["Dim", { night: 1, nightscreen: 1 }], ["Go dark", { night: 1, nightscreen: 0 }]].forEach(([name, set]) => {
    const b = el("button", null, name);
    b.type = "button";
    b.onclick = () => setGD(set);
    $("#nightPick").appendChild(b);
  });
  const renderNight = () => {
    if (!S) return;
    // Older firmware has no night schedule.
    $("#nightCtls").hidden = S.night === undefined;
    $("#nightbar").hidden = !S.night_now || S.night_now === "off";
    if (S.night === undefined) return;
    $("#nightSet").hidden = !S.night;
    if (document.activeElement !== nightStart) nightStart.value = S.nightstart;
    if (document.activeElement !== nightEnd) nightEnd.value = S.nightend;
    if (document.activeElement !== nightLevel) {
      nightLevel.value = S.nightlevel;
      $("#nightLevelVal").textContent = S.nightlevel;
    }
    $("#nightLevelRow").hidden = !S.nightscreen;
    const pick = !S.night ? 0 : S.nightscreen ? 1 : 2;
    [...$("#nightPick").children].forEach((b, i) => setOn(b, i === pick, "aria-pressed"));
    $("#nightHint").textContent = ["", "A live game, or a race, round or bout you follow, brings it back to full brightness.", "The screen stays dark, even during a live game."][pick];
    // A dark or dim panel that doesn't look broken
    const until = clock12(S.nightend, true);
    const skipped = S.night_now === "skipped";
    $("#nightName").textContent = S.night_now === "game" ? "Night mode paused"
      : skipped ? "Night mode off until " + clock12(S.nightstart, true) : "Night mode until " + until;
    $("#nightText").textContent = S.night_now === "dim" ? "The panel is dimmed for the night. A live game of your team or a favorite, or a race, round or bout you follow, brings it back to normal brightness."
        : skipped ? "The panel is at normal brightness for the rest of tonight. Night mode starts again at " + clock12(S.nightstart, true) + "."
          : "Your live game, race, round or bout keeps the panel at normal brightness. Night mode comes back when it ends, until " + until + ".";
    const btn = $("#nightBtn");
    btn.hidden = S.night_now === "game" || S.night_now === "off";
    btn.textContent = skipped ? "Back to night mode" : "Turn on for tonight";
    // Why Panel on is off
    $("#nightOff").hidden = S.night_now !== "off";
    $("#nightOffText").textContent = "Screen off for the night, until " + until + ". It stays off during a live game too.";
  };
  $("#nightBtn").onclick = $("#nightOn").onclick = async () => {
    await doAction(S.night_now === "skipped" ? "night_resume" : "night_skip");
    scheduleState(300);
  };
  // The schedule has the panel dim or dark: Power on from here skips the
  // rest of the night, as the remote's ON does.
  const nightHolding = () => !!S && (S.night_now === "dim" || S.night_now === "off");

  // ---- message: the banner and the message card ---------------------------------
  // How often is saved with the text, so it waits for Save as the text does.
  setBox($("#msgEvery"), $("#msgEvery").value);
  // ---- Keep score (/gameday/keep, components/gameday/keep_score.h) -------
  // The panel as the scoreboard for people's own games. Home has a small card;
  // the scorekeeper itself (#keeper) covers the page, so nothing but the game
  // is on the phone while somebody plays. Only the middle of it changes from
  // game to game: a side to tap, or in cornhole and horseshoes the board (or
  // the pit) to tap where each bag landed.
  // Every tap is one POST, and its answer is the whole game as it is now, so
  // two phones and the remote never disagree for longer than a read. Read once
  // a second while a game is on and this page is in front.
  // [key, name, what it is, to, by, minutes, ends to pick from, points a tap can
  // add]; the panel's own list is kKeepGames.
  const KEEP_GAMES = [
    ["cornhole", "Cornhole", "Rounds, 4 bags each", 21, 1, 0, [11, 15, 21], []],
    ["pingpong", "Ping-pong", "Win by 2", 11, 2, 0, [11, 21], [1]],
    ["pickleball", "Pickleball", "Win by 2", 11, 2, 0, [11, 15, 21], [1]],
    ["hoops", "Basketball", "1, 2 or 3 at a time", 21, 1, 0, [11, 15, 21], [1, 2, 3]],
    ["volleyball", "Volleyball", "Win by 2", 25, 2, 0, [15, 21, 25], [1]],
    ["horseshoes", "Horseshoes", "Rounds, 2 shoes each", 21, 1, 0, [11, 15, 21], []],
    ["timed", "Timed game", "Most points when time's up", 0, 1, 10, [], [1, 2, 3, 6]],
    ["score", "Anything else", "Two sides, any points", 0, 1, 0, [0, 10, 21], [1, 2, 3, 6]]
  ];
  // A round's two places for a bag: [what it's called, where, where for a screen reader]
  const KEEP_LANDS = {
    cornhole: { thing: "bag", hole: ["3 points each", "in the hole"], on: ["1 point each", "on the board"] },
    horseshoes: { thing: "shoe", hole: ["Ringer: 3 points", "around the stake"], on: ["Closest: 1 point", "closest to the stake"] }
  };
  const KEEP_RGB = ["E8303A", "2F7BFF", "20C060", "FFC020", "FF7A00", "A050F0", "FF60B0", "F0F0F0"];
  const KEEP_RGB_NAMES = ["Red", "Blue", "Green", "Gold", "Orange", "Purple", "Pink", "White"];
  // What Undo says it did, by the panel's word for what it takes back.
  const KEEP_UNDID = { point: "Took that back", bag: "Took that back", fix: "The round is as it was", new: "The score is back", swap: "Switched back" };
  let K = null;        // the panel's game, as its last answer had it
  let keepAt = 0;      // when that came, for the clock between reads
  let keepChain = Promise.resolve();
  let keepTimer = 0;
  let keepAsked = false;  // renderKeep's read is out
  let keepTaps = 0;       // answers to taps so far
  let keepScreen = "";    // the scorekeeper's screen: pick, setup or play; "" while it is closed
  let keepSheet = "";     // the sheet over it: options, names, side0, side1, share, over or stop
  let keepSet = null;     // the game being set up
  let keepFix = null;     // the round being put right: { at, hole: [], on: [] }
  let keepDown = false;   // a finger is down: nothing is drawn again under it
  let keepLate = false;   // and something should be
  let keepSig = "";
  const esc = (s) => String(s).replace(/[&<>"']/g, (c) => "&#" + c.charCodeAt(0) + ";");
  const keepGame = (key) => KEEP_GAMES.find((g) => g[0] === key) || KEEP_GAMES[KEEP_GAMES.length - 1];
  const keepCalled = (k) => (k.game === "score" && k.title) || keepGame(k.game)[1];
  const keepPlayed = () => K.over || K.round > 1 || K.sides.some((x) => x.score || x.round);
  const keepTake = (k, own) => {
    const was = K;
    K = k;
    keepAt = Date.now();
    if (S.keep) S.keep.on = K.on;
    if (D && D.keep) D.keep.on = K.on;
    // Stopped, here or on another phone, or by itself: back to the page.
    if (was && was.on && !K.on && keepScreen === "play") {
      keepClose();
      toast("The panel is back to what it was showing");
    }
    // Somebody else's game started while this phone was picking one.
    if (!own && K.on && (keepScreen === "pick" || keepScreen === "setup")) {
      keepSet = null;
      keepGo("play");
      keepNext();
      toast("A game just started, so this phone joined it");
      return;
    }
    drawKeep();
  };
  // Taps go out one after another, so three quick ones are three points. What
  // to send can be a function, for one that depends on the answer before it.
  const keepPost = (params) => {
    keepChain = keepChain.then(async () => {
      let why;
      try {
        const r = await fetchIn("/gameday/keep", { method: "POST", headers: { "Content-Type": "application/x-www-form-urlencoded" }, body: qs(typeof params === "function" ? params() : params) },
          async (a) => ({ ok: a.ok, status: a.status, body: await jsonOf(a) }));
        if (r.ok) { keepTaps++; keepTake(r.body, true); return true; }
        why = r.body.error || "The panel didn't take that (HTTP " + r.status + ")";
      } catch (e) {
        why = "Device did not respond (" + whyNot(e) + ")";
      }
      toast(why);
      // It may have landed: show what the panel has.
      keepRead();
      return false;
    });
    return keepChain;
  };
  const keepRead = async () => {
    const left = keepChain, taps = keepTaps;
    try {
      const k = await fetchIn("/gameday/keep", { cache: "no-store" }, (a) => (a.ok ? a.json() : null));
      if (k && left === keepChain && taps === keepTaps) keepTake(k);  // a tap since is newer than this
    } catch (e) { /* the next one, or the board says the panel has gone */ }
  };
  const keepNext = () => {
    clearTimeout(keepTimer);
    keepTimer = 0;
    if (!K || !K.on || document.hidden || (curPane !== "board" && !keepScreen) || stopped) return;
    keepTimer = setTimeout(async () => { await keepRead(); keepNext(); }, 1000);
  };
  paneOpens.board = () => { if (K && K.on) keepRead().then(keepNext); };
  document.addEventListener("visibilitychange", () => { if (!document.hidden && K && K.on) keepRead().then(keepNext); });
  const renderKeep = () => {
    // Older firmware has no Keep score.
    $("#keepOpen").hidden = !S.keep;
    if (!S.keep) { if (keepScreen) keepClose(); return; }
    // The scorekeeper's own address, from another phone or a reload.
    if (askedKeep) { askedKeep = false; keepOpen(); }
    // Read only while a game is on, or once somebody opens the scorekeeper: a
    // panel answers one request at a time, and Home has enough to ask for.
    if ((K !== null && K.on) !== S.keep.on) {
      if (keepAsked) return;
      keepAsked = true;
      keepRead().then(() => { keepAsked = false; keepNext(); });
    } else if (!keepTimer) {
      keepNext();
    }
  };
  const keepInk = (rgb) => {
    const n = parseInt(rgb, 16);
    return (((n >> 16) & 255) * 299 + ((n >> 8) & 255) * 587 + (n & 255) * 114) / 1000 > 140 ? "#000" : "#fff";
  };
  const keepTint = (side) => `--c:#${side.rgb};--k:${keepInk(side.rgb)}`;
  const keepClock = () => {
    const ran = K.running ? Math.floor((Date.now() - keepAt) / 1000) : 0;
    const t = Math.max(0, K.mins > 0 ? K.clock - ran : K.clock + ran);
    return Math.floor(t / 60) + ":" + String(t % 60).padStart(2, "0");
  };
  setInterval(() => {
    const t = $("#kTime");
    if (t && K && K.running && t.textContent !== keepClock()) t.textContent = keepClock();
  }, 250);

  // ---- its screens. Each is drawn whole, from K (the panel's game) or
  // keepSet; data-a on a button names what keepDo does with a tap on it.
  const KEEP_PEN = '<svg class="kpen" viewBox="0 0 24 24" aria-hidden="true"><path d="M4 20l1-5L16 4l4 4L9 19z"/><path d="M13.5 6.5l4 4"/></svg>';
  const KEEP_BACK = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M15 5l-7 7 7 7"/></svg>';
  const keepNet = (n, names) => (n === 0 ? "Nobody scores" : names[n > 0 ? 0 : 1] + " gets " + Math.abs(n));
  // The round on the screen: the one being played, or the one being put right.
  const keepNow = () => keepFix || { hole: K.sides.map((x) => x.hole), on: K.sides.map((x) => x.round - 3 * x.hole) };
  const keepSum = (now, i) => 3 * now.hole[i] + now.on[i];
  const keepBag = (i) => `<svg viewBox="0 0 40 40" aria-hidden="true"><rect x="4" y="4" width="31" height="31" rx="7" fill="#${K.sides[i].rgb}" stroke="rgba(0,0,0,.5)" stroke-width="1.5"/><rect x="8" y="8" width="23" height="23" rx="4" fill="none" stroke="${keepInk(K.sides[i].rgb)}" stroke-opacity=".55" stroke-width="1.5" stroke-dasharray="3 2.5"/></svg>`;
  const keepShoe = (i) => `<svg viewBox="0 0 40 40" aria-hidden="true"><path d="M10 34C2 20 8 6 20 6s18 14 10 28" fill="none" stroke="rgba(0,0,0,.55)" stroke-width="10" stroke-linecap="round"/><path d="M10 34C2 20 8 6 20 6s18 14 10 28" fill="none" stroke="#${K.sides[i].rgb}" stroke-width="7" stroke-linecap="round"/></svg>`;
  const KEEP_SPOTS = [[13, 49, -14], [60, 51, 9], [36, 59, 24], [66, 67, -7], [10, 66, 12]];
  // Where a side's bags landed: tap the hole or the board to add one, a bag to
  // take it off.
  const keepBoard = (i) => {
    const now = keepNow(), side = K.sides[i], shoes = K.game === "horseshoes", lands = KEEP_LANDS[K.game];
    const name = esc(side.name), holes = now.hole[i], left = K.bags - holes - now.on[i], sum = keepSum(now, i);
    const back = shoes
      ? `<rect x="4" y="6" width="152" height="224" rx="12" fill="#${side.rgb}"/><rect x="11" y="13" width="138" height="210" rx="8" fill="#c9a36a"/><circle cx="80" cy="54" r="36" fill="none" stroke="#8a6233" stroke-width="2" stroke-dasharray="5 4"/><rect x="75" y="24" width="10" height="42" rx="4" fill="#59616e"/>`
      : `<path d="M10 6h140l8 224H2z" fill="#${side.rgb}"/><path d="M18 14h124l7 208H11z" fill="#d9ab6c"/><path d="M59 14L57 222M101 14L103 222" stroke="#c09356" stroke-width="1.5"/><circle cx="80" cy="54" r="33" fill="#8a6233"/><circle cx="80" cy="54" r="30" fill="#15100a"/>`;
    let h = `<div class="kbwrap"><div class="kboard"><svg viewBox="0 0 160 236" aria-hidden="true">${back}<g text-anchor="middle" font-weight="700" fill="#3b2509" font-size="15"><text x="80" y="107">${lands.hole[0]}</text><text x="80" y="215">${lands.on[0]}</text></g></svg>`
      + `<button class="kface" data-a="bag" data-side="${i}" data-hole="0" aria-label="${name}, a ${lands.thing} ${lands.on[1]}, 1 point"></button>`
      + `<button class="khole" data-a="bag" data-side="${i}" data-hole="1" aria-label="${name}, a ${lands.thing} ${lands.hole[1]}, 3 points">${holes ? `<b style="${keepTint(side)}">\u00d7${holes}</b>` : ""}</button>`;
    for (let k = 0; k < Math.min(now.on[i], KEEP_SPOTS.length); k++) {
      const [x, y, turn] = KEEP_SPOTS[k];
      h += `<button class="kbag" style="left:${x}%;top:${y}%;transform:rotate(${turn}deg)" data-a="unbag" data-side="${i}" data-hole="0" data-k="${k}" aria-label="Take back one of ${name}'s ${lands.thing}s ${lands.on[1]}">${shoes ? keepShoe(i) : keepBag(i)}</button>`;
    }
    if (holes) h += `<button class="kless" data-a="unbag" data-side="${i}" data-hole="1" aria-label="Take back one of ${name}'s ${lands.thing}s ${lands.hole[1]}"><i>\u2212</i></button>`;
    return h + `</div><div class="ksum">${left === K.bags ? K.bags + " " + lands.thing + "s to throw" : sum + (sum === 1 ? " point" : " points") + (left > 0 ? ", " + left + " left" : "")}</div></div>`;
  };
  const keepName = (i) => `<button class="kname" data-a="sheet" data-to="side${i}" aria-label="Change ${esc(K.sides[i].name)}'s name or color"><span>${esc(K.sides[i].name)}</span>${KEEP_PEN}</button>`;
  const keepWins = (side) => (side.wins ? side.wins + (side.wins === 1 ? " game won" : " games won") : "");
  const keepPlayer = (i, x) => `<div class="kwho" style="${keepTint(x)}"><label for="kn${i}">${i ? "Right" : "Left"} side's name</label><input id="kn${i}" class="field" maxlength="10" autocomplete="off" value="${esc(x.name)}">`
    + `<div class="kdots" role="group" aria-label="${i ? "Right" : "Left"} side's color">${KEEP_RGB.map((c, k) => `<button data-a="rgb" data-side="${i}" data-c="${c}" aria-pressed="${c === x.rgb}" aria-label="${KEEP_RGB_NAMES[k]}" style="background:#${c}"></button>`).join("")}</div></div>`;
  const keepSeg = (list, what, at, text) => `<div class="kseg">${list.map((n) => `<button data-a="${what}" data-n="${n}" aria-pressed="${n === at}">${text(n)}</button>`).join("")}</div>`;
  const keepPic = (key) => `<svg viewBox="0 0 160 74" aria-hidden="true">${({
    cornhole: '<path d="M54 8h40l12 62H42z" fill="#d9ab6c" stroke="#E8303A" stroke-width="4"/><circle cx="74" cy="24" r="9" fill="#15100a"/><rect x="106" y="12" width="18" height="18" rx="4" fill="#2F7BFF" transform="rotate(20 115 21)"/><rect x="64" y="46" width="16" height="16" rx="4" fill="#E8303A" transform="rotate(-12 72 54)"/>',
    pingpong: '<circle cx="70" cy="30" r="24" fill="#E8303A"/><path d="M82 48l16 20" stroke="#c98d4b" stroke-width="10" stroke-linecap="round"/><circle cx="118" cy="22" r="8" fill="#ffd9a0"/>',
    pickleball: '<rect x="46" y="4" width="40" height="46" rx="14" fill="#2F7BFF"/><path d="M66 50v18" stroke="#77839a" stroke-width="10" stroke-linecap="round"/><circle cx="112" cy="32" r="15" fill="#c6e03a"/><g fill="#7f9414"><circle cx="107" cy="27" r="2.5"/><circle cx="117" cy="28" r="2.5"/><circle cx="112" cy="37" r="2.5"/></g>',
    hoops: '<rect x="50" y="4" width="60" height="36" rx="3" fill="none" stroke="#9aa5b6" stroke-width="4"/><path d="M64 38h32l-6 26H70z" fill="none" stroke="#9aa5b6" stroke-width="2.5"/><path d="M62 38h36" stroke="#FF7A00" stroke-width="5" stroke-linecap="round"/><circle cx="124" cy="44" r="14" fill="#FF7A00"/>',
    volleyball: '<path d="M20 26h70M20 38h70M20 50h70M32 20v36M48 20v36M64 20v36M80 20v36" stroke="#77839a" stroke-width="2"/><path d="M20 12v60M90 12v60" stroke="#9aa5b6" stroke-width="4"/><circle cx="120" cy="30" r="20" fill="#FFC020"/><path d="M104 20c10 4 22 4 32-1M112 48c0-12 4-26 14-37" stroke="#8a6200" stroke-width="2" fill="none"/>',
    horseshoes: '<path d="M46 66C32 40 44 10 66 10s34 30 20 56" fill="none" stroke="#2F7BFF" stroke-width="12" stroke-linecap="round"/><rect x="112" y="8" width="9" height="60" rx="3" fill="#9aa5b6"/>',
    timed: '<circle cx="80" cy="40" r="28" fill="none" stroke="#9aa5b6" stroke-width="6"/><path d="M80 40V22M80 40l12 8" stroke="#FFC020" stroke-width="5" stroke-linecap="round"/><path d="M72 6h16" stroke="#9aa5b6" stroke-width="6" stroke-linecap="round"/>',
    score: '<rect x="26" y="8" width="108" height="56" rx="8" fill="#000" stroke="#77839a" stroke-width="3"/><path d="M80 10v52" stroke="#2a3341" stroke-width="2"/><text x="53" y="50" text-anchor="middle" font-size="38" font-weight="800" fill="#ff5a62">7</text><text x="107" y="50" text-anchor="middle" font-size="38" font-weight="800" fill="#6aa3ff">4</text>'
  })[key]}</svg>`;
  const keepBar = (title, right) => `<div class="kbar"><button class="kback" data-a="back" aria-label="Back">${KEEP_BACK}</button><b id="kTitle" tabindex="-1">${esc(title)}</b>${right || "<span></span>"}</div>`;
  const KEEP_SCREENS = {
    pick: () => {
      const last = keepGame(K.game), named = K.sides[0].name !== "Home" || K.sides[1].name !== "Away";
      return keepBar("Keep score") + `<h2>What are you playing?</h2>`
        + (named ? `<button class="btn primary kagain" data-a="again">${esc(keepCalled(K))} again<small>${esc(K.sides[0].name)} and ${esc(K.sides[1].name)}${K.to ? ", first to " + K.to : ""}</small></button>` : "")
        + `<div class="ktiles">${KEEP_GAMES.map((g) => `<button class="ktile${named && g === last ? " last" : ""}" data-a="game" data-game="${g[0]}">${keepPic(g[0])}<b>${g[0] === "score" && K.title ? esc(K.title) : g[1]}</b><small>${g[0] === "score" && K.title ? "Your own game" : g[2]}</small></button>`).join("")}</div>`;
    },
    setup: () => {
      const s = keepSet, g = keepGame(s.game);
      return keepBar(s.game === "score" && s.title ? s.title : g[1])
        + (s.game === "score" ? `<div class="kwho"><label for="kt">What's the game called?</label><input id="kt" class="field" maxlength="12" autocomplete="off" placeholder="Darts, Bags, Spades" value="${esc(s.title)}"></div>` : "")
        + `<h2>Who's playing?</h2>` + s.sides.map((x, i) => keepPlayer(i, x)).join("")
        + (s.game === "timed" ? `<h3>How long?</h3>` + keepSeg([5, 10, 15, 20], "mins", s.mins, (n) => n + " min")
          : `<h3>First to</h3>` + keepSeg(g[6], "to", s.to, (n) => n || "No end"))
        + `<button class="linkbtn krules" data-a="rules" aria-expanded="${!!s.rules}">Play it another way</button>`
        + (s.rules ? `<div class="kmore"><label for="kTo">First to, 0 for no end</label><input type="number" id="kTo" class="num" min="0" max="99" inputmode="numeric" value="${s.to}">`
          + `<label id="kByL">Win by 2</label><button class="sw${s.by === 2 ? " on" : ""}" id="kBy" data-a="by" role="switch" aria-checked="${s.by === 2}" aria-labelledby="kByL"></button>`
          + `<label for="kMins">Clock in minutes, 0 for none</label><input type="number" id="kMins" class="num" min="0" max="99" inputmode="numeric" value="${s.mins}"></div>` : "")
        + `<div class="kfoot"><button class="btn primary kgo" data-a="start">Start the game</button></div>`;
    },
    play: () => {
      if (K.over) return KEEP_SCREENS.win();
      const g = keepGame(K.game), names = K.sides.map((x) => x.name), pts = g[7];
      const to = K.to ? ", first to " + K.to : "";
      const head = keepBar((K.bags ? "Round " + (keepFix ? keepFix.at : K.round) : keepCalled(K)) + to, `<button class="btn" data-a="sheet" data-to="options">Options</button>`)
        + (K.clock >= 0 ? `<div class="kclock"><b id="kTime" role="timer">${keepClock()}</b>${K.mins && !K.running && K.clock === 0 ? `<span>Time's up.${K.bags && K.sides.some((x) => x.round) ? " Finish this round, it counts." : K.sides[0].score !== K.sides[1].score ? "" : K.bags ? " The next round decides it." : " Next point wins."}</span>`
          : `<button class="btn${K.running ? "" : " primary"}" data-a="clock">${K.running ? "Stop the clock" : "Start the clock"}</button>`}</div>` : "");
      const undo = `<button class="btn kundo" data-a="undo"${K.undo ? "" : " disabled"}>Undo</button>`;
      if (!K.bags) {
        return head + `<div class="ktwo">${K.sides.map((x, i) => `<div style="${keepTint(x)}">${keepName(i)}<button class="khalf" data-a="add" data-side="${i}" data-n="1" aria-label="A point for ${esc(x.name)}, now ${x.score}"><b>${x.score}</b><span>${K.serve === i ? "Serving" : keepWins(x) || "Tap for a point"}</span></button>`
          + (pts.length > 1 ? `<div class="kextra">${pts.slice(1).map((n) => `<button data-a="add" data-side="${i}" data-n="${n}" aria-label="${n} points for ${esc(x.name)}">+${n}</button>`).join("")}</div>` : "") + `</div>`).join("")}</div>`
          + `<div class="kfoot">${undo}<p>Tap a side when it scores.</p></div>`;
      }
      const now = keepNow(), sums = [keepSum(now, 0), keepSum(now, 1)], net = sums[0] - sums[1], empty = !sums[0] && !sums[1];
      const plates = K.sides.map((x, i) => `<div class="kplate" style="${keepTint(x)}">${keepName(i)}<b>${x.score}</b><span>${!keepFix && net && (net > 0) === (i === 0) ? "+" + Math.abs(net) + " after this round" : keepWins(x)}</span></div>`).join("");
      const rounds = K.hist.map((r, k) => {
        const n = r[0] - r[1];
        return `<li><button data-a="fix" data-at="${K.first + k}"><i style="background:${n ? "#" + K.sides[n > 0 ? 0 : 1].rgb : "transparent"}"></i><span>Round ${K.first + k}: ${n ? esc(names[n > 0 ? 0 : 1]) + " +" + Math.abs(n) : "nobody scored"}</span><em>Fix</em></button></li>`;
      }).reverse().join("");
      return head + `<div class="ktwo">${plates}</div>` + (keepFix ? `<p class="kfixing">Fixing round ${keepFix.at}</p>` : "")
        + `<p class="ksay">${empty ? "Tap where each " + KEEP_LANDS[K.game].thing + " landed." : `${esc(names[0])} ${sums[0]}, ${esc(names[1])} ${sums[1]}. The difference counts.`}</p>`
        + `<div class="ktwo">${keepBoard(0)}${keepBoard(1)}</div>`
        + `<div class="kfoot">${keepFix ? `<button class="btn kundo" data-a="nofix">Cancel</button>` : undo}<button class="btn primary kgo" data-a="done">${keepFix ? "Save round " + keepFix.at : "Round done"}<small>${esc(keepNet(net, names))}</small></button></div>`
        + (rounds && !keepFix ? `<h3>Rounds so far</h3><ul class="krounds">${rounds}</ul>` : "");
    },
    win: () => {
      const w = K.sides[K.winner], l = K.sides[1 - K.winner];
      return `<div class="kwin" style="${keepTint(w)}"><h2 id="kTitle" tabindex="-1">${esc(w.name)} wins</h2><div class="kfinal">${w.score} to ${l.score}</div><p>Games: ${esc(K.sides[0].name)} ${K.sides[0].wins}, ${esc(K.sides[1].name)} ${K.sides[1].wins}</p>`
        + `<button class="btn kgo" data-a="new">Play again</button>${keepBuzzer() ? `<button class="btn" data-a="sheet" data-to="late">Add points at the buzzer</button>` : ""}<button class="btn" data-a="undo">That's not right, go back</button><button class="btn" data-a="end">Done playing</button></div>`;
    }
  };
  // The clock ended the game: a shot that beat it still counts.
  const keepBuzzer = () => K.over && !K.bags && K.mins > 0 && K.clock === 0;
  const keepOption = (a, text, small, more) => `<button class="btn" data-a="${a}" ${more || ""}>${text}${small ? `<small>${small}</small>` : ""}</button>`;
  const KEEP_SHEETS = {
    options: () => `<h2>Options</h2>` + keepOption("sheet", "Names and colors", "", 'data-to="names"')
      + keepOption("swap", "Switch sides", "When you change ends, or the panel has you on the wrong side.")
      + (K.serve >= 0 ? keepOption("serve", esc(K.sides[1 - K.serve].name) + " serves", "The panel's dot moves to them.") : "")
      + (K.clock < 0 ? keepOption("clock", "Start a clock", "It counts up, on the panel too.") : keepOption("reset", "Reset the clock"))
      + keepOption("sheet", "Score from another phone", "", 'data-to="share"')
      + keepOption("sheet", "Start this game over", "", 'data-to="over"')
      + `<button class="btn danger" data-a="sheet" data-to="stop">Stop keeping score</button><button class="btn primary kmid" data-a="shut">Keep playing</button>`,
    names: () => `<h2>Names and colors</h2>` + K.sides.map((x, i) => keepPlayer(i, x)).join("") + `<button class="btn primary kmid" data-a="shut">Done</button>`,
    side0: () => keepPlayer(0, K.sides[0]) + `<button class="btn primary kmid" data-a="shut">Done</button>`,
    side1: () => keepPlayer(1, K.sides[1]) + `<button class="btn primary kmid" data-a="shut">Done</button>`,
    late: () => `<h2>Points at the buzzer</h2><p>For a shot that beat the clock. A tie plays on, and the next point wins.</p>`
      + K.sides.map((x, i) => `<div class="klate"><b>${esc(x.name)}</b>${keepGame(K.game)[7].map((n) => `<button class="btn kmid" data-a="late" data-side="${i}" data-n="${n}" aria-label="${n === 1 ? "1 point" : n + " points"} for ${esc(x.name)}">+${n}</button>`).join("")}</div>`).join("")
      + `<button class="btn kmid" data-a="shut">Cancel</button>`,
    share: () => `<h2>Score from another phone</h2><p>On the same Wi-Fi, open this address on the other phone. Both run the same game.</p><p class="kaddr">${esc(location.host)}/#keep</p><button class="btn primary kmid" data-a="shut">OK</button>`,
    over: () => `<h2>Start this game over?</h2><p>The score goes back to 0 to 0. Games already won stay, and Undo brings the score back.</p><button class="btn danger kmid" data-a="new">Start over</button><button class="btn kmid" data-a="shut">Keep playing</button>`,
    stop: () => `<h2>Stop keeping score?</h2><p>The panel goes back to what it was showing. It's ${K.sides[0].score} to ${K.sides[1].score} now.</p><button class="btn danger kmid" data-a="end">Stop</button><button class="btn kmid" data-a="shut">Keep playing</button>`
  };
  // The button somebody is on, to find it again once the screen is drawn anew.
  const keepFocus = () => {
    const b = document.activeElement;
    return b && $("#keeper").contains(b) ? b.id || (b.dataset.a && JSON.stringify(b.dataset)) : "";
  };
  const keepRefocus = (was) => {
    if (!was || document.activeElement !== document.body) return;
    const again = Array.from($("#keeper").querySelectorAll("button, input")).find((b) => b.id === was || JSON.stringify(b.dataset) === was);
    if (again) again.focus({ preventScroll: true });
  };
  const drawKeep = (force) => {
    const on = !!(K && K.on);
    const line = on ? K.sides[0].score + " to " + K.sides[1].score : "";
    $("#keepBar").hidden = !on;
    $("#keepNow").textContent = line;
    $("#keepOpen small").textContent = on ? "Back to your game, " + line : PAGE.doNow.find((d) => d.id === "keepOpen").say;
    if (!keepScreen || !K) return;
    // This phone's own start: its answer opens the game.
    if (keepScreen !== "play" && on && !force) return;
    const sig = keepScreen === "play" ? JSON.stringify([K, keepFix, keepSheet].concat(K.running ? [] : [K.clock]), (k, v) => (k === "clock" ? v >= 0 : v)) : "";
    if (!force && sig === keepSig) return;
    if (keepDown && !force) { keepLate = true; return; }
    keepSig = sig;
    keepLate = false;
    // A sheet somebody may be typing in stays as it is.
    const was = keepFocus();
    $("#kApp").innerHTML = KEEP_SCREENS[keepScreen]();
    if (force || !keepSheet) {
      $("#kSheet").hidden = !keepSheet;
      $("#kSheet").firstElementChild.innerHTML = keepSheet ? KEEP_SHEETS[keepSheet]() : "";
      $("#kApp").inert = !!keepSheet;
    }
    keepRefocus(was);
  };
  const keepGo = (screen) => {
    keepScreen = screen;
    keepSheet = "";
    keepFix = null;
    drawKeep(true);
    $("#keeper").scrollTop = 0;
    const t = $("#kTitle");
    if (t) t.focus({ preventScroll: true });
  };
  const keepShow = (sheet) => {
    keepSheet = sheet;
    drawKeep(true);
    const at = sheet.startsWith("side") ? $("#kn" + sheet[4]) : sheet ? $("#kSheet button") : null;
    if (at) at.focus();
    if (at && at.select) at.select();
  };
  // Open, it has an address of its own, so the phone's Back closes it.
  const keepOpen = async () => {
    if (keepScreen) return;
    await keepRead();
    if (keepScreen) return;  // a second tap, while the first was asking
    if (!K) { toast("Device did not respond"); return; }
    if (location.hash !== "#keep") history.pushState({ keep: true }, "", "#keep");
    $("#keeper").hidden = false;
    document.body.classList.add("keeping");
    keepGo(K.on ? "play" : "pick");
    keepNext();
  };
  const keepClose = () => {
    if (!keepScreen) return;
    keepScreen = keepSheet = "";
    keepFix = keepSet = null;
    $("#keeper").hidden = true;
    document.body.classList.remove("keeping");
    if (location.hash === "#keep") {
      if (history.state && history.state.keep) history.back();
      else history.replaceState(null, "", location.pathname + location.search);
    }
    $("#keepOpen").focus({ preventScroll: true });
  };
  addEventListener("popstate", () => {
    if (location.hash === "#keep") keepOpen();
    else if (keepScreen) {
      if (keepSheet) keepSaveNames();
      keepClose();
    }
  });
  $("#keepOpen").onclick = keepOpen;
  const keepField = (id) => { const f = $("#" + id); return f ? f.value.trim() : ""; };
  // What is typed on the setup screen, kept through a redraw.
  const keepTyped = () => {
    if (!keepSet) return;
    keepSet.sides.forEach((x, i) => { x.name = keepField("kn" + i) || x.name; });
    if ($("#kt")) keepSet.title = keepField("kt");
    const whole = (id, was) => ($("#" + id) ? Math.min(99, Math.max(0, Math.round(Number($("#" + id).value) || 0))) : was);
    keepSet.to = whole("kTo", keepSet.to);
    keepSet.mins = whole("kMins", keepSet.mins);
  };
  // The names typed on a sheet, sent when they are done with.
  const keepSaveNames = () => {
    const post = {};
    ["left", "right"].forEach((side, i) => { const v = keepField("kn" + i); if (v && v !== K.sides[i].name) post[side] = v; });
    return Object.keys(post).length ? keepPost(Object.assign({ do: "names" }, post)) : keepChain;
  };
  const keepColor = (sides, i, rgb) => {
    // Two sides never share a color: the other one takes this one's.
    const post = { [i ? "rc" : "lc"]: rgb };
    if (sides[1 - i].rgb === rgb) post[i ? "lc" : "rc"] = sides[i].rgb;
    return post;
  };
  // Starting clears the panel's game, so it is asked first whether another
  // phone has one going: that one is joined (keepTake), not wiped. idle has the
  // panel refuse when one starts in between, and the read after that joins it.
  const keepStart = async (post) => {
    await keepRead();
    if (K.on || !keepScreen) return;
    if (await keepPost(Object.assign({ idle: 1 }, post))) { keepSet = null; keepGo("play"); keepNext(); }
  };
  const keepDo = {
    back: () => (keepScreen === "setup" ? keepGo("pick") : keepClose()),
    sheet: (d) => { if (keepSheet) keepSaveNames(); keepShow(d.to); },
    shut: () => { const done = keepSaveNames(); keepShow(""); return done; },
    again: () => keepStart({ do: "start", game: K.game, to: K.to, by: K.by, mins: K.mins }),
    game: (d) => {
      const g = keepGame(d.game), again = K.game === g[0];
      keepSet = { game: g[0], to: again ? K.to : g[3], by: again ? K.by : g[4], mins: again ? K.mins : g[5], title: K.title, sides: K.sides.map((x) => ({ name: x.name, rgb: x.rgb })) };
      keepSet.rules = again && (keepSet.by !== g[4] || (g[0] !== "timed" && (keepSet.mins !== 0 || !g[6].includes(keepSet.to))));
      keepGo("setup");
    },
    to: (d) => { keepTyped(); keepSet.to = Number(d.n); drawKeep(true); },
    mins: (d) => { keepTyped(); keepSet.mins = Number(d.n); drawKeep(true); },
    by: () => { keepTyped(); keepSet.by = 3 - keepSet.by; drawKeep(true); },
    rules: () => { keepTyped(); keepSet.rules = !keepSet.rules; drawKeep(true); },
    rgb: (d) => {
      const i = Number(d.side);
      if (keepScreen === "setup") {
        keepTyped();
        const post = keepColor(keepSet.sides, i, d.c);
        if (post.lc) keepSet.sides[0].rgb = post.lc;
        if (post.rc) keepSet.sides[1].rgb = post.rc;
        drawKeep(true);
        return;
      }
      keepSaveNames();
      keepPost(() => Object.assign({ do: "names" }, keepColor(K.sides, i, d.c))).then(() => { if (keepSheet) drawKeep(true); });
    },
    start: () => {
      keepTyped();
      const s = keepSet;
      const post = { do: "start", game: s.game, to: s.to, by: s.by, mins: s.mins, left: s.sides[0].name, right: s.sides[1].name, lc: s.sides[0].rgb, rc: s.sides[1].rgb };
      if (s.game === "score") post.title = s.title || "-";
      return keepStart(post);
    },
    add: (d) => keepPost({ do: "add", side: d.side, n: d.n }),
    late: (d) => {
      const still = keepBuzzer();  // another phone may have started the next game under it
      keepShow("");
      if (still) keepPost({ do: "add", side: d.side, n: d.n });
    },
    bag: (d) => {
      const i = Number(d.side), now = keepNow();
      if (now.hole[i] + now.on[i] >= K.bags) return toast(K.bags === 2 ? "That's both shoes" : "That's all " + K.bags + " bags");
      if (!keepFix) return keepPost({ do: "bag", side: i, hole: d.hole, n: 1 });
      now[d.hole === "1" ? "hole" : "on"][i]++;
      drawKeep(true);
    },
    unbag: (d) => {
      if (!keepFix) return keepPost({ do: "bag", side: d.side, hole: d.hole, n: -1 });
      keepFix[d.hole === "1" ? "hole" : "on"][d.side]--;
      drawKeep(true);
    },
    done: () => {
      if (!keepFix) {
        const at = K.round;
        let net;
        // Added up once the taps before it are answered: a last bag may be on its way.
        return keepPost(() => { net = K.sides[0].round - K.sides[1].round; return { do: "round", at }; })
          .then((ok) => { if (ok && !K.over) toast("Round " + at + ": " + keepNet(net, K.sides.map((x) => x.name))); });
      }
      const now = keepNow(), at = keepFix.at, side = (i) => keepSum(now, i) + "," + now.hole[i];
      return keepPost({ do: "fix", at, l: side(0), r: side(1) }).then((ok) => { if (ok) { keepFix = null; drawKeep(true); if (!K.over) toast("Round " + at + " fixed"); } });
    },
    fix: (d) => {
      const r = K.hist[d.at - K.first];
      keepFix = { at: Number(d.at), hole: [r[2], r[3]], on: [r[0] - 3 * r[2], r[1] - 3 * r[3]] };
      drawKeep(true);
      $("#keeper").scrollTop = 0;
    },
    nofix: () => { keepFix = null; drawKeep(true); },
    undo: () => {
      let what;
      keepPost(() => { what = K.undo; return { do: "undo" }; }).then((ok) => { if (ok) toast(what === "round" ? "Round " + K.round + " is open again" : KEEP_UNDID[what] || "Undone"); });
    },
    swap: () => { keepShow(""); keepPost({ do: "swap" }); },
    serve: () => { keepShow(""); keepPost({ do: "serve", side: 1 - K.serve }); },
    clock: () => { if (keepSheet) keepShow(""); keepPost({ do: "clock", on: K.running ? 0 : 1 }); },
    reset: () => { keepShow(""); keepPost({ do: "reset" }); },
    new: () => { if (keepSheet) keepShow(""); keepPost({ do: "new" }); },
    end: () => keepPost({ do: "end" })
  };
  // An answer that lands while a finger is down waits for it to lift: a button
  // drawn again under it would lose the tap. A phone sends the click a moment
  // after the finger is up.
  let keepUp = 0;
  const keepLift = () => {
    clearTimeout(keepUp);
    if (!keepDown) return;
    keepDown = false;
    if (keepLate) setTimeout(() => drawKeep(), 0);
  };
  $("#keeper").addEventListener("pointerdown", () => { clearTimeout(keepUp); keepDown = true; });
  for (const up of ["pointerup", "pointercancel"]) addEventListener(up, () => { if (keepDown) keepUp = setTimeout(keepLift, 80); });
  $("#keeper").addEventListener("click", (ev) => {
    const b = ev.target.closest("[data-a]");
    keepLift();
    if (b) keepDo[b.dataset.a](Object.assign({}, b.dataset));
    else if (ev.target.id === "kSheet") keepDo.shut();
  });
  $("#keeper").addEventListener("keydown", (ev) => {
    if (ev.key === "Enter" && ev.target.tagName === "INPUT" && keepSheet) keepDo.shut();
    if (ev.key === "Escape") { if (keepSheet) keepDo.shut(); else keepDo.back(); }
  });
  const renderMsg = () => {
    // Older firmware has no message card.
    $("#msgCard").hidden = $("#sayCard").hidden = S.msg === undefined;
    if (S.msg === undefined) return;
    fillBox($("#msgText"), S.msg || "");
    showLeft($("#msgText"), $("#msgLeft"));
    fillBox($("#msgUrl"), S.msgurl || "");
    const every = $("#msgEvery");
    const now = String(S.msgevery || 0);
    // Home Assistant or a backup can set minutes the list doesn't offer
    // (3, 7): shown as their own choice, in order, not as a blank.
    if (!Array.from(every.options).some((o) => o.value === now)) {
      const o = el("option", null, "Every " + now + " minutes");
      o.value = now;
      every.insertBefore(o, Array.from(every.options).find((x) => Number(x.value) > Number(now)) || null);
    }
    fillBox(every, now);
    const read = S.msgread;
    const line = $("#msgRead");
    line.hidden = !S.msgurl;
    if (!S.msgurl) return;
    if (!read || read.status === undefined) line.textContent = "Not read yet. The panel reads it when the card's turn comes.";
    else if (read.page) line.textContent = "That address opens a web page, not a text file. Use the link to the file itself. It tries again in a few minutes.";
    else if (read.status === 0) line.textContent = "The panel couldn't reach that address. It tries again in a few minutes.";
    else if (read.status !== 200) line.textContent = "That address answered with an error (HTTP " + read.status + "). It tries again in a few minutes.";
    else if (read.entries !== undefined) line.textContent = "The list has " + read.entries + (read.entries === 1 ? " entry." : " entries.");
    else line.textContent = "Reading the list a page at a time.";
  };
  // The panel keeps kMsgTextMax bytes (message.h) of a banner or a message
  // and cuts the rest, so the boxes count bytes of the text it would keep
  // (message_clean), and a text past them isn't sent.
  const MSG_MAX = 200;
  const msgLeft = (v) => MSG_MAX - textBytes(panelText(v));
  // The count shows for the last 50, and says why a text that looks short
  // enough isn't.
  const showLeft = (box, line) => {
    const left = msgLeft(box.value);
    line.hidden = left > 50;
    line.classList.toggle("over", left < 0);
    line.textContent = left >= 0 ? left + " left"
      : "Too long by " + -left + ". An accented letter counts as 2, a curly quote as 3.";
  };
  $("#sayText").oninput = () => showLeft($("#sayText"), $("#sayLeft"));
  $("#msgText").oninput = () => showLeft($("#msgText"), $("#msgLeft"));
  // Why the panel can't keep the text as typed, or "" when it can.
  const cantKeep = (v) => {
    const left = msgLeft(v);
    if (left < 0) return "Too long for the panel by " + -left;
    return nothingKept(v) ? NO_EMOJI : "";
  };
  $("#sayGo").onclick = () => {
    const text = $("#sayText").value.trim();
    if (!text) return toast("Type a message first");
    const no = cantKeep(text);
    if (no) return toast(no);
    const secs = Math.min(600, Math.max(1, Number($("#saySecs").value) || 10));
    $("#saySecs").value = secs;
    doAction("say", { text: panelText(text), secs }).then((ok) => {
      if (!ok) return;
      putUp("message", secs);
      toast("Your message is up");
    });
  };
  $("#sayStop").onclick = () => doAction("say", { text: "" }).then((ok) => { if (ok) putUp("", 0); });
  $("#fccShow").onclick = () => {
    doAction("regulatory").then((ok) => { if (ok) toast("FCC information on the panel"); });
  };
  // The panel keeps an address of plain ASCII only (msg_url_ok, hook_url_ok)
  // and drops any other, so say so here rather than look saved.
  const asciiUrl = (url) => !url || /^[\x21-\x7e]+$/.test(url);
  const ASCII_URL = "The panel can't use accented letters, curly quotes or spaces in an address. Copy it from the browser's address bar.";
  $("#msgSave").onclick = () => {
    const url = $("#msgUrl").value.trim();
    if (url && !/^https?:\/\/\S+$/.test(url)) return toast("The list's address starts with http:// or https://");
    if (!asciiUrl(url)) return toast(ASCII_URL);
    const msg = $("#msgText").value;
    const no = cantKeep(msg);
    if (no) return toast(no);
    $("#msgUrl").value = url;
    saveBoxes([$("#msgText"), $("#msgUrl"), $("#msgEvery")], { msg, msgurl: url, msgevery: $("#msgEvery").value })
      .then((ok) => { if (ok) toast(url || msg.trim() ? "Message saved" : "Message off"); });
  };
  $("#msgClear").onclick = () => {
    setBox($("#msgText"), "");
    setBox($("#msgUrl"), "");
    setBox($("#msgEvery"), String(S.msgevery || 0));
    setGD({ msg: "", msgurl: "" }).then((ok) => { if (ok) toast("Message off"); });
  };

  // ---- game-day wake and after the game (components/gameday/wake.h) ----------
  const wakeSeen = { lead: null, after: null };
  const renderWake = () => {
    if (!S) return;
    // Older firmware has no wake.
    $("#wakeCtls").hidden = $("#afterCard").hidden = S.wake === undefined;
    if (S.wake === undefined) return;
    // The lead also ends After the game's clock, and keeps Off from turning
    // the panel off just before the next game, so it shows for those too.
    $("#wakeLeadRow").hidden = !S.wake && S.after === "scoreboard";
    const lead = $("#wakeLead");
    const l = String(S.wakelead);
    if (l !== wakeSeen.lead && document.activeElement !== lead) {
      wakeSeen.lead = l;
      // A lead the list lacks (set from an app or a backup) still shows.
      if (![...lead.options].some((o) => o.value === l)) lead.add(new Option(l + " minutes before", l));
      lead.value = l;
    }
    const after = $("#afterGame");
    // Firmware from before the Flights page doesn't take it.
    const flOpt = after.querySelector('option[value="flights"]');
    flOpt.hidden = flOpt.disabled = S.fl === undefined;
    // Nor from before the Weather page.
    const wxOpt = after.querySelector('option[value="weather"]');
    wxOpt.hidden = wxOpt.disabled = S.wxpage === undefined;
    if (S.after !== wakeSeen.after && document.activeElement !== after) {
      wakeSeen.after = S.after;
      if (![...after.options].some((o) => o.value === S.after)) after.add(new Option(S.after, S.after));
      after.value = S.after;
    }
    // Holiday effects only play inside Show effects; firmware from before has none.
    $("#holidayRow").hidden = S.after !== "effects" || S.holidayfx === undefined;
    const back = S.wake ? " It turns back on before the next game."
      : " Turn on for the game brings it back before the next one.";
    $("#afterHint").textContent = S.after === "off"
      ? (S.wake_now === "asleep" ? "Off since the last game." : "Once the final has been up a while, the panel turns off.") + back
      : S.after === "clock" ? "Once the final has been up a while, the panel shows the time and your next game until that game is close."
        : S.after === "smartboard" ? "Once the final has been up a while, the panel shows the Smart board until your next game is close."
          : S.after === "effects" ? "Once the final has been up a while, and whenever no game of yours is on, the panel plays the effect set under Display, Effects, until your next game is close."
            : S.after === "flights" ? "Once the final has been up a while, the panel shows the planes near your town until your next game is close."
              : S.after === "weather" ? "Once the final has been up a while, the panel shows the weather for your town until your next game is close."
                : "The final score, then your next game.";
    if (msgHolds() && S.after !== "off" && S.after !== "scoreboard") {
      const names = { clock: "the clock", smartboard: "the Smart board", effects: "the effect", flights: "Flights", weather: "the weather" };
      $("#afterHint").textContent = "Your message is covering " + (names[S.after] || "this page") + ": it's set to show whenever no game is on. To see "
        + (names[S.after] || "the page") + ", change Show it under Message between games to a time, like Every 2 minutes.";
    }
    if (rotOn() && S.after !== "off") $("#afterHint").textContent = "Your list is playing, so it goes on between games in place of this.";
  };
  $("#wakeLead").onchange = () => {
    wakeSeen.lead = null;
    const words = "Turns on " + $("#wakeLead").selectedOptions[0].textContent;
    setGD({ wakelead: $("#wakeLead").value }).then((ok) => { if (ok) toast(words); });
  };
  $("#afterGame").onchange = () => {
    wakeSeen.after = null;
    setGD({ after: $("#afterGame").value });
  };

  // ---- pictures ----------------------------------------------------------------
  // The panel keeps up to four PNG or GIF files (GET /gameday/picture?slot=N
  // is one as uploaded). A still image is fitted to the panel here and sent
  // as a PNG; a GIF can't be redrawn in the browser, so it goes as it is.
  const PIC_MAX = 64 * 1024;
  // The note after an upload is up: it follows the message card's settings.
  let picAdded = false;
  const picNote = (t) => { picAdded = false; const n = $("#picNote"); n.textContent = t; n.hidden = !t; };
  // A message card on Whenever no game is on never comes down between games
  // (msg_turn in message.h), so a picture gets no turn. A list that couldn't
  // be read, or is empty, leaves the board free.
  const msgHolds = () => {
    const card = (S.cards || []).find((c) => c.id === "message");
    if (S.msgevery !== 0 || (card && !card.on)) return false;
    if (!S.msgurl) return !!(S.msg || "").trim();
    const read = S.msgread || {};
    if (read.entries !== undefined) return read.entries > 0;
    return read.status === undefined || read.status === 200;
  };
  const picAddedNote = () => {
    const card = (S.cards || []).find((c) => c.id === "picture");
    picNote(rotNoCard() ? "Added. Put it in your list on Home to show it." : msgHolds()
      ? "Added, but your message holds the board between games, so the picture won't come up. Under Message between games, change Show it from Whenever no game is on to a time, like Every 2 minutes, to give pictures a turn."
      : card && !card.on
        ? "Added. Turn on Show between games to give it a turn."
        : "Added. It's up next between games.");
    picAdded = true;
  };
  // Display's What plays when, on a panel with a picture library: when the
  // library's pictures come up, a row for each rule with pictures, read
  // only. Each rule is changed on its picture's sheet, in one place.
  const renderWhen = () => {
    $("#whenGroup").hidden = !libOn();
    if (!libOn()) return;
    const host = $("#whenList");
    host.textContent = "";
    const items = L.items || [];
    const card = (S.cards || []).find((c) => c.id === "picture");
    const row = (title, list, text) => {
      const r = el("div", "ctl");
      const label = el("label", "", title);
      label.appendChild(el("small", "", text));
      r.appendChild(label);
      // One picture opens its sheet; several open the tab.
      if (list.length) {
        const open = el("button", "btn", "Open");
        open.onclick = () => {
          if (list.length === 1) return libSheet(list[0].id);
          showPane("pictures");
          window.scrollTo(0, 0);
        };
        r.appendChild(open);
      }
      host.appendChild(r);
    };
    if (!items.length) return row("No pictures yet", [], "Add one above.");
    // A pinned picture keeps the picture card between games.
    const pins = items.filter((it) => libRules(it) & (L.rules || 1) & 32);
    // The rules that take the picture card's turns wait for its switch, the message card and a pinned picture.
    const turns = (names) => card && !card.on ? "Off: " + names + ". Turn on Show between games above."
      : msgHolds() ? names + ". The message card holds the board between games, so they wait for it."
      : pins.length ? names + ". They wait while a picture is pinned as the idle screen." : names;
    const between = items.filter((it) => libRules(it) & 1);
    if (between.length) row("Between games", between, turns(between.map((it) => it.n).join(", ")));
    // A win's picture comes up over the board like Show now, so a message doesn't hold it.
    const won = items.filter((it) => libRules(it) & (L.rules || 1) & 2);
    const wonNames = won.map((it) => it.n).join(", ");
    if (won.length) row("After your team wins", won, card && !card.on ? "Off: " + wonNames + ". Turn on Show between games above." : wonNames);
    const morning = items.filter((it) => libRules(it) & (L.rules || 1) & 4);
    if (morning.length) row("Game day morning", morning, turns(morning.map((it) => it.n).join(", ")));
    // Over the board like Show now at its minute, so a message doesn't hold it either.
    const timed = items.filter((it) => libRules(it) & (L.rules || 1) & 8).sort((x, y) => x.t - y.t);
    const timedNames = timed.map((it) => libTime(it) + ": " + it.n).join(", ");
    if (timed.length) row("A time of day", timed, card && !card.on ? "Off: " + timedNames + ". Turn on Show between games above." : timedNames);
    const dated = items.filter((it) => libRules(it) & 16).sort((x, y) => x.m - y.m || x.d - y.d);
    if (dated.length) row("On a date", dated, turns(dated.map((it) => libDate(it) + ": " + it.n).join(", ")));
    const pinNames = pins.map((it) => it.n).join(", ");
    if (pins.length) row("Idle screen", pins, card && !card.on ? "Off: " + pinNames + ". Turn on Show between games above."
      : msgHolds() ? pinNames + ". The message card holds the board between games, so they wait for it."
      : pins.length > 1 ? pinNames + ". They take turns." : pinNames);
    const idle = items.filter((it) => !(libRules(it) & (L.rules || 1)));
    if (idle.length) row("Not playing", idle, idle.map((it) => it.n).join(", ") + ". Only Show now puts them up.");
  };
  let picShown = null;
  const renderPics = () => {
    // Older firmware has no picture card.
    // A library with pictures takes the card's turns, so the four sit out
    // and their card hides; an empty one leaves them on and in view.
    $("#picCard").hidden = S.pics === undefined || (libOn() && (L.items || []).length > 0);
    renderWhen();
    $("#libGrid").style.setProperty("--ar", (S.panels || 2) + "/" + (S.rows || 1));
    if (S.pics === undefined) return;
    if (picAdded) picAddedNote();
    const pics = S.pics || [];
    $("#picAdd").disabled = !S.picroom;
    $("#picAdd").textContent = pics.length >= 4 ? "4 pictures kept" : "Add a picture";
    // The thumbnails load from the panel, so only when the list changes.
    const key = JSON.stringify(pics);
    if (key === picShown) return;
    picShown = key;
    const list = $("#picList");
    list.textContent = "";
    pics.forEach((p) => {
      const row = el("div", "ctl pic");
      const img = el("img");
      img.src = "/gameday/picture?slot=" + p.s + "&id=" + p.id;
      img.alt = "Picture " + p.s;
      img.width = p.w;
      img.height = p.h;
      const kb = Math.max(1, Math.round(p.b / 1024));
      const what = p.k === "gif" && p.f > 1 ? "GIF, " + p.f + " frames" : p.k.toUpperCase();
      const label = el("label", "", what);
      label.appendChild(el("small", "", p.w + " by " + p.h + ", " + kb + " KB"));
      const del = el("button", "btn danger", "Delete");
      del.onclick = async () => {
        if (!confirm("Delete this picture from the panel?")) return;
        try {
          const r = await fetchIn("/gameday/picture?delete=" + p.s, { method: "POST" });
          // 404: an earlier try already took it off.
          if (!r.ok && r.status !== 404) { toast("Not deleted. Try again."); return; }
        } catch (_) {
          toast(LATE);
          scheduleState(0);
          return;
        }
        toast("Picture deleted");
        scheduleState(APPLY_MS + 100);
      };
      row.append(img, label, del);
      list.appendChild(row);
    });
  };
  // A still image drawn into the panel's size, all of it showing, on black.
  const fitPicture = (file, maxW, maxH) => new Promise((resolve, reject) => {
    const url = URL.createObjectURL(file);
    const img = new Image();
    img.onload = () => {
      URL.revokeObjectURL(url);
      const s = Math.min(1, maxW / img.naturalWidth, maxH / img.naturalHeight);
      const c = el("canvas");
      c.width = Math.max(1, Math.round(img.naturalWidth * s));
      c.height = Math.max(1, Math.round(img.naturalHeight * s));
      const g = c.getContext("2d");
      g.imageSmoothingQuality = "high";
      g.drawImage(img, 0, 0, c.width, c.height);
      c.toBlob((b) => (b ? resolve(b) : reject(new Error())), "image/png");
    };
    img.onerror = () => { URL.revokeObjectURL(url); reject(new Error()); };
    img.src = url;
  });
  $("#picAdd").onclick = () => { $("#picFile").value = ""; $("#picFile").click(); };
  $("#picFile").onchange = async () => {
    const f = $("#picFile").files[0];
    if (!f) return;
    const maxW = Math.min(128, 64 * (S.panels || 1));
    let body = f;
    if (f.type === "image/gif") {
      const head = new Uint8Array(await f.slice(0, 10).arrayBuffer());
      const w = head[6] | (head[7] << 8), h = head[8] | (head[9] << 8);
      if (w > 128 || h > 64) { picNote("That GIF is " + w + " by " + h + " pixels. A GIF can be up to 128 by 64; resize it first."); return; }
    } else {
      try {
        // A PNG that already fits goes as it is, so pixel art stays exact.
        const fits = f.type === "image/png" && f.size <= PIC_MAX && await new Promise((ok) => {
          const u = URL.createObjectURL(f);
          const i = new Image();
          i.onload = () => { URL.revokeObjectURL(u); ok(i.naturalWidth <= maxW && i.naturalHeight <= 64); };
          i.onerror = () => { URL.revokeObjectURL(u); ok(false); };
          i.src = u;
        });
        if (!fits) body = await fitPicture(f, maxW, 64);
      } catch (_) {
        picNote("That file isn't a picture the browser can open.");
        return;
      }
    }
    if (body.size > PIC_MAX) { picNote("That file is " + Math.round(body.size / 1024) + " KB. A picture can be up to 64 KB."); return; }
    picNote("Sending...");
    let r;
    try {
      r = await fetchIn("/gameday/picture", { method: "POST", headers: { "Content-Type": body.type || "application/octet-stream" }, body }, withJson, sendMs(body.size));
    } catch (_) {
      picNote(LATE);
      scheduleState(0);
      return;
    }
    if (!r.ok) { picNote("Not added: " + (r.j.error || "the panel answered " + r.status + ".")); return; }
    picAddedNote();
    scheduleState(APPLY_MS + 100);
  };

  // ---- picture library (GET /gameday/library) ------------------------------------
  // On a panel with a storage area, the owner's own GIFs and pictures live in
  // a library on a tab of their own, and Display's four-picture card goes
  // away. Firmware without the area answers "present": false, or nothing.
  let L = null;          // the library as the panel last answered, null when it has none
  let libPick = null;    // Select mode: the ids picked, null outside it
  let libGridKey = "";   // what the grid's tiles show, so the same list isn't built again
  const libOn = () => !!(L && L.present);
  let libKnown = false;   // the panel answered for it, with a library or that it has none
  // When a picture plays: its rules, switches in the list's r. The panel
  // says which it plays in the list's rules; firmware older than rules
  // plays every picture between games.
  const LIB_RULES = [
    { bit: 1, name: "Between games", hint: "Takes turns with your cards between games." },
    { bit: 2, name: "After your team wins", hint: "Comes up once after the final when one of your teams wins." },
    { bit: 4, name: "Game day morning", hint: "Takes turns from 6 AM to noon on a day one of your favorites plays, until kickoff." },
    { bit: 8, name: "A time of day", hint: "Comes up once a day, at the time you pick." },
    { bit: 16, name: "On a date", hint: "Has every turn between games that day, each year." },
    { bit: 32, name: "Pin as the idle screen", hint: "Stays up between games, in place of the cards and the other pictures' turns." },
  ];
  const MONTHS = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
  const libRules = (it) => (it.r === undefined ? 1 : it.r);
  const libDate = (it) => MONTHS[it.m - 1] + " " + it.d;
  // A time of day's t, the minute of the day: "5:00 PM", and "17:00" for a time input.
  const libTime = (it) => { const t = it.t || 0, h = Math.floor(t / 60); return (h % 12 || 12) + ":" + String(t % 60).padStart(2, "0") + (h < 12 ? " AM" : " PM"); };
  // The hour, minute and second on the panel's clock: in its zone when
  // that isn't the browser's, as with one picked by hand.
  const libPanelClock = (now) => {
    const zone = (TZS.find((z) => z[0] === (S && S.tz_name)) || [])[1];
    try {
      const at = {};
      for (const x of new Intl.DateTimeFormat("en-US", { timeZone: zone, hour: "numeric", minute: "numeric", second: "numeric", hourCycle: "h23" }).formatToParts(now)) at[x.type] = Number(x.value);
      if (zone && at.hour >= 0 && at.minute >= 0) return { h: at.hour, m: at.minute, s: at.second || 0 };
    } catch (_) {}
    return { h: now.getHours(), m: now.getMinutes(), s: now.getSeconds() };
  };
  const libClock = (t) => String(Math.floor(t / 60)).padStart(2, "0") + ":" + String(t % 60).padStart(2, "0");
  // A tile's line: the rules it plays by, or Not playing.
  const libPlays = (it) => {
    const r = libRules(it) & (L.rules || 1);
    const said = LIB_RULES.filter((x) => r & x.bit).map((x) => (x.bit === 16 ? libDate(it) : x.bit === 8 ? libTime(it) : x.name));
    return said.length ? said.join(", ") : "Not playing";
  };
  const libMB = (b) => (b / 1048576).toFixed(1) + " MB";
  const plural = (n, one) => n + " " + one + (n === 1 ? "" : "s");
  const libNote = (t) => { $("#libNote").textContent = t; $("#libNote").hidden = !t; };
  const LIB_STALE = "The panel didn't answer, so this list may be out of date. Try again in a minute.";
  const NO_ANSWER = "Device did not respond. Try again.";
  // A POST to the library: the panel's answer, or {error} for the owner.
  const libPost = async (query, body) => {
    // 25 pictures can go in one delete, so it gets longer than a tap does.
    const ms = body ? sendMs(body.size) : query.startsWith("delete=") ? SLOW_MS : ANSWER_MS;
    try {
      const r = await fetchIn("/gameday/library?" + query, body ? { method: "POST", headers: { "Content-Type": body.type }, body } : { method: "POST" }, withJson, ms);
      // A delete that failed partway has taken some of them already.
      if ((r.ok || r.j.deleted) && !query.startsWith("play=")) libSaves++;
      return r.ok ? r.j : { error: r.j.error || "The panel answered " + r.status + "." };
    } catch (_) {
      if (!query.startsWith("play=")) libSaves++;
      return { error: NO_ANSWER, late: true };
    }
  };
  // One picture's changed name, rules or date to the panel: "" once it has
  // them, else why not. In turn, whichever sheet it comes from: see save().
  let libLine = Promise.resolve();
  // Changes, pictures added and deletes the panel has answered, or not in time:
  // a list asked for before one may not have it.
  let libSaves = 0;
  // The changes on their way, oldest first, by picture: a sheet closed and
  // opened again still shows its own. Each gives what it changes in the
  // picture it is handed. A deleted picture's are dropped.
  let libWaiting = [];
  // Pictures whose last change got no answer, until a list says what the panel
  // has: a change worked out from the old rules could undo that one.
  const libUnsure = new Set();
  const libForget = (ids) => { libWaiting = libWaiting.filter((w) => !ids.includes(w.id)); };
  let libSync = () => {};  // draws the open sheet again
  const libSet = (id, change) =>
    fetchIn("/gameday/library?" + qs(Object.assign({ set: id }, change)), { method: "POST" }, async (r) =>
      r.ok ? "" : (await r.json().catch(() => ({}))).error || "The panel answered " + r.status + "."
    ).catch(() => NO_ANSWER);
  let libAsks = 0, libGot = 0;  // list reads sent, and the newest one answered
  // tries: how many more times to ask when the panel doesn't answer.
  const libLoad = async (tries = 0) => {
    const saves = libSaves, ask = ++libAsks;
    try {
      // Behind the tiles' files on the panel's one-at-a-time web server, so it
      // gets the longer limit. Firmware older than the library has no such route.
      const { r, j } = await fetchIn("/gameday/library?_=" + Date.now(), { cache: "no-store" },
        async (r) => ({ r, j: r.ok ? await r.json() : null }), SLOW_MS);
      if (!r.ok && r.status !== 404) throw new Error("HTTP " + r.status);
      // Asked before a change was in, so it may not have it: that change reads its own.
      if (saves !== libSaves || ask < libGot) return;
      libGot = ask;
      L = j && j.present ? j : null;
      if (j) libUnsure.clear();
      libKnown = r.ok || r.status === 404;
    } catch (_) {
      if (ask < libGot) return;  // a later read got through
      if (tries > 0) { setTimeout(() => libLoad(tries - 1), 5000); return; }
      // The tiles on the page may be ones just deleted: say so.
      if (L) { if ($("#libNote").textContent !== LATE) libNote(LIB_STALE); libRender(); }
      return;
    }
    if ($("#libNote").textContent === LIB_STALE) libNote("");
    $("#tab-pictures").hidden = !L;
    if (L && askedPane === "pictures" && curPane === "board") showPane("pictures");
    askedPane = "";
    if (!L && curPane === "pictures") showPane("board");
    rowsSoon();
    if (S) { renderPics(); renderCards(); renderRotation(); }
    libRender();
    libSync();
  };
  const libRender = () => {
    if (!L) return;
    const items = L.items || [];
    $("#libCount").textContent = "Yours (" + items.length + ")";
    // The panel sends a total of 0 when it couldn't read its storage area's size.
    $("#libSpace").textContent = L.total ? libMB(L.used) + " of " + libMB(L.total) + " used" : "The panel couldn't read how much room is left.";
    $("#libMeter").parentElement.hidden = !L.total;
    $("#libMeter").style.width = Math.min(100, (100 * L.used) / (L.total || 1)) + "%";
    $("#libEmpty").hidden = items.length > 0;
    $("#libSelect").hidden = !items.length;
    if (libPick) libPick = new Set([...libPick].filter((id) => items.some((it) => it.id === id)));
    $("#libSelect").textContent = libPick ? "Cancel" : "Select";
    $("#libSelBar").hidden = !libPick;
    $("#libDel").textContent = "Delete " + (libPick ? libPick.size : 0);
    $("#libDel").disabled = !libPick || !libPick.size;
    const all = !!libPick && items.length > 0 && libPick.size === items.length;
    $("#libAll").textContent = all ? "Select none" : "Select all";
    // Each tile asks the panel for its whole file, and the panel's web server
    // sends one at a time, so the tiles wait for the tab: a page open on Home
    // asks for none, and the panel stays free to answer its saves.
    if (curPane !== "pictures") return;
    const key = JSON.stringify([items.map((it) => [it.id, it.n, libPlays(it)]), libPick && [...libPick]]);
    if (key === libGridKey) return;
    libGridKey = key;
    const grid = $("#libGrid");
    grid.textContent = "";
    grid.classList.toggle("picking", !!libPick);
    for (const it of items) {
      const tile = el("button", "libtile");
      const pic = el("span", "libimg");
      const img = el("img");
      img.loading = "lazy";
      img.src = "/gameday/library?file=" + it.id;
      img.alt = "";
      pic.appendChild(img);
      tile.append(pic, el("span", "libname", it.n), el("small", "libwhat", libPlays(it)));
      if (libPick) {
        const on = libPick.has(it.id);
        tile.setAttribute("role", "checkbox");
        tile.setAttribute("aria-checked", String(on));
        tile.classList.toggle("on", on);
        tile.onclick = () => { on ? libPick.delete(it.id) : libPick.add(it.id); libRender(); };
      } else {
        tile.onclick = () => libSheet(it.id);
      }
      grid.appendChild(tile);
    }
  };
  paneOpens.pictures = () => libRender();
  const libFilePick = () => { $("#libFile").value = ""; $("#libFile").click(); };
  $("#libAdd").onclick = libFilePick;
  $("#libEmpty").onclick = libFilePick;
  $("#libFile").onchange = () => { const f = $("#libFile").files[0]; if (f) libAdd(f); };
  $("#pane-pictures").ondragover = (ev) => ev.preventDefault();
  $("#pane-pictures").ondrop = (ev) => {
    ev.preventDefault();
    const f = ev.dataTransfer.files[0];
    if (f && L) libAdd(f);
  };
  $("#libSelect").onclick = () => { libPick = libPick ? null : new Set(); libRender(); };
  $("#libSelDone").onclick = () => { libPick = null; libRender(); };
  // The whole library at once, to clear it without a Factory Reset.
  $("#libAll").onclick = () => {
    const items = (L && L.items) || [];
    libPick = libPick && libPick.size === items.length ? new Set() : new Set(items.map((it) => it.id));
    libRender();
  };
  $("#libDel").onclick = async () => {
    const ids = [...libPick];
    if (!ids.length || !confirm("Delete " + plural(ids.length, "picture") + " from the panel?")) return;
    // 25 ids a request: the panel's web server refuses an address over
    // 512 characters, and an id runs to 8 digits.
    let j = { deleted: 0 };
    for (let i = 0; i < ids.length; i += 25) {
      const some = ids.slice(i, i + 25);
      const r = await libPost("delete=" + some.join(","));
      if (!r.error || r.late) libForget(some);
      j = { ...r, deleted: j.deleted + (r.deleted || 0) };
      if (r.error) break;
    }
    libPick = null;
    libRender();
    // Some may have gone before a failed save: the list comes back from the
    // panel either way.
    libLoad(j.late ? 2 : 0);
    if (j.error) { toast(j.late ? LATE : j.error); return; }
    toast("Deleted " + plural(j.deleted ?? ids.length, "picture"));
  };
  // A sheet over the page; Escape, the backdrop or close() takes it down.
  // leave runs first, for what is still being typed.
  const libLayer = (label, html, leave) => {
    const sh = el("div", "lsheet");
    sh.innerHTML = `<div class="lpanel libpanel" role="dialog" aria-modal="true" aria-label="${label}">${html}</div>`;
    const close = () => { if (leave) leave(); sh.remove(); };
    sh.onclick = (ev) => { if (ev.target === sh) close(); };
    sh.onkeydown = (ev) => { if (ev.key === "Escape") close(); };
    document.body.appendChild(sh);
    return [sh, close, (k) => sh.querySelector("[data-" + k + "]")];
  };
  // One picture: its name, Show now, when it plays and Delete.
  const libSheet = (id) => {
    let it = L.items.find((x) => x.id === id);
    const rules = LIB_RULES.filter((x) => (L.rules || 0) & x.bit);
    const [, close, q] = libLayer("Picture", `<div class="lhead"><h3>Picture</h3><button class="btn" data-x>Done</button></div>
      <div class="libimg big" style="--ar:${$("#libGrid").style.getPropertyValue("--ar") || "2/1"}"><img alt="" src="/gameday/library?file=${id}"></div>
      <p class="hint" data-kind></p>
      <label class="fl">Name<input class="field" maxlength="31" data-n></label>
      <div class="actions"><button class="btn primary" data-play>Show now</button></div>
      <div data-rules${rules.length ? "" : " hidden"}><div class="sub">When it plays</div>${rules.map((x) => `<div class="ctl"><label>${x.name}<small>${x.hint}</small></label><button class="sw" role="switch" data-r${x.bit} aria-label="${x.name}"></button></div>`
        + (x.bit === 8 ? `<div class="ctl" data-trow><label>Time</label><input class="field" type="time" data-t aria-label="Time"></div>` : "")
        + (x.bit === 16 ? `<div class="ctl" data-drow><label>Date</label><span><select data-m aria-label="Month"></select> <select data-d aria-label="Day"></select></span></div>` : "")).join("")}
      <p class="hint" data-none>Not playing: it comes up only when you tap Show now.</p></div>
      <div class="actions"><button class="btn danger" data-del>Delete</button></div>`, () => { q("n").blur(); if (q("t")) q("t").blur(); });
    q("x").onclick = close;
    q("kind").textContent = it.k === "gif" && it.f > 1 ? "GIF, " + it.f + " frames" : it.k.toUpperCase();
    if (q("m")) MONTHS.forEach((m, i) => q("m").appendChild(new Option(m, i + 1)));
    const withChange = (p, c) => Object.assign({}, p, c, c.name === undefined ? {} : { n: c.name });
    // What the panel has, with the changes on their way on top.
    const shown = () => libWaiting.filter((w) => w.id === id).reduce((p, w) => withChange(p, w.change(p)), it);
    const latest = () => (it = (L && L.items.find((x) => x.id === id)) || it);
    const sync = () => {
      latest();
      const p = shown();
      if (document.activeElement !== q("n")) q("n").value = p.n;
      for (const x of rules) setOn(q("r" + x.bit), !!(libRules(p) & x.bit), "aria-checked");
      q("none").hidden = !!(libRules(p) & ((L && L.rules) || 0));
      if (q("t")) {
        q("trow").hidden = !(libRules(p) & 8);
        if (document.activeElement !== q("t")) q("t").value = libClock(p.t || 0);
      }
      if (!q("m")) return;
      q("drow").hidden = !(libRules(p) & 16);
      const m = p.m || new Date().getMonth() + 1;
      q("m").value = String(m);
      const days = [31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31][m - 1];
      q("d").textContent = "";
      for (let i = 1; i <= days; i++) q("d").appendChild(new Option(i, i));
      q("d").value = String(Math.min(days, p.d || new Date().getDate()));
    };
    // The list, but no longer than an answer gets: a panel that has gone
    // doesn't hold the changes in line, and a late list still shows.
    const readFor = () => Promise.race([libLoad(), new Promise((go) => setTimeout(go, ANSWER_MS))]);
    // A change shows at the tap. The panel takes all the rules as one number,
    // so changes go one at a time, each worked out from what the panel kept
    // of the ones before: a second tap that beats the first one's answer
    // leaves it alone. One the panel didn't take goes back to what it has. A
    // saved one is kept even when the list doesn't come back after it.
    const save = (change) => {
      const mine = { id, change };
      libWaiting.push(mine);
      sync();
      libLine = libLine.catch(() => {}).then(async () => {
        if (!libWaiting.includes(mine)) return;
        if (libUnsure.has(id)) await readFor();
        if (!libWaiting.includes(mine)) return;
        if (libUnsure.has(id)) {
          libWaiting = libWaiting.filter((w) => w !== mine);
          libSync();
          toast(NO_ANSWER);
          return;
        }
        const c = change(latest(), true);  // true: this is the one that is sent
        const why = await libSet(id, c);
        libSaves++;
        if (!why) Object.assign(latest(), withChange({}, c));
        // Nothing to say about a picture deleted meanwhile.
        if (libWaiting.includes(mine)) toast(why || "Saved");
        // With no answer the panel may have it all the same, so the next change
        // waits for the list, and isn't sent without one.
        if (why === NO_ANSWER) { libUnsure.add(id); await readFor(); }
        libWaiting = libWaiting.filter((w) => w !== mine);
        libSync();
        if (why !== NO_ANSWER) libLoad();
      });
    };
    q("n").onchange = () => {
      const n = q("n").value.trim();
      if (!n || n === shown().n) { q("n").value = shown().n; return; }
      save(() => ({ name: n }));
    };
    q("n").onkeydown = (ev) => { if (ev.key === "Enter") q("n").blur(); };
    for (const x of rules) {
      q("r" + x.bit).onclick = () => {
        const on = !(libRules(shown()) & x.bit);
        const now = new Date();  // the day of the tap: the change may wait past midnight
        let at;  // A time of day's first time: see below
        save((p, sending) => {
          const r = on ? libRules(p) | x.bit : libRules(p) & ~x.bit;
          // A time of day starts a minute from now until another time is picked
          // (midnight is 0, as is no time yet), so the owner sees it come up.
          // Late in a minute it is the one after: the panel looks at each
          // minute once, and the save could land after the next has begun.
          // By the panel's clock: its zone may be one picked by hand. Read at
          // the tap for the sheet to show, and once more as the save goes out:
          // it may wait behind earlier saves, and a minute from the tap could
          // be past by then. Kept between the two, so the sheet's time holds
          // still while the owner looks at it.
          if (x.bit === 8 && on && !p.t) {
            if (sending || at === undefined) { const c = libPanelClock(new Date()); at = (c.h * 60 + c.m + (c.s >= 50 ? 2 : 1)) % 1440; }
            return { r, t: at };
          }
          // On a date starts on today until another day is picked.
          if (x.bit !== 16 || !on || p.d) return { r };
          return { r, m: now.getMonth() + 1, d: now.getDate() };
        });
      };
    }
    if (q("t")) {
      // Some browsers say "change" at each edit that leaves a whole time, so
      // the save waits a second for the typing to end, and leaving the box
      // sends it at once.
      let tWait = 0;
      const tBack = () => { q("t").value = libClock(shown().t || 0); };
      const tSend = () => {
        clearTimeout(tWait);
        tWait = 0;
        const [h, m] = q("t").value.split(":").map(Number);
        // A cleared box is no time: back to the one it has.
        if (!(h >= 0 && m >= 0)) return tBack();
        if (h * 60 + m !== (shown().t || 0)) save(() => ({ t: h * 60 + m }));
      };
      q("t").onchange = () => { clearTimeout(tWait); tWait = setTimeout(tSend, 1000); };
      // Left with nothing to send and no save on its way: a time the panel
      // refused while the box had the focus goes back to the saved one.
      q("t").onblur = () => { if (tWait) tSend(); else if (!libWaiting.length) tBack(); };
      q("t").onkeydown = (ev) => { if (ev.key === "Enter") q("t").blur(); };
    }
    if (q("m")) {
      q("m").onchange = () => {
        const days = [31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31][Number(q("m").value) - 1];
        const picked = { m: Number(q("m").value), d: Math.min(days, Number(q("d").value)) };
        save(() => picked);
      };
      q("d").onchange = () => {
        const picked = { m: Number(q("m").value), d: Number(q("d").value) };
        save(() => picked);
      };
    }
    q("play").onclick = async () => {
      const j = await libPost("play=" + id);
      if (!j.error) putUp("picture", 10);
      toast(j.error || "Showing on the panel");
    };
    q("del").onclick = async () => {
      if (!confirm("Delete " + it.n + " from the panel?")) return;
      const j = await libPost("delete=" + id);
      if (j.error && !j.late) { toast(j.error); return; }
      libForget([id]);
      toast(j.late ? LATE : "Deleted");
      q("n").value = it.n;
      close();
      libLoad(j.late ? 2 : 0);
    };
    libSync = sync;
    sync();
    q("x").focus();
  };
  // The biggest picture this panel shows: its shape, within the library's limit.
  const libFit = () => [Math.min(L.w || 128, 64 * ((S && S.panels) || 2)), Math.min(L.h || 64, 64 * ((S && S.rows) || 1))];
  // A file into the library. A GIF that fits the panel goes as it is; a
  // still picture is fitted to the panel here and sent as a PNG; a video
  // clip opens the clip sheet, which makes it a GIF.
  const libAdd = async (f) => {
    const [maxW, maxH] = libFit();
    // Cut by whole characters: half an emoji can't go in an address.
    const name = [...f.name.replace(/\.[^.]*$/, "")].slice(0, 31).join("") || "Picture";
    // A dropped file can come with no type (a .mov or .mkv on some computers); its ending says.
    if (/^video\//.test(f.type) || (!f.type && /\.(mp4|m4v|mov|webm|mkv|avi|3gp)$/i.test(f.name))) { libNote(""); clipSheet(f, name); return; }
    let body = f;
    if (f.type === "image/gif") {
      const head = new Uint8Array(await f.slice(0, 10).arrayBuffer());
      const w = head[6] | (head[7] << 8), h = head[8] | (head[9] << 8);
      if (w > maxW || h > maxH) { libNote("That GIF is " + w + " by " + h + " pixels. A GIF can be up to " + maxW + " by " + maxH + "; resize it first."); return; }
    } else {
      try {
        // A PNG that already fits goes as it is, so pixel art stays exact.
        const fits = f.type === "image/png" && await new Promise((ok) => {
          const u = URL.createObjectURL(f);
          const i = new Image();
          i.onload = () => { URL.revokeObjectURL(u); ok(i.naturalWidth <= maxW && i.naturalHeight <= maxH); };
          i.onerror = () => { URL.revokeObjectURL(u); ok(false); };
          i.src = u;
        });
        if (!fits) body = await fitPicture(f, maxW, maxH);
      } catch (_) {
        libNote("That file isn't a picture the browser can open.");
        return;
      }
    }
    if (body.size > L.max) { libNote("That file is " + Math.round(body.size / 1024) + " KB. A picture can be up to " + Math.round(L.max / 1048576) + " MB."); return; }
    libSend(name, body);
  };
  // Sends one picture and says how it will come up; false when the panel refused it.
  const libSend = async (name, body, note = libNote) => {
    note("Sending...");
    const j = await libPost(qs({ name }), body);
    if (j.late) { note(LATE); libLoad(2); return false; }
    if (j.error) { note("Not added: " + j.error); return false; }
    note("");
    // S is null until the panel's state first reads.
    const card = ((S && S.cards) || []).find((c) => c.id === "picture");
    toast(S && rotNoCard()
      ? "Added " + name + ". Put it in your list on Home to show it."
      : S && msgHolds()
      ? "Added " + name + ", but the message card holds the board between games, so it won't come up yet."
      : card && !card.on
        ? "Added " + name + ". Turn on Show between games to give it a turn."
        : L && L.items.some((it) => libRules(it) & (L.rules || 1) & 32)
          ? "Added " + name + ". It waits while a picture is pinned as the idle screen. Tap it to show it now."
          : "Added " + name + ". It takes turns between games. Tap it to show it now.");
    libLoad();
    return true;
  };

  // ---- video clips: a few seconds of a video, made into a GIF here --------------
  // The panel can't read video, so the page draws the clip a frame at a time
  // from a <video>, cuts the colors to one table of 256 for the whole clip
  // and writes a GIF at the panel's size. No dithering: its dots crawl from
  // frame to frame on LEDs.
  const CLIP_FPS = 10;  // a frame every 10 hundredths of a second, the GIF delay
  const CLIP_LENS = [1, 2, 3, 4, 5, 6, 8, 10];  // seconds the owner can pick
  // One table of up to 256 colors for every frame, by median cut over colors
  // counted at 5 bits a channel. Returns the table (r, g, b in a row) and
  // each 15-bit color's index in it.
  const clipColors = (frames) => {
    const count = new Uint32Array(32768);
    for (const f of frames) for (let i = 0; i < f.length; i += 4) count[((f[i] >> 3) << 10) | ((f[i + 1] >> 3) << 5) | (f[i + 2] >> 3)]++;
    const all = [];
    for (let c = 0; c < 32768; c++) if (count[c]) all.push(c);
    const part = (c, k) => (c >> (10 - 5 * k)) & 31;
    const boxes = [all];
    while (boxes.length < 256) {
      // Split the box that spans most on one channel, weighted by how many
      // pixels it holds, at the pixel count's middle.
      let pick = -1, along = 0, most = 0;
      boxes.forEach((b, i) => {
        if (b.length < 2) return;
        let px = 0;
        for (const c of b) px += count[c];
        for (let k = 0; k < 3; k++) {
          let lo = 31, hi = 0;
          for (const c of b) { const v = part(c, k); if (v < lo) lo = v; if (v > hi) hi = v; }
          if ((hi - lo) * px > most) { most = (hi - lo) * px; pick = i; along = k; }
        }
      });
      if (pick < 0) break;
      const b = boxes[pick].sort((x, y) => part(x, along) - part(y, along));
      let half = 0, at = 0;
      for (const c of b) half += count[c];
      half /= 2;
      for (let seen = 0; at < b.length - 1 && seen + count[b[at]] <= half; at++) seen += count[b[at]];
      // A cut between two colors of the same value would leave a box with
      // no width on that channel to split again; move it to a change.
      while (at > 0 && part(b[at - 1], along) === part(b[at], along)) at--;
      if (at === 0) at = b.findIndex((c) => part(c, along) !== part(b[0], along));
      boxes.splice(pick, 1, b.slice(0, at), b.slice(at));
    }
    const table = new Uint8Array(768), index = new Uint8Array(32768);
    boxes.forEach((b, i) => {
      let px = 0, r = 0, g = 0, bl = 0;
      for (const c of b) { const n = count[c]; px += n; r += part(c, 0) * n; g += part(c, 1) * n; bl += part(c, 2) * n; index[c] = i; }
      // 5-bit averages back to 8 bits, 31 to 255.
      table.set([r, g, bl].map((v) => Math.round((v / px) * 255 / 31)), i * 3);
    });
    return [table, index];
  };
  // A frame's color indexes as GIF LZW data in sub-blocks, 8-bit codes.
  const clipLzw = (px, out) => {
    out.push(8);
    const bytes = [];
    let acc = 0, bits = 0, size = 9, next = 258, dict = new Map();
    const put = (code) => {
      acc |= code << bits;
      for (bits += size; bits >= 8; bits -= 8) { bytes.push(acc & 255); acc >>>= 8; }
    };
    put(256);
    let cur = px[0];
    for (let i = 1; i < px.length; i++) {
      const k = px[i], key = (cur << 8) | k, hit = dict.get(key);
      if (hit !== undefined) { cur = hit; continue; }
      put(cur);
      if (next === 4096) {
        put(256);
        size = 9; next = 258; dict = new Map();
      } else {
        if (next >= 1 << size) size++;
        dict.set(key, next++);
      }
      cur = k;
    }
    put(cur);
    // A decoder adds a table entry for that last code too, and reads the
    // end code one bit wider when the entry fills the table to the next width.
    if (next === 1 << size && size < 12) size++;
    put(257);
    if (bits > 0) bytes.push(acc & 255);
    for (let i = 0; i < bytes.length; i += 255) {
      const n = Math.min(255, bytes.length - i);
      out.push(n);
      for (let j = 0; j < n; j++) out.push(bytes[i + j]);
    }
    out.push(0);
  };
  // RGBA frames of w x h as a looping GIF, delay in hundredths of a second.
  // A frame the same as the one before only makes that one last longer.
  const clipGif = (frames, w, h, delay) => {
    const [table, index] = clipColors(frames);
    const shown = [];
    for (const f of frames) {
      const px = new Uint8Array(w * h);
      for (let i = 0; i < px.length; i++) px[i] = index[((f[i * 4] >> 3) << 10) | ((f[i * 4 + 1] >> 3) << 5) | (f[i * 4 + 2] >> 3)];
      const last = shown[shown.length - 1];
      if (last && last.px.every((v, i) => v === px[i])) last.delay += delay;
      else shown.push({ px, delay });
    }
    const le = (v) => [v & 255, v >> 8];
    const out = [...new TextEncoder().encode("GIF89a"), ...le(w), ...le(h), 0xf7, 0, 0, ...table,
      0x21, 0xff, 11, ...new TextEncoder().encode("NETSCAPE2.0"), 3, 1, 0, 0, 0];
    for (const f of shown) {
      out.push(0x21, 0xf9, 4, 4, ...le(f.delay), 0, 0, 0x2c, 0, 0, 0, 0, ...le(w), ...le(h), 0);
      clipLzw(f.px, out);
    }
    out.push(0x3b);
    return { blob: new Blob([new Uint8Array(out)], { type: "image/gif" }), frames: shown.length };
  };
  // Waits for the video to show time t; a browser that never says gives up after 3 s.
  const clipSeek = (v, t) => new Promise((ok) => {
    const done = () => { clearTimeout(wait); v.removeEventListener("seeked", done); ok(); };
    const wait = setTimeout(done, 3000);
    v.addEventListener("seeked", done);
    v.currentTime = t;
  });
  // Calls grab() for each of n times a tenth of a second apart from `from`,
  // with the picture for that time drawn by draw(), and resolves when done or
  // when stop() turns true. A frame stands for the times up to half a step
  // before and after it; in a longer gap, as a screen recording has while
  // nothing moves, the frame before it stays up. Plays the clip and takes
  // frames as they show, which costs the clip's own length; a seek per frame
  // decodes from the last key frame every time (about half a second a frame for
  // a 1080p clip in Chrome), so it is only for a browser that can't say when a
  // frame shows, a play that stalls, or a tab that isn't showing.
  const clipFrames = async (v, from, n, draw, grab, stop) => {
    await clipSeek(v, from);
    draw();
    let i = 0;
    // A tab that isn't showing gets no frames while its video plays on, so the
    // picture drawn would go stale: the seeks below make the GIF there.
    if (v.requestVideoFrameCallback && !document.hidden) {
      await new Promise((ok) => {
        let at = v.currentTime, quiet = 0, past = false, over = false;
        const end = () => { over = true; clearInterval(watch); document.removeEventListener("visibilitychange", end); v.pause(); ok(); };
        document.addEventListener("visibilitychange", end);
        // No frame shows while the video stands still, so a look every tenth
        // of a second does what a frame would: stops for a newer GIF, and
        // tells a play that stalled from one that is only still. Played muted,
        // a phone may still refuse; then the video's time stays where it is,
        // 4 s here, and the seeks below take over.
        const watch = setInterval(() => {
          if (stop()) { end(); return; }
          // Played to its end or past the last time wanted: no frame is left
          // to come, so the one drawn is the picture for the times left. One
          // look later, since a frame's callback can come after its time.
          if (v.ended || v.currentTime > from + (n - 0.5) / CLIP_FPS) {
            if (past) { for (; i < n; i++) grab(i / n); end(); }
            past = true;
          } else if (v.currentTime !== at) { at = v.currentTime; quiet = 0; }
          else if (++quiet >= 40) end();
        }, 100);
        const shown = (_, meta) => {
          // The seeks below show frames too, after a play that stalled.
          if (over) return;
          if (stop()) { end(); return; }
          // The frame before is still the one drawn. Every frame is drawn, grabbed
          // or not, since a gap may follow it.
          for (; i < n && from + i / CLIP_FPS < meta.mediaTime - 0.5 / CLIP_FPS; i++) grab(i / n);
          draw();
          for (; i < n && from + i / CLIP_FPS <= meta.mediaTime + 0.5 / CLIP_FPS; i++) grab(i / n);
          if (i >= n || v.ended) end();
          else v.requestVideoFrameCallback(shown);
        };
        v.requestVideoFrameCallback(shown);
        v.play().catch(end);
      });
    }
    for (; i < n && !stop() && from + i / CLIP_FPS < v.duration; i++) {
      await clipSeek(v, from + i / CLIP_FPS);
      if (!stop()) { draw(); grab(i / n); }
    }
  };
  // The clip sheet: where the clip starts, how long it runs and whether it
  // fills the screen, the GIF as the panel will show it, and Add.
  const clipSheet = async (file, name) => {
    const ar = $("#libGrid").style.getPropertyValue("--ar") || "2/1";
    const [sh, close, q] = libLayer("Video clip", `<div class="lhead"><h3>Video clip</h3><button class="btn" data-x>Cancel</button></div>
      <div class="libimg big" style="--ar:${ar}"><img alt="The GIF as the panel will show it" data-gif></div>
      <p class="hint" data-info>Opening the clip...</p>
      <p class="hint" data-upright hidden>This video is upright and your panel is wide, so only part of it shows, or it has black sides. A video taken sideways fits better.</p>
      <label class="fl">Starts at <span data-at>0.0 s</span><input type="range" class="cliprange" min="0" max="0" step="0.1" value="0" data-start></label>
      <label class="fl">Length<select class="field" data-len>${CLIP_LENS.map((s) => `<option value="${s}">${s} s</option>`).join("")}</select></label>
      <div class="ctl"><label>Fill the screen<small>Crops the clip to the panel's shape. Off, all of it shows, with black at the sides.</small></label><button class="sw" role="switch" aria-checked="false" aria-label="Fill the screen" data-fill></button></div>
      <div class="actions"><button class="btn primary" data-add disabled>Add to panel</button></div>`);
    const info = (t) => { q("info").textContent = t; };
    const v = el("video");
    v.muted = true;
    v.playsInline = true;
    v.preload = "auto";
    const url = URL.createObjectURL(file);
    let made = null, turn = 0, gifUrl = "";  // turn: the newest make() asked for
    const gone = () => !sh.isConnected;
    const shut = () => { turn++; close(); URL.revokeObjectURL(url); if (gifUrl) URL.revokeObjectURL(gifUrl); v.removeAttribute("src"); v.load(); };
    q("x").onclick = shut;
    sh.onclick = (ev) => { if (ev.target === sh) shut(); };
    sh.onkeydown = (ev) => { if (ev.key === "Escape") shut(); };
    q("x").focus();
    const opened = await new Promise((ok) => {
      v.onloadedmetadata = () => ok(true);
      v.onerror = () => ok(false);
      v.src = url;
    });
    if (gone()) return;
    if (!opened || !v.videoWidth) { info("This browser can't play that clip. Try another browser, or save it as an MP4."); return; }
    // Some phones load no frame until the video has played; muted, it may.
    await v.play().then(() => v.pause(), () => {});
    // A recording that doesn't say its length learns it at its end.
    if (!isFinite(v.duration)) await clipSeek(v, 1e7);
    const dur = isFinite(v.duration) ? v.duration : 0;
    const len = CLIP_LENS.filter((s) => s <= Math.max(1, Math.ceil(dur)));
    q("len").innerHTML = len.map((s) => `<option value="${s}">${s} s</option>`).join("");
    q("len").value = String(Math.min(3, len[len.length - 1]));
    // One GIF at a time: one being made stops within a tenth of a second, or
    // at its next seek, when a newer one is asked for, and the newer one
    // starts after it.
    let busy = Promise.resolve(), wait = 0;
    // A change drops the GIF made before it and stops one being made, so Add
    // can't send the old one.
    const stale = () => {
      clearTimeout(wait);
      made = null;
      q("add").disabled = true;
      info("Making the GIF...");
      return ++turn;
    };
    const make = () => {
      const mine = stale();
      busy = busy.then(() => (mine === turn ? build(mine) : null)).catch(() => info("Couldn't make a GIF of that clip."));
    };
    const build = async (mine) => {
      const secs = +q("len").value;
      const from = Math.min(+q("start").value, Math.max(0, dur - secs));
      q("start").max = String(Math.max(0, dur - secs).toFixed(1));
      q("at").textContent = from.toFixed(1) + " s of " + dur.toFixed(1) + " s";
      info("Making the GIF...");
      // Fill crops the middle of the clip to the panel's shape; off, all of
      // the clip is drawn as big as fits, as a still picture is.
      const [maxW, maxH] = libFit();
      const fill = q("fill").classList.contains("on");
      const vw = v.videoWidth, vh = v.videoHeight;  // as it plays, a phone's rotation applied
      q("upright").hidden = !(vh > vw && ((S && S.panels) || 2) > ((S && S.rows) || 1));
      const s = Math.min(maxW / vw, maxH / vh);
      const w = fill ? maxW : Math.max(1, Math.round(vw * s)), h = fill ? maxH : Math.max(1, Math.round(vh * s));
      const cut = fill ? Math.min(vw / maxW, vh / maxH) : 0;
      const [cw, ch] = fill ? [maxW * cut, maxH * cut] : [vw, vh];
      const c = el("canvas");
      c.width = w;
      c.height = h;
      const g = c.getContext("2d", { willReadFrequently: true });
      g.imageSmoothingQuality = "high";
      const frames = [];
      await clipFrames(v, from, Math.max(1, Math.round(Math.min(secs, dur || secs) * CLIP_FPS)), () => {
        g.drawImage(v, (vw - cw) / 2, (vh - ch) / 2, cw, ch, 0, 0, w, h);
      }, (done) => {
        frames.push(g.getImageData(0, 0, w, h).data);
        info("Making the GIF... " + Math.round(done * 100) + "%");
      }, () => mine !== turn);
      if (mine !== turn) return;
      if (!frames.length) { info("This browser can't play that clip. Try another browser, or save it as an MP4."); return; }
      const n = frames.length;
      const gif = clipGif(frames, w, h, 100 / CLIP_FPS);
      if (mine !== turn) return;
      if (gifUrl) URL.revokeObjectURL(gifUrl);
      gifUrl = URL.createObjectURL(gif.blob);
      q("gif").src = gifUrl;
      const kb = Math.round(gif.blob.size / 1024);
      if (gif.blob.size > L.max) {
        info(n / CLIP_FPS + " s makes a GIF of " + kb + " KB, and a picture can be up to " + (L.max >= 1048576 ? Math.round(L.max / 1048576) + " MB" : Math.round(L.max / 1024) + " KB") + ". Pick a shorter length.");
        return;
      }
      made = gif.blob;
      info(w + " by " + h + ", " + n / CLIP_FPS + " s, " + plural(gif.frames, "frame") + ", " + kb + " KB");
      q("add").disabled = false;
    };
    // The slider moves in many small steps: make one GIF when it rests.
    const soon = () => { stale(); wait = setTimeout(make, 300); };
    q("start").oninput = () => { q("at").textContent = (+q("start").value).toFixed(1) + " s of " + dur.toFixed(1) + " s"; soon(); };
    q("len").onchange = make;
    q("fill").onclick = () => {
      const on = !q("fill").classList.contains("on");
      q("fill").classList.toggle("on", on);
      q("fill").setAttribute("aria-checked", String(on));
      make();
    };
    q("add").onclick = async () => {
      if (!made) return;
      q("add").disabled = true;
      if (await libSend(name, made, info)) shut();
      else q("add").disabled = !made;
    };
    make();
  };
  const libRead = libLoad(2);

  // ---- game events: the heads-up and the webhook ---------------------------------
  const evSeen = { pregame: null };
  const EV_LOST = "The panel couldn't save this. It works until the panel restarts, then the old setting is back. Press Save to try again.";
  // The panel answers a save or an action before it does it, so what came of
  // it is in a later state: the first one done() says yes to, null for none.
  const evAfter = async (done) => {
    for (let i = 0; i < 5; i++) {
      await pause(APPLY_MS);
      const doc = await panelNow();
      if (!doc) return null;
      if (done(doc)) return doc;
    }
    return null;
  };
  const evSaved = async (params, words) => {
    // The same address saved again matches before the panel has tried it, so
    // a failed save counts only once it's still there at the last read.
    let took = false, lost = false;
    await evAfter((d) => {
      took = Object.keys(params).every((k) => String(d[k]) === params[k]);
      lost = took && d.hooksaved === false;
      return took && !lost;
    });
    scheduleState(0);  // the line under the address
    toast(lost ? "The panel couldn't save this" : took ? words : "The panel hasn't confirmed this. Check it and save again.");
  };
  const renderEvents = () => {
    // Older firmware sends no events of its own.
    $("#evCard").hidden = S.pregame === undefined;
    if (S.pregame === undefined) return;
    fillBox($("#evHook"), S.hook || "");
    const sel = $("#evPregame");
    const pre = String(S.pregame);
    if (pre !== evSeen.pregame && document.activeElement !== sel) {
      evSeen.pregame = pre;
      // A lead the list lacks (set from the app or a backup) still shows.
      if (![...sel.options].some((o) => o.value === pre)) sel.add(new Option(pre + " minutes", pre));
      sel.value = pre;
    }
    const post = S.hookpost;
    const line = $("#evHookRead");
    const lost = S.hooksaved === false;
    line.hidden = !S.hook && !lost;
    if (lost) line.textContent = EV_LOST;
    else if (!S.hook) return;
    else if (post && post.started === false) line.textContent = "The panel was too low on memory to post the last event, so it's lost. The next event tries again.";
    else if (!post || post.status === undefined) line.textContent = "Nothing posted yet. The next event goes there.";
    else if (post.status === 0) line.textContent = "The last post got no answer. Check the address and that the listener is running.";
    else if (post.status < 200 || post.status >= 300) line.textContent = "The last post got an error (HTTP " + post.status + ").";
    else line.textContent = "Posting fine: " + post.sent + (post.sent === 1 ? " event" : " events") + " delivered" + (post.dropped ? ", " + post.dropped + " never went out." : ".");
  };
  $("#evPregame").onchange = () => {
    const v = $("#evPregame").value;
    evSeen.pregame = null;
    const words = v === "0" ? "No heads-up before the start" : "Heads-up " + $("#evPregame").selectedOptions[0].textContent + " before the start";
    setGD({ pregame: v }).then((ok) => { if (ok) evSaved({ pregame: v }, words); });
  };
  $("#evSave").onclick = () => {
    const url = $("#evHook").value.trim();
    if (url && !/^http:\/\/[^\s/?#:]+\S*$/.test(url)) return toast(/^https:/.test(url) ? "Use plain http://, the panel posts on your home network" : /^http:\/\//.test(url) ? "Put a name or IP address after http://" : "The address starts with http://");
    if (!asciiUrl(url)) return toast(ASCII_URL);
    $("#evHook").value = url;
    saveBoxes([$("#evHook")], { hook: url }).then((ok) => { if (ok) evSaved({ hook: url }, url ? "Events go to that address too" : "Webhook off"); });
  };
  $("#evTest").onclick = () => {
    const n = (t) => (t ? t.n : 0);
    const before = n(S.eventtest);
    doAction("event_test").then(async (ok) => {
      if (!ok) return;
      const doc = await evAfter((d) => n(d.eventtest) !== before);
      if (!doc) return toast("The panel hasn't said whether Home Assistant got it");
      scheduleState(0);  // the line under the address
      const ha = doc.eventtest.ha;
      if (doc.hook) toast(ha ? "Test event sent to Home Assistant, and on its way to your address" : "Home Assistant isn't connected, so only your address gets the test event");
      else toast(ha ? "Test event sent to Home Assistant" : "Not sent: Home Assistant isn't connected");
    });
  };

  // ---- nickname: the header, the tab title and the box ---------------------------
  let pingTitle = "";  // the device's own name, from the event stream
  // ESPHome's own page script names the tab after the device on each of its
  // pings; while there is a nickname the tab keeps it.
  let nickTitle = "";
  new MutationObserver(() => {
    if (nickTitle && document.title !== nickTitle) document.title = nickTitle;
  }).observe(document.head, { childList: true, subtree: true, characterData: true });
  const renderNick = () => {
    const nick = (S && S.nick) || "";
    $("#devname").textContent = $("#minibar").textContent = nick || pingTitle || (S && S.name) || "connecting";
    nickTitle = nick ? nick + " · Game Day Scoreboard" : "";
    const title = nickTitle || pingTitle || "Game Day Scoreboard";
    if (document.title !== title) document.title = title;
    // Older firmware has no nickname.
    $("#nickRow").hidden = !S || S.nick === undefined;
    fillBox($("#nick"), nick);
  };
  // The panel keeps kNickMax bytes (message.h) and cuts a longer name at a
  // letter's edge; the boxes cut it the same way as it's typed, so what
  // shows is what's saved. Setup's name box uses the same rules.
  const NICK_MAX = 32;
  // One space at a time, as the panel saves it. A tab's title never holds two:
  // with two in the name, keeping the title the nickname never ended.
  const nickClean = (v) => panelName(v, NICK_MAX);
  $("#nick").oninput = () => fitBox($("#nick"), NICK_MAX);
  $("#nick").onchange = () => {
    if (nothingKept($("#nick").value)) {
      setBox($("#nick"), S.nick || "");
      return toast(NO_EMOJI);
    }
    const nick = nickClean($("#nick").value);
    $("#nick").value = nick;
    saveBoxes([$("#nick")], { nick }).then((ok) => { if (ok) toast(nick ? "Nickname saved" : "Nickname cleared"); });
  };
  enterResends($("#nick"));

  // ---- the panel's own address (components/gameday/own_address.h) ----------------
  // The panel saves a name only once nothing else on the network answers to it,
  // which takes it about 2 s, so this box has a button and waits for the panel's
  // word. A name it can't have never leaves the page: the panel would skip it.
  const OWN_MAX = 31;  // kAddrMax
  const OWN_WAIT_MS = 12000;
  const ownBox = $("#ownAddr");
  let ownBusy = "";  // the button's word while the panel is at it
  // {ok|warn, text, small}: what the last tap came to. holds(S), for what the
  // panel said, is whether it still does: once the state has agreed with it
  // (met) and then doesn't, the news is older than the state.
  let ownSaid = null;
  let ownRead = "";  // the state's news of a change (ownKey) that typing put away
  const ownClean = (v) => v.trim().toLowerCase().replace(/\.local$/, "");
  // The nearest name the panel takes: "Grandma's Den" -> "grandmas-den".
  const ownNear = (v) => ownClean(v).normalize("NFD").replace(/[\u0300-\u036f'\u2019]/g, "")
    .replace(/[^a-z0-9]+/g, "-").replace(/^-+/, "").slice(0, OWN_MAX).replace(/-+$/, "");
  const ownWrong = (name) => {
    if (/^gameday-[0-9a-f]{6}$/.test(name)) return { warn: true, text: "That's a panel's original address.", small: "Nothing was saved. Pick another name." };
    const text = name.length > OWN_MAX && /^[a-z0-9-]+$/.test(name) ? "Use up to " + OWN_MAX + " letters."
      : !/^[a-z0-9-]+$/.test(name) ? "Use only letters, numbers and hyphens."
      : /^-|-$/.test(name) ? "Start and end with a letter or a number." : "";
    const near = text && ownNear(name);
    return text ? { warn: true, text, small: "Nothing was saved." + (near ? " Try " + near + "." : "") } : null;
  };
  const ownTaken = (name) => ({ warn: true, text: "Something else on your Wi-Fi already uses that name.",
    small: "Nothing was saved. Try " + name.slice(0, OWN_MAX - 2).replace(/-+$/, "") + "-2.",
    holds: (st) => st.addr_try === name && st.addr_note === "taken" });
  const ownUnsaved = () => ({ warn: true, text: "The panel couldn't save that change.", small: "Nothing was changed. Try again.",
    holds: (st) => st.addr_note === "unsaved" });
  // The panel has name, "" for none, and answers to it: "checking" is a saved
  // name it doesn't answer to yet.
  const ownDone = (st, name) => st.addr === name && !st.addr_try && !st.addr_note;
  // What the state says by itself, after a reload or a restored backup too.
  const ownKey = () => S.addr_try || S.addr_note === "unsaved" ? S.addr_note + " " + S.addr_try : "";
  const ownNews = () => ownRead && ownRead === ownKey() ? null : S.addr_note === "unsaved" ? ownUnsaved()
    : S.addr_try ? (S.addr_note === "taken" ? ownTaken(S.addr_try) : { text: "Checking that nothing else uses " + S.addr_try + ".local." })
    : S.addr && S.addr_note === "taken"
      ? { warn: true, text: "Something else on your Wi-Fi is using " + S.addr + ".local.", small: "Use the original address or the IP address. The panel tries yours again every few minutes." }
    : S.addr && S.addr_note === "checking"
      ? { warn: true, text: "The panel isn't answering to " + S.addr + ".local yet.", small: "Use the original address or the IP address." } : null;
  // This page is open at the owner's address, a full stop at its end or not.
  const ownHere = () => !!S && !!S.addr && location.hostname.toLowerCase().replace(/\.$/, "") === S.addr + ".local";
  let ownLeaving = false;  // ownOutcome, or a restore, has the word on where this page goes next
  const ownUrl = (name) => "http://" + name + ".local" + (location.port ? ":" + location.port : "");
  const renderOwn = () => {
    $("#ownRow").hidden = !S || S.addr === undefined;
    if (!S || S.addr === undefined) return;
    fillBox(ownBox, S.addr);
    const typed = ownClean(ownBox.value), off = !!S.addr && (!typed || typed === S.addr);
    const btn = $("#ownSave");
    btn.textContent = ownBusy || (off ? "Remove" : "Save");
    btn.classList.toggle("primary", !off);
    btn.disabled = !!ownBusy || (!typed && !S.addr);
    ownBox.readOnly = !!ownBusy;
    $("#ownIs").hidden = !S.addr;
    $("#ownName").textContent = S.addr ? S.addr + ".local" : "";
    if (ownRead !== ownKey()) ownRead = "";
    if (ownSaid && ownSaid.holds) {
      if (ownSaid.holds(S)) ownSaid.met = true;
      else if (ownSaid.met) ownSaid = null;
    }
    const say = ownBusy === "Checking" ? { text: "Checking that nothing else uses that name." } : ownSaid || ownNews();
    const note = $("#ownNote");
    note.hidden = !say;
    note.className = "ownnote" + (say && say.ok ? " ok" : say && say.warn ? " warn" : "");
    const words = say ? say.text + "|" + (say.small || "") : "";
    if (note.dataset.say === words) return;  // so a screen reader hears it once
    note.dataset.say = words;
    note.textContent = say ? say.text : "";
    if (say && say.small) note.appendChild(el("small", "", say.small));
  };
  // What became of name, from the panel: "ok", "taken", "unsaved", or "" for no
  // word yet.
  // here: this page is open at the address that goes away, where the panel
  // refuses every read once it has. Another page can have taken it away, and
  // name with it, so this panel has to answer at name too: /gameday/panels is
  // what a page at another address may read.
  const ownOutcome = async (name, here) => {
    const end = Date.now() + OWN_WAIT_MS;
    ownLeaving = here;
    let missed = 0;
    while (Date.now() < end) {
      await pause(700);
      try {
        const got = await fetchIn("/gameday/state?_=" + Date.now(), { cache: "no-store" }, async (r) => ({ status: r.status, doc: r.ok ? await r.json() : null }));
        if (here && got.status === 403) {
          if (!name) return "ok";
          const at = await fetchIn(ownUrl(name) + "/gameday/panels?me=1", { cache: "no-store" }, withJson, 2500).catch(() => null);
          if (at && at.ok && at.j.me && at.j.me.name === S.name) return "ok";
          if (++missed === 3) return "";
        }
        if (got.doc && ownDone(got.doc, name)) return "ok";
        if (got.doc && got.doc.addr_note === "unsaved") { ownLeaving = false; return "unsaved"; }
        if (got.doc && got.doc.addr_try === name && got.doc.addr_note === "taken") { ownLeaving = false; return "taken"; }
      } catch (_) { /* a busy panel: asked again */ }
    }
    return "";
  };
  const ownSend = async (name) => {
    const was = S.addr, here = ownHere();
    ownBusy = name ? "Checking" : "Removing";
    ownSaid = null;
    ownRead = "";
    renderOwn();
    const sent = await setGD({ addr: name });
    const end = sent ? await ownOutcome(name, here) : "";
    ownBusy = "";
    // The address this page is open at is gone (or can't be found any more):
    // the same page at one that works.
    if (here && sent && (end === "ok" || !end)) {
      location.replace(ownUrl((end && name) || S.name) + "/" + location.hash);
      return;
    }
    if (end === "ok") {
      setBox(ownBox, name);
      toast(name ? "Address saved" : "Address removed");
      ownSaid = name ? { ok: true, text: "Saved and ready to use.", small: "The original address still works, and the app keeps using it.", holds: (st) => ownDone(st, name) }
        : { text: was + ".local no longer opens this page.", small: "Use one of the addresses below.", holds: (st) => ownDone(st, "") };
    } else if (end === "taken") {
      ownSaid = ownTaken(name);
    } else if (end === "unsaved") {
      ownSaid = ownUnsaved();
    } else if (sent) {
      ownSaid = { warn: true, text: "The panel hasn't answered yet.", small: "Look here again in a minute.", met: true,
        holds: (st) => !ownDone(st, name) && st.addr_note !== "taken" && st.addr_note !== "unsaved" };
    }
    renderOwn();
    fetchState(true);
  };
  ownBox.oninput = () => { ownSaid = null; if (S) { ownRead = ownKey(); renderOwn(); } };
  ownBox.onkeydown = (e) => { if (e.key === "Enter" && !$("#ownSave").disabled && ownClean(ownBox.value) !== S.addr) $("#ownSave").click(); };
  $("#ownSave").onclick = () => {
    if (ownBusy) return;
    const name = ownClean(ownBox.value);
    if (S.addr && (!name || name === S.addr)) return ownSend("");
    ownSaid = ownWrong(name);
    if (ownSaid) return renderOwn();
    ownBox.value = name;
    ownSend(name);
  };

  // ---- panel picker ------------------------------------------------------------
  // Picking a layout restarts the device; the page waits it out.
  // The tiles' set values ("2", "1", "3", "4", "2x2") and their names.
  const PANEL_NAMES = { 2: "128x64", 1: "64x64", 3: "192x64", 4: "256x64", "2x2": "128x128" };
  const BIG_NAMES = { game: "One game, full screen", scores: "Game + other scores" };
  // What a restart promised to show, read back from the panel's state:
  // panels as a tile's value, and the other keys as the state has them.
  const shapeOf = (st) => ((st.rows || 1) > 1 ? st.panels + "x" + st.rows : String(st.panels));
  // The address isn't in this: the panel is still checking it then (checkWant).
  const landedAs = (want) => (st) => Object.keys(want).every((k) => k === "addr" || (k === "panels" ? shapeOf(st) : st[k]) === want[k]);
  // A change the panel restarted for, kept over the reload for this tab and 10
  // minutes: the first state after it says whether the change is there.
  const WANT_KEY = "restartWant";
  const keepWant = (want) => {
    try { sessionStorage.setItem(WANT_KEY, JSON.stringify({ want, at: Date.now() })); } catch (_) {}
  };
  // And from waitAtHome, whose page was at another address, in this one's.
  const wantCarried = new URLSearchParams(location.search).get("want");
  if (wantCarried) {
    try { sessionStorage.setItem(WANT_KEY, wantCarried); } catch (_) {}
    history.replaceState(history.state, "", location.pathname + location.hash);
  }
  let wantChecked = false;
  const checkWant = () => {
    if (wantChecked) return;
    wantChecked = true;
    let w = null;
    try {
      w = JSON.parse(sessionStorage.getItem(WANT_KEY) || "null");
      sessionStorage.removeItem(WANT_KEY);
    } catch (_) {}
    const want = w && Date.now() - w.at < 10 * 60 * 1000 ? w.want : null;
    if (!want) return;
    // Taking the address away needs no look at the network: it's gone or it isn't
    const kept = want.addr === "" && !!S.addr;
    if (!landedAs(want)(S))
      toast("The panel restarted without that change" + (kept ? ", and kept its own address" : "") + ". Try again.");
    else if (kept)
      toast("The panel kept its own address. Remove it under Name and address.");
    else if (want.addr && !ownDone(S, want.addr))
      ownOutcome(want.addr, false).then((end) => {
        if (end === "taken") toast("Something else on your Wi-Fi uses " + want.addr + ".local, so that address wasn't restored.");
        else if (end !== "ok") toast("The restored address isn't working yet. Look under Name and address.");
        fetchState(true);
      });
  };
  let panelSending = false;  // a Panel size change is on its way to the panel
  const renderPanels = () => {
    if (!S || !S.panels) return;
    checkWant();
    const rows = S.rows || 1;
    const cur = shapeOf(S);
    // A 128x64 owner never needs the 64x64 wording, so these hints show only
    // on a panel set to one 64x64.
    document.querySelectorAll(".only64").forEach((n) => (n.hidden = cur !== "1"));
    // Layout and Serpentine are for the bigger sizes only, and
    // Serpentine for two rows only: firmware from before them sends neither.
    // Three in a row (192x64) always shows the game and a column of other
    // scores, so it has no Layout.
    const bigger = rows > 1 || S.panels >= 4;
    const hasBig = bigger && typeof S.big === "string";
    const hasSerp = rows > 1 && typeof S.serpentine === "boolean";
    $("#bigShowsRow").hidden = !hasBig;
    $("#serpRow").hidden = !hasSerp;
    $("#bigRows").hidden = !hasBig && !hasSerp;
    $("#panelsHint").textContent = "Two 64x64 side by side count as 128x64. Changing " + (hasBig || hasSerp ? "any of these" : "it") + " restarts the panel.";
    const all = () => document.querySelectorAll("#matrixCard .panelpick, #serpSw");
    const wait = (on) => all().forEach((x) => (x.disabled = on));
    // Not sending one or waiting on its restart (one that never came
    // included): every choice is open.
    if (!panelSending && !restart) wait(false);
    // One change at a time: each one restarts the panel.
    const change = async (q, want, as) => {
      wait(true);
      panelSending = true;
      const ok = await setGD(q);
      panelSending = false;
      if (!ok) return wait(false);
      toast(as);
      waitForReboot("", as + ". This page reconnects when the panel is back.", want);
      toBoard();
    };
    document.querySelectorAll("#panels .panelpick").forEach((b) => {
      setOn(b, b.dataset.cols === cur, "aria-pressed");
      b.onclick = () => {
        if (b.dataset.cols === cur) return;
        change({ panels: b.dataset.cols }, { panels: b.dataset.cols }, "Restarting as " + PANEL_NAMES[b.dataset.cols]);
      };
    });
    document.querySelectorAll("#bigShowsRow .bigpick").forEach((b) => {
      b.setAttribute("aria-checked", String(b.dataset.big === S.big));
      b.onclick = () => {
        if (b.dataset.big === S.big) return;
        change({ big: b.dataset.big }, { big: b.dataset.big }, "Restarting to show " + BIG_NAMES[b.dataset.big]);
      };
    });
    const serp = $("#serpSw");
    setOn(serp, !!S.serpentine, "aria-checked");
    serp.onclick = () => {
      const on = !S.serpentine;
      change({ serpentine: on ? "1" : "0" }, { serpentine: on }, "Restarting with Serpentine " + (on ? "on" : "off"));
    };
  };

  // ---- settings backup ---------------------------------------------------------
  // GET /gameday/settings is the file; POST takes one back, checked whole on
  // the panel before anything changes. The page ships in the same firmware as
  // the route, so the file is read only for Export. A 404 there (firmware
  // without it) hides the section.
  // The panel takes a backup of up to 20480 bytes (settings_doc.h
  // kSettingsMaxBytes), sent compact. A file can be bigger than that on disk:
  // pages before this one saved it indented.
  const BACKUP_MAX = 20480;
  const BACKUP_FILE_MAX = 65536;
  const backupNote = (t) => { const n = $("#bkNote"); n.textContent = t; n.hidden = !t; };
  const readBackup = async () => {
    try {
      const r = await fetch("/gameday/settings?_=" + Date.now(), { cache: "no-store" });
      // Only a 404 is firmware without it; a 500 is a panel still starting.
      if (r.status === 404) { $("#backup").hidden = true; return null; }
      if (!r.ok) throw new Error("HTTP " + r.status);
      return await r.json();
    } catch (_) {
      return null;
    }
  };
  $("#bkExport").onclick = async () => {
    const doc = await readBackup();
    if (!doc) { toast("Device did not respond. Try again."); return; }
    const day = new Date();
    const pad = (n) => String(n).padStart(2, "0");
    const name = (doc.name || "gameday") + "-settings-" + day.getFullYear() + "-" + pad(day.getMonth() + 1) + "-" + pad(day.getDate()) + ".json";
    const url = URL.createObjectURL(new Blob([JSON.stringify(doc) + "\n"], { type: "application/json" }));
    const a = el("a");
    a.href = url;
    a.download = name;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
    backupNote("Saved " + name + ".");
  };
  $("#bkImport").onclick = () => { $("#bkFile").value = ""; $("#bkFile").click(); };
  $("#bkFile").onchange = async () => {
    const f = $("#bkFile").files[0];
    if (!f) return;
    if (f.size > BACKUP_FILE_MAX) { backupNote("That file is too big to be a settings backup."); return; }
    const text = await f.text();
    let doc;
    try { doc = JSON.parse(text); } catch (_) { doc = null; }
    if (!doc || typeof doc !== "object" || Array.isArray(doc) || !("schema" in doc)) {
      backupNote("That file isn't a settings backup.");
      return;
    }
    const body = JSON.stringify(doc);
    if (new TextEncoder().encode(body).length > BACKUP_MAX) {
      backupNote("That backup is too big for the panel to take.");
      return;
    }
    const other = !!S && doc.name !== S.name;
    const from = other && typeof doc.name === "string" ? " (saved from " + doc.name + ")" : "";
    // Serpentine is how this panel's rows are cabled, so it stays too: named
    // only on a panel of two rows, the one place the page shows it.
    const own = other ? ", and so do this panel's " + (S.addr ? "nickname, own address" : "nickname") + ((S.rows || 1) > 1 ? ", panel size and Serpentine" : " and panel size") : "";
    if (!confirm("Replace this panel's settings with " + f.name + from + "? Wi-Fi networks and the WiZmote pairing stay as they are" + own + ".")) return;
    let r;
    // The panel can refuse a read at the address the backup takes away before
    // its answer here is in, and what comes after that decides where to go.
    ownLeaving = ownHere();
    try {
      r = await fetchIn("/gameday/settings", { method: "POST", headers: { "Content-Type": "application/json" }, body }, withJson, sendMs(body.length));
    } catch (_) {
      // The panel takes the backup before it answers.
      backupNote("The panel didn't answer, so the backup may have been restored. Check the settings, or restore it again.");
      scheduleState(APPLY_MS + 100);
      return;
    } finally {
      ownLeaving = false;
    }
    const j = r.j;
    if (!r.ok) { backupNote("Not restored: " + (j.error || "the panel answered " + r.status + ".") + " Nothing was changed."); return; }
    const left = (j.skipped || []).join(", ");
    const took = (k) => !(j.kept || []).includes(k) && !(j.skipped || []).some((x) => x === k || x.startsWith(k + "="));
    // The panel answers before it has checked a restored address, and stops
    // answering at the one the backup took away.
    const addr = S && S.addr !== undefined && typeof doc.addr === "string" && took("addr") ? ownClean(doc.addr) : null;
    const moves = addr !== null && addr !== S.addr, here = moves && ownHere();
    const kept = (j.kept || []).map((k) => ({ nick: "nickname", addr: "address", panels: "panel size", serpentine: "Serpentine setting" })[k] || k).join(" and ");
    const note = "Restored." + (kept ? " This panel kept its own " + kept + "." : "") +
      (left ? " This panel's firmware doesn't have: " + left + "." : "");
    backupNote(note + (moves && addr && !j.restart ? " Checking its address." : ""));
    if (j.restart) {
      // A restart is for the panel size, Layout or Serpentine: the
      // ones the panel took are read back to tell a save that failed.
      const want = {};
      if (typeof doc.panels === "number" && took("panels")) want.panels = (doc.rows || 1) > 1 ? doc.panels + "x" + doc.rows : String(doc.panels);
      if (typeof doc.big === "string" && took("big")) want.big = doc.big;
      if (typeof doc.serpentine === "boolean" && took("serpentine")) want.serpentine = doc.serpentine;
      const size = want.panels !== undefined && (!S || want.panels !== shapeOf(S));
      if (moves) want.addr = addr;  // "" takes the owner's address away
      if (here) {
        waitAtHome(ownUrl(S.name), "Restarting with the restored " + (size ? "panel size" : "settings") + ". This page opens again at " + S.name + ".local when the panel is back.", want);
        toBoard();
        return;
      }
      waitForReboot("", "Restarting with the restored " + (size ? "panel size" : "settings") + ". This page reconnects when the panel is back.", want);
      toBoard();
      return;
    }
    if (moves) {
      const end = await ownOutcome(addr, here);
      if (here && (end === "ok" || !end)) { location.replace(ownUrl((end && addr) || S.name) + "/" + location.hash); return; }
      backupNote(note + (end === "taken" ? " Something else on your Wi-Fi uses " + addr + ".local, so its address wasn't restored."
        : end === "unsaved" ? (addr ? " The panel couldn't save its address." : " The panel kept its own address. Remove it under Name and address.")
        : !end ? " The panel hasn't confirmed its address yet. Look under Name and address in a minute." : ""));
    }
    toast("Settings restored");
    scheduleState(APPLY_MS + 100);
  };

  // ---- controls --------------------------------------------------------
  const controlDefs = [
    // icon: drawn as a round button (Panel on, Refresh) or before a slider.
    // The panel's light is both: its on/off as the round button, its
    // brightness as a slider shown as a percent. It has the panel's own
    // name, so it is matched by its domain (the only light).
    { domain: "light", into: "#quickCtls", label: "Panel on", icon: "power", slider: { label: "Brightness", icon: "sun" } },
    { name: "Scroll Speed", into: "#panelCtls", label: "Speed" },
    // onValue: the effect controls show only while the panel is on its Effects
    // page, whoever put it there (this page, Home Assistant, or the panel
    // taking the screen back), so it follows the entity's value, not the tap.
    { name: "Select Page", into: "#showCtls", label: "Choose what to show", tiles: true, onValue: (v) => {
      renderPageSetup();
      // The rotation moved on: the state says which row is up.
      if (S && S.rot) scheduleState(400, false);
    } },
    { name: "Effect", into: "#fxCtls", label: "Effect" },
    { name: "Smart board row 1", into: "#sbRows", label: "Row 1", sbRow: true },
    { name: "Smart board row 2", into: "#sbRows", label: "Row 2", sbRow: true },
    { name: "Smart board row 3", into: "#sbRows", label: "Row 3", sbRow: true },
    { name: "Smart board row 4", into: "#sbRows", label: "Row 4", sbRow: true },
    { name: "Effect Palette", into: "#fxCtls", label: "Palette" },
    { name: "Effect Speed", into: "#fxCtls", label: "Speed" },
    { name: "Effect Intensity", into: "#fxCtls", label: "Intensity" },
    { name: "Clear WizMote Pairing", into: "#remoteActions", label: "Unpair remote", danger: true },
    { name: "Refresh Now", into: "#quickActions", label: "Refresh scores", icon: "refresh", word: "Refresh" },
    { name: "Check for Updates", into: "#actions", label: "Check for updates" },
    // INFO at every start; DEBUG while troubleshooting (gameday-common.yaml logger)
    { name: "Log Level", into: "#diagCtls", label: "Log detail" },
    // restart: "" waits for the panel to come back; otherwise the panel
    // restarts into setup and this says why.
    { name: "Reboot", into: "#resetActions", label: "Reboot", say: "Restarts the panel. Keeps everything.", restart: "", ask: true },
    { name: "Reset Wi-Fi", into: "#resetActions", label: "Reset Wi-Fi", say: "Starts Wi-Fi setup for 15 minutes. Keeps the saved networks.", danger: true,
      restart: "The panel is restarting into Wi-Fi setup for 15 minutes. Its settings are kept, and unplugging it and plugging it back in takes it back to the Wi-Fi it already knows." },
    { name: "Factory Reset", into: "#resetActions", label: "Factory reset", say: "Erases every setting, the saved networks and your pictures.", danger: true,
      restart: "The panel is restarting into setup with everything erased." },
  ];
  const built = {};
  const ICONS = {
    power: '<path d="M12 3v9"/><path d="M6.3 6.8a8 8 0 1 0 11.4 0"/>',
    sun: '<circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M2 12h2M20 12h2M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4"/>',
    refresh: '<path d="M20 12a8 8 0 1 1-2.4-5.7"/><path d="M20 4v5h-5"/>',
  };
  const icon = (k) => `<svg class="cico" viewBox="0 0 24 24" aria-hidden="true">${ICONS[k]}</svg>`;

  // A slider row: the value waits while a finger or the mouse holds the
  // thumb, and follows the panel again after that, focused or not.
  const sliderRow = (labelText, iconName, min, max, step, pct, onSet) => {
    const row = el("div", iconName ? "ctl c-" + iconName : "ctl");
    const label = el("label", null, labelText);
    const r = el("input");
    r.id = label.htmlFor = "ctl-" + labelText.toLowerCase().replace(/[^a-z0-9]+/g, "-");
    r.type = "range";
    r.min = min;
    r.max = max;
    r.step = step;
    const val = el("span", "val");
    val.setAttribute("aria-hidden", "true");
    const show = (v) => (val.textContent = pct ? Math.round((v - r.min) / (r.max - r.min) * 100) + "%" : v);
    let dragging = false;
    r.onpointerdown = () => {
      dragging = true;
      const end = () => {
        dragging = false;
        window.removeEventListener("pointerup", end);
        window.removeEventListener("pointercancel", end);
      };
      window.addEventListener("pointerup", end);
      window.addEventListener("pointercancel", end);
    };
    r.oninput = () => show(r.value);
    let known = r.value;  // what the panel last said
    const set = (v) => { if (!dragging) { r.value = v; show(v); } };
    r.onchange = async () => {
      const v = r.value;
      if (!(await onSet(v)) && r.value === v) set(known);
    };
    row.appendChild(label);
    if (iconName) row.insertAdjacentHTML("beforeend", icon(iconName));
    row.appendChild(r);
    row.appendChild(val);
    return { row, set(v) { known = v; set(v); } };
  };

  // The panel's light: on/off as a round button, brightness 1 to 255 as a
  // slider. Moving the slider on a dark panel turns it on, as it does in
  // Home Assistant.
  const buildLight = (def, e, host) => {
    const row = el("div", "ctl c-" + def.icon);
    row.appendChild(el("label", null, def.label));
    const sw = el("button", "sw round");
    sw.setAttribute("role", "switch");
    sw.setAttribute("aria-label", def.label);
    sw.innerHTML = icon(def.icon);
    setOn(sw, false, "aria-checked");
    let known = false;  // what the panel last said
    sw.onclick = async () => {
      const on = !sw.classList.contains("on");
      setOn(sw, on, "aria-checked");
      if (!(await post(e.id, on ? "turn_on" : "turn_off"))) return setOn(sw, known, "aria-checked");
      if (on && nightHolding()) doAction("night_skip").then(() => scheduleState(300));
    };
    row.appendChild(sw);
    host.appendChild(row);
    const level = sliderRow(def.slider.label, def.slider.icon, 1, 255, 1, true, (v) => post(e.id, "turn_on", { brightness: v }));
    host.appendChild(level.row);
    return {
      update(ev) {
        known = ev.state === "ON" || ev.value === true;
        setOn(sw, known, "aria-checked");
        if ($("#board").classList.toggle("asleep", !known) === mirror.shown) mirrorNext(300);
        $("#offTag").hidden = known;
        if (ev.brightness != null) level.set(Math.max(1, ev.brightness));
      },
    };
  };

  // A Smart board row on the Home tab: what the panel shows, in its colors,
  // with an editor that takes plain words and a color, so nobody types tags.
  // A row with several colors shows them all; saving it from here keeps one.
  const SB_SWATCHES = ["ffffff", "ff2020", "ff8000", "ffd000", "20e040", "00e0e0", "3070ff", "a040ff", "ff60c0", "808080"];
  const buildSbRow = (def, e, host) => {
    const row = el("div", "sbedit");
    const head = el("div", "sbhead");
    head.appendChild(el("span", "sbnum", def.label));
    const line = el("div", "sbline");
    head.appendChild(line);
    const edit = el("button", "btn", "Edit");
    head.appendChild(edit);
    row.appendChild(head);

    const form = el("div", "sbform");
    form.hidden = true;
    const text = el("input");
    text.type = "text";
    text.maxLength = 240;
    text.placeholder = "What the row says";
    text.setAttribute("aria-label", def.label + " text");
    const sw = el("div", "sbswatches");
    sw.setAttribute("role", "radiogroup");
    sw.setAttribute("aria-label", def.label + " color");
    const custom = el("input", "sbcustom");
    custom.type = "color";
    custom.setAttribute("aria-label", "Another color");
    let color = "ffffff";
    const pick = (c) => {
      color = c;
      sw.querySelectorAll("button").forEach((b) => b.setAttribute("aria-checked", String(b.dataset.c === c)));
      custom.value = "#" + c;
      text.style.color = "#" + c;
    };
    SB_SWATCHES.forEach((c) => {
      const b = el("button", "sbsw");
      b.type = "button";
      b.dataset.c = c;
      b.style.background = "#" + c;
      b.setAttribute("role", "radio");
      b.setAttribute("aria-label", Object.keys(SB_COLORS).find((k) => SB_COLORS[k] === c) || "#" + c);
      b.onclick = () => pick(c);
      sw.appendChild(b);
    });
    custom.oninput = () => pick(custom.value.slice(1).toLowerCase());
    sw.appendChild(custom);
    const many = el("p", "hint", "This row has more than one color. Saving it here gives it one.");
    const long = el("p", "hint long", "Too long. Shorten it a little.");
    long.setAttribute("role", "alert");
    long.hidden = true;
    text.oninput = () => { long.hidden = true; };
    const acts = el("div", "sbacts");
    const save = el("button", "btn", "Save");
    const clear = el("button", "btn", "Clear row");
    const cancel = el("button", "btn", "Cancel");
    acts.append(save, clear, cancel);
    form.append(el("span", "sbnum", def.label), text, long, sw, many, acts);
    row.appendChild(form);
    host.appendChild(row);

    let raw = "";
    const show = () => {
      const segs = sbParse(raw);
      line.textContent = "";
      line.classList.toggle("empty", !segs);
      if (!segs) line.textContent = "Empty";
      (segs || []).forEach((g) => {
        const s = el("span", null, g.t);
        s.style.color = "#" + g.c;
        line.appendChild(s);
      });
      edit.textContent = segs ? "Edit" : "Add";
      edit.setAttribute("aria-label", (segs ? "Edit " : "Add ") + def.label.toLowerCase());
    };
    const close = () => {
      form.hidden = true;
      head.hidden = false;
      show();
    };
    edit.onclick = () => {
      const segs = sbParse(raw);
      text.value = (segs || []).map((g) => g.t).join("");
      pick(segs ? segs[0].c : "ffffff");
      many.hidden = !segs || segs.length < 2;
      long.hidden = true;
      head.hidden = true;
      form.hidden = false;
      text.focus();
    };
    // A save the panel never got leaves the editor open with what was typed.
    // The panel answers 200 to a row over its 255 bytes and keeps the old one;
    // an accented letter counts as two or three.
    const send = async (value) => {
      long.hidden = new TextEncoder().encode(value).length <= 255;
      if (!long.hidden) return text.focus();
      if (!(await post(e.id, "set", { value }))) return;
      raw = value;
      close();
    };
    save.onclick = () => {
      const t = text.value.trim();
      send(t ? "[#" + color.toUpperCase() + "]" + t : "");
    };
    text.onkeydown = (ev) => {
      if (ev.key === "Enter") save.onclick();
      if (ev.key === "Escape") close();
    };
    clear.onclick = () => send("");
    cancel.onclick = close;
    show();
    // The panel's value waits while the row is being edited.
    return { update(ev) { raw = String(ev.value ?? ev.state ?? ""); if (form.hidden) show(); } };
  };

  // Showing as a tile per page, each with a picture of what the panel draws
  // there (pagePic), in place of a dropdown. The pages come from the
  // entity's options, so a page newer than this list still gets a tile,
  // after the others.
  const PAGE_ORDER = ["Scoreboard", "Clock", "Weather", "Flights", "Effects", "Smart board"];
  const pageTiles = (def, e, host) => {
    host.appendChild(el("div", "pgsub pghead", def.label));
    const grid = el("div", "looktiles pagetiles");
    grid.setAttribute("role", "group");
    grid.setAttribute("aria-label", def.label);
    host.appendChild(grid);
    let known = "";  // what the panel last said
    let shown = "";  // the tile marked, a tap's page until the panel answers
    let opts = [];
    const paint = (v) => {
      shown = v;
      grid.querySelectorAll(".looktile").forEach((t) => {
        const on = t.dataset.page === v;
        t.classList.toggle("on", on);
        t.setAttribute("aria-pressed", on ? "true" : "false");
      });
    };
    const build = (options) => {
      opts = options.slice();
      grid.textContent = "";
      const order = PAGE_ORDER.filter((p) => opts.includes(p)).concat(opts.filter((p) => !PAGE_ORDER.includes(p)));
      for (const p of order) {
        const t = el("button", "looktile");
        t.type = "button";
        t.dataset.page = p;
        const img = el("img");
        img.alt = "";
        img.src = pagePic(p);
        img.dataset.pics = img.src;
        t.append(img, el("span", null, p));
        // A tap the panel never got goes back to what it last said.
        t.onclick = async () => {
          if (p === shown) return;
          paint(p);
          if (!(await post(e.id, "set", { option: p })) && shown === p) paint(known);
        };
        grid.appendChild(t);
      }
      paint(shown);
    };
    build(e.option || []);
    return {
      update(ev) {
        if (ev.option && ev.option.join("\n") !== opts.join("\n")) build(ev.option);
        known = ev.value;
        paint(known);
      },
    };
  };

  const buildControl = (def, e) => {
    const domain = domainOf(e);
    const host = $(def.into);
    if (def.sbRow) return buildSbRow(def, e, host);
    if (domain === "button") {
      const b = el("button", "btn" + (def.danger ? " danger" : ""), def.label);
      if (def.icon) {
        b.className = "btn round";
        b.innerHTML = icon(def.icon);
        if (def.word) b.appendChild(el("span", "", def.word));
        b.setAttribute("aria-label", def.label);
        b.title = def.label;
      }
      b.onclick = async () => {
        if ((def.danger || def.ask) && !confirm(def.label + "?")) return;
        const sent = post(e.id, "press");
        if (def.name === "Check for Updates") { checkForUpdates(b, sent); return; }
        toast(def.label);
        if (def.restart === undefined || !(await sent)) return;
        if (def.restart === "") waitForReboot("", "Restarting. This page reconnects when the panel is back.");
        else intoSetup(def.restart);
        toBoard();
      };
      if (def.say) {
        const row = el("div", "ctl");
        const l = el("div", "lbl", def.label);
        l.appendChild(el("small", null, def.say));
        row.append(l, b);
        host.appendChild(row);
      } else host.appendChild(b);
      return { update() {} };
    }
    if (domain === "light") return buildLight(def, e, host);
    if (def.tiles) return pageTiles(def, e, host);
    const row = el("div", def.icon ? "ctl c-" + def.icon : "ctl");
    const label = el("label", null, def.label);
    const id ="ctl-" + def.name.toLowerCase().replace(/[^a-z0-9]+/g, "-");
    row.appendChild(label);
    if (domain === "switch") {
      const sw = el("button", "sw");
      sw.setAttribute("role", "switch");
      sw.setAttribute("aria-label", def.label);
      if (def.icon) {
        sw.classList.add("round");
        sw.innerHTML = icon(def.icon);
      }
      setOn(sw, false, "aria-checked");
      let known = false;  // what the panel last said
      sw.onclick = async () => {
        const on = !sw.classList.contains("on");
        setOn(sw, on, "aria-checked");
        // A tap the panel never got goes back to what it last said.
        if (!(await post(e.id, on ? "turn_on" : "turn_off"))) return setOn(sw, known, "aria-checked");
        if (def.icon === "power" && on && nightHolding()) doAction("night_skip").then(() => scheduleState(300));
      };
      row.appendChild(sw);
      host.appendChild(row);
      return { update(ev) { known = ev.value === true || ev.state === "ON"; setOn(sw, known, "aria-checked"); } };
    }
    if (domain === "number") {
      const val = el("span", "val");
      val.setAttribute("aria-hidden", "true");
      const r = el("input");
      r.id = label.htmlFor = id;
      r.type = "range";
      r.min = e.min_value ?? 0;
      r.max = e.max_value ?? 100;
      r.step = e.step ?? 1;
      const show = (v) => (val.textContent = def.pct ? Math.round((v - r.min) / (r.max - r.min) * 100) + "%" : v);
      // While a finger or the mouse holds the thumb the panel's value waits;
      // after that the slider follows it again, focused or not.
      let dragging = false;
      r.onpointerdown = () => {
        dragging = true;
        const end = () => {
          dragging = false;
          window.removeEventListener("pointerup", end);
          window.removeEventListener("pointercancel", end);
        };
        window.addEventListener("pointerup", end);
        window.addEventListener("pointercancel", end);
      };
      r.oninput = () => show(r.value);
      let known = r.value;  // what the panel last said
      const set = (v) => { if (!dragging) { r.value = v; show(v); } };
      r.onchange = async () => {
        const v = r.value;
        if (!(await post(e.id, "set", { value: v })) && r.value === v) set(known);
      };
      if (def.icon) row.insertAdjacentHTML("beforeend", icon(def.icon));
      row.appendChild(r);
      row.appendChild(val);
      host.appendChild(row);
      return { update(ev) { known = ev.value; set(known); } };
    }
    if (domain === "text") {
      const t = el("input");
      t.id = label.htmlFor = id;
      t.type = "text";
      t.maxLength = e.max_length ?? 255;
      t.spellcheck = false;
      t.onchange = () => post(e.id, "set", { value: t.value });
      row.appendChild(t);
      host.appendChild(row);
      // The panel's value waits while somebody is typing in the box.
      return { update(ev) { if (document.activeElement !== t) t.value = ev.value ?? ev.state ?? ""; } };
    }
    if (domain === "select") {
      const s = el("select");
      s.id = label.htmlFor = id;
      (e.option || []).forEach((o) => s.appendChild(el("option", null, o)));
      let known = s.value;  // what the panel last said
      s.onchange = async () => {
        const v = s.value;
        if (!(await post(e.id, "set", { option: v })) && s.value === v) s.value = known;
      };
      row.appendChild(s);
      host.appendChild(row);
      return { update(ev) { if (ev.option) { s.innerHTML = ""; ev.option.forEach((o) => s.appendChild(el("option", null, o))); } s.value = known = ev.value; } };
    }
    return { update() {} };
  };

  // ---- today's games (fetched by the browser, not the device) -------------
  const ESPN = "https://site.api.espn.com/apis/site/v2/sports/";
  // failed: ESPN gave no list for the league in that read
  const gamesIn = {};      // league -> {at, failed, list: [{league, id, state, detail, away:{...}, home:{...}}]}
  const teamById = (lg, id) => TEAMS.find((t) => t[0] === lg && t[1] === id);
  // The day the panel reads (scan_day_shift in espn_parse.h) turns over at
  // 4 AM Eastern, so a late West Coast game stays on today's list.
  const scanDate = () => new Date(Date.now() - 9 * 3600000).toISOString().slice(0, 10).replace(/-/g, "");
  const gamesRead = (lg) => !!gamesIn[lg] && Date.now() - gamesIn[lg].at < 60000;
  const espnReached = () => gameLeagues.some((lg) => gamesRead(lg) && !gamesIn[lg].failed);
  // With every league failed the next tab or a reopen asks again. typing: a
  // letter in the search box doesn't.
  const gamesFresh = (lgs, typing) => lgs.every((lg) => gamesRead(lg) && (typing || !gamesIn[lg].failed || espnReached()));
  const gamesOf = (lgs) => {
    const rank = { in: 0, pre: 1, post: 2, off: 3 };
    return lgs.flatMap((lg) => gamesIn[lg].list).sort((a, b) => (rank[a.state] - rank[b.state]) || (a.date < b.date ? -1 : 1));
  };
  // Today's games in lgs, one read a league. Callers while a league's read is
  // out share it. A feed that hangs is given up after 6 seconds, so it can't
  // hold up the others.
  const gamesLoad = {};
  const loadGames = async (lgs, typing) => {
    await Promise.all(lgs.filter((lg) => !gamesFresh([lg], typing))
      .map((lg) => gamesLoad[lg] || (gamesLoad[lg] = fetchGames(lg).finally(() => { delete gamesLoad[lg]; }))));
    return gamesOf(lgs);
  };
  const fetchGames = async (lg) => {
    const out = [];
    let failed = false;
    const ctl = new AbortController();
    const timer = setTimeout(() => ctl.abort(), 6000);
    try {
      const r = await fetch(`${ESPN}${LEAGUES[lg].path}/scoreboard?${LEAGUES[lg].scan}dates=${scanDate()}`, { signal: ctl.signal });
      if (!r.ok) throw new Error("HTTP " + r.status);
      const j = await r.json();
      for (const ev of j.events || []) {
        const c = ev.competitions?.[0];
        if (!c) continue;
        // Not a two-team game (a golf leaderboard, say): no sides to show.
        if (!(c.competitors || []).some((k) => k.homeAway)) continue;
        const side = (ha) => {
          const x = c.competitors.find((k) => k.homeAway === ha) || {};
          return { id: Number(x.team?.id), abbr: x.team?.abbreviation || "", score: x.score || "0", name: x.team?.shortDisplayName || x.team?.displayName || "" };
        };
        const type = ev.status?.type || {};
        // "off": ended without being completed, so postponed, canceled or suspended
        const state = type.state === "post" && type.completed === false ? "off" : type.state || "pre";
        out.push({ league: lg, id: ev.id, state, detail: type.shortDetail || "", away: side("away"), home: side("home"), date: ev.date });
      }
    } catch (_) { failed = true; }  // one league failing should not hide the others
    clearTimeout(timer);
    gamesIn[lg] = { at: Date.now(), failed, list: out };
  };
  // The browser reads this list, so the panel's own words for an ESPN outage
  // don't fit. lgs: the leagues the tab shows.
  const gamesNote = (lgs) => {
    const out = lgs.filter((lg) => gamesIn[lg] && gamesIn[lg].failed);
    if (!out.length) return null;
    return el("div", "none", espnReached() ? `Couldn't load ${out.map((lg) => LEAGUES[lg].tab).join(", ")}. Try again in a moment.`
      : "This device couldn't reach ESPN. Try again in a moment.");
  };
  // What On now reads by itself: the leagues of the favorites and of Live
  // games, which with nothing picked are the panel's own list.
  const followed = () => {
    const mine = realFavKeys().map(keyLeague).concat(liveKeys());
    const out = gameLeagues.filter((lg) => mine.includes(lg));
    return out.length ? out : gameLeagues;
  };
  let gamesAll = false;    // every league was asked for; until the chooser opens again
  let gamesSeq = 0;        // the newest draw of On now, the only one that finishes

  const renderGames = async (typing) => {
    const tiles = $("#tiles");
    tiles.className = "games";
    tiles.innerHTML = "";
    tiles.appendChild(el("div", "none", "Loading today's games"));
    const seq = ++gamesSeq;
    const lgs = gamesAll ? gameLeagues : followed();
    const list = await loadGames(lgs, typing);
    if (league !== "now" || seq !== gamesSeq) return;  // the user moved on while we were loading
    tiles.innerHTML = "";
    if (lgs.length < gameLeagues.length) {
      const row = el("div", "gwhich");
      row.appendChild(el("span", null, "Games in " + (lgs.length > 4 ? leagueCount(lgs) : andJoin(lgs.map(liveName)))));
      const all = el("button", "linkbtn", "Show every league");
      all.onclick = () => {
        gamesAll = true;
        renderGames();
        tabOf("now").focus({ preventScroll: true });
      };
      row.appendChild(all);
      tiles.appendChild(row);
    }
    const q = searchText($("#q").value);
    const shown = list.filter((g) => !q || searchText(g.away.name + " " + g.home.name + " " + g.away.abbr + " " + g.home.abbr).includes(q));
    // The box says every team, so one that isn't playing today still turns up:
    // the other teams that match, from every league, under the games.
    const teams = q ? searchTeams(q).filter((t) => !shown.some((g) => g.league === t[0] && [g.away.id, g.home.id].includes(t[1]))) : [];
    const note = gamesNote(lgs);
    if (note) tiles.appendChild(note);
    if (!shown.length && !teams.length) {
      if (list.length || !note) tiles.appendChild(el("div", "none", list.length ? "No game matches" : "No games today"));
      return;
    }
    let lastState = null;
    for (const g of shown) {
      if (g.state !== lastState) {
        lastState = g.state;
        tiles.appendChild(el("div", "gh", GAME_HEADING[g.state] || "Final"));
      }
      tiles.appendChild(gameCard(g));
    }
    if (!teams.length) return;
    tiles.appendChild(el("div", "gh", "Teams"));
    const grid = el("div", "tiles");
    for (const t of teams) grid.appendChild(teamTile(t));
    tiles.appendChild(grid);
  };
  const GAME_HEADING = { in: "Live now", pre: "Later today", post: "Final", off: "Postponed or canceled" };
  // One game: a button per side that adds or takes out that team.
  const gameCard = (g) => {
    const card = el("div", "game" + (g.state === "in" ? " live" : ""));
    const mkSide = (s) => {
      const t = teamById(g.league, s.id);
      const b = el("button", "side" + (t && favKeys.includes(keyOf(t)) ? " on" : ""));
      b.disabled = !t;
      b.title = t ? t[3] : "Not in the team list";
      if (t) {
        b.dataset.key = keyOf(t);
        b.setAttribute("aria-pressed", String(favKeys.includes(keyOf(t))));
      }
      const img = el("img");
      img.loading = "lazy";
      img.src = logoUrl(g.league, s.id, s.abbr);
      img.alt = "";
      b.appendChild(img);
      const txt = el("div", "st");
      txt.appendChild(el("div", "n", s.name));
      txt.appendChild(el("div", "a", s.abbr));
      b.appendChild(txt);
      b.appendChild(el("div", "sc", g.state === "pre" || g.state === "off" ? "" : String(s.score)));
      b.onclick = () => {
        if (t) toggleFav(t);
      };
      return b;
    };
    card.appendChild(mkSide(g.away));
    const mid = el("div", "gm");
    mid.appendChild(el("div", "at", "@"));
    mid.appendChild(el("div", "det", g.detail));
    card.appendChild(mid);
    card.appendChild(mkSide(g.home));
    return card;
  };
  // Fold finals and postponed games shut so the team list stays near the top on a busy day
  const leagueGames = (slot, list) => {
    const note = gamesNote([league]);
    if (note) slot.appendChild(note);
    const mine = list.filter((g) => g.league === league);
    if (!mine.length && !note) return;
    for (const state of ["in", "pre", "post", "off"]) {
      const group = mine.filter((g) => g.state === state);
      if (!group.length) continue;
      if (state === "in" || state === "pre") {
        slot.appendChild(el("div", "gh", GAME_HEADING[state]));
        for (const g of group) slot.appendChild(gameCard(g));
        continue;
      }
      const fold = el("details", "gfold");
      fold.appendChild(el("summary", "gh", GAME_HEADING[state] + " (" + group.length + ")"));
      const inner = el("div", "games");
      for (const g of group) inner.appendChild(gameCard(g));
      fold.appendChild(inner);
      slot.appendChild(fold);
    }
    slot.appendChild(el("div", "gh", "Teams"));
  };

  // ---- team chooser ------------------------------------------------------
  // The picker edits the favorites and stays open: favorites show checked,
  // a line counts them, Done closes.
  // After a favorites change, mark the tiles in place so the list keeps its scroll.
  const markPicked = () => {
    showTabs();
    document.querySelectorAll("#tiles [data-key]").forEach((b) => {
      const on = realFavKeys().includes(b.dataset.key);
      b.classList.toggle("on", on);
      b.setAttribute("aria-pressed", String(on));
    });
    renderFavCount();
  };
  const renderFavCount = () => {
    const line = $("#favCount");
    line.hidden = false;
    line.textContent = favKeys.length + " of " + favMax() + " favorites";
  };
  let league = "now";      // the tab: a league, "now" or "more", the list of sports
  let sportsBox = null;    // that list, one per opening, so its open rows stay open
  // Typed text and team names compare in this form, so "st louis" finds St. Louis
  // and "hawaii" finds Hawai'i: lower case, no accents, periods or apostrophes
  // (straight, curly, okina, backtick), a hyphen as a space. The phone apps use
  // the same rule.
  const searchText = (s) => s.normalize("NFD").replace(/[\u0300-\u036f.'`\u2018\u2019\u02bb\u02bc]/g, "").replace(/-/g, " ").toLowerCase().trim();
  // Name or abbreviation, in every league; q has been through searchText.
  const searchTeams = (q) => TEAMS.filter((t) => searchText(t[3] + " " + t[2]).includes(q));
  // One team's tile: logo, name, league and abbreviation; a tap adds or takes it out.
  const teamTile = (t) => {
    const on = realFavKeys().includes(keyOf(t));
    const tile = el("button", "tile" + (on ? " on" : ""));
    tile.dataset.key = keyOf(t);
    tile.setAttribute("aria-pressed", String(on));
    const img = el("img");
    img.loading = "lazy";
    img.src = logoUrl(t[0], t[1], t[2]);
    img.alt = "";
    tile.appendChild(img);
    tile.appendChild(el("div", "n", t[3]));
    tile.appendChild(el("div", "a", lgInfo(t[0]).prefix + " · " + t[2]));
    tile.onclick = () => toggleFav(t);
    return tile;
  };
  // A golf tour's picker: no team tiles. The search box looks golfers up by
  // name with ESPN's own search, any tour, and empty it lists the golfers
  // already followed on this tour. A tap follows a golfer or stops.
  let golfSearchSeq = 0;
  let golfSearchTimer = 0;
  const golferTile = (key, name, tour) => {
    const on = favKeys.includes(key);
    const tile = el("button", "tile" + (on ? " on" : ""));
    tile.dataset.key = key;
    tile.setAttribute("aria-pressed", String(on));
    tile.appendChild(el("div", "n", name));
    tile.appendChild(el("div", "a", LEAGUES[tour].name));
    tile.onclick = () => {
      if (favKeys.includes(key)) {
        dropFav(key).then((ok) => { if (ok) toast("Stopped following " + name); });
        return;
      }
      addFav(key, name.replace(/[,;]/g, ""))
        .then((ok) => { if (ok) toast("Following " + name); });
    };
    return tile;
  };
  const renderGolfTiles = () => {
    const tiles = $("#tiles");
    tiles.className = "tiles";
    tiles.innerHTML = "";
    const q = $("#q").value.trim();
    clearTimeout(golfSearchTimer);
    const seq = ++golfSearchSeq;
    if (q.length < 3) {
      const mine = favKeys.filter((k) => k.split(":")[0] === league);
      tiles.appendChild(el("p", "hint", mine.length
        ? "The golfers you follow on the " + LEAGUES[league].name + ". Search above to add more; each is pinned on their tour's leaderboard wherever they stand."
        : "Search above for a golfer by name. A golfer you follow is pinned on their tour's leaderboard wherever they stand."));
      for (const key of mine) tiles.appendChild(golferTile(key, golferName(key), league));
      return;
    }
    tiles.appendChild(el("p", "hint", "Searching ESPN..."));
    golfSearchTimer = setTimeout(() => {
      fetch(ESPN_COMMON + "search?type=player&sport=golf&limit=" + SEARCH_MAX + "&query=" + encodeURIComponent(q))
        .then((r) => (r.ok ? r.json() : Promise.reject(new Error(String(r.status)))))
        .then((j) => {
          if (seq !== golfSearchSeq) return;
          const items = j.items || [];
          const found = items.filter((it) => it.sport === "golf" && LEAGUES[it.league] && LEAGUES[it.league].golf && it.id && it.displayName);
          tiles.innerHTML = "";
          if (items.length >= SEARCH_MAX) tiles.appendChild(el("p", "hint", "More golfers match than ESPN sends at once. Type more of the name to find others."));
          else if (!found.length) return tiles.appendChild(el("div", "none", "No golfer on the " + andJoin(pickLeagues.filter((lg) => isGolf(lg[0])).map((lg) => lg[1]), " or ") + " matches"));
          for (const it of found) tiles.appendChild(golferTile(it.league + ":" + Number(it.id), it.displayName, it.league));
        })
        .catch(() => {
          if (seq !== golfSearchSeq) return;
          tiles.innerHTML = "";
          tiles.appendChild(el("div", "none", "Couldn't reach ESPN's search. Try again in a moment."));
        });
    }, 300);
  };
  const renderTiles = (typing) => {
    if (league === "now") return renderGames(typing);
    if (isGolf(league)) return renderGolfTiles();
    const q = searchText($("#q").value);
    const tiles = $("#tiles");
    tiles.innerHTML = "";
    if (q) {
      tiles.className = "tiles";
      const found = searchTeams(q);
      if (!found.length) tiles.appendChild(el("div", "none", "No team matches"));
      for (const t of found) tiles.appendChild(teamTile(t));
      return;
    }
    if (league === "more") {
      tiles.className = "";
      tiles.appendChild(sportsBox);
      return;
    }
    // Show the teams at once, so a slow ESPN read can't hold them up.
    // Today's games go in above them when the list arrives.
    tiles.className = "games";
    const slot = el("div", "gslot");
    const grid = el("div", "tiles");
    for (const t of TEAMS.filter((t) => t[0] === league)) grid.appendChild(teamTile(t));
    tiles.appendChild(slot);
    tiles.appendChild(grid);
    const lg = league;
    if (gamesFresh([lg])) return leagueGames(slot, gamesOf([lg]));
    loadGames([lg]).then((list) => {
      if (league === lg && slot.isConnected && !slot.firstChild) leagueGames(slot, list);
    });
  };
  $("#favAdd").onclick = () => openPicker();
  $("#favStart").onclick = () => openPicker();
  const openPicker = () => {
    if (!settingsRead()) return stillReading();
    // On the first favorite's league, or On now while a game is live. It
    // opens at once; today's games in the leagues followed, when they come,
    // move it to On now unless a tab or a search was picked meanwhile. With no
    // favorite it opens on the list of sports and stays there.
    const mine = realFavKeys().map(keyLeague).find(tabOf);
    const live = (list) => list.some((g) => g.state === "in");
    const lgs = followed();
    const opened = !mine ? "more" : gamesFresh(lgs) && live(gamesOf(lgs)) ? "now" : mine;
    gamesAll = false;
    tabButtons.forEach((b) => { b.hidden = b.dataset.lg !== "now"; });
    sportsBox = sportList(pickLeagues, (it) => {
      const b = el("button", "chip", it[1]);
      b.dataset.lg = it[0];
      b.onclick = () => { showTab(it[0]); tabOf(it[0]).focus(); };
      return b;
    });
    $("#modal").classList.add("open");
    renderFavCount();
    showTab(opened);
    setTimeout(() => $("#q").focus(), 50);
    if (opened === mine) loadGames(lgs).then((list) => {
      if (league === opened && !$("#q").value.trim() && $("#modal").classList.contains("open") && live(list)) showTab("now");
    });
  };
  // A tab per league, all built once. The ones on show: On now, the leagues of
  // the favorites, any opened from the list of sports, and More leagues, that list.
  const tabButtons = [["now", "On now"], ...pickLeagues, ["more", "More leagues"]].map(([lg, name]) => {
    const b = el("button", null, name);
    b.dataset.lg = lg;
    b.setAttribute("role", "tab");
    b.setAttribute("aria-controls", "tiles");
    $(".tabs").appendChild(b);
    return b;
  });
  const tabOf = (lg) => tabButtons.find((b) => b.dataset.lg === lg);
  // A tab that shows stays until the chooser closes, so none goes from under a
  // finger. With nothing picked or opened yet the sports are all there is, and
  // More leagues, the way back to them, waits for something to come back from.
  // Only the chosen tab is in the Tab order; the arrow keys move between tabs.
  const showTabs = () => {
    const mine = realFavKeys().map(keyLeague);
    const more = tabOf("more");
    for (const b of tabButtons) if (b !== more && (b.dataset.lg === league || mine.includes(b.dataset.lg))) b.hidden = false;
    if (league !== "more" || tabButtons.some((b) => !b.hidden && b.dataset.lg !== "now")) more.hidden = false;
    for (const b of tabButtons) {
      setOn(b, b.dataset.lg === league, "aria-selected");
      b.tabIndex = b.dataset.lg === (more.hidden ? "now" : league) ? 0 : -1;
    }
  };
  const showTab = (lg) => {
    league = lg;
    showTabs();
    const q = $("#q");
    q.value = "";
    q.placeholder = isGolf(lg) ? "Search golfers" : "Search every team";
    q.setAttribute("aria-label", q.placeholder);
    renderTiles();
    tabOf(lg).scrollIntoView({ block: "nearest" });
    $("#modal .sheet").scrollTop = 0;
  };
  tabButtons.forEach((b) => {
    b.onclick = () => showTab(b.dataset.lg);
    b.onkeydown = (ev) => {
      const on = tabButtons.filter((t) => !t.hidden);
      const i = on.indexOf(b);
      const n = on.length;
      const j = { ArrowRight: i + 1, ArrowLeft: i - 1 + n, Home: 0, End: n - 1 }[ev.key];
      if (j === undefined) return;
      ev.preventDefault();
      on[j % n].focus();
      showTab(on[j % n].dataset.lg);
    };
  });
  $("#q").oninput = () => renderTiles(true);
  const closePicker = () => $("#modal").classList.remove("open");
  $("#close").onclick = closePicker;
  $("#modal").onclick = (ev) => { if (ev.target.id === "modal") closePicker(); };
  // Escape closes only the chooser: setup, which can open it, listens for
  // Escape on the document after this and would close too.
  document.addEventListener("keydown", (ev) => {
    if (ev.key !== "Escape" || !$("#modal").classList.contains("open")) return;
    closePicker();
    ev.stopImmediatePropagation();
  });

  // ---- timezone suggestion from the browser --------------------------------
  // Browsers report an IANA zone; the device's list carries one IANA name per
  // entry plus a few common aliases here. Same-zone cities all map to the
  // same POSIX rule, so a near match is still the right choice. Every alias
  // points at a zone in the list, and every US zone, by its older names too
  // (Chrome says America/Indianapolis), at one that keeps the same time
  // (tests/test_parse.cpp checks both).
  const TZ_ALIASES = {
    "America/Detroit": "America/New_York", "America/Toronto": "America/New_York", "America/Indiana/Indianapolis": "America/New_York",
    "America/Kentucky/Louisville": "America/New_York", "America/Montreal": "America/New_York", "America/Nassau": "America/New_York",
    "America/Indianapolis": "America/New_York", "America/Louisville": "America/New_York", "America/Fort_Wayne": "America/New_York",
    "America/Indiana/Marengo": "America/New_York", "America/Indiana/Petersburg": "America/New_York", "America/Indiana/Vevay": "America/New_York",
    "America/Indiana/Vincennes": "America/New_York", "America/Indiana/Winamac": "America/New_York", "America/Kentucky/Monticello": "America/New_York",
    "US/Eastern": "America/New_York", "US/East-Indiana": "America/New_York", "US/Michigan": "America/New_York", "EST5EDT": "America/New_York",
    "America/Indiana/Knox": "America/Chicago", "America/Menominee": "America/Chicago",
    "America/North_Dakota/Center": "America/Chicago", "America/Matamoros": "America/Chicago", "America/Ojinaga": "America/Chicago",
    "America/North_Dakota/Beulah": "America/Chicago", "America/North_Dakota/New_Salem": "America/Chicago",
    "America/Indiana/Tell_City": "America/Chicago", "America/Knox_IN": "America/Chicago",
    "US/Central": "America/Chicago", "US/Indiana-Starke": "America/Chicago", "CST6CDT": "America/Chicago",
    "America/Boise": "America/Denver", "America/Ciudad_Juarez": "America/Denver",
    "America/Shiprock": "America/Denver", "Navajo": "America/Denver", "US/Mountain": "America/Denver", "MST7MDT": "America/Denver",
    "US/Arizona": "America/Phoenix", "MST": "America/Phoenix",
    "America/Tijuana": "America/Los_Angeles",
    "US/Pacific": "America/Los_Angeles", "PST8PDT": "America/Los_Angeles",
    "America/Juneau": "America/Anchorage", "America/Sitka": "America/Anchorage", "America/Nome": "America/Anchorage",
    "America/Metlakatla": "America/Anchorage", "America/Yakutat": "America/Anchorage", "US/Alaska": "America/Anchorage",
    "US/Hawaii": "Pacific/Honolulu", "HST": "Pacific/Honolulu",
    "America/Dawson_Creek": "America/Vancouver", "America/Fort_Nelson": "America/Vancouver", "America/Creston": "America/Vancouver",
    "America/Whitehorse": "America/Vancouver", "America/Dawson": "America/Vancouver",
    "America/Regina": "America/Edmonton", "America/Swift_Current": "America/Edmonton",
    "America/Inuvik": "America/Edmonton", "America/Yellowknife": "America/Edmonton",
    "America/Rainy_River": "America/Winnipeg",
    "Canada/Pacific": "America/Vancouver", "Canada/Yukon": "America/Vancouver", "Canada/Mountain": "America/Edmonton",
    "Canada/Saskatchewan": "America/Edmonton", "Canada/Central": "America/Winnipeg",
    "Europe/Dublin": "Europe/London", "Europe/Paris": "Europe/Berlin", "Europe/Madrid": "Europe/Berlin", "Europe/Rome": "Europe/Berlin",
    "Europe/Amsterdam": "Europe/Berlin", "Europe/Brussels": "Europe/Berlin", "Europe/Vienna": "Europe/Berlin", "Europe/Zurich": "Europe/Berlin",
    "Europe/Stockholm": "Europe/Berlin", "Europe/Oslo": "Europe/Berlin", "Europe/Copenhagen": "Europe/Berlin", "Europe/Warsaw": "Europe/Berlin",
    "Europe/Prague": "Europe/Berlin", "Europe/Budapest": "Europe/Berlin",
    "Australia/Melbourne": "Australia/Sydney", "Australia/Hobart": "Australia/Sydney", "Australia/Canberra": "Australia/Sydney",
  };
  const browserZoneName = () => {
    let iana = "";
    try { iana = Intl.DateTimeFormat().resolvedOptions().timeZone || ""; } catch (_) {}
    if (!iana) return null;
    const target = TZ_ALIASES[iana] || iana;
    const hit = TZS.find((z) => z[1] === target);
    return hit ? hit[0] : null;
  };
  // The panel follows the browser's zone unless someone picked one by hand.
  // The Time card is a single line; the dropdown only appears on request.
  // tzApplied: the browser's zone was sent (or is on its way) this visit.
  let tzApplied = false;
  // A zone the panel didn't take goes again on a read after this long. The
  // read right after a failed post comes within a second, and going again on
  // that one would toast a failure every second while the panel says no.
  const TZ_RETRY_MS = 5000;
  const tzsel = $("#tzsel");
  TZS.forEach((z, i) => { const o = el("option", null, z[0]); o.value = String(i); tzsel.appendChild(o); });
  tzsel.onchange = () => { setGD({ tzauto: 0, tz: tzsel.value }); $("#tzpick").hidden = true; };
  // Built once and updated in place, like the Live games chips: every state
  // read redraws the line, and a rebuilt button would take keyboard focus with it.
  const tzName = el("b");
  const tzNote = el("span", "muted");
  const tzLink = el("button", "linkbtn lnk");
  // Reads the state at tap time, not as it was when the line was drawn.
  tzLink.onclick = () => {
    const pick = $("#tzpick");
    if (!S || S.tz_auto || !browserZoneName()) { pick.hidden = !pick.hidden; return; }
    tzApplied = false;
    setGD({ tzauto: 1 });
    pick.hidden = true;
  };
  const renderTime = () => {
    if (!S) return;
    const cur = S.tz_name || "";
    const auto = !!S.tz_auto;
    const mine = browserZoneName();
    const mineIdx = mine ? TZS.findIndex((z) => z[0] === mine) : -1;
    const line = $("#tzline");
    if (document.activeElement !== tzsel) tzsel.value = String(S.tz);
    if (tzName.parentNode !== line) line.replaceChildren(tzName, tzNote, tzLink);
    tzName.textContent = cur || "Not set";
    if (auto) {
      tzNote.textContent = mine ? " · set from this browser" : " · this browser's zone is not in the list";
      tzLink.textContent = "choose manually";
      if (mine && mine !== cur && mineIdx >= 0 && !tzApplied) {
        tzApplied = true;
        setGD({ tz: mineIdx }).then((ok) => {
          if (ok) toast("Timezone set to " + mine + " from this browser");
          else setTimeout(() => { tzApplied = false; }, TZ_RETRY_MS);
        });
      }
    } else {
      tzNote.textContent = " · chosen by hand";
      tzLink.textContent = mine ? "follow this browser (" + mine + ")" : "change";
    }
  };

  // ---- up next + splash (from the state document) -------------------------------
  // tbd: ESPN has no kickoff time yet and "kick" is midnight Eastern of the
  // game's day, so show that day in Eastern time and no clock.
  const kickLabel = (epoch, tbd) => {
    const d = new Date(epoch * 1000);
    const opts = { weekday: "short", month: "short", day: "numeric" };
    if (tbd) return d.toLocaleDateString([], { ...opts, timeZone: "America/New_York" }) + " TBD";
    const day = d.toLocaleDateString([], opts);
    const time = d.toLocaleTimeString([], { hour: "numeric", minute: "2-digit" });
    return day + " " + time;
  };
  // Favorite teams mode: one row per favorite, both logos, state or kickoff.
  const renderFavNext = (box) => {
    const list = (S.next || []).filter((n) => n.t && n.t.id);
    box.hidden = !list.length;
    const host = $("#upnextList");
    host.innerHTML = "";
    for (const n of list) {
      // A favorite outside the playlist being played only shows near its kickoff.
      // slot is the favorite's place counted from 1; a playlist counts from 0.
      // A sport row plays its sport's favorites.
      const out = playingSport() ? sportOf(n.t.l) !== playingSport()
        : playingList() && playingList().f.length && !playingList().f.includes(n.slot - 1);
      const row = el("div", "un fav" + (n.slot === S.shown ? " shown" : "") + (out ? " out" : ""));
      const img = el("img");
      img.loading = "lazy";
      img.alt = "";
      img.src = logoUrl(n.t.l, n.t.id, n.t.abbr);
      row.appendChild(img);
      const txt = el("div", "ut");
      const name = n.t.abbr + (n.oa ? " vs " + n.oa : "");
      txt.appendChild(el("div", "n", name));
      let when = n.none ? "No game scheduled" : "Not checked yet";
      if (n.s === "IN") when = n.ts + " - " + n.os + (n.detail ? " · " + n.detail : "");
      else if (n.s === "POST") when = endedAs(n) === "Final" ? "Final " + n.ts + " - " + n.os : endedAs(n);
      else if (n.s === "PRE") when = kickLabel(n.kick, n.tbd) + (n.tv ? " · " + n.tv : "");
      txt.appendChild(el("div", "w", when));
      row.appendChild(txt);
      host.appendChild(row);
    }
  };
  const renderUpNext = () => {
    const box = $("#upnext");
    if (S && (S.mode || 0) === 4) { renderFavNext(box); return; }
    box.hidden = true;
  };
  let lastSplashKey = "";
  let splashTimer = null;
  const renderSplash = () => {
    if (!S || !S.splash) return;
    // One splash per score change: the same text with the same score is a repeat.
    const key = S.splash + "|" + (game ? game.ts + "-" + game.os : "");
    if (key === lastSplashKey) return;
    lastSplashKey = key;
    const n = $("#splash");
    n.textContent = S.splash;
    n.style.background = "#" + (S.splash_color && S.splash_color !== "000000" ? S.splash_color : "1d4ed8");
    n.classList.add("on");
    clearTimeout(splashTimer);
    splashTimer = setTimeout(() => n.classList.remove("on"), 3000);
  };

  // The Help shape Game Day box's details line, set up with the box below.
  let ideaRefresh = () => {};
  // ---- whose problem is it ----------------------------------------------
  // Nothing from ESPN since the panel started.
  const noneYet = () => !!S && S.espn_kb === 0;
  // Each step on the way from the panel to the scores: ok true, false, or
  // null while there's nothing to go on.
  const checks = () => {
    const w = (S && S.wx) || {};
    const t = S && S.trouble, wt = w.trouble;
    const wxBad = !!wt || (!!w.place && w.read !== undefined && w.read !== 200 && w.read !== -1 && !w.held);
    // Before ESPN's first answer, a forecast is proof that the internet works.
    const wxGood = w.read === 200 && w.read_s < 1800;
    // With no text under its headline, the panel hasn't checked the internet yet.
    const offline = [t, wt].find((x) => x && x.s === "offline");
    const link = !S ? "" : S.captive ? "wifi" : offline ? "internet" : t ? (t.text ? "espn" : "unsure") : "";
    const up = connected && !downSince;
    const past = link === "wifi" || link === "internet";
    // stale_s counts from the start until the first score, so it can't say this.
    const unread = !link && noneYet();
    const list = [
      { name: "Wi-Fi", ok: link !== "wifi", text: link === "wifi" ? "This Wi-Fi needs a sign-in. Use a home network or a hotspot." : S && S.wifi && S.wifi.weak ? "Connected, but the signal is weak." : "Connected." },
      { name: "Internet", ok: link === "wifi" || link === "unsure" || (unread && !wxGood) ? null : link !== "internet", text: link === "wifi" ? "Waiting for Wi-Fi." : link === "internet" ? offline.text || "The panel can't get online. Check your router." : link === "unsure" || (unread && !wxGood) ? "Can't tell yet." : "Working." },
      { name: "Scores from ESPN", say: unread ? "Not read yet" : "", ok: past || unread ? null : link !== "espn" && link !== "unsure", text: past ? "Waiting for the internet." : link === "espn" || link === "unsure" ? "ESPN isn't answering. The panel keeps trying." : unread ? "Waiting for the first answer." : S && S.stale_s !== undefined && game && game.s !== "NOT_FOUND" ? "Read " + ago(S.stale_s) + "." : "Working." },
    ];
    if (S && S.town) list.push({ name: "Weather", ok: past || (w.read_s === undefined && !wxBad) ? null : !wxBad, say: past ? "" : "Not read yet", text: past ? "Waiting for the internet." : wxBad ? "The weather service isn't answering. The panel keeps trying." : w.read_s !== undefined ? "Read " + ago(w.read_s) + "." : "Read when it's on screen." });
    if (!up) return [{ name: "The panel", ok: false, text: "It isn't answering. Check that it's plugged in and on the same Wi-Fi as you." }];
    return list;
  };
  const renderTrouble = () => {
    const list = checks();
    const wt = S && S.wx && S.wx.trouble;
    // The panel's own words (trouble.h). The forecast alone counts only while
    // the Weather page is up.
    const t = !S || !connected || downSince ? null
      : S.captive ? { head: "Wi-Fi needs a sign-in", text: "Use a home network or a hotspot." }
      : S.trouble || (wt && (wt.s === "offline" || entValue("Select Page") === "Weather") ? wt : null);
    $("#trouble").hidden = !t;
    if (t) { $("#troubleName").textContent = t.head; $("#troubleText").textContent = t.text || "The panel keeps trying."; }
    const host = $("#checkList");
    const sig = JSON.stringify(list);
    if (host.dataset.sig === sig) return;
    host.dataset.sig = sig;
    host.textContent = "";
    for (const c of list) {
      const row = el("div", "ctl checkrow " + (c.ok === false ? "bad" : c.ok ? "good" : "wait"));
      const l = el("div", "lbl", c.name);
      l.appendChild(el("small", null, c.text));
      row.append(l, el("span", "val", c.ok === false ? "Problem" : c.ok ? "OK" : c.say || "Not sure"));
      host.appendChild(row);
    }
  };
  $("#troubleGo").onclick = () => go("device/check");

  // ---- the picture's parts -----------------------------------------------
  // Tap a part of the live picture to open what changes it. The same parts
  // are buttons under it, for a keyboard, a screen reader and anyone who
  // doesn't guess that the picture can be tapped (PAGE.parts).
  // The panel doesn't say when a message or a picture covers its screen, so
  // the page knows of the ones it put up itself.
  const over = { what: "", until: 0, timer: 0 };
  const putUp = (what, secs) => {
    clearTimeout(over.timer);
    over.what = what;
    over.until = Date.now() + secs * 1000;
    over.timer = secs ? setTimeout(rowsSoon, secs * 1000 + 50) : 0;
    mirrorNext(300);
    rowsSoon();
  };
  const whatsUp = () => {
    if ($("#board").classList.contains("asleep")) return "off";
    if (over.what && Date.now() < over.until) return over.what;
    if (S.keep && S.keep.on) return "keep";
    if (rotPicUp()) return "picture";
    const page = entValue("Select Page");
    if (page && page !== "Scoreboard") return page;
    if (S.f1 && S.f1.on) return "race";
    if (S.golfpage && S.golfpage.on) return "golf";
    if (S.ufc && S.ufc.on) return "fight";
    if (!game || game.s === "NOT_FOUND") return "none";
    if (game.s !== "IN") return "next";
    // More than one game shows only while more than one is on.
    const on = String(S.mode) === "4" ? (S.next || []).filter((n) => n.s === "IN").length : 2;
    // The saved Layout counts only on a size that has one.
    const beside = S.big === "scores" && ((S.rows || 1) > 1 || S.panels >= 4);
    return ((S.games || 1) > 1 || beside) && on > 1 ? "games" : "game";
  };
  // The live picture in words, for a screen reader.
  const UP_WORDS = { keep: "the game you're keeping", message: "your message", picture: "a picture", race: "F1", golf: "golf", fight: "UFC", off: "nothing, its screen is off" };
  // The frames show once a visit: a page that's hidden and back would replay them.
  $("#parts").onanimationend = () => $("#parts").classList.remove("intro");
  let partsSig = "";
  const drawParts = () => {
    const up = whatsUp();
    const said = "On your panel: " + (UP_WORDS[up] || (up === "none" ? $("#msg").textContent
      : up === "game" || up === "games" || up === "next" ? [game.ta + " " + game.ts, game.oa + " " + game.os, $("#clock").textContent].join(", ") : up));
    if (mirrorCanvas.getAttribute("aria-label") !== said) mirrorCanvas.setAttribute("aria-label", said);
    const list = (PAGE.parts[up] || []).map(([at, name, areas]) => {
      const mine = at === "mine", live = mine && String(S.mode) !== "4";
      const to = at === "keep" ? at : movedTo(mine ? (live ? "teams/live" : "teams/favorites") : at);
      return { to, areas, name: name || (mine ? (live ? "Leagues" : "Your teams") : ROWS[to].r.name), icon: at === "keep" ? "keep" : ROWS[to].r.icon };
    }).filter((p) => p.to === "keep" || rowUp(ROWS[p.to]));
    const size = mirror.w + "x" + mirror.h;
    const sig = JSON.stringify([size, list]);
    if (sig === partsSig) return;
    partsSig = sig;
    const spots = PAGE.areas[size] || PAGE.areas["128x64"];
    const bar = $("#partbar"), glass = $("#parts"), focus = document.activeElement && document.activeElement.id;
    bar.textContent = glass.textContent = "";
    // An area whose page this panel lacks opens the first part's.
    const spare = up === "game" ? ["score", "clock", "field", "line"].filter((k) => !list.some((p) => p.areas.split(" ").includes(k))) : [];
    list.forEach((p, i) => {
      const b = el("button", "partbtn");
      b.id = "part-" + p.to.replace("/", "-");
      b.innerHTML = ico(p.icon) + "<span></span>";
      b.lastChild.textContent = p.name;
      b.onclick = () => (p.to === "keep" ? keepOpen() : go(p.to));
      const names = p.areas.split(" ").concat(i ? [] : spare);
      const boxes = names.flatMap((k) => (k === "all" ? [[0, 0, 100, 100]] : spots[k] || [])).map(([x, y, w, h]) => {
        // The thin line at the bottom takes a finger just under the picture too.
        const a = el("div", "part" + (h < 14 && y + h === 100 ? " low" : ""));
        a.title = p.name;
        a.style.cssText = `left:${x}%;top:${y}%;width:${w}%;height:${h}%`;
        // Back finds the button by the focus (go).
        a.onclick = () => { b.focus({ preventScroll: true }); b.click(); };
        glass.appendChild(a);
        return a;
      });
      const light = (on) => () => [b, ...boxes].forEach((n) => n.classList.toggle("lit", on));
      for (const n of [b, ...boxes]) { n.onpointerenter = light(true); n.onpointerleave = light(false); }
      bar.appendChild(b);
      if (b.id === focus) b.focus({ preventScroll: true });
    });
  };

  // ---- Home's rows and buttons -------------------------------------------
  const SCREEN_ROW = { Clock: "display/clock", Weather: "display/weather", Flights: "display/flights", Effects: "display/effects", "Smart board": "display/board" };
  const screenRow = jumpRow($("#showMore"), "", "", null);
  const takeJump = jumpRow($("#showMore"), "When your team plays", "teams/play", null);
  const follow = [
    jumpRow($("#followMore"), "Your teams", "teams/favorites", "teams/favorites"),
    jumpRow($("#followMore"), "Leagues", "teams/live", "teams/live"),
    jumpRow($("#followMore"), "Games at once", "display/games", "display/games"),
  ];
  const drawHome = () => {
    if (!S) return;
    drawParts();
    renderTrouble();
    const page = entValue("Select Page");
    const at = SCREEN_ROW[page];
    // Not while the list goes round: the row would come and go with each turn
    const turns = $("#showCard").classList.contains("turns");
    screenRow.b.hidden = !at || turns || !rowUp(ROWS[movedTo(at)]);
    if (at) {
      screenRow.b.querySelector(".rn").textContent = page + " settings";
      screenRow.b.onclick = () => go(at);
    }
    takeJump.b.hidden = S.takeover === undefined || !(page === "Weather" || page === "Flights" || rotOn());
    takeJump.b.querySelector(".rv").textContent = S.takeover ? "The game takes over" : turns ? "Your list goes on" : "This stays up";
    const live = String(S.mode) !== "4";
    follow[0].b.hidden = live;
    follow[1].b.hidden = !live;
    follow[2].b.hidden = !rowUp(ROWS[movedTo("display/games")]);
    $("#followMore").hidden = $("#sportsHome").hidden;
    for (const f of follow) f.b.querySelector(".rv").textContent = NOW[f.now]();
    $("#upBox").hidden = $("#upnext").hidden;
    $("#doMsg").hidden = S.msg === undefined;
    $("#doPic").hidden = S.pics === undefined && !libOn();
    // Only the picture library can put one up right away.
    $("#doPic b").textContent = libOn() ? "Show a picture" : "Add a picture";
    $("#doPic small").textContent = libOn() ? PAGE.doNow.find((b) => b.id === "doPic").say : "Takes a turn between games";
    $("#doCeleb").hidden = S.celebrate === 0;
    $("#keepOpen").hidden = !S.keep;
    $("#doCard").hidden = [...doGrid.children].every((b) => b.hidden);
    $("#celebMore").hidden = S.celebrate === 0;
  };
  $("#doMsg").onclick = () => go("board/message");
  $("#doPic").onclick = () => go(libOn() ? "pictures" : "display/pictures");
  $("#doCeleb").onclick = () => $("#celebTry").click();
  $("#keepBack").onclick = () => $("#keepOpen").click();

  const renderAll = () => {
    ideaRefresh();
    renderBoard();
    renderUpNext();
    renderSplash();
    renderMode();
    renderSettings();
    renderNight();
    renderWake();
    renderPanels();
    renderTime();
    if (S && S.name) $("#hostname").textContent = S.name + ".local";
    renderNick();
    renderOwn();
    renderData();
    renderHealth();
    renderWifi();
    renderFxLists();
    renderWizard();
    segs.forEach((paint) => paint());
    drawHome();
    drawRows();
    if (finding) freshFind();
  };

  const renderData = () => {
    const kb = S && S.espn_kb;
    if (kb == null) { $("#espnData").textContent = ""; return; }
    const size = kb < 1000 ? kb + " KB" : (kb / 1000).toFixed(kb < 100000 ? 1 : 0) + " MB";
    const reads = S.espn_reads || 0;
    $("#espnData").textContent = size + " in " + reads + (reads === 1 ? " read" : " reads");
  };

  // The health block (components/gameday/health.h). Firmware before it sends
  // none, and the rows stay hidden.
  const RESTARTS = {
    power: "Power on", restart: "Restart", update: "Update", crash: "Crash", watchdog: "Froze (watchdog)",
    brownout: "Power dip (brownout)", usb: "USB reset",
  };
  const restartName = (k) => RESTARTS[k] || "Other";
  // The Wi-Fi history (components/gameday/wifi_history.h). Firmware before it
  // sends none, and the rows stay hidden.
  const WIFI_CAUSES = {
    signal: "signal lost", router: "dropped by the router", password: "sign-in refused",
    roam: "moved to another access point", other: "other",
  };
  const span = (s) => {
    if (s < 60) return s + " s";
    const m = Math.round(s / 60);
    if (m < 60) return m + " min";
    const h = Math.floor(m / 60);
    if (h < 24) return h + " h" + (m % 60 ? " " + (m % 60) + " min" : "");
    return Math.floor(h / 24) + " d" + (h % 24 ? " " + (h % 24) + " h" : "");
  };
  // Unix seconds as "Oct 17, 8:01 PM" in the browser's own time.
  const dayTime = (t) => {
    const d = new Date(t * 1000);
    return d.toLocaleDateString([], { month: "short", day: "numeric" }) + ", " +
      d.toLocaleTimeString([], { hour: "numeric", minute: "2-digit" });
  };
  // 2nd, 3rd, 11th, 22nd.
  const ordinal = (n) => {
    const t = n % 100;
    return n + (t >= 11 && t <= 13 ? "th" : ["th", "st", "nd", "rd"][n % 10] || "th");
  };
  const renderHealth = () => {
    const h = S && S.health;
    $("#health").hidden = !h;
    if (!h) return;
    $("#hStart").textContent = restartName(h.start) + ", " + span(h.up) + " ago";
    $("#hBoots").textContent = h.boots > 1 ? ordinal(h.boots) + " start since the power came on" : "";
    $("#hFault").textContent = !h.fault ? "None"
      : restartName(h.fault) + (h.fault_ago != null ? ", " + span(h.fault_ago) + " ago" : "");
    $("#hHeap").textContent = Math.round(h.heap_kb) + " KiB, largest piece " + Math.round(h.block_kb) + " KiB";
    $("#hEspn").textContent = h.espn == null ? "None yet"
      : (h.espn === 200 ? "OK" : h.espn === 0 ? "No answer" : "HTTP " + h.espn) + ", " + span(h.espn_ago) + " ago";
    const chan = { stable: "stable", beta: "beta" }[h.channel];
    // The build time comes in Unix seconds; shown in the browser's own time
    const builtText = h.built ? dayTime(h.built) : "";
    $("#hFw").textContent = (h.version || "") + (chan ? " " + chan : "") + (builtText ? ", built " + builtText : "");
    // When the ticker last started saying an update is ready (update_shown,
    // Unix seconds, forgotten at a restart), while one waits.
    const shownRow = $("#hNudgeRow");
    shownRow.hidden = !S.update_shown && !fwWaiting;
    $("#hNudge").textContent = S.update_shown ? dayTime(S.update_shown)
      : S.autoupd ? "Not shown: this panel installs updates on its own" : "Not yet since the panel started";
    // Live here, so they no longer wait on the RSSI and heap sensors, which
    // are off until someone turns them on in Home Assistant. The Wi-Fi
    // object, when there is one, fills in the signal.
    if (!S.wifi) signal(h.rssi != null ? h.rssi + " dBm" : "Not connected");
    $("#psram").textContent = h.psram_kb ? Math.round(h.psram_kb) + " KiB" : "";
    renderGuard(h);
  };

  const signal = (t) => {
    $("#rssi").textContent = t;
  };

  // The heat and power marks (components/gameday/guard.h): heat is 1 while
  // the panel shows its thermometer, power "dipped" while it shows the plug
  // after a brownout restart. The same words as the panel's corner, with a
  // sentence on what to do; nothing to press.
  const renderGuard = (h) => {
    const hasGuard = h && h.heat != null;
    $("#hTempRow").hidden = !hasGuard || h.temp == null;
    $("#hPowerRow").hidden = !hasGuard;
    const dipped = hasGuard && h.power === "dipped";
    const hot = hasGuard && h.heat > 0;
    $("#guard").hidden = !dipped && !hot;
    $("#guard").classList.toggle("power", dipped);
    if (!hasGuard) return;
    if (h.temp != null) $("#hTemp").textContent = Math.round(h.temp) + " C" + (hot ? ", running warm" : "");
    $("#hPower").textContent = (h.brownouts || 0) + (dipped ? ", one at this start" : "");
    if (dipped) {
      $("#guardName").textContent = "Power dipped";
      $("#guardText").textContent = "The panel restarted because its power dipped. "
        + "Use the power supply that came with it, not a phone charger or a USB port.";
    } else if (hot) {
      $("#guardName").textContent = "Running warm";
      $("#guardText").textContent = "The panel is running hot. Keep it out of direct sun and give it some air behind it.";
    }
  };
  // What the panel read in the last day from a server it couldn't verify,
  // "clock" when it has no time because it refused to take it from one, and
  // "updates" when it refused the update server (components/gameday/cert_trust.h).
  const unverified = (what) => !!S && (S.unverified || []).includes(what);
  const renderTrust = () => {
    const read = ["scores", "logos", "forecast"].filter(unverified);
    const clock = unverified("clock");
    const refused = unverified("updates");
    $("#trust").hidden = !read.length && !clock && !refused;
    if ($("#trust").hidden) return;
    const list = read.length > 2 ? "scores, logos and forecast" : read.join(" and ");
    $("#trustName").textContent = clock ? "Couldn't verify where the time comes from" : read.length ? "Couldn't verify where the " + list + (read.join() === "forecast" ? " comes from" : " come from")
      : "Couldn't verify the update server";
    $("#trustText").textContent = (clock ? "The panel needs the time before it can show scores. No time server has answered, and it won't take the time from a server it can't verify. "
      : read.length ? "They still show, but the panel can't be sure they're real. " : "")
      + (refused ? "It won't install an update from a server it can't verify." : "");
  };
  // The history across the full width (a day at most), newest at the right,
  // gaps where the panel was off Wi-Fi (a red tick along the bottom). -95 to
  // -35 dBm bottom to top.
  const drawSpark = (svg, hist, step) => {
    const W = hist.length, H = 48, NS = "http://www.w3.org/2000/svg";
    const y = (v) => (H - 2 - (Math.min(-35, Math.max(-95, v)) + 95) / 60 * (H - 4)).toFixed(1);
    let d = "", gaps = "", lo = 0, hi = -127, weak = 0, n = 0;
    hist.forEach((v, i) => {
      const x = i;
      if (v == null) { gaps += "M" + x + " " + (H - 3) + "V" + H; return; }
      d += (i > 0 && hist[i - 1] != null ? "L" : "M") + x + " " + y(v);
      if (i === hist.length - 1 || hist[i + 1] == null) d += "h0.01";  // a lone point still shows
      lo = Math.min(lo, v); hi = Math.max(hi, v); n++;
      if (v < -75) weak++;
    });
    const path = (cls, p) => {
      const e = document.createElementNS(NS, "path");
      e.setAttribute("class", cls);
      e.setAttribute("d", p);
      e.setAttribute("vector-effect", "non-scaling-stroke");
      return e;
    };
    svg.setAttribute("viewBox", "0 0 " + (W - 1) + " " + H);
    svg.replaceChildren(path("th", "M0 " + y(-75) + "H" + W));
    if (gaps) svg.appendChild(path("gap", gaps));
    if (d) svg.appendChild(path("ln", d));
    svg.setAttribute("aria-label", n ? "Signal over the last " + span(W * step) + ": " + lo + " to " + hi
      + " dBm" + (weak ? ", weak for " + span(weak * step) : "") : "No signal readings yet");
  };
  const renderWifi = () => {
    const w = S && S.wifi;
    $("#wifiDiag").hidden = !w;
    if (!w) return;
    signal(w.rssi != null ? w.rssi + " dBm" : "Not connected");
    $("#wifiWeak").hidden = !w.weak;
    const hist = w.hist || [], step = w.step || 300;
    $("#wifiSparkBox").hidden = hist.length < 2;
    if (hist.length >= 2) {
      drawSpark($("#wifiSpark"), hist, step);
      $("#wifiFrom").textContent = (hist.length * step >= 86400 ? "24 h" : span(hist.length * step)) + " ago";
    }
    // Up less than a day (by the history), every drop since start is in the day.
    const day = hist.length > 0 && hist.length * step < 86400;
    const count = day ? w.drops : w.day;
    $("#wifiDrops").textContent = (count || "None") + (count ? (day ? " since start" : " in 24 h") : "");
    const causes = Object.entries(w.causes || {}).filter(([k]) => k !== "roam");
    let line = "";
    if (w.last) {
      line = "Last: " + (WIFI_CAUSES[w.last] || "other") + ", " + span(w.last_ago) + " ago"
        + (w.last_down != null ? ", back in " + span(w.last_down) : "");
      if (causes.length > 1) line += ". " + causes.map(([k, c]) => c + " " + (WIFI_CAUSES[k] || k)).join(", ");
    }
    $("#wifiLast").textContent = line;
  };

  // After an install the device reboots. The event stream only retries every
  // 30 seconds, so poll the root page instead and reload as soon as it answers.
  let es = null;
  let streamAt = 0;
  const showRestart = (line) => {
    restart = line;
    renderGone();
  };
  // Reboot, the resets and the panel picker are on the Device tab; the line is on the board.
  const toBoard = () => {
    showPane("board");
    $("#board").scrollIntoView({ behavior: "smooth", block: "start" });
  };
  // want: for a settings change, what the panel's state should read once it
  // took it (landedAs). The panel answers a set before it saves, and a save
  // that fails skips the restart, so a panel still up 5 seconds on without it
  // never took it. One that went down is checked again after the reload.
  // gaveUp, if given, runs when the page stops waiting without a reload: the
  // change didn't save, the update didn't install, or five minutes passed.
  const waitForReboot = (fromVersion, line, want, gaveUp) => {
    // The 5 second read assumes a panel that took the change is down by then:
    // panel_layout restarts 1 second after the save. A panel still up then,
    // without the change, never took it.
    const landed = want && Object.keys(want).length ? landedAs(want) : null;
    const started = Date.now();
    let sawDown = false;
    let sawInstalling = false;
    let saved = false;  // the change was seen on the panel, so only the restart is left
    const notSaved = async () => {
      const ctl = new AbortController();
      const timer = setTimeout(() => ctl.abort(), 1500);
      try {
        const r = await fetch("/gameday/state?_=" + Date.now(), { cache: "no-store", signal: ctl.signal });
        if (!r.ok) return false;
        saved = landed(await r.json());
        return !saved;
      } catch (_) {
        return false;
      } finally {
        clearTimeout(timer);
      }
    };
    if (es) { es.close(); es = null; }
    setConn(false);
    showRestart(line);
    // Ask the device which version it runs; reload as soon as that changes.
    // A connection to a rebooting device can hang, so each probe gets 1.5s.
    const tick = async () => {
      const ctl = new AbortController();
      const timer = setTimeout(() => ctl.abort(), 1500);
      try {
        // detail=all carries current_version; the plain state does not
        const r = await fetch("/update/Firmware?detail=all&_=" + Date.now(), { cache: "no-store", signal: ctl.signal });
        if (r.ok) {
          const j = await r.json();
          const changed = j.current_version && fromVersion !== "" && j.current_version !== fromVersion;
          const settled = !String(j.state || "").toUpperCase().includes("INSTALLING");
          // Once the device has been seen down, a settled answer means it is back.
          if (changed || (sawDown && settled)) {
            if (landed) keepWant(want);
            location.reload();
            return;
          }
          sawInstalling = sawInstalling || !settled;
          // An install that stops with the panel never down and on the same
          // version failed (a download or checksum error): say so now. One
          // that failed before the first look was never seen installing, so
          // 10 seconds with nothing under way counts too.
          if (landed && !saved && !sawDown && Date.now() - started >= 5000 && (await notSaved())) {
            clearTimeout(timer);
            restart = "";
            renderGone();
            toast("The panel didn't save that change, so it isn't restarting. Try again.");
            connect();
            if (gaveUp) gaveUp();
            return;
          }
          if (installing && settled && !sawDown && (sawInstalling || Date.now() - started > 10000)) {
            clearTimeout(timer);
            installing = false;
            restart = "";
            renderGone();
            toast("The update didn't install. Try again.");
            connect();
            if (gaveUp) gaveUp();
            return;
          }
        }
      } catch (_) { sawDown = true; }
      clearTimeout(timer);
      if (Date.now() - started < 5 * 60 * 1000) { setTimeout(tick, 2000); return; }
      // Not back in five minutes: stop saying it's restarting and listen again.
      installing = false;
      restart = "";
      renderGone();
      connect();
      if (gaveUp) gaveUp();
    };
    setTimeout(tick, 3000);
  };
  // A restart that takes away the address this page is open at: wait for the
  // panel at home, its original one, and open the page there. Another address's
  // answer can't be read, but that one came is enough. want goes along (checkWant).
  // After five minutes the line says how else to get there: a phone or a
  // network can fail to find .local names. It goes on asking.
  const waitAtHome = (home, line, want) => {
    stopped = true;
    if (es) { es.close(); es = null; }
    clearTimeout(pollTimer);
    clearTimeout(stateTimer);
    setConn(false);
    showRestart(line);
    const started = Date.now();
    let sawDown = false;
    const probe = async () => {
      try {
        await fetchIn(home + "/gameday/state?_=" + Date.now(), { mode: "no-cors", cache: "no-store" }, undefined, 1500);
        // Never down in 20 s: it didn't restart, and the address may be gone.
        if (sawDown || Date.now() - started > 20000) {
          location.replace(home + "/?want=" + encodeURIComponent(JSON.stringify({ want, at: Date.now() })) + location.hash);
          return;
        }
      } catch (_) { sawDown = true; }
      if (Date.now() - started >= 5 * 60 * 1000 && restart === line) {
        const ip = $("#ip").textContent.trim();
        showRestart("This page can't reach the panel at " + new URL(home).host + ". Open " + (/^\d+(\.\d+){3}$/.test(ip) ? "http://" + ip : "its IP address") + " instead, or open the panel in the app.");
      }
      setTimeout(probe, 2000);
    };
    setTimeout(probe, 3000);
  };
  // Both resets blank the saved network, so the panel comes back as its own
  // setup hotspot. Stop the stream and the state reads, and ask quietly every
  // 5 s instead: once the app has put it back on this Wi-Fi, the page reloads,
  // and on a factory-reset panel that first read opens setup. An answer only
  // counts after one that failed, so the panel still going down can't trigger it.
  const intoSetup = (why) => {
    stopped = true;
    if (es) { es.close(); es = null; }
    clearTimeout(pollTimer);
    clearTimeout(stateTimer);
    pans.stop();
    setConn(false);
    const tail = S && S.name && S.name.includes("-") ? S.name.slice(S.name.lastIndexOf("-") + 1) : "";
    showRestart(why + " To set it up again, use the Game Day app or join its \"Game Day" + (tail ? " " + tail : "")
      + "\" Wi-Fi. This page opens again by itself once the panel is back on this Wi-Fi.");
    let sawDown = false;
    const probe = async () => {
      const ctl = new AbortController();
      const timer = setTimeout(() => ctl.abort(), 1500);
      try {
        const r = await fetch("/gameday/state?_=" + Date.now(), { cache: "no-store", signal: ctl.signal });
        if (r.ok && sawDown) { await r.json(); location.reload(); return; }
        if (!r.ok) sawDown = true;
      } catch (_) { sawDown = true; }
      clearTimeout(timer);
      setTimeout(probe, 5000);
    };
    setTimeout(probe, 5000);
  };

  // ---- check for updates -----------------------------------------------------
  // The device only sends a state event when the result changes, so "no update"
  // after a check would look like nothing happened. Ask for the result directly.
  // A check that fails leaves the update entity on its last answer, so how the
  // check went comes from the state: update_check is "checking", then "failed"
  // or gone. The panel gives up on one after a minute (auto_update.h).
  const UNREACHED = "Could not reach the update server. Try again in a minute.";
  const UNVERIFIED = "Couldn't verify the update server, so nothing was installed.";
  const checkFailed = () => (unverified("updates") ? UNVERIFIED : UNREACHED);
  const updateCheck = async () => {
    const until = Date.now() + 70000;
    for (let wait = 4000; ; wait = 2000) {
      await new Promise((r) => setTimeout(r, wait));
      const how = await fetchIn("/gameday/state?_=" + Date.now(), { cache: "no-store" },
        async (r) => {
          if (!r.ok) return "checking";
          const j = await r.json();
          if (S) {
            S.unverified = D.unverified = j.unverified;
            renderTrust();
          }
          return j.update_check;
        });
      if (how !== "checking") return how;
      if (Date.now() > until) return "failed";
    }
  };
  const checkForUpdates = async (btn, sent) => {
    const uid = byName["Firmware"];
    btn.disabled = true;
    const label = btn.textContent;
    btn.textContent = "Checking";
    checking = true;
    $("#fw").hidden = false;
    $("#fwText").textContent = "Checking for updates";
    $("#fwSub").textContent = "";
    $("#fwInstall").hidden = true;
    if (!(await sent)) {  // post() has said so
      checking = false;
      if (uid) renderUpdate(ents[uid]);
      btn.textContent = label;
      btn.disabled = false;
      return;
    }
    try {
      const how = await updateCheck();
      checking = false;
      if (S) { S.update_check = how; D.update_check = how; }
      // detail=all carries current_version; the plain state does not
      const j = await fetchIn("/update/Firmware?detail=all&_=" + Date.now(), { cache: "no-store" },
        async (r) => (r.ok ? r.json() : null));
      if (j && uid) {
        onState(Object.assign({ id: uid }, j));
        const st = String(j.state || "").toUpperCase();
        // The firmware row shows the result; only shout when there is something to do
        // A panel ahead of the release (a beta, or a build of its own) is offered
        // the older version too; the firmware row says it's ahead.
        if (how === "failed") toast(checkFailed());
        else if (st.includes("AVAILABLE") && isNewer(j.value, j.current_version) !== false) toast("Update available: v" + j.value);
        else if (st.includes("INSTALLING")) { /* the install is running; nothing to say */ }
        else if (!st.includes("NO UPDATE")) toast(checkFailed());
      } else if (uid) {
        renderUpdate(ents[uid]);
        toast("Could not read the update status");
      }
    } catch (_) {
      checking = false;
      if (uid) renderUpdate(ents[uid]);
      toast("Device did not respond");
    }
    btn.textContent = label;
    btn.disabled = false;
  };

  // State events carry the update state but not current_version; fetch the
  // full detail whenever the state changes so the box shows the running version.
  let fwDetailInflight = false;
  const refreshFirmwareDetail = async (id) => {
    if (fwDetailInflight) return;
    fwDetailInflight = true;
    try {
      const j = await fetchIn("/update/Firmware?detail=all&_=" + Date.now(), { cache: "no-store" },
        async (r) => (r.ok ? r.json() : null));
      if (j) {
        ents[id] = Object.assign(ents[id] || {}, j, { id });
        renderUpdate(ents[id]);
      }
    } catch (_) {}
    fwDetailInflight = false;
  };

  // true if a is newer than b, false if older, null if either is unreadable.
  // A beta's build number ("2026.10.0-beta.812") counts as a fourth part, as
  // in the firmware (auto_update.h), so a beta is newer than its plain number.
  // As auto_update.h's version_newer: a beta carries the next release's
  // number, so the release is newer than its own betas.
  const isNewer = (a, b) => {
    const parse = (v) => {
      const [num, build] = String(v || "").replace(/^v/, "").split("-beta.");
      return { n: num.split(".").map((n) => parseInt(n, 10)), beta: build !== undefined, build: parseInt(build, 10) || 0 };
    };
    const pa = parse(a), pb = parse(b);
    if (pa.n.length < 3 || pb.n.length < 3 || pa.n.some(isNaN) || pb.n.some(isNaN)) return null;
    for (let i = 0; i < 4; i++) { const x = pa.n[i] || 0, y = pb.n[i] || 0; if (x !== y) return x > y; }
    if (pa.beta !== pb.beta) return !pa.beta;
    return pa.beta && pa.build > pb.build;
  };

  // ---- firmware update -----------------------------------------------------
  // The manifest carries a one-line summary; the release on GitHub has the
  // real bullet list. Fetch that from the browser and fall back to the summary.
  const notesCache = {};
  const bulletsFrom = (text) => String(text || "").split(/\r?\n/).filter((l) => l.startsWith("- ")).map((l) => l.slice(2).trim());
  const renderNotes = (host, tag, summary) => {
    const list = el("ul", "notes");
    host.appendChild(list);
    const fill = (items) => {
      list.innerHTML = "";
      items.forEach((t) => list.appendChild(el("li", null, t)));
    };
    // Summary first so something shows right away; the manifest joins the bullets with " | ".
    const quick = String(summary || "").split(" | ").map((t) => t.trim()).filter(Boolean);
    if (quick.length) fill(quick);
    if (!tag) return;
    if (notesCache[tag]) { fill(notesCache[tag]); return; }
    fetch("https://api.github.com/repos/gameday-scoreboard/gameday-scoreboard/releases/tags/" + encodeURIComponent(tag), { headers: { Accept: "application/vnd.github+json" } })
      .then((r) => (r.ok ? r.json() : null))
      .then((j) => {
        const items = j ? bulletsFrom(j.body) : [];
        if (items.length) { notesCache[tag] = items; fill(items); }
      })
      .catch(() => {});
  };
  // A release has its own section on the site's changelog, in owner words; a
  // beta has none, so it keeps the manifest's link to its commit.
  const notesLink = (u) =>
    /^\d+(\.\d+)+$/.test(String(u.value || "")) ? "https://install.gameday-scoreboard.com/changelog/#v" + u.value : u.release_url;
  let installing = false;
  let checking = false;  // Check for updates was tapped here and has no result yet
  let fwUnreached = false;  // the box as last drawn knew the last check failed
  let fwUnverified = false;  // and that it was the server it couldn't verify
  let fwFailed = "";     // S.update_failed as the firmware box last drew it
  let fwImportant = false;  // S.update_important as it last drew it
  let fwWaiting = false;    // the box offers Install: a newer release is out
  let fwStateVer = "";      // S.version as it last drew
  // Diagnostics' ticker row shows while a release waits, so it follows the box.
  const renderUpdate = (u) => {
    const was = fwWaiting;
    drawUpdate(u);
    if (fwWaiting !== was && S) renderHealth();
  };
  const drawUpdate = (u) => {
    const box = $("#fw");
    box.hidden = false;
    box.classList.remove("important");
    fwWaiting = false;
    fwStateVer = (S && S.version) || "";
    // The update entity has no current_version until its first check, up to
    // a few minutes after a restart (update_interval: never); the state's
    // version ("v2026.12.1") is the same build's number.
    const curVer = u.current_version || fwStateVer.replace(/^v/, "");
    const cur = curVer ? "v" + curVer : "";
    const latest = u.value ? "v" + u.value : "";
    const st = String(u.state || "").toUpperCase();
    const btn = $("#fwInstall");
    const sub = $("#fwSub");
    btn.hidden = true;
    fwFailed = (S && S.update_failed) || "";
    fwImportant = !!(S && S.update_important);
    fwUnreached = !!S && S.update_check === "failed";
    fwUnverified = unverified("updates");
    if (checking && !installing) {
      $("#fwText").textContent = "Checking for updates";
      sub.textContent = "";
      return;
    }
    if (st.includes("INSTALLING") || installing) {
      $("#fwText").textContent = "Installing " + (latest || "update");
      sub.textContent = "Keep the panel powered. It reboots when done and this page reconnects.";
    } else if (st.includes("AVAILABLE") && isNewer(u.value, curVer) === false) {
      // The device offers any different version; a lower one is a downgrade.
      $("#fwText").textContent = "You're ahead of the latest release, " + cur;
      sub.textContent = "The newest published version is " + latest + ". Nothing to install.";
    } else if (st.includes("AVAILABLE")) {
      // The panel rolled back from this very version (a crash in its first
      // minute); it won't install it on its own again, but Install still tries.
      const failed = !!(S && S.update_failed && S.update_failed === u.value);
      const nightly = S && S.autoupd ? " It installs on its own between 3 and 5 AM." : "";
      fwWaiting = true;
      if (failed) {
        $("#fwText").textContent = "The update to " + latest + " didn't take and the panel went back to " + (cur || "its old version");
        sub.textContent = "Install tries it again." + (S.autoupd ? " It won't install this one on its own." : "");
      } else if (fwImportant) {
        // The release is marked important (its summary starts with
        // "Important:"): it fixes something broken, so the box says so.
        box.classList.add("important");
        $("#fwText").textContent = "Important update: " + latest;
        sub.textContent = "It fixes something broken, so install it when you can." + (cur ? " You have " + cur + "." : "") + nightly;
      } else {
        $("#fwText").textContent = "Update available: " + latest;
        sub.textContent = (cur ? "You have " + cur + "." : "") + nightly;
      }
      renderNotes(sub, latest, u.summary);
      btn.hidden = false;
      btn.onclick = async () => {
        const ask = failed ? "Try " + latest + " again? It didn't take last time. The panel will reboot." : "Install " + latest + " now? The panel will reboot.";
        if (!confirm(ask)) return;
        installing = true;
        renderUpdate(u);
        toast("Installing " + latest);
        if (!(await post(u.id, "install"))) {  // post() has said so
          installing = false;
          renderUpdate(ents[u.id] || u);
          return;
        }
        waitForReboot(curVer, "Installing " + latest + ". This page reloads when the panel is back.");
      };
    } else if (fwUnreached || fwUnverified) {
      $("#fwText").textContent = "Firmware " + cur;
      sub.textContent = checkFailed();
    } else if (st.includes("NO UPDATE")) {
      $("#fwText").textContent = "You're up to date, " + cur;
      sub.textContent = "";
    } else {
      $("#fwText").textContent = "Firmware " + cur;
      sub.textContent = "Not checked yet. The panel checks once its first scores and logos are in, within 2 minutes of starting, or tap Check for updates.";
    }
    const notesUrl = notesLink(u);
    if (notesUrl && !st.includes("INSTALLING")) {
      const a = el("a", null, "Release notes");
      a.href = notesUrl;
      a.target = "_blank";
      a.rel = "noopener";
      sub.appendChild(document.createTextNode(sub.textContent ? " " : ""));
      sub.appendChild(a);
    }
  };

  // ---- saved Wi-Fi networks ---------------------------------------------
  // GET /gameday/wifi lists the networks the panel remembers, names only, in
  // the order it tries them. Firmware without the list answers 404 and the
  // section stays hidden.
  let netsDoc = { networks: [], max: 5 };  // the last list the panel gave
  const renderNetworks = (j) => {
    netsDoc = j;
    rowsSoon();
    const nets = j.networks || [];
    const list = $("#nets");
    list.innerHTML = "";
    nets.forEach((n, i) => {
      const row = el("div", "ctl");
      const label = el("label", null, n.ssid);
      if (n.connected) label.appendChild(el("small", null, "Connected"));
      else if (i === 0) label.appendChild(el("small", null, "Tried first"));
      row.appendChild(label);
      const b = el("button", "btn danger", "Forget");
      // Forgetting the network the panel is on moves it to the others now,
      // the top one first. The only one stays: the panel always keeps a
      // network to join, so it saves that one again when it next joins.
      const others = nets.filter((o) => o !== n);
      const next = others.length ? others[0].ssid : "";
      b.onclick = async () => {
        let ask = "Forget " + n.ssid + "?";
        if (n.connected && next) {
          ask += " The panel moves to " + next + " now" + (others.length > 1 ? ", or another saved network if it can't see " + next + "." : ".");
        } else if (n.connected) {
          ask += " It's the only saved network, so the panel stays on it and saves it again after a restart. Reset Wi-Fi takes the panel off it.";
        }
        if (!confirm(ask)) return;
        b.disabled = true;
        try {
          const r = await fetchIn("/gameday/wifi?forget=" + encodeURIComponent(n.ssid), { method: "POST" }, withJson);
          const j = r.ok ? r.j : null;
          // Not on the panel's list: an earlier try took it off and its answer got lost.
          if (r.status === 404) {
            toast("Forgot " + n.ssid);
            if (n.connected && others.length) followMove(); else loadNetworks(2);
            return;
          }
          if (!j) toast("Could not forget " + n.ssid);
          else if (j.moving) {
            toast("Forgot " + n.ssid + ". Moving to " + (others.length > 1 ? "the next saved network" : next) + " now");
            followMove();
            return;
          }
          else if (n.connected && !others.length) toast("Forgot " + n.ssid + ". It's the only saved network, so the panel stays on it");
          else toast("Forgot " + n.ssid);
        } catch (_) {
          toast(LATE);
          b.disabled = false;
          followMove();
          return;
        }
        loadNetworks();
      };
      row.appendChild(b);
      list.appendChild(row);
    });
    $("#netsEmpty").hidden = nets.length > 0;
    $("#netsCard").hidden = false;
  };
  // Only firmware without the list (404) hides the card. Another failure
  // leaves it as it was, and asks again while tries last.
  const loadNetworks = async (tries = 0) => {
    try {
      const r = await fetch("/gameday/wifi?_=" + Date.now(), { cache: "no-store" });
      if (r.status === 404) { $("#netsCard").hidden = true; return; }
      if (!r.ok) throw new Error("HTTP " + r.status);
      renderNetworks(await r.json());
    } catch (_) {
      if (tries > 0) setTimeout(() => loadNetworks(tries - 1), 5000);
    }
  };

  // Add network saves a name and password without joining it (POST
  // ssid=&password=, a form body so the password stays out of the address).
  // The panel then scans; when it can see the network, the page offers to
  // switch to it now (POST switch=). The panel goes back to the network it
  // was on if it can't join in 30 s, and GET then names it as failed.
  const netMsg = (t) => {
    const m = $("#netMsg");
    m.textContent = t || "";
    m.hidden = !t;
  };
  const wifiDoc = async (ms) => {
    const ctl = new AbortController();
    const timer = setTimeout(() => ctl.abort(), ms);
    try {
      const r = await fetch("/gameday/wifi?_=" + Date.now(), { cache: "no-store", signal: ctl.signal });
      if (!r.ok) throw new Error("HTTP " + r.status);
      return await r.json();
    } finally {
      clearTimeout(timer);
    }
  };
  const nap = (ms) => new Promise((r) => setTimeout(r, ms));
  const bytes = (s) => new TextEncoder().encode(s).length;
  // After a forget that moves the panel, it's off Wi-Fi a few seconds and
  // lists no network as connected until it joins the next. Ask again until
  // one is, so Connected shows and the next Forget warns about the right one.
  let moveRun = 0;  // a newer forget ends the one before
  const followMove = async () => {
    const run = ++moveRun;
    const until = Date.now() + 90000;
    while (Date.now() < until) {
      try {
        const j = await wifiDoc(3000);
        if (run !== moveRun) return;
        renderNetworks(j);
        if ((j.networks || []).some((x) => x.connected)) return;
      } catch (_) {}
      await nap(3000);
      if (run !== moveRun) return;
    }
  };
  // Networks nearby: opening the form asks the panel to scan (POST scan=1,
  // about 4 s, the panel stays on its network) and lists what GET then names
  // under "nearby", strongest first. Tapping one fills in the name. The
  // network the panel is on is left out: adding it again does nothing.
  const scanMsg = (t) => {
    const m = $("#netScanMsg");
    m.textContent = t || "";
    m.hidden = !t;
  };
  // The same line as the Wi-Fi card's: weak below -75 dBm.
  const signalWord = (rssi) => (rssi >= -60 ? "Strong" : rssi >= -75 ? "Good" : "Weak");
  // The name as typed loses spaces at its ends; one picked from the nearby
  // list, or the same as a saved one, keeps them, since a network's name can
  // start or end with a space and the panel needs it exactly. A pick stays
  // exact after Look again misses that network.
  let netPicked = "";  // the name last tapped in Networks nearby, this form
  const netNameValue = () => {
    const raw = $("#netName").value;
    const exact = raw === netPicked || [...document.querySelectorAll("#netNearby .netpick")].some((b) => b.dataset.ssid === raw) ||
      (netsDoc.networks || []).some((n) => n.ssid === raw);
    return exact ? raw : raw.trim();
  };
  const markNetPick = () => {
    const name = netNameValue();
    document.querySelectorAll("#netNearby .netpick").forEach((b) => setOn(b, b.dataset.ssid === name, "aria-pressed"));
  };
  const othersNear = (j) => {
    const on = ((j && j.networks) || []).find((n) => n.connected);
    return ((j && j.nearby) || []).filter((n) => !on || n.ssid !== on.ssid);
  };
  const renderNearby = (j) => {
    const box = $("#netNearby");
    box.innerHTML = "";
    const saved = new Set(((j && j.networks) || []).map((n) => n.ssid));
    const list = othersNear(j);
    if (!list.length) return scanMsg("The panel can't see another 2.4 GHz network. Type its name below, or move closer and look again.");
    scanMsg("");
    list.forEach((n) => {
      const b = el("button", "netpick");
      b.type = "button";
      b.dataset.ssid = n.ssid;
      const name = el("span", null, n.ssid);
      if (saved.has(n.ssid)) name.appendChild(el("small", null, "Saved"));
      b.appendChild(name);
      b.appendChild(el("span", "val", n.open ? "Open, " + signalWord(n.rssi).toLowerCase() : signalWord(n.rssi)));
      b.onclick = () => {
        netPicked = n.ssid;
        $("#netName").value = n.ssid;
        $("#netPass").value = "";
        markNetPick();
        netMsg(n.open ? n.ssid + " is open, so leave the password blank." : "");
        (n.open ? $("#netSave") : $("#netPass")).focus({ preventScroll: true });
        $("#netSave").scrollIntoView({ block: "end" });
      };
      box.appendChild(b);
    });
    markNetPick();
  };
  let scanRun = 0;  // a newer look, or a closed form, ends the one before
  const lookNearby = async () => {
    const run = ++scanRun;
    const again = $("#netRescan");
    again.disabled = true;
    scanMsg("Looking for networks…");
    let asked = true;
    try {
      asked = (await fetchIn("/gameday/wifi?scan=1", { method: "POST" })).ok;
    } catch (_) {
      asked = false;
    }
    let j = null;
    for (let i = 0; i < 8; i++) {
      await nap(1500);
      if (run !== scanRun) return;
      try {
        j = await wifiDoc(4000);
      } catch (_) {
        j = null;
        continue;
      }
      if (!j.scanning) break;
      asked = true;  // it's looking, so only its answer got lost
    }
    if (run !== scanRun) return;
    again.disabled = false;
    if (j) renderNetworks(j);
    if (!j || (!asked && !othersNear(j).length)) return scanMsg("The panel didn't answer. Type the network's name below, or look again.");
    renderNearby(j);
    if (!asked) scanMsg("The panel didn't answer, so this list may be from an earlier look. Look again, or type the network's name below.");
  };
  const openNetForm = (open) => {
    $("#netForm").hidden = !open;
    $("#netAddRow").hidden = open;
    scanRun++;
    seePass(false);
    if (!open) return;
    netPicked = "";
    $("#netName").value = "";
    $("#netPass").value = "";
    $("#netNearby").innerHTML = "";
    lookNearby();
  };
  $("#netAdd").onclick = () => {
    netMsg("");
    openNetForm(true);
  };
  $("#netCancel").onclick = () => openNetForm(false);
  const seePass = (see) => {
    $("#netPass").type = see ? "text" : "password";
    $("#netSee").textContent = see ? "Hide password" : "Show password";
    $("#netSee").setAttribute("aria-pressed", String(see));
  };
  $("#netSee").onclick = () => seePass($("#netPass").type === "password");
  $("#netRescan").onclick = () => lookNearby();
  $("#netName").addEventListener("input", markNetPick);
  $("#netName").addEventListener("keydown", (e) => { if (e.key === "Enter") $("#netPass").focus(); });
  $("#netPass").addEventListener("keydown", (e) => { if (e.key === "Enter") $("#netSave").click(); });

  const switchTo = async (ssid, home) => {
    let r = null;
    try {
      r = await fetchIn("/gameday/wifi?switch=" + encodeURIComponent(ssid), { method: "POST" });
    } catch (_) {}
    const stays = "The panel can't switch to " + ssid + " right now. It's still on " + home + ".";
    if (r && !r.ok) return netMsg(stays);
    // With no answer the panel may switch all the same, so look before saying.
    netMsg(r ? "Switching to " + ssid + ". The panel shows Joining while it tries." : "The panel didn't answer. Checking whether it switches to " + ssid + "…");
    let still = 0;
    // The panel names a failed switch for two minutes: with no answer, one
    // named before this try says nothing about it.
    let old = !r && netsDoc.failed === ssid;
    // The panel is off Wi-Fi for a few seconds at least, longer when the new
    // network doesn't work. Ask until it answers with how it went.
    const until = Date.now() + 90000;
    await nap(5000);
    while (Date.now() < until) {
      let j;
      try {
        j = await wifiDoc(3000);
      } catch (_) {
        await nap(3000);
        continue;
      }
      if (j.switching) old = false;
      else {
        renderNetworks(j);
        if ((j.networks || []).some((n) => n.ssid === ssid && n.connected)) return netMsg("The panel is on " + ssid + " now.");
        if (j.failed === ssid && !old)
          return netMsg("The panel couldn't join " + ssid + ", so it went back to " + home + ". Check the name and password, then add it again.");
        if (!r && (j.networks || []).some((n) => n.connected) && ++still === 3) return netMsg(stays);
      }
      await nap(3000);
    }
    netMsg("This page can't reach the panel. If your phone isn't on " + ssid + ", join it, then open the panel's address again.");
  };

  // After a save: wait for the panel's scan (about 4 s), then offer the
  // switch when the network is in range.
  const offerSwitch = async (ssid) => {
    let j = null;
    for (let i = 0; i < 8; i++) {
      await nap(1500);
      try {
        j = await wifiDoc(4000);
      } catch (_) {
        j = null;
        continue;
      }
      if (!j.scanning) break;
    }
    if (j) renderNetworks(j);
    const list = (j && j.networks) || [];
    const n = list.find((x) => x.ssid === ssid);
    const on = list.find((x) => x.connected);
    const home = on ? on.ssid : "its network";
    const saved = "Saved " + ssid + ". The panel joins it wherever it can't find a network it already knows.";
    if (n && !n.seen && on) return netMsg(`Saved ${ssid}. The panel can't see it right now, so it stays on ${home}. Once ${home} is gone, it finds ${ssid} and joins by itself.`);
    if (!n || !n.seen || n.connected) return netMsg(saved);
    if (!confirm("The panel can see " + ssid + ". Switch to it now?\n\nIf your phone isn't on " + ssid + ", this page loses the panel until your phone joins it too. If the panel can't join " + ssid + ", it goes back to " + home + " within a minute."))
      return netMsg(saved);
    switchTo(ssid, home);
  };

  $("#netSave").onclick = async () => {
    const ssid = netNameValue();
    const pass = $("#netPass").value;
    if (!ssid || bytes(ssid) > 32) return netMsg("A network name is 1 to 32 characters.");
    if (pass && (pass.length < 8 || bytes(pass) > 64 || (pass.length === 64 && !/^[0-9a-f]{64}$/i.test(pass))))
      return netMsg("A Wi-Fi password is 8 to 63 characters.");
    const list = netsDoc.networks || [];
    if (list.some((n) => n.ssid === ssid && n.connected)) return netMsg("The panel is on " + ssid + " now, so its password already works.");
    const known = list.some((n) => n.ssid === ssid);
    if (known && !confirm(ssid + " is already saved. Replace its password?")) return;
    if (!known && list.length >= (netsDoc.max || 5) &&
        !confirm("The list is full, so adding " + ssid + " drops " + list[list.length - 1].ssid + ". Add it?")) return;
    $("#netSave").disabled = true;
    let r = null;
    try {
      r = await fetchIn("/gameday/wifi", { method: "POST", body: new URLSearchParams({ ssid, password: pass }) }, withJson);
    } catch (_) {}
    $("#netSave").disabled = false;
    // The list can't show whether a saved network's password changed.
    if (!r && known) return netMsg("The panel didn't answer, so it may still have the old password for " + ssid + ". Save it again.");
    if (!r) { loadNetworks(2); return netMsg(LATE); }
    if (!r.ok) return netMsg(r.j.error || "The panel didn't save " + ssid + ". Try again.");
    openNetForm(false);
    netMsg("Saved " + ssid + ". Checking whether the panel can see it…");
    offerSwitch(ssid);
  };

  // ---- first-run setup: Quick start and Make it yours -------------------------
  // A screen at a time over the page. It opens by itself while the state's
  // setup is false (no mode or team picked yet), and from Run setup on the
  // Device tab after that. Every choice goes to the panel as it is made,
  // through the same set keys the tabs use; Skip changes nothing and moves on.
  // The iPhone and Android apps show the same screens, wording and order.
  const WIZ_PATHS = { quick: ["N", "H", "S", "P"], yours: ["N", "Y1", "H", "Y2", "Y3", "Y4", "P"], more: ["Y1", "Y2", "Y3", "Y4", "P"] };
  const WIZ_NAMES = { quick: "Quick start", yours: "Make it yours", more: "Make it yours" };
  // A panel built at home (the state's built is "") is asked its size first,
  // on both paths. A ready-made unit says the size the bench wrote, and
  // firmware from before it sends no built at all: neither is asked.
  const askSize = () => !!S && S.built === "";
  // The size the panel runs at now, as a set value: "2", "1", "3", "4" or "2x2".
  const sizeNow = () => (S && (S.rows || 1) > 1 ? S.panels + "x" + S.rows : String(S ? S.panels : ""));
  const wizList = (path) => {
    const list = WIZ_PATHS[path];
    if (!list) return null;
    return askSize() && path !== "more" ? ["Z"].concat(list) : list;
  };
  // The sizes the size screen offers, as Panel size's set values, drawn to
  // scale: a module is 18 by 18 in a 96 by 48 picture, and a line marks
  // where two 128x64 panels meet.
  const SIZES = [
    { v: "2", name: "128x64", box: [12, 6, 72, 36] },
    { v: "1", name: "64x64", box: [30, 6, 36, 36] },
    { v: "3", name: "192x64", box: [9, 10, 78, 26] },
    { v: "4", name: "256x64", box: [4, 14, 88, 22], line: [48, 14, 48, 36] },
    { v: "2x2", name: "128x128", box: [26, 2, 44, 44], line: [26, 24, 70, 24] },
  ];
  // Setup carries on where it was after the size screen's restart, which
  // reloads this page. Kept for this tab only, and only for 10 minutes.
  const RESUME_KEY = "wizResume";
  const saveResume = (path, i) => {
    try { sessionStorage.setItem(RESUME_KEY, JSON.stringify({ path, i, at: Date.now() })); } catch (_) {}
  };
  const takeResume = () => {
    try {
      const raw = sessionStorage.getItem(RESUME_KEY);
      sessionStorage.removeItem(RESUME_KEY);
      const r = raw ? JSON.parse(raw) : null;
      if (r && WIZ_PATHS[r.path] && Date.now() - r.at < 10 * 60 * 1000) return r;
    } catch (_) {}
    return null;
  };
  // The four setups of What's this panel for, and of Between games under
  // another name. set: exactly the keys each sends.
  const SETUPS = [
    { k: "teams", name: "My teams", about: "Your teams' games, and their next game in between.",
      between: "A countdown to the next game", team: true, set: { mode: 4, wake: 0, after: "scoreboard" } },
    { k: "every", name: "Every game", about: "Every live game in your sports, all day. Your teams take over when they play.",
      between: "Other live games", team: false, set: { mode: 5, favtake: 1 } },
    { k: "gameday", name: "Game days only", about: "Dark until one of your teams plays. On before kickoff, off after the final.",
      between: "Nothing, dark until a game", team: true, set: { mode: 4, wake: 1, after: "off" } },
    { k: "clock", name: "Clock and scores", about: "A clock most of the time. Your teams' games take the panel while they're on.",
      between: "A clock", team: true, set: { mode: 4, cards: "clock:1,next:0" } },
  ];
  // Where is this scoreboard: one tap names the panel, or type another.
  const NICK_PICKS = ["Living room", "Office", "Game room", "Garage", "Bar"];
  const BETWEEN_ORDER = ["every", "teams", "clock", "gameday"];
  const COLLEGE = Object.keys(LEAGUES).filter(isCollege);
  // Soccer last.
  const PRO = Object.keys(LEAGUES).filter((lg) => !isCollege(lg) && !LEAGUES[lg].golf)
    .sort((a, b) => (sportOf(a) === "soccer") - (sportOf(b) === "soccer"));
  let wiz = null;          // the open walkthrough: {path, i, setup, applied, was, left, before, kind}
  let wizAutoSeen = false; // the first state read decided whether it opens by itself
  const cardOn = (id) => !!((S.cards || []).find((c) => c.id === id) || {}).on;
  const lightId = () => Object.keys(ents).find((id) => domainOf(ents[id]) === "light");
  // The setup the panel runs now, for Between games when What's this panel
  // for wasn't on the way. A panel with no team picked shows live games.
  const setupNow = () => {
    if (isLive(String(S.mode || 0)) || !realFavKeys().length) return "every";
    if (S.wake && S.after === "off") return "gameday";
    if (cardOn("clock") && !cardOn("next")) return "clock";
    return "teams";
  };
  // What Game days only and Clock and scores turned on in an earlier run, as
  // the setting that undoes it: left on, the panel goes dark between games, or
  // shows a clock for the countdown, whatever is picked now. The Clock card
  // stays on, as on a new panel.
  const setupLeft = () => Object.assign({}, S.wake && S.after === "off" ? { wake: 0, after: "scoreboard" } : null,
    cardOn("clock") && !cardOn("next") ? { cards: "next:1" } : null);
  // A setup other than the one the panel ran undoes those. A second one picked
  // in the same run also puts back what the first one set and it doesn't, as
  // it was when the walkthrough opened.
  const applySetup = (k, w = wiz) => {
    const to = SETUPS.find((s) => s.k === k);
    const params = {};
    const from = SETUPS.find((s) => s.k === w.applied && s.k !== k);
    const base = k === w.was ? w.before : Object.assign({}, w.before, w.left);
    const back = Object.keys(from ? from.set : {}).concat(from || k !== w.was ? Object.keys(w.left) : []);
    for (const key of back) if (!(key in to.set)) params[key] = base[key];
    Object.assign(params, to.set);
    const was = w.applied;
    w.setup = w.applied = k;
    // One the panel never got isn't applied, so Next sends it again.
    const sent = setGD(params).then((ok) => {
      if (!ok && w.applied === k) w.applied = was;
      return ok;
    });
    w.sending = { k, sent };
  };
  // Next sends the marked setup unless the panel has it. A Next tapped before
  // the panel answered the pick sends it again once the panel says it never
  // got it, though the walkthrough has moved on (or closed), unless another
  // setup was picked or another walkthrough opened in the meantime.
  const setupNext = () => {
    const w = wiz;
    if (w.setup !== w.applied) return applySetup(w.setup);
    const s = w.sending;
    if (!s) return;
    s.sent.then((ok) => {
      if (!ok && w.setup === s.k && w.applied !== s.k && (!wiz || wiz === w)) applySetup(s.k, w);
    });
  };
  // Between games with the list: tick several and they take turns as the
  // panel's own list (Choose what to show on Home). Other live games and the
  // countdown are both the Scoreboard, so one unticks the other. Dark until a
  // game is Game days only, and clears the rest.
  const PICKS = [
    { k: "live", name: "Other live games", row: "scoreboard", set: { mode: 5, favtake: 1 } },
    { k: "count", name: "A countdown to the next game", row: "scoreboard", team: true, set: { mode: 4, cards: "next:1" } },
    { k: "clock", name: "A clock", row: "clock" },
    { k: "weather", name: "The weather", row: "weather", town: true },
    { k: "flights", name: "Planes overhead", row: "flights", town: true },
    { k: "effects", name: "A light show", row: "effects" },
  ];
  const PICK_DARK = "Nothing, dark until a game";
  const pickBoard = () => (isLive(String(S.mode || 0)) || !realFavKeys().length ? "live" : "count");
  const pickDark = () => !!(S.wake && S.after === "off" && !rotOn() && realFavKeys().length);
  // What the panel does now, as ticks: its list while one plays, else the
  // page it is on.
  const picksNow = () => {
    if (pickDark()) return [];
    // Clock and scores: the Scoreboard with the Clock card in the countdown's place.
    if (!rotOn() && setupNow() === "clock" && entValue("Select Page") === ROT_WORDS.scoreboard) return ["clock"];
    const rows = rotOn() ? rotSaved() : [{ k: Object.keys(ROT_WORDS).find((k) => ROT_WORDS[k] === entValue("Select Page")) || "scoreboard" }];
    const ks = [];
    for (const p of PICKS) if (rows.some((r) => r.k === p.row) && (p.row !== "scoreboard" || p.k === pickBoard())) ks.push(p.k);
    return ks;
  };
  // What a playing list holds that this screen has no card for: its pictures
  // and the Smart board. They stay in it.
  // A list this walkthrough stopped with the dark card still counts as playing.
  const pickMore = (w, doc = S) => (doc.rot || w.live ? rotSaved(doc).filter((r) => !PICKS.some((p) => p.row === r.k)) : []);
  // The list the ticks make: the panel's own with the unticked screens out
  // and the new ones at the end, so its order and times stay. A list that
  // isn't playing gives nothing: the owner stopped it.
  const pickRows = (w, doc = S) => {
    const want = PICKS.filter((p) => w.picks.includes(p.k)).map((p) => p.row);
    const rows = doc.rot || w.live ? rotSaved(doc).filter((r) => want.includes(r.k) || pickMore(w, doc).some((m) => m.k === r.k)) : [];
    for (const k of want) if (!rows.some((r) => r.k === k)) rows.push({ k, s: w.secs });
    return w.timed ? rows.map((r) => ({ k: r.k, s: w.secs })) : rows;
  };
  const PICK_FULL = "Your list is full. Take one out first.";
  // The Scoreboard's own setting goes with a tap on its card. A panel with no
  // team is marked Other live games whatever its mode, so that one goes anyway.
  const pickBoardSet = (w, doc = S) => {
    const b = !w.dark && PICKS.find((p) => p.set && w.picks.includes(p.k));
    if (!b || !(w.board || (b.k === "live" && !isLive(String(doc.mode || 0))))) return null;
    // Clock and scores left the countdown card off; either Scoreboard card brings it back.
    const on = (id) => !!((doc.cards || []).find((c) => c.id === id) || {}).on;
    return Object.assign({}, b.set, on("clock") && !on("next") ? { cards: "next:1" } : null);
  };
  const pickSend = (w = wiz) => {
    w.pickOk = undefined;
    const sent = setGD((doc) => {
      if (w.dark) return Object.assign({ rot: 0 }, SETUPS.find((s) => s.k === "gameday").set);
      const rows = pickRows(w, doc);
      if (rows.length > rotMax()) return PICK_FULL;
      const params = { rots: rotText(rows, doc), rot: 1 };
      // After the final's Turn off would still darken the panel under a list,
      // and its other pages would take the Scoreboard's place when it is alone.
      if (doc.after === "off") Object.assign(params, { after: "scoreboard" }, doc.wake ? { wake: 0 } : null);
      else if (doc.after && doc.after !== "scoreboard" && rows.every((r) => r.k === "scoreboard")) params.after = "scoreboard";
      return Object.assign(params, pickBoardSet(w, doc));
    }).then((ok) => {
      if (w.pickSent === sent) w.pickOk = ok;
      return ok;
    });
    w.pickSent = sent;
  };
  // Next sends the ticks again when the panel never got them, also when it
  // was tapped before the panel answered.
  const pickNext = () => {
    const w = wiz;
    const sent = w.pickSent;
    // Nothing tapped: the ticks are what the panel does, so nothing changes.
    if (!sent) {
      const set = pickBoardSet(w);
      if (set) setGD(set);
      return;
    }
    if (w.pickOk === false) return pickSend(w);
    sent.then((ok) => {
      if (!ok && w.pickSent === sent && (!wiz || wiz === w)) pickSend(w);
    });
  };
  const pickCards = () => {
    const w = wiz;
    // Worked out again on each visit until something is tapped: a team added
    // on Where's home changes what the panel does.
    if (!w.pickSent) {
      w.live = rotOn();
      w.dark = pickDark();
      w.picks = picksNow();
      const rows = rotOn() ? rotSaved() : [];
      w.secs = rows.length ? rows[0].s : 60;
    }
    const box = el("div", "wizcards");
    box.setAttribute("role", "group");
    box.setAttribute("aria-label", "Between games");
    const needs = (p) => (p.team && !realFavKeys().length ? "Pick a team first" : p.town && !S.town ? "Set your town first" : "");
    const card = (k, name, need) => {
      const b = el("button", "wizcard wizpick");
      b.dataset.k = k;
      b.setAttribute("role", "checkbox");
      b.appendChild(el("b", null, name));
      if (need) b.appendChild(el("small", "wizneed", need));
      box.appendChild(b);
      return b;
    };
    const time = el("div", "ctl wizeach");
    const tl = el("label", null, "Each one stays up for");
    tl.htmlFor = "wizEach";
    const sel = el("select");
    sel.id = "wizEach";
    for (const s of ROT_SECS.includes(w.secs) ? ROT_SECS : ROT_SECS.concat([w.secs]).sort((a, b) => a - b)) {
      const o = el("option", null, rotTime(s));
      o.value = s;
      sel.appendChild(o);
    }
    sel.value = w.secs;
    sel.onchange = () => {
      w.secs = Number(sel.value);
      w.timed = true;
      pickSend();
    };
    time.append(tl, sel);
    const says = el("p", "hint");
    says.id = "wizTurns";
    const draw = () => {
      for (const b of box.querySelectorAll(".wizpick")) b.setAttribute("aria-checked", String(b.dataset.k === "dark" ? w.dark : !w.dark && w.picks.includes(b.dataset.k)));
      const n = w.dark ? 0 : w.picks.length;
      const more = w.dark ? 0 : pickMore(w).length;
      time.hidden = says.hidden = !n || n + more < 2;
      says.textContent = `The panel takes turns between the ${n} you picked${more ? ` and ${more} more in your list` : ""}.`
        + (S.takeover !== false && realFavKeys().length ? " A game of your teams still takes over." : "");
    };
    // A card that needs a team or a town goes to the screen that sets it.
    const lacks = (need, screen) => {
      const at = wizList(wiz.path).indexOf(screen);
      if (at >= 0) wizGo(wiz.path, at);
      else toast(need);
    };
    for (const p of PICKS) {
      card(p.k, p.name, needs(p)).onclick = () => {
        const on = !w.dark && w.picks.includes(p.k);
        // A tick can always come off; only a new one needs its team or town.
        const need = needs(p);
        if (need && !on) return lacks(need, "H");
        // The last one stays ticked: the panel always shows something.
        if (on && w.picks.length === 1) return toast("Pick another first, or Nothing, dark until a game.");
        const had = w.dark ? [] : w.picks;
        const picks = on ? had.filter((k) => k !== p.k) : had.filter((k) => PICKS.find((x) => x.k === k).row !== p.row).concat([p.k]);
        if (!on && pickRows(Object.assign({}, w, { picks })).length > rotMax()) return toast(PICK_FULL);
        w.dark = false;
        w.picks = picks;
        if (p.set) w.board = true;
        draw();
        pickSend();
      };
    }
    box.append(time, says);
    box.appendChild(el("p", "wizor", "Or"));
    const dark = card("dark", PICK_DARK, realFavKeys().length ? "" : "Pick a team first");
    dark.classList.add("wizdark");
    dark.onclick = () => {
      if (!realFavKeys().length) return lacks("Pick a team first", "H");
      if (w.dark) return;
      w.dark = true;
      draw();
      pickSend();
    };
    draw();
    return box;
  };
  // onPick can return its post's answer: one the panel never got puts the mark
  // back on the last choice it has.
  const wizSeg = (label, opts, cur, onPick) => {
    let had = cur;
    const box = el("div", "wizq");
    box.appendChild(el("div", "wizql", label));
    const seg = el("div", "wizseg");
    seg.setAttribute("role", "radiogroup");
    seg.setAttribute("aria-label", label);
    for (const [v, text] of opts) {
      const b = el("button", null, text);
      b.setAttribute("role", "radio");
      b.dataset.v = v;
      b.setAttribute("aria-checked", String(v === cur));
      b.onclick = async () => {
        const mark = (x) => { for (const o of seg.children) o.setAttribute("aria-checked", String(o.dataset.v === x)); };
        mark(v);
        const ok = await onPick(v);
        if (ok) had = v;
        else if (ok === false && b.getAttribute("aria-checked") === "true") mark(had);
      };
      seg.appendChild(b);
    }
    box.appendChild(seg);
    return box;
  };
  const wizSlider = (label, id, value, onSet) => {
    const row = el("div", "ctl wizslide");
    const l = el("label", null, label);
    l.htmlFor = id;
    const r = el("input");
    r.type = "range";
    r.id = id;
    r.min = 1;
    r.max = 255;
    r.step = 1;
    r.value = value;
    const val = el("span", "val");
    val.setAttribute("aria-hidden", "true");
    const show = () => (val.textContent = Math.round((r.value - 1) / 254 * 100) + "%");
    show();
    r.oninput = show;
    // A level the panel didn't take goes back to the last one it did (an
    // onSet that answers false; Brightness answers nothing and sends again).
    let known = r.value;
    r.onchange = async () => {
      const v = r.value;
      const ok = await onSet(Number(v));
      if (ok === false && r.value === v) { r.value = known; show(); }
      else if (ok === true) known = v;
    };
    row.append(l, r, val);
    return row;
  };
  // The panel's brightness, live: the same light the Home tab's slider moves.
  // It follows the finger: each move goes as soon as the one before it is
  // answered, the latest value only, so the light keeps up without a queue
  // of stale levels, and the panel's setup screen shows each one.
  const brightnessRow = () => {
    const e = ents[lightId()] || {};
    let want = null;
    let sent = null;  // the last level posted, so the release doesn't post it again
    let sending = false;
    const send = async (v) => {
      want = v === sent && !sending ? null : v;
      if (sending || want === null) return;
      sending = true;
      while (want !== null) {
        const level = want;
        want = null;
        if (level === sent) continue;
        sent = level;
        // Read at the move: the event stream may have named the light since.
        // A post that failed leaves nothing sent, so the release tries again.
        if (lightId()) { if (!(await post(lightId(), "turn_on", { brightness: level }))) sent = null; }
        else { sent = null; toast("The panel hasn't said its brightness yet. Try again in a moment."); }
      }
      sending = false;
    };
    const row = wizSlider("Brightness", "wizBright", e.brightness || 255, send);
    const r = row.querySelector("input");
    const show = r.oninput;
    r.oninput = () => {
      show();
      send(Number(r.value));
    };
    return row;
  };
  // The panel's setup screen (walk=1) is up while the walkthrough is open, so
  // the panel answers each choice; walk=0 hands the panel back. In the
  // settings posts' queue, so it lands before the choices after it. Firmware
  // from before the key answers 400 and the walkthrough carries on as it was.
  let walkOn = false;
  const walkPost = (on) => {
    walkOn = on;
    setQueue = setQueue.then(() => fetchIn("/gameday/set?walk=" + (on ? 1 : 0), { method: "POST" }).catch(() => {}));
  };
  // Where's home on the panel's setup screen says how many home teams Add
  // all offers (hometeams=), the same number as the button, so the panel and
  // the page never disagree. Sent when the number changes, and 0 only when
  // the town has no home teams at all: once Add all has put them on (or the
  // owner's leagues leave them all out) the panel keeps its last number, and
  // after an add it shows the team row anyway. Firmware from before the key
  // answers 400 and nothing changes.
  const homeCount = (n) => {
    if (!walkOn || wiz.homeN === n) return;
    wiz.homeN = n;
    setQueue = setQueue.then(() => fetchIn("/gameday/set?hometeams=" + n, { method: "POST" }).catch(() => {}));
  };
  const teamWord = () => {
    const keys = realFavKeys();
    if (keys.length !== 1) return keys.length ? "your teams" : "";
    const t = teamByKey(keys[0]);
    return t ? "the " + t[3] : "your team";
  };
  const upFirst = (s) => s.charAt(0).toUpperCase() + s.slice(1);
  const lowFirst = (s) => s.charAt(0).toLowerCase() + s.slice(1);
  const possessive = (s) => s + (/s$/.test(s) ? "'" : "'s");
  // What the panel does from now on, in a sentence or two, from the panel's
  // own settings: "Showing live NFL and NBA games. The Dallas Cowboys take
  // over at kickoff."
  const wizSentence = () => {
    const who = teamWord();
    const mode = String(S.mode || 0);
    const list = rotOn() ? rotSaved() : [];
    let s;
    // A list with more than the Scoreboard in it is what shows between games.
    if (list.length > 1 || (list.length === 1 && list[0].k !== "scoreboard")) {
      const pics = list.filter((r) => !ROT_WORDS[r.k]).length;
      const names = [...new Set(list.filter((r) => ROT_WORDS[r.k]).map((r) => "the " + ROT_WORDS[r.k]))];
      if (pics) names.push(pics === 1 ? "a picture" : pics + " pictures");
      s = names.length > 1 ? "Taking turns between " + andJoin(names) + "." : "Showing " + names[0] + (who ? " between games." : ".");
      if (who && S.takeover !== false) s += " " + upFirst(possessive(who)) + " games take the panel while they're on.";
    } else if (isLive(mode) || !who) {
      const lg = liveKeys().length ? liveKeys() : Object.keys(LEAGUES);
      s = (S.live_auto && noFavs()) || gameLeagues.every((k) => lg.includes(k)) ? "Showing live games from " + lowFirst(leagueCount(lg)) + "."
        : "Showing live " + andJoin(lg.map(liveName)) + " games.";
      if (who && isLive(mode) && S.favtake) s += " " + upFirst(who) + " take over at kickoff.";
    } else if (S.wake && S.after === "off") {
      s = "Dark until " + who + " play. On " + (S.wakelead || 15) + " minutes before kickoff, off after the final.";
    } else if (cardOn("clock") && !cardOn("next")) {
      s = "A clock most of the time. " + upFirst(possessive(who)) + " games take the panel while they're on.";
    } else {
      s = upFirst(possessive(who)) + " games, and their next game in between.";
    }
    if (S.night) s += (S.nightscreen ? " Dimmed" : " Dark") + " from " + clock12(S.nightstart) + " to " + clock12(S.nightend) + ".";
    return s;
  };
  // The favorites' next games, soonest first, up to five.
  const weekRows = () => (S.next || [])
    .filter((n) => n.t && n.t.id && (n.s === "PRE" || n.s === "IN") && n.kick)
    .sort((a, b) => a.kick - b.kick).slice(0, 5);
  // "On your panel now: DAL 21, PHI 17, 3rd quarter"
  const nowLine = () => {
    const g = S && S.game;
    if (!g || g.s !== "IN") return "No games on right now";
    return "On your panel now: " + g.ta + " " + g.ts + ", " + g.oa + " " + g.os + (g.detail ? ", " + g.detail : "");
  };
  // Every live choice redraws here from S; a screen's controls are built once
  // when it opens, so a state read never takes the focus away.
  const wizRefresh = () => {
    if (!wiz || !S) return;
    const scr = wizList(wiz.path) ? wizList(wiz.path)[wiz.i] : "W";
    if (scr === "W") $("#wizNow").textContent = nowLine();
    if (scr === "H") {
      const box = $("#wizFavs");
      const keys = realFavKeys();
      const sig = keys.join();
      if (box.dataset.sig !== sig) {
        box.dataset.sig = sig;
        box.innerHTML = "";
        for (const k of keys) {
          const t = teamByKey(k);
          if (t) box.appendChild(el("span", "chip on", t[3]));
        }
        if (!keys.length) box.appendChild(el("span", "hint", "None yet"));
      }
      const wx = S.wx;
      const place = $("#wizPlace");
      place.textContent = wiz.townAsk ? TOWN_ASK : !S.town ? "" : !wx || wx.lookup === undefined || wx.lookup < 0 ? "Looking up " + S.town + "..."
        : wx.place ? "Found " + wx.place + "." : wx.trouble ? troubleLine(wx.trouble) : "Couldn't find " + S.town + ". Try the city and state, or a ZIP code.";
      renderHome();
    }
    if (scr === "Y2") {
      $("#wizNightSet").hidden = !S.night;
      $("#wizNightLevelRow").hidden = !S.nightscreen;
      $("#wizNightLate").textContent = S.nightscreen ? "A game, race, round or bout of yours that runs late stays at full brightness until it ends."
        : "The panel stays dark for those hours, during a game of yours too.";
    }
    if (scr === "P") {
      $("#wizSays").textContent = wizSentence();
      const host = $("#wizWeek");
      const rows = weekRows();
      $("#wizWeekBox").hidden = !realFavKeys().length;
      const sig = rows.map((n) => n.t.l + n.t.id + ":" + n.kick + n.s).join();
      if (host.dataset.sig === sig) return;
      host.dataset.sig = sig;
      host.innerHTML = "";
      if (!rows.length) host.appendChild(el("p", "hint", "No games scheduled yet."));
      for (const n of rows) {
        const row = el("div", "un");
        const img = el("img");
        img.alt = "";
        img.src = logoUrl(n.t.l, n.t.id, n.t.abbr);
        row.appendChild(img);
        const txt = el("div", "ut");
        txt.appendChild(el("div", "n", (n.t.name || n.t.abbr) + (n.oa ? " vs " + n.oa : "")));
        txt.appendChild(el("div", "w", n.s === "IN" ? "On now" : kickLabel(n.kick, n.tbd) + (n.tv ? " · " + n.tv : "")));
        row.appendChild(txt);
        host.appendChild(row);
      }
    }
  };
  // ---- Where's home: the home teams table (firmware/web/home_teams.json,
  // bundled as HOME with homeMetro and homeColleges by scripts/build_web.py).
  // The town's place, as the panel's geocoder found it, gives the point and
  // the state: "Coppell, Texas".
  const haveHome = () => typeof HOME !== "undefined" && typeof homeMetro === "function";
  // Add all puts the leagues in season first, since the favorites' order is
  // their priority.
  const inSeason = (key) => ((LEAGUES[key.split(":")[0]] || {}).months || []).includes(new Date().getMonth() + 1);
  const homeFound = () => {
    const wx = S.wx;
    if (!haveHome() || !S.town || !wx || !wx.place || (!wx.lat && !wx.lon)) return null;
    const metro = homeMetro(wx.lat, wx.lon);
    const region = wx.place.split(",").pop().trim();
    return { metro, colleges: homeColleges(region) || (metro ? homeColleges(metro.region) : null) };
  };
  // A college is one school with a team in each college league it plays; a
  // tap adds one of them: the first in a league What you watch kept, else its
  // first (football, where it plays football).
  const collegePick = (c) => {
    const known = c.teams.filter((k) => teamByKey(k));
    return (wiz.kind && known.find((k) => wiz.watch.includes(k.split(":")[0]))) || known[0] || "";
  };
  const logoBtn = (key, cls) => {
    const t = teamByKey(key);
    const b = el("button", "wizlogo" + (cls ? " " + cls : ""));
    b.dataset.key = key;
    const img = el("img");
    img.alt = "";
    img.loading = "lazy";
    img.src = logoUrl(t[0], t[1], t[2]);
    b.append(img, el("span", null, t[2]));
    b.title = t[3];
    b.setAttribute("aria-label", t[3]);
    return b;
  };
  const addFavs = (teams) => {
    let left = 0;  // the ones there was no room for
    postFavs((keys, doc) => {
      const add = teams.filter((k) => !keys.includes(k));
      const room = Math.max(0, (doc.favmax || 4) - keys.length);
      left = Math.max(0, add.length - room);
      return !add.length ? null : room ? keys.concat(add.slice(0, room)) : FAVS_FULL;
    }).then((ok) => { if (ok && left) toast(FAVS_FULL); });
  };
  // Starter playlists, one per league among the favorites: that league's live
  // games, with its favorites taking over (lists=NFL=nfl:6,@lg:nfl). Not golf:
  // a tour has no games, so the panel keeps none in a playlist.
  const starterChips = (host) => {
    const leagues = [...new Set(realFavKeys().map((k) => k.split(":")[0]))].filter((lg) => LEAGUES[lg] && !LEAGUES[lg].golf);
    if (!leagues.length || S.lists === undefined) return;
    host.appendChild(el("div", "sub", "Start a playlist"));
    const chips = el("div", "chips");
    for (const lg of leagues) {
      const name = LEAGUES[lg].tab;
      const made = lists().some((l) => l.n === name);
      const b = el("button", "chip", name);
      b.dataset.lg = lg;
      setOn(b, made, "aria-pressed");
      b.title = "Every live " + liveName(lg) + " game, your " + name + " teams taking over";
      b.onclick = () => {
        if (lists().some((l) => l.n === name)) return toast("You have a " + name + " playlist");
        postLists((ls, slots, doc) => {
          if (ls.some((l) => l.n === name)) return "You have a " + name + " playlist";
          if (ls.length >= (doc.listmax || 16)) return LISTS_FULL;
          const f = slots.map((k, i) => (k && k.split(":")[0] === lg && !doc.favs[i].btn ? i : -1)).filter((i) => i >= 0);
          return ls.concat([{ n: name, was: "", f, lg: [lg] }]);
        }).then((ok) => { if (ok) toast("Made a " + name + " playlist"); });
      };
      chips.appendChild(b);
    }
    host.appendChild(chips);
    host.appendChild(el("p", "hint", "Every live game in that league, your teams taking over. Play one from Playing on the Home tab."));
  };
  // Drawn again only when what it offers changes, so a tap keeps its focus.
  const renderHome = () => {
    const host = $("#wizHome");
    if (!host) return;
    const found = homeFound();
    const sig = JSON.stringify([found && found.metro && found.metro.name, found && found.colleges && found.colleges.code,
      favKeys, wiz.watch, (S.lists || []).map((l) => l.n)]);
    if (host.dataset.sig === sig) return;
    host.dataset.sig = sig;
    host.innerHTML = "";
    if (!found) return;
    const parts = [];
    const metro = found.metro;
    const pro = metro ? metro.teams.filter((k) => teamByKey(k)) : [];
    if (pro.length) {
      const box = el("div", "wizpro");
      box.appendChild(el("div", "sub", "Home teams, " + metro.name));
      const row = el("div", "wizlogos");
      // Ticked to start, except a team in a league What you watch left out.
      if (!wiz.homeOff || wiz.homeFor !== metro.name + wiz.watch) {
        wiz.homeFor = metro.name + wiz.watch;
        wiz.homeOff = pro.filter((k) => wiz.kind && !wiz.watch.includes(k.split(":")[0]));
      }
      const add = el("button", "btn primary");
      add.id = "wizAddAll";
      const ticked = () => pro.filter((k) => !wiz.homeOff.includes(k) && !favKeys.includes(k));
      const label = () => {
        const n = ticked().length;
        add.textContent = n ? "Add all " + n : pro.every((k) => favKeys.includes(k)) ? "Added" : "Add all";
        add.disabled = !n;
        if (n) homeCount(n);
      };
      for (const k of pro) {
        const b = logoBtn(k);
        const fav = favKeys.includes(k);
        setOn(b, fav || !wiz.homeOff.includes(k), "aria-pressed");
        b.disabled = fav;
        b.onclick = () => {
          const off = wiz.homeOff.includes(k);
          wiz.homeOff = off ? wiz.homeOff.filter((x) => x !== k) : wiz.homeOff.concat([k]);
          setOn(b, off, "aria-pressed");
          label();
        };
        row.appendChild(b);
      }
      add.onclick = () => {
        const keys = ticked();
        const order = keys.filter(inSeason).concat(keys.filter((k) => !inSeason(k)));
        addFavs(order);
      };
      label();
      box.appendChild(row);
      const acts = el("div", "actions");
      acts.appendChild(add);
      box.appendChild(acts);
      parts.push(box);
    }
    const colleges = found.colleges && wiz.kind !== "pro" ? found.colleges.colleges.map(collegePick).filter(Boolean) : [];
    if (colleges.length) {
      const box = el("div", "wizcol");
      box.appendChild(el("div", "sub", "College teams in " + found.colleges.name));
      const row = el("div", "wizlogos");
      const football = found.colleges.colleges.filter((c) => c.teams.some((k) => k.startsWith("ncaa:"))).length;
      const first = football || colleges.length;
      colleges.forEach((k, i) => {
        const b = logoBtn(k, i >= first ? "more" : "");
        b.hidden = i >= first;
        setOn(b, favKeys.includes(k), "aria-pressed");
        b.onclick = () => toggleFav(teamByKey(k));
        row.appendChild(b);
      });
      box.appendChild(row);
      if (first < colleges.length) {
        const more = el("button", "linkbtn", "More");
        more.id = "wizMoreCol";
        more.onclick = () => {
          for (const b of row.querySelectorAll(".more")) b.hidden = false;
          more.remove();
        };
        box.appendChild(more);
      }
      parts.push(box);
    }
    // College first for someone who watches college, under the pros otherwise.
    if (wiz.kind === "college") parts.reverse();
    for (const p of parts) host.appendChild(p);
    if (!parts.length) host.appendChild(el("p", "hint", "No home teams near " + (S.wx.place || S.town) + ". Search for your teams below."));
    if (!pro.length) homeCount(0);
    starterChips(host);
  };
  // The payoff (walk=2): the panel's You're all set, ALL SET with every
  // team's logo, then the next game, then its own screen, the setup screen
  // going by itself. In the settings posts' queue, after the choices made
  // before it. Firmware from before it answers 400: the setup screen goes
  // (walk=0) and the payoff is the celebration it had (celebnow=, a do-once
  // key): the first favorite's score show in its colors, or the panel's own
  // with no favorite, nothing when Celebrations is off. The panel refuses one
  // while a game is live or the screen is dark or on another page (409), and
  // firmware from before that key doesn't know it (400): either way the
  // walkthrough says nothing.
  const payoff = () => {
    walkOn = false;
    const celeb = S.celebrate === 0 ? "" : "/gameday/set?celebnow=" + encodeURIComponent(realFavKeys()[0] || "panel");
    const post = (url) => fetchIn(url, { method: "POST" }).then((r) => r.ok).catch(() => false);
    setQueue = setQueue.then(async () => {
      if (await post("/gameday/set?walk=2")) return;
      await post("/gameday/set?walk=0");
      if (celeb) await post(celeb);
    });
  };
  const SCREENS = {
    W: {
      title: "Let's set up your scoreboard",
      build: (body) => {
        const now = el("div", "wiznow", nowLine());
        now.id = "wizNow";
        now.setAttribute("role", "status");
        body.appendChild(now);
        const paths = el("div", "wizcards");
        const card = (path, name, time, about) => {
          const b = el("button", "wizcard");
          b.dataset.path = path;
          b.append(el("b", null, name), el("span", "wiztime", time), el("small", null, about));
          b.onclick = () => wizGo(path, 0);
          paths.appendChild(b);
        };
        card("quick", "Quick start", "About 1 minute", "Name the panel, find your home teams, pick what it's for, and you're watching.");
        card("yours", "Make it yours", "About 3 minutes", "A few questions about what you watch and what the panel does between games, so it's tuned to you from the start.");
        body.appendChild(paths);
        body.appendChild(el("p", "hint", "Either way, everything can be changed later, and you can run this setup again from the Device tab."));
      },
    },
    // A panel built at home: which panels it drives. Nothing is picked to
    // start, so Next waits for a tap; Skip keeps the size it runs at. Next
    // with another size restarts the panel at it, and setup goes on at the
    // next screen once the page is back.
    Z: {
      title: "Which panels does it drive?",
      build: (body) => {
        wiz.size = "";
        body.appendChild(el("p", "hint", "Pick the picture that matches the panels on this board, so the scoreboard draws right."));
        const box = el("div", "panels wizsizes");
        box.setAttribute("role", "radiogroup");
        box.setAttribute("aria-label", "Panel size");
        const line = el("p", "hint", "Go by the total size. It doesn't matter how many panels make it.");
        line.id = "wizSizeLine";
        line.setAttribute("role", "status");
        const svgNS = "http://www.w3.org/2000/svg";
        for (const z of SIZES) {
          const b = el("button", "panelpick");
          b.dataset.v = z.v;
          b.setAttribute("role", "radio");
          b.setAttribute("aria-checked", "false");
          const svg = document.createElementNS(svgNS, "svg");
          svg.setAttribute("viewBox", "0 0 96 48");
          svg.setAttribute("aria-hidden", "true");
          const r = document.createElementNS(svgNS, "rect");
          const [x, y, w, h] = z.box;
          Object.entries({ x, y, width: w, height: h, rx: 3 }).forEach(([k, v]) => r.setAttribute(k, v));
          svg.appendChild(r);
          if (z.line) {
            const l = document.createElementNS(svgNS, "line");
            const [x1, y1, x2, y2] = z.line;
            Object.entries({ x1, y1, x2, y2 }).forEach(([k, v]) => l.setAttribute(k, v));
            svg.appendChild(l);
          }
          b.append(svg, el("span", null, z.name));
          b.onclick = () => {
            wiz.size = z.v;
            for (const o of box.children) o.setAttribute("aria-checked", String(o === b));
            line.textContent = z.v === sizeNow() ? "Next keeps it at " + z.name + "." : "Next restarts the panel as " + z.name + ".";
            $("#wizNext").disabled = false;
          };
          box.appendChild(b);
        }
        body.append(box, line);
      },
      next: () => {
        const z = SIZES.find((x) => x.v === wiz.size);
        if (!z || z.v === sizeNow()) return true;
        const path = wiz.path, i = wiz.i;
        const here = () => wiz && wiz.path === path && wiz.i === i;
        const hold = (on) => {
          for (const b of $("#wizBody").querySelectorAll(".panelpick")) b.disabled = on;
          $("#wizNext").disabled = $("#wizSkip").disabled = on;
        };
        hold(true);
        setGD({ panels: z.v }).then((ok) => {
          if (!here()) return;
          if (!ok) {
            hold(false);
            toast("The panel didn't take the size. Try again.");
            return;
          }
          // The restart reloads this page; setup opens again at the screen after this one.
          saveResume(path, i + 1);
          $("#wizSizeLine").textContent = "Restarting as " + z.name + ". Setup goes on when the panel is back, in about 10 seconds.";
          // The size is read back: a save that failed, or a panel not back in
          // five minutes, leaves this screen as it was to try again.
          waitForReboot("", "Restarting as " + z.name + ". This page reconnects when the panel is back.", { panels: z.v }, () => {
            takeResume();
            if (!here()) return;
            hold(false);
            $("#wizSizeLine").textContent = z.v === sizeNow() ? "Next keeps it at " + z.name + "." : "Next restarts the panel as " + z.name + ".";
          });
        });
        return false;
      },
    },
    N: {
      title: "Where is this scoreboard?",
      build: (body) => {
        body.appendChild(el("p", "hint", "Its name on this page and in the Game Day app, the same on every phone."));
        const box = el("input");
        Object.assign(box, { type: "text", id: "wizNick", className: "field", placeholder: "Basement", autocomplete: "off", value: S.nick || "" });
        box.enterKeyHint = "next";
        // A tap names the panel at once; a typed name goes with Next.
        const seg = wizSeg("Pick one", NICK_PICKS.map((n) => [n, n]), S.nick || "", (v) => {
          box.value = v;
          wizNick();
        });
        box.oninput = () => {
          fitBox(box, NICK_MAX);
          const v = box.value.trim();
          for (const b of seg.querySelectorAll("button")) b.setAttribute("aria-checked", String(b.dataset.v === v));
        };
        box.onkeydown = (ev) => { if (ev.key === "Enter") wizStepOn(true); };
        const l = el("label", "fl", "Or type a name");
        l.htmlFor = "wizNick";
        const row = el("div", "wizrow");
        row.appendChild(box);
        body.append(seg, l, row);
      },
      next: () => wizNick(),
    },
    H: {
      title: "Where's home?",
      build: (body) => {
        wiz.townAsk = false;
        body.appendChild(el("p", "hint", "Your city sets the weather town and finds your home teams."));
        const l = el("label", "fl", "Your city or town");
        l.htmlFor = "wizTown";
        const row = el("div", "wizrow");
        const town = el("input");
        Object.assign(town, { type: "text", id: "wizTown", className: "field", maxLength: 40, placeholder: "Coppell, TX", autocomplete: "off", value: S.town || "" });
        town.enterKeyHint = "search";
        const find = el("button", "btn", "Find");
        find.id = "wizFind";
        find.onclick = () => wizTown(true);
        town.onkeydown = (ev) => { if (ev.key === "Enter") wizTown(true); };
        town.oninput = () => {
          if (!wiz.townAsk) return;
          wiz.townAsk = false;
          wizRefresh();
        };
        row.append(town, find);
        const place = el("p", "hint");
        place.id = "wizPlace";
        place.setAttribute("role", "status");
        body.append(l, row, place);
        const home = el("div", "wizhome");
        home.id = "wizHome";
        body.appendChild(home);
        body.appendChild(el("div", "sub", "Your teams"));
        const favs = el("div", "chips");
        favs.id = "wizFavs";
        body.appendChild(favs);
        const search = el("button", "btn", "Search for another team");
        search.id = "wizSearch";
        search.onclick = () => openPicker();
        const acts = el("div", "actions");
        acts.appendChild(search);
        body.appendChild(acts);
      },
      // A city typed and not looked up yet goes with Next.
      next: () => wizTown(),
    },
    S: {
      title: "What's this panel for?",
      build: (body) => {
        // Marked until one is picked: My teams with a team picked, Every game without.
        if (!wiz.applied) wiz.setup = realFavKeys().length ? "teams" : "every";
        body.appendChild(setupCards(SETUPS.map((s) => s.k), (s) => [s.name, s.about]));
        body.appendChild(brightnessRow());
      },
      next: () => setupNext(),
    },
    Y1: {
      title: "What you watch",
      build: (body) => {
        const lgs = (list) => list.filter((k) => TEAMS.some((t) => t[0] === k));
        const w = wiz;
        const kinds = { pro: lgs(PRO), college: lgs(COLLEGE), both: lgs(PRO.concat(COLLEGE)) };
        const list = el("div", "wizlg");
        // Before an answer, every league, with what Live games shows now marked.
        const shown = () => kinds[w.kind] || kinds.both;
        const on = () => (w.kind ? w.watch : liveKeys());
        let had = [w.kind, w.watch];  // the last answer the panel got
        const watch = async (kind, leagues) => {
          w.kind = kind;
          w.watch = leagues;
          draw();
          const ok = await setGD({ live: leagues.join(",") });
          if (ok) had = [kind, leagues];
          else if (w.watch === leagues && wiz === w) {
            [w.kind, w.watch] = had;
            draw();
          }
        };
        const chip = ([lg, name]) => {
          const b = el("button", "chip", name);
          b.dataset.lg = lg;
          b.onclick = () => {
            const cur = on().filter((k) => shown().includes(k));
            const next = cur.includes(lg) ? cur.filter((k) => k !== lg) : cur.concat([lg]);
            if (!next.length) return toast("Pick at least one league");
            watch(w.kind || "both", next);
          };
          return b;
        };
        const kind = wizSeg("Pro sports, college sports, or both?", [["pro", "Pro"], ["college", "College"], ["both", "Both"]], w.kind, (v) => {
          watch(v, kinds[v]);
        });
        // The rows are built again only for another kind, so an open one stays open.
        const draw = () => {
          const items = gameItems.filter((it) => shown().includes(it[0]));
          if (list.dataset.n !== String(items)) {
            list.dataset.n = String(items);
            list.replaceChildren(sportList(items, chip));
          }
          markSports(list.firstChild, on());
          kind.querySelectorAll("[data-v]").forEach((b) => b.setAttribute("aria-checked", String(b.dataset.v === w.kind)));
        };
        body.append(kind, list, el("p", "hint", "Live games shows the leagues named here. Tap a sport to turn one on or off."));
        draw();
      },
    },
    Y2: {
      title: "Brightness",
      build: (body) => {
        body.appendChild(brightnessRow());
        body.appendChild(wizSeg("Dim the panel overnight?", [["0", "No"], ["1", "Yes"]], S.night ? "1" : "0", (v) => {
          if ((v === "1") !== !!S.night) return setGD({ night: v });
        }));
        const set = el("div", "wiznight");
        set.id = "wizNightSet";
        set.hidden = !S.night;
        const time = (label, id, key, other) => {
          const row = el("div", "ctl");
          const l = el("label", null, label);
          l.htmlFor = id;
          const input = el("input");
          Object.assign(input, { type: "time", id, className: "num time", required: true, value: S[key] });
          input.onchange = () => {
            if (!input.value) { input.value = S[key]; return; }
            if (input.value === S[key]) return;
            if (input.value === S[other]) {
              toast("The night has to end at a different time than it starts");
              input.value = S[key];
              return;
            }
            setGD({ [key]: input.value }).then((ok) => { if (!ok) input.value = S[key]; });
          };
          row.append(l, input);
          return row;
        };
        set.appendChild(time("Starts at", "wizNightStart", "nightstart", "nightend"));
        set.appendChild(time("Ends at", "wizNightEnd", "nightend", "nightstart"));
        set.appendChild(wizSeg("Overnight, the panel should", [["1", "Dim"], ["0", "Go dark"]], S.nightscreen ? "1" : "0", (v) => setGD({ nightscreen: v })));
        const level = wizSlider("Night brightness", "wizNightLevel", S.nightlevel || 16, (v) => setGD({ nightlevel: v }));
        level.id = "wizNightLevelRow";
        set.appendChild(level);
        const late = el("p", "hint");
        late.id = "wizNightLate";
        set.appendChild(late);
        body.appendChild(set);
      },
    },
    Y3: {
      title: "Between games",
      build: (body) => {
        // The one picked on What's this panel for, else what the panel runs now.
        if (!wiz.applied) wiz.setup = setupNow();
        body.appendChild(el("p", "wizask", "When your teams aren't playing, show what?"));
        // Firmware from before the list takes one of the four.
        if (S.rots === undefined) return body.appendChild(setupCards(BETWEEN_ORDER, (s) => [s.between, ""]));
        body.appendChild(el("p", "hint", "Pick one, or pick several and the panel takes turns."));
        body.appendChild(pickCards());
      },
      next: () => (S.rots === undefined ? setupNext() : pickNext()),
    },
    Y4: {
      title: "Big moments",
      build: (body) => {
        const celeb = String(S.celebrate === undefined ? 2 : S.celebrate);
        body.appendChild(wizSeg("Celebrations", [["2", "Fireworks and confetti"], ["1", "A quick flash"], ["0", "Nothing"]], celeb, (v) => setGD({ celebrate: v })));
        body.appendChild(wizSeg("When two of your teams play at once", [["0", "My first team"], ["1", "Take turns"]], String(S.collide || 0), (v) => setGD({ collide: v })));
      },
    },
    P: {
      title: "You're all set",
      build: (body) => {
        // Once a path: Back and Next again don't play it twice, and only
        // hand the panel back.
        if (wiz.played !== wiz.path) {
          wiz.played = wiz.path;
          payoff();
        } else if (walkOn) {
          walkPost(false);
        }
        const says = el("p", "wizsays");
        says.id = "wizSays";
        body.appendChild(says);
        const week = el("div", "upnext wizweek");
        week.id = "wizWeekBox";
        week.appendChild(el("div", "uh", "Your week"));
        const list = el("div", "ul");
        list.id = "wizWeek";
        week.appendChild(list);
        body.appendChild(week);
        if (wiz.path === "quick") {
          const more = el("button", "wizcard wizmore");
          more.id = "wizMore";
          more.append(el("b", null, "Want to make it yours?"), el("span", "wiztime", "2 more minutes"));
          more.onclick = () => wizGo("more", 0);
          body.appendChild(more);
        }
        body.appendChild(el("p", "hint", "Change any of this on the Home, Teams and Display tabs. You can run this setup again from the Device tab."));
      },
    },
  };
  // The four setups as cards, one marked. One that needs a team, with none
  // picked, says so and goes back to Where's home.
  const setupCards = (keys, words) => {
    const box = el("div", "wizcards");
    box.setAttribute("role", "radiogroup");
    const draw = () => {
      for (const b of box.children) b.setAttribute("aria-checked", String(b.dataset.k === wiz.setup));
    };
    for (const k of keys) {
      const s = SETUPS.find((x) => x.k === k);
      const [name, about] = words(s);
      const b = el("button", "wizcard");
      b.dataset.k = k;
      b.setAttribute("role", "radio");
      b.appendChild(el("b", null, name));
      const needs = s.team && !realFavKeys().length;
      if (needs) b.appendChild(el("small", "wizneed", "Pick a team first"));
      else if (about) b.appendChild(el("small", null, about));
      b.onclick = () => {
        if (s.team && !realFavKeys().length) {
          const h = wizList(wiz.path).indexOf("H");
          if (h >= 0) return wizGo(wiz.path, h);
          return toast("Pick a team first");
        }
        applySetup(k);
        draw();
      };
      box.appendChild(b);
    }
    draw();
    return box;
  };
  // The box as the name, cleared too, unless it's the name already. False for
  // one the panel can't keep, so setup stays on this screen.
  const wizNick = () => {
    const input = $("#wizNick");
    if (!input) return;
    if (nothingKept(input.value)) {
      toast(NO_EMOJI);
      return false;
    }
    const nick = nickClean(input.value);
    input.value = nick;
    if (nick === (S.nick || "")) return;
    setGD({ nick });
  };
  const TOWN_ASK = "Type your city and state, or a ZIP code, then tap Find.";
  // Find and Enter (asked) always answer: an empty box gets the cursor and
  // a line saying what to type, and a town the panel couldn't find is sent
  // again, which makes the panel look once more. Next sends only a new town.
  const wizTown = (asked) => {
    const input = $("#wizTown");
    const v = input ? input.value.trim() : "";
    if (asked && input) {
      wiz.townAsk = !v;
      if (!v) {
        input.focus();
        wizRefresh();
        return;
      }
    }
    if (!v) return;
    if (v === S.town) {
      const wx = S.wx;
      const looking = wx && (wx.lookup === undefined || wx.lookup < 0);
      if (!asked || looking || (wx && wx.place)) return;
    }
    // The town alone: the Weather card's switch stays as it was. Its home
    // teams count goes to the panel again once the panel has found it.
    wiz.homeN = undefined;
    setGD({ town: v, wxon: S.wxon ? 1 : 0 });
  };
  const wizGo = (path, i) => {
    const list = wizList(path);
    wiz.path = path;
    wiz.i = i;
    const scr = list ? list[i] : "W";
    const def = SCREENS[scr];
    $("#wiz").dataset.screen = scr;
    $("#wizTitle").textContent = def.title;
    const body = $("#wizBody");
    body.innerHTML = "";
    // Each screen keeps the panel's setup screen up (it gives up 2 minutes
    // after the last post); You're all set plays the panel's payoff, after
    // which the panel takes its screen back by itself.
    if (scr !== "P") walkPost(true);
    def.build(body);
    $("#wizBack").hidden = scr === "W";
    $("#wizStep").textContent = list ? WIZ_NAMES[path] + " · " + (i + 1) + " of " + list.length : "";
    $("#wizNext").hidden = scr === "W";
    $("#wizNext").textContent = scr === "P" ? "Done" : "Next";
    // The size screen's Next waits for a tap on a size.
    $("#wizNext").disabled = scr === "Z";
    $("#wizSkip").disabled = false;
    $("#wizSkip").hidden = scr === "P";
    $("#wizSkip").textContent = scr === "W" ? "Skip setup" : "Skip";
    $(".wizsheet").scrollTop = 0;
    wizRefresh();
    $("#wizTitle").focus();
  };
  const wizOpen = (path = "", i = 0) => {
    if (!S) return;
    wiz = {
      // kind and watch: What you watch's answer and the leagues it kept. The
      // state can't say: a panel with no team picked lists every league.
      path: "", i: 0, setup: "", applied: "", kind: "", watch: [],
      was: setupNow(), left: setupLeft(),
      before: { mode: S.mode, wake: S.wake ? 1 : 0, after: S.after, favtake: S.favtake ? 1 : 0,
        cards: "clock:" + (cardOn("clock") ? 1 : 0) + ",next:" + (cardOn("next") ? 1 : 0) },
    };
    $("#wiz").hidden = false;
    document.body.classList.add("wizopen");
    wizGo(path, i);
  };
  const wizClose = () => {
    if (walkOn) walkPost(false);
    wiz = null;
    $("#wiz").hidden = true;
    document.body.classList.remove("wizopen");
  };
  const wizStepOn = (run) => {
    const list = wizList(wiz.path);
    if (!list) return wizClose();
    if (run) {
      const def = SCREENS[list[wiz.i]];
      // A next that answers false keeps the walkthrough where it is.
      if (def.next && def.next() === false) return;
    }
    if (wiz.i + 1 >= list.length) return wizClose();
    wizGo(wiz.path, wiz.i + 1);
  };
  $("#wizTitle").tabIndex = -1;
  $("#wizNext").onclick = () => wizStepOn(true);
  $("#wizSkip").onclick = () => wizStepOn(false);
  $("#wizClose").onclick = wizClose;
  $("#wizBack").onclick = () => (wiz.i > 0 ? wizGo(wiz.path, wiz.i - 1) : wizGo(wiz.path === "more" ? "quick" : "", wiz.path === "more" ? wizList("quick").length - 1 : 0));
  $("#wizRun").onclick = () => wizOpen();
  document.addEventListener("keydown", (ev) => {
    if (ev.key === "Escape" && wiz && !$("#modal").classList.contains("open")) wizClose();
  });
  // Opens by itself once, at the first state read, on a panel not set up yet.
  const renderWizard = () => {
    if (!S) return;
    if (!wizAutoSeen) {
      wizAutoSeen = true;
      const back = takeResume();
      if (back) wizOpen(back.path, back.i);
      else if (S.setup === false) wizOpen();
    }
    wizRefresh();
  };

  // ---- event stream ------------------------------------------------------
  const onState = (e) => {
    // An entity's first event on each stream lists it whole, with its name
    // (ESPHome's detail=all); a change after that carries only its state.
    // The page reads the state document as the stream opens, so the first
    // look at the board needs no read of its own.
    const first = e.name !== undefined && (stateInflight || (!!D && D.mode !== undefined));
    const was = ents[e.id] ? ents[e.id].state + "\n" + ents[e.id].value : "";
    ents[e.id] = Object.assign(ents[e.id] || {}, e);
    if (e.name) byName[e.name] = e.id;
    const name = ents[e.id].name;
    const def = controlDefs.find((d) => (d.domain ? d.domain === domainOf(ents[e.id]) : d.name === name));
    if (def) {
      if (name === "Effect") $("#fxNow").hidden = false;
      if (def.sbRow) $("#sbCard").hidden = false;
      if (!built[e.id]) built[e.id] = buildControl(def, ents[e.id]);
      built[e.id].update(ents[e.id]);
      if (def.onValue) def.onValue(ents[e.id].value);
    }
    // Effect too: the board names the effect playing, and a playlist moves it on.
    if (name === "Select Page" || name === "Effect" || /^Smart board row [1-4]$/.test(name || "")) renderPage();
    // The Effects buttons' Change controls list these entities' options.
    if ((name === "Effect" || name === "Effect Palette") && S) renderRemote();
    // So do the effect playlists' dropdowns.
    if ((name === "Effect" || name === "Effect Palette") && e.option && S) renderFxLists();
    switch (name) {
      // Sent on every board update: re-read the state document. Its value is
      // Home Assistant's shorter line, so the ticker and last play come from there.
      case "Game Status": if (!first) scheduleState(150, false); break;
      // The panel publishes it whenever an effect playlist starts or stops
      // (a hand pick, Showing leaving Effects): re-read which one plays.
      case "Effect playlist": if (!first && S && S.fxlists !== undefined) scheduleState(150, false); break;
      // Flights reads only while it is up: re-read whether it is.
      // So does F1.
      case "Select Page": if (!first && S && (S.fl || S.f1)) scheduleState(500, false); break;
      // The detail (current_version, the notes) is read when the stream
      // lists the update and when its state or the version offered changes.
      // An install sends the same state with each step of its progress, and
      // that needs no read.
      case "Firmware":
        renderUpdate(ents[e.id]);
        if (e.name !== undefined || was !== e.state + "\n" + e.value) refreshFirmwareDetail(e.id);
        break;
      case "WizMote Status": {
        $("#wizStatus").textContent = e.value || "";
        // While the panel listens the status says Listening whether or not a
        // remote is paired, so paired keeps its last value until it ends.
        const listening = /^Listening/.test(e.value || "");
        const paired = listening ? remotePaired : /^Paired/.test(e.value || "");
        remoteKnown = true;
        if (paired !== remotePaired) {
          remotePaired = paired;
          renderFavs();
          if (S) { renderLists(); renderFxLists(); }
        }
        renderRemoteState();
        break;
      }
      case "WizMote Auto-Discovery":
        remoteListening = ents[e.id].value === true || ents[e.id].state === "ON";
        renderRemoteState();
        break;
      case "IP": $("#ip").textContent = e.value || ""; break;
      case "RSSI": if (!(S && (S.wifi || S.health))) signal(e.value ? e.value + " dBm" : ""); break;
      case "Free Heap (PSRAM)": if (!(S && S.health)) $("#psram").textContent = e.value ? Math.round(e.value) + " KiB" : ""; break;
    }
    rowsSoon();
  };

  // ---- Help shape Game Day ---------------------------------------------------
  // One box for ideas, sent from this browser straight to the Ideas hub, which
  // takes posts from any address (the panel only serves this page). The link
  // shows only while the hub answers that it's open: no answer, no link. The
  // hub owns the About list. A send that gets no answer keeps the words.
  const IDEAS = "https://ideas.gameday-scoreboard.com/v1/";
  const ideasFetch = async (path, init, ms) => {
    const ctl = new AbortController();
    const t = setTimeout(() => ctl.abort(), ms);
    try {
      const r = await fetch(IDEAS + path, Object.assign({ signal: ctl.signal, cache: "no-store" }, init || {}));
      return await r.json();
    } catch (_) {
      return null;
    } finally {
      clearTimeout(t);
    }
  };
  // Exactly what "Include my panel details" sends: never the Wi-Fi name or a place.
  const ideaDetails = () => {
    const d = { app: "device" };
    const fw = String((S && S.version) || "").replace(/^v/, "");
    if (fw) d.firmware = fw;
    if (S && S.board) d.board = String(S.board);
    return d;
  };
  // What the line shows is what Send sends.
  let ideaShown = null;
  const showIdeaDetails = () => {
    const d = ideaDetails();
    ideaShown = d;
    const parts = [];
    if (d.firmware) parts.push("firmware " + d.firmware);
    if (d.board) parts.push("board " + d.board);
    $("#ideaDetailsList").textContent = !$("#ideaDetails").checked ? "Nothing about the panel is sent."
      : parts.length ? "Sends " + parts.join(" and ") + ". Never your Wi-Fi name or where you are."
      : "Sends that it came from the panel's page. Never your Wi-Fi name or where you are.";
  };
  const ideaDraft = (t) => {
    try {
      if (t === undefined) return localStorage.getItem("ideaDraft") || "";
      if (t) localStorage.setItem("ideaDraft", t); else localStorage.removeItem("ideaDraft");
    } catch (_) {}
    return "";
  };
  let ideaAboutLoaded = false;
  const loadIdeaAbout = async () => {
    if (ideaAboutLoaded) return;
    const list = await ideasFetch("about", null, 8000);
    if (!Array.isArray(list) || !list.length) return;
    const sel = $("#ideaAbout");
    for (const a of list) {
      if (!a || typeof a.key !== "string" || typeof a.name !== "string") continue;
      const o = document.createElement("option");
      o.value = a.key;
      o.textContent = a.name;
      sel.appendChild(o);
    }
    ideaAboutLoaded = sel.options.length > 1;
    $("#ideaAboutRow").hidden = !ideaAboutLoaded;
  };
  const closeIdeas = () => $("#ideasModal").classList.remove("open");
  // The panel's state can arrive after the box opens: the line follows it.
  ideaRefresh = () => { if ($("#ideasModal").classList.contains("open")) showIdeaDetails(); };
  $("#ideasOpen").onclick = (ev) => {
    ev.preventDefault();
    if (!$("#ideaText").value) $("#ideaText").value = ideaDraft();
    $("#ideaMsg").textContent = "";
    showIdeaDetails();
    $("#ideasModal").classList.add("open");
    $("#ideaText").focus();
    loadIdeaAbout();
  };
  $("#ideaCancel").onclick = closeIdeas;
  $("#ideasModal").onclick = (ev) => { if (ev.target.id === "ideasModal") closeIdeas(); };
  document.addEventListener("keydown", (ev) => { if (ev.key === "Escape" && $("#ideasModal").classList.contains("open")) closeIdeas(); });
  $("#ideaDetails").onchange = showIdeaDetails;
  $("#ideaText").oninput = () => ideaDraft($("#ideaText").value);
  $("#ideasForm").onsubmit = async (ev) => {
    ev.preventDefault();
    const msg = $("#ideaMsg");
    const text = $("#ideaText").value.trim();
    if (!text) {
      msg.textContent = "Write your idea first.";
      return;
    }
    const body = { text, invite: $("#ideaInvite").checked, source: "device" };
    const about = $("#ideaAbout").value;
    if (about) body.about = about;
    const email = $("#ideaEmail").value.trim();
    if (email) body.email = email;
    if ($("#ideaDetails").checked && ideaShown) body.details = ideaShown;
    const send = $("#ideaSend");
    send.disabled = true;
    msg.textContent = "Sending...";
    const r = await ideasFetch("ideas", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) }, 15000);
    send.disabled = false;
    if (r && r.ok) {
      $("#ideaText").value = "";
      ideaDraft("");
      msg.textContent = "Thanks for the idea. We've added it to our list, and we'll write back if we have a question or when it moves forward.";
    } else if (r && typeof r.error === "string" && r.error) {
      msg.textContent = r.error;
    } else {
      msg.textContent = "Couldn't send. Try again in a minute.";
    }
  };
  ideasFetch("status", null, 8000).then((r) => { $("#ideasLink").hidden = !(r && r.open === true); });

  // ---- Report a problem ------------------------------------------------------
  // The panel's GET /gameday/report (components/gameday/report_page.cpp), read
  // when the box opens, shown in full, and sent from this browser to the help
  // desk only when the owner presses Send. The panel never sends it. Unticked,
  // Include recent log leaves the report's log object out, and the facts and
  // the raw view follow: what they show is what Send sends.
  const REPORT_TO = "https://support.gameday-scoreboard.com/report";
  const REPORT_EMAIL = /^[^\s@<>()",;]+@[^\s@<>()",;]+\.[a-z]{2,}$/i;
  const BOARD_NAMES = { moonhub75: "MoonHub75", "moonhub75-2panel": "MoonHub75", waveshare: "Waveshare", scoreboard75: "Game Day Scoreboard controller" };
  // ESPHome's log levels, as the report's log.level number
  const LOG_LEVELS = ["none", "errors only", "warnings", "info", "config", "debug", "verbose", "very verbose"];
  let reportDoc = null;
  let reportRead = 0;
  // A send's outcome, kept when the box was closed before it came, for the
  // next open; and whether a send is still out.
  let reportLast = "";
  let reportSending = false;
  const reportBody = () => {
    const report = Object.assign({}, reportDoc);
    if (!$("#reportLog").checked) delete report.log;
    return { email: $("#reportEmail").value.trim(), what: $("#reportText").value.trim(), report };
  };
  // [label, text] rows for what the report holds, in words. Keys this page
  // doesn't know yet still show, under Other details, so nothing sent is hidden.
  const reportFacts = (r) => {
    const h = r.health || {};
    const w = r.wifi || {};
    const rows = [];
    const add = (label, text) => { if (text !== "" && text != null) rows.push([label, String(text)]); };
    add("Panel", r.panel);
    add("Board", BOARD_NAMES[r.board] || r.board);
    add("Panel size", PANEL_NAMES[r.panels] || r.panels);
    add("Firmware", (h.version || "") + (h.channel ? " " + h.channel : "") + (h.built ? ", built " + dayTime(h.built) : ""));
    add("Panel clock", r.now ? dayTime(r.now) : "Not set yet");
    if (h.up != null) add("Last restart", restartName(h.start) + ", " + span(h.up) + " ago");
    if (h.boots != null) add("Starts since power on", h.boots);
    add("Trouble since power on", h.fault ? restartName(h.fault) + (h.fault_ago != null ? ", " + span(h.fault_ago) + " ago" : "") : h.up != null ? "None" : "");
    if (h.heap_kb != null) add("Free memory", Math.round(h.heap_kb) + " KiB, largest piece " + Math.round(h.block_kb) + " KiB" + (r.min_kb != null ? ", lowest " + Math.round(r.min_kb) + " KiB" : ""));
    if (h.psram_kb != null) add("Free PSRAM", Math.round(h.psram_kb) + " KiB");
    if (h.temp != null) add("Chip temperature", Math.round(h.temp) + " C" + (h.heat ? ", cooling down" : ""));
    if (h.brownouts != null) add("Power dips", h.brownouts + (h.power === "dipped" ? ", one just now" : ""));
    const rssi = w.rssi != null ? w.rssi : h.rssi;
    add("Wi-Fi signal", rssi != null ? rssi + " dBm" + (w.weak ? ", weak" : "") : "");
    if (w.drops != null) {
      const causes = Object.entries(w.causes || {}).map(([k, n]) => n + " " + (WIFI_CAUSES[k] || k));
      add("Wi-Fi drops", w.drops + (causes.length ? " (" + causes.join(", ") + ")" : ""));
    }
    if (Array.isArray(w.hist) && w.hist.length) add("Signal history", w.hist.length + " readings");
    if (h.espn !== undefined) add("Last ESPN read", h.espn == null ? "None yet" : (h.espn === 200 ? "OK" : h.espn === 0 ? "No answer" : "HTTP " + h.espn) + ", " + span(h.espn_ago) + " ago");
    const m = String(r.mode == null ? "" : r.mode);
    add("Mode", m === "4" || m === "0" ? "Favorite teams" : isLive(m) ? "Live games" : m);
    if (Array.isArray(r.favs)) {
      const names = r.favs.filter(Boolean).map((k) => { const t = teamByKey(k); return t ? t[3] : k; });
      add("Favorites", names.length ? names.join(", ") : "None");
    }
    const c = r.crash || {};
    add("Saved crash", !c.count ? "None" : c.count + (c.count === 1 ? " crash" : " crashes") + (c.reason ? ", last a " + c.reason : "")
      + (c.time ? " on " + dayTime(c.time) : "") + (c.version ? " running " + c.version : ""));
    if (r.log && r.log.ring === false) {
      add("Recent log", "Not kept on this panel (no room)");
    } else if (r.log) {
      const lines = String(r.log.lines || "").split("\n").filter(Boolean).length;
      add("Recent log", lines + (lines === 1 ? " line" : " lines") + (r.log.level != null ? ", kept at " + (LOG_LEVELS[r.log.level] || r.log.level) : "")
        + (r.log.dropped ? ", " + r.log.dropped + " missed" : ""));
    } else {
      add("Recent log", "Not included");
    }
    const known = { up: 1, start: 1, boots: 1, fault: 1, fault_ago: 1, heap_kb: 1, block_kb: 1, psram_kb: 1, rssi: 1, espn: 1, espn_ago: 1, espn_out: 1,
      version: 1, built: 1, channel: 1, temp: 1, heat: 1, brownouts: 1, power: 1, weak: 1, drops: 1, causes: 1, hist: 1, step: 1, day: 1 };
    const top = { v: 1, panel: 1, board: 1, panels: 1, now: 1, min_kb: 1, mode: 1, favs: 1, health: 1, wifi: 1, crash: 1, log: 1 };
    const other = [];
    for (const [k, v] of Object.entries(r)) if (!top[k]) other.push(k + " " + JSON.stringify(v));
    for (const src of [h, w]) for (const [k, v] of Object.entries(src)) if (!known[k]) other.push(k + " " + JSON.stringify(v));
    if (other.length) add("Other details", other.join(", "));
    return rows;
  };
  const showReport = () => {
    const facts = $("#reportFacts");
    facts.textContent = "";
    $("#reportRawBtn").hidden = !reportDoc;
    if (!reportDoc) {
      $("#reportRaw").hidden = true;
      return;
    }
    const body = reportBody();
    for (const [k, v] of reportFacts(body.report)) facts.append(el("dt", null, k), el("dd", null, v));
    const longText = (label, text) => {
      if (!text) return;
      const d = el("dd", "rlong");
      d.appendChild(el("pre", null, text));
      facts.append(el("dt", null, label), d);
    };
    longText("Crash report", body.report.crash && body.report.crash.report);
    longText("Log lines", body.report.log && body.report.log.lines);
    $("#reportRaw").textContent = JSON.stringify(body, null, 2);
  };
  const readReport = async () => {
    const n = ++reportRead;
    reportDoc = null;
    const status = $("#reportStatus");
    status.textContent = "Reading the panel's report...";
    showReport();
    let text = "Couldn't read the panel's report. Close this and open it again.";
    try {
      const ctl = new AbortController();
      const t = setTimeout(() => ctl.abort(), 15000);
      const r = await fetch("/gameday/report", { cache: "no-store", signal: ctl.signal });
      const d = await r.json().catch(() => null);
      clearTimeout(t);
      if (n !== reportRead) return;
      if (r.ok && d && d.v === 1) {
        reportDoc = d;
        text = "Everything below goes with your email and what you wrote.";
      } else if (r.status === 404) {
        text = "This panel's firmware can't gather a report. Install the latest update, or email support@gameday-scoreboard.com.";
      } else if (d && d.error) {
        text = "Couldn't read the panel's report (" + d.error + "). Close this and open it again.";
      }
    } catch (_) {
      if (n !== reportRead) return;
    }
    status.textContent = text;
    showReport();
  };
  const reportSend = $("#reportSend");
  const closeReport = () => {
    reportRead++;
    $("#reportModal").classList.remove("open");
  };
  $("#reportOpen").onclick = () => {
    $("#reportMsg").textContent = reportSending ? "Your earlier report is still sending..." : reportLast;
    reportLast = "";
    reportSend.hidden = false;
    reportSend.textContent = "Send";
    $("#reportSent").open = false;
    $("#reportRaw").hidden = true;
    $("#reportRawBtn").textContent = "Show the raw report";
    $("#reportRawBtn").setAttribute("aria-expanded", "false");
    $("#reportModal").classList.add("open");
    if ($("#reportEmail").value) $("#reportText").focus(); else $("#reportEmail").focus();
    readReport();
  };
  // ---- a new beta: what changed and what to try ----------------------------
  // scripts/beta_notes.py writes the file for each beta. Shown once per beta
  // in this browser, on a panel with Follow beta on that runs that beta.
  const BETA_NOTES = "https://install.gameday-scoreboard.com/firmware/waveshare-beta/beta-notes.json";
  let betaAsked = "";  // the version whose notes were read, or found missing
  let betaDoc = null;  // notes waiting to be shown
  let betaShown = "";  // the version whose notes are on the page now
  const betaSeen = (v) => {
    try {
      if (v === undefined) return localStorage.getItem("betaSeen") || "";
      localStorage.setItem("betaSeen", v);
    } catch (_) {}
    return "";
  };
  const betaList = (host, title, rows, more, draw) => {
    if (!rows.length) return;
    host.appendChild(el("h3", null, title));
    const list = host.appendChild(el("ul"));
    rows.slice(0, 3).forEach((r) => list.appendChild(draw(r)));
    if (!more.length) return;
    const btn = host.appendChild(el("button", "linkbtn", "Show all " + more.length));
    btn.type = "button";
    btn.onclick = () => {
      list.replaceChildren(...more.map(draw));
      btn.remove();
    };
  };
  function betaNews() {
    const version = String((S && S.version) || "").replace(/^v/, "");
    if (!S || !S.beta || !version.includes("-beta.") || betaSeen() === version) return;
    if (betaAsked !== version) {
      betaAsked = version;
      betaDoc = null;
      fetch(BETA_NOTES, { cache: "no-cache" }).then((r) => (r.ok ? r.json() : null)).then((d) => {
        // The site has the newest beta's notes only.
        if (!d || d.v !== 1 || d.version !== version || betaAsked !== version) return;
        betaDoc = d;
        betaNews();
      }).catch(() => {});
      return;
    }
    // Setup, the scorekeeper and an open box go first; the next state brings this back.
    if (!betaDoc || S.setup === false || !$("#wiz").hidden || !$("#keeper").hidden || topBox()) return;
    const news = betaDoc.new || [], all = betaDoc.changes || [], tries = betaDoc.try || [];
    const body = $("#betaBody");
    body.replaceChildren();
    $("#betaTitle").textContent = "New beta: v" + version;
    betaList(body, "What's new", news.length ? news : all, news.length || all.length > 3 ? all : [], (t) => el("li", null, t));
    betaList(body, "Try these", tries, tries.length > 3 ? tries : [], (t) => {
      const li = el("li", "try");
      li.appendChild(el("b", null, t.do));
      if (t.see) li.appendChild(el("span", null, t.see));
      return li;
    });
    betaShown = version;
    betaDoc = null;
    $("#betaModal").classList.add("open");
    $("#betaDone").focus();
  }
  const closeBeta = () => {
    betaSeen(betaShown);
    $("#betaModal").classList.remove("open");
  };
  $("#betaDone").onclick = closeBeta;
  $("#betaBroken").onclick = () => { closeBeta(); $("#reportOpen").click(); };
  $("#betaModal").onclick = (ev) => { if (ev.target.id === "betaModal") closeBeta(); };
  document.addEventListener("keydown", (ev) => { if (ev.key === "Escape" && $("#betaModal").classList.contains("open")) closeBeta(); });

  $("#reportCancel").onclick = closeReport;
  $("#reportModal").onclick = (ev) => { if (ev.target.id === "reportModal") closeReport(); };
  document.addEventListener("keydown", (ev) => { if (ev.key === "Escape" && $("#reportModal").classList.contains("open")) closeReport(); });
  $("#reportLog").onchange = showReport;
  $("#reportEmail").oninput = showReport;
  $("#reportText").oninput = showReport;
  $("#reportRawBtn").onclick = () => {
    const raw = $("#reportRaw");
    raw.hidden = !raw.hidden;
    $("#reportRawBtn").textContent = raw.hidden ? "Show the raw report" : "Hide the raw report";
    $("#reportRawBtn").setAttribute("aria-expanded", String(!raw.hidden));
  };
  $("#reportForm").onsubmit = async (ev) => {
    ev.preventDefault();
    const msg = $("#reportMsg");
    const body = reportBody();
    if (!REPORT_EMAIL.test(body.email)) { msg.textContent = "Type the email address we should reply to."; return; }
    if (body.what.length < 5) { msg.textContent = "Tell us what happened."; return; }
    if (!reportDoc) { msg.textContent = "The panel's report isn't ready yet. Wait for it under What gets sent."; return; }
    reportSend.disabled = true;
    reportSending = true;
    reportLast = "";
    msg.textContent = "Sending...";
    const n = reportRead;
    let r = null;
    let status = 0;
    const ctl = new AbortController();
    const t = setTimeout(() => ctl.abort(), 20000);
    try {
      const res = await fetch(REPORT_TO, { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body), signal: ctl.signal, cache: "no-store" });
      status = res.status;
      r = await res.json().catch(() => null);
    } catch (_) {
    } finally {
      clearTimeout(t);
    }
    reportSend.disabled = false;
    reportSending = false;
    const sent = !!(r && r.ok);
    const text = sent
      ? "Sent." + (r.ticket ? " Your ticket number is " + r.ticket + "." : "") + " We'll reply to " + body.email + " within one business day."
      : r && typeof r.error === "string" && r.error
      ? r.error + (Array.isArray(r.details) && r.details.length ? " " + r.details.join(" ") : "")
      // A timeout can come after support took the report, so retrying could file it twice.
      : ctl.signal.aborted ? "Support didn't answer in time. Your report may have arrived: check your email before you try again."
      : status ? "Support couldn't take the report (HTTP " + status + "). Try again in a minute."
      : "Couldn't reach Game Day support. Check that this phone or computer is online, then try again.";
    if (n !== reportRead) {
      // Closed while this was on its way. Words typed since are a new report
      // and stay. Words left as they went are cleared once it's in, so Send
      // can't file it twice. The outcome shows now if the box is open again,
      // else on the next open.
      if (sent && $("#reportText").value.trim() === body.what) {
        $("#reportText").value = "";
        showReport();
      }
      if ($("#reportModal").classList.contains("open")) msg.textContent = text;
      else reportLast = text;
      return;
    }
    msg.textContent = text;
    if (sent) {
      reportSend.hidden = true;
      $("#reportText").value = "";
      showReport();
      return;
    }
    reportSend.textContent = "Try again";
  };

  // ---- your panels -----------------------------------------------------
  // Every Game Day panel on the network, drawn from what panels.js finds. The
  // button beside the name shows once there's another one; with just this
  // panel the list is only a row on the Device tab.
  const PANS_SHOT_MS = 3000;
  const pans = makePanelFinder(() => renderPans());
  const pansCards = new Map();  // name -> {n: the card, seq, shot: its last picture's size, busy}
  // Panels the owner said aren't theirs, by name, kept in this browser: a
  // neighbor's on the same Wi-Fi. The Team up switch, Turn all off and the
  // count leave them out. Each panel's page keeps its own, so a link to
  // another one carries what was said after the addresses, with when:
  // "not:gameday-aba970:mja1b2c3", or "own:" once it's theirs after all. The
  // later word counts, so an old one on another page doesn't undo a tap here.
  // Firmware from before this drops them as no address.
  const WHOSE = "whosepanels";
  const WHOSE_MAX = 24;    // as many panels as the list keeps
  const whose = new Map();  // name -> when it was said not to be theirs, or minus when it was said to be
  const notMine = (name) => whose.get(name) > 0;
  // One read back or from a link: never from the future, and never in place of
  // another panel's when there's no room, so a link can't push those out.
  const heardWhose = (name, at) => {
    at = Math.sign(at) * Math.min(Math.abs(at), Date.now());
    if (!/^[A-Za-z0-9-]{1,31}$/.test(name) || !at || Math.abs(at) <= Math.abs(whose.get(name) || 0)) return;
    if (whose.has(name) || whose.size < WHOSE_MAX) whose.set(name, at);
  };
  // Another tab may have written since this one read, so each write reads first.
  const readWhose = () => { try { for (const [n, at] of JSON.parse(localStorage.getItem(WHOSE)) || []) heardWhose(n, at); } catch (_) {} };
  const saveWhose = () => { try { localStorage.setItem(WHOSE, JSON.stringify([...whose])); } catch (_) {} };
  const setMine = (name, mine) => {
    readWhose();
    whose.delete(name);
    while (whose.size >= WHOSE_MAX) whose.delete(whose.keys().next().value);
    whose.set(name, mine ? -Date.now() : Date.now());
    saveWhose();
  };
  readWhose();
  for (const word of (askedPans || "").split(",")) {
    const [, not, name, at] = /^(not|own):([A-Za-z0-9-]+):([0-9a-z]{1,9})$/.exec(word) || [];
    if (name) heardWhose(name, (not === "not" ? 1 : -1) * parseInt(at, 36));
  }
  if (whose.size) saveWhose();
  const panLink = (p) => {
    const url = pans.link(p, here());
    if (!whose.size) return url;
    return url + (url.includes(";p=") ? "," : ";p=") + [...whose].map(([n, at]) => (at > 0 ? "not:" : "own:") + n + ":" + Math.abs(at).toString(36)).join();
  };
  const pansModal = $("#pansModal");
  const pansIsOpen = () => pansModal.classList.contains("open");
  let pansShotTimer = 0;
  let pansBack = null;     // what had the focus before the list opened
  let pansScanned = "";    // how the last whole-network search ended
  const panLine = (p) => {
    if (p.state === "gone") return p.seen ? "Last seen " + panWhen(p.seen) : "Not answering";
    if (p.state === "wait") return "Connecting";
    if (!p.me.on) return "Panel is off";
    if (p.me.dark) return "Screen off for the night";
    if (p.me.page === "Smart board") return "Showing the Smart board";
    if (p.me.page && p.me.page !== "Scoreboard") return PAGE_WORDS[p.me.page] || "Showing " + p.me.page;
    return String(p.me.line || "").replace(/ \| /g, " · ") || "Showing the scoreboard";
  };
  const panWhen = (ms) => {
    const d = new Date(ms);
    const time = d.toLocaleTimeString([], { hour: "numeric", minute: "2-digit" });
    return d.toDateString() === new Date().toDateString() ? time : d.toLocaleDateString([], { month: "short", day: "numeric" }) + ", " + time;
  };
  // The page is plain http, where browsers keep navigator.clipboard away.
  const copyText = (text) => {
    const t = el("textarea");
    t.value = text;
    t.style.cssText = "position:fixed;top:0;opacity:0";
    document.body.appendChild(t);
    t.select();
    let ok = false;
    try { ok = document.execCommand("copy"); } catch (_) {}
    t.remove();
    toast(ok ? "Copied " + text : "Couldn't copy. Press and hold the address instead.");
  };
  const panCard = (name) => {
    const n = el("div", "pan");
    n.setAttribute("role", "listitem");
    n.innerHTML = `
      <div class="panshot"><canvas width="128" height="64" hidden></canvas><span></span></div>
      <div class="pantext">
        <div class="panname"><a></a><b class="pantag" hidden>You're here</b></div>
        <div class="panline"></div>
      </div>
      <button class="sw round panpower"><svg class="cico" viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3.5v8"/><path d="M6.8 7.2a7.5 7.5 0 1 0 10.4 0"/></svg></button>
      <button class="btn panforget" hidden>Remove</button>
      <div class="panmeta"><button class="panaddr"></button><button class="panaddr"></button><button class="panmine" hidden>It's mine</button><span class="panabout"><span class="pansize"></span><span class="panver"></span></span></div>`;
    const card = { n, seq: "", busy: false, drawn: "" };
    n.querySelector(".panpower").onclick = async () => {
      const p = pans.list().find((x) => x.name === name);
      if (!p || !p.me) return;
      if (!(await pans.power(name, !p.me.on))) toast(p.label + " did not respond. Try again.");
      else if (p.self) scheduleState(300);
    };
    n.querySelector(".panforget").onclick = () => pans.forget(name);
    n.querySelector(".panmine").onclick = () => { setMine(name, true); renderPans(); };
    for (const b of n.querySelectorAll(".panaddr")) b.onclick = () => copyText(b.textContent);
    return card;
  };
  const panDraw = (card, p) => {
    const { n } = card;
    const q = (sel) => n.querySelector(sel);
    const set = (node, text) => { if (node.textContent !== text) node.textContent = text; };
    n.classList.toggle("here", p.self);
    n.classList.toggle("gone", p.state === "gone");
    const a = q("a");
    set(a, p.label);
    if (p.self) a.removeAttribute("href");
    else a.href = panLink(p);
    const other = !p.self && notMine(p.name);
    q(".pantag").hidden = !p.self && !other;
    q(".pantag").classList.toggle("other", other);
    set(q(".pantag"), other ? "Not yours" : "You're here");
    q(".panmine").hidden = !other;
    q(".panmine").setAttribute("aria-label", p.label + " is mine");
    set(q(".panline"), panLine(p));
    const on = !!(p.me && p.me.on);
    const power = q(".panpower");
    power.hidden = p.state !== "ok";
    setOn(power, on, "aria-pressed");
    power.setAttribute("aria-label", "Turn " + p.label + (on ? " off" : " on"));
    q(".panforget").hidden = p.state !== "gone" || p.self;
    q(".panforget").setAttribute("aria-label", "Remove " + p.label + " from the list");
    const [ip, host] = n.querySelectorAll(".panaddr");
    set(ip, p.ip);
    ip.setAttribute("aria-label", "Copy " + p.ip);
    set(host, p.name + ".local");
    host.setAttribute("aria-label", "Copy " + p.name + ".local");
    set(q(".pansize"), p.me && p.me.w ? p.me.w + "x" + p.me.h : "");
    set(q(".panver"), p.me && p.me.version ? (p.me.update ? "Update ready" : "v" + p.me.version) : "");
    q(".panver").classList.toggle("due", !!(p.me && p.me.update));
    // A dark or missing panel has no picture: the last one would be a lie.
    if (p.state !== "ok" || !p.me.on || p.me.dark) panShot(card, { drawn: p.state === "ok" ? "dark" : p.state });
  };
  const panShot = (card, s) => {
    const c = card.n.querySelector("canvas");
    const words = card.n.querySelector(".panshot span");
    c.hidden = !s.buf;
    words.textContent = s.buf ? "" : s.drawn === "effects" ? "Playing an effect" : s.drawn === "dark" ? "Screen off" : s.drawn === "gone" ? "Not answering" : "";
    card.seq = s.buf ? s.seq : "";
    if (!s.buf) return;
    if (c.width !== s.w || c.height !== s.h) { c.width = s.w; c.height = s.h; }
    const g = c.getContext("2d");
    const img = g.createImageData(s.w, s.h);
    for (let i = 0; i < s.buf.length; i++) {
      const v = s.buf[i];
      img.data[i * 4] = (v >> 11) * 255 / 31;
      img.data[i * 4 + 1] = ((v >> 5) & 63) * 255 / 63;
      img.data[i * 4 + 2] = (v & 31) * 255 / 31;
      img.data[i * 4 + 3] = 255;
    }
    g.putImageData(img, 0, 0);
  };
  // A picture of each panel in view every few seconds, one request at a time each.
  const pansShots = () => {
    clearTimeout(pansShotTimer);
    if (!pansIsOpen()) return;
    if (!document.hidden) {
      const box = $(".pans-sheet").getBoundingClientRect();
      for (const p of pans.list()) {
        const card = pansCards.get(p.name);
        if (!card || card.busy || p.state !== "ok" || !p.me.on || p.me.dark) continue;
        const r = card.n.getBoundingClientRect();
        if (r.bottom < box.top || r.top > box.bottom) continue;
        card.busy = true;
        const shot = async (tries) => {
          const s = await pans.screen(p.name, card.seq);
          // A panel nobody has watched lately starts copying its screen when asked.
          if (!s && tries && pansIsOpen()) return setTimeout(() => shot(tries - 1), 400);
          card.busy = false;
          const now = pans.list().find((x) => x.name === p.name);
          if (s && !s.same && now && now.state === "ok" && now.me.on && !now.me.dark) panShot(card, s);
        };
        shot(2);
      }
    }
    pansShotTimer = setTimeout(pansShots, PANS_SHOT_MS);
  };
  const renderPans = () => {
    renderOffer();
    const list = pans.list();
    const others = list.filter((p) => !p.self && p.state !== "wait");
    const heard = list.filter((p) => p.state === "ok");
    const live = heard.filter((p) => !notMine(p.name));
    const count = plural(Math.max(1, live.length), "panel");
    $("#pansPill").hidden = !others.length;
    $("#pansPill span").textContent = count;
    $("#pansPill").setAttribute("aria-label", "Your panels, " + count + " on this network");
    $("#pansRow").hidden = !list.length;
    $("#pansHint").dataset.n = others.length ? count : pans.looking() ? "Looking" : "Just this one";
    rowsSoon();
    $("#pansHint").textContent = others.length ? count + " on this network." : pans.looking() ? "Looking for other panels." : "Just this one on this network. Another Game Day panel shows up here by itself.";
    if (!pansIsOpen()) return;
    $("#pansSub").textContent = Math.max(1, live.length) + " on this network" + (heard.length > live.length ? ", and " + (heard.length - live.length) + " not yours" : "");
    const can = teamCan();
    $("#pansTeam").hidden = !can.length;
    setOn($("#pansTeamSw"), S && S.teamup !== "off" && can.every((p) => p.me.teamup !== "off"), "aria-pressed");
    const all = $("#pansAll");
    all.hidden = live.length < 2;
    all.textContent = live.some((p) => p.me.on) ? "Turn all off" : "Turn all on";
    const box = $("#pansList");
    for (const [name, card] of pansCards) {
      if (list.some((p) => p.name === name)) continue;
      card.n.remove();
      pansCards.delete(name);
    }
    list.forEach((p, i) => {
      let card = pansCards.get(p.name);
      if (!card) pansCards.set(p.name, card = panCard(p.name));
      panDraw(card, p);
      // Moved only when its place changed, so a card keeps the focus.
      if (box.children[i] !== card.n) box.insertBefore(card.n, box.children[i] || null);
    });
    const s = pans.scan();
    $("#pansScan").textContent = s ? "Stop" : "Search the whole network";
    $("#pansStatus").textContent = s ? "Searching every address: " + Math.floor(100 * s.done / s.total) + "%"
      : pansScanned ? pansScanned
        : pans.looking() ? "Looking for panels"
          : others.length ? "One missing? Some Wi-Fi networks hide devices from each other."
            : "Have another panel? If it's on this Wi-Fi and isn't here, search for it.";
  };
  const pansClose = () => {
    if (!pansIsOpen()) return;
    pansModal.classList.remove("open");
    clearTimeout(pansShotTimer);
    pans.watch(false);
    if (pansBack) pansBack.focus();
  };
  const pansShow = (ev) => {
    pansBack = ev.currentTarget;
    pansScanned = "";
    pansModal.classList.add("open");
    pans.watch(true);
    renderPans();
    pansShots();
    $("#pansClose").focus();
  };
  $("#pansPill").onclick = $("#pansOpen").onclick = pansShow;
  $("#pansClose").onclick = pansClose;
  pansModal.onclick = (ev) => { if (ev.target === pansModal) pansClose(); };
  document.addEventListener("keydown", (ev) => { if (ev.key === "Escape") pansClose(); });
  $("#pansAll").onclick = async () => {
    const live = pans.list().filter((p) => p.state === "ok" && !notMine(p.name));
    const on = !live.some((p) => p.me.on);
    const missed = (await Promise.all(live.map(async (p) => ((await pans.power(p.name, on)) ? "" : p.label)))).filter(Boolean);
    if (missed.length) toast(missed.join(", ") + " did not respond. Try again.");
    scheduleState(300);
  };
  // ---- Team up's offer --------------------------------------------------
  // Asked once, at the top of Home, when this page finds another panel that
  // can team up. The answer is saved on the panels (teamask), so another
  // phone or an app doesn't ask again.
  const offer = {
    said: "",         // "on" or "off" once answered here, until another tab opens
    turned: [],       // the ones it turned on, for Undo
    missed: [],       // the ones that didn't answer Link them, or Undo
    undo: false,      // Undo was pressed, and missed are the ones it didn't reach
    unsure: [],       // of those, the ones that never answered at all
    at: 0,            // when they were
    picking: false,   // a switch on the card was tapped, so it stays with every panel off
    busy: false,
    shots: new Map(), // name -> a small picture of its screen (panShot)
  };
  const TEAM_WAIT_MS = 15000;  // by then the panels have heard each other, or the Wi-Fi keeps them apart
  const COUNTS = ["", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine"];
  // The other panels here that have Team up, answering now: every one for the
  // card, which asks whose they are, and the owner's own for the switch.
  const teamAll = () => (S && S.teamup !== undefined ? pans.list().filter((p) => !p.self && p.state === "ok" && p.me.teamup !== undefined) : []);
  const teamCan = () => teamAll().filter((p) => !notMine(p.name));
  // One at a time to each panel, the others first. mode undefined: Not now. Returns the ones that took it.
  const teamSet = async (list, mode) => {
    const took = await Promise.all(list.map(async (p) => ((await pans.team(p.name, mode)) ? p : null)));
    const missed = list.filter((p) => !took.includes(p));
    if (missed.length) toast(missed.map((p) => p.label).join(", ") + " did not respond. Try again.");
    return took.filter(Boolean);
  };
  // A big score of the first favorite whose sport's scores run from panel to panel.
  const TEAM_SHOWS = { football: "a touchdown", baseball: "a home run", hockey: "a goal", soccer: "a goal" };
  const teamShow = () => {
    for (const f of S.favs || []) {
      const what = f && f.id && !f.btn && TEAM_SHOWS[sportOf(f.l)];
      if (what) return { key: refKey(f), what };
    }
    return null;
  };
  const offerShot = async (name, tries) => {
    const s = await pans.screen(name, "");
    if (!s && tries && offer.shots.has(name)) return setTimeout(() => offerShot(name, tries - 1), 400);
    const card = offer.shots.get(name);
    if (s && card) panShot(card, s);
  };
  const offerShots = (list) => {
    const key = list.map((p) => p.name).join();
    if (offer.shotKey === key) return;
    offer.shotKey = key;
    offer.shots.clear();
    const box = $("#toShots");
    box.textContent = "";
    for (const p of list) {
      const n = el("div");
      n.innerHTML = '<div class="panshot"><canvas width="128" height="64" hidden></canvas><span></span></div>';
      n.append(el("small", null, p.label));
      offer.shots.set(p.name, { n, seq: "" });
      box.append(n);
      if (p.me.on && !p.me.dark) offerShot(p.name, 2);
      else panShot(offer.shots.get(p.name), { drawn: "dark" });
    }
  };
  const offerBtn = (text, cls, run) => {
    const b = el("button", "btn" + (cls ? " " + cls : ""), text);
    b.onclick = async () => {
      if (offer.busy) return;
      offer.busy = true;
      for (const x of $("#toActs").children) x.disabled = true;
      await run();
      offer.busy = false;
      offer.sig = "";
      renderOffer();
    };
    return b;
  };
  const renderOffer = () => {
    const box = $("#teamOffer");
    if (!S || offer.busy) return;
    const list = pans.list();
    const self = list.find((p) => p.self);
    // One list for all of these: each call makes its own copies of the panels.
    const can = teamAll(), mine = can.filter((p) => !notMine(p.name));
    const on = mine.filter((p) => p.me.teamup !== "off");
    // A panel put beside a team can join it. With the others off, one Not now is everyone's.
    // With only a neighbor's panel here there's nobody to team up with.
    const ask = S.setup !== false && S.teamup === "off" && S.teamask === true && can.length > 0 && (mine.length > 0 || offer.picking)
      && (on.length > 0 || mine.every((p) => p.me.teamask !== false));
    box.hidden = !self || !(offer.said || ask);
    if (box.hidden) return;
    const old = list.filter((p) => !p.self && p.state === "ok" && p.me.teamup === undefined);
    const off = can.filter((p) => !on.includes(p));
    const heard = (S.team || []).length > 0;
    const late = Date.now() - offer.at > TEAM_WAIT_MS;
    const show = teamShow();
    offerShots([self].concat(can).slice(0, 3));
    // Redrawn only when what it says changes, so a button keeps the focus.
    const sig = JSON.stringify([offer.said, offer.undo, offer.missed.map((p) => p.label), heard, late, show, on.map((p) => p.label), off.map((p) => [p.label, notMine(p.name)]), old.map((p) => p.label)]);
    if (sig === offer.sig) return;
    offer.sig = sig;
    const picks = $("#toPicks"), acts = $("#toActs");
    const focused = picks.contains(document.activeElement) ? document.activeElement.dataset.name : "";
    picks.textContent = acts.textContent = "";
    if (offer.said === "off") {
      $("#toTitle").textContent = "OK, each panel stays on its own";
      $("#toText").textContent = "Link scoreboards is in the panel list and on the Teams tab if you want it later.";
      return;
    }
    if (offer.said === "on") {
      const missed = offer.missed, who = missed.map((p) => p.label).join(", ");
      const are = missed.length > 1 ? " are" : " is", they = missed.length > 1 ? "They" : "It";
      $("#toTitle").textContent = !missed.length ? "Your scoreboards are linked now" : who + (!offer.undo ? are + " not linked yet" : missed.some((p) => offer.unsure.includes(p.name)) ? " may still be linked" : are + " still linked");
      $("#toText").textContent = missed.length ? they + " didn't answer. " + (offer.undo ? "Undo asks again." : "The others are linked now.")
        : heard ? "Change it any time on the Teams tab."
        : late ? "They haven't heard each other yet. If the others have a Link word, set the same one on the Teams tab. If not, your Wi-Fi may keep devices apart."
          : "They find each other in a few seconds.";
      if (missed.length && !offer.undo) {
        acts.append(offerBtn("Try again", "primary", async () => {
          const took = await teamSet(missed, S.teamup);
          offer.turned = offer.turned.concat(took);
          offer.missed = missed.filter((p) => !took.includes(p));
          offer.at = Date.now();
        }));
      } else if (show && heard && !missed.length) {
        acts.append(offerBtn("Show me " + show.what, "primary", async () => {
          await setGD({ celebnow: show.key });
        }));
      }
      acts.append(offerBtn("Undo", "", async () => {
        // One that didn't answer Link them may have joined all the same, so it's asked too
        if (!offer.undo) {
          offer.unsure = offer.missed.map((p) => p.name);
          offer.turned = offer.turned.concat(offer.missed);
        }
        // The card stays until every panel has answered, this one too
        const took = await teamSet(offer.turned, "off");
        offer.turned = offer.turned.filter((p) => !took.includes(p));
        const mineOff = S.teamup === "off" || await setGD({ teamup: "off" });
        offer.undo = true;
        offer.missed = offer.turned.concat(mineOff ? [] : [self]);
        if (!offer.missed.length) offer.said = "off";
      }));
      return;
    }
    const n = 1 + can.length;
    $("#toTitle").textContent = on.length ? "Link this scoreboard to your others?" : (COUNTS[n] || n) + " scoreboards here. Want to link them?";
    $("#toText").textContent = "Each shows a different live game, and your team's big scores run from one to the next.";
    const line = (label, small) => {
      const r = el("div", "ctl"), l = el("label", null, label);
      l.append(el("small", null, small));
      r.append(l);
      picks.append(r);
      return r;
    };
    line(self.label, "You're here");
    for (const p of on) line(p.label, "Linked");
    for (const p of off) {
      const sw = el("button", "sw");
      sw.dataset.name = p.name;
      sw.setAttribute("aria-label", "Link " + p.label);
      setOn(sw, !notMine(p.name), "aria-pressed");
      sw.onclick = () => {
        offer.picking = true;
        setMine(p.name, notMine(p.name));
        renderPans();
      };
      line(p.label, "Not yours? Switch it off.").append(sw);
      if (p.name === focused) sw.focus();
    }
    for (const p of old) line(p.label, "Needs an update first. It can join later.");
    const picked = () => off.filter((p) => !notMine(p.name));
    const yes = offerBtn(on.length ? "Link it" : "Link them", "primary", async () => {
      const mode = on.length ? on[0].me.teamup : "split";
      const asked = picked();
      const took = await teamSet(asked, mode);
      if (!took.length && !on.length) return;
      if (!(await setGD({ teamup: mode }))) return;
      Object.assign(offer, { said: "on", undo: false, turned: took, missed: asked.filter((p) => !took.includes(p)), at: Date.now(), shotKey: "" });
      // They hear each other within a few seconds, and the pictures follow.
      for (const ms of [3000, 6000, TEAM_WAIT_MS + 500]) setTimeout(() => { offer.shotKey = ""; fetchState(); }, ms);
    });
    yes.disabled = !on.length && !picked().length;
    acts.append(yes, offerBtn("No thanks", "", async () => {
      if (!(await setGD({ teamask: 0 }))) return;
      await teamSet(picked());
      offer.said = "off";
    }));
  };
  $("#pansTeamSw").onclick = async () => {
    const can = teamCan();
    const on = can.filter((p) => p.me.teamup !== "off");
    const all = S.teamup !== "off" && on.length === can.length;
    const mode = all ? "off" : S.teamup !== "off" ? S.teamup : on.length ? on[0].me.teamup : "split";
    offer.said = "";
    await teamSet(can.filter((p) => p.me.teamup !== mode), mode);
    if (S.teamup !== mode) await setGD({ teamup: mode });
    renderPans();
  };
  $("#pansScan").onclick = async () => {
    const s = pans.scan();
    if (s) { s.stop = true; return; }
    pansScanned = "";
    const found = await pans.startScan();
    pansScanned = found === null ? "" : found ? "Found " + plural(found, "more panel") : "No more panels found on this network.";
    renderPans();
  };
  offerLeft = () => { offer.said = ""; offer.picking = false; renderOffer(); };

  let streamTried = false;  // the event stream has opened or failed once this page load
  const connect = () => {
    if (es) es.close();
    streamAt = Date.now();
    es = new EventSource("/events");
    es.addEventListener("ping", (ev) => {
      setConn(true);
      answered();
      if (!ev.data) return;
      try {
        const p = JSON.parse(ev.data);
        if (p.title) { pingTitle = p.title; renderNick(); }
        if (p.comment) $("#ver").textContent = p.comment;
      } catch (_) {}
    });
    es.addEventListener("state", (ev) => {
      try { onState(JSON.parse(ev.data)); } catch (_) {}
    });
    // A stream that opens after an earlier try follows a restart, a move to
    // another network or a drop: the saved networks may have changed, and a
    // picture sent or deleted as the panel dropped off may be in or gone.
    es.onopen = () => {
      setConn(true);
      answered();
      // At page open the first read is usually still on its way.
      if (Date.now() - stateLanded > 1000) fetchState();
      if (streamTried) { loadNetworks(2); libLoad(2); }
      streamTried = true;
    };
    // A dropped stream is often only a phone waking up; ask the panel before
    // saying it's gone.
    es.onerror = () => { streamTried = true; setConn(false); fetchState(); };
  };
  connect();
  pans.start((askedPans || "").split(","), [libRead, fetchState(), loadNetworks(3)]);
})();
