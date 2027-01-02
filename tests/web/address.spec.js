// The page opened at the panel's own address (own_address.h), den.local, and a
// backup that changes it, against mock_device.py. The browser finds every
// .local name at the mock, as a network does for the panel's two names.
const base = require("@playwright/test");
const { expect } = base;

const test = base.test.extend({
  page: async ({ page }, use) => {
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    await page.route((url) => !/^(127\.0\.0\.1|[a-z0-9-]+\.local\.?)$/.test(url.hostname), (route) => route.fulfill({ status: 404, body: "" }));
    await use(page);
    expect(errors, "uncaught errors on the page").toEqual([]);
  },
});
test.use({ launchOptions: { args: ["--host-resolver-rules=MAP *.local 127.0.0.1, MAP *.local. 127.0.0.1"] } });

const NAME = "gameday-2f6a70";  // the mock's
const reset = (request, state, fail) => request.post("/_reset", { data: { state, fail } });
const state = async (request) => (await request.get("/gameday/state")).json();
const at = (baseURL, host) => baseURL.replace("127.0.0.1", host);
const openRow = async (page, url, row) => {
  await page.goto(url + "/#device/" + row);
  await expect(page.locator("#page-device-" + row)).toBeVisible();
  await expect(page.locator("#favAdd")).toBeEnabled();  // the settings are in
};
const restore = async (page, doc) => {
  page.once("dialog", (d) => d.accept());
  await page.setInputFiles("#bkFile", { name: "own.json", mimeType: "application/json",
                                        buffer: Buffer.from(JSON.stringify({ schema: 1, name: NAME, ...doc })) });
};
const host = (page) => expect.poll(() => new URL(page.url()).hostname);

for (const from of ["den.local", "den.local."])
  test("Remove at " + from + " moves the page to the original address", async ({ page, request, baseURL }) => {
    await reset(request, { addr: "den" });
    await openRow(page, at(baseURL, from), "name");
    await page.locator("#ownSave").click();
    await host(page).toBe(NAME + ".local");
    expect((await state(request)).addr).toBe("");
  });

test("a new address moves a page open at the old one", async ({ page, request, baseURL }) => {
  await reset(request, { addr: "den" });
  await openRow(page, at(baseURL, "den.local"), "name");
  await page.locator("#ownAddr").fill("garage");
  await page.locator("#ownSave").click();
  await host(page).toBe("garage.local");
});

test("an address the panel can't save, or doesn't answer to yet, isn't called saved", async ({ page, request, baseURL }) => {
  await reset(request, { addr: "den" }, ["addrnosave"]);
  await openRow(page, at(baseURL, "den.local"), "name");
  const note = page.locator("#ownNote"), save = page.locator("#ownSave");
  await page.locator("#ownAddr").fill("garage");
  await save.click();
  await expect(note).toHaveText("The panel couldn't save that change.Nothing was changed. Try again.");
  await expect(page.locator("#ownName")).toHaveText("den.local");
  // The same for Remove, and the page stays where it works.
  await page.locator("#ownAddr").fill("");
  await save.click();
  await expect(note).toHaveText("The panel couldn't save that change.Nothing was changed. Try again.");
  expect(new URL(page.url()).hostname).toBe("den.local");
  expect((await state(request)).addr).toBe("den");

  await reset(request, { addr: "" }, ["addrwait"]);
  await openRow(page, baseURL, "name");
  await page.locator("#ownAddr").fill("garage");
  await save.click();
  await expect(note).toHaveText("The panel hasn't answered yet.Look here again in a minute.");
  await expect(page.locator("#toast")).not.toHaveText("Address saved");
});

test("what the panel says later replaces what the last tap came to", async ({ page, request, baseURL }) => {
  await reset(request, { addr: "" });
  await openRow(page, baseURL, "name");
  const note = page.locator("#ownNote");
  const says = async (st) => {
    await reset(request, st);
    await request.post("/_push?name=" + encodeURIComponent("Game Status"));
  };
  await page.locator("#ownAddr").fill("garage");
  await page.locator("#ownSave").click();
  await expect(note).toContainText("Saved and ready to use.");
  await says({ addr: "garage", addr_note: "taken" });
  await expect(note).toContainText("Something else on your Wi-Fi is using garage.local.");
  await says({ addr: "garage" });
  await expect(note).toBeHidden();
});

