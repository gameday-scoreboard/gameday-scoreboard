// The Pictures tab: the picture library (GET/POST /gameday/library) against
// mock_device.py.
const fs = require("fs");
const path = require("path");
const base = require("@playwright/test");
const { expect } = base;
const { stopClock } = require("./clock");

// Off-device requests answer 404 here, and an uncaught page error fails the test.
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

const PICS = path.join(__dirname, "../fixtures/pictures");
const pic = (name, mimeType = "image/gif") => ({ name, mimeType, buffer: fs.readFileSync(path.join(PICS, name)) });
const reset = (request, library, state) => request.post("/_reset", { data: library === undefined ? { state } : { state, library } });
const libDoc = async (request) => (await request.get("/gameday/library")).json();
const libPosts = async (request) => (await (await request.get("/_log")).json()).filter((p) => p.path === "/gameday/library");
const tab = (page, name) => page.locator(`.tabbar [data-tab="${name}"]`).click();
// The page shows the Pictures tab once the library has answered. A file
// picked before that has no library to go in, so a test waits for the tab
// after each load before it picks one.
const libShown = (page) => expect(page.locator("#pane-pictures")).toBeVisible();
// A sheet that closes takes its step out of the history, which ends a moment
// after the sheet is gone. A reload before that is cut off by the step back.
const stepBack = (page) => expect.poll(() => page.evaluate(() => !!(history.state && history.state.box))).toBe(false);
const open = async (page, at) => {
  const [name, row] = at.split("/");
  if (await page.locator(`#page-${name}-${row}`).isVisible()) return;
  await tab(page, name);
  if (!(await page.locator(`#page-${name}-${row}`).isVisible())) await page.locator(`#row-${name}-${row}`).click();
};

test("firmware without a library keeps the four-picture card and no Pictures tab", async ({ page, request }) => {
  for (const library of [undefined, { present: false }]) {
    await reset(request, library);
    await page.goto("/");
    await tab(page, "display");
    await open(page, "display/pictures");
    await expect(page.locator("#picCard")).toBeVisible();
    await expect(page.locator("#tab-pictures")).toBeHidden();
    await expect(page.locator("#pane-pictures")).toBeHidden();
    // Factory reset erases the four-picture card's pictures with the settings, and a library that
    // didn't mount, so the warning shows here too.
    await tab(page, "device");
    await expect(page.locator("#resetCard")).toContainText("Erases every setting, the saved networks and your pictures.");
  }
  // An address that asks for the tab lands on Home.
  await page.goto("about:blank");
  await page.goto("/#pictures");
  await expect(page.locator("#pane-board")).toBeVisible();
});

test("an empty library: the tab, the space line, the first GIF and a still picture", async ({ page, request }) => {
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await expect(page.locator("#tab-pictures")).toBeVisible();
  await expect(page.locator("#pane-pictures")).toBeVisible();
  // An empty library leaves the four-picture card in view: its pictures
  // still take turns until the library has one.
  await tab(page, "display");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await open(page, "display/pictures");
  await expect(page.locator("#picCard")).toBeVisible();
  await tab(page, "pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (0)");
  await expect(page.locator("#libSpace")).toHaveText("0.0 MB of 11.5 MB used");
  await expect(page.locator("#libEmpty")).toBeVisible();
  await expect(page.locator("#libSelect")).toBeHidden();
  // The four-picture card's Show between games switch moves here with the pictures.
  const sw = page.locator('#pane-pictures .cardsw[data-card="picture"] .sw');
  await expect(sw).toBeVisible();
  const was = await sw.getAttribute("aria-checked");
  await sw.click();
  await expect(sw).toHaveAttribute("aria-checked", was === "true" ? "false" : "true");
  // Off, an added picture gets no turn, and the note says how to give it one.
  if (was === "false") await sw.click();
  await expect(sw).toHaveAttribute("aria-checked", "false");

  // A 128 by 64 GIF goes as it is, named after its file.
  const gif = pic("box_d2.gif");
  await page.setInputFiles("#libFile", gif);
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  await expect(page.locator("#libEmpty")).toBeHidden();
  await expect(page.locator(".libtile .libname")).toHaveText("box_d2");
  // A new picture takes turns between games; its sheet says what it is.
  await expect(page.locator(".libtile .libwhat")).toHaveText("Between games");
  await page.locator(".libtile").click();
  await expect(page.getByRole("dialog", { name: "Picture" }).locator("[data-kind]")).toHaveText("GIF, 4 frames");
  await page.keyboard.press("Escape");
  await expect(page.locator("#toast")).toHaveText("Added box_d2. Turn on Show between games to give it a turn.");
  await sw.click();
  await expect(sw).toHaveAttribute("aria-checked", "true");
  await tab(page, "display");
  await expect(page.locator("#picCard")).toBeHidden();
  await tab(page, "pictures");
  const [up] = await libPosts(request);
  expect(up).toMatchObject({ q: { name: "box_d2" }, type: "image/gif", bytes: gif.buffer.length });
  expect((await libDoc(request)).items[0]).toMatchObject({ n: "box_d2", k: "gif", w: 128, h: 64, f: 4, b: gif.buffer.length });
  await expect(page.locator(".libtile img")).toHaveJSProperty("naturalWidth", 128);
  // The tiles take the panel's shape: 2 panels across, 1 row.
  expect(await page.locator(".libimg").first().evaluate((e) => e.getBoundingClientRect().width / e.getBoundingClientRect().height)).toBeCloseTo(2, 1);

  // A still that doesn't fit is drawn into the panel's size and sent as a PNG.
  await page.setInputFiles("#libFile", pic("tall.png", "image/png"));
  await expect(page.locator("#libCount")).toHaveText("Yours (2)");
  const item = (await libDoc(request)).items[1];
  expect(item).toMatchObject({ n: "tall", k: "png", f: 1 });
  expect(item.w <= 128 && item.h === 64).toBe(true);
  expect((await libPosts(request))[1].type).toBe("image/png");
});

test("files the panel can't take say why and send nothing", async ({ page, request }) => {
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await libShown(page);
  await page.setInputFiles("#libFile", { name: "notes.png", mimeType: "image/png", buffer: Buffer.from("not a picture") });
  await expect(page.locator("#libNote")).toHaveText("That file isn't a picture the browser can open.");
  // A GIF wider than the panel: 256 by 64 in its header.
  const wide = Buffer.from(fs.readFileSync(path.join(PICS, "box_d2.gif")));
  wide.writeUInt16LE(256, 6);
  await page.setInputFiles("#libFile", { name: "wide.gif", mimeType: "image/gif", buffer: wide });
  await expect(page.locator("#libNote")).toHaveText("That GIF is 256 by 64 pixels. A GIF can be up to 128 by 64; resize it first.");
  expect(await libPosts(request)).toHaveLength(0);

  // The panel's own refusal comes through as it said it.
  await reset(request, { present: true, total: 100 });
  await page.reload();
  await libShown(page);
  await page.setInputFiles("#libFile", pic("box_d2.gif"));
  await expect(page.locator("#libNote")).toHaveText("Not added: The library has no room for that file. Delete a picture or two first.");
  await expect(page.locator("#libCount")).toHaveText("Yours (0)");
});

test("a picture's new name is kept when the sheet closes with it still being typed", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }, { n: "Cheers" }] });
  await page.goto("/#pictures");
  const sheet = page.getByRole("dialog", { name: "Picture" });
  await page.locator(".libtile").first().click();
  await sheet.locator("[data-n]").press("ControlOrMeta+a");
  await sheet.locator("[data-n]").pressSequentially("Fireworks at home");
  await page.goBack();
  await expect(sheet).toBeHidden();
  await expect(page.locator(".libtile .libname").first()).toHaveText("Fireworks at home");
  await page.locator(".libtile").last().click();
  await sheet.locator("[data-n]").press("ControlOrMeta+a");
  await sheet.locator("[data-n]").pressSequentially("Cheers!");
  await page.keyboard.press("Escape");
  await expect(page.locator(".libtile .libname").last()).toHaveText("Cheers!");
});

test("the Pictures button and an old address go to the library on a panel that has one", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }] });
  await page.goto("/#display/pictures");
  await expect(page.locator("#pane-pictures")).toBeVisible();
  await expect(page).toHaveURL(/#pictures$/);
  await page.locator(".libtile").first().click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  await sheet.getByRole("button", { name: "Show now" }).click();
  await sheet.getByRole("button", { name: "Done" }).click();
  await page.locator('.tabbar [data-tab="board"]').click();
  await page.locator("#partbar").getByRole("button", { name: "Pictures" }).click();
  await expect(page.locator(".libtile")).toHaveCount(1);
  await expect(page.locator("#pane-pictures")).toBeVisible();
});

// The mock's "hang" takes the connection and never answers, as a panel that lost
// power does. A file gets 30 seconds, and a second more for each 8 KB (sendMs in app.js).
const hangOn = (request, start, items = []) => request.post("/_reset", { data: { library: { present: true, items }, hang: "/gameday/library?" + start } });
const hungPosts = async (request) => (await libPosts(request)).filter((p) => p.hung).length;

test("a picture the panel stops answering in the middle of isn't left on Sending, and a big one gets longer", async ({ page, request }) => {
  await hangOn(request, "name=");
  await page.clock.install();
  await page.goto("/#pictures");
  await libShown(page);
  await stopClock(page);
  const note = page.locator("#libNote");
  await page.setInputFiles("#libFile", pic("box_d2.gif"));
  await expect.poll(() => hungPosts(request)).toBe(1);
  await page.clock.fastForward(29000);
  await expect(note).toHaveText("Sending...");
  await page.clock.fastForward(2000);
  await expect(note).toHaveText("The panel didn't answer. Check the list before you try again.");

  // 800 KB: 30 seconds and 100 more.
  const big = pic("box_d2.gif");
  await page.setInputFiles("#libFile", { ...big, name: "big.gif", buffer: Buffer.concat([big.buffer, Buffer.alloc(800000 - big.buffer.length)]) });
  await expect.poll(() => hungPosts(request)).toBe(2);
  await page.clock.fastForward(129000);
  await expect(note).toHaveText("Sending...");
  await page.clock.fastForward(2000);
  await expect(note).toHaveText("The panel didn't answer. Check the list before you try again.");
});

test("a picture that lands without its answer arriving shows in the list", async ({ page, request }) => {
  await reset(request, { present: true });
  await page.clock.install();
  await page.goto("/#pictures");
  await libShown(page);
  await stopClock(page);
  let kept = 0;
  await page.route("**/gameday/library?name=*", async (route) => { await route.fetch(); kept++; });  // and no answer
  // Nor to the first read after it: the panel is still off Wi-Fi.
  let reads = 0;
  await page.route("**/gameday/library?_=*", (route) => (kept && !reads++ ? route.abort() : route.fallback()));
  await page.setInputFiles("#libFile", pic("box_d2.gif"));
  await expect.poll(() => kept).toBe(1);
  await expect(page.locator("#libCount")).toHaveText("Yours (0)");
  await page.clock.fastForward(31000);
  await expect.poll(() => reads).toBe(1);
  await expect.poll(async () => { await page.clock.runFor(1000); return page.locator("#libCount").textContent(); }).toBe("Yours (1)");
  await expect(page.locator("#libNote")).toHaveText("The panel didn't answer. Check the list before you try again.");
});

