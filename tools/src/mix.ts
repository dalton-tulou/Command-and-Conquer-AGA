// Reader for Tiberian Dawn MIX archives (unencrypted).
//
// Layout: [u16 count][u32 dataSize] then `count` entries of [u32 id][u32 offset][u32 size],
// followed by the data block. Some later archives start with u16 0 and a u16 flags word
// before the classic header; encrypted archives (flag 0x2) are not supported.

import { readFileSync } from "node:fs";

export interface MixEntry {
  id: number;
  offset: number;
  size: number;
}

/** Westwood TD filename id: rotate-left-by-one and add, over 4-byte little-endian chunks. */
export function tdFileId(name: string): number {
  const bytes = Buffer.from(name.toUpperCase(), "ascii");
  let crc = 0;
  for (let i = 0; i < bytes.length; i += 4) {
    let v = 0;
    for (let j = 0; j < 4; j++) {
      const b = i + j < bytes.length ? bytes[i + j] : 0;
      v |= b << (8 * j);
    }
    crc = (((crc << 1) | (crc >>> 31)) + (v >>> 0)) >>> 0;
  }
  return crc >>> 0;
}

export class MixFile {
  readonly entries = new Map<number, MixEntry>();
  private readonly data: Buffer;
  private readonly dataStart: number;

  constructor(path: string) {
    this.data = readFileSync(path);
    let pos = 0;
    let count = this.data.readUInt16LE(pos);
    if (count === 0) {
      const flags = this.data.readUInt16LE(2);
      if (flags & 0x2) {
        throw new Error(`${path}: encrypted MIX is not supported`);
      }
      pos = 4;
      count = this.data.readUInt16LE(pos);
    }
    pos += 2;
    pos += 4; // data size
    for (let i = 0; i < count; i++) {
      const id = this.data.readUInt32LE(pos);
      const offset = this.data.readUInt32LE(pos + 4);
      const size = this.data.readUInt32LE(pos + 8);
      this.entries.set(id, { id, offset, size });
      pos += 12;
    }
    this.dataStart = pos;
  }

  get(name: string): Buffer | undefined {
    const e = this.entries.get(tdFileId(name));
    if (!e) return undefined;
    const start = this.dataStart + e.offset;
    return this.data.subarray(start, start + e.size);
  }
}

/** Looks a file up in several archives, first match wins. */
export function findInMixes(mixes: MixFile[], name: string): Buffer | undefined {
  for (const m of mixes) {
    const b = m.get(name);
    if (b) return b;
  }
  return undefined;
}