test("a restored address something else has is said, and one that is free isn't", async ({ page, request, baseURL }) => {
  await reset(request, { addr: "den" });
  await openRow(page, baseURL, "backup");
  await restore(page, { addr: "printer" });  // ADDR_TAKEN
  await expect(page.locator("#bkNote")).toHaveText("Restored. Something else on your Wi-Fi uses printer.local, so its address wasn't restored.");
  expect((await state(request)).addr).toBe("den");
  await restore(page, { addr: "garage" });
  await expect(page.locator("#bkNote")).toHaveText("Restored.");
  expect((await state(request)).addr).toBe("garage");
  // Text that cleans to nothing is left out, as the firmware does.
  await restore(page, { addr: ".local" });
  await expect(page.locator("#bkNote")).toHaveText("Restored. This panel's firmware doesn't have: addr=.local.");
  expect((await state(request)).addr).toBe("garage");

  await reset(request, { addr: "den" }, ["addrnosave"]);
  await page.reload();
  await expect(page.locator("#favAdd")).toBeEnabled();
  await restore(page, { addr: "garage" });
  await expect(page.locator("#bkNote")).toHaveText("Restored. The panel couldn't save its address.");
  // A backup without one, so there was nothing to save: the old one stays.
  await restore(page, { addr: "" });
  await expect(page.locator("#bkNote")).toHaveText("Restored. The panel kept its own address. Remove it under Name and address.");
  expect((await state(request)).addr).toBe("den");
});

test("a backup that takes away the address the page is open at moves the page", async ({ page, request, baseURL }) => {
  await reset(request, { addr: "den" });
  await openRow(page, at(baseURL, "den.local"), "backup");
  await restore(page, { addr: "printer" });
  await expect(page.locator("#bkNote")).toContainText("printer.local");
  expect(new URL(page.url()).hostname).toBe("den.local");
  await restore(page, { addr: "" });
  await host(page).toBe(NAME + ".local");

  // And with a new panel size, once the panel is back from its restart.
  await reset(request, { addr: "den" });
  await openRow(page, at(baseURL, "den.local"), "backup");
  await restore(page, { addr: "garage", panels: 1 });
  await expect(page.locator("#gone")).toHaveText("Restarting with the restored panel size. This page opens again at " + NAME + ".local when the panel is back.");
  await host(page).toBe(NAME + ".local");
});