test("Show now and Delete say so when the panel never answers", async ({ page, request }) => {
  await hangOn(request, "play=", [{ n: "Fireworks" }]);
  await page.clock.install();
  await page.goto("/#pictures");
  await page.locator(".libtile").first().click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const toast = page.locator("#toast");
  await sheet.locator("[data-play]").click();
  await expect.poll(() => hungPosts(request)).toBe(1);
  await page.clock.fastForward(8000);
  await expect(toast).toHaveText("Device did not respond. Try again.");

  await hangOn(request, "delete=", [{ n: "Fireworks" }]);
  await toast.evaluate((t) => { t.textContent = ""; });
  page.once("dialog", (d) => d.accept());
  await sheet.locator("[data-del]").click();
  await expect.poll(() => hungPosts(request)).toBe(1);
  await page.clock.fastForward(31000);
  await expect(toast).toHaveText("The panel didn't answer. Check the list before you try again.");
});

test("a picture deleted without the answer arriving leaves the list", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }] });
  await page.clock.install();
  await page.goto("/#pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  let gone = 0;
  await page.route("**/gameday/library?delete=*", async (route) => { await route.fetch(); gone++; });  // and no answer
  await page.locator(".libtile").first().click();
  page.once("dialog", (d) => d.accept());
  await page.getByRole("dialog", { name: "Picture" }).locator("[data-del]").click();
  await expect.poll(() => gone).toBe(1);
  await page.clock.fastForward(31000);
  await expect(page.locator("#toast")).toHaveText("The panel didn't answer. Check the list before you try again.");
  await expect(page.locator("#libCount")).toHaveText("Yours (0)");
});

for (const status of [0, 500]) test("several pictures deleted without the answer arriving leave the list, though the first read after it " + (status ? "gets a " + status : "fails"), async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "One" }, { n: "Two" }, { n: "Three" }] });
  await page.clock.install();
  await page.goto("/#pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (3)");
  await stopClock(page);
  let gone = 0, reads = 0;
  await page.route("**/gameday/library?delete=*", async (route) => { await route.fetch(); gone++; });  // and no answer
  await page.route("**/gameday/library?_=*", (route) => (reads++ ? route.fallback() : status ? route.fulfill({ status, body: "" }) : route.abort()));
  await page.locator("#libSelect").click();
  await page.getByRole("checkbox", { name: /One/ }).click();
  await page.getByRole("checkbox", { name: /Three/ }).click();
  page.once("dialog", (d) => d.accept());
  await page.locator("#libDel").click();
  await expect.poll(() => gone).toBe(1);
  await page.clock.fastForward(31000);
  await expect(page.locator("#toast")).toHaveText("The panel didn't answer. Check the list before you try again.");
  await expect.poll(async () => { await page.clock.runFor(1000); return page.locator("#libCount").textContent(); }, { timeout: 20000 }).toBe("Yours (1)");
  expect(reads).toBe(2);
});

test("the list is read again when the panel comes back, so a picture that got in as it dropped off shows", async ({ page, request }) => {
  const isStream = (r) => new URL(r.url()).pathname === "/events";
  const put = (library, fail) => request.post("/_reset", { data: { library, fail } });
  await put({ present: true, items: [{ n: "Cheers" }] });
  const opened = page.waitForResponse((r) => isStream(r) && r.status() === 200);
  await page.goto("/#pictures");
  await opened;
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  // Its sheet is open the whole time, and shows what the panel has too.
  await page.locator(".libtile").first().click();
  const name = page.getByRole("dialog", { name: "Picture" }).locator("[data-n]");
  await expect(name).toHaveValue("Cheers");
  const ended = new Promise((ok) => {
    for (const ev of ["requestfinished", "requestfailed"]) page.on(ev, (r) => isStream(r) && ok());
  });
  const kept = { present: true, items: [{ n: "Big win" }, { n: "Fireworks" }] };
  await put(kept, ["events"]);
  await ended;
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  const back = page.waitForResponse((r) => isStream(r) && r.status() === 200);
  await put(kept, []);
  await back;
  await expect(page.locator("#libCount")).toHaveText("Yours (2)");
  await expect(name).toHaveValue("Big win");
});

test("a panel out of reach while the page opened still gets its Pictures tab once it's back", async ({ page, request }) => {
  const put = (fail) => request.post("/_reset", { data: { library: { present: true, items: [{ n: "Fireworks" }] }, fail } });
  await put(["events"]);
  let away = true, reads = 0;
  await page.route("**/gameday/library?_=*", (route) => { reads++; return away ? route.abort() : route.fallback(); });
  await page.clock.install();
  await page.goto("/");
  // The page's three tries, all lost.
  await expect.poll(async () => { await page.clock.runFor(1000); return reads; }, { timeout: 20000 }).toBe(3);
  await page.clock.runFor(6000);
  expect(reads).toBe(3);
  await expect(page.locator("#tab-pictures")).toBeHidden();
  away = false;
  await put([]);
  await expect.poll(async () => { await page.clock.runFor(1000); return page.locator("#tab-pictures").isVisible(); }, { timeout: 20000 }).toBe(true);
});

test("a list the panel never answers for is asked for again after half a minute", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }] });
  let reads = 0;
  await page.route("**/gameday/library?_=*", (route) => { if (reads++) return route.fallback(); });
  await page.clock.install();
  await page.goto("/");
  await expect.poll(() => reads).toBe(1);
  await page.clock.fastForward(31000);
  await expect.poll(async () => { await page.clock.runFor(1000); return reads; }).toBe(2);
  await expect(page.locator('.tabbar [data-tab="pictures"]')).toBeVisible();
});

test("a list read that times out after a later one got through doesn't call the list out of date", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "One" }, { n: "Two" }] });
  await page.clock.install();
  await page.goto("/#pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (2)");
  await stopClock(page);
  let reads = 0;
  // The read after the first delete is never answered.
  await page.route("**/gameday/library?_=*", (route) => { if (reads++) return route.fallback(); });
  page.on("dialog", (d) => d.accept());
  const del = async (at) => {
    await page.locator(".libtile").nth(at).click();
    await page.getByRole("dialog", { name: "Picture" }).locator("[data-del]").click();
  };
  await del(0);
  await expect.poll(() => reads).toBe(1);
  await del(1);
  await expect(page.locator("#libCount")).toHaveText("Yours (0)");
  expect(reads).toBe(2);
  await page.clock.fastForward(31000);
  await page.clock.runFor(1000);
  await expect(page.locator("#libNote")).toBeHidden();
});

test("a file name with an emoji at the 31st character is cut after it, never through it", async ({ page, request }) => {
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await libShown(page);
  await page.setInputFiles("#libFile", { ...pic("box_d2.gif"), name: "a".repeat(30) + "\u{1F3C8} win.gif" });
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  await expect(page.locator("#libNote")).toBeHidden();
  expect((await libPosts(request))[0].q.name).toBe("a".repeat(30) + "\u{1F3C8}");
});

test("a picture's sheet renames it, shows it now and deletes it", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }, { n: "Cheers" }] });
  await page.goto("/#pictures");
  await page.locator(".libtile").first().click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  await expect(sheet.locator("[data-n]")).toHaveValue("Fireworks");

  await sheet.locator("[data-n]").fill('Big "win"');
  await sheet.locator("[data-n]").press("Enter");
  // The panel drops the quotes, and the sheet shows the name it kept.
  await expect(sheet.locator("[data-n]")).toHaveValue("Big win");
  expect((await libDoc(request)).items[0].n).toBe("Big win");
  await expect(page.locator(".libtile .libname").first()).toHaveText("Big win");

  await sheet.getByRole("button", { name: "Show now" }).click();
  await expect(page.locator("#toast")).toHaveText("Showing on the panel");
  expect((await libPosts(request)).filter((p) => p.q.play).map((p) => p.q.play)).toEqual(["100"]);

  let asked = "";
  page.once("dialog", (d) => { asked = d.message(); d.accept(); });
  await sheet.getByRole("button", { name: "Delete" }).click();
  await expect(sheet).toBeHidden();
  expect(asked).toBe("Delete Big win from the panel?");
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  await expect(page.locator(".libtile .libname")).toHaveText("Cheers");

  // Escape closes the sheet with nothing sent.
  const before = (await libPosts(request)).length;
  await page.locator(".libtile").click();
  await expect(sheet).toBeVisible();
  await page.keyboard.press("Escape");
  await expect(sheet).toBeHidden();
  expect(await libPosts(request)).toHaveLength(before);
});

test("Select picks several and deletes them in one request", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "One" }, { n: "Two" }, { n: "Three", k: "png" }] });
  await page.goto("/#pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (3)");
  await page.locator("#libSelect").click();
  await expect(page.locator("#libDel")).toHaveText("Delete 0");
  await expect(page.locator("#libDel")).toBeDisabled();
  await page.getByRole("checkbox", { name: /One/ }).click();
  await page.getByRole("checkbox", { name: /Three/ }).click();
  await expect(page.getByRole("checkbox", { name: /Three/ })).toHaveAttribute("aria-checked", "true");
  await expect(page.locator("#libDel")).toHaveText("Delete 2");
  let asked = "";
  page.once("dialog", (d) => { asked = d.message(); d.accept(); });
  await page.locator("#libDel").click();
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  expect(asked).toBe("Delete 2 pictures from the panel?");
  const dels = (await libPosts(request)).filter((p) => p.q.delete);
  expect(dels.map((p) => p.q.delete)).toEqual(["100,102"]);
  await expect(page.locator(".libtile .libname")).toHaveText("Two");
  await expect(page.locator("#libSelBar")).toBeHidden();
});

test("a delete of many goes 25 to a request, so the address stays short", async ({ page, request }) => {
  const items = Array.from({ length: 30 }, (_, i) => ({ n: "P" + i }));
  await reset(request, { present: true, items });
  await page.goto("/#pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (30)");
  await page.locator("#libSelect").click();
  for (const box of await page.getByRole("checkbox").all()) await box.click();
  await expect(page.locator("#libDel")).toHaveText("Delete 30");
  page.once("dialog", (d) => d.accept());
  await page.locator("#libDel").click();
  await expect(page.locator("#libCount")).toHaveText("Yours (0)");
  await expect(page.locator("#toast")).toHaveText("Deleted 30 pictures");
  const dels = (await libPosts(request)).filter((p) => p.q.delete).map((p) => p.q.delete.split(",").length);
  expect(dels).toEqual([25, 5]);
});

