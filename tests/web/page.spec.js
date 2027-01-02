// Device page (firmware/web/bundle.js) against mock_device.py. Each test
// resets the mock, optionally with state overrides, and checks what the page
// shows and what it posts back to /gameday/set.
const fs = require("fs");
const base = require("@playwright/test");
const { expect } = base;
const { stopClock } = require("./clock");

// Answer every off-device request locally so the suite needs no network.
// ESPN's scoreboard feeds the picker's "On now" tab and has no games unless a test routes one.
// Uncaught page errors fail the test.
const test = base.test.extend({
  page: async ({ page, baseURL }, use) => {
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    await page.route(
      (url) => url.origin !== new URL(baseURL).origin,
      (route) => route.fulfill({ status: 404, body: "" }),
    );
    await page.route("https://site.api.espn.com/**", (route) => route.fulfill({ json: { events: [] } }));
    await use(page);
    // Answer every read slowReads still holds before the browser closes.
    // Leave the page first so it sends no new ones.
    const reads = held.get(page);
    if (reads) {
      await page.goto("about:blank");
      while (reads.size) await Promise.all(reads);
    }
    // A state read can still be in a test's own route when it ends. Closing the
    // browser under it throws "Response has been disposed" and fails the test.
    await page.unrouteAll({ behavior: "ignoreErrors" });
    expect(errors, "uncaught errors on the page").toEqual([]);
  },
});

// wifi: the saved network list the mock answers with; undefined keeps the
// mock's default, null is firmware without the list.
const reset = (request, state, fail, wifi) =>
  request.post("/_reset", { data: wifi === undefined ? { state, fail } : { state, fail, wifi } });
// The panel's next board update: Game Status on every open event stream.
const push = (request, name = "Game Status", state) =>
  request.post("/_push?name=" + encodeURIComponent(name) + (state ? "&state=" + encodeURIComponent(state) : ""));
// Playlists post to the settings import (app.js setRequest); a post of only
// them reads back as the lists= text it stands for, so tests check it like a set.
const playlistsPost = (p) => {
  if (p.path !== "/gameday/settings") return null;
  let d;
  try { d = JSON.parse(p.body); } catch (_) { return null; }
  if (!d || !Array.isArray(d.lists) || Object.keys(d).some((k) => !["schema", "lists", "list"].includes(k))) return null;
  // A playlist's options come back as its @ tokens, in the firmware's order.
  const opts = (l) => (l.days ? ",@d:" + l.days + (l.start !== undefined ? ",@t:" + l.start + "-" + l.end : "") : "")
    + (l.only ? ",@only" : "") + ("today" in l ? (l.today ? ",@today:1" : ",@today:0") : "")
    + (l.color ? ",@c:" + l.color : "") + (l.icon ? ",@i:" + l.icon : "")
    + (l.lg || []).map((lg) => ",@lg:" + lg).join("");
  const q = { lists: d.lists.map((l) => l.n + "=" + l.t.join(",") + opts(l) + (l.lg === undefined ? ",@lg" : "")
    + (l.was === undefined ? "" : ",@was:" + l.was)).join(";") };
  if (d.list !== undefined) q.list = String(d.list);
  return q;
};
// The setup screen's walk=1, walk=0 and walk=2 posts are left out here; walks() has them.
const isWalk = (q) => Object.keys(q).length === 1 && "walk" in q;
const sets = async (request) =>
  (await (await request.get("/_log")).json())
    .map((p) => (p.path === "/gameday/set" ? p.q : playlistsPost(p)))
    .filter((q) => q && !isWalk(q));
const walks = async (request) =>
  (await (await request.get("/_log")).json())
    .filter((p) => p.path === "/gameday/set" && isWalk(p.q))
    .map((p) => p.q.walk);
const expectSet = (request, q) => expect.poll(() => sets(request)).toContainEqual(q);
// The leagues this build has, in kLeagues order: {key, tab, name, sport, games, college}.
const leagues = async (request) => (await request.get("/_leagues")).json();
// What Live games says with nothing picked: every league, or how many of them the panel reads.
const noTeamText = async (request, of) => {
  const all = of || (await (await request.get("/_leagues")).json()).filter((l) => l.games).length;
  const n = (await (await request.get("/gameday/state")).json()).live.length;
  return (n < all ? `${n} of ${all} leagues` : "Every league") + " until you add a team. Pick one under More leagues to follow only that league.";
};
const gameLeagues = async (request) => (await leagues(request)).filter((l) => l.games);
// Opens the sport a league is under in a list of sports, if it's shut.
const openSport = async (host, key) => {
  const b = host.locator(".sports .xrow", { has: host.page().locator(`[data-lg="${key}"], [data-sp="${key}"]`) }).locator(".xbtn");
  if ((await b.getAttribute("aria-expanded")) === "false") await b.click();
};
// A league's tab in the open team chooser, through More leagues when it has none yet.
const openLeague = async (page, lg) => {
  const own = page.locator(`.tabs button[data-lg="${lg}"]`);
  if (await own.isVisible()) return own.click();
  const more = page.locator('.tabs button[data-lg="more"]');
  if (await more.isVisible()) await more.click();
  await openSport(page.locator("#tiles"), lg);
  await page.locator(`#tiles .sports [data-lg="${lg}"]`).click();
  await expect(own).toHaveClass("on");
};
// The tabs on show, by league key.
const tabsShown = (page) => page.locator(".tabs button:visible").evaluateAll((bs) => bs.map((b) => b.dataset.lg));
// A choice made by hand leaves the focus in the dropdown; selectOption alone doesn't put it there.
const choose = async (sel, option) => {
  // A few choices are buttons, with the dropdown behind them out of sight.
  const at = await sel.evaluate((s, o) => (s.classList.contains("segged") ? [...s.options].findIndex((x) => (o.label ? x.label === o.label : x.value === String(o) || x.label === o)) : -1), option);
  if (at >= 0) return sel.locator("xpath=..").locator(".seg button").nth(at).click();
  await sel.focus();
  await sel.selectOption(option);
};
// For what the page does after a fresh read or two of the panel: on a busy
// machine that can pass the usual 5 seconds.
const patient = expect.configure({ timeout: 30000 });
// A tap that leaves the focus in the box or dropdown that has it, as Safari does.
const tapHeld = (host, name) => host.getByRole("button", { name, exact: true }).evaluate((b) => b.click());
// The page the panel is on: picked as Home Assistant or the app does, and as
// the Home tab names it.
const home = async (page) => { if (!(await page.locator("#showCard").isVisible())) await tab(page, "board"); };
const pickPage = async (page, name) => { await home(page); await page.request.post("/select/Select%20Page/set?option=" + encodeURIComponent(name)); };
const expectPage = async (page, name) => { await home(page); await expect(page.locator("#rotWhat")).toHaveText(name); };
// Firmware from before the list has a tile a page: the group, a tap on one, and the one marked.
const NO_LIST = { rots: null, rot: null, rotrow: null, rotgame: null, rothold: null, rotrows: null };
const pageTiles = (page) => page.getByRole("group", { name: "Choose what to show" });
const pickTile = (page, name) => pageTiles(page).getByRole("button", { name, exact: true }).click();
const expectTile = (page, name) => expect(pageTiles(page).locator('[aria-pressed="true"]')).toHaveText([name]);
// The playlists as the last post left them. A save reads the panel first, so with
// slow reads two saves in a row take longer than the usual 5 seconds.
const expectLists = (request, lists) =>
  expect.poll(async () => (await sets(request)).filter((q) => q.lists !== undefined).pop(), { timeout: 15000 }).toMatchObject({ lists });
const deviceState = async (request) => (await request.get("/gameday/state")).json();
// The entity control posts (/select/Effect/set?option=..., /number/Effect%20Speed/set?value=...)
const entityPosts = async (request) =>
  (await (await request.get("/_log")).json()).filter((p) => !p.path.startsWith("/gameday/")).map((p) => ({ path: p.path, q: p.q }));
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
// The panel's answer to the page's next save of a setting: its HTTP status.
// Ask before the tap. A save only shows in the mock's log when it arrives, so
// a reset right after expectSet can still catch it unanswered: it fails under
// the new fail list, and the page's second try lands among the test's next steps.
const saveAnswer = (page, key) => page.waitForResponse((r) => {
  const u = new URL(r.url());
  return u.pathname === "/gameday/set" && u.searchParams.has(key);
}).then((r) => r.status());

// A busy panel answers late. Each /gameday/state read is taken when it
// arrives and handed to the page `ms` later, so a read that left before a tap
// comes back with the settings from before it.
// A read held when the test ends would be answered while the browser closes
// ("Fetch response has been disposed"), so the page fixture waits for the
// reads held here.
// The wait must not be unrouteAll({ behavior: "wait" }). With two reads held,
// the first one answered turns Playwright's interception off. The second one
// then fails with "Route is already handled!".
const held = new WeakMap();
const slowReads = (page, ms) => {
  const reads = new Set();
  held.set(page, reads);
  return page.route("**/gameday/state*", async (route) => {
    const read = (async () => {
      const res = await route.fetch();
      await sleep(ms);
      await route.fulfill({ response: res });
    })();
    reads.add(read);
    try {
      await read;
    } finally {
      reads.delete(read);
    }
  });
};
// Holds the first /gameday/set for `ms` before it reaches the mock, so a later
// post sent alongside it would land first.
const slowFirstPost = (page, ms) => {
  let first = true;
  return page.route("**/gameday/set*", async (route) => {
    if (first) { first = false; await sleep(ms); }
    await route.continue();
  });
};
// Checks the texts every 100 ms for `ms`, so a late read that redraws the old
// value fails the test instead of slipping between two checks.
const staysAs = async (locator, texts, ms) => {
  for (const end = Date.now() + ms; Date.now() < end; await sleep(100))
    expect(await locator.allTextContents()).toEqual(texts);
};
// The page is four tabs (Home, Teams, Display, Device; Pictures too on a panel
// with a picture library) and only the
// open one shows, so a test opens a control's tab before it taps or sees it.
// A reload stays on the tab, which the address keeps.
const tab = (page, name) => page.locator(`.tabbar [data-tab="${name}"]`).click();
// The page saves nothing until it has read the panel's settings, and Add a
// favorite is off until then. A test whose first tap saves, or that checks what
// a default also shows, waits here after the page loads.
const settingsIn = (page) => expect(page.locator("#favAdd")).toBeEnabled();
// Opens a row's own page the way an owner does: its tab, then its row.
// Left out by the page itself, or by the card it is in. toBeHidden() passes for
// anything on a page that isn't open.
const left = (loc) => expect.poll(() => loc.evaluate((n) => {
  for (; n && !n.matches(".rowpage, .pane"); n = n.parentElement) if (n.hidden) return true;
  return false;
}), "left out of the page").toBe(true);
const open = async (page, at) => {
  const [name, row] = at.split("/");
  if (await page.locator(`#page-${name}-${row}`).isVisible()) return;
  if (at === "board/message") { await home(page); return page.locator("#doMsg").click(); }
  await tab(page, name);
  if (!(await page.locator(`#page-${name}-${row}`).isVisible())) await page.locator(`#row-${name}-${row}`).click();
};

const LIVE = {
  s: "IN", ts: 14, os: 10, p: 1, tt: 2, ot: 3, rz: true,
  c: "8:12 - 2nd", d: "3rd & 4 at PHI 18", lp: "Prescott pass to Lamb for 12 yards",
};

test("shows a live game and the settings from /gameday/state", async ({ page, request }) => {
  await reset(request);
  const g = (await (await request.get("/gameday/state")).json()).game;
  await reset(request, { game: { ...g, ...LIVE }, odds: false, status: "DAL 14 PHI 10 | 8:12 2nd" });
  await page.goto("/");
  await expect(page.locator("#gstate")).toHaveText("LIVE");
  await expect(page.locator("#tA .abbr")).toHaveText("DAL");
  await expect(page.locator("#tA .abbr")).toHaveClass(/poss/);
  await expect(page.locator("#tB .abbr")).toHaveText("PHI");
  await expect(page.locator("#sA")).toHaveText("14");
  await expect(page.locator("#sB")).toHaveText("10");
  await expect(page.locator("#clock")).toHaveText("8:12 - 2nd");
  await expect(page.locator("#down")).toHaveText("3rd & 4 at PHI 18");
  await expect(page.locator("#down")).toHaveClass(/rz/);
  await expect(page.locator("#tA .pips i.on")).toHaveCount(2);
  await expect(page.locator("#play")).toHaveText("Last play: Prescott pass to Lamb for 12 yards");
  await expect(page.locator("#ticker")).toHaveText("DAL 14 PHI 10 | 8:12 2nd");

  await expect(page.locator("#modes button.on")).toHaveText(/^Favorite teams/);
  await expect(page.locator("#favbar")).toBeVisible();
  await tab(page, "display");
  await open(page, "display/line");
  await expect(page.locator('.sw[data-set="down"]')).toHaveClass(/\bon\b/);
  await expect(page.locator('.sw[data-set="odds"]')).not.toHaveClass(/\bon\b/);
  // One situation switch per sport, shown for the sports the panel follows:
  // this one follows only football.
  await expect(page.getByRole("switch", { name: "Down and distance", exact: true })).toHaveAttribute("data-set", "down");
  await expect(page.getByRole("switch", { name: "Count and at-bat" })).toBeHidden();
  await expect(page.getByRole("switch", { name: "Match stats" })).toBeHidden();
  await open(page, "teams/favorites");
  await expect(page.locator("#favCtls .ctl.fav label")).toHaveText([
    /^1\. Dallas Cowboys/, /^2\. Houston Texans/, /^3\. Ole Miss Rebels/,
  ]);
  await open(page, "teams/play");
  await expect(page.locator('.sw[data-set="today"]')).not.toHaveClass(/\bon\b/);
  await open(page, "device/size");
  await expect(page.locator("#panels .panelpick.on")).toHaveAttribute("data-cols", "2");
  await open(page, "device/time");
  await expect(page.locator("#tzline")).toContainText("US Central");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).toHaveText("gameday-2f6a70.local");
  await expect(page.locator("#ver")).toHaveText("v1.5.4");
  await expect(page.locator("#credit")).toHaveText("© 2026 Brandon Harvey");
  await expect(page.locator(".foot a", { hasText: "GPLv3" })).toHaveAttribute("href", /NOTICE\.md$/);
  // A row per favorite, the one on the board marked.
  await tab(page, "board");
  await expect(page.locator("#upnextList .un.fav .n")).toHaveText(["DAL vs PHI", "HOU vs WSH", "MISS vs LSU"]);
  await expect(page.locator("#upnextList .un.shown .n")).toHaveText("DAL vs PHI");
});

test("an upcoming game shows kickoff and network", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await expect(page.locator("#clock")).toHaveText("Sun 3:25 PM");
  await expect(page.locator("#down")).toHaveText("on FOX");
  await expect(page.locator("#msg")).toBeHidden();
});

// ESPN lists a game with no kickoff time yet at midnight Eastern (Friday 11 PM
// in the page's US Central) and the panel marks it tbd: its day and "TBD".
test("a game with no kickoff time yet shows its day and TBD", async ({ page, request }) => {
  const sat = 1792814400; // 2026-10-24T04:00Z
  await reset(request);
  const g = (await deviceState(request)).game;
  const t = (abbr, name, id) => ({ l: "ncaa", id, abbr, name });
  await reset(request, {
    game: { ...g, id: "1", oa: "MINN", kick: sat, tbd: true, k: "Oct 24 TBD", detail: "TBD" },
    next: [{ slot: 1, t: t("IOWA", "Iowa Hawkeyes", 2294), id: "1", s: "PRE", kick: sat, tbd: true, oi: 135, oa: "MINN", ts: 0, os: 0, tv: "", detail: "TBD" }],
  });
  await page.goto("/");
  await expect(page.locator("#clock")).toHaveText("Oct 24 TBD");
  await expect(page.locator("#upnextList .un.fav .w")).toHaveText("Sat, Oct 24 TBD");
});

test("a favorite says no game scheduled only once ESPN said so", async ({ page, request }) => {
  const t = (abbr, name, id) => ({ l: "nfl", id, abbr, name });
  await reset(request, {
    mode: 4,
    game: { s: "NOT_FOUND", l: "nfl", why: "Waiting on ESPN" },
    next: [
      { slot: 1, t: t("DAL", "Dallas Cowboys", 6) },
      { slot: 2, t: t("HOU", "Houston Texans", 34), none: true },
    ],
  });
  await page.goto("/");
  await expect(page.locator("#msg")).toHaveText("Waiting on ESPN");
  await expect(page.locator("#upnextList .un.fav .w")).toHaveText(["Not checked yet", "No game scheduled"]);
});

test("a bowl or playoff game shows its name, other games none", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await expect(page.locator("#gname")).toBeHidden();

  const g = (await (await request.get("/gameday/state")).json()).game;
  await reset(request, { game: { ...g, gn: "Super Bowl LX" } });
  await page.reload();
  await expect(page.locator("#gname")).toBeVisible();
  await expect(page.locator("#gname")).toHaveText("Super Bowl LX");

  await reset(request, { game: { ...g, ...LIVE, gn: "Rose Bowl" } });
  await page.reload();
  await expect(page.locator("#gstate")).toHaveText("LIVE");
  await expect(page.locator("#gname")).toHaveText("Rose Bowl");

  await reset(request, { game: { s: "NOT_FOUND", l: "nfl", gn: "Rose Bowl" }, next: [] });
  await page.reload();
  await expect(page.locator("#gstate")).toHaveText("NO GAME");
  await expect(page.locator("#gname")).toBeHidden();
});

test("no game renders the empty board for favorites and for live modes", async ({ page, request }) => {
  await reset(request, { game: { s: "NOT_FOUND", l: "nfl" }, next: [] });
  await page.goto("/");
  await expect(page.locator("#board")).toHaveClass(/empty/);
  await expect(page.locator("#gstate")).toHaveText("NO GAME");
  await expect(page.locator("#msg")).toHaveText("None of your favorites has a game coming up");
  await expect(page.locator("#upnext")).toBeHidden();

  await reset(request, { mode: 2, game: { s: "NOT_FOUND", l: "ncaa" }, next: [] });
  await page.reload();
  await expect(page.locator("#msg")).toHaveText("No live games right now");
  await expect(page.locator("#livebar")).toBeVisible();

  await reset(request, { mode: 5, game: { s: "NOT_FOUND", l: "nfl" }, next: [] });
  await page.reload();
  await expect(page.locator("#msg")).toHaveText("No live games right now");
  await expect(page.locator("#livebar")).toBeVisible();

  // No favorites set: Favorites runs the live board, so it says the same
  await reset(request, { mode: 4, favs: [{}, {}, {}, {}], game: { s: "NOT_FOUND", l: "nfl" }, next: [] });
  await page.reload();
  await expect(page.locator("#msg")).toHaveText("No live games right now");
  await expect(page.locator("#favbar")).toBeVisible();
  await expect(page.locator("#favName")).toHaveText("Add a team to get started");
  // Its button opens the team picker.
  await page.locator("#favStart").click();
  await expect(page.getByRole("searchbox", { name: "Search every team" })).toBeFocused();
});

test("an empty board shows the panel's reason, and the default only when the panel has none", async ({ page, request }) => {
  await reset(request, { game: { s: "NOT_FOUND", l: "nfl", why: "Waiting on ESPN" }, next: [] });
  await page.goto("/");
  await expect(page.locator("#board")).toHaveClass(/empty/);
  await expect(page.locator("#gstate")).toHaveText("NO GAME");
  await expect(page.locator("#msg")).toHaveText("Waiting on ESPN");

  await reset(request, { game: { s: "NOT_FOUND", l: "nfl", why: "Getting ready" }, next: [] });
  await page.reload();
  await expect(page.locator("#msg")).toHaveText("Getting ready");

  // Favorites with teams has its own default, but the panel's reason wins
  await reset(request, { mode: 4, game: { s: "NOT_FOUND", l: "nfl", why: "Waiting on ESPN" }, next: [] });
  await page.reload();
  await expect(page.locator("#msg")).toHaveText("Waiting on ESPN");

  await reset(request, { game: { s: "NOT_FOUND", l: "nfl" }, next: [] });
  await page.reload();
  await expect(page.locator("#msg")).toHaveText("None of your favorites has a game coming up");
});

test("a device that never answers /gameday/state leaves the page waiting, not broken", async ({ page, request }) => {
  await reset(request, {}, ["state"]);
  await page.goto("/");
  // Entity controls still come from the event stream.
  await expect(page.locator("#quickCtls .ctl")).toHaveCount(2);
  await expect(page.locator("#showCard")).toBeVisible();
  await open(page, "display/line");
  await expect(page.locator("#panelCtls .ctl")).toHaveCount(1);
  await tab(page, "board");
  await expect(page.locator("#gstate")).toHaveText("WAITING");
  await expect(page.locator("#board")).toHaveClass(/empty/);
  await expect(page.locator("#modes button")).toHaveText([/^Favorite teams/, /^Live games/]);
});

test("What did I miss is off to start, and its switch posts catchup", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await open(page, "display/missed");
  const sw = page.getByRole("switch", { name: "Play the scores you missed", exact: true });
  await expect(sw).not.toHaveClass(/\bon\b/);
  await sw.click();
  await expectSet(request, { catchup: "1" });
  await expect(sw).toHaveClass(/\bon\b/);
  await sw.click();
  await expectSet(request, { catchup: "0" });
  // Firmware from before the setting sends no catchup key: no row.
  await reset(request, { catchup: null });
  await page.goto("/#display");
  await page.reload();
  await expect(page.locator("#row-display-celebrations")).toBeVisible();
  await expect(page.locator("#row-display-missed")).toBeHidden();
});

test("Diagnostics shows the Wi-Fi history, its drops and the weak-signal hint", async ({ page, request }) => {
  await reset(request, {});
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/diagnostics");
  await expect(page.locator("#rssi")).toHaveText("-61 dBm");
  await expect(page.locator("#wifiWeak")).toBeHidden();
  // Up an hour: every drop since start is in the day.
  await expect(page.locator("#wifiDrops")).toHaveText("1 since start");
  await expect(page.locator("#wifiLast")).toHaveText("Last: signal lost, 40 min ago, back in 42 s");
  await expect(page.locator("#wifiSpark .ln")).toHaveCount(1);
  await expect(page.locator("#wifiSpark .gap")).toHaveCount(1);
  await expect(page.locator("#wifiSpark")).toHaveAttribute("aria-label", "Signal over the last 1 h: -64 to -58 dBm");
  await expect(page.locator("#wifiFrom")).toHaveText("1 h ago");

  // A full day, weak for the last stretch, three drops in it of two kinds.
  const hist = Array(288).fill(-66);
  for (let i = 270; i < 288; i++) hist[i] = -80;
  await reset(request, { wifi: {
    rssi: -81, step: 300, hist, weak: true, drops: 5, day: 3, causes: { signal: 2, router: 1, roam: 4 },
    last: "router", last_ago: 7300,
  } });
  await page.reload();
  await open(page, "device/diagnostics");
  await expect(page.locator("#wifiWeak")).toBeVisible();
  await expect(page.locator("#wifiWeak")).toHaveText(/Move the panel closer to the router/);
  await expect(page.locator("#wifiDrops")).toHaveText("3 in 24 h");
  await expect(page.locator("#wifiLast")).toHaveText(
    "Last: dropped by the router, 2 h 2 min ago. 2 signal lost, 1 dropped by the router");
  await expect(page.locator("#wifiSpark")).toHaveAttribute("aria-label", /weak for 1 h 30 min$/);
  await expect(page.locator("#wifiFrom")).toHaveText("24 h ago");

  // No drops, and only a few minutes of history: no line yet.
  await reset(request, { wifi: { rssi: -55, step: 300, hist: [-55], weak: false, drops: 0, day: 0, causes: {} } });
  await page.reload();
  await open(page, "device/diagnostics");
  await expect(page.locator("#wifiDrops")).toHaveText("None");
  await expect(page.locator("#wifiLast")).toHaveText("");
  await expect(page.locator("#wifiSparkBox")).toBeHidden();

  // Firmware before the history: the rows stay hidden, Signal still comes from the RSSI sensor.
  await reset(request, { wifi: null });
  await page.reload();
  await open(page, "device/diagnostics");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).toHaveText("gameday-2f6a70.local");
  await left(page.locator("#wifiDiag"));
});

test("a failed settings post is retried once, then reported", async ({ page, request }) => {
  await reset(request, {}, ["set"]);
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/celebrations");
  await expect(page.locator('.sw[data-set="opp"]')).toHaveClass(/\bon\b/);
  await page.locator('.sw[data-set="opp"]').click();
  await expect(page.locator("#toast")).toHaveText("Device did not respond (HTTP 500). Try again.");
  expect(await sets(request)).toEqual([{ opp: "0" }, { opp: "0" }]);
  // The switch shows what the panel still has.
  await expect(page.locator('.sw[data-set="opp"]')).toHaveClass(/\bon\b/);
});

test("mode pills post the mode and swap the settings bar", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await expect(page.locator("#modes button.on")).toHaveText(/^Favorite teams/);
  await page.locator('#modes button[data-mode="5"]').click();
  await expectSet(request, { mode: "5" });
  await expect(page.locator("#modes button.on")).toHaveText(/^Live games/);
  await expect(page.locator("#livebar")).toBeVisible();
  await expect(page.locator("#favbar")).toBeHidden();

  // Switch every is on the Teams tab.
  await tab(page, "teams");
  // Its steps: 5 to 45 seconds, then 1 to 30 minutes, posted in seconds.
  await open(page, "teams/live");
  await expect(page.locator("#rotate option")).toHaveCount(35);
  await expect(page.locator("#rotate option").first()).toHaveText("5 s");
  await expect(page.locator("#rotate option").nth(5)).toHaveText("1 min");
  await expect(page.locator("#rotate option").last()).toHaveText("30 min");
  await expect(page.locator("#rotate")).toHaveValue("60");
  await page.locator("#rotate").selectOption("5");
  await expectSet(request, { rotsec: "5" });
  await expect(page.locator("#rotate")).toHaveValue("5");
  expect((await deviceState(request)).rotate).toBe(1); // older apps read a minute
  await page.locator("#rotate").selectOption("1800");
  await expectSet(request, { rotsec: "1800" });
  expect((await deviceState(request)).rotate).toBe(30);

  await tab(page, "board");
  await page.locator('#modes button[data-mode="4"]').click();
  await expectSet(request, { mode: "4" });
  await expect(page.locator("#favbar")).toBeVisible();
  await expect(page.locator("#livebar")).toBeHidden();
});

test("favorite teams mode shows each favorite and posts its settings", async ({ page, request }) => {
  const t = (abbr, name, id) => ({ l: "nfl", id, abbr, name });
  await reset(request, {
    mode: 4,
    shown: 2,
    locked: true,
    next: [
      { slot: 1, t: t("DAL", "Dallas Cowboys", 6), id: "1", s: "PRE", kick: 1792531500, oi: 21, oa: "PHI", ts: 0, os: 0, tv: "FOX", detail: "" },
      { slot: 2, t: t("HOU", "Houston Texans", 34), id: "5", s: "IN", kick: 1792520000, oi: 30, oa: "JAX", ts: 14, os: 10, tv: "CBS", detail: "8:12 - 2nd" },
    ],
  });
  await page.goto("/");
  await expect(page.locator("#favbar")).toBeVisible();
  await expect(page.locator("#favName")).toHaveText("Houston Texans are on");
  await expect(page.locator("#favStart")).toBeHidden();
  await expect(page.locator("#upnextList .un.fav .n")).toHaveText(["DAL vs PHI", "HOU vs JAX"]);
  await expect(page.locator("#upnextList .un.shown .w")).toHaveText("14 - 10 · 8:12 - 2nd");

  // Locked also covers the lead-in before kickoff and the stretch after the final.
  const g = (await deviceState(request)).next;
  await reset(request, { mode: 4, shown: 1, locked: true, next: g });
  await page.reload();
  await expect(page.locator("#favName")).toHaveText("Dallas Cowboys play soon");
  await reset(request, { mode: 4, shown: 2, locked: true, next: [g[0], { ...g[1], s: "POST", done: true }] });
  await page.reload();
  await expect(page.locator("#favName")).toHaveText("Houston Texans just finished");

  await tab(page, "teams");
  await open(page, "teams/play");
  await page.locator("#lockon").fill("200");
  await page.locator("#lockon").press("Enter");
  await expectSet(request, { lockon: "120" });
  await page.locator("#release").selectOption("300");
  await expectSet(request, { release: "300" });
  await expect(page.locator("#favrotate")).toBeHidden();
  await open(page, "teams/two");
  await choose(page.locator("#collide"), "1");
  await expectSet(request, { collide: "1" });
  await expect(page.locator("#favrotate")).toBeVisible();
  await page.locator("#favrotate").selectOption("15");
  await expectSet(request, { rotsec: "15" });
  await expect(page.locator("#favrotate")).toHaveValue("15");
});

test("the team picker searches the team list and adds a favorite", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await expect(page.locator("#modal")).toHaveClass(/open/);
  // On the first favorite's league
  await expect(page.locator(".tabs button.on")).toHaveText("NFL");
  await page.locator("#q").fill("eagles");
  await expect(page.locator("#tiles .tile .n")).toContainText(["Philadelphia Eagles", "Boston College Eagles"]);
  await page.locator("#tiles .tile", { hasText: "Philadelphia Eagles" }).click();
  await expectSet(request, { favs: "nfl:6,nfl:34,ncaa:145,nfl:21" });
  await expect(page.locator("#modal")).toHaveClass(/open/);
});

test("the picker opens on today's live games and adds a side", async ({ page, request }) => {
  const side = (homeAway, id, abbr, name, score) => ({ homeAway, score, team: { id, abbreviation: abbr, shortDisplayName: name } });
  await page.route("https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard*", (route) =>
    route.fulfill({
      json: {
        events: [{
          id: "401772001",
          date: "2026-10-11T20:25Z",
          status: { type: { state: "in", shortDetail: "8:12 - 2nd" } },
          competitions: [{ competitors: [side("home", "6", "DAL", "Cowboys", "14"), side("away", "21", "PHI", "Eagles", "10")] }],
        }],
      },
    }),
  );
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await expect(page.locator(".tabs button.on")).toHaveText("On now");
  await expect(page.locator("#tiles .gh")).toHaveText(["Live now"]);
  await expect(page.locator("#tiles .side.on .n")).toHaveText("Cowboys");
  await page.locator("#tiles .side", { hasText: "Eagles" }).click();
  await expectSet(request, { favs: "nfl:6,nfl:34,ncaa:145,nfl:21" });
});

test("the team search ignores periods, accents, apostrophes and hyphens", async ({ page, request }) => {
  const side = (homeAway, id, abbr, name) => ({ homeAway, score: "1", team: { id, abbreviation: abbr, shortDisplayName: name } });
  await page.route("https://site.api.espn.com/apis/site/v2/sports/football/college-football/scoreboard*", (route) =>
    route.fulfill({
      json: {
        events: [{
          id: "401772001",
          date: "2026-10-11T20:25Z",
          status: { type: { state: "in", shortDetail: "8:12 - 2nd" } },
          competitions: [{ competitors: [side("home", "62", "HAW", "Hawai'i"), side("away", "23", "SJSU", "San José St")] }],
        }],
      },
    }),
  );
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await page.locator("#favAdd").click();
  await expect(page.locator(".tabs button.on")).toHaveText("On now");
  await page.locator(".tabs button", { hasText: "NFL" }).click();
  const names = page.locator("#tiles .tile .n");
  for (const [typed, team] of [
    ["st louis", "St. Louis Blues"],
    ["St. Louis", "St. Louis Cardinals"],
    ["st johns", "St. John's Red Storm"],
    ["st. john\u2019s", "St. John's Red Storm"],
    ["hawaii", "Hawai'i Rainbow Warriors"],
    ["hawai\u02bbi", "Hawai'i Rainbow Warriors"],
    ["montreal", "CF Montréal"],
    ["montréal", "Montreal Canadiens"],
    ["san jose state", "San José State Spartans"],
    ["ragin cajuns", "Louisiana Ragin' Cajuns"],
    ["dc united", "D.C. United"],
    ["a&m corpus", "Texas A&M-Corpus Christi Islanders"],
    ["a&m-corpus", "Texas A&M-Corpus Christi Islanders"],
    ["miami (oh)", "Miami (OH) RedHawks"],
  ]) {
    await page.locator("#q").fill(typed);
    await expect(names.filter({ hasText: team }).first(), typed).toHaveText(team);
  }
  // Only the teams meant: every St. Louis team and no other.
  await page.locator("#q").fill("st louis");
  const battlehawks = (await gameLeagues(request)).some((l) => l.key === "ufl") ? ["St. Louis Battlehawks"] : [];
  await expect(names).toHaveText([...battlehawks, "St. Louis Cardinals", "St. Louis CITY SC", "St. Louis Blues"]);
  await page.locator("#q").fill("st zzzz");
  await expect(page.locator("#tiles .none")).toHaveText("No team matches");
  // The filter over today's games reads names the same way.
  await page.locator(".tabs button", { hasText: "On now" }).click();
  for (const [typed, school] of [["hawaii", "Hawai'i"], ["san jose st", "San José State"]]) {
    await page.locator("#q").fill(typed);
    await expect(page.locator("#tiles .side .n"), typed).toHaveText(["San José St", "Hawai'i"]);
    // Under the game, the school's teams in other leagues, not the one playing.
    await expect(names.first(), typed).toContainText(school);
    await expect(page.locator('#tiles .tile[data-key^="ncaa:"]'), typed).toHaveCount(0);
  }
});

test("an On now search that matches no game finds the team instead", async ({ page, request }) => {
  const side = (homeAway, id, abbr, name, score) => ({ homeAway, score, team: { id, abbreviation: abbr, shortDisplayName: name } });
  await page.route("https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard*", (route) =>
    route.fulfill({
      json: {
        events: [{
          id: "401772001",
          date: "2026-10-11T20:25Z",
          status: { type: { state: "in", shortDetail: "8:12 - 2nd" } },
          competitions: [{ competitors: [side("home", "6", "DAL", "Cowboys", "14"), side("away", "21", "PHI", "Eagles", "10")] }],
        }],
      },
    }),
  );
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await expect(page.locator(".tabs button.on")).toHaveText("On now");
  // The Stars aren't playing today: the teams that match, with their league, under a Teams heading.
  await page.locator("#q").fill("dallas stars");
  await expect(page.locator("#tiles .gh")).toHaveText(["Teams"]);
  await expect(page.locator("#tiles .tile .n")).toHaveText(["Dallas Stars"]);
  await expect(page.locator("#tiles .tile .a")).toHaveText("NHL · DAL");
  await expect(page.locator("#tiles .none")).toHaveCount(0);
  await page.locator("#tiles .tile", { hasText: "Dallas Stars" }).click();
  await expectSet(request, { favs: "nfl:6,nfl:34,ncaa:145,nhl:9" });
  await expect(page.locator("#tiles .tile.on .n")).toHaveText("Dallas Stars");
  await expect(page.locator(".tabs button.on")).toHaveText("On now");
  // A team that is playing shows its game, not a tile; the others that match come under it.
  await page.locator("#q").fill("eagles");
  await expect(page.locator("#tiles .gh")).toHaveText(["Live now", "Teams"]);
  await expect(page.locator("#tiles .side .n")).toHaveText(["Eagles", "Cowboys"]);
  await expect(page.locator("#tiles .tile .n")).toContainText(["Boston College Eagles"]);
  await expect(page.locator("#tiles .tile", { hasText: "Philadelphia Eagles" })).toHaveCount(0);
  await page.locator("#q").fill("philadelphia eagles");
  await expect(page.locator("#tiles .none")).toHaveCount(0);
  // Nothing matches at all: the old line.
  await page.locator("#q").fill("zzzz");
  await expect(page.locator("#tiles .none")).toHaveText("No game matches");
});

test("a league tab starts with that league's games today, finals folded, then its teams", async ({ page, request }) => {
  const side = (homeAway, id, abbr, name, score) => ({ homeAway, score, team: { id, abbreviation: abbr, shortDisplayName: name } });
  const ev = (id, date, state, detail, home, away, completed = true) => ({
    id, date, status: { type: { state, shortDetail: detail, completed } },
    competitions: [{ competitors: [side("home", ...home), side("away", ...away)] }],
  });
  let nflAsks = 0;
  await page.route("https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard*", (route) => {
    nflAsks++;
    return route.fulfill({
      json: {
        events: [
          ev("1", "2026-10-11T17:00Z", "post", "Final", ["6", "DAL", "Cowboys", "24"], ["21", "PHI", "Eagles", "20"]),
          ev("2", "2026-10-11T20:25Z", "in", "8:12 - 2nd", ["9", "GB", "Packers", "7"], ["3", "CHI", "Bears", "3"]),
          ev("3", "2026-10-12T00:20Z", "pre", "8:20 PM", ["12", "KC", "Chiefs", "0"], ["7", "DEN", "Broncos", "0"]),
          ev("4", "2026-10-11T17:00Z", "post", "Postponed", ["2", "BUF", "Bills", "0"], ["15", "MIA", "Dolphins", "0"], false),
        ],
      },
    });
  });
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  // A game is live, so the picker moves to On now; the NFL tab has the same games.
  await expect(page.locator(".tabs button.on")).toHaveText("On now");
  await openLeague(page, "nfl");
  await expect(page.locator("#tiles .gh")).toHaveText(["Live now", "Later today", "Final (1)", "Postponed or canceled (1)", "Teams"]);
  // The list On now just read is reused: no second ask for the tab.
  expect(nflAsks).toBe(1);
  // Finals and postponed games start folded; the live and later ones show.
  await expect(page.locator("#tiles .side:visible .n")).toHaveText(["Bears", "Packers", "Broncos", "Chiefs"]);
  await page.locator("#tiles summary", { hasText: "Final" }).click();
  await expect(page.locator("#tiles .side:visible .n")).toHaveText(["Bears", "Packers", "Broncos", "Chiefs", "Eagles", "Cowboys"]);
  // Then every NFL team, A to Z, after the games.
  await expect(page.locator("#tiles .tile")).toHaveCount(32);
  await expect(page.locator("#tiles .tile .n").first()).toHaveText("Arizona Cardinals");
  // The Cowboys are a favorite: checked on the game and on the team tile.
  await expect(page.locator("#tiles .side.on .n")).toHaveText("Cowboys");
  await expect(page.locator("#tiles .tile.on .n")).toContainText(["Dallas Cowboys"]);
  // A tap on a side adds the team, and its tile checks too.
  await page.locator("#tiles .side", { hasText: "Chiefs" }).click();
  await expectSet(request, { favs: "nfl:6,nfl:34,ncaa:145,nfl:12" });
  await expect(page.locator("#tiles .tile", { hasText: "Kansas City Chiefs" })).toHaveAttribute("aria-pressed", "true");
  // A league with nothing today: just the teams, no heading.
  await openLeague(page, "nhl");
  await expect(page.locator("#tiles .tile")).toHaveCount(32);
  await expect(page.locator("#tiles .gh")).toHaveCount(0);
  await expect(page.locator("#tiles .game")).toHaveCount(0);
  // A search on a league tab is teams only, from every league.
  await openLeague(page, "nfl");
  await page.locator("#q").fill("packers");
  await expect(page.locator("#tiles .tile .n")).toHaveText(["Green Bay Packers"]);
  await expect(page.locator("#tiles .game")).toHaveCount(0);
});

test("a league tab shows its teams at once and adds today's games when they arrive", async ({ page, request }) => {
  const side = (homeAway, id, abbr, name) => ({ homeAway, score: "0", team: { id, abbreviation: abbr, shortDisplayName: name } });
  let release;
  const held = new Promise((r) => (release = r));
  await page.route("https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard*", async (route) => {
    await held;
    return route.fulfill({
      json: {
        events: [{
          id: "3", date: "2026-10-12T00:20Z",
          status: { type: { state: "pre", shortDetail: "8:20 PM" } },
          competitions: [{ competitors: [side("home", "12", "KC", "Chiefs"), side("away", "7", "DEN", "Broncos")] }],
        }],
      },
    });
  });
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  // Nothing live, so it opens on the first favorite's league before the games come.
  await expect(page.locator(".tabs button.on")).toHaveText("NFL");
  await expect(page.locator("#tiles .tile")).toHaveCount(32);
  await expect(page.locator("#tiles .gh")).toHaveCount(0);
  release();
  await expect(page.locator("#tiles .gh")).toHaveText(["Later today", "Teams"]);
  await expect(page.locator("#tiles .side .n")).toHaveText(["Broncos", "Chiefs"]);
  await expect(page.locator(".tabs button.on")).toHaveText("NFL");
});

test("the On now tab asks ESPN for every college game, not the Top 25", async ({ page, request }) => {
  // Without groups= the college basketball scoreboard lists only ranked teams' games.
  const side = (homeAway, id, abbr, name) => ({ homeAway, score: "40", team: { id, abbreviation: abbr, shortDisplayName: name } });
  const asked = {};
  for (const [lg, path] of [["mcbb", "basketball/mens-college-basketball"], ["ncaa", "football/college-football"]]) {
    await page.route(`https://site.api.espn.com/apis/site/v2/sports/${path}/scoreboard*`, (route) => {
      asked[lg] = new URL(route.request().url()).searchParams;
      const events = lg !== "mcbb" ? [] : [{
        id: "401820001",
        date: "2026-02-14T19:00Z",
        status: { type: { state: "in", shortDetail: "12:30 - 2nd Half" } },
        competitions: [{ competitors: [side("home", "2006", "AKR", "Akron"), side("away", "2000", "ACU", "Abilene Chrstn")] }],
      }];
      return route.fulfill({ json: { events } });
    });
  }
  await reset(request, { mode: 5, live: ["ncaa", "mcbb"], live_auto: false });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await expect(page.locator(".tabs button.on")).toHaveText("On now");
  await expect(page.locator("#tiles .side .n")).toHaveText(["Abilene Chrstn", "Akron"]);
  expect(asked.mcbb.get("groups")).toBe("50");
  expect(asked.mcbb.get("limit")).toBe("300");
  expect(asked.mcbb.get("dates")).toMatch(/^\d{8}$/);
  expect(asked.ncaa.get("groups")).toBe("80");
});

test("the On now tab keeps a late game on today's list after midnight Eastern, as the panel does", async ({ page, request }) => {
  // 1:30 AM Eastern on Friday 10/23: West Coast games from Thursday are
  // still on. No league's day turns over until 4 AM Eastern.
  await page.clock.setFixedTime(new Date("2026-10-23T05:30:00Z"));
  const asked = {};
  for (const [lg, path] of [["ncaa", "football/college-football"], ["nfl", "football/nfl"]]) {
    await page.route(`https://site.api.espn.com/apis/site/v2/sports/${path}/scoreboard*`, (route) => {
      asked[lg] = new URL(route.request().url()).searchParams.get("dates");
      return route.fulfill({ json: { events: [] } });
    });
  }
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await expect.poll(() => asked.ncaa).toBe("20261022");
  await expect.poll(() => asked.nfl).toBe("20261022");
});

test("ticker, celebration and startup switches post 0 and 1", async ({ page, request }) => {
  await reset(request, { play: false });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/line");
  await expect(page.locator('.sw[data-set="down"]')).toHaveClass(/\bon\b/);
  await page.locator('.sw[data-set="down"]').click();
  await expectSet(request, { down: "0" });
  await page.locator('.sw[data-set="play"]').click();
  await expectSet(request, { play: "1" });
  await tab(page, "device");
  await open(page, "device/name");
  await page.locator('.sw[data-set="bootaddr"]').click();
  await expectSet(request, { bootaddr: "1" });
  await tab(page, "teams");
  await open(page, "teams/play");
  await page.locator('.sw[data-set="today"]').click();
  await expectSet(request, { today: "1" });
  await open(page, "teams/two");
  await expect(page.locator('.sw[data-set="jump"]')).not.toHaveClass(/\bon\b/);
  await expect(page.locator('.sw[data-set="banner"]')).toHaveClass(/\bon\b/);
  await page.locator('.sw[data-set="jump"]').click();
  await expectSet(request, { jump: "1" });
  await page.locator('.sw[data-set="banner"]').click();
  await expectSet(request, { banner: "0" });
  await open(page, "display/line");
  await expect(page.locator('.sw[data-set="down"]')).not.toHaveClass(/\bon\b/);
  await expect(page.locator('.sw[data-set="play"]')).toHaveClass(/\bon\b/);
});

test("Showing Effects reveals the effect controls, and they post", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  // Showing and the effect controls are on the Home tab, under the panel's power and brightness.
  await expectPage(page, "Scoreboard");
  await expect(page.locator("#fxCtls")).toBeHidden();
  // The Panel card's own controls are untouched by the hidden effect rows.
  await expect(page.locator("#quickCtls .ctl")).toHaveCount(2);

  // Picking the Effects page: the mock applies it and pushes the new value on
  // the event stream, which is what reveals the controls.
  await pickPage(page, "Effects");
  await expect.poll(() => entityPosts(request)).toContainEqual({ path: "/select/Select%20Page/set", q: { option: "Effects" } });
  await open(page, "display/effects");
  await expect(page.locator("#fxCtls")).toBeVisible();
  await expect(page.locator("#fxCtls p.hint")).toHaveCount(0);
  const effect = page.getByRole("combobox", { name: "Effect", exact: true });
  const palette = page.getByRole("combobox", { name: "Palette" });
  const speed = page.getByRole("slider", { name: "Speed", exact: true });
  const intensity = page.getByRole("slider", { name: "Intensity", exact: true });
  await expect(effect).toHaveValue("Matrix");
  await expect(effect.locator("option")).toHaveText(["Matrix", "Metaballs", "DNA", "Fireworks", "Snow Fall", "Distortion Waves", "Drift", "Plasma Ball"]);
  await expect(palette).toHaveValue("Default");
  await expect(speed).toHaveValue("128");
  await expect(speed).toHaveAttribute("max", "255");
  await expect(intensity).toHaveValue("128");

  await effect.selectOption("DNA");
  await expect.poll(() => entityPosts(request)).toContainEqual({ path: "/select/Effect/set", q: { option: "DNA" } });
  await palette.selectOption("Ocean");
  await expect.poll(() => entityPosts(request)).toContainEqual({ path: "/select/Effect%20Palette/set", q: { option: "Ocean" } });
  await speed.fill("200");
  await speed.dispatchEvent("change");
  await expect.poll(() => entityPosts(request)).toContainEqual({ path: "/number/Effect%20Speed/set", q: { value: "200" } });
  await expect(page.locator("#fxCtls .val").first()).toHaveText("200");
  await intensity.fill("40");
  await intensity.dispatchEvent("change");
  await expect.poll(() => entityPosts(request)).toContainEqual({ path: "/number/Effect%20Intensity/set", q: { value: "40" } });

  // Back to the scoreboard hides them again.
  await pickPage(page, "Scoreboard");
  await expect(page.locator("#fxCtls")).toBeHidden();
  await tab(page, "board");
  await expect(page.locator("#rotWhat")).toHaveText("Scoreboard");
});

test("on firmware from before the list, Showing picks a page by its picture, and the marked tile follows the panel", async ({ page, request }) => {
  await reset(request, NO_LIST);
  await page.goto("/");
  const tiles = pageTiles(page).getByRole("button");
  await expect(tiles).toHaveCount(6);
  await expectTile(page, "Scoreboard");
  // Each tile carries a 128x64 picture of its page, the panel's own size.
  const pics = pageTiles(page).locator("img");
  await expect(pics).toHaveCount(6);
  for (const img of await pics.all()) {
    await expect(img).toHaveAttribute("src", /^data:image\/png;base64,/);
    await expect.poll(() => img.evaluate((i) => i.naturalWidth + "x" + i.naturalHeight)).toBe("128x64");
  }

  await pickTile(page, "Clock");
  await expect.poll(() => entityPosts(request)).toContainEqual({ path: "/select/Select%20Page/set", q: { option: "Clock" } });
  await expectTile(page, "Clock");

  // A page picked somewhere else (Home Assistant, the app) moves the mark,
  // and that page's own settings open under the tiles.
  await request.post("/select/Select%20Page/set?option=Effects");
  await expectTile(page, "Effects");
  await open(page, "display/effects");
  await expect(page.locator("#fxCtls")).toBeVisible();
  await home(page);

  // A tap on the page already showing sends nothing: only the Clock tap after
  // it reaches the panel.
  const pagePosts = async (option) => (await entityPosts(request))
    .filter((p) => p.path === "/select/Select%20Page/set" && p.q.option === option).length;
  await pickTile(page, "Effects");
  await pickTile(page, "Clock");
  await expect.poll(() => pagePosts("Clock")).toBe(2);
  expect(await pagePosts("Effects")).toBe(1);
  await expectTile(page, "Clock");

  // On a phone the tiles sit three to a row, inside the page's width.
  await page.setViewportSize({ width: 390, height: 844 });
  const lefts = new Set();
  for (const t of await tiles.all()) lefts.add(Math.round((await t.boundingBox()).x));
  expect(lefts.size).toBe(3);
  expect(await page.evaluate(() => document.documentElement.scrollWidth)).toBeLessThanOrEqual(390);
});

// Effect playlists post to the settings import as {"schema": 1, "fxlists": [...]}.
const fxPosts = async (request) =>
  (await (await request.get("/_log")).json())
    .filter((p) => p.path === "/gameday/settings")
    .map((p) => { try { return JSON.parse(p.body); } catch (_) { return null; } })
    .filter((d) => d && Array.isArray(d.fxlists))
    .map((d) => d.fxlists);
const lastFx = async (request) => (await fxPosts(request)).pop();
// Speed and intensity are sliders that save when let go.
const fxSlide = (card) => async (name, v) => {
  const r = card.getByRole("slider", { name });
  await r.fill(String(v));
  await r.dispatchEvent("change");
};

test("effect playlists: made, renamed and edited", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  const card = page.locator("#fxCard");
  await open(page, "display/effects");
  await expect(card).toBeVisible();
  await expect(card.getByRole("heading")).toHaveText("Effect playlists");
  await expect(card).toContainText("No effect playlists yet.");
  // The Home tab's picker waits for a playlist.
  await expect(page.locator("#fxPickRow")).toBeHidden();

  await card.getByRole("button", { name: "New effect playlist" }).click();
  await expect.poll(() => lastFx(request)).toEqual([{ n: "Effects 1", shuffle: false, fx: [], was: "" }]);
  await expect(card.getByRole("textbox", { name: "Effect playlist name" })).toHaveValue("Effects 1");
  await expect(card.getByRole("button", { name: "Play Effects 1" })).toBeDisabled();

  // Renamed; a new effect starts as what the panel shows now, for 15 seconds.
  await card.getByRole("textbox", { name: "Effect playlist name" }).fill("Party");
  await card.getByRole("textbox", { name: "Effect playlist name" }).press("Enter");
  await expect.poll(() => lastFx(request)).toEqual([{ n: "Party", shuffle: false, fx: [], was: "Effects 1" }]);
  await card.getByRole("button", { name: "Add an effect to Party" }).click();
  await expect.poll(() => lastFx(request)).toEqual([{ n: "Party", shuffle: false, fx: [{ e: "Matrix", p: "Default", s: 128, i: 128, w: 15 }] }]);
  await card.getByRole("button", { name: "Add an effect to Party" }).click();
  await expect(card.getByRole("combobox", { name: "Effect 2 in Party" })).toBeVisible();

  // The second effect: another effect and palette, a speed, a minute, then Shuffle.
  await card.getByRole("combobox", { name: "Effect 2 in Party" }).selectOption("Drift");
  await expect.poll(async () => (await lastFx(request))[0].fx[1]?.e).toBe("Drift");
  await card.getByRole("combobox", { name: "Palette 2 in Party" }).selectOption("Sunset");
  await expect.poll(async () => (await lastFx(request))[0].fx[1].p).toBe("Sunset");
  const slideTo = fxSlide(card);
  await expect(card.getByRole("spinbutton")).toHaveCount(0);
  await slideTo("Speed 2 in Party", 200);
  await expect.poll(async () => (await lastFx(request))[0].fx[1].s).toBe(200);
  const time = card.getByRole("combobox", { name: "Time 2 in Party" });
  await expect(time.locator("option")).toHaveCount(16);
  await expect(time.locator("option").first()).toHaveText("1 s");
  await expect(time.locator("option").last()).toHaveText("1 hour");
  await time.selectOption({ label: "1 min" });
  await expect.poll(async () => (await lastFx(request))[0].fx[1].w).toBe(60);
  await card.getByRole("switch", { name: "Shuffle Party" }).click();
  await expect.poll(async () => (await lastFx(request))[0].shuffle).toBe(true);
  // Moved up: Drift first.
  await card.getByRole("button", { name: "Move up effect 2 in Party" }).click();
  await expect.poll(async () => (await lastFx(request))[0].fx.map((e) => e.e)).toEqual(["Drift", "Matrix"]);
  const st = await deviceState(request);
  expect(st.fxlists).toEqual([{ n: "Party", shuffle: true, fx: [
    { e: "Drift", p: "Sunset", s: 200, i: 128, w: 60 }, { e: "Matrix", p: "Default", s: 128, i: 128, w: 15 }] }]);
  // With effects in it, it can be played.
  await expect(card.getByRole("button", { name: "Play Party" })).toBeEnabled();
});

test("effect playlists: played, edited while playing, stopped by a hand pick, deleted", async ({ page, request }) => {
  await reset(request, { fxlists: [{ n: "Party", shuffle: true, fx: [
    { e: "Drift", p: "Sunset", s: 200, i: 128, w: 60 }, { e: "Matrix", p: "Default", s: 128, i: 128, w: 15 }] }] });
  await page.goto("/");
  const card = page.locator("#fxCard");
  await open(page, "display/effects");
  const slideTo = fxSlide(card);

  // Play: the panel goes to Effects, and the page says which one plays.
  await card.getByRole("button", { name: "Play Party" }).click();
  await expectSet(request, { fxlist: "1" });
  await expect(card.getByRole("button", { name: "Stop Party" })).toBeVisible();
  await expect(card).toContainText("Playing now");
  await tab(page, "board");
  await expectPage(page, "Effects");
  const pick = page.getByRole("combobox", { name: "Effect playlist" });
  await open(page, "display/effects");
  await expect(pick).toHaveValue("1");
  await expect(pick.locator("option")).toHaveText(["None", "Party"]);
  await expect(page.getByRole("combobox", { name: "Effect", exact: true })).toHaveValue("Drift");

  // Editing it while it plays keeps its place: another effect's change leaves
  // Drift up, and a change to Drift itself goes up at once.
  await slideTo("Intensity 2 in Party", 40);
  await expect.poll(async () => (await lastFx(request))?.[0].fx[1].i).toBe(40);
  await slideTo("Speed 1 in Party", 90);
  await expect.poll(async () => (await lastFx(request))[0].fx[0].s).toBe(90);
  expect((await deviceState(request)).fxlist).toBe(1);
  await expect(card).toContainText("Playing now");
  await tab(page, "board");
  await open(page, "display/effects");
  await expect(page.getByRole("combobox", { name: "Effect", exact: true })).toHaveValue("Drift");
  await open(page, "display/effects");
  await expect(page.locator("#fxCtls .val").first()).toHaveText("90");

  // A hand pick of the effect stops the playlist and keeps the pick.
  await page.getByRole("combobox", { name: "Effect", exact: true }).selectOption("DNA");
  await expect.poll(async () => (await deviceState(request)).fxlist).toBe(0);
  await expect(pick).toHaveValue("0");
  await expect(page.getByRole("combobox", { name: "Effect", exact: true })).toHaveValue("DNA");

  // The picker starts it again, and None stops it.
  await pick.selectOption("1");
  await expectSet(request, { fxlist: "1" });
  await expect.poll(async () => (await deviceState(request)).fxlist).toBe(1);
  await pick.selectOption("0");
  await expectSet(request, { fxlist: "0" });
  await expect.poll(async () => (await deviceState(request)).fxlist).toBe(0);

  // Deleted, after a yes.
  await tab(page, "display");
  await open(page, "display/effects");
  page.once("dialog", (d) => d.accept());
  await card.getByRole("button", { name: "Delete Party" }).click();
  await expect.poll(() => lastFx(request)).toEqual([]);
  await expect(card).toContainText("No effect playlists yet.");
});

test("effect playlists: an effect just changed stays through Move and Delete", async ({ page, request }) => {
  const fx = (e, w = 15) => ({ e, p: "Default", s: 128, i: 128, w });
  await reset(request, { fxlists: ["A", "B", "C"].map((n) => ({ n, shuffle: false, fx: [fx("Matrix")] })) });
  await page.goto("/#display");
  const card = page.locator("#fxCard");
  const last = async () => ((await lastFx(request)) || []).map((l) => l.n + " " + l.fx.map((e) => e.e + " " + e.w).join());
  await open(page, "display/effects");
  await choose(card.getByRole("combobox", { name: "Effect 1 in A" }), "Drift");
  await expect.poll(last).toEqual(["A Drift 15", "B Matrix 15", "C Matrix 15"]);
  await card.getByRole("button", { name: "Move down A", exact: true }).click();
  await expect.poll(last).toEqual(["B Matrix 15", "A Drift 15", "C Matrix 15"]);
  await choose(card.getByRole("combobox", { name: "Time 1 in A" }), { label: "1 min" });
  await expect.poll(last).toEqual(["B Matrix 15", "A Drift 60", "C Matrix 15"]);
  page.once("dialog", (d) => d.accept());
  await card.getByRole("button", { name: "Delete C", exact: true }).click();
  await expect.poll(last).toEqual(["B Matrix 15", "A Drift 60"]);
});

test("effect playlists: a dropdown opened before the panel sent its names gets them all", async ({ page, request }) => {
  await reset(request, { fxlists: [{ n: "Party", shuffle: false, fx: [{ e: "Drift", p: "Ocean", s: 128, i: 128, w: 15 }] }] });
  // The names come over /events: held until the dropdown has the focus, and 1.5 seconds more.
  let send;
  const opened = new Promise((ok) => { send = ok; });
  await page.route("**/events", async (route) => { await opened; await sleep(1500); await route.continue(); });
  // A settings read and the remote's status redraw the card too. The page never gets the
  // status here, and gets no settings until the names alone have filled the card.
  await page.addInitScript(() => {
    const on = EventSource.prototype.addEventListener;
    EventSource.prototype.addEventListener = function (type, f) {
      return on.call(this, type, (ev) => { if (!String(ev.data).includes("WizMote Status")) f(ev); });
    };
  });
  let sent = false, filled;
  const checked = new Promise((ok) => { filled = ok; });
  await page.route("**/gameday/state*", async (route) => { if (sent) await checked; await route.continue(); });
  await page.goto("/#display/effects");
  const card = page.locator("#fxCard");
  const effect = card.getByRole("combobox", { name: "Effect 1 in Party" });
  const palette = card.getByRole("combobox", { name: "Palette 1 in Party" });
  await patient(effect.locator("option")).toHaveText(["Drift"]);
  await effect.focus();
  // The same dropdown throughout: a redraw would put a new one in its place.
  await effect.evaluate((s) => { s.dataset.mine = "1"; });
  sent = true;
  send();
  // mock_device.py's Effect and Effect Palette, in the panel's order.
  await patient(effect.locator("option")).toHaveText(["Matrix", "Metaballs", "DNA", "Fireworks", "Snow Fall", "Distortion Waves", "Drift", "Plasma Ball"]);
  await patient(palette.locator("option")).toHaveText(["Default", "Rainbow", "Ocean", "Fire", "Red & Blue", "Party", "Sunset"]);
  await expect(effect).toHaveValue("Drift");
  await expect(palette).toHaveValue("Ocean");
  await expect(effect).toBeFocused();
  await expect(effect).toHaveAttribute("data-mine", "1");
  filled();
  await effect.selectOption("DNA");
  await expect.poll(async () => (await lastFx(request))?.[0].fx[0]).toEqual({ e: "DNA", p: "Ocean", s: 128, i: 128, w: 15 });
});

// The focus stays in the dropdown, as Safari leaves it when a button is tapped.
test.describe("effect playlists: a card that hasn't redrawn acts on what it shows", () => {
  const fx = (e) => ({ e, p: "Default", s: 128, i: 128, w: 15 });
  const text = (...es) => es.map((e) => e + "|Default|128|128|15").join(",");
  const card = (page) => page.locator("#fxCard");
  const last = (request) => async () => ((await lastFx(request)) || []).map((l) => l.n + ": " + l.fx.map((e) => e.e).join());
  const open = async (page, request, fxlists) => {
    await reset(request, { fxlists });
    await page.goto("/#display/effects");
    await patient(card(page).locator(".fxlist")).toHaveCount(fxlists.length);
  };
  // Party's effect n gets another palette, and the panel has it: a save from
  // elsewhere sent before that would be overwritten by it.
  const sunset = async (page, request, n) => {
    await choose(card(page).getByRole("combobox", { name: "Palette " + n + " in Party" }), "Sunset");
    await patient.poll(async () => (await deviceState(request)).fxlists[0].fx[n - 1].p).toBe("Sunset");
  };
  // Saved on another phone; the Home tab's picker isn't held back, so its
  // names say when the page has read it.
  const elsewhere = async (page, request, fxlists, picker) => {
    await request.post("/gameday/set?fxlists=" + encodeURIComponent(fxlists));
    await push(request);
    await patient(page.locator("#fxPick option")).toHaveText(["None"].concat(picker));
  };

  test("Move up twice moves an effect up two places", async ({ page, request }) => {
    await open(page, request, [{ n: "Party", shuffle: false, fx: [fx("Matrix"), fx("Drift"), fx("DNA")] }]);
    await sunset(page, request, 2);
    // Move up on the row that shows DNA, wherever the card has it.
    const up = () => card(page).locator(".fxentry").evaluateAll((rows) =>
      rows.find((r) => r.querySelector("select").value === "DNA").querySelector('[title="Move up"]').click());
    await up();
    await patient.poll(last(request)).toEqual(["Party: Matrix,DNA,Drift"]);
    await up();
    await patient.poll(last(request)).toEqual(["Party: DNA,Matrix,Drift"]);
  });

  test("Remove takes the effect on that row", async ({ page, request }) => {
    await open(page, request, [{ n: "Party", shuffle: false, fx: [fx("Matrix"), fx("Drift"), fx("DNA")] }]);
    await sunset(page, request, 2);
    await elsewhere(page, request, "Party=Drift|Sunset|128|128|15," + text("DNA") + ";New=", ["Party", "New"]);
    await patient(card(page).getByRole("combobox", { name: "Effect 3 in Party" })).toHaveValue("DNA");
    await tapHeld(card(page), "Remove effect 2 in Party");
    await patient.poll(last(request)).toEqual(["Party: DNA", "New: "]);
  });

  test("an effect changed on another phone is left alone, and the card shows it", async ({ page, request }) => {
    await open(page, request, [{ n: "Party", shuffle: false, fx: [fx("Matrix"), fx("Drift")] }]);
    await sunset(page, request, 1);
    await elsewhere(page, request, "Party=" + text("Matrix", "Fireworks") + ";New=", ["Party", "New"]);
    await tapHeld(card(page), "Remove effect 2 in Party");
    await patient(page.locator("#toast")).toHaveText("That effect isn't in Party anymore");
    await patient(card(page).getByRole("combobox", { name: "Effect 2 in Party" })).toHaveValue("Fireworks");
    expect((await deviceState(request)).fxlists[0].fx.map((e) => e.e)).toEqual(["Matrix", "Fireworks"]);
  });

  // A deleted on another phone, B and C still drawn second and third. One page
  // load per test.
  const behind = async (page, request) => {
    await open(page, request, ["A", "B", "C"].map((n) => ({ n, shuffle: false, fx: [fx("Matrix")] })));
    await choose(card(page).getByRole("combobox", { name: "Effect 1 in B" }), "Drift");
    await patient.poll(last(request)).toEqual(["A: Matrix", "B: Drift", "C: Matrix"]);
    await elsewhere(page, request, "B=" + text("Drift") + ";C=" + text("Matrix"), ["B", "C"]);
    await patient(card(page).locator(".fxlist")).toHaveCount(3);
  };

  test("Play after another phone deleted one", async ({ page, request }) => {
    await behind(page, request);
    await tapHeld(card(page), "Play B");
    await patient.poll(() => sets(request)).toContainEqual({ fxlist: "1" });
  });

  test("Move down after another phone deleted one", async ({ page, request }) => {
    await behind(page, request);
    await tapHeld(card(page), "Move down B");
    await patient.poll(last(request)).toEqual(["C: Matrix", "B: Drift"]);
  });

  test("Delete after another phone deleted one", async ({ page, request }) => {
    await behind(page, request);
    let asked = "";
    page.once("dialog", (d) => { asked = d.message(); d.accept(); });
    await tapHeld(card(page), "Delete B");
    await patient.poll(last(request)).toEqual(["C: Matrix"]);
    expect(asked).toBe("Delete the effect playlist B?");
  });

  test("Play on the one another phone deleted starts nothing and says so", async ({ page, request }) => {
    await behind(page, request);
    await tapHeld(card(page), "Play A");
    await patient(page.locator("#toast")).toHaveText("The playlist A isn't on the panel anymore");
    expect((await sets(request)).filter((q) => q.fxlist !== undefined)).toEqual([]);
  });
});

test("effect playlists: four at most, eight effects each, and none on older firmware", async ({ page, request }) => {
  const fx = (e) => ({ e, p: "Default", s: 128, i: 128, w: 15 });
  const eight = Array.from({ length: 8 }, () => fx("Matrix"));
  await reset(request, { fxlists: ["A", "B", "C", "D"].map((n) => ({ n, shuffle: false, fx: n === "A" ? eight : [fx("DNA")] })) });
  // An address saved from before Customize folded into Display still opens its cards.
  await page.goto("/#customize");
  await expect(page.locator("#pane-display")).toBeVisible();
  const card = page.locator("#fxCard");
  await open(page, "display/effects");
  await expect(card.getByRole("textbox", { name: "Effect playlist name" })).toHaveCount(4);
  await expect(card.getByRole("button", { name: "New effect playlist" })).toBeHidden();
  await expect(card.getByRole("button", { name: "Add an effect to A" })).toBeHidden();
  await expect(card.getByRole("button", { name: "Add an effect to B" })).toBeVisible();
  // A name another one has is refused here.
  await card.getByRole("textbox", { name: "Effect playlist name" }).nth(1).fill("A");
  await card.getByRole("textbox", { name: "Effect playlist name" }).nth(1).press("Enter");
  await expect(page.locator("#toast")).toContainText("Another effect playlist has that name");
  expect(await fxPosts(request)).toEqual([]);
  // So is "None", Home Assistant's choice to stop a playlist.
  await card.getByRole("textbox", { name: "Effect playlist name" }).nth(1).fill("None");
  await card.getByRole("textbox", { name: "Effect playlist name" }).nth(1).press("Enter");
  await expect(page.locator("#toast")).toContainText("That name is taken");
  await expect(card.getByRole("textbox", { name: "Effect playlist name" }).nth(1)).toHaveValue("B");
  // And each of those with an emoji, which the panel leaves out, or an emoji alone.
  for (const [typed, why] of [["None🎉", "That name is taken"], ["A 🎉", "Another effect playlist has that name"], ["🎉", NO_EMOJI]]) {
    await card.getByRole("textbox", { name: "Effect playlist name" }).nth(1).fill(typed);
    await card.getByRole("textbox", { name: "Effect playlist name" }).nth(1).press("Enter");
    await expect(page.locator("#toast")).toHaveText(why);
    await expect(card.getByRole("textbox", { name: "Effect playlist name" }).nth(1)).toHaveValue("B");
  }
  expect(await fxPosts(request)).toEqual([]);

  // Firmware without effect playlists: no card, no picker.
  await reset(request, { fxlists: null, fxlist: null, fxlistmax: null, fxmax: null, fxwaits: null });
  await page.reload();
  await expect(page.locator("#fxCard")).toBeHidden();
  await expect(page.locator("#fxPickRow")).toBeHidden();
});

test("a screen reader gets each control's name, role and state", async ({ page, request }) => {
  await reset(request, { play: false });
  await page.goto("/");
  await expect(page.locator("#toast")).toHaveAttribute("role", "status");

  // The section tabs: Home open, the arrow keys move between them.
  const sections = page.getByRole("tablist", { name: "Sections" });
  await expect(sections.getByRole("tab", { selected: true })).toHaveText("Home");
  await sections.getByRole("tab", { name: "Home" }).press("ArrowRight");
  await expect(sections.getByRole("tab", { selected: true })).toHaveText("Teams");
  await expect(page.getByRole("tabpanel", { name: "Teams" })).toBeVisible();
  await expect(page).toHaveURL(/#teams$/);

  await tab(page, "display");
  await open(page, "display/line");
  await expect(page.getByRole("switch", { name: "Down and distance" })).toBeChecked();
  await expect(page.getByRole("switch", { name: "Last play" })).not.toBeChecked();
  await page.getByRole("switch", { name: "Last play" }).click();
  await expectSet(request, { play: "1" });
  await expect(page.getByRole("switch", { name: "Last play" })).toBeChecked();
  // The entity controls built from the event stream
  await expect(page.getByRole("slider", { name: "Speed", exact: true })).toHaveValue("10");
  await tab(page, "board");
  await expectPage(page, "Scoreboard");
  await expect(page.getByRole("switch", { name: "Panel on" })).toBeChecked();
  await expect(page.getByRole("slider", { name: "Brightness" })).toHaveValue("128");

  const modes = page.getByRole("group", { name: "Mode" });
  await expect(modes.getByRole("button", { pressed: true })).toHaveText(/^Favorite teams/);
  await expect(modes.getByRole("button", { pressed: false })).toHaveText([/^Live games/]);
  await tab(page, "device");
  await open(page, "device/size");
  await expect(page.getByRole("button", { name: "128x64", exact: true })).toHaveAttribute("aria-pressed", "true");
  await expect(page.getByRole("button", { name: "64x64", exact: true })).toHaveAttribute("aria-pressed", "false");
});

test("a screen reader gets the team chooser's league tabs, and the arrow keys move between them", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  // One selected, and in the Tab order.
  await tab(page, "teams");
  await page.getByRole("button", { name: "Add a favorite" }).click();
  await expect(page.getByRole("searchbox", { name: "Search every team" })).toBeFocused();
  const tabs = page.getByRole("tablist", { name: "Leagues" });
  await expect(tabs.getByRole("tab", { selected: true })).toHaveText("NFL");
  await expect(tabs.locator('[tabindex="0"]')).toHaveText("NFL");
  await tabs.getByRole("tab", { name: "NFL" }).press("ArrowRight");
  await expect(tabs.getByRole("tab", { selected: true })).toHaveText("College football");
  await expect(tabs.getByRole("tab", { name: "College football" })).toBeFocused();
  await expect(page.getByRole("tabpanel").locator(".tile .a").first()).toContainText("NCAAF");
  await page.keyboard.press("End");
  await expect(tabs.getByRole("tab", { selected: true })).toHaveText("More leagues");
  await expect(tabs.getByRole("tab")).toHaveText(["On now", "NFL", "College football", "More leagues"]);
  await page.keyboard.press("ArrowRight");
  await expect(tabs.getByRole("tab", { selected: true })).toHaveText("On now");
  await expect(tabs.locator('[tabindex="0"]')).toHaveText("On now");
  await page.getByRole("button", { name: "Done" }).click();
  await expect(page.locator("#modal")).not.toHaveClass(/open/);
});

test("a screen reader gets which leagues Live games shows", async ({ page, request }) => {
  await reset(request, { mode: 5, live: ["mlb", "nhl"], live_auto: false });
  await page.goto("/");
  const modes = page.getByRole("group", { name: "Mode" });
  await expect(modes.getByRole("button", { pressed: true })).toHaveText(/^Live games/);
  await open(page, "teams/live");
  const chips = page.getByRole("group", { name: "Your leagues" });
  await expect(chips.getByRole("button", { pressed: true })).toHaveText(["MLB", "NHL"]);
  await expect(chips.getByRole("button")).toHaveCount(2);
  const more = page.getByRole("button", { name: /^More leagues/, expanded: false });
  await more.press("Enter");
  await page.getByRole("button", { name: /^Basketball/, expanded: false }).press("Enter");
  await expect(page.getByRole("button", { name: "Basketball", exact: true, expanded: true })).toBeFocused();
  const nba = page.getByRole("group", { name: "Basketball" }).getByRole("button", { name: "NBA", exact: true });
  await expect(nba).toHaveAttribute("aria-pressed", "false");
  await nba.press("Enter");
  await expectSet(request, { live: "mlb,nhl,nba" });
  await expect(nba).toHaveAttribute("aria-pressed", "true");
  await expect(nba).toBeFocused();
  await expect(chips.getByRole("button", { pressed: true })).toHaveText(["MLB", "NBA", "NHL"]);
});

test("favorites post the whole list in order on add, move and remove", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  const rows = page.locator("#favCtls .ctl.fav");
  await expect(rows).toHaveCount(3);
  await expect(rows.nth(0).locator("small")).toHaveText("NFL · remote button 1");

  // Without a paired remote the rows leave the buttons out.
  await request.post("/_reset", { data: { wizmote: "No remote paired" } });
  await page.reload();
  await expect(rows.nth(0).locator("small")).toHaveText("NFL");
  await reset(request);
  await page.reload();
  await expect(rows.nth(0).locator("small")).toHaveText("NFL · remote button 1");

  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await expect(page.locator("#modal")).toHaveClass(/open/);
  await openLeague(page, "mlb");
  await page.locator("#tiles .tile", { hasText: "New York Yankees" }).click();
  await expectSet(request, { favs: "nfl:6,nfl:34,ncaa:145,mlb:10" });
  await page.locator("#close").click();
  await expect(page.locator("#modal")).not.toHaveClass(/open/);
  await expect(rows).toHaveCount(4);
  await expect(rows.nth(3).locator("label")).toHaveText(/^4\. New York Yankees/);

  await rows.nth(0).getByRole("button", { name: "Move down" }).click();
  await expectSet(request, { favs: "nfl:34,nfl:6,ncaa:145,mlb:10" });
  await rows.nth(2).getByRole("button", { name: "Remove" }).click();
  await expectSet(request, { favs: "nfl:34,nfl:6,mlb:10" });
  await expect(page.locator("#favCtls .ctl.fav label")).toHaveText([
    /^1\. Houston Texans/, /^2\. Dallas Cowboys/, /^3\. New York Yankees/,
  ]);
});

test("playlists post every playlist on new, teams, rename, move and remove", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/playlists");
  await expect(page.locator("#listCtls")).toHaveText("No playlists yet.");
  await page.locator("#listAdd").click();
  await expectSet(request, { lists: "Playlist 1=,@was:" });
  const box = page.locator("#listCtls .plist");
  await expect(box).toHaveCount(1);
  await expect(box.nth(0).locator(".pbtn")).toHaveCount(0);  // buttons are set in the Remote card now
  await expect(box.nth(0).locator(".pteams .chip")).toHaveText(["DAL", "HOU", "MISS"]);
  await box.nth(0).locator(".pteams .chip", { hasText: "HOU" }).click();
  await expectSet(request, { lists: "Playlist 1=nfl:34" });
  await expect(box.nth(0).locator(".pteams .chip.on")).toHaveText(["HOU"]);
  await box.nth(0).locator(".pname").fill("Texans; and=more");
  await box.nth(0).locator(".pname").press("Enter");
  await expectSet(request, { lists: "Texans andmore=nfl:34,@was:Playlist 1" });
  // The next tap on a team keeps the new name.
  await box.nth(0).locator(".pteams .chip", { hasText: "MISS" }).click();
  await expectLists(request, "Texans andmore=nfl:34,ncaa:145");
  await page.locator("#listAdd").click();
  await expectSet(request, { lists: "Texans andmore=nfl:34,ncaa:145;Playlist 2=,@was:" });
  await expect(box).toHaveCount(2);
  await box.nth(0).getByRole("button", { name: "Move down Texans andmore" }).click();
  await expectSet(request, { lists: "Playlist 2=;Texans andmore=nfl:34,ncaa:145" });
  await box.nth(1).getByRole("button", { name: "Remove Texans andmore" }).click();
  await expectSet(request, { lists: "Playlist 2=" });
  await expect(box).toHaveCount(1);
});

// The card isn't redrawn while a box or dropdown in it has the focus, so each
// of these taps lands on a card drawn before the last change.
test("a playlist's hours and Only today's games stay through the next tap on a team, Move or Remove", async ({ page, request }) => {
  await reset(request, { lists: [{ n: "Sundays", f: [0], days: "0" }, { n: "Hoops", f: [1] }] });
  await page.goto("/");
  await tab(page, "teams");
  const box = page.locator("#listCtls .plist");
  await open(page, "teams/playlists");
  await box.nth(0).getByLabel("from Sundays").fill("11:00");
  await expectLists(request, "Sundays=nfl:6,@d:0,@t:11:00-00:00;Hoops=nfl:34");
  await box.nth(0).locator(".pteams .chip", { hasText: "HOU" }).click();
  await expectLists(request, "Sundays=nfl:6,nfl:34,@d:0,@t:11:00-00:00;Hoops=nfl:34");
  await box.nth(0).getByLabel("to Sundays").fill("18:00");
  await expectLists(request, "Sundays=nfl:6,nfl:34,@d:0,@t:11:00-18:00;Hoops=nfl:34");
  await box.nth(0).getByRole("button", { name: "Move down Sundays" }).click();
  await expectLists(request, "Hoops=nfl:34;Sundays=nfl:6,nfl:34,@d:0,@t:11:00-18:00");
  await choose(box.nth(1).getByLabel("Only today's games Sundays"), "1");
  await expectLists(request, "Hoops=nfl:34;Sundays=nfl:6,nfl:34,@d:0,@t:11:00-18:00,@today:1");
  await box.nth(0).getByRole("button", { name: "Remove Hoops" }).click();
  await expectLists(request, "Sundays=nfl:6,nfl:34,@d:0,@t:11:00-18:00,@today:1");
});

test("a playlist renamed back to its first name is sent", async ({ page, request }) => {
  await reset(request, { lists: [{ n: "Sundays", f: [0] }] });
  await page.goto("/");
  await tab(page, "teams");
  const name = page.locator("#listCtls .pname");
  await open(page, "teams/playlists");
  await name.fill("Football");
  await name.press("Enter");
  await expectLists(request, "Football=nfl:6,@was:Sundays");
  await name.fill("Sundays");
  await name.press("Enter");
  await expectLists(request, "Sundays=nfl:6,@was:Football");
});

// The panel leaves emoji out of every name (message.h message_clean), so the
// page checks a name as the panel would keep it.
const NO_EMOJI = "The panel can't show emoji. Type some words";
test("a playlist renamed with emoji: alone it's refused, beside words the words are saved", async ({ page, request }) => {
  await reset(request, { lists: [{ n: "Football", f: [0] }, { n: "Hoops", f: [1] }] });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/playlists");
  const name = page.locator("#listCtls .pname");
  await name.nth(0).fill("🏈");
  await name.nth(0).press("Enter");
  await expect(page.locator("#toast")).toHaveText(NO_EMOJI);
  await expect(name.nth(0)).toHaveValue("Football");
  // The same name to the panel as the first one.
  await name.nth(1).fill("Football 🏈");
  await name.nth(1).press("Enter");
  await expect(page.locator("#toast")).toHaveText("Another playlist has that name");
  await expect(name.nth(1)).toHaveValue("Hoops");
  expect(await sets(request)).toEqual([]);
  // 16 letters, the most the panel keeps: the emoji take none of the room.
  await name.nth(1).fill("🏀🏀 Winter 🏀 hoops 2026 🏀");
  await name.nth(1).press("Enter");
  await expectLists(request, "Football=nfl:6;Winter hoops 202=nfl:34,@was:Hoops");
  await expect.poll(async () => (await deviceState(request)).lists.map((l) => l.n)).toEqual(["Football", "Winter hoops 202"]);
});

test("a playlist the panel leaves out shows a message", async ({ page, request }) => {
  // The page is told of room for 17; the panel keeps 16.
  const lists = Array.from({ length: 16 }, (_, i) => ({ n: "List " + (i + 1), f: [0] }));
  await reset(request, { lists, listmax: 17 });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/playlists");
  await page.locator("#listAdd").click();
  await expect(page.locator("#toast")).toHaveText("The panel didn't keep the playlist Playlist 17");
  await expect(page.locator("#listCtls .plist")).toHaveCount(16);
});

test("a playlist the panel keeps without one of its teams isn't called gone", async ({ page, request }) => {
  await reset(request, { lists: [{ n: "Football", f: [0] }, { n: "Hoops", f: [1] }] });
  await page.goto("/");
  await open(page, "teams/playlists");
  // The panel's own words for each, settings_doc.h.
  let skipped = [];
  await page.route("**/gameday/settings", (route) => route.fulfill({ json: { ok: true, restart: false, skipped } }));
  const name = page.locator("#listCtls .pname").first();
  for (const [left, says] of [
    [["lists=Football:nfl:99"], "The panel didn't keep part of the playlist Football"],
    [["lists=NFL: Sundays"], "The panel didn't keep the playlist NFL: Sundays"],
    [["lists="], "The panel didn't keep a playlist"],
    [["msgurl=https://example.com/a", "tz"], "The panel didn't keep a setting (msgurl) and 1 more"],
  ]) {
    skipped = left;
    await name.fill("Sundays");
    await name.press("Enter");
    await expect(page.locator("#toast")).toHaveText(says);
    await expect(name).toHaveValue("Football");
  }
});

// Safari leaves the focus in the box when a button is tapped. click() from
// script does the same here.
test("Remove taken twice while a time box keeps the focus removes the two playlists tapped", async ({ page, request }) => {
  await reset(request, { lists: [{ n: "Sundays", f: [0], days: "0" }, { n: "Hoops", f: [1] }, { n: "Rebels", f: [2] }] });
  await page.goto("/");
  await tab(page, "teams");
  const tap = (label) => page.getByRole("button", { name: label }).evaluate((b) => b.click());
  await open(page, "teams/playlists");
  await page.getByLabel("from Sundays").fill("11:00");
  await expectLists(request, "Sundays=nfl:6,@d:0,@t:11:00-00:00;Hoops=nfl:34;Rebels=ncaa:145");
  await tap("Remove Sundays");
  await expectLists(request, "Hoops=nfl:34;Rebels=ncaa:145");
  await tap("Remove Hoops");
  await expectLists(request, "Rebels=ncaa:145");
});

// Another phone or computer changes the playlists while a box on this page has
// the focus, so the card stays as it was drawn.
test.describe("a playlist card behind another phone's change acts on the playlist it shows", () => {
  const list = (page) => page.locator("#listCtls .plist");
  const names = (page) => page.locator("#listCtls .pname").evaluateAll((ns) => ns.map((n) => n.value));
  // Football, Kids and Weekend drawn, the focus in Kids' "from", then `lists` saved elsewhere.
  const behind = async (page, request, lists, picker) => {
    await reset(request, { lists: [{ n: "Football", f: [0] }, { n: "Kids", f: [1], days: "0" }, { n: "Weekend", f: [2] }] });
    await page.goto("/");
    await open(page, "teams/playlists");
    await page.getByLabel("from Kids").fill("11:00");
    await expectLists(request, "Football=nfl:6;Kids=nfl:34,@d:0,@t:11:00-00:00;Weekend=ncaa:145");
    await request.post("/gameday/set?lists=" + encodeURIComponent(lists));
    await push(request);
    // The Playing picker isn't held back, so it says when the page has read them.
    await patient(page.locator("#favList option:not([value^='s:'])")).toHaveText(["All favorites"].concat(picker));
    expect(await names(page)).toEqual(["Football", "Kids", "Weekend"]);
  };
  const KIDS = "Kids=nfl:34,@d:0,@t:11:00-00:00";
  const left = KIDS + ";Weekend=ncaa:145";

  test("Remove", async ({ page, request }) => {
    await behind(page, request, left, ["Kids", "Weekend"]);
    await tapHeld(list(page).nth(1), "Remove Kids");
    await expectLists(request, "Weekend=ncaa:145");
    await patient.poll(() => names(page)).toEqual(["Weekend"]);
  });

  test("rename", async ({ page, request }) => {
    await behind(page, request, left, ["Kids", "Weekend"]);
    // Set from script, so the focus never leaves the time box and the card stays behind.
    await list(page).nth(1).locator(".pname").evaluate((n) => { n.value = "Children"; n.dispatchEvent(new Event("change")); });
    await expectLists(request, "Children=nfl:34,@d:0,@t:11:00-00:00,@was:Kids;Weekend=ncaa:145");
  });

  test("Move down", async ({ page, request }) => {
    await behind(page, request, left, ["Kids", "Weekend"]);
    await tapHeld(list(page).nth(1), "Move down Kids");
    await expectLists(request, "Weekend=ncaa:145;" + KIDS);
    await patient.poll(() => names(page)).toEqual(["Weekend", "Kids"]);
  });

  test("Move down on a playlist deleted there changes nothing and says so", async ({ page, request }) => {
    await behind(page, request, "Football=nfl:6;Weekend=ncaa:145", ["Football", "Weekend"]);
    const before = (await sets(request)).length;
    await tapHeld(list(page).nth(1), "Move down Kids");
    await patient(page.locator("#toast")).toHaveText("The playlist Kids isn't on the panel anymore");
    expect(await names(page)).toEqual(["Football", "Weekend"]);
    expect((await sets(request)).length).toBe(before);
  });
});

// Typing a name and then tapping Remove ends the typing first in Safari: the
// rename goes out, and Remove still takes that playlist.
test("Remove tapped while a new name is still in the box removes that playlist", async ({ page, request }) => {
  await reset(request, { lists: [{ n: "Sundays", f: [0] }, { n: "Hoops", f: [1] }] });
  await page.goto("/");
  await open(page, "teams/playlists");
  await page.locator("#listCtls .pname").nth(0).focus();
  await page.keyboard.type("X");
  await tapHeld(page.locator("#listCtls .plist").nth(0), "Remove Sundays");
  await expectLists(request, "Hoops=nfl:34");
});

test("Move up tapped while an effect playlist's new name is still in the box moves that one", async ({ page, request }) => {
  const fx = [{ e: "Matrix", p: "Default", s: 128, i: 128, w: 15 }];
  await reset(request, { fxlists: [{ n: "Calm", shuffle: false, fx }, { n: "Party", shuffle: false, fx }] });
  await page.goto("/#display/effects");
  await page.locator("#fxCard .pname").nth(1).focus();
  await page.keyboard.press("End");
  await page.keyboard.type("X");
  await tapHeld(page.locator("#fxCard .fxlist").nth(1), "Move up Party");
  await patient.poll(async () => ((await lastFx(request)) || []).map((l) => l.n)).toEqual(["PartyX", "Calm"]);
});

test("the playlists card has no One per sport button", async ({ page, request }) => {
  await reset(request, {
    favs: [
      { l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" },
      { l: "nba", id: 6, abbr: "DAL", name: "Dallas Mavericks" },
      {},
      {},
    ],
  });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/playlists");
  await expect(page.locator("#listAdd")).toBeVisible();
  await expect(page.locator("#listActions button")).toHaveCount(1);
  await expect(page.locator("#listCtls")).toHaveText("No playlists yet.");
});

test("a playlist's options post as tokens: days, hours, only this list, only today", async ({ page, request }) => {
  await reset(request, { lists: [{ n: "Sundays", f: [0] }] });
  await page.goto("/");
  await tab(page, "teams");
  const box = page.locator("#listCtls .plist").nth(0);
  const days = box.locator(".pdays .chip");
  await expect(days).toHaveText(["S", "M", "T", "W", "T", "F", "S"]);
  await expect(box.locator(".phours")).toHaveCount(0);
  await open(page, "teams/playlists");
  await days.nth(0).click();
  await expectSet(request, { lists: "Sundays=nfl:6,@d:0" });
  await expect(box.locator(".phours small")).toHaveText("all day");
  await days.nth(6).click();
  await expectSet(request, { lists: "Sundays=nfl:6,@d:06" });
  await box.getByLabel("from Sundays").fill("11:00");
  await expectSet(request, { lists: "Sundays=nfl:6,@d:06,@t:11:00-00:00" });
  await box.getByLabel("to Sundays").fill("23:00");
  await expectSet(request, { lists: "Sundays=nfl:6,@d:06,@t:11:00-23:00" });
  await expect(box.locator(".phours small")).toHaveText("");
  await box.getByLabel("to Sundays").fill("02:00");
  await expectSet(request, { lists: "Sundays=nfl:6,@d:06,@t:11:00-02:00" });
  await expect(box.locator(".phours small")).toHaveText("into the next morning");
  await box.getByRole("switch", { name: "Only this list's games Sundays" }).click();
  await expectSet(request, { lists: "Sundays=nfl:6,@d:06,@t:11:00-02:00,@only" });
  await box.getByLabel("Only today's games Sundays").selectOption("1");
  await expectSet(request, { lists: "Sundays=nfl:6,@d:06,@t:11:00-02:00,@only,@today:1" });
  await box.getByLabel("Only today's games Sundays").selectOption("");
  await expectSet(request, { lists: "Sundays=nfl:6,@d:06,@t:11:00-02:00,@only" });
  // Clearing the last day drops the hours with it.
  await days.nth(0).click();
  await days.nth(6).click();
  await expectSet(request, { lists: "Sundays=nfl:6,@only" });
  await expect(box.locator(".phours")).toHaveCount(0);
  // The state reads back what the mock kept.
  const st = await deviceState(request);
  expect(st.lists[0]).toEqual({ n: "Sundays", f: [0], days: "", start: "00:00", end: "00:00", only: true, color: "", icon: "", lg: [] });
});

test("a playlist's color and icon post as tokens and show beside its name and in Playing", async ({ page, request }) => {
  await reset(request, { mode: 4, list: 0, lists: [{ n: "Sundays", f: [0], days: "0" }, { n: "Hoops", f: [1] }] });
  await page.goto("/");
  await tab(page, "teams");
  const box = page.locator("#listCtls .plist").nth(0);
  const colors = box.getByRole("group", { name: "Color of Sundays" }).getByRole("button");
  const icons = box.getByRole("group", { name: "Icon of Sundays" }).getByRole("button");
  await open(page, "teams/playlists");
  await expect(colors).toHaveCount(9);
  await expect(icons).toHaveCount(7);
  await expect(colors.nth(0)).toHaveAttribute("aria-pressed", "true");
  // No look: no mark beside the name.
  await expect(box.locator(".ctl > .pmark")).toBeHidden();
  await box.getByRole("button", { name: "Blue" }).click();
  await expectSet(request, { lists: "Sundays=nfl:6,@d:0,@c:blue;Hoops=nfl:34" });
  await expect(box.getByRole("button", { name: "Blue" })).toHaveAttribute("aria-pressed", "true");
  await expect(box.locator(".ctl > .pmark.dot")).toHaveCSS("background-color", "rgb(48, 112, 255)");
  await box.getByRole("button", { name: "Star" }).click();
  await expectSet(request, { lists: "Sundays=nfl:6,@d:0,@c:blue,@i:star;Hoops=nfl:34" });
  // The icon is the panel's pixels in the list's color.
  await expect(box.locator(".ctl > .pmark svg path")).toHaveAttribute("fill", "#3070ff");
  // The state reads back what the mock kept, in the firmware's key order.
  const st = await deviceState(request);
  expect(JSON.stringify(st.lists[0])).toBe(JSON.stringify({ n: "Sundays", f: [0], days: "0", start: "00:00", end: "00:00", only: false, color: "blue", icon: "star", lg: [] }));
  // A rename and a move keep them.
  await box.getByRole("button", { name: "Move down Sundays" }).click();
  await expectSet(request, { lists: "Hoops=nfl:34;Sundays=nfl:6,@d:0,@c:blue,@i:star" });
  // Playing (Home tab) marks the list that plays, and its option comes in its color.
  await tab(page, "board");
  await page.locator("#favList").selectOption({ label: "Sundays" });
  await expectSet(request, { mode: "4", list: "2", sport: "none" });
  await expect(page.locator("#favListMark svg path")).toHaveAttribute("fill", "#3070ff");
  await expect(page.locator("#favList option", { hasText: "Sundays" })).toHaveCSS("color", "rgb(48, 112, 255)");
  await page.locator("#favList").selectOption({ label: "Hoops" });
  await expect(page.locator("#favListMark")).toBeHidden();
  // None takes each back off.
  await tab(page, "teams");
  const moved = page.locator("#listCtls .plist").nth(1);
  await open(page, "teams/playlists");
  await moved.getByRole("group", { name: "Icon of Sundays" }).getByRole("button", { name: "None" }).click();
  await expectSet(request, { lists: "Hoops=nfl:34;Sundays=nfl:6,@d:0,@c:blue" });
  await moved.getByRole("group", { name: "Color of Sundays" }).getByRole("button", { name: "None" }).click();
  await expectSet(request, { lists: "Hoops=nfl:34;Sundays=nfl:6,@d:0" });
});

test("a playlist's options survive a rename and a reorder, and the bar says when a schedule has it on", async ({ page, request }) => {
  await reset(request, {
    mode: 4, list: 2, sched: 2,
    lists: [{ n: "A", f: [0] }, { n: "Sundays", f: [1], days: "0", start: "11:00", end: "23:00", only: true, today: false }],
  });
  await page.goto("/");
  await tab(page, "teams");
  await tab(page, "board");
  await expect(page.locator("#favName")).toHaveText("Playing your Sundays playlist, on its schedule");
  const box = page.locator("#listCtls .plist");
  await expect(box.nth(1).locator(".pdays .chip.on")).toHaveText(["S"]);
  await expect(box.nth(1).getByLabel("Only today's games Sundays")).toHaveValue("0");
  await open(page, "teams/playlists");
  await box.nth(1).getByRole("button", { name: "Move up Sundays" }).click();
  await expectSet(request, { lists: "Sundays=nfl:34,@d:0,@t:11:00-23:00,@only,@today:0;A=nfl:6" });
  // The mock keeps the playing playlist by name, so it is number 1 now.
  await expect(page.locator("#favList")).toHaveValue("1");
  await box.nth(0).locator(".pname").fill("Sunday ball");
  await box.nth(0).locator(".pname").press("Enter");
  await expectSet(request, { lists: "Sunday ball=nfl:34,@d:0,@t:11:00-23:00,@only,@today:0,@was:Sundays;A=nfl:6", list: "1" });
});

test("the Remote card sets each button: a favorite, a sport, a playlist, all, Live games or nothing, and marks the favorite it lands on", async ({ page, request }) => {
  const t = (l, id, abbr, name) => ({ l, id, abbr, name });
  await reset(request, {
    favs: [t("nfl", 6, "DAL", "Dallas Cowboys"), t("nba", 6, "DAL", "Dallas Mavericks"), t("ncaa", 251, "TEX", "Texas Longhorns"), {}],
    lists: [{ n: "Sundays", f: [0] }],
  });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/remote");
  const btns = page.locator("#remoteBtns .rbtn");
  await expect(btns).toHaveCount(4);
  const b1 = btns.nth(0).locator("select");
  // Grouped by sport, every league: each league's live games, the sport
  // row with two favorites in it, the favorites, then another team of each
  // league; the pages under Showing last.
  // Lacrosse is there only in a build with one of its leagues.
  const lacrosse = (await gameLeagues(request)).some((l) => l.sport === "lacrosse") ? ["Lacrosse"] : [];
  await expect(b1.locator("optgroup")).toHaveCount(9 + lacrosse.length);
  expect(await b1.locator("optgroup").evaluateAll((gs) => gs.map((g) => g.label))).toEqual(
    ["Your playlists", "Football", "Basketball", "Baseball", "Hockey", "Soccer", "Volleyball", ...lacrosse, "Your own games", "Choose what to show"]);
  // A sport's rows with the leagues this build has, those in had among them, and the favorites' rows between.
  const all = await gameLeagues(request);
  const sportRows = (sport, had, favs = []) => {
    const names = all.filter((l) => l.sport === sport)
      .map((l) => (/^[A-Z][a-z]/.test(l.name) ? l.name[0].toLowerCase() + l.name.slice(1) : l.name));
    expect(names).toEqual(expect.arrayContaining(had));
    return [...names.map((n) => `All ${n} live games`), ...favs, ...names.map((n) => `Another ${n} team...`)];
  };
  await expect(b1.locator("optgroup[label=Football] option")).toHaveText(
    sportRows("football", ["NFL", "college football"], ["My football teams", "Dallas Cowboys", "Texas Longhorns"]));
  // One basketball favorite: no row of its own.
  await expect(b1.locator("optgroup[label=Basketball] option")).toHaveText(
    sportRows("basketball", ["NBA", "WNBA", "men's college basketball", "women's college basketball"], ["Dallas Mavericks"]));
  await expect(b1.locator("optgroup[label=Hockey] option")).toHaveText(sportRows("hockey", ["NHL", "men's college hockey"]));
  await expect(b1.locator("optgroup[label=Volleyball] option")).toHaveText(sportRows("volleyball", ["women's college volleyball"]));
  await expect(b1.locator("optgroup[label=\"Choose what to show\"] option")).toHaveText(["Scoreboard", "Clock", "Smart board", "Effects"]);
  await expect(b1.locator(":scope > option")).toHaveText(["Its own favorite", "All favorites", "Live games", "Nothing"]);
  await expect(b1).toHaveValue("fav");
  await expect(btns.nth(0).locator("label small")).toHaveText("Favorite 1: Dallas Cowboys.");
  await expect(btns.nth(3).locator("label small")).toHaveText("Favorite 4 (empty).");
  // Button 1 to the Longhorns: the Favorites card's mark moves with it.
  await b1.selectOption("team:ncaa:251");
  await expectSet(request, { remote1: "team:ncaa:251" });
  const rows = page.locator("#favCtls .ctl.fav");
  // Button 3's own favorite is the Longhorns too, so both land there.
  await expect(rows.nth(2).locator("small")).toHaveText("College football · remote button 1, 3");
  await expect(rows.nth(0).locator("small")).toHaveText("NFL");
  await expect(btns.nth(0).locator("label small")).toHaveCount(0);
  await btns.nth(1).locator("select").selectOption("sport:football");
  await expectSet(request, { remote2: "sport:football" });
  await btns.nth(2).locator("select").selectOption("list:Sundays");
  await expectSet(request, { remote3: "list:Sundays" });
  await open(page, "teams/playlists");
  await expect(page.locator("#listCtls .plist").nth(0).locator(".pbtn")).toHaveText("Button 3");
  await open(page, "device/remote");
  await btns.nth(3).locator("select").selectOption("live");
  await expectSet(request, { remote4: "live" });
  await btns.nth(3).locator("select").selectOption("none");
  await expectSet(request, { remote4: "none" });
  // Making another playlist leaves the buttons as they are.
  await tab(page, "teams");
  await open(page, "teams/playlists");
  await page.locator("#listAdd").click();
  await expectSet(request, { lists: "Sundays=nfl:6;Playlist 2=,@was:" });
  const st = await deviceState(request);
  expect(st.remote.map((r) => r.v)).toEqual(["team:ncaa:251", "sport:football", "list:Sundays", "none"]);
});

test("a remote button plays one league's live games, leaving the owner's own leagues alone", async ({ page, request }) => {
  const t = (l, id, abbr, name) => ({ l, id, abbr, name });
  await reset(request, { favs: [t("nfl", 6, "DAL", "Dallas Cowboys"), {}, {}, {}] });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/remote");
  const btns = page.locator("#remoteBtns .rbtn");
  await btns.nth(1).locator("select").selectOption("league:nhl");
  await expectSet(request, { remote2: "league:nhl" });
  await expect(btns.nth(1).locator("label small")).toHaveText("Leaves your own Live games leagues as they are.");
  const st = await deviceState(request);
  expect(st.favs.filter((f) => f.id).length).toBe(1);
  expect(st.remote[1]).toEqual({ v: "league:nhl", gone: false });
});

test("a team that isn't a favorite goes on a button only: marked, counted, out of playlists, and kept as a favorite with a tap", async ({ page, request }) => {
  const t = (l, id, abbr, name) => ({ l, id, abbr, name });
  await reset(request, {
    favs: [t("nfl", 6, "DAL", "Dallas Cowboys"), t("ncaa", 251, "TEX", "Texas Longhorns"), {}, {}],
    lists: [{ n: "Sundays", f: [0] }],
  });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/remote");
  const btns = page.locator("#remoteBtns .rbtn");
  const b1 = btns.nth(0).locator("select").first();
  // Another NFL team opens the NFL's list; nothing is posted until a team is picked.
  await b1.selectOption("pick:nfl");
  const team = btns.nth(0).locator("select.rteam");
  await expect(team).toBeVisible();
  await expect(team.locator("option").first()).toHaveText("Pick a team");
  await expect(team.locator("option", { hasText: "Philadelphia Eagles" })).toHaveCount(1);
  await team.selectOption("nfl:21");
  await expectSet(request, { remote1: "team:nfl:21" });
  await expect(page.locator("#toast")).toHaveText("The Philadelphia Eagles are on button 1 only, not in your favorites elsewhere");
  let st = await deviceState(request);
  expect(st.favs[2]).toMatchObject({ l: "nfl", id: 21, btn: true });
  // The button shows it as Another NFL team, the Eagles picked.
  await expect(b1).toHaveValue("pick:nfl");
  await expect(btns.nth(0).locator("select.rteam")).toHaveValue("nfl:21");
  await expect(btns.nth(0).locator("label small")).toHaveText("Button only: not in All favorites, playlists or take over.");
  // Button 3's own favorite is that place: it counts as empty.
  await expect(btns.nth(2).locator("label small")).toHaveText("Favorite 3 (empty).");
  // The Favorites card marks it; playlists don't offer it; no Eagles in the football sport row's picks.
  await tab(page, "teams");
  const rows = page.locator("#favCtls .ctl.fav");
  await expect(rows).toHaveCount(3);
  await expect(rows.nth(2)).toHaveClass(/btnonly/);
  await expect(rows.nth(2).locator("small")).toHaveText("NFL · Button only (button 1)");
  await open(page, "teams/playlists");
  await expect(page.locator("#listCtls .plist").nth(0).locator(".pteams .chip")).toHaveCount(2);
  // A tap on it in the team picker keeps it as a favorite.
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await page.locator("#q").fill("eagles");
  const tile = page.locator("#tiles [data-key='nfl:21']");
  await expect(tile).toHaveAttribute("aria-pressed", "false");
  await tile.click();
  await expectSet(request, { keepfav: "nfl:21" });
  st = await deviceState(request);
  expect(st.favs[2].btn).toBeUndefined();
  await expect(tile).toHaveAttribute("aria-pressed", "true");
});

test("Try it plays the first favorite's celebration, and a no comes back in the panel's words", async ({ page, request }) => {
  const t = (l, id, abbr, name) => ({ l, id, abbr, name });
  // A button-only team isn't the first favorite; the next game isn't live yet.
  await reset(request, {
    favs: [Object.assign(t("nfl", 21, "PHI", "Philadelphia Eagles"), { btn: true }), t("nhl", 25, "ANA", "Anaheim Ducks"), {}, {}],
    game: { s: "NOT_FOUND", l: "nfl" },
  });
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "display");
  await open(page, "display/celebrations");
  await page.locator("#celebTry").click();
  await expectSet(request, { celebnow: "nhl:25" });
  // With no favorite, the panel's own.
  await reset(request, { favs: [{}, {}, {}, {}], game: { s: "NOT_FOUND", l: "nfl" } });
  await page.reload();
  await settingsIn(page);
  await tab(page, "display");
  await open(page, "display/celebrations");
  await page.locator("#celebTry").click();
  await expectSet(request, { celebnow: "panel" });
  // During a live game the panel says no, once, and the page shows why.
  await reset(request, { favs: [t("nfl", 6, "DAL", "Dallas Cowboys"), {}, {}, {}], game: { s: "IN" } });
  await page.reload();
  await settingsIn(page);
  await tab(page, "display");
  await open(page, "display/celebrations");
  await page.locator("#celebTry").click();
  await expect(page.locator("#toast")).toHaveText("A game is live on the board.");
  const posts = (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/set");
  expect(posts).toHaveLength(1);
  // Celebrations off says so first.
  await reset(request, { celebrate: 0, game: { s: "IN" } });
  const r = await request.post("/gameday/set", { form: { celebnow: "panel", opp: "0" } });
  expect(r.status()).toBe(409);
  expect(await r.json()).toEqual({ error: "Celebrations are set to Off.", why: "off" });
  expect((await deviceState(request)).opp).toBe(true);
});

for (const [what, up] of [["Golf", "golf"], ["several games", "games"]]) {
  test(`Try it with ${what} up in the board's place says celebrations play on the Scoreboard`, async ({ page, request }) => {
    await reset(request, { favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}], game: { s: "NOT_FOUND", l: "nfl" } });
    await request.post("/_sportup?s=" + up);
    await page.goto("/");
    await settingsIn(page);
    await open(page, "display/celebrations");
    await page.locator("#celebTry").click();
    await expect(page.locator("#toast")).toHaveText("Another page is up. Celebrations play on the Scoreboard.");
  });
}

test("a button-only team leaves the favorites when no button is set to it, and a full list adds none", async ({ page, request }) => {
  const t = (l, id, abbr, name) => ({ l, id, abbr, name });
  await reset(request, {
    favs: [t("nfl", 6, "DAL", "Dallas Cowboys"), {}, {}, {}],
    remote: [{ v: "team:nfl:21" }, { v: "fav" }, { v: "fav" }, { v: "fav" }],
  });
  await request.post("/gameday/set", { form: { remote1: "team:nfl:21" } });
  let st = await deviceState(request);
  expect(st.favs[1]).toMatchObject({ id: 21, btn: true });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/remote");
  const btns = page.locator("#remoteBtns .rbtn");
  await btns.nth(0).locator("select").first().selectOption("live");
  await expectSet(request, { remote1: "live" });
  st = await deviceState(request);
  expect(st.favs.filter((f) => f.id).map((f) => f.id)).toEqual([6]);
  // Sixteen favorites: the picker says so and posts nothing.
  const nfl = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16].map((id) => t("nfl", id, "T" + id, "Team " + id));
  await reset(request, { favs: nfl });
  await page.reload();
  await tab(page, "device");
  await open(page, "device/remote");
  await btns.nth(0).locator("select").first().selectOption("pick:nfl");
  await btns.nth(0).locator("select.rteam").selectOption("nfl:21");
  await expect(page.locator("#toast")).toContainText("Your favorites are full (16)");
  st = await deviceState(request);
  expect(st.remote[0].v).toBe("fav");
});

test("a remote button picks a page under Showing; an Effects button saves the effect playing now, and Change edits its own without touching the panel", async ({ page, request }) => {
  await reset(request, {});
  // What Effects is set to on the panel now, before the page reads it
  await request.post("/select/Effect/set?option=DNA");
  await request.post("/select/Effect%20Palette/set?option=Ocean");
  await request.post("/number/Effect%20Speed/set?value=40");
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/remote");
  const btns = page.locator("#remoteBtns .rbtn");
  await expect(btns).toHaveCount(4);
  await btns.nth(0).locator("select").selectOption("clock");
  await expectSet(request, { remote1: "clock" });
  await btns.nth(1).locator("select").selectOption("smartboard");
  await expectSet(request, { remote2: "smartboard" });
  await btns.nth(2).locator("select").selectOption("scoreboard");
  await expectSet(request, { remote3: "scoreboard" });
  await btns.nth(3).locator("select").selectOption("fx");
  await expectSet(request, { remote4: "fx:DNA,Ocean,40,128" });
  const b4 = btns.nth(3).locator("select");
  await expect(b4).toHaveValue("fx:DNA,Ocean,40,128");
  await expect(b4.locator("option:checked")).toHaveText("Effects: DNA, Ocean");
  // Change opens the button's own controls; editing them changes the button only.
  const before = (await entityPosts(request)).length;
  const change = page.locator("#remoteBtns .rfx .linkbtn");
  await expect(change).toHaveText("Change");
  await expect(page.locator("#remoteBtns .rfxedit")).toHaveCount(0);
  await change.click();
  const edit = page.locator("#remoteBtns .rfxedit");
  await expect(edit).toBeVisible();
  await edit.locator("select").nth(0).selectOption("Snow Fall");
  await expectSet(request, { remote4: "fx:Snow Fall,Ocean,40,128" });
  await edit.locator("select").nth(1).selectOption("Red & Blue");
  await expectSet(request, { remote4: "fx:Snow Fall,Red & Blue,40,128" });
  await edit.locator("input[type=range]").nth(1).fill("200");
  await expectSet(request, { remote4: "fx:Snow Fall,Red & Blue,40,200" });
  expect((await entityPosts(request)).length).toBe(before);
  const st = await deviceState(request);
  expect(st.remote.map((r) => r.v)).toEqual(["clock", "smartboard", "scoreboard", "fx:Snow Fall,Red & Blue,40,200"]);
  await expect(b4.locator("option:checked")).toHaveText("Effects: Snow Fall, Red & Blue");
  await page.locator("#remoteBtns .rfx .linkbtn").click();
  await expect(page.locator("#remoteBtns .rfxedit")).toHaveCount(0);
});

test("a remote button whose target is gone falls back to its own favorite and the page says so", async ({ page, request }) => {
  const t = (l, id, abbr, name) => ({ l, id, abbr, name });
  await reset(request, {
    favs: [t("nfl", 6, "DAL", "Dallas Cowboys"), t("nfl", 34, "HOU", "Houston Texans"), {}, {}],
    lists: [{ n: "Sundays", f: [0] }],
    remote: [{ v: "team:nba:6" }, { v: "list:Weekdays" }, { v: "sport:hockey" }, { v: "fav" }],
  });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/remote");
  const btns = page.locator("#remoteBtns .rbtn");
  await expect(btns.nth(0).locator("label small")).toHaveText("That team left your favorites, so it is favorite 1: dallas cowboys for now.");
  await expect(btns.nth(1).locator("label small")).toHaveText("That playlist is gone, so it is favorite 2: houston texans for now.");
  await expect(btns.nth(2).locator("label small")).toHaveText("No favorites in that sport now, so it is favorite 3 (empty) for now.");
  await expect(btns.nth(0).locator("select")).toHaveValue("team:nba:6");
  await expect(btns.nth(0).locator("select option").last()).toHaveText("nba:6 (gone)");
  // The favorites the buttons land on for now carry their marks.
  const rows = page.locator("#favCtls .ctl.fav");
  await expect(rows.nth(0).locator("small")).toHaveText("NFL · remote button 1");
  await expect(rows.nth(1).locator("small")).toHaveText("NFL · remote button 2");
  // Set to the Texans, button 1 is back in use.
  await btns.nth(0).locator("select").selectOption("team:nfl:34");
  await expectSet(request, { remote1: "team:nfl:34" });
  await expect(rows.nth(1).locator("small")).toHaveText("NFL · remote button 1, 2");
});

test("a remote button picks an effect playlist; an emptied or deleted one says so", async ({ page, request }) => {
  const fx = (e) => ({ e, p: "Default", s: 128, i: 128, w: 15 });
  await reset(request, {
    favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}],
    lists: [{ n: "Party", f: [] }],
    fxlists: [{ n: "Party", shuffle: false, fx: [fx("Matrix"), fx("DNA")] }, { n: "Calm", shuffle: true, fx: [fx("Drift")] },
      { n: "Empty", shuffle: false, fx: [] }],
  });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/remote");
  const btns = page.locator("#remoteBtns .rbtn");
  const b1 = btns.nth(0).locator("select");
  // Under Showing, in full, beside the team playlist of the same name; one with no effects isn't offered.
  const showing = b1.locator('optgroup[label="Choose what to show"] option');
  await expect(showing).toHaveText(["Scoreboard", "Clock", "Smart board", "Effects", "Effect playlist: Party", "Effect playlist: Calm"]);
  await expect(b1.locator('optgroup[label="Your playlists"] option')).toHaveText(["Party"]);
  await b1.selectOption("fxlist:Party");
  await expectSet(request, { remote1: "fxlist:Party" });
  await btns.nth(1).locator("select").selectOption("fxlist:Calm");
  await expectSet(request, { remote2: "fxlist:Calm" });
  await expect.poll(async () => (await deviceState(request)).remote.slice(0, 2)).toEqual(
    [{ v: "fxlist:Party", gone: false }, { v: "fxlist:Calm", gone: false }]);
  await expect(b1).toHaveValue("fxlist:Party");
  await expect(b1.locator("option:checked")).toHaveText("Effect playlist: Party");
  // The effect playlist's row says which button plays it.
  await tab(page, "display");
  await open(page, "display/effects");
  await expect(page.locator("#fxListCtls .fxlist").nth(0).locator(".pbtn")).toHaveText("Button 1");
  await expect(page.locator("#fxListCtls .fxlist").nth(1).locator(".pbtn")).toHaveText("Button 2");
  // Calm emptied and Party deleted: both buttons fall back to their own favorites, and say so.
  // The change comes from elsewhere, so the page hears of it on the panel's
  // next board update. Without the push, the page's last read after the
  // button 2 pick can come before the post, and a busy machine waits for the
  // 15 s poll.
  await request.post("/gameday/set", { form: { fxlists: "Calm=;Empty=" } });
  await push(request);
  await tab(page, "device");
  await expect(btns.nth(0).locator("label small")).toHaveText("That effect playlist is gone or has no effects, so it is favorite 1: dallas cowboys for now.");
  await expect(btns.nth(1).locator("label small")).toHaveText("That effect playlist is gone or has no effects, so it is favorite 2 (empty) for now.");
  await expect(b1).toHaveValue("fxlist:Party");
  await expect(b1.locator("option:checked")).toHaveText("Effect playlist: Party (gone)");
});

test("a remote button set to an effect playlist follows it through a rename", async ({ page, request }) => {
  await reset(request, {
    fxlists: [{ n: "Party", shuffle: false, fx: [{ e: "Matrix", p: "Default", s: 128, i: 128, w: 15 }] }],
    remote: [{ v: "fav" }, { v: "fav" }, { v: "fxlist:Party" }, { v: "fav" }],
  });
  await page.goto("/");
  await tab(page, "display");
  const name = page.locator("#fxListCtls .fxlist").nth(0).locator(".pname");
  await open(page, "display/effects");
  await name.fill("Disco");
  await name.press("Enter");
  await expect.poll(async () => (await deviceState(request)).remote[2]).toEqual({ v: "fxlist:Disco", gone: false });
  await tab(page, "device");
  await open(page, "device/remote");
  await expect(page.locator("#remoteBtns .rbtn").nth(2).locator("select")).toHaveValue("fxlist:Disco");
});

test("a remote button set to a playlist follows it through a rename", async ({ page, request }) => {
  const t = (l, id, abbr, name) => ({ l, id, abbr, name });
  await reset(request, {
    favs: [t("nfl", 6, "DAL", "Dallas Cowboys"), t("nfl", 34, "HOU", "Houston Texans"), {}, {}],
    lists: [{ n: "Sundays", f: [0] }, { n: "Texans", f: [1] }],
    remote: [{ v: "list:Sundays" }, { v: "fav" }, { v: "fav" }, { v: "fav" }],
  });
  await page.goto("/");
  await tab(page, "teams");
  const name = page.locator("#listCtls .plist").nth(0).locator(".pname");
  await open(page, "teams/playlists");
  await name.fill("Game day");
  await name.press("Enter");
  await expectSet(request, { lists: "Game day=nfl:6,@was:Sundays;Texans=nfl:34" });
  await expect.poll(async () => (await deviceState(request)).remote[0]).toEqual({ v: "list:Game day", gone: false });
  await tab(page, "device");
  await open(page, "device/remote");
  await expect(page.locator("#remoteBtns .rbtn").nth(0).locator("select")).toHaveValue("list:Game day");
});

// The panel is told which playlist a new name was, comma and all, so it never
// takes one added for one renamed.
test("a renamed playlist says what it was called, and a new one that it's new", async ({ page, request }) => {
  await reset(request, {
    lists: [{ n: "Sun, late", f: [0] }, { n: "Hoops", f: [1] }],
    remote: [{ v: "list:Sun, late" }, { v: "list:Hoops" }, { v: "fav" }, { v: "fav" }],
  });
  const posts = [];
  await page.route("**/gameday/settings", async (route) => {
    posts.push(JSON.parse(route.request().postData()).lists);
    await route.continue();
  });
  await page.goto("/");
  await open(page, "teams/playlists");
  const name = page.locator("#listCtls .pname").nth(0);
  await name.fill("Football");
  await name.press("Enter");
  const button = async (n) => (await deviceState(request)).remote[n];
  await expect.poll(() => button(0)).toEqual({ v: "list:Football", gone: false });
  expect(posts[0].map((l) => [l.n, l.was])).toEqual([["Football", "Sun, late"], ["Hoops", undefined]]);
  expect(posts[0][0].t).toEqual(["nfl:6"]);
  await page.locator("#listAdd").click();
  await expect.poll(() => posts.length).toBe(2);
  expect(posts[1].map((l) => [l.n, l.was])).toEqual([["Football", undefined], ["Hoops", undefined], ["Playlist 3", ""]]);
  await expect.poll(async () => (await deviceState(request)).lists.map((l) => l.n)).toEqual(["Football", "Hoops", "Playlist 3"]);
});

// A restored backup or fav1=none leaves an empty slot ahead of the teams;
// playlists count places in the slot list, gaps and all.
test("a gap in the favorites keeps each playlist's teams", async ({ page, request }) => {
  const t = (l, id, abbr, name) => ({ l, id, abbr, name });
  await reset(request, {
    favs: [{}, t("nfl", 6, "DAL", "Dallas Cowboys"), t("nfl", 34, "HOU", "Houston Texans"), {}],
    lists: [{ n: "Both", f: [1, 2] }],
  });
  await page.goto("/");
  await tab(page, "teams");
  const chips = page.locator("#listCtls .plist").nth(0).locator(".pteams .chip");
  await expect(chips).toHaveText(["DAL", "HOU"]);
  await open(page, "teams/playlists");
  await expect(page.locator("#listCtls .plist .pteams .chip.on")).toHaveText(["DAL", "HOU"]);
  await chips.filter({ hasText: "HOU" }).click();
  await expectSet(request, { lists: "Both=nfl:6" });
  await expect(page.locator("#listCtls .plist .pteams .chip.on")).toHaveText(["DAL"]);
});

// All 16 playlists with every favorite are about 3 KB, far past the panel's
// 512-byte URL and its 1 KB form body; the mock refuses both as the panel does.
test("all 16 playlists with every favorite save", async ({ page, request }) => {
  const favs = Array.from({ length: 16 }, (_, i) => ({ l: "nfl", id: i + 1, abbr: "T" + (i + 1), name: "Team " + (i + 1) }));
  const all = Array.from({ length: 16 }, (_, i) => i);
  const keys = favs.map((f) => "nfl:" + f.id).join(",");
  await reset(request, { favs, lists: Array.from({ length: 15 }, (_, i) => ({ n: "Playlist " + (i + 1), f: all })) });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/playlists");
  await expect(page.locator("#listCtls .plist")).toHaveCount(15);
  await page.locator("#listAdd").click();
  const want = Array.from({ length: 15 }, (_, i) => "Playlist " + (i + 1) + "=" + keys).join(";") + ";Playlist 16=";
  await expectSet(request, { lists: want + ",@was:" });
  await page.locator("#listCtls .plist").nth(15).locator(".pteams .chip").first().click();
  await expectSet(request, { lists: want + "nfl:1" });
  await expect(page.locator("#toast")).not.toContainText("did not respond");
});

test("a playlist needs no favorites: sports alone", async ({ page, request }) => {
  await reset(request, { favs: [{}, {}, {}, {}] });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/playlists");
  await expect(page.locator("#listCtls")).toHaveText("No playlists yet.");
  await page.locator("#listAdd").click();
  await expectSet(request, { lists: "Playlist 1=,@was:" });
  const box = page.locator("#listCtls .plist").nth(0);
  await expect(box.locator(".pteams .chip")).toHaveCount(0);
  const sports = box.getByRole("group", { name: "Sports in Playlist 1" });
  await sports.getByRole("button", { name: /^More leagues/ }).click();
  await sports.getByRole("button", { name: /^Hockey/ }).click();
  await sports.locator(".sports").getByRole("button", { name: "NHL", exact: true }).click();
  await expectSet(request, { lists: "Playlist 1=,@lg:nhl" });
  await expect(box.locator(".phint")).toHaveText("Plays live NHL games. Add teams to have them take over while they play.");
});

test("a playlist's sports post as @lg tokens beside its teams, and the bar says it plays their live games", async ({ page, request }) => {
  await reset(request, {
    mode: 4,
    favs: [
      { l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" },
      { l: "nba", id: 6, abbr: "DAL", name: "Dallas Mavericks" },
      {},
      {},
    ],
    lists: [{ n: "Sunday", f: [0, 1] }],
    list: 1,
  });
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "teams");
  const box = page.locator("#listCtls .plist").nth(0);
  await open(page, "teams/playlists");
  const sports = box.getByRole("group", { name: "Sports in Sunday" });
  const league = (name) => sports.locator(".sports").getByRole("button", { name, exact: true });
  // Every league the panel knows, once.
  expect((await sports.locator(".sports .chip").allTextContents()).sort()).toEqual((await gameLeagues(request)).map((l) => l.name).sort());
  await expect(box.locator(".phint")).toHaveCount(0);
  await sports.getByRole("button", { name: /^More leagues/ }).click();
  await sports.getByRole("button", { name: /^Football/ }).click();
  await sports.getByRole("button", { name: /^Hockey/ }).click();
  await expect(box.getByRole("switch", { name: "Only this list's games Sunday" })).toBeVisible();
  await league("NFL").click();
  await expectSet(request, { lists: "Sunday=nfl:6,nba:6,@lg:nfl" });
  await expect(league("NFL")).toHaveAttribute("aria-pressed", "true");
  await expect(box.locator(".phint")).toHaveText("Plays live NFL games. Its teams take over while their game is on.");
  // Favorite teams' own rules don't apply to live games.
  await expect(box.getByRole("switch", { name: "Only this list's games Sunday" })).toHaveCount(0);
  await expect(box.getByLabel("Only today's games Sunday")).toHaveCount(0);
  // A second sport goes in kLeagues order, after the options and look.
  await box.getByRole("button", { name: "Blue" }).click();
  await expectSet(request, { lists: "Sunday=nfl:6,nba:6,@c:blue,@lg:nfl" });
  await league("NHL").click();
  await expectSet(request, { lists: "Sunday=nfl:6,nba:6,@c:blue,@lg:nfl,@lg:nhl" });
  const st = await deviceState(request);
  expect(st.lists[0].lg).toEqual(["nfl", "nhl"]);
  await tab(page, "board");
  await expect(page.locator("#favName")).toHaveText("Playing your Sunday playlist: live NFL and NHL games, and its teams while they play");
  // Taking the sports back out makes it a playlist of teams again.
  await tab(page, "teams");
  await open(page, "teams/playlists");
  await league("NFL").click();
  await expectSet(request, { lists: "Sunday=nfl:6,nba:6,@c:blue,@lg:nhl" });
  await league("NHL").click();
  await expectSet(request, { lists: "Sunday=nfl:6,nba:6,@c:blue" });
  await expect(box.getByRole("switch", { name: "Only this list's games Sunday" })).toBeVisible();
  // An app that doesn't know sports yet sends none: the playlist keeps its own.
  // Last, as a tap here could go out on the first of these two posts.
  await request.post("/gameday/settings", { data: { schema: 1, lists: [{ n: "Sunday", t: ["nfl:6", "nba:6"], lg: ["nfl", "nhl"] }] } });
  await request.post("/gameday/settings", { data: { schema: 1, lists: [{ n: "Sunday", t: ["nfl:6"] }] } });
  expect((await deviceState(request)).lists[0].lg).toEqual(["nfl", "nhl"]);
});

test("Favorite teams plays a playlist: the picker posts it, the bar names it, the others dim", async ({ page, request }) => {
  const t = (abbr, name, id) => ({ l: "nfl", id, abbr, name });
  await reset(request, {
    mode: 4,
    lists: [{ n: "Texans", f: [1] }],
    list: 0,
    next: [
      { slot: 1, t: t("DAL", "Dallas Cowboys", 6), id: "1", s: "PRE", kick: 1792531500, oi: 21, oa: "PHI", ts: 0, os: 0, tv: "FOX", detail: "" },
      { slot: 2, t: t("HOU", "Houston Texans", 34), id: "5", s: "PRE", kick: 1792620000, oi: 30, oa: "JAX", ts: 0, os: 0, tv: "CBS", detail: "" },
    ],
  });
  await page.goto("/");
  await expect(page.locator("#favListRow")).toBeVisible();
  await expect(page.locator("#favList option")).toHaveText(["All favorites", "Texans"]);
  await expect(page.locator("#favName")).toHaveText("None of your teams are playing. Showing their next games.");
  await expect(page.locator("#upnextList .un.out")).toHaveCount(0);
  await page.locator("#favList").selectOption("1");
  await expectSet(request, { mode: "4", list: "1", sport: "none" });
  await expect(page.locator("#favName")).toHaveText("Playing your Texans playlist");
  await expect(page.locator("#upnextList .un.out .n")).toHaveText(["DAL vs PHI"]);
});

test("Playing has a row per sport after All favorites, then the owner's playlists", async ({ page, request }) => {
  const t = (l, abbr, name, id) => ({ l, id, abbr, name });
  await reset(request, {
    mode: 4,
    favs: [t("nfl", "DAL", "Dallas Cowboys", 6), t("nba", "DAL", "Dallas Mavericks", 6), t("ncaa", "TEX", "Texas Longhorns", 251), {}],
    lists: [{ n: "Football", f: [0] }],
    list: 1,
    next: [
      { slot: 1, t: t("nfl", "DAL", "Dallas Cowboys", 6), id: "1", s: "PRE", kick: 1792531500, oi: 21, oa: "PHI", ts: 0, os: 0, tv: "FOX", detail: "" },
      { slot: 2, t: t("nba", "DAL", "Dallas Mavericks", 6), id: "2", s: "PRE", kick: 1792540000, oi: 13, oa: "LAL", ts: 0, os: 0, tv: "ESPN", detail: "" },
      { slot: 3, t: t("ncaa", "TEX", "Texas Longhorns", 251), id: "3", s: "PRE", kick: 1792620000, oi: 333, oa: "ALA", ts: 0, os: 0, tv: "ABC", detail: "" },
    ],
  });
  await page.goto("/");
  await expect(page.locator("#favList option")).toHaveText(["All favorites", "All football", "All basketball", "Football"]);
  await expect(page.locator("#favList")).toHaveValue("1");
  await page.locator("#favList").selectOption("s:basketball");
  await expectSet(request, { mode: "4", list: "0", sport: "basketball" });
  await expect(page.locator("#favList")).toHaveValue("s:basketball");
  await expect(page.locator("#favName")).toHaveText("None of your basketball teams are playing. Showing their next games.");
  await expect(page.locator("#upnextList .un.out .n")).toHaveText(["DAL vs PHI", "TEX vs ALA"]);
  expect((await deviceState(request)).sport).toBe("basketball");
  // The sport rows aren't playlists: nothing in the Playlists card for them.
  await open(page, "teams/playlists");
  await expect(page.locator("#listCtls .plist")).toHaveCount(1);
  await tab(page, "board");
  await page.locator("#favList").selectOption("0");
  await expectSet(request, { mode: "4", list: "0", sport: "none" });
  await expect(page.locator("#favName")).toHaveText("None of your teams are playing. Showing their next games.");
  expect((await deviceState(request)).sport).toBe("");
});

test("sport rows come and go with the favorites", async ({ page, request }) => {
  const t = (l, abbr, name, id) => ({ l, id, abbr, name });
  await reset(request, { mode: 4, favs: [t("nfl", "DAL", "Dallas Cowboys", 6), t("ncaa", "TEX", "Texas Longhorns", 251), {}, {}] });
  await page.goto("/");
  // One sport: All favorites already is it, so there are no rows and no picker.
  await expect(page.locator("#favbar")).toBeVisible();
  await expect(page.locator("#favListRow")).toBeHidden();
  await request.post("/gameday/set?favs=nfl:6,ncaa:251,nhl:25");
  await page.reload();
  await expect(page.locator("#favListRow")).toBeVisible();
  await expect(page.locator("#favList option")).toHaveText(["All favorites", "All football", "All hockey"]);
  await page.locator("#favList").selectOption("s:hockey");
  await expectSet(request, { mode: "4", list: "0", sport: "hockey" });
  // The hockey favorite goes: so does its row, and every favorite plays.
  await request.post("/gameday/set?favs=nfl:6,ncaa:251");
  await page.reload();
  await expect(page.locator("#favListRow")).toBeHidden();
  expect((await deviceState(request)).sport).toBe("");
});

test("Playing has a Tournaments group after the sport rows while the panel offers one, and picking it posts tourney=", async ({ page, request }) => {
  const t = (l, abbr, name, id) => ({ l, id, abbr, name });
  await reset(request, {
    mode: 4,
    favs: [t("nfl", "DAL", "Dallas Cowboys", 6), t("nba", "DAL", "Dallas Mavericks", 6), {}, {}],
    lists: [{ n: "Football", f: [0] }],
    list: 0,
    tourneys: [{ k: "bowls", n: "Bowl season" }, { k: "nfl_playoffs", n: "NFL playoffs" }],
    next: [
      { slot: 1, t: t("nfl", "DAL", "Dallas Cowboys", 6), id: "1", s: "PRE", kick: 1792531500, oi: 21, oa: "PHI", ts: 0, os: 0, tv: "FOX", detail: "" },
      { slot: 2, t: t("nba", "DAL", "Dallas Mavericks", 6), id: "2", s: "PRE", kick: 1792540000, oi: 13, oa: "LAL", ts: 0, os: 0, tv: "ESPN", detail: "" },
    ],
  });
  await page.goto("/");
  await expect(page.locator("#favList option")).toHaveText(["All favorites", "All football", "All basketball", "Bowl season", "NFL playoffs", "Football"]);
  await expect(page.locator("#favList optgroup")).toHaveCount(1);
  await expect(page.locator('#favList optgroup[label="Tournaments"] option')).toHaveText(["Bowl season", "NFL playoffs"]);
  await page.locator("#favList").selectOption("t:bowls");
  await expectSet(request, { tourney: "bowls" });
  await expect(page.locator("#favList")).toHaveValue("t:bowls");
  await expect(page.locator("#favName")).toHaveText("Playing Bowl season: bowl games and the CFP, and your teams while they play");
  // Every favorite still plays: none is greyed as outside the row.
  await expect(page.locator("#upnextList .un.out")).toHaveCount(0);
  let st = await deviceState(request);
  expect([st.tourney, st.sport, st.list, st.mode]).toEqual(["bowls", "", 0, 4]);
  // The page shows the panel's answer: still playing after a fresh read.
  await page.reload();
  await expect(page.locator("#favList")).toHaveValue("t:bowls");
  // A sport row picked plays in its place, as the panel stops the tournament row.
  await page.locator("#favList").selectOption("s:basketball");
  await expectSet(request, { mode: "4", list: "0", sport: "basketball" });
  await expect(page.locator("#favList")).toHaveValue("s:basketball");
  await expect(page.locator("#favName")).toHaveText("None of your basketball teams are playing. Showing their next games.");
  st = await deviceState(request);
  expect([st.tourney, st.sport]).toEqual(["", "basketball"]);
  // So does a playlist, and All favorites.
  await page.locator("#favList").selectOption("t:nfl_playoffs");
  await expectSet(request, { tourney: "nfl_playoffs" });
  await expect(page.locator("#favName")).toHaveText("Playing NFL playoffs: the NFL playoffs, and your teams while they play");
  await page.locator("#favList").selectOption("1");
  await expectSet(request, { mode: "4", list: "1", sport: "none" });
  await expect(page.locator("#favList")).toHaveValue("1");
  await expect(page.locator("#favName")).toHaveText("Playing your Football playlist");
  expect((await deviceState(request)).tourney).toBe("");
  await page.locator("#favList").selectOption("t:bowls");
  await expect.poll(async () => (await deviceState(request)).tourney).toBe("bowls");
  await page.locator("#favList").selectOption("0");
  await expectSet(request, { mode: "4", list: "0", sport: "none" });
  await expect(page.locator("#favList")).toHaveValue("0");
  await expect(page.locator("#favName")).toHaveText("None of your teams are playing. Showing their next games.");
  expect((await deviceState(request)).tourney).toBe("");
  // The remote buttons don't offer them.
  await tab(page, "device");
  await open(page, "device/remote");
  const b1 = page.locator("#remoteBtns .rbtn select").first();
  await expect(b1.locator("option", { hasText: "All favorites" })).toHaveCount(1);
  await expect(b1.locator("option", { hasText: /Bowl season|NFL playoffs/ })).toHaveCount(0);
});

test("with no tournament row offered there's no Tournaments group, and one not offered is refused", async ({ page, request }) => {
  const t = (l, abbr, name, id) => ({ l, id, abbr, name });
  const favs = [t("nfl", "DAL", "Dallas Cowboys", 6), t("nba", "DAL", "Dallas Mavericks", 6), {}, {}];
  await reset(request, { mode: 4, favs });
  await page.goto("/");
  await expect(page.locator("#favList option")).toHaveText(["All favorites", "All football", "All basketball"]);
  await expect(page.locator("#favList optgroup")).toHaveCount(0);
  await request.post("/gameday/set?tourney=bowls");
  expect((await deviceState(request)).tourney).toBe("");
  // One sport and no playlists: the tournament row alone brings the picker up.
  await reset(request, { mode: 4, tourneys: [{ k: "ncaa_volleyball", n: "NCAA volleyball" }] });
  await page.reload();
  await expect(page.locator("#favListRow")).toBeVisible();
  await expect(page.locator("#favList option")).toHaveText(["All favorites", "NCAA volleyball"]);
  await page.locator("#favList").selectOption("t:ncaa_volleyball");
  await expectSet(request, { tourney: "ncaa_volleyball" });
  await expect(page.locator("#favName")).toHaveText("Playing NCAA volleyball: the NCAA volleyball tournament, and your teams while they play");
  // Its dates end: the row goes, and every favorite plays.
  await reset(request, { mode: 4, tourney: "ncaa_volleyball" });
  await page.reload();
  await expect(page.locator("#favbar")).toBeVisible();
  await expect(page.locator("#favListRow")).toBeHidden();
  await expect(page.locator("#favName")).toHaveText("None of your teams are playing. Showing their next games.");
});

test("the playing picker is hidden without playlists", async ({ page, request }) => {
  await reset(request, { mode: 4 });
  await page.goto("/");
  await expect(page.locator("#favbar")).toBeVisible();
  await expect(page.locator("#favListRow")).toBeHidden();
});

test("the favorites picker stays open: checks, a tap adds or takes out, a count, Done", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await expect(page.locator("#favCtls .ctl.fav")).toHaveCount(3);
  await page.locator("#favAdd").click();
  await expect(page.locator("#modal")).toHaveClass(/open/);
  await expect(page.locator("#favCount")).toHaveText("3 of 16 favorites");
  await expect(page.locator("#close")).toHaveText("Done");
  await openLeague(page, "nfl");
  // Teams already in the list show checked.
  const dal = page.locator("#tiles .tile", { hasText: "Dallas Cowboys" });
  await expect(dal).toHaveClass(/\bon\b/);
  await expect(dal).toHaveAttribute("aria-pressed", "true");

  const gb = page.locator("#tiles .tile", { hasText: "Green Bay Packers" });
  await expect(gb).toHaveAttribute("aria-pressed", "false");
  await gb.click();
  await expectSet(request, { favs: "nfl:6,nfl:34,ncaa:145,nfl:9" });
  await expect(page.locator("#modal")).toHaveClass(/open/);
  await expect(gb).toHaveAttribute("aria-pressed", "true");
  await expect(page.locator("#favCount")).toHaveText("4 of 16 favorites");
  await expect(page.locator("#toast")).toHaveText("Added the Green Bay Packers");

  // A tap on a checked team takes it out.
  await dal.click();
  await expectSet(request, { favs: "nfl:34,ncaa:145,nfl:9" });
  await expect(dal).toHaveAttribute("aria-pressed", "false");
  await expect(page.locator("#favCount")).toHaveText("3 of 16 favorites");
  await expect(page.locator("#toast")).toHaveText("Removed the Dallas Cowboys");

  await page.locator("#close").click();
  await expect(page.locator("#modal")).not.toHaveClass(/open/);
  await expect(page.locator("#favCtls .ctl.fav label")).toHaveText([/^1\. Houston Texans/, /^2\. Ole Miss/, /^3\. Green Bay Packers/]);
});

test("the favorites picker says when the list is full", async ({ page, request }) => {
  const mlb = (n) => Array.from({ length: n }, (_, i) => ({ l: "mlb", id: i + 1 }));
  await reset(request, { favs: mlb(15) });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await expect(page.locator("#favCount")).toHaveText("15 of 16 favorites");
  await openLeague(page, "nfl");
  await page.locator("#tiles .tile", { hasText: "Dallas Cowboys" }).click();
  await expect(page.locator("#favCount")).toHaveText("16 of 16 favorites");
  await expect.poll(async () => (await sets(request)).length).toBe(1);
  await page.locator("#tiles .tile", { hasText: "Green Bay Packers" }).click();
  await expect(page.locator("#toast")).toHaveText("That's the most favorites the panel holds");
  await sleep(500);
  expect((await sets(request)).length).toBe(1);
});

// Favorites and playlists post whole, so a post made from lists the page hasn't
// read yet takes away everything the panel had.
const SET_UP = {
  favs: [{ l: "nfl", id: 6 }, { l: "mlb", id: 13 }, { l: "nba", id: 6 }, { l: "nhl", id: 9 }],
  lists: [{ n: "Football", f: [0] }, { n: "Kids", f: [1, 2] }],
};
const STILL_READING = "Still reading the panel's settings. Try again in a moment.";

test("nothing is saved before the page has read the panel's settings, and no favorite or playlist is lost", async ({ page, request }) => {
  await reset(request, SET_UP);
  let release;
  const held = new Promise((r) => { release = r; });
  await page.route("**/gameday/state*", async (route) => { await held; await route.continue(); });
  await page.goto("/#teams/playlists");
  // force: a tap on a button that's off, where Playwright would wait for it to come on.
  await page.locator("#listAdd").click({ force: true });
  await expect(page.locator("#listAdd")).toBeDisabled();
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click({ force: true });
  await expect(page.locator("#favAdd")).toBeDisabled();
  // Add a team in the list opens the same chooser.
  await page.locator("#row-teams-add").click();
  await expect(page.locator("#toast")).toHaveText("Still reading the panel's settings. Try again in a moment.");
  await expect(page.locator("#modal")).not.toHaveClass(/open/);
  // A switch, a dropdown and a mode button aren't sent either, and the page says why.
  await open(page, "teams/play");
  await page.locator('.sw[data-set="today"]').click();
  await expect(page.locator("#toast")).toHaveText(STILL_READING);
  await choose(page.locator("#release"), "300");
  await tab(page, "board");
  for (const b of await page.locator("#modes button").all()) {
    await b.click();
    await expect(page.locator("#toast")).toHaveText(STILL_READING);
  }
  await open(page, "teams/favorites");

  release();
  // The page gives up on a read after 8 seconds, and a slow machine takes longer than
  // that to get here: an update from the panel has it read again.
  await expect(async () => {
    await request.post("/_push?name=Game%20Status");
    await expect(page.locator("#favCtls .ctl.fav")).toHaveCount(4, { timeout: 1000 });
  }).toPass();
  // The choice that wasn't sent doesn't stay in its box.
  await expect(page.locator("#release")).toHaveValue("30");
  // Posts go out in tap order, so these two being the only ones means none came before.
  await open(page, "teams/playlists");
  await page.locator("#listAdd").click();
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await page.locator('#tiles [data-key="nfl:12"]').click();
  await expect.poll(() => sets(request)).toHaveLength(2);
  const [list, fav] = await sets(request);
  expect(list).toEqual({ lists: "Football=nfl:6;Kids=mlb:13,nba:6;Playlist 3=,@was:" });
  expect(fav).toEqual({ favs: "nfl:6,mlb:13,nba:6,nhl:9,nfl:12" });
  // Read by now, a mode button is saved and says its name.
  await page.locator("#close").click();
  await tab(page, "board");
  await page.locator('#modes button[data-mode="5"]').click();
  await expect(page.locator("#toast")).toHaveText("Live games");
  await expect.poll(() => sets(request)).toHaveLength(3);
  expect((await sets(request))[2]).toEqual({ mode: "5" });
});

test("a team tapped in the chooser while the panel starts up doesn't replace the favorites", async ({ page, request }) => {
  await reset(request, SET_UP);
  await page.goto("/#teams");
  await expect(page.locator("#favCtls .ctl.fav")).toHaveCount(4);
  await page.locator("#favAdd").click();
  // A panel that just started answers without its settings.
  await page.route("**/gameday/state*", (route) => route.fulfill({ json: { health: {}, wifi: {}, ages: {} } }));
  await push(request);
  await expect(page.locator("#favCount")).toHaveText("0 of 4 favorites");
  await page.locator('#tiles [data-key="nfl:12"]').click();
  await expect(page.locator("#toast")).toHaveText(STILL_READING);
  await settled(page);
  expect(await sets(request)).toEqual([]);
});

// Two phones: the page still shows the list it read before the other phone saved
// its own. Each list expected here is worked out by hand: the other phone's
// list with the one tap made to it.
const otherPhone = async (request, params) => {
  const r = "favs" in params ? await request.post("/gameday/set?favs=" + params.favs)
    : await request.post("/gameday/settings", { data: { schema: 1, ...params } });
  expect(r.ok()).toBe(true);
};
// The page reads the panel again by itself after each save. On a busy machine that
// read can land after the other phone's save and before the tap, which then means
// the new list. behind(save, tap) holds the page's reads from before the save until
// the tap is made. Call twoPhones before the page loads, so it sees every read.
const twoPhones = async (page) => {
  const reads = new Set();
  held.set(page, reads);
  let gate = null;
  await page.route("**/gameday/state*", async (route) => {
    while (gate) await gate;
    const read = (async () => route.fulfill({ response: await route.fetch() }))();
    reads.add(read);
    try {
      await read;
    } finally {
      reads.delete(read);
    }
  });
  return async (save, tap) => {
    let open;
    gate = new Promise((r) => { open = r; });
    try {
      while (reads.size) await Promise.all(reads);
      await save();
      await tap();
    } finally {
      gate = null;
      open();
    }
  };
};
const favsNow = async (request) => (await deviceState(request)).favs.filter((f) => f.id).map((f) => f.l + ":" + f.id).join(",");
const listsNow = async (request) => {
  const st = await deviceState(request);
  return st.lists.map((l) => l.n + "=" + l.f.map((i) => st.favs[i].l + ":" + st.favs[i].id).join(","));
};
const favRow = (page, name) => page.locator("#favCtls .ctl.fav", { hasText: name });
const favTap = (page, name, button) => favRow(page, name).getByRole("button", { name: button }).click();
const openTeams = async (page, request, state) => {
  await reset(request, state);
  await page.goto("/#teams/favorites");
  await expect(page.locator("#favCtls .ctl.fav").first()).toBeVisible();
};
// Cowboys, Texans, Ole Miss
const THREE = { favs: [{ l: "nfl", id: 6 }, { l: "nfl", id: 34 }, { l: "ncaa", id: 145 }] };

test("a favorite added on another phone stays when this one moves, removes or adds one", async ({ page, request }) => {
  const behind = await twoPhones(page);
  await openTeams(page, request, THREE);
  await behind(
    () => otherPhone(request, { favs: "nfl:6,nfl:34,ncaa:145,mlb:10" }),
    () => favTap(page, "Houston Texans", "Move up"),
  );
  await expect.poll(() => favsNow(request)).toBe("nfl:34,nfl:6,ncaa:145,mlb:10");
  // The page shows the other phone's team from the same read.
  await expect(favRow(page, "New York Yankees")).toBeVisible();

  await behind(
    () => otherPhone(request, { favs: "nfl:34,nfl:6,ncaa:145,mlb:10,nba:6" }),
    () => favTap(page, "Dallas Cowboys", "Remove"),
  );
  await expect.poll(() => favsNow(request)).toBe("nfl:34,ncaa:145,mlb:10,nba:6");

  await page.locator("#favAdd").click();
  await behind(
    () => otherPhone(request, { favs: "nfl:34,ncaa:145,mlb:10,nba:6,nhl:9" }),
    () => page.locator('#tiles [data-key="nfl:12"]').click(),
  );
  await expect.poll(() => favsNow(request)).toBe("nfl:34,ncaa:145,mlb:10,nba:6,nhl:9,nfl:12");
});

test("a favorite another phone took out doesn't come back, and a move past it goes one place", async ({ page, request }) => {
  const behind = await twoPhones(page);
  await openTeams(page, request, { favs: [...THREE.favs, { l: "mlb", id: 10 }] });
  // The Yankees move up past Ole Miss, which is gone: up one place, past the Texans.
  await behind(
    () => otherPhone(request, { favs: "nfl:6,nfl:34,mlb:10" }),
    () => favTap(page, "New York Yankees", "Move up"),
  );
  await expect.poll(() => favsNow(request)).toBe("nfl:6,mlb:10,nfl:34");
  await expect(favRow(page, "Ole Miss")).toHaveCount(0);

  // Moving one that is gone itself saves nothing and says so.
  let before;
  await behind(
    async () => {
      await otherPhone(request, { favs: "nfl:6,mlb:10" });
      before = (await sets(request)).length;
    },
    () => favTap(page, "Houston Texans", "Move up"),
  );
  await expect(page.locator("#toast")).toHaveText("That one isn't in your favorites anymore");
  await expect(favRow(page, "Houston Texans")).toHaveCount(0);
  // Removing one that is gone has nothing to save.
  await behind(
    () => otherPhone(request, { favs: "nfl:6" }),
    () => favTap(page, "New York Yankees", "Remove"),
  );
  await expect(favRow(page, "New York Yankees")).toHaveCount(0);
  await settled(page);
  expect((await sets(request)).length).toBe(before + 1);  // the other phone's own
  expect(await favsNow(request)).toBe("nfl:6");
});

test("a favorite both phones add is there once, and a list the other phone filled takes no more", async ({ page, request }) => {
  const behind = await twoPhones(page);
  await openTeams(page, request, THREE);
  await page.locator("#favAdd").click();
  await behind(
    () => otherPhone(request, { favs: "nfl:12,nfl:6,nfl:34,ncaa:145" }),
    () => page.locator('#tiles [data-key="nfl:12"]').click(),
  );
  await expect(page.locator("#toast")).toHaveText("Added the Kansas City Chiefs");
  expect(await favsNow(request)).toBe("nfl:12,nfl:6,nfl:34,ncaa:145");

  const mlb = Array.from({ length: 16 }, (_, i) => "mlb:" + (i + 1)).join(",");
  await behind(
    () => otherPhone(request, { favs: mlb }),
    () => page.locator('#tiles [data-key="nfl:9"]').click(),
  );
  await expect(page.locator("#toast")).toHaveText("That's the most favorites the panel holds");
  expect(await favsNow(request)).toBe(mlb);
  // Full on this page, but the other phone has made room.
  await expect(page.locator("#favCount")).toHaveText("16 of 16 favorites");
  await behind(
    () => otherPhone(request, { favs: "mlb:1" }),
    () => page.locator('#tiles [data-key="nfl:9"]').click(),
  );
  await expect.poll(() => favsNow(request)).toBe("mlb:1,nfl:9");
});

test("quick favorite taps all land while the panel is still applying the one before", async ({ page, request }) => {
  await openTeams(page, request, THREE);
  // The panel answers a save before it applies it: the first read after each
  // save still has the state from before the save.
  let old = null, stale = 0;
  await page.route("**/gameday/set?*", async (route) => {
    old = await deviceState(request);
    await route.continue();
  });
  await page.route("**/gameday/state*", async (route) => {
    if (!old) return route.continue();
    const json = old;
    old = null;
    stale++;
    await route.fulfill({ json });
  });
  await otherPhone(request, { favs: "nfl:6,nfl:34,ncaa:145,mlb:10" });
  await favTap(page, "Ole Miss", "Move up");
  await favTap(page, "Ole Miss", "Move up");
  await favTap(page, "Houston Texans", "Remove");
  await expect.poll(() => favsNow(request)).toBe("ncaa:145,nfl:6,mlb:10");
  expect(stale).toBeGreaterThanOrEqual(2);
  expect((await sets(request)).map((q) => q.favs)).toEqual([
    "nfl:6,nfl:34,ncaa:145,mlb:10", "nfl:6,ncaa:145,nfl:34,mlb:10", "ncaa:145,nfl:6,nfl:34,mlb:10", "ncaa:145,nfl:6,mlb:10",
  ]);
});

for (const reads of [1, 4])
  test(`quick favorite taps all land on a panel that applies a save ${reads} reads after answering it`, async ({ page, request }) => {
    await openTeams(page, request, { favs: THREE.favs.concat([{ l: "mlb", id: 10 }]) });
    // The page's date stands still, so a slow machine can't use up APPLY_MAX_MS.
    await page.clock.setFixedTime(Date.now());
    let save = null, left = 0;
    await page.route("**/gameday/set?favs*", async (route) => {
      const url = new URL(route.request().url());
      save = url.pathname + url.search;
      left = reads;
      await route.fulfill({ status: 200, body: "ok" });
    });
    await page.route("**/gameday/state*", async (route) => {
      if (save && left-- === 0) {
        await request.post(save);
        save = null;
      }
      await route.continue();
    });
    for (const team of ["Dallas Cowboys", "Houston Texans", "Ole Miss"]) await favTap(page, team, "Remove");
    await expect.poll(async () => (await sets(request)).map((q) => q.favs), { timeout: 25000 })
      .toEqual(["nfl:34,ncaa:145,mlb:10", "ncaa:145,mlb:10", "mlb:10"]);
    await expect.poll(() => favsNow(request)).toBe("mlb:10");
    await push(request);
    await expect(page.locator("#favCtls .ctl.fav")).toHaveCount(1);
  });

test("a save that is cut off is made again from the panel's list as it is by then", async ({ page, request }) => {
  await openTeams(page, request, THREE);
  let saves = 0;
  await page.route("**/gameday/set?favs*", async (route) => {
    if (++saves > 1) return route.continue();
    await otherPhone(request, { favs: "nfl:6,nfl:34,ncaa:145,mlb:10" });
    await route.abort("connectionreset");
  });
  await favTap(page, "Dallas Cowboys", "Remove");
  await expect.poll(() => saves).toBe(2);
  await expect.poll(() => favsNow(request)).toBe("nfl:34,ncaa:145,mlb:10");
  await expect(favRow(page, "New York Yankees")).toBeVisible();
  await expect(favRow(page, "Dallas Cowboys")).toHaveCount(0);
  // The next tap starts from there.
  await favTap(page, "Ole Miss", "Remove");
  await expect.poll(() => favsNow(request)).toBe("nfl:34,mlb:10");
});

test("a new playlist whose save landed without its answer isn't added twice", async ({ page, request }) => {
  await openTeams(page, request, { ...THREE, lists: [{ n: "Football", f: [0] }] });
  await open(page, "teams/playlists");
  let saves = 0, reads = 0;
  await page.route("**/gameday/settings", async (route) => {
    if (route.request().method() !== "POST") return route.continue();
    saves++;
    await route.fetch();
    reads = 0;
    await route.abort("connectionreset");
  });
  await page.route("**/gameday/state*", (route) => { reads++; return route.continue(); });
  await page.locator("#listAdd").click();
  await expect.poll(() => saves).toBe(1);
  await expect.poll(() => reads).toBeGreaterThanOrEqual(2);  // the second try's and the one after it
  expect(saves).toBe(1);
  expect(await listsNow(request)).toEqual(["Football=nfl:6", "Playlist 2="]);
  await expect(page.locator("#listCtls .plist")).toHaveCount(2);
});

// Only the page's date jumps, as on a phone that slept: no timer of its own ran.
test("a read whose answer a sleeping phone gets late is taken again", async ({ page, request }) => {
  await page.clock.install();
  await openTeams(page, request, THREE);
  let old = null;
  await page.route("**/gameday/state*", async (route) => {
    if (old) return route.continue();
    old = await deviceState(request);
    await otherPhone(request, { favs: "nfl:6,nfl:34,ncaa:145,mlb:10" });
    await page.clock.setSystemTime(Date.now() + 10 * 60 * 1000);
    await route.fulfill({ json: old });
  });
  await favTap(page, "Dallas Cowboys", "Remove");
  await expect.poll(() => favsNow(request)).toBe("nfl:34,ncaa:145,mlb:10");
});

// A phone that wakes shows its old list until its first read is back.
test("a favorite tapped while the page's own read is still on its way keeps the other phone's", async ({ page, request }) => {
  await openTeams(page, request, THREE);
  await otherPhone(request, { favs: "nfl:6,nfl:34,ncaa:145,mlb:10" });
  let release, asked = 0;
  const gate = new Promise((r) => { release = r; });
  await page.route("**/gameday/state*", async (route) => {
    if (++asked === 1) await gate;
    await route.continue();
  });
  await push(request);
  await expect.poll(() => asked).toBe(1);
  await favTap(page, "Dallas Cowboys", "Remove");
  await expect.poll(() => favsNow(request)).toBe("nfl:34,ncaa:145,mlb:10");
  release();
  await expect(page.locator("#favCtls .ctl.fav")).toHaveCount(3);
});

const NOT_READ = "Couldn't read the panel's list, so nothing was saved. Try again.";
test("a favorite or playlist tap whose read fails saves nothing, says so and goes back", async ({ page, request }) => {
  await openTeams(page, request, { ...THREE, lists: [{ n: "Football", f: [0] }] });
  let fail = true;
  await page.route("**/gameday/state*", (route) => (fail ? route.fulfill({ status: 500, body: "" }) : route.continue()));
  await favTap(page, "Dallas Cowboys", "Remove");
  await expect(page.locator("#toast")).toHaveText(NOT_READ);
  await expect(favRow(page, "Dallas Cowboys")).toBeVisible();
  await open(page, "teams/playlists");
  const chip = page.locator("#listCtls .pteams .chip", { hasText: "HOU" });
  await chip.click();
  await expect(chip).toHaveClass(/\bon\b/);
  await expect(chip).not.toHaveClass(/\bon\b/);
  expect(await sets(request)).toEqual([]);
  fail = false;
  await open(page, "teams/favorites");
  await favTap(page, "Dallas Cowboys", "Remove");
  await expect.poll(() => favsNow(request)).toBe("nfl:34,ncaa:145");
});

// A panel that has just started answers before it has its settings: no list to change.
test("a favorite tapped as the panel restarts doesn't become the whole list", async ({ page, request }) => {
  await openTeams(page, request, THREE);
  await page.locator("#favAdd").click();
  await page.route("**/gameday/state*", (route) => route.fulfill({ json: { health: {}, wifi: {}, ages: {} } }));
  await page.locator('#tiles [data-key="nfl:12"]').click();
  await expect(page.locator("#toast")).toHaveText(NOT_READ);
  expect(await sets(request)).toEqual([]);
  expect(await favsNow(request)).toBe("nfl:6,nfl:34,ncaa:145");
});

// The same answer on a page left open through the restart, with the Golf card
// on and its tours inside the Between games list. Once the panel answers whole
// again the page is whole too, with no reload.
test("a page left open while the panel restarts follows it again once it is back", async ({ page, request }) => {
  await reset(request, { town: "75019", wxon: true });
  await page.goto("/");
  await settingsIn(page);
  await open(page, "display/turns");
  const golf = page.locator('#cardList .xrow[data-card="golf"]');
  await expect(golf.locator("#golfChips .chip")).toHaveCount(3);
  await open(page, "display/weather");
  await expect(page.locator("#town")).toHaveValue("75019");
  await expect(page.locator("#wxpUnitChips .chip.on")).toHaveText("Auto");
  let starting = true;
  await page.route("**/gameday/state*", (route) => (starting ? route.fulfill({ json: { health: {}, wifi: {}, ages: {} } }) : route.continue()));
  await push(request);
  await expect(page.locator("#town")).toBeHidden();
  // What the panel came back with: another town and other degrees, saved from a phone before the restart.
  expect((await request.post("/gameday/set?town=Frisco&wxunit=2")).ok()).toBe(true);
  starting = false;
  // The page asks a panel that is starting again every second, so no push here.
  await expect(page.locator("#town")).toBeVisible();
  await expect(page.locator("#town")).toHaveValue("Frisco");
  await expect(page.locator("#wxpUnitChips .chip.on")).toHaveText("°C");
  // The Golf card's tours are still in its row.
  await open(page, "display/turns");
  await expect(golf.locator("#golfChips .chip")).toHaveText(["PGA Tour", "LPGA", "DP World Tour"]);
});

test("a playlist change keeps the one another phone just made", async ({ page, request }) => {
  const behind = await twoPhones(page);
  await openTeams(page, request, { ...THREE, lists: [{ n: "Football", f: [0] }, { n: "Rebels", f: [2] }] });
  await open(page, "teams/playlists");
  const box = (name) => page.locator("#listCtls .plist").filter({ has: page.getByRole("button", { name: "Remove " + name }) });
  // The other phone puts a playlist first and a team in Football; this one adds the Texans to it.
  await behind(
    () => otherPhone(request, { lists: [{ n: "Kids", t: ["nfl:34"] }, { n: "Football", t: ["nfl:6", "ncaa:145"] }, { n: "Rebels", t: ["ncaa:145"] }] }),
    () => box("Football").locator(".pteams .chip", { hasText: "HOU" }).click(),
  );
  await expect.poll(() => listsNow(request)).toEqual(["Kids=nfl:34", "Football=nfl:6,nfl:34,ncaa:145", "Rebels=ncaa:145"]);
  await expect(box("Kids")).toBeVisible();

  // The favorites moved on the other phone: the team goes in by name, not by its old place.
  await behind(
    () => otherPhone(request, { favs: "ncaa:145,nfl:34,nfl:6" }),
    () => box("Rebels").locator(".pteams .chip", { hasText: "DAL" }).click(),
  );
  await expect.poll(async () => (await listsNow(request))[2]).toBe("Rebels=ncaa:145,nfl:6");

  await behind(
    () => otherPhone(request, { lists: [{ n: "Football", t: ["nfl:6"] }, { n: "Kids", t: [] }, { n: "Rebels", t: [] }, { n: "New", t: [] }] }),
    () => box("Rebels").getByRole("button", { name: "Remove Rebels" }).click(),
  );
  await expect.poll(() => listsNow(request)).toEqual(["Football=nfl:6", "Kids=", "New="]);
  await expect(box("New")).toBeVisible();

  await behind(
    () => otherPhone(request, { lists: [{ n: "Football", t: ["nfl:6"] }, { n: "Kids", t: [] }, { n: "New", t: [] }, { n: "Playlist 4", t: ["nfl:34"] }] }),
    () => page.locator("#listAdd").click(),
  );
  await expect.poll(() => listsNow(request)).toEqual(["Football=nfl:6", "Kids=", "New=", "Playlist 4=nfl:34", "Playlist 5="]);

  // One that is gone isn't made again by a change to it.
  await behind(
    () => otherPhone(request, { lists: [{ n: "Football", t: ["nfl:6"] }, { n: "New", t: [] }] }),
    () => box("Kids").locator(".pteams .chip", { hasText: "HOU" }).click(),
  );
  await expect(page.locator("#toast")).toHaveText("The playlist Kids isn't on the panel anymore");
  expect(await listsNow(request)).toEqual(["Football=nfl:6", "New="]);
  await expect(box("Kids")).toHaveCount(0);
});

test("a playlist renamed while another phone moves it stays the one playing", async ({ page, request }) => {
  const behind = await twoPhones(page);
  await openTeams(page, request, { ...THREE, mode: 4, lists: [{ n: "Football", f: [0] }, { n: "Rebels", f: [2] }], list: 1 });
  await open(page, "teams/playlists");
  const name = page.locator("#listCtls .pname").nth(0);
  await behind(
    () => otherPhone(request, { lists: [{ n: "Rebels", t: ["ncaa:145"] }, { n: "Football", t: ["nfl:6", "nfl:34"] }] }),
    async () => {
      await name.fill("Sundays");
      await name.press("Enter");
    },
  );
  await expect.poll(() => listsNow(request)).toEqual(["Rebels=ncaa:145", "Sundays=nfl:6,nfl:34"]);
  expect((await deviceState(request)).list).toBe(2);
});

test("an effect playlist change keeps the one another phone just made", async ({ page, request }) => {
  const fx = (e, s = 128) => ({ e, p: "Default", s, i: 128, w: 15 });
  const behind = await twoPhones(page);
  await reset(request, { fxlists: [{ n: "Party", shuffle: false, fx: [fx("Matrix"), fx("Drift")] }] });
  await page.goto("/#display/effects");
  const party = page.locator("#fxCard .fxlist").filter({ has: page.getByRole("button", { name: "Delete Party" }) });
  await expect(party).toBeVisible();
  const now = async () => (await deviceState(request)).fxlists.map((l) => l.n + (l.shuffle ? "*" : "") + "=" + l.fx.map((e) => e.e + e.s).join(","));
  const EXPORT = (lists) => ({ fxlists: lists });
  // The other phone adds a playlist and slows Drift; this one turns Shuffle on.
  await behind(
    () => otherPhone(request, EXPORT([{ n: "Calm", fx: [fx("DNA")] }, { n: "Party", fx: [fx("Matrix"), fx("Drift", 40)] }])),
    () => party.getByRole("switch", { name: "Shuffle Party" }).click(),
  );
  await expect.poll(now).toEqual(["Calm=DNA128", "Party*=Matrix128,Drift40"]);
  // The other phone takes Matrix out; this one removes Drift, second on its page and first by now.
  await expect(party.getByLabel("Speed 2 in Party")).toHaveValue("40");
  await behind(
    () => otherPhone(request, EXPORT([{ n: "Calm", fx: [fx("DNA")] }, { n: "Party", shuffle: true, fx: [fx("Drift", 40), fx("DNA")] }])),
    () => party.getByRole("button", { name: "Remove effect 2 in Party" }).click(),
  );
  await expect.poll(now).toEqual(["Calm=DNA128", "Party*=DNA128"]);
});

test("the favorites list stops offering Add a favorite at the panel's limit", async ({ page, request }) => {
  const mlb = (n) => Array.from({ length: n }, (_, i) => ({ l: "mlb", id: i + 1 }));
  await reset(request, { favs: mlb(15) });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await expect(page.locator("#favCtls .ctl.fav")).toHaveCount(15);
  await expect(page.locator("#favAdd")).toBeVisible();

  await reset(request, { favs: mlb(16) });
  await page.reload();
  await expect(page.locator("#favCtls .ctl.fav")).toHaveCount(16);
  await expect(page.locator("#favAdd")).toBeHidden();
  // Past the four remote slots a row has no remote button.
  await expect(page.locator("#favCtls .ctl.fav").nth(4).locator("small")).toHaveText("MLB");
});

test("Live games chips post the leagues, and move an old live mode to mode 5", async ({ page, request }) => {
  await reset(request, { mode: 5, live: ["mlb", "nhl"], live_auto: false });
  await page.goto("/");
  await expect(page.locator("#livebar")).toBeVisible();
  await expect(page.locator("#modes button.on")).toHaveText(/^Live games/);
  await open(page, "teams/live");
  // On top, only the leagues that are on.
  await expect(page.locator("#liveChips .chip:visible")).toHaveText(["MLB", "NHL"]);
  await tapLive(page, "nba");
  await expectSet(request, { live: "mlb,nhl,nba" });
  await expect(chipsOn(page)).toHaveText(["MLB", "NBA", "NHL"]);
  // The re-read after the tap updates the chips in place, so focus stays put.
  await expect(page.locator('#liveMore [data-lg="nba"]')).toBeFocused();

  // The last league can't be switched off.
  await reset(request, { mode: 5, live: ["mlb"], live_auto: false });
  await page.reload();
  await tapLive(page, "mlb");
  await expect(page.locator("#toast")).toHaveText("Pick at least one league");
  expect(await sets(request)).toEqual([]);

  // Mode 2 (live college football, from before) reads as Live games with that league on.
  await reset(request, { mode: 2 });
  await page.reload();
  await tab(page, "board");
  await expect(page.locator("#modes button.on")).toHaveText(/^Live games/);
  await expect(chipsOn(page)).toHaveText(["College football"]);
  await tapLive(page, "nfl");
  await expectSet(request, { live: "ncaa,nfl", mode: "5" });
});

test("F1, Golf and UFC chips in Live games post livesp, apart from the leagues", async ({ page, request }) => {
  await reset(request, { mode: 5, live: ["mlb"], live_auto: false, livesp: "" });
  await page.goto("/");
  const f1 = page.locator('#liveMore [data-sp="f1"]');
  await expect(f1).not.toHaveClass(/\bon\b/);
  await tapLive(page, "f1");
  await expectSet(request, { livesp: "f1" });
  await expect(f1).toHaveClass(/\bon\b/);
  // The leagues are left as they are
  await expect(chipsOn(page)).toHaveText(["MLB", "F1"]);
  await tapLive(page, "ufc");
  await expectSet(request, { livesp: "f1,ufc" });
  await tapLive(page, "f1");
  await expectSet(request, { livesp: "ufc" });
  await expect(chipsOn(page)).toHaveText(["MLB", "UFC"]);
});

test("Games on screen posts how many, and a single 64x64 panel has no such row", async ({ page, request }) => {
  await reset(request, { games: 1, panels: 2 });
  await page.goto("/#display");
  const many = page.locator("#games");
  await open(page, "display/games");
  await expect(page.getByRole("radiogroup", { name: "How many games" })).toBeVisible();
  await expect(many).toHaveValue("1");
  await choose(many, { label: "Four games" });
  await expectSet(request, { games: "4" });
  await choose(many, { label: "Two games" });
  await expectSet(request, { games: "2" });
  const look = page.locator("#gamesLook");
  await expect(look).toHaveValue("0");
  await choose(look, { label: "Every field" });
  await expectSet(request, { gameslook: "2" });
  await open(page, "display/games");
  await expect(page.locator("#gamesLookHint")).toContainText("Three or four get a line each");
  await choose(many, { label: "One game" });
  await expect(look).toBeHidden();
  await reset(request, { games: 4, panels: 1 });
  await page.reload();
  await open(page, "display/celebrations");
  await expect(page.locator("#celebCard")).toBeVisible();
  await expect(page.locator("#gamesCard")).toBeHidden();
});

// Taps a league, or F1, Golf or UFC: its chip on top, or the one under More leagues.
const tapLive = async (page, key) => {
  await open(page, "teams/live");
  const it = `[data-lg="${key}"], [data-sp="${key}"]`;
  const top = page.locator("#liveChips").locator(it);
  if (await top.isVisible()) return top.click();
  const more = page.locator("#liveMore > .xrow > .xbtn");
  if ((await more.getAttribute("aria-expanded")) === "false") await more.click();
  await openSport(page.locator("#liveMore"), key);
  await page.locator("#liveMore").locator(it).click();
};
const chipsOn = (page) => page.locator("#liveChips .chip.on:not([hidden])");

test("Live games chips match the panel through taps, a slow re-read, mode switches and a reload", async ({ page, request }) => {
  // The steps from the reported bug: an old Live college panel, MLB on, college off,
  // Favorite teams and back. The re-read after each tap is still out when
  // the next tap comes.
  await reset(request, { mode: 2 });
  await page.goto("/");
  await expect(chipsOn(page)).toHaveText(["College football"]);
  await slowReads(page, 1000);
  await tapLive(page, "mlb");
  await expect(chipsOn(page)).toHaveText(["College football", "MLB"]);
  await sleep(600);
  await tapLive(page, "ncaa");
  await expect(chipsOn(page)).toHaveText(["MLB"]);
  await staysAs(chipsOn(page), ["MLB"], 2500);

  await tab(page, "board");
  await page.locator('#modes button[data-mode="4"]').click();
  await expect(page.locator("#favbar")).toBeVisible();
  await sleep(600);
  await page.locator('#modes button[data-mode="5"]').click();
  await expect(page.locator("#livebar")).toBeVisible();
  await staysAs(chipsOn(page), ["MLB"], 2500);

  expect(await sets(request)).toEqual([{ live: "ncaa,mlb", mode: "5" }, { live: "mlb" }, { mode: "4" }, { mode: "5" }]);
  const st = await deviceState(request);
  expect([st.mode, st.live]).toEqual([5, ["mlb"]]);
  await page.reload();
  await expect(chipsOn(page)).toHaveText(["MLB"]);
});

// The state document names the favorite on the board (shown) only in Favorite
// teams with no sport playlist playing, but lists the team's upcoming games
// in next in every mode: rows with no slot and no team (rebuild_state_).
const upcomingOnly = [{ id: "401772099", kick: 1893456000, oi: 21, oa: "PHI", on: "Philadelphia Eagles", home: true, neutral: false, tv: "FOX" }];

test("a Favorite teams tap from Live games with only upcoming games listed posts, and so does the next tap", async ({ page, request }) => {
  await reset(request, { mode: 5, fallback: true, shown: null, locked: null, next: upcomingOnly });
  await page.goto("/");
  await expect(page.locator("#livebar")).toBeVisible();
  await page.locator('#modes button[data-mode="4"]').click();
  await expectSet(request, { mode: "4" });
  await expect.poll(async () => (await deviceState(request)).mode).toBe(4);
  await expect(page.locator("#favbar")).toBeVisible();
  const was = (await deviceState(request)).down;
  await tab(page, "display");
  await open(page, "display/line");
  await page.locator('.pane:not([hidden]) .sw[data-set="down"]').click();
  await expectSet(request, { down: was ? "0" : "1" });
  await expect.poll(async () => (await deviceState(request)).down).toBe(!was);
});

test("Favorite teams playing a sport playlist with only upcoming games listed draws its bar and saves taps", async ({ page, request }) => {
  await reset(request, {
    mode: 4,
    favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}],
    lists: [{ n: "Sunday", f: [0], lg: ["nfl"] }],
    list: 1,
    shown: null,
    locked: null,
    next: upcomingOnly,
  });
  await page.goto("/");
  await expect(page.locator("#favName")).toHaveText("Playing your Sunday playlist: live NFL games, and its teams while they play");
  const was = (await deviceState(request)).down;
  await tab(page, "display");
  await open(page, "display/line");
  await page.locator('.pane:not([hidden]) .sw[data-set="down"]').click();
  await expectSet(request, { down: was ? "0" : "1" });
});

test("chip taps faster than the page re-reads each save the list on screen", async ({ page, request }) => {
  await reset(request, { mode: 5, live: ["mlb"], live_auto: false });
  await page.goto("/");
  await expect(chipsOn(page)).toHaveText(["MLB"]);
  await slowReads(page, 1000);
  await tapLive(page, "nba");
  await tapLive(page, "nhl");
  await tapLive(page, "mlb");
  await expect(chipsOn(page)).toHaveText(["NBA", "NHL"]);
  await expect.poll(() => sets(request)).toEqual([{ live: "mlb,nba" }, { live: "mlb,nba,nhl" }, { live: "nba,nhl" }]);
  await staysAs(chipsOn(page), ["NBA", "NHL"], 2500);
  expect((await deviceState(request)).live).toEqual(["nba", "nhl"]);
});

test("Live games bar says when the leagues are automatic, and goes back to automatic", async ({ page, request }) => {
  const lg = page.locator("#liveLg");
  const back = page.locator("#liveAuto");
  const AUTO = "Leagues follow your favorites. Tap one to choose by hand.";
  // Nothing picked: the leagues of the team and favorites (NFL and NCAAF in the mock), drawn as a suggestion.
  await reset(request, { mode: 5 });
  await page.goto("/");
  await expect(lg).toHaveText(AUTO);
  await expect(page.locator("#liveCard")).toHaveClass(/auto/);
  await expect(chipsOn(page)).toHaveText(["NFL", "College football"]);
  await expect(back).toBeHidden();

  // The first tap posts the whole list with the tap applied, and the bar
  // turns manual before the device answers.
  await slowReads(page, 1000);
  await tapLive(page, "mlb");
  await expect(lg).toBeHidden();
  await expect(page.locator("#livebar")).not.toHaveClass(/auto/);
  await expect(back).toBeVisible();
  await expectSet(request, { live: "nfl,ncaa,mlb" });
  await staysAs(lg, [""], 1500);
  expect((await deviceState(request)).live_auto).toBe(false);

  // Back to automatic posts an empty list and the device works the leagues out again.
  await back.click();
  await expectSet(request, { live: "" });
  await expect(lg).toHaveText(AUTO);
  await expect(back).toBeHidden();
  await staysAs(lg, [AUTO], 1500);
  await expect(chipsOn(page)).toHaveText(["NFL", "College football"]);
  const st = await deviceState(request);
  expect([st.live_auto, st.live]).toEqual([true, ["nfl", "ncaa"]]);
  expect(await sets(request)).toEqual([{ live: "nfl,ncaa,mlb" }, { live: "" }]);

  // An old football live mode has fixed leagues: no automatic wording, no link.
  await reset(request, { mode: 2 });
  await page.reload();
  await expect(lg).toBeHidden();
  await expect(back).toBeHidden();
});

test("Pick the best game switch posts and changes what the Live games bar says", async ({ page, request }) => {
  const name = page.locator("#liveName");
  const sw = page.locator('.sw[data-set="best"]');
  await reset(request, { mode: 5, live: ["mlb"], live_auto: false });
  await page.goto("/");
  // The switch is in the Teams tab's Live games card; the bar stays on the Home tab.
  await open(page, "teams/live");
  // Off to start, and the line under it says what it does.
  await expect(sw).toHaveAttribute("aria-checked", "false");
  const hint = sw.locator("xpath=..").locator("small");
  await expect(hint).toContainText("Shows the closest game with the least time left.");
  await expect(name).toHaveText("Showing a random live game. A new one every minute, or when it ends.");
  await sw.click();
  await expectSet(request, { best: "1" });
  await expect(sw).toHaveAttribute("aria-checked", "true");
  await expect(name).toHaveText("Showing the best game on. It moves only at a break in play.");
  expect((await deviceState(request)).best).toBe(true);
  await sw.click();
  await expectSet(request, { best: "0" });
  await expect(sw).toHaveAttribute("aria-checked", "false");
  await expect(name).toHaveText("Showing a random live game. A new one every minute, or when it ends.");
  await expect(page.locator("#liveLg")).toBeHidden();
  expect((await deviceState(request)).best).toBe(false);
  // Off, the line names Switch every.
  await reset(request, { mode: 5, live: ["mlb"], live_auto: false, rotate: 5, rotsec: 300 });
  await page.reload();
  await expect(name).toHaveText("Showing a random live game. A new one every 5 minutes, or when it ends.");
  await reset(request, { mode: 5, live: ["mlb"], live_auto: false, rotate: 1, rotsec: 15 });
  await page.reload();
  await expect(name).toHaveText("Showing a random live game. A new one every 15 seconds, or when it ends.");
});

test("Favorites take over switch posts, shows the two-favorites rule, and the bar names the favorite", async ({ page, request }) => {
  const name = page.locator("#liveName");
  const sw = page.locator('.sw[data-set="favtake"]');
  await reset(request, { mode: 5, live: ["nfl"], live_auto: false });
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "teams");
  await expect(sw).toHaveAttribute("aria-checked", "false");
  await open(page, "teams/live");
  await sw.click();
  await expectSet(request, { favtake: "1" });
  await expect(sw).toHaveAttribute("aria-checked", "true");
  // What two favorites at once do is on its own page, for both modes.
  await open(page, "teams/two");
  await choose(page.locator("#collide"), "1");
  await expectSet(request, { collide: "1" });
  expect((await deviceState(request)).collide).toBe(1);

  // A favorite's game has the board.
  await reset(request, { mode: 5, live: ["nfl"], live_auto: false, favtake: true,
    favlock: { l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" } });
  await page.reload();
  await expect(name).toHaveText("Dallas Cowboys are on, so the panel stays on the game until it ends");
  await expect(page.locator("#liveLg")).toBeHidden();
});

test("Live games bar says when nothing is live and the panel shows your first favorite or finals", async ({ page, request }) => {
  const name = page.locator("#liveName");
  await reset(request, { mode: 5, live: ["mlb"], live_auto: false, best: true });
  await page.goto("/");
  await expect(name).toHaveText("Showing the best game on. It moves only at a break in play.");

  await reset(request, { mode: 5, live: ["mlb"], live_auto: false, fallback: true });
  await page.reload();
  await expect(name).toHaveText("Nothing live right now. Showing your team until a game starts.");
  await expect(page.locator("#liveLg")).toBeHidden();

  await reset(request, { mode: 5, favs: [{}, {}, {}, {}], recap: true, game: { s: "POST", l: "mlb" } });
  await page.reload();
  await expect(name).toHaveText("Nothing live right now. Showing recent finals.");
  // No favorites and no leagues picked: the leagues a new panel reads, which can be fewer than the build has.
  await open(page, "teams/live");
  await expect(page.locator("#liveLg")).toHaveText(await noTeamText(request));
  await expect(page.locator("#liveChips")).toBeHidden();
  const read = (await deviceState(request)).live;
  await expect(page.locator("#liveMore .chip.on")).toHaveCount(read.length);
  expect((await page.locator("#liveMore .chip.on").evaluateAll((cs) => cs.map((c) => c.dataset.lg))).sort()).toEqual([...read].sort());
  // The first tap there picks that one league, not the other eleven.
  await tapLive(page, "nba");
  await expectSet(request, { live: "nba" });
  await expect(chipsOn(page)).toHaveText(["NBA"]);
});

test("a slow settings post isn't overtaken by the next tap's", async ({ page, request }) => {
  await reset(request, { mode: 5, live: ["mlb"], live_auto: false });
  await page.goto("/");
  await expect(chipsOn(page)).toHaveText(["MLB"]);
  await slowFirstPost(page, 800);
  await tapLive(page, "nba");
  await tapLive(page, "nhl");
  await expect.poll(() => sets(request)).toEqual([{ live: "mlb,nba" }, { live: "mlb,nba,nhl" }]);
  expect((await deviceState(request)).live).toEqual(["mlb", "nba", "nhl"]);
  await expect(chipsOn(page)).toHaveText(["MLB", "NBA", "NHL"]);
});

test("switching modes away and back before the page re-reads saves the last mode", async ({ page, request }) => {
  await reset(request, { mode: 5, live: ["mlb"], live_auto: false });
  await page.goto("/");
  await expect(page.locator("#livebar")).toBeVisible();
  await slowReads(page, 1000);
  // Straight through: each tap's bar shows at once, before any re-read.
  await page.locator('#modes button[data-mode="4"]').click();
  expect(await page.locator("#favbar").isVisible()).toBe(true);
  await page.locator('#modes button[data-mode="5"]').click();
  expect(await page.locator("#livebar").isVisible()).toBe(true);
  await page.locator('#modes button[data-mode="4"]').click();
  expect(await page.locator("#favbar").isVisible()).toBe(true);
  await page.locator('#modes button[data-mode="5"]').click();
  expect(await page.locator("#livebar").isVisible()).toBe(true);
  await expect.poll(() => sets(request)).toEqual([{ mode: "4" }, { mode: "5" }, { mode: "4" }, { mode: "5" }]);
  await staysAs(page.locator("#modes button.on"), ["Live gamesGames on right now, in leagues you pick"], 2500);
  await expect(chipsOn(page)).toHaveText(["MLB"]);
  expect((await deviceState(request)).mode).toBe(5);
});

test("a chip tap the panel never got goes back to what the panel has", async ({ page, request }) => {
  await reset(request, { mode: 2 }, ["set"]);
  await page.goto("/");
  await expect(chipsOn(page)).toHaveText(["College football"]);
  await tapLive(page, "mlb");
  await expect(page.locator("#toast")).toHaveText("Device did not respond (HTTP 500). Try again.");
  await expect(chipsOn(page)).toHaveText(["College football"]);
  await expect(page.locator("#modes button.on")).toHaveText(/^Live games/);
  expect((await deviceState(request)).mode).toBe(2);
});

test("install updates automatically: off by default, posts 0 and 1, hidden when the firmware has no such setting", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  const sw = page.locator('.sw[data-set="autoupd"]');
  await open(page, "device/updates");
  await expect(page.locator("#autoupdRow")).toBeVisible();
  await expect(sw).not.toHaveClass(/\bon\b/);
  await sw.click();
  await expectSet(request, { autoupd: "1" });
  await expect(sw).toHaveClass(/\bon\b/);
  await sw.click();
  await expectSet(request, { autoupd: "0" });

  await reset(request, { autoupd: null });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#autoupdRow"));
});

test("between games: a row per card that is on, in the panel's order, the rest behind Add a card, each posting cards=", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/turns");
  await expect(page.locator("#cdCard")).toBeVisible();
  await expect(page.locator("#cardsOld")).toBeHidden();
  const want = (await deviceState(request)).cards;
  // Every card on to start but news and weather (on once a town is set) and the Game Day card.
  expect(want.filter((c) => !c.on).map((c) => c.id)).toEqual(["news", "weather", "gamedaycard"]);
  // The cards you make are switched on their own cards below the list, so it only names them.
  const own = ["custom", "message", "picture"];
  const shown = want.filter((c) => c.on && !own.includes(c.id));
  const rows = page.locator("#cardList .xrow");
  await expect(rows).toHaveCount(shown.length);
  await expect(rows.locator(".xname > span")).toHaveText(shown.map((c) => c.name));
  await expect(page.locator("#cardList .also")).toContainText("Also taking turns: the countdown to a day, your message, your pictures");
  const row = (id) => page.locator(`#cardList .xrow[data-card="${id}"]`);

  // A row opens to say what its card shows.
  await expect(row("clock").locator(".xbody")).toBeHidden();
  await row("clock").locator(".xbtn").click();
  await expect(row("clock").locator(".xbody")).toBeVisible();
  await expect(row("clock").locator(".xbtn")).toHaveAttribute("aria-expanded", "true");

  await row("clock").locator(".lrm").click();
  await expectSet(request, { cards: "clock:0" });
  await expect(row("clock")).toHaveCount(0);
  await expect.poll(async () => (await deviceState(request)).cards.find((c) => c.id === "clock").on).toBe(false);

  // The cards that are off wait in the sheet, a row each with its Add button.
  const sheet = page.locator(".lsheet");
  await expect(page.locator("#cardAdd")).toHaveText("Add a card (4 more)");
  await page.locator("#cardAdd").click();
  await expect(sheet).toBeVisible();
  await expect(sheet.locator(".laddrow .ln")).toHaveText(["Clock", "News headlines", "Weather", "Game Day card"]);
  await sheet.getByRole("button", { name: "Add News headlines" }).click();
  await expectSet(request, { cards: "news:1" });
  await expect.poll(async () => (await deviceState(request)).news).toBe(true);
  await expect(sheet.locator(".laddrow .ln")).toHaveText(["Clock", "Weather", "Game Day card"]);
  await sheet.getByRole("button", { name: "Done" }).click();
  await expect(sheet).toBeHidden();
  await expect(row("news")).toHaveCount(1);

  // The countdown's row is the countdown switch.
  await row("countdown").locator(".lrm").click();
  await expectSet(request, { cards: "countdown:0" });
  await expect.poll(async () => (await deviceState(request)).countdown).toBe(false);
  await expect(row("countdown")).toHaveCount(0);
  await page.locator("#cardAdd").click();
  await sheet.getByRole("button", { name: "Add Clock" }).click();
  await expectSet(request, { cards: "clock:1" });
  await expect(row("clock")).toHaveCount(1);
});

test("between games: a card with nothing to show says what it needs, and its switch still works", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  const row = (id) => page.locator(`#cardList .xrow[data-card="${id}"]`);
  const own = (id) => page.locator(`#pane-display .cardsw[data-card="${id}"]`);
  await open(page, "display/turns");
  await expect(row("next")).toBeVisible();
  await expect(row("next")).not.toHaveClass(/\bwaiting\b/);
  await expect(row("next").locator(".card-hint")).toBeHidden();

  // The cards you make are switched where they are made, below the list.
  await open(page, "display/turns");
  await page.locator("#cardList .also").getByRole("button", { name: "the countdown to a day" }).click();
  await expect(page.locator("#cdOwnCard")).toBeInViewport();
  // No day picked, no message and no picture yet.
  await expect(own("custom").locator(".card-hint")).toHaveText("Pick its day first");
  await expect(own("message").locator(".card-hint")).toHaveText("Add text or a list first");
  await expect(own("picture").locator(".card-hint")).toHaveText("Add a picture first");
  await expect(own("message").locator(".sw")).toHaveAttribute("aria-checked", "true");
  await open(page, "display/message");
  await own("message").locator(".sw").click();
  await expectSet(request, { cards: "message:0" });
  await expect(own("message").locator(".sw")).toHaveAttribute("aria-checked", "false");

  await open(page, "display/countdown");
  await page.locator("#cddate").fill("2026-12-25");
  await page.locator("#cddate").dispatchEvent("change");
  await expectSet(request, { cddate: "2026-12-25" });
  await expect(own("custom").locator(".card-hint")).toBeHidden();

  // Top 25 waits for a college team.
  await reset(request, { favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}] });
  await page.goto("/");
  await tab(page, "display");
  await expect(row("top25")).toHaveClass(/\bwaiting\b/);
  await expect(row("top25").locator(".card-hint")).toContainText("college");
});

test("between games: the custom countdown posts its name and day", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  await expect(page.locator("#cdClear")).toBeHidden();
  await open(page, "display/countdown");
  await page.locator("#cdname").fill("Christmas");
  await page.locator("#cdname").press("Tab");
  await expectSet(request, { cdname: "Christmas" });
  await page.locator("#cddate").fill("2026-12-25");
  await page.locator("#cddate").dispatchEvent("change");
  await expectSet(request, { cddate: "2026-12-25" });
  await expect.poll(async () => (await deviceState(request)).cdname).toBe("Christmas");
  await expect(page.locator("#cdClear")).toBeVisible();
  await page.locator("#cdClear").click();
  await expectSet(request, { cdname: "", cddate: "none" });
  await expect.poll(async () => (await deviceState(request)).cddate).toBe("");
  await expect(page.locator("#cdname")).toHaveValue("");
  await expect(page.locator("#cdClear")).toBeHidden();
});

test("between games: a countdown name of emoji alone is refused, and emoji beside words are left out", async ({ page, request }) => {
  await reset(request, { cdname: "Christmas", cddate: "2026-12-25" });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/countdown");
  const name = page.locator("#cdname");
  await expect(name).toHaveValue("Christmas");
  await name.fill("🎄");
  await name.press("Tab");
  await expect(page.locator("#toast")).toHaveText(NO_EMOJI);
  await expect(name).toHaveValue("Christmas");
  expect(await sets(request)).toEqual([]);
  // 20 letters, the most the panel keeps.
  await name.fill("🎄🎄 Christmas at Grandma's 🎄");
  await name.press("Tab");
  await expectSet(request, { cdname: "Christmas at Grandma" });
  await expect(name).toHaveValue("Christmas at Grandma");
  await expect.poll(async () => (await deviceState(request)).cdname).toBe("Christmas at Grandma");
});

test("between games: firmware from before the list has a switch per card, each posting its own key", async ({ page, request }) => {
  await reset(request, { cards: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/turns");
  await expect(page.locator("#cardsOld")).toBeVisible();
  await expect(page.locator("#cardList .xrow")).toHaveCount(0);
  await expect(page.locator("#cardAdd")).toHaveCount(0);
  await open(page, "display/weather");
  await expect(page.locator("#wxOnRow")).toBeVisible();
  for (const [key, on] of [["countdown", true], ["gameleaders", true], ["top25", true], ["news", false], ["wxon", false]]) {
    const sw = page.locator(`.sw[data-set="${key}"]`);
    if (on) await expect(sw).toHaveClass(/\bon\b/);
    else await expect(sw).not.toHaveClass(/\bon\b/);
    await open(page, key === "wxon" ? "display/weather" : "display/turns");
    await sw.click();
    await expectSet(request, { [key]: on ? "0" : "1" });
    await expect.poll(async () => (await deviceState(request))[key]).toBe(!on);
  }
  // Nor the switches on the cards you make.
  await expect(page.locator(".cardsw:not([hidden])")).toHaveCount(0);

  // And firmware from before each card leaves its row out.
  await reset(request, { cards: null, gameleaders: null, top25: null, news: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await open(page, "display/turns");
  await expect(page.locator("#cdCard")).toBeVisible();
  await left(page.locator("#glRow"));
  await left(page.locator("#top25Row"));
  await left(page.locator("#newsRow"));
  // Before the countdown card there was no Between games card at all.
  await reset(request, { cards: null, countdown: null, cdname: null, cddate: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#cdCard"));
});

test("between games: weather is added from the sheet, a town is looked up, and the page says what was read", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  const row = page.locator('#cardList .xrow[data-card="weather"]');
  // Off to start: the town box waits out of sight until the card is added.
  await expect(row).toHaveCount(0);
  await expect(page.locator("#town")).toBeHidden();
  await open(page, "display/turns");
  await page.locator("#cardAdd").click();
  await page.locator(".lsheet").getByRole("button", { name: "Add Weather" }).click();
  await expectSet(request, { cards: "weather:1" });
  await page.locator(".lsheet").getByRole("button", { name: "Done" }).click();
  // On with no town yet: greyed with what it needs, and its row says where the town is set.
  await expect(row).toHaveClass(/\bwaiting\b/);
  await expect(row.locator(".card-hint")).toHaveText("Set your town first");
  await open(page, "display/weather");
  // The block's own switch is for firmware without the list.
  await expect(page.locator("#wxOnRow")).toBeHidden();
  await expect(page.locator("#wxPlace")).toBeHidden();
  await open(page, "display/weather");
  await page.locator("#town").fill("75019");
  await page.locator("#townGo").click();
  await expectSet(request, { town: "75019" });
  await expect(page.locator("#wxPlace")).toHaveText("Found: Coppell, Texas");
  await expect(page.locator("#wxRead")).toHaveText("Read a minute ago: 71°F, cloudy, high 81, low 61. Forecast from the National Weather Service.");
  await open(page, "display/turns");
  await expect(row).not.toHaveClass(/\bwaiting\b/);
});

// The weather card on with a town found, as the test above leaves it, and its
// box open: each part below in its own test, so a busy machine's slow steps
// don't add up past one test's time limit.
const weatherOn = async (page, request) => {
  await reset(request);
  await request.post("/gameday/set?cards=weather:1&town=75019");
  await page.goto("/");
  await tab(page, "display");
  const row = page.locator('#cardList .xrow[data-card="weather"]');
  await open(page, "display/weather");
  await expect(page.locator("#wxPlace")).toHaveText("Found: Coppell, Texas");
  return row;
};

test("between games: weather's degrees, bottom line and look post their numbers", async ({ page, request }) => {
  await weatherOn(page, request);
  // Degrees: Auto says which it is showing; Celsius turns the forecast over.
  const pick = (id, name) => page.locator(id).getByRole("button", { name, exact: true }).click();
  await open(page, "display/weather");
  await expect(page.locator("#wxpUnitChips .chip").first()).toHaveText("Auto");
  await expect(page.locator("#wxpUnitChips .chip.on")).toHaveText("Auto");
  await pick("#wxpUnitChips", "°C");
  await expectSet(request, { wxunit: "2" });
  await expect(page.locator("#wxRead")).toHaveText("Read a minute ago: 22°C, cloudy, high 27, low 16. Forecast from the National Weather Service.");
  await pick("#wxpUnitChips", "°F");
  await expectSet(request, { wxunit: "1" });
  // Bottom line: takes turns to start, or stays on one of the five facts.
  await expect(page.locator("#wxpLineChips .chip.on")).toHaveText("Takes turns");
  await expect(page.locator("#wxpLineChips .chip")).toHaveText(["Takes turns", "High and low", "Rain and wind", "Next hours", "Humidity", "Sunset"]);
  await pick("#wxpLineChips", "Humidity");
  await expectSet(request, { wxline: "4" });
  await expect.poll(async () => (await deviceState(request)).wxline).toBe(4);
  // Weather look: the sky, the big picture, the day ahead, the posters, or the four in turns.
  const looks = page.locator("#wxpLookChips .looktile");
  await expect(looks).toHaveText(["Sky", "Big picture", "Day ahead", "Posters", "Take turns"]);
  for (const [at, wxlook] of [[1, 2], [2, 3], [3, 4], [4, 0], [0, 1]]) {
    await looks.nth(at).click();
    await expectSet(request, { wxlook: String(wxlook) });
    await expect.poll(async () => (await deviceState(request)).wxlook).toBe(wxlook);
  }
});

test("between games: weather with a town nobody knows waits, and its row can be removed", async ({ page, request }) => {
  const row = await weatherOn(page, request);
  // A town Open-Meteo doesn't know; Enter posts it too.
  await open(page, "display/weather");
  await page.locator("#town").fill("Nowhere");
  await page.locator("#town").press("Enter");
  await expectSet(request, { town: "Nowhere" });
  await expect(page.locator("#wxPlace")).toContainText('No place found for "Nowhere"');
  await expect(page.locator("#wxRead")).toBeHidden();
  await open(page, "display/turns");
  await expect(row).toHaveClass(/\bwaiting\b/);

  // Removed: the row goes.
  await row.locator(".lrm").click();
  await expectSet(request, { cards: "weather:0" });
  await expect(row).toHaveCount(0);
  await expect.poll(async () => (await deviceState(request)).wxon).toBe(false);
});

// One page load per test from here: on a busy machine a load can take
// several seconds, and a test that loads the page again and again runs out
// of time.
for (const [what, wx, words] of [
  ["a read that failed waits to try again", { read: 0, wait_s: 240 }, "Couldn't reach Open-Meteo, tries again in 4 minutes."],
  ["a read held for a live game waits for it to end", { read: -1, held: true }, "Not read yet: waiting for the game to end."],
  ["Open-Meteo filled in", { read: 200, read_s: 60, unit: "F", temp: 71, hi: 81, lo: 61, code: 3, cond: "Cloudy", night: false, src: "open-meteo", nws: 0 },
    "Read a minute ago: 71°F, cloudy, high 81, low 61. Forecast from Open-Meteo, since the National Weather Service didn't answer."],
  ["a town outside the US has Open-Meteo's days", { read: 200, read_s: 60, unit: "F", temp: 71, hi: 81, lo: 61, code: 3, cond: "Cloudy", night: false, src: "open-meteo" }, "Read a minute ago: 71°F, cloudy, high 81, low 61. Forecast from Open-Meteo."],
  ["nothing about the source on firmware that doesn't send it", { read: 200, read_s: 60, unit: "F", temp: 71, hi: 81, lo: 61, code: 3, cond: "Cloudy", night: false }, "Read a minute ago: 71°F, cloudy, high 81, low 61."],
]) {
  test("between games: weather says " + what, async ({ page, request }) => {
    await reset(request, { town: "75019", wxon: true, wx: Object.assign({ place: "Coppell, Texas", lat: 32.95, lon: -97.02, lookup: 200 }, wx) });
    await page.goto("/");
    await tab(page, "display");
    await open(page, "display/turns");
    await page.locator('#cardList .xrow[data-card="weather"] .xbtn').click();
    await expect(page.locator("#wxRead")).toHaveText(words);
  });
}

// The panel's cached document keeps the wait it had when it was built; the
// live ages win, so the countdown moves between rebuilds.
test("between games: weather's countdown comes from the live ages", async ({ page, request }) => {
  await reset(request, {
    town: "75019", wxon: true,
    wx: { place: "Coppell, Texas", lat: 32.95, lon: -97.02, lookup: 200, read: 0, wait_s: 540 },
    ages: { wx_read_s: -1, wx_wait_s: 240, fl_read_s: -1, fl_wait_s: 0 },
  });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/turns");
  await page.locator('#cardList .xrow[data-card="weather"] .xbtn').click();
  await open(page, "display/weather");
  await expect(page.locator("#wxRead")).toHaveText("Couldn't reach Open-Meteo, tries again in 4 minutes.");
});

test("between games: firmware from before the weather card leaves the block out", async ({ page, request }) => {
  await reset(request, { town: null, wxon: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await open(page, "display/turns");
  await expect(page.locator("#cdCard")).toBeVisible();
  await expect(page.locator("#wxBox")).toBeHidden();
});

test("weather: Pirate Weather with a key, which is never shown", async ({ page, request }) => {
  await reset(request, { town: "75019", wxon: true });
  await page.goto("/");
  await open(page, "display/weather");
  const picked = page.locator("#wxSrcChips .chip.on");
  const pick = (name) => page.locator("#wxSrcChips").getByRole("button", { name, exact: true }).click();
  await expect(picked).toHaveText("The usual sources");
  await expect(page.locator("#wxKeyBox")).toBeHidden();
  await pick("Pirate Weather");
  await expectSet(request, { wxsrc: "1" });
  await expect(picked).toHaveText("Pirate Weather");
  await expect(page.locator("#wxOwn")).toHaveText("Until you save a key, the weather is from the usual sources.");
  await expect(page.locator("#wxGoes")).toContainText("Your town goes to Open-Meteo for the forecast");
  const key = page.locator("#wxKey");
  await expect(key).toHaveAttribute("type", "password");
  await key.fill("two words");
  await page.locator("#wxKeySave").click();
  await expect(page.locator("#toast")).toHaveText("The key can't have spaces.");
  await key.fill("ab12-secret-key");
  await page.locator("#wxKeySave").click();
  await expectSet(request, { wxsrc: "1", wxkey: "ab12-secret-key" });
  await expect(key).toHaveValue("");
  await expect(page.locator("#wxKeySet")).toBeVisible();
  await expect(page.locator("#wxKeyNew")).toBeHidden();
  await expect(page.locator("#wxOwn")).toBeHidden();
  await expect(page.locator("#wxGoes")).toContainText("your key go to Pirate Weather");
  expect(JSON.stringify(await deviceState(request))).not.toContain("ab12-secret-key");
  await page.reload();
  await open(page, "display/weather");
  await expect(page.locator("#wxKeySet")).toBeVisible();
  expect(await page.content()).not.toContain("ab12-secret-key");

  await page.locator("#wxKeyClear").click();
  await expectSet(request, { wxsrc: "1", wxkey: "" });
  await expect(page.locator("#wxKeyNew")).toBeVisible();
  await expect(page.locator("#wxGoes")).toContainText("Your town goes to Open-Meteo for the forecast");
  await pick("The usual sources");
  await expectSet(request, { wxsrc: "0" });
  await expect(page.locator("#wxKeyBox")).toBeHidden();
});

// The box is one for both sources: a key typed for one isn't saved as the other's.
test("weather: a key half typed goes when another page changes the source", async ({ page, request }) => {
  await reset(request, { town: "75019", wxon: true, wxsrc: 1 });
  await page.goto("/");
  await open(page, "display/weather");
  const key = page.locator("#wxKey");
  await key.fill("pirate-half-typed");
  await request.post("/gameday/set?town=75028");
  await request.post("/_push?name=" + encodeURIComponent("Game Status"));
  await expect(page.locator("#town")).toHaveValue("75028");
  await expect(key).toHaveValue("pirate-half-typed");  // any other change leaves it
  await page.locator("#wxSrcChips").getByRole("button", { name: "Pirate Weather", exact: true }).click();
  await expect(key).toHaveValue("pirate-half-typed");  // and so does a tap on the source it's for
  await request.post("/gameday/set?wxsrc=2");
  await request.post("/_push?name=" + encodeURIComponent("Game Status"));
  await expect(page.locator('label[for="wxKey"]')).toContainText("Tomorrow.io key");
  await expect(key).toHaveValue("");
  await page.locator("#wxKeySave").click();
  expect((await deviceState(request)).wxkey_set).toBe(false);
});

// Each says whose forecast is up only when that is so.
const WX_PLACE = { place: "Coppell, Texas", lat: 32.95, lon: -97.02, lookup: 200, unit: "F" };
const WX_READ = { ...WX_PLACE, read: 200, read_s: 60, temp: 71, hi: 81, lo: 61, code: 3, cond: "Cloudy", night: false, src: "nws", nws: 200, days: [] };
const WX_USUAL = " The weather is from the usual sources until it works. The panel keeps trying.";
const WX_LAST = " The panel shows its last forecast until a source answers. The panel keeps trying.";
const WX_NONE = " There's no forecast until a source answers. The panel keeps trying.";
for (const [what, wx, words, from] of [
  ["it refused the key", { ...WX_READ, own: 401 }, "Pirate Weather didn't take the key." + WX_USUAL, "National Weather Service"],
  ["the key is used up", { ...WX_READ, own: 429 }, "This key's free calls are used up for now." + WX_USUAL, "National Weather Service"],
  ["it didn't answer", { ...WX_READ, own: 0 }, "Pirate Weather didn't answer." + WX_USUAL, "National Weather Service"],
  ["it had an error of its own", { ...WX_READ, own: 500 }, "Pirate Weather didn't answer." + WX_USUAL, "National Weather Service"],
  ["nothing answers and its last forecast is still up", { ...WX_READ, src: "pirate", own: 0, read: 0 }, "Pirate Weather didn't answer." + WX_LAST, "Pirate Weather"],
  ["nothing answers and there is no forecast yet", { ...WX_PLACE, read: 0, own: 401 }, "Pirate Weather didn't take the key." + WX_NONE, ""],
  ["nothing answers and the last forecast is too old to show",
    { ...WX_READ, read: 0, read_s: 12000, own: 0, trouble: { s: "weather", head: "Waiting on the forecast", text: "" } }, "Pirate Weather didn't answer." + WX_NONE, ""],
  ["it works", { ...WX_READ, src: "pirate", own: 200 }, "", "Pirate Weather"],
]) {
  test("weather: with Pirate Weather picked, the page says " + what, async ({ page, request }) => {
    await reset(request, { town: "75019", wxon: true, wxsrc: 1, wxkey: "k", wx });
    await page.goto("/");
    await open(page, "display/weather");
    if (from) await expect(page.locator("#wxRead")).toContainText("Forecast from " + (from === "Pirate Weather" ? "" : "the ") + from + ".");
    await expect(page.locator("#wxKeySet")).toBeVisible();
    await expect(page.locator("#wxOwn")).toHaveText(words);
    if (!words) await expect(page.locator("#wxOwn")).toBeHidden();
  });
}

test("weather: Tomorrow.io keeps its own key and is credited with a link wherever its weather shows", async ({ page, request }) => {
  const wx = { place: "Coppell, Texas", lat: 32.95, lon: -97.02, lookup: 200, read: 200, read_s: 60, unit: "F",
    temp: 71, hi: 81, lo: 61, code: 3, cond: "Cloudy", night: false, src: "tomorrow", own: 200, days: [] };
  await reset(request, { town: "75019", wxon: true, wxsrc: 1, wxkey: "k", wx });
  await page.goto("/");
  await open(page, "display/weather");
  // A key typed for one source and not saved doesn't stay for the other
  await page.locator("#wxKeyClear").click();
  await page.locator("#wxKey").fill("pirate-half-typed");
  await page.locator("#wxSrcChips").getByRole("button", { name: "Tomorrow.io", exact: true }).click();
  await expectSet(request, { wxsrc: "2" });
  await expect(page.locator("#wxKey")).toHaveValue("");
  // The other source's key isn't this one's
  await expect(page.locator("#wxKeyNew")).toBeVisible();
  await expect(page.locator('label[for="wxKey"]')).toContainText("Tomorrow.io key");
  await expect(page.locator("#wxKeyGet")).toHaveAttribute("href", /^https:\/\/www\.tomorrow\.io\//);
  await expect(page.locator("#wxKeySlow")).toBeHidden();
  await page.locator("#wxKey").fill("tio-secret");
  await page.locator("#wxKeySave").click();
  await expectSet(request, { wxsrc: "2", wxkey: "tio-secret" });
  await expect(page.locator("#wxGoes")).toContainText("your key go to Tomorrow.io");
  const credit = page.locator("#wxRead a");
  await expect(credit).toHaveText("Powered by Tomorrow.io");
  await expect(credit).toHaveAttribute("href", "https://www.tomorrow.io/");
  // The strip under the board, with the Weather page up
  await request.post("/select/Select%20Page/set?option=Weather");
  await tab(page, "board");
  await expect(page.locator("#pageStatus a")).toHaveText("Powered by Tomorrow.io");
  // Not on another source's weather
  await reset(request, { town: "75019", wxon: true, wxsrc: 2, wxkey: "k", wx: { ...wx, src: "nws", own: 429 } });
  await page.goto("/");
  await open(page, "display/weather");
  await expect(page.locator("#wxOwn")).toContainText("This key's free calls are used up for now.");
  await expect(page.locator("#wxRead a")).toHaveCount(0);
});

test("between games: firmware from before the degrees, bottom line and look settings leaves their rows out", async ({ page, request }) => {
  await reset(request, { town: "75019", wxon: true, wxunit: null, wxline: null, wxlook: null, wxsrc: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/weather");
  await expect(page.locator("#town")).toBeVisible();
  await expect(page.locator("#wxpSet")).toBeHidden();
  await expect(page.locator("#wxSrcCard")).toBeHidden();
});

test("pictures: adds a PNG and a GIF as they are, fits a big still, refuses a wide GIF, deletes", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/pictures");
  await expect(page.locator("#picCard")).toBeVisible();
  const pic = (name, mimeType) => ({ name, mimeType,
    buffer: fs.readFileSync(require("path").join(__dirname, "../fixtures/pictures", name)) });
  const uploads = async () => (await (await request.get("/_log")).json())
    .filter((p) => p.path === "/gameday/picture" && !p.q.delete);

  // A PNG that fits the panel goes byte for byte.
  await page.setInputFiles("#picFile", pic("blue.png", "image/png"));
  await expect(page.locator("#picNote")).toHaveText("Added. It's up next between games.");
  await expect(page.locator("#picList .pic")).toHaveCount(1);
  await expect(page.locator("#picList .pic label").first()).toHaveText("PNG64 by 32, 1 KB");
  await expect(page.locator("#picList img").first()).toHaveAttribute("src", /^\/gameday\/picture\?slot=1&id=/);
  expect((await uploads())[0]).toMatchObject({ bytes: 121, type: "image/png" });

  // So does a GIF.
  await page.setInputFiles("#picFile", pic("box_d2.gif", "image/gif"));
  await expect(page.locator("#picList .pic")).toHaveCount(2);
  await expect(page.locator("#picList .pic label").nth(1)).toHaveText(/^GIF, 4 frames128 by 64/);

  // A still too tall for the panel is redrawn to fit, as a PNG.
  await page.setInputFiles("#picFile", pic("tall.png", "image/png"));
  await expect(page.locator("#picList .pic")).toHaveCount(3);
  const st = await deviceState(request);
  expect(st.pics[2]).toMatchObject({ s: 3, k: "png", w: 63, h: 64 });

  // A GIF too wide never leaves the browser.
  await page.setInputFiles("#picFile", pic("wide.gif", "image/gif"));
  await expect(page.locator("#picNote")).toHaveText("That GIF is 129 by 64 pixels. A GIF can be up to 128 by 64; resize it first.");
  expect(await uploads()).toHaveLength(3);

  // Delete the first.
  page.once("dialog", (d) => d.accept());
  await page.locator("#picList .pic").first().locator("button").click();
  await expect(page.locator("#picList .pic")).toHaveCount(2);
  expect((await deviceState(request)).pics.map((p) => p.s)).toEqual([2, 3]);

  // Firmware from before the picture card leaves the card out.
  await reset(request, { pics: null, picroom: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#picCard"));
});

// message.h msg_turn: every 0 never hides the card between games, so the
// picture card never gets a turn. Every other Show it does.
const PIC_NEXT = "Added. It's up next between games.";
const PIC_HELD = "Added, but your message holds the board between games, so the picture won't come up. Under Message between games, change Show it from Whenever no game is on to a time, like Every 2 minutes, to give pictures a turn.";
const PIC_OFF = "Added. Turn on Show between games to give it a turn.";

const LIST = "http://192.168.1.5/names.txt";
for (const [what, state, note] of [
  ["a message on Every minute", { msg: "Wings $5", msgevery: 1 }, PIC_NEXT],
  ["a message on Whenever no game is on", { msg: "Wings $5", msgevery: 0 }, PIC_HELD],
  ["no message on Whenever no game is on", { msg: "", msgevery: 0 }, PIC_NEXT],
  ["the message card off on Whenever no game is on", { msg: "Wings $5", msgevery: 0, off: "message" }, PIC_NEXT],
  ["pictures off", { msg: "Wings $5", msgevery: 1, off: "picture" }, PIC_OFF],
  ["a list that was read", { msgurl: LIST, msgevery: 0, msgread: { status: 200, entries: 412 } }, PIC_HELD],
  ["a list on its first page", { msgurl: LIST, msgevery: 0, msgread: { status: 200 } }, PIC_HELD],
  ["a list read before whose last read failed", { msgurl: LIST, msgevery: 0, msgread: { status: 0, entries: 412 } }, PIC_HELD],
  ["a list not read yet", { msgurl: LIST, msgevery: 0 }, PIC_HELD],
  ["a list that can't be reached, with old text behind it", { msg: "Wings $5", msgurl: LIST, msgevery: 0, msgread: { status: 0 } }, PIC_NEXT],
  ["a list address that opens a web page", { msgurl: LIST, msgevery: 0, msgread: { status: 0, page: true } }, PIC_NEXT],
  ["a list read before whose address opens a web page now", { msgurl: LIST, msgevery: 0, msgread: { status: 0, page: true, entries: 412 } }, PIC_HELD],
  ["a list that answers an error", { msgurl: LIST, msgevery: 0, msgread: { status: 404 } }, PIC_NEXT],
  ["an empty list", { msgurl: LIST, msgevery: 0, msgread: { status: 200, entries: 0 } }, PIC_NEXT],
  ["a list on Every 5 minutes", { msgurl: LIST, msgevery: 5, msgread: { status: 200, entries: 412 } }, PIC_NEXT],
]) {
  test("pictures: the note after adding one, with " + what, async ({ page, request }) => {
    const { off, ...set } = state;
    await reset(request, set);
    if (off) await request.post("/gameday/set?cards=" + off + ":0");
    await page.goto("/");
    await tab(page, "display");
    await open(page, "display/pictures");
    await expect(page.locator("#picCard")).toBeVisible();
    await page.setInputFiles("#picFile", { name: "blue.png", mimeType: "image/png",
      buffer: fs.readFileSync(require("path").join(__dirname, "../fixtures/pictures/blue.png")) });
    await expect(page.locator("#picNote")).toHaveText(note);
    await expect(page.locator("#picList .pic")).toHaveCount(1);
    await expect(page.locator("#picNote")).toHaveText(note);
  });
}

test("pictures: the note follows Show it, and no other note does", async ({ page, request }) => {
  await reset(request, { msg: "Wings $5", msgevery: 0 });
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "display");
  const pic = (name, mimeType) => ({ name, mimeType,
    buffer: fs.readFileSync(require("path").join(__dirname, "../fixtures/pictures", name)) });
  await open(page, "display/pictures");
  await page.setInputFiles("#picFile", pic("blue.png", "image/png"));
  await expect(page.locator("#picNote")).toHaveText(PIC_HELD);
  await open(page, "display/message");
  await page.locator("#msgEvery").selectOption("2");
  await page.locator("#msgSave").click();
  await open(page, "display/pictures");
  await expect(page.locator("#picNote")).toHaveText(PIC_NEXT);

  // A refused file's note stays as it is when the setting changes.
  const wide = "That GIF is 129 by 64 pixels. A GIF can be up to 128 by 64; resize it first.";
  await page.setInputFiles("#picFile", pic("wide.gif", "image/gif"));
  await expect(page.locator("#picNote")).toHaveText(wide);
  await open(page, "display/message");
  await page.locator("#msgEvery").selectOption("0");
  await page.locator("#msgSave").click();
  await expect.poll(async () => (await deviceState(request)).msgevery).toBe(0);
  await open(page, "display/pictures");
  await expect(page.locator("#picNote")).toHaveText(wide);
});

test("pictures: the add button says when the panel keeps 4", async ({ page, request }) => {
  const four = [1, 2, 3, 4].map((s) => ({ s, k: "png", w: 64, h: 64, f: 1, b: 900, id: s }));
  await reset(request, { pics: four, picroom: 0 });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/pictures");
  await expect(page.locator("#picList .pic")).toHaveCount(4);
  await expect(page.locator("#picAdd")).toBeDisabled();
  await expect(page.locator("#picAdd")).toHaveText("4 pictures kept");
});

test("follow beta: off by default, posts 0 and 1, hidden when the firmware has no beta channel", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  const sw = page.locator('.sw[data-set="beta"]');
  await open(page, "device/updates");
  await expect(page.locator("#betaRow")).toBeVisible();
  await expect(sw).not.toHaveClass(/\bon\b/);
  await sw.click();
  await expectSet(request, { beta: "1" });
  await expect(sw).toHaveClass(/\bon\b/);
  await sw.click();
  await expectSet(request, { beta: "0" });

  await reset(request, { beta: null });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#betaRow"));
});

test("a beta carries the next release's number: newer than the last release, older than its own", async ({ page, request }) => {
  await reset(request, { beta: true });
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "UPDATE AVAILABLE", summary: "", release_url: "" };
  let entity = { ...fw, value: "1.5.6-beta.812", current_version: "1.5.5" };
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: entity }));
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/updates");
  await expect(page.locator("#fwText")).toHaveText("Update available: v1.5.6-beta.812");
  await expect(page.locator("#fwInstall")).toBeVisible();

  // Beta turned off on a beta build: the release it was building toward is an update.
  entity = { ...fw, value: "1.5.6", current_version: "1.5.6-beta.812" };
  await page.reload();
  await expect(page.locator("#fwText")).toHaveText("Update available: v1.5.6");
  await expect(page.locator("#fwInstall")).toBeVisible();

  // A beta of a release the panel already runs is behind it.
  entity = { ...fw, value: "1.5.6-beta.812", current_version: "1.5.6" };
  await page.reload();
  await expect(page.locator("#fwText")).toHaveText("You're ahead of the latest release, v1.5.6");
  await expect(page.locator("#fwInstall")).toBeHidden();

  // The next beta is newer than the last.
  entity = { ...fw, value: "1.5.6-beta.813", current_version: "1.5.6-beta.812" };
  await page.reload();
  await expect(page.locator("#fwText")).toHaveText("Update available: v1.5.6-beta.813");
});

test("an update that rolled back says so and still offers Install", async ({ page, request }) => {
  await reset(request, { autoupd: true, update_failed: "2026.10.1" });
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "UPDATE AVAILABLE", summary: "", release_url: "" };
  let entity = { ...fw, value: "2026.10.1", current_version: "2026.10.0" };
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: entity }));
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/updates");
  await expect(page.locator("#fwText")).toHaveText("The update to v2026.10.1 didn't take and the panel went back to v2026.10.0");
  await expect(page.locator("#fwSub")).toContainText("Install tries it again. It won't install this one on its own.");
  await expect(page.locator("#fwInstall")).toBeVisible();
  let asked = "";
  page.once("dialog", (d) => { asked = d.message(); d.dismiss(); });
  await page.locator("#fwInstall").click();
  expect(asked).toBe("Try v2026.10.1 again? It didn't take last time. The panel will reboot.");

  // Auto update off: nothing to say about the nightly install.
  await reset(request, { update_failed: "2026.10.1" });
  await page.reload();
  await expect(page.locator("#fwText")).toHaveText("The update to v2026.10.1 didn't take and the panel went back to v2026.10.0");
  await expect(page.locator("#fwSub")).not.toContainText("on its own");

  // The manifest moved past it: a plain update again.
  entity = { ...fw, value: "2026.10.2", current_version: "2026.10.0" };
  await reset(request, { autoupd: true, update_failed: "2026.10.1" });
  await page.reload();
  await expect(page.locator("#fwText")).toHaveText("Update available: v2026.10.2");
  await expect(page.locator("#fwSub")).toContainText("It installs on its own between 3 and 5 AM.");
});

test("Install, once confirmed, installs, says so, and reloads when the panel runs the new version", async ({ page, request }) => {
  await reset(request);
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "UPDATE AVAILABLE", summary: "", release_url: "" };
  let entity = { ...fw, value: "2026.10.1", current_version: "2026.10.0" };
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: entity }));
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/updates");
  await expect(page.locator("#fwText")).toHaveText("Update available: v2026.10.1");
  let asked = "";
  page.once("dialog", (d) => { asked = d.message(); d.accept(); });
  await page.locator("#fwInstall").click();
  expect(asked).toBe("Install v2026.10.1 now? The panel will reboot.");
  await expect.poll(async () => (await entityPosts(request)).map((p) => p.path)).toContain("/update/Firmware/install");
  await expect(page.locator("#toast")).toHaveText("Installing v2026.10.1");
  await tab(page, "board");
  await expect(page.locator("#gone")).toHaveText("Installing v2026.10.1. This page reloads when the panel is back.");
  await open(page, "device/updates");
  await expect(page.locator("#fwText")).toHaveText("Installing v2026.10.1");
  await expect(page.locator("#fwInstall")).toBeHidden();
  // Back on the new version: the page reloads by itself.
  const reloaded = page.waitForEvent("load", { timeout: 15000 });
  entity = { ...fw, state: "NO UPDATE", value: "2026.10.1", current_version: "2026.10.1" };
  await reloaded;
  await expect(page.locator("#gone")).toBeHidden();
});

test("Install, dismissed, does nothing", async ({ page, request }) => {
  await reset(request);
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "UPDATE AVAILABLE", summary: "", release_url: "" };
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: { ...fw, value: "2026.10.1", current_version: "2026.10.0" } }));
  await page.goto("/");
  await tab(page, "device");
  page.once("dialog", (d) => d.dismiss());
  await open(page, "device/updates");
  await page.locator("#fwInstall").click();
  await sleep(500);
  expect((await entityPosts(request)).map((p) => p.path)).not.toContain("/update/Firmware/install");
  await expect(page.locator("#gone")).toBeHidden();
  await expect(page.locator("#fwInstall")).toBeVisible();
});

test("Check for updates presses the button, then shows what the panel found", async ({ page, request }) => {
  await reset(request);
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "NO UPDATE", summary: "", release_url: "" };
  let entity = { ...fw, value: "2026.10.0", current_version: "2026.10.0" };
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: entity }));
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/updates");
  await expect(page.locator("#fwText")).toHaveText("You're up to date, v2026.10.0");
  entity = { ...fw, state: "UPDATE AVAILABLE", value: "2026.10.1", current_version: "2026.10.0" };
  const check = page.locator("#actions button");
  await expect(check).toHaveText("Check for updates");
  await check.click();
  await expect(check).toBeDisabled();
  await expect(check).toHaveText("Checking");
  await expect(page.locator("#fwText")).toHaveText("Checking for updates");
  await expect.poll(async () => (await entityPosts(request)).map((p) => p.path)).toContain("/button/Check%20for%20Updates/press");
  await expect(page.locator("#toast")).toHaveText("Update available: v2026.10.1", { timeout: 8000 });
  await expect(page.locator("#fwText")).toHaveText("Update available: v2026.10.1");
  await expect(check).toBeEnabled();
  await expect(check).toHaveText("Check for updates");
  await expect(page.locator("#fwInstall")).toBeVisible();
});

// After a restart the update entity has no current_version until its first
// check (update_interval: never), which can be minutes away; the state's
// version is the same build's number.
test("before the first update check, the firmware box shows the version from the state", async ({ page, request }) => {
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "UNKNOWN", summary: "", release_url: "",
    value: "", current_version: "" };
  await reset(request, { version: "v2026.12.1" });
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: fw }));
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/updates");
  await expect(page.locator("#fwText")).toHaveText("Firmware v2026.12.1");
  await expect(page.locator("#fwSub")).toContainText("Not checked yet.");
  // Once a check has run, the entity's own version is the one shown.
  await page.unroute("**/update/Firmware*");
  await page.route("**/update/Firmware*", (route) =>
    route.fulfill({ json: { ...fw, state: "NO UPDATE", value: "2026.12.1", current_version: "2026.12.1" } }));
  await page.reload();
  await tab(page, "device");
  await open(page, "device/updates");
  await expect(page.locator("#fwText")).toHaveText("You're up to date, v2026.12.1");
});

// The panel's update entity keeps the last answer it got when a check fails,
// so these leave it on NO UPDATE and the state's update_check says how it went.
test("Check for updates says so when the panel couldn't reach the update server", async ({ page, request }) => {
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "NO UPDATE", summary: "", release_url: "",
    value: "2026.10.0", current_version: "2026.10.0" };
  await reset(request);
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: fw }));
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/updates");
  await expect(page.locator("#fwText")).toHaveText("You're up to date, v2026.10.0");
  const check = page.locator("#actions button");
  await reset(request, { update_check: "failed" });
  await check.click();
  await expect(page.locator("#toast")).toHaveText("Could not reach the update server. Try again in a minute.", { timeout: 10000 });
  await expect(check).toBeEnabled();
  await expect(page.locator("#fwText")).toHaveText("Firmware v2026.10.0");
  await expect(page.locator("#fwSub")).toContainText("Could not reach the update server. Try again in a minute.");
  // A later check that gets an answer, the panel's own too, puts it right.
  await reset(request);
  await push(request);
  await expect(page.locator("#fwText")).toHaveText("You're up to date, v2026.10.0", { timeout: 15000 });
});

test("Check for updates waits for a slow check to end", async ({ page, request }) => {
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "NO UPDATE", summary: "", release_url: "",
    value: "2026.10.0", current_version: "2026.10.0" };
  await reset(request, { update_check: "checking" });
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: fw }));
  await page.goto("/");
  await tab(page, "device");
  const check = page.locator("#actions button");
  let states = 0;
  page.on("request", (r) => { if (r.url().includes("/gameday/state")) states++; });
  await open(page, "device/updates");
  await check.click();
  await expect.poll(() => states, { timeout: 20000 }).toBeGreaterThan(3);
  await expect(check).toHaveText("Checking");
  await open(page, "device/updates");
  await expect(page.locator("#fwText")).toHaveText("Checking for updates");
  await reset(request);
  await expect(check).toBeEnabled({ timeout: 10000 });
  await expect(page.locator("#fwText")).toHaveText("You're up to date, v2026.10.0");
});

test("Check for updates that never got to the panel stops there", async ({ page, request }) => {
  await reset(request);
  await page.route("**/button/**", (route) => route.abort());
  // The page reads the firmware's detail once the stream lists it, which
  // can be after the button shows: count only once that read is back.
  const firstRead = page.waitForResponse((r) => r.url().includes("/update/Firmware"));
  await page.goto("/");
  await tab(page, "device");
  const check = page.locator("#actions button");
  await open(page, "device/updates");
  await expect(check).toBeVisible();
  await firstRead;
  let results = 0;
  page.on("request", (r) => { if (r.url().includes("/update/Firmware")) results++; });
  await check.click();
  await expect(page.locator("#toast")).toContainText("Device did not respond");
  await expect(check).toBeEnabled();
  expect(results).toBe(0);  // no check ran, so there is no result to ask for
});

// The download failed before the page's first look, so it never sees INSTALLING.
test("an install that fails at once says so and offers Install again", async ({ page, request }) => {
  await reset(request);
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "UPDATE AVAILABLE", summary: "", release_url: "" };
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: { ...fw, value: "2026.10.1", current_version: "2026.10.0" } }));
  await page.goto("/");
  await tab(page, "device");
  page.once("dialog", (d) => d.accept());
  await open(page, "device/updates");
  await page.locator("#fwInstall").click();
  await expect(page.locator("#fwText")).toHaveText("Installing v2026.10.1");
  await expect(page.locator("#toast")).toHaveText("The update didn't install. Try again.", { timeout: 20000 });
  await expect(page.locator("#gone")).toBeHidden();
  await expect(page.locator("#fwInstall")).toBeVisible();
});

test("an install the panel never got stops saying Installing", async ({ page, request }) => {
  await reset(request);
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "UPDATE AVAILABLE", summary: "", release_url: "" };
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: { ...fw, value: "2026.10.1", current_version: "2026.10.0" } }));
  await page.route("**/update/Firmware/install", (route) => route.abort());
  await page.goto("/");
  await tab(page, "device");
  page.once("dialog", (d) => d.accept());
  await open(page, "device/updates");
  await page.locator("#fwInstall").click();
  await expect(page.locator("#toast")).toContainText("Device did not respond");
  await expect(page.locator("#fwText")).toHaveText("Update available: v2026.10.1");
  await expect(page.locator("#fwInstall")).toBeVisible();
  await expect(page.locator("#gone")).toBeHidden();
});

// A WiZmote button pressed near the mock panel (mock_device.py /_wizmote).
const wizPress = (request, mac) => request.post("/_wizmote", { data: { press: mac } });
// The panel's 30 s pairing window running out with nothing heard.
const wizTimeout = (request) => request.post("/_wizmote", { data: { timeout: true } });
const LISTEN = "/switch/WizMote%20Auto-Discovery/turn_on";

test("with no remote paired, Remote is one Add a remote row; a tap listens and a press pairs it", async ({ page, request }) => {
  await request.post("/_reset", { data: { wizmote: "No remote paired" } });
  await page.goto("/");
  await tab(page, "device");
  const add = page.locator("#remoteAdd");
  await expect(page.locator("#row-device-addremote")).toBeVisible();
  await expect(page.locator("#row-device-remote")).toBeHidden();
  await open(page, "device/addremote");
  await expect(add).toBeVisible();
  await expect(page.locator("#remoteAddBtn")).toHaveText("Add a remote");
  await expect(add.locator(".raddsub")).toHaveText("Works with the WiZmote · Get one");
  // "Get one" goes to the docs page, not a store.
  const get = add.getByRole("link", { name: "Get one" });
  await expect(get).toHaveAttribute("href", "https://docs.gameday-scoreboard.com/using/remote/");
  await expect(get).toHaveAttribute("target", "_blank");
  // No button settings, no status, no switch: the card isn't there.
  await expect(page.locator("#remoteCard")).toBeHidden();
  await expect(page.locator("#remotePair")).toBeHidden();
  const paths = async () => (await entityPosts(request)).map((p) => p.path);
  expect(await paths()).not.toContain(LISTEN);

  await page.locator("#remoteAddBtn").click();
  await expect.poll(paths).toContain(LISTEN);
  await expect(page.locator("#remotePairMsg")).toHaveText("Press any button on your WiZmote. The panel listens for 30 seconds.");
  await expect(page.locator("#remoteAddBtn")).toHaveAttribute("aria-expanded", "true");
  await expect(page.locator("#remotePairBtn")).toHaveText("Cancel");

  await wizPress(request, "aa:bb:cc:dd:ee:01");
  // Paired: the row goes, the full card comes up open with the buttons.
  await expect(add).toBeHidden();
  await open(page, "device/remote");
  await expect(page.locator("#remoteCard")).toBeVisible();
  await expect(page.locator("#wizStatus")).toHaveText("Paired: aa:bb:cc:dd:ee:01");
  await expect(page.locator("#row-device-remote .rv")).toHaveText("Paired");
  await expect(page.locator("#remoteBtns .rbtn")).toHaveCount(4);
  await expect(page.locator("#toast")).toHaveText("Remote paired");
});

test("Add a remote: a press before the tap does nothing, a window with no press says so, Try again and Cancel", async ({ page, request }) => {
  await request.post("/_reset", { data: { wizmote: "No remote paired" } });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/addremote");
  await expect(page.locator("#remoteAdd")).toBeVisible();
  // A remote pressed while the panel isn't listening pairs nothing.
  expect((await (await wizPress(request, "aa:bb:cc:dd:ee:02")).json()).paired).toBe("");
  // A board update sent after the press reaches the page after anything the
  // press sent, so once the page re-reads the state it has seen it all.
  const reread = page.waitForRequest((r) => r.url().includes("/gameday/state"));
  await push(request);
  await reread;
  await expect(page.locator("#remoteAdd")).toBeVisible();
  await expect(page.locator("#remoteCard")).toBeHidden();
  await expect(page.locator("#remotePair")).toBeHidden();

  const listens = async () => (await entityPosts(request)).filter((p) => p.path === LISTEN).length;
  await page.locator("#remoteAddBtn").click();
  await expect.poll(listens).toBe(1);
  await open(page, "device/addremote");
  await expect(page.locator("#remotePairMsg")).toHaveText(/^Press any button/);
  await wizTimeout(request);
  await expect(page.locator("#remotePairMsg")).toHaveText("No remote heard. Hold the WiZmote near the panel and try again.");
  await expect(page.locator("#remotePairBtn")).toHaveText("Try again");
  await open(page, "device/addremote");
  await expect(page.locator("#remoteAdd")).toBeVisible();

  await page.locator("#remotePairBtn").click();
  await expect.poll(listens).toBe(2);
  await expect(page.locator("#remotePairBtn")).toHaveText("Cancel");
  await page.locator("#remotePairBtn").click();
  await expect.poll(async () => (await entityPosts(request)).map((p) => p.path)).toContain("/switch/WizMote%20Auto-Discovery/turn_off");
  // Cancelled: back to the quiet row, no "no remote heard".
  await expect(page.locator("#remotePair")).toBeHidden();
  await expect(page.locator("#remoteAddBtn")).toHaveAttribute("aria-expanded", "false");
});

test("a paired remote's card: Pair a different remote listens, and Unpair goes back to the row", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  await expect(page.locator("#remoteAdd")).toBeHidden();
  await open(page, "device/remote");
  const paths = async () => (await entityPosts(request)).map((p) => p.path);
  const swap = page.locator("#remoteSwap");
  await expect(swap).toHaveText("Pair a different remote");
  await expect(page.locator("#remoteSwapMsg")).toBeHidden();
  await swap.click();
  await expect.poll(paths).toContain(LISTEN);
  await expect(swap).toHaveText("Stop listening");
  // The paired remote's card stays up while the panel listens.
  await expect(page.locator("#wizStatus")).toHaveText(/^Listening/);
  await expect(page.locator("#remoteCard")).toBeVisible();
  await expect(page.locator("#remoteAdd")).toBeHidden();
  await expect(page.locator("#remoteSwapMsg")).toBeVisible();
  await expect(page.locator("#remoteSwapMsg")).toHaveText("Press any button on the new WiZmote. The panel listens for 30 seconds.");
  await wizTimeout(request);
  await expect(page.locator("#remoteSwapMsg")).toHaveText("No new remote heard. This one stays paired.");
  await expect(swap).toHaveText("Pair a different remote");
  await expect(page.locator("#wizStatus")).toHaveText("Paired: 7C:DF:A1:00:00:01");

  // A new remote heard in the window takes over.
  await swap.click();
  await expect(swap).toHaveText("Stop listening");
  await wizPress(request, "aa:bb:cc:dd:ee:03");
  await expect(page.locator("#wizStatus")).toHaveText("Paired: aa:bb:cc:dd:ee:03");
  await expect(page.locator("#remoteSwapMsg")).toBeHidden();

  // Unpair asks first; no is no.
  const unpair = page.locator("#remoteActions button", { hasText: "Unpair remote" });
  page.once("dialog", (d) => d.dismiss());
  await unpair.click();
  await sleep(300);
  expect(await paths()).not.toContain("/button/Clear%20WizMote%20Pairing/press");
  page.once("dialog", (d) => d.accept());
  await unpair.click();
  await expect.poll(paths).toContain("/button/Clear%20WizMote%20Pairing/press");
  await expect(page.locator("#remoteCard")).toBeHidden();
  await expect(page.locator("#row-device-addremote")).toBeVisible();
  await expect(page.locator("#row-device-remote")).toBeHidden();
});

test("with no remote paired, playlists and favorites don't mention remote buttons", async ({ page, request }) => {
  const state = { lists: [{ n: "Sundays", f: [0] }], remote: [{ v: "list:Sundays" }, { v: "fav" }, { v: "fav" }, { v: "fav" }] };
  // Paired, button 1 shows on its playlist.
  await reset(request, state);
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/playlists");
  await expect(page.locator("#listCtls .pname")).toHaveValue("Sundays");
  await expect(page.locator("#listCtls .pbtn")).toHaveText("Button 1");
  await request.post("/_reset", { data: { wizmote: "No remote paired", state } });
  await page.reload();
  await expect(page.locator("#listCtls .pname")).toHaveValue("Sundays");
  await expect(page.locator("#listCtls .pbtn")).toHaveCount(0);
  await open(page, "teams/favorites");
  await expect(page.locator("#favCtls .ctl.fav").nth(0).locator("small")).toHaveText("NFL");
});

test("an important release says so in the Firmware box", async ({ page, request }) => {
  await reset(request, { update_important: true });
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "UPDATE AVAILABLE", release_url: "",
               summary: "Important: scores show again after an ESPN change." };
  const entity = { ...fw, value: "2026.10.3", current_version: "2026.10.2" };
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: entity }));
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/updates");
  await expect(page.locator("#fwText")).toHaveText("Important update: v2026.10.3");
  await expect(page.locator("#fwSub")).toContainText("It fixes something broken, so install it when you can. You have v2026.10.2.");
  await expect(page.locator("#fwSub")).not.toContainText("on its own");
  await expect(page.locator("#fwSub .notes li").first()).toHaveText("Important: scores show again after an ESPN change.");
  await expect(page.locator("#fw")).toHaveClass(/important/);
  await expect(page.locator("#fwInstall")).toBeVisible();

  // With the nightly install on, the box still says it installs on its own.
  await reset(request, { update_important: true, autoupd: true });
  await page.reload();
  await expect(page.locator("#fwText")).toHaveText("Important update: v2026.10.3");
  await expect(page.locator("#fwSub")).toContainText("It installs on its own between 3 and 5 AM.");

  // A rollback of that very release explains itself first.
  await reset(request, { update_important: true, update_failed: "2026.10.3" });
  await page.reload();
  await expect(page.locator("#fwText")).toHaveText("The update to v2026.10.3 didn't take and the panel went back to v2026.10.2");
  await expect(page.locator("#fw")).not.toHaveClass(/important/);

  // The flag arrives with a later state read: the box follows it.
  await reset(request, {});
  await page.reload();
  await expect(page.locator("#fwText")).toHaveText("Update available: v2026.10.3");
  await expect(page.locator("#fw")).not.toHaveClass(/important/);
  // The panel's next board update is the cue to read it, not the page's 15 s poll.
  await reset(request, { update_important: true });
  await push(request);
  await expect(page.locator("#fwText")).toHaveText("Important update: v2026.10.3");
});

test("Diagnostics says when the ticker last said an update is ready", async ({ page, request }) => {
  // Nothing waiting and never shown: no row.
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/diagnostics");
  await expect(page.locator("#health")).toBeVisible();
  await expect(page.locator("#hNudgeRow")).toBeHidden();

  // A release waits and the line hasn't shown since the restart.
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "UPDATE AVAILABLE", summary: "", release_url: "" };
  const entity = { ...fw, value: "2026.10.3", current_version: "2026.10.2" };
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: entity }));
  await page.reload();
  await open(page, "device/diagnostics");
  await expect(page.locator("#hNudgeRow")).toBeVisible();
  await expect(page.locator("#hNudge")).toHaveText("Not yet since the panel started");

  // Install updates automatically on: the ticker never says it.
  await reset(request, { autoupd: true });
  await page.reload();
  await open(page, "device/diagnostics");
  await expect(page.locator("#hNudge")).toHaveText("Not shown: this panel installs updates on its own");

  // The time it last started, in the browser's own time (the fixture's build time, for the same words as the Firmware row).
  await reset(request, { update_shown: 1792285260 });
  await page.reload();
  await open(page, "device/diagnostics");
  await expect(page.locator("#hNudge")).toHaveText("Oct 17, 8:01 PM");
  await expect(page.locator("#hFw")).toContainText("built Oct 17, 8:01 PM");
});

test("release notes link to the release's section of the site changelog, a beta to its commit", async ({ page, request }) => {
  await reset(request);
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "UPDATE AVAILABLE", summary: "" };
  const commit = "https://github.com/gameday-scoreboard/gameday-scoreboard/commit/abc1234";
  let entity = { ...fw, value: "2026.10.1", current_version: "2026.10.0", release_url: "https://github.com/gameday-scoreboard/gameday-scoreboard/releases/tag/v2026.10.1" };
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: entity }));
  const link = page.locator("#fwSub a", { hasText: "Release notes" });
  await page.goto("/");
  await expect(link).toHaveAttribute("href", "https://install.gameday-scoreboard.com/changelog/#v2026.10.1");

  // Up to date: the running release's section.
  entity = { ...fw, state: "NO UPDATE", value: "2026.10.0", current_version: "2026.10.0", release_url: "" };
  await page.reload();
  await expect(link).toHaveAttribute("href", "https://install.gameday-scoreboard.com/changelog/#v2026.10.0");

  entity = { ...fw, value: "2026.10.1-beta.9", current_version: "2026.10.0", release_url: commit };
  await page.reload();
  await expect(link).toHaveAttribute("href", commit);
});

test("favorites and switches keep each tap through a slow re-read", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  const labels = page.locator("#favCtls .ctl.fav label");
  await expect(labels).toHaveCount(3);
  await slowReads(page, 1000);
  await open(page, "teams/favorites");
  await page.locator("#favCtls .ctl.fav").nth(0).getByRole("button", { name: "Remove" }).click();
  await sleep(600);
  await page.locator("#favCtls .ctl.fav").nth(0).getByRole("button", { name: "Move down" }).click();
  await tab(page, "display");
  await open(page, "display/celebrations");
  await page.locator('.sw[data-set="opp"]').click();
  await sleep(600);
  await open(page, "display/line");
  await page.locator('.sw[data-set="down"]').click();
  const want = ["1. Ole Miss RebelsCollege football · remote button 1", "2. Houston TexansNFL · remote button 2"];
  await expect(labels).toHaveText(want);
  await expect(page.locator('.sw[data-set="down"]')).not.toHaveClass(/\bon\b/);
  await Promise.all([
    staysAs(labels, want, 2500),
    staysAs(page.locator('.sw.on[data-set="opp"], .sw.on[data-set="down"]'), [], 2500),
  ]);
  expect(await sets(request)).toEqual([
    { favs: "nfl:34,ncaa:145" }, { favs: "ncaa:145,nfl:34" }, { opp: "0" }, { down: "0" },
  ]);
  const st = await deviceState(request);
  expect([st.opp, st.down]).toEqual([false, false]);
});

// The state lists a playlist's teams as places in favs. Until a read shows a
// moved or removed favorite, those places still count in the panel's old
// order, so the page has to find each team there, not in the order it holds.
test("a playlist tap right after a favorite moves or goes keeps the playlist's teams", async ({ page, request }) => {
  test.setTimeout(60000);  // six reads of 2 seconds, one after another
  await reset(request, { lists: [{ n: "Football", f: [0] }, { n: "Rebels", f: [2] }] });
  await page.goto("/");
  await open(page, "teams/favorites");
  const box = page.locator("#listCtls .plist");
  await expect(box.nth(0).locator(".pteams .chip.on")).toHaveText(["DAL"]);
  await slowReads(page, 2000);
  // The page holds what it posted until a read that left APPLY_MS (300 ms)
  // after the panel answered comes back. The state read's _= is when it left.
  let answered = Infinity;
  page.waitForResponse((r) => r.request().method() === "POST" && new URL(r.url()).pathname === "/gameday/settings")
    .then((r) => { const t = r.request().timing(); answered = t.startTime + t.responseStart; });  // the browser's time, not when this test heard
  const readBack = page.waitForResponse((r) => new URL(r.url()).pathname === "/gameday/state"
    && Number(new URL(r.url()).searchParams.get("_")) > answered + 300);
  // No waiting between the taps: an expect that retries would sit out the read.
  await page.locator("#favCtls .ctl.fav").nth(0).getByRole("button", { name: "Move down" }).click();
  expect(await box.nth(0).locator(".pteams .chip.on").allTextContents()).toEqual(["DAL"]);
  await open(page, "teams/playlists");
  await box.nth(0).getByRole("switch", { name: "Only this list's games Football" }).click();
  await expectLists(request, "Football=nfl:6,@only;Rebels=ncaa:145");
  await readBack;  // the page now draws the panel's favorites and playlists again
  // A removed favorite takes its place with it: the teams after it move up one.
  await open(page, "teams/favorites");
  await page.locator("#favCtls .ctl.fav").nth(0).getByRole("button", { name: "Remove" }).click();
  expect(await box.nth(1).locator(".pteams .chip.on").allTextContents()).toEqual(["MISS"]);
  await open(page, "teams/playlists");
  await box.nth(1).getByRole("switch", { name: "Only this list's games Rebels" }).click();
  await expectLists(request, "Football=nfl:6,@only;Rebels=ncaa:145,@only");
  expect((await sets(request)).filter((q) => q.favs !== undefined)).toEqual([
    { favs: "nfl:34,nfl:6,ncaa:145" }, { favs: "nfl:6,ncaa:145" },
  ]);
  const st = await deviceState(request);
  expect(st.lists.map((l) => l.f)).toEqual([[0], [1]]);
});

test("pre-game leaders switch: every sport but soccer, posts leaders", async ({ page, request }) => {
  const sw = page.getByRole("switch", { name: "Pre-game season leaders", exact: true });
  await reset(request, {});
  await page.goto("/");
  await open(page, "display/line");
  await expect(sw).toBeChecked();
  await sw.click();
  await expectSet(request, { leaders: "0" });
  await expect(sw).not.toBeChecked();
  expect((await deviceState(request)).leaders).toBe(false);

  // Hockey has leaders too.
  await reset(request, { favs: [{ l: "nhl", id: 25, abbr: "ANA", name: "Anaheim Ducks" }, {}, {}, {}] });
  await page.reload();
  await expect(sw).toBeVisible();

  // Soccer has none to turn off.
  await reset(request, { favs: [{ l: "epl", id: 359, abbr: "ARS", name: "Arsenal" }, {}, {}, {}] });
  await page.reload();
  await expect(sw).toBeHidden();
});

test("team up: the choice, the other panels, the team word, and older firmware", async ({ page, request }) => {
  const card = page.locator("#teamCard");
  const select = page.locator("#teamUp");
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/teamup");
  await expect(page.locator("#page-teams-teamup").getByRole("heading", { name: "Link scoreboards" })).toBeVisible();
  // A new panel works alone, so there is nothing to list yet.
  await expect(select).toHaveValue("off");
  await expect(page.locator("#teamOn")).toBeHidden();
  await choose(select, "split");
  await expectSet(request, { teamup: "split" });
  await open(page, "teams/teamup");
  await expect(page.locator("#teamList .ctl")).toHaveText(["GarageDAL vs PHI"]);
  await expect(page.locator("#teamNone")).toBeHidden();
  // The word goes to the panel, and the page only learns that one is set.
  await card.getByLabel("Link word").fill("back bar");
  await card.getByRole("button", { name: "Save" }).click();
  await expectSet(request, { teamword: "back bar" });
  await expect(page.locator("#teamWordSet")).toBeVisible();
  await expect(page.locator("#teamWordNew")).toBeHidden();
  expect(JSON.stringify(await deviceState(request))).not.toContain("back bar");
  await card.getByRole("button", { name: "Clear" }).click();
  await expectSet(request, { teamword: "" });
  await expect(page.locator("#teamWordNew")).toBeVisible();
  // On, with nobody else heard.
  await reset(request, { teamup: "same" });
  await page.reload();
  await tab(page, "teams");
  await expect(select).toHaveValue("same");
  await open(page, "teams/teamup");
  await expect(page.locator("#teamNone")).toHaveText("No other panel heard yet. Turn Link scoreboards on there too, with the same Link word or none. If they match, the Wi-Fi may be keeping them apart.");
  // Firmware from before Team up sends no teamup key.
  await reset(request, { teamup: null });
  await page.reload();
  await tab(page, "teams");
  await expect(card).toBeHidden();
});

test("a team word the panel didn't save stays in its box", async ({ page, request }) => {
  await reset(request, { teamup: "split" });
  await page.goto("/");
  await open(page, "teams/teamup");
  const word = page.getByLabel("Link word");
  const save = page.locator("#teamWordSave");
  await word.fill("back bar");
  const refuse = (route) => route.fulfill({ status: 500, body: "" });
  await page.route("**/gameday/set?*", refuse);
  await save.click();
  await expect(page.locator("#toast")).toHaveText("Device did not respond (HTTP 500). Try again.");
  await expect(word).toHaveValue("back bar");
  await page.unroute("**/gameday/set?*", refuse);
  await save.click();
  await expectSet(request, { teamword: "back bar" });
  await expect(page.locator("#teamWordSet")).toBeVisible();
  // Cleared, the box is empty for the next one.
  await page.locator("#teamWordClear").click();
  await expect(word).toBeVisible();
  await expect(word).toHaveValue("");
});

test("sync with my TV: the tap, Wrong play?, catching up, a TV ahead, and older firmware", async ({ page, request }) => {
  const card = page.locator("#tvCard");
  const go = card.getByRole("button", { name: "My TV just showed it" });
  const plays = card.locator("#tvPlays .tvplay");
  const slider = card.getByRole("slider", { name: "Scores wait" });
  const play = (text, ago, more) => ({ kind: "play", text, ago, away: 14, home: 7, clock: "8:42 2nd", down: "", team: "", ...more });
  const pass = play("D.Prescott pass short right to C.Lamb", 22, { down: "1st & 10 at NYG 34" });
  const kick = play("G.Gano 38 yard field goal is GOOD", 84, { kind: "score", home: 10, clock: "9:31 2nd", team: "NYG" });
  const nothing = "Nothing new came in. Try again after the next play.";
  const sync = { tap: 0, at: 0, away: "DAL", home: "NYG", scores: [] };
  // A result the panel comes to by itself, as the page's next read finds it.
  const panelSays = async (state) => { await reset(request, state); await push(request); };

  // Off: no note, no Turn off, and the slider and its ends post the seconds.
  await reset(request, {});
  await page.goto("/");
  await open(page, "teams/tv");
  await expect(page.locator("#page-teams-tv").getByText("Scores showing up before your TV? Hold them back to match.")).toBeVisible();
  await expect(card.locator("#tvDelayVal")).toHaveText("Off");
  await expect(card.locator("#tvNote")).toBeHidden();
  await expect(card.getByRole("button", { name: "Turn off" })).toBeHidden();
  await expect(card.getByRole("button", { name: "Wait 1 second less" })).toBeDisabled();
  await card.getByRole("button", { name: "Wait 1 second more" }).click();
  await expectSet(request, { tv_delay: "1" });
  await slider.fill("90");
  await expectSet(request, { tv_delay: "90" });
  await expect(card.locator("#tvDelayVal")).toHaveText("90 s");
  await expect(card.getByRole("button", { name: "Wait 1 second more" })).toBeDisabled();
  await card.getByRole("button", { name: "Turn off" }).click();
  await expectSet(request, { tv_delay: "0" });
  await expect(card.locator("#tvDelayVal")).toHaveText("Off");

  // Synced: the play it went by, the wait, and a way to say it was another.
  await go.click();
  await expectSet(request, { tv_sync: "1" });
  await expect(card.locator("#tvNoteText")).toHaveText(nothing);  // the mock's answer with no live game
  await panelSays({ tv_delay: 22, tv_sync: { ...sync, result: "set", matched: pass, plays: [pass, kick] } });
  await expect(card.locator("#tvNoteText")).toHaveText('Synced to "D.Prescott pass short right to C.Lamb".');
  await expect(card.locator("#tvNoteWait")).toHaveText("Scores wait 22 seconds.");
  await expect(slider).toHaveValue("22");
  await expect(go).toContainText("Tap again to re-sync");
  await card.getByRole("button", { name: "Wrong play?" }).click();
  await expectSet(request, { tv_reject: "1" });

  // Which play: newest first, and the one tapped goes by its place.
  await expect(card.getByText("Which play did your TV just show?")).toBeVisible();
  await expect(go).toBeHidden();
  await expect(plays).toHaveText([
    "D.Prescott pass short right to C.Lamb1st & 10 at NYG 34 \u00b7 8:42 2nd22 s ago",
    "Score G.Gano 38 yard field goal is GOODDAL 14 \u2013 NYG 10 \u00b7 9:31 2nd84 s ago",
  ]);
  await plays.nth(1).click();
  await expectSet(request, { tv_pick: "1" });
  await expect(card.locator("#tvNoteText")).toHaveText('Synced to "G.Gano 38 yard field goal is GOOD".');
  await expect(card.locator("#tvDelayVal")).toHaveText("84 s");
  await card.getByRole("button", { name: "Wrong play?" }).click();
  await card.getByRole("button", { name: "Not here yet" }).click();
  await expectSet(request, { tv_pick: "-1" });

  // Catching up: the panel adds each play to the end, the page shows it on top.
  await expect(card.getByText("Waiting for the panel to catch up...")).toBeVisible();
  await expect(card.locator("#tvLeft")).toHaveText(/^ \d+ s left$/);
  await expect(card.getByRole("button", { name: "Not here yet" })).toBeHidden();
  const first = play("D.Prescott incomplete to J.Ferguson", -4);
  const second = play("D.Prescott sacked for -7 yards", -30);
  await panelSays({ tv_delay: 22, tv_sync: { ...sync, result: "waiting", scores: [first, second] } });
  await expect(plays.locator("b")).toHaveText([second.text, first.text]);
  await expect(plays.nth(1)).toContainText("4 s after");
  await plays.nth(1).click();
  await expectSet(request, { tv_pick: "0" });

  // The TV is ahead: nothing to hold back.
  await expect(card.locator("#tvNoteText")).toHaveText("Your TV is already ahead, so there's nothing to sync.");
  await expect(card.locator("#tvDelayVal")).toHaveText("Off");

  // Cancel, and 90 seconds with nothing new.
  await panelSays({ tv_sync: { ...sync, result: "waiting" } });
  await card.getByRole("button", { name: "Cancel" }).click();
  await expectSet(request, { tv_sync: "0" });
  await expect(go).toBeVisible();
  await expect(card.locator("#tvNote")).toBeHidden();
  await panelSays({ tv_sync: { ...sync, result: "none" } });
  await expect(card.locator("#tvNoteText")).toHaveText(nothing);
  // A drag that ends where it began can send no change (Firefox). The slider
  // holds still while it lasts and follows the panel again after it.
  await slider.dispatchEvent("pointerdown");
  await slider.evaluate((r) => { r.value = 12; r.dispatchEvent(new Event("input", { bubbles: true })); });
  await expect(card.locator("#tvDelayVal")).toHaveText("12 s");
  await panelSays({ tv_delay: 33, tv_sync: { ...sync, result: "set", matched: pass } });
  await expect(card.locator("#tvNoteWait")).toHaveText("Scores wait 33 seconds.");
  await expect(card.locator("#tvDelayVal")).toHaveText("12 s");
  await slider.dispatchEvent("pointerup");
  await expect(card.locator("#tvDelayVal")).toHaveText("33 s");
  await expect(slider).toHaveValue("33");
  await panelSays({ tv_delay: 40, tv_sync: { ...sync, result: "set", matched: pass } });
  await expect(card.locator("#tvDelayVal")).toHaveText("40 s");
  // A real drag still saves where it was let go.
  const track = await slider.boundingBox();
  await page.mouse.move(track.x + track.width * 0.44, track.y + track.height / 2);
  await page.mouse.down();
  await page.mouse.move(track.x + track.width + 20, track.y + track.height / 2, { steps: 4 });
  await page.mouse.up();
  await expectSet(request, { tv_delay: "90" });
  await expect(slider).toHaveValue("90");
  // Moved by hand after a tap that came to nothing: the line goes.
  await go.click();
  await panelSays({ tv_delay: 4, tv_sync: { ...sync, result: "none" } });
  await expect(card.locator("#tvDelayVal")).toHaveText("4 s");
  await expect(card.locator("#tvNoteText")).toHaveText(nothing);
  await card.getByRole("button", { name: "Wait 1 second more" }).click();
  await expectSet(request, { tv_delay: "5" });
  await expect(card.locator("#tvNote")).toBeHidden();
  // Moved by hand while synced, then Wrong play?: the page still says how it ended.
  const notHereYet = async () => {
    await card.getByRole("button", { name: "Wrong play?" }).click();
    await card.getByRole("button", { name: "Not here yet" }).click();
    await expect(card.locator("#tvCatch")).toBeVisible();
  };
  const synced = { ...sync, result: "set", matched: pass, plays: [pass, kick] };
  await panelSays({ tv_delay: 22, tv_sync: synced });
  await expect(card.locator("#tvDelayVal")).toHaveText("22 s");
  await card.getByRole("button", { name: "Wait 1 second more" }).click();
  await expect(card.locator("#tvDelayVal")).toHaveText("23 s");
  await notHereYet();
  await panelSays({ tv_sync: { ...sync, result: "waiting", scores: [first] } });
  await plays.first().click();
  await expect(card.locator("#tvNoteText")).toHaveText("Your TV is already ahead, so there's nothing to sync.");
  await panelSays({ tv_delay: 24, tv_sync: synced });
  await expect(card.locator("#tvDelayVal")).toHaveText("24 s");
  await card.getByRole("button", { name: "Wait 1 second more" }).click();
  await expect(card.locator("#tvDelayVal")).toHaveText("25 s");
  await notHereYet();
  await panelSays({ tv_sync: { ...sync, result: "none" } });
  await expect(card.locator("#tvNoteText")).toHaveText(nothing);
  // The same on a page opened after the tap.
  await panelSays({ tv_delay: 26, tv_sync: { ...synced, tap: 1765999000 } });
  await page.reload();
  await open(page, "teams/tv");
  await expect(card.locator("#tvDelayVal")).toHaveText("26 s");
  await notHereYet();
  await panelSays({ tv_sync: { ...sync, tap: 1765999000, result: "none" } });
  await expect(card.locator("#tvNoteText")).toHaveText(nothing);
  // A tap that never got to the panel doesn't make Home Assistant's next one this page's.
  await page.route("**/gameday/set*", (route) => route.abort());
  await go.click();
  await expect(page.locator("#toast")).toContainText("Device did not respond");
  await page.unroute("**/gameday/set*");
  await page.evaluate(() => { window.realNow = Date.now; const now = Date.now; Date.now = () => now() + 10000; });
  await panelSays({ tv_delay: 27, tv_sync: { ...sync, tap: 1765999500, result: "none" } });
  await expect(card.locator("#tvDelayVal")).toHaveText("27 s");
  await expect(card.locator("#tvNote")).toBeHidden();
  await page.evaluate(() => { Date.now = window.realNow; });
  // Two quick taps here are both this page's. The page's clock stands still for
  // them, so a slow machine can't make the second one late.
  await page.evaluate(() => { const at = Date.now(); Date.now = () => at; });
  await go.click();
  await expectSet(request, { tv_sync: "1" });
  // (Each answer has its own delay, to tell when the page has read it.)
  await panelSays({ tv_delay: 8, tv_sync: { ...sync, tap: 1766000000, result: "none" } });
  await expect(card.locator("#tvDelayVal")).toHaveText("8 s");
  await panelSays({ tv_delay: 6, tv_sync: { ...sync, tap: 1766000001, result: "none" } });
  await expect(card.locator("#tvDelayVal")).toHaveText("6 s");
  await expect(card.locator("#tvNoteText")).toHaveText(nothing);
  // The same from Home Assistant's button later on isn't this page's to answer.
  await page.evaluate(() => { const now = Date.now; Date.now = () => now() + 10000; });
  await panelSays({ tv_delay: 7, tv_sync: { ...sync, tap: 1766000100, result: "none" } });
  await expect(card.locator("#tvDelayVal")).toHaveText("7 s");
  await expect(card.locator("#tvNote")).toBeHidden();
  // A page opened later doesn't bring that up again.
  await page.reload();
  await open(page, "teams/tv");
  await expect(go).toBeVisible();
  await expect(card.locator("#tvNote")).toBeHidden();

  // Firmware from before it sends neither key.
  await reset(request, { tv_delay: null, tv_sync: null });
  await page.reload();
  await tab(page, "teams");
  await expect(page.locator("#row-teams-teamup")).toBeVisible();
  await expect(page.locator("#row-teams-tv")).toBeHidden();
});

test("sync with my TV: a tap from somewhere else, two in one second, and a play that ages under the keyboard", async ({ page, request }) => {
  const card = page.locator("#tvCard");
  const go = card.getByRole("button", { name: "My TV just showed it" });
  const nothing = "Nothing new came in. Try again after the next play.";
  const at = 1766000000;
  const sync = { tap: at, at: 0, away: "DAL", home: "NYG", scores: [] };
  const panelSays = async (state) => { await reset(request, state); await push(request); };
  // The page's clock, in seconds after the panel's tap.
  const clock = (s) => page.evaluate((ms) => { Date.now = () => ms; }, (at + s) * 1000);

  // Home Assistant's button starts a wait while the page is on Home, and it
  // ends there: nobody here asked, so the card has nothing to say about it.
  await reset(request, {});
  await page.goto("/");
  await settingsIn(page);
  await clock(5);
  await panelSays({ tv_sync: { ...sync, result: "waiting" } });
  await expect(page.locator("#tvAsk")).toHaveJSProperty("hidden", false);
  await panelSays({ tv_delay: 3, tv_sync: { ...sync, result: "none" } });
  await expect(page.locator("#tvAsk")).toHaveJSProperty("hidden", true);
  await open(page, "teams/tv");
  await expect(card.locator("#tvDelayVal")).toHaveText("3 s");
  await expect(card.locator("#tvNote")).toBeHidden();

  // A tap here in the same second as the last one: the panel's time for it is
  // the same. Home Assistant's a while later still isn't this page's.
  await page.route("**/gameday/set?*", (route) => route.fulfill({ status: 200, body: "OK" }));
  await go.click();
  await panelSays({ tv_delay: 4, tv_sync: { ...sync, result: "none" } });
  await expect(card.locator("#tvDelayVal")).toHaveText("4 s");
  await expect(card.locator("#tvNoteText")).toHaveText(nothing);
  await page.unroute("**/gameday/set?*");
  await clock(25);
  await panelSays({ tv_delay: 5, tv_sync: { ...sync, tap: at + 24, result: "none" } });
  await expect(card.locator("#tvDelayVal")).toHaveText("5 s");
  await expect(card.locator("#tvNote")).toBeHidden();

  // The newest play stops being new while the keyboard is on it, and keeps it.
  const row = card.locator("#tvPlays .tvplay").first();
  await panelSays({ tv_sync: { ...sync, tap: at + 24, result: "waiting", scores: [{ kind: "play", text: "D.Prescott incomplete to J.Ferguson", ago: -4, away: 0, home: 0, clock: "8:11 2nd", down: "", team: "" }] } });
  await expect(row).toContainText("just now");
  await row.focus();
  await clock(60);
  await expect(row).toContainText("4 s after");
  await expect(row).toBeFocused();
});

test("team records during games: at breaks by default, always and never, and older firmware", async ({ page, request }) => {
  const select = page.locator("#records");
  await reset(request);
  await page.goto("/");
  await settingsIn(page);
  await open(page, "display/records");
  await expect(page.getByRole("heading", { name: "Team records" })).toBeVisible();
  await expect(select).toHaveValue("breaks");
  await choose(select, "never");
  await expectSet(request, { records: "never" });
  expect((await deviceState(request)).records).toBe("never");
  await choose(select, "always");
  await expectSet(request, { records: "always" });
  expect((await deviceState(request)).records).toBe("always");
  // The panel keeps it: a reload reads it back.
  await page.reload();
  await open(page, "display/records");
  await expect(select).toHaveValue("always");
  // Firmware from before the setting sends no records key and shows them always.
  await reset(request, { records: null });
  await page.goto("/#display");
  await page.reload();
  await expect(page.locator("#row-display-celebrations")).toBeVisible();
  await expect(page.locator("#row-display-records")).toBeHidden();
});

test("pictures switches: field strip and win chance, by sport", async ({ page, request }) => {
  const sw = (name) => page.getByRole("switch", { name, exact: true });
  // Nothing picked yet: both, on; the score margin chart is gone.
  await reset(request, { favs: [{}, {}, {}, {}] });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/field");
  await expect(sw("Field strip")).toBeVisible();
  await expect(sw("Win chance")).toBeVisible();
  await expect(sw("Score margin")).toHaveCount(0);
  await expect(sw("Field strip")).toBeChecked();
  await sw("Field strip").click();
  await expectSet(request, { field: "0" });
  await expect(sw("Field strip")).not.toBeChecked();
  await sw("Win chance").click();
  await expectSet(request, { winbar: "0" });
  const st = await deviceState(request);
  expect([st.field, st.winbar]).toEqual([false, false]);

  // A football favorite: the strip and the win chance.
  await reset(request, { favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}] });
  await page.reload();
  await expect(sw("Field strip")).toBeVisible();
  await expect(sw("Win chance")).toBeVisible();

  // Hockey only: nothing to turn off, so no card (ESPN has no win chance for hockey).
  await reset(request, { favs: [{ l: "nhl", id: 25, abbr: "ANA", name: "Anaheim Ducks" }, {}, {}, {}] });
  await page.reload();
  await expect(page.getByRole("heading", { name: "Live pictures" })).toBeHidden();

  // Basketball: the win chance alone.
  await reset(request, { favs: [{ l: "nba", id: 25, abbr: "SA", name: "San Antonio Spurs" }, {}, {}, {}] });
  await page.reload();
  await expect(sw("Field strip")).toBeHidden();
  await expect(sw("Win chance")).toBeVisible();
});

test("situation switches: one per sport the panel follows, each posting its own key", async ({ page, request }) => {
  const sw = (name) => page.getByRole("switch", { name, exact: true });
  // Nothing picked yet: every sport's switch.
  await reset(request, { favs: [{}, {}, {}, {}] });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/line");
  await expect(sw("Down and distance")).toBeVisible();
  await expect(sw("Count and at-bat")).toBeVisible();
  await expect(sw("Match stats")).toBeVisible();

  // Yankees and Arsenal favorites: baseball and soccer, no football.
  await reset(request, {
    favs: [{ l: "mlb", id: 10, abbr: "NYY", name: "New York Yankees" }, { l: "epl", id: 359, abbr: "ARS", name: "Arsenal" }, {}, {}],
  });
  await page.reload();
  await expect(sw("Down and distance")).toBeHidden();
  await expect(sw("Count and at-bat")).toBeVisible();
  await expect(sw("Match stats")).toBeVisible();
  await sw("Count and at-bat").click();
  await expectSet(request, { count: "0" });
  await expect(sw("Count and at-bat")).not.toBeChecked();
  await expect(sw("Match stats")).toBeChecked();
  await sw("Match stats").click();
  await expectSet(request, { match: "0" });
  const st = await deviceState(request);
  expect([st.down, st.count, st.match]).toEqual([true, false, false]);

  // Hockey only: no situation line, so no situation switch; the leaders switch stays.
  await reset(request, { favs: [{ l: "nhl", id: 25, abbr: "ANA", name: "Anaheim Ducks" }, {}, {}, {}] });
  await page.reload();
  await open(page, "display/line");
  await expect(page.locator("#tickerCtls .ctl[data-sport]:visible")).toHaveCount(1);
  await expect(sw("Pre-game season leaders")).toBeVisible();
  await expect(sw("Last play")).toBeVisible();

  // Live games leagues picked by hand count too.
  await reset(request, { favs: [{ l: "nhl", id: 25, abbr: "ANA", name: "Anaheim Ducks" }, {}, {}, {}],
    live_auto: false, live: ["nhl", "mls"] });
  await page.reload();
  await expect(sw("Match stats")).toBeVisible();
  await expect(sw("Down and distance")).toBeHidden();
});

test("the picker adds a team from another sport", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await openLeague(page, "nhl");
  await expect(page.locator(".tabs button.on")).toHaveText("NHL");
  await expect(page.locator("#tiles .tile")).toHaveCount(32);
  await page.locator("#tiles .tile", { hasText: "Anaheim Ducks" }).click();
  await expectSet(request, { favs: "nfl:6,nfl:34,ncaa:145,nhl:25" });
  await expect(page.locator("#tiles .tile", { hasText: "Anaheim Ducks" })).toHaveAttribute("aria-pressed", "true");
});

test("a golf tab finds golfers by name with ESPN's search and follows one", async ({ page, request }) => {
  await reset(request);
  const asked = [];
  const sports = [];
  await page.route("https://site.web.api.espn.com/apis/common/v3/search*", (route) => {
    const url = new URL(route.request().url());
    sports.push(url.searchParams.get("sport"));
    asked.push(url.searchParams.get("query"));
    // A full page from ESPN, some of them on a tour the panel doesn't follow
    if (url.searchParams.get("query") === "smith") return route.fulfill({ json: { items: Array.from({ length: 25 }, (_, i) =>
      ({ id: String(7000 + i), displayName: "Golfer Smith " + i, sport: "golf", league: i < 20 ? "pga" : "ntw" })) } });
    return route.fulfill({ json: { items: [
      { id: "9478", displayName: "Scottie Scheffler", sport: "golf", league: "pga" },
      { id: "3116147", displayName: "Ian Werner Scheffler", sport: "soccer", league: "club.friendly" },
    ] } });
  });
  // The page never looks a followed golfer up: the panel has the name.
  const lookups = [];
  await page.route("https://site.web.api.espn.com/apis/common/v3/sports/**", (route) => {
    lookups.push(route.request().url());
    return route.abort();
  });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await openLeague(page, "pga");
  await expect(page.locator("#q")).toHaveAttribute("placeholder", "Search golfers");
  await expect(page.locator("#tiles .hint")).toContainText("Search above for a golfer by name");
  await page.locator("#q").fill("schef");
  // Only golfers, with their tour; the soccer player of the same name is left out.
  await expect(page.locator("#tiles .tile")).toHaveCount(1);
  await expect(page.locator("#tiles .tile")).toContainText("Scottie Scheffler");
  await expect(page.locator("#tiles .tile")).toContainText("PGA Tour");
  expect(asked).toEqual(["schef"]);
  await expect(page.locator("#tiles .hint")).toHaveCount(0);
  await page.locator("#q").fill("smith");
  await expect(page.locator("#tiles .tile")).toHaveCount(20);
  await expect(page.locator("#tiles .hint")).toHaveText("More golfers match than ESPN sends at once. Type more of the name to find others.");
  await page.locator("#q").fill("schef");
  await expect(page.locator("#tiles .tile")).toHaveCount(1);
  // ESPN is asked for golfers only
  expect(sports.length).toBe(asked.length);
  expect(sports.every((s) => s === "golf")).toBe(true);
  await page.locator("#tiles .tile").click();
  // The name goes with the follow, and the panel reports it back.
  await expectSet(request, { favs: "nfl:6,nfl:34,ncaa:145,pga:9478:Scottie Scheffler" });
  await expect(page.locator("#tiles .tile")).toHaveAttribute("aria-pressed", "true");
  const golfer = (await deviceState(request)).favs[3];
  expect(golfer).toEqual({ l: "pga", id: 9478, name: "Scottie Scheffler", abbr: "Scheffler" });
  // Back on the Teams tab the golfer is listed by name.
  await page.locator("#close").click();
  await expect(page.locator("#favCtls .ctl.fav").last()).toContainText("Scottie Scheffler");
  await expect(page.locator("#favCtls .ctl.fav").last()).toContainText("PGA Tour golfer");
  // A move sends the refs alone; the panel keeps the name.
  await page.locator("#favCtls .ctl.fav").last().getByRole("button", { name: "Move up" }).click();
  await expectSet(request, { favs: "nfl:6,nfl:34,pga:9478,ncaa:145" });
  await expect(page.locator("#favCtls .ctl.fav").nth(2)).toContainText("Scottie Scheffler");
  // Reloaded, with nothing kept in this browser, the name still comes from the panel.
  await page.evaluate(() => localStorage.clear());
  await page.reload();
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await expect(page.locator("#favCtls .ctl.fav").nth(2)).toContainText("Scottie Scheffler");
  expect(lookups).toEqual([]);
  // A team tab's box searches teams again.
  await page.locator("#favAdd").click();
  await openLeague(page, "nhl");
  await expect(page.locator("#q")).toHaveAttribute("placeholder", "Search every team");
});

test("a golfer followed beside a team: no playlist chip, no sport row, no remote button", async ({ page, request }) => {
  await reset(request, {
    favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, { l: "pga", id: 9478, name: "Scottie Scheffler", abbr: "Scheffler" }],
    lists: [{ n: "Sunday", f: [] }], mode: 4,
  });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/favorites");
  await expect(page.locator("#favCtls .ctl.fav").last()).toContainText("Scottie Scheffler");
  await expect(page.locator("#favCtls .ctl.fav").last()).not.toContainText("remote button");
  await open(page, "teams/playlists");
  await expect(page.locator("#listCtls .plist").nth(0).locator(".pteams .chip")).toHaveText(["DAL"]);
  expect((await deviceState(request)).sports).toEqual([]);
});

test("the Golf leaderboard card picks its tours with chips", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  const row = page.locator('#cardList .xrow[data-card="golf"]');
  // On, with nothing to show until a tour is picked.
  await expect(row).toHaveClass(/\bwaiting\b/);
  await expect(row.locator(".card-hint")).toHaveText("Pick a tour below, or follow a golfer");
  await open(page, "display/turns");
  await row.locator(".xbtn").click();
  const chips = row.locator("#golfChips .chip");
  await expect(chips).toHaveText(["PGA Tour", "LPGA", "DP World Tour"]);
  await chips.nth(2).click();
  await expectSet(request, { leaderboards: "golf:eur" });
  await expect(chips.nth(2)).toHaveAttribute("aria-pressed", "true");
  await expect(row).not.toHaveClass(/\bwaiting\b/);
  // A second tour comes back in tour order; a tap takes one off.
  await chips.nth(0).click();
  await expectSet(request, { leaderboards: "golf:pga,eur" });
  await chips.nth(2).click();
  await expectSet(request, { leaderboards: "golf:pga" });
  await chips.nth(0).click();
  await expectSet(request, { leaderboards: "golf:" });
  await expect((await deviceState(request)).leaderboards).toBe("golf:");
  // Taken off and put back with no tour on, the card starts with the PGA Tour.
  await page.getByRole("button", { name: "Remove Golf leaderboard" }).click();
  await expectSet(request, { cards: "golf:0" });
  expect((await deviceState(request)).leaderboards).toBe("golf:");
  await open(page, "display/turns");
  await page.locator("#cardAdd").click();
  await page.getByRole("button", { name: "Add Golf leaderboard" }).click();
  await expectSet(request, { cards: "golf:1", leaderboards: "golf:pga" });
  expect((await deviceState(request)).leaderboards).toBe("golf:pga");
  // The chips are the tours the panel names, whatever the page's own table has.
  await reset(request, { lbleagues: [{ key: "pga", name: "PGA TOUR", sport: "golf" }, { key: "f1", name: "Formula 1", sport: "racing" }] });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/turns");
  await page.locator('#cardList .xrow[data-card="golf"] .xbtn').click();
  await expect(page.locator("#golfChips .chip")).toHaveText(["PGA TOUR"]);
  // Firmware from before the setting has no chips.
  await reset(request, { lbleagues: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/turns");
  await page.locator('#cardList .xrow[data-card="golf"] .xbtn').click();
  await expect(page.locator("#golfBox")).toBeHidden();
});

test("other sports show their situation line and no timeout pips", async ({ page, request }) => {
  const mlb = {
    s: "IN", l: "mlb", sport: 1, ta: "NYY", ti: 10, ts: 3, oa: "TOR", oi: 14, os: 2, p: 0, tt: 0, ot: 0,
    c: "Bot 7th", sit: "2-1", outs: 2, bases: 5, d: "", k: "", tc: "0C2340", oc: "134A8E", id: "401800001",
  };
  await reset(request, { game: mlb, next: [] });
  await page.goto("/");
  await expect(page.locator("#gstate")).toHaveText("LIVE");
  await expect(page.locator("#clock")).toHaveText("Bot 7th");
  await expect(page.locator("#down")).toHaveText("2-1, 2 outs");
  await expect(page.locator("#tA .pips")).toBeHidden();
  await expect(page.locator("#tB .pips")).toBeHidden();

  const nhl = { ...mlb, l: "nhl", sport: 3, ta: "ANA", ti: 25, oa: "LA", oi: 8, c: "12:04 - 2nd", sit: "Series tied 2-2", outs: -1 };
  await reset(request, { game: nhl, next: [] });
  await page.reload();
  await expect(page.locator("#down")).toHaveText("Series tied 2-2");
});

test("a splash shows for a few seconds, then is gone for screen readers too", async ({ page, request }) => {
  await reset(request, { splash: "TOUCHDOWN DAL" });
  await page.goto("/");
  await expect(page.locator("#splash")).toBeVisible();
  await expect(page.locator("#splash")).toHaveText("TOUCHDOWN DAL");
  // Hidden with visibility, not only faded out, so it leaves the accessibility tree.
  await expect(page.locator("#splash")).toBeHidden({ timeout: 6000 });
  await expect(page.getByText("TOUCHDOWN DAL")).toBeHidden();
});

test("a team the panel never put on a button doesn't say it's there", async ({ page, request }) => {
  await reset(request, { favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}] }, ["set"]);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/remote");
  await toastLog(page);
  const btn = page.locator("#remoteBtns .rbtn").nth(1);
  await btn.locator("select").first().selectOption("pick:nfl");
  await btn.locator("select.rteam").selectOption("nfl:21");
  // The old page toasted the team as the post went out, before the failure.
  await expect(page.locator("#toast")).toHaveText(FAILED);
  expect(await page.evaluate(() => window.toastLog)).toEqual([FAILED]);
});

test("timezone follows the browser", async ({ page, request }) => {
  await reset(request, { tz: 0, tz_name: "US Eastern", tz_auto: true });
  await page.goto("/");
  await tab(page, "device");
  await expectSet(request, { tz: "1" }); // the browser is pinned to America/Chicago
  await expect(page.locator("#toast")).toHaveText("Timezone set to US Central from this browser");
  await open(page, "device/time");
  await expect(page.locator("#tzline")).toContainText("US Central · set from this browser");
});

test("a timezone picked by hand stays, until the browser's is followed again", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/time");
  await expect(page.locator("#tzline")).toContainText("US Central · set from this browser");
  // A button, so the keyboard reaches it.
  await page.locator("#tzline").getByRole("button", { name: "choose manually" }).focus();
  await page.keyboard.press("Enter");
  await expect(page.locator("#tzpick")).toBeVisible();
  await page.locator("#tzsel").selectOption({ label: "US Pacific" });
  await expectSet(request, { tzauto: "0", tz: "4" });
  await expect(page.locator("#tzline")).toContainText("US Pacific · chosen by hand");

  // The re-read after the tap updates the line in place, so focus stays on the button.
  await page.locator("#tzline").getByRole("button", { name: "follow this browser (US Central)" }).focus();
  await page.keyboard.press("Enter");
  await expectSet(request, { tzauto: "1" });
  await expect(page.locator("#tzline")).toContainText("· set from this browser");
  await expect(page.locator("#tzline").getByRole("button", { name: "choose manually" })).toBeFocused();
});

// Chromium reports both by their older names, America/Indianapolis and
// America/Louisville.
for (const [city, timezoneId] of [["Indianapolis", "America/Indiana/Indianapolis"], ["Louisville", "America/Kentucky/Louisville"]]) {
  test.describe(`in ${city}`, () => {
    test.use({ timezoneId });
    test("a browser zone with an older name still sets the panel's zone", async ({ page, request }) => {
      await reset(request);  // US Central, following the browser
      await page.goto("/");
      await expectSet(request, { tz: "0" });
      await expect(page.locator("#toast")).toHaveText("Timezone set to US Eastern from this browser");
    });
  });
}

// British Columbia stopped changing its clocks in 2026, so US Pacific is an hour off all winter.
test.describe("in Vancouver", () => {
  test.use({ timezoneId: "America/Vancouver" });
  test("the panel gets British Columbia's own zone", async ({ page, request }) => {
    await reset(request);  // US Central, following the browser
    await page.goto("/");
    await expectSet(request, { tz: "14" });
    await expect(page.locator("#toast")).toHaveText("Timezone set to British Columbia and Yukon from this browser");
    await expect(page.locator("#toast")).toBeVisible();
    await page.goto("/#device/time");
    await expect(page.locator("#tzline")).toBeVisible();
    await expect(page.locator("#tzline")).toContainText("British Columbia and Yukon · set from this browser");
    await page.getByRole("button", { name: "choose manually" }).click();
    await expect(page.locator("#tzsel")).toBeVisible();
    await expect(page.locator("#tzsel option", { hasText: /British Columbia|Alberta|Manitoba/ })).toHaveText(["British Columbia and Yukon", "Alberta and Saskatchewan", "Manitoba"]);
  });
});

test.describe("in New York", () => {
  test.use({ timezoneId: "America/New_York" });
  test("a browser zone the panel never got isn't called set, and goes again once the panel answers", async ({ page, request }) => {
    await reset(request);  // US Central, following the browser
    await page.clock.install();
    let refused = 0;
    await page.route("**/gameday/set?*", (route) => { refused++; return route.fulfill({ status: 500, body: "" }); });
    let reads = 0;
    page.on("requestfinished", (r) => { if (new URL(r.url()).pathname === "/gameday/state") reads++; });
    // A state read the test asks for: the panel's board update, then the
    // page's 150 ms wait, run 50 ms at a time as the event may land late.
    const read = async () => {
      const n = reads;
      await push(request);
      await expect.poll(async () => { await page.clock.runFor(50); return reads; }).toBeGreaterThan(n);
    };
    // The zone goes out on the first read, so the toast log starts with the page.
    await page.addInitScript(() => document.addEventListener("DOMContentLoaded", () => {
      window.toastLog = [];
      new MutationObserver(() => window.toastLog.push(document.querySelector("#toast").textContent))
        .observe(document.querySelector("#toast"), { childList: true });
    }));
    await page.goto("/");
    // The old page toasted the zone as the post went out, before the failure.
    await expect(page.locator("#toast")).toHaveText(FAILED);
    await expect.poll(() => refused).toBe(2);  // the post and its one retry
    // From here only the test moves the clock. Three reads inside the 5 s
    // wait send nothing.
    await stopClock(page);
    for (let i = 0; i < 3; i++) await read();
    expect(refused).toBe(2);
    expect(await page.evaluate(() => window.toastLog)).toEqual([FAILED]);
    // Past the wait, the next read sends it again, and this time it says so.
    await page.unroute("**/gameday/set?*");
    await page.clock.runFor(5000);
    await read();
    await expectSet(request, { tz: "0" });
    await expect(page.locator("#toast")).toHaveText("Timezone set to US Eastern from this browser");
    expect((await deviceState(request)).tz_name).toBe("US Eastern");
  });
});

test("the panel picker posts the new layout", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/size");
  await expect(page.locator("#panels .panelpick.on")).toHaveAttribute("data-cols", "2");
  await expect(page.locator("#panels .panelpick.on")).toHaveText("128x64");
  await expect(page.locator("#matrixCard .cbody > p.hint").last()).toHaveText(
    "Two 64x64 side by side count as 128x64. Changing it restarts the panel.");
  await page.locator('#panels .panelpick[data-cols="1"]').click();
  await expectSet(request, { panels: "1" });
  await expect(page.locator("#toast")).toHaveText("Restarting as 64x64");
  await expect(page.locator('#panels .panelpick[data-cols="2"]')).toBeDisabled();
});

test("a panel size the panel never got doesn't say it's restarting, and can be picked again", async ({ page, request }) => {
  await reset(request, { panels: 2 }, ["set"]);
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  await open(page, "device/size");
  await toastLog(page);
  const one = page.locator('#panels .panelpick[data-cols="1"]');
  await one.click();
  // One tap is enough while it waits for the answer
  await expect(one).toBeDisabled();
  await expect(page.locator("#toast")).toHaveText(FAILED);
  expect(await page.evaluate(() => window.toastLog)).toEqual([FAILED]);
  await expect(page.locator("#pane-device")).toBeVisible();
  await expect(page.locator("#panels .panelpick:disabled")).toHaveCount(0);
  await expect(page.locator('#panels .panelpick[data-cols="2"]')).toHaveAttribute("aria-pressed", "true");

  await reset(request, { panels: 2 });
  await one.click();
  await expectSet(request, { panels: "1" });
  await expect(page.locator("#toast")).toHaveText("Restarting as 64x64");
  await tab(page, "board");
  await expect(page.locator("#gone")).toHaveText(/^Restarting as 64x64/);
});

// A 128x64 owner sees no 64x64, bigger size or Serpentine wording anywhere
// until the Panel size row is opened, and a panel set to 64x64 gets the hints.
const visibleText = (page) => page.evaluate(() => document.body.innerText);
const everyTab = ["board", "teams", "display", "device"];

// The page keeps the apps' map: Home, Teams, (Pictures,) Display, Device, and
// Display in the apps' four groups, with what was Customize folded in.
test("Display is one short list in the order of a game day, and the banner is on Home", async ({ page, request }) => {
  await reset(request, { fxlists: [{ n: "Party", shuffle: false, fx: [{ e: "Matrix", p: "Default", s: 128, i: 128, w: 15 }] }] });
  await page.goto("/");
  await expect(page.locator(".tabbar [role=tab]:not([hidden])")).toHaveText(["Home", "Teams", "Display", "Device"]);
  await expect(page.locator("#tab-customize")).toHaveCount(0);
  await open(page, "board/message");
  await expect(page.locator("#pane-board #sayCard")).toBeVisible();
  await tab(page, "display");
  const list = page.locator("#list-display");
  await expect(list.locator("h2:visible")).toHaveText(["Before a game", "During a game", "Between games", "At night", "The other screens"]);
  await expect(list.locator(".row:visible .rn")).toHaveText(["Turn on for the game",
    "Games at once", "Line at the bottom", "Field and win chance", "What did I miss?", "Team records", "Celebrations",
    "After the final", "What takes turns", "Message between games", "Pictures", "Countdown to a day",
    "Night schedule", "Clock", "Weather", "Flights", "Effects", "Smart board"]);
  await open(page, "display/line");
  await expect(page.getByRole("slider", { name: "Speed", exact: true })).toBeVisible();
  // When the pictures play is only for a panel with a picture library.
  await expect(page.locator("#whenGroup")).toBeHidden();
});

test("a 128x64 panel shows no 64x64 or bigger size wording until Panel size is opened", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  for (const t of everyTab) {
    await tab(page, t);
    await expect(page.locator("#pane-" + t)).toBeVisible();
    const text = await visibleText(page);
    for (const w of ["64x64", "192x64", "256x64", "128x128", "Serpentine", "Layout", "One game, full screen", "Game + other scores"]) expect(text, "tab " + t).not.toContain(w);
  }
  await expect(page.locator("#row-device-size .rn")).toHaveText("Panel size");
  await expect(page.locator("#row-device-size .rv")).toHaveText("128x64");
  await expect(page.locator(".only64")).toHaveCount(2);
  for (const n of await page.locator(".only64").all()) await expect(n).toBeHidden();

  // Opened: five tiles and no new rows.
  await open(page, "device/size");
  const body = page.locator("#matrixCard .cbody");
  await expect(page.locator("#page-device-size > .say").first()).toHaveText("Only change this if you built your own panel.");
  await expect(body.locator("#panels .panelpick")).toHaveText(["128x64", "64x64", "192x64", "256x64", "128x128"]);
  await expect(page.locator("#bigRows")).toBeHidden();
  await expect(body.locator(".hint").last()).toHaveText("Two 64x64 side by side count as 128x64. Changing it restarts the panel.");
});

// Two 128x64 panels one above the other. Layout and Serpentine show
// under the tiles, each change posted on its own and restarting the panel.
test("a 128x128 panel picks its Layout and Serpentine", async ({ page, request }) => {
  await reset(request, { panels: 2, rows: 2 });
  await page.goto("/");
  await tab(page, "device");
  await expect(page.locator("#row-device-size .rv")).toHaveText("128x128");
  await open(page, "device/size");
  await expect(page.locator("#panels .panelpick.on")).toHaveText("128x128");
  for (const n of await page.locator(".only64").all()) await expect(n).toBeHidden();
  const shows = page.getByRole("radiogroup", { name: "Layout", exact: true });
  await expect(shows.getByRole("radio")).toHaveText(["One game, full screen", "Game + other scores"]);
  await expect(shows.getByRole("radio", { checked: true })).toHaveText("One game, full screen");
  const serp = page.getByRole("switch", { name: "Serpentine" });
  await expect(serp).not.toBeChecked();
  await expect(page.locator("#serpRow small")).toHaveText("Turn on if one panel is mounted upside down because the HUB75 cable between them is short.");
  await expect(page.locator("#panelsHint")).toHaveText("Two 64x64 side by side count as 128x64. Changing any of these restarts the panel.");

  await shows.getByRole("radio", { name: "Game + other scores" }).click();
  await expectSet(request, { big: "scores" });
  await expect(page.locator("#toast")).toHaveText("Restarting to show Game + other scores");
  await tab(page, "board");
  await expect(page.locator("#gone")).toHaveText(/^Restarting to show Game \+ other scores/);
  expect(await sets(request)).toEqual([{ big: "scores" }]);

  await reset(request, { panels: 2, rows: 2 });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/size");
  await serp.click();
  await expectSet(request, { serpentine: "1" });
  await expect(page.locator("#toast")).toHaveText("Restarting with Serpentine on");
  // Every choice waits for the panel to come back.
  await expect(page.locator("#matrixCard .panelpick:disabled")).toHaveCount(7);
  await expect(page.locator("#serpSw")).toBeDisabled();
});

// Two 128x64 panels side by side: one row, so no Serpentine.
test("a 256x64 panel shows Layout without Serpentine, and a tile changes the size", async ({ page, request }) => {
  await reset(request, { panels: 4, rows: 1, big: "scores" });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/size");
  await expect(page.locator("#row-device-size .rv")).toHaveText("256x64");
  await open(page, "device/size");
  await expect(page.locator("#panels .panelpick.on")).toHaveText("256x64");
  await expect(page.getByRole("radiogroup", { name: "Layout", exact: true }).getByRole("radio", { checked: true }))
    .toHaveText("Game + other scores");
  await expect(page.locator("#serpRow")).toBeHidden();
  await expect(page.getByText("Serpentine")).toBeHidden();
  await page.getByRole("button", { name: "128x128", exact: true }).click();
  await expectSet(request, { panels: "2x2" });
  await expect(page.locator("#toast")).toHaveText("Restarting as 128x128");
});

// Three 64x64 panels in a row: the game and a column of other scores
// always, so neither Layout nor Serpentine shows.
test("a 192x64 panel has its own tile and no Layout, and a tile changes the size", async ({ page, request }) => {
  await reset(request, { panels: 3, rows: 1, big: "game" });
  await page.goto("/");
  await tab(page, "device");
  await expect(page.locator("#row-device-size .rv")).toHaveText("192x64");
  await open(page, "device/size");
  await expect(page.locator("#panels .panelpick.on")).toHaveText("192x64");
  await expect(page.locator("#panels .panelpick.on")).toHaveAttribute("data-cols", "3");
  await expect(page.locator("#bigRows")).toBeHidden();
  await expect(page.locator("#panelsHint")).toHaveText("Two 64x64 side by side count as 128x64. Changing it restarts the panel.");
  await page.getByRole("button", { name: "256x64", exact: true }).click();
  await expectSet(request, { panels: "4" });
  await expect(page.locator("#toast")).toHaveText("Restarting as 256x64");
  expect(await sets(request)).toEqual([{ panels: "4" }]);

  await reset(request, { panels: 2, rows: 1 });
  await page.goto("/");
  await open(page, "device/size");
  await page.getByRole("button", { name: "192x64", exact: true }).click();
  await expectSet(request, { panels: "3" });
  await expect(page.locator("#toast")).toHaveText("Restarting as 192x64");
  await expect(page.locator("#gone")).toHaveText(/^Restarting as 192x64/);
});

// The panel answers a set before it saves, and a layout save that fails
// skips the restart. The page reads the state back and says so, instead of
// waiting 5 minutes for a restart that never comes.
test("a Panel size change the panel didn't save says so and can be made again", async ({ page, request }) => {
  await reset(request, { panels: 2, rows: 2 }, ["nosave"]);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/size");
  await toastLog(page);
  await page.getByRole("switch", { name: "Serpentine" }).click();
  await expectSet(request, { serpentine: "1" });
  const NOT_SAVED = "The panel didn't save that change, so it isn't restarting. Try again.";
  await expect(page.locator("#toast")).toHaveText(NOT_SAVED, { timeout: 15000 });
  expect(await page.evaluate(() => window.toastLog)).toEqual(["Restarting with Serpentine on", NOT_SAVED]);
  await expect(page.locator("#gone")).toBeHidden();
  await tab(page, "device");
  await open(page, "device/size");
  await expect(page.getByRole("switch", { name: "Serpentine" })).toBeEnabled();
  await expect(page.getByRole("switch", { name: "Serpentine" })).not.toBeChecked();
  await expect(page.locator("#matrixCard .panelpick:disabled")).toHaveCount(0);
});

// A save that failed on a panel that restarts anyway (the restart was already
// under way): the page reloads, and the first state after it says the change
// isn't there.
test("a Panel size change the panel restarted without says so after the reload", async ({ page, request }) => {
  await reset(request, { panels: 2, rows: 1 }, ["nosave_restart"]);
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  await open(page, "device/size");
  await page.getByRole("button", { name: "128x128", exact: true }).click();
  await expectSet(request, { panels: "2x2" });
  await expect(page.locator("#toast")).toHaveText("Restarting as 128x128");
  await expect(page.locator("#toast")).toHaveText("The panel restarted without that change. Try again.", { timeout: 20000 });
  await expect(page.locator("#gone")).toBeHidden();
  await tab(page, "device");
  await expect(page.locator("#row-device-size .rv")).toHaveText("128x64");
  // Read once: another reload says nothing.
  await page.reload();
  await tab(page, "device");
  await expect(page.locator("#row-device-size .rv")).toHaveText("128x64");
  await expect(page.locator("#toast")).not.toHaveText(/restarted without/);
});

// A change that did save keeps waiting for the restart: the page reads the
// state back once, sees the change, and only probes the restart after that.
// Counted in the order the requests come, not timed.
test("a Panel size change the panel saved keeps waiting for the restart", async ({ page, request }) => {
  await reset(request, { panels: 2, rows: 2 });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/size");
  await toastLog(page);
  const order = [];
  let on = false;
  page.on("request", (r) => {
    const path = new URL(r.url()).pathname;
    if (on && (path === "/gameday/state" || path === "/update/Firmware")) order.push(path === "/gameday/state" ? "state" : "probe");
  });
  on = true;
  await page.getByRole("radio", { name: "Game + other scores" }).click();
  await expectSet(request, { big: "scores" });
  // From the first probe of the restart on: the read back, then two more
  // probes after it. (A state read before the first probe is the page's
  // usual read after a set.)
  const waiting = () => (order.includes("probe") ? order.slice(order.indexOf("probe")) : []);
  const probesAfterRead = () => (waiting().includes("state") ? waiting().slice(waiting().indexOf("state") + 1).filter((x) => x === "probe").length : 0);
  await expect.poll(probesAfterRead, { timeout: 20000 }).toBeGreaterThan(1);
  expect(waiting().filter((x) => x === "state")).toHaveLength(1);
  await tab(page, "board");
  await expect(page.locator("#gone")).toHaveText(/^Restarting to show Game \+ other scores/);
  expect(await page.evaluate(() => window.toastLog)).toEqual(["Restarting to show Game + other scores"]);
});

test("Log detail under Diagnostics shows the panel's log level and posts a new one to Log Level", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/diagnostics");
  const level = page.getByRole("combobox", { name: "Log detail" });
  await expect(level).toHaveValue("INFO");
  await expect(level.locator("option")).toHaveText(["NONE", "ERROR", "WARN", "INFO", "DEBUG"]);

  await level.selectOption("DEBUG");
  await expect.poll(() => entityPosts(request)).toEqual([{ path: "/select/Log%20Level/set", q: { option: "DEBUG" } }]);
  // The panel sends the new level back, and the page keeps it.
  await expect(level).toHaveValue("DEBUG");

  // Home Assistant turning it down shows here too.
  await request.post("/select/Log%20Level/set?option=WARN");
  await expect(level).toHaveValue("WARN");
});

test("moving Ticker speed posts the new speed to Scroll Speed", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/line");
  const speed = page.getByRole("slider", { name: "Speed", exact: true });
  await expect(speed).toHaveValue("10");
  await expect(speed).toHaveAttribute("min", "1");
  await expect(speed).toHaveAttribute("max", "20");

  await speed.fill("15");
  await speed.dispatchEvent("change");
  await expect.poll(() => entityPosts(request)).toContainEqual({ path: "/number/Scroll%20Speed/set", q: { value: "15" } });
  await expect(speed).toHaveValue("15");
  // The settings backup's speed is that entity, so it follows.
  expect((await (await request.get("/gameday/settings")).json()).speed).toBe(15);

  // A speed set elsewhere moves the slider.
  await request.post("/number/Scroll%20Speed/set?value=4");
  await expect(speed).toHaveValue("4");
});

test("a panel set to 64x64 shows the row as 64x64 and the 64x64 hints", async ({ page, request }) => {
  await reset(request, { panels: 1 });
  await page.goto("/");
  await tab(page, "device");
  await expect(page.locator("#row-device-size .rv")).toHaveText("64x64");
  await tab(page, "display");
  await open(page, "display/field");
  await expect(page.locator("#vizCard .hint")).toHaveText("On a single 64x64 panel, only the win chance chart shows, at halftime and the final.");
  await open(page, "display/records");
  await expect(page.getByText("Not on a single 64x64 panel.")).toBeVisible();

  // Picking 128x64 from the opened row restarts it the other way.
  await tab(page, "device");
  await open(page, "device/size");
  await expect(page.getByRole("button", { name: "64x64", exact: true })).toHaveAttribute("aria-pressed", "true");
  await page.getByRole("button", { name: "128x64", exact: true }).click();
  await expectSet(request, { panels: "2" });
  await expect(page.locator("#toast")).toHaveText("Restarting as 128x64");
});

test("the device box shows what the panel downloaded from ESPN", async ({ page, request }) => {
  await reset(request, { espn_kb: 850, espn_reads: 1 });
  await page.goto("/");
  await open(page, "device/diagnostics");
  await expect(page.locator("#espnData")).toHaveText("850 KB in 1 read");

  await reset(request, { espn_kb: 14321, espn_reads: 1260 });
  await page.reload();
  await expect(page.locator("#espnData")).toHaveText("14.3 MB in 1260 reads");

  // Firmware from before the counter sends neither field.
  await reset(request, { espn_kb: null, espn_reads: null });
  await page.reload();
  await tab(page, "board");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await open(page, "device/diagnostics");
  await expect(page.locator("#espnData")).toHaveText("");
});

test("diagnostics say why the panel restarted and how it is doing", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/diagnostics");
  await expect(page.locator("#health")).toBeVisible();
  await expect(page.locator("#hStart")).toHaveText("Restart, 2 h 1 min ago");
  await expect(page.locator("#hBoots")).toHaveText("2nd start since the power came on");
  await expect(page.locator("#hFault")).toHaveText("Crash, 1 d 1 h ago");
  await expect(page.locator("#hHeap")).toHaveText("143 KiB, largest piece 40 KiB");
  await expect(page.locator("#hEspn")).toHaveText("OK, 9 s ago");
  await expect(page.locator("#hFw")).toHaveText("1.5.4 stable, built Oct 17, 8:01 PM");
  // The Wi-Fi object, when there is one, fills in the signal.
  await expect(page.locator("#rssi")).toHaveText("-61 dBm");
  await expect(page.locator("#psram")).toHaveText("4101 KiB");

  // Pulled power: this start is the power coming on, nothing went wrong
  // since, and ESPN didn't answer the last read. No Wi-Fi object, so the
  // signal comes from the health block.
  const h = (await deviceState(request)).health;
  await reset(request, {
    health: { ...h, start: "power", boots: 1, up: 45, fault: undefined, fault_ago: undefined, rssi: undefined,
              espn: 0, espn_ago: 130, channel: "beta" },
    wifi: null,
  });
  await page.reload();
  await expect(page.locator("#hStart")).toHaveText("Power on, 45 s ago");
  await expect(page.locator("#hBoots")).toHaveText("");
  await expect(page.locator("#hFault")).toHaveText("None");
  await expect(page.locator("#hEspn")).toHaveText("No answer, 2 min ago");
  await expect(page.locator("#hFw")).toHaveText("1.5.4 beta, built Oct 17, 8:01 PM");
  await expect(page.locator("#rssi")).toHaveText("Not connected");

  // A brownout whose time isn't known, before the first ESPN read.
  await reset(request, {
    health: { ...h, start: "brownout", fault: "brownout", fault_ago: undefined, espn: undefined, espn_ago: undefined },
  });
  await page.reload();
  await expect(page.locator("#hStart")).toHaveText("Power dip (brownout), 2 h 1 min ago");
  await expect(page.locator("#hFault")).toHaveText("Power dip (brownout)");
  await expect(page.locator("#hEspn")).toHaveText("None yet");

  // Firmware from before the health block.
  await reset(request, { health: null });
  await page.reload();
  await tab(page, "board");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await expect(page.locator("#health")).toBeHidden();
});

test("a warm panel or one whose power dipped says so, with nothing to press", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await open(page, "device/diagnostics");
  await expect(page.locator("#hTemp")).toHaveText("47 C");
  await expect(page.locator("#hPower")).toHaveText("0");
  await expect(page.locator("#guard")).toBeHidden();

  const h = (await deviceState(request)).health;
  await reset(request, { health: { ...h, temp: 78.4, heat: 1 } });
  await page.reload();
  await tab(page, "board");
  await expect(page.locator("#guard")).toBeVisible();
  await expect(page.locator("#guardName")).toHaveText("Running warm");
  await expect(page.locator("#guardText")).toContainText("Keep it out of direct sun");
  await expect(page.locator("#guard button")).toHaveCount(0);
  await open(page, "device/diagnostics");
  await expect(page.locator("#hTemp")).toHaveText("78 C, running warm");

  // The plug wins over the thermometer while both are up.
  await reset(request, { health: { ...h, heat: 1, brownouts: 3, power: "dipped" } });
  await page.reload();
  await tab(page, "board");
  await expect(page.locator("#guardName")).toHaveText("Power dipped");
  await expect(page.locator("#guardText")).toContainText("not a phone charger or a USB port");
  await expect(page.locator("#guard button")).toHaveCount(0);
  await open(page, "device/diagnostics");
  await expect(page.locator("#hPower")).toHaveText("3, one at this start");

  // Settled after the dip: the bar goes, the count stays.
  await reset(request, { health: { ...h, brownouts: 3, power: "ok" } });
  await page.reload();
  await expect(page.locator("#guard")).toBeHidden();
  await expect(page.locator("#hPower")).toHaveText("3");

  // Before the first temperature reading there is no temperature row.
  await reset(request, { health: { ...h, temp: undefined } });
  await page.reload();
  await expect(page.locator("#hPower")).toHaveText("0");
  await expect(page.locator("#hTempRow")).toBeHidden();

  // Firmware from before the guard sends none of its keys.
  await reset(request, { health: { ...h, temp: undefined, heat: undefined, brownouts: undefined, power: undefined } });
  await page.reload();
  await expect(page.locator("#hFault")).toHaveText("Crash, 1 d 1 h ago");
  await expect(page.locator("#hPowerRow")).toBeHidden();
  await expect(page.locator("#guard")).toBeHidden();
});

test("a panel that couldn't verify a server says which, and what it did", async ({ page, request }) => {
  await reset(request, { unverified: undefined });
  await page.goto("/");
  await expect(page.locator("#hTemp")).toHaveText("47 C");
  await expect(page.locator("#trust")).toBeHidden();

  await reset(request, { unverified: ["scores", "logos", "forecast"] });
  await page.reload();
  await expect(page.locator("#trustName")).toHaveText("Couldn't verify where the scores, logos and forecast come from");
  await expect(page.locator("#trustText")).toHaveText("They still show, but the panel can't be sure they're real.");
  await expect(page.locator("#trust")).toBeVisible();
  await expect(page.locator("#trust a")).toHaveAttribute("href", /troubleshooting\/#the-device-page-says-it-couldnt-verify-a-server$/);

  await reset(request, { unverified: ["forecast"] });
  await page.reload();
  await expect(page.locator("#trustName")).toHaveText("Couldn't verify where the forecast comes from");

  await reset(request, { unverified: ["scores", "updates"], update_check: "failed" });
  await page.reload();
  await expect(page.locator("#trustName")).toHaveText("Couldn't verify where the scores come from");
  await expect(page.locator("#trustText")).toContainText("It won't install an update from a server it can't verify.");

  await reset(request, { unverified: ["updates"], update_check: "failed" });
  await page.reload();
  await expect(page.locator("#trustName")).toHaveText("Couldn't verify the update server");
  await expect(page.locator("#trustText")).toHaveText("It won't install an update from a server it can't verify.");
});

test("a panel with no time says it refused to take it from a server it couldn't verify", async ({ page, request }) => {
  const NAME = "Couldn't verify where the time comes from";
  const WHY = "The panel needs the time before it can show scores. No time server has answered, and it won't take the time from a server it can't verify.";
  await reset(request, { unverified: ["clock"] });
  await page.goto("/");
  await expect(page.locator("#trustName")).toHaveText(NAME);
  await expect(page.locator("#trustText")).toHaveText(WHY);
  await expect(page.locator("#trust a")).toBeVisible();

  await reset(request, { unverified: ["clock", "updates"] });
  await page.reload();
  await expect(page.locator("#trustName")).toHaveText(NAME);
  await expect(page.locator("#trustText")).toHaveText(WHY + " It won't install an update from a server it can't verify.");

  // The clock is set: the panel leaves the word out
  await reset(request, { unverified: ["updates"] });
  await page.reload();
  await expect(page.locator("#trustName")).toHaveText("Couldn't verify the update server");
});

test("a panel that couldn't add its picture storage says so, and what tries again", async ({ page, request }) => {
  await reset(request, { storage_move: undefined });
  await page.goto("/");
  await expect(page.locator("#hTemp")).toHaveText("47 C");
  await expect(page.locator("#noStore")).toBeHidden();

  await reset(request, { storage_move: "restart" });
  await page.reload();
  await expect(page.locator("#noStore")).toBeVisible();
  await expect(page.locator("#noStore .name")).toHaveText("Picture storage wasn't added");
  await expect(page.locator("#noStoreText")).toContainText("unplug the panel and plug it back in. It tries again");

  await reset(request, { storage_move: "update" });
  await page.reload();
  await expect(page.locator("#noStore")).toBeVisible();
  await expect(page.locator("#noStoreText")).toContainText("It tries again after its next update.");
  await expect(page.locator("#noStoreText")).not.toContainText("Reboot");
});

test("Check for updates says so when the panel couldn't verify the update server", async ({ page, request }) => {
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "NO UPDATE", summary: "", release_url: "",
    value: "2026.10.0", current_version: "2026.10.0" };
  await reset(request, { unverified: undefined });
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: fw }));
  await page.goto("/");
  await tab(page, "device");
  await expect(page.locator("#fwText")).toHaveText("You're up to date, v2026.10.0");
  await reset(request, { update_check: "failed", unverified: ["updates"] });
  await open(page, "device/updates");
  await page.locator("#actions button").click();
  await expect(page.locator("#toast")).toHaveText("Couldn't verify the update server, so nothing was installed.", { timeout: 10000 });
  await expect(page.locator("#fwSub")).toContainText("Couldn't verify the update server, so nothing was installed.");
});

test("the firmware box says a check nobody tapped couldn't verify the update server", async ({ page, request }) => {
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "NO UPDATE", summary: "", release_url: "",
    value: "2026.10.0", current_version: "2026.10.0" };
  // The panel's own checks leave update_check out, refused or not.
  await reset(request, { unverified: ["updates"], update_check: undefined });
  let state = "NO UPDATE";
  await page.route("**/update/Firmware*", (route) => route.fulfill({ json: { ...fw, state } }));
  for (state of ["NO UPDATE", ""]) {
    await page.goto("/");
    await tab(page, "device");
    await expect(page.locator("#fwSub")).toContainText("Couldn't verify the update server, so nothing was installed.");
    await expect(page.locator("#fwText")).toHaveText("Firmware v2026.10.0");
  }
});

// The Device tab's saved network card, open, after a reset (wifi as in reset).
const netsCard = async (page, request, wifi) => {
  await reset(request, {}, [], wifi);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/wifi");
};

test("saved Wi-Fi networks are listed in order and one can be forgotten", async ({ page, request }) => {
  await netsCard(page, request);
  const rows = page.locator("#nets .ctl");
  await expect(page.locator("#netsCard")).toBeVisible();
  await expect(rows).toHaveCount(2);
  await expect(rows.nth(0).locator("label")).toContainText("Home");
  await expect(rows.nth(0).locator("label small")).toHaveText("Connected");
  await expect(rows.nth(1).locator("label")).toContainText("iPhone");
  await expect(page.locator("#netsEmpty")).toBeHidden();

  // Forget asks first; declining posts nothing, so the log ends with only the
  // forget said yes to.
  page.once("dialog", (d) => d.dismiss());
  await rows.nth(1).locator("button").click();
  const forgets = async () =>
    (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/wifi").map((p) => p.q);
  await expect(rows).toHaveCount(2);
  page.once("dialog", (d) => d.accept());
  await rows.nth(1).locator("button").click();
  await expect(rows).toHaveCount(1);
  expect(await forgets()).toEqual([{ forget: "iPhone" }]);
  await expect(rows.nth(0).locator("label")).toContainText("Home");

  // Forgetting the last one, which it's on, says it stays on it, and leaves the empty line.
  let asked = "";
  page.once("dialog", (d) => {
    asked = d.message();
    d.accept();
  });
  await rows.nth(0).locator("button").click();
  await expect(rows).toHaveCount(0);
  expect(asked).toContain("only saved network, so the panel stays on it");
  await expect(page.locator("#toast")).toContainText("Forgot Home. It's the only saved network");
  await expect(page.locator("#netsEmpty")).toBeVisible();
});

test("forgetting the network it's on names the next one and moves there", async ({ page, request }) => {
  await netsCard(page, request, [
    { ssid: "Home", connected: true },
    { ssid: "iPhone", connected: false },
  ]);
  const rows = page.locator("#nets .ctl");
  await expect(rows).toHaveCount(2);
  let asked = "";
  page.once("dialog", (d) => {
    asked = d.message();
    d.accept();
  });
  await rows.nth(0).locator("button").click();
  await expect.poll(() => asked).toBe("Forget Home? The panel moves to iPhone now.");
  await expect(page.locator("#toast")).toContainText("Forgot Home. Moving to iPhone now");
  await expect(rows).toHaveCount(1);
  await expect(rows.nth(0).locator("label small")).toHaveText("Connected");
});

test("forgetting the network it's on with more than one left names the next, with the rest as a fallback", async ({ page, request }) => {
  await netsCard(page, request, [
    { ssid: "Home", connected: true },
    { ssid: "iPhone", connected: false },
    { ssid: "Friend", connected: false },
  ]);
  const rows = page.locator("#nets .ctl");
  await expect(rows).toHaveCount(3);
  let asked = "";
  page.once("dialog", (d) => {
    asked = d.message();
    d.accept();
  });
  await rows.nth(0).locator("button").click();
  await expect.poll(() => asked).toBe("Forget Home? The panel moves to iPhone now, or another saved network if it can't see iPhone.");
  await expect(page.locator("#toast")).toContainText("Forgot Home. Moving to the next saved network now");
});

test("firmware without the saved network list keeps its section hidden", async ({ page, request }) => {
  await reset(request, {}, [], null);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#netsCard"));
});

// The saved network card and the Add network form. Each save waits on the
// page's own timers: 1.5 s for the panel's scan, then 5 s before the first
// read after a switch. So each case below is a test of its own, well inside
// the time a test gets on a busy machine; as one test they took 23 s with
// nothing else running.
const netForm = async (page, request, wifi) => {
  await netsCard(page, request, wifi);
  // The scans the open form asks for are checked in their own test.
  const posts = async () =>
    (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/wifi" && !p.q.scan);
  const add = async (name, pass) => {
    if (await page.locator("#netAdd").isVisible()) await page.locator("#netAdd").click();
    await page.locator("#netName").fill(name);
    await page.locator("#netPass").fill(pass);
    await page.locator("#netSave").click();
  };
  return { rows: page.locator("#nets .ctl"), msg: page.locator("#netMsg"), posts, add };
};

test("a network is added by name, checked on the page first, and saved behind the one it is on", async ({ page, request }) => {
  const { rows, msg, posts, add } = await netForm(page, request);
  await expect(rows).toHaveCount(2);

  // Checked on the page first: nothing is posted.
  await add("Lake", "short");
  await expect(msg).toHaveText("A Wi-Fi password is 8 to 63 characters.");
  await add("Home", "password1");
  await expect(msg).toHaveText("The panel is on Home now, so its password already works.");
  expect(await posts()).toEqual([]);

  // Out of range: saved second, behind the network it is on, no offer. The
  // password goes in the body, not the address.
  page.on("dialog", (d) => d.accept());
  await add("Lake", "lakepass1");
  await expect(msg).toHaveText("Saved Lake. The panel can't see it right now, so it stays on Home. Once Home is gone, it finds Lake and joins by itself.");
  expect(await posts()).toEqual([{ path: "/gameday/wifi", q: {}, form: { ssid: "Lake", password: "lakepass1" } }]);
  await expect(page.locator("#netForm")).toBeHidden();
  await expect(rows).toHaveCount(3);
  await expect(rows.nth(1).locator("label")).toContainText("Lake");
});

test("an added network in range that the panel can't join says it went back", async ({ page, request }) => {
  const { msg, posts, add } = await netForm(page, request);
  page.on("dialog", (d) => d.accept());
  await add("Attic", "atticpass");
  await expect(msg).toHaveText("The panel couldn't join Attic, so it went back to Home. Check the name and password, then add it again.",
    { timeout: 15000 });
  expect((await posts()).map((p) => p.q).filter((q) => q.switch)).toEqual([{ switch: "Attic" }]);
});

test("an added network in range is offered, and the panel joins it", async ({ page, request }) => {
  const { rows, msg, add } = await netForm(page, request);
  const offers = [];
  page.on("dialog", (d) => { offers.push(d.message()); d.accept(); });
  await add("Cabin", "cabinpass");
  await expect(msg).toHaveText("The panel is on Cabin now.", { timeout: 15000 });
  expect(offers.length).toBe(1);
  expect(offers[0]).toContain("The panel can see Cabin. Switch to it now?");
  expect(offers[0]).toContain("it goes back to Home within a minute");
  await expect(rows.nth(0).locator("label small")).toHaveText("Connected");
  await expect(rows.nth(0).locator("label")).toContainText("Cabin");
});

test("a saved network asks before its password changes, a declined offer keeps it saved, and a full list says which one drops", async ({ page, request }) => {
  let f = await netForm(page, request, [
    { ssid: "Home", connected: true },
    { ssid: "Attic", connected: false },
    { ssid: "iPhone", connected: false },
  ]);
  const asked = [];
  page.on("dialog", (d) => { asked.push(d.message()); asked.length === 1 ? d.accept() : d.dismiss(); });
  await f.add("Attic", "atticpass2");
  await expect(f.msg).toHaveText("Saved Attic. The panel joins it wherever it can't find a network it already knows.");
  expect(asked[0]).toBe("Attic is already saved. Replace its password?");
  expect(asked[1]).toContain("The panel can see Attic.");
  expect((await f.posts()).map((p) => p.q).filter((q) => q.switch)).toEqual([]);

  // Full: the page says which one drops.
  page.removeAllListeners("dialog");
  f = await netForm(page, request, [1, 2, 3, 4, 5].map((i) => ({ ssid: "n" + i, connected: i === 1 })));
  await expect(f.rows).toHaveCount(5);
  page.once("dialog", (d) => { asked.push(d.message()); d.dismiss(); });
  await f.add("Lake", "lakepass1");
  await expect.poll(() => asked[asked.length - 1]).toBe("The list is full, so adding Lake drops n5. Add it?");
  expect(await f.posts()).toEqual([]);
});

test("the Add network form lists the networks the panel can see, and a tap fills in the name", async ({ page, request }) => {
  await netsCard(page, request);
  await page.locator("#netAdd").click();
  const picks = page.locator("#netNearby .netpick");
  // Strongest first, without the network the panel is on; a saved one says so.
  await expect(picks).toHaveCount(4);
  await expect(picks.nth(0)).toContainText("Cabin");
  await expect(picks.nth(0).locator(".val")).toHaveText("Strong");
  await expect(picks.nth(1).locator(".val")).toHaveText("Good");
  await expect(picks.nth(2)).toContainText("Coffee Shop");
  await expect(picks.nth(2).locator(".val")).toHaveText("Open, weak");
  await expect(picks.nth(3)).toContainText("iPhone");
  await expect(picks.nth(3).locator("small")).toHaveText("Saved");

  // A tap fills in the name and moves on to the password.
  await picks.nth(1).click();
  await expect(page.locator("#netName")).toHaveValue("Attic");
  await expect(picks.nth(1)).toHaveAttribute("aria-pressed", "true");
  await expect(page.locator("#netPass")).toBeFocused();
  // An open one says to leave the password blank.
  await page.locator("#netPass").fill("something");
  await picks.nth(2).click();
  await expect(page.locator("#netName")).toHaveValue("Coffee Shop");
  await expect(page.locator("#netPass")).toHaveValue("");
  await expect(page.locator("#netMsg")).toHaveText("Coffee Shop is open, so leave the password blank.");
  // Typing another name takes the mark off.
  await page.locator("#netName").fill("Hidden");
  await expect(page.locator("#netNearby .netpick.on")).toHaveCount(0);

  // Cancel closes the form, and it opens again empty, with the list read again.
  await page.locator("#netCancel").click();
  await expect(page.locator("#netForm")).toBeHidden();
  await page.locator("#netAdd").click();
  await expect(page.locator("#netName")).toHaveValue("");
  await expect(picks).toHaveCount(4);
});

test("the Add network form scans once as it opens, and again on Look again", async ({ page, request }) => {
  await netsCard(page, request);
  await page.locator("#netAdd").click();
  await expect(page.locator("#netNearby .netpick")).toHaveCount(4);
  const scans = async () =>
    (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/wifi" && p.q.scan);
  expect((await scans()).length).toBe(1);
  await page.locator("#netRescan").click();
  await expect(page.locator("#netRescan")).toBeEnabled();
  expect((await scans()).length).toBe(2);
});

test("the Add network form says to type the name when no other network is in range", async ({ page, request }) => {
  await netsCard(page, request, [{ ssid: "Home", connected: true }]);
  await page.route("**/gameday/wifi?_=*", async (route) => {
    const r = await route.fetch();
    const j = await r.json();
    j.nearby = [{ ssid: "Home", rssi: -50 }];
    await route.fulfill({ response: r, json: j });
  });
  await page.locator("#netAdd").click();
  await expect(page.locator("#netScanMsg")).toHaveText(
    "The panel can't see another 2.4 GHz network. Type its name below, or move closer and look again.");
  await expect(page.locator("#netNearby .netpick")).toHaveCount(0);
});

test("after a forget moves the panel, the list is read until the next network shows connected", async ({ page, request }) => {
  // The mock panel lists no network connected for two reads after the forget, then iPhone.
  await request.post("/_reset", { data: { wifi: [{ ssid: "Home", connected: true }, { ssid: "iPhone", connected: false }], wifimove: 2 } });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/wifi");
  const rows = page.locator("#nets .ctl");
  await expect(rows).toHaveCount(2);
  const asked = [];
  page.on("dialog", (d) => { asked.push(d.message()); d.accept(); });
  await rows.nth(0).locator("button").click();
  await expect(page.locator("#toast")).toContainText("Forgot Home. Moving to iPhone now");
  await expect(rows).toHaveCount(1);
  await expect(rows.nth(0).locator("label small")).toHaveText("Connected", { timeout: 15000 });
  // The next Forget knows the panel is on iPhone now.
  await rows.nth(0).locator("button").click();
  await expect.poll(() => asked.length).toBe(2);
  expect(asked[1]).toContain("It's the only saved network, so the panel stays on it");
});

test("the saved networks are read again when the event stream opens again", async ({ page, request }) => {
  await reset(request);
  const isStream = (r) => new URL(r.url()).pathname === "/events";
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/wifi");
  const rows = page.locator("#nets .ctl");
  await expect(rows.nth(0).locator("label")).toContainText("Home");
  await expect(rows.nth(0).locator("label small")).toHaveText("Connected");
  // The panel restarts and comes back on iPhone: the stream ends, then opens again.
  const moved = [{ ssid: "iPhone", connected: true }, { ssid: "Home", connected: false }];
  const ended = new Promise((ok) => {
    for (const ev of ["requestfinished", "requestfailed"]) page.on(ev, (r) => isStream(r) && ok());
  });
  await reset(request, {}, ["events"], moved);
  await ended;
  const back = page.waitForResponse((r) => isStream(r) && r.status() === 200, { timeout: 20000 });
  await reset(request, {}, [], moved);
  await back;
  await expect(rows.nth(0).locator("label")).toContainText("iPhone");
  await expect(rows.nth(0).locator("label small")).toHaveText("Connected");
});

test("a nearby network whose name ends in a space is saved with it; a typed name is trimmed", async ({ page, request }) => {
  const { msg, posts } = await netForm(page, request);
  await page.route("**/gameday/wifi?_=*", async (route) => {
    const r = await route.fetch();
    const j = await r.json();
    if (j.nearby.length) j.nearby = [{ ssid: "Home ", rssi: -50 }, ...j.nearby];
    await route.fulfill({ response: r, json: j });
  });
  page.on("dialog", (d) => d.accept());
  await open(page, "device/wifi");
  await page.locator("#netAdd").click();
  const pick = page.locator("#netNearby .netpick").first();
  await expect(pick).toHaveAttribute("data-ssid", "Home ");
  await pick.click();
  await expect(pick).toHaveAttribute("aria-pressed", "true");
  await page.locator("#netPass").fill("homepass1");
  await page.locator("#netSave").click();
  await expect(msg).toHaveText("Saved Home . The panel can't see it right now, so it stays on Home. Once Home is gone, it finds Home  and joins by itself.");
  expect(await posts()).toEqual([{ path: "/gameday/wifi", q: {}, form: { ssid: "Home ", password: "homepass1" } }]);

  // A typed name loses the spaces at its ends.
  await page.locator("#netAdd").click();
  await page.locator("#netName").fill("  Lake ");
  await page.locator("#netPass").fill("lakepass1");
  await page.locator("#netSave").click();
  await expect(msg).toHaveText("Saved Lake. The panel can't see it right now, so it stays on Home. Once Home is gone, it finds Lake and joins by itself.");
  expect((await posts())[1]).toEqual({ path: "/gameday/wifi", q: {}, form: { ssid: "Lake", password: "lakepass1" } });
});

test("a nearby name picked before Look again misses that network keeps its space", async ({ page, request }) => {
  const { msg, posts } = await netForm(page, request);
  let gone = false;  // the later scans don't see "Home "
  await page.route("**/gameday/wifi?_=*", async (route) => {
    const r = await route.fetch();
    const j = await r.json();
    if (j.nearby.length && !gone) j.nearby = [{ ssid: "Home ", rssi: -80 }, ...j.nearby];
    await route.fulfill({ response: r, json: j });
  });
  page.on("dialog", (d) => d.accept());
  await open(page, "device/wifi");
  await page.locator("#netAdd").click();
  const picks = page.locator("#netNearby .netpick");
  await expect(picks.first()).toHaveAttribute("data-ssid", "Home ");
  await picks.first().click();
  gone = true;
  await page.locator("#netRescan").click();
  await expect(page.locator("#netRescan")).toBeEnabled();
  await expect(page.locator('#netNearby .netpick[data-ssid="Home "]')).toHaveCount(0);
  await expect(page.locator("#netName")).toHaveValue("Home ");
  await page.locator("#netPass").fill("homepass1");
  await page.locator("#netSave").click();
  await expect(msg).toHaveText("Saved Home . The panel can't see it right now, so it stays on Home. Once Home is gone, it finds Home  and joins by itself.");
  expect(await posts()).toEqual([{ path: "/gameday/wifi", q: {}, form: { ssid: "Home ", password: "homepass1" } }]);
});

test("the stale tag follows the device's consecutive misses", async ({ page, request }) => {
  await reset(request, { misses: 2 });
  await page.goto("/");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await expect(page.locator("#stale")).toBeHidden();

  // Three misses is where the firmware adds "no update" to the ticker.
  await reset(request, { misses: 3, stale_s: 600 });
  await page.reload();
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await expect(page.locator("#stale")).toBeVisible();

  // The ticker warns with no game too, so the empty board shows it.
  await reset(request, { misses: 5, game: { s: "NOT_FOUND", l: "nfl" }, next: [] });
  await page.reload();
  await expect(page.locator("#gstate")).toHaveText("NO GAME");
  await expect(page.locator("#stale")).toBeVisible();

  await reset(request, { misses: 0, game: { s: "NOT_FOUND", l: "nfl" }, next: [] });
  await page.reload();
  await expect(page.locator("#gstate")).toHaveText("NO GAME");
  await expect(page.locator("#stale")).toBeHidden();
});

test("a Wi-Fi that wants a sign-in says how to fix it, in place of the panel's reason and the stale tag", async ({ page, request }) => {
  await reset(request, { captive: true, misses: 1, game: { s: "NOT_FOUND", l: "nfl", why: "Wi-Fi needs a sign-in" }, next: [] });
  await page.goto("/");
  await expect(page.locator("#gstate")).toHaveText("NO GAME");
  await expect(page.locator("#msg")).toHaveText("This Wi-Fi needs a sign-in. Use a home network or a hotspot.");
  await expect(page.locator("#stale")).toBeVisible();
  await expect(page.locator("#stale")).toHaveText("Wi-Fi needs a sign-in");

  // Over a game still on the board from before, only the tag says it
  await reset(request, { captive: true, misses: 1 });
  await page.reload();
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await expect(page.locator("#stale")).toHaveText("Wi-Fi needs a sign-in");

  // Cleared: back to the usual stale tag
  await reset(request, { captive: false, misses: 3, stale_s: 600 });
  await page.reload();
  await expect(page.locator("#stale")).toHaveText("data stale");
  await expect(page.locator("#stale")).toBeVisible();
});

// The panel's own words (trouble.h), as the fixture has them.
const NO_NET = { s: "offline", head: "Can't get online", text: "No internet on this Wi-Fi. Try restarting the router." };
const NO_ESPN = { s: "espn", head: "Waiting on ESPN", text: "Your internet is fine. Scores will be back soon." };
const NO_WX = { s: "weather", head: "Waiting on the forecast", text: "Your internet is fine. Trying again in 5 minutes." };

test("an empty board says whose problem it is, with what to do under it", async ({ page, request }) => {
  for (const t of [NO_NET, NO_ESPN]) {
    await reset(request, { misses: 3, trouble: t, game: { s: "NOT_FOUND", l: "nfl", why: t.head }, next: [] });
    await page.goto("/");
    await page.reload();
    await expect(page.locator("#msg")).toHaveText(t.head);
    await expect(page.locator("#msgWhy")).toHaveText(t.text);
    await expect(page.locator("#stale")).toBeHidden();  // said once, in the middle
  }
  // Before the internet has been checked there is only the headline
  await reset(request, { misses: 1, trouble: { s: "espn", head: NO_ESPN.head }, game: { s: "NOT_FOUND", l: "nfl", why: NO_ESPN.head }, next: [] });
  await page.reload();
  await expect(page.locator("#msg")).toHaveText(NO_ESPN.head);
  await expect(page.locator("#msgWhy")).toBeHidden();
  // Scores are back
  await reset(request);
  await page.reload();
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await expect(page.locator("#msg")).toBeHidden();
  await expect(page.locator("#msgWhy")).toBeHidden();
});

test("a game whose score stopped keeps it up, with the reason in the corner", async ({ page, request }) => {
  const g = (await (await request.get("/gameday/state")).json()).game;
  for (const t of [NO_NET, NO_ESPN]) {
    await reset(request, { misses: 3, stale_s: 600, trouble: t, game: { ...g, ...LIVE } });
    await page.goto("/");
    await page.reload();
    await expect(page.locator("#gstate")).toHaveText("LIVE");
    await expect(page.locator("#stale")).toHaveText(t.head);
    await expect(page.locator("#stale")).toBeVisible();
    await expect(page.locator("#msgWhy")).toBeHidden();
  }
});

test("weather page: no forecast says whose problem it is, above the picture and in the settings", async ({ page, request }) => {
  const wx = { place: "Coppell, Texas", lat: 32.95, lon: -97.02, lookup: 200, read: 0, wait_s: 290 };
  for (const t of [NO_WX, NO_NET]) {
    await reset(request, { town: "75019", wxon: true, wx: { ...wx, trouble: t } });
    await page.goto("/");
    await page.reload();
    await pickPage(page, "Weather");
    await expect(page.locator("#trouble")).toBeVisible();
    await expect(page.locator("#troubleName")).toHaveText(t.head);
    await expect(page.locator("#troubleText")).toHaveText(t.text);
    await expect(page.locator("#pageStatus")).toBeHidden();  // said once
    await open(page, "display/weather");
    await expect(page.locator("#wxRead")).toBeVisible();
    await expect(page.locator("#wxRead")).toHaveText(t.head + ". " + t.text);
  }
  // An old forecast is still shown there, and why no newer one came
  await reset(request, { town: "75019", wxon: true, wx: { ...wx, read_s: 4 * 3600, temp: 60, hi: 70, lo: 50, unit: "F", trouble: NO_NET } });
  await page.goto("/");
  await page.reload();
  await open(page, "display/weather");
  await expect(page.locator("#wxRead")).toBeVisible();
  await expect(page.locator("#wxRead")).toContainText("high 70, low 50. " + NO_NET.head + ". " + NO_NET.text);
  // Not read once since the panel started, for want of the internet
  await reset(request, { town: "75019", wxon: true, wx: { ...wx, read: -1, wait_s: 0, trouble: NO_NET } });
  await page.goto("/");
  await page.reload();
  await open(page, "display/weather");
  await expect(page.locator("#wxRead")).toBeVisible();
  await expect(page.locator("#wxRead")).toHaveText(NO_NET.head + ". " + NO_NET.text);
  // A Wi-Fi with a sign-in page isn't the weather service's trouble
  await reset(request, { town: "75019", wxon: true, captive: true, wx });
  await page.goto("/");
  await page.reload();
  await pickPage(page, "Weather");
  await expect(page.locator("#trouble")).toBeVisible();
  await expect(page.locator("#troubleName")).toHaveText("Wi-Fi needs a sign-in");
  await expect(page.locator("#troubleText")).toHaveText("Use a home network or a hotspot.");
  // The town's own lookup, before there is a place
  await reset(request, { town: "Dallas", wx: { place: "", lat: 0, lon: 0, lookup: 0, read: -1, trouble: NO_WX } });
  await page.goto("/");
  await page.reload();
  await pickPage(page, "Weather");
  await expect(page.locator("#ptPlace b")).toHaveText(NO_WX.head);
  await expect(page.locator("#ptPlace small")).toHaveText(NO_WX.text);
  // Flights waits for the town, not the forecast
  await pickPage(page, "Flights");
  await expect(page.locator("#pageStatus")).toHaveText("Flights · couldn't reach Open-Meteo");
});

test("says when the panel stops answering, and clears it when the panel is back", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await expect(page.locator("#gone")).toBeHidden();
  await expect(page.locator("#gonePill")).toBeHidden();
  await expect(page.locator("#board")).not.toHaveClass(/dim/);

  // The panel drops off the network: the stream ends and the state read gets no answer.
  await reset(request, {}, ["down"]);
  await expect(page.locator("#gone")).toHaveText(/^Panel not answering since \d{1,2}:\d{2}\s[AP]M$/);
  // The header says it too, on every tab.
  await expect(page.locator("#gonePill")).toHaveText("Not answering");
  await tab(page, "device");
  await expect(page.locator("#gonePill")).toBeVisible();
  await tab(page, "board");
  await expect(page.locator("#board")).toHaveClass(/dim/);
  // The last score stays up, dimmed.
  await expect(page.locator("#tA .abbr")).toHaveText("DAL");

  // Back: the next poll answers and the stream reopens without waiting out its retry.
  await reset(request);
  await expect(page.locator("#gone")).toBeHidden({ timeout: 20000 });
  await expect(page.locator("#gonePill")).toBeHidden();
  await expect(page.locator("#board")).not.toHaveClass(/dim/);
});

test("a dropped stream alone doesn't call the panel gone", async ({ page, request }) => {
  await reset(request);
  const isStream = (r) => new URL(r.url()).pathname === "/events";
  await page.goto("/");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  // A phone waking up, or the stream refused: the page asks the panel, and it answers.
  const ended = new Promise((ok) => {
    for (const ev of ["requestfinished", "requestfailed"]) page.on(ev, (r) => isStream(r) && ok());
  });
  // Answered here: with the stream down, one read this computer drops is a panel that's gone.
  const state = await deviceState(request);
  await page.route("**/gameday/state?*", (r) => r.fulfill({ json: state }));
  await reset(request, {}, ["events"]);
  await ended;
  await staysAs(page.locator("#gone:visible"), [], 2000);
  await expect(page.locator("#board")).not.toHaveClass(/dim/);
  // Back: the stream opens again.
  const back = page.waitForResponse((r) => isStream(r) && r.status() === 200, { timeout: 20000 });
  await reset(request);
  await back;
  await expect(page.locator("#gone")).toBeHidden();
});

test("Reboot says it's restarting and reloads when the panel is back", async ({ page, request }) => {
  await reset(request);
  page.on("dialog", (d) => d.accept());
  await page.goto("/");
  await tab(page, "device");
  await tab(page, "board");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await open(page, "device/reset");
  await page.locator("#resetActions button", { hasText: "Reboot" }).click();
  const restarting = "Restarting. This page reconnects when the panel is back.";
  await tab(page, "board");
  await expect(page.locator("#gone")).toHaveText(restarting);
  await expect(page.locator("#board")).toHaveClass(/dim/);
  await expect(page.locator("#pane-board")).toBeVisible();

  // Down for a few seconds, then back: the page reloads on its own.
  await reset(request, {}, ["down"]);
  await sleep(4500);
  await expect(page.locator("#gone")).toHaveText(restarting);
  const reloaded = page.waitForEvent("load", { timeout: 10000 });
  await reset(request);
  await reloaded;
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await expect(page.locator("#gone")).toBeHidden();
  await expect(page.locator("#board")).not.toHaveClass(/dim/);
});

test("both resets say the panel restarts into setup and the page stops reading it", async ({ page, request, baseURL }) => {
  await reset(request);
  page.on("dialog", (d) => d.accept());
  await page.goto("/");
  await tab(page, "device");
  await tab(page, "board");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await open(page, "device/reset");
  await page.locator("#resetActions button", { hasText: "Reset Wi-Fi" }).click();
  await tab(page, "board");
  await expect(page.locator("#gone")).toHaveText(
    "The panel is restarting into Wi-Fi setup for 15 minutes. Its settings are kept,"
    + " and unplugging it and plugging it back in takes it back to the Wi-Fi it already knows."
    + " To set it up again, use the Game Day app or join its \"Game Day 2f6a70\" Wi-Fi."
    + " This page opens again by itself once the panel is back on this Wi-Fi.");
  await expect(page.locator("#board")).toHaveClass(/dim/);
  // The page goes to the Home tab, where that line is.
  await expect(page.locator("#pane-board")).toBeVisible();
  await expect(page.locator("#pane-device")).toBeHidden();

  await page.reload();
  await tab(page, "device");
  await tab(page, "board");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await open(page, "device/reset");
  await page.locator("#resetActions button", { hasText: "Factory reset" }).click();
  await tab(page, "board");
  await expect(page.locator("#gone")).toHaveText(
    "The panel is restarting into setup with everything erased."
    + " To set it up again, use the Game Day app or join its \"Game Day 2f6a70\" Wi-Fi."
    + " This page opens again by itself once the panel is back on this Wi-Fi.");
  // The mock still answers, but the page has stopped its stream and state reads.
  const asked = [];
  page.on("request", (r) => { if (r.url().startsWith(baseURL)) asked.push(r.url()); });
  await sleep(1500);
  expect(asked).toEqual([]);
  await expect(page.locator("#board")).toHaveClass(/dim/);
});

test("after a factory reset the page reloads once the panel is back, and setup opens", async ({ page, request }) => {
  await reset(request);
  page.on("dialog", (d) => d.accept());
  await page.goto("/");
  await tab(page, "device");
  await tab(page, "board");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await open(page, "device/reset");
  await page.locator("#resetActions button", { hasText: "Factory reset" }).click();
  await tab(page, "board");
  await expect(page.locator("#gone")).toContainText("This page opens again by itself");
  // The panel is in its setup hotspot, off this network.
  await reset(request, {}, ["down"]);
  await sleep(7000);
  await expect(page.locator("#wiz")).toBeHidden();
  // The app puts it back on this Wi-Fi, with everything erased.
  const reloaded = page.waitForEvent("load", { timeout: 15000 });
  await reset(request, { setup: false });
  await reloaded;
  await expect(page.locator("#wiz")).toBeVisible();
  await expect(page.locator("#gone")).toBeHidden();
});

test("a panel still answering just after the reset doesn't reload the page", async ({ page, request }) => {
  await reset(request);
  page.on("dialog", (d) => d.accept());
  await page.goto("/");
  await tab(page, "device");
  await tab(page, "board");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  let loads = 0;
  page.on("load", () => loads++);
  await open(page, "device/reset");
  await page.locator("#resetActions button", { hasText: "Factory reset" }).click();
  // The mock never goes down: every probe answers, none after a failed one.
  await sleep(12000);
  expect(loads).toBe(0);
  await tab(page, "board");
  await expect(page.locator("#gone")).toContainText("This page opens again by itself");
});

test("a reset the panel never got doesn't claim it's resetting", async ({ page, request }) => {
  await reset(request);
  page.on("dialog", (d) => d.accept());
  await page.goto("/");
  await tab(page, "device");
  await tab(page, "board");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await page.route("**/button/**", (route) => route.fulfill({ status: 500, body: "" }));
  await open(page, "device/reset");
  await page.locator("#resetActions button", { hasText: "Factory reset" }).click();
  await expect(page.locator("#toast")).toHaveText("Device did not respond (HTTP 500). Try again.");
  await expect(page.locator("#gone")).toBeHidden();
  await tab(page, "board");
  await expect(page.locator("#board")).not.toHaveClass(/dim/);
});

const actions = async (request) =>
  (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/action").map((p) => p.q);

test("the banner posts its text and seconds, and Take down posts no text", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "board");
  await open(page, "board/message");
  await expect(page.locator("#sayCard")).toBeVisible();
  await page.locator("#sayGo").click();
  await expect(page.locator("#toast")).toHaveText("Type a message first");
  await page.locator("#sayText").fill("Pizza's here!");
  await page.locator("#saySecs").fill("900");
  await page.locator("#sayGo").click();
  await expect.poll(() => actions(request)).toContainEqual({ do: "say", text: "Pizza's here!", secs: "600" });
  await expect(page.locator("#saySecs")).toHaveValue("600");
  await page.locator("#sayStop").click();
  await expect.poll(() => actions(request)).toContainEqual({ do: "say", text: "" });
});

// The panel takes 512 bytes in an address and 1024 in a form body (the mock
// answers 414 and 400 past them, as the panel does), and leaves emoji out.
test("a banner the box takes reaches the panel, without its emoji", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "board");
  await open(page, "board/message");
  await expect(page.locator("#sayCard")).toBeVisible();
  // 100 letters of 2 bytes: the most the panel keeps, 606 bytes as an address.
  const full = "Ж".repeat(100);
  await page.locator("#sayText").fill("🎉" + full + "🎂");
  await expect(page.locator("#sayLeft")).toHaveText("0 left");
  await page.locator("#sayGo").click();
  await expect.poll(() => actions(request)).toContainEqual({ do: "say", text: full, secs: "10" });
  await expect(page.locator("#toast")).toHaveText("Your message is up");
  expect((await deviceState(request)).say).toBe(full);
});

test("a banner past the panel's 200 bytes, or of emoji alone, isn't sent, and the page says why", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "board");
  await open(page, "board/message");
  await page.locator("#sayText").fill("Ж".repeat(101));
  await expect(page.locator("#sayLeft")).toHaveText("Too long by 2. An accented letter counts as 2, a curly quote as 3.");
  await page.locator("#sayGo").click();
  await expect(page.locator("#toast")).toHaveText("Too long for the panel by 2");
  await page.locator("#sayText").fill("🍕🍕");
  await expect(page.locator("#sayLeft")).toBeHidden();
  await page.locator("#sayGo").click();
  await expect(page.locator("#toast")).toHaveText("The panel can't show emoji. Type some words");
  // Both taps came before this one, which does go.
  await page.locator("#sayText").fill("Pizza's here!");
  await page.locator("#sayGo").click();
  await expect.poll(() => actions(request)).toEqual([{ do: "say", text: "Pizza's here!", secs: "10" }]);
});

test("Show on panel puts the FCC information on the panel", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  // The last two rows: the resets, then the legal label.
  const rows = page.locator("#list-device .row:visible .rn");
  await expect(rows.last()).toHaveText("FCC information");
  await expect(rows.nth(-2)).toHaveText("Restart or reset");
  await open(page, "device/reset");
  const card = page.locator("#resetCard");
  await expect(card.locator("button")).toHaveText(["Reboot", "Reset Wi-Fi", "Factory reset"]);
  // Reset Wi-Fi keeps the saved networks (reset_wifi in gameday-common.yaml); only a factory reset clears them.
  await expect(card).toContainText("Starts Wi-Fi setup for 15 minutes. Keeps the saved networks.");
  await expect(card).toContainText("Erases every setting, the saved networks and your pictures.");
  await open(page, "device/fcc");
  await page.locator("#fccShow").click();
  await expect.poll(() => actions(request)).toContainEqual({ do: "regulatory" });
  await expect(page.locator("#toast")).toHaveText("FCC information on the panel");
});

test("the Device tab's rows say what they are set to, and a row opens its own page", async ({ page, request }) => {
  await page.setViewportSize({ width: 390, height: 844 });
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  const value = (row) => page.locator(`#row-device-${row} .rv`);
  await expect(value("wifi")).toHaveText("Home");
  await expect(value("remote")).toHaveText("Paired");
  await expect(value("size")).toHaveText("128x64");
  await expect(value("time")).not.toBeEmpty();
  // The list shows no numbers from the pages behind it.
  await expect(page.locator("#rssi")).toBeHidden();
  await page.locator("#row-device-diagnostics").click();
  await expect(page.locator("#rssi")).toBeVisible();
  await expect(page.locator("#list-device")).toBeHidden();
  await page.locator("#page-device-diagnostics .back").click();
  await expect(page.locator("#rssi")).toBeHidden();
  await expect(page.locator("#row-device-diagnostics")).toBeFocused();

  // No remote paired: one row to add one in the Remote row's place.
  await request.post("/_reset", { data: { wizmote: "No remote paired" } });
  await page.reload();
  await expect(page.locator("#row-device-remote")).toBeHidden();
  await open(page, "device/addremote");
  await expect(page.locator("#remoteAddBtn")).toHaveText("Add a remote");
});

test("the Look switch picks Phone, Light or Dark, and this browser keeps it", async ({ page, request }) => {
  await reset(request);
  await page.emulateMedia({ colorScheme: "dark" });
  await page.goto("/#device");
  const look = page.getByRole("radiogroup", { name: "Look" });
  const html = page.locator("html");
  await open(page, "device/look");
  // Phone, the default, follows the system.
  await expect(look.getByRole("radio", { checked: true })).toHaveText("Phone");
  await expect(html).not.toHaveClass(/light/);
  await page.emulateMedia({ colorScheme: "light" });
  await expect(html).toHaveClass(/light/);
  expect(await page.evaluate(() => getComputedStyle(document.body).backgroundColor)).toBe("rgb(242, 243, 247)");
  // The scoreboard stays black.
  await tab(page, "board");
  expect(await page.evaluate(() => getComputedStyle(document.querySelector("#board")).backgroundColor)).toBe("rgb(0, 0, 0)");

  await open(page, "device/look");
  await look.getByRole("radio", { name: "Dark" }).click();
  await expect(look.getByRole("radio", { checked: true })).toHaveText("Dark");
  await expect(html).not.toHaveClass(/light/);
  expect(await page.evaluate(() => localStorage.getItem("look"))).toBe("dark");
  await page.reload();
  await expect(look.getByRole("radio", { checked: true })).toHaveText("Dark");
  await expect(html).not.toHaveClass(/light/);

  await look.getByRole("radio", { name: "Light" }).click();
  await page.emulateMedia({ colorScheme: "dark" });
  await page.reload();
  await expect(html).toHaveClass(/light/);
  await expect(look.getByRole("radio", { checked: true })).toHaveText("Light");
});

test("the board's round power button turns the panel's light on and off, and its strip shows brightness as a percent", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  const power = page.locator("#quickCtls .sw.round");
  await expect(power).toHaveAccessibleName("Panel on");
  await expect(power).toHaveAttribute("aria-checked", "true");
  await expect(page.locator(".boardctl .val")).toHaveText("50%");
  const paths = async () => (await entityPosts(request)).map((p) => p.path);
  await power.click();
  await expect(power).toHaveAttribute("aria-checked", "false");
  await expect.poll(paths).toContain("/light/Game%20Day%20Scoreboard%202f6a70/turn_off");
  await power.click();
  await expect(power).toHaveAttribute("aria-checked", "true");
  await expect.poll(paths).toContain("/light/Game%20Day%20Scoreboard%202f6a70/turn_on");
  await page.getByRole("button", { name: "Refresh scores" }).click();
  await expect.poll(paths).toContain("/button/Refresh%20Now/press");
});

test("the Brightness slider sets the panel's light's brightness, 1 to 255", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  const slider = page.getByRole("slider", { name: "Brightness" });
  await expect(slider).toHaveValue("128");
  await slider.fill("200");
  await slider.dispatchEvent("change");
  await expect.poll(async () => (await entityPosts(request)).some((p) => p.path === "/light/Game%20Day%20Scoreboard%202f6a70/turn_on" && JSON.stringify(p.q).includes("200"))).toBe(true);
  await expect(page.locator(".boardctl .val")).toHaveText("78%");
});

test("on firmware without the live screen the board shows the Smart board's rows, in their colors", async ({ page, request }) => {
  await reset(request, {}, ["screen"]);
  await page.goto("/");
  const post = (path) => request.post(path);
  await post("/text/Smart%20board%20row%201/set?value=" + encodeURIComponent("[red] Front Door [#00FF64]Locked"));
  await post("/text/Smart%20board%20row%203/set?value=" + encodeURIComponent("CO2 547ppm [blink]"));
  await post("/select/Select%20Page/set?option=Smart%20board");
  const rows = page.locator("#sbView .sbrow");
  await expect(page.locator("#sbView")).toBeVisible();
  await expect(page.locator("#tA")).toBeHidden();
  await expect(rows.nth(0)).toHaveText("Front Door Locked");
  await expect(rows.nth(0).locator("span").first()).toHaveCSS("color", "rgb(255, 32, 32)");
  await expect(rows.nth(0).locator("span").nth(1)).toHaveCSS("color", "rgb(0, 255, 100)");
  await expect(rows.nth(1)).toBeHidden();
  // A bracket that isn't a color stays text
  await expect(rows.nth(2)).toHaveText("CO2 547ppm [blink]");
  await expect(page.locator("#sbView .sbhint")).toBeHidden();
  await post("/select/Select%20Page/set?option=Scoreboard");
  await expect(page.locator("#sbView")).toBeHidden();
  await expect(page.locator("#tA")).toBeVisible();
});

test("a Smart board row over the panel's 255 bytes keeps the editor open and says so", async ({ page, request }) => {
  await reset(request);
  await page.goto("/#display/board");
  await page.getByRole("button", { name: "Add row 1" }).click();
  const text = page.getByRole("textbox", { name: "Row 1 text" });
  const long = page.getByText("Too long. Shorten it a little.").filter({ visible: true });
  const words = "a".repeat(233) + "\u00e9".repeat(7);  // 240 letters, 247 bytes, 256 with the color
  await text.fill(words);
  await expect(long).toBeHidden();
  await page.getByRole("button", { name: "Save", exact: true }).click();
  await expect(long).toBeVisible();
  await expect(text).toHaveValue(words);
  expect((await (await request.get("/_log")).json()).some((p) => p.path.startsWith("/text/"))).toBe(false);
  // One letter fewer fits
  await text.fill(words.slice(1));
  await expect(long).toBeHidden();
  await page.getByRole("button", { name: "Save", exact: true }).click();
  await expect(text).toBeHidden();
  await expect(page.getByRole("button", { name: "Edit row 1" })).toBeVisible();
});

// Smart board's rows with the first one filled, open on the Display tab.
const openSbRows = async (page, request) => {
  await reset(request);
  await request.post("/text/Smart%20board%20row%201/set?value=" + encodeURIComponent("[red]Front Door"));
  await request.post("/select/Select%20Page/set?option=Smart%20board");
  await page.goto("/#display/board");
  const lines = page.locator("#sbRows .sbline");
  await expect(lines.nth(0)).toHaveText("Front Door");
  return lines;
};

test("Smart board rows show in their colors, no tags", async ({ page, request }) => {
  const lines = await openSbRows(page, request);
  await expect(lines.nth(0).locator("span")).toHaveCSS("color", "rgb(255, 32, 32)");
  await expect(lines.nth(1)).toHaveText("Empty");
  await expect(page.getByRole("button", { name: "Add row 2" })).toBeVisible();
});

test("a Smart board row edits with words and a color, no tags", async ({ page, request }) => {
  const lines = await openSbRows(page, request);
  await page.getByRole("button", { name: "Edit row 1" }).click();
  const text = page.getByRole("textbox", { name: "Row 1 text" });
  await expect(text).toHaveValue("Front Door");
  await expect(page.getByRole("radio", { name: "red" })).toHaveAttribute("aria-checked", "true");
  await page.getByRole("radio", { name: "blue" }).click();
  await text.fill("Back Door");
  await page.getByRole("button", { name: "Save" }).click();
  await expect.poll(() => entityPosts(request)).toContainEqual({ path: "/text/Smart%20board%20row%201/set", q: { value: "[#3070FF]Back Door" } });
  await expect(lines.nth(0)).toHaveText("Back Door");
  await expect(lines.nth(0).locator("span")).toHaveCSS("color", "rgb(48, 112, 255)");
});

test("Clear row empties a Smart board row on the panel", async ({ page, request }) => {
  const lines = await openSbRows(page, request);
  await page.getByRole("button", { name: "Edit row 1" }).click();
  await page.getByRole("button", { name: "Clear row" }).click();
  await expect.poll(() => entityPosts(request)).toContainEqual({ path: "/text/Smart%20board%20row%201/set", q: { value: "" } });
  await expect(lines.nth(0)).toHaveText("Empty");
});

// The page gives up on a read of the panel's picture after 4 seconds, and on a
// busy computer every read can take longer. Here its clock stands still while
// a read is out. Call it before the page loads, then the first call of what it
// returns stops the clock, and each one moves it until check() is true.
const pictureClock = async (page) => {
  const out = new Set();
  const isPicture = (r) => new URL(r.url()).pathname === "/gameday/screen";
  page.on("request", (r) => { if (isPicture(r)) out.add(r); });
  for (const ended of ["requestfinished", "requestfailed"]) page.on(ended, (r) => out.delete(r));
  await page.clock.install();
  let stopped = false;
  return async (check, what) => {
    if (!stopped) await stopClock(page);
    stopped = true;
    await expect.poll(async () => {
      if (!out.size) await page.clock.runFor(100);
      return check();
    }, what).toBe(true);
  };
};

test("the board shows the panel's own screen on a page other than the Scoreboard", async ({ page, request }) => {
  await reset(request, { mode: 5, game: { s: "NOT_FOUND", l: "nfl" }, next: [] });
  await page.goto("/");
  const mirror = page.locator("#mirror");
  await expect(page.locator("#msg")).toHaveText("No live games right now");
  await expect(mirror).toBeHidden();
  await request.post("/select/Select%20Page/set?option=Flights");
  await expect(mirror).toBeVisible();
  await expect(page.locator("#mirrorTag")).toHaveText("Live from your panel");
  await expect(page.locator("#pageView")).toBeHidden();
  await expect(page.locator("#msg")).toBeHidden();
  // The mock's picture is a frame in a color: the top left LED is lit.
  const lit = () => mirror.evaluate((c) => {
    const d = c.getContext("2d").getImageData(Math.floor(c.width / 256), Math.floor(c.width / 256), 1, 1).data;
    return d[0] + d[1] + d[2] > 200;
  });
  await expect.poll(lit).toBe(true);
  // It keeps reading: the moving bar changes the picture.
  const shot = () => mirror.evaluate((c) => c.toDataURL());
  const first = await shot();
  await expect.poll(shot, { timeout: 5000 }).not.toBe(first);
  // The Smart board is drawn from the panel too, not from the rows
  await request.post("/select/Select%20Page/set?option=Smart%20board");
  await expect(mirror).toBeVisible();
  await expect(page.locator("#sbView")).toBeHidden();
  // Effects is drawn outside the panel's pages: the board names the effect
  await request.post("/select/Select%20Page/set?option=Effects");
  await expect(mirror).toBeHidden();
  await expect(page.locator("#pageView")).toHaveText("Playing the Matrix effect");
  await request.post("/select/Select%20Page/set?option=Scoreboard");
  await expect(mirror).toBeHidden();
  await expect(page.locator("#mirrorTag")).toBeHidden();
  await expect(page.locator("#msg")).toHaveText("No live games right now");
  await expect(page.locator("#tA")).toBeVisible();
});

test("the board says the panel's screen is off in place of its last picture while it is dark", async ({ page, request }) => {
  const until = await pictureClock(page);
  await reset(request, { mode: 5, game: { s: "NOT_FOUND", l: "nfl" }, next: [] });
  await page.goto("/");
  const mirror = page.locator("#mirror");
  const view = page.locator("#pageView");
  await request.post("/select/Select%20Page/set?option=Clock");
  await until(() => mirror.isVisible(), "the panel's picture shows");
  await expect(page.locator("#mirrorTag")).toHaveText("Live from your panel");
  // Panel on off: the panel answers {"drawn":"dark"} and the picture goes
  await page.getByRole("switch", { name: "Panel on" }).click();
  await until(() => mirror.isHidden(), "the picture goes with the light");
  await expect(page.locator("#mirrorTag")).toBeHidden();
  await expect(view).toBeVisible();
  await expect(view).toHaveText("The panel's screen is off");
  // Another page while dark: still dark, no picture
  await request.post("/select/Select%20Page/set?option=Smart%20board");
  await expectPage(page, "Smart board");
  await expect(view).toHaveText("The panel's screen is off");
  await expect(page.locator("#sbView")).toBeHidden();
  await expect(mirror).toBeHidden();
  // Lit again: the live picture comes back
  await page.getByRole("switch", { name: "Panel on" }).click();
  await until(() => mirror.isVisible(), "the picture is back with the light");
  await expect(page.locator("#mirrorTag")).toHaveText("Live from your panel");
  await expect(view).toBeHidden();
});

test("the board says the panel's screen is off while the night schedule has it dark", async ({ page, request }) => {
  const until = await pictureClock(page);
  await reset(request, { mode: 5, game: { s: "NOT_FOUND", l: "nfl" }, next: [], night: true, nightscreen: false, night_now: "off" });
  await request.post("/select/Select%20Page/set?option=Flights");
  await page.goto("/");
  const view = page.locator("#pageView");
  await until(async () => (await view.textContent()) === "The panel's screen is off", "the board says so");
  await expect(view).toBeVisible();
  await expect(page.locator("#mirror")).toBeHidden();
});

test("a 256x64 or 128x128 panel's live screen fits the board on a phone", async ({ page, request }) => {
  await page.setViewportSize({ width: 390, height: 844 });
  for (const screen of ["256x64", "128x128", "128x64"]) {
    await request.post("/_reset", { data: { screen } });
    await page.goto("/");
    await request.post("/select/Select%20Page/set?option=Weather");
    const mirror = page.locator("#mirror");
    await expect(mirror).toBeVisible();
    // Drawn at the panel's own shape, inside the board's padding
    const [w, h] = screen.split("x").map(Number);
    await expect.poll(() => mirror.evaluate((c) => c.getBoundingClientRect().width / c.getBoundingClientRect().height)).toBeCloseTo(w / h, 2);
    const box = await mirror.boundingBox();
    const board = await page.locator("#board").boundingBox();
    expect(box.x).toBeGreaterThanOrEqual(board.x);
    expect(box.x + box.width).toBeLessThanOrEqual(board.x + board.width);
    // and as big as the board allows: two CSS pixels an LED for the 128 wide ones
    if (w === 128) expect(box.width).toBe(256);
    else expect(box.width).toBeGreaterThan(board.width - 40);
  }
});

test("the board follows an effect playlist as it moves on", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await request.post("/select/Select%20Page/set?option=Effects");
  await expect(page.locator("#pageView")).toHaveText("Playing the Matrix effect");
  // The panel's playlist picks the next one: only the Effect entity's event comes,
  // and the board names it before the next state read, 15 s away
  await request.post("/select/Effect/set?option=Fireworks");
  await expect(page.locator("#pageView")).toHaveText("Playing the Fireworks effect");
  await request.post("/select/Effect/set?option=Snow%20Fall");
  await expect(page.locator("#pageView")).toHaveText("Playing the Snow Fall effect");
});

test("the board names the page while the panel starts sending its screen", async ({ page, request }) => {
  await reset(request, {}, ["screen_starting"]);
  await page.goto("/");
  await request.post("/select/Select%20Page/set?option=Weather");
  await expect(page.locator("#pageView")).toHaveText("Showing the weather");
  await expect(page.locator("#mirror")).toBeHidden();
  // The panel started copying. The mock's reset also puts its Scoreboard up.
  await request.post("/_reset", { data: { picture: true } });
  await expect(page.locator("#mirror")).toBeVisible();
  await expect(page.locator("#pageView")).toBeHidden();
});

// The panel's line and "Last play: ..." under it, on the board drawn without the live picture.
test("the board says the last play once", async ({ page, request }) => {
  await reset(request);
  const g = (await (await request.get("/gameday/state")).json()).game;
  const run = "K.Milton right guard to CIN 44 for 6 yards (J.Owens).";
  const long = run + " " + "PENALTY on IND, Holding, declined. ".repeat(5);
  const FOOTBALL = 0, BASKETBALL = 2, HOCKEY = 3;
  // [what, sport, the panel's line, the play, whether "Last play: ..." shows]
  const cases = [
    ["Last play off", FOOTBALL, "2nd & 7 at JAX 18 | 8:12 - 2nd", run, true],
    ["Last play on", FOOTBALL, run, run, false],
    ["other items around it", FOOTBALL, `2nd & 4 at CIN 44 | ${run} | Drive: 5 plays, 31 yards | CIN 61% to win`, run, false],
    ["cut short", FOOTBALL, `2nd & 4 at CIN 44 | ${long.slice(0, 157)}... | CIN 61% to win`, long, false],
    ["another play, cut short", FOOTBALL, "T.Other up the middle...", long, true],
    ["another play that starts the same", FOOTBALL, "Kickoff returned 31 yards", "Kickoff", true],
    ["dots alone", FOOTBALL, "...", run, true],
    ["a team's rebound", BASKETBALL, "PHI rebound", "Team rebound", false],
    ["a team's rebound in football", FOOTBALL, "PHI rebound", "Team rebound", true],
    ["a line break", BASKETBALL, "Baker bad pass turnover", "Baker bad pass\nturnover", false],
    ["two dots", BASKETBALL, "Foul on Antonio Baker Jr.", "Foul on Antonio Baker Jr..", false],
    ["a substitution under a held play", BASKETBALL, "DAL rebound", "Baker subbing in for Cole", true],
    ["a goal before its scorer", HOCKEY, "assists: N. Pionk (1)", ", assists: N. Pionk (1)", false],
  ];
  for (const [what, sport, status, lp, shows] of cases) {
    await reset(request, { game: { ...g, ...LIVE, sport, lp }, status }, ["screen"]);
    await page.goto("/");
    await expect(page.locator("#ticker"), what).toHaveText(status);
    await expect(page.locator("#ticker"), what).toBeVisible();
    await expect(page.locator("#play"), what).toHaveText(shows ? "Last play: " + lp : "");
    // On a phone the line wraps: cut short there, it would hide the only copy of the play.
    await page.setViewportSize({ width: 360, height: 780 });
    expect(await page.locator("#ticker").evaluate((el) => el.scrollWidth - el.clientWidth), what + ", cut off").toBeLessThanOrEqual(0);
  }
});

test("on firmware without the live screen the board names the page the panel shows", async ({ page, request }) => {
  await reset(request, { mode: 5, game: { s: "NOT_FOUND", l: "nfl" }, next: [] }, ["screen"]);
  await page.goto("/");
  const view = page.locator("#pageView");
  await expect(page.locator("#msg")).toHaveText("No live games right now");
  await expect(view).toBeHidden();
  const pages = [["Clock", "Showing the clock"], ["Effects", "Playing the Matrix effect"],
    ["Flights", "Showing flights"], ["Weather", "Showing the weather"]];
  for (const [name, words] of pages) {
    await request.post("/select/Select%20Page/set?option=" + encodeURIComponent(name));
    await expect(view).toHaveText(words);
    await expect(view).toBeVisible();
    await expect(page.locator("#msg")).toBeHidden();
    await expect(page.locator("#tA")).toBeHidden();
    await expect(page.locator("#ticker")).toBeHidden();
    await expect(page.locator("#sbView")).toBeHidden();
  }
  // The Smart board draws its rows, not a name
  await request.post("/select/Select%20Page/set?option=Smart%20board");
  await expect(page.locator("#sbView")).toBeVisible();
  await expect(view).toBeHidden();
  await request.post("/select/Select%20Page/set?option=Scoreboard");
  await expect(view).toBeHidden();
  await expect(page.locator("#msg")).toHaveText("No live games right now");
  await expect(page.locator("#tA")).toBeVisible();
});

test("on a page other than the Scoreboard, the sports parts of Home fold into one line", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  const sports = page.locator("#sportsHome");
  const fold = page.locator("#sportsFold");
  await expect(page.locator("#modes")).toBeVisible();
  await expect(page.locator("#favbar")).toBeVisible();
  await expect(fold).toBeHidden();
  const pages = [["Weather", "Weather"], ["Flights", "Flights"],
    ["Clock", "the clock"], ["Effects", "an effect"], ["Smart board", "the Smart board"]];
  for (const [name, words] of pages) {
    await request.post("/select/Select%20Page/set?option=" + encodeURIComponent(name));
    await expect(fold).toBeVisible();
    await expect(page.locator("#sportsFoldText")).toHaveText("Your teams and Live games wait down here while " + words + " is up.");
    await expect(sports).toBeHidden();
    await expect(page.locator("#modes")).toBeHidden();
    await expect(page.locator("#favName")).toBeHidden();
    await expect(page.getByText("None of your teams are playing")).toBeHidden();
  }
  // Every page's Showing card is free of the old "stays up" filler
  await expect(page.locator("#showCard")).not.toContainText("until you pick another page");
  // Back to scores puts the Scoreboard up, and the sports parts come back
  await page.getByRole("button", { name: "Back to scores" }).click();
  await expect.poll(() => entityPosts(request)).toContainEqual({ path: "/select/Select%20Page/set", q: { option: "Scoreboard" } });
  await expectPage(page, "Scoreboard");
  await expect(fold).toBeHidden();
  await expect(page.locator("#modes")).toBeVisible();
  await expect(page.locator("#favbar")).toBeVisible();
});

test("a live game on the board gives way to the page the panel shows", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await expect(page.locator("#gstate")).toBeVisible();
  await expect(page.locator("#tA")).toBeVisible();
  await request.post("/select/Select%20Page/set?option=Clock");
  await expect(page.locator("#mirror")).toBeVisible();
  await expect(page.locator("#gstate")).toBeHidden();
  await expect(page.locator("#tA")).toBeHidden();
  await request.post("/select/Select%20Page/set?option=Scoreboard");
  await expect(page.locator("#mirror")).toBeHidden();
  await expect(page.locator("#tA")).toBeVisible();
});

test("on firmware without the live screen an empty Smart board says where its rows come from", async ({ page, request }) => {
  await reset(request, {}, ["screen"]);
  await page.goto("/");
  await request.post("/select/Select%20Page/set?option=Smart%20board");
  await expect(page.locator("#sbView .sbhint")).toHaveText("Send rows from Home Assistant");
  await expect(page.locator("#sbView .sbrow").first()).toBeHidden();
});

test("the header is the panel's name, and a slim bar keeps it once it scrolls away", async ({ page, request }) => {
  await reset(request, { nick: "Den" });
  await page.setViewportSize({ width: 390, height: 600 });
  await page.goto("/#device");
  await expect(page.locator("h1")).toHaveText("Den");
  await expect(page.locator("#minibar")).toHaveText("Den");
  await expect(page.locator("body")).not.toHaveClass(/scrolled/);
  await page.evaluate(() => window.scrollTo(0, 400));
  await expect(page.locator("body")).toHaveClass(/scrolled/);
  await page.evaluate(() => window.scrollTo(0, 0));
  await expect(page.locator("body")).not.toHaveClass(/scrolled/);
});

test("the nickname names the page and the header, and saving it posts nick", async ({ page, request }) => {
  await reset(request, { nick: "Garage" });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/name");
  await expect(page.locator("#nick")).toHaveValue("Garage");
  await expect(page.locator("#devname")).toHaveText("Garage");
  await expect(page).toHaveTitle("Garage · Game Day Scoreboard");

  await page.locator("#nick").fill("  Living room ");
  await page.locator("#nick").press("Enter");
  await expectSet(request, { nick: "Living room" });
  await expect(page.locator("#toast")).toHaveText("Nickname saved");
  await expect.poll(async () => (await deviceState(request)).nick).toBe("Living room");
  await expect(page).toHaveTitle("Living room · Game Day Scoreboard");

  // Two spaces in a row are one, in the title and on the panel. They used to
  // freeze the page.
  await page.locator("#nick").fill("Dining  room");
  await page.locator("#nick").press("Enter");
  await expectSet(request, { nick: "Dining room" });
  await expect(page).toHaveTitle("Dining room · Game Day Scoreboard");
  await expect(page.locator("#nick")).toHaveValue("Dining room");

  await page.locator("#nick").fill("");
  await page.locator("#nick").press("Enter");
  await expectSet(request, { nick: "" });
  await expect(page.locator("#toast")).toHaveText("Nickname cleared");
  await expect(page).not.toHaveTitle(/·/);
  await expect(page.locator("#devname")).not.toHaveText("Living room");
});

test("a panel gets an address of its own, and Remove takes it away", async ({ page, request }) => {
  await reset(request, { addr: "" });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/name");
  const box = page.locator("#ownAddr"), save = page.locator("#ownSave"), note = page.locator("#ownNote");
  await expect(save).toHaveText("Save");
  await expect(save).toBeDisabled();
  await expect(page.locator("#ownIs")).toBeHidden();
  await expect(note).toBeHidden();

  await box.fill(" Den-Scoreboard.local ");
  await save.click();
  await expectSet(request, { addr: "den-scoreboard" });
  await expect(page.locator("#toast")).toHaveText("Address saved");
  await expect(note).toContainText("Saved and ready to use.");
  await expect(box).toHaveValue("den-scoreboard");
  await expect(page.locator("#ownName")).toHaveText("den-scoreboard.local");
  await expect(page.locator("#hostname")).toHaveText("gameday-2f6a70.local");
  expect((await deviceState(request)).name).toBe("gameday-2f6a70");

  // Still there on the next visit.
  await page.reload();
  await expect(box).toHaveValue("den-scoreboard");
  await expect(save).toHaveText("Remove");
  await expect(note).toBeHidden();
  await save.click();
  await expectSet(request, { addr: "" });
  await expect(page.locator("#toast")).toHaveText("Address removed");
  await expect(note).toContainText("den-scoreboard.local no longer opens this page.");
  await expect(page.locator("#ownIs")).toBeHidden();
  await expect(box).toHaveValue("");
});

test("an address something else has, or one the panel can't take, saves nothing and offers one near it", async ({ page, request }) => {
  await reset(request, { addr: "den" });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/name");
  const box = page.locator("#ownAddr"), note = page.locator("#ownNote");
  await expect(box).toHaveValue("den");
  await box.fill("printer");  // the mock's network has one (ADDR_TAKEN)
  await box.press("Enter");
  await expectSet(request, { addr: "printer" });
  await expect(note).toContainText("Something else on your Wi-Fi already uses that name.");
  await expect(note).toContainText("Try printer-2.");
  await expect(box).toHaveValue("printer");
  await expect(page.locator("#ownName")).toHaveText("den.local");

  for (const [typed, says] of [
    ["Grandma's Café", "Use only letters, numbers and hyphens.Nothing was saved. Try grandmas-cafe."],
    ["-den-", "Start and end with a letter or a number.Nothing was saved. Try den."],
    ["a".repeat(32), "Use up to 31 letters.Nothing was saved. Try " + "a".repeat(31) + "."],
    ["gameday-61dc8c", "That's a panel's original address.Nothing was saved. Pick another name."],
    ["🏈", "Use only letters, numbers and hyphens.Nothing was saved."],
  ]) {
    await box.fill(typed);
    await expect(note).toBeHidden();
    await page.locator("#ownSave").click();
    await expect(note).toHaveText(says);
  }
  expect((await deviceState(request)).addr).toBe("den");
});

test("a nickname of emoji alone is refused and the old one stays; emoji beside words are left out", async ({ page, request }) => {
  await reset(request, { nick: "Garage" });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/name");
  const nick = page.locator("#nick");
  await expect(nick).toHaveValue("Garage");
  // The last has a non-breaking space, as pasted text can.
  for (const typed of ["🏈", "★★★", "\u00a0🏈"]) {
    await nick.fill(typed);
    await nick.press("Enter");
    await expect(page.locator("#toast")).toHaveText(NO_EMOJI);
    await expect(nick).toHaveValue("Garage");
  }
  expect(await sets(request)).toEqual([]);
  // 32 letters, the most the panel keeps.
  await nick.fill("🍺🍺 The big bar beside the back door 🍺");
  await nick.press("Enter");
  await expectSet(request, { nick: "The big bar beside the back door" });
  await expect(page.locator("#toast")).toHaveText("Nickname saved");
  await expect.poll(async () => (await deviceState(request)).nick).toBe("The big bar beside the back door");
});

test("the nickname keeps the tab title when something else renames it, and the box while it is being typed in", async ({ page, request }) => {
  await reset(request, { nick: "Garage" });
  await page.goto("/");
  await tab(page, "device");
  await expect(page).toHaveTitle("Garage · Game Day Scoreboard");
  // ESPHome's own page script names the tab after the device on its pings.
  await page.evaluate(() => { document.title = "Game Day Scoreboard 2f6a70"; });
  await expect(page).toHaveTitle("Garage · Game Day Scoreboard");

  await open(page, "device/name");
  await page.locator("#nick").fill("Gar");
  await request.post("/gameday/set?nick=Den");
  await expect.poll(async () => (await deviceState(request)).nick).toBe("Den");
  // The page hears of it from the panel's next board update, not its 15 s poll.
  await push(request);
  await expect(page).toHaveTitle("Den · Game Day Scoreboard");
  await expect(page.locator("#nick")).toHaveValue("Gar");
});

test("the nickname box hides on firmware without it", async ({ page, request }) => {
  await reset(request, { nick: null });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await expect(page.locator("#nickRow")).toBeHidden();
});

test("the message card posts its text, address and timing, and Clear turns it off", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/message");
  await page.locator("#msgText").fill("Wings $5 till 7\nPints $3");
  await page.locator("#msgEvery").selectOption("0");
  await page.locator("#msgSave").click();
  await expectSet(request, { msg: "Wings $5 till 7\nPints $3", msgurl: "", msgevery: "0" });
  await expect.poll(async () => (await deviceState(request)).msg).toBe("Wings $5 till 7\nPints $3");

  await page.locator("#msgUrl").fill("names.txt");
  await page.locator("#msgSave").click();
  await expect(page.locator("#toast")).toHaveText("The list's address starts with http:// or https://");

  await page.locator("#msgUrl").fill("https://example.com/names.txt");
  await page.locator("#msgSave").click();
  await expectSet(request, { msg: "Wings $5 till 7\nPints $3", msgurl: "https://example.com/names.txt", msgevery: "0" });
  await expect(page.locator("#msgRead")).toHaveText("Not read yet. The panel reads it when the card's turn comes.");

  await page.locator("#msgClear").click();
  await expectSet(request, { msg: "", msgurl: "" });
  await expect(page.locator("#msgText")).toHaveValue("");
  await expect(page.locator("#msgUrl")).toHaveValue("");
});

// Every message the page has shown since this was called.
const toastLog = (page) => page.evaluate(() => {
  window.toastLog = [];
  new MutationObserver(() => window.toastLog.push(document.querySelector("#toast").textContent))
    .observe(document.querySelector("#toast"), { childList: true });
});
test("a message and a list address that are both full still save", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  // 200 and 160 characters, what the boxes and the panel take: 702 bytes in an address
  const msg = "Wings $5, ".repeat(20).slice(0, 199) + "!";
  const url = "https://example.com/" + "a/".repeat(70);
  expect([msg.length, url.length]).toEqual([200, 160]);
  await open(page, "display/message");
  await page.locator("#msgText").fill(msg);
  await page.locator("#msgUrl").fill(url);
  await page.locator("#msgEvery").selectOption("0");
  await page.locator("#msgSave").click();
  await expect(page.locator("#toast")).toHaveText("Message saved");
  const st = await deviceState(request);
  expect([st.msg, st.msgurl, st.msgevery]).toEqual([msg, url, 0]);
  await expect(page.locator("#msgText")).toHaveValue(msg);
});

test("a message with accents and curly quotes counts as the panel keeps it, and saves whole or not at all", async ({ page, request }) => {
  await reset(request, { msg: "Old text" });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/message");
  const box = page.locator("#msgText"), left = page.locator("#msgLeft");
  await expect(box).toHaveValue("Old text");
  await expect(left).toBeHidden();
  // 195 characters, 5 of them é (2 bytes) and 2 curly quotes (3 bytes): 204 bytes.
  const long = "“Café José” " + "é".repeat(3) + "a".repeat(177) + "END";
  expect([long.length, Buffer.byteLength(long)]).toEqual([195, 204]);
  await box.fill(long);
  await expect(left).toHaveText("Too long by 4. An accented letter counts as 2, a curly quote as 3.");
  await page.locator("#msgSave").click();
  await expect(page.locator("#toast")).toHaveText("Too long for the panel by 4");
  await expect(box).toHaveValue(long);
  expect((await deviceState(request)).msg).toBe("Old text");
  // 4 fewer letters fill the panel's 200 bytes, and its end is kept.
  const fits = long.replace("aaaa", "");
  await box.fill(fits);
  await expect(left).toHaveText("0 left");
  await page.locator("#msgSave").click();
  await expect(page.locator("#toast")).toHaveText("Message saved");
  expect((await deviceState(request)).msg).toBe(fits);
  // What the panel leaves out doesn't count: emoji, blank lines, spaces at the ends.
  await box.fill("  " + "a".repeat(99) + " 🎂 \n\n" + "b".repeat(98) + "  ");
  await expect(left).toHaveText("2 left");
  await box.fill("🍺🎉");
  await page.locator("#msgSave").click();
  await expect(page.locator("#toast")).toHaveText("The panel can't show emoji. Type some words");
  expect((await deviceState(request)).msg).toBe(fits);
});

test("a message card the panel never got isn't called saved, and what was typed stays to send again", async ({ page, request }) => {
  await reset(request, { msg: "Old text" }, ["set"]);
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/message");
  await expect(page.locator("#msgText")).toHaveValue("Old text");
  await toastLog(page);
  await page.locator("#msgText").fill("Wings $5 till 7");
  await page.locator("#msgUrl").fill("https://example.com/names.txt");
  await page.locator("#msgEvery").selectOption("0");
  await page.locator("#msgSave").click();
  await expect(page.locator("#toast")).toHaveText(FAILED);
  expect(await page.evaluate(() => window.toastLog)).toEqual([FAILED]);
  // A later read of the panel leaves them too
  await push(request);
  await page.waitForResponse((r) => r.url().includes("/gameday/state"));
  await expect(page.locator("#msgText")).toHaveValue("Wings $5 till 7");
  await expect(page.locator("#msgUrl")).toHaveValue("https://example.com/names.txt");
  await expect(page.locator("#msgEvery")).toHaveValue("0");

  // The panel answers again: Save is all it takes
  await reset(request, { msg: "Old text" });
  await page.locator("#msgSave").click();
  await expectSet(request, { msg: "Wings $5 till 7", msgurl: "https://example.com/names.txt", msgevery: "0" });
  await expect(page.locator("#toast")).toHaveText("Message saved");

  // Clear, not taken: the card is still on, so its text comes back
  await reset(request, { msg: "Wings $5 till 7" }, ["set"]);
  await page.evaluate(() => { window.toastLog = []; });
  await page.locator("#msgClear").click();
  await expect(page.locator("#toast")).toHaveText(FAILED);
  expect(await page.evaluate(() => window.toastLog)).toEqual([FAILED]);
  await expect(page.locator("#msgText")).toHaveValue("Wings $5 till 7");
});

test("a webhook or nickname the panel never got isn't called saved, and the typed address stays", async ({ page, request }) => {
  await reset(request, { nick: "Garage" }, ["set"]);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/events");
  await toastLog(page);
  await page.locator("#evHook").fill("http://192.168.1.20:1880/gameday");
  await page.locator("#evSave").click();
  await expect(page.locator("#toast")).toHaveText(FAILED);
  expect(await page.evaluate(() => window.toastLog)).toEqual([FAILED]);
  await push(request);
  await page.waitForResponse((r) => r.url().includes("/gameday/state"));
  await expect(page.locator("#evHook")).toHaveValue("http://192.168.1.20:1880/gameday");

  await page.evaluate(() => { window.toastLog = []; });
  await open(page, "device/name");
  await page.locator("#nick").fill("Living room");
  await page.locator("#nick").press("Enter");
  await expect.poll(() => page.evaluate(() => window.toastLog)).toEqual([FAILED]);

  await reset(request, { nick: "Garage" });
  await open(page, "device/events");
  await page.locator("#evSave").click();
  await expectSet(request, { hook: "http://192.168.1.20:1880/gameday" });
  await expect(page.locator("#toast")).toHaveText("Events go to that address too");
});

// Another phone's change, with a nickname that shows in the title once the page
// has drawn it: every box is filled in the same redraw.
const elsewhere = async (page, request, state, nick, fail) => {
  await reset(request, Object.assign({}, state, { nick }), fail);
  // A reset empties the mock's list of events to send, and a stream can miss
  // the one right after it, so push until the page has read the change.
  await expect.poll(async () => { await push(request); return page.title(); }).toBe(nick + " · Game Day Scoreboard");
};
// save: the button; without one the box saves on Enter.
for (const { id, at, state, key, values: [was, typed, second, third, last], save } of [
  { id: "#msgText", at: "display/message", key: "msg", values: ["Old", "Wings $5", "Pints $3", "Quiz at 8", "Closed"], save: "#msgSave" },
  { id: "#msgUrl", at: "display/message", key: "msgurl", values: ["", "http://a.example/1", "http://a.example/2", "http://a.example/3", "http://a.example/4"], save: "#msgSave" },
  { id: "#evHook", at: "device/events", key: "hook", values: ["", "http://192.168.1.20/a", "http://192.168.1.20/b", "http://192.168.1.20/c", "http://192.168.1.20/d"], save: "#evSave" },
  { id: "#town", at: "display/weather", state: { wxon: true }, key: "town", values: ["Coppell", "Dallas", "Frisco", "Plano", "Allen"], save: "#townGo" },
  { id: "#flRx", at: "display/flights", key: "flrx", values: ["", "192.168.1.50", "192.168.1.60", "192.168.1.70", "192.168.1.80"], save: "#flRxSave" },
  { id: "#cdname", at: "display/countdown", key: "cdname", values: ["Christmas", "Vacation", "Playoffs", "Opening day", "Birthday"] },
  { id: "#nick", at: "device/name", key: "nick", values: ["Garage", "Den", "Office", "Bar", "Attic"] },
]) {
  test(`${id}: text typed and not saved stays when another phone saves the box, until it is saved`, async ({ page, request }) => {
    // The nickname box's own changes show in the title as they are.
    const panel = (v, nick, fail) => elsewhere(page, request, Object.assign({}, state, { [key]: v }), key === "nick" ? v : nick, fail);
    const box = page.locator(id);
    await reset(request, Object.assign({}, state, { [key]: was }), save ? undefined : ["set"]);
    await page.goto("/");
    await open(page, at);
    await expect(box).toHaveValue(was);
    await box.fill(typed);
    if (save) {
      await box.blur();
      await panel(second, "Second", ["set"]);
      await expect(box).toHaveValue(typed);
      await page.locator(save).click();
    } else {
      await box.press("Enter");
    }
    // The save failed: the text stays, with another change on the panel too
    await expect(page.locator("#toast")).toHaveText(FAILED);
    await box.blur();
    await expect(box).toHaveValue(typed);
    await panel(third, "Third");
    await expect(box).toHaveValue(typed);
    // The same text again, and this time the panel has it
    const saved = page.waitForResponse((r) => /[/]gameday[/]set/.test(r.url()) && r.ok());
    if (save) await page.locator(save).click();
    else await box.press("Enter");
    await expect.poll(async () => (await deviceState(request))[key]).toBe(typed);
    await saved;
    await box.blur();
    // Saved: the box follows the panel again
    await panel(last, "Last");
    await expect(box).toHaveValue(last);
  });
}

test("a message box emptied and not saved stays empty, and one typed the same as the panel's follows it", async ({ page, request }) => {
  await reset(request, { msg: "Old", msgevery: 0 });
  await page.goto("/");
  await open(page, "display/message");
  const box = page.locator("#msgText");
  await expect(box).toHaveValue("Old");
  await box.fill("");
  await box.blur();
  await page.locator("#msgEvery").selectOption("5");
  await page.locator("#msgEvery").blur();
  await elsewhere(page, request, { msg: "Pints $3", msgevery: 10 }, "Second");
  await expect(box).toHaveValue("");
  await expect(page.locator("#msgEvery")).toHaveValue("5");
  await page.locator("#msgSave").click();
  await expectSet(request, { msg: "", msgurl: "", msgevery: "5" });
  await expect(page.locator("#toast")).toHaveText("Message off");
  // The box follows the panel again once the page has read back its own save
  await elsewhere(page, request, { msg: "Pints $3" }, "Between");
  await expect(box).toHaveValue("Pints $3");
  // Typed here, and the same saved from another phone: nothing left to save
  await box.fill("Quiz at 8");
  await box.blur();
  await elsewhere(page, request, { msg: "Quiz at 8" }, "Third");
  await expect(box).toHaveValue("Quiz at 8");
  await elsewhere(page, request, { msg: "Closed" }, "Last");
  await expect(box).toHaveValue("Closed");
});

test("text typed back to what the box had before another phone's save stays", async ({ page, request }) => {
  await reset(request, { msg: "Old" });
  await page.goto("/");
  await open(page, "display/message");
  const box = page.locator("#msgText");
  await expect(box).toHaveValue("Old");
  await box.fill("Pints $3");
  await box.blur();
  await elsewhere(page, request, { msg: "Quiz at 8" }, "Second");
  await expect(box).toHaveValue("Pints $3");
  await box.fill("Old");
  await box.blur();
  await elsewhere(page, request, { msg: "Quiz at 8" }, "Third");
  await expect(box).toHaveValue("Old");
  // The panel gets the same text: the box follows it again
  await elsewhere(page, request, { msg: "Old" }, "Fourth");
  await elsewhere(page, request, { msg: "Closed" }, "Last");
  await expect(box).toHaveValue("Closed");
});

test("a message with a space at its end, saved but the answer lost: the space stays while typing, and the box then follows the panel", async ({ page, request }) => {
  await reset(request, { msg: "Old" });
  await page.goto("/");
  await open(page, "display/message");
  const box = page.locator("#msgText");
  await expect(box).toHaveValue("Old");
  // The panel takes the save, and the page never hears of it
  await page.route("**/gameday/set?*", async (r) => { await r.fetch(); await r.abort(); });
  await box.fill("Pints $3 ");
  await page.locator("#msgSave").click();
  await expect(page.locator("#toast")).toHaveText(/Device did not respond/);
  expect((await deviceState(request)).msg).toBe("Pints $3");
  // Still typing: the panel's text without the space doesn't take it away
  await box.focus();
  await elsewhere(page, request, { msg: "Pints $3" }, "Second");
  await expect(box).toHaveValue("Pints $3 ");
  // The keyboard closed for a moment: the space is still there to type on from
  await box.blur();
  await elsewhere(page, request, { msg: "Pints $3" }, "Third");
  await expect(box).toHaveValue("Pints $3 ");
  await elsewhere(page, request, { msg: "Closed" }, "Last");
  await expect(box).toHaveValue("Closed");
});

test("a space typed at the end, the keyboard closed and a read: typing on keeps the space", async ({ page, request }) => {
  await reset(request, { msg: "Pizza" });
  await page.goto("/");
  await open(page, "display/message");
  const box = page.locator("#msgText");
  await expect(box).toHaveValue("Pizza");
  await box.press("Control+End");
  await box.pressSequentially(" ");
  await box.blur();
  await elsewhere(page, request, { msg: "Pizza" }, "Second");
  await box.press("Control+End");
  await box.pressSequentially("night");
  await expect(box).toHaveValue("Pizza night");
});

test("weather page: the town box, which can't be saved empty, takes the panel's town again when emptied", async ({ page, request }) => {
  const unknown = (town) => ({ town, wx: { place: "", lat: 0, lon: 0, lookup: 200, read: -1 } });
  await reset(request, unknown("nowhere"));
  await page.goto("/");
  await pickPage(page, "Weather");
  const box = page.locator("#ptTown");
  await expect(box).toHaveValue("nowhere");
  await box.fill("Lewisville");
  await box.blur();
  await elsewhere(page, request, unknown("neverland"), "Second");
  await expect(box).toHaveValue("Lewisville");
  await box.fill("");
  await box.blur();
  await elsewhere(page, request, unknown("neverland"), "Third");
  await expect(box).toHaveValue("neverland");
});

test("the game events card saves the heads-up and the webhook, refuses https, and sends a test", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/events");
  await expect(page.locator("#evCard")).toBeVisible();
  await expect(page.locator("#evPregame")).toHaveValue("15");
  await page.locator("#evPregame").selectOption("30");
  await expectSet(request, { pregame: "30" });
  // Its message comes once the panel has the choice, and would replace the next one.
  await expect(page.locator("#toast")).toHaveText("Heads-up 30 minutes before the start");

  await page.locator("#evHook").fill("https://example.com/hook");
  await page.locator("#evSave").click();
  await expect(page.locator("#toast")).toHaveText("Use plain http://, the panel posts on your home network");
  await page.locator("#evHook").fill("http://192.168.1.20:1880/gameday");
  await page.locator("#evSave").click();
  await expectSet(request, { hook: "http://192.168.1.20:1880/gameday" });
  await expect(page.locator("#toast")).toHaveText("Events go to that address too");
  await expect(page.locator("#evHookRead")).toHaveText("Nothing posted yet. The next event goes there.");

  await page.locator("#evTest").click();
  await expect.poll(() => actions(request)).toContainEqual({ do: "event_test" });
  await expect(page.locator("#toast")).toHaveText("Test event sent to Home Assistant, and on its way to your address");
});

test("a test event says it wasn't sent to Home Assistant when none is connected", async ({ page, request }) => {
  await reset(request, {}, ["noha"]);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/events");
  await toastLog(page);
  const said = () => page.evaluate(() => window.toastLog);
  await page.locator("#evTest").click();
  await expect.poll(said).toEqual(["Not sent: Home Assistant isn't connected"]);
  // With a web address too, and after a test already on the panel's count.
  await page.locator("#evHook").fill("http://192.168.1.20:1880/gameday");
  await page.locator("#evSave").click();
  await expect.poll(said).toContain("Events go to that address too");
  await page.locator("#evTest").click();
  await expect.poll(said).toContain("Home Assistant isn't connected, so only your address gets the test event");
  // Connected again
  await reset(request);
  await page.reload();
  await open(page, "device/events");
  await toastLog(page);
  await page.locator("#evTest").click();
  await expect.poll(said).toEqual(["Test event sent to Home Assistant"]);
});

test("a webhook or heads-up the panel couldn't write to flash isn't called saved, and Save tries again", async ({ page, request }) => {
  const LOST = "The panel couldn't save this. It works until the panel restarts, then the old setting is back. Press Save to try again.";
  await reset(request, {}, ["nosave_hook"]);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/events");
  await toastLog(page);
  const said = () => page.evaluate(() => window.toastLog);
  await page.locator("#evHook").fill("http://192.168.1.20:1880/gameday");
  await page.locator("#evSave").click();
  await expect.poll(said).toEqual(["The panel couldn't save this"]);
  await expect(page.locator("#evHookRead")).toHaveText(LOST);

  // The flash takes it on the second try, with the same address.
  await reset(request, { hook: "http://192.168.1.20:1880/gameday", hooksaved: false });
  await page.reload();
  await open(page, "device/events");
  await expect(page.locator("#evHookRead")).toHaveText(LOST);
  await toastLog(page);
  await page.locator("#evSave").click();
  await expect.poll(said).toEqual(["Events go to that address too"]);
  await expect(page.locator("#evHookRead")).toHaveText("Nothing posted yet. The next event goes there.");

  // The heads-up is in the same record, with or without an address.
  await reset(request, {}, ["nosave_hook"]);
  await page.reload();
  await open(page, "device/events");
  await toastLog(page);
  await page.locator("#evPregame").selectOption("30");
  await expect.poll(said).toEqual(["The panel couldn't save this"]);
  await expect(page.locator("#evHookRead")).toHaveText(LOST);
});

test("a webhook saved again that the panel takes a moment to apply isn't called unsaved", async ({ page, request }) => {
  await reset(request, { hook: "http://192.168.1.20:1880/gameday", hooksaved: false }, ["late_hook"]);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/events");
  await toastLog(page);
  await page.locator("#evSave").click();
  await expect.poll(() => page.evaluate(() => window.toastLog)).toEqual(["Events go to that address too"]);
  await expect(page.locator("#evHookRead")).toHaveText("Nothing posted yet. The next event goes there.");
});

test("a webhook the panel answers for but never takes isn't called saved, and an address with no host isn't sent", async ({ page, request }) => {
  await reset(request, {}, ["lost_hook"]);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/events");
  await toastLog(page);
  const said = () => page.evaluate(() => window.toastLog);
  await page.locator("#evHook").fill("http://:1880/gameday");
  await page.locator("#evSave").click();
  await expect.poll(said).toEqual(["Put a name or IP address after http://"]);
  expect(await sets(request)).toEqual([]);
  await page.locator("#evHook").fill("http://192.168.1.20:1880/gameday");
  await page.locator("#evSave").click();
  await expect.poll(said).toEqual(["Put a name or IP address after http://", "The panel hasn't confirmed this. Check it and save again."]);
});

test("the game events card says how the last post went, and hides on firmware without it", async ({ page, request }) => {
  await reset(request, { hook: "http://192.168.1.20/a", hookpost: { status: 200, sent: 3, dropped: 0 } });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/events");
  await expect(page.locator("#evHookRead")).toHaveText("Posting fine: 3 events delivered.");
  await reset(request, { hook: "http://192.168.1.20/a", hookpost: { status: 0, sent: 0, dropped: 0 } });
  await page.reload();
  await expect(page.locator("#evHookRead")).toHaveText("The last post got no answer. Check the address and that the listener is running.");
  await reset(request, { hook: "http://192.168.1.20/a", hookpost: { status: 200, sent: 1, dropped: 2, started: true } });
  await page.reload();
  await expect(page.locator("#evHookRead")).toHaveText("Posting fine: 1 event delivered, 2 never went out.");
  // No memory for the task that posts: status 0 too, but nothing was sent.
  await reset(request, { hook: "http://192.168.1.20/a", hookpost: { status: 0, sent: 0, dropped: 1, started: false } });
  await page.reload();
  await expect(page.locator("#evHookRead")).toHaveText("The panel was too low on memory to post the last event, so it's lost. The next event tries again.");
  await reset(request, { pregame: null, hook: null });
  await page.reload();
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#evCard"));
});

test("the message card says how the list's last read went, and hides on firmware without it", async ({ page, request }) => {
  const url = "https://example.com/messages.txt";
  await reset(request, { msgurl: url, msgread: { status: 200, entries: 412 } });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/message");
  await expect(page.locator("#msgUrl")).toHaveValue(url);
  await expect(page.locator("#msgRead")).toHaveText("The list has 412 entries.");
  await reset(request, { msgurl: url, msgread: { status: 404 } });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/message");
  await expect(page.locator("#msgRead")).toHaveText("That address answered with an error (HTTP 404). It tries again in a few minutes.");
  await reset(request, { msgurl: url, msgread: { status: 0 } });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/message");
  await expect(page.locator("#msgRead")).toHaveText("The panel couldn't reach that address. It tries again in a few minutes.");
  // A share link's page or a Wi-Fi sign-in page, with a list read before it or not.
  for (const msgread of [{ status: 0, page: true }, { status: 0, page: true, entries: 412 }]) {
    await reset(request, { msgurl: url, msgread });
    await page.goto("/");
    await tab(page, "display");
    await open(page, "display/message");
    await expect(page.locator("#msgRead")).toHaveText("That address opens a web page, not a text file. Use the link to the file itself. It tries again in a few minutes.");
  }

  await reset(request, { msg: null, msgurl: null, msgevery: null, msgread: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#msgCard"));
});

test("night schedule: off by default, its times, screen and brightness post, hidden on firmware without it", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  const pick = (name) => page.locator("#nightPick").getByRole("button", { name, exact: true });
  await open(page, "display/night");
  await expect(page.locator("#nightCtls")).toBeVisible();
  await expect(pick("Stay on")).toHaveAttribute("aria-pressed", "true");
  await expect(page.locator("#nightSet")).toBeHidden();
  await expect(page.locator("#nightbar")).toBeHidden();

  await pick("Dim").click();
  await expectSet(request, { night: "1", nightscreen: "1" });
  await expect(pick("Dim")).toHaveAttribute("aria-pressed", "true");
  await expect(page.locator("#nightSet")).toBeVisible();
  await expect(page.locator("#nightStart")).toHaveValue("23:00");
  await expect(page.locator("#nightEnd")).toHaveValue("07:00");
  await expect(page.locator("#nightLevelRow")).toBeVisible();
  await expect(page.locator("#row-display-night .rv")).toHaveText("11 PM to 7 AM, dim");

  await page.locator("#nightStart").fill("22:30");
  await page.locator("#nightStart").dispatchEvent("change");
  await expectSet(request, { nightstart: "22:30" });
  await expect(page.locator("#row-display-night .rv")).toHaveText("10:30 PM to 7 AM, dim");

  // The same start and end would be no night at all, so it isn't posted.
  await page.locator("#nightEnd").fill("22:30");
  await page.locator("#nightEnd").dispatchEvent("change");
  await expect(page.locator("#toast")).toContainText("different time");
  await expect(page.locator("#nightEnd")).toHaveValue("07:00");
  expect((await sets(request)).some((q) => q.nightend)).toBe(false);

  await page.locator("#nightLevel").fill("40");
  await page.locator("#nightLevel").dispatchEvent("change");
  await expectSet(request, { nightlevel: "40" });

  // Dark has no brightness to set.
  await pick("Go dark").click();
  await expectSet(request, { night: "1", nightscreen: "0" });
  await expect(page.locator("#nightLevelRow")).toBeHidden();
  await expect(page.locator("#nightHint")).toHaveText("The screen stays dark, even during a live game.");
  await pick("Dim").click();
  await expect(page.locator("#nightHint")).toHaveText("A live game, or a race, round or bout you follow, brings it back to full brightness.");
  await expect(page.locator("#nightHint")).toBeVisible();

  await reset(request, { night: null, night_now: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#nightCtls"));
});

test("game-day wake: off by default, its lead and after the game post, hidden on firmware without it", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  const sw = page.locator('.sw[data-set="wake"]');
  await open(page, "display/wake");
  await expect(page.locator("#wakeCtls")).toBeVisible();
  await expect(sw).not.toHaveClass(/\bon\b/);
  await expect(page.locator("#wakeLeadRow")).toBeHidden();
  await open(page, "display/after");
  await expect(page.locator("#afterGame")).toHaveValue("scoreboard");
  await expect(page.locator("#afterHint")).toHaveText("The final score, then your next game.");

  await open(page, "display/wake");
  await sw.click();
  await expectSet(request, { wake: "1" });
  await open(page, "display/wake");
  await expect(page.locator("#wakeLeadRow")).toBeVisible();
  await expect(page.locator("#wakeLead")).toHaveValue("15");
  await page.locator("#wakeLead").selectOption("30");
  await expectSet(request, { wakelead: "30" });

  await open(page, "display/after");
  await page.locator("#afterGame").selectOption("off");
  await expectSet(request, { after: "off" });
  await expect(page.locator("#afterHint")).toHaveText(
    "Once the final has been up a while, the panel turns off. It turns back on before the next game.");
  await page.locator("#afterGame").selectOption("clock");
  await expectSet(request, { after: "clock" });
  await expect(page.locator("#afterHint")).toContainText("shows the time and your next game");
  await page.locator("#afterGame").selectOption("effects");
  await expectSet(request, { after: "effects" });
  await expect(page.locator("#afterHint")).toContainText("whenever no game of yours is on, the panel plays the effect");
  await page.locator("#afterGame").selectOption("flights");
  await expectSet(request, { after: "flights" });
  await expect(page.locator("#afterHint")).toContainText("the panel shows the planes near your town until your next game is close");
  await page.locator("#afterGame").selectOption("weather");
  await expectSet(request, { after: "weather" });
  await expect(page.locator("#afterHint")).toContainText("the panel shows the weather for your town until your next game is close");

  // A message on Whenever no game is on wins over the page, and the hint says
  // so. Not with turns, for a list the panel can't read, or over Turn off.
  const covering = "Your message is covering Flights: it's set to show whenever no game is on. To see Flights, " +
    "change Show it under Message between games to a time, like Every 2 minutes.";
  const list = { after: "flights", msgevery: 0, msg: "", msgurl: "https://example.com/list.txt" };
  for (const [set, text] of [
    [{ after: "flights", msgevery: 0, msg: "Wings $5" }, covering],
    [{ after: "flights", msgevery: 2, msg: "Wings $5" }, "the panel shows the planes near your town"],
    [{ ...list, msgread: { status: 200, entries: 12 } }, covering],
    [{ ...list, msgread: { status: 404 } }, "the panel shows the planes near your town"],
    [{ after: "off", msgevery: 0, msg: "Wings $5" }, "the panel turns off"],
  ]) {
    await reset(request, { msgread: null, msgurl: "", ...set });
    await page.reload();
    await expect(page.locator("#afterHint")).toContainText(text);
  }
  await reset(request, { msg: null, msgurl: null, msgevery: null, msgread: null });

  // Off with the wake off says how to bring it back, and asleep says so.
  await reset(request, { after: "off", wake_now: "asleep" });
  await page.reload();
  await expect(page.locator("#afterHint")).toHaveText(
    "Off since the last game. Turn on for the game brings it back before the next one.");
  // With the wake off, the lead still shows while After the game uses it.
  await open(page, "display/wake");
  await expect(page.locator("#wakeLeadRow")).toBeVisible();

  // A lead the list lacks, set from an app, still shows.
  await reset(request, { wake: true, wakelead: 45 });
  await page.reload();
  await expect(page.locator("#wakeLead")).toHaveValue("45");

  await reset(request, { wake: null, wakelead: null, after: null, wake_now: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#wakeCtls"));
});

test("holiday effects: shown only with Show effects, on by default, posts holidayfx, hidden on firmware without it", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  const sw = page.locator('.sw[data-set="holidayfx"]');
  await expect(page.locator("#holidayRow")).toBeHidden();
  await open(page, "display/after");
  await page.locator("#afterGame").selectOption("effects");
  await expectSet(request, { after: "effects" });
  await expect(page.locator("#holidayRow")).toBeVisible();
  await expect(sw).toHaveClass(/\bon\b/);
  await sw.click();
  await expectSet(request, { holidayfx: "0" });
  await expect(sw).not.toHaveClass(/\bon\b/);
  await sw.click();
  await expectSet(request, { holidayfx: "1" });
  await page.locator("#afterGame").selectOption("clock");
  await expectSet(request, { after: "clock" });
  await expect(page.locator("#holidayRow")).toBeHidden();

  // Firmware from before it sends no holidayfx: no switch, even with Show effects.
  await reset(request, { after: "effects", holidayfx: null });
  await page.reload();
  await tab(page, "display");
  await open(page, "display/after");
  await expect(page.locator("#afterGame")).toHaveValue("effects");
  await expect(page.locator("#holidayRow")).toBeHidden();
  await reset(request, { after: null, holidayfx: null });
});

test("night mode says it is on, until when, and when a live game holds it off", async ({ page, request }) => {
  await reset(request, { night: true, nightscreen: false, night_now: "off" });
  await page.goto("/");
  await expect(page.locator("#nightbar")).toBeHidden();
  await expect(page.locator("#nightOffText")).toHaveText("Screen off for the night, until 7:00 AM. It stays off during a live game too.");

  await reset(request, { night: true, nightend: "06:30", night_now: "dim" });
  await page.reload();
  await expect(page.locator("#nightName")).toHaveText("Night mode until 6:30 AM");
  await expect(page.locator("#nightText")).toContainText("dimmed for the night");
  await expect(page.locator("#nightText")).toContainText("or a race, round or bout you follow, brings it back");
  await expect(page.locator("#nightText")).toBeVisible();

  await reset(request, { night: true, night_now: "game" });
  await page.reload();
  await expect(page.locator("#nightName")).toHaveText("Night mode paused");
  await expect(page.locator("#nightText")).toContainText("until 7:00 AM");
  await expect(page.locator("#nightText")).toContainText("Your live game, race, round or bout");
  await expect(page.locator("#nightText")).toBeVisible();

  await reset(request, { night: true, night_now: "" });
  await page.reload();
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#nightbar"));
});

test("night mode can be turned off for the rest of tonight and back on, from its bar or Panel on", async ({ page, request }) => {
  await reset(request, { night: true, nightscreen: false, night_now: "off" });
  await page.goto("/");
  // The screen off for the night: Panel on is off, says why, and has the button.
  const power = page.getByRole("switch", { name: "Panel on" });
  await expect(power).not.toBeChecked();
  await expect(page.locator("#nightOffText")).toContainText("Screen off for the night, until 7:00 AM");
  await expect(page.locator("#nightBtn")).toBeHidden();
  await expect(page.locator("#nightOn")).toHaveText("Turn on for tonight");
  await page.locator("#nightOn").click();
  await expect.poll(() => actions(request)).toContainEqual({ do: "night_skip" });
  await expect(power).toBeChecked();
  await expect(page.locator("#nightOff")).toBeHidden();
  await expect(page.locator("#nightName")).toHaveText("Night mode off until 11:00 PM");
  await expect(page.locator("#nightText")).toHaveText(
    "The panel is at normal brightness for the rest of tonight. Night mode starts again at 11:00 PM.");
  await expect(page.locator("#nightBtn")).toHaveText("Back to night mode");
  await page.locator("#nightBtn").click();
  await expect.poll(() => actions(request)).toContainEqual({ do: "night_resume" });
  await expect(page.locator("#nightOffText")).toContainText("until 7:00 AM");
  await expect(power).not.toBeChecked();
  // Panel on itself does the same.
  await power.click();
  await expect(page.locator("#nightOff")).toBeHidden();
  await expect(page.locator("#nightName")).toHaveText("Night mode off until 11:00 PM");

  // A live game, race, round or bout already has it lit: nothing to turn on.
  await reset(request, { night: true, night_now: "game" });
  await page.reload();
  await expect(page.locator("#nightName")).toHaveText("Night mode paused");
  await expect(page.locator("#nightBtn")).toBeHidden();

  // Panel on while the night has it dim skips the night too; off doesn't.
  await reset(request, { night: true, night_now: "dim" });
  await page.reload();
  await settingsIn(page);
  await expect(power).toBeChecked();
  await expect(page.locator("#nightOff")).toBeHidden();
  await power.click();
  await expect(power).not.toBeChecked();
  expect((await actions(request)).some((q) => q.do === "night_skip")).toBe(false);
  await power.click();
  await expect.poll(() => actions(request)).toContainEqual({ do: "night_skip" });
  await expect(page.locator("#nightName")).toHaveText("Night mode off until 11:00 PM");
});

test("Export downloads the settings, and Import restores a backup checked whole", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  await open(page, "device/backup");
  await expect(page.locator("#backup")).toBeVisible();
  const [download] = await Promise.all([page.waitForEvent("download"), page.click("#bkExport")]);
  expect(download.suggestedFilename()).toMatch(/^gameday-2f6a70-settings-\d{4}-\d\d-\d\d\.json$/);
  const saved = fs.readFileSync(await download.path(), "utf8");
  const doc = JSON.parse(saved);
  // Saved compact, the size the panel takes back.
  expect(saved).toBe(JSON.stringify(doc) + "\n");
  expect(doc).toMatchObject({ schema: 1, name: "gameday-2f6a70", mode: 4,
                              favs: ["nfl:6", "nfl:34", "ncaa:145"], live: [], down: true, panels: 2, brightness: 128, speed: 10 });
  await expect(page.locator("#bkNote")).toHaveText(/^Saved gameday-2f6a70-settings-/);

  const file = (name, body) => ({ name, mimeType: "application/json", buffer: Buffer.from(body) });
  const posts = async () => (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/settings");

  // Another panel's backup, with an empty remote slot, its own nickname and a
  // key from newer firmware. This panel keeps its own nickname.
  const backup = { ...doc, name: "gameday-aba970", nick: "Den", mode: 5, favs: ["mlb:15", "", "nfl:6"],
                   down: false, brightness: 60, sparkle: true };
  let asked = "";
  page.once("dialog", (d) => { asked = d.message(); d.accept(); });
  await page.setInputFiles("#bkFile", file("den.json", JSON.stringify(backup)));
  await expect(page.locator("#bkNote")).toHaveText(
    "Restored. This panel kept its own nickname. This panel's firmware doesn't have: sparkle.");
  expect(asked).toBe("Replace this panel's settings with den.json (saved from gameday-aba970)? Wi-Fi networks and the WiZmote pairing stay as they are, and so do this panel's nickname and panel size.");
  const st = await deviceState(request);
  expect(st.nick).toBe("");
  expect(st.mode).toBe(5);
  expect(st.down).toBe(false);
  expect(st.favs.map((t) => t.abbr || "")).toEqual(["ATL", "", "DAL", ""]);
  expect((await (await request.get("/gameday/settings")).json()).brightness).toBe(60);

  // One bad value refuses the whole file.
  page.once("dialog", (d) => d.accept());
  await page.setInputFiles("#bkFile", file("bad.json", JSON.stringify({ ...doc, mode: "4" })));
  await expect(page.locator("#bkNote")).toHaveText("Not restored: mode should be a whole number. Nothing was changed.");
  expect((await deviceState(request)).mode).toBe(5);

  // Not a backup, or the owner says no: nothing is sent.
  const sent = (await posts()).length;
  await page.setInputFiles("#bkFile", file("notes.json", "[1, 2]"));
  await expect(page.locator("#bkNote")).toHaveText("That file isn't a settings backup.");
  page.once("dialog", (d) => d.dismiss());
  await page.setInputFiles("#bkFile", file("again.json", JSON.stringify(doc)));
  await sleep(300);
  expect((await posts()).length).toBe(sent);
  expect((await deviceState(request)).favs[0].abbr).toBe("ATL");

  // An indented file over 4 KB (older pages saved them that way) goes in,
  // sent compact.
  const roomy = JSON.stringify(doc, null, 2).replace(/\n/g, "\n" + " ".repeat(40));
  expect(roomy.length).toBeGreaterThan(4096);
  page.once("dialog", (d) => d.accept());
  await page.setInputFiles("#bkFile", file("roomy.json", roomy));
  await expect(page.locator("#bkNote")).toHaveText(/^Restored\./);
  expect((await posts()).at(-1).body).toBe(JSON.stringify(doc));
  expect((await deviceState(request)).favs[0].abbr).toBe("DAL");
});

test("Import of this panel's own backup with another layout waits out the restart", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/backup");
  await expect(page.locator("#backup")).toBeVisible();
  let asked = "";
  page.once("dialog", (d) => { asked = d.message(); d.accept(); });
  await page.setInputFiles("#bkFile", { name: "one.json", mimeType: "application/json",
                                        buffer: Buffer.from(JSON.stringify({ schema: 1, name: "gameday-2f6a70", panels: 1 })) });
  await tab(page, "board");
  await expect(page.locator("#gone")).toHaveText("Restarting with the restored panel size. This page reconnects when the panel is back.");
  expect(asked).toBe("Replace this panel's settings with one.json? Wi-Fi networks and the WiZmote pairing stay as they are.");
  expect((await deviceState(request)).panels).toBe(1);
});

test("Import of another panel's backup keeps this panel's layout", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/backup");
  await expect(page.locator("#backup")).toBeVisible();
  page.once("dialog", (d) => d.accept());
  await page.setInputFiles("#bkFile", { name: "small.json", mimeType: "application/json",
                                        buffer: Buffer.from(JSON.stringify({ schema: 1, name: "gameday-aba970", panels: 1, down: false })) });
  await expect(page.locator("#bkNote")).toHaveText("Restored. This panel kept its own panel size.");
  await expect(page.locator("#gone")).toBeHidden();
  const st = await deviceState(request);
  expect(st.panels).toBe(2);
  expect(st.down).toBe(false);
});

test("Import of this panel's own backup with Serpentine on waits out the restart, and says so when it didn't save", async ({ page, request }) => {
  const own = { name: "own.json", mimeType: "application/json",
                buffer: Buffer.from(JSON.stringify({ schema: 1, name: "gameday-2f6a70", panels: 2, rows: 2, serpentine: true })) };
  await reset(request, { panels: 2, rows: 2 }, ["nosave"]);
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  await open(page, "device/backup");
  await expect(page.locator("#backup")).toBeVisible();
  page.once("dialog", (d) => d.accept());
  await page.setInputFiles("#bkFile", own);
  // Only Serpentine changes, so it isn't the panel size that restarts it.
  await tab(page, "board");
  await expect(page.locator("#gone")).toHaveText("Restarting with the restored settings. This page reconnects when the panel is back.");
  await expect(page.locator("#toast")).toHaveText("The panel didn't save that change, so it isn't restarting. Try again.", { timeout: 15000 });
  await expect(page.locator("#gone")).toBeHidden();
  expect((await deviceState(request)).serpentine).toBe(false);

  await reset(request, { panels: 2, rows: 2 });
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  page.once("dialog", (d) => d.accept());
  await open(page, "device/backup");
  await page.setInputFiles("#bkFile", own);
  await tab(page, "board");
  await expect(page.locator("#gone")).toHaveText("Restarting with the restored settings. This page reconnects when the panel is back.");
  expect((await deviceState(request)).serpentine).toBe(true);
});

test("Import of another panel's backup keeps this panel's Serpentine and names it", async ({ page, request }) => {
  await reset(request, { panels: 2, rows: 2 });
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  await open(page, "device/backup");
  await expect(page.locator("#backup")).toBeVisible();
  let asked = "";
  page.once("dialog", (d) => { asked = d.message(); d.accept(); });
  await page.setInputFiles("#bkFile", { name: "den.json", mimeType: "application/json",
                                        buffer: Buffer.from(JSON.stringify({ schema: 1, name: "gameday-aba970", serpentine: true, down: false })) });
  await expect(page.locator("#bkNote")).toHaveText("Restored. This panel kept its own Serpentine setting.");
  expect(asked).toBe("Replace this panel's settings with den.json (saved from gameday-aba970)? Wi-Fi networks and the WiZmote pairing stay as they are, and so do this panel's nickname, panel size and Serpentine.");
  await expect(page.locator("#gone")).toBeHidden();
  expect((await deviceState(request)).serpentine).toBe(false);
});

test("the backup section shows without a download at page open, and hides when Export finds firmware without it", async ({ page, request }) => {
  await reset(request, {}, ["settings"]);
  const reads = [];
  page.on("request", (r) => { if (new URL(r.url()).pathname === "/gameday/settings") reads.push(r.method()); });
  // Page open asked for the backup right after the saved networks.
  const networks = page.waitForRequest((r) => new URL(r.url()).pathname === "/gameday/wifi");
  await page.goto("/");
  await networks;
  await settled(page);
  expect(reads).toEqual([]);
  await tab(page, "device");
  await open(page, "device/backup");
  await expect(page.locator("#backup")).toBeVisible();
  await page.click("#bkExport");
  await expect(page.locator("#backup")).toBeHidden();
  expect(reads).toEqual(["GET"]);
});

// Each state read is a copy of the whole document on the panel's one web
// server task, the one that also takes saves. These tests count them on a
// clock they move themselves, and count what the page has done: liveEvents,
// the stream's events after its opening list (ESPHome's state shape, no
// name) that the page has handled; stateRead, the state reads whose answer
// it has taken in; setsHandled, the saves whose answer it has handled. A hidden tab is set by hand (tabHidden), as headless
// Chromium shows every page.
const stateReads = (page) => {
  const reads = { n: 0 };
  page.on("request", (r) => { if (new URL(r.url()).pathname === "/gameday/state") reads.n++; });
  return reads;
};
const counted = (page) => page.addInitScript(() => {
  window.tabHidden = false;
  Object.defineProperty(Document.prototype, "hidden", { configurable: true, get: () => window.tabHidden });
  Object.defineProperty(Document.prototype, "visibilityState", { configurable: true, get: () => (window.tabHidden ? "hidden" : "visible") });
  window.liveEvents = 0;
  const listen = EventSource.prototype.addEventListener;
  EventSource.prototype.addEventListener = function (type, fn, opts) {
    const f = type !== "state" ? fn : function (ev) {
      try { fn.call(this, ev); } finally { if (JSON.parse(ev.data).name === undefined) window.liveEvents++; }
    };
    return listen.call(this, type, f, opts);
  };
  // A save's answer is handled in the promise callbacks that follow its
  // fetch. A message is a task, which the page's clock doesn't hold, and it
  // runs after those callbacks, so this counts saves the page has handled.
  window.setsHandled = 0;
  const fetch0 = window.fetch;
  window.fetch = function (url, init) {
    const p = fetch0.call(this, url, init);
    if (String(url).startsWith("/gameday/set")) {
      const done = () => { const c = new MessageChannel(); c.port1.onmessage = () => { window.setsHandled++; }; c.port2.postMessage(0); };
      p.then(done, done);
    }
    return p;
  };
  // fetchState doesn't wait on anything after the body, so once this
  // counts, the read is done.
  window.stateRead = 0;
  const json = Response.prototype.json;
  Response.prototype.json = async function () {
    const v = await json.call(this);
    if (new URL(this.url).pathname === "/gameday/state") window.stateRead++;
    return v;
  };
});
const pageCount = (page, name) => page.evaluate((n) => window[n], name);
// An entity's update, handled by the page. The mock sends updates after the
// stream's opening list, so the first one handled means the list was too.
const pushed = async (page, request, name, state) => {
  const n = await pageCount(page, "liveEvents");
  await push(request, name, state);
  await expect.poll(() => pageCount(page, "liveEvents")).toBe(n + 1);
};
const setHidden = (page, on) => page.evaluate((on) => {
  window.tabHidden = on;
  document.dispatchEvent(new Event("visibilitychange"));
}, on);
// The page sends one more request and the test sees it, so every request
// the page sent before it has been counted.
const settled = async (page) => {
  const mark = "/_settled" + Math.random().toString(36).slice(2);
  const seen = page.waitForRequest((r) => r.url().includes(mark));
  await page.evaluate((m) => { fetch(m).catch(() => {}); }, mark);
  await seen;
};
// Opens the page with its clock stopped, so a slow machine's opening never
// reaches the 15 s poll, and waits until the first read is in and the stream
// has listed every entity (an RSSI update, which reads nothing, comes after
// the list).
const openCounted = async (page, request) => {
  await counted(page);
  await page.clock.install();
  await stopClock(page);
  const reads = stateReads(page);
  await page.goto("/");
  await expect(page.locator("#gstate")).toHaveText("UPCOMING");
  await expect.poll(() => pageCount(page, "stateRead")).toBe(1);
  await pushed(page, request, "RSSI");
  return reads;
};

test("page open reads the state once, not again for the stream's first events or its opening", async ({ page, request }) => {
  await reset(request);
  const reads = await openCounted(page, request);
  // Past any read the stream's opening or its first events would ask for.
  await page.clock.runFor(2000);
  await settled(page);
  expect(reads.n).toBe(1);
  // A board update after that still reads it.
  await pushed(page, request);
  await page.clock.runFor(200);
  await expect.poll(() => reads.n).toBe(2);
});

test("the 15 s poll runs only when no read came for 15 s, and a hidden tab reads nothing until it's shown", async ({ page, request }) => {
  await reset(request);
  const reads = await openCounted(page, request);
  // A board update reads at once (150 ms) ...
  await pushed(page, request);
  await page.clock.runFor(200);
  await expect.poll(() => pageCount(page, "stateRead")).toBe(2);
  // ... and puts the poll 15 s after it: none at 14 s, one by 16 s.
  await page.clock.runFor(14000);
  await settled(page);
  expect(reads.n).toBe(2);
  await page.clock.runFor(2000);
  await expect.poll(() => pageCount(page, "stateRead")).toBe(3);
  // Hidden: board updates and a minute of polls read nothing.
  await setHidden(page, true);
  for (let i = 0; i < 3; i++) {
    await pushed(page, request);
    await page.clock.runFor(1000);
  }
  await page.clock.runFor(60000);
  await settled(page);
  expect(reads.n).toBe(3);
  // Shown again: one read, at once, and nothing more before the next poll.
  await setHidden(page, false);
  await expect.poll(() => pageCount(page, "stateRead")).toBe(4);
  await page.clock.runFor(14000);
  await settled(page);
  expect(reads.n).toBe(4);
});

test("a read asked for while one is out runs after it only to read back a save", async ({ page, request }) => {
  await reset(request);
  const reads = await openCounted(page, request);
  await tab(page, "display");
  const field = page.locator('.sw[data-set="field"]');
  await expect(field).toHaveAttribute("aria-checked", "true");
  // The next read is held until the test lets it go.
  let release;
  await page.route("**/gameday/state*", async (route) => {
    const res = await route.fetch();
    await new Promise((ok) => { release = ok; });
    await route.fulfill({ response: res });
  });
  // A board update during a read brings nothing more.
  await pushed(page, request);
  await page.clock.runFor(200);
  await expect.poll(() => reads.n).toBe(2);
  await pushed(page, request);
  await page.clock.runFor(200);
  await expect.poll(() => !!release).toBe(true);
  release();
  await expect.poll(() => pageCount(page, "stateRead")).toBe(2);
  await page.clock.runFor(2000);
  await settled(page);
  expect(reads.n).toBe(2);
  // A save answered during a read gets one read after it.
  release = null;
  await pushed(page, request);
  await page.clock.runFor(200);
  await expect.poll(() => reads.n).toBe(3);
  await open(page, "display/field");
  await field.click();
  await expectSet(request, { field: "0" });
  await expect.poll(() => pageCount(page, "setsHandled")).toBe(1);
  await page.clock.runFor(500);  // its read-back, asked for while the read is held
  await settled(page);
  expect(reads.n).toBe(3);
  await expect.poll(() => !!release).toBe(true);
  const first = release;
  release = null;
  first();
  await expect.poll(() => reads.n).toBe(4);
  await expect.poll(() => !!release).toBe(true);
  release();
  await expect.poll(() => pageCount(page, "stateRead")).toBe(4);
  await page.clock.runFor(2000);
  await settled(page);
  expect(reads.n).toBe(4);
  await expect(field).toHaveAttribute("aria-checked", "false");
});

test("an install's progress events read the firmware detail only when its state changes", async ({ page, request }) => {
  await reset(request);
  const fw = { id: "update/Firmware", domain: "update", name: "Firmware", state: "INSTALLING", summary: "", release_url: "",
    value: "1.5.4", current_version: "1.5.4" };
  let detail = 0;
  await page.route("**/update/Firmware*", (route) => { detail++; return route.fulfill({ json: fw }); });
  await counted(page);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/updates");
  await expect(page.locator("#fw")).toBeVisible();
  // One read when the stream lists it, and one when the state changes.
  await expect.poll(() => detail).toBe(1);
  await pushed(page, request, "Firmware", "UPDATE AVAILABLE");
  await expect.poll(() => detail).toBe(2);
  // The install's progress events repeat the state that read came back with.
  for (let i = 0; i < 3; i++) await pushed(page, request, "Firmware", "INSTALLING");
  await settled(page);
  expect(detail).toBe(2);
});

// These five were missing from the page's list of settings it holds while a
// post is out, so a tap showed only when a read came back.
test("Live pictures and update switches hold their tap through a slow read", async ({ page, request }) => {
  await reset(request, { autoupd: false, beta: false });
  await page.goto("/");
  await slowReads(page, 1000);
  await tab(page, "display");
  const field = page.locator('.sw[data-set="field"]');
  await expect(field).toHaveAttribute("aria-checked", "true");
  await open(page, "display/field");
  await field.click();
  // At once, not when the slow read lands.
  expect(await field.getAttribute("aria-checked")).toBe("false");
  for (const end = Date.now() + 2500; Date.now() < end; await sleep(100))
    expect(await field.getAttribute("aria-checked")).toBe("false");
  await expectSet(request, { field: "0" });
  await tab(page, "device");
  const beta = page.locator('.sw[data-set="beta"]');
  await open(page, "device/updates");
  await beta.click();
  expect(await beta.getAttribute("aria-checked")).toBe("true");
  for (const end = Date.now() + 2500; Date.now() < end; await sleep(100))
    expect(await beta.getAttribute("aria-checked")).toBe("true");
});

test("a Panel on tap the panel never gets goes back", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  const power = page.locator("#quickCtls .sw");
  await expect(power).toHaveAttribute("aria-checked", "true");
  await page.route("**/light/**", (route) => route.abort());
  await power.click();
  await expect(page.locator("#toast")).toContainText("Device did not respond");
  await expect(power).toHaveAttribute("aria-checked", "true");
});

test("a mode tap says the mode's name alone", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await settingsIn(page);
  await page.locator('#modes button[data-mode="5"]').click();
  await expect(page.locator("#toast")).toHaveText("Live games");
});

test("a settings save the panel never answers gives up after 8 seconds and the switch goes back", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  const sw = page.locator('.sw[data-set="play"]');
  await expect(sw).toHaveAttribute("aria-checked", "true");
  await page.route("**/gameday/set?*", () => {});  // never answered
  await open(page, "display/line");
  await sw.click();
  await expect(sw).toHaveAttribute("aria-checked", "false");
  await expect(page.locator("#toast")).toHaveText("Device did not respond (no answer). Try again.", { timeout: 10000 });
  await expect(sw).toHaveAttribute("aria-checked", "true");
});

// The mock's "hang" takes the connection and never answers, as a panel that
// lost power mid-request does. The tests move the page's clock past its
// limit on an unanswered post (ANSWER_MS in app.js) once the post is held.
const ANSWER_MS = 8000;
const hang = (request, start, state) => request.post("/_reset", { data: { state, hang: start } });
const hung = async (request, path) =>
  (await (await request.get("/_log")).json()).filter((p) => p.hung && p.path.startsWith(path)).length;

test("a Panel on tap the panel takes and never answers gives up after 8 seconds, once, and the switch goes back", async ({ page, request }) => {
  await hang(request, "/light/");
  await page.clock.install();
  await page.goto("/");
  const power = page.locator("#quickCtls .sw");
  await expect(power).toHaveAttribute("aria-checked", "true");
  await power.click();
  await expect.poll(() => hung(request, "/light/")).toBe(1);
  await page.clock.fastForward(ANSWER_MS);
  await expect(page.locator("#toast")).toHaveText("Device did not respond (no answer). Try again.");
  await expect(power).toHaveAttribute("aria-checked", "true");
  // post() says so only after its last try, so a second try would have been held too.
  expect(await hung(request, "/light/")).toBe(1);
});

test("a setup screen post the panel never answers holds the settings after it for 8 seconds, not for good", async ({ page, request }) => {
  await hang(request, "/gameday/set?walk=1", NEW_PANEL);
  await page.clock.install();
  await page.goto("/");
  await expect(page.getByRole("button", { name: /^Quick start/ })).toBeVisible();
  await expect.poll(() => hung(request, "/gameday/set")).toBe(1);
  await page.locator("#wizClose").click();
  await tab(page, "display");
  await open(page, "display/line");
  await page.locator('.sw[data-set="play"]').click();
  await page.clock.fastForward(ANSWER_MS);
  await expectSet(request, { play: "0" });
  await expect.poll(() => walks(request)).toEqual(["1", "0"]);
});

const LATE = "The panel didn't answer. Check the list before you try again.";
// The page gives a file 30 seconds, and a second more for each 8 KB (sendMs in app.js).
test("a picture the panel stops answering in the middle of says so, and the next one goes", async ({ page, request }) => {
  await hang(request, "/gameday/picture");
  await page.clock.install();
  await page.goto("/");
  await settingsIn(page);
  await open(page, "display/pictures");
  const blue = { name: "blue.png", mimeType: "image/png",
    buffer: fs.readFileSync(require("path").join(__dirname, "../fixtures/pictures/blue.png")) };
  await page.setInputFiles("#picFile", blue);
  await expect.poll(() => hung(request, "/gameday/picture")).toBe(1);
  await page.clock.fastForward(29000);
  await expect(page.locator("#picNote")).toHaveText("Sending...");
  await page.clock.fastForward(2000);
  await expect(page.locator("#picNote")).toHaveText(LATE);
  await reset(request);
  await page.locator("#picFile").evaluate((i) => { i.value = ""; });
  await page.setInputFiles("#picFile", blue);
  await expect(page.locator("#picNote")).toHaveText(PIC_NEXT);
});

const RESTORE_LATE = "The panel didn't answer, so the backup may have been restored. Check the settings, or restore it again.";
for (const cut of [false, true]) test("a restore the panel never answers says it may be in" + (cut ? ", and so does one cut off after its first line" : ""), async ({ page, request }) => {
  await reset(request);
  const doc = await (await request.get("/gameday/settings")).json();
  await hang(request, "/gameday/settings");
  await page.clock.install();
  // An answer that starts, says 200 and stops there.
  if (cut) await page.addInitScript(() => {
    const real = window.fetch;
    window.fetch = (url, init) => {
      if (url !== "/gameday/settings" || !init || init.method !== "POST") return real(url, init);
      real(url, init).catch(() => {});
      return Promise.resolve(new Response(new ReadableStream({
        start: (c) => init.signal.addEventListener("abort", () => c.error(new DOMException("cut off", "AbortError"))),
      })));
    };
  });
  // The page's own reads of the settings are answered; the restore's post isn't.
  await page.route("**/gameday/settings?*", (route) => route.fulfill({ json: doc }));
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/backup");
  page.once("dialog", (d) => d.accept());
  await page.setInputFiles("#bkFile", { name: "den.json", mimeType: "application/json", buffer: Buffer.from(JSON.stringify(doc)) });
  await expect.poll(() => hung(request, "/gameday/settings")).toBe(1);
  await page.clock.fastForward(33000);
  await expect(page.locator("#bkNote")).toHaveText(RESTORE_LATE);
});

// The panel takes these posts and says 200, and the connection drops before
// the body: route.fulfill can't, so the page's fetch does it.
const dropBody = (page, path, times = 1) => page.addInitScript(([path, times]) => {
  const real = window.fetch;
  window.dropped = 0;
  window.fetch = async (url, init) => {
    const r = await real(url, init);
    if (url !== path || !init || init.method !== "POST" || window.dropped >= times) return r;
    window.dropped++;
    return new Response(new ReadableStream({ start: (c) => c.error(new TypeError("network error")) }), { status: r.status });
  };
}, [path, times]);

test("a restore whose answer drops after its 200 isn't called restored, and the page shows what the panel has", async ({ page, request }) => {
  await reset(request);
  const doc = await (await request.get("/gameday/settings")).json();
  await dropBody(page, "/gameday/settings");
  await page.goto("/");
  await expect(page.locator('#modes button[data-mode="4"]')).toHaveAttribute("aria-pressed", "true");
  await tab(page, "device");
  await open(page, "device/backup");
  await page.clock.install();
  await stopClock(page);  // so no poll reads the state, only what the restore asks for
  page.once("dialog", (d) => d.accept());
  await page.setInputFiles("#bkFile", { name: "den.json", mimeType: "application/json", buffer: Buffer.from(JSON.stringify({ ...doc, mode: 5 })) });
  await expect(page.locator("#bkNote")).toHaveText(RESTORE_LATE);
  expect((await deviceState(request)).mode).toBe(5);
  await page.clock.runFor(1000);
  await expect(page.locator('#modes button[data-mode="5"]')).toHaveAttribute("aria-pressed", "true");
});

test("a playlist save whose answer drops after its 200 isn't made twice, though another phone renames a playlist right then", async ({ page, request }) => {
  await reset(request, { lists: [{ n: "Football", f: [0] }] });
  await dropBody(page, "/gameday/settings");
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/playlists");
  const rows = page.locator("#listCtls .plist");
  await expect(rows).toHaveCount(1);
  // The other phone's rename, before the page reads the panel again.
  let renamed = false;
  await page.route("**/gameday/state?_=*", async (route) => {
    if (!renamed && (await page.evaluate(() => window.dropped))) {
      renamed = true;
      const { lists } = await (await request.get("/gameday/settings")).json();
      await request.post("/gameday/settings", { data: { schema: 1, lists: [{ ...lists[0], n: "Sundays" }, ...lists.slice(1)] } });
    }
    await route.fallback();
  });
  await page.locator("#listAdd").click();
  await expect(page.locator("#toast")).toHaveText("Device did not respond (no answer). Try again.");
  await expect(rows).toHaveCount(2);
  expect(renamed).toBe(true);
  expect((await (await request.get("/gameday/settings")).json()).lists.map((l) => l.n)).toEqual(["Sundays", "Playlist 2"]);
});

test("a tap right after a playlist save whose answer drops after its 200 doesn't undo that save", async ({ page, request }) => {
  await reset(request, { lists: [{ n: "Sundays", f: [0] }] });
  const before = await deviceState(request);
  await dropBody(page, "/gameday/settings");
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/playlists");
  const box = page.locator("#listCtls .plist").first();
  const only = box.getByRole("switch", { name: "Only this list's games Sundays" });
  await expect(only).toHaveAttribute("aria-checked", "false");
  // The panel answers a save before it applies it: two reads after it still have the old list.
  let old = 2;
  await page.route("**/gameday/state?_=*", async (route) => {
    if (old && (await page.evaluate(() => window.dropped))) { old--; return route.fulfill({ json: before }); }
    return route.fallback();
  });
  // Both taps before the first one's answer.
  await page.evaluate(() => {
    document.querySelector('[aria-label="Only this list\'s games Sundays"]').click();
    const today = document.querySelector('[aria-label="Only today\'s games Sundays"]');
    today.value = "1";
    today.dispatchEvent(new Event("change"));
  });
  const kept = async () => { const [l] = (await (await request.get("/gameday/settings")).json()).lists; return [l.only, l.today]; };
  await expect.poll(async () => (await kept())[1], { timeout: 15000 }).toBe(true);
  expect(await kept()).toEqual([true, true]);
  expect(old).toBe(0);
  await expect(only).toHaveAttribute("aria-checked", "true");
});

test("Keep score: a tap whose answer drops after its 200 keeps the game up, with the panel's score", async ({ page, request }) => {
  await reset(request, {});
  await request.post("/gameday/keep", { form: { do: "start", game: "pingpong", left: "Sam", right: "Alex" } });
  await dropBody(page, "/gameday/keep");
  await page.goto("/#keep");
  await expect(keeper(page)).toBeVisible();
  await page.locator(".khalf").first().click();
  await expect(page.locator("#toast")).toHaveText(/^Device did not respond/);
  await expect(page.locator(".khalf b").first()).toHaveText("1");
  await expect(keeper(page)).toBeVisible();
  expect((await keepDoc(request)).sides[0].score).toBe(1);
});

// A Wi-Fi card post the panel takes (or, with lost, never gets) and the page never hears back about.
const unheard = async (page, glob, lost) => {
  const taken = [];
  await page.route(glob, async (route) => {
    if (route.request().method() !== "POST") return route.fallback();
    if (!lost) await route.fetch();
    taken.push(route.request().url());
  });
  return taken;
};

test("a network saved without the answer arriving shows in the list, and Save comes back after 8 seconds", async ({ page, request }) => {
  const f = await netForm(page, request);
  const taken = await unheard(page, "**/gameday/wifi");
  await page.clock.install();
  await f.add("Lake", "lakepass1");
  await expect(page.locator("#netSave")).toBeDisabled();
  await expect.poll(() => taken.length).toBe(1);
  await page.clock.fastForward(ANSWER_MS);
  await expect(f.msg).toHaveText(LATE);
  await expect(page.locator("#netSave")).toBeEnabled();
  await expect(f.rows).toHaveCount(3);
  await expect(f.rows.nth(1).locator("label")).toContainText("Lake");
});

test("a saved network's new password with no answer says to save it again", async ({ page, request }) => {
  const f = await netForm(page, request, [{ ssid: "Home", connected: true }, { ssid: "Cabin", connected: false }]);
  const taken = await unheard(page, "**/gameday/wifi", true);
  page.on("dialog", (d) => d.accept());
  await page.clock.install();
  await f.add("Cabin", "newcabinpass");
  await expect.poll(() => taken.length).toBe(1);
  await page.clock.fastForward(ANSWER_MS);
  await expect(f.msg).toHaveText("The panel didn't answer, so it may still have the old password for Cabin. Save it again.");
  await expect(page.locator("#netSave")).toBeEnabled();
});

test("a switch that never reached the panel isn't blamed on the password that failed before it", async ({ page, request }) => {
  const f = await netForm(page, request);
  const taken = await unheard(page, "**/gameday/wifi?switch=*", true);
  await page.route("**/gameday/wifi?_=*", async (route) => {
    const r = await route.fetch();
    await route.fulfill({ response: r, json: { ...(await r.json()), failed: "Cabin" } });
  });
  page.on("dialog", (d) => d.accept());
  await page.clock.install();
  await f.add("Cabin", "cabinpass");
  await expect.poll(async () => { await page.clock.runFor(1500); return taken.length; }).toBe(1);
  await page.clock.fastForward(ANSWER_MS);
  await expect(f.msg).toHaveText("The panel didn't answer. Checking whether it switches to Cabin…");
  await expect.poll(async () => { await page.clock.runFor(1000); return f.msg.textContent(); }, { timeout: 20000 })
    .not.toContain("Checking");
  await expect(f.msg).toHaveText("The panel can't switch to Cabin right now. It's still on Home.");
});

test("a four-picture card delete with no answer looks again, and one already gone counts as deleted", async ({ page, request }) => {
  await reset(request, { pics: [{ s: 1, k: "png", w: 64, h: 64, b: 900, f: 1, id: 7 }] });
  await page.goto("/");
  await open(page, "display/pictures");
  const del = page.locator("#picList button");
  await expect(del).toHaveCount(1);
  page.on("dialog", (d) => d.accept());
  await page.clock.install();
  let mode = "lost";
  await page.route("**/gameday/picture?delete=*", (route) => { if (mode === "gone") return route.fulfill({ status: 404, json: {} }); mode = "gone"; });
  await del.click();
  await expect.poll(() => mode).toBe("gone");
  const looked = page.waitForRequest("**/gameday/state*");
  await page.clock.fastForward(ANSWER_MS);
  await expect(page.locator("#toast")).toHaveText(LATE);
  await page.clock.runFor(100);
  await looked;
  await del.click();
  await expect(page.locator("#toast")).toHaveText("Picture deleted");
});

test("a network forgotten without the answer arriving leaves the list, and one not forgotten can be tried again", async ({ page, request }) => {
  page.on("dialog", (d) => d.accept());
  for (const lost of [false, true]) {
    const f = await netForm(page, request);
    const taken = await unheard(page, "**/gameday/wifi?forget=*", lost);
    await page.clock.install();
    await expect(f.rows).toHaveCount(2);
    await f.rows.nth(0).locator("button").click();
    await expect.poll(() => taken.length).toBe(1);
    await page.clock.fastForward(ANSWER_MS);
    await expect(page.locator("#toast")).toHaveText(LATE);
    await expect.poll(async () => { await page.clock.runFor(1000); return f.rows.count(); }, { timeout: 20000 }).toBe(lost ? 2 : 1);
    await expect(f.rows.nth(0).locator("label small")).toHaveText("Connected");
    await expect(f.rows.nth(0).locator("button")).toBeEnabled();
    await page.unrouteAll();
  }
});

for (const [at, name] of [[0, "Home"], [1, "iPhone"]])
  test(`a second Forget on ${name}, gone since a first one whose answer was lost, says it's forgotten`, async ({ page, request }) => {
    const f = await netForm(page, request, [{ ssid: "Home", connected: true }, { ssid: "iPhone", connected: false }]);
    page.on("dialog", (d) => d.accept());
    const taken = await unheard(page, "**/gameday/wifi?forget=*");
    await page.route("**/gameday/wifi?_=*", (route) => route.abort());  // the list isn't read either
    await page.clock.install();
    await f.rows.nth(at).locator("button").click();
    await expect.poll(() => taken.length).toBe(1);
    await page.clock.fastForward(ANSWER_MS);
    await expect(page.locator("#toast")).toHaveText(LATE);
    await expect(f.rows).toHaveCount(2);
    // The panel answers again: 404, as it no longer has the network.
    await page.unrouteAll();
    await f.rows.nth(at).locator("button").click();
    await expect(page.locator("#toast")).toHaveText("Forgot " + name);
    await expect(f.rows).toHaveCount(1);
    await expect(f.rows.nth(0).locator("label small")).toHaveText("Connected");
  });

for (const [lost, said] of [[false, "The panel is on Cabin now."], [true, "The panel can't switch to Cabin right now. It's still on Home."]])
  test("a switch the page never hears back about is looked up: " + said, async ({ page, request }) => {
    const f = await netForm(page, request);
    const taken = await unheard(page, "**/gameday/wifi?switch=*", lost);
    page.on("dialog", (d) => d.accept());
    await page.clock.install();
    await f.add("Cabin", "cabinpass");
    await expect.poll(async () => { await page.clock.runFor(1500); return taken.length; }).toBe(1);
    await page.clock.fastForward(ANSWER_MS);
    await expect(f.msg).toHaveText("The panel didn't answer. Checking whether it switches to Cabin…");
    await expect.poll(async () => { await page.clock.runFor(1000); return f.msg.textContent(); }, { timeout: 20000 }).toBe(said);
  });

test("a look for networks that never reached the panel doesn't say there are none", async ({ page, request }) => {
  await netForm(page, request);
  // The panel's last scan can still hold the one network it joined.
  await page.route("**/gameday/wifi?_=*", async (route) => {
    const r = await route.fetch();
    await route.fulfill({ response: r, json: { ...(await r.json()), nearby: [{ ssid: "Home", rssi: -50, auth: true }] } });
  });
  const taken = await unheard(page, "**/gameday/wifi?scan=1", true);
  await page.clock.install();
  await page.locator("#netAdd").click();
  await expect.poll(() => taken.length).toBe(1);
  await page.clock.fastForward(ANSWER_MS);
  await expect.poll(async () => { await page.clock.runFor(1500); return page.locator("#netScanMsg").textContent(); })
    .toBe("The panel didn't answer. Type the network's name below, or look again.");
});

for (const looking of [false, true])
  test("Look again with no answer " + (looking ? "from a panel that is looking lists what it finds" : "says the list may be an earlier one"), async ({ page, request }) => {
    await netForm(page, request);
    await page.locator("#netAdd").click();
    const picks = page.locator("#netNearby .netpick");
    await expect(picks).toHaveCount(4);
    const taken = await unheard(page, "**/gameday/wifi?scan=1", true);
    let reads = 0;
    await page.route("**/gameday/wifi?_=*", async (route) => {
      const r = await route.fetch();
      await route.fulfill({ response: r, json: { ...(await r.json()), scanning: looking && !reads++ } });
    });
    await page.clock.install();
    await page.locator("#netRescan").click();
    await expect.poll(() => taken.length).toBe(1);
    await page.clock.fastForward(ANSWER_MS);
    await expect.poll(async () => { await page.clock.runFor(1500); return page.locator("#netRescan").isEnabled(); }).toBe(true);
    await expect(picks).toHaveCount(4);
    const msg = page.locator("#netScanMsg");
    if (looking) await expect(msg).toBeHidden();
    else await expect(msg).toHaveText("The panel didn't answer, so this list may be from an earlier look. Look again, or type the network's name below.");
  });

for (const { name, open, tap, said } of [
  {
    name: "a banner",
    open: async (page) => {
      await tab(page, "board");
      await page.locator("#doMsg").click();
      await page.locator("#sayText").fill("Pizza's here!");
    },
    tap: "#sayGo",
    said: "Your message is up",
  },
  {
    name: "the FCC information",
    open: async (page) => {
      await tab(page, "device");
      await page.locator("#row-device-fcc").click();
    },
    tap: "#fccShow",
    said: "FCC information on the panel",
  },
  {
    name: "a test event",
    open: async (page) => {
      await tab(page, "device");
      await page.locator("#row-device-events").click();
    },
    tap: "#evTest",
    said: "Test event sent to Home Assistant",
  },
]) {
  test(`${name} the panel never answers says so after 8 seconds, never that it happened`, async ({ page, request }) => {
    await hang(request, "/gameday/action");
    await page.clock.install();
    await page.goto("/");
    await open(page);
    // Every toast the page shows, so one replaced by the next still counts.
    await page.locator("#toast").evaluate((t) => {
      window.toasts = [];
      new MutationObserver(() => window.toasts.push(t.textContent)).observe(t, { childList: true, characterData: true, subtree: true });
    });
    await page.locator(tap).click();
    await expect.poll(() => hung(request, "/gameday/action")).toBe(1);
    const toast = page.locator("#toast");
    await page.clock.fastForward(ANSWER_MS);
    await expect(toast).toHaveText("Device did not respond (no answer)");
    expect(await page.evaluate(() => window.toasts)).not.toContain(said);
    // The toast only says it happened once the panel has answered.
    await reset(request);
    await page.locator(tap).click();
    await expect(toast).toHaveText(said);
  });
}

// A dropdown keeps the focus once a choice is made.
for (const { id, at, state, was, pick, sent } of [
  { id: "#celebrate", at: "display/celebrations", state: { celebrate: 2 }, was: "2", pick: "0", sent: { celebrate: "0" } },
  { id: "#afterGame", at: "display/after", state: { after: "scoreboard" }, was: "scoreboard", pick: "clock", sent: { after: "clock" } },
  { id: "#evPregame", at: "device/events", state: { pregame: 15 }, was: "15", pick: "30", sent: { pregame: "30" } },
  { id: "#rotate", at: "teams/live", state: { mode: 5, rotate: 1, rotsec: 60 }, was: "60", pick: "5", sent: { rotsec: "5" } },
]) {
  test(`${id}: a choice the panel never got goes back, and the same one again is sent`, async ({ page, request }) => {
    await reset(request, state, ["set"]);
    await page.goto("/");
    await settingsIn(page);
    await open(page, at);
    const box = page.locator(id);
    await expect(box).toHaveValue(was);
    const enter = () => choose(box, pick);
    await toastLog(page);
    await enter();
    await expect(page.locator("#toast")).toHaveText(FAILED);
    expect(await page.evaluate(() => window.toastLog)).toEqual([FAILED]);
    await expect(box).toHaveValue(was);
    if (await box.evaluate((b) => b.classList.contains("segged"))) await expect(box.locator("xpath=..").locator(".seg button:focus")).toHaveCount(1);
    else await expect(box).toBeFocused();

    await reset(request, state);
    await enter();
    await expectSet(request, sent);
    await expect(box).toHaveValue(pick);
  });
}

test("Showing and Brightness go back when the panel never got them", async ({ page, request }) => {
  await reset(request, NO_LIST);
  await page.goto("/");
  const bright = page.getByRole("slider", { name: "Brightness" });
  await expectTile(page, "Scoreboard");
  await expect(bright).not.toHaveValue("100");
  const was = await bright.inputValue();
  await page.route(/[/](select|light|number)[/]/, (r) => r.fulfill({ status: 500 }));
  await pickTile(page, "Clock");
  await expect(page.locator("#toast")).toHaveText(FAILED);
  await expectTile(page, "Scoreboard");
  await bright.fill("100");
  await expect(bright).toHaveValue(was);
});

// A slider, a time box and a day box keep the focus after a change, like a
// dropdown. fill() focuses the box and sends its change.
for (const { id, at, state, was, pick, sent, shown } of [
  { id: "#nightLevel", at: "display/night", state: { night: true, nightscreen: true, nightlevel: 16 }, was: "16", pick: "40", sent: { nightlevel: "40" }, shown: "#nightLevelVal" },
  { id: "#nightStart", at: "display/night", state: { night: true }, was: "23:00", pick: "22:30", sent: { nightstart: "22:30" } },
  { id: "#nightEnd", at: "display/night", state: { night: true }, was: "07:00", pick: "06:30", sent: { nightend: "06:30" } },
  { id: "#cddate", at: "display/countdown", state: { cdname: "Vacation", cddate: "2027-01-10" }, was: "2027-01-10", pick: "2027-02-14", sent: { cddate: "2027-02-14" } },
]) {
  test(`${id}: a change the panel never got goes back, and the same one again is sent`, async ({ page, request }) => {
    await reset(request, state, ["set"]);
    await page.goto("/");
    await open(page, at);
    const box = page.locator(id);
    await expect(box).toHaveValue(was);
    await toastLog(page);
    await box.fill(pick);
    await expect(page.locator("#toast")).toHaveText(FAILED);
    expect(await page.evaluate(() => window.toastLog)).toEqual([FAILED]);
    await expect(box).toHaveValue(was);
    if (shown) await expect(page.locator(shown)).toHaveText(was);
    await expect(box).toBeFocused();

    await reset(request, state);
    await box.fill(pick);
    await expectSet(request, sent);
    await expect(box).toHaveValue(pick);
    if (shown) await expect(page.locator(shown)).toHaveText(pick);
  });
}

test("a fighter, team or golfer follow the panel never got isn't called done", async ({ page, request }) => {
  await reset(request, {}, ["set"]);
  await page.route("https://site.web.api.espn.com/apis/common/v3/search*", (route) => {
    const sport = new URL(route.request().url()).searchParams.get("sport");
    return route.fulfill({ json: { items: sport === "golf"
      ? [{ id: "9478", displayName: "Scottie Scheffler", sport: "golf", league: "pga" }]
      : [{ id: "4285679", displayName: "Israel Adesanya", sport: "mma" }] } });
  });
  await page.goto("/");
  await tab(page, "teams");
  await toastLog(page);
  await open(page, "teams/ufc");
  await page.locator("#ufcQ").fill("adesanya");
  const fighter = page.locator("#ufcFound .tile");
  await fighter.click();
  await expect(page.locator("#toast")).toHaveText(FAILED);
  expect(await page.evaluate(() => window.toastLog)).toEqual([FAILED]);
  await expect(fighter).toHaveAttribute("aria-pressed", "false");

  await open(page, "teams/favorites");
  await page.locator("#favAdd").click();
  await openLeague(page, "nfl");
  const gb = page.locator("#tiles .tile", { hasText: "Green Bay Packers" });
  await page.evaluate(() => { window.toastLog = []; });
  await gb.click();
  await expect.poll(() => page.evaluate(() => window.toastLog)).toEqual([FAILED]);
  await expect(gb).toHaveAttribute("aria-pressed", "false");

  await openLeague(page, "pga");
  await page.locator("#q").fill("schef");
  const golfer = page.locator("#tiles .tile");
  await page.evaluate(() => { window.toastLog = []; });
  await golfer.click();
  await expect.poll(() => page.evaluate(() => window.toastLog)).toEqual([FAILED]);
  await expect(golfer).toHaveAttribute("aria-pressed", "false");

  // Once the panel answers, each says so.
  await reset(request);
  await golfer.click();
  await expectSet(request, { favs: "nfl:6,nfl:34,ncaa:145,pga:9478:Scottie Scheffler" });
  await expect(page.locator("#toast")).toHaveText("Following Scottie Scheffler");
  await openLeague(page, "nfl");
  await gb.click();
  await expect(page.locator("#toast")).toHaveText("Added the Green Bay Packers");
  await page.locator("#close").click();
  await open(page, "teams/ufc");
  await fighter.click();
  await expectSet(request, { ufcfighters: "4285679:Israel Adesanya" });
  await expect(page.locator("#toast")).toHaveText("Following Israel Adesanya");
});

// Every on/off switch that posts its own key (app.js `.sw[data-set]`): the tab
// it is on, the state the mock needs to show it, and a folded card to open.
// A switch added to the page without a row here fails the first test below.
const OLD_CARDS = { cards: null };  // firmware from before the Between games list
const ALL_SPORTS = { favs: [] };  // no team yet: every sport's switch shows
const SWITCHES = {
  today: { at: "teams/play" },
  jump: { at: "teams/two" },
  banner: { at: "teams/two" },
  best: { at: "teams/live" },
  favtake: { at: "teams/live" },
  wake: { at: "display/wake" },
  holidayfx: { at: "display/after", state: { after: "effects" } },
  takeover: { at: "teams/play", state: { town: "Coppell" } },
  clkdate: { at: "display/clock" },
  clkwx: { at: "display/clock" },
  fliss: { at: "display/flights", state: { town: "75019", wxon: true, wx: { place: "Coppell, Texas", lat: 32.95, lon: -97.02, lookup: 200, read: 0, wait_s: 0 } } },
  down: { at: "display/line" },
  count: { at: "display/line", state: ALL_SPORTS },
  match: { at: "display/line", state: ALL_SPORTS },
  play: { at: "display/line" },
  odds: { at: "display/line" },
  leaders: { at: "display/line" },
  scores: { at: "display/line" },
  field: { at: "display/field" },
  winbar: { at: "display/field" },
  catchup: { at: "display/missed" },
  opp: { at: "display/celebrations" },
  bigplays: { at: "display/celebrations" },
  countdown: { at: "display/turns", state: OLD_CARDS },
  gameleaders: { at: "display/turns", state: OLD_CARDS },
  top25: { at: "display/turns", state: OLD_CARDS },
  news: { at: "display/turns", state: OLD_CARDS },
  wxon: { at: "display/weather", state: OLD_CARDS },
  f1moments: { at: "teams/f1" },
  golfmoments: { at: "teams/golf" },
  autoupd: { at: "device/updates" },
  beta: { at: "device/updates" },
  bootaddr: { at: "device/name" },
};

test("every on/off switch on the page has a row in the switch table", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  const keys = await page.locator(".sw[data-set]").evaluateAll((ns) => ns.map((n) => n.dataset.set));
  expect(keys.length).toBeGreaterThan(0);
  expect([...new Set(keys)].sort(), "a .sw[data-set] switch without a SWITCHES row, or a row for one that's gone")
    .toEqual(Object.keys(SWITCHES).sort());
});

for (const [key, row] of Object.entries(SWITCHES)) {
  test(`switch ${key}: a tap posts the other value, a second tap posts it back`, async ({ page, request }) => {
    await reset(request, row.state);
    await page.goto("/");
    await settingsIn(page);
    await open(page, row.at);
    const sw = page.locator(`.sw[data-set="${key}"]`);
    await expect(sw).toBeVisible();
    const was = (await deviceState(request))[key];
    expect(typeof was, `/gameday/state ${key}`).toBe("boolean");
    const [first, second] = was ? ["0", "1"] : ["1", "0"];
    await expect(sw).toHaveAttribute("aria-checked", String(was));
    await sw.click();
    await expectSet(request, { [key]: first });
    await expect.poll(async () => (await deviceState(request))[key]).toBe(!was);
    await expect(sw).toHaveAttribute("aria-checked", String(!was));
    await sw.click();
    await expectSet(request, { [key]: second });
    await expect.poll(async () => (await deviceState(request))[key]).toBe(was);
    await expect(sw).toHaveAttribute("aria-checked", String(was));
    // Each tap posted its own key alone, once.
    expect((await sets(request)).filter((q) => key in q)).toEqual([{ [key]: first }, { [key]: second }]);
  });
}

// ---- the Flights page (components/gameday/flights.h) ----------------------
// The weather town the Flights page centers on, as the weather tests set it.
const flTown = { town: "75019", wxon: true, wx: { place: "Coppell, Texas", lat: 32.95, lon: -97.02, lookup: 200, read: 0, wait_s: 0 } };
// fl as the firmware sends it, with what a test changes.
const flDoc = (o) => Object.assign({ on: false, src: "adsblol", n: 0, heard: 0, read_s: -1, wait_s: 0, err: "none", place: "", radius: "" }, o);

test("flights: no card or After the game choice on firmware without the Flights page", async ({ page, request }) => {
  await reset(request, { flrad: null, flface: null, fllook: null, fllooks: null, flside: null, flrare: null, flkind: null, flrx: null, flkey_set: null, fl: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#flCard"));
  await tab(page, "display");
  await open(page, "display/after");
  await expect(page.locator('#afterGame option[value="flights"]')).toBeDisabled();
  await expect(page.locator('#afterGame option[value="flights"]')).toHaveJSProperty("hidden", true);
});

test("weather page: no After the game choice on firmware without it", async ({ page, request }) => {
  await reset(request, { wxpage: null });
  await page.goto("/");
  await tab(page, "display");
  await open(page, "display/after");
  await expect(page.locator('#afterGame option[value="flights"]')).toBeEnabled();
  await expect(page.locator('#afterGame option[value="weather"]')).toBeDisabled();
  await expect(page.locator('#afterGame option[value="weather"]')).toHaveJSProperty("hidden", true);
});

test("weather page: picked with no town, Home asks for one right there", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await open(page, "display/after");
  await expect(page.locator('#afterGame option[value="weather"]')).toHaveJSProperty("hidden", false);
  await pickPage(page, "Weather");
  const ask = page.locator("#ptAsk");
  await expect(ask).toBeVisible();
  await expect(ask.locator("b")).toHaveText("Where's the panel?");
  await expect(page.locator("#pageStatus")).toHaveText("Weather · waiting for your town");
  // Enter with an empty box posts nothing
  await page.locator("#ptTown").press("Enter");
  await page.locator("#ptTown").fill("75019");
  await page.getByRole("button", { name: "Show weather" }).click();
  await expectSet(request, { town: "75019" });
  await expect(ask).toBeHidden();
  await expect(page.locator("#ptPlace b")).toHaveText("Weather for Coppell, Texas");
  await expect(page.locator("#ptPlace small")).toHaveText("The same town as Flights and your home teams.");
  await expect(page.locator("#pageStatus")).toHaveText(/^Weather · Coppell, Texas · 71°F and cloudy · updated/);
  // Its settings, as chips, post as they're tapped
  await open(page, "display/weather");
  await expect(page.locator("#wxpSet")).toBeVisible();
  // The looks as pictures of the panel, Take turns showing them in turn
  const looks = page.locator("#wxpLookChips .looktile");
  await expect(looks).toHaveText(["Sky", "Big picture", "Day ahead", "Posters", "Take turns"]);
  await expect(looks.locator("img").first()).toHaveJSProperty("complete", true);
  expect(await looks.locator("img").first().evaluate((i) => i.naturalWidth)).toBe(128);
  await expect(page.locator("#wxpLookChips .looktile.on")).toHaveText("Sky");
  const turns = looks.nth(4).locator("img");
  const first = await turns.getAttribute("src");
  await expect.poll(() => turns.getAttribute("src"), { timeout: 5000 }).not.toBe(first);
  await looks.nth(1).click();
  await expectSet(request, { wxlook: "2" });
  await expect(page.locator("#wxpLookChips .looktile.on")).toHaveText("Big picture");
  await page.locator("#wxpUnitChips .chip", { hasText: "°C" }).click();
  await expectSet(request, { wxunit: "2" });
  await page.locator("#wxpLineChips .chip", { hasText: "Sunset" }).click();
  await expectSet(request, { wxline: "5" });
  // Change opens the box with the town in it
  await tab(page, "board");
  await page.locator("#ptChange").click();
  await expect(ask).toBeVisible();
  await expect(page.locator("#ptTown")).toHaveValue("75019");
  await pickPage(page, "Scoreboard");
  await expect(page.locator("#wxpCtls")).toBeHidden();
  await expect(page.locator("#pageTown")).toBeHidden();
  await expect(page.locator("#pageStatus")).toBeHidden();
});

test("clock page: Look picks how the time is drawn", async ({ page, request }) => {
  await reset(request, { clklook: 0 });
  await page.goto("/");
  // The line under the tiles opens the Clock's own page
  const line = page.locator("#showMore").getByRole("button", { name: /Clock settings/ });
  await expect(line).toBeHidden();
  await pickPage(page, "Clock");
  await line.click();
  await expect(page).toHaveURL(/#display\/clock$/);
  const looks = page.locator("#clkLookChips .chip");
  await expect(page.locator("#clkCtls")).toBeVisible();
  await expect(looks).toHaveText(["Digital", "Nixie tubes", "Wall clock", "Night dial", "Flip cards", "Old scoreboard", "Ballpark sky"]);
  await expect(page.locator("#clkLookChips .chip.on")).toHaveText("Digital");
  await looks.nth(1).click();
  await expectSet(request, { clklook: "1" });
  await expect.poll(async () => (await deviceState(request)).clklook).toBe(1);
  await expect(page.locator("#clkLookChips .chip.on")).toHaveText("Nixie tubes");
  await looks.nth(6).click();
  await expectSet(request, { clklook: "6" });
  // The Display tab has it whatever the panel shows, with the look by its name
  await tab(page, "board");
  await pickPage(page, "Scoreboard");
  await expect(line).toBeHidden();
  await tab(page, "display");
  await expect(page.getByRole("button", { name: /^Clock\b/ })).toContainText("Ballpark sky");
});

test("clock page: Show date is Digital's own switch", async ({ page, request }) => {
  await reset(request, { clklook: 0 });
  await page.goto("/");
  await open(page, "display/clock");
  const row = page.locator("#clkDateRow"), looks = page.locator("#clkLookChips .chip");
  await expect(row).toBeVisible();
  await expect(row.locator("label")).toContainText("Show date");
  await expect(row.locator(".sw")).toHaveAttribute("aria-checked", "true");
  await row.locator(".sw").click();
  await expectSet(request, { clkdate: "0" });
  // Another look hides it, and Digital finds it as it was left
  await looks.nth(1).click();
  await expect(row).toBeHidden();
  await expect.poll(async () => (await deviceState(request)).clklook).toBe(1);
  await looks.nth(0).click();
  await expect(row).toBeVisible();
  await expect(row.locator(".sw")).toHaveAttribute("aria-checked", "false");
  expect((await deviceState(request)).clkdate).toBe(false);
  // Firmware with the looks and not the switch
  await reset(request, { clklook: 0, clkdate: null });
  await page.reload();
  await expect(page.locator("#clkCtls")).toBeVisible();
  await expect(row).toBeHidden();
});

test("clock page: Weather is a switch for every look, and asks for the town", async ({ page, request }) => {
  await reset(request, { clklook: 0, town: "" });
  await page.goto("/");
  await open(page, "display/clock");
  const row = page.locator("#clkWxRow"), town = page.locator("#clkTown"), looks = page.locator("#clkLookChips .chip");
  await expect(row).toBeVisible();
  await expect(row.locator("label")).toContainText("Weather");
  await expect(row.locator(".sw")).toHaveAttribute("aria-checked", "false");
  await expect(town).toBeHidden();
  await row.locator(".sw").click();
  await expectSet(request, { clkwx: "1" });
  await expect(row.locator(".sw")).toHaveAttribute("aria-checked", "true");
  // On with no town: it says where to set one
  await expect(town).toBeVisible();
  await expect(town).toContainText("Set your town in Weather first");
  // Every look has it
  await looks.nth(4).click();
  await expect(row).toBeVisible();
  expect((await deviceState(request)).clkwx).toBe(true);
  // With a town there is nothing to ask
  // A town the lookup didn't find has no weather either
  await reset(request, { clklook: 0, clkwx: true, town: "Xyzzyville", wx: { place: "", lookup: 200, read: 0, wait_s: 0 } });
  await page.reload();
  await expect(row.locator(".sw")).toHaveAttribute("aria-checked", "true");
  await expect(town).toBeVisible();
  // With a town found there is nothing to ask
  await reset(request, { clklook: 0, clkwx: true, town: "Coppell", wx: { place: "Coppell, Texas", lat: 32.95, lon: -97.02, lookup: 200, read: 200, wait_s: 0 } });
  await page.reload();
  await expect(row.locator(".sw")).toHaveAttribute("aria-checked", "true");
  await expect(town).toBeHidden();
  // Firmware with the looks and not the switch
  await reset(request, { clklook: 0, clkwx: null });
  await page.reload();
  await expect(page.locator("#clkCtls")).toBeVisible();
  await expect(row).toBeHidden();
  await expect(town).toBeHidden();
});

test("clock page: Look shows when the page opens on it before the settings are read", async ({ page, request }) => {
  await reset(request, { clklook: 3 });
  let release;
  const held = new Promise((r) => { release = r; });
  await page.route("**/gameday/state*", async (route) => { await held; await route.continue(); });
  await page.goto("/#display/clock");
  await expect(page.locator("#clkCtls")).toBeHidden();
  release();
  await expect(page.locator("#clkCtls")).toBeVisible();
  await expect(page.locator("#clkLookChips .chip.on")).toHaveText("Night dial");
});

test("clock page: firmware from before the looks has no Look", async ({ page, request }) => {
  await reset(request, { clklook: null });
  await page.goto("/");
  await pickPage(page, "Clock");
  await expect(page.locator("#showMore").getByRole("button", { name: /Clock settings/ })).toBeHidden();
  await tab(page, "display");
  await expect(page.getByRole("button", { name: /^Weather\b/ })).toBeVisible();
  await expect(page.getByRole("button", { name: /^Clock\b/ })).toBeHidden();
});

test("weather page: a town Open-Meteo doesn't know is asked for again", async ({ page, request }) => {
  await reset(request, { town: "nowhere", wx: { place: "", lat: 0, lon: 0, lookup: 200, read: -1 } });
  await page.goto("/");
  await pickPage(page, "Weather");
  await expect(page.locator("#ptAsk small")).toHaveText('No place found for "nowhere". Try the town and state, or a ZIP code.');
  await expect(page.locator("#ptTown")).toHaveValue("nowhere");
  // The strip under the board says the same, not that it is still looking
  await expect(page.locator("#pageStatus")).toHaveText("Weather · no place found for nowhere");
  await pickPage(page, "Flights");
  await expect(page.locator("#pageStatus")).toHaveText("Flights · no place found for nowhere");
});

test("weather and flights: the strip under the board says where the town's lookup is", async ({ page, request }) => {
  // Open-Meteo didn't answer: the town box and the strip both say so
  await reset(request, { town: "Dallas", wx: { place: "", lat: 0, lon: 0, lookup: 0, read: -1 } });
  await page.goto("/");
  await pickPage(page, "Weather");
  await expect(page.locator("#ptPlace b")).toHaveText("Couldn't reach Open-Meteo");
  await expect(page.locator("#pageStatus")).toHaveText("Weather · couldn't reach Open-Meteo");
  await pickPage(page, "Flights");
  await expect(page.locator("#pageStatus")).toHaveText("Flights · couldn't reach Open-Meteo");
  // A lookup on its way is the one time it says looking up
  await reset(request, { town: "Dallas", wx: { place: "", lat: 0, lon: 0, lookup: -1, read: -1 } });
  await page.reload();
  await pickPage(page, "Weather");
  await expect(page.locator("#ptPlace b")).toHaveText("Looking up Dallas...");
  await expect(page.locator("#pageStatus")).toHaveText("Weather · looking up Dallas");
  await pickPage(page, "Flights");
  await expect(page.locator("#pageStatus")).toHaveText("Flights · looking up Dallas");
});

test("weather page: the town the panel guessed asks whether it's right", async ({ page, request }) => {
  await reset(request, Object.assign({ townguess: 1 }, flTown));
  await page.goto("/");
  await pickPage(page, "Weather");
  const guess = page.locator("#ptGuess");
  await expect(guess.locator("b")).toHaveText("Is this your town? Coppell, Texas");
  await expect(page.locator("#ptPlace")).toBeHidden();
  // Weather is already up with it: its settings show
  await open(page, "display/weather");
  await expect(page.locator("#wxpSet")).toBeVisible();
  await tab(page, "board");
  await guess.getByRole("button", { name: "Yes" }).click();
  await expectSet(request, { town: "75019" });
  await expect(guess).toBeHidden();
  await tab(page, "board");
  await expect(page.locator("#ptPlace b")).toHaveText("Weather for Coppell, Texas");
  await expect.poll(async () => (await deviceState(request)).townguess).toBeUndefined();
  // Change, on a guess, opens the box instead
  await reset(request, Object.assign({ townguess: 1 }, flTown));
  await page.reload();
  await pickPage(page, "Weather");
  await guess.getByRole("button", { name: "Change" }).click();
  await expect(page.locator("#ptAsk")).toBeVisible();
  await page.locator("#ptTown").fill("Lewisville");
  await page.locator("#ptTown").press("Enter");
  await expectSet(request, { town: "Lewisville" });
  await expect(page.locator("#ptPlace b")).toHaveText("Weather for Lewisville, Texas");
});

test("weather page: a town the panel never got keeps asking, and keeps what was typed", async ({ page, request }) => {
  await reset(request, Object.assign({ townguess: 1 }, flTown));
  // Every post answered 500; each town post and its one retry are counted
  let refused = 0;
  await page.route("**/gameday/set*", (route) => {
    if (/[?&]town=/.test(route.request().url())) refused++;
    return route.fulfill({ status: 500, body: '{"error":"busy"}' });
  });
  await page.goto("/");
  await pickPage(page, "Weather");
  // Yes the panel never got: the question stays
  const guess = page.locator("#ptGuess");
  await guess.getByRole("button", { name: "Yes" }).click();
  await expect.poll(() => refused).toBe(2);
  await expect(guess).toBeVisible();
  await expect(page.locator("#ptPlace")).toBeHidden();
  // A town typed after Change: the box stays open with it
  await guess.getByRole("button", { name: "Change" }).click();
  await page.locator("#ptTown").fill("Lewisville");
  await page.getByRole("button", { name: "Show weather" }).click();
  await expect.poll(() => refused).toBe(4);
  await expect(page.locator("#ptAsk")).toBeVisible();
  await expect(page.locator("#ptTown")).toHaveValue("Lewisville");
  // No town yet: the ZIP code typed stays in the box
  await reset(request);
  await page.reload();
  await pickPage(page, "Weather");
  await page.locator("#ptTown").fill("75019");
  await page.getByRole("button", { name: "Show weather" }).click();
  await expect.poll(() => refused).toBe(6);
  await expect(page.locator("#ptAsk b")).toHaveText("Where's the panel?");
  await expect(page.locator("#ptTown")).toHaveValue("75019");
});

test("weather page: a town typed under Showing stays through the next read until Show weather", async ({ page, request }) => {
  // A phone's keyboard closing takes the focus out of the box before the tap.
  // The next read changes °F to °C from elsewhere, so the redraw shows it ran.
  const typeAndLeave = async (town) => {
    await page.locator("#ptTown").fill(town);
    await page.locator("#ptTown").blur();
    await request.post("/gameday/set", { form: { wxunit: "2" } });
    await push(request);
    await open(page, "display/weather");
    await expect(page.locator("#wxpUnitChips .chip.on")).toHaveText("°C");
    await tab(page, "board");
    await expect(page.locator("#ptTown")).toHaveValue(town);
  };
  // No town yet
  await reset(request, { town: "" });
  await page.goto("/");
  await pickPage(page, "Weather");
  await expect(page.locator("#ptAsk b")).toHaveText("Where's the panel?");
  await typeAndLeave("75201");
  await page.getByRole("button", { name: "Show weather" }).click();
  await expectSet(request, { town: "75201" });
  // No place found: the old town doesn't come back over what was typed
  await reset(request, { town: "nowhere", wx: { place: "", lat: 0, lon: 0, lookup: 200, read: -1 } });
  await page.reload();
  await pickPage(page, "Weather");
  await expect(page.locator("#ptTown")).toHaveValue("nowhere");
  await typeAndLeave("Lewisville");
  await page.getByRole("button", { name: "Show weather" }).click();
  await expectSet(request, { town: "Lewisville" });
});

test("flights page: its look, distance and rare planes are set up under Showing", async ({ page, request }) => {
  await reset(request, flTown);
  await page.goto("/");
  await pickPage(page, "Flights");
  await expect(page.locator("#ptPlace b")).toHaveText("Planes near Coppell, Texas");
  await expect(page.locator("#ptPlace small")).toHaveText("The same town as Weather and your home teams.");
  const looks = page.locator("#flLookChips .looktile");
  await expect(looks).toHaveText(["Radar", "All around you", "Flight board", "The trip", "Tilted radar", "Ride along", "Night map", "Globe"]);
  await open(page, "display/flights");
  // Every look is on until one is tapped off
  await expect(page.locator("#flLookChips .looktile.on")).toHaveCount(8);
  await looks.nth(1).click();
  await expectSet(request, { fllooks: "radar,board,trip,tilted,ride,night,globe" });
  await expect(looks.nth(1)).toHaveAttribute("aria-pressed", "false");
  // What is beside the radar is asked only while the radar is on
  const side = page.locator("#flSideChips .chip");
  await expect(side).toHaveText(["One plane", "Closest planes"]);
  await side.nth(1).click();
  await expectSet(request, { flside: "1" });
  await looks.nth(0).click();
  await expectSet(request, { fllooks: "board,trip,tilted,ride,night,globe" });
  await expect(page.locator("#flSideChips")).toBeHidden();
  // The last look stays on
  await reset(request, Object.assign({}, flTown, { fllooks: "trip" }));
  await page.goto("/");
  await open(page, "display/flights");
  await expect(page.locator("#flLookChips .looktile.on")).toHaveText("The trip");
  await looks.nth(3).click();
  await expect(page.locator("#toast")).toHaveText("Keep at least one look on.");
  expect((await deviceState(request)).fllooks).toBe("trip");
  await looks.nth(6).click();
  await expectSet(request, { fllooks: "trip,night" });
  // A look turned off from another phone meanwhile stays off
  await request.post("/gameday/set", { form: { fllooks: "trip,board,globe" } });
  await looks.nth(6).click();
  await expect.poll(async () => (await deviceState(request)).fllooks).toBe("board,trip,globe");
  const within = page.locator("#flRadChips .chip");
  await expect(within).toHaveText(["5 mi", "10 mi", "15 mi", "25 mi", "50 mi"]);
  await expect(page.locator("#flRadChips .chip.on")).toHaveText("10 mi");
  await within.nth(3).click();
  await expectSet(request, { flrad: "3" });
  await expect(page.locator("#flRadChips .chip.on")).toHaveText("25 mi");
  // The panel picks the plane: there's no window to set
  await expect(page.getByRole("combobox", { name: /^Your window faces/ })).toHaveCount(0);
  const rare = page.locator("#flRareChips .chip");
  await expect(rare).toHaveText(["Off", "On Flights", "Take the panel"]);
  await expect(page.locator("#flRareChips .chip.on")).toHaveText("On Flights");
  const kind = page.locator("#flKindChips .chip");
  await expect(kind).toHaveText(["Military", "Notable"]);
  await expect(page.locator("#flKindChips .chip.on")).toHaveText("Notable");
  await kind.nth(0).click();
  await expectSet(request, { flkind: "1" });
  await expect(page.locator("#flKindChips .chip.on")).toHaveText("Military");
  // Off hides which planes count
  await rare.nth(0).click();
  await expectSet(request, { flrare: "1" });
  await expect(page.locator("#flRareChips .chip.on")).toHaveText("Off");
  await expect(page.locator("#flKindChips")).toBeHidden();
  await expect(page.locator("#flRareHint")).toBeHidden();
  await rare.nth(1).click();
  await expectSet(request, { flrare: "0" });
  await expect(page.locator("#flKindChips")).toBeVisible();
  // Taking the panel says what it reads for it
  await expect(page.locator("#flTakeHint")).toBeHidden();
  await rare.nth(2).click();
  await expectSet(request, { flrare: "2" });
  await expect(page.locator("#flTakeHint")).toContainText("your own receiver every 10 seconds, or adsb.lol every 5 minutes");
  await expect(page.locator("#flTakeHint")).toContainText("never in Live games or a sport playlist while you have a favorite team");
  await rare.nth(1).click();
  await expect(page.locator("#flTakeHint")).toBeHidden();
  // When the sky is empty: looking farther out until another is picked
  const empty = page.locator("#flEmptyChips .chip");
  await expect(empty).toHaveText(["Look farther out", "Show the weather", "Show the clock"]);
  await expect(page.locator("#flEmptyChips .chip.on")).toHaveText("Look farther out");
  await empty.nth(2).click();
  await expectSet(request, { flempty: "2" });
  await expect.poll(async () => (await deviceState(request)).flempty).toBe(2);
  await expect(page.locator("#flEmptyChips .chip.on")).toHaveText("Show the clock");
  await expect(page.getByRole("switch", { name: "Show the Space Station passing over" })).toHaveAttribute("aria-checked", "true");
  await expect(page.getByRole("button", { name: "Show planes" })).toBeHidden();
  // A panel from before rare planes: no rows for them
  await reset(request, Object.assign({ flrare: null, flkind: null }, flTown));
  await page.reload();
  await open(page, "display/flights");
  await expect(page.locator("#flRadChips")).toBeVisible();
  await expect(page.locator("#flRareChips")).toBeHidden();
  await expect(page.locator("#flKindChips")).toBeHidden();
  // With no town, the box asks, and its button says what it's for
  await reset(request);
  await page.reload();
  await pickPage(page, "Flights");
  await expect(page.getByRole("button", { name: "Show planes" })).toBeVisible();
  await tab(page, "board");
  await expect(page.locator("#pageStatus")).toHaveText("Flights · waiting for your town");
});

test("flights page: firmware without the empty sky and Space Station settings shows neither", async ({ page, request }) => {
  await reset(request, Object.assign({ flempty: null, fliss: null }, flTown));
  await page.goto("/");
  await pickPage(page, "Flights");
  await open(page, "display/flights");
  await expect(page.locator("#flRadChips .chip.on")).toHaveText("10 mi");
  await expect(page.locator("#flEmptyChips")).toBeHidden();
  await expect(page.locator("#flEmptySub")).toBeHidden();
  await expect(page.locator("#flIssRow")).toBeHidden();
});

test("flights: Read adsb.lol every is 3 minutes until another is picked, and firmware without it shows no row", async ({ page, request }) => {
  await reset(request, flTown);
  await page.goto("/");
  await open(page, "display/flights");
  const every = page.locator("#flEveryChips .chip");
  await expect(every).toHaveText(["3 min", "6 min", "9 min", "12 min", "15 min"]);
  await expect(page.locator("#flEveryChips .chip.on")).toHaveText("3 min");
  await expect(page.locator("#flEveryHint")).toContainText("Two panels: 6 minutes on each");
  await every.nth(1).click();
  await expectSet(request, { flevery: "6" });
  await expect.poll(async () => (await deviceState(request)).flevery).toBe(6);
  await expect(page.locator("#flEveryChips .chip.on")).toHaveText("6 min");
  await reset(request, Object.assign({ flevery: null }, flTown));
  await page.reload();
  await open(page, "display/flights");
  await expect(page.locator("#flKey")).toBeVisible();
  await expect(page.locator("#flEveryChips")).toBeHidden();
  await expect(page.locator("#flEverySub")).toBeHidden();
  await expect(page.locator("#flEveryHint")).toBeHidden();
});

test("flights: minutes set from outside the page get their own chip until a choice is picked", async ({ page, request }) => {
  await reset(request, Object.assign({ flevery: 10 }, flTown));
  await page.goto("/");
  await open(page, "display/flights");
  const every = page.locator("#flEveryChips .chip");
  await expect(every).toHaveText(["3 min", "6 min", "9 min", "10 min", "12 min", "15 min"]);
  await expect(page.locator("#flEveryChips .chip.on")).toHaveText("10 min");
  await every.nth(1).click();
  await expectSet(request, { flevery: "6" });
  await expect(every).toHaveText(["3 min", "6 min", "9 min", "12 min", "15 min"]);
  await expect(page.locator("#flEveryChips .chip.on")).toHaveText("6 min");
});

test("flights: Within posts in the weather's units, and the page says where home is", async ({ page, request }) => {
  await reset(request, flTown);
  await page.goto("/");
  await open(page, "display/flights");
  await expect(page.locator("#flHome")).toHaveText("Planes near Coppell, Texas");
  await expect(page.locator("#flTown")).toBeHidden();
  await expect(page.getByRole("combobox", { name: /^Facing/ })).toHaveCount(0);
  const within = page.locator("#flRadChips .chip");
  await expect(within).toHaveText(["5 mi", "10 mi", "15 mi", "25 mi", "50 mi"]);

  // Celsius: the same steps in kilometers.
  await reset(request, Object.assign({ wxunit: 2, flrad: 3 }, flTown));
  await page.reload();
  await expect(within).toHaveText(["10 km", "15 km", "25 km", "40 km", "80 km"]);
  await expect(page.locator("#flRadChips .chip.on")).toHaveText("40 km");
});

test("flights: with no town the card points to Weather", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  const go = page.getByRole("button", { name: "Set your town in Weather first" });
  await open(page, "display/flights");
  await expect(go).toBeVisible();
  await expect(page.locator("#flHome")).toBeHidden();
  await go.click();
  await expect(page.locator("#town")).toBeFocused();
});

test("a town typed and not looked up yet outlasts a setting changed beside it and a failed look up", async ({ page, request }) => {
  await reset(request, { wxon: true, town: "Coppell" });
  await page.goto("/");
  await tab(page, "display");
  const town = page.locator("#town");
  await open(page, "display/weather");
  await expect(town).toHaveValue("Coppell");
  await town.fill("Dallas");
  const unit = saveAnswer(page, "wxunit");
  await page.locator("#wxpUnitChips .chip", { hasText: "°C" }).click();
  expect(await unit).toBe(200);
  await expectSet(request, { wxunit: "2" });
  await expect(town).toHaveValue("Dallas");

  await reset(request, { wxon: true, town: "Coppell" }, ["set"]);
  const refused = saveAnswer(page, "town");
  await page.locator("#townGo").click();
  expect(await refused).toBe(500);
  await expect(page.locator("#toast")).toHaveText(FAILED);
  await expect(town).toHaveValue("Dallas");
  await reset(request, { wxon: true, town: "Coppell" });
  const saved = saveAnswer(page, "town");
  await page.locator("#townGo").click();
  expect(await saved).toBe(200);
  await expectSet(request, { town: "Dallas" });

  // A town set somewhere else still shows
  await request.post("/gameday/set?town=Frisco");
  await push(request);
  await expect(town).toHaveValue("Frisco");
});

test("flights: a receiver address typed and not saved yet outlasts a setting changed beside it and a failed save", async ({ page, request }) => {
  await reset(request, flTown);
  await page.goto("/");
  await tab(page, "display");
  const rx = page.locator("#flRx");
  await open(page, "display/flights");
  await rx.fill("192.168.1.50");
  await open(page, "display/flights");
  const looks = saveAnswer(page, "fllooks");
  await page.locator("#flLookChips .looktile").nth(3).click();
  expect(await looks).toBe(200);
  await expectSet(request, { fllooks: "radar,around,board,tilted,ride,night,globe" });
  await expect(rx).toHaveValue("192.168.1.50");

  await reset(request, flTown, ["set"]);
  const refused = saveAnswer(page, "flrx");
  await page.locator("#flRxSave").click();
  expect(await refused).toBe(500);
  await expect(page.locator("#toast")).toHaveText(FAILED);
  await expect(rx).toHaveValue("192.168.1.50");
  await reset(request, flTown);
  const saved = saveAnswer(page, "flrx");
  await page.locator("#flRxSave").click();
  expect(await saved).toBe(200);
  await expectSet(request, { flrx: "192.168.1.50" });

  await request.post("/gameday/set?flrx=192.168.1.60");
  await push(request);
  await expect(rx).toHaveValue("192.168.1.60");
});

test("flights: the receiver address saves and clears, and one with a space stays here", async ({ page, request }) => {
  await reset(request, flTown);
  await page.goto("/");
  await tab(page, "display");
  const rx = page.getByRole("textbox", { name: /^ADS-B receiver/ });
  await expect(page.locator("#flRxClear")).toBeHidden();
  await open(page, "display/flights");
  await rx.fill("192.168.1.50 ");
  await open(page, "display/flights");
  await page.locator("#flRxSave").click();
  await expectSet(request, { flrx: "192.168.1.50" });
  await expect(page.locator("#flRxClear")).toBeVisible();
  await rx.fill("my receiver");
  await page.locator("#flRxSave").click();
  await expect(page.locator("#toast")).toHaveText("The receiver address can't have spaces.");
  await page.locator("#flRxClear").click();
  await expectSet(request, { flrx: "" });
  await expect(rx).toHaveValue("");
  await expect.poll(async () => (await deviceState(request)).flrx).toBe("");
});

test("flights: the adsb.lol key saves and clears and is never shown", async ({ page, request }) => {
  await reset(request, flTown);
  await page.goto("/");
  await tab(page, "display");
  const key = page.locator("#flKey");
  await expect(key).toHaveAttribute("type", "password");
  await expect(page.locator("#flKeySet")).toBeHidden();
  await open(page, "display/flights");
  await key.fill("ab12-secret-key");
  await open(page, "display/flights");
  await page.locator("#flKeySave").click();
  await expectSet(request, { flkey: "ab12-secret-key" });
  // The box empties at once and the card says only that a key is saved.
  await expect(key).toHaveValue("");
  await expect(page.locator("#flKeySet")).toBeVisible();
  await expect(page.locator("#flKeySet")).toContainText("Key saved");
  await expect(page.locator("#flKeyNew")).toBeHidden();
  const st = await deviceState(request);
  expect(st.flkey_set).toBe(true);
  expect(JSON.stringify(st)).not.toContain("ab12-secret-key");
  expect(await page.content()).not.toContain("ab12-secret-key");
  // A reload shows the same, with nothing in the box.
  await page.reload();
  await tab(page, "display");
  await open(page, "display/flights");
  await expect(page.locator("#flKeySet")).toBeVisible();
  await expect(page.locator("#flKeyNew")).toBeHidden();
  expect(await page.content()).not.toContain("ab12-secret-key");

  await page.locator("#flKeyClear").click();
  await expectSet(request, { flkey: "" });
  await expect(page.locator("#flKeyNew")).toBeVisible();
  await expect(page.locator("#flKeySet")).toBeHidden();
  expect((await deviceState(request)).flkey_set).toBe(false);
});

test("flights: the status line says what the page is doing", async ({ page, request }) => {
  await reset(request, flTown);
  await page.goto("/");
  const status = page.locator("#flStatus");
  await tab(page, "display");
  await expect(status).toHaveText("Not reading: Flights isn't on screen");
  // Up under Showing: the mock's first read, said under Showing too.
  await tab(page, "board");
  await pickPage(page, "Flights");
  await open(page, "display/flights");
  await expect(page.locator("#flCtls")).toBeVisible();
  await tab(page, "board");
  await expect(page.locator("#pageStatus")).toHaveText("Flights · 8 planes nearby, from adsb.lol, read 20 s ago · near Coppell, Texas");
  await open(page, "display/flights");
  await expect(page.locator("#flCard")).toBeVisible();
  await expect(status).toHaveText("8 planes nearby, from adsb.lol, read 20 s ago");
});

// One page load per case, so a slow load on a busy machine can't use up
// another case's time.
for (const [o, want] of [
  [{ flrx: "192.168.1.50", fl: flDoc({ n: 1, heard: 1, read_s: 5 }) }, "1 plane nearby, from your receiver, read 5 s ago"],
  [{ fl: flDoc({ n: 0, read_s: 90 }) }, "No planes nearby, from adsb.lol, read 2 min ago"],
  [{ fl: flDoc({ err: "limit", wait_s: 3 * 3600 }) }, "Paused: adsb.lol's daily limit, back in 3 h"],
  [{ fl: flDoc({ err: "net" }) }, "Can't reach flight data"],
  [{ fl: flDoc({ err: "http", wait_s: 240 }) }, "Can't reach flight data, tries again in 4 min"],
  [{ flrx: "192.168.1.50", fl: flDoc({ err: "net" }) }, "Can't reach your receiver"],
  // The panel's cached document keeps an old read_s; the live ages win.
  [{ fl: flDoc({ n: 8, read_s: 0 }), ages: { wx_read_s: -1, fl_read_s: 45, fl_wait_s: 0 } }, "8 planes nearby, from adsb.lol, read 45 s ago"],
]) {
  test(`flights: the status line says "${want}"`, async ({ page, request }) => {
    await reset(request, Object.assign({}, flTown, o));
    await request.post("/select/Select%20Page/set?option=Flights");
    await page.goto("/");
    await tab(page, "display");
    await expect(page.locator("#flStatus")).toHaveText(want);
  });
}

// Rare planes on Take the panel, with the Scoreboard up: watching for one, or
// why not, as the panel says it.
for (const [fl, want] of [
  [{ watch: true, hold: "none", read_s: 200 }, /^Watching for rare planes, from adsb\.lol, read \d+ min ago$/],
  [{ watch: true, hold: "none" }, "Looking for planes"],
  [{ watch: true, hold: "none", err: "limit", wait_s: 3 * 3600 }, "Paused: adsb.lol's daily limit, back in 3 h"],
  [{ watch: false, hold: "live" }, "Not reading: no rare plane takes over in Live games or a sport playlist while you have a favorite team"],
  [{ watch: false, hold: "dark" }, "Not reading: the screen is dark"],
  [{ watch: false, hold: "game" }, "Not reading: a game, race, round or bout of yours is near, on or just over"],
  [{ watch: false, hold: "unread" }, "Not reading: still finding out when your teams play"],
]) {
  test(`flights: with rare planes taking the panel, the status line says "${want}"`, async ({ page, request }) => {
    await reset(request, Object.assign({}, flTown, { flrare: 2, fl: flDoc(fl) }));
    await page.goto("/");
    await tab(page, "display");
    await expect(page.locator("#flStatus")).toHaveText(want);
  });
}

test("flights: rare planes take the panel only once there's a town", async ({ page, request }) => {
  await reset(request, { flrare: 2, fl: flDoc({ watch: false, hold: "none" }) });
  await page.goto("/");
  await tab(page, "display");
  await expect(page.locator("#flStatus")).toHaveText("Not reading: set your town in Weather first");
});

test("flights: the credit line and its links are always on the card", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "display");
  const card = page.locator("#flCard");
  await expect(card).toContainText(
    "Plane data from adsb.lol (ODbL) and routes from adsbdb, both free community services. If you enjoy this, please support them:");
  for (const [name, href] of [["Sponsor adsb.lol", "https://www.adsb.lol/sponsor"],
    ["Share your receiver", "https://www.adsb.lol/docs/get-started/introduction"],
    ["Request a free key", "https://www.adsb.lol/request"]]) {
    const a = card.getByRole("link", { name });
    await open(page, "display/flights");
    await expect(a).toHaveAttribute("href", href);
    await expect(a).toHaveAttribute("target", "_blank");
    await expect(a).toHaveAttribute("rel", "noopener");
  }
});

// ---- the F1 page (components/gameday/racing.h) ----------------------------
test("golf page: no card on firmware without the golf page", async ({ page, request }) => {
  await reset(request, { golfscenes: null, golfpage: null });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#golfpCard"));
});

test("golf page: scene switches post the scenes in the panel's order and keep one on", async ({ page, request }) => {
  await reset(request, { golfscenes: "golfer" });
  await page.goto("/");
  await tab(page, "teams");
  const card = page.locator("#golfpCard");
  await open(page, "teams/golf");
  await expect(card).toBeVisible();
  const sw = (name) => card.getByRole("switch", { name, exact: true });
  await expect(sw("Leaderboard")).toHaveAttribute("aria-checked", "false");
  await expect(sw("Your golfer")).toHaveAttribute("aria-checked", "true");
  await expect(sw("Course map")).toHaveAttribute("aria-checked", "false");
  await expect(sw("Hole cam")).toHaveAttribute("aria-checked", "false");
  // Each tap posts every scene that is on, in the panel's order
  // (golf_settings.h golf_scenes_text: board, golfer, course, holecam),
  // whatever order they were tapped in.
  const steps = [
    ["Hole cam", "true", "golfer,holecam"],
    ["Leaderboard", "true", "board,golfer,holecam"],
    ["Course map", "true", "board,golfer,course,holecam"],
    ["Your golfer", "false", "board,course,holecam"],
    ["Leaderboard", "false", "course,holecam"],
    ["Hole cam", "false", "course"],
  ];
  for (const [name, checked, want] of steps) {
    await sw(name).click();
    await expectSet(request, { golfscenes: want });
    await expect.poll(async () => (await deviceState(request)).golfscenes).toBe(want);
    await expect(sw(name)).toHaveAttribute("aria-checked", checked);
  }
  await sw("Course map").click();
  await expect(page.locator("#toast")).toHaveText("Keep at least one scene on.");
  expect((await deviceState(request)).golfscenes).toBe("course");
  await expect(sw("Course map")).toHaveAttribute("aria-checked", "true");
});

test("golf page: Look shows the screen's own until one is picked", async ({ page, request }) => {
  // Nobody has picked: 128x64 starts on Spotlight, 128x128 and 256x64 on Broadcast
  for (const [panels, rows, start, other, value] of [[2, 1, "Spotlight", "Broadcast", 2], [2, 2, "Broadcast", "Spotlight", 1], [4, 1, "Broadcast", "Spotlight", 1]]) {
    await reset(request, { panels, rows, golflook: 0 });
    await page.goto("/");
    await tab(page, "teams");
    await open(page, "teams/golf");
    const looks = page.locator("#golfLookChips .looktile");
    await expect(looks).toHaveText(["Spotlight", "Broadcast"]);
    await expect(page.locator("#golfLookChips .looktile.on")).toHaveText(start);
    await looks.filter({ hasText: other }).click();
    await expectSet(request, { golflook: String(value) });
    await expect.poll(async () => (await deviceState(request)).golflook).toBe(value);
    await expect(page.locator("#golfLookChips .looktile.on")).toHaveText(other);
    await expect(page.locator("#golfLookHint")).toHaveText(
      other === "Broadcast" ? "A table like a golf broadcast's." : "The leader stands out and the rest race for the pin.");
  }
});

test("golf page: no Look on firmware without it", async ({ page, request }) => {
  await reset(request, { golflook: null });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/golf");
  await expect(page.locator("#golfpCard").getByRole("switch", { name: "Leaderboard", exact: true })).toBeVisible();
  await expect(page.locator("#golfLookRow")).toBeHidden();
});

// f1 as the firmware sends it, with what a test changes.
const f1Doc = (o) => Object.assign({ on: false, gp: "", session: "", lap: 0, cars: 0, read_s: -1, over: false, fails: 0, scene: "", drivers: [] }, o);

test("f1: no card on firmware without the F1 page", async ({ page, request }) => {
  await reset(request, { f1scenes: null, f1moments: null, f1driver: null, f1: null });
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await left(page.locator("#f1Card"));
});

test("f1: scene switches post the scenes in the panel's order and keep one on", async ({ page, request }) => {
  await reset(request, { f1scenes: "track,driver" });
  await page.goto("/");
  await tab(page, "teams");
  const card = page.locator("#f1Card");
  await open(page, "teams/f1");
  await expect(card).toBeVisible();
  const sw = (name) => card.getByRole("switch", { name, exact: true });
  await expect(sw("Track map")).toHaveAttribute("aria-checked", "true");
  await expect(sw("Gap ribbon")).toHaveAttribute("aria-checked", "false");
  await expect(sw("Battle cam")).toHaveAttribute("aria-checked", "false");
  await expect(sw("Your driver")).toHaveAttribute("aria-checked", "true");
  // Battle cam on: posted between the two already on, as the panel orders them
  await sw("Battle cam").click();
  await expectSet(request, { f1scenes: "track,battle,driver" });
  await expect(sw("Battle cam")).toHaveAttribute("aria-checked", "true");
  // Down to one, then the last one stays
  await sw("Track map").click();
  await expectSet(request, { f1scenes: "battle,driver" });
  await sw("Your driver").click();
  await expectSet(request, { f1scenes: "battle" });
  await sw("Battle cam").click();
  await expect(page.locator("#toast")).toHaveText("Keep at least one scene on.");
  expect((await deviceState(request)).f1scenes).toBe("battle");
  // Moments is its own switch
  await expect(sw("Moments")).toHaveAttribute("aria-checked", "true");
  await sw("Moments").click();
  await expectSet(request, { f1moments: "0" });
  await expect(sw("Moments")).toHaveAttribute("aria-checked", "false");
});

test("f1: a bigger screen has Look in place of the scene switches", async ({ page, request }) => {
  // 128x64: the scenes, no Look
  await reset(request, { panels: 2, rows: 1, f1look: 0 });
  await page.goto("/");
  await tab(page, "teams");
  const card = page.locator("#f1Card");
  const sw = (name) => card.getByRole("switch", { name, exact: true });
  await open(page, "teams/f1");
  await expect(sw("Track map")).toBeVisible();
  await expect(page.locator("#f1LookRow")).toBeHidden();
  // 128x128: Look, which posts its number, and Moments stays
  await reset(request, { panels: 2, rows: 2, f1look: 0 });
  await page.reload();
  await tab(page, "teams");
  const look = page.locator("#f1Look");
  await open(page, "teams/f1");
  await expect(page.locator("#f1LookRow")).toBeVisible();
  await expect(look).toHaveValue("0");
  await expect(sw("Track map")).toBeHidden();
  await expect(sw("Your driver")).toBeHidden();
  await expect(sw("Moments")).toBeVisible();
  await expect(card).toContainText("During races and sprints");
  await choose(look, "2");
  await expectSet(request, { f1look: "2" });
  await expect.poll(async () => (await deviceState(request)).f1look).toBe(2);
  // 256x64 as well
  await reset(request, { panels: 4, rows: 1, f1look: 1 });
  await page.reload();
  await tab(page, "teams");
  await expect(look).toHaveValue("1");
  await expect(sw("Gap ribbon")).toBeHidden();
});

test("f1: Follow lists the weekend's drivers and keeps one that isn't listed", async ({ page, request }) => {
  await reset(request, { f1driver: "BOT", f1: f1Doc({ gp: "QATAR GRAND PRIX", drivers: ["VER", "NOR", "ANT"] }) });
  await page.goto("/");
  await open(page, "teams/f1");
  const follow = page.locator("#f1Driver");
  await expect(follow.locator("option")).toHaveText(["Nobody", "BOT", "ANT", "NOR", "VER"]);
  await expect(follow).toHaveValue("BOT");
  await follow.selectOption("NOR");
  await expectSet(request, { f1driver: "NOR" });
  await follow.selectOption("");
  await expectSet(request, { f1driver: "" });
});

test("f1: a panel that follows nobody and has read nothing lists the grid to pick from", async ({ page, request }) => {
  await reset(request);
  const s = await deviceState(request);
  expect(s.f1driver).toBe("");
  expect(s.f1.gp).toBe("");
  await page.goto("/");
  await open(page, "teams/f1");
  const follow = page.locator("#f1Driver");
  await expect(follow).toHaveValue("");
  await expect(follow.locator("option")).toHaveCount(23);  // Nobody and the 22 drivers
  await follow.selectOption("VER");
  await expectSet(request, { f1driver: "VER" });
  await expect.poll(async () => (await deviceState(request)).f1driver).toBe("VER");
});

test("f1: the status line says what the page is doing", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  const status = page.locator("#f1Status");
  await tab(page, "teams");
  await expect(status).toHaveText("Not reading: F1 isn't on screen");
  // Up on the Scoreboard, as for a driver followed: the mock's recorded race
  await request.post("/_sportup?s=f1");
  await page.reload();
  await tab(page, "teams");
  await open(page, "teams/f1");
  await expect(page.locator("#f1Card")).toBeVisible();
  await expect(status).toHaveText("QATAR GRAND PRIX, race, lap 34, read 4 s ago");
});

// One page load per case, as with the flights status line above.
for (const [f1, words] of [
  [f1Doc({ on: true, fails: 2 }), "No race data right now, trying again"],
  // ("Loading the race weekend" never lasts: the mock reads the race at once.)
  [f1Doc({ on: true, gp: "ABU DHABI GRAND PRIX" }), "ABU DHABI GRAND PRIX: between sessions"],
  [f1Doc({ on: true, gp: "ABU DHABI GRAND PRIX", session: "QUALIFYING", read_s: 300 }), "ABU DHABI GRAND PRIX, qualifying: waiting for timing"],
  [f1Doc({ on: true, gp: "ABU DHABI GRAND PRIX", session: "FP1", read_s: 8 }), "ABU DHABI GRAND PRIX, fp1, read 8 s ago"],
  // A finished race is read every 5 minutes: its result, not "waiting"
  [f1Doc({ on: true, gp: "QATAR GRAND PRIX", session: "RACE", lap: 57, read_s: 150, over: true }), "QATAR GRAND PRIX, race over after lap 57, result read 150 s ago"],
  [f1Doc({ on: true, gp: "QATAR GRAND PRIX", session: "QUALIFYING", read_s: 290, over: true }), "QATAR GRAND PRIX, qualifying over, result read 290 s ago"],
]) {
  test(`f1: the status line says "${words}"`, async ({ page, request }) => {
    await reset(request, { f1 });
    await request.post("/_sportup?s=f1");
    await page.goto("/");
    await tab(page, "teams");
    await expect(page.locator("#f1Status")).toHaveText(words);
  });
}

// ufc as the firmware sends it, with what a test changes.
const ufcDoc = (o) => Object.assign({ on: false, card: "", bouts: 0, red: "", blue: "", state: "", round: 0, clock: 0, title: false, ahead: 0, read_s: -1, fails: 0 }, o);
const KOPYLOV = { card: "UFC FIGHT NIGHT: ADESANYA VS KOPYLOV", bouts: 14, red: "ADESANYA", blue: "KOPYLOV" };

test("ufc page: up on the Scoreboard, the UFC card says what it is doing", async ({ page, request }) => {
  await reset(request);
  await request.post("/_sportup?s=ufc");
  await page.goto("/");
  await tab(page, "teams");
  expect((await deviceState(request)).ufc.on).toBe(true);
  // The mock's recorded main event, round 3 with 2:17 left
  await open(page, "teams/ufc");
  await expect(page.locator("#ufcStatus")).toHaveText("UFC FIGHT NIGHT: ADESANYA VS KOPYLOV: ADESANYA vs KOPYLOV, round 3, 2:17 left, read 6 s ago");
});

test("ufc page: off the Scoreboard's turn it doesn't read", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "teams");
  await expect(page.locator("#ufcStatus")).toHaveText("Not reading: UFC isn't on screen");
  expect((await deviceState(request)).ufc.on).toBe(false);
});

// One page load per case. The case is in place before the page opens: a state
// read between the two posts turns ufc off again, and the mock then puts its
// recorded card in.
for (const [ufc, words, follow] of [
  [ufcDoc({ on: true, fails: 3 }), "No fight data right now, trying again"],
  // Reads failing after one worked: said, with the last good read's age
  [ufcDoc({ on: true, fails: 2, read_s: 300, ...KOPYLOV, state: "live", round: 2, clock: 240 }), "No fight data right now, trying again, last read 300 s ago"],
  [ufcDoc({ on: true }), "Loading the fight card"],
  [ufcDoc({ on: true, read_s: 4 }), "No fight card listed right now"],
  [ufcDoc({ on: true, read_s: 4, card: "UFC 335: OLIVEIRA VS. LOPES" }), "UFC 335: OLIVEIRA VS. LOPES: the bouts aren't listed yet"],
  [ufcDoc({ on: true, read_s: 20, ...KOPYLOV, state: "walkout" }), KOPYLOV.card + ": ADESANYA vs KOPYLOV, walkouts, read 20 s ago"],
  [ufcDoc({ on: true, read_s: 2, ...KOPYLOV, state: "final", round: 5, clock: 300, title: true }), KOPYLOV.card + ": ADESANYA vs KOPYLOV, title fight, final, read 2 s ago"],
  [ufcDoc({ on: true, read_s: 2, ...KOPYLOV, blue: "", state: "scheduled" }), KOPYLOV.card + ": ADESANYA vs TBA, up next, read 2 s ago"],
  [ufcDoc({ on: true, read_s: 2, ...KOPYLOV, state: "scheduled", ahead: 3 }), KOPYLOV.card + ": ADESANYA vs KOPYLOV, in 3 bouts, read 2 s ago"],
  [ufcDoc({ on: true, read_s: 2, ...KOPYLOV, state: "scheduled", ahead: 1 }), KOPYLOV.card + ": ADESANYA vs KOPYLOV, in 1 bout, read 2 s ago"],
  [ufcDoc({ on: true, read_s: 2, card: KOPYLOV.card, bouts: 14 }), KOPYLOV.card + ": Fight cards is off and you follow no fighters", { ufccards: "off" }],
  [ufcDoc({ on: true, read_s: 2, card: KOPYLOV.card, bouts: 14 }), KOPYLOV.card + ": no fighter you follow is on this card", { ufccards: "off", ufcfighters: "3895544:Bruno Silva" }],
]) {
  test(`ufc page: the status line says "${words}"`, async ({ page, request }) => {
    await reset(request, { ufc, ...follow });
    await request.post("/_sportup?s=ufc");
    await page.goto("/");
    await tab(page, "teams");
    await open(page, "teams/ufc");
    await expect(page.locator("#ufcStatus")).toHaveText(words);
  });
}

// The panel's cached document keeps the read_s of its last rebuild: 0 right
// after a good read, or the age when the last failure rebuilt it. The live
// ages win, so the age counts up between reads. One page load per case.
const NO_AGES = { wx_read_s: -1, fl_read_s: -1, fl_wait_s: 0, f1_read_s: -1 };
for (const [ufc, ufcRead, want] of [
  [ufcDoc({ on: true, read_s: 0, ...KOPYLOV, state: "live", round: 2, clock: 240 }), 45,
    KOPYLOV.card + ": ADESANYA vs KOPYLOV, round 2, 4:00 left, read 45 s ago"],
  [ufcDoc({ on: true, fails: 2, read_s: 81, ...KOPYLOV, state: "live", round: 2, clock: 240 }), 121,
    "No fight data right now, trying again, last read 121 s ago"],
]) {
  test(`ufc page: the live age wins, "${want}"`, async ({ page, request }) => {
    await reset(request, { ufc, ages: { ...NO_AGES, ufc_read_s: ufcRead } });
    await request.post("/_sportup?s=ufc");
    await page.goto("/");
    await tab(page, "teams");
    await expect(page.locator("#ufcStatus")).toHaveText(want);
  });
}

test("ufc settings: fight cards, and fighters found by name", async ({ page, request }) => {
  await reset(request);
  const asked = [];
  const sports = [];
  await page.route("https://site.web.api.espn.com/apis/common/v3/search*", (route) => {
    const url = new URL(route.request().url());
    const q = url.searchParams.get("query");
    sports.push(url.searchParams.get("sport"));
    asked.push(q);
    if (q === "down") return route.fulfill({ status: 503 });
    if (q === "silva") return route.fulfill({ json: { items: Array.from({ length: 25 }, (_, i) =>
      ({ id: String(5000 + i), displayName: "Fighter Silva " + i, sport: "mma" })) } });
    // Two fighters share this name; the footballer is left out.
    return route.fulfill({ json: { items: q === "nobody" ? [] : [
      { id: "3895544", displayName: "Bruno Silva", sport: "mma" },
      { id: "4333158", displayName: "Bruno Silva", sport: "mma", headshot: { href: "https://a.espncdn.com/i/headshots/mma/players/full/4333158.png" } },
      { id: "212", displayName: "Bruno Silva", sport: "soccer", league: "bra.1" },
    ] } });
  });
  await page.goto("/");
  await open(page, "teams/ufc");
  const cards = page.locator("#ufcCards");
  await expect(cards).toHaveValue("main");
  await choose(cards, { label: "Off" });
  await expectSet(request, { ufccards: "off" });
  expect((await deviceState(request)).ufccards).toBe("off");

  const q = page.getByRole("searchbox", { name: "Search fighters", exact: true });
  await q.fill("br");
  await q.fill("bruno");
  const tiles = page.locator("#ufcFound .tile");
  await expect(tiles).toHaveCount(2);
  expect(asked).toEqual(["bruno"]);  // two letters ask nothing
  await tiles.nth(1).click();
  await expectSet(request, { ufcfighters: "4333158:Bruno Silva" });
  await expect(tiles.nth(1)).toHaveAttribute("aria-pressed", "true");
  await expect(tiles.nth(0)).toHaveAttribute("aria-pressed", "false");
  await q.fill("nobody");
  await open(page, "teams/ufc");
  await expect(page.locator("#ufcFound")).toHaveText("No fighter matches");
  // A full page from ESPN: the 25 show, and it says to type more
  await q.fill("silva");
  await expect(tiles).toHaveCount(25);
  await expect(page.locator("#ufcFound .hint")).toHaveText("More fighters match than ESPN sends at once. Type more of the name to find others.");
  await q.fill("bruno");
  await expect(tiles).toHaveCount(2);
  await expect(page.locator("#ufcFound .hint")).toHaveCount(0);
  // ESPN is asked for fighters only, so a common name isn't crowded out by
  // 25 players from other sports
  expect(sports.length).toBe(asked.length);
  expect(sports.every((s) => s === "mma")).toBe(true);
  await q.fill("down");
  await expect(page.locator("#ufcFound")).toHaveText("Couldn't reach ESPN's search. Try again in a moment.");

  // Still followed after a reload, from the panel; the row's button stops it.
  await page.reload();
  await tab(page, "teams");
  await expect(cards).toHaveValue("off");
  await open(page, "teams/ufc");
  await expect(page.locator("#ufcMine .ctl")).toHaveText(/Bruno Silva/);
  await page.getByRole("button", { name: "Stop following Bruno Silva" }).click();
  await expectSet(request, { ufcfighters: "" });
  await expect(page.locator("#ufcMine .ctl")).toHaveCount(0);
});

test("ufc settings: a ninth fighter is turned away, and older firmware has no card", async ({ page, request }) => {
  const eight = [1, 2, 3, 4, 5, 6, 7, 8].map((i) => i + ":Fighter " + i).join(",");
  await reset(request, { ufcfighters: eight });
  await page.route("https://site.web.api.espn.com/apis/common/v3/search*", (route) =>
    route.fulfill({ json: { items: [{ id: "4285679", displayName: "Israel Adesanya", sport: "mma" }] } }));
  await page.goto("/");
  await tab(page, "teams");
  await open(page, "teams/ufc");
  await expect(page.locator("#ufcMine .ctl")).toHaveCount(8);
  await page.locator("#ufcQ").fill("adesanya");
  await page.locator("#ufcFound .tile").click();
  await expect(page.locator("#toast")).toHaveText("That's the most fighters the panel follows");
  expect((await deviceState(request)).ufcfighters).toBe(eight);

  await reset(request, { ufccards: null });
  await page.reload();
  await tab(page, "teams");
  await open(page, "teams/golf");
  await expect(page.locator("#golfpCard")).toBeVisible();
  await expect(page.locator("#ufcCard")).toBeHidden();
});

// ---- Help shape Game Day: the box for ideas, sent to the Ideas hub --------
const HUB = "https://ideas.gameday-scoreboard.com/v1/";
const ABOUT = [{ key: "bigplays", name: "Big plays" }, { key: "new", name: "Something new" }, { key: "unsure", name: "Not sure" }];
// The hub open, its About list, and every idea posted to it (answered by `answer`).
const openIdea = async (page) => { await tab(page, "device"); await page.locator("#row-device-idea").click(); };
const hubOpen = async (page, answer = (route) => route.fulfill({ json: { ok: true, id: "id1" } })) => {
  const posted = [];
  await page.route(HUB + "status", (route) => route.fulfill({ json: { open: true } }));
  await page.route(HUB + "about", (route) => route.fulfill({ json: ABOUT }));
  await page.route(HUB + "ideas", (route) => {
    posted.push(JSON.parse(route.request().postData()));
    return answer(route);
  });
  return posted;
};

test("Help shape Game Day stays hidden while the hub doesn't answer or is closed", async ({ page, request }) => {
  await reset(request);
  // Each check waits for the page to have asked the hub, and a moment more
  // for it to act on the answer, so a hidden link isn't just one not decided yet.
  const asked = async (load) => {
    const done = page.waitForEvent("requestfinished", (r) => r.url() === HUB + "status").catch(() => null);
    const failed = page.waitForEvent("requestfailed", (r) => r.url() === HUB + "status").catch(() => null);
    await load();
    await Promise.race([done, failed]);
    await sleep(300);
  };
  // The fixture answers every outside address with a 404.
  await asked(() => page.goto("/#device"));
  await expect(page.locator("#row-device-idea")).toBeHidden();

  await page.route(HUB + "status", (route) => route.fulfill({ json: { open: false } }));
  await asked(() => page.reload());
  await expect(page.locator("#row-device-idea")).toBeHidden();

  // A network failure, not a reply.
  await page.unroute(HUB + "status");
  await page.route(HUB + "status", (route) => route.abort());
  await asked(() => page.reload());
  await expect(page.locator("#row-device-idea")).toBeHidden();

  // And open: the same page shows it, so the checks above could have failed.
  await page.unroute(HUB + "status");
  await page.route(HUB + "status", (route) => route.fulfill({ json: { open: true } }));
  await asked(() => page.reload());
  await expect(page.locator("#row-device-idea")).toBeVisible();
});

test("Help shape Game Day sends an idea with the panel details ticked by default", async ({ page, request }) => {
  await reset(request);
  const posted = await hubOpen(page);
  await page.goto("/");
  await openIdea(page);
  const box = page.locator("#ideasModal");
  await expect(box).toBeVisible();
  await expect(box.locator("h2")).toHaveText("Help shape Game Day");
  await expect(box).toContainText("Suggest an idea or a change");
  await expect(box).toContainText("So we can ask you about it, and tell you if it happens.");
  await expect(box).toContainText("Or try what's coming next in the Beta Lab.");
  await expect(box.getByRole("link", { name: "Beta Lab" })).toHaveAttribute("href", "https://lab.gameday-scoreboard.com");
  // The About list comes from the hub, after "Choose one".
  await expect(page.locator("#ideaAbout option")).toHaveText(["Choose one", "Big plays", "Something new", "Not sure"]);
  await expect(page.getByLabel("Invite me to try ideas before they ship")).not.toBeChecked();
  await expect(page.getByLabel("Include my panel details")).toBeChecked();
  // Exactly what goes, from the panel's own state.
  await expect(page.locator("#ideaDetailsList")).toHaveText("Sends firmware 1.5.4 and board waveshare. Never your Wi-Fi name or where you are.");

  await page.locator("#ideaText").fill("  Show the halftime score bigger  ");
  await page.locator("#ideaSend").click();
  await expect(page.locator("#ideaMsg")).toHaveText(/^Thanks for the idea\./);
  expect(posted).toEqual([{
    text: "Show the halftime score bigger", invite: false, source: "device",
    details: { app: "device", firmware: "1.5.4", board: "waveshare" },
  }]);
  await expect(page.locator("#ideaText")).toHaveValue("");
});

test("Help shape Game Day sends About, email and the invite, and no details when unticked", async ({ page, request }) => {
  await reset(request);
  const posted = await hubOpen(page);
  await page.goto("/");
  await openIdea(page);
  await page.locator("#ideaText").fill("Golf on the panel");
  await page.locator("#ideaAbout").selectOption("new");
  await page.locator("#ideaEmail").fill("fan@example.com");
  await page.getByLabel("Invite me to try ideas before they ship").check();
  await page.getByLabel("Include my panel details").uncheck();
  await expect(page.locator("#ideaDetailsList")).toHaveText("Nothing about the panel is sent.");
  await page.locator("#ideaSend").click();
  await expect(page.locator("#ideaMsg")).toHaveText(/^Thanks for the idea\./);
  expect(posted).toEqual([{ text: "Golf on the panel", invite: true, source: "device", about: "new", email: "fan@example.com" }]);
});

test("Help shape Game Day keeps the words when the hub doesn't answer, and shows its reason when it refuses", async ({ page, request }) => {
  await reset(request);
  let mode = "down";
  const posted = await hubOpen(page, (route) => mode === "down" ? route.abort()
    : route.fulfill({ status: 429, json: { ok: false, error: "Too many ideas from here today. Try again tomorrow." } }));
  await page.goto("/");
  await openIdea(page);
  // Nothing written: nothing sent.
  await page.locator("#ideaSend").click();
  await expect(page.locator("#ideaMsg")).toHaveText("Write your idea first.");
  expect(posted).toEqual([]);

  await page.locator("#ideaText").fill("A countdown to opening day");
  await page.locator("#ideaSend").click();
  await expect(page.locator("#ideaMsg")).toHaveText("Couldn't send. Try again in a minute.");
  await expect(page.locator("#ideaText")).toHaveValue("A countdown to opening day");

  mode = "refuse";
  await page.locator("#ideaSend").click();
  await expect(page.locator("#ideaMsg")).toHaveText("Too many ideas from here today. Try again tomorrow.");
  await expect(page.locator("#ideaText")).toHaveValue("A countdown to opening day");
  expect(posted.length).toBe(2);

  // Closed and opened again, and after a reload, the words are still there.
  await page.locator("#ideaCancel").click();
  await expect(page.locator("#ideasModal")).toBeHidden();
  await page.reload();
  await openIdea(page);
  await expect(page.locator("#ideaText")).toHaveValue("A countdown to opening day");
});

test("Help shape Game Day sends what its details line says, when the panel's state comes in after the box opens", async ({ page, request }) => {
  await reset(request);
  const posted = await hubOpen(page);
  // Hold every state read until the box is open.
  let release;
  const held = new Promise((r) => { release = r; });
  await page.route("**/gameday/state*", async (route) => { await held; await route.continue(); });
  await page.goto("/");
  await openIdea(page);
  await expect(page.locator("#ideaDetailsList")).toHaveText("Sends that it came from the panel's page. Never your Wi-Fi name or where you are.");
  // Sent now, it's just as the line says: nothing about the panel yet.
  await page.locator("#ideaText").fill("Bigger clock");
  await page.locator("#ideaSend").click();
  await expect(page.locator("#ideaMsg")).toHaveText(/^Thanks for the idea\./);
  expect(posted[0].details).toEqual({ app: "device" });

  // The state arrives with the box still open: the line follows it, and so does the next send.
  release();
  await expect(page.locator("#ideaDetailsList")).toHaveText("Sends firmware 1.5.4 and board waveshare. Never your Wi-Fi name or where you are.");
  await page.locator("#ideaText").fill("Bigger score");
  await page.locator("#ideaSend").click();
  await expect.poll(() => posted.length).toBe(2);
  expect(posted[1].details).toEqual({ app: "device", firmware: "1.5.4", board: "waveshare" });
});

// ---- first-run setup: Quick start and Make it yours ---------------------------
// A panel nobody has set up: no mode or team picked yet (state setup false).
const NEW_PANEL = { setup: false, favs: [{}, {}, {}, {}], next: [] };
const COWBOYS_NEXT = [{ slot: 1, t: { l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, id: "401772001", s: "PRE",
  kick: 1792531500, oi: 21, oa: "PHI", ts: 0, os: 0, tv: "FOX", detail: "Sun 3:25 PM", done: false }];
const wizTitle = (page) => page.locator("#wizTitle");
// A range input can't be typed into: set it and send the change a release of the thumb sends.
const slide = (locator, v) => locator.evaluate((r, v) => {
  r.value = v;
  r.dispatchEvent(new Event("input"));
  r.dispatchEvent(new Event("change"));
}, String(v));
const lightPosts = async (request) => (await entityPosts(request)).filter((p) => p.path.startsWith("/light/"));

// Whether #toast, while it shows, is what's in front at its middle. It takes no
// taps, so it is made to for the look.
const toastInFront = (page) => page.evaluate(() => {
  const t = document.querySelector("#toast");
  if (!t.classList.contains("on")) return "not showing";
  t.style.pointerEvents = "auto";
  const b = t.getBoundingClientRect();
  const top = document.elementFromPoint(b.x + b.width / 2, b.y + b.height / 2);
  t.style.pointerEvents = "";
  return top === t ? "in front" : "behind " + (top && (top.id || top.className));
});

test("on a phone a failure shows over setup and over the team chooser", async ({ page, request }) => {
  await page.setViewportSize({ width: 390, height: 844 });
  await reset(request, NEW_PANEL, ["set"]);
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  for (let i = 0; i < 2; i++) await page.locator("#wizSkip").click();
  await page.getByRole("radio", { name: /^Every game/ }).click();
  await expect(page.locator("#toast")).toHaveText("Device did not respond (HTTP 500). Try again.");
  expect(await toastInFront(page)).toBe("in front");

  await page.locator("#wizBack").click();
  await page.locator("#wizSearch").click();
  await expect(page.locator("#modal")).toBeVisible();
  await expect(page.locator("#toast")).not.toHaveClass("toast on");
  await openLeague(page, "nfl");
  await page.locator("#modal .tile").first().click();
  await expect(page.locator("#toast")).toHaveClass("toast on");
  expect(await toastInFront(page)).toBe("in front");
});

const FAILED = "Device did not respond (HTTP 500). Try again.";
test("a setup the panel never got goes again with Next", async ({ page, request }) => {
  const teams = { ...NEW_PANEL, favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}], next: COWBOYS_NEXT };
  await reset(request, teams, ["set"]);
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  for (let i = 0; i < 2; i++) await page.locator("#wizSkip").click();
  await page.getByRole("radio", { name: /^Game days only/ }).click();
  await expect(page.locator("#toast")).toHaveText(FAILED);
  // The panel answers again
  await reset(request, teams);
  await page.locator("#wizNext").click();
  await expectSet(request, { mode: "4", wake: "1", after: "off" });
  expect((await deviceState(request)).wake).toBe(true);
});

test("a setup that fails after a quick Next goes again", async ({ page, request }) => {
  const teams = { ...NEW_PANEL, favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}], next: COWBOYS_NEXT };
  await reset(request, teams);
  // The pick's post and the page's own second try fail, both only after
  // Next is tapped; every other post reaches the mock.
  let tapped;
  const nextTapped = new Promise((res) => (tapped = res));
  let failed = 0;
  await page.route("**/gameday/set?*", async (route) => {
    if (failed < 2 && new URL(route.request().url()).searchParams.get("wake") === "1") {
      failed++;
      await nextTapped;
      return route.fulfill({ status: 500, body: "" });
    }
    await route.continue();
  });
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  for (let i = 0; i < 2; i++) await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("What's this panel for?");
  await page.getByRole("radio", { name: /^Game days only/ }).click();
  await expect.poll(() => failed).toBe(1);
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("You're all set");
  tapped();
  await expect(page.locator("#toast")).toHaveText(FAILED);
  expect(failed).toBe(2);
  await expectSet(request, { mode: "4", wake: "1", after: "off" });
  expect((await deviceState(request)).wake).toBe(true);
});

test("setup's leagues and night times the panel never got go back to the panel's", async ({ page, request }) => {
  const night = { night: true, nightstart: "23:00", nightend: "07:00" };
  await reset(request, night);
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  await page.locator("#row-device-setup").click();
  await page.getByRole("button", { name: /^Make it yours/ }).click();
  await page.locator("#wizSkip").click();
  await page.getByRole("radio", { name: "College" }).click();
  await expect.poll(async () => (await deviceState(request)).live_auto).toBe(false);
  const wcvb = page.locator('.wizlg .chip[data-lg="wcvb"]');
  await expect(wcvb).toHaveAttribute("aria-pressed", "true");
  await page.locator(".wizlg .xbtn", { hasText: "Volleyball" }).click();
  await reset(request, night, ["set"]);
  await wcvb.click();
  await expect(page.locator("#toast")).toHaveText(FAILED);
  await expect(wcvb).toHaveAttribute("aria-pressed", "true");
  await page.getByRole("radio", { name: "Pro", exact: true }).click();
  await expect(page.locator(".wizlg .chip").first()).toHaveText("NFL");
  await expect(page.getByRole("radio", { name: "College" })).toHaveAttribute("aria-checked", "true");
  await expect(page.locator(".wizlg .chip").first()).toHaveText("College football");
  for (let i = 0; i < 2; i++) await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("Brightness");
  await page.locator("#wizNightStart").fill("21:15");
  await page.locator("#wizNightStart").blur();
  await expect(page.locator("#wizNightStart")).toHaveValue("23:00");
});

test("setup's Night brightness the panel never got goes back to the panel's", async ({ page, request }) => {
  const night = { night: true, nightstart: "23:00", nightend: "07:00", nightlevel: 16 };
  await reset(request, night);
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  await page.locator("#row-device-setup").click();
  await page.getByRole("button", { name: /^Make it yours/ }).click();
  for (let i = 0; i < 3; i++) await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("Brightness");
  const level = page.locator("#wizNightLevel");
  await expect(level).toHaveValue("16");
  await reset(request, night, ["set"]);
  await slide(level, 200);
  await expect(page.locator("#toast")).toHaveText(FAILED);
  expect(await sets(request)).toEqual([{ nightlevel: "200" }, { nightlevel: "200" }]);
  await expect(level).toHaveValue("16");
  // One the panel takes stays, and is the level a later failure goes back to.
  await reset(request, night);
  await slide(level, 40);
  await expectSet(request, { nightlevel: "40" });
  await expect(level).toHaveValue("40");
  await reset(request, Object.assign({}, night, { nightlevel: 40 }), ["set"]);
  await slide(level, 90);
  await expect(page.locator("#toast")).toHaveText(FAILED);
  await expect(level).toHaveValue("40");
});

// Favorites, a playlist and an effect playlist, with every settings post
// refused: set posts by the mock, playlist posts (the settings import) here.
const refuseSaves = async (page, request) => {
  const t = (l, id, abbr, name) => ({ l, id, abbr, name });
  await reset(request, {
    favs: [t("nfl", 6, "DAL", "Dallas Cowboys"), t("nfl", 34, "HOU", "Houston Texans"), {}, {}],
    lists: [{ n: "Sundays", f: [0], days: "0" }],
    fxlists: [{ n: "Party", shuffle: false, fx: [{ e: "Matrix", p: "Default", s: 128, i: 128, w: 15 }] }],
  }, ["set"]);
  const refused = { n: 0 };
  await page.route("**/gameday/settings", (route) => {
    if (route.request().method() !== "POST") return route.continue();
    refused.n++;
    return route.fulfill({ status: 500, body: "" });
  });
  await page.goto("/");
  return refused;
};

test("a playlist's hours and Only today's games the panel never got go back to the panel's", async ({ page, request }) => {
  const refused = await refuseSaves(page, request);
  await tab(page, "teams");
  const box = page.locator("#listCtls .plist").nth(0);
  const from = box.getByLabel("from Sundays");
  const fromWas = await from.inputValue();
  await open(page, "teams/playlists");
  await from.fill("11:00");
  await expect.poll(() => refused.n).toBe(2);
  await expect(page.locator("#toast")).toHaveText(FAILED);
  await expect(from).toHaveValue(fromWas);
  const today = box.getByLabel("Only today's games Sundays");
  const todayWas = await today.inputValue();
  await choose(today, todayWas === "1" ? "0" : "1");
  await expect.poll(() => refused.n).toBe(4);
  await expect(today).toHaveValue(todayWas);
  // A later read keeps the panel's value.
  const read = page.waitForResponse((r) => r.url().includes("/gameday/state"));
  await push(request);
  await read;
  await expect(today).toHaveValue(todayWas);
  await expect(from).toHaveValue(fromWas);
});

test("an effect playlist's effect the panel never got goes back to the panel's", async ({ page, request }) => {
  const refused = await refuseSaves(page, request);
  await tab(page, "display");
  const effect = page.locator("#fxCard").getByRole("combobox", { name: "Effect 1 in Party" });
  await open(page, "display/effects");
  await expect(effect).toHaveValue("Matrix");
  await choose(effect, "Drift");
  await expect.poll(() => refused.n).toBe(2);
  await expect(page.locator("#toast")).toHaveText(FAILED);
  await expect(effect).toHaveValue("Matrix");
});

test("a remote button the panel never got goes back to the panel's", async ({ page, request }) => {
  await refuseSaves(page, request);
  await tab(page, "device");
  await open(page, "device/remote");
  const b1 = page.locator("#remoteBtns .rbtn").nth(0).locator("select");
  await expect(b1).toHaveValue("fav");
  await choose(b1, "all");
  await expect.poll(async () => (await sets(request)).filter((q) => q.remote1).length).toBe(2);
  await expect(page.locator("#toast")).toHaveText(FAILED);
  await expect(b1).toHaveValue("fav");
  expect((await deviceState(request)).remote[0].v).toBe("fav");
});

test("a rare planes chip moves on the tap, before the panel answers", async ({ page, request }) => {
  await reset(request, flTown);
  await page.goto("/");
  await pickPage(page, "Flights");
  await open(page, "display/flights");
  await expect(page.locator("#flRareChips .chip.on")).toHaveText("On Flights");
  await expect(page.locator("#flKindChips .chip.on")).toHaveText("Notable");
  let answer;
  const answered = new Promise((r) => (answer = r));
  let waiting = 0;
  await page.route("**/gameday/set?*", async (route) => {
    waiting++;
    await answered;
    await route.continue();
  });
  await page.locator("#flKindChips .chip", { hasText: "Military" }).click();
  await expect.poll(() => waiting).toBe(1);
  await expect(page.locator("#flKindChips .chip.on")).toHaveText("Military");
  await page.locator("#flRareChips .chip", { hasText: "Off" }).click();
  // Still held: the chip and the row it hides follow the tap.
  await expect(page.locator("#flRareChips .chip.on")).toHaveText("Off");
  await expect(page.locator("#flKindChips")).toBeHidden();
  expect(await sets(request)).not.toContainEqual({ flkind: "1" });
  answer();
  await expectSet(request, { flkind: "1" });
  await expectSet(request, { flrare: "1" });
  await expect(page.locator("#flRareChips .chip.on")).toHaveText("Off");
});

test("After the final shows a time the list doesn't offer as its own choice, in order", async ({ page, request }) => {
  await reset(request, { release: 240 });
  await page.goto("/");
  await open(page, "teams/play");
  const release = page.locator("#release");
  await expect(release).toHaveValue("240");
  await expect(release.locator("option:checked")).toHaveText("4 min");
  await expect(release.locator("option")).toHaveText(["30 s", "1 min", "2 min", "4 min", "5 min", "10 min", "15 min", "30 min", "60 min"]);
  await reset(request, { release: 45 });
  await page.reload();
  await expect(release).toHaveValue("45");
  await expect(release.locator("option")).toHaveText(["30 s", "45 s", "1 min", "2 min", "5 min", "10 min", "15 min", "30 min", "60 min"]);
  await open(page, "teams/play");
  await release.selectOption("300");
  await expectSet(request, { release: "300" });
});

test("a setup question whose answer the panel never got goes back to the panel's", async ({ page, request }) => {
  await reset(request, {}, ["set"]);
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  await page.locator("#row-device-setup").click();
  await page.getByRole("button", { name: /^Make it yours/ }).click();
  for (let i = 0; i < 5; i++) await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("Big moments");
  await expect(page.getByRole("radio", { name: "Fireworks and confetti" })).toHaveAttribute("aria-checked", "true");
  await page.getByRole("radio", { name: "Nothing" }).click();
  await expect(page.getByRole("radio", { name: "Nothing" })).toHaveAttribute("aria-checked", "true");
  await expect(page.locator("#toast")).toHaveText(FAILED);
  await expect(page.getByRole("radio", { name: "Fireworks and confetti" })).toHaveAttribute("aria-checked", "true");
  await expect(page.getByRole("radio", { name: "Nothing" })).toHaveAttribute("aria-checked", "false");
});

// What Game days only and Clock and scores turn on, left by a setup run another day.
for (const { was, state, cards, pick, sent, says, left } of [
  { was: "Game days only", state: { wake: true, after: "off" }, pick: "Clock and scores",
    sent: { wake: "0", after: "scoreboard", mode: "4", cards: "clock:1,next:0" }, left: [false, "scoreboard", true, false], says: /^A clock most of the time/ },
  { was: "Game days only", state: { wake: true, after: "off" }, pick: "Every game",
    sent: { wake: "0", after: "scoreboard", mode: "5", favtake: "1" }, left: [false, "scoreboard", true, true], says: /^Showing / },
  { was: "Clock and scores", cards: "clock:1,next:0", pick: "My teams",
    sent: { cards: "next:1", mode: "4", wake: "0", after: "scoreboard" }, left: [false, "scoreboard", true, true], says: /their next game in between/ },
]) {
  test(`setup run again on a panel set to ${was}: ${pick} undoes it`, async ({ page, request }) => {
    await reset(request, { mode: 4, favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}], next: COWBOYS_NEXT, ...state });
    if (cards) await request.post("/gameday/set?cards=" + encodeURIComponent(cards));
    await page.goto("/");
    await settingsIn(page);
    await tab(page, "device");
    await page.locator("#row-device-setup").click();
    await page.getByRole("button", { name: /^Quick start/ }).click();
    for (let i = 0; i < 2; i++) await page.locator("#wizSkip").click();
    await page.getByRole("radio", { name: new RegExp("^" + pick) }).click();
    await expectSet(request, sent);
    const st = await deviceState(request);
    const on = (id) => st.cards.find((c) => c.id === id).on;
    expect([st.wake, st.after, on("clock"), on("next")]).toEqual(left);
    await page.locator("#wizNext").click();
    await expect(page.locator("#wizSays")).toHaveText(says);
  });
}

test("setup run again on Clock and scores: going past it to My teams still brings the countdown back", async ({ page, request }) => {
  await reset(request, { mode: 4, favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}], next: COWBOYS_NEXT });
  await request.post("/gameday/set?cards=clock:1,next:0");
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  await page.locator("#row-device-setup").click();
  await page.getByRole("button", { name: /^Quick start/ }).click();
  for (let i = 0; i < 2; i++) await page.locator("#wizSkip").click();
  await page.getByRole("radio", { name: /^Clock and scores/ }).click();
  await expectSet(request, { mode: "4", cards: "clock:1,next:0" });
  await page.getByRole("radio", { name: /^My teams/ }).click();
  await expectSet(request, { cards: "next:1", mode: "4", wake: "0", after: "scoreboard" });
});

test("setup run again: the setup the panel already has leaves the cards picked on the Display tab", async ({ page, request }) => {
  await reset(request, { mode: 5, favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}], next: COWBOYS_NEXT });
  await request.post("/gameday/set?cards=clock:1,next:0");
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  await page.locator("#row-device-setup").click();
  await page.getByRole("button", { name: /^Quick start/ }).click();
  for (let i = 0; i < 2; i++) await page.locator("#wizSkip").click();
  await page.getByRole("radio", { name: /^Every game/ }).click();
  await expectSet(request, { mode: "5", favtake: "1" });
  // Another one and back: the cards come back too
  await page.getByRole("radio", { name: /^My teams/ }).click();
  await expect.poll(async () => (await deviceState(request)).cards.find((c) => c.id === "next").on).toBe(true);
  await page.getByRole("radio", { name: /^Every game/ }).click();
  await expect.poll(async () => (await deviceState(request)).cards.filter((c) => c.id === "clock" || c.id === "next").map((c) => c.id + ":" + c.on).sort())
    .toEqual(["clock:true", "next:false"]);
});

test("setup opens by itself on a panel not set up yet, and from Run setup after that", async ({ page, request }) => {
  await reset(request, NEW_PANEL);
  await page.goto("/");
  await expect(page.locator("#wiz")).toBeVisible();
  await expect(wizTitle(page)).toHaveText("Let's set up your scoreboard");
  await expect(page.locator("#wizNow")).toHaveText("No games on right now");
  await expect(page.locator(".wizcard b")).toHaveText(["Quick start", "Make it yours"]);
  await expect(page.locator(".wizcard .wiztime")).toHaveText(["About 1 minute", "About 3 minutes"]);
  await expect(page.locator("#wizBody .hint")).toHaveText(
    "Either way, everything can be changed later, and you can run this setup again from the Device tab.");
  // Skip setup on Welcome closes it and sends nothing.
  await page.locator("#wizSkip").click();
  await expect(page.locator("#wiz")).toBeHidden();
  expect(await sets(request)).toEqual([]);

  // A panel that is set up doesn't open it by itself.
  await reset(request);
  await page.goto("/");
  await expect(page.locator("#modes button.on")).toHaveText(/^Favorite teams/);
  await expect(page.locator("#wiz")).toBeHidden();
  await tab(page, "device");
  await page.locator("#row-device-setup").click();
  await expect(wizTitle(page)).toHaveText("Let's set up your scoreboard");
  await page.locator("#wizClose").click();
  await expect(page.locator("#wiz")).toBeHidden();
});

// A panel built at home: no size from the bench (state built ""), set to 64x64.
const HOME_BUILT = { ...NEW_PANEL, built: "", panels: 1, rows: 1 };

test("a panel built at home is asked which panels it drives first, and setup goes on at its name after the restart", async ({ page, request }) => {
  await reset(request, HOME_BUILT);
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await expect(wizTitle(page)).toHaveText("Which panels does it drive?");
  await expect(page.locator("#wizStep")).toHaveText("Quick start · 1 of 5");
  await expect(page.locator("#wizBody > p.hint").first()).toHaveText(
    "Pick the picture that matches the panels on this board, so the scoreboard draws right.");
  await expect(page.locator("#wizBody .panelpick")).toHaveText(["128x64", "64x64", "192x64", "256x64", "128x128"]);
  // Nothing picked to start, even the size it runs at, so Next waits for a tap.
  await expect(page.locator('#wizBody .panelpick[aria-checked="true"]')).toHaveCount(0);
  await expect(page.locator("#wizSizeLine")).toHaveText("Go by the total size. It doesn't matter how many panels make it.");
  await expect(page.locator("#wizNext")).toBeDisabled();
  await page.locator('#wizBody .panelpick[data-v="2x2"]').click();
  await expect(page.locator("#wizSizeLine")).toHaveText("Next restarts the panel as 128x128.");
  await page.locator('#wizBody .panelpick[data-v="3"]').click();
  await expect(page.locator("#wizSizeLine")).toHaveText("Next restarts the panel as 192x64.");
  await page.locator('#wizBody .panelpick[data-v="2"]').click();
  await expect(page.locator('#wizBody .panelpick[aria-checked="true"]')).toHaveText("128x64");
  await expect(page.locator("#wizSizeLine")).toHaveText("Next restarts the panel as 128x64.");
  await expect(page.locator("#wizNext")).toBeEnabled();
  await page.locator("#wizNext").click();
  await expectSet(request, { panels: "2" });
  await expect(page.locator("#wizSizeLine")).toHaveText(
    "Restarting as 128x64. Setup goes on when the panel is back, in about 10 seconds.");
  await expect(page.locator("#wizNext")).toBeDisabled();
  await expect(page.locator("#wizSkip")).toBeDisabled();
  expect((await deviceState(request)).panels).toBe(2);
  // The restart reloads the page, which opens setup again at the next screen.
  await page.reload();
  await expect(wizTitle(page)).toHaveText("Where is this scoreboard?");
  await expect(page.locator("#wizStep")).toHaveText("Quick start · 2 of 5");
  // Only once: another load opens at Welcome, as on any panel not set up.
  await page.reload();
  await expect(wizTitle(page)).toHaveText("Let's set up your scoreboard");
  expect((await sets(request)).filter((q) => "panels" in q)).toEqual([{ panels: "2" }]);
});

// A panel whose flash write fails answers the set and keeps its size, so it
// never restarts: the screen reads the size back, says so, and opens again.
test("the size screen: a size the panel didn't save says so, and Next and Skip work again", async ({ page, request }) => {
  await reset(request, HOME_BUILT, ["nosave"]);
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await expect(wizTitle(page)).toHaveText("Which panels does it drive?");
  await toastLog(page);
  await page.locator('#wizBody .panelpick[data-v="2"]').click();
  await page.locator("#wizNext").click();
  await expectSet(request, { panels: "2" });
  await expect(page.locator("#wizSizeLine")).toHaveText(
    "Restarting as 128x64. Setup goes on when the panel is back, in about 10 seconds.");
  await expect(page.locator("#wizNext")).toBeDisabled();
  const NOT_SAVED = "The panel didn't save that change, so it isn't restarting. Try again.";
  await expect(page.locator("#toast")).toHaveText(NOT_SAVED, { timeout: 15000 });
  expect(await page.evaluate(() => window.toastLog)).toEqual([NOT_SAVED]);
  await expect(page.locator("#gone")).toBeHidden();
  await expect(wizTitle(page)).toHaveText("Which panels does it drive?");
  await expect(page.locator("#wizSizeLine")).toHaveText("Next restarts the panel as 128x64.");
  await expect(page.locator("#wizNext")).toBeEnabled();
  await expect(page.locator("#wizSkip")).toBeEnabled();
  await expect(page.locator("#wizBody .panelpick:disabled")).toHaveCount(0);
  expect((await deviceState(request)).panels).toBe(1);
  // Setup isn't promised past the size screen any more: a reload opens at Welcome.
  await page.reload();
  await expect(wizTitle(page)).toHaveText("Let's set up your scoreboard");
});

test("Escape in the team chooser over setup closes only the chooser", async ({ page, request }) => {
  await reset(request, NEW_PANEL);
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await expect(wizTitle(page)).toHaveText("Where is this scoreboard?");
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("Where's home?");
  await page.locator("#wizSearch").click();
  await expect(page.locator("#modal")).toBeVisible();
  await page.keyboard.press("Escape");
  await expect(page.locator("#modal")).toBeHidden();
  await expect(page.locator("#wiz")).toBeVisible();
  await expect(wizTitle(page)).toHaveText("Where's home?");
  // With the chooser shut, Escape closes setup, which sends walk=0 once.
  await page.keyboard.press("Escape");
  await expect(page.locator("#wiz")).toBeHidden();
  await expect.poll(async () => (await walks(request)).filter((w) => w === "0")).toEqual(["0"]);
});

test("the size screen: Skip and the size it runs at change nothing, and a ready-made unit or older firmware is never asked", async ({ page, request }) => {
  await reset(request, HOME_BUILT);
  await page.goto("/");
  await page.getByRole("button", { name: /^Make it yours/ }).click();
  await expect(wizTitle(page)).toHaveText("Which panels does it drive?");
  await expect(page.locator("#wizStep")).toHaveText("Make it yours · 1 of 8");
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("Where is this scoreboard?");
  await page.locator("#wizBack").click();
  await expect(wizTitle(page)).toHaveText("Which panels does it drive?");
  await expect(page.locator('#wizBody .panelpick[aria-checked="true"]')).toHaveCount(0);
  await expect(page.locator("#wizNext")).toBeDisabled();
  await page.locator('#wizBody .panelpick[data-v="1"]').click();
  await expect(page.locator("#wizSizeLine")).toHaveText("Next keeps it at 64x64.");
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("Where is this scoreboard?");
  await expect(page.locator("#wizSkip")).toBeEnabled();
  expect((await sets(request)).filter((q) => "panels" in q)).toEqual([]);

  // A ready-made unit says the size the bench wrote; firmware from before it says nothing.
  for (const built of ["128x64", null]) {
    await reset(request, { ...NEW_PANEL, built });
    await page.goto("/");
    await page.getByRole("button", { name: /^Quick start/ }).click();
    await expect(wizTitle(page)).toHaveText("Where is this scoreboard?");
    await expect(page.locator("#wizStep")).toHaveText("Quick start · 1 of 4");
  }
});

test("the size screen keeps its place when the panel doesn't take the size", async ({ page, request }) => {
  await reset(request, HOME_BUILT, ["set"]);
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await page.locator('#wizBody .panelpick[data-v="4"]').click();
  await page.locator("#wizNext").click();
  await expect(page.locator("#toast")).toHaveText("The panel didn't take the size. Try again.");
  await expect(wizTitle(page)).toHaveText("Which panels does it drive?");
  await expect(page.locator("#wizNext")).toBeEnabled();
  await expect(page.locator("#wizSizeLine")).toHaveText("Next restarts the panel as 256x64.");
  await page.reload();
  await expect(wizTitle(page)).toHaveText("Let's set up your scoreboard");
});

test("setup's Welcome says what the panel shows now", async ({ page, request }) => {
  await reset(request);
  const g = (await deviceState(request)).game;
  await reset(request, { ...NEW_PANEL, game: { ...g, s: "IN", ts: 21, os: 17, detail: "3rd quarter" } });
  await page.goto("/");
  await expect(page.locator("#wizNow")).toHaveText("On your panel now: DAL 21, PHI 17, 3rd quarter");
});

test("Quick start: a town the weather service didn't answer for isn't called unknown", async ({ page, request }) => {
  const wx = { place: "", lat: 0, lon: 0, lookup: 0, read: -1 };
  for (const [w, words] of [
    [{ ...wx, trouble: NO_WX }, NO_WX.head + ". " + NO_WX.text],
    [{ ...wx, trouble: NO_NET }, NO_NET.head + ". " + NO_NET.text],
    [{ ...wx, lookup: 200 }, "Couldn't find Coppell. Try the city and state, or a ZIP code."],
  ]) {
    await reset(request, { ...NEW_PANEL, town: "Coppell", wx: w });
    await page.goto("/");
    await page.reload();
    await page.getByRole("button", { name: /^Quick start/ }).click();
    await page.locator("#wizSkip").click();
    await expect(wizTitle(page)).toHaveText("Where's home?");
    await expect(page.locator("#wizPlace")).toHaveText(words);
  }
});

test("Quick start: home, what the panel is for and the payoff, each choice sent as it is made", async ({ page, request }) => {
  await reset(request, { ...NEW_PANEL, next: COWBOYS_NEXT });
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await expect(wizTitle(page)).toHaveText("Where is this scoreboard?");
  await expect(page.locator("#wizStep")).toHaveText("Quick start · 1 of 4");
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("Where's home?");
  await expect(page.locator("#wizStep")).toHaveText("Quick start · 2 of 4");
  // No location button: the page is plain http, and browsers share location with https pages only.
  await expect(page.getByRole("button", { name: /location/i })).toHaveCount(0);
  await page.locator("#wizTown").fill("Coppell");
  await page.locator("#wizFind").click();
  // The town alone: the Weather card's switch stays off.
  await expectSet(request, { town: "Coppell", wxon: "0" });
  await expect(page.locator("#wizPlace")).toHaveText("Found Coppell, Texas.");
  expect((await deviceState(request)).wxon).toBe(false);
  await expect(page.locator("#wizFavs")).toHaveText("None yet");

  // What's this panel for, with no team picked: Every game is marked, and the
  // three that need a team say so and go back to Where's home.
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("What's this panel for?");
  await expect(page.locator('.wizcard[aria-checked="true"] b')).toHaveText("Every game");
  await expect(page.locator(".wizcard .wizneed")).toHaveText(["Pick a team first", "Pick a team first", "Pick a team first"]);
  await page.getByRole("radio", { name: /^My teams/ }).click();
  await expect(wizTitle(page)).toHaveText("Where's home?");

  // Search for another team opens the team chooser over setup.
  await page.locator("#wizSearch").click();
  await page.locator("#q").fill("cowboys");
  await page.locator('#tiles [data-key="nfl:6"]').click();
  await expectSet(request, { favs: "nfl:6" });
  await page.locator("#close").click();
  await expect(page.locator("#wizFavs")).toHaveText("Dallas Cowboys");
  // Next with the same town sends nothing more.
  await page.locator("#wizNext").click();
  await expect(page.locator('.wizcard[aria-checked="true"] b')).toHaveText("My teams");
  await expect(page.locator(".wizcard .wizneed")).toHaveCount(0);
  await expect(page.locator(".wizcard small")).toHaveText([
    "Your teams' games, and their next game in between.",
    "Every live game in your sports, all day. Your teams take over when they play.",
    "Dark until one of your teams plays. On before kickoff, off after the final.",
    "A clock most of the time. Your teams' games take the panel while they're on.",
  ]);

  // Each setup sends exactly its keys; a second one first puts back what the
  // first set and it doesn't.
  await page.getByRole("radio", { name: /^Clock and scores/ }).click();
  await expectSet(request, { mode: "4", cards: "clock:1,next:0" });
  let st = await deviceState(request);
  expect(st.cards.filter((c) => c.id === "clock" || c.id === "next").map((c) => c.id + ":" + c.on)).toEqual(["next:false", "clock:true"]);
  await page.getByRole("radio", { name: /^Game days only/ }).click();
  await expectSet(request, { cards: "clock:1,next:1", mode: "4", wake: "1", after: "off" });
  await page.getByRole("radio", { name: /^Every game/ }).click();
  await expectSet(request, { wake: "0", after: "scoreboard", mode: "5", favtake: "1" });
  await page.getByRole("radio", { name: /^My teams/ }).click();
  await expectSet(request, { favtake: "0", mode: "4", wake: "0", after: "scoreboard" });
  st = await deviceState(request);
  expect([st.mode, st.wake, st.after, st.favtake]).toEqual([4, false, "scoreboard", false]);
  expect(st.setup).toBe(true);

  // The Brightness slider moves the real panel.
  await expect(page.locator("#wizBright")).toHaveValue("128");
  await slide(page.locator("#wizBright"), 255);
  await expect.poll(async () => (await lightPosts(request)).map((p) => p.q.brightness)).toEqual(["255"]);

  // The payoff: what the panel does now, and the favorites' next games.
  const before = (await sets(request)).length;
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("You're all set");
  // Only the panel's payoff: Next on a setup already picked sends nothing again.
  await expect.poll(async () => (await walks(request)).slice(-1)).toEqual(["2"]);
  expect((await sets(request)).slice(before)).toEqual([]);
  await expect(page.locator("#wizSays")).toHaveText("The Dallas Cowboys' games, and their next game in between.");
  await expect(page.locator("#wizWeek .n")).toHaveText(["Dallas Cowboys vs PHI"]);
  // 1792531500 is Tue Oct 20 2026, 4:25 PM in the tests' US Central.
  await expect(page.locator("#wizWeek .w")).toHaveText(["Tue, Oct 20 4:25 PM · FOX"]);
  await expect(page.locator("#wizMore")).toHaveText(/Want to make it yours\?\s*2 more minutes/);
  await expect(page.locator("#wizSkip")).toBeHidden();
  await page.locator("#wizNext").click();
  await expect(page.locator("#wiz")).toBeHidden();
});

test("Make it yours: what you watch, brightness and the night, between games, big moments", async ({ page, request }) => {
  await reset(request, NEW_PANEL);
  await page.goto("/");
  await page.getByRole("button", { name: /^Make it yours/ }).click();
  await expect(wizTitle(page)).toHaveText("Where is this scoreboard?");
  await expect(page.locator("#wizStep")).toHaveText("Make it yours · 1 of 7");
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("What you watch");
  await expect(page.locator("#wizStep")).toHaveText("Make it yours · 2 of 7");
  await page.getByRole("radio", { name: "College" }).click();
  const colleges = (await gameLeagues(request)).filter((l) => l.college);
  const college = colleges.map((l) => l.key);
  expect(college).toEqual(expect.arrayContaining(["ncaa", "mcbb", "wcbb", "wcvb", "mchk"]));
  await expectSet(request, { live: college.join(",") });
  await page.locator(".wizlg .xbtn", { hasText: "Volleyball" }).click();
  await page.locator('.wizlg .chip[data-lg="wcvb"]').click();
  await expectSet(request, { live: college.filter((k) => k !== "wcvb").join(",") });
  await expect(page.locator('.wizlg .chip[data-lg="wcvb"]')).toHaveAttribute("aria-pressed", "false");

  // Where's home, skipped: nothing sent.
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("Where's home?");
  const before = (await sets(request)).length;
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("Brightness");
  expect((await sets(request)).length).toBe(before);

  // Brightness, and the night schedule: No to start, the panel's own hours.
  await expect(page.getByRole("radio", { name: "No" })).toHaveAttribute("aria-checked", "true");
  await expect(page.locator("#wizNightSet")).toBeHidden();
  // Nothing about a late game or a dark panel while the schedule is off
  await expect(page.locator("#wizNightLate")).toBeHidden();
  await page.getByRole("radio", { name: "Yes" }).click();
  await expectSet(request, { night: "1" });
  await expect(page.locator("#wizNightSet")).toBeVisible();
  await expect(page.locator("#wizNightStart")).toHaveValue("23:00");
  await expect(page.locator("#wizNightEnd")).toHaveValue("07:00");
  await page.locator("#wizNightStart").fill("22:00");
  await expectSet(request, { nightstart: "22:00" });
  await slide(page.locator("#wizNightLevel"), 40);
  await expectSet(request, { nightlevel: "40" });
  await expect(page.locator("#wizNightLate")).toHaveText("A game, race, round or bout of yours that runs late stays at full brightness until it ends.");
  await expect(page.locator("#wizNightLate")).toBeVisible();
  await page.getByRole("radio", { name: "Go dark" }).click();
  await expectSet(request, { nightscreen: "0" });
  await expect(page.locator("#wizNightLevelRow")).toBeHidden();
  await expect(page.locator("#wizNightLate")).toHaveText("The panel stays dark for those hours, during a game of yours too.");

  // Between games: the panel shows live games with no team picked.
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("Between games");
  await expect(page.locator(".wizcard b")).toHaveText(["Other live games", "A countdown to the next game", "A clock", "The weather", "Planes overhead", "A light show", "Nothing, dark until a game"]);
  await expect(page.locator('.wizcard[aria-checked="true"] b')).toHaveText("Other live games");
  // Next sends the one marked.
  await page.locator("#wizNext").click();
  await expectSet(request, { mode: "5", favtake: "1" });

  await expect(wizTitle(page)).toHaveText("Big moments");
  await expect(page.getByRole("radio", { name: "Fireworks and confetti" })).toHaveAttribute("aria-checked", "true");
  await page.getByRole("radio", { name: "Nothing" }).click();
  await expectSet(request, { celebrate: "0" });
  await page.getByRole("radio", { name: "Take turns" }).click();
  await expectSet(request, { collide: "1" });

  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("You're all set");
  const said = colleges.filter((l) => l.key !== "wcvb").map((l) => l.name[0].toLowerCase() + l.name.slice(1));
  expect(said).toEqual(expect.arrayContaining(["college football", "men's college basketball", "women's college basketball", "men's college hockey"]));
  await expect(page.locator("#wizSays")).toHaveText(
    `Showing live ${said.slice(0, -1).join(", ")} and ${said.at(-1)} games. Dark from 10 PM to 7 AM.`);
  await expect(page.locator("#wizWeekBox")).toBeHidden();
  await expect(page.locator("#wizMore")).toHaveCount(0);
  const st = await deviceState(request);
  expect([st.mode, st.night, st.nightstart, st.nightscreen, st.nightlevel, st.celebrate, st.collide, st.setup])
    .toEqual([5, true, "22:00", false, 40, 0, 1, true]);
});

// Make it yours on a panel with a team and a town, at Between games.
const TEAM_PANEL = { ...NEW_PANEL, mode: 4, favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}], next: COWBOYS_NEXT };
const betweenGames = async (page, request, state = TEAM_PANEL, town = "Coppell", cards = "") => {
  await reset(request, state);
  if (town) await request.post("/gameday/set?town=" + town);
  if (cards) await request.post("/gameday/set?cards=" + cards);
  await page.goto("/");
  await page.getByRole("button", { name: /^Make it yours/ }).click();
  for (let i = 0; i < 4; i++) await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("Between games");
};
const picked = (page) => page.locator('.wizpick[aria-checked="true"] b');
const pick = (page, name) => page.getByRole("checkbox", { name }).click();

test("Between games: several ticked take turns as the panel's list, and dark clears them", async ({ page, request }) => {
  await betweenGames(page, request);
  await expect(picked(page)).toHaveText(["A countdown to the next game"]);
  await expect(page.locator("#wizEach")).toBeHidden();
  await pick(page, "The weather");
  await expectSet(request, { rots: "My rotation=scoreboard|60,weather|60", rot: "1" });
  await expect(page.locator("#wizTurns")).toHaveText("The panel takes turns between the 2 you picked. A game of your teams still takes over.");
  await pick(page, "Planes overhead");
  await expectSet(request, { rots: "My rotation=scoreboard|60,weather|60,flights|60", rot: "1" });
  await page.locator("#wizEach").selectOption({ label: "30 sec" });
  await expectSet(request, { rots: "My rotation=scoreboard|30,weather|30,flights|30", rot: "1" });
  expect((await deviceState(request)).rot).toBe(true);
  // Other live games and the countdown are both the Scoreboard.
  await pick(page, "Other live games");
  await expectSet(request, { rots: "My rotation=scoreboard|30,weather|30,flights|30", rot: "1", mode: "5", favtake: "1" });
  await expect(picked(page)).toHaveText(["Other live games", "The weather", "Planes overhead"]);
  await pick(page, "Nothing, dark until a game");
  await expectSet(request, { rot: "0", mode: "4", wake: "1", after: "off" });
  await expect(picked(page)).toHaveText(["Nothing, dark until a game"]);
  await expect(page.locator("#wizEach")).toBeHidden();
  await expect.poll(async () => (await deviceState(request)).rot).toBe(false);
  await pick(page, "A clock");
  await expectSet(request, { rots: "My rotation=clock|30", rot: "1", wake: "0", after: "scoreboard" });
  await expect(picked(page)).toHaveText(["A clock"]);
  const st = await deviceState(request);
  expect([st.rot, st.wake]).toEqual([true, false]);
});

test("Between games: a card that needs a town or a team says so, and the last tick stays", async ({ page, request }) => {
  await betweenGames(page, request, NEW_PANEL, "");
  await expect(picked(page)).toHaveText(["Other live games"]);
  await expect(page.locator(".wizpick .wizneed")).toHaveText(["Pick a team first", "Set your town first", "Set your town first", "Pick a team first"]);
  const before = (await sets(request)).length;
  await pick(page, "Other live games");
  await expect(page.locator("#toast")).toHaveText("Pick another first, or Nothing, dark until a game.");
  await expect(picked(page)).toHaveText(["Other live games"]);
  await pick(page, /^The weather/);
  await expect(wizTitle(page)).toHaveText("Where's home?");
  expect((await sets(request)).length).toBe(before);
});

test("Between games: ticks the panel never got go again with Next", async ({ page, request }) => {
  await betweenGames(page, request);
  await reset(request, TEAM_PANEL, ["set"]);
  await pick(page, "A clock");
  await expect(page.locator("#toast")).toHaveText(FAILED);
  await expect(picked(page)).toHaveText(["A countdown to the next game", "A clock"]);
  await reset(request, TEAM_PANEL);
  await page.locator("#wizNext").click();
  await expectSet(request, { rots: "My rotation=scoreboard|60,clock|60", rot: "1" });
  await expect.poll(async () => (await deviceState(request)).rot).toBe(true);
});

test("Between games on a panel set to Clock and scores: A clock is ticked and Next changes nothing", async ({ page, request }) => {
  await betweenGames(page, request, TEAM_PANEL, "Coppell", "clock:1,next:0");
  await expect(picked(page)).toHaveText(["A clock"]);
  const before = (await sets(request)).length;
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("Big moments");
  expect((await sets(request)).length).toBe(before);
  await page.locator("#wizBack").click();
  await pick(page, "A countdown to the next game");
  await expectSet(request, { rots: "My rotation=scoreboard|60,clock|60", rot: "1", mode: "4", cards: "next:1" });
});

test("Between games keeps what a playing list has that it doesn't offer, and the last screen names the list", async ({ page, request }) => {
  await betweenGames(page, request, { ...TEAM_PANEL, rots: "My rotation=scoreboard|60,smartboard|20,weather|60", rot: true });
  await expect(picked(page)).toHaveText(["A countdown to the next game", "The weather"]);
  await expect(page.locator("#wizTurns")).toHaveText("The panel takes turns between the 2 you picked and 1 more in your list. A game of your teams still takes over.");
  await pick(page, "A clock");
  await expectSet(request, { rots: "My rotation=scoreboard|60,smartboard|20,weather|60,clock|60", rot: "1" });
  await pick(page, "The weather");
  await expectSet(request, { rots: "My rotation=scoreboard|60,smartboard|20,clock|60", rot: "1" });
  await page.locator("#wizNext").click();
  await page.locator("#wizNext").click();
  await expect(page.locator("#wizSays")).toContainText("Taking turns between the Scoreboard, the Smart board and the Clock.");
});

test("Between games: with Games take over off the turns line doesn't promise the game, and a full list says so", async ({ page, request }) => {
  const full = Array.from({ length: 15 }, (_, i) => "lib:" + (i + 1) + "|20").join(",");
  await betweenGames(page, request, { ...TEAM_PANEL, takeover: false, rots: "My rotation=scoreboard|60," + full, rot: true });
  await expect(page.locator("#wizTurns")).toHaveText("The panel takes turns between the 1 you picked and 15 more in your list.");
  const before = (await sets(request)).length;
  await pick(page, "A clock");
  await expect(page.locator("#toast")).toHaveText("Your list is full. Take one out first.");
  await expect(picked(page)).toHaveText(["A countdown to the next game"]);
  expect((await sets(request)).length).toBe(before);
});

test("Between games: a tick undoes an After the final that would override it", async ({ page, request }) => {
  await betweenGames(page, request, { ...TEAM_PANEL, after: "off" });
  await pick(page, "The weather");
  await expectSet(request, { rots: "My rotation=scoreboard|60,weather|60", rot: "1", after: "scoreboard" });
  await betweenGames(page, request, { ...TEAM_PANEL, after: "weather", rots: "My rotation=scoreboard|60,clock|60,scoreboard|20", rot: true });
  await pick(page, "A clock");
  await expectSet(request, { rots: "My rotation=scoreboard|60,scoreboard|20", rot: "1", after: "scoreboard" });
});

test("Between games: dark then another tick keeps the list, and a tick with no town comes off", async ({ page, request }) => {
  await betweenGames(page, request, { ...TEAM_PANEL, rots: "My rotation=scoreboard|60,smartboard|20,weather|60", rot: true }, "");
  await expect(picked(page)).toHaveText(["A countdown to the next game", "The weather"]);
  await pick(page, /^The weather/);
  await expectSet(request, { rots: "My rotation=scoreboard|60,smartboard|20", rot: "1" });
  await pick(page, "Nothing, dark until a game");
  await expectSet(request, { rot: "0", mode: "4", wake: "1", after: "off" });
  await expect.poll(async () => (await deviceState(request)).rot).toBe(false);
  await pick(page, "A clock");
  await expectSet(request, { rots: "My rotation=smartboard|20,clock|60", rot: "1", wake: "0", after: "scoreboard" });
});

test("Between games on a panel set to Clock and scores: Other live games brings the countdown card back", async ({ page, request }) => {
  await betweenGames(page, request, TEAM_PANEL, "Coppell", "clock:1,next:0");
  await pick(page, "Other live games");
  await expectSet(request, { rots: "My rotation=scoreboard|60,clock|60", rot: "1", mode: "5", favtake: "1", cards: "next:1" });
});

test("Between games on firmware from before the list keeps its four choices", async ({ page, request }) => {
  await betweenGames(page, request, { ...TEAM_PANEL, ...NO_LIST });
  await expect(page.locator(".wizcard b")).toHaveText(["Other live games", "A countdown to the next game", "A clock", "Nothing, dark until a game"]);
  await page.getByRole("radio", { name: "A clock" }).click();
  await expectSet(request, { mode: "4", cards: "clock:1,next:0" });
});

test("Quick start's payoff offers Make it yours, which skips Where's home", async ({ page, request }) => {
  await reset(request, { ...NEW_PANEL, favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}], next: COWBOYS_NEXT });
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await page.locator("#wizSkip").click();
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("What's this panel for?");
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("You're all set");
  // Skip sent nothing; the panel plays its payoff.
  await expect.poll(async () => (await walks(request)).slice(-1)).toEqual(["2"]);
  expect(await sets(request)).toEqual([]);
  await page.locator("#wizMore").click();
  const titles = [];
  for (let i = 0; i < 4; i++) {
    titles.push(await wizTitle(page).textContent());
    await page.locator("#wizSkip").click();
  }
  expect(titles).toEqual(["What you watch", "Brightness", "Between games", "Big moments"]);
  await expect(wizTitle(page)).toHaveText("You're all set");
  await expect(page.locator("#wizStep")).toHaveText("Make it yours · 5 of 5");
  // Coming from Quick start, Between games has the setup picked there marked.
  await page.locator("#wizBack").click();
  await page.locator("#wizBack").click();
  await expect(wizTitle(page)).toHaveText("Between games");
  await expect(page.locator('.wizcard[aria-checked="true"] b')).toHaveText("A countdown to the next game");
  // Each path's payoff played once; nothing else was sent.
  expect(await sets(request)).toEqual([]);
  expect((await walks(request)).filter((w) => w === "2")).toEqual(["2", "2"]);
});

test("setup puts the panel's setup screen up while it is open and gives the panel back at the end", async ({ page, request }) => {
  await reset(request, { ...NEW_PANEL, favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}], next: COWBOYS_NEXT });
  await page.goto("/");
  // Setup opening by itself puts it up, from the Welcome screen.
  await expect(page.getByRole("button", { name: /^Quick start/ })).toBeVisible();
  await expect.poll(() => walks(request)).toEqual(["1"]);
  expect((await deviceState(request)).walk).toBe(true);
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await expect.poll(() => walks(request)).toEqual(["1", "1"]);
  // Each screen keeps it up, the posts going in tap order with the settings.
  await page.locator("#wizSkip").click();
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("What's this panel for?");
  await expect.poll(() => walks(request)).toEqual(["1", "1", "1", "1"]);
  // The slider posts while it moves, not only on release, the latest level once.
  const r = page.locator("#wizBright");
  await r.evaluate((r) => { r.value = 60; r.dispatchEvent(new Event("input")); });
  await expect.poll(async () => (await lightPosts(request)).map((p) => p.q.brightness)).toEqual(["60"]);
  await r.evaluate((r) => { r.value = 90; r.dispatchEvent(new Event("input")); });
  await r.evaluate((r) => r.dispatchEvent(new Event("change")));
  await expect.poll(async () => (await lightPosts(request)).map((p) => p.q.brightness)).toEqual(["60", "90"]);
  // You're all set plays the panel's own payoff (walk=2), which gives the
  // panel back by itself: no celebnow, and Done sends nothing more.
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("You're all set");
  await expect.poll(() => walks(request)).toEqual(["1", "1", "1", "1", "2"]);
  const log = (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/set").map((p) => p.q);
  expect(log.slice(-1)).toEqual([{ walk: "2" }]);
  expect(log.filter((q) => "celebnow" in q)).toEqual([]);
  // Make it yours puts it back up; closing setup takes it down.
  await page.locator("#wizMore").click();
  await expect.poll(() => walks(request)).toEqual(["1", "1", "1", "1", "2", "1"]);
  await page.locator("#wizClose").click();
  await expect.poll(() => walks(request)).toEqual(["1", "1", "1", "1", "2", "1", "0"]);
  expect((await deviceState(request)).walk).toBe(false);
});

test("Where's home: Find on an empty box puts the cursor in it and says what to type, and Next still moves on", async ({ page, request }) => {
  await reset(request, NEW_PANEL);
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("Where's home?");
  const ask = "Type your city and state, or a ZIP code, then tap Find.";
  const before = (await sets(request)).filter((q) => "town" in q).length;
  await expect(page.locator("#wizPlace")).toHaveText("");
  await page.locator("#wizFind").click();
  await expect(page.locator("#wizPlace")).toHaveText(ask);
  await expect(page.locator("#wizTown")).toBeFocused();
  // Spaces alone are an empty box, and Enter asks the same as Find.
  await page.locator("#wizTitle").focus();
  await page.locator("#wizTown").fill("   ");
  await expect(page.locator("#wizPlace")).toHaveText("");
  await page.locator("#wizTown").press("Enter");
  await expect(page.locator("#wizPlace")).toHaveText(ask);
  await expect(wizTitle(page)).toHaveText("Where's home?");
  // Typing takes the line away, and a town found replaces it.
  await page.locator("#wizTown").fill("C");
  await expect(page.locator("#wizPlace")).toHaveText("");
  expect((await sets(request)).filter((q) => "town" in q).length).toBe(before);
  await page.locator("#wizTown").fill("Coppell");
  await page.locator("#wizFind").click();
  await expect(page.locator("#wizPlace")).toHaveText("Found Coppell, Texas.");
  // Sends go out in order, so Coppell's is the only town sent.
  expect((await sets(request)).filter((q) => "town" in q).length).toBe(before + 1);
  // Next with an empty box moves on quietly: nothing asked, nothing sent.
  await reset(request, NEW_PANEL);
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("Where's home?");
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("What's this panel for?");
  expect((await sets(request)).filter((q) => "town" in q)).toEqual([]);
  // A town sent after it is the first one the panel got.
  await page.locator("#wizBack").click();
  await page.locator("#wizTown").fill("Coppell");
  await page.locator("#wizFind").click();
  await expect(page.locator("#wizPlace")).toHaveText("Found Coppell, Texas.");
  expect((await sets(request)).filter((q) => "town" in q).map((q) => q.town)).toEqual(["Coppell"]);
});

test("Where's home: Find again on a town the panel couldn't find makes it look again", async ({ page, request }) => {
  await reset(request, NEW_PANEL);
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("Where's home?");
  const towns = async () => (await sets(request)).filter((q) => "town" in q).length;
  // The mock's "nowhere, twice" is found on its second lookup.
  await page.locator("#wizTown").fill("nowhere, twice");
  await page.locator("#wizFind").click();
  await expect(page.locator("#wizPlace")).toHaveText("Couldn't find nowhere, twice. Try the city and state, or a ZIP code.");
  expect(await towns()).toBe(1);
  // Next with the same town doesn't ask again: it moves on.
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("What's this panel for?");
  expect(await towns()).toBe(1);
  await page.locator("#wizBack").click();
  await expect(page.locator("#wizTown")).toHaveValue("nowhere, twice");
  // Find sends the same town, the panel looks again, and the Weather switch stays off.
  await page.locator("#wizFind").click();
  await expect(page.locator("#wizPlace")).toHaveText("Found nowhere, twice, Texas.");
  expect(await towns()).toBe(2);
  expect((await deviceState(request)).wxon).toBe(false);
  // A town already found is left alone.
  await page.locator("#wizFind").click();
  await page.locator("#wizTown").press("Enter");
  await expect(page.locator("#wizPlace")).toHaveText("Found nowhere, twice, Texas.");
  expect(await towns()).toBe(2);
  // Sends go out in order: a new town is the third, so neither press sent one.
  await page.locator("#wizTown").fill("Coppell");
  await page.locator("#wizFind").click();
  await expect(page.locator("#wizPlace")).toHaveText("Found Coppell, Texas.");
  expect(await towns()).toBe(3);
});

test("setup carries on when the panel's firmware refuses the setup screen", async ({ page, request }) => {
  await reset(request, NEW_PANEL);
  await page.route("**/gameday/set?walk=*", (route) => route.fulfill({ status: 400, body: '{"error":"walk"}' }));
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await expect(wizTitle(page)).toHaveText("Where is this scoreboard?");
  await page.getByRole("radio", { name: "Office" }).click();
  await expectSet(request, { nick: "Office" });
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("Where's home?");
});

test("setup asks where the panel is: a tap names it, a typed name goes with Next, cut to the panel's 32 bytes", async ({ page, request }) => {
  await reset(request, NEW_PANEL);
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await expect(wizTitle(page)).toHaveText("Where is this scoreboard?");
  await expect(page.locator("#wizBody .wizseg button")).toHaveText(["Living room", "Office", "Game room", "Garage", "Bar"]);
  await expect(page.locator("#wizNick")).toHaveValue("");
  // One tap names the panel, and the page's header shows it.
  await page.getByRole("radio", { name: "Game room" }).click();
  await expectSet(request, { nick: "Game room" });
  await expect(page.locator("#wizNick")).toHaveValue("Game room");
  await expect(page.locator("#devname")).toHaveText("Game room");
  // Typing another unmarks the pick; Next sends it, trimmed.
  await page.locator("#wizNick").fill("  Basement bar ");
  await expect(page.locator('#wizBody .wizseg button[aria-checked="true"]')).toHaveCount(0);
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("Where's home?");
  await expectSet(request, { nick: "Basement bar" });
  expect((await deviceState(request)).nick).toBe("Basement bar");
  // Back shows the name filled in; Next with it unchanged sends nothing.
  await page.locator("#wizBack").click();
  await expect(page.locator("#wizNick")).toHaveValue("Basement bar");
  const before = (await sets(request)).length;
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("Where's home?");
  expect((await sets(request)).length).toBe(before);
  // The box keeps to the panel's limit in bytes: 16 two-byte letters fill it.
  await page.locator("#wizBack").click();
  await page.locator("#wizNick").fill("é".repeat(20));
  await expect(page.locator("#wizNick")).toHaveValue("é".repeat(16));
  await page.locator("#wizNick").press("Enter");
  await expect(wizTitle(page)).toHaveText("Where's home?");
  await expectSet(request, { nick: "é".repeat(16) });
  expect((await deviceState(request)).nick).toBe("é".repeat(16));
});

test("setup stays on the name screen for a name of emoji alone", async ({ page, request }) => {
  await reset(request, { ...NEW_PANEL, nick: "Office" });
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await page.locator("#wizNick").fill("🏈");
  await page.locator("#wizNext").click();
  await expect(page.locator("#toast")).toHaveText(NO_EMOJI);
  await expect(wizTitle(page)).toHaveText("Where is this scoreboard?");
  expect((await deviceState(request)).nick).toBe("Office");
  await page.locator("#wizNick").fill("Den 🏈");
  await page.locator("#wizNext").click();
  await expect(wizTitle(page)).toHaveText("Where's home?");
  await expectSet(request, { nick: "Den" });
});

test("setup run again shows the panel's name filled in and Skip keeps it", async ({ page, request }) => {
  await reset(request, { nick: "Office" });
  await page.goto("/");
  await settingsIn(page);
  await tab(page, "device");
  await page.locator("#row-device-setup").click();
  await page.getByRole("button", { name: /^Make it yours/ }).click();
  await expect(wizTitle(page)).toHaveText("Where is this scoreboard?");
  await expect(page.locator("#wizNick")).toHaveValue("Office");
  await expect(page.getByRole("radio", { name: "Office" })).toHaveAttribute("aria-checked", "true");
  await page.locator("#wizNick").fill("");
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("What you watch");
  expect(await sets(request)).toEqual([]);
  expect((await deviceState(request)).nick).toBe("Office");
});

test("Back from Make it yours after Quick start goes to Quick start's payoff", async ({ page, request }) => {
  await reset(request, { ...NEW_PANEL, favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}], next: COWBOYS_NEXT });
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  for (let i = 0; i < 3; i++) await page.locator("#wizSkip").click();
  await page.locator("#wizMore").click();
  await expect(wizTitle(page)).toHaveText("What you watch");
  await page.locator("#wizBack").click();
  await expect(wizTitle(page)).toHaveText("You're all set");
  await expect(page.locator("#wizStep")).toHaveText("Quick start · 4 of 4");
});

test("the Settings nickname box keeps to the panel's 32 bytes too", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/name");
  await page.locator("#nick").fill("ü".repeat(17) + "x");
  await expect(page.locator("#nick")).toHaveValue("ü".repeat(16));
  await page.locator("#nick").press("Enter");
  await expectSet(request, { nick: "ü".repeat(16) });
});

test("a name box that refused an emoji, renamed elsewhere while it was typed in, follows the next rename too", async ({ page, request }) => {
  await reset(request, { nick: "Garage", cdname: "Christmas" });
  await page.clock.install();
  await page.goto("/");
  for (const [on, id, key, was] of [["device/name", "#nick", "nick", "Garage"], ["display/countdown", "#cdname", "cdname", "Christmas"]]) {
    await open(page, on);
    const box = page.locator(id);
    await expect(box).toHaveValue(was);
    // Another device's rename, and the page's next read of the panel.
    const rename = async (to) => {
      await request.post(`/gameday/set?${key}=${to}`);
      const read = page.waitForResponse(async (r) => r.url().includes("/gameday/state") && (await r.json())[key] === to);
      await page.clock.fastForward(15000);
      await read;
    };
    await box.focus();
    await box.fill("🏈");
    await rename("Den");
    await expect(box).toHaveValue("🏈");
    await box.blur();
    await expect(page.locator("#toast")).toHaveText(NO_EMOJI);
    await expect(box).toHaveValue("Den");
    await rename("Attic");
    await expect(box).toHaveValue("Attic");
  }
});

test("a letter typed in the middle of a full name is refused, and the cursor stays there", async ({ page, request }) => {
  await reset(request, { nick: "The big bar beside the back door" });
  await page.goto("/");
  await tab(page, "device");
  await open(page, "device/name");
  const nick = page.locator("#nick");
  await expect(nick).toHaveValue("The big bar beside the back door");
  await nick.evaluate((b) => { b.focus(); b.setSelectionRange(3, 3); });
  await page.keyboard.type("x");
  await expect(nick).toHaveValue("The big bar beside the back door");
  expect(await nick.evaluate((b) => b.selectionStart)).toBe(3);
});

for (const [month, day] of [["December", "2026-12-04T12:00:00-06:00"], ["April", "2026-04-10T12:00:00-05:00"]]) test("Add all with more home teams than the panel holds keeps the Sun and says the list is full, in " + month, async ({ page, request }) => {
  // The WNBA isn't playing, so the teams in season go ahead of the Sun: ten in December, 15 in April, the most of any month.
  await page.clock.setFixedTime(new Date(day));
  await reset(request, { ...NEW_PANEL, town: "Hartford", wx: { place: "Hartford, Connecticut", lat: 41.77, lon: -72.67, lookup: 200, read: 200,
    read_s: 60, unit: "F", temp: 31, hi: 36, lo: 25, code: 3, cond: "Cloudy", night: false, src: "nws", nws: 200, days: [] } });
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await page.locator("#wizSkip").click();
  await expect(page.locator(".wizpro .sub")).toHaveText("Home teams, Connecticut");
  await expect(page.locator(".wizpro .wizlogo").first()).toHaveAttribute("data-key", "wnba:18");
  await page.locator("#wizAddAll").click();
  await expect(page.locator("#toast")).toHaveText("That's the most favorites the panel holds");
  const sent = (await sets(request)).filter((q) => "favs" in q).map((q) => q.favs.split(","));
  expect(sent).toHaveLength(1);
  expect(sent[0]).toHaveLength(16);
  expect(sent[0]).toContain("wnba:18");
});

// Coppell's home teams and Texas's college football schools, from
// tests/fixtures/home_cases.json (written by hand, the cases the apps run too).
const homeCases = JSON.parse(fs.readFileSync(require("path").join(__dirname, "..", "fixtures", "home_cases.json"), "utf8"));
const COPPELL = homeCases.metros.find((c) => c.city === "Coppell, TX");
const TEXAS = homeCases.states.find((c) => c.state === "Texas");

test("Where's home offers the city's pro teams in one tap, in-season leagues first, and the state's colleges", async ({ page, request }) => {
  // December: the NFL, NBA and NHL are playing; MLB, MLS and the WNBA aren't.
  await page.clock.setFixedTime(new Date("2026-12-04T12:00:00-06:00"));
  await reset(request, NEW_PANEL);
  await page.goto("/");
  await page.getByRole("button", { name: /^Quick start/ }).click();
  await page.locator("#wizSkip").click();
  await page.locator("#wizTown").fill("Coppell");
  await page.locator("#wizFind").click();
  // The mock's geocoder puts any town at Coppell's point, in Texas.
  await expect(page.locator(".wizpro .sub")).toHaveText("Home teams, " + COPPELL.metro);
  const pro = await page.locator(".wizpro .wizlogo").evaluateAll((bs) => bs.map((b) => b.dataset.key));
  // A build with a league home_cases.json doesn't name offers its teams too: unticked here, one at a time.
  const more = pro.filter((k) => !COPPELL.teams.some((c) => c.split(":")[0] === k.split(":")[0]));
  expect(pro.filter((k) => !more.includes(k)).sort()).toEqual(COPPELL.teams.slice().sort());
  await expect(page.locator('.wizpro .wizlogo[aria-pressed="true"]')).toHaveCount(6 + more.length);
  await expect(page.locator("#wizAddAll")).toHaveText("Add all " + (6 + more.length));
  for (const [i, k] of more.entries()) {
    await page.locator(`.wizpro .wizlogo[data-key="${k}"]`).click();
    await expect(page.locator("#wizAddAll")).toHaveText("Add all " + (5 + more.length - i));
  }
  // The panel's Where's home says the same number as the button.
  await expectSet(request, { hometeams: "6" });
  // Untick one first.
  await page.locator('.wizpro .wizlogo[data-key="wnba:3"]').click();
  await expect(page.locator("#wizAddAll")).toHaveText("Add all 5");
  await expectSet(request, { hometeams: "5" });
  await page.locator("#wizAddAll").click();
  await expectSet(request, { favs: "nfl:6,nba:6,nhl:9,mlb:13,mls:185" });
  // The one left unticked stays out.
  await expect(page.locator("#wizAddAll")).toHaveText("Add all");
  await expect(page.locator("#wizAddAll")).toBeDisabled();
  await expect(page.locator('.wizpro .wizlogo[data-key="nfl:6"]')).toBeDisabled();
  // Added, the button offers none: the panel keeps its count (it shows the team row now).
  expect((await sets(request)).filter((q) => "hometeams" in q).map((q) => q.hometeams).slice(-2)).toEqual(["6", "5"]);

  // Texas's colleges: the football schools, then More for the rest.
  const col = page.locator(".wizcol .wizlogo");
  await expect(page.locator(".wizcol .sub")).toHaveText("College teams in Texas");
  await expect(page.locator(".wizcol .wizlogo:visible")).toHaveCount(TEXAS.football.length);
  expect((await page.locator(".wizcol .wizlogo:visible").evaluateAll((bs) => bs.map((b) => Number(b.dataset.key.split(":")[1])))).sort((a, b) => a - b))
    .toEqual(TEXAS.football.slice().sort((a, b) => a - b));
  await page.locator("#wizMoreCol").click();
  expect(await col.count()).toBeGreaterThan(TEXAS.football.length);
  await page.locator('.wizcol .wizlogo[data-key="ncaa:251"]').click();
  await expectSet(request, { favs: "nfl:6,nba:6,nhl:9,mlb:13,mls:185,ncaa:251" });
  await expect(page.locator('.wizcol .wizlogo[data-key="ncaa:251"]')).toHaveAttribute("aria-pressed", "true");

  // A starter playlist per league picked: that league's live games, its teams taking over.
  await page.locator('#wizHome .chip[data-lg="nfl"]').click();
  await expectSet(request, { lists: "NFL=nfl:6,@lg:nfl,@was:" });
  await expect(page.locator('#wizHome .chip[data-lg="nfl"]')).toHaveAttribute("aria-pressed", "true");
});

// A golf tour has no games, so the panel keeps none in a playlist (list_league_token).
test("Where's home starts no golf playlist for a golfer among the favorites", async ({ page, request }) => {
  const golfer = { l: "pga", id: 9478, name: "Scottie Scheffler" };
  const cowboys = { l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" };
  for (const [favs, chips] of [[[golfer, cowboys], ["NFL"]], [[golfer], []]]) {
    await reset(request, { ...NEW_PANEL, favs: [...favs, {}, {}] });
    await page.goto("/");
    await page.reload();
    await page.getByRole("button", { name: /^Quick start/ }).click();
    await page.locator("#wizSkip").click();
    await page.locator("#wizTown").fill("Coppell");
    await page.locator("#wizFind").click();
    await expect(page.locator(".wizpro .sub")).toHaveText("Home teams, " + COPPELL.metro);
    await expect(page.locator("#wizHome .chip[data-lg]")).toHaveText(chips);
    await expect(page.locator("#wizHome").getByText("Start a playlist")).toHaveCount(chips.length ? 1 : 0);
  }
});

test("Where's home follows What you watch: no college row for pro, college first for college", async ({ page, request }) => {
  await reset(request, NEW_PANEL);
  await page.goto("/");
  await page.getByRole("button", { name: /^Make it yours/ }).click();
  await page.locator("#wizSkip").click();
  await page.getByRole("radio", { name: "College" }).click();
  await page.locator("#wizNext").click();
  await page.locator("#wizTown").fill("Coppell");
  await page.locator("#wizFind").click();
  await expect(page.locator("#wizHome > div").first()).toHaveClass("wizcol");
  // The pro teams' leagues were left out of what they watch: none ticked.
  await expect(page.locator('.wizpro .wizlogo[aria-pressed="true"]')).toHaveCount(0);
  await expect(page.locator("#wizAddAll")).toBeDisabled();
  // Add all offers none, and the town has home teams: no count for the panel, not "No home teams".
  expect((await sets(request)).filter((q) => "hometeams" in q)).toEqual([]);
  // A college tap adds the school's team in a league they kept.
  await page.locator('.wizcol .wizlogo[data-key="ncaa:251"]').click();
  await expectSet(request, { favs: "ncaa:251" });

  await page.locator("#wizBack").click();
  await page.getByRole("radio", { name: "Pro" }).click();
  await page.locator("#wizNext").click();
  await expect(page.locator(".wizpro .sub")).toHaveText("Home teams, " + COPPELL.metro);
  await expect(page.locator(".wizcol")).toHaveCount(0);
});

test("on firmware from before You're all set, the payoff plays a celebration for the first favorite, and none when Celebrations is off", async ({ page, request }) => {
  // That firmware answers walk=2 with 400: the page takes the setup screen
  // down (walk=0) and asks for the celebration, as before.
  await page.route("**/gameday/set?walk=2", (route) => route.fulfill({ status: 400, body: '{"error":"walk"}' }));
  // The celebration goes in the page's queue of posts, so a post made after
  // the payoff has the celebration's (or its absence) in the log before it.
  const toPayoff = async () => {
    await page.getByRole("button", { name: /^Quick start/ }).click();
    await page.locator("#wizSkip").click();
    await page.locator("#wizSkip").click();
    await page.locator("#wizSkip").click();
    await expect(wizTitle(page)).toHaveText("You're all set");
  };
  const thenAPost = async (kind) => {
    await page.locator("#wizMore").click();
    await page.getByRole("radio", { name: kind }).click();
    const picked = (await gameLeagues(request)).filter((l) => l.college === (kind !== "Pro"));
    // Soccer last.
    const live = [...picked.filter((l) => l.sport !== "soccer"), ...picked.filter((l) => l.sport === "soccer")];
    await expectSet(request, { live: live.map((l) => l.key).join(",") });
  };
  const celebs = async () => (await sets(request)).filter((q) => "celebnow" in q);
  await reset(request, { ...NEW_PANEL, favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}], next: COWBOYS_NEXT });
  await page.goto("/");
  await toPayoff();
  await expectSet(request, { celebnow: "nfl:6" });
  const log = (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/set").map((p) => p.q);
  expect(log.slice(-2)).toEqual([{ walk: "0" }, { celebnow: "nfl:6" }]);
  // Back and on again: once a path.
  await page.locator("#wizBack").click();
  await page.locator("#wizSkip").click();
  await expect(wizTitle(page)).toHaveText("You're all set");
  await thenAPost("Pro");
  expect(await celebs()).toEqual([{ celebnow: "nfl:6" }]);

  // No favorite: the panel's own celebration.
  await reset(request, NEW_PANEL);
  await page.reload();
  await toPayoff();
  await expectSet(request, { celebnow: "panel" });

  // Celebrations off: nothing.
  await reset(request, { ...NEW_PANEL, celebrate: 0 });
  await page.reload();
  await toPayoff();
  await thenAPost("College");
  expect(await celebs()).toEqual([]);
});

test("games take over: its switch, and the page that comes back while a game has the panel", async ({ page, request }) => {
  await reset(request, { town: "Coppell", wx: { place: "Coppell, Texas", lookup: 200, read: 200, read_s: 30, unit: "F", temp: 60, code: 0 } });
  await page.goto("/");
  const row = page.locator("#takeRow");
  await open(page, "teams/play");
  await expect(row).toBeVisible();
  const sw = row.locator('.sw[data-set="takeover"]');
  await expect(sw).toHaveAttribute("aria-checked", "true");
  await sw.click();
  await expectSet(request, { takeover: "0" });
  await expect(sw).toHaveAttribute("aria-checked", "false");
  // A game of the owner's took the panel from Flights
  await reset(request, { takeback: "flights" });
  await page.goto("/");
  const back = page.locator("#takeBack");
  await tab(page, "board");
  await expect(back).toBeVisible();
  await expect(back).toContainText("Flights comes back after the final.");
  await page.locator("#takeBackNow").click();
  await expect.poll(() => entityPosts(request)).toContainEqual({ path: "/select/Select%20Page/set", q: { option: "Flights" } });
  await expect(back).toBeHidden();
  // Firmware from before it: no switch
  await reset(request, { takeover: null, takeback: null });
  await page.reload();
  await open(page, "teams/play");
  await expect(page.locator("#release")).toBeVisible();
  await expect(row).toBeHidden();
});

// The list as the page draws it: "Weather/60 Clock/30*", the one up starred.
const rotRows = (page) => page.locator(".rotrow").evaluateAll((rows) => rows.map((r) =>
  r.querySelector("b").textContent + "/" + r.querySelector("select").value + (r.classList.contains("on") ? "*" : "")).join(" "));
const rotDeck = (page, what, next) => Promise.all([
  expect(page.locator("#rotWhat")).toHaveText(what), expect(page.locator("#rotNext")).toHaveText(next)]);
const addTo = async (page, ...names) => {
  await page.getByRole("button", { name: "+ Add" }).click();
  for (const name of names) await page.getByRole("dialog").getByRole("button", { name: "Add " + name, exact: true }).click();
  await page.getByRole("dialog").getByRole("button", { name: "Done" }).click();
};

test("the list: what is up is all of it, then adding, the order, times, keeping one up, play and taking out", async ({ page, request }) => {
  await reset(request, {});
  for (const f of ["box_d2.gif", "blue.png"])
    await request.post("/gameday/picture", { data: fs.readFileSync(require("path").join(__dirname, "../fixtures/pictures", f)) });
  await page.goto("/");
  await expect.poll(() => rotRows(page)).toBe("Scoreboard/60*");
  await rotDeck(page, "Scoreboard", "The only one in your list, so it stays up");
  await expect(page.locator("#rotPlay")).toBeHidden();
  await expect(page.getByRole("button", { name: "Take out Scoreboard" })).toBeDisabled();
  await expect(pageTiles(page)).toBeHidden();
  // The first one added starts it
  await addTo(page, "Weather", "Picture 1", "Clock");
  await expect.poll(async () => (await deviceState(request)).rots).toMatch(/^My rotation=scoreboard\|60,weather\|60,pic:\d+\|20,clock\|60$/);
  await expect.poll(async () => (await deviceState(request)).rot).toBe(true);
  await expect.poll(() => rotRows(page)).toBe("Scoreboard/60* Weather/60 Picture 1/20 Clock/60");
  await rotDeck(page, "Scoreboard", /hen Weather$/);
  await expect(page.getByRole("button", { name: /^When your team plays/ })).toBeVisible();
  // The one up stays the one up when another moves over it
  await page.getByRole("button", { name: "Move up Weather" }).click();
  await expect.poll(() => rotRows(page)).toBe("Weather/60 Scoreboard/60* Picture 1/20 Clock/60");
  await page.getByLabel("How long Clock stays up").selectOption("300");
  await expect.poll(async () => (await deviceState(request)).rots).toMatch(/^My rotation=weather\|60,scoreboard\|60,pic:\d+\|20,clock\|300$/);
  // A tap on a picture keeps it up until play
  await page.getByRole("button", { name: "Keep Picture 1 up" }).click();
  await expectSet(request, { rothold: expect.stringMatching(/^3:pic:\d+$/) });
  await expect.poll(() => rotRows(page)).toBe("Weather/60 Scoreboard/60 Picture 1/20* Clock/300");
  await rotDeck(page, "Picture 1", "Stays up until you press play");
  await page.getByRole("button", { name: "Play the list" }).click();
  await expectSet(request, { rothold: "0" });
  await rotDeck(page, "Picture 1", /hen Clock$/);
  await expect.poll(async () => (await deviceState(request)).rothold).toBe(false);
  // Pause keeps the one up now
  await page.getByRole("button", { name: "Keep this one up" }).click();
  await expect.poll(async () => { const s = await deviceState(request); return [s.rothold, s.rotrow]; }).toEqual([true, 3]);
  // Taking it out goes on with the rest
  await page.getByRole("button", { name: "Take out Picture 1" }).click();
  await expect.poll(() => rotRows(page)).toBe("Weather/60 Scoreboard/60 Clock/300*");
  await expect.poll(async () => { const s = await deviceState(request); return [s.rothold, s.rotrow]; }).toEqual([false, 3]);
  await expect.poll(() => rotRows(page)).toBe("Weather/60 Scoreboard/60 Clock/300*");
  // Down to the Scoreboard alone, the panel is as it is with no list; one more starts it again
  await page.getByRole("button", { name: "Take out Weather" }).click();
  await page.getByRole("button", { name: "Take out Clock" }).click();
  await expect.poll(async () => { const s = await deviceState(request); return [s.rots, s.rot]; }).toEqual(["My rotation=scoreboard|60", false]);
  await expect.poll(() => rotRows(page)).toBe("Scoreboard/60*");
  await rotDeck(page, "Scoreboard", "The only one in your list, so it stays up");
  await expect(page.locator("#rotPlay")).toBeHidden();
  await addTo(page, "Clock");
  await expect.poll(async () => (await deviceState(request)).rot).toBe(true);
  await rotDeck(page, "Scoreboard", /hen Clock$/);
});

test("the list: a screen's own settings show while it stays up, and a page picked elsewhere stops it", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=clock|60,effects|60", town: "Coppell" });
  await page.goto("/");
  const more = (name) => page.locator("#showMore").getByRole("button", { name: new RegExp("^" + name + " settings") });
  await expect.poll(() => rotRows(page)).toBe("Clock/60* Effects/60");
  await expect(more("Effects")).toBeHidden();
  await page.getByRole("button", { name: "Keep Effects up" }).click();
  await expect(more("Effects")).toBeVisible();
  await page.getByRole("button", { name: "Play the list" }).click();
  await expect(more("Effects")).toBeHidden();
  // Home Assistant picked a page: the list is stopped, and kept
  await pickPage(page, "Weather");
  await rotDeck(page, "Weather", "Your list isn't playing. Press play to start it.");
  await expect.poll(() => rotRows(page)).toBe("Clock/60 Effects/60");
  await expect(more("Weather")).toBeVisible();
  await page.getByRole("button", { name: "Play the list" }).click();
  await expectSet(request, { rot: "1" });
  await expect.poll(() => rotRows(page)).toBe("Clock/60* Effects/60");
  // Stopped, a tap on a picture starts it there
  await pickPage(page, "Weather");
  await rotDeck(page, "Weather", "Your list isn't playing. Press play to start it.");
  await page.getByRole("button", { name: "Keep Effects up" }).click();
  await expectSet(request, { rot: "1", rothold: "2:effects" });
  await rotDeck(page, "Effects", "Stays up until you press play");
});

test("the list: with one thing in it, a tap has it up over a game and play gives the game back; one in it twice is taken out for good", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=clock|60", rotgame: true });
  await page.goto("/");
  await rotDeck(page, "Your game has the panel", "Your list goes on after the final");
  await page.getByRole("button", { name: "Keep Clock up" }).click();
  await expectSet(request, { rothold: "1:clock" });
  await rotDeck(page, "Clock", "Stays up until you press play");
  await page.getByRole("button", { name: "Play the list" }).click();
  await expectSet(request, { rothold: "0" });
  await rotDeck(page, "Your game has the panel", "Your list goes on after the final");
  // The same screen in it twice: taking out the one kept up keeps neither
  await reset(request, { rot: true, rots: "Mine=clock|60,weather|60,clock|30" });
  await page.reload();
  await page.getByRole("button", { name: "Keep Clock up" }).first().click();
  await rotDeck(page, "Clock", "Stays up until you press play");
  await page.getByRole("button", { name: "Take out Clock" }).first().click();
  await expectSet(request, { rots: "Mine=weather|60,clock|30", rothold: "0" });
  await expect.poll(async () => (await deviceState(request)).rothold).toBe(false);
});

test("the list: another phone's change stays when this one adds or moves, and a tap the panel ignored doesn't say it stays up", async ({ page, request }) => {
  const behind = await twoPhones(page);
  const other = async (q) => expect((await request.post("/gameday/set?" + q)).ok()).toBe(true);
  const rots = (v) => "rots=" + encodeURIComponent("Mine=" + v);
  const now = async () => (await deviceState(request)).rots;
  await reset(request, { rot: true, rots: "Mine=weather|60,clock|30" });
  await page.goto("/");
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Clock/30");
  // Added on the other phone, then one here: both are in
  await page.getByRole("button", { name: "+ Add" }).click();
  await behind(() => other(rots("weather|60,clock|30,flights|45")),
    () => page.getByRole("dialog").getByRole("button", { name: "Add Effects", exact: true }).click());
  await expect.poll(now).toBe("Mine=weather|60,clock|30,flights|45,effects|60");
  await page.getByRole("dialog").getByRole("button", { name: "Done" }).click();
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Clock/30 Flights/45 Effects/60");
  await settled(page);
  // Taken out there, moved here: nothing is saved, and this page says so
  await behind(() => other(rots("weather|60,flights|45,effects|60")),
    () => page.getByRole("button", { name: "Move up Effects" }).click());
  await expect(page.locator("#toast")).toHaveText("Your list just changed, so nothing was saved. Try again.");
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Flights/45 Effects/60");
  expect(await now()).toBe("Mine=weather|60,flights|45,effects|60");
  await settled(page);
  // Two taps in a row are both done
  await page.getByRole("button", { name: "Move up Effects" }).click();
  await page.getByRole("button", { name: "Move up Effects" }).click();
  await expect.poll(now).toBe("Mine=effects|60,weather|60,flights|45");
  await expect.poll(() => rotRows(page)).toBe("Effects/60 Weather/60* Flights/45");
  await settled(page);
  // The list stopped somewhere else: the tap does nothing there
  await behind(() => other("rot=0"), () => page.getByRole("button", { name: "Keep Flights up" }).click());
  await expect(page.locator("#toast")).toHaveText("Your list just changed, so Flights isn't kept up. Try again.");
  await expect.poll(async () => (await deviceState(request)).rothold).toBe(false);
  // And one it did
  await expect(page.locator("#rotNext")).toHaveText("Your list isn't playing. Press play to start it.");
  await page.getByRole("button", { name: "Keep Flights up" }).click();
  await expect(page.locator("#toast")).toHaveText("Flights stays up until you press play");
});

test("the list: with every picture in it deleted, or none that loads, it says nothing can show", async ({ page, request }) => {
  const NOTHING = "Nothing in your list can show. Add something else.";
  for (const [rots, more, says = NOTHING] of [["effects|20,lib:999|20", { rotwait: "nothing" }, "Effects comes back in a moment"],
    ["lib:999|20", { rotwait: "nothing" }], ["lib:998|20,lib:999|20", { rotwait: "nothing" }],
    ["lib:999|20,weather|60", { rotwait: "failed", rothold: true }]]) {
    // The mock puts the first row up at a reset, but not under a game: the game
    // is then taken out of the answers.
    await reset(request, { rots: "Mine=" + rots, rotgame: true, rot: true, ...more });
    await page.goto("/");
    await rotDeck(page, "Your game has the panel", "Your list goes on after the final");
    await page.route("**/gameday/state*", async (route) => {
      const response = await route.fetch();
      await route.fulfill({ response, json: { ...(await response.json()), rotgame: false } });
    });
    await page.reload();
    await rotDeck(page, "Scoreboard", says);
    await expect(page.locator("#rotPlay")).toBeHidden();
    await page.unroute("**/gameday/state*");
  }
  // The only one in it, tried again
  await reset(request, { rot: true, rots: "Mine=lib:999|20", rotwait: "loading" });
  await page.reload();
  await expect(page.locator("#rotNext")).toHaveText("Loading the picture");
});

test("the list: a tapped picture is said to stay up once it has loaded, and one that can't be loaded says so", async ({ page, request }) => {
  await request.post("/_reset", { data: { state: { rot: true, rots: "Mine=weather|60,lib:7|20" },
    library: { present: true, items: [{ id: 7, n: "Buddy", k: "gif", w: 128, h: 64, f: 4, b: 900 }] } } });
  // The panel's answers after the tap, the last one for good.
  let answers = [];
  let looks = 0;
  await page.route("**/gameday/state*", async (route) => {
    const response = await route.fetch();
    const doc = await response.json();
    // Buddy is row 2, and the answers are for it alone: Weather kept up gets the mock's own.
    if (doc.rothold && doc.rotrow === 2 && answers.length) {
      Object.assign(doc, answers[0]);
      looks++;
      if (answers.length > 1) answers.shift();
    }
    await route.fulfill({ response, json: doc });
  });
  const said = page.locator("#toast");
  const tap = async (...next) => {
    answers = next;
    looks = 0;
    await page.getByRole("button", { name: "Keep Buddy up" }).click();
  };
  const LOADING = { rotwait: "loading" };
  await page.goto("/");
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Buddy/20");
  await tap(LOADING, LOADING, LOADING, { rotwait: "" });
  await expect(said).toHaveText("Buddy stays up until you press play");
  expect(looks).toBeGreaterThan(3);
  await page.getByRole("button", { name: "Play the list" }).click();
  await expect.poll(async () => (await deviceState(request)).rothold).toBe(false);
  await settled(page);
  await tap(LOADING, LOADING, { rotwait: "failed", rothold: false, rotrow: 1 });
  await expect(said).toHaveText("Buddy couldn't be loaded, so it isn't up. Try again, or upload it again.");
  // Another one tapped while it loads: only that one is told about
  const heard = await page.evaluateHandle(() => {
    const all = [];
    new MutationObserver(() => all.push(document.querySelector("#toast").textContent)).observe(document.querySelector("#toast"), { childList: true, characterData: true, subtree: true });
    return all;
  });
  await tap(LOADING);
  await expect.poll(() => looks).toBeGreaterThan(1);
  // Buddy goes on loading until Weather is up. Were its answers dropped here, a
  // look landing before the tap would find it loaded, and the page would say so.
  await page.getByRole("button", { name: "Keep Weather up" }).click();
  await expect(said).toHaveText("Weather stays up until you press play");
  for (let n = 0; n < 2; n++) {
    const read = page.waitForResponse("**/gameday/state*");
    await push(request);  // the panel's next update: the page reads again
    await read;
  }
  await settled(page);
  expect((await heard.jsonValue()).filter((t) => t.includes("Buddy"))).toEqual([]);
  // A game takes the panel while it loads, and one they keep score of is over it
  await tap(LOADING, { rotwait: "", rotgame: true, rotrow: 0 });
  await expect(said).toHaveText("Your game has the panel. Buddy is back after the final.");
  await tap({ rotwait: "loading", keep: { on: true } });
  await expect(said).toHaveText("Buddy is up once the game you're keeping score of is over");
  // Taken out while it loads: they know
  await tap(LOADING);
  await expect.poll(() => looks).toBeGreaterThan(1);
  await page.evaluate((all) => { all.length = 0; }, heard);
  await page.getByRole("button", { name: "Take out Buddy" }).click();
  await expect.poll(() => rotRows(page)).toMatch(/^Weather/);
  for (let n = 0; n < 2; n++) {
    const read = page.waitForResponse("**/gameday/state*");
    await push(request);
    await read;
  }
  await settled(page);
  expect((await heard.jsonValue()).filter((t) => t.includes("Buddy"))).toEqual([]);
});

test("the list: a picture added while it plays without the Scoreboard isn't promised a turn between games", async ({ page, request }) => {
  const add = async (rots, note) => {
    await reset(request, { rot: true, rots });
    await page.goto("/");
    await open(page, "display/pictures");
    await page.locator("#picFile").setInputFiles(require("path").join(__dirname, "../fixtures/pictures/blue.png"));
    await expect(page.locator("#picNote")).toHaveText(note);
  };
  await add("Mine=weather|60,clock|30", "Added. Put it in your list on Home to show it.");
  await add("Mine=weather|60,scoreboard|30", "Added. It's up next between games.");
});

test("the list: a game has the panel, a deleted picture, the library's, a dark screen, another phone, a full one, and firmware without it", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=weather|60,pic:5|20,clock|45", rotgame: true });
  await page.goto("/");
  await rotDeck(page, "Your game has the panel", "Your list goes on after the final");
  await expect(page.locator("#rotPlay")).toBeHidden();
  await expect.poll(() => rotRows(page)).toBe("Weather/60 A picture that was deleted/20 Clock/45");
  await expect(page.getByRole("button", { name: "Keep A picture that was deleted up" })).toBeDisabled();
  // One put up over the game, until play gives it back
  await page.getByRole("button", { name: "Keep Clock up" }).click();
  await rotDeck(page, "Clock", "Stays up until you press play");
  await page.getByRole("button", { name: "Play the list" }).click();
  await rotDeck(page, "Your game has the panel", "Your list goes on after the final");
  // The library's pictures come from a sheet, and the name the owner gave stays
  await request.post("/_reset", { data: { state: { rot: true, rots: "Mine=weather|60,lib:9|20,clock|30" },
    library: { present: true, items: [{ id: 7, n: "Buddy", k: "gif", w: 128, h: 64, f: 4, b: 900 }] } } });
  await page.reload();
  await rotDeck(page, "Weather", /hen Clock$/);  // past the one that was deleted
  await addTo(page, "Buddy");
  await expect.poll(async () => (await deviceState(request)).rots).toBe("Mine=weather|60,lib:9|20,clock|30,lib:7|20");
  await expect.poll(() => rotRows(page)).toBe("Weather/60* A picture that was deleted/20 Clock/30 Buddy/20");
  // A dark screen says so
  await reset(request, { rot: true, rots: "Mine=weather|60,clock|30", night_now: "off" });
  await page.reload();
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Clock/30");
  await page.getByRole("button", { name: "Keep Clock up" }).click();
  await expect(page.locator("#toast")).toHaveText("The panel's screen is dark right now, so there's nothing to see.");
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Clock/30");
  // Another phone takes Weather out while its time is open here: the choice
  // doesn't land on the row now in its place
  await reset(request, { rot: true, rots: "Mine=weather|60,clock|30,effects|30" });
  await page.reload();
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Clock/30 Effects/30");
  const time = page.getByLabel("How long Weather stays up");
  await time.focus();
  await request.post("/gameday/set?rots=" + encodeURIComponent("Mine=clock|30,effects|30"));
  await push(request);  // the panel's next update: the page reads the rows again
  await expect(page.locator("#rotWhat")).toHaveText("Clock");
  await time.selectOption("300");
  await expect(page.locator("#toast")).toHaveText("Your list just changed, so nothing was saved. Try again.");
  await expect.poll(() => rotRows(page)).toBe("Clock/30* Effects/30");
  expect((await deviceState(request)).rots).toBe("Mine=clock|30,effects|30");
  // Full
  await reset(request, { rot: true, rots: "Mine=" + Array(16).fill("clock|30").join(",") });
  await page.reload();
  await expect(page.locator(".rotrow")).toHaveCount(16);
  await expect(page.getByRole("button", { name: "+ Add" })).toBeDisabled();
  // Firmware from before it
  await reset(request, NO_LIST);
  await page.reload();
  await expect(pageTiles(page).getByRole("button", { name: "Clock" })).toBeVisible();
  await expect(page.locator("#rotDeck")).toBeHidden();
  await expect(page.locator("#rotBox")).toBeHidden();
});

test("the list: it waits under a game you're keeping score of, and says what happens when your team plays", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=clock|60,weather|60", takeover: true });
  await page.goto("/");
  await rotDeck(page, "Clock", /hen Weather$/);
  await request.post("/gameday/keep", { form: { do: "start", game: "hoops" } });
  await push(request);
  await rotDeck(page, "Clock", "Waits until the game you're keeping score of is over");
  await request.post("/gameday/keep", { form: { do: "end" } });
  await push(request);
  await rotDeck(page, "Clock", /hen Weather$/);
  await page.getByRole("button", { name: /^When your team plays/ }).click();
  await expect(page.locator("#takeRow small")).toHaveText(
    "When one of your teams plays, the game takes the panel near its start, and your list goes on after the final.");
});

test("the list: it asks for the town while it plays, with the Weather in it and no town, or one the panel guessed", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=clock|60,weather|60", town: "" });
  await page.goto("/");
  await expect(page.locator("#ptAsk")).toBeVisible();
  await page.locator("#ptTown").fill("75019");
  await page.getByRole("button", { name: "Save town" }).click();
  await expectSet(request, { town: "75019" });
  await expect(page.locator("#pageTown")).toBeHidden();
  await reset(request, { rot: true, rots: "Mine=clock|60,flights|60", town: "Dallas", townguess: true });
  await page.reload();
  await expect(page.locator("#ptGuess")).toBeVisible();
  // Nothing in the list needs one
  await reset(request, { rot: true, rots: "Mine=clock|60,effects|60", town: "" });
  await page.reload();
  await rotDeck(page, "Clock", /hen Effects$/);
  await expect(page.locator("#pageTown")).toBeHidden();
});

test("the list: a library that didn't answer isn't a deleted picture", async ({ page, request }) => {
  const state = { rot: true, rots: "Mine=weather|60,lib:7|20,clock|30" };
  const library = { present: true, items: [{ id: 7, n: "Buddy", k: "gif", w: 128, h: 64, f: 4, b: 900 }] };
  await request.post("/_reset", { data: { state, library } });
  let fail = true;
  await page.route(/\/gameday\/library\?_=/, (r) => (fail ? r.fulfill({ status: 503, body: "busy" }) : r.fallback()));
  await page.goto("/");
  await expect.poll(() => rotRows(page)).toBe("Weather/60* A picture/20 Clock/30");
  await rotDeck(page, "Weather", /hen A picture$/);
  await expect(page.getByRole("button", { name: "Keep A picture up" })).toBeEnabled();
  fail = false;
  await page.reload();
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Buddy/20 Clock/30");
});

test("the list: the old tiles stay away until the panel's settings are read", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=weather|60,clock|30" });
  let go;
  const held = new Promise((r) => { go = r; });
  await page.route(/\/gameday\/state/, async (r) => { await held; await r.fallback(); });
  await page.goto("/");
  // The panel's controls are in, from its own stream
  await expect(page.locator("#quickCtls").getByRole("switch")).toHaveCount(1);
  await expect(page.locator("#showCtls button")).not.toHaveCount(0);
  await expect(page.locator("#showCtls")).toBeHidden();
  go();
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Clock/30");
  await expect(page.locator("#showCtls")).toBeHidden();
});

test("the list: with the screen dark it says it waits, and Keep score over one screen says whose the panel is", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=weather|60,clock|30", night_now: "off" });
  await page.goto("/");
  await rotDeck(page, "Weather", "Goes on when the screen is back on");
  await reset(request, {});
  await request.post("/gameday/keep", { form: { do: "start", game: "hoops" } });
  await page.reload();
  await rotDeck(page, "Scoreboard", "The game you're keeping score of has the panel");
});

test("the list: an add the panel didn't take is out of the sheet again", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=weather|60,effects|30" });
  await page.goto("/");
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Effects/30");
  await page.route(/\/gameday\/set/, (r) => r.abort());
  await page.getByRole("button", { name: "+ Add" }).click();
  const clock = page.getByRole("dialog").getByRole("button", { name: "Add Clock" });
  await clock.click();
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Effects/30");
  await expect(clock).toHaveAttribute("aria-label", "Add Clock");
  await expect(page.getByRole("dialog").getByRole("button", { name: "Add Weather, in your list" })).toBeVisible();
  await page.keyboard.press("Escape");
  await expect(page.getByRole("button", { name: "+ Add" })).toBeFocused();
});

test("the list: an arrow keeps the focus on the row it moved, also with the same screen twice", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=clock|60,weather|60,clock|30,effects|30" });
  await page.goto("/");
  await page.getByRole("button", { name: "Move up Clock, 3 of 4" }).focus();
  await page.keyboard.press("Enter");
  await expect.poll(() => rotRows(page)).toBe("Clock/60* Clock/30 Weather/60 Effects/30");
  await expect(page.getByRole("button", { name: "Move up Clock, 2 of 4" })).toBeFocused();
  // Two Clocks trade places: to the panel only their times changed, so the same
  // place stays up. The panel's answer waits, or it could put a wrong guess right.
  let go;
  const held = new Promise((r) => { go = r; });
  await page.route(/\/gameday\/state/, async (r) => { await held; await r.fallback(); });
  await page.keyboard.press("Enter");
  expect(await rotRows(page)).toBe("Clock/30* Clock/60 Weather/60 Effects/30");
  go();
  await expectSet(request, { rots: "Mine=clock|30,clock|60,weather|60,effects|30" });
  // At the top there is no further up
  await expect(page.getByRole("button", { name: "Move down Clock, 1 of 4" })).toBeFocused();
  await page.getByRole("button", { name: "Take out Effects" }).focus();
  await page.keyboard.press("Enter");
  await expect.poll(() => rotRows(page)).toBe("Clock/30* Clock/60 Weather/60");
  await expect(page.getByRole("button", { name: "Take out Weather" })).toBeFocused();
});

test("the list: once an arrow's change is saved, taking out another row leaves the focus in that place", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=clock|60,weather|60,effects|30" });
  await page.goto("/");
  await page.getByRole("button", { name: "Move up Weather" }).focus();
  await page.keyboard.press("Enter");
  await expectSet(request, { rots: "Mine=weather|60,clock|60,effects|30" });
  await expect.poll(() => rotRows(page)).toBe("Weather/60 Clock/60* Effects/30");
  await page.getByRole("button", { name: "Take out Effects" }).focus();
  await page.keyboard.press("Enter");
  await expect.poll(() => rotRows(page)).toBe("Weather/60 Clock/60*");
  await expect(page.getByRole("button", { name: "Take out Clock" })).toBeFocused();
});

// Keep score posts to its own route, which answers with the game.
const keeps = async (request) =>
  (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/keep").map((p) => p.q);
const keepDoc = async (request) => (await request.get("/gameday/keep")).json();

const keeper = (page) => page.locator("#keeper");
// A button by its whole name, or by a pattern
const keepTap = (page, name) => keeper(page).getByRole("button", { name, exact: typeof name === "string" }).click();

test("Keep score: a cornhole game, from picking it to the next one", async ({ page, request }) => {
  await reset(request, {});
  await page.goto("/");
  await expect(page.locator("#keepOpen")).toBeVisible();
  await page.locator("#keepOpen").click();
  await expect(keeper(page)).toBeVisible();
  await keepTap(page, /^Cornhole/);
  await page.getByLabel("Left side's name").fill("Dad");
  // The other side's color: the two trade, and what was typed stays
  await page.getByRole("group", { name: "Left side's color" }).getByRole("button", { name: "Blue" }).click();
  await expect(page.getByLabel("Left side's name")).toHaveValue("Dad");
  await keepTap(page, "Play it another way");
  await page.getByLabel("First to, 0 for no end").fill("5");
  await keepTap(page, "Start the game");
  await expect.poll(() => keeps(request)).toContainEqual({ do: "start", idle: "1", game: "cornhole", to: "5", by: "1", mins: "0",
    left: "Dad", right: "Away", lc: "2F7BFF", rc: "E8303A" });
  await expect(page.locator("#kTitle")).toHaveText("Round 1, first to 5");
  // Tap where the bags landed: two quick taps are two bags
  const hole = keeper(page).getByRole("button", { name: "Dad, a bag in the hole, 3 points" });
  await hole.click();
  await hole.click();
  await keepTap(page, "Away, a bag on the board, 1 point");
  await expect(page.locator(".ksay")).toHaveText("Dad 6, Away 1. The difference counts.");
  await keepTap(page, "Take back one of Dad's bags in the hole");
  await keepTap(page, /^Round done\s*Dad gets 2$/);
  await expect(page.locator(".kplate b").first()).toHaveText("2");
  await expect.poll(() => keeps(request)).toContainEqual({ do: "round", at: "1" });
  // Too soon: the round is open again with its bags, and ends again
  await keepTap(page, "Undo");
  await expect(page.locator("#toast")).toHaveText("Round 1 is open again");
  await expect(page.locator(".kbag")).toHaveCount(1);
  await keepTap(page, /^Round done/);
  // Written down wrong: put right without touching the round being played
  await keepTap(page, /^Round 1: Dad \+2/);
  await expect(page.locator(".kfixing")).toHaveText("Fixing round 1");
  await keepTap(page, "Dad, a bag on the board, 1 point");
  await keepTap(page, /^Save round 1/);
  await expect(page.locator(".kplate b").first()).toHaveText("3");
  await expect.poll(() => keeps(request)).toContainEqual({ do: "fix", at: "1", l: "4,1", r: "1,0" });
  // Four bags are all there are
  for (let i = 0; i < 4; i++) await keepTap(page, "Dad, a bag on the board, 1 point");
  await expect(page.locator(".ksum").first()).toHaveText("4 points");
  await keepTap(page, "Dad, a bag on the board, 1 point");
  await expect(page.locator("#toast")).toHaveText("That's all 4 bags");
  await keepTap(page, /^Round done/);
  await expect(page.locator(".kwin h2")).toHaveText("Dad wins");
  await keepTap(page, "That's not right, go back");
  await expect(page.locator(".kwin")).toHaveCount(0);
  await keepTap(page, /^Round done/);
  await keepTap(page, "Play again");
  await expect(page.locator(".kplate > span").first()).toHaveText("1 game won");
  // Back leaves the game on; Home says so, first thing
  await keepTap(page, "Back");
  await expect(keeper(page)).toBeHidden();
  await expect(page.locator("#keepBar")).toContainText("0 to 0");
  await page.getByRole("button", { name: "Back to the game" }).click();
  await keepTap(page, "Options");
  await keepTap(page, "Stop keeping score");
  expect((await keepDoc(request)).on).toBe(true);  // asked first
  await keeper(page).getByRole("button", { name: "Stop", exact: true }).click();
  await expect(keeper(page)).toBeHidden();
  expect((await keepDoc(request)).on).toBe(false);
});

test("Keep score: a name is changed by tapping it, and Start over asks first", async ({ page, request }) => {
  await reset(request, {});
  await request.post("/gameday/keep", { form: { do: "start", game: "hoops", left: "Sam", right: "Alex" } });
  await page.goto("/#keep");  // the address for another phone opens the game
  await keepTap(page, "Change Sam's name or color");
  await expect(page.getByLabel("Left side's name")).toBeFocused();
  await page.getByLabel("Left side's name").fill("Sammy");
  await page.keyboard.press("Enter");
  await expect(keeper(page).getByRole("button", { name: "Change Sammy's name or color" })).toBeVisible();
  await keepTap(page, "3 points for Alex");
  await keepTap(page, "A point for Alex, now 3");
  await expect(page.locator(".khalf b").last()).toHaveText("4");
  await keepTap(page, "Options");
  await keepTap(page, "Start this game over");
  await keepTap(page, "Keep playing");
  expect((await keepDoc(request)).sides[1].score).toBe(4);
  await keepTap(page, "Options");
  await keepTap(page, "Start this game over");
  await keepTap(page, "Start over");
  await expect(page.locator(".khalf b").last()).toHaveText("0");
  await keepTap(page, "Undo");
  await expect(page.locator(".khalf b").last()).toHaveText("4");
  await keepTap(page, "Options");
  await keepTap(page, /^Switch sides/);
  await expect(page.locator(".khalf b").first()).toHaveText("4");
  // The phone's own Back closes the scorekeeper and stays on the page
  await keepTap(page, "Back");
  await tab(page, "board");
  await page.locator("#keepOpen").click();
  await expect(keeper(page)).toBeVisible();
  await page.goBack();
  await expect(keeper(page)).toBeHidden();
  await expect(page.locator("#keepOpen")).toBeVisible();
});

test("Keep score fits a small phone with nothing cut off", async ({ page, request }) => {
  await page.setViewportSize({ width: 360, height: 640 });
  await reset(request, {});
  await page.goto("/");
  await page.locator("#keepOpen").click();
  const fits = async () => {
    expect(await keeper(page).evaluate((k) => k.scrollWidth - k.clientWidth)).toBe(0);
    // Every button is big enough for a thumb. Found and measured in one step: an answer from the panel redraws
    // them, and a button that was just replaced measures 0 by 0.
    const [count, small] = await keeper(page).evaluate((k) => {
      const bs = [...k.querySelectorAll("button")].filter((b) => b.checkVisibility());
      return [bs.length, bs.filter((b) => { const r = b.getBoundingClientRect(); return r.height < 32 || r.width < 32; })
        .map((b) => b.outerHTML.slice(0, 90))];
    });
    expect(count).toBeGreaterThan(0);
    expect(small).toEqual([]);
  };
  await fits();
  await keepTap(page, /^Horseshoes/);
  await page.getByLabel("Left side's name").fill("WWWWWWWWWW");
  await fits();
  await keepTap(page, "Start the game");
  await keepTap(page, "WWWWWWWWWW, a shoe around the stake, 3 points");
  await keepTap(page, "Away, a shoe closest to the stake, 1 point");
  await fits();
  // Both boards and the button that ends the round are on the screen without scrolling
  for (const at of [".kboard >> nth=0", ".kboard >> nth=1", ".kgo"]) await expect(page.locator(at)).toBeInViewport({ ratio: 0.9 });
  await keepTap(page, "Options");
  await fits();
});

test("Keep score follows a game started and scored somewhere else", async ({ page, request }) => {
  await reset(request, {});
  await request.post("/gameday/keep", { form: { do: "start", game: "pingpong", left: "Sam", right: "Alex" } });
  // The page's first read of it gets lost: the panel's next update asks again
  let lost = 0;
  await page.route("**/gameday/keep", (route) => (lost++ ? route.fallback() : route.abort()));
  await page.goto("/");
  await expect.poll(() => lost).toBe(1);
  await push(request);
  await page.getByRole("button", { name: "Back to your game, 0 to 0" }).click();
  await expect(page.locator("#kTitle")).toHaveText("Ping-pong, first to 11");
  await expect(page.locator(".khalf span").first()).toHaveText("Serving");
  await request.post("/gameday/keep", { form: { do: "add", side: "0", n: "2" } });
  await expect(page.locator(".khalf b").first()).toHaveText("2");
  await expect(page.locator(".khalf span").last()).toHaveText("Serving");
  // The clock's button says which way it goes, so a second phone's tap can't turn it back
  await keepTap(page, "Options");
  await keepTap(page, /^Start a clock/);
  await expect.poll(() => keeps(request)).toContainEqual({ do: "clock", on: "1" });
  await keepTap(page, "Stop the clock");
  await expect.poll(() => keeps(request)).toContainEqual({ do: "clock", on: "0" });
  await request.post("/gameday/keep", { form: { do: "end" } });
  await expect(keeper(page)).toBeHidden();
  // The same two again, and a game of their own with a name
  await page.locator("#keepOpen").click();
  await expect(keeper(page).getByRole("button", { name: /^Ping-pong again/ })).toBeVisible();
  await keepTap(page, /^Anything else/);
  await page.getByLabel("What's the game called?").fill("Darts");
  await keepTap(page, "Start the game");
  await expect(page.locator("#kTitle")).toHaveText("Darts");
  expect((await keepDoc(request)).title).toBe("Darts");
});

test("Keep score: a second phone joins a game that's going, and never wipes it", async ({ page, request }) => {
  await reset(request, {});
  await page.goto("/");
  await page.locator("#keepOpen").click();
  await keepTap(page, /^Ping-pong/);
  // Another phone starts and scores while this one is still on the names, and
  // this one hasn't heard.
  await request.post("/gameday/keep", { form: { do: "start", game: "pingpong", left: "Sam", right: "Alex" } });
  await request.post("/gameday/keep", { form: { do: "add", side: "0", n: "3" } });
  await keepTap(page, "Start the game");
  await expect(page.locator(".khalf b").first()).toHaveText("3");
  await expect(page.locator("#toast")).toHaveText("A game just started, so this phone joined it");
  expect((await keepDoc(request)).sides[0]).toMatchObject({ name: "Sam", score: 3 });
  expect((await keeps(request)).filter((q) => q.do === "start")).toHaveLength(1);
  // The same from the first screen, once the panel says a game is on.
  await request.post("/gameday/keep", { form: { do: "end" } });
  await expect(keeper(page)).toBeHidden();
  await page.locator("#keepOpen").click();
  await expect(keeper(page).getByRole("heading", { name: "What are you playing?" })).toBeVisible();
  await request.post("/gameday/keep", { form: { do: "start", game: "pingpong" } });
  await push(request);
  await expect(page.locator("#kTitle")).toHaveText("Ping-pong, first to 11");
});

for (const [when, cut] of [["between the look and the Start", false], ["while the look at it is cut off", true]])
  test(`Keep score: another phone's game that starts ${when} is joined too`, async ({ page, request }) => {
    await reset(request, {});
    await page.goto("/");
    await page.locator("#keepOpen").click();
    await keepTap(page, /^Ping-pong/);
    await page.locator("#kn0").fill("Dad");
    // This phone still thinks no game is on: its look before the Start said so,
    // or never got an answer. By then another phone's game has begun and scored.
    let looks = 0;
    await page.route("**/gameday/keep", async (route) => {
      if (route.request().method() !== "POST") {
        looks++;
        return cut ? route.abort() : route.fallback();
      }
      await request.post("/gameday/keep", { form: { do: "start", game: "pingpong", left: "Sam", right: "Alex" } });
      await request.post("/gameday/keep", { form: { do: "add", side: "0", n: "3" } });
      await page.unroute("**/gameday/keep");
      await route.fallback();
    });
    await keepTap(page, "Start the game");
    await expect(page.locator(".khalf b").first()).toHaveText("3");
    await expect(page.locator("#toast")).toHaveText("A game just started, so this phone joined it");
    expect(looks).toBeGreaterThan(0);
    expect((await keepDoc(request)).sides[0]).toMatchObject({ name: "Sam", score: 3 });
  });

test("Keep score: two colors picked before the panel answers never end up the same", async ({ page, request }) => {
  await reset(request, {});
  await request.post("/gameday/keep", { form: { do: "start", game: "pingpong", lc: "E8303A", rc: "2F6BFF" } });
  await page.goto("/#keep");
  await keepTap(page, "Options");
  await keepTap(page, /^Names and colors/);
  const held = [];
  await page.route("**/gameday/keep", (route) => { route.request().method() === "POST" ? held.push(route) : route.fallback(); });
  const dots = page.locator('#kSheet [data-a="rgb"]');
  const pick = async (side) => dots.and(page.locator(`[data-side="${side}"][data-c="20C060"]`)).click();
  await pick(0);
  await expect.poll(() => held.length).toBe(1);
  await pick(1);
  await held[0].fallback();
  await expect.poll(() => held.length).toBe(2);
  await held[1].fallback();
  // The right side took the green, so the left has the color the right had.
  await expect.poll(async () => (await keepDoc(request)).sides.map((x) => x.rgb)).toEqual(["2F6BFF", "20C060"]);
});

test("Keep score: Round done counts a bag the panel hasn't answered yet", async ({ page, request }) => {
  await reset(request, {});
  await request.post("/gameday/keep", { form: { do: "start", game: "cornhole", left: "Sam", right: "Alex" } });
  await page.goto("/#keep");
  await expect(keeper(page)).toBeVisible();
  const held = [];
  await page.route("**/gameday/keep", (route) => { route.request().method() === "POST" ? held.push(route) : route.fallback(); });
  await keepTap(page, "Sam, a bag in the hole, 3 points");
  await expect.poll(() => held.length).toBe(1);
  await keepTap(page, /^Round done/);
  await held[0].fallback();
  await expect.poll(() => held.length).toBe(2);
  await held[1].fallback();
  await expect(page.locator("#toast")).toHaveText(/^Round 1: Sam gets 3/);
  await expect.poll(async () => (await keepDoc(request)).sides[0].score).toBe(3);
});

test("Keep score: a second tap on it, answered late, leaves the setup alone", async ({ page, request }) => {
  await reset(request, {});
  const held = [];
  await page.route("**/gameday/keep", (route) => { held.push(route); });
  await page.goto("/");
  await page.locator("#keepOpen").click();
  await page.locator("#keepOpen").click();
  await expect.poll(() => held.length).toBe(2);
  await held[0].fallback();
  await keepTap(page, /^Ping-pong/);
  await page.locator("#kn0").fill("Sam");
  const late = page.waitForResponse("**/gameday/keep");
  await held[1].fallback();
  await (await late).finished();
  await page.evaluate(() => new Promise((done) => setTimeout(done, 0)));
  await expect(page.locator("#kn0")).toHaveValue("Sam");
});

test("Keep score: points at the buzzer go on a game the clock ended", async ({ page, request }) => {
  await reset(request, {});
  await request.post("/gameday/keep", { form: { do: "start", game: "timed", mins: "1", left: "Sam", right: "Alex" } });
  await request.post("/gameday/keep", { form: { do: "add", side: "0", n: "3" } });
  await request.post("/gameday/keep", { form: { do: "add", side: "1", n: "2" } });
  await request.post("/gameday/keep", { form: { do: "clock", on: "1" } });
  await page.goto("/#keep");
  await expect(keeper(page).getByRole("button", { name: "Stop the clock" })).toBeVisible();
  await request.post("/_keep?wait=60");
  await expect(page.locator(".kwin h2")).toHaveText("Sam wins");
  // The shot that beat it: Alex was a point behind, and wins by one
  await keepTap(page, "Add points at the buzzer");
  await expect(keeper(page)).toContainText("For a shot that beat the clock.");
  await keepTap(page, "2 points for Alex");
  await expect(page.locator(".kwin h2")).toHaveText("Alex wins");
  await expect(page.locator(".kfinal")).toHaveText("4 to 3");
  await expect(page.locator("#kSheet")).toBeHidden();
  await expect(page.locator(".kwin p")).toHaveText("Games: Sam 0, Alex 1");
  // Not theirs after all. One point instead ties it, and it plays on
  await keepTap(page, "That's not right, go back");
  await expect(page.locator(".kwin h2")).toHaveText("Sam wins");
  await keepTap(page, "That's not right, go back");
  await expect(page.locator(".kclock span")).toHaveText("Time's up.");
  await keepTap(page, "A point for Alex, now 0");
  await expect(page.locator(".kwin h2")).toHaveText("Sam wins");
  await keepTap(page, "Add points at the buzzer");
  await keepTap(page, "2 points for Alex");
  await expect(page.locator(".kclock span")).toHaveText("Time's up. Next point wins.");
  // Bags thrown before it ran out: the round is finished, and counts
  const keep = (form) => request.post("/gameday/keep", { form });
  await keep({ do: "start", game: "cornhole", mins: "1", left: "Sam", right: "Alex" });
  await keep({ do: "add", side: "0", n: "3" });
  await keep({ do: "round" });
  await keep({ do: "add", side: "1", n: "3" });
  await keep({ do: "clock", on: "1" });
  await request.post("/_keep?wait=60");
  await expect(page.locator(".kclock span")).toHaveText("Time's up. Finish this round, it counts.");
  await keeper(page).getByRole("button", { name: /^Round done/ }).click();
  await expect(page.locator(".kclock span")).toHaveText("Time's up. The next round decides it.");
  await keep({ do: "add", side: "1", n: "1" });
  await keep({ do: "round" });
  await expect(page.locator(".kwin h2")).toHaveText("Alex wins");
  // Won by its points, clock or not: over
  await request.post("/gameday/keep", { form: { do: "start", game: "hoops", to: "2", mins: "1" } });
  await request.post("/gameday/keep", { form: { do: "add", side: "0", n: "2" } });
  await expect(page.locator(".kwin h2")).toHaveText("Sam wins");
  await expect(keeper(page).getByRole("button", { name: "Add points at the buzzer" })).toHaveCount(0);
});

test("Keep score says why the panel refused, and a remote button can start it", async ({ page, request }) => {
  await reset(request, {});
  await request.post("/gameday/keep", { form: { do: "start", game: "hoops", to: "2" } });
  await page.goto("/#keep");
  await expect(keeper(page)).toBeVisible();
  await page.route("**/gameday/keep", (route) => route.request().method() === "POST"
    ? route.fulfill({ status: 400, json: { error: "This game is over. Start the next one, or take the last point back." } }) : route.fallback());
  await keepTap(page, "A point for Home, now 0");
  await expect(page.locator("#toast")).toContainText("This game is over.");
  await expect(page.locator(".khalf b").first()).toHaveText("0");
  await keepTap(page, "Back");
  await tab(page, "device");
  await open(page, "device/remote");
  const pick = page.locator("#remoteBtns .rbtn").first().locator("select");
  await choose(pick, "keep");
  await expectSet(request, { remote1: "keep" });
  // Firmware from before it: no card, and no choice for a button
  await reset(request, { keep: null });
  await page.reload();
  await tab(page, "board");
  await open(page, "board/message");
  await expect(page.locator("#sayCard")).toBeVisible();
  await expect(page.locator("#keepOpen")).toBeHidden();
  await tab(page, "device");
  await open(page, "device/remote");
  await expect(page.locator("#remoteBtns .rbtn")).toHaveCount(4);
  await expect(pick.locator('option[value="keep"]')).toHaveCount(0);
});
