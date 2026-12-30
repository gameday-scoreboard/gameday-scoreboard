// Leagues by sport: the team chooser and Live games' More leagues, against
// mock_device.py, with this build's leagues, with 41, and with some left out.
const fs = require("fs");
const os = require("os");
const path = require("path");
const { execFileSync } = require("child_process");
const base = require("@playwright/test");
const { expect } = base;

// Off-device requests answer 404 here, and an uncaught page error fails the test.
const test = base.test.extend({
  page: async ({ page, baseURL }, use) => {
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    await page.route((url) => url.origin !== new URL(baseURL).origin, (route) => route.fulfill({ status: 404, body: "" }));
    await page.route("https://site.api.espn.com/**", (route) => route.fulfill({ json: { events: [] } }));
    await use(page);
    // A state read can still be in a test's route when it ends; closing the page
    // under it would fail the test.
    await page.unrouteAll({ behavior: "ignoreErrors" });
    expect(errors, "uncaught errors on the page").toEqual([]);
  },
});

const NONE = [{}, {}, {}, {}];
const DAL = { l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" };
const TEX = { l: "ncaa", id: 251, abbr: "TEX", name: "Texas Longhorns" };
const reset = (request, state, fail) => request.post("/_reset", { data: { state, fail } });
const push = (request) => request.post("/_push?name=Game%20Status");
// The panel's next board update, and the page redrawn from the read it asks for.
// That read's data count is the sign: the page writes it in the same pass as its
// lists. Each call in a test needs its own count.
const redraw = async (page, request, reads) => {
  await page.route("**/gameday/state*", async (route) => {
    const doc = await (await route.fetch()).json();
    await route.fulfill({ json: { ...doc, espn_kb: 500, espn_reads: reads } });
  });
  await push(request);
  await expect(page.locator("#espnData")).toHaveText(`500 KB in ${reads} reads`);
};
const sets = async (request) => (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/set").map((p) => p.q);
const expectSet = (request, q) => expect.poll(() => sets(request)).toContainEqual(q);
// {key, tab, name, sport, games, college} of every league in the build.
const leagues = async (request) => (await request.get("/_leagues")).json();
// What Live games says with nothing picked: every league, or how many of them the panel reads.
const noTeamText = async (request, of) => {
  const all = of || (await (await request.get("/_leagues")).json()).filter((l) => l.games).length;
  const n = (await (await request.get("/gameday/state")).json()).live.length;
  return (n < all ? `${n} of ${all} leagues` : "Every league") + " until you add a team. Pick one under More leagues to follow only that league.";
};
const sportsOf = (list) => [...new Set(list.map((l) => l.sport))].sort();

const openChooser = async (page) => {
  // A new address after the # alone doesn't load the page again.
  await page.goto("about:blank");
  await page.goto("/#teams/favorites");
  await page.locator("#favAdd").click();
  await expect(page.locator("#modal")).toHaveClass(/open/);
};
const tabOf = (page, key) => page.locator(`.tabs button[data-lg="${key}"]`);
const tabsShown = (page) => page.locator(".tabs button:visible").evaluateAll((bs) => bs.map((b) => b.dataset.lg));
const expectTabs = (page, keys) => expect.poll(() => tabsShown(page)).toEqual(keys);
const sportRow = (host, name) => host.locator(".sports .xrow", { has: host.page().locator(".xname span", { hasText: new RegExp("^" + name) }) });
const openRow = (host, name) => sportRow(host, name).locator(".xbtn").click();
// What a list of sports holds: {title: [league names]}.
const listed = (host) => host.locator(".sports .xrow").evaluateAll((rows) => Object.fromEntries(rows.map((r) =>
  [r.querySelector(".xname span").textContent, [...r.querySelectorAll(".chip")].map((c) => c.textContent)])));
const keysListed = (host) => host.locator(".sports .chip").evaluateAll((cs) => cs.map((c) => c.dataset.lg || c.dataset.sp));
const liveNow = (page) => page.route("https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard*", (route) => {
  const side = (homeAway, id, abbr, name) => ({ homeAway, score: "7", team: { id, abbreviation: abbr, shortDisplayName: name } });
  return route.fulfill({ json: { events: [{
    id: "401772001", date: "2026-10-11T20:25Z", status: { type: { state: "in", shortDetail: "8:12 - 2nd" } },
    competitions: [{ competitors: [side("home", "6", "DAL", "Cowboys"), side("away", "21", "PHI", "Eagles")] }],
  }] } });
});
// The leagues of Live games are on its page, on the Teams tab.
const openLive = async (page) => {
  await page.goto("about:blank");
  await page.goto("/#teams/live");
};
const openMore = (page) => page.locator("#liveMore > .xrow > .xbtn").click();

// The 41 leagues planned, under the sports the page lists them by.
const PLANNED = {
  Football: ["NFL", "College football", "UFL"],
  Basketball: ["NBA", "WNBA", "Men's college basketball", "Women's college basketball", "G League"],
  "Baseball and softball": ["MLB", "College baseball", "College softball"],
  Hockey: ["NHL", "PWHL", "Men's college hockey", "Women's college hockey"],
  Soccer: ["MLS", "Premier League", "NWSL", "La Liga", "Bundesliga", "Serie A", "Ligue 1", "Liga MX", "Champions League", "Europa League",
    "England's Championship", "Women's Super League"],
  Volleyball: ["Women's college volleyball", "Men's college volleyball"],
  Lacrosse: ["PLL", "NLL", "Men's college lacrosse", "Women's college lacrosse"],
  Golf: ["PGA Tour", "LPGA", "DP World Tour"],
};
const PLANNED_LIVE = { ...PLANNED, Golf: ["Golf"], Racing: ["F1", "NASCAR Cup", "IndyCar"], Fighting: ["UFC", "PFL"] };
const ADDED = {
  football: { ufl: "UFL" },
  basketball: { gleague: "G League" },
  baseball: { cbase: "College baseball", csoft: "College softball" },
  hockey: { pwhl: "PWHL", wchk: "Women's college hockey" },
  soccer: { laliga: "La Liga", bundesliga: "Bundesliga", seriea: "Serie A", ligue1: "Ligue 1", ligamx: "Liga MX", ucl: "Champions League",
    uel: "Europa League", eflc: "England's Championship", wsl: "Women's Super League" },
  volleyball: { mcvb: "Men's college volleyball" },
  lacrosse: { pll: "PLL", nll: "NLL", mclax: "Men's college lacrosse", wclax: "Women's college lacrosse" },
};
const ADDED_SERIES = [["nascar", "NASCAR Cup", "racing"], ["indycar", "IndyCar", "racing"], ["pfl", "PFL", "mma"]];
// The page as scripts/switch_leagues.py builds it, run in a copy of the files it reads.
const switched = (...args) => {
  const root = path.join(__dirname, "../..");
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "gameday-switched-"));
  try {
    for (const p of ["scripts", "components/gameday", "firmware/web", "tests/fixtures/home_cases.json"])
      fs.cpSync(path.join(root, p), path.join(dir, p), { recursive: true });
    execFileSync(process.env.PYTHON || (process.platform === "win32" ? "python" : "python3"),
      [path.join(dir, "scripts/switch_leagues.py"), ...args], { stdio: "pipe" });
    return fs.readFileSync(path.join(dir, "firmware/web/bundle.js"), "utf8");
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
};
const serve = (page, js) => page.route("**/0.js", (route) => route.fulfill({ contentType: "text/javascript", body: js }));
// Serves the page as another build would have it: with every planned league,
// two made-up teams in each one of ADDED, or without the leagues in `off`.
const serveBuild = async (page, { planned = false, off = [] }) => {
  let js = planned ? switched("all") : fs.readFileSync(path.join(__dirname, "../../firmware/web/bundle.js"), "utf8");
  const put = (before, text) => {
    expect(js.split(before).length, before).toBe(2);
    js = js.replace(before, () => text + before);
  };
  const row = (key) => new RegExp("^" + key + ": \\{ prefix:.*\\n", "m");
  let rows = "";
  const teams = [];
  if (planned) off = Object.values(ADDED).flatMap(Object.keys);
  else for (const key of off) expect(js, key).toMatch(row(key));
  for (const key of off) js = js.replace(row(key), "");
  if (planned) for (const [sport, lgs] of Object.entries(ADDED)) for (const [key, name] of Object.entries(lgs)) {
    rows += `    ${key}: { prefix: "${key.toUpperCase()}", tab: "${key.toUpperCase()}", name: "${name}", path: "${sport}/${key}", logo: "soccer", byId: true, scan: "", months: [1] },\n`;
    teams.push([key, 90001, "RED", name + " Reds"], [key, 90002, "BLU", name + " Blues"]);
  }
  put("};\nconst lgInfo =", rows);
  put("const TZS=", `for (let i = TEAMS.length; i--;) if (${JSON.stringify(off)}.includes(TEAMS[i][0])) TEAMS.splice(i, 1);\n` +
    `TEAMS.push(...${JSON.stringify(teams)});\n`);
  if (planned) put("]\n.filter((it) => it[0] !== \"golf\"",
    ADDED_SERIES.filter(([key]) => !js.includes(`["${key}", `)).map((s) => ", " + JSON.stringify([...s, true])).join(""));
  await serve(page, js);
};
const sorted = (o) => Object.fromEntries(Object.entries(o).map(([k, v]) => [k, [...v].sort()]));

test("each sport has its emoji in the chooser and in Live games, and a screen reader hears only its name", async ({ page, request }) => {
  await reset(request, { mode: 5, favs: NONE, live: ["nfl"], live_auto: false, livesp: "" });
  await openChooser(page);
  const EMOJI = { Football: "🏈", Basketball: "🏀", Baseball: "⚾", Hockey: "🏒", Soccer: "⚽", Volleyball: "🏐",
    Lacrosse: "🥍", Golf: "⛳", Racing: "🏎️", Fighting: "🥊" };
  const check = async (host) => {
    const rows = host.locator(".sports .xbtn");
    for (let i = 0; i < await rows.count(); i++) {
      const name = await rows.nth(i).locator(".xname span").textContent();
      await expect(rows.nth(i).locator(".emoji")).toHaveText(EMOJI[name.split(" ")[0]]);
      await expect(rows.nth(i)).toHaveAccessibleName(new RegExp("^" + name));
    }
    return rows.count();
  };
  expect(await check(page.locator("#tiles"))).toBeGreaterThan(5);
  await page.locator("#close").click();
  await openLive(page);
  await expect(page.locator("#liveMore .sports")).toHaveCount(1);
  await openMore(page);
  expect(await check(page.locator("#liveMore"))).toBeGreaterThan(7);
  await expect(sportRow(page.locator("#liveMore"), "Racing").locator(".emoji")).toBeVisible();
});

test("with no favorite the chooser opens on the sports, a sport on its leagues, a league on its teams", async ({ page, request }) => {
  // A game is on, and it still stays on the sports.
  await liveNow(page);
  await reset(request, { favs: NONE });
  await openChooser(page);
  const all = await leagues(request);
  await expect(page.locator("#favCount")).toHaveText("0 of 16 favorites");
  await expectTabs(page, ["now"]);
  await expect(page.locator(".tabs button.on:visible")).toHaveCount(0);
  const tiles = page.locator("#tiles");
  // Every league in the build once, a row for each sport that has one, none open.
  expect((await keysListed(tiles)).sort()).toEqual(all.map((l) => l.key).sort());
  await expect(tiles.locator(".xrow")).toHaveCount(sportsOf(all).length);
  await expect(tiles.locator(".xrow .xname span").first()).toHaveText("Football");
  await expect(tiles.locator(".chip:visible")).toHaveCount(0);
  // Each sport's leagues in small text, without the sport's name again.
  for (const l of all.filter((x) => x.games))
    await expect(tiles.locator(".xrow", { has: page.locator(`[data-lg="${l.key}"]`) }).locator("small"))
      .toContainText(l.name.replace(/( college) \w+$/, "$1"));
  await expect(sportRow(tiles, "Basketball").locator("small")).not.toContainText("basketball");
  await expect(sportRow(tiles, "Golf").locator("small")).toContainText("PGA Tour, LPGA, DP World Tour");

  await openRow(tiles, "Football");
  const football = sportRow(tiles, "Football");
  await expect(football.locator("small")).toBeHidden();
  await expect(football.locator(".chip:visible")).toContainText(["NFL", "College football"]);
  await football.getByRole("button", { name: "NFL", exact: true }).click();
  await expect(page.locator(".tabs button.on")).toHaveText("NFL");
  await expect(tiles.locator(".tile")).toHaveCount(32);
  await expectTabs(page, ["now", "nfl", "more"]);
  // Back to the sports the way they were left.
  await tabOf(page, "more").click();
  await expect(football.locator(".chip:visible")).toContainText(["NFL", "College football"]);
  await expect(page.locator(".tabs button.on")).toHaveText("More leagues");

  // Opened again with still no team picked: the sports, all shut.
  await page.locator("#close").click();
  await page.locator("#favAdd").click();
  await expectTabs(page, ["now"]);
  await expect(tiles.locator(".chip:visible")).toHaveCount(0);
  // On now is there to tap, with a way back.
  await tabOf(page, "now").click();
  await expect(tiles.locator(".side .n")).toHaveText(["Eagles", "Cowboys"]);
  await expectTabs(page, ["now", "more"]);
  await tabOf(page, "more").click();
  await expect(sportRow(tiles, "Football")).toBeVisible();
});

test("every way into the chooser starts on the sports with no favorite, a remote button's own team aside", async ({ page, request }) => {
  await reset(request, { mode: 4, favs: NONE, game: { s: "NOT_FOUND", l: "nfl" }, next: [] });
  await page.goto("/");
  await page.locator("#favStart").click();
  await expect(sportRow(page.locator("#tiles"), "Football")).toBeVisible();
  await reset(request, { favs: [{ ...DAL, btn: true }, {}, {}, {}] });
  await openChooser(page);
  await expect(sportRow(page.locator("#tiles"), "Football")).toBeVisible();
  await expectTabs(page, ["now"]);
});

test("with teams picked the tabs are the owner's leagues, and one opened from More leagues lasts until the chooser closes", async ({ page, request }) => {
  await reset(request, { favs: [TEX, DAL, {}, {}] });
  await openChooser(page);
  await expect(page.locator(".tabs button.on")).toHaveText("College football");
  await expect(page.locator(".tabs button:visible")).toHaveText(["On now", "NFL", "College football", "More leagues"]);
  const tiles = page.locator("#tiles");
  await tabOf(page, "more").click();
  expect((await keysListed(tiles)).sort()).toEqual((await leagues(request)).map((l) => l.key).sort());
  await openRow(tiles, "Hockey");
  await sportRow(tiles, "Hockey").getByRole("button", { name: "NHL", exact: true }).click();
  await expect(tiles.locator(".tile")).toHaveCount(32);
  await expectTabs(page, ["now", "nfl", "ncaa", "nhl", "more"]);
  // It stays while another tab is up, and goes when the chooser closes with no team in it.
  await tabOf(page, "nfl").click();
  await expectTabs(page, ["now", "nfl", "ncaa", "nhl", "more"]);
  await page.locator("#close").click();
  await page.locator("#favAdd").click();
  await expectTabs(page, ["now", "nfl", "ncaa", "more"]);

  // With a team in it, it stays for good.
  await tabOf(page, "more").click();
  await openRow(tiles, "Hockey");
  await sportRow(tiles, "Hockey").getByRole("button", { name: "NHL", exact: true }).click();
  await tiles.locator('[data-key="nhl:9"]').click();
  await expectSet(request, { favs: "ncaa:251,nfl:6,nhl:9" });
  await page.locator("#close").click();
  await page.reload();
  await page.locator("#favAdd").click();
  await expectTabs(page, ["now", "nfl", "ncaa", "nhl", "more"]);
  // Taking the last team out leaves the tab up until the chooser closes.
  await tabOf(page, "nhl").click();
  await tiles.locator('[data-key="nhl:9"]').click();
  await expect(tiles.locator('[data-key="nhl:9"]')).toHaveAttribute("aria-pressed", "false");
  await expectTabs(page, ["now", "nfl", "ncaa", "nhl", "more"]);
  await page.locator("#close").click();
  await page.locator("#favAdd").click();
  await expectTabs(page, ["now", "nfl", "ncaa", "more"]);
});

test("with teams picked the chooser still moves to On now when a game is live, unless a tab was picked", async ({ page, request }) => {
  let release;
  const held = new Promise((r) => { release = r; });
  await liveNow(page);
  await page.route("https://site.api.espn.com/apis/site/v2/sports/hockey/nhl/scoreboard*", async (route) => {
    await held;
    const side = (homeAway, id, abbr, name) => ({ homeAway, team: { id, abbreviation: abbr, shortDisplayName: name } });
    return route.fulfill({ json: { events: [{
      id: "401802001", date: "2026-10-11T23:00Z", status: { type: { state: "pre", shortDetail: "7:00 PM" } },
      competitions: [{ competitors: [side("home", "9", "DAL", "Stars"), side("away", "4", "CHI", "Blackhawks")] }],
    }] } });
  });
  await reset(request, { favs: [DAL, { l: "nhl", id: 9, abbr: "DAL", name: "Dallas Stars" }, {}, {}] });
  await openChooser(page);
  await expect(page.locator(".tabs button.on")).toHaveText("NFL");
  const tiles = page.locator("#tiles");
  await tabOf(page, "more").click();
  await openRow(tiles, "Hockey");
  await sportRow(tiles, "Hockey").getByRole("button", { name: "NHL", exact: true }).click();
  await expect(tiles.locator(".tile").first()).toBeVisible();
  await expect(tiles.locator(".game")).toHaveCount(0);
  release();
  // The NHL tab asked for its games after the chooser did, so it hears second:
  // with its game up, the chooser has had its chance to move to On now.
  await expect(tiles.locator(".game")).toHaveCount(1);
  await expect(page.locator(".tabs button.on")).toHaveText("NHL");
  await expect(tiles.locator(".game")).toContainText("Blackhawks");
  // Read by now, so the next one opens on it.
  await page.locator("#close").click();
  await page.locator("#favAdd").click();
  await expect(page.locator(".tabs button.on")).toHaveText("On now");
});

test("a league's finals are folded over its teams, and a team in one can still be followed", async ({ page, request }) => {
  await page.route("https://site.api.espn.com/apis/site/v2/sports/hockey/nhl/scoreboard*", (route) => {
    const side = (homeAway, id, abbr, name, score) => ({ homeAway, score, team: { id, abbreviation: abbr, shortDisplayName: name } });
    return route.fulfill({ json: { events: [{
      id: "401802002", date: "2026-10-11T23:00Z", status: { type: { state: "post", shortDetail: "Final" } },
      competitions: [{ competitors: [side("home", "9", "DAL", "Stars", "4"), side("away", "4", "CHI", "Blackhawks", "2")] }],
    }] } });
  });
  await reset(request, { favs: [{ l: "nhl", id: 25, abbr: "ANA", name: "Anaheim Ducks" }, {}, {}, {}] });
  await openChooser(page);
  await expect(page.locator(".tabs button.on")).toHaveText("NHL");
  const fold = page.locator("#tiles details.gfold"), stars = fold.getByRole("button", { name: /Stars/ });
  await expect(fold.locator("summary")).toContainText("(1)");
  await expect(stars).toBeHidden();
  await fold.locator("summary").click();
  await expect(stars).toContainText("4");
  await stars.click();
  await expect(stars).toHaveAttribute("aria-pressed", "true");
  await expect(page.locator("#tiles .tile[aria-pressed=true]", { hasText: "Stars" })).toHaveCount(1);
});

test("a golfer picked opens the chooser on the golfer's tour", async ({ page, request }) => {
  await reset(request, { favs: [{ l: "pga", id: 9478, name: "Scottie Scheffler", abbr: "Scheffler" }, {}, {}, {}] });
  await openChooser(page);
  await expect(page.locator(".tabs button.on")).toHaveText("PGA Tour");
  await expect(page.locator("#q")).toHaveAttribute("placeholder", "Search golfers");
  await expect(page.locator("#tiles .tile")).toContainText("Scottie Scheffler");
  // The box goes back to teams with the next tab, and with the next opening.
  await tabOf(page, "more").click();
  await expect(page.getByRole("searchbox", { name: "Search every team" })).toBeVisible();
  await expect(page.locator("#q")).toHaveAttribute("placeholder", "Search every team");
});

test("the search box finds a team in any league from every screen of the chooser", async ({ page, request }) => {
  await liveNow(page);
  const tiles = page.locator("#tiles");
  const q = page.locator("#q");
  const findsStars = async () => {
    await q.fill("dallas stars");
    await expect(tiles.locator(".tile .n")).toHaveText(["Dallas Stars"]);
    await expect(tiles.locator(".tile .a")).toHaveText("NHL · DAL");
    // Typed without its period, accent or apostrophe.
    for (const [typed, team] of [["st louis blues", "St. Louis Blues"], ["cf montreal", "CF Montréal"], ["hawaii rainbow wahine", "Hawai'i Rainbow Wahine"]]) {
      await q.fill(typed);
      await expect(tiles.locator(".tile .n")).toHaveText([team]);
    }
    await q.fill("");
  };
  await reset(request, { favs: NONE });
  await openChooser(page);
  // The first screen, the sports: an open row is as it was once the box is empty again.
  await openRow(tiles, "Soccer");
  await findsStars();
  await expect(sportRow(tiles, "Soccer").locator(".chip", { hasText: "MLS" })).toBeVisible();
  await expect(tiles.locator(".tile")).toHaveCount(0);
  // One picked from there brings its league's tab, and the way back to the sports.
  await q.fill("dallas stars");
  await tiles.locator(".tile").click();
  await expectSet(request, { favs: "nhl:9" });
  await expectTabs(page, ["now", "nhl", "more"]);
  await expect(page.locator(".tabs button.on")).toHaveText("More leagues");
  await expect(tiles.locator(".tile")).toHaveAttribute("aria-pressed", "true");

  // More leagues, a league and On now, with teams picked.
  await reset(request, { favs: [DAL, {}, {}, {}] });
  await openChooser(page);
  await expect(page.locator(".tabs button.on")).toHaveText("On now");
  await findsStars();
  await expect(tiles.locator(".side .n")).toHaveText(["Eagles", "Cowboys"]);
  // A name one game matches still finds the other teams with it, without the one playing twice.
  await q.fill("eagles");
  await expect(tiles.locator(".side .n")).toHaveText(["Eagles", "Cowboys"]);
  await expect(tiles.locator(".tile", { hasText: "Boston College Eagles" }).first()).toBeVisible();
  await expect(tiles.locator(".tile", { hasText: "Philadelphia Eagles" })).toHaveCount(0);
  await q.fill("");
  await tabOf(page, "nfl").click();
  await findsStars();
  await tabOf(page, "more").click();
  await findsStars();
  await expect(sportRow(tiles, "Football")).toBeVisible();
});

test("Live games shows the leagues that are on, and More leagues has every one by sport", async ({ page, request }) => {
  await reset(request, { mode: 5, live: ["nfl", "ncaa"], live_auto: false, livesp: "golf" });
  await openLive(page);
  const top = page.locator("#liveChips .chip:visible");
  const more = page.locator("#liveMore");
  await expect(top).toHaveText(["NFL", "College football", "Golf"]);
  await expect(more.locator(".chip:visible")).toHaveCount(0);
  const games = (await leagues(request)).filter((l) => l.games);
  const want = [...games.map((l) => l.key), "f1", "golf", "ufc"];
  const keys = await keysListed(more);
  expect(want.filter((k) => !keys.includes(k))).toEqual([]);
  expect(new Set(keys).size).toBe(keys.length);
  await expect(more.locator("small").first()).toHaveText("All " + keys.length + ", by sport");
  await openMore(page);
  // The ones that are on are marked there too.
  await openRow(more, "Football");
  await expect(more.locator('[data-lg="nfl"]')).toHaveAttribute("aria-pressed", "true");
  await openRow(more, "Hockey");
  await more.locator('[data-lg="nhl"]').click();
  await expectSet(request, { live: "nfl,ncaa,nhl" });
  await expect(top).toHaveText(["NFL", "College football", "NHL", "Golf"]);
  // F1, golf and the UFC are under their sports.
  await openRow(more, "Racing");
  await sportRow(more, "Racing").getByRole("button", { name: "F1", exact: true }).click();
  await expectSet(request, { livesp: "f1,golf" });
  await openRow(more, "Fighting");
  await sportRow(more, "Fighting").getByRole("button", { name: "UFC", exact: true }).click();
  await expectSet(request, { livesp: "f1,golf,ufc" });
  await openRow(more, "Golf");
  await sportRow(more, "Golf").getByRole("button", { name: "Golf", exact: true }).last().click();
  await expectSet(request, { livesp: "f1,ufc" });
  await expect(top).toHaveText(["NFL", "College football", "NHL", "F1", "UFC"]);
  // Turned off in the list, it leaves the top.
  await more.locator('[data-lg="nhl"]').click();
  await expectSet(request, { live: "nfl,ncaa" });
  await expect(top).toHaveText(["NFL", "College football", "F1", "UFC"]);
});

test("a league turned off on top stays there for a second tap, until its page closes", async ({ page, request }) => {
  await reset(request, { mode: 5, live: ["nfl", "mlb"], live_auto: false });
  await openLive(page);
  const top = page.locator("#liveChips .chip:visible");
  const nfl = page.locator('#liveChips [data-lg="nfl"]');
  await nfl.click();
  await expectSet(request, { live: "mlb" });
  await push(request);
  await expect(nfl).toHaveAttribute("aria-pressed", "false");
  await expect(nfl).toBeFocused();
  await expect(top).toHaveText(["NFL", "MLB"]);
  await nfl.click();
  await expectSet(request, { live: "mlb,nfl" });
  await expect(nfl).toHaveAttribute("aria-pressed", "true");
  await nfl.click();
  await expect(nfl).toHaveAttribute("aria-pressed", "false");
  // Closing the page forgets it.
  await page.locator("#row-teams-favorites").click();
  await page.locator("#row-teams-live").click();
  await expect(top).toHaveText(["MLB"]);
  // The last one can't go.
  await page.locator('#liveChips [data-lg="mlb"]').click();
  await expect(page.locator("#toast")).toHaveText("Pick at least one league");
  await expect(top).toHaveText(["MLB"]);
});

test("Live games on automatic: the favorites' leagues on top, or none of them with no favorite, and back again", async ({ page, request }) => {
  await reset(request, { mode: 5, favs: [DAL, {}, {}, {}] });
  await openLive(page);
  const top = page.locator("#liveChips .chip:visible");
  const more = page.locator("#liveMore");
  await expect(page.locator("#liveLg")).toHaveText("Leagues follow your favorites. Tap one to choose by hand.");
  await expect(top).toHaveText(["NFL"]);
  await expect(top).toHaveCSS("border-top-style", "dashed");
  await openMore(page);
  await openRow(more, "Baseball");
  await more.locator('[data-lg="mlb"]').click();
  await expectSet(request, { live: "nfl,mlb" });
  await expect(top).toHaveText(["NFL", "MLB"]);
  await expect(top.first()).toHaveCSS("border-top-style", "solid");
  await page.locator('#liveChips [data-lg="nfl"]').click();
  await expectSet(request, { live: "mlb" });
  await page.locator("#liveAuto").click();
  await expectSet(request, { live: "" });
  await expect(page.locator("#toast")).toHaveText("Leagues follow your favorites");
  await expect(top).toHaveText(["NFL"]);

  // No favorite: every league is on, so none is singled out on top, and the first tap picks that one.
  await reset(request, { mode: 5, favs: NONE, livesp: "ufc" });
  await page.reload();
  await expect(page.locator("#liveLg")).toHaveText(await noTeamText(request));
  await expect(top).toHaveText(["UFC"]);
  await openMore(page);
  await openRow(more, "Baseball");
  await expect(more.locator('[data-lg="mlb"]')).toHaveAttribute("aria-pressed", "true");
  await more.locator('[data-lg="mlb"]').click();
  await expectSet(request, { live: "mlb" });
  await expect(top).toHaveText(["MLB", "UFC"]);

  // Back to automatic has no favorites to follow, and says what it follows instead.
  await page.locator("#liveAuto").click();
  await expectSet(request, { live: "" });
  await expect(page.locator("#toast")).toHaveText("Back to a new panel's leagues until you add a team");
  await expect(page.locator("#liveLg")).toHaveText(await noTeamText(request));
  await expect(top).toHaveText(["UFC"]);
});

test("a golfer is no league to follow: every league, none singled out on top, and the first tap picks one", async ({ page, request }) => {
  await reset(request, { mode: 5, favs: [{ l: "pga", id: 9478, name: "Scottie Scheffler", abbr: "Scheffler" }, {}, {}, {}] });
  await openLive(page);
  const more = page.locator("#liveMore");
  await expect(page.locator("#liveLg")).toHaveText(await noTeamText(request));
  await expect(page.locator("#liveChips")).toBeHidden();
  await openMore(page);
  await openRow(more, "Hockey");
  await more.locator('[data-lg="nhl"]').click();
  await expectSet(request, { live: "nhl" });
});

test("a remote button's league leaves the chips as they are and says so", async ({ page, request }) => {
  await reset(request, { mode: 5, live: ["mlb"], live_auto: false, live_only: "nba", held: 2 });
  await openLive(page);
  await expect(page.locator("#liveLg")).toHaveText("Remote button 2: NBA games only, until you pick a mode, a playlist or another button.");
  await expect(page.locator("#liveChips .chip:visible")).toHaveText(["MLB"]);
});

test("firmware without F1, golf and the UFC in Live games has no row for them", async ({ page, request }) => {
  await reset(request, { mode: 5, live: ["mlb"], live_auto: false, livesp: null });
  await page.route("**/gameday/state*", async (route) => {
    const res = await route.fetch();
    const doc = await res.json();
    delete doc.livesp;
    await route.fulfill({ json: doc });
  });
  await openLive(page);
  await openMore(page);
  await expect(page.locator("#liveMore .xname span").first()).toHaveText("More leagues");
  expect(Object.keys(await listed(page.locator("#liveMore"))).filter((t) => ["Racing", "Golf", "Fighting"].includes(t))).toEqual([]);
});

// Two phones: the page keeps the lists it read when it opened (the mock tells
// it of no change) while the other phone saves its own. What is expected is
// the other phone's list with the one tap made to it, worked out by hand.
const otherPhone = (request, q) => request.post("/gameday/set?" + new URLSearchParams(q));
const deviceState = async (request) => (await request.get("/gameday/state")).json();
const favsNow = async (request) => (await deviceState(request)).favs.filter((f) => f.id).map((f) => f.l + ":" + f.id).join(",");

test("a team or golfer tapped in the chooser keeps the favorites another phone just changed", async ({ page, request }) => {
  await reset(request, { favs: [DAL, TEX, {}, {}] });
  await liveNow(page);
  await openChooser(page);
  // From More leagues: a sport, a league, a team.
  await tabOf(page, "more").click();
  await openRow(page.locator("#tiles"), "Baseball");
  await page.locator('#tiles .chip[data-lg="mlb"]').click();
  await otherPhone(request, { favs: "nfl:6,ncaa:251,nhl:9" });
  await page.locator('#tiles [data-key="mlb:10"]').click();
  await expect.poll(() => favsNow(request)).toBe("nfl:6,ncaa:251,nhl:9,mlb:10");
  // From the search box, on any screen.
  await otherPhone(request, { favs: "nfl:6,nhl:9,mlb:10" });
  await page.locator("#q").fill("green bay");
  await page.locator('#tiles [data-key="nfl:9"]').click();
  await expect.poll(() => favsNow(request)).toBe("nfl:6,nhl:9,mlb:10,nfl:9");
  // From a game on On now, and out again.
  await otherPhone(request, { favs: "nba:6,nfl:6,nhl:9,mlb:10,nfl:9" });
  await tabOf(page, "now").click();
  await page.locator("#tiles .side", { hasText: "PHI" }).click();
  await expect.poll(() => favsNow(request)).toBe("nba:6,nfl:6,nhl:9,mlb:10,nfl:9,nfl:21");
  await otherPhone(request, { favs: "nfl:21,nfl:6,mlb:10" });
  await page.locator("#tiles .side", { hasText: "DAL" }).click();
  await expect.poll(() => favsNow(request)).toBe("nfl:21,mlb:10");
});

test("a league tapped in Live games keeps the ones another phone just picked", async ({ page, request }) => {
  await reset(request, { mode: 5, live_auto: false, live: ["nfl", "nba"], livesp: "" });
  await page.goto("/#teams/live");
  const top = page.locator("#liveChips");
  const more = page.locator("#liveMore");
  await openMore(page);
  await openRow(more, "Baseball");
  const live = async () => (await deviceState(request)).live;
  await otherPhone(request, { live: ["nfl", "nba", "nhl"] });
  await more.locator('.chip[data-lg="mlb"]').click();
  await expect.poll(live).toEqual(expect.arrayContaining(["nfl", "nba", "nhl", "mlb"]));
  expect(await live()).toHaveLength(4);
  await expect(top.locator('.chip[data-lg="nhl"]')).toBeVisible();

  await otherPhone(request, { live: "nfl,nba,nhl,mlb,mls" });
  await top.locator('.chip[data-lg="nba"]').click();
  await expect.poll(async () => (await live()).slice().sort()).toEqual(["mlb", "mls", "nfl", "nhl"]);
  // The last one on is what the panel says, not this page.
  await otherPhone(request, { live: "nfl" });
  await top.locator('.chip[data-lg="nfl"]').click();
  await expect(page.locator("#toast")).toHaveText("Pick at least one league");
  expect(await live()).toEqual(["nfl"]);

  await otherPhone(request, { livesp: "f1" });
  await openRow(more, "Fighting");
  await more.locator('.chip[data-sp="ufc"]').click();
  await expect.poll(async () => (await deviceState(request)).livesp).toBe("f1,ufc");
});

test("the first league picked out of every one doesn't replace leagues another phone picked meanwhile", async ({ page, request }) => {
  await reset(request, { mode: 5, favs: NONE, live_auto: true });
  await page.goto("/#teams/live");
  await openMore(page);
  await openRow(page.locator("#liveMore"), "Hockey");
  await otherPhone(request, { live: "nfl" });
  await page.locator('#liveMore .chip[data-lg="nhl"]').click();
  await expect.poll(async () => (await deviceState(request)).live.slice().sort()).toEqual(["nfl", "nhl"]);
  await expect(page.locator("#liveAuto")).toBeVisible();
});

test("the chooser and Live games by keyboard: arrows over the tabs on show, focus kept, names for a screen reader", async ({ page, request }) => {
  await reset(request, { favs: NONE });
  await openChooser(page);
  await expect(page.getByRole("searchbox", { name: "Search every team" })).toBeFocused();
  const tabs = page.getByRole("tablist", { name: "Leagues" });
  // No tab is chosen on the first screen, and the Tab key still reaches On now, then the sports.
  await expect(tabs.locator('[tabindex="0"]')).toHaveText("On now");
  await page.keyboard.press("Tab");
  await expect(tabs.getByRole("tab", { name: "On now" })).toBeFocused();
  await page.keyboard.press("Tab");
  await expect(page.getByRole("button", { name: "Done" })).toBeFocused();
  await page.keyboard.press("Tab");
  const football = page.getByRole("tabpanel").getByRole("button", { name: /^Football/ });
  await expect(football).toBeFocused();
  await expect(football).toHaveAttribute("aria-expanded", "false");
  await page.keyboard.press("Enter");
  await expect(football).toHaveAttribute("aria-expanded", "true");
  await page.keyboard.press("Tab");
  const nfl = page.getByRole("group", { name: "Football" }).getByRole("button", { name: "NFL", exact: true });
  await expect(nfl).toBeFocused();
  // A state read redraws the page and leaves the list and its focus alone.
  await redraw(page, request, 101);
  await expect(nfl).toBeFocused();
  await page.keyboard.press("Enter");
  await expect(tabs.getByRole("tab", { name: "NFL" })).toBeFocused();
  await expect(tabs.getByRole("tab", { selected: true })).toHaveText("NFL");
  // The arrows skip the leagues with no tab on show.
  await page.keyboard.press("ArrowRight");
  await expect(tabs.getByRole("tab", { selected: true })).toHaveText("More leagues");
  await expect(tabs.getByRole("tab", { name: "More leagues" })).toBeFocused();
  await page.keyboard.press("ArrowRight");
  await expect(tabs.getByRole("tab", { selected: true })).toHaveText("On now");
  await page.keyboard.press("ArrowLeft");
  await expect(tabs.getByRole("tab", { selected: true })).toHaveText("More leagues");
  await page.keyboard.press("Home");
  await expect(tabs.getByRole("tab", { name: "On now" })).toBeFocused();
  await page.keyboard.press("End");
  await expect(tabs.locator('[tabindex="0"]')).toHaveText("More leagues");
  await page.keyboard.press("Escape");

  await reset(request, { mode: 5, live: ["mlb"], live_auto: false });
  await openLive(page);
  await expect(page.getByRole("group", { name: "Your leagues" }).getByRole("button")).toHaveText(["MLB"]);
  const more = page.getByRole("button", { name: /^More leagues/ });
  await more.press("Enter");
  await expect(more).toHaveAttribute("aria-expanded", "true");
  await page.getByRole("button", { name: /^Hockey/ }).press("Enter");
  const nhl = page.getByRole("group", { name: "Hockey" }).getByRole("button", { name: "NHL", exact: true });
  await nhl.press("Enter");
  await expectSet(request, { live: "mlb,nhl" });
  await redraw(page, request, 102);
  await expect(nhl).toBeFocused();
  await expect(nhl).toHaveAttribute("aria-pressed", "true");
});

// Built with the leagues in `off` switched off: they are nowhere in the chooser
// or in Live games, by row, chip, tab, count, name or search.
const expectOff = async (page, request, off, { words, team, live }) => {
  const all = await leagues(request);
  const left = all.filter((l) => !off.includes(l.key));
  await serve(page, switched("off", ...off));
  await reset(request, { favs: NONE, mode: 5, live: [live], live_auto: false, livesp: "" });
  await openChooser(page);
  const tiles = page.locator("#tiles");
  expect((await keysListed(tiles)).sort()).toEqual(left.map((l) => l.key).sort());
  await expect(tiles.locator(".xrow")).toHaveCount(sportsOf(left).length);
  expect(Object.values(await listed(tiles)).filter((names) => !names.length)).toEqual([]);
  // The tabs that aren't on show too.
  expect((await page.locator(".tabs button").evaluateAll((bs) => bs.map((b) => b.dataset.lg))).sort())
    .toEqual(["more", "now", ...left.map((l) => l.key)].sort());
  await page.locator("#q").fill(team);
  await expect(tiles.locator(".none")).toHaveText("No team matches");
  await page.locator("#q").fill("");
  for (const title of Object.keys(await listed(tiles))) await openRow(tiles, title);
  expect(await page.locator("#modal").evaluate((m) => m.textContent)).not.toMatch(words);
  await page.locator("#close").click();
  await openLive(page);
  const more = page.locator("#liveMore");
  await expect(more.locator(".sports")).toHaveCount(1);
  const want = [...left.filter((l) => l.games).map((l) => l.key), "f1", "golf", "ufc"];
  expect((await keysListed(more)).sort()).toEqual([...want].sort());
  await expect(more.locator("small").first()).toHaveText("All " + want.length + ", by sport");
  expect(Object.values(await listed(more)).filter((names) => !names.length)).toEqual([]);
  expect((await page.locator("#liveChips .chip").evaluateAll((cs) => cs.map((c) => c.dataset.lg || c.dataset.sp))).sort()).toEqual([...want].sort());
  expect(await page.locator("#liveCard").evaluate((m) => m.textContent)).not.toMatch(words);
  return { tiles, more };
};

test("one league switched off shows nowhere, and its sport keeps the others", async ({ page, request }) => {
  const { more } = await expectOff(page, request, ["nwsl"], { words: /NWSL/i, team: "orlando pride", live: "nfl" });
  expect((await listed(more)).Soccer).toEqual(expect.arrayContaining(["MLS", "Premier League"]));
});

test("a sport with every league switched off isn't there at all", async ({ page, request }) => {
  const off = (await leagues(request)).filter((l) => l.sport === "baseball").map((l) => l.key);
  await expectOff(page, request, [...new Set(["mlb", ...off])], { words: /MLB|baseball|softball|\u26be/i, team: "texas rangers", live: "nfl" });
});

test("a golf tour switched off isn't named when no golfer matches", async ({ page, request }) => {
  await page.route((url) => url.pathname.endsWith("/search"), (route) => route.fulfill({ json: { items: [] } }));
  await reset(request, { favs: [{ l: "pga", id: 9478, name: "Scottie Scheffler", abbr: "Scheffler" }, {}, {}, {}] });
  for (const [js, tours] of [[switched("on", "pga", "lpga", "eur"), "PGA Tour, LPGA or DP World Tour"], [switched("off", "eur"), "PGA Tour or LPGA"]]) {
    await serve(page, js);
    await openChooser(page);
    await page.locator("#q").fill("nobody");
    await expect(page.locator("#tiles .none")).toHaveText("No golfer on the " + tours + " matches");
  }
});

test("without volleyball or golf in the build neither has a row, a tab or a chip", async ({ page, request }) => {
  const all = await leagues(request);
  // Every volleyball league and golf tour.
  const off = all.filter((l) => ["volleyball", "golf"].includes(l.sport)).map((l) => l.key);
  await serveBuild(page, { off });
  await reset(request, { favs: NONE, mode: 5, live: ["mlb"], live_auto: false });
  await openChooser(page);
  const tiles = page.locator("#tiles");
  expect((await keysListed(tiles)).sort()).toEqual(all.map((l) => l.key).filter((k) => !off.includes(k)).sort());
  const rows = await listed(tiles);
  expect(Object.keys(rows)).not.toContain("Volleyball");
  expect(Object.keys(rows)).not.toContain("Golf");
  // No row, on the page or hidden in it, for a sport no build has yet, and none that's empty.
  expect(Object.values(rows).filter((names) => !names.length)).toEqual([]);
  expect(await page.locator("#modal").evaluate((m) => m.textContent)).not.toMatch(/olleyball|PGA|Golf|Racing|Fighting/);
  await page.locator("#close").click();
  await page.locator('.tabbar [data-tab="board"]').click();
  expect(await page.locator("#liveCard").evaluate((m) => m.textContent)).not.toMatch(/olleyball|PGA|Golf/);
  expect(Object.keys(await listed(page.locator("#liveMore")))).toEqual(expect.arrayContaining(["Football", "Racing", "Fighting"]));
});

// Text against what's behind it, as WCAG counts it.
const contrast = (loc) => loc.evaluate((n) => {
  const rgb = (c) => (c.match(/[\d.]+/g) || []).map(Number);
  const lum = (c) => c.slice(0, 3).map((v) => (v /= 255) <= 0.03928 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4)
    .reduce((a, v, i) => a + v * [0.2126, 0.7152, 0.0722][i], 0);
  let b = n;
  while (b && (rgb(getComputedStyle(b).backgroundColor)[3] ?? 1) < 1) b = b.parentElement;
  const [x, y] = [lum(rgb(getComputedStyle(n).color)), lum(rgb(getComputedStyle(b || document.body).backgroundColor))].sort((p, q) => q - p);
  return (x + 0.05) / (y + 0.05);
});
// Nothing wider than the box it's in, or than the screen.
const fits = async (page, box) => {
  expect(await page.evaluate(() => document.documentElement.scrollWidth - innerWidth)).toBeLessThanOrEqual(0);
  expect(await page.locator(box).evaluate((n) => {
    const edge = n.getBoundingClientRect().right + 0.5;
    return [...n.querySelectorAll("button, small")].filter((b) => b.offsetParent && b.getBoundingClientRect().right > edge).map((b) => b.textContent);
  })).toEqual([]);
};

for (const planned of [false, true]) for (const [width, height] of [[390, 844], [1280, 900]]) for (const colorScheme of ["dark", "light"]) {
  test(`the chooser and Live games hold ${planned ? "41 leagues" : "this build's leagues"}, ${width} px wide, ${colorScheme}`, async ({ page, request }) => {
    await page.setViewportSize({ width, height });
    await page.emulateMedia({ colorScheme });
    const tiles = page.locator("#tiles");
    const more = page.locator("#liveMore");
    if (planned) await serveBuild(page, { planned });
    await reset(request, { favs: NONE });
    await openChooser(page);
    const rows = await listed(tiles);
    if (planned) expect(sorted(rows)).toEqual(sorted(PLANNED));
    for (const name of Object.keys(rows)) await openRow(tiles, name);
    await expect(tiles.locator(".chip:visible")).toHaveCount(Object.values(rows).flat().length);
    await fits(page, "#modal .sheet");
    expect(await contrast(tiles.locator(".chip").first())).toBeGreaterThan(4.5);
    await openRow(tiles, "Soccer");
    expect(await contrast(sportRow(tiles, "Soccer").locator("small"))).toBeGreaterThan(4.5);
    if (planned) {
      await openRow(tiles, "Soccer");
      await tiles.getByRole("button", { name: "Women's Super League" }).click();
      await expect(tiles.locator(".tile .n")).toHaveText(["Women's Super League Reds", "Women's Super League Blues"]);
      await expectTabs(page, ["now", "wsl", "more"]);
      await page.locator("#q").fill("liga mx reds");
      await expect(tiles.locator(".tile .n")).toHaveText(["Liga MX Reds"]);
    }

    // A favorite in each of 15 leagues, the most the chooser opens with: the teams keep most of the screen.
    const keys = (await page.locator(".tabs button").evaluateAll((bs) => bs.map((b) => b.dataset.lg)))
      .filter((k) => !["now", "more"].includes(k)).slice(-15);
    // The first favorite is in the last of them.
    const first = keys[keys.length - 1];
    await reset(request, { favs: [...keys].reverse().map((l) => ({ l, id: 90001, abbr: "RED", name: "Reds" })) });
    await openChooser(page);
    await expectTabs(page, ["now", ...keys, "more"]);
    // The tab that's open shows, however far down the tabs it is.
    await expect(tabOf(page, first)).toHaveClass("on");
    await expect(tabOf(page, first)).toBeInViewport({ ratio: 0.9 });
    await fits(page, "#modal .sheet");
    expect((await page.locator(".tabs").boundingBox()).height).toBeLessThanOrEqual(height * 0.3 + 1);
    expect(await contrast(tabOf(page, "more"))).toBeGreaterThan(4.5);

    await reset(request, { mode: 5, live: ["nfl", "ncaa", "mcbb", "wcbb", "wcvb"], live_auto: false });
    await openLive(page);
    await fits(page, "#liveCard");
    await openMore(page);
    const live = await listed(more);
    if (planned) expect(sorted(live)).toEqual(sorted(PLANNED_LIVE));
    for (const name of Object.keys(live)) await openRow(more, name);
    await expect(more.locator(".chip:visible")).toHaveCount(Object.values(live).flat().length);
    await fits(page, "#liveCard");
    expect(await contrast(more.locator("small").first())).toBeGreaterThan(4.5);
  });
}

const chooserNote = (page) => page.locator("#tiles .none");

test("the chooser says when this device couldn't reach ESPN, and asks again at the next look", async ({ page, request }) => {
  await reset(request, { favs: [DAL, {}, {}, {}] });
  let down = true, reads = 0;
  await page.route("https://site.api.espn.com/**", (route) => {
    reads++;
    return down ? route.abort() : route.fulfill({ json: { events: [] } });
  });
  await openChooser(page);
  await page.locator('.tabs [data-lg="now"]').click();
  await expect(chooserNote(page)).toHaveText("This device couldn't reach ESPN. Try again in a moment.");
  // A league's own tab says it over its teams
  await page.locator('.tabs [data-lg="nfl"]').click();
  await expect(chooserNote(page)).toHaveText("This device couldn't reach ESPN. Try again in a moment.");
  await expect(page.locator('#tiles [data-key="nfl:6"]')).toBeVisible();
  // Typing on On now finds teams without asking ESPN again at each letter
  await page.locator('.tabs [data-lg="now"]').click();
  await expect(chooserNote(page)).toHaveText("This device couldn't reach ESPN. Try again in a moment.");
  let before = reads;
  await page.locator("#q").pressSequentially("cowb");
  await expect(page.locator('#tiles [data-key="nfl:6"]')).toBeVisible();
  expect(reads).toBe(before);
  await page.locator("#q").fill("");
  // Nothing read, so nothing kept: ESPN is back at the next look
  down = false;
  before = reads;
  await page.locator('.tabs [data-lg="nfl"]').click();
  await expect(page.locator('#tiles [data-key="nfl:6"]')).toBeVisible();
  await page.locator('.tabs [data-lg="now"]').click();
  await expect(chooserNote(page)).toHaveText("No games today");
  expect(reads).toBeGreaterThan(before);
});

test("the chooser names the leagues ESPN gave no games for, on their own tabs and on a reopen too", async ({ page, request }) => {
  await reset(request, { favs: [DAL, {}, {}, {}], live: ["nfl", "nba", "nhl"], live_auto: false });
  await liveNow(page);
  let reads = 0;
  for (const lg of ["basketball/nba", "hockey/nhl"]) {
    await page.route(`https://site.api.espn.com/apis/site/v2/sports/${lg}/scoreboard*`, (route) => {
      reads++;
      return route.fulfill({ status: 503, body: "" });
    });
  }
  const line = "Couldn't load NBA, NHL. Try again in a moment.";
  await openChooser(page);
  await page.locator('.tabs [data-lg="now"]').click();
  await expect(chooserNote(page)).toHaveText(line);
  await expect(page.locator("#tiles .game")).not.toHaveCount(0);
  // Closed and opened inside the minute the list is kept: the names are kept with it
  await page.locator("#close").click();
  await page.locator("#favAdd").click();
  await page.locator('.tabs [data-lg="now"]').click();
  await expect(chooserNote(page)).toHaveText(line);
  expect(reads).toBe(2);
  // A league that loaded says nothing; one that didn't names itself
  await page.locator('.tabs [data-lg="nfl"]').click();
  await expect(page.locator("#tiles .game")).not.toHaveCount(0);
  await expect(chooserNote(page)).toHaveCount(0);
  await page.locator('.tabs [data-lg="more"]').click();
  await page.locator("#tiles").getByRole("button", { name: /Hockey/ }).click();
  await page.locator('#tiles [data-lg="nhl"]').click();
  await expect(chooserNote(page)).toHaveText("Couldn't load NHL. Try again in a moment.");
});

// Setup, playlists and On now go by sport too. Each with this build's leagues and with every planned one.
const gamesListed = (planned, all) => (planned ? Object.entries(PLANNED).filter(([k]) => k !== "Golf").flatMap(([, names]) => names)
  : all.filter((l) => l.games).map((l) => l.name));
for (const planned of [false, true]) {
  const which = planned ? "41 leagues" : "this build's leagues";

  test(`setup's What you watch is the list of sports, with the leagues that are on named, ${which}`, async ({ page, request }) => {
    await page.setViewportSize({ width: 390, height: 844 });
    if (planned) await serveBuild(page, { planned });
    await reset(request, { setup: false, favs: NONE, next: [] });
    await page.goto("/");
    await page.getByRole("button", { name: /^Make it yours/ }).click();
    await page.locator("#wizSkip").click();
    await expect(page.locator("#wizTitle")).toHaveText("What you watch");
    const body = page.locator("#wizBody");
    const names = gamesListed(planned, await leagues(request));
    // Before an answer: the chooser's sports in its order, all shut, no league a button of its own.
    expect(Object.values(await listed(body)).flat().sort()).toEqual([...names].sort());
    await expect(body.locator(".xname span").first()).toHaveText("Football");
    await expect(sportRow(body, "Football").locator(".emoji")).toHaveText("🏈");
    await expect(body.locator(".chip:visible")).toHaveCount(0);
    // What the panel shows now is named: with nothing picked, not a league it doesn't read.
    await expect(sportRow(body, "Football").locator("small")).toHaveText(planned ? "NFL, College football" : /^NFL, College football/);
    if (planned) await expect(sportRow(body, "Lacrosse").locator("small")).toHaveText("Off");

    // Pro: only its leagues, all on, no row for a sport with none.
    await page.getByRole("radio", { name: "Pro", exact: true }).click();
    const pro = await listed(body);
    // serveBuild's made-up leagues all count as pro.
    if (!planned) expect(Object.keys(pro)).not.toContain("Volleyball");
    expect(pro.Basketball).toEqual(expect.arrayContaining(["NBA", "WNBA"]));
    expect(pro.Basketball).not.toContain("Men's college basketball");
    await expect(body.locator('.chip[aria-pressed="false"]')).toHaveCount(0);
    await expect.poll(async () => ((await sets(request)).pop().live || "").split(",").length).toBe(Object.values(pro).flat().length);

    // Leaving one out: the row stays open with the focus on it, then names what's left.
    await openRow(body, "Basketball");
    const wnba = body.locator('[data-lg="wnba"]');
    await wnba.click();
    await expect.poll(async () => (await sets(request)).pop().live.split(",").includes("wnba")).toBe(false);
    await expect(wnba).toHaveAttribute("aria-pressed", "false");
    await expect(wnba).toBeFocused();
    await expect(wnba).toBeVisible();
    await openRow(body, "Basketball");
    await expect(sportRow(body, "Basketball").locator("small")).toContainText("NBA");
    await expect(sportRow(body, "Basketball").locator("small")).not.toContainText("WNBA");
    await openRow(body, "Hockey");
    for (const chip of await sportRow(body, "Hockey").locator(".chip").all()) await chip.click();
    await openRow(body, "Hockey");
    await expect(sportRow(body, "Hockey").locator("small")).toHaveText("Off");
    await fits(page, "#wizBody");
  });

  test(`a league tapped before setup's Pro, College or Both answers Both, ${which}`, async ({ page, request }) => {
    if (planned) await serveBuild(page, { planned });
    await reset(request, { setup: false, favs: NONE, next: [] });
    const on = (await (await request.get("/gameday/state")).json()).live;
    await page.goto("/");
    await page.getByRole("button", { name: /^Make it yours/ }).click();
    await page.locator("#wizSkip").click();
    const body = page.locator("#wizBody");
    await openRow(body, "Hockey");
    await body.locator('[data-lg="nhl"]').click();
    await expect(page.getByRole("radio", { name: "Both" })).toHaveAttribute("aria-checked", "true");
    await expect(body.locator('[data-lg="nhl"]')).toHaveAttribute("aria-pressed", "false");
    // The leagues that were on, without that one.
    await expect.poll(async () => ((await sets(request)).pop().live || "").split(",").sort()).toEqual(on.filter((k) => k !== "nhl").sort());
  });

  test(`a playlist shows its leagues on top and the sports under More leagues, ${which}`, async ({ page, request }) => {
    await page.setViewportSize({ width: 390, height: 844 });
    if (planned) await serveBuild(page, { planned });
    await reset(request, { favs: [DAL, {}, {}, {}], lists: [{ n: "Sunday", f: [0], lg: ["nfl"] }, { n: "Winter", f: [] }] });
    await page.goto("/#teams/playlists");
    const sunday = page.getByRole("group", { name: "Sports in Sunday" });
    const winter = page.getByRole("group", { name: "Sports in Winter" });
    await expect(sunday.locator(".chip:visible")).toHaveText(["NFL"]);
    await expect(winter.locator(".chip:visible")).toHaveCount(0);
    const names = gamesListed(planned, await leagues(request));
    expect(Object.values(await listed(sunday)).flat().sort()).toEqual([...names].sort());
    const more = sunday.getByRole("button", { name: /^More leagues/ });
    await expect(more.locator("small")).toHaveText("All " + names.length + ", by sport");
    await more.click();
    await expect(sportRow(sunday, "Football").locator("small")).toHaveText("NFL");
    await expect(sportRow(sunday, "Hockey").locator("small")).toHaveText("Off");

    // Each tap redraws the card: what was open stays open, the focus stays on the league.
    await openRow(sunday, "Hockey");
    const nhl = sunday.locator('.sports [data-lg="nhl"]');
    await nhl.click();
    const saved = async () => (await (await request.get("/gameday/state")).json()).lists.map((l) => (l.lg || []).join());
    await expect.poll(saved).toEqual(["nfl,nhl", ""]);
    await expect(sunday.locator(".ptop .chip")).toHaveText(["NFL", "NHL"]);
    await expect(nhl).toBeVisible();
    await expect(nhl).toBeFocused();
    await expect(winter.getByRole("button", { name: /^More leagues/ })).toHaveAttribute("aria-expanded", "false");
    // Turned off on top, it stays there for a second tap.
    const nfl = sunday.locator('.ptop [data-lg="nfl"]');
    await nfl.click();
    await expect.poll(saved).toEqual(["nhl", ""]);
    await expect(nfl).toHaveAttribute("aria-pressed", "false");
    await expect(nfl).toBeFocused();
    await nfl.click();
    await expect(nfl).toHaveAttribute("aria-pressed", "true");
    // Turned off in the list, it leaves the top.
    await nhl.click();
    await expect(sunday.locator(".ptop .chip")).toHaveText(["NFL"]);
    await fits(page, "#listCtls");
    // Turned off on top, it goes once Playlists closes.
    await nfl.click();
    await expect(nfl).toHaveAttribute("aria-pressed", "false");
    await page.goto("/#board");
    await page.goto("/#teams/playlists");
    await expect(sunday.locator(".ptop .chip")).toHaveCount(0);
    await expect.poll(saved).toEqual(["", ""]);
  });

  test(`On now reads the leagues followed, and the rest when asked, ${which}`, async ({ page, request }) => {
    if (planned) await serveBuild(page, { planned });
    const reads = [];
    page.on("request", (r) => {
      const m = r.url().match(/\/sports\/(.+)\/scoreboard\?/);
      if (m) reads.push(m[1]);
    });
    await liveNow(page);
    await page.route("https://site.api.espn.com/apis/site/v2/sports/hockey/nhl/scoreboard*", (route) => {
      const side = (homeAway, id, abbr, name) => ({ homeAway, team: { id, abbreviation: abbr, shortDisplayName: name } });
      return route.fulfill({ json: { events: [{
        id: "401802001", date: "2026-10-11T23:00Z", status: { type: { state: "pre", shortDetail: "7:00 PM" } },
        competitions: [{ competitors: [side("home", "9", "DAL", "Stars"), side("away", "4", "CHI", "Blackhawks")] }],
      }] } });
    });
    const all = gamesListed(planned, await leagues(request)).length;
    await reset(request, { favs: [DAL, TEX, {}, {}] });
    await openChooser(page);
    const tiles = page.locator("#tiles");
    await expect(page.locator(".tabs button.on")).toHaveText("On now");
    await expect(tiles.locator(".gwhich span")).toHaveText("Games in NFL and college football");
    await expect(tiles.locator(".side .n")).toHaveText(["Eagles", "Cowboys"]);
    expect([...reads].sort()).toEqual(["football/college-football", "football/nfl"]);
    // A league's own tab reads that league, and no other.
    await tabOf(page, "more").click();
    await openRow(tiles, "Hockey");
    await tiles.locator('[data-lg="nhl"]').click();
    await expect(tiles.locator(".game")).toContainText("Blackhawks");
    expect(reads.slice(2)).toEqual(["hockey/nhl"]);
    // Asked for: each of the others once, and nothing read twice.
    await tabOf(page, "now").click();
    await tiles.getByRole("button", { name: "Show every league" }).click();
    await expect(tiles.locator(".side .n")).toHaveText(["Eagles", "Cowboys", "Blackhawks", "Stars"]);
    await expect(tiles.locator(".gwhich")).toHaveCount(0);
    await expect(tabOf(page, "now")).toBeFocused();
    expect(reads).toHaveLength(all);
    expect(new Set(reads).size).toBe(all);
    test.info().annotations.push({ type: "reads", description: `2 on opening, ${all} for every league` });
    // The next opening is back to the leagues followed.
    await page.locator("#close").click();
    await page.locator("#favAdd").click();
    await expect(tiles.locator(".side .n")).toHaveText(["Eagles", "Cowboys"]);
    await expect(tiles.locator(".gwhich")).toBeVisible();
    expect(reads).toHaveLength(all);
  });

  test(`with nothing picked On now reads, and Live games names, only what the panel reads, ${which}`, async ({ page, request }) => {
    if (planned) await serveBuild(page, { planned });
    const reads = new Set();
    page.on("request", (r) => { if (/\/scoreboard\?/.test(r.url())) reads.add(r.url()); });
    const all = gamesListed(planned, await leagues(request)).length;
    // A panel that reads 13 leagues with nothing picked, however many this build has.
    const thirteen = ["nfl", "ncaa", "mlb", "mls", "epl", "nwsl", "nba", "wnba", "mcbb", "wcbb", "nhl", "wcvb", "mchk"];
    await page.route("**/gameday/state*", async (route) => {
      const doc = await (await route.fetch()).json();
      await route.fulfill({ json: { ...doc, live: thirteen } });
    });
    await reset(request, { mode: 5, favs: NONE });
    await page.goto("/");
    const some = all > 13;
    await expect(page.locator("#liveLg")).toHaveText((some ? "13 of " + all + " leagues" : "Every league") +
      " until you add a team. Pick one under More leagues to follow only that league.");
    await openChooser(page);
    expect(reads.size).toBe(0);
    await tabOf(page, "now").click();
    const tiles = page.locator("#tiles");
    await expect(tiles.locator(".none")).toHaveText("No games today");
    expect(reads.size).toBe(13);
    if (some) await expect(tiles.locator(".gwhich span")).toHaveText("Games in 13 of " + all + " leagues");
    else await expect(tiles.locator(".gwhich")).toHaveCount(0);
    // Setup's last screen counts them the same way.
    await reset(request, { setup: false, mode: 5, favs: NONE, next: [] });
    await page.goto("about:blank");
    await page.goto("/");
    await page.getByRole("button", { name: /^Make it yours/ }).click();
    const title = page.locator("#wizTitle");
    for (const at of ["Where is this scoreboard?", "What you watch", "Where's home?", "Brightness", "Between games", "Big moments"]) {
      await expect(title).toHaveText(at);
      await page.locator("#wizSkip").click();
    }
    await expect(page.locator("#wizSays")).toContainText("Showing live games from " + (some ? "13 of " + all + " leagues." : "every league."));
  });
}