test("a page that can't find the original address after a restore says how else to get there", async ({ page, request, baseURL }) => {
  await reset(request, { addr: "den" });
  await page.clock.install();
  await openRow(page, at(baseURL, "den.local"), "backup");
  // A phone that can't find that name
  const original = (url) => url.hostname === NAME + ".local";
  await page.route(original, (route) => route.abort("namenotresolved"));
  await restore(page, { addr: "garage", panels: 1 });
  const gone = page.locator("#gone");
  await expect(gone).toContainText("Restarting with the restored panel size.");
  await page.clock.fastForward(4 * 60 * 1000);
  await expect(gone).toContainText("Restarting with the restored panel size.");
  await page.clock.fastForward(65 * 1000);
  await expect(gone).toHaveText(/^This page can't reach the panel at gameday-2f6a70\.local.*\. Open (http:\/\/[\d.]+|its IP address) instead, or open the panel in the app\.$/);
  // It goes on asking, and moves once the name is found
  await page.unroute(original);
  await page.clock.fastForward(3000);
  await host(page).toBe(NAME + ".local");
});

// The panel size: the flash refuses it, and the panel doesn't restart. The
// address: something else has it. A backup without one: the flash refuses to
// forget the one here.
for (const [what, fail, addr, says] of [
  ["panel size", ["nosave"], "garage", "The panel restarted without that change. Try again."],
  ["panel size or the empty address", ["nosave", "addrnosave"], "", "The panel restarted without that change, and kept its own address. Try again."],
  ["address", [], "printer", "Something else on your Wi-Fi uses printer.local, so that address wasn't restored."],
  ["original address alone", ["addrnosave"], "", "The panel kept its own address. Remove it under Name and address."],
])
  test("a restore from the owner's address says at the original one that the " + what + " didn't come back", async ({ page, request, baseURL }) => {
    await reset(request, { addr: "den" }, fail);
    await openRow(page, at(baseURL, "den.local"), "backup");
    await restore(page, { addr, panels: 1 });
    await expect(page.locator("#toast")).toHaveText(says, { timeout: 40000 });
    await host(page).toBe(NAME + ".local");
    expect(new URL(page.url()).search).toBe("");
  });

test("a page at an address another page took away moves to the original one", async ({ page, request, baseURL }) => {
  await reset(request, { addr: "den" });
  await openRow(page, at(baseURL, "den.local"), "name");
  await request.post("/gameday/set?addr=");
  expect((await state(request)).addr).toBe("");
  await request.post("/_push?name=" + encodeURIComponent("Game Status"));
  await host(page).toBe(NAME + ".local");
  await expect(page.locator("#ownIs")).toBeHidden();
});

test("a saved address the panel doesn't answer to yet is said", async ({ page, request, baseURL }) => {
  await reset(request, { addr: "den", addr_note: "checking" });
  await openRow(page, baseURL, "name");
  await expect(page.locator("#ownNote")).toHaveText("The panel isn't answering to den.local yet.Use the original address or the IP address.");
});

// The restart forgets that the flash refused, and looks for the kept name again.
for (const addr_note of ["taken", "checking", ""])
  test("after a restart, an address the panel kept is said to be kept, its own trouble or not: " + (addr_note || "none"), async ({ page, request, baseURL }) => {
    await reset(request, { panels: 1, addr: "den", addr_try: "", addr_note });
    await openRow(page, baseURL, "name");
    await page.evaluate(() => sessionStorage.setItem("restartWant", JSON.stringify({ want: { panels: "1", addr: "" }, at: Date.now() })));
    await page.reload();
    await expect(page.locator("#toast")).toHaveText("The panel kept its own address. Remove it under Name and address.");
  });

test("after the restart of a restored panel size, a taken address is said", async ({ page, request, baseURL }) => {
  await reset(request, { panels: 1, addr: "", addr_try: "printer", addr_note: "taken" });
  await openRow(page, baseURL, "name");
  await page.evaluate(() => sessionStorage.setItem("restartWant", JSON.stringify({ want: { panels: "1", addr: "printer" }, at: Date.now() })));
  await page.reload();
  await expect(page.locator("#toast")).toHaveText("Something else on your Wi-Fi uses printer.local, so that address wasn't restored.");
  await expect(page.locator("#ownNote")).toContainText("Something else on your Wi-Fi already uses that name.");
});

// What the new name finds: nothing, the panel by a lookup the browser kept
// (it refuses that name), another panel, or a device of another kind.
for (const [what, answer] of [
  ["nothing has", (route) => route.abort("namenotresolved")],
  ["the panel refuses", null],
  ["another panel has", (route) => route.fulfill({ headers: { "Access-Control-Allow-Origin": "*" }, json: { me: { name: "gameday-abc123" }, panels: [] } })],
  ["another device has", (route) => route.fulfill({ status: 404, body: "" })],
]) test("a new address another page took away meanwhile isn't opened: one " + what, async ({ page, request, baseURL }) => {
  await reset(request, { addr: "den" }, ["addrcheck"]);
  if (answer) await page.route((url) => url.hostname === "garage.local", answer);
  await openRow(page, at(baseURL, "den.local"), "name");
  await page.locator("#ownAddr").fill("garage");
  await page.locator("#ownSave").click();
  await expect.poll(async () => (await state(request)).addr_try).toBe("garage");
  await request.post("/gameday/set?addr=");
  await host(page).toBe(NAME + ".local");
  await expect(page.locator("#favAdd")).toBeEnabled();
  expect((await state(request)).addr).toBe("");
});

test("a read refused during a restore's restart doesn't move the page early", async ({ page, request, baseURL }) => {
  await reset(request, { addr: "den" });
  await openRow(page, at(baseURL, "den.local"), "backup");
  let refuse, asked;
  const held = new Promise((r) => (refuse = r)), under = new Promise((r) => (asked = r));
  await page.route("**/gameday/state?*", async (route) => {
    asked();
    await held;
    await route.fulfill({ status: 403, body: "" });
  }, { times: 1 });
  await request.post("/_push?name=" + encodeURIComponent("Game Status"));
  await under;
  await restore(page, { addr: "", panels: 1 });
  await expect(page.locator("#gone")).toContainText("Restarting with the restored panel size.");
  // Any move to the original address: waitAtHome's carries what to check there.
  const moved = page.waitForRequest((r) => r.isNavigationRequest() && new URL(r.url()).hostname === NAME + ".local");
  refuse();
  expect(new URL((await moved).url()).searchParams.get("want")).toContain('"panels":"1"');
});

test("a read refused before the restore's own answer is in doesn't move the page early", async ({ page, request, baseURL }) => {
  await reset(request, { addr: "den" });
  await openRow(page, at(baseURL, "den.local"), "backup");
  let answer, taken;
  const held = new Promise((r) => (answer = r)), applied = new Promise((r) => (taken = r));
  await page.route("**/gameday/settings", async (route) => {
    // Sent from here, where den.local isn't known: to the mock itself, as no other site's page.
    const response = await route.fetch({ url: baseURL + "/gameday/settings", headers: { "content-type": "application/json" } });
    taken();
    await held;
    await route.fulfill({ response });
  });
  // Any move to the original address: waitAtHome's carries what to check there.
  const moved = page.waitForRequest((r) => r.isNavigationRequest() && new URL(r.url()).hostname === NAME + ".local");
  await restore(page, { addr: "", panels: 1 });
  await applied;
  const refused = page.waitForResponse((r) => r.url().includes("/gameday/state") && r.status() === 403);
  await request.post("/_push?name=" + encodeURIComponent("Game Status"));
  await refused;
  answer();
  expect(new URL((await moved).url()).searchParams.get("want")).toContain('"panels":"1"');
});

test("after the restart of a restored panel size, an address that wasn't removed is said", async ({ page, request, baseURL }) => {
  // The import is what puts the empty address with the size to check.
  await reset(request, { addr: "den" });
  await openRow(page, at(baseURL, "den.local"), "backup");
  await restore(page, { addr: "", panels: 1 });
  await expect(page.locator("#gone")).toContainText("Restarting");
  await request.post("/gameday/set?addr=den");  // the flash still had it
  await expect(page.locator("#toast")).toHaveText("The panel kept its own address. Remove it under Name and address.", { timeout: 40000 });
  await host(page).toBe(NAME + ".local");
});
