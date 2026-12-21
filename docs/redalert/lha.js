/*
 * Writes LHA archives in the browser: level-2 headers and stored (-lh0-) entries, which any
 * LhA on the Amiga can unpack. The data is not compressed: the MIX files and videos hardly
 * shrink anyway, and a stored entry lets the archive refer to the input file without a copy.
 * Entries made elsewhere (base.lha, compressed by the build) can be put in front of them.
 *
 * Header layout (as LHa for UNIX 1.14i writes it with -c2z):
 *   0  u16 header size        2  "-lh0-"        7  u32 packed size     11  u32 size
 *  15  u32 time (Unix)       19  0x20          20  2 (level)          21  u16 CRC of the data
 *  23  OS id                 24  u16 size of the first extended header
 * then extended headers [type, data, u16 size of the next], ending with size 0:
 *   0x00 the header's own CRC, 0x01 the file name, 0x02 the directory (0xFF after each part).
 */

const table = new Uint16Array(256);
for (let i = 0; i < 256; i++) {
  let c = i;
  for (let k = 0; k < 8; k++) c = c & 1 ? (c >>> 1) ^ 0xa001 : c >>> 1;
  table[i] = c;
}

/** CRC-16 (the LHA one, CRC-16/ARC), continued from crc. */
export function crc16(crc, bytes) {
  for (let i = 0; i < bytes.length; i++) crc = (crc >>> 8) ^ table[(crc ^ bytes[i]) & 0xff];
  return crc;
}

/** The CRC of a Blob, read in pieces; progress(bytesDone) after each piece. */
export async function crc16Blob(blob, progress) {
  const step = 16 << 20;
  let crc = 0;
  for (let at = 0; at < blob.size; at += step) {
    const bytes = new Uint8Array(await blob.slice(at, at + step).arrayBuffer());
    crc = crc16(crc, bytes);
    progress?.(Math.min(at + step, blob.size));
  }
  return crc;
}

const ascii = (s) => Uint8Array.from(s, (ch) => {
  const c = ch.charCodeAt(0);
  if (c > 0x7e || c < 0x20) throw new Error(`not a plain ASCII name: ${s}`);
  return c;
});

/**
 * The header of a stored entry. path is "DRAWER/SUB/name"; size and crc are the data's;
 * time is a Date.
 */
export function storedHeader(path, size, crc, time) {
  const parts = path.split("/");
  const name = ascii(parts.pop());
  const dir = parts.length ? ascii(parts.map((p) => p + "/").join("")) : null;
  if (dir) dir.forEach((c, i) => { if (c === 0x2f) dir[i] = 0xff; });

  const ext = [[0x00, new Uint8Array(2)], [0x01, name]];
  if (dir) ext.push([0x02, dir]);
  let len = 24 + 2 + ext.reduce((n, [, d]) => n + 1 + d.length + 2, 0);
  const pad = (len & 0xff) === 0 ? 1 : 0; // a size of 256·n is avoided, as LHa does
  len += pad;

  const h = new Uint8Array(len);
  const v = new DataView(h.buffer);
  v.setUint16(0, len, true);
  h.set(ascii("-lh0-"), 2);
  v.setUint32(7, size, true);
  v.setUint32(11, size, true);
  v.setUint32(15, Math.floor(time.getTime() / 1000), true);
  h[19] = 0x20;
  h[20] = 2;
  v.setUint16(21, crc, true);
  h[23] = 0x41; // 'A', Amiga
  let at = 24;
  for (const [type, data] of ext) {
    v.setUint16(at, 1 + data.length + 2, true);
    h[at + 2] = type;
    h.set(data, at + 3);
    at += 3 + data.length;
  }
  v.setUint16(at, 0, true); // no more extended headers
  v.setUint16(24 + 2 + 1, crc16(0, h), true); // the header CRC, computed with the field 0
  return h;
}

/** The end of an archive. */
export const end = new Uint8Array([0]);
