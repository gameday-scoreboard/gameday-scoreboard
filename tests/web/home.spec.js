// The device page's home teams lookup (homeMetro and homeColleges in
// firmware/web/app.js) against tests/fixtures/home_cases.json, the cases
// scripts/build_home_teams.py and both phone apps run too.
const fs = require("fs");
const path = require("path");
const base = require("@playwright/test");
const { expect } = base;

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
    expect(errors, "uncaught errors on the page").toEqual([]);
  },
});

const cases = JSON.parse(fs.readFileSync(path.join(__dirname, "..", "fixtures", "home_cases.json"), "utf8"));
// Only the leagues a case names and this build has count, as in build_home_teams.py.
const league = (ref) => ref.split(":")[0];
const named = new Set([...cases.metros, ...cases.states]
  .flatMap((c) => [...(c.teams || []), ...(c.includes || []), ...(c.school || [])]).map(league));
const seenBy = async (request) => {
  const on = new Set((await (await request.get("/_leagues")).json()).map((l) => l.key));
  return (refs) => refs.filter((ref) => named.has(league(ref)) && on.has(league(ref))).sort();
};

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
  const seen = await seenBy(request);
  for (const c of cases.metros) {
    const got = await page.evaluate(([lat, lon]) => {
      const m = homeMetro(lat, lon);
      return m ? { metro: m.name, teams: m.teams } : { metro: null, teams: [] };
    }, [c.lat, c.lon]);
    expect({ ...got, teams: seen(got.teams) }, c.city).toEqual({ metro: c.metro, teams: seen(c.teams) });
    if (c.first && seen([c.first]).length) expect(got.teams[0], c.city).toBe(c.first);
  }
});

test("a state's colleges: every case in home_cases.json", async ({ page, request }) => {
  await request.post("/_reset", { data: {} });
  await page.goto("/");
  expect(cases.states.length).toBeGreaterThan(5);
  const seen = await seenBy(request);
  for (const c of cases.states) {
    const s = await page.evaluate((st) => homeColleges(st), c.state);
    expect(s ? s.code : null, JSON.stringify(c.state)).toBe(c.code);
    if (!s) continue;
    const refs = s.colleges.flatMap((x) => x.teams);
    for (const want of seen(c.includes || [])) expect(refs, `${c.state} has ${want}`).toContain(want);
    const plays = s.colleges.map((x) => x.teams.some((t) => t.startsWith("ncaa:")));
    expect(plays, `${c.state}: football schools first`).toEqual(plays.slice().sort((a, b) => b - a));
    if (c.football) {
      const football = refs.filter((t) => t.startsWith("ncaa:")).map((t) => Number(t.slice(5)));
      expect(football.sort((a, b) => a - b), `${c.state} football schools`).toEqual(c.football.slice().sort((a, b) => a - b));
    }
    if (c.school) {
      const schools = s.colleges.map((x) => seen(x.teams).join(","));
      expect(schools, `${c.state} has one school with ${c.school}`).toContain(seen(c.school).join(","));
    }
  }
});
