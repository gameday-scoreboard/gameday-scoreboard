// The list of the other panels on the network (firmware/web/panels.js finds
// them, app.js draws them) against mock_device.py as this panel. The others
// are answered here, at addresses a home network uses, in the shape
// panels_near.h writes.
const base = require("@playwright/test");
const { expect } = base;
const { stopClock } = require("./clock");

const CORS = { "Access-Control-Allow-Origin": "*", "Access-Control-Expose-Headers": "X-Frame-Seq, X-Frame-Size" };

// Panels at other addresses: net[ip] is one's line, {down: true} one that
// doesn't answer. asked is every request that went to one. {late: true} is one
// that hasn't rewritten its own line since a switch (SELF_MS in
// panels_near.cpp): it answers with the line from before until late is false.
// {mute: true} does what it's asked, and its answer never arrives. The routes
// are on the context, so a second tab has them too.
const test = base.test.extend({
  net: async ({}, use) => use({}),
  asked: async ({}, use) => use([]),
  page: async ({ page, baseURL, net, asked }, use) => {
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    await page.context().route((url) => url.origin !== new URL(baseURL).origin, (route) => {
      const url = new URL(route.request().url());
      const p = net[url.hostname];
      if (!p) return route.abort();
      asked.push(route.request().method() + " " + url.hostname + url.pathname + url.search);
      if (p.down) return route.abort();
      if (url.pathname === "/gameday/screen") {
        const body = Buffer.alloc(128 * 64 * 2, 0xff);
        return route.fulfill({ body, contentType: "application/octet-stream", headers: { ...CORS, "X-Frame-Size": "128x64", "X-Frame-Seq": "5" } });
      }
      if (url.pathname !== "/gameday/panels") return route.fulfill({ status: 403, headers: CORS, body: "" });
      if (route.request().method() === "POST") {
        p.before = p.before || { ...p.me };
        const team = url.searchParams.get("teamup");
        if (team) p.me.teamup = team;
        if (team || url.searchParams.get("teamask")) p.me.teamask = false;
        if (url.searchParams.has("on")) p.me.dark = !(p.me.on = url.searchParams.get("on") === "1");
        if (p.mute) return route.abort();
        return route.fulfill({ json: { ok: true }, headers: CORS });
      }
      return route.fulfill({ json: { me: p.late && p.before ? p.before : p.me, panels: p.panels || [], looking: false }, headers: CORS });
    });
    await page.context().route("https://site.api.espn.com/**", (route) => route.fulfill({ json: { events: [] } }));
    await use(page);
    expect(errors, "uncaught errors on the page").toEqual([]);
  },
});

const panel = (ip, name, nick, more = {}) => ({
  me: { name, nick, ip, version: "2026.12.3", update: "", page: "Scoreboard", line: "No upcoming game", w: 128, h: 64, on: true, dark: false, ...more },
});
const heard = (ip, name) => ({ name, ip, age: 2 });
const reset = (request, body) => request.post("/_reset", { data: body });
const cards = (page) => page.locator("#pansList .pan");
const card = (page, name) => cards(page).filter({ has: page.getByText(name, { exact: true }) });
const open = async (page) => {
  await page.locator("#pansPill").click();
  await expect(page.locator("#pansModal")).toHaveClass(/open/);
};

test("a home with one panel gets no button beside the name, only a row on Device", async ({ page, request }) => {
  await reset(request, {});
  await page.goto("/#device");
  await expect(page.locator("#pansHint")).toContainText("Just this one");
  await expect(page.locator("#pansPill")).toBeHidden();
  await page.locator("#row-device-panels").click();
  await page.locator("#pansOpen").click();
  await expect(cards(page)).toHaveCount(1);
  await expect(cards(page).locator(".pantag")).toBeVisible();
  await page.keyboard.press("Escape");
  await expect(page.locator("#pansModal")).not.toHaveClass(/open/);
  await expect(page.locator("#pansOpen")).toBeFocused();
});

test("firmware without the list shows neither", async ({ page, request }) => {
  await reset(request, { fail: ["panels"] });
  const refused = page.waitForResponse((r) => r.url().includes("/gameday/panels") && r.status() === 404);
  await page.goto("/#device");
  await refused;
  await expect(page.locator("#hostname")).toHaveText("gameday-2f6a70.local");
  await expect(page.locator("#pansRow")).toBeHidden();
  await expect(page.locator("#pansPill")).toBeHidden();
});

// Holds the page's opening read of the saved networks, and counts its asks for the list.
const holdOpening = async (page) => {
  const asks = { n: 0 };
  page.on("request", (r) => { if (new URL(r.url()).pathname === "/gameday/panels") asks.n++; });
  let release;
  const held = new Promise((ok) => (release = ok));
  await page.route("**/gameday/wifi?*", async (route) => { await held; await route.continue(); });
  await page.clock.install();
  await page.goto("/");
  await expect(page.locator("#hostname")).toHaveText("gameday-2f6a70.local");
  return { asks, release };
};

test("the list waits for the page's opening reads, however long they take", async ({ page, request }) => {
  await reset(request, {});
  const { asks, release } = await holdOpening(page);
  await page.clock.runFor(10000);
  expect(asks.n).toBe(0);
  release();
  await expect.poll(() => asks.n).toBeGreaterThan(0);
});

