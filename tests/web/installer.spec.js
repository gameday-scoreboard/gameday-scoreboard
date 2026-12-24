// The installer page (docs/site/index.html): what it says when it can't
// install, and that its video can be stopped. The page is served from the
// repo, and the installer's own script (esp-web-tools, on unpkg.com) is a
// stand-in, so nothing here needs the internet.
const { test, expect } = require("@playwright/test");
const fs = require("node:fs");
const path = require("node:path");

const SITE = path.join(__dirname, "../../docs/site");
const PAGE = "https://install.gameday-scoreboard.com/"; // every request to it is answered below
const STAND_IN = `customElements.define("esp-web-install-button", class extends HTMLElement {
  connectedCallback() { this.attachShadow({ mode: "open" }).innerHTML = '<slot name="activate"></slot>'; }
});`;

// usb: whether the browser can reach a USB port. script: whether the installer's script loads.
// It can be a promise, for a script that's still on its way.
async function open(page, { usb = true, script = true, saveData = false } = {}) {
  await page.addInitScript(({ usb: has, saveData: less }) => {
    if (less) Object.defineProperty(Navigator.prototype, "connection", { value: { saveData: true }, configurable: true });
    delete Navigator.prototype.serial;
    if (has) Object.defineProperty(Navigator.prototype, "serial", { value: {}, configurable: true });
    window.plays = 0;
    HTMLMediaElement.prototype.play = function () { window.plays++; return Promise.resolve(); };
  }, { usb, saveData });
  await page.route("https://unpkg.com/**", async (r) => await script
    ? r.fulfill({ contentType: "text/javascript", headers: { "access-control-allow-origin": "*" }, body: STAND_IN })
    : r.abort());
  await page.route(`${PAGE}**`, (r) => {
    const file = path.join(SITE, new URL(r.request().url()).pathname.replace(/\/$/, "/index.html"));
    if (!fs.existsSync(file)) return r.fulfill({ status: 404 });
    if (!file.endsWith(".html")) return r.fulfill({ path: file });
    // The stand-in can't match the real script's hash.
    return r.fulfill({ contentType: "text/html", body: fs.readFileSync(file, "utf8").replace(/\s+integrity="[^"]*"/, "") });
  });
  await page.goto(PAGE, { waitUntil: "commit" });
  await expect(page.locator("footer")).toBeVisible();
}

const board = (page, name) => page.getByRole("button", { name });
const install = (page) => page.getByRole("button", { name: "Install Game Day Scoreboard" });

test("a picked board says what to do next, and Install takes that board's build", async ({ page }) => {
  await open(page);
  await expect(page.locator("#no-usb")).toBeHidden();
  await expect(install(page)).toBeHidden();
  await board(page, /Waveshare/).click();
  await expect(page.getByRole("status")).toHaveText("Waveshare picked. Plug the controller into this computer over USB, then click Install.");
  await expect(install(page)).toBeVisible();
  await expect(page.locator("esp-web-install-button")).toHaveAttribute("manifest", "firmware/waveshare/manifest.json");
  await board(page, /MoonHub75/).click();
  await expect(page.getByRole("status")).toContainText("MoonHub75 picked.");
  await expect(page.locator("esp-web-install-button")).toHaveAttribute("manifest", "firmware/moonhub75/manifest.json");
});

test("a browser with no USB hears it before picking a board, and gets no Install button", async ({ page }) => {
  await open(page, { usb: false });
  await expect(page.locator("#no-usb")).toBeVisible();
  await board(page, /Waveshare/).click();
  await expect(page.getByRole("status")).toHaveText("Waveshare picked. Installing it needs Chrome or Edge on a computer.");
  await expect(install(page)).toBeHidden();
});

test("an installer script that doesn't load says so, and nothing else", async ({ page }) => {
  await open(page, { script: false });
  await board(page, /Waveshare/).click();
  await expect(page.getByRole("status")).toHaveText("Waveshare picked, but the installer didn't load. Check your connection and any ad blocker, then reload this page.");
  await expect(install(page)).toBeHidden();
});

for (const loads of [true, false]) {
  test(`a board picked while the script is on its way: it ${loads ? "loads" : "fails"}`, async ({ page }) => {
    let answer;
    await open(page, { script: new Promise((done) => { answer = done; }) });
    await board(page, /Waveshare/).click();
    await expect(page.getByRole("status")).toHaveText("Waveshare picked. Loading the installer...");
    await expect(install(page)).toBeHidden();
    answer(loads);
    await expect(page.getByRole("status")).toContainText(loads ? "then click Install." : "the installer didn't load.");
    await expect(install(page)).toBeVisible({ visible: loads });
  });
}

test.describe("on an Android phone, whose Chrome can have serial", () => {
  test.use({ userAgent: "Mozilla/5.0 (Linux; Android 16; Pixel 7a) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/148.0.0.0 Mobile Safari/537.36" });
  test("the page says to use a computer", async ({ page }) => {
    await open(page);
    await expect(page.locator("#no-usb")).toBeVisible();
    await board(page, /Waveshare/).click();
    await expect(install(page)).toBeHidden();
  });
});

test("the video waits for a tap when the visitor saves data", async ({ page }) => {
  await open(page, { saveData: true });
  await expect(page.locator("#demo")).toBeVisible();
  expect(await page.evaluate(() => window.plays)).toBe(0);
});

test("the video plays by itself unless the visitor wants less motion, and has controls", async ({ page }) => {
  await open(page);
  await expect(page.locator("#demo")).toHaveAttribute("controls", "");
  expect(await page.evaluate(() => window.plays)).toBe(1);
  await page.emulateMedia({ reducedMotion: "reduce" });
  await page.reload();
  await expect(page.locator("#demo")).toBeVisible();
  expect(await page.evaluate(() => window.plays)).toBe(0);
});
