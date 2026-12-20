/*
 * Runs the AGA screen test (amiga/screentest) in FS-UAE.
 *
 * Sets up a boot directory with a Startup-Sequence that runs the test, writes
 * an FS-UAE config for an A1200 with Blizzard 1260 and 32 MB, starts FS-UAE,
 * waits for screentest.log to say "done" (or a timeout) and prints the log.
 *
 * Usage: tsx src/uae-screentest.ts <dump file> [--keep]
 *   <dump file>  a B2 frame from the Mac prototype (AMIGA_DUMP)
 *   --keep       leave FS-UAE running after the test
 *
 * Paths can be overridden with FS_UAE (the binary), UAE_KICKSTART and UAE_DIR
 * (boot directory and config, default build-amiga/uae).
 */
import { spawn } from "child_process";
import fs from "fs";
import os from "os";
import path from "path";

const repo = path.resolve(path.dirname(new URL(import.meta.url).pathname), "../..");
const args = process.argv.slice(2);
const keep = args.includes("--keep");
const dump = args.find((a) => !a.startsWith("--"));
if (!dump) {
  console.error("usage: uae-screentest <dump file> [--keep]");
  process.exit(1);
}

const fsuae = process.env.FS_UAE ?? "/Applications/FS-UAE.app/Contents/MacOS/fs-uae";
const kickstart =
  process.env.UAE_KICKSTART ?? path.join(os.homedir(), "Documents/FS-UAE/Kickstarts/kick31-a1200.rom");
const dir = path.resolve(process.env.UAE_DIR ?? path.join(repo, "build-amiga/uae"));
const boot = path.join(dir, "boot");
const exe = path.join(boot, "screentest");
const log = path.join(boot, "screentest.log");

for (const [what, p] of [
  ["FS-UAE", fsuae],
  ["Kickstart", kickstart],
  ["screentest (run make in amiga/screentest)", exe],
]) {
  if (!fs.existsSync(p)) {
    console.error(`${what} not found: ${p}`);
    process.exit(1);
  }
}

fs.mkdirSync(path.join(boot, "S"), { recursive: true });
fs.copyFileSync(dump, path.join(boot, "b2.raw"));
fs.writeFileSync(path.join(boot, "S/Startup-Sequence"), "screentest b2.raw 8\n");
fs.rmSync(log, { force: true });

const config = path.join(dir, "screentest.fs-uae");
fs.writeFileSync(
  config,
  [
    "[fs-uae]",
    "amiga_model = A1200",
    "accelerator = blizzard-1260",
    "accelerator_memory = 32768",
    `kickstart_file = ${kickstart}`,
    `hard_drive_0 = ${boot}`,
    "joystick_port_1_mode = nothing",
    "automatic_input_grab = 0",
    "floppy_drive_speed = 0",
    "",
  ].join("\n"),
);

const uae = spawn(fsuae, [config], { stdio: "ignore", detached: false });
const started = Date.now();
const timeoutMs = 120_000;

const finish = (why: string) => {
  clearInterval(timer);
  console.log(`[${why} after ${((Date.now() - started) / 1000).toFixed(1)} s]`);
  console.log(fs.existsSync(log) ? fs.readFileSync(log, "latin1") : "(no log written)");
  if (!keep) {
    uae.kill();
  }
};

const timer = setInterval(() => {
  const text = fs.existsSync(log) ? fs.readFileSync(log, "latin1") : "";
  if (text.includes("done") || /cannot|unexpected|too few/.test(text)) {
    finish("log complete");
  } else if (Date.now() - started > timeoutMs) {
    finish("timeout");
  }
}, 500);

uae.on("exit", (code) => {
  if (Date.now() - started < 5000) {
    clearInterval(timer);
    console.error(`FS-UAE exited early with code ${code}`);
  }
});