test("an opening read that never answers holds the list for 30 seconds, not for good", async ({ page, request }) => {
  await reset(request, {});
  const { asks, release } = await holdOpening(page);
  await page.clock.runFor(30000);
  await expect.poll(() => asks.n).toBeGreaterThan(0);
  release();
});

test("lists every panel: this one first, then by name, with what each shows and its addresses", async ({ page, request, net }) => {
  // The office heard the garage, which this panel didn't.
  net["192.168.1.21"] = { ...panel("192.168.1.21", "gameday-61dd00", "Office", { page: "Weather" }), panels: [heard("192.168.1.22", "gameday-aba970")] };
  net["192.168.1.22"] = panel("192.168.1.22", "gameday-aba970", "Garage", { line: "Live | HBR 21, IRN 14", update: "2026.12.4" });
  net["192.168.1.23"] = panel("192.168.1.23", "gameday-500ebc", "", { on: false, dark: true });
  await reset(request, { state: { nick: "Living room" }, panels: [heard("192.168.1.21", "gameday-61dd00"), heard("192.168.1.23", "gameday-500ebc")] });
  await page.goto("/");
  await expect(page.locator("#pansPill")).toHaveText("4 panels");
  await open(page);
  await expect(page.locator(".panname a")).toHaveText(["Living room", "Game Day 500ebc", "Garage", "Office"]);
  await expect(card(page, "Living room").locator(".pantag")).toHaveText("You're here");
  await expect(card(page, "Office").locator(".panline")).toHaveText("Showing the weather");
  await expect(card(page, "Garage").locator(".panline")).toHaveText("Live · HBR 21, IRN 14");
  await expect(card(page, "Garage").locator(".panver")).toHaveText("Update ready");
  await expect(card(page, "Game Day 500ebc").locator(".panline")).toHaveText("Panel is off");
  await expect(card(page, "Office").locator(".panaddr")).toHaveText(["192.168.1.21", "gameday-61dd00.local"]);
  await expect(card(page, "Office").locator("canvas")).toBeVisible();
  await expect(card(page, "Game Day 500ebc").locator("canvas")).toBeHidden();
});

test("a card opens that panel on the same tab, and hands over the addresses known here", async ({ page, request, net, baseURL }) => {
  net["192.168.1.21"] = panel("192.168.1.21", "gameday-61dd00", "Office");
  net["192.168.1.22"] = panel("192.168.1.22", "gameday-aba970", "Garage");
  await reset(request, { panels: [heard("192.168.1.21", "gameday-61dd00"), heard("192.168.1.22", "gameday-aba970")] });
  await page.goto("/#teams");
  await expect(page.locator("#pansPill")).toHaveText("3 panels");
  await open(page);
  await expect(page.getByRole("link", { name: "Office" }))
    .toHaveAttribute("href", `http://192.168.1.21:${new URL(baseURL).port}/#teams;p=127.0.0.1,192.168.1.22`);
  await expect(card(page, "Game Day 2f6a70").locator("a")).not.toHaveAttribute("href", /./);
});

test("arriving from another panel's page opens its tab and knows its panels", async ({ page, request, net, asked }) => {
  net["192.168.1.22"] = panel("192.168.1.22", "gameday-aba970", "Garage");
  net["8.8.8.8"] = panel("8.8.8.8", "gameday-000001", "Outside");
  await reset(request, {});  // this panel has heard nobody
  await page.goto("/#device;p=192.168.1.22,8.8.8.8,evil.com");
  await expect(page.locator("#pane-device")).toBeVisible();
  await expect(page.locator("#pansPill")).toHaveText("2 panels");
  expect(new URL(page.url()).hash).toBe("#device");
  // Only addresses a home network uses are asked.
  expect(asked.filter((a) => !a.includes("192.168.1.22"))).toEqual([]);
});

test("the power button switches that panel, and all of them at once", async ({ page, request, net, asked }) => {
  net["192.168.1.21"] = panel("192.168.1.21", "gameday-61dd00", "Office");
  await reset(request, { panels: [heard("192.168.1.21", "gameday-61dd00")] });
  await page.goto("/");
  await expect(page.locator("#pansPill")).toBeVisible();
  await open(page);
  await page.getByRole("button", { name: "Turn Office off" }).click();
  await expect(card(page, "Office").locator(".panline")).toHaveText("Panel is off");
  await expect(page.getByRole("button", { name: "Turn Office on" })).toHaveAttribute("aria-pressed", "false");
  // The button changes with the tap, before the panels are asked, so what
  // reached them is waited for.
  await expect.poll(() => asked).toContain("POST 192.168.1.21/gameday/panels?on=0");
  // One is still on, so the button turns all off, then all on.
  const own = async () => (await (await request.get("/_log")).json()).filter((l) => l.path === "/gameday/panels").map((l) => l.q.on);
  await page.locator("#pansAll").click();
  await expect(page.locator("#pansAll")).toHaveText("Turn all on");
  await expect.poll(own).toEqual(["0"]);
  await page.locator("#pansAll").click();
  await expect(page.locator("#pansAll")).toHaveText("Turn all off");
  await expect.poll(() => net["192.168.1.21"].me.on).toBe(true);
  await expect.poll(own).toEqual(["0", "1"]);
});

