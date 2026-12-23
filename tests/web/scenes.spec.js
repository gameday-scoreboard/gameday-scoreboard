// The pictures of what the panel shows (firmware/web/scenes.js), drawn in a
// blank page: every scene at every panel size, with full, empty and no facts.
const fs = require("fs");
const path = require("path");
const { test, expect } = require("@playwright/test");

const SCENES = ["pre", "live", "multi", "celebrate", "final", "next", "countdown", "clock", "gameleaders", "top25", "news", "golf",
  "weather", "gamedaycard", "message", "custom", "picture", "night", "dark", "shot", "effects", "no-such-scene"];
const SIZES = [[64, 64], [128, 64], [192, 64], [256, 64], [128, 128]];
const FACTS = {
  us: { abbr: "DAL", color: "#003594", rec: "1-0", score: 21, img: null },
  them: { abbr: "PHI", color: "#004c54", rec: "0-1", score: 17, img: null },
  sport: "football", day: "SUN", time: "3:25 PM", tv: "FOX", left: "2d 14h", period: "Q3", clock: "4:12", sit: "3RD & 6",
  line: "3rd & 6 at PHI 24   ·   Dončić’s pass for 14 yards", speed: 10, records: true, field: true, win: true, games: 1, look: 0,
  others: [{ a: "KC", as: 14, b: "LV", bs: 10, ac: "#e31837", bc: "#a5acaf" }, { a: "GB", as: 7, b: "CHI", bs: 20, ac: "#204e32", bc: "#0b162a" },
    { a: "SF", as: 28, b: "SEA", bs: 27, ac: "#aa0000", bc: "#002a5c" }],
  celebrate: 2, big: true, clock12: "10:42 PM", date: "Mon, Dec 14", level: 255, msg: "Wings $5 till 7", name: "Christmas", days: 2,
  temp: 47, unit: "F", cond: "Rain", hi: 52, lo: 41, head: "Cowboys sign a new kicker", pic: null, shot: null,
};

test.beforeEach(async ({ page }) => {
  await page.setContent("<canvas></canvas>");
  // panelScene keeps an error in a scene from the page; here each is counted
  const source = fs.readFileSync(path.join(__dirname, "../../firmware/web/scenes.js"), "utf8");
  expect(source.split("catch (e) {").length).toBe(2);
  await page.addScriptTag({ content: source.replace("catch (e) {", "catch (e) { window.errors.push(id + ': ' + e.message);") });
  // One picture: how many pixels are lit, the brightest, and all of them as
  // text to compare
  await page.evaluate(() => {
    window.errors = [];
    window.draw = (w, h, id, facts, t = 0) => {
      const c = document.createElement("canvas");
      c.width = w;
      c.height = h;
      const g = c.getContext("2d");
      panelScene(g, w, h, id, facts, t);
      const px = g.getImageData(0, 0, w, h).data;
      let lit = 0, top = 0, all = "";
      for (let i = 0; i < px.length; i += 4) {
        const v = Math.max(px[i], px[i + 1], px[i + 2]);
        if (v > 40) lit++;
        top = Math.max(top, v);
        all += String.fromCharCode(px[i] + 32, px[i + 1] + 32, px[i + 2] + 32);
      }
      // A clip or a move left behind would spoil the next picture
      g.fillStyle = "#010203";
      g.fillRect(0, 0, 1, 1);
      g.fillRect(w - 1, h - 1, 1, 1);
      const end = g.getImageData(w - 1, h - 1, 1, 1).data, start = g.getImageData(0, 0, 1, 1).data;
      return { lit, top, all, clean: end[2] === 3 && start[2] === 3 };
    };
  });
});

