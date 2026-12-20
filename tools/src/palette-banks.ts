// Overview of the game palettes in 16-colour banks (AGA sprite colour banks).
//
// Usage: npm run palette-banks -- <data dir with MIX files> <out.html>
// The output contains the game's palettes: keep it local (tools/out is git-ignored).
//
// For each bank (registers bank*16 .. bank*16+15) it shows the colours of the three
// theater palettes. It also marks:
// - entries that differ between the theaters;
// - entries the code depends on: 0-15 (ColorType), water 32-38, 255, house remap 176-191,
//   and CC_* 140, 141, 159, 167;
// - black, white and greys.
// The list of code dependencies is the known ones, not a full search of the code.

import { readdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { MixFile, findInMixes } from "./mix.js";

const [dataDir, outPath] = process.argv.slice(2);
if (!dataDir || !outPath) {
  console.error("usage: palette-banks <data dir> <out.html>");
  process.exit(1);
}

const mixes = readdirSync(dataDir)
  .filter((f) => /\.mix$/i.test(f))
  .map((f) => new MixFile(join(dataDir, f)));
const theaters = ["TEMPERAT", "DESERT", "WINTER"];
const pals = theaters.map((t) => {
  const p = findInMixes(mixes, `${t}.PAL`);
  if (!p) throw new Error(`${t}.PAL not found`);
  return p;
});

type Rgb = [number, number, number];
const rgb6 = (p: Buffer, i: number): Rgb => [p[i * 3], p[i * 3 + 1], p[i * 3 + 2]];
const to8 = (v: number) => (v << 2) | (v >> 4);
const css = (c: Rgb) => `rgb(${to8(c[0])},${to8(c[1])},${to8(c[2])})`;

function lock(i: number): string {
  if (i < 16) return "code (ColorType)";
  if (i >= 32 && i <= 38) return "water (cycles)";
  if (i === 255) return "pulses";
  if (i >= 176 && i <= 191) return "house color";
  if ([140, 141, 159, 167].includes(i)) return "code (CC_*)";
  return "";
}

/** "black", "white", "grey" or "" for a 6-bit colour. */
function tone(c: Rgb): string {
  const spread = Math.max(...c) - Math.min(...c);
  const max = Math.max(...c);
  if (max <= 2) return "black";
  if (Math.min(...c) >= 61) return "white";
  return spread <= 2 ? "grey" : "";
}

interface Entry {
  i: number;
  colours: Rgb[];
  fixed: boolean;
  lock: string;
  tone: string;
}
const entries: Entry[] = [];
for (let i = 0; i < 256; i++) {
  const colours = pals.map((p) => rgb6(p, i));
  const fixed = colours.every((c) => c.join() === colours[0].join());
  entries.push({ i, colours, fixed, lock: lock(i), tone: fixed ? tone(colours[0]) : "" });
}

// Per bank: counts, and the summary printed to the console.
const lines: string[] = [];
const banks = Array.from({ length: 16 }, (_, b) => {
  const es = entries.slice(b * 16, b * 16 + 16);
  const count = (f: (e: Entry) => boolean) => es.filter(f).length;
  const s = {
    bank: b,
    fixed: count((e) => e.fixed),
    locked: count((e) => e.lock !== ""),
    black: es.filter((e) => e.tone === "black").map((e) => e.i),
    white: es.filter((e) => e.tone === "white").map((e) => e.i),
    grey: es.filter((e) => e.tone === "grey").map((e) => e.i),
  };
  lines.push(
    `bank ${String(b).padStart(2)} (${String(b * 16).padStart(3)}-${String(b * 16 + 15).padStart(3)}): ` +
      `fixed ${String(s.fixed).padStart(2)}, locked ${String(s.locked).padStart(2)}, ` +
      `black [${s.black.join(" ")}] white [${s.white.join(" ")}] grey ${s.grey.length} [${s.grey.join(" ")}]`,
  );
  return s;
});
console.log(lines.join("\n"));

const cell = (e: Entry) => {
  const bg = e.fixed
    ? css(e.colours[0])
    : `linear-gradient(to bottom, ${e.colours.map((c, k) => `${css(c)} ${k * 33.4}%, ${css(c)} ${(k + 1) * 33.3}%`).join(", ")})`;
  const v = e.colours[0].map((x) => String(x)).join(",");
  const tags = [e.fixed ? "" : "theater", e.lock, e.tone].filter(Boolean).join(" · ");
  const cls = [e.lock ? "lock" : "", e.tone ? "tone" : "", e.fixed ? "" : "var"].join(" ");
  return `<td class="${cls}" title="${e.i}: ${v}"><div class="sw" style="background:${bg}"></div><b>${e.i}</b><br><span>${e.fixed ? v : "T/D/W"}</span><br><i>${tags}</i></td>`;
};

const html = `<!DOCTYPE html><html><head><meta charset="utf-8"><title>Palette banks</title><style>
body{font-family:Helvetica,Arial,sans-serif;margin:16px;background:#fafafa;color:#222}
table{border-collapse:collapse}td{border:1px solid #ccc;padding:3px;width:62px;vertical-align:top;font-size:10px;text-align:center;background:#fff}
td.lock{background:#fde2e2}td.tone{outline:2px solid #2471a3;outline-offset:-2px}td.var{background:#eee}
th{font-size:11px;text-align:left;padding:4px 8px;white-space:nowrap;background:#f0f0f0;border:1px solid #ccc}
.sw{height:22px;border:1px solid #000;margin-bottom:2px}span{color:#666}i{color:#a33;font-style:normal}
</style></head><body>
<h2>The game's palettes in 16-color banks (DOS data)</h2>
<p>Each row is a bank: registers bank·16 to bank·16+15. The numbers are VGA values 0–63.<br>
Grey background: the color differs between temperate, desert and winter (the box shows all three). Pink: the code or
the game locks the color. Blue frame: black, white or grey (at most 2 steps of difference between the channels).<br>
For a sprite, slot 0 of the bank is transparent, so the pointer can use the other 15.</p>
<table>${banks
  .map(
    (b) =>
      `<tr><th>Bank ${b.bank}<br>${b.bank * 16}–${b.bank * 16 + 15}<br>fixed ${b.fixed}/16<br>locked ${b.locked}<br>` +
      `black ${b.black.length}, white ${b.white.length}<br>grey ${b.grey.length}</th>` +
      entries.slice(b.bank * 16, b.bank * 16 + 16).map(cell).join("") +
      "</tr>",
  )
  .join("\n")}</table>
<h3>Summary</h3><pre>${lines.join("\n")}</pre>
</body></html>`;
writeFileSync(outPath, html);
console.log(`wrote ${outPath}`);