test("a panel that stops answering says so with when it was last seen, and can be removed", async ({ page, request, net }) => {
  net["192.168.1.21"] = panel("192.168.1.21", "gameday-61dd00", "Office");
  await reset(request, { panels: [heard("192.168.1.21", "gameday-61dd00")] });
  await page.goto("/");
  await expect(page.locator("#pansPill")).toHaveText("2 panels");
  // A week later, unplugged: the browser remembers it.
  net["192.168.1.21"].down = true;
  await reset(request, {});
  await page.evaluate(() => {
    const kept = JSON.parse(localStorage.getItem("panels"));
    for (const k of kept) k.seen = new Date("2026-12-01T15:12:00-06:00").getTime();
    localStorage.setItem("panels", JSON.stringify(kept));
  });
  await page.clock.setFixedTime(new Date("2026-12-08T12:00:00-06:00"));
  await page.reload();
  await expect(page.locator("#pansPill")).toHaveText("1 panel");
  await open(page);
  await expect(card(page, "Office").locator(".panline")).toHaveText("Last seen Dec 1, 3:12 PM");
  await expect(card(page, "Office").locator(".panshot")).toHaveText("Not answering");
  await expect(card(page, "Office").locator(".panpower")).toBeHidden();
  await page.getByRole("button", { name: "Remove Office from the list" }).click();
  await expect(cards(page)).toHaveCount(1);
  expect(await page.evaluate(() => JSON.parse(localStorage.getItem("panels")).map((k) => k.name))).toEqual(["gameday-2f6a70"]);
});

test("a panel taken off the list stays off while others still name it, and comes back once it answers", async ({ page, request, net, asked }) => {
  net["192.168.1.21"] = panel("192.168.1.21", "gameday-61dd00", "Office");
  // A third panel, since the button that opens the list hides once no other panel is left.
  net["192.168.1.22"] = panel("192.168.1.22", "gameday-aba970", "Kitchen");
  // This panel heard them two seconds ago, and goes on saying so.
  await reset(request, { panels: [heard("192.168.1.21", "gameday-61dd00"), heard("192.168.1.22", "gameday-aba970")] });
  await page.goto("/");
  await expect(page.locator("#pansPill")).toHaveText("3 panels");
  await expect.poll(() => page.evaluate(() => localStorage.getItem("panels"))).toContain("Office");
  net["192.168.1.21"].down = true;
  await page.reload();
  await open(page);
  await expect(card(page, "Office").locator(".panshot")).toHaveText("Not answering");
  await page.getByRole("button", { name: "Remove Office from the list" }).click();
  await expect(cards(page)).toHaveCount(2);
  // Opening the list asks everyone again. Its answer is in once Office's address was tried.
  const tries = () => asked.filter((a) => a.startsWith("GET 192.168.1.21/gameday/panels")).length;
  const again = async () => {
    const n = tries();
    await page.keyboard.press("Escape");
    await open(page);
    await expect.poll(tries).toBeGreaterThan(n);
  };
  await again();
  await again();
  await expect(cards(page)).toHaveCount(2);
  const n = tries();
  await page.reload();
  await expect.poll(tries).toBeGreaterThan(n);
  await open(page);
  await expect(cards(page)).toHaveCount(2);
  // Plugged back in
  net["192.168.1.21"].down = false;
  await again();
  await expect(card(page, "Office").locator(".panpower")).toBeVisible();
});

test("a switched panel's button keeps the tap until that panel's own line catches up", async ({ page, request, net, asked }) => {
  net["192.168.1.21"] = { ...panel("192.168.1.21", "gameday-61dd00", "Office", { teamup: "off", teamask: false }), late: true };
  await reset(request, { state: { teamask: false }, panels: [heard("192.168.1.21", "gameday-61dd00")] });
  await page.clock.install();
  await page.goto("/");
  await expect(page.locator("#pansPill")).toHaveText("2 panels");
  await stopClock(page);
  await open(page);
  const team = page.locator("#pansTeamSw");
  await page.getByRole("button", { name: "Turn Office off" }).click();
  await expect.poll(() => asked).toContain("POST 192.168.1.21/gameday/panels?on=0");
  await team.click();
  await expect(team).toHaveAttribute("aria-pressed", "true");
  // The clock stands still, so the read that opening the list sends leaves right
  // after the taps and gets the old line. Its version says when it was drawn.
  net["192.168.1.21"].before.version = "2026.12.9";
  await page.keyboard.press("Escape");
  await open(page);
  await expect(card(page, "Office").locator(".panver")).toHaveText("v2026.12.9");
  await expect(card(page, "Office").locator(".panline")).toHaveText("Panel is off");
  await expect(page.getByRole("button", { name: "Turn Office on" })).toHaveAttribute("aria-pressed", "false");
  await expect(team).toHaveAttribute("aria-pressed", "true");
  // Later the panel's own word counts: somebody else turned it back on.
  Object.assign(net["192.168.1.21"], { late: false });
  Object.assign(net["192.168.1.21"].me, { on: true, dark: false });
  await expect.poll(async () => {
    await page.clock.runFor(4000);
    return page.getByRole("button", { name: "Turn Office off" }).count();
  }).toBe(1);
});

