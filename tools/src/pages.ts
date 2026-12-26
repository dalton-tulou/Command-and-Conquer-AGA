/*
 * Builds the installer pages for GitHub Pages: web/install with libarchive.js for Tiberian
 * Dawn (in build-m68k/pages), or with --ra web/redalert and the same scripts for Red Alert
 * (in build-m68k-ra/pages, published to the folder redalert/ of the site, docs/redalert/). Each has
 *
 *   base.lha    the game (stripped) and its ReadMe.txt in the game's drawer, compressed with
 *               lha; the page adds the icons, the INI file and the MIX files from the
 *               player's discs after them
 *   *.info      the icons, one per display mode (PAL, NTSC), as the player chooses on the
 *               page. Tiberian Dawn: the game's icon, the logo from the title screen in the
 *               MagicWB colours (ref/icon/conquer-logo-200x100-magicwb.png). Red Alert: the
 *               project icons Allied and Soviet (the sides' emblems, ref/icon/ra-candidates/
 *               emblems-v3/allied-1.png and soviet-1.png) that start REDALERT from disc 1 or 2
 *   build.json  what the page needs to know: the version, the drawer and archive names, the
 *               INI file, the icons, and the discs' files with size and SHA-256 from
 *               amiga/ORIGINAL-FILES.md, so the page can check them. Red Alert: the page
 *               takes each disc's MAIN.MIX apart (web/install/ramix.js); the archives in it
 *               are listed with "from", the videos go in the disc's drawer, the rest (the
 *               same on both discs) in the game's drawer, and MAIN.MIX itself ("split")
 *               becomes an empty archive there, by which the game finds the disc
 *
 * Usage: tsx src/pages.ts [--ra] [--publish]
 *   --ra       Red Alert instead of Tiberian Dawn
 *   --publish  also copy the page to docs/ and commit only that, on the current branch
 *              (main; GitHub Pages serves main's /docs): Tiberian Dawn at the top, Red
 *              Alert in docs/redalert/, each leaving the other in place. Pushing is left to
 *              you: git push origin main
 *
 * Needs lha (LHa for UNIX) and the cross build, as amiga-package.ts does. Look at the page
 * with: node serve.mjs ../build-m68k/pages (or ../build-m68k-ra/pages)
 */
import { amigaIcon, gameIcon, iconPictureFromPng, gameIconPng } from "./amiga-icon.ts";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const ra = process.argv.includes("--ra");
const repo = path.resolve(path.dirname(new URL(import.meta.url).pathname), "../..");
const build = path.resolve(process.env.GAME_BUILD ?? path.join(repo, ra ? "build-m68k-ra" : "build-m68k"));
const exe = path.join(build, ra ? "vanillara" : "vanillatd");
const gccPrefix = process.env.AMIGA_GCC_PREFIX ?? path.join(os.homedir(), "opt/amiga-gcc/16.2-rc27");
const strip = path.join(gccPrefix, "bin/m68k-amigaos-strip");
const libarchive = path.join(process.env.LIBARCHIVE_JS ?? path.join(repo, "tools/node_modules/libarchive.js/dist"));
const out = path.join(build, "pages");
const emblems = path.join(repo, "ref/icon/ra-candidates/emblems-v3");
const alliedPng = path.join(emblems, "allied-1.png");
const sovietPng = path.join(emblems, "soviet-1.png");

/* What differs between the games. */
const game = ra
  ? {
      name: "Red Alert",
      drawer: "REDALERT",
      readme: "amiga/ReadMe-RedAlert.txt",
      page: "web/redalert",
      site: "redalert",
      pictures: [["the Allied emblem", alliedPng], ["the Soviet emblem", sovietPng]],
      /* One line per side's intro, which needs the videos. */
      ini: ["[Paths]", "DataPath=PROGDIR:", "", "[Video]", "Windowed=no", "HardwareCursor=no", "DOSMode=yes", "",
        "[Intro]", "PlayIntroDisk1={videos}", "PlayIntroDisk2={videos}", ""],
      identify: "MAIN.MIX",
      discs: {
        allied: { label: "CD1", title: "Disc 1 (Allied)", required: true, dirs: { "data-ra/": "", "data-ra/allied/": "disk1/" } },
        soviet: { label: "CD2", title: "Disc 2 (Soviet)", required: false, dirs: { "data-ra/": "", "data-ra/soviet/": "disk2/" } },
      },
    }
  : {
      name: "Tiberian Dawn",
      drawer: "CONQUER",
      readme: "amiga/ReadMe.txt",
      page: "web/install",
      site: "",
      pictures: [["the logo icon (logo-icon.ts)", gameIconPng]],
      ini: ["[Paths]", "DataPath=PROGDIR:", "", "[Video]", "Windowed=no", "HardwareCursor=no", "",
        "[Intro]", "PlayIntro={videos}", ""],
      identify: "GENERAL.MIX",
      discs: {
        gdi: { label: "GDI", title: "Disc 1 (GDI)", required: true, dirs: { "data-dos/": "", "data-dos/disk1/": "disk1/" } },
        nod: { label: "NOD", title: "Disc 2 (Nod)", required: false, dirs: { "data-dos/disk2/": "disk2/" } },
      },
    };

