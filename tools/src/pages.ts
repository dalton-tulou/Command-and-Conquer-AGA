/*
 * Builds the installer page for GitHub Pages in build-m68k/pages: web/install with
 * libarchive.js, and
 *
 *   base.lha    CONQUER/CONQUER (the game, stripped) and CONQUER/ReadMe.txt, compressed
 *               with lha; the page adds CONQUER.info, CONQUER.INI and the MIX files from
 *               the player's discs after them
 *   icon-pal.info, icon-ntsc.info
 *               the game's icon (the logo from the title screen,
 *               ref/icon/conquer-logo-200x100-v3.png) with the tool type DISPLAY=PAL or
 *               DISPLAY=NTSC, as the player chooses on the page
 *   build.json  the version, and the discs' files with size and SHA-256 from
 *               amiga/ORIGINAL-FILES.md, so the page can check them
 *
 * Usage: tsx src/pages.ts [--publish]
 *   --publish  also commit the page to the branch gh-pages (made if missing); pushing it is
 *              left to you: git push origin gh-pages
 *
 * Needs lha (LHa for UNIX) and the cross build, as amiga-package.ts does. Look at the page
 * with: node serve.mjs ../build-m68k/pages
 */
import { gameIcon, logoIconPng } from "./amiga-icon.ts";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const repo = path.resolve(path.dirname(new URL(import.meta.url).pathname), "../..");
const build = path.resolve(process.env.GAME_BUILD ?? path.join(repo, "build-m68k"));
const exe = path.join(build, "vanillatd");
const gccPrefix = process.env.AMIGA_GCC_PREFIX ?? path.join(os.homedir(), "opt/amiga-gcc/16.2-rc27");
const strip = path.join(gccPrefix, "bin/m68k-amigaos-strip");
const libarchive = path.join(repo, "tools/node_modules/libarchive.js/dist");
const out = path.join(build, "pages");

for (const [what, p] of [
  ["vanillatd (cross build)", exe],
  ["m68k-amigaos-strip", strip],
  ["libarchive.js (npm install in tools/)", libarchive],
  ["the logo icon (logo-icon.ts)", logoIconPng],
]) {
  if (!fs.existsSync(p)) {
    console.error(`${what} not found: ${p}`);
    process.exit(1);
  }
}

fs.rmSync(out, { recursive: true, force: true });
fs.mkdirSync(out, { recursive: true });

/* The page and libarchive.js (its worker and wasm next to it, where it looks for them). */
for (const name of fs.readdirSync(path.join(repo, "web/install"))) {
  fs.copyFileSync(path.join(repo, "web/install", name), path.join(out, name));
}
for (const name of ["libarchive.js", "worker-bundle.js", "libarchive.wasm"]) {
  fs.copyFileSync(path.join(libarchive, name), path.join(out, name));
}
fs.writeFileSync(path.join(out, ".nojekyll"), "");

/* base.lha: the game's own files, compressed. */
const stage = fs.mkdtempSync(path.join(os.tmpdir(), "cnc-pages-"));
fs.mkdirSync(path.join(stage, "CONQUER"));
execFileSync(strip, ["-o", path.join(stage, "CONQUER/CONQUER"), exe]);
fs.chmodSync(path.join(stage, "CONQUER/CONQUER"), 0o755);
/* The icon goes in by the page, with the display mode the player chose. */
fs.writeFileSync(path.join(out, "icon-pal.info"), gameIcon(logoIconPng, "PAL"));
fs.writeFileSync(path.join(out, "icon-ntsc.info"), gameIcon(logoIconPng, "NTSC"));
fs.copyFileSync(path.join(repo, "amiga/ReadMe.txt"), path.join(stage, "CONQUER/ReadMe.txt"));
execFileSync("lha", ["-c2q", path.join(out, "base.lha"), "CONQUER/CONQUER", "CONQUER/ReadMe.txt"], { cwd: stage });
fs.rmSync(stage, { recursive: true });

/* The discs' files, from the DOS sections of amiga/ORIGINAL-FILES.md. */
interface Want { name: string; to: string; size: number; sha256: string; movie: boolean }
const discs = { gdi: { label: "GDI", files: [] as Want[] }, nod: { label: "NOD", files: [] as Want[] } };
let section: { disc: Want[]; dir: string } | null = null;
for (const line of fs.readFileSync(path.join(repo, "amiga/ORIGINAL-FILES.md"), "utf8").split("\n")) {
  const dir = line.match(/^Directory `([^`]+)`/)?.[1];
  if (dir !== undefined) {
    section = {
      "data-dos/": { disc: discs.gdi.files, dir: "" },
      "data-dos/disk1/": { disc: discs.gdi.files, dir: "disk1/" },
      "data-dos/disk2/": { disc: discs.nod.files, dir: "disk2/" },
    }[dir.replace(/\/?$/, "/")] ?? null;
    continue;
  }
  const row = line.match(/^\| (\S+\.MIX) \| (\d+) \| `([0-9a-f]{64})` \| x \|$/i);
  if (section && row) {
    section.disc.push({ name: row[1].toUpperCase(), to: section.dir + row[1].toLowerCase(), size: Number(row[2]), sha256: row[3], movie: /^MOVIES\./i.test(row[1]) });
  }
}
if (discs.gdi.files.length !== 13 || discs.nod.files.length !== 2) {
  console.error(`amiga/ORIGINAL-FILES.md: expected 13 + 2 DOS files, found ${discs.gdi.files.length} + ${discs.nod.files.length}`);
  process.exit(1);
}

const version = fs.readFileSync(path.join(repo, "common/amiga_version.h"), "utf8").match(/AMIGA_VERSION\s+"([^"]+)"/)![1];
const git = (...args: string[]) => execFileSync("git", args, { cwd: repo, encoding: "utf8" }).trim();
const info = {
  version,
  date: new Date().toISOString().slice(0, 10),
  commit: git("rev-parse", "--short", "HEAD") + (git("status", "--porcelain", "--untracked-files=no") ? "+" : ""),
  baseSize: fs.statSync(path.join(out, "base.lha")).size + fs.statSync(path.join(out, "icon-pal.info")).size,
  discs,
};
fs.writeFileSync(path.join(out, "build.json"), JSON.stringify(info, null, 1) + "\n");
console.log(`${out}: version ${info.version} (${info.commit}), base.lha ${(info.baseSize / 1048576).toFixed(1)} MB`);

/* --publish: one commit on gh-pages with the page as it is now. */
if (process.argv.includes("--publish")) {
  const tree = fs.mkdtempSync(path.join(os.tmpdir(), "cnc-gh-pages-"));
  const exists = git("branch", "--list", "gh-pages") !== "";
  git("worktree", "add", ...(exists ? [tree, "gh-pages"] : ["--orphan", "-b", "gh-pages", tree]));
  try {
    for (const name of fs.readdirSync(tree)) if (name !== ".git") fs.rmSync(path.join(tree, name), { recursive: true });
    fs.cpSync(out, tree, { recursive: true });
    execFileSync("git", ["add", "-A"], { cwd: tree });
    execFileSync("git", ["commit", "-q", "-m", `Installer page for version ${info.version} (${info.commit})`], { cwd: tree, stdio: "inherit" });
    console.log("Committed to gh-pages. Push it with: git push origin gh-pages");
  } finally {
    git("worktree", "remove", "--force", tree);
  }
}
