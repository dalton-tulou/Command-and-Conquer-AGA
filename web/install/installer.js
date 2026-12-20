/*
 * The installer page: reads the two DOS discs (ISO images, or archives such as RAR that hold
 * them), checks the files against the list in build.json and writes conquer.lha: the game
 * (base.lha, made by tools/src/pages.ts) followed by its icon (icon-pal.info or
 * icon-ntsc.info, for the chosen display mode), CONQUER.INI and the MIX files, stored.
 * Nothing leaves the browser.
 */
import { isIso, readIso } from "./iso.js";
import { crc16Blob, end, storedHeader } from "./lha.js";

const $ = (id) => document.getElementById(id);
const build = await fetch("build.json").then((r) => r.json());
const discs = { gdi: null, nod: null };
let busy = false;
let lastUrl = null;

$("version").textContent = `Game version ${build.version}, built ${build.date} (${build.commit}).`;

const mb = (n) => `${(n / 1048576).toFixed(n < 10485760 ? 1 : 0)} MB`;
const basename = (p) => p.split("/").pop();

function say(text, kind = "") {
  const el = $("status");
  el.textContent = text;
  el.className = kind;
}

/* ---- Reading the discs ---- */

/** The discs in a dropped file: an ISO image, or every ISO image inside an archive. */
async function openInput(file) {
  if (await isIso(file)) return [{ ...(await readIso(file)), source: file.name }];
  if (/\.(bin|img|cue|nrg|mdf)$/i.test(file.name)) {
    throw new Error(`${file.name}: only ISO images are read (not BIN/CUE, IMG, NRG or MDF).`);
  }
  say(`Opening ${file.name}…`);
  const { Archive } = await import("./libarchive.js");
  let archive;
  try {
    archive = await Archive.open(file);
  } catch {
    throw new Error(`${file.name} is neither an ISO image nor an archive that can be read.`);
  }
  try {
    const isos = (await archive.getFilesArray()).filter((e) => /\.iso$/i.test(e.file.name));
    if (!isos.length) throw new Error(`There is no ISO image in ${file.name}.`);
    const found = [];
    for (const e of isos) {
      say(`Unpacking ${e.file.name} from ${file.name} (this takes a minute)…`);
      const image = await e.file.extract();
      found.push({ ...(await readIso(image)), source: `${file.name} › ${e.file.name}` });
    }
    return found;
  } finally {
    await archive.close();
  }
}

/** "gdi", "nod" or null, from the volume label or the size of GENERAL.MIX. */
function whichDisc(disc) {
  for (const key of ["gdi", "nod"]) if (disc.label === build.discs[key].label) return key;
  const general = find(disc, "GENERAL.MIX");
  for (const key of ["gdi", "nod"]) {
    const want = build.discs[key].files.find((f) => f.name === "GENERAL.MIX");
    if (general && general.blob.size === want.size) return key;
  }
  return null;
}

/** A file on a disc by name, in any directory; the top level first. */
function find(disc, name) {
  if (disc.files.has(name)) return disc.files.get(name);
  for (const [path, f] of disc.files) if (basename(path) === name) return f;
  return null;
}

async function sha256(blob) {
  const hash = await crypto.subtle.digest("SHA-256", await blob.arrayBuffer());
  return [...new Uint8Array(hash)].map((b) => b.toString(16).padStart(2, "0")).join("");
}

/** Checks a disc's files against the list: { missing, unknown } (names). */
async function check(key, disc) {
  const missing = [];
  const unknown = [];
  for (const want of build.discs[key].files) {
    const f = find(disc, want.name);
    if (!f) {
      missing.push(want.name);
    } else if (f.blob.size !== want.size) {
      unknown.push(want.name);
    } else if (!want.movie) {
      say(`Checking ${want.name}…`);
      if ((await sha256(f.blob)) !== want.sha256) unknown.push(want.name);
    }
  }
  return { missing, unknown };
}

async function addFiles(files) {
  if (busy) return;
  busy = true;
  render();
  try {
    for (const file of files) {
      say(`Reading ${file.name}…`);
      for (const disc of await openInput(file)) {
        const key = whichDisc(disc);
        if (!key) {
          throw new Error(`${disc.source} (volume "${disc.label}") is not disc 1 or 2 of Command & Conquer for DOS.`);
        }
        discs[key] = { ...disc, ...(await check(key, disc)) };
      }
    }
    say(discs.gdi ? "" : "Now disc 1 (GDI) is needed.");
  } catch (e) {
    console.error(e);
    say(e.message, "error");
  } finally {
    busy = false;
    render();
  }
}

/* ---- The archive ---- */

/** [path in the archive, file on the disc] for the chosen package. */
function contents(videos) {
  const out = [];
  for (const key of ["gdi", "nod"]) {
    const disc = discs[key];
    if (!disc) continue;
    for (const want of build.discs[key].files) {
      const f = find(disc, want.name);
      if (f && (videos || !want.movie)) out.push([`CONQUER/${want.to}`, f]);
    }
  }
  return out;
}

