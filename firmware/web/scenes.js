// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Small pictures of what the panel shows, drawn at its own pixel size for the
// device page: a game before, during and after, the cards between games, night.
// The same facts and t always draw the same picture, and nothing here reads
// the network, the page or the clock. The layouts follow
// firmware/pages/gameday-live.yaml, games_board.h, games_wall.h and
// games_field.h. Bundled ahead of app.js by scripts/build_web.py.
const panelScene = (() => {
  // The panel's Spleen fonts (components/gameday/pixel_font.h; Spleen is
  // Copyright (c) 2018-2024, Frederic Cambus, BSD 2-Clause): every row of a
  // glyph is one character of KEY, its place in ROWS, a byte with the left
  // pixel on top. Glyphs: space to z, then the ones in MORE.
  const KEY = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz+/";
  const ROWS = "0006080c0e1016181c1e20283036383c3e404850586066686c6e7074787a7c7e8088909498a0a8b0b8c0c2c6c8ccced0d6d8dadee0e6eceef0f6f8fcfeff".match(/../g).map((x) => parseInt(x, 16));
  const MORE = "°·|";
  // size: glyph width, rows, the row capitals start on, their height, space, colon
  const FONTS = {
    8: [5, 8, 1, 6, 3, 4, "00000000AAAAA0A0JJJ000000JwJJwJ0AQbLCCqA5YbAHJYWAJJLcYN0AAA000005AHHHHA5HA5555AH00YLuLY000AAwAA000000AAH0000u000000000A055AAHHWW0LYdlYL00ALAAAQ00LY5LWu00LYA5YL00WbbuAA00uWq55q00LWqYYL00uY5AHH00LYLYYL00LYYQ5L0000A00A0000A0AAH05AHHA50000u0u000HA55AH0LY5AH0H00LYddWQ00LYYuYY00qYqYYq00QWWWWQ00qYYYYq00QWqWWQ00QWWqWW00QWdYYQ00YYuYYY00QAAAAQ00QAAAAf00YYqYYY00WWWWWQ00YuuYYY00YllddY00LYYYYL00qYYqWW00LYYYYLC0qYYqYY00QWL55q00wAAAAA00YYYYYQ00YYYYLL00YYYuuY00YYLLYY00YYYQ5q00u5AHWu0QHHHHHHQWWHHAA55Q555555Q0AJX00000000000uHA00000000L5QYQ0WWqYYYq000QWWWQ055QYYYQ000QYuWQ0CHHqHHH000QYYL5qWWqYYYY00A0LAAC00A0AAAAfWWYbfbY0HHHHHHC000YuuYY000qYYYY000LYYYL000qYYqWW00QYYQ5500QYWWW000QWL5q0HHqHHHC000YYYYQ000YYYLL000YYuuY000YLLYY000YYYQ5q00u5AHu0LYYL0000000LL000AAAAAAAA"],
    12: [6, 12, 1, 8, 4, 5, "0000000000000AAAAAA0A0000JJJ0000000000JwJJJwJ000ASbbQBBBuA0002IJ5ABIH0000CIICLZXR0000AAA000000007AHHHHHHA700L52222225L00000ICxCI0000000AAwAA00000000000AAH0000000w00000000000000A0002255AAHHWW000QXaciXXQ0000ALAAAAAQ0000QX22QWWw0000QX2C22XQ0000WWYYYw550000wWWu222u0000QWWuXXXQ0000wX25AAAA0000QXXQXXXQ0000QXXXS22Q0000000A000A0000000A00AAH00025AHHA520000000w0w000000HA5225AH0000QX25AA0A0000QXXeeeWS0000QXXXwXXX0000uXXuXXXu0000SWWWWWWS0000uXXXXXXu0000SWWuWWWS0000SWWuWWWW0000SWWeXXXS0000XXXwXXXX0000QAAAAAAQ0000QAAAAAAf0000XXYqYXXX0000WWWWWWWS0000XnwcXXXX0000XiiccaaX0000QXXXXXXQ0000uXXXuWWW0000QXXXXXXQ7000uXXXuXXX0000SWWQ222u0000wAAAAAAA0000XXXXXXXS0000XXXXXXQQ0000XXXXcwnX0000XXJAJXXX0000XXXXS22u0000w25AHWWw000SHHHHHHHHS00WWHHAA552200S22222222S000AJX00000000000000000w000HA500000000000Q2SXXS0000WWuXXXXu000000SWWWWS000022SXXXXS000000SXXwWS0000EHHuHHHH000000SXXXXQ2u00WWuXXXXX0000A0LAAAAC000050555555L000WWYbfbYX0000HHHHHHHC000000ucccXX000000uXXXXX000000QXXXXQ000000uXXXXuWWW000SXXXXS222000SXWWWW000000SWQ22u0000HHqHHHHC000000XXXXXS000000XXXXJA000000XXcwnX000000XXQQXX000000XXXXXS22u000w25AHw0000LYYL000000000000CC00000AAAAAAAAAAAA"],
    16: [8, 14, 1, 10, 5, 6, "0000000000000007777777077000MMMM00000000000OOyOOOOyOO0005VlllU6666x50001MO377CDML0000EOOOEQojjT0007777000000000047CCLLLLCC7400Q7331111337Q00000MF7z7FM0000000077V770000000000000077C00000000V000000000000000077000113377CCLLff000UhhkpvrhhU00007ESK77777V0000Uh1137CLhy0000Uh11F111hU0000ffjjjjy3330000yhffx111hU0000UhffxhhhhU0000yh1137CCCC0000UhhhUhhhhU0000UhhhhV11hU0000000770007700000007700077C000137CLLC7310000000V00V0000000LC731137CL0000Uh137CC0CC00000UgoooopfU0000Uhhhyhhhhh0000xhhhxhhhhx0000VffffffffV0000xhhhhhhhhx0000VfffwffffV0000Vfffwfffff0000VfffphhhhV0000hhhhyhhhhh0000V77777777V0000V77777777u0000hhhjwjhhhh0000fffffffffV0000htymhhhhhh0000hhrrmmkkhh0000UhhhhhhhhU0000xhhhxfffff0000UhhhhhhmmU7300xhhhxhhhhh0000VfffU1111x0000z7777777770000hhhhhhhhhV0000hhhhhhhOE50000hhhhhhmyth0000hhhOEOhhhh0000hhhhV1111x0000y1137CLffy000GCCCCCCCCCCG00ffLLCC77331100U3333333333U005EOh00000000000000000000000yC73000000000000000U1VhhhV0000fffxhhhhhx0000000VfffffV0000111VhhhhhV0000000VhhyffV00009CCCUCCCCC0000000VhhhhhU11x0fffxhhhhhh0000770E7777780000770777777777Q0fffjnuunjh0000CCCCCCCCC80000000smmmmhh0000000xhhhhhh0000000UhhhhhU0000000xhhhhhxfff0000VhhhhhV1110000Vhfffff0000000VffU11x0000CCCUCCCCC90000000hhhhhhV0000000hhhhOE50000000hhmmmmP0000000hOEEOhh0000000hhhhhhV11x0000y137CLy0000EOOE0000000000000007700000077777777777777"],
  };
  const WHITE = 0xf4f4f4, SOFT = 0xb4b4b4, GREY = 0x808080, GOLD = 0xffc400, RED = 0xff3b30, BLUE = 0x5ab0ff;
  const { min, max, abs, floor, round, sin, cos, PI, hypot } = Math;

  // The canvas, the part of it being drawn (at() sets it) and the brightness
  let G, W, H, X, Y, K;

  // ---- Colors, as 0xRRGGBB
  const clamp = (v, lo, hi) => max(lo, min(hi, v));
  const mix = (a, b, k) => {
    k = clamp(k, 0, 1);
    const one = (s) => round((a >> s & 255) * (1 - k) + (b >> s & 255) * k) << s;
    return one(16) | one(8) | one(0);
  };
  const dim = (c, k) => mix(0, c, k);
  const rgb = (s) => {
    const m = /^#?([0-9a-f]{6})$/i.exec(s);
    return m ? parseInt(m[1], 16) : 0x8a8f98;
  };
  const peak = (c) => max(c >> 16, c >> 8 & 255, c & 255);
  const luma = (c) => 0.3 * (c >> 16) + 0.59 * (c >> 8 & 255) + 0.11 * (c & 255);
  // A team's color as bright as LEDs show it: near black is grey, a dark one
  // at most doubled so navy stays navy.
  const lift = (c, to = 215) => {
    if (peak(c) < 24) c = GREY;
    const k = min(2, max(1, to / peak(c)));
    return [16, 8, 0].reduce((v, s) => v | min(255, (c >> s & 255) * k) << s, 0);
  };
  // ... and light enough for words on black
  const ink = (c) => { c = lift(c, 235); return mix(c, WHITE, (105 - luma(c)) / 160); };

  // ---- Drawing
  const box = (x, y, w, h, c) => {
    if (w <= 0 || h <= 0) return;
    G.fillStyle = "#" + dim(c, K).toString(16).padStart(6, "0");
    G.fillRect(X + round(x), Y + round(y), round(w), round(h));
  };
  // Every pixel of a part of the tile, color(x, y)
  const paint = (x, y, w, h, color) => {
    const d = G.createImageData(w, h);
    for (let i = 0, p = 0; i < w * h; i++) {
      const c = dim(color(x + i % w, y + floor(i / w)), K);
      d.data[p++] = c >> 16; d.data[p++] = c >> 8 & 255; d.data[p++] = c & 255; d.data[p++] = 255;
    }
    G.putImageData(d, X + x, Y + y);
  };
  // draw() inside a part of the tile, which becomes the whole of it
  const at = (x, y, w, h, draw) => {
    const was = [X, Y, W, H];
    X += x; Y += y; W = w; H = h;
    G.save();
    try {
      G.beginPath(); G.rect(X, Y, W, H); G.clip();
      draw();
    } finally {
      G.restore();
      [X, Y, W, H] = was;
    }
  };
  const disc = (x, y, r, c) => {
    for (let j = -r; j <= r; j++) { const k = floor(Math.sqrt(r * r + r * 0.8 - j * j)); box(x - k, y + j, 2 * k + 1, 1, c); }
  };
  const noise = (n) => { const v = sin(n * 12.9898) * 43758.5453; return v - floor(v); };

  // ---- Words
  const clean = (s) => String(s == null ? "" : s).normalize("NFD").replace(/[\u0300-\u036f]/g, "")
    .replace(/[\u2018\u2019]/g, "'").replace(/[\u201c\u201d]/g, '"').replace(/[\u2013\u2014]/g, "-").replace(/\s/g, " ");
  const step = (ch, f, bold) => ch === " " ? FONTS[f][4] : ch === ":" ? FONTS[f][5] : FONTS[f][0] + (bold && f < 16 ? 1 : 0);
  const wide = (s, f, z = 1, bold) => { let w = -1; for (const ch of s) w += step(ch, f, bold); return w * z; };
  // Words with their capitals' top at y. o: a -1 starts at x, 1 ends there,
  // else centered on it; b bold; e a black edge; z times as big
  const say = (s, x, y, c, f = 8, o = {}) => {
    const [, rows, top, , , , data] = FONTS[f], z = o.z || 1;
    x = round(o.a < 0 ? x : x - wide(s, f, z, o.b) / (o.a > 0 ? 1 : 2));
    y -= top * z;
    for (const [dx, dy, col] of o.e ? [[-1, 0, 0], [1, 0, 0], [0, -1, 0], [0, 1, 0], [1, 1, 0], [-1, -1, 0], [1, -1, 0], [-1, 1, 0], [0, 0, c]] : [[0, 0, c]]) {
      let at = x + dx;
      for (const ch of s) {
        const n = ch.charCodeAt(0) - 32, more = MORE.indexOf(ch), i = more < 0 ? n > 0 && n < 91 ? n : 0 : 91 + more;
        const left = ch === ":" ? at - z : at;
        if (i && left < W && left > -20 * z)
          for (let r = 0; r < rows; r++) {
            let v = ROWS[KEY.indexOf(data[i * rows + r])];
            if (o.b) v |= v >> 1 & ~(v << 1);
            for (let k = 0; v & 255; k++, v = v << 1 & 255) if (v & 128) box(left + k * z, y + r * z + dy, z, z, col);
          }
        at += step(ch, f, o.b) * z;
      }
    }
  };
  // The biggest of the panel's fonts, up to f, that has room for s
  const fit = (s, w, f = 16) => { while (f > 8 && wide(s, f) > w) f -= 4; return f; };
  const wrap = (s, w, f) => {
    const out = [""];
    for (const word of s.split(" ").filter(Boolean)) {
      const line = out[out.length - 1], next = line ? line + " " + word : word;
      if (!line || wide(next, f) <= w) out[out.length - 1] = next; else out.push(word);
    }
    return out;
  };
  // Words over as many lines as they need, as big as they fit
  const block = (s, x, y, w, h, c, f = 16) => {
    let lines;
    while ((lines = wrap(s, w, f)) && f > 8 && (lines.length * (FONTS[f][0] * 2 - 1) > h || lines.length > 4 || lines.some((l) => wide(l, f) > w))) f -= 4;
    const row = FONTS[f][3] + (f > 8 ? 5 : 3);
    lines = lines.slice(0, max(1, floor((h + 3) / row)));
    lines.forEach((l, i) => say(l, x, round(y + (h - lines.length * row + row - FONTS[f][3]) / 2) + i * row, c, f));
  };
  // Lines and pictures down the middle of y0 to y1, evenly: [height, draw(y)].
  // What has no room is left off the end.
  const stack = (items, y0, y1, most = 6) => {
    items = items.filter(Boolean);
    const all = () => items.reduce((n, i) => n + i[0], 0);
    while (items.length > 1 && all() + items.length - 1 > y1 - y0) items.pop();
    const gap = clamp(floor((y1 - y0 - all()) / (items.length + 1)), 1, most);
    let y = y0 + floor((y1 - y0 - all() - gap * (items.length - 1)) / 2);
    for (const [h, draw] of items) { draw(y); y += h + gap; }
  };
  const line = (s, x, w, c, f, o) => { s = clean(s); f = fit(s, w, f); return s && [FONTS[f][3], (y) => say(s, x, y, c, f, o)]; };
  // The line at the bottom, along the width of the tile. A step of the speed
  // is 19% (components/gameday/scroll_speed.h); 10 is 4 characters a second.
  const ticker = (s, y, speed, t) => {
    s = clean(s);
    const pass = wide(s, 8) + 15, x = floor(t * 20 * 1.186 ** (clamp(+speed || 10, 1, 20) - 10)) % pass;
    say(s, 2 - x, y, SOFT, 8, { a: -1 });
    if (pass - x < W) say(s, 2 - x + pass, y, SOFT, 8, { a: -1 });
  };

  // ---- Numerals: jersey digits w x h, strokes tx wide and ty tall
  // (games_canvas.h games_digit_on)
  const BARS = [0x3f, 0, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f];
  const lit = (d, x, y, w, h, tx, ty) => {
    if (d === 1) {
      const sx = (w - tx >> 1) + (w > 6 ? 1 : 0), foot = tx > 2 ? 1 : 0, from = (ty >> 1) + (sx - x >> 1);
      return x >= sx && x < sx + tx || (y >= h - ty ? x >= sx - tx + foot && x < sx + 2 * tx - foot : x < sx && x >= sx - tx && y >= from && y < from + ty);
    }
    const s = BARS[d], m0 = h - ty >> 1, m1 = m0 + ty, cut = tx > 3 ? 3 : tx > 2 ? 2 : 1, r = w - 1 - x, b = h - 1 - y;
    const corner = (cx, cy) => cx >= 0 && cy >= 0 && cx + cy < cut;
    if ((s & 33) === 33 && corner(x, y) || (s & 3) === 3 && corner(r, y) || (s & 24) === 24 && corner(x, b) || (s & 12) === 12 && corner(r, b)) return false;
    if (d === 2 && corner(r, m1 - 1 - y) || d === 5 && corner(r, y - m0) && y < m1) return false;
    if ((d === 8 || d === 3) && w > 7 && (!r || d === 8 && !x) && y > m0 && y < m1 - 1) return false;
    return !!(s & 1 && y < ty || s & 8 && b < ty || s & 64 && y >= m0 && y < m1 && (d !== 3 || x >= w >> 2)
      || y < m1 && (s & 32 && x < tx || s & 2 && r < tx) || y >= m0 && (s & 16 && x < tx || s & 4 && r < tx));
  };
  const strokes = (w, h) => [w > 9 ? w > 13 ? 4 : 3 : 2, h > 16 ? h > 26 ? 4 : 3 : 2];
  const step2 = (ch, w) => ch === ":" ? strokes(w, 0)[0] + 2 : ch === "1" ? w - (w >> 2) + 1 : w + 1;
  const digitsW = (s, w) => [...s].reduce((n, ch) => n + step2(ch, w), -1);
  // "21" or "10:42" centered on x (a -1: from x), its top at y, edged in black
  const digits = (s, x, y, w, h, c, a) => {
    s = String(s);
    if (s.length > 2 && a == null) w -= w > 9 ? 3 : w > 6 ? 2 : 0;
    const [tx, ty] = strokes(w, h);
    x = round(a ? x : x - digitsW(s, w) / 2);
    for (const pass of [1, 0]) {
      let at = x;
      for (const ch of s) {
        if (ch === ":") { if (!pass) for (const k of [0.28, 0.62]) box(at + 1, y + round(h * k), tx, max(2, ty), c); }
        else for (let r = 0; r < h; r++)
          for (let k = 0; k < w; k++) if (lit(+ch, k, r, w, h, tx, ty)) box(at + k - (ch === "1" ? w >> 3 : 0) - pass, y + r - pass, 1 + 2 * pass, 1 + 2 * pass, pass ? 0 : c);
        at += step2(ch, w);
      }
    }
  };

  // ---- Teams
  const side = (o) => {
    o = o || {};
    return { n: clean(o.abbr).toUpperCase().slice(0, 4), c: rgb(o.color), r: clean(o.rec), s: clamp(floor(+o.score || 0), 0, 999), img: o.img };
  };
  // Both teams, the second one lighter when the two would look alike
  const pair = (a, b) => {
    a = side(a); b = side(b);
    const gap = [16, 8, 0].reduce((n, s) => n + abs((lift(a.c) >> s & 255) - (lift(b.c) >> s & 255)), 0);
    if (gap < 90) b.c = mix(b.c, WHITE, luma(lift(b.c)) > 150 ? -1 : 0.5);
    return [a, b];
  };
  const ready = (i) => i && (i.naturalWidth || i.width) > 0 && i.complete !== false;
  const picture = (i, x, y, w, h) => {
    const iw = i.naturalWidth || i.width, ih = i.naturalHeight || i.height, k = min(w / iw, h / ih);
    G.imageSmoothingEnabled = true;
    G.imageSmoothingQuality = "high";
    G.drawImage(i, X + round(x + (w - iw * k) / 2), Y + round(y + (h - ih * k) / 2), round(iw * k), round(ih * k));
  };
  // A logo n x n around (x, y), k bright, edged so it stands off its own
  // color; the team's letters on its color until it is here
  const logo = (s, x, y, n, k = 1, edge) => {
    if (ready(s.img)) {
      G.save();
      G.globalAlpha = k * K;
      if (edge) { G.shadowColor = "#000"; G.shadowBlur = 3; }
      picture(s.img, x - n / 2, y - n / 2, n, n);
      G.restore();
      return;
    }
    const c = dim(lift(s.c), k), w = max(n - 2, wide(s.n, 8) + 4), h = round(n * 0.62), f = fit(s.n, w - 3), l = round(x - w / 2), top = round(y - h / 2);
    if (edge) box(l - 1, top - 1, w + 2, h + 2, 0);
    box(l + 1, top, w - 2, h, c);
    box(l, top + 1, w, h - 2, c);
    say(s.n, x, top + (h - FONTS[f][3] >> 1), luma(c) > 140 ? 0 : dim(WHITE, k), f);
  };

  // ---- The field, seen from the stands (games_ground.h)
  const crowd = (y, h, a, b, t) => paint(0, y, W, h, (x, j) => {
    const r = noise(x * 7.3 + j * 113.7), c = lift((x < W / 2 ? a : b).c);
    return floor(r * 900) === floor(t * 4) % 900 ? WHITE : r < 0.34 ? dim(c, 0.4) : r < 0.45 ? 0x262626 : r < 0.6 ? dim(c, 0.2) : 0x05070c;
  });
  const ball = (x, y) => [1, 2, 3, 2, 1].forEach((r, j) => { box(x - r, y - 2 + j, 2 * r + 1, 1, 0xd8701c); if (j === 2) box(x - 1, y, 3, 1, WHITE); });
  // Rows y to y + h of the tile. yd: the ball, yards from the left goal line;
  // go: yards to the line to gain. Other sports get their own floor.
  const field = (y, h, a, b, sport, yd, go, t) => {
    const inset = min(16, round(h * 0.9)), edge = (j) => floor(inset * (h - 1 - j) / (h - 1));
    const to = (v, j) => edge(j) + (v + 9) * (W - 1 - 2 * edge(j)) / 118;
    const foot = !sport || sport === "football";
    const floors = { basketball: [0xc98a45, 0xb97a38], volleyball: [0xc98a45, 0xb97a38], hockey: [0xd6e6f2, 0xc8dcec] }[sport] || [0x0c6a24, 0x128033];
    paint(0, y, W, h, (x, j) => {
      j -= y;
      const e = edge(j), v = (x - e) * 118 / (W - 1 - 2 * e) - 9, k = 0.7 + 0.3 * j / h;
      if (x < e || x >= W - e) return 0;
      if (!j || j === h - 1) return 0xd0d0d0;
      let c = floors[abs(floor(v / 10)) % 2];
      if (foot && (v < 0 || v > 100)) c = lift((v < 0 ? a : b).c);
      if (abs(x - to(foot ? round(v / 10) * 10 : 50, j)) < 0.5) c = mix(c, WHITE, foot && abs(v - 50) < 49 ? 0.4 : 0.9);
      if (!foot && abs(hypot(v - 50, (j - h / 2) * 42 / h) - 13) < 1.6) c = mix(c, WHITE, 0.8);
      return dim(c, k);
    });
    const my = y + (h >> 1);
    if (!foot) { disc(round(to(yd, h >> 1)), my, 1, sport === "hockey" ? 0 : sport === "basketball" ? 0x8a3a08 : WHITE); return; }
    if (yd + go < 100) for (let j = 1; j < h - 1; j++) box(to(yd + go, j), y + j, 1, 1, 0xffe000);
    const x = round(to(yd, h >> 1));
    for (let n = 1; n < 4; n++) for (let i = 0; i < 3; i++)
      box(x - 3 - n * 5 + i, my - 2 + i, 1, 5 - 2 * i, floor(t * 4 + 2) % 4 === 3 - n ? WHITE : mix(lift(a.c), WHITE, 0.4));
    ball(x, my);
  };
  // Where the ball is, from "at PHI 24" and "3RD & 6"
  const spot = (f, them) => {
    const m = /\bat ([A-Z]{2,4}) (\d+)/.exec(clean(f.line)), g = /& ?(\d+)/.exec(clean(f.sit));
    return [m ? clamp(m[1] === them.n ? 100 - m[2] : +m[2], 1, 99) : 76, g ? +g[1] : 10];
  };

  // ---- One game: before (pre, next), on (live) and after (final)
  const POINTS = { football: 6, basketball: 3 };
  const board = (f, t, kind, flash) => {
    const [a, b] = pair(f.us, f.them), foot = !f.sport || f.sport === "football";
    const small = W < 100, tall = H > 100, strip = W > 150, m = W / 2, live = kind === "live" || flash;
    if (flash) a.s += POINTS[f.sport || "football"] || 1;
    const recs = f.records && !small && (a.r || b.r);
    const n = small ? 28 : tall ? 60 : strip ? W > 200 ? recs ? 52 : 60 : 46 : recs ? 36 : 40;
    const lx = small ? 16 : tall ? 32 : n / 2 + (strip ? 2 : 0), ly = small ? 14 : tall || strip || !recs ? n / 2 + 1 : n / 2;
    let end = H;
    const text = kind !== "next" && kind !== "final" && f.line;
    if (text) {
      ticker(text, H - 7, f.speed, t);
      end -= 10;
    }
    const inner = small || tall ? W : W - 2 * n - (strip ? 12 : 0);
    const win = live && f.win, pct = clamp(round(50 + (a.s - b.s) * (POINTS[f.sport] === 3 ? 4 : foot ? 8.5 : 22)), 2, 98);
    const lead = pct < 50 ? b : a, odds = lead.n + " " + max(pct, 100 - pct) + "% to win";
    if (flash === 1) {
      const k = 0.55 + 0.4 * cos(t * 5);
      paint(0, 0, W, end, (x, y) => dim(lift(a.c), k * max(0, 1 - (x + y / 4) / (W * 0.62))));
    }
    const grass = live && f.field && foot && !(small && text);
    if (grass) {
      const h = small ? 11 : tall ? 24 : text ? 13 : 18, [yd, go] = flash ? [104, 0] : spot(f, b);
      if (strip) at(n + 6, end - h, W - 2 * n - 12, h, () => field(0, h, a, b, f.sport, yd, go, t));
      else field(end - h, h, a, b, f.sport, yd, go, t);
      end -= h + 1;
    }
    // The side likely to win, a bar in the two colors
    if (win) {
      const w = strip ? W - 2 * n - 12 : W, x = (W - w) / 2, cut = round(w * pct / 100);
      end -= 2;
      box(x, end, cut, 2, lift(a.c)); box(x + cut + 1, end, w - cut - 1, 2, lift(b.c));
      end -= 2;
    }
    const over = kind === "final" || f.over, dull = [over && a.s < b.s, over && b.s < a.s];
    [a, b].forEach((s, i) => {
      const x = i ? W - lx : lx;
      logo(s, x, ly, n, dull[i] ? 0.45 : 1, flash === 1);
      if (recs) say(s.r, x, ly + n / 2 + 2, dull[i] ? GREY : SOFT, tall || strip ? 12 : 8);
    });
    const top = small ? 29 : tall ? 62 + (recs ? 10 : 0) : 0, room = end - top;
    const dh = small ? room > 26 ? 15 : 13 : tall ? room > 50 ? 26 : 20 : room > 52 ? 24 : room > 42 ? 19 : 15;
    const dw = small ? 9 : tall ? 14 : strip ? round(dh * 0.6) : min(11, round(dh * 0.6)), apart = small ? 16 : tall ? 32 : strip ? dw + 8 : dw + 3;
    const score = [dh, (y) => [a, b].forEach((s, i) => digits(s.s, m + (i ? apart : -apart), y, dw, dh, dull[i] ? GREY : flash && !i ? GOLD : WHITE))];
    const big = small ? 12 : 16, mid = room > 42 || tall ? 12 : 8;
    const clock = clean([f.period, f.clock].filter(Boolean).join(" "));
    const sit = flash ? "" : f.sit;
    stack(kind === "pre" || kind === "next" ? [
      kind === "next" && line("NEXT", m, inner, GOLD, 8, { b: 1 }),
      line(f.day, m, inner, SOFT, 12),
      line(f.time, m, inner, WHITE, big) || line("VS", m, inner, WHITE, big),
      f.tv && line((small ? "" : "on ") + f.tv, m, inner, SOFT, small ? 8 : mid),
    ] : kind === "final" ? [score, line("FINAL", m, inner, GOLD, big)] : [
      score,
      line(clock, m, inner, WHITE, room > 52 ? big : 12),
      win && (!sit || grass && floor(t / 4) % 2 === 1) ? line(odds, m, inner + 6, ink(lead.c), 8) : line(sit, m, inner, GOLD, mid),
      win && sit && !grass && line(odds, m, inner + 6, ink(lead.c), 8),
    ], top, end);
  };

  // ---- Several games at once (games_board.h, games_wall.h, games_field.h)
  // One game across a tile. look 0 is the hot seat's big one, 1 the color
  // wall's, 2 every field's.
  const tile = (q, look, t) => {
    const { a, b } = q, m = W / 2, bar = W > 99 && H < 40, ground = look !== 1 && H > 29 ? H > 60 ? 22 : H > 40 ? 12 : 11 : 0, top = H - ground;
    if (look < 2) paint(0, 0, W, H, (x, y) => {
      const lean = x - m + (y - H / 2) / 3, d = abs(lean) / m, c = lift((lean < 0 ? a : b).c);
      return dim(c, look ? bar && abs(lean) < 19 ? 0 : (0.95 - d * 0.5) * ((x + y) % 8 ? 1 : 0.88) : (0.12 + 0.75 * d) * ((x + 2 * y) % 38 < 7 ? 1.2 : 1));
    });
    if (ground) {
      if (look === 0) crowd(top - 5, 5, a, b, t);
      field(top, ground, a, b, q.sport, q.yd, 8, t);
    }
    const n = min(top + 6, round(W * (bar ? 0.26 : W > 99 ? 0.4 : 0.36)), 52), lx = n / 2 - (W > 99 ? 3 : 4);
    logo(a, lx, min(top, H) / 2, n, 1, 1);
    logo(b, W - lx, min(top, H) / 2, n, 1, 1);
    if (bar) {
      const dh = min(top - 5, 22), dw = dh > 15 ? 10 : 8, y = top - dh >> 1;
      digits(a.s, 39, y, dw, dh, WHITE);
      digits(b.s, W - 39, y, dw, dh, WHITE);
      stack([line(q.p, m, 34, SOFT, 8), line(q.k, m, 34, WHITE, 8), H > 29 && line(q.sit, m, 34, GOLD, 8)], 0, top, 3);
      return;
    }
    const dh = clamp(top - 12, 12, 24), dw = W > 99 ? 11 : dh > 20 ? 9 : 7, apart = dw + (W > 99 ? 4 : 2), y = max(1, floor((top - dh - 9) / 3));
    digits(a.s, m - apart, y, dw, dh, WHITE);
    digits(b.s, m + apart, y, dw, dh, WHITE);
    const s = clean([q.p, q.k].filter(Boolean).join(" ")), w = wide(s, 8) + 6, at = max(y + dh + 2, top - 9);
    if (look === 1) box(0, H - 8, W, 8, 0); else box(m - w / 2, at - 1, w, 8, 0);
    say(s, m, look === 1 ? H - 7 : at, WHITE);
  };
  // One in a row too small for logos: letters on their colors, the scores
  const row = (q) => {
    const two = H > 18;
    [q.a, q.b].forEach((s, i) => {
      const c = lift(s.c, 200), x = two || !i ? 0 : W - 18, y = two ? i * 10 : 0, h = two ? 9 : H - 1;
      box(x, y, 18, h, c);
      say(s.n.slice(0, 3), x + 9, y + (h - 6 >> 1) + 1, luma(c) > 140 ? 0 : WHITE);
      const f = two ? 8 : 12;
      say(String(s.s), two ? 32 : i ? W - 21 : 20, y + (two ? 2 : 4), WHITE, f, { a: two || i ? 1 : -1, b: two });
    });
    if (two) say(q.p, 42, 6, SOFT);
  };
  const multi = (f, t) => {
    const four = f.games > 2, look = clamp(floor(+f.look || 0), 0, 2);
    const say1 = { baseball: ["TOP 5", "BOT 8", "TOP 3"], soccer: ["63'", "18'", "81'"], hockey: ["P1 8:31", "P3 2:07", "P2 11:40"], volleyball: ["SET 2", "SET 4", "SET 1"] }[f.sport] || ["Q2 8:31", "Q4 2:07", "Q1 5:12"];
    const [a, b] = pair(f.us, f.them), [yd] = spot(f, b);
    const all = [{ a, b, p: clean(f.period), k: clean(f.clock), sit: f.sit, yd }];
    (Array.isArray(f.others) ? f.others : []).slice(0, four ? 3 : 1).forEach((o, i) => {
      o = o || {};
      const [x, y] = pair({ abbr: o.a, color: o.ac, score: o.as, img: o.ai }, { abbr: o.b, color: o.bc, score: o.bs, img: o.bi }), [p, k] = say1[i].split(" ");
      all.push({ a: x, b: y, p, k: k || "", yd: [38, 88, 22][i] });
    });
    // x, y, w, h of every game's place, the first one's first
    const right = W > 200 ? 128 : 80, wall = W > 150 ? four ? [2, 2] : [2, 1] : four && H < 100 && W > 100 ? [2, 2] : [1, four ? 4 : 2];
    const grid = all.map((q, i) => [i % wall[0] * W / wall[0], floor(i / wall[0]) * H / wall[1], W / wall[0], H / wall[1]]);
    const seat = W < 100 || (!four && (W > 150 || H > 100)) ? grid
      : H > 100 ? all.map((q, i) => i ? [0, 43 + i * 21, W, 21] : [0, 0, W, 64])
      : four ? all.map((q, i) => i ? [right, (i - 1) * 21 + (i > 2 ? 1 : 0), W - right, 21] : [0, 0, right - 1, 64])
      : [[0, 0, W, 42], [0, 43, W, 21]];
    all.forEach((q, i) => {
      const [x, y, w, h] = (look ? grid : seat)[i];
      q.sport = f.sport;
      at(x, y, w - (x + w < W ? 1 : 0), h - (y + h < H ? 1 : 0), () => w < 100 && h < 28 ? row(q) : tile(q, look || (h < 40 && W > 64 ? 1 : 0), t));
    });
  };

  // ---- A score
  const CHEERS = { baseball: "HOME RUN!", basketball: "THREE!", hockey: "GOAL!", soccer: "GOAL!", volleyball: "SET!" };
  const celebrate = (f, t) => {
    if (!(f.celebrate == null || f.celebrate > 1)) return board(f, t, "live", f.celebrate > 0 ? 1 : 2);
    const a = side(f.us), c = lift(a.c), hues = [ink(a.c), WHITE, GOLD], tall = H > 100;
    const word = clean(f.word || CHEERS[f.sport] || "TOUCHDOWN!"), z = W > 180 ? 2 : 1, size = z > 1 ? 16 : fit(word, W - 4), bold = wide(word, size, z, 1) < W - 4;
    const h = FONTS[size][3] * z + 8, y = H - h - (tall ? 16 : 4), mid = (y - 1) / 2;
    // Fireworks at both sides, one after the other
    for (let i = 0; i < 4; i++) {
      const p = (t / 1.8 + 0.55 + i * 0.27) % 1, n = floor(t / 1.8 + 0.55 + i * 0.27) * 4 + i;
      const x = W * (i % 2 ? 0.72 + 0.22 * noise(n) : 0.06 + 0.22 * noise(n)), cy = y * (0.2 + 0.6 * noise(n + 9)), r = y * 0.42 * Math.sqrt(p);
      for (let k = 0; k < 14; k++) for (const s of [1, 0.7])
        box(x + cos(k * PI / 7) * r * s, cy + sin(k * PI / 7) * r * s + p * p * 5, 1, 1, dim(hues[i % 3], 1.25 - p));
    }
    for (let i = 0; i < W * H / 110; i++) {
      const fall = floor(noise(i) * (H + 6) + t * (14 + 14 * noise(i + 50))) % (H + 6) - 3, flip = floor(t * 5 + i) % 2;
      box(noise(i + 99) * W + 3 * sin(t * 2 + i), fall, 1 + flip, 2 - flip, hues[i % 3]);
    }
    logo(a, W / 2, mid, min(y - 2, W * 0.62), 1, 1);
    box(0, y, W, h, mix(c, WHITE, max(0, 0.3 * sin(t * 6))));
    box(0, y, W, 1, WHITE); box(0, y + h - 1, W, 1, WHITE);
    say(word, W / 2, y + 4, WHITE, size, { z, b: bold, e: 1 });
  };

  // ---- Between games. The panel keeps these in the middle 128x64 of a
  // bigger screen.
  const card = (draw) => { const w = min(W, 128), h = min(H, 64); at((W - w) / 2, (H - h) / 2, w, h, () => draw(w < 100)); };
  const head = (s, c) => { box(0, 0, W, 10, dim(c, 0.9)); say(clean(s), W / 2, 2, luma(c) > 140 ? 0 : WHITE, 8, { b: W > 99 }); };
  const clock = (f) => {
    const [time, ap] = clean(f.clock12 || "12:00").split(" "), c = ink(side(f.us).c), strip = W > 150;
    const w = strip ? W > 200 ? 28 : 21 : W > 100 ? 17 : 10, h = strip ? 38 : W > 100 ? 30 : 20, f2 = W > 100 ? 16 : 12;
    const aw = ap ? wide(ap, f2) + 3 : 0, x = round((W - digitsW(time, w) - aw) / 2), date = clean(f.date);
    stack([
      [h, (y) => { digits(time, x, y, w, h, c, -1); if (ap) say(ap, W - x + 1, y + h - FONTS[f2][3], SOFT, f2, { a: 1 }); }],
      date && line(date, W / 2, W - 4, SOFT, W > 100 ? H > 100 || strip ? 16 : 12 : 8),
    ], 0, H, 10);
  };
  const STATS = { football: ["PASS", "YDS", 287, 241], baseball: ["AT BAT", "HITS", 3, 2], basketball: ["SCORING", "PTS", 31, 28], hockey: ["SHOTS", "ON GOAL", 6, 5], soccer: ["SHOTS", "ON GOAL", 5, 3], volleyball: ["ATTACK", "KILLS", 18, 15] };
  const leaders = (f) => {
    const st = STATS[f.sport] || STATS.football;
    pair(f.us, f.them).forEach((s, i) => at(i * W / 2 + (i ? 1 : 0), 0, W / 2 - 1, H, () => {
      const m = W / 2, c = lift(s.c, 190), h = W > 40 ? 26 : 20;
      box(0, 0, W, h, c);
      logo(s, m, h / 2, h + (W > 40 ? 2 : 0), 1, 1);
      stack([line(st[0], m, W, SOFT, 8), [15, (y) => digits(st[2 + i], m, y, W > 40 ? 13 : 9, 15, WHITE)], line(st[1], m, W, GOLD, 8)], h, H, 4);
    }));
  };
  const RANKS = ["OSU", "IND", "UGA", "ORE", "TTU", "MISS", "OU", "TAMU"];
  const top25 = (f, small) => {
    head(small ? "TOP 25" : "AP TOP 25", GOLD);
    RANKS.slice(0, small ? 4 : 8).forEach((n, i) => {
      const x = i > 3 ? 70 : small ? 6 : 8, y = 15 + i % 4 * 13;
      say(String(i + 1), x + 8, y, GOLD, 12, { a: 1 });
      say(n, x + 16, y, WHITE, 12, { a: -1 });
    });
  };
  const golf = (f, small, t) => {
    head(small ? "GOLF" : "LEADERBOARD", 0x1f8a3a);
    [["1", "RILEY", "-12"], ["2", "LOPEZ", "-10"], ["3", "CLARK", "-9"]].forEach(([n, who, s], i) => {
      const y = 14 + i * 12;
      if (!small) say(n, 12, y, GOLD, 12);
      say(who, small ? 3 : 24, y, WHITE, 12, { a: -1 });
      say(s, W - (small ? 3 : 8), y, RED, 12, { a: 1 });
    });
    // A green, the flag and a putt on its way
    paint(0, 51, W, 13, (x, y) => hypot((x - W * 0.6) / W, (y - 60) / 22) < 0.42 ? 0x35b04a : 0x0d5a22);
    const x = round(W * 0.78);
    box(x, 46, 1, 13, WHITE); box(x + 1, 46, 6, 4, RED); box(x - 1, 59, 3, 1, 0);
    box(W * 0.35 + (x - W * 0.35) * min(1, (t % 4) / 2.5), 58, 2, 2, WHITE);
  };
  const cloud = (x, y, c) => { disc(x - 8, y + 2, 5, c); disc(x, y - 2, 8, c); disc(x + 8, y + 1, 6, c); box(x - 12, y + 3, 26, 5, c); };
  const moon = (x, y, r, c) => { disc(x, y, r, c); disc(x + round(r * 0.55), y - round(r * 0.3), round(r * 0.85), 0); };
  const sky = (cond, x, y, t) => {
    const wet = /rain|shower|drizzle|storm|thunder/i.test(cond), snow = /snow|flurr|sleet|ice/i.test(cond), part = /part|mostly|few|broken/i.test(cond);
    const grey = wet || snow || /cloud|overcast|fog|haz|mist|smoke/i.test(cond), sx = part ? x + 6 : x, sy = part ? y - 6 : y;
    if (!grey || part) {
      if (/night/i.test(cond)) moon(sx, sy, 10, 0xffe9a8);
      else {
        for (let k = 0; k < 8; k++) for (const r of [11, 12, 13 + (floor(t * 2) + k) % 2]) box(sx + round(cos(k * PI / 4) * r), sy + round(sin(k * PI / 4) * r), 1 + k % 2, 1 + k % 2, GOLD);
        disc(sx, sy, 8, GOLD);
      }
    }
    if (!grey) return;
    cloud(x, wet || snow ? y - 6 : part ? y + 4 : y, wet ? 0x8f9db3 : 0xd4dbe6);
    for (let i = 0; i < 8 && (wet || snow); i++) {
      const p = (noise(i + 3) * 14 + t * (snow ? 5 : 16)) % 14, dx = x - 11 + i * 3;
      if (snow) box(dx + (floor(p / 3) % 2), y + 4 + p, 2, 2, WHITE); else box(dx - floor(p / 5), y + 4 + p, 1, 3, BLUE);
    }
    if (/storm|thunder/i.test(cond)) [4, 3, 2, 5, 3, 2, 1].forEach((w, j) => box(x + 1 - (j > 2 ? j - 2 : j), y + 3 + j * 2, w, 2, GOLD));
  };
  const weather = (f, small, t) => {
    const deg = f.temp == null ? "" : String(round(+f.temp) || 0), cond = clean(f.cond), m = small ? 32 : 88, cold = deg[0] === "-", n = deg.replace("-", "");
    sky(cond, small ? 17 : 26, small ? 18 : 31, t);
    const w = small ? 9 : 14, h = small ? 18 : 24, x = small ? 47 : m, dw = digitsW(n, w);
    const big = n && [h, (y) => {
      digits(n, x - 2, y, w, h, WHITE);
      if (cold) box(x - 5 - dw / 2 - w / 2, y + h / 2 - 1, w / 2, 2, WHITE);
      const o = x + round(dw / 2);
      box(o + 1, y, 2, 1, WHITE); box(o, y + 1, 1, 2, WHITE); box(o + 3, y + 1, 1, 2, WHITE); box(o + 1, y + 3, 2, 1, WHITE);
    }];
    const hilo = f.hi != null && f.lo != null && [6, (y) => {
      const a = "H " + f.hi, b = "L " + f.lo, f2 = small ? 8 : 12;
      say(a, m - 4, y, 0xffa040, f2, { a: 1 }); say(b, m + 4, y, BLUE, f2, { a: -1 });
    }];
    if (small) { stack([big], 4, 32); stack([line(cond, m, W - 2, WHITE, 12), hilo], 36, H); }
    else stack([big, line(cond, m, 76, SOFT, 12), hilo], 0, H, 7);
  };
  // Looks like the store's code, but holds no address: nothing can scan it
  const qr = (x, y, n) => {
    const z = floor(n / 25), eye = (i, j) => { const d = max(abs(i - 3), abs(j - 3)); return d === 3 || d < 2; };
    box(x, y, n, n, WHITE);
    x += n - 21 * z >> 1; y += n - 21 * z >> 1;
    for (let j = 0; j < 21; j++) for (let i = 0; i < 21; i++) {
      const u = i > 12 ? i - 14 : i, v = j > 12 ? j - 14 : j, corner = (i < 8 || i > 12) && (j < 8 || j > 12) && !(i > 12 && j > 12);
      if (corner ? u >= 0 && v >= 0 && u < 7 && v < 7 && eye(u, v) : noise(i * 31 + j * 7) > 0.5) box(x + i * z, y + j * z, z, z, 0);
    }
  };
  const store = (f, small) => {
    if (small) { qr(7, 1, 50); say("GAME DAY", 32, 55, GOLD); return; }
    qr(6, 6, 52);
    say("GAME", 93, 10, GOLD, 16, { b: 1 }); say("DAY", 93, 25, GOLD, 16, { b: 1 }); say("SCOREBOARD", 93, 45, WHITE);
  };
  const custom = (f, small) => {
    const n = f.days == null ? null : max(0, floor(+f.days) || 0), c = ink(side(f.us).c), dh = small ? 22 : 28;
    stack([
      n ? [dh, (y) => digits(n, W / 2, y, small ? 13 : 17, dh, c)] : line("TODAY", W / 2, W, c, 16, { z: small ? 1 : 2 }),
      n && line(n === 1 ? "day to" : "days to", W / 2, W, SOFT, 12),
      line(f.name, W / 2, W, WHITE, 16),
    ], 0, H, 4);
  };
  const countdown = (f) => {
    const [a, b] = pair(f.us, f.them), left = clean(f.left || f.time || "Today");
    let z = 4;
    while (z > 1 && (wide(left, 16, z) > W - 4 || z * 10 > H * 0.5)) z--;
    const n = a.n && b.n ? wide(a.n + "vs" + b.n, 16) + 12 : 0;
    stack([
      H > 100 && [48, (y) => { logo(a, W / 4 + 2, y + 24, 48); logo(b, W * 0.75 - 2, y + 24, 48); }],
      [10 * z, (y) => say(left, W / 2, y, ink(a.c), 16, { z })],
      a.n && b.n ? n < W ? [10, (y) => {
        const x = round((W - n) / 2);
        say(a.n, x, y, WHITE, 16, { a: -1 }); say("vs", x + wide(a.n, 16) + 6, y, GREY, 16, { a: -1 }); say(b.n, x + n, y, WHITE, 16, { a: 1 });
      }] : line(a.n + " vs " + b.n, W / 2, W, WHITE, 12) : null,
    ], 0, H, 10);
  };
  const news = (f, small) => { head((side(f.us).n + " NEWS").trim(), lift(side(f.us).c, 190)); block(clean(f.head), W / 2, 12, W - (small ? 2 : 8), H - 13, WHITE, 12); };
  // An owner's picture, or a small landscape in place of one
  const photo = (i, t) => {
    if (ready(i)) { G.save(); G.globalAlpha = K; picture(i, 0, 0, W, H); G.restore(); return; }
    const hill = (x, s, k) => H * (k + 0.13 * sin(x / W * s) + 0.05 * sin(x / W * s * 2.7 + 1));
    paint(0, 0, W, H, (x, y) => y > hill(x, 8, 0.8) ? 0x1c7a3c : y > hill(x + 30, 11, 0.62) ? 0x2a5a78 : hypot(x - W * 0.7, y - H * 0.3) < H * 0.13 ? 0xffe27a : mix(0x2b5fc0, 0xff9a5a, y / H * 1.3));
  };
  const plasma = (t) => paint(0, 0, W, H, (x, y) => {
    const v = sin(x / 15 + t * 0.9) + sin(y / 10 - t * 0.7) + sin((x + y) / 19 + t * 0.5) + sin(hypot(x - W / 2 - 20 * sin(t / 3), y - H / 2) / 9 - t);
    const hue = (k) => floor(127.5 + 127.5 * cos(v * 1.6 + k + t * 0.2));
    return hue(0) << 16 | hue(2.1) << 8 | hue(4.2);
  });
  const dark = () => {
    const x = W >> 1, y = H >> 1;
    for (let a = 0; a < 64; a++) {
      const c = cos(a * PI / 32), s = sin(a * PI / 32);
      if (hypot(c * 9 - 5, s * 9 + 3) > 8) box(x + c * 9, y + s * 9, 1, 1, 0x2a2a30);
      if (hypot(5 + c * 8, s * 8 - 3) < 9) box(x + 5 + c * 8, y - 3 + s * 8, 1, 1, 0x2a2a30);
    }
  };

  const SCENES = {
    pre: (f, t) => board(f, t, "pre"),
    live: (f, t) => board(f, t, "live"),
    final: (f, t) => board(f, t, "final"),
    next: (f, t) => board(f, t, "next"),
    multi, celebrate, countdown, clock, dark,
    gameleaders: (f) => card(() => leaders(f)),
    top25: (f) => card((small) => top25(f, small)),
    news: (f) => card((small) => news(f, small)),
    golf: (f, t) => card((small) => golf(f, small, t)),
    weather: (f, t) => card((small) => weather(f, small, t)),
    gamedaycard: (f) => card((small) => store(f, small)),
    message: (f) => card(() => block(clean(f.msg || "Your message"), W / 2, 0, W, H, WHITE)),
    custom: (f) => card((small) => custom(f, small)),
    picture: (f, t) => photo(f.pic, t),
    // Eyes and phones see far less difference than the number says
    night: (f) => { K = clamp(0.22 + 0.78 * (f.level == null ? 60 : +f.level || 0) / 255, 0.22, 1); clock(f); },
    shot: (f, t) => ready(f.shot) ? photo(f.shot) : board(f, t, "live"),
    effects: (f, t) => plasma(t),
  };

  return (g, w, h, id, f, t) => {
    [G, W, H, X, Y, K] = [g, w, h, 0, 0, 1];
    g.save();
    try {
      g.setTransform(1, 0, 0, 1, 0, 0);
      g.globalAlpha = 1;
      box(0, 0, w, h, 0);
      if (Object.hasOwn(SCENES, id)) SCENES[id](f || {}, +t || 0);
      else block(clean(id), w / 2, 0, w, h, SOFT);
    } catch (e) {
      // A picture is never worth breaking the page for
    } finally {
      g.restore();
    }
  };
})();
