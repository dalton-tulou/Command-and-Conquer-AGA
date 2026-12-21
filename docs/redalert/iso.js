/*
 * Reads the files of an ISO 9660 disc image (a Blob) without copying it: each file is a slice
 * of the image. Only plain ISO 9660 names are read (no Joliet), which is what the DOS discs
 * have. Raw images with 2352-byte sectors (.bin) are not read.
 */

const SECTOR = 2048;

const text = (b, at, n) => String.fromCharCode(...b.subarray(at, at + n));

/** True when the Blob starts like an ISO 9660 image. */
export async function isIso(blob) {
  if (blob.size < 17 * SECTOR) return false;
  const b = new Uint8Array(await blob.slice(16 * SECTOR, 16 * SECTOR + 6).arrayBuffer());
  return text(b, 1, 5) === "CD001";
}

/**
 * { label, files: Map("DIR/NAME.EXT" upper case → { blob, time }) } for the image.
 * Directories are read down to depth levels.
 */
export async function readIso(image, depth = 3) {
  const pvd = new Uint8Array(await image.slice(16 * SECTOR, 17 * SECTOR).arrayBuffer());
  if (pvd[0] !== 1 || text(pvd, 1, 5) !== "CD001") throw new Error("not an ISO 9660 disc image");
  const v = new DataView(pvd.buffer);
  const block = v.getUint16(128, true);
  const label = text(pvd, 40, 32).trim();
  const files = new Map();

  async function walk(extent, size, prefix, level) {
    const dir = new Uint8Array(await image.slice(extent * block, extent * block + size).arrayBuffer());
    const d = new DataView(dir.buffer);
    for (let at = 0; at < dir.length; ) {
      const len = dir[at];
      if (len === 0) { // records do not cross a sector: go on in the next one
        at = (Math.floor(at / SECTOR) + 1) * SECTOR;
        continue;
      }
      const start = d.getUint32(at + 2, true);
      const bytes = d.getUint32(at + 10, true);
      const flags = dir[at + 25];
      const nameLen = dir[at + 32];
      const raw = text(dir, at + 33, nameLen);
      at += len;
      if (nameLen === 1 && (raw === "\0" || raw === "\x01")) continue; // . and ..
      const name = raw.replace(/;\d+$/, "").replace(/\.$/, "").toUpperCase();
      if (flags & 2) {
        if (level < depth) await walk(start, bytes, prefix + name + "/", level + 1);
        continue;
      }
      const t = dir.subarray(at - len + 18, at - len + 25);
      const time = new Date(Date.UTC(1900 + t[0], t[1] - 1, t[2], t[3], t[4], t[5]) - (t[6] << 24 >> 24) * 15 * 60000);
      files.set(prefix + name, { blob: image.slice(start * block, start * block + bytes), time });
    }
  }

  await walk(v.getUint32(156 + 2, true), v.getUint32(156 + 10, true), "", 1);
  return { label, files };
}
