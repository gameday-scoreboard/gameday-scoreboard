// The live picture on Home (GET /gameday/screen) and its parts: a tap on one
// opens the page that changes it. Areas here are read off the panel's own
// layouts (firmware/pages/gameday-live.yaml), in LEDs.
const base = require("@playwright/test");
const { expect } = base;
const { stopClock } = require("./clock");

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

const reset = (request, state, more) => request.post("/_reset", { data: { state, picture: true, ...more } });
const show = (request, name) => request.post("/select/Select%20Page/set?option=" + encodeURIComponent(name));
const game = async (request) => (await (await request.get("/gameday/state")).json()).game;
const names = (page) => page.locator("#partbar .partbtn");
const at = (page) => new URL(page.url()).hash;
const lit = (page) => page.locator(".tabbar [aria-selected=true]");
const live = async (request, state, more) => {
  await reset(request);
  const g = await game(request);
  await reset(request, { mode: 4, games: 1, big: "game", game: { ...g, s: "IN", c: "8:12 - 2nd" }, ...state }, more);
};

// An LED in the middle of each part, by the panel's size. One module never
// shows two games, so it has no Games at once and its score opens the teams.
const MODULES = { "64x64": [1, 1], "128x64": [2, 1], "192x64": [3, 1], "256x64": [4, 1], "128x128": [4, 2] };
const SPOTS = {
  "64x64": { "teams/favorites": [[14, 14], [50, 14], [32, 48]], "display/field": [[32, 36]], "display/line": [[32, 60]] },
  "128x64": { "teams/favorites": [[16, 24], [112, 24]], "display/games": [[64, 20]], "display/field": [[64, 40], [64, 50]], "display/line": [[64, 60]] },
  "192x64": { "teams/favorites": [[16, 24], [112, 24], [160, 10], [160, 60]], "display/games": [[64, 20]], "display/field": [[64, 40], [64, 50]], "display/line": [[64, 60], [120, 60]] },
  "256x64": { "teams/favorites": [[30, 32], [226, 52]], "display/games": [[128, 16]], "display/field": [[128, 40], [128, 50]], "display/line": [[128, 60], [20, 60], [236, 60]] },
  "128x128": { "teams/favorites": [[30, 30], [98, 30]], "display/games": [[64, 80]], "display/field": [[64, 104], [64, 114]], "display/line": [[64, 124]] },
};
for (const [device, use] of [["phone", { viewport: { width: 390, height: 844 }, hasTouch: true }], ["computer", { viewport: { width: 1280, height: 900 } }]]) {
  test.describe("on a " + device, () => {
    test.use(use);
    for (const [screen, spots] of Object.entries(SPOTS)) {
      test(`a tap on each part of a ${screen} panel's picture opens what changes it, and Back comes home`, async ({ page, request }) => {
        await live(request, { panels: MODULES[screen][0], rows: MODULES[screen][1] }, { screen });
        await page.goto("/");
        const mirror = page.locator("#mirror");
        const [w, h] = screen.split("x").map(Number);
        for (const [to, leds] of Object.entries(spots)) {
          for (const [x, y] of leds) {
            await expect(mirror).toBeVisible();
            await expect.poll(() => mirror.evaluate((c) => c.clientWidth / c.clientHeight)).toBeCloseTo(w / h, 1);
            await expect(names(page)).toHaveCount(Object.keys(spots).length);
            await mirror.scrollIntoViewIfNeeded();
            const b = await mirror.boundingBox();
            const p = [b.x + (b.width * x) / w, b.y + (b.height * y) / h];
            if (device === "phone") await page.touchscreen.tap(...p);
            else await page.mouse.click(...p);
            await expect.poll(() => at(page), `LED ${x}, ${y}`).toBe("#" + to);
            await expect(page.locator("#page-" + to.replace("/", "-"))).toBeVisible();
            await page.goBack();
            await expect(page.locator("#pane-board")).toBeVisible();
            await expect(page.locator("#part-" + to.replace("/", "-"))).toBeFocused();
          }
        }
      });
    }
  });
}

