// The panel's own list of screens on Home: shown when the panel's state carries
// one ("rots"), in place of the Showing tiles.
const fs = require("fs");
const base = require("@playwright/test");
const ways = require("./ways");
const { expect } = base;

// Answer every off-device request locally so the suite needs no network.
// ESPN's scoreboard feeds the picker's "On now" tab and has no games unless a test routes one.
// Uncaught page errors fail the test.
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

// wifi: the saved network list the mock answers with; undefined keeps the
// mock's default, null is firmware without the list.
const reset = (request, state, fail, wifi) =>
  request.post("/_reset", { data: wifi === undefined ? { state, fail } : { state, fail, wifi } });
// The panel's next board update: Game Status on every open event stream.
const push = (request, name = "Game Status", state) =>
  request.post("/_push?name=" + encodeURIComponent(name) + (state ? "&state=" + encodeURIComponent(state) : ""));
const sets = async (request) => (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/set").map((p) => p.q);
const expectSet = (request, params) => expect.poll(() => sets(request)).toContainEqual(params);
const deviceState = async (request) => (await request.get("/gameday/state")).json();
const pickPage = (page, name) => page.request.post("/select/Select%20Page/set?option=" + encodeURIComponent(name));
const pageTiles = (page) => page.getByRole("group", { name: "Showing" });

// The list as the page draws it: "Weather/60 Clock/30*", the one up starred.
const rotRows = (page) => page.locator(".rotrow").evaluateAll((rows) => rows.map((r) =>
  r.querySelector("b").textContent + "/" + r.querySelector("select").value + (r.classList.contains("on") ? "*" : "")).join(" "));
const rotDeck = (page, what, next) => Promise.all([
  expect(page.locator("#rotWhat")).toHaveText(what), expect(page.locator("#rotNext")).toHaveText(next)]);
const addTo = async (page, ...names) => {
  await page.getByRole("button", { name: "+ Add" }).click();
  for (const name of names) await page.getByRole("dialog").getByRole("button", { name: "Add " + name, exact: true }).click();
  await page.getByRole("dialog").getByRole("button", { name: "Done" }).click();
};

test("the list: what is up is all of it, then adding, the order, times, keeping one up, play and taking out", async ({ page, request }) => {
  await reset(request, { rots: "My rotation=scoreboard|60" });
  for (const f of ["box_d2.gif", "blue.png"])
    await request.post("/gameday/picture", { data: fs.readFileSync(require("path").join(__dirname, "../fixtures/pictures", f)) });
  await page.goto("/");
  await expect.poll(() => rotRows(page)).toBe("Scoreboard/60*");
  await rotDeck(page, "Scoreboard", "The only one in your list, so it stays up");
  await expect(page.locator("#rotPlay")).toBeHidden();
  await expect(page.getByRole("button", { name: "Take out Scoreboard" })).toBeDisabled();
  await expect(pageTiles(page)).toBeHidden();
  // The first one added starts it
  await addTo(page, "Weather", "Picture 1", "Clock");
  await expect.poll(async () => (await deviceState(request)).rots).toMatch(/^My rotation=scoreboard\|60,weather\|60,pic:\d+\|20,clock\|60$/);
  await expect.poll(async () => (await deviceState(request)).rot).toBe(true);
  await expect.poll(() => rotRows(page)).toBe("Scoreboard/60* Weather/60 Picture 1/20 Clock/60");
  await rotDeck(page, "Scoreboard", /hen Weather$/);
  // The one up stays the one up when another moves over it
  await page.getByRole("button", { name: "Move up Weather" }).click();
  await expect.poll(() => rotRows(page)).toBe("Weather/60 Scoreboard/60* Picture 1/20 Clock/60");
  await page.getByLabel("How long Clock stays up").selectOption("300");
  await expect.poll(async () => (await deviceState(request)).rots).toMatch(/^My rotation=weather\|60,scoreboard\|60,pic:\d+\|20,clock\|300$/);
  // A tap on a picture keeps it up until play
  await page.getByRole("button", { name: "Keep Picture 1 up" }).click();
  await expectSet(request, { rothold: expect.stringMatching(/^3:pic:\d+$/) });
  await expect.poll(() => rotRows(page)).toBe("Weather/60 Scoreboard/60 Picture 1/20* Clock/300");
  await rotDeck(page, "Picture 1", "Stays up until you press play");
  await page.getByRole("button", { name: "Play the list" }).click();
  await expectSet(request, { rothold: "0" });
  await rotDeck(page, "Picture 1", /hen Clock$/);
  await expect.poll(async () => (await deviceState(request)).rothold).toBe(false);
  // Pause keeps the one up now
  await page.getByRole("button", { name: "Keep this one up" }).click();
  await expect.poll(async () => { const s = await deviceState(request); return [s.rothold, s.rotrow]; }).toEqual([true, 3]);
  // Taking it out goes on with the rest
  await page.getByRole("button", { name: "Take out Picture 1" }).click();
  await expect.poll(() => rotRows(page)).toBe("Weather/60 Scoreboard/60 Clock/300*");
  await expect.poll(async () => { const s = await deviceState(request); return [s.rothold, s.rotrow]; }).toEqual([false, 3]);
  await expect.poll(() => rotRows(page)).toBe("Weather/60 Scoreboard/60 Clock/300*");
  // Down to the Scoreboard alone, the panel is as it is with no list; one more starts it again
  await page.getByRole("button", { name: "Take out Weather" }).click();
  await page.getByRole("button", { name: "Take out Clock" }).click();
  await expect.poll(async () => { const s = await deviceState(request); return [s.rots, s.rot]; }).toEqual(["My rotation=scoreboard|60", false]);
  await expect.poll(() => rotRows(page)).toBe("Scoreboard/60*");
  await rotDeck(page, "Scoreboard", "The only one in your list, so it stays up");
  await expect(page.locator("#rotPlay")).toBeHidden();
  await addTo(page, "Clock");
  await expect.poll(async () => (await deviceState(request)).rot).toBe(true);
  await rotDeck(page, "Scoreboard", /hen Clock$/);
});

test("the list: the picture's button follows the one kept up, and a page picked elsewhere stops it", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=clock|60,effects|60", town: "Coppell" });
  await page.goto("/");
  await expect.poll(() => rotRows(page)).toBe("Clock/60* Effects/60");
  await page.getByRole("button", { name: "Keep Effects up" }).click();
  await expect(page.locator("#partbar a")).toHaveText(["Effect"]);
  await page.getByRole("button", { name: "Play the list" }).click();
  // Home Assistant picked a page: the list is stopped, and kept
  await pickPage(page, "Weather");
  await rotDeck(page, "Weather", "Your list isn't playing. Press play to start it.");
  await expect.poll(() => rotRows(page)).toBe("Clock/60 Effects/60");
  await expect(page.locator("#partbar a")).toHaveText(["Weather"]);
  await page.getByRole("button", { name: "Play the list" }).click();
  await expectSet(request, { rot: "1" });
  await expect.poll(() => rotRows(page)).toBe("Clock/60* Effects/60");
  // Stopped, a tap on a picture starts it there
  await pickPage(page, "Weather");
  await rotDeck(page, "Weather", "Your list isn't playing. Press play to start it.");
  await page.getByRole("button", { name: "Keep Effects up" }).click();
  await expectSet(request, { rot: "1", rothold: "2:effects" });
  await rotDeck(page, "Effects", "Stays up until you press play");
});

