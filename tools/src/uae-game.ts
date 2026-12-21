/*
 * Runs the cross-compiled game (build-m68k/vanillatd, run as CONQUER) in FS-UAE.
 *
 * Drives:
 *   DH0: boot directory (build-m68k/uae/boot): stripped CONQUER, CONQUER.INI and a
 *        Startup-Sequence that sets up a minimal system and starts the game.
 *   DH1: the game data (MIX files), read only: data-dos/ (the DOS game, 320x200).
 *   DH2: an existing Workbench 3.1 installation (for C:, LIBS: and 68060.library),
 *        read only.
 *
 * Usage: tsx src/uae-game.ts [--env NAME=VALUE ...] [--seconds N] [--pal | --ntsc] [--intro] [--wb]
 *   --env      set an AMIGA_* debug switch in ENV: before the game starts
 *   --seconds  stop FS-UAE after N seconds (default: leave it running)
 *   --pal      PAL chipset and the game's PAL 320x256 display (the default)
 *   --ntsc     NTSC chipset and the game's NTSC 320x200 display (CONQUER NTSC)
 *   --intro    PlayIntro=yes in CONQUER.INI (for Red Alert PlayIntroDisk1 and PlayIntroDisk2 in
 *              REDALERT.INI): the first start as in the package with the videos
 *              (the intro video, then straight to the side selection)
 *   --wb       start the game from Workbench (SYS:WBStartup) instead of the Shell, through
 *              a project icon; the display choice is its tool type (NTSC with --ntsc)
 *   --instance NAME  use build-m68k/uae-NAME instead of build-m68k/uae, so that two
 *              machines can run at once (see uae-nullmodem.ts)
 *   --serial-port N  the Amiga serial port listens on TCP 127.0.0.1:N
 *   --arg WORD extra Shell argument for CONQUER (e.g. BAUD=19200)
 *   --ini LINE extra line at the end of CONQUER.INI or REDALERT.INI (e.g. --ini [SDLHotkeys] --ini KeyScrollUp=273)
 *   --ra       Red Alert: build-m68k-ra/vanillara with data-ra/ (REDALERT.INI, DOSMode=yes)
 *
 * Paths can be overridden with FS_UAE, UAE_KICKSTART, UAE_WORKBENCH (Workbench
 * directory), GAME_DATA (MIX files), GAME_BUILD (cross build directory) and
 * AMIGA_GCC_PREFIX (toolchain install, for strip).
 */