// The picture is sized by Home's width, which is nothing while another page is open.
const NARROW = { width: 1000, height: 720 };  // under the 1100 pixels Home fills: an LED goes from 3 pixels to 2
for (const [what, waits, search] of [["a read that lands after the tap", true], ["a window made narrower on another page", false], ["a window made narrower in the search", false, true]]) {
  test(`the picture is full size as soon as Back comes home, after ${what}`, async ({ page, request }) => {
    await live(request, { panels: 3, rows: 1 }, { screen: "192x64" });
    let hold = false, held, letGo;
    const caught = new Promise((r) => { held = r; });
    const free = new Promise((r) => { letGo = r; });
    await page.route("**/gameday/screen?*", async (route) => {
      if (!hold) return route.continue();
      hold = false;
      // A frame the page hasn't seen, so it is drawn.
      const url = new URL(route.request().url());
      url.searchParams.set("seq", "");
      const response = await route.fetch({ url: url.href });
      expect(response.status()).toBe(200);
      held();
      await free;
      await route.fulfill({ response });
    });
    if (waits) await page.clock.install();
    await page.goto("/");
    const mirror = page.locator("#mirror");
    await expect(mirror).toBeVisible();
    await expect(names(page)).toHaveCount(4);
    const width = () => mirror.evaluate((c) => c.clientWidth);
    let full = await width();
    expect(full).toBeGreaterThan(300);
    if (!waits) {
      // What the narrower window makes of it with Home open.
      const wide = full, was = page.viewportSize();
      await page.setViewportSize(NARROW);
      await expect.poll(width).toBeLessThan(wide);
      full = await width();
      expect(full).toBeGreaterThan(300);
      await page.setViewportSize(was);
      await expect.poll(width).toBe(wide);
    }
    if (waits) {
      hold = true;
      await caught;
      // The page gives a read up after 4 seconds, which a busy machine can take to get to the answer.
      await stopClock(page);
    }
    await page.locator(search ? "#findOpen" : "#part-display-field").click();
    await expect(page.locator(search ? "#finder" : "#page-display-field")).toBeVisible();
    if (waits) {
      // The page asks for the next picture only once it's done with this one,
      // and it asks for none with this page open, so the answer is the signal.
      const done = page.waitForResponse((r) => r.url().includes("/gameday/screen"));
      letGo();
      await (await done).finished();
      await page.clock.resume();
    } else {
      await page.evaluate(() => { window.resized = new Promise((r) => addEventListener("resize", () => r(true), { once: true })); });
      await page.setViewportSize(NARROW);
      await page.evaluate(() => window.resized);
    }
    // The page's own turn to take it in, before Back.
    await page.evaluate(() => new Promise((r) => requestAnimationFrame(() => setTimeout(r, 0))));
    // Read in the same turn Home comes back in, so no later picture can mend it.
    const back = page.evaluate(() => new Promise((r) => addEventListener("popstate", () => r(document.querySelector("#mirror").clientWidth), { once: true })));
    await page.goBack();
    expect(await back).toBe(full);
  });
}

// A Layout saved on a bigger screen stays saved on a size without one, where the panel draws the one game.
for (const [panels, parts] of [[2, 4], [3, 4], [4, 3]]) {
  test(`Game + other scores saved on ${64 * panels}x64 gives ${parts} parts`, async ({ page, request }) => {
    await live(request, { mode: 0, panels, rows: 1, big: "scores" }, { screen: 64 * panels + "x64" });
    await page.goto("/");
    await expect(names(page)).toHaveCount(parts);
  });
}

test("the parts work from a keyboard, and the picture says what's on the panel", async ({ page, request }) => {
  await live(request);
  const g = await game(request);
  await page.goto("/");
  await expect(names(page)).toHaveText(["Your teams", "Games at once", "Clock and field", "Line at the bottom"]);
  await expect(page.getByRole("img", { name: `On your panel: ${g.ta} ${g.ts}, ${g.oa} ${g.os}, 8:12 - 2nd` })).toBeVisible();
  // The areas over the picture aren't tab stops: the named buttons are.
  await expect(page.locator("#parts")).toHaveAttribute("aria-hidden", "true");
  await names(page).first().focus();
  await page.keyboard.press("Tab");
  await page.keyboard.press("Tab");
  await page.keyboard.press("Tab");
  await page.keyboard.press("Enter");
  await expect(page.locator("#page-display-line")).toBeVisible();
  await page.goBack();
  await expect(page.getByRole("button", { name: "Line at the bottom" })).toBeFocused();
});

test("the parts under the picture follow what the panel shows", async ({ page, request }) => {
  await live(request);
  await page.goto("/");
  await expect(names(page)).toHaveCount(4);
  for (const [name, part, to] of [["Weather", "Weather", "display/weather"], ["Flights", "Flights", "display/flights"],
    ["Effects", "Effects", "display/effects"], ["Smart board", "Smart board", "display/board"]]) {
    await show(request, name);
    await expect(names(page)).toHaveCount(1);
    await expect(names(page)).toHaveText([part]);
    await names(page).click();
    await expect.poll(() => at(page)).toBe("#" + to);
    await page.goBack();
  }
  await show(request, "Clock");
  await expect(names(page)).toHaveText(["Clock", "Time zone"]);
  await names(page).first().click();
  await expect.poll(() => at(page)).toBe("#display/clock");
  await page.goBack();
  await show(request, "Scoreboard");
  await expect(names(page)).toHaveCount(4);
});

