/*
 * A null-modem cable between two emulators that each listen on a TCP port for their
 * serial port (FS-UAE: serial_port = tcp://...; DOSBox: serial1=nullmodem port:N).
 * Connects to both, passes the bytes across and, with a decoder, prints the frames.
 *
 * Decoders:
 *   "slip"     the Amiga-to-Amiga IPX transport (common/amiga_serial.cpp)
 *   "westwood" the original game's null-modem frames (NULLMGR.CPP / NULLCONN.CPP):
 *              u16 0xDABD, u16 length, u16 0xDEAF, data, i32 checksum, '\r',
 *              little-endian as on a PC. The data starts with CommHeaderType.
 */
import fs from "node:fs";
import net from "node:net";

export type Decoder = "none" | "slip" | "westwood";

/*
 * DOSBox's nullmodem without transparent:1 sends its line state (RTS, DTR, break) in the
 * data: 0xFF followed by a state byte, and a data byte 0xFF as 0xFF 0xFF. This takes the
 * line state out so the decoder sees only data; the bytes on the cable are unchanged.
 */
function dosboxUnescape(next: (d: Buffer) => void, lineState?: (state: number) => void) {
  let ff = false;
  return (d: Buffer) => {
    const out: number[] = [];
    for (const c of d) {
      if (ff) {
        if (c === 0xff) out.push(0xff);
        else lineState?.(c);
        ff = false;
      } else if (c === 0xff) ff = true;
      else out.push(c);
    }
    if (out.length) next(Buffer.from(out));
  };
}

function crc16(b: Buffer): number {
  let crc = 0xffff;
  for (const x of b) {
    crc ^= x << 8;
    for (let i = 0; i < 8; i++) crc = crc & 0x8000 ? ((crc << 1) ^ 0x1021) & 0xffff : (crc << 1) & 0xffff;
  }
  return crc;
}

/* NullModemConnClass::Compute_CRC: rotate left 1, add the byte. */
function westwoodSum(b: Buffer): number {
  let sum = 0;
  for (const x of b) {
    const hi = sum >>> 31;
    sum = ((sum << 1) + hi + x) >>> 0;
  }
  return sum;
}

function slipDecoder(print: (s: string) => void) {
  let frame: number[] = [];
  let esc = false;
  return (d: Buffer) => {
    for (const c of d) {
      if (c === 0xc0) {
        if (frame.length >= 3) {
          const body = Buffer.from(frame.slice(0, -2));
          const ok = crc16(body) === ((frame[frame.length - 2] << 8) | frame[frame.length - 1]);
          print(`${body.length} bytes ${ok ? "crc ok" : "CRC BAD"} ${body.toString("hex")}`);
        }
        frame = [];
        esc = false;
      } else if (c === 0xdb) esc = true;
      else {
        frame.push(esc ? (c === 0xdc ? 0xc0 : c === 0xdd ? 0xdb : -1) : c);
        esc = false;
      }
    }
  };
}

function westwoodDecoder(print: (s: string) => void) {
  let buf = Buffer.alloc(0);
  return (d: Buffer) => {
    buf = Buffer.concat([buf, d]);
    for (;;) {
      let pos = -1;
      for (let i = 0; i + 1 < buf.length; i++) {
        if (buf[i] === 0xbd && buf[i + 1] === 0xda) {
          pos = i;
          break;
        }
      }
      if (pos < 0) {
        if (buf.length > 1) {
          print(`skipped ${buf.length - 1} bytes: ${buf.subarray(0, -1).toString("hex")}`);
          buf = buf.subarray(buf.length - 1);
        }
        return;
      }
      if (pos > 0) {
        print(`skipped ${pos} bytes: ${buf.subarray(0, pos).toString("hex")}`);
        buf = buf.subarray(pos);
      }
      if (buf.length < 6) return;
      const len = buf.readUInt16LE(2);
      if (buf.readUInt16LE(4) !== 0xdeaf || len > 2048) {
        print(`bad header ${buf.subarray(0, 6).toString("hex")}`);
        buf = buf.subarray(2);
        continue;
      }
      if (buf.length < 6 + len + 4) return;
      const body = buf.subarray(6, 6 + len);
      const sum = buf.readUInt32LE(6 + len);
      const ok = sum === westwoodSum(body);
      print(`${len} bytes ${ok ? "sum ok" : "SUM BAD"} ${body.toString("hex")}`);
      buf = buf.subarray(6 + len + 4);
    }
  };
}

/* Connect to a listening port, retrying until the emulator is up. */
function connect(port: number): Promise<net.Socket> {
  return new Promise((resolve) => {
    const attempt = () => {
      const s = net.connect(port, "127.0.0.1");
      s.once("connect", () => resolve(s));
      s.once("error", () => {
        s.destroy();
        setTimeout(attempt, 500);
      });
    };
    attempt();
  });
}

/*
 * Bytes for a DOSBox from a machine that sends plain data (FS-UAE): a data byte 0xFF
 * doubled, as DOSBox expects without transparent:1.
 */
function dosboxEscape(d: Buffer): Buffer {
  if (!d.includes(0xff)) return d;
  const out: number[] = [];
  for (const c of d) {
    out.push(c);
    if (c === 0xff) out.push(0xff);
  }
  return Buffer.from(out);
}

