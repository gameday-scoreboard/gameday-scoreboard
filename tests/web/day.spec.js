// The page's own ways around: the panel's day on Home, a page for each part
// of it, the sections, Back, search and the addresses. What each setting does
// is in page.spec.js.
const base = require("./places");
const { expect } = require("@playwright/test");

const test = base.test.extend({
  page: async ({ page, baseURL }, use) => {
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    await page.route((url) => url.origin !== new URL(baseURL).origin, (route) => route.fulfill({ status: 404, body: "" }));
    await page.route("https://site.api.espn.com/**", (route) => route.fulfill({ json: { events: [] } }));
    await use(page);
    expect(errors, "uncaught errors on the page").toEqual([]);
  },
});
const reset = (request, state = {}, more = {}) => request.post("/_reset", { data: { state, ...more } });
const sets = async (request) => (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/set" && !("walk" in p.q)).map((p) => p.q);
const PHONE = { width: 390, height: 844 };
const part = (page, name) => page.locator("#day").getByRole("button", { name: new RegExp("^" + name) });
const section = (page, name) => page.locator(".sech button:visible", { hasText: name });
const at = (page) => new URL(page.url()).hash;
// How many pixels of a canvas are lit
const lit = (cv) => cv.evaluate((n) => { const d = n.getContext("2d").getImageData(0, 0, n.width, n.height).data; let k = 0; for (let i = 0; i < d.length; i += 4) if (d[i] + d[i + 1] + d[i + 2] > 60) k++; return k; });

test("Home tells the panel's day: five parts in order, each with a picture and what it's set to", async ({ page, request }) => {
  await page.setViewportSize(PHONE);
  await reset(request, { night: true, nightstart: "22:00", nightend: "07:00", nightscreen: false, wake: true, wakelead: 30, celebrate: 0 });
  await page.goto("/");
  const day = page.locator("#day");
  await expect(day.locator(".motxt > b")).toHaveText(["Before a game", "During a game", "After the game", "Between games", "At night"]);
  await expect(day.locator('[data-mo="before"] .mosay')).toHaveText("The panel turns on 30 minutes before, and your game goes up 15 minutes before it starts.");
  await expect(day.locator('[data-mo="game"] .mosay')).toHaveText("One game at a time, no celebrations.");
  await expect(day.locator('[data-mo="night"] .mosay')).toHaveText("It goes dark from 10 PM to 7 AM.");
  await expect(day.locator('[data-mo="night"] .mochip b')).toHaveText("10 PM to 7 AM, dark");
  for (const k of ["before", "game", "after", "between"]) expect(await lit(day.locator(`.mopic[data-mo="${k}"]`)), k).toBeGreaterThan(50);
});

test("the part of the day the panel is in is marked Now", async ({ page, request }) => {
  const now = page.locator("#day em:visible");
  const inPart = async (state, name) => {
    await reset(request, state);
    await page.goto("about:blank");
    await page.goto("/");
    await expect(now).toHaveCount(1);
    await expect(page.locator("#day .mo.now .motxt > b")).toHaveText(name);
  };
  await inPart({}, "Between games");
  await inPart({ locked: true, game: { s: "IN", l: "nfl", ta: "DAL", ti: 6, oa: "PHI", oi: 21, ts: 7, os: 3, p: 1, c: "8:12 - 2nd" } }, "During a game");
  await inPart({ night: true, night_now: "off" }, "At night");
});

test("a part of the day opens its page, a section opens in place, and Back goes back a step at a time", async ({ page, request }) => {
  await page.setViewportSize(PHONE);
  await reset(request);
  await page.goto("/");
  await part(page, "During a game").click();
  await expect(page.getByRole("heading", { name: "During a game" })).toBeFocused();
  expect(at(page)).toBe("#game");
  await section(page, "Celebrations").click();
  expect(at(page)).toBe("#game/celebrate");
  await expect(section(page, "Celebrations")).toHaveAttribute("aria-expanded", "true");
  await expect(page.locator("#cap-game")).toHaveText("The full show for a score");
  // Another one takes its place, so Back still closes in one step
  await section(page, "Team records").click();
  await expect(section(page, "Celebrations")).toHaveAttribute("aria-expanded", "false");
  await page.goBack();
  expect(at(page)).toBe("#game");
  await expect(section(page, "Team records")).toHaveAttribute("aria-expanded", "false");
  await page.goBack();
  expect(at(page)).toBe("");
  await expect(part(page, "During a game")).toBeFocused();
});

test("the picture follows the setting under it", async ({ page, request }) => {
  await page.setViewportSize(PHONE);
  await reset(request);
  await page.goto("/#game/celebrate");
  await expect(page.locator("#cap-game")).toHaveText("The full show for a score");
  await page.getByRole("group", { name: "Celebrations" }).getByRole("button", { name: "Off" }).click();
  await expect.poll(() => sets(request)).toContainEqual({ celebrate: "0" });
  await expect(page.locator("#cap-game")).toHaveText("No celebration, only the new score");
  await expect(page.locator("#v-celebrate")).toHaveText("Off");
  // It stays in view above the settings
  await page.mouse.wheel(0, 600);
  await expect(page.locator('[data-stage="game"]')).toBeInViewport();
});

test("a value on Home goes straight to its setting", async ({ page, request }) => {
  await page.setViewportSize(PHONE);
  await reset(request);
  await page.goto("/");
  await page.getByRole("button", { name: /^Celebrations/ }).click();
  expect(at(page)).toBe("#game/celebrate");
  await expect(page.locator("#celebrateTry, #celebTry").first()).toBeVisible();
  await page.goBack();
  expect(at(page)).toBe("");
});

test("find a setting: by what an owner calls it, with its value, and it opens there", async ({ page, request }) => {
  await page.setViewportSize(PHONE);
  await reset(request, { night: true, nightstart: "22:00", nightend: "07:00" });
  await page.goto("/");
  await expect(page.locator("#day .mosay").first()).not.toBeEmpty();
  for (const [words, name, hash] of [["dark", "Night schedule", "#night/night"], ["photo", "Your pictures", "#between/pictures"], ["touchdown", "Celebrations", "#game/celebrate"],
    ["no scores", "Why no scores?", "#panel/check"], ["wifi password", "Wi-Fi", "#panel/wifi"], ["zip", "Weather", "#screens/weather"]]) {
    await page.getByRole("button", { name: "Find a setting" }).click();
    await page.getByRole("searchbox", { name: "Find a setting" }).fill(words);
    await page.locator(".findhit", { hasText: name }).first().click();
    await expect(page.locator("#find")).toBeHidden();
    expect(at(page), words).toBe(hash);
  }
  await page.getByRole("button", { name: "Find a setting" }).click();
  await page.getByRole("searchbox").fill("night sched");
  await expect(page.locator(".findhit").first()).toHaveText(/Night schedule.*At night.*10 PM to 7 AM/);
  await page.getByRole("searchbox").fill("zzz");
  await expect(page.locator("#findList")).toHaveText("Nothing by that name. Try another word.");
  await page.keyboard.press("Escape");
  await expect(page.getByRole("button", { name: "Find a setting" })).toBeFocused();
});

test("the addresses from before open the right thing", async ({ page, request }) => {
  await reset(request);
  for (const [was, now, shows] of [["display", "", "#day"], ["customize", "", "#day"], ["board", "", "#day"], ["device", "#panel", "#pane-panel"], ["teams", "#teams", "#pane-teams"],
    ["pictures", "#between/pictures", "#picCard"], ["nothing-like-it", "", "#day"]]) {
    await page.goto("about:blank");
    await page.goto("/#" + was);
    await expect(page.locator(shows)).toBeVisible();
    expect(at(page), was).toBe(now);
  }
});

test("the live picture is on Home on a phone, and beside every page on a computer", async ({ page, request }) => {
  await reset(request);
  await page.setViewportSize(PHONE);
  await page.goto("/#panel");
  await expect(page.locator("#board")).toBeHidden();
  await page.setViewportSize({ width: 1280, height: 900 });
  await expect(page.locator("#board")).toBeInViewport();
  await page.goto("/#night");
  await expect(page.locator("#board")).toBeInViewport();
});

test("no page scrolls sideways, on the smallest phone to a computer", async ({ page, request }) => {
  await reset(request, { town: "Coppell, TX", msg: "Hello" });
  for (const width of [320, 360, 390, 820, 1280]) {
    await page.setViewportSize({ width, height: 800 });
    for (const p of ["home", "before/wake", "game/games", "after/then", "between/turns", "night", "screens/flights", "teams", "panel/check"]) {
      await base.goTo(page.url() === "about:blank" ? (await page.goto("/"), page) : page, p);
      expect(await page.evaluate(() => document.documentElement.scrollWidth - innerWidth), width + " " + p).toBeLessThanOrEqual(0);
    }
  }
});

test("firmware without a setting leaves no row, and a part of the day with none leaves no hole", async ({ page, request }) => {
  await reset(request, { night: null, nightstart: null, nightend: null, wake: null, after: null, cards: null, msg: null, cdname: null });
  await page.goto("/");
  await expect(page.locator("#day .mo:visible .motxt > b")).not.toHaveText(["At night"]);
  await expect(page.locator('#day .mo[data-mo="night"]')).toBeHidden();
  await page.goto("/#before");
  await expect(section(page, "Switch to the game")).toBeVisible();
  await expect(section(page, "Turn on for the game")).toHaveCount(0);
});

test("why there are no scores: each step says whether it works, and trouble shows on Home", async ({ page, request }) => {
  await reset(request);
  await page.goto("/#panel/check");
  const step = (name) => page.locator("#checkList li").filter({ has: page.locator("b", { hasText: name }) });
  await expect(step("ESPN")).toContainText("Working");
  // Nothing's broken: the reason comes first
  await expect(page.locator("#checkList li b").first()).toHaveText("What's on screen");
  await expect(page.locator("#trouble")).toBeHidden();
  const NONE = { s: "NOT_FOUND", l: "nfl" };
  for (const [state, name, line, where] of [
    [{ captive: true }, "This Wi-Fi needs a sign-in", /sign-in page/, "Wi-Fi"],
    [{ game: { ...NONE, why: "No internet" } }, "Can't get online", /restarting the router/, "Internet"],
    [{ misses: 4, game: { ...NONE, why: "Can't reach ESPN" } }, "Can't reach ESPN", /keeps trying/, "ESPN"],
    [{ game: { ...NONE, why: "Waiting on ESPN" } }, "Waiting on ESPN", /Your internet is fine/, "ESPN"],
  ]) {
    await reset(request, state);
    await page.goto("about:blank");
    await page.goto("/");
    await expect(page.locator("#troubleName")).toHaveText(name);
    await expect(page.locator("#troubleText")).toHaveText(line);
    await page.getByRole("button", { name: "What's going on?" }).click();
    await expect(step(where)).toContainText("Trouble");
  }
});

test("no teams yet: Home asks for them and one tap opens the chooser", async ({ page, request }) => {
  await reset(request, { favs: [{}, {}, {}, {}] });
  await page.goto("/");
  await page.locator("#askTeam").getByRole("button", { name: "Add a team" }).click();
  await expect(page.locator("#modal")).toHaveClass(/open/);
});

test("the owner's own list has its place when the panel has one", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await expect(page.locator("#day .mosay").first()).not.toBeEmpty();
  await expect(page.locator("#rotDeck")).toBeHidden();
  await reset(request, { rots: "My rotation=weather|60,clock|20,scoreboard|60", rot: true, rotrow: 1, rothold: false });
  await page.reload();
  await expect(page.locator("#rotDeck")).toHaveText(/Weather\s*Then Clock/);
  await page.locator("#rotDeck").getByRole("button", { name: "Your list" }).click();
  expect(at(page)).toBe("#between/rotate");
  await expect(page.locator("#rotRows .rotrow b")).toHaveText(["Weather", "Clock", "Scoreboard"]);
});
