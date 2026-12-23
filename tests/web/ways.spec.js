// The ways around the page: Home, the parts of the live picture, Settings with
// its search, one page at a time, and the phone's Back at every step. This file
// doesn't use ways.js, so everything here is reached the way an owner does.
const base = require("@playwright/test");
const { PAGES } = require("./ways");
const { expect } = base;

const test = base.test.extend({
  page: async ({ page, baseURL }, use) => {
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    await page.route((url) => url.origin !== new URL(baseURL).origin, (r) => r.fulfill({ status: 404, body: "" }));
    await page.setViewportSize({ width: 390, height: 844 });
    await use(page);
    expect(errors, "uncaught errors on the page").toEqual([]);
  },
});
const reset = (request, state, more) => request.post("/_reset", { data: { state, ...more } });
const show = (request, name) => request.post("/select/Select%20Page/set?option=" + encodeURIComponent(name));
const title = (page) => page.locator("#pageName");
const posts = async (request) => (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/set").map((p) => p.q);

test("a tap on a part of the picture opens what changes it, and Back returns to the picture", async ({ page, request }) => {
  await reset(request, { game: { s: "IN" } }, { picture: true });
  await page.goto("/");
  await expect(page.locator("#mirror")).toBeVisible();
  const box = await page.locator("#mirror").boundingBox();
  const at = (x, y) => page.mouse.click(box.x + box.width * x, box.y + box.height * y);
  // A logo, the middle, and the bottom line of a game that is on.
  for (const [x, y, name] of [[0.1, 0.3, "Your teams"], [0.5, 0.2, "Which games show"], [0.5, 0.95, "Ticker"]]) {
    await at(x, y);
    await expect(title(page)).toHaveText(name);
    await page.goBack();
    await expect(page.locator("#home")).toBeVisible();
    await expect(page).toHaveURL(/\/$/);
  }
  // Before a game the board takes turns with cards the page can't tell apart.
  await reset(request, { game: { s: "PRE" } }, { picture: true });
  await page.reload();
  await expect(page.locator("#partbar a")).toHaveText(["Teams", "Games", "Between games", "Ticker"]);
  await at(0.1, 0.3);
  await expect(title(page)).toHaveText("Between games");
});

test("each page on the panel has its own button under the picture", async ({ page, request }) => {
  await reset(request, {}, { picture: true });
  await page.goto("/");
  for (const [name, button, opens] of [["Clock", "Clock", "Time zone"], ["Weather", "Weather", "Weather"], ["Flights", "Flights", "Flights"],
    ["Effects", "Effect", "Effects"], ["Smart board", "Rows", "Smart board"]]) {
    await show(request, name);
    await expect(page.locator("#partbar a")).toHaveText([button]);
    await page.locator("#partbar a").click();
    await expect(title(page)).toHaveText(opens);
    await page.locator("#pageBack").click();
    await expect(page.locator("#partbar")).toBeVisible();
  }
});

test("every settings row opens its own page, and Back goes up one step at a time", async ({ page, request }) => {
  await reset(request, {});
  await page.goto("/");
  await expect(page.locator("#nick")).toBeAttached();
  await page.locator("#setdoor").click();
  await expect(title(page)).toHaveText("Settings");
  const rows = page.locator("#groups .setrow:visible");
  await expect(rows).toHaveCount(Object.keys(PAGES).length);
  const all = await rows.evaluateAll((as) => as.map((a) => [a.getAttribute("href"), a.querySelector(".setname").firstChild.textContent]));
  for (const [href, name] of all) {
    await page.locator(`#groups .setrow[href="${href}"]`).click();
    await expect(title(page)).toHaveText(name);
    await expect(page.locator("#pageBody > .card:visible, #pageBody > :visible").first()).toBeVisible();
    await page.goBack();
    await expect(title(page)).toHaveText("Settings");
  }
  await page.goBack();
  await expect(page.locator("#home")).toBeVisible();
});

test("search finds a setting by what an owner calls it and goes to it", async ({ page, request }) => {
  await reset(request, {});
  await page.goto("/#settings");
  const find = page.getByRole("searchbox", { name: "Search settings" });
  const found = page.locator("#found a");
  for (const [words, first, opens] of [["bedtime", /Dark at night/, "Dark at night"], ["cornhole", /Keep score/, null], ["four games", /Which games show/, "Which games show"],
    ["router", /Wi-Fi/, "Wi-Fi"], ["fireworks", /Celebrations/, "Celebrations"]]) {
    await page.goto("/#settings");
    await find.fill(words);
    await expect(found.first()).toHaveText(first);
    if (!opens) continue;
    await found.first().click();
    await expect(title(page)).toHaveText(opens);
  }
  await page.goto("/#settings");
  await find.fill("qwertyuiop");
  await expect(found).toHaveCount(0);
  await expect(page.locator("#found")).toContainText("Nothing by that name");
  // Emptied, the list is back.
  await find.fill("");
  await expect(page.locator("#groups .setrow").first()).toBeVisible();
});

test("addresses saved from the older page still open the right thing", async ({ page, request }) => {
  await reset(request, {});
  for (const [was, name] of [["teams", "Your teams"], ["pictures", "Pictures"], ["display", "Settings"], ["customize", "Settings"], ["device", "Settings"]]) {
    await page.goto("about:blank");
    await page.goto("/#" + was);
    await expect(title(page)).toHaveText(name);
    // Back on the page itself always leads Home, also with nothing before it.
    if (name !== "Settings") await page.locator("#pageBack").click();
    await expect(title(page)).toHaveText("Settings");
    await page.locator("#pageBack").click();
    await expect(page.locator("#home")).toBeVisible();
  }
  await page.goto("about:blank");
  await page.goto("/#keep");
  await expect(page.locator(".keeper, #keeper").first()).toBeVisible();
});

test("on a computer Home stays beside the page that is open", async ({ page, request }) => {
  await reset(request, {});
  await page.setViewportSize({ width: 1280, height: 800 });
  await page.goto("/");
  await expect(page.locator("#home")).toBeVisible();
  await expect(title(page)).toHaveText("Settings");
  await page.locator('#groups .setrow[href="#ticker"]').click();
  await expect(title(page)).toHaveText("Ticker");
  await expect(page.locator("#home")).toBeVisible();
  const [a, b] = [await page.locator("#home").boundingBox(), await page.locator("#pageBody").boundingBox()];
  expect(a.x + a.width).toBeLessThanOrEqual(b.x);
});

// A third of the pages a test, so a busy machine's slow steps don't add up.
const ALL = ["", "settings", ...Object.keys(PAGES)];
for (const third of [0, 1, 2]) test("nothing scrolls sideways and nothing is too small to tap at 360 wide, pages part " + (third + 1), async ({ page, request }) => {
  await reset(request, {});
  await page.setViewportSize({ width: 360, height: 740 });
  await page.goto("/");
  await expect(page.locator("#groups .setrow")).not.toHaveCount(0);
  for (const id of ALL.filter((_, i) => i % 3 === third)) {
    await page.evaluate((h) => { location.hash = h; }, id || "home");
    await expect(page.locator(id ? "#pageBody" : "#home")).toBeVisible();
    expect(await page.evaluate(() => document.documentElement.scrollWidth - innerWidth), "sideways on " + id).toBeLessThanOrEqual(0);
    const small = await page.locator("button:visible, select:visible, input:visible:not([type=file])").evaluateAll((ns) => ns
      .filter((n) => { const r = n.getBoundingClientRect(); return r.width && (r.height < 24 || r.width < 24); }).map((n) => n.outerHTML.slice(0, 100)));
    expect(small, "too small on " + id).toEqual([]);
  }
});

test("scores that stop coming say whose problem it is, and go when they are back", async ({ page, request }) => {
  await reset(request, { misses: 4 });
  await page.goto("/");
  const box = page.locator("#trouble");
  await expect(box.locator("b")).toHaveText("No scores are coming in");
  await box.getByRole("link", { name: "See details" }).click();
  await expect(title(page)).toHaveText("Is everything working?");
  await reset(request, { misses: 0 });
  await page.goto("/");
  await expect(page.locator("#modes")).toBeVisible();
  await expect(box).toBeHidden();
  // A panel that knows more says it
  for (const [trouble, name] of [["internet", "No internet"], ["espn", "ESPN isn't answering"], ["weather", "The weather service isn't answering"]]) {
    await reset(request, { trouble });
    await page.reload();
    await expect(box.locator("b")).toHaveText(name);
  }
});

test("the - and + beside Brightness step it", async ({ page, request }) => {
  await reset(request, {});
  await page.goto("/");
  const bright = page.getByRole("slider", { name: "Brightness" });
  const was = +(await bright.inputValue());
  await page.getByRole("button", { name: "Brighter" }).click();
  await expect.poll(async () => +(await bright.inputValue())).toBeGreaterThan(was);
  await page.getByRole("button", { name: "Dimmer" }).click();
  await expect.poll(async () => +(await bright.inputValue())).toBe(was);
});

test("rare planes can take the panel on firmware that offers it", async ({ page, request }) => {
  const fl = { on: false, src: "adsblol", n: 0, heard: 0, read_s: 200, wait_s: 0, err: "none", place: "Coppell, Texas", radius: "10 mi", far: false, iss_up: -90 };
  const town = { town: "Coppell", wx: { place: "Coppell, Texas", lat: 32.95, lon: -97.02, lookup: 200, read: 200, read_s: 60, unit: "F" } };
  await reset(request, { ...town, flrare: 1, fl });
  await page.goto("/#flights");
  const rare = page.locator("#flRareChips .chip:visible");
  await expect(rare).toHaveText(["Off", "On Flights"]);
  await reset(request, { ...town, flrare: 1, fl: { ...fl, watch: true } });
  await page.reload();
  await expect(rare).toHaveText(["Off", "On Flights", "Take the panel"]);
  await expect(page.locator("#flTakeHint")).toBeHidden();
  await rare.nth(2).click();
  await expect.poll(() => posts(request)).toContainEqual({ flrare: "2" });
  await expect(page.locator("#flTakeHint")).toContainText("your own receiver every 10 seconds, or adsb.lol every 5 minutes");
});

test("Is everything working? answers in plain words before the numbers", async ({ page, request }) => {
  const rows = page.locator("#okList .okrow");
  await reset(request, { misses: 0 });
  await page.goto("/#health");
  await expect(rows.filter({ hasText: "Scores" })).toHaveClass(/good/);
  await expect(rows.filter({ hasText: "Internet" })).toContainText("Working");
  // ESPN stops answering while the internet is fine
  await reset(request, { trouble: "espn", misses: 5 });
  await page.reload();
  await expect(rows.filter({ hasText: "Scores" })).toHaveClass(/bad/);
  await expect(rows.filter({ hasText: "Scores" })).toContainText("come back by themselves");
});

test("a picture just added can go up on the panel at once", async ({ page, request }) => {
  await reset(request, {}, { library: { present: true, items: [] } });
  await page.goto("/#pictures");
  await expect(page.locator("#libEmpty")).toBeVisible();
  await expect(page.locator("#libNow")).toBeHidden();
  await page.setInputFiles("#libFile", require("path").join(__dirname, "../fixtures/pictures/blue.png"));
  const now = page.locator("#libNow");
  await expect(now).toContainText("is on your panel's list");
  await now.getByRole("button", { name: "Show it now" }).click();
  await expect(page.locator("#toast")).toHaveText("Showing on the panel");
  const posts = (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/library").map((p) => p.q);
  expect(posts.some((q) => Number(q.play) > 0)).toBe(true);
  await expect(now).toBeHidden();
});

test("every page's own address opens it, however late the panel answers", async ({ page, request }) => {
  await reset(request, {});
  // The network list comes last, after the page has drawn itself.
  await page.route("**/gameday/wifi*", async (r) => { await page.waitForFunction(() => document.querySelector("#hostname").textContent); await r.continue(); });
  await page.goto("/#wifi");
  await expect(page.locator("#netsCard")).toBeVisible();
  await expect(title(page)).toHaveText("Wi-Fi");
  for (const id of ["night", "health", "pictures"]) {
    await page.goto("/#" + id);
    await page.reload();
    await page.waitForFunction(() => document.querySelector("#hostname").textContent);
    await expect(page.locator("#pageBody > .card:not([hidden])").first()).toBeVisible();
    await expect(page).toHaveURL(new RegExp("#" + id + "$"));
  }
});

test("a panel that is off says so on Home, whatever game it would show", async ({ page, request }) => {
  await reset(request, {});
  await page.goto("/");
  await expect(page.locator("#tA")).toBeVisible();
  await page.getByRole("switch", { name: "Panel on" }).click();
  await expect(page.locator("#pageView")).toHaveText("The panel's screen is off");
  await expect(page.locator("#tA")).toBeHidden();
  await expect(page.locator(".c-power label")).toHaveText("Panel off");
  await page.getByRole("switch", { name: "Panel on" }).click();
  await expect(page.locator("#tA")).toBeVisible();
  await expect(page.locator("#pageView")).toBeHidden();
  await expect(page.locator(".c-power label")).toHaveText("Panel on");
});

test("leaving the scorekeeper with a game on lands on it, at the top of Home", async ({ page, request }) => {
  await reset(request, {});
  await page.goto("/");
  await page.locator("#keepOpen").scrollIntoViewIfNeeded();
  await page.evaluate(() => window.scrollTo(0, 500));
  await page.locator("#keepOpen").click();
  const keeper = page.locator("#keeper");
  await keeper.getByRole("button", { name: /^Cornhole/ }).click();
  await keeper.getByRole("button", { name: "Start the game" }).click();
  await expect(page.locator("#kTitle")).toContainText("Round 1");
  await page.goBack();
  await expect(keeper).toBeHidden();
  await expect(page.locator("#keepOpen")).toHaveText(/^Back to your game, 0 to 0/);
  await expect(page.locator("#keepOpen")).toBeInViewport();
});
