// The device page's home teams lookup (homeMetro and homeColleges in
// firmware/web/app.js) against tests/fixtures/home_cases.json, the cases
// scripts/build_home_teams.py and both phone apps run too.
const fs = require("fs");
const path = require("path");
const base = require("@playwright/test");
const ways = require("./ways");
const { expect } = base;

const test = base.test.extend({
  page: async ({ page, baseURL }, use) => {
    ways.patch(page.locator("body"));
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    await page.route(
      (url) => url.origin !== new URL(baseURL).origin,
      (route) => route.fulfill({ status: 404, body: "" }),
    );
    await page.route("https://site.api.espn.com/**", (route) => route.fulfill({ json: { events: [] } }));
    await use(page);
    expect(errors, "uncaught errors on the page").toEqual([]);
  },
});

const cases = JSON.parse(fs.readFileSync(path.join(__dirname, "..", "fixtures", "home_cases.json"), "utf8"));

test("the page bundles the whole home teams table", async ({ page, request }) => {
  await request.post("/_reset", { data: {} });
  await page.goto("/");
  const table = JSON.parse(fs.readFileSync(path.join(__dirname, "..", "..", "firmware", "web", "home_teams.json"), "utf8"));
  delete table.about;
  expect(await page.evaluate(() => HOME)).toEqual(table);
});

test("nearest metro: every case in home_cases.json", async ({ page, request }) => {
  await request.post("/_reset", { data: {} });
  await page.goto("/");
  expect(cases.metros.length).toBeGreaterThan(10);
  for (const c of cases.metros) {
    const got = await page.evaluate(([lat, lon]) => {
      const m = homeMetro(lat, lon);
      return m ? { metro: m.name, teams: m.teams.slice().sort() } : { metro: null, teams: [] };
    }, [c.lat, c.lon]);
    expect(got, c.city).toEqual({ metro: c.metro, teams: c.teams.slice().sort() });
  }
});

test("a state's colleges: every case in home_cases.json", async ({ page, request }) => {
  await request.post("/_reset", { data: {} });
  await page.goto("/");
  expect(cases.states.length).toBeGreaterThan(5);
  for (const c of cases.states) {
    const s = await page.evaluate((st) => homeColleges(st), c.state);
    expect(s ? s.code : null, JSON.stringify(c.state)).toBe(c.code);
    if (!s) continue;
    const refs = s.colleges.flatMap((x) => x.teams);
    for (const want of c.includes || []) expect(refs, `${c.state} has ${want}`).toContain(want);
    const plays = s.colleges.map((x) => x.teams.some((t) => t.startsWith("ncaa:")));
    expect(plays, `${c.state}: football schools first`).toEqual(plays.slice().sort((a, b) => b - a));
    if (c.football) {
      const football = refs.filter((t) => t.startsWith("ncaa:")).map((t) => Number(t.slice(5)));
      expect(football.sort((a, b) => a - b), `${c.state} football schools`).toEqual(c.football.slice().sort((a, b) => a - b));
    }
    if (c.school) {
      const schools = s.colleges.map((x) => x.teams.slice().sort().join(","));
      expect(schools, `${c.state} has one school with ${c.school}`).toContain(c.school.slice().sort().join(","));
    }
  }
});
