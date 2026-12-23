// The list of the other panels on the network (firmware/web/panels.js finds
// them, app.js draws them) against mock_device.py as this panel. The others
// are answered here, at addresses a home network uses, in the shape
// panels_near.h writes.
const base = require("@playwright/test");
const { expect } = base;

const PORT = Number(process.env.MOCK_PORT) || 8791;
const CORS = { "Access-Control-Allow-Origin": "*", "Access-Control-Expose-Headers": "X-Frame-Seq, X-Frame-Size" };

// Panels at other addresses: net[ip] is one's line, {down: true} one that
// doesn't answer. asked is every request that went to one.
const test = base.test.extend({
  net: async ({}, use) => use({}),
  asked: async ({}, use) => use([]),
  page: async ({ page, baseURL, net, asked }, use) => {
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    await page.route((url) => url.origin !== new URL(baseURL).origin, (route) => {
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
        p.me.on = url.searchParams.get("on") === "1";
        p.me.dark = !p.me.on;
        return route.fulfill({ json: { ok: true }, headers: CORS });
      }
      return route.fulfill({ json: { me: p.me, panels: p.panels || [], looking: false }, headers: CORS });
    });
    await page.route("https://site.api.espn.com/**", (route) => route.fulfill({ json: { events: [] } }));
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

test("a card opens that panel on the same tab, and hands over the addresses known here", async ({ page, request, net }) => {
  net["192.168.1.21"] = panel("192.168.1.21", "gameday-61dd00", "Office");
  net["192.168.1.22"] = panel("192.168.1.22", "gameday-aba970", "Garage");
  await reset(request, { panels: [heard("192.168.1.21", "gameday-61dd00"), heard("192.168.1.22", "gameday-aba970")] });
  await page.goto("/#teams");
  await expect(page.locator("#pansPill")).toHaveText("3 panels");
  await open(page);
  await expect(page.getByRole("link", { name: "Office" }))
    .toHaveAttribute("href", `http://192.168.1.21:${PORT}/#teams;p=127.0.0.1,192.168.1.22`);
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
  expect(asked).toContain("POST 192.168.1.21/gameday/panels?on=0");
  // One is still on, so the button turns all off, then all on.
  await page.locator("#pansAll").click();
  await expect(page.locator("#pansAll")).toHaveText("Turn all on");
  await page.locator("#pansAll").click();
  await expect(page.locator("#pansAll")).toHaveText("Turn all off");
  expect(net["192.168.1.21"].me.on).toBe(true);
  const log = await (await request.get("/_log")).json();
  expect(log.filter((l) => l.path === "/gameday/panels").map((l) => l.q.on)).toEqual(["0", "1"]);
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
  await page.goto("/#device");
  await expect(page.locator("#pansHint")).toContainText("Just this one");
  expect(asked).toEqual([]);
  await page.locator("#pansOpen").click();
  await page.locator("#pansScan").click();
  await expect(page.locator("#pansStatus")).toHaveText("Found 1 more panel");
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
