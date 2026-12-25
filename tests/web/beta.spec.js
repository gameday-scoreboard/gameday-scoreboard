// The pop-up a panel on the beta gets once per beta: what changed and what
// to try, from the notes scripts/beta_notes.py puts on the site.
const base = require("@playwright/test");
const { expect } = base;

const NOTES = "https://install.gameday-scoreboard.com/firmware/waveshare-beta/beta-notes.json";
const V = "2026.12.3-beta.3400";
const DOC = {
  v: 1, version: V, new: ["Two games fit on screen at once.", "Weather has a <b>new</b> look."],
  changes: ["📺 Two games", "🌤️ Weather", "⛳ Golf", "🏁 F1"],
  try: [1, 2, 3, 4].map((n) => ({ do: `Try thing ${n}.`, see: n === 2 ? "" : `Thing ${n} happens.` })),
};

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
// Serves the notes and counts the reads.
const notes = async (page, answer = { json: DOC }) => {
  const reads = { n: 0 };
  await page.route(NOTES, (route) => { reads.n++; return route.fulfill(answer); });
  return reads;
};
const panel = (request, data = {}) => request.post("/_reset", { data: { state: { version: "v" + V, beta: true, ...data } } });
const box = (page) => page.locator("#betaModal");
// The page has drawn the panel's state, so a pop-up that was due has been asked for.
const drawn = (page) => expect(page.locator("#betaRow")).not.toHaveAttribute("hidden", "");

test("A new beta says what changed and what to try, once", async ({ page, request }) => {
  await panel(request);
  const reads = await notes(page);
  await page.goto("/");
  await expect(box(page)).toBeVisible();
  await expect(box(page).locator("h2")).toHaveText("New beta: v" + V);
  await expect(box(page).locator("ul").first().locator("li")).toHaveText(DOC.new);
  await expect(box(page).locator("li.try b")).toHaveText(["Try thing 1.", "Try thing 2.", "Try thing 3."]);
  await expect(box(page).locator("li.try span")).toHaveText(["Thing 1 happens.", "Thing 3 happens."]);
  await expect(box(page).getByRole("button", { name: /Works|^Broken/ })).toHaveCount(0);
  await box(page).getByRole("button", { name: "Show all 4" }).first().click();
  await expect(box(page).locator("ul").first().locator("li")).toHaveText(DOC.changes);
  await box(page).getByRole("button", { name: "Show all 4" }).click();
  await expect(box(page).locator("li.try")).toHaveCount(4);
  await page.getByRole("button", { name: "Got it" }).click();
  await expect(box(page)).toBeHidden();
  await page.reload();
  await drawn(page);
  expect(reads.n).toBe(1);
  await expect(box(page)).toBeHidden();
});

test("A short changelog can be read too, when the summary is as long", async ({ page, request }) => {
  await panel(request);
  await notes(page, { json: { ...DOC, changes: ["🌤️ Weather"], try: [] } });
  await page.goto("/");
  await expect(box(page).locator("li")).toHaveText(DOC.new);
  await box(page).getByRole("button", { name: "Show all 1" }).click();
  await expect(box(page).locator("li")).toHaveText(["🌤️ Weather"]);
});

test("With no new summary the changes are listed, with nothing more to show", async ({ page, request }) => {
  await panel(request);
  await notes(page, { json: { ...DOC, new: [], changes: ["🌤️ Weather", "⛳ Golf"], try: [] } });
  await page.goto("/");
  await expect(box(page).locator("li")).toHaveText(["🌤️ Weather", "⛳ Golf"]);
  await expect(box(page).getByRole("button", { name: /Show all/ })).toHaveCount(0);
});

test("The next beta shows its own", async ({ page, request }) => {
  await panel(request);
  await notes(page);
  await page.addInitScript(() => { if (!localStorage.getItem("betaSeen")) localStorage.setItem("betaSeen", "2026.12.3-beta.3300"); });
  await page.goto("/");
  await expect(box(page)).toBeVisible();
  await page.keyboard.press("Escape");
  await expect(box(page)).toBeHidden();
  expect(await page.evaluate(() => localStorage.getItem("betaSeen"))).toBe(V);
});

test("Something's broken opens Report a problem", async ({ page, request }) => {
  await panel(request);
  await notes(page);
  await page.goto("/");
  await page.getByRole("button", { name: "Something's broken" }).click();
  await expect(box(page)).toBeHidden();
  await expect(page.locator("#reportModal")).toBeVisible();
});

test("It waits for an open sheet to close", async ({ page, request }) => {
  await panel(request);
  let send;
  const held = new Promise((r) => { send = r; });
  await page.route(NOTES, async (route) => { await held; await route.fulfill({ json: DOC }); });
  await page.goto("/");
  await drawn(page);
  await page.evaluate(() => {
    const sheet = document.createElement("div");
    sheet.className = "lsheet";
    document.body.appendChild(sheet);
  });
  const answered = page.waitForResponse(NOTES);
  send();
  await (await answered).finished();
  await page.evaluate(() => fetch("/gameday/state").then((r) => r.text()));
  await expect(box(page)).toBeHidden();
  await page.evaluate(() => document.querySelector(".lsheet").remove());
  await request.post("/_push");
  await expect(box(page)).toBeVisible();
});

test("A beta that lands while the last one's notes are open still gets its own", async ({ page, request }) => {
  await panel(request);
  const next = "2026.12.3-beta.3500";
  let doc = DOC;
  await page.route(NOTES, (route) => route.fulfill({ json: doc }));
  await page.goto("/");
  await expect(box(page).locator("h2")).toHaveText("New beta: v" + V);
  doc = { ...DOC, version: next };
  const read = page.waitForResponse(NOTES);
  await panel(request, { version: "v" + next });
  await request.post("/_push");
  await read;
  await page.getByRole("button", { name: "Got it" }).click();
  expect(await page.evaluate(() => localStorage.getItem("betaSeen"))).toBe(V);
  await request.post("/_push");
  await expect(box(page).locator("h2")).toHaveText("New beta: v" + next);
  await expect(box(page)).toBeVisible();
});

for (const [name, data] of [["Follow beta off", { beta: false }], ["a release with Follow beta on", { version: "v2026.12.3" }]]) {
  test(`No pop-up, and nothing read, with ${name}`, async ({ page, request }) => {
    await panel(request, data);
    const reads = await notes(page);
    await page.goto("/");
    await drawn(page);
    await expect(box(page)).toBeHidden();
    expect(reads.n).toBe(0);
  });
}

for (const [name, answer] of [["another beta's notes", { json: { ...DOC, version: "2026.12.3-beta.3401" } }],
  ["no notes on the site", { status: 404, body: "" }], ["notes cut off", { body: '{"v": 1, "ver' }]]) {
  test(`No pop-up with ${name}`, async ({ page, request }) => {
    await panel(request);
    const reads = await notes(page, answer);
    await page.goto("/");
    await drawn(page);
    await expect.poll(() => reads.n).toBe(1);
    // The answer has been handled once a later request has come back.
    await page.evaluate(() => fetch("/gameday/state").then((r) => r.text()));
    expect(await page.evaluate(() => localStorage.getItem("betaSeen"))).toBeNull();
    await expect(box(page)).toBeHidden();
  });
}
