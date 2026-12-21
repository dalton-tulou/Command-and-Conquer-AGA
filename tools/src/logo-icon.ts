/**
 * Makes a Workbench icon picture of the C&C logo on the title screen (TITLE.CPS in the DOS
 * data): the round logo, scaled for hires pixels (half as wide as tall) and reduced to the 4
 * Workbench 3.x colours: the red C in the blue pen, since red is not among the four, the metal
 * and the centre in black, grey and white with error diffusion; outside the logo is pen 0.
 *
 * With --magicwb it uses the 8 MagicWB colours instead (the 4 above and medium grey, light
 * grey, beige and pink): the metal in the five greys, the gold cross in beige and pink, the C
 * in pink shaded with black; error diffusion stays within each of the three parts.
 *
 *   npx tsx src/logo-icon.ts [--magicwb] [out.png] [height] [width]
 *
 * Writes a palette PNG (default ../ref/icon/conquer-logo.png, gitignored) that
 * iconPictureFromPng reads, an enlarged preview next to it, and an .info to try on
 * Workbench. It refuses to overwrite files that already exist.
 */
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { MixFile, findInMixes } from "./mix.js";
import { lcwDecode } from "./shp.js";
import { encodePng } from "./png.js";
import { amigaIcon } from "./amiga-icon.js";
import zlib from "node:zlib";

const root = path.join(path.dirname(fileURLToPath(import.meta.url)), "../..");
const magicWB = process.argv.includes("--magicwb");
const args = process.argv.slice(2).filter((a) => a !== "--magicwb");
const out = args[0] ?? path.join(root, "ref/icon/conquer-logo.png");
const H = Number(args[1] ?? 42);
/* Optional icon width; the round logo keeps its shape and is centred, the sides background. */
const wantW = args[2] ? Number(args[2]) : undefined;

const dir = path.join(root, "data-dos");
const mixes = fs
  .readdirSync(dir)
  .filter((f) => f.endsWith(".MIX"))
  .flatMap((f) => {
    try {
      return [new MixFile(path.join(dir, f))];
    } catch {
      return [];
    }
  });
const cps = findInMixes(mixes, "TITLE.CPS");
if (!cps) throw new Error("TITLE.CPS not found in data-dos");
const palSize = cps.readUInt16LE(8);
const pal = cps.subarray(10, 10 + palSize);
const src = lcwDecode(cps, 10 + palSize, cps.readUInt32LE(4));
const rgbAt = (x: number, y: number): [number, number, number] => {
  const i = src[Math.min(199, Math.max(0, y)) * 320 + Math.min(319, Math.max(0, x))] * 3;
  const e = (v: number) => ((v & 63) << 2) | ((v & 63) >> 4);
  return [e(pal[i]), e(pal[i + 1]), e(pal[i + 2])];
};

/* The logo's ellipse on the 320x200 title screen. */
const cx = 159.5,
  cy = 65.5,
  rx = 59,
  ry = 51;
/* VGA 320x200 pixels are 1.2 times as tall as wide; PAL hires pixels about twice as tall. */
const LW = Math.round(((2 * H * rx) / (ry * 1.2)) / 2) * 2;
const W = wantW ?? LW;
const OX = (W - LW) / 2;

const WB: [number, number, number][] = [
  [170, 170, 170],
  [0, 0, 0],
  [255, 255, 255],
  [102, 136, 187],
];
/** MagicWB: the Workbench colours, then medium grey, light grey, beige and pink. */
const MWB: [number, number, number][] = [
  ...WB,
  [123, 123, 123],
  [175, 175, 175],
  [170, 144, 124],
  [255, 169, 151],
];
const PAL = magicWB ? MWB : WB;

/** The red C: the only part drawn with the blue pen, since red is not among the four. */
const isRed = ([r, g, b]: [number, number, number]) => r > 70 && g < r * 0.45 && b < r * 0.45;
const luma = ([r, g, b]: [number, number, number]) => 0.3 * r + 0.59 * g + 0.11 * b;