// Two tabs of this panel's page, each with its own copy of the list, and the
// browser's storage under both.
const twoTabs = async (page) => {
  const tab = await page.context().newPage();
  const errors = [];
  tab.on("pageerror", (e) => errors.push(e.message));
  await tab.goto("/");
  await expect(tab.locator("#pansPill")).toHaveText("3 panels");
  await open(tab);
  return { tab, errors };
};
const kept = (page, key) => page.evaluate((k) => JSON.parse(localStorage.getItem(k)) || [], key);

test("a panel removed in one tab isn't brought back by another", async ({ page, request, net }) => {
  net["192.168.1.21"] = panel("192.168.1.21", "gameday-61dd00", "Office");
  net["192.168.1.22"] = panel("192.168.1.22", "gameday-aba970", "Garage");
  await reset(request, { panels: [heard("192.168.1.21", "gameday-61dd00"), heard("192.168.1.22", "gameday-aba970")] });
  await page.goto("/");
  await expect(page.locator("#pansPill")).toHaveText("3 panels");
  const { tab, errors } = await twoTabs(page);
  await reset(request, {});  // unplugged, and nobody hears it any more
  net["192.168.1.21"].down = true;
  await open(page);
  // The first tab takes it off. The other still has it, and writes the list
  // after each look at the panels.
  await page.getByRole("button", { name: "Remove Office from the list" }).click({ timeout: 20000 });
  await expect(card(page, "Office")).toHaveCount(0);
  await expect(card(tab, "Office")).toHaveCount(0, { timeout: 15000 });
  expect((await kept(tab, "panels")).map((p) => p.name)).not.toContain("gameday-61dd00");
  await page.reload();
  await expect(page.locator("#pansPill")).toHaveText("2 panels");
  // Plugged in again, it answers and is back in both.
  net["192.168.1.21"].down = false;
  await reset(request, { panels: [heard("192.168.1.21", "gameday-61dd00")] });
  await open(page);
  // One taken off is asked by itself, so its own answer is what brings it back
  await expect(card(page, "Office")).toBeVisible({ timeout: 15000 });
  await expect(card(tab, "Office")).toBeVisible({ timeout: 15000 });
  expect(errors).toEqual([]);
});

test("Not yours said in one tab isn't forgotten when another one writes", async ({ page, request, net }) => {
  net["192.168.1.21"] = panel("192.168.1.21", "gameday-61dd00", "Office");
  net["192.168.1.22"] = panel("192.168.1.22", "gameday-aba970", "Garage");
  await reset(request, { state: { teamask: false }, panels: [heard("192.168.1.21", "gameday-61dd00"), heard("192.168.1.22", "gameday-aba970")] });
  const said = Date.now() - 60000;
  await page.addInitScript((at) => { if (!localStorage.getItem("whosepanels")) localStorage.setItem("whosepanels", JSON.stringify([["gameday-61dd00", at]])); }, said);
  await page.goto("/");
  await expect(page.locator("#pansPill")).toHaveText("2 panels");
  await open(page);
  // Another tab says so of the garage's too, once this one has read what's kept.
  await page.evaluate((at) => localStorage.setItem("whosepanels", JSON.stringify([["gameday-61dd00", at - 1], ["gameday-aba970", at]])), said);
  await page.getByRole("button", { name: "Office is mine" }).click();
  const whose = new Map(await kept(page, "whosepanels"));
  expect(whose.get("gameday-aba970")).toBe(said);
  expect(whose.get("gameday-61dd00")).toBeLessThan(-said);  // the tap, the later word
  await expect(card(page, "Garage").locator(".pantag")).toHaveText("Not yours");
});

test("a panel at another panel's old address takes its place", async ({ page, request, net }) => {
  net["192.168.1.21"] = panel("192.168.1.21", "gameday-61dd00", "Office");
  await reset(request, { panels: [heard("192.168.1.21", "gameday-61dd00")] });
  await page.goto("/");
  await expect(page.locator("#pansPill")).toHaveText("2 panels");
  net["192.168.1.21"] = panel("192.168.1.21", "gameday-aba970", "Garage");
  await reset(request, {});
  await page.reload();
  await expect(page.locator("#pansPill")).toHaveText("2 panels");
  await open(page);
  await expect(page.locator(".panname a")).toHaveText(["Game Day 2f6a70", "Garage"]);
});

test("Search the whole network finds a panel nobody heard, and only on a tap", async ({ page, request, net, asked }) => {
  // This panel's own address is 127.0.0.1, so its network is 127.0.0.x here.
  net["127.0.0.40"] = panel("127.0.0.40", "gameday-61dd00", "Office");
  await reset(request, {});
  await page.clock.install();
  await page.goto("/#device");
  await expect(page.locator("#pansHint")).toContainText("Just this one");
  expect(asked).toEqual([]);
  await page.locator("#row-device-panels").click();
  // The search gives each address 1.5 s. With the clock stopped a busy machine
  // can't run that out, and the search ends when all 253 have been asked. The
  // long timeouts are only for a search that never ends.
  await stopClock(page);
  test.setTimeout(180000);
  await page.locator("#pansOpen").click();
  await page.locator("#pansScan").click();
  await expect(page.locator("#pansStatus")).toHaveText("Found 1 more panel", { timeout: 120000 });
  await expect(card(page, "Office")).toBeVisible();
  await expect(page.locator("#pansPill")).toHaveText("2 panels");
});