test("Select all clears the whole library, and the Device tab says Factory reset erases it", async ({ page, request }) => {
  const items = Array.from({ length: 30 }, (_, i) => ({ n: "P" + i }));
  await reset(request, { present: true, items });
  await page.goto("/#device");
  await expect(page.locator("#resetCard")).toContainText("Erases every setting, the saved networks and your pictures.");
  await open(page, "device/backup");
  await expect(page.locator("#backup .hint").first()).toContainText("Your pictures aren't in the file.");
  await tab(page, "pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (30)");
  await page.locator("#libSelect").click();
  const all = page.locator("#libAll");
  await expect(all).toHaveText("Select all");
  await all.click();
  await expect(page.locator("#libDel")).toHaveText("Delete 30");
  await expect(all).toHaveText("Select none");
  await all.click();
  await expect(page.locator("#libDel")).toHaveText("Delete 0");
  await expect(page.locator("#libDel")).toBeDisabled();
  // One left out: the button offers all again.
  await all.click();
  await page.getByRole("checkbox", { name: /P7/ }).click();
  await expect(page.locator("#libDel")).toHaveText("Delete 29");
  await expect(all).toHaveText("Select all");
  await all.click();
  await expect(page.locator("#libDel")).toHaveText("Delete 30");
  let asked = "";
  page.once("dialog", (d) => { asked = d.message(); d.accept(); });
  await page.locator("#libDel").click();
  await expect(page.locator("#libCount")).toHaveText("Yours (0)");
  expect(asked).toBe("Delete 30 pictures from the panel?");
  expect(await libDoc(request)).toMatchObject({ present: true, items: [] });
  const dels = (await libPosts(request)).filter((p) => p.q.delete).map((p) => p.q.delete.split(",").length);
  expect(dels).toEqual([25, 5]);
});

test("a delete that stops on a failed save says so and shows what's left", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "One" }, { n: "Two" }, { n: "Three" }] });
  await page.goto("/#pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (3)");
  // The panel deleted One, then couldn't save its list: Three is still there.
  await page.route("**/gameday/library?delete=*", async (route) => {
    await request.post("/gameday/library?delete=100");
    await route.fulfill({ status: 500, json: { error: "The panel couldn't save its list of pictures. Try again.", deleted: 1, kept: 1 } });
  });
  await page.locator("#libSelect").click();
  await page.getByRole("checkbox", { name: /One/ }).click();
  await page.getByRole("checkbox", { name: /Three/ }).click();
  page.once("dialog", (d) => d.accept());
  await page.locator("#libDel").click();
  await expect(page.locator("#toast")).toHaveText("The panel couldn't save its list of pictures. Try again.");
  await expect(page.locator("#libCount")).toHaveText("Yours (2)");
  await expect(page.locator(".libtile .libname")).toHaveText(["Two", "Three"]);
});

test("a delete whose list doesn't come back says so, and Select still works", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "One" }, { n: "Two" }, { n: "Three" }] });
  await page.goto("/#pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (3)");
  // The delete goes through; the list read after it doesn't.
  let reads = 0;
  await page.route("**/gameday/library?_=*", (route) => { reads++; route.abort(); });
  await page.locator("#libSelect").click();
  await page.getByRole("checkbox", { name: /One/ }).click();
  page.once("dialog", (d) => d.accept());
  await page.locator("#libDel").click();
  await expect(page.locator("#toast")).toHaveText("Deleted 1 picture");
  await expect(page.locator("#libNote")).toHaveText("The panel didn't answer, so this list may be out of date. Try again in a minute.");
  expect(reads).toBe(1);
  expect((await libDoc(request)).items.map((it) => it.n)).toEqual(["Two", "Three"]);
  // Out of Select mode, so a tile opens its sheet and Select starts afresh.
  await expect(page.locator("#libSelBar")).toBeHidden();
  await expect(page.locator("#libSelect")).toHaveText("Select");
  await expect(page.getByRole("checkbox")).toHaveCount(0);
  await page.locator("#libSelect").click();
  await expect(page.locator("#libDel")).toHaveText("Delete 0");
  await page.getByRole("checkbox", { name: /Three/ }).click();
  await expect(page.locator("#libDel")).toHaveText("Delete 1");
  // With the panel answering again, the next delete brings the list back
  // and the note goes.
  await page.unroute("**/gameday/library?_=*");
  page.once("dialog", (d) => d.accept());
  await page.locator("#libDel").click();
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  await expect(page.locator(".libtile .libname")).toHaveText("Two");
  await expect(page.locator("#libNote")).toBeHidden();
});

test("a panel that can't read its storage area's size says so instead of 0 MB", async ({ page, request }) => {
  await reset(request, { present: true, total: 0, items: [{ n: "One" }] });
  await page.goto("/#pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  await expect(page.locator("#libSpace")).toHaveText("The panel couldn't read how much room is left.");
  await expect(page.locator(".libspace .meter")).toBeHidden();
  // A size that reads again brings the line and the meter back.
  await reset(request, { present: true, items: [{ n: "One" }] });
  await page.reload();
  await expect(page.locator("#libSpace")).toHaveText(/^\d+\.\d MB of 11\.5 MB used$/);
  await expect(page.locator(".libspace .meter")).toBeVisible();
});

test("the arrow keys skip the Pictures tab when the panel has no library", async ({ page, request }) => {
  await reset(request);
  await page.goto("/#teams");
  await page.locator("#tab-teams").focus();
  await page.keyboard.press("ArrowRight");
  await expect(page.locator("#tab-display")).toBeFocused();
  await expect(page.locator("#pane-display")).toBeVisible();
});

test("the tabs put Pictures before Display, and its When they play lists the library", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }, { n: "Cheers" }] });
  await page.goto("/");
  await expect(page.locator(".tabbar [role=tab]:not([hidden])")).toHaveText(["Home", "Teams", "Pictures", "Display", "Device"]);
  await tab(page, "pictures");
  const when = page.locator("#whenGroup");
  await expect(when).toBeVisible();
  await expect(when.locator("h2")).toHaveText("When they play");
  await expect(when.locator("#whenList label")).toHaveText(/^Between games\s*Fireworks, Cheers$/);
  // The pictures' switch is on the Pictures tab; off, the list says so.
  await when.getByRole("button", { name: "Open" }).click();
  await expect(page.locator("#pane-pictures")).toBeVisible();
  await page.locator('#pane-pictures .cardsw[data-card="picture"] .sw').click();
  await tab(page, "display");
  await tab(page, "pictures");
  await expect(when.locator("#whenList small")).toHaveText("Off: Fireworks, Cheers. Turn on Show between games above.");
  // One picture: Open brings up its sheet.
  await reset(request, { present: true, items: [{ n: "Fireworks" }] });
  await page.reload();
  await page.locator("#whenList").getByRole("button", { name: "Open" }).click();
  await expect(page.getByRole("dialog", { name: "Picture" })).toBeVisible();
});

test("a picture's sheet sets when it plays, and its tile and What plays when say so", async ({ page, request }) => {
  // 7:30 PM Central on Dec 21 is already Dec 22 in UTC: the page's today
  // comes from its own clock in the config's timezone, never the runner's.
  await page.clock.setFixedTime(new Date("2026-12-21T19:30:00-06:00"));
  await reset(request, { present: true, items: [{ n: "Fireworks" }, { n: "Tree" }] });
  await page.goto("/#pictures");
  const tiles = page.locator(".libtile .libwhat");
  await expect(tiles).toHaveText(["Between games", "Between games"]);
  await page.locator(".libtile").nth(1).click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const between = sheet.getByRole("switch", { name: "Between games" });
  const dated = sheet.getByRole("switch", { name: "On a date" });
  await expect(between).toHaveAttribute("aria-checked", "true");
  await expect(dated).toHaveAttribute("aria-checked", "false");
  await expect(sheet.locator("[data-drow]")).toBeHidden();
  await expect(sheet.locator("[data-none]")).toBeHidden();

  // On a date starts on today, then takes the day picked; Feb has 29 days.
  await dated.click();
  await expect(dated).toHaveAttribute("aria-checked", "true");
  await expect(tiles.nth(1)).toHaveText("Between games, Dec 21");
  await expect.poll(async () => (await libPosts(request)).at(-1).q).toEqual({ set: "101", r: "17", m: "12", d: "21" });
  await sheet.getByLabel("Month").selectOption("12");
  await sheet.getByLabel("Day", { exact: true }).selectOption("25");
  await expect(tiles.nth(1)).toHaveText("Between games, Dec 25");
  await sheet.getByLabel("Month").selectOption("2");
  await expect(sheet.getByLabel("Day", { exact: true }).locator("option")).toHaveCount(29);
  await sheet.getByLabel("Month").selectOption("12");
  await sheet.getByLabel("Day", { exact: true }).selectOption("25");
  await between.click();
  await expect(tiles.nth(1)).toHaveText("Dec 25");
  await expect.poll(async () => (await libDoc(request)).items[1]).toMatchObject({ r: 16, m: 12, d: 25 });

  // Display lists each rule with its pictures.
  await page.keyboard.press("Escape");
  await tab(page, "display");
  await tab(page, "pictures");
  await expect(page.locator("#whenList label")).toHaveText([/^Between games\s*Fireworks$/, /^On a date\s*Dec 25: Tree$/]);

  // Every rule off: Not playing, on the tile, the sheet and Display.
  await tab(page, "pictures");
  await page.locator(".libtile").nth(1).click();
  await dated.click();
  await expect(dated).toHaveAttribute("aria-checked", "false");
  await expect(sheet.locator("[data-none]")).toBeVisible();
  await expect(tiles.nth(1)).toHaveText("Not playing");
  await page.keyboard.press("Escape");
  await tab(page, "display");
  await tab(page, "pictures");
  await expect(page.locator("#whenList label").nth(1)).toHaveText(/^Not playing\s*Tree\. Only Show now puts them up\.$/);
  // Turned back on, the date it had comes back.
  await tab(page, "pictures");
  await page.locator(".libtile").nth(1).click();
  await dated.click();
  await expect(tiles.nth(1)).toHaveText("Dec 25");
});

test("Game day morning is a switch on the sheet, and its pictures get a row in What plays when", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }, { n: "Coffee" }] });
  await page.goto("/#pictures");
  const tiles = page.locator(".libtile .libwhat");
  await page.locator(".libtile").nth(1).click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const morning = sheet.getByRole("switch", { name: "Game day morning" });
  await expect(morning).toHaveAttribute("aria-checked", "false");
  await morning.click();
  await expect(morning).toHaveAttribute("aria-checked", "true");
  await expect(tiles.nth(1)).toHaveText("Between games, Game day morning");
  await expect.poll(async () => (await libPosts(request)).at(-1).q).toEqual({ set: "101", r: "5" });
  await sheet.getByRole("switch", { name: "Between games" }).click();
  await expect(tiles.nth(1)).toHaveText("Game day morning");
  await expect.poll(async () => (await libDoc(request)).items[1]).toMatchObject({ r: 4 });
  await page.keyboard.press("Escape");
  await tab(page, "display");
  await tab(page, "pictures");
  await expect(page.locator("#whenList label")).toHaveText([/^Between games\s*Fireworks$/, /^Game day morning\s*Coffee$/]);

  // Firmware that plays Between games and On a date only: no morning switch,
  // and a picture with only the morning rule on says Not playing.
  await page.route("**/gameday/library?_=*", async (route) => {
    const j = await (await route.fetch()).json();
    j.rules = 17;
    await route.fulfill({ status: 200, contentType: "application/json", body: JSON.stringify(j) });
  });
  await page.goto("/#pictures");
  await page.reload();
  await expect(tiles.nth(1)).toHaveText("Not playing");
  await page.locator(".libtile").nth(1).click();
  await expect(sheet.getByRole("switch", { name: "Game day morning" })).toHaveCount(0);
  await expect(sheet.getByRole("switch", { name: "On a date" })).toBeVisible();
});