/* The metal: stretched x1.7 from 25 so the dark ring reads as grey (its lightest parts clip to
 * white, which suits the ring). The gold cross: the same below the knee, but above it the light
 * part is compressed into the rest of the range instead of clipping to white. */
const KNEE_IN = 107,
  KNEE_OUT = (KNEE_IN - 25) * 1.7,
  TOP = 240;
const tone = (l: number, gold: boolean) =>
  Math.min(
    255,
    Math.max(
      0,
      !gold || l < KNEE_IN ? (l - 25) * 1.7 : KNEE_OUT + ((l - KNEE_IN) * (255 - KNEE_OUT)) / (TOP - KNEE_IN),
    ),
  );
/** The gold of the cross in the centre: orange, neither grey metal nor the red C. */
const isGold = ([r, g, b]: [number, number, number]) => r > 60 && g > r * 0.45 && g < r * 0.95 && b < r * 0.6;

const SS = 6;
const lum = new Float32Array(W * H);
const red = new Float32Array(W * H);
/* The red channel of the C's own samples: its shading. */
const redL = new Float32Array(W * H);
const gold = new Uint8Array(W * H);
const inside = new Float32Array(W * H);
for (let y = 0; y < H; y++) {
  for (let x = 0; x < W; x++) {
    let l = 0,
      rd = 0,
      gd = 0,
      rl = 0,
      inn = 0;
    for (let sy = 0; sy < SS; sy++) {
      for (let sx = 0; sx < SS; sx++) {
        const u = cx - rx + ((x - OX + (sx + 0.5) / SS) / LW) * 2 * rx;
        const v = cy - ry + ((y + (sy + 0.5) / SS) / H) * 2 * ry;
        if (((u - cx) / rx) ** 2 + ((v - cy) / ry) ** 2 <= 1) inn++;
        const c = rgbAt(Math.floor(u), Math.floor(v));
        if (isRed(c)) {
          rd++;
          rl += c[0];
        } else {
          l += luma(c);
          if (isGold(c)) gd++;
        }
      }
    }
    const i = y * W + x;
    const n = SS * SS;
    lum[i] = rd < n ? tone(l / (n - rd), gd * 2 >= n - rd) : 0;
    red[i] = rd / n;
    redL[i] = rd ? rl / rd : 0;
    gold[i] = rd < n && gd * 2 >= n - rd ? 1 : 0;
    inside[i] = inn / n;
  }
}

/* Error diffusion on lightness: the C between black and blue, the rest between black, grey
 * and white. Error does not leak into the background or across the C's edge. With MagicWB
 * each part (metal, gold, C) has its own pens, and error stays within the part. */
const LEVEL = [170, 0, 255, 0];
/** MagicWB pens of each part with the lightness each stands for. */
const MWB_METAL: [number, number][] = [
  [1, 0],
  [4, 153],
  [0, 170],
  [5, 187],
  [2, 255],
];
const MWB_GOLD: [number, number][] = [
  [1, 0],
  [6, 170],
  [7, 250],
];
const MWB_C: [number, number][] = [
  [1, 0],
  [7, 255],
];
/** The C's shading from its red: the darkest red black, bright red pink. */
const cTone = (r: number) => Math.min(255, Math.max(0, (r - 60) * 1.6));
const part = (i: number) => (red[i] >= 0.5 ? 2 : magicWB && gold[i] ? 1 : 0);
const nearest = (levels: [number, number][], v: number) =>
  levels.reduce((a, l) => (Math.abs(v - l[1]) < Math.abs(v - a[1]) ? l : a));
