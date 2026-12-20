// Decoder for Tiberian Dawn SHP files (unit and infantry graphics).
//
// Header: u16 frames, u16 x, u16 y, u16 width, u16 height, u16 largestFrame, u16 flags.
// Then frames+2 offset records of 8 bytes: u32 (offset | format << 24), u32 (refOffset | refFormat << 24).
// Formats: 0x80 = LCW (format80) full frame,
//          0x40 = XOR delta (format40) against the frame stored at refOffset,
//          0x20 = XOR delta against the previous frame.

export interface Shp {
  width: number;
  height: number;
  frames: Uint8Array[];
}

/** LCW / format80 decompression with absolute back-references. */
export function lcwDecode(src: Buffer, start: number, outSize: number): Uint8Array {
  const out = new Uint8Array(outSize);
  let sp = start;
  let dp = 0;
  while (sp < src.length && dp < outSize) {
    const cmd = src[sp++];
    if ((cmd & 0x80) === 0) {
      // 0cccpppp pppppppp: copy count from relative position back.
      const count = ((cmd & 0x70) >> 4) + 3;
      const rel = ((cmd & 0x0f) << 8) | src[sp++];
      let from = dp - rel;
      for (let i = 0; i < count && dp < outSize; i++) out[dp++] = out[from++];
    } else if ((cmd & 0x40) === 0) {
      // 10cccccc: literal bytes, count 0 terminates.
      const count = cmd & 0x3f;
      if (count === 0) break;
      for (let i = 0; i < count && dp < outSize; i++) out[dp++] = src[sp++];
    } else if (cmd === 0xfe) {
      const count = src.readUInt16LE(sp);
      const value = src[sp + 2];
      sp += 3;
      for (let i = 0; i < count && dp < outSize; i++) out[dp++] = value;
    } else if (cmd === 0xff) {
      const count = src.readUInt16LE(sp);
      let from = src.readUInt16LE(sp + 2);
      sp += 4;
      for (let i = 0; i < count && dp < outSize; i++) out[dp++] = out[from++];
    } else {
      const count = (cmd & 0x3f) + 3;
      let from = src.readUInt16LE(sp);
      sp += 2;
      for (let i = 0; i < count && dp < outSize; i++) out[dp++] = out[from++];
    }
  }
  return out;
}

/** XOR delta / format40, applied in place on a copy of the base frame. */
export function xorDeltaApply(src: Buffer, start: number, dest: Uint8Array): void {
  let sp = start;
  let dp = 0;
  while (sp < src.length) {
    const cmd = src[sp++];
    if ((cmd & 0x80) === 0) {
      if (cmd === 0) {
        const count = src[sp++];
        const value = src[sp++];
        for (let i = 0; i < count; i++) dest[dp++] ^= value;
      } else {
        for (let i = 0; i < cmd; i++) dest[dp++] ^= src[sp++];
      }
    } else {
      const count = cmd & 0x7f;
      if (count !== 0) {
        dp += count;
        continue;
      }
      const word = src.readUInt16LE(sp);
      sp += 2;
      if (word === 0) break;
      if ((word & 0x8000) === 0) {
        dp += word;
      } else if ((word & 0x4000) === 0) {
        const n = word & 0x3fff;
        for (let i = 0; i < n; i++) dest[dp++] ^= src[sp++];
      } else {
        const n = word & 0x3fff;
        const value = src[sp++];
        for (let i = 0; i < n; i++) dest[dp++] ^= value;
      }
    }
  }
}

export function decodeShp(buf: Buffer): Shp {
  const count = buf.readUInt16LE(0);
  const width = buf.readUInt16LE(6);
  const height = buf.readUInt16LE(8);
  const size = width * height;
  const recs: { offset: number; format: number; ref: number }[] = [];
  for (let i = 0; i < count; i++) {
    const a = buf.readUInt32LE(14 + i * 8);
    const b = buf.readUInt32LE(14 + i * 8 + 4);
    recs.push({ offset: a & 0xffffff, format: a >>> 24, ref: b & 0xffffff });
  }
  const byOffset = new Map<number, number>();
  recs.forEach((r, i) => byOffset.set(r.offset, i));

  const frames: Uint8Array[] = [];
  for (let i = 0; i < count; i++) {
    const r = recs[i];
    if (r.format & 0x80) {
      frames.push(lcwDecode(buf, r.offset, size));
    } else {
      let base: Uint8Array | undefined;
      if (r.format & 0x40) {
        const bi = byOffset.get(r.ref);
        base = bi !== undefined ? frames[bi] : undefined;
      } else {
        base = frames[i - 1];
      }
      const f = base ? new Uint8Array(base) : new Uint8Array(size);
      xorDeltaApply(buf, r.offset, f);
      frames.push(f);
    }
  }
  return { width, height, frames };
}