/** Writes the parts to a file chosen with showSaveFilePicker, piece by piece. */
async function save(handle, parts, size) {
  const file = await handle.createWritable();
  let done = 0;
  try {
    for (const part of parts) {
      const blob = part instanceof Uint8Array ? new Blob([part]) : part;
      for (let at = 0; at < blob.size; at += 16 << 20) {
        const piece = blob.slice(at, at + (16 << 20));
        await file.write(await piece.arrayBuffer());
        done += piece.size;
        say(`Saving… ${Math.floor((100 * done) / size)} %`);
      }
    }
    await file.close();
  } catch (e) {
    await file.abort();
    throw e;
  }
}

async function makeArchive() {
  const videos = $("videos").checked;
  const display = $("ntsc").checked ? "ntsc" : "pal";
  /*
   * Where the browser can write a file (Chrome, Edge), it is chosen first and written piece
   * by piece; elsewhere the archive is a Blob to download, which is fine for the sizes here.
   */
  let handle = null;
  if (window.showSaveFilePicker) {
    try {
      handle = await window.showSaveFilePicker({ suggestedName: "conquer.lha" });
    } catch (e) {
      if (e.name === "AbortError") return;
      throw e;
    }
  }
  $("download").hidden = true;
  busy = true;
  render();
  try {
    const base = new Uint8Array(await fetch("base.lha").then((r) => r.arrayBuffer()));
    if (base[base.length - 1] !== 0) throw new Error("base.lha is damaged.");
    const icon = await fetch(`icon-${display}.info`).then((r) => r.blob());

    const ini = ["[Paths]", "DataPath=PROGDIR:", "", "[Video]", "Windowed=no", "HardwareCursor=no", "",
      "[Intro]", `PlayIntro=${videos ? "yes" : "no"}`, ""].join("\n");
    const now = new Date();
    const entries = [
      ["CONQUER/CONQUER.info", { blob: icon, time: now }],
      ["CONQUER/CONQUER.INI", { blob: new Blob([ini]), time: now }],
      ...contents(videos),
    ];

    const total = entries.reduce((n, [, f]) => n + f.blob.size, 0);
    let done = 0;
    const parts = [base.subarray(0, base.length - 1)];
    for (const [path, f] of entries) {
      const crc = await crc16Blob(f.blob, (n) => {
        say(`Writing ${basename(path)}… ${Math.floor((100 * (done + n)) / total)} %`);
      });
      done += f.blob.size;
      parts.push(storedHeader(path, f.blob.size, crc, f.time), f.blob);
    }
    parts.push(end);

    const size = parts.reduce((n, p) => n + (p.size ?? p.length), 0);
    if (handle) {
      await save(handle, parts, size);
      say(`Saved ${handle.name} (${mb(size)}).`, "ok");
      return;
    }
    const archive = new Blob(parts, { type: "application/octet-stream" });
    if (lastUrl) URL.revokeObjectURL(lastUrl);
    lastUrl = URL.createObjectURL(archive);
    const link = $("download");
    link.href = lastUrl;
    link.download = "conquer.lha";
    link.textContent = `Save conquer.lha (${mb(archive.size)})`;
    link.hidden = false;
    link.click();
    say("Done. If the download did not start, use the button.", "ok");
  } catch (e) {
    console.error(e);
    say(e.message, "error");
  } finally {
    busy = false;
    render();
  }
}

/* ---- The page ---- */

function render() {
  for (const key of ["gdi", "nod"]) {
    const disc = discs[key];
    const el = $(key);
    el.classList.toggle("have", !!disc);
    const notes = [];
    if (disc) {
      if (disc.missing.length) notes.push(`Missing: ${disc.missing.join(", ")}.`);
      if (disc.unknown.length) notes.push(`Not the known v1.22 file: ${disc.unknown.join(", ")}. The game may not work with it.`);
    }
    el.querySelector(".source").textContent = disc ? disc.source : "not added yet";
    el.querySelector(".notes").textContent = notes.join(" ");
  }

  const gdiOk = discs.gdi && !discs.gdi.missing.some((n) => !build.discs.gdi.files.find((f) => f.name === n).movie);
  const size = (videos) => build.baseSize + contents(videos).reduce((n, [, f]) => n + f.blob.size, 0);
  $("size-min").textContent = discs.gdi ? mb(size(false)) : "";
  $("size-videos").textContent = discs.gdi ? mb(size(true)) : "";
  $("make").disabled = busy || !gdiOk;
  $("nod-warning").hidden = !discs.gdi || !!discs.nod;
  document.body.classList.toggle("busy", busy);
}

const drop = $("drop");
$("pick").addEventListener("change", (e) => {
  addFiles([...e.target.files]);
  e.target.value = "";
});
for (const type of ["dragenter", "dragover"]) {
  document.addEventListener(type, (e) => {
    e.preventDefault();
    drop.classList.add("over");
  });
}
document.addEventListener("dragleave", (e) => {
  if (!e.relatedTarget) drop.classList.remove("over");
});
document.addEventListener("drop", (e) => {
  e.preventDefault();
  drop.classList.remove("over");
  addFiles([...e.dataTransfer.files]);
});
$("make").addEventListener("click", makeArchive);
for (const id of ["minimal", "videos", "pal", "ntsc"]) $(id).addEventListener("change", () => { $("download").hidden = true; });
render();
