// The ways through the page: the lists and their pages, Back, addresses, the
// search, the wide layout, and what a panel with older firmware shows.
const base = require("@playwright/test");
const { expect } = base;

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
const reset = (request, state, more) => request.post("/_reset", { data: Object.assign({ state }, more) });
const tab = (page, name) => page.locator(`.tabbar [data-tab="${name}"]`).click();
const row = (page, at) => page.locator("#row-" + at.replace("/", "-"));
const panel = (page, at) => page.locator("#page-" + at.replace("/", "-"));

test.describe("on a phone", () => {
  test.use({ viewport: { width: 390, height: 844 } });

  test("a row opens its page, and Back returns to the row it came from", async ({ page, request }) => {
    await reset(request);
    await page.goto("/");
    await tab(page, "display");
    await row(page, "display/night").click();
    await expect(page).toHaveURL(/#display\/night$/);
    await expect(panel(page, "display/night").getByRole("heading", { name: "Night schedule" })).toBeFocused();
    await expect(row(page, "display/night")).toBeHidden();
    // The phone's Back, then the button at the top of the page.
    await page.goBack();
    await expect(page).toHaveURL(/#display$/);
    await expect(row(page, "display/night")).toBeFocused();
    await row(page, "display/turns").click();
    await panel(page, "display/turns").locator(".back").click();
    await expect(page).toHaveURL(/#display$/);
    await expect(row(page, "display/turns")).toBeInViewport();
    await expect(row(page, "display/turns")).toBeFocused();
    await page.goBack();
    await expect(page.locator("#pane-board")).toBeVisible();
  });

  test("Back from a tab goes Home, and from Home leaves the page", async ({ page, request }) => {
    await reset(request);
    await page.goto("/");
    const from = await page.evaluate(() => history.length);
    await tab(page, "teams");
    await tab(page, "device");
    await page.goBack();
    await expect(page.locator("#pane-board")).toBeVisible();
    // Home by its tab is no extra step.
    await tab(page, "display");
    await tab(page, "board");
    await tab(page, "teams");
    await tab(page, "board");
    expect(await page.evaluate(() => history.length)).toBe(from + 1);
    await page.goBack();
    await expect(page).toHaveURL("about:blank");
  });

  test("a page opened by its address goes Back to its list", async ({ page, request }) => {
    await reset(request);
    await page.goto("/#device/wifi");
    await expect(panel(page, "device/wifi")).toBeVisible();
    await panel(page, "device/wifi").locator(".back").click();
    await expect(page).toHaveURL(/#device$/);
    await expect(row(page, "device/wifi")).toBeVisible();
  });

  test("old and wrong addresses open the nearest list", async ({ page, request }) => {
    await reset(request);
    for (const [at, pane] of [["#display", "display"], ["#customize", "display"], ["#device", "device"], ["#teams", "teams"], ["#display/nothing", "display"], ["#nothing", "board"]]) {
      await page.goto("/" + at);
      await page.reload();
      await expect(page.locator("#pane-" + pane), at).toBeVisible();
      await expect(page.locator(".rowpage:visible"), at).toHaveCount(0);
    }
  });

  test("each list row says what it is set to", async ({ page, request }) => {
    await reset(request, { night: true, nightstart: "22:00", nightend: "07:00" });
    await page.goto("/#display");
    await expect(row(page, "display/night").locator(".rv")).toContainText("10 PM to 7 AM");
    await reset(request, { night: false });
    await page.reload();
    await expect(row(page, "display/night").locator(".rv")).toHaveText("Off");
  });
});

test("the search finds a setting by its name and by what it does", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await page.getByRole("button", { name: "Find a setting" }).click();
  const box = page.getByRole("searchbox", { name: "Find a setting" });
  const found = page.locator("#findList .row");
  await expect(box).toBeFocused();
  for (const [ask, name] of [["night", "Night schedule"], ["dark", "Night schedule"], ["confetti", "Celebrations"], ["town", "Weather"], ["ssid", "Wi-Fi"], ["cornhole", "Keep score"], ["ticker", "Line at the bottom"]]) {
    await box.fill(ask);
    await expect(found.locator(".rn > span").filter({ hasText: new RegExp("^" + name + "$") }), ask).toHaveCount(1);
  }
  await box.fill("zzzz");
  await expect(found).toHaveCount(0);
  await expect(page.locator("#findNote")).toContainText("Nothing found");
  // The keyboard alone: type, down, Enter.
  await box.fill("confetti");
  await box.press("ArrowDown");
  await expect(found.first()).toBeFocused();
  await page.keyboard.press("Enter");
  await expect(page).toHaveURL(/#display\/celebrations$/);
  await expect(panel(page, "display/celebrations")).toBeVisible();
  await page.goBack();
  await expect(page.locator("#pane-board")).toBeVisible();
  await expect(page.locator("#finder")).toBeHidden();
});

test("Escape closes the search where it was opened", async ({ page, request }) => {
  await reset(request);
  await page.goto("/#device");
  await page.getByRole("button", { name: "Find a setting" }).click();
  await page.keyboard.press("Escape");
  await expect(page.locator("#pane-device")).toBeVisible();
  await expect(page.getByRole("button", { name: "Find a setting" })).toBeFocused();
});

test("a search typed before the settings are in finds them once they come", async ({ page, request }) => {
  await reset(request);
  let release;
  const held = new Promise((go) => { release = go; });
  await page.route("**/gameday/state*", async (route) => { await held; await route.fallback(); });
  await page.goto("/");
  await page.getByRole("button", { name: "Find a setting" }).click();
  await page.locator("#findBox").fill("night schedule");
  await expect(page.locator("#findNote")).toHaveText("Still loading your panel's settings.");
  release();
  await expect(page.locator("#findList .row .rn > span").first()).toHaveText("Night schedule");
  await expect(page.locator("#findBox")).toBeFocused();
});

test("the search closes on the page it's already on, and finds Reset Wi-Fi", async ({ page, request }) => {
  await reset(request);
  await page.goto("/#display/night");
  const open = page.getByRole("button", { name: "Find a setting" });
  await open.click();
  await page.locator("#findBox").fill("night schedule");
  await page.locator("#findList .row").first().click();
  await expect(page.locator("#finder")).toBeHidden();
  await expect(panel(page, "display/night")).toBeVisible();
  await open.click();
  await page.locator("#findBox").fill("forget network");
  await page.locator("#findList .row").filter({ hasText: "Reset Wi-Fi" }).click();
  await expect(page).toHaveURL(/#device\/reset$/);
  await expect(page.locator("#resetActions")).toBeInViewport();
});

test("the list is where it was after a search over it", async ({ page, request }) => {
  await page.setViewportSize({ width: 390, height: 600 });
  await reset(request);
  await page.goto("/#display");
  await expect(row(page, "display/night")).toBeVisible();
  const find = () => page.evaluate(() => document.querySelector("#findOpen").click());
  await page.evaluate(() => scrollTo(0, 300));
  const at = await page.evaluate(() => scrollY);
  expect(at).toBeGreaterThan(200);
  await find();
  await page.keyboard.press("Escape");
  await expect(page.locator("#finder")).toBeHidden();
  await expect.poll(() => page.evaluate(() => scrollY)).toBe(at);
  await find();
  await page.locator("#findBox").fill("confetti");
  await page.keyboard.press("Enter");
  await expect(panel(page, "display/celebrations")).toBeVisible();
  await page.goBack();
  await expect.poll(() => page.evaluate(() => scrollY)).toBe(at);
  await expect(page.locator("#findOpen")).toBeFocused();
});

test.describe("on a computer", () => {
  test.use({ viewport: { width: 1280, height: 800 } });

  test("the list stays beside the page it opens", async ({ page, request }) => {
    await reset(request);
    await page.goto("/");
    await tab(page, "display");
    // Something is open from the start, so the right side is never empty.
    await expect(page.locator("#pane-display .rowpage:visible")).toHaveCount(1);
    await row(page, "display/night").click();
    await expect(row(page, "display/night")).toBeVisible();
    await expect(row(page, "display/night")).toHaveAttribute("aria-current", "page");
    await expect(page.locator("#pane-display .row[aria-current]")).toHaveCount(1);
    const list = await row(page, "display/night").boundingBox(), right = await panel(page, "display/night").boundingBox();
    expect(right.x).toBeGreaterThanOrEqual(list.x + list.width);
    // Rows in one list are one step in the history.
    await row(page, "display/turns").click();
    await page.goBack();
    await expect(page.locator("#pane-board")).toBeVisible();
  });
});

test("a panel that never sent a setting has no row for it", async ({ page, request }) => {
  await reset(request, { games: null, records: null, teamup: null, f1: null, golfp: null, ufc: null, wakeon: null });
  await page.goto("/#display");
  await expect(row(page, "display/night")).toBeVisible();
  await expect(row(page, "display/games")).toBeHidden();
  await expect(row(page, "display/records")).toBeHidden();
  await tab(page, "teams");
  await expect(row(page, "teams/favorites")).toBeVisible();
  await expect(row(page, "teams/teamup")).toBeHidden();
  await expect(row(page, "teams/f1")).toBeHidden();
  // Nor a heading over nothing.
  for (const name of ["teams", "display", "device"]) {
    await tab(page, name);
    const empty = await page.locator(`#list-${name} > *`).evaluateAll((gs) => gs.filter((g) => g.offsetParent && g.querySelector(".row") && ![...g.querySelectorAll(".row")].some((r) => r.offsetParent)).length);
    expect(empty, name).toBe(0);
  }
});

test("Home says which part of the connection broke, and the check lists each part", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await expect(page.locator("#board")).toBeVisible();
  await expect(page.locator("#trouble")).toBeHidden();
  // What the panel sends in each case (gameday.cpp build_state_). health.espn is
  // the last ESPN read's HTTP status and wx.read the forecast's, 0 for no answer.
  const wx = (read, more) => ({ town: "75019", wxon: true, wx: Object.assign({ place: "Coppell, Texas", lat: 32.95, lon: -97.02, lookup: 200, read }, more) });
  // health.espn_out is how long ESPN has been silent, stale_s how old the last game read is.
  const none = { misses: 3, health: { espn: 0, espn_ago: 5, espn_out: 90 } };
  const NONE = { s: "NOT_FOUND", why: "No internet" };
  const Internet = page.locator("#checkList .checkrow").nth(1);
  for (const [what, state, name, says] of [
    ["a sign-in page", { captive: true }, "Wi-Fi needs a look", "Waiting for Wi-Fi."],
    ["no clock since it joined", { misses: 0, espn_kb: 0, game: NONE, health: {} }, "No internet", "Check your router."],
    ["ESPN and the weather both silent", { ...none, ...wx(0, { wait_s: 40 }) }, "No internet", "Check your router."],
    ["ESPN silent, the weather read a minute ago", { ...none, stale_s: 180, ...wx(200, { read_s: 60 }) }, "ESPN isn't answering", "Working."],
    ["ESPN silent, the last forecast from before it stopped", { ...none, stale_s: 180, ...wx(200, { read_s: 600 }) }, "No scores right now", "Can't tell yet."],
    ["no game for hours, then silence after a forecast", { ...none, stale_s: 10800, ...wx(200, { read_s: 420 }) }, "No scores right now", "Can't tell yet."],
    ["a forecast between the last game read and the silence", { ...none, stale_s: 900, ...wx(200, { read_s: 300 }) }, "No scores right now", "Can't tell yet."],
    ["no game for hours, and a forecast during the silence", { ...none, stale_s: 10800, ...wx(200, { read_s: 30 }) }, "ESPN isn't answering", "Working."],
    ["ESPN refusing", { misses: 3, health: { espn: 503, espn_ago: 5 } }, "ESPN isn't answering", "Working."],
    ["ESPN silent, nothing to compare", none, "No scores right now", "Can't tell yet."],
    ["ESPN silent, a forecast from before the weather was turned off", { ...none, ...wx(0), wxon: false }, "No scores right now", "Can't tell yet."],
  ]) {
    await reset(request, state);
    await page.reload();
    await expect(page.locator("#troubleName"), what).toHaveText(name);
    await expect(Internet, what).toContainText(says);
  }
  // The forecast alone is worth a line only while the Weather page is up
  await reset(request, wx(0, { wait_s: 40 }));
  await page.reload();
  await expect(page.locator("#checkList .checkrow.bad")).toContainText("Weather");
  await expect(page.locator("#trouble")).toBeHidden();
  await page.getByRole("group", { name: "Showing" }).getByRole("button", { name: "Weather", exact: true }).click();
  await expect(page.locator("#troubleName")).toHaveText("The weather isn't answering");
  await reset(request, { misses: 3, health: { espn: 503, espn_ago: 5 } });
  await page.reload();
  await page.getByRole("button", { name: "Check the connection" }).click();
  await expect(panel(page, "device/check")).toBeVisible();
  await expect(page.locator("#checkList .checkrow.bad")).toContainText("Scores from ESPN");
  await expect(page.locator("#checkList .checkrow.good").first()).toContainText("Wi-Fi");
});

test("firmware with a rotation shows the list in place of Showing", async ({ page, request }) => {
  await reset(request, {}, { rotation: "My rotation=weather|60,clock|30" });
  await page.goto("/");
  await expect(page.locator("#rotRows .rotrow")).toHaveCount(2);
  await expect(page.locator("#rotRows .rotrow").first()).toContainText("Weather");
});

test("Take the panel is there once the firmware can do it", async ({ page, request }) => {
  const rare = page.locator("#flRareChips .chip");
  await reset(request);
  await page.goto("/#display/flights");
  await expect(rare).toHaveText(["Off", "On Flights"]);
  await reset(request, {}, { takeover: true });
  await page.reload();
  await expect(rare).toHaveText(["Off", "On Flights", "Take the panel"]);
  await rare.nth(2).click();
  await expect(rare.nth(2)).toHaveAttribute("aria-pressed", "true");
  await expect.poll(async () => (await (await request.get("/gameday/state")).json()).flrare).toBe(2);
  await expect(page.locator("#flTakeHint")).toBeVisible();
});

test("Home says when the panel's screen is off", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  const power = page.getByRole("switch", { name: "Panel on" });
  await expect(power).toBeChecked();
  await expect(page.locator("#offTag")).toBeHidden();
  await power.click();
  await expect(page.locator("#offTag")).toHaveText("The panel's screen is off");
  await power.click();
  await expect(page.locator("#offTag")).toBeHidden();
});

test("a network picked on a phone shows its password and Save above the tab bar", async ({ page, request }) => {
  await page.setViewportSize({ width: 390, height: 844 });
  await reset(request);
  await page.goto("/#device/wifi");
  await page.locator("#netAdd").click();
  await page.locator(".netpick", { hasText: "Cabin" }).click({ timeout: 15000 });
  const bar = (await page.locator(".tabbar").boundingBox()).y;
  await expect.poll(async () => { const b = await page.locator("#netSave").boundingBox(); return b.y + b.height; }).toBeLessThan(bar);
  await expect(page.locator("#netPass")).toBeFocused();
  await page.locator("#netPass").fill("lake house");
  await expect(page.locator("#netPass")).toHaveAttribute("type", "password");
  await page.getByRole("button", { name: "Show password" }).click();
  await expect(page.locator("#netPass")).toHaveAttribute("type", "text");
});

test("the first and last team have no arrow that does nothing", async ({ page, request }) => {
  await reset(request);
  await page.goto("/#teams/favorites");
  const up = page.locator("#favCtls").getByRole("button", { name: "Move up" });
  const down = page.locator("#favCtls").getByRole("button", { name: "Move down" });
  await expect(up.first()).toBeDisabled();
  await expect(up.nth(1)).toBeEnabled();
  await expect(down.first()).toBeEnabled();
  await expect(down.last()).toBeDisabled();
});

test("Back closes a box and stays on the page under it", async ({ page, request }) => {
  await request.post("/_reset", { data: { state: {}, library: { present: true, items: [{ n: "Truck" }] } } });
  await page.setViewportSize({ width: 390, height: 844 });
  await page.goto("/#teams/favorites");
  await page.getByRole("button", { name: "Add a favorite" }).click();
  await expect(page.locator("#modal")).toHaveClass(/open/);
  await page.goBack();
  await expect(page.locator("#modal")).not.toHaveClass(/open/);
  await expect(page.locator("#page-teams-favorites")).toBeVisible();
  // Closed by its own button, the box leaves no extra step behind.
  await page.getByRole("button", { name: "Add a favorite" }).click();
  await page.locator("#close").click();
  await expect.poll(() => page.evaluate(() => !!(history.state && history.state.box))).toBe(false);
  await page.locator('.tabbar [data-tab="pictures"]').click();
  await page.locator(".libtile").first().click();
  await expect(page.locator(".libpanel")).toBeVisible();
  await page.goBack();
  await expect(page.locator(".libpanel")).toHaveCount(0);
  await expect(page.locator("#pane-pictures")).toBeVisible();
});

test("the search takes everyday words and a team's name", async ({ page, request }) => {
  await request.post("/_reset", { data: { state: {} } });
  await page.goto("/");
  await page.locator("#findOpen").click();
  const first = page.locator("#findList .row .rn span").first();
  for (const [ask, name] of [["wifi password", "Wi-Fi"], ["turn off at night", "Night schedule"], ["bedtime", "Night schedule"], ["too bright", "Brightness"], ["4 games", "Games at once"], ["scores stopped", "Is everything working?"], ["no scores", "Is everything working?"], ["cowboys", "1. Dallas Cowboys"]]) {
    await page.locator("#findBox").fill(ask);
    await expect(first, ask).toHaveText(name);
  }
  // Accents, periods, apostrophes and hyphens don't matter, as in the team chooser.
  for (const [ask, name] of [["san jose state", "Add San Jos\u00e9 State Spartans"], ["San Jos\u00e9 State", "Add San Jos\u00e9 State Spartans"], ["st louis cardinals", "Add St. Louis Cardinals"], ["wi-fi", "Wi-Fi"]]) {
    await page.locator("#findBox").fill(ask);
    await expect(first, ask).toHaveText(name);
  }
  await page.locator("#findBox").fill("packers");
  await expect(first).toHaveText("Add Green Bay Packers");
  await page.locator("#findList .row").first().click();
  await expect(page.locator("#q")).toHaveValue("Green Bay Packers");
  await expect(page.locator("#tiles button")).toHaveCount(1);
});

test("a search left open follows a setting changed on another phone", async ({ page, request }) => {
  await request.post("/_reset", { data: { state: { night: false } } });
  await page.goto("/");
  await page.locator("#findOpen").click();
  await page.locator("#findBox").fill("night schedule");
  const found = page.locator("#findList .row").first();
  await expect(found.locator(".rn span")).toHaveText("Night schedule");
  const was = await found.locator(".rv").textContent();
  await request.post("/gameday/set", { form: { night: "1" } });
  await request.post("/_push?name=Game%20Status");
  await expect(row(page, "display/night").locator(".rv")).not.toHaveText(was);
  const now = await row(page, "display/night").locator(".rv").textContent();
  await expect(found.locator(".rv")).toHaveText(now);
  // And so does the next search
  await page.locator("#findBox").fill("night sched");
  await expect(found.locator(".rv")).toHaveText(now);
});

test("Show a picture says when it can't go up right away", async ({ page, request }) => {
  await request.post("/_reset", { data: { state: {} } });
  await page.goto("/");
  await expect(page.locator("#doPic b")).toHaveText("Add a picture");
  await expect(page.locator("#doPic small")).toHaveText("Takes a turn between games");
  await request.post("/_reset", { data: { state: {}, library: { present: true, items: [] } } });
  await page.reload();
  await expect(page.locator("#doPic b")).toHaveText("Show a picture");
  await expect(page.locator("#doPic small")).toHaveText("A photo or GIF");
});

test("the checks and the panel list don't claim what the panel hasn't read yet", async ({ page, request }) => {
  await request.post("/_reset", { data: { state: { town: "75019" } } });
  await page.route("**/gameday/panels*", async (route) => {
    const doc = await (await route.fetch()).json();
    await route.fulfill({ json: { ...doc, panels: [], looking: true } });
  });
  await page.goto("/#device/check");
  const weather = page.locator("#checkList .checkrow", { hasText: "Weather" });
  await expect(weather.locator(".val")).toHaveText("Not read yet");
  await expect(page.locator("#pansHint")).toHaveText("Looking for other panels.");
  await expect(page.locator("#row-device-panels .rv")).toHaveText("Looking");
  await page.unroute("**/gameday/panels*");
  await expect(page.locator("#row-device-panels .rv")).toHaveText("Just this one", { timeout: 15000 });
  // Just started, with the internet out: stale_s is the time since the start.
  const scores = page.locator("#checkList .checkrow", { hasText: "Scores from ESPN" });
  const net = page.locator("#checkList .checkrow", { hasText: "Internet" });
  await request.post("/_reset", { data: { state: { espn_kb: 0, stale_s: 20, misses: 0 } } });
  await page.reload();
  await expect(scores).toContainText("Waiting for the first answer.");
  await expect(scores.locator(".val")).toHaveText("Not read yet");
  await expect(net).toContainText("Can't tell yet.");
  await expect(page.locator("#row-device-check .rv")).toHaveText("Still checking");
  // ESPN answers, with no game to show: no score has an age.
  await request.post("/_reset", { data: { state: { espn_kb: 300, stale_s: 32400, game: { s: "NOT_FOUND", l: "nfl", ta: "", ts: 0, oa: "", os: 0 } } } });
  await page.reload();
  await expect(scores.locator(".val")).toHaveText("OK");
  await expect(scores.locator("small")).toHaveText("Working.");
  await request.post("/_reset", { data: { state: { town: "75019", wx: { place: "Coppell", read: 200, read_s: 60 } } } });
  await page.reload();
  await expect(weather.locator(".val")).toHaveText("OK");
});

// On a computer a list keeps its first page beside it. That page can be the
// one last opened from another tab, and its way back there is over by then.
test("on a computer no page beside a list has a way back that goes nowhere", async ({ page, request }) => {
  await page.setViewportSize({ width: 1280, height: 900 });
  await reset(request);
  for (const name of ["teams", "display", "device"]) {
    await page.goto("/");
    await tab(page, name);
    const open = page.locator(`#pane-${name} .rowpage:visible`);
    await expect(open).toHaveCount(1);
    const title = await open.locator(".rowtitle").textContent();
    // Open that same page from Home, by the search.
    await tab(page, "board");
    await page.getByRole("button", { name: "Find a setting" }).click();
    await page.getByRole("searchbox", { name: "Find a setting" }).fill(title);
    await page.locator("#findList .row").filter({ has: page.locator(".rn > span").getByText(title, { exact: true }) }).first().click();
    await expect(open.locator(".back"), name).toHaveText("Home");
    await open.locator(".back").click();
    await expect(page.locator("#home"), name).toBeVisible();
    await page.goForward();
    await expect(open.locator(".back"), name).toBeVisible();
    // Its tab, from there and by way of another one.
    await tab(page, name);
    await expect(open.locator(".rowtitle"), name).toHaveText(title);
    await expect(open.locator(".back"), name).toBeHidden();
    await tab(page, "board");
    await tab(page, name);
    await expect(open.locator(".back"), name).toBeHidden();
  }
});
