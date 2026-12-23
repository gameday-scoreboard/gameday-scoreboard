// Takes a test to where a control is on the device page. Home shows now and
// the panel's day; every setting is in a section of another page, and only
// the open section shows. Most tests are about a setting, not about finding
// it, so an action or a check on a control first opens its section, by its
// address (#game/celebrate), as a link to it would. day.spec.js tests the
// ways there that an owner taps.
const base = require("@playwright/test");

const OLD = { board: "home", display: "home", device: "panel", teams: "teams", pictures: "between/pictures" };
const goTo = (page, place) => page.evaluate((h) => {
  if (location.hash.slice(1) !== h) location.hash = h;
}, place);

// The page that a control's section is on, when it isn't the one showing.
// A row the page hides is left alone, once its section is open. waits: a
// control drawn after the panel's first answer gets a moment to be there.
const reach = async (locator, waits = 0) => {
  const page = locator.page();
  const where = () => locator.evaluateAll(([n]) => {
    if (!n) return null;
    const sec = n.closest(".sec");
    const pane = n.closest(".pane");
    const place = pane && pane.dataset.place;
    // A section the page is still hiding: it may show once the panel has answered
    if (sec && sec.hidden) return null;
    if (sec && !n.closest(".sech") && (pane.hidden || sec.querySelector(".cbody").hidden)) return place + "/" + sec.dataset.sec;
    if (pane) return pane.hidden ? place : "";
    return n.closest("#nowCol") && !document.querySelector("#nowCol").offsetParent ? "home" : "";
  }).catch(() => null);
  // A role or a link isn't there while its section is shut, so the card that
  // the locator starts from ("#flCard") says where to go.
  const card = (String(locator).match(/locator\('(#[\w-]+)/) || [])[1];
  if (card && !(await locator.count())) {
    const at = await page.locator(card).evaluateAll(([n]) => {
      const sec = n && n.closest(".sec");
      return sec && !sec.hidden && (sec.querySelector(".cbody").hidden || n.closest(".pane").hidden) ? n.closest(".pane").dataset.place + "/" + sec.dataset.sec : "";
    }).catch(() => "");
    if (at) await goTo(page, at);
  }
  let to = await where();
  for (const end = Date.now() + waits; to === null && Date.now() < end; to = await where()) await page.waitForTimeout(50);
  if (to) await goTo(page, to);
};
// Opens the section of a control: for a control a role or a text can't find while it's shut.
const open = async (page, selector) => {
  await page.locator(selector).first().waitFor({ state: "attached" });
  await reach(page.locator(selector), 3000);
};

// A dropdown the page shows as buttons: the button of that option.
const buttonFor = async (sel, option) => {
  const id = await sel.evaluate((n) => (n.hidden && document.querySelector(`[data-for="${n.id}"]`) ? n.id : "")).catch(() => "");
  if (!id) return null;
  const at = await sel.evaluate((n, o) => [...n.options].filter((x) => !x.hidden)
    .findIndex((x) => (typeof o === "string" ? x.value === o || x.text === o : o.label !== undefined ? x.text === o.label : x.value === o.value)), option);
  return sel.page().locator(`[data-for="${id}"] button`).nth(at);
};

let patched = false;
const patch = (page) => {
  if (patched) return;
  patched = true;
  const L = Object.getPrototypeOf(page.locator("body"));
  for (const name of ["click", "dblclick", "fill", "press", "pressSequentially", "check", "uncheck", "hover", "tap", "focus", "boundingBox", "scrollIntoViewIfNeeded", "dragTo"]) {
    const was = L[name];
    L[name] = async function (...args) {
      await reach(this, 3000);
      if (name === "focus" && await buttonFor(this, "")) return undefined;
      return was.apply(this, args);
    };
  }
  const select = L.selectOption;
  L.selectOption = async function (option, ...rest) {
    await reach(this, 3000);
    const b = await buttonFor(this, option);
    return b ? b.click() : select.call(this, option, ...rest);
  };
};
const test = base.test.extend({
  page: async ({ page }, use) => {
    patch(page);
    await use(page);
  },
});
// The checks on what shows go there first too, hidden rows included: a row
// that's gone has to be gone from its open section.
const shows = (name) => async function (locator, ...args) {
  const own = args.length && typeof args[args.length - 1] === "object" && !(args[args.length - 1] instanceof RegExp) ? args.pop() : {};
  const end = Date.now() + (own.timeout || 5000);
  for (;;) {
    await reach(locator);
    const e = base.expect(locator);
    try {
      await (this.isNot ? e.not : e)[name](...args, { ...own, timeout: Math.max(1, Math.min(700, end - Date.now())) });
      return { pass: !this.isNot, message: () => "" };
    } catch (err) {
      if (Date.now() >= end) return { pass: this.isNot, message: () => err.message };
    }
  }
};
const expect = base.expect.extend(Object.fromEntries(["toBeVisible", "toBeHidden", "toBeFocused", "toBeInViewport", "toHaveCSS", "toBeEnabled"].map((n) => [n, shows(n)])));

module.exports = {
  test, expect, open, goTo,
  tab: (page, name) => goTo(page, OLD[name] || name),
  unfold: (page, id) => open(page, id),
};
