/*
 * The installer page, for Tiberian Dawn (web/install) and Red Alert (web/redalert): reads
 * the game's two discs (ISO images, or archives such as RAR that hold them), checks the files
 * against the list in build.json and writes the archive (conquer.lha, redalert.lha): the game
 * (base.lha, made by tools/src/pages.ts) followed by its icons (for the chosen display
 * mode), the INI file and the MIX files, stored. build.json says what differs between the
 * games. Nothing leaves the browser.
 *
 * The page has an element per disc with the disc's key as id (gdi, nod; allied, soviet), and
 * may leave out the choice between minimal and videos.
 *
 * Red Alert's discs each have one big encrypted MAIN.MIX with the videos and everything else
 * in it. The page takes it apart (ramix.js): the archives in it are listed with "from", and
 * MAIN.MIX itself ("split") becomes an empty archive in the disc's drawer, by which the game
 * finds the disc.
 */
import { isIso, readIso } from "./iso.js";
import { crc16Blob, end, storedHeader } from "./lha.js";
import { mixParts } from "./ramix.js";

const $ = (id) => document.getElementById(id);
const build = await fetch("build.json").then((r) => r.json());
const keys = Object.keys(build.discs);
const required = keys.find((k) => build.discs[k].required);
const discs = Object.fromEntries(keys.map((k) => [k, null]));
let busy = false;
let lastUrl = null;

$("version").textContent = `Game version ${build.version}, built ${build.date} (${build.commit}).`;
$("make").textContent = `Make ${build.archive}`;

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

/** The disc's key (gdi, nod, allied, soviet) or null, from the volume label or the size of a file. */
function whichDisc(disc) {
  for (const key of keys) if (disc.label === build.discs[key].label) return key;
  const file = find(disc, build.identify);
  for (const key of keys) {
    const want = build.discs[key].files.find((f) => f.name === build.identify);
    if (file && file.blob.size === want.size) return key;
  }
  return null;
}

/** What a split file becomes: an archive with no files (u16 0, u16 flags, u16 count, u32 size). */
const emptyMix = new Blob([new Uint8Array(10)]);

/** A wanted file on a disc: { blob, time }, also one inside another file (after check). */
function fileFor(disc, want) {
  return want.from ? (disc.parts?.get(want.name) ?? null) : find(disc, want.name);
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

/**
 * Checks a disc's files against the list: { missing, unknown } (names), and parts (name →
 * { blob, time }) with the files taken out of split ones of the known size.
 */
async function check(key, disc) {
  const missing = [];
  const unknown = [];
  const parts = new Map();
  for (const want of build.discs[key].files) {
    if (want.from) continue;
    const f = find(disc, want.name);
    if (!want.split || !f || f.blob.size !== want.size) continue;
    say(`Reading ${want.name}…`);
    const names = build.discs[key].files.filter((w) => w.from === want.name).map((w) => w.name);
    for (const [name, blob] of await mixParts(f.blob, names)) parts.set(name, { blob, time: f.time });
  }
  for (const want of build.discs[key].files) {
    const f = want.from ? (parts.get(want.name) ?? null) : find(disc, want.name);
    if (want.from && !find(disc, want.from)) {
      continue; /* the file it is in is missing */
    } else if (!f) {
      missing.push(want.name);
    } else if (f.blob.size !== want.size) {
      unknown.push(want.name);
    } else if (!want.quick) {
      say(`Checking ${want.name}…`);
      if ((await sha256(f.blob)) !== want.sha256) unknown.push(want.name);
    }
  }
  return { missing, unknown, parts };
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
          throw new Error(`${disc.source} (volume "${disc.label}") is not ${keys.map((k) => build.discs[k].title).join(" or ")} of ${build.game}.`);
        }
        discs[key] = { ...disc, ...(await check(key, disc)) };
      }
    }
    say(discs[required] ? "" : `Now ${build.discs[required].title} is needed.`);
  } catch (e) {
    console.error(e);
    say(e.message, "error");
  } finally {
    busy = false;
    render();
  }
}

/* ---- The archive ---- */

/** [path in the archive, file on the disc] for the chosen package; a file on both discs once. */
function contents(videos) {
  const out = new Map();
  for (const key of keys) {
    const disc = discs[key];
    if (!disc) continue;
    for (const want of build.discs[key].files) {
      const f = fileFor(disc, want);
      const to = `${build.drawer}/${want.to}`;
      if (f && (videos || !want.movie) && !out.has(to)) out.set(to, want.split ? { blob: emptyMix, time: f.time } : f);
    }
  }
  return [...out];
}

/** True when the page offers the videos and they are chosen, or the page has no choice. */
const withVideos = () => !$("videos") || $("videos").checked;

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
  const videos = withVideos();
  const display = $("ntsc").checked ? "ntsc" : "pal";
  /*
   * Where the browser can write a file (Chrome, Edge), it is chosen first and written piece
   * by piece; elsewhere the archive is a Blob to download, which is fine for the sizes here.
   */
  let handle = null;
  if (window.showSaveFilePicker) {
    try {
      handle = await window.showSaveFilePicker({ suggestedName: build.archive });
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
    const now = new Date();
    const icons = [];
    for (const icon of build.icons) {
      if (icon.disc && !discs[icon.disc]) continue;
      const blob = await fetch(icon.file.replace("{display}", display)).then((r) => r.blob());
      icons.push([icon.to, { blob, time: now }]);
      /* Workbench shows no project icon without its file: an empty one goes next to it. */
      if (icon.project) icons.push([icon.to.replace(/\.info$/, ""), { blob: new Blob([]), time: now }]);
    }
    const ini = build.ini.join("\n").replaceAll("{videos}", videos ? "yes" : "no");
    const entries = [
      ...icons,
      [`${build.drawer}/${build.drawer}.INI`, { blob: new Blob([ini]), time: now }],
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
    link.download = build.archive;
    link.textContent = `Save ${build.archive} (${mb(archive.size)})`;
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
  for (const key of keys) {
    const disc = discs[key];
    const el = $(key);
    el.classList.toggle("have", !!disc);
    const notes = [];
    if (disc) {
      if (disc.missing.length) notes.push(`Missing: ${disc.missing.join(", ")}.`);
      if (disc.unknown.length) notes.push(`Not the known file: ${disc.unknown.join(", ")}. The game may not work with it.`);
    }
    el.querySelector(".source").textContent = disc ? disc.source : "not added yet";
    el.querySelector(".notes").textContent = notes.join(" ");
  }

  const have = discs[required];
  const ok = have && !have.missing.some((n) => !build.discs[required].files.find((f) => f.name === n).movie);
  const size = (videos) => build.baseSize + contents(videos).reduce((n, [, f]) => n + f.blob.size, 0);
  for (const [id, videos] of [["size-min", false], ["size-videos", true], ["size", true]]) {
    if ($(id)) $(id).textContent = have ? mb(size(videos)) : "";
  }
  $("make").disabled = busy || !ok;
  $("second-warning").hidden = !have || keys.every((k) => discs[k]);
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
for (const id of ["minimal", "videos", "pal", "ntsc"]) $(id)?.addEventListener("change", () => { $("download").hidden = true; });
render();
