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
  if (i < 16) return "kod (ColorType)";
  if (i >= 32 && i <= 38) return "vatten (cyklar)";
  if (i === 255) return "pulserar";
  if (i >= 176 && i <= 191) return "husfärg";
  if ([140, 141, 159, 167].includes(i)) return "kod (CC_*)";
  return "";
}

/** "svart", "vit", "grå" or "" for a 6-bit colour. */
function tone(c: Rgb): string {
  const spread = Math.max(...c) - Math.min(...c);
  const max = Math.max(...c);
  if (max <= 2) return "svart";
  if (Math.min(...c) >= 61) return "vit";
  return spread <= 2 ? "grå" : "";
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
    black: es.filter((e) => e.tone === "svart").map((e) => e.i),
    white: es.filter((e) => e.tone === "vit").map((e) => e.i),
    grey: es.filter((e) => e.tone === "grå").map((e) => e.i),
  };
  lines.push(
    `bank ${String(b).padStart(2)} (${String(b * 16).padStart(3)}-${String(b * 16 + 15).padStart(3)}): ` +
      `fasta ${String(s.fixed).padStart(2)}, låsta ${String(s.locked).padStart(2)}, ` +
      `svart [${s.black.join(" ")}] vit [${s.white.join(" ")}] grå ${s.grey.length} [${s.grey.join(" ")}]`,
  );
  return s;
});
console.log(lines.join("\n"));

const cell = (e: Entry) => {
  const bg = e.fixed
    ? css(e.colours[0])
    : `linear-gradient(to bottom, ${e.colours.map((c, k) => `${css(c)} ${k * 33.4}%, ${css(c)} ${(k + 1) * 33.3}%`).join(", ")})`;
  const v = e.colours[0].map((x) => String(x)).join(",");
  const tags = [e.fixed ? "" : "terräng", e.lock, e.tone].filter(Boolean).join(" · ");
  const cls = [e.lock ? "lock" : "", e.tone ? "tone" : "", e.fixed ? "" : "var"].join(" ");
  return `<td class="${cls}" title="${e.i}: ${v}"><div class="sw" style="background:${bg}"></div><b>${e.i}</b><br><span>${e.fixed ? v : "T/Ö/V"}</span><br><i>${tags}</i></td>`;
};

const html = `<!DOCTYPE html><html><head><meta charset="utf-8"><title>Palettbanker</title><style>
body{font-family:Helvetica,Arial,sans-serif;margin:16px;background:#fafafa;color:#222}
table{border-collapse:collapse}td{border:1px solid #ccc;padding:3px;width:62px;vertical-align:top;font-size:10px;text-align:center;background:#fff}
td.lock{background:#fde2e2}td.tone{outline:2px solid #2471a3;outline-offset:-2px}td.var{background:#eee}
th{font-size:11px;text-align:left;padding:4px 8px;white-space:nowrap;background:#f0f0f0;border:1px solid #ccc}
.sw{height:22px;border:1px solid #000;margin-bottom:2px}span{color:#666}i{color:#a33;font-style:normal}
</style></head><body>
<h2>Spelets paletter i 16-färgsbanker (DOS-data)</h2>
<p>Varje rad är en bank: register bank·16 till bank·16+15. Siffrorna är VGA-värden 0–63.<br>
Grå bakgrund: färgen skiljer mellan tempererad, öken och vinter (rutan visar alla tre). Rosa: koden eller
spelet låser färgen. Blå ram: svart, vit eller grå (högst 2 stegs skillnad mellan kanalerna).<br>
För en sprite är plats 0 i banken genomskinlig, så pekaren kan använda de 15 övriga.</p>
<table>${banks
  .map(
    (b) =>
      `<tr><th>Bank ${b.bank}<br>${b.bank * 16}–${b.bank * 16 + 15}<br>fasta ${b.fixed}/16<br>låsta ${b.locked}<br>` +
      `svart ${b.black.length}, vit ${b.white.length}<br>grå ${b.grey.length}</th>` +
      entries.slice(b.bank * 16, b.bank * 16 + 16).map(cell).join("") +
      "</tr>",
  )
  .join("\n")}</table>
<h3>Sammanfattning</h3><pre>${lines.join("\n")}</pre>
</body></html>`;
writeFileSync(outPath, html);
console.log(`wrote ${outPath}`);
