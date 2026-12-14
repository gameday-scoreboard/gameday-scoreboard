// The Pictures tab: the media library (GET/POST /gameday/library) against
// mock_device.py, and the page's own GIF decoder and encoder.
const fs = require("fs");
const path = require("path");
const base = require("@playwright/test");
const { expect } = base;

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

// The codec block of app.js, run in the page on its own: window.__gif.
const APP = fs.readFileSync(path.join(__dirname, "../../firmware/web/app.js"), "utf8");
const CODEC = APP.slice(APP.indexOf("  let gifRest = 0;"), APP.indexOf("  // ---- end GIF codec"));
const loadCodec = (page) => page.evaluate((src) => (0, eval)(src + ";window.__gif = { gifDecode, gifEncode };"), CODEC);

test("firmware without a library keeps the four-picture card and no Pictures tab", async ({ page, request }) => {
  for (const library of [undefined, { mounted: false }]) {
    await reset(request, library);
    await page.goto("/");
    await tab(page, "customize");
    await expect(page.locator("#picCard")).toBeVisible();
    await expect(page.locator("#tab-pictures")).toBeHidden();
    await expect(page.locator("#pane-pictures")).toBeHidden();
  }
  // An address that asks for the tab lands on Home.
  await page.goto("about:blank");
  await page.goto("/#pictures");
  await expect(page.locator("#pane-board")).toBeVisible();
});

test("an empty library: the tab, the space line and the first GIF through the fit screen", async ({ page, request }) => {
  await reset(request, { mounted: true });
  await page.goto("/#pictures");
  await expect(page.locator("#tab-pictures")).toBeVisible();
  await expect(page.locator("#pane-pictures")).toBeVisible();
  await tab(page, "customize");
  await expect(page.locator("#hostname")).not.toBeEmpty();
  await expect(page.locator("#picCard")).toBeHidden();
  await tab(page, "pictures");
  await expect(page.locator("#libCount")).toHaveText("Yours (0)");
  await expect(page.locator("#libSpace")).toHaveText("0.0 MB of 11.5 MB used");
  await expect(page.locator("#libEmpty")).toBeVisible();
  await expect(page.locator("#libSelect")).toBeHidden();

  // A 128 by 64 GIF of 4 frames, 80 ms each, on the mock's 2 by 1 board.
  await page.setInputFiles("#libFile", pic("box_d2.gif"));
  const fit = page.getByRole("dialog", { name: "Fit to the panel" });
  await expect(fit).toBeVisible();
  await expect(fit.locator("[data-n]")).toHaveValue("box_d2");
  expect(await fit.locator("canvas").evaluate((c) => [c.width, c.height])).toEqual([128, 64]);
  await expect(fit.locator("[data-size]")).toHaveText(/^\d+ KB of 1024 KB\. Fits\.$/);
  await fit.getByRole("radio", { name: "Fill" }).click();
  await expect(fit.getByText("Drag the picture to pick the part that shows.")).toBeVisible();
  await fit.getByRole("radio", { name: "Faster" }).click();
  await fit.locator("[data-n]").fill("Box");
  await expect(fit.locator("[data-size]")).toHaveText(/Fits\.$/);
  await fit.getByRole("button", { name: "Send to panel" }).click();
  await expect(fit).toBeHidden();
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  await expect(page.locator("#libEmpty")).toBeHidden();
  await expect(page.locator(".libtile .libname")).toHaveText("Box");
  await expect(page.locator(".libtile .libtags")).toHaveText("Between games");

  const [up] = await libPosts(request);
  expect(up).toMatchObject({ q: { name: "Box", r: "1", keep: "1" }, type: "image/gif" });
  // What the panel got: 128 by 64, the 4 frames at half their time.
  const doc = await libDoc(request);
  expect(doc.items[0]).toMatchObject({ n: "Box", k: "gif", w: 128, h: 64, f: 4, ms: 160, b: up.bytes });
  await expect(page.locator("#libSpace")).toHaveText("0.0 MB of 11.5 MB used");
  await expect(page.locator(".libtile img")).toHaveJSProperty("naturalWidth", 128);

  // A still goes as a PNG at the panel's size.
  await page.setInputFiles("#libFile", pic("tall.png", "image/png"));
  await expect(fit.locator("[data-speedrow]")).toBeHidden();
  await expect(fit.locator("[data-size]")).toHaveText(/Fits\.$/);
  await fit.getByRole("button", { name: "Send to panel" }).click();
  await expect(page.locator("#libCount")).toHaveText("Yours (2)");
  expect((await libDoc(request)).items[1]).toMatchObject({ n: "tall", k: "png", w: 128, h: 64, f: 1 });

  // Cancel sends nothing, and a file that isn't a picture says so.
  await page.setInputFiles("#libFile", { name: "notes.gif", mimeType: "image/gif", buffer: Buffer.from("not a gif") });
  await expect(fit.locator("[data-size]")).toHaveText("That file isn't a picture the browser can open.");
  await fit.getByRole("button", { name: "Cancel" }).click();
  await expect(fit).toBeHidden();
  expect(await libPosts(request)).toHaveLength(2);
});

