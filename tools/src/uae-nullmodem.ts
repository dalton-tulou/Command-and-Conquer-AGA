/*
 * Two FS-UAE machines joined by a null-modem cable, for testing the serial game.
 *
 * FS-UAE (3.2) can only listen on TCP for its serial port, so each machine listens on
 * its own port and cable.ts connects to both and passes the bytes across.
 *
 * Usage: tsx src/uae-nullmodem.ts [--dump] [uae-game.ts arguments ...]
 *   Machine A: build-m68k/uae-a, port 6001. Machine B: build-m68k/uae-b, port 6002.
 *   --dump (first argument): decode the null-modem frames (the original game's protocol)
 *   and print each one. The other arguments go to both machines (e.g. --arg BAUD=19200).
 */
import { spawn } from "node:child_process";
import path from "node:path";
import { cable } from "./cable.ts";

const here = path.dirname(new URL(import.meta.url).pathname);
let extra = process.argv.slice(2);
const dump = extra[0] === "--dump";
if (dump) extra = extra.slice(1);

const machines = [
  { name: "a", port: 6001 },
  { name: "b", port: 6002 },
];
for (const m of machines) {
  spawn("npx", ["tsx", path.join(here, "uae-game.ts"), "--instance", m.name, "--serial-port", String(m.port), ...extra], {
    stdio: "inherit",
  });
}
await cable(6001, 6002, dump ? "westwood" : "none");