for (const [what, p] of [
  [ra ? "vanillara (cross build)" : "vanillatd (cross build)", exe],
  ["m68k-amigaos-strip", strip],
  ["libarchive.js (npm install in tools/)", libarchive],
  ["the player's ReadMe", path.join(repo, game.readme)],
  ...game.pictures,
]) {
  if (!fs.existsSync(p)) {
    console.error(`${what} not found: ${p}`);
    process.exit(1);
  }
}

fs.rmSync(out, { recursive: true, force: true });
fs.mkdirSync(out, { recursive: true });

/*
 * The page: the scripts of web/install, the game's own page (web/install or web/redalert)
 * over them, and libarchive.js (its worker and wasm next to it, where it looks for them).
 */
for (const name of fs.readdirSync(path.join(repo, "web/install"))) {
  if (name.endsWith(".js")) fs.copyFileSync(path.join(repo, "web/install", name), path.join(out, name));
}
for (const name of fs.readdirSync(path.join(repo, game.page))) {
  fs.copyFileSync(path.join(repo, game.page, name), path.join(out, name));
}
for (const name of ["libarchive.js", "worker-bundle.js", "libarchive.wasm"]) {
  fs.copyFileSync(path.join(libarchive, name), path.join(out, name));
}
fs.writeFileSync(path.join(out, ".nojekyll"), "");

/* base.lha: the game's own files, compressed. */
const stage = fs.mkdtempSync(path.join(os.tmpdir(), "cnc-pages-"));
const drawer = path.join(stage, game.drawer);
fs.mkdirSync(drawer);
execFileSync(strip, ["-o", path.join(drawer, game.drawer), exe]);
fs.chmodSync(path.join(drawer, game.drawer), 0o755);
fs.copyFileSync(path.join(repo, game.readme), path.join(drawer, "ReadMe.txt"));
execFileSync("lha", ["-c2q", path.join(out, "base.lha"), `${game.drawer}/${game.drawer}`, `${game.drawer}/ReadMe.txt`], { cwd: stage });
fs.rmSync(stage, { recursive: true });

/*
 * The icons go in by the page, with the display mode the player chose: one file per icon
 * and mode, {display} in the name standing for pal or ntsc. An icon with a disc is only put
 * in when the player has that disc. A project icon gets an empty file of its name next to it:
 * Workbench 2.0 and later does not show an icon whose file is missing.
 */
interface Icon { to: string; file: string; disc?: string; project?: boolean }
const icons: Icon[] = [];
for (const display of ["PAL", "NTSC"] as const) {
  const other = display === "PAL" ? "NTSC" : "PAL";
  const lower = display.toLowerCase();
  if (!ra) {
    fs.writeFileSync(path.join(out, `icon-${lower}.info`), gameIcon(gameIconPng, display));
    continue;
  }
  /* Project icons: Workbench starts their default tool, which is found next to them. */
  for (const [side, png, disc, key] of [["Allied", alliedPng, 1, "allied"], ["Soviet", sovietPng, 2, "soviet"]] as const) {
    const icon = amigaIcon({
      type: "project",
      picture: iconPictureFromPng(png),
      defaultTool: game.drawer,
      toolTypes: [`DISC=${disc}`, `DISPLAY=${display}`, `(DISPLAY=${other})`],
    });
    fs.writeFileSync(path.join(out, `${side.toLowerCase()}-${lower}.info`), icon);
    if (display === "PAL") icons.push({ to: `${game.drawer}/${side}.info`, file: `${side.toLowerCase()}-{display}.info`, disc: key, project: true });
  }
}
if (!ra) icons.push({ to: `${game.drawer}/${game.drawer}.info`, file: "icon-{display}.info" });

/*
 * The discs' files, from amiga/ORIGINAL-FILES.md: the files marked as in the Amiga package
 * in the directories of each disc, and in the archives listed "Inside" one of them. Videos
 * and other big files are only checked by size on the page (hashing them takes long, and
 * much memory); so are the archives inside another file, which is known by its size.
 */
