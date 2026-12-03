/* FLIPERAMA site: the CGA look (a 1989 PC game on a CGA card). Four colours, palette 1 high intensity: black, cyan,
 * magenta, white; every other shade is ordered (Bayer) dithering. Bitmap letters, a dithered title screen, a game
 * screen with boxed scores and a stage rail, and toCGA(), which turns the arcade's colour scenes into the four
 * colours. Exposed as window.CGA; arcade.js keeps its own globals. */
window.CGA = (function () {
  'use strict';
  const PAL = [[0, 0, 0], [85, 255, 255], [255, 85, 255], [255, 255, 255]];
  const HEX = ['#000000', '#55FFFF', '#FF55FF', '#FFFFFF', '#00FF00'];   /* (4: the site's phosphor green, for prompts) */
  const BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]];
  const K = 0, C = 1, M = 2, W = 3, G = 4;
  const hash = n => { const s = Math.sin(n * 127.1 + 311.7) * 43758.5453; return s - Math.floor(s); };
  const px = (g, x, y, c) => { g.fillStyle = HEX[c]; g.fillRect(x, y, 1, 1); };
  const rect = (g, x, y, w, h, c) => { g.fillStyle = HEX[c]; g.fillRect(x, y, w, h); };
  /* colour a mixed with b: level 0..16 of b */
  function dith(g, x, y, w, h, a, b, level) {
    for (let yy = y; yy < y + h; yy++) for (let xx = x; xx < x + w; xx++) px(g, xx, yy, BAYER[yy & 3][xx & 3] < level ? b : a);
  }

  /* the 5x7 letters */
  const F7 = {A:[14,17,17,31,17,17,17],B:[30,17,17,30,17,17,30],C:[14,17,16,16,16,17,14],D:[30,17,17,17,17,17,30],E:[31,16,16,30,16,16,31],
    F:[31,16,16,30,16,16,16],G:[14,17,16,23,17,17,15],H:[17,17,17,31,17,17,17],I:[14,4,4,4,4,4,14],J:[7,2,2,2,2,18,12],K:[17,18,20,24,20,18,17],
    L:[16,16,16,16,16,16,31],M:[17,27,21,21,17,17,17],N:[17,17,25,21,19,17,17],O:[14,17,17,17,17,17,14],P:[30,17,17,30,16,16,16],
    Q:[14,17,17,17,21,18,13],R:[30,17,17,30,20,18,17],S:[15,16,16,14,1,1,30],T:[31,4,4,4,4,4,4],U:[17,17,17,17,17,17,14],V:[17,17,17,17,17,10,4],
    W:[17,17,17,21,21,21,10],X:[17,17,10,4,10,17,17],Y:[17,17,10,4,4,4,4],Z:[31,1,2,4,8,16,31],
    0:[14,17,19,21,25,17,14],1:[4,12,4,4,4,4,14],2:[14,17,1,2,4,8,31],3:[31,2,4,2,1,17,14],4:[2,6,10,18,31,2,2],5:[31,16,30,1,1,17,14],
    6:[6,8,16,30,17,17,14],7:[31,1,2,4,8,8,8],8:[14,17,17,14,17,17,14],9:[14,17,17,15,1,2,12],
    ' ':[0,0,0,0,0,0,0],'!':[4,4,4,4,4,0,4],'.':[0,0,0,0,0,0,4],':':[0,12,12,0,12,12,0],'-':[0,0,0,31,0,0,0],'>':[8,4,2,1,2,4,8],'/':[1,1,2,4,8,16,16],"'":[4,4,0,0,0,0,0]};
  const norm = s => s.normalize('NFD').replace(/[̀-ͯ]/g, '').toUpperCase();
  function text(g, s, x, y, c, k = 1) {
    for (const ch of norm(s)) {
      const gl = F7[ch] || F7[' '];
      for (let r = 0; r < 7; r++) for (let b = 0; b < 5; b++) if ((gl[r] >> (4 - b)) & 1) rect(g, x + b * k, y + r * k, k, k, c);
      x += 6 * k;
    }
    return x;
  }
  const tw = (s, k = 1) => norm(s).length * 6 * k - k;
  const textC = (g, s, cx, y, c, k = 1) => text(g, s, Math.round(cx - tw(s, k) / 2), y, c, k);
  /* the chunky title: black outline, cyan shadow, magenta body, dithered white shine on the upper rows */
  function big(g, s, cx, y, k) {
    const x0 = Math.round(cx - tw(s, k) / 2);
    for (const [dx, dy] of [[-1,0],[1,0],[0,-1],[0,1],[-1,-1],[1,1],[1,-1],[-1,1]]) text(g, s, x0 + dx, y + dy, K, k);
    text(g, s, x0 + 2, y + 2, C, k);
    text(g, s, x0, y, M, k);
    let x = x0;
    for (const ch of norm(s)) {
      const gl = F7[ch] || F7[' '];
      for (let r = 0; r < 3; r++) for (let b = 0; b < 5; b++) if ((gl[r] >> (4 - b)) & 1)
        dith(g, x + b * k, y + r * k, k, Math.ceil(k * (r === 2 ? 0.5 : 1)), M, W, r === 0 ? 12 : 6);
      x += 6 * k;
    }
  }
  /* the 3x5 system letters */
  const F3 = {A:[2,5,7,5,5],B:[6,5,6,5,6],C:[3,4,4,4,3],D:[6,5,5,5,6],E:[7,4,6,4,7],F:[7,4,6,4,4],G:[3,4,5,5,3],H:[5,5,7,5,5],I:[7,2,2,2,7],
    J:[1,1,1,5,2],K:[5,5,6,5,5],L:[4,4,4,4,7],M:[5,7,7,5,5],N:[6,5,5,5,5],O:[2,5,5,5,2],P:[6,5,6,4,4],Q:[2,5,5,6,3],R:[6,5,6,5,5],S:[3,4,2,1,6],
    T:[7,2,2,2,2],U:[5,5,5,5,7],V:[5,5,5,5,2],W:[5,5,7,7,5],X:[5,5,2,5,5],Y:[5,5,2,2,2],Z:[7,1,2,4,7],0:[7,5,5,5,7],1:[2,6,2,2,7],2:[6,1,2,4,7],
    3:[6,1,2,1,6],4:[5,5,7,1,1],5:[7,4,6,1,6],6:[3,4,7,5,7],7:[7,1,1,2,2],8:[7,5,7,5,7],9:[7,5,7,1,6],' ':[0,0,0,0,0],'.':[0,0,0,0,2]};
  function small(g, s, x, y, c) {
    for (const ch of norm(s)) { const gl = F3[ch] || F3[' ']; for (let r = 0; r < 5; r++) for (let b = 0; b < 3; b++) if ((gl[r] >> (2 - b)) & 1) px(g, x + b, y + r, c); x += 4; }
    return x;
  }

  /* ---- the title screen: three dithered ranges over a lavender valley, a cabinet letting off smoke ---- */
  function ridge(x, seed, base, amp) {
    let h = 0;
    for (let i = 1; i <= 4; i++) h += Math.abs(Math.sin(x * 0.011 * i + seed * i * 1.7)) * amp / i;
    return base - h - hash(Math.floor(x / 3) + seed * 100) * 4;
  }
  function backdrop(g) {
    rect(g, 0, 0, 320, 200, K);
    for (let i = 0; i < 70; i++) px(g, Math.floor(hash(i) * 320), Math.floor(hash(i + 99) * 90), i % 3 ? W : C);
    const ranges = [[0.3, 118, 46, [C, 4], [M, 6]], [1.9, 140, 52, [C, 6], [M, 10]], [3.4, 158, 40, [C, 9], [M, 14]]];
    for (const [seed, base, amp, sh, lit] of ranges) {
      for (let x = 0; x < 320; x++) {
        const top = Math.round(ridge(x, seed, base, amp)), slope = ridge(x + 1, seed, base, amp) - ridge(x - 1, seed, base, amp);
        for (let y = top; y < 172; y++) {
          const litSide = slope > 0, [c, lv] = litSide ? lit : sh;
          const level = Math.max(0, Math.round(lv - (y - top) / 4 + (hash(x * 7 + y) - .5) * 3));
          px(g, x, y, y === top ? (litSide ? M : C) : BAYER[y & 3][x & 3] < level ? c : K);
        }
      }
    }
    dith(g, 0, 172, 320, 8, K, M, 7); dith(g, 0, 180, 320, 20, M, W, 5);
  }
  const bd = document.createElement('canvas'); bd.width = 320; bd.height = 200; let bdReady = false;
  function cabinet(g, cx, by) {
    rect(g, cx - 9, by - 34, 18, 34, W); rect(g, cx - 7, by - 31, 14, 6, M);
    rect(g, cx - 6, by - 23, 12, 9, K); dith(g, cx - 5, by - 22, 10, 7, K, C, 6);
    rect(g, cx - 9, by - 13, 18, 2, M); px(g, cx - 4, by - 15, M); px(g, cx + 2, by - 15, C); px(g, cx + 5, by - 15, C);
    rect(g, cx - 9, by - 34, 1, 34, M); rect(g, cx + 8, by - 34, 1, 34, C);
  }
  function title(g, t, sub, blink) {
    if (!bdReady) { backdrop(bd.getContext('2d')); bdReady = true; }
    g.drawImage(bd, 0, 0);
    for (let i = 0; i < 70; i++) if (hash(i + Math.floor(t * 2)) > .9) px(g, Math.floor(hash(i) * 320), Math.floor(hash(i + 99) * 90), M);
    const cx = 160, by = 176;
    cabinet(g, cx, by);
    for (let i = 0; i < 9; i++) {
      const a = (t * 0.7 + i / 9) % 1, sx = cx + (i - 4) * 5 + Math.sin(i * 3 + t) * 3, sy = by - 2 - a * 6, r = 3 + a * 5;
      for (let yy = -r; yy <= r; yy++) for (let xx = -r; xx <= r; xx++) if (xx * xx + yy * yy <= r * r)
        px(g, Math.round(sx + xx), Math.round(sy + yy), (xx + yy) > r * .3 && BAYER[(Math.round(sy + yy)) & 3][(Math.round(sx + xx)) & 3] >= 9 ? C : W);
    }
    big(g, 'FLIPERAMA', 160, 18, 4);
    if (sub) { rect(g, Math.round(160 - tw(sub) / 2) - 4, 52, tw(sub) + 8, 11, K); textC(g, sub, 160, 54, C); }
    if (blink && Math.floor(t * 2) % 2) { rect(g, 160 - tw(blink) / 2 - 4, 184, tw(blink) + 8, 11, K); textC(g, blink, 160, 186, G); }
  }

  /* ---- the game screen: stars, a little cabinet flying, two boxed scores, the stage rail ---- */
  function planet(g, x, y, r, a, b) {
    for (let yy = -r; yy <= r; yy++) for (let xx = -r; xx <= r; xx++) if (xx * xx + yy * yy <= r * r) {
      const d = (xx * xx + yy * yy) / (r * r) + (xx + yy) / (r * 3), th = BAYER[(y + yy) & 3][(x + xx) & 3];
      px(g, x + xx, y + yy, d > .55 ? (th < 8 ? a : K) : (th < 11 ? b : a));
    }
  }
  function box(g, x, y, w, h, n) {
    rect(g, x, y, w, h, K); rect(g, x, y, w, 1, M); rect(g, x, y + h - 1, w, 1, M); rect(g, x, y, 1, h, M); rect(g, x + w - 1, y, 1, h, M);
    rect(g, x + 1, y + 1, w - 2, 1, W);
    const s = String(n); text(g, s, x + w - 4 - tw(s, 2), y + 3, W, 2);
  }
  const STAGES = ['PULSO', 'ONDA', 'RUIDO', 'FM', 'PWM', 'ARPEJO'];
  /* stage: the cabinet playing (0..5) or -1, and how far through its loop (0..1) */
  function game(g, t, stage, p, s1, s2) {
    rect(g, 0, 0, 320, 200, K);
    for (let i = 0; i < 90; i++) {
      const sp = 6 + (i % 5) * 7, x = Math.floor(hash(i) * 320), y = Math.floor((hash(i + 40) * 150 + t * sp) % 150);
      const c = i % 4 === 0 ? M : i % 3 === 0 ? C : W;
      px(g, x, y, c); if (i % 11 === 0) { px(g, x - 1, y, c); px(g, x + 1, y, c); px(g, x, y - 1, c); px(g, x, y + 1, c); }
    }
    const x = 160 + Math.round(Math.sin(t * 1.3) * 40), y = 86 + Math.round(Math.sin(t * 2.1) * 10);
    rect(g, x - 5, y - 8, 10, 16, W); rect(g, x - 3, y - 6, 6, 4, K); dith(g, x - 2, y - 5, 4, 2, K, C, 8); px(g, x - 2, y + 1, M); px(g, x + 1, y + 1, C);
    for (let j = 0; j < 4; j++) if (hash(j + Math.floor(t * 12)) > .3) px(g, x - 2 + j, y + 9 + Math.floor(hash(j * 3 + Math.floor(t * 12)) * 3), j % 2 ? M : C);
    if (stage < 0 && Math.floor(t * 2) % 2) { const s = 'INSERT COIN'; rect(g, 160 - tw(s) / 2 - 4, 118, tw(s) + 8, 11, K); textC(g, s, 160, 120, G); }
    box(g, 20, 150, 72, 18, s1); box(g, 228, 150, 72, 18, s2);
    small(g, '1UP', 20, 170, G); small(g, 'HI', 228, 170, C);
    const y0 = 188; rect(g, 14, y0, 292, 1, W);
    for (let i = 0; i <= 72; i++) rect(g, 14 + i * 4, y0 - (i % 12 === 0 ? 3 : 1), 1, i % 12 === 0 ? 7 : 3, i % 12 === 0 ? M : C);
    STAGES.forEach((s, i) => small(g, s, 14 + i * 48 + 6, y0 - 9, i === stage ? W : i % 2 ? C : M));
    planet(g, 8, y0, 6, C, W); planet(g, 312, y0, 5, M, W);
    const mx = stage < 0 ? 14 + Math.round(((t / 24) % 1) * 292) : 14 + Math.round((stage + p) * 48);
    rect(g, mx - 1, y0 - 4, 3, 9, W); px(g, mx, y0 - 5, M);
  }

  /* ---- colour to CGA: every two-colour mix at four levels; nearest by weighted RGB, then the Bayer threshold ---- */
  const MIX = [];
  for (let a = 0; a < 4; a++) for (let b = a; b < 4; b++) for (const lv of a === b ? [0] : [4, 8, 12]) {
    const f = lv / 16; MIX.push({ rgb: PAL[a].map((v, i) => v * (1 - f) + PAL[b][i] * f), a, b, lv });
  }
  function toCGA(src, dst) {
    const w = src.width, h = src.height;
    const s = src.getContext('2d').getImageData(0, 0, w, h), d = dst.getContext('2d'), o = d.createImageData(w, h);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const i = (y * w + x) * 4, r = s.data[i], gg = s.data[i + 1], b = s.data[i + 2];
      let best = MIX[0], bdist = 1e9;
      for (const m of MIX) { const dr = r - m.rgb[0], dg = gg - m.rgb[1], db = b - m.rgb[2], dd = dr * dr * .3 + dg * dg * .59 + db * db * .11; if (dd < bdist) { bdist = dd; best = m; } }
      const c = PAL[BAYER[y & 3][x & 3] < best.lv ? best.b : best.a];
      o.data[i] = c[0]; o.data[i + 1] = c[1]; o.data[i + 2] = c[2]; o.data[i + 3] = 255;
    }
    d.putImageData(o, 0, 0);
  }
  return { PAL, HEX, K, C, M, W, G, px, rect, dith, text, textC, tw, big, small, box, planet, title, game, toCGA, STAGES, norm };
})();