test("the list: with one thing in it, a tap has it up over a game and play gives the game back; one in it twice is taken out for good", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=clock|60", rotgame: true });
  await page.goto("/");
  await rotDeck(page, "Your game has the panel", "Your list goes on after the final");
  await page.getByRole("button", { name: "Keep Clock up" }).click();
  await expectSet(request, { rothold: "1:clock" });
  await rotDeck(page, "Clock", "Stays up until you press play");
  await page.getByRole("button", { name: "Play the list" }).click();
  await expectSet(request, { rothold: "0" });
  await rotDeck(page, "Your game has the panel", "Your list goes on after the final");
  // The same screen in it twice: taking out the one kept up keeps neither
  await reset(request, { rot: true, rots: "Mine=clock|60,weather|60,clock|30" });
  await page.reload();
  await page.getByRole("button", { name: "Keep Clock up" }).first().click();
  await rotDeck(page, "Clock", "Stays up until you press play");
  await page.getByRole("button", { name: "Take out Clock" }).first().click();
  await expectSet(request, { rots: "Mine=weather|60,clock|30", rothold: "0" });
  await expect.poll(async () => (await deviceState(request)).rothold).toBe(false);
});

test("the list: a game has the panel, a deleted picture, the library's, a dark screen, another phone, a full one, and firmware without it", async ({ page, request }) => {
  await reset(request, { rot: true, rots: "Mine=weather|60,pic:5|20,clock|45", rotgame: true });
  await page.goto("/");
  await rotDeck(page, "Your game has the panel", "Your list goes on after the final");
  await expect(page.locator("#rotPlay")).toBeHidden();
  await expect.poll(() => rotRows(page)).toBe("Weather/60 A picture that was deleted/20 Clock/45");
  await expect(page.getByRole("button", { name: "Keep A picture that was deleted up" })).toBeDisabled();
  // One put up over the game, until play gives it back
  await page.getByRole("button", { name: "Keep Clock up" }).click();
  await rotDeck(page, "Clock", "Stays up until you press play");
  await page.getByRole("button", { name: "Play the list" }).click();
  await rotDeck(page, "Your game has the panel", "Your list goes on after the final");
  // The library's pictures come from a sheet, and the name the owner gave stays
  await request.post("/_reset", { data: { state: { rot: true, rots: "Mine=weather|60,lib:9|20,clock|30" },
    library: { present: true, items: [{ id: 7, n: "Buddy", k: "gif", w: 128, h: 64, f: 4, b: 900 }] } } });
  await page.reload();
  await rotDeck(page, "Weather", /hen Clock$/);  // past the one that was deleted
  await addTo(page, "Buddy");
  await expect.poll(async () => (await deviceState(request)).rots).toBe("Mine=weather|60,lib:9|20,clock|30,lib:7|20");
  await expect.poll(() => rotRows(page)).toBe("Weather/60* A picture that was deleted/20 Clock/30 Buddy/20");
  // A dark screen says so
  await reset(request, { rot: true, rots: "Mine=weather|60,clock|30", night_now: "off" });
  await page.reload();
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Clock/30");
  await page.getByRole("button", { name: "Keep Clock up" }).click();
  await expect(page.locator("#toast")).toHaveText("The panel's screen is dark right now, so there's nothing to see.");
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Clock/30");
  // Another phone takes Weather out while its time is open here: the choice
  // doesn't land on the row now in its place
  await reset(request, { rot: true, rots: "Mine=weather|60,clock|30,effects|30" });
  await page.reload();
  await expect.poll(() => rotRows(page)).toBe("Weather/60* Clock/30 Effects/30");
  const time = page.getByLabel("How long Weather stays up");
  await time.focus();
  await request.post("/gameday/set?rots=" + encodeURIComponent("Mine=clock|30,effects|30"));
  await push(request);  // the panel's next update: the page reads the rows again
  await expect(page.locator("#rotWhat")).toHaveText("Clock");
  await time.selectOption("300");
  await expect(page.locator("#toast")).toHaveText("Your list just changed, so nothing was saved. Try again.");
  await expect.poll(() => rotRows(page)).toBe("Clock/30* Effects/30");
  expect((await deviceState(request)).rots).toBe("Mine=clock|30,effects|30");
  // Full
  await reset(request, { rot: true, rots: "Mine=" + Array(16).fill("clock|30").join(",") });
  await page.reload();
  await expect(page.locator(".rotrow")).toHaveCount(16);
  await expect(page.getByRole("button", { name: "+ Add" })).toBeDisabled();
  // Firmware from before it
  await reset(request, {});
  await page.reload();
  await expect(pageTiles(page).getByRole("button", { name: "Clock" })).toBeVisible();
  await expect(page.locator("#rotDeck")).toBeHidden();
  await expect(page.locator("#rotBox")).toBeHidden();
});