interface Want { name: string; to: string; size: number; sha256: string; movie: boolean; quick: boolean; from?: string; split?: boolean }
type DiscKey = keyof typeof game.discs;
const discs = Object.fromEntries(
  Object.entries(game.discs).map(([key, d]) => [key, { label: d.label, title: d.title, required: d.required, files: [] as Want[] }]),
) as Record<DiscKey, { label: string; title: string; required: boolean; files: Want[] }>;
let section: { key: string; dir: string }[] = [];
let from: string | undefined;
const sectionOf = (dir: string) => {
  const d = dir.replace(/\/?$/, "/");
  return Object.entries(game.discs).flatMap(([key, disc]) =>
    d in disc.dirs ? [{ key, dir: (disc.dirs as Record<string, string>)[d] }] : [],
  );
};
for (const line of fs.readFileSync(path.join(repo, "amiga/ORIGINAL-FILES.md"), "utf8").split("\n")) {
  const dir = line.match(/^Directory `([^`]+)`/)?.[1];
  if (dir !== undefined) {
    section = sectionOf(dir);
    from = undefined;
    continue;
  }
  const inside = line.match(/^Inside `(.+)\/([^/`]+)`/);
  if (inside) {
    section = sectionOf(inside[1]);
    from = inside[2].toUpperCase();
    for (const { key } of section) {
      const outer = discs[key as DiscKey].files.find((f) => f.name === from);
      if (outer) outer.split = true;
    }
    continue;
  }
  const row = line.match(/^\| (\S+\.MIX) \| (\d+) \| `([0-9a-f]{64})` \| x \|$/i);
  if (!row) continue;
  for (const { key, dir } of section) {
    const movie = /^MOVIES\d?\./i.test(row[1]);
    const size = Number(row[2]);
    /* Archives from inside another: the videos in the disc's drawer, the rest shared. */
    const to = (from && !movie ? "" : dir) + row[1].toLowerCase();
    discs[key as DiscKey].files.push({ name: row[1].toUpperCase(), to, size, sha256: row[3], movie, quick: movie || size > 64 << 20 || !!from, ...(from ? { from } : {}) });
  }
}
const counts = Object.values(discs).map((d) => d.files.length);
const expected = ra ? [12, 12] : [13, 2];
if (counts.join() !== expected.join()) {
  console.error(`amiga/ORIGINAL-FILES.md: expected ${expected.join(" + ")} files, found ${counts.join(" + ")}`);
  process.exit(1);
}

const version = fs.readFileSync(path.join(repo, "common/amiga_version.h"), "utf8").match(/AMIGA_VERSION\s+"([^"]+)"/)![1];
const git = (...args: string[]) => execFileSync("git", args, { cwd: repo, encoding: "utf8" }).trim();
const info = {
  game: game.name,
  version,
  date: new Date().toISOString().slice(0, 10),
  commit: git("rev-parse", "--short", "HEAD") + (git("status", "--porcelain", "--untracked-files=no") ? "+" : ""),
  drawer: game.drawer,
  archive: `${game.drawer.toLowerCase()}.lha`,
  ini: game.ini,
  icons,
  identify: game.identify,
  baseSize: fs.statSync(path.join(out, "base.lha")).size + icons.reduce((n, i) => n + fs.statSync(path.join(out, i.file.replace("{display}", "pal"))).size, 0),
  discs,
};
fs.writeFileSync(path.join(out, "build.json"), JSON.stringify(info, null, 1) + "\n");
console.log(`${out}: ${info.game} version ${info.version} (${info.commit}), base.lha ${(info.baseSize / 1048576).toFixed(1)} MB`);

/*
 * --publish: one commit on main with the page as it is now, in docs/ (GitHub Pages serves the
 * branch main, folder /docs). Tiberian Dawn's page is the top of the site and Red Alert's is in
 * docs/redalert/; each replaces only its own files, and the commit holds only those.
 */
if (process.argv.includes("--publish")) {
  const docs = path.join(repo, "docs");
  const target = path.join(docs, game.site);
  if (game.site) fs.rmSync(target, { recursive: true, force: true });
  else if (fs.existsSync(docs)) for (const name of fs.readdirSync(docs)) if (name !== "redalert") fs.rmSync(path.join(docs, name), { recursive: true });
  fs.cpSync(out, target, { recursive: true });
  const paths = game.site ? [`docs/${game.site}`] : ["docs", ":(exclude)docs/redalert"];
  git("add", "-A", "--", ...paths);
  execFileSync("git", ["commit", "-q", "-m", `${game.name} installer page for version ${info.version} (${info.commit})`, "--", ...paths], { cwd: repo, stdio: "inherit" });
  console.log("Committed to docs/ on this branch. Push it with: git push origin main");
}