test("the parts under the picture follow what the Scoreboard has to show", async ({ page, request }) => {
  await live(request);
  const g = await game(request);
  // Between games, and with none coming up
  await live(request, { game: { ...g, s: "PRE" } });
  await page.goto("/");
  await expect(names(page)).toHaveText(["Your teams", "What takes turns", "Line at the bottom"]);
  await live(request, { game: { s: "NOT_FOUND", l: "nfl" }, next: [] });
  await page.reload();
  await expect(names(page)).toHaveText(["Your teams", "What takes turns"]);
  // Live games picks by league, not by team
  await live(request, { mode: 0 });
  await page.reload();
  await expect(names(page).first()).toHaveText("Leagues");
  await names(page).first().click();
  await expect.poll(() => at(page)).toBe("#teams/live");
});

test("a race, a leaderboard, a fight card and a game you keep each have their own part", async ({ page, request }) => {
  for (const [key, part, to] of [["f1", "F1", "teams/f1"], ["golf", "Golf", "teams/golf"], ["ufc", "UFC", "teams/ufc"]]) {
    await live(request);
    await request.post("/_sportup?s=" + key);
    await page.goto("/");
    await expect(names(page)).toHaveText([part]);
    await names(page).click();
    await expect.poll(() => at(page)).toBe("#" + to);
  }
  await live(request);
  await request.post("/gameday/keep", { form: { do: "start", game: "pingpong", left: "Sam", right: "Alex" } });
  await page.goto("/");
  await expect(names(page)).toHaveText(["Keep score"]);
  await names(page).click();
  await expect(page.locator(".keeper")).toBeVisible();
});

test("a message you put up has its own part until its time is up", async ({ page, request }) => {
  await live(request);
  await page.goto("/");
  await expect(names(page)).toHaveCount(4);
  await page.locator("#doMsg").click();
  await page.locator("#sayText").fill("Pizza is here");
  await page.locator("#sayGo").click();
  await expect(page.locator("#toast")).toContainText("Your message is up");
  await page.goBack();
  await expect(names(page)).toHaveText(["Show a message"]);
  await expect(page.getByRole("img", { name: "On your panel: your message" })).toBeVisible();
  await page.locator("#mirror").click({ force: true });
  await expect(page.locator("#page-board-message")).toBeVisible();
  await page.locator("#sayStop").click();
  await page.goBack();
  await expect(names(page)).toHaveCount(4);
});

test("until a picture comes, and on firmware that sends none, the score is drawn and its parts still open", async ({ page, request }) => {
  await live(request, {}, { fail: ["screen"] });
  await page.goto("/");
  await expect(page.locator("#tA .abbr")).toBeVisible();
  await expect(page.locator("#mirror")).toBeHidden();
  await expect(names(page)).toHaveCount(4);
  await page.locator("#part-display-games").click();
  await expect.poll(() => at(page)).toBe("#display/games");
});

test("the picture is only read while it can be seen, and says when it stops being live", async ({ page, request }) => {
  await live(request);
  let reads = 0;
  let cut = false;
  const flying = new Set();  // reads asked and not answered yet
  await page.route("**/gameday/screen*", (route) => {
    reads++;
    flying.add(route.request());
    return cut ? route.abort() : route.continue();
  });
  page.on("requestfinished", (r) => flying.delete(r));
  page.on("requestfailed", (r) => flying.delete(r));
  await page.clock.install();
  await page.goto("/");
  const tag = page.locator("#mirrorTag");
  // The first picture is up before the clock stops. The tag has its words
  // before any picture does, so its text alone doesn't say one came, and a
  // picture that never came leaves nothing on the page to go stale.
  await expect(page.locator("#mirror")).toBeVisible();
  await expect(tag).toBeVisible();
  await expect(tag).toHaveText("Live from your panel");
  await stopClock(page);
  // The clock moves one read's time at a time until the page has caught up,
  // and stands still while a read is out: the answer takes real time, and the
  // page gives a read 4 seconds of its own clock before it counts as lost.
  const until = (what) => expect.poll(async () => {
    if (!flying.size) await page.clock.runFor(2000);
    return what();
  }, { timeout: 15000 });
  await page.locator('.tabbar [data-tab="display"]').click();
  await page.clock.runFor(2000);  // one already on its way
  const before = reads;
  await page.clock.runFor(20000);
  expect(reads).toBe(before);
  await page.locator('.tabbar [data-tab="board"]').click();
  await until(() => reads).toBeGreaterThan(before);
  // No answer twice in a row, then one again
  cut = true;
  await until(() => tag.innerText()).toBe("Not live: waiting for your panel");
  await expect(page.locator("#mirror")).toBeVisible();
  cut = false;
  await until(() => tag.innerText()).toBe("Live from your panel");
});

