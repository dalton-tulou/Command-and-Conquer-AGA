// Row-pair blending for the 640x256 AGA display.
//
// The blend table maps an ordered pair of palette indices (upper row, lower row) to the
// palette index that best matches their average. Rules (same as the prototype's C++):
//  - Cycling colors (water 32-38) and the pulsing color 255 change RGB at run time:
//    never a result, and a pair that contains one keeps it.
//  - House remap colors (176-191) are recolored per house when drawn: a pair with
//    one remap color keeps it; two remap colors blend within the remap range only.

export type Palette = Uint8Array; // 768 bytes, 8-bit RGB

export const SHADOW_INDEX = 4;
export const REMAP_FIRST = 176;
export const REMAP_LAST = 191;

export const isCycling = (c: number) => (c >= 32 && c < 39) || c === 255;
export const isRemap = (c: number) => c >= REMAP_FIRST && c <= REMAP_LAST;

function nearest(pal: Palette, r: number, g: number, b: number, candidates: (i: number) => boolean): number {
  let best = 0;
  let bestD = Infinity;
  for (let i = 0; i < 256; i++) {
    if (!candidates(i)) continue;
    const dr = pal[i * 3] - r;
    const dg = pal[i * 3 + 1] - g;
    const db = pal[i * 3 + 2] - b;
    const d = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
    if (d < bestD) {
      bestD = d;
      best = i;
    }
  }
  return best;
}

/** 64 KB table indexed by (upper << 8) | lower. */
export function buildBlendTable(pal: Palette): Uint8Array {
  const lut = new Uint8Array(65536);
  const plain = (i: number) => !isCycling(i);
  for (let a = 0; a < 256; a++) {
    lut[(a << 8) | a] = a;
    for (let b = a + 1; b < 256; b++) {
      let r: number;
      if (isCycling(a)) r = a;
      else if (isCycling(b)) r = b;
      else if (isRemap(a) && !isRemap(b)) r = a;
      else if (isRemap(b) && !isRemap(a)) r = b;
      else {
        const tr = (pal[a * 3] + pal[b * 3]) / 2;
        const tg = (pal[a * 3 + 1] + pal[b * 3 + 1]) / 2;
        const tb = (pal[a * 3 + 2] + pal[b * 3 + 2]) / 2;
        r = isRemap(a) ? nearest(pal, tr, tg, tb, isRemap) : nearest(pal, tr, tg, tb, plain);
      }
      lut[(a << 8) | b] = r;
      lut[(b << 8) | a] = r;
    }
  }
  return lut;
}

/** Shadow table: background index -> darkened index (approximation of the game's shade table). */
export function buildShadowTable(pal: Palette, factor = 0.5): Uint8Array {
  const t = new Uint8Array(256);
  for (let i = 0; i < 256; i++) {
    t[i] = isCycling(i)
      ? i
      : nearest(pal, pal[i * 3] * factor, pal[i * 3 + 1] * factor, pal[i * 3 + 2] * factor, (c) => !isCycling(c));
  }
  return t;
}

/** A shape pre-blended for one row parity. Pixel values: 0 transparent, SHADOW_INDEX shadow, else color. */
export interface HalfShape {
  width: number;
  height: number; // rows in the 256-line image
  pixels: Uint8Array;
}

export type EdgeRule = "keep" | "drop";

/**
 * Pre-blends a full-height shape frame for a given parity.
 * parity 0: rows (0,1), (2,3), ...   parity 1: rows (-1,0), (1,2), ... (row -1 is transparent).
 * Edge rule decides a pair with one opaque and one transparent row: keep the opaque pixel or drop it.
 */
export function halveShape(
  frame: Uint8Array,
  width: number,
  height: number,
  parity: 0 | 1,
  lut: Uint8Array,
  edge: EdgeRule,
): HalfShape {
  const outH = Math.floor((height + parity + 1) / 2);
  const out = new Uint8Array(width * outH);
  const at = (x: number, y: number) => (y < 0 || y >= height ? 0 : frame[y * width + x]);
  for (let oy = 0; oy < outH; oy++) {
    const y0 = oy * 2 - parity;
    for (let x = 0; x < width; x++) {
      const a = at(x, y0);
      const b = at(x, y0 + 1);
      let r: number;
      const aT = a === 0, bT = b === 0;
      const aS = a === SHADOW_INDEX, bS = b === SHADOW_INDEX;
      if (aT && bT) r = 0;
      else if (aT || bT) {
        // One row is see-through: the background below is unknown.
        r = edge === "keep" ? (aT ? b : a) : 0;
      } else if (aS && bS) r = SHADOW_INDEX;
      else if (aS) r = b; // shadow + color: the color wins
      else if (bS) r = a;
      else r = lut[(a << 8) | b];
      out[oy * width + x] = r;
    }
  }
  return { width, height: outH, pixels: out };
}