test("After your team wins is a switch on the sheet, and its pictures get a row in What plays when", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }, { n: "Trophy" }] });
  await page.goto("/#pictures");
  const tiles = page.locator(".libtile .libwhat");
  await page.locator(".libtile").nth(1).click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  // The switches in the order of the rules the panel plays.
  await expect(sheet.locator("[data-rules] .ctl > label")).toHaveText([/^Between games/, /^After your team wins/, /^Game day morning/, /^A time of day/, /^Time/, /^On a date/, /^Date/, /^Pin as the idle screen/]);
  const won = sheet.getByRole("switch", { name: "After your team wins" });
  await expect(won).toHaveAttribute("aria-checked", "false");
  await won.click();
  await expect(won).toHaveAttribute("aria-checked", "true");
  await expect(tiles.nth(1)).toHaveText("Between games, After your team wins");
  await expect.poll(async () => (await libPosts(request)).at(-1).q).toEqual({ set: "101", r: "3" });
  await sheet.getByRole("switch", { name: "Between games" }).click();
  await expect(tiles.nth(1)).toHaveText("After your team wins");
  await expect.poll(async () => (await libDoc(request)).items[1]).toMatchObject({ r: 2 });
  await page.keyboard.press("Escape");
  await tab(page, "display");
  await tab(page, "pictures");
  await expect(page.locator("#whenList label")).toHaveText([/^Between games\s*Fireworks$/, /^After your team wins\s*Trophy$/]);

  // Firmware from before the rule: no switch for it, and a picture with only
  // it on says Not playing.
  await page.route("**/gameday/library?_=*", async (route) => {
    const j = await (await route.fetch()).json();
    j.rules = 21;
    await route.fulfill({ status: 200, contentType: "application/json", body: JSON.stringify(j) });
  });
  await page.goto("/#pictures");
  await page.reload();
  await expect(tiles.nth(1)).toHaveText("Not playing");
  await page.locator(".libtile").nth(1).click();
  await expect(sheet.getByRole("switch", { name: "After your team wins" })).toHaveCount(0);
  await expect(sheet.getByRole("switch", { name: "Game day morning" })).toBeVisible();
});

test("A time of day turned on late in a minute starts two minutes on, so the panel hasn't passed it", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }] });
  await page.clock.setFixedTime(new Date("2026-12-24T23:58:55-06:00"));
  await page.goto("/#pictures");
  await page.locator(".libtile").nth(0).click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  await sheet.getByRole("switch", { name: "A time of day" }).click();
  // 11:58:55 PM: not 11:59 but midnight, which is minute 0.
  await expect.poll(async () => (await libPosts(request)).at(-1)?.q).toEqual({ set: "100", r: "9", t: "0" });
});

test("A time of day starts by the panel's clock when its time zone was picked by hand", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }] }, { tz: 0, tz_name: "US Eastern", tz_auto: false });
  await page.clock.setFixedTime(new Date("2026-12-24T16:59:30-06:00"));
  await page.goto("/#pictures");
  await page.locator(".libtile").nth(0).click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  await sheet.getByRole("switch", { name: "A time of day" }).click();
  // 4:59 PM here is 5:59 PM on the panel: a minute on is 6:00 PM, minute 1080.
  await expect.poll(async () => (await libPosts(request)).at(-1)?.q).toEqual({ set: "100", r: "9", t: "1080" });
  await expect(sheet.getByLabel("Time", { exact: true })).toHaveValue("18:00");
});

test("A time typed into the box is sent once, after the typing ends", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Lunch", r: 8, t: 720 }] });
  await page.clock.install();
  await page.goto("/#pictures");
  await page.locator(".libtile").nth(0).click();
  const time = page.getByRole("dialog", { name: "Picture" }).getByLabel("Time", { exact: true });
  await expect(time).toHaveValue("12:00");
  // The page's clock stands still, so the second the box waits passes only when the test says.
  await stopClock(page);
  const sets = async () => (await libPosts(request)).filter((p) => p.q.set).map((p) => p.q);
  await time.fill("13:00");
  await page.clock.runFor(900);
  await time.fill("13:30");
  await page.clock.runFor(900);
  expect(await sets()).toEqual([]);
  await page.clock.runFor(200);
  await expect.poll(sets).toEqual([{ set: "100", t: "810" }]);
  // Escape leaves the sheet and sends what is in the box, with no wait.
  await time.fill("14:00");
  await page.keyboard.press("Escape");
  await expect.poll(sets).toEqual([{ set: "100", t: "810" }, { set: "100", t: "840" }]);
});

test("A time of day is a switch with a time on the sheet, and its pictures get a row in What plays when", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }, { n: "Happy hour" }, { n: "Lunch", r: 8, t: 720 }] });
  await page.clock.setFixedTime(new Date("2026-12-24T16:59:30-06:00"));
  await page.goto("/#pictures");
  const tiles = page.locator(".libtile .libwhat");
  await expect(tiles.nth(2)).toHaveText("12:00 PM");
  await page.locator(".libtile").nth(1).click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const timed = sheet.getByRole("switch", { name: "A time of day" });
  const time = sheet.getByLabel("Time", { exact: true });
  await expect(timed).toHaveAttribute("aria-checked", "false");
  await expect(time).toBeHidden();
  // Turned on, it starts a minute from now: 5:00 PM is minute 1020.
  await timed.click();
  await expect(timed).toHaveAttribute("aria-checked", "true");
  await expect(time).toHaveValue("17:00");
  await expect(tiles.nth(1)).toHaveText("Between games, 5:00 PM");
  await expect.poll(async () => (await libPosts(request)).at(-1)?.q).toEqual({ set: "101", r: "9", t: "1020" });
  // Another time goes alone, and midnight and noon read as on a clock.
  await time.fill("00:05");
  await time.blur();
  await expect(tiles.nth(1)).toHaveText("Between games, 12:05 AM");
  await expect.poll(async () => (await libPosts(request)).at(-1)?.q).toEqual({ set: "101", t: "5" });
  await expect.poll(async () => (await libDoc(request)).items[1]).toMatchObject({ r: 9, t: 5 });
  // Off and on again keeps the time it had.
  await timed.click();
  await expect(time).toBeHidden();
  await expect(tiles.nth(1)).toHaveText("Between games");
  await timed.click();
  await expect(time).toHaveValue("00:05");
  await expect.poll(async () => (await libPosts(request)).at(-1)?.q).toEqual({ set: "101", r: "9" });
  await page.keyboard.press("Escape");
  await tab(page, "display");
  await tab(page, "pictures");
  await expect(page.locator("#whenList label")).toHaveText([/^Between games\s*Fireworks, Happy hour$/, /^A time of day\s*12:05 AM: Happy hour, 12:00 PM: Lunch$/]);

  // A time the panel refuses says so and the box goes back.
  await page.locator(".libtile").nth(1).click();
  await page.route("**/gameday/library?set=*", (route) => route.fulfill({ status: 400, json: { error: "That time isn't one. Pick an hour and a minute." } }));
  await time.fill("09:30");
  await time.blur();
  await expect(page.locator("#toast")).toHaveText("That time isn't one. Pick an hour and a minute.");
  await expect(time).toHaveValue("00:05");
  await page.unroute("**/gameday/library?set=*");

  // Firmware from before the rule: no switch and no time, and a picture with only it on says Not playing.
  await page.route("**/gameday/library?_=*", async (route) => {
    const j = await (await route.fetch()).json();
    j.rules = 23;
    await route.fulfill({ status: 200, contentType: "application/json", body: JSON.stringify(j) });
  });
  await page.goto("/#pictures");
  await page.reload();
  await expect(tiles.nth(2)).toHaveText("Not playing");
  await page.locator(".libtile").nth(2).click();
  await expect(sheet.getByRole("switch", { name: "A time of day" })).toHaveCount(0);
  await expect(sheet.getByLabel("Time", { exact: true })).toHaveCount(0);
});

test("Pin as the idle screen is a switch on the sheet, and pinned pictures get an Idle screen row", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }, { n: "Logo" }, { n: "Crest", r: 32 }] });
  await page.goto("/#pictures");
  const tiles = page.locator(".libtile .libwhat");
  await expect(tiles.nth(2)).toHaveText("Pin as the idle screen");
  await page.locator(".libtile").nth(1).click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const pin = sheet.getByRole("switch", { name: "Pin as the idle screen" });
  await expect(pin).toHaveAttribute("aria-checked", "false");
  await pin.click();
  await expect(pin).toHaveAttribute("aria-checked", "true");
  await expect(tiles.nth(1)).toHaveText("Between games, Pin as the idle screen");
  await expect.poll(async () => (await libPosts(request)).at(-1)?.q).toEqual({ set: "101", r: "33" });
  await expect.poll(async () => (await libDoc(request)).items[1]).toMatchObject({ r: 33 });
  await page.keyboard.press("Escape");
  await tab(page, "display");
  await tab(page, "pictures");
  // The pictures that take turns wait for the pinned ones, and their row says so.
  await expect(page.locator("#whenList label")).toHaveText([/^Between games\s*Fireworks, Logo\. They wait while a picture is pinned as the idle screen\.$/, /^Idle screen\s*Logo, Crest\. They take turns\.$/]);
  // Show between games off: each row says that and nothing after it.
  const sw = page.locator('#pane-pictures .cardsw[data-card="picture"] .sw');
  await sw.click();
  await tab(page, "display");
  await tab(page, "pictures");
  await expect(page.locator("#whenList small")).toHaveText(["Off: Fireworks, Logo. Turn on Show between games above.", "Off: Logo, Crest. Turn on Show between games above."]);
  await sw.click();
  await tab(page, "display");
  await tab(page, "pictures");
  await expect(page.locator("#whenList small").nth(1)).toHaveText("Logo, Crest. They take turns.");
  // One pinned alone has no turns to say.
  await page.locator(".libtile").nth(1).click();
  await pin.click();
  await page.keyboard.press("Escape");
  await expect(page.locator("#whenList label").nth(1)).toHaveText(/^Idle screen\s*Crest$/);
  // A picture added now waits for the pinned one, and the note says so.
  await page.setInputFiles("#libFile", pic("box_d2.gif"));
  await expect(page.locator("#toast")).toHaveText("Added box_d2. It waits while a picture is pinned as the idle screen. Tap it to show it now.");
  await expect(tiles.nth(3)).toHaveText("Between games");

  // Firmware from before the rule: no switch, and a picture with only it on says Not playing.
  await page.route("**/gameday/library?_=*", async (route) => {
    const j = await (await route.fetch()).json();
    j.rules = 31;
    await route.fulfill({ status: 200, contentType: "application/json", body: JSON.stringify(j) });
  });
  await page.goto("/#pictures");
  await page.reload();
  await expect(tiles.nth(2)).toHaveText("Not playing");
  await page.locator(".libtile").nth(2).click();
  await expect(sheet.getByRole("switch", { name: "Pin as the idle screen" })).toHaveCount(0);
  await expect(sheet.getByRole("switch", { name: "On a date" })).toBeVisible();
});

