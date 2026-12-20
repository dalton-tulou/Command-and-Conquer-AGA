// Compares two ways to get a 640x256 AGA image from Tiberian Dawn graphics:
//  A  (reference): compose at 640x512, then blend every row pair through the 64 KB table.
//  B2: pre-blend the background and each unit shape (one version per row parity),
//      then compose directly at 640x256 with no table at display time.
// B2 is shown with both edge rules ("keep" and "drop") for pairs where one row of the
// shape is transparent.
//
// Usage: npm run blendtest -- <frame.raw from AMIGA_DUMP> <data dir with MIX files> <out.html>
// The output contains game graphics: keep it local (tools/out is git-ignored).

import { readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { MixFile, findInMixes } from "./mix.js";
import { decodeShp, type Shp } from "./shp.js";
import {
  buildBlendTable,
  buildShadowTable,
  halveShape,
  SHADOW_INDEX,
  type EdgeRule,
  type HalfShape,
} from "./blend.js";

const [rawPath, dataDir, outPath] = process.argv.slice(2);
if (!rawPath || !dataDir || !outPath) {
  console.error("usage: blendtest <frame.raw> <data dir> <out.html>");
  process.exit(1);
}

const raw = readFileSync(rawPath);
const W = raw.readUInt16LE(0);
const H = raw.readUInt16LE(2);
const background = new Uint8Array(raw.subarray(4, 4 + W * H));
const pal = new Uint8Array(raw.subarray(4 + W * H, 4 + W * H + 768));
const HH = H / 2;

const lut = buildBlendTable(pal);
const shadow = buildShadowTable(pal);

const mixes = ["conquer.mix", "updatec.mix", "update.mix"].map((n) => new MixFile(join(dataDir, n)));
const shapes = new Map<string, Shp>();
function shape(name: string): Shp {
  let s = shapes.get(name);
  if (!s) {
    const buf = findInMixes(mixes, name);
    if (!buf) throw new Error(`${name} not found`);
    s = decodeShp(buf);
    shapes.set(name, s);
  }
  return s;
}

// Scene: unit type, frames to draw on top of each other (body, turret), position.
// Every other unit sits one logical row lower to exercise both parities.
interface Placement {
  shp: string;
  frames: number[];
  x: number;
  y: number;
}
const scene: Placement[] = [];
function row(shp: string, y: number, frameSets: number[][], step: number, x0 = 8) {
  frameSets.forEach((frames, i) => scene.push({ shp, frames, x: x0 + i * step, y: y + (i % 2) }));
}
row("MTNK.SHP", 296, [0, 4, 8, 12, 16, 20, 24, 28, 2, 10].map((f) => [f, 32 + f]), 44);
row("HARV.SHP", 340, [0, 4, 8, 12, 16, 20, 24, 28, 6].map((f) => [f]), 52);
row("LTNK.SHP", 396, [0, 4, 8, 12, 16, 20].map((f) => [f, 32 + f]), 34);
row("JEEP.SHP", 396, [2, 10, 18, 26].map((f) => [f, 32 + f]), 34, 8 + 6 * 34);
row("E1.SHP", 440, [0, 1, 2, 3, 4, 5, 6, 7, 0, 2, 4, 6].map((f) => [f]), 20);
row("E1.SHP", 470, [0, 1, 2, 3, 4, 5, 6, 7, 0, 2, 4, 6].map((f) => [f]), 20, 250);

// A: compose at full height, then blend row pairs.
const full = new Uint8Array(background);
for (const p of scene) {
  const s = shape(p.shp);
  for (const fi of p.frames) {
    const f = s.frames[fi];
    for (let y = 0; y < s.height; y++) {
      const sy = p.y + y;
      if (sy < 0 || sy >= H) continue;
      for (let x = 0; x < s.width; x++) {
        const sx = p.x + x;
        if (sx < 0 || sx >= 480) continue;
        const v = f[y * s.width + x];
        if (v === 0) continue;
        const o = sy * W + sx;
        full[o] = v === SHADOW_INDEX ? shadow[full[o]] : v;
      }
    }
  }
}
function halveImage(img: Uint8Array): Uint8Array {
  const out = new Uint8Array(W * HH);
  for (let y = 0; y < HH; y++) {
    for (let x = 0; x < W; x++) {
      out[y * W + x] = lut[(img[y * 2 * W + x] << 8) | img[(y * 2 + 1) * W + x]];
    }
  }
  return out;
}
const imgA = halveImage(full);

// B2: pre-blended background and shapes, composed at half height.
const halfCache = new Map<string, HalfShape>();
function half(name: string, fi: number, parity: 0 | 1, edge: EdgeRule): HalfShape {
  const key = `${name}:${fi}:${parity}:${edge}`;
  let h = halfCache.get(key);
  if (!h) {
    const s = shape(name);
    h = halveShape(s.frames[fi], s.width, s.height, parity, lut, edge);
    halfCache.set(key, h);
  }
  return h;
}
function composeB2(edge: EdgeRule): Uint8Array {
  const img = halveImage(background);
  for (const p of scene) {
    const parity = (p.y & 1) as 0 | 1;
    const hy = (p.y - parity) / 2;
    for (const fi of p.frames) {
      const h = half(p.shp, fi, parity, edge);
      for (let y = 0; y < h.height; y++) {
        const sy = hy + y;
        if (sy < 0 || sy >= HH) continue;
        for (let x = 0; x < h.width; x++) {
          const sx = p.x + x;
          if (sx < 0 || sx >= 480) continue;
          const v = h.pixels[y * h.width + x];
          if (v === 0) continue;
          const o = sy * W + sx;
          img[o] = v === SHADOW_INDEX ? shadow[img[o]] : v;
        }
      }
    }
  }
  return img;
}
const imgKeep = composeB2("keep");
const imgDrop = composeB2("drop");

// Plain row drop (every other row), for context.
const imgDropRows = new Uint8Array(W * HH);
for (let y = 0; y < HH; y++) imgDropRows.set(full.subarray(y * 2 * W, y * 2 * W + W), y * W);

const diff = (a: Uint8Array, b: Uint8Array) => {
  let n = 0;
  for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) n++;
  return n;
};
const stats = {
  keep: diff(imgA, imgKeep),
  drop: diff(imgA, imgDrop),
  rows: diff(imgA, imgDropRows),
  shapes: halfCache.size,
};
console.log("pixels differing from A:", stats);