test("a page opened from Home keeps Home lit on a phone, and its own tab on a computer", async ({ page, request }) => {
  await live(request);
  await page.setViewportSize({ width: 390, height: 844 });
  await page.goto("/");
  await page.locator("#part-display-games").click();
  await expect(page.locator("#page-display-games")).toBeVisible();
  await expect(lit(page)).toHaveText("Home");
  await page.setViewportSize({ width: 1280, height: 900 });
  await expect(lit(page)).toHaveText("Display");
  // From its own list it is Display's on a phone too
  await page.setViewportSize({ width: 390, height: 844 });
  await page.locator('.tabbar [data-tab="display"]').click();
  await page.locator("#row-display-line").click();
  await expect(lit(page)).toHaveText("Display");
});

test("logos on the page come in their light-background version in the light look, and the board's stay", async ({ page, request }) => {
  await live(request, {}, { fail: ["screen"] });
  await page.emulateMedia({ colorScheme: "light" });
  await page.goto("/#teams/favorites");
  const fav = page.locator("#favCtls .ctl.fav img").first();
  await expect(fav).toHaveAttribute("src", /\/500\//);
  await page.emulateMedia({ colorScheme: "dark" });
  await expect(fav).toHaveAttribute("src", /\/500-dark\//);
  await page.emulateMedia({ colorScheme: "light" });
  await expect(fav).toHaveAttribute("src", /\/500\//);
  await expect(page.locator("#tA img")).toHaveAttribute("src", /\/500-dark\//);
});

test("Refresh says so on its button", async ({ page, request }) => {
  await live(request);
  await page.goto("/");
  await expect(page.getByRole("button", { name: "Refresh scores" })).toHaveText("Refresh");
});

test("the lists say what a page of switches is set to before it is ever opened", async ({ page, request }) => {
  const line = { down: false, count: false, match: false, play: false, odds: false, leaders: false, scores: false };
  const now = (id) => page.locator("#row-" + id + " .rv");
  const nfl = { favs: [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }], mode: 4 };
  await reset(request, { ...nfl, ...line, play: true, f1scenes: "track", f1moments: false });
  await page.goto("/#display");
  await expect(now("display-line")).toHaveText("Last play");
  await page.goto("/#teams");
  await expect(now("teams-f1")).toHaveText("Track map");
  // More than one says how many, and what a football panel can't use isn't counted.
  await reset(request, { ...nfl, ...line, play: true, odds: true, count: true });
  await page.goto("/#display");
  await page.reload();
  await expect(now("display-line")).toHaveText("2 on");
  await reset(request, { ...nfl, ...line });
  await page.reload();
  await expect(now("display-line")).toHaveText("Off");
  // A visit to the page and back leaves the words as they were.
  await page.locator("#row-display-line").click();
  await page.getByRole("switch", { name: "Last play" }).click();
  await page.goto("/#display");
  await expect(now("display-line")).toHaveText("Last play");
  // Four modules draw F1 one way at a time: the list names it.
  await reset(request, { ...nfl, panels: 4, rows: 1, f1look: 1 });
  await page.goto("/#teams");
  await page.reload();
  await expect(now("teams-f1")).toHaveText("Big track");
});

test("the frames that say where to tap show once, not each time Home comes back", async ({ page, request }) => {
  await live(request);
  await page.goto("/");
  await expect(names(page)).toHaveCount(4);
  const frames = () => page.evaluate(() => document.getAnimations().filter((a) => a.animationName === "parts").length);
  await expect.poll(frames).toBeGreaterThan(0);
  await page.evaluate(() => document.getAnimations().forEach((a) => a.animationName === "parts" && a.finish()));
  await expect(page.locator("#parts")).not.toHaveClass(/intro/);
  await names(page).first().click();
  await expect.poll(() => at(page)).toBe("#teams/favorites");
  await page.goBack();
  await expect(page.locator("#parts .part").first()).toBeVisible();
  expect(await frames()).toBe(0);
});
