/*
 * Red Alert's MIX archives, also the encrypted ones (MAIN.MIX, REDALERT.MIX): reads the
 * header, so that the archives inside can be taken out as they are. Used by the installer
 * page (MAIN.MIX split into its parts) and by tools/src/ramix.ts.
 *
 * An encrypted archive starts with u16 0 and u16 flags (2 = encrypted, 1 = digest), then
 * 80 bytes holding the Blowfish key, RSA-encrypted with Westwood's public key
 * (redalert/const.cpp), then the Blowfish-encrypted header ([u16 count][u32 size] and
 * `count` entries of [u32 id][u32 offset][u32 size]) padded to 8 bytes, then the data.
 * As common/pk.cpp, pkstraw.cpp and blowfish.cpp.
 */
import { P_INIT, S_INIT } from "./blowfish-tables.js";

const PUBLIC_KEY = "AihRvNoIbTn85FZRYNZRcT+i6KpU+maCsEqr3Q5q+LDB5tH7Tz2qQ38V";
const FAST_EXPONENT = 65537n;
const BLOWFISH_KEY_SIZE = 56;

/** Westwood's file name id: rotate left by one and add, over 4-byte little-endian chunks. */
export function fileId(name) {
  const bytes = new TextEncoder().encode(name.toUpperCase());
  let crc = 0;
  for (let i = 0; i < bytes.length; i += 4) {
    let v = 0;
    for (let j = 0; j < 4; j++) v |= (bytes[i + j] ?? 0) << (8 * j);
    crc = (((crc << 1) | (crc >>> 31)) + (v >>> 0)) >>> 0;
  }
  return crc;
}

/** A DER integer (tag 2, length, big-endian bytes). */
function derInteger(der) {
  if (der[0] !== 2) throw new Error("not a DER integer");
  let len = der[1];
  let pos = 2;
  if (len & 0x80) {
    const n = len & 0x7f;
    len = 0;
    for (let i = 0; i < n; i++) len = (len << 8) | der[pos++];
  }
  let v = 0n;
  for (let i = 0; i < len; i++) v = (v << 8n) | BigInt(der[pos + i]);
  return v;
}

function modPow(base, exp, mod) {
  let r = 1n;
  base %= mod;
  while (exp > 0n) {
    if (exp & 1n) r = (r * base) % mod;
    base = (base * base) % mod;
    exp >>= 1n;
  }
  return r;
}

const modulus = derInteger(Uint8Array.from(atob(PUBLIC_KEY), (c) => c.charCodeAt(0)));
const bitPrecision = modulus.toString(2).length - 1;
const plainBlock = Math.floor((bitPrecision - 1) / 8);
const cryptBlock = plainBlock + 1;
const encryptedKeyLength = Math.ceil(BLOWFISH_KEY_SIZE / plainBlock) * cryptBlock;

/** RSA-decrypts the key blocks into the Blowfish key (PKey::Decrypt), little-endian numbers. */
function decryptKey(src) {
  const out = [];
  for (let p = 0; p + cryptBlock <= src.length; p += cryptBlock) {
    let v = 0n;
    for (let i = p + cryptBlock - 1; i >= p; i--) v = (v << 8n) | BigInt(src[i]);
    v = modPow(v, FAST_EXPONENT, modulus);
    for (let i = 0; i < plainBlock; i++, v >>= 8n) out.push(Number(v & 0xffn));
  }
  return Uint8Array.from(out.slice(0, BLOWFISH_KEY_SIZE));
}

/** Standard Blowfish with big-endian halves, as BlowfishEngine; only decryption is needed. */
class Blowfish {
  constructor(key) {
    this.p = Uint32Array.from(P_INIT);
    this.s = Uint32Array.from(S_INIT);
    let j = 0;
    for (let i = 0; i < 18; i++) {
      let d = 0;
      for (let k = 0; k < 4; k++) d = ((d << 8) | key[j++ % key.length]) >>> 0;
      this.p[i] ^= d;
    }
    const lr = [0, 0];
    for (let i = 0; i < 18; i += 2) {
      this.encrypt(lr);
      [this.p[i], this.p[i + 1]] = lr;
    }
    for (let i = 0; i < 1024; i += 2) {
      this.encrypt(lr);
      [this.s[i], this.s[i + 1]] = lr;
    }
  }

