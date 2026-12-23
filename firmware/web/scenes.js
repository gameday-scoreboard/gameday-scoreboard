// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Small pictures of what the panel shows, at its own pixel size, for the device
// page: panelScene(context, w, h, scene, facts, seconds). The same facts and
// seconds always draw the same picture; nothing here reads the network, the
// page or the clock. The layouts follow firmware/pages/gameday-live.yaml and
// games_board.h. Bundled ahead of app.js by scripts/build_web.py.
const panelScene = (() => {
  // The panel's Spleen fonts (pixel_font.h; Spleen is Copyright (c) 2018-2024,
  // Frederic Cambus, BSD 2-Clause). A character is a row of a glyph: its place
  // in KEY is that of the row's byte in ROWS, left pixel on top. Space to z,
  // then MORE.
  const KEY = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+/", MORE = "°·|";
  const ROWS = "0006080c0e1016181c1e20283036383c3e404850586066686c6e7074787a7c7e8088909498a0a8b0b8c0c2c6c8ccced0d6d8dadee0e6eceef0f6f8fcfeff".match(/../g).map((x) => parseInt(x, 16));
  // height: width, rows, height of capitals (they start on row 1), space, colon, glyphs
  const FONTS = {
    8: [5, 8, 6, 3, 4, "00000000AAAAA0A0JJJ000000JwJJwJ0AQbLCCqA5YbAHJYWAJJLcYN0AAA000005AHHHHA5HA5555AH00YLuLY000AAwAA000000AAH0000u000000000A055AAHHWW0LYdlYL00ALAAAQ00LY5LWu00LYA5YL00WbbuAA00uWq55q00LWqYYL00uY5AHH00LYLYYL00LYYQ5L0000A00A0000A0AAH05AHHA50000u0u000HA55AH0LY5AH0H00LYddWQ00LYYuYY00qYqYYq00QWWWWQ00qYYYYq00QWqWWQ00QWWqWW00QWdYYQ00YYuYYY00QAAAAQ00QAAAAf00YYqYYY00WWWWWQ00YuuYYY00YllddY00LYYYYL00qYYqWW00LYYYYLC0qYYqYY00QWL55q00wAAAAA00YYYYYQ00YYYYLL00YYYuuY00YYLLYY00YYYQ5q00u5AHWu0QHHHHHHQWWHHAA55Q555555Q0AJX00000000000uHA00000000L5QYQ0WWqYYYq000QWWWQ055QYYYQ000QYuWQ0CHHqHHH000QYYL5qWWqYYYY00A0LAAC00A0AAAAfWWYbfbY0HHHHHHC000YuuYY000qYYYY000LYYYL000qYYqWW00QYYQ5500QYWWW000QWL5q0HHqHHHC000YYYYQ000YYYLL000YYuuY000YLLYY000YYYQ5q00u5AHu0LYYL0000000LL000AAAAAAAA"],
    12: [6, 12, 8, 4, 5, "0000000000000AAAAAA0A0000JJJ0000000000JwJJJwJ000ASbbQBBBuA0002IJ5ABIH0000CIICLZXR0000AAA000000007AHHHHHHA700L52222225L00000ICxCI0000000AAwAA00000000000AAH0000000w00000000000000A0002255AAHHWW000QXaciXXQ0000ALAAAAAQ0000QX22QWWw0000QX2C22XQ0000WWYYYw550000wWWu222u0000QWWuXXXQ0000wX25AAAA0000QXXQXXXQ0000QXXXS22Q0000000A000A0000000A00AAH00025AHHA520000000w0w000000HA5225AH0000QX25AA0A0000QXXeeeWS0000QXXXwXXX0000uXXuXXXu0000SWWWWWWS0000uXXXXXXu0000SWWuWWWS0000SWWuWWWW0000SWWeXXXS0000XXXwXXXX0000QAAAAAAQ0000QAAAAAAf0000XXYqYXXX0000WWWWWWWS0000XnwcXXXX0000XiiccaaX0000QXXXXXXQ0000uXXXuWWW0000QXXXXXXQ7000uXXXuXXX0000SWWQ222u0000wAAAAAAA0000XXXXXXXS0000XXXXXXQQ0000XXXXcwnX0000XXJAJXXX0000XXXXS22u0000w25AHWWw000SHHHHHHHHS00WWHHAA552200S22222222S000AJX00000000000000000w000HA500000000000Q2SXXS0000WWuXXXXu000000SWWWWS000022SXXXXS000000SXXwWS0000EHHuHHHH000000SXXXXQ2u00WWuXXXXX0000A0LAAAAC000050555555L000WWYbfbYX0000HHHHHHHC000000ucccXX000000uXXXXX000000QXXXXQ000000uXXXXuWWW000SXXXXS222000SXWWWW000000SWQ22u0000HHqHHHHC000000XXXXXS000000XXXXJA000000XXcwnX000000XXQQXX000000XXXXXS22u000w25AHw0000LYYL000000000000CC00000AAAAAAAAAAAA"],
    16: [8, 14, 10, 5, 6, "0000000000000007777777077000MMMM00000000000OOyOOOOyOO0005VlllU6666x50001MO377CDML0000EOOOEQojjT0007777000000000047CCLLLLCC7400Q7331111337Q00000MF7z7FM0000000077V770000000000000077C00000000V000000000000000077000113377CCLLff000UhhkpvrhhU00007ESK77777V0000Uh1137CLhy0000Uh11F111hU0000ffjjjjy3330000yhffx111hU0000UhffxhhhhU0000yh1137CCCC0000UhhhUhhhhU0000UhhhhV11hU0000000770007700000007700077C000137CLLC7310000000V00V0000000LC731137CL0000Uh137CC0CC00000UgoooopfU0000Uhhhyhhhhh0000xhhhxhhhhx0000VffffffffV0000xhhhhhhhhx0000VfffwffffV0000Vfffwfffff0000VfffphhhhV0000hhhhyhhhhh0000V77777777V0000V77777777u0000hhhjwjhhhh0000fffffffffV0000htymhhhhhh0000hhrrmmkkhh0000UhhhhhhhhU0000xhhhxfffff0000UhhhhhhmmU7300xhhhxhhhhh0000VfffU1111x0000z7777777770000hhhhhhhhhV0000hhhhhhhOE50000hhhhhhmyth0000hhhOEOhhhh0000hhhhV1111x0000y1137CLffy000GCCCCCCCCCCG00ffLLCC77331100U3333333333U005EOh00000000000000000000000yC73000000000000000U1VhhhV0000fffxhhhhhx0000000VfffffV0000111VhhhhhV0000000VhhyffV00009CCCUCCCCC0000000VhhhhhU11x0fffxhhhhhh0000770E7777780000770777777777Q0fffjnuunjh0000CCCCCCCCC80000000smmmmhh0000000xhhhhhh0000000UhhhhhU0000000xhhhhhxfff0000VhhhhhV1110000Vhfffff0000000VffU11x0000CCCUCCCCC90000000hhhhhhV0000000hhhhOE50000000hhmmmmP0000000hOEEOhh0000000hhhhhhV11x0000y137CLy0000EOOE0000000000000007700000077777777777777"],
  };
  const WHITE = 0xf4f4f4, SOFT = 0xb4b4b4, GREY = 0x787878, GOLD = 0xffc400, RED = 0xff3b30, BLUE = 0x5ab0ff;
  // The word for a score, its points, what its leaders count (two samples),
  // the floor, and periods and clocks for the other games
  const SPORTS = {
    football: ["TOUCHDOWN!", 6, "YDS", 287, 241, 0x0c6a24, "Q2 8:31 Q4 2:07 Q1 5:12"],
    baseball: ["HOME RUN!", 1, "HITS", 3, 2, 0x0c6a24, "T5  B8  T3 "],
    basketball: ["THREE!", 3, "PTS", 31, 28, 0xb97a38, "Q2 8:31 Q4 2:07 Q1 5:12"],
    hockey: ["GOAL!", 1, "SHOTS", 6, 5, 0xc0d4e4, "P2 8:31 P3 2:07 P1 5:12"],
    soccer: ["GOAL!", 1, "SHOTS", 5, 3, 0x0c6a24, "63'  18'  81' "],
    volleyball: ["SET!", 1, "KILLS", 18, 15, 0xb97a38, "S2  S4  S1 "],
  };
  const { min, max, abs, floor, round, sin, cos, PI, hypot } = Math;
  // The canvas, the tile of it being drawn (at() sets it) and the brightness
  let G, W, H, X, Y, K;

  // ---- Colors, 0xRRGGBB
  const clamp = (v, lo, hi) => max(lo, min(hi, v));
  const each = (fn) => [16, 8, 0].reduce((v, s) => v | clamp(round(fn(s)), 0, 255) << s, 0);
  const mix = (a, b, k) => each((s) => (a >> s & 255) * (1 - k) + (b >> s & 255) * k);
  const dim = (c, k) => mix(0, c, k);
  const luma = (c) => (3 * (c >> 16) + 6 * (c >> 8 & 255) + (c & 255)) / 10;
  // A team's color as bright as LEDs need it, a dark one at most doubled so
  // navy stays navy
  const lift = (c, to = 215) => {
    const top = max(c >> 16, c >> 8 & 255, c & 255);
    return top < 24 ? 0x888888 : dim(c, clamp(to / top, 1, 2));
  };
  // ... and light enough for words on black
  const ink = (c) => mix(lift(c, 235), WHITE, clamp((105 - luma(lift(c, 235))) / 160, 0, 1));
  const over = (c) => luma(c) > 140 ? 0 : WHITE;
  const noise = (n) => { const v = sin(n * 12.9898) * 43758.5453; return v - floor(v); };

  // ---- Drawing
  const box = (x, y, w, h, c) => {
    G.fillStyle = "#" + dim(c, K).toString(16).padStart(6, "0");
    G.fillRect(X + round(x), Y + round(y), max(0, round(w)), max(0, round(h)));
  };
  // The tile's rows y to y + h, a pixel at a time: color(x, y from 0)
  const paint = (y, h, color) => {
    const d = G.createImageData(W, h);
    for (let i = 0; i < W * h; i++) {
      const c = dim(color(i % W, floor(i / W)), K);
      d.data.set([c >> 16, c >> 8 & 255, c & 255, 255], i * 4);
    }
    G.putImageData(d, X, Y + y);
  };
  // draw() with a part of the tile as the whole of it
  const at = (x, y, w, h, draw) => {
    const was = [W, H, X, Y];
    [W, H, X, Y] = [w, h, X + x, Y + y];
    G.save();
    try {
      G.beginPath();
      G.rect(X, Y, W, H);
      G.clip();
      draw();
    } finally {
      G.restore();
      [W, H, X, Y] = was;
    }
  };
  const disc = (x, y, r, c) => {
    for (let j = -r; j <= r; j++) { const k = floor(Math.sqrt(r * r + r - j * j)); box(x - k, y + j, 2 * k + 1, 1, c); }
  };
  const ready = (i) => i && (i.naturalWidth || i.width) > 0 && i.complete !== false;
  const picture = (i, x, y, w, h, k = 1) => {
    const iw = i.naturalWidth || i.width, ih = i.naturalHeight || i.height, z = min(w / iw, h / ih);
    G.globalAlpha = k * K;
    G.imageSmoothingQuality = "high";
    G.drawImage(i, X + round(x + (w - iw * z) / 2), Y + round(y + (h - ih * z) / 2), round(iw * z), round(ih * z));
    G.globalAlpha = 1;
  };

  // ---- Words
  const clean = (s) => String(s == null ? "" : s).normalize("NFD").replace(/[\u0300-\u036f]/g, "").replace(/[\u2018\u2019]/g, "'").replace(/[\u2013\u2014]/g, "-");
  const step = (ch, f) => FONTS[f][ch === " " ? 3 : ch === ":" ? 4 : 0];
  const wide = (s, f, z = 1) => [...s].reduce((n, ch) => n + step(ch, f), -1) * z;
  // The capitals' top is at y. a: -1 starts at x, 1 ends there, 0 is centered on it
  const say = (s, x, y, c, f = 8, a = 0, z = 1) => {
    const rows = FONTS[f][1];
    x = round(x - wide(s, f, z) * (a + 1) / 2);
    for (const ch of s) {
      const n = ch.charCodeAt(0) - 32, i = MORE.includes(ch) ? 91 + MORE.indexOf(ch) : n < 91 ? n : 0, l = ch === ":" ? x - z : x;
      for (let r = 0; r < rows && l < W && l > -9; r++)
        for (let k = 0, v = ROWS[KEY.indexOf(FONTS[f][5][i * rows + r])]; v & 255; k++, v <<= 1) if (v & 128) box(l + k * z, y + (r - 1) * z, z, z, c);
      x += step(ch, f) * z;
    }
  };
  // The biggest font up to f that has room for s
  const fit = (s, w, f) => { while (f > 8 && wide(s, f) > w) f -= 4; return f; };
  // Words over the lines they need, as big as they fit
  const block = (s, y, h, c, f) => {
    let lines, row;
    do {
      lines = [];
      row = FONTS[f][2] + (f > 8 ? 5 : 3);
      for (const w of clean(s).split(" ")) {
        const l = lines.length - 1, next = lines[l] + " " + w;
        if (l >= 0 && wide(next, f) <= W) lines[l] = next; else lines.push(w);
      }
      f -= 4;
    } while (f > 4 && (lines.length * row > h + 2 || lines.length > 4 || lines.some((l) => wide(l, f + 4) > W)));
    lines = lines.slice(0, floor((h + 3) / row));
    lines.forEach((l, i) => say(l, W / 2, y + floor((h - lines.length * row + 4) / 2) + i * row, c, f + 4));
  };
  // Things down the middle of y0 to y1, evenly: [height, draw(y)]. What has no
  // room is left off the end.
  const stack = (y0, y1, ...items) => {
    items = items.filter(Boolean);
    const all = () => items.reduce((n, i) => n + i[0], y0 - y1);
    while (items[1] && all() + items.length - 1 > 0) items.pop();
    const gap = clamp(floor(-all() / (items.length + 1)), 1, 7);
    y0 -= floor((all() + gap * (items.length - 1)) / 2);
    for (const [h, draw] of items) { draw(y0); y0 += h + gap; }
  };
  const line = (s, x, w, c, f) => (s = clean(s)) && [FONTS[f = fit(s, w, f)][2], (y) => say(s, x, y, c, f)];
  // The line at the bottom: 4 characters a second at speed 10, and each step
  // 19% faster than the last (scroll_speed.h)
  const ticker = (s, speed, t) => {
    s = clean(s);
    const pass = wide(s, 8) + 16, x = 2 - floor(t * 20 * 1.186 ** (clamp(+speed || 10, 1, 20) - 10)) % pass;
    say(s, x, H - 7, SOFT, 8, -1);
    say(s, x + pass, H - 7, SOFT, 8, -1);
  };
  // Numerals like a jersey's, w x h each, edged in black: "21", "10:42". Bits
  // of BARS: top, right two, bottom, left two, middle.
  const BARS = [63, 0, 91, 79, 102, 109, 125, 7, 127, 111];
  const stepD = (ch, w) => ch === ":" ? (w >> 2) + 3 : ch === "1" ? w - (w >> 2) + 1 : w + 1;
  const wideD = (s, w) => [...s].reduce((n, ch) => n + stepD(ch, w), -1);
  const digits = (s, x, y, w, h, c) => {
    s = String(s);
    const p = w > 13 ? 4 : w > 8 ? 3 : 2, q = h > 26 ? 4 : h > 14 ? 3 : 2, m = h - q >> 1;
    x = round(x - wideD(s, w) / 2);
    for (const e of [1, 0]) {
      let l = x;
      const bar = (i, j, a, b) => box(l + i - e, y + j - e, a + 2 * e, b + 2 * e, e ? 0 : c);
      for (const ch of s) {
        const b = BARS[ch], i = w - p >> 1;
        if (ch === ":") { bar(1, round(h * 0.25), p, p); bar(1, round(h * 0.62), p, p); }
        else if (ch === "1") { bar(i, 0, p, h); bar(i - 2, 1, 2, q); bar(i - 2, h - q, p + 4, q); }
        else [[1, 0, w - 2, q], [w - p, 1, p, m + 1], [w - p, m + 1, p, h - m - 2], [1, h - q, w - 2, q], [0, m + 1, p, h - m - 2], [0, 1, p, m + 1], [1, m, w - 2, q]]
          .forEach((r, k) => { if (b >> k & 1) bar(...r); });
        l += stepD(ch, w);
      }
    }
  };

  // ---- Teams and games
  const sport = (f) => SPORTS[f.sport] || SPORTS.football;
  // Both teams, the second one lighter when the two would look alike
  const teams = (f) => {
    const [a, b] = [f.us, f.them].map((o) => {
      const m = /^#?([0-9a-f]{6})$/i.exec((o = o || {}).color);
      return { n: clean(o.abbr).slice(0, 4), c: m ? parseInt(m[1], 16) : 0x8a8f98, r: clean(o.rec), s: floor(clamp(+o.score || 0, 0, 999)), img: o.img };
    });
    const x = lift(a.c), y = lift(b.c);
    if ([16, 8, 0].reduce((n, s) => n + abs((x >> s & 255) - (y >> s & 255)), 0) < 90) b.c = mix(y, luma(y) > 150 ? 0 : WHITE, 0.5);
    return [a, b];
  };
  // A logo n x n around (x, y), k bright, on a soft black edge; the letters on
  // the team's color until it is here
  const logo = (s, x, y, n, k = 1) => {
    if (ready(s.img)) {
      G.shadowColor = "#000";
      G.shadowBlur = 3;
      picture(s.img, x - n / 2, y - n / 2, n, n, k);
      G.shadowBlur = 0;
      return;
    }
    const c = dim(lift(s.c), k), w = max(n - 4, wide(s.n, 8) + 4), h = round(n * 0.6), f = fit(s.n, w - 3, 16);
    box(x - w / 2, y - h / 2 - 1, w, h + 2, 0);
    box(x - w / 2, y - h / 2, w, h, c);
    say(s.n, x, round(y - FONTS[f][2] / 2), over(c), f);
  };
  // What it is played on, h rows from y, seen from the stands. Football has the
  // ball, yd yards from the left, and the line to gain, go yards on.
  const field = (y, h, f, [a, b], yd, go, t) => {
    const foot = !SPORTS[f.sport] || f.sport === "football", floors = sport(f)[5];
    const edge = (j) => floor(min(15, h * 0.9) * (h - 1 - j) / h), to = (v, j) => edge(j) + (v + 9) * (W - 1 - 2 * edge(j)) / 118;
    paint(y, h, (x, j) => {
      const e = edge(j), v = (x - e) * 118 / (W - 1 - 2 * e) - 9, mark = foot ? clamp(round(v / 10), 0, 10) * 10 : 50;
      if (x < e || x >= W - e) return 0;
      if (!j || j === h - 1) return 0xd0d0d0;
      const c = foot && (v < 0 || v > 100) ? lift((v < 0 ? a : b).c) : floor(v / 10) % 2 ? floors : dim(floors, 1.25);
      return abs(x - to(mark, j)) < 0.5 ? mix(c, WHITE, mark % 100 ? 0.4 : 0.9) : dim(c, 0.7 + 0.3 * j / h);
    });
    if (!foot) return;
    for (let j = 1; j < h - 1 && yd + go < 100; j++) box(to(yd + go, j), y + j, 1, 1, 0xffe000);
    const x = round(to(yd, h >> 1)), m = y + (h >> 1);
    for (let n = 0; n < 9; n++) box(x - 6 - n - 2 * floor(n / 3), m - n % 3, 1, 1 + n % 3 * 2, floor(t * 4) % 4 === 2 - floor(n / 3) ? WHITE : mix(lift(a.c), WHITE, 0.4));
    [1, 2, 3, 2, 1].forEach((r, j) => box(x - r, m - 2 + j, 2 * r + 1, 1, 0xd8701c));
    box(x - 1, m, 3, 1, WHITE);
  };
  const spot = (f, them) => {
    const m = /\bat ([A-Z]+) (\d+)/.exec(f.line), g = /& ?(\d+)/.exec(f.sit);
    return [m ? clamp(m[1] === them ? 100 - m[2] : +m[2], 1, 99) : f.yd || 76, g ? +g[1] : 10];
  };
  // The two sides' colors behind a game: dark in the middle, or bright there
  const halves = (two, wall, gap = 0) => paint(0, H, (x, y) => {
    const d = x - W / 2 + (y - H / 2) / 3, k = abs(d) * 2 / W;
    return abs(d) < gap ? 0 : dim(lift(two[d < 0 ? 0 : 1].c), (wall ? 0.95 - k * 0.45 : 0.1 + k * 0.7) * ((x + y * 2) % 38 < 8 ? 1.15 : 1));
  });

  // One game: before (pre, next), on (live), just after a score (hit) and over
  // (final). look: one of several, over its colors (0 dark, 1 bright) or none.
  const board = (f, t, kind, look) => {
    const two = teams(f), [a, b] = two, [, pts] = sport(f), foot = pts === 6;
    const small = W < 100, tall = H > 100, strip = W > 150, m = W / 2, hit = kind === "hit", live = hit || kind === "live";
    if (hit) a.s += pts;
    if (look < 2) halves(two, look);
    if (hit && f.celebrate) paint(0, H, (x, y) => dim(lift(a.c), max(0, 1 - (x + y / 4) / W * 1.7) * (0.6 + 0.35 * cos(t * 5))));
    let end = H;
    if (f.line && (live || kind === "pre")) {
      if (hit) box(0, H - 9, W, 9, 0);
      ticker(f.line, f.speed, t);
      end -= 10;
    }
    const recs = f.records && !small && (a.r || b.r) ? 1 : 0, low = end;
    const side = (n) => strip ? 2 * n + 10 : 0, big = min(W > 200 ? 56 : 46, end - 9 * recs);
    if (live && f.field && (foot || look != null) && !(small && end < H)) {
      const h = tall ? 22 : H < 50 ? 11 : end < H ? 12 : small ? 14 : 18, [yd, go] = hit ? [104, 0] : spot(f, b.n);
      end -= h;
      at(side(big) / 2, end, W - side(big), h, () => field(0, h, f, two, yd, go, t));
    }
    const win = live && f.win && clamp(round(50 + (a.s - b.s) * (foot ? 8.5 : pts === 3 ? 4 : 20)), 2, 98);
    if (win) {
      const x = side(big) / 2, w = W - 2 * x, cut = round(w * win / 100);
      end -= 3;
      box(x, end, cut, 2, lift(a.c));
      box(x + cut + 1, end, w - cut - 1, 2, lift(b.c));
    }
    if (end < low) end--;
    const n = strip ? big : small ? min(28, end - 26) : tall ? min(60, end - 44 - 10 * recs) : min(recs ? 36 : 40, end - 8 * recs);
    const lx = small || tall ? W / 4 : n / 2 + (strip ? 2 : 0), top = small ? n + 1 : tall ? n + 3 + 10 * recs : 0;
    const ly = small || tall || recs ? n / 2 + (tall ? 1 : 0) : min(end, low) / 2, room = end - top;
    const lost = kind === "final" ? [a.s < b.s, b.s < a.s] : [];
    two.forEach((s, i) => {
      logo(s, i ? W - lx : lx, ly, n, lost[i] ? 0.4 : 1);
      if (recs) say(s.r, i ? W - lx : lx, ly + n / 2 + 2, lost[i] ? GREY : SOFT, tall || strip && room > 50 ? 12 : 8);
    });
    const dh = small ? min(15, room - 10) : room > 52 && !tall ? 24 : room > 44 ? 20 : 15, dw = small ? 8 : tall ? 13 : strip ? round(dh * 0.6) : 9;
    const inner = small || tall ? W : W - 2 * n, apart = small || tall ? W / 4 : dw + (strip ? 8 : 5), font = small ? 12 : 16;
    const score = [dh, (y) => two.forEach((s, i) => digits(s.s, m + (i ? apart : -apart), y, s.s > 99 ? dw - 2 : dw, dh, lost[i] ? GREY : hit && !i ? GOLD : WHITE))];
    const odds = win && line((win < 50 ? b : a).n + " " + max(win, 100 - win) + "% to win", m, inner + 9, ink((win < 50 ? b : a).c), 8), sit = !hit && f.sit;
    const turn = sit && room < 48 && floor(t / 4) % 2 === 0;  // no room for both
    if (live) stack(top, end, score, line([f.period, f.clock].filter(Boolean).join(" "), m, inner, WHITE, room > 52 ? font : room < 27 ? 8 : 12),
      !(odds && !turn && room < 48) && line(sit, m, inner, GOLD, room > 48 ? 12 : 8), !turn && odds);
    else if (kind === "final") stack(top, end, score, line("FINAL", m, inner, GOLD, font));
    else stack(top, end, kind === "next" && line("NEXT", m, inner, GOLD, 8), line(f.day, m, inner, SOFT, 12), line(f.time || "VS", m, inner, WHITE, font),
      f.tv && line((small ? "" : "on ") + f.tv, m, inner, SOFT, small ? 8 : 12));
  };

  // ---- Several games (games_board.h)
  // One in a tile under 40 rows
  const strip = (f, look, t) => {
    const two = teams(f), slim = W < 100, ground = look > 1 && H > 29 ? 11 : 0, top = H - ground, m = W / 2, sit = clean(f.sit).replace(/(\d)\w* & /, "$1&");
    if (look < 2) halves(two, 1, slim ? 12 : 18);
    if (ground) field(top, ground, f, two, ...spot(f, two[1].n), t);
    const dh = min(20, top - (slim ? 9 : 5)), y = slim ? 8 : top - dh >> 1;
    two.forEach((s, i) => {
      const x = (d) => i ? W - d : d;
      if (slim) say(s.n, x(1), 1, look < 2 ? over(dim(lift(s.c), 0.7)) : ink(s.c), 8, i ? 1 : -1); else logo(s, x(13), top / 2, min(28, top + 3));
      digits(s.s, x(slim ? 12 : 38), y, slim ? 7 : 9, dh, WHITE);
    });
    if (slim) { say(clean(f.period), m, 1, SOFT); say(clean(f.clock), m, y + dh / 2 - 3, WHITE); }
    else stack(0, top, line(f.period, m, 32, SOFT, 8), line(f.clock, m, 32, WHITE, 8), top > 24 && line(sit, m, 32, GOLD, 8));
  };
  // One in a row too small for logos: letters on their colors, one over the
  // other or at the two ends
  const row = (f) => teams(f).forEach((s, i) => {
    const deep = H > 18, c = lift(s.c, 200), x = !deep && i ? W - 16 : 0, y = deep ? i * 10 : 0, h = deep ? 9 : 14;
    box(x, y, 16, h, c);
    say(s.n.slice(0, 3), x + 8, y + (h >> 1) - 3, over(c));
    say(String(s.s), deep ? 31 : i ? W - 18 : 18, y + (deep ? 1 : 3), WHITE, deep ? 8 : 12, deep || i ? 1 : -1);
    if (deep && i) say(clean(f.period), 41, 6, SOFT);
  });
  const multi = (f, t) => {
    const look = clamp(floor(+f.look || 0), 0, 2), clocks = sport(f)[6].split(" ");
    const games = [f, ...(Array.isArray(f.others) ? f.others : []).slice(0, f.games > 2 ? 3 : 1).map((o, i) => ({
      sport: f.sport, us: { abbr: o.a, color: o.ac, score: o.as, img: o.ai }, them: { abbr: o.b, color: o.bc, score: o.bs, img: o.bi },
      period: clocks[i * 2], clock: clocks[i * 2 + 1], yd: [38, 88, 22][i],
    }))];
    const four = games.length > 2, cols = W > 150 || four && W > 100 && H < 100 ? 2 : 1, rows = four ? 4 / cols : 2 / cols;
    games.forEach((q, i) => {
      let [x, y, w, h] = [i % cols * W / cols, floor(i / cols) * H / rows, W / cols, H / rows];
      // The hot seat: one big, the others in rows beside it or under it
      if (!look && W > 100 && (four || W + H === 192)) {
        const under = H > 100 || !four, big = under ? four ? 64 : 42 : W > 200 ? 128 : W > 150 ? 100 : 80;
        [x, y, w, h] = !i ? [0, 0, under ? W : big, under ? big : H] : under ? [0, big + 1 + (i - 1) * 21, W, 21] : [big, i * 21 - 20, W - big, 21];
      }
      at(x, y, x + w < W ? w - 1 : w, y + h < H ? h - 1 : h, () => {
        if (H < 28 && W < 100) row(q);
        else if (H < 40) strip(q, look, t);
        else board({ ...q, line: "", records: false, win: false, field: look !== 1 }, t, "live", look);
      });
    });
  };

  // ---- A score
  const celebrate = (f, t) => {
    if (f.celebrate < 2) return board(f, t, "hit");
    const [a] = teams(f), c = lift(a.c), hues = [ink(a.c), WHITE, GOLD], word = clean(f.word || sport(f)[0]);
    const z = W > 180 ? 2 : 1, font = fit(word, W / z - 4, 16), h = FONTS[font][2] * z + 8, y = H - h - (H > 100 ? 16 : 4);
    // Fireworks at both sides, a new place each time
    for (let i = 0; i < 4; i++) {
      const p = t / 1.8 + 0.55 + i * 0.27, k = p % 1, n = floor(p) * 4 + i, r = y * 0.42 * Math.sqrt(k);
      for (let j = 0; j < 28; j++)
        box(W * (0.06 + 0.22 * noise(n) + i % 2 * 0.66) + cos(j * PI / 7) * r * (j < 14 ? 1 : 0.6), y * (0.2 + 0.6 * noise(n + 9)) + sin(j * PI / 7) * r * (j < 14 ? 1 : 0.6) + k * k * 5, 1, 1, dim(hues[i % 3], 1.2 - k));
    }
    for (let i = 0; i < W * H / 110; i++) {
      const flip = floor(t * 5 + i) % 2;
      box(noise(i + 99) * W + 3 * sin(t * 2 + i), (noise(i) * H + t * (14 + 14 * noise(i + 50))) % (H + 4) - 3, 1 + flip, 2 - flip, hues[i % 3]);
    }
    logo(a, W / 2, (y - 1) / 2, min(y - 2, W * 0.6));
    box(0, y, W, h, WHITE);
    box(0, y + 1, W, h - 2, mix(c, WHITE, max(0, 0.3 * sin(t * 6))));
    say(word, W / 2, y + 4, over(c), font, 0, z);
  };

  // ---- Between games
  const head = (s, c) => { box(0, 0, W, 11, c); say(clean(s), W / 2, 2, over(c), fit(clean(s), W - 2, 12)); };
  const clock = (f) => {
    const [time, ap] = clean(f.clock12 || "12:00").split(" "), slim = W < 100, wide1 = W > 150;
    const w = W > 200 ? 28 : wide1 ? 21 : slim ? 10 : 17, h = wide1 ? 38 : slim ? 20 : 30, font = slim ? 12 : 16, all = wideD(time, w), x = (W - all - (ap ? wide(ap, font) + 3 : 0)) / 2;
    stack(0, H, [h, (y) => { digits(time, x + all / 2, y, w, h, ink(teams(f)[0].c)); say(ap || "", x + all + 3, y + h - FONTS[font][2], SOFT, font, -1); }],
      line(f.date, W / 2, W - 2, SOFT, slim ? 8 : H > 100 || wide1 ? 16 : 12));
  };
  const countdown = (f) => {
    const two = teams(f), left = clean(f.left || f.time || "Today");
    let z = 4;
    while (z > 1 && (wide(left, 16, z) > W - 4 || z * 20 > H)) z--;
    stack(0, H, H > 100 && [48, (y) => two.forEach((s, i) => logo(s, W * (i ? 0.73 : 0.27), y + 24, 48))],
      [10 * z, (y) => say(left, W / 2, y, ink(two[0].c), 16, 0, z)], line(two[0].n && two[0].n + " vs " + two[1].n, W / 2, W, WHITE, 16));
  };
  const cloud = (x, y, c) => { disc(x - 9, y + 2, 5, c); disc(x, y - 2, 8, c); disc(x + 9, y + 1, 6, c); box(x - 12, y + 3, 26, 5, c); };
  const sky = (cond, x, y, t) => {
    const storm = /storm|thunder/i.test(cond), wet = storm || /rain|shower|drizzle/i.test(cond), snow = /snow|flurr|sleet|ice/i.test(cond), part = /part|mostly|few/i.test(cond), grey = wet || snow || /cloud|overcast|fog|haz|mist/i.test(cond);
    if (!grey || part) {
      const i = part ? x + 7 : x, j = part ? y - 7 : y;
      for (let k = 0; k < 24; k++) box(i + cos(k * PI / 4) * (12 + (k >> 3)), j + sin(k * PI / 4) * (12 + (k >> 3)), 1, 1, GOLD);
      disc(i, j, 8, GOLD);
    }
    if (grey) cloud(x, wet || snow ? y - 6 : y + 3, wet ? 0x8f9db3 : 0xd4dbe6);
    for (let i = 0; i < 8 && (wet || snow); i++) {
      const p = (noise(i + 3) * 14 + t * (snow ? 5 : 16)) % 14;
      box(x - 11 + i * 3 - (snow ? 0 : p / 5), y + 4 + p, snow ? 2 : 1, snow ? 2 : 3, snow ? WHITE : BLUE);
    }
    if (storm) [4, 3, 2, 5, 3, 2, 1].forEach((w, j) => box(x - j % 3, y + 3 + j * 2, w, 2, GOLD));
  };
  const weather = (f, small, t) => {
    const n = f.temp == null ? "" : String(round(+f.temp) || 0), m = small ? 32 : 88, w = small ? 9 : 14, h = small ? 18 : 24, x = small ? 45 : m;
    sky(clean(f.cond), small ? 16 : 27, small ? 18 : 31, t);
    const temp = n && [h, (y) => {
      const s = n.replace("-", ""), r = x + wideD(s, w) / 2;
      digits(s, x, y, w, h, WHITE);
      if (n < 0) box(2 * x - r - 7, y + h / 2 - 1, 5, 2, WHITE);
      say("°", r + 2, y + 1, WHITE, 12, -1);
    }];
    const hilo = f.hi != null && [8, (y) => { say("H" + f.hi, m - 4, y, 0xffa040, 12, 1); say("L" + f.lo, m + 4, y, BLUE, 12, -1); }];
    if (small) { stack(2, 34, temp); stack(38, H, line(f.cond, m, W, WHITE, 12), hilo); }
    else stack(0, H, temp, line(f.cond, m, 74, SOFT, 12), hilo);
  };
  // An owner's picture, or a landscape in its place
  const photo = (i) => {
    if (ready(i)) picture(i, 0, 0, W, H);
    else paint(0, H, (x, y) => {
      const hill = (k, s) => y > H * (k + 0.13 * sin(x / W * s) + 0.05 * sin(x / W * s * 2.7 + 1));
      return hill(0.8, 8) ? 0x1c7a3c : hill(0.62, 13) ? 0x2a5a78 : hypot(x - W * 0.7, y - H * 0.3) < H * 0.13 ? 0xffe27a : mix(0x2b5fc0, 0xff9a5a, y / H);
    });
  };
  // Drawn on the middle 128x64 of a bigger screen, as the panel does
  const CARDS = {
    weather,
    gameleaders: (f) => teams(f).forEach((s, i) => at(i * W / 2, 0, W / 2 - 1, H, () => {
      const st = sport(f), c = lift(s.c, 190), h = W > 40 ? 32 : 26;
      box(0, 0, W, h, c);
      logo(s, W / 2, h / 2, h);
      stack(h, H, [16, (y) => digits(st[3 + i], W / 2, y, W > 40 ? 13 : 8, 16, WHITE)], line(st[2], W / 2, W, GOLD, 8));
    })),
    top25: (f, small) => {
      head(small ? "TOP 25" : "AP TOP 25", GOLD);
      ["OSU", "IND", "UGA", "ORE", "TTU", "MISS", "OU", "TAMU"].slice(0, small ? 4 : 8).forEach((n, i) => {
        const x = i > 3 ? 82 : 18, y = 15 + i % 4 * 13;
        say(String(i + 1), x, y, GOLD, 12, 1);
        say(n, x + 7, y, WHITE, 12, -1);
      });
    },
    news: (f) => { const [a] = teams(f); head(a.n + " NEWS", lift(a.c, 190)); block(f.head, 12, H - 12, WHITE, 12); },
    golf: (f, small, t) => {
      head(small ? "GOLF" : "LEADERBOARD", 0x1f8a3a);
      ["RILEY -12", "LOPEZ -10", "CLARK  -9"].forEach((s, i) => {
        if (!small) say(String(i + 1), 12, 14 + i * 12, GOLD, 12);
        say(s.slice(0, 5), small ? 3 : 24, 14 + i * 12, WHITE, 12, -1);
        say(s.slice(6), W - (small ? 3 : 32), 14 + i * 12, RED, 12, 1);
      });
      paint(51, 13, (x, y) => hypot((x - W * 0.6) / W, (y - 9) / 22) < 0.42 ? 0x35b04a : 0x0d5a22);
      const x = round(W * 0.85);
      box(x, 40, 1, 19, WHITE);
      box(x + 1, 40, 7, 5, RED);
      box(x - 1, 59, 3, 1, 0);
      box(W * 0.35 + (x - W * 0.35) * min(1, t % 4 / 2.5), 58, 2, 2, WHITE);
    },
    // Looks like the store's code but holds nothing, so it can't be scanned
    gamedaycard: (f, small) => {
      const x = small ? 7 : 6, y = small ? 1 : 6;
      box(x, y, 50, 50, WHITE);
      for (let i = 0; i < 441; i++) {
        const u = i % 21, v = floor(i / 21), eye = (u < 8 || u > 12) && (v < 8 || v > 12) && (u < 13 || v < 13), d = max(abs((u > 12 ? 20 - u : u) - 3), abs((v > 12 ? 20 - v : v) - 3));
        if (eye ? d === 3 || d < 2 : noise(i) > 0.5) box(x + 4 + u * 2, y + 4 + v * 2, 2, 2, 0);
      }
      if (small) say("GAME DAY", 32, 55, GOLD);
      else stack(4, 58, line("GAME", 92, 70, GOLD, 16), line("DAY", 92, 70, GOLD, 16), line("SCOREBOARD", 92, 70, WHITE, 12));
    },
    message: (f) => block(f.msg || "Your message", 0, H, WHITE, 16),
    custom: (f, small) => {
      const n = floor(+f.days || 0), c = ink(teams(f)[0].c);
      stack(0, H, n > 0 ? [24, (y) => digits(n, W / 2, y, 15, 24, c)] : line("TODAY", W / 2, W, c, 16), n > 0 && line(n > 1 ? "days to" : "day to", W / 2, W, SOFT, 12), line(f.name, W / 2, W, WHITE, 16));
    },
  };
  const SCENES = {
    multi, celebrate, countdown, clock,
    // A phone shows far less of the difference than the number says
    night: (f) => { K = clamp(0.25 + 0.75 * (f.level == null ? 60 : +f.level || 0) / 255, 0.25, 1); clock(f); },
    // The outline of a moon, so it reads as off on purpose
    dark: () => paint(0, H, (x, y) => {
      const moon = (i, j) => hypot(i - W / 2, j - H / 2) < 10 && hypot(i - W / 2 - 5, j - H / 2 + 3) > 8;
      return moon(x, y) && !(moon(x - 1, y) && moon(x + 1, y) && moon(x, y - 1) && moon(x, y + 1)) ? 0x2c2c32 : 0;
    }),
    picture: (f) => photo(f.pic),
    shot: (f, t) => ready(f.shot) ? photo(f.shot) : board(f, t, "live"),
    effects: (f, t) => paint(0, H, (x, y) => {
      const v = sin(x / 15 + t * 0.9) + sin(y / 10 - t * 0.7) + sin((x + y) / 19 + t / 2) + sin(hypot(x - W / 2 - 20 * sin(t / 3), y - H / 2) / 9 - t);
      return each((s) => 128 + 127 * cos(v * 1.6 + s / 3.8 + t / 5));
    }),
  };

  return (g, w, h, id, f, t) => {
    [G, W, H, X, Y, K] = [g, w, h, 0, 0, 1];
    f = f || {};
    t = +t || 0;
    g.save();
    try {
      box(0, 0, w, h, 0);
      if (/^(pre|live|final|next)$/.test(id)) board(f, t, id);
      else if (Object.hasOwn(SCENES, id)) SCENES[id](f, t);
      else at(max(0, w - 128) / 2, max(0, h - 64) / 2, min(w, 128), min(h, 64), () => Object.hasOwn(CARDS, id) ? CARDS[id](f, w < 100, t) : block(id, 0, H, SOFT, 16));
    } catch (e) {
      // A fact nobody expected must not take the page down with it
    }
    g.restore();
  };
})();