test("a panel without play rules shows no switches, and a refused rule leaves the switch as it was", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Tree" }] });
  // Firmware before play rules sends no rules and no r: every picture takes turns.
  await page.route("**/gameday/library?_=*", async (route) => {
    const j = await (await route.fetch()).json();
    delete j.rules;
    j.items.forEach((it) => delete it.r);
    await route.fulfill({ status: 200, contentType: "application/json", body: JSON.stringify(j) });
  });
  await page.goto("/#pictures");
  await page.locator(".libtile").click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  await expect(sheet.locator("[data-rules]")).toBeHidden();
  await expect(page.locator(".libtile .libwhat")).toHaveText("Between games");
  await page.keyboard.press("Escape");
  await page.unroute("**/gameday/library?_=*");
  await stepBack(page);
  await page.reload();
  await page.locator(".libtile").click();
  await page.route("**/gameday/library?set=*", (route) => route.fulfill({ status: 400, json: { error: "This panel's firmware doesn't play that rule. Update the panel first." } }));
  await sheet.getByRole("switch", { name: "Between games" }).click();
  await expect(page.locator("#toast")).toHaveText("This panel's firmware doesn't play that rule. Update the panel first.");
  await expect(sheet.getByRole("switch", { name: "Between games" })).toHaveAttribute("aria-checked", "true");
  await expect(page.locator(".libtile .libwhat")).toHaveText("Between games");
  await page.unroute("**/gameday/library?set=*");
  await page.route("**/gameday/library?set=*", (route) => route.fulfill({ status: 400, json: { error: "That date isn't one. Pick a month and a day in it." } }));
  await sheet.getByRole("switch", { name: "On a date" }).click();
  await expect(page.locator("#toast")).toHaveText("That date isn't one. Pick a month and a day in it.");
  await expect(sheet.getByRole("switch", { name: "On a date" })).toHaveAttribute("aria-checked", "false");
});

test("a rule the panel saved stays on the sheet when the list doesn't come back after it", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Tree" }] });
  await page.goto("/#pictures");
  await page.locator(".libtile").click();
  const between = page.getByRole("dialog", { name: "Picture" }).getByRole("switch", { name: "Between games" });
  await expect(between).toHaveAttribute("aria-checked", "true");
  await page.route("**/gameday/library?_=*", (route) => route.abort());
  await between.click();
  await expect(between).toHaveAttribute("aria-checked", "false");
  // Read from the mock once the tap's request has reached it.
  await expect.poll(async () => (await libDoc(request)).items[0].r).toBe(0);
  // The next tap turns it back on.
  await between.click();
  await expect.poll(async () => (await libPosts(request)).at(-1).q).toEqual({ set: "100", r: "1" });
  await expect(between).toHaveAttribute("aria-checked", "true");
});

// The panel's answers to a change of a picture's rules, held until go():
// how many have come in, and what becomes of each (by the order they came).
const holdSets = async (page, answer = (route) => route.continue()) => {
  const held = { seen: 0 };
  const gate = new Promise((go) => { held.go = go; });
  await page.route("**/gameday/library?set=*", async (route) => {
    const nth = held.seen++;
    await gate;
    await answer(route, nth);
  });
  return held;
};

test("A time of day turned on behind a save that is slow starts from when its own save goes out", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Fireworks" }] });
  await page.clock.setFixedTime(new Date("2026-12-24T17:00:30-06:00"));
  await page.goto("/#pictures");
  await page.locator(".libtile").click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const held = await holdSets(page);
  await sheet.getByRole("switch", { name: "Game day morning" }).click();
  await expect.poll(() => held.seen).toBe(1);
  await sheet.getByRole("switch", { name: "A time of day" }).click();
  // 5:00:30 PM at the tap: the sheet says 5:01 PM, and goes on saying it
  // while the first save is out, through 5:00:50 PM and into the next minute.
  const time = sheet.getByLabel("Time", { exact: true });
  await expect(time).toHaveValue("17:01");
  await page.clock.setFixedTime(new Date("2026-12-24T17:03:10-06:00"));
  await sheet.getByRole("switch", { name: "Between games" }).click();  // the sheet is drawn again
  await expect(time).toHaveValue("17:01");
  // The first save answers at 5:03:10 PM. 5:01 PM is past on the panel by
  // now: the time that goes out is 5:04 PM, minute 1024.
  held.go();
  await expect.poll(async () => (await libPosts(request)).map((p) => p.q)).toEqual([
    { set: "100", r: "5" }, { set: "100", r: "13", t: "1024" }, { set: "100", r: "12" }]);
  await expect(time).toHaveValue("17:04");
});

test("two switches tapped before the panel answers the first both stay", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Coffee" }] });
  await page.goto("/#pictures");
  await page.locator(".libtile").click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const morning = sheet.getByRole("switch", { name: "Game day morning" });
  const between = sheet.getByRole("switch", { name: "Between games" });
  const held = await holdSets(page);
  await morning.click();
  await expect.poll(() => held.seen).toBe(1);
  await between.click();
  // Both show at the tap, before any answer.
  await expect(morning).toHaveAttribute("aria-checked", "true");
  await expect(between).toHaveAttribute("aria-checked", "false");
  held.go();
  await expect.poll(async () => (await libPosts(request)).map((p) => p.q.r)).toEqual(["5", "4"]);
  await expect(page.locator(".libtile .libwhat")).toHaveText("Game day morning");
  await expect(morning).toHaveAttribute("aria-checked", "true");
  await expect(between).toHaveAttribute("aria-checked", "false");
  expect((await libDoc(request)).items[0].r).toBe(4);
});

test("of two quick taps, the one the panel didn't take goes back and the other stays", async ({ page, request }) => {
  // Which tap fails, how, and what the panel has afterward (4 is Game day morning, 1 Between games).
  const refuse = (route) => route.fulfill({ status: 500, json: { error: "The panel couldn't save its list of pictures. Try again." } });
  for (const [bad, fail, r] of [[0, refuse, 0], [1, refuse, 5], [0, (route) => route.abort(), 0], [1, (route) => route.abort(), 5]]) {
    await reset(request, { present: true, items: [{ n: "Coffee" }] });
    await page.goto("about:blank");
    await page.goto("/#pictures");
    await page.locator(".libtile").click();
    const sheet = page.getByRole("dialog", { name: "Picture" });
    const morning = sheet.getByRole("switch", { name: "Game day morning" });
    const between = sheet.getByRole("switch", { name: "Between games" });
    const held = await holdSets(page, (route, nth) => (nth === bad ? fail(route) : route.continue()));
    await morning.click();
    await expect.poll(() => held.seen).toBe(1);
    await between.click();
    held.go();
    await expect.poll(() => held.seen).toBe(2);
    await expect.poll(async () => (await libDoc(request)).items[0].r).toBe(r);
    await expect(morning).toHaveAttribute("aria-checked", String(!!(r & 4)));
    await expect(between).toHaveAttribute("aria-checked", String(!!(r & 1)));
    await page.unroute("**/gameday/library?set=*");
  }
});

test("a rule the panel saved without its answer arriving shows once the list is read", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Coffee" }] });
  await page.goto("/#pictures");
  await page.locator(".libtile").click();
  const morning = page.getByRole("dialog", { name: "Picture" }).getByRole("switch", { name: "Game day morning" });
  await page.route("**/gameday/library?set=*", async (route) => { await route.fetch(); await route.abort(); });
  await morning.click();
  await expect(page.locator("#toast")).toHaveText("Device did not respond. Try again.");
  await expect(page.locator(".libtile .libwhat")).toHaveText("Between games, Game day morning");
  await expect(morning).toHaveAttribute("aria-checked", "true");
});

test("a second tap builds on a change the panel saved without answering", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Coffee" }] });
  await page.goto("/#pictures");
  await page.locator(".libtile").click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const morning = sheet.getByRole("switch", { name: "Game day morning" });
  const between = sheet.getByRole("switch", { name: "Between games" });
  const held = await holdSets(page, async (route, nth) => {
    if (nth) return route.continue();
    await route.fetch();
    await route.abort();
  });
  await morning.click();
  await expect.poll(() => held.seen).toBe(1);
  await between.click();
  held.go();
  await expect.poll(async () => (await libPosts(request)).map((p) => p.q.r)).toEqual(["5", "4"]);
  await expect(morning).toHaveAttribute("aria-checked", "true");
  await expect(between).toHaveAttribute("aria-checked", "false");
  expect((await libDoc(request)).items[0].r).toBe(4);
});

test("with the answer and the list both lost, the next taps aren't sent until a list is read", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Coffee" }] });
  await page.goto("/#pictures");
  await page.locator(".libtile").click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const morning = sheet.getByRole("switch", { name: "Game day morning" });
  const between = sheet.getByRole("switch", { name: "Between games" });
  let reads = 0;
  await page.route("**/gameday/library?_=*", (route) => { reads++; route.abort(); });
  // The panel saves the first tap, and its answer is lost.
  const held = await holdSets(page, async (route, nth) => {
    if (nth) return route.continue();
    await route.fetch();
    await route.abort();
  });
  await morning.click();
  await expect.poll(() => held.seen).toBe(1);
  await between.click();
  held.go();
  // One read for the lost answer and one for the tap that waited.
  await expect.poll(() => reads).toBe(2);
  await expect(between).toHaveAttribute("aria-checked", "true");
  await expect(page.locator("#toast")).toHaveText("Device did not respond. Try again.");
  // Nor is a later tap: from the old rules it would turn Game day morning off again.
  await between.click();
  await expect.poll(() => reads).toBe(3);
  await expect(between).toHaveAttribute("aria-checked", "true");
  expect((await libPosts(request)).map((p) => p.q.r)).toEqual(["5"]);
  // Once the list reads, the tap goes with what the panel has.
  await page.unroute("**/gameday/library?_=*");
  await between.click();
  await expect.poll(async () => (await libPosts(request)).map((p) => p.q.r)).toEqual(["5", "4"]);
  await expect(morning).toHaveAttribute("aria-checked", "true");
  await expect(between).toHaveAttribute("aria-checked", "false");
});

test("a list that comes long after a lost answer still shows on the open sheet", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Coffee" }] });
  await page.clock.install();
  await page.goto("/#pictures");
  await page.locator(".libtile").click();
  const morning = page.getByRole("dialog", { name: "Picture" }).getByRole("switch", { name: "Game day morning" });
  let reads = 0;
  let go;
  const gate = new Promise((ok) => { go = ok; });
  await page.route("**/gameday/library?_=*", async (route) => { reads++; await gate; await route.continue(); });
  await page.route("**/gameday/library?set=*", async (route) => { await route.fetch(); await route.abort(); });
  await morning.click();
  await expect.poll(() => reads).toBe(1);
  // The page stops waiting for the list and shows what it last knew.
  await page.clock.runFor(9000);
  await expect(morning).toHaveAttribute("aria-checked", "false");
  go();
  await expect(morning).toHaveAttribute("aria-checked", "true");
});