test("the fit screen refuses a file over the panel's limit", async ({ page, request }) => {
  // Room for less than the noisy GIF needs.
  await reset(request, { mounted: true, total: 2048 });
  await page.goto("/#pictures");
  await page.setInputFiles("#libFile", pic("noise.gif"));
  const fit = page.getByRole("dialog", { name: "Fit to the panel" });
  await expect(fit.locator("[data-size]")).toHaveText(/^\d+ KB of 1024 KB\. Not enough room left\. Delete a picture first\.$/);
  await expect(fit.getByRole("button", { name: "Send to panel" })).toBeDisabled();
});

test("a GIF with more frames than the panel plays keeps every other one, with their time", async ({ page, request }) => {
  await reset(request, { mounted: true, frames: 2 });
  await page.goto("/#pictures");
  await page.setInputFiles("#libFile", pic("box_d2.gif"));
  const fit = page.getByRole("dialog", { name: "Fit to the panel" });
  await fit.getByRole("button", { name: "Send to panel" }).click();
  await expect(page.locator("#libCount")).toHaveText("Yours (1)");
  expect((await libDoc(request)).items[0]).toMatchObject({ f: 2, ms: 320 });
});

test("a picture's sheet saves its name and rules, and Show now plays it", async ({ page, request }) => {
  await reset(request, { mounted: true, items: [{ n: "Fireworks", r: 1 }] });
  await page.goto("/#pictures");
  await page.locator(".libtile").click();
  const sheet = page.getByRole("dialog", { name: "Picture" });
  await expect(sheet.locator("[data-n]")).toHaveValue("Fireworks");
  const chip = (name) => sheet.locator(".chip", { hasText: name });
  await expect(chip("Between games")).toHaveAttribute("aria-pressed", "true");
  await expect(sheet.locator("[data-trow]")).toBeHidden();
  const item = async () => (await libDoc(request)).items[0];

  await chip("After your team wins").click();
  await expect(chip("After your team wins")).toHaveAttribute("aria-pressed", "true");
  expect((await item()).r).toBe(3);

  // A time of day starts at noon; the picker changes it.
  await chip("A time of day").click();
  await expect(sheet.locator("[data-trow]")).toBeVisible();
  await expect(sheet.locator("[data-t]")).toHaveValue("12:00");
  expect(await item()).toMatchObject({ r: 11, t: 720 });
  await sheet.locator("[data-t]").fill("07:30");
  await expect.poll(async () => (await item()).t).toBe(450);

  // On a date: a month and a day, like a birthday.
  await chip("On a date").click();
  await expect(sheet.locator("[data-drow]")).toBeVisible();
  await sheet.locator("[data-m]").selectOption("12");
  await expect.poll(async () => (await item()).m).toBe(12);
  await sheet.locator("[data-d]").selectOption("25");
  await expect.poll(async () => (await item()).d).toBe(25);

  await sheet.getByRole("button", { name: "Pin as the idle screen" }).click();
  await expect(sheet.getByRole("button", { name: "Pin as the idle screen" })).toHaveAttribute("aria-checked", "true");
  await sheet.getByRole("button", { name: "Keep through a factory reset" }).click();
  await expect(sheet.getByRole("button", { name: "Keep through a factory reset" })).toHaveAttribute("aria-checked", "false");
  await sheet.locator("[data-n]").fill("New Year");
  await sheet.locator("[data-n]").press("Enter");
  await expect.poll(item).toMatchObject({ n: "New Year", r: 1 | 2 | 8 | 16 | 32, t: 450, m: 12, d: 25, keep: 0 });

  // Every save sends the whole picture.
  const sets = (await libPosts(request)).filter((p) => p.q.set);
  expect(sets.at(-1).q).toEqual({ set: "100", n: "New Year", r: "59", t: "450", m: "12", d: "25", keep: "0" });

  await sheet.getByRole("button", { name: "Show now" }).click();
  await expect.poll(async () => (await libDoc(request)).showing).toBe(100);
  await sheet.getByRole("button", { name: "Done" }).click();
  await expect(page.locator(".libtile .libname")).toHaveText("New Year");
  await expect(page.locator(".libtile .libtags i")).toHaveText(["On now", "Pinned", "Between games", "Wins", "7:30 AM", "Dec 25"]);

  // Delete from the sheet.
  await page.locator(".libtile").click();
  page.once("dialog", (d) => d.accept());
  await sheet.getByRole("button", { name: "Delete" }).click();
  await expect(sheet).toBeHidden();
  await expect(page.locator("#libEmpty")).toBeVisible();
});