test("on a phone the list fits the screen", async ({ page, request, net }) => {
  await page.setViewportSize({ width: 320, height: 640 });
  net["192.168.1.21"] = panel("192.168.1.21", "gameday-61dd00", "The upstairs game room, by window", { line: "Rose Bowl | HBR vs IRN | Thu, Jan 1 4:00 PM" });
  await reset(request, { panels: [heard("192.168.1.21", "gameday-61dd00")] });
  await page.goto("/");
  await open(page);
  await expect(cards(page)).toHaveCount(2);
  const sheet = page.locator(".pans-sheet");
  expect(await sheet.evaluate((n) => n.scrollWidth - n.clientWidth)).toBe(0);
  const width = await cards(page).evaluateAll((ns) => ns.map((n) => n.getBoundingClientRect().right));
  for (const r of width) expect(r).toBeLessThanOrEqual(320);
});

// ---- Team up's offer
const teamed = (ip, name, nick, more = {}) => panel(ip, name, nick, { teamup: "off", teamask: true, ...more });
// Opens the page and stops its clock. It gives another panel 4 seconds to answer
// (panels.js WAIT_MS) and asks again a minute later, and a busy machine can take
// longer than that to answer for one, so the offer would miss it.
const arrive = async (page) => {
  await page.clock.install();
  await page.goto("/");
  await stopClock(page);
};
const offer = (page) => page.locator("#teamOffer");
const posts = (asked) => asked.filter((a) => a.startsWith("POST"));
const KITCHEN = "192.168.1.21";
const GARAGE = "192.168.1.22";
const COWBOYS = [{ l: "nfl", id: 6, abbr: "DAL", name: "Dallas Cowboys" }, {}, {}, {}];

test("a second panel brings up Team up's offer: on at both, a touchdown to see, and Undo", async ({ page, request, net, asked }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  await reset(request, { state: { nick: "Den", favs: COWBOYS }, panels: [heard(KITCHEN, "gameday-61dd00")] });
  await arrive(page);
  await expect(offer(page).getByRole("heading")).toHaveText("Two scoreboards here. Want to link them?");
  await page.clock.resume();  // the show and the end of an Undo run on timers
  await expect(offer(page).locator(".ctl label")).toHaveText(["DenYou're here", "KitchenNot yours? Switch it off."]);
  await expect(offer(page).locator("canvas")).toHaveCount(2);
  await offer(page).getByRole("button", { name: "Link them" }).click();
  await expect(offer(page).getByRole("heading")).toHaveText("Your scoreboards are linked now");
  expect(posts(asked)).toEqual([`POST ${KITCHEN}/gameday/panels?teamup=split`]);
  const state = async () => (await request.get("/gameday/state")).json();
  expect(await state()).toMatchObject({ teamup: "split", teamask: false });
  // The show waits until the panels have heard each other.
  await offer(page).getByRole("button", { name: "Show me a touchdown" }).click();
  await expect.poll(async () => (await (await request.get("/_log")).json()).some((e) => e.q && e.q.celebnow === "nfl:6")).toBe(true);
  await offer(page).getByRole("button", { name: "Undo" }).click();
  await expect(offer(page).getByRole("heading")).toHaveText("OK, each panel stays on its own");
  expect(net[KITCHEN].me.teamup).toBe("off");
  expect(await state()).toMatchObject({ teamup: "off", teamask: false });
  await page.reload();
  await stopClock(page);
  await expect(page.locator("#pansPill")).toHaveText("2 panels");
  await expect(offer(page)).toBeHidden();
});

test("No thanks is asked once, and leaves a neighbor's panel alone", async ({ page, request, net, asked }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  net[GARAGE] = teamed(GARAGE, "gameday-aba970", "Next door");
  await reset(request, { panels: [heard(KITCHEN, "gameday-61dd00"), heard(GARAGE, "gameday-aba970")] });
  await arrive(page);
  await expect(offer(page).getByRole("heading")).toHaveText("Three scoreboards here. Want to link them?");
  await page.getByRole("button", { name: "Link Next door" }).click();
  await offer(page).getByRole("button", { name: "No thanks" }).click();
  await expect(offer(page).getByRole("heading")).toHaveText("OK, each panel stays on its own");
  expect(posts(asked)).toEqual([`POST ${KITCHEN}/gameday/panels?teamask=0`]);
  await page.locator("#tab-teams").click();
  await page.locator("#tab-board").click();
  await expect(offer(page)).toBeHidden();
  // Still in the panel list, for later.
  await open(page);
  await page.getByRole("button", { name: "Link scoreboards", exact: true }).click();
  await expect(page.locator("#pansTeamSw")).toHaveClass(/on/);
  expect(net[KITCHEN].me.teamup).toBe("split");
});