test("On a date starts on the day of the tap, also when it is sent after midnight", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Coffee" }] });
  await page.clock.setFixedTime(new Date("2026-12-24T23:59:58-06:00"));
  await page.goto("/#pictures");
  await page.locator(".libtile").click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const held = await holdSets(page);
  await sheet.getByRole("switch", { name: "Game day morning" }).click();
  await expect.poll(() => held.seen).toBe(1);
  await sheet.getByRole("switch", { name: "On a date" }).click();
  await page.clock.setFixedTime(new Date("2026-12-25T00:00:03-06:00"));
  held.go();
  await expect.poll(async () => (await libPosts(request)).length).toBe(2);
  expect((await libPosts(request))[1].q).toMatchObject({ m: "12", d: "24" });
});

for (const partway of [false, true])
test("a list asked for before a delete doesn't bring the picture back" + (partway ? ", nor when the delete fails partway" : ""), async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Coffee" }, { n: "Tree" }] });
  if (partway)  // Coffee is gone, then the panel couldn't save its list: Tree is still there
    await page.route("**/gameday/library?delete=*", async (route) => {
      await request.post("/gameday/library?delete=100");
      await route.fulfill({ status: 500, json: { error: "The panel couldn't save its list of pictures. Try again.", deleted: 1, kept: 1 } });
    });
  // Counts the held list once the page is through with it: json() has given it
  // to the page, and a task later the page has drawn it or thrown it away.
  await page.addInitScript(() => {
    window.heldLists = 0;
    const json = Response.prototype.json;
    Response.prototype.json = async function () {
      const j = await json.call(this);
      if (this.headers.get("x-held")) setTimeout(() => { window.heldLists++; }, 0);
      return j;
    };
  });
  await page.goto("/#pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (2)");
  // The list read after a rule change is held until the delete is through.
  let reads = 0, had = 0;
  let go;
  const gate = new Promise((ok) => { go = ok; });
  await page.route("**/gameday/library?_=*", async (route) => {
    if (reads++) return route.continue();
    const r = await route.fetch();
    had = (await r.json()).items.length;
    await gate;
    await route.fulfill({ response: r, headers: { ...r.headers(), "x-held": "1" } });
  });
  await page.locator(".libtile").first().click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  await sheet.getByRole("switch", { name: "Game day morning" }).click();
  await expect.poll(() => had).toBe(2);
  page.once("dialog", (d) => d.accept());
  if (partway) {
    await sheet.getByRole("button", { name: "Done" }).click();
    await page.locator("#libSelect").click();
    await page.locator("#libAll").click();
    await page.locator("#libDel").click();
  } else {
    await sheet.locator("[data-del]").click();
  }
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  go();
  await page.waitForFunction(() => window.heldLists === 1);
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
});

test("a sheet closed and opened again shows the changes still on their way", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Coffee" }] });
  await page.goto("/#pictures");
  await page.locator(".libtile").click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const morning = sheet.getByRole("switch", { name: "Game day morning" });
  const between = sheet.getByRole("switch", { name: "Between games" });
  const held = await holdSets(page);
  await morning.click();
  await expect.poll(() => held.seen).toBe(1);
  await between.click();
  await sheet.getByRole("button", { name: "Done" }).click();
  await expect(sheet).toBeHidden();
  await page.locator(".libtile").click();
  await expect(morning).toHaveAttribute("aria-checked", "true");
  await expect(between).toHaveAttribute("aria-checked", "false");
  // One more tap, on the new sheet, goes after the two.
  await between.click();
  held.go();
  await expect.poll(async () => (await libPosts(request)).map((p) => p.q.r)).toEqual(["5", "4", "5"]);
  await expect(page.locator(".libtile .libwhat")).toHaveText("Between games, Game day morning");
  await expect(morning).toHaveAttribute("aria-checked", "true");
  await expect(between).toHaveAttribute("aria-checked", "true");
});

test("a picture deleted with changes still on their way is gone, with nothing sent after it", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "Coffee" }, { n: "Cheers" }] });
  await page.goto("/#pictures");
  await page.locator(".libtile").first().click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  const held = await holdSets(page);
  await sheet.getByRole("switch", { name: "Game day morning" }).click();
  await expect.poll(() => held.seen).toBe(1);
  await sheet.getByRole("switch", { name: "Between games" }).click();
  page.once("dialog", (d) => d.accept());
  await sheet.getByRole("button", { name: "Delete" }).click();
  await expect(sheet).toBeHidden();
  await expect(page.locator("#toast")).toHaveText("Deleted");
  held.go();
  // A change to the other picture goes in the same line, behind anything left of the first one's.
  await page.locator(".libtile", { hasText: "Cheers" }).click();
  await sheet.getByRole("switch", { name: "Between games" }).click();
  await expect(page.locator("#toast")).toHaveText("Saved");
  expect((await libPosts(request)).map((p) => p.q)).toEqual([{ delete: "100" }, { set: "100", r: "5" }, { set: "101", r: "0" }]);
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
});

// A 4 s, 160 by 90 test clip (ffmpeg's testsrc2, VP8).
const clip = () => pic("clip.webm", "video/webm");
// The page plays a clip and takes each frame as it shows, so a slow machine
// misses some. This plays the clip a frame at a time instead: the next frame
// comes once the page has asked for it.
const playByFrame = (page) => page.addInitScript(() => {
  const FPS = 10; // clip.webm's own
  const video = HTMLVideoElement.prototype;
  const ask = video.requestVideoFrameCallback;
  const playing = new WeakSet(), asked = new WeakSet();
  const step = (v) => {
    if (!playing.has(v) || !asked.has(v)) return;
    asked.delete(v);
    v.currentTime = (Math.floor(v.currentTime * FPS + 0.001) + 1.5) / FPS; // the middle of the next frame
  };
  video.play = async function () { playing.add(this); step(this); };
  video.pause = function () { playing.delete(this); };
  video.requestVideoFrameCallback = function (fn) {
    const id = ask.call(this, fn);
    asked.add(this);
    step(this);
    return id;
  };
});

test("a video clip becomes a GIF at the panel's size, with a start, a length and Fill the screen", async ({ page, request }) => {
  await reset(request, { present: true });
  await playByFrame(page);
  await page.goto("/#pictures");
  await expect(page.locator("#libEmpty")).toBeVisible();
  await page.setInputFiles("#libFile", clip());
  const sheet = page.getByRole("dialog", { name: "Video clip" });
  const info = sheet.locator("[data-info]");
  const gif = sheet.locator("[data-gif]");
  // 160 by 90 drawn as big as fits in 128 by 64 is 114 by 64; 3 s to start.
  await expect(info).toHaveText(/^114 by 64, 3 s, \d+ frames, \d+ KB$/);
  await expect(sheet.locator("[data-len] option")).toHaveText(["1 s", "2 s", "3 s", "4 s"]);
  await expect(gif).toHaveJSProperty("naturalWidth", 114);
  await expect(gif).toHaveJSProperty("naturalHeight", 64);
  await expect(sheet.locator("[data-at]")).toHaveText("0.0 s of 4.0 s");
  await expect(sheet.locator("[data-start]")).toHaveAttribute("max", "1.0");

  // 2 s from 1.5 s in.
  await sheet.locator("[data-len]").selectOption("2");
  await expect(sheet.locator("[data-start]")).toHaveAttribute("max", "2.0");
  await sheet.locator("[data-start]").fill("1.5");
  await expect(sheet.locator("[data-at]")).toHaveText("1.5 s of 4.0 s");
  await expect(info).toHaveText(/^114 by 64, 2 s, \d+ frames, \d+ KB$/);

  // Fill the screen crops it to the panel's whole shape.
  await sheet.getByRole("switch", { name: "Fill the screen" }).click();
  await expect(sheet.getByRole("switch", { name: "Fill the screen" })).toHaveAttribute("aria-checked", "true");
  await expect(info).toHaveText(/^128 by 64, 2 s, \d+ frames, \d+ KB$/);
  await expect(gif).toHaveJSProperty("naturalWidth", 128);
  const shown = Number((await info.textContent()).match(/(\d+) frames/)[1]);
  // Ten a second, less any frame the same as the one before it.
  expect(shown).toBeGreaterThan(10);
  expect(shown).toBeLessThanOrEqual(20);

  await sheet.getByRole("button", { name: "Add to panel" }).click();
  await expect(sheet).toBeHidden();
  await expect(page.locator("#toast")).toHaveText("Added clip. It takes turns between games. Tap it to show it now.");
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  const [up] = await libPosts(request);
  expect(up).toMatchObject({ q: { name: "clip" }, type: "image/gif" });
  // The mock reads the GIF's size and frames from the file the page sent.
  const item = (await libDoc(request)).items[0];
  expect(item).toMatchObject({ n: "clip", k: "gif", w: 128, h: 64, f: shown, b: up.bytes });
  // Every frame waits a tenth of a second; a frame kept for two waits two.
  expect(item.ms).toBe(2000);
  await page.locator(".libtile").click();
  await expect(page.getByRole("dialog", { name: "Picture" }).locator("[data-kind]")).toHaveText("GIF, " + shown + " frames");
});

// The clip sheet's GIF as one letter for each tenth of a second: r, g or b, its strongest color.
const gifTenths = (sheet) => sheet.locator("[data-gif]").evaluate(async (img) => {
  const gif = new ImageDecoder({ type: "image/gif", data: await (await fetch(img.src)).arrayBuffer() });
  await gif.tracks.ready;
  let out = "";
  for (let i = 0; i < gif.tracks.selectedTrack.frameCount; i++) {
    const { image } = await gif.decode({ frameIndex: i });
    const g = new OffscreenCanvas(1, 1).getContext("2d");
    g.drawImage(image, 0, 0, 1, 1);
    const px = [...g.getImageData(0, 0, 1, 1).data].slice(0, 3);
    out += "rgb"[px.indexOf(Math.max(...px))].repeat(Math.round(image.duration / 100000));
  }
  return out;
});

test("a video with long gaps between its frames keeps each picture up until the next one", async ({ page, request }) => {
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await libShown(page);
  // Three frames, as a screen recording has them: red at 0 s, green at 2 s, blue at 5 s.
  await page.setInputFiles("#libFile", pic("gaps.webm", "video/webm"));
  const sheet = page.getByRole("dialog", { name: "Video clip" });
  const info = sheet.locator("[data-info]");
  await expect(info).toHaveText(/ 3 s, 2 frames, \d+ KB$/);
  expect(await gifTenths(sheet)).toBe("r".repeat(20) + "g".repeat(10));
  // From 1.0 s, where the red one is up but has no time of its own.
  await sheet.locator("[data-start]").fill("1");
  await expect(sheet.locator("[data-at]")).toHaveText(/^1\.0 s of /);
  await expect(info).toHaveText(/ 3 s, 2 frames, \d+ KB$/);
  expect(await gifTenths(sheet)).toBe("r".repeat(10) + "g".repeat(20));
});

