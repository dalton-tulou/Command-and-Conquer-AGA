/*
 * Lists or unpacks a Red Alert MIX archive, also an encrypted one such as MAIN.MIX
 * (web/install/ramix.js does the reading, as on the installer page).
 *
 *   npx tsx src/ramix.ts list <file.mix>
 *   npx tsx src/ramix.ts extract <file.mix> <outdir> [NAME ...]   (default: every known name)
 */
import { closeSync, mkdirSync, openSync, readSync, writeSync } from "node:fs";
import { join } from "node:path";
// @ts-ignore: plain JavaScript shared with the page
import { fileId, readMixHeader } from "../../web/install/ramix.js";

/** Names known in Red Alert's REDALERT.MIX and the discs' MAIN.MIX. */
export const KNOWN_NAMES = [
  "CONQUER.MIX", "GENERAL.MIX", "MOVIES1.MIX", "MOVIES2.MIX", "SCORES.MIX", "SOUNDS.MIX",
  "SPEECH.MIX", "RUSSIAN.MIX", "ALLIES.MIX", "INTERIOR.MIX", "SNOW.MIX", "TEMPERAT.MIX",
  "LORES.MIX", "HIRES.MIX", "NCHIRES.MIX", "LOCAL.MIX", "EDHI.MIX", "EDLO.MIX", "EDITOR.MIX",
];

export interface MixEntry { id: number; offset: number; size: number }
export interface MixHeader { encrypted: boolean; dataSize: number; dataStart: number; entries: MixEntry[] }

/** The header of a MIX file on disk. */
export async function readMixFile(path: string): Promise<MixHeader> {
  const fd = openSync(path, "r");
  try {
    return await readMixHeader((pos: number, len: number) => {
      const b = Buffer.alloc(len);
      readSync(fd, b, 0, len, pos);
      return b;
    });
  } finally {
    closeSync(fd);
  }
}

export const nameOf = (id: number) => KNOWN_NAMES.find((n) => fileId(n) === id) ?? `?${id.toString(16).padStart(8, "0")}`;

async function main() {
  const [cmd, file, outdir, ...names] = process.argv.slice(2);
  if ((cmd !== "list" && cmd !== "extract") || !file || (cmd === "extract" && !outdir)) {
    console.error("usage: ramix.ts list <file.mix> | extract <file.mix> <outdir> [NAME ...]");
    process.exit(1);
  }
  const h = await readMixFile(file);
  if (cmd === "list") {
    console.log(`encrypted=${h.encrypted} entries=${h.entries.length} dataSize=${h.dataSize} dataStart=${h.dataStart}`);
    for (const e of [...h.entries].sort((a, b) => a.offset - b.offset)) {
      console.log(`${nameOf(e.id).padEnd(14)} offset ${String(e.offset).padStart(10)} size ${String(e.size).padStart(10)}`);
    }
    return;
  }
  mkdirSync(outdir, { recursive: true });
  const fd = openSync(file, "r");
  for (const name of names.length ? names.map((n) => n.toUpperCase()) : KNOWN_NAMES) {
    const e = h.entries.find((x) => x.id === fileId(name));
    if (!e) continue;
    const out = openSync(join(outdir, name), "w");
    const buf = Buffer.alloc(8 << 20);
    for (let done = 0; done < e.size; ) {
      const n = readSync(fd, buf, 0, Math.min(buf.length, e.size - done), h.dataStart + e.offset + done);
      writeSync(out, buf, 0, n);
      done += n;
    }
    closeSync(out);
    console.log(`${name} ${e.size}`);
  }
  closeSync(fd);
}

if (process.argv[1]?.endsWith("ramix.ts")) await main();