for (const [device, viewport] of [["phone", { width: 390, height: 844 }], ["computer", { width: 1280, height: 900 }]]) {
  test(`Team up's offer comes up under the live picture on a ${device}, which stays where it was`, async ({ page, request, net }) => {
    await page.setViewportSize(viewport);
    net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
    // First with no other panel on the network, for where the picture goes.
    await reset(request, { picture: true, screen: "64x64" });
    await page.clock.install();
    await page.goto("/");
    const mirror = page.locator("#mirror");
    await expect(mirror).toBeVisible();
    await expect(offer(page)).toBeHidden();
    // From the top of Home: the header grows a line on a phone, for its "2 panels" button.
    const top = () => mirror.evaluate((n) => n.getBoundingClientRect().top - document.querySelector("#home").getBoundingClientRect().top);
    const was = await top();
    await reset(request, { picture: true, screen: "64x64", panels: [heard(KITCHEN, "gameday-61dd00")] });
    await page.reload();
    await stopClock(page);
    await expect(offer(page)).toBeVisible();
    await page.clock.resume();
    await expect(mirror).toBeVisible();
    expect(await top()).toBeCloseTo(was, 1);
    const under = await page.locator("#board").evaluate((n) => n.getBoundingClientRect().bottom);
    expect(await offer(page).evaluate((n) => n.getBoundingClientRect().top)).toBeGreaterThanOrEqual(under);
  });
}

test("nobody picked, nothing to turn on", async ({ page, request, net }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  await reset(request, { panels: [heard(KITCHEN, "gameday-61dd00")] });
  await arrive(page);
  await page.getByRole("button", { name: "Link Kitchen" }).click();
  await expect(offer(page).getByRole("button", { name: "Link them" })).toBeDisabled();
});

test("with only a neighbor's panel here the offer doesn't come back", async ({ page, request, net }) => {
  net[GARAGE] = teamed(GARAGE, "gameday-aba970", "Next door");
  await reset(request, { panels: [heard(GARAGE, "gameday-aba970")] });
  await page.goto("/");
  const theirs = page.getByRole("button", { name: "Link Next door" });
  await theirs.click();
  // The card stays while it's being answered, so a wrong tap can be taken back.
  await expect(theirs).toHaveAttribute("aria-pressed", "false");
  await expect(offer(page).getByRole("button", { name: "Link them" })).toBeDisabled();
  await theirs.click();
  await expect(offer(page).getByRole("button", { name: "Link them" })).toBeEnabled();
  await theirs.click();
  await expect(theirs).toHaveAttribute("aria-pressed", "false");
  // Nobody to team up with, so the next visit doesn't ask.
  await page.reload();
  await open(page);
  await expect(card(page, "Next door").locator(".pantag")).toHaveText("Not yours");
  await expect(offer(page)).toBeHidden();
  // A panel of the owner's own brings the question back.
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  await reset(request, { panels: [heard(GARAGE, "gameday-aba970"), heard(KITCHEN, "gameday-61dd00")] });
  await page.reload();
  await expect(offer(page).getByRole("button", { name: "Link them" })).toBeEnabled();
});

test("a panel put beside a team is asked to join it, the way the team plays", async ({ page, request, net, asked }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen", { teamup: "same", teamask: false });
  await reset(request, { panels: [heard(KITCHEN, "gameday-61dd00")] });
  await arrive(page);
  await expect(offer(page).getByRole("heading")).toHaveText("Link this scoreboard to your others?");
  await offer(page).getByRole("button", { name: "Link it" }).click();
  await expect(offer(page).getByRole("heading")).toHaveText("Your scoreboards are linked now");
  expect(await (await request.get("/gameday/state")).json()).toMatchObject({ teamup: "same" });
  expect(posts(asked)).toEqual([]);
});

test("a panel that hears nobody after joining is told about the Link word and the Wi-Fi", async ({ page, request, net }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen", { teamup: "split", teamask: false });
  await reset(request, { panels: [heard(KITCHEN, "gameday-61dd00")] });
  // The others are signed with a word this panel doesn't have, so it hears none of them.
  await page.route("**/gameday/state?*", async (route) => {
    const response = await route.fetch();
    await route.fulfill({ response, json: { ...(await response.json()), team: [] } });
  });
  await page.clock.install();
  await page.goto("/");
  await offer(page).getByRole("button", { name: "Link it" }).click();
  await expect(page.locator("#toText")).toHaveText("They find each other in a few seconds.");
  await expect.poll(async () => {
    await page.clock.runFor(5000);
    return page.locator("#toText").textContent();
  }).toBe("They haven't heard each other yet. If the others have a Link word, set the same one on the Teams tab. If not, your Wi-Fi may keep devices apart.");
});

test("a panel that doesn't take it is named, and this one stays off", async ({ page, request, net }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  await reset(request, { panels: [heard(KITCHEN, "gameday-61dd00")] });
  await arrive(page);
  await expect(offer(page)).toBeVisible();
  net[KITCHEN].down = true;
  await offer(page).getByRole("button", { name: "Link them" }).click();
  await expect(page.locator("#toast")).toHaveText("Kitchen did not respond. Try again.");
  expect(await (await request.get("/gameday/state")).json()).toMatchObject({ teamup: "off", teamask: true });
});