const b64 = (u: Uint8Array) => Buffer.from(u).toString("base64");
const html = `<!doctype html>
<html lang="sv"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Blend test</title>
<style>
:root{--bg:#1b1b1b;--fg:#e8e8e8;--muted:#9a9a9a;--accent:#5aa0ff}
body{margin:0;padding:16px;background:var(--bg);color:var(--fg);font:14px/1.5 system-ui,sans-serif}
h2{font-size:15px;font-weight:500;margin:18px 0 6px}
.bar{display:flex;flex-wrap:wrap;gap:8px;margin:8px 0}
button{background:#2a2a2a;color:var(--fg);border:1px solid #444;border-radius:6px;padding:6px 12px;cursor:pointer;font:inherit}
button.on{border-color:var(--accent);color:var(--accent)}
canvas{display:block;image-rendering:pixelated;background:#000}
p{color:var(--muted);max-width:900px;margin:4px 0}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(420px,1fr));gap:12px}
</style></head><body>
<div class="bar" id="modes"></div>
<p id="desc"></p>
<h2>The whole screen (640×256, shown in 4:3)</h2>
<canvas id="full" style="width:min(100%,800px);aspect-ratio:4/3"></canvas>
<h2>Zoom</h2>
<div class="bar" id="crops"></div>
<canvas id="zoom" style="width:min(100%,960px)"></canvas>
<h2>Side by side (the same crop)</h2>
<div class="grid" id="side"></div>
<script>
const W=${W},H=${HH};
const pal=Uint8Array.from(atob("${b64(pal)}"),c=>c.charCodeAt(0));
const dec=s=>Uint8Array.from(atob(s),c=>c.charCodeAt(0));
const imgs={
 A:{name:"A: table in the C2P (reference)",desc:"Composed in 640×512, then every row pair is blended through the 64 KB table. The best possible result.",d:dec("${b64(imgA)}")},
 keep:{name:"B2: pre-blended, edge kept",desc:"Background and units pre-blended in advance (two versions per picture), drawn directly in 640×256. Row pairs with a transparent row keep the unit's pixel. ${stats.keep} pixels differ from A.",d:dec("${b64(imgKeep)}")},
 drop:{name:"B2: pre-blended, edge dropped",desc:"As above, but row pairs with a transparent row become transparent. ${stats.drop} pixels differ from A.",d:dec("${b64(imgDrop)}")},
 rows:{name:"Every other row dropped",desc:"No blending at all, for comparison. ${stats.rows} pixels differ from A.",d:dec("${b64(imgDropRows)}")}
};
const crops=[{n:"Tanks",x:0,y:140,w:240,h:40},{n:"Harvesters",x:0,y:166,w:240,h:36},{n:"Light tanks and jeeps",x:0,y:194,w:240,h:24},{n:"Infantry",x:0,y:218,w:240,h:38}];
let mode="A",crop=0;
function draw(cv,img,cx,cy,cw,ch,sx){
 cv.width=cw;cv.height=ch;const ctx=cv.getContext("2d");const id=ctx.createImageData(cw,ch);
 for(let y=0;y<ch;y++)for(let x=0;x<cw;x++){const v=img.d[(cy+y)*W+cx+x],o=(y*cw+x)*4;id.data[o]=pal[v*3];id.data[o+1]=pal[v*3+1];id.data[o+2]=pal[v*3+2];id.data[o+3]=255;}
 ctx.putImageData(id,0,0);
 if(sx){cv.style.aspectRatio=(cw/(ch*1.875)).toString();}
}
function render(){
 const img=imgs[mode];document.getElementById("desc").textContent=img.desc;
 draw(document.getElementById("full"),img,0,0,W,H,false);
 const c=crops[crop];draw(document.getElementById("zoom"),img,c.x,c.y,c.w,c.h,true);
 const side=document.getElementById("side");side.innerHTML="";
 for(const k of Object.keys(imgs)){const wrap=document.createElement("div");const t=document.createElement("p");t.textContent=imgs[k].name;const cv=document.createElement("canvas");cv.style.width="100%";wrap.append(t,cv);side.append(wrap);draw(cv,imgs[k],c.x,c.y,c.w,c.h,true);}
 document.querySelectorAll("#modes button").forEach(b=>b.classList.toggle("on",b.dataset.k===mode));
 document.querySelectorAll("#crops button").forEach((b,i)=>b.classList.toggle("on",i===crop));
}
for(const k of Object.keys(imgs)){const b=document.createElement("button");b.textContent=imgs[k].name;b.dataset.k=k;b.onclick=()=>{mode=k;render();};document.getElementById("modes").append(b);}
crops.forEach((c,i)=>{const b=document.createElement("button");b.textContent=c.n;b.onclick=()=>{crop=i;render();};document.getElementById("crops").append(b);});
render();
</script></body></html>`;
writeFileSync(outPath, html);
console.log("wrote", outPath);