/* The line state DOSBox wants from its peer: 0xFF, then RTS (1) and DTR (2) raised. */
const DOSBOX_LINE_UP = Buffer.from([0xff, 0x03]);

/*
 * Join ports pa and pb. With a decoder, each frame is printed with its direction and a
 * time stamp; with a log file, also written there.
 *
 * dosbox says which ends are DOSBox: "both" (two DOSBoxes: their line state passes
 * across unchanged), "b" (only b: plain bytes from a are escaped for it, its line state
 * is taken out of what goes to a, and it is told a's line is up).
 */
export async function cable(pa: number, pb: number, decoder: Decoder, logFile?: string, dosbox: "none" | "both" | "b" | "ab" = "none") {
  const log = logFile ? fs.createWriteStream(logFile) : undefined;
  const t0 = Date.now();
  /* CABLE_RAW=file: every byte written to and read from b, as it goes, with times. */
  const rawLog = process.env.CABLE_RAW ? fs.createWriteStream(process.env.CABLE_RAW) : undefined;
  const out = (dir: string) => (s: string) => {
    const line = `${((Date.now() - t0) / 1000).toFixed(3)} ${dir} ${s}`;
    console.log(line);
    log?.write(line + "\n");
  };
  const make = (dir: string) => {
    const dec = decoder === "slip" ? slipDecoder(out(dir)) : decoder === "westwood" ? westwoodDecoder(out(dir)) : () => {};
    return dosbox !== "none" ? dosboxUnescape(dec) : dec;
  };

  const [a, b] = await Promise.all([connect(pa), connect(pb)]);
  const decA = make("a->b");
  const decB = make("b->a");
  let ab = 0;
  let ba = 0;
  const toA = dosbox === "b" ? dosboxUnescape((d) => a.write(d)) : (d: Buffer) => a.write(d);
  /*
   * The DOS game takes data only from a peer whose lines (CTS/DSR) came up while it
   * was already waiting in its dialog, about a second before the peer's first reply:
   * as a DOSBox peer does when its game opens the port. So: lines down at connect,
   * and up when the Amiga first sends, its bytes held back for a second (lineUp).
   */
  let lineUp = 0;
  if (dosbox === "b" || dosbox === "ab") b.write(Buffer.from([0xff, 0x00]));
  /*
   * Toward a DOSBox from FS-UAE: paced like a serial line (8 bytes every 10 ms, about
   * 8000 baud). FS-UAE sends a whole packet at once, and DOSBox throws away what the
   * game has not read within about 20 ms (rxdelay).
   */
  let paced = Buffer.alloc(0);
  /* Bytes per 10 ms toward the DOSBox; CABLE_PACE overrides (0: all at once). */
  const PACE = Number(process.env.CABLE_PACE ?? 8) || Infinity;
  if (dosbox === "b" || dosbox === "ab") {
    setInterval(() => {
      if (!paced.length) return;
      if (dosbox === "b" && Date.now() < lineUp) return;
      let n = Math.min(PACE, paced.length);
      if (paced[n - 1] === 0xff && n < paced.length) n++; /* keep an escape pair together */
      const chunk = paced.subarray(0, n);
      if (rawLog) rawLog.write(`${((Date.now() - t0) / 1000).toFixed(3)} to-b ${chunk.toString("hex")}\n`);
      b.write(chunk);
      paced = paced.subarray(n);
    }, 10).unref();
  }
  const fromA = (d: Buffer) => {
    decA(dosbox === "b" || dosbox === "ab" ? dosboxEscape(d) : d);
    ab += d.length;
    if (dosbox === "b" && !lineUp) {
      lineUp = Date.now() + 1000;
      if (rawLog) rawLog.write(`${((Date.now() - t0) / 1000).toFixed(3)} to-b ff03\n`);
      b.write(DOSBOX_LINE_UP);
    }
    if (dosbox === "b" || dosbox === "ab") paced = Buffer.concat([paced, dosboxEscape(d)]);
    else {
      if (rawLog) rawLog.write(`${((Date.now() - t0) / 1000).toFixed(3)} to-b ${d.toString("hex")}\n`);
      b.write(d);
    }
  };
  /* "ab", for testing the "b" path: a is a DOSBox too, taken back to plain bytes first. */
  const aIn = dosbox === "ab" ? dosboxUnescape(fromA) : fromA;
  a.on("data", (d) => aIn(d));
  b.on("data", (d) => {
    if (rawLog) rawLog.write(`${((Date.now() - t0) / 1000).toFixed(3)} from-b ${d.toString("hex")}\n`);
    decB(d);
    ba += d.length;
    toA(d);
  });
  for (const s of [a, b]) {
    s.setNoDelay(true);
    s.on("close", () => {
      console.log(`cable: a->b ${ab} bytes, b->a ${ba} bytes; a machine closed its port`);
      log?.end();
      process.exit(0);
    });
    s.on("error", () => {});
  }
  console.log("cable: both machines connected");
  setInterval(() => console.log(`cable: a->b ${ab} bytes, b->a ${ba} bytes`), 30000).unref();
}
