// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 Brandon Harvey. Game Day Scoreboard firmware; see NOTICE.md.
// Draws what the panel shows, at its own pixel size, for the device page.
// Layouts from firmware/pages/gameday-live.yaml and games_board.h.
const panelScene = (() => {
  // Spleen 5x8 and 8x16 (pixel_font.h; Copyright (c) 2018-2024 Frederic Cambus,
  // BSD 2-Clause), space to }, where { is ° and } is ·. A character is a glyph's row:
  // its code less 35 is the place of the row's bits in ROWS.
  const ROWS = "00060c0e1016181c1e203036383c3e4050586066686c6e70787a7c7e808890a0a8b0c0c2c6ccced0d6d8dadee0e6eceef0f6f8fcfeff".match(/../g).map((x) => parseInt(x, 16));
  // width, rows, height of capitals (from row 1), space, colon, glyphs
  const FONTS = {
    8: [5, 8, 6, 3, 4, "########,,,,,#,#333######3U33U3#,:B5--O,'AB,23A?,335CA7#,,,#####',2222,'2,'''',2##A5S5A###,,U,,######,,2####S#########,#'',,22??#5ADJA5##,5,,,:##5A'5?S##5A,'A5##?BBS,,##S?O''O##5?OAA5##SA',22##5A5AA5##5AA:'5####,##,####,#,,2#',22,'####S#S###2,'',2#5A',2#2##5ADD?:##5AASAA##OAOAAO##:????:##OAAAAO##:?O??:##:??O??##:?DAA:##AASAAA##:,,,,:##:,,,,E##AAOAAA##?????:##ASSAAA##AJJDDA##5AAAA5##OAAO??##5AAAA5-#OAAOAA##:?5''O##U,,,,,##AAAAA:##AAAA55##AAASSA##AA55AA##AAA:'O##S',2?S#:222222:??22,,'':'''''':#,3@###########S2,########5':A:#??OAAAO###:???:#'':AAA:###:AS?:#-22O222###:AA5'O??OAAAA##,#5,,-##,#,,,,E??ABEBA#222222-###ASSAA###OAAAA###5AAA5###OAAO??##:AA:''##:A???###:?5'O#22O222-###AAAA:###AAA55###AASSA###A55AA###AAA:'O##S',2S#5AA5####,,,,,,,,###55###"],
    16: [8, 14, 10, 5, 6, "###############)))))))#))###6666###########88W8888W88###'>JJJ=((((V'###$68%))-.65####/888/:MHH<###))))##########&)--5555--)&##:)%%$$$$%%):#####60)X)06########))>))##############))-########>################))###$$%%))--55EE###=GGINTPGG=####)/;4)))))>####=G$$%)-5GW####=G$$0$$$G=####EEHHHHW%%%####WGEEV$$$G=####=GEEVGGGG=####WG$$%)----####=GGG=GGGG=####=GGGG>$$G=#######))###))#######))###))-###$%)-55-)%$#######>##>#######5-)%$$%)-5####=G$%)--#--#####=FMMMMNE=####=GGGWGGGGG####VGGGVGGGGV####>EEEEEEEE>####VGGGGGGGGV####>EEEUEEEE>####>EEEUEEEEE####>EEENGGGG>####GGGGWGGGGG####>))))))))>####>))))))))S####GGGHUHGGGG####EEEEEEEEE>####GRWKGGGGGG####GGPPKKIIGG####=GGGGGGGG=####VGGGVEEEEE####=GGGGGGKK=)%##VGGGVGGGGG####>EEE=$$$$V####X)))))))))####GGGGGGGGG>####GGGGGGG8/'####GGGGGGKWRG####GGG8/8GGGG####GGGG>$$$$V####W$$%)-5EEW###1----------1##EE55--))%%$$##=%%%%%%%%%%=##'/8G#######################W-)%###############=$>GGG>####EEEVGGGGGV#######>EEEEE>####$$$>GGGGG>#######>GGWEE>####+---=-----#######>GGGGG=$$V#EEEVGGGGGG####))#/)))))*####))#))))))))):#EEEHLSSLHG####---------*#######QKKKKGG#######VGGGGGG#######=GGGGG=#######VGGGGGVEEE####>GGGGG>$$$####>GEEEEE#######>EE=$$V####---=-----+#######GGGGGG>#######GGGG8/'#######GGKKKK9#######G8//8GG#######GGGGGG>$$V####W$%)-5W####/88/#########))))))))))))))######))######"],
  };
  const WHITE = 0xf4f4f4, SOFT = 0xb4b4b4, GOLD = 0xffc400, BLUE = 0x5ab0ff, GRASS = 0x0c6a24;
  // a score's word and points, what its leaders count, the floor
  const SPORTS = {
    football: ["TOUCHDOWN!", 6, "YDS", 287, GRASS],
    baseball: ["HOME RUN!", 1, "HITS", 3, GRASS],
    basketball: ["THREE!", 3, "PTS", 31, 0xb97a38],
    hockey: ["GOAL!", 1, "SHOTS", 6, 0xc0d4e4],
    soccer: ["GOAL!", 1, "SHOTS", 5, GRASS],
    volleyball: ["SET!", 1, "KILLS", 18, 0xb97a38],
  };
  const { min, max, abs, floor, round, sin, cos, PI, hypot } = Math;
  let G, W, H, X, Y, K;  // the canvas, the part being drawn (at), the brightness

  // Colors are 0xRRGGBB
  const clamp = (v, lo, hi) => max(lo, min(hi, v));
  const part = (v) => clamp(round(v), 0, 255);
  const each = (fn) => part(fn(16)) << 16 | part(fn(8)) << 8 | part(fn(0));
  const mix = (a, b, k) => each((s) => (a >> s & 255) * (1 - k) + (b >> s & 255) * k);
  const dim = (c, k) => mix(0, c, k);
  const luma = (c) => (3 * (c >> 16) + 6 * (c >> 8 & 255) + (c & 255)) / 10;
  // At most doubled, so navy stays navy
  const lift = (c) => {
    const top = max(c >> 16, c >> 8 & 255, c & 255);
    return top < 24 ? 0x888888 : dim(c, clamp(215 / top, 1, 2));
  };
  const ink = (c) => mix(lift(c), WHITE, clamp((105 - luma(lift(c))) / 160, 0, 1));  // words on black
  const over = (c) => luma(c) > 140 ? 0 : WHITE;  // words on c
  const noise = (n) => { n = sin(n * 12.9898) * 43758.5453; return n - floor(n); };

  const box = (x, y, w, h, c) => {
    G.fillStyle = "#" + dim(c, K).toString(16).padStart(6, "0");
    G.fillRect(X + round(x), Y + round(y), round(w), round(h));
  };
  const paint = (y, h, color) => {
    const d = G.createImageData(W, h);
    for (let i = 0, p = 0; i < W * h; i++) {
      const c = dim(color(i % W, floor(i / W)), K);
      d.data[p++] = c >> 16;
      d.data[p++] = c >> 8 & 255;
      d.data[p++] = c & 255;
      d.data[p++] = 255;
    }
    G.putImageData(d, X, Y + y);
  };
  const at = (x, y, w, h, draw) => {
    const was = [W, H, X, Y];
    [W, H, X, Y] = [w, h, X + x, Y + y];
    G.save();
    G.beginPath();
    G.rect(X, Y, W, H);
    G.clip();
    try { draw(); } finally {
      G.restore();
      [W, H, X, Y] = was;
    }
  };
  const disc = (x, y, r, c) => {
    for (let j = -r; j <= r; j++) { const k = floor(Math.sqrt(r * r + r - j * j)); box(x - k, y + j, 2 * k + 1, 1, c); }
  };
  const ready = (i) => i && i.complete !== false && i.width > 0;
  const picture = (i, x, y, w, h, k = 1) => {
    const iw = i.naturalWidth || i.width, ih = i.naturalHeight || i.height, z = min(w / iw, h / ih);
    G.globalAlpha = k * K;
    G.imageSmoothingQuality = "high";
    G.drawImage(i, X + round(x - iw * z / 2), Y + round(y - ih * z / 2), round(iw * z), round(ih * z));
    G.globalAlpha = 1;
  };

  const clean = (s) => String(s == null ? "" : s).normalize("NFD").replace(/[\u0300-\u036f]/g, "").replace(/[\u2018\u2019]/g, "'").replace(/[\u2013\u2014]/g, "-").replace(/°/g, "{").replace(/·/g, "}");
  const step = (ch, f) => FONTS[f][ch === " " ? 3 : ch === ":" ? 4 : 0];
  const wide = (s, f, z = 1) => [...s].reduce((n, ch) => n + step(ch, f), -1) * z;
  // y: the capitals' top. a: 0 centered on x, -1 from it, 1 up to it
  const say = (s, x, y, c, f = 8, a = 0, z = 1, tall = z) => {
    const rows = FONTS[f][1];
    x = round(x - wide(s, f, z) * (a + 1) / 2);
    for (const ch of s) {
      const i = ch.charCodeAt(0) - 32;
      for (let r = 0; r < rows && x < W && x > -9; r++)
        for (let k = ch === ":" ? -1 : 0, v = ROWS[FONTS[f][5].charCodeAt(i * rows + r) - 35]; v & 255; k++, v <<= 1)
          if (v & 128) box(x + k * z, y + (r - 1) * tall, z, tall, c);
      x += step(ch, f) * z;
    }
  };
  const block = (s, y, h, f = 16) => {
    const lines = [], row = f > 8 ? 15 : 9;
    for (const w of clean(s).split(" ")) {
      const l = lines.length - 1, next = lines[l] + " " + w;
      if (l >= 0 && wide(next, f) <= W) lines[l] = next; else lines.push(w);
    }
    if (f > 8 && (lines.length * row > h || lines.some((l) => wide(l, f) > W))) return block(s, y, h, 8);
    lines.slice(0, floor(h / row)).forEach((l, i, all) => say(l, W / 2, y + floor((h - all.length * row + 5) / 2) + i * row, WHITE, f));
  };
  // Spaces [height, draw(y)] evenly from y0 to y1, less the last ones if there's no room
  const stack = (y0, y1, ...items) => {
    items = items.filter(Boolean);
    const free = () => items.reduce((n, i) => n - i[0], y1 - y0);
    while (items[1] && free() < items.length - 1) items.pop();
    const gap = clamp(floor(free() / (items.length + 1)), 1, 7);
    y0 += floor((free() - gap * (items.length - 1)) / 2);
    for (const [h, draw] of items) { draw(y0); y0 += h + gap; }
  };
  const line = (s, x, w, c, f = 16) => (s = clean(s)) && [FONTS[f = wide(s, f) > w ? 8 : f][2], (y) => say(s, x, y, c, f)];
  // Jersey numerals edged in black. Bits of BARS: top, right two, bottom, left two, middle.
  const BARS = [63, 0, 91, 79, 102, 109, 125, 7, 127, 111];
  const stepD = (ch, w) => ch === ":" ? (w >> 2) + 3 : ch === "1" ? w - (w >> 2) + 1 : w + 1;
  const wideD = (s, w) => [...s].reduce((n, ch) => n + stepD(ch, w), -1);
  const digits = (s, x, y, w, h, c) => {
    s = String(s);
    const p = w > 13 ? 4 : w > 8 ? 3 : 2, q = h > 26 ? 4 : h > 14 ? 3 : 2, m = h - q >> 1, i = w - p >> 1;
    for (const e of [1, 0]) {
      let l = round(x - wideD(s, w) / 2);
      for (const ch of s) {
        const bars = ch === ":" ? [[1, h >> 2, p, p], [1, h * 0.6, p, p]]
          : ch === "1" ? [[i, 0, p, h], [i - 2, 1, 2, q], [i - 2, h - q, p + 4, q]]
          : [[1, 0, w - 2, q], [w - p, 1, p, m + 1], [w - p, m + 1, p, h - m - 2], [1, h - q, w - 2, q], [0, m + 1, p, h - m - 2], [0, 1, p, m + 1], [1, m, w - 2, q]].filter((_, k) => BARS[ch] >> k & 1);
        for (const [a, b, bw, bh] of bars) box(l + a - e, y + b - e, bw + 2 * e, bh + 2 * e, e ? 0 : c);
        l += stepD(ch, w);
      }
    }
  };

  const sport = (f) => SPORTS[f.sport] || SPORTS.football;
  const teams = (f) => {
    const [a, b] = [f.us, f.them].map((o) => {
      const m = /^#?([0-9a-f]{6})$/i.exec((o = o || {}).color);
      return { n: clean(o.abbr).slice(0, 4), c: m ? parseInt(m[1], 16) : 0x888888, r: clean(o.rec), s: floor(clamp(+o.score || 0, 0, 999)), img: o.img };
    });
    // Two that look alike: change the second
    const d = each((s) => abs((lift(a.c) >> s & 255) - (lift(b.c) >> s & 255)));
    if (luma(d) < 25) b.c = mix(lift(b.c), luma(lift(b.c)) > 150 ? 0 : WHITE, 0.5);
    return [a, b];
  };
  const logo = (s, x, y, n, k = 1) => {
    if (ready(s.img)) {
      G.shadowColor = "#000";
      G.shadowBlur = 3;
      picture(s.img, x, y, n, n, k);
      G.shadowBlur = 0;
      return;
    }
    const c = dim(lift(s.c), k), w = max(n - 4, wide(s.n, 8) + 4), h = round(n * 0.6), f = wide(s.n, 16) > w - 3 ? 8 : 16;
    box(x - w / 2 - 1, y - h / 2 - 1, w + 2, h + 2, 0);
    box(x - w / 2, y - h / 2, w, h, c);
    say(s.n, x, round(y - FONTS[f][2] / 2), over(c), f);
  };
  // yd: the ball, yards from the left; go: from there to the line to gain
  const field = (y, h, f, [a, b], [yd, go], t) => {
    const foot = sport(f)[1] === 6, turf = sport(f)[4], ends = [lift(a.c), lift(b.c)], dir = [2, 1, 0][floor(t * 4) % 4];
    const edge = (j) => floor(min(15, h * 0.9) * (h - 1 - j) / h), to = (v, j) => edge(j) + (v + 9) * (W - 1 - 2 * edge(j)) / 118;
    paint(y, h, (x, j) => {
      const e = edge(j), v = (x - e) * 118 / (W - 1 - 2 * e) - 9, mark = foot ? clamp(round(v / 10), 0, 10) * 10 : 50;
      if (x < e || x >= W - e) return 0;
      if (!j || j === h - 1) return SOFT;
      if (abs(x - to(mark, j)) < 0.5) return mark % 100 ? mix(turf, WHITE, 0.4) : WHITE;
      return dim(foot && (v < 0 || v > 100) ? ends[+(v > 0)] : turf, floor(v / 10) % 2 ? 1 : 1.25);
    });
    if (!foot) return;
    for (let j = 1; j < h - 1 && yd + go < 100; j++) box(to(yd + go, j), y + j, 1, 1, 0xffe000);
    const x = round(to(yd, h >> 1)), m = y + (h >> 1);
    for (let n = 0; n < 9; n++) box(x - 6 - n - 2 * floor(n / 3), m - n % 3, 1, 1 + n % 3 * 2, floor(n / 3) === dir ? WHITE : ink(a.c));
    [1, 2, 3, 2, 1].forEach((r, j) => box(x - r, m - 2 + j, 2 * r + 1, 1, 0xd8701c));
    box(x - 1, m, 3, 1, WHITE);
  };
  // From "at PHI 24" and "3RD & 6"
  const spot = (f) => {
    const m = /\bat ([A-Z]+) (\d+)/.exec(f.line), g = /& ?(\d+)/.exec(f.sit);
    return [m ? m[1] === (f.them || {}).abbr ? 100 - m[2] : +m[2] : f.yd || 76, g ? +g[1] : 10];
  };
  const halves = (two, gap) => {
    const c = two.map((s) => lift(s.c));
    paint(0, H, (x, y) => {
      const d = x - W / 2 + (y - H / 2) / 3, k = abs(d) / W;
      return abs(d) < gap ? 0 : dim(c[+(d > 0)], (0.35 + k) * ((x + y * 2) % 38 < 8 ? 1.2 : 1));
    });
  };

  // kind: pre, next, live, final, or hit, just after a score. look: set for one of several games
  const board = (f, t, kind, look) => {
    const two = teams(f), [a, b] = two, pts = sport(f)[1], m = W / 2;
    const small = W < 100, tall = H > 100, long = W > 150, hit = kind === "hit", live = hit || kind === "live";
    let end = H;
    if (hit) a.s += pts;
    if (f.line && (live || kind === "pre")) {
      // 4 characters a second at speed 10, 19% more each step (scroll_speed.h)
      const s = clean(f.line), pass = wide(s, 8) + 16, x = 2 - floor(t * 20 * 1.186 ** (clamp(+f.speed || 10, 1, 20) - 10)) % pass;
      say(s, x, H - 7, SOFT, 8, -1);
      say(s, x + pass, H - 7, SOFT, 8, -1);
      end -= 10;
    }
    if (look < 2) halves(two, look ? 0 : 9);
    if (hit && f.celebrate) paint(0, end, (x, y) => dim(lift(a.c), max(0, 1 - (x + y / 4) / W * 1.7) * (0.6 + 0.35 * cos(t * 5))));
    const recs = f.records && !small && a.r + b.r ? 9 : 0, big = min(W > 200 ? 56 : 46, end - recs), side = long ? big + 5 : 0, w = W - 2 * side;
    if (live && f.field && (pts === 6 || look != null) && !(small && f.line)) {
      const h = tall ? 22 : H < 50 ? 11 : f.line ? 12 : small ? 14 : 18;
      end -= h;
      at(side, end, w, h, () => field(0, h, f, two, hit ? [104, 0] : spot(f), t));
    }
    const win = clamp(round(50 + (a.s - b.s) * (pts === 6 ? 8.5 : pts === 3 ? 4 : 20)), 2, 98), lead = win < 50 ? b : a, odds = live && f.win;
    if (odds) {
      end -= 3;
      box(side, end, w, 2, lift(b.c));
      box(side, end, w * win / 100, 2, lift(a.c));
      box(side + w * win / 100, end, 1, 2, 0);
    }
    if (end < H - 10) end--;
    const n = long ? big : small ? min(28, end - 26) : tall ? min(60, end - 48 - recs) : min(36, end - recs + 1);
    const lx = small || tall ? W / 4 : n / 2 + (long ? 2 : 0), top = small || tall ? n + 1 + recs : 0, ly = top || recs ? n / 2 + (tall ? 1 : 0) : min(end, 52) / 2, room = end - top;
    const lost = (i) => kind === "final" && two[i].s < two[1 - i].s;
    two.forEach((s, i) => {
      logo(s, i ? W - lx : lx, ly, n, lost(i) ? 0.4 : 1);
      if (recs) say(s.r, i ? W - lx : lx, ly + n / 2 + 1, SOFT);
    });
    const dh = small ? min(15, room - 10) : room > 55 && !tall ? 24 : room > 42 ? 20 : 15, dw = small ? 8 : tall ? 13 : long ? round(dh * 0.6) : 9;
    const inner = small || tall ? W : W - 2 * n, apart = small || tall ? W / 4 : dw + (long ? 8 : 5);
    const score = [dh, (y) => two.forEach((s, i) => digits(s.s, m + (i ? apart : -apart), y, s.s > 99 ? dw - 2 : dw, dh, lost(i) ? 0x787878 : hit && f.celebrate && !i ? GOLD : WHITE))];
    if (live) stack(top, end, score, line([f.period, f.clock].filter(Boolean).join(" "), m, inner, WHITE, room > 28 ? 16 : 8),
      odds && (hit || !f.sit || floor(t / 4) % 2) ? line(`${lead.n} ${max(win, 100 - win)}% to win`, m, inner + 9, ink(lead.c), 8) : !hit && line(f.sit, m, inner, GOLD, room > 55 ? 16 : 8));
    else if (kind === "final") stack(top, end, score, line("FINAL", m, inner, GOLD));
    else stack(top, end, kind === "next" && line("NEXT", m, inner, GOLD, 8), line(f.day, m, inner, SOFT, room > 40 ? 16 : 8), line(f.time || "VS", m, inner, WHITE), f.tv && line("on " + f.tv, m, inner, SOFT, 8));
  };

  // One of several, under 40 rows
  const strip = (f, look, t) => {
    const two = teams(f), slim = W < 100, low = H < 20, plain = look > 1 || slim && !low && H < 28, ground = look > 1 && H > 29 ? 11 : 0, top = H - ground, m = W / 2;
    if (!plain || low) halves(two, slim ? W / 5 : 18);
    if (ground) field(top, ground, f, two, spot(f), t);
    const dh = min(20, top - (low ? 4 : slim ? 9 : 5)), y = slim && !low ? 8 : top - dh >> 1;
    two.forEach((s, i) => {
      const x = (d) => i ? W - d : d;
      if (slim) say(s.n, x(1), low ? 4 : 1, !plain || low ? WHITE : ink(s.c), 8, i ? 1 : -1); else logo(s, x(13), top / 2, min(28, top + 3));
      digits(s.s, x(low ? 23 : slim ? W / 5 : 38), y, slim ? low ? 6 : 7 : 9, dh, WHITE);
    });
    if (low) return;
    if (!slim) return stack(0, top, line(f.period, m, 32, SOFT, 8), line(f.clock, m, 32, WHITE, 8), top > 24 && line(clean(f.sit).replace(/\w\w & /, "&"), m, 32, GOLD, 8));
    say(clean(f.period), m, 1, SOFT);
    if (W > 50) say(clean(f.clock), m, y + dh / 2 - 3, WHITE);
  };
  const multi = (f, t) => {
    const look = +f.look || 0, others = Array.isArray(f.others) ? f.others : [], games = [f];
    for (const o of others.filter(Boolean).slice(0, f.games > 2 ? 3 : 1)) {
      const n = games.length;
      games.push({ sport: f.sport, us: { abbr: o.a, color: o.ac, score: o.as, img: o.ai }, them: { abbr: o.b, color: o.bc, score: o.bs, img: o.bi },
        period: clean(f.period).replace(/\d+/, (p) => (+p + n) % 4 + 1), clock: f.clock && ["8:31", "2:07", "5:12"][n - 1], yd: [38, 88, 22][n - 1] });
    }
    const four = games.length > 2, cols = W > 150 || four && W > 100 && H < 100 ? 2 : 1, rows = (four ? 4 : 2) / cols;
    games.forEach((q, i) => {
      let [x, y, w, h] = [i % cols * W / cols, floor(i / cols) * H / rows, W / cols, H / rows];
      // Hot seat: one big, the others beside it or under it
      if (!look && W > 100 && (four || W + H === 192)) {
        const under = H > 100 || !four, big = under ? four ? 64 : 42 : W > 150 ? W / 2 : 80;
        [x, y, w, h] = !i ? [0, 0, under ? W : big, under ? big : H] : under ? [0, big + i * 21 - 20, W, 21] : [big, i * 21 - 20, W - big, 21];
      }
      at(x, y, x + w < W ? w - 1 : w, y + h < H ? h - 1 : h, () => H < 40 ? strip(q, look, t)
        : board({ ...q, line: "", records: 0, win: 0, field: look !== 1 }, t, "live", look));
    });
  };

  const celebrate = (f, t) => {
    if (f.celebrate < 2) return board(f, t, "hit");
    const [a] = teams(f), c = lift(a.c), hues = [ink(a.c), WHITE, GOLD], word = clean(f.word || sport(f)[0]);
    const z = W > 180 ? 2 : 1, font = wide(word, 16, z) > W ? 8 : 16, tall = font > 8 ? z : 2, h = FONTS[font][2] * tall + 8, y = H - h - (H > 100 ? 16 : 4);
    // Fireworks, then confetti
    for (let i = 0; i < 112; i++) {
      const p = t / 1.8 + 0.55 + i % 4 * 0.27, k = p % 1, n = floor(p) * 4 + i % 4, r = y * (i < 56 ? 0.42 : 0.25) * Math.sqrt(k);
      box(W * (0.06 + 0.22 * noise(n) + i % 2 * 0.66) + cos(floor(i / 4) * PI / 7) * r, y * (0.2 + 0.6 * noise(n + 9)) + sin(floor(i / 4) * PI / 7) * r, 1, 1, dim(hues[i % 4 % 3], 1.2 - k));
    }
    for (let i = 0; i < W * H / 110; i++) {
      const flip = floor(t * 5 + i) % 2;
      box(noise(i + 99) * W, (noise(i) * H + t * (14 + 14 * noise(i + 50))) % (H + 4) - 3, 1 + flip, 2 - flip, hues[i % 3]);
    }
    logo(a, W / 2, y / 2, min(y - 2, W * 0.6));
    box(0, y, W, h, WHITE);
    box(0, y + 1, W, h - 2, mix(c, WHITE, max(0, 0.3 * sin(t * 6))));
    say(word, W / 2, y + 4, over(c), font, 0, z, tall);
  };

  const head = (s, c) => { box(0, 0, W, 10, c); say(s, W / 2, 2, over(c)); };
  const clock = (f) => {
    const [time, ap = ""] = clean(/\d:\d/.test(f.clock12) ? f.clock12 : "12:00").split(" "), slim = W < 100, w = W > 200 ? 28 : W > 150 ? 21 : slim ? 10 : 17, h = W > 150 ? 38 : slim ? 20 : 30;
    const all = wideD(time, w), x = (W - all - (slim ? 12 : 18)) / 2, font = slim ? 8 : 16;
    stack(0, H, [h, (y) => { digits(time, x + all / 2, y, w, h, ink(teams(f)[0].c)); say(ap, x + all + 3, y + h - FONTS[font][2], SOFT, font, -1); }], line(f.date, W / 2, W, SOFT));
  };
  const countdown = (f) => {
    const two = teams(f), left = clean(f.left || f.time || "Today");
    let z = 4;
    while (z > 1 && (wide(left, 16, z) > W - 4 || z * 20 > H)) z--;
    stack(0, H, H > 100 && [48, (y) => two.forEach((s, i) => logo(s, W * (i ? 0.73 : 0.27), y + 24, 48))],
      [10 * z, (y) => say(left, W / 2, y, ink(two[0].c), 16, 0, z)], line(`${two[0].n} vs ${two[1].n}`, W / 2, W, WHITE));
  };
  const sky = (cond, x, y, t) => {
    const is = (r) => r.test(cond), storm = is(/thunder|storm/i), snow = is(/snow|flurr|sleet|ice/i), wet = snow || storm || is(/rain|shower|drizzle/i);
    const part = is(/part|mostly|few/i), grey = wet || is(/cloud|cast|fog|haz|mist/i), up = wet ? y - 6 : y + 3, c = wet && !snow ? 0x8f9db3 : 0xd4dbe6;
    if (!grey || part) {
      const i = part ? x + 7 : x, j = part ? y - 7 : y;
      for (let k = 0; k < 24; k++) box(i + cos(k * PI / 4) * (12 + (k >> 3)), j + sin(k * PI / 4) * (12 + (k >> 3)), 1, 1, GOLD);
      disc(i, j, 8, GOLD);
    }
    if (!grey) return;
    disc(x - 9, up + 2, 5, c); disc(x, up - 2, 8, c); disc(x + 9, up + 1, 6, c); box(x - 12, up + 3, 26, 5, c);
    for (let i = 0; i < 8 && wet; i++) {
      const p = (noise(i + 3) * 14 + t * (snow ? 5 : 16)) % 14;
      box(x - 11 + i * 3, y + 4 + p, snow ? 2 : 1, snow ? 2 : 3, snow ? WHITE : BLUE);
    }
    if (storm) [4, 3, 2, 5, 3, 2, 1].forEach((w, j) => box(x - j % 3, y + 3 + j * 2, w, 2, GOLD));
  };
  // The owner's picture, or a landscape
  const photo = (i) => ready(i) ? picture(i, W / 2, H / 2, W, H) : paint(0, H, (x, y) => {
    const hill = (k, s) => y > H * (k + 0.13 * sin(x / W * s) + 0.05 * sin(x / W * s * 2.7));
    return hill(0.8, 8) ? GRASS : hill(0.62, 13) ? 0x2a5a78 : hypot(x - W * 0.7, y - H * 0.3) < H * 0.13 ? 0xffe27a : mix(0x2b5fc0, 0xff9a5a, y / H);
  });
  // In the middle 128x64 of a bigger screen, as on the panel
  const CARDS = {
    weather: (f, small, t) => {
      const n = f.temp == null ? "" : String(round(+f.temp) || 0), m = small ? 32 : 88, x = small ? 45 : m, w = small ? 9 : 14, h = small ? 18 : 24;
      sky(f.cond, small ? 16 : 27, small ? 18 : 31, t);
      const temp = n && [h, (y) => {
        const s = n.replace("-", ""), r = wideD(s, w) / 2;
        digits(s, x, y, w, h, WHITE);
        if (n < 0) box(x - r - 7, y + h / 2 - 1, 5, 2, WHITE);
        say("{", x + r + 2, y + 1, WHITE, 8, -1);
      }];
      const rest = [line(f.cond, m, 74, SOFT), f.hi != null && f.lo != null && [10, (y) => { say("H" + f.hi, m - 3, y, 0xffa040, 16, 1); say("L" + f.lo, m + 3, y, BLUE, 16, -1); }]];
      if (small) { stack(2, 34, temp); stack(38, H, ...rest); } else stack(0, H, temp, ...rest);
    },
    gameleaders: (f, small) => teams(f).forEach((s, i) => at(i * W / 2, 0, W / 2 - 1, H, () => {
      const c = lift(s.c), h = small ? 26 : 32;
      box(0, 0, W, h, c);
      logo(s, W / 2, h / 2, h);
      stack(h, H, [16, (y) => digits(floor(sport(f)[3] * (1 - i * 0.16)), W / 2, y, small ? 8 : 13, 16, WHITE)], line(sport(f)[2], W / 2, W, GOLD, 8));
    })),
    top25: (f, small) => {
      head("AP TOP 25", GOLD);
      ["OSU", "IND", "UGA", "ORE", "TTU", "MISS", "OU", "TAMU"].slice(0, small ? 4 : 8).forEach((n, i) => {
        say(String(i + 1), i > 3 ? 78 : 14, 13 + i % 4 * 13, GOLD, 16, 1);
        say(n, i > 3 ? 86 : 22, 13 + i % 4 * 13, WHITE, 16, -1);
      });
    },
    schedule: (f, small) => {
      const [a, b] = teams(f);
      head(a.n + " SCHEDULE", lift(a.c));
      ["Sun vs " + b.n, "Sun @ NYG", "Mon vs GB"].forEach((s, i) => say(small ? s : s + ["  3:25P", "  12P", "  7:15P"][i], W / 2, 14 + i * 17, WHITE, small ? 8 : 16));
    },
    seasonrecap: (f) => { const [a] = teams(f); head(a.n + " SEASON", lift(a.c)); stack(10, H, line("11-6", W / 2, W, WHITE), line("lost Wild Card", W / 2, W, SOFT)); },
    news: (f) => { const [a] = teams(f); head(a.n + " NEWS", lift(a.c)); block(f.head, 11, H - 11); },
    golf: (f, small, t) => {
      const x = small ? 58 : 112;
      head("LEADERBOARD", GRASS);
      ["RILEY -12", "LOPEZ -10", "CLARK  -9"].forEach((s, i) => {
        say(s.slice(0, 5), small ? 1 : 8, 13 + i * 13, WHITE, small ? 8 : 16, -1);
        say(s.slice(6), small ? 46 : 92, 13 + i * 13, 0xff4a40, small ? 8 : 16, 1);
      });
      paint(51, 13, (i, j) => hypot(i / W - 0.6, (j - 9) / 22) < 0.42 ? 0x35b04a : GRASS);
      box(x, 36, 1, 23, WHITE);
      box(x - 7, 36, 7, 5, 0xff4a40);
      box(x - 1, 59, 3, 1, 0);
      box(30 + (x - 30) * min(1, t % 4 / 2.5), 58, 2, 2, WHITE);
    },
    // Not a real code: it holds nothing to scan
    gamedaycard: (f, small) => {
      const y = small ? 1 : 7;
      box(7, y, 50, 50, WHITE);
      for (let i = 0; i < 441; i++) {
        const u = i % 21, v = floor(i / 21), p = min(u, 20 - u), q = min(v, 20 - v), d = max(abs(p - 3), abs(q - 3));
        if (p < 8 && q < 8 && u + v < 28 ? d === 3 || d < 2 : noise(i) > 0.5) box(11 + u * 2, y + 4 + v * 2, 2, 2, 0);
      }
      if (small) say("GAME DAY", 32, 55, GOLD);
      else stack(4, 58, line("GAME", 92, 70, GOLD), line("DAY", 92, 70, GOLD), line("SCOREBOARD", 92, 70, WHITE));
    },
    message: (f) => block(f.msg || "Your message", 0, H),
    custom: (f) => {
      const n = floor(+f.days || 0), c = ink(teams(f)[0].c), m = W / 2;
      stack(0, H, n > 0 ? [24, (y) => digits(n, m, y, 15, 24, c)] : line("TODAY", m, W, c), n > 0 && line(n > 1 ? "days to" : "day to", m, W, SOFT), line(f.name, m, W, WHITE));
    },
  };
  const SCENES = {
    multi, celebrate, countdown, clock,
    // Never too dark to see on a phone
    night: (f) => { K = clamp(0.25 + (f.level == null ? 60 : +f.level || 0) / 340, 0.25, 1); clock(f); },
    // A moon's outline, so it reads as off on purpose
    dark: () => paint(0, H, (x, y) => {
      const moon = (i, j) => hypot(i - W / 2, j - H / 2) < 10 && hypot(i - W / 2 - 5, j - H / 2 + 3) > 8;
      return moon(x, y) && !(moon(x - 1, y) && moon(x + 1, y) && moon(x, y - 1) && moon(x, y + 1)) ? 0x2c2c32 : 0;
    }),
    picture: (f) => photo(f.pic),
    shot: (f, t) => ready(f.shot) ? photo(f.shot) : board(f, t, "live"),
    effects: (f, t) => paint(0, H, (x, y) => {
      const v = sin(x / 15 + t * 0.9) + sin(y / 10 - t * 0.7) + sin((x + y) / 19 + t / 2) + sin(hypot(x - W / 2, y - H / 2) / 9 - t);
      return each((s) => 128 + 127 * cos(v * 1.6 + s / 3.8));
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
      else at(max(0, w - 128) / 2, max(0, h - 64) / 2, min(w, 128), min(h, 64), () => Object.hasOwn(CARDS, id) ? CARDS[id](f, w < 100, t) : block(id, 0, H));
    } catch (e) {
      // An odd fact must not take the page down
    }
    g.restore();
  };
})();