test("a panel switched off on the card stays out of the list's Team up switch, Turn all off and the count", async ({ page, request, net, asked }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  net[GARAGE] = teamed(GARAGE, "gameday-aba970", "Next door");
  await reset(request, { panels: [heard(KITCHEN, "gameday-61dd00"), heard(GARAGE, "gameday-aba970")] });
  await page.goto("/");
  await expect(offer(page).getByRole("heading")).toHaveText("Three scoreboards here. Want to link them?");
  await page.getByRole("button", { name: "Link Next door" }).click();
  await offer(page).getByRole("button", { name: "Link them" }).click();
  await expect(offer(page).getByRole("heading")).toHaveText("Your scoreboards are linked now");
  // Kept by the browser: a reload doesn't bring it back in.
  await page.reload();
  await expect(page.locator("#pansPill")).toHaveText("2 panels");
  await open(page);
  await expect(page.locator("#pansSub")).toHaveText("2 on this network, and 1 not yours");
  await expect(card(page, "Next door").locator(".pantag")).toHaveText("Not yours");
  // The owner's two are a team, so the switch is on, and a tap turns only those off.
  const sw = page.locator("#pansTeamSw");
  await expect(sw).toHaveAttribute("aria-pressed", "true");
  await sw.click();
  await expect(sw).toHaveAttribute("aria-pressed", "false");
  expect(net[KITCHEN].me.teamup).toBe("off");
  await page.locator("#pansAll").click();
  await expect(page.locator("#pansAll")).toHaveText("Turn all on");
  await expect.poll(() => net[KITCHEN].me.on).toBe(false);
  expect(net[GARAGE].me).toMatchObject({ on: true, teamup: "off" });
  expect(posts(asked).filter((a) => a.includes(GARAGE))).toEqual([]);
  // Another panel's page keeps its own, so the link hands it over.
  await expect(page.getByRole("link", { name: "Kitchen" })).toHaveAttribute("href", /#board;p=[^#]*,not:gameday-aba970:[0-9a-z]+$/);
  // Switched off by mistake: back in with a tap.
  await page.getByRole("button", { name: "Next door is mine" }).click();
  await expect(page.locator("#pansPill")).toHaveText("3 panels");
  await expect(card(page, "Next door").locator(".pantag")).toBeHidden();
});

test("a link from another panel's page says which ones aren't the owner's", async ({ page, request, net }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  net[GARAGE] = teamed(GARAGE, "gameday-aba970", "Next door");
  await reset(request, { state: { teamask: false }, panels: [heard(GARAGE, "gameday-aba970")] });
  await page.goto(`/#device;p=${KITCHEN},not:gameday-aba970:${Date.now().toString(36)}`);
  await expect(page.locator("#pansPill")).toHaveText("2 panels");
  await open(page);
  await expect(card(page, "Next door").locator(".pantag")).toHaveText("Not yours");
  await expect(card(page, "Kitchen").locator(".pantag")).toBeHidden();
});

test("It's mine isn't undone by a link that still has the older word, and a link can't fill the browser's storage", async ({ page, request, net }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  net[GARAGE] = teamed(GARAGE, "gameday-aba970", "Next door");
  await reset(request, { state: { teamask: false }, panels: [heard(KITCHEN, "gameday-61dd00"), heard(GARAGE, "gameday-aba970")] });
  // A link opened from another panel's page is a new load; the same page with another hash wouldn't be.
  const follow = async (words) => {
    await page.goto("about:blank");
    await page.goto("/#board;p=" + words);
    await expect(page.locator("#pansPill")).toBeVisible();
    await open(page);
    await expect(card(page, "Next door").locator(".panver")).not.toBeEmpty();
  };
  const tag = card(page, "Next door").locator(".pantag");
  const old = "not:gameday-aba970:" + (Date.now() - 60000).toString(36);
  await follow(old);
  await expect(tag).toHaveText("Not yours");
  await page.getByRole("button", { name: "Next door is mine" }).click();
  await expect(tag).toBeHidden();
  // The other panel's page never heard of that tap, so its link has the old word
  await follow(old);
  await expect(tag).toBeHidden();
  // This page's link takes the tap along
  await expect(page.getByRole("link", { name: "Kitchen" })).toHaveAttribute("href", /,own:gameday-aba970:[0-9a-z]+$/);
  // Names nobody has, and ones that are no names
  const many = Array.from({ length: 200 }, (_, i) => `not:made-up-${i}:1`);
  await follow([...many, "not:<b>:1", "not:gameday-61dd00", "not:gameday-61dd00:" + "z".repeat(12)].join());
  await expect(card(page, "Kitchen").locator(".pantag")).toBeHidden();
  const kept = await page.evaluate(() => JSON.parse(localStorage.getItem("whosepanels")));
  expect(kept).toHaveLength(24);
  expect(kept.map(([name]) => name)).toContain("gameday-aba970");
});

test("Undo stays, and names the panel, until every one has answered", async ({ page, request, net }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  await reset(request, { state: { nick: "Den" }, panels: [heard(KITCHEN, "gameday-61dd00")] });
  await page.goto("/");
  await offer(page).getByRole("button", { name: "Link them" }).click();
  await expect(offer(page).getByRole("heading")).toHaveText("Your scoreboards are linked now");
  const undo = offer(page).getByRole("button", { name: "Undo" });
  const teamup = async () => (await (await request.get("/gameday/state")).json()).teamup;
  // The other one misses it.
  net[KITCHEN].down = true;
  await undo.click();
  await expect(offer(page).getByRole("heading")).toHaveText("Kitchen is still linked");
  await expect(page.locator("#toText")).toHaveText("It didn't answer. Undo asks again.");
  expect(await teamup()).toBe("off");
  expect(net[KITCHEN].me.teamup).toBe("split");
  net[KITCHEN].down = false;
  await undo.click();
  await expect(offer(page).getByRole("heading")).toHaveText("OK, each panel stays on its own");
  expect(net[KITCHEN].me.teamup).toBe("off");
});

test("Undo stays when this panel is the one that missed it", async ({ page, request, net }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  await reset(request, { state: { nick: "Den" }, panels: [heard(KITCHEN, "gameday-61dd00")] });
  await page.goto("/");
  await offer(page).getByRole("button", { name: "Link them" }).click();
  await expect(offer(page).getByRole("heading")).toHaveText("Your scoreboards are linked now");
  const undo = offer(page).getByRole("button", { name: "Undo" });
  const refuse = (route) => route.fulfill({ status: 500, body: "" });
  await page.route("**/gameday/set?*", refuse);
  await undo.click();
  await expect(offer(page).getByRole("heading")).toHaveText("Den is still linked");
  expect(net[KITCHEN].me.teamup).toBe("off");
  await page.unroute("**/gameday/set?*", refuse);
  await undo.click();
  await expect(offer(page).getByRole("heading")).toHaveText("OK, each panel stays on its own");
  expect((await (await request.get("/gameday/state")).json()).teamup).toBe("off");
});

test("a panel that missed Link them is named on the card, and asked again", async ({ page, request, net }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  net[GARAGE] = teamed(GARAGE, "gameday-aba970", "Garage");
  await reset(request, { panels: [heard(KITCHEN, "gameday-61dd00"), heard(GARAGE, "gameday-aba970")] });
  await page.goto("/");
  await expect(offer(page).getByRole("heading")).toHaveText("Three scoreboards here. Want to link them?");
  net[GARAGE].down = true;
  await offer(page).getByRole("button", { name: "Link them" }).click();
  await expect(offer(page).getByRole("heading")).toHaveText("Garage is not linked yet");
  expect(net[KITCHEN].me.teamup).toBe("split");
  net[GARAGE].down = false;
  await offer(page).getByRole("button", { name: "Try again" }).click();
  await expect(offer(page).getByRole("heading")).toHaveText("Your scoreboards are linked now");
  expect(net[GARAGE].me.teamup).toBe("split");
  // Undo takes that one off too.
  await offer(page).getByRole("button", { name: "Undo" }).click();
  await expect(offer(page).getByRole("heading")).toHaveText("OK, each panel stays on its own");
  expect([net[KITCHEN].me.teamup, net[GARAGE].me.teamup]).toEqual(["off", "off"]);
});

test("Undo asks a panel that joined and whose answer never came", async ({ page, request, net }) => {
  net[KITCHEN] = teamed(KITCHEN, "gameday-61dd00", "Kitchen");
  net[GARAGE] = teamed(GARAGE, "gameday-aba970", "Garage");
  await reset(request, { panels: [heard(KITCHEN, "gameday-61dd00"), heard(GARAGE, "gameday-aba970")] });
  await page.goto("/");
  await expect(offer(page).getByRole("heading")).toHaveText("Three scoreboards here. Want to link them?");
  net[GARAGE].mute = true;
  await offer(page).getByRole("button", { name: "Link them" }).click();
  await expect(offer(page).getByRole("heading")).toHaveText("Garage is not linked yet");
  expect(net[GARAGE].me.teamup).toBe("split");  // it did join
  // Out of reach for the first Undo: nobody knows which it is.
  net[GARAGE].down = true;
  const undo = offer(page).getByRole("button", { name: "Undo" });
  await undo.click();
  await expect(offer(page).getByRole("heading")).toHaveText("Garage may still be linked");
  await expect(page.locator("#toText")).toHaveText("It didn't answer. Undo asks again.");
  expect(net[KITCHEN].me.teamup).toBe("off");
  Object.assign(net[GARAGE], { down: false, mute: false });
  await undo.click();
  await expect(offer(page).getByRole("heading")).toHaveText("OK, each panel stays on its own");
  expect(net[GARAGE].me.teamup).toBe("off");
});

for (const [why, other, state] of [
  ["answered at the other panel", { teamup: "off", teamask: false }, {}],
  ["the other panel needs an update first", {}, {}],
  ["this panel's firmware has no offer", { teamup: "off", teamask: true }, { teamask: null }],
  ["this panel isn't set up yet", { teamup: "off", teamask: true }, { setup: false }],
])
  test("no offer: " + why, async ({ page, request, net }) => {
    net[KITCHEN] = panel(KITCHEN, "gameday-61dd00", "Kitchen", other);
    await reset(request, { state, panels: [heard(KITCHEN, "gameday-61dd00")] });
    await arrive(page);
    await expect(page.locator("#pansPill")).toHaveText("2 panels");
    await expect(offer(page)).toBeHidden();
  });
