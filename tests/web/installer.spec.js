// The installer page (docs/site/index.html): what it says when it can't
// install, and what it shows of the one we sell. The page is served from the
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
async function open(page, { usb = true, script = true } = {}) {
  await page.addInitScript(({ usb: has }) => {
    delete Navigator.prototype.serial;
    if (has) Object.defineProperty(Navigator.prototype, "serial", { value: {}, configurable: true });
  }, { usb });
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

test("an owner is sent to setup, help and the warranty form, not to the installer", async ({ page }) => {
  await open(page);
  const door = page.locator("section", { has: page.getByRole("heading", { name: "I bought one" }) });
  await expect(door).toContainText("It's already installed");
  await expect(door.getByRole("link", { name: "Set it up" })).toHaveAttribute("href", "https://app.gameday-scoreboard.com/setup/");
  await expect(door.getByRole("link", { name: "Get help" })).toHaveAttribute("href", "/support/");
  await expect(door.getByRole("link", { name: "warranty form" })).toHaveAttribute("href", "https://support.gameday-scoreboard.com/claim");
  await expect(door).toContainText("Let go at 10 seconds to reset Wi-Fi, or at 20 to erase everything.");
  await expect(door.locator('a[href="#install"]')).toHaveCount(0);
});

test("a builder's door leads to the installer on the same page", async ({ page }) => {
  await open(page);
  const door = page.locator("section", { has: page.getByRole("heading", { name: "I'm building one" }) });
  await door.getByRole("link", { name: "Install it" }).click();
  await expect(page.getByRole("heading", { name: "Install on a board you built" })).toBeInViewport();
  await expect(page.getByRole("status")).toHaveText("Pick your board first.");
});

for (const works of [true, false]) {
  test(`Copy the link ${works ? "copies the installer's address" : "shows the address when copying fails"}`, async ({ page }) => {
    await page.addInitScript((works) => {
      Object.defineProperty(navigator, "clipboard", {
        value: { writeText: async (t) => { if (!works) throw new Error("no clipboard"); window.copied = t; } },
      });
    }, works);
    await open(page, { usb: false });
    await page.getByRole("button", { name: "Copy the link" }).click();
    const copy = page.locator("#copy-link");
    if (works) {
      await expect(copy).toHaveText("Copied");
      expect(await page.evaluate(() => window.copied)).toBe("https://install.gameday-scoreboard.com/#install");
    } else {
      await expect(copy).toHaveText("install.gameday-scoreboard.com");
    }
  });
}

test("the fonts are served from this site", async ({ page }) => {
  const asked = [];
  page.on("request", (r) => asked.push(r.url()));
  await open(page);
  await page.evaluate(() => document.fonts.ready);
  const fonts = asked.filter((u) => /\.woff2?$/.test(u));
  expect(fonts.length).toBeGreaterThan(0);
  for (const u of fonts) expect(u).toMatch(/^https:\/\/install\.gameday-scoreboard\.com\/media\/fonts\//);
  for (const u of fonts) expect(fs.existsSync(path.join(SITE, new URL(u).pathname))).toBe(true);
});

test("the picture of the scoreboard loads", async ({ page }) => {
  await open(page);
  const picture = page.getByRole("img", { name: /Game Day Scoreboard in its black case/ });
  await expect.poll(() => picture.evaluate((i) => i.naturalWidth)).toBeGreaterThan(0);
});

test("the buy button has the price search engines are given", async ({ page }) => {
  await open(page);
  const { offers } = JSON.parse(await page.locator('script[type="application/ld+json"]').first().textContent());
  const buy = page.getByRole("link", { name: "Buy one" });
  await expect(buy).toHaveText(`Buy one, $${offers.price}`);
  await expect(buy).toHaveAttribute("href", offers.url);
});