  f(x) {
    const s = this.s;
    return (((s[x >>> 24] + s[256 + ((x >>> 16) & 0xff)]) ^ s[512 + ((x >>> 8) & 0xff)]) + s[768 + (x & 0xff)]) >>> 0;
  }

  encrypt(lr) {
    let [l, r] = lr;
    for (let i = 0; i < 16; i += 2) {
      l = (l ^ this.p[i]) >>> 0;
      r = (r ^ this.f(l)) >>> 0;
      r = (r ^ this.p[i + 1]) >>> 0;
      l = (l ^ this.f(r)) >>> 0;
    }
    lr[0] = (r ^ this.p[17]) >>> 0;
    lr[1] = (l ^ this.p[16]) >>> 0;
  }

  /** Decrypts whole 8-byte blocks in place. */
  decrypt(buf) {
    const dv = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
    for (let o = 0; o + 8 <= buf.length; o += 8) {
      let l = dv.getUint32(o);
      let r = dv.getUint32(o + 4);
      for (let i = 17; i > 1; i -= 2) {
        l = (l ^ this.p[i]) >>> 0;
        r = (r ^ this.f(l)) >>> 0;
        r = (r ^ this.p[i - 1]) >>> 0;
        l = (l ^ this.f(r)) >>> 0;
      }
      dv.setUint32(o, (r ^ this.p[0]) >>> 0);
      dv.setUint32(o + 4, (l ^ this.p[1]) >>> 0);
    }
  }
}

/**
 * Reads a MIX header through `read(pos, len)`, which gives (a promise of) a Uint8Array:
 * { encrypted, dataSize, dataStart, entries: [{ id, offset, size }] }, offsets from dataStart.
 */
export async function readMixHeader(read) {
  const get = async (pos, len) => Uint8Array.from(await read(pos, len));
  const le16 = (b, o) => b[o] | (b[o + 1] << 8);
  const le32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
  const first = await get(0, 4);
  const extended = le16(first, 0) === 0;
  const encrypted = extended && (le16(first, 2) & 2) !== 0;
  let pos = extended ? 4 : 0;
  let header;
  if (encrypted) {
    const bf = new Blowfish(decryptKey(await get(pos, encryptedKeyLength)));
    pos += encryptedKeyLength;
    const head = await get(pos, 8);
    bf.decrypt(head);
    const padded = Math.ceil((6 + 12 * le16(head, 0)) / 8) * 8;
    header = await get(pos, padded);
    bf.decrypt(header);
    pos += padded;
  } else {
    const count = le16(await get(pos, 2), 0);
    header = await get(pos, 6 + 12 * count);
    pos += 6 + 12 * count;
  }
  const entries = [];
  for (let i = 0, count = le16(header, 0); i < count; i++) {
    const o = 6 + 12 * i;
    entries.push({ id: le32(header, o), offset: le32(header, o + 4), size: le32(header, o + 8) });
  }
  return { encrypted, dataSize: le32(header, 2), dataStart: pos, entries };
}

/** The archives in a MIX as Blobs (slices of `blob`, nothing is copied), by name. */
export async function mixParts(blob, names) {
  const read = async (pos, len) => new Uint8Array(await blob.slice(pos, pos + len).arrayBuffer());
  const h = await readMixHeader(read);
  const parts = new Map();
  for (const name of names) {
    const e = h.entries.find((x) => x.id === fileId(name));
    if (e) parts.set(name, blob.slice(h.dataStart + e.offset, h.dataStart + e.offset + e.size));
  }
  return parts;
}
