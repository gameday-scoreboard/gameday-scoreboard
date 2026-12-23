// The page is Home, plus one page at a time behind Settings: a card is only on
// screen while its page is open. A test here is about the card, not about the
// way to it (ways.spec.js has those), so these helpers open the page a control
// is on before the test taps it or checks it, through the page's own address.
const fs = require("fs");
const path = require("path");

const app = fs.readFileSync(path.join(__dirname, "../../firmware/web/app.js"), "utf8");
// The pages and their cards, from PLAN at the top of app.js.
const PAGES = {};
const block = /\n {4}pages: \{\n([\s\S]*?)\n {4}\},/.exec(app)[1];
for (const m of block.matchAll(/^ {6}(\w+): \{.*?cards: \[([^\]]*)\]/gm)) PAGES[m[1]] = m[2].match(/\w+/g) || [];

// Opens the page the locator's first match sits on, if it's put away.
const reveal = async (locator) => {
  const page = locator.page();
  if (page.isClosed() || !page.url().startsWith("http")) return;
  // A role is looked up among what shows, so a put away control needs the wider search.
  const all = locator._selector.replace(/internal:role=([a-z]+)/g, "internal:role=$1[include-hidden=true]");
  const wide = all === locator._selector ? locator : new locator.constructor(locator._frame, all);
  await wide.evaluateAll((nodes, PAGES) => {
    if (!nodes.length || nodes.some((n) => !n.closest("#park") && n.offsetParent)) return;
    const put = nodes.find((n) => n.closest("#park"));
    if (put) {
      let card = put;
      while (card.parentElement.id !== "park") card = card.parentElement;
      const id = Object.keys(PAGES).find((k) => PAGES[k].includes(card.id));
      if (id && location.hash !== "#" + id) location.hash = "#" + id;
    } else if (nodes[0].closest("#home[hidden]")) location.hash = "#home";
  }, PAGES).catch(() => {});  // the page is on its way somewhere else
};

let patched = false;
const patch = (locator) => {
  if (patched) return;
  patched = true;
  const proto = Object.getPrototypeOf(locator);
  for (const name of ["click", "dblclick", "tap", "fill", "selectOption", "setInputFiles", "check", "uncheck", "press",
    "pressSequentially", "hover", "focus", "boundingBox", "dragTo", "scrollIntoViewIfNeeded", "selectText", "allInnerTexts", "innerText", "isVisible"]) {
    const was = proto[name];
    proto[name] = async function (...args) {
      await reveal(this);
      return was.apply(this, args);
    };
  }
  const was = proto._expect;
  proto._expect = async function (expression, options) {
    const end = Date.now() + (options.timeout === undefined ? 5000 : options.timeout);
    for (;;) {
      await reveal(this);
      const left = end - Date.now();
      const r = await was.call(this, expression, { ...options, timeout: Math.max(1, Math.min(left, 700)) });
      if (r.matches !== !!options.isNot || left <= 700) return r;
    }
  };
};

// The tabs the page had, as the places their controls are now.
const PLACE = { board: "home", teams: "teams", pictures: "pictures", display: "settings", device: "settings" };
const tab = (page, name) => page.evaluate((h) => { location.hash = "#" + h; }, PLACE[name] || name);

module.exports = { patch, reveal, tab, PAGES };
