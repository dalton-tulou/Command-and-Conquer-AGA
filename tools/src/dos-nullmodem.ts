/*
 * Two DOS machines running the original C&C (DOS v1.22) in DOSBox, joined by a
 * null-modem cable, to record the original game's serial protocol.
 *
 * The game is installed by hand in dos-pc/a/CNC and dos-pc/b/CNC (the INSTALL folder of
 * disk 1, GDI); the CD is the disk 1 ISO. Each DOSBox listens on its own TCP port for
 * COM1 (serial1=nullmodem). DOSBox sends the line state (RTS/DTR) in the data, which the
 * game needs to see the other side; cable.ts passes it across, takes it out before
 * decoding, and decodes the Westwood frames.
 *
 * Usage: tsx src/dos-nullmodem.ts [--one | --amiga] [--log FILE] [-- uae-game.ts arguments]
 *   --one      start only machine A (no cable), e.g. to check the install
 *   --amiga    machine A against the Amiga game in FS-UAE (uae-game.ts --instance a,
 *              serial port on TCP 6001) instead of machine B
 *   --log FILE also write the decoded frames to FILE
 * Paths: DOSBOX (the DOSBox program), CNC_ISO (disk 1 ISO), DOS_PC (the dos-pc folder).
 * In the game: Multiplayer, Modem/Serial, Settings: COM1, the same baud rate on both.
 */
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { cable } from "./cable.ts";

const repo = path.resolve(path.dirname(new URL(import.meta.url).pathname), "../..");
const args = process.argv.slice(2);
let one = false;
let amiga = false;
let logFile: string | undefined;
let uaeArgs: string[] = [];
for (let i = 0; i < args.length; i++) {
  if (args[i] === "--one") one = true;
  else if (args[i] === "--amiga") amiga = true;
  else if (args[i] === "--log") logFile = path.resolve(args[++i]);
  else if (args[i] === "--") {
    uaeArgs = args.slice(i + 1);
    break;
  }
  else {
    console.error(`unknown argument ${args[i]}`);
    process.exit(1);
  }
}

/*
 * DOSBOX_X=1: DOSBox-X instead, with its serial debug log (register access, interrupts,
 * bytes; dbgall) written to dos-pc/capture as serlog*.txt.
 */
const dosboxX = !!process.env.DOSBOX_X;
const dosbox = process.env.DOSBOX ?? (dosboxX ? "/opt/homebrew/bin/dosbox-x" : "/Applications/DOSBox.app/Contents/MacOS/DOSBox");
const iso = process.env.CNC_ISO ?? path.join(os.homedir(), "Desktop/WAREZ/C&C DOS ENG v1.22 Disk 1 - GDI.iso");
const dosPc = path.resolve(process.env.DOS_PC ?? path.join(repo, "dos-pc"));
if (dosboxX) fs.mkdirSync(path.join(dosPc, "capture"), { recursive: true });
const machines = one || amiga ? [{ name: "a", port: 6011 }] : [
  { name: "a", port: 6011 },
  { name: "b", port: 6012 },
];

for (const [what, p] of [["DOSBox", dosbox], ["disk 1 ISO", iso], ...machines.map((m) => [`machine ${m.name}`, path.join(dosPc, m.name, "CNC")])]) {
  if (!fs.existsSync(p)) {
    console.error(`${what} not found: ${p}`);
    process.exit(1);
  }
}

for (const m of machines) {
  const conf = path.join(dosPc, `${m.name}.conf`);
  fs.writeFileSync(
    conf,
    [
      "[sdl]",
      "output=opengl",
      "[dosbox]",
      "machine=svga_s3",
      "memsize=16",
      /* DOSBox-X: quit without asking first. */
      ...(dosboxX ? ["quit warning=false", `captures=${path.join(dosPc, "capture")}`] : []),
      "[cpu]",
      "core=dynamic",
      "cycles=max",
      "[serial]",
      `serial1=nullmodem port:${m.port}${dosboxX ? " dbgall:1" : ""}`,
      "serial2=disabled",
      /* DOS_LPT=1: LPT1 to dos-pc/<name>-lpt.bin (for tools/dos-rand-patch.py). */
      ...(process.env.DOS_LPT ? ["[parallel]", `parallel1=file file:${path.join(dosPc, `${m.name}-lpt.bin`)}`] : []),
      "[autoexec]",
      `mount c "${path.join(dosPc, m.name)}"`,
      `imgmount d "${iso}" -t iso`,
      "c:",
      "cd \\CNC",
      /*
       * DOSBox-X can type for the game: DOS_KEYS (e.g. "down down enter down down enter",
       * to Null Modem from the main menu) after DOS_KEYS_WAIT seconds (default 45).
       */
      ...(dosboxX && process.env.DOS_KEYS
        ? [`AUTOTYPE -w ${process.env.DOS_KEYS_WAIT ?? 45} -p 0.5 ${process.env.DOS_KEYS}`]
        : []),
      "C&C",
      "",
    ].join("\n"),
  );
  /* DOSBox's own messages (serial port events among them) go to dos-pc/<name>-dosbox.log. */
  /*
   * Machine b a few seconds later: the connect packet carries the game's clock and a buffer
   * address, and two machines that send the same one take each other for an echo ("not a
   * null modem cable").
   */
  if (m.name === "b") await new Promise((r) => setTimeout(r, 4000));
  const out = fs.openSync(path.join(dosPc, `${m.name}-dosbox.log`), "w");
  spawn(dosbox, ["-conf", conf], { stdio: ["ignore", out, out], detached: true, cwd: dosPc }).unref();
  console.log(`DOSBox ${m.name} started, COM1 on TCP port ${m.port}`);
}
if (amiga) {
  const here = path.dirname(new URL(import.meta.url).pathname);
  spawn("npx", ["tsx", path.join(here, "uae-game.ts"), "--instance", "a", "--serial-port", "6001", ...uaeArgs], {
    stdio: "inherit",
  });
  await cable(6001, 6011, "westwood", logFile, "b");
} else if (!one) await cable(6011, 6012, "westwood", logFile, process.env.CABLE_MODE === "ab" ? "ab" : "both");