test("Select picks several and deletes them in one request", async ({ page, request }) => {
  await reset(request, { mounted: true, items: [{ n: "One" }, { n: "Two" }, { n: "Three", k: "png" }] });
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

test("Export carries the pictures and Import brings them back once", async ({ page, request }) => {
  await reset(request, { mounted: true, items: [{ n: "One", r: 3, keep: 0 }, { n: "Two", k: "png", r: 16, m: 7, d: 4 }] });
  await page.goto("/#device");
  await expect(page.locator("#tab-pictures")).toBeVisible();
  await page.locator("#setupCard summary").click();
  await expect(page.locator("#backup")).toBeVisible();
  const [download] = await Promise.all([page.waitForEvent("download"), page.click("#bkExport")]);
  const doc = JSON.parse(fs.readFileSync(await download.path(), "utf8"));
  expect(doc.library.map(({ data, ...rest }) => rest)).toEqual([
    { n: "One", k: "gif", r: 3, t: 0, m: 0, d: 0, keep: 0 },
    { n: "Two", k: "png", r: 16, t: 0, m: 7, d: 4, keep: 1 }]);
  expect(Buffer.from(doc.library[0].data, "base64")).toEqual(fs.readFileSync(path.join(PICS, "box_d2.gif")));
  expect(Buffer.from(doc.library[1].data, "base64")).toEqual(fs.readFileSync(path.join(PICS, "blue.png")));

  // Onto a panel that already has One: only Two goes up, and the settings go without the library.
  await reset(request, { mounted: true, items: [{ n: "One" }] });
  await page.goto("about:blank");
  await page.goto("/#device");
  await expect(page.locator("#tab-pictures")).toBeVisible();
  await page.locator("#setupCard summary").click();
  await expect(page.locator("#backup")).toBeVisible();
  page.once("dialog", (d) => d.accept());
  await page.setInputFiles("#bkFile", { name: "b.json", mimeType: "application/json", buffer: Buffer.from(JSON.stringify(doc)) });
  await expect(page.locator("#toast")).toHaveText("1 picture came back, 1 already here");
  const log = await (await request.get("/_log")).json();
  expect(JSON.parse(log.find((p) => p.path === "/gameday/settings").body).library).toBeUndefined();
  const ups = log.filter((p) => p.path === "/gameday/library" && p.q.name);
  expect(ups.map((p) => [p.q, p.type])).toEqual([[{ name: "Two", r: "16", keep: "1", t: "0", m: "7", d: "4" }, "image/png"]]);
  expect((await libDoc(request)).items.map((it) => it.n)).toEqual(["One", "Two"]);
});

test("the GIF codec: encode then decode gives the same pixels, and Chromium agrees with the decoder", async ({ page, request }) => {
  await reset(request);
  await page.goto("/");
  await loadCodec(page);
  const fixtures = Object.fromEntries(["box_d2.gif", "box_d3.gif", "noise.gif", "still.gif"]
    .map((n) => [n, fs.readFileSync(path.join(PICS, n)).toString("base64")]));
  const out = await page.evaluate(async (fixtures) => {
    const { gifDecode, gifEncode } = window.__gif;
    const decodeAll = async (bytes) => {
      const frames = [];
      const info = await gifDecode(bytes, (rgba, ms) => frames.push({ px: rgba.slice(), ms }));
      return Object.assign(info, { frames });
    };
    const bytesOf = async (blob) => new Uint8Array(await blob.arrayBuffer());
    const res = {};
    // Pixel art in 200 colors: exact.
    const w = 128, h = 64, art = [];
    for (let n = 0; n < 3; n++) {
      const px = new Uint8ClampedArray(w * h * 4);
      for (let i = 0; i < w * h; i++) {
        const c = ((i % w) + (n === 2 ? 0 : n) * 7 + Math.floor(i / w) * 3) % 200;
        px.set([c, (c * 37) & 255, 255 - c, 255], i * 4);
      }
      art.push({ px, ms: n === 2 ? 30 : 120 });
    }
    // A frame the same as the one before merges into it.
    art.push({ px: art[2].px.slice(), ms: 50 });
    const gif = await bytesOf(await gifEncode(w, h, art));
    const back = await decodeAll(gif);
    res.exact = back.frames.length === 3 && back.frames.every((f, n) => f.px.every((v, i) => v === art[n].px[i]));
    res.exactMs = back.frames.map((f) => f.ms);
    // A smooth gradient of thousands of colors: 256 at most, each pixel close.
    const grad = new Uint8ClampedArray(w * h * 4);
    for (let i = 0; i < w * h; i++) grad.set([(i % w) * 2, Math.floor(i / w) * 4, ((i % w) + Math.floor(i / w)) & 255, 255], i * 4);
    const g2 = await bytesOf(await gifEncode(w, h, [{ px: grad, ms: 100 }]));
    const gb = await decodeAll(g2);
    let worst = 0;
    for (let i = 0; i < grad.length; i += 4) for (let q = 0; q < 3; q++) worst = Math.max(worst, Math.abs(gb.frames[0].px[i + q] - grad[i + q]));
    res.gradWorst = worst;
    // Chromium's own decoder reads the same pixels from what the encoder writes.
    const chromium = async (bytes, w, h) => {
      const dec = new ImageDecoder({ data: bytes, type: "image/gif" });
      await dec.tracks.ready;
      const c = new OffscreenCanvas(w, h), g = c.getContext("2d"), frames = [];
      for (let n = 0; n < dec.tracks.selectedTrack.frameCount; n++) {
        const { image } = await dec.decode({ frameIndex: n });
        g.fillStyle = "#000";
        g.fillRect(0, 0, w, h);
        g.drawImage(image, 0, 0);
        image.close();
        frames.push(g.getImageData(0, 0, w, h).data);
      }
      return frames;
    };
    if (window.ImageDecoder) {
      const theirs = await chromium(gif, w, h);
      res.chromiumExact = theirs.length === 3 && theirs.every((px, n) => px.every((v, i) => v === art[n].px[i]));
      const [g2px] = await chromium(g2, w, h);
      res.chromiumGrad = g2px.every((v, i) => v === gb.frames[0].px[i]);
    }
    // Chromium opens what the encoder writes.
    const url = URL.createObjectURL(new Blob([gif], { type: "image/gif" }));
    const img = new Image();
    await new Promise((ok, no) => { img.onload = ok; img.onerror = no; img.src = url; });
    res.natural = [img.naturalWidth, img.naturalHeight];
    // Each fixture, frame by frame, against Chromium's own decoder drawn on black.
    res.fixtures = {};
    for (const [name, data] of Object.entries(fixtures)) {
      const bytes = Uint8Array.from(atob(data), (ch) => ch.charCodeAt(0));
      const mine = await decodeAll(bytes);
      if (!window.ImageDecoder) { res.fixtures[name] = "no ImageDecoder"; continue; }
      const dec = new ImageDecoder({ data: bytes, type: "image/gif" });
      await dec.tracks.ready;
      const count = dec.tracks.selectedTrack.frameCount;
      const c = new OffscreenCanvas(mine.w, mine.h), g = c.getContext("2d");
      let diff = 0;
      for (let n = 0; n < count; n++) {
        const { image } = await dec.decode({ frameIndex: n });
        g.fillStyle = "#000";
        g.fillRect(0, 0, mine.w, mine.h);
        g.drawImage(image, 0, 0);
        image.close();
        const ref = g.getImageData(0, 0, mine.w, mine.h).data;
        for (let i = 0; i < ref.length; i++) if (Math.abs(ref[i] - mine.frames[n].px[i]) > 1) diff++;
      }
      res.fixtures[name] = { frames: mine.frames.length, chromium: count, diff, ms: mine.frames.map((f) => f.ms) };
    }
    return res;
  }, fixtures);
  expect(out.exact).toBe(true);
  // 120, 120, then the two 30 + 50 frames that are the same merged.
  expect(out.exactMs).toEqual([120, 120, 80]);
  expect(out.gradWorst).toBeLessThanOrEqual(24);
  expect(out.natural).toEqual([128, 64]);
  expect([out.chromiumExact, out.chromiumGrad]).toEqual([true, true]);
  expect(out.fixtures).toEqual({
    "box_d2.gif": { frames: 4, chromium: 4, diff: 0, ms: [80, 80, 80, 80] },
    "box_d3.gif": { frames: 4, chromium: 4, diff: 0, ms: [80, 80, 80, 80] },
    "noise.gif": { frames: 2, chromium: 2, diff: 0, ms: [50, 50] },
    "still.gif": { frames: 1, chromium: 1, diff: 0, ms: [100] },
  });
});