test("a video frame between two of the GIF's times is the one a gap after it keeps", async ({ page, request }) => {
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await libShown(page);
  // Red at 0 s, green at 1.16 s, blue at 1.24 s, green at 3.5 s: green takes 1.2 s, and blue is up from then on.
  await page.setInputFiles("#libFile", pic("gap-after-two.webm", "video/webm"));
  const sheet = page.getByRole("dialog", { name: "Video clip" });
  await expect(sheet.locator("[data-info]")).toHaveText(/ 3 s, \d+ frames, \d+ KB$/);
  // A slow browser can skip the green one, so 1.2 s may be blue.
  expect(await gifTenths(sheet)).toMatch(/^r{12}[gb]b{17}$/);
});

test("a video that never starts playing still becomes a GIF, and a frame that shows late adds no picture", async ({ page, request }) => {
  // Says it plays and stays where it is, so the page seeks to each time instead.
  // The frame it waited for shows at the last of those times, 2.9 s.
  await page.addInitScript(() => {
    HTMLMediaElement.prototype.play = () => Promise.resolve();
    HTMLVideoElement.prototype.requestVideoFrameCallback = function (shown) {
      this.addEventListener("seeked", () => { if (this.currentTime > 2.85) shown(0, { mediaTime: this.currentTime }); });
    };
  });
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await libShown(page);
  await page.setInputFiles("#libFile", pic("gaps.webm", "video/webm"));
  const sheet = page.getByRole("dialog", { name: "Video clip" });
  await expect(sheet.locator("[data-info]")).toHaveText(/ s, 2 frames, \d+ KB$/);
  const tenths = await gifTenths(sheet);
  expect(tenths).toHaveLength(30);
  // A seek can hand over the new frame a tenth late.
  expect(tenths).toMatch(/^r{20,21}g+$/);
});

// Counts what the page does to its videos: each jump to a time, and each pause.
const watchVideo = (page) => page.addInitScript(() => {
  const media = HTMLMediaElement.prototype;
  const time = Object.getOwnPropertyDescriptor(media, "currentTime");
  const pause = media.pause;
  window.seeks = 0;
  window.pauses = 0;
  Object.defineProperty(media, "currentTime", { ...time, set(t) { window.seeks++; time.set.call(this, t); } });
  media.pause = function () { window.pauses++; pause.call(this); };
  // With window.holdLate set, a frame later than still.webm's green one at 1 s never reaches the page.
  const ask = HTMLVideoElement.prototype.requestVideoFrameCallback;
  HTMLVideoElement.prototype.requestVideoFrameCallback = function (fn) {
    return ask.call(this, (now, meta) => { if (!window.holdLate || meta.mediaTime < 1.1) fn(now, meta); });
  };
});

test("a video that stands still for over 6 seconds plays through it, with no jump to each time in the pause", async ({ page, request }) => {
  await watchVideo(page);
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await libShown(page);
  // Red at 0 s, green at 1 s, then nothing new until blue at 7.5 s and 8.4 s.
  await page.setInputFiles("#libFile", pic("still.webm", "video/webm"));
  const sheet = page.getByRole("dialog", { name: "Video clip" });
  const info = sheet.locator("[data-info]");
  // 3 s ends inside the pause: the green one is the picture for the rest.
  await expect(info).toHaveText(/ 3 s, 2 frames, \d+ KB$/);
  expect(await gifTenths(sheet)).toBe("r".repeat(10) + "g".repeat(20));
  // One jump, to where the GIF starts.
  expect(await page.evaluate(() => window.seeks)).toBe(1);
  // 8 s spans the pause, and ends after the blue one's last time with a frame.
  await expect(sheet.locator("[data-len] option")).toHaveText(["1 s", "2 s", "3 s", "4 s", "5 s", "6 s", "8 s"]);
  await sheet.locator("[data-len]").selectOption("8");
  await expect(info).toHaveText(/ 8 s, 3 frames, \d+ KB$/);
  expect(await gifTenths(sheet)).toBe("r".repeat(10) + "g".repeat(65) + "b".repeat(5));
  expect(await page.evaluate(() => window.seeks)).toBe(2);
});

test("a change while the video stands still stops the GIF being made without waiting for the next frame", async ({ page, request }) => {
  await watchVideo(page);
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await libShown(page);
  await page.setInputFiles("#libFile", pic("still.webm", "video/webm"));
  const sheet = page.getByRole("dialog", { name: "Video clip" });
  const info = sheet.locator("[data-info]");
  await expect(info).toHaveText(/ 3 s, 2 frames, \d+ KB$/);
  // From here the page's timers run only when the test says; the video plays
  // on, and a frame after the green one is kept from the page, so on a slow
  // machine the blue one can't be what stops the GIF.
  await page.clock.install();
  await stopClock(page);
  await page.evaluate(() => { window.holdLate = true; });
  await sheet.locator("[data-len]").selectOption("8");
  // The green one is in, and the line counts the 10 before it of 80: the video is in its pause.
  await expect(info).toHaveText("Making the GIF... 13%");
  const pauses = await page.evaluate(() => window.pauses);
  await sheet.locator("[data-len]").selectOption("1");
  expect(await page.evaluate(() => window.pauses)).toBe(pauses);
  // Two tenths of a second later the 8 s one has stopped, and the 1 s one follows.
  await page.clock.runFor(200);
  // At least one more: on a slow machine the 1 s one may have paused too by now.
  expect(await page.evaluate(() => window.pauses)).toBeGreaterThan(pauses);
  await page.evaluate(() => { window.holdLate = false; });
  await expect(info).toHaveText(/ 1 s, 1 frame, \d+ KB$/);
  expect(await gifTenths(sheet)).toBe("r".repeat(10));
});

test("a tab put in the background while the GIF is made gets no frames, so the page jumps to each time left", async ({ page, request }) => {
  // Once the page has asked for its first frame the tab is hidden, as far as
  // the page can tell, and no frame ever comes, while the video plays on.
  await page.addInitScript(() => {
    let hidden = false;
    HTMLVideoElement.prototype.requestVideoFrameCallback = function () {
      if (hidden) return 0;
      hidden = true;
      setTimeout(() => {
        Object.defineProperty(document, "hidden", { get: () => true, configurable: true });
        document.dispatchEvent(new Event("visibilitychange"));
      }, 0);
      return 0;
    };
  });
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await libShown(page);
  await page.setInputFiles("#libFile", pic("still.webm", "video/webm"));
  const sheet = page.getByRole("dialog", { name: "Video clip" });
  await expect(sheet.locator("[data-info]")).toHaveText(/ 3 s, 2 frames, \d+ KB$/);
  const tenths = await gifTenths(sheet);
  expect(tenths).toHaveLength(30);
  // Green from 1 s, not the red one for all 3 s. A seek can hand over the new frame a tenth late.
  expect(tenths).toMatch(/^r{10,11}g+$/);
  // Asked for again with the tab still in the background: no play at all.
  await sheet.locator("[data-len]").selectOption("2");
  await expect(sheet.locator("[data-info]")).toHaveText(/ 2 s, \d frames, \d+ KB$/);
  // The late tenth can be the first here: the picture the 3 s one ended on.
  expect(await gifTenths(sheet)).toMatch(/^[rg]r{9,10}g{9,10}$/);
});

test("an upright clip on a wide panel says a sideways one fits better, and can still be added", async ({ page, request }) => {
  const sheet = page.getByRole("dialog", { name: "Video clip" });
  const line = sheet.locator("[data-upright]");
  const info = sheet.locator("[data-info]");
  const show = async (state, file, size) => {
    await reset(request, { present: true }, state);
    // One fresh load each time. Until the library answers, the page is on Home
    // with no #pictures in its address, so a reload then would stay on Home.
    await page.goto("about:blank");
    await page.goto("/#pictures");
    await libShown(page);
    // The panel's name comes with its size, which the line goes by.
    await expect(page.locator("#hostname")).not.toBeEmpty();
    await page.setInputFiles("#libFile", file);
    await expect(info).toHaveText(new RegExp("^" + size + ", .* KB$"), { timeout: 20000 });
  };
  const upright = pic("clip_upright.webm", "video/webm");
  // Stored sideways with a quarter turn, as a phone films upright.
  const turned = pic("clip_turned.mp4", "video/mp4");
  const wide = { panels: 2, rows: 1 };

  await show(wide, clip(), "114 by 64");
  await expect(line).toBeHidden();
  await show(wide, pic("clip_square.webm", "video/webm"), "64 by 64");
  await expect(line).toBeHidden();
  // The two square panels, 64x64 and 128x128.
  await show({ panels: 1, rows: 1 }, upright, "36 by 64");
  await expect(line).toBeHidden();
  await show({ panels: 2, rows: 2 }, upright, "36 by 64");
  await expect(line).toBeHidden();
  await show(wide, upright, "36 by 64");
  await expect(line).toBeVisible();
  await show(wide, turned, "36 by 64");
  await expect(line).toHaveText("This video is upright and your panel is wide, so only part of it shows, or it has black sides. A video taken sideways fits better.");
  await expect(line).toBeVisible();

  // Fill the screen crops it, and the line stays. Add still sends it.
  await sheet.getByRole("switch", { name: "Fill the screen" }).click();
  await expect(info).toHaveText(/^128 by 64, .* KB$/, { timeout: 20000 });
  await expect(line).toBeVisible();
  await sheet.getByRole("button", { name: "Add to panel" }).click();
  await expect(sheet).toBeHidden();
  expect((await libDoc(request)).items[0]).toMatchObject({ n: "clip_turned", w: 128, h: 64 });
});

test("Add right after moving the clip's start sends nothing until the new GIF is made", async ({ page, request }) => {
  // The slider's 300 ms wait, held until the test lets it go.
  await page.addInitScript(() => {
    const real = window.setTimeout;
    let held = null;
    window.setTimeout = (fn, ms, ...a) => (ms === 300 ? ((held = fn), -1) : real(fn, ms, ...a));
    window.isHeld = () => !!held;
    window.letGo = () => held();
  });
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await libShown(page);
  await page.setInputFiles("#libFile", clip());
  const sheet = page.getByRole("dialog", { name: "Video clip" });
  const info = sheet.locator("[data-info]");
  const add = sheet.getByRole("button", { name: "Add to panel" });
  const bytes = () => sheet.locator("[data-gif]").evaluate(async (i) => [...new Uint8Array(await (await fetch(i.src)).arrayBuffer())]);
  await expect(info).toHaveText(/ 3 s, .* KB$/);
  const old = await bytes();

  // Moves the slider and taps Add before the page gets another turn.
  await sheet.evaluate((s) => {
    window.moveAndAdd = (to) => {
      const start = s.querySelector("[data-start]");
      start.value = to;
      start.dispatchEvent(new Event("input", { bubbles: true }));
      s.querySelector("[data-add]").click();
    };
    window.moveAndAdd("0.5");
  });
  await expect(sheet.locator("[data-at]")).toHaveText("0.5 s of 4.0 s");
  await expect(add).toBeDisabled();
  await expect(sheet).toBeVisible();
  expect(await page.evaluate(() => window.isHeld())).toBe(true);
  expect(await libPosts(request)).toHaveLength(0);

  // A GIF still being made when the slider moves, here at its first frame,
  // never turns Add on: its clip pauses when its frames are done or it
  // stops, and the GIF would be ready in that same turn.
  await page.evaluate(() => {
    const video = HTMLVideoElement.prototype;
    const { pause, requestVideoFrameCallback: next } = video;
    video.requestVideoFrameCallback = function (fn) {
      video.requestVideoFrameCallback = next;
      return next.call(this, (...a) => { window.moveAndAdd("1"); fn(...a); });
    };
    window.paused = new Promise((ok) => {
      video.pause = function () { pause.call(this); setTimeout(ok, 0); };
    });
  });
  await sheet.locator("[data-len]").selectOption("2");
  await page.evaluate(() => window.paused);
  await expect(sheet.locator("[data-at]")).toHaveText("1.0 s of 4.0 s");
  await expect(add).toBeDisabled();
  await expect(info).not.toHaveText(/KB$/);
  expect(await libPosts(request)).toHaveLength(0);

  // Once the new GIF is made, Add sends that one.
  await page.evaluate(() => window.letGo());
  await expect(info).toHaveText(/ 2 s, .* KB$/);
  const made = await bytes();
  expect(made).not.toEqual(old);
  await add.click();
  await expect(sheet).toBeHidden();
  expect(await libPosts(request)).toHaveLength(1);
  const id = (await libDoc(request)).items[0].id;
  expect([...(await (await request.get("/gameday/library?file=" + id)).body())]).toEqual(made);
});