import { amigaIcon, gameIcon } from "./amiga-icon.ts";
import { execFileSync, spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const repo = path.resolve(path.dirname(new URL(import.meta.url).pathname), "../..");
const args = process.argv.slice(2);
let ra = false;
const envs: string[] = [];
let seconds = 0;
let ntsc: boolean | undefined;
let wb = false;
let intro = false;
let instance = "";
let serialPort = 0;
const gameArgs: string[] = [];
const iniLines: string[] = [];
for (let i = 0; i < args.length; i++) {
  if (args[i] === "--env") envs.push(args[++i]);
  else if (args[i] === "--seconds") seconds = Number(args[++i]);
  else if (args[i] === "--ntsc") ntsc = true;
  else if (args[i] === "--pal") ntsc = false;
  else if (args[i] === "--wb") wb = true;
  else if (args[i] === "--intro") intro = true;
  else if (args[i] === "--instance") instance = args[++i];
  else if (args[i] === "--serial-port") serialPort = Number(args[++i]);
  else if (args[i] === "--arg") gameArgs.push(args[++i]);
  else if (args[i] === "--ini") iniLines.push(args[++i]);
  else if (args[i] === "--ra") ra = true;
  else {
    console.error(`unknown argument ${args[i]}`);
    process.exit(1);
  }
}

const fsuae = process.env.FS_UAE ?? "/Applications/FS-UAE.app/Contents/MacOS/fs-uae";
const kickstart =
  process.env.UAE_KICKSTART ?? path.join(os.homedir(), "Documents/FS-UAE/Kickstarts/kick31-a1200.rom");
const workbench = process.env.UAE_WORKBENCH ?? path.join(os.homedir(), "Documents/FS-UAE/Hard Drives/DH0");
ntsc ??= false;
const data = path.resolve(process.env.GAME_DATA ?? path.join(repo, ra ? "data-ra" : "data-dos"));
const build = path.resolve(process.env.GAME_BUILD ?? path.join(repo, ra ? "build-m68k-ra" : "build-m68k"));
const exe = path.join(build, ra ? "vanillara" : "vanillatd");
const gccPrefix = process.env.AMIGA_GCC_PREFIX ?? path.join(os.homedir(), "opt/amiga-gcc/16.2-rc27");
const strip = path.join(gccPrefix, "bin/m68k-amigaos-strip");

for (const [what, p] of [
  ["FS-UAE", fsuae],
  ["Kickstart", kickstart],
  ["Workbench directory", workbench],
  ["game data", path.join(data, ra ? "REDALERT.MIX" : "conquer.mix")],
  [ra ? "vanillara (cross build)" : "vanillatd (cross build)", exe],
  ["m68k-amigaos-strip", strip],
]) {
  if (!fs.existsSync(p)) {
    console.error(`${what} not found: ${p}`);
    process.exit(1);
  }
}

const dir = path.join(build, instance ? `uae-${instance}` : "uae");
const boot = path.join(dir, "boot");
fs.mkdirSync(path.join(boot, "S"), { recursive: true });
execFileSync(strip, ["-o", path.join(boot, "CONQUER"), exe]);
fs.rmSync(path.join(boot, ra ? "CONQUER.INI" : "REDALERT.INI"), { force: true });
fs.writeFileSync(
  path.join(boot, ra ? "REDALERT.INI" : "CONQUER.INI"),
  ["[Paths]", "DataPath=DH1:", "", "[Video]", "Windowed=no", "HardwareCursor=no", ...(ra ? ["DOSMode=yes"] : []), "", "[Intro]", ...(ra ? ["PlayIntroDisk1", "PlayIntroDisk2"] : ["PlayIntro"]).map((k) => `${k}=${intro ? "yes" : "no"}`), "", ...iniLines, ""].join("\n"),
);
fs.writeFileSync(
  path.join(boot, "S/Startup-Sequence"),
  [
    "DH2:C/Assign C: DH2:C",
    "Assign LIBS: DH2:Libs",
    "Assign DEVS: DH2:Devs",
    "Assign L: DH2:L",
    "SetPatch QUIET",
    "MakeDir RAM:ENV",
    "Assign ENV: RAM:ENV",
    ...envs.map((e) => {
      const [k, v] = e.split("=");
      return `SetEnv ${k} ${v ?? "1"}`;
    }),
    ...(wb
      ? ["Assign FONTS: DH2:Fonts", "Echo \"Starting Workbench (CONQUER in WBStartup)\"", "LoadWB", "EndCLI >NIL:"]
      : [
          "Echo \"Starting CONQUER\"",
          `CONQUER${ntsc ? " NTSC" : ""}${gameArgs.map((a) => " " + a).join("")} >CONQUER.log`,
          "Echo \"CONQUER exited\"",
        ]),
    "",
  ].join("\n"),
);
fs.rmSync(path.join(boot, "CONQUER.log"), { force: true });
for (const old of ["vanillatd", "vanillatd.info", "vanillatd.log", "vanillatd.uaem", "vanillatd.info.uaem", "vanillatd.log.uaem"]) fs.rmSync(path.join(boot, old), { force: true }); /* before the rename to CONQUER */
fs.writeFileSync(path.join(boot, "CONQUER.info"), gameIcon());
fs.rmSync(path.join(boot, "WBStartup"), { recursive: true, force: true });
if (wb) {
  /* A project icon: Workbench starts SYS:CONQUER with both icons; the project's tool types win. */
  fs.mkdirSync(path.join(boot, "WBStartup"));
  fs.writeFileSync(path.join(boot, "WBStartup/CnC"), "");
  fs.writeFileSync(
    path.join(boot, "WBStartup/CnC.info"),
    amigaIcon({ type: "project", defaultTool: "SYS:CONQUER", toolTypes: ["DONOTWAIT", `DISPLAY=${ntsc ? "NTSC" : "PAL"}`] }),
  );
}

const config = path.join(dir, "game.fs-uae");
fs.writeFileSync(
  config,
  [
    "[fs-uae]",
    "amiga_model = A1200",
    "accelerator = blizzard-1260",
    "accelerator_memory = 32768",
    `kickstart_file = ${kickstart}`,
    `hard_drive_0 = ${boot}`,
    `hard_drive_1 = ${data}`,
    "hard_drive_1_read_only = 1",
    `hard_drive_2 = ${workbench}`,
    "hard_drive_2_read_only = 1",
    "joystick_port_1_mode = nothing",
    "automatic_input_grab = 0",
    "floppy_drive_speed = 0",
    ...(ntsc ? ["ntsc_mode = 1"] : []),
    ...(serialPort ? [`serial_port = tcp://127.0.0.1:${serialPort}`] : []),
    "",
  ].join("\n"),
);

const uae = spawn(fsuae, [config], { stdio: "ignore", detached: seconds === 0 });
console.log(`FS-UAE started (pid ${uae.pid}), boot directory ${boot}`);
if (seconds > 0) {
  setTimeout(() => {
    uae.kill();
    const log = path.join(boot, "CONQUER.log");
    console.log(fs.existsSync(log) ? fs.readFileSync(log, "latin1") : "(no CONQUER.log)");
  }, seconds * 1000);
} else {
  uae.unref();
}