for (const [w, h] of SIZES)
  test(`every scene draws at ${w}x${h}`, async ({ page }) => {
    const got = await page.evaluate(([w, h, ids, facts]) => ids.flatMap((id) => [["full", facts], ["empty", {}], ["no", undefined]].map(([kind, f]) => {
      const { lit, top, clean } = draw(w, h, id, f, 1.5);
      return { id, kind, lit, top, clean };
    })), [w, h, SCENES, FACTS]);
    expect(await page.evaluate(() => errors)).toEqual([]);
    for (const p of got) {
      const which = `${p.id} with ${p.kind} facts`;
      expect(p.clean, which).toBe(true);
      if (p.id === "dark") {
        expect(p.top, which).toBeGreaterThan(20);
        expect(p.top, which).toBeLessThan(80);
      } else {
        expect(p.lit, which).toBeGreaterThan(60);
      }
    }
  });

test("odd facts draw something and never throw", async ({ page }) => {
  const lit = await page.evaluate(([ids, facts]) => ids.map((id) => {
    const odd = { us: null, them: { abbr: 7, color: "teal", score: "x", rec: 3, img: {} }, sport: "curling", line: 12, sit: {}, others: [null, {}], games: 4, look: 9,
      speed: "fast", temp: "warm", cond: 5, clock12: "noon", days: -3, level: NaN, celebrate: "2", period: [], shot: {}, pic: { width: 0 } };
    return [id, draw(128, 64, id, odd, NaN).lit, draw(128, 64, id, { ...facts, us: undefined }, -5).lit];
  }), [SCENES.filter((id) => id !== "dark"), FACTS]);
  for (const [id, a, b] of lit) {
    expect(a, id).toBeGreaterThan(20);
    expect(b, id).toBeGreaterThan(60);
  }
});

test("a setting changes its picture", async ({ page }) => {
  const same = await page.evaluate(([facts]) => {
    const pic = (id, more, t = 1) => draw(128, 64, id, { ...facts, ...more }, t).all;
    const out = {};
    const differ = (name, ...pics) => { out[name] = new Set(pics).size === pics.length; };
    differ("celebrate", ...[0, 1, 2].map((celebrate) => pic("celebrate", { celebrate })));
    differ("field", pic("live", {}), pic("live", { field: false }));
    differ("win", pic("live", {}), pic("live", { win: false }));
    differ("records before", pic("pre", {}), pic("pre", { records: false }));
    differ("records live", pic("live", {}), pic("live", { records: false }));
    differ("line", pic("live", {}), pic("live", { line: "" }));
    differ("speed", pic("live", {}), pic("live", { speed: 20 }));
    differ("games and look", ...[2, 4].flatMap((games) => [0, 1, 2].map((look) => pic("multi", { games, look }))));
    differ("level", ...[1, 60, 160, 255].map((level) => pic("night", { level })));
    differ("motion", pic("celebrate", {}, 0), pic("celebrate", {}, 1));
    out["night at full is the clock"] = pic("night", { level: 255 }) === pic("clock", {});
    out["the same facts and seconds draw the same"] = pic("celebrate", {}, 2.5) === pic("celebrate", {}, 2.5);
    return out;
  }, [FACTS]);
  for (const [name, ok] of Object.entries(same)) expect(ok, name).toBe(true);
  expect(await page.evaluate(() => errors)).toEqual([]);
});

test("a logo is drawn once it has loaded, its letters until then", async ({ page }) => {
  const got = await page.evaluate(async ([facts]) => {
    const c = document.createElement("canvas");
    c.width = c.height = 500;
    const g = c.getContext("2d");
    g.fillStyle = "#ff00ff";
    g.fillRect(100, 100, 300, 300);
    const img = new Image();
    const before = draw(128, 64, "final", { ...facts, us: { ...facts.us, img } });
    img.src = c.toDataURL();
    await img.decode();
    const after = draw(128, 64, "final", { ...facts, us: { ...facts.us, img } });
    const pink = (p) => p.all.split(String.fromCharCode(287, 32, 287)).length - 1;
    return [pink(before), before.lit, pink(after)];
  }, [FACTS]);
  expect(got[0]).toBe(0);
  expect(got[1]).toBeGreaterThan(300);
  expect(got[2]).toBeGreaterThan(200);
});
