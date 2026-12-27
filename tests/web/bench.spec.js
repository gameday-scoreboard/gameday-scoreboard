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

const teamed = (ip, name, nick, more = {}) => panel(ip, name, nick, { teamup: "off", teamask: true, ...more });
const offer = (page) => page.locator("#teamOffer");
const posts = (asked) => asked.filter((a) => a.startsWith("POST"));
const KITCHEN = "192.168.1.21";
const GARAGE = "192.168.1.22";
const oldPower = async ({ page, request, net, asked }) => {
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
};
const oldKitchen = async ({ page, request, net, asked }) => {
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
  expect(net[KITCHEN].me.on).toBe(false);
  expect(net[GARAGE].me).toMatchObject({ on: true, teamup: "off" });
  expect(posts(asked).filter((a) => a.includes(GARAGE))).toEqual([]);
  // Another panel's page keeps its own, so the link hands it over.
  await expect(page.getByRole("link", { name: "Kitchen" })).toHaveAttribute("href", /#board;p=[^#]*,not:gameday-aba970:[0-9a-z]+$/);
  // Switched off by mistake: back in with a tap.
  await page.getByRole("button", { name: "Next door is mine" }).click();
  await expect(page.locator("#pansPill")).toHaveText("3 panels");
  await expect(card(page, "Next door").locator(".pantag")).toBeHidden();
};
const newPower = async ({ page, request, net, asked }) => {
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
};
const newKitchen = async ({ page, request, net, asked }) => {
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
};

const hold = (page, baseURL, who) => page.route("**/gameday/panels?on=*", async (route) => {
  const own = new URL(route.request().url()).origin === new URL(baseURL).origin;
  if (own === (who === "own")) await new Promise((ok) => setTimeout(ok, 1500));
  await route.fallback();
});
const slow = async (page) => (await page.context().newCDPSession(page)).send("Emulation.setCPUThrottlingRate", { rate: 20 });
const first = (e) => (e ? "FAILED " + e.message.replace(/\x1b\[[0-9;]*m/g, "").split("\n").filter(Boolean).slice(0, 6).join(" | ") : "passed");
const runs = [["power, own answer held", oldPower, newPower, "own"], ["power, other panel held", oldPower, newPower, "other"], ["kitchen, other panel held", oldKitchen, newKitchen, "other"]];
for (const [name, was, now, who] of runs) {
  for (const i of [1, 2, 3]) {
    test(`${name} ${i}: before`, async ({ page, request, net, asked, baseURL }) => {
      await hold(page, baseURL, who);
      const e = await was({ page, request, net, asked }).then(() => null, (x) => x);
      console.log(`BENCH before | ${name} ${i} | ${first(e)}`);
      expect(e, "the old test fails when an answer is late").not.toBeNull();
      await page.unrouteAll({ behavior: "ignoreErrors" });
    });
    test(`${name} ${i}: after`, async ({ page, request, net, asked, baseURL }) => {
      await hold(page, baseURL, who);
      await now({ page, request, net, asked });
      console.log(`BENCH after | ${name} ${i} | passed`);
    });
  }
}
for (let i = 1; i <= 20; i++) {
  test(`slowed 20 times, before ${i}`, async ({ page, request, net, asked }) => {
    await slow(page);
    const e = await oldPower({ page, request, net, asked }).then(() => null, (x) => x);
    console.log(`BENCH slowed before ${i} | ${first(e)}`);
  });
  test(`slowed 20 times, after ${i}`, async ({ page, request, net, asked }) => {
    await slow(page);
    await newPower({ page, request, net, asked });
    console.log(`BENCH slowed after ${i} | passed`);
  });
  test(`slowed 20 times, kitchen after ${i}`, async ({ page, request, net, asked }) => {
    await slow(page);
    await newKitchen({ page, request, net, asked });
    console.log(`BENCH slowed kitchen after ${i} | passed`);
  });
}
