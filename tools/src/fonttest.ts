// Compares ways to show Tiberian Dawn's fonts on the 640x256 AGA display, where every
// pair of the game's 512 logical rows becomes one screen row.
//
// For each font (as the game uses it) the same text is drawn with:
//   original   - 640x400 as on the PC (reference, square pixels)
//   A          - composed over the background, then every row pair blended (variant A)
//   B2 keep    - row pairs of the text blended with the "keep" rule (B2 today), even row
//   B2 keep, odd row - the same text one row lower
//   upper row  - only the upper row of every pair
//   best rows  - per glyph, the half-height version that best matches both rows
//                 (dynamic programming over which source rows to keep)
//   full height - unhalved: the text becomes twice as tall on the Amiga screen
// Halved versions are shown with every row doubled, as the Amiga's tall hires pixels.
//
// Usage: npx tsx src/fonttest.ts [data dir] [frame.raw for the palette] [out dir]
// Defaults: ../data, ../build-amiga/b2.raw, out/fonttest. Output contains EA's fonts:
// keep it local (tools/out is git-ignored).

import { mkdirSync, readdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { MixFile } from "./mix.js";
import { buildBlendTable } from "./blend.js";
import { decodeFont, drawText, textWidth, type Font, type Glyph } from "./font.js";
import { encodePng } from "./png.js";

const [dataDir = "../data", rawPath = "../build-amiga/b2.raw", outDir = "out/fonttest"] = process.argv.slice(2);

const raw = readFileSync(rawPath);
const rawW = raw.readUInt16LE(0);
const rawH = raw.readUInt16LE(2);
const pal = new Uint8Array(raw.subarray(4 + rawW * rawH, 4 + rawW * rawH + 768));
const lut = buildBlendTable(pal);

const mixes: MixFile[] = [];
for (const f of readdirSync(dataDir).filter((n) => n.toLowerCase().endsWith(".mix"))) {
  try {
    mixes.push(new MixFile(join(dataDir, f)));
  } catch {
    // encrypted or unsupported archive: no fonts there
  }
}
function loadFont(name: string): Font {
  for (const m of mixes) {
    const b = m.get(name);
    if (b) return decodeFont(name, b);
  }
  throw new Error(`${name} not found`);
}

function nearest(r: number, g: number, b: number): number {
  let best = 1;
  let bestD = Infinity;
  for (let i = 1; i < 256; i++) {
    const d = (pal[i * 3] - r) ** 2 + (pal[i * 3 + 1] - g) ** 2 + (pal[i * 3 + 2] - b) ** 2;
    if (d < bestD) {
      bestD = d;
      best = i;
    }
  }
  return best;
}

const BLACK = nearest(0, 0, 0);
const WHITE = nearest(255, 255, 255);
const UI_BG = nearest(28, 28, 28);
const TERRAIN = nearest(70, 80, 45);
const LIGHT_GREEN = 159; // CC_LIGHT_GREEN, the menu and tab text color

// ---------------------------------------------------------------------------------------
// Samples: fonts with the colors, shadow and spacing that Fancy_Text_Print gives them.

type Shadow = "none" | "drop" | "full";
interface Sample {
  file: string;
  title: string;
  font: string;
  fore: number;
  shadow: Shadow;
  /** FontXSpacing: 1 at 640 wide, minus the font's and the shadow's adjustment. */
  xspace: number;
  bg: number;
  texts: string[];
}

const UI_TEXT = ["Options  Sidebar  Repair  Sell  Map  Ready  On Hold  $ 2000", "Construction Yard   Power Plant   Hand of Nod   Mission Accomplished"];
const ALPHABET = ["abcdefghijklmnopqrstuvwxyz   ABCDEFGHIJKLMNOPQRSTUVWXYZ", "0123456789   ail ila eae ace ooa   Insufficient funds."];

const samples: Sample[] = [
  { file: "grad6-menu", title: "GRAD6FNT, menus and buttons (no shadow)", font: "grad6fnt.fnt", fore: LIGHT_GREEN, shadow: "none", xspace: -1, bg: UI_BG, texts: [...UI_TEXT, ...ALPHABET] },
  { file: "grad6-map", title: "GRAD6FNT, tabs and text over the map (black outline)", font: "grad6fnt.fnt", fore: LIGHT_GREEN, shadow: "full", xspace: -1, bg: TERRAIN, texts: [...UI_TEXT, ...ALPHABET] },
  { file: "8fat-help", title: "8FAT, help texts and the map", font: "8fat.fnt", fore: WHITE, shadow: "none", xspace: -1, bg: UI_BG, texts: [...UI_TEXT, ...ALPHABET] },
  { file: "6point", title: "6POINT", font: "6point.fnt", fore: WHITE, shadow: "none", xspace: -1, bg: UI_BG, texts: [...UI_TEXT, ...ALPHABET] },
  { file: "8point", title: "8POINT, standardtypsnittet", font: "8point.fnt", fore: WHITE, shadow: "none", xspace: -2, bg: UI_BG, texts: [...UI_TEXT, ...ALPHABET] },
  { file: "3point", title: "3POINT, small digits and labels", font: "3point.fnt", fore: WHITE, shadow: "none", xspace: 1, bg: UI_BG, texts: ["OPTIONS SIDEBAR READY ON HOLD 0123456789", "ABCDEFGHIJKLMNOPQRSTUVWXYZ"] },
  { file: "12green", title: "12GRNGRD, the score screen", font: "12grngrd.fnt", fore: LIGHT_GREEN, shadow: "none", xspace: 0, bg: UI_BG, texts: ["Mission Accomplished   Score 1250", ...ALPHABET] },
];

function xlatFor(s: Sample): number[] {
  const x = new Array<number>(16).fill(s.fore);
  x[0] = 0;
  x[1] = s.fore;
  x[2] = s.shadow === "none" ? 0 : BLACK;
  x[3] = s.shadow === "full" ? BLACK : 0;
  return x;
}

// ---------------------------------------------------------------------------------------
// Images are palette indices; in text layers 0 means transparent.

interface Img {
  w: number;
  h: number;
  px: Uint8Array;
}
const newImg = (w: number, h: number, fill = 0): Img => ({ w, h, px: new Uint8Array(w * h).fill(fill) });

/** Text layer at full resolution, `top` transparent rows above the text. */
function textLayer(font: Font, text: string, xlat: number[], xspace: number, w: number, top: number): Img {
  const lines = text.split("\n");
  const img = newImg(w, top + lines.length * font.maxHeight + 1);
  lines.forEach((l, i) => drawText(img.px, img.w, img.h, font, l, 0, top + i * font.maxHeight, xlat, xspace));
  return img;
}

function over(layer: Img, bg: number): Img {
  const o = newImg(layer.w, layer.h);
  for (let i = 0; i < o.px.length; i++) o.px[i] = layer.px[i] || bg;
  return o;
}

/** Halves rows: f(upper, lower) for every pair. */
function halve(img: Img, f: (a: number, b: number) => number): Img {
  const o = newImg(img.w, Math.ceil(img.h / 2));
  for (let y = 0; y < o.h; y++) {
    for (let x = 0; x < img.w; x++) {
      const a = img.px[2 * y * img.w + x];
      const b = 2 * y + 1 < img.h ? img.px[(2 * y + 1) * img.w + x] : 0;
      o.px[y * o.w + x] = f(a, b);
    }
  }
  return o;
}

const blend = (a: number, b: number) => lut[(a << 8) | b];
const keep = (a: number, b: number) => (a && b ? blend(a, b) : a || b);

/**
 * Per glyph: keep ceil(h/2) source rows (in order) that best match each output row's
 * pair. Compares what is visible with the sample's colors (xlat), so shadow and
 * outline pixels only count when they are drawn.
 */
function bestRowsFont(font: Font, xlat: number[]): Font {
  const H = font.maxHeight;
  const M = Math.ceil(H / 2);
  const glyphs: Glyph[] = font.glyphs.map((g) => {
    const row = (r: number) => g.pixels.subarray(r * g.width, (r + 1) * g.width);
    // Cost of showing source row j for the pair (p, q): ink in the pair that is lost
    // weighs twice as much as ink that j adds.
    const cost2 = (j: number, p: number, q: number) => {
      let d = 0;
      const rj = row(j);
      const rp = row(p);
      const rq = row(Math.min(q, H - 1));
      for (let i = 0; i < g.width; i++) {
        const vj = xlat[rj[i]];
        const want = xlat[rp[i]] || xlat[rq[i]];
        if (want && vj !== want) d += 2;
        else if (!want && vj) d += 1;
      }
      return d;
    };
    // dp[r][j]: best cost with output row r taken from source row j.
    const dp: number[][] = [];
    const from: number[][] = [];
    for (let r = 0; r < M; r++) {
      dp.push(new Array(H).fill(Infinity));
      from.push(new Array(H).fill(-1));
      for (let j = r; j <= H - (M - r); j++) {
        // Small bias toward the row pair itself so empty rows stay in place.
        const cost = cost2(j, 2 * r, 2 * r + 1) + 0.01 * Math.abs(j - 2 * r - 0.5);
        if (r === 0) {
          dp[r][j] = cost;
        } else {
          for (let k = r - 1; k < j; k++) {
            if (dp[r - 1][k] + cost < dp[r][j]) {
              dp[r][j] = dp[r - 1][k] + cost;
              from[r][j] = k;
            }
          }
        }
      }
    }
    let j = dp[M - 1].indexOf(Math.min(...dp[M - 1]));
    const pixels = new Uint8Array(M * g.width);
    for (let r = M - 1; r >= 0; r--) {
      pixels.set(row(j), r * g.width);
      j = from[r][j];
    }
    return { width: g.width, pixels };
  });
  return { name: font.name + " (halv)", maxHeight: M, maxWidth: font.maxWidth, glyphs };
}

// ---------------------------------------------------------------------------------------
// View: label column + sample; each block lists display rows (square pixels).

const LABEL_W = 150;
const labelFont = loadFont("8point.fnt");
const labelXlat = [0, WHITE, 0, 0, ...new Array(12).fill(WHITE)];

interface Block {
  label: string;
  rows: Uint8Array[];
}

const asRows = (img: Img, repeat: number): Uint8Array[] => {
  const rows: Uint8Array[] = [];
  for (let y = 0; y < img.h; y++) {
    const r = img.px.subarray(y * img.w, (y + 1) * img.w);
    for (let k = 0; k < repeat; k++) rows.push(r);
  }
  return rows;
};

function renderSample(s: Sample): Img {
  const font = loadFont(s.font);
  const xlat = xlatFor(s);
  const half = bestRowsFont(font, xlat);
  const text = s.texts.join("\n");
  const w = Math.max(...s.texts.map((t) => textWidth(font, t, s.xspace))) + 4;

  const even = textLayer(font, text, xlat, s.xspace, w, 0);
  const odd = textLayer(font, text, xlat, s.xspace, w, 1);
  const halfLayer = newImg(w, s.texts.length * half.maxHeight + 1);
  s.texts.forEach((t, i) => drawText(halfLayer.px, w, halfLayer.h, half, t, 0, i * half.maxHeight, xlat, s.xspace));

  // For text with a shadow or outline: choose rows on the ink only, then draw the
  // shadow again around the halved ink (outline: all 8 neighbours, drop: down-right).
  let outlined: Img | undefined;
  if (s.shadow !== "none") {
    const ink = [0, ...xlat.slice(1)];
    ink[2] = 0;
    ink[3] = 0;
    const halfInk = bestRowsFont(font, ink);
    const layer = newImg(w, s.texts.length * halfInk.maxHeight + 2);
    s.texts.forEach((t, i) => drawText(layer.px, w, layer.h, halfInk, t, 1, i * halfInk.maxHeight + 1, ink, s.xspace));
    outlined = newImg(w, layer.h);
    outlined.px.set(layer.px);
    const nb = s.shadow === "full" ? [[-1, -1], [0, -1], [1, -1], [-1, 0], [1, 0], [-1, 1], [0, 1], [1, 1]] : [[1, 1]];
    for (let y = 0; y < layer.h; y++) {
      for (let x = 0; x < w; x++) {
        if (!layer.px[y * w + x]) continue;
        for (const [dx, dy] of nb) {
          const xx = x + dx;
          const yy = y + dy;
          if (xx >= 0 && xx < w && yy >= 0 && yy < layer.h && !layer.px[yy * w + xx]) outlined.px[yy * w + xx] = BLACK;
        }
      }
    }
  }

  const blocks: Block[] = [
    { label: "original 640x400", rows: asRows(over(even, s.bg), 1) },
    { label: "A: radpar blandas", rows: asRows(halve(over(even, s.bg), blend), 2) },
    { label: "B2 keep (today)", rows: asRows(over(halve(even, keep), s.bg), 2) },
    { label: "B2 keep, odd row", rows: asRows(over(halve(odd, keep), s.bg), 2) },
    { label: "upper row only", rows: asRows(over(halve(even, (a) => a), s.bg), 2) },
    { label: "best rows per glyph", rows: asRows(over(halfLayer, s.bg), 2) },
    ...(outlined ? [{ label: "best + new outline", rows: asRows(over(outlined, s.bg), 2) }] : []),
    { label: "full height (double)", rows: asRows(over(even, s.bg), 2) },
  ];

  const titleH = labelFont.maxHeight + 6;
  const gap = 6;
  const W = LABEL_W + w;
  const H = titleH + blocks.reduce((n, b) => n + Math.max(b.rows.length, labelFont.maxHeight) + gap, 0);
  const view = newImg(W, H, BLACK);
  drawText(view.px, W, H, labelFont, s.title, 2, 2, labelXlat, -1);
  let y = titleH;
  for (const b of blocks) {
    drawText(view.px, W, H, labelFont, b.label, 2, y, labelXlat, -1);
    b.rows.forEach((r, i) => view.px.set(r, (y + i) * W + LABEL_W));
    y += Math.max(b.rows.length, labelFont.maxHeight) + gap;
  }
  return view;
}

function writeView(img: Img, path: string, scale: number) {
  const W = img.w * scale;
  const H = img.h * scale;
  const rgb = new Uint8Array(W * H * 3);
  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      const c = img.px[Math.floor(y / scale) * img.w + Math.floor(x / scale)];
      rgb.set(pal.subarray(c * 3, c * 3 + 3), (y * W + x) * 3);
    }
  }
  writeFileSync(path, encodePng(W, H, rgb));
}

mkdirSync(outDir, { recursive: true });
for (const s of samples) {
  const path = join(outDir, `${s.file}.png`);
  writeView(renderSample(s), path, 2);
  console.log(path);
}