test("a clip the browser can't play, or one too big for the panel, says so and sends nothing", async ({ page, request }) => {
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await libShown(page);
  await page.setInputFiles("#libFile", { name: "phone.mp4", mimeType: "video/mp4", buffer: Buffer.from("not a video") });
  const sheet = page.getByRole("dialog", { name: "Video clip" });
  await expect(sheet.locator("[data-info]")).toHaveText("This browser can't play that clip. Try another browser, or save it as an MP4.");
  await expect(sheet.getByRole("button", { name: "Add to panel" })).toBeDisabled();
  await sheet.getByRole("button", { name: "Cancel" }).click();
  await expect(sheet).toBeHidden();

  // A panel whose pictures can be up to 4 KB.
  await page.route("**/gameday/library?_=*", async (route) => {
    const r = await route.fetch();
    await route.fulfill({ response: r, json: { ...(await r.json()), max: 4096 } });
  });
  await stepBack(page);
  await page.reload();
  await libShown(page);
  await page.setInputFiles("#libFile", clip());
  await expect(sheet.locator("[data-info]")).toHaveText(/^3 s makes a GIF of \d+ KB, and a picture can be up to 4 KB\. Pick a shorter length\.$/);
  await expect(sheet.getByRole("button", { name: "Add to panel" })).toBeDisabled();
  await page.keyboard.press("Escape");
  await expect(sheet).toBeHidden();
  expect(await libPosts(request)).toHaveLength(0);
});

// A file dropped on the Pictures tab, made in the page so its type can be empty.
const drop = (page, name, buffer) => page.evaluate(([name, b64]) => {
  const dt = new DataTransfer();
  dt.items.add(new File([Uint8Array.from(atob(b64), (c) => c.charCodeAt(0))], name, { type: "" }));
  document.querySelector("#pane-pictures").dispatchEvent(new DragEvent("drop", { dataTransfer: dt, bubbles: true, cancelable: true }));
}, [name, buffer.toString("base64")]);

test("a video dropped with no type opens the clip sheet by its ending, and other untyped files still say why", async ({ page, request }) => {
  await reset(request, { present: true });
  await page.goto("/#pictures");
  await expect(page.locator("#libEmpty")).toBeVisible();
  const sheet = page.getByRole("dialog", { name: "Video clip" });
  // A desktop browser can hand over a .mov or .mkv with no type at all.
  for (const name of ["Beach day.MOV", "clip.mkv"]) {
    await drop(page, name, clip().buffer);
    await expect(sheet.locator("[data-info]")).toHaveText(/^114 by 64, 3 s, \d+ frames, \d+ KB$/);
    await sheet.getByRole("button", { name: "Cancel" }).click();
    await expect(sheet).toBeHidden();
  }
  await expect(page.locator("#libNote")).toBeHidden();
  // No type and no video ending: tried as a picture, which it isn't.
  await drop(page, "notes.txt", Buffer.from("not a picture"));
  await expect(page.locator("#libNote")).toHaveText("That file isn't a picture the browser can open.");
  await expect(sheet).toBeHidden();
  expect(await libPosts(request)).toHaveLength(0);
});

test("the library's pictures load only once the Pictures tab opens, each once", async ({ page, request }) => {
  const items = Array.from({ length: 40 }, (_, i) => ({ n: "P" + i }));
  await reset(request, { present: true, items });
  const files = [];
  page.on("request", (r) => { const id = new URL(r.url()).searchParams.get("file"); if (id) files.push(id); });
  await page.goto("/");
  // The library and the state have both answered.
  await expect(page.locator("#tab-pictures")).toBeVisible();
  await expect(page.locator("#libCount")).toHaveText("Yours (40)");
  await open(page, "device/name");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  // Off the Pictures tab the grid has no picture in it, so nothing can ask for a file.
  for (const name of ["teams", "display", "device", "board"]) {
    await tab(page, name);
    await expect(page.locator("#libGrid img")).toHaveCount(0);
  }
  expect(files, "picture files asked for before the Pictures tab opened").toEqual([]);

  await tab(page, "pictures");
  await expect(page.locator(".libtile")).toHaveCount(40);
  await expect(page.locator(".libtile img[loading=lazy]")).toHaveCount(40);
  await expect.poll(() => files.length).toBeGreaterThan(0);
  // Back to Home and back again: the grid stays as it was built.
  await tab(page, "board");
  await tab(page, "pictures");
  await page.locator(".libtile").last().scrollIntoViewIfNeeded();
  await expect.poll(() => files.length).toBe(40);
  expect(new Set(files).size, "a picture file asked for twice").toBe(40);
});

test("the cards' link names the Pictures tab when the library answers after the state", async ({ page, request }) => {
  await reset(request, { present: true, items: [{ n: "One" }] });
  await request.post("/gameday/set", { form: { cards: "message:0,custom:0,picture:1" } });
  let release;
  const held = new Promise((ok) => (release = ok));
  await page.route("**/gameday/library?_=*", async (route) => { await held; await route.continue(); });
  await page.goto("/");
  await tab(page, "display");
  const go = page.locator("#cardList .also .linkbtn");
  await open(page, "display/turns");
  await expect(page.locator("#cardList .also")).toContainText("Also taking turns: your pictures");
  await expect(go).toHaveText("your pictures");
  release();
  await expect(page.locator("#tab-pictures")).toBeVisible();
  await expect(go).toHaveText("your pictures");
  await go.click();
  await expect(page.locator("#pane-pictures")).toBeVisible();
  await expect(page.locator('#pane-pictures .cardsw[data-card="picture"]')).toBeVisible();
});

// The panel's web server answers one request at a time (mock "serial"), so
// every request the page sends stands in line ahead of a save.
const served = async (request) => (await (await request.get("/_serial")).json()).served;
// What the page reads as it opens, which may still be in line at the tap.
const OPENING_READS = ["GET /gameday/state?", "GET /gameday/settings?", "GET /gameday/wifi?", "GET /update/Firmware?", "GET /gameday/library?_=", "GET /gameday/panels"];

test("on a panel that answers one at a time, a switch tapped at load is saved and read back next", async ({ page, request }) => {
  const items = Array.from({ length: 30 }, (_, i) => ({ n: "P" + i }));
  await request.post("/_reset", { data: { library: { present: true, items }, serial: true } });
  // One opening read stays out until the save is read back, so the tap comes
  // while the page is still opening, however slow the machine is.
  let release;
  const held = new Promise((ok) => (release = ok));
  await page.route("**/gameday/wifi?*", async (route) => { await held; await route.continue(); });
  try {
    await page.goto("/");
    await tab(page, "display");
    const sw = page.locator('#pane-display .sw[data-set="play"]');
    await open(page, "display/line");
    await expect(sw).toBeVisible();
    // On, as the panel has it: the settings are in, and the page saves a tap from here.
    await expect(sw).toHaveAttribute("aria-checked", "true");
    // The library is in, so its pictures would be in line by now.
    await expect(page.locator("#tab-pictures")).toBeVisible();
    const from = (await served(request)).length;
    await sw.click();
    // The save, then the first state read after it.
    let after = [];
    let save = -1;
    let back = -1;
    await expect.poll(async () => {
      after = (await served(request)).slice(from);
      save = after.findIndex((s) => s.startsWith("POST /gameday/set?play="));
      back = save < 0 ? -1 : after.findIndex((s, i) => i > save && s.startsWith("GET /gameday/state?"));
      return back;
    }).toBeGreaterThan(0);
    // Ahead of the read back: the save and what the page was still reading as
    // it opened. A picture file, or anything else the page didn't need yet,
    // would stand in line there, and on a panel each one is sent whole.
    const ahead = after.slice(0, back).filter((s, i) => i !== save);
    expect(ahead.filter((s) => !OPENING_READS.some((p) => s.startsWith(p))),
      "answered between the tap and the read back: " + after.slice(0, back + 1).join(", ")).toEqual([]);
    // The list of other panels comes once the opening reads are in.
    release();
    await expect.poll(async () => (await served(request)).some((s) => s.startsWith("GET /gameday/panels"))).toBe(true);
  } finally {
    release();
    await request.post("/_reset", { data: {} });
  }
});

test("on a panel that answers one at a time, an eighth connection closes the oldest one waiting, unanswered", async ({ playwright, baseURL, request }) => {
  // One request the panel never finishes holds the handler; seven
  // connections are all its sockets.
  await request.post("/_reset", { data: { serial: true, hang: "/gameday/wifi" } });
  const open = async () => (await (await request.get("/_serial")).json()).open;
  const clients = [];
  const client = async () => {
    const c = await playwright.request.newContext({ baseURL });
    clients.push(c);
    return c;
  };
  try {
    // The last test's page and its event stream have gone.
    await expect.poll(open).toBe(0);
    const stuck = (await client()).get("/gameday/wifi").catch(() => "dropped");
    await expect.poll(open).toBe(1);
    const reads = [];
    for (let i = 1; i <= 6; i++) {
      reads.push((await client()).get("/gameday/state?n=" + i).then((r) => r.status(), () => "dropped"));
      // Each counted in before the next, so the first is the oldest.
      await expect.poll(open).toBe(1 + i);
    }
    const eighth = (await client()).get("/gameday/state?n=8").then((r) => r.status(), () => "dropped");
    expect(await reads[0]).toBe("dropped");
    expect(await open()).toBe(7);
    // The stuck one lets go, and the rest are answered in turn.
    await clients[0].dispose();
    await stuck;
    expect(await Promise.all([...reads.slice(1), eighth])).toEqual([200, 200, 200, 200, 200, 200]);
    const served = (await (await request.get("/_serial")).json()).served;
    expect(served.filter((s) => s.startsWith("GET /gameday/state")).sort()).toEqual(
      [2, 3, 4, 5, 6, 8].map((n) => "GET /gameday/state?n=" + n));
  } finally {
    for (const c of clients) await c.dispose();
    await request.post("/_reset", { data: {} });
  }
});