if (magicWB) for (let i = 0; i < W * H; i++) if (red[i] >= 0.5) lum[i] = red[i] > 0.75 ? cTone(redL[i]) : 0;
const pens = new Uint8Array(W * H);
const DIFFUSE = 0.6;
for (let y = 0; y < H; y++) {
  for (let x = 0; x < W; x++) {
    const i = y * W + x;
    if (inside[i] < 0.5) continue;
    const c = red[i] >= 0.5;
    const v = lum[i];
    let pen: number, err: number;
    if (magicWB) {
      const [p, l] = nearest(c ? MWB_C : gold[i] ? MWB_GOLD : MWB_METAL, v);
      pen = p;
      err = v - l;
    } else if (c) {
      pen = red[i] > 0.75 ? 3 : 1;
      err = 0;
    } else {
      const choices = [1, 0, 2];
      pen = choices.reduce((a, p) => (Math.abs(v - LEVEL[p]) < Math.abs(v - LEVEL[a]) ? p : a));
      err = v - LEVEL[pen];
    }
    pens[i] = pen;
    const spread = (dx: number, dy: number, w: number) => {
      const xx = x + dx,
        yy = y + dy;
      if (xx < 0 || xx >= W || yy >= H) return;
      const j = yy * W + xx;
      if (inside[j] < 0.5 || part(j) !== part(i)) return;
      lum[j] += err * w * DIFFUSE;
    };
    spread(1, 0, 7 / 16);
    spread(-1, 1, 3 / 16);
    spread(0, 1, 5 / 16);
    spread(1, 1, 1 / 16);
  }
}

/* Palette PNG (colour type 3) in the Workbench or MagicWB colours. */
function palettePng(w: number, h: number, px: Buffer): Buffer {
  const crcTable = Array.from({ length: 256 }, (_, n) => {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    return c >>> 0;
  });
  const crc = (b: Buffer) => {
    let c = 0xffffffff;
    for (const v of b) c = crcTable[(c ^ v) & 0xff] ^ (c >>> 8);
    return (c ^ 0xffffffff) >>> 0;
  };
  const chunk = (type: string, data: Buffer) => {
    const len = Buffer.alloc(4);
    len.writeUInt32BE(data.length);
    const td = Buffer.concat([Buffer.from(type, "latin1"), data]);
    const c = Buffer.alloc(4);
    c.writeUInt32BE(crc(td));
    return Buffer.concat([len, td, c]);
  };
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0);
  ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8;
  ihdr[9] = 3;
  const raw = Buffer.alloc(h * (w + 1));
  for (let y = 0; y < h; y++) px.copy(raw, y * (w + 1) + 1, y * w, y * w + w);
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk("IHDR", ihdr),
    chunk("PLTE", Buffer.from(PAL.flat())),
    chunk("IDAT", zlib.deflateSync(raw)),
    chunk("IEND", Buffer.alloc(0)),
  ]);
}

const outputs = [out, out.replace(/\.png$/, "-preview.png"), out.replace(/\.png$/, ".info")];
for (const f of outputs) if (fs.existsSync(f)) throw new Error(`${f} exists; not overwriting it`);
fs.mkdirSync(path.dirname(out), { recursive: true });
fs.writeFileSync(out, palettePng(W, H, Buffer.from(pens)));

/* Preview: each hires pixel 2 wide and 4 tall (a 4x enlargement of PAL hires), on WB grey. */
const PX = 2,
  PY = 4,
  M = 8;
const pw = W * PX + 2 * M,
  ph = H * PY + 2 * M;
const prev = new Uint8Array(pw * ph * 3);
for (let i = 0; i < pw * ph; i++) prev.set(PAL[0], i * 3);
for (let y = 0; y < H * PY; y++)
  for (let x = 0; x < W * PX; x++)
    prev.set(PAL[pens[Math.floor(y / PY) * W + Math.floor(x / PX)]], ((y + M) * pw + x + M) * 3);
fs.writeFileSync(out.replace(/\.png$/, "-preview.png"), encodePng(pw, ph, prev));

fs.writeFileSync(
  out.replace(/\.png$/, ".info"),
  amigaIcon({
    type: "tool",
    picture: { width: W, height: H, pixels: pens },
    toolTypes: ["DISPLAY=PAL", "(DISPLAY=NTSC)"],
  }),
);
console.log(`${W}x${H} -> ${out}`);
