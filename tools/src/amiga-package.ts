/*
 * Builds a directory to copy to a real Amiga: build-m68k/package/CONQUER (the DOS game,
 * data-dos/, 320x200) or, with --hires, build-m68k/package-hires/CONQUER (the Win95 data,
 * data/, for the paused 640x512 track).
 *
 *   CONQUER/CONQUER     the game, stripped (sets its own stack, see startup.cpp)
 *   CONQUER/CONQUER.info  its icon: tool type DISPLAY=PAL (or NTSC) for a Workbench start
 *   CONQUER/CONQUER.INI   data path PROGDIR: (the MIX files are next to the game); the intro
 *                     on the first start when the videos are included
 *   CONQUER/ReadMe.txt   the players' readme (amiga/ReadMe.txt, English, plain ASCII)
 *   CONQUER/*.mix         the MIX files the game needs, without other languages (and without
 *                     audio in the hires package)
 *   CONQUER/disk2/general.mix
 *                     the Nod disc's GENERAL.MIX: the Nod missions from 2 on (DOS package)
 *   CONQUER/disk1/movies.mix, CONQUER/disk2/movies.mix
 *                     the videos of the GDI and Nod discs, when disk1/ and disk2/ in the
 *                     data directory have them (DOS package only, ~800 MB); the game
 *                     skips the videos it cannot find
 *
 * Usage: tsx src/amiga-package.ts [--all] [--hires] [--no-movies]
 *   --all        copy every MIX file (including music, speech and other languages)
 *   --hires      the Win95 data (data/) into build-m68k/package-hires/CONQUER
 *   --no-movies  leave the videos out
 *
 * Paths can be overridden with GAME_DATA (MIX files), GAME_BUILD (cross build directory)
 * and AMIGA_GCC_PREFIX (toolchain install, for strip).
 */
import { gameIcon } from "./amiga-icon.ts";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const repo = path.resolve(path.dirname(new URL(import.meta.url).pathname), "../..");
const all = process.argv.includes("--all");
const hires = process.argv.includes("--hires");
const movies = !hires && !process.argv.includes("--no-movies");
const data = path.resolve(process.env.GAME_DATA ?? path.join(repo, hires ? "data" : "data-dos"));
const build = path.resolve(process.env.GAME_BUILD ?? path.join(repo, "build-m68k"));
const exe = path.join(build, "vanillatd");
const gccPrefix = process.env.AMIGA_GCC_PREFIX ?? path.join(os.homedir(), "opt/amiga-gcc/16.2-rc27");
const strip = path.join(gccPrefix, "bin/m68k-amigaos-strip");

for (const [what, p] of [
  ["game data", path.join(data, "conquer.mix")],
  ["vanillatd (cross build)", exe],
  ["m68k-amigaos-strip", strip],
]) {
  if (!fs.existsSync(p)) {
    console.error(`${what} not found: ${p}`);
    process.exit(1);
  }
}

/*
 * French, German and Japanese variants. The hires package also leaves out the audio
 * (the sound driver is only set up for the DOS track); the DOS package has music
 * (scores.mix), effects (sounds.mix), speech (speech.mix) and unit voices (aud.mix).
 */
const languages = [/(fre|ger|jap)\.mix$/];
const audio = [/^aud\.mix$/, /^scores\.mix$/, /^sounds\.mix$/, /^zounds\.mix$/, /^speec/, /^talk/];
const skipped = hires ? [...languages, ...audio] : languages;

const out = path.join(build, hires ? "package-hires/CONQUER" : "package/CONQUER");
fs.rmSync(out, { recursive: true, force: true });
fs.mkdirSync(out, { recursive: true });
execFileSync(strip, ["-o", path.join(out, "CONQUER"), exe]);
fs.writeFileSync(path.join(out, "CONQUER.info"), gameIcon());
fs.copyFileSync(path.join(repo, "amiga/ReadMe.txt"), path.join(out, "ReadMe.txt")); // for players
/*
 * With the videos, the intro plays on the first start as after the original install (the
 * game then writes PlayIntro=no itself); the logo plays on every start.
 */
const withMovies = movies && ["disk1", "disk2"].some((d) => fs.existsSync(path.join(data, d, "MOVIES.MIX")) || fs.existsSync(path.join(data, d, "movies.mix")));
fs.writeFileSync(
  path.join(out, "CONQUER.INI"),
  ["[Paths]", "DataPath=PROGDIR:", "", "[Video]", "Windowed=no", "HardwareCursor=no", "", "[Intro]", `PlayIntro=${withMovies ? "yes" : "no"}`, ""].join("\n"),
);

let bytes = fs.statSync(path.join(out, "CONQUER")).size;
const copied: string[] = [];
for (const name of fs.readdirSync(data).sort()) {
  if (!name.toLowerCase().endsWith(".mix")) continue;
  if (!all && skipped.some((re) => re.test(name.toLowerCase()))) continue;
  fs.copyFileSync(path.join(data, name), path.join(out, name.toLowerCase()));
  bytes += fs.statSync(path.join(data, name)).size;
  copied.push(name.toLowerCase());
}

/* The Nod disc's GENERAL.MIX (the Nod missions from 2 on), DOS package only. */
if (!hires) {
  const from = ["GENERAL.MIX", "general.mix"].map((n) => path.join(data, "disk2", n)).find((f) => fs.existsSync(f));
  if (from) {
    fs.mkdirSync(path.join(out, "disk2"), { recursive: true });
    fs.copyFileSync(from, path.join(out, "disk2", "general.mix"));
    bytes += fs.statSync(from).size;
    copied.push("disk2/general.mix");
  } else {
    console.warn(`warning: ${path.join(data, "disk2", "GENERAL.MIX")} is missing: Nod stops after mission 1`);
  }
}

/* The videos of each disc, in a folder per disc (both archives are called MOVIES.MIX). */
for (const disk of movies ? ["disk1", "disk2"] : []) {
  const src = path.join(data, disk, "MOVIES.MIX");
  const alt = path.join(data, disk, "movies.mix");
  const from = fs.existsSync(src) ? src : fs.existsSync(alt) ? alt : null;
  if (!from) continue;
  fs.mkdirSync(path.join(out, disk), { recursive: true });
  fs.copyFileSync(from, path.join(out, disk, "movies.mix"));
  bytes += fs.statSync(from).size;
  copied.push(`${disk}/movies.mix`);
}

console.log(`${out}`);
console.log(`CONQUER, CONQUER.info, CONQUER.INI and ${copied.length} MIX files: ${copied.join(" ")}`);
console.log(`${(bytes / 1024 / 1024).toFixed(1)} MB`);
